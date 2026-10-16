// neuron_lif.h — AICU-SS 宪法 v0.1 的软件参考实现（LIF 神经元）
//
// 实现 specs/aicu_neuron_interface.h 的 aic_hal_* 五个宪法函数（全局单神经元实例），
// 并额外提供可多实例复用的 aic_lif_state / aic_lif_step，供多神经元应用（如 8 路天平）
// 使用。
//
// 物理模型（RC 积分器 / Leaky Integrate-and-Fire）：
//   dv/dt = (v_rest - v)/tau + I_in
// 离散化（固定步长 dt）：v += dt * ( -(v - v_rest)/tau + I_in )
// 当 v >= threshold → spike → v = reset_level
//
// 这是"示例实现"，用于验证宪法接口契约；量产应替换为真实硬件 RC + 比较器。
// 本文件为纯 C（仅依赖 stdint.h 与 specs 头），不绑定任何 MCU 平台。

#ifndef NEURON_LIF_H
#define NEURON_LIF_H

#include <stdint.h>
#include "aicu_neuron_interface.h"

// 软件 LIF 状态（可多实例）
typedef struct {
    struct aic_neuron_cfg cfg; // 宪法配置（tau / threshold / reset_level）
    float membrane;            // 当前膜电位 (V)
    float v_rest;              // 静息电位 (V)，默认 0.0
    float dt;                  // 离散步长 (s)
    int   spiked;              // 上一步是否发放（观测用）
} aic_lif_state;

// 初始化一个 LIF 状态实例（替代全局 aic_hal_init 的多实例版本）
void aic_lif_init_state(aic_lif_state *st, const struct aic_neuron_cfg *cfg, float dt);

// 推进一步：输入为"注入电流" I_in（已由突触换算），返回当前膜电位
// 等价于宪法 aic_hal_feed_input + aic_hal_check_spike 的离散实现
float aic_lif_step(aic_lif_state *st, float i_in);

// 读取当前膜电位（等价于 aic_hal_read_membrane）
float aic_lif_read(const aic_lif_state *st);

// 复位到 reset_level（等价于 aic_hal_reset）
void aic_lif_reset(aic_lif_state *st);

// ---- 宪法全局单神经元实例（满足 aic_hal_* 契约）----
void   aic_hal_init(const struct aic_neuron_cfg *cfg);
void   aic_hal_feed_input(float voltage);
int    aic_hal_check_spike(void);
void   aic_hal_reset(void);
float  aic_hal_read_membrane(void);

#endif // NEURON_LIF_H
