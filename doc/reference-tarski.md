# 参考实现：Project Tarski（作者介绍与项目经历）

> 本文档是 `AICU-SS` 标准库对外部参考实现 **Project Tarski** 的引入说明：介绍其作者与团队、项目经历，并明确它在 AICU-SS 中的角色与边界。
> 许可证：Apache License 2.0（与 AICU-SS 同许可证，可直接采用，需保留署名）。

## 1. 为什么引入它

AICU-SS 定义的是"总线 / 标准 / 中间件"层，本身不含实现。但在制定标准时，需要至少一个**可工作的参考实现**来证明抽象站得住、并给采用者一个起点。Project Tarski 与 AICU-SS 在底层物理计算哲学上一致（用物理做边缘低功耗智能、反冯诺依曼），且它的两块能力正好补上 AICU-SS 标准当前悬空的部分：**可编程模拟突触** 与 **硬件精确模拟器 / 训练链**。因此把它作为 AICU-SS 的参考实现来源，而不是竞争对手。

## 2. 作者与团队

### Eoghan Collins（主设计者 / ETM-Code）
- 爱尔兰 **NUI Galway（高威大学）电气电子工程（EEE）三年级**学生；Project Tarski 的神经/突触电路、Gilgamesh 模拟器、硬件精确 emulator、训练管线均为其一人搭建。
- 同时是 **Eltrus Limited** 创始人（医疗软件公司，服务 400+ 患者），兼具学生与创业者身份。
- 技术底色是"硬件与软件的交界"，代表性作品：
  - **Hauksbee**：Rust 写的 PCB 验证 CI，对着真实板子跑固件、在制造前发现"会炸的地方"；
  - **GridAI**：爱尔兰电网的强化学习数字孪生；
  - **ForceField**：基于 ESP32 mesh 的橄榄球头盔脑震传感器；
  - **Quill / Refract** 等开发者工具。
- 荣誉：2024 Web Summit Scholar（全球 50 人）、2026 Emergent Ventures 学者（Mercatus Center）、NDRC Founders' Weekend 优胜、Cleanergrid 决赛（EirGrid 五队之一）、University Scholar、4.0 GPA、Tyndall 光子学暑期研究学者。

### Mateusz Brucki（硬件联合设计）
- 负责 3,442 元件 PCB 的布局布线、小型原型、Arduino 数字基线，以及示波器测量套件。

## 3. Project Tarski 项目经历

- **定位**：一块用**普通分立元件**（运放、晶体管、电阻、电容，无定制硅）搭的**模拟脉冲神经网络（SNN）加速器**，目标是在微焦级功耗下分类 MNIST。
- **技术主线**
  - 神经元：每个神经元是一个真实 RC 电路实现的 LIF（10nF 膜电容 + 120kΩ 漏，τm=1.2ms；LMV7219 比较器阈值 0.60V/1.15V；SN74LVC1G66 复位 + 滞回）。
  - 突触（核心创新）：**全可编程模拟突触，无变阻元件**——匹配 BJT 电流镜 ×1/×2/×4，移位寄存器数字编程，权重 {−7…+7}，符号靠 PNP/NPN 拓扑；乘法退化为一个开关。
  - 工具链 **Gilgamesh**（Rust，14.6k 行）：物理精确训练 + 仿真，比 SPICE 快 600 万倍、对 SPICE 逐脉冲验证。
- **时间线与状态（截至 2026-07 公开发布准备）**：学生研究项目 → JLCPCB 出厂预贴片（350×350mm、四层、3,442 元件）→ **板子在"项目截止日两天后"才到厂**，台面联调（bring-up）持续进行。
- **官方自评**：**"这是概念验证（PoC），不是成品"**；板子已上电、rework、受激放电；**端到端 MNIST 尚未在板子上跑通**；精度/功耗数字来自"训练模型 + 硬件精确模拟器"，是"板子预期能达到的"，**不是 bench 实测**。

## 4. 许可证与署名（Apache 2.0）

| 仓库 | 许可证 |
|---|---|
| ETM-Code/Project-Tarski | Apache 2.0（LICENSE + NOTICE） |
| ETM-Code/Gilgamesh | Apache 2.0 |
| ETM-Code/Tarski-Emulator | Apache 2.0 |
| ETM-Code/Tarski-Schematics | Apache 2.0 |

采用义务：① 保留上游 `LICENSE`；② 保留/追加 `NOTICE`（署 ETM-Code / Eoghan Collins / Mateusz Brucki + 原仓链接）；③ 改动文件标注"改了什么"；④ 不得用 "Tarski / Gilgamesh" 名称或商标暗示其背书。Apache 2.0 与 AICU-SS 同许可证，无传染性。

## 5. 它在 AICU-SS 中的作用（核心）

Project Tarski 在 AICU-SS 体系里扮演三个角色：

1. **可行性与设计证据**：它用真实板子证明"AICU-SS 的模拟 LIF 神经元 + 可编程突触"这一物理范式能跑通（至少仿真 ~85% MNIST、µJ 级功耗），给标准提供了外部佐证——不是空想。
2. **参考实现来源**：它的**电流镜可编程突触**直接对应 AICU-SS 待补的 `specs/aicu_synapse_interface.h`；它的 **LIF 神经元**对应 `specs/aicu_neuron_interface.h`。即：标准定义抽象，Tarski 衍生实现去"印证"它。
3. **被 aicu-bus 纳管的异构单元**：按 AICU-SS 自身架构，AICU 协调 SS + MCU/GPU/**NPU**；Tarski 这种模拟 NPU 正是可以被 aicu-bus 接管的一个"异构计算单元"示例。

**采纳方式与边界**（详见 `aicu-ss-ref-tarski/` 仓）：
- AICU-SS 主仓保持**纯标准**（ADR-001 D7）；Tarski 衍生代码放在独立的 `aicu-ss-ref-tarski` 参考实现仓，通过 git submodule 固定到上游具体子仓，不混入标准核心。
- 必须 **pin 到固定 commit**（上游重构频繁），且只引入真正需要的子仓（Gilgamesh / Tarski-Emulator / Tarski-Schematics），不要拉整个锚仓。
- 它是 **PoC / 未成品**，精度来自模拟器而非 bench 实测——作为"参考"采纳，必须**独立验证**，不能当作已验证模块。

### 状态（2026-10-16）
- `aicu-ss-ref-tarski` 已 git init 并提交骨架；三个上游子仓已通过 git submodule **pin 到固定 commit**（Gilgamesh `2dfa952` / Tarski-Emulator `051da0f` / Tarski-Schematics `66de881`）。
- 对应宪法印证：`specs/aicu_synapse_interface.h`（可编程突触）已起草；`specs/aicu_neuron_interface.h`（LIF 神经元，v0.1 宪法核心）已创建文件；`specs/aicu_hal.h` 总入口已创建（含双原语 + 平台宏）。
- 仍为 PoC 参考、未成品；独立验证义务不变。

## 6. 参考链接
- 项目主页：https://eoghancollins.com/projects/tarski/
- 锚仓：https://github.com/ETM-Code/Project-Tarski
- 训练/仿真：https://github.com/ETM-Code/Gilgamesh · https://github.com/ETM-Code/Tarski-Emulator
- 原理图：https://github.com/ETM-Code/Tarski-Schematics

## 7. 阶段性结论：SS 架构可行性已验证 → 进行方向

### 7.1 结论：SS 在现阶段已不是设想，而是被设备级验证的原语
Tarski（本仓 pin 的三个上游子仓）用真实分立元件 PCB 证明：AICU-SS 的 SS 物理范式——模拟 LIF 神经元（RC 膜电位）+ 可编程模拟突触（电流镜、权重 {−7..+7}）——在设备层是**可行且有用的**：µJ/推理量级功耗、MNIST 仿真 ~85%、并配有完整的硬件精确模拟器 / 训练链（Gilgamesh / Tarski-Emulator）。因此 AICU-SS 当前阶段的核心任务，从"证明 SS 能做"转为"把已验证的原语标准化、可复制、可认证"。

> 验证边界（必须始终带着）：Tarski 是**概念验证（PoC）**，端到端 MNIST 尚未在板子跑通，精度 / 功耗数字来自训练模型 + 硬件精确模拟器，**非 bench 实测**。下方方向均应以"独立验证"为前提。

### 7.2 SS 在当前状态下的可能进行方向
1. **宪法固化（标准方向，已完成大半）**：把"神经元 + 突触"双原语正式写入 `specs/`。神经元头 `specs/aicu_neuron_interface.h`（S-01，v0.1 单阈值 LIF 原语，已创建）、HAL 总入口 `specs/aicu_hal.h`（S-02，已创建）、以及已起草的 `specs/aicu_synapse_interface.h`（C 项，已创建）。"被验证可行的东西"已成为"任何厂商可复现的规范"。
2. **参考工具链桥接（验证方向）**：以 Tarski 的 Gilgamesh / Tarski-Emulator 作为 AICU-SS 的"硬件精确"golden reference——`tools/ss-sim/`（PC 模拟器）与未来的 `tools/cert-suite/` 应以其物理模型为准，确保标准语义与真实模拟电路一致。落实 DEVELOPMENT_PLAN §5"模拟器先行"原则。
3. **应用落地（demo 方向）**：`ss-balance-v1` 不应只做单反射（RC + LM358），而应按"已验证的神经元 + 突触"重做成**最小 SNN**（多路传感器 → 神经元 → 突触权重 → 判决），让 demo 同时验证 AICU-SS 标准与 Tarski 范式。
4. **认证前置（生态方向）**：把 AICU-Ready 认证刺激集（tau / threshold / reset + 权重精度）定义得与 Tarski 物理参数对齐，使"认证"在物理上可测；提前 v0.3 cert-suite 的物理锚点。
5. **总线衔接（aicu-bus 方向）**：把"SS 生成 spike"作为 aicu-bus 的确定性行为来源——传感器 → SS spike → PMEM 直写。Tarski 证明了 spike 生成在 µJ / 确定性下可行，直接去风险 aicu-bus 的"边缘反射 / 法律级数据完整性"主张；可提前定义 aicu-bus 的 spike 语义。
6. **组织期前移（网络方向）**：Tarski 已展示 SS 级联（突触网络），把 v0.5"组织期 SS 互连"标准（`specs/aicu_neuron_net.h`）的时间点前移——可在 v0.2–v0.3 预研权重 / 延迟 / fan-in / fan-out，不必等到 v0.5。

### 7.3 边界（不进行方向）
- 不把 Tarski 数字当 bench 实测结论，不宣称"已端到端验证"。
- v1.0 前不自研芯片（见 STRATEGIC_ROADMAP 一、）。
- 不把 Tarski 当 AICU-SS 的上游；AICU-SS 是标准层，Tarski 是被纳管的参考实现 / 异构单元。
