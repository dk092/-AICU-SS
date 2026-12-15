# BZ-bizflow-server · bizflow 后端服务器项目教案集

> 本目录是 `aicu-infra/bizflow` 仓的专属教案集，覆盖 Go 后端核心工程判据。
> 总入口：[`aicu-ss/knowledge/README.md`](../../README.md)（交叉矩阵 + 四条阅读路径）。

## 教案索引

| 教案 | 三层位置 | 对应 bizflow 代码 | 一句话摘 |
|---|---|---|---|
| [BZ-ID01-雪花算法与时钟回拨](BZ-ID01-雪花算法与时钟回拨.md) | 判决层 | `internal/id/snowflake.go` | 雪花 ID 时钟回拨的等待+跳跃策略、4 位节点掩码约束 |
| [BZ-SEC01-HMAC与重放攻击防护](BZ-SEC01-HMAC与重放攻击防护.md) | 认知层 | `internal/handler/reconcile.go` + `service/mqtt.go` | HMAC-SHA256 三输入绑定、Redis nonce 409、DB 挂了怎么 fail-open |
| [BZ-IDEM01-幂等性与双层幂等键](BZ-IDEM01-幂等性与双层幂等键.md) | 判决层 | `cmd/e2e` 重发相同 client_req_id | `client_req_id`（幂等）× `nonce`（防重放）的双层设计 |
| [BZ-MQTT01-MQTT服务质量与重复投递](BZ-MQTT01-MQTT服务质量与重复投递.md) | 判决层 | `service/mqtt.go` | at-least-once → 消重、confirm/status/abnormal 三 topic 分工 |
| [BZ-HOOK01-主链路与旁路钩子的边界](BZ-HOOK01-主链路与旁路钩子的边界.md) | 认知层 | `service/hook.go` + `service/cashier.go` | `work_order` 旁路钩子不阻断主链路、同步/异步钩子链 |
| [BZ-TEMP01-时点快照与当前态的双表拆分](BZ-TEMP01-时点快照与当前态的双表拆分.md) | 判决层 | `service/hook.go` statHook | `stat_summary_tenant`（当前态）+ `trace_flow`（时点快照）为什么拆两张表 |
| [BZ-TENANT01-多租户隔离与RBAC](BZ-TENANT01-多租户隔离与RBAC.md) | 认知层 | `middleware/tenant.go` + `router/router.go` | tenant_set 在 service 层读、middleware 层只注入，路由守卫三层 |
| [BZ-TXN01-数据库事务与隔离级别](BZ-TXN01-数据库事务与隔离级别.md) | 判决层 | `service/ledger_repo.go` + `ledger_ingest.go` | 断链异常工单独立事务补写（不能跟主事务一起回滚）、READ COMMITTED vs REPEATABLE READ |

## 从代码反向建库的起点

这些教案**不是先写设计再写代码**，而是**从 `aicu-infra/bizflow` 的 Go 后端代码反向抽取**——每个教案文件头部的三层截断徽章（物理/判决/认知）直接对应它约束的代码层。

想知道"为什么这段代码是这样写的"？在 bizflow README 的 **🧠 知识盲点线索速查** 表里找到代码文件，点击对应教案链接。

## 规约链

| 方向 | 去哪里 |
|---|---|
| **约束 bizflow 代码的规约** | `aicu-infra/bizflow/doc/`（🔵基础层/🟠业务层/🟣聚合层） |
| **bizflow 后端代码入口** | `aicu-infra/bizflow/internal/`（纯逻辑层/业务逻辑层/传输层已在 README 分层） |
| **本仓教案里的通用学科知识** | `A-数理基础/` `D-控制理论与系统/` `F-愿景与方法论/` 等目录 |
