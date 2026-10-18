// ss_noise.c — 噪声/chatter 基线实验实现（ss-sim 扩展，非宪法）
//
// 审计 F11：aic_ss_set_mismatch（τ±5% / threshold±10mV / 失调±5mV /
// reset±2%）工具已具备，v2 §5.2-5 的实验只差执行。本文件执行它，并把
// ±0.05V 刺激噪声（输入域）一并纳入，产出 T5b 判据校准数据。
//
// 五组实验（同一 constitution v0.1 全局 HAL，刺激参数对齐 cert T2）：
//   R  参考      ：无噪正弦 × 1 次 → 基线 spike 计数（预期 125 = 25/周期 × 5）
//   A  输入噪声  ：±0.05V 高斯刺激噪声 × N 次（固定种子）→ 计数偏差统计
//   B  制造公差  ：aic_ss_set_mismatch(τ±5%/th±10mV/失调±5mV/reset±2%)
//                  × N 次（每次 init 注入新抖动）→ 计数偏差统计
//   C  阈下稳定  ：1.6V（低于 threshold 0.4V）+ ±0.05V 噪声 × N 次
//                  → 验证零误 spike（漏电 + 静息对噪声的免疫；v0.5 番茄灯
//                  锚点的"零输入行为"基线）
//   AB 组合场景  ：±0.05V 噪声 + 制造公差同时注入 × N 次（F11 §3-2 行动项，
//                  v0.5 补测）。**插在 C 之后**：R/A/B/C 共用同一 LCG 流，
//                  中间插组会改变其后组的抽样；排末尾保证 F11 既有四组
//                  数字逐字可复现。AB 与 A/B 随机流错位不影响组间对比
//                  （各组均为独立大样本统计，比较的是分布而非逐位抽样）。
//
// 判读约定：驱动循环与 cert T2 完全一致（feed_input → check_spike →
// spike 则 aic_hal_reset），保证测得数字与 T2 基线（25 spike/周期、
// 首 spike 延迟 9.0ms）同基准可比。

#ifndef SS_NOISE_C
#define SS_NOISE_C

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "aicu_neuron_interface.h"
#include "ss_noise.h"

// mismatch 扩展接口（ss_neuron.c 提供，非宪法）
void aic_ss_set_mismatch(float tau_stddev, float threshold_mv,
                         float threshold_ov_mv, float reset_pct,
                         unsigned int seed);

// ===== 可复现随机源（LCG + Box-Muller，不依赖 libc rand 实现差异）=====

typedef struct {
    unsigned long long state;
} noise_rng_t;

static void noise_rng_init(noise_rng_t *rng, unsigned int seed) {
    rng->state = (unsigned long long)seed * 6364136223846793005ULL + 1442695040888963407ULL;
    if (rng->state == 0) rng->state = 1;  // LCG 状态不为 0
}

// LCG → [0, 1)
static float noise_rng_uniform(noise_rng_t *rng) {
    rng->state = rng->state * 6364136223846793005ULL + 1442695040888963407ULL;
    return (float)((rng->state >> 33) & 0x7FFFFFFF) / (float)0x7FFFFFFF;
}

// Box-Muller：标准正态（均值 0、标准差 1）
static float noise_rng_gauss(noise_rng_t *rng) {
    float u1 = noise_rng_uniform(rng);
    float u2 = noise_rng_uniform(rng);
    if (u1 < 1e-7f) u1 = 1e-7f;  // 防 log(0)
    return sqrtf(-2.0f * logf(u1)) * cosf(2.0f * 3.14159265358979f * u2);
}

// ===== 实验参数（对齐 cert T2；duration 可调，周期数随之推导）=====

#define NOISE_TAU       0.01f
#define NOISE_THRESHOLD 2.0f
#define NOISE_RESET     0.0f
#define NOISE_DT        0.001f
#define NOISE_SINE_AMP  1.15f
#define NOISE_SINE_OFF  1.65f
#define NOISE_SINE_FREQ 1.0f
#define NOISE_MAX_PERIODS 16
#define NOISE_STEPS_PER_PERIOD 1000   // 1.0s / dt

// 单次试验结果
typedef struct {
    int   total_spikes;
    int   per_period[NOISE_MAX_PERIODS];
    int   periods;           // 实际覆盖的完整周期数
    float first_spike_ms;    // 输入首次越阈后首个 spike 延迟（-1 = 无 spike）
} noise_trial_t;

// 跑一次 T2 同构正弦仿真（驱动循环与 cert T2 一致：reset-on-spike）。
// noise_v > 0 时给刺激叠加高斯噪声（每步采样）；mismatch_seed > 0 时
// 经 aic_ss_set_mismatch 注入制造公差（每次 init 抖动一次）。
static void noise_run_trial(noise_trial_t *out, float duration_s, float noise_v,
                            noise_rng_t *rng, unsigned int mismatch_seed) {
    int steps = (int)(duration_s / NOISE_DT);
    int periods = steps / NOISE_STEPS_PER_PERIOD;
    if (periods > NOISE_MAX_PERIODS) periods = NOISE_MAX_PERIODS;
    if (periods < 1) periods = 1;

    struct aic_neuron_cfg cfg = {
        .tau = NOISE_TAU, .threshold = NOISE_THRESHOLD,
        .reset_level = NOISE_RESET, .dt = NOISE_DT
    };

    if (mismatch_seed > 0) {
        aic_ss_set_mismatch(0.05f, 10.0f, 5.0f, 0.02f, mismatch_seed);
    } else {
        aic_ss_set_mismatch(0, 0, 0, 0, 0);
    }
    aic_hal_init(&cfg);

    memset(out, 0, sizeof(*out));
    out->periods = periods;
    out->first_spike_ms = -1.0f;

    int cross_idx = -1;  // 输入首次越阈的步索引（含噪输入）
    for (int i = 0; i < steps; i++) {
        float t = (float)i * NOISE_DT;
        float v = NOISE_SINE_OFF + NOISE_SINE_AMP * sinf(2.0f * 3.14159265358979f * NOISE_SINE_FREQ * t);
        if (noise_v > 0.0f) v += noise_rng_gauss(rng) * noise_v;

        if (cross_idx < 0 && v > NOISE_THRESHOLD) cross_idx = i;

        aic_hal_feed_input(v);
        if (aic_hal_check_spike()) {
            int p = i / NOISE_STEPS_PER_PERIOD;
            if (p >= 0 && p < periods) out->per_period[p]++;
            out->total_spikes++;
            if (out->first_spike_ms < 0.0f && cross_idx >= 0) {
                out->first_spike_ms = ((float)i - (float)cross_idx) * NOISE_DT * 1000.0f;
            }
            aic_hal_reset();  // 与 cert T2 驱动循环一致
        }
    }
    aic_ss_set_mismatch(0, 0, 0, 0, 0);  // 收尾：恢复默认（向后兼容）
}

// 打印一组试验的统计（与参考计数对比；ref_total 按实际周期数缩放）。
// 返回该组最大偏差（带符号），供调用方补打其他口径的判据行。
static float noise_report_group(const char *name, const noise_trial_t *trials,
                                int n, int ref_total, float budget_pct) {
    int    count_min = trials[0].total_spikes, count_max = trials[0].total_spikes;
    float  sum_dev = 0.0f, max_dev = 0.0f;
    int    period_min = trials[0].per_period[0], period_max = trials[0].per_period[0];
    float  first_sum = 0.0f; int first_n = 0;

    for (int i = 0; i < n; i++) {
        if (trials[i].total_spikes < count_min) count_min = trials[i].total_spikes;
        if (trials[i].total_spikes > count_max) count_max = trials[i].total_spikes;
        float dev = ((float)trials[i].total_spikes - (float)ref_total) / (float)ref_total * 100.0f;
        sum_dev += dev;
        if (fabsf(dev) > fabsf(max_dev)) max_dev = dev;
        for (int p = 0; p < trials[i].periods; p++) {
            if (trials[i].per_period[p] < period_min) period_min = trials[i].per_period[p];
            if (trials[i].per_period[p] > period_max) period_max = trials[i].per_period[p];
        }
        if (trials[i].first_spike_ms >= 0.0f) { first_sum += trials[i].first_spike_ms; first_n++; }
    }

    float mean_count = 0.0f;
    for (int i = 0; i < n; i++) mean_count += (float)trials[i].total_spikes;
    mean_count /= (float)n;

    printf("  %-10s n=%d  spike 计数 %d~%d（均值 %.1f，参考 %d）\n",
           name, n, count_min, count_max, mean_count, ref_total);
    printf("  %-10s 偏差: 均值 %+.1f%% / 最大 %+.1f%%   per-period 极差 %d~%d",
           "", sum_dev / (float)n, max_dev, period_min, period_max);
    if (first_n > 0) printf("   首 spike 延迟均值 %.1fms", first_sum / (float)first_n);
    printf("\n");
    if (budget_pct > 0.0f) {
        printf("  %-10s T5b ≤%.0f%% 判据: %s（最大偏差 %.1f%%）\n\n", "",
               budget_pct,
               fabsf(max_dev) <= budget_pct ? "余量内成立" : "超出，需校准",
               max_dev);
    }
    return max_dev;
}

// 阈下稳定试验：恒定 sub_v（低于 threshold）+ 噪声，跑一次 duration_s，
// 返回误 spike 次数。
static int noise_run_subtrial(float sub_v, float noise_v, float duration_s,
                              noise_rng_t *rng) {
    int steps = (int)(duration_s / NOISE_DT);
    struct aic_neuron_cfg cfg = {
        .tau = NOISE_TAU, .threshold = NOISE_THRESHOLD,
        .reset_level = NOISE_RESET, .dt = NOISE_DT
    };
    aic_ss_set_mismatch(0, 0, 0, 0, 0);
    aic_hal_init(&cfg);

    int false_spikes = 0;
    for (int i = 0; i < steps; i++) {
        float v = sub_v;
        if (noise_v > 0.0f) v += noise_rng_gauss(rng) * noise_v;
        aic_hal_feed_input(v);
        if (aic_hal_check_spike()) { false_spikes++; aic_hal_reset(); }
    }
    return false_spikes;
}

int ss_noise_run(const ss_noise_cfg_t *cfg) {
    if (!cfg || cfg->trials < 1 || cfg->noise_v < 0.0f || cfg->duration_s <= 0.0f) {
        return -1;
    }

    int n = cfg->trials;
    printf("===== 噪声/chatter 基线实验（审计 F11 / v2 §5.2-5，非宪法扩展）=====\n");
    printf("刺激（对齐 cert T2）: 1Hz 正弦 amp=%.2fV offset=%.2fV, tau=%.3fs, threshold=%.2fV, dt=%.4fs\n",
           NOISE_SINE_AMP, NOISE_SINE_OFF, NOISE_TAU, NOISE_THRESHOLD, NOISE_DT);
    printf("试验: N=%d/组  输入噪声=±%.0fmV  时长=%.1fs/次  种子=%u（固定可复现）\n\n",
           n, cfg->noise_v * 1000.0f, cfg->duration_s, cfg->seed);

    noise_trial_t *trials = (noise_trial_t *)calloc((size_t)n, sizeof(noise_trial_t));
    if (!trials) {
        fprintf(stderr, "[错误] 内存分配失败\n");
        return -1;
    }

    noise_rng_t rng;
    noise_rng_init(&rng, cfg->seed);

    // ---- R：参考（无噪）----
    noise_run_trial(&trials[0], cfg->duration_s, 0.0f, &rng, 0);
    int ref_total = trials[0].total_spikes;
    printf("--- R 参考（无噪）---\n");
    printf("  总 spike=%d（预期 25/周期 × %d 周期）  per-period:", ref_total, trials[0].periods);
    for (int p = 0; p < trials[0].periods; p++) printf(" %d", trials[0].per_period[p]);
    printf("  首 spike 延迟 %.1fms（T2 基线 9.0ms）\n\n", trials[0].first_spike_ms);

    // ---- A：输入噪声 ±noise_v ----
    printf("--- A 输入域噪声（刺激叠加 ±%.0fmV 高斯）---\n", cfg->noise_v * 1000.0f);
    for (int i = 0; i < n; i++) {
        noise_run_trial(&trials[i], cfg->duration_s, cfg->noise_v, &rng, 0);
    }
    noise_report_group("A 输入噪声", trials, n, ref_total, 10.0f);

    // ---- B：制造公差（每次 init 注入新抖动，模拟不同"样品"）----
    printf("--- B 制造公差（τ±5%% / threshold±10mV / 失调±5mV / reset±2%%）---\n");
    for (int i = 0; i < n; i++) {
        noise_run_trial(&trials[i], cfg->duration_s, 0.0f, &rng, cfg->seed + (unsigned int)i);
    }
    noise_report_group("B 制造公差", trials, n, ref_total, 10.0f);

    // ---- C：阈下稳定（恒定 1.6V + 噪声 → 零误 spike）----
    printf("--- C 阈下稳定（恒定 1.6V = threshold−0.4V + ±%.0fmV 噪声 × %d 次）---\n",
           cfg->noise_v * 1000.0f, n);
    int false_total = 0;
    for (int i = 0; i < n; i++) {
        false_total += noise_run_subtrial(1.6f, cfg->noise_v, cfg->duration_s, &rng);
    }
    printf("  误 spike = %d / %d 次试验（预期 0：漏电+静息对 ±%.0fmV 噪声免疫）\n",
           false_total, n, cfg->noise_v * 1000.0f);
    printf("  → C %s\n\n", false_total == 0 ? "PASS（无阈下 chatter）" : "FAIL（存在阈下误发放）");

    // ---- AB：组合场景（输入噪声 + 制造公差同时注入；F11 §3-2 行动项）----
    // 排在 C 之后：不动 R/A/B/C 的随机流（见文件头说明），F11 既有数字
    // 逐字可复现。mismatch 种子策略与 B 相同（seed+i，每次 init 新抖动），
    // 噪声幅度与 A 相同（±50mV）。
    printf("--- AB 组合（±%.0fmV 噪声 + τ±5%%/th±10mV/失调±5mV/reset±2%% 同时注入）---\n",
           cfg->noise_v * 1000.0f);
    for (int i = 0; i < n; i++) {
        noise_run_trial(&trials[i], cfg->duration_s, cfg->noise_v, &rng, cfg->seed + (unsigned int)i);
    }
    float ab_max = noise_report_group("AB 组合", trials, n, ref_total, 30.0f);
    printf("  %-10s T5b-1 最严 ≤10%% 口径（仅背书输入噪声单因素）: %s（最大偏差 %.1f%%）\n",
           "", fabsf(ab_max) <= 10.0f ? "余量内成立" : "超出（组合场景不在 T5b-1 单因素背书范围）",
           ab_max);
    printf("  %-10s → 组合场景由 T5b-2 放宽版 ≤30%% 判据覆盖（cert t5b2 同口径双路径 max +16.0%%）\n\n", "");

    printf("===== 实验结束（mismatch 已恢复关闭，默认路径零变化）=====\n");
    free(trials);
    return 0;
}

#endif // SS_NOISE_C
