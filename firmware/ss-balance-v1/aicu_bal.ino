// AICU BAL - Arduino Version (ESP32-S3 参考实现)
//
// 判决由"突触→神经元"软件模型完成（印证宪法 aic_hal_* / aic_syn_hal_*）；
// LM358 + RC 为纯硬件并行实现，此处仅作观测与交叉验证，不参与判决。

// 条件编译：PC 端走 shim，Arduino 端走真实 Arduino.h
#ifdef __AICU_EMULATOR__
#include "arduino_shim.h"
#define Arduino_H_DEFINED
#else
#include <Arduino.h>
#endif
#include "aicu_bal.h"
#include "neuron_lif.h"
#include "synapse_mock.h"

static const char *TAG = "BAL";

#define PIN_COMPARATOR_OUT 34   // 读 LM358 输出
#define PIN_LED 2               // LED 引脚

#define BAL_MAX_CHANNELS 8
#define BAL_STEPS 400
#define BAL_DT 0.01f

static aic_lif_state    g_neurons[BAL_MAX_CHANNELS];
static aic_syn_state    g_syns[BAL_MAX_CHANNELS];
static float            g_voltages[BAL_MAX_CHANNELS];
static uint8_t          g_nchannels;
static struct aic_neuron_cfg g_ncfg;

void bal_init(const struct bal_config *cfg) {
    g_nchannels = (cfg->input_count > BAL_MAX_CHANNELS) ? BAL_MAX_CHANNELS : cfg->input_count;
    bal_to_neuron_cfg(cfg, &g_ncfg);

    for (int i = 0; i < g_nchannels; i++) {
        aic_lif_init_state(&g_neurons[i], &g_ncfg, BAL_DT);
        struct aic_synapse_cfg sc = { .weight = 1, .unit_current = 0.0f };
        aic_syn_init_state(&g_syns[i], &sc);
        g_voltages[i] = 0.0f;
    }

    analogReadResolution(12);
    pinMode(PIN_COMPARATOR_OUT, INPUT);
    pinMode(PIN_LED, OUTPUT);
    Serial.printf("[%s] BAL initialized. Ref(threshold)=%.2fV, Tau=%.2fs, Channels=%d\n",
                  TAG, cfg->ref_voltage, cfg->rc_tau, cfg->input_count);
}

void bal_feed_channel(uint8_t channel_id, float voltage) {
    if (channel_id < g_nchannels) g_voltages[channel_id] = voltage;
    Serial.printf("[%s] Channel %d: %.2fV (ref=%.2fV)\n",
                  TAG, channel_id, voltage, g_ncfg.threshold);
}

struct bal_result bal_weigh(void) {
    struct bal_result res = {0};
    res.anomaly_index = 255; // 默认无异常

    for (int s = 0; s < BAL_STEPS; s++) {
        for (int c = 0; c < g_nchannels; c++) {
            g_syns[c].cfg.unit_current = g_voltages[c];
            float inj = aic_syn_inject(&g_syns[c]);
            aic_lif_step(&g_neurons[c], inj);

            if (g_neurons[c].spiked && res.anomaly_index == 255) {
                res.anomaly_index = (uint8_t)c;
                res.anomaly_voltage = g_voltages[c];
                res.margin = g_voltages[c] - g_ncfg.threshold;
                Serial.printf("[%s] Anomaly detected on channel %d: %.2fV (margin %.2fV)\n",
                              TAG, c, res.anomaly_voltage, res.margin);
            }
        }
    }

    for (int c = 0; c < g_nchannels; c++) aic_lif_reset(&g_neurons[c]);
    return res;
}

int bal_read_comparator(void) {
    int raw = analogRead(PIN_COMPARATOR_OUT);
    float voltage = (raw / 4095.0f) * 3.3f;
    return (voltage > 2.5f) ? 1 : 0;
}

// Arduino setup() 和 loop() 函数示例
void setup() {
    Serial.begin(115200);
    delay(1000);

    struct bal_config cfg = {
        .ref_voltage = 2.0f,   // 阈值 ≈ 2.0V（与 LM358 反相端参考一致）
        .hysteresis = 0.2f,
        .rc_tau = 1.0f,
        .input_count = 8
    };

    bal_init(&cfg);
}

void loop() {
    // 示例：模拟 8 路电压（第 3 路发热 = 2.2V，其余正常 = 1.65V）
    for (int c = 0; c < 8; c++) {
        float v = (c == 2) ? 2.2f : 1.65f;
        bal_feed_channel((uint8_t)c, v);
    }

    struct bal_result r = bal_weigh();
    if (r.anomaly_index != 255) {
        Serial.printf("[%s] => Anomaly channel %d (%.2fV, margin %.2fV)\n",
                      TAG, r.anomaly_index, r.anomaly_voltage, r.margin);
        digitalWrite(PIN_LED, HIGH);
    } else {
        Serial.printf("[%s] => No anomaly\n", TAG);
        digitalWrite(PIN_LED, LOW);
    }

    delay(1000);
}
