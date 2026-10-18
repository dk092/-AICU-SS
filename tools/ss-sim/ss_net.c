// tools/ss-sim/ss_net.c — 网络引擎层实现
//
// 多实例接口（aic_ss_neuron_state / aic_ss_synapse_state 及其 ops）经
// ss_neuron_multi.h 拿到（唯一定义点，缺口 B 重构）；不再 #include ss_neuron.c /
// ss_synapse.c —— 那会把 aic_hal_* 全局符号拖入本 TU，导致无法编进 libss-sim.so。
// struct ss_net / struct ss_syn_node 来自 net_load.h（唯一定义点）。
//
// 现本文件可独立编进 libss-sim.so（与 ss_neuron.c / ss_synapse.c 链接、不重编），
// 使 aic_net_* 网络原语可被 cert 经 dlsym 导出探测（缺口 B 闭合）。

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

// === 多实例接口（唯一定义点）+ 网络 struct（net_load.h 提供 ss_net / ss_syn_node）===
#include "ss_neuron_multi.h"
#include "net_load.h"
#include "aicu_neuron_net.h"   // aic_net_* 契约声明 + aic_net_input + AIC_MAX_FANIN/OUT

// === 自己的头 ===
#include "ss_net.h"

// ---- ss_net_init_states：为每个 neurons[i] 分配 + 初始化 aic_ss_neuron_state ----
int ss_net_init_states(struct ss_net *net) {
    if (!net || !net->neuron_cfgs) return -1;
    if (net->neuron_count <= 0) return -1;

    net->neurons = (aic_ss_neuron_state *)calloc(
        (size_t)net->neuron_count, sizeof(aic_ss_neuron_state));
    if (!net->neurons) return -1;

    for (int i = 0; i < net->neuron_count; i++) {
        float dt = net->neuron_cfgs[i].dt;
        if (dt <= 0.0f) dt = 0.001f;
        aic_ss_neuron_init_state(&net->neurons[i],
                                 &net->neuron_cfgs[i], dt);
    }
    return 0;
}

void ss_net_free_states(struct ss_net *net) {
    if (!net) return;
    free(net->neurons);
    net->neurons = NULL;
}

// ---- ss_net_step：一步网络仿真 ----
//   fanin: float[net->neuron_count]，每个神经元当前承受的突触后电流 (A)，
//          由 ss_net_run 维护（上一步 spike 注入、之后按膜时间常数衰减）。
//          传 NULL 等效纯外部输入（用于单神经元场景）。
int ss_net_step(struct ss_net *net, int step, float dt_s,
                const float *input_voltage, const float *fanin,
                int *fire_count) {
    (void)step;    // 预留参数
    (void)dt_s;    // 步长已由各神经元 cfg.dt 携带，此处不使用
    if (!net || !input_voltage || !fire_count) return 0;
    if (!net->neurons) return 0;

    int total_fires = 0;

    for (int i = 0; i < net->neuron_count; i++) {
        // 外部输入电压 → 电流（与 aic_ss_voltage_to_current 一致），
        // 再加上突触后电流 fanin[i]（单位 A，直接进膜电位积分器）
        float tau = net->neurons[i].cfg.tau;
        if (tau <= 0.0f) tau = 1.0f;
        float i_in = input_voltage[i] / tau + (fanin ? fanin[i] : 0.0f);

        aic_ss_neuron_step(&net->neurons[i], i_in);

        fire_count[i] = net->neurons[i].spiked ? 1 : 0;
        if (fire_count[i]) total_fires++;
    }

    return total_fires;
}

// ---- ss_net_run：完整网络仿真 ----
//
// fan-in 传播策略（事件驱动突触 + EPSP 衰减）：
//   step N 开头：input_voltage[i] = 外部输入（input_fn）
//   step N 中间：ss_net_step → i_in = 外部输入/tau + fanin[i] → fire_count
//   step N 末尾：fanin[i] 先按膜时间常数衰减（fanin *= 1 - dt/tau），
//                再根据 fire_count 累加本步 spike 的注入
//                （fanin[post] += weight × unit_current，若 pre 在 step N spike）
//
// 单位约定（重要）：
//   仿真器的电流标度由神经元输入路径确立——外部驱动 v (V) 换算为
//   I = v / tau (A)，例如 2.8 V @ tau=0.01 s → 280 A。突触 unit_current
//   必须落在同一标度上才能对膜电位产生可见影响：100 A/单位权重 ≈
//   0.1 V/步的膜电位 kicks（与外部驱动的 0.28 V/步同量级）。
//   单个 weight=7 的突触事件（700 A）不足以一次越过 2.0 V 阈值——
//   需要多个突触事件的时间总和，这正是 LIF 神经元应有的行为。

int ss_net_run(struct ss_net *net, int total_steps, float dt_s,
               float (*input_fn)(int, int, float),
               int *fire_log, int *spike_total) {
    if (!net || total_steps <= 0) return 0;

    int total_fires = 0;

    float *fanin        = (float *)calloc((size_t)net->neuron_count, sizeof(float));
    float *input_voltage = (float *)calloc((size_t)net->neuron_count, sizeof(float));
    int   *fire_count    = (int *)calloc((size_t)net->neuron_count, sizeof(int));

    if (!fanin || !input_voltage || !fire_count) {
        free(fanin); free(input_voltage); free(fire_count);
        return 0;
    }

    // 突触延迟事件队列（C6 扩展缺口 C：尊重 aic_net_connect 的 delay 参数）
    //   模型：突触传播固有 1 step（同 v0.5 行为），delay 提供额外 round(delay/dt) 步；
    //   delay <= 0 退化为固有 1-step 突触传播（向后兼容既有零延迟连接）。
    int   ev_cap   = net->synapse_count * 4 + 16;
    int   ev_count = 0;
    int  *ev_post  = (int *)calloc((size_t)ev_cap, sizeof(int));
    float *ev_amt  = (float *)calloc((size_t)ev_cap, sizeof(float));
    int  *ev_due   = (int *)calloc((size_t)ev_cap, sizeof(int));
    if (!ev_post || !ev_amt || !ev_due) {
        free(fanin); free(input_voltage); free(fire_count);
        free(ev_post); free(ev_amt); free(ev_due);
        return 0;
    }

    if (spike_total) memset(spike_total, 0, sizeof(int) * (size_t)net->neuron_count);

    for (int step = 0; step < total_steps; step++) {
        // 1. 计算每个神经元这一步的外部输入电压
        for (int i = 0; i < net->neuron_count; i++) {
            input_voltage[i] = input_fn ? input_fn(i, step, dt_s) : 0.0f;
        }

        // 2. 突触后电流按膜时间常数指数衰减（Euler：fanin *= 1 - dt/tau）
        for (int i = 0; i < net->neuron_count; i++) {
            float tau = net->neurons[i].cfg.tau;
            if (tau <= 0.0f) tau = 1.0f;
            float decay = 1.0f - dt_s / tau;
            if (decay < 0.0f) decay = 0.0f;   // dt > tau 时一步耗尽
            fanin[i] *= decay;
        }
        // 2b. 处理到期突触事件（C6 扩展：delay 最小实现）
        int w = 0;
        for (int e = 0; e < ev_count; e++) {
            if (ev_due[e] == step) {
                fanin[ev_post[e]] += ev_amt[e];
            } else {
                if (w != e) {
                    ev_post[w] = ev_post[e]; ev_amt[w] = ev_amt[e]; ev_due[w] = ev_due[e];
                }
                w++;
            }
        }
        ev_count = w;

        // 3. 跑一步（fanin 作为突触后电流直接进入积分器）
        int fires = ss_net_step(net, step, dt_s, input_voltage, fanin, fire_count);
        total_fires += fires;

        // 4. 记录 fire_log / spike_total
        if (fire_log) {
            for (int i = 0; i < net->neuron_count; i++) {
                fire_log[(int)step * net->neuron_count + i] = fire_count[i];
            }
        }
        if (spike_total) {
            for (int i = 0; i < net->neuron_count; i++) {
                if (fire_count[i]) spike_total[i]++;
            }
        }

        // 5. push 本步 spike 的突触事件（含 delay）
        for (int j = 0; j < net->synapse_count; j++) {
            const struct ss_syn_node *syn = &net->synapses[j];
            if (syn->pre_id >= 0 && syn->pre_id < net->neuron_count
                && syn->post_id >= 0 && syn->post_id < net->neuron_count
                && fire_count[syn->pre_id]) {
                struct aic_synapse_cfg scfg;
                scfg.weight       = syn->weight;
                scfg.unit_current = syn->unit_current;
                aic_ss_synapse_state tmp_state;
                aic_ss_syn_init_state(&tmp_state, &scfg);
                float amt = aic_ss_syn_inject(&tmp_state);
                int due = step + 1 + (int)(syn->delay / dt_s + 0.5f);  // round
                if (ev_count >= ev_cap) {
                    ev_cap *= 2;
                    int  *np = (int *)realloc(ev_post, sizeof(int)*(size_t)ev_cap);
                    float *na = (float *)realloc(ev_amt, sizeof(float)*(size_t)ev_cap);
                    int  *nd = (int *)realloc(ev_due, sizeof(int)*(size_t)ev_cap);
                    if (!np || !na || !nd) {  // realloc 失败：丢弃后续事件，不崩溃
                        free(np ? np : ev_post); free(na ? na : ev_amt); free(nd ? nd : ev_due);
                        ev_cap /= 2;
                    } else {
                        ev_post = np; ev_amt = na; ev_due = nd;
                    }
                }
                if (ev_count < ev_cap) {
                    ev_post[ev_count] = syn->post_id;
                    ev_amt[ev_count]  = amt;
                    ev_due[ev_count]  = due;
                    ev_count++;
                }
            }
        }
    }

    free(fanin);
    free(input_voltage);
    free(fire_count);
    free(ev_post);
    free(ev_amt);
    free(ev_due);
    return total_fires;
}

// ===========================================================================
// 宪法网络原语 aic_net_*（缺口 B：v0.6 已契约声明，本期落地参考实现）
//
// 承载类型：opaque handle `aic_net`（specs 不透明）以 `struct aic_net_impl`
// 为实际类型，其首成员是 `struct ss_net`（loader / ss_net_* 视角）。这样
// 复用既有网络引擎逻辑，又不污染 net_load.h 的 loader struct。
//
// 设计选择（阐述）：specs 的 aic_net_connect(pre, post, weight, delay) 不携带
// unit_current——参考实现取固定默认值 AIC_NET_DEFAULT_UNIT_CURRENT（与 ss_net_run
// 既有电流标度 100 A/单位权重一致），使 weight×unit_current 落在与外部驱动
// 同量级（详见 ss_net_run 单位约定注释）。若未来契约要显式传 unit_current，
// 再修订 aic_net_connect 签名（破坏性变更，需 bump）。
// ===========================================================================

#define AIC_NET_MAX_NEURONS          256
#define AIC_NET_DEFAULT_UNIT_CURRENT 100.0f   // A / 单位权重（与 ss_net_run 标度一致）

struct aic_net_impl {
    struct ss_net  base;                 // 必须首成员（ss_net_* / loader 视角）
    // 引擎运行时（由 aic_net_step 惰性分配 / 维护，跨步持久——EPSP 时间总和的关键）
    float *fanin;                       // [neuron_count] 突触后电流（按 tau 衰减）
    int   *ev_post; float *ev_amt; int *ev_due;   // 突触延迟事件队列
    int    ev_cap, ev_count;
    int    engine_step;                  // 累计步数（delay 到期判定基准）
    int   *last_fire;                   // [neuron_count] 上一步是否 spike（参考实现读回用）
    // 外部输入累积缓冲（aic_net_set_input）+ 权威源健康表（缺口 D 降级用）
    int              input_count;
    struct aic_net_input input_buf[AIC_MAX_FANIN];
    uint8_t          authority_health[256];
};

#define IM(anet) ((struct aic_net_impl *)(anet))

aic_net *aic_net_create(void) {
    struct aic_net_impl *im = (struct aic_net_impl *)calloc(1, sizeof(*im));
    // 权威源健康表默认全健康（设计注记 §3：失效是显式事件，默认信任避免
    // 「忘设健康表 = 全聋」陷阱；与 #19「主源健康 = 常态」一致）
    if (im) memset(im->authority_health, 1, sizeof(im->authority_health));
    return (aic_net *)im;
}

void aic_net_destroy(aic_net *anet) {
    struct aic_net_impl *im = IM(anet);
    if (!im) return;
    ss_net_free_states(&im->base);
    free(im->base.neuron_cfgs);
    free(im->base.synapses);
    free(im->fanin);
    free(im->ev_post); free(im->ev_amt); free(im->ev_due);
    free(im->last_fire);
    free(im);
}

aic_neuron_id aic_net_add_neuron(aic_net *anet, const struct aic_neuron_cfg *cfg) {
    struct aic_net_impl *im = IM(anet);
    if (!im || !cfg) return AIC_NET_INVALID_ID;
    int idx = im->base.neuron_count;                  // 0-based 内部索引
    if (idx >= AIC_NET_MAX_NEURONS) return AIC_NET_INVALID_ID;
    struct aic_neuron_cfg *p = (struct aic_neuron_cfg *)realloc(
        im->base.neuron_cfgs, sizeof(*p) * (size_t)(idx + 1));
    if (!p) return AIC_NET_INVALID_ID;
    im->base.neuron_cfgs = p;
    im->base.neuron_cfgs[idx] = *cfg;
    im->base.neuron_count++;
    return (aic_neuron_id)(idx + 1);                  // 1-based 句柄（0 留作 INVALID_ID）
}

int aic_net_connect(aic_net *anet, aic_neuron_id pre, aic_neuron_id post,
                    int8_t weight, float delay) {
    struct aic_net_impl *im = IM(anet);
    if (!im) return 0;
    // 句柄 1-based → 索引 0-based（ss_net_run 消费 0-based pre/post_id）
    if (pre < 1 || pre > im->base.neuron_count
        || post < 1 || post > im->base.neuron_count) return 0;
    int pre_i = (int)pre - 1, post_i = (int)post - 1;
    // fan-in / fan-out 宪法上限（与 AIC_MAX_FANIN/OUT 对齐）
    int fanin = 0, fanout = 0;
    for (int j = 0; j < im->base.synapse_count; j++) {
        if (im->base.synapses[j].post_id == post_i) fanin++;
        if (im->base.synapses[j].pre_id == pre_i)   fanout++;
    }
    if (fanin >= AIC_MAX_FANIN || fanout >= AIC_MAX_FANOUT) return 0;
    // 权重钳制 [−7,+7]（与 loader 一致）
    if (weight > AIC_SYN_WEIGHT_MAX) weight = AIC_SYN_WEIGHT_MAX;
    if (weight < AIC_SYN_WEIGHT_MIN) weight = AIC_SYN_WEIGHT_MIN;
    struct ss_syn_node *s = (struct ss_syn_node *)realloc(
        im->base.synapses, sizeof(*s) * (size_t)(im->base.synapse_count + 1));
    if (!s) return 0;
    im->base.synapses = s;
    struct ss_syn_node *n = &im->base.synapses[im->base.synapse_count++];
    n->pre_id = pre_i; n->post_id = post_i; n->weight = weight;
    n->unit_current = AIC_NET_DEFAULT_UNIT_CURRENT;   // 契约未传 unit_current，取默认
    n->delay = delay;
    return 1;
}

int8_t aic_net_get_weight(aic_net *anet, aic_neuron_id pre, aic_neuron_id post) {
    struct aic_net_impl *im = IM(anet);
    if (!im) return 0;
    int pre_i = (pre >= 1) ? (int)pre - 1 : -1;
    int post_i = (post >= 1) ? (int)post - 1 : -1;
    for (int j = 0; j < im->base.synapse_count; j++) {
        if (im->base.synapses[j].pre_id == pre_i && im->base.synapses[j].post_id == post_i)
            return im->base.synapses[j].weight;
    }
    return 0;
}

int aic_net_set_input(aic_net *anet, const aic_net_input *in) {
    struct aic_net_impl *im = IM(anet);
    if (!im || !in) return 0;
    if (in->target < 1 || in->target > im->base.neuron_count) return 0;
    if (im->input_count >= AIC_MAX_FANIN) return 0;   // 缓冲容量 = 单步 fan-in 上限
    im->input_buf[im->input_count++] = *in;            // 累积，aic_net_step 消费后清零
    return 1;
}

void aic_net_set_authority_health(aic_net *anet, uint8_t source_id, int healthy) {
    struct aic_net_impl *im = IM(anet);
    if (!im) return;
    im->authority_health[source_id] = (uint8_t)(healthy ? 1 : 0);
}

// 惰性确保引擎 buffers 已分配（按当前 neuron_count）；neuron 增量后再 step 时
// 简单按新计数 realloc 扩容（cert / 常规用法均在 add 完毕后 step）。
static void aic_net_ensure_engine(struct aic_net_impl *im, int n) {
    if (im->fanin && im->ev_post) {
        // 已在；若容量不足（罕见：step 间新增神经元）扩容 fanin
        if (n > 0 && im->ev_cap < n * 4 + 16) {
            int cap = n * 4 + 16;
            float *nf = (float *)realloc(im->fanin, sizeof(float) * (size_t)cap);
            if (nf) im->fanin = nf;
        }
        return;
    }
    im->fanin = (float *)calloc((size_t)n, sizeof(float));
    im->ev_cap = n * 4 + 16;
    im->ev_count = 0;
    im->ev_post = (int *)calloc((size_t)im->ev_cap, sizeof(int));
    im->ev_amt  = (float *)calloc((size_t)im->ev_cap, sizeof(float));
    im->ev_due  = (int *)calloc((size_t)im->ev_cap, sizeof(int));
    im->last_fire = (int *)calloc((size_t)n, sizeof(int));
}

// 推进一个积分步（缺口 B 落地 + 复用 ss_net_run 的 fan-in / delay 逻辑，跨步持久状态）
int aic_net_step(aic_net *anet, float dt) {
    struct aic_net_impl *im = IM(anet);
    if (!im || dt <= 0.0f) return 0;
    struct ss_net *net = &im->base;
    if (net->neuron_count <= 0) return 0;
    if (!net->neurons) ss_net_init_states(net);   // 惰性初始化多实例状态
    if (!net->neurons) return 0;

    aic_net_ensure_engine(im, net->neuron_count);
    if (!im->fanin || !im->ev_post) return 0;

    int step = im->engine_step;
    int n = net->neuron_count;

    // 1. 外部输入电压裁定（#19 §6.5 算法化，设计注记 §2）：逐步门控，仅外部
    //    输入受裁定——突触事件是物理量、保持平权可加（T7 时间总和不受影响）。
    //     第一遍：按 target 统计健康/失效权威输入数（priority==255=权威，
    //             契约 v0.6；其余含 0 =佐证；中间值 1..254 二值化，诚实保留）
    //     第二遍：门控求和——权威在场→放行全部（主源+佐证均可触发）；
    //             权威全失效→降级平权放行（防全聋）；纯佐证→压制（误报面）
    float *input_voltage = (float *)calloc((size_t)n, sizeof(float));
    int   *auth_ok       = (int *)calloc((size_t)n, sizeof(int));
    int   *auth_dead     = (int *)calloc((size_t)n, sizeof(int));
    if (!input_voltage || !auth_ok || !auth_dead) {
        free(input_voltage); free(auth_ok); free(auth_dead);
        return 0;
    }
    for (int k = 0; k < im->input_count; k++) {
        uint16_t t = im->input_buf[k].target;
        if (t < 1 || t > (uint16_t)n) continue;
        if (im->input_buf[k].priority != 255) continue;      // 佐证不参与权威统计
        if (im->authority_health[im->input_buf[k].source_id]) auth_ok[t - 1]++;
        else                                                  auth_dead[t - 1]++;
    }
    for (int k = 0; k < im->input_count; k++) {
        uint16_t t = im->input_buf[k].target;
        if (t < 1 || t > (uint16_t)n) continue;
        if (auth_ok[t - 1] > 0 || auth_dead[t - 1] > 0)
            input_voltage[t - 1] += im->input_buf[k].voltage;
    }
    free(auth_ok);
    free(auth_dead);
    im->input_count = 0;

    // 2. 突触后电流按膜时间常数指数衰减（Euler：fanin *= 1 - dt/tau）
    for (int i = 0; i < n; i++) {
        float tau = net->neurons[i].cfg.tau;
        if (tau <= 0.0f) tau = 1.0f;
        float decay = 1.0f - dt / tau;
        if (decay < 0.0f) decay = 0.0f;
        im->fanin[i] *= decay;
    }
    // 2b. 处理到期突触延迟事件（C6 扩展：delay 最小实现）
    int w = 0;
    for (int e = 0; e < im->ev_count; e++) {
        if (im->ev_due[e] == step) {
            im->fanin[im->ev_post[e]] += im->ev_amt[e];
        } else {
            if (w != e) {
                im->ev_post[w] = im->ev_post[e];
                im->ev_amt[w]  = im->ev_amt[e];
                im->ev_due[w]  = im->ev_due[e];
            }
            w++;
        }
    }
    im->ev_count = w;

    // 3. 跑一步（fanin 作为突触后电流直接进入积分器）
    int *fire_count = (int *)calloc((size_t)n, sizeof(int));
    if (!fire_count) { free(input_voltage); return 0; }
    int fires = ss_net_step(net, step, dt, input_voltage, im->fanin, fire_count);
    for (int i = 0; i < n; i++) im->last_fire[i] = fire_count[i];   // 读回用

    // 5. push 本步 spike 的突触事件（含 delay；round(delay/dt) 步后注入）
    for (int j = 0; j < net->synapse_count; j++) {
        const struct ss_syn_node *syn = &net->synapses[j];
        if (syn->pre_id >= 0 && syn->pre_id < n
            && syn->post_id >= 0 && syn->post_id < n
            && fire_count[syn->pre_id]) {
            struct aic_synapse_cfg scfg;
            scfg.weight = syn->weight;
            scfg.unit_current = syn->unit_current;
            aic_ss_synapse_state tmp_state;
            aic_ss_syn_init_state(&tmp_state, &scfg);
            float amt = aic_ss_syn_inject(&tmp_state);
            int due = step + 1 + (int)(syn->delay / dt + 0.5f);   // round
            if (im->ev_count >= im->ev_cap) {
                int ncap = im->ev_cap * 2;
                int  *np = (int *)realloc(im->ev_post, sizeof(int) * (size_t)ncap);
                float *na = (float *)realloc(im->ev_amt, sizeof(float) * (size_t)ncap);
                int  *nd = (int *)realloc(im->ev_due, sizeof(int) * (size_t)ncap);
                if (!np || !na || !nd) {   // realloc 失败：丢弃后续事件，不崩溃
                    free(np ? np : im->ev_post);
                    free(na ? na : im->ev_amt);
                    free(nd ? nd : im->ev_due);
                } else {
                    im->ev_post = np; im->ev_amt = na; im->ev_due = nd; im->ev_cap = ncap;
                }
            }
            if (im->ev_count < im->ev_cap) {
                im->ev_post[im->ev_count] = syn->post_id;
                im->ev_amt[im->ev_count]  = amt;
                im->ev_due[im->ev_count]  = due;
                im->ev_count++;
            }
        }
    }

    free(input_voltage);
    free(fire_count);
    im->engine_step++;
    return fires;
}

// ---- 参考实现读回（诊断，非 specs 契约；供 cert T7 / 单测做每神经元可见性）----
int aic_net_read_spike(aic_net *anet, aic_neuron_id id) {
    struct aic_net_impl *im = IM(anet);
    if (!im || !im->last_fire) return 0;
    if (id < 1 || id > im->base.neuron_count) return 0;
    return im->last_fire[id - 1];
}

float aic_net_read_membrane(aic_net *anet, aic_neuron_id id) {
    struct aic_net_impl *im = IM(anet);
    if (!im || !im->base.neurons) return 0.0f;
    if (id < 1 || id > im->base.neuron_count) return 0.0f;
    return aic_ss_neuron_read(&im->base.neurons[id - 1]);
}
