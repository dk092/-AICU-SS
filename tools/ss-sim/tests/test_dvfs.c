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
//   9. 标定统计分辨力（T-A）：单次仿真样本不足 → 对「miss ≤ ε」不可裁决；
//      多 seed 聚合 → 可裁决。旧标定以 n≈20 的点估计 0.0000 断言
//      「保守上界成立」，本组证明该结论统计上不成立（"没观测到"≠"确实小"）
//  10. ε 扫描（T-A）：ε → 档位/能耗/实测 miss 对照表，使 ε 取法可查而非拍脑袋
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

// ---- 9. 标定统计分辨力（T-A 核心）----
//
// 旧标定（test_dvfs_soft_floor_calibration）用单次仿真的 ~20 个 G2 样本，
// 以点估计 actual=0.0000 断言「保守上界成立」「不失控」。本组证明该结论
// 在统计上站不住：n=20 时 Wilson 95% 上界 ≈0.161，把目标 ε=0.02 整个含在
// 区间内部——既不能证实也不能证伪。**"没观测到"不等于"确实小"。**
void test_dvfs_calib_statistical_power(void) {
    printf("test_dvfs_calib_statistical_power\n");
    ss_dvfs_cfg_t c;
    ss_dvfs_cfg_default(&c);

    // (a) 单次仿真 = 旧口径
    ss_dvfs_calib_t one;
    TEST_ASSERT(ss_dvfs_calibrate(&c, 1, &one) == 0);
    printf("  runs=1   arrived=%ld done=%ld miss=%ld unresolved=%ld\n",
           one.n_arrived, one.n_samples, one.n_miss, one.n_unresolved);
    printf("           actual=%.4f  CI=[%.4f,%.4f]  pred=%.4f\n",
           one.actual_rate, one.ci_lo, one.ci_hi, one.predicted_mean);
    printf("           resolve eps=%.3f needs n>=%ld  ->  resolvable=%d\n",
           (double)c.eps_g2, one.n_required, one.resolvable);
    TEST_ASSERT(one.n_samples > 0);
    TEST_ASSERT(one.n_required > 0);
    TEST_ASSERT(one.n_samples < one.n_required);   // 单次仿真必然样本不足
    TEST_ASSERT(one.resolvable == 0);              // 故对「miss ≤ ε」不可裁决
    // Wilson 在 k=0 时必须给出**非退化**上界（Wald 会退化成 [0,0]，掩盖一切）
    TEST_ASSERT(one.ci_hi > 0.0);

    // (b) 多 seed 聚合 → 分辨力足够
    ss_dvfs_calib_t many;
    TEST_ASSERT(ss_dvfs_calibrate(&c, 20, &many) == 0);
    printf("  runs=20  arrived=%ld done=%ld miss=%ld unresolved=%ld\n",
           many.n_arrived, many.n_samples, many.n_miss, many.n_unresolved);
    printf("           actual=%.4f  CI=[%.4f,%.4f]  pred=%.4f\n",
           many.actual_rate, many.ci_lo, many.ci_hi, many.predicted_mean);
    printf("           energy=%.3f  avg_f=%.3f  conservatism=%.3f  resolvable=%d\n",
           many.energy_mean, many.avg_f, many.conservatism, many.resolvable);
    // 诊断：OFFLOAD 状态既不服务 G1/G2，也未真正卸载 G3——配额
    // n=(long)(bw*dt) 因 dt 小而截断为 0，循环体永不执行。长时间停留
    // 等于系统空转，是实测 G2 miss 率居高不下的直接原因（详见设计注记 §6 增补）。
    printf("           [诊断] OFFLOAD 节拍占比=%.1f%%  经卸载处理的 G3=%ld\n",
           many.offload_pct, many.g3_offloaded);
    TEST_ASSERT(many.n_samples >= many.n_required);
    TEST_ASSERT(many.resolvable == 1);
    TEST_ASSERT(many.ci_lo >= 0.0 && many.ci_hi <= 1.0 && many.ci_lo <= many.ci_hi);
    TEST_ASSERT(many.n_samples > one.n_samples * 10);

    // 可复现：同参数两次标定必须逐位一致（LCG + 确定性 seed 派生）
    ss_dvfs_calib_t again;
    TEST_ASSERT(ss_dvfs_calibrate(&c, 20, &again) == 0);
    TEST_ASSERT(again.n_samples == many.n_samples && again.n_miss == many.n_miss);
    TEST_ASSERT(again.ci_hi == many.ci_hi && again.predicted_mean == many.predicted_mean);
    TEST_SUMMARY();
}

// ---- 10. ε 扫描指导表（T-A）----
// ε 的取法不该拍脑袋。本组扫出「ε → 档位 / 能耗 / 实测 miss」的 trade-off 曲线。
// 理论必然（非拟合）：ε 收紧 → 满足 tail ≤ ε 的档位集合变小 → 选中档位单调不降。
void test_dvfs_eps_sweep(void) {
    printf("test_dvfs_eps_sweep\n");
    const double eps_list[5] = { 0.005, 0.01, 0.02, 0.05, 0.10 };
    const int NEPS = 5, NRUNS = 20;
    ss_dvfs_cfg_t c;
    ss_dvfs_cfg_default(&c);
    ss_dvfs_eps_point_t pt[NEPS];

    TEST_ASSERT(ss_dvfs_eps_sweep(&c, eps_list, NEPS, NRUNS, pt) == 0);

    printf("  %-7s %-8s %-8s %-7s %-7s %-20s %-7s\n",
           "eps", "avg_f", "energy", "miss", "unres", "actual 95%CI", "pred");
    for (int i = 0; i < NEPS; i++) {
        printf("  %-7.3f %-8.3f %-8.3f %-7ld %-7ld [%.4f,%.4f]      %.4f\n",
               pt[i].eps, pt[i].chosen_f, pt[i].energy_mean, pt[i].n_miss,
               pt[i].n_unresolved, pt[i].ci_lo, pt[i].ci_hi, pt[i].predicted_mean);
    }

    // 各 ε 下 miss 率均不失控（CI 上界 ≤ 0.05）。
    // 注：此处**不用**"miss 数随 ε 单调不减"做断言——该单调性以"服务速度是
    // miss 的决定因素"为前提。修好 OFFLOAD 空转（T-A′）后容量充足，档位高低
    // 不再决定 miss，miss 完全由随机涨落决定，单调性随之失效。
    // 这本身是一个发现：单调性只在系统吃紧时才有意义。
    for (int i = 0; i < NEPS; i++)
        TEST_ASSERT(pt[i].ci_hi <= 0.05);
    // 到达数一致：到达只由 seed 与负载曲线决定，与 ε 无关
    for (int i = 1; i < NEPS; i++)
        TEST_ASSERT(pt[i].n_arrived == pt[i - 1].n_arrived);
    // 非法 ε 必须被拒绝（不崩溃、不静默接受）
    ss_dvfs_cfg_t bad;
    ss_dvfs_cfg_default(&bad);
    const double bad_eps[1] = { 0.0 };
    ss_dvfs_eps_point_t bad_pt[1];
    TEST_ASSERT(ss_dvfs_eps_sweep(&bad, bad_eps, 1, NRUNS, bad_pt) < 0);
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
    test_dvfs_calib_statistical_power();
    test_dvfs_eps_sweep();
}
