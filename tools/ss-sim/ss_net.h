// tools/ss-sim/ss_net.h — AICU-SS 网络引擎层（fan-in / fan-out 多神经元 SNN）
//
// 定位：在 ss_neuron.c + ss_synapse.c 的单原语之上，提供网络级仿真能力。
// 内部通过 #include 访问 ss_neuron.c/ss_synapse.c 的 static 多实例接口。
// 本模块不进 specs/ 宪法——网络互连是应用层逻辑，宪法只管单神经元 + 单突触。
//
// 不编进动态库 libss-sim.so（否则 aic_hal_* 符号重复），只编进 ss-sim 主程序。

#ifndef SS_NET_H
#define SS_NET_H

#include <stdint.h>
#include "aicu_neuron_interface.h"
#include "aicu_synapse_interface.h"

#ifdef __cplusplus
extern "C" {
#endif

// 网络结构前向声明（完整定义见 net_load.h；ss_net.c 内部会自己 #include
// ss_neuron.c + ss_synapse.c 拿到 aic_ss_neuron_state 的完整布局）。
struct ss_net;

// 为每个神经元分配运行时状态。
// 内部调用 aic_ss_neuron_init_state（static，通过 include 可见）。
// 成功返回 0，失败返回 -1。
int ss_net_init_states(struct ss_net *net);

// 释放 ss_net_init_states 分配的 neurons[] 数组（不释放 net 本身、不释放 neuron_cfgs/synapses）。
void ss_net_free_states(struct ss_net *net);

// 跑一步网络仿真。
//   net:          已初始化状态的网络
//   step:         当前时间步序号（0-based，预留，当前未使用）
//   dt_s:         离散步长 (s)（预留，步长由各神经元 cfg.dt 携带）
//   input_voltage: float[net->neuron_count]，每个神经元这一步的外部输入电压（V）
//   fanin:        float[net->neuron_count]，每个神经元当前承受的突触后电流（A），
//                 由 ss_net_run 维护；传 NULL 等效纯外部输入
//   fire_count:   int[net->neuron_count]，输出：这一步每个神经元是否 spike（0 / 1）
//
// 工作流程（事件驱动突触）：
//   1. 对每个神经元：i_in = 外部输入/tau + fanin[i] → Euler 积分一步
//   2. fan-in 电流的生命周期由 ss_net_run 管理：spike 时注入、
//      随后按膜时间常数指数衰减（EPSP 时间总和）
//
// 返回这一步总 spike 数。
int ss_net_step(struct ss_net *net, int step, float dt_s,
                const float *input_voltage, const float *fanin,
                int *fire_count);

// 跑完整网络仿真。
//   net:         已加载 + 已初始化状态
//   total_steps: 总步数
//   dt_s:        步长
//   input_fn:    回调：给定 neuron_id + step_index，返回外部输入电压
//   fire_log:    int[total_steps × neuron_count]（可 NULL），输出每个时间步每个神经元是否 spike
//   spike_total: int[neuron_count]（可 NULL），输出每个神经元总 spike 数
//
// 返回总 spike 数（所有神经元所有步之和）。
int ss_net_run(struct ss_net *net, int total_steps, float dt_s,
               float (*input_fn)(int neuron_id, int step_index, float dt_s),
               int *fire_log, int *spike_total);

#ifdef __cplusplus
}
#endif

#endif // SS_NET_H
