// hal_mock.c — AICU-SS 固件硬件行为模拟实现
// RC 积分（expf 衰减）+ LM358 比较器 + ADC 原始值映射

#include "hal_mock.h"
#include <math.h>
#include <string.h>

// 初始化 mock 状态
// 注：VCC 3.3V / threshold 2.0V 为登记在册的硬编码参考常量
// （doc/AICU-SS-硬编码参考常量清单-F5-F12 C4/C5），此处是 mock 默认值。
void hal_mock_init(bal_mock_state *st) {
    if (!st) return;
    memset(st, 0, sizeof(*st));
    st->vcc = 3.3f;
    st->analog_resolution = 12; // 默认 12-bit ADC
    st->comparator_pin = 0;
    st->led_state = 0;

    // 初始化每通道：membrane 从 0V 开始
    for (int c = 0; c < BAL_MOCK_CHANNELS; c++) {
        st->channels[c].tau = 1.0f;
        st->channels[c].threshold = 2.0f;
        st->channels[c].input_voltage = 0.0f;
        st->channels[c].membrane = 0.0f;
        st->channels[c].comparator_out = 0;
    }
}

// 设置通道参数
void hal_mock_set_channel(bal_mock_state *st, int channel,
                          float tau, float threshold) {
    if (!st || channel < 0 || channel >= BAL_MOCK_CHANNELS) return;
    st->channels[channel].tau = tau;
    st->channels[channel].threshold = threshold;
}

// 设置通道输入电压
void hal_mock_set_voltage(bal_mock_state *st, int channel, float v) {
    if (!st || channel < 0 || channel >= BAL_MOCK_CHANNELS) return;
    st->channels[channel].input_voltage = v;
}

// 推进物理仿真 dt 秒
void hal_mock_step(bal_mock_state *st, float dt_s) {
    if (!st) return;

    for (int c = 0; c < BAL_MOCK_CHANNELS; c++) {
        bal_mock_channel *ch = &st->channels[c];

        // RC 积分：membrane(t+dt) = membrane(t) + (v_in - membrane(t)) * (1 - exp(-dt/tau))
        float tau = ch->tau;
        if (tau <= 0.0f) tau = 1e-6f; // 防止 tau=0 除零

        float dtau = dt_s / tau;
        if (dtau > 50.0f) dtau = 50.0f; // 防止 exp 下溢

        float decay = 1.0f - expf(-dtau);
        ch->membrane = ch->membrane + (ch->input_voltage - ch->membrane) * decay;

        // 钳位到 0V
        if (ch->membrane < 0.0f) ch->membrane = 0.0f;

        // LM358 比较器：membrane > threshold → 输出高
        ch->comparator_out = (ch->membrane > ch->threshold) ? 1 : 0;
    }
}

// 数字读（mock 只有 LED 状态）
uint8_t hal_mock_digital_read(bal_mock_state *st, uint8_t pin) {
    if (!st) return 0;
    (void)pin; // 简化：只有一个 LED 引脚
    return st->led_state;
}

// 数字写（mock 只有 LED 状态）
void hal_mock_digital_write(bal_mock_state *st, uint8_t pin, uint8_t val) {
    if (!st) return;
    (void)pin; // 简化：所有 digitalWrite 都写到 LED
    st->led_state = (val ? 1 : 0);
}

// 模拟读：返回 comparator 输出的 ADC 原始值
int hal_mock_analog_read(bal_mock_state *st, uint8_t pin) {
    if (!st) return 0;
    (void)pin; // 简化：只有一个 comparator 引脚

    int ch = st->comparator_pin;
    if (ch < 0 || ch >= BAL_MOCK_CHANNELS) return 0;

    // comparator_out 1 → VCC；0 → 0V
    float v = st->channels[ch].comparator_out ? st->vcc : 0.0f;
    int max_adc = (1 << st->analog_resolution) - 1;
    return (int)((v / st->vcc) * (float)max_adc);
}

// 设置 comparator 接哪个通道
void hal_mock_set_comparator_channel(bal_mock_state *st, int channel) {
    if (!st) return;
    if (channel < 0 || channel >= BAL_MOCK_CHANNELS) return;
    st->comparator_pin = channel;
}
