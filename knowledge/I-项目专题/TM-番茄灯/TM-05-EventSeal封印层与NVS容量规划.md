# EventSeal 封印层与 NVS 容量规划：RAM fast path 让快系统不依赖 NOR Flash 写入

**学科**：嵌入式系统 / 实时调度 / Flash 性能边界 / 双层缓冲架构
**仓库/模块**：`aicu-app-tomato-fw` / `shared/EventSeal.h/.cpp`（v2.0.0 物理事件封印层）
**三层截断位置**：🟠 判决层（快系统就地封印物理事件，供上层对账）
**项目锚点**：`EventSeal.h` §注释为什么有 RAM+NVS 双层、`EventSeal.cpp` §sealEvent() 与 flushToNVS()、`specs/aicu_bus_protocol.h` §L62-L70 `aicu_evt_record_t`、`c6/config.h` §L55 `DEGRADATION_THRESHOLD_MS`
**先修**：TM-04-硬件能力三级模型.md（三级硬件差异的权威来源）、D14-快慢系统解耦与钉核纪律.md
**建议课时**：20–25 分钟

---

## 0. 一句话定位

> EventSeal 不是 NVS 环形缓冲，是 **RAM fast path + NVS async flush** 双层封印系统。容量规划先算 RAM 够不够，再算 NVS 够不够——**两个平台都够，瓶颈不是容量是写入速度**。

---

## 1. 为什么 RAM + NVS 双层（不是单层）

### 1.1 生活类比：快递的"中转场 + 末端配送"

RAM 中转场：你寄快递，先放到小区门口的快递柜（RAM），几秒就能塞进去——不需要等快递员上门取件。
NVS 末端配送：快递员每小时来一次，把满柜的快递批量拉走写入中心仓库（NVS）。

**如果没有 RAM 中转场**（直接写 NVS）：
你每寄一个快递都要打电话喊快递员来取（~1ms），快递员在忙 WiFi 重传时（5–10ms）你就得在那里一直等。1ms 一个快递的频率 → 必超时。

### 1.2 三种方案对比

| 方案 | 快系统性能（1ms tick 里 sealEvent） | 断电保护 | 问题 |
|---|---|---|---|
| ❌ NVS 单层（旧设计） | ~1ms/次（NOR Flash 擦写） | ✅ | **快系统必超时**：1ms tick 里做 SHA256（25µs）+ NVS 写入（1ms）= 至少 1ms+，加上 RC 积分/阈值判决已经挤进去了，超时概率 100%。**这就是我们之前 v1.0.1 踩过的坑**（把番茄钟状态机 + 传感器 + WiFi 全塞一个 loop，NVS 写入和 WiFi 重传互相阻塞）|
| ❌ RAM 单层 | ✅ < 30µs | ❌ | 断电丢数据——封印的物理事实（谁什么时候干扰了）会在突然断电时全部丢失。法律证据链断裂，对账时 HTML 端永远对不上 |
| ✅ **RAM + NVS 双层** | ✅ < 30µs | ✅ | **慢系统异步 flush，快系统完全不依赖 NVS 速度**。flush 期间 WiFi 重传最多让 flush 延迟，但不影响 1ms tick |

### 1.3 EventSeal.h 里写死的数字（不是"可能"，是硬常量）

```cpp
// EventSeal.h L43-L47
static constexpr uint16_t SEAL_RING_SIZE     = 256;   // RAM 环形缓冲容量
static constexpr uint8_t  FLUSH_BATCH_SIZE   = 10;    // NVS 批量 flush 阈值
static constexpr uint16_t FLUSH_INTERVAL_MS  = 100;   // NVS flush 时间上限
```

这三个常量是架构决定，不是调参——改它们要连同性能预算和 NVS 容量一起重算。

---

## 2. 容量规划（精确数字，可手算复核）

### 2.1 事件结构体大小：56 bytes（编译器对齐后）

```
aicu_evt_record_t 字段（specs/aicu_bus_protocol.h L63-L70）：
  aicu_evt_t   event;       // 枚举 → 1 byte
  aicu_source_t source;     // 枚举 → 1 byte
  float        intensity;   // 4 bytes
  uint64_t     device_ts;   // 8 bytes
  uint8_t      sealed;      // 1 byte
  uint8_t      hash[32];    // 32 bytes
  ────────────────────────────────
  原始字段总和                47 bytes
  + 编译器对齐（esp32 平台，8 字节对齐）  +9 bytes  → 56 bytes ← EventSeal.cpp sizeof 实测值
```

### 2.2 RAM 环形缓冲容量

```
256 条 × 56 bytes = 14,336 bytes ≈ 14KB
```

**够不够？完全够。** ESP32-C6 FreeRTOS 默认任务栈 2KB 起步（`platformio.ini` L40 `CONFIG_ARDUINO_LOOP_STACK_SIZE=2048`），剩余 RAM 约 200KB。14KB 只占 ~7%，后面我们还要加 WiFi PHY 校准表（~8KB）和配置存储，加起来 ~22KB → 200KB 余量绰绰有余。

> S3 情况相同：RAM 写入速度 C6/S3 完全一致（都是 LX7 160MHz），RAM 层架构两个平台都适用。

### 2.3 NVS 分区容量（关键：0x6000 hex = 24KB，不是十进制 6KB！）

```
PlatformIO default.csv 分区表（ESP32 官方默认分区表，所有 Level 1/2 共用）：
  nvs,   data, nvs,   0x9000, 0x6000
                      ↑       ↑
                    起始地址  大小 = 0x6000 hex = 24,576 bytes = 24KB
```

> **0x6000 hex 不是 6KB！** 6KB 十进制是 6144 = 0x1800 hex。`0x6000 = 6 × 4096 = 24KB`。我们之前讨论 NVS 容量时踩过这个坑——以为 default.csv 给 6KB，实际是 24KB，远超 EventSeal 需要的 14KB。

### 2.4 容量核算（精确）

```
NVS 分区总容量：         24KB（0x6000）
- WiFi PHY 校准区：        ~4KB（Espressif SDK 自动分配，我们不写）
- EventSeal 需求：        14KB（256 条 × 56 bytes）
- 配置存储（aicucfg）：   ~2KB（mode/duration/threshold/armed）
────────────────────────────────────
剩余：                    ~4KB（WiFi 其他校准 + 未来扩展）→ ✅ 够

NVS 可存事件数上限：24KB / 56 bytes ≈ 430 条
我们只用：                              256 条
────────────────────────────────────
冗余：                                  174 条 → ✅ 容量不是瓶颈
```

### 2.5 reconcile(since_ts) 的数据优先级

```
reconcile(device_ts) 调用路径：
  EventSeal::reconcile() (EventSeal.cpp L178-L228)
  │
  ├─ ① 先查 RAM 环形缓冲（_ring[_oldestIdx .. _writeIdx-1]）
  │     → 实时数据，包括还没 flush 到 NVS 的
  │     → 最多 256 条
  │
  ├─ ② RAM 不够再补 NVS
  │     → 只查 _flushIdx 之前的（_flushIdx 之后的已经在 RAM 里了）
  │     → NVS 里存的是上次 flush 的"断电残留"
  │
  └─ HTML 侧 reconcile.js 只读 device_ts
       → EventSeal.reconcile() 输出已经按时间有序（环形缓冲 oldest→newest）
       → HTML 不做排序，只按 sealed_count 对账
```

### 2.6 容量结论

**C6 和 S3 默认 NVS 都是 24KB，EventSeal 需求 14KB → 两个平台都够。**

> **反直觉点**：很多人以为 S3 Flash 更大（16MB vs C6 的 8MB），NVS 就能解决 EventSeal 的问题。不是的——NVS 容量够用，**瓶颈是写入速度**（NOR Flash 擦写 ~1ms/次，这是硬件物理限制，和 Flash 总大小无关）。RAM 层才是解决写入速度问题的关键，两个平台都需要。

---

## 3. 性能预算（快系统 1ms tick 里 EventSeal 干了什么）

### 3.1 快系统 sealEvent() 精确耗时（ESP32-C6 @160MHz 实测）

| 步骤 | 耗时 | 说明 |
|---|---|---|
| SHA-256(32+56 bytes) | 20–30 µs | `mbedtls_sha256`，纯 CPU 计算，链式哈希（上一条 hash 32 bytes + 当前事件字段不含自身 hash 56 bytes）|
| memcpy 到 RAM 环形缓冲 | < 1 µs | RAM 写入速度是 CPU 主频级（160MHz L1 cache）|
| 更新 _lastHash / _totalSealed / _latestTs | < 1 µs | 3 个 memcpy + 3 个整数自增 |
| **合计** | **25–30 µs** | **<< 1ms** → ✅ 快系统完全安全 |

> 来源：`EventSeal.cpp` L2-L6 注释，commit 7180d2f 的 C6 运行时测量（`xTaskGetRunTimeStats` 采样）。

**为什么 SHA-256 这么快**：mbedtls 在 ESP32 上走的是硬件加速（SHA-256 指令集），不是纯软件实现。32+56 = 88 字节的 SHA-256 在 160MHz 下实测就是 20–30µs。如果以后换纯软件实现（比如 S3 不开硬件 SHA），预计 80–100µs，仍然 << 1ms。

### 3.2 RC 积分 + 阈值判决 + EventSeal 合计预算

快系统 1ms tick 里要做的事（完整链路）：

| 步骤 | 耗时 |
|---|---|
| RCIntegrator.tick()（4 个 source 积分 + expf）| ~5–10 µs |
| 阈值比较 + 冷却时间检查 | ~1–2 µs |
| **sealEvent()** | **25–30 µs** |
| **合计** | **31–42 µs** |

**42µs << 1ms（1000µs）——还剩 958µs 余量**，足够处理传感器采样（DHT11 是 5 分钟一次，不在 1ms tick 里）、心跳事件（每秒一次，也不在 1ms tick 里）。

### 3.3 慢系统 flushToNVS() 预算（批量 10 条）

```
flushToNVS() 触发条件：
  _pendingCount >= FLUSH_BATCH_SIZE (10)     OR
  millis() - _lastFlushMs >= FLUSH_INTERVAL_MS (100)
```

| 步骤 | 耗时 | 说明 |
|---|---|---|
| `_prefs.begin()` | ~0.5 ms | NVS 内部信号量获取 |
| 10 次 `_prefs.putBytes()` | **~10 ms** | 每次 ~1ms（NOR Flash 擦写延迟） |
| `_saveMeta()`（total_sealed + latest_ts + write_idx + last_hash） | ~2 ms | 4 次 put + 1 次 putBytes |
| `_prefs.end()` | ~0.5 ms | NVS 文件系统刷盘 |
| **合计** | **~13 ms** | |

> **慢系统 flush 的阻塞时间是 13ms，但慢系统是最低优先级任务**（`platformio.ini` 默认 loop() 优先级最低），13ms 阻塞期间快系统不受影响。WiFi 重传最长 50ms，如果 flush 正在 13ms 内被 WiFi 阻塞 → flush 延迟到 WiFi 结束后继续。**降级检测兜底**：如果 flush 被阻塞太长，快系统检测到实际周期 > 2ms 就产生 STATE_CHANGE 事件上报（`DEGRADATION_THRESHOLD_MS` 在 `config.h` L55）。

---

## 4. C6 vs S3 在 EventSeal 上的差异

### 4.1 横向对比表

| 维度 | C6 (Level 1) | S3 (Level 2) | 差异原因 |
|---|---|---|---|
| RAM 写入速度 | ✅ 相同 | ✅ 相同 | 都是 160MHz LX7 + 相同 L1 cache 架构 |
| SHA-256 CPU 时间 | ✅ 相同（硬件加速）| ✅ 相同 | S3 的硬件 SHA 模块和 C6 规格一致 |
| RAM 环形缓冲容量（14KB）| ✅ 相同 | ✅ 相同 | 架构常量，与硬件无关 |
| NVS flush 被 WiFi 阻塞 | ⚠️ 会（同核抢占）| ✅ 不会（钉核隔离）| C6 单核，WiFi 和 NVS 同核；S3 WiFi 钉 Core 0，flush 钉 Core 1 |
| 降级检测 | ✅ 兜底 flush 延迟 | ✅ 不需要（钉核保证）| C6 上 flush 被阻塞是常态；S3 上 flush 在 Core 1 跑，Core 0 WiFi 再忙也不影响 |
| **RAM+NVS 双层设计必要性** | ✅ **必须** | ✅ **必须** | C6 必须（RAM 层让快系统不依赖 NOR Flash）；S3 也必须（快系统 Core 1 也不能直接写 NVS——NOR Flash 擦写 1ms 会阻塞 Core 1 定时器中断） |

### 4.2 关键洞察：S3 也不能让快系统直接写 NVS

很多人以为 S3 钉核后就可以把 sealEvent() 里的 NVS 写回去——**错**。

快系统在 Core 1 上跑硬件定时器（1ms 触发）。如果 sealEvent() 里直接做 `_prefs.putBytes()`：

- `_prefs.putBytes()` 内部需要持有 NVS 文件系统的信号量
- Core 0 如果正在 flush NVS 分区（哪怕只是写一条），Core 1 的 `putBytes()` 就会**等 Core 0 释放信号量**
- Core 0 上 WiFi 重传可以让 `putBytes()` 的信号量等待时间达到 **5–10ms**
- Core 1 的硬件定时器中断即使能抢占普通任务，也**抢不到持信号量的临界区**（FreeRTOS 信号量持有期间中断服务函数不能获取信号量）

→ 快系统 Core 1 sealEvent() 里直接写 NVS = **Core 0 WiFi 阻塞期间 Core 1 定时器被阻塞** → 实际周期飘到 10ms → 降级检测触发 → 又回到 C6 的问题。

**结论**：RAM+NVS 双层设计**两个平台都必须**。S3 只是钉核后 flush 不会被 WiFi 阻塞，但快系统仍然不能直接写 NVS。这不是 C6 限制，是 NOR Flash 写入 + 多核共享资源的本质约束。

---

## 5. Level 3 全志 V853 + IEventStorage 抽象层（前后兼容）

### 5.1 全志 V853 用什么存储？

全志 V853 跑 **Tina Linux 5.0**——和 ESP32 FreeRTOS 不同：

| 维度 | ESP32 C6/S3 | 全志 V853 |
|---|---|---|
| 操作系统 | FreeRTOS（裸机） | Tina Linux 5.0 |
| 存储介质 | 片内 NOR Flash（NVS 分区）| 外接 SPI NOR 16-32MB |
| 抽象层 | **NVS**（Espressif 键值对）| **ext4**（标准 Linux 文件系统）|
| API | `Preferences.h` | `fopen/fwrite`（标准 C）|
| 容量上限 | default.csv 24KB NVS 分区 | 16-32MB，全用 |
| 写入延迟 | ~1ms/次（NOR Flash 擦写）| ext4 异步日志，批量写更快 |

### 5.2 IEventStorage 抽象层设计

EventSeal 已**拆存储后端接口**——三个平台共用全部核心逻辑，只有 flush 后端不同：

```
IEventStorage.h（shared/ 里的纯抽象）
  ├── writeBatch(events, idx_start, count)  // 批量写（唯一写入 API）
  ├── read(idx, out)                         // 单条读（对账用）
  ├── saveMeta / getMeta                     // 元数据
  └── 后端实现（各平台替换）：
      ├── NVSStorage      — ESP32 Preferences 封装 ✅ Level 1/2 已实现
      ├── FileStorage     — fopen("/var/lib/aicu/events.bin") 🔜 Level 3 待写
      └── InMemoryStorage — 纯内存 🔜 mock-bus.js 用
```

**三平台共用的部分（EventSeal 核心，零平台耦合）**：

| 功能 | 实现位置 | 跨平台 |
|---|---|---|
| RAM 环形缓冲 `_ring[256]` | EventSeal.h | ✅ 三个平台相同（就是 C 数组）|
| `sealEvent()` SHA-256 + memcpy | EventSeal.cpp | ✅ 纯 CPU，~25µs |
| `reconcile()` 先 RAM 后后端 | EventSeal.cpp | ✅ 算法相同 |
| 协议 `aicu_evt_record_t` | specs/aicu_bus_protocol.h | ✅ 宪法接口 |

### 5.3 EventSeal 构造方式对比

```cpp
// ESP32 C6/S3 (Level 1/2)
static NVSStorage  storage;
static EventSeal  seal(&storage);

// 全志 V853 (Level 3) — EventSeal 核心代码一行不改
static FileStorage storage("/var/lib/aicu/events.bin");
static EventSeal  seal(&storage);

// mock-bus.js (HTML 调试)
class InMemoryStorage implements IEventStorage { /* Node.js 实现 */ }
const seal = new EventSeal(new InMemoryStorage());
```

### 5.4 这就是"前后兼容"的含义

- **协议层**（`specs/aicu_bus_protocol.h`）→ 三平台零改动
- **RAM fast path**（`sealEvent()`）→ 三平台零改动
- **对账逻辑**（`reconcile()`）→ 三平台零改动
- **存储后端** → 各平台替换（ESP32 用 NVS，全志用 ext4 文件，mock 用内存）
- **硬件驱动**（ButtonManager / BuzzerManager / SensorManager）→ 各平台替换（引脚定义 / 读取方式不同）

→ **未来全志 Linux 固件实现时，EventSeal 的 RAM 层 + 协议层 + 对账逻辑直接搬过去，只写一个 FileStorage 后端**。

### 5.5 公版 vs 专属：EventSeal 的蜕皮模型

#### 一句话定位
> EventSeal 跨平台是因为**锁死了公版契约**，不是因为用了 NVS 或 Preferences。存储后端只是专属层的一个实现，可以随时蜕皮。

#### 5.5.1 EventSeal 的公版契约（锁死）

| 契约 | 位置 | 为什么锁死 |
|---|---|---|
| `sealEvent(aicu_evt_record_t)` 签名 | EventSeal.h | 三个平台共用 |
| `reconcile(since_ts, out_buf, max)` 签名 | EventSeal.h | HTML 侧统一契约 |
| `aicu_evt_record_t` 结构体 | specs/aicu_bus_protocol.h | 宪法级 |
| RAM fast path `_ring[256]` 环形缓冲 | EventSeal.h | 三个平台共性（断电保护 + 快系统约束）|

#### 5.5.2 专属层实现（可以蜕皮）

| 公版契约 | 当前 Level 1 专属实现 | 蜕皮方向 | 蜕皮条件 |
|---|---|---|---|
| `IEventStorage` 存储后端 | `NVSStorage`（Preferences 批量 putBytes）| → `FileStorage`（ext4 fopen/fwrite）| Level 3 全志 Linux |
| `thresholdDetect()` | RC 积分（带 expf）| → 施密特滞回（零 expf）| 真机实测 expf > 10% 快系统时间 |
| 元数据持久化 | `_prefs.putBytes("meta", ...)` 一次序列化 | → fwrite 固定块 | Level 3 |

#### 5.5.3 这次重构的教训

> **EventSeal v2.0.0 直接依赖 Preferences.h → v2.0.1 才拆 IEventStorage**
> 
> 原因：Level 1 只有 C6 一个平台 → 写死 Preferences 看起来没问题。
> 教训：**抽象接口不是"优化"，是跨平台强制约束——先写接口再写实现**，即使暂时只有一个平台。
> 
> 这是 F23 教案和 CONSTRAINTS.md §三"固件仓跨平台抽象纪律"的来源。

---

## 6. 反模式警告

### ❌ 反模式 A：sealEvent() 直接写 NVS

> "每次封印事件时，直接 `Preferences.putBytes()` 写 NVS——断电安全，代码简单。"

**为什么错**：

- NOR Flash 擦写 ~1ms/次，再加 `_prefs.begin()` + `_prefs.end()` 的开销 ~1ms → 单条写入 ~2ms。
- 快系统 1ms tick 里还要做 RC 积分（10µs）+ 阈值判决（2µs）→ 2ms + 12µs = **2.012ms > 1ms** → 快系统必超时。
- WiFi 重传时 NVS 写入进一步被阻塞 → 实际周期飘到 **5–10ms** → 降级检测几乎每秒都触发 → HTML 侧收到的 STATE_CHANGE 事件淹没了真正的 DISTURBANCE 事件。

**正确做法**：sealEvent() 只写 RAM（25–30µs）。flushToNVS() 在慢系统里批量写（~13ms/10 条）。

### ❌ 反模式 B：以为 S3 Flash 大就能解决 NVS 问题

> "S3 有 16MB Flash，比 C6 的 8MB 大 2 倍。把 NVS 分区扩大到 64KB，就不用 RAM 层了。"

**为什么错**：

1. **瓶颈不是容量，是写入速度**——NOR Flash 擦写 ~1ms/次是硬件物理限制（Floating Gate 电荷隧道时间 ~微秒级 + 写后校验 ~毫秒级），和 Flash 总容量、分区大小完全无关。你把分区从 24KB 扩到 64KB，`_prefs.putBytes()` 还是 ~1ms/次。
2. **容量根本够用**——EventSeal 需求 14KB，NVS 默认 24KB，剩余 10KB 给 WiFi PHY 校准和配置存储。24KB / 56 bytes ≈ 430 条可存，我们只用 256 条。**容量冗余了 68%**，根本不是瓶颈。
3. **NVS 分区扩大会挤掉 OTA 空间**——ESP32 分区表是固定布局（app0 = 3MB，app1 = 3MB，OTA data = 24KB），NVS 分区从 24KB 扩到 64KB 就会挤掉 app0/app1 的空间或导致分区重叠。得不偿失。

**正确做法**：接受 NVS 默认 24KB 分区，RAM 层架构解决写入速度问题，两个平台都适用。

### ❌ 反模式 C：RAM 环形缓冲不检查覆盖边界

> "RAM 环形缓冲有 256 条，写满了就覆盖最旧的——reconcile 超过 256 条时丢点数据无所谓。"

**为什么错**：

这是 **HTML 离线太久的边界 case**。假设：
- 每小时传感器产生 10 次 DISTURBANCE
- RAM 环形缓冲 256 条
- 设备每天开机 8 小时 → 每天约 80 条 DISTURBANCE
- 如果用户周末离开设备两天，周一回来打开 HTML → reconcile 需要拉取 **48 小时 × 10 次/小时 = 480 条**
- RAM 只有 256 条，且 NVS flush 是批量 10 条，最坏情况下 NVS 里只有最后一次 flush 之前的 → **可能丢 200+ 条**

**正确做法**（v2.0.0 已实现）：reconcile 先 RAM 后 NVS。NVS 里存的是最后一次 flush 之前的已封印事件（断电残留），虽然数量少于 RAM + NVS 总和，但至少保证"HTML 离线久了回来，还能拿到最近 NVS 里已存的"。极端情况下（NVS 也满了），至少 RAM 层的 256 条是实时可信的。

---

## 6. 教案锚点（代码路径 + 行号）

| 锚点 | 文件 | 行号/函数 | 说明 |
|---|---|---|---|
| RAM+NVS 双层设计注释 | `aicu-app-tomato-fw/.../shared/EventSeal.h` | §文件顶部注释 L1-L31 | 为什么有两层、C6 vs S3 区别、容量核算 |
| RAM 环形缓冲容量常量 | 同上 | L43 `SEAL_RING_SIZE = 256` | 架构硬常量 |
| NVS 批量 flush 常量 | 同上 | L45-L47 `FLUSH_BATCH_SIZE=10` / `FLUSH_INTERVAL_MS=100` | 降低擦写频率 |
| sealEvent() 快系统实现 | `.../shared/EventSeal.cpp` | L83-L109 | 只写 RAM，SHA-256 + memcpy + 元数据更新 |
| SHA-256 链式哈希 | 同上 | L70-L79 `_computeHash()` | `mbedtls_sha256` 链式锚点 |
| flushToNVS() 慢系统实现 | 同上 | L140-L169 | 批量 10 条 NVS putBytes + `_saveMeta()` |
| reconcile(since_ts) 优先级 | 同上 | L178-L228 | 先 RAM（L182-L192）后 NVS（L198-L225）|
| reconcile() NVS 补数据逻辑 | 同上 | L202-L211 | `_flushIdx` 之前的是 NVS 已存的 |
| 事件结构体（56 bytes） | `aicu-ss/specs/aicu_bus_protocol.h` | L63-L70 `aicu_evt_record_t` | 全三级共用，改 = 修宪流程 |
| 降级检测阈值 | `.../c6/config.h` | L55 `DEGRADATION_THRESHOLD_MS = 2` | 快系统实际周期 > 2ms → STATE_CHANGE |
| NVS 命名空间 | 同上 | L60 `NVS_EVENTS_NS = "aicuevt"` | EventSeal 专用 NVS namespace |
| PlatformIO 分区表配置 | `.../c6/platformio.ini` | L37 `board_build.partitions = default.csv` | 使用官方 default.csv（0x6000=24KB NVS） |
| RC 积分器（low-pass filter）| `.../shared/RCIntegrator.h` | §文件顶部注释 L1-L47 | RC 积分实际是带时间常数的低通滤波（不是模拟神经网络）|
| DeviceClock 降级检测 | `.../shared/DeviceClock.h` | L32 `isDegraded()` | 用 `DEGRADATION_THRESHOLD_MS` 判断 |
| 钉核纪律（Level 2 S3）| TM-04 | §2.3 | `xTaskCreatePinnedToCore` 三行关键代码 |
| Espressif NVS 文档 | 官方 | Partition Tables / Non-Volatile Storage Library | 0x6000 hex = 24KB 的权威来源 |

---

## 7. 自测题

### 概念题（2）

**题 1**：EventSeal 为什么不能让 sealEvent() 直接写 NVS？S3 钉核到 Core 1 后能直接写 NVS 吗？为什么？

**题 2**："NVS 容量够用，瓶颈是写入速度"这句话里，"容量够用"具体是怎么算出来的？"写入速度瓶颈"具体体现在哪里？

### 计算题（2）

**题 3**：如果要把 RAM 环形缓冲从 256 条改到 512 条，RAM 占用增加多少？NVS 容量还够吗？需要改分区表吗？

**题 4**：假设 WiFi 重传 50ms，期间 flushToNVS() 被阻塞了。快系统 1ms tick 完全不影响（RAM 层保护了）。但 flushToNVS() 会延迟到 WiFi 结束后继续。延迟的 flush 会导致什么后果？HTML 侧能发现吗？

### 代码定位题（1）

**题 5**：打开 `specs/aicu_bus_protocol.h`，找到 `aicu_evt_record_t` 结构体。在 `EventSeal.cpp` 里找到 `sizeof(aicu_evt_record_t)` 实际值的来源（hint：不在 EventSeal.cpp 里直接写数字，而是从结构体自动推导）。然后验证：如果新增一个字段 `uint32_t reserved`（4 字节），新的 sizeof 是多少？EventSeal 哪些地方需要改？哪些地方不需要改？

### 参考答案

**题 1**：不能。原因：(1) NOR Flash 擦写 ~1ms/次，sealEvent() 要 SHA-256（25µs）+ NVS 写入（~1ms）→ 总耗时 > 1ms → 快系统必超时。(2) S3 钉核到 Core 1 也不能——Core 0 正在持 NVS 信号量时（哪怕正在 flush 另一条），Core 1 的 `putBytes()` 也要等 Core 0 释放信号量，WiFi 重传期间这个等待可以达到 5–10ms，阻塞 Core 1 定时器中断。**RAM 层是两个平台都必须的架构约束，不是 C6 专属 hack。**

**题 2**：容量够用的核算：NVS 默认分区表 0x6000 hex = 24KB；EventSeal RAM 环形缓冲只存 14KB（256 条 × 56 bytes），NVS 里也只 flush 这 256 条（批量 10 条攒够了写一次）；24KB NVS 分区 → 可存 430 条 56-byte 事件，我们只用 256 条 → 冗余 68%。

写入速度瓶颈的体现：NOR Flash 擦写是硬件物理过程（Floating Gate 电荷隧道），`_prefs.putBytes()` 单次 ~1ms，和 Flash 总容量完全无关。如果 sealEvent() 直接写 NVS，1ms tick 里光是 NVS 写入就花掉 1ms，加上 SHA-256 + RC 积分 → 必超时。

**题 3**：RAM 占用增加：512 条 × 56 bytes = 28KB，比现在的 14KB 多 14KB。ESP32-C6 剩余 RAM ~200KB，加 14KB 完全够。NVS 容量（24KB）→ 512 条 × 56 bytes = 28KB **超过 24KB NVS 容量** → 需要改分区表，把 NVS 分区从 0x6000 扩到至少 0x7000（28KB + 校准区预留）。但实际上 256 条已经够了——用户 HTML 离线 256 条 DISTURBANCE 的时间窗口（假设每小时 10 次 → 25.6 小时）足够覆盖绝大多数场景。

**题 4**：延迟 flush 的后果：RAM 环形缓冲里待 flush 的事件数累积增加（`_pendingCount` 上升），但 sealEvent() 本身不受影响（仍然只写 RAM）。如果 flush 延迟期间 RAM 环形缓冲满了（256 条全满），`_writeIdx` 会覆盖最旧的 → 最旧的事件丢失（还没 flush 到 NVS 的就被 RAM 覆盖了）。降级检测会在快系统 tick 里上报 `STATE_CHANGE`（`DEGRADATION_THRESHOLD_MS = 2`），HTML 侧能通过 reconcile() 发现 sealed_count 和本地存的 count 不一致（对账锚点），进而触发 reconcile.js 的补拉逻辑。

**题 5**：
- `EventSeal.cpp` L154 `_prefs.putBytes(key.c_str(), &_ring[_flushIdx], sizeof(aicu_evt_record_t))` → 用 `sizeof(aicu_evt_record_t)` 自动推导，不是硬编码 56。
- 新增 `uint32_t reserved`（4 字节）后：原始字段从 47 → 51 bytes，加对齐 → 56 → 60 bytes。
- EventSeal 需要改的地方：**不需要改任何代码**！因为所有地方都用了 `sizeof(aicu_evt_record_t)` 自动推导（L94 `_ring[_writeIdx] = record`、L154 `sizeof(aicu_evt_record_t)`、L214 `getBytesLength` / L217 `getBytes`），结构体一变自动适配。
- 需要重编译的：所有链接了 `specs/aicu_bus_protocol.h` 的固件（C6 / S3 / Level 3 全志 Linux）和 HTML 业务代码（`reconcile.js` 里如果硬编码了事件大小的话）。协议层变了 → 走修宪流程。

---

## 8. 延伸阅读

**仓内文档**：
- `aicu-ss/specs/aicu_bus_protocol.h` —— `aicu_evt_record_t` 结构体（L63-L70），全三级共用协议
- `aicu-ss/doc/bus-protocol.md` —— 三张表的人类可读版本，对账接口格式
- `aicu-app-tomato-fw/.../shared/EventSeal.h` —— RAM+NVS 双层设计的权威注释
- `aicu-app-tomato-fw/.../shared/RCIntegrator.h` —— RC 积分实际是 low-pass filter 的实现说明
- `aicu-app-tomato-fw/.../c6/config.h` —— `DEGRADATION_THRESHOLD_MS`、NVS 命名空间
- `aicu-app-tomato-fw/.../c6/platformio.ini` —— 分区表配置、编译优化

**配套教案**：
- `TM-04-硬件能力三级模型.md` —— C6 vs S3 vs 全志的硬件差异（本教案是 TM-04 的 EventSeal 模块实例）
- `D14-快慢系统解耦与钉核纪律.md` —— 钉核机制 + 实测数据
- `F22-Egress Node三铁律.md` —— 封印写入为什么必须在快系统；L2 双核不是物理隔离

**外部资源**：
- Espressif Partition Tables 文档：default.csv 各分区大小定义（0x6000 = 24KB）
- Espressif Non-Volatile Storage Library 文档：`Preferences.putBytes()` 阻塞时间说明
- mbedtls SHA-256 硬件加速：ESP32 / ESP32-S3 / ESP32-C6 共用同一套 SHA 硬件加速单元

---

> 本文件定位：**I-项目专题 / TM（番茄灯）前缀，紧接 TM-04。**
> 是 TM-04 "硬件能力三级模型"在 EventSeal 这个具体模块里的落地实例。TM-04 讲"硬件差异"，TM-05 讲"这些差异在封印层里表现成什么——以及为什么 RAM+NVS 双层两个平台都必须"。
> 2026-12-14 从 v2.0.0 源码 `EventSeal.h` / `EventSeal.cpp` / `aicu_bus_protocol.h` 提取精确数字编写，与代码注释保持一致。
