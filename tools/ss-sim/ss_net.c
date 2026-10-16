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
int ss_net_step(struct ss_net *net, int step, float dt_s,
                const float *input_voltage, int *fire_count) {
    (void)step;  // 预留参数
    if (!net || !input_voltage || !fire_count) return 0;
    if (!net->neurons) return 0;

    int total_fires = 0;

    for (int i = 0; i < net->neuron_count; i++) {
        // 电压 → 电流：I_in = v / tau（与 aic_ss_voltage_to_current 一致）
        float tau = net->neurons[i].cfg.tau;
        if (tau <= 0.0f) tau = 1.0f;
        float v = input_voltage[i];
        float i_in = v / tau;

        aic_ss_neuron_step(&net->neurons[i], i_in);

        fire_count[i] = net->neurons[i].spiked ? 1 : 0;
        if (fire_count[i]) total_fires++;
    }

    return total_fires;
}

// ---- ss_net_run：完整网络仿真 ----
//
// fan-in 传播策略：
//   step N 开头：input = 外部输入（input_fn） + 上一轮积累的 fanin[N-1] × tau
//   step N 中间：ss_net_step → fire_count
//   step N 末尾：根据 fire_count 计算这一步产生的 fanin[N]
//                fanin[N][post] += weight × unit_current（若 pre 在 step N spike 了）
//   step N+1 开头：fanin[N] × tau 累加到 input_voltage
//
// 电流 → 电压换算：v_in = I_in × tau
//   因为 ss_net_step 内部会 v/tau → I，和 fanin × tau 抵消回去。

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
        // 1. 计算每个神经元这一步的输入 = 外部输入 + fan-in（从上一步 spike 来的）
        for (int i = 0; i < net->neuron_count; i++) {
            float external = input_fn ? input_fn(i, step, dt_s) : 0.0f;
            float tau = net->neurons[i].cfg.tau;
            if (tau <= 0.0f) tau = 1.0f;
            // fanin[i] 存的是注入电流 (A)，换算回电压 × tau
            input_voltage[i] = external + fanin[i] * tau;
        }

        // 2. 跑一步
        int fires = ss_net_step(net, step, dt_s, input_voltage, fire_count);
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

        // 4. 清零 fanin，然后根据 fire_count 计算**这一步 spike 产生的 fan-in**
        memset(fanin, 0, sizeof(float) * (size_t)net->neuron_count);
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
        // 此时 fanin[i] 存的是"step 这一步 spike → 注入后神经元的总电流"
        // 下一轮 step=step+1 开头会用
    }

    free(fanin);
    free(input_voltage);
    free(fire_count);
    return total_fires;
}
