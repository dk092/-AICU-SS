// tests/test_dual.c — 双阈值 + 不应期实验核单元测试
//
// 覆盖 v0.5 草案三个新机制的 PC 先行语义（ss_dual.c，非宪法）：
//   1. T5a 慢扫描免疫：慢扫描刺激下双阈值不 chatter，单阈值对照 chatter
//   2. 可重新武装性：脉冲 spike 后输入撤离，膜电位漏电跌破 VT- → 恢复武装
//      （依赖 reset_level 非地板修正——审计 F3 的实验核对应项）
//   3. T5c 不应期：spike 后持续超阈输入，refractory 内只发放一次
//   4. 积分数学一致：弱刺激（无 spike）下与 v0.1 全局 HAL 的膜电位轨迹逐项相等
//      —— 证明实验核没有引入不同的 LIF 数学
//   5. reset 纪律证明：reset_level < VT- 时滞回退化（chatter 回归），
//      证明"机制 A 下 reset >= VT-"（ORG_EVOLUTION_PLAN §三）的必要性
//
// 注：刺激设计必须显著超过 VT+（LIF 渐近不可达——输入恰好等于阈值对应
//     稳态电压时，Euler 积分永远差一点，摸不到阈值）。

#include "test_framework.h"
#include "../ss_dual.c"

// ---- v0.1 全局 HAL（由 run_tests.c include 链提供实现，用于数学对拍）----
extern void   aic_hal_init(const struct aic_neuron_cfg *);
extern void   aic_hal_feed_input(float);
extern int    aic_hal_check_spike(void);
extern float  aic_hal_read_membrane(void);

// ---- 单阈值对照模型（v0.1 语义：spike 后立即重新武装，armed 恒真）----
// 与 ss_neuron.c 的 aic_ss_neuron_step 同一公式，用于 chatter 对照。
// 不能以"退化 cfg"（vt_lo=reset=0）表达单阈值——有输入时 membrane > 0
// 永远不满足 <= vt_lo，spike 后反而锁死，与单阈值语义相反。
typedef struct {
    float membrane;
    long  spikes;
} single_lif_t;

static void single_lif_step(single_lif_t *m, float voltage, float tau,
                            float vt, float reset, float dt) {
    m->membrane += dt * (-(m->membrane - 0.0f) / tau + voltage / tau);
    if (m->membrane < 0.0f) m->membrane = 0.0f;
    if (m->membrane >= vt) {
        m->membrane = reset;
        m->spikes++;
    }
}

static aic_dual_cfg_t make_cfg(float tau, float vt_hi, float vt_lo,
                               float reset, float dt, float refr) {
    aic_dual_cfg_t c;
    c.tau = tau; c.v_thresh_hi = vt_hi; c.v_thresh_lo = vt_lo;
    c.reset_level = reset; c.v_rest = 0.0f; c.dt = dt; c.refractory = refr;
    return c;
}

// 1. T5a 慢扫描免疫：0→4V→0 线性扫描（20s 周期，峰值显著超阈）
static void test_dual_hysteresis_slow_scan(void) {
    printf("test_dual_hysteresis_slow_scan\n");

    aic_dual_cfg_t cfg_good = make_cfg(1.0f, 2.0f, 1.8f, 1.85f, 0.001f, 0.0f);
    aic_dual_state_t st_dual;
    aic_dual_init(&st_dual, &cfg_good);

    single_lif_t single = {0.0f, 0};

    for (int i = 0; i < 20000; i++) {
        float t = (float)i * 0.001f;
        // 三角波：0→4.0（前 10s）→0（后 10s）
        float v = (t < 10.0f) ? (0.40f * t) : (4.0f - 0.40f * (t - 10.0f));
        aic_dual_step(&st_dual, v, 0);
        single_lif_step(&single, v, 1.0f, 2.0f, 0.0f, 0.001f);
    }

    // 双阈值：上升沿仅 1 次 spike（spike 后待武装，输入撤离后才恢复）
    TEST_ASSERT((int)st_dual.spike_count == 1);
    // 单阈值对照：输入 > VT+ 的窗口内 spike→reset→立即再武装→再次 spike
    TEST_ASSERT(single.spikes >= 3);
}

// 2. 可重新武装性：脉冲 spike 后输入撤离 → 漏电跌破 VT- → 恢复武装
static void test_dual_rearm_after_pulse(void) {
    printf("test_dual_rearm_after_pulse\n");

    aic_dual_cfg_t cfg = make_cfg(0.01f, 2.0f, 1.8f, 1.85f, 0.001f, 0.0f);
    aic_dual_state_t st;
    aic_dual_init(&st, &cfg);

    // 50ms 2.8V 脉冲 → spike
    int spiked = 0;
    for (int i = 0; i < 50; i++) {
        aic_dual_step(&st, 2.8f, 0);
        if (st.spiked) spiked = 1;
    }
    TEST_ASSERT(spiked);
    TEST_ASSERT(!st.armed);   // spike 后进入待武装

    // 输入归零 2s：膜电位漏电衰减，应跌破 VT- 重新武装
    for (int i = 0; i < 2000; i++) aic_dual_step(&st, 0.0f, 0);
    TEST_ASSERT(st.armed);
    TEST_ASSERT(st.rearm_count >= 1);
}

// 3. T5c 不应期：spike 后持续 2.8V 超阈输入，0.5s refractory 内只发放一次
static void test_dual_refractory(void) {
    printf("test_dual_refractory\n");

    aic_dual_cfg_t cfg = make_cfg(0.01f, 2.0f, 1.8f, 1.85f, 0.001f, 0.5f);
    aic_dual_state_t st;
    aic_dual_init(&st, &cfg);

    float first_spike_t = -1.0f, second_spike_t = -1.0f;
    for (int i = 0; i < 800; i++) {   // 持续 2.8V 输入 0.8s
        float t = (float)i * 0.001f;
        aic_dual_step(&st, 2.8f, 0);
        if (st.spiked) {
            if (first_spike_t < 0.0f) first_spike_t = t;
            else if (second_spike_t < 0.0f) second_spike_t = t;
        }
    }
    TEST_ASSERT(first_spike_t >= 0.0f);
    TEST_ASSERT(second_spike_t >= 0.0f);
    // 两次 spike 间隔 >= refractory（0.5s）
    TEST_ASSERT(second_spike_t - first_spike_t >= 0.5f - 0.002f);
    TEST_ASSERT((int)st.spike_count == 2);   // 0.8s 内共 2 次（0.5s 不应期 + 恢复后 1 次）
}

// 4. 积分数学一致：弱刺激（0.05V，无 spike）下与 v0.1 全局 HAL 膜电位轨迹逐项相等
static void test_dual_integration_matches_v01(void) {
    printf("test_dual_integration_matches_v01\n");

    struct aic_neuron_cfg v01 = { .tau = 0.01f, .threshold = 2.0f, .reset_level = 0.0f, .dt = 0.001f };
    aic_hal_init(&v01);

    aic_dual_cfg_t cfg = make_cfg(0.01f, 2.0f, 1.8f, 1.85f, 0.001f, 0.0f);
    aic_dual_state_t st;
    aic_dual_init(&st, &cfg);
    st.membrane = 0.0f;   // 统一起点（dual 默认从 reset_level 起）

    // 100 步 0.05V 弱输入：membrane 缓升，两侧均不 spike
    for (int i = 0; i < 100; i++) {
        aic_hal_feed_input(0.05f);
        aic_dual_step(&st, 0.05f, 0);
        TEST_ASSERT_NEAR(aic_hal_read_membrane(), st.membrane, 1e-4f);
    }
    TEST_ASSERT(st.spike_count == 0);
}

// 5. reset 纪律证明：reset < VT- 时滞回退化，持续邻域噪声重新 chatter
static void test_dual_reset_discipline(void) {
    printf("test_dual_reset_discipline\n");

    aic_dual_cfg_t cfg_good = make_cfg(1.0f, 2.0f, 1.8f, 1.85f, 0.001f, 0.0f);  // reset >= VT-
    aic_dual_cfg_t cfg_bad  = make_cfg(1.0f, 2.0f, 1.8f, 0.50f, 0.001f, 0.0f);  // reset < VT-
    aic_dual_state_t st_good, st_bad;
    aic_dual_init(&st_good, &cfg_good);
    aic_dual_init(&st_bad, &cfg_bad);

    single_lif_t single = {0.0f, 0};

    // 持续邻域噪声：2.2V ± 0.05V（显著超阈 + 阈值邻域波动），10s
    for (int i = 0; i < 10000; i++) {
        float t = (float)i * 0.001f;
        float v = 2.2f + 0.05f * sinf(2.0f * 3.14159265f * 10.0f * t);
        aic_dual_step(&st_good, v, 0);
        aic_dual_step(&st_bad, v, 0);
        single_lif_step(&single, v, 1.0f, 2.0f, 0.0f, 0.001f);
    }

    // reset >= VT-：spike 后锁死（膜电位被邻域输入维持在 VT- 之上），几乎不发放
    TEST_ASSERT((int)st_good.spike_count <= 1);
    // reset < VT-：spike 后立即重新武装 → chatter 回归，与单阈值对照同级
    TEST_ASSERT((int)st_bad.spike_count > (int)st_good.spike_count + 2);
    TEST_ASSERT(single.spikes >= 3);   // 对照模型自身先成立，比较才有意义
}

void test_dual_all(void) {
    printf("== ss_dual（双阈值+不应期实验核）==\n");
    test_dual_hysteresis_slow_scan();
    test_dual_rearm_after_pulse();
    test_dual_refractory();
    test_dual_integration_matches_v01();
    test_dual_reset_discipline();
    TEST_SUMMARY();
}
