// tests/test_mismatch.c — Device Mismatch 制造公差模拟单元测试
//
// 固定种子 42，每次都产生相同的随机抖动序列。
// 跑 100 次 mismatch（每次重新 init），每次喂阶跃 2.8V → 测 spike 延迟。
// 统计 spike 延迟的均值和标准差，验证即便注入 ±5%τ / ±10mV threshold / ±5mV 失调 / ±2% reset
// 的制造公差后：
//   1. 几乎所有 trial 都 spike 了（≥ 95%）—— 硬件公差不会让 threshold 永远跨不过
//   2. spike 延迟均值仍然在物理合理范围内（≤ 5τ = 50ms）—— T1 物理不变量仍然成立
//   3. spike 延迟标准差 ≤ 20ms —— 公差引入的离散度合理（不会一个 wafer 快一个 wafer 慢）
//
// 注：本测试只验证制造公差下 T1（spike 延迟）物理不变量。T2/T3/T4
//     由 cert-suite 的固定阈值刺激验证，mismatch 默认关闭，互不影响。

#include "test_framework.h"
#include "aicu_neuron_interface.h"

// ---- 外部 HAL / mismatch 扩展声明（由 run_tests.c 的 include 提供实现）----
extern void   aic_hal_init(const struct aic_neuron_cfg *);
extern void   aic_hal_feed_input(float);
extern int    aic_hal_check_spike(void);
extern void   aic_ss_set_mismatch(float, float, float, float, unsigned int);

void test_mismatch_spike_delay_stability(void) {
    printf("test_mismatch_spike_delay_stability\n");

    const int TRIALS   = 100;
    const float TAU    = 0.01f;     // 10ms
    const float THRESH = 2.0f;      // 2V
    const float STEP   = 2.8f;      // 阶跃电压（高于 threshold，保证能触发 spike）
    const float DT     = 0.001f;    // 1ms

    // 开启 mismatch：τ ±5%、threshold ±10mV、失调 ±5mV、reset ±2%
    // 固定种子 42，保证每次跑结果一致
    aic_ss_set_mismatch(0.05f, 10.0f, 5.0f, 0.02f, 42);

    int   spike_count = 0;
    float delays[TRIALS];

    for (int trial = 0; trial < TRIALS; trial++) {
        // 每次重新 init → 注入新的随机抖动
        struct aic_neuron_cfg cfg = { .tau = TAU, .threshold = THRESH, .reset_level = 0.0f, .dt = DT };
        aic_hal_init(&cfg);

        // 喂阶跃直到 spike 或超时
        int spike_step = -1;
        for (int step = 0; step < 500 && spike_step < 0; step++) {
            aic_hal_feed_input(STEP);
            if (aic_hal_check_spike()) spike_step = step;
        }

        if (spike_step >= 0) {
            delays[spike_count++] = (float)spike_step * DT;
        }
    }

    // 统计均值
    float mean = 0.0f;
    for (int i = 0; i < spike_count; i++) mean += delays[i];
    if (spike_count > 0) mean /= (float)spike_count;

    // 统计标准差
    float stddev = 0.0f;
    for (int i = 0; i < spike_count; i++) {
        stddev += (delays[i] - mean) * (delays[i] - mean);
    }
    if (spike_count > 0) stddev = sqrtf(stddev / (float)spike_count);

    printf("  spike_count=%d/%d  mean=%.3fs  stddev=%.3fs\n",
           spike_count, TRIALS, mean, stddev);

    // 断言 1：几乎所有 trial 都 spike 了（≥ 95%）
    TEST_ASSERT(spike_count >= TRIALS * 0.95f);
    // 断言 2：spike 延迟均值仍然在物理合理范围内（≤ 5τ = 50ms）—— T1 不变量
    TEST_ASSERT(mean <= 0.050f);
    // 断言 3：spike 延迟标准差 ≤ 20ms —— 公差引入的离散度合理
    TEST_ASSERT(stddev <= 0.020f);

    // 关闭 mismatch 防止影响后续测试
    aic_ss_set_mismatch(0, 0, 0, 0, 0);
    TEST_SUMMARY();
}

// ---- 汇总入口 ----
void test_mismatch_all(void) {
    printf("===== Device Mismatch 制造公差模拟测试 =====\n");
    test_mismatch_spike_delay_stability();
}
