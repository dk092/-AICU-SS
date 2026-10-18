// tools/cert-suite/cert_stimulus.c — 标准刺激波形生成器：实现
//
// 纯数学函数，无任何外部依赖（不依赖 specs/ 头、不依赖 ss_neuron.c）。

#include "cert_stimulus.h"

#include <math.h>
#include <stddef.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

float stimulus_square(float t_s, float period, float duty, float low, float high) {
    if (period <= 0.0f) return low;
    float phase = fmodf(t_s, period);
    if (phase < 0.0f) phase += period;
    return (phase < period * duty) ? high : low;
}

float stimulus_sine(float t_s, float amplitude, float offset,
                    float freq_hz, float phase) {
    float omega = 2.0f * (float)M_PI * freq_hz;
    return offset + amplitude * sinf(omega * t_s + phase);
}

float stimulus_chirp(float t_s, float amplitude, float offset,
                     float freq_start, float freq_end, float duration,
                     float phase) {
    if (duration <= 0.0f) duration = 1.0f;
    float t = (t_s < 0.0f) ? 0.0f : (t_s > duration ? duration : t_s);
    // 瞬时频率线性扫描：f(t) = f0 + (f1-f0) * t/T（相位积分见下方 phi）
    // 相位是频率的积分：φ(t) = 2π ∫₀ᵗ f(τ)dτ = 2π [f0·t + (f1-f0)/2T · t²]
    float phi = 2.0f * (float)M_PI * (
        freq_start * t +
        0.5f * (freq_end - freq_start) * (t * t) / duration
    ) + phase;
    return offset + amplitude * sinf(phi);
}

int stimulus_generate_step(float t0, float low, float high,
                           float dt, float duration, float *out, size_t out_len) {
    if (!out || out_len == 0 || dt <= 0.0f) return 0;
    int steps = (int)(duration / dt);
    if (steps > (int)out_len) steps = (int)out_len;
    for (int i = 0; i < steps; i++) {
        float t_s = i * dt;
        out[i] = stimulus_step(t_s, t0, low, high);
    }
    return steps;
}

int stimulus_generate_sine(float amplitude, float offset, float freq_hz,
                           float phase, float dt, float duration,
                           float *out, size_t out_len) {
    if (!out || out_len == 0 || dt <= 0.0f) return 0;
    int steps = (int)(duration / dt);
    if (steps > (int)out_len) steps = (int)out_len;
    for (int i = 0; i < steps; i++) {
        float t_s = i * dt;
        out[i] = stimulus_sine(t_s, amplitude, offset, freq_hz, phase);
    }
    return steps;
}

// 三角波：0 → peak（前半周期）→ 0（后半周期），周期 period 秒。
// T5a 慢扫描协议专用（ss_dual 单测 1 同款：上升沿显著超阈、峰值平台期
// 持续高于 VT−——legacy 实现在平台期 chatter，机制 A 只发一次）。
float stimulus_triangle(float t_s, float period, float peak) {
    if (period <= 0.0f) return 0.0f;
    float phase = fmodf(t_s, period);
    if (phase < 0.0f) phase += period;
    return (phase < period * 0.5f) ? (peak * 2.0f * phase / period)
                                   : (peak * 2.0f * (period - phase) / period);
}

int stimulus_generate_triangle(float period, float peak, float dt, float duration,
                               float *out, size_t out_len) {
    if (!out || out_len == 0 || dt <= 0.0f) return 0;
    int steps = (int)(duration / dt);
    if (steps > (int)out_len) steps = (int)out_len;
    for (int i = 0; i < steps; i++) {
        out[i] = stimulus_triangle(i * dt, period, peak);
    }
    return steps;
}
