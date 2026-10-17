# AICU-Ready HAL 参考实现 · 厂商对接指南

## §1 这份代码是什么

`firmware/ss-balance-v1/` 是 **AICU-Ready HAL 的软件参考实现**。

- **neuron_lif.c/h** — LIF（Leaky Integrate-and-Fire）神经元，实现 `specs/aicu_neuron_interface.h` 宪法的 5 个 `aic_hal_*` 函数
- **synapse_mock.c/h** — 可编程突触，实现 `specs/aicu_synapse_interface.h` 宪法的 4 个 `aic_syn_hal_*` 函数
- 总共 **9 个 HAL 函数**，覆盖 AICU-SS 宪法 v0.1 全部神经元 + 突触原语
- 这份代码**已经通过 cert-suite AICU-Ready 4/4**（云电脑验证），可以直接作为厂商实现的起点
- ⚠️ 注意：这是**模拟 RC 积分的软件模拟**（Euler 积分）——量产时厂商应该用**真实硬件 RC + 比较器**实现，但 HAL 函数签名完全一致，因此软件参考实现就是硬件实现的行为契约

## §2 厂商对接的两条路

### 路径 A（快速验证，推荐起步）

直接用这套软件参考实现 → 编译动态库 → 跑 cert-suite → 确认能过 → 然后逐步替换成自己的硬件实现。

```
软件参考实现 → cert-suite 4/4 PASS → 替换其中 aic_hal_* 的内部实现为硬件驱动 → 再次 cert-suite 验证
```

### 路径 B（硬件优先）

直接写自己的硬件 HAL（9 个函数签名必须和 specs/ 一致）→ 编译动态库 → 跑 cert-suite → 调 bug 直到能过。

## §3 最快上手（路径 A · 10 分钟验证）

```bash
cd firmware/ss-balance-v1/
make clean && make lib cert
```

**预期输出**：

```
T1 PASS (2/2)
T2 PASS (3/3)
T3 PASS (4/4)
T4 PASS (10/10)

通过: 4 / 4 ✅ AICU-Ready
```

如果某条 FAIL，看失败用例名（如 "T2 burst 周期性不满足"），对应 cert_runner.c 里的子测试定位问题。

## §4 怎么迁移到 Arduino / ESP32

`neuron_lif.c` + `synapse_mock.c` 是**纯 C**（仅依赖 `stdint.h` + `specs/` 头），直接拷到 Arduino sketch 目录就能编。

- `aicu_bal.ino` 已经是 Arduino 主程序（`setup` + `loop` + `Serial` + LED）
- 硬件接线：LM358 比较器 → Arduino 模拟输入 → spike 数字脉冲（如果用真实 RC 电路而非软件模拟）
- ESP32 上可以用条件编译同时支持 Arduino 和 ESP-IDF：

```c
#if defined(__has_include) && __has_include("driver/adc.h")
  #include "driver/adc.h"  // ESP-IDF
#endif
```

## §5 宪法接口约束（厂商必须遵守）

### 神经元 HAL（5 个）

| 函数 | 契约 |
|------|------|
| `aic_hal_init(cfg)` | 载入配置并开始工作；**cfg.tau ≤ 0 时 HAL 必须回落默认值 0.01s**；cfg.dt ≤ 0 时回落 0.001s；cfg.threshold 和 cfg.reset_level 无硬约束（硬件层面 clamp） |
| `aic_hal_feed_input(voltage)` | 喂入连续模拟电压，内部执行一次积分步 |
| `aic_hal_check_spike()` | **上一次积分步**是否触发 spike（不是"现在"，是"刚过去的这一步"） |
| `aic_hal_reset()` | 强制复位到 reset_level |
| `aic_hal_read_membrane()` | 可选但推荐 |

> ⚠️ **语义消歧（审计 F1，2026-10-17）**：宪法注释文字暗示 "check_spike 自身发放"，
> 但本参考实现的语义是 `feed_input` 一步完成积分 + 发放 + 复位、`check_spike` 纯查询。
> 三处实现（本参考 / ss-sim / LM358 硬件）的语义对照与实现层推荐语义见
> `tools/ss-sim/README.md`「check_spike 的三种实现语义」；宪法层统一到哪种语义
> 属线二未决拍板项（`doc/AICU-SS-AI协作指南-2026-10-17.md` §7 第 1 项）。

### 突触 HAL（4 个）

| 函数 | 契约 |
|------|------|
| `aic_syn_hal_init(cfg)` | 初始化突触；权重自动钳制到 [-7, +7] |
| `aic_syn_hal_fire()` | 触发一次脉冲事件（注入量 = weight × unit_current） |
| `aic_syn_hal_get_weight()` | 读取当前权重 |
| `aic_syn_hal_set_weight(w)` | 重编程权重（set_weight 后需要再次 init 重新锁存，与"移位寄存器"硬件语义一致） |

完整契约见 `specs/aicu_neuron_interface.h` + `specs/aicu_synapse_interface.h`。

## §6 怎么用 cert-suite 验证自己的硬件 HAL

1. 把自己的 HAL 编译成动态库（Windows `.dll` / Linux `.so` / macOS `.dylib`），导出 9 个 `aic_hal_*` + `aic_syn_hal_*` 符号
2. 运行：
   ```bash
   ./cert-suite --impl your_hal.so
   ```
3. **4/4 PASS** → 宣告自己 AICU-Ready ✅
4. **某个 T FAIL** → 对着 `cert_runner.c` 里的子测试名调 bug（例如 "T2 burst 周期性不满足" → 检查 spike 是否每周期固定数量）

## §7 文件清单

| 文件 | 作用 |
|------|------|
| `neuron_lif.c/h` | 神经元 HAL（LIF 积分 + spike 判决） |
| `synapse_mock.c/h` | 突触 HAL（事件驱动注入 + 权重钳制） |
| `aicu_bal.c/h` | 应用层示例（8 路天平判决） |
| `aicu_bal.ino` | Arduino 主程序 |
| `Makefile` | PC 编译 + cert-suite 验证 |

## §8 非目标

- ❌ 这不是量产代码（实际芯片应该用模拟 RC + 比较器，不是 Euler 积分）
- ❌ 这不是完整 SS 网络实现（只是单神经元 + 单突触的 HAL 层，网络级互连标准还没定）
- ❌ 不提供完整的 AICU-Ready 认证套件（认证套件在 `tools/cert-suite/`）
