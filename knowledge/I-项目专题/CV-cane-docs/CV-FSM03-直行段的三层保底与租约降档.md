# 为什么「直行段」不是一个描述，而是一段有租约的状态？

**学科**：功能安全（Functional Safety）/ 可靠性工程（AUTOSAR WdgM 三监督）
**仓库/模块**：`aicu-app-cane` / `FSM`（保底租约与固定状态机；实现在 `aicu-app-cane-fw`）
**项目锚点**：`aicu-app-cane/fw/src/vehicle_supervision.h:vs_layer_t`（G0/G1/G2）、`:vs_state_t`（Q0–Q6）、`:vs_event_t`（W01–W15）、`:vs_policy_t`（`hb_window_ticks` / `hb_min` / `hb_max` / `ttl_ticks` / `debounce_ticks`）；`aicu-app-cane/fw/src/straight_fsm.h:cv_str_state_t` 与 `CV_STRAIGHT_US_SLOW_CM` / `CV_STRAIGHT_US_STOP_CM` / `CV_STRAIGHT_US_RECOVER_CM`；`aicu-app-cane/doc/_reference/doc-history/14-保底租约与固定状态机设计-2026-11-19.md` §1–§4
**三层截断位置**：全层

**先修**：`CV-FSM01-双层状态机与模式切换联锁.md`、`CV-FSM02-安全层的不可降级性与熔断.md`
**建议课时**：25–30 分钟

---

## 0. 你将学到

- 能解释为什么「只在直行段解放双手」这句话，在产品规格里必须翻译成**一段有准入、有期限、可被抢占的状态**。
- 能区分**降档**与**停车**，并说清「TTL 一到就停」为什么反而更危险。
- 能用 `TTL ≤ FTTI − FDTI − FRTI − 通信 − 执行` 的预算式子，把「3 秒」算出来，而不是拍出来。
- 能解释心跳窗口为什么要设**下限和上限两个边界**。
- 能在仓内定位 `VS_Q5_DEGRADE_G0` 与 `STR_SLOW` / `STR_STOP` 的差别，并判断某次改动破坏了哪条不变量。

## 1. 先建立直觉

共享单车不是「你骑上就能走」，而是「扫码 → 解锁 → 计费周期 → 到点自动落锁」。**车一直在待命，但「允许被你骑」是一个有时限的授权状态**，而不是车的固有属性。

这个类比的失效点在：单车超时不落锁只是扣钱，我们的车超时不降档是**继续以放宽的速度往前走**。授权失效必须等价于能力收敛，而不是等价于停车。

没有这层知识会犯的错：把「直行段」写进说明书当成一句场景描述，于是无论 CPU 是否还活着、地图是否还对得上、用户手是否还在杆上，车都按同一套放宽参数跑。这正是 `doc/14` 开篇要修的第一处：「5 秒后保底自己降级」被拍成「5 秒后停车」。

## 2. 核心概念

### 2.1 三层保底：谁可以被谁关掉

```
G0 固化保底   上电即入 · 只读 · 阈值表预置在硬件里      CPU 只能「用哪一档」，不能改数值
G1 租约保底   CPU 申请 · 有 TTL · 可提升通行能力        CPU 只能申请「档位 ID + 有效期」
G2 硬触发保底 传感器数值越界直接拉停 · 绕过 CPU          谁都不能挡
```

关键不是「三档速度」，而是**三档的写权限不同**：G0 的参数 CPU 一辈子改不了，G1 的参数 CPU 只能引用预置档、不能下发阈值，G2 直接不经过 CPU 的判断链。

`doc/14` §2 把这条写成一句纪律：**CPU 不下发阈值**。理由是断网/被劫持时，能改参数的那一层就是最脆弱的那一层。

### 2.2 直行段 = 复合状态，不是布尔位

```
Q0 IDLE_G0      G0 × IDLE      未武装
Q1 CRUISE_G0    G0 × STRAIGHT  固化保底巡航（默认态）
Q2 CRUISE_G1    G1 × STRAIGHT  租约生效的放宽巡航  ← 「解放双手」真正发生在这一段
Q3 STEER_G0     G0 × STEERING  大弯纠偏（scope 失配已先降档）
Q4 SLOW_G0      G0 × SLOW      近距障碍前的减速过渡
Q5 DEGRADE_G0   G0 × STRAIGHT  TTL 到期降档后的保守巡航（≠ 停）
Q6 HARDSTOP_G2  G2 × STOP      硬触发断电滑行，锁死等人
```

两条不变量把 30 种「层 × 驱动」组合砍到 7 个合法组合：

```
G2 ⇒ STOP        硬触发必然断电滑行
G1 ⇒ STRAIGHT    租约只声明直行 scope，要转向必须先降回 G0（即 Q2 不能直接变 Q3）
```

第二条是「直行段」这个词真正落地的地方：**它不是地理范围，是一份能力契约**——租约里写了「直行」，那么任何要转向的意图都必须先放弃租约。

### 2.3 四个时间量，各自管一件事

| 量 | 管什么 | 谁的错会导致它失效 |
|---|---|---|
| FTTI（故障容错时间间隔） | 从故障发生到「必须已进入安全状态」的总预算 | 最不利工况取值：速度越快、弯越大，可反应距离越短 |
| TTL（租约有效期） | CPU 这次授权最晚到什么时候失效 | 若由 CPU 自己计时，CPU 挂死时 TTL 永不归零 |
| 心跳窗口（alive） | CPU 是否还活着，且在**正常节奏**上活着 | 只看「有没有心跳」会被「疯狂发心跳」骗过 |
| 去抖 `debounce_ticks` | 越界信号抖动多久才算真 | 去抖太长会吃掉 FTTI 预算 |

## 3. 关键公式与两个算例

### 3.1 TTL 不是「感觉安全」的秒数

```
TTL ≤ FTTI − FDTI − FRTI − T_comm − T_act
```

- FTTI：故障容错时间间隔（s）
- FDTI：故障检测时间间隔，含采样、滤波、去抖（s）
- FRTI：故障响应时间间隔，含总线帧、决策、命令下发（s）
- T_comm / T_act：通信与执行器机械响应（s）

**算例（按 `doc/14` §1 ③ 的口径）**：可视距离 5 m，最不利速度 1 m/s，则

```
FTTI = 5 m ÷ 1 m/s = 5 s = 5000 ms     （这是上限，不是租约）
```

示例分配（**为演示预算结构而设，不是标定值**）：

```
FDTI（雷达/ToF 采样 + 滤波 + 去抖）   600 ms
FRTI（决策 + 帧编码 + 下发）          400 ms
T_comm（总线 + 无线）                 100 ms
T_act（电机断电滑行起效）             400 ms
---------------------------------------------
余量 = 5000 − 1500 = 3500 ms
取 TTL = 3000 ms（留 500 ms 保护带）
```

结论：**「5 秒」是物理上限，「3 秒」才是可用的租约**。这两个数差的那 2 秒，全被检测与响应吃掉了——这也是 `doc/14` 特别强调「大头常被滤波、采样等待、总线帧、去抖、机械响应吃掉」的原因。

### 3.2 心跳窗口的双边界

`vs_policy_t` 给了三个字段：`hb_window_ticks`、`hb_min`、`hb_max`。设 `1 tick = 100 ms`（见 `vehicle_supervision.h` 文件头注释）：

```
窗口 = 4 tick = 400 ms
窗口内允许心跳次数 ∈ [hb_min, hb_max]
若 hb_min = 2：4 个 tick 里至少 2 拍 → 允许连丢 2 拍（≈200 ms 盲区）
若 hb_max 有上限：疯狂发心跳同样判故障（堵塞 / 重放 / 时钟异常）
```

**为什么必须有上限**：只有下限的心跳检测，等价于「只要一直在响就信」。而「一直在响」恰好是总线被灌满、节点在重启循环里空转时的典型症状。下限防「不发」，上限防「乱发」。

**与 TTL 的分工**：心跳丢失是**立刻**作废租约（不等 TTL 自然到），TTL 到期是**兜底**（心跳都没机会报的时候，时间自己会说话）。

## 4. 项目里怎么用（锚点逐条）

| 锚点 | 符号 | 对应本文哪条 |
|---|---|---|
| `vehicle_supervision.h` | `vs_layer_t`（`VS_LAYER_G0/G1/G2`） | §2.1 三层保底，层枚举就是写权限的分层 |
| `vehicle_supervision.h` | `vs_state_t`（`VS_Q0_IDLE_G0` … `VS_Q6_HARDSTOP_G2`） | §2.2 七个复合状态；注意 `VS_Q5_DEGRADE_G0` 的 drive 是 `STRAIGHT` |
| `vehicle_supervision.h` | `vs_drive_t` 与注释「不变量：G2⇒STOP；G1⇒STRAIGHT」 | §2.2 两条不变量，注释里直接写死了 |
| `vehicle_supervision.h` | `vs_event_t`（`VS_EVT_TTL_EXPIRE` / `VS_EVT_HB_LOSS` / `VS_EVT_ARM` …，共 15） | 15 条固定工作流 W01–W15；事件名就是允许被外部触发的全部入口 |
| `vehicle_supervision.h` | `vs_policy_t`（`hb_window_ticks` / `hb_min` / `hb_max` / `ttl_ticks` / `debounce_ticks`） | §2.3 四个时间量；注释明写「演示值，真实毫秒数待 bench 标定」 |
| `vehicle_supervision.h` | `vs_rc_t`（`VS_RC_REJECT` / `VS_RC_EMIT_FAIL`） | 非法转移**拒绝**、入链失败**拦截**：两种失败不等价，不能合成一个 `-1` |
| `straight_fsm.h` | `cv_str_state_t`（`STR_IDLE` / `STR_STRAIGHT` / `STR_STEERING` / `STR_SLOW` / `STR_STOP`） | §1 的「降档 ≠ 停车」在 MVP 层的对应：`STR_SLOW` 是降档，`STR_STOP` 才是停 |
| `straight_fsm.h` | `CV_STRAIGHT_US_SLOW_CM=50` / `CV_STRAIGHT_US_STOP_CM=30` / `CV_STRAIGHT_US_RECOVER_CM=60` | 三级阈值 + 10 cm 回差，等价于 D02 的滞回：50→30 收紧、60 才恢复 |
| `doc/14` §1 ①②③ | — | 三处机制精修：降档/停车分开、TTL 用 AICU 独立时钟、5 s 是 FTTI 上限 |
| `doc/14` §4 | Q0–Q6 表 / 15 工作流 | 与 `vs_state_t`、`vs_event_t` 一一对应，改动必须两边同时改 |

**参数为什么取这个值**：`CV_STRAIGHT_SPEED_DEFAULT=60 cm/s`、`MAX=80`，注释给的依据是「真实导盲犬 0.8–1.2 m/s；上交电子导盲犬默认 0.6–0.8」。所以 MVP 取**下沿**——安全优先，而不是取中位。

**改动会破坏什么**：把 `CV_STRAIGHT_US_STOP_CM` 调小（比如 30→15），等于把停车距离压到 15 cm，而 `T_act` 未变，物理上刹不住；把 `hb_max` 去掉，等于允许「狂发心跳」通过，`VS_EVT_HB_LOSS` 永远触发不了。

**一处必须交代的口径矛盾**：`straight_fsm.h` 注释写「5 Hz = 120 ms/tick」，但 5 Hz 对应 200 ms，120 ms 对应约 8.3 Hz。两个数不自洽，**以代码里的常量为准，注释按实测定**；同理 `vehicle_supervision.h` 的「1 tick = 100 ms」是演示值，真机要按 `rc_tick_ms` 换算。凡是跨文件引用 tick 的地方，先确认 tick 的毫秒定义，再算秒数。

## 5. 常见误区

- **误以为**「降级就是停车」→ **实际上**降级是**能力收敛**（G1→G0：速度回落、`E_allow` 收紧），停车是**能力归零**（G2）。把两者混成一个动作，车会一顿一顿地走，反而制造风险。
- **误以为**「TTL 由 CPU 自己计时最方便」→ **实际上**CPU 挂死时它自己永远算不出「到期」，TTL 必须跑在 AICU 的独立时钟上，CPU 只能申请、不能续期。
- **误以为**「心跳只要有就算活着」→ **实际上**窗口是双边判据，只有下限的心跳检测可以被「高频灌包」骗过。
- **误以为**「直行段是地理范围」→ **实际上**它是 `G1 ⇒ STRAIGHT` 这条不变量：租约里声明了直行 scope，任何转向意图都必须先降回 G0。
- **误以为**「15 条工作流是穷举」→ **实际上**它是**允许的转移白名单**；不在表里的转移被 `VS_RC_REJECT` 拒绝并强制入链，白名单之外不等于「未定义」，等于「非法」。

## 6. 自测题

1. **概念题**：`VS_Q5_DEGRADE_G0` 与 `VS_Q6_HARDSTOP_G2` 都是「出事了之后」的状态，二者在「谁还能把车开起来」这一点上有什么区别？
2. **概念题**：为什么 G0 的阈值必须固化在硬件里，而 G1 只允许 CPU 引用「档位 ID」？
3. **计算题**：可视距离 4 m、最不利速度 1.2 m/s，FDTI=500 ms、FRTI=350 ms、T_comm=80 ms、T_act=350 ms，求 TTL 上限；若再留 10% 保护带，实际 TTL 取多少？
4. **计算题**：`hb_window_ticks=6`、`hb_min=3`，1 tick=100 ms，心跳周期按 1 tick 发一次。允许连续丢几拍而不降档？这段盲区是多少毫秒？
5. **定位题**：代码里哪一行注释直接写了「不变量：G2⇒STOP；G1⇒STRAIGHT」？同一文件里，哪个枚举值与「TTL 到期」这个事件一一对应？

### 参考答案

1. Q5 只是**降档**：回到 `G0 × STRAIGHT`，车继续平稳走，系统仍处于「可用」；Q6 是**断电滑行 + 锁死**，必须等人工介入（`VS_EVT_CLEAR` 只回 `Q0`，且不自动重启）。区别不是速度，而是**是否需要人来重新授权**。
2. 因为 G0 是「CPU 不在也能成立」的那一层，它的参数一旦可被软件写，断网/被劫持就等于失去保底；G1 是「软件申请、硬件批准」的层，CPU 只能表达「我要用哪一档、用多久」，阈值由 AICU 查预置表自己取，所以即使 CPU 被控制也改不动数值。
3. FTTI = 4 ÷ 1.2 ≈ 3.333 s = 3333 ms；扣减 500+350+80+350 = 1280 ms → 余量 2053 ms；留 10% 保护带 → **≈1848 ms**，工程上取 **1.8 s**。
4. 窗口 6 tick = 600 ms，按 1 tick 一拍应有 6 拍，最少 3 拍 → 允许连丢 **3 拍 = 300 ms**。
5. `aicu-app-cane/fw/src/vehicle_supervision.h` 中 `vs_drive_t` 上方注释「不变量：G2⇒STOP；G1⇒STRAIGHT」；对应事件为 `VS_EVT_TTL_EXPIRE`（W04），到期后落到 `VS_Q5_DEGRADE_G0`。

## 7. 延伸阅读

- 仓内：`aicu-app-cane/doc/_reference/doc-history/14-保底租约与固定状态机设计-2026-11-19.md`（三处机制精修、G1 租约帧结构、15 工作流）、`aicu-app-cane/doc/_reference/doc-history/15-参考标准落地工作计划-2026-11-19.md`（WdgM 三监督规格来源）、`aicu-app-cane/doc/_reference/doc-history/16-开发映射与硬件门禁-2026-11-19.md`
- 知识库：`CV-FSM01-双层状态机与模式切换联锁.md`、`CV-FSM02-安全层的不可降级性与熔断.md`、`D02-滞回系统稳定性.md`（50/30/60 cm 回差同源）、`H06-事件分级与升级链.md`（「谁在等」决定升级路径）
- 经典：AUTOSAR *Watchdog Manager*（WdgM）规范中的 alive / deadline / logical 三监督；ISO 26262 中的 FTTI 与安全状态（具体条款版本以现行标准为准，本文不引条号）
