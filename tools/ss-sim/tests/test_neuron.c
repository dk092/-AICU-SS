// tests/test_neuron.c — LIF 神经元行为单元测试
//
// 不加载动态库（无 gcc 环境也能读代码）。run_tests.c 里直接 include 本文件
// 后调用 test_neuron_all() 即可。

#include "test_framework.h"
#include "aicu_neuron_interface.h"

// ---- 外部 HAL 声明（链接时由 run_tests.c 的 include 提供实现）----
extern void   aic_hal_init(const struct aic_neuron_cfg *);
extern void   aic_hal_feed_input(float);
extern int    aic_hal_check_spike(void);
extern void   aic_hal_reset(void);
extern float  aic_hal_read_membrane(void);

// 公共 dt（各测试用）
#define TEST_DT  0.001f

// ---- test_lif_steady_state ----
// feed_input(2.5V) 足够久 → membrane 应接近 2.5V（稳态 v_∞ = input_voltage）
void test_lif_steady_state(void) {
    printf("test_lif_steady_state\n");
    struct aic_neuron_cfg cfg = { .tau = 0.01f, .threshold = 10.0f, .reset_level = 0.0f, .dt = TEST_DT };
    aic_hal_init(&cfg);

    // 10s 稳态 → 10000 步
    for (int i = 0; i < 10000; i++) {
        aic_hal_feed_input(2.5f);
        (void)aic_hal_check_spike();
    }

    float v = aic_hal_read_membrane();
    TEST_ASSERT_NEAR(v, 2.5f, 0.05f);  // 容差 50mV
    TEST_SUMMARY();
}

// ---- test_lif_spike_count ----
// feed_input(3.0V) 跑 1s（1000 步）→ spike 次数应为 ≈ threshold crossing 理论次数
// 理论：稳态 v=3V，threshold=2V 必然被越过，spike 后复位到 reset_level=0V 再充电
// tau=0.01s → 每 0.01s 充到 3V 的 63% → 过 threshold=2V 的时间 ≈ -tau*ln(1-2/3) ≈ 0.011s
// 所以 1s 内 spike ≈ 90 次（容差较大因为 dt 离散化）
void test_lif_spike_count(void) {
    printf("test_lif_spike_count\n");
    struct aic_neuron_cfg cfg = { .tau = 0.01f, .threshold = 2.0f, .reset_level = 0.0f, .dt = TEST_DT };
    aic_hal_init(&cfg);

    int spikes = 0;
    for (int i = 0; i < 1000; i++) {
        aic_hal_feed_input(3.0f);
        if (aic_hal_check_spike()) {
            spikes++;
            aic_hal_reset();
        }
    }

    // 理论 ≈ 90 次；容差 ±30（dt 离散化 + spike 后 reset 的时序）
    TEST_ASSERT(spikes >= 30 && spikes <= 150);
    printf("  spike count = %d\n", spikes);
    TEST_SUMMARY();
}

// ---- test_lif_reset ----
// 触发 spike 后，read_membrane() 应 ≈ reset_level
void test_lif_reset(void) {
    printf("test_lif_reset\n");
    struct aic_neuron_cfg cfg = { .tau = 0.01f, .threshold = 2.0f, .reset_level = 0.0f, .dt = TEST_DT };
    aic_hal_init(&cfg);

    // 喂足够大的输入让 spike 触发
    for (int i = 0; i < 200; i++) {
        aic_hal_feed_input(5.0f);
        if (aic_hal_check_spike()) {
            float v = aic_hal_read_membrane();
            TEST_ASSERT_NEAR(v, cfg.reset_level, 0.01f);
            aic_hal_reset();
            break;
        }
    }
    TEST_SUMMARY();
}

// ---- test_lif_no_spike_below_threshold ----
// feed_input(1.0V) 跑 5s（5000 步）→ spike 全程应为 0
void test_lif_no_spike_below_threshold(void) {
    printf("test_lif_no_spike_below_threshold\n");
    struct aic_neuron_cfg cfg = { .tau = 0.01f, .threshold = 2.0f, .reset_level = 0.0f, .dt = TEST_DT };
    aic_hal_init(&cfg);

    int spikes = 0;
    for (int i = 0; i < 5000; i++) {
        aic_hal_feed_input(1.0f);  // 稳态 1V < threshold 2V
        if (aic_hal_check_spike()) {
            spikes++;
        }
    }

    TEST_ASSERT(spikes == 0);
    TEST_SUMMARY();
}

// ---- 汇总入口 ----
void test_neuron_all(void) {
    printf("===== LIF 神经元测试 =====\n");
    test_lif_steady_state();
    test_lif_spike_count();
    test_lif_reset();
    test_lif_no_spike_below_threshold();
}
