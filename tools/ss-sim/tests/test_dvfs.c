// tools/ss-sim/tests/test_dvfs.c — 算电协同变频调度（DVFS）单元测试（P1 工作项 3）
//
// 锁定 ss_dvfs 模块的验收不变量（设计注记 §3-§4）：
//   1. DVFS 省能：DVFS 能耗 ≤ 满算力反事实能耗（立方律下恒成立）
//   2. G1 硬实时保证：负载在容量内时 G1 miss == 0（DVFS 以 EDF 保障硬 deadline）
//   3. 饱和检测：极端负载（λ·W > f_max）→ SATURATED 节拍 > 0
//   4. 电池预算：默认场景能耗 ≤ battery
//   5. 可复现：同种子两次运行聚合结果逐位一致（跨平台确定性声明）
//   6. f_soft_floor 标定对照：实测 G2 miss 率与预测同阶且不失控（诚实标定）
//   7. API 健全性：非法参数全部拒绝（不崩溃、不误判）
//   8. 档位/状态记账自洽：pstate_usage 与 state_visits 各自之和 = 总节拍数
//
// 编译：由 run_tests.c 统一 include（单 TU；ss_dvfs.c 自包含，与 ss_noise 同级）。

#include "test_framework.h"
#include "../ss_dvfs.h"

// ---- 内部辅助：默认配置跑一次，返回结果 ----
static int dvfs_run_default(ss_dvfs_result_t *r, unsigned int seed) {
    ss_dvfs_cfg_t c;
    ss_dvfs_cfg_default(&c);
    c.seed = seed;
    return ss_dvfs_run(&c, r);
}

// ---- 1. DVFS 省能 ----
void test_dvfs_energy_saving(void) {
    printf("test_dvfs_energy_saving\n");
    ss_dvfs_result_t r;
    TEST_ASSERT(dvfs_run_default(&r, 42u) == 0);
    printf("  DVFS=%.3f  full=%.3f  saved=%.1f%%\n",
           r.total_energy, r.full_energy, r.dvfs_saved_pct);
    TEST_ASSERT(r.total_energy <= r.full_energy + 1e-9);
    TEST_ASSERT(r.dvfs_saved_pct > 5.0);     // 立方律 + 低载休眠 → 应显著省能
    TEST_SUMMARY();
}

// ---- 2. G1 硬实时保证 ----
void test_dvfs_g1_hard_deadline(void) {
    printf("test_dvfs_g1_hard_deadline\n");
    const unsigned int seeds[3] = { 42u, 7u, 1234u };
    for (int i = 0; i < 3; i++) {
        ss_dvfs_result_t r;
        TEST_ASSERT(dvfs_run_default(&r, seeds[i]) == 0);
        printf("  seed=%u: G1 arrived=%ld done=%ld miss=%ld\n",
               seeds[i], r.g1_arrived, r.g1_done, r.g1_miss);
        TEST_ASSERT(r.g1_arrived > 0);       // 场景必须产生 G1 负载
        TEST_ASSERT(r.g1_miss == 0);         // 硬实时在容量内必须零 miss
    }
    TEST_SUMMARY();
}

// ---- 3. 饱和检测 ----
void test_dvfs_saturation(void) {
    printf("test_dvfs_saturation\n");
    ss_dvfs_cfg_t c;
    ss_dvfs_cfg_default(&c);
    c.burst_rate = 20.0f;                    // λ·W=20 > f_max=8 → 必然饱和
    c.duration_s = 10.0f;
    ss_dvfs_result_t r;
    TEST_ASSERT(ss_dvfs_run(&c, &r) == 0);
    printf("  extreme burst: saturations=%ld g3_dropped=%ld\n",
           r.saturations, r.g3_dropped);
    TEST_ASSERT(r.saturations > 0);
    TEST_ASSERT(r.g3_dropped >= 0);
    TEST_SUMMARY();
}

// ---- 4. 电池预算 ----
void test_dvfs_battery_budget(void) {
    printf("test_dvfs_battery_budget\n");
    ss_dvfs_result_t r;
    TEST_ASSERT(dvfs_run_default(&r, 42u) == 0);
    printf("  energy=%.3f battery=100.0 -> %s\n",
           r.total_energy, r.total_energy <= 100.0 ? "OK" : "OVER");
    TEST_ASSERT(r.total_energy <= 100.0);
    TEST_SUMMARY();
}

// ---- 5. 可复现 ----
void test_dvfs_reproducibility(void) {
    printf("test_dvfs_reproducibility\n");
    ss_dvfs_result_t a, b;
    TEST_ASSERT(dvfs_run_default(&a, 42u) == 0);
    TEST_ASSERT(dvfs_run_default(&b, 42u) == 0);
    int identical = (a.total_energy == b.total_energy
                     && a.g1_miss == b.g1_miss && a.g2_miss == b.g2_miss
                     && a.saturations == b.saturations
                     && a.transitions == b.transitions
                     && a.peak_queue == b.peak_queue
                     && a.actual_g2_miss == b.actual_g2_miss);
    printf("  same seed twice: %s\n", identical ? "bit-identical" : "DIVERGED");
    TEST_ASSERT(identical);
    TEST_SUMMARY();
}

// ---- 6. f_soft_floor 标定对照 ----
void test_dvfs_soft_floor_calibration(void) {
    printf("test_dvfs_soft_floor_calibration\n");
    ss_dvfs_result_t r;
    TEST_ASSERT(dvfs_run_default(&r, 42u) == 0);
    // 标定诚实性：M/D/1 尾近似是**保守上界**（稳态满排队假设）——
    // 抢占式 EDF + 轻载下实际 miss 率应 ≤ 预测（有松弛空间），且相对
    // 目标 eps=0.02 不失控（< 0.5，即突发段统计 deadline 的可容忍上限）。
    printf("  eps=0.02  predicted=%.4f(保守上界)  actual=%.4f  n=%ld\n",
           r.predicted_g2_miss, r.actual_g2_miss, r.g2_pred_n);
    TEST_ASSERT(r.g2_pred_n > 0);
    TEST_ASSERT(r.actual_g2_miss < 0.5);
    TEST_ASSERT(r.actual_g2_miss <= r.predicted_g2_miss + 0.05);
    TEST_SUMMARY();
}

// ---- 7. API 健全性 ----
void test_dvfs_api_sanity(void) {
    printf("test_dvfs_api_sanity\n");
    ss_dvfs_result_t r;
    TEST_ASSERT(ss_dvfs_run(NULL, &r) == -1);
    TEST_ASSERT(ss_dvfs_run(&(ss_dvfs_cfg_t){0}, NULL) == -1);

    ss_dvfs_cfg_t c;
    ss_dvfs_cfg_default(&c);

    c.pstate_count = 0;   TEST_ASSERT(ss_dvfs_run(&c, &r) == -1);
    ss_dvfs_cfg_default(&c); c.pstate_count = SS_DVFS_MAX_PSTATES + 1;
    TEST_ASSERT(ss_dvfs_run(&c, &r) == -1);

    ss_dvfs_cfg_default(&c); c.f_min = 0.0f;
    TEST_ASSERT(ss_dvfs_run(&c, &r) == -1);
    ss_dvfs_cfg_default(&c); c.f_max = 0.5f;   // < f_min
    TEST_ASSERT(ss_dvfs_run(&c, &r) == -1);

    ss_dvfs_cfg_default(&c); c.alpha = -1.0f;
    TEST_ASSERT(ss_dvfs_run(&c, &r) == -1);
    ss_dvfs_cfg_default(&c); c.work = 0.0f;
    TEST_ASSERT(ss_dvfs_run(&c, &r) == -1);
    ss_dvfs_cfg_default(&c); c.dt = 0.0f;
    TEST_ASSERT(ss_dvfs_run(&c, &r) == -1);
    ss_dvfs_cfg_default(&c); c.battery = 0.0f;
    TEST_ASSERT(ss_dvfs_run(&c, &r) == -1);
    ss_dvfs_cfg_default(&c); c.eps_g2 = 0.0f;
    TEST_ASSERT(ss_dvfs_run(&c, &r) == -1);
    ss_dvfs_cfg_default(&c); c.eps_g2 = 1.0f;
    TEST_ASSERT(ss_dvfs_run(&c, &r) == -1);
    ss_dvfs_cfg_default(&c); c.g1_frac = -0.1f;
    TEST_ASSERT(ss_dvfs_run(&c, &r) == -1);
    ss_dvfs_cfg_default(&c); c.g1_frac = 0.8f; c.g2_frac = 0.5f;  // 合计 >1
    TEST_ASSERT(ss_dvfs_run(&c, &r) == -1);
    ss_dvfs_cfg_default(&c); c.d_g1 = 0.0f;
    TEST_ASSERT(ss_dvfs_run(&c, &r) == -1);
    ss_dvfs_cfg_default(&c); c.duration_s = 0.0f;
    TEST_ASSERT(ss_dvfs_run(&c, &r) == -1);
    ss_dvfs_cfg_default(&c); c.burst_end = 1.0f;  // < burst_start=2
    TEST_ASSERT(ss_dvfs_run(&c, &r) == -1);
    ss_dvfs_cfg_default(&c); c.offload_bw = -1.0f;
    TEST_ASSERT(ss_dvfs_run(&c, &r) == -1);
    ss_dvfs_cfg_default(&c); c.energy_low_pct = 1.2f;
    TEST_ASSERT(ss_dvfs_run(&c, &r) == -1);

    // 合法默认调用应成功（前面各非法分支已把 c 改坏，须先重置回默认）
    ss_dvfs_cfg_default(&c);
    TEST_ASSERT(ss_dvfs_run(&c, &r) == 0);
    TEST_SUMMARY();
}

// ---- 8. 记账自洽 ----
void test_dvfs_accounting_consistency(void) {
    printf("test_dvfs_accounting_consistency\n");
    ss_dvfs_result_t r;
    TEST_ASSERT(dvfs_run_default(&r, 42u) == 0);
    long steps = (long)(20.0f / 0.05f);       // duration/dt
    long psum = 0, ssum = 0;
    for (int p = 0; p < r.used_pstates; p++) psum += r.pstate_usage[p];
    for (int s = 0; s < SS_DVFS_STATE_COUNT; s++) ssum += r.state_visits[s];
    printf("  steps=%ld  pstate_sum=%ld  state_sum=%ld\n", steps, psum, ssum);
    TEST_ASSERT(psum == steps);
    TEST_ASSERT(ssum == steps);
    TEST_SUMMARY();
}

void test_dvfs_all(void) {
    printf("===== 算电协同变频调度（DVFS，P1 工作项 3）=====\n\n");
    test_dvfs_energy_saving();
    test_dvfs_g1_hard_deadline();
    test_dvfs_saturation();
    test_dvfs_battery_budget();
    test_dvfs_reproducibility();
    test_dvfs_soft_floor_calibration();
    test_dvfs_api_sanity();
    test_dvfs_accounting_consistency();
}
