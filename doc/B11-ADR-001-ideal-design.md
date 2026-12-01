# ADR-001：AICU-SS 理想架构与设计边界（v2 · 已拍板，可执行）

- 状态：**Approved（设计决策已于 2026-10-16 由用户拍板，可执行落地）**
- 日期：2026-10-16
- 决策人：chider
- 关联：`README.md`（愿景）、`C38-STRATEGIC_ROADMAP.md`（战略层）、`C37-DEVELOPMENT_PLAN.md`（工程层）
- 变更记录：
  - **v2 · 2026-10-16**：用户通过四轮决策拍板推翻 v1 的 D1/D5/D7，确立本仓"双轨模型"（specs 宪法 + firmware/hardware EXAMPLE），固件框架改为 Arduino 为主后迁移 ESP-IDF
  - **v1 · 2026-10-16**（已废弃）：本仓仅留 specs 纯标准，实现迁出独立仓；v0.1 暂不做固件

## 1. 背景与问题陈述

`git pull` 远端后，仓库从"标准库骨架"变为含 `specs/` `firmware/` `hardware/` `doc/` 的结构，但与 README 愿景存在系统性偏差：

1. **定位漂移**：README 称本仓为"架构标准定义库（宪法），不含具体实现"；实际已含 `firmware/`（实现）与 `hardware/`（设计）。
2. **标准自相矛盾**：`doc/Readme.md` 描述的接口是 `aic_neuron_cfg`（双阈值）+ `aic_hal_*`；实际 `specs/aicu_bal.h`（宪法本身）是 `bal_config`/`bal_result` + `bal_*`。两套 API 命名空间、结构体、函数集完全不同。
3. **承诺文件缺失**：doc 称新增 `doc/B16-SchematicDiagram.md` 与 `firmware/CMakeLists.txt`，实际均不存在；`hardware/ss-balance-v1/*.kicad_*` 为 0 字节空壳。
4. **实现为桩**：`firmware/aicu_bal.c/.ino` 的 `bal_weigh()` 永远返回 255（无异常），核心"天平找钥匙"判决未实现；`firmware/aicu_bal.h` 是 `specs/aicu_bal.h` 逐字副本（违反 DRY）。
5. **孤儿残留**：`core/integrate.c`、`reference_impl/rc_membrane.c` 为 0 字节未跟踪；`specs/aicu_features.h` 整体被注释。
6. **README 陈旧**：仍引用已删的 `aicu_hal.h` 与从未创建的 `aicu_neuron_interface.h`；LICENSE 链接错误（`https://tencent.yuanbao/LICENSE`）。

## 2. 已拍板的设计决策（v2）

| # | 维度 | 决策 | 拍板来源 |
|---|------|------|----------|
| D1 | 仓库边界 | **双轨标注**：`specs/` 为宪法（唯一规范内容）；`firmware/` 和 `hardware/` 为"非标准参考实现"（EXAMPLE 标签），与标准物理隔离但共仓 | 用户四决策 Q4 |
| D2 | 标准原语 | **神经元膜电位模型**（RC 积分 → 阈值 → 发放）为宪法原语。 | v1 确认，延续 |
| D3 | 推进方式 | 本 ADR 定稿后立即执行 v0.1 重构。 | v1 确认，延续 |
| D4 | 阈值模型 | **v0.1 单阈值**（tau / threshold / reset_level），双阈值 + 不应期作为加法在 v0.5 纳入宪法 | 用户四决策 Q1 |
| D5 | 固件框架 | **v0.1 Arduino 为主**（最快出 demo），v0.4 起迁移 ESP-IDF 作为主框架 | 用户四决策 Q2 |
| D6 | features | `specs/aicu_features.h` **v0.1 直接删除**（当前为坏代码：整体注释 + 引用未定义符号）；v0.5 重新设计为可插拔特征码接口 | 用户四决策 Q3 |
| D7 | 示例定位 | **ss-balance-v1 = 宪法具象化 demo**（本仓 firmware/hardware 目录下 EXAMPLE），**Watchdog4heart-BT = 上层应用消费标准的示例**（独立实现仓），双轨并行 | 用户四决策 Q4 |
| D8 | 战略取向 | **标准优先**（A 选项），吸收 B（参考实现优先）精华：v0.1 以标准为核心交付，用 ss-balance-v1 作为具象化 demo | 战略层 ADR-001 |
| D9 | 第三方代码 | **双仓隔离 + submodule pin**：标准仓（宪法）外，Project Tarski 衍生代码独立置于 `aicu-ss-ref-tarski/` 参考实现仓；通过 git submodule 固定引入上游 Gilgamesh / Tarski-Emulator / Tarski-Schematics 并 **pin 到固定 commit**；保留上游 Apache 2.0 LICENSE/NOTICE；PoC 须独立验证，不得当已验证模块 | 用户拍板（双仓方案） |

## 3. 理想架构：本仓 = 宪法 + EXAMPLE（双轨）

```
AICU-SS/                       本仓 = 宪法 + EXAMPLE（双轨标注）
├── specs/                     ⚖ 宪法（唯一规范内容，不接受实现）
│   ├── aicu_neuron_interface.h  神经元膜电位原语（核心标准，新建）
│   └── aicu_hal.h                HAL 总入口（include 上述接口 + 平台无关宏）
├── doc/                       文档（单一信息源）
│   ├── B11-ADR-001-ideal-design.md  本设计决策记录
│   ├── C38-STRATEGIC_ROADMAP.md      战略层（生态位、选项、路线、指标）
│   ├── C37-DEVELOPMENT_PLAN.md       工程层（v0.1–v0.5 交付物、验收标准）
│   └── B16-SchematicDiagram.md       ss-balance-v1 电路说明（补建）
├── firmware/                  🔧 EXAMPLE / 非标准参考实现
│   └── ss-balance-v1/
│       ├── EXAMPLE.md             目录头声明（非标准，仅演示）
│       ├── aicu_bal.c           bal_* 应用特化实现（内部调用 aic_hal_*）
│       └── ss_balance.ino       Arduino 主文件（v0.1 主框架）
├── hardware/                  🔧 EXAMPLE / 非标准参考硬件
│   └── ss-balance-v1/
│       ├── EXAMPLE.md             目录头声明（非标准，仅演示）
│       ├── schematic.md          原理图说明
│       ├── BOM.md                物料清单
│       └── *.kicad_*             KiCad 工程（补实）
├── README.md                  愿景 + 使用指引（改写，指向 specs/，明确双轨）
└── LICENSE                    Apache-2.0（修正错误链接）

（删除）specs/aicu_bal.h  specs/aicu_features.h
        core/  reference_impl/  doc/Readme.md(5/12 旧变更说明)
```

**双轨边界红线**：
- `specs/` 只放规范头，不含实现；任何硬件厂商必须实现 `specs/` 定义的接口才算"AICU-Ready"。
- `firmware/` 和 `hardware/` 目录头部必须有 `EXAMPLE / 非标准参考实现` 声明；其接口（如 `bal_*`）可以是应用特化的，不强制对齐 `specs/`。
- 组织层面：AICU-SS 仓 = 标准 + EXAMPLE；Watchdog4heart-BT 仓 = 独立实现（上层应用消费标准）。

## 4. 宪法：神经元膜电位原语（specs/aicu_neuron_interface.h，v0.1 单阈值）

```c
// specs/aicu_neuron_interface.h  — AICU-SS 宪法 v0.1
#ifndef AIC_NEURON_INTERFACE_H
#define AIC_NEURON_INTERFACE_H
#include <stdint.h>

// 硅基种子（SS）：模拟微积分器（RC 膜电位）的物理参数
struct aic_neuron_cfg {
    float tau;          // 膜电位时间常数 (s)，由 RC = R*C 决定
    float threshold;    // 发放阈值 (V)
    float reset_level;  // 复位电平 (V)
    float dt;           // 积分步长 (s)，<= 0 时实现取默认值（建议 0.001）
};

// 厂商必须实现的 HAL（宪法级）
void aic_hal_init(const struct aic_neuron_cfg *cfg);
void aic_hal_feed_input(float voltage);   // 喂入连续模拟信号（积分）
int  aic_hal_check_spike(void);           // 膜电位超阈值则发放，返回 1
void aic_hal_reset(void);                 // 复位到 reset_level
float aic_hal_read_membrane(void);        // （推荐）观测当前膜电位
#endif
```

> 说明：天平 BAL 电路（ss-balance）本质就是该原语的一个物理实例化——RC 膜电位 = 低通积分，LM358 阈值 = 发放，滞回 = 不应期/复位。因此 `bal_*` 是"应用特化包装"，不进 `specs/`，留在 `firmware/ss-balance-v1/` EXAMPLE 轨道。

## 5. 决策日志（用户四拍板）

| # | 问题 | 战略层推荐 | 用户决策 | 理由（待补充） |
|---|------|-----------|----------|---------------|
| Q1 | v0.1 阈值模型 | v0.1 单阈值，v0.5 加双阈值 | **同推荐** | — |
| Q2 | v0.1 固件框架 | ESP-IDF 为主（避免双桩 + Arduino 抽象层不足） | **Arduino 为主，后迁移 ESP-IDF** | 用户更看重"最快出 demo"，接受后续迁移成本 |
| Q3 | features.h 去留 | v0.1 删除，v0.5 重新设计 | **同推荐** | — |
| Q4 | 示例定位 | ss-balance-v1 = 宪法具象化 demo；Watchdog4heart-BT = 上层应用消费标准的示例，双轨并行 | **同推荐** | — |

**Q2 的迁移计划（战略层建议，待用户确认）**：
- v0.1–v0.3：Arduino `.ino` 为主，验证 ss-balance-v1 判决逻辑
- v0.3：`specs/` 加 `#ifdef` 钩子预留 ESP-IDF 适配点
- v0.4：当 Watchdog4heart-BT 需要多 SS 单元级联时，迁移到 ESP-IDF
- 迁移触发信号：Arduino 的 `analogReadResolution` / 定时器精度不够用

## 6. 参考实现与第三方代码管理（Project Tarski → aicu-ss-ref-tarski）

AICU-SS 标准本身不含实现，但制定标准需要至少一个可工作的参考实现来印证抽象。经对比，Project Tarski（ETM-Code，Apache 2.0）与 AICU-SS 底层物理计算哲学一致，且其两块能力正好补上标准当前悬空的部分：**可编程模拟突触** 与 **硬件精确模拟器 / 训练链**。故采用"双仓隔离"方案将其作为参考实现来源，而非竞争对手。

**管理规则（决策 D9）**：
- **双仓隔离**：标准仓（宪法，`specs/`）之外，Tarski 衍生代码独立置于 `aicu-ss-ref-tarski/` 参考实现仓（独立 git 仓库，不通过 submodule 混入标准核心）。主仓仅以 `doc/B32-reference-tarski.md` 记录其作者、经历与作用。
- **submodule 固定引入**：在 `aicu-ss-ref-tarski/` 内以 git submodule 引入上游 `Gilgamesh` / `Tarski-Emulator` / `Tarski-Schematics`，并 **pin 到固定 commit**（上游重构频繁，禁止跟踪 `origin/main`）。命令与 pin 要求见该仓 `README.md` / `DERIVED.md`。
- **许可证合规**：上游全家 Apache 2.0，与 AICU-SS 同许可证、无传染性。采用义务：保留上游 `LICENSE`；保留/追加 `NOTICE`（署 ETM-Code / Eoghan Collins / Mateusz Brucki + 原仓链接）；改动文件标注"改了什么"；不得用 "Tarski / Gilgamesh" 名称或商标暗示其背书。
- **PoC 验证义务**：上游官方自评"这是概念验证（PoC），不是成品"——端到端 MNIST 尚未在板子跑通，精度/功耗数字来自训练模型 + 硬件精确模拟器，**非 bench 实测**。作为"参考"采纳，**必须独立验证**，不得当作已验证模块直接进标准。

**与标准的映射**：

| Tarski 能力 | AICU-SS 标准 | 状态 |
|---|---|---|
| 模拟 LIF 神经元（RC + 比较器） | `specs/aicu_neuron_interface.h` | 印证（D2 原语） |
| 电流镜可编程突触 {−7…+7} | `specs/aicu_synapse_interface.h` | 本次新建（见第 7 节落地项 14） |
| 模拟 NPU（异构计算单元） | aicu-bus 纳管的异构单元 | 架构示意 |

## 7. 落地清单（v0.1 可执行）

| # | 交付 | 目标 |
|---|------|------|
| 1 | 新建 `specs/aicu_neuron_interface.h`（第 4 节内容） | 宪法定稿 |
| 2 | 重写 `specs/aicu_hal.h` 为 include 该接口的总入口 | 宪法入口 |
| 3 | 删除 `specs/aicu_bal.h`、`specs/aicu_features.h` | 清宪 |
| 4 | 将 `firmware/` 统一为 `firmware/ss-balance-v1/`，目录头加 `EXAMPLE.md` | 轨道隔离 |
| 5 | 重写 `firmware/ss-balance-v1/aicu_bal.c` 实现真实判决（`bal_weigh()` 不再返回 255） | demo 具象化 |
| 6 | 加 `firmware/ss-balance-v1/ss_balance.ino` Arduino 主文件 | v0.1 主框架 |
| 7 | 补实 `hardware/ss-balance-v1/` KiCad / schematic.md / BOM.md，目录头加 `EXAMPLE.md` | demo 硬件 |
| 8 | 删除孤儿：`core/`、`reference_impl/`、`firmware/aicu_bal.h`（与 specs 重复的副本） | 清孤 |
| 9 | 删除过时 `doc/Readme.md`（5/12 旧变更说明） | 清旧 |
| 10 | 改写 `README.md`：定位改为"宪法 + EXAMPLE 双轨"；修正 `aicu_hal.h`/`aicu_neuron_interface.h` 引用；修正 LICENSE 链接；修复愿景表 markdown | 修文 |
| 11 | 新建 `doc/B16-SchematicDiagram.md` 说明 ss-balance-v1 电路 | 补建 |
| 12 | 新建 `tools/ss-sim/` PC 端 SS 行为模拟器（纯 C 实现 `aic_hal_*`） | 零硬件门槛 |
| 13 | commit `refactor: align repo to ADR-001 v2 dual-track model` + `git tag v0.1.0` | 发布 |
| 14 | 建立 `aicu-ss-ref-tarski/` 参考实现仓（git init + 骨架 README/NOTICE/DERIVED/.gitmodules/synapse_ref/emulator_ref）+ `doc/B32-reference-tarski.md`（双仓方案） | 参考实现基线（已完成） |

**验收标准**：见 `C37-DEVELOPMENT_PLAN.md` 1.1.4 节。

## 8. 进度追踪（v0.1 快照 · 2026-10-16）

> 纳入 aicu-ss-ref-tarski 子仓（Tarski 三仓 pin @ 固定 commit）后，标准/参考层得到实质补充；但 v0.1 工程重构主体仍未启动。详见 `C37-DEVELOPMENT_PLAN.md` 第 8 节与 `C38-STRATEGIC_ROADMAP.md` 5.1.1。

### 8.1 已完成（已提交）
| 项 | 状态 | 说明 |
|---|---|---|
| 双仓方案 + aicu-ss-ref-tarski 骨架 + 子仓 pin | ✅ | 落地清单第 14 项；参考仓 commit 3206837 |
| doc/B32-reference-tarski.md（作者/经历/作用） | ✅ | 主仓 c5806eb |
| ADR-001 §6 参考实现管理 + D9 | ✅ | 主仓 0c5bef1 |
| **specs/aicu_synapse_interface.h（新宪法原语：可编程突触）** | ✅ | 计划外补充；补齐标准悬空的"突触"层，印证自 Tarski 电流镜突触 |
| README 项目构成交叉引用 | ✅ | 主仓 0c5bef1 |

### 8.2 仍待办（v0.1 工程重构，基本未动）
| 项（落地清单 1–13 / DEVELOPMENT_PLAN v0.1） | 状态 |
|---|---|
| S-01 创建 specs/aicu_neuron_interface.h（宪法核心，v0.1 单阈值 LIF 原语） | ✅ 已创建 |
| S-02 创建 specs/aicu_hal.h 总入口（含神经元+突触双原语 + 平台宏） | ✅ 已创建 |
| S-03 从 specs/ 删除 aicu_bal.h（firmware 副本保留为应用头） | ✅ 已删除 |
| S-04 删除 specs/aicu_features.h | ✅ 已删除 |
| F-01~F-03 firmware/ss-balance-v1 重构（神经元+突触模型 + 真实 bal_weigh） | ✅ 已重构 |
| H-01 hardware/ss-balance-v1 KiCad 骨架（可打开空工程，待 EDA 布线） | ✅ 骨架 |
| D-01 README 重写（修复损坏蓝图表格 + 失效转义） | ✅ 已修 |
| D-02 删除旧 doc/Readme.md | ✅ 已删除 |
| D-03 补建 doc/B16-SchematicDiagram.md | ✅ 已建 |
| D-04 删除孤儿 core/、reference_impl/ | ✅ 已删除 |
| 首次 git tag v0.1.0 + Gitee Release | ⏳ tag 待打 / Release 待网页 |

### 8.3 进度判断
- 架构/治理层：≈ 95%（ADR v2 完整、双仓落地、参考实现治理明确、进度追踪闭环）。
  - 宪法文件落地：突触 ✅ / 神经元 ✅ / hal 入口 ✅ = 100%（S-01/S-02/S-03/S-04 已落地）。
  - v0.1 工程重构：≈ 60%（清仓✅、README✅、SchematicDiagram✅、firmware 对齐宪法✅、KiCad 骨架✅；真实 PCB 布线 / SNN cert-suite 归 v0.2+）。
  - **v0.1 里程碑整体完成度 ≈ 80%**（剩余：打 tag v0.1.0 + Gitee Release + 真实硬件设计归 v0.2）。
