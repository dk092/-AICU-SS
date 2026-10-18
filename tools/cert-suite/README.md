# tools/cert-suite — AICU-Ready 认证测试套件（v0.5 判据体系）

## 功能

验证一个 AICU-SS 实现（固件 / 模拟器 / FPGA）是否符合宪法。通过**动态加载被测实现的动态库**，喂入标准刺激波形，对比 spike 序列的行为正确性。

任何声称 "AICU-Ready" 的实现都必须通过这里的测试。v0.5 版本（2026-10-18 B 批修宪案落地）覆盖：现行判定 5 项、停止机制选用项 5 项、候选判据 1 项、版本退化硬门 1 项、HAL 版本守卫 1 项。

## 架构

```
┌──────────────┐     ┌──────────────────┐     ┌─────────────────┐
│ cert_runner  │ ──▶ │ 动态加载 .so/.dll │ ──▶ │ aic_hal_*       │
│  (本程序)    │     │ (被测 HAL 实现)    │     │ aic_syn_hal_*   │
└──────┬───────┘     └──────────────────┘     └─────────────────┘
       │
       ▼
┌──────────────┐
│ cert_stimulus│  标准刺激波形生成器（正弦 / 方波 / 阶跃 / 三角波）
└──────────────┘
```

- **动态库加载**：Windows 用 `LoadLibrary` + `GetProcAddress`，Linux 用 `dlopen` + `dlsym`，条件编译
- **被测接口**：`specs/aicu_neuron_interface.h` 的 `aic_hal_*` 五函数 + `specs/aicu_synapse_interface.h` 的 `aic_syn_hal_*` 四函数；`aic_ss_specs_version()` 版本守卫符号（C7）
- **标准刺激**：`cert_stimulus` 模块生成，纯数学函数无外部依赖

## 版本守卫（C7，先行硬门）

启动时 `dlsym` 解析 `aic_ss_specs_version()`，与编译期 `AICU_SPEC_VERSION` 比对：

| 情况 | 行为 |
|---|---|
| 符号缺失 | 拒测（exit 2）——旧版实现不配测 v0.5 判据 |
| 版本不符 | 拒测（exit 2） |
| 一致 | 继续执行 |

理由：v0.5 起神经元配置 struct 加了字段（`v_rest` / `threshold_low` / `refractory_period` / `rail_voltage`），**破坏 ABI**。旧实现按旧 struct 布局解释新配置，轻则判据误判，重则读到结构体尾部越界——必须先挡在门外。

## 判据分级（v0.5）

> **分级原则**（B 批修宪案 §3）：与停止机制选用无关的行为契约计入认证判定；机制选用项单独报告、不计入 5/5；候选/待决/跳过显式标注，不混入判定数。

| 类别 | 判据 | 说明 |
|---|---|---|
| **现行判定（5/5）** | T1 Threshold / T2 正弦延迟 / T3 权重钳制 / T4 参数合法性 / T5d 可重新武装性 | 与机制选用无关；5/5 = AICU-Ready |
| **版本退化硬门** | T5f legacy 退化 | legacy 零值配置必须精确复现 v0.1 基线（11.0ms / 25 spike / 9.0ms）；FAIL 即整体 FAIL |
| **机制选用项** | T5a（机制 A 迟滞）/ T5b-1（输入噪声，F11 A 组）/ T5c（机制 B 不应期）/ T5e（机制 C 弱判据）/ T8（不应期不累积） | 单独报告，不计入 5/5；实现选用了哪个机制就跑对应项 |
| **候选判据** | T6 欠压纪律 / 比例式免疫 | rail ±10% 变体 + 同比例刺激下行为逐项一致（C5 方案 A 的可认证点）；不计入 5/5 |
| **待决** | T5b-2 制造公差源 | F11 B 组实测击穿 ≤10%（max +20~28%），判据形态留未决第 10 项三选一（放宽 ~±30% / 收窄参数集 / 均值或分位数），未决期间不执行 |
| **跳过** | T7 fan-in 时间总和 | 依赖 C6 网络原语参考实现 + 外部输入注入语义，留组织期（S7 引擎已验证物理判据） |

退出码：`5/5 且 T5f 不 FAIL` → 0；否则非 0；版本守卫拒测 → 2。

## 测试项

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

### T4：参数合法性验证（含配置分级诊断）

覆盖宪法接口的边界条件：T4a 权重边界值扩展（+7/−7 保持、+8/−8/+127/−128 钳制）、T4b `tau`/`dt` ≤ 0 回落默认（不崩溃、无异常 spike）、T4c `threshold < reset_level` 反常配置下的 spike 行为。

T4c 判据（2026-10-18 修订）：痉挛配置（`reset_level >= threshold`，每积分步必 spike）先由**配置合法性分级**（C4）认定为「非法」并打印诊断行，PASS 判据取 **robustness**（不崩溃 + 膜电位有限）——不再要求"每步 spike 是合法行为"（那是把实现层的偶然行为当验收）。

### T5d：可重新武装性验证（现行判据，计入 5/5）

**动机（审计 F2）**：T1/T2 的驱动循环每步检测到 spike 后由 cert 主动调 `aic_hal_reset()`——被测实现的"自身恢复能力"从未被测试。一个"死种"实现（spike 后膜电位停在高位、不漏电、不自动复位）只要导出 `aic_hal_reset`，T1/T2 照样全绿：cert 每步替它复位。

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

漏电型（宪法 leak 项）/ 自复位型（Tarski 开关先例）实现应通过。对应单元测试：`tools/ss-sim/tests/test_neuron.c` 的 `test_lif_rearm_without_reset`。

### T5a：迟滞免疫验证（机制 A 选用项）

三角波 0→4V→0（20s），`VT+ = 2.0 / VT− = 1.8 / reset = 1.85`，tau=1.0。判据：总 spike 恰好 1（施密特滞回：VT+ 平台期内不重复发放）；legacy 对照（同配置关滞回）≥ 3。对应 ss_dual 单测 1 协议。

### T5b-1：输入噪声免疫验证（机制选用项，F11 A 组协议）

输入 ±50mV（1σ 高斯）× N=20 种子 42，参照 `tools/ss-sim/src/ss_noise.c` 的 LCG+Box-Muller 同常量实现。判据：spike 计数偏差 ≤ 10%（max-over-N）。F11 实测 max +4.0%，余量充足。

### T5c：不应期验证（机制 B 选用项，ss_dual 单测 3 协议）

持续 2.8V × 0.8s，`T_r = 0.5s`。判据：恰好 2 次 spike，间隔 ≥ T_r（−2ms 步长容差）；legacy 对照 ≈465。

### T5e：委托复位弱判据（机制 C 前置，审计 F4 短期项）

厂商可能空转 `aic_syn_hal_fire()`。弱判据：fire 前后 `read_membrane()` 值有限且 fire 路径正常（2.8V 超阈仍有响应）。强判据（抑制后重新武装并再发放）依赖 C6 网络原语参考实现，留组织期。

### T5f：legacy 退化验证（版本退化硬门）

停止机制全 ≤0（legacy 零值配置）必须精确复现 v0.1 基线：T5f-1 首 spike 延迟 11.0ms±0.5、T5f-2 5 周期 spike 数全部 = 25、T5f-3 首 spike 延迟 9.0ms±1.0。任何一项 FAIL → 整体 FAIL（即使 5/5 全过）。

### T8：不应期不累积验证（机制 B 选用项）

持续 2.8V × 1.5s（3×T_r）。判据：恰好 3 次 spike，各 spike 间隔 ∈ [T_r−2ms, T_r+100ms]——不应期到期即清零、不跨周期累积。

### T6：欠压纪律 / 比例式免疫（候选判据，不计入 5/5）

C5 方案 A 的可认证点：`rail_voltage > 0` 时参考电压按名义轨 3.3V 表达、随 rail 同比例缩放（effective = nominal × rail/3.3）。四个 Run：R0 基准 3.30V / R1 −10% 2.97V / R2 +10% 3.63V / R3 恢复 3.30V，刺激同比例缩放。判据：spike 计数与首 spike 延迟逐项一致（ss-sim 实测：四 Run 全部 125 spike @ 59.0ms）。

### T7：fan-in 时间总和（跳过）

依赖 C6 网络原语参考实现（`aic_net_*`）与外部输入注入语义——`aicu_neuron_net.h` 最小连接契约未含输入通道。留组织期（DEVELOPMENT_PLAN 2.2 / cert v1.0）。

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

## 输出（v0.5 实测，ss-sim 路径）

```
===== AICU-Ready Cert Suite v0.5 判据体系 =====
加载被测实现: ./libss-sim.so
判据范围: T1–T4 + T5d 现行判定（5/5）；T5a/T5b-1/T5c/T5e/T5f/T8 机制选用；
          T6 候选；T5b-2 待决（第 10 项）；T7 跳过（依赖 C6 参考实现）

--- 版本守卫（C7）---
[PASS] 版本一致：0x0500（v5.0）

--- T1 Threshold 行为验证 ---
[PASS] 超阈值 spike 延迟 11.0 ms (窗口 ≤ 50.0 ms)
  → T1 PASS (2/2)
...（T2 / T3 / T4 / T5d 略）

--- T5f legacy 退化验证（版本退化硬门）---
[PASS] T5f-1 首 spike 延迟 11.00ms = v0.1 基线 11.0ms（±0.5ms）
  → T5f PASS (3/3，版本退化硬门)

--- T6 欠压纪律 / 比例式免疫（候选判据，不计入 5/5）---
  R0 基准 (rail 3.30V)：spike 125 次，首 spike @ 59.0ms
  R1 低压 (rail 2.97V, −10%)：spike 125 次，首 spike @ 59.0ms
[PASS] T6 比例式免疫成立：rail ±10% 变体 + 同比例刺激下行为逐项一致

===== 汇总 =====
[AICU-Ready 判定] 通过: 5 / 5（T1–T4 + T5d） ✅ AICU-Ready
[版本退化硬门] T5f legacy: PASS ✅
[机制检出] A B C(弱)
[机制选用项] T5a PASS / T5b-1 PASS / T5c PASS / T5e(弱) PASS / T8 PASS
[候选判据] T6 比例式免疫: PASS ✅
[待决] T5b-2 制造公差: 判据形态留第 10 项拍板，未决期间不执行
[跳过] T7 fan-in 时间总和: 依赖 C6 网络原语参考实现，留组织期
```

## 修订史

| 版本 | 日期 | 变更 |
|---|---|---|
| v0.2 雏形 | 2026-10-17 | T1–T3 现行 + T5d 草案（4/4 口径） |
| v0.5 | 2026-10-18 | B 批修宪案落地：T5d 转正计入 5/5；新增 T5a/T5b-1/T5c/T5e/T5f/T8 机制选用项、T6 候选、T5b-2 待决、T7 跳过；版本守卫（C7）先行硬门；配置合法性分级（C4）接入 T4c |
