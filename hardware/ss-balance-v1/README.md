# SS-Balance v1 — 硬件说明

`| EN: SS-Balance v1 — Hardware Notes`

本目录为 `ss-balance-v1`（天平寻宝电路）的硬件工程。

`| EN: This directory holds the hardware project for ss-balance-v1 (balance treasure-hunt circuit).`

## 当前状态（v0.1）

`| EN: Current status (v0.1)`

- **原理图与 BOM**：已完成文档化，见 [`schematic.md`](schematic.md) 与 [`BOM.md`](BOM.md)，并汇总于
  [`../../doc/SchematicDiagram.md`](../../doc/SchematicDiagram.md)。
- **KiCad 工程**：`ss-balance-v1.kicad_pro` / `.kicad_sch` / `.kicad_pcb` 为 **KiCad 7 最小骨架**
  （可打开的空工程容器），**尚未放置符号 / 封装 / 走线**。请在 EDA（KiCad 7+）中依据
  `schematic.md` 与 `BOM.md` 完成实际设计。
  - 设计前需从 KiCad 符号库放置 LM358、电阻、电容、LED、热敏电阻、排针等（见 BOM）。
  - `.kicad_pcb` 仅含层定义与默认网络，板框（Edge.Cuts）与布线需人工绘制。

`| EN: The KiCad files are minimal KiCad 7 skeletons (openable empty containers) without
symbols/footprints/traces placed. Author the actual design in EDA (KiCad 7+) per schematic.md and BOM.md.`

## 与宪法原语的对应（预研，待 F-01~F-03 落实）

`| EN: Mapping to constitution primitives (pre-research, pending F-01~F-03)`

| 硬件实体 | 宪法原语（specs/） |
|---------|------------------|
| 分压点 + RC + 比较器 | `aic_hal_*`（LIF 神经元） |
| 8 路并行 + 权重 | `aic_syn_hal_*`（可编程突触） |
| LM358 滞回阈值 | `aic_neuron_cfg.threshold` |
| RC 时间常数 τ=R·C | `aic_neuron_cfg.tau` |

> 注：v0.1 为"架构标准草案"里程碑（见 `../../doc/DEVELOPMENT_PLAN.md` 路线图），硬件实物
> 设计不在 v0.1 交付范围内；本骨架仅为提前占位，避免 0 字节空壳。
>
> `| EN: v0.1 is the "architecture standard draft" milestone; physical hardware design is out
> of v0.1 scope. These skeletons are placeholders to replace the empty 0-byte shells.`
