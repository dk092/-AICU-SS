// firmware/hal_esp32s3/aicu_bal.c
// ESP32-S3 在此只做观测和数据记录，不参与判决
// 判决由 LM358 + RC + 分压电阻 纯硬件完成

#include "aicu_bal.h"
#include "driver/adc.h"
#include "driver/gpio.h"
#include "esp_log.h"

static const char *TAG = "BAL";

#define PIN_COMPARATOR_OUT 34  // 读LM358输出

static struct bal_config g_config;

void bal_init(const struct bal_config *cfg) {
    g_config = *cfg;
    
    // 初始化ADC，读取LM358输出（观测用）
    adc1_config_width(ADC_WIDTH_BIT_12);
    adc1_config_channel_atten(ADC1_CHANNEL_6, ADC_ATTEN_DB_11);
    
    // 初始化GPIO，接LED（可选，观测用）
    gpio_set_direction(2, GPIO_MODE_OUTPUT);
    
    ESP_LOGI(TAG, "BAL initialized. Ref=%.2fV, Hyst=%.2fV, Tau=%.2fs, Channels=%d",
             cfg->ref_voltage, cfg->hysteresis, cfg->rc_tau, cfg->input_count);
}

void bal_feed_channel(uint8_t channel_id, float voltage) {
    ESP_LOGI(TAG, "Channel %d: %.2fV (ref=%.2fV)", 
             channel_id, voltage, g_config.ref_voltage);
}

struct bal_result bal_weigh(void) {
    struct bal_result res = {0};
    res.anomaly_index = 255; // 默认无异常
    
    int comp_out = bal_read_comparator();
    
    if (comp_out) {
        // LM358输出高电平 = 当前通道电压超过阈值
        // 在手动扫描中，当前通道就是异常路
        ESP_LOGI(TAG, "Anomaly detected! Comparator HIGH");
    }
    
    return res;
}

int bal_read_comparator(void) {
    int raw = adc1_get_raw(ADC1_CHANNEL_6);
    float voltage = (raw / 4095.0) * 3.3;
    return (voltage > 2.5) ? 1 : 0;
}