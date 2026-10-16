# 原理图与物料清单 — SS-Balance v1（天平寻宝电路）

`| EN: Schematic & BOM — SS-Balance v1 (Balance Treasure-Hunt Circuit)`

> 本文件集中记录 `hardware/ss-balance-v1/` 下的原理图与 BOM，作为 `ss-balance-v1`
> 参考实现的硬件说明。该电路是 AICU-SS "组织期"前的最小 SNN 原型雏形，用 8 路热敏
> 分压 + LM358 滞回比较器演示"天平找钥匙"式的异常检测。
>
> `| EN: This file consolidates the schematic and BOM under hardware/ss-balance-v1/ as the
> hardware note for the ss-balance-v1 reference implementation. The circuit is an early
> minimal-SNN prototype demonstrating "balance finds the key" anomaly detection via
> 8-channel thermistor dividers + an LM358 hysteresis comparator.`

> 说明：本电路当前为**纯硬件判决**演示（LM358 + RC + 分压），尚未接入 `specs/` 宪法
> 的神经元/突触原语。F-01~F-03 的重构目标是把该应用重做为"神经元 + 突触"最小 SNN，
> 详见 `doc/DEVELOPMENT_PLAN.md` 与 `doc/reference-tarski.md` 第 7 节（方向③）。
>
> `| EN: Note: this circuit is currently a pure-hardware-decision demo and does not yet
> use the specs/ constitution. F-01~F-03 refactors it into a neuron+synapse minimal SNN.`

## 一、电路拓扑

`| EN: 1. Circuit Topology`

```
┌─────────────────────────────────┐
│ 8路传感器分压网络                │
│ 热敏电阻R1 ──┬── 10kΩ ── GND 分压点1 → 手动跳线 │
│ 热敏电阻R2 ──┬── 10kΩ ── GND 分压点2 → 手动跳线 │
│ ... ... ...                                  │
│ 热敏电阻R8 ──┬── 10kΩ ── GND 分压点8 → 手动跳线 │
└──── VCC(3.3V) ───────────────────────────────┘
        │
┌───────┴───────┐
│ 8选1手动跳线   │ ← 依次触碰8个分压点
└───────┬───────┘
        │
┌───────┴───────┐
│ RC膜电位       │
│ R17(100kΩ)     │
│ + C1(0.1μF)    │
└───────┬───────┘
        │
┌───────┴───────┐
│ LM358 滞回     │ ← 同相端：RC输出
│ 比较器         │ ← 反相端：R18+R19分压(≈2.0V)
│               │ ← R20正反馈(滞回)
└───────┬───────┘
        │
┌───────┴───────┐
│ LED指示        │ ← 比较器输出直接驱动
│ (异常路亮)     │
└───────────────┘
```

## 二、关键参数计算

`| EN: 2. Key Parameter Calculations`

### 分压网络（正常 vs 发热）

`| EN: Divider Network (normal vs heated)`

- **正常体温（热敏≈10kΩ）：** V_out = 10k/(10k+10k)×3.3V = **1.65V**
- **发热（被手捏热，热敏≈5kΩ）：** V_out = 10k/(5k+10k)×3.3V = **2.2V**

### 参考电压（LM358 反相端）

`| EN: Reference Voltage (LM358 inverting input)`

- R18=33kΩ(接3.3V)，R19=51kΩ(接GND)
- V_ref = 51k/(33k+51k)×3.3V ≈ **2.0V**

### 判决逻辑

`| EN: Decision Logic`

| 分压点电压 | 与 V_ref 比较 | LM358 输出 | LED |
|-----------|--------------|-----------|-----|
| 1.65V(正常) | < 2.0V | 低(0V) | 灭 |
| 2.2V(发热) | > 2.0V | 高(3.3V) | 亮 |

## 三、操作流程（天平称两次找钥匙）

`| EN: 3. Operating Procedure (balance weighs twice to find the key)`

### 第一次称量（粗筛）

`| EN: First weighing (coarse)`

1. 用手捏住第 3 个热敏电阻（模拟第 3 路异常）
2. 用跳线依次触碰 8 个分压点
3. 观察 LED 在哪一路亮起
4. 预期：只有第 3 路 LED 亮

### 第二次称量（验证）

`| EN: Second weighing (verify)`

1. 松开第 3 个，改捏第 6 个
2. 重新走一遍 8 路
3. 预期：只有第 6 路 LED 亮

## 四、数学对应

`| EN: 4. Mathematical Mapping`

| 天平问题 | 电路实现 |
|---------|---------|
| 8 个球 | 8 个热敏电阻 |
| 天平（比较轻重） | LM358 滞回比较器（比较电压高低） |
| 砝码（参考重量） | R18+R19 分压（参考电压 2.0V） |
| 第一次称量 | LM358 第一次比较（超过 2.0V？） |
| 第二次称量 | 滞回复位确认（低于低阈值才解除） |
| 找到钥匙 | 异常路 LED 亮 |

## 五、容错机制

`| EN: 5. Fault Tolerance`

- **RC 膜电位：** 过滤瞬时尖峰（手碰触时的短暂温度跳变）
- **滞回宽度：** 温度在 2.0V 附近抖动时，LED 不会闪烁
- **低阈值复位：** 温度降到 1.8V 以下（约松开 3 秒后）LED 才灭

## 六、物料清单（BOM）

`| EN: 6. Bill of Materials`

### 核心元件

| 编号 | 元件 | 规格/型号 | 数量 | 用途 |
|------|------|----------|------|------|
| U1 | 双运放 | LM358 DIP-8 | 1 | 滞回比较器 |
| Q1-Q8 | N 沟道 MOSFET | 2N7000 TO-92 | 8 | 驱动 LED（可选，LM358 可直接驱动） |
| D1-D8 | LED | 红色 5mm | 8 | 异常指示 |
| R1-R8 | 热敏电阻 | NTC 10kΩ B=3950 | 8 | 温度传感器（模拟 8 个球） |
| R9-R16 | 固定电阻 | 10kΩ 1/4W | 8 | 分压电阻（与热敏配对） |
| R17 | 可调电阻 | 100kΩ 3296W | 1 | 调节 RC 时间常数（膜电位惯性） |
| R18 | 固定电阻 | 33kΩ 1/4W | 1 | 参考电压分压（上臂） |
| R19 | 固定电阻 | 51kΩ 1/4W | 1 | 参考电压分压（下臂） |
| R20 | 固定电阻 | 100kΩ 1/4W | 1 | 正反馈电阻（设定滞回宽度） |
| R21-R28 | 限流电阻 | 220Ω 1/4W | 8 | LED 限流 |
| C1 | 陶瓷电容 | 0.1μF | 1 | RC 膜电位电容 |
| C2 | 电解电容 | 100μF 16V | 1 | 电源去耦 |

### 辅助元件

| 编号 | 元件 | 规格/型号 | 数量 | 用途 |
|------|------|----------|------|------|
| - | 面包板 | 830 孔 | 1 | 实验平台 |
| - | 杜邦线 | 公母各 20 根 | 若干 | 连接 |
| - | 排针 | 2.54mm 单排 | 若干 | 接插件 |
| - | 电池盒 | 2 节 AA(3V) 或 LiPo 3.7V | 1 | 供电 |
| - | 万用表 | 数字 | 1 | 调试测量 |

### 可选升级元件

| 编号 | 元件 | 规格/型号 | 数量 | 用途 |
|------|------|----------|------|------|
| U2 | ESP32-S3 | 开发板 | 1 | 数据观测与记录（不参与判决） |
| U3 | 模拟开关 | CD4051 DIP-16 | 1 | 8 路自动选通 |
| U4 | 数字电位器 | X9C103 DIP-8 | 1 | 软件调节 RC 时间常数 |

### 总成本估算

`| EN: Estimated Total Cost`

- 核心元件：约 15 元
- 辅助元件：约 10 元
- 可选升级：约 35 元
- **基础版总计：约 25 元**

## 七、与宪法原语的对应关系（预研）

`| EN: 7. Mapping to Constitution Primitives (pre-research)`

该硬件演示与 `specs/` 宪法的映射（待 F-01~F-03 落实）：

| 硬件实体 | 宪法原语（specs/） | 说明 |
|---------|------------------|------|
| 单个分压点 + RC + 比较器 | `aic_hal_*`（LIF 神经元） | RC 膜电位积分 + 阈值发放 |
| 8 路并行 + 权重 | `aic_syn_hal_*`（可编程突触） | 各路以权重注入后神经元膜电位 |
| LM358 滞回阈值 | `aic_neuron_cfg.threshold` | 发放阈值 |
| RC 时间常数 τ=R·C | `aic_neuron_cfg.tau` | 膜电位惯性 |

详见 [reference-tarski.md](reference-tarski.md) 第 7 节与
[DEVELOPMENT_PLAN.md](DEVELOPMENT_PLAN.md) 的 F-01~F-03 项。
