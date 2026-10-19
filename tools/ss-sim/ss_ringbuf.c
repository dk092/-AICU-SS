// ss_ringbuf.c — AICU-SS PC 模拟器：aicu-bus 环形缓冲区 + LFSR 磨损均衡
//
// 定位：纯软件模拟 aicu-bus 的核心需求（R1 传感器捕获 / R2 非易失保存 /
// R3 低延迟 / R4 原子性+磨损均衡），参考 doc/PROTOTYPE_VALIDATION_PLAN.md §3.2
// 的 30 行 C 核心实现。PC 上用内存缓冲区替代 NOR Flash，接口设计与量产版保持一致。
//
// 事件写入格式：11 字节 = 4B timestamp + 1B channel_id + 2B voltage + 4B reserved
// voltage 用 uint16_t 表示，单位为 mV（即 0~3300 对应 0~3.300V）。
//
// 本模块独立于 specs/ 宪法接口——它是 aicu-bus 协议层的验证，不实现 aic_hal_*。
// 类型/宏/公开声明现已提升到 ss_ringbuf.h（原匿名 struct typedef 具名化，
// 以便 aicu-bus DMA 直写模拟 ss_bus_dma.c 在独立编译单元安全引用）。

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ss_ringbuf.h"

// 每块能容纳的事件数（12 字节/事件，余下不足一个则触发跨块）
#define SS_RING_EVENTS_PER_BLOCK  (SS_RING_BLOCK_SIZE / SS_RING_EVENT_SIZE)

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
    rb->total_written = 0;
    rb->seq_idx = 1;          // 磨损均衡游标（每实例，从序列第 2 块起）
    rb->initialized = 1;
}

// 写入一个 spike 事件（原子：一次 memcpy，不跨块时无中间态）。
static int ss_ringbuf_write(ss_ringbuf *rb, const ss_ring_event *ev) {
    if (!rb || !rb->initialized || !ev) return -1;

    uint32_t addr = rb->current_block * SS_RING_BLOCK_SIZE + rb->write_offset;

    // 检查是否跨块：若当前块剩余空间不足 → 切换到下一个磨损均衡块
    if (rb->write_offset + SS_RING_EVENT_SIZE > SS_RING_BLOCK_SIZE) {
        rb->current_block = rb->block_seq[rb->seq_idx % SS_RING_NUM_BLOCKS];
        rb->seq_idx++;
        rb->write_offset = 0;
        addr = rb->current_block * SS_RING_BLOCK_SIZE;
        // PC 版不需要 erase（内存直接覆写），NOR Flash 量产版需在此调用擦除
    }

    memcpy(&rb->storage[addr], ev, SS_RING_EVENT_SIZE);
    rb->write_offset += SS_RING_EVENT_SIZE;
    rb->total_written++;
    return 0;
}

// 按逻辑写入序号回读事件（见 ss_ringbuf.h 说明）。
int ss_ringbuf_peek(const ss_ringbuf *rb, uint32_t idx, ss_ring_event *out) {
    if (!rb || !rb->initialized || !out) return -1;
    if (idx >= rb->total_written) return -1;
    uint32_t per = SS_RING_EVENTS_PER_BLOCK;
    uint32_t block_order = idx / per;
    uint32_t within      = idx % per;
    uint32_t phys        = rb->block_seq[block_order % SS_RING_NUM_BLOCKS];
    uint32_t addr        = phys * SS_RING_BLOCK_SIZE + within * SS_RING_EVENT_SIZE;
    memcpy(out, &rb->storage[addr], SS_RING_EVENT_SIZE);
    return 0;
}

// ===== 公开 API（与 NOR Flash 版接口等价） =====
// 注：本模块为 aicu-bus 协议层验证模块，不参与 main.c 的默认示例流程。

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
