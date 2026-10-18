// neuron_lif.c — AICU-SS 宪法 v0.5 的软件参考实现（LIF 神经元）
//
// 实现 neuron_lif.h 中声明的全部函数。物理模型见头文件注释。
// 标定约定：feed_input 的"输入电压"经换算为注入电流，使稳态膜电位 ≈ 输入电压，
// 从而阈值判决等价于"输入是否超过 threshold"。
// v0.5 停止机制与地板纪律见 neuron_lif.h 头注释（C2/C3；legacy 零值配置下旁路）。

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

// 名义轨电压 (V)：比例式模式下参考电压的表达基准（C5 方案 A / 审计 F5+F6）。
// 与 specs 的 AIC_MEMBRANE_MAX（3.3V，ss-balance-v1 VCC 先例）对齐。
#define LIF_NOMINAL_RAIL 3.3f

void aic_lif_init_state(aic_lif_state *st, const struct aic_neuron_cfg *cfg, float dt) {
    st->cfg = *cfg;
    if (st->cfg.tau <= 0.0f) st->cfg.tau = 0.01f;

    // C5 比例式模式（审计 F5+F6）：rail_voltage > 0 时，参考电压按名义轨
    // 3.3V 表达、随实际 rail 同比例缩放——同轨分压链免疫性的软件等价
    // （与 tools/ss-sim/ss_neuron.c 数学等价纪律）。rail_voltage <= 0
    // （legacy 零值）= 绝对电压模式，行为与 v0.1 逐项一致。
    if (st->cfg.rail_voltage > 0.0f) {
        float scale = st->cfg.rail_voltage / LIF_NOMINAL_RAIL;
        st->cfg.threshold     *= scale;
        st->cfg.reset_level   *= scale;
        st->cfg.v_rest        *= scale;
        st->cfg.threshold_low *= scale;
    }

    st->membrane = st->cfg.reset_level;
    st->v_rest = st->cfg.v_rest;   // v0.5：静息电位来自配置（legacy 零值 = 0.0，v0.1 行为不变）
    st->dt = (dt > 0.0f) ? dt : 0.001f;
    st->spiked = 0;
    st->armed = 1;              // 机制 A 初值：已武装（legacy 配置下该字段不被消费）
    st->refractory_left = 0;    // 机制 B 初值：不在不应期
    aic_lif_apply_mismatch(st);  // 注入硬件制造公差（若开启）
}

// 推进一步：Euler 积分膜电位，返回当前 membrane。
// v0.5 停止机制（B 批修宪案 C2/C3；legacy 零值配置下全部旁路，行为与 v0.1 一致）：
//   机制 A（threshold_low > 0）：施密特滞回——spike 后未武装，漏电跌回 VT− 才重新武装；
//   机制 B（refractory_period > 0）：绝对不应期——不应期内门控输入（i_in = 0，只漏电），
//     语义与 tools/ss-sim/ss_dual.c 实验核一致（tests/test_dual.c 3 已验证）；
//   地板纪律（C3 / 审计 F3）：持续地板是 v_rest，reset_level 仅是 spike 后瞬时复位值。
float aic_lif_step(aic_lif_state *st, float i_in) {
    int mech_a = (st->cfg.threshold_low > 0.0f);
    int mech_b = (st->cfg.refractory_period > 0.0f);

    // 机制 B：不应期内门控输入（只漏电不积分），每步递减计数
    if (mech_b && st->refractory_left > 0) {
        st->refractory_left--;
        i_in = 0.0f;
    }

    // 泄漏项：膜电位向 v_rest 衰减（v0.1 为 0.0，legacy 零值配置下等价）
    float leak = -(st->membrane - st->v_rest) / st->cfg.tau;
    st->membrane += st->dt * (leak + i_in);

    // 地板（C3）：膜电位持续地板是 v_rest（v0.1 的 reset_level 地板是审计 F3 缺陷）
    if (st->membrane < st->v_rest) st->membrane = st->v_rest;

    st->spiked = 0;

    // 机制 A：未武装时漏电跌回 VT− 才重新武装（此步不发放）
    if (mech_a && !st->armed) {
        if (st->membrane <= st->cfg.threshold_low) st->armed = 1;
        return st->membrane;
    }

    if (st->membrane >= st->cfg.threshold) {
        st->membrane = st->cfg.reset_level;  // 发放后瞬时复位（非持续地板）
        st->spiked = 1;
        if (mech_a) st->armed = 0;           // 进入未武装，等 VT−
        if (mech_b) {
            // 不应期步数：四舍五入到整步（保证至少 1 步，refractory_period > 0 时有意义）
            st->refractory_left = (int)(st->cfg.refractory_period / st->dt + 0.5f);
        }
    }
    return st->membrane;
}

float aic_lif_read(const aic_lif_state *st) {
    return st->membrane;
}

void aic_lif_reset(aic_lif_state *st) {
    st->membrane = st->cfg.reset_level;
    st->spiked = 0;
    st->armed = 1;            // 机制 A 复位：重新武装（与 init 一致）
    st->refractory_left = 0;  // 机制 B 复位：退出不应期
}

// ---- 宪法全局单神经元实例 ----
//
// check_spike 语义（审计 F1 / 修宪案 C1：2026-10-18 已拍板统一到硬件语义）：
// 宪法层定夺（specs/aicu_neuron_interface.h「HAL 调用语义」段）——
// aic_hal_feed_input 一步完成 积分 → 发放 → 复位（硬件上发放由 LM358 比较器
// 自主完成，软件侧无独立"发放调用"）；aic_hal_check_spike 纯查询"上一步
// 是否发放"、无副作用。本实现即按此语义落地，与硬件天然行为一致。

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

// 运行期版本查询（审计 F9 / 修宪案 C7）：cert 启动时 dlsym 本符号，
// 与 AICU_SPEC_VERSION 不符即拒测（v0.5 起 struct aic_neuron_cfg 追加
// 字段破坏 ABI，旧 .so 必须按源码重编译）。
uint32_t aic_ss_specs_version(void) {
    return AICU_SPEC_VERSION;
}
