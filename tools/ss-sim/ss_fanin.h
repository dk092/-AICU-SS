// ss_fanin.h — T7 fan-in 时间总和判据形式原型（ss-sim 扩展，非宪法）
//
// 定位：审计/判据 T7（多输入时间总和）的**判据形式预研实验**。cert T7 因
//       「C6 网络原语未导出 + 契约无输入注入语义」[跳过]（见
//       doc/AICU-SS-T7解跳过前置研究-2026-10-18.md）；本文件在动 specs/
//       之前，把判据形态的四个未知量测出来，作为 C6 扩展修宪案的输入：
//        ① 单源阈下脉冲 → 决策神经元零 spike（单因素否决权）
//        ② 双源 onset gap 扫描 → 实测有效求和窗宽（v2 判据写"τ 窗"，
//           物理上到底是几τ？）
//        ③ 三源组合 + 分级 vs 平权 → 误报面/响应面定量（缺口 D）
//        ④ 窗边缘 ±50mV 噪声 → 边缘组合的噪声翻转率（F11 网络版）
//      与 ss_noise / ss_dual 同级：只存在于 tools/ss-sim，不进 specs/，
//      不动 cert 路径，默认关闭。
// 拓扑：膜电位求和（传感模拟量入膜，番茄灯三传感的物理形态）为主；
//       突触 fan-in（cert 将走的 aic_net_* 路径）做一次交叉验证——
//       两种拓扑的有效窗宽不同，这正是判据形态必须先实测的原因。

#ifndef SS_FANIN_H
#define SS_FANIN_H

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int          mode;        // 0=single 1=window 2=triple 3=graded 4=noise
    float        sub_v;       // 单源脉冲幅度 (V，默认 1.2 = threshold 的 60%)
    float        pulse_w;     // 脉冲宽度 (s，默认 0.06)
    float        noise_v;     // 输入噪声标准差 (V，noise 模式，默认 0.05)
    int          trials;      // 噪声试验次数（默认 20）
    unsigned int seed;        // LCG 种子（默认 42，固定可复现）
} ss_fanin_cfg_t;

// 跑判据形式原型实验（五组），打印测量表。返回 0 正常，<0 参数错误。
int ss_fanin_run(const ss_fanin_cfg_t *cfg);

#ifdef __cplusplus
}
#endif

#endif // SS_FANIN_H
