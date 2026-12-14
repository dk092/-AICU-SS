# 至少一次投递：QoS 1 为什么必须由业务层再幂等

**学科**：网络协议 / 消息中间件与投递语义
**仓库/模块**：`bizflow-server` / `MQTT`（设备确认的订阅、验签与重复吸收）
**项目锚点**：`internal/service/mqtt.go:Subscribe`、`internal/service/mqtt.go:onMessage`、`internal/service/cashier.go:alreadyReached`、`internal/mqtt/verify.go:tsWindow`
**三层截断位置**：🟣 认知层

**先修**：无
**建议课时**：26–30 分钟

---

## 0. 你将学到

- 能解释发布/订阅（publish/subscribe）与 `+`/`#` 通配符的匹配规则，说出本仓三个主题各自的通配位置。
- 能画出 QoS 0/1/2 的握手图，指出"至少一次"的重复从哪三个地方冒出来。
- 能说明 client id、clean session、retained message 三者各自控制什么状态。
- 能用窗口覆盖关系算出 nonce 存活时间必须大于多少。
- 能判断一段"订单状态推进"代码是否足以吸收重复投递，并定位缺失的那句判据。

## 1. 先建立直觉

快递的"已签收"短信。快递员发出短信后没收到你回执，于是再发一次——你收到两条"已签收"。短信系统保证的是"你最终知道"，不保证"只通知一次"。类比在哪里失效：**"通知两次"只是烦，"入账两次"是资金错误**。所以"至少一次"的语义必须由接收方的业务判据转成"恰好一次"的效果。

本项目如果没有这层判据：设备在弱网下重投 confirm，`AdvanceStep` 第二次收到"推进到 StepPaid"时当前步已是 Paid，判 `invalid step transition`，落一条 `step_paid_fail` 异常工单。链路本身完全正常，却在异常队列里堆满噪音——真出问题时，真异常被噪音淹没。这正是 T12 抓到的 BUG-2。

## 2. 核心概念

### 2.1 主题与通配

主题是 `/` 分层的字符串，broker 按前缀树匹配。通配符只有两个：`+` 匹配**一层**任意名，`#` 匹配**其下所有层**（只能出现在末尾）。

```
发布端                               订阅端（本仓）
bizflow/cashier/DEV_A/confirm   →   bizflow/cashier/+/confirm   (QoS 1)
bizflow/cashier/DEV_A/status    →   bizflow/cashier/+/status    (QoS 1)
bizflow/cashier/DEV_A/abnormal  →   bizflow/cashier/+/abnormal  (QoS 1)
```

`parseTopic` 用固定的 4 段解析（`bizflow/cashier/{device_id}/{action}`），段数不符或前两段不是 `bizflow`/`cashier` 直接丢弃——**不做错误回复**，因为 MQTT 没有"拒绝接收"的原语。

### 2.2 QoS 0/1/2 与重复的三个来源

| QoS | 语义 | 握手 | 重复 | 丢失 |
|---|---|---|---|---|
| 0 | 至多一次（at most once） | PUBLISH，无确认 | 不会 | 会 |
| 1 | 至少一次（at least once） | PUBLISH → PUBACK | **会** | 不会（会话内） |
| 2 | 恰好一次（exactly once） | PUBLISH → PUBREC → PUBREL → PUBCOMP | 不会（协议层） | 不会 |

QoS 2 的"恰好一次"只在**协议层**成立：它保证 broker 不会把同一条消息重复交给订阅者，但它不保证"你的业务只执行一次"——重连后重放、客户端处理完但未回 PUBCOMP 就崩溃，仍然会重做。这是把 QoS 2 当业务幂等的常见误用。

QoS 1 的重复来自三处：

1. 发送端未收到 PUBACK 而重发（带 `dup=1` 标志，但 `dup` 只在同一会话内可靠）。
2. 订阅端重连且会话保留（session present）时，broker 重投未确认的消息。
3. broker 重启后从持久化会话恢复未投递消息。

### 2.3 client id、clean session、retained message

| 机制 | 控制什么 | 本仓现状 |
|---|---|---|
| client id | broker 侧会话的身份；**同一 client id 重复连接会踢掉前一个** | `configs/config.yaml` 固定 `client_id: bizflow-server`；`internal/db/mqtt.go` 只设了 `SetClientID` 与 `SetAutoReconnect` |
| clean session | 连接断开后 broker 是否保留订阅与未投递消息 | 未显式设置 `SetCleanSession`（paho 库默认 true，需按版本核对）；若为 true，每次重连都要重新订阅 |
| retained message | broker 为某主题保存最后一条消息，新订阅者立即收到 | 未使用；本仓语义是"事件"，不是"当前状态" |

固定 client id 的直接后果：**第二个实例启动会顶掉第一个实例的连接**，第一个实例的订阅随之失效。这与 `config.yaml` 注释"第一阶段单机"一致，也是第五阶段要改共享订阅（shared subscription）的原因。

### 2.4 顺序性边界

MQTT 规范对同一客户端、同一 topic、同一会话的 QoS 1/2 发布给出了顺序保证，但边界很窄：跨 topic 无序、跨重连无序、in-flight 窗口内多条未确认消息与重投混在一起时实际到达顺序可变。本仓的处理方式不是"保证顺序"，而是**让乱序也无害**：状态机只允许 Pending→Paid→Done，且"目标步已达成"视为成功空操作。

## 3. 关键公式与判据

### 3.1 判据：重复必须由业务判据吸收，而不是靠协议

```go
// internal/service/cashier.go
func alreadyReached(current, target int) bool {
    if current == target { return true }
    return current == engine.StepDone && target != engine.StepAbnormal && target < engine.StepDone
}
```

`Abnormal(9)` 被显式排除：异常不是"正常路径上的更远状态"，异常流上再收到 confirm 必须报错。

### 3.2 算例一：nonce 存活时间必须覆盖报文可接受期

报文的时间戳窗口是 ±300 s（`tsWindow = 300 * time.Second`），即报文在 `|now − ts| ≤ 300` 内都可能被接受。设首次接收时刻为 `t1`，则 `t1 ≥ ts − 300`（否则早于下界被拒），报文最晚仍可被接受的时刻是 `ts + 300`。nonce 在 `t1 + T` 过期，要求：

```
t1 + T ≥ ts + 300
代入 t1 的下界 t1 = ts − 300：  ts − 300 + T ≥ ts + 300  →  T ≥ 600
```

本仓 `SetNX(..., 600*time.Second)`，恰好满足且留一倍余量（`600 = 2 × tsWindow`）。若把 TTL 改成 300 s：当报文在窗口下界附近首次到达（`t1 ≈ ts − 300`）时，nonce 在 `ts` 就过期，而报文还能被接受到 `ts + 300`——出现最长 300 s 的重放缺口。

### 3.3 算例二：QoS 1 的重投次数放大

两跳链路（设备→broker、broker→服务端），每跳丢失概率 `p = 1%`。单次端到端投递成功概率 `0.99² = 0.9801`；平均投递次数 `1 / 0.9801 ≈ 1.0203`，即**每 100 万条报文产生约 2.03 万条重投**。若日流量 500 万条，日重投约 10.2 万条——全部需要由 nonce + 业务幂等吸收。

### 3.4 算例三：nonce 的内存预算

1000 报文/秒 × 600 s TTL = 60 万个键；若每键（含键名 `mqtt:nonce:{device}:{nonce}`、值、过期元数据）约 80 B，约 **48 MB**。流量升到 1 万报文/秒时约 480 MB——这时需要评估 Redis 的 `maxmemory` 与淘汰策略（注意：nonce 键一旦被淘汰，重放防护即失效，因此**不能**用 `allkeys-lru`）。

## 4. 项目里怎么用（锚点逐条）

**4.1 `internal/service/mqtt.go:Subscribe` — 订阅表就是语义约定**

三主题（confirm/status/abnormal）全部以 QoS 1 订阅，与 `configs/config.yaml` 的 `mqtt.qos: 1` 一致。注释明确"第一阶段仅消费，不做共享订阅/集群"。改动它会破坏什么：把订阅降为 QoS 0 会允许丢消息（confirm 丢失意味着交易永远停在 Pending，只能靠对账工单兜底）；升为 QoS 2 会在 broker 侧多两次往返，但**不会**消除业务重复（见 2.2），收益低于成本。

**4.2 `internal/service/mqtt.go:onMessage` — 流水线的固定顺序**

`parseTopic → json.Unmarshal → 查密钥 → mqttpkg.Verify（ts 窗口 + HMAC）→ Redis SETNX nonce → 按 action 分发`。顺序不是随意的：验签必须在 nonce 占用之前，否则未通过验签的报文会污染 nonce 空间（攻击者可用伪造报文占满某个 nonce，让真报文被误判为重放——一种廉价的拒绝服务）。`SetNX` 失败（`!ok`）时**直接 return，不写工单**：重复不是异常，不该产生噪音。

**4.3 `internal/service/cashier.go:AdvanceStep` 与 `alreadyReached` — 把重复转成空操作**

`alreadyReached(tf.BizStep, toStep)` 为真时返回 nil，不推进、不落工单。T12 的 BUG-2 就是这个判据的缺失：修前每次良性重投都写一条 `step_paid_fail`；修后全新库跑完不再产生任何该类工单。改动它会破坏什么：把 `target != engine.StepAbnormal` 去掉，异常态上重复登记被豁免，异常次数统计会失真（T10 R4 记录的状态机允许 `Abnormal→Abnormal`，那是状态机语义，不是重复豁免）。

**4.4 `internal/mqtt/verify.go:tsWindow` — 时间窗是"重放"的粗筛**

`checkTS` 取绝对差（前后 300 s 都接受），因此设备时钟略快也能通过，代价是攻击者可以把时钟推快 300 s 换取更长的可用窗口。粗筛之外必须叠加 nonce 精确去重——两者是"降低重放空间"与"消除重放"的关系，不能互相替代。详见 `BZ-SEC01`。

**4.5 `deploy/docker-compose.yml` 的 EMQX 5.7 — 单节点即是边界**

单节点、单 listener（`0.0.0.0:1883`）、无集群发现配置。因此 T12 的结论适用：**未验证集群/持久化重连**。这不是代码缺陷，而是范围声明——共享订阅与集群消费留到后续阶段。

## 5. 常见误区

- **误以为**用 QoS 2 就不需要在业务层做幂等 → **实际上**QoS 2 只保证 broker 不重复投递，客户端"处理完未确认即崩溃"、"会话重建后重放"仍会重做。
- **误以为**`dup=1` 标志可以用来去重 → **实际上**它只在同一会话内可靠，且很多实现只在重传时置位，不能作为业务去重依据；去重要用业务键 + 存储判据。
- **误以为**重复一定发生在网络层 → **实际上**本仓还有第二个来源：`Complete` 里的 hook goroutine 补跑（进程重启后人工重放），它不经过 MQTT。
- **误以为**订阅 QoS 越高越安全 → **实际上**QoS 只影响"送达保证"，重复的根因是"至少一次 + 无去重"，与 QoS 档位无关。
- **误以为**nonce 去重可以只做在 HTTP 侧 → **实际上**MQTT 与 HTTP 是两条独立入口，本仓用 `mqtt:nonce:` / `http:nonce:` 前缀分域（`handler/reconcile.go:httpNonceKey`），防止两域共键互相误杀。

## 6. 自测题

1. 概念：QoS 1 的重复来自哪三处？分别对应哪个组件的状态。
2. 概念：为什么 `onMessage` 里 nonce 占用必须放在验签之后？如果把顺序反过来会发生什么？
3. 计算：`tsWindow = 300 s`，nonce TTL 取 300 s 时最长的重放缺口是多少？取 600 s 时余量是多少？
4. 计算：三跳链路每跳丢失率 2%，平均投递次数是多少？日流量 200 万条时预计多少重投？
5. 定位：哪一行代码决定"重投不落异常工单"？删掉它 e2e 会出现什么断言失败？

### 参考答案

1. 思路：发送端、broker 会话、broker 持久化。结论：发送端未收到 PUBACK 重发（应用/协议栈状态）；订阅端重连且会话保留时 broker 重投未确认消息（broker 会话状态）；broker 重启后从持久化会话恢复（broker 存储状态）。
2. 思路：nonce 是"已用过的凭证"，凭证只能由通过校验的报文消耗。结论：若先占 nonce，攻击者可用任意伪造报文抢占某个（设备, nonce）组合，使随后到达的合法报文被判为重放——这是只花一个伪造包就能打掉的拒绝服务。先验签则伪造包在校验阶段即被丢弃，不消耗任何凭证。
3. 解：缺口 `= (ts + 300) − (t1 + 300) = ts − t1`，当 `t1 = ts − 300` 时缺口 `= 300 s`。取 600 s 时，过期时刻 `t1 + 600 ≥ ts + 300`，余量 `= (t1 + 600) − (ts + 300) = t1 + 300 − ts ≥ 0`，最坏情况（`t1 = ts − 300`）余量为 0，即恰好无缺口。
4. 解：`0.98³ = 0.941192`；平均投递次数 `1 / 0.941192 ≈ 1.0625`；200 万 × 0.0625 ≈ **12.5 万条重投/日**。
5. 思路：找"提前返回"的分支。结论：`if alreadyReached(tf.BizStep, toStep) { return nil }`；删掉后 e2e 会失败于"`work_order` 中出现 `step_paid_fail`"（T12 §3.2 记录的现象）。

## 7. 延伸阅读

- 仓内：`docs/T12-端到端联调记录.md` §3.2（BUG-2 现象与修法）、`docs/T7-cane-bizflow摄入协议对齐.md`（设备侧协议与云端摄入的字段对齐）。
- 仓内代码：`internal/service/mqtt.go`、`internal/mqtt/verify.go`、`internal/db/mqtt.go`、`configs/config.yaml`、`deploy/docker-compose.yml`。
- 交叉知识：`BZ-SEC01-HMAC与重放攻击防护.md`（时间窗 + nonce 的互补关系）、`BZ-IDEM01-幂等性与双层幂等键.md`（内层键如何吸收本节的重复）、`D-控制理论与系统/D01-环形缓冲区与确定性延迟.md`（同为"事件流 + 单一写者"的通路设计，可与本节的订阅消费对比看缓冲与投递的确定性差异）。
- 标准：OASIS MQTT Version 3.1.1 / 5.0 规范中 "Quality of Service levels and protocol flows" 与 "Topic names and topic filters" 两节。
