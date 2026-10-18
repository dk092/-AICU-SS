// tools/ss-sim/ss_net.h — AICU-SS 网络引擎层（fan-in / fan-out 多神经元 SNN）
//
// 定位：在 ss_neuron.c + ss_synapse.c 的单原语之上，提供网络级仿真能力。
// 多实例接口经 ss_neuron_multi.h 共享（P1 重构后不再靠 include .c 文件）。
// 本模块不进 specs/ 宪法——网络互连是应用层逻辑，宪法只管单神经元 + 单突触。
//
// P1（缺口 B 导出重构）后：ss_net.c 已可编进 libss-sim.so（aic_net_* 契约层导出），
// 同时仍编进 ss-sim 主程序（struct ss_net 视角的 ss_net_run 等）。

#ifndef SS_NET_H
#define SS_NET_H

#include <stdint.h>
#include "aicu_neuron_interface.h"
#include "aicu_synapse_interface.h"
#include "aicu_neuron_net.h"

#ifdef __cplusplus
extern "C" {
#endif

// 网络结构前向声明（完整定义见 net_load.h；多实例接口经 ss_neuron_multi.h 共享）。
struct ss_net;

// 为每个神经元分配运行时状态。
// 内部调用 aic_ss_neuron_init_state（多实例接口，ss_neuron_multi.h 声明）。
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

// 参考实现读回（诊断，非 specs 契约）：aic_net_* 承载类型的每神经元可见性。
// AIC_EXPORT（2026-10-18 固件网络层轮修复）：PE 链接器只导出显式 dllexport，
// 此前两个诊断读回在 Windows DLL 导出表中缺失 → cert T7-1 计数整段跳过、
// 呈现假 FAIL（Linux ELF 默认可见性无此问题）。声明 AIC_EXPORT 化使两侧
// 导出面对称；诊断函数仍不进 specs/（缺口 B 修宪案文档「诊断读回非契约」条）。
// 消费者（main.c / run_tests.c）均为 -DAIC_STATIC 内部构建，dllimport 不触达。
AIC_EXPORT int   aic_net_read_spike(aic_net *net, aic_neuron_id id);
AIC_EXPORT float aic_net_read_membrane(aic_net *net, aic_neuron_id id);

#ifdef __cplusplus
}
#endif

#endif // SS_NET_H
