// synapse_mock.c — AICU-SS 宪法 v0.1 的软件参考实现（可编程模拟突触）
//
// 实现 synapse_mock.h 中声明的全部函数。
// 标定约定：注入电流 = weight × unit_current（事件驱动，每次 fire/inject 为一个脉冲）。

#include "synapse_mock.h"

// 全局单突触实例（满足宪法 aic_syn_hal_* 契约）
static aic_syn_state g;

void aic_syn_init_state(aic_syn_state *st, const struct aic_synapse_cfg *cfg) {
    // 钳制权重到宪法允许范围 [-7, +7]
    int8_t w = cfg->weight;
    if (w > AIC_SYN_WEIGHT_MAX) w = AIC_SYN_WEIGHT_MAX;
    if (w < AIC_SYN_WEIGHT_MIN) w = AIC_SYN_WEIGHT_MIN;
    st->cfg.weight = w;
    st->cfg.unit_current = cfg->unit_current;
}

float aic_syn_inject(aic_syn_state *st) {
    // "乘法退化为开关"：weight=0 → 开路（无注入）
    return (float)(st->cfg.weight) * st->cfg.unit_current;
}

int8_t aic_syn_get_weight(const aic_syn_state *st) {
    return st->cfg.weight;
}

void aic_syn_set_weight(aic_syn_state *st, int8_t weight) {
    int8_t w = weight;
    if (w > AIC_SYN_WEIGHT_MAX) w = AIC_SYN_WEIGHT_MAX;
    if (w < AIC_SYN_WEIGHT_MIN) w = AIC_SYN_WEIGHT_MIN;
    st->cfg.weight = w;
}

// ---- 宪法全局单突触实例 ----
void aic_syn_hal_init(const struct aic_synapse_cfg *cfg) {
    aic_syn_init_state(&g, cfg);
}

void aic_syn_hal_fire(void) {
    // 软件全局版本仅记录事件；真实注入由调用方在 aic_hal_feed_input 中完成。
    (void)aic_syn_inject(&g);
}

int8_t aic_syn_hal_get_weight(void) {
    return aic_syn_get_weight(&g);
}

void aic_syn_hal_set_weight(int8_t weight) {
    aic_syn_set_weight(&g, weight);
}
