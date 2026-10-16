// synapse_mock.h — AICU-SS 宪法 v0.1 的软件参考实现（可编程模拟突触）
//
// 实现 specs/aicu_synapse_interface.h 的 aic_syn_hal_* 四个宪法函数（全局单突触实例），
// 并额外提供可多实例复用的 aic_syn_state / aic_syn_inject，供多连接应用（如 8 路天平）
// 使用。
//
// 物理模型（电流镜突触，印证自 Tarski）：
//   突触不在静息时连续乘法；前神经元脉冲事件(fire)触发一次"权重化电流注入"，
//   注入量 = weight × unit_current。weight 为负表示反向注入（PNP/NPN 拓扑）。
//
// 本文件为纯 C（仅依赖 stdint.h 与 specs 头），不绑定任何 MCU 平台。

#ifndef SYNAPSE_MOCK_H
#define SYNAPSE_MOCK_H

#include <stdint.h>
#include "aicu_synapse_interface.h"

// 软件突触状态（可多实例）
typedef struct {
    struct aic_synapse_cfg cfg; // 宪法配置（weight / unit_current）
} aic_syn_state;

// 初始化一个突触状态实例（锁存权重到"移位寄存器"的软件等价）
void aic_syn_init_state(aic_syn_state *st, const struct aic_synapse_cfg *cfg);

// 一次预脉冲事件：返回应注入后神经元膜电位积分器的电流 = weight × unit_current
// weight=0 时返回 0（等效开路）。事件驱动，每次调用代表一个脉冲。
float aic_syn_inject(aic_syn_state *st);

// 读取 / 重编程权重（set_weight 后需再次 init 重新锁存，与宪法约定一致）
int8_t aic_syn_get_weight(const aic_syn_state *st);
void   aic_syn_set_weight(aic_syn_state *st, int8_t weight);

// ---- 宪法全局单突触实例（满足 aic_syn_hal_* 契约）----
void   aic_syn_hal_init(const struct aic_synapse_cfg *cfg);
void   aic_syn_hal_fire(void);
int8_t aic_syn_hal_get_weight(void);
void   aic_syn_hal_set_weight(int8_t weight);

#endif // SYNAPSE_MOCK_H
