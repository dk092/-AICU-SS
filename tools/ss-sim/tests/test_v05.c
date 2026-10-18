// tests/test_v05.c — AICU-SS 宪法 v0.5 新增机制单元测试（B 批修宪案落地）
//
// 覆盖（对应修宪案 §4.1 "新增机制 A/B/C、legacy 对照、版本守卫、连接原语断言"）：
//   1. 版本守卫（C7）：aic_ss_specs_version() == AICU_SPEC_VERSION
//   2. 地板纪律（C3）：膜电位持续地板是 v_rest，reset_level 只是 spike 后瞬时值
//   3. 机制 A 冻结+重新武装（C2）：持续超阈输入下 spike 后冻结；输入撤离、
//      漏电跌破 VT− 后重新武装；legacy 对照（threshold_low=0）chatter
//   4. 机制 B 不应期（C2）：spike 间隔 >= refractory_period；不应期内门控
//      输入（只漏电——膜电位在超阈输入下仍衰减）
//   5. 机制 C 物质基础（C6）：负权重突触注入负电流（抑制 = 委托复位的原料）
//   6. legacy 轨迹对照（T5f 单测级）：显式零值新字段下膜电位轨迹与 v0.1
//      手算递推逐项相等
//   7. check_spike 纯查询（C1/F1）：连查不改状态、无副作用
//   8. 比例式模式（C5）：rail_voltage > 0 时参考电压随 rail 同比例缩放
//   9. 连接原语断言（C6）：aicu_neuron_net.h 契约宏值
//
// 全部经全局 HAL（aic_hal_*）行为级验证——测契约不测实现内部标志。

#include "test_framework.h"
#include "aicu_hal.h"   // AICU_SPEC_VERSION / aic_ss_specs_version 声明 / 网络契约宏

// ---- 外部 HAL 声明（链接时由 run_tests.c 的 include 链提供实现）----
extern void   aic_hal_init(const struct aic_neuron_cfg *);
extern void   aic_hal_feed_input(float);
extern int    aic_hal_check_spike(void);
extern void   aic_hal_reset(void);
extern float  aic_hal_read_membrane(void);

// 突触多实例接口（ss_synapse.c 经 ss_net.c 的 include 链进入同一翻译单元，
// typedef 与 static 函数已可见——与 test_dual.c 直接用 ss_dual.c 同一模式）

#define TEST_DT  0.001f

// ---- 1. 版本守卫（C7）----
void test_v05_version_guard(void) {
    printf("test_v05_version_guard\n");
    uint32_t v = aic_ss_specs_version();
    printf("  aic_ss_specs_version() = 0x%04X（期望 0x%04X）\n", v, (unsigned)AICU_SPEC_VERSION);
    TEST_ASSERT(v == AICU_SPEC_VERSION);
    TEST_SUMMARY();
}

// ---- 2. 地板纪律（C3）----
// 2a. 持续地板 = v_rest：v_rest=0.5 / reset_level=0.2，零输入 2s（>> τ）
//     → 膜电位从 0.2 漏电上升到 0.5 并保持（v0.1 的 reset_level 地板会压在 0.2）
// 2b. reset_level 是瞬时值：spike 后紧接一步，膜电位 == reset_level
void test_v05_floor_is_v_rest(void) {
    printf("test_v05_floor_is_v_rest\n");
    struct aic_neuron_cfg cfg = {
        .tau = 0.01f, .threshold = 2.0f, .reset_level = 0.2f,
        .v_rest = 0.5f, .dt = TEST_DT
    };
    aic_hal_init(&cfg);
    for (int i = 0; i < 2000; i++) aic_hal_feed_input(0.0f);   // 2s 零输入
    float v = aic_hal_read_membrane();
    printf("  零输入 2s 后膜电位 = %.4f（v_rest 地板期望 0.5；reset_level 0.2 只是瞬时值）\n", v);
    TEST_ASSERT_NEAR(v, 0.5f, 0.005f);
    TEST_ASSERT(v > 0.45f);   // 明确高于 reset_level——不是被压住

    // 2b. spike 后瞬时复位到 reset_level
    struct aic_neuron_cfg cfg2 = {
        .tau = 0.01f, .threshold = 2.0f, .reset_level = 0.3f,
        .v_rest = 0.0f, .dt = TEST_DT
    };
    aic_hal_init(&cfg2);
    int spiked = 0;
    float after = -1.0f;
    for (int i = 0; i < 500 && !spiked; i++) {
        aic_hal_feed_input(2.8f);
        if (aic_hal_check_spike()) { spiked = 1; after = aic_hal_read_membrane(); }
    }
    printf("  spike 后即时膜电位 = %.4f（期望 reset_level 0.3）\n", after);
    TEST_ASSERT(spiked);
    TEST_ASSERT_NEAR(after, 0.3f, 0.001f);
    TEST_SUMMARY();
}

// ---- 3. 机制 A：冻结 + 重新武装（C2），legacy 对照 ----
// 协议：持续 2.8V 超阈 × 0.2s → 零输入 × 0.5s（漏电跌破 VT−）→ 持续 2.8V × 0.2s
//   VT+=2.0 / VT−=1.8 / reset=1.85（reset >= VT− 复位纪律）
// 断言（全程不调 aic_hal_reset）：
//   A1 第一段恰好 1 spike（spike 后未武装，膜电位充电向 2.8 但不跌破 VT− → 冻结）
//   A2 撤离期 0 spike
//   A3 第二段恰好 1 spike（跌破 VT− 后重新武装生效）
//   A4 legacy 对照（threshold_low=0）：同协议第一段 chatter（>= 10 次）
void test_v05_mechanism_a_freeze_rearm(void) {
    printf("test_v05_mechanism_a_freeze_rearm\n");
    struct aic_neuron_cfg cfg = {
        .tau = 0.01f, .threshold = 2.0f, .reset_level = 1.85f,
        .threshold_low = 1.8f, .dt = TEST_DT
    };
    aic_hal_init(&cfg);

    int s1 = 0, s2 = 0, s3 = 0;
    for (int i = 0; i < 200; i++) {          // 持续超阈 0.2s
        aic_hal_feed_input(2.8f);
        if (aic_hal_check_spike()) s1++;
    }
    for (int i = 0; i < 500; i++) {          // 撤离 0.5s（漏电跌破 VT−）
        aic_hal_feed_input(0.0f);
        if (aic_hal_check_spike()) s2++;
    }
    for (int i = 0; i < 200; i++) {          // 再次持续超阈 0.2s
        aic_hal_feed_input(2.8f);
        if (aic_hal_check_spike()) s3++;
    }
    printf("  机制 A：段一 %d / 撤离 %d / 段三 %d（期望 1 / 0 / 1）\n", s1, s2, s3);
    TEST_ASSERT(s1 == 1);   // 冻结：超阈平台期内不重复发放
    TEST_ASSERT(s2 == 0);
    TEST_ASSERT(s3 == 1);   // 重新武装

    // legacy 对照：threshold_low = 0（机制关闭）→ 同刺激 chatter
    struct aic_neuron_cfg legacy = {
        .tau = 0.01f, .threshold = 2.0f, .reset_level = 1.85f,
        .threshold_low = 0.0f, .dt = TEST_DT
    };
    aic_hal_init(&legacy);
    int lg = 0;
    for (int i = 0; i < 200; i++) {
        aic_hal_feed_input(2.8f);
        if (aic_hal_check_spike()) lg++;
    }
    printf("  legacy 对照（VT− 关闭）：同段 spike %d 次（期望 chatter >= 10）\n", lg);
    TEST_ASSERT(lg >= 10);
    TEST_SUMMARY();
}

// ---- 4. 机制 B：不应期（C2）----
// 协议：持续 2.8V × 0.5s，refractory_period = 0.1s
//   VT+=2.0 / VT−=1.8 / reset=1.85
// 断言：
//   B1 恰好 5 次发放（0.5s / (0.1s 不应期 + ~11ms 恢复充电)）
//   B2 各间隔 >= T_r − 2ms（步长量化容差）
//   B3 不应期内门控输入：spike 后继续喂 2.8V 50 步（半个不应期），
//      膜电位应从 1.85 漏电衰减到 < 0.5（若输入未被门控会充电向 2.8）
void test_v05_mechanism_b_refractory(void) {
    printf("test_v05_mechanism_b_refractory\n");
    struct aic_neuron_cfg cfg = {
        .tau = 0.01f, .threshold = 2.0f, .reset_level = 1.85f,
        .threshold_low = 1.8f, .refractory_period = 0.1f, .dt = TEST_DT
    };
    aic_hal_init(&cfg);

    float ts[16];
    int n_ts = 0;
    for (int i = 0; i < 500; i++) {          // 0.5s 持续超阈
        aic_hal_feed_input(2.8f);
        if (aic_hal_check_spike() && n_ts < 16) ts[n_ts++] = i * TEST_DT;
    }
    printf("  0.5s 持续超阈：%d 次发放（期望 5）\n", n_ts);
    TEST_ASSERT(n_ts == 5);

    int intervals_ok = 1;
    for (int i = 1; i < n_ts; i++) {
        float gap = ts[i] - ts[i - 1];
        printf("    间隔 %d：%.1fms\n", i, gap * 1000.0f);
        if (gap < 0.1f - 0.002f) intervals_ok = 0;
    }
    TEST_ASSERT(intervals_ok);

    // B3 不应期门控输入（只漏电）：重新 init，spike 后喂 50 步 2.8V
    aic_hal_init(&cfg);
    int spiked = 0;
    for (int i = 0; i < 500 && !spiked; i++) {
        aic_hal_feed_input(2.8f);
        if (aic_hal_check_spike()) spiked = 1;
    }
    TEST_ASSERT(spiked);
    float right_after = aic_hal_read_membrane();
    for (int i = 0; i < 50; i++) aic_hal_feed_input(2.8f);   // 半个不应期，仍喂超阈
    float mid = aic_hal_read_membrane();
    printf("  spike 后 %.3fV → 不应期中期（超阈输入下）%.4fV（门控漏电期望 < 0.5）\n",
           right_after, mid);
    TEST_ASSERT(mid < 0.5f);
    TEST_SUMMARY();
}

// ---- 5. 机制 C 物质基础：负权重抑制注入（C6）----
// 委托复位的原料 = 有符号突触权重。断言负权重往返 + 注入负电流。
void test_v05_mechanism_c_material_basis(void) {
    printf("test_v05_mechanism_c_material_basis\n");
    struct aic_synapse_cfg pos = { .weight = 7, .unit_current = 0.5f };
    aic_ss_synapse_state st;
    aic_ss_syn_init_state(&st, &pos);
    float i_pos = aic_ss_syn_inject(&st);
    printf("  weight=+7, unit=0.5 → 注入 %.3f（期望 +3.5）\n", i_pos);
    TEST_ASSERT_NEAR(i_pos, 3.5f, 1e-6f);

    struct aic_synapse_cfg neg = { .weight = -7, .unit_current = 0.5f };
    aic_ss_syn_init_state(&st, &neg);
    float i_neg = aic_ss_syn_inject(&st);
    printf("  weight=-7, unit=0.5 → 注入 %.3f（期望 -3.5，抑制注入）\n", i_neg);
    TEST_ASSERT_NEAR(i_neg, -3.5f, 1e-6f);

    struct aic_synapse_cfg zero = { .weight = 0, .unit_current = 0.5f };
    aic_ss_syn_init_state(&st, &zero);
    TEST_ASSERT_NEAR(aic_ss_syn_inject(&st), 0.0f, 1e-6f);   // weight=0 等效开路
    TEST_SUMMARY();
}

// ---- 6. legacy 轨迹对照（T5f 单测级）----
// 显式零值新字段；弱刺激（0.05V 无 spike）下与 v0.1 手算递推逐项相等：
//   v_{n+1} = v_n * (1 - dt/tau) + (v_in/tau) * dt   （v_rest=0, reset=0）
void test_v05_legacy_trajectory_matches_v01(void) {
    printf("test_v05_legacy_trajectory_matches_v01\n");
    struct aic_neuron_cfg cfg = {
        .tau = 0.01f, .threshold = 2.0f, .reset_level = 0.0f, .dt = TEST_DT,
        .v_rest = 0.0f, .threshold_low = 0.0f, .refractory_period = 0.0f,
        .rail_voltage = 0.0f
    };
    aic_hal_init(&cfg);

    const float v_in = 0.05f;
    float v_model = 0.0f;   // v0.1 递推模型（v_rest=0）
    int all_match = 1;
    for (int i = 0; i < 100; i++) {
        aic_hal_feed_input(v_in);
        v_model = v_model * (1.0f - TEST_DT / cfg.tau) + (v_in / cfg.tau) * TEST_DT;
        if (fabsf(aic_hal_read_membrane() - v_model) > 1e-5f) all_match = 0;
    }
    printf("  100 步 0.05V 弱输入：HAL 末值 %.6f vs v0.1 递推 %.6f\n",
           aic_hal_read_membrane(), v_model);
    TEST_ASSERT(all_match);
    TEST_ASSERT(!aic_hal_check_spike());   // 弱刺激全程无 spike
    TEST_SUMMARY();
}

// ---- 7. check_spike 纯查询（C1 / 审计 F1）----
// 宪法语义：纯查询"上一次积分步是否发放"，无副作用。
// 断言：连查两次结果相同且不改变膜电位；未发放时查询不产生发放。
void test_v05_check_spike_pure_query(void) {
    printf("test_v05_check_spike_pure_query\n");
    struct aic_neuron_cfg cfg = {
        .tau = 0.01f, .threshold = 2.0f, .reset_level = 0.0f, .dt = TEST_DT
    };
    aic_hal_init(&cfg);

    // 未发放状态：连查 10 次应恒为 0，且膜电位不被查询改变
    for (int i = 0; i < 50; i++) aic_hal_feed_input(1.0f);   // 阈下
    float before = aic_hal_read_membrane();
    int q1 = aic_hal_check_spike();
    int q2 = aic_hal_check_spike();
    float after = aic_hal_read_membrane();
    printf("  阈下连查：q1=%d q2=%d，膜电位 %.6f → %.6f\n", q1, q2, before, after);
    TEST_ASSERT(q1 == 0 && q2 == 0);
    TEST_ASSERT_NEAR(before, after, 1e-7f);

    // 发放后：查询返回 1，且连查不消耗状态（不因查询而丢失发放记录）
    aic_hal_init(&cfg);
    int spiked = 0;
    for (int i = 0; i < 500 && !spiked; i++) {
        aic_hal_feed_input(2.8f);
        spiked = aic_hal_check_spike();
    }
    TEST_ASSERT(spiked);
    TEST_ASSERT(aic_hal_check_spike() == 1);   // 再查仍为 1（纯查询不消费）
    TEST_SUMMARY();
}

// ---- 8. 比例式模式（C5 方案 A）----
// rail_voltage > 0：参考电压按名义轨 3.3V 表达、随 rail 同比例缩放。
//   effective_threshold = 2.0 × rail / 3.3
// 断言：
//   C5-1 rail=0（绝对模式）：1.9V 输入零 spike（1.9 < 2.0）
//   C5-2 rail=3.3（名义轨）：1.9V 输入零 spike（与绝对模式逐项一致）
//   C5-3 rail=2.97（−10%）：生效阈值 1.8 → 1.9V 输入有 spike（>= 5 次/0.5s）
//   C5-4 rail=3.63（+10%）：生效阈值 2.2 → 1.9V 输入零 spike
//   C5-5 v_rest 同步缩放：rail=2.97, v_rest=0.5 → 生效地板 0.4545
void test_v05_ratiometric(void) {
    printf("test_v05_ratiometric\n");

    // C5-1 绝对模式
    {
        struct aic_neuron_cfg cfg = {
            .tau = 0.01f, .threshold = 2.0f, .reset_level = 0.0f, .dt = TEST_DT,
            .rail_voltage = 0.0f
        };
        aic_hal_init(&cfg);
        int s = 0;
        for (int i = 0; i < 500; i++) {
            aic_hal_feed_input(1.9f);
            if (aic_hal_check_spike()) s++;
        }
        printf("  rail=0（绝对）：1.9V × 0.5s → %d spike（期望 0）\n", s);
        TEST_ASSERT(s == 0);
    }
    // C5-2 名义轨（与绝对模式一致）
    {
        struct aic_neuron_cfg cfg = {
            .tau = 0.01f, .threshold = 2.0f, .reset_level = 0.0f, .dt = TEST_DT,
            .rail_voltage = 3.3f
        };
        aic_hal_init(&cfg);
        int s = 0;
        for (int i = 0; i < 500; i++) {
            aic_hal_feed_input(1.9f);
            if (aic_hal_check_spike()) s++;
        }
        printf("  rail=3.3（名义轨）：1.9V × 0.5s → %d spike（期望 0，与绝对模式一致）\n", s);
        TEST_ASSERT(s == 0);
    }
    // C5-3 低压：生效阈值 1.8 → 1.9V 超阈
    {
        struct aic_neuron_cfg cfg = {
            .tau = 0.01f, .threshold = 2.0f, .reset_level = 0.0f, .dt = TEST_DT,
            .rail_voltage = 2.97f
        };
        aic_hal_init(&cfg);
        int s = 0;
        for (int i = 0; i < 500; i++) {
            aic_hal_feed_input(1.9f);
            if (aic_hal_check_spike()) s++;
        }
        printf("  rail=2.97（−10%%）：1.9V × 0.5s → %d spike（生效阈值 1.8，期望 >= 5）\n", s);
        TEST_ASSERT(s >= 5);
    }
    // C5-4 高压：生效阈值 2.2 → 1.9V 阈下
    {
        struct aic_neuron_cfg cfg = {
            .tau = 0.01f, .threshold = 2.0f, .reset_level = 0.0f, .dt = TEST_DT,
            .rail_voltage = 3.63f
        };
        aic_hal_init(&cfg);
        int s = 0;
        for (int i = 0; i < 500; i++) {
            aic_hal_feed_input(1.9f);
            if (aic_hal_check_spike()) s++;
        }
        printf("  rail=3.63（+10%%）：1.9V × 0.5s → %d spike（生效阈值 2.2，期望 0）\n", s);
        TEST_ASSERT(s == 0);
    }
    // C5-5 v_rest 同步缩放
    {
        struct aic_neuron_cfg cfg = {
            .tau = 0.01f, .threshold = 2.0f, .reset_level = 0.0f,
            .v_rest = 0.5f, .dt = TEST_DT, .rail_voltage = 2.97f
        };
        aic_hal_init(&cfg);
        for (int i = 0; i < 2000; i++) aic_hal_feed_input(0.0f);
        float v = aic_hal_read_membrane();
        float expect = 0.5f * 2.97f / 3.3f;
        printf("  rail=2.97, v_rest=0.5 → 零输入稳态 %.4f（期望 %.4f）\n", v, expect);
        TEST_ASSERT_NEAR(v, expect, 0.005f);
    }
    TEST_SUMMARY();
}

// ---- 9. 连接原语断言（C6）----
// aicu_neuron_net.h 契约宏值（实现层收敛留组织期，此处锁宪法契约）。
void test_v05_net_contract_macros(void) {
    printf("test_v05_net_contract_macros\n");
    TEST_ASSERT(AIC_MAX_FANIN == 8);
    TEST_ASSERT(AIC_MAX_FANOUT == 8);
    TEST_ASSERT(AIC_NET_INVALID_ID == 0);
    TEST_ASSERT(AIC_MAX_INPUTS == 8);        // fan-in 上限对齐 AIC_MAX_INPUTS 先例
    TEST_SUMMARY();
}

// ---- 汇总入口 ----
void test_v05_all(void) {
    printf("===== v0.5 新机制测试（B 批修宪案落地）=====\n");
    test_v05_version_guard();
    test_v05_floor_is_v_rest();
    test_v05_mechanism_a_freeze_rearm();
    test_v05_mechanism_b_refractory();
    test_v05_mechanism_c_material_basis();
    test_v05_legacy_trajectory_matches_v01();
    test_v05_check_spike_pure_query();
    test_v05_ratiometric();
    test_v05_net_contract_macros();
}
