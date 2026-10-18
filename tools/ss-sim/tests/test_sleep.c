// tools/ss-sim/tests/test_sleep.c — 睡眠分期最小原型单元测试（S12 剩余项）
//
// 锁定 ss_sleep 模块的验收不变量（设计注记 §4）：
//   1. separability：canonical 三向量线性 score argmax 全对（设计期判据）
//   2. 端到端：默认脚本 7 epoch 判定 6/6（转移 epoch 不计）
//   3. 种子鲁棒：3 个不同种子均 6/6
//   4. 零特征：不崩溃、零发放、判定 UNCERTAIN
//   5. 可复现：同种子两次运行 spike 数逐位一致（跨平台确定性声明）
//   6. 分类边际：每个标注 epoch 的胜出单元发放数 ≥ 1.5× 次高（防"险胜"）
//   7. API 健全性：非法参数全部拒绝（不崩溃、不误判）
//
// 编译：由 run_tests.c 统一 include（单 TU；ss_sleep.c 经 ss_net.c 同 TU
//       拿 ss_net_run，与 test_network.c 同模式）。

#include "test_framework.h"
#include "../ss_sleep.h"

// ---- 1. separability（设计注记 §3.4 线性模型；非仿真发放率模型）----
void test_sleep_separability(void) {
    printf("test_sleep_separability\n");
    const ss_sleep_features_t canonical[3] = {
        { 0.75f, 0.40f, 0.80f, 0.50f },   // Wake
        { 0.55f, 0.70f, 0.15f, 0.10f },   // NREM
        { 0.65f, 0.25f, 0.02f, 0.60f },   // REM
    };
    const int expected[3] = { SS_SLEEP_WAKE, SS_SLEEP_NREM, SS_SLEEP_REM };
    for (int i = 0; i < 3; i++) {
        float score[3];
        ss_sleep_score(&canonical[i], score);
        int arg = 0;
        for (int s = 1; s < 3; s++) if (score[s] > score[arg]) arg = s;
        printf("  %s: score W=%.2f N=%.2f R=%.2f -> argmax=%s\n",
               sleep_state_name(expected[i]),
               score[0], score[1], score[2],
               sleep_state_name(arg));
        TEST_ASSERT(arg == expected[i]);
    }
    // 转移向量（不计准确率，但线性模型应给出明确 argmax = Wake）
    const ss_sleep_features_t trans = { 0.65f, 0.55f, 0.475f, 0.30f };
    float ts[3];
    ss_sleep_score(&trans, ts);
    int targ = 0;
    for (int s = 1; s < 3; s++) if (ts[s] > ts[targ]) targ = s;
    TEST_ASSERT(targ == SS_SLEEP_WAKE);
    TEST_SUMMARY();
}

// ---- 内部辅助：跑默认脚本并校验 6/6 + 边际，返回 correct 数 ----
static int sleep_check_default(unsigned int seed, int verbose) {
    ss_sleep_cfg_t cfg;
    ss_sleep_cfg_default(&cfg);
    cfg.seed = seed;
    ss_sleep_epoch_result_t results[SS_SLEEP_MAX_EPOCHS];
    int n = 0;
    int rc = ss_sleep_run(&cfg, results, &n);
    if (rc != 0) return -1;
    if (n != 7) return -1;

    int correct = 0;
    for (int e = 0; e < n; e++) {
        const ss_sleep_epoch_result_t *r = &results[e];
        if (r->expected == SS_SLEEP_TRANSITION) {
            TEST_ASSERT(r->correct == 0);          // 转移 epoch 永不计对
            continue;
        }
        if (r->correct) correct++;
        // 边际判据（约定 6：实测复算——seed=42 的 6 个标注 epoch
        // 胜出/次高比 ∈ [1.97, 5.83]（最小为 epoch 3 的 Wake 339 vs
        // REM 172）；阈值取 1.5× 留 ~30% 余量，同时防退化近零发放）
        int best = r->spikes[r->decision == SS_SLEEP_UNCERTAIN ? 0 : r->decision];
        int second = 0;
        for (int s = 0; s < 3; s++) {
            if (s == (r->decision == SS_SLEEP_UNCERTAIN ? 0 : r->decision)) continue;
            if (r->spikes[s] > second) second = r->spikes[s];
        }
        if (verbose) {
            printf("  epoch %d: W=%d N=%d R=%d -> %s (best=%d second=%d ratio=%.2f)\n",
                   r->epoch_index, r->spikes[0], r->spikes[1], r->spikes[2],
                   sleep_state_name(r->decision),
                   best, second, second > 0 ? (double)best / second : 99.0);
        }
        TEST_ASSERT(best >= 100);                  // 防退化：发放数应在百量级
        TEST_ASSERT(best >= 15 * second / 10);     // 胜出 ≥ 1.5× 次高
    }
    return correct;
}

// ---- 2. 端到端默认脚本 ----
void test_sleep_end_to_end(void) {
    printf("test_sleep_end_to_end\n");
    int correct = sleep_check_default(42u, 1);
    printf("  seed=42: %d/6 scored epochs correct\n", correct);
    TEST_ASSERT(correct == 6);
    TEST_SUMMARY();
}

// ---- 3. 种子鲁棒（3 个不同种子均 6/6）----
void test_sleep_seed_robustness(void) {
    printf("test_sleep_seed_robustness\n");
    const unsigned int seeds[3] = { 42u, 7u, 1234u };
    for (int i = 0; i < 3; i++) {
        int correct = sleep_check_default(seeds[i], 0);
        printf("  seed=%u: %d/6\n", seeds[i], correct);
        TEST_ASSERT(correct == 6);
    }
    TEST_SUMMARY();
}

// ---- 4. 零特征不崩溃（判定 UNCERTAIN）----
void test_sleep_zero_features(void) {
    printf("test_sleep_zero_features\n");
    ss_sleep_cfg_t cfg;
    ss_sleep_cfg_default(&cfg);
    cfg.epoch_s = 2;                       // 短 epoch 加速（2s）
    const ss_sleep_features_t zero = { 0.0f, 0.0f, 0.0f, 0.0f };
    const int expected[1] = { SS_SLEEP_WAKE };
    ss_sleep_epoch_result_t r;
    int rc = ss_sleep_run_features(&cfg, &zero, expected, 1, &r);
    printf("  zero features: rc=%d spikes W=%d N=%d R=%d decision=%s\n",
           rc, r.spikes[0], r.spikes[1], r.spikes[2],
           sleep_state_name(r.decision));
    TEST_ASSERT(rc == 0);
    TEST_ASSERT(r.spikes[0] == 0 && r.spikes[1] == 0 && r.spikes[2] == 0);
    TEST_ASSERT(r.decision == SS_SLEEP_UNCERTAIN);
    TEST_ASSERT(r.correct == 0);           // UNCERTAIN != Wake，不算判对
    TEST_SUMMARY();
}

// ---- 5. 可复现性（同种子两次逐位一致）----
void test_sleep_reproducibility(void) {
    printf("test_sleep_reproducibility\n");
    ss_sleep_cfg_t cfg;
    ss_sleep_cfg_default(&cfg);
    ss_sleep_epoch_result_t a[SS_SLEEP_MAX_EPOCHS], b[SS_SLEEP_MAX_EPOCHS];
    int na = 0, nb = 0;
    TEST_ASSERT(ss_sleep_run(&cfg, a, &na) == 0);
    TEST_ASSERT(ss_sleep_run(&cfg, b, &nb) == 0);
    TEST_ASSERT(na == nb);
    int identical = 1;
    for (int e = 0; e < na; e++) {
        if (a[e].spikes[0] != b[e].spikes[0]
            || a[e].spikes[1] != b[e].spikes[1]
            || a[e].spikes[2] != b[e].spikes[2]
            || a[e].decision != b[e].decision) identical = 0;
    }
    printf("  same seed twice: %s\n", identical ? "bit-identical" : "DIVERGED");
    TEST_ASSERT(identical);
    TEST_SUMMARY();
}

// ---- 7. API 健全性（非法参数拒绝）----
void test_sleep_api_sanity(void) {
    printf("test_sleep_api_sanity\n");
    ss_sleep_cfg_t cfg;
    ss_sleep_cfg_default(&cfg);
    ss_sleep_epoch_result_t results[SS_SLEEP_MAX_EPOCHS];
    const ss_sleep_features_t f = { 0.75f, 0.40f, 0.80f, 0.50f };
    const int expected[1] = { SS_SLEEP_WAKE };

    TEST_ASSERT(ss_sleep_run(NULL, results, &(int){0}) == -1);
    TEST_ASSERT(ss_sleep_run(&cfg, NULL, &(int){0}) == -1);
    TEST_ASSERT(ss_sleep_run(&cfg, results, NULL) == -1);
    TEST_ASSERT(ss_sleep_run_features(&cfg, NULL, expected, 1, results) == -1);
    TEST_ASSERT(ss_sleep_run_features(&cfg, &f, NULL, 1, results) == -1);
    TEST_ASSERT(ss_sleep_run_features(&cfg, &f, expected, 0, results) == -1);
    TEST_ASSERT(ss_sleep_run_features(&cfg, &f, expected,
                                      SS_SLEEP_MAX_EPOCHS + 1, results) == -1);
    ss_sleep_cfg_t bad = cfg; bad.epoch_s = 0;
    TEST_ASSERT(ss_sleep_run_features(&bad, &f, expected, 1, results) == -1);
    bad = cfg; bad.rate_gain = -1.0f;
    TEST_ASSERT(ss_sleep_run_features(&bad, &f, expected, 1, results) == -1);
    bad = cfg; bad.jitter = -0.1f;
    TEST_ASSERT(ss_sleep_run_features(&bad, &f, expected, 1, results) == -1);

    // 单 epoch 合法调用应成功（含默认 cfg 的零改动路径）
    int rc = ss_sleep_run_features(&cfg, &f, expected, 1, results);
    printf("  single-epoch valid call: rc=%d decision=%s spikes W=%d\n",
           rc, sleep_state_name(results[0].decision), results[0].spikes[0]);
    TEST_ASSERT(rc == 0);
    TEST_ASSERT(results[0].decision == SS_SLEEP_WAKE);
    TEST_SUMMARY();
}

void test_sleep_all(void) {
    printf("===== 睡眠分期最小原型（S12 剩余项）=====\n\n");
    test_sleep_separability();
    test_sleep_end_to_end();
    test_sleep_seed_robustness();
    test_sleep_zero_features();
    test_sleep_reproducibility();
    test_sleep_api_sanity();
}
