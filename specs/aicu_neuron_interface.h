// specs/aicu_neuron_interface.h — AICU-SS 宪法 v0.1（神经元膜电位原语）
//
// 物理原型：硅基种子（SS） = 模拟 RC 积分器（Leaky Integrate-and-Fire）。
//   dv/dt = (v_rest - v)/tau + I_input / C
//   当 v >= threshold → spike → v = reset_level
// 其中 tau = R*C（膜电位时间常数），由硬件 RC 决定；I_input 由传感器信号转来。
//
// 本文件是 AICU-SS 宪法的核心原语之一（决策 D2），v0.1 采用单阈值模型
// （双阈值 + 不应期作为加法在 v0.5 纳入，见 ADR-001）。任何实现 AICU-SS 的
// 硬件 / 软件都必须实现下方 aic_hal_* 五个 HAL 函数，才算 "AICU-Ready"。
//
// 与突触原语的关系：突触（specs/aicu_synapse_interface.h）是连接"前神经元"
// 与"后神经元"的权重化电流源；神经元是膜电位积分 / 发放单元。两者共同构成
// AICU-SS 的"神经元 + 突触"双原语基础。

#ifndef AIC_NEURON_INTERFACE_H
#define AIC_NEURON_INTERFACE_H

#include <stdint.h>
#include "aicu_export.h"

// SS 神经元配置（物理参数，由硬件 RC 确定）
struct aic_neuron_cfg {
    float tau;          // 膜电位时间常数 (s)，tau = R * C
    float threshold;    // 发放阈值 (V)
    float reset_level;  // 复位电平 (V)
    float dt;           // 积分步长 (s)，<= 0 时实现取默认值（建议 0.001）
};

// 厂商必须实现的 HAL（宪法级，单阈值 LIF）
AIC_EXPORT void   aic_hal_init(const struct aic_neuron_cfg *cfg); // 载入配置，复位膜电位
AIC_EXPORT void   aic_hal_feed_input(float voltage);   // 喂入连续模拟输入（积分到膜电位）
AIC_EXPORT int    aic_hal_check_spike(void);           // 膜电位超阈值则发放并返回 1，否则 0
AIC_EXPORT void   aic_hal_reset(void);                 // 复位到 reset_level
AIC_EXPORT float  aic_hal_read_membrane(void);         // （推荐）观测当前膜电位 (V)

#endif // AIC_NEURON_INTERFACE_H
