# hardware/ss-balance-v1 — EXAMPLE / 非标准参考硬件

> **本目录下所有文件均为 EXAMPLE（示例），不是 AICU-SS 宪法（specs/）的一部分。**
> AICU-Ready 认证只检查 `specs/` 下的接口契约，不检查本目录下的任何硬件设计。

## 本目录是什么

本目录包含 ss-balance-v1 的**参考硬件设计**（原理图、PCB、BOM）。它的作用是：

1. **物理原型**：用 ~¥25 的分立元件（LM358 + RC + NTC 热敏电阻 + 2N7000）在面包板上实现 AICU-SS 的核心物理原语（RC 积分 → 阈值比较 → spike）
2. **PROTOTYPE_VALIDATION_PLAN.md 形态 2A**：即那份文档里"基础反射板"的硬件设计落地
3. **给硬件实现者一个起点**：告诉厂商/开发者"宪法原语可以用哪些 off-the-shelf 元件搭出来"

## 本目录不是什么

- ❌ **不是标准硬件**：AICU-Ready 认证不要求厂商用 LM358 或任何具体元件，只要实现 specs/ 里的接口就行
- ❌ **不是量产设计**：没有考虑 EMC、抗干扰、工业级温度范围、批量可制造性
- ❌ **不是 Tarski 硬件**：Tarski 是 3442 元件、四层板、电流镜可编程突触的高级设计；本目录是最小化面包板原型

## 文件说明

| 文件 | 作用 |
|------|------|
| `schematic.md` | 原理图文字说明（RC 积分 + LM358 滞回比较器 + 8 路 NTC 选通） |
| `BOM.md` | 物料清单 + 成本估算（基础版 ~¥25，含辅助元件 ~¥35） |
| `ss-balance-v1.kicad_*` | KiCad 工程文件（PCB / 原理图 / 工程配置） |
| `README.md` | 板级说明 |

## 与 specs/ 的边界

```
specs/                        宪法（强制，AICU-Ready 必须实现）
└── aicu_neuron_interface.h      定义"SS 单元必须有 tau/threshold/reset_level"
                                 ← 本目录的 RC（R17=100kΩ + C1=0.1μF → tau≈10ms）
                                   和 LM358 反相端分压（R18+R19 → threshold≈2.0V）
                                   就是这几个参数的一个具体实例化

hardware/ss-balance-v1/       EXAMPLE（非强制，参考用）
└── BOM / schematic / KiCad      ← 告诉实现者"这些参数可以用这些元件搭出来"
```

## 许可证

与 AICU-SS 主仓一致：Apache License 2.0。
