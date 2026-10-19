// ss_bus_dma.h — aicu-bus DMA 直写 PC 模拟（虚拟 DMA 层，非宪法）
//
// 定位：aicu-bus 协议层验证模块（与 ss_ringbuf.c 同级），纯 PC 模拟 S10：
//   神经元层发放 spike → 高精度定时器锁存时间戳 → 虚拟 DMA 引擎把 spike 记录
//   直接写入环形缓冲区（ss_ringbuf）→ 测量「锁存 → 提交」的写入延迟。
//   复用 ss_ringbuf（create/push/destroy/peek，内存替代 NOR Flash）。
//
//   不进 specs/，不动 cert 路径，默认关闭（与 --mismatch / --dual-threshold 同级）。
//
// 关键不变量（由 tests/test_bus_dma.c 锁定）：
//   1. 写入完整性：N 个 spike 全部提交（push rc==0），无遗漏、无损坏（回读一致）；
//   2. 顺序保真：DMA 单通道直写，提交顺序与时间戳单调递增一致；
//   3. 延迟有界：写入延迟（ns）min>=0、mean 落合理 PC 区间、p99 不与 mean 数量级脱节；
//   4. 可复现性：固定种子 → 生成 spike 数与时间戳完全一致。

#ifndef SS_BUS_DMA_H
#define SS_BUS_DMA_H

#include <stdint.h>
#include "ss_ringbuf.h"

// 高精度定时器：返回单调纳秒计数（PC 用 CLOCK_MONOTONIC；Windows 用 QPC）。
uint64_t bus_timer_now_ns(void);

// 一次 DMA 直写事务的延迟统计
typedef struct {
    long    n;          // 样本数
    double  min_ns;
    double  max_ns;
    double  mean_ns;
    double  std_ns;
    double  p50_ns;
    double  p95_ns;
    double  p99_ns;
} bus_dma_stats_t;

// DMA 直写模拟配置
typedef struct {
    int          count;       // 生成 spike 数（<=0 用默认 2000）
    double       rate_hz;     // 泊松到达率（Hz，默认 100）
    int          channel;     // 写入通道（0~7，默认 0）
    uint16_t     voltage_mv;  // 触发时膜电位（mV，默认 2800 = 2.8V）
    unsigned int seed;        // LCG 种子（默认 42，固定可复现）
    int          verbose;     // 1 = 逐条打印延迟（仅前若干条）
} ss_bus_dma_cfg_t;

// 跑完整 DMA 直写模拟：生成泊松 spike 流 → 高精度定时器锁存 → 虚拟 DMA 直写环形缓冲
// → 收集延迟、校验完整性。返回 0 正常，<0 参数错误。out 可为 NULL（仅做不变量校验）。
int ss_bus_dma_run(const ss_bus_dma_cfg_t *cfg, bus_dma_stats_t *out);

// 纯生成（不含 DMA 直写/延迟测量）：供测试锁定「可复现性」不变量——
// 固定种子 → 生成 spike 数、时间戳逐位一致。返回实际生成数（<=0 表示空间不足）。
// 三个 out 数组须各能容纳 max_n 项；任一为 NULL 则该字段不填。
int ss_bus_dma_generate(const ss_bus_dma_cfg_t *cfg, uint32_t *ts_ms_out,
                        uint8_t *ch_out, uint16_t *vm_out, int max_n);

// CLI 包装：运行 + 打印摘要。返回 0 正常，<0 错误。
int ss_bus_dma_cli(const ss_bus_dma_cfg_t *cfg);

#endif // SS_BUS_DMA_H
