# 传输端口抽象与 send/recv 契约

**学科**：嵌入式 IO / 接口抽象 / 分片处理
**仓库/模块**：`aicu-ss/impl/transport/aicu_port.{h}`、`aicu_port_mem.c`；对照 `aicu-app-cane/fw/src/dock_port.{h,c}`、`fw/sim/port_mem.c`
**项目锚点**：B36 §1.5「TRANSPORT01」；`impl/README.md` §8；`tests/test_port.c`（22 断言）
**三层截断位置**：🔴 物理层（字节进出，尚未进入判决）

**先修**：`H17-链式哈希封印的RAM与NVS双层设计.md`（同一套"只上升形状"的判据）
**建议课时**：12–15 分钟

> 反向建库来源：B36 §6「TRANSPORT01」。本文提取自 A7 阶段，
> 重点是从 `dock_link.h:17-29` 的帧格式反推出的"什么不能上升"。

---

## 0. 你将学到

- 能写出端口三件套的最小契约，以及两个函数各自必须满足的边界语义。
- 能解释"写满"为什么必须自己循环，且 `send` 返回 0 必须判失败。
- 能说出为什么泵（含帧解析）不能进公共层。

## 1. 三件套

```c
typedef struct {
    void *ctx;
    int (*send)(void *ctx, const uint8_t *buf, size_t len);  // 返回实际写入数；<0 链路错误
    int (*recv)(void *ctx, uint8_t *buf, size_t cap);        // 返回读取数；0 暂无数据；<0 断链
} aicu_port_t;
```

USB-CDC、BLE GATT、socket 各自实现一次。**两个函数都不得阻塞**——阻塞式 IO 会把"暂无数据"和"链路卡死"混成一个状态，上层无法区分。

## 2. 为什么"写满"要自己写

真实链路的 `send` 是**部分写**：你给 1024 字节，它返回 3。这不是错误，是常态（缓冲区满、MTU 限制、驱动分片）。

```c
while (off < len) {
    int n = port->send(port->ctx, buf + off, len - off);
    if (n <= 0) return -1;      // 链路错误，或无法推进
    off += (size_t)n;
}
```

两个细节都是踩过的：

- **返回 0 必须判失败**。如果只判 `n < 0`，遇到"返回 0 表示暂时写不进去"的驱动就死循环；
- **返回 > 请求长度要当错误**（此处按 `n <= 0` 与累加处理，超出会被后续循环自然暴露）。

测试用了一个"每次最多写 3 字节"的自定义端口验证：10 字节 → 调用 4 次（3+3+3+1），内容逐字节正确。

## 3. 为什么泵不能上升

cane 的 `cv_dock_pump_t` 看起来也是"字节流进、事件出"，但它绑着 `cv_dock_parser_t`：

```
| magic 'C' 'V' | seq 2B | len 2B | payload | [mac 32B if flag] | crc32 4B |
```

MAC = HMAC-SHA256(key16, header+payload)，配 flags（`ACK_REQ 0x01` / `REPLY 0x02` / `URGENT 0x04` / `MAC 0x08`）、S0–S4 会话状态机、防重放、MAC 降级防护。

这是一套**完整的二进制安全协议**，不是"字节搬运的形状"。把它放进公共层，等于让所有接入方继承载具的安全假设。

> 判据：**公共层收"形状"，不收"策略"。** 形状是三个函数指针；策略是帧格式、密钥、状态机。

## 4. 内存桩：为什么它值得上升

`aicu_port_mem_t` 是双向内存管道（`to_peer` / `to_self` 各 512B），带三个注错开关：

| 开关 | 模拟的真实情况 |
|---|---|
| `chunk` | 分片到达（每次 `recv` 最多吐 N 字节）|
| `closed` | 链路断开，`send`/`recv` 都返回 -1 |
| `send_fail` | 发送失败（缓冲区满、对端不在）|

它的价值不在"省几行代码"，而在**把链路异常变成可确定性复现的测试输入**。分片与断链是仿真器最难造、线上最难查的两类场景。

## 5. 为什么 cane 的 `sim/port_mem.c` 暂不切过来

| 理由 | 说明 |
|---|---|
| 缓冲大小绑域常量 | cane 的缓冲按 `CV_DOCK_MAX_FRAME` 定，属 cane 域 |
| 消费方不足 | 目前只有 cane 一个字节流消费方（tomato 走 HTTP+JSON，没有字节层）|
| 切了没收益 | 66 行代码，重复度低；多一层间接反而增加理解成本 |

按"两个以上 app 真实消费才上升"的门槛，这里**只备形状、不强行替换**。第二个字节流消费方出现时再动。

> 判据：**门槛没到就不要"为未来设计"，但形状可以先明确下来**——形状的代价是一张头文件，替换的代价是一次跨仓回归。

## 6. 失效条件

| 场景 | 为什么 |
|---|---|
| 需要流控/背压 | 三件套没有流控语义，`send` 返回 0 只能当错误。需要时得扩接口（并影响所有实现）|
| 需要多路复用 | 一个 `aicu_port_t` 一条链路，没有 channel 概念 |
| 需要零拷贝 | 契约按 `const uint8_t*` 传，实现内部可以零拷贝，但接口不保证 |

## 7. 相关文件锚点

| 主题 | 位置 |
|---|---|
| 形状与内存桩 | `aicu-ss/impl/transport/aicu_port.h`、`aicu_port_mem.c` |
| 判据测试（22 断言） | `aicu-ss/tests/test_port.c` |
| 边界说明 | `aicu-ss/impl/README.md` §8 |
| 对照实现（含帧解析，不上升） | `aicu-app-cane/fw/src/dock_port.{h,c}`、`fw/sim/port_mem.c` |
| 帧格式定义 | `aicu-app-cane/fw/src/dock_link.h`（magic `CV` / seq 2B / len 2B / payload / mac 32B / crc32 4B）|
