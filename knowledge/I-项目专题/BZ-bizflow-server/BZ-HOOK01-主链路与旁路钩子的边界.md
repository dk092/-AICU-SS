# 收银不能等保险：主链路与旁路钩子的边界

**学科**：软件工程 / 事务边界与最终一致性（transaction boundary, eventual consistency）
**仓库/模块**：`bizflow-server` / `HOOK`（后置钩子链、异步执行与幂等留痕）
**项目锚点**：`internal/engine/hook.go:HookChain`、`internal/service/hook.go:HookChainImpl.Run`、`internal/service/cashier.go:CashierEngineImpl.Complete`、`internal/service/hook.go:StatHook.AfterComplete`、`docs/T10-代码审查记录.md`（红线 #9）
**三层截断位置**：全层

**先修**：`BZ-IDEM01-幂等性与双层幂等键.md`、`BZ-TXN01-数据库事务与隔离级别.md`
**建议课时**：28–30 分钟

---

## 0. 你将学到

- 能给出四条判据，判定一个副作用该进主链路（同步、同事务）还是旁路（异步、可重试）。
- 能解释异步 goroutine 的三条纪律：为什么必须 `recover`、为什么必须用独立 `context`、为什么必须幂等留痕。
- 能算出"旁路同步执行"如何把外系统的尾部延迟变成收银成功率问题。
- 能说清 `count-then-act` 型幂等的残余竞态，以及"基础冻结表不能加唯一索引"带来的结构性限制。
- 能定位本仓主链路与旁路的分界线在哪一行代码。

## 1. 先建立直觉

餐厅结账。顾客付钱、你打发票——这是主链路，必须当场成功，失败就整笔重来。店里之后再去后台入账、报税、给保险报备——这是旁路，顾客不该站在收银台等"报税成功"才能走。

类比在哪里失效：旁路失败**不能就这样算了**。餐厅可以明天补报税，但"少报的税"和"已经收的钱"之间必须有账可查；否则异步只是把错误藏进了夜里。所以旁路必须配两条腿：**可重试（幂等）+ 有留痕（工单）**。少任何一条，异步就是甩锅。

没有这个知识会犯的错：把保险接口同步写在 `Complete` 里。保险端一旦抖动（尾部 2% 请求超 2 秒），收银端的超时率就跟着变成 2%——**外部系统的故障变成了自己的收银故障**，且每一笔失败都要顾客重排队。

## 2. 核心概念

### 2.1 主链路 vs 旁路：四条判据

| 判据 | 归主链路 | 归旁路 |
|---|---|---|
| 若失败，用户重试整笔请求会不会造成错账 | **会** → 主链路 | 不会 → 旁路 |
| 是否依赖外部系统（保险、税、第三方接口） | 不依赖 | **依赖** |
| 能否由「交易主键 + 幂等键」重建 | 不能重建 | **能重建** |
| 延迟是否进入用户等待预算 | **是** | 否 |

本仓的切分：主链路 = `trace_flow` + `biz_flow_map` 两次写入（同一事务）；旁路 = 保险 → 统计 → 对账三条 hook。

### 2.2 三种一致性强度，别混用

- **强一致**（主链路）：交易是否成立、金额是多少——必须当场确定，且是唯一真值。
- **最终一致**（旁路）：保险是否已投、统计是否已累计——允许有界延迟，但必须收敛。
- **可判定**（对账）：把"最终"变成"能查"的手段。对账不是一致性保证，它是**发现不一致的机制**；没有对账的最终一致，等于"希望它一致"。

### 2.3 异步 goroutine 的三条纪律

```
go func() {
    defer func() { if r := recover(); r != nil { /* 落 hook_panic 工单 */ } }()   // ① 必须 recover
    _ = chain.Run(context.Background(), bizFlowID)                              // ② 独立 ctx
}()
```

1. **必须 `recover`**：Go 里任何 goroutine 的未捕获 panic 会终止**整个进程**，不是只死那个 goroutine。一次 hook 的空指针就能带走整个收银服务。
2. **必须独立 `context`**：请求的 ctx 在 handler 返回时被 cancel。异步链若沿用请求 ctx，所有 DB 调用立刻返回 `context canceled`——表现为"钩子全灭但主链路看起来正常"，最难排查的一类故障。
3. **必须幂等 + 留痕**：异步意味着至少一次（at-least-once）语义，重试是常态而不是异常。

### 2.4 `count-then-act` 幂等：它不是锁

三条 hook（insurance / stat / reconcile）用的是同一个模式：

```
查 work_order 有没有 (biz_flow_id, order_type=?) 留痕
    有 → 跳过
    无 → 执行副作用 + 写留痕
```

这是**乐观检查**，不是互斥。两个并发执行者可能同时查到"无"，然后都执行副作用。要真正互斥，需要 `(biz_flow_id, order_type)` 上的唯一索引——而 `work_order` 是基础冻结表，红线 #1 不允许加索引/改结构。这个差额被记录在 `docs/T10-代码审查记录.md`（B1 修复说明里的"残余限制"），属于**结构决策待拍板**，不是被遗忘的 bug。

## 3. 关键公式与算例

### 3.1 算例一：旁路同步执行如何吃掉收银预算

设设备端等待预算 3,000 ms（设备侧超时设定，本仓未固化，此处仅作算例假设）：

```
落库（trace_flow + biz_flow_map，同事务）      ≈ 15 ms（P50）
保险接口                                       P50 120 ms / P99 800 ms / 尾部 2% 超过 2,985 ms

同步方案：设备侧耗时 = 落库 + 保险 → 超过 2,985 ms 的请求必然超时
          设备侧超时率 ≈ 保险尾部比例 ≈ 2%
异步方案：设备侧耗时 ≈ 落库 ≈ 15 ms → 超时率 ≈ 0（只受 DB 影响）
          代价：保险侧有 2% 需要重试，由幂等留痕吸收
```

结论：**同步旁路不会降低故障率，只是把第三方故障率搬运到自己的成功率上**。异步把"外部抖动"从"收银不可用"降级为"旁路积压"。

### 3.2 算例二：`count-then-act` 的并发窗口有多大

设某笔交易的 hook 共执行 2 次（首次 + 一次重试），重试在 0–5 s 内均匀到达；单个 hook 的"查 → 写"间隔 50 ms：

```
两执行者落入同一 50 ms 窗口的概率 = 50 ms / 5,000 ms = 1%
若当日 10,000 笔都有一次重试 → 约 100 笔存在双执行窗口
其中真正双累加的比例还取决于 (查, 写) 的交错，不等于 100 笔全错
```

结论：概率不高，但**金额真值上没有"概率可接受"这种说法**——一旦命中就是当日交易额虚高且无法反向修正。这就是为什么它被列为"结构决策待拍板"而不是"缓解了"。

### 3.3 算例三：金额被重复累计的下限（实测口径）

`docs/T10-代码审查记录.md` 里 B1 的反向验证记录了具体数字：单笔 12.50 元，`StatHook` 连跑 3 次，修复前 `daily_amount` 变成 **37.50**（3 × 12.50）；另一例单笔 99.99 元跑 2 次得到 **199.98**。

```
错误倍数 = 执行次数 n
偏移量   = (n − 1) × 单笔金额
```

结论：这类 bug 不会"差一点"，它是**整数倍放大**。因此判据必须是"幂等可复现"而不是"误差可接受"。

## 4. 项目里怎么用（锚点逐条）

**4.1 `internal/service/cashier.go:CashierEngineImpl.Complete` — 分界线就在这一行**

```go
if err := e.AdvanceStep(ctx, bizFlowID, engine.StepDone); err != nil { return err }
if e.hookChain != nil {
    go func() {
        defer func() { if r := recover(); r != nil { e.writeHookPanicWO(bizFlowID, r) } }()
        _ = e.hookChain.Run(context.Background(), bizFlowID)
    }()
}
return nil
```

- `AdvanceStep` 同步：状态推进失败 → 整笔 `Complete` 失败，设备可重试（CAS 保证不会重复推进）。
- `Run` 异步：钩子失败不影响 `Complete` 的返回值。
- `writeHookPanicWO` 用 5 s 超时的独立 ctx 写 `hook_panic` 工单——**兜底代码自己不能再依赖可能已失效的 ctx**。

**4.2 `internal/engine/hook.go:HookChain` — 契约写在注释里**

```go
// 约束：Run 必须异步执行，不阻塞 Complete 主流程；
// biz_flow_id 幂等允许重试，异常落 work_order 异常工单
```

接口层就声明了执行语义，而不是留给实现者"看情况"。这类约束写在 interface 注释上的原因是：实现会被替换，契约不能。

**4.3 `internal/service/hook.go:HookChainImpl.Run` — 顺序 + 不中断**

```go
for _, h := range c.hooks {
    if err := h.AfterComplete(ctx, bizFlowID); err != nil {
        _ = c.writeAbnormalOrder(ctx, bizFlowID, h, err)   // 落 order_type='abnormal_hook'
        // 继续，不中断
    }
}
return nil
```

- **为什么顺序而非并发**：保险 → 统计 → 对账 有语义依赖（统计读 `BizStep == Done`、对账读金额与状态）。并发执行会让"对账先于统计"的因果颠倒，且故障时无法判断前置是否已完成。
- **为什么不中断**：中断会让第一个故障掩盖后面所有故障，一次只能修一个问题。
- **为什么 `Run` 永远返回 nil**：返回值无人消费（异步），错误已通过工单落地；返回 error 只会诱使调用方误以为"可以同步处理"。

**4.4 `internal/service/hook.go:StatHook.AfterComplete` — 幂等 + 单事务的正确形态**

```go
if tf.BizStep != engine.StepDone { return nil }
return h.store.InTx(ctx, func(tx statTxStore) error {
    cnt, _ := tx.CountStatMarks(ctx, bizFlowID)
    if cnt > 0 { return nil }                 // 已累计，跳过
    ... tx.CreateDailyAmount / tx.AddDailyAmount ...
    return tx.WriteStatMark(ctx, &model.WorkOrder{OrderType: orderTypeStat, Status: "done"})
})
```

三个细节值得抄：

1. 幂等判据是**留痕**，不是 `BizStep`——`done` 之后 `BizStep` 不再变化，用它区分不了"首次"与"重放"（这正是 B1 的病灶）。
2. "查留痕 → 累加 → 写留痕"必须同一事务，否则会出现"钱加了但没留痕"的半应用状态。
3. `order_type` 用常量 `orderTypeStat` 而不是字面量：守卫的"查"与"写"必须同一个值，拼写漂移会让幂等**静默失效**。

**4.5 与红线 #9 的关系**

红线 #9 是"Complete 主流程不阻塞"。它的落点不是"别写慢代码"，而是"旁路不得出现在主链路的调用栈上"。反过来看：如果哪天有人把 `FundRouter.Route` 挪进 `InitFlow` 的同步路径，红线 #9 就被破了，而且不会有人 review 到。

## 5. 常见误区

- **误以为**异步就不用事务 → **实际上**旁路自己的副作用（如把统计累加与留痕）仍需单事务，否则半应用状态比同步失败更难修。
- **误以为**goroutine 里可以沿用请求的 `ctx` → **实际上**handler 一返回 ctx 就 cancel，异步链全部失败，且现象是"日志里一片 context canceled"。
- **误以为**hook 抛错会被框架捕获 → **实际上**未 recover 的 panic 会结束整个进程。
- **误以为**`count-then-act` 就是幂等 → **实际上**它是无锁乐观检查，并发下仍有双执行窗口；真互斥需要唯一索引（本仓受红线 #1 限制）。
- **误以为**异步 = 可以丢 → **实际上**异步 = 允许延迟，不允许消失；留痕工单就是"不许消失"的凭证。

## 6. 自测题

1. 概念：给出四条判据，并各举一个本仓的例子说明它落在哪一侧。
2. 概念：为什么 `Run` 里单个 hook 失败后要"继续执行后续 hook"？如果改成 return，会损失什么？
3. 计算：落库 P50 = 12 ms，保险 P50 = 150 ms、P99 = 900 ms且尾部 2% 超 2,900 ms，设备预算 3,000 ms。同步方案的设备侧超时率约多少？异步方案呢？
4. 计算：单笔 500.00 元被 `StatHook` 重放 4 次，`daily_amount` 会是多少？偏移量占单笔的百分比？
5. 定位：`Complete` 里哪一行把"主链路结束"变成了"旁路开始"？如果 `hookChain` 为 nil 会怎样？

### 参考答案

1. 思路：逐条对照 §2.1。结论：① 重试会不会造成错账——`trace_flow`/`biz_flow_map` 写入会，属主链路；② 是否依赖外部系统——保险/食品险通道依赖，属旁路；③ 能否由 `biz_flow_id` 重建——统计与对账可由快照重建，属旁路；④ 是否进用户等待预算——`InitFlow` 的幂等返回进，hook 不进。
2. 思路：看故障可见性。结论：继续执行保证"一次运行能暴露所有 hook 的故障"，每个故障各落一条 `abnormal_hook` 工单；改成 return 只会暴露第一条，后续 hook 的坏掉要等上一处修完才发现，排查成本成倍上升。
3. 解：同步方案里设备侧耗时 = 落库 + 保险，超过 2,900+12 ms 的请求必然超时 → 超时率 ≈ 保险尾部比例 ≈ **2%**。异步方案设备侧耗时 ≈ 12 ms（P50），超时率接近 0，代价是那 2% 转成旁路重试。注意这里的关键不是"保险慢 900 ms"，而是**尾部 2% 的 2.9 s 直接吃光了 3 s 预算**。
4. 解：`500.00 × 4 = 2,000.00 元`；偏移量 `2,000.00 − 500.00 = 1,500.00 元`，占单笔 **300%**（即 `(n−1) × 100%`，n = 4）。
5. 思路：找 `go func()`。结论：`CashierEngineImpl.Complete` 中 `if e.hookChain != nil { go func() {...}() }` 这一行——`AdvanceStep(Done)` 返回之后、goroutine 启动之前就是分界线。`hookChain == nil` 时直接跳过：主链路照常成功，但保险/统计/对账全部不发生（静默缺失），因此生产装配必须保证非 nil，否则会得到"收银通了、账没有"的状态。

## 7. 延伸阅读

- 仓内：`docs/T10-代码审查记录.md`（红线 #9 与 B1 的完整修复记录、残余竞态的原始表述）、`docs/T12-端到端联调记录.md`（真 PG/Redis/EMQX 下钩子与幂等的运行时证据）、`BizFlow第一阶段抽象层interface定义草案.md`（"钩子异步、不阻塞 Complete"的定稿理由）。
- 交叉知识：`BZ-IDEM01-幂等性与双层幂等键.md`（`biz_flow_id` 与 `client_req_id` 两层幂等的分工）、`BZ-TXN01-数据库事务与隔离级别.md`（半应用状态与事务作用域）、`BZ-TEMP01-时点快照与当前态的双表拆分.md`（钩子为什么能从快照重建）、`A06-货币金额的定点表示.md`（被重复累计的正是定点金额真值）。
- 经典：MySQL/PostgreSQL 官方文档中 `ON CONFLICT` / 唯一约束与"读-改-写"竞态； transactional-outbox 模式（把副作用意图与状态变更写在同一事务，再由投递器异步执行）——本仓的 `work_order` 留痕是它的轻量近似。
