// ss_ringbuf.c — AICU-SS PC 模拟器：aicu-bus 环形缓冲区 + LFSR 磨损均衡
//
// 定位：纯软件模拟 aicu-bus 的核心需求（R1 传感器捕获 / R2 非易失保存 /
// R3 低延迟 / R4 原子性+磨损均衡），参考 doc/PROTOTYPE_VALIDATION_PLAN.md §3.2
// 的 30 行 C 核心实现。PC 上用内存缓冲区替代 NOR Flash，接口设计与量产版保持一致。
//
// 事件写入格式：11 字节 = 4B timestamp + 1B channel_id + 2B voltage + 4B reserved
// voltage 用 uint16_t 表示，单位为 mV（即 0~3300 对应 0.000V~3.300V）。
//
// 本模块独立于 specs/ 宪法接口——它是 aicu-bus 协议层的验证，不实现 aic_hal_*。

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
} ss_ringbuf;

// 用 LFSR 生成一个近似均匀的块访问序列。
// 多项式 x^16 + x^14 + x^13 + x^11 + 1，seed 0xACE1。
static void ss_ringbuf_generate_lfsr(uint32_t *seq, uint32_t len) {
    uint32_t state = 0xACE1u;
    for (uint32_t i = 0; i < len; i++) {
        uint32_t bit = ((state >> 0) ^ (state >> 3) ^ (state >> 5) ^ (state >> 7)) & 1u;
        state = (state >> 1) | (bit << 15);
        seq[i] = state % len;
    }
}

// 初始化：生成磨损均衡序列，清 storage。
static void ss_ringbuf_init(ss_ringbuf *rb) {
    if (!rb) return;
    memset(rb, 0, sizeof(*rb));
    ss_ringbuf_generate_lfsr(rb->block_seq, SS_RING_NUM_BLOCKS);
    rb->current_block = rb->block_seq[0];
    rb->write_offset = 0;
    rb->initialized = 1;
}

// 写入一个 spike 事件（原子：一次 memcpy，不跨块时无中间态）。
static int ss_ringbuf_write(ss_ringbuf *rb, const ss_ring_event *ev) {
    if (!rb || !rb->initialized || !ev) return -1;

    uint32_t addr = rb->current_block * SS_RING_BLOCK_SIZE + rb->write_offset;

    // 检查是否跨块：若当前块剩余空间不足 → 切换到下一个磨损均衡块
    if (rb->write_offset + SS_RING_EVENT_SIZE > SS_RING_BLOCK_SIZE) {
        static uint32_t seq_idx = 1;
        rb->current_block = rb->block_seq[seq_idx++ % SS_RING_NUM_BLOCKS];
        rb->write_offset = 0;
        addr = rb->current_block * SS_RING_BLOCK_SIZE;
        // PC 版不需要 erase（内存直接覆写），NOR Flash 量产版需在此调用擦除
    }

    memcpy(&rb->storage[addr], ev, SS_RING_EVENT_SIZE);
    rb->write_offset += SS_RING_EVENT_SIZE;
    return 0;
}

// 从指定块/偏移读取（调试用）。
static int ss_ringbuf_read(const ss_ringbuf *rb, uint32_t block,
                           uint32_t offset, ss_ring_event *out) {
    if (!rb || !rb->initialized || !out) return -1;
    if (block >= SS_RING_NUM_BLOCKS || offset + SS_RING_EVENT_SIZE > SS_RING_BLOCK_SIZE)
        return -1;
    uint32_t addr = block * SS_RING_BLOCK_SIZE + offset;
    memcpy(out, &rb->storage[addr], SS_RING_EVENT_SIZE);
    return 0;
}

// ===== 公开 API（与 NOR Flash 版接口等价） =====
// 注：本模块为 aicu-bus 协议层验证模块，不参与 main.c 的默认示例流程。
// 若外部使用，请自行在 ss_ringbuf.h 中声明 ss_ringbuf_create / ss_ringbuf_push /
// ss_ringbuf_destroy。此处提供最小包装函数（extern 可见）。

ss_ringbuf *ss_ringbuf_create(void) {
    ss_ringbuf *rb = (ss_ringbuf *)calloc(1, sizeof(ss_ringbuf));
    if (rb) ss_ringbuf_init(rb);
    return rb;
}

void ss_ringbuf_destroy(ss_ringbuf *rb) {
    if (rb) free(rb);
}

int ss_ringbuf_push(ss_ringbuf *rb, uint32_t ts_ms, uint8_t ch, uint16_t voltage_mv) {
    ss_ring_event ev;
    memset(&ev, 0, sizeof(ev));
    ev.timestamp_ms = ts_ms;
    ev.channel_id = ch;
    ev.voltage_mv = voltage_mv;
    return ss_ringbuf_write(rb, &ev);
}
