// aicu_bal.h — AICU-SS 天平应用头（EXAMPLE，构建于 specs/ 宪法之上）
//
// 本文件是"应用层"接口，演示如何基于宪法原语（specs/aicu_neuron_interface.h 的 LIF
// 神经元 + specs/aicu_synapse_interface.h 的可编程突触）实现一个具体的"天平找钥匙"
// 异常检测应用。它**不是**宪法本身——宪法只定义在 specs/，本文件是参考实现示例。
//
// 映射关系（详见 doc/SchematicDiagram.md 第七节）：
//   bal_config.rc_tau     → aic_neuron_cfg.tau        （膜电位惯性）
//   bal_config.ref_voltage→ aic_neuron_cfg.threshold   （发放阈值）
//   bal_config.hysteresis → 应用层滞回余量：异常进入 = LIF spike（v 越 threshold），
//                           异常清除 = v < threshold − hysteresis（F12 已补齐迟滞
//                           状态机，2026-10-17；此前字段零消费）
//   每路异常电流          → aic_synapse_cfg（权重 +1，unit_current = 通道电压）
//   通道膜电位超阈值      → aic_hal_check_spike

#ifndef AIC_BAL_H
#define AIC_BAL_H

#include <stdint.h>
#include "aicu_neuron_interface.h"
#include "aicu_synapse_interface.h"

// 天平配置
struct bal_config {
    float ref_voltage;     // 参考电压（映射为神经元 threshold）
    float hysteresis;      // 滞回宽度（容错缓冲区，应用层复位余量）
    float rc_tau;          // RC 时间常数（映射为神经元 tau）
    uint8_t input_count;   // 输入路数（默认 8）
};

// 天平判决结果
struct bal_result {
    uint8_t anomaly_index; // 异常路的编号（0-7），255 表示无异常
    float anomaly_voltage; // 异常路的电压值
    float margin;          // 与阈值的差距（正=超过，负=未到）
};

// 把天平配置映射到宪法神经元配置
static inline void bal_to_neuron_cfg(const struct bal_config *bc, struct aic_neuron_cfg *nc) {
    nc->tau = (bc->rc_tau > 0.0f) ? bc->rc_tau : 1.0f;
    nc->threshold = bc->ref_voltage;
    nc->reset_level = 0.0f;
}

// ==================== 接口函数 ====================

// 初始化天平（设置参考阈值和滞回宽度，并构建每路神经元/突触）
void bal_init(const struct bal_config *cfg);

// 输入一路信号（硬件依次选通各路，每次调用对应一路；记录电压供判决）
void bal_feed_channel(uint8_t channel_id, float voltage);

// 执行比较判决（各路全部喂完后调用）：基于"突触→神经元"模型给出真实异常路
struct bal_result bal_weigh(void);

// 读取当前比较器输出（硬件 LM358 观测用，不参与判决；供交叉验证）
int bal_read_comparator(void);

#endif // AIC_BAL_H
