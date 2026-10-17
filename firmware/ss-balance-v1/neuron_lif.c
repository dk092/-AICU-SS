// neuron_lif.c — AICU-SS 宪法 v0.1 的软件参考实现（LIF 神经元）
//
// 实现 neuron_lif.h 中声明的全部函数。物理模型见头文件注释。
// 标定约定：feed_input 的"输入电压"经换算为注入电流，使稳态膜电位 ≈ 输入电压，
// 从而阈值判决等价于"输入是否超过 threshold"。

#include "neuron_lif.h"
#include "mismatch.h"

// 全局单神经元实例（满足宪法 aic_hal_* 契约）
static aic_lif_state g;

// 把"输入电压"换算成注入电流，使稳态 membrane ≈ voltage。
// 由 dv/dt = (-(v - v_rest)/tau) + I_in，稳态 v_ss 满足 v_ss/tau = I_in，
// 取 I_in = voltage/tau（忽略 v_rest 偏移），则 v_ss ≈ voltage。
static float voltage_to_current(float voltage, float tau) {
    if (tau <= 0.0f) tau = 1.0f;
    return voltage / tau;
}

void aic_lif_init_state(aic_lif_state *st, const struct aic_neuron_cfg *cfg, float dt) {
    st->cfg = *cfg;
    if (st->cfg.tau <= 0.0f) st->cfg.tau = 0.01f;
    st->membrane = cfg->reset_level;
    st->v_rest = 0.0f;
    st->dt = (dt > 0.0f) ? dt : 0.001f;
    st->spiked = 0;
    aic_lif_apply_mismatch(st);  // 注入硬件制造公差（若开启）
}

float aic_lif_step(aic_lif_state *st, float i_in) {
    // 泄漏项：膜电位向 v_rest 衰减
    float leak = -(st->membrane - st->v_rest) / st->cfg.tau;
    st->membrane += st->dt * (leak + i_in);
    if (st->membrane < st->cfg.reset_level) st->membrane = st->cfg.reset_level;

    st->spiked = 0;
    if (st->membrane >= st->cfg.threshold) {
        st->membrane = st->cfg.reset_level; // 发放后复位
        st->spiked = 1;
    }
    return st->membrane;
}

float aic_lif_read(const aic_lif_state *st) {
    return st->membrane;
}

void aic_lif_reset(aic_lif_state *st) {
    st->membrane = st->cfg.reset_level;
    st->spiked = 0;
}

// ---- 宪法全局单神经元实例 ----
//
// check_spike 语义消歧（审计 F1，2026-10-17）：本实现（与 ss-sim / 硬件天然
// 行为一致）中，aic_hal_feed_input 一步完成 积分 + 发放 + 复位，
// aic_hal_check_spike 纯查询"上一步是否发放"、无副作用。三处实现的语义对照
// 与实现层推荐语义见 tools/ss-sim/README.md「check_spike 的三种实现语义」；
// 宪法层定夺留线二拍板，本文件不擅自改宪法语义。

void aic_hal_init(const struct aic_neuron_cfg *cfg) {
    aic_lif_init_state(&g, cfg, cfg ? cfg->dt : 0.0f);
}

void aic_hal_feed_input(float voltage) {
    float i_in = voltage_to_current(voltage, g.cfg.tau);
    aic_lif_step(&g, i_in);
}

int aic_hal_check_spike(void) {
    return g.spiked;
}

void aic_hal_reset(void) {
    aic_lif_reset(&g);
}

float aic_hal_read_membrane(void) {
    return aic_lif_read(&g);
}
