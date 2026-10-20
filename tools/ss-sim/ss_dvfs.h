// tools/ss-sim/ss_dvfs.h — 算电协同变频调度（DVFS）仿真核（ss-sim 应用层 demo，非宪法）
//
// 定位：方向提案卡「算电协同变频调度」工作项 3 的落地（2026-10-20）。
//       把设计注记 doc/AICU-SS-算电协同变频调度-设计注记-2026-10-20.md 的
//       §3（时延-带宽-能耗三目标模型，排队论+微积分）与 §4（DVFS 状态机）
//       落成可复现仿真。与 ss_dual / ss_noise / ss_fanin / ss_sleep 同级：
//       只存在于 tools/ss-sim，不进 specs/、不动 cert 路径、默认关闭
//       （--dvfs 显式启用）。
//
// 独立定义（用户拍板，2026-10-20）：任务分级为功率向三级——
//   G1 硬实时（deadline 内，不可降频）/ G2 软实时（统计 deadline，有限降频）
//   / G3 非实时（无 deadline，深度降频/可卸载）。与 Witness/Contract 解耦；
//   触点=见证记录"调度上下文"字段，非分级映射表。
//
// 模型要点（详见设计注记 §3-§4）：
//   - 动态功耗 P_dyn = alpha * f^3（DVFS 立方律）；总功耗 P_total = P_dyn
//     + P_leak + P_sen + P_act + (卸载时)P_tx；E = Σ P_total·Δt ≤ battery。
//   - 排队稳定下限 f_stability = lambda·W（ρ<1）；硬实时下限 f_need = W/(D-Δt)。
//   - G2 软实时下限 f_soft_floor：用 M/D/1 尾近似 P_D ≈ ρ·e^{-(1-ρ)·D·μ}，
//     取最小满足 tail ≤ eps 的档位——本模块同时测量实际 G2 miss 率做标定对照。
//   - 卸载判据：G3 低载窗口批量卸载（cane 一天一同步锚），耗 P_tx + 带宽。
//
// 诚实声明（防下游误用，与 ss_sleep 同级）：本仿真用**相对能量单位**与
// 合成负载曲线标定 DVFS 档位选择逻辑，数值为演示性；功耗/时延绝对值须由
// 工作项 4 的 bench 功耗测量协议（真实电流探针+时间戳）校准，不得把本仿真
// 数字直接当实测功耗。
//
// 线程安全：非可重入（文件级静态辅助仅函数内部，无持久全局；单线程 CLI/单测）。

#ifndef SS_DVFS_H
#define SS_DVFS_H

#ifdef __cplusplus
extern "C" {
#endif

#define SS_DVFS_MAX_PSTATES  8
#define SS_DVFS_MAX_PENDING 512

// ===== 任务分级（独立定义，功率向）=====
typedef enum {
    SS_DVFS_G1 = 0,   // 硬实时：deadline 内，不可降频
    SS_DVFS_G2,       // 软实时：统计 deadline，有限降频
    SS_DVFS_G3        // 非实时：无 deadline，深度降频 / 可卸载
} ss_dvfs_grade_t;

// ===== DVFS 状态机状态（设计注记 §4）=====
typedef enum {
    SS_DVFS_IDLE = 0,
    SS_DVFS_MONITOR,   // 感知采样中（中频）
    SS_DVFS_ACTIVE,    // 有 G1/G2 需判决/执行（高频，EDF+DVFS）
    SS_DVFS_OFFLOAD,   // G3 卸载进行中（无线忙，本机降频）
    SS_DVFS_SATURATED, // 负载超限（f 顶格仍不稳 → 降级）
    SS_DVFS_STATE_COUNT
} ss_dvfs_state_t;

// ===== 运行参数 =====
typedef struct {
    int    pstate_count;   // 离散 P-state 档数（1..SS_DVFS_MAX_PSTATES，默认 4）
    float  f_min;          // 最低频率（相对单位，>0，默认 1.0）
    float  f_max;          // 最高频率（>= f_min，默认 8.0）
    float  alpha;          // 动态功耗系数（P_dyn = alpha*f^3，>=0，默认 0.02）
    float  p_leak;         // 静态泄漏功耗（>=0，默认 0.3）
    float  p_sen;          // 传感器功耗（>=0，默认 0.2）
    float  p_act;          // 执行器功耗（>=0，默认 0.4）
    float  p_tx;           // 无线发送功耗（>=0，默认 0.8）
    float  work;           // 单任务工作量 W（>0，默认 1.0）
    float  dt;             // 调度节拍（s，>0，默认 0.05）
    float  battery;        // 电池能量预算（相对单位，>0，默认 100.0）
    float  eps_g2;         // G2 统计 deadline 目标 miss 概率（(0,1)，默认 0.02）
    unsigned int seed;     // LCG 种子（默认 42，固定可复现）

    // 负载曲线（分段：base 常态 / burst 突发）
    float  base_rate;      // 常态任务到达率（tasks/s，>=0，默认 1.0）
    float  burst_rate;     // 突发段到达率（tasks/s，>=0，默认 7.0）
    float  burst_start;    // 突发起点（s，>=0，默认 2.0）
    float  burst_end;      // 突发终点（s，>= burst_start，默认 6.0）
    float  g1_frac;        // G1 占比（>=0，默认 0.2）
    float  g2_frac;        // G2 占比（G3 = 1-g1-g2，默认 0.5）
    float  d_g1;           // G1 deadline（s，>0，默认 0.4）
    float  d_g2;           // G2 deadline（s，>0，默认 2.0）
    float  duration_s;     // 仿真总时长（s，>0，默认 20.0）

    int    offload_enable; // 1 = 允许 G3 卸载（默认 1）
    float  offload_bw;     // 卸载带宽（tasks/s，>=0，默认 8.0）
    float  energy_low_pct; // 低电量阈值（0..1，默认 0.3：电量低于 battery*此值 → 节能降档）
} ss_dvfs_cfg_t;

// ===== 聚合结果 =====
typedef struct {
    // 能耗（DVFS vs 满算力反事实）
    double total_energy;      // DVFS 实际能耗
    double full_energy;       // 满算力反事实（全程 P_max + 全组件）
    double dvfs_saved_pct;    // (full - total)/full*100
    double avg_power;         // total_energy / duration_s

    // 任务统计（按分级）
    long g1_arrived, g1_done, g1_miss;
    long g2_arrived, g2_done, g2_miss;
    long g3_arrived, g3_done, g3_dropped;

    // 标定对照（f_soft_floor）
    double predicted_g2_miss; // 预测平均 G2 miss 率（M/D/1 尾近似，按所选档位）
    double actual_g2_miss;    // 实测 G2 miss 率（g2_miss / g2_done）
    long   g2_pred_n;         // 参与预测统计的 G2 任务数

    // 状态/档位使用
    long saturations;         // SATURATED 节拍数
    long transitions;         // P-state 切换次数
    long peak_queue;          // 峰值队列长度（含正在服务）
    double avg_queue;         // 平均队列长度
    long state_visits[SS_DVFS_STATE_COUNT];
    long pstate_usage[SS_DVFS_MAX_PSTATES];
    int  used_pstates;
} ss_dvfs_result_t;

// 填默认参数（见结构体默认值注释）
void ss_dvfs_cfg_default(ss_dvfs_cfg_t *cfg);

// 跑 DVFS 调度仿真。返回 0 成功，<0 参数错误。
int ss_dvfs_run(const ss_dvfs_cfg_t *cfg, ss_dvfs_result_t *res);

// CLI：打印诚实声明 + 参数 + 汇总表 + 标定对照 + DVFS vs 满算力。
// 返回退出码：0 = 仿真成功且（能耗 ≤ battery 且 G1 零 miss）；非 0 即失败。
int ss_dvfs_cli(const ss_dvfs_cfg_t *cfg);

#ifdef __cplusplus
}
#endif

#endif // SS_DVFS_H
