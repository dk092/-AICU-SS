// ss_dual.c — 双阈值 + 不应期实验核实现（ss-sim 扩展，非宪法）
//
// 与 ss_neuron.c 的关系：LIF 积分数学逐项一致（Euler + 同一电压→电流约定 +
// 同一 reset_level 数值下限保护），差异仅在停止机制：
//   - ss_neuron.c：spike → v = reset_level → 立即重新武装（v0.1 单启动种子）
//   - 本核：spike → v = reset_level → armed = 0，需 v 漏电跌至 VT- 才重新武装
//            （v0.5 机制 A 施密特滞回）+ spike 后绝对不应期（机制 B）
//
// 单 TU 兼容：本文件可被 tests/run_tests.c 以 #include 方式编入（带 guard）。

#ifndef SS_DUAL_C
#define SS_DUAL_C

#include <string.h>
#include "ss_dual.h"

void aic_dual_init(aic_dual_state_t *st, const aic_dual_cfg_t *cfg) {
    if (!st || !cfg) return;
    memset(st, 0, sizeof(*st));
    st->cfg = *cfg;
    // 合法性保护（与 ss_neuron.c 同思路：坏参数不得导致数值崩溃）
    if (st->cfg.tau <= 0.0f)           st->cfg.tau = 1.0f;
    if (st->cfg.dt <= 0.0f)            st->cfg.dt = 0.001f;
    if (st->cfg.v_thresh_lo > st->cfg.v_thresh_hi)
        st->cfg.v_thresh_lo = st->cfg.v_thresh_hi;
    if (st->cfg.refractory < 0.0f)     st->cfg.refractory = 0.0f;
    st->membrane        = cfg->reset_level;
    st->armed           = 1;
    st->refractory_left = 0.0f;
    st->spiked          = 0;
}

void aic_dual_step(aic_dual_state_t *st, float voltage, int input_gated) {
    if (!st) return;
    st->spiked = 0;
    float dt = st->cfg.dt;

    // 不应期递减（无论是否门控）
    if (st->refractory_left > 0.0f) {
        st->refractory_left -= dt;
        if (st->refractory_left < 0.0f) st->refractory_left = 0.0f;
    }

    // 输入积分（门控或不应期内不积分——番茄灯"专注期屏蔽"语义）
    float i_in = 0.0f;
    if (!input_gated && st->refractory_left <= 0.0f) {
        i_in = voltage / st->cfg.tau;   // 与 ss_neuron.c 电压→电流约定一致
    }

    // Euler 积分：泄漏项 + 输入项
    float leak = -(st->membrane - st->cfg.v_rest) / st->cfg.tau;
    st->membrane += dt * (leak + i_in);

    // 数值保护：膜电位不低于 v_rest（静息电位才是物理地板——RC 电压不为负）。
    // 纪律：不得以 reset_level 为持续地板——那会把"被动漏电重新武装"锁死
    // （spike 后 membrane=reset_level >= VT- 时永远跌不破 VT-）。
    // ss_neuron.c（v0.1）此处以 reset_level 为地板，即审计报告 F3
    // "reset_level 被隐式升级为全程地板、阻断委托复位"在实验核中的对应修正。
    if (st->membrane < st->cfg.v_rest) st->membrane = st->cfg.v_rest;

    // 双阈值（施密特）判定
    if (st->armed) {
        if (st->membrane >= st->cfg.v_thresh_hi) {
            st->membrane  = st->cfg.reset_level;   // 发放后复位
            st->armed     = 0;                     // 进入待重新武装
            st->spiked    = 1;
            st->spike_count++;
            st->refractory_left = st->cfg.refractory;  // 绝对不应期（机制 B）
        }
    } else {
        if (st->membrane <= st->cfg.v_thresh_lo) {
            st->armed = 1;                          // 被动漏电重新武装
            st->rearm_count++;
        }
    }
}

#endif // SS_DUAL_C
