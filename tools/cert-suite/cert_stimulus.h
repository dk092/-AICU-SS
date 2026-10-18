// tools/cert-suite/cert_stimulus.h — 标准刺激波形生成器：声明
//
// 提供正弦 / 方波 / 阶跃三种标准刺激。纯数学函数，无外部依赖，
// 用于 cert-suite 给被测 HAL 喂入可控输入。

#ifndef CERT_STIMULUS_H
#define CERT_STIMULUS_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

// 阶跃函数：在 t0 时刻从 low 跳变到 high。
static inline float stimulus_step(float t_s, float t0, float low, float high) {
    return (t_s >= t0) ? high : low;
}

// 方波：period 秒一个周期，duty 占空比 (0~1)。
float stimulus_square(float t_s, float period, float duty, float low, float high);

// 正弦波：amplitude 幅度 (V)，offset 直流偏置，freq_hz 频率 (Hz)，phase 初相 (rad)。
float stimulus_sine(float t_s, float amplitude, float offset,
                    float freq_hz, float phase);

// 线性扫频正弦波（chirp）：从 freq_start 扫到 freq_end，duration 秒内完成。
float stimulus_chirp(float t_s, float amplitude, float offset,
                     float freq_start, float freq_end, float duration,
                     float phase);

// 生成一串 step 输入，存到 out 数组（长度 out_len），返回实际步数。
int  stimulus_generate_step(float t0, float low, float high,
                            float dt, float duration, float *out, size_t out_len);

// 生成一串正弦输入。
int  stimulus_generate_sine(float amplitude, float offset, float freq_hz,
                            float phase, float dt, float duration,
                            float *out, size_t out_len);

// 三角波：0 → peak（前半周期）→ 0（后半周期），周期 period 秒。
// T5a 慢扫描协议专用（ss_dual 单测 1 同款波形）。
float stimulus_triangle(float t_s, float period, float peak);

// 生成一串三角波输入。
int  stimulus_generate_triangle(float period, float peak, float dt, float duration,
                                float *out, size_t out_len);

#ifdef __cplusplus
}
#endif

#endif // CERT_STIMULUS_H
