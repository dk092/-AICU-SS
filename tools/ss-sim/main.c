// tools/ss-sim/main.c — AICU-SS PC 模拟器 v0.5.0
//
// v0.5.0 变更：新增 --mode network 多神经元 SNN 模式（fan-in / fan-out）。
//   不传 --mode / --weight-file 时走 legacy 全局单实例模式（v0.2 行为保持不变）。
//   传 --mode network 或 --weight-file 时，启用 ss_net 网络引擎层。
// v0.5.1 变更：新增 --dual-threshold 番茄灯双阈值实验模式（非宪法扩展，
//   与 --mismatch 同级；v0.5 草案"启动强制+停止机制可枚举"的 PC 先行，
//   见 doc/ORG_EVOLUTION_PLAN-2026-10-17.md 阶段 1 / ss_dual.c）。
//
// 编译：gcc -I specs tools/ss-sim/main.c tools/ss-sim/ss_neuron.c
//            tools/ss-sim/ss_synapse.c tools/ss-sim/net_load.c
//            tools/ss-sim/ss_net.c tools/ss-sim/ss_dual.c -lm -o ss-sim
//
// 运行示例：
//   ./ss-sim                                    # legacy：8 路天平 + 全局单实例 HAL（v0.2 完全一样）
//   ./ss-sim --mode network                     # network：4→2→1 fan-in/fan-out 内嵌网络
//   ./ss-sim --mode network --duration 120      # 网络模式 + 改仿真时长
//   ./ss-sim --weight-file net.json --raster out.csv   # 网络模式 + JSON 权重
//   ./ss-sim --dual-threshold                   # 番茄灯实验：单阈值 vs 双阈值+不应期对照

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "aicu_neuron_interface.h"
#include "aicu_synapse_interface.h"

#include "net_load.h"
#include "ss_net.h"
#include "ss_dual.h"
#include "ss_noise.h"
#include "ss_fanin.h"
#include "ss_sleep.h"
#include "ss_bus_dma.h"
#include "ss_dvfs.h"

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

// ---- 内嵌默认网络（legacy 模式：8 路天平，ss-balance-v1 等价）----
// 不传 --mode / --weight-file 时用这个。
// 注：threshold=2.0V / tau=0.01s 是与硬件标定一致的登记常量
// （doc/AICU-SS-硬编码参考常量清单-F5-F12 C5/C12）。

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
        default_cfgs[i].dt           = 0.001f;
        default_syns[i].pre_id       = i;
        default_syns[i].post_id      = i;
        default_syns[i].weight       = 1;
        default_syns[i].unit_current = 100.0f;
    }
}

// ---- 内嵌网络模式默认网络（fan-in/fan-out 多层 SNN）----
// 4 输入 → 2 隐藏 → 1 输出
// 注：threshold=2.0V 同 C5 登记常量（doc/AICU-SS-硬编码参考常量清单-F5-F12）。

static const int NETWORK_L4IN_NEURONS = 7;
static const int NETWORK_L4IN_SYNAPSES = 10;

static struct aic_neuron_cfg  net4in_cfgs[7];
static struct ss_syn_node    net4in_syns[10];

static void build_network_4in_fanin(struct ss_net *net) {
    memset(net, 0, sizeof(*net));
    net->neuron_count  = NETWORK_L4IN_NEURONS;
    net->synapse_count = NETWORK_L4IN_SYNAPSES;
    net->neuron_cfgs   = net4in_cfgs;
    net->synapses      = net4in_syns;

    for (int i = 0; i < 7; i++) {
        net4in_cfgs[i].tau         = 0.01f;
        net4in_cfgs[i].threshold   = 2.0f;
        net4in_cfgs[i].reset_level = 0.0f;
        net4in_cfgs[i].dt          = 0.001f;
    }

    // 4 → 2 隐藏层（每个隐藏层接收全部 4 输入的加权 fan-in）
    net4in_syns[0].pre_id = 0; net4in_syns[0].post_id = 4; net4in_syns[0].weight = 3;
    net4in_syns[1].pre_id = 1; net4in_syns[1].post_id = 4; net4in_syns[1].weight = 2;
    net4in_syns[2].pre_id = 2; net4in_syns[2].post_id = 4; net4in_syns[2].weight = -3;
    net4in_syns[3].pre_id = 3; net4in_syns[3].post_id = 4; net4in_syns[3].weight = 1;

    net4in_syns[4].pre_id = 0; net4in_syns[4].post_id = 5; net4in_syns[4].weight = -2;
    net4in_syns[5].pre_id = 1; net4in_syns[5].post_id = 5; net4in_syns[5].weight = 3;
    net4in_syns[6].pre_id = 2; net4in_syns[6].post_id = 5; net4in_syns[6].weight = 1;
    net4in_syns[7].pre_id = 3; net4in_syns[7].post_id = 5; net4in_syns[7].weight = 2;

    // 2 → 1 输出层
    net4in_syns[8].pre_id = 4; net4in_syns[8].post_id = 6; net4in_syns[8].weight = 4;
    net4in_syns[9].pre_id = 5; net4in_syns[9].post_id = 6; net4in_syns[9].weight = 4;

    for (int j = 0; j < 10; j++) {
        net4in_syns[j].unit_current = 100.0f;
    }
}

// ---- 模拟心率波形（方波简化）----

static float heart_wave(float t_s, float bpm) {
    float period = 60.0f / bpm;
    float phase  = fmodf(t_s, period);
    if (phase < period / 3.0f) return HEART_VOLT_HIGH;
    return HEART_VOLT_LOW;
}

// ---- 命令行参数解析 ----

#define MODE_LEGACY  0   // 默认：全局单实例 HAL + 8 路天平
#define MODE_NETWORK 1   // 多神经元网络引擎（fan-in / fan-out）
#define MODE_DUAL    2   // 番茄灯双阈值实验（非宪法扩展）
#define MODE_NOISE   3   // 噪声/chatter 基线实验（非宪法扩展，审计 F11）
#define MODE_FANIN   4   // T7 fan-in 判据形式原型实验（非宪法，预研）
#define MODE_SLEEP   5   // 睡眠分期最小原型（非宪法，S12 剩余项）
#define MODE_DVFS    6   // 算电协同变频调度仿真（非宪法，方向提案 P1 工作项 3）

// ---- 番茄灯实验模式默认参数（ORG_EVOLUTION_PLAN 阶段 1）----
#define TOMATO_FOCUS_DEFAULT     1500.0f   // 专注段 25min
#define TOMATO_BREAK_DEFAULT      300.0f   // 休息段 5min
#define TOMATO_CYCLES_DEFAULT        4     // 番茄周期数
#define TOMATO_RATE_DEFAULT        12.0f   // 专注期干扰到达率（次/min）
#define TOMATO_BREAK_RATE_DEFAULT   3.0f   // 休息期干扰到达率（次/min）
#define TOMATO_PULSE_DEFAULT        3.0f   // 单次干扰脉冲电压 (V，显著超 VT+)
#define TOMATO_PULSE_W_DEFAULT      0.5f   // 脉冲宽度 (s)
#define TOMATO_VT_LO_DEFAULT        1.8f   // VT- 重新武装线 (V)
#define TOMATO_TAU_DEFAULT          0.1f   // 膜时间常数 (s，人活动级)
#define TOMATO_REFRACTORY_DEFAULT   0.2f   // spike 后绝对不应期 (s)
#define TOMATO_SEED_DEFAULT          42    // 泊松种子（固定可复现）
#define TOMATO_RESET_OFFSET        0.05f   // reset_level = VT- + 0.05V（机制 A 纪律：reset >= VT-）

typedef struct {
    const char *weight_file;   // NULL = 用内嵌默认网络
    const char *raster_file;   // NULL = 输出到 stdout
    float       duration;
    float       bpm;
    float       threshold_override;  // < 0 = 不覆盖
    int         show_help;
    int         mode;         // MODE_LEGACY / MODE_NETWORK

    // ---- Device Mismatch（硬件制造公差模拟，非宪法）----
    int         mismatch_enable;     // 1 = 开启制造公差模拟
    int         mismatch_seed;       // 0 = 自动（用 time）
    float       mismatch_tau;        // τ 相对抖动标准差（默认 0.05）
    float       mismatch_thresh_mv;  // threshold mV 抖动（默认 10.0）
    float       mismatch_ov_mv;      // 比较器失调 mV（默认 5.0）
    float       mismatch_reset_pct;  // reset_level 百分比抖动（默认 0.02）

    // ---- 番茄灯双阈值实验（非宪法，--dual-threshold）----
    int         dual_enable;         // 1 = 启用番茄灯实验模式
    float       tomato_focus;        // 专注段时长 (s)
    float       tomato_break;        // 休息段时长 (s)
    int         tomato_cycles;       // 番茄周期数
    float       tomato_rate;         // 专注期干扰率（次/min）
    float       tomato_break_rate;   // 休息期干扰率（次/min）
    float       tomato_pulse;        // 干扰脉冲电压 (V)
    float       tomato_pulse_w;      // 脉冲宽度 (s)
    float       tomato_vt_lo;        // VT- (V)
    float       tomato_tau;          // 膜时间常数 (s)
    float       tomato_refractory;   // spike 后绝对不应期 (s)
    int         tomato_seed;         // 泊松种子

    // ---- 噪声/chatter 基线实验（非宪法，--noise-baseline，审计 F11）----
    int         noise_enable;        // 1 = 启用噪声基线实验
    int         noise_trials;        // 每组试验次数（默认 20）
    int         noise_seed;          // LCG 种子（默认 42，固定可复现）

    // ---- T7 fan-in 判据形式原型（非宪法，--fanin-t7，预研）----
    int         fanin_enable;        // 1 = 启用 fan-in 原型实验
    int         fanin_mode;          // 0=single 1=window 2=triple 3=graded 4=noise

    // ---- 睡眠分期最小原型（非宪法，--sleep-staging，S12 剩余项）----
    int         sleep_enable;        // 1 = 启用睡眠分期原型实验
    int         sleep_seed;          // LCG 种子（默认 42，固定可复现）

    // ---- aicu-bus DMA 直写模拟（非宪法，--bus-dma，S10）----
    int         bus_dma_enable;      // 1 = 启用 aicu-bus DMA 直写模拟
    int         bus_dma_count;       // 生成 spike 数（默认 2000）
    double      bus_dma_rate;        // 泊松到达率 Hz（默认 100）
    int         bus_dma_channel;     // 通道 0~7（默认 0）
    int         bus_dma_seed;        // LCG 种子（默认 42，固定可复现）
    // ---- 算电协同变频调度仿真（非宪法，--dvfs，方向提案 P1 工作项 3）----
    int         dvfs_enable;         // 1 = 启用 DVFS 仿真
    int         dvfs_seed;           // LCG 种子（默认 42，固定可复现）
} cli_args_t;

// mismatch 默认公差值（对应 RC ±5% → τ ±10%、threshold ±10mV、比较器失调 ±5mV、reset ±2%）
#define MISMATCH_DEFAULT_TAU       0.05f
#define MISMATCH_DEFAULT_THRESH_MV 10.0f
#define MISMATCH_DEFAULT_OV_MV     5.0f
#define MISMATCH_DEFAULT_RESET_PCT 0.02f

static int parse_args(int argc, char **argv, cli_args_t *a) {
    memset(a, 0, sizeof(*a));
    a->mode                = MODE_LEGACY;   // 默认 legacy，向后兼容
    a->duration            = SIM_DURATION_DEFAULT;
    a->bpm                 = HEART_BPM_DEFAULT;
    a->threshold_override  = -1.0f;
    a->mismatch_tau        = MISMATCH_DEFAULT_TAU;
    a->mismatch_thresh_mv  = MISMATCH_DEFAULT_THRESH_MV;
    a->mismatch_ov_mv      = MISMATCH_DEFAULT_OV_MV;
    a->mismatch_reset_pct  = MISMATCH_DEFAULT_RESET_PCT;
    a->tomato_focus        = TOMATO_FOCUS_DEFAULT;
    a->tomato_break        = TOMATO_BREAK_DEFAULT;
    a->tomato_cycles       = TOMATO_CYCLES_DEFAULT;
    a->tomato_rate         = TOMATO_RATE_DEFAULT;
    a->tomato_break_rate   = TOMATO_BREAK_RATE_DEFAULT;
    a->tomato_pulse        = TOMATO_PULSE_DEFAULT;
    a->tomato_pulse_w      = TOMATO_PULSE_W_DEFAULT;
    a->tomato_vt_lo        = TOMATO_VT_LO_DEFAULT;
    a->tomato_tau          = TOMATO_TAU_DEFAULT;
    a->tomato_refractory   = TOMATO_REFRACTORY_DEFAULT;
    a->tomato_seed         = TOMATO_SEED_DEFAULT;
    a->noise_trials        = 20;
    a->noise_seed          = 42;
    a->fanin_enable        = 0;
    a->fanin_mode          = 1;   // 默认跑窗扫描（信息量最大）
    a->sleep_enable        = 0;
    a->sleep_seed          = 42;
    a->bus_dma_enable      = 0;
    a->bus_dma_count       = 2000;
    a->bus_dma_rate        = 100.0;
    a->bus_dma_channel     = 0;
    a->bus_dma_seed        = 42;
    a->dvfs_enable         = 0;
    a->dvfs_seed           = 42;

    for (int i = 1; i < argc; i++) {
        const char *p = argv[i];
        if (strcmp(p, "--weight-file") == 0 && i + 1 < argc) {
            a->weight_file = argv[++i];
            a->mode        = MODE_NETWORK;   // 指定权重文件自动进网络模式
        } else if (strcmp(p, "--raster") == 0 && i + 1 < argc) {
            a->raster_file = argv[++i];
        } else if (strcmp(p, "--duration") == 0 && i + 1 < argc) {
            a->duration = (float)atof(argv[++i]);
        } else if (strcmp(p, "--bpm") == 0 && i + 1 < argc) {
            a->bpm = (float)atof(argv[++i]);
        } else if (strcmp(p, "--threshold") == 0 && i + 1 < argc) {
            a->threshold_override = (float)atof(argv[++i]);
        } else if (strcmp(p, "--mode") == 0 && i + 1 < argc) {
            i++;
            if (strcmp(argv[i], "legacy") == 0)    a->mode = MODE_LEGACY;
            else if (strcmp(argv[i], "network") == 0) a->mode = MODE_NETWORK;
            else {
                fprintf(stderr, "未知 --mode 值: %s（可选 legacy / network）\n", argv[i]);
                return -1;
            }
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
        } else if (strcmp(p, "--dual-threshold") == 0) {
            a->dual_enable = 1;
            a->mode = MODE_DUAL;
        } else if (strcmp(p, "--tomato-focus") == 0 && i + 1 < argc) {
            a->tomato_focus = (float)atof(argv[++i]);
        } else if (strcmp(p, "--tomato-break") == 0 && i + 1 < argc) {
            a->tomato_break = (float)atof(argv[++i]);
        } else if (strcmp(p, "--tomato-cycles") == 0 && i + 1 < argc) {
            a->tomato_cycles = atoi(argv[++i]);
        } else if (strcmp(p, "--tomato-rate") == 0 && i + 1 < argc) {
            a->tomato_rate = (float)atof(argv[++i]);
        } else if (strcmp(p, "--tomato-break-rate") == 0 && i + 1 < argc) {
            a->tomato_break_rate = (float)atof(argv[++i]);
        } else if (strcmp(p, "--tomato-pulse") == 0 && i + 1 < argc) {
            a->tomato_pulse = (float)atof(argv[++i]);
        } else if (strcmp(p, "--tomato-pulse-w") == 0 && i + 1 < argc) {
            a->tomato_pulse_w = (float)atof(argv[++i]);
        } else if (strcmp(p, "--tomato-vt-lo") == 0 && i + 1 < argc) {
            a->tomato_vt_lo = (float)atof(argv[++i]);
        } else if (strcmp(p, "--tomato-tau") == 0 && i + 1 < argc) {
            a->tomato_tau = (float)atof(argv[++i]);
        } else if (strcmp(p, "--tomato-refractory") == 0 && i + 1 < argc) {
            a->tomato_refractory = (float)atof(argv[++i]);
        } else if (strcmp(p, "--tomato-seed") == 0 && i + 1 < argc) {
            a->tomato_seed = atoi(argv[++i]);
        } else if (strcmp(p, "--noise-baseline") == 0) {
            a->noise_enable = 1;
            a->mode = MODE_NOISE;
        } else if (strcmp(p, "--noise-trials") == 0 && i + 1 < argc) {
            a->noise_trials = atoi(argv[++i]);
        } else if (strcmp(p, "--noise-seed") == 0 && i + 1 < argc) {
            a->noise_seed = atoi(argv[++i]);
        } else if (strcmp(p, "--fanin-t7") == 0) {
            a->fanin_enable = 1;
            a->mode = MODE_FANIN;
        } else if (strcmp(p, "--fanin-mode") == 0 && i + 1 < argc) {
            a->fanin_mode = atoi(argv[++i]);
        } else if (strcmp(p, "--sleep-staging") == 0) {
            a->sleep_enable = 1;
            a->mode = MODE_SLEEP;
        } else if (strcmp(p, "--sleep-seed") == 0 && i + 1 < argc) {
            a->sleep_seed = atoi(argv[++i]);
        } else if (strcmp(p, "--bus-dma") == 0) {
            a->bus_dma_enable = 1;
        } else if (strcmp(p, "--bus-dma-count") == 0 && i + 1 < argc) {
            a->bus_dma_count = atoi(argv[++i]);
        } else if (strcmp(p, "--bus-dma-rate") == 0 && i + 1 < argc) {
            a->bus_dma_rate = (double)atof(argv[++i]);
        } else if (strcmp(p, "--bus-dma-channel") == 0 && i + 1 < argc) {
            a->bus_dma_channel = atoi(argv[++i]);
        } else if (strcmp(p, "--bus-dma-seed") == 0 && i + 1 < argc) {
            a->bus_dma_seed = atoi(argv[++i]);
        } else if (strcmp(p, "--dvfs") == 0) {
            a->dvfs_enable = 1;
            a->mode = MODE_DVFS;
        } else if (strcmp(p, "--dvfs-seed") == 0 && i + 1 < argc) {
            a->dvfs_seed = atoi(argv[++i]);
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
    printf("  --mode <legacy|network>  仿真模式（缺省 legacy，向后兼容 v0.2）\n");
    printf("  --weight-file <path>     加载 JSON 权重文件（自动进 network 模式）\n");
    printf("  --duration <秒>          仿真总时长（缺省 60）\n");
    printf("  --bpm <次数/分>          模拟心率（缺省 150）\n");
    printf("  --threshold <V>          覆盖所有神经元的 threshold（缺省由网络定义）\n");
    printf("  --raster <path>          Spike Raster CSV 输出路径（缺省 stdout）\n");
    printf("  -h, --help               显示本帮助\n");
    printf("\nNetwork 模式（fan-in / fan-out 多神经元 SNN）：\n");
    printf("  --mode network           启用多神经元网络引擎（4→2→1 fan-in/fan-out 内嵌网络）\n");
    printf("  不传 --weight-file 时用内嵌网络，传了则加载 JSON\n");
    printf("\n制造公差模拟（不进入 AICU-Ready 宪法，仅 ss-sim 扩展）：\n");
    printf("  --mismatch                 开启硬件制造公差模拟（使用默认值）\n");
    printf("  --mismatch-seed <int>      固定随机种子（0 = 自动用 time，用于复现）\n");
    printf("  --mismatch-tau <float>     τ 相对抖动标准差（缺省 0.05，即 ±5%%）\n");
    printf("  --mismatch-thresh-mv <mV>  threshold 抖动（缺省 10.0mV）\n");
    printf("  --mismatch-ov-mv <mV>      比较器失调（缺省 5.0mV）\n");
    printf("  --mismatch-reset-pct <pct> reset_level 抖动百分比（缺省 0.02，即 ±2%%）\n");
    printf("\n番茄灯双阈值实验（非宪法扩展，ORG_EVOLUTION_PLAN 阶段 1）：\n");
    printf("  --dual-threshold            启用番茄灯实验：单阈值（现状） vs 双阈值+不应期（v0.5 草案）对照\n");
    printf("  --tomato-focus <s>          专注段时长（缺省 1500 = 25min，此段输入被门控屏蔽）\n");
    printf("  --tomato-break <s>          休息段时长（缺省 300 = 5min）\n");
    printf("  --tomato-cycles <n>         番茄周期数（缺省 4）\n");
    printf("  --tomato-rate <次/min>      专注期干扰到达率（缺省 12）\n");
    printf("  --tomato-break-rate <次/min> 休息期干扰到达率（缺省 3）\n");
    printf("  --tomato-pulse <V>          单次干扰脉冲电压（缺省 2.0）\n");
    printf("  --tomato-pulse-w <s>        脉冲宽度（缺省 0.5）\n");
    printf("  --tomato-vt-lo <V>          VT- 重新武装线（缺省 1.8；reset=VT-+%.2fV）\n", TOMATO_RESET_OFFSET);
    printf("  --tomato-tau <s>            膜时间常数（缺省 1.0，人活动级）\n");
    printf("  --tomato-refractory <s>      spike 后绝对不应期（缺省 0.2）\n");
    printf("  --tomato-seed <int>         泊松随机种子（缺省 42，固定可复现）\n");
    printf("\n噪声/chatter 基线实验（非宪法扩展，审计 F11 / v2 延后计划 §5.2-5）：\n");
    printf("  --noise-baseline             启用：T2 同构刺激 + ±50mV 噪声 / 制造公差 / 阈下稳定 / 组合场景\n");
    printf("  --noise-trials <n>           每组试验次数（缺省 20）\n");
    printf("  --noise-seed <int>           LCG 随机种子（缺省 42，固定可复现）\n");
    printf("\nT7 fan-in 判据形式原型（非宪法扩展，C6 修宪案预研）：\n");
    printf("  --fanin-t7                   启用：fan-in 时间总和判据形态测量\n");
    printf("  --fanin-mode <0-4>           0=单源基线 1=双源窗扫描(缺省) 2=三源组合\n");
    printf("                               3=分级vs平权 4=窗边缘噪声\n");
    printf("\n睡眠分期最小原型（非宪法扩展，S12 剩余项；范式验证 demo，非临床）：\n");
    printf("  --sleep-staging               启用：4 特征通道 → 3 状态单元（Wake/NREM/REM）\n");
    printf("                               30s epoch argmax 判定；退出码 0 = 标注 epoch 全对\n");
    printf("  --sleep-seed <int>            LCG 随机种子（缺省 42，固定可复现）\n");
    printf("\naicu-bus DMA 直写模拟（非宪法扩展，S10；复用 ss_ringbuf，内存替代 NOR Flash）：\n");
    printf("  --bus-dma                     启用：神经元 spike → 高精度锁存 → 虚拟 DMA 直写环形缓冲\n");
    printf("                                 测量锁存→提交延迟，校验写入完整性/顺序/可复现\n");
    printf("  --bus-dma-count <n>            生成 spike 数（缺省 2000）\n");
    printf("  --bus-dma-rate <Hz>            泊松到达率（缺省 100）\n");
    printf("  --bus-dma-channel <0-7>        写入通道（缺省 0）\n");
    printf("  --bus-dma-seed <int>           LCG 随机种子（缺省 42，固定可复现）\n");
    printf("\n算电协同变频调度仿真（非宪法扩展，方向提案 P1 工作项 3；设计注记见\n");
    printf("doc/AICU-SS-算电协同变频调度-设计注记-2026-10-20.md）：\n");
    printf("  --dvfs                       启用：DVFS 状态机 + 排队论建模 + 功耗记账\n");
    printf("                               （G1/G2/G3 分级、f_soft_floor 标定对照、\n");
    printf("                                DVFS vs 满算力能耗对比）\n");
    printf("  --dvfs-seed <int>            LCG 随机种子（缺省 42，固定可复现）\n");
}

// ---- Legacy 模式：全局单实例 HAL + 8 路天平 ----

#define MAX_SPIKES 8192

typedef struct {
    float timestamp_s;
    int   neuron_id;
} spike_rec_t;

static int run_legacy_mode(const cli_args_t *args, struct ss_net *net) {
    int total_steps = (int)(args->duration / SIM_DT_DEFAULT);
    int refractory_steps = 0;
    int spike_total = 0;
    int spike_time_idx = 0;
    float spike_times[64];

    spike_rec_t spike_buf[MAX_SPIKES];

    for (int i = 0; i < total_steps; i++) {
        float t_s  = i * SIM_DT_DEFAULT;
        float v_in = heart_wave(t_s, args->bpm);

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

            // spike_total 已在上面自增，buffer 按 spike_total-1 索引
            // （原先按 spike_total 索引：buffer[0] 永不写入 → raster 首行幻影 0.000，
            //  且第 MAX_SPIKES 个真实 spike 被丢弃）
            if (spike_total <= MAX_SPIKES) {
                spike_buf[spike_total - 1].timestamp_s = t_s;
                spike_buf[spike_total - 1].neuron_id   = 0;
            }
        }
    }

    // --- 结果输出 ---
    printf("\n--- 仿真摘要 (legacy 单实例模式) ---\n");
    printf("Duration: %.1fs  Steps: %d  Total spikes: %d\n", args->duration, total_steps, spike_total);
    printf("Expected spikes (~%.0f bpm × %.1fs / 60): ~%.0f\n",
           args->bpm, args->duration, args->bpm * args->duration / 60.0f);

    if (spike_time_idx >= 2) {
        float avg = 0.0f;
        for (int j = 1; j < spike_time_idx; j++) avg += spike_times[j] - spike_times[j - 1];
        avg /= (float)(spike_time_idx - 1);
        float detected = 60.0f / avg;
        printf("Detected avg interval: %.3fs → %.1f bpm\n", avg, detected);
        if (fabsf(detected - args->bpm) < 5.0f) {
            printf("✅ MATCH (AICU-SS neuron mirrors heart rate correctly)\n");
        } else {
            printf("⚠ MISMATCH (检查 dt/tau/threshold 参数)\n");
        }
    }

    // --- Spike Raster CSV 输出 ---
    FILE *out = args->raster_file ? fopen(args->raster_file, "w") : stdout;
    if (out) {
        if (args->raster_file) printf("\n[输出] Spike Raster → %s\n", args->raster_file);
        fprintf(out, "timestamp_s,neuron_id,spike\n");
        for (int i = 0; i < spike_total && i < MAX_SPIKES; i++) {
            fprintf(out, "%.3f,%d,1\n", spike_buf[i].timestamp_s, spike_buf[i].neuron_id);
        }
        if (args->raster_file) fclose(out);
    }

    (void)net;
    return 0;
}

// ---- Network 模式：ss_net 引擎层 + fan-in / fan-out ----

// 文件级静态变量：network_input_fn 回调需要 bpm，通过这里传递（C 没有闭包）
static const cli_args_t *g_network_args = NULL;

static float network_input_fn(int neuron_id, int step_index, float dt_s) {
    // 前 4 个输入神经元接 heart_wave，隐藏层和输出层接 0V（靠 fan-in 驱动）
    float t_s = (float)step_index * dt_s;
    float bpm = g_network_args ? g_network_args->bpm : HEART_BPM_DEFAULT;
    if (neuron_id < 4) {
        return heart_wave(t_s, bpm);
    }
    return 0.0f;
}

static int run_network_mode(const cli_args_t *args, struct ss_net *net) {
    g_network_args = args;
    // 1. 初始化网络运行时状态
    if (ss_net_init_states(net) != 0) {
        fprintf(stderr, "[致命] 网络状态初始化失败\n");
        return 1;
    }

    int total_steps = (int)(args->duration / SIM_DT_DEFAULT);

    // 2. 跑仿真
    int *fire_log    = (int *)calloc((size_t)(total_steps * net->neuron_count), sizeof(int));
    int *spike_total = (int *)calloc((size_t)net->neuron_count, sizeof(int));
    if (!fire_log || !spike_total) {
        fprintf(stderr, "[致命] 内存分配失败\n");
        ss_net_free_states(net);
        return 1;
    }

    int total = ss_net_run(net, total_steps, SIM_DT_DEFAULT,
                           network_input_fn,
                           fire_log, spike_total);

    // 3. 输出每个神经元的 spike 统计
    printf("\n--- 仿真摘要 (network fan-in/fan-out) ---\n");
    printf("Duration: %.1fs  Steps: %d  Total spikes: %d\n\n",
           args->duration, total_steps, total);
    for (int i = 0; i < net->neuron_count; i++) {
        printf("  neuron[%d]: %d spikes\n", i, spike_total[i]);
    }

    // 4. Spike Raster CSV 输出（符合 FORMAT.md §3）
    FILE *out = args->raster_file ? fopen(args->raster_file, "w") : stdout;
    if (out) {
        if (args->raster_file) printf("\n[输出] Spike Raster → %s\n", args->raster_file);
        fprintf(out, "timestamp_s,neuron_id,spike\n");
        for (int step = 0; step < total_steps; step++) {
            float t_s = (float)step * SIM_DT_DEFAULT;
            for (int i = 0; i < net->neuron_count; i++) {
                if (fire_log[step * net->neuron_count + i]) {
                    fprintf(out, "%.3f,%d,1\n", t_s, i);
                }
            }
        }
        if (args->raster_file) fclose(out);
    }

    free(fire_log);
    free(spike_total);
    ss_net_free_states(net);
    return 0;
}

// ---- Dual 模式：番茄灯双阈值实验（非宪法扩展，ORG_EVOLUTION_PLAN 阶段 1）----
// 双模型对照（同一 LIF 数学、同一泊松刺激流）：
//   模型 S（单阈值·现状）：VT- = reset_level = 0、无不应期 → 退化为 v0.1 语义，
//         动力学等价于 thetomatolight 固件 StateManager 的计数器版本
//   模型 D（双阈值+不应期·v0.5 草案）：VT- = 1.8V、reset = VT- + 0.05V、
//         spike 后绝对不应期 + 专注段输入长门控（"专注期间屏蔽干扰"的机制化）

#define DUAL_MAX_SPIKES 8192
#define DUAL_CHATTER_GAP 0.5f   // spike 间隔 < 0.5s 计为 chatter

// LCG 伪随机（跨平台可复现，不依赖 libc rand 的实现差异）
static unsigned long long dual_lcg_state;
static float dual_lcg_uniform(void) {
    dual_lcg_state = dual_lcg_state * 6364136223846793005ULL + 1442695040888963407ULL;
    return (float)((double)(dual_lcg_state >> 33) / (double)(1ULL << 31));
}

typedef struct {
    long  spikes;
    long  chatter;
    long  focus_spikes;
    long  break_spikes;
    long  gated_events;    // 被门控屏蔽的干扰事件数
    float first_spike_t;   // 首次 spike 时间（<0 = 未发放）
    float spike_times[16];
    int   spike_time_n;
} dual_stats_t;

// 单阈值对照模型（v0.1 语义：spike 后立即重新武装，armed 恒真）——与
// ss_neuron.c 的 aic_ss_neuron_step 同一公式。不能以"退化 cfg"表达：
// 有输入时 membrane > 0 永远不满足 <= vt_lo，spike 后反而锁死。
typedef struct {
    float membrane;
    int   spiked;    // 本步是否发放
    long  spikes;
} single_lif_t;

static void single_lif_step(single_lif_t *m, float voltage, float tau,
                            float vt, float reset, float dt) {
    m->membrane += dt * (-(m->membrane - 0.0f) / tau + voltage / tau);
    if (m->membrane < 0.0f) m->membrane = 0.0f;
    m->spiked = 0;
    if (m->membrane >= vt) {
        m->membrane = reset;
        m->spiked = 1;
        m->spikes++;
    }
}

static void dual_record_spike(dual_stats_t *s, float t, int in_focus) {
    s->spikes++;
    if (in_focus) s->focus_spikes++; else s->break_spikes++;
    if (s->first_spike_t < 0.0f) s->first_spike_t = t;
    if (s->spike_time_n < 16) s->spike_times[s->spike_time_n++] = t;
}

static int run_dual_mode(const cli_args_t *args, struct ss_net *net) {
    float vt_hi   = (args->threshold_override > 0.0f) ? args->threshold_override
                                                      : net->neuron_cfgs[0].threshold;
    float tau     = args->tomato_tau;
    float vt_lo   = args->tomato_vt_lo;
    float reset_d = vt_lo + TOMATO_RESET_OFFSET;   // 机制 A 纪律：reset >= VT-
    float dt      = SIM_DT_DEFAULT;
    int   cycles  = args->tomato_cycles > 0 ? args->tomato_cycles : 1;
    float total_s = (args->tomato_focus + args->tomato_break) * (float)cycles;

    // ---- 两个模型（同一刺激流对照）----
    // 模型 S：单阈值（v0.1 语义，内联实现）——现状 StateManager 的动力学等价
    // 模型 D：双阈值 + 不应期（v0.5 草案，aic_dual 核）
    single_lif_t      model_s = {0.0f, 0, 0};
    aic_dual_cfg_t    cfg_d   = { tau, vt_hi, vt_lo, reset_d, 0.0f, dt, args->tomato_refractory };
    aic_dual_state_t  st_d;
    aic_dual_init(&st_d, &cfg_d);

    dual_stats_t stat_s, stat_d;
    memset(&stat_s, 0, sizeof(stat_s));
    memset(&stat_d, 0, sizeof(stat_d));
    stat_s.first_spike_t = -1.0f;
    stat_d.first_spike_t = -1.0f;

    float spike_buf_s[DUAL_MAX_SPIKES], spike_buf_d[DUAL_MAX_SPIKES];
    int   spike_n_s = 0, spike_n_d = 0;
    float last_spike_s = -1.0f, last_spike_d = -1.0f;

    // ---- 刺激流（分段泊松：focus 段高躁动 / break 段低）----
    dual_lcg_state = (unsigned long long)(args->tomato_seed > 0 ? args->tomato_seed : 42);
    float p_focus = (args->tomato_rate / 60.0f) * dt;
    float p_break = (args->tomato_break_rate / 60.0f) * dt;

    float pulse_left = 0.0f;
    long  events_total = 0, events_focus = 0, events_break = 0;

    int total_steps = (int)(total_s / dt);
    printf("[番茄灯实验] VT+=%.2fV  VT-=%.2fV  reset(D)=%.2fV  tau=%.2fs  refractory=%.2fs\n",
           vt_hi, vt_lo, reset_d, tau, args->tomato_refractory);
    printf("[番茄灯实验] focus=%.0fs break=%.0fs cycles=%d  rate=%.0f/min(break %.0f/min)  pulse=%.2fVx%.1fs  seed=%d\n",
           args->tomato_focus, args->tomato_break, cycles,
           args->tomato_rate, args->tomato_break_rate,
           args->tomato_pulse, args->tomato_pulse_w, args->tomato_seed);
    printf("[番茄灯实验] 模型 S = 单阈值（v0.1 退化语义）；模型 D = 双阈值 + 不应期（v0.5 草案）\n\n");

    for (int i = 0; i < total_steps; i++) {
        float t_s      = (float)i * dt;
        float seg_pos  = fmodf(t_s, args->tomato_focus + args->tomato_break);
        int   in_focus = (seg_pos < args->tomato_focus);

        // 泊松到达（伯努利近似；脉冲不重叠，进行中不再抽）
        if (pulse_left <= 0.0f) {
            float p = in_focus ? p_focus : p_break;
            if (dual_lcg_uniform() < p) {
                pulse_left = args->tomato_pulse_w;
                events_total++;
                if (in_focus) events_focus++; else events_break++;
            }
        }

        float v_in = (pulse_left > 0.0f) ? args->tomato_pulse : 0.0f;
        if (pulse_left > 0.0f) pulse_left -= dt;

        // 模型 S：单阈值，无门控（现状——专注期也响应干扰）
        single_lif_step(&model_s, v_in, tau, vt_hi, 0.0f, dt);
        if (model_s.spiked) {
            if (last_spike_s >= 0.0f && (t_s - last_spike_s) < DUAL_CHATTER_GAP) stat_s.chatter++;
            last_spike_s = t_s;
            dual_record_spike(&stat_s, t_s, in_focus);
            if (spike_n_s < DUAL_MAX_SPIKES) spike_buf_s[spike_n_s++] = t_s;
        }

        // 模型 D：专注段门控（不应期长门控——"专注期间屏蔽干扰"的机制化表达）
        aic_dual_step(&st_d, v_in, in_focus);
        if (st_d.spiked) {
            if (last_spike_d >= 0.0f && (t_s - last_spike_d) < DUAL_CHATTER_GAP) stat_d.chatter++;
            last_spike_d = t_s;
            dual_record_spike(&stat_d, t_s, in_focus);
            if (spike_n_d < DUAL_MAX_SPIKES) spike_buf_d[spike_n_d++] = t_s;
        }
    }

    // ---- 输出 ----
    printf("--- 干扰事件流（泊松刺激）---\n");
    printf("Total: %ld（focus 段 %ld / break 段 %ld）\n\n", events_total, events_focus, events_break);

    printf("--- 模型 S：单阈值（现状 StateManager 等价）---\n");
    printf("spikes: %ld（focus %ld / break %ld）  chatter(<%.1fs 间隔): %ld\n",
           stat_s.spikes, stat_s.focus_spikes, stat_s.break_spikes, DUAL_CHATTER_GAP, stat_s.chatter);
    printf("--- 模型 D：双阈值 + 不应期（v0.5 草案）---\n");
    printf("spikes: %ld（focus %ld / break %ld）  chatter(<%.1fs 间隔): %ld\n",
           stat_d.spikes, stat_d.focus_spikes, stat_d.break_spikes, DUAL_CHATTER_GAP, stat_d.chatter);
    printf("focus 段被门控屏蔽的干扰事件: %ld\n", events_focus);
    printf("重新武装次数: %ld\n\n", st_d.rearm_count);

    printf("--- 对比结论 ---\n");
    printf("专注期响应：模型 S %ld 次 vs 模型 D %ld 次（D 以不应期门控屏蔽 %ld 次干扰）\n",
           stat_s.focus_spikes, stat_d.focus_spikes, events_focus);
    printf("chatter 抑制：模型 S %ld 次 vs 模型 D %ld 次\n", stat_s.chatter, stat_d.chatter);
    printf("发放总量：模型 S %ld vs 模型 D %ld\n", stat_s.spikes, stat_d.spikes);

    // 前 8 次 spike 时间戳对照
    printf("\n前 8 次 spike 时间戳（s）:\n");
    printf("  S:");
    for (int k = 0; k < stat_s.spike_time_n && k < 8; k++) printf(" %.1f", stat_s.spike_times[k]);
    printf("\n  D:");
    for (int k = 0; k < stat_d.spike_time_n && k < 8; k++) printf(" %.1f", stat_d.spike_times[k]);
    printf("\n");

    // Spike Raster CSV（neuron_id 0 = 模型 S，1 = 模型 D；格式同 FORMAT.md §3）
    FILE *out = args->raster_file ? fopen(args->raster_file, "w") : stdout;
    if (out) {
        if (args->raster_file) printf("\n[输出] Spike Raster → %s\n", args->raster_file);
        fprintf(out, "timestamp_s,neuron_id,spike\n");
        for (int k = 0; k < spike_n_s; k++) fprintf(out, "%.3f,0,1\n", spike_buf_s[k]);
        for (int k = 0; k < spike_n_d; k++) fprintf(out, "%.3f,1,1\n", spike_buf_d[k]);
        if (args->raster_file) fclose(out);
    }
    return 0;
}

// ---- 主程序 ----

int main(int argc, char **argv) {
    cli_args_t args;
    if (parse_args(argc, argv, &args) < 0 || args.show_help) {
        print_help();
        return args.show_help ? 0 : 1;
    }

    printf("===== AICU-SS PC Simulator v0.5.0 =====\n\n");

    // --- 0. 噪声/chatter 基线实验（自包含，不走网络；非宪法，审计 F11）---
    if (args.noise_enable) {
        ss_noise_cfg_t nc = {
            .trials     = args.noise_trials,
            .noise_v    = 0.05f,   // v2 §5.2-5 规定的 ±50mV
            .duration_s = 5.0f,    // 对齐 cert T2
            .seed       = (unsigned int)args.noise_seed,
        };
        return ss_noise_run(&nc) == 0 ? 0 : 1;
    }

    // --- 0'. T7 fan-in 判据形式原型实验（自包含，非宪法，预研）---
    if (args.fanin_enable) {
        ss_fanin_cfg_t fc = {
            .mode    = args.fanin_mode,
            .sub_v   = 1.2f,    // threshold 的 60%：单源阈下、双源窗内可越阈
            .pulse_w = 0.06f,
            .noise_v = 0.05f,
            .trials  = 20,
            .seed    = 42u,
        };
        return ss_fanin_run(&fc) == 0 ? 0 : 1;
    }

    // --- 0''. 睡眠分期最小原型（自包含，非宪法，S12 剩余项）---
    if (args.sleep_enable) {
        ss_sleep_cfg_t sc;
        ss_sleep_cfg_default(&sc);
        sc.seed = (unsigned int)args.sleep_seed;
        return ss_sleep_cli(&sc);
    }

    // --- 0'''. aicu-bus DMA 直写模拟（自包含，非宪法，S10）---
    if (args.bus_dma_enable) {
        ss_bus_dma_cfg_t bc = {
            .count      = args.bus_dma_count > 0 ? args.bus_dma_count : 2000,
            .rate_hz    = args.bus_dma_rate > 0.0 ? args.bus_dma_rate : 100.0,
            .channel    = (args.bus_dma_channel >= 0 && args.bus_dma_channel <= 7)
                          ? args.bus_dma_channel : 0,
            .voltage_mv = 2800,   // 2.8V（膜电位触发参考）
            .seed       = (unsigned int)args.bus_dma_seed,
            .verbose    = 0,
        };
        return ss_bus_dma_cli(&bc) == 0 ? 0 : 1;
    }

    // --- 0'''. 算电协同变频调度仿真（自包含，非宪法，方向提案 P1 工作项 3）---
    if (args.dvfs_enable) {
        ss_dvfs_cfg_t dc;
        ss_dvfs_cfg_default(&dc);
        dc.seed = (unsigned int)args.dvfs_seed;
        return ss_dvfs_cli(&dc);
    }

    // --- 1. 加载网络 ---
    // 注：内嵌网络（build_default_network / build_network_4in_fanin）的内存是
    // 文件级静态数组，退出时不需要 free；只有 JSON 加载的网络需要 ss_net_free。
    struct ss_net net;
    int   net_loaded_from_json = 0;
    if (args.weight_file) {
        printf("[加载] 权重文件: %s\n", args.weight_file);
        if (ss_net_load(args.weight_file, &net) != 0) {
            fprintf(stderr, "[致命] 网络加载失败\n");
            return 1;
        }
        net_loaded_from_json = 1;
    } else if (args.mode == MODE_NETWORK) {
        printf("[加载] 使用内嵌 fan-in/fan-out 网络 (4in→2hid→1out)\n");
        build_network_4in_fanin(&net);
    } else {
        printf("[加载] 使用内嵌默认网络 (8 路天平, legacy 全局单实例模式)\n");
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

    if (!args.dual_enable) {
        printf("[仿真] mode=%s  duration=%.1fs  bpm=%.1f\n\n",
               args.mode == MODE_NETWORK ? "network" : "legacy",
               args.duration, args.bpm);
    }

    // --- 3. 制造公差模拟 ---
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

    // --- 4. 分模式跑仿真 ---
    int rc = 0;
    if (args.dual_enable) {
        // 番茄灯实验模式：自带刺激流与双模型对照，不走全局 HAL / mismatch
        if (args.mismatch_enable) {
            printf("[Mismatch] 番茄灯实验模式不使用 --mismatch（实验核参数自带），已忽略\n");
        }
        rc = run_dual_mode(&args, &net);
    } else if (args.mode == MODE_NETWORK) {
        rc = run_network_mode(&args, &net);
    } else {
        // Legacy：配置宪法全局 HAL（用第一个神经元的配置）
        aic_hal_init(&net.neuron_cfgs[0]);

        struct aic_synapse_cfg scfg;
        scfg.weight       = 1;
        scfg.unit_current = 100.0f;
        if (net.synapse_count > 0) {
            int pick = 0;
            for (int i = 0; i < net.synapse_count; i++) {
                if (net.synapses[i].pre_id == net.synapses[i].post_id) { pick = i; break; }
            }
            scfg.weight       = net.synapses[pick].weight;
            scfg.unit_current = net.synapses[pick].unit_current;
        }
        aic_syn_hal_init(&scfg);

        rc = run_legacy_mode(&args, &net);
    }

    // --- 5. 清理 ---
    if (net_loaded_from_json) {
        ss_net_free(&net);
    }
    // 内嵌网络的内存是静态的，不需要 free

    printf("\nDone.\n");
    return rc;
}
