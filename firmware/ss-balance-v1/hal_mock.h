// hal_mock.h — AICU-SS 固件硬件行为模拟（无真实硬件的 LM358 + RC 积分）
// 独立模块，不依赖 Arduino API。

#ifndef HAL_MOCK_H
#define HAL_MOCK_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// 8 路 RC + LM358 模拟通道（与 BAL_MAX_CHANNELS=8 对齐）
#define BAL_MOCK_CHANNELS 8

// 每通道 RC 时间常数（s）——硬件元件属性
typedef struct {
    float tau;             // RC 时间常数 = R×C（s）
    float input_voltage;   // 最近一次写入的外部输入电压 (V)
    float membrane;        // RC 积分节点电压 (V)
    float threshold;       // LM358 反相端参考电压 (V)
    int   comparator_out;  // LM358 输出（0=低，1=高；membrane > threshold → 1）
} bal_mock_channel;

// 全局 mock 状态（8 通道 + LED pin + comparator pin）
typedef struct {
    bal_mock_channel channels[BAL_MOCK_CHANNELS];
    uint8_t          led_state;         // LED pin 当前值
    uint8_t          comparator_pin;    // 读哪个 channel 的 comparator_out
    float            vcc;               // 电源电压（默认 3.3V）
    int              analog_resolution; // ADC 分辨率（默认 12-bit）
} bal_mock_state;

// 初始化 mock：tau/threshold/reset_level 全部清零，VCC=3.3V，12-bit
void hal_mock_init(bal_mock_state *st);

// 为第 channel 设置参数（模拟硬件元件选型）
void hal_mock_set_channel(bal_mock_state *st, int channel,
                          float tau, float threshold);

// 把 channel 的外部输入电压写入（模拟传感器输出）
void hal_mock_set_voltage(bal_mock_state *st, int channel, float v);

// 推进物理仿真 dt 秒：对每通道做 RC 积分 + 比较器判定
// RC 积分：membrane(t+dt) = membrane(t) + (v_in - membrane(t)) * (1 - exp(-dt/tau))
// 比较器：comparator_out = (membrane > threshold) ? 1 : 0
void hal_mock_step(bal_mock_state *st, float dt_s);

// 读 LED pin（Arduino digitalRead 内部用）
uint8_t hal_mock_digital_read(bal_mock_state *st, uint8_t pin);

// 写 LED pin（Arduino digitalWrite 内部用）
void hal_mock_digital_write(bal_mock_state *st, uint8_t pin, uint8_t val);

// 读 comparator pin（Arduino analogRead 内部用）
// 返回 0..analog_resolution-1 的 ADC 原始值
int hal_mock_analog_read(bal_mock_state *st, uint8_t pin);

// 取 comparator 输出的通道（哪个 channel 的 LM358 接到了 comparator pin）
void hal_mock_set_comparator_channel(bal_mock_state *st, int channel);

#ifdef __cplusplus
}
#endif

#endif // HAL_MOCK_H
