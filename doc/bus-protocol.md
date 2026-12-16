# bus-protocol.md — AICU-SS 通用物理事件总线协议

> 📍 **本文件是所有固件↔业务层的开发合同**。只要实现这里三张表，你的设备就是 AICU-SS 兼容设备；你的 HTML 只要会发 SET_MODE、会解析 DISTURBANCE，就能驱动任何兼容固件。
>
> 📁 配套 C 头文件：`aicu-ss/specs/aicu_bus_protocol.h`
> 🔴 CONTROL（主仓 specs/，改 = 走修宪流程）

---

## 下行指令表（HTML → 固件）

| 指令 | 字段 | 说明 |
|---|---|---|
| **SET_MODE** | `mode`, `duration_sec`, `threshold` | 设置当前模式和阈值。`mode` 值固件不解释（如 `MODE_FOCUS=1` / `MODE_MEETING=2`），只存 NVS + 计时 + GPIO 输出 |
| **SET_THRESHOLD** | `source_id`, `threshold` | 单独调整某传感器阈值（覆盖 SET_MODE 的默认值） |
| **ARM** | — | 启用物理反射（GPIO 输出 + 阈值生效） |
| **DISARM** | — | 停用物理反射 |
| **PING** | — | 心跳，返回固件当前 `device_ts` |

## 上行事件表（固件 → HTML）

| 事件 | 字段 | 说明 |
|---|---|---|
| **DISTURBANCE** | `source`, `intensity`, `device_ts`, `sealed`, `hash` | 传感器越界。**已就地封印到 NVS**（`sealed: true`），`hash` 是链式锚点 |
| **STATE_CHANGE** | `from`, `to`, `device_ts` | 模式/状态切换（如 `focus→break`）。固件侧状态机内部事件，也封印 |
| **HEARTBEAT** | `device_ts` | 周期上报（默认 1Hz），用于对账锚点 |
| **SENSOR_READING** | `source`, `value`, `device_ts` | 原始读数（可选，低频率）。仅诊断用 |

事件格式：
```c
{ event, source, intensity, device_ts, sealed, hash[32] }
```

## 对账接口

```
GET /api/aicu/events?since=<device_ts>
→ { events: [...], sealed_count: N }
```

- HTML 重连后，用上次收到的最大 `device_ts` 作为 `since` 拉取断网期间的事件
- `sealed_count` 与本地记录数不一致时，触发 `reconcile.js` 补时间线
- 对账**只追加，不重算**——`reconcile.js` 不改 `efficiency.js` 的分档公式

---

## 硬约束（不可违背）

| 约束 | 说明 |
|---|---|
| 固件不实现业务逻辑 | 不允许在固件里写"25 分钟到了亮绿灯"这种业务判断。业务判断在 HTML 侧 |
| 固件不依赖 HTML 在线 | 断网时固件必须能独立完成计时、反射、封印 |
| 事件格式固定 | `{event, source, intensity, device_ts, sealed, hash}` 不变。新增渠道只扩 `source` 枚举，渠道分区见下节 |
| HTML 只读 `device_ts` | 不允许用 HTML 时间戳覆盖固件时间戳 |
| 对账只追加不重算 | `reconcile.js` 只补时间线，不改分档公式 |
| CMD_SET_THRESHOLD 只管硬件渠道 | 通信渠道（WiFi API / Cloud Push）的阈值加权在判决层内部完成，不走总线指令 |

---

## source 枚举扩展说明（渠道分区约定）

> 📚 配套教案：`knowledge/F-愿景与方法论/F27-渠道维度解耦.md`

### 渠道分区（高位区分类型，不冲突）

| 区间 | 含义 | 现有枚举值 |
|---|---|---|
| `0x01–0x0F` | 硬件渠道·基本（GPIO 直读 / 板载外设） | `SRC_TOUCH`、`SRC_MIC`、`SRC_PIR`、`SRC_BUTTON` |
| `0x10–0x1F` | 硬件渠道·扩展（BLE 传感器 / I²C / OneWire） | `SRC_GPIO_N`、`SRC_DHT`、`SRC_HRS`、`SRC_PLX` |
| `0x20–0x2F` | 通信渠道（WiFi HTTP / BLE 代理 / 云端下发） | `SRC_WIFI_API`、`SRC_BLE_PROXY`、`SRC_CLOUD_PUSH`、`SRC_CALIBRATION` |

### 同量纲异源：为什么 app 不区分、判决层要加权

同一物理量（如 `float 24.5 °C`）可同时来自不同渠道：

| 物理量 | 渠道 A（硬件） | 渠道 B（通信） |
|---|---|---|
| 温度 | `SRC_DHT`（DHT11 读室内 24°C；DHT11 只有整数精度，小数温度需换 DHT22/DS18B20） | `SRC_WIFI_API`（Open-Meteo 读室外 24.5°C） |
| 心率 | `SRC_HRS`（BLE PLX 实测 42 BPM） | —（WiFi 不会给心率） |
| 风速 | —（当前无硬件） | `SRC_WIFI_API`（Open-Meteo 读 3 m/s） |

**三条纪律**：

1. **app 不做 `source switch-case`** — HTML 侧只把 `source` 当数据头原样封印进见证链；判决层（`RCIntegrator` / `wd_physic`）不看 `source` 只看 `intensity` 值
2. **加权层按渠道加置信度权重** — 硬件渠道权重通常 1.0，通信渠道权重通常 0.7（可配置）；两渠道值一致时权重翻倍（双重确认）
3. **量纲语义匹配规则** — `SRC_WIFI_API` 来的温度 = 环境参照，不能直接替换 `SRC_PLX` 来的体温； watchdog 判决核里有专门的 `match_channel_to_metric()` 函数做这个匹配

### 扩展规则

- 加一个硬件传感器 = 加 `0x11-0x1F` 新值
- 加一个通信渠道 = 加 `0x20-0x2F` 新值
- 枚举值**不可复用**（废弃值永久保留，新渠道用新值）
- 扩枚举**不改**事件结构体、不改三张表、不改对账接口 —— 完全兼容

---

## 双通道接入（降低门槛）

**路径 A（有硬件）**：烧录 `aicu-app-tomato-fw` 的 bin，用 BLE 或 WiFi 连上，按三张表收发消息。
**路径 B（无硬件）**：不烧录，直接用 `tomato-html/core/mock-source.js`——协议相同、行为相同，只是事件由脚本产生。

**路径 B 与路径 A 的唯一区别是传输层。你的业务代码（`core/business-*.js`）不需要知道底层是真实 ESP32 还是 mock。**

### 无硬件 60 秒验证路径

```bash
cd aicu-app-tomato/html
node web/serve.js              # 启动调试台（零依赖）
# 浏览器打开 http://localhost:8080/
# → 选择 mock 通道 → 点"断开" → 等 10 秒（期间 mock 产生 5 个 DISTURBANCE）
# → 点"重连" → reconciliation 自动拉回
# 预期：时间线补入 5 条事件，A/B/C 分档更新，计时未中断
```

三个调试开关：
| 开关 | 作用 |
|---|---|
| `--offline` | 模拟断网，HTML 侧进入 offline 状态，但 session 计时继续 |
| `--inject N` | 模拟断网期间产生 N 个事件，重连后由 `reconcile.js` 拉回 |
| `--clock 60x` | 加速时钟 60 倍，25 分钟在 25 秒内跑完 |

---

## 最小实现路径

**固件侧**：只要你的设备能实现这三张表，它就是 AICU-SS 兼容设备。C 头文件在 `specs/aicu_bus_protocol.h`。

**HTML 侧**：复制 `tomato-html/core/mock-source.js` 作为传输层，写 `core/business-你的业务.js` 把业务语义翻译成总线指令。固件不改，换 HTML 就是换产品。
