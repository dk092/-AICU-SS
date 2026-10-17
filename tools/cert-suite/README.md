# tools/cert-suite — AICU-Ready 认证测试套件（v0.2 雏形）

## 功能

验证一个 AICU-SS 实现（固件 / 模拟器 / FPGA）是否符合宪法。通过 **动态加载被测实现的动态库**，喂入标准刺激波形，对比 spike 序列的行为正确性。

任何声称 "AICU-Ready" 的实现都必须通过这里的测试。v0.2 版本提供三条核心测试项，覆盖宪法接口的最基本行为契约。

## 架构

```
┌──────────────┐     ┌──────────────────┐     ┌─────────────────┐
│ cert_runner  │ ──▶ │ 动态加载 .so/.dll │ ──▶ │ aic_hal_*       │
│  (本程序)    │     │ (被测 HAL 实现)    │     │ aic_syn_hal_*   │
└──────┬───────┘     └──────────────────┘     └─────────────────┘
       │
       ▼
┌──────────────┐
│ cert_stimulus│  标准刺激波形生成器（正弦 / 方波 / 阶跃）
└──────────────┘
```

- **动态库加载**：Windows 用 `LoadLibrary` + `GetProcAddress`，Linux 用 `dlopen` + `dlsym`，条件编译
- **被测接口**：`specs/aicu_neuron_interface.h` 的 `aic_hal_*` 五函数 + `specs/aicu_synapse_interface.h` 的 `aic_syn_hal_*` 四函数
- **标准刺激**：`cert_stimulus` 模块生成，纯数学函数无外部依赖

## 测试项（v0.2 覆盖）

> **判据分级**：T1–T4 为**现行判据**，汇总 `4 / 4` 即 AICU-Ready；T5d 为**草案判据**
> （审计 F2 / `doc/AICU-SS-双阈值详解与延后计划-v2-2026-10-17.md` §5.3），单独报告、
> 暂不计入认证判定——v0.5 定稿时再决定是否转入现行。

### T1：Threshold 行为验证

1. 加载实现，设置 `threshold = 2.0V`，`tau = 0.01s`
2. 喂入阶跃输入：从 0V 跳至 2.8V（超过 threshold）
3. 期望：输入超过 threshold 之后的第一个 `check_spike()` 返回 1
4. 同时喂入 1.6V（低于 threshold）→ 期望：永远不 spike（至少跑 1s）

通过条件：spike 出现于超阈值后 ≤ τ × 5 的时间窗口内；低阈值刺激下零 spike。

### T2：正弦刺激延迟验证

1. 标准正弦波 1Hz，幅度 0.5V → 2.8V（自动扫过 threshold）
2. 记录 spike 时间戳序列
3. 理论延迟：τ + 阈值上升时间（约 τ × ln(V_amplitude / (V_amplitude − threshold))）
4. 对比每个 spike 的实际延迟与理论值，误差 ≤ 2×DT 视为通过

### T3：权重钳制

1. 用 `aic_syn_hal_set_weight` 写入 weight = +10 和 −10
2. 读取 `aic_syn_hal_get_weight`，期望返回 +7 和 −7
3. 对 `aic_syn_hal_init` 传入超范围权重，同样期望钳制

通过条件：`get_weight()` 返回值 ∈ **[-7, +7]**，且与输入符号相同。

### T4：参数合法性验证

覆盖宪法接口的边界条件：T4a 权重边界值扩展（+7/−7 保持、+8/−8/+127/−128 钳制）、
T4b `tau`/`dt` ≤ 0 回落默认（不崩溃、无异常 spike）、T4c `threshold < reset_level`
反常配置下的 spike 行为。详见 `cert_runner.c` 内注释。

### T5d：可重新武装性验证（草案判据）

**动机（审计 F2）**：T1/T2 的驱动循环每步检测到 spike 后由 cert 主动调
`aic_hal_reset()`——被测实现的"自身恢复能力"从未被测试。一个"死种"实现
（spike 后膜电位停在高位、不漏电、不自动复位）只要导出 `aic_hal_reset`，
T1/T2 照样全绿：cert 每步替它复位。

**协议**（cert 侧全程不调 `aic_hal_reset`）：

```
刺激一（2.8V 阶跃 × 0.2s）→ 静默间隔（0V × 0.05s > τ）→ 刺激二（同等阶跃 × 0.2s）
```

**判据**（三项全过才 PASS）：

| 子项 | 判据 | 区分的实现形态 |
|------|------|--------------|
| T5d-1 | 刺激一 ≥ 1 次 spike | 对超阈输入无响应的实现 |
| T5d-2 | 间隔期（输入已撤离）零 spike | 死种：膜电位停在高位，静默期持续 spike |
| T5d-3 | 刺激二 ≥ 1 次 spike（无外部 reset） | 一次性器件：需外部 reset 才能再武装 |

漏电型（宪法 leak 项）/ 自复位型（Tarski 开关先例）实现应通过。对应单元测试：
`tools/ss-sim/tests/test_neuron.c` 的 `test_lif_rearm_without_reset`。

## 使用

```bash
# Linux
gcc -I specs -ldl tools/cert-suite/cert_runner.c tools/cert-suite/cert_stimulus.c \
    -lm -o cert-suite
./cert-suite --impl libss-sim.so

# Windows (MSVC)
cl /I specs cert_runner.c cert_stimulus.c /Fe:cert-suite.exe
cert-suite.exe --impl ss-sim.dll
```

## 输出

```
===== AICU-Ready Cert Suite v0.2 =====
[加载] 动态库 libss-sim.so ... OK
  已解析符号: aic_hal_init, aic_hal_feed_input, aic_hal_check_spike, ...

--- T1 Threshold 行为 ---
[PASS] 超阈值 spike 延迟: 23ms (理论 ≤ 50ms)
[PASS] 低阈值零 spike (跑了 1000 步)
  → T1 PASS

--- T2 正弦刺激延迟 ---
[PASS] 实测平均延迟 18.2ms vs 理论 17.8ms (误差 0.4ms)
  → T2 PASS

--- T3 权重钳制 ---
[PASS] set_weight(+10) → get_weight() = +7
[PASS] set_weight(-10) → get_weight() = -7
  → T3 PASS

===== 全部通过 ✅ (3/3) =====
```

## v0.3 计划（不在当前交付范围）

- T4：膜电位泄漏行为（LIF τ 数值验证）
- T5：多突触网络拓扑验证（加载 `tools/ss-sim/FORMAT.md` §2 的权重 JSON）
- T6：环形缓冲区二进制格式验证（`ss_ring_event` sizeof == 12）
- Spike Raster CSV 输出（对齐 `tools/ss-sim/FORMAT.md` §3）
