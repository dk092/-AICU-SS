// mismatch.c — 固件参考实现的 Device Mismatch 模拟
//
// 与 tools/ss-sim/ss_neuron.c 的 mismatch 模块行为完全一致：
//   - 相同 Box-Muller 高斯生成
//   - 相同随机种子 → 相同抖动序列（方便双 HAL 对比实验）
//   - 默认关闭（enabled = 0），向后完全兼容
//
// 本文件不进 specs/ 宪法——制造公差是硬件层细节，宪法不知道它的存在。

#include <math.h>
#include <stdlib.h>
#include <time.h>

#include "mismatch.h"

// 简易 Box-Muller 生成高斯随机数（均值 0、标准差 1）
static float gauss_rand(void) {
    float u1 = (float)(rand() + 1) / (float)RAND_MAX;
    float u2 = (float)(rand() + 1) / (float)RAND_MAX;
    return sqrtf(-2.0f * logf(u1)) * cosf(2.0f * 3.14159265358979f * u2);
}

// Mismatch 配置（初始全 0，不开 mismatch 时行为和之前完全一致）
static struct {
    float tau_stddev;        // τ 高斯抖动标准差（相对值，如 0.05 表示 ±5%）
    float threshold_mv;      // threshold 失调（mV，如 10.0f 表示 ±10mV）
    float threshold_ov_mv;   // 比较器失调（mV，如 5.0f）
    float reset_pct;         // reset_level 抖动百分比（如 0.02 表示 ±2%）
    int   enabled;           // 0 = 关闭（默认，完全向后兼容）
    unsigned int seed;       // 随机种子（0 = 自动用 time）
} g_mismatch = {0};

// 对外：firmware 参考实现版本的开启函数（与 ss_neuron.c 行为一致）
void aic_lif_set_mismatch(float tau_stddev, float threshold_mv,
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
        srand(seed ? (int)seed : (int)time(NULL));
    }
}

// 内部：在 aic_lif_init_state 末尾调用，把抖动注入到 aic_lif_state
void aic_lif_apply_mismatch(aic_lif_state *st) {
    if (!g_mismatch.enabled) return;

    // τ 抖动（相对值）
    if (g_mismatch.tau_stddev > 0.0f) {
        st->cfg.tau *= (1.0f + gauss_rand() * g_mismatch.tau_stddev);
        if (st->cfg.tau <= 0.0001f) st->cfg.tau = 0.0001f;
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
    st->membrane = st->cfg.reset_level;
}
