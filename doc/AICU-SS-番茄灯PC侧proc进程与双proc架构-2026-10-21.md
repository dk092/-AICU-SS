# AICU-SS 番茄灯 · PC 侧 proc 进程与双 proc 架构设计

| 属性 | 内容 |
|------|------|
| 日期 | 2026-10-21 |
| 状态 | 设计定稿（用户拍板四项 + 术语裁定）；S-A+S-B+S-C+S-D(软件半) 已完成（2026-10-21，总基线 191/191）；S-D 硬件 bench 受组织约束阻塞（无本地固件仓 + 无硬件） |
| 归属 | 应用域④（番茄灯 thetomatolight / TheTomatoLight4Wechat 配套）· 设计层 |
| 上位 | `doc/AICU-SS-番茄灯归因前端与ESP32任务模型设计-2026-10-20.md`（§4 双输入通道 / §7 IO↔proc / §8.1 四角色 / §8.5 PC 铁律）；`conversations` 仓 M7 上下文包（PC web→ESP32 桥未决项由本文 S-B/S-D 承接） |
| 读者 | 作者（拍板）；协作者/AI（实现依据） |

---

## 1. 一句话

**PC 侧建「常驻 daemon + 每 proc 一个独立进程」的 proc 进程组，与 ESP32 侧 IO→proc 任务共用同一张版本化注册表与同一事件封套；传感器信号经「逻辑双读」同时进入两条独立流水线，各自封印、可同源对拍——PC 与 ESP32 双方认可同一套 proc。**

## 2. 拍板记录（2026-10-21，用户）

| # | 拍板项 | 决断 |
|---|--------|------|
| 1 | 术语 PID → **proc** | 原「IO→PID」改名「IO→proc」（理由见 §3） |
| 2 | proc 语义 | proc = IO 端口/硬件通道对应的**进程（任务）**，非传感器型号、非 OS 进程号（承接 2026-10-20 拍板 #2 语义，仅改名） |
| 3 | 标识符规范 | 逻辑 proc 一律 `proc_xxx`（PC 侧 `proc_xxx@pc`）；**OS 进程号一律显式 `os_pid`，禁用裸 pid** |
| 4 | 「同时读」路线 | **路线 1（逻辑双读）**：ESP32 为传感总线唯一物理读者，PC 经只读事件流消费；路线 2（物理双读）留硬件重绘 |
| 5 | PC 进程形态 | **child_process**——每逻辑 proc 一个真 OS 进程（ps/taskmgr 可见），「进程形式」最实 |
| 6 | daemon 位置 | TheTomatoLight4Wechat 仓 `pc/`（core 复用、不双轨；PC = 该产品的中间层，不新开域） |
| 7 | 落地方式 | 本文 + 小程序仓 TASKS 登记 M8；S-A~S-D 分阶段，提交须用户授权 |

## 3. 为什么改名（术语审稿结论）

「PID」有**两处硬冲突**，且都踩中本项目的两类读者：

1. **OS 进程号冲突**：软件背景读者看到 pid 即 Linux `ps` / Task Manager PID 列 / `kill`。且本次实现让冲突 **operational 化**——PC 侧真要 spawn 带 OS pid 的子进程，「proc_pir 崩了，pid 4821」这类句子会成为日常，逻辑 ID 与 OS 进程号当场打架。
2. **PID 控制器冲突**：硬件/自控背景读者看到「PIR → pid_a」会读成「PIR 进 PID 控制器」——在本项目（模拟前端、判决核、比较器）语境下这是对架构意图的**根本误读**。
3. **英文读者零自解释**：项目中英双语，`logical PID` 在 EN 行没有任何解释力。
4. **症状自证**：2026-10-20 拍板 #2 原需免责声明「非传感器型号」——**需要免责声明的术语就是没起好**。

**迁移注记**：所有文档/注释中的 `PID` / `pid_a~d` 已清扫为 `proc` / `proc_pir~led`（代码零标识符，改动仅文档 + 注释，`node tests/run_all.js` 95/95 回归零影响）。`conversations` 仓历史上下文包（M7 v1 等）保留 PID 原貌不动——历史存档，**以本文为迁移依据**。

## 4. 架构：路线 1 逻辑双读（翻译链）

```
传感器硬件 ──原生IO──> ESP32-C6（IO→proc 任务：去抖·阈值·映射 = 翻译）
                             │ 本地习惯日志 append-only 封印
                             │ 只读事件流（串口/WiFi/BLE notify）+ proc 面单
                             ▼
PC 中间层 pc/proc-daemon.js（常驻守护进程）
   ├─ transport 可插拔（serial/wifi/ble/mock-replay）
   ├─ proc 进程组：proc_pir@pc / proc_mic@pc / …（每 proc 一个 child_process）
   │     └─ 只校验·不翻译 → 每 proc 独立封印（见证链）→ WS/SSE 只读推送
   ▼
Web 前端 / 小程序（P0–P5 面板 · 同一 core 内核 · 只读已封印记录）
```

- **方言 → 普通话**：传感器原生电信号（含器件个体差异）由 ESP32 侧 IO→proc 任务归一化为 schema 事件；**映射表单一出处在 ESP32 侧**，PC 只校验不翻译（现有 `core/ble-source.js` 的宿主侧 `FRAME_MAP` 是 M5 过渡形态，S-A 起升格为版本化注册表）。
- **双方共识 = 版本化 proc 注册表**：`proc_pir ↔ PIR`、`proc_mic ↔ MIC`… 两张实现（ESP32 固件 / PC daemon）同一张表。**改表 = 契约升版**，禁任一侧静默编辑——否则漂移静默无感。
- **🔴 译者单点（路线 1 的明确边界）**：ESP32 翻译错了（去抖参数/阈值/映射），PC 原样继承，**双封印对拍抓不到**——对拍只覆盖传输层（丢包、seq 断链、时间戳异常）。故路线 1 = **语义级同时读**；**信号级独立读 = 路线 2**（传感器节点引第二路独立接口给 PC），需动 §8.5 铁律与数据通路 A/B 拍板，走「草案→三域≥两域→升 specs」，排在硬件 SS 化重绘（H2–H5）。
- **铁律合规**：PC 只读不写传感线（§8.5，读的是 ESP32 暴露的流而非传感线）；先封印后上总线（S1，每 proc 独立封印）；同源对拍（PC 侧封印 vs ESP32 侧本地日志，双封印互校）。

## 5. proc 抽象（软硬关系，读写对称）

**一个 proc = 一条硬件通道（端点）+ 一个独立处理进程。** 这是 PC 与 ESP32 双方认可它的原因：

| 侧 | 读向（感知/消费） | 写向（执行） | 混合型 |
|---|---|---|---|
| ESP32 | proc_pir / proc_mic / proc_touch / proc_button | proc_led（勿扰灯） | — |
| PC | proc_pir@pc / proc_mic@pc（订阅只读事件流） | proc_led@pc / proc_scene@pc（**确定性执行**——§8.1「确定性执行留在 PC/手机」的落点：断网本我照常） | proc_focus_actor（读会话态 → 控灯） |

「可编程可控制硬件」在 proc 模型下的准确含义——**三可**：
- **通道可插拔**：换硬件只换通道接线，上层（归因/效率/认知）不动（契约中立，同 SensorSource 哲学）
- **逻辑可编排**：at 预约任务、优先级、进程亲和性
- **调度可配置**：ESP32 单/双核 + DVFS ↔ PC 进程优先级 + 空闲挂起（衔接算电协同）

**红线**：PC 侧 proc 的控制只准走**既有下行契约**（`start/stop`、`onFocusStart`、`onSessionEnd` 经 BLE 控制特征值写 / 串口 / WiFi 下发），**禁绕过 ESP32 直连传感线**。PC 本机直连外设（如桌面 USB 灯）不违宪（PC 自己的总线），但属产品决策，须用户另行点头。

## 6. PC 侧设计（pc/proc-daemon.js）

### 6.1 组成
- **transport 层（可插拔）**：`serial`（USB-CDC）/ `wifi`（TCP·UDP 客户端）/ `ble`（经桥）/ `mock-replay`（录制流或 LCG 重放，**默认**——零硬件验证全链路）。真实硬件只换 transport，上层不动。
- **proc 进程组**：每逻辑 proc 一个 `child_process`；崩溃自动重启（指数退避）；`os_pid` 落日志。
- **本地 WS/SSE 服务**：前端只读订阅；无 daemon 时 web 回落本地模拟（双通道精神）。
- **每 proc 独立封印**：收流 → `normalizeProcEvent` 防御校验 → 进该 proc 的见证链（复用 `core/witness-store.js`，append-only + 链式哈希）→ 才推送前端。

### 6.2 统一事件封套（双方认可的唯一 wire 契约）

```
{ proc_id, seq, source, t, duration_s, recover_s, ts_device, trust }
```

| 字段 | 语义 |
|---|---|
| `proc_id` | 逻辑 proc 标识（注册表白名单；防御自由文本污染） |
| `seq` | ESP32 侧单调递增——PC 侧查丢包/乱序（对拍的传输层抓手） |
| `source` | ∈ `schema.BREAK_SOURCES`（PIR_ENTER/PIR_LEAVE/MIC_VOICE/MIC_NOISE/TOUCH/BUTTON） |
| `t / duration_s / recover_s` | 同 M7 schema 语义 |
| `ts_device` | ESP32 设备时钟（对齐 C4 时钟可信度） |
| `trust` | 时间可信度章（未校时/偏差超阈/距校时超窗 → STALE，复用 C4 三判据） |

### 6.3 三层进程映射（术语防混）

| 层 | ESP32 侧 | PC 侧 |
|---|---|---|
| 逻辑 proc（契约层，稳定） | proc_pir | proc_pir@pc |
| 物理进程（OS 层） | FreeRTOS 任务句柄（`xTaskCreatePinnedToCore` 钉核） | child_process，`os_pid` 显式落日志 |
| 通道（端点层） | GPIO/ADC/I2C | 串口/WiFi/BLE/WS |

### 6.4 线协议（NDJSON 字节流）与固件发流参考（S-D 软件半完成）

> 状态：PC 侧解码器 `createStreamTransport`（NDJSON）已实现并单测（test_proc_daemon group J，53/53 全绿）；**固件侧发流 + 真硬件 bench 待做**——`thetomatolight` 固件仓本地无副本（云端 `/workspace/` 浅克隆）且无硬件，按组织约束不在此仓改固件。下列为双方认可的**线协议契约 + 固件发流参考**，固件团队依此落地即可对接已验证的 PC 解码器。

**字节级线协议（串口 / WiFi / BLE 同一套）**

- 一帧 = 一个封套 JSON + 行结束符 `\n`（NDJSON / 换行分隔 JSON）。
- 固件侧发流：`Serial.println(JSON.stringify(env))` 等价 `JSON.stringify(env) + "\n"`。
- PC 侧解码：`createStreamTransport` 累积字节缓冲、按 `\n` 切分、逐行 `JSON.parse` → `normalizeProcEvent`（坏帧丢弃并记日志，不污染归因）；`reader` 契约 `() => Promise<Buffer|string|null>`，`null` = EOF。
- 选 NDJSON 而非二进制帧的理由：人可调试（串口监视器直接看）、对传输分片天然鲁棒（任意字节边界切割都能重组）、PC 端无状态机；代价是体积略大，番茄灯事件量级（每分钟数个）可忽略。
- **铁律**：PC 只读这条封套通道（§8.5）；固件不得在同一通道混入非封套文本，否则被当坏帧丢弃。

**固件发流参考（Arduino / ESP32，落 thetomatolight 仓）**

```cpp
// thetomatolight 固件：把 IO→proc 任务产出的封套按 NDJSON 发往 PC（串口/WiFi/BLE 同一接口）
#include <ArduinoJson.h>

// 与 PC 侧 PROC_REGISTRY / BREAK_SOURCES 同形（改表=契约升版，禁止静默编辑）
enum ProcId { PROC_PIR, PROC_MIC, PROC_TOUCH, PROC_BUTTON /*, PROC_LED 仅下行 */ };
const char* PROC_NAME[] = { "proc_pir", "proc_mic", "proc_touch", "proc_button" };
const char* SOURCE[]     = { "PIR_ENTER", "MIC_VOICE", "TOUCH", "BUTTON" }; // ∈ BREAK_SOURCES

// 写目标：串口 = Serial；WiFi = WiFiClient.print；BLE = pCharacteristic->setValue+notify
void emitEnvelope(ProcId pid, uint32_t seq, uint8_t srcIdx, uint32_t t_ms,
                  uint16_t dur_s, int16_t rec_s, uint32_t ts_device, const char* trust) {
  StaticJsonDocument<192> doc;
  doc["proc_id"]   = PROC_NAME[pid];
  doc["seq"]       = seq;
  doc["source"]    = SOURCE[srcIdx];
  doc["t"]         = t_ms;
  doc["duration_s"]= dur_s;
  doc["recover_s"] = (rec_s < 0) ? nullptr : rec_s;   // null = 未恢复
  doc["ts_device"] = ts_device;
  doc["trust"]     = trust;                            // "trusted" | "stale" | "unknown"
  // 序列化 + 行结束符（PC 侧按 '\n' 切帧）
  serializeJson(doc, Serial);   // WiFi: WiFiClient.println 自带 '\n'；BLE: 末尾显式补 '\n'
  Serial.print('\n');
}

// IO→proc 任务（去抖/阈值/映射在 ESP32 侧，PC 不翻译——译者单点边界见 §4）
void procPirTask(void* pv) {
  uint32_t seq = 0;
  for (;;) {
    if (digitalRead(PIR_PIN)) {                       // 上升沿 = 有人进入
      emitEnvelope(PROC_PIR, ++seq, 0, millis(), 0, -1, nowMs(), clockTrust());
      vTaskDelay(pdMS_TO_TICKS(2000));                // 去抖窗口
    }
    vTaskDelay(pdMS_TO_TICKS(50));
  }
}
```

**PC 侧对接（已就绪，待硬件）**：`createProcDaemon({ transportName: 'serial'|'wifi'|'ble', reader })`，`reader` 把字节源（serialport 的 `'data'` / socket / BLE notify）原样喂入即可；双封印对拍、崩溃重启、SSE 推送全部复用 S-A/S-B 既有能力。

## 7. 实施阶段

| 阶段 | 内容 | 依赖 | 验收标准 |
|---|---|---|---|
| S-A 契约层 | `core/proc-model.js`（注册表 + 封套 + `normalizeProcEvent` 防御 + proc 生命周期 start/stop/at）；`core/esp32-habit.js` 封套化（兼容旧 schema，`proc_id` 缺省派生）；`tests/test_proc_model.js` | 无硬件 | 单测全绿；封套校验 / proc_id 白名单 / 双消费同源对拍 / at 预约 |
| S-B PC 进程 | `pc/proc-daemon.js`（mock-replay transport + 每 proc child_process + 独立封印 + SSE 服务）；`pc/proc-worker.js`（真实封印子进程）；`tests/test_proc_daemon.js`（40/40） | S-A | ✅ **完成（2026-10-21，176/176 全绿）**：起 daemon → 双流水线消费同一流（双 daemon 同源流等价 + 内部 A/B 双封印对拍）→ 双封印对拍一致 → 崩溃重启 os_pid 变更+流续接+缓冲补发无丢失 → 杀 daemon 无泄漏无僵尸 |
| S-C 前端 | `web/daemon-client.js`（浏览器客户端：轮询 /status + 订阅 /events，无客户端回落本地模拟）+ `web/app.js` P5 升级为「PC proc 进程面板」（连 daemon；显示每 proc 运行态/事件数/封印态/os_pid；无 daemon 回落本地模拟）；`test_web_glue` 扩 W7/W8 | S-B | ✅ **完成（2026-10-21，180/180 全绿）**：W7 注入假 daemon 客户端连接后渲染每 proc 进程态（运行/事件/封印/os_pid 含 proc_led 执行端点）/ 断开回落；W8 无客户端回落本地 ESP32 习惯模拟（focus_start + 手动注入持续4s）保旧 P5 能力 |
| S-D 硬件 bench | thetomatolight 固件按封套发流；transport 换串口/WiFi 实测 | 硬件 + 固件 | 🔶 **软件半完成（2026-10-21，191/191 全绿）**：`createStreamTransport`（NDJSON 字节流解码，串口/WiFi/BLE 同一套）+ 线协议契约 + 固件发流参考（§6.4）；test_proc_daemon group J（分片重组/坏帧丢弃/EOF/reader 抛错退避重试/逐字节喂入/缺 reader 抛错）。**硬件 bench 阻塞**：`thetomatolight` 固件仓本地无副本（云端浅克隆）+ 无硬件，按组织约束不在此仓改固件；待硬件到手 + 固件按 §6.4 落地后跑 bench 清单（延迟/丢包重连/双封印对拍一致率/trust 章行为） |

**回灌纪律**：S-A/S-B 新增 `.js`/测试须同提交更新 TASKS.md 与 README（组织纪律 §4.4）；`core/` 继续守零 `wx.*`（S8 静态检查）。

## 8. 与既有文档的衔接

- 主仓《番茄灯归因前端与ESP32任务模型设计》§7（IO↔proc）为上位，本文是其 PC 侧展开；§8.5 PC 铁律不变。
- M7 上下文包未决项「PC web → ESP32 串口/WiFi 桥实做」由本文 S-B/S-D 正式承接（从「未决待办」升级为「有设计有阶段」）。
- 小程序仓 TASKS.md 登记 **M8（PC 侧 proc 进程）**；M5（真 BLE 链路）保持契约占位不变，S-D 与其共享硬件 bench。
- `conversations` 历史包保留 PID 原貌（历史存档），迁移以本文 §3 注记为准。

---

*Licensed under the Apache License, Version 2.0*
