# AICU-SS: 硅基种子与模拟集成理解单元

> **想接入 AICU-SS？**
> 1. 读协议：`aicu-ss/specs/aicu_bus_protocol.h`（C 头文件）或 `aicu-ss/doc/bus-protocol.md`（三张表）
> 2. 无硬件调试：`aicu-app-tomato/html`，`node web/serve.js`，选 mock 通道
> 3. 有硬件烧录：`aicu-app-tomato/fw`，bin 文件 + 三张表
> 4. 做新业务：写 `core/business-你的业务.js`，固件不改
> 5. 写跨仓共用的固件实现：`impl/`（母版）→ `scripts/vendor_impl.ps1` 抄到子仓；流程见 `doc/B37-开发流程规约.md`

## 开篇：从"1+1=3"说起

在纯数学中，1+1=2 是绝对真理。但在物理世界和工程实践中，我们经常遇到"1+1=3"。

这不是算术错误，而是**表述截断**。假设两个真实物理量都是 1.5，在"只保留整数位"的表述规则下，它们被记为"1"。两个"1"相加，真实结果是 3.0，表述出来就变成了"3"。

计算机科学中，浮点数的舍入误差、模拟信号的离散采样，本质上都是这种截断。任何连续的物理世界，在进入数字认知系统时，都必须经历一次不可逆的截断。

AICU-SS 的核心哲学不是消除截断，而是**明确截断发生在哪一级**，并在截断发生的瞬间，**把物理事实就地封印**。

***

## 愿景

AICU-SS 是一个从硬件出发定义未来智能形态的开源架构。我们构建一套标准化的、具备物理确定性的边缘智能基座，为具身智能提供可靠的"感官"与"执行器"。

终极愿景：让硅基种子成为连接物理世界与上层智能的硬件基元，最终形成可规模化部署的物理智能体。

**商业价值锚点**：从番茄灯等轻量设备到导盲/无人驾驶等高价值场景，AICU-SS 为设备提供不可篡改的物理因果证据链。机构可凭此在纠纷中自证清白，保险公司可精准定责、杜绝欺诈。每一条物理事件在产生瞬间即被就地封印，网络中断不影响证据完整性，事后任何篡改都会与本地记录冲突并被检测。

***

## 核心架构：固件=物理事件服务器，业务=HTML 适配器

**固件不实现业务逻辑**。业务判断在 HTML 侧。换 HTML 页面，不换固件。

固件对外暴露**三张表**（详见 `specs/aicu_bus_protocol.h` 或 `doc/bus-protocol.md`）：

| 方向 | 名称 | 核心字段 |
|---|---|---|
| 下行（HTML→固件）| SET_MODE / SET_THRESHOLD / ARM / DISARM / PING | mode, duration_sec, threshold |
| 上行（固件→HTML）| DISTURBANCE / STATE_CHANGE / HEARTBEAT / SENSOR_READING | event, source, intensity, device_ts, sealed, hash |
| 对账接口 | GET /api/aicu/events?since=<device_ts> | events[], sealed_count |

> **source 枚举渠道分区（2026-12-15 扩）**：`aicu_source_t` 按高位分区——0x01-0x0F 硬件基本 / 0x10-0x1F 硬件扩展 / 0x20-0x2F 通信渠道（WiFi API / BLE 代理 / 云端下发 / 校准）。同一物理量可来自不同渠道，app 不做 switch-case，判决层按渠道加权。详见 `knowledge/F-愿景与方法论/F27-渠道维度解耦.md`。

**最小实现路径**：只要你的设备能实现这三张表，它就是 AICU-SS 兼容设备；你的 HTML 只要会发 `SET_MODE`、会解析 `DISTURBANCE`，它就能驱动任何兼容固件。

***

## 硬件能力分级

AICU-SS 固件的能力边界由硬件决定，按"快慢系统隔离方式"分为三级：

| 等级 | 硬件 | 快慢隔离方式 | 快系统能做什么 | 当前状态 |
|---|---|---|---|---|
| **Level 1** | ESP32-C6 单核 | **时间片 + 优先级** | RC 积分（1ms 定时）+ 阈值比较 + NVS 封印；WiFi/BLE 与快系统抢占同一核 | 🔶 **起步阶段**：`aicu-app-tomato/fw` v2.0.0 正在重构（剥离旧番茄钟业务逻辑） |
| **Level 2** | ESP32-S3 双核 | **钉核隔离** | Core 1 独占快系统（不被 WiFi/FreeRTOS 调度），Core 0 独占慢系统；物理时间隔离 | ⚪ 待验证：v2.1.0 在 C6 固件稳定后平移至 S3，验证钉核纪律 |
| **Level 3** | 全志（Linux） | **进程隔离 + 硬件定时器** | 快系统独立进程 + /dev/timer 锁存时间戳；DMA 异步传输；快系统调度抖动 < 100µs | ⚪ 未开始 |

### Level 1 单核 C6 的工程约束

C6 单核意味着：

1. **WiFi/BLE 会抢快系统时间片**——当网络重传时，快系统的 1ms 定时可能被延迟到 5-10ms。这是单核硬件的固有抖动。
2. **封印写入与网络收发同核**——NVS 写入（~1ms）与 WiFi 发送（~5ms）会互相阻塞。
3. **这不是 bug，是硬件边界**——固件必须能容忍这种抖动。如果快系统的 RC 积分延迟超过阈值，应该触发降级事件（如 `STATE_CHANGE` → "快系统降级"），而不是假设硬件能做到什么。

### Level 2 双核 S3 的工程增益

S3 双核解决了 C6 的三个问题：

1. **钉核纪律**：`xTaskCreatePinnedToCore` 把快系统钉到 Core 1，WiFi 钉到 Core 0。Core 1 永远不被 FreeRTOS 调度抢占。
2. **物理时间隔离**：Core 1 的硬件定时器精度从 C6 的抖动 5-10ms → S3 的稳定 1-2µs。
3. **可验证的"断网封印 + 重连对账"闭环**：实测 Core 0 WiFi 阻塞 30 秒时，Core 1 仍完成 30000 次积分 + 3 次封印。

### Level 3 全志的工程扩展

全志 Linux 意味着固件不再是裸机代码，而是**两个独立进程**：

- `aicud-fast`：快系统进程，绑 CPU1-CPU3，用 `/dev/timer` 锁存时间戳，`ioctl` 原子写入 /dev/shm 封印缓冲区
- `aicud-slow`：慢系统进程，绑 CPU0，Web/BLE 协议栈 + 对账 API
- 两者通过 `/dev/shm` + DMA 传输，完全不抢占

***

## 分层定位

AICU-SS 是一个位于物理硬件与上层应用之间的独立中间件层。它不依赖特定的操作系统，可以与 RTOS 或宏系统（如 Linux）共存。

- **硬件之上**：AICU-SS 直接与物理硬件（SS 单元、传感器、持久内存）交互，管理最底层的确定性反射和数据处理。
- **在 RTOS 内**：AICU-SS 的"快系统"通常表现为最高优先级的实时任务或受保护固件，负责毫秒级的物理反射和就地封印。RTOS 负责给这个"快系统"提供调度环境，但不干预封印逻辑。
- **在 OS（Linux/Android）之下**：上层应用程序通过 AICU-SS 的标准 API 只读访问被固化的数据流，并经带签名的配置通道提交阈值参数。SS 网络的判决与记录不受 OS 控制——OS 不是总线的参与者。AICU-SS 对上层 OS 兼容，但边界明确。

### 快慢系统解耦：物理时间与逻辑时间的分离

AICU-SS 将具身智能的计算分为两个在物理上隔离的调度域（钉核纪律详见 `knowledge/D-控制理论与系统/D14-快慢系统解耦与钉核纪律.md`；PC 仿真侧的时序语义陷阱见 `knowledge/E-案例与实测数据/E10-模拟器时序语义与初值陷阱.md`）：

- **快系统（物理反射层）**：运行在专用硬件核或 SS 单元上，周期固定，只负责 RC 积分、阈值判断和反射动作。它不依赖网络，不被上层 OS 调度，网络抖动不影响其执行时机。
- **慢系统（认知决策层）**：运行在可更新的处理器上，负责语义理解、任务规划、云端对账。它的调度抖动被隔离在快系统之外。

**解耦的工程落点**：快系统产生的每一个越界事件，在产生瞬间被封印并写入非易失性存储；慢系统通过只读接口拉取封印记录进行对账。断网时快系统继续运行并本地封印，重连后慢系统拉取历史事件完成状态对账——上层认知可以短暂失效，底层物理生存必须持续。

### Level 1 → Level 2：C6 单核固件的验证案例

以 **ESP32-C6 单核**为起点，`aicu-app-tomato/fw` v2.0.0 的工程约束：

| 调度域     | 运行位置             | 任务                           | 关键行为                                           |
| :------ | :--------------- | :--------------------------- | :--------------------------------------------- |
| **快系统** | C6 单核（最高优先级任务） | RC 膜电位积分 + 阈值判断 + 触摸/噪音中断响应  | 周期 1ms；使用硬件定时器锁存时间戳；WiFi 重传时可能延迟到 5-10ms |
| **慢系统** | C6 单核（低优先级任务） | Wi-Fi 协议栈 + Web 服务 + NVS 批量 flush | 通过只读接口拉取快系统已封印的事件；EventSeal 异步 flush |

**EventSeal RAM + NVS 双层封印**：

快系统的 `sealEvent()` 只写 RAM 环形缓冲（256 条 × 56 bytes = 14KB），耗时 ~25µs（SHA-256 + memcpy），**远小于 1ms tick**。慢系统的 `flushToNVS()` 批量 10 条写入 NOR Flash（每次 ~1ms，批量总耗时 ~12ms），放在最低优先级任务，WiFi 重传时可能被阻塞——但降级检测兜底。

**为什么不是直接写 NVS**：NOR Flash 擦写 ~1ms/次，快系统 1ms tick 里做 SHA-256 + NVS 写入必超时。双层设计两个硬件平台都适用——C6 单核 WiFi 会抢 flush，S3 双核钉核后 flush 稳定。

**NVS 容量真相**：PlatformIO default.csv 给 C6/S3 都是 `0x6000` hex = **24KB**（不是十进制 6KB！这个坑之前踩了）。EventSeal 需求 14KB → ✅ 两个平台都够。**S3 不会因为 Flash 大就解决容量问题**——瓶颈是 NOR Flash 写入速度（硬件限制），不是分区大小。

**隔离验证**：WiFi 任务因网络重传阻塞 30 秒时，快系统的 RC 积分和 RAM 封印不受影响（RAM 写 ~25µs）。v2.0.0 需要实现**降级检测**——当快系统实际周期 > 2ms 时产生 `STATE_CHANGE` 事件报告抖动，让 HTML 侧知道固件性能降级。

Level 2（S3 双核）待 C6 稳定后平移，届时用钉核纪律彻底消除单核抖动。钉核后慢系统的 NVS flush 不再被 WiFi 阻塞，但 RAM+NVS 双层设计仍然保留（NVS 写入速度瓶颈依旧）。

### 三平台前后兼容结构

EventSeal 已拆**存储后端抽象层**（`IEventStorage.h`），三个硬件平台共用全部核心逻辑，只有 flush 后端因平台而异：

| 层 | C6/S3 (Level 1/2) | 全志 V853 (Level 3) | mock (HTML) |
|---|---|---|---|
| **协议** `aicu_evt_record_t` | ✅ 共用 | ✅ 共用 | ✅ 共用 |
| **RAM fast path** `sealEvent()` | ✅ 共用（~25µs） | ✅ 共用（~25µs） | ✅ 共用 |
| **对账** `reconcile()` | ✅ 共用 | ✅ 共用 | ✅ 共用 |
| **存储后端** `IEventStorage*` | `NVSStorage`（Preferences）| `FileStorage`（ext4 文件，🔜）| `InMemoryStorage`（纯内存，🔜）|

全志 V853 跑 **Tina Linux 5.0**——存储是 ext4（16-32MB SPI NOR），不是 NVS。后端实现换 `FileStorage`（fopen/fwrite 批量写），EventSeal 核心代码一行不改。这就是"前后兼容"的含义：协议层、RAM fast path、对账逻辑全部跨平台共用，只有存储后端和硬件驱动层（ButtonManager/BuzzerManager/SensorManager）需要因平台替换。

### 公版 vs 专属：蜕皮模型

这是跨平台的**根本分层**——比 shared/vs c6/s3/linux/ 目录边界更本质：

**公版（Generic）= 必须先写的抽象**，面向所有未来平台，可能暂时过度设计，但不能没有：
- `IEventStorage.h`（预留 NVS / ext4 / 内存）
- `aicu_evt_record_t`（宪法级协议）
- `sealEvent → reconcile` 对账模型
- 公版**锁死契约**：接口签名 + 输入输出字段不变

**专属（Concrete）= 本级实现**，面向当前硬件 + 当前性能需求，可以在公版契约不变的前提下**蜕皮优化**：

| 公版契约 | Level 1 专属 | Level 3 专属 | 蜕皮信号 |
|---|---|---|---|
| `IEventStorage` | `NVSStorage`（Preferences 批量写）| `FileStorage`（fopen 批量写）| 平台迁移 |
| `thresholdDetect(source, raw) → {fired, intensity}` | RC 积分（带 expf，对齐宪法 LIF）| **施密特滞回**（零 expf，快 5x）| 真机实测 expf > 10% |
| `DeviceClock::deviceTs()` | `esp_timer_get_time()` | `clock_gettime()` | 平台迁移 |

**RC 积分蜕皮示例**（最重要）：
```
公版契约：thresholdDetect(source_id, raw_value) → {fired: bool, intensity: 0.0-1.0}
公版实现：RC 积分 v(t+dt) = v*exp(-dt/τ) + input*(1-exp(-dt/τ))  ← 有 expf，~5µs/tick
蜕皮 → Level 1 专属：施密特滞回 + peak hold                    ← 零 expf，~1µs/tick
✓ EventSeal / 协议 / HTML 侧零改动，只是内部实现换了
```

**绝对不能蜕皮的公版契约**：`specs/aicu_bus_protocol.h`（宪法）、`IEventStorage.h` 签名、`aicu_evt_record_t` 字段、`device_ts` 独立时钟。

> 完整模型 → `aicu-app-tomato/fw/README.md · 🧬 公版 vs 专属：蜕皮模型`
> 硬约束 → `CONSTRAINTS.md §三 · 固件仓的跨平台抽象纪律`

### 依赖注入模式（已验证，全绿）

所有 shared/ 层核心类用**依赖注入**——构造函数接受抽象接口指针，main.ino 创建平台实现并注入：

| shared/ 核心类 | 依赖抽象接口 | c6/ 平台实现 | full 平台实现 |
|---|---|---|---|
| EventSeal | `IEventStorage*` | NVSStorage（Preferences）| FileStorage（ext4 fwrite）|
| ConfigManager | `IConfigStorage*` | NVSConfigStorage（Preferences）| FileConfigStorage |
| DeviceClock | `ITimeProvider*` | ArduinoTimeProvider（micros()）| LinuxTimeProvider（clock_gettime）|
| RCIntegrator | `ISensor*[]` 数组 | 各传感器实现（PirSensor/ButtonSensor/...）| Linux 各驱动实现 |
| HttpEventsApi | （无依赖，纯 handler）| WebServer 路由在 main.ino 注册 | Linux socket handler |

**shared/ 层现在包含零平台专属 include**——2026-12-14 自检命令从 17 处真违规 → **零匹配全绿**。

### 3 条自检命令（固件仓写完必须跑）

```bash
# 1. shared/ 里有没有平台专属 include？（零匹配）
grep -r "Preferences\|Arduino\|WebServer\|esp32" shared/

# 2. shared/ include 平台 config.h？（零匹配）
grep -r "config\.h" shared/

# 3. 硬件模块有没有登记分级编号？
# 对比 c6/*.cpp 实现文件 vs ISensor.h kSourceTable[]
```

> 完整自检说明 + PowerShell 脚本 → `aicu-app-tomato/fw/doc/00-自检清单.md`（编号 00 = 入口文件）

### 硬件分级编号（通用化，按材质/功耗）

格式：`{前缀}-{大类}-{材质接口}-{序号}`，完整索引表在 `shared/ISensor.h` 的 `kSourceTable[]`：

| 编号 | 名称 | 材质/接口 | 功耗 | 协议 source |
|---|---|---|---|---|
| **S-PIR-D-01** | 人体红外 | DIGITAL_GPIO | LOW | PIR=0x03 |
| **S-BTN-D-01** | 按键 | DIGITAL_GPIO | NANOWATT | BUTTON=0x04 |
| **S-TOUCH-C-01** | 电容触摸 | CAPACITIVE | LOW | TOUCH=0x01 |
| **S-MIC-A-01** | 模拟麦克风 | ANALOG_ADC | MEDIUM | MIC=0x02 |
| **A-LED-W-01** | WS2812B RGB | WS2812 串行 | MEDIUM | — |
| **A-BZR-D-01** | PWM 蜂鸣器 | PWM | LOW | — |
| D-OLED-I-01 | OLED 显示屏 | I²C | LOW | — |

> 完整分级编号表（12 个）+ 可组合 IO 方案 → `aicu-app-tomato/fw/doc/pinout.md`

***

## 架构蓝图：从种子到场景

AICU-SS 的演进以"可验证的原语"为起点，逐步向高风险场景扩展。

| 阶段       | 形态                                                     | 当前状态                                         |
| :------- | :----------------------------------------------------- | :------------------------------------------- |
| **原语验证** | 独立的 RC 膜电位电路（已归档的 `aicu-app-watchdog` 中心率 > 140 则报警的判决逻辑） | ✅ Tarski 参考实现已验证 LIF 神经元在设备层的可行性             |
| **本地解耦 Level 1** | 单核 C6：时间片 + 优先级隔离，降级检测机制 | 🔶 `aicu-app-tomato/fw` v2.0.0 已完成；PC 模拟器 6 场景 + 45 断言全绿（含 SHA-256 KAT v1），待真机烧录验证 |
| **本地解耦 Level 2** | 双核 S3：钉核物理隔离，快系统调度抖动 < 10µs | ⚪ 待 C6 v2.0.0 稳定后平移 |
| **场景扩展** | 同一套封印协议迁移至导盲/无人驾驶等高价值场景                                | 🔶 `aicu-app-cane` 载具域已完成仿真闭环，硬件待上电        |

**演进逻辑**：先在 C6 单核上验证"通用固件协议 + 降级检测"的完整闭环，再平移至 S3 双核验证钉核纪律，最后将已验证的协议平移到医疗看护、辅助出行等高价值场景。**不追求一步到位的百亿级网络，只追求每一阶段的封印机制可被真机验证。**

原四阶段表格中"百亿级 SS 构成的广域智能网络""量子-经典-物理混合智能体"等长期愿景，保留在 doc/A01-AI具身设计路线-收敛版.md 中，不在主仓 README 开篇展开。

***

## 断言校准：文档里的数为什么会错

2026-12-16 做了一次逐条外部校准：拿本 README 与各子仓 README 里的关键技术断言，去撞芯片官方文档、公开实测论文与 git 官方文档。10 条抽查里抓出 **5 处明确错误、3 处仓内自相矛盾、1 处状态矛盾**。

这些错不是笔误，是四类不同的失效，各有各的制衡手段——先分清层次，再谈怎么防。

### 四类失效

| 层 | 失效方式 | 本次实例 | 制衡手段 |
| :--- | :--- | :--- | :--- |
| **概念层** | 把不同的物理量当成同一个词 | 「分辨率 1µs」→ 写成「精度 1-2µs」；「调度延迟」→ 写成「抖动」 | 概念词表 |
| **证据层** | 把规格书标称值当作本机可达到的值 | `esp_timer` 标称 1µs 分辨率，实际单次最小超时约 20µs；C6 上 `expf` 的「~5µs/tick」无任何实测出处 | 数字三标注 |
| **传播层** | 同一事实多处副本，改一处漏一处 | 断言数 45 与 47 并存于同一文件；DHT11（pinout）与 DHT22（README）分叉 | 唯一权威源 + 一致性检查 |
| **动机层** | 数字是为支撑结论而给的，不是为记录事实而测的 | 「钉核 → 抖动 1-2µs」是先有「要走 S3 路线」的结论，后有这个数 | 假设孵化期 |

**动机层最要命**。概念层能被词表纠正，证据层能被查档纠正，传播层能被脚本抓——动机层抓不到：它写的时候是诚实的（「我估计是 1-2µs」），三轮之后就被当作既定事实引用，再没人回去测。这类数一旦进入架构论证，动它等于动结论，于是谁都不动。

### 「永远」里缺的那些必要条件

原文写着「Core 1 永远不被 FreeRTOS 调度抢占」。错不在结论方向，在**必要条件没列全**：钉核只设 core affinity，同核上更高优先级的任务照样抢；中断还要单独 `bind` 到另一核才能不抢。三条同时成立才「近似不被抢占」。

由此得一条规律：**凡否定式断言（永远 / 绝不 / 不会），必须紧跟前提清单**。写「在 A + B + C 同时成立时近似 X」比写「永远 X」多几个字，但前者可验证；后者一旦某个前提不成立就是错的，而且错得没有痕迹——因为它看上去像结论，不像假设。

### 七条硬规则

**S1 数字三标注。** 任何性能数字必须能回答三问：**来源**（官方 / 实测 / 估算）、**条件**（芯片 / 内核 / 配置）、**口径**（均值 / p99 / 最坏）。答不全就写「未实测」。一个脱离内核配置的「< 100µs」没有意义——标准 Linux 最坏调度延迟实测可达 36.8ms，只有 PREEMPT_RT 才逼近 100µs 量级，而全志 Tina 默认**不是** PREEMPT_RT。

**S2 否定式断言带前提。** 见上一节。

**S3 唯一权威源。** 同一个数只在一处定义（`doc/00-口径台账.md`），其他处只放指针不复制值。代码有 `scripts/vendor_impl.ps1 -Command verify` 防跨仓漂移，数字必须有对等物——否则它比代码漂得更快，因为数字没有编译期报错。

**S4 数字一致性检查。** `scripts/check_numbers.py` 扫全仓，把正文里的断言数 / 场景数 / 器件型号 / 引脚号与台账比对，不一致即 fail，纳入提交前检查。人眼抓不住隔了 56 行的两个数字——读的时候在理解段落，不是在比对数值。

**S5 状态字段可校验。** 「已归档」必须伴随最后活动日期，由脚本比对 `git log -1`；归档仓禁止新增 doc。状态若是自由文本，就必然和实际活动脱钩。

**S6 假设孵化期。** 为支撑决策临时给出的数标 `[假设]`，并登记「谁、何时验证」。三轮之内未验证自动转**阻塞项**，不许再被当论据引用。

**S7 校准必须查外部。** 这是本次唯一奏效的手段：上面 5 处错误，内部复查十遍也抓不到——因为内部复查比的是「前后是否一致」，而错的是「和物理世界是否一致」。必须拿 datasheet、实测论文去撞。频度：每个 README 的关键断言每季度一次，产出校准记录，不合格项进 TASKS.md。

### 概念词表（最小集）

| 词 | 定义 | 常见误用 |
| :--- | :--- | :--- |
| 分辨率 resolution | 能表示的最小单位 | 被当成精度 |
| 精度 accuracy | 与真值的偏差 | — |
| 抖动 jitter | 周期的变化量 | 与延迟混用 |
| 延迟 latency | 从事件发生到响应的时间 | 调度延迟属此类，被写成「抖动」 |

行文格式：`值 [源:官方|实测|估算] [条件:芯片/内核/配置] [口径:均值|p99|max]`。正文里嫌长可用脚注，但三要素一个都不能少。

***

## 现阶段验证状态

AICU-SS 的 SS（硅基种子）物理范式——模拟 LIF 神经元（RC 膜电位）+ 可编程模拟突触——已在设备层被参考实现 Project Tarski（分立元件模拟 SNN）验证为可行且有用的原语（µJ/推理量级功耗、MNIST 仿真 \~85%、含硬件精确模拟器 / 训练链）。SS 因此从"设想"转为"被验证的原语"；AICU-SS 当前阶段的核心任务，是把这个已验证原语标准化、可复制、可认证。

> 验证边界：Tarski 为概念验证（PoC），端到端 MNIST 尚未在板测，精度来自模拟器而非 bench 实测。

逐项现状与推进方向以 TASKS.md §2 为准；论证细节见 doc/B32-reference-tarski.md 第 7 节。

***

## 公共实现层 `impl/`

`specs/` 放**标准**（`.h` 契约 + `kat/` 纯文本判据），`impl/` 放**实现**（`.c` + 最小可跑代码）。被两个以上 app 消费的固件代码上升到 `impl/`，子仓拿**复制件**，不拿引用——禁 symlink / submodule / 跨仓 `#include`（CONSTRAINTS §一.1）。

```powershell
.\tests\build.ps1                      # 母版单测（KAT 黄金向量）
.\scripts\vendor_impl.ps1 -Command sync    # 改了 impl/ 之后抄到各子仓
.\scripts\vendor_impl.ps1 -Command verify  # 母版漂移 / 抄本落后 / 抄本被改，全部报红
```

现有四个模块，按"两个以上 app 真实消费"作上升门槛，各自单测独立可跑：

| 模块 | 上升了什么 | 刻意没上升什么 | 状态 |
|---|---|---|---|
| `impl/crypto/sha256` | SHA-256 母版 | — | 12/12 KAT；cane、tomato 均在使用 |
| `impl/seal` | 链式哈希 + 锚点结构 + 后端契约 + 大端序列化器 | **记录 schema 与字节布局**（留在各 app，否则已落盘链失效） | 45/45；cane 已切换（逐字节等价对照过），tomato 挂起 |
| `impl/bus` | hex 编解码、指令 token 精确全等归一、事件→JSON | **任何线路编码**（帧格式 / JSON 解析器 / MAC / 状态机） | 47/47；尚无消费方 |
| `impl/transport` | 端口形状 `{ctx,send,recv}` + 写满助手 + 内存桩 | **泵与帧解析**（`cv_dock_pump_t` 属载具安全边界） | 22/22；尚无消费方 |

共 126 条断言。三条边界判据写在 `impl/README.md` §6–§8，每条都注明"为什么不在公共层"以及"什么时候该搬回来"。细节见 `impl/README.md`，流程见 `doc/B37-开发流程规约.md`。

***

## 项目构成

本组织包含以下核心仓库：

### 生态矩阵（`aicu-core/app/infra/ref` 前缀体系）

**依赖流向**：应用锚 (`aicu-app-*`) 提供场景与不对称代价 → 凝练为宪法判据（`specs/`）→ `cert-suite` 认证各域实现 → 基础设施 (`aicu-infra-*`) 对账落账 → 参考实现 (`aicu-ref-*`) 对拍验证。组织级开发计划见 doc/A02-组织开发计划与仓库关系.md。

| 系列        | 仓库                                                                         | 定位                                         | 进度                 |
| :-------- | :------------------------------------------------------------------------- | :----------------------------------------- | :----------------- |
| **宪法**    | [aicu-ss](https://gitee.com/aicu-ss/aicu-ss)（本仓）                           | specs/ 四件套 + impl/ 公共实现层 + 见证内核记录层 + cert-suite | —                  |
| **app**   | [aicu-app-watchdog](https://gitee.com/aicu-ss/aicu-app-watchdog)           | 医疗心率看护 · 第一应用锚 📦 已归档（2026-12-14）      | 📦 暂停只读，保留介绍 |
| **app**   | [aicu-app-cane](https://gitee.com/aicu-ss/aicu-app-cane)                   | 载具域 · 第二应用锚（`fw/` 固件仿真 · `sdk/` 支付 SDK · `docs/` 项目资料 · `doc/` 规约） | 🔶 推进中（SDK PC 雏形全绿 / 固件仿真闭环 / 场景库地图）|
| **app**   | [aicu-app-tomato](https://gitee.com/aicu-ss/aicu-app-tomato)               | 番茄灯 · 第三应用锚（`fw/` 固件+C6 通用固件 · `html/` 无硬件调试台） | 🔶 v2.0.0 重构中；**PC 模拟器 6 场景 + 47 断言全绿**；HTML 179/179；**多源融合决策定版**（source 枚举 0x20-0x2F 通信渠道）|
| **infra** | [aicu-infra-bizflow](https://gitee.com/aicu-ss/aicu-infra-bizflow)         | 云端对账服务                                     | ✅ 已稳定（已接入 v0.9）    |
| **infra** | [aicu-infra-sseed](https://gitee.com/aicu-ss/aicu-infra-sseed)             | 硬件/固件实现域                                   | 🔶 推进中             |
| **ref**   | [aicu-ref-tarski](https://gitee.com/aicu-ss/aicu-ref-tarski)               | LIF 神经元参考实现                                | ⚪ 未开始（骨架待补）        |
| **ref**   | [aicu-ref-cane-demo](https://gitee.com/aicu-ss/aicu-ref-cane-demo)         | 导盲车场景流通原型 · 动线可视化游戏化演示            | ✅ 原型已迁入（2026-12-14，从 cane-vehicle-game 拆分） |
| 机制        | [conversations](https://gitee.com/aicu-ss/conversations)                   | 对话知识归档                                     | —                  |

> **仓结构铁律（2026-12-15 立）**：一个 app 一个仓，**app 目录本身就是 git 根**。
> cane 与 tomato 原各拆 3 / 2 个独立仓，已合并为单一仓（重开初始提交，接受历史断代）。
> 仓内可再分 `fw/ sdk/ doc/ docs/ html/` 子目录，但**仓与仓之间仍零代码依赖**
> （禁 submodule / subtree / symlink / 跨仓 `#include`）。

### 面向行业的应用锚点

| 行业域     | 仓库                                                              | 价值定位        |
