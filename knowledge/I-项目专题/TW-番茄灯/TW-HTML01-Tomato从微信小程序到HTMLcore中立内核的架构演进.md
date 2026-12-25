# Tomato 从微信小程序到 HTML core 中立内核的架构演进

**学科**：软件工程 / 前端架构重构
**仓库/模块**：`aicu-app-tomato` / `HTML core`（番茄灯调试台中立内核）
**项目锚点**：`aicu-app-tomato/html/core/schema.js`、`aicu-app-tomato/html/core/mock-bus.js`
**先修**：无
**建议课时**：25–30 分钟

---

## 0. 你将学到

- 能解释什么是"契约中立内核"以及它为什么比微信小程序时代的页面耦合更稳定。
- 能分层描述 Tomato HTML 三层架构（基础层 / 业务层 / 认知层）并说出每层的模块职责。
- 能在项目源码中定位 core/schema.js 和 core/mock-bus.js，解释它们如何实现"多端同构"。
- 能说出"小程序 → HTML → 固件"这条数据通路在三层架构里的解耦点。

## 1. 先建立直觉

把原来的微信小程序想成一个**单房间厨房**：洗菜、切菜、炒菜、上菜全部挤在一个空间里，墙上钉死了微信的 `wx.*` API 挂钩。要换燃气灶（固件 v2.0.0），就得把整个厨房拆了重建。

现在的 core/ 架构是**开放厨房 + 中央吧台**：洗菜（基础层传感器数据契约）在左边，切菜炒菜（业务层会话状态机）在中间，摆盘上桌（认知层效率 ABC 分档）在右边。吧台是**契约**——洗菜的把菜按 schema 装盘，炒菜的只看盘不关心菜是哪来的（小程序 BLE / PC mock / ESP32 原生）。外壳（微信页面 / Web 浏览器）只是墙上的挂钩，想换就换。

**如果没有这个重构，项目会犯的错**：固件 v2.0.0 从"番茄钟写死在固件"换成"通用物理事件服务器"后，小程序会因为 `wx.*` 依赖 + 旧状态机无法适配新协议而彻底废掉，必须重写全部前端。

## 2. 核心概念

**概念 1：契约中立内核（Contract-Neutral Core）**
- 定义：业务逻辑层的代码**零**外部平台 API 引用（小程序的 `wx.*`、浏览器的 `document.*`、Node 的 `fs.*`），只通过注入的接口与外界对话。
- 单位：代码行数 / 依赖数量。理想状态 = 0 个平台专属 import。
- 数量级：tomato core/ 13 个 JS 文件，grep `wx\.` 零匹配。
- 常见误解："中立 = 不用任何 API"。实际上 core 仍然用 CommonJS 的 `require()` 和标准数据结构，只是不碰特定运行时的私有 API。

**概念 2：三层职责分层（Three-Layer Duty Split）**
- 定义：番茄 HTML 侧按**职责域**（而非技术栈）切三层——数据契约 / 会话业务 / 认知评价。与 cane 产品线的物理/判决/认知**行为分层**不同。
- 三层：
  ```
  🔵 基础层  schema.js · sensor-source.js · ble-source.js · mock-source.js · esp32-habit.js
  🟠 业务层  session-model.js · session-runtime.js · proc-model.js · witness-store.js · attribution.js
  🟣 认知层  efficiency.js · output.js · cognition.js · cloud.js
  ```
- 关键不变量：每一层**只向下依赖**。认知层可以读业务层的 session 数据，业务层可以读基础层的 sensor source，但基础层绝对不能反向 import 业务层。

**概念 3：统一 SensorSource 契约**
- 定义：所有传感器来源（小程序 BLE / PC mock / ESP32 原生 IO）都产出**同一 schema 的事件对象** `{source, t, duration_s, recover_s}`，经 core `recordBreak()` 唯一入口。
- 好处：上层业务代码不关心事件来自硬件还是模拟器——换接线不换代码。
- 锚点：`core/sensor-source.js` 头部注释。

## 3. 关键公式 / 协议帧 / 判据

**数据通路协议帧**（来自 core/schema.js）：

| 字段 | 类型 | 含义 | 单位 |
|---|---|---|---|
| source | enum | 触发源（BUTTON / TOUCH / PIR_ENTER / PIR_LEAVE） | — |
| t | number | 事件绝对时间戳 | ms |
| duration_s | number | 事件持续时长 | 秒 |
| recover_s | number | 恢复到正常状态的时长 | 秒 |

**见证链封印公式**（来自 core/witness-store.js，FNV-1a 哈希）：

```
chain_hash[i] = FNV1a_64( chain_hash[i-1] || seal_event(i).serialized )
```

- 作用：本地 append-only 防篡改。断网时事件照常封印落档，联网后后端可 verify() 链完整性。
- 注意：这是**本地防篡改**，不宣称密码学防伪造——对齐项目红线。

**算例**：假设初始锚点 `chain_hash[0] = FNV1a_64("seed") = 0xcbf29ce484222325`，事件 1 `seal_event(1)` 序列化后是 `[BUTTON, 1000ms, duration=0, recover=0]`，则 `chain_hash[1] = FNV1a_64(0xcbf29ce484222325 || "[BUTTON,1000,0,0]")`。

## 4. 项目里怎么用（锚点逐条）

**锚点 1：html/core/schema.js**
- 符号：`BREAK_SOURCE` 枚举、`normalizeBreakEvent()`
- 对应概念：统一 SensorSource 契约
- 为什么这么写：schema.js 定义了**所有 sensor source 必须遵守的输入输出格式**。`normalizeBreakEvent()` 把 BLE hex 帧、mock JS 对象、ESP32 log 行都转成统一的 `{source, t, duration_s, recover_s}`。上层 `recordBreak()` 只接受 normalize 后的对象——这就是"契约"。

**锚点 2：html/core/mock-bus.js**
- 符号：`createMockBus()`、`--clock` / `--inject` / `--offline` 参数
- 对应概念：多端同构 + 契约中立
- 为什么这么写：mock-bus 是**固件协议级模拟器**，不是假番茄钟。它按 `aicu_bus_protocol.h` 产出 `DISTURBANCE` / `HEARTBEAT` / `STATE_CHANGE` 事件，core 业务层完全不知道对面是真 ESP32 还是 mock。`--clock 60x` 把模拟器内部时间压缩，让 25 分钟番茄钟在浏览器里 25 秒跑完。

**锚点 3：html/core/witness-store.js**
- 符号：`seal()`、`verify()`、`clearHistory()`
- 对应概念：三层分层（业务层）+ 见证链
- 为什么这么写：业务层负责**确定性执行**——focus session 的生命周期、打断归因落档、断网缓存。`seal()` 在 `runtime.finish()` 时先封印再入镜像；`reset()` 只清工作态、**保留历史链**，用户明确点 `clearHistory()` 才真的删。这就是"本地优先"纪律。

## 5. 常见误区

**误以为**：core/ 中立 = 所有东西都抽到 core/ 里。
**实际上**：只有**业务逻辑和数据处理**进 core。`web/serve.js`（静态服务器）、`web/index.html`（DOM 渲染）是外壳，不进 core；`pc/proc-daemon.js`（PC 端进程守护）也是平台专属，不进 core。core 里只放跨运行时通用的东西。

**误以为**：mock-bus.js 是小程序 mock-source.js 的换名版本。
**实际上**：mock-bus 是**协议级模拟器**，产出的是固件上行事件（DISTURBANCE 等）；mock-source 是**业务级模拟器**，产出的是打断事件（{source, t, ...}）。两者一个模拟固件协议层，一个模拟硬件接线层，入口不同、schema 不同。

**误以为**：三层架构写完就不用动了。
**实际上**：L1 业务外移——番茄钟逻辑本来就在固件里，重构后移到 HTML 侧。未来 cane 载具 + 支付 SDK 的业务逻辑，也应该在各自 app 的 HTML 侧，而不是塞进 tomato core/。core 的中立性是**每个 app 自己守的线**，不是项目组织统一的 core 库。

## 6. 自测题

### 概念题

**Q1**：core/schema.js 里定义了 `BREAK_SOURCE` 枚举（BUTTON / TOUCH / PIR_ENTER / PIR_LEAVE），为什么不在这个枚举里加 `MIC_voice` 或 `MIC_noise`？

**Q2**：三层架构里，认知层（efficiency.js）能否 import 业务层的 session-runtime.js？业务层能否 import 认知层的 efficiency.js？为什么？

### 计算题

**Q3**：见证链 `chain_hash[0] = seed_anchor`，事件 1 序列化后字符串 S1，事件 2 序列化后 S2。写出 `chain_hash[2]` 的计算公式。如果有人把事件 1 的 duration 从 5 改成 3，链上哪几个 hash 会变？

**Q4**：mock-bus.js 支持 `--clock 60x` 加速。如果固件 `fastTask` 周期是 1ms，60x 加速后模拟器里的"1ms"实际对应墙钟多少时间？

### 回到代码定位题

**Q5**：打开 `html/core/schema.js`，找到 `normalizeBreakEvent()` 函数。它处理了几种输入格式？对每种格式，指出它从输入里提取了哪些字段。

### 参考答案

**Q1**：因为 MIC_voice / MIC_noise 属于**归因认知层**（🟣 认知），不是基础传感器层（🔵 基础）。基础层只负责"传感器触发了"，不管"为什么触发"。固件 v2.0.0 的 ESP32 裁剪层也不采这两个 source——它们在 HTML 认知层由客户端补充。

**Q2**：认知层可以读业务层的 session 数据（向下依赖，合法）。业务层**不能**反向 import 认知层——否则认知层改动会牵连业务层，三层边界就破了。

**Q3**：`chain_hash[2] = FNV1a_64(chain_hash[1] || S2)` = `FNV1a_64(FNV1a_64(chain_hash[0] || S1) || S2)`。如果事件 1 的 duration 被改了，S1 变 → chain_hash[1] 变 → chain_hash[2] 也变。**整条链从篡改点开始全部失效**。

**Q4**：固件 1ms × 60x 加速 = 模拟器内部 1ms 对应墙钟 ~16.7µs。25 分钟（1,500,000ms）内部时间 ÷ 60 = 25,000ms 墙钟 = 25 秒。

**Q5**：至少三种输入格式——BLE hex 帧（source 字节 + 时间戳 + 持续时长 + 恢复时长）、mock JS 对象（已经是 {source, t, ...} 格式直接透传）、ESP32 log 行（正则匹配提取）。每种格式最终都归一化成统一的四字段对象。

## 7. 延伸阅读

- 仓内文档：`doc/🟠-decision/03-sim测试规约.md`（模拟器方案）、主仓归档 `_archive/tomato-history/fw-doc-old/D61-小程序全新构架改造计划.md`
- 已有知识：`knowledge/I-项目专题/TM-番茄灯/TM-WIT01-本地优先与端侧见证链.md`
- 经典参考：Martin Fowler《重构》第 19 章（架构重构模式）、Eric Evans《领域驱动设计》（分层架构）
