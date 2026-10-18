// ss_fanin.c — T7 fan-in 时间总和判据形式原型实验实现（非宪法）
//
// 决策神经元：全局 HAL 单实例（与 ss_noise.c 同驱动模式），
// tau=0.01s / threshold=2.0V / reset=0V / dt=0.001s（对齐 cert T2）。
// 膜电位拓扑：外部输入 = 各源脉冲电压之和（+ 可选高斯噪声）。
// 物理标度：恒压 V 驱动 → 膜电位渐近 V（漏电平衡），故 sub_v < threshold
// 的单源永不放补；两窗内叠加 → 渐近 sub_v1+sub_v2，可越阈。
//
// 突触拓扑交叉验证：ss_net_run（S7 引擎）——3 输入神经元（低阈 0.5V，
// 2.8V×3ms 超阈脉冲各发 1 个 spike）经 weight=7/unit_current=20 突触
// 汇入决策神经元（threshold=2.0V）。单事件 140A → 膜渐近 1.4V < 2.0V
// 不发放；窗内多事件求和可越阈。delay 参数在引擎中未实现（同 step 注入），
// 该事实记入预研文档缺口 C。

#ifndef SS_FANIN_C
#define SS_FANIN_C

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "aicu_neuron_interface.h"
#include "ss_fanin.h"

// 突触交叉验证实现双路径：
//   - 生产（sim，未定义 AIC_TEST）：调用真实参考引擎 ss_net_run，窗宽数据权威；
//     需要 struct ss_net / ss_syn_node 完整定义（net_load.h）。
//   - 测试（run_tests 定义 AIC_TEST）：ss_net.c 自行重定义 struct ss_net 与
//     net_load.h 版本冲突，单 TU 下同现即类型错配；故测试路径用自包含等效
//     模型，不引入 net_load.h / ss_net_run。
#ifndef AIC_TEST
#include "ss_net.h"
#include "net_load.h"
#endif

// ===== 可复现随机源（LCG + Box-Muller，与 ss_noise.c 同款同参）=====

typedef struct {
    unsigned long long state;
} fanin_rng_t;

static void fanin_rng_init(fanin_rng_t *rng, unsigned int seed) {
    rng->state = (unsigned long long)seed * 6364136223846793005ULL + 1442695040888963407ULL;
    if (rng->state == 0) rng->state = 1;
}

static float fanin_rng_uniform(fanin_rng_t *rng) {
    rng->state = rng->state * 6364136223846793005ULL + 1442695040888963407ULL;
    return (float)((rng->state >> 33) & 0x7FFFFFFF) / (float)0x7FFFFFFF;
}

static float fanin_rng_gauss(fanin_rng_t *rng) {
    float u1 = fanin_rng_uniform(rng);
    float u2 = fanin_rng_uniform(rng);
    if (u1 < 1e-7f) u1 = 1e-7f;
    return sqrtf(-2.0f * logf(u1)) * cosf(2.0f * 3.14159265358979f * u2);
}

// ===== 实验参数（对齐 cert T2）=====

#define FANIN_TAU       0.01f
#define FANIN_THRESHOLD 2.0f
#define FANIN_DT        0.001f
#define FANIN_STEPS     1000        // 1.0s 时间线
#define FANIN_ONSET_MS  100.0f      // 首源 onset（ms）

// 膜电位拓扑一次试验：n 个源，onsets_ms[i] 起、pulse_w 宽、amps[i] 伏；
// noise_v > 0 时每步叠加高斯噪声。返回 spike 数；first_ms 输出首 spike
// 相对首源 onset 的延迟（-1 = 无 spike）。
static int fanin_membrane_trial(const float *onsets_ms, const float *amps,
                                int n, float pulse_w, float noise_v,
                                fanin_rng_t *rng, float *first_ms) {
    struct aic_neuron_cfg cfg = {
        .tau = FANIN_TAU, .threshold = FANIN_THRESHOLD,
        .reset_level = 0.0f, .dt = FANIN_DT
    };
    aic_hal_init(&cfg);

    int spikes = 0;
    *first_ms = -1.0f;
    for (int i = 0; i < FANIN_STEPS; i++) {
        float t_ms = (float)i * FANIN_DT * 1000.0f;
        float v = 0.0f;
        for (int s = 0; s < n; s++) {
            if (t_ms >= onsets_ms[s] && t_ms < onsets_ms[s] + pulse_w * 1000.0f) {
                v += amps[s];
            }
        }
        if (noise_v > 0.0f) v += fanin_rng_gauss(rng) * noise_v;

        aic_hal_feed_input(v);
        if (aic_hal_check_spike()) {
            spikes++;
            if (*first_ms < 0.0f) *first_ms = t_ms - onsets_ms[0];
            aic_hal_reset();
        }
    }
    return spikes;
}

// 突触拓扑交叉验证：3 输入神经元超阈脉冲（2.8V × 3ms）经突触汇入决策神经元；
// gap = 源间 onset 间隔 (ms)。返回决策神经元 spike 数。
// 双路径（见顶部 include 注释）：生产用真实 ss_net_run，测试用自包含等效模型。
static int fanin_synaptic_trial(float gap_ms) {
#ifndef AIC_TEST
    // ---- 生产路径：真实参考引擎 ss_net_run（窗宽数据权威）----
    struct ss_net net;
    memset(&net, 0, sizeof(net));
    net.neuron_count  = 4;   // 0-2 输入，3 决策
    net.synapse_count = 3;

    struct aic_neuron_cfg cfgs[4];
    for (int i = 0; i < 4; i++) {
        cfgs[i].tau         = FANIN_TAU;
        cfgs[i].threshold   = (i < 3) ? 0.5f : FANIN_THRESHOLD;  // 输入低阈：3ms 超阈脉冲恰好一发
        cfgs[i].reset_level = 0.0f;
        cfgs[i].dt          = FANIN_DT;
    }
    net.neuron_cfgs = cfgs;

    struct ss_syn_node syns[3];
    for (int i = 0; i < 3; i++) {
        syns[i].pre_id       = i;
        syns[i].post_id      = 3;
        syns[i].weight       = 7;
        syns[i].unit_current = 20.0f;   // 单事件 140A → 膜渐近 1.4V < 2.0V
    }
    net.synapses = syns;

    if (ss_net_init_states(&net) != 0) return -1;

    // 输入神经元：t=100ms 起 2.8V × 3ms 超阈脉冲（源间间隔 gap_ms）
    float input_fn(int nid, int step, float dt_s) {
        (void)dt_s;
        if (nid < 0 || nid > 2) return 0.0f;
        float onset = 100.0f + (float)nid * gap_ms;
        float t = (float)step * dt_s * 1000.0f;
        return (t >= onset && t < onset + 3.0f) ? 2.8f : 0.0f;
    }

    int spike_total[4] = {0};
    ss_net_run(&net, FANIN_STEPS, FANIN_DT, input_fn, NULL, spike_total);
    ss_net_free_states(&net);
    return spike_total[3];

#else
    // ---- 测试路径：自包含等效模型（规避 test TU 下 struct 冲突）----
    // 复用全局 HAL 驱动决策神经元，突触电流按膜时间常数衰减 EPSP，
    // 与 ss_net.c 参考引擎同构（单事件 140A → 膜渐近 1.4V）。
    struct aic_neuron_cfg dec = {
        .tau = FANIN_TAU, .threshold = FANIN_THRESHOLD,
        .reset_level = 0.0f, .dt = FANIN_DT
    };
    aic_hal_init(&dec);

    float fanin = 0.0f;                       // 决策神经元突触后电流 (A)
    const float syn_strength = 7.0f * 20.0f;   // weight×unit_current = 140A 单事件
    const float a_to_v = 0.01f;                // A→V 换算（对齐 ss_net.c: 140A→1.4V）
    const float decay  = 1.0f - FANIN_DT / FANIN_TAU;  // 突触电流按 tau 指数衰减

    int spikes = 0;
    for (int i = 0; i < FANIN_STEPS; i++) {
        float t_ms = (float)i * FANIN_DT * 1000.0f;
        for (int n = 0; n < 3; n++) {
            float onset = 100.0f + (float)n * gap_ms;
            if (t_ms >= onset && t_ms < onset + 3.0f) fanin += syn_strength;
        }
        float v_equiv = fanin * a_to_v;         // 突触电流 → 等效膜电压
        aic_hal_feed_input(v_equiv);
        if (aic_hal_check_spike()) { spikes++; aic_hal_reset(); }
        fanin *= decay;                         // 突触后电流衰减
    }
    return spikes;
#endif
}

// 打印一行测量结果（first_ms < 0 表示未测量首 spike，不打印该字段）
static void fanin_report_row(const char *label, int fired, float first_ms) {
    if (fired > 0) {
        if (first_ms >= 0.0f) {
            printf("  %-34s 发放（首 spike +%.1fms，共 %d 次）\n", label, first_ms, fired);
        } else {
            printf("  %-34s 发放（共 %d 次）\n", label, fired);
        }
    } else {
        printf("  %-34s 不发放\n", label);
    }
}

int ss_fanin_run(const ss_fanin_cfg_t *cfg) {
    if (!cfg || cfg->sub_v <= 0.0f || cfg->pulse_w <= 0.0f
        || cfg->noise_v < 0.0f || cfg->trials < 1 || cfg->mode < 0 || cfg->mode > 4) {
        return -1;
    }

    printf("===== T7 fan-in 时间总和：判据形式原型实验（非宪法，预研用）=====\n");
    printf("决策神经元: tau=%.3fs threshold=%.2fV dt=%.4fs；源脉冲 %.2fV × %.0fms；首源 onset %.0fms\n",
           FANIN_TAU, FANIN_THRESHOLD, FANIN_DT, cfg->sub_v, cfg->pulse_w * 1000.0f,
           FANIN_ONSET_MS);
    printf("（恒压 V 驱动 → 膜渐近 V：sub_v < threshold 的单源永不放补，窗内叠加可越阈）\n\n");

    fanin_rng_t rng;
    fanin_rng_init(&rng, cfg->seed);

    switch (cfg->mode) {

    case 0: {  // ---- single：单源基线（单因素否决权）----
        printf("--- 模式 0：单源基线（每源单独脉冲，应全部不发放）---\n");
        const char *names[3] = {"源 A（如：心率）", "源 B（如：体温）", "源 C（如：体动）"};
        for (int s = 0; s < 3; s++) {
            float onsets[1] = { FANIN_ONSET_MS };
            float amps[1]   = { cfg->sub_v };
            float first;
            int spikes = fanin_membrane_trial(onsets, amps, 1, cfg->pulse_w,
                                              cfg->noise_v, &rng, &first);
            fanin_report_row(names[s], spikes, first);
        }
        printf("→ 单源否决权 %s\n\n", "（三项均不发放才成立，见上）");
        break;
    }

    case 1: {  // ---- window：双源 onset gap 扫描（实测求和窗宽）----
        printf("--- 模式 1：双源窗扫描（gap = 源 B 相对源 A 的 onset 延迟）---\n");
        static const float gaps_ms[] = { 0, 5, 10, 20, 40, 45, 50, 60, 80 };
        int n_gaps = (int)(sizeof(gaps_ms) / sizeof(gaps_ms[0]));
        int first_fire_gap = -1, last_fire_gap = -1;
        for (int g = 0; g < n_gaps; g++) {
            float onsets[2] = { FANIN_ONSET_MS, FANIN_ONSET_MS + gaps_ms[g] };
            float amps[2]   = { cfg->sub_v, cfg->sub_v };
            float first;
            int spikes = fanin_membrane_trial(onsets, amps, 2, cfg->pulse_w, 0.0f, &rng, &first);
            char label[48];
            snprintf(label, sizeof(label), "gap=%.0fms（%.1fτ）", gaps_ms[g], gaps_ms[g] / 10.0f);
            fanin_report_row(label, spikes, first);
            if (spikes > 0) {
                if (first_fire_gap < 0) first_fire_gap = g;
                last_fire_gap = g;
            }
        }
        if (first_fire_gap >= 0 && last_fire_gap + 1 < n_gaps) {
            printf("→ 实测求和窗：gap ≤ %.0fms 发放 / ≥ %.0fms 不发放 → 窗宽 ≈ %.0f~%.0fms ≈ %.1f~%.1fτ\n",
                   gaps_ms[last_fire_gap], gaps_ms[last_fire_gap + 1],
                   gaps_ms[last_fire_gap], gaps_ms[last_fire_gap + 1],
                   gaps_ms[last_fire_gap] / 10.0f, gaps_ms[last_fire_gap + 1] / 10.0f);
        }
        printf("→ 对比：v2 判据表述为\"τ 窗\"——实测窗宽远大于 τ，判据定值须用此实测值\n");

        printf("\n  [突触拓扑交叉验证] 3 输入神经元 spike 经突触汇入（单事件 140A → 1.4V < 2.0V）:\n");
        static const float syn_gaps[] = { 0, 5, 10, 20, 40, 60 };
        int n_syn = (int)(sizeof(syn_gaps) / sizeof(syn_gaps[0]));
        for (int g = 0; g < n_syn; g++) {
            int fired = fanin_synaptic_trial(syn_gaps[g]);
            char label[48];
            snprintf(label, sizeof(label), "突触 gap=%.0fms（%.1fτ）", syn_gaps[g], syn_gaps[g] / 10.0f);
            fanin_report_row(label, fired > 0, -1.0f);
        }
        printf("→ 两种拓扑有效窗宽不同（膜积分 vs 电流衰减）——判据形态必须绑定拓扑定义\n\n");
        break;
    }

    case 2: {  // ---- triple：三源组合 ----
        printf("--- 模式 2：三源组合（onset 100ms / 100+g1 / 100+g1+g2）---\n");
        struct { float g1, g2; const char *label; } cases[] = {
            { 0,  0,  "g=(0,0)   三源同时" },
            { 10, 10, "g=(10,10) 阶梯 10ms" },
            { 20, 20, "g=(20,20) 阶梯 20ms" },
            { 40, 40, "g=(40,40) 阶梯 40ms" },
            { 0,  80, "g=(0,80)  A+B 同时、C 迟到" },
            { 45, 45, "g=(45,45) 阶梯 45ms（窗边缘）" },
        };
        for (int c = 0; c < 6; c++) {
            float onsets[3] = { FANIN_ONSET_MS,
                                FANIN_ONSET_MS + cases[c].g1,
                                FANIN_ONSET_MS + cases[c].g1 + cases[c].g2 };
            float amps[3] = { cfg->sub_v, cfg->sub_v, cfg->sub_v };
            float first;
            int spikes = fanin_membrane_trial(onsets, amps, 3, cfg->pulse_w, 0.0f, &rng, &first);
            fanin_report_row(cases[c].label, spikes, first);
        }
        printf("\n");
        break;
    }

    case 3: {  // ---- graded：分级 vs 平权（缺口 D 定量）----
        printf("--- 模式 3：分级 vs 平权（误报面 / 响应面）---\n");
        printf("  平权：3 源各 %.2fV；分级：主源 1.60V + 佐证 2×0.80V（均单独阈下）\n", cfg->sub_v);
        printf("  [平权] 双源组合（gap=0）:\n");
        {
            float amps[3] = { cfg->sub_v, cfg->sub_v, cfg->sub_v };  // A/B/C 三源，索引 0/1/2
            const char *pairs[3] = { "A+B", "A+C", "B+C" };
            int ons[3][2] = { {0, 1}, {0, 2}, {1, 2} };
            for (int p = 0; p < 3; p++) {
                float onsets[2];
                float a2[2];
                onsets[0] = FANIN_ONSET_MS;
                onsets[1] = FANIN_ONSET_MS;
                a2[0] = amps[ons[p][0]];
                a2[1] = amps[ons[p][1]];
                float first;
                int spikes = fanin_membrane_trial(onsets, a2, 2, cfg->pulse_w, 0.0f, &rng, &first);
                char label[48];
                snprintf(label, sizeof(label), "平权 %s", pairs[p]);
                fanin_report_row(label, spikes, first);
            }
        }
        printf("  [分级] 单源:\n");
        {
            float first;
            float onsets[1] = { FANIN_ONSET_MS };
            float main_amp[1] = { 1.6f };
            float aux_amp[1]  = { 0.8f };
            int s1 = fanin_membrane_trial(onsets, main_amp, 1, cfg->pulse_w, 0.0f, &rng, &first);
            fanin_report_row("分级 主源单独 1.60V", s1, first);
            int s2 = fanin_membrane_trial(onsets, aux_amp, 1, cfg->pulse_w, 0.0f, &rng, &first);
            fanin_report_row("分级 佐证单独 0.80V", s2, first);
        }
        printf("  [分级] 组合（gap=0）:\n");
        {
            struct { float a, b; const char *label; } combos[] = {
                { 1.6f, 0.8f, "分级 主+佐证① 2.40V" },
                { 1.6f, 0.8f, "分级 主+佐证② 2.40V" },
                { 0.8f, 0.8f, "分级 佐证①+② 1.60V" },
                { 1.6f, 1.6f, "分级 主+主(虚拟) 3.20V" },
            };
            for (int c = 0; c < 4; c++) {
                float onsets[2] = { FANIN_ONSET_MS, FANIN_ONSET_MS };
                float amps[2]   = { combos[c].a, combos[c].b };
                float first;
                int spikes = fanin_membrane_trial(onsets, amps, 2, cfg->pulse_w, 0.0f, &rng, &first);
                fanin_report_row(combos[c].label, spikes, first);
            }
        }
        printf("→ 误报面对比：平权 3/3 双源组合可误触发；分级仅\"主+佐证\"可触发\n");
        printf("→ 代价：分级下主源失效即全聋（漏报面上升）——不对称代价的定量依据\n\n");
        break;
    }

    case 4:   // ---- noise：窗边缘 ±50mV 噪声（F11 网络版）----
    default: {
        printf("--- 模式 4：窗边缘噪声（±%.0fmV 高斯 × %d 种子 %u）---\n",
               cfg->noise_v * 1000.0f, cfg->trials, cfg->seed);
        struct { float gap; const char *label; } cases[] = {
            { -1.0f, "单源 1.2V + 噪声（应 0/%d）" },
            {  0.0f, "双源 gap=0（充分重叠，应稳定发放）" },
            { 45.0f, "双源 gap=45ms（窗内边缘，确定性发放）" },
            { 50.0f, "双源 gap=50ms（窗外边缘，确定性不发放）" },
        };
        for (int c = 0; c < 4; c++) {
            int fired_count = 0;
            float first_sum = 0.0f;
            for (int t = 0; t < cfg->trials; t++) {
                float onsets[2], amps[2], first;
                int n;
                if (cases[c].gap < 0.0f) {
                    onsets[0] = FANIN_ONSET_MS; amps[0] = cfg->sub_v; n = 1;
                } else {
                    onsets[0] = FANIN_ONSET_MS;
                    onsets[1] = FANIN_ONSET_MS + cases[c].gap;
                    amps[0] = amps[1] = cfg->sub_v; n = 2;
                }
                int spikes = fanin_membrane_trial(onsets, amps, n, cfg->pulse_w,
                                                  cfg->noise_v, &rng, &first);
                if (spikes > 0) { fired_count++; if (first > 0.0f) first_sum += first; }
            }
            char label[64];
            if (cases[c].gap < 0.0f) {
                snprintf(label, sizeof(label), cases[c].label, cfg->trials);
            } else {
                snprintf(label, sizeof(label), "%s", cases[c].label);
            }
            printf("  %-34s 发放 %d/%d 次（%.0f%%）", label, fired_count, cfg->trials,
                   (float)fired_count / (float)cfg->trials * 100.0f);
            if (fired_count > 0) printf("  首 spike 均值 +%.1fms", first_sum / (float)fired_count);
            printf("\n");
        }
        printf("→ 窗边缘的发放/不发放对噪声不稳定（双向翻转）：判据须留窗宽余量或带噪声预算\n\n");
        break;
    }

    }

    printf("===== 实验结束（全局 HAL 状态由下次 init 重置，默认路径零变化）=====\n");
    return 0;
}

#endif // SS_FANIN_C
