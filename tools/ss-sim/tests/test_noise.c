// tests/test_noise.c — 噪声/chatter 基线实验内核单元测试（审计 F11）
//
// 锁定 ss_noise.c 实验内核的三个不变量：
//   1. 无噪参考确定性：5s → 125 spikes（对齐 cert T2 基线 25/周期 × 5），
//      首 spike 延迟落在 T2 基线 9.0ms 邻域；
//   2. 阈下稳定：1.6V（threshold−0.4V）+ ±50mV 噪声 → 0 误 spike；
//   3. 可复现性：同种子两次有噪运行 spike 计数一致（固定种子 42）。
//
// 注：与 test_dual.c 同一模式——单 TU include ss_noise.c，直接访问其
// static 内部接口（实验内核测试不经过公共 API 打印路径，只验不变量）。

#include "test_framework.h"
#include "aicu_neuron_interface.h"
#include "../ss_noise.c"

void test_noise_reference_baseline(void) {
    printf("test_noise_reference_baseline\n");
    noise_rng_t rng;
    noise_rng_init(&rng, 42);
    noise_trial_t t;
    noise_run_trial(&t, 5.0f, 0.0f, &rng, 0);
    printf("  total=%d periods=%d first_spike=%.1fms\n",
           t.total_spikes, t.periods, t.first_spike_ms);
    TEST_ASSERT(t.total_spikes == 125);          // cert T2 基线：25/周期 × 5
    TEST_ASSERT(t.periods == 5);
    TEST_ASSERT(t.first_spike_ms >= 0.0f && t.first_spike_ms <= 20.0f); // T2b 基线 9.0ms 邻域
    TEST_SUMMARY();
}

void test_noise_subthreshold_stability(void) {
    printf("test_noise_subthreshold_stability\n");
    noise_rng_t rng;
    noise_rng_init(&rng, 42);
    int false_total = 0;
    for (int i = 0; i < 10; i++) {
        false_total += noise_run_subtrial(1.6f, 0.05f, 5.0f, &rng);
    }
    printf("  false_spikes=%d / 10 trials\n", false_total);
    TEST_ASSERT(false_total == 0);   // 漏电+静息对 ±50mV 噪声免疫
    TEST_SUMMARY();
}

void test_noise_determinism(void) {
    printf("test_noise_determinism\n");
    noise_rng_t r1, r2;
    noise_rng_init(&r1, 42);
    noise_rng_init(&r2, 42);
    noise_trial_t a, b;
    noise_run_trial(&a, 5.0f, 0.05f, &r1, 0);
    noise_run_trial(&b, 5.0f, 0.05f, &r2, 0);
    printf("  same seed → a=%d b=%d\n", a.total_spikes, b.total_spikes);
    TEST_ASSERT(a.total_spikes == b.total_spikes);  // 固定种子可复现
    TEST_SUMMARY();
}

// ---- 汇总入口 ----
void test_noise_all(void) {
    printf("===== 噪声基线实验内核测试 =====\n");
    test_noise_reference_baseline();
    test_noise_subthreshold_stability();
    test_noise_determinism();
}
