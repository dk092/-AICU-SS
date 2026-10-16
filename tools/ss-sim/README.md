# tools/ss-sim — AICU-SS 宪法 v0.1 PC 模拟器

`| EN: tools/ss-sim — AICU-SS Constitution v0.1 PC Simulator`

## 定位

纯 C（仅依赖 `math.h` / `string.h` / `stdio.h` / `stdint.h`）实现的 **AICU-SS 宪法 v0.1**
模拟器。不绑定任何平台，`gcc -I specs` 直接编译即可跑。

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
