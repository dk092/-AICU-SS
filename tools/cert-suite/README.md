# tools/cert-suite — AICU-Ready 认证测试套件（v0.9 判据体系 · 含方向 B 年检基准层）

## 功能

验证一个 AICU-SS 实现（固件 / 模拟器 / FPGA）是否符合宪法。通过**动态加载被测实现的动态库**，喂入标准刺激波形，对比 spike 序列的行为正确性。

任何声称 "AICU-Ready" 的实现都必须通过这里的测试。v0.9 版本（2026-10-19 方向 A 升 specs + 方向 B 年检基准层落地）覆盖：

- **现行判定 7 项**（T1–T4 + T5d + T6 + T7）——与机制选用无关，7/7 = AICU-Ready；
- **停止机制选用项 5 项**（T5a / T5b-1 / T5b-2 / T5c / T5e / T8，单独报告不计入 7/7）；
- **版本退化硬门 1 项**（T5f legacy）、**HAL 版本守卫 1 项**（C7）。

> **方向 B 年检基准层（独立报告，不计入 AICU-Ready 7/7）**：在 v0.8 的现行判定之上，新增**年检层**三要素——T9 回放基准（确定性/可复现）、T10 精度链（算力归因 impl_id + config_hash + build_tag）、T11 封印完整性（结构化结果链式哈希自校验）。年检层用于**跨时点复检**与**基线篡改检出**，配套工具 `--baseline` / `--compare` / `--verify-seal`（详见下方「测试项 T9/T10/T11」与「使用」）。宪法 `specs/` 四头文件不变——年检层是工具/口径扩展，非契约变更。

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
| 符号缺失 | 拒测（exit 2）——旧版实现不配测当前 0x0600 判据 |
| 版本不符 | 拒测（exit 2） |
| 一致 | 继续执行 |

理由：v0.5 起神经元配置 struct 加了字段（`v_rest` / `threshold_low` / `refractory_period` / `rail_voltage`），**破坏 ABI**。旧实现按旧 struct 布局解释新配置，轻则判据误判，重则读到结构体尾部越界——必须先挡在门外。

## 判据分级（v0.5）

> **分级原则**（B 批修宪案 §3）：与停止机制选用无关的行为契约计入认证判定；机制选用项单独报告、不计入 5/5；候选/待决/跳过显式标注，不混入判定数。

> **认证边界声明（2026-10-18，场景分析登记）**：本套件背书的是**单设备、单网络内**的停止/免疫行为。跨设备、跨系统（如家用看护机器人 × 120 急救系统）的 reset 权威、抑制协议、参考纪律、版本协商不在背书范围——多实例平权协作会出现「本地各自 5/5、合体后报警语义互相矛盾」的组合失效（详见 `doc/AICU-SS-多实例冲突与跨系统场景分析-2026-10-18.md`）。勿把本地 5/5 解读为组合系统认证。

| 类别 | 判据 | 说明 |
|---|---|---|
| **现行判定（7/7）** | T1 Threshold / T2 正弦延迟 / T3 权重钳制 / T4 参数合法性 / T5d 可重新武装性 / T6 比例式免疫 / T7 fan-in 时间总和 + 分级裁定 | 与机制选用无关；7/7 = AICU-Ready（T6 由 v0.7、T7 由 v0.8 计入） |
| **版本退化硬门** | T5f legacy 退化 | legacy 零值配置必须精确复现 v0.1 基线（11.0ms / 25 spike / 9.0ms）；FAIL 即整体 FAIL |
| **机制选用项** | T5a（机制 A 迟滞）/ T5b-1（输入噪声，F11 A 组）/ T5b-2（制造公差，放宽版）/ T5c（机制 B 不应期）/ T5e（机制 C 弱判据）/ T8（不应期不累积） | 单独报告，不计入 5/5；实现选用了哪个机制就跑对应项 |
| **候选判据** | 无（v0.8 起 T6/T7 均已升格计入现行判定 7/7） | — |
| **年检基准（方向 B，独立报告，不计入 7/7）** | T9 回放基准（确定性）/ T10 精度链（算力归因）/ T11 封印完整性（链式哈希自校验） | 年检层：跨时点复检 + 基线篡改检出；配套 `--baseline`/`--compare`/`--verify-seal`；`specs/` 不变（工具/口径扩展，非契约变更） |

退出码：现行判定 `7/7 且 T5f 不 FAIL` → 0；否则非 0；版本守卫拒测 → 2。年检层为独立报告，不影响现行判定退出码；`--baseline`/`--compare`/`--verify-seal` 文件模式以自身结果定退出码（一致/未篡改 → 0，漂移/篡改 → 1）。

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

### T5b-2：制造公差免疫验证（机制选用项，F11 B 组协议，放宽版）

**拍板记录（2026-10-18，协作指南 §7 第 10 项）**：判据形态三选一——放宽 ~±30% / 收窄参数集 / 改均值或分位数——**用户选「放宽」**，并要求保留最严口径说明、整理备选方案（本版不考虑）。

协议：同 T5b-1 波形；每次 init 前对 cfg 注入制造公差抖动（模拟不同"样品"）：τ ±5% / threshold ±10mV / reset_level ±2%（比较器失调 ±5mV 项：HAL 标准接口无此参数，本协议不注入——F11 B 组为四参数同开，本协议是其可经标准 cfg 复现的子集；标称 reset=0 时 ±2% 抖动为空操作）× N=20 种子 42（LCG 与 T5b-1 同源，跨平台可复现）。

**判据（放宽版）**：max-over-N |Ci − C0| / C0 ≤ **30%**。ss-sim / 固件双路径实测 max +16.0%。

> **最严口径说明**：≤10%（max-over-N）为最严格判据——输入噪声源 T5b-1 已按此判定（F11 A 组实测 max +4.0%）；制造公差源 F11 B 组实测单独击穿最严口径（max +20.0%(N=20)~+28.0%(N=500)），故本版取放宽口径 ±30%。
>
> **备选方案（整理备查，本版不采用）**：① 收窄参数集——只认证标称参数邻域或单项参数，认证覆盖面变窄；② 均值 / 分位数判据——丢掉最坏情况保证，且与 T5b-1 的 max-over-N 不同构。

**组合场景覆盖（2026-10-18 F11 补测，`doc/AICU-SS-F11组合场景补测-2026-10-18.md`）**：输入噪声 ±50mV 与制造公差四参数同开同时注入（ss-sim AB 组，插在 F11 C 组之后、历史数字零变化），实测 max **+19.2%（N=20）~ +28.0%（N=500，种子 42）**——四个配置（N=20/50/500 × 种子 42/7）全部满足 ≤30%，组合场景不比制造公差单因素更差（计数尾部由公差主导，噪声主战场是越阈时序）。边界声明：N=500 种子 42 尾部余量仅 2pp，≤30% 为紧校准数；若公差参数集再放宽需重新定值（路线见上备选方案）。最严 ≤10% 口径不覆盖组合场景（组合 max +19.2% 即超出），该口径仅背书输入噪声单因素。

### T5c：不应期验证（机制 B 选用项，ss_dual 单测 3 协议）

持续 2.8V × 0.8s，`T_r = 0.5s`。判据：恰好 2 次 spike，间隔 ≥ T_r（−2ms 步长容差）；legacy 对照 ≈465。

### T5e：委托复位弱判据（机制 C 前置，审计 F4 短期项）

厂商可能空转 `aic_syn_hal_fire()`。弱判据：fire 前后 `read_membrane()` 值有限且 fire 路径正常（2.8V 超阈仍有响应）。强判据（抑制后重新武装并再发放）依赖 C6 网络原语参考实现，留组织期。

### T5f：legacy 退化验证（版本退化硬门）

停止机制全 ≤0（legacy 零值配置）必须精确复现 v0.1 基线：T5f-1 首 spike 延迟 11.0ms±0.5、T5f-2 5 周期 spike 数全部 = 25、T5f-3 首 spike 延迟 9.0ms±1.0。任何一项 FAIL → 整体 FAIL（即使 5/5 全过）。

### T8：不应期不累积验证（机制 B 选用项）

持续 2.8V × 1.5s（3×T_r）。判据：恰好 3 次 spike，各 spike 间隔 ∈ [T_r−2ms, T_r+100ms]——不应期到期即清零、不跨周期累积。

### T6：欠压纪律 / 比例式免疫（现行判定，计入 6/6，v0.7 修宪案）

C5 方案 A 的可认证点：`rail_voltage > 0` 时参考电压按名义轨 3.3V 表达、随 rail 同比例缩放（effective = nominal × rail/3.3）。四个 Run：R0 基准 3.30V / R1 −10% 2.97V / R2 +10% 3.63V / R3 恢复 3.30V，刺激同比例缩放。判据：spike 计数与首 spike 延迟逐项一致（ss-sim 实测：四 Run 全部 125 spike @ 59.0ms）。

### T7：fan-in 时间总和（候选判据，v0.6 由 SKIP 转正）

依赖 C6 网络原语参考实现（`aic_net_*`）与外部输入注入语义——v0.6 `aicu_neuron_net.h` 已含 `aic_net_set_input` 外部输入通道 + `priority`/`source_id` 分级契约位 + delay 语义，C6 扩展修宪案已落地。`aic_net_*` 契约符号 ss-sim + firmware 双实现均已导出，cert T7 已转候选判据四判据实测 PASS（详见上方汇总输出样例）。

### T9 / T10 / T11：年检基准层（方向 B，独立报告，不计入 7/7）

> **范围切分（方向 B 修宪案 §3）**：以下年检层三要素属**通用引擎**，云端可做，且 1:1 覆盖 watchdog N5/S3「回放轨迹（该动不动）+ 精度链 + 封印完整性」需求；**域特定的测量有效性阈值**（心率 ≤±3 次/分，居家急救团体标准 D4，按 `docs/方案阐述` §3 留域）由 watchdog 自持、方向 B 不定义——初稿所称"JJG 760 δ_H"非 watchdog 依据，已更正；watchdog N5/S3 实例化（`wd_svcport`，S1–S3 占位阶段）为其仓下游任务，非本修宪案阻塞项。

**T9 回放基准（Replay Baseline / 确定性）**

同 `impl + 同 cfg + 同刺激 + 同 dt` 下，进程内**双跑**相同 cannonical 刺激，逐位比对两次的 spike 时间戳轨迹：一致 = 行为可复现（PASS），不一致 = 非确定性（FAIL，年检不可比）。双跑一致的响应轨迹经 `DT + spike_count + 各 spike 时间戳` 序列化后取 SHA-256，得到**确定性指纹** `t9_fingerprint`——用于跨时点年检的"这次和上次是不是同一个行为"。

**T10 精度链（Precision Chain / 算力归因）**

取被测实现的**归因三元组** `impl_id`（枚举：0=SS_SIM / 1=FIRMWARE / 2=CANE_CLOUD / 3=BIZFLOW_CLOUD / 255=UNKNOWN 路径推断兜底）+ `build_tag`（构建标签，从 `aic_impl_build_tag()` 或 "unknown"）+ `config_hash`（参考配置 SHA-256）。判据：`config_hash` 非零且 `build_tag` 非空 → PASS；`impl_id=255` 仅提示（规范上实现应导出 `aic_impl_id()` 对齐 specs v0.9 §3.3）。纪律：同 `config_hash` 下双实现（impl 0/1）数学等价，跨运行人工对账。

**T11 封印完整性（Seal Integrity）**

以链式哈希 `H(prev ‖ data)`（续链语义，对齐 specs v0.9 §3.4）对 `impl_id → spec_version → dt → config_hash → t9_fingerprint` 顺序续链，得到结构化结果封印 `t11_seal`。报告时重算并与存储 seal 比对：一致 = 自校验 PASS；**基线文件被篡改/损坏由 `--verify-seal` 检出**（详见下方文件模式）。

**文件模式（`--baseline` / `--compare` / `--verify-seal`，跨时点年检 + 篡改可检出）**

| 模式 | 行为 | 退出码 |
|---|---|---|
| `--baseline <file>` | 写年检基线文件（含 impl_id / build_tag / spec_version / dt / config_hash / t9_fingerprint / t11_seal 七字段） | 0 |
| `--compare <file>` | 与基线比对：重算本次 T9 指纹 vs 基线指纹（回放基准）+ 重算封印 vs 基线封印（完整性） | 一致 → 0；漂移/篡改 → 1 |
| `--verify-seal <file>` | 仅重算基线文件封印，验真是否被篡改/损坏 | 一致 → 0；篡改/损坏 → 1 |

> 篡改检出语义：基线文件任意单字段被改而不重算封印，`--verify-seal` 与 `--compare` 均会 FAIL（exit 1）。合法重封（改字段后重跑 `--baseline`）会产生新 seal，属预期行为，非篡改。

## 使用

```bash
# Linux
gcc -I specs -ldl tools/cert-suite/cert_runner.c tools/cert-suite/cert_stimulus.c \
    -lm -o cert-suite
./cert-suite --impl libss-sim.so

# Windows (MSVC)
cl /I specs cert_runner.c cert_stimulus.c /Fe:cert-suite.exe
cert-suite.exe --impl ss-sim.dll

# 默认模式（现行判定 7/7 + 年检层独立报告）
./cert-suite --impl libss-sim.so

# 方向 B 文件模式：写基线 → 次年复检 → 仅验封
./cert-suite --impl libss-sim.so --baseline annual-2026.json   # 写年检基线
./cert-suite --impl libss-sim.so --compare  annual-2026.json   # 次年复检（回放基准 + 封印）
./cert-suite --impl libss-sim.so --verify-seal annual-2026.json # 仅验基线文件封印是否被篡改/损坏
```

> `--impl-id <n>` 可覆盖 impl_id 推断（规范上实现应导出 `aic_impl_id()`；未导出时按路径推断：含 `ss-sim`→0 / `neuron_lif`、`ss-ref`、`ss-ref`→1 / 否则 255 兜底）。`--dt <秒>` 指定仿真步长（缺省 0.001）。

## 输出（v0.9 实测，ss-sim 路径；含方向 B 年检基准层）

```
===== AICU-Ready Cert Suite 判据体系 v0.9（年检基准扩展；spec v6.0）=====
加载被测实现: ./libss-sim.so
判据范围: T1–T4 + T5d + T6 + T7 现行判定（7/7，T6 由 v0.7 计入、T7 由 v0.8 计入）；
          T5a/T5b-1/T5b-2/T5c/T5e/T5f/T8 机制选用；
          T5b-2 = 制造公差放宽版（第 10 项 2026-10-18 拍板）；
          年检基准（方向 B，独立报告不计入 7/7）：T9 回放基准 / T10 精度链 / T11 封印完整性

--- 版本守卫（C7）---
[PASS] 版本一致：0x0600（v6.0）

--- T1 Threshold 行为验证 ---
[PASS] 超阈值 spike 延迟 11.0 ms (窗口 ≤ 50.0 ms)
  → T1 PASS (2/2)
...（T2 / T3 / T4 / T5d / T5a..T8 / T5f / T6 / T7 略，详见 v0.8 输出样例）

===== 汇总 =====
[AICU-Ready 判定] 通过: 7 / 7（T1–T4 + T5d + T6 + T7） ✅ AICU-Ready
[版本退化硬门] T5f legacy: PASS ✅
[机制检出] A B C(弱)
[机制选用项] T5a PASS / T5b-1 PASS / T5b-2(放宽) PASS / T5c PASS / T5e(弱) PASS / T8 PASS

===== 年检基准（方向 B，独立报告，不计入 AICU-Ready 7/7）=====
--- T9 回放基准（Replay Baseline / 确定性）---
  [PASS] 同 impl+同cfg+同刺激+同dt 进程内双跑响应轨迹逐位比对：两次运行完全一致（可复现，年检可比）
        T9 确定性指纹: 895d0434c0e8836bd62e48a96444f08015a8269a03308995a0816ba6026d3541（--baseline/--compare 用于跨时点年检）
--- T10 精度链（Precision Chain / 归因）---
  [PASS] impl_id=0（SS_SIM）; build_tag=unknown; config_hash=84aca3f7034d89eae02a61c6c266f8ecaf7f5f646fb72c8d2ab6047a9372d7b9
--- T11 封印完整性（Seal Integrity）---
  [PASS] 结构化结果链式哈希自校验一致（seal=a36c52f06a222f7b233a673e3bb5ed9b3c3a2bcd28fa170dca4f032c0bca948a）；篡改基线由 --verify-seal 检出
```

**文件模式输出示例**（`--baseline` 写出的基线文件 + `--compare` 次年复检）：

```
# 写基线
[基线] 已写年检基线文件: annual-2026.json（次年 --compare/--verify-seal 复检）

# 次年 --compare（正常，未漂移/未篡改）
===== 年检复检（--compare annual-2026.json）=====
  [PASS] 回放基准：本次 T9 指纹 vs 基线 T9 指纹 一致（行为可复现）
        本次指纹: 895d0434...
        基线指纹: 895d0434...
  [PASS] 封印完整性：基线文件链式哈希重算 一致（未篡改/未损坏）

# 篡改基线（改 t11_seal / t9_fingerprint / config_hash 任一字段而不重封）→ FAIL
===== 封印验真（--verify-seal annual-2026.json）=====
  [FAIL] 基线文件链式哈希重算 不一致（基线文件被篡改或损坏）
```

## 修订史

| 版本 | 日期 | 变更 |
|---|---|---|
| v0.2 雏形 | 2026-10-17 | T1–T3 现行 + T5d 草案（4/4 口径） |
| v0.5 | 2026-10-18 | B 批修宪案落地：T5d 转正计入 5/5；新增 T5a/T5b-1/T5c/T5e/T5f/T8 机制选用项、T6 候选、T7 跳过；版本守卫（C7）先行硬门；配置合法性分级（C4）接入 T4c |
| v0.5 + 第 10 项拍板 | 2026-10-18（当日追加） | T5b-2 制造公差免疫由「待决不执行」改为**放宽版执行**：max-over-N ≤30%（第 10 项用户拍板「放宽」）；保留最严口径 ≤10% 说明（仅输入噪声源可达）；备选方案（收窄参数集 / 均值或分位数判据）整理备查、本版不采用 |
| v0.5 + F11 组合场景补测 | 2026-10-18（当日追加） | [T5b-2 口径] 输出行补组合场景覆盖说明：ss-sim AB 组（噪声+公差同开）max +19.2%(N=20)~+28.0%(N=500) 均 ≤30%，附 N=500 尾部 2pp 余量边界声明；判据数值不变 |
| v0.7 | 2026-10-19 | T6 计入修宪案落地：T6 比例式免疫从候选升格为现行判定 → AICU-Ready 5/5 → 6/6（T1–T4 + T5d + T6）；T7 保留候选；specs/ 四头文件不变（认证口径变更，非契约变更）；双实现（ss-sim + firmware）实跑 6/6 PASS、退出码 0、单测 310/310 无回归；新 annotated tag v0.7（commit 见 git tag） |
| v0.8 | 2026-10-19 | T7 计入修宪案落地：T7 fan-in 时间总和 + 分级裁定从候选升格为现行判定 → AICU-Ready 6/6 → 7/7（T1–T4 + T5d + T6 + T7）；同步修正本 README 判据分级表（T6/T7 由候选移入现行判定，表头 5/5→7/7）与示例输出；背书含义澄清：分级窗内求和 + 主源失效降级行为正确，非「100% 放行」（漏报面 83/200 为降级固有特征）；specs/ 四头文件不变（认证口径变更，非契约变更）；双实现（ss-sim + firmware）实跑 7/7 PASS、退出码 0、单测 310/310 无回归；新 annotated tag v0.8（待用户终审签字后打） |
| v0.9 方向 B | 2026-10-19 | 年检基准层落地（工具/口径扩展，非契约变更，specs/ 四头文件不变）：新增 T9 回放基准（进程内双跑逐位比对 + 确定性指纹 SHA-256）/ T10 精度链（算力归因三元组 impl_id+config_hash+build_tag）/ T11 封印完整性（链式哈希 H(prev‖data) 自校验，对齐 specs v0.9 §3.4）；配套 `--baseline`/`--compare`/`--verify-seal` 文件模式（跨时点年检 + 基线篡改检出）。自包含 SHA-256（K 常量表交叉验证）占位算法，真机换 SM3 同接口。范围切分：通用引擎（T9/T10/T11）云端可做，且 1:1 覆盖 watchdog N5/S3 年检三件套需求；域特定 ±3 bpm 测量基准（团体标准 D4，按架构留域）由 watchdog 自持、方向 B 不定义；watchdog N5/S3 实例化（wd_svcport，S1–S3 占位）为其仓下游任务，非阻塞项。默认模式实跑 AICU-Ready 7/7 PASS + 年检层 T9/T10/T11 全 PASS、退出码 0；文件模式正常路径 exit 0、篡改路径 exit 1（已验证）；单测 310/310 无回归。本 README 同步：标题/功能/判据分级表（新增年检基准行）/测试项（T9-T11+文件模式）/输出（年检段+文件模式示例）/修订史 |
