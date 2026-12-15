# 链式哈希封印的 RAM + 存储双层设计

**学科**：嵌入式存储 / 数据完整性 / 掉电安全
**仓库/模块**：`aicu-ss/impl/seal/aicu_seal.{h,c}`、`aicu-ss/impl/seal/storage_file.c`；消费方 `aicu-app-cane/fw/src/envelope.{h,c}`、`aicu-app-tomato/fw/.../EventSeal.{h,cpp}`
**项目锚点**：B36 §1.5「SEAL01」；`impl/README.md` §6；`tests/test_seal.c`（45 断言）
**三层截断位置**：🟠 判决层（判决结果就地封印，供事后对账）

**先修**：`F21-物理事实就地封印机制.md`（为什么必须就地）
**建议课时**：20 分钟

> 反向建库来源：B36 §6「SEAL01」。本文从 A5 阶段两个 app 的实际数据模型对比中提取，
> 包含"只上升内核、不上 schema"这条边界的完整理由。

---

## 0. 你将学到

- 能说出链式哈希封印的三个必备件：链尾、锚点、后端契约。
- 能解释为什么"落盘字节布局"必须留在 app，而"链式哈希算法"可以上升。
- 能识别 `offsetof(struct, hash)` 这种写法为什么让哈希值对编译器敏感。

## 1. 两个 app 的封印层长得不一样

同样是"事件封印 + 链式哈希"，实际形态差别很大：

| | cane (`envelope`) | tomato (`EventSeal`) |
|---|---|---|
| 记录格式 | `aicu_witness_record_t`（宪法 v0.9，含判决核状态段 54B 置零 + 算力归因段）| `aicu_evt_record_t`（bus 协议事件）|
| 写盘时机 | 每条 emit **立即**写 48B 锚点，无 RAM 缓冲 | RAM 环形（256 条）+ 批量 flush + reconcile 元数据 |
| 哈希输入 | 按字段用大端序逐段序列化，再算 body | `offsetof(aicu_evt_record_t, hash)` 裸结构体切片 |
| 失效模式 | 掉电丢最后一条 | 掉电丢一个环形窗口 |

**结论**：把两边的记录结构合并成"统一记录格式"，等于同时废掉两边的历史链——因为历史锚点里的哈希值是用各自的字节布局算出来的，不可重算、不可迁移。

## 2. 能上升的四件

| 上升件 | 内容 | 为什么与 app 无关 |
|---|---|---|
| 链式哈希内核 | `aicu_seal_chain_hash(prev, body, len, out)`，`prev == NULL` 视为全 0 | 只关心"前一个哈希 + 本段字节 → 新哈希" |
| 链推进与校验 | `aicu_seal_advance` / `aicu_seal_link_ok` / `aicu_seal_rehash_ok` | 纯函数，无 IO |
| 锚点结构 | `aicu_seal_anchor_t { u64 write_pointer; u8 chain_tail_hash[32]; u32 chain_tail_seq; }` = **48 字节** | 与 cane 的 `anchor.bin` 二进制兼容 |
| 后端契约 | `aicu_seal_backend_t { load / save / close / ctx }` | NVS、文件、内存各自实现，内核不认识具体介质 |
| 大端序列化器 | `aicu_seal_writer_t` + `w_u8/w_u16be/w_u32be/w_u64be/w_i64be/w_bytes/w_zeros` | 解决"字节序由谁定"这个跨平台老问题 |

序列化器值得一提：手写 `buf[off++] = (v >> 8) & 0xFF` 这类代码在两边都写过、都写错过（下标错一位这类 bug 极难看出来）。抽成 writer 后，溢出会显式返回错误码而不是栈越界。

## 3. 必须留在 app 的两件

| 留在 app | 后果如果上升 |
|---|---|
| **记录 schema** | 所有 app 的落盘格式同时失效，历史链判死 |
| **字节布局**（哪段先、哪段置零、padding 怎么算）| 同上；且各 app 的宪法版本可能不同步 |

所以 `impl/seal` 的接口只到"你给我 body 字节，我给你哈希与锚点"。body 怎么拼，永远是 app 的事。

> 判据：**上升"变换"，不上升"数据形状"。** 变换是数学，数据形状是世界观。

## 4. 硬约束：字节等价

cane 切换内核时，验收标准不是"测试全绿"，而是"新旧逐字节相同"：

- 新旧各编一个 `cmp_emit.exe`，固定输入 emit 3 条；
- 比较每条 hash / seq / len / uptime，以及最终 48 字节 anchor；
- 结果 `IDENTICAL`。

这次对照实验还顺带发现旧实现的一个真问题：body 超出内部缓冲时，旧代码是**栈溢出 UB**，新代码显式返回 `-1`。

## 5. 一个隐蔽的坑：`offsetof` 让哈希对编译器敏感

tomato 原实现把结构体从起点到 `offsetof(aicu_evt_record_t, hash)` 的字节直接送进哈希。这段区间包含**编译器插入的 padding**——padding 的内容不保证为 0，且随编译器、优化等级、字段增删而变。

后果：同一份源码，换编译器或改一个字段顺序，哈希值就变，历史链断代。

这不是 bug 能靠测试发现的类型——它会"编译通过、测试全绿（同一编译器下）"，然后在实机上对账失败。

> 判据：**永不把含 padding 的结构体裸切片送入哈希。** 要么显式逐字段序列化（cane 做法），要么 `memset` 清零后再填（仍不够稳，字段增删仍变布局）。

## 6. 与掉电的关系

| 设计 | 掉电代价 | 适用 |
|---|---|---|
| 每条立即写锚点（cane）| 丢最后一条，之前全可信 | 安全边界内的载具事件 |
| RAM 环形 + 批量 flush（tomato）| 丢一个窗口（最多 256 条）| 家用灯，写入寿命敏感（NVS 有擦写上限）|

两者都不是"更好/更差"，是**代价取舍不同**。所以这层策略也必须留在 app——它是设备寿命与数据完整性的权衡，不是通用算法。

## 7. 失效条件

| 场景 | 为什么 |
|---|---|
| app 自己改了记录格式 | 上升内核不知道，历史链静默断代——必须在 app 侧做迁移或版本位 |
| 锚点文件被外部改写 | `aicu_seal_link_ok` 能发现链断，但发现不了"整条链被重算后覆盖"（那需要外部可信锚点）|
| 时钟回拨 | `chain_tail_seq` 能防乱序，但 `device_ts` 回拨本身需要上层策略 |

## 8. 相关文件锚点

| 主题 | 位置 |
|---|---|
| 内核接口 | `aicu-ss/impl/seal/aicu_seal.h`（含"只上升什么/不上升什么"的头注释）|
| 内核实现 | `aicu-ss/impl/seal/aicu_seal.c` |
| FILE* 后端（48B 兼容） | `aicu-ss/impl/seal/storage_file.c` |
| 判据测试（45 断言，含 cane `compute_hash` 参考实现 memcmp 等价） | `aicu-ss/tests/test_seal.c` |
| 边界说明 | `aicu-ss/impl/README.md` §6 |
| cane 切换点 | `aicu-app-cane/fw/src/envelope.{h,c}` |
| 抄本机制 | `I-项目专题/FW-公共实现/FW-VENDOR01-母版抄本与漂移门禁.md` |
