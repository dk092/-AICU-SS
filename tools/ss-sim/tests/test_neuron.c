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

// ---- test_lif_rearm_without_reset ----
// T5d（审计 F2）的单元级对应：全程不调 aic_hal_reset，验证默认 HAL 自身的
// 可重新武装能力（单启动种子底线属性）。
// 协议（与 cert-suite T5d 一致）：2.8V 阶跃 × 0.2s → 0V 静默 × 0.05s(>τ) →
// 2.8V 阶跃 × 0.2s。
// 断言：刺激一 ≥1 次 spike；静默期 0 spike（膜电位自行回落）；刺激二 ≥1 次
// spike（漏电+自复位完成重新武装，无需外部 reset）。
void test_lif_rearm_without_reset(void) {
    printf("test_lif_rearm_without_reset\n");
    struct aic_neuron_cfg cfg = { .tau = 0.01f, .threshold = 2.0f, .reset_level = 0.0f, .dt = TEST_DT };
    aic_hal_init(&cfg);

    int spikes_p1 = 0, spikes_gap = 0, spikes_p2 = 0;

    for (int i = 0; i < 200; i++) {          // 0.2s 超阈阶跃
        aic_hal_feed_input(2.8f);
        if (aic_hal_check_spike()) spikes_p1++;
    }
    for (int i = 0; i < 50; i++) {           // 0.05s 静默（> τ = 0.01s）
        aic_hal_feed_input(0.0f);
        if (aic_hal_check_spike()) spikes_gap++;
    }
    for (int i = 0; i < 200; i++) {          // 第二次同等阶跃
        aic_hal_feed_input(2.8f);
        if (aic_hal_check_spike()) spikes_p2++;
    }

    printf("  spikes: p1=%d gap=%d p2=%d\n", spikes_p1, spikes_gap, spikes_p2);
    TEST_ASSERT(spikes_p1 >= 1);   // 刺激一响应
    TEST_ASSERT(spikes_gap == 0);  // 间隔期静默（膜电位回落）
    TEST_ASSERT(spikes_p2 >= 1);   // 刺激二再发放（可重新武装）
    TEST_SUMMARY();
}

// ---- 汇总入口 ----
void test_neuron_all(void) {
    printf("===== LIF 神经元测试 =====\n");
    test_lif_steady_state();
    test_lif_spike_count();
    test_lif_reset();
    test_lif_no_spike_below_threshold();
    test_lif_rearm_without_reset();
}
