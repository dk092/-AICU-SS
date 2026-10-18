# tools/ss-sim — AICU-SS 宪法 v0.5 PC 模拟器

`| EN: tools/ss-sim — AICU-SS Constitution v0.5 PC Simulator`

## 定位

纯 C（仅依赖 `math.h` / `string.h` / `stdio.h` / `stdint.h`）实现的 **AICU-SS 宪法 v0.5**
模拟器（停止机制三选一 + v_rest + 比例式阈值，全 ≤0 = legacy v0.1 语义）。不绑定任何平台，`gcc -I specs` 直接编译即可跑。

本模拟器实现了 `specs/` 宪法的全部 HAL 函数，与 `firmware/ss-balance-v1/` 的关系是：

| 模块 | 宪法接口 | 固件实现 | PC 模拟器实现 |
|------|---------|---------|--------------|
| 神经元 | `aicu_hal_*` 五函数 | `firmware/ss-balance-v1/neuron_lif.{c,h}` | `tools/ss-sim/ss_neuron.c` |
| 突触 | `aic_syn_hal_*` 四函数 | `firmware/ss-balance-v1/synapse_mock.{c,h}` | `tools/ss-sim/ss_synapse.c` |
| 应用 | — | `firmware/ss-balance-v1/aicu_bal.{c,h}` | `tools/ss-sim/main.c` |

两者**都实现同一个 `specs/` 接口**——固件是"目标平台应用层"，模拟器是"宪法级验证
工具"。这就是 AICU-SS 宪法的价值：换 HAL 实现，上层接口不变。

## 文件清单

| 文件 | 作用 | 实现的接口 |
|------|------|-----------|
| `ss_neuron.c` | LIF 神经元（Euler 积分） | `specs/aicu_neuron_interface.h` 的 `aic_hal_*` 五函数 |
| `ss_synapse.c` | 可编程模拟突触 | `specs/aicu_synapse_interface.h` 的 `aic_syn_hal_*` 四函数 |
| `ss_ringbuf.c` | aicu-bus 环形缓冲区 + LFSR 磨损均衡 | 验证 `PROTOTYPE_VALIDATION_PLAN.md` §3.2 的 R1-R4 |
| `ss_dual.c` | 双阈值 + 不应期**实验核**（非宪法，`--dual-threshold`） | v0.5 草案停止机制的 PC 先行，见下节 |
| `ss_sleep.c` | 睡眠分期最小原型（非宪法，`--sleep-staging`） | 4 特征通道 rate coding → 3 状态单元加权 fan-in 分类，见下节 |
| `main.c` | 最小可运行示例程序 | 演示完整流程 |

## 编译 & 运行

```bash
# 在仓库根目录执行
gcc -I specs tools/ss-sim/*.c -lm -o ss-sim
./ss-sim
```

预期输出示例：

```
===== AICU-SS PC Simulator v0.1 =====
Constitution: specs/aicu_neuron_interface.h + specs/aicu_synapse_interface.h
Compile with: gcc -I specs tools/ss-sim/*.c -lm -o ss-sim

Neuron cfg: tau=0.010s  threshold=2.00V  reset=0.00V
Synapse cfg: weight=1  (unit_current dynamic)
Stimulus: heart wave at 150.0 bpm (high=2.80V, low=1.60V)

Running 60.0s simulation...
  t=0.0s  membrane=0.000V  v_in=1.60V
  SPIKE #1  t=0.007s  membrane=0.000V  input=2.80V  (channel=0)
  ...
--- Simulation Result ---
Duration: 60.0s  Total steps: 60000  Total spikes: 148
Expected spikes (~150 bpm × 60.0s / 60): ~150
Detected avg spike interval: 0.400s → 150.0 bpm
Target bpm: 150.0 → MATCH ✅ (AICU-SS neuron correctly mirrors heart rate)

Spike log ring-buffer size: 148 events logged
Done.
```

## 电压 → 注入电流换算约定

稳态下 membrane ≈ 输入 voltage，所以取 `I_in = voltage / tau`。推导：

```
dv/dt = -(v - v_rest)/tau + I_in
稳态 dv/dt = 0, v_rest = 0
→ v_ss / tau = I_in
取 v_ss = voltage
→ I_in = voltage / tau
```

这与 `firmware/ss-balance-v1/neuron_lif.c` 的 `voltage_to_current()` 完全一致，
确保固件实现和模拟器实现在数学上等价。

## `check_spike` 语义（审计 F1 → 宪法 C1，2026-10-18 已定夺）

宪法注释（`specs/aicu_neuron_interface.h`）中 `aic_hal_check_spike` 的文字已统一为
「**纯查询、无副作用**」——返回"上一次积分步是否发放"，不产生副作用；发放判决与积分
同在 `aic_hal_feed_input` 一步完成。定夺记录见 B 批修宪案 C1。

历史背景（审计 F1）：定夺前宪法注释文字暗示 "check_spike 自身发放"，而仓内三处实现
各说各话，且 cert 驱动循环（`feed_input → check_spike → 若 spike 则调 aic_hal_reset`）
恰好同时兼容三种语义，**歧义在认证中完全不可观测**（互操作风险被绿灯掩盖）：

| 实现 | feed_input | check_spike | 发放责任方 |
|------|-----------|-------------|-----------|
| ss-sim（`ss_neuron.c`） | 积分 + 发放 + 自动复位一步完成 | 只读 `spiked` 标志（纯查询，报告"上一步"） | feed_input |
| firmware（`neuron_lif.c`） | 同上（与 ss-sim 数学等价） | 同上 | feed_input |
| ss-balance 硬件（SchematicDiagram §2.2） | CD4051 选通注入 RC（只积分） | 读 LM358 比较器输出电平（纯查询） | 硬件自主 |

v0.5 单测 `tools/ss-sim/tests/test_v05.c::check_spike_pure_query` 固化该契约：
重复调用返回同一结果、不改变膜电位状态。厂商对接按「feed_input 一步完成 + check_spike
纯查询」实现即可；若按宪法旧文字假设"check_spike 才发放"，会重复计数或时序错位。

## 物理标定（参考 hardware/ss-balance-v1/BOM.md）

| 参数 | 模拟器值 | 物理实现 |
|------|---------|---------|
| `tau` | 0.010s | R17(100kΩ 可调) × C1(0.1μF) ≈ 10ms |
| `threshold` | 2.00V | R18(33kΩ) + R19(51kΩ) 分压 ≈ 2.0V |
| `reset_level` | 0.00V | GND / LM358 输出低电平 |
| dt | 1ms | 仿真步长（RC 电路 τ = 10ms，dt ≤ τ/10 保证数值稳定） |

## 可验证的内容（对应 PROTOTYPE_VALIDATION_PLAN.md 形态 1）

| ✅ 已验证 | 说明 |
|----------|------|
| `aic_hal_*` 五函数的完整行为语义 | 喂任意波形 → 观察 spike 序列 |
| `aic_syn_hal_*` 四函数的 weight ∈ [-7, +7] 钳制 | set_weight 超范围自动钳制 |
| RC 膜电位 → 阈值 → spike 的确定性反射 | 心率 > 140 → spike 频率匹配 |
| 环形缓冲区 + LFSR 磨损均衡（30 行核心） | `ss_ringbuf.c` 实现 |
| 硬件/软件双判决路径交叉验证 | 模拟器可同时输出"数值 spike"和"物理仿真 spike" |

| ⚠️ 不能验证 | 为什么 | 替代 |
|------------|--------|------|
| 物理模拟电路制造公差（±5% 电阻 / ±10mV 比较器失调） | PC 用理想浮点数 | ARCANA 框架（见 PROTOTYPE_VALIDATION_PLAN.md §2.4） |
| 硬件 DMA "零 CPU 干扰" | PC 无法绕过 OS 调度 | 手工板形态 2 |
| 物理确定性延迟（< 1μs） | PC 模拟用微秒级 Euler 步长 | 手工板形态 2 |

## 双阈值实验模式（非宪法，`--dual-threshold`）

`ss_dual.c` 是 v0.5 宪法草案"启动强制 + 停止机制可枚举"的 PC 先行实验台，与
`--mismatch` 同级——**只存在于 ss-sim，不进 `specs/`，不改 cert 路径**。
首个场景为番茄灯干扰检测（`doc/ORG_EVOLUTION_PLAN-2026-10-17.md` 阶段 1）：

```bash
./ss-sim --dual-threshold          # 默认：4 个番茄周期，单阈值 vs 双阈值+不应期对照
```

同一泊松干扰流下并行跑两个模型：**模型 S**（单阈值，v0.1 语义——现状
StateManager 的动力学等价）与**模型 D**（双阈值 VT+/VT- 滞回 + spike 后绝对
不应期 + 专注段输入长门控）。实测（默认参数）：focus 段 1110 次干扰，模型 S
响应 4444 次 spike（chatter 3546），模型 D 以不应期门控屏蔽全部、0 spike；
总发放 4620 vs 88。这组数字即 v2 计划 §5.3 机制 A/B 的应用级证据，完整
记录见 `doc/AICU-SS-双阈值S_D对比实验-2026-10-17.md`（2026-10-17 在
Windows/MinGW 本地复现，逐项一致）。

实验证明的纪律（已固化进 `tests/test_dual.c`）：

1. **T5a 迟滞免疫**：慢扫描刺激下双阈值仅上升沿 1 次 spike，单阈值对照 chatter；
2. **可重新武装性**：脉冲 spike 后输入撤离，膜电位漏电跌破 VT- 恢复武装
   （依赖"reset_level 非持续地板"修正——审计 F3 的实验核对应项，地板为 v_rest）；
3. **T5c 不应期**：spike 后持续超阈输入，refractory 内只发放一次；
4. **积分数学一致**：弱刺激下与 v0.1 全局 HAL 膜电位轨迹逐项相等；
5. **reset 纪律**：`reset_level < VT-` 时滞回退化、chatter 回归——证明机制 A 下
   `reset_level >= VT-` 的必要性。

## 噪声/chatter 基线实验模式（非宪法，`--noise-baseline`）

`ss_noise.c` 是审计 F11 的落地：v2 延后计划 §5.2-5「噪声 chatter 基线实验
（±0.05V 跑 cert T2）」的执行工具，与 `--dual-threshold` / `--mismatch` 同级——
**只存在于 ss-sim，不进 specs/、不动 cert 路径、默认关闭**。

```bash
./ss-sim --noise-baseline                    # 默认 N=20/组，种子 42
./ss-sim --noise-baseline --noise-trials 50 --noise-seed 7
```

五组实验（刺激与驱动循环均对齐 cert T2，数据可直接回填 v0.5 判据 T5b 校准）：
R 无噪参考（125 spike = 25/周期 × 5）/ A 输入域 ±50mV 高斯噪声 /
B 制造公差（`aic_ss_set_mismatch` 四参数）/ C 阈下稳定（1.6V + 噪声 → 零误
spike）/ AB 组合场景（噪声 + 公差同时注入，F11 §3-2 行动项的 v0.5 补测，
排在 C 之后以保证 R/A/B/C 既有数字逐字可复现）。实测结论与 T5b ≤10% 判据的
校准建议见 `doc/AICU-SS-噪声chatter基线实验-F11-2026-10-17.md`，组合场景
结论见 `doc/AICU-SS-F11组合场景补测-2026-10-18.md`。

实验内核不变量由 `tests/test_noise.c` 锁定（参考确定性 / 阈下免疫 / 同种子
可复现）。

## 睡眠分期最小原型模式（非宪法，`--sleep-staging`）

`ss_sleep.c` 是 README S12 剩余项「sleep staging 最小原型」的落地：验证路线图
第 2 阶段愿景「多 SS 单元经标准接口互连做模式分类」——与 `--dual-threshold` /
`--noise-baseline` / `--fanin-t7` 同级，**只存在于 ss-sim，不进 specs/、不动
cert 路径、默认关闭**。

```bash
./ss-sim --sleep-staging                    # 默认种子 42，7 epoch（6 标注 + 1 转移）
./ss-sim --sleep-staging --sleep-seed 7     # 换种子（LCG 跨平台可复现）
```

拓扑：4 路生理特征通道（hr/hrv/mov/dhr）各驱动 1 个输入 SS 单元（rate coding，
泊松脉冲 3.3V×10ms 1:1 转发），经 12 条加权突触汇聚到 3 个状态判定单元
（Wake/NREM/REM）；30s epoch 统计各状态单元 spike 数，argmax 判定（全零或并列
→ UNCERTAIN，不强行判定）。退出码 0 = 全部标注 epoch 判对（自检语义）。

**诚实声明**：特征数值为演示性合成（未做临床标定）、权重为手设演示标定（非学习
产物）——本原型只验证范式，**不宣称睡眠监测/诊断能力**。设计注记（含生理依据、
separability 验算、实施轮物理校准与实测发放率）见
`doc/AICU-SS-睡眠分期最小原型设计注记-2026-10-18.md`；不变量由
`tests/test_sleep.c` 80 断言锁定（separability + 端到端 6/6 + 3 种子 + 零特征
+ 同种子逐位可复现 + API 健全性）。

## 扩展方向

- 注入 device mismatch（电阻公差、比较器失调）→ 验证制造公差对 SNN 性能的影响
- 加载 Brain2/NEST 模型 → 复用成熟 SNN 生态
- 与 `firmware/ss-balance-v1/aicu_bal.c` 对接 → 同一 stimulus 下输出对齐验证

## 参考

- `specs/aicu_neuron_interface.h` — 神经元宪法接口（被 ss_neuron.c 实现）
- `specs/aicu_synapse_interface.h` — 突触宪法接口（被 ss_synapse.c 实现）
- `firmware/ss-balance-v1/neuron_lif.c` — 固件版 LIF 参考实现（与 ss_neuron.c 数学等价）
- `firmware/ss-balance-v1/synapse_mock.c` — 固件版突触参考实现（与 ss_synapse.c 等价）
- `hardware/ss-balance-v1/BOM.md` — 物理标定值来源（R17/C1/R18/R19）
- `doc/SchematicDiagram.md` — 物理元件 ↔ 宪法字段的逐字段映射
- `doc/PROTOTYPE_VALIDATION_PLAN.md` — 三种原型验证形态的完整方案
- `doc/reference-tarski.md` — Tarski 电流镜突触（ss_synapse.c 印证对象）
