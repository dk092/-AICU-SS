# ss-balance-v1 原理图说明 + 宪法映射

`| EN: ss-balance-v1 Schematic Note + Constitution Mapping`

> 本文档把 `hardware/ss-balance-v1/` 的物理电路（LM358 滞回比较器 + RC 积分 + 8 路热敏分压）
> 与 AICU-SS 宪法（`specs/aicu_neuron_interface.h` + `specs/aicu_synapse_interface.h`）做
> **逐字段的设计层印证**，明确区分"物理实现"和"宪法抽象"的对应关系。物理实现在硬件层
> 已经存在（¥25 手工板），宪法抽象是 v0.1 种子期的稳定接口。两者的映射是 F-01~F-03 重构
> 的设计依据。
>
> `| EN: This document provides field-level design corroboration between the physical circuit
> under hardware/ss-balance-v1/ (LM358 hysteresis comparator + RC integrator + 8-channel
> thermistor divider) and the AICU-SS constitution (specs/). It clearly distinguishes physical
> implementation from constitutional abstraction. The mapping below is the design basis for
> the F-01~F-03 refactor.`

> 参考：`hardware/ss-balance-v1/BOM.md`（元件清单）、
> `hardware/ss-balance-v1/schematic.md`（电路拓扑）、
> `firmware/ss-balance-v1/aicu_bal.c`（固件实现的交叉判决）、
> `doc/B15-SYNAPSE_SPEC_MAPPING.md`（突触映射参照）。

---

## 1. 电路总览

`| EN: 1. Circuit Overview`

ss-balance-v1 是一个最小 SNN 原型，由**8 路传感器分压** + **RC 积分膜电位** +
**LM358 滞回比较器** + **多路选通** + **ESP32 观测** 组成：

```
  NTC 10kΩ × 8 ─┬─ 10kΩ × 8 ── GND     (8 路分压，每路输出 ~1.65V 正常 / ~2.2V 发热)
                 │
          CD4051 8 选 1 模拟开关        (自动选通，替代手动跳线)
                 │
         ┌───────┴───────┐
         │  RC 积分膜电位  │            R17(100kΩ 可调) + C1(0.1μF)
         │  τ = R·C ≈ 10ms │           (决定膜电位惯性)
         └───────┬───────┘
                 │ (+ 端)
         ┌───────┴───────┐
         │  LM358 滞回比较 │            R18+R19 分压 → V_ref ≈ 2.0V (- 端)
         │  正反馈 R20     │            滞回宽度由 R20 设定
         └───────┬───────┘
                 │
          spike 数字脉冲               (超阈值翻高 → 触发 LED/MOSFET)
                 │
          ESP32 ADC 观测               (GPIO34 读比较器输出，不参与判决)
```

硬件路径（LM358 直接翻）和软件路径（firmware/aicu_bal.c 里的 bal_weigh 模型）
**并行运行**，做交叉验证。

---

## 2. 物理元件 ↔ 宪法接口逐字段映射（核心）

`| EN: 2. Field-level Mapping: Physical Components ↔ Constitution Interface (core)`

> 宪法结构参考 `specs/aicu_neuron_interface.h` 中的 `struct aic_neuron_cfg`
> （`tau` / `threshold` / `reset_level` 三字段）和 `aic_hal_*` 五函数。

### 2.1 `aic_neuron_cfg` 三字段的物理实现

`| EN: 2.1 Physical Implementation of aic_neuron_cfg`

| 宪法字段 | 物理实现 | 计算 / 说明 |
|---------|---------|------------|
| **`tau`** | R17（100kΩ 可调电阻） + C1（0.1μF 陶瓷电容） | τ = R17 × C1 ≈ 100kΩ × 0.1μF = **10ms**。调 R17 可以改变膜电位惯性：调大 τ → 更平滑但反应慢；调小 τ → 反应快但易抖动。这是 RC 电路的一阶特性，**完全由物理元件决定**。 |
| **`threshold`** | R18（33kΩ 上臂） + R19（51kΩ 下臂）分压 | V_ref = 51kΩ / (33kΩ + 51kΩ) × 3.3V ≈ **2.0V**。正常体温（NTC≈10kΩ）分压点 1.65V < 2.0V → 不触发；发热（NTC≈5kΩ）分压点 2.2V > 2.0V → 触发。改 R18/R19 比例可以调阈值。 |
| **`reset_level`** | GND（0V，LM358 输出低电平） | 发放后，LM358 输出翻回低 → 膜电位通过 RC 电路向 GND 衰减 → **自然复位到 0V**。宪法约定默认值，硬件上由电源轨直接提供。 |

### 2.2 `aic_hal_*` 五函数的物理实现

`| EN: 2.2 Physical Implementation of aic_hal_* Five Functions`

| 宪法函数 | 物理实现 | 等价行为 |
|---------|---------|---------|
| `aic_hal_init(cfg)` | 上电 → RC 电容 C1 放电 → 膜电位归零 | 载入配置等价于焊接时选定 R17/C1/R18/R19；运行期无动态重编程。 |
| `aic_hal_feed_input(voltage)` | CD4051 选通一路 → 分压电压注入 RC 积分电路 → C1 充/放电 | **连续积分**：dv/dt = (0 − v)/τ + I_in，其中 I_in 由传感器电压通过分压网络换算。 |
| `aic_hal_check_spike()` | LM358 输出引脚电平读取（数字 0/1） | 同相端（RC 膜电位）> 反相端（V_ref=2.0V）→ 输出翻高（spike=1）；否则低（spike=0）。 |
| `aic_hal_reset()` | 硬件：断电或等待自然衰减；软件：firmware 提供 GPIO 强制放电（预留） | 把膜电位强制拉回 reset_level（0V）。 |
| `aic_hal_read_membrane()` | ESP32 ADC 读 RC 积分输出引脚电压 | 观测膜电位实际波形（调试用）。 |

### 2.3 应用层滞回 ≠ 宪法 threshold

`| EN: 2.3 Application-layer Hysteresis ≠ Constitution threshold`

宪法 v0.1 采用**单阈值**模型（`struct aic_neuron_cfg` 只有 `threshold` 一个阈值字段）。
ss-balance-v1 硬件上用 LM358 的正反馈电阻 R20（100kΩ）引入**滞回**——这是物理电路的
**容错增强**，属于"应用层附加"，不是宪法接口的一部分。

| 实体 | 作用 | 层级 |
|------|------|------|
| R20 正反馈电阻 | LM358 滞回宽度 ≈ 0.2V（上阈值 2.1V / 下阈值 1.9V） | **物理容错**（硬件层） |
| `bal_config.hysteresis` | 应用层复位余量（margin 计算用） | **软件容错**（firmware 层） |
| `aic_neuron_cfg.threshold`（仅 1 个） | 宪法抽象的单阈值 | **宪法接口**（specs 层） |

三者关系：**硬件滞回 + 软件 hysteresis 共同构成"宪法单阈值模型上的双阈值容错"**。
这是种子期的务实选择——先让宪法保持简单，容错由各实现层自主增强。

### 2.4 传感器分压网络 → `aic_hal_feed_input` 的电压源

`| EN: 2.4 Sensor Divider → Voltage Source for aic_hal_feed_input`

每路由一个 NTC 10kΩ B=3950（上接 VCC 3.3V）和一个 10kΩ 固定电阻（下接 GND）组成：

| 状态 | NTC 阻值 | 分压点电压 | 行为 |
|------|---------|-----------|------|
| 正常体温（~36°C） | ≈ 10kΩ | V = 10k/(10k+10k) × 3.3V = **1.65V** | 低于 threshold 2.0V → 不触发 |
| 发热（被手捏热，~45°C） | ≈ 5kΩ | V = 10k/(5k+10k) × 3.3V = **2.2V** | 高于 threshold 2.0V → 触发 |

这个分压点的电压就是 `aic_hal_feed_input(voltage)` 的 `voltage` 参数。CD4051 模拟开关
在 8 路之间轮询，实现"手动跳线"的自动化替代。

### 2.5 双比例式（ratiometric）免疫性：信号链与阈值链同轨

`| EN: 2.5 Ratiometric Immunity: Signal Chain and Threshold Chain Share the Same Rail`

> 本节为 2026-10-17 审计 F6 补记。原设计隐含此免疫性，但无文档记录——后人不知
> 为何这样设计，可能"优化"掉（v2 延后计划 §4.4 行动项"核对参考来源"据此结案）。

ss-balance-v1 的阈值判决有两条链路，**同接 VCC 3.3V、同轨分压**：

| 链路 | 电路 | 随电源波动的行为 |
|------|------|-----------------|
| 信号链（每路） | NTC 10kΩ（上臂，接 VCC）+ 10kΩ 固定（下臂，接 GND） | 分压点电压随 VCC **同比例缩放** |
| 阈值链 | R18 33kΩ（上臂，接 VCC）+ R19 51kΩ（下臂，接 GND） | V_ref = 51/(33+51) × VCC **同比例缩放** |

**免疫性推理链**：VCC 波动（如 −10% → 2.97V）时，信号分压点与阈值参考**同比例下移**，
判决量 `V_signal − V_ref` 的比例关系不变 → 越阈行为不变。对比两种设计的数值检验
（v2 延后计划 §4.4，阈值 2.0V、信号 2.2V、margin 0.2V）：

| 设计 | 低压（2.97V）下信号 | 能否越阈 | 结论 |
|------|--------------------|---------|------|
| 信号比例式 + 阈值独立固定源（bandgap） | 2.2 × (2.97/3.3) = **1.98V** | **否 → 漏检** | margin 0.2V < 电源摆布 0.33V，不足 |
| **信号与阈值均比例式（本设计）** | 2.2→1.98、2.0→1.80 | 是（同比缩放，相对关系不变） | **免疫** |

**两条纪律（防丢失）**：

1. **标记**：本节即免疫性的文档锚点。任何"把 R18/R19 换成独立基准源（bandgap 2.0V）"
   或"信号链改固定源"的改动都会**静默丢失**免疫性——两链不再同轨，且现有 cert
   （软件喂绝对电压、参考系永远完美）**无法发现**这种丢失；
2. **补测（v0.5）**：免疫性的 cert 保障 = T6 欠压变体判据（rail ±10% 下行为不变，
   v2 §5.3 判据表已列）——在比例式阈值进入宪法表达位（v2 开放问题 3）之前，
   靠本节文档 + 人工核对维持。

---

## 3. 信号流

`| EN: 3. Signal Flow`

```
[物理世界]
  ├── NTC 温度变化 → 分压点电压 (0~3.3V 连续模拟)
  │
  ├── CD4051 选通第 k 路 → 注入 RC 积分
  │                         │
  │                         ▼
[膜电位积分]            RC 电路 C1 充/放电 → v(t)
  │                        │
  │                        │ dv/dt = -v/τ + I_in
  │                        │ I_in ≈ v_divider / τ
  │                        │
  │                        ▼
[阈值判决]               LM358 同相端 (+) ← v(t)
  │                     LM358 反相端 (-) ← V_ref = 2.0V
  │                        │
  │                  v(t) > V_ref ? 输出翻高 spike=1
  │                  v(t) < V_ref ? 输出保持低 spike=0
  │                        │
  ├── spike 脉冲 → LED 亮 / 2N7000 MOSFET 驱动外部负载
  │
  └── spike 脉冲 → ESP32 GPIO34 观测 → aic_hal_read_membrane() 交叉验证 ADC 读数
                                        │
                                        ▼
                              firmware/aicu_bal.c
                              bal_weigh() 执行宪法模型判决
                              ← 结果与硬件 LED 交叉比对
```

---

## 4. 双判决路径：硬件 LM358 vs 软件 bal_weigh

`| EN: 4. Dual Decision Path: Hardware LM358 vs Software bal_weigh`

ss-balance-v1 的关键设计是**两条判决路径并行运行**，互不阻塞：

| 路径 | 判决者 | 原理 | 延迟 | 代码位置 |
|------|--------|------|------|---------|
| **硬件路径** | LM358 滞回比较器（纯模拟） | v_RC > V_ref → 数字脉冲直接驱动 LED | τ(10ms) + RC + 比较器传播 < 12ms | `hardware/ss-balance-v1/`（物理实现） |
| **软件路径** | `bal_weigh()`（宪法 LIF 模型） | 数值积分 dv/dt = -v/τ + I_in → 超阈值 spike | 取决于循环步数（~400 × dt=0.01s ≈ 4s 扫描） | `firmware/ss-balance-v1/aicu_bal.c` |

### 4.1 硬件路径（确定性物理）

- **零 CPU 干预**：纯模拟电路，传感器变化 → RC 积分 → LM358 翻转 → LED 亮
- **延迟确定**：主要由 τ = R·C 决定，约 10ms
- **不需要固件**：即使不烧录 ESP32，硬件路径独立工作
- **这就是 AICU-SS "物理确定性反射" 的实物证据**

### 4.2 软件路径（宪法模拟）

`firmware/ss-balance-v1/aicu_bal.c` 的 `bal_weigh()` 函数做的事情：

```c
// 把 bal_config 映射到宪法 aic_neuron_cfg
bal_to_neuron_cfg(&cfg, &g_ncfg);   // ref_voltage→threshold, rc_tau→tau

// 对每一路都跑一遍 LIF 数值积分
for (s = 0; s < BAL_STEPS; s++)
    for (c = 0; c < nchannels; c++) {
        inj = g_voltages[c] / tau;       // 电压 → 注入电流
        aic_lif_step(&neurons[c], inj);   // Euler 积分一步
        if (neurons[c].spiked)            // 超阈值 → spike
            record_anomaly(c);
    }
```

- **验证宪法接口**：证明 `aic_hal_*` 五函数 + `aic_syn_hal_*` 四函数在软件模型里
  行为正确
- **支持多神经元**：8 路并行（硬件只有 1 个 LM358 + CD4051 轮询，软件同时处理 8 路）

### 4.3 交叉验证

`bal_read_comparator()` 函数把 ESP32 ADC 读到的 LM358 实际输出电平返回，
供上层程序对比：**硬件 LED 亮的那一路，软件 bal_weigh 也应该判定为异常**。

| 场景 | 预期 | 不一致说明 |
|------|------|----------|
| 正常体温，无发热 | 硬件 8 路都灭；软件无异常 | 一致 |
| 第 3 路被捏热 | 硬件第 3 路灯亮；软件 anomaly_index=3 | 一致 |
| 温度在 2.0V 附近抖动 | 硬件不闪（滞回）；软件可能误判（单阈值） | **预期差异** → 滞回的价值 |

---

## 5. 元件清单摘要

`| EN: 5. Component Summary`

完整清单见 `hardware/ss-balance-v1/BOM.md`。以下是核心元件在宪法映射中的角色：

| 编号 | 元件 | 宪法映射角色 | 成本 |
|------|------|-------------|------|
| U1 (LM358) | 滞回比较器 × 4 | 物理实现 `aic_hal_check_spike()` | ¥1.4 |
| R17 + C1 | 可调电阻 100kΩ + 电容 0.1μF | **物理实现 `tau`**（RC 时间常数） | ¥0.5 |
| R18 + R19 | 33kΩ + 51kΩ 分压 | **物理实现 `threshold`**（V_ref ≈ 2.0V） | ¥0.2 |
| R20 | 正反馈 100kΩ | 硬件层滞回宽度（应用层容错） | ¥0.1 |
| R1–R8 + R9–R16 | NTC 10kΩ × 8 + 10kΩ × 8 | 8 路分压网络 → **每路 `feed_input` 的电压源** | ¥3 |
| Q1–Q8 (2N7000) | N-MOSFET × 8 | spike 脉冲驱动外部负载 | ¥1.6 |
| D1–D8 + R21–R28 | LED × 8 + 220Ω × 8 | spike 脉冲指示 | ¥2 |
| C2 | 100μF 电解 | 电源去耦 | ¥0.3 |
| U2 (ESP32-S3) | 开发板（可选） | `aic_hal_read_membrane()` ADC 观测 + 软件 bal_weigh | ¥20 |
| U3 (CD4051) | 模拟开关（可选） | 8 路自动选通，替代手动跳线 | ¥1.5 |
| **合计** | | | **≈ ¥25 基础版 / ¥53 增强版** |

---

## 6. 从物理电路到宪法抽象：抽象层次一览

`| EN: 6. Abstraction Layers: Physical Circuit → Constitution`

```
┌──────────────────────────────────────────────────────────────┐
│ 物理层（hardware/ss-balance-v1/）                              │
│   NTC + 10kΩ 分压 → CD4051 → R17·C1 RC 积分 → LM358 → LED     │
│   ↓ 设计层印证                                                 │
├──────────────────────────────────────────────────────────────┤
│ 宪法接口层（specs/）                                           │
│   aic_neuron_cfg { tau=R·C, threshold=V_ref, reset_level=GND } │
│   aic_hal_* 五函数 + aic_syn_hal_* 四函数                       │
│   ↓ 软件实现（firmware/ss-balance-v1/ + tools/ss-sim/）          │
├──────────────────────────────────────────────────────────────┤
│ 应用层（firmware/ss-balance-v1/aicu_bal.{c,h}）                 │
│   bal_config → aic_neuron_cfg 映射                              │
│   bal_feed_channel() → aic_hal_feed_input()                    │
│   bal_weigh() → 8 路 LIF 并行 + synapse weight ×1              │
│   bal_read_comparator() → ADC 交叉验证硬件判决                  │
│   ↓ 交叉验证                                                   │
└──────────────────────────────────────────────────────────────┘
```

> **核心承诺**：在种子期，"宪法接口层"是稳定的；物理层（BOM）和应用层（bal_weigh）
> 可以独立演化，只要它们都实现同一个 `aic_hal_*` + `aic_syn_hal_*` 契约。

---

## 7. 后续 F-01~F-03 重构的设计依据

`| EN: 7. Design Basis for Upcoming F-01~F-03 Refactor`

- **F-01 突触接入**：把 8 路传感器分压改成"突触权重 × 预脉冲 → 注入后神经元膜电位"，
  需要在 CD4051 选通后、RC 积分前插入一个电流镜突触块（参考 `doc/B32-reference-tarski.md`）。
- **F-02 多神经元级联**：增加第二组 RC + LM358 做 fan-in 汇聚，用可调电阻排实现权重。
- **F-03 宪法 HAL 替换**：把 `aic_hal_*` 的实现从"纯软件数值积分"切换到"硬件中断 +
  DMA 触发"，但接口签名不变——这就是宪法的价值。

详见 `doc/C37-DEVELOPMENT_PLAN.md` 与 `doc/C38-STRATEGIC_ROADMAP.md`。

---

Sources:
- `hardware/ss-balance-v1/BOM.md` — 完整元件清单与成本
- `hardware/ss-balance-v1/schematic.md` — 电路拓扑 ASCII 图
- `firmware/ss-balance-v1/aicu_bal.c` — 软件 bal_weigh 实现 + ESP32 ADC 观测
- `firmware/ss-balance-v1/aicu_bal.h` — `bal_config` → `aic_neuron_cfg` 内联映射
- `specs/aicu_neuron_interface.h` — 宪法五函数 + tau/threshold/reset_level 三字段
- `specs/aicu_synapse_interface.h` — 宪法突触四函数 + weight ∈ [-7, +7]
- `doc/B15-SYNAPSE_SPEC_MAPPING.md` — 突触层的"物理 ↔ 宪法"映射参照（本文档神经元层参照同风格）
