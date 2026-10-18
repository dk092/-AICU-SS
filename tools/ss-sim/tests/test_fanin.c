// tests/test_fanin.c — T7 fan-in 时间总和原型实验内核单元测试（预研）
//
// 锁定 ss_fanin.c 实验内核的五个不变量（不锁具体窗宽值——窗宽由报告实测，
// 是可变发现；测试只验拓扑级稳定性质）：
//   1. 单源否决权：1.2V 单源脉冲 → 0 spike（sub_v < threshold 永不放补）
//   2. 双源窗内发放：gap=0 两 1.2V 叠加 2.4V > 2.0V → >0 spike（可加越阈）
//   3. 双源窗外不发放：gap=60ms（== pulse_w，完全不重叠）→ 0 spike（窗边界/单调）
//   4. 可复现性：同种子两次有噪 trial → spike 数一致（固定种子 42）
//   5. 突触拓扑交叉验证：fanin_synaptic_trial(0) > 0（突触路径也支持 fan-in）
//
// 模式：与 test_noise.c 同一——单 TU include ss_fanin.c，直接访问其 static
// 内部接口（实验内核测试不经过公共 API 打印路径，只验不变量）。

#include "test_framework.h"
#include "aicu_neuron_interface.h"
#include "../ss_fanin.c"

void test_fanin_single_source_veto(void) {
    printf("test_fanin_single_source_veto\n");
    fanin_rng_t rng;
    fanin_rng_init(&rng, 42);
    float onset[1] = { 100.0f };
    float amp[1]   = { 1.2f };
    float first;
    int spikes = fanin_membrane_trial(onset, amp, 1, 0.06f, 0.0f, &rng, &first);
    printf("  single 1.2V source -> %d spikes\n", spikes);
    TEST_ASSERT(spikes == 0);   // 单因素否决权（缺口 A 的语义基础）
    TEST_SUMMARY();
}

void test_fanin_double_window_fire(void) {
    printf("test_fanin_double_window_fire\n");
    fanin_rng_t rng;
    fanin_rng_init(&rng, 42);
    float onset[2] = { 100.0f, 100.0f };
    float amp[2]   = { 1.2f, 1.2f };
    float first;
    int spikes = fanin_membrane_trial(onset, amp, 2, 0.06f, 0.0f, &rng, &first);
    printf("  double gap=0 -> %d spikes, first +%.1fms\n", spikes, first);
    TEST_ASSERT(spikes > 0);    // 窗内可加越阈
    TEST_ASSERT(first >= 0.0f);
    TEST_SUMMARY();
}

void test_fanin_double_window_silent(void) {
    printf("test_fanin_double_window_silent\n");
    fanin_rng_t rng;
    fanin_rng_init(&rng, 42);
    float onset[2] = { 100.0f, 160.0f };   // gap=60ms == pulse_w：完全不重叠
    float amp[2]   = { 1.2f, 1.2f };
    float first;
    int spikes = fanin_membrane_trial(onset, amp, 2, 0.06f, 0.0f, &rng, &first);
    printf("  double gap=60ms -> %d spikes\n", spikes);
    TEST_ASSERT(spikes == 0);   // 窗外不发放（窗边界 + 单调性）
    TEST_SUMMARY();
}

void test_fanin_determinism(void) {
    printf("test_fanin_determinism\n");
    fanin_rng_t r1, r2;
    fanin_rng_init(&r1, 42);
    fanin_rng_init(&r2, 42);
    float onset[2] = { 100.0f, 100.0f };
    float amp[2]   = { 1.2f, 1.2f };
    float first1, first2;
    int a = fanin_membrane_trial(onset, amp, 2, 0.06f, 0.05f, &r1, &first1);
    int b = fanin_membrane_trial(onset, amp, 2, 0.06f, 0.05f, &r2, &first2);
    printf("  same seed -> a=%d b=%d\n", a, b);
    TEST_ASSERT(a == b);   // 固定种子可复现
    TEST_SUMMARY();
}

void test_fanin_synaptic_topology(void) {
    printf("test_fanin_synaptic_topology\n");
    int fired = fanin_synaptic_trial(0.0f);   // 窗内：三输入同时 → 决策应发放
    printf("  synaptic gap=0 -> decision spikes=%d\n", fired);
    TEST_ASSERT(fired > 0);   // 突触路径也支持 fan-in（交叉验证拓扑差异）
    TEST_SUMMARY();
}

// ---- 汇总入口 ----
void test_fanin_all(void) {
    printf("===== T7 fan-in 原型实验内核测试 =====\n");
    test_fanin_single_source_veto();
    test_fanin_double_window_fire();
    test_fanin_double_window_silent();
    test_fanin_determinism();
    test_fanin_synaptic_topology();
}
