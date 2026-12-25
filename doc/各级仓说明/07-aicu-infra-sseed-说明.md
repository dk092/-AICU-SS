# 07 · aicu-infra/sseed（实现域与认证标尺）专属说明

> 实测：112 文件 / 24 md / 209 KB（`tools/` 69 文件、`firmware/` 20、`hardware/` 7、`specs/` 6 头 23 KB）· master `d46c486`（2026-12-17）· 工作区干净 · Apache-2.0

## 1. 定位（一句话）

**它是 AICU-SS 的「实现域」：参考固件 + 参考模拟器 + 认证套件 + 硬件原型。同时它是所有 `aicu-app-*` 仓的验收基准——任何 app 固件最终以本仓 cert-suite 通过为验收条件。**

2026-12-01 从宪法主仓迁出代码与硬件目录后独立成仓。分工很硬：宪法仓**只存规范文本与参考文献**（`specs/ doc/ docs/ knowledge/`），不提供代码与硬件；本仓提供实现，且**不得反向修改 `specs/`**。

## 2. 四个模块

| 模块 | 规模 | 内容 | 性质 |
|---|---|---|---|
| `firmware/ss-balance-v1/` | 24 文件 | LIF 神经元、突触、网络层第二实现（`net_engine.c`）、arduino shim、PC 完整 demo | 参考实现（实现侧） |
| `tools/ss-sim/` | 96 文件 | **主参考模拟器**：12 个单测（392/392 口径）+ `--dvfs` / `--sleep-staging` / `--bus-dma` / `--mismatch` 实验模式 | 实现侧，含 `doc/`（D52–D55、D57 已迁入此处） |
| `tools/cert-suite/` | 含于上 | AICU-Ready 认证套件：T1–T4 + T5d + T6 + T7（**7/7**）+ 年检层 T9/T10/T11 | ⛔ CONTROL（认证标尺） |
| `tools/kicad-extract/` + `tools/e12-check/` | 2 + 2 | KiCad 参数提取（τ / threshold / BOM → `aicu_params.json`）；E12 L2 pinout / L3 零平台依赖静态校验（仓根 `make check-e12`） | 工具 |

## 3. 跨仓最干净的一处设计：自带 specs 副本

`specs/` 副本（6 个头：`aicu_export` / `aicu_hal` / `aicu_neuron_interface` / `aicu_neuron_net` / `aicu_synapse_interface` / `aicu_witness_record`）在本仓内，构建与测试**零跨仓依赖**，不从兄弟仓取头。代价是副本需与主仓保持一致——这一点 `README` 只写了「本仓 specs/ 副本」，**没有像 cane/tomato 那样声明 `vendor_impl.ps1` 同步与校验**，属口径缺口（见 §6 第 3 条）。

## 4. 认证链位置（依赖流向中段）

```
应用锚给场景与不对称代价
  → 宪法判据 specs/（aicu-ss/）
  → 实现与认证（本仓 tools/）
  → 各域参考实现落账见证链
```

## 5. 快速开始（原样，改用本仓 specs）

```bash
cd tools/ss-sim && make all && make test        # 参考模拟器编译 + 单测
cd tools/ss-sim && make lib && ./cert-suite --impl ./libss-sim.so
cd firmware/ss-balance-v1                        # 固件参考实现
cd tools/ss-sim                                  # E12 静态校验在仓根：make check-e12
```

`.exe` / `.dll` / `build/` 已 gitignore。`tests/` 是空目录（历史遗留，单测实际在 `tools/ss-sim/tests/`）。

## 6. 结构问题与缺口

1. **`doc/` 只有 3 个文件**（`D65` P-state 切换暂态功耗、`D66` SATURATED 降级阈值、`pinout-S3.json`），而本仓承载的是「整个实现域」——设计注记被拆散在 `tools/ss-sim/doc/` 与 `README` 正文里。**仓级 `doc/` 缺入口**，新读者无法从根目录找到「实现域的规约在哪」。
2. **`tests/` 空目录**与「单测在 tools/ss-sim/tests」这条事实，是典型的「目录语义与内容不符」——建议直接删目录或放一个 README 指路。
3. **规格副本的同步纪律缺一句**：`specs/` 副本从主仓来，但没有写「谁同步、怎么校验、漂移怎么发现」。相比之下 cane 的 `fw/.vendor/impl.lock` + `verify` 是完整做法，本仓应对齐。
4. **认证套件的「判据原文」外链**：cert-suite 的 7 项判据散在 `tools/cert-suite/README.md`（23 KB）与主仓 KAT 之间，缺一张「T1–T7 / T9–T11 → 判据文件 → 主仓 CONTRACT」的对照表。
5. 缺**一句话边界**：本仓不做产品、不做应用业务；现在只能从「与宪法目录的分工」一节推断。
