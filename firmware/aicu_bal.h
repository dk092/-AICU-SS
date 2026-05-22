// aicu-ss/specs/aicu_bal.h
#ifndef AIC_BAL_H
#define AIC_BAL_H

#include <stdint.h>

// ============================================================
// BAL - Balance Abstraction Layer (天平抽象层)
// ============================================================
// 
// 核心思想：
//   天平找钥匙问题：8个球，1把钥匙，称两次找到。
//   物理实现：8路传感器 → 1个LM358滞回比较器 → 2次判决 → 锁定异常路
//
// 这个接口定义了"天平"操作的硬件抽象：
//   1. 设置参考阈值（天平的另一端砝码）
//   2. 输入8路信号（放球）
//   3. 执行比较（称量）
//   4. 读取结果（找到钥匙）
// ============================================================

// 天平配置
struct bal_config {
    float ref_voltage;     // 参考电压（砝码重量）
    float hysteresis;      // 滞回宽度（容错缓冲区）
    float rc_tau;          // RC时间常数（膜电位惯性）
    uint8_t input_count;   // 输入路数（默认8）
};

// 天平判决结果
struct bal_result {
    uint8_t anomaly_index; // 异常路的编号（0-7），255表示无异常
    float anomaly_voltage; // 异常路的电压值
    float margin;          // 与阈值的差距（正=超过，负=未到）
};

// ==================== 接口函数 ====================

// 初始化天平（设置参考阈值和滞回宽度）
void bal_init(const struct bal_config *cfg);

// 输入一路信号（硬件依次选通8路，每次调用对应一路）
void bal_feed_channel(uint8_t channel_id, float voltage);

// 执行比较判决（8路全部喂完后调用）
// 返回：异常路的编号和详细信息
struct bal_result bal_weigh(void);

// 读取当前比较器输出（观测用，不参与判决）
int bal_read_comparator(void);

#endif
