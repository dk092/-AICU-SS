# B29 · LittleFS 挂载互斥：参数区和页面区不能同时在线

> 2026-12-26。现场：番茄灯 v2.2 要给设备加「用户自己放页面的位置」（`webfs`），同时已有「用户参数区」（`param_a`）。动手时才发现 Arduino-ESP32 的 LittleFS 只有一个实例，`begin()` 的第二行就是 `if(_mounted) end()`。这决定了整个 WebFs 的实现形状。
> 落盘：`aicu-app-tomato/fw/Firmware/now/v2.0.0/board-c6/WebFs.h`、`ParamStore.cpp`、`main.cpp`（v2.2.0）。

---

## 1. 核心事实

Arduino-ESP32 的 `LittleFS` 是**一个全局对象**，`begin()` 的实现开头是：

```cpp
bool LittleFSFS::begin(bool formatOnFail, const char * basePath,
                       uint8_t maxOpenFiles, const char * partitionLabel) {
    if(_mounted) end();          // ← 这一句
    ...
    esp_vfs_littlefs_register(&conf);
}
```

**后果有三层，一层比一层阴**：

| 层 | 现象 | 为什么难发现 |
|---|---|---|
| 一 | 挂第二个分区，第一个自动消失 | `begin()` 返回 `true`，不报任何错 |
| 二 | 此时 `LittleFS.open("/x.json")` 打开的是**第二个分区**里的同名文件 | 路径一样、API 一样，只是背后换了介质 |
| 三 | 如果第二个分区里没有这个文件，得到"文件不存在" | 你会以为文件被删了，去查写入逻辑，其实分区被换了 |

所以「参数区 + 页面区都想常驻」在 Arduino 封装下**物理不可能**，不是配置问题。

> 想让两个分区同时在线，只有绕开 Arduino 封装直接调 `esp_vfs_littlefs_register()` 自己注册两套 mountpoint。这条路可行但会失去 `LittleFS.open()` 的便利，且和 Arduino 的全局对象共存容易打架——一般不值得。

---

## 2. 两种可用方案

### 方案 A：分时挂载（本项目参数区采用）

```cpp
// 读参数：挂上 → 读完 → 立刻 end()
LittleFS.begin(false, "/parama", 10, "param_a");
...读 manifest/palette/curve/keys...
LittleFS.end();

// 页面区：挂到 "/" 常驻，服务 HTTP
LittleFS.begin(false, "/", 10, "webfs");

// 要写参数时：先把页面区卸掉，再挂参数区
LittleFS.end();
ParamWriter::writeParamA(...);   // 内部自己 begin/end
```

**关键纪律：任何一处 `begin()` 之前，先想清楚"现在挂着谁"。**

本项目的顺序因此被固定死：启动时 `param_a` / `drv_res` / 规则表全部读完并 `end()` → 最后才挂 `webfs` 常驻。反过来排就会出「参数读到了页面区的文件」这类幽灵 bug。

代价：写参数期间 HTTP 请求会失败（`LittleFS` 不在原位）。可接受——写参数后本来就要重启。

### 方案 B：整分区块复制（本项目 `webfs_bak` → `webfs` 恢复采用）

「把备份区内容恢复到页面区」这个动作，**不能用** `LittleFS` 做（不能同时开两个分区）。走裸分区：

```cpp
const esp_partition_t* src = esp_partition_find_first(
    ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, "webfs_bak");
const esp_partition_t* dst = esp_partition_find_first(
    ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, "webfs");

LittleFS.end();                                  // 必须卸，不能对着挂载中的分区写
esp_partition_erase_range(dst, 0, src->size);
static uint8_t buf[4096];
for (uint32_t off = 0; off < src->size; off += sizeof(buf)) {
    if (off % (32*1024) == 0) vTaskDelay(1);     // 让看门狗，512KB 约 128 轮
    esp_partition_read(src, off, buf, sizeof(buf));
    esp_partition_write(dst, off, buf, sizeof(buf));
}
```

512 KB 复制约 0.6 秒。**先把整个分区擦一遍再写**，不要边擦边写——分块擦除容易把刚写的块擦掉（对齐算错时）。

### 方案 C：整份读进 RAM（不要用）

页面会长到 300 KB，`max_alloc` 通常 200–320 KB，一次性 malloc 会失败；而且失败时机是"用户点了恢复按钮"这种最不能失败的时刻。

---

## 3. 怎么验证挂的是谁

两个廉价探针：

```cpp
Serial.printf("total=%u used=%u\n", LittleFS.totalBytes(), LittleFS.usedBytes());
```

`totalBytes()` 返回的是**当前挂载分区的容量**。分区表里 `webfs_bak` 512 KB、`webfs` 3840 KB、`param_a` 128 KB——数字不一样，看数就知道挂的是谁。如果两次打印拿到同一个数，说明 `begin()` 没生效或没切。

第二个探针：用 `esp_partition_find_first(...)->size` 拿到"应该有多大"，和 `totalBytes()` 对不上就是挂错了。

---

## 4. 附带的三个坑（`formatOnFail` 家族）

`LittleFS.begin(true /* formatOnFail */, ...)` 在挂载失败时会**整个格式化分区**。这引出三个连环问题：

1. **读写不对称**：读路径常用 `begin(false)`（不格式化），写路径用 `begin(true)`。于是"读时静默回落 → 用户以为没生效 → 点保存 → 整个分区被格式化"。
2. **格式化不区分原因**：擦到一半断电、分区头半坏、label 写错、первые 挂载——全都同等对待。
3. **整目录被清**：有些实现挂载成功后会 `LittleFS.remove()` 清空自己的目录，清的时候不问你里面有什么。

**正确改法是分级格式化**：先只读探测分区头部，判断"是否从未格式化过"：

```cpp
bool partitionNeverFormatted(const char* label) {
    const esp_partition_t* p = esp_partition_find_first(
        ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, label);
    uint8_t head[256];
    esp_partition_read(p, 0, head, sizeof(head));
    for (size_t i = 0; i < sizeof(head); i++)
        if (head[i] != 0xFF) return false;   // 有一个字节不是 0xFF 就说明写过
    return true;                              // 全新芯片，允许格式化
}
```

- 全 `0xFF` = 出厂状态，格式化是安全的（没有数据可丢）
- 有任何非 `0xFF` = 曾经写完过，**绝不能格式化**，宁可报错让用户用 BOOT 键恢复

写入端同理：删文件时只删自己认识的那几个文件名（白名单），不 `remove()` 整目录。

### 4.1 修这个坑时抓到的第二个坑：读路径也必须是分级的

第一版只在**写**路径做了分级格式化（`ParamWriter` 挂不上才探测、才格），**读**路径还是 `begin(false)`。这在真机上直接炸出下面这个循环：

```
擦过 flash 的板子首启 → param_a / webfs 全是 0xFF
  → 读路径 begin(false) 失败 → 回落 builtin（参数）、回落内置页（页面）
  → 但设备永远不会自己格式化它们
  → 用户第一次保存参数（走写路径）才格式化 param_a
  → webfs 没有任何写路径会碰它 → 用户永远放不进自己的页面
```

**结论：分级格式化不是"写路径的优化"，是"读路径的必要条件"。** 每个被读的分区都要问一句：如果它是全新的，谁会格式化它？答案不存在，那个分区就是死的。

本项目的落法：把判据抽成唯一的 `partitionNeverFormatted(label)`（`board-c6/PartitionProbe.h`），三处共用（`WebFs::begin` / `ParamWriter` / `ParamStore::mountForRead`）。**三份副本是危险的**——早晚有一份被改歪，于是同一块板子在某些路径上会抹数据、在另一些路径上不会。

`drv_res` 是唯一例外：它是出厂只读区，**无论什么情况都不格式化**。空了就回落 `builtin`，比"自动格一下让它看起来正常"诚实——掩盖问题会让故障推迟到最坏的时刻。

### 4.2 自检先说 OK 再说失败

修这个坑的时候串口打出过这段：

```
E (2108) esp_littlefs: mount failed, (-84)
[SELFTEST] webfs.mount   OK   ????
```

挂载明明失败了，自检却打 `OK`——因为那行 `step("webfs.mount", true, ...)` 把 `ok` **硬编码成 true**。

**自检的价值全在"它不会说谎"**（见 B28）。一行硬编码的 `true` 就能让整个自检体系作废，而且是最难发现的那种作废：你看到全绿，于是不去查真正的问题。

纪律：`step(name, ok, detail)` 的 `ok` 必须来自被检查的那个调用的返回值，**不允许传入字面量 `true`**。审查自检代码时，对每一处 `step(..., true, ...)` 都要问一句"这个 true 是从哪来的"。

---

## 5. 真机上另外三个坑（每个都能让"分区明明好了却用不上"）

### 5.1 basePath 不能是 `"/"`

```cpp
LittleFS.begin(false, "/", 10, "webfs");     // ✗
// E esp_littlefs: Failed to register Littlefs to "/"
```

`esp_vfs_littlefs_register()` 对 `base_path = "/"` 直接拒绝，**连 mount 都没走到**。注意日志措辞：`Failed to register`（VFS 层拒绝）和 `mount failed`（文件系统层失败）是两件事，混着看会排查错方向。

改成 `"/webfs"` 即可。对外 URL 仍是 `/xxx` —— URL 路径与 filesystem 路径本来就是两回事。

### 5.2 Arduino 的 LittleFS 路径**相对挂载点**，不要自己拼前缀

```cpp
LittleFS.begin(false, "/webfs", 10, "webfs");
LittleFS.exists("/tomato.html");                        // ✓ 实际访问 /webfs/tomato.html
LittleFS.exists(String("/webfs") + "/tomato.html");     // ✗ 实际访问 /webfs/webfs/tomato.html
```

第二行永远返回 `false`，而 `usedBytes()` 明明显示文件在（实测 64 KB 用量、55 KB 文件）。**"文件在但 exists 为假"就是这个错**——排查时很容易怀疑分区损坏，其实是路径拼重了。

同理：`mountPathOf()` 只在 `begin()` 里用，读写文件时一律用挂载点内的绝对路径（`/xxx.json`）。

### 5.3 首次注册偶发假阳性：必须重试一次

```
E esp_littlefs: error: Corrupted dir pair at {0x0, 0x1}
E esp_littlefs: mount failed, (-84)
[diag] mountForRead src=2 label=param_a blank=0
[Params] ... used=param_a fell_back=0 reason=ok      ← 第二次就成了
```

真机实测：**同一个映像、一个字节都没改，第一次 `begin(false)` 报 `Corrupted dir pair`，紧接着第二次就挂上**。用 mklittlefs 生成的标准镜像也一样。

所以挂载逻辑写成"失败 → `end()` → 立刻重试一次"：

```cpp
if (LittleFS.begin(false, path, 10, label)) return true;
LittleFS.end();                                           // 不 end 会残留 mountpoint
if (LittleFS.begin(false, path, 10, label)) return true;   // 重试
LittleFS.end();
return false;
```

不重试的代价：一台好设备被判成"分区坏了"→ 回落 builtin → 用户以为参数丢了、页面被删了，而实际什么都不缺。**假故障比真故障更消耗信任**，因为它每次开机都重演一遍。

---

## 6. 可迁移判据

1. **先问底层封装是不是单实例**。Arduino 的 `LittleFS` / `SPIFFS` / `SD` 都是；ESP-IDF 原生 `esp_vfs_spiffs_register` 支持多挂，但 Arduino 包了一层就变成单实例。
2. **单实例下，把"谁挂着"当成一个显式状态**写在代码里（`static bool _mounted`），而不是靠"我记得现在挂的是哪个"。
3. **任何 `begin()` 调用点旁边写注释说明"此刻在挂谁"**——这个项目里 `WebFs::begin()` 前面那句注释就是这么来的，它不是废话，是防止后面改代码的人把顺序打乱。
4. **跨分区搬数据一律走 `esp_partition_read/write`**，不要试图"用文件系统搬文件系统"。
5. **`formatOnFail` 默认关闭**，需要格式化时用"分区头是否全 0xFF"作前置判据——但**探测必须在第一次 `begin()` 之前做**，一次失败的 begin 就会把"全新"变成"有数据但坏"。
6. **失败要重试一次**。esp_littlefs 的首次注册不可靠，一次失败不足以判定分区损坏。
7. **basePath 别用 `"/"`，路径别拼前缀**。这两条各自都会造成"看起来挂了、实际全空"。

