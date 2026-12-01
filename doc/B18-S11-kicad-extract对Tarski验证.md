# S11 验证报告：kicad-extract 对 Tarski-Schematics 交叉验证（2026-10-19）

## 结论（先行）

**验证通过，但通过了两次才通过。** 从 Tarski-Schematics（pin `66de881f`，KiCad 20250114 真实文件）成功机器提取 LIF 神经元物理参数，与 `specs/aicu_neuron_interface.h` 契约逐字吻合；同时暴露原工具**两处真实 bug**（从未在真实 KiCad 文件上运行过）与主仓硬件侧的空壳问题。工具已升级（v2），提取结果、方法与证据链全部记录在案。

## 提取结果（Tarski `Neuron/Current Neuron New.kicad_sch`，语义配对法）

| 参数 | 提取值 | 证据元件 | 方法 |
|---|---|---|---|
| **τ** | **1.200 ms** | `R_leak=120kΩ × C_mem=10nF` | semantic |
| **threshold（分压比）** | **0.1546** | `R_bottom=1.5M / (R_top=8.2M + R_bottom=1.5M)` | semantic |
| threshold（绝对电压） | 不可确定 | 供电轨未在原理图内声明（仅 GND/VCC 标签） | — |
| reset_level | 缺省 0.0V | 有 `C_reset=7pF` 复位回路，未做电路级推导 | — |
| 突触权重（附加） | 5k–35k（7 路） | single-neuron.kicad_sch 的 `S1..S7`（10k/20k/30k/5k/25k/15k/35k） | semantic |

同文件其余机器可读元件：`C_stretch=10pF`、`C_adapt=4.7nF`、`C_bypass=10nF`、`R_stretch=150k`、`R_charge=1k`、`R_inject=2.2M`、`R4/R3=10M`、比较器 `LMV7219M5X`。

## 与 specs 契约的对照

specs（`aicu_neuron_interface.h`，v0.9）对三参数的契约：

| specs 契约 | ss-balance-v1（EXAMPLE） | Tarski（第三方真实硬件） | 判定 |
|---|---|---|---|
| `float tau; // 膜电位时间常数 (s)，tau = R * C` | 10 ms（100kΩ × 0.1µF，schematic.md） | **1.2 ms（R_leak × C_mem）** | ✅ 语义逐字吻合 |
| `float threshold; //【强制】启动线 VT+ (V)` | ≈2.0 V（51k/(33k+51k)×3.3V） | 分压比 0.1546（轨压未声明） | ✅ 结构吻合（比较器分压点） |
| `float reset_level; // 复位电平 (V)：spike 后瞬时复位` | 0 V（LM358 低电平） | C_reset 回路存在，未量化 | ⚠️ 结构存在、值未导出 |
| 数值本身 | — | — | ✅ **宪法不规定数值**：10ms vs 1.2ms（差 8.3×），印证域中立 |

**核心结论：specs 的「τ = R×C + threshold + reset_level」三参数抽象，对一个完全独立的第三方模拟神经元硬件（Tarski，BCM 双极晶体管 + 电流镜突触 + LMV7219 比较器）成立且可无歧义映射。** 域中立性获得第一个跨实现实证。突触侧同理：Tarski「权重 = 电阻值」与 `aicu_synapse_interface.h` 权重字段同构。

## 过程中发现并修复的问题

1. **原工具 bug①（致命）**：`classify_component` 中 `re.match(r'^[A-Za-z]+', ref)` 无捕获组却取 `group(1)` → 任何带有效 refdes 的输入直接 `IndexError` 崩溃。证明该工具**从未在真实 KiCad 文件上运行过**（此前唯一"输入"是主仓空壳 kicad_sch）。
2. **原工具 bug②**：`parse_value` 单位正则只收单字母（`100k`），Tarski 的 `10nF`/`7pF`/`4.7nF` 全部解析失败被丢弃 → 电容漏检。
3. **原工具局限③**：只认旧版 `(comp ...)` 格式；KiCad 20230121+ 的 `(symbol (lib_id ...))` 实例格式解析为 0 元件。
4. **主仓空壳问题**：`hardware/ss-balance-v1/ss-balance-v1.kicad_sch` 仅 22 行、无任何元件实例（generator "workbuddy"）——ss-balance-v1 的 τ/threshold 实际出自 `schematic.md`/`BOM.md` 文档而非机器可读原理图。工具对主仓电路**没有机器输入**。这与 C 批「图纸不采信」是同类资产的轻量版，建议随 C 批重绘一并解决。

## 工具升级交付（kicad_extract.py v2）

- **双格式解析**：旧版 `(comp ...)` + 新版 `(symbol (lib_id ...) ...)` 实例（跳过 `#PWR`/`#FLG` 电源符号）；库符号定义区（无 lib_id）天然不误入。
- **语义名优先**：`R_leak/C_mem`（τ）、`R_top/R_bottom`（threshold 分压）语义配对优先于「最大 R × 最小 C」启发式——后者在 Tarski 上会错配 `R_top 8.2M × C_reset 7pF`。启发式回退时在 warnings 与 `methods` 字段明确标注。
- **双字母单位**：`10nF`/`7pF`/`4.7uF` 等正确解析。
- **method/evidence 追踪**：JSON 输出每条参数的 `method`（semantic/heuristic）与 `evidence`（元件对与算式），供审计。
- **`--divider-vcc` 选项**：分压轨压显式指定；未指定时只输出分压比并警告（不臆造绝对电压）。
- CLI 向后兼容（位置参数 + `-o` + `--vcc` 不变）。

## 诚实边界（未验证/不验证）

- **Tarski 层次化设计**（`Expanded Design/single-neuron.kicad_sch`）的 R/C 在 `sub-modules.kicad_sym` 库符号**图形**内，无机器可读值——本工具不展开 kicad_sym，该层级参数不可自动提取（人工核对路径保留）。
- **Tarski-Emulator 未拉取**：其 README 称仿真数值「calibrated to these schematic values」，本报告未验证该校准一致性（submodule 未初始化，github 直连不通，经 gh-proxy 仅取 Schematics）。
- **仿真精度 ~85% MNIST 声明未独立复现**（Tarski README 自列 TODO，非本 S11 范围）。
- **Tarski 供电轨**（3.3V/5V）未在其原理图内声明，threshold 绝对电压待其 Emulator/文档确认。

## 复现方式

```bash
# 输入：aicu-ss-ref-tarski/third_party/Tarski-Schematics @ 66de881f
python3 tools/kicad-extract/kicad_extract.py \
  "Neuron/Current Neuron New.kicad_sch" -o tarski_params.json [--divider-vcc 5.0]
```

## 变更记录

| 日期 | 变更 |
|---|---|
| 2026-10-19 | S11 完成：工具升级 v2（双格式/语义优先/单位修复/method 追踪）+ Tarski 提取验证（τ=1.2ms、ratio=0.1546）+ specs 域中立跨实现实证 + 4 项问题发现（含 2 个工具真实 bug + 主仓空壳） |
