# 回滚会带走什么：事务边界与「必须留痕」的冲突

**学科**：数据库 / 事务处理与并发控制
**仓库/模块**：`bizflow-server` / `TXN`（事务边界、隔离级别与并发推进）
**项目锚点**：`internal/service/ledger_repo.go:IngestAtomic`、`internal/service/cashier.go:InitFlow`、`internal/service/repo.go:UpdateStep`、`internal/service/hook.go:statStore.InTx`
**三层截断位置**：全层

**先修**：无
**建议课时**：28–30 分钟

---

## 0. 你将学到

- 能背出 ACID 四个字母对应的**具体保证**，并指出哪一条在本项目里被牺牲过。
- 能画出四种隔离级别与脏读/不可重复读/幻读的对应表，并解释 PostgreSQL 的 RR 与 MySQL 的 RR 不是一回事。
- 能解释本项目"先查后插"的并发窗口为什么由唯一索引而不是隔离级别闭合。
- 能复述 T12 中"断链异常工单随事务回滚丢失"的完整因果链，并说明为什么要用第二个事务。
- 能用 Little 定律估算连接池是否成为瓶颈。

## 1. 先建立直觉

银行柜台的取号机。一次业务（存钱）是一个事务：取号、填单、盖章、入账，全部完成才算数；中途撤销，前面填的单子一起作废——这就是"全有或全无"。类比在哪里失效：**"业务作废"与"必须记录有人来过"是相反的要求**。柜员发现你带的是假钞，这笔业务必须拒绝，但"今天有一个人拿假钞来过"这条记录不能跟着业务一起作废。事务只有一个原子域，而这里需要两个方向相反的结果，所以只能拆成两个事务。

本项目如果没有这个认识：`IngestAtomic` 会把"断链必须留痕"写在主事务里，返回断链错误时工单一并被回滚——"断链绝不放行"做到了，"断链必须留痕"静默失效，事后无法举证设备曾提交过一条被篡改的记录。这正是 T12 抓到的 BUG-1。

## 2. 核心概念

### 2.1 ACID

| 字母 | 含义 | 本项目的落点 | 代价 |
|---|---|---|---|
| Atomicity（原子性） | 事务内的写要么全生效要么全不生效 | `InitFlow` 中 `trace_flow` 与 `biz_flow_map` 必须同生同灭 | 回滚会撤销域内一切副作用，包括审计留痕 |
| Consistency（一致性） | 事务把库从一个合法状态带到另一个合法状态 | 唯一索引、外键、`biz_step` 取值 | 约束冲突会让并发请求失败而非排队等待 |
| Isolation（隔离性） | 并发事务互不看到中间状态 | 未显式设置，走 PG 默认（见 2.2） | 隔离越弱，越依赖约束兜底 |
| Durability（持久性） | 提交后即持久 | PG WAL | 提交延迟与 fsync 相关 |

常见误解：把 Consistency 当成数据库自动保证的东西。实际上 C 是**应用写出来的**：`trace_flow` 有流水、`biz_flow_map` 有映射、`work_order` 有对账单，三者的对应关系靠代码与约束维持。

### 2.2 隔离级别与三种读异常

| 级别 | 脏读（dirty read） | 不可重复读（non-repeatable read） | 幻读（phantom read） |
|---|---|---|---|
| READ UNCOMMITTED | 可能 | 可能 | 可能 |
| READ COMMITTED | 不可能 | 可能 | 可能 |
| REPEATABLE READ | 不可能 | 不可能 | 标准允许，实现相关 |
| SERIALIZABLE | 不可能 | 不可能 | 不可能 |

两点必须说清：

- PostgreSQL 的默认级别是 READ COMMITTED；其 REPEATABLE READ 实为**快照隔离**（snapshot isolation），同一事务内看不到其他事务的新提交，因此读不到幻影行，但写偏斜（write skew）仍可能出现。
- MySQL InnoDB 的 REPEATABLE READ 依靠 next-key lock 阻止幻读，与 PG 的实现路径不同；把"RR 没有幻读"当成跨库通用结论会出错。
- 本仓**未在任何位置显式设置隔离级别**（全仓检索 `isolation`/`serializable` 无命中，`internal/db/pg.go` 只做 `gorm.Open` 与连接池设置），因此行为等于 PG 默认 READ COMMITTED。

### 2.3 MVCC 与行锁

PostgreSQL 每行带 `xmin`（创建它的事务）与 `xmax`（删除它的事务）。UPDATE 不原地改，而是写一个新版本并把旧版本标记删除；读操作按事务快照挑"对我可见"的版本。因此：

- 读不阻塞写、写不阻塞读（MVCC 的收益）。
- 但**唯一索引冲突检测不看快照**：当两个事务插入同一唯一键时，后到者会阻塞等待前者提交/回滚，而不是在快照里"看不见"。
- 行锁（`SELECT ... FOR UPDATE`）本仓未使用；并发推进靠 `UPDATE ... WHERE biz_step = expect` 的**乐观锁**（CAS）实现。

数量级直觉：MVCC 的直接代价是死元组（dead tuple）膨胀，需要 autovacuum；长事务会拖住清理水位。

## 3. 关键公式与判据

### 3.1 判据：唯一约束才是并发窗口的闭合器

```sql
-- 先查（快路径）
SELECT * FROM biz_flow_map WHERE client_req_id = ? AND device_id = ?;
-- 未命中 → 插入；两个并发请求可能都走到这一步
INSERT INTO biz_flow_map (...) VALUES (...) ON CONFLICT (client_req_id, device_id) DO NOTHING;
```

READ COMMITTED 下，"先查后插"之间的窗口没有任何读锁保护，第二个请求同样查不到。真正闭合窗口的是唯一索引：它让两个 INSERT 在数据库内部串行化。结论：**这个项目的幂等正确性来自约束，不来自隔离级别**。把级别提到 SERIALIZABLE 也能闭合，但代价是序列化失败需要应用层重试，而唯一索引不需要。

### 3.2 算例：连接池容量（Little 定律）

配置值取自 `configs/config.yaml`：`max_open_conns: 50`、`max_idle_conns: 10`。

```
Little 定律：并发占用量 L = 到达率 λ × 单次持有时间 W
反解：λ_max = L / W = 50 / W
```

- 若单事务持有连接 W = 1.5 ms（3 次往返各 0.3 ms + commit 约 0.6 ms）：`λ_max = 50 / 0.0015 s ≈ 33,300 tx/s`。
- 若某个事务因锁等待升到 W = 50 ms：`λ_max = 50 / 0.05 = 1,000 tx/s`。此时即使 CPU 空闲，请求也会在连接池排队。
- 目标 2,000 tx/s、W = 1.5 ms 时需要的并发连接：`L = 2000 × 0.0015 = 3`。说明 50 个连接对吞吐绰绰有余，**瓶颈一定出现在锁等待或慢 SQL 上**，不在池大小。
- 另一个观察：`max_idle_conns = 10` 远小于 `max_open_conns = 50`，突发流量结束后会关掉 40 个连接，下次突发重新建连（每次 TCP + 认证往返）。这是保守取值，不是缺陷，但扩容时应同步调整。

### 3.3 算例：CAS 的行锁时长

`UpdateStep` 是一条 UPDATE，持行锁的时间约等于该语句执行 + 等待 commit。若 300 tx/s 命中同一租户的同一批行，单行上的串行化程度 = `300 / 1`（每次一行锁）= 300 次/秒对该行的竞争，单次锁持有 0.5 ms 时行占用率 = `300 × 0.0005 = 15%`，仍有余量；升到 2,000 tx/s 时占用率 100%，开始排队。

## 4. 项目里怎么用（锚点逐条）

**4.1 `internal/service/cashier.go:InitFlow` — 回滚被当作控制流**

事务块内插入 `trace_flow`，再以 `ON CONFLICT DO NOTHING` 插 `biz_flow_map`；`RowsAffected == 0` 时 `return errClientReqConflict`，gorm 据此回滚整个事务。**回滚是故意的**：如果只跳过 `biz_flow_map` 而不回滚，会留下一条没有映射的 `trace_flow`（无租户、不可查、不可对账的孤儿流水）。代价是"冲突"必须用哨兵错误表达（`var errClientReqConflict = errors.New(...)`），外层用 `errors.Is` 而非字符串匹配——T10 P1-5 同类修正在 `handler/device_init.go` 也有体现。

**4.2 `internal/service/ledger_repo.go:IngestAtomic` — 一个事务装不下两个相反要求（T12 BUG-1）**

因果链，五步：

1. 事务内做三件事：bizflow 域哈希自洽校验、`VerifyContinuity` 续链判定、写记录 + 更新锚点。
2. 判定断链时构造 `brokenRecordError{rec, reason}` 并 `return`——若此刻在事务内 `CreateWorkOrder`，工单进入了原子域。
3. 返回 error → `gorm.Transaction` 回滚 → 工单与"半写入的链"一起被撤销。
4. 现象：e2e 断言"异常工单不足 0（期望 ≥2）"——篡改明明被拒，却一条留痕都没有。
5. 修法：事务内只判定，把记录与原因装进 `brokenRecordError` 带出；主事务返回后调用 `writeBrokenWorkOrder` 用**独立事务**补写工单。

为什么必须是独立事务：主事务已回滚，若复用同一连接/同一事务句柄，写入要么被撤销、要么因事务已终止而失败。改动它会破坏什么：把工单写回主事务内，等于重新引入 BUG-1，且单测若用不建模回滚的 fake 永远抓不到（T12 的测试范式教训：mock 必须建模快照与回滚）。

**4.3 `internal/service/repo.go:UpdateStep` — 乐观锁而非悲观锁**

`Where("flow_id = ? AND biz_step = ?", flowID, expectStep)`，`RowsAffected == 0` 返回 `ErrStepConflict`。选乐观锁的理由：收银主链路是短事务，冲突概率低；悲观锁（`FOR UPDATE`）会让 MQTT 消费在热流水上排队。代价：冲突方必须自己决定语义——重读一次再判，而不是简单报错。

**4.4 `internal/service/hook.go:statStore.InTx` — 把"守卫 + 累加 + 留痕"收进同一事务**

`CountStatMarks → GetDailyAmount → AddDailyAmount/CreateDailyAmount → WriteStatMark` 全部经同一个 `*gorm.DB` 事务句柄。若不同事务：可能"钱加了但没留痕"（下次重放再加一次）或"留痕写了但钱没加"（这笔永不统计）。`AddDailyAmount` 用 `gorm.Expr("stat_value + ?", delta)` 在库内做加法，避免"读-改-写"丢更新。已知残余：两个并发 hook 同时通过守卫仍可能双累加（`work_order` 无 `(biz_flow_id, order_type)` 唯一索引，且属基础冻结表不可加），这是结构决策缺口，不是编码疏漏。

**4.5 `internal/db/pg.go:NewPostgres` — 连接池只设了两个参数**

`SetMaxOpenConns` / `SetMaxIdleConns`，未设 `SetConnMaxLifetime`。长连接在 PG 侧可能被 `idle_in_transaction_session_timeout` 或网络设备中途断开，取到死连接会报错一次再重试。改动它会破坏什么：不设生命周期不会破坏正确性，只影响故障恢复速度。

## 5. 常见误区

- **误以为**事务内写的东西"总能留下来做证据" → **实际上**回滚会撤销域内一切写，审计留痕必须另开事务。
- **误以为**把隔离级别提到 SERIALIZABLE 就能解决并发重复 → **实际上**它只是把冲突从"重复写入"挪到"序列化失败"，仍需应用层重试；唯一索引更便宜。
- **误以为**"不可重复读"和"幻读"是同一件事 → **实际上**前者是同一行值变了，后者是同一条件的行集合变了；PG 的 RR 挡前者也挡后者（快照），MySQL 的 RR 用锁挡后者。
- **误以为**`RowsAffected == 0` 一定是"记录不存在" → **实际上**它表示"没有行满足 WHERE"，既可能是值不匹配（CAS 失败），也可能是 `ON CONFLICT DO NOTHING` 跳过。
- **误以为**异步 goroutine 里的写不受事务影响 → **实际上**`Complete` 里的 hook 用的是 `context.Background()` 与新连接，与主事务无关；这也是它不能被主事务回滚的原因。

## 6. 自测题

1. 概念：ACID 中哪一条被本项目"故意违反"过？违反了哪一半、保留了哪一半？
2. 概念：为什么 PG 的 REPEATABLE READ 读不到幻影行，却仍可能写偏斜？
3. 计算：`max_open_conns = 50`，单事务持连接 2 ms，理论吞吐上限是多少？若目标 5,000 tx/s，需要多少并发连接（Little 定律）？
4. 计算：一条 UPDATE 语句在 0.4 ms 内持行锁，同一行每秒被 CAS 争用 800 次，行占用率是多少？会排队吗？
5. 定位：`IngestAtomic` 中哪几行属于"事务内只判定"，哪几行属于"独立事务补写"？

### 参考答案

1. 思路：看 BUG-1 的修法。结论：原子性被"拆成两个事务"的方式**部分让渡**——拒绝写入的事务必须完整回滚（A 保留），但"必须留痕"被移出该原子域（用第二个事务保证）。不是违反 ACID，而是承认一个原子域装不下方向相反的两个要求。
2. 思路：快照只作用于读。结论：RR 的快照让本事务看不到并发提交，故无幻影；但两个事务各自基于自己的快照做判断再写不同行，彼此不冲突，约束检查也不报错，于是产生写偏斜（例如"两人同时值班至少一人在岗"被两人同时离职破坏）。
3. 解：`50 / 0.002 = 25,000 tx/s`；`L = 5000 × 0.002 = 10` 个连接。结论：池不是瓶颈，10 个连接足够 5,000 tx/s 的稳态。
4. 解：`800 × 0.0004 = 0.32 = 32%` 行占用率。结论：不排队，但已接近三分之一，若单次锁持有升到 1.25 ms 就达到 100% 饱和。
5. 思路：按"return 之前是否发生写"划分。结论：事务内只判定的是哈希校验、`VerifyContinuity` 与服务返回 `&brokenRecordError{...}` 的分支；`writeBrokenWorkOrder` 及其内部的 `Transaction(func(tx){ CreateWorkOrder })` 属于主事务返回后的独立事务补写。

## 7. 延伸阅读

- 仓内：`docs/T12-端到端联调记录.md` §3.1（BUG-1 完整现象/根因/修法）、`docs/T10-代码审查记录.md` §2 B1 与 §6（事务域副作用的测试范式教训）。
- 仓内代码：`internal/service/ledger_repo.go`、`internal/service/cashier.go`、`internal/service/hook.go`、`internal/db/pg.go`、`deploy/init.sql`。
- 交叉知识：`BZ-IDEM01-幂等性与双层幂等键.md`（唯一约束如何承担幂等）、`F-愿景与方法论/F04-硬软对拍工程学.md`（"模型必须如实反映被测对象"——本项目对应的是"mock 必须建模回滚"，否则单测层看不见事务域 bug）。
- 经典教材：PostgreSQL 官方文档 "Transaction Isolation" 与 "Concurrency Control" 章节；Kleppmann《Designing Data-Intensive Applications》第 7 章。
