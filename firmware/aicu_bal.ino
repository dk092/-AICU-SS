// AICU BAL - Arduino Version
// ESP32-S3 在此只做观测和数据记录，不参与判决
// 判决由 LM358 + RC + 分压电阻 纯硬件完成

#include <Arduino.h>
#include "aicu_bal.h"

static const char *TAG = "BAL";

#define PIN_COMPARATOR_OUT 34  // 读LM358输出
#define PIN_LED 2                  // LED引脚

static struct bal_config g_config;

void bal_init(const struct bal_config *cfg) {
    g_config = *cfg;
    
    // 初始化ADC，读取LM358输出（观测用）
    analogReadResolution(12);
    pinMode(PIN_COMPARATOR_OUT, INPUT);
    
    // 初始化GPIO，接LED（可选，观测用）
    pinMode(PIN_LED, OUTPUT);
    
    Serial.printf("[%s] BAL initialized. Ref=%.2fV, Hyst=%.2fV, Tau=%.2fs, Channels=%d\n",
                TAG, cfg->ref_voltage, cfg->hysteresis, cfg->rc_tau, cfg->input_count);
}

void bal_feed_channel(uint8_t channel_id, float voltage) {
    Serial.printf("[%s] Channel %d: %.2fV (ref=%.2fV)\n", 
                  TAG, channel_id, voltage, g_config.ref_voltage);
}

struct bal_result bal_weigh(void) {
    struct bal_result res = {0};
    res.anomaly_index = 255; // 默认无异常
    
    int comp_out = bal_read_comparator();
    
    if (comp_out) {
        // LM358输出高电平 = 当前通道电压超过阈值
        // 在手动扫描中，当前通道就是异常路
        Serial.printf("[%s] Anomaly detected! Comparator HIGH\n", TAG);
    }
    
    return res;
}

int bal_read_comparator(void) {
    int raw = analogRead(PIN_COMPARATOR_OUT);
    float voltage = (raw / 4095.0) * 3.3;
    return (voltage > 2.5) ? 1 : 0;
}

// Arduino setup() 和 loop() 函数示例
void setup() {
    Serial.begin(115200);
    delay(1000);
    
    struct bal_config cfg = {
        .ref_voltage = 3.0,
        .hysteresis = 0.1,
        .rc_tau = 1.0,
        .input_count = 4
    };
    
    bal_init(&cfg);
}

void loop() {
    // 示例：读取比较器输出
    int comp = bal_read_comparator();
    Serial.printf("[%s] Comparator: %d\n", TAG, comp);
    
    // 示例：模拟通道数据
    bal_feed_channel(0, 3.2);
    bal_weigh();
    
    delay(1000);
}
