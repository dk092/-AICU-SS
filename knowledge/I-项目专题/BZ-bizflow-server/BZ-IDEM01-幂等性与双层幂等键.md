# 一次重试为什么会变成两笔账：幂等键与双层幂等

**学科**：分布式系统 / 可靠交付与幂等设计
**仓库/模块**：`bizflow-server` / `IDEM`（收银请求的幂等判定与去重）
**项目锚点**：`internal/service/cashier.go:InitFlow`、`internal/service/repo.go:UpdateStep`、`deploy/init.sql:idx_biz_flow_map_client`、`internal/service/hook.go:StatHook.AfterComplete`
**三层截断位置**：全层

**先修**：无
**建议课时**：25–30 分钟

---

## 0. 你将学到

- 能解释幂等（idempotence）为什么是"副作用最多一次"，而不是"不返回错误"。
- 能区分业务键与请求 ID（request id）作为幂等键时的失效方向，并说明本项目为什么两层都要。
- 能列举唯一约束、去重表、状态机判据三种实现的适用边界，指出状态机判据在哪一步会失效。
- 能用生日问题算出"设备本地短计数器当幂等键"的日重号概率。
- 能定位 `InitFlow` 中先查、后插、冲突回查这三段代码各自挡的是哪一种重复。

## 1. 先建立直觉

快递代收点的取件码。同一件包裹你报了两次码，店员给的还是同一个包裹——重复报码不产生第二个包裹，这就是幂等。这个类比在哪里失效：如果店员是两个人（并发），且两人都先"查一遍有没有人来取"，再各自登记，那么两次报码会生成两条取件记录——**查询不是原子操作**，幂等要靠"登记簿上这一格只能写一次"这种硬约束，而不是靠"我看过了"。

本项目如果没有幂等：设备在弱网下超时重发 `POST /api/devices/init`，服务端生成两个 `biz_flow_id`，落两条 `trace_flow`，随后出现两条对账工单、两笔统计累加。用户只买了一次 100 元，账上出现 200 元，且没有反向修正路径——统计表是金额真值，一旦虚高只能人工冲正。

## 2. 核心概念

### 2.1 幂等（idempotence）

定义：对同一输入重复执行 f，产生的**可观察状态变化**与执行一次相同，即 `f(f(x)) = f(x)`。

- 单位/量纲：无；可度量的是"副作用次数上限"，取值为 0 或 1。
- 数量级直觉：网络重试通常是个位数到几十次，但幂等失效的放大倍数等于重试次数。
- 常见误解：幂等 = 第二次请求返回 409 冲突。错。返回冲突意味着调用方拿不到结果，只能自己重试或人工介入；**幂等要求第二次返回第一次的原结果**。

### 2.2 幂等键（idempotency key）

用于判定"这是不是同一个请求"的标识。按产生者分两类：

| 类型 | 由谁生成 | 例 | 失效方向 |
|---|---|---|---|
| 业务键（business key） | 业务本身决定 | 订单号、设备+seq | 业务上"同一件事"边界模糊时会把两件事折叠成一件 |
| 请求 ID（request id） | 客户端在发起前生成 | 设备的 `client_req_id` | 客户端复用/回绕时把两件事折叠成一件 |

本仓同时使用两者：`client_req_id` 是设备侧请求 ID（`internal/engine/cashier.go` 的 `InitFlowReq.ClientReqID`，注释写明"设备级幂等键（设备本地唯一）"），`biz_flow_id` 是服务端业务键（雪花生成，见 `BZ-ID01`）。

### 2.3 三种实现，失效点不同

| 实现 | 机制 | 挡住什么 | 挡不住什么 |
|---|---|---|---|
| 唯一约束（unique constraint） | 数据库拒绝第二次写入 | 并发、进程重启、跨实例 | 冲突后必须回查原结果，否则调用方看到错误 |
| 去重表（dedup table） | 单独一张 `(key, result)` 表 + TTL | 需要返回原响应的场景 | 表无限增长，需要保留期策略 |
| 状态机判据（state guard） | 状态已达成则跳过 | 单向推进类操作 | **终态不变的操作**：done 之后再 done 仍是 done，无法区分首次与重放 |

## 3. 关键公式与判据

### 3.1 唯一约束 + 冲突即回查

```sql
-- 判据：唯一索引存在，冲突时"什么都不做"，用 RowsAffected 区分胜负
INSERT INTO biz_flow_map (biz_flow_id, tenant_id, device_id, client_req_id, ...)
VALUES (...) ON CONFLICT (client_req_id, device_id) DO NOTHING;
-- RowsAffected == 1 → 本次是首次，可继续
-- RowsAffected == 0 → 已有记录，回查并返回既有 biz_flow_id
```

关键点：`ON CONFLICT DO NOTHING` 把"冲突"从异常变成返回值，事务不必因错误码而回滚整个中间状态（但本仓仍选择回滚，见 `BZ-TXN01`）。

### 3.2 算例一：16 位计数器当幂等键的重号概率

设备本地计数器 16 位 → 取值空间 `M = 65536`；日均 300 笔（`n = 300`），计数器在重启/日切时归零。同一设备内至少一次重号的概率用生日问题近似：

```
p ≈ 1 − exp(−n² / (2M))
  = 1 − exp(−300² / (2 × 65536))
  = 1 − exp(−90000 / 131072)
  = 1 − exp(−0.6866)
  = 1 − 0.5033
  ≈ 49.7%
```

即约一半的运营日会出现至少一次重号。而本仓唯一索引是 `(client_req_id, device_id)`，重号会被判为"同一请求"，**新交易直接返回上一笔的 `biz_flow_id`**——用户看到的是旧流水。这就是"设备级键必须单调不回绕"的算术理由。

### 3.3 算例二：重试放大的写放大倍数

弱网重试 5 次（首试 + 4 次重试）。无幂等时每次重试都新建一条流水，每次流水伴随 3 类写（`trace_flow`、`biz_flow_map`、钩子工单）：

- 单次重复请求的额外写：4 次 × 3 = 12 次写。
- 规模：10 万台设备 × 300 笔/日 × 8% 需重试 = 240 万条/日；按平均多 4 次计，日增 **960 万次多余事务**、约 2880 万次多余写。
- 有幂等后：多余事务仍需 1 次唯一索引冲突检测（一读一插），写放大从"3 倍"降到"0 倍新增行 + 1 次冲突判定"。

## 4. 项目里怎么用（锚点逐条）

**4.1 `internal/service/cashier.go:InitFlow` — 三层防线叠在同一函数里**

1. 先查：`mapRepo.GetByClientReq(ctx, req.ClientReqID, req.DeviceID)` 命中即返回 `existing.BizFlowID`（快路径，绝大多数重试在这里结束，不产生写）。
2. 生成 ID + 取归属：`e.sf.BizFlowID()` 与 `tenantRouter.CurrentTenantByDevice`。
3. 事务内插入 + `clause.OnConflict{Columns: client_req_id, device_id, DoNothing: true}`（`cashier.go` 的 P1-1 注释）；`res.RowsAffected == 0` 时返回哨兵 `errClientReqConflict`，让事务回滚掉刚插入的 `trace_flow`（否则会留下一条没有映射的孤儿流水）。
4. 事务外回查：`errors.Is(err, errClientReqConflict)` 为真时再查一次，返回既有 `biz_flow_id`。

参数为什么这样取：第 1 步和第 4 步查的是同一个函数、同一个键，保证"快路径"和"冲突兜底"返回同一条记录；如果兜底用另一个键（例如只按 `client_req_id` 查），不同设备同号时会串账。改动它会破坏什么：把 `OnConflict` 去掉，并发窗口（两个请求都查不到）就会产生两条流水，`biz_flow_id` 不同、金额各一份。

**4.2 `deploy/init.sql:idx_biz_flow_map_client` — 幂等的物理支柱**

`CREATE UNIQUE INDEX idx_biz_flow_map_client ON biz_flow_map(client_req_id, device_id)`。索引顺序有意义：等值查询两个列都可命中，但把 `client_req_id` 放前更贴合"设备本地唯一、服务端只用来去重"的语义。如果只建 `client_req_id` 单列唯一，不同设备的同号请求会互相顶掉——这正是业务键必须带设备维度（或租户维度）的原因。

**4.3 `internal/service/repo.go:UpdateStep` — CAS 承担"状态推进"的幂等**

`Where("flow_id = ? AND biz_step = ?", flowID, expectStep)` + `RowsAffected == 0 → ErrStepConflict`。这是乐观锁：不锁行、只要求"从我看到的那个状态推进"。它挡的是并发重复推进；但挡不住"目标步已达成"的良性重复——那是 `BZ-MQTT01` 里 `alreadyReached` 的职责。两种判据不可互相替代。

**4.4 `internal/service/hook.go:StatHook.AfterComplete` — 留痕判据，不是状态判据**

判据是 `work_order` 中 `(biz_flow_id, order_type='stat')` 是否已存在（`CountStatMarks`），而不是 `tf.BizStep != StepDone`。原因是 T14 修复的 B1：done 态下 `BizStep` 不再变化，"非 done 跳过"这条守卫对重放完全无效，会把当日租户金额重复累加。`orderTypeStat` 用常量而非字面量，是为了让"写留痕"和"查留痕"不可能拼写漂移。

**4.5 `internal/service/cashier.go:alreadyReached` — 良性重复的豁免判据**

`current == target`，或 `current == StepDone && target != StepAbnormal && target < StepDone`。即"已经走到更后面了"视为成功空操作，但异常态（9）不参与豁免——异常流上再收到 confirm 仍然报错。改动它会破坏什么：放宽到 `current > target` 会连 Pending 收到 Done 这种真乱序也豁免掉，乱序将不再被发现。

## 5. 常见误区

- **误以为**"先查后插"就是幂等 → **实际上**两个并发请求可能同时查不到（读已提交下不存在读锁），必须有唯一约束做最后一道。
- **误以为**幂等实现应该在冲突时返回 409 → **实际上**应返回原结果。冲突码只用于提示"这次没生效"，不解决调用方拿不到 `biz_flow_id` 的问题。
- **误以为**状态机判据可以当通用幂等键 → **实际上**只对"单向、状态会变"的操作有效；对已处于终态的操作（统计累加、写工单）完全失效。
- **误以为**`client_req_id` 全局唯一 → **实际上**唯一范围是 `(client_req_id, device_id)`，跨设备同号是合法且常见的。
- **误以为**幂等键可以做得很短很省 → **实际上**键空间太小会因生日问题频繁碰撞（见 3.2），碰撞的代价是"把两笔真交易折叠成一笔"。

## 6. 自测题

1. 概念：为什么"幂等的接口"不等于"重复请求返回 409"？
2. 概念：外层 `biz_flow_id` 与内层 `(client_req_id, device_id)` 各覆盖哪一类重复？举一个只有外层会失效的场景。
3. 计算：设备本地计数器 20 位（M ≈ 1.05×10⁶），日均 500 笔，日重号概率约多少？
4. 计算：单设备日均 200 笔、重试率 10%、平均多试 3 次，10 万台设备下日增多少条多余流水？若每条流水伴随 3 次写，日增多少写？
5. 定位：`InitFlow` 中哪一段代码负责"把并发冲突转成幂等返回"？如果没有它，用户会看到什么？

### 参考答案

1. 思路：幂等的定义约束的是**副作用次数**，不是 HTTP 语义。结论：409 只告诉调用方"你重复了"，调用方仍需自己找回结果；幂等要求服务端把第一次的结果原样再给一次，否则重试永远无法收敛。
2. 思路：看"谁在重复"。结论：外层 `biz_flow_id` 覆盖服务端域内的重复（MQTT confirm 重投、钩子重跑）；内层覆盖"设备重发但还没拿到 `biz_flow_id`"的场景——设备此时只能用自己的请求 ID 表达"刚才那次"。只有外层会失效的场景：设备发出 init、服务端写入成功但响应丢失，设备重发且不知道自己已有 `biz_flow_id`，此时没有内层键就会开出第二笔。
3. 解：`n²/(2M) = 250000/(2×1048576) = 0.1192`；`p ≈ 1 − e^(−0.1192) ≈ 11.2%`。结论：键空间变大后风险下降，但仍非零，20 位不足以支撑长期生产。
4. 解：多余流水 = 10⁵ × 200 × 10% × 3 = 600 万条/日；多余写 = 600 万 × 3 = 1800 万次/日。
5. 思路：找 `RowsAffected == 0` 与 `errClientReqConflict` 的分支。结论：`InitFlow` 的事务块内 `if res.RowsAffected == 0 { return errClientReqConflict }` 加上事务块外层 `if errors.Is(err, errClientReqConflict)` 的回查；没有它，并发后到者会拿到一个"插入未生效但事务未回滚"的半状态，或直接对外报错——用户看到失败重试，而后台已经有一笔成功的流水。

## 7. 延伸阅读

- 仓内：`docs/T6-记录格式对齐设计.md`（payload 中的 `biz_flow_id` / `client_req_id` 定义）、`docs/T10-代码审查记录.md` §2 B1（状态判据失效的完整复盘）、`docs/T12-端到端联调记录.md` §3.2（良性重投）。
- 仓内代码：`internal/service/cashier.go`、`internal/service/hook.go`、`deploy/init.sql`。
- 交叉知识：`BZ-TXN01-数据库事务与隔离级别.md`（唯一约束为什么能闭合并发窗口）、`BZ-MQTT01-MQTT服务质量与重复投递.md`（重复从哪来）。
- 经典教材：Kleppmann《Designing Data-Intensive Applications》中"exactly-once 与幂等"相关章节；PostgreSQL 官方文档 `INSERT ... ON CONFLICT`。
