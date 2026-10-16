# tools/kicad-extract — KiCad 参数提取器

## 功能

读取 KiCad `.kicad_sch` 原理图文件，自动提取 AICU-Ready 认证所需的物理参数（τ、threshold、reset_level）以及完整的元件清单，输出 `aicu_params.json`。

让物理网络 → 数字网络的对齐自动化：焊完一块板子，跑一下脚本，就能把 τ 和 threshold 算出来，直接喂给 `ss-sim --weight-file` 或 cert-suite。

## 输出格式（aicu_params.json）

```json
{
  "tau": 0.010,
  "threshold": 2.0,
  "reset_level": 0.0,
  "components": [
    { "ref": "R17", "value": "100k", "type": "resistor" },
    { "ref": "C1",  "value": "0.1u", "type": "capacitor" },
    { "ref": "R18", "value": "33k",  "type": "resistor" },
    { "ref": "R19", "value": "51k",  "type": "resistor" }
  ],
  "warnings": []
}
```

当某个参数无法计算时，对应字段为 `null` 且 `warnings` 里有说明。

## 原理

KiCad `.kicad_sch` 使用 S 表达式存储元件定义，核心模式：

```lisp
(comp "R17"
  (property "Reference" "R17")
  (property "Value" "100k")
  ...
)
```

脚本通过正则匹配提取所有元件的 `ref` 和 `value`，解析成物理单位，然后：

| 参数 | 计算逻辑 | ss-balance-v1 示例 |
|------|---------|-------------------|
| **τ** | 找到一个 R + 一个 C 构成 RC 组合，τ = R × C | R17(100kΩ) × C1(0.1μF) = 10 ms |
| **threshold** | 找到两个分压电阻 R₁ + R₂，threshold = VCC × R₂ / (R₁ + R₂)，VCC 假设 3.3V | R18(33k) + R19(51k) → 3.3 × 51 / 84 ≈ 2.0V |
| **reset_level** | 默认 0.0V（由硬件 LM358 输出低电平决定） | 0.0 V |

## 使用

```bash
python kicad_extract.py hardware/ss-balance-v1/ss-balance-v1.kicad_sch
# 输出到 stdout，同时写 aicu_params.json
```

仅依赖 Python 3 标准库（`re`、`json`、`sys`、`os`）。

## 限制

- KiCad S 表达式是扁平的 `.kicad_sch`；复杂层次化原理图（`sheet` 引用）暂不支持
- "找到一个 R 和一个 C 连到同一个节点" 的精确判断需要解析 KiCad 的 net list（`.kicad_sch` 里的 `wire` / `net` 段），当前版本用启发式：找到原理图里的 **所有** R 和 C，用"最大 R × 最小 C"作为 τ 候选（对 ss-balance-v1 这种单 RC 电路足够）
- 分压电阻识别：启发式找 **值最大的两个串联 R** 作为分压对（实际板上需要确认拓扑）
- 如需精确拓扑分析，建议用 KiCad 自带 Python API (`pcbnew` / `eeschema`) 从 `.kicad_sch` 里导出完整 netlist 再计算

## 参考

- 本工具的输出格式与 `tools/ss-sim/FORMAT.md` §2 的 `aicu_cfg` 字段对齐
- 目标硬件：`hardware/ss-balance-v1/BOM.md`
- 预期结果：τ ≈ 10 ms，threshold ≈ 2.0 V
