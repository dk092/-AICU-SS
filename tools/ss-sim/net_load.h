// tools/ss-sim/net_load.h — 权重文件加载器：声明
//
// 功能：解析 tools/ss-sim/FORMAT.md 定义的 v0.2 权重 JSON 文件，
// 构建神经元数组 + 突触数组，返回给 ss-sim main.c 或 cert-suite 使用。
//
// 设计约束：
//   - 不引入任何外部 JSON 库；手写极简解析器只支持我们自己的 schema
//   - 只依赖 C 标准库 + specs/ 里的 aic_neuron_interface.h / aic_synapse_interface.h
//   - 与 ss_neuron.c 的 aic_ss_neuron_state 多实例接口衔接
//
// 编译：gcc -I specs tools/ss-sim/net_load.c tools/ss-sim/ss_neuron.c -lm
//
// v0.2 变更：新增 aicu_cfg / unit_current 字段；兼容 v0.1 无 version 文件。

#ifndef SS_NET_LOAD_H
#define SS_NET_LOAD_H

#include <stdint.h>
#include "aicu_neuron_interface.h"   // struct aic_neuron_cfg
#include "aicu_synapse_interface.h"  // AIC_SYN_WEIGHT_MIN/MAX

#ifdef __cplusplus
extern "C" {
#endif

// 单个突触连接（与 FORMAT.md §2 synapses[] 对应）
struct ss_syn_node {
    int     pre_id;         // 前神经元 id
    int     post_id;        // 后神经元 id
    int8_t  weight;         // [-7, +7]，由 loader 钳制
    float   unit_current;   // 单位注入电流 (A)
    float   delay;          // C6 扩展缺口 C：突触传播延迟 (s)；<=0 退化固有 1-step（向后兼容）
};

// 多实例神经元运行时状态（类型名与 ss_neuron.c 保持一致，typedef 在这里前置声明）
// 定义在 ss_neuron.c 内部；外部调用者通过 ss_net 间接使用。
typedef struct aic_ss_neuron_state aic_ss_neuron_state;

// 整个 AICU-SS 网络
struct ss_net {
    int neuron_count;                   // 神经元数量
    int synapse_count;                  // 突触数量
    struct aic_neuron_cfg *neuron_cfgs; // [neuron_count] 每个神经元的宪法配置（tau/threshold/reset_level/dt）
    aic_ss_neuron_state   *neurons;     // [neuron_count] 神经元运行时状态
    struct ss_syn_node    *synapses;    // [synapse_count] 突触连接
};

// 加载权重文件。成功返回 0，失败返回 -1。
// 会为 net 内部的指针分配内存；调用方必须用 ss_net_free 释放。
int ss_net_load(const char *json_path, struct ss_net *net);

// 释放 ss_net_load 分配的所有内部内存（不释放 net 本身）。
void ss_net_free(struct ss_net *net);

// 打印网络摘要（神经元数、突触数、权重分布等）——调试用。
void ss_net_print(const struct ss_net *net);

#ifdef __cplusplus
}
#endif

#endif // SS_NET_LOAD_H
