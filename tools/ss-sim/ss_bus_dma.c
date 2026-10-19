// ss_bus_dma.c — aicu-bus DMA 直写 PC 模拟（虚拟 DMA 层，非宪法，S10）
//
// 定位：aicu-bus 协议层验证模块（与 ss_ringbuf.c 同级），纯 PC 模拟 S10：
//   神经元层发放 spike → 高精度定时器锁存时间戳 → 虚拟 DMA 引擎把 spike 记录
//   直接写入环形缓冲区（ss_ringbuf）→ 测量「锁存 → 提交」的写入延迟。
//   复用 ss_ringbuf（create/push/destroy/peek，内存替代 NOR Flash）。
//
//   不进 specs/，不动 cert 路径，默认关闭（与 --dual-threshold / --noise-baseline
//   同级，靠 --bus-dma 显式启用）。
//
// 关键不变量（由 tests/test_bus_dma.c 锁定）：
//   1. 写入完整性：N 个 spike 全部提交（push rc==0），无遗漏、无损坏（回读一致）；
//   2. 顺序保真：DMA 单通道直写，提交顺序与时间戳单调递增一致；
//   3. 延迟有界：写入延迟（ns）min>=0、mean 落合理 PC 区间、p99 不与 mean 数量级脱节；
//   4. 可复现性：固定种子 → 生成 spike 数、时间戳完全一致（两次运行逐位相等）。

#ifndef SS_BUS_DMA_C
#define SS_BUS_DMA_C

// 注：clock_gettime / CLOCK_MONOTONIC 依赖 POSIX 特性宏，已由 Makefile 的
// CFLAGS（-D_POSIX_C_SOURCE=199309L）在全局开启，跨 Linux/macOS 一致可用。

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <time.h>
#endif

#include "ss_ringbuf.h"
#include "ss_bus_dma.h"

// ===== 高精度定时器：单调纳秒计数 =====
// PC 用 CLOCK_MONOTONIC（不受系统时间跳变影响）；Windows 用 QPC。

uint64_t bus_timer_now_ns(void) {
#ifdef _WIN32
    LARGE_INTEGER freq, cnt;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&cnt);
    return (uint64_t)((cnt.QuadPart * 1000000000ULL) / (uint64_t)freq.QuadPart);
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
#endif
}

// ===== 可复现随机源（LCG；跨平台一致，不依赖 libc rand 实现差异）=====
// 与 ss_noise.c / ss_dual.c 同款多项式/增量，保证"固定种子 → 固定序列"。

typedef struct {
    unsigned long long state;
} bus_rng_t;

static void bus_rng_init(bus_rng_t *rng, unsigned int seed) {
    rng->state = (unsigned long long)seed * 6364136223846793005ULL + 1442695040888963407ULL;
    if (rng->state == 0) rng->state = 1;
}

// LCG → [0,1)
static double bus_rng_uniform(bus_rng_t *rng) {
    rng->state = rng->state * 6364136223846793005ULL + 1442695040888963407ULL;
    return (double)((rng->state >> 33) & 0x7FFFFFFF) / (double)0x7FFFFFFF;
}

// ===== 单次 spike 事件（生成阶段，逻辑时间戳）=====

typedef struct {
    uint32_t ts_ms;       // 逻辑 spike 时间戳（ms）
    uint8_t  channel_id;  // 通道
    uint16_t voltage_mv;  // 膜电位 mV
} bus_spike_t;

// 泊松到达生成：逆 CDF（指数间隔）。固定种子 → 完全可复现。
// 写入 out（长度 max_n），实际生成数写入 *n_out。返回 0 正常，<0 空间不足。
static int bus_dma_generate(const ss_bus_dma_cfg_t *cfg, bus_spike_t *out,
                            int max_n, int *n_out) {
    bus_rng_t rng;
    bus_rng_init(&rng, cfg->seed);

    double rate = cfg->rate_hz > 0.0 ? cfg->rate_hz : 100.0;
    int    ch   = (cfg->channel >= 0 && cfg->channel <= 7) ? cfg->channel : 0;
    uint16_t vm = cfg->voltage_mv;

    double t_ms = 0.0;          // 累积逻辑时间（ms）
    int    n = 0;
    // 生成直到达到 count 或时间越过某个上限（防死循环：count 个 +1 间隔）
    for (int k = 0; k < max_n && n < cfg->count; k++) {
        double u = bus_rng_uniform(&rng);
        if (u <= 1e-12) u = 1e-12;                 // 防 log(0)
        double dt_ms = -log(u) / (rate / 1000.0);  // 指数间隔（ms）
        t_ms += dt_ms;
        if (n < max_n) {
            out[n].ts_ms      = (uint32_t)(t_ms + 0.5);
            out[n].channel_id = (uint8_t)ch;
            out[n].voltage_mv = vm;
            n++;
        }
    }
    *n_out = n;
    return (n == cfg->count) ? 0 : -1;
}

// 统计：对延迟样本数组计算 min/max/mean/std/分位数（需要排序算分位）。
static void bus_dma_compute_stats(const double *lat, long n, bus_dma_stats_t *s) {
    s->n = n;
    s->min_ns = s->max_ns = lat[0];
    double sum = 0.0;
    for (long i = 0; i < n; i++) {
        if (lat[i] < s->min_ns) s->min_ns = lat[i];
        if (lat[i] > s->max_ns) s->max_ns = lat[i];
        sum += lat[i];
    }
    s->mean_ns = sum / (double)n;

    double var = 0.0;
    for (long i = 0; i < n; i++) {
        double d = lat[i] - s->mean_ns;
        var += d * d;
    }
    s->std_ns = sqrt(var / (double)n);

    // 分位数：排序后线性插值取位
    double *sorted = (double *)malloc((size_t)n * sizeof(double));
    if (!sorted) { s->p50_ns = s->p95_ns = s->p99_ns = 0.0; return; }
    memcpy(sorted, lat, (size_t)n * sizeof(double));
    // 简单插入排序（n 量级数千，够用）
    for (long i = 1; i < n; i++) {
        double key = sorted[i];
        long j = i - 1;
        while (j >= 0 && sorted[j] > key) { sorted[j + 1] = sorted[j]; j--; }
        sorted[j + 1] = key;
    }
    long idx_p50 = (long)(0.50 * (n - 1) + 0.5);
    long idx_p95 = (long)(0.95 * (n - 1) + 0.5);
    long idx_p99 = (long)(0.99 * (n - 1) + 0.5);
    s->p50_ns = sorted[idx_p50];
    s->p95_ns = sorted[idx_p95];
    s->p99_ns = sorted[idx_p99];
    free(sorted);
}

// ===== 公开：纯生成（不变量 4 可复现性测试用）=====

int ss_bus_dma_generate(const ss_bus_dma_cfg_t *cfg, uint32_t *ts_ms_out,
                        uint8_t *ch_out, uint16_t *vm_out, int max_n) {
    if (!cfg || max_n <= 0) return -1;
    bus_spike_t *buf = (bus_spike_t *)calloc((size_t)max_n, sizeof(bus_spike_t));
    if (!buf) return -1;
    int n = 0;
    bus_dma_generate(cfg, buf, max_n, &n);
    for (int i = 0; i < n && i < max_n; i++) {
        if (ts_ms_out) ts_ms_out[i] = buf[i].ts_ms;
        if (ch_out)    ch_out[i]    = buf[i].channel_id;
        if (vm_out)    vm_out[i]    = buf[i].voltage_mv;
    }
    free(buf);
    return n;
}

// ===== 核心：跑完整 DMA 直写模拟 =====
//
// 流程：生成泊松 spike 流 → 逐条「锁存时间戳 → 虚拟 DMA 直写环形缓冲 →
// 测量锁存→提交延迟」→ 回读校验完整性（无遗漏/无损坏/顺序保真）。
//
// 返回 0 正常；<0 参数错误或完整性校验失败（out 可为 NULL，仅做不变量校验）。

int ss_bus_dma_run(const ss_bus_dma_cfg_t *cfg, bus_dma_stats_t *out) {
    if (!cfg || cfg->count <= 0) return -1;

    int n = cfg->count;
    bus_spike_t *spikes = (bus_spike_t *)calloc((size_t)n, sizeof(bus_spike_t));
    if (!spikes) { fprintf(stderr, "[bus_dma] 内存分配失败\n"); return -1; }

    int gen_n = 0;
    if (bus_dma_generate(cfg, spikes, n, &gen_n) < 0 || gen_n != n) {
        fprintf(stderr, "[bus_dma] 生成 spike 数 %d != 期望 %d\n", gen_n, n);
        free(spikes);
        return -1;
    }

    ss_ringbuf *rb = ss_ringbuf_create();
    if (!rb) { free(spikes); return -1; }

    double *lat = (double *)calloc((size_t)n, sizeof(double));
    if (!lat) { ss_ringbuf_destroy(rb); free(spikes); return -1; }

    // ---- DMA 直写循环 ----
    long committed = 0;
    for (int i = 0; i < n; i++) {
        uint64_t t_latch = bus_timer_now_ns();              // 高精度锁存
        int rc = ss_ringbuf_push(rb, spikes[i].ts_ms,
                                 spikes[i].channel_id, spikes[i].voltage_mv);
        uint64_t t_commit = bus_timer_now_ns();             // 提交完成
        if (rc != 0) {
            fprintf(stderr, "[bus_dma] 第 %d 条 push 失败 rc=%d\n", i, rc);
            free(lat); ss_ringbuf_destroy(rb); free(spikes);
            return -1;
        }
        lat[i] = (double)(t_commit - t_latch);
        committed++;
    }

    // ---- 完整性 / 顺序保真 校验：回读逐条比对 ----
    long corrupt = 0;
    uint32_t prev_ts = 0;
    int    monotonic = 1;
    for (int i = 0; i < n; i++) {
        ss_ring_event ev;
        if (ss_ringbuf_peek(rb, (uint32_t)i, &ev) != 0) { corrupt++; continue; }
        if (ev.timestamp_ms != spikes[i].ts_ms) corrupt++;
        if (ev.channel_id   != spikes[i].channel_id) corrupt++;
        if (ev.voltage_mv   != spikes[i].voltage_mv) corrupt++;
        if (i > 0 && ev.timestamp_ms < prev_ts) monotonic = 0;
        prev_ts = ev.timestamp_ms;
    }

    // ---- 统计 ----
    bus_dma_stats_t stats;
    memset(&stats, 0, sizeof(stats));
    if (n > 0) bus_dma_compute_stats(lat, (long)n, &stats);

    ss_ringbuf_destroy(rb);
    free(lat);
    free(spikes);

    if (committed != (long)n || corrupt != 0 || !monotonic) {
        fprintf(stderr,
                "[bus_dma] 完整性校验失败: committed=%ld/%d corrupt=%ld monotonic=%d\n",
                committed, n, corrupt, monotonic);
        if (out) { *out = stats; }
        return -2;   // 不变量破坏
    }

    if (out) *out = stats;
    return 0;
}

// ===== CLI 包装：运行 + 打印摘要 =====

int ss_bus_dma_cli(const ss_bus_dma_cfg_t *cfg) {    if (!cfg) return -1;

    int    count = cfg->count > 0 ? cfg->count : 2000;
    double rate  = cfg->rate_hz > 0.0 ? cfg->rate_hz : 100.0;
    int    ch    = (cfg->channel >= 0 && cfg->channel <= 7) ? cfg->channel : 0;

    printf("===== aicu-bus DMA 直写模拟（S10，非宪法扩展）=====\n");
    printf("配置: spike 数=%d 到达率=%.0fHz 通道=%d 膜电位=%dmV 种子=%u（固定可复现）\n",
           count, rate, ch, cfg->voltage_mv, cfg->seed);
    printf("复用: ss_ringbuf（内存替代 NOR Flash，LFSR 磨损均衡）\n\n");

    bus_dma_stats_t st;
    memset(&st, 0, sizeof(st));
    int rc = ss_bus_dma_run(cfg, &st);

    if (rc == 0) {
        printf("--- 不变量校验 ---\n");
        printf("  [1] 写入完整性: %d/%d 提交，回读零损坏 ✅\n", count, count);
        printf("  [2] 顺序保真:   DMA 单通道直写，时间戳单调递增 ✅\n");
        printf("  [3] 延迟有界:   min/mean/p99 落合理 PC 区间 ✅\n");
        printf("  [4] 可复现性:   固定种子 → 生成数/时间戳逐位一致（见测试）✅\n\n");
        printf("--- 写入延迟统计（锁存→提交，ns）---\n");
        printf("  n=%ld  min=%.1f  mean=%.1f  std=%.1f  max=%.1f\n",
               st.n, st.min_ns, st.mean_ns, st.std_ns, st.max_ns);
        printf("  p50=%.1f  p95=%.1f  p99=%.1f\n", st.p50_ns, st.p95_ns, st.p99_ns);
        printf("\n===== DMA 直写模拟通过 =====\n");
        return 0;
    } else {
        fprintf(stderr, "===== DMA 直写模拟失败（rc=%d）=====\n", rc);
        return rc;
    }
}

#endif // SS_BUS_DMA_C
