# AICU-SS: 硅基种子与模拟集成理解单元

`| EN: AICU-SS: Silicon Seed & Analog Integration-Comprehension Unit`

## 愿景

`| EN: Vision`

AICU-SS 是一个**从硬件出发定义未来智能形态**的开源架构。我们旨在构建一套标准化的、可扩展的、具备物理确定性的边缘智能基座，为即将到来的量子计算时代提前准备“感官”与“执行器”。

`| EN: AICU-SS is an open-source architecture that defines the form of future intelligence from the hardware up. We aim to build a standardized, scalable, and physically deterministic edge intelligence foundation, preparing "senses" and "actuators" in advance for the coming era of quantum computing.`

我们的终极愿景是：让**硅基种子**成为连接物理世界与量子智能的硬件基元，通过大规模自组网，最终演化成能与量子 AI 深度融合、协同进化的**物理智能体**。

`| EN: Our ultimate vision is to make the Silicon Seed the fundamental hardware primitive that connects the physical world with quantum intelligence. Through large-scale self-organization, it will eventually evolve into a Physical Intelligence Agent capable of deep integration and co-evolution with quantum AI.`

***

## 核心概念

`| EN: Core Concepts`

### SS (Silicon Synapse) - 硅基种子

`| EN: SS (Silicon Synapse) - The Silicon Seed`

SS 是 AICU-SS 架构的**基本功能单元**，是一个具备特定数学功能（如积分、阈值比较）的、可标准化的物理硬件单元。它模拟了生物神经元的“反射”逻辑，能在物理层实现**确定性的、低延迟的感知与决策**。

`| EN: SS is the basic functional unit of the AICU-SS architecture. It is a standardized physical hardware unit with specific mathematical functions (e.g., integration, threshold comparison). It simulates the "reflex" logic of biological neurons, enabling deterministic, low-latency perception and decision-making at the physical layer.`

- **初始形态**：可基于简单的 **RC 膜电位电路**​ 实现，能够对模拟输入信号（如传感器数据）进行积分，并在超过预设阈值时触发动作。

  `| EN: Initial Form: Can be implemented based on a simple RC membrane potential circuit, capable of integrating analog input signals (e.g., sensor data) and triggering actions when a preset threshold is exceeded.`
- **数学本质**：其实质是一个**模拟微积分器**，能将连续的物理信号转化为离散的决策事件。

  `| EN: Mathematical Essence: In essence, it is an analog integrator that transforms continuous physical signals into discrete decision events.`
- **未来形态**：可作为“种子”，通过标准化接口并联、级联，形成专用神经形态处理网络，最终可发展为大规模、可编程的**物理神经网络处理器**。

  `| EN: Future Form: Acts as a "seed" that can be connected in parallel or cascaded via standardized interfaces to form dedicated neuromorphic processing networks, eventually evolving into large-scale, programmable Physical Neural Network Processors.`

### AICU (Analog Integration & Comprehension Unit) - 模拟集成与理解单元

`| EN: AICU (Analog Integration & Comprehension Unit)`

AICU 是承载和协调 **SS 单元**​ 与各类处理器（MCU, APU, GPU, NPU）的**硬件平台与中间件**。它定义了异构计算单元之间，以及计算单元与物理世界（通过 SS）之间的**交互协议与数据通路**。

`| EN: AICU is the hardware platform and middleware that hosts and coordinates SS units with various processors (MCU, APU, GPU, NPU). It defines the interaction protocols and data pathways between heterogeneous computing units, and between computing units and the physical world (via SS).`

- **核心职责**：协议转换、资源调度、数据固化。

  `| EN: Core Responsibilities: Protocol conversion, resource scheduling, data persistence.`
- **关键创新**：提出了 **aicu-bus**​ 概念，一种支持传感器数据**直写**持久化内存（如 64GB PMEM）的总线协议，旨在实现纳秒级响应的"边缘反射"与法律证据级的数据完整性。

  `| EN: Key Innovation: Proposes the aicu-bus concept, a bus protocol supporting direct write of sensor data to persistent memory (e.g., 64GB PMEM), aiming to achieve nanosecond-level "edge reflex" and legally admissible data integrity.`

- **架构铁律 · 先封印，后上总线**（Blackbox-First Admission）：**任何接入 aicu-bus 的模块，必须自带直写黑盒子；无黑盒子者不得上总线。** 这条消除了"数据源 → 记录器"之间的不可信区间——若只有中心记录器，攻击者篡改传感器侧数据后，中心会**忠实地记录伪造数据**，等于给谎言盖章；分布式直写让每个节点在**数据产生的瞬间就地封印**，此后任何篡改都与本地记录**冲突**，冲突本身即是检测信号。

  `| EN: Architecture Invariant — Blackbox-First Admission: Any module attached to aicu-bus must carry its own direct-write blackbox; without a blackbox, no bus access. This removes the untrusted interval between data source and recorder: with only a central recorder, an attacker who tampers with sensor-side data causes the center to faithfully record fabricated data — effectively stamping a lie. Distributed direct-write lets every node seal data at the instant of production; any later tampering conflicts with the local record, and the conflict itself is the detection signal.`

### Egress Node - 出口节点

`| EN: Egress Node`

Egress Node 是连接 aicu-bus 与外部世界（PC、网络、云）的**独立硬件端点**。它位于传感器**下游**，使**PC 不在总线上**——中间隔着一个**不可更改 · 可溯源 · 无策略**的节点。

`| EN: The Egress Node is the independent hardware endpoint connecting aicu-bus to the outside world (PC, network, cloud). It sits downstream of the sensors, keeping the PC off the bus — separated by a node that is immutable, traceable, and policy-free.`

- **不可更改（immutable）**：固件出厂即锁定（如 ESP32 的 Secure Boot V2 + `JTAG_DISABLE` + `UART_DOWNLOAD_DIS` + **应用层不实现 OTA**）。代价：发现缺陷只能物理更换，因此固件必须极简。
- **可溯源（traceable）**：对每条出总线的记录打时间戳/序号并签名。
- **无策略（policy-free）**：**不含任何可变策略**——一旦需要配置就会产生更新需求，而更新会破坏"不可更改"。行为出厂固定：读帧 → 打时间戳/序号 → 签名 → 转发，**仅此而已**。

  `| EN: Immutable — firmware locked at manufacture (e.g. ESP32 Secure Boot V2 + JTAG_DISABLE + UART_DOWNLOAD_DIS + no OTA in the application layer). Cost: defects can only be fixed by physical replacement, so firmware must be minimal. Traceable — stamps every outbound record with timestamp/sequence and signs it. Policy-free — carries no mutable policy: any need for configuration creates an update requirement, and updating breaks immutability. Behaviour fixed at manufacture: read frame, stamp timestamp/sequence, sign, forward. Nothing more.`

- **拆分原则**：**不可更改的出口节点**与**必须可更新的联网模块**（要跑 WiFi 栈、需要安全补丁）**不能是同一个芯片**——必须拆开，把"可变的、复杂的、需要打补丁的"全部放到签名边界之外。攻破联网模块只能阻断上云，**不能篡改记录、不能伪造**。

  `| EN: Split principle — the immutable Egress Node and the necessarily updatable networked module (which must run a WiFi stack and needs security patches) cannot be the same chip. They must be separated, pushing everything mutable, complex and patch-needing outside the signing boundary. Compromising the networked module can only block cloud upload; it cannot alter records or forge data.`

***

## 架构定位：无操作系统的中间层

`| EN: Architectural Position: The Middle Layer Without an OS`

AICU-SS 被设计为一个**位于硬件与操作系统之间、独立存在的中间件层**。它不依赖也不替代任何现有的操作系统。

`| EN: AICU-SS is designed as a standalone middleware layer that sits between the hardware and the operating system. It does not depend on, nor does it replace, any existing OS.`

- **硬件之上**：AICU-SS 直接与物理硬件（SS 单元、传感器、持久内存）交互，管理最底层的确定性反射和数据处理。

  `| EN: On Top of Hardware: AICU-SS interacts directly with physical hardware (SS units, sensors, persistent memory), managing the lowest-level deterministic reflexes and data handling.`
- **OS 之下**：现有的操作系统（Linux, Windows, macOS, Android, iOS 等）及其应用程序，可以像使用标准硬件资源一样，通过 AICU-SS 提供的标准 API **只读访问**被固化的数据流，并**经带签名的配置通道提交阈值契约**。**SS 网络的判决与记录不受 OS 控制**——OS 不是总线的参与者。AICU-SS 对上层 OS **兼容，但边界明确**。

  > 修订说明（2026-10-18）：此处原表述为"调用 SS 网络的功能""对上层 OS 透明且兼容"。经架构评审，该表述与本项目的证据目标冲突——OS 一旦能"调用功能"（写/配置/控制），出口节点的"不可更改·无策略"就无法成立，进而失去防篡改性质。故改为"只读访问 + 边界明确"。详见 `doc/AICU-SS-AI具身设计路线-收敛版-2026-10-18.md` §15.4。

  `| EN: Beneath the OS: Existing operating systems (Linux, Windows, macOS, Android, iOS, etc.) and their applications can, through the standard APIs provided by AICU-SS, read-only access the persisted data streams and submit threshold contracts via a signed configuration channel, just as they would use standard hardware resources. The verdicts and records of the SS network are not under OS control — the OS is not a participant on the bus. AICU-SS is compatible with the upper-layer OS, but with an explicit boundary.`

  `| EN: Revision note (2026-10-18): this previously read "utilize the functionality of the SS network" and "transparent and compatible to the upper-layer OS". Architectural review found this incompatible with the project's evidentiary goal: once the OS can invoke functionality (write/configure/control), the Egress Node's "immutable, policy-free" property cannot hold, and tamper-resistance is lost. Changed to "read-only access + explicit boundary". See doc/AICU-SS-AI具身设计路线-收敛版-2026-10-18.md §15.4.`

这意味着，您可以在您熟悉的 **Windows PC、Linux 服务器、macOS 电脑、Android 或 iOS 手机**上，运行标准的应用程序，同时无缝地**读取**部署在边缘的、由 AICU-SS 管理的**物理智能**所固化的记录，例如接入一个经过认证的"心率看门狗"所封存的事件链。AICU-SS 负责处理所有与专有硬件的复杂交互，为上层提供一个干净、统一且**只读**的抽象接口。

`| EN: This means you can run standard applications on your familiar Windows PC, Linux server, macOS computer, Android, or iOS phone, while seamlessly reading the records persisted by the Physical Intelligence managed by AICU-SS at the edge — for example, accessing the event chain sealed by a certified "heart rate watchdog". AICU-SS handles all complex interactions with proprietary hardware, providing a clean, unified, read-only abstract interface for the upper layers.`

***

## 架构蓝图：从种子到森林

`| EN: Architecture Blueprint: From Seed to Forest`

AICU-SS 的演进是一个“生长”的过程：

`| EN: The evolution of AICU-SS is a process of "growth":`

| 阶段 / Phase | 形态 / Form | 描述 / Description | 与量子 AI 的关系 / Relationship with Quantum AI |
|---|---|---|---|
| 1. 种子期 / Seed Phase | 独立的 RC 膜电位电路 / Independent RC Membrane Potential Circuit | 完成特定边缘反射（如：心率 > 140 则报警）/ Performs specific edge reflexes (e.g., alert if heart rate > 140) | 无直接交互，但为其定义了标准硬件接口 / No direct interaction, but defines the standard hardware interface for it |
| 2. 组织期 / Tissue Phase | SS 通过标准接口并联/级联 / SS Units Connected in Parallel/Cascade via Standard Interfaces | 形成局部专用处理网络，处理更复杂的模式（如：睡眠分期）/ Forms localized, dedicated processing networks for more complex patterns (e.g., sleep staging) | 量子 AI 可将其视为一个具有特定"反射"功能的"外设器官" / Quantum AI can view it as a "peripheral organ" with specific "reflex" functions |
| 3. 器官期 / Organ Phase | 大规模 SS 集群 + 异构计算单元 / Large-scale SS Clusters + Heterogeneous Computing Units | 构成完整的"感官-效应"系统，可执行复杂任务 / Constitutes a complete "sensory-effector" system capable of executing complex tasks | 成为量子 AI 在物理世界的"身体"，负责高速、确定性执行 / Becomes the "body" of Quantum AI in the physical world, responsible for high-speed, deterministic execution |
| 4. 共生体 / Symbiosis Phase | 百亿级 SS 构成的广域智能网络 / Global Intelligent Network of Tens of Billions of SS Units | 形成覆盖物理空间的"物理 AI"网络 / Forms a "Physical AI" network spanning physical space | 与量子 AI 深度融合，形成"量子-经典-物理"混合智能体 / Deeply integrates with Quantum AI, forming a "Quantum-Classical-Physical" hybrid agent |

**1. 种子期**​

独立的 RC 膜电位电路

完成特定边缘反射（如：心率>140则报警）。（该示例的阈值参数 140 取自 Watchdog4heart-BT 的实际配置——它是本项目的第一应用锚，详见「项目构成」。）

无直接交互，但为其定义了标准硬件接口。

```

EN: 1. Seed Phase

Independent RC Membrane Potential Circuit

Performs specific edge reflexes (e.g., alert if heart rate > 140). (The threshold 140 in this example is taken from Watchdog4heart-BT's actual configuration — the project's first application anchor; see Project Structure.)

No direct interaction, but defines the standard hardware interface for it.

```

**2. 组织期**​

SS 通过标准接口并联/级联

形成局部专用处理网络，处理更复杂的模式（如：睡眠分期）。

量子 AI 可将其视为一个具有特定“反射”功能的“外设器官”。

```

EN: 2. Tissue Phase

SS Units Connected in Parallel/Cascade via Standard Interfaces

Forms localized, dedicated processing networks for more complex patterns (e.g., sleep staging).

Quantum AI can view it as a "peripheral organ" with specific "reflex" functions.

```

**3. 器官期**​

大规模 SS 集群 + 异构计算单元

构成完整的“感官-效应”系统，可执行复杂任务。

成为量子 AI 在物理世界的“身体”，负责高速、确定性执行。

```

EN: 3. Organ Phase

Large-scale SS Clusters + Heterogeneous Computing Units

Constitutes a complete "sensory-effector" system capable of executing complex tasks.

Becomes the "body" of Quantum AI in the physical world, responsible for high-speed, deterministic execution.

```

**4. 共生体**​

百亿级 SS 构成的广域智能网络

形成覆盖物理空间的“物理 AI”网络。

与**量子 AI**​ 深度融合，形成“量子-经典-物理”混合智能体。量子处理高维概率，SS 网络将概率坍缩为物理行动。

```

EN: 4. Symbiosis Phase

Global Intelligent Network of Tens of Billions of SS Units

Forms a "Physical AI" network spanning physical space.

Deeply integrates with Quantum AI, forming a "Quantum-Classical-Physical" hybrid intelligent agent. Quantum handles high-dimensional probability, the SS network collapses probability into physical action.

```

***

## 现阶段验证状态

`| EN: Current-Stage Validation Status`

AICU-SS 的 SS（硅基种子）物理范式——模拟 LIF 神经元（RC 膜电位）+ 可编程模拟突触——已在设备层被参考实现 Project Tarski（分立元件模拟 SNN）验证为**可行且有用的原语**（µJ/推理量级功耗、MNIST 仿真 ~85%、含硬件精确模拟器 / 训练链）。SS 因此从"设想"转为"被验证的原语"；AICU-SS 当前阶段的核心任务，是把这个已验证原语**标准化、可复制、可认证**。

`| EN: AICU-SS's SS physical paradigm—analog LIF neuron (RC membrane) + programmable analog synapse—has been validated at the device layer by the reference implementation Project Tarski (discrete-component analog SNN) as a feasible and useful primitive (µJ/inference, ~85% MNIST in simulation, with hardware-exact emulator/training chain). The current task is to standardize, replicate, and certify this validated primitive.`

> 验证边界：Tarski 为概念验证（PoC），端到端 MNIST 尚未在板测，精度来自模拟器而非 bench 实测。

`| EN: Validation boundary: Tarski is a PoC; end-to-end MNIST is not yet board-tested; figures are from simulation, not bench measurement.`

逐项现状与推进方向以 [TASKS.md](TASKS.md) §2 为准；论证细节见 [doc/reference-tarski.md](doc/reference-tarski.md) 第 7 节。

`| EN: For per-item status and directions see TASKS.md §2; the full argument is in doc/reference-tarski.md §7.`

## 项目构成

`| EN: Project Structure`

本组织包含以下核心仓库：

`| EN: This organization contains the following core repositories:`

### 仓库关系一览（简洁版）

`| EN: Repository Relationship Overview (concise)`

**依赖流向**：应用锚提供场景与不对称代价 → 凝练为宪法判据（`specs/`）→ cert-suite 认证各域实现 → 各域参考实现落账见证链。组织级开发计划与协作者协作约定见 [doc/AICU-SS-组织开发计划与仓库关系-2026-10-19.md](doc/AICU-SS-组织开发计划与仓库关系-2026-10-19.md)。

`| EN: Dependency flow: application anchors supply scenarios and asymmetric costs → distilled into constitutional criteria (specs/) → cert-suite certifies each domain's implementation → each domain's reference implementation records to the witness chain. For the organization-level development plan and collaborator conventions, see doc/AICU-SS-组织开发计划与仓库关系-2026-10-19.md.`

| 仓库 | 角色 | 与主仓/他仓的关系 | 代码交互现状 |
|---|---|---|---|
| [aicu-ss](https://gitee.com/aicu-ss/aicu-ss)（本仓） | 宪法 + 认证 + 参考模拟器 | 组织中枢 | — |
| [Watchdog4heart-BT](https://gitee.com/aicu-ss/Watchdog4heart-BT) | **第一应用锚** | 宪法示例数值出处（`heartRateThreshold=140`）；N5/S3 年检口 ↔ 方向 B T9/T10/T11（S19 占位） | S1-1 链式哈希 + SHA-256（KAT v1 12/12）、S1 集成收口 841 断言；S1-2/S1-3/S2/S3 待推进 |
| [cane-sdk](https://gitee.com/aicu-ss/cane-sdk) | **第二应用锚**（支付域设备端） | 见证链记录层对齐 specs v0.9（T6） | C1–C6 PC 雏形全绿（C6 真 Ed25519）；T6 字段语义对齐 v0.9；M1 真机未开始 |
| [bizflow-server](https://gitee.com/aicu-ss/bizflow-server) | 支付域云端参考实现 | ledger 落账 `impl_id=3`（T6 定稿） | ✅ 已接入 v0.9；T4/T6/T7/T12/T13/T14 完成（真 PG/Redis/MQTT 20/20） |
| [cane-vehicle](https://gitee.com/aicu-ss/cane-vehicle) | 盲杖/三轮临时导盲犬 载具文档仓（2026-11-14 新增） | 与 cane-sdk（支付域）/bizflow-server（云端）零代码依赖；仅存硬件与商业方案文档（派生副本，上游=飞书表+豆包 chat） | 无代码；S9–S11 场景库/864 CSV/93 行动线/三版地图；1 改 + 5 未跟踪待其所有者提交 |
| [cane-vehicle-fw](https://gitee.com/aicu-ss/cane-vehicle-fw) | 载具域固件/仿真（2026-11-14 新增） | `impl_id=4` 已入 specs v0.9；与 cane-vehicle 文档配套、零跨仓依赖 | M0 仿真闭环 + Sprint 0/1 + 两级决策（130+ 单测）；直线引路 MVP 三模块；硬件=0 |
| [aicu-ss-ref-tarski](https://gitee.com/aicu-ss/aicu-ss-ref-tarski) | 第三方参考实现（Apache 2.0 派生） | 印证 LIF 神经元/突触抽象；S11 验证对象 | submodule pin 上游；`synapse_ref/`/`emulator_ref/` 仍为骨架，3 项验证 TODO 未勾 |
| [thetomatolight](https://gitee.com/aicu-ss/thetomatolight) | 番茄灯产品仓 | T5c/T5a 判据语义出处；C 批本地卫生（闸开，卡本地） | 当前无代码交互 |
| [TheTomatoLight4Wechat](https://gitee.com/aicu-ss/TheTomatoLight4Wechat) | 番茄灯微信小程序 | thetomatolight 配套（独立仓/独立发布） | 小程序 191/191（13 套）；M0–M3 + M8 proc；仍零 AICU 代码交互 |

`| EN: aicu-ss (this repo) = constitution + certification + reference simulator (organization hub). Watchdog4heart-BT = first application anchor, numeric source of the constitution's example; its N5/S3 annual-inspection ports map 1:1 to direction B's T9/T10/T11 (S19 placeholder). cane-sdk = second application anchor, device-side payment domain, witness record layer aligned to specs v0.9. bizflow-server = payment-domain cloud reference, ledger uses impl_id=3, already on specs v0.9. aicu-ss-ref-tarski = third-party derived reference (Apache 2.0), validates the LIF/synapse abstraction; S11's verification target. thetomatolight = tomato-light product repo, semantic source of T5c/T5a criteria, Batch C pending local hygiene. TheTomatoLight4Wechat = WeChat mini-program companion. cane-vehicle = blind-cane / three-wheeled guide-dog carrier documentation repo (hardware + business plans, derived copy); zero code dependency with cane-sdk/bizflow-server. cane-vehicle-fw = vehicle-domain firmware/simulation repo, holds a local specs v0.9 copy with AIC_IMPL_VEHICLE=4.`

### 子仓进度与宪法对齐台账（2026-11-19 核查）

`| EN: Sub-repository progress & constitution-alignment ledger (verified 2026-11-19).`

> 口径：全部仓已 `git fetch`，本地与 `origin` 一致（`cane-vehicle` 工作区除外）。「对齐声明」指各仓 README 顶部是否按 `CONSTRAINTS.md §6.2` 声明「对齐宪法版本 vX.Y + 对齐层级」；宪法基准 = `v0.9`（`specs/aicu_witness_record.h`），补丁位 tag `v0.9.1` 指向 `a4c6d18`，**该提交含 `impl_id=4` 枚举补遗（载具域归因键），并非"无内容变更"**（2026-11-19 更正；tag 说明失实，tag 本身不 rewrite；详见 [修宪案 §5](doc/AICU-SS-vehicle-impl-id升specs修宪案-2026-11-15.md)）。

| 仓 | 对齐声明 | 当前进度（据实） | 与宪法 v0.9 的主要差距 |
|---|---|---|---|
| Watchdog4heart-BT | ✅ v0.9 + 第一应用锚 / 医疗看护域（TD-1~TD-7） | S1-1 链式哈希 + SHA-256（KAT 12/12）、S1 集成收口 841 断言 | S1-2 固定头映射 / S1-3 锚点 / S2·S3 未落；手环未到货，bench 未做 |
| cane-sdk | ❌ 缺（T6 语义已对齐 v0.9） | C1–C6 PC 雏形全绿（C6 真 Ed25519） | README 未声明版本/层级、未附技术债清单；M1 真机未开始；T7 待真机 |
| bizflow-server | ❌ 缺（状态表引用 v0.9） | T4/T6/T7/T12/T13/T14 完成；真 PG/Redis/MQTT 20/20 | 无显式声明；真机 ESP32 未参与；传输层仍 HMAC；年检层未对齐 |
| cane-vehicle | ❌ 缺（文档仓） | S9–S11 场景库、864 CSV、93 行动线、三版地图 | 无代码；见证链在 fw 仓接入，文档侧未声明层级 |
| cane-vehicle-fw | 🟡 部分（「宪法基准 v0.9」，缺层级字样） | M0 + Sprint 0/1 + 两级决策 130+ 断言；11-17 直线引路 MVP | 硬件=0；直线引路 MVP 跳过 `scene_classifier` 全仲裁；锚点/年检未接 |
| aicu-ss-ref-tarski | ❌ 缺（仅关系说明） | 上游 submodule 已 pin | `synapse_ref`/`emulator_ref` 仍骨架，3 项验证 TODO 未勾 |
| TheTomatoLight4Wechat | ❌ 缺（应用层） | 191/191（13 套）；M0–M3 + M8 proc | 无见证链接入；M5 硬件 bench 待做；与标准零代码交互 |
| conversations | ——（文档仓） | 对话归档 | 不适用 |

**核查结论**

1. **M2 未收尾**：自有仓中仅 `Watchdog4heart-BT` 完成合规对齐声明；`cane-sdk` / `bizflow-server` / `cane-vehicle` / `cane-vehicle-fw`（部分）/ `TheTomatoLight4Wechat` / `aicu-ss-ref-tarski` 仍缺声明或声明不合规。
2. **记录封套接入不均**：`Watchdog4heart-BT` / `cane-sdk` / `bizflow-server` / `cane-vehicle-fw` 已有实际落地或字段对齐；番茄灯与 Tarski 不涉及；载具文档仓无代码。
3. **真机验证是共同瓶颈**：cane ESP32 未上电、watchdog 手环未到货、载具硬件=0、bizflow 真机未参与——四仓「PC 全绿」尚未转化为 bench 证据。

`| EN: Ledger: only Watchdog4heart-BT carries a compliant declaration (v0.9 + TD-1~TD-7); cane-sdk / bizflow-server / cane-vehicle / cane-vehicle-fw (partial) / TheTomatoLight4Wechat / aicu-ss-ref-tarski still lack or incompletely state it. The v0.9 envelope is landed in watchdog / cane-sdk / bizflow / vehicle-fw, not applicable to tomato/tarski, and absent from the docs-only vehicle repo. Real-device verification is the common bottleneck: cane ESP32 is not powered, the watchdog band has not arrived, vehicle hardware = 0, and bizflow has no real device.`

各仓定位与代码交互现状见上表。逐仓展开（第一应用锚的三条证据、第二应用锚的同构不对称代价、载具文档仓的派生关系等）见 [doc/AICU-SS-组织开发计划与仓库关系-2026-10-19.md](doc/AICU-SS-组织开发计划与仓库关系-2026-10-19.md)，各仓自身 README 为最细口径。

`| EN: The table above covers each repo's role and code interaction. Per-repo detail (the three pieces of first-anchor evidence, the second anchor's isomorphic asymmetric cost, the carrier docs repo's derived relationship) is in doc/AICU-SS-组织开发计划与仓库关系-2026-10-19.md; each repo's own README is the finest-grained source.`

***

## 架构定位补充：域中立 · 两层抽象 · 见证内核

`| EN: Architecture Positioning Addendum: Domain Neutrality · Two-Layer Abstraction · Witness Kernel`

**本仓标准不绑定任何应用域。** `specs/` 定义的是跨域共享的技术层原语；任何应用域（医疗看护、支付、农业、军用……）的业务逻辑属于该域的参考实现，不属于宪法。

`| EN: The standards in this repository are not bound to any application domain. specs/ defines cross-domain shared technical-layer primitives; the business logic of any application domain (medical care, payment, agriculture, military, ...) belongs to that domain's reference implementation, not to the constitution.`

**两层抽象**（跨域共享的只有技术层）：

`| EN: Two-Layer Abstraction (only the technical layer is shared across domains):`

| 层 | 内容 | 跨域共享？ |
|---|---|---|
| 逻辑层 | 工作域声明 / 分级判决 / 确定性解除 / 回放基准 | ❌ 各域自有 |
| 见证内核（v0.9 宪法规范域）| 记录封套技术层：固定头 + 链式哈希 + 锚点 + 算力归因（域中立，不定义 payload）| ✅ 共享（specs/aicu_witness_record.h）|
| 技术层 | bus / 直接写入封印节点 / 链式哈希 / 反射弧 | ✅ 共享 |

`| EN: Logic layer: domain declaration / graded verdict / deterministic release / record format / replay baseline — domain-specific. Technical layer: bus / direct write to sealing node / chained hash / reflex arc — shared.`

> **记录格式细分（2026-10-19，方向 A 升 specs）**：表中逻辑层"记录格式 ❌ 各域自有"现细分为——**应用层 payload 语义**仍各域自有；**技术层封套**（固定头 + 链式哈希 + 锚点 + 算力归因骨架）已由方向 A 草案升 `specs/` 为正式见证内核记录层（`specs/aicu_witness_record.h`，v0.9），域中立，不违反域中立。

**见证内核三层**（各域参考实现的公共内核）：

`| EN: Witness Kernel, three layers (the common kernel of every domain's reference implementation):`

1. **记录层**：数据产生瞬间就地封印，append-only（追加=污染可检测，修改=篡改不可检测）；
2. **判决层**：判决下沉到物理层/节点内完成，总线只搬运已成形结果；
3. **年检层**：回放基准 + 精度链 + 封印完整性；取证口 = 年检口（append-only + 挑战响应分权）。

`| EN: Record layer: seal at the moment of data creation, append-only (appending = detectable pollution, modification = undetectable tampering). Verdict layer: verdicts sink to the physical layer / complete within the node; the bus only carries formed results. Annual-inspection layer: replay baseline + precision chain + seal integrity; the forensics port IS the inspection port (append-only + challenge-response separation).`

> **方向 A 升 specs（2026-10-19，v0.9）**：见证内核记录层已由 doc 草案升 `specs/` 为正式规范域——[《记录格式规范草案（方向 A）》](doc/AICU-SS-记录格式规范草案-方向A-2026-10-19.md) 字段级定义已形式化为 `specs/aicu_witness_record.h`（固定头 + 判决核状态字段布局 + 算力归因 + 链式哈希布局 + 锚点），域中立（仅共享封套骨架、不定义 payload），不改现有头文件、零回归（cert 7/7 / 单测 310/310 不变）。解锁 bizflow T6 / cane M3 / watchdog S1 / 方向 B 的封套对齐依据。修宪案：[doc/AICU-SS-记录格式规范方向A升specs修宪案-2026-10-19.md](doc/AICU-SS-记录格式规范方向A升specs修宪案-2026-10-19.md)。

***

## 为什么是开源标准？

`| EN: Why an Open Standard?`

我们相信，未来智能的基础设施必须是**开放的、可互操作的**。

`| EN: We believe the infrastructure for future intelligence must be open and interoperable.`

- **Apache 2.0 协议**：我们采用最宽松的开源协议之一，鼓励任何硬件厂商、研究机构基于此标准进行创新和实现。

  `| EN: Apache 2.0 License: We adopt one of the most permissive open-source licenses, encouraging any hardware vendor or research institution to innovate and implement based on this standard.`
- **标准而非专利**：我们的核心壁垒是**生态与认证**，而非封闭的专利墙。任何实现均可自由使用，但只有通过“AICU-Ready”认证的设备，才能接入未来官方的量子 AI 服务与国家级应急联动网络。

  `| EN: Standards Over Patents: Our core barrier is the ecosystem and certification, not a wall of closed patents. Any implementation is free to use, but only devices that pass the "AICU-Ready" certification can connect to future official quantum AI services and national-level emergency response networks.`

- **认证的现实落点**（2026-10 核实，供对齐参考）：本项目的"可被采信"目标，在现行体系中已有可对接的母体，不必等待新设机构——**国内**：《计量法》强制检定（贸易结算/安全防护/医疗卫生/环境监测四方面 + 列入强检目录 → 定点定期检定，不合格不得使用，且**不收费**）；GB 44497—2024《智能网联汽车 自动驾驶数据记录系统》（已实施，**逐条即为 Witness 的需求规格**）；GB 44496—2024（软件升级，含**版本号读取**）。**国际**：欧盟 AI Act 的 **Notified Body 公告机构**（法律要求独立于提供者及竞争者、须保密、须投责任保险）；OIML / ILAC-MRA（计量国际互认）；UNECE R155/R156 + ISO/SAE 21434。

  `| EN: Real-world anchors for certification (verified 2026-10, for alignment): the goal of being admissible already has alignable anchors in existing systems — no need to wait for a new body. Domestic: compulsory verification under the Metrology Law (trade settlement / safety protection / medical & health / environmental monitoring + listed in the compulsory verification catalogue → verification at designated sites and intervals; non-compliant devices must not be used; and it is free of charge); GB 44497-2024 (in force; clause-by-clause it is the requirement spec for the Witness); GB 44496-2024 (software upgrade, including version-number readout). International: Notified Bodies under the EU AI Act (legally required to be independent of the provider and competitors, bound by confidentiality, and to carry liability insurance); OIML / ILAC-MRA; UNECE R155/R156 + ISO/SAE 21434.`
- **社区驱动**：我们邀请全球开发者共同定义和丰富这一标准，使其成为真正面向下一代计算的事实标准。

  `| EN: Community-Driven: We invite developers worldwide to jointly define and enrich this standard, making it the de facto standard for next-generation computing.`

***

## 快速开始

`| EN: Getting Started`

**对于硬件开发者/研究者**：

`| EN: For Hardware Developers/Researchers:`

1. 阅读本仓库 `specs/`目录下的接口标准文档。

   `| EN: 1. Read the interface standard documents in the specs/ directory of this repository.`
2. 参考 `Watchdog4heart-BT`仓库的示例，实现您自己的硬件抽象层。

   `| EN: 2. Refer to the examples in the Watchdog4heart-BT repository to implement your own Hardware Abstraction Layer (HAL).`
3. 为您的硬件设备申请“AICU-Ready”认证。

   `| EN: 3. Apply for "AICU-Ready" certification for your hardware device.`

**对于应用开发者**：

`| EN: For Application Developers:`

1. 基于我们提供的标准 HAL 接口开发上层应用，无需关心底层硬件是 RC 电路还是先进芯片。

   `| EN: 1. Develop upper-layer applications based on the standard HAL interfaces we provide, without worrying about whether the underlying hardware is an RC circuit or an advanced chip.`
2. 利用 aicu-bus 的“直写”特性，构建高可靠性、低延迟的边缘智能应用。

   `| EN: 2. Leverage the "direct-write" feature of aicu-bus to build high-reliability, low-latency edge intelligence applications.`

***

## 路线图

`| EN: Roadmap`

- **v0.1**：宪法双原语（神经元+突触）定稿 + EXAMPLE ss-balance-v1 最小 SNN Demo（含真实判决固件、Arduino 主程序、KiCad 硬件设计）+ aicu-ss-ref-tarski 子仓 pin 上游 commit

  `| EN: v0.1: Constitution dual primitives (neuron + synapse) finalized; EXAMPLE ss-balance-v1 minimal SNN demo with real verdict firmware, Arduino sketch, KiCad hardware; aicu-ss-ref-tarski pinned to upstream commits.`
- **v0.5（2026-10-18 落地）**：宪法升版 v0.5——停止机制三选一（A 电压域迟回 / B 时间域不应期 / C 网络委托复位，全 ≤0 = legacy 单启动种子）+ reset_level 地板纪律（持续地板 = v_rest）+ 比例式阈值（rail_voltage 供电轨免疫）+ 运行期版本守卫 + 配置合法性分级 + 连接原语 `aicu_neuron_net.h`；cert-suite 5/5 判据体系（T1–T4 + T5d 现行判定，T5a/T5b-1/T5c/T5e/T5f/T8 机制选用项，T6 候选）；双 HAL 实现数学等价、单测 189/189（当时口径）、legacy 基线（11.0ms / 25 spike / 9.0ms）精确复现。

  `| EN: v0.5 (landed 2026-10-18): Constitution upgraded to v0.5 — stop mechanisms A/B/C (Schmitt hysteresis / refractory period / delegated network reset; all-zero = legacy single-start seed) + reset_level floor discipline (sustained floor = v_rest) + ratiometric thresholds (rail_voltage supply-rail immunity) + runtime version guard + config legality tiers + connection primitives aicu_neuron_net.h; cert-suite 5/5 criteria (T1–T4 + T5d current verdict; T5a/T5b-1/T5c/T5e/T5f/T8 mechanism options; T6 candidate); dual HAL implementations mathematically equivalent, 189/189 unit tests (then-current count), legacy baseline (11.0ms / 25 spike / 9.0ms) exactly reproduced.`
- **v0.6（当前，2026-10-18 晚落地）**：宪法扩展——`aicu_neuron_net.h` 升 v0.6（`aic_net_input` 外部输入通道 + `priority`/`source_id` 分级语义契约位 + `aic_net_set_authority_health` 失效降级 + delay 语义定义）；ss-sim 参考实现分级裁定算法（带失效降级的两步门控）；cert T7 候选判据**四判据实测 PASS**（物理面 416/1038 + 放行面 83/200 + 误报面反向 0 + 漏报面反向 83/200）；单测 230/230；当晚 `firmware/ss-balance-v1` 网络层第二实现落地，cert T7 **双路径对拍数字逐位一致**；修复 Windows DLL 导出缺口（诊断读回补 `AIC_EXPORT`，CI 导出检查改查导出表）。

  `| EN: v0.6 (Current, landed 2026-10-18 evening): Constitution extension — aicu_neuron_net.h upgraded to v0.6 (aic_net_input external-input channel + priority/source_id arbitration contract slots + aic_net_set_authority_health degraded-fallback + delay semantics); ss-sim reference implementation of the arbitration algorithm (two-pass gating with degraded fallback); cert T7 candidate criteria four-criteria measured PASS (physical 416/1038 + pass-face 83/200 + false-positive reverse 0 + miss-face reverse 83/200); 230/230 unit tests; firmware/ss-balance-v1 network-layer second implementation landed the same evening with cert T7 dual-path cross-check numbers bit-identical; Windows DLL export gap fixed (diagnostic read-backs given AIC_EXPORT, CI export check moved to the export table).`
- **v0.7（2026-10-19 落地）**：宪法级认证口径变更——T6 比例式免疫由候选升格为现行判定 → AICU-Ready 5/5→6/6（T1–T4 + T5d + T6，T7 留候选）；`specs/` 四头文件不变（认证口径变更非契约变更）；新 annotated tag `v0.7`。见 S14。

  `| EN: v0.7 (landed 2026-10-19): Constitution-level certification caliber change — T6 ratiometric immunity promoted from candidate to current verdict → AICU-Ready 5/5→6/6; specs/ headers unchanged; new annotated tag v0.7. See S14.`
- **v0.8（2026-10-19 落地）**：宪法级认证口径变更——T7 fan-in 时间总和 + 分级裁定由候选升格为现行判定 → AICU-Ready 6/6→7/7（T1–T4 + T5d + T6 + T7）；`specs/` 四头文件不变；背书含义：分级窗内求和 + 主源失效降级行为正确，非「100% 放行」；新 annotated tag `v0.8`。见 S15。

  `| EN: v0.8 (landed 2026-10-19): Constitution-level certification caliber change — T7 fan-in temporal summation + graded arbitration promoted → AICU-Ready 6/6→7/7; specs/ headers unchanged; backing meaning clarified; new annotated tag v0.8. See S15.`
- **v0.9（2026-10-19 落地）**：宪法级规范域扩展——方向 A 升 specs，见证链「记录封套」由 doc 草案升 `specs/aicu_witness_record.h` 为正式规范域（固定头 + 判决核状态字段布局 + 算力归因 + 链式哈希布局 + 锚点），域中立、不改现有头文件、零回归；触发条件 bizflow T6 + cane T6 ≥两域对齐已满足；新 annotated tag `v0.9`。见 S17。
  - **v0.9 年检基准扩展（方向 B，同轮落地，工具/口径扩展非契约变更）**：cert-suite 在现行判定 7/7 之上新增**年检层**——T9 回放基准（确定性指纹）/ T10 精度链（算力归因三元组）/ T11 封印完整性（链式哈希自校验），配套 `--baseline`/`--compare`/`--verify-seal` 文件模式（跨时点年检 + 基线篡改检出）；`specs/` 四头文件不变。范围切分：通用引擎（T9/T10/T11）云端可做，且 1:1 覆盖 watchdog N5/S3「回放轨迹 + 精度链 + 封印完整性」需求；域特定的心率 ±3 次/分测量基准（居家急救团体标准 D4，按架构留域）由 watchdog 自持、方向 B 不定义；watchdog N5/S3 实例化（`wd_svcport`，S1–S3 占位阶段）为其仓下游任务，非本修宪案阻塞项。见 S18 与 [doc/AICU-SS-方向B-cert-suite年检基准修宪案-2026-10-19.md](doc/AICU-SS-方向B-cert-suite年检基准修宪案-2026-10-19.md)。

  `| EN: v0.9 (landed 2026-10-19): Constitution-level specification-domain extension — Direction A promoted to specs; the witness-chain "record envelope" elevated from doc draft to specs/aicu_witness_record.h (envelope header + neuron-state field layout + compute attribution + chained-hash layout + anchor), domain-neutral, no change to existing headers, zero regression; trigger (bizflow T6 + cane T6 ≥ two domains aligned) met; new annotated tag v0.9. See S17.`
- **v1.0**：与国内主流芯片设计厂商合作，推出首批原生支持 AICU-SS 标准的商用芯片。

  `| EN: v1.0: Collaborate with major domestic chip design manufacturers to launch the first batch of commercial chips natively supporting the AICU-SS standard.`
- **未来**：建立 AICU-SS 标准联盟，推动其成为行业与国家推荐标准，并开始与量子计算研究机构对接，定义"量子-边缘"协同计算协议。

  `| EN: Future: Establish the AICU-SS Standards Alliance, promote it as an industry and national recommended standard, and begin interfacing with quantum computing research institutions to define "Quantum-Edge" collaborative computing protocols.`

> **AI 具身设计路线**：本项目的架构与制度归口审评结果，汇总于 [doc/AICU-SS-AI具身设计路线-收敛版-2026-10-18.md](doc/AICU-SS-AI具身设计路线-收敛版-2026-10-18.md)（含 §12 制度审评、§13–§19 架构审评、33 条拍板清单、能力边界与外部事实索引）。**后续架构讨论请先读该文档，避免重复推演。**
>
> **主仓约束检查与方向研判（2026-10-18）**：回归基线实测、B 批拍板建议、未来工作方向，见 [doc/AICU-SS-主仓约束检查与方向研判-2026-10-18.md](doc/AICU-SS-主仓约束检查与方向研判-2026-10-18.md)。
>
> **组织扩张审评（2026-10-18）**：bizflow-server 与 cane-sdk 两仓的关联性、跑偏研判与归位计划，见 [doc/AICU-SS-组织扩张审评-bizflow与cane两仓-2026-10-18.md](doc/AICU-SS-组织扩张审评-bizflow与cane两仓-2026-10-18.md)。

`| EN: AI embodiment design route: the architecture and regulatory-anchoring review results are consolidated in doc/AICU-SS-AI具身设计路线-收敛版-2026-10-18.md (§12 institutional review, §13–§19 architecture review, 33-item decision list, capability boundaries and external-fact index). Read it before further architecture discussion to avoid re-deriving settled conclusions. Main-repo constraint check and direction review (2026-10-18): measured regression baseline, Batch-B decision recommendations, and future directions — see doc/AICU-SS-主仓约束检查与方向研判-2026-10-18.md. Organization expansion review (2026-10-18): relationship, drift assessment, and repositioning plan for the bizflow-server and cane-sdk repositories — see doc/AICU-SS-组织扩张审评-bizflow与cane两仓-2026-10-18.md.`

---

## 方向提案索引（2026-10-20）

`| EN: Direction Proposal Index (2026-10-20)`

> 状态：方向提案与落地回灌，均为过程记录；不改变已定结论（Witness 先行 / Egress Node / 先封印后上总线 / append-only）。能力边界不变：只讲「防伪造 + 防篡改」，不宣称「防劫持」。

`| EN: Status: proposals and landing recaps, process records only; they do not change settled conclusions (Witness-first / Egress Node / blackbox-first admission / append-only). Capability boundary unchanged: forgery-proof + tamper-proof only, never hijack-proof.`

| 方向 / 工作项 | 结论摘要 | 文档 |
|---|---|---|
| 算电协同 · 变频调度 | 时延—带宽—能耗三目标模型 + 五态状态机（G1 硬实时优先满频）；`ss-sim --dvfs` 可复现 | [提案](doc/AICU-SS-算电协同变频调度-方向提案-2026-10-20.md) · [设计注记](doc/AICU-SS-算电协同变频调度-设计注记-2026-10-20.md) |
| P1 落地回灌 | DVFS 省电 **75.8%**、G1 零 miss、G2 统计达标；⚠️ 旧数字 71.4% 系 OFFLOAD 空转产物，勿再引用 | 同上 · [可视化](doc/AICU-SS-算电协同可视化.html) |
| P1 尾近似标定（T-A / T-A′） | 空转 bug 污染标定；修复后尾近似保守 5~10 倍；`make test` 392/392 | [增补](doc/AICU-SS-算电协同尾近似标定-设计注记增补-2026-10-20.md) |
| 新工作法 · 效率评价与 ABC 分档 | 从「测专注」改为「算效率」；只给 A/B/C 粗档，不给百分比/分值/排名 | [策略](doc/AICU-SS-新工作法-效率评价与ABC分档-2026-10-20.md) |
| 番茄灯归因前端与 ESP32 任务模型 | 全 Web 测试、双输入通道（硬件 IO→proc / 软件 mock）、P0–P4 | [设计](doc/AICU-SS-番茄灯归因前端与ESP32任务模型设计-2026-10-20.md) |
| 云边端四角色与认知分级 | 执行在边、认知在云、感知在物理；能本地则本地，中间层永远兜底 | 同上 §8 |
| 小程序全新构架改造 | M0–M8 分阶段（番茄灯小程序已按此推进） | [计划](doc/AICU-SS-小程序全新构架改造计划-2026-10-20.md) |
| RC 神经元定点稳定性 | 欧拉稳定 Δt<τ/2、采样过 Nyquist、定点近似连续时间 | [提案](doc/AICU-SS-RC神经元定点稳定性-方向提案-2026-10-20.md) |
| 云边感知可信通道 | 见证链（C4 时钟可信度 / C5 UNKNOWN 对账）从账本升级为边端→云端可信通道 | [提案](doc/AICU-SS-云边感知可信通道-方向提案-2026-10-20.md) |

`| EN: Compute-power coordination — 3-goal latency/bandwidth/energy model + 5-state machine (hard-real-time at full frequency); ss-sim --dvfs reproducible. P1 recap: 75.8% energy saving, zero G1 miss, G2 statistically compliant; the old 71.4% figure was an OFFLOAD-idling artifact and must not be cited. T-A/T-A': the idling bug contaminated calibration; after the fix the tail approximation is conservative by 5-10x (make test 392/392). New work method: from measuring focus to computing efficiency, coarse A/B/C bands only. Attribution frontend + ESP32 task model: all-web testing, dual input channels (hardware IO -> proc / software mock), P0-P4. Four cloud-edge-device roles: execution at the edge, cognition in the cloud, perception in the physical; local-first with the middle layer always falling back. Mini-program rebuild: M0-M8 stages. RC-neuron fixed-point stability: Euler Δt<τ/2, Nyquist sampling. Cloud-edge trusted perception channel: witness chain upgraded from ledger to a trusted edge-to-cloud channel.`

***


## 纯软件开发路线（硬件暂不可用时）

`| EN: Pure-Software Roadmap (when hardware development is paused)`

硬件暂时不能开发时，优先完成 **AICU-Ready 认证闭环自证**——让任何外部消费者（硬件厂商、研究者、创客）在 0 硬件的情况下，能走通 "实现 HAL → 通过认证 → 拿到 AICU-Ready" 的完整价值链。

`| EN: When hardware development is paused, priority is closing the AICU-Ready certification loop — so any external consumer can go HAL → cert → AICU-Ready with zero hardware.`

### S1–S4：认证闭环（第一优先级）

`| EN: S1–S4: Certification Loop (highest priority)`

| # | 事项 | 进度 | 交付 |
|---|------|------|------|
| S1 | ss-sim 构建脚本 + 导出 HAL 符号为动态库 | ✅ **v0.3 完成** | Makefile / CMakeLists.txt，编译产物 `libss-sim.so` / `ss-sim.dll` |
| S2 | cert-suite 在 ss-sim 上跑通 T1/T2/T3 | ✅ **v0.3 完成** | 双路径 Makefile + CMake 均 **3/3 AICU-Ready**；发现并修复 5 个 bug（含 T2 burst 结构、dt 硬编码→宪法增补、CMake 目标重名、Makefile 产出名、math.h 漏引）；dt 敏感性复测稳定 |
| S3 | cert-suite 扩展 T4（权重钳制边界 + 参数校验） | ✅ **v0.4 完成** | T4 10/10 PASS：权重 ±7/±8/±127 边界、tau≤0/dt≤0 回落默认、threshold<reset 立即 spike |
| S4 | ss-sim 内部单元测试 | ✅ **v0.4 完成** | tests/ 目录 11 函数 20/20 PASS（LIF 稳态/spike 计数/reset/零发放 + 突触钳制 + 环形缓冲 create/push/overflow） |

### S5–S8：参考实现对外部可用（第二优先级）

`| EN: S5–S8: Reference Implementation Usability (second priority)`

| # | 事项 | 进度 | 交付 |
|---|------|------|------|
| S5 | firmware/ss-balance-v1 重构为参考实现库 | ✅ **v0.4 完成** | 双 HAL 实现交叉验证：ss_neuron.c/ss_synapse.c（PC 版）+ neuron_lif.c/synapse_mock.c（固件版）均 **cert-suite 4/4 AICU-Ready**，所有数值完全一致（T1 11.0ms / T2 25 spike 周期 / 9.0ms 延迟）。tau≤0 钳制同步，T4b 无 NaN |
| S6 | ss-sim 增加 device mismatch 模拟（±5% τ、±10mV threshold） | ✅ **v0.4 完成** | Box-Muller 高斯抖动 + `--mismatch` 命令行开关（seed 可复现）+ `test_mismatch.c` 100 trial；默认关闭（向后兼容：ss-sim 与固件双 HAL 均 cert-suite 4/4 AICU-Ready，数值与引入前一致 11.0ms / 25 spike / 9.0ms）；单测 23/23（mismatch 100 trial：spike_count 100/100、mean 0.011s、stddev 0.001s）；默认公差时序偏移亚毫秒级，放大公差标度正确 |
| S7 | main.c 增加多神经元 SNN 模式（fan-in / fan-out） | ✅ **v0.5 完成** | `ss_net.c` 网络引擎层：4 输入 → 2 隐藏 → 1 输出，`--mode network` / `--weight-file` JSON 双入口；事件驱动突触 + EPSP 衰减（突触后电流按膜时间常数指数衰减，时间总和）；修复 6 个 bug：① Makefile/CMake 把 HAL 实现与 ss_net.c 重复编入（符号双定义，构建即败）② run_tests.c 同一 TU 双 include ③ fan-in 标度失效（×tau 换算弱 2 个数量级 + 每步清零无时间总和 → 后神经元永不 spike；改为电流直注 + unit_current 重置 100.0 标度）④ net_load `next_object_key` 不消费 `}`（JSON 加载 100% 失败，潜伏 bug）⑤ raster off-by-one（幻影 0.000 行 + 末 spike 丢失）⑥ include guard/死代码/警告；验证：cert 4/4 数值不变（11.0ms / 25 spike / 9.0ms）、单测 36/36（network 13 断言含 fan-in 传播）、network 模式 7 神经元全 spike（输入 1650×4 / 隐藏 1050 / 1500 / 输出 3600，总 12750）、JSON 与内嵌网络统计一致、legacy 行为不变（150 bpm MATCH） |
| S8 | 固件硬件 HAL mock 层（RC 延迟 + 比较器失调） | ✅ **v0.5 完成** | `hal_mock.c` 8 通道 RC 积分（exp 衰减）+ LM358 比较器 + ADC 原始值映射；`arduino_shim.c` Arduino API PC 端实现（Serial/pinMode/digitalRead-Write/analogRead/虚拟 millis）；`uno_main.c` 驱动 `aicu_bal.ino`（setup/loop 宏重命名为 aicu_setup/aicu_loop 后 include 进同一 TU）跑完整判决场景。修复 3 个 bug：① Makefile 把 `aicu_bal.ino` 当独立源文件传给 cc（.ino 不被识别 → 当链接脚本 → 语法错误）② `__AICU_EMULATOR__` 重定义警告 ③ LED 判决链缺失（PC 驱动未执行 digitalWrite → assert(last_led==1) 必败）。验收：固件 cert 4/4 数值不变（11.0ms/25 spike/9.0ms）、ss-sim 独立 cert 4/4、单测 36/36、`make uno` 零警告 + demo PASS（正常阶段 anomaly=255/led=0；异常阶段 channel 2 → anomaly=2 voltage=2.20V margin=0.20V led=1，last_anomaly=2/last_led=1 断言成立） |

### S9–S12：宪法边界前瞻性验证（第三优先级）

`| EN: S9–S12: Boundary Validation (third priority, feeds into v0.5 constitution)`

> **口径说明（2026-10-18）**：表中 S2–S9 各行的 `cert 4/4` / `单测 150→158` 为**当时口径的历史完成记录**，不回改；现行口径为 **cert 7/7**（v0.8 判据体系，T1–T4 + T5d + T6 + T7，T6/T7 计入）+ **单测 310/310**（v0.5 机制三件套并入 + C6 扩展分级裁定六例 + 睡眠分期最小原型 80 断言），见 S12 / S12++ 行与 [docs/BUILD_CONVENTIONS.md](docs/BUILD_CONVENTIONS.md) 冒烟矩阵。
>
> `| EN: Note (2026-10-18): the cert 4/4 and unit-test 150→158 figures in S2–S9 are historical records of the then-current criteria, not retroactively edited; the current criteria are cert 7/7 (v0.8 system, T6 and T7 promoted) and 310/310 unit tests (v0.5 mechanism trio + C6 arbitration cases + sleep-staging prototype's 80 assertions) — see rows S12 / S12++ and the smoke matrix in docs/BUILD_CONVENTIONS.md.`

| # | 事项 | 进度 | 交付 |
|---|------|------|------|
| S9 | 双阈值模型 PC 先行验证（不进 specs/） | ✅ **v0.5 完成** | `ss_dual.c/h` 双阈值+不应期**实验核**（非宪法，与 `--mismatch` 同级）+ `--dual-threshold` 番茄灯场景模式：模型 S（单阈值，现状动力学等价）vs 模型 D（双阈值+不应期+专注段输入长门控）同泊松刺激流对照（spike /chatter/重武装对比 + raster CSV）；修复关键 bug：membrane 地板误用 reset_level（复现审计 F3，修正为 v_rest 地板、reset_level 仅做 spike 后瞬时复位值）；5 项单测（慢扫描免疫/重新武装/不应期恰一次/与 v0.1 积分逐项对拍/reset 纪律）全过；默认路径零变化（cert 4/4 回归、总单测 150/150；F11 噪声实验核并入后为 158/158）；番茄灯登记为 v0.5 第二锚（见 [doc/ORG_EVOLUTION_PLAN](doc/ORG_EVOLUTION_PLAN-2026-10-17.md)） |
| S12+ | **B 批修宪案 C1–C9 实施（宪法 v0.5 落地）** | ✅ **2026-10-18 完成** | specs/ 四件套升 v0.5（停止机制三选一 + v_rest + threshold_low + refractory_period + rail_voltage 比例式）+ 新增 `aicu_neuron_net.h` 连接契约；双实现（`ss_neuron.c` / `neuron_lif.c`）机制化且数学等价；cert-suite v0.5 判据体系（版本守卫 + 5/5 + T5f 硬门 + T5a/b1/b2/c/e/8 选用项 + T6 候选 + T7 跳过）；单测 189/189（test_v05.c 31 断言）；legacy 基线 11.0ms / 25 spike / 9.0ms 精确复现；T5b-1 max +4.0% / T5b-2（放宽版）max +16.0%（F11 背书）；当日追加落地：第 10 项 T5b-2「放宽」拍板 + 第 9 项 C10 静态出口（`aicu_export.h` 三态分支 + mingw 三态交叉验证）+ F11 组合场景补测（噪声+公差同开 max +19.2%(N=20)~+28.0%(N=500)，T5b-2 放宽版覆盖，[doc/AICU-SS-F11组合场景补测-2026-10-18.md](doc/AICU-SS-F11组合场景补测-2026-10-18.md)）。修宪案与终审结论见 [doc/AICU-SS-B批修宪案-2026-10-18.md](doc/AICU-SS-B批修宪案-2026-10-18.md) 与 [doc/AICU-SS-C10静态出口修宪案-2026-10-18.md](doc/AICU-SS-C10静态出口修宪案-2026-10-18.md) |
| S10 | aicu-bus DMA 直写 PC 模拟（虚拟 DMA 层） | ✅ **2026-10-19 完成** | 神经元 spike → 高精度定时器锁存（CLOCK_MONOTONIC 纳秒）→ 虚拟 DMA 直写环形缓冲（`ss_ringbuf`，内存替代 NOR Flash + LFSR 磨损均衡）→ 测量锁存→提交延迟。落地 `tools/ss-sim/ss_bus_dma.c/h` + CLI `./ss-sim --bus-dma`（--bus-dma-count/rate/channel/seed）；四条不变量由 `tests/test_bus_dma.c` 锁定（写入完整性 2000/2000 零损坏、顺序保真、延迟有界 min≥0/mean<1ms/p99 不脱节、固定种子时间戳逐位可复现）。实施中顺带修复 `ss_ringbuf` 一个**真实潜在 bug**：`seq_idx` 原为文件级 static，同一进程内第二个 ringbuf 实例复用旧游标 → 写/读（peek）对块序列索引错位、回读损坏；已改为每实例状态（`rb->seq_idx`，init 置 1），该修复同时加固量产路径。`make test` 320/320 无回归（含 S10 新增 6 断言），默认模式/cert 7/7 向后兼容 |
| S11 | kicad-extract 对 Tarski-Schematics 验证 | ✅ **2026-10-19 完成** | 从 Tarski-Schematics（pin 66de881f，KiCad 20250114）机器提取 LIF 参数：**τ = R_leak 120k × C_mem 10nF = 1.200 ms**、**threshold 分压比 = R_bottom 1.5M/(R_top 8.2M+1.5M) = 0.1546**（semantic 配对法），与 specs 契约（`tau = R*C` / threshold=VT+ / reset_level）逐字吻合——**域中立三参数抽象获首个跨第三方硬件实证**（ss-balance 10ms vs Tarski 1.2ms 印证宪法不规定数值）；突触权重 S1–S7（5k–35k）与 specs 突触权重字段同构。过程中修复工具 2 个真实 bug（`group(1)` IndexError——任何真实输入即崩；单字母单位正则致 10nF 漏检）并升级 v2：新版 KiCad `(symbol (lib_id ...))` 实例格式 + 语义名优先（防 R_top×C_reset 错配）+ 双字母单位 + method/evidence JSON 追踪 + `--divider-vcc`。诚实边界：主仓 ss-balance-v1.kicad_sch 为 22 行空壳（参数实出 schematic.md，建议随 C 批重绘）；Tarski 层次化库符号 R/C 为图形不可机提；threshold 绝对电压待其供电轨确认（Emulator 未拉）。报告：[doc/AICU-SS-S11-kicad-extract对Tarski验证-2026-10-19.md](doc/AICU-SS-S11-kicad-extract对Tarski验证-2026-10-19.md) |
| S12 | SS 互连标准预研（实验性 aic_net_* API） | ✅ **2026-10-18 完成** | 两项交付齐：① `firmware/ss-balance-v1/net_engine.c/h` 落地 `aic_net_*` **第二实现**（静态实例池 + 事件队列，与 ss-sim 参考实现逐行同语义）；cert T7 四判据双路径对拍**数字逐位一致**（物理面 416/1038、放行面 83/200、误报面 0、漏报面 83/200）；`make net` 45/45 语义断言；同轮修复 Windows DLL 导出缺口（`aic_net_read_spike`/`read_membrane` 补 `AIC_EXPORT` + CI 改查导出表——此前 Windows 路径 T7 呈现假 FAIL，Linux 才真实测），设计注记：[doc/AICU-SS-固件网络层设计注记-2026-10-18.md](doc/AICU-SS-固件网络层设计注记-2026-10-18.md)。② **sleep staging 最小原型落地**：`tools/ss-sim/ss_sleep.c/h`——4 路生理特征通道各驱动 1 个输入 SS 单元（rate coding，泊松脉冲 3.3V×10ms），经 12 条加权突触汇聚到 3 个状态判定单元（Wake/NREM/REM），30s AASM epoch argmax 判定；CLI `./ss-sim --sleep-staging`（`--sleep-seed` 可复现）；单测 80 断言（separability + 端到端 6/6 + 3 种子均 6/6 + 零特征 UNCERTAIN + 同种子逐位可复现 + API 健全性）；实测标注 epoch 判定边际 1.97–5.83×（Wake 数据 Wake≈340 vs 次高≈170；NREM 数据 NREM≈250 vs 60；REM 数据 REM≈220 vs 70）。设计注记（含演示性标定与两条诚实声明、实施轮两处物理校准）：[doc/AICU-SS-睡眠分期最小原型设计注记-2026-10-18.md](doc/AICU-SS-睡眠分期最小原型设计注记-2026-10-18.md) |
| S12++ | **C6 扩展修宪案实施（宪法 v0.6 落地）+ 分级裁定算法** | ✅ **2026-10-18 完成** | specs/ `aicu_neuron_net.h` 升 v0.6（`aic_net_input` 外部输入通道 + `priority`/`source_id` 分级语义契约位 + `aic_net_set_authority_health` 失效降级 + delay 语义定义）；ss-sim 分级裁定算法落地（带失效降级的两步门控，设计注记：[doc/AICU-SS-分级裁定算法设计注记-2026-10-18.md](doc/AICU-SS-分级裁定算法设计注记-2026-10-18.md)）；cert T7 由 SKIP 转候选判据**四判据实测 PASS**（物理面 + 放行面 + 误报面反向 + 漏报面反向）；单测 230/230（`test_aic_net_arbitration` 六例）；宪法 annotated tag `v0.6` → f91067c。修宪案与终审结论见协作文档链（C6 扩展） |

### S13–S14：基础设施（第四优先级）

`| EN: S13–S14: Infrastructure (fourth priority)`

| # | 事项 | 进度 | 交付 |
|---|------|------|------|
| S13 | GitHub/Gitee Actions CI | ✅ **已完成**（2026-10-18 晚更新至现行口径） | `.gitee/workflows/ci.yml` 双 job：`smoke`（Ubuntu 跑 P0 四命令矩阵：cert 7/7 / 单测 310/310 / 固件 cert 7/7 / uno S8）+ `win-cross`（mingw-w64 交叉验证 Windows 构建路径，C10 三态 + 静态目标全量 + DLL 导出表核对；态①无宏必须失败作为 `__imp_*` 陷阱回归防线；2026-10-18 晚修正：DLL 导出检查由符号表（`objdump -t`，恒真盲区）改查导出表，并补固件 DLL 的 `aic_net_*` 导出核对） |
| S14 | **T6 计入认证修宪案（v0.7 宪法级口径变更）** | ✅ **2026-10-19 完成** | T6 比例式免疫由候选升格为现行判定 → AICU-Ready 5/5→6/6（T1–T4 + T5d + T6，T7 留候选）；用户终审签字后实施：`cert_runner.c` 现行判定区移入 T6、caliber 5/5→6/6、双实现（ss-sim + firmware）实跑 6/6 PASS、退出码 0、单测 310/310 无回归；`specs/` 四头文件不变（认证口径变更非契约变更）；新 annotated tag `v0.7`；修宪案：[doc/AICU-SS-T6计入认证修宪案-2026-10-19.md](doc/AICU-SS-T6计入认证修宪案-2026-10-19.md) |
| S15 | **T7 计入认证修宪案（v0.8 宪法级口径变更）** | ✅ **2026-10-19 完成** | T7 fan-in 时间总和 + 分级裁定由候选升格为现行判定 → AICU-Ready 6/6→7/7（T1–T4 + T5d + T6 + T7）；用户授权「先 T7」、终审签字「通过」并授权后续免审批后实施：`cert_runner.c` 现行判定区移入 T7、caliber 6/6→7/7、双实现（ss-sim + firmware）实跑 7/7 PASS、退出码 0、单测 310/310 无回归；`specs/` 四头文件不变（认证口径变更非契约变更）；背书含义澄清：分级窗内求和 + 主源失效降级行为正确，非「100% 放行」（漏报面 83/200 为降级固有特征）；annotated tag `v0.8`（21588a3）已打并推送；修宪案：[doc/AICU-SS-T7计入认证修宪案-2026-10-19.md](doc/AICU-SS-T7计入认证修宪案-2026-10-19.md) |
| S16 | ss-sim WebAssembly 版 | ⚪ 未开始 | GitHub Pages 交互 Demo：调参数 → 喂波形 → 看 spike |
| S17 | **方向 A 升 specs 修宪案（v0.9 宪法级规范域扩展）** | ✅ **2026-10-19 完成（用户免审批授权）** | 见证链「记录封套」由 doc 草案升 `specs/` 为正式规范域：`specs/aicu_witness_record.h` 新增（固定头 + 判决核状态字段布局 + 算力归因 + 链式哈希布局 + 锚点），域中立（仅共享封套骨架、不定义 payload），不改现有头文件、零回归（cert 7/7 / 单测 310/310 不变）；触发条件 bizflow T6 + cane T6 ≥两域对齐已满足（watchdog S1 待定）；annotated tag `v0.9` 已打并推送；修宪案：[doc/AICU-SS-记录格式规范方向A升specs修宪案-2026-10-19.md](doc/AICU-SS-记录格式规范方向A升specs修宪案-2026-10-19.md) |
| S18 | **方向 B 年检基准层（v0.9 工具/口径扩展，非契约变更）** | ✅ **2026-10-19 完成** | cert-suite 在现行判定 7/7 之上新增**年检层**三要素：T9 回放基准（同 impl+cfg+刺激+dt 进程内双跑逐位比对 + 确定性指纹 SHA-256）/ T10 精度链（算力归因三元组 impl_id + config_hash + build_tag）/ T11 封印完整性（链式哈希 H(prev‖data) 自校验，对齐 specs v0.9 §3.4）；配套 `--baseline`/`--compare`/`--verify-seal` 文件模式（跨时点年检 + 基线篡改检出）；自包含 SHA-256（K 常量表交叉验证）占位算法，真机换 SM3 同接口；范围切分：通用引擎（T9/T10/T11）云端可做，且 1:1 覆盖 watchdog N5/S3「回放轨迹 + 精度链 + 封印完整性」需求；域特定的心率 ±3 次/分测量基准（居家急救团体标准 D4，按架构留域）由 watchdog 自持、方向 B 不定义；watchdog N5/S3 实例化（`wd_svcport`，S1–S3 占位阶段）为其仓下游任务，非本修宪案阻塞项；`specs/` 四头文件不变；默认模式实跑 AICU-Ready 7/7 PASS + 年检层 T9/T10/T11 全 PASS（exit 0），文件模式正常路径 exit 0、篡改路径 exit 1（已验证），单测 310/310 无回归；修宪案：[doc/AICU-SS-方向B-cert-suite年检基准修宪案-2026-10-19.md](doc/AICU-SS-方向B-cert-suite年检基准修宪案-2026-10-19.md) |
| S19 | **watchdog N5/S3 接入方向 B 通用引擎（下游占位，非阻塞）** | ⚪ **占位（不卡主线）** | 跨仓下游衔接项：watchdog `Watchdog4heart-BT` 的 N5「bench 升级为年检基准」+ S3「取证口 = 年检口」需求（回放轨迹该动不动 + 精度链 + 封印完整性三件套）1:1 对应方向 B 的 T9/T10/T11。方向 B 通用引擎已就绪，本项仅占位标记衔接关系；**实际接线（`wd_svcport` 喂「该动不动」回放场景、记 ±3 次/分测量有效性、调用 cert-suite 年检层）归属 watchdog 仓下游任务，且其 S1–S3 当前为占位阶段**。按用户 2026-10-19「不卡就先占位，去做其他任务」指令：明确非主线阻塞，待 watchdog 仓推进，不在 aicu-ss 越俎代庖。 |

***

## 开发计划

`| EN: Development Plan`

开发计划、仓库关系、任务全景与协作约定的唯一现行入口是 [doc/AICU-SS-组织开发计划与仓库关系-2026-10-19.md](doc/AICU-SS-组织开发计划与仓库关系-2026-10-19.md)；任务状态见 [TASKS.md](TASKS.md)。

`| EN: The single current entry point for the development plan, repo relationships, task panorama and collaboration conventions is doc/AICU-SS-组织开发计划与仓库关系-2026-10-19.md; task status lives in TASKS.md.`

> 2026-10-17 的「双线工作制」：线二拍板清单 10 项已于 2026-10-18 全部关闭；线一 A/B 批已随宪法 v0.5–v0.9 落地，C 批（番茄灯硬件 SS 化）闸开、待本地卫生前置。原文留档 [doc/ORG_EVOLUTION_PLAN-2026-10-17.md](doc/ORG_EVOLUTION_PLAN-2026-10-17.md)。

`| EN: The 2026-10-17 dual-track model: all 10 Track-2 decision items were closed on 2026-10-18; Track-1 batches A/B landed with constitution v0.5-v0.9, while batch C (tomato-light hardware SS-ification) is unlocked pending local hygiene. Original text archived in doc/ORG_EVOLUTION_PLAN-2026-10-17.md.`

***


## 许可

`| EN: License`

本项目采用 **Apache License 2.0**​ 开源协议。您可以自由地使用、修改和分发代码，详情请参阅 [LICENSE](LICENSE) 文件。

`| EN: This project is licensed under the Apache License 2.0. You are free to use, modify, and distribute the code. See the [LICENSE](LICENSE) file for details.`

***

## 语言与翻译说明

`| EN: Language and Translation Note`

- **主要语言**：本文档以**中文**为主要撰写语言，因为项目发起者和核心贡献者生活在中国，中文是我们的母语和工作语言，这能确保技术描述和愿景传达的绝对准确性。

  `| EN: Primary Language: This document is written primarily in Chinese, as the project initiator and core contributors are based in China. Chinese is our native and working language, which ensures the absolute accuracy of technical descriptions and vision communication.`
- **英语翻译**：我们提供了英语翻译，旨在帮助国际社区理解项目核心概念。**请注意，英语翻译由 AI 辅助完成，作者无法保证其语法和表达习惯完全符合英语母语者的标准。**​ 我们重点确保了**技术术语、专有名词**的准确性。对于任何可能的歧义，**以中文原版内容为准**。我们欢迎并感谢社区对翻译的改进建议。

  `| EN: English Translation: We provide an English translation to help the international community understand the project's core concepts. Please note that the English translation is AI-assisted, and the author cannot guarantee its grammar and idiomatic expression perfectly match native English standards. We have focused on ensuring the accuracy of technical terms and proper nouns. In case of any ambiguity, the original Chinese version shall prevail. We welcome and appreciate community suggestions for improving the translation.`

## 加入我们

`| EN: Join Us`

我们正在寻找有远见的**硬件工程师、嵌入式开发者、神经形态计算研究员、量子算法专家**以及**所有对构建未来智能基座充满热情的同道**。

`| EN: We are looking for visionary hardware engineers, embedded developers, neuromorphic computing researchers, quantum algorithm experts, and all who are passionate about building the foundation for future intelligence.`

- **Gitee 组织**：<https://gitee.com/aicu-ss>

  `| EN: Gitee Organization`
- **讨论**：欢迎在仓库的 [Issues](https://gitee.com/aicu-ss/aicu-ss/issues)中提出您的想法与问题。

  `| EN: Discussion: Feel free to share your ideas and questions in the repository's [Issues](https://gitee.com/aicu-ss/aicu-ss/issues).`

**让我们一起，从一颗硅基种子开始，生长出覆盖未来的智能森林。**

`| EN: Let's start from a single silicon seed and grow a forest of intelligence that covers the future.`
