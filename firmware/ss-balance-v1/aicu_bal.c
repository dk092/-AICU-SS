// aicu_bal.c — AICU-SS 天平应用（ESP32-S3 参考实现）
//
// 判决由"突触→神经元"软件模型完成（印证宪法 aic_hal_* / aic_syn_hal_*）；
// LM358 + RC 为纯硬件并行实现，此处仅作观测与交叉验证，不参与判决。
//
// 依赖：ESP-IDF（driver/adc.h, driver/gpio.h, esp_log.h）。非 ESP32 平台可仅保留模型部分。

#include "aicu_bal.h"
#include "neuron_lif.h"
#include "synapse_mock.h"

#if defined(__has_include) && __has_include("driver/adc.h")
#include "driver/adc.h"
#include "driver/gpio.h"
#include "esp_log.h"
#define BAL_HAS_ESP32 1
#endif

#define BAL_MAX_CHANNELS 8
#define BAL_STEPS 400           // 判决扫描步数（覆盖 ~4s，足以让 RC 膜电位逼近输入电压）
#define BAL_DT 0.01f            // 神经元离散步长 (s)

static const char *TAG = "BAL";

static aic_lif_state    g_neurons[BAL_MAX_CHANNELS];
static aic_syn_state    g_syns[BAL_MAX_CHANNELS];
static float            g_voltages[BAL_MAX_CHANNELS];
static uint8_t          g_nchannels;
static struct aic_neuron_cfg g_ncfg;

// ---- F12 修复：应用层滞回（迟滞状态机）----
// aicu_bal.h 承诺 hysteresis 为"应用层滞回复位余量"，2026-10-17 前零消费。
// 补齐后语义（头文件承诺兑现）：
//   异常进入：该路 LIF spike（膜电位积分越过 threshold 的物理证据）
//   异常保持：电压处于缓冲带 [threshold − hysteresis, threshold) 时维持异常
//   异常清除：电压 < threshold − hysteresis 才清除（迟滞防抖：启动线附近
//            抖动的输入不会让 LED / 判决反复翻转）
// 硬件侧的 LM358 R20 正反馈滞回（≈0.2V）由电路承担；这里是软件模型的对账。
static float            g_hysteresis;                    // 滞回宽度 (V)
static uint8_t          g_anomaly_active[BAL_MAX_CHANNELS]; // 每路迟滞状态（0=无异常）

#ifdef BAL_HAS_ESP32
#define PIN_COMPARATOR_OUT 34   // 读 LM358 输出
static struct bal_config g_config;
#endif

void bal_init(const struct bal_config *cfg) {
    g_nchannels = (cfg->input_count > BAL_MAX_CHANNELS) ? BAL_MAX_CHANNELS : cfg->input_count;
    bal_to_neuron_cfg(cfg, &g_ncfg);
    g_hysteresis = (cfg->hysteresis > 0.0f) ? cfg->hysteresis : 0.0f;
    for (int i = 0; i < BAL_MAX_CHANNELS; i++) g_anomaly_active[i] = 0;

    for (int i = 0; i < g_nchannels; i++) {
        aic_lif_init_state(&g_neurons[i], &g_ncfg, BAL_DT);
        struct aic_synapse_cfg sc = { .weight = 1, .unit_current = 0.0f }; // 权重 +1
        aic_syn_init_state(&g_syns[i], &sc);
        g_voltages[i] = 0.0f;
    }

#ifdef BAL_HAS_ESP32
    g_config = *cfg;
    adc1_config_width(ADC_WIDTH_BIT_12);
    adc1_config_channel_atten(ADC1_CHANNEL_6, ADC_ATTEN_DB_11);
    gpio_set_direction(2, GPIO_MODE_OUTPUT);
    ESP_LOGI(TAG, "BAL initialized. Ref(threshold)=%.2fV, Hysteresis=%.2fV, Tau=%.2fs, Channels=%d",
             cfg->ref_voltage, cfg->hysteresis, cfg->rc_tau, cfg->input_count);
#else
    (void)cfg;
#endif
}

void bal_feed_channel(uint8_t channel_id, float voltage) {
    if (channel_id < g_nchannels) g_voltages[channel_id] = voltage;
#ifdef BAL_HAS_ESP32
    ESP_LOGI(TAG, "Channel %d: %.2fV (ref=%.2fV)", channel_id, voltage, g_ncfg.threshold);
#endif
}

struct bal_result bal_weigh(void) {
    struct bal_result res = {0};
    res.anomaly_index = 255; // 默认无异常

    // 基于"突触→神经元"模型扫描各路，真实判定异常路
    for (int s = 0; s < BAL_STEPS; s++) {
        for (int c = 0; c < g_nchannels; c++) {
            // 突触：以通道电压作为 unit_current（预脉冲驱动），权重 +1
            g_syns[c].cfg.unit_current = g_voltages[c];
            float inj = aic_syn_inject(&g_syns[c]); // = weight × unit_current
            aic_lif_step(&g_neurons[c], inj);

            // F12 迟滞状态机：进入用 LIF spike（越 threshold 的物理证据），
            // 清除必须电压 < threshold − hysteresis（缓冲带内维持异常）
            if (g_neurons[c].spiked) {
                g_anomaly_active[c] = 1;
            }
            if (g_anomaly_active[c] &&
                g_voltages[c] < g_ncfg.threshold - g_hysteresis) {
                g_anomaly_active[c] = 0;
            }

            if (g_anomaly_active[c] && res.anomaly_index == 255) {
                res.anomaly_index = (uint8_t)c;
                res.anomaly_voltage = g_voltages[c];
                res.margin = g_voltages[c] - g_ncfg.threshold;
#ifdef BAL_HAS_ESP32
                ESP_LOGI(TAG, "Anomaly detected on channel %d: %.2fV (margin %.2fV)",
                         c, res.anomaly_voltage, res.margin);
#endif
            }
        }
    }

    // 复位各神经元，备下次称量（迟滞状态 g_anomaly_active 跨调用保持——
    // 这正是"防抖"与"每次重新判定"的区别所在）
    for (int c = 0; c < g_nchannels; c++) aic_lif_reset(&g_neurons[c]);
    return res;
}

int bal_read_comparator(void) {
#ifdef BAL_HAS_ESP32
    int raw = adc1_get_raw(ADC1_CHANNEL_6);
    // 注：3.3V = ADC 满量程（=VCC），2.5V = LM358 输出高/低的判决中点——
    // 与 threshold 2.0V、V_ref 2.0V 均不同的第三个独立常量（F12 附带发现），
    // 已登记于 doc/AICU-SS-硬编码参考常量清单-F5-F12 C8/C9；本函数仅观测不参与判决。
    float voltage = (raw / 4095.0f) * 3.3f;
    return (voltage > 2.5f) ? 1 : 0;
#else
    return 0; // 非硬件平台无观测
#endif
}
