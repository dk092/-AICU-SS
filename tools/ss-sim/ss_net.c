// tools/ss-sim/ss_net.c — 网络引擎层实现
//
// 技巧：先 #include ss_neuron.c + ss_synapse.c，这样两个文件里的
// static 多实例接口（aic_ss_neuron_state / aic_ss_neuron_init_state /
// aic_ss_neuron_step / aic_ss_synapse_state / aic_ss_syn_init_state /
// aic_ss_syn_inject 等）在本翻译单元里可见。
// 然后实现 ss_net_run / ss_net_step / ss_net_init_states。
//
// 注意：为了避免 net_load.h 里的 "typedef struct aic_ss_neuron_state aic_ss_neuron_state"
// 与 ss_neuron.c 里的匿名 typedef 冲突（两者不完全等价），本文件不 include net_load.h，
// 而是在这里直接定义 struct ss_net 和 struct ss_syn_node（布局与 net_load.h 保持一致）。
//
// 警告：本文件**不能**编进 libss-sim.so（会产生 aic_hal_* 全局符号重复），
// 只能编进 ss-sim 主程序。

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

// === 先 include 依赖的源文件（拿 static 多实例接口）===
#include "ss_neuron.c"
#include "ss_synapse.c"

// === 为了不 include net_load.h，自己定义 struct ss_syn_node 和 struct ss_net ===
// 布局必须与 net_load.h 保持完全一致。

struct ss_syn_node {
    int     pre_id;
    int     post_id;
    int8_t  weight;
    float   unit_current;
};

struct ss_net {
    int neuron_count;
    int synapse_count;
    struct aic_neuron_cfg *neuron_cfgs;
    aic_ss_neuron_state   *neurons;     // 指向 ss_neuron.c 里定义的完整类型
    struct ss_syn_node    *synapses;
};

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

    if (spike_total) memset(spike_total, 0, sizeof(int) * (size_t)net->neuron_count);

    for (int step = 0; step < total_steps; step++) {
        // 1. 计算每个神经元这一步的外部输入电压（fan-in 不走电压域，见下）
        for (int i = 0; i < net->neuron_count; i++) {
            input_voltage[i] = input_fn ? input_fn(i, step, dt_s) : 0.0f;
        }

        // 2. 跑一步（fanin 作为突触后电流直接进入积分器）
        int fires = ss_net_step(net, step, dt_s, input_voltage, fanin, fire_count);
        total_fires += fires;

        // 3. 记录 fire_log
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

        // 4. 突触后电流按膜时间常数指数衰减（Euler：fanin *= 1 - dt/tau），
        //    再累加本步 spike 产生的注入——形成 EPSP 时间总和
        for (int i = 0; i < net->neuron_count; i++) {
            float tau = net->neurons[i].cfg.tau;
            if (tau <= 0.0f) tau = 1.0f;
            float decay = 1.0f - dt_s / tau;
            if (decay < 0.0f) decay = 0.0f;   // dt > tau 时一步耗尽
            fanin[i] *= decay;
        }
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
                fanin[syn->post_id] += aic_ss_syn_inject(&tmp_state);
            }
        }
    }

    free(fanin);
    free(input_voltage);
    free(fire_count);
    return total_fires;
}
