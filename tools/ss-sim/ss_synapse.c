// ss_synapse.c — AICU-SS 宪法 v0.1 的 PC 模拟器：可编程模拟突触 HAL 实现
//
// 定位：实现 specs/aicu_synapse_interface.h 的全部 aic_syn_hal_* 四函数（全局单实例），
// 并提供可多实例复用的 aic_ss_synapse_state / aic_ss_synapse_inject。
//
// 物理模型（印证自 Project Tarski 电流镜突触，参考 doc/SYNAPSE_SPEC_MAPPING.md）：
//   "乘法退化为一个开关"：前神经元脉冲事件(fire) → 按已锁存权重(weight)
//   向后神经元膜电位积分器注入 weight × unit_current。weight ∈ [-7, +7]，
//   幅度由 ×1/×2/×4 二进制加权 BJT 电流镜实现；符号由 PNP/NPN 拓扑决定。
//
// set_weight 后需再次 init 重新锁存到"移位寄存器"（与宪法约定一致）。
//
// 文件风格：参考 firmware/ss-balance-v1/synapse_mock.c，中文文件头。

// 注意：本文件被 ss_net.c / tests/run_tests.c 以 #include 方式编入其他翻译单元
// （单 TU 技巧），因此带 include guard——直接编译时宏未定义、行为不变。

#ifndef SS_SYNAPSE_C
#define SS_SYNAPSE_C

#include <stdint.h>
#include "aicu_synapse_interface.h"

// ===== 多实例复用接口 =====

// 软件突触状态（PC 模拟器版）
typedef struct {
    struct aic_synapse_cfg cfg;  // 宪法配置（weight / unit_current）
} aic_ss_synapse_state;

// 初始化一个突触状态实例（锁存权重到"移位寄存器"的软件等价）。
static void aic_ss_syn_init_state(aic_ss_synapse_state *st,
                                  const struct aic_synapse_cfg *cfg) {
    if (!st || !cfg) return;
    // 钳制权重到宪法允许范围 [-7, +7]
    int8_t w = cfg->weight;
    if (w > AIC_SYN_WEIGHT_MAX) w = AIC_SYN_WEIGHT_MAX;
    if (w < AIC_SYN_WEIGHT_MIN) w = AIC_SYN_WEIGHT_MIN;
    st->cfg.weight = w;
    st->cfg.unit_current = cfg->unit_current;
}

// 一次预脉冲事件：返回应注入后神经元膜电位积分器的电流 = weight × unit_current。
// weight=0 时返回 0（等效开路）。事件驱动，每次调用代表一个脉冲。
static float aic_ss_syn_inject(const aic_ss_synapse_state *st) {
    if (!st) return 0.0f;
    return (float)(st->cfg.weight) * st->cfg.unit_current;
}

static int8_t aic_ss_syn_get_weight(const aic_ss_synapse_state *st) {
    return st ? st->cfg.weight : 0;
}

// 重编程权重。注意：按宪法约定，set_weight 后需再次 init 重新锁存。
static void aic_ss_syn_set_weight(aic_ss_synapse_state *st, int8_t weight) {
    if (!st) return;
    int8_t w = weight;
    if (w > AIC_SYN_WEIGHT_MAX) w = AIC_SYN_WEIGHT_MAX;
    if (w < AIC_SYN_WEIGHT_MIN) w = AIC_SYN_WEIGHT_MIN;
    st->cfg.weight = w;
}

// ===== 宪法全局单突触实例（满足 aic_syn_hal_* 契约） =====

static aic_ss_synapse_state g_synapse;

AIC_EXPORT void aic_syn_hal_init(const struct aic_synapse_cfg *cfg) {
    aic_ss_syn_init_state(&g_synapse, cfg);
}

AIC_EXPORT void aic_syn_hal_fire(void) {
    // 全局单实例版本：fire() 是事件信号，真实注入电流由上层通过 aic_ss_syn_inject 获取。
    // 这里的调用确保权重已被锁存（返回值忽略，语义与 hardware 层的 fire 事件一致）。
    (void)aic_ss_syn_inject(&g_synapse);
}

AIC_EXPORT int8_t aic_syn_hal_get_weight(void) {
    return aic_ss_syn_get_weight(&g_synapse);
}

AIC_EXPORT void aic_syn_hal_set_weight(int8_t weight) {
    aic_ss_syn_set_weight(&g_synapse, weight);
}

#endif // SS_SYNAPSE_C
