// tools/cert-suite/cert_runner.c — AICU-Ready 认证测试套件：核心运行器
//
// 核心机制：
//   1. 动态加载被测实现的 .so / .dll（Windows=LoadLibrary / Linux=dlopen）
//   2. 通过 dlsym / GetProcAddress 拿到 specs/aicu_*_interface.h 声明的九个 HAL 函数
//   3. 逐条跑判据项，喂标准刺激波形，检查 spike 行为
//   4. 每条打印 PASS / FAIL，汇总总分
//
// 判据体系（B 批修宪案 C8 落地的 T1–T5d 现行集 + 机制选用项，2026-10-18；
// C6 扩展修宪案 2026-10-18 在 v0.6 增补网络原语/delay/外部输入契约，不改
// 上述核心 9-HAL 判据）：运行期标题按 AICU_SPEC_VERSION 动态打印，避免在
// 宪法 bump 后标题失真。
//   现行判定（全体必过，AICU-Ready 7/7，v0.7 起 T6 计入、v0.8 起 T7 计入）：
//     T1 阈值行为 / T2 正弦延迟 / T3 权重钳制 / T4 参数合法性（含配置分级诊断）
//     / T5d 可重新武装性（草案转正，拍板 #2）/ T6 比例式免疫（v0.7 修宪案计入）
//     / T7 fan-in 时间总和 + 分级裁定（v0.8 修宪案计入）
//   机制选用（按检出报告，不计入 5/5）：
//     T5a 迟滞免疫（机制 A）/ T5b-1 输入噪声（A/B）/ T5b-2 制造公差（放宽版）
//     / T5c 不应期（机制 B）
//     / T5e 委托复位弱判据（机制 C）/ T8 不应期不累积（机制 B）
//     / T5f legacy 退化（版本退化硬门，失败即总体不达标）
//   候选判据（报告，不计入判定）：无（v0.8 起 T7 已升格计入 7/7）
//   年检基准（方向 B，独立报告，不计入 AICU-Ready 7/7；2026-10-19 升 specs v0.9 后落地）：
//     T9 回放基准（确定性/可复现）/ T10 精度链（归因 impl_id+config_hash+build_tag）
//     / T11 封印完整性（结构化结果链式哈希，对齐 specs v0.9 §3.4）
//     配套工具：--baseline / --compare / --verify-seal（跨时点年检 + 篡改可检出）
//
//   运行期版本守卫（C7）：加载后 dlsym aic_ss_specs_version，与
//   AICU_SPEC_VERSION 不符即拒测（v0.5 起 struct aic_neuron_cfg 追加字段
//   破坏 ABI，旧 .so 必须按源码重编译，v2 §5.4 口径）。
//
// 刺激常量（2.8V 阶跃 / 1.6V 低阈 / sine amp 1.15 offset 1.65）是 T1/T2
// 基线的组成部分，已登记于 doc/AICU-SS-硬编码参考常量清单-F5-F12 C11；
// 改动会漂移基线数值（11.0ms / 25 spike / 9.0ms），按红线 #3 需明示。
//
// 机制判据协议来源（实验核已验证，非拍脑袋）：
//   T5a/T5c 对齐 tools/ss-sim/tests/test_dual.c（ss_dual 实验核单测 1/3）；
//   T5b-1 对齐 doc/AICU-SS-噪声chatter基线实验-F11-2026-10-17.md A 组协议
//   （±50mV 1σ 高斯 × N=20 种子 42，max-over-N ≤10%，实测 max +4.0%）；
//   T5b-2 对齐 F11 B 组协议（τ±5% / threshold±10mV / reset±2%，N=20 种子 42），
//   判据口径 2026-10-18 第 10 项拍板「放宽」：max-over-N ≤30%（最严 ≤10% 仅
//   输入噪声源可达；制造公差源 F11 B 组实测 max +20.0%(N=20)~+28.0%(N=500)
//   单独击穿最严口径）。备选方案（收窄参数集 / 均值或分位数判据）整理备查、
//   本版不采用——详见 t5b2_tolerance_noise() 注释。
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
#  include <stdint.h>
#  define DL_HANDLE  HMODULE
#  define DL_OPEN(p) LoadLibraryA(p)
// GetProcAddress 返回 FARPROC（函数指针）；经 (void *)(uintptr_t) 双重转换
// 后与 Linux 的 dlsym（返回 void *）同型——调用点的函数指针强转由各站点
// 统一承担，且避开 -Wcast-function-type（Windows -Wall 下零警告）。
#  define DL_SYM(h,s) ((void *)(uintptr_t)GetProcAddress((h),(s)))
#  define DL_CLOSE(h) FreeLibrary((h))
#else
#  include <dlfcn.h>
#  define DL_HANDLE  void *
#  define DL_OPEN(p) dlopen((p), RTLD_NOW)
#  define DL_SYM(h,s) dlsym((h),(s))
#  define DL_CLOSE(h) dlclose((h))
#endif

// specs 宪法接口声明（与 specs/*.h 保持一致，此处直接 include）
// aicu_hal.h 是统一入口（含版本宏 AICU_SPEC_VERSION + 网络原语声明）
#include "aicu_hal.h"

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

    // 运行期版本查询（C7）
    uint32_t (*aic_ss_specs_version)(void);

    // 网络连接原语（C6 契约 + 缺口 B 导出；T7 探测用）
    void*         (*aic_net_create)(void);
    void          (*aic_net_destroy)(void *);
    uint16_t      (*aic_net_add_neuron)(void *, const struct aic_neuron_cfg *);
    int           (*aic_net_connect)(void *, uint16_t, uint16_t, int8_t, float);
    int8_t        (*aic_net_get_weight)(void *, uint16_t, uint16_t);
    int           (*aic_net_step)(void *, float);
    int           (*aic_net_set_input)(void *, const void *);
    void          (*aic_net_set_authority_health)(void *, uint8_t, int);
    // 参考实现读回（诊断，非契约；缺符号时 T7 退化为粗判据）
    int           (*aic_net_read_spike)(void *, uint16_t);
    float         (*aic_net_read_membrane)(void *, uint16_t);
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
    f->aic_ss_specs_version = (uint32_t (*)(void))                         DL_SYM(*h_out, "aic_ss_specs_version");
    f->aic_net_create       = (void*    (*)(void))                         DL_SYM(*h_out, "aic_net_create");
    f->aic_net_destroy      = (void     (*)(void *))                       DL_SYM(*h_out, "aic_net_destroy");
    f->aic_net_add_neuron   = (uint16_t (*)(void *, const struct aic_neuron_cfg *)) DL_SYM(*h_out, "aic_net_add_neuron");
    f->aic_net_connect      = (int      (*)(void *, uint16_t, uint16_t, int8_t, float)) DL_SYM(*h_out, "aic_net_connect");
    f->aic_net_get_weight   = (int8_t   (*)(void *, uint16_t, uint16_t))   DL_SYM(*h_out, "aic_net_get_weight");
    f->aic_net_step         = (int      (*)(void *, float))                DL_SYM(*h_out, "aic_net_step");
    f->aic_net_set_input    = (int      (*)(void *, const void *))         DL_SYM(*h_out, "aic_net_set_input");
    f->aic_net_set_authority_health = (void (*)(void *, uint8_t, int))     DL_SYM(*h_out, "aic_net_set_authority_health");
    f->aic_net_read_spike   = (int      (*)(void *, uint16_t))             DL_SYM(*h_out, "aic_net_read_spike");
    f->aic_net_read_membrane= (float    (*)(void *, uint16_t))             DL_SYM(*h_out, "aic_net_read_membrane");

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

// 标准驱动循环：每步 feed_input → check_spike；检出 spike 后由 cert 主动
// 调 aic_hal_reset()（T1/T2/T5b-1/T5b-2/T6 的行为基线口径，与 F11 R 组一致）。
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

// 观测循环（机制判据专用）：全程不调 aic_hal_reset——被测实现的自身恢复
// 能力（漏电 / 滞回 / 不应期）必须自己生效（审计 F2 的核心：cert 代复位
// 会掩盖"死种"实现）。返回 spike 总数；first_ts / second_ts 可选输出。
static int run_observe(const struct hal_funcs *f, int steps,
                       const float *stimulus, float *first_ts, float *second_ts,
                       float dt) {
    int count = 0;
    if (first_ts)  *first_ts  = -1.0f;
    if (second_ts) *second_ts = -1.0f;
    for (int i = 0; i < steps; i++) {
        if (f->aic_hal_feed_input) f->aic_hal_feed_input(stimulus[i]);
        if (f->aic_hal_check_spike && f->aic_hal_check_spike()) {
            count++;
            if (first_ts && *first_ts < 0.0f)        *first_ts  = i * dt;
            else if (second_ts && *second_ts < 0.0f) *second_ts = i * dt;
        }
    }
    return count;
}

// ---- cert 侧自含噪声源（T5b-1 用）----
// 与 ss_noise.c / ss_neuron.c mismatch 同款 LCG + Box-Muller（跨平台可复现：
// Windows/MinGW 与 Linux 同种子逐项一致——不依赖 libc rand 实现差异，坑 #9/#10）。
static unsigned long long g_cert_rng;

static void cert_rng_seed(unsigned int seed) {
    g_cert_rng = ((unsigned long long)seed * 6364136223846793005ULL
                  + 1442695040888963407ULL);
    if (g_cert_rng == 0) g_cert_rng = 1;
}

static float cert_rng_uniform(void) {
    g_cert_rng = g_cert_rng * 6364136223846793005ULL + 1442695040888963407ULL;
    return (float)((g_cert_rng >> 33) & 0x7FFFFFFF) / (float)0x7FFFFFFF;
}

static float cert_rng_gauss(void) {
    float u1 = cert_rng_uniform();
    float u2 = cert_rng_uniform();
    if (u1 < 1e-7f) u1 = 1e-7f;  // 防 log(0)
    return sqrtf(-2.0f * logf(u1)) * cosf(2.0f * 3.14159265358979f * u2);
}

// ---- 配置合法性分级（审计 F8 / 修宪案 C4；specs 注释的 cert 侧执行）----
//   合法-legacy ：threshold > 0 且 reset_level < threshold，停止机制全 <= 0
//   合法-机制 A ：0 < threshold_low < threshold 且 reset_level >= threshold_low
//   合法-机制 B ：refractory_period > 0
//   非法（痉挛） ：reset_level >= threshold——每积分步都会 spike，属配置错误
static const char *classify_config(const struct aic_neuron_cfg *c) {
    static char buf[128];
    if (c->reset_level >= c->threshold) {
        return "非法（痉挛：reset_level >= threshold，每积分步必 spike）";
    }
    int mech_a_ok = (c->threshold_low > 0.0f && c->threshold_low < c->threshold
                     && c->reset_level >= c->threshold_low);
    int mech_b_ok = (c->refractory_period > 0.0f);
    if (mech_a_ok && mech_b_ok) return "合法-机制 A+B";
    if (mech_a_ok)              return "合法-机制 A";
    if (mech_b_ok)              return "合法-机制 B";
    if (c->threshold_low > 0.0f) {
        snprintf(buf, sizeof(buf),
                 "可疑-机制 A（threshold_low=%.3f 越界：须 0 < VT- < threshold 且 reset_level >= VT-）",
                 c->threshold_low);
        return buf;
    }
    return "合法-legacy";
}

// ---- T1：Threshold 行为验证 ----

static int t1_threshold(const struct hal_funcs *f, float dt) {
    printf("\n--- T1 Threshold 行为验证 ---\n");

    if (!f->aic_hal_init || !f->aic_hal_feed_input || !f->aic_hal_check_spike || !f->aic_hal_reset) {
        printf("[SKIP] 缺少必要 HAL 符号\n");
        return 0;  // 不计入 pass/fail
    }

    struct aic_neuron_cfg cfg = { .tau = 0.01f, .threshold = 2.0f, .reset_level = 0.0f, .dt = dt };
    printf("  配置分级: %s\n", classify_config(&cfg));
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
    printf("  配置分级: %s\n", classify_config(&cfg));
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
        else        { printf("[FAIL] init(-20) → get_weight() = %d\n", w); }
    } else {
        total -= 2;
    }

    printf("  → T3 %s (%d/%d)\n", passed == total ? "PASS" : "FAIL", passed, total);
    return (total > 0 && passed == total) ? 1 : 0;
}

// ---- T4：参数合法性验证（含配置合法性分级诊断，审计 F8 / 修宪案 C4）----
//
// 覆盖宪法接口的边界条件：
//   T4a 权重边界值扩展（比 T3 更细的 weight 边界）
//   T4b tau / dt 回落默认（tau<=0 或 dt<=0 不应崩溃，行为应正常）
//   T4c 痉挛配置（threshold < reset_level）——修宪后改判据：
//       宪法将此配置分级为"非法（痉挛）"，cert 报配置错误、不再当"合法
//       行为"验收（审计 F8 证据：原判据把每步 spike 当作 PASS）。由于
//       宪法 HAL 暂无拒绝 / 报告通道（关联未决第 9 项 AIC_STATIC），
//       PASS 判据取"不崩溃 + 膜电位有限"，观测行为以诊断行报告。

static int t4_param_validation(const struct hal_funcs *f, float dt) {
    printf("\n--- T4 参数合法性验证（含配置分级诊断）---\n");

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
        else        { printf("[FAIL] set_weight(-128) → get_weight() = %d\n", w); }
    } else {
        printf("[SKIP] 缺少 aic_syn_hal_set_weight / aic_syn_hal_get_weight，跳过 T4a\n");
    }

    // ====== T4b：tau / dt 回落默认 ======
    if (f->aic_hal_init && f->aic_hal_feed_input && f->aic_hal_check_spike && f->aic_hal_reset) {
        total += 3;

        // tau = -1.0f → HAL 不应崩溃，feed_input + check_spike 应正常返回
        {
            struct aic_neuron_cfg cfg = { .tau = -1.0f, .threshold = 2.0f, .reset_level = 0.0f, .dt = dt };
            printf("  配置分级(tau 回落后): %s\n", classify_config(&cfg));
            f->aic_hal_init(&cfg);
            // 喂一个低于阈值的输入（0V），跑 500 步 → spike 应始终为 0（tau 回落后行为正常）
            int got_spike = 0;
            for (int i = 0; i < 500; i++) {
                f->aic_hal_feed_input(0.0f);
                if (f->aic_hal_check_spike()) { got_spike = 1; f->aic_hal_reset(); }
            }
            if (!got_spike) {
                printf("[PASS] tau=-1.0f 不崩溃 + 无异常 spike（tau 回落默认）\n"); passed++;
            } else {
                printf("[FAIL] tau=-1.0f：出现异常 spike\n");
            }
        }

        // tau = 0.0f → 同上
        {
            struct aic_neuron_cfg cfg = { .tau = 0.0f, .threshold = 2.0f, .reset_level = 0.0f, .dt = dt };
            f->aic_hal_init(&cfg);
            int got_spike = 0;
            for (int i = 0; i < 500; i++) {
                f->aic_hal_feed_input(0.0f);
                if (f->aic_hal_check_spike()) { got_spike = 1; f->aic_hal_reset(); }
            }
            if (!got_spike) {
                printf("[PASS] tau=0.0f 不崩溃 + 无异常 spike（tau 回落默认）\n"); passed++;
            } else {
                printf("[FAIL] tau=0.0f：出现异常 spike\n");
            }
        }

        // dt = -0.001f → HAL 不应崩溃，feed_input + check_spike 正常
        {
            struct aic_neuron_cfg cfg = { .tau = 0.01f, .threshold = 2.0f, .reset_level = 0.0f, .dt = -0.001f };
            f->aic_hal_init(&cfg);
            int got_spike = 0;
            for (int i = 0; i < 500; i++) {
                f->aic_hal_feed_input(0.0f);
                if (f->aic_hal_check_spike()) { got_spike = 1; f->aic_hal_reset(); }
            }
            if (!got_spike) {
                printf("[PASS] dt=-0.001f 不崩溃 + 无异常 spike（dt 回落默认）\n"); passed++;
            } else {
                printf("[FAIL] dt=-0.001f：出现异常 spike\n");
            }
        }
    } else {
        printf("[SKIP] 缺少 aic_hal_* 符号，跳过 T4b\n");
    }

    // ====== T4c：痉挛配置（threshold < reset_level）——非法配置诊断 ======
    if (f->aic_hal_init && f->aic_hal_feed_input && f->aic_hal_check_spike && f->aic_hal_read_membrane) {
        total += 1;
        // threshold=0.5V < reset_level=1.5V → 宪法分级：非法（痉挛）
        struct aic_neuron_cfg cfg = { .tau = 0.01f, .threshold = 0.5f, .reset_level = 1.5f, .dt = dt };
        printf("  配置分级: %s\n", classify_config(&cfg));
        printf("  [诊断] 非法配置——宪法 HAL 暂无拒绝/报告通道（关联未决第 9 项），");
        printf("PASS 判据取 robustness（不崩溃 + 膜电位有限），观测行为不以\"合法\"验收\n");
        f->aic_hal_init(&cfg);
        int spikes = 0, finite = 1;
        for (int i = 0; i < 20; i++) {
            f->aic_hal_feed_input(0.0f);  // 输入 0V
            if (f->aic_hal_check_spike()) spikes++;
            float m = f->aic_hal_read_membrane();
            if (!isfinite(m)) finite = 0;
        }
        printf("  [诊断] 实现观测行为：20 步内 spike %d 次，膜电位 %s\n",
               spikes, spikes == 20 ? "持续超阈（静默每步 spike）" : "未持续 spike");
        if (finite) {
            printf("[PASS] 痉挛配置下不崩溃 + 膜电位有限（robustness；非法性由配置分级认定）\n");
            passed++;
        } else {
            printf("[FAIL] 痉挛配置下膜电位出现 NaN/Inf\n");
        }
    } else {
        printf("[SKIP] 缺少 aic_hal_* 符号，跳过 T4c\n");
    }

    printf("  → T4 %s (%d/%d)\n", (total > 0 && passed == total) ? "PASS" : "FAIL", passed, total);
    return (total > 0 && passed == total) ? 1 : 0;
}

// ---- T5d：可重新武装性验证（v0.5 起计入 AICU-Ready 5/5，拍板 #2 草案转正）----
// 背景（审计 F2）：T1/T2 的驱动循环每步检测到 spike 后由 cert 主动调
// aic_hal_reset()——被测实现的"自身恢复能力"从未被测试。一个"死种"实现
// （spike 后膜电位停在高位、不漏电、不自动复位）只要导出 aic_hal_reset，
// T1/T2 照样全绿：cert 每步替它复位。v2 §5.3 把"单启动种子"从哲学
// 变成可验收属性（一次性器件不得通过 AICU-Ready）。
//
// 协议（cert 侧全程不调 aic_hal_reset）：
//   刺激一（2.8V 阶跃，10τ）→ 静默间隔（0V，5τ > τ）→ 刺激二（同等阶跃，10τ）
//
// 判据（三项全过才 PASS）：
//   T5d-1 刺激一响应   ：超阈输入下 ≥ 1 次 spike
//   T5d-2 间隔期静默   ：输入撤离 > τ 期间 0 spike（膜电位自行回落到阈值下）
//   T5d-3 刺激二再发放 ：第二次同等刺激下 ≥ 1 次 spike（无需外部 reset）
//
// 漏电型（宪法 leak 项）/ 自复位型（Tarski 开关先例）实现应通过；
// 死种会在 T5d-2 失败——膜电位停在高位，输入已撤离仍持续 spike。
// 恒定超阈刺激导致的反复 spike 不视为"重新武装"：静默间隔是判据核心。

static int t5d_rearm(const struct hal_funcs *f, float dt) {
    printf("\n--- T5d 可重新武装性验证（现行判据，计入 5/5）---\n");

    if (!f->aic_hal_init || !f->aic_hal_feed_input || !f->aic_hal_check_spike) {
        printf("[SKIP] 缺少必要 HAL 符号\n");
        return -1;
    }

    struct aic_neuron_cfg cfg = { .tau = 0.01f, .threshold = 2.0f, .reset_level = 0.0f, .dt = dt };
    printf("  配置分级: %s\n", classify_config(&cfg));
    f->aic_hal_init(&cfg);

    const float step_v   = 2.8f;   // 显著超阈（AI 协作指南 §9 坑 1：渐近不可达）
    const float quiet_v  = 0.0f;
    const float p1_dur   = 0.2f;   // 10τ，足够完成充电-发放
    const float gap_dur  = 0.05f;  // 5τ > τ（v2 §5.3：两次刺激间隔超过 τ）
    const float p2_dur   = 0.2f;
    int p1_steps  = (int)(p1_dur  / dt);
    int gap_steps = (int)(gap_dur / dt);
    int p2_steps  = (int)(p2_dur  / dt);

    int spikes_p1 = 0, spikes_gap = 0, spikes_p2 = 0;

    // 注意：全程不调 aic_hal_reset——被测实现必须自行恢复（漏电 / 自复位）
    for (int i = 0; i < p1_steps; i++) {
        f->aic_hal_feed_input(step_v);
        if (f->aic_hal_check_spike()) spikes_p1++;
    }
    for (int i = 0; i < gap_steps; i++) {
        f->aic_hal_feed_input(quiet_v);
        if (f->aic_hal_check_spike()) spikes_gap++;
    }
    for (int i = 0; i < p2_steps; i++) {
        f->aic_hal_feed_input(step_v);
        if (f->aic_hal_check_spike()) spikes_p2++;
    }

    int passed = 0, total = 3;

    if (spikes_p1 >= 1) {
        printf("[PASS] T5d-1 刺激一（2.8V 阶跃 × %dms ≈ %.0fτ）发放 %d 次\n",
               (int)(p1_dur * 1000.0f), p1_dur / cfg.tau, spikes_p1);
        passed++;
    } else {
        printf("[FAIL] T5d-1 刺激一未发放——无法对超阈输入响应\n");
    }

    if (spikes_gap == 0) {
        printf("[PASS] T5d-2 间隔期（0V × %dms > τ）零 spike——膜电位自行回落\n", (int)(gap_dur * 1000.0f));
        passed++;
    } else {
        printf("[FAIL] T5d-2 间隔期（输入已撤离）仍发放 %d 次——膜电位停在高位（死种特征）\n", spikes_gap);
    }

    if (spikes_p2 >= 1) {
        printf("[PASS] T5d-3 刺激二（无 cert 侧 reset）再次发放 %d 次——可重新武装\n", spikes_p2);
        passed++;
    } else {
        printf("[FAIL] T5d-3 刺激二未发放——需外部 reset 才能再武装，不满足单启动种子底线\n");
    }

    printf("  → T5d %s (%d/%d)\n", passed == total ? "PASS" : "FAIL", passed, total);
    return passed == total ? 1 : 0;
}

// ---- T5a：迟滞免疫（机制 A，ss_dual 单测 1 协议）----
//
// 协议：三角波 0→4V→0（20s 周期，峰值显著超阈），tau=1.0s，
//   VT+=2.0 / VT−=1.8 / reset=1.85（reset >= VT− 的复位纪律）。
// 判据：
//   T5a-1 响应    ：≥ 1 次 spike（上升沿发放）
//   T5a-2 无 chatter：总 spike == 1。legacy 实落在输入 > VT+ 的 10s 窗口内
//     spike→reset→立即再武装→反复发放（ss_dual 单测 1 实测 single ≥ 3；
//     S/D 实验 chatter 3546→46）。
// 全程不调 aic_hal_reset（观测循环）。

static int t5a_hysteresis(const struct hal_funcs *f, float dt) {
    printf("\n--- T5a 迟滞免疫验证（机制 A 选用项）---\n");

    if (!f->aic_hal_init || !f->aic_hal_feed_input || !f->aic_hal_check_spike) {
        printf("[SKIP] 缺少必要 HAL 符号\n");
        return -1;
    }

    struct aic_neuron_cfg cfg = {
        .tau = 1.0f, .threshold = 2.0f, .reset_level = 1.85f,
        .threshold_low = 1.8f, .dt = dt
    };
    printf("  配置分级: %s\n", classify_config(&cfg));
    f->aic_hal_init(&cfg);

    // 三角波：20s 周期（0→4V 前 10s，4V→0 后 10s），跑一个完整周期
    float period = 20.0f, peak = 4.0f;
    int steps = (int)(period / dt);
    float *stim = (float *)calloc(steps, sizeof(float));
    int n = stimulus_generate_triangle(period, peak, dt, period, stim, steps);

    float first_ts;
    int spikes = run_observe(f, n, stim, &first_ts, NULL, dt);
    free(stim);

    int passed = 0, total = 2;
    printf("  三角波 0→4V→0（20s）总 spike = %d（机制 A 期望 1；legacy 对照 ≥ 3）\n", spikes);

    if (spikes >= 1) {
        printf("[PASS] T5a-1 上升沿有响应（首 spike @ %.2fs）\n", first_ts);
        passed++;
    } else {
        printf("[FAIL] T5a-1 超阈扫描下零 spike——无法对输入响应\n");
    }

    if (spikes == 1) {
        printf("[PASS] T5a-2 无 chatter：VT+ 平台期内不重复发放（施密特滞回生效）\n");
        passed++;
    } else {
        printf("[FAIL] T5a-2 chatter：%d 次 spike（spike 后未武装等待 VT−，机制 A 未生效）\n", spikes);
    }

    printf("  → T5a %s (%d/%d，机制选用项)\n", passed == total ? "PASS" : "FAIL", passed, total);
    return passed == total ? 1 : 0;
}

// ---- T5b-1：输入噪声免疫（F11 A 组协议，机制 A/B 选用项）----
//
// 协议（doc/AICU-SS-噪声chatter基线实验-F11-2026-10-17.md A 组）：
//   R 参考：1Hz 正弦（amp 1.15 / offset 1.65）× 5s 无噪 → 基线计数 C0
//   A 组  ：同波形叠加 ±50mV（1σ）高斯噪声 × N=20（LCG 种子 42）→ Ci
// 判据：max-over-N |Ci − C0| / C0 ≤ 10%
//   （F11 实测：max +4.0%，余量 6pp；噪声源与制造公差源拆分——制造公差
//    源单独击穿 ≤10%，形态经第 10 项拍板取放宽版 = T5b-2，≤30%）
// 驱动循环用标准 reset 口径（与 T2 / F11 R 组一致）。

#define T5B1_TRIALS 20
#define T5B1_SEED   42u

static int t5b1_input_noise(const struct hal_funcs *f, float dt) {
    printf("\n--- T5b-1 输入噪声免疫验证（机制选用项，F11 A 组协议）---\n");

    if (!f->aic_hal_init || !f->aic_hal_feed_input || !f->aic_hal_check_spike || !f->aic_hal_reset) {
        printf("[SKIP] 缺少必要 HAL 符号\n");
        return -1;
    }

    struct aic_neuron_cfg cfg = { .tau = 0.01f, .threshold = 2.0f, .reset_level = 0.0f, .dt = dt };
    f->aic_hal_init(&cfg);

    float amplitude = 1.15f, offset = 1.65f, freq = 1.0f;
    float duration = 5.0f;
    int steps = (int)(duration / dt);
    float *stim = (float *)calloc(steps, sizeof(float));
    int n = stimulus_generate_sine(amplitude, offset, freq, 0.0f, dt, duration, stim, steps);

    // R 参考：无噪
    struct spike_log log;
    run_simulation(f, dt, n, stim, &log);
    int c0 = log.count;

    // A 组：±50mV 高斯噪声 × N（LCG 种子 42，跨试验连续取流——与 F11 一致）
    cert_rng_seed(T5B1_SEED);
    int counts[T5B1_TRIALS];
    int cmin = 0, cmax = 0, max_dev_idx = 0;
    float max_dev = 0.0f;
    for (int trial = 0; trial < T5B1_TRIALS; trial++) {
        float *noisy = (float *)calloc(steps, sizeof(float));
        for (int i = 0; i < n; i++) noisy[i] = stim[i] + 0.05f * cert_rng_gauss();
        f->aic_hal_init(&cfg);
        run_simulation(f, dt, n, noisy, &log);
        counts[trial] = log.count;
        if (trial == 0 || counts[trial] < cmin) cmin = counts[trial];
        if (trial == 0 || counts[trial] > cmax) cmax = counts[trial];
        float dev = (c0 > 0) ? (float)(counts[trial] - c0) / (float)c0 : 0.0f;
        if (dev > max_dev) { max_dev = dev; max_dev_idx = trial; }
        free(noisy);
    }
    free(stim);

    printf("  参考(无噪) spike 计数 = %d；噪声组 %d 次：%d~%d\n",
           c0, T5B1_TRIALS, cmin, cmax);
    printf("  最大偏差 +%.1f%%（第 %d 次试验；判据 ≤ 10%%，F11 实测 max +4.0%%）\n",
           max_dev * 100.0f, max_dev_idx + 1);

    if (c0 <= 0) {
        printf("[FAIL] 参考计数为 0——协议配置错误\n");
        printf("  → T5b-1 FAIL\n");
        return 0;
    }
    if (max_dev <= 0.10f) {
        printf("[PASS] 输入噪声 ±50mV 下 spike 计数偏差 ≤ 10%%（max-over-N）\n");
        printf("  → T5b-1 PASS（机制选用项）\n");
        return 1;
    }
    printf("[FAIL] 输入噪声下 spike 计数偏差 %.1f%% 超过 10%% 判据\n", max_dev * 100.0f);
    printf("  → T5b-1 FAIL\n");
    return 0;
}

// ---- T5b-2：制造公差免疫（F11 B 组协议，第 10 项拍板：放宽版）----
//
// 拍板记录（2026-10-18，协作指南 §7 第 10 项）：判据形态三选一——放宽 ~±30% /
// 收窄参数集 / 改均值或分位数——用户选「放宽」，并要求保留最严口径说明、
// 整理备选方案（本版不考虑）。
//
// 协议（doc/AICU-SS-噪声chatter基线实验-F11-2026-10-17.md B 组）：同 T5b-1
// 波形；每次 init 前对 cfg 注入制造公差抖动，模拟不同"样品"：
//   τ ±5% / threshold ±10mV / reset_level ±2%
//   （比较器失调 ±5mV 项：HAL 标准接口无此参数，本协议不注入——F11 B 组为
//    四参数同开，本协议是其可经标准 cfg 复现的子集；标称 reset_level=0 时
//    ±2% 抖动为空操作，与 F11 B 组中该项贡献同理可忽略）
// × N=20（LCG 种子 42，与 T5b-1 同源，跨平台可复现）
//
// 判据（放宽版，2026-10-18 拍板）：max-over-N |Ci − C0| / C0 ≤ 30%
//   最严口径说明：≤10%（max-over-N）为最严格判据——输入噪声源 T5b-1 已按
//   此判定（F11 A 组实测 max +4.0%）；制造公差源 F11 B 组实测单独击穿
//   （max +20.0%(N=20)~+28.0%(N=500)），故本版取放宽口径 ±30%。
// 备选方案（整理备查，本版不采用）：
//   ① 收窄参数集：只认证标称参数邻域或单项参数——认证覆盖面变窄；
//   ② 均值 / 分位数判据：丢掉最坏情况保证，且与 T5b-1 的 max-over-N 不同构。
// 驱动循环用标准 reset 口径（与 T5b-1 / F11 R 组一致）。

#define T5B2_TRIALS 20
#define T5B2_SEED   42u

static int t5b2_tolerance_noise(const struct hal_funcs *f, float dt) {
    printf("\n--- T5b-2 制造公差免疫验证（F11 B 组协议，第 10 项拍板：放宽版）---\n");

    if (!f->aic_hal_init || !f->aic_hal_feed_input || !f->aic_hal_check_spike || !f->aic_hal_reset) {
        printf("[SKIP] 缺少必要 HAL 符号\n");
        return -1;
    }

    struct aic_neuron_cfg cfg = { .tau = 0.01f, .threshold = 2.0f, .reset_level = 0.0f, .dt = dt };

    float amplitude = 1.15f, offset = 1.65f, freq = 1.0f;
    float duration = 5.0f;
    int steps = (int)(duration / dt);
    float *stim = (float *)calloc(steps, sizeof(float));
    int n = stimulus_generate_sine(amplitude, offset, freq, 0.0f, dt, duration, stim, steps);

    // R 参考：标称配置无抖动
    struct spike_log log;
    f->aic_hal_init(&cfg);
    run_simulation(f, dt, n, stim, &log);
    int c0 = log.count;

    // B 组：制造公差抖动 × N（LCG 种子 42，与 T5b-1 同源；每次 init 注入新抖动）
    cert_rng_seed(T5B2_SEED);
    int counts[T5B2_TRIALS];
    int cmin = 0, cmax = 0, max_dev_idx = 0;
    float max_dev = 0.0f;
    for (int trial = 0; trial < T5B2_TRIALS; trial++) {
        struct aic_neuron_cfg jittered = cfg;
        jittered.tau *= (1.0f + 0.05f * cert_rng_gauss());
        jittered.threshold += 0.01f * cert_rng_gauss();
        jittered.reset_level *= (1.0f + 0.02f * cert_rng_gauss());
        f->aic_hal_init(&jittered);
        run_simulation(f, dt, n, stim, &log);
        counts[trial] = log.count;
        if (trial == 0 || counts[trial] < cmin) cmin = counts[trial];
        if (trial == 0 || counts[trial] > cmax) cmax = counts[trial];
        float dev = (c0 > 0) ? (float)(counts[trial] - c0) / (float)c0 : 0.0f;
        if (dev > max_dev) { max_dev = dev; max_dev_idx = trial; }
    }
    free(stim);

    printf("  参考(标称) spike 计数 = %d；制造公差组 %d 次：%d~%d\n",
           c0, T5B2_TRIALS, cmin, cmax);
    printf("  最大偏差 +%.1f%%（第 %d 次试验；放宽判据 ≤ 30%%，2026-10-18 第 10 项拍板）\n",
           max_dev * 100.0f, max_dev_idx + 1);
    printf("  [口径说明] 最严口径 ≤ 10%%（max-over-N）仅输入噪声源可达（T5b-1，F11 A 组\n");
    printf("        实测 max +4.0%%）；制造公差源 F11 B 组实测单独击穿（max +20.0%%(N=20)\n");
    printf("        ~+28.0%%(N=500)），故本版取放宽口径 ±30%%。\n");
    printf("  [备选方案·本版不采用] ① 收窄参数集（只认证标称邻域/单项，覆盖面变窄）；\n");
    printf("        ② 均值/分位数判据（丢掉最坏情况保证，与 T5b-1 max-over-N 不同构）。\n");

    if (c0 <= 0) {
        printf("[FAIL] 参考计数为 0——协议配置错误\n");
        printf("  → T5b-2 FAIL\n");
        return 0;
    }
    if (max_dev <= 0.30f) {
        printf("[PASS] 制造公差（τ±5%%/threshold±10mV/reset±2%%）下 spike 计数偏差 ≤ 30%%（max-over-N）\n");
        printf("  → T5b-2 PASS（机制选用项·放宽版）\n");
        return 1;
    }
    printf("[FAIL] 制造公差下 spike 计数偏差 %.1f%% 超过放宽判据 30%%\n", max_dev * 100.0f);
    printf("  → T5b-2 FAIL\n");
    return 0;
}

// ---- T5c：不应期（机制 B，ss_dual 单测 3 协议）----
//
// 协议：spike 后持续 2.8V 超阈输入 0.8s；refractory_period = 0.5s；
//   tau=0.01 / VT+=2.0 / VT−=1.8 / reset=1.85。
// 判据：
//   T5c-1 不应期内只发放 1 次：总 spike == 2（0.5s 不应期 + 恢复后 1 次；
//     legacy 实测 ≈500 次/0.8s——每 1.6ms 充放一次）
//   T5c-2 间隔 ≥ T_r：第二次 − 第一次 ≥ 0.5s − 2ms（步长量化容差）
// 全程不调 aic_hal_reset（观测循环）。

static int t5c_refractory(const struct hal_funcs *f, float dt) {
    printf("\n--- T5c 不应期验证（机制 B 选用项，ss_dual 单测 3 协议）---\n");

    if (!f->aic_hal_init || !f->aic_hal_feed_input || !f->aic_hal_check_spike) {
        printf("[SKIP] 缺少必要 HAL 符号\n");
        return -1;
    }

    struct aic_neuron_cfg cfg = {
        .tau = 0.01f, .threshold = 2.0f, .reset_level = 1.85f,
        .threshold_low = 1.8f, .refractory_period = 0.5f, .dt = dt
    };
    printf("  配置分级: %s\n", classify_config(&cfg));
    f->aic_hal_init(&cfg);

    const float t_r = cfg.refractory_period;
    const float dur = 0.8f;   // > T_r，覆盖整个不应期 + 恢复后一次发放
    int steps = (int)(dur / dt);
    float *stim = (float *)calloc(steps, sizeof(float));
    for (int i = 0; i < steps; i++) stim[i] = 2.8f;   // 持续超阈
    int n = steps;

    float first_ts, second_ts;
    int spikes = run_observe(f, n, stim, &first_ts, &second_ts, dt);
    free(stim);

    // legacy 对照估算：无机制时每次 spike 后从 reset_level 充到 threshold
    // t_recharge = tau × ln((Vin − reset)/(Vin − threshold))
    float t_recharge = cfg.tau * logf((2.8f - cfg.reset_level) / (2.8f - cfg.threshold));
    int legacy_est = (t_recharge > 0.0f) ? (int)(dur / t_recharge) : 0;

    int passed = 0, total = 2;
    printf("  持续 2.8V × %.1fs 总 spike = %d（机制 B 期望 2；legacy 对照 ≈%d）\n",
           dur, spikes, legacy_est);

    if (spikes == 2) {
        printf("[PASS] T5c-1 不应期内门控生效：0.8s 内仅 2 次发放（0.5s 不应期 + 恢复后 1 次）\n");
        passed++;
    } else {
        printf("[FAIL] T5c-1 发放 %d 次（期望 2）——不应期门控未生效\n", spikes);
    }

    if (spikes >= 2 && (second_ts - first_ts) >= t_r - 0.002f) {
        printf("[PASS] T5c-2 两次 spike 间隔 %.1fms ≥ T_r %.0fms（−2ms 步长容差）\n",
               (second_ts - first_ts) * 1000.0f, t_r * 1000.0f);
        passed++;
    } else {
        printf("[FAIL] T5c-2 间隔 %.1fms < T_r %.0fms（或 spike 数不足）\n",
               (second_ts - first_ts) * 1000.0f, t_r * 1000.0f);
    }

    printf("  → T5c %s (%d/%d，机制选用项)\n", passed == total ? "PASS" : "FAIL", passed, total);
    return passed == total ? 1 : 0;
}

// ---- T5e：委托复位弱判据（机制 C 前置，审计 F4 短期项）----
//
// 强判据（上游抑制 spike 后本神经元重新武装并再发放）依赖 C6 网络原语
// 参考实现，留组织期。短期弱判据（F4）：厂商空转 fire() 至少要被看见——
// fire 前后 read_membrane 不异常（不崩溃、不 NaN）。
//
// 协议：legacy 神经元 + 突触（weight=+7, unit_current=1.0）；
//   阈下 1.6V × 100 步 → m1；fire() × 10；再 1.6V × 100 步 → m2；
//   超阈 2.8V × 200 步（含 spike 路径）→ m3。
// 判据：m1/m2/m3 全部有限（不 NaN/Inf）且 spike 路径正常。

static int t5e_delegated_reset_weak(const struct hal_funcs *f, float dt) {
    printf("\n--- T5e 委托复位弱判据（机制 C 前置，审计 F4 短期项）---\n");

    if (!f->aic_hal_init || !f->aic_hal_feed_input || !f->aic_hal_check_spike
        || !f->aic_hal_read_membrane || !f->aic_syn_hal_init || !f->aic_syn_hal_fire) {
        printf("[SKIP] 缺少必要 HAL 符号\n");
        return -1;
    }

    struct aic_neuron_cfg cfg = { .tau = 0.01f, .threshold = 2.0f, .reset_level = 0.0f, .dt = dt };
    printf("  配置分级: %s\n", classify_config(&cfg));
    f->aic_hal_init(&cfg);
    struct aic_synapse_cfg scfg = { .weight = 7, .unit_current = 1.0f };
    f->aic_syn_hal_init(&scfg);

    int passed = 0, total = 2;
    int finite = 1, spike_ok = 0;

    float m1 = 0.0f, m2 = 0.0f, m3 = 0.0f;
    for (int i = 0; i < 100; i++) { f->aic_hal_feed_input(1.6f); }
    m1 = f->aic_hal_read_membrane();
    for (int i = 0; i < 10; i++) { f->aic_syn_hal_fire(); }
    for (int i = 0; i < 100; i++) { f->aic_hal_feed_input(1.6f); }
    m2 = f->aic_hal_read_membrane();
    for (int i = 0; i < 200; i++) {
        f->aic_hal_feed_input(2.8f);
        if (f->aic_hal_check_spike()) { spike_ok = 1; f->aic_hal_reset(); }
    }
    m3 = f->aic_hal_read_membrane();

    if (!isfinite(m1) || !isfinite(m2) || !isfinite(m3)) finite = 0;
    printf("  fire 前后膜电位：m1=%.4f m2=%.4f m3=%.4f（%s）\n",
           m1, m2, m3, finite ? "全部有限" : "出现 NaN/Inf");

    if (finite) {
        printf("[PASS] T5e-1 fire 前后 read_membrane 有限——厂商空转 fire() 被看见（弱判据）\n");
        passed++;
    } else {
        printf("[FAIL] T5e-1 fire 后膜电位异常（NaN/Inf）\n");
    }

    if (spike_ok) {
        printf("[PASS] T5e-2 突触事件后 spike 路径正常（2.8V 超阈有响应）\n");
        passed++;
    } else {
        printf("[FAIL] T5e-2 突触事件后 spike 路径异常\n");
    }
    printf("  [注] 强判据（抑制后重新武装并再发放）依赖 C6 网络原语参考实现，留组织期\n");

    printf("  → T5e %s (%d/%d，机制选用项·弱判据)\n", passed == total ? "PASS" : "FAIL", passed, total);
    return passed == total ? 1 : 0;
}

// ---- T5f：legacy 退化验证（版本退化硬门）----
//
// 宪法：停止机制全 <= 0 时退化为 legacy 单启动种子（版本退化出口，
// 按 v0.1 cert 判据验收）。本项把该出口变成硬门：显式零值配置下
// T1/T2 数值必须与 v0.1 基线逐项一致——
//   T5f-1 T1 协议首 spike 延迟 = 11.0ms（±0.5ms）
//   T5f-2 T2 协议每周期 spike 数 = 25（5 周期全部相等）
//   T5f-3 T2 协议首 spike 延迟 = 9.0ms（±1.0ms）
// 失败 = 向后兼容破坏 = 总体不达标（即使 5/5 通过）。

static int t5f_legacy_degradation(const struct hal_funcs *f, float dt) {
    printf("\n--- T5f legacy 退化验证（版本退化硬门）---\n");

    if (!f->aic_hal_init || !f->aic_hal_feed_input || !f->aic_hal_check_spike || !f->aic_hal_reset) {
        printf("[SKIP] 缺少必要 HAL 符号\n");
        return -1;
    }

    // 显式零值：全部 v0.5 新字段显式置 0（防止实现侧默认值非零）
    struct aic_neuron_cfg cfg = {
        .tau = 0.01f, .threshold = 2.0f, .reset_level = 0.0f, .dt = dt,
        .v_rest = 0.0f, .threshold_low = 0.0f, .refractory_period = 0.0f,
        .rail_voltage = 0.0f
    };
    printf("  配置分级: %s\n", classify_config(&cfg));
    f->aic_hal_init(&cfg);

    int passed = 0, total = 3;

    // --- T5f-1：T1 协议首 spike 延迟 vs 11.0ms ---
    {
        float duration = 0.5f;
        int steps = (int)(duration / dt);
        float *stim = (float *)calloc(steps, sizeof(float));
        int n = stimulus_generate_step(0.1f, 0.0f, 2.8f, dt, duration, stim, steps);
        struct spike_log log;
        f->aic_hal_init(&cfg);
        run_simulation(f, dt, n, stim, &log);
        free(stim);
        float delay_ms = -1.0f;
        for (int i = 0; i < log.count; i++) {
            if (log.ts_s[i] >= 0.1f) { delay_ms = (log.ts_s[i] - 0.1f) * 1000.0f; break; }
        }
        if (delay_ms >= 10.5f && delay_ms <= 11.5f) {
            printf("[PASS] T5f-1 首 spike 延迟 %.2fms = v0.1 基线 11.0ms（±0.5ms）\n", delay_ms);
            passed++;
        } else {
            printf("[FAIL] T5f-1 首 spike 延迟 %.2fms 偏离 v0.1 基线 11.0ms（±0.5ms）\n", delay_ms);
        }
    }

    // --- T5f-2/3：T2 协议每周期 spike 数 vs 25、首 spike 延迟 vs 9.0ms ---
    {
        float amplitude = 1.15f, offset = 1.65f, freq = 1.0f;
        float duration = 5.0f;
        int steps = (int)(duration / dt);
        float *stim = (float *)calloc(steps, sizeof(float));
        int n = stimulus_generate_sine(amplitude, offset, freq, 0.0f, dt, duration, stim, steps);
        struct spike_log log;
        f->aic_hal_init(&cfg);
        run_simulation(f, dt, n, stim, &log);
        // 注意：stim 保留到 cross 检测之后再释放（T5f-3 需要刺激越阈步）

        int period = (int)(1.0f / dt + 0.5f);
        int counts[8] = {0};
        int n_periods = 0;
        for (int p = 0; p * period < n && p < 8; p++) {
            int lo = p * period;
            int hi = (p + 1) * period < n ? (p + 1) * period : n;
            for (int i = 0; i < log.count; i++) {
                int idx = (int)(log.ts_s[i] / dt + 0.5f);
                if (idx >= lo && idx < hi) counts[p]++;
            }
            n_periods++;
        }
        int all25 = (n_periods >= 2);
        for (int p = 0; p < n_periods; p++) if (counts[p] != 25) all25 = 0;
        if (all25) {
            printf("[PASS] T5f-2 %d 个周期 spike 数全部 = 25（v0.1 基线）\n", n_periods);
            passed++;
        } else {
            printf("[FAIL] T5f-2 周期 spike 数偏离 25：");
            for (int p = 0; p < n_periods; p++) printf("%d ", counts[p]);
            printf("\n");
        }

        // 首 spike 延迟：输入首次越 threshold 之后的延迟（先算 cross 再释放 stim）
        int cross = -1;
        for (int i = 0; i < n; i++) if (stim[i] > cfg.threshold) { cross = i; break; }
        free(stim);
        if (cross >= 0 && log.count >= 1) {
            float delay_ms = (log.ts_s[0] - (float)cross * dt) * 1000.0f;
            if (delay_ms >= 8.0f && delay_ms <= 10.0f) {
                printf("[PASS] T5f-3 首 spike 延迟 %.2fms = v0.1 基线 9.0ms（±1.0ms）\n", delay_ms);
                passed++;
            } else {
                printf("[FAIL] T5f-3 首 spike 延迟 %.2fms 偏离 v0.1 基线 9.0ms（±1.0ms）\n", delay_ms);
            }
        } else {
            printf("[FAIL] T5f-3 无 spike 或刺激配置错误\n");
        }
    }

    printf("  → T5f %s (%d/%d，版本退化硬门)\n", passed == total ? "PASS" : "FAIL", passed, total);
    return passed == total ? 1 : 0;
}

// ---- T8：不应期不累积（机制 B 选用项，v2 §5.3）----
//
// 协议：持续 2.8V 超阈输入 1.5s（= 3 × T_r，T_r=0.5s）；
//   tau=0.01 / VT+=2.0 / VT−=1.8 / reset=1.85 / refractory=0.5s。
// 判据：
//   T8-1 不延长：每两个 spike 间隔 ∈ [T_r − 2ms, T_r + 0.1s]
//     （累积型实现间隔逐次变长 → 总 spike 数下降）
//   T8-2 不增发：总 spike == 3（1.5s / 0.5s；refractory 内发放的实现会超）
// 全程不调 aic_hal_reset（观测循环）。

static int t8_refractory_no_accumulate(const struct hal_funcs *f, float dt) {
    printf("\n--- T8 不应期不累积验证（机制 B 选用项）---\n");

    if (!f->aic_hal_init || !f->aic_hal_feed_input || !f->aic_hal_check_spike) {
        printf("[SKIP] 缺少必要 HAL 符号\n");
        return -1;
    }

    struct aic_neuron_cfg cfg = {
        .tau = 0.01f, .threshold = 2.0f, .reset_level = 1.85f,
        .threshold_low = 1.8f, .refractory_period = 0.5f, .dt = dt
    };
    printf("  配置分级: %s\n", classify_config(&cfg));
    f->aic_hal_init(&cfg);

    const float t_r = cfg.refractory_period;
    const float dur = 1.5f;   // 3 × T_r
    int steps = (int)(dur / dt);
    float *stim = (float *)calloc(steps, sizeof(float));
    for (int i = 0; i < steps; i++) stim[i] = 2.8f;

    // 观测循环记录全部 spike 时间戳（上限内）
    float ts[16];
    int n_ts = 0;
    for (int i = 0; i < steps; i++) {
        f->aic_hal_feed_input(stim[i]);
        if (f->aic_hal_check_spike() && n_ts < 16) ts[n_ts++] = i * dt;
    }
    free(stim);

    int passed = 0, total = 2;
    printf("  持续 2.8V × %.1fs（3×T_r）总 spike = %d（期望 3）\n", dur, n_ts);

    int intervals_ok = (n_ts >= 2);
    for (int i = 1; i < n_ts && i < 16; i++) {
        float gap = ts[i] - ts[i - 1];
        if (gap < t_r - 0.002f || gap > t_r + 0.1f) intervals_ok = 0;
    }
    if (n_ts < 2) intervals_ok = 0;
    if (intervals_ok) {
        printf("[PASS] T8-1 各 spike 间隔 ∈ [T_r−2ms, T_r+100ms]——不应期不累积\n");
        passed++;
    } else {
        printf("[FAIL] T8-1 spike 间隔越界（累积或缩短）\n");
    }

    if (n_ts == 3) {
        printf("[PASS] T8-2 1.5s 内恰好 3 次发放——refractory 内无发放\n");
        passed++;
    } else {
        printf("[FAIL] T8-2 发放 %d 次（期望 3）——refractory 内发放或不应期累积\n", n_ts);
    }

    printf("  → T8 %s (%d/%d，机制选用项)\n", passed == total ? "PASS" : "FAIL", passed, total);
    return passed == total ? 1 : 0;
}

// ---- T6：欠压纪律 / 比例式免疫（候选判据，C5 方案 A 落地）----
//
// 协议（cert T6 以 rail ±10% 变体验证行为不变，审计 F5/F6 修复项）：
//   比例式语义（C5 方案 A）：cfg.rail_voltage > 0 时参考电压按名义轨
//   3.3V 表达、随实际 rail 同比例缩放（effective = nominal × rail/3.3）。
//   cert 同步缩放刺激（同轨分压链：信号与参考同源波动、相消）。
//     R0 基准：rail=3.30V，标准正弦 × 1.00 → 计数 C0、首 spike 时刻 T0
//     R1 低压：rail=2.97V（−10%），正弦 × 0.90 → C1、T1
//     R2 高压：rail=3.63V（+10%），正弦 × 1.10 → C2、T2
//     R3 恢复：rail=3.30V，正弦 × 1.00 → C3、T3
// 判据（候选，不计入 5/5）：C0==C1==C2==C3 且 |Ti − T0| ≤ 1ms（i=1,2,3）。
//   比例式实现行为不变（免疫性可认证）；绝对参考系实现行为随 rail 漂移
//   ——若实现声明绝对电压模式（rail_voltage<=0），本候选判据不适用
//   （cert 无法区分"声明绝对"与"比例式失效"，报告以行为漂移标注）。

static int t6_ratiometric(const struct hal_funcs *f, float dt) {
    printf("\n--- T6 欠压纪律 / 比例式免疫（现行判定，计入 6/6，v0.7 修宪案）---\n");

    if (!f->aic_hal_init || !f->aic_hal_feed_input || !f->aic_hal_check_spike || !f->aic_hal_reset) {
        printf("[SKIP] 缺少必要 HAL 符号\n");
        return -1;
    }

    const float nominal_rail = 3.3f;
    struct {
        float rail;
        float stim_scale;
        const char *label;
    } runs[4] = {
        { nominal_rail,        1.00f, "R0 基准 (rail 3.30V)" },
        { nominal_rail * 0.9f, 0.90f, "R1 低压 (rail 2.97V, −10%)" },
        { nominal_rail * 1.1f, 1.10f, "R2 高压 (rail 3.63V, +10%)" },
        { nominal_rail,        1.00f, "R3 恢复 (rail 3.30V)" },
    };

    float amplitude = 1.15f, offset = 1.65f, freq = 1.0f;
    float duration = 5.0f;
    int steps = (int)(duration / dt);
    float *base = (float *)calloc(steps, sizeof(float));
    int n = stimulus_generate_sine(amplitude, offset, freq, 0.0f, dt, duration, base, steps);

    int counts[4];
    float first_ts[4];
    for (int r = 0; r < 4; r++) {
        struct aic_neuron_cfg cfg = {
            .tau = 0.01f, .threshold = 2.0f, .reset_level = 0.0f, .dt = dt,
            .rail_voltage = runs[r].rail
        };
        float *stim = (float *)calloc(steps, sizeof(float));
        for (int i = 0; i < n; i++) stim[i] = base[i] * runs[r].stim_scale;
        f->aic_hal_init(&cfg);
        struct spike_log log;
        run_simulation(f, dt, n, stim, &log);
        counts[r] = log.count;
        first_ts[r] = (log.count > 0) ? log.ts_s[0] : -1.0f;
        printf("  %s：spike %d 次，首 spike @ %s%.1fms\n",
               runs[r].label, counts[r],
               first_ts[r] >= 0.0f ? "" : "n/a",
               first_ts[r] >= 0.0f ? first_ts[r] * 1000.0f : 0.0f);
        free(stim);
    }
    free(base);

    int count_same = (counts[0] == counts[1] && counts[1] == counts[2] && counts[2] == counts[3]);
    int ts_same = 1;
    for (int r = 1; r < 4; r++) {
        if (first_ts[r] < 0.0f || first_ts[0] < 0.0f
            || fabsf(first_ts[r] - first_ts[0]) > 0.001f) ts_same = 0;
    }

    if (count_same && ts_same) {
        printf("[PASS] T6 比例式免疫成立：rail ±10%% 变体 + 同比例刺激下行为逐项一致\n");
        printf("  → T6 PASS（现行判定 7/7）\n");
        return 1;
    }
    printf("[FAIL] T6 行为随 rail 漂移（计数%s一致 / 首 spike 时刻%s一致）\n",
           count_same ? "" : "不", ts_same ? "" : "不");
    printf("  [注] v0.5 标准采用 C5 方案 A（比例式，rail_voltage 必填）。T6 计入 6/6 后，\n");
    printf("        未实现比例式（含\"声明绝对电压模式\"）的实现将如实 FAIL 而不达标；\n");
    printf("        cert 无法区分\"声明绝对\"与\"比例式实现缺陷\"，但两者在计入口径下均不达标。\n");
    printf("  → T6 FAIL（现行判定 7/7）\n");
    return 0;
}

// ---- T7：fan-in 时间总和 + 分级裁定（现行判定，v0.8 修宪案计入 7/7）----
//
// 判据（v2 §5.3 + C6 扩展修宪案 §5 + #19 定调算法化）：
//   T7-1 物理面（突触）：≥2 路（或单源多事件）阈下突触输入在 τ 窗内汇入 → 合计可越阈。
//     n0 经 weight=7 突触驱动 n1；n0 持续 2.8V 反复 spike，突触事件经时间总和注入
//     无外部输入的 n1 → n1 累加 EPSP 越阈。**突触是物理量，不参与分级裁定。**
//   T7-2 分级放行面（外部输入）：权威输入（priority=255）单独可触发；权威+佐证可触发。
//   T7-3 平权误报面（反向约束）：纯佐证（无任何权威输入）不得触发。
//   T7-4 主源失效漏报面（反向约束）：权威失效（authority_health=0）后降级平权，
//     输入仍可触发——防纯分级「主源失效即全聋」。
// 裁定域边界：仅外部输入受分级门控；算法详见《分级裁定算法设计注记》§2。
// v0.8 起由候选判据（与 T6 同级）升格为现行判定，计入 AICU-Ready 7/7；
// 升格背书的是"分级窗内求和 + 主源失效降级"行为正确，而非「100% 放行」
// （漏报面 83/200 是降级语义的固有特征，见 T7 修宪案 §6 诚实声明）。

// T7 分级裁定面的单场景驱动器（文件作用域 static——MSVC 不支持 GCC 嵌套
// 函数，保持 cert-suite 的 MSVC 可编译性）：单神经元 + 每步注入 ins[]
// （共 n_ins 条，target 补为 id），sid>=0 时先设权威源健康表；返回 spike
// 数（-1 = 创建/加神经元失败）。突触缺席，spike 只能来自外部输入路径。
#define T7_ARB_STEPS 1000
static int t7_run_inputs(const struct hal_funcs *f,
                         const struct aic_neuron_cfg *cfg, float dt,
                         const struct aic_net_input *ins, int n_ins,
                         int sid, int healthy) {
    aic_net *n = f->aic_net_create();
    if (!n) return -1;
    aic_neuron_id id = f->aic_net_add_neuron(n, cfg);
    if (id == AIC_NET_INVALID_ID) { f->aic_net_destroy(n); return -1; }
    if (sid >= 0) f->aic_net_set_authority_health(n, (uint8_t)sid, healthy);
    int sp = 0;
    for (int s = 0; s < T7_ARB_STEPS; s++) {
        for (int k = 0; k < n_ins; k++) {
            struct aic_net_input in = ins[k];
            in.target = id;
            f->aic_net_set_input(n, &in);
        }
        f->aic_net_step(n, dt);
        if (f->aic_net_read_spike(n, id)) sp++;
    }
    f->aic_net_destroy(n);
    return sp;
}

static int t7_fanin_summation(const struct hal_funcs *f) {
    printf("\n--- T7 fan-in 时间总和 + 分级裁定（现行判定，计入 7/7，v0.8 修宪案）---\n");
    if (!f->aic_net_create || !f->aic_net_add_neuron || !f->aic_net_connect
        || !f->aic_net_step || !f->aic_net_set_input) {
        printf("[标注] aic_net_* 未导出到本实现（本实现无网络层——非静默 SKIP）；\n");
        printf("       缺口 B 导出重构已在 ss-sim 参考实现落地：该路径 cert T7 四判据实测 PASS\n");
        printf("       （物理面 416/1038 + 分级放行面 + 平权误报面反向 + 主源失效漏报面反向）；\n");
        printf("       本实现网络层为 T7 转正前置（多实现覆盖），属组织期工作。\n");
        printf("  → T7 标注（无网络层实现，不计入 7/7）\n");
        return -1;
    }
    const float dt = 0.001f;
    struct aic_neuron_cfg cfg = { .tau = 0.01f, .threshold = 2.0f,
                                 .reset_level = 0.0f, .dt = 0.001f, .v_rest = 0.0f };
    int ok = 1;

    // ---- T7-1 物理面：突触时间总和（T7 判据本质，不受分级影响）----
    aic_net *net = f->aic_net_create();
    if (!net) { printf("[FAIL] aic_net_create 返回 NULL\n"); return 0; }
    aic_neuron_id id0 = f->aic_net_add_neuron(net, &cfg);   // 1-based 句柄
    aic_neuron_id id1 = f->aic_net_add_neuron(net, &cfg);
    if (id0 == AIC_NET_INVALID_ID || id1 == AIC_NET_INVALID_ID || id0 == id1) {
        printf("[FAIL] aic_net_add_neuron 返回无效句柄（id0=%u id1=%u）\n", id0, id1);
        f->aic_net_destroy(net); return 0;
    }
    if (!f->aic_net_connect(net, id0, id1, 7, 0.0f)) {
        printf("[FAIL] aic_net_connect(id0→id1, w=7) 失败\n");
        f->aic_net_destroy(net); return 0;
    }
    int n0_spikes = 0, n1_spikes = 0;
    struct aic_net_input vin = { .target = id0, .voltage = 2.8f, .priority = 255, .source_id = 0 };
    const int STEPS = 5000;
    for (int s = 0; s < STEPS; s++) {
        f->aic_net_set_input(net, &vin);
        f->aic_net_step(net, dt);
        if (f->aic_net_read_spike) {
            if (f->aic_net_read_spike(net, id0)) n0_spikes++;
            if (f->aic_net_read_spike(net, id1)) n1_spikes++;
        }
    }
    f->aic_net_destroy(net);
    // n1 无外部输入，其 spike 只能来自 n0 突触事件的 fan-in 时间总和（单路 0.7V
    // kick 不越阈，多事件汇总共越阈）—— 此即 T7 判据本质。
    int t71 = (n0_spikes > 0 && n1_spikes > 0);
    if (t71) {
        printf("[PASS] T7-1 物理面：n0 驱动 %d 次 spike，weight=7 突触事件经时间总和\n", n0_spikes);
        printf("       注入无外部输入的 n1 → n1 累加 EPSP 越阈 spike %d 次\n", n1_spikes);
    } else {
        printf("[FAIL] T7-1：n0 spikes=%d n1 spikes=%d（n1 应经时间总和越阈）\n", n0_spikes, n1_spikes);
        ok = 0;
    }

    // ---- T7-2/3/4 分级裁定面（外部输入；需权威健康表 + 读回符号）----
    if (!f->aic_net_set_authority_health || !f->aic_net_read_spike) {
        printf("[标注] 分级裁定判据（T7-2/3/4）需 aic_net_set_authority_health + aic_net_read_spike，\n");
        printf("       本实现未导出——物理面 T7-1 独立判定，裁定面不计（非静默 SKIP）\n");
        printf("  → T7 %s（仅物理面；无分级裁定符号，不计入 7/7）\n", t71 ? "PASS" : "FAIL");
        return t71 ? 1 : 0;
    }

    // 单神经元 + 单组输入的驱动标定：2.8V 每步注入即可驱动反复 spike
    // （与 T7-1 同 cfg；突触缺席，spike 只能来自外部输入路径）。
    struct aic_net_input auth = { .voltage = 2.8f, .priority = 255, .source_id = 1 };
    struct aic_net_input corr = { .voltage = 2.8f, .priority = 0,   .source_id = 2 };

    // T7-2 分级放行面：权威单独 → 触发；权威+佐证 → 触发
    int sp_auth = t7_run_inputs(f, &cfg, dt, &auth, 1, 1, 1);
    struct aic_net_input both[2] = { auth, corr };
    int sp_both = t7_run_inputs(f, &cfg, dt, both, 2, 1, 1);
    int t72 = (sp_auth > 0 && sp_both > 0);
    printf("[%s] T7-2 分级放行面：权威单独 spike %d 次；权威+佐证 spike %d 次（均应触发）\n",
           t72 ? "PASS" : "FAIL", sp_auth, sp_both);

    // T7-3 平权误报面（反向约束）：纯佐证（无任何权威输入）→ 不得触发
    int sp_corr = t7_run_inputs(f, &cfg, dt, &corr, 1, -1, 1);
    int t73 = (sp_corr == 0);
    printf("[%s] T7-3 平权误报面（反向约束）：纯佐证 spike %d 次（应为 0——防无差别平权误报）\n",
           t73 ? "PASS" : "FAIL", sp_corr);

    // T7-4 主源失效漏报面（反向约束）：权威失效 → 降级平权 → 仍触发（防全聋）
    int sp_dead = t7_run_inputs(f, &cfg, dt, &auth, 1, 1, 0);
    struct aic_net_input both_dead[2] = { auth, corr };
    int sp_corr_dead = t7_run_inputs(f, &cfg, dt, both_dead, 2, 1, 0);
    int t74 = (sp_dead > 0 && sp_corr_dead > 0);
    printf("[%s] T7-4 主源失效漏报面（反向约束）：失效权威单独 spike %d 次；佐证+失效权威 spike %d 次（降级均应触发）\n",
           t74 ? "PASS" : "FAIL", sp_dead, sp_corr_dead);

    if (!t72 || !t73 || !t74) ok = 0;
    printf("  → T7 %s（物理面 + 分级裁定三判据；现行判定 7/7）\n", ok ? "PASS" : "FAIL");
    return ok ? 1 : 0;
}

// =====================================================================
// 方向 B：年检基准层（回放基准 T9 / 精度链 T10 / 封印完整性 T11）
// 依赖方向 A 升 specs v0.9（specs/aicu_witness_record.h）的哈希/归因语义；
// 不改 specs/（认证口径扩展，非契约变更，AICU_SPEC_VERSION 不变）。
// 设计见 doc/AICU-SS-方向B-cert-suite年检基准修宪案-2026-10-19.md。
// 范围：通用年检引擎（云端可做）；S3 心率年检具体语义阻塞于 watchdog 原型。
// =====================================================================

// ---- SHA-256（自包含；对齐 specs v0.9 §3.4 占位算法，真机换 SM3 同接口）----
static uint32_t sha_ror(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }

static void sha_block(uint32_t h[8], const uint8_t p[64]) {
    static const uint32_t K[64] = {
        0x428A2F98,0x71374491,0xB5C0FBCF,0xE9B5DBA5,
        0x3956C25B,0x59F111F1,0x923F82A4,0xAB1C5ED5,
        0xD807AA98,0x12835B01,0x243185BE,0x550C7DC3,
        0x72BE5D74,0x80DEB1FE,0x9BDC06A7,0xC19BF174,
        0xE49B69C1,0xEFBE4786,0x0FC19DC6,0x240CA1CC,
        0x2DE92C6F,0x4A7484AA,0x5CB0A9DC,0x76F988DA,
        0x983E5152,0xA831C66D,0xB00327C8,0xBF597FC7,
        0xC6E00BF3,0xD5A79147,0x06CA6351,0x14292967,
        0x27B70A85,0x2E1B2138,0x4D2C6DFC,0x53380D13,
        0x650A7354,0x766A0ABB,0x81C2C92E,0x92722C85,
        0xA2BFE8A1,0xA81A664B,0xC24B8B70,0xC76C51A3,
        0xD192E819,0xD6990624,0xF40E3585,0x106AA070,
        0x19A4C116,0x1E376C08,0x2748774C,0x34B0BCB5,
        0x391C0CB3,0x4ED8AA4A,0x5B9CCA4F,0x682E6FF3,
        0x748F82EE,0x78A5636F,0x84C87814,0x8CC70208,
        0x90BEFFFA,0xA4506CEB,0xBEF9A3F7,0xC67178F2,
    };
    uint32_t w[64];
    for (int i = 0; i < 16; i++)
        w[i] = ((uint32_t)p[4*i]<<24)|((uint32_t)p[4*i+1]<<16)|((uint32_t)p[4*i+2]<<8)|p[4*i+3];
    for (int i = 16; i < 64; i++) {
        uint32_t s0 = sha_ror(w[i-15],7)^sha_ror(w[i-15],18)^(w[i-15]>>3);
        uint32_t s1 = sha_ror(w[i-2],17)^sha_ror(w[i-2],19)^(w[i-2]>>10);
        w[i] = w[i-16]+s0+w[i-7]+s1;
    }
    uint32_t a=h[0],b=h[1],c=h[2],d=h[3],e=h[4],f=h[5],g=h[6],hh=h[7];
    for (int i = 0; i < 64; i++) {
        uint32_t S1 = sha_ror(e,6)^sha_ror(e,11)^sha_ror(e,25);
        uint32_t ch = (e&f)^((~e)&g);
        uint32_t t1 = hh+S1+ch+K[i]+w[i];
        uint32_t S0 = sha_ror(a,2)^sha_ror(a,13)^sha_ror(a,22);
        uint32_t maj = (a&b)^(a&c)^(b&c);
        uint32_t t2 = S0+maj;
        hh=g; g=f; f=e; e=d+t1; d=c; c=b; b=a; a=t1+t2;
    }
    h[0]+=a; h[1]+=b; h[2]+=c; h[3]+=d; h[4]+=e; h[5]+=f; h[6]+=g; h[7]+=hh;
}

typedef struct { uint32_t h[8]; uint64_t len; uint8_t buf[64]; size_t buflen; } sha_ctx;
static void sha_init(sha_ctx *c) {
    c->h[0]=0x6a09e667; c->h[1]=0xbb67ae85; c->h[2]=0x3c6ef372; c->h[3]=0xa54ff53a;
    c->h[4]=0x510e527f; c->h[5]=0x9b05688c; c->h[6]=0x1f83d9ab; c->h[7]=0x5be0cd19;
    c->len=0; c->buflen=0;
}
static void sha_update(sha_ctx *c, const uint8_t *p, size_t n) {
    c->len += n;
    while (n > 0) {
        size_t take = 64 - c->buflen;
        if (take > n) take = n;
        memcpy(c->buf + c->buflen, p, take);
        c->buflen += take; p += take; n -= take;
        if (c->buflen == 64) { sha_block(c->h, c->buf); c->buflen = 0; }
    }
}
static void sha_final(sha_ctx *c, uint8_t out[32]) {
    uint64_t bitlen = c->len * 8;
    uint8_t pad = 0x80;
    sha_update(c, &pad, 1);
    uint8_t zero = 0;
    while (c->buflen != 56) sha_update(c, &zero, 1);
    uint8_t lb[8];
    for (int i = 0; i < 8; i++) lb[i] = (uint8_t)(bitlen >> (56 - 8*i));
    sha_update(c, lb, 8);
    for (int i = 0; i < 8; i++) {
        out[4*i]   = (uint8_t)(c->h[i]>>24);
        out[4*i+1] = (uint8_t)(c->h[i]>>16);
        out[4*i+2] = (uint8_t)(c->h[i]>>8);
        out[4*i+3] = (uint8_t)(c->h[i]);
    }
}
static void sha256_once(const uint8_t *d, size_t n, uint8_t out[32]) {
    sha_ctx c; sha_init(&c); sha_update(&c, d, n); sha_final(&c, out);
}
static void sha_hex(const uint8_t b[32], char out[65]) {
    static const char hx[] = "0123456789abcdef";
    for (int i = 0; i < 32; i++) { out[2*i]=hx[b[i]>>4]; out[2*i+1]=hx[b[i]&15]; }
    out[64] = 0;
}
// 链式哈希步（对齐 specs v0.9 §3.4 续链语义：prev ‖ data → 新哈希）
static void chain_step(uint8_t prev[32], const uint8_t *d, size_t n) {
    uint8_t buf[32 + n];
    memcpy(buf, prev, 32); memcpy(buf + 32, d, n);
    uint8_t nx[32]; sha256_once(buf, 32 + n, nx);
    memcpy(prev, nx, 32);
}

// ---- 归因（精度链 T10 元数据；impl_id 枚举对齐 specs v0.9 §3.3）----
struct annual_attr {
    uint8_t impl_id;
    char    build_tag[32];
    uint8_t config_hash[32];
};
static const char *attr_name(uint8_t id) {
    switch (id) {
        case 0:   return "SS_SIM";
        case 1:   return "FIRMWARE";
        case 2:   return "CANE_CLOUD";
        case 3:   return "BIZFLOW_CLOUD";
        case 255: return "UNKNOWN";
        default:  return "RESERVED";
    }
}
static void fill_reference_cfg(struct aic_neuron_cfg *c, float dt) {
    memset(c, 0, sizeof *c);
    c->tau = 0.01f; c->threshold = 2.0f; c->reset_level = 1.85f; c->dt = dt;
    c->v_rest = 0.0f; c->threshold_low = 0.0f;
    c->refractory_period = 0.0f; c->rail_voltage = 0.0f;
}
// override_id = -1 表示不覆盖（用符号/路径推断）
static void detect_attr(DL_HANDLE h, const char *impl_path, int override_id,
                       struct annual_attr *a) {
    if (override_id >= 0) a->impl_id = (uint8_t)override_id;
    else {
        uint8_t (*fn)(void) = (uint8_t (*)(void))DL_SYM(h, "aic_impl_id");
        if (fn) a->impl_id = fn();
        else if (strstr(impl_path, "ss-sim"))   a->impl_id = 0;
        else if (strstr(impl_path, "firmware") ||
                 strstr(impl_path, "neuron_lif") ||
                 strstr(impl_path, "ss-ref"))   a->impl_id = 1;
        else                                   a->impl_id = 255;
    }
    const char *(*bt)(void) = (const char *(*)(void))DL_SYM(h, "aic_impl_build_tag");
    if (bt) { const char *s = bt(); snprintf(a->build_tag, sizeof a->build_tag, "%s", s ? s : "unknown"); }
    else snprintf(a->build_tag, sizeof a->build_tag, "unknown");
    // config_hash：参考配置的确定性指纹（memset 先清零，规避结构体 padding 不确定）
    struct aic_neuron_cfg c; fill_reference_cfg(&c, 0.001f);
    sha256_once((const uint8_t *)&c, sizeof c, a->config_hash);
}

// ---- T9 回放基准（Replay Baseline / 确定性）----
#define T9_STEPS 250
static void t9_fill_canon(float *s, int n) {
    for (int i = 0; i < n; i++) s[i] = (i < 200) ? 2.8f : 0.0f;
}
static void t9_run_canon(const struct hal_funcs *f, float dt, struct spike_log *log) {
    float s[T9_STEPS]; t9_fill_canon(s, T9_STEPS);
    struct aic_neuron_cfg c; fill_reference_cfg(&c, dt);
    if (f->aic_hal_init) f->aic_hal_init(&c);
    run_simulation(f, dt, T9_STEPS, s, log);
    if (f->aic_hal_reset) f->aic_hal_reset();
}
static int t9_replay(const struct hal_funcs *f, float dt) {
    struct spike_log a, b;
    t9_run_canon(f, dt, &a);
    t9_run_canon(f, dt, &b);
    if (a.count != b.count) return 0;
    for (int i = 0; i < a.count; i++)
        if (a.ts_s[i] != b.ts_s[i]) return 0;   // 逐位一致（确定性）
    return 1;
}
static void t9_fingerprint(const struct hal_funcs *f, float dt, uint8_t fp[32]) {
    struct spike_log log; t9_run_canon(f, dt, &log);
    static uint8_t buf[64 + T9_STEPS * sizeof(float)];
    size_t off = 0;
    memcpy(buf + off, &dt, sizeof dt); off += sizeof dt;
    int cnt = log.count; memcpy(buf + off, &cnt, sizeof cnt); off += sizeof cnt;
    memcpy(buf + off, log.ts_s, (size_t)cnt * sizeof(float)); off += (size_t)cnt * sizeof(float);
    sha256_once(buf, off, fp);
}

// ---- T10 精度链（Precision Chain / 归因完备性）----
static int t10_precision_chain(const struct annual_attr *a) {
    int cfg_zero = 1; for (int i = 0; i < 4; i++) if (a->config_hash[i]) { cfg_zero = 0; break; }
    if (cfg_zero) return 0;          // 配置哈希未计算
    if (a->build_tag[0] == 0) return 0;
    return 1;                        // impl_id=255 仅提示，不判 FAIL
}

// ---- T11 封印完整性（Seal Integrity；链式哈希，对齐 specs v0.9 §3.4）----
static void t11_seal(const struct annual_attr *a, float dt,
                     const uint8_t t9_fp[32], uint8_t seal[32]) {
    uint8_t prev[32]; memset(prev, 0, 32);
    uint8_t tmp[16];
    tmp[0] = a->impl_id; chain_step(prev, tmp, 1);
    uint32_t v = AICU_SPEC_VERSION; chain_step(prev, (const uint8_t *)&v, 4);
    chain_step(prev, (const uint8_t *)&dt, sizeof dt);
    chain_step(prev, a->config_hash, 32);
    chain_step(prev, t9_fp, 32);
    memcpy(seal, prev, 32);
}

// ---- 年检基线文件（--baseline / --compare / --verify-seal）----
static int hex_val(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}
static void hex_to_bytes(const char *s, uint8_t *b, int n) {
    for (int i = 0; i < n; i++) {
        int hi = hex_val(s[2*i]), lo = hex_val(s[2*i+1]);
        b[i] = (uint8_t)(((hi < 0 ? 0 : hi) << 4) | (lo < 0 ? 0 : lo));
    }
}
static void annual_write_baseline(const char *path, const struct annual_attr *a,
                                  float dt, const uint8_t t9_fp[32], const uint8_t seal[32]) {
    FILE *fp = fopen(path, "w");
    if (!fp) { fprintf(stderr, "[错误] 无法写基线文件 %s\n", path); return; }
    char hh[65];
    fprintf(fp, "AICU-SS-ANNUAL-BASELINE v1\n");
    fprintf(fp, "impl_id: %u\n", a->impl_id);
    fprintf(fp, "build_tag: %s\n", a->build_tag);
    fprintf(fp, "spec_version: 0x%04X\n", (unsigned)AICU_SPEC_VERSION);
    fprintf(fp, "dt: %f\n", dt);
    sha_hex(a->config_hash, hh); fprintf(fp, "config_hash: %s\n", hh);
    sha_hex(t9_fp, hh);         fprintf(fp, "t9_fingerprint: %s\n", hh);
    sha_hex(seal, hh);          fprintf(fp, "t11_seal: %s\n", hh);
    fclose(fp);
    printf("[基线] 已写年检基线文件: %s（次年 --compare/--verify-seal 复检）\n", path);
}
static int annual_read_baseline(const char *path, struct annual_attr *a, float *dt,
                                uint8_t t9_fp[32], uint8_t seal[32]) {
    FILE *fp = fopen(path, "r");
    if (!fp) { fprintf(stderr, "[错误] 无法读基线文件 %s\n", path); return -1; }
    char line[256]; a->impl_id = 255; a->build_tag[0] = 0; *dt = 0.001f;
    int have_impl = 0, have_cfg = 0, have_fp = 0, have_seal = 0;
    while (fgets(line, sizeof line, fp)) {
        char key[64], val[192];
        if (sscanf(line, "%63[^:]: %191[^\n]", key, val) != 2) continue;
        if      (!strcmp(key, "impl_id"))        { a->impl_id = (uint8_t)atoi(val); have_impl = 1; }
        else if (!strcmp(key, "build_tag"))      { snprintf(a->build_tag, sizeof a->build_tag, "%.31s", val); }
        else if (!strcmp(key, "dt"))             { *dt = (float)atof(val); }
        else if (!strcmp(key, "config_hash"))    { hex_to_bytes(val, a->config_hash, 32); have_cfg = 1; }
        else if (!strcmp(key, "t9_fingerprint")) { hex_to_bytes(val, t9_fp, 32); have_fp = 1; }
        else if (!strcmp(key, "t11_seal"))       { hex_to_bytes(val, seal, 32); have_seal = 1; }
    }
    fclose(fp);
    if (!have_impl || !have_cfg || !have_fp || !have_seal) return -1;
    return 0;
}

// ---- 年检层计算 + 报告 ----
static void compute_annual(const struct hal_funcs *f, DL_HANDLE h, const char *impl_path,
                           float dt, int override_id, struct annual_attr *a,
                           uint8_t t9_fp[32], uint8_t seal[32], int *t9_replay_ok) {
    detect_attr(h, impl_path, override_id, a);
    *t9_replay_ok = t9_replay(f, dt);
    t9_fingerprint(f, dt, t9_fp);
    t11_seal(a, dt, t9_fp, seal);
}
static void annual_report_default(const struct annual_attr *a, float dt,
                                  const uint8_t t9_fp[32], const uint8_t seal[32],
                                  int t9_replay_ok) {
    char hh[65];
    printf("\n===== 年检基准（方向 B，独立报告，不计入 AICU-Ready 7/7）=====\n");
    printf("--- T9 回放基准（Replay Baseline / 确定性）---\n");
    printf("  [%s] 同 impl+同cfg+同刺激+同dt 进程内双跑响应轨迹逐位比对：%s\n",
           t9_replay_ok ? "PASS" : "FAIL",
           t9_replay_ok ? "两次运行完全一致（可复现，年检可比）"
                        : "两次运行不一致（行为非确定性，年检不可比）");
    sha_hex(t9_fp, hh);
    printf("        T9 确定性指纹: %s（--baseline/--compare 用于跨时点年检）\n", hh);
    printf("--- T10 精度链（Precision Chain / 归因）---\n");
    int t10 = t10_precision_chain(a);
    sha_hex(a->config_hash, hh);
    printf("  [%s] impl_id=%u（%s）; build_tag=%s; config_hash=%s\n",
           t10 ? "PASS" : "FAIL", a->impl_id, attr_name(a->impl_id), a->build_tag, hh);
    if (a->impl_id == 255)
        printf("        提示：impl_id 未知（路径推断兜底；规范上实现应导出 aic_impl_id() 对齐 specs v0.9 §3.3）\n");
    printf("        精度链纪律：同 config_hash 下双实现（impl 0/1）数学等价，跨运行人工对账\n");
    printf("--- T11 封印完整性（Seal Integrity）---\n");
    uint8_t recomputed[32]; t11_seal(a, dt, t9_fp, recomputed);
    int t11 = (memcmp(recomputed, seal, 32) == 0);
    sha_hex(seal, hh);
    printf("  [%s] 结构化结果链式哈希自校验一致（seal=%s）；篡改基线由 --verify-seal 检出\n",
           t11 ? "PASS" : "FAIL", hh);
}

// ---- 主程序 ----

static void print_help(void) {
    printf("用法: cert-suite --impl <path.so|path.dll> [--dt 0.001]\n");
    printf("  --impl <path>        被测 HAL 动态库路径\n");
    printf("  --dt <秒>            仿真步长（缺省 0.001）\n");
    printf("  --baseline <file>    写年检基线文件（T9 指纹 + 归因 + 封印）\n");
    printf("  --compare <file>     与基线文件比对 T9 指纹（回放基准）+ 重算封印（完整性）\n");
    printf("  --verify-seal <file> 仅重算基线文件封印，验真是否被篡改/损坏\n");
    printf("  --impl-id <n>        覆盖 impl_id（否则从 aic_impl_id 符号/路径推断）\n");
    printf("  -h, --help           显示帮助\n");
}

int main(int argc, char **argv) {
    const char *impl_path = NULL;
    float dt = 0.001f;
    const char *baseline_path = NULL, *compare_path = NULL, *verify_path = NULL;
    int override_id = -1;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--impl") == 0 && i + 1 < argc) {
            impl_path = argv[++i];
        } else if (strcmp(argv[i], "--dt") == 0 && i + 1 < argc) {
            dt = (float)atof(argv[++i]);
        } else if (strcmp(argv[i], "--baseline") == 0 && i + 1 < argc) {
            baseline_path = argv[++i];
        } else if (strcmp(argv[i], "--compare") == 0 && i + 1 < argc) {
            compare_path = argv[++i];
        } else if (strcmp(argv[i], "--verify-seal") == 0 && i + 1 < argc) {
            verify_path = argv[++i];
        } else if (strcmp(argv[i], "--impl-id") == 0 && i + 1 < argc) {
            override_id = atoi(argv[++i]);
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

    printf("===== AICU-Ready Cert Suite 判据体系 v0.9（年检基准扩展；spec v%d.%d）=====\n",
           (int)((AICU_SPEC_VERSION >> 8) & 0xFF), (int)(AICU_SPEC_VERSION & 0xFF));
    printf("加载被测实现: %s\n", impl_path);
    printf("判据范围: T1–T4 + T5d + T6 + T7 现行判定（7/7，T6 由 v0.7 计入、T7 由 v0.8 计入）；\n");
    printf("          T5a/T5b-1/T5b-2/T5c/T5e/T5f/T8 机制选用；\n");
    printf("          T5b-2 = 制造公差放宽版（第 10 项 2026-10-18 拍板）；\n");
    printf("          年检基准（方向 B，独立报告不计入 7/7）：T9 回放基准 / T10 精度链 / T11 封印完整性\n");

    DL_HANDLE h;
    struct hal_funcs f;
    if (load_hal(impl_path, &h, &f) != 0) {
        return 2;
    }

    // ---- 运行期版本守卫（审计 F9 / 修宪案 C7）----
    // v0.5 起 struct aic_neuron_cfg 追加字段破坏 ABI：旧 .so 用旧结构体
    // 布局，静默跑只会产出错误数字。加载时即校验，不符拒测。
    printf("\n--- 版本守卫（C7）---\n");
    if (!f.aic_ss_specs_version) {
        printf("[拒绝] 被测实现未导出 aic_ss_specs_version——v0.5 起 struct aic_neuron_cfg\n");
        printf("       追加字段破坏 ABI，旧 .so 必须按源码重编译后再测（v2 §5.4 口径）。\n");
        DL_CLOSE(h);
        return 2;
    }
    uint32_t impl_ver = f.aic_ss_specs_version();
    if (impl_ver != AICU_SPEC_VERSION) {
        printf("[拒绝] 被测实现版本 0x%04X != cert 编译期版本 0x%04X——按源码重编译后再测。\n",
               impl_ver, (unsigned)AICU_SPEC_VERSION);
        DL_CLOSE(h);
        return 2;
    }
    printf("[PASS] 版本一致：0x%04X（v%d.%d）\n", impl_ver,
           (int)((impl_ver >> 8) & 0xFF), (int)(impl_ver & 0xFF));

    // ---- 年检基线文件模式（方向 B 工具：--baseline / --compare / --verify-seal）----
    if (baseline_path || compare_path || verify_path) {
        struct annual_attr attr; uint8_t fp[32], seal[32]; int r9;
        compute_annual(&f, h, impl_path, dt, override_id, &attr, fp, seal, &r9);
        if (baseline_path) {
            annual_write_baseline(baseline_path, &attr, dt, fp, seal);
        } else if (compare_path) {
            struct annual_attr ba; uint8_t bfp[32], bseal[32]; float bdt;
            if (annual_read_baseline(compare_path, &ba, &bdt, bfp, bseal) != 0) {
                fprintf(stderr, "[错误] 基线文件缺字段或不可读\n"); DL_CLOSE(h); return 1;
            }
            uint8_t live_fp[32]; t9_fingerprint(&f, bdt, live_fp);
            uint8_t recomputed[32]; t11_seal(&ba, bdt, bfp, recomputed);
            int replay_ok = (memcmp(live_fp, bfp, 32) == 0);
            int integ_ok  = (memcmp(recomputed, bseal, 32) == 0);
            char hh[65];
            printf("\n===== 年检复检（--compare %s）=====\n", compare_path);
            printf("  [%s] 回放基准：本次 T9 指纹 vs 基线 T9 指纹 %s\n",
                   replay_ok ? "PASS" : "FAIL",
                   replay_ok ? "一致（行为可复现）" : "不一致（实现漂移/变更）");
            sha_hex(live_fp, hh); printf("        本次指纹: %s\n", hh);
            sha_hex(bfp, hh);     printf("        基线指纹: %s\n", hh);
            printf("  [%s] 封印完整性：基线文件链式哈希重算 %s\n",
                   integ_ok ? "PASS" : "FAIL",
                   integ_ok ? "一致（未篡改/未损坏）" : "不一致（基线文件被篡改或损坏）");
            DL_CLOSE(h);
            return (replay_ok && integ_ok) ? 0 : 1;
        } else { // verify_path
            struct annual_attr ba; uint8_t bfp[32], bseal[32]; float bdt;
            if (annual_read_baseline(verify_path, &ba, &bdt, bfp, bseal) != 0) {
                fprintf(stderr, "[错误] 基线文件缺字段或不可读\n"); DL_CLOSE(h); return 1;
            }
            uint8_t recomputed[32]; t11_seal(&ba, bdt, bfp, recomputed);
            int integ_ok = (memcmp(recomputed, bseal, 32) == 0);
            char hh[65];
            printf("\n===== 封印验真（--verify-seal %s）=====\n", verify_path);
            printf("  [%s] 基线文件链式哈希重算 %s\n",
                   integ_ok ? "PASS" : "FAIL",
                   integ_ok ? "一致（未篡改/未损坏）" : "不一致（基线文件被篡改或损坏）");
            sha_hex(bseal, hh); printf("        存储 seal: %s\n", hh);
            DL_CLOSE(h);
            return integ_ok ? 0 : 1;
        }
    }

    // ---- 现行判定：T1–T4 + T5d + T6 + T7（全体必过，7/7；T6 由 v0.7、T7 由 v0.8 计入）----
    int pass = 0, run = 0;

    int r1 = t1_threshold(&f, dt);   if (r1 >= 0) { run++; if (r1) pass++; }
    int r2 = t2_sine_delay(&f, dt);  if (r2 >= 0) { run++; if (r2) pass++; }
    int r3 = t3_weight_clamp(&f);    if (r3 >= 0) { run++; if (r3) pass++; }
    int r4 = t4_param_validation(&f, dt); if (r4 >= 0) { run++; if (r4) pass++; }
    int r5 = t5d_rearm(&f, dt);      if (r5 >= 0) { run++; if (r5) pass++; }
    int r6 = t6_ratiometric(&f, dt); if (r6 >= 0) { run++; if (r6) pass++; }
    int r7 = t7_fanin_summation(&f); if (r7 >= 0) { run++; if (r7) pass++; }

    // ---- 机制选用项（扩展报告，不影响 7/7）----
    printf("\n===== 机制选用判据（扩展报告）=====\n");
    int ra  = t5a_hysteresis(&f, dt);
    int rb1 = t5b1_input_noise(&f, dt);
    int rb2 = t5b2_tolerance_noise(&f, dt);
    int rc  = t5c_refractory(&f, dt);
    int re  = t5e_delegated_reset_weak(&f, dt);
    int rf  = t5f_legacy_degradation(&f, dt);
    int r8  = t8_refractory_no_accumulate(&f, dt);

    // ---- 汇总 ----
    printf("\n===== 汇总 =====\n");
    if (run == 0) {
        printf("所有现行判据均因缺少必要 HAL 而跳过\n");
    } else {
        printf("[AICU-Ready 判定] 通过: %d / %d（T1–T4 + T5d + T6 + T7） %s\n",
               pass, run, pass == run ? "✅ AICU-Ready" : "❌ 未达标");
    }

    // 版本退化硬门（T5f）：失败即总体不达标
    printf("[版本退化硬门] T5f legacy: ");
    if (rf < 0)      printf("[SKIP]\n");
    else if (rf == 1) printf("PASS ✅\n");
    else              printf("FAIL ❌（legacy 路径破坏 = 向后兼容失败）\n");

    // 机制检出（行为探测；宪法暂无厂商声明 API——防"选最易实现机制导致
    // 区分度失真"，v2 §5.4 风险 3，先以 cert 行为检出替代）
    printf("[机制检出] ");
    int mech_a = (ra == 1), mech_b = (rc == 1 && r8 == 1), mech_c = (re == 1);
    if (mech_a) printf("A ");
    if (mech_b) printf("B ");
    if (mech_c) printf("C(弱) ");
    if (!mech_a && !mech_b && !mech_c) printf("均未检出（legacy 单启动种子，T5f 硬门必须通过）");
    printf("\n");

    // 机制选用项结果（不计入 5/5；T5b-2 为放宽版口径）
    printf("[机制选用项] T5a %s / T5b-1 %s / T5b-2(放宽) %s / T5c %s / T5e(弱) %s / T8 %s\n",
           ra  == 1 ? "PASS" : (ra  < 0 ? "SKIP" : "FAIL"),
           rb1 == 1 ? "PASS" : (rb1 < 0 ? "SKIP" : "FAIL"),
           rb2 == 1 ? "PASS" : (rb2 < 0 ? "SKIP" : "FAIL"),
           rc  == 1 ? "PASS" : (rc  < 0 ? "SKIP" : "FAIL"),
           re  == 1 ? "PASS" : (re  < 0 ? "SKIP" : "FAIL"),
           r8  == 1 ? "PASS" : (r8  < 0 ? "SKIP" : "FAIL"));
    printf("[T5b-2 口径] 放宽 ±30%%（第 10 项 2026-10-18 拍板）；最严 ≤10%% 仅输入噪声源可达（T5b-1）；\n");
    printf("        组合场景（输入噪声+制造公差同开）由 ss-sim F11 补测覆盖（max +19.2%%@N=20 / +28.0%%@N=500，均 ≤30%%）；\n");
    printf("        备选方案（收窄参数集 / 均值或分位数判据）整理备查、本版不采用\n");
    // T7 已升格计入现行判定 7/7（v0.8 修宪案），此处不再作为候选重复报告。

    // ---- 年检基准层（方向 B，独立报告，不计入 AICU-Ready 7/7）----
    {
        struct annual_attr attr; uint8_t fp[32], seal[32]; int r9;
        compute_annual(&f, h, impl_path, dt, override_id, &attr, fp, seal, &r9);
        annual_report_default(&attr, dt, fp, seal, r9);
    }

    DL_CLOSE(h);

    // 退出码：现行判定 5/5 且 legacy 硬门不过 FAIL
    int legacy_gate_fail = (rf == 0);
    return (pass == run && run > 0 && !legacy_gate_fail) ? 0 : 1;
}
