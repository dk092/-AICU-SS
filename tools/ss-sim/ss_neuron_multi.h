// tools/ss-sim/ss_neuron_multi.h — PC 模拟器多实例接口（神经元 + 突触）
//
// 单一权威定义点：原散落在三处——ss_neuron.c / ss_synapse.c（static 定义）、
// net_load.h（具名前向 typedef）、ss_net.c（本地重定义 struct ss_net/ss_syn_node）。
// 抽到此处后：
//   1. ss_net.c 不再 #include ss_neuron.c / ss_synapse.c（消除 aic_hal_* 全局符号
//      撞车，使 ss_net.c 可独立编进 libss-sim.so）—— 缺口 B 导出重构核心；
//   2. aic_ss_neuron_state / aic_ss_synapse_state 唯一定义，消除 struct 布局漂移
//      （C6 的 delay 字段曾被迫在 ss_net.c 与 net_load.h 两处手动同步）。
//
// 本头仅声明；ops 的唯一定义仍在 ss_neuron.c / ss_synapse.c（去 static 后）。

#ifndef SS_NEURON_MULTI_H
#define SS_NEURON_MULTI_H

#include <stdint.h>
#include "aicu_neuron_interface.h"   // struct aic_neuron_cfg
#include "aicu_synapse_interface.h"  // struct aic_synapse_cfg / weight 钳制宏

// ===== 多实例神经元状态（唯一定义）=====
struct aic_ss_neuron_state {
    struct aic_neuron_cfg cfg;   // 宪法配置（tau/threshold/reset_level/dt/v_rest/threshold_low/refractory_period/rail_voltage）
    float membrane;              // 当前膜电位 (V)
    float v_rest;                // 静息电位 (V)
    float dt;                    // 离散步长 (s)
    int   spiked;                // 上一步是否发放（观测用）
    int   armed;                 // 机制 A：1=已武装 0=未武装
    int   refractory_left;       // 机制 B：剩余不应期步数
};
typedef struct aic_ss_neuron_state aic_ss_neuron_state;

// ===== 多实例突触状态（唯一定义）=====
struct aic_ss_synapse_state {
    struct aic_synapse_cfg cfg;  // 宪法配置（weight / unit_current）
};
typedef struct aic_ss_synapse_state aic_ss_synapse_state;

// ===== ops 声明（定义见 ss_neuron.c / ss_synapse.c，去 static）=====
void   aic_ss_neuron_init_state(aic_ss_neuron_state *st, const struct aic_neuron_cfg *cfg, float dt);
float  aic_ss_neuron_step(aic_ss_neuron_state *st, float i_in);
float  aic_ss_neuron_read(const aic_ss_neuron_state *st);
void   aic_ss_neuron_reset(aic_ss_neuron_state *st);

void   aic_ss_syn_init_state(aic_ss_synapse_state *st, const struct aic_synapse_cfg *cfg);
float  aic_ss_syn_inject(const aic_ss_synapse_state *st);
int8_t aic_ss_syn_get_weight(const aic_ss_synapse_state *st);
void   aic_ss_syn_set_weight(aic_ss_synapse_state *st, int8_t weight);

#endif // SS_NEURON_MULTI_H
