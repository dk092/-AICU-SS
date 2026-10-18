// neuron_lif.h — AICU-SS 宪法 v0.5 的软件参考实现（LIF 神经元）
//
// 实现 specs/aicu_neuron_interface.h 的 aic_hal_* 五个宪法函数（全局单神经元实例），
// 并额外提供可多实例复用的 aic_lif_state / aic_lif_step，供多神经元应用（如 8 路天平）
// 使用。
//
// 物理模型（RC 积分器 / Leaky Integrate-and-Fire）：
//   dv/dt = (v_rest - v)/tau + I_in
// 离散化（固定步长 dt）：v += dt * ( -(v - v_rest)/tau + I_in )
// 当 v >= threshold → spike → v = reset_level（瞬时值，非持续地板）
//
// v0.5 停止机制（B 批修宪案 C2/C3；legacy 零值配置下全部旁路，行为与 v0.1 一致）：
//   - 机制 A：threshold_low 施密特滞回——spike 后未武装，漏电跌回 VT− 才重新武装；
//   - 机制 B：refractory_period 绝对不应期——不应期内门控输入（只漏电不积分），
//     语义与 tools/ss-sim/ss_dual.c 实验核一致（tests/test_dual.c 3 已验证）；
//   - 机制 C：网络委托复位——无新字段，依赖突触有符号权重 + aic_hal_reset()；
//   - 地板纪律（审计 F3）：膜电位持续地板是 v_rest，reset_level 只是 spike 后瞬时复位值。
//
// 这是"示例实现"，用于验证宪法接口契约；量产应替换为真实硬件 RC + 比较器。
// 本文件为纯 C（仅依赖 stdint.h 与 specs 头），不绑定任何 MCU 平台。

#ifndef NEURON_LIF_H
#define NEURON_LIF_H

#include <stdint.h>
#include "aicu_hal.h"   // 宪法统一入口（含 aicu_neuron_interface.h / 版本宏 AICU_SPEC_VERSION）

// 软件 LIF 状态（可多实例）
typedef struct {
    struct aic_neuron_cfg cfg; // 宪法配置（v0.5：tau / threshold / reset_level / dt / v_rest / threshold_low / refractory_period）
    float membrane;            // 当前膜电位 (V)
    float v_rest;              // 静息电位 (V)，来自 cfg.v_rest（v0.1 硬编码 0.0 的升格）
    float dt;                  // 离散步长 (s)
    int   spiked;              // 上一步是否发放（观测用）
    int   armed;               // v0.5 机制 A：1=已武装（可发放），0=未武装（跌回 VT− 才重新武装）
    int   refractory_left;     // v0.5 机制 B：剩余不应期步数（0=不在不应期）
} aic_lif_state;

// 初始化一个 LIF 状态实例（替代全局 aic_hal_init 的多实例版本）
void aic_lif_init_state(aic_lif_state *st, const struct aic_neuron_cfg *cfg, float dt);

// 推进一步：输入为"注入电流" I_in（已由突触换算），返回当前膜电位
// 等价于宪法 aic_hal_feed_input + aic_hal_check_spike 的离散实现
float aic_lif_step(aic_lif_state *st, float i_in);

// 读取当前膜电位（等价于 aic_hal_read_membrane）
float aic_lif_read(const aic_lif_state *st);

// 复位到 reset_level（等价于 aic_hal_reset）
void aic_lif_reset(aic_lif_state *st);

// ---- 宪法全局单神经元实例（满足 aic_hal_* 契约）----
void   aic_hal_init(const struct aic_neuron_cfg *cfg);
void   aic_hal_feed_input(float voltage);
int    aic_hal_check_spike(void);
void   aic_hal_reset(void);
float  aic_hal_read_membrane(void);

// 运行期版本查询（审计 F9 / 修宪案 C7）：cert 启动时 dlsym 本符号，
// 与 AICU_SPEC_VERSION 不符即拒测（v0.5 起 struct aic_neuron_cfg 追加
// 字段破坏 ABI，旧 .so 必须按源码重编译）。
uint32_t aic_ss_specs_version(void);

#endif // NEURON_LIF_H
