// ss_dual.h — 双阈值 + 不应期实验核接口（ss-sim 扩展，非宪法）
//
// 定位：v0.5 宪法草案"启动强制 + 停止机制可枚举"（v2 计划 §5.3）的 PC 先行
//       实验台。与 --mismatch 同级：只存在于 tools/ss-sim，不进 specs/，
//       不改 ss_neuron.c / ss_net.c / cert-suite 任何既有路径。
// 场景：番茄灯干扰检测（doc/ORG_EVOLUTION_PLAN-2026-10-17.md 阶段 1）。
//
// 模型（与 ss_neuron.c 同一 LIF 数学，保证跨实现对拍）：
//   dv/dt = (v_rest - v)/tau + I_in          （Euler；I_in = voltage/tau 约定一致）
//   双阈值（施密特语义）：
//     armed 且 v >= VT+ → spike，v = reset_level，armed = 0
//     !armed 且 v <= VT- → armed = 1          （被动漏电重新武装）
//   不应期：
//     spike 自动触发 cfg.refractory；外部亦可经 aic_dual_gate_input 长门控
//     （番茄灯"专注期屏蔽"= 25min 输入门控）
//
// 纪律发现（实验要证明的）：机制 A 下 reset_level 应 >= VT-，
//   否则 spike 后立即重新武装，滞回退化，T5a 免疫失败。
//   reset_level 只是 spike 后的瞬时复位值，不是膜电位持续地板
//   （地板是 v_rest；否则漏电回落 VT- 的路径被锁死，见 ss_dual.c 内注释）。

#ifndef SS_DUAL_H
#define SS_DUAL_H

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    float tau;            // 膜电位时间常数 (s)，<= 0 回落 1.0
    float v_thresh_hi;    // VT+ 启动线 (V)
    float v_thresh_lo;    // VT- 重新武装线 (V)；> VT+ 时钳制为 VT+
    float reset_level;    // 复位电平 (V)；机制 A 下应 >= VT-（见文件头纪律）
    float v_rest;         // 静息电位 (V)
    float dt;             // 积分步长 (s)，<= 0 回落 0.001
    float refractory;     // spike 后绝对不应期 (s)，<= 0 = 无
} aic_dual_cfg_t;

typedef struct {
    aic_dual_cfg_t cfg;
    float membrane;         // 当前膜电位 (V)
    int   armed;            // 1 = 已武装（可触发），0 = 待重新武装
    float refractory_left;  // 剩余不应期 (s)
    int   spiked;           // 本步是否发放（观测用）
    long  spike_count;      // 累计发放
    long  rearm_count;      // 累计重新武装
} aic_dual_state_t;

// 初始化（膜电位置于 reset_level，armed = 1）
void aic_dual_init(aic_dual_state_t *st, const aic_dual_cfg_t *cfg);

// 推进一步。voltage 为输入电压（V）；input_gated = 1 时输入被屏蔽（不积分），
// 膜电位仅按漏电衰减（番茄灯专注期语义）。spike 时自动进入 cfg.refractory。
void aic_dual_step(aic_dual_state_t *st, float voltage, int input_gated);

#ifdef __cplusplus
}
#endif

#endif // SS_DUAL_H
