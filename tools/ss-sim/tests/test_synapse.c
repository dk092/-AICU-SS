// tests/test_synapse.c — 突触权重钳制单元测试

#include "test_framework.h"
#include "aicu_synapse_interface.h"

extern void    aic_syn_hal_init(const struct aic_synapse_cfg *);
extern void    aic_syn_hal_fire(void);
extern int8_t  aic_syn_hal_get_weight(void);
extern void    aic_syn_hal_set_weight(int8_t);

// ---- test_syn_weight_clamp_positive ----
void test_syn_weight_clamp_positive(void) {
    printf("test_syn_weight_clamp_positive\n");
    aic_syn_hal_set_weight(100);
    int8_t w = aic_syn_hal_get_weight();
    TEST_ASSERT(w == 7);
    printf("  set_weight(+100) → %d (期望 +7)\n", w);
    TEST_SUMMARY();
}

// ---- test_syn_weight_clamp_negative ----
void test_syn_weight_clamp_negative(void) {
    printf("test_syn_weight_clamp_negative\n");
    aic_syn_hal_set_weight(-100);
    int8_t w = aic_syn_hal_get_weight();
    TEST_ASSERT(w == -7);
    printf("  set_weight(-100) → %d (期望 -7)\n", w);
    TEST_SUMMARY();
}

// ---- test_syn_weight_boundary ----
void test_syn_weight_boundary(void) {
    printf("test_syn_weight_boundary\n");
    // +7 应保持 +7
    aic_syn_hal_set_weight(7);
    TEST_ASSERT(aic_syn_hal_get_weight() == 7);
    // +8 应钳到 +7
    aic_syn_hal_set_weight(8);
    TEST_ASSERT(aic_syn_hal_get_weight() == 7);
    // -7 应保持 -7
    aic_syn_hal_set_weight(-7);
    TEST_ASSERT(aic_syn_hal_get_weight() == -7);
    // -8 应钳到 -7
    aic_syn_hal_set_weight(-8);
    TEST_ASSERT(aic_syn_hal_get_weight() == -7);
    TEST_SUMMARY();
}

// ---- test_syn_init_clamp ----
void test_syn_init_clamp(void) {
    printf("test_syn_init_clamp\n");
    // init 时传入超范围 weight
    struct aic_synapse_cfg scfg = { .weight = 50, .unit_current = 1.0f };
    aic_syn_hal_init(&scfg);
    TEST_ASSERT(aic_syn_hal_get_weight() == 7);

    scfg.weight = -50;
    aic_syn_hal_init(&scfg);
    TEST_ASSERT(aic_syn_hal_get_weight() == -7);

    scfg.weight = 127;
    aic_syn_hal_init(&scfg);
    TEST_ASSERT(aic_syn_hal_get_weight() == 7);

    scfg.weight = -128;
    aic_syn_hal_init(&scfg);
    TEST_ASSERT(aic_syn_hal_get_weight() == -7);
    TEST_SUMMARY();
}

void test_synapse_all(void) {
    printf("===== 突触权重钳制测试 =====\n");
    test_syn_weight_clamp_positive();
    test_syn_weight_clamp_negative();
    test_syn_weight_boundary();
    test_syn_init_clamp();
}
