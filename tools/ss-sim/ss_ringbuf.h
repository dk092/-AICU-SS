// ss_ringbuf.h — aicu-bus 环形缓冲区公开接口（PC 模拟器）
//
// 定位：纯软件模拟 aicu-bus 的核心需求（R1 传感器捕获 / R2 非易失保存 /
// R3 低延迟 / R4 原子性+磨损均衡），参考 doc/PROTOTYPE_VALIDATION_PLAN.md §3.2
// 的 30 行 C 核心实现。PC 上用内存缓冲区替代 NOR Flash，接口设计与量产版保持一致。
//
// 事件写入格式：12 字节 = 4B timestamp + 2B voltage(mV) + 1B channel_id + 5B reserved
//
// 本模块独立于 specs/ 宪法接口——它是 aicu-bus 协议层的验证，不实现 aic_hal_*。
// 本头文件把原先 ss_ringbuf.c 内的匿名 struct typedef 提升为具名结构，
// 使 aicu-bus DMA 直写模拟（ss_bus_dma.c，独立编译单元）能安全引用该类型。

#ifndef SS_RINGBUF_H
#define SS_RINGBUF_H

#include <stdint.h>

#define SS_RING_NUM_BLOCKS    128     // 块数（与 NOR Flash 方案一致）
#define SS_RING_BLOCK_SIZE    4096    // 每块 4KB

// 单个 spike 事件记录（按自然对齐顺序排列，sizeof == 12）
typedef struct {
    uint32_t timestamp_ms;   // 时间戳（ms，模拟硬件 RTC 原子计数）
    uint16_t voltage_mv;     // 触发时膜电位（mV，0~3300 对应 0.0~3.3V）
    uint8_t  channel_id;     // 触发通道（0~7）
    uint8_t  reserved[5];    // 预留
} ss_ring_event;

#define SS_RING_EVENT_SIZE ((uint32_t)sizeof(ss_ring_event))

// PC 模拟器版环形缓冲区
typedef struct {
    uint32_t current_block;             // 当前写入块（磨损均衡序列下一个）
    uint32_t write_offset;              // 块内偏移（字节）
    uint32_t block_seq[SS_RING_NUM_BLOCKS];  // LFSR 磨损均衡序列
    uint8_t  storage[SS_RING_NUM_BLOCKS * SS_RING_BLOCK_SIZE]; // 内存存储（替代 NOR Flash）
    uint8_t  initialized;
    uint32_t total_written;             // 逻辑写入累计计数（供 peek 回读定位）
    uint32_t seq_idx;                   // 磨损均衡序列游标（每实例，init 置 1）
} ss_ringbuf;

// ---- 公开 API（与 NOR Flash 版接口等价）----
ss_ringbuf *ss_ringbuf_create(void);
void        ss_ringbuf_destroy(ss_ringbuf *rb);
int         ss_ringbuf_push(ss_ringbuf *rb, uint32_t ts_ms, uint8_t ch, uint16_t voltage_mv);

// 按逻辑写入序号回读事件（第 idx 个被 push 的事件；0-based）。
// 复用与写入一致的 LFSR 序列 + 块内打包规则（每块恰好装 floor(4096/12)=341 个）。
// 调用方需保证 idx < total_written（不回读已被磨损覆盖的旧事件）。
int ss_ringbuf_peek(const ss_ringbuf *rb, uint32_t idx, ss_ring_event *out);

#endif // SS_RINGBUF_H
