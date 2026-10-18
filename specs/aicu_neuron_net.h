// specs/aicu_neuron_net.h — AICU-SS 宪法 v0.5（SS 网络连接原语 · 最小集）
//
// 范围声明：本头只立最小连接契约（句柄 + 连接 + fire 路由 + fan-in/fan-out
// 上限）。拓扑级 cert（网络级测试）、跨电源域参考纪律、延迟语义细化留
// 组织期（DEVELOPMENT_PLAN 2.2 / cert v1.0）。
//
// 参考实现：tools/ss-sim/ss_net.c（S7 产物，非宪法）定稿后按本接口收敛；
// 收敛完成前，cert 的 T5e / T7 以弱判据过渡（审计 F4 短期项）。
//
// 修订史：v0.5 新增（2026-10-18 B 批修宪案 C6 落地，拍板 #4：连接原语补实现）。

#ifndef AIC_NEURON_NET_H
#define AIC_NEURON_NET_H

#include <stdint.h>
#include "aicu_export.h"
#include "aicu_neuron_interface.h"
#include "aicu_synapse_interface.h"

// 网络内神经元句柄（aic_net_add_neuron 分配；0 = 无效句柄）
typedef uint16_t aic_neuron_id;
#define AIC_NET_INVALID_ID ((aic_neuron_id)0)

// fan-in / fan-out 宪法级上限（对齐 AIC_MAX_INPUTS 的 8 路先例）
#ifndef AIC_MAX_FANIN
#define AIC_MAX_FANIN 8
#endif
#ifndef AIC_MAX_FANOUT
#define AIC_MAX_FANOUT 8
#endif

// 网络句柄（实现方自定义内部状态；多实例）
typedef struct aic_net aic_net;

// 创建 / 销毁网络。
AIC_EXPORT aic_net      *aic_net_create(void);
AIC_EXPORT void          aic_net_destroy(aic_net *net);

// 向网络加入一个神经元（载入 cfg），返回句柄；超过容量返回 AIC_NET_INVALID_ID。
AIC_EXPORT aic_neuron_id aic_net_add_neuron(aic_net *net, const struct aic_neuron_cfg *cfg);

// 建立连接：pre 发放时，经本连接按 weight（钳制 [−7,+7]）注入 post，
// 传播延迟 delay (s)。负权重 = 抑制注入（机制 C 的物质基础）。
// 成功返回 1；句柄无效 / 超出 fan-in/fan-out 上限返回 0。
AIC_EXPORT int           aic_net_connect(aic_net *net, aic_neuron_id pre, aic_neuron_id post,
                                         int8_t weight, float delay);

// 查询连接权重（无连接返回 0）。
AIC_EXPORT int8_t        aic_net_get_weight(aic_net *net, aic_neuron_id pre, aic_neuron_id post);

// 推进一个积分步 dt：到期 spike 经连接注入后神经元（突触后电流按 tau 指数
// 衰减——禁每步清零，协作指南坑 #7），随后各神经元执行一次 feed_input 语义
// 的积分。返回本步网络内 spike 总数。
AIC_EXPORT int           aic_net_step(aic_net *net, float dt);

#endif // AIC_NEURON_NET_H
