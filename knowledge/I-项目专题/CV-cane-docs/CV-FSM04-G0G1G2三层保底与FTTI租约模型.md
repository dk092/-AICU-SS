# 为什么「5 秒 FTTI 上限」不等于「5 秒租约」？

**学科**：功能安全（Functional Safety）/ ISO 26262
**仓库/模块**：`aicu-app-cane` / `FSM`（保底租约与 FTTI 模型；实现在 `aicu-app-cane/fw` 的 `vehicle_supervision.c`）
**项目锚点**：`aicu-app-cane/fw/src/vehicle_supervision.h:vs_layer_t`（G0/G1/G2）、`:vs_policy_t.ttl_ticks`（租约有效期）、`:vs_rc_t`（非零返回码枚举）、`:vs_tick()`（AICU 独立时钟推进）、`:vs_nonce()`（fencing token）、`:VS_EVT_CALLER[]`（事件来源守卫）；`aicu-app-cane/doc/_reference/doc-history/14-保底租约与固定状态机设计-2026-11-19.md` §0–§5
**三层截断位置**：全层
**先修**：`CV-ARCH01-三层壳架构与Simplex安全控制器.md`、`CV-FSM03-直行段的三层保底与租约降档.md`
**建议课时**：25–30 分钟

---

## 0. 你将学到

- 能区分 FTTI（故障容错时间预算）和 lease TTL（租约有效期），并说清为什么后者必须显著小于前者。
- 能解释 G0/G1/G2 三层的写权限差异（谁能改什么），以及为什么 G1 只允许 CPU 申请"档位 ID"而不是阈值数值。
- 能画出 15 条工作流的抢占优先级，并说明 fencing token 如何让"旧租约永远失效"。
- 能解释心跳窗口为什么要设上下限（`hb_min` 和 `hb_max`），以及它与 TTL 的分工。
- 能在 `vehicle_supervision.h` 里定位 `VS_EVT_CALLER[]` 表，并判断某次 L1 调用 L0 事件的结果。

## 1. 先建立直觉

假设你雇佣了一个司机，但你又不信任他的车速判断。你跟他说："我给你 5 秒时间让车跑 5 米直道，过了 5 秒不管路况多好，你都得减速回家。" 然后你又跟他说："在这 5 秒里，你不能直接踩油门到底——你只能选择我预设的三档（慢/中/快），而且档位一选好就锁死，我不同意你不能换。"

这就是 G0/G1/G2 的直觉：G0 是"预设三档"（固化不可改），G1 是"给你 5 秒用中档"（有期限、有限制），G2 是"不管你在不在，前面有墙就踩刹车"（绕过你）。TTL 到期 ≠ 撞墙停车，TTL 到期 = "5 秒到了，必须降回 G0"——这是降级，不是归零。

没有这层知识会犯的错：把 FTTI 上限当租约时长（5 秒直接写进 TTL），或者让 CPU 自己管倒计时。前者导致 TTL 到了车还在撞墙边缘才开始反应（物理上刹不住），后者导致 CPU 挂死时 TTL 永远不归零（看门狗自己喂自己）。

## 2. 核心概念

### 2.1 G0/G1/G2：三层保底的写权限分层

这不是"三档速度"，而是**三档的写权限不同**：

```
G0 固化通用保底
  · 默认态，上电即入
  · CPU 绝对不可改阈值数值
  · CPU 只能"申请使用第 X 档"，不能下发阈值
  · 载体：AICU 硬件比较器 + 固化阈值表

G1 租约保底
  · 软保底，TTL 受限
  · CPU 申请"档位 ID + 有效期"，AICU 批准
  · 阈值由 AICU 查预置档表自己取
  · 载体：AICU 内可加载的预置档 + 独立倒计时

G2 硬触发保底
  · 抢占，绕过 CPU
  · 谁都不能挡
  · 载体：多传感器数值越界直接拉 STBY=0
```

**关键纪律**（`doc/14` §2）：CPU 不下发阈值——它只申请"我要用 G1b 档 3 秒"，AICU 查预置档表自己取阈值。这样即使 CPU 被劫持，也改不动保底数值。

### 2.2 FTTI 是预算，不是数值

ISO 26262 的 FTTI = 故障发生到危险事件的最短时间内，安全机制必须完成检测+反应。它是**预算框架**，不是一个固定数字：

```
FTTI ≈ (剩余距离 - 安全裕度) / 当前速度
     = (5m - 裕度) / 1m/s   → 理论上限 ≈ 5s

必须满足：
  FDTI(检测) + FRTI(反应) < FTTI
可用租约 TTL ≤ FTTI − FDTI − FRTI − 通信延迟 − 执行器延迟
```

`doc/14` §1③ 强调：FTTI 的大头常被滤波、采样等待、总线帧、去抖、机械响应吃掉，真正跑安全代码只占极小部分。所以 5 秒必须扣掉这些预算，实际租约 TTL 应显著小于 5 秒。

### 2.3 抢占优先级与 fencing token

```
G2 硬触发（传感越界/圆点/障碍/用户）    ← 最高，任何时刻抢占，越过 CPU
   ↓ 清除后
G0 固化保底（默认巡航）               ← 兜底，永远在场
   ↑ CPU 申请并经批准、scope 匹配、nonce 新
G1 租约保底（放宽通行）               ← 仅"直行"场景短时存在
```

**抢占铁律**：
1. G2 一到，**无条件**作废 G1（发 fencing，旧 nonce 永久失效）。
2. G1 只在 G0 之上叠加，绝不覆盖 G2。
3. G2 回退只到 G0（Q6→Q0），**绝不自动回 G1**——CPU 必须重新申请。

fencing token 的作用：如果 CPU 被劫持后恶意发回退的 nonce，`vs_inject` 直接返回 `VS_RC_REJECT`，旧租约永远活不回来。

## 3. 关键公式与两个算例

### 3.1 租约有效期的预算分解

```
TTL ≤ FTTI − FDTI − FRTI − T_comm − T_act
```

按 `doc/14` §1③ 的口径，可视距离 5 m，最不利速度 1 m/s：

```
FTTI = 5 m ÷ 1 m/s = 5 s = 5000 ms（这是上限，不是租约）

示例分配：
  FDTI（采样 + 滤波 + 去抖）   600 ms
  FRTI（决策 + 帧编码 + 下发）  400 ms
  T_comm（总线 + 无线）        100 ms
  T_act（电机断电滑行起效）     400 ms
  ---------------------------------
  余量 = 5000 − 1500 = 3500 ms
  取 TTL = 3000 ms（留 500 ms 保护带）
```

### 3.2 心跳窗口的双边界判断

`vs_policy_t` 有三个窗口字段：`hb_window_ticks` / `hb_min` / `hb_max`。当前演示值 1 tick = 100 ms：

```
窗口 = 4 tick = 400 ms
hb_min = 2 → 4 tick 里至少 2 拍心跳（允许连丢 2 拍 ≈ 200 ms 盲区）
hb_max = N → 超频也判故障（防止总线被灌满或节点重启循环）
```

**为什么必须有上限**：只有下限的心跳检测，等价于"只要一直在响就信"。而"一直在响"恰好是总线被灌满、节点在重启循环里空转时的典型症状。下限防"不发"，上限防"乱发"。

### 3.3 算例：预算分解

可视距离 4 m、速度 1.2 m/s、FDTI=500 ms、FRTI=350 ms、T_comm=80 ms、T_act=350 ms、留 10% 保护带：

```
FTTI = 4 ÷ 1.2 ≈ 3.333 s = 3333 ms
扣减 500 + 350 + 80 + 350 = 1280 ms
余量 = 3333 − 1280 = 2053 ms
留 10% 保护带 → ≈ 1848 ms → 工程取 1.8 s TTL
```

## 4. 项目里怎么用（锚点逐条）

| 锚点 | 符号 | 对应本文哪条 |
|---|---|---|
| `vehicle_supervision.h` | `vs_layer_t`（`VS_LAYER_G0/G1/G2`） | §2.1 三层保底的枚举表示，层号 0→2 对应优先级 0→2 |
| `vehicle_supervision.h` | `vs_policy_t.ttl_ticks` | §3.1 的租约有效期；注释明写"演示值，真实毫秒数待硬件 bench 标定" |
| `vehicle_supervision.h` | `vs_tick()` | §2.1 的"AICU 独立时钟"——TTL 倒计时和心跳窗口结算都在这里跑，CPU 参与不了 |
| `vehicle_supervision.h` | `vs_nonce()` + `VS_RC_REJECT` | §2.3 的 fencing token——`vs_inject` 里如果发现 nonce 回退或 config_hash 不符，直接返回 REJECT |
| `vehicle_supervision.h` | `VS_EVT_CALLER[]` | §2.1 的写权限分层具体化——L1 认知层（scene_classifier）**不能**触发 L0 物理层才能触发的事件（如 `VS_EVT_ENVELOPE`、`VS_EVT_TACTILE_DOT`） |
| `vehicle_supervision.h` | `VS_EVT_HB_LOSS` / `VS_EVT_TTL_EXPIRE` | §2.2 的两种降档路径——心跳丢失是**立刻**作废租约，TTL 到期是**兜底**（心跳都没机会报的时候） |
| `vehicle_supervision.h` | `VS_EVT_COUNT = 16`（含 W16 HANDBACK） | 事件总数 16，对应 15 条工作流 + 1 条交还；不是"任意事件都能触发"，每条事件都有 caller 守卫 |
| `vehicle_supervision.h` | `VS_TICK_DEGRADE_TTL` / `VS_TICK_DEGRADE_HB` | §3.2 的两种降档原因区分——事后诊断能知道是 TTL 到期还是心跳丢失 |

**改动会破坏什么**：把 `VS_EVT_CALLER[VS_EVT_ENVELOPE]` 从 1（仅 L0）改成 3（都能），等于让 L1 也能硬停——这就把"物理传感越界"和"认知层判断需要停"混在一起，correlated bug 可能让两者同时失效；把 `hb_max` 设为 0（取消上限），等于允许狂发心跳通过，`VS_EVT_HB_LOSS` 永远触发不了。

## 5. 常见误区

- **误以为**「降级就是停车」→ **实际上**降级是**能力收敛**（G1→G0：速度回落、`E_allow` 收紧），停车是**能力归零**（G2）。把两者混成一个动作，车会一顿一顿地走，反而制造风险。这是 `doc/14` §1① 专门纠正的。
- **误以为**「TTL 由 CPU 自己计时最方便」→ **实际上**CPU 挂死时它自己永远算不出"到期"，TTL 必须跑在 AICU 的独立时钟上。`vs_tick()` 在 `vehicle_supervision.h` 注释里明写"仅 Q2 计时"，CPU 参与不了。
- **误以为**「FTTI=5 秒就是租约=5 秒」→ **实际上**5 秒是上限，必须扣掉 FDTI/FRTI/通信/执行器延迟，剩下的才是租约时长。按示例算下来，5 秒 FTTI 的可用租约只有 3 秒——那 2 秒的差距全被检测和响应吃掉了。
- **误以为**「心跳只要有就算活着」→ **实际上**窗口是双边判据，只有下限的心跳检测可以被"高频灌包"骗过。
- **误以为**「G2 清除后自动回 G1」→ **实际上**G2 回退只到 G0（Q6→Q0），CPU 必须重新申请租约。这是防止"G2 抢占后回到被劫持的 G1"。

## 6. 自测题

1. **概念题**：`VS_EVT_CALLER[VS_EVT_ENVELOPE] = 1` 是什么意思？为什么 `VS_EVT_ENVELOPE`（列差超故障阈）只能由 L0 触发，不能由 L1？
2. **概念题**：G0/G1/G2 三层里，哪一层的阈值是"CPU 一辈子改不动"的？为什么？
3. **计算题**：可视距离 4 m、速度 1.2 m/s，FDTI=500 ms、FRTI=350 ms、T_comm=80 ms、T_act=350 ms，留 10% 保护带。算 FTTI 和 TTL 各是多少。
4. **计算题**：`hb_window_ticks=6`、`hb_min=3`、`hb_max=0`（取消上限），1 tick=100 ms。窗口内收到 8 次心跳（超频），`vs_tick` 会返回什么？如果 `hb_max` 设为 6 呢？
5. **定位题**：`vehicle_supervision.h` 里哪个字段是 fencing token？`vs_inject` 里如果发现 nonce 回退，返回什么枚举值？

### 参考答案

1. 1 表示"仅 L0 物理层可触发"。列差超故障阈是**物理传感直接触发的硬事实**，不经过认知层判断——如果让 L1 也能触发，认知层判断"需要停"和物理"必须停"就混在一起了，correlated bug 可能同时废掉两者。这是"Decision Module 独立实现"原则在分层守卫上的具体化。
2. G0 固化保底的阈值——CPU 绝对不可改。因为 G0 是"CPU 不在也能成立"的那一层，它的参数一旦可被软件写，断网/被劫持就等于失去保底。`doc/14` §2 明确写"CPU 只能申请使用某预置档 ID，不能下发阈值数值"。
3. FTTI = 4 ÷ 1.2 ≈ 3.333 s = 3333 ms；扣减 500+350+80+350 = 1280 ms → 余量 2053 ms；留 10% 保护带 → **≈ 1848 ms**，工程上取 **1.8 s**。
4. `hb_max=0` 等于取消上限（或者说代码里不做上限检查），收到 8 次心跳虽然超频但**不会被判故障**——这正是误区"误以为心跳只要有就算活着"的后果。如果 `hb_max=6`，8 > 6 → **会被判超频故障，返回 `VS_TICK_DEGRADE_HB`**，租约作废。
5. `vs_t.nonce` 是 fencing token；`VS_RC_REJECT` 是 nonce 回退时的返回值（表示"拒绝执行，旧租约永远失效"）。

## 7. 延伸阅读

- 仓内：`aicu-app-cane/doc/_reference/doc-history/14-保底租约与固定状态机设计-2026-11-19.md`（§0 结论先行、§1 三处机制精修、§2 三层保底定义、§3-§5 工作流与抢占）、`aicu-app-cane/doc/_reference/doc-history/15-参考标准落地工作计划-2026-11-19.md`（ISO 26262 FTTI 来源）
- 知识库：`CV-FSM03-直行段的三层保底与租约降档.md`（同主题，讲的是 FSM 层状态不变量；本文讲的是租约物理意义和 FTTI 预算）、`CV-ARCH01-三层壳架构与Simplex安全控制器.md`（Decision Module 独立性是本文 caller 守卫的源头）
- 经典：ISO 26262:2018（FTTI/FDTI/FRTI 定义）；Martin Kleppmann *How to do distributed locking*（lease + fencing token 模式，与本文 G1 租约同构）
