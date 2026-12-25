# 为什么「给循迹小车套三层壳」而不是「重写它」？

**学科**：功能安全（Functional Safety）/ 运行时保障（Runtime Assurance）
**仓库/模块**：`aicu-app-cane` / `ARCH`（三层壳架构；实现在 `aicu-app-cane/fw` 的 `envelope.c` + `straight_fsm.c`）
**项目锚点**：`aicu-app-cane/fw/src/envelope.h:cv_record_t`（见证壳封套）、`:CV_CONFIG_HASH`（封印策略哈希）、`:cv_emit()`（先封印后上总线）、`aicu-app-cane/fw/src/straight_fsm.h:cv_str_fsm_t`（开放执行模块）、`aicu-app-cane/fw/src/diff_schedule.h:cv_diff_schedule()`（数学安全壳核心判据）；`aicu-app-cane/doc/_reference/doc-history/13-带壳循迹车架构设计-2026-11-19.md` §0–§4
**三层截断位置**：全层
**先修**：无
**建议课时**：25–30 分钟

---

## 0. 你将学到

- 能解释 Simplex 架构三要素（Advanced / Safety / Decision Module）分别在本项目里对应哪个文件，以及为什么**Decision Module 必须独立实现**。
- 能画出三层壳的信息流顺序：封印→安全壳比较→执行，并说清"先封印后上总线"为什么不是"多此一举"。
- 能区分"主控制环可替换"和"安全壳不可替换"各自的边界。
- 能解释为什么 PWM 每拍不入链，但仍能被事后复算验证。
- 能在仓内定位 `cv_emit` 和 `cv_diff_schedule`，并判断某次改动破坏了哪层壳。

## 1. 先建立直觉

你不会因为担心电梯失控而天天爬楼梯，但你坐电梯时**潜意识里知道有个独立于按钮的安全刹车系统**——按钮能让电梯动，但刹车是"另一套东西"，两者互不依赖。如果你重写按钮逻辑时不小心把刹车一起搞坏了，那就是 correlated bug。

这个类比的失效点在：电梯刹车是纯机械的"钢丝绳断了就卡"，我们的安全壳是**数学判定器**——它比较列差包络，越界就降级或停车。数学比机械更灵活，但灵活意味着更容易被"悄悄改掉"。

没有这层知识会犯的错：直接在循迹小车的主控制循环里加几个 `if` 检查列差，看起来也能降级——但这把"执行"和"安全决策"揉在一起了，一个 bug 就能同时废掉两个功能。这正是 `doc/13` 开篇要修的阶段③高风险点："先动 PWM 再补记录"。

## 2. 核心概念

### 2.1 Simplex 架构：三要素谁管什么

Simplex（单工）架构是 Lui Sha 自 1998 年提出的运行时安全保障模式。它的核心洞察是：

```
Advanced Controller（高级控制器）  —— 高性能、不必可证、可以替换
Safety Controller（安全控制器）    —— 简单、可验证、保守，作为兜底
Decision Module（决策模块）        —— 独立监控安全包络，越界即切换
```

本项目的映射：

```
Advanced Controller  = straight_fsm.c（循迹小车，负责"沿线走得好"）
Safety Controller    = diff_schedule.h 的 E_allow/E_fault 包络比较（简单查表）
Decision Module      = 比较逻辑本身（独立于主控制环实现）
```

**关键纪律**（`doc/13` §3.1）：
1. 主环不得直接写执行器，所有命令过安全壳。
2. Decision Module 与 Advanced Controller **独立实现/独立评审**——防止 correlated bugs 一起绕过。
3. 切换要有滞环（`diff_schedule.h:CV_HYSTERESIS_RATIO=0.3`）。
4. 每次覆盖/切换都要记录上下文——这正是见证外壳的职责。

### 2.2 三层壳的信息流

```
        ┌───────────────────────────────────────────────────────┐
        │  见证外壳（Witness Shell）                              │
        │  envelope.c 链式哈希 + 锚点 + config_hash 封印          │
        │  · 关键决策先封印后执行（EVT_* 入链）                    │
        │  · 对外：防伪造 + 防篡改（不宣称防劫持）                 │
        └──────────────┬──────────────────────▲──────────────────┘
                       │ 封印后的策略/授权      │ 决策证据（入链）
                       ▼                      │
        ┌───────────────────────────────────────────────────────┐
        │  数学安全壳（Safety Shell = Simplex Safety Controller） │
        │  · |Δ_k| ≤ E_allow       → 死区，放行主控制环             │
        │  · E_allow < |Δ_k| ≤ E_fault → 降档/降速 + 复检           │
        │  · |Δ_k| > E_fault       → 停车/交还                     │
        └──────────────┬──────────────────────▲──────────────────┘
                       │ 受控命令（可降级）      │ 传感器/列差/状态
                       ▼                      │
        ┌───────────────────────────────────────────────────────┐
        │  开放执行模块（Advanced Controller，可替换）              │
        │  straight_fsm.c → 舵机/电机 PWM                         │
        └───────────────────────────────────────────────────────┘
```

**铁律**：`主环出命令 → 安全壳比较列差包络 → 若降级/停车，先 cv_emit 封印事件 → 再向执行器发命令`。

### 2.3 封印策略：为什么 PWM 不入链也能被复算

PWM 是每 10-20ms 的模拟量，逐拍入链会淹没链。`doc/13` §3.4 的解法：

```
PWM 生成器只接受三个输入：
  1. 封印策略（config_hash 绑定列差表 + 控制增益）
  2. 当前列差档（DIFF_STABLE / DIFF_ADJUST / DIFF_FAULT）
  3. 本次授权序号（单调递增）

链里记录的是"进入某档 / 降档 / 停车"这类低频决策事件。
PWM 虽不在链上，但它的**输入被封印绑定**，
事后可由链上事件 + 封印表复算验证。
```

## 3. 关键公式与一个算例

### 3.1 列差包络的三级判据

`diff_schedule.h:cv_diff_schedule()` 的核心：

```c
// 伪代码
if (|Δ_k| > E_fault)    return DIFF_FAULT;   // 停车
if (|Δ_k| > E_allow)    return DIFF_ADJUST;   // 降速/调整
return DIFF_STABLE;                           // 放行
```

### 3.2 手算算例

按 `diff_schedule.h` 的参数，设编码器脉冲读数左 = 120，右 = 128，轮径 65 mm，减速比 90，编码器 11 线：

```
MM_PER_PULSE = π × 65 / (11 × 90) ≈ 0.2063 mm/pulse
Δ_k = (128 - 120) × 0.2063 ≈ 1.65 mm（左轮慢了 8 脉冲）

CV_LOW_E_ALLOW_MM = 5.0 mm
CV_LOW_E_FAULT_MM = 20.0 mm（= 5.0 × FAULT_MULT 4.0）

|Δ_k| = 1.65 mm ≤ E_allow = 5.0 mm
→ DIFF_STABLE，主控制环正常放行，舵机不调
```

如果下一拍 `Δ_k = 8.2 mm`：

```
5.0 < 8.2 ≤ 20.0
→ DIFF_ADJUST，安全壳拦截，先 cv_emit 封印，再以 SLOW 档放行
```

如果 `Δ_k = 23.1 mm`：

```
23.1 > 20.0
→ DIFF_FAULT，安全壳拦截，先 cv_emit(EVT_ENVELOPE) 封印，再发停车命令
```

## 4. 项目里怎么用（锚点逐条）

| 锚点 | 符号 | 对应本文哪条 |
|---|---|---|
| `envelope.h` | `cv_record_t`（`prev_hash` / `hash` / `config_hash` / `payload`） | §2.2 见证外壳的封套结构；`config_hash` 就是封印策略的绑定点 |
| `envelope.h` | `cv_emit()` | §2.2 的"先封印后上总线"——任何降级/停车命令之前必须调这个 |
| `envelope.h` | `CV_CONFIG_HASH`（注释写"占位 cvwhicl，发布前替换"） | §2.3 的封印策略；占位值意味着"当前还没有真正封表"，是硬待办 |
| `diff_schedule.h` | `cv_diff_schedule()`（static inline，纯函数） | §2.1 的 Decision Module；独立于主环实现，只有这个函数能决定 DIFF_* |
| `diff_schedule.h` | `CV_HYSTERESIS_RATIO=0.3` + `cv_diff_is_stable()` | §2.1 纪律 3 的滞环；包络内要持续 N 次才确认稳定 |
| `diff_schedule.h` | `CV_FAULT_MULT=4.0` | E_fault 与 E_allow 的比例关系；注释明写"硬件到货后实测标定" |
| `straight_fsm.h` | `cv_str_fsm_t` | §2.1 的 Advanced Controller 载体；**没有任何安全判定字段**，它只负责"怎么好怎么走" |
| `straight_fsm.h` | `cv_str_tick()` + `CV_STRAIGHT_SPEED_*` | 开放执行模块的输出；速度由主环设定，但**是否能按这个速度跑**由安全壳决定 |
| `vehicle_supervision.h` | `VS_EVT_ENVELOPE` / `VS_EVT_HANDBACK` | 安全壳越界触发的事件类型；W13 工作流 |

**参数为什么取这个值**：`CV_LOW_E_ALLOW_MM=5.0` 是"数学反推定标"（`diff_schedule.h:Δ_12 × K ≈ 5.0`），注释说明"工程建议值 = K 反推值"——数学模型先给一个基准，真机再实测校正。

**改动会破坏什么**：如果在 `cv_str_tick()` 里直接写 `if (delta_k > 20) 停车`，就绕过了 `cv_diff_schedule`——Decision Module 和 Advanced Controller 合在一起，correlated bug 可能同时让两个逻辑失效；如果把 `CV_HYSTERESIS_RATIO` 改成 0，等于取消滞环，包络边界的抖动会反复触发降级/恢复。

## 5. 常见误区

- **误以为**「安全壳就是 if-else 检查列差」→ **实际上**它是**有独立实现、独立评审、有滞环、有封印**的数学控制器——if-else 只是表面，独立实现才是 Simplex 的灵魂。
- **误以为**「Decision Module 可以跟主环写在同一个文件里」→ **实际上**必须物理分离。`doc/13` §3.1 明确要求"独立实现/独立评审"，防止 correlated bugs 一起绕过。
- **误以为**「PWM 不入链就是没记录」→ **实际上**它的**输入**（封印策略 + 档 + 序号）被链上事件间接绑定了。事后用链上的档切换记录 + 封印表，完全可以复算每拍 PWM。
- **误以为**「三层壳都可以替换」→ **实际上**只有 Advanced Controller（straight_fsm）可替换。安全壳的包络阈值和 Decision Module 的判定逻辑是 Simplex 的安全保证，换了等于换了安全论证的根基。
- **误以为**「先动 PWM 再补 cv_emit 也一样」→ **实际上**顺序反了就等于"执行在前、证据在后"，一旦 PWM 已经让车跑出去了，补录的记录不能撤销已经发生的事——这是阶段③的教训。

## 6. 自测题

1. **概念题**：Simplex 架构为什么要求 Decision Module 和 Advanced Controller 必须独立实现？correlated bugs 在这里具体指什么？
2. **概念题**：`CV_CONFIG_HASH` 为什么需要硬件到货后用真实表值重新计算，而不是设计时就拍一个数字？
3. **计算题**：左轮 200 脉冲、右轮 220 脉冲，编码器参数同算例（11 线、1:90 减速、65 mm 轮径），E_allow=5 mm，E_fault=20 mm。算 Δ_k 并判断应该返回哪个 DIFF_*。
4. **计算题**：滞环参数 `CV_HYSTERESIS_RATIO=0.3`，`CV_HYSTERESIS_COUNT=3`。Δ_k 第一次 = 4.2 mm（DIFF_STABLE），第二次 = 3.8 mm，第三次 = 3.4 mm，第四次 = 4.8 mm。`cv_diff_is_stable()` 在这四次分别返回什么？
5. **定位题**：`diff_schedule.h` 里哪一行注释直接写明"硬件到货后以实测标定替换"？`straight_fsm.h` 里 `cv_str_fsm_t` 结构体**没有**哪个字段（这个缺失本身就是架构意图）？

### 参考答案

1. 因为如果两者在同一段代码里，同一个 bug（比如条件判断符号写反）就能同时废掉"执行"和"安全决策"。correlated bugs 在这里指"影响多个独立功能的同一根因 bug"——如果 Advanced 和 Safety 用同一段 `if`，correlated bug 的概率就翻倍了。独立实现意味着两个不同人、两套不同评审，correlated bugs 的概率降到接近零。
2. 因为 `CV_CONFIG_HASH` 绑定的是"当前启用的列差表 + 控制增益"，如果真机标定后 E_allow 从 5.0 变成 4.2 mm，而 config_hash 没跟着改，封印就"封印了一个虚假的表"——事后复算会对不上。占位值 "cvwhicl" 就是"还没定表"的诚实标记。
3. `Δ_k = (220-200) × 0.2063 ≈ 4.13 mm`，在 E_allow（5 mm）之内 → `DIFF_STABLE`。注意差值是 20 脉冲 ≈ 4.13 mm，还没到 5 mm 边界。
4. 滞环收紧到 `5.0 × (1-0.3) = 3.5 mm` 才算稳定。四次读数 4.2/3.8/3.4/4.8：只有第三次 3.4 ≤ 3.5 → 返回 1；其余 > 3.5 → 返回 0。第四次是 4.8，还没到"确认稳定"的标准——滞环防止了"刚好在边界抖动"导致的反复切换。
5. `diff_schedule.h` 第 23-24 行 `CV_FAULT_MULT` 和 `CV_HYSTERESIS_RATIO` 上方注释"硬件到货后以实测标定替换"；`cv_str_fsm_t` **没有**任何 `E_allow` / `E_fault` / 列差相关字段——它只接受外部传入的 `delta_k`，自己不持有安全参数，这就是"开放执行模块不负责安全"的架构意图。

## 7. 延伸阅读

- 仓内：`aicu-app-cane/doc/_reference/doc-history/13-带壳循迹车架构设计-2026-11-19.md`（§0 一句话结论、§2 三层架构总图、§3.1 Simplex 论证、§4 入链事件设计）、`aicu-app-cane/doc/_reference/doc-history/10-列差查表框架与控制路线-2026-11-17.md`（数学安全壳的内核来源）
- 知识库：`CV-FSM03-直行段的三层保底与租约降档.md`（同属三层但聚焦 FSM 层的状态不变量）、`FW-HANDLER01-纯函数handler模式.md`（`cv_diff_schedule` 是纯函数，不持有状态，恰好符合纯函数 handler 模式）
- 经典：Lui Sha *Simplex Architecture for On-line Control Systems*（1998，Simplex 原始论文）；Black-Box Simplex, arXiv:2102.12981（2021，证明可用运行时检查替代对 baseline 控制器的静态验证）
