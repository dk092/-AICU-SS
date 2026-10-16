// specs/aicu_hal.h — AICU-SS 宪法 HAL 总入口（v0.1）
//
// 本头是 AICU-SS 标准的统一入口：包含全部宪法级原语接口（神经元 + 突触）
// 与平台无关宏。硬件厂商 / 实现者只需 #include 本文件即可获得完整标准契约。
//
// 宪法原语：
//   - 神经元：specs/aicu_neuron_interface.h（aic_hal_* 五函数，单阈值 LIF）
//   - 突触：  specs/aicu_synapse_interface.h（aic_syn_hal_*，可编程模拟突触）
// 任何实现都必须实现上述 HAL，才算 "AICU-Ready"（见 ADR-001 / STRATEGIC_ROADMAP）。

#ifndef AIC_HAL_H
#define AIC_HAL_H

#include <stdint.h>
#include "aicu_export.h"
#include "aicu_neuron_interface.h"
#include "aicu_synapse_interface.h"

// ---- 平台无关宏（宪法级，实现者可直接使用）----
#define AIC_SS_SPECS_VERSION_MAJOR 0
#define AIC_SS_SPECS_VERSION_MINOR 1

// 单神经元支持的最大并行输入通道数（参考 ss-balance-v1 的 8 路传感器）
#ifndef AIC_MAX_INPUTS
#define AIC_MAX_INPUTS 8
#endif

// 膜电位物理上下限 (V)，供实现者做数值保护 / 饱和
#define AIC_MEMBRANE_MIN 0.0f
#define AIC_MEMBRANE_MAX 3.3f

#endif // AIC_HAL_H
