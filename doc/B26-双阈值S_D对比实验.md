# AICU-SS 双阈值 S/D 对比实验报告（番茄灯场景，组织计划阶段 1）

| 属性 | 内容 |
|------|------|
| 日期 | 2026-10-17 |
| 出处 | `doc/C50-ORG_EVOLUTION_PLAN.md` 开放待办 #6（阶段 1 对比数据）+ §5.3 锚点规划（"v0.5 定稿时数据回填 §5.2-5"） |
| 目的 | 番茄灯干扰检测场景下，**单阈值模型 S**（v0.1 退化语义，现状 StateManager 动力学等价）与**双阈值+不应期模型 D**（v0.5 草案机制 A/B）同刺激流对照，为 T5a/T5c 提供应用级证据 |
| 工具 | `tools/ss-sim/ss_dual.c`（`--dual-threshold`，非宪法扩展，与 `--mismatch` / `--noise-baseline` 同级） |
| 约束 | 不进 specs/、不动 cert 路径、默认路径零变化（加法演进纪律）；本次数据在 Windows/MinGW-w64 UCRT 本地复现，与 Linux 记录逐项一致 |
| 环境 | msys2 ucrt64 gcc 16.2.0；配套修复见下文§5（Windows 静态链接补丁 + mismatch 跨平台可复现） |

## 1. 协议（全部参数来自实验输出，seed=42 固定可复现）

| 参数 | 值 | 说明 |
|------|-----|------|
| VT+ / VT− | 2.00V / 1.80V | 模型 D 启动线 / 重新武装线 |
| reset（D） | 1.85V | D 的 spike 后瞬时复位值（≥ VT−，滞回纪律见 ss_dual 单测 5） |
| τ | 0.10s | 人活动级时间尺度（Tarski spike 级 1.2ms → 秒级适配，ORG 计划 §3） |
| refractory | 0.20s | 模型 D 绝对不应期（专注期输入长门控） |
| 番茄周期 | focus=1500s / break=300s × 4 | — |
| 干扰率 | 12/min（focus）/ 3/min（break） | 泊松过程 |
| 脉冲 | 3.00V × 0.5s | 显著超阈（避 LIF 渐近不可达坑） |

## 2. 实测结果（同刺激流，seed=42）

| 指标 | 模型 S（单阈值） | 模型 D（双阈值+不应期） |
|------|----------------|----------------------|
| focus 段 spike | **4444** | **0** |
| break 段 spike | 176 | 88 |
| 总发放 | **4620** | **88** |
| chatter（<0.5s 间隔） | **3546** | 46 |
| focus 段被门控屏蔽的干扰事件 | — | **1110**（全部） |
| 重新武装次数 | — | 88 |

前 8 次 spike 时间戳（s）：S = 9.1 / 9.2 / 9.3 / 9.5 / 14.4 / 14.5 / 14.6 / 14.7（focus 段密集 chatter）；D = 1515.2 / 1515.5 / 1518.5 / 1518.8 / …（首个 break 段才响应，focus 段全程静默）。

## 3. 结论（v0.5 判据的应用级证据）

1. **T5c 不应期的应用映射成立**：番茄灯"专注期间禁用 PIR"（25 分钟屏蔽输入）在模型 D 下由 refractory 门控精确兑现——1110 次 focus 段干扰零响应，模型 S 同刺激流下 4444 次响应（其中 3546 次是 chatter）。
2. **T5a 迟滞的应用判据有量化基线**：chatter 抑制比 3546 → 46（约 77×）；总发放 4620 → 88（约 52×）。慢扫描免疫的微观判据（ss_dual 单测 1）在此获得宏观场景背书。
3. **重新武装被动完成**：D 的 88 次 spike 全部由漏电跌破 VT− 后重新武装产生（无外部 reset）——委托/被动复位的"单启动种子"哲学在应用场景再次验证（与 T5d、cert 4/4 回归一致）。
4. **break 段行为分化有意义**：D 在 break 段仍响应（88 次），说明门控是**时段语义**而非全局静默——与番茄灯产品逻辑（专注屏蔽、休息放行）一致。

## 4. 复现方式

```bash
cd tools/ss-sim && make sim
./ss-sim --dual-threshold                    # 默认：4 番茄周期，seed=42
./ss-sim --dual-threshold --tomato-cycles 8  # 加长对照
```

## 5. 本次复现的配套修复（实现层，不动宪法）

1. **Windows 静态链接补丁**：`specs/aicu_export.h` 在 `_WIN32` + 未定义 `AIC_BUILD_DLL` 时把 `AIC_EXPORT` 展开为 `__declspec(dllimport)`，静态可执行（sim / uno / run_tests）引用 HAL 符号变成 `__imp_*` 导入项而链接失败——Windows make/CMake 路径从未跑通（CI 仅 Ubuntu）。修法在构建层（Makefile / CMakeLists 补 `-DAIC_BUILD_DLL`，Linux no-op），**未动 specs/**（红线 #1）；宪法层是否给静态构建加正式出口留线二。
2. **mismatch 跨平台可复现**：`ss_neuron.c` / `mismatch.c` 的 `gauss_rand()` 原用 libc `rand()`——glibc 与 MSVCRT 算法不同且 `RAND_MAX` 不同，同种子序列不同，实验数字跨平台不可复现（F11 报告 B 组数字因此只是 glibc 的一次抽样，详见该报告修订记录）。改为自含 LCG+Box-Muller（与 ss_noise.c 输入噪声同款）。

## 6. 与判据体系的挂接

| 判据 | 本报告数据的作用 |
|------|-----------------|
| T5c 不应期（机制 B） | 应用级证据：focus 门控 1110/1110 屏蔽 |
| T5a 迟滞免疫（机制 A） | 应用级量化：chatter 3546→46、总量 4620→88 |
| T5d 可重新武装 | 被动漏电重新武装 88 次的场景级再现 |
| T7/T8（番茄灯锚点，待定） | "专注屏蔽/休息放行"的时段语义原型 |

---
*实验代码：`tools/ss-sim/ss_dual.{c,h}`（非宪法扩展）；单测：`tools/ss-sim/tests/test_dual.c`（5 项，含 reset 纪律）。*

*Licensed under the Apache License, Version 2.0*
