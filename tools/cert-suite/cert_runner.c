// tools/cert-suite/cert_runner.c — AICU-Ready 认证测试套件：核心运行器
//
// 核心机制：
//   1. 动态加载被测实现的 .so / .dll（Windows=LoadLibrary / Linux=dlopen）
//   2. 通过 dlsym / GetProcAddress 拿到 specs/aicu_*_interface.h 声明的九个 HAL 函数
//   3. 逐条跑 T1 / T2 / T3 测试项，喂标准刺激波形，检查 spike 行为
//   4. 每条打印 PASS / FAIL，汇总总分
//
// 编译（C99，仅标准库 + 平台动态库头）：
//   Linux : gcc -I specs -ldl  cert_runner.c cert_stimulus.c -lm -o cert-suite
//   Win   : cl  /I specs       cert_runner.c cert_stimulus.c /Fe:cert-suite.exe
//
// 用法：
//   ./cert-suite --impl libss-sim.so
//   ./cert-suite --impl ss-sim.dll --dt 0.001

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#if defined(_WIN32)
#  define WIN32_LEAN_AND_MEAN
#  include <windows.h>
#  define DL_HANDLE  HMODULE
#  define DL_OPEN(p) LoadLibraryA(p)
#  define DL_SYM(h,s) GetProcAddress((h),(s))
#  define DL_CLOSE(h) FreeLibrary((h))
#else
#  include <dlfcn.h>
#  define DL_HANDLE  void *
#  define DL_OPEN(p) dlopen((p), RTLD_NOW)
#  define DL_SYM(h,s) dlsym((h),(s))
#  define DL_CLOSE(h) dlclose((h))
#endif

// specs 宪法接口声明（与 specs/*.h 保持一致，此处直接 include）
#include "aicu_neuron_interface.h"
#include "aicu_synapse_interface.h"

#include "cert_stimulus.h"

// ---- 被测实现的函数指针表 ----

struct hal_funcs {
    // 神经元 HAL
    void  (*aic_hal_init)(const struct aic_neuron_cfg *);
    void  (*aic_hal_feed_input)(float);
    int   (*aic_hal_check_spike)(void);
    void  (*aic_hal_reset)(void);
    float (*aic_hal_read_membrane)(void);

    // 突触 HAL
    void    (*aic_syn_hal_init)(const struct aic_synapse_cfg *);
    void    (*aic_syn_hal_fire)(void);
    int8_t  (*aic_syn_hal_get_weight)(void);
    void    (*aic_syn_hal_set_weight)(int8_t);
};

// ---- 加载 + 解析符号 ----

static int load_hal(const char *impl_path, DL_HANDLE *h_out, struct hal_funcs *f) {
    memset(f, 0, sizeof(*f));
    *h_out = DL_OPEN(impl_path);
    if (!*h_out) {
#if defined(_WIN32)
        fprintf(stderr, "  [错误] LoadLibrary 失败 (%lu)\n", GetLastError());
#else
        fprintf(stderr, "  [错误] dlopen 失败: %s\n", dlerror());
#endif
        return -1;
    }

    // 逐个解析（NULL 说明实现没导出，打印警告但不立即失败——只在被测测试项需要时报错）
    f->aic_hal_init         = (void   (*)(const struct aic_neuron_cfg *)) DL_SYM(*h_out, "aic_hal_init");
    f->aic_hal_feed_input   = (void   (*)(float))                          DL_SYM(*h_out, "aic_hal_feed_input");
    f->aic_hal_check_spike  = (int    (*)(void))                           DL_SYM(*h_out, "aic_hal_check_spike");
    f->aic_hal_reset        = (void   (*)(void))                           DL_SYM(*h_out, "aic_hal_reset");
    f->aic_hal_read_membrane= (float  (*)(void))                           DL_SYM(*h_out, "aic_hal_read_membrane");
    f->aic_syn_hal_init     = (void    (*)(const struct aic_synapse_cfg *))DL_SYM(*h_out, "aic_syn_hal_init");
    f->aic_syn_hal_fire     = (void    (*)(void))                          DL_SYM(*h_out, "aic_syn_hal_fire");
    f->aic_syn_hal_get_weight=(int8_t  (*)(void))                          DL_SYM(*h_out, "aic_syn_hal_get_weight");
    f->aic_syn_hal_set_weight=(void    (*)(int8_t))                        DL_SYM(*h_out, "aic_syn_hal_set_weight");

    // 打印已解析的符号
    int ok = 0;
    #define SHOW(name) if (f->name) { ok++; printf("    ✅ %s\n", #name); } else { printf("    ⚠ %s (未导出)\n", #name); }
    SHOW(aic_hal_init)
    SHOW(aic_hal_feed_input)
    SHOW(aic_hal_check_spike)
    SHOW(aic_hal_reset)
    SHOW(aic_hal_read_membrane)
    SHOW(aic_syn_hal_init)
    SHOW(aic_syn_hal_fire)
    SHOW(aic_syn_hal_get_weight)
    SHOW(aic_syn_hal_set_weight)
    #undef SHOW

    printf("  共 %d / 9 个符号已解析\n", ok);
    return 0;
}

// ---- 测试辅助：记录 spike 时间戳 ----

#define MAX_SPIKES 1024

struct spike_log {
    float ts_s[MAX_SPIKES];
    int   count;
};

static void run_simulation(const struct hal_funcs *f, float dt, int steps,
                           const float *stimulus, struct spike_log *log) {
    log->count = 0;
    for (int i = 0; i < steps; i++) {
        if (f->aic_hal_feed_input) f->aic_hal_feed_input(stimulus[i]);
        if (f->aic_hal_check_spike) {
            if (f->aic_hal_check_spike()) {
                if (log->count < MAX_SPIKES) {
                    log->ts_s[log->count++] = i * dt;
                }
                if (f->aic_hal_reset) f->aic_hal_reset();
            }
        }
    }
}

// ---- T1：Threshold 行为验证 ----

static int t1_threshold(const struct hal_funcs *f, float dt) {
    printf("\n--- T1 Threshold 行为验证 ---\n");

    if (!f->aic_hal_init || !f->aic_hal_feed_input || !f->aic_hal_check_spike || !f->aic_hal_reset) {
        printf("[SKIP] 缺少必要 HAL 符号\n");
        return 0;  // 不计入 pass/fail
    }

    struct aic_neuron_cfg cfg = { .tau = 0.01f, .threshold = 2.0f, .reset_level = 0.0f, .dt = dt };
    f->aic_hal_init(&cfg);

    int passed = 0, total = 2;

    // --- T1a：超阈值阶跃 → 必须 spike ---
    // t0=0.1s 时阶跃从 0V 跳到 2.8V；观测 spike 是否在 t0 之后出现
    {
        float duration = 0.5f;
        int steps = (int)(duration / dt);
        float *stim = (float *)calloc(steps, sizeof(float));
        int n = stimulus_generate_step(0.1f, 0.0f, 2.8f, dt, duration, stim, steps);
        struct spike_log log;
        run_simulation(f, dt, n, stim, &log);
        free(stim);

        // spike 必须出现且在 0.1s 之后
        int found = 0;
        for (int i = 0; i < log.count; i++) {
            if (log.ts_s[i] >= 0.1f && log.ts_s[i] <= 0.1f + 0.1f) {   // 100ms 窗口（5τ）
                float delay_ms = (log.ts_s[i] - 0.1f) * 1000.0f;
                printf("[%s] 超阈值 spike 延迟 %.1f ms (窗口 ≤ %.1f ms)\n",
                       delay_ms <= 50.0f ? "PASS" : "FAIL",
                       delay_ms, 50.0f);
                if (delay_ms <= 50.0f) passed++;
                found = 1;
                break;
            }
        }
        if (!found) {
            printf("[FAIL] 超阈值刺激下未观测到 spike\n");
        }
    }

    // --- T1b：低阈值阶跃 → 不应 spike ---
    {
        float duration = 1.0f;
        int steps = (int)(duration / dt);
        float *stim = (float *)calloc(steps, sizeof(float));
        int n = stimulus_generate_step(0.0f, 0.0f, 1.6f, dt, duration, stim, steps);
        struct spike_log log;
        f->aic_hal_reset();
        run_simulation(f, dt, n, stim, &log);
        free(stim);

        if (log.count == 0) {
            printf("[PASS] 低阈值 (1.6V < 2.0V) 零 spike（跑了 %d 步）\n", n);
            passed++;
        } else {
            printf("[FAIL] 低阈值刺激下出现了 %d 次 spike\n", log.count);
        }
    }

    printf("  → T1 %s (%d/%d)\n", passed == total ? "PASS" : "FAIL", passed, total);
    return passed == total ? 1 : 0;
}

// ---- T2：正弦刺激延迟验证 ----
//
// 判据设计（2026-10-16 修订，替代原「间隔 ≈ 1.0s」判据）：
//   原判据假设 1Hz 正弦每周期只 spike 一次。但标准 LIF 在 spike 后复位到
//   reset_level，只要输入仍高于 threshold 就会以 ≈τ 的时标反复充电再放电，
//   表现为每个周期一段 burst（实测每周期 25 个 spike），原判据必然 FAIL。
//   新判据验证 burst 的三个物理不变量，任何正确的 LIF 实现（含带不应期的
//   变体）均应通过：
//     T2a 周期性  ：每个 1s 周期的 spike 数稳定（极差 ≤ 2）
//     T2b 响应延迟：首个 spike 出现于输入首次越过 threshold 后 ≤ 5τ
//     T2c 阈值因果：spike 只发生于输入高于 threshold 的采样步（±1 步容差）

static int t2_sine_delay(const struct hal_funcs *f, float dt) {
    printf("\n--- T2 正弦刺激延迟验证 ---\n");

    if (!f->aic_hal_init || !f->aic_hal_feed_input || !f->aic_hal_check_spike || !f->aic_hal_reset) {
        printf("[SKIP] 缺少必要 HAL 符号\n");
        return 0;
    }

    struct aic_neuron_cfg cfg = { .tau = 0.01f, .threshold = 2.0f, .reset_level = 0.0f, .dt = dt };
    f->aic_hal_init(&cfg);
    const float tau = cfg.tau;
    const float threshold = cfg.threshold;

    // 正弦波：1Hz，offset=1.65V，amplitude=1.15V → 峰值 2.8V，谷值 0.5V
    // 阈值 2.0V 每周期被扫过两次（上升沿 / 下降沿）
    float amplitude = 1.15f, offset = 1.65f, freq = 1.0f;
    float duration = 5.0f;
    int steps = (int)(duration / dt);
    float *stim = (float *)calloc(steps, sizeof(float));
    int n = stimulus_generate_sine(amplitude, offset, freq, 0.0f, dt, duration, stim, steps);

    struct spike_log log;
    run_simulation(f, dt, n, stim, &log);

    int passed = 0, total = 3;

    if (log.count < 2) {
        printf("[FAIL] spike 太少（只有 %d 个，至少要 2 个做分析）\n", log.count);
        free(stim);
        printf("  → T2 FAIL (0/%d)\n", total);
        return 0;
    }

    // spike 时间戳（秒）→ 刺激采样步索引（四舍五入避免浮点回换算 off-by-one）
    #define TS_TO_IDX(ts) ((int)((ts) / dt + 0.5f))

    // --- T2a：周期性 —— 每 1s 周期的 spike 数应稳定 ---
    {
        int period = (int)(1.0f / dt + 0.5f);   // 每周期的步数
        int counts[8] = {0};
        int n_periods = 0;
        for (int p = 0; p * period < n && p < 8; p++) {
            int lo = p * period;
            int hi = (p + 1) * period < n ? (p + 1) * period : n;
            for (int i = 0; i < log.count; i++) {
                int idx = TS_TO_IDX(log.ts_s[i]);
                if (idx >= lo && idx < hi) counts[p]++;
            }
            n_periods++;
        }
        int cmin = counts[0], cmax = counts[0];
        for (int p = 1; p < n_periods; p++) {
            if (counts[p] < cmin) cmin = counts[p];
            if (counts[p] > cmax) cmax = counts[p];
        }
        if (n_periods >= 2 && cmax - cmin <= 2) {
            printf("[PASS] 周期性稳定：%d 个周期 spike 数 %d~%d（极差 ≤ 2）\n",
                   n_periods, cmin, cmax);
            passed++;
        } else {
            printf("[FAIL] 周期性不稳定：%d 个周期 spike 数 %d~%d（共 %d 个 spike）\n",
                   n_periods, cmin, cmax, log.count);
        }
    }

    // --- T2b：响应延迟 —— 首个 spike 应在输入首次越阈值后 ≤ 5τ 出现 ---
    {
        int cross = -1;
        for (int i = 0; i < n; i++) {
            if (stim[i] > threshold) { cross = i; break; }
        }
        if (cross < 0) {
            printf("[FAIL] 刺激从未超过 threshold（测试配置错误）\n");
        } else {
            float delay = log.ts_s[0] - (float)cross * dt;
            if (delay >= -dt && delay <= 5.0f * tau) {
                printf("[PASS] 首个 spike 延迟 %.1f ms（输入越阈值后 ≤ 5τ = %.0f ms）\n",
                       delay * 1000.0f, 5.0f * tau * 1000.0f);
                passed++;
            } else {
                printf("[FAIL] 首个 spike 延迟 %.1f ms（窗口 [-1dt, 5τ = %.0f ms]）\n",
                       delay * 1000.0f, 5.0f * tau * 1000.0f);
            }
        }
    }

    // --- T2c：阈值因果 —— spike 只发生于输入高于 threshold 的步 ---
    // （±1 步容差：兼容在步内做半步步积分的实现）
    {
        int bad = 0;
        for (int i = 0; i < log.count; i++) {
            int idx = TS_TO_IDX(log.ts_s[i]);
            int above = (idx >= 0 && idx < n && stim[idx] > threshold) ||
                        (idx - 1 >= 0 && idx - 1 < n && stim[idx - 1] > threshold);
            if (!above) bad++;
        }
        if (bad == 0) {
            printf("[PASS] 全部 %d 个 spike 均发生于输入 > threshold 的步（阈值因果成立）\n",
                   log.count);
            passed++;
        } else {
            printf("[FAIL] %d / %d 个 spike 发生于输入 ≤ threshold 时\n", bad, log.count);
        }
    }

    #undef TS_TO_IDX
    free(stim);
    printf("  → T2 %s (%d/%d)\n", passed == total ? "PASS" : "FAIL", passed, total);
    return passed == total ? 1 : 0;
}

// ---- T3：权重钳制 ----

static int t3_weight_clamp(const struct hal_funcs *f) {
    printf("\n--- T3 权重钳制验证 ---\n");

    if (!f->aic_syn_hal_get_weight) {
        printf("[SKIP] 未导出 aic_syn_hal_get_weight\n");
        return 0;
    }

    int passed = 0, total = 4;

    // --- T3a：set_weight(+10) → 读回 +7 ---
    if (f->aic_syn_hal_set_weight) {
        f->aic_syn_hal_set_weight(10);
        int8_t w = f->aic_syn_hal_get_weight();
        if (w == 7) { printf("[PASS] set_weight(+10) → get_weight() = +7\n"); passed++; }
        else        { printf("[FAIL] set_weight(+10) → get_weight() = %d\n", w); }
    } else {
        // 没有 set_weight，跳过该项
        printf("[SKIP] aic_syn_hal_set_weight 未导出，跳过超正值钳制\n");
        total--;
    }

    // --- T3b：set_weight(-10) → 读回 -7 ---
    if (f->aic_syn_hal_set_weight) {
        f->aic_syn_hal_set_weight(-10);
        int8_t w = f->aic_syn_hal_get_weight();
        if (w == -7) { printf("[PASS] set_weight(-10) → get_weight() = -7\n"); passed++; }
        else         { printf("[FAIL] set_weight(-10) → get_weight() = %d\n", w); }
    } else {
        total--;
    }

    // --- T3c：init 时传入超范围 ---
    if (f->aic_syn_hal_init) {
        struct aic_synapse_cfg scfg = { .weight = 20, .unit_current = 1.0f };
        f->aic_syn_hal_init(&scfg);
        int8_t w = f->aic_syn_hal_get_weight();
        if (w == 7) { printf("[PASS] init(+20) → get_weight() = +7\n"); passed++; }
        else        { printf("[FAIL] init(+20) → get_weight() = %d\n", w); }

        scfg.weight = -20;
        f->aic_syn_hal_init(&scfg);
        w = f->aic_syn_hal_get_weight();
        if (w == -7) { printf("[PASS] init(-20) → get_weight() = -7\n"); passed++; }
        else         { printf("[FAIL] init(-20) → get_weight() = %d\n", w); }
    } else {
        total -= 2;
    }

    printf("  → T3 %s (%d/%d)\n", passed == total ? "PASS" : "FAIL", passed, total);
    return (total > 0 && passed == total) ? 1 : 0;
}

// ---- T4：参数合法性验证 ----
//
// 覆盖宪法接口的边界条件：
//   T4a 权重边界值扩展（比 T3 更细的 weight 边界）
//   T4b tau / dt 回落默认（tau<=0 或 dt<=0 不应崩溃，行为应正常）
//   T4c threshold < reset_level（反常配置下的 spike 行为）

static int t4_param_validation(const struct hal_funcs *f, float dt) {
    printf("\n--- T4 参数合法性验证 ---\n");

    int passed = 0, total = 0;

    // ====== T4a：权重边界值扩展 ======
    if (f->aic_syn_hal_get_weight && f->aic_syn_hal_set_weight) {
        total += 6;

        // +7 应保持 +7（合法值）
        f->aic_syn_hal_set_weight(7);
        int8_t w = f->aic_syn_hal_get_weight();
        if (w == 7) { printf("[PASS] set_weight(+7) → get_weight() = +7\n"); passed++; }
        else        { printf("[FAIL] set_weight(+7) → get_weight() = %d\n", w); }

        // -7 应保持 -7（合法值）
        f->aic_syn_hal_set_weight(-7);
        w = f->aic_syn_hal_get_weight();
        if (w == -7) { printf("[PASS] set_weight(-7) → get_weight() = -7\n"); passed++; }
        else         { printf("[FAIL] set_weight(-7) → get_weight() = %d\n", w); }

        // +8 应钳到 +7（刚超边界）
        f->aic_syn_hal_set_weight(8);
        w = f->aic_syn_hal_get_weight();
        if (w == 7) { printf("[PASS] set_weight(+8) → get_weight() = +7\n"); passed++; }
        else        { printf("[FAIL] set_weight(+8) → get_weight() = %d\n", w); }

        // -8 应钳到 -7（刚超边界）
        f->aic_syn_hal_set_weight(-8);
        w = f->aic_syn_hal_get_weight();
        if (w == -7) { printf("[PASS] set_weight(-8) → get_weight() = -7\n"); passed++; }
        else         { printf("[FAIL] set_weight(-8) → get_weight() = %d\n", w); }

        // +127（char 最大值）应钳到 +7
        f->aic_syn_hal_set_weight(127);
        w = f->aic_syn_hal_get_weight();
        if (w == 7) { printf("[PASS] set_weight(+127) → get_weight() = +7\n"); passed++; }
        else        { printf("[FAIL] set_weight(+127) → get_weight() = %d\n", w); }

        // -128（char 最小值）应钳到 -7
        f->aic_syn_hal_set_weight(-128);
        w = f->aic_syn_hal_get_weight();
        if (w == -7) { printf("[PASS] set_weight(-128) → get_weight() = -7\n"); passed++; }
        else         { printf("[FAIL] set_weight(-128) → get_weight() = %d\n", w); }
    } else {
        printf("[SKIP] 缺少 aic_syn_hal_set_weight / aic_syn_hal_get_weight，跳过 T4a\n");
    }

    // ====== T4b：tau / dt 回落默认 ======
    if (f->aic_hal_init && f->aic_hal_feed_input && f->aic_hal_check_spike && f->aic_hal_reset) {
        total += 3;

        // tau = -1.0f → HAL 不应崩溃，feed_input + check_spike 应正常返回
        {
            struct aic_neuron_cfg cfg = { .tau = -1.0f, .threshold = 2.0f, .reset_level = 0.0f, .dt = dt };
            f->aic_hal_init(&cfg);
            // 喂一个低于阈值的输入（0V），跑 500 步 → spike 应始终为 0（tau 回落后行为正常）
            int crash = 0, got_spike = 0;
            for (int i = 0; i < 500; i++) {
                f->aic_hal_feed_input(0.0f);
                if (f->aic_hal_check_spike()) { got_spike = 1; f->aic_hal_reset(); }
            }
            // tau 回落正常的话，0V 不会 spike；如果崩溃了我们也到不了这里
            if (!crash && !got_spike) {
                printf("[PASS] tau=-1.0f 不崩溃 + 无异常 spike（tau 回落默认）\n"); passed++;
            } else {
                printf("[FAIL] tau=-1.0f：crash=%d, spike=%d\n", crash, got_spike);
            }
        }

        // tau = 0.0f → 同上
        {
            struct aic_neuron_cfg cfg = { .tau = 0.0f, .threshold = 2.0f, .reset_level = 0.0f, .dt = dt };
            f->aic_hal_init(&cfg);
            int crash = 0, got_spike = 0;
            for (int i = 0; i < 500; i++) {
                f->aic_hal_feed_input(0.0f);
                if (f->aic_hal_check_spike()) { got_spike = 1; f->aic_hal_reset(); }
            }
            if (!crash && !got_spike) {
                printf("[PASS] tau=0.0f 不崩溃 + 无异常 spike（tau 回落默认）\n"); passed++;
            } else {
                printf("[FAIL] tau=0.0f：crash=%d, spike=%d\n", crash, got_spike);
            }
        }

        // dt = -0.001f → HAL 不应崩溃，feed_input + check_spike 正常
        {
            struct aic_neuron_cfg cfg = { .tau = 0.01f, .threshold = 2.0f, .reset_level = 0.0f, .dt = -0.001f };
            f->aic_hal_init(&cfg);
            int crash = 0, got_spike = 0;
            for (int i = 0; i < 500; i++) {
                f->aic_hal_feed_input(0.0f);
                if (f->aic_hal_check_spike()) { got_spike = 1; f->aic_hal_reset(); }
            }
            if (!crash && !got_spike) {
                printf("[PASS] dt=-0.001f 不崩溃 + 无异常 spike（dt 回落默认）\n"); passed++;
            } else {
                printf("[FAIL] dt=-0.001f：crash=%d, spike=%d\n", crash, got_spike);
            }
        }
    } else {
        printf("[SKIP] 缺少 aic_hal_* 符号，跳过 T4b\n");
    }

    // ====== T4c：threshold < reset_level → 立即 spike ======
    if (f->aic_hal_init && f->aic_hal_feed_input && f->aic_hal_check_spike && f->aic_hal_reset) {
        total += 1;
        // threshold=0.5V < reset_level=1.5V → 初始 membrane=1.5V 已高于 threshold → 应立即 spike
        {
            struct aic_neuron_cfg cfg = { .tau = 0.01f, .threshold = 0.5f, .reset_level = 1.5f, .dt = dt };
            f->aic_hal_init(&cfg);
            f->aic_hal_feed_input(0.0f);  // 输入 0V
            int spiked = f->aic_hal_check_spike();
            if (spiked) {
                printf("[PASS] threshold(0.5V) < reset_level(1.5V) → 立即 spike（membrane 初始值已超阈值）\n"); passed++;
            } else {
                printf("[FAIL] threshold(0.5V) < reset_level(1.5V) → 未 spike\n");
            }
        }
    } else {
        printf("[SKIP] 缺少 aic_hal_* 符号，跳过 T4c\n");
    }

    printf("  → T4 %s (%d/%d)\n", (total > 0 && passed == total) ? "PASS" : "FAIL", passed, total);
    return (total > 0 && passed == total) ? 1 : 0;
}

// ---- 主程序 ----

static void print_help(void) {
    printf("用法: cert-suite --impl <path.so|path.dll> [--dt 0.001]\n");
    printf("  --impl <path>   被测 HAL 动态库路径\n");
    printf("  --dt <秒>       仿真步长（缺省 0.001）\n");
    printf("  -h, --help      显示帮助\n");
}

int main(int argc, char **argv) {
    const char *impl_path = NULL;
    float dt = 0.001f;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--impl") == 0 && i + 1 < argc) {
            impl_path = argv[++i];
        } else if (strcmp(argv[i], "--dt") == 0 && i + 1 < argc) {
            dt = (float)atof(argv[++i]);
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            print_help(); return 0;
        } else {
            fprintf(stderr, "未知参数: %s\n", argv[i]);
            print_help(); return 1;
        }
    }

    if (!impl_path) {
        fprintf(stderr, "缺少 --impl 参数\n");
        print_help(); return 1;
    }

    printf("===== AICU-Ready Cert Suite v0.2 =====\n");
    printf("加载被测实现: %s\n", impl_path);

    DL_HANDLE h;
    struct hal_funcs f;
    if (load_hal(impl_path, &h, &f) != 0) {
        return 2;
    }

    int pass = 0, run = 0;

    int r1 = t1_threshold(&f, dt);   if (r1 >= 0) { run++; if (r1) pass++; }
    int r2 = t2_sine_delay(&f, dt);  if (r2 >= 0) { run++; if (r2) pass++; }
    int r3 = t3_weight_clamp(&f);    if (r3 >= 0) { run++; if (r3) pass++; }
    int r4 = t4_param_validation(&f, dt); if (r4 >= 0) { run++; if (r4) pass++; }

    printf("\n===== 汇总 =====\n");
    if (run == 0) {
        printf("所有测试项均因缺少必要 HAL 而跳过\n");
    } else {
        printf("通过: %d / %d  %s\n", pass, run, pass == run ? "✅ AICU-Ready" : "❌ 未达标");
    }

    DL_CLOSE(h);
    return (pass == run && run > 0) ? 0 : 1;
}
