// main.c — AICU-SS PC 模拟器：v0.1 最小可运行示例
//
// 演示完整流程：加载 AICU-SS 宪法 → 创建 LIF 神经元 + 突触网络 → 喂心率波形
// → 观察 spike → 写入环形缓冲区。不依赖任何硬件，gcc 编译即可跑。
//
// 编译：gcc -I specs tools/ss-sim/*.c -lm -o ss-sim
// 运行：./ss-sim
//
// 核心模块：
//   ss_neuron.c  → specs/aicu_neuron_interface.h 的 aic_hal_* 五函数
//   ss_synapse.c → specs/aicu_synapse_interface.h 的 aic_syn_hal_* 四函数
//   ss_ringbuf.c → aicu-bus 环形缓冲区（可选验证）
//
// 本程序的核心目的：证明 specs/ 宪法接口的"全部行为语义"在纯软件 PC 上可跑通，
// 与 hardware/ss-balance-v1 的 RC+LM358 物理电路在数学上等价。

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// specs 宪法接口（通过 -I specs 编译）
#include "aicu_neuron_interface.h"
#include "aicu_synapse_interface.h"

// ---- 参数（参考 hardware/ss-balance-v1/BOM.md 的标定值） ----

#define SIM_DT          0.001f    // 仿真步长 1ms
#define SIM_DURATION    60.0f     // 总仿真时长 60s
#define NEURON_TAU      0.01f     // RC τ = R17·C1 ≈ 10ms
#define NEURON_THRESH   2.0f      // V_ref ≈ 2.0V（R18+R19 分压）
#define NEURON_RESET    0.0f
#define HEART_BPM       150.0f    // 模拟心率（>140 为异常）
#define HEART_VOLT_HIGH 2.8f      // 收缩压分压（> threshold → spike）
#define HEART_VOLT_LOW  1.6f      // 舒张压分压（< threshold）
#define REFRACTORY_MS   200       // 单次 spike 后不应期（ms），模拟硬件滞回的"锁止"效果

// ---- 模拟心率波形：每 60/bpm 秒一个"脉冲"（方波简化） ----

static float heart_wave(float t_s, float bpm) {
    float period = 60.0f / bpm;
    float phase = fmod(t_s, period);
    // 收缩期占比 ~1/3
    if (phase < period / 3.0f) return HEART_VOLT_HIGH;
    return HEART_VOLT_LOW;
}

// ---- 环形缓冲区（最小 inline 实现，不依赖 ss_ringbuf.c 也能跑） ----

#define LOG_MAX_EVENTS 4096

typedef struct {
    uint32_t ts_ms;
    uint8_t  ch;
    uint16_t mv;
} spike_log_t;

static spike_log_t spike_log[LOG_MAX_EVENTS];
static int         spike_log_count = 0;

static void log_spike(uint32_t ts_ms, uint8_t ch, uint16_t mv) {
    if (spike_log_count < LOG_MAX_EVENTS) {
        spike_log[spike_log_count].ts_ms = ts_ms;
        spike_log[spike_log_count].ch = ch;
        spike_log[spike_log_count].mv = mv;
        spike_log_count++;
    }
}

// ---- 主程序 ----

int main(void) {
    printf("===== AICU-SS PC Simulator v0.1 =====\n");
    printf("Constitution: specs/aicu_neuron_interface.h + specs/aicu_synapse_interface.h\n");
    printf("Compile with: gcc -I specs tools/ss-sim/*.c -lm -o ss-sim\n\n");

    // --- 1. 加载宪法配置 ---
    // 等价于 hardware/ss-balance-v1 焊接 R17(100kΩ)+C1(0.1μF) → τ=10ms
    // 和 R18(33kΩ)+R19(51kΩ) 分压 → threshold=2.0V
    struct aic_neuron_cfg ncfg = {
        .tau = NEURON_TAU,
        .threshold = NEURON_THRESH,
        .reset_level = NEURON_RESET,
    };
    aic_hal_init(&ncfg);

    // --- 2. 创建一个突触（weight +1，直通连接） ---
    // 在 ss-balance-v1 天平场景里，突触 weight=1 表示"传感器电压以系数 1 直接注入
    // 后神经元膜电位积分器"。完整的 weight × unit_current → step 链条请参考
    // firmware/ss-balance-v1/aicu_bal.c。本模拟器走的是 direct feed_input 路径，
    // 语义等价于 weight=1 直通。
    struct aic_synapse_cfg scfg = {
        .weight = 1,
        .unit_current = 1.0f,
    };
    aic_syn_hal_init(&scfg);

    printf("Neuron cfg: tau=%.3fs  threshold=%.2fV  reset=%.2fV\n",
           ncfg.tau, ncfg.threshold, ncfg.reset_level);
    printf("Synapse cfg: weight=%d  unit_current=%.2f\n",
           aic_syn_hal_get_weight(), scfg.unit_current);
    printf("Stimulus: heart wave at %.1f bpm (high=%.2fV, low=%.2fV)\n\n",
           HEART_BPM, HEART_VOLT_HIGH, HEART_VOLT_LOW);

    // --- 3. 运行仿真：喂心率波形 → 观察 spike ---
    int total_steps = (int)(SIM_DURATION / SIM_DT);
    int spike_count = 0;
    float spike_times[64];  // 记录 spike 时刻（最多 64 个，用于计算平均间隔 → 检测心率）
    int spike_time_idx = 0;
    int refractory_steps_left = 0;  // 不应期剩余步数（模拟硬件滞回锁止）

    printf("Running %.1fs simulation...\n", SIM_DURATION);

    for (int i = 0; i < total_steps; i++) {
        float t_s = i * SIM_DT;
        float v_in = heart_wave(t_s, HEART_BPM);

        // 硬件层等价：传感器分压点电压 → CD4051 → RC 积分 → LM358 同相端
        // 软件层（本模拟器）：直接 feed_input(v_in) 触发 Euler 积分一步
        //
        // 注：firmware/ss-balance-v1/aicu_bal.c 展示了更完整的路径——
        // 每路电压先过突触（weight × unit_current），得到注入电流再传给
        // aic_lif_step。本模拟器走 direct feed_input 是因为 weight=1 直通，
        // 两种路径数学等价。
        if (refractory_steps_left > 0) {
            refractory_steps_left--;       // 不应期内跳过 feed_input（模拟硬件滞回锁止）
        } else {
            aic_hal_feed_input(v_in);
        }

        if (aic_hal_check_spike()) {
            spike_count++;
            uint32_t ts_ms = (uint32_t)(t_s * 1000.0f);
            uint16_t  mv   = (uint16_t)(v_in * 1000.0f);
            log_spike(ts_ms, 0, mv);

            // spike 后进入不应期 + 强制复位膜电位，防止同一段 HIGH 电压里连续多次 spike
            // （硬件层由 LM358 正反馈滞回实现；软件层通过 refractory period 模拟）
            aic_hal_reset();
            refractory_steps_left = (int)(REFRACTORY_MS * SIM_DT * 1000.0f);

            if (spike_time_idx < (int)(sizeof(spike_times) / sizeof(spike_times[0]))) {
                spike_times[spike_time_idx++] = t_s;
            }

            // 打印前 10 次 spike 的信息
            if (spike_count <= 10) {
                printf("  SPIKE #%d  t=%.3fs  membrane=%.3fV  input=%.2fV  (channel=0)\n",
                       spike_count, t_s, aic_hal_read_membrane(), v_in);
            }
        }

        // 每 500ms 打印一次膜电位观察
        if ((i % 500) == 0) {
            printf("  t=%.1fs  membrane=%.3fV  v_in=%.2fV\n",
                   t_s, aic_hal_read_membrane(), v_in);
        }
    }

    printf("\n--- Simulation Result ---\n");
    printf("Duration: %.1fs  Total steps: %d  Total spikes: %d\n",
           SIM_DURATION, total_steps, spike_count);
    printf("Expected spikes (~%.0f bpm × %.1fs / 60): ~%.0f\n",
           HEART_BPM, SIM_DURATION, HEART_BPM * SIM_DURATION / 60.0f);

    if (spike_time_idx >= 2) {
        float avg_interval = 0.0f;
        int n = (spike_time_idx > 2) ? spike_time_idx - 1 : 1;
        for (int j = 1; j < spike_time_idx; j++) {
            avg_interval += (spike_times[j] - spike_times[j - 1]);
        }
        avg_interval /= (float)n;
        float detected_bpm = 60.0f / avg_interval;
        printf("Detected avg spike interval: %.3fs → %.1f bpm\n",
               avg_interval, detected_bpm);
        printf("Target bpm: %.1f → ", HEART_BPM);
        if (fabsf(detected_bpm - HEART_BPM) < 5.0f) {
            printf("MATCH ✅ (AICU-SS neuron correctly mirrors heart rate)\n");
        } else {
            printf("MISMATCH (check dt/tau threshold params)\n");
        }
    }

    // --- 4. 环形缓冲区摘要 ---
    printf("\nSpike log ring-buffer size: %d events logged\n", spike_log_count);
    printf("  Event format: [timestamp_ms uint32][channel_id uint8][voltage_mv uint16] = 7B/event\n");
    printf("  (matches doc/PROTOTYPE_VALIDATION_PLAN.md §3.2)\n");

    printf("\nDone.\n");
    return 0;
}
