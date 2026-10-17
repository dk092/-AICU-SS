// ss_neuron.c — AICU-SS 宪法 v0.1 的 PC 模拟器：LIF 神经元 HAL 实现
//
// 定位：实现 specs/aicu_neuron_interface.h 的全部 aic_hal_* 五函数（全局单实例），
// 并提供可多实例复用的 aic_ss_neuron_state / aic_ss_neuron_step。纯标准 C（math.h +
// stdint.h），不绑定任何平台，gcc -I specs 编译即可跑。
//
// 物理模型（与 hardware/ss-balance-v1 的 RC 积分电路数学等价）：
//   dv/dt = (v_rest - v)/tau + I_in
//   当 v >= threshold → spike → v = reset_level
//
// 电压→电流换算约定（与 firmware/ss-balance-v1/neuron_lif.c 一致）：
//   稳态 membrane ≈ 输入 voltage，所以 I_in = voltage / tau。
//   推导：稳态 dv/dt=0 → v/tau = I_in → 取 v = voltage → I_in = voltage/tau。
//
// 文件风格：参考 firmware/ss-balance-v1/neuron_lif.c，中文文件头，英文函数注释。

// 注意：本文件被 ss_net.c / tests/run_tests.c 以 #include 方式编入其他翻译单元
// （单 TU 技巧），因此带 include guard——直接编译时宏未定义、行为不变。

#ifndef SS_NEURON_C
#define SS_NEURON_C

#include <stdint.h>
#include <math.h>
#include <stdlib.h>
#include <time.h>
#include "aicu_neuron_interface.h"

// ===== 多实例复用接口 =====

// 软件 LIF 神经元状态（PC 模拟器版，名称带 ss_ 以与 firmware 版区分）
typedef struct {
    struct aic_neuron_cfg cfg;  // 宪法配置（tau / threshold / reset_level / dt）
    float membrane;             // 当前膜电位 (V)
    float v_rest;               // 静息电位 (V)，默认 0.0
    float dt;                   // 离散步长 (s)
    int   spiked;               // 上一步是否发放（观测用）
} aic_ss_neuron_state;

// ---- Device Mismatch（不进 specs/ 宪法，属于 PC 模拟器扩展）----
// 模拟硬件制造公差：
//   - τ（膜电位时间常数）：±5% 高斯抖动
//   - threshold（比较器阈值）：±10mV 抖动 + 比较器失调 ±5mV
//   - reset_level：±2% 抖动（影响复位后的膜电位基线）
//   - dt 不抖动（是仿真参数，不是物理硬件参数）

// 自含 LCG + Box-Muller 生成高斯随机数（均值 0、标准差 1）。
// 2026-10-17 修复可复现性缺陷：原实现用 libc rand()/srand()，但 glibc 与
// MSVCRT 的 rand() 算法不同且 RAND_MAX 不同（2^31-1 vs 32767）——同种子
// 在不同平台产出完全不同的抖动序列，导致 mismatch 实验（S6 / F11 B 组）
// 数字跨平台不可复现。改为与 ss_noise.c 输入噪声同款的自含 LCG
// （注释见 ss_noise.c："不依赖 libc rand 实现差异"）。
static unsigned long long g_mismatch_rng;   // LCG 状态（seed=0 时保持 0=关闭）

static float mismatch_rng_uniform(void) {
    g_mismatch_rng = g_mismatch_rng * 6364136223846793005ULL + 1442695040888963407ULL;
    return (float)((g_mismatch_rng >> 33) & 0x7FFFFFFF) / (float)0x7FFFFFFF;
}

static float gauss_rand(void) {
    float u1 = mismatch_rng_uniform();
    float u2 = mismatch_rng_uniform();
    if (u1 < 1e-7f) u1 = 1e-7f;  // 防 log(0)
    return sqrtf(-2.0f * logf(u1)) * cosf(2.0f * 3.14159265358979f * u2);
}

// Mismatch 配置（初始全 0，ss-sim 不开 mismatch 时行为和之前完全一致）
static struct {
    float tau_stddev;        // τ 高斯抖动标准差（相对值，如 0.05 表示 ±5%）
    float threshold_mv;      // threshold 失调（mV，如 10.0f 表示 ±10mV）
    float threshold_ov_mv;   // 比较器失调（mV，如 5.0f）
    float reset_pct;         // reset_level 抖动百分比（如 0.02 表示 ±2%）
    int   enabled;           // 0 = 关闭（默认，完全向后兼容）
    unsigned int seed;       // 随机种子（0 = 自动用 time，用于复现实验结果）
} g_mismatch = {0};

// 对外函数：ss-sim 主程序调用开启 mismatch（不进 specs/ 宪法）
void aic_ss_set_mismatch(float tau_stddev, float threshold_mv,
                         float threshold_ov_mv, float reset_pct,
                         unsigned int seed) {
    g_mismatch.tau_stddev      = tau_stddev;
    g_mismatch.threshold_mv    = threshold_mv;
    g_mismatch.threshold_ov_mv = threshold_ov_mv;
    g_mismatch.reset_pct       = reset_pct;
    g_mismatch.enabled         = (tau_stddev > 0.0f || threshold_mv > 0.0f
                                || threshold_ov_mv > 0.0f || reset_pct > 0.0f);
    g_mismatch.seed            = seed;
    if (g_mismatch.enabled) {
        // 自含 LCG 播种（替代 srand：跨平台可复现）。seed=0 时用时间戳，
        // 与旧行为一致（不可复现是显式选择）。
        g_mismatch_rng = seed
            ? ((unsigned long long)seed * 6364136223846793005ULL + 1442695040888963407ULL)
            : ((unsigned long long)time(NULL) * 6364136223846793005ULL + 1442695040888963407ULL);
        if (g_mismatch_rng == 0) g_mismatch_rng = 1;  // LCG 状态不为 0
    }
}

// 内部：在 aic_ss_neuron_init_state 里注入一次 mismatch
static void apply_mismatch(aic_ss_neuron_state *st) {
    if (!g_mismatch.enabled) return;

    // τ 抖动（相对值）：cfg.tau *= 1 + gauss() * tau_stddev
    if (g_mismatch.tau_stddev > 0.0f) {
        st->cfg.tau *= (1.0f + gauss_rand() * g_mismatch.tau_stddev);
        if (st->cfg.tau <= 0.0001f) st->cfg.tau = 0.0001f;  // 防止 τ 太离谱
    }

    // threshold 抖动（绝对值 mV + 比较器失调 mV）
    float th_offset = 0.0f;
    if (g_mismatch.threshold_mv > 0.0f)    th_offset += gauss_rand() * g_mismatch.threshold_mv    * 0.001f;
    if (g_mismatch.threshold_ov_mv > 0.0f) th_offset += gauss_rand() * g_mismatch.threshold_ov_mv * 0.001f;
    st->cfg.threshold += th_offset;

    // reset_level 抖动
    if (g_mismatch.reset_pct > 0.0f) {
        st->cfg.reset_level *= (1.0f + gauss_rand() * g_mismatch.reset_pct);
    }
    st->membrane = st->cfg.reset_level;  // reset 也要跟着 reset_level 抖
}

// 把输入电压换算成注入电流，使稳态 membrane ≈ voltage。
static float aic_ss_voltage_to_current(float voltage, float tau) {
    if (tau <= 0.0f) tau = 1.0f;
    return voltage / tau;
}

// 默认 tau（s），用于 cfg.tau <= 0 时回落。
#define SS_NEURON_DEFAULT_TAU  0.01f

// 初始化一个 LIF 神经元状态实例。
// 若 cfg.tau <= 0 或 cfg.dt <= 0，自动回落默认值，保证后续数值计算不崩溃。
static void aic_ss_neuron_init_state(aic_ss_neuron_state *st,
                                     const struct aic_neuron_cfg *cfg,
                                     float dt) {
    if (!st || !cfg) return;
    st->cfg = *cfg;
    // tau 合法性保护：<= 0 会导致泄漏项符号错误 / 除零，回落默认
    if (st->cfg.tau <= 0.0f) st->cfg.tau = SS_NEURON_DEFAULT_TAU;
    st->membrane = cfg->reset_level;
    st->v_rest = 0.0f;
    st->dt = (dt > 0.0f) ? dt : 0.001f;
    st->spiked = 0;
    apply_mismatch(st);  // 注入硬件制造公差（若开启）
}

// 推进一步：Euler 积分膜电位，返回当前 membrane。
// 等价于同时完成 aic_hal_feed_input + aic_hal_check_spike。
static float aic_ss_neuron_step(aic_ss_neuron_state *st, float i_in) {
    if (!st) return 0.0f;

    // 泄漏项：膜电位向 v_rest 衰减
    float leak = -(st->membrane - st->v_rest) / st->cfg.tau;
    st->membrane += st->dt * (leak + i_in);

    // 数值保护：膜电位不低于 reset_level
    if (st->membrane < st->cfg.reset_level) st->membrane = st->cfg.reset_level;

    st->spiked = 0;
    if (st->membrane >= st->cfg.threshold) {
        st->membrane = st->cfg.reset_level;  // 发放后复位
        st->spiked = 1;
    }
    return st->membrane;
}

static float aic_ss_neuron_read(const aic_ss_neuron_state *st) {
    return st ? st->membrane : 0.0f;
}

static void aic_ss_neuron_reset(aic_ss_neuron_state *st) {
    if (!st) return;
    st->membrane = st->cfg.reset_level;
    st->spiked = 0;
}

// ===== 宪法全局单神经元实例（满足 aic_hal_* 契约） =====

// 仅实现的全局状态
static aic_ss_neuron_state g_neuron;

// ---- check_spike 语义消歧（审计 F1，2026-10-17）----
// 宪法注释文字暗示 "check_spike 自身发放"，但本实现（与硬件天然行为一致）是：
//   aic_hal_feed_input 一步完成 积分 + 发放 + 复位；aic_hal_check_spike 纯查询
//   "上一步是否发放"，无副作用。三处实现的语义对照与实现层推荐语义见
//   tools/ss-sim/README.md「check_spike 的三种实现语义」——宪法层定夺
//   （统一到哪种语义）留线二拍板，本文件不擅自改宪法语义。

AIC_EXPORT void aic_hal_init(const struct aic_neuron_cfg *cfg) {
    aic_ss_neuron_init_state(&g_neuron, cfg, cfg ? cfg->dt : 0.0f);
}

AIC_EXPORT void aic_hal_feed_input(float voltage) {
    float i_in = aic_ss_voltage_to_current(voltage, g_neuron.cfg.tau);
    aic_ss_neuron_step(&g_neuron, i_in);
}

AIC_EXPORT int aic_hal_check_spike(void) {
    return g_neuron.spiked;
}

AIC_EXPORT void aic_hal_reset(void) {
    aic_ss_neuron_reset(&g_neuron);
}

AIC_EXPORT float aic_hal_read_membrane(void) {
    return aic_ss_neuron_read(&g_neuron);
}

#endif // SS_NEURON_C
