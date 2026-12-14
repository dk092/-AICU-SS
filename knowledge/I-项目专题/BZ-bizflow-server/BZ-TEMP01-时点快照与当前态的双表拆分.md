# 历史不能跟着设备走：时点快照表与当前态表的拆分

**学科**：数据库设计 / 时态数据（temporal data）
**仓库/模块**：`bizflow-server` / `TEMP`（时点快照与设备归属时间线）
**项目锚点**：`internal/model/tenant.go:BizFlowMap`、`DeviceTenantBind`、`DeviceTenantBindLog`、`internal/service/repo.go:DeviceBindRepo.UpdateBind`、`internal/service/router.go:TenantRouterImpl.CurrentTenantByDevice`、`internal/service/query.go:ListByTenant`、`internal/service/trace.go:TraceService.DeviceLifecycle`
**三层截断位置**：🟠 判决层

**先修**：`BZ-TENANT01-多租户隔离与RBAC.md`、`BZ-TXN01-数据库事务与隔离级别.md`
**建议课时**：28–30 分钟

---

## 0. 你将学到

- 能区分「当前态」「归属时间线」「事件时点快照」三种语义，并说明为什么必须用三张表承载。
- 能解释"历史按现状归属"会造成哪三类账目错位（对账、旧商户、保险），以及各自的失败形态。
- 能用 `valid_from / valid_to` 区间回答"某时刻这台设备归谁"，并说明为什么"空档期"只能靠日志。
- 能算出快照表的行数与容量规模，判断该建哪些索引。
- 能说清"应用层只读约束"与"数据库触发器"的取舍理由，以及前者留下了什么洞。

## 1. 先建立直觉

户口本 vs 迁徙记录。户口本写"你现在住哪儿"，一行就够；迁徙记录写"你从哪天到哪天住在哪儿"，只追加、不改写。如果派出所把"你现在住哪儿"当作历史地址的答案，那么你搬一次家，过去十年的水电费就全部算到新地址名下。

类比在哪里失效：人会说清自己搬过几次家，设备不会。设备 ID 是稳定的、租户是变的，**数据库里没有"当时"这个概念，除非你显式把它存下来**。这不是数据冗余，是把时间轴变成可查询的字段。

没有这个知识会犯的错：商户 A 被 B 收购、A 的设备过户到 B。若历史流水按"设备现在的归属"过滤，A 过去三年的营业额会在一夜之间变成 B 的营业额——A 的旧账消失、B 的日报虚增、已投过的保险按新租户重投一次。这三件事同时发生，且都不报错。

## 2. 核心概念

### 2.1 三种信息，三张表

| 信息 | 语义 | 更新方式 | 表 |
|---|---|---|---|
| 当前归属 | 这台设备**现在**属于谁（新交易路由用） | 就地更新，单设备单条 | `device_tenant_bind` |
| 归属时间线 | 谁**从何时到何时**持有（审计、空档期） | 只追加 + 失效上一条 | `device_tenant_bind_log` |
| 事件时点归属 | **这一笔交易发生时**属于谁（历史、对账、保险、溯源） | 只插入，永不更新 | `biz_flow_map` |

三张表的字段分工在 `internal/model/tenant.go` 里是显式的：`BizFlowMap` 有 `SnapshotTime`、`DeviceTenantBind` 只有 `BindTime/UpdateTime`、`DeviceTenantBindLog` 有 `ValidFrom/ValidTo`（注释写明"`ValidTo` 为 NULL 表示当前生效"）。

### 2.2 时点语义：什么时刻算"发生时的归属"

`SnapshotTime` 取的是**这条快照写入服务端的时刻**，不是设备上报时刻。这是刻意的简化：写入时刻由服务端单一时钟产生，天然可比、可排序、不需要信任设备时钟；代价是它与设备本地时间有网络延迟（通常毫秒到秒级）。

真正的双时态（bitemporal）需要两条时间轴——业务有效时间（这笔交易本应何时发生）与记录时间（系统何时知道它）。本仓只实现了一轴，另一轴的原始时间保留在 MQTT 报文里的 `ts`（见 `internal/mqtt/verify.go:Payload.Ts`，同字段也承担 ±300s 防重放）。**需要"设备说的时刻"时必须去报文取，不能拿 `SnapshotTime` 冒充。**

### 2.3 为什么不能合并成一张表

- 给 `device_tenant_bind` 加 `valid_to` 当时间线用：它就成了"随过户不断被 UPDATE 的表"，而每笔交易需要的是"那一刻的归属**值**"，一旦后续 UPDATE 改写行内容，历史归属就漂移了。同一张表既要"当前值唯一"又要"历史值不可改写"，两条约束方向相反。
- 把归属写进 `trace_flow`：违反红线 #1（基础表冻结，不可加列）。这也是 `biz_flow_map` 存在的直接原因——它是冻结表之外唯一能承载租户维度的地方。

### 2.4 三类漂移故障（都是静默的）

| 故障 | 机制 | 可观测现象 |
|---|---|---|
| 对账不平 | 历史流水按设备**当前**归属过滤 | B 的日结笔数虚增、A 的虚减，金额差额无法用业务解释 |
| 旧商户失数据 | `legacy_readonly` 依赖现状归属 | 被收购方登录后看到空列表，像"数据被删了" |
| 保险错配 | 投保按当前租户路由 | 同一笔被投两次（新租户）或投给错误通道，事后退保无凭据 |

三者的共同点：**没有任何异常抛出**。系统"正常工作"，只是所有数字都错位了——这是时态问题的典型形态。

## 3. 关键公式与算例

### 3.1 快照规模决定索引策略

设 1,000 台设备、每台日均 300 笔、运行 3 年：

```
行数 = 1,000 × 300 × 365 × 3 = 3.285 × 10^8 行
单行含索引开销按 100 B 估算 → 3.285 × 10^10 B ≈ 32.9 GB
```

对照现状（`deploy/init.sql`）：`biz_flow_map` 上建了 `tenant_id`、`device_id`、`trace_flow_id`、`snapshot_time` 四个普通索引，外加 `(client_req_id, device_id)` 唯一索引（幂等兜底）。
结论：这张表是**交易级增长的事件表**，索引必须按查询路径设计（租户列表 → `tenant_id`；设备溯源 → `device_id` + `snapshot_time`），而不是"能用就行"；三年量级到十亿行时必须按时间分区。

### 3.2 区间查询：回答"2026-05-10 那天这台设备归谁"

设备 D 的时间线：`2026-03-01` 由 A → B；`2026-09-01` 由 B → C。

```
成立条件：valid_from ≤ t  AND  (valid_to IS NULL OR t < valid_to)
t = 2026-05-10  →  命中 B 区间 [2026-03-01, 2026-09-01)
```

日志行数 = 1（初始绑定）+ 2（两次过户）= **3 行**，与交易笔数无关。这就是"时间线表小、快照表大"的结构性分工：时间线回答"某时刻的状态"，快照回答"某事件的状态"，两者的行数增长差 3–5 个数量级。

### 3.3 一致性约束：更新归属必须是一个事务里的三件事

`internal/service/repo.go:DeviceBindRepo.UpdateBind`：

```
① UPDATE device_tenant_bind_log SET valid_to = now WHERE device_id = ? AND valid_to IS NULL
② INSERT INTO device_tenant_bind_log (old_tenant_id, new_tenant_id, valid_from=now, valid_to=NULL)
③ UPSERT device_tenant_bind SET tenant_id = new_tenant_id
```

漏 ① 的后果：出现两条 `valid_to IS NULL` 的行，"当前生效"不再唯一，"这台设备现在归谁"有了两个答案。
漏 ② 的后果：这次过户在时间线上没有记录，事后无法重建——因为 ③ 已经把旧值覆盖掉了。
漏 ③ 的后果：路由仍指向旧租户，新交易算到旧名下。

**没有 ①②③ 之间的一致性，时态设计只是多写了两张表。**

## 4. 项目里怎么用（锚点逐条）

**4.1 `internal/model/tenant.go:BizFlowMap` — 只读封存，靠代码纪律**

结构体注释写明"禁止 UPDATE/DELETE，由 Repository 层封装约束，不暴露 update/delete 接口（不用数据库触发器）"。字段：`BizFlowID`（主键）、`TenantID`、`DeviceID`、`TraceFlowID`、`ClientReqID`、`SnapshotTime`。

**4.2 `internal/service/repo.go:BizFlowMapRepo` — 只暴露 Create / Get / List**

```go
Create / GetByBizFlowID / GetByClientReq / ListByDevice
```

没有 `Update`，没有 `Delete`。为什么不用触发器：触发器把约束藏进 DB 层，批量导入、e2e 初始化、修数脚本、未来迁移都会撞上它，而且报错信息不指向业务语义；代价是"绕过 Repo 的直写"不受保护（例如手工 `psql` 改一行不会报错）。**这是有意识的取舍：契约清晰优先于绝对强制。**

**4.3 `internal/service/router.go:TenantRouterImpl.CurrentTenantByDevice` — 只服务新交易**

读 `device_tenant_bind` 取当前归属，并顺带校验 `tenant.merge_status != 'merged'` 与 `status == 'active'`，返回三种哨兵错误。接口注释是硬约束："**仅用于新交易路由；历史查询绝对禁止调用**"。

**4.4 `internal/service/query.go:ListByTenant` — 历史查询走快照**

```go
Joins("JOIN biz_flow_map m ON m.biz_flow_id = t.biz_flow_id").Where("m.tenant_id = ?", tenantID)
```

`trace_flow` 没有 `tenant_id` 列（冻结表），所以"这笔流水属于谁"只能从 `biz_flow_map` 的**快照值**取。若改成 JOIN `device_tenant_bind`，就退化成"按现状归属"——§2.4 的三类故障会同时出现。

**4.5 `internal/service/trace.go:DeviceLifecycle` — 先定快照再取流水**

```go
snaps, err := s.mapRepo.ListByDevice(ctx, deviceID)   // ① 只按 device_id 跨租户取快照
... bizFlowIDs := ...                                  // ② 由快照集合推出流水主键
s.db.Where("biz_flow_id IN ?", bizFlowIDs).Find(&flows) // ③ 再取 trace_flow 明细
```

顺序是有意的：**从快照侧出发去取流水**，而不是从流水侧反查归属。反过来做，就必须对每一行流水单独查归属，N+1 且语义上又回到"归属从哪张表读"的问题。

**4.6 与红线 #5 的关系**

"合并只改设备归属、不改旧账"这条红线在代码上的落点就是 `UpdateBind` 只碰 `device_tenant_bind` 与 `device_tenant_bind_log`，绝不触碰 `biz_flow_map` / `trace_flow`。改动 `UpdateBind` 让它顺手回写历史快照，就是把这套时态模型的根拆了。

## 5. 常见误区

- **误以为**加一个 `valid_to` 就能一张表同时当"当前态 + 历史" → **实际上**当前态要求"唯一"，历史要求"不可改写"，两条约束方向相反。
- **误以为**`SnapshotTime` 就是设备交易时刻 → **实际上**它是服务端写入时刻；设备声称的时刻在 MQTT 报文的 `ts`，两者必须分开记。
- **误以为**商户合并只要改 `device_tenant_bind` 就完事 → **实际上**旧账要能回答"当时归属"，这只能靠 `biz_flow_map` 与 `device_tenant_bind_log`。
- **误以为**过户日志漏写可以事后补 → **实际上**主表已被覆盖，补出来的值只能靠猜，且"猜"会写进审计链。
- **误以为**数据库触发器比应用层约束更可靠 → **实际上**它把故障埋进导入、迁移、修数路径里，报错也不指向业务含义。

## 6. 自测题

1. 概念：三张表各承载什么语义？为什么不能合并成一张？
2. 概念：什么是"空档期"？为什么只有时间线表能回答它？
3. 计算：800 台设备、每台日均 250 笔、运行 2 年，`biz_flow_map` 行数是多少？若单行含索引共 120 B，总容量约多少 GB？
4. 计算：租户 A 日均 3,000 笔、B 日均 2,000 笔。某日 A 的设备全部过户给 B。若历史查询按"设备当前归属"，B 的当日笔数显示为多少、虚增多少比例？A 显示为多少？
5. 定位：`UpdateBind` 的三步分别是什么？漏掉第 ① 步会出现什么可观测现象？

### 参考答案

1. 思路：先问"这张表回答哪个时刻的问题"。结论：`device_tenant_bind` 回答"现在归谁"（唯一、可就地更新）；`device_tenant_bind_log` 回答"某时刻归谁"（只追加、区间化）；`biz_flow_map` 回答"这一笔发生时归谁"（只插入、永不更新）。合并不可能，因为"唯一可改"与"不可改写"互相冲突，且 `trace_flow` 是冻结表不能加列。
2. 思路：没有交易的时间段。结论：设备在两次过户之间可能一笔生意都没做，`biz_flow_map` 只能反推"有交易的时刻"，无交易区间只能由 `valid_from/valid_to` 区间回答；漏写日志的区间永久无法重建。
3. 解：`800 × 250 × 365 × 2 = 1.46 × 10^8 行`；`1.46 × 10^8 × 120 B = 1.752 × 10^10 B ≈ 17.5 GB`（按 GB = 10^9 B 计；折 GiB 约 16.3 GiB）。
4. 解：B 显示 `2,000 + 3,000 = 5,000` 笔，虚增 `3,000 / 2,000 = 150%`；A 显示 0 笔，虚减 100%。两侧日结同时失真，且金额差额无法用业务原因解释。
5. 思路：看事务里的三条语句。结论：① 把该设备 `valid_to IS NULL` 的旧日志置为当前时刻；② 插入新日志（`valid_from=now, valid_to=NULL`）；③ upsert 主表。漏 ① 会出现两条 `valid_to IS NULL` 的记录，查询"这台设备现在归谁"时返回两个答案（或按实现取到不稳定的那一条）。

## 7. 延伸阅读

- 仓内：`deploy/init.sql`（`biz_flow_map` / `device_tenant_bind` / `device_tenant_bind_log` 的索引设计）、`docs/T10-代码审查记录.md`（红线 #5 的合规证据）、`BizFlow第一阶段DDL草案.md`（三表拆分与"不用触发器"的定稿理由）。
- 交叉知识：`BZ-TENANT01-多租户隔离与RBAC.md`（为什么基础表没有 `tenant_id`、查询必须 JOIN 快照）、`BZ-IDEM01-幂等性与双层幂等键.md`（`client_req_id` 唯一索引既做幂等又做快照归属的唯一性兜底）、`BZ-TXN01-数据库事务与隔离级别.md`（三语句一致性为什么必须在同一事务）。
- 经典：Snodgrass《Developing Time-Oriented Database Applications in SQL》（有效时间/事务时间的双时态定义）；SQL:2011 的 system-versioned / application-time period table 特性。
