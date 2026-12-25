# 08 · aicu-ref/tarski（LIF 神经元参考实现）专属说明

> 实测：**7 文件 / 4 md / 8 KB**（不含 third_party）· master `2cdac1a`（2026-12-14 补 gitignore）· 工作区干净
> 派生自 `ETM-Code/Project-Tarski`（Apache-2.0）

## 1. 定位（一句话）

**它是「外部参考实现」而不是标准**：用别人的模拟 SNN 项目来印证 AICU-SS `specs/` 里「模拟 LIF 神经元 + 可编程模拟突触」这套抽象真的可行，并提供硬件精确模拟器 / 训练链作为参考工具。

唯一使命写得很清楚：**印证主仓 specs 的抽象是否可行。代码实现自由度高，但输出必须对齐 specs 接口。**

## 2. 三层归属

| 子目录 / 资产 | 三层 | 保留内容 | 已移到备份 |
|---|---|---|---|
| `third_party/Tarski-Schematics` | 🔵 物理层 | components 组件库（968 files）、KiCad schematic | `.kicad_pcb` 布局、Gerber、datasheet PDF |
| `third_party/Gilgamesh` | 🔵→🟠 物理→判决 | `src/` RC 膜电位模型、`configs/`、`Cargo.toml` | MNIST 训练集（212 MB）、model 权重、SPICE 输出、frontend |
| `third_party/Tarski-Emulator` | 🟠 判决层 | `src/` + `crates/` Rust 模拟器、`spice/`、`configs/` | frontend Web UI（含 10 MB PCB SVG） |
| `synapse_ref/` | 我方实现 | 基于 Tarski 突触重做，印证 `aicu_synapse_interface.h` | — |
| `emulator_ref/` | 我方封装 | 对 Gilgamesh / Emulator 的封装 + 测试 | — |

**精简原则**：只留源码 / 原理图 / 组件库；485 MB → 154 MB zip。

## 3. 子仓 pin（2026-10-16）

| 子仓 | 固定 commit |
|---|---|
| Gilgamesh | `2dfa952abe8b592138e7afb74c7118f3b28fd958` |
| Tarski-Emulator | `051da0f915cd601931fd79673af475a8355cc0ca` |
| Tarski-Schematics | `66de881ff7c5eb36d161aa29d653229477460bee` |

拉取：`git submodule update --init --recursive`。**坑已记录**：本机全局 `.gitconfig` 有 `github.com → github.com.cnpmjs.org` 重写，502 时用 `GIT_CONFIG_GLOBAL=/dev/null` 绕过。子仓已 pin，不自动跟随上游 main。

## 4. 署名义务（本仓唯一的法律面）

上游 Apache-2.0（ETM-Code / Eoghan Collins / Mateusz Brucki），**必须保留上游 `LICENSE` 与 `NOTICE`**，本仓追加自己的 `NOTICE`，改动记 `DERIVED.md`。

## 5. 本次实测发现的三处缺口（已核实，非推测）

| # | 缺口 | 实测 | 影响 |
|---|---|---|---|
| 1 | **缺 `LICENSE`** | 仓根只有 `.gitignore / .gitmodules / DERIVED.md / NOTICE / README.md` + 三个目录 | 直接违反 README §3 与 Apache-2.0 §4(a)：派生分发须随附许可证副本 |
| 2 | **备份不存在** | README 与 `third_party/README.md` 都写「完整备份在 `_archive/tarski-third_party-backup-2026-12-14/`（154 MB zip）」，实测该目录**不存在** | 「随时可恢复」这句目前不成立；被精简掉的 460 MB 无本机副本 |
| 3 | **Schematics 未检出** | `third_party/Tarski-Schematics/` 子项数 = 0（Gilgamesh 有 `.git` 与目录、Emulator 15 项） | 物理层参考（898 组件库）实际不可读，README 却已按「已 pin」描述 |

另：`synapse_ref/`、`emulator_ref/` 各仅 1 个文件（占位 README），对应「验证 TODO」两条尚未开始——这一条 README 已诚实标注，不算缺口。

## 6. 对主仓的意思

- 主仓 README 生态矩阵写本仓「⚪ 未开始（骨架待补）」，与本仓实际（已派生成仓、子仓已 pin、有两处占位实现）不一致；但按上面三处缺口看，**「未完成」这个判断方向是对的，只是理由写错了**。
- 主仓 `doc/B32-reference-tarski.md` 是本仓的论证依据；本仓 README 只做入口，不复述论证——这个分工值得保持。

## 7. 建议的处理顺序（不是待办，是判断）

1. 先补 `LICENSE`（合规红线，成本几分钟）；
2. 再决定 `_archive` 备份是重建还是把 README 里那句改成「备份在本机某处 / 未备份」——**当前写法是不可验收的陈述**；
3. 最后初始化 Schematics 子模块，或把它从「已 pin」改成「未检出，需 `submodule update`」。
