// aicu-ss/hal/aicu_hal.h
#ifndef AIC_HAL_H
#define AIC_HAL_H

#include <stdint.h>

// 1. 定义神经元配置标准 (Standard Neuron Configuration)
struct aic_neuron_cfg {
    float tau;          // 时间常数 Time Constant
    float threshold;    // 阈值 Threshold
    float reset_level;  // 复位电平 Reset Level
};

// 2. 定义硬件抽象接口 (Hardware Abstraction Interface)
// 注意：这里只声明函数，不提供实现。实现是厂商的事。
void aic_hal_init(const struct aic_neuron_cfg *cfg);
void aic_hal_feed_input(float voltage);
int aic_hal_check_spike(void); // 检查是否触发脉冲 Check if spike

#endif