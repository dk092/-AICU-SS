// tools/ss-sim/ss_sleep.c — 睡眠分期最小原型实现（应用层 demo，非宪法）
//
// 架构（设计注记 §3，doc/AICU-SS-睡眠分期最小原型设计注记-2026-10-18.md）：
//   7 单元：0-3 输入（hr/hrv/mov/dhr 各 1 个 SS 单元，rate coding 编码器），
//           4-6 状态判定（Wake/NREM/REM）；12 突触（4 特征 × 3 状态）。
//   驱动：泊松脉冲 3.3V×10ms（满轨）→ 输入单元 1:1 转发为 spike 流；
//         spike 经加权突触汇入状态单元，30s epoch 统计 spike 数 argmax 判定。
//
// 实施轮校准（相对设计注记 §3 的两处修正，理由与实测见设计注记 §6）：
//   ① 输入脉冲 2.8V→3.3V：泄漏积分下 2.8V×10ms 膜电位仅累计 1.82V <
//      2.0V 阈值（设计注记 §3.2 原「恰好越阈一次」表述未计泄漏，不成立）；
//      3.3V×10ms 第 9 步达 2.02V 恰好发放一次，尾量 0.33V 衰减不双发。
//   ② NREM 的 hrv 权重 +5→+6：实测单突触事件峰值 = w×0.368V（u=100A），
//      w=5 峰值 1.94V < 阈值 → 孤立事件永不发放；w=6 峰值 2.13V → 1:1
//      传递。三个状态的最强标记通道统一取 +6（ Wake-mov / NREM-hrv /
//      REM-dhr），演示语义「最强证据 1:1 越阈，次级通道仅参与巧合求和与
//      否决」；separability 线性复算仍三向量全对（见设计注记 §3.4 附注）。
//
// 诚实声明（与 ss_sleep.h 一致）：特征为演示性合成、权重为手设演示标定，
// 本原型只验证范式，不宣称睡眠监测/诊断能力。

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "aicu_neuron_interface.h"
#include "net_load.h"      // struct ss_net / struct ss_syn_node 唯一定义点
#include "ss_net.h"        // ss_net_init_states / ss_net_run / ss_net_free_states
#include "ss_sleep.h"

// ===== 网络拓扑常量（设计注记 §3.1）=====
#define SLEEP_INPUTS       4          // 输入单元数（hr/hrv/mov/dhr）
#define SLEEP_STATES       3          // 状态判定单元数（Wake/NREM/REM）
#define SLEEP_NEURONS      7          // 输入 0-3 / 状态 4-6
#define SLEEP_SYNAPSES     12         // 4 特征 × 3 状态

#define SLEEP_TAU          0.01f      // s（C5 登记常量）
#define SLEEP_THRESHOLD    2.0f       // V（C5 登记常量）
#define SLEEP_RESET        0.0f       // V（C5 登记常量）
#define SLEEP_DT           0.001f     // s（1ms 步长）
#define SLEEP_UNIT_CURRENT 100.0f     // A/单位权重（与 ss_net_run / T7 同口径）

#define SLEEP_PULSE_V      3.3f       // 输入脉冲幅度 (V，满轨；见文件头校准①)
#define SLEEP_PULSE_MS     10         // 输入脉冲宽度 (ms)

// 权重矩阵（演示性标定；[状态][特征]，特征序 hr/hrv/mov/dhr）
// 设计逻辑：每个状态的最强标记通道 +6（1:1 越阈传递，见文件头校准②）；
// 次级通道 ±1..4 仅参与巧合求和（正）与否决（负，膜电位地板钳止）。
static const int8_t SLEEP_W[SLEEP_STATES][SLEEP_INPUTS] = {
    /* Wake */ { +2, -2, +6, +2 },
    /* NREM */ { -2, +6, -3, -3 },
    /* REM  */ { +1, -4, -5, +6 },
};

// 默认特征脚本（演示性合成值，方向性关系见设计注记 §2）：
// W / N / R / W / N / R（6 个标注 epoch）+ 转移 epoch（不计准确率）
static const ss_sleep_features_t SLEEP_SCRIPT[] = {
    { 0.75f, 0.40f, 0.80f, 0.50f },   // Wake
    { 0.55f, 0.70f, 0.15f, 0.10f },   // NREM
    { 0.65f, 0.25f, 0.02f, 0.60f },   // REM
    { 0.75f, 0.40f, 0.80f, 0.50f },   // Wake
    { 0.55f, 0.70f, 0.15f, 0.10f },   // NREM
    { 0.65f, 0.25f, 0.02f, 0.60f },   // REM
};
#define SLEEP_SCRIPT_LEN 6

static const int SLEEP_EXPECTED[SLEEP_SCRIPT_LEN] = {
    SS_SLEEP_WAKE, SS_SLEEP_NREM, SS_SLEEP_REM,
    SS_SLEEP_WAKE, SS_SLEEP_NREM, SS_SLEEP_REM,
};

// 转移 epoch（Wake↔NREM 中点特征）：诚实展示决策边界行为，不计准确率
static const ss_sleep_features_t SLEEP_TRANSITION = { 0.65f, 0.55f, 0.475f, 0.30f };

// ===== 可复现随机源（LCG，与 ss_noise.c / ss_fanin.c 同款同参）=====

typedef struct {
    unsigned long long state;
} sleep_rng_t;

static void sleep_rng_init(sleep_rng_t *rng, unsigned int seed) {
    rng->state = (unsigned long long)seed * 6364136223846793005ULL
               + 1442695040888963407ULL;
    if (rng->state == 0) rng->state = 1;
}

static double sleep_rng_uniform(sleep_rng_t *rng) {
    rng->state = rng->state * 6364136223846793005ULL + 1442695040888963407ULL;
    return (double)((rng->state >> 33) & 0x7FFFFFFF) / (double)0x7FFFFFFF;
}

// ===== input_fn 静态上下文（回调无用户指针，演示期单线程约束）=====

static const uint8_t *s_active;      // [SLEEP_INPUTS × total_steps] 脉冲表
static int            s_total_steps;

// 外部输入电压回调：输入单元按脉冲表给 3.3V，状态单元纯 fan-in（0V）。
static float sleep_input_fn(int neuron_id, int step, float dt_s) {
    (void)dt_s;
    if (neuron_id < 0 || neuron_id >= SLEEP_INPUTS) return 0.0f;
    if (!s_active || step < 0 || step >= s_total_steps) return 0.0f;
    return s_active[(size_t)neuron_id * (size_t)s_total_steps + (size_t)step]
               ? SLEEP_PULSE_V : 0.0f;
}

// ===== 网络构建（静态拓扑，cfgs/syns 由调用方提供栈数组）=====

static void sleep_build_net(struct ss_net *net,
                            struct aic_neuron_cfg *cfgs,
                            struct ss_syn_node *syns) {
    // 必须先清零：struct aic_neuron_cfg 除 tau/threshold/reset/dt 外还有
    // v_rest / threshold_low / refractory_period / rail_voltage 四个字段，
    // 留垃圾值会意外激活机制 A（施密特滞回）/ 机制 B（不应期）/ 比例式
    // 缩放（2026-10-18 实施轮实测教训：未清零的栈数组导致 Wake 单元
    // 836Hz 连续发放、REM 单元零发放的假故障）。
    memset(cfgs, 0, sizeof(struct aic_neuron_cfg) * (size_t)SLEEP_NEURONS);
    memset(syns, 0, sizeof(struct ss_syn_node) * (size_t)SLEEP_SYNAPSES);

    memset(net, 0, sizeof(*net));
    net->neuron_count  = SLEEP_NEURONS;
    net->synapse_count = SLEEP_SYNAPSES;
    net->neuron_cfgs   = cfgs;
    net->synapses      = syns;

    for (int i = 0; i < SLEEP_NEURONS; i++) {
        cfgs[i].tau         = SLEEP_TAU;
        cfgs[i].threshold   = SLEEP_THRESHOLD;
        cfgs[i].reset_level = SLEEP_RESET;
        cfgs[i].dt          = SLEEP_DT;
    }

    int j = 0;
    for (int s = 0; s < SLEEP_STATES; s++) {
        for (int k = 0; k < SLEEP_INPUTS; k++) {
            syns[j].pre_id       = k;                  // 输入单元 0-3
            syns[j].post_id      = SLEEP_INPUTS + s;   // 状态单元 4-6
            syns[j].weight       = SLEEP_W[s][k];
            syns[j].unit_current = SLEEP_UNIT_CURRENT;
            syns[j].delay        = 0.0f;               // 固有 1-step 传播
            j++;
        }
    }
}

// ===== 泊松脉冲表生成 =====

// 在 [win_lo, win_hi) 窗口内为通道 ch 生成率 rate_hz 的泊松脉冲
// （指数间隔 LCG 采样；脉冲宽 SLEEP_PULSE_MS，窗口内起爆的脉冲可越界
// 标记——物理上脉冲是连续驱动，epoch 边界不做截断）。
static void sleep_gen_channel(uint8_t *active, int total_steps,
                              float rate_hz, sleep_rng_t *rng,
                              int ch, int win_lo, int win_hi) {
    if (rate_hz <= 0.0f) return;                       // 静默通道
    double mean_steps = 1.0 / (double)rate_hz / (double)SLEEP_DT;
    int step = win_lo;
    while (step < win_hi) {
        double u = sleep_rng_uniform(rng);
        if (u < 1e-9) u = 1e-9;                        // 防 log(0)
        int interval = (int)(-log(u) * mean_steps + 0.5);
        if (interval < 1) interval = 1;
        step += interval;
        if (step >= win_hi) break;
        for (int k = 0; k < SLEEP_PULSE_MS; k++) {
            int t = step + k;
            if (t >= total_steps) break;
            active[(size_t)ch * (size_t)total_steps + (size_t)t] = 1;
        }
    }
}

// ===== 判定 =====

// argmax；全零或并列 → UNCERTAIN（不强行判定）
static int sleep_decide(const int spikes[SLEEP_STATES]) {
    int best = -1, best_count = 0, n_best = 0;
    for (int s = 0; s < SLEEP_STATES; s++) {
        if (spikes[s] > best_count) {
            best_count = spikes[s];
            best = s;
            n_best = 1;
        } else if (spikes[s] == best_count) {
            n_best++;
        }
    }
    if (best_count == 0 || n_best > 1) return SS_SLEEP_UNCERTAIN;
    return best;
}

// ===== 公共 API =====

void ss_sleep_cfg_default(ss_sleep_cfg_t *cfg) {
    if (!cfg) return;
    cfg->seed              = 42u;
    cfg->jitter            = 0.05f;
    cfg->epoch_s           = 30;
    cfg->rate_gain         = 12.0f;
    cfg->include_transition = 1;
}

int ss_sleep_epoch_count(const ss_sleep_cfg_t *cfg) {
    if (!cfg) return 0;
    return SLEEP_SCRIPT_LEN + (cfg->include_transition ? 1 : 0);
}

void ss_sleep_score(const ss_sleep_features_t *f, float out[SLEEP_STATES]) {
    if (!f || !out) return;
    const float v[SLEEP_INPUTS] = { f->hr, f->hrv, f->mov, f->dhr };
    for (int s = 0; s < SLEEP_STATES; s++) {
        float acc = 0.0f;
        for (int k = 0; k < SLEEP_INPUTS; k++)
            acc += (float)SLEEP_W[s][k] * v[k];
        out[s] = acc;
    }
}

int ss_sleep_run_features(const ss_sleep_cfg_t *cfg,
                          const ss_sleep_features_t *features,
                          const int *expected, int n_epochs,
                          ss_sleep_epoch_result_t *results) {
    if (!cfg || !features || !expected || !results) return -1;
    if (n_epochs < 1 || n_epochs > SS_SLEEP_MAX_EPOCHS) return -1;
    if (cfg->epoch_s <= 0) return -1;
    if (cfg->rate_gain < 0.0f) return -1;
    if (cfg->jitter < 0.0f) return -1;

    int steps_per_epoch = cfg->epoch_s * 1000;         // dt = 1ms
    if (steps_per_epoch <= 0) return -1;
    long total = (long)n_epochs * (long)steps_per_epoch;
    if (total <= 0 || total > 100000000L) return -1;   // 上限 ~27.7h 仿真
    int total_steps = (int)total;

    // ---- 1. 每 epoch 抖动后特征（乘性抖动 + [0,1] 钳制）----
    sleep_rng_t rng;
    sleep_rng_init(&rng, cfg->seed);
    float jf[SS_SLEEP_MAX_EPOCHS][SLEEP_INPUTS];
    for (int e = 0; e < n_epochs; e++) {
        float base[SLEEP_INPUTS] = {
            features[e].hr, features[e].hrv, features[e].mov, features[e].dhr
        };
        for (int k = 0; k < SLEEP_INPUTS; k++) {
            double u = sleep_rng_uniform(&rng);
            float f = base[k] * (1.0f + cfg->jitter * (float)(2.0 * u - 1.0));
            if (f < 0.0f) f = 0.0f;
            if (f > 1.0f) f = 1.0f;
            jf[e][k] = f;
        }
    }

    // ---- 2. 脉冲表（每 epoch 每通道一段泊松流）----
    uint8_t *active = (uint8_t *)calloc(
        (size_t)SLEEP_INPUTS * (size_t)total_steps, sizeof(uint8_t));
    if (!active) return -1;
    for (int e = 0; e < n_epochs; e++) {
        int w0 = e * steps_per_epoch, w1 = w0 + steps_per_epoch;
        for (int ch = 0; ch < SLEEP_INPUTS; ch++) {
            sleep_gen_channel(active, total_steps,
                              cfg->rate_gain * jf[e][ch], &rng,
                              ch, w0, w1);
        }
    }

    // ---- 3. 单次 ss_net_run（fanin 状态不跨调用持久，必须一次跑完）----
    struct aic_neuron_cfg cfgs[SLEEP_NEURONS];
    struct ss_syn_node   syns[SLEEP_SYNAPSES];
    struct ss_net net;
    sleep_build_net(&net, cfgs, syns);

    if (ss_net_init_states(&net) != 0) { free(active); return -1; }
    int *fire_log = (int *)malloc((size_t)total_steps * (size_t)SLEEP_NEURONS
                                  * sizeof(int));
    if (!fire_log) {
        ss_net_free_states(&net);
        free(active);
        return -1;
    }

    s_active = active;
    s_total_steps = total_steps;
    ss_net_run(&net, total_steps, SLEEP_DT, sleep_input_fn, fire_log, NULL);
    s_active = NULL;

    // ---- 4. 按 epoch 聚合状态单元 spike 数并判定 ----
    for (int e = 0; e < n_epochs; e++) {
        int counts[SLEEP_STATES] = { 0, 0, 0 };
        for (int k = 0; k < steps_per_epoch; k++) {
            int step = e * steps_per_epoch + k;
            const int *row = &fire_log[(size_t)step * (size_t)SLEEP_NEURONS];
            for (int s = 0; s < SLEEP_STATES; s++)
                counts[s] += row[SLEEP_INPUTS + s];
        }
        ss_sleep_epoch_result_t *r = &results[e];
        r->epoch_index = e;
        r->f.hr  = jf[e][0];
        r->f.hrv = jf[e][1];
        r->f.mov = jf[e][2];
        r->f.dhr = jf[e][3];
        r->spikes[0] = counts[0];
        r->spikes[1] = counts[1];
        r->spikes[2] = counts[2];
        r->decision = sleep_decide(counts);
        r->expected = expected[e];
        r->correct  = (expected[e] != SS_SLEEP_TRANSITION
                       && r->decision == expected[e]) ? 1 : 0;
    }

    free(fire_log);
    ss_net_free_states(&net);
    free(active);
    return 0;
}

int ss_sleep_run(const ss_sleep_cfg_t *cfg,
                 ss_sleep_epoch_result_t *results, int *n_results) {
    if (!cfg || !results || !n_results) return -1;
    int n = ss_sleep_epoch_count(cfg);
    if (n < 1 || n > SS_SLEEP_MAX_EPOCHS) return -1;

    ss_sleep_features_t feats[SS_SLEEP_MAX_EPOCHS];
    int expected[SS_SLEEP_MAX_EPOCHS];
    for (int e = 0; e < SLEEP_SCRIPT_LEN; e++) {
        feats[e] = SLEEP_SCRIPT[e];
        expected[e] = SLEEP_EXPECTED[e];
    }
    if (cfg->include_transition) {
        feats[SLEEP_SCRIPT_LEN] = SLEEP_TRANSITION;
        expected[SLEEP_SCRIPT_LEN] = SS_SLEEP_TRANSITION;
    }

    int rc = ss_sleep_run_features(cfg, feats, expected, n, results);
    if (rc == 0) *n_results = n;
    return rc;
}

// ===== CLI =====

static const char *sleep_state_name(int code) {
    switch (code) {
    case SS_SLEEP_WAKE:        return "Wake";
    case SS_SLEEP_NREM:        return "NREM";
    case SS_SLEEP_REM:         return "REM";
    case SS_SLEEP_UNCERTAIN:   return "UNCERTAIN";
    case SS_SLEEP_TRANSITION:  return "转移";
    default:                   return "?";
    }
}

int ss_sleep_cli(const ss_sleep_cfg_t *cfg) {
    ss_sleep_cfg_t c;
    if (!cfg) {
        ss_sleep_cfg_default(&c);
        cfg = &c;
    }

    ss_sleep_epoch_result_t results[SS_SLEEP_MAX_EPOCHS];
    int n = 0;
    int rc = ss_sleep_run(cfg, results, &n);
    if (rc != 0) {
        fprintf(stderr, "[致命] 睡眠分期仿真失败 (rc=%d)\n", rc);
        return 1;
    }

    printf("===== 睡眠分期最小原型（范式验证 demo，非临床）=====\n");
    printf("诚实声明：特征为演示性合成值（未做临床标定）；权重为手设演示标定\n");
    printf("          （非学习产物）。本原型仅验证「SS 单元互连做模式分类」\n");
    printf("          范式，不宣称睡眠监测/诊断能力。\n");
    printf("参数: seed=%u  jitter=±%.0f%%  epoch=%ds  rate_gain=%.0fHz/单位  "
           "epochs=%d（%d 标注 + %d 转移）\n",
           cfg->seed, cfg->jitter * 100.0f, cfg->epoch_s, cfg->rate_gain,
           n, SLEEP_SCRIPT_LEN, n - SLEEP_SCRIPT_LEN);
    printf("-----------------------------------------------------------"
           "---------------------------\n");
    printf(" epoch   hr    hrv   mov   dhr  |  Wake  NREM   REM  |"
           " 判定       期望       结果\n");
    printf("-----------------------------------------------------------"
           "---------------------------\n");

    int scored = 0, correct = 0;
    int dist[SLEEP_STATES + 2] = { 0, 0, 0, 0, 0 };  // W/N/R/UNCERTAIN/转移
    for (int e = 0; e < n; e++) {
        const ss_sleep_epoch_result_t *r = &results[e];
        printf("  %3d  %.3f  %.3f  %.3f  %.3f  | %5d %5d %5d  | %-10s  %-10s  %s\n",
               r->epoch_index, r->f.hr, r->f.hrv, r->f.mov, r->f.dhr,
               r->spikes[0], r->spikes[1], r->spikes[2],
               sleep_state_name(r->decision),
               sleep_state_name(r->expected),
               r->expected == SS_SLEEP_TRANSITION ? "（不计）"
                   : (r->correct ? "OK" : "MISS"));
        if (r->expected == SS_SLEEP_TRANSITION) {
            dist[4]++;
        } else {
            scored++;
            if (r->correct) correct++;
            dist[r->decision == SS_SLEEP_UNCERTAIN ? 3 : r->decision]++;
        }
    }
    printf("-----------------------------------------------------------"
           "---------------------------\n");
    printf("标注 epoch 准确率: %d/%d（转移 epoch %d 个不计入）\n",
           correct, scored, n - SLEEP_SCRIPT_LEN);
    printf("判定分布: Wake=%d NREM=%d REM=%d UNCERTAIN=%d 转移=%d\n",
           dist[0], dist[1], dist[2], dist[3], dist[4]);

    int pass = (scored > 0 && correct == scored);
    printf("结论: %s —— 退出码 %d\n", pass ? "PASS" : "FAIL", pass ? 0 : 1);
    return pass ? 0 : 1;
}
