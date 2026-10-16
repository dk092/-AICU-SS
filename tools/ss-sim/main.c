// tools/ss-sim/main.c — AICU-SS PC 模拟器 v0.2
//
// 与 v0.1 的区别：
//   - 支持命令行参数：--weight-file / --duration / --bpm / --threshold / --raster
//   - 指定 --weight-file 时从 JSON 加载完整网络（多神经元 + 多突触）
//   - 没指定时，回退到内嵌的默认 8 路天平网络
//   - 跑完后输出 Spike Raster CSV（符合 FORMAT.md §3 定义）
//
// 编译：gcc -I specs tools/ss-sim/main.c tools/ss-sim/ss_neuron.c
//            tools/ss-sim/ss_synapse.c tools/ss-sim/net_load.c -lm -o ss-sim
//
// 运行示例：
//   ./ss-sim                                    # 默认内嵌网络，60s，150bpm
//   ./ss-sim --duration 120 --bpm 180           # 改仿真时长和心率
//   ./ss-sim --weight-file net.json --raster out.csv
//   ./ss-sim --threshold 1.8                    # 覆盖默认阈值（单神经元模式）

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "aicu_neuron_interface.h"
#include "aicu_synapse_interface.h"

#include "net_load.h"

// ---- mismatch 扩展接口（ss_neuron.c 提供，非宪法）----
extern void aic_ss_set_mismatch(float tau_stddev, float threshold_mv,
                                float threshold_ov_mv, float reset_pct,
                                unsigned int seed);

// ---- 参数默认值 ----

#define SIM_DT_DEFAULT        0.001f   // 仿真步长 1ms
#define SIM_DURATION_DEFAULT  60.0f
#define HEART_BPM_DEFAULT     150.0f
#define HEART_VOLT_HIGH       2.8f     // 收缩压分压
#define HEART_VOLT_LOW        1.6f     // 舒张压分压
#define REFRACTORY_MS_DEFAULT 200

// ---- 内嵌默认网络（8 路天平，ss-balance-v1 等价）----
// 不指定 --weight-file 时用这个。

static struct aic_neuron_cfg  default_cfgs[8];
static struct ss_syn_node    default_syns[8];

static void build_default_network(struct ss_net *net) {
    memset(net, 0, sizeof(*net));
    net->neuron_count  = 8;
    net->synapse_count = 8;
    net->neuron_cfgs   = default_cfgs;
    net->synapses      = default_syns;
    for (int i = 0; i < 8; i++) {
        default_cfgs[i].tau          = 0.01f;
        default_cfgs[i].threshold    = 2.0f;
        default_cfgs[i].reset_level  = 0.0f;
        default_syns[i].pre_id       = i;
        default_syns[i].post_id      = i;
        default_syns[i].weight       = 1;
        default_syns[i].unit_current = 1.0f;
    }
}

// ---- 模拟心率波形（与 v0.1 相同，方波简化）----

static float heart_wave(float t_s, float bpm) {
    float period = 60.0f / bpm;
    float phase  = fmodf(t_s, period);
    if (phase < period / 3.0f) return HEART_VOLT_HIGH;
    return HEART_VOLT_LOW;
}

// ---- 命令行参数解析 ----

typedef struct {
    const char *weight_file;   // NULL = 用内嵌默认网络
    const char *raster_file;   // NULL = 输出到 stdout
    float       duration;
    float       bpm;
    float       threshold_override;  // < 0 = 不覆盖
    int         show_help;

    // ---- Device Mismatch（硬件制造公差模拟，非宪法）----
    int         mismatch_enable;     // 1 = 开启制造公差模拟
    int         mismatch_seed;       // 0 = 自动（用 time）
    float       mismatch_tau;        // τ 相对抖动标准差（默认 0.05）
    float       mismatch_thresh_mv;  // threshold mV 抖动（默认 10.0）
    float       mismatch_ov_mv;      // 比较器失调 mV（默认 5.0）
    float       mismatch_reset_pct;  // reset_level 百分比抖动（默认 0.02）
} cli_args_t;

// mismatch 默认公差值（对应 RC ±5% → τ ±10%、threshold ±10mV、比较器失调 ±5mV、reset ±2%）
#define MISMATCH_DEFAULT_TAU       0.05f
#define MISMATCH_DEFAULT_THRESH_MV 10.0f
#define MISMATCH_DEFAULT_OV_MV     5.0f
#define MISMATCH_DEFAULT_RESET_PCT 0.02f

static int parse_args(int argc, char **argv, cli_args_t *a) {
    memset(a, 0, sizeof(*a));
    a->duration          = SIM_DURATION_DEFAULT;
    a->bpm               = HEART_BPM_DEFAULT;
    a->threshold_override = -1.0f;
    // mismatch 默认公差（先存默认值，--mismatch 出现时才真正启用）
    a->mismatch_tau       = MISMATCH_DEFAULT_TAU;
    a->mismatch_thresh_mv = MISMATCH_DEFAULT_THRESH_MV;
    a->mismatch_ov_mv     = MISMATCH_DEFAULT_OV_MV;
    a->mismatch_reset_pct = MISMATCH_DEFAULT_RESET_PCT;

    for (int i = 1; i < argc; i++) {
        const char *p = argv[i];
        if (strcmp(p, "--weight-file") == 0 && i + 1 < argc) {
            a->weight_file = argv[++i];
        } else if (strcmp(p, "--raster") == 0 && i + 1 < argc) {
            a->raster_file = argv[++i];
        } else if (strcmp(p, "--duration") == 0 && i + 1 < argc) {
            a->duration = (float)atof(argv[++i]);
        } else if (strcmp(p, "--bpm") == 0 && i + 1 < argc) {
            a->bpm = (float)atof(argv[++i]);
        } else if (strcmp(p, "--threshold") == 0 && i + 1 < argc) {
            a->threshold_override = (float)atof(argv[++i]);
        } else if (strcmp(p, "--mismatch") == 0) {
            a->mismatch_enable = 1;
        } else if (strcmp(p, "--mismatch-seed") == 0 && i + 1 < argc) {
            a->mismatch_seed = atoi(argv[++i]);
        } else if (strcmp(p, "--mismatch-tau") == 0 && i + 1 < argc) {
            a->mismatch_tau = (float)atof(argv[++i]);
        } else if (strcmp(p, "--mismatch-thresh-mv") == 0 && i + 1 < argc) {
            a->mismatch_thresh_mv = (float)atof(argv[++i]);
        } else if (strcmp(p, "--mismatch-ov-mv") == 0 && i + 1 < argc) {
            a->mismatch_ov_mv = (float)atof(argv[++i]);
        } else if (strcmp(p, "--mismatch-reset-pct") == 0 && i + 1 < argc) {
            a->mismatch_reset_pct = (float)atof(argv[++i]);
        } else if (strcmp(p, "-h") == 0 || strcmp(p, "--help") == 0) {
            a->show_help = 1;
        } else {
            fprintf(stderr, "未知参数: %s\n", p);
            return -1;
        }
    }
    return 0;
}

static void print_help(void) {
    printf("用法: ss-sim [选项]\n");
    printf("  --weight-file <path>   加载 JSON 权重文件（缺省用内嵌 8 路天平网络）\n");
    printf("  --duration <秒>        仿真总时长（缺省 60）\n");
    printf("  --bpm <次数/分>        模拟心率（缺省 150）\n");
    printf("  --threshold <V>        覆盖所有神经元的 threshold（缺省由网络定义）\n");
    printf("  --raster <path>        Spike Raster CSV 输出路径（缺省 stdout）\n");
    printf("  -h, --help             显示本帮助\n");
    printf("\n制造公差模拟（不进入 AICU-Ready 宪法，仅 ss-sim 扩展）：\n");
    printf("  --mismatch                 开启硬件制造公差模拟（使用默认值）\n");
    printf("  --mismatch-seed <int>      固定随机种子（0 = 自动用 time，用于复现）\n");
    printf("  --mismatch-tau <float>     τ 相对抖动标准差（缺省 0.05，即 ±5%%）\n");
    printf("  --mismatch-thresh-mv <mV>  threshold 抖动（缺省 10.0mV）\n");
    printf("  --mismatch-ov-mv <mV>      比较器失调（缺省 5.0mV）\n");
    printf("  --mismatch-reset-pct <pct> reset_level 抖动百分比（缺省 0.02，即 ±2%%）\n");
}

// ---- 简易 spike 环形缓冲（避免用动态数组）----

#define MAX_SPIKES 8192

typedef struct {
    float timestamp_s;
    int   neuron_id;
} spike_rec_t;

// ---- 主程序 ----

int main(int argc, char **argv) {
    cli_args_t args;
    if (parse_args(argc, argv, &args) < 0 || args.show_help) {
        print_help();
        return args.show_help ? 0 : 1;
    }

    printf("===== AICU-SS PC Simulator v0.2 =====\n\n");

    // --- 1. 加载网络 ---
    struct ss_net net;
    int   net_loaded_from_json = 0;
    if (args.weight_file) {
        printf("[加载] 权重文件: %s\n", args.weight_file);
        if (ss_net_load(args.weight_file, &net) != 0) {
            fprintf(stderr, "[致命] 网络加载失败\n");
            return 1;
        }
        net_loaded_from_json = 1;
    } else {
        printf("[加载] 使用内嵌默认网络 (8 路天平)\n");
        build_default_network(&net);
    }

    ss_net_print(&net);

    // --- 2. 阈值覆盖 ---
    if (args.threshold_override > 0.0f) {
        printf("[覆盖] 所有神经元 threshold 设为 %.2fV\n", args.threshold_override);
        for (int i = 0; i < net.neuron_count; i++) {
            net.neuron_cfgs[i].threshold = args.threshold_override;
        }
    }

    printf("[仿真] duration=%.1fs  bpm=%.1f\n\n", args.duration, args.bpm);

    // --- 2.5 制造公差模拟（在 HAL init 之前开启，init_state 时注入）---
    if (args.mismatch_enable) {
        printf("[Mismatch] 开启制造公差模拟:\n");
        printf("    tau_stddev=%.4f  threshold_mv=%.1f  threshold_ov_mv=%.1f  reset_pct=%.4f\n",
               args.mismatch_tau, args.mismatch_thresh_mv,
               args.mismatch_ov_mv, args.mismatch_reset_pct);
        if (args.mismatch_seed) printf("    seed=%d（固定，可复现）\n", args.mismatch_seed);
        else                    printf("    seed=自动（time）\n");
        aic_ss_set_mismatch(args.mismatch_tau, args.mismatch_thresh_mv,
                            args.mismatch_ov_mv, args.mismatch_reset_pct,
                            (unsigned int)args.mismatch_seed);
    } else {
        aic_ss_set_mismatch(0, 0, 0, 0, 0);  // 确保关闭（向后兼容）
    }

    // --- 3. 配置 HAL（v0.1 全局单实例模式，使用第一个神经元的配置）---
    aic_hal_init(&net.neuron_cfgs[0]);

    // 突触：对每个自连接（pre==post），用 weight=+1 的直通配置
    // 注：ss_synapse.c 也是单实例，真实多突触场景需要在固件侧扩展。
    // 这里挑第一个自连接（如果存在），否则挑第一个突触。
    struct aic_synapse_cfg scfg;
    scfg.weight       = 1;
    scfg.unit_current = 1.0f;
    if (net.synapse_count > 0) {
        int pick = 0;
        for (int i = 0; i < net.synapse_count; i++) {
            if (net.synapses[i].pre_id == net.synapses[i].post_id) { pick = i; break; }
        }
        scfg.weight       = net.synapses[pick].weight;
        scfg.unit_current = net.synapses[pick].unit_current;
    }
    aic_syn_hal_init(&scfg);

    // --- 4. 跑仿真 ---
    int total_steps = (int)(args.duration / SIM_DT_DEFAULT);
    int refractory_steps = 0;
    int spike_total = 0;
    int spike_time_idx = 0;
    float spike_times[64];

    spike_rec_t spike_buf[MAX_SPIKES];

    for (int i = 0; i < total_steps; i++) {
        float t_s   = i * SIM_DT_DEFAULT;
        float v_in  = heart_wave(t_s, args.bpm);

        if (refractory_steps > 0) {
            refractory_steps--;
        } else {
            aic_hal_feed_input(v_in);
        }

        if (aic_hal_check_spike()) {
            spike_total++;
            aic_hal_reset();
            refractory_steps = (int)(REFRACTORY_MS_DEFAULT * SIM_DT_DEFAULT * 1000.0f);

            if (spike_time_idx < (int)(sizeof(spike_times) / sizeof(spike_times[0]))) {
                spike_times[spike_time_idx++] = t_s;
            }
            if (spike_total <= 10) {
                printf("  SPIKE #%d  t=%.3fs  membrane=%.3fV  v_in=%.2fV\n",
                       spike_total, t_s, aic_hal_read_membrane(), v_in);
            }

            // 多神经元模式下，这里简化为 channel 0（全局单实例 HAL 只能表示一个）
            if (spike_total < MAX_SPIKES) {
                spike_buf[spike_total].timestamp_s = t_s;
                spike_buf[spike_total].neuron_id   = 0;
            }
        }
    }

    // --- 5. 结果输出 ---
    printf("\n--- 仿真摘要 ---\n");
    printf("Duration: %.1fs  Steps: %d  Total spikes: %d\n", args.duration, total_steps, spike_total);
    printf("Expected spikes (~%.0f bpm × %.1fs / 60): ~%.0f\n",
           args.bpm, args.duration, args.bpm * args.duration / 60.0f);

    if (spike_time_idx >= 2) {
        float avg = 0.0f;
        for (int j = 1; j < spike_time_idx; j++) avg += spike_times[j] - spike_times[j - 1];
        avg /= (float)(spike_time_idx - 1);
        float detected = 60.0f / avg;
        printf("Detected avg interval: %.3fs → %.1f bpm\n", avg, detected);
        if (fabsf(detected - args.bpm) < 5.0f) {
            printf("✅ MATCH (AICU-SS neuron mirrors heart rate correctly)\n");
        } else {
            printf("⚠ MISMATCH (检查 dt/tau/threshold 参数)\n");
        }
    }

    // --- 6. Spike Raster CSV 输出（符合 FORMAT.md §3）---
    FILE *out = args.raster_file ? fopen(args.raster_file, "w") : stdout;
    if (out) {
        if (args.raster_file) printf("\n[输出] Spike Raster → %s\n", args.raster_file);
        fprintf(out, "timestamp_s,neuron_id,spike\n");
        for (int i = 0; i < spike_total && i < MAX_SPIKES; i++) {
            fprintf(out, "%.3f,%d,1\n", spike_buf[i].timestamp_s, spike_buf[i].neuron_id);
        }
        if (args.raster_file) fclose(out);
    }

    // --- 7. 清理 ---
    if (net_loaded_from_json) {
        ss_net_free(&net);
    }
    // 内嵌网络的内存是静态的，不需要 free

    printf("\nDone.\n");
    return 0;
}
