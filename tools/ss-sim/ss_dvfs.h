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
    long g3_offloaded;        // 经 OFFLOAD 路径卸载掉的 G3 数（区别于本地完成）
    long g2_unresolved;       // 仿真结束仍未完成且尚未超时的 G2（既非 done 也非 miss）

    // 标定对照（f_soft_floor）
    double predicted_g2_miss; // 预测平均 G2 miss 率（M/D/1 尾近似，按所选档位）
    // 实测 G2 miss 率 = g2_miss / g2_arrived
    //   ⚠ 口径（T-A 修正）：分母用**到达数**而非完成数。原分母 g2_done 会引入
    //   存活者偏差——排队越慢、积压越多，越多任务"没完成"从而被静默漏出分母，
    //   结果低档位（最差的档）反而显示更低的 miss 率。见 test_dvfs_eps_sweep。
    //   仿真结束时已超时的未完成任务**计入 miss**（它们确实违约了，只是没被服务到）。
    double actual_g2_miss;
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

// ===== 尾近似标定（T-A：把"保守上界"做成有统计分辨力的结论）=====
//
// 背景（设计注记 §6 遗留第 1 项）：单次仿真只能产出 ~20 个 G2 样本。
// 在 ε=0.02 的目标下，n=20 的 Wilson 95% 上界高达 ≈0.161——比 ε 宽一个数量级。
// 此时"实测 miss 率 = 0.0000"根本无法区分"真值 0"与"真值 0.16"，
// 用点估计断言「保守上界成立」是把"没观测到"当成了"确实小"。
// 本组 API 用**多 seed 蒙特卡洛聚合 + Wilson 区间**把该结论做实。

// 分辨到 eps 量级所需的最小样本数（取最保守的 k=0 情形）：
//   k=0 时 Wilson 上界 = z²/(n+z²)，令其 ≤ eps  ⇒  n ≥ z²(1-eps)/eps
//   eps=0.02 → n ≥ 189（单次仿真的 ~20 个样本差一个数量级）。

typedef struct {
    int    runs;            // 聚合的 seed 数
    long   n_arrived;       // 聚合 G2 到达数（miss 率分母，无存活者偏差）
    long   n_samples;       // 聚合 G2 完成数（预测口径的样本数）
    long   n_miss;          // 聚合 G2 miss 数（含"仿真结束已超时未服务"者）
    long   n_unresolved;    // 聚合 G2 未决数（未完成且未超时）——偏差残留量，应趋近 0
    double actual_rate;     // 点估计 n_miss/n_arrived
    double ci_lo, ci_hi;    // Wilson 95% 区间（**p̂=0 时仍非退化**——关键）
    double predicted_mean;  // 预测尾概率均值（M/D/1 近似，样本加权）
    double conservatism;    // predicted_mean / ci_hi：>1 保守；<1 = 上界被击穿
    long   n_required;      // 达到 eps_g2 分辨力所需最小样本数（k=0 最有利情形的下界）
    int    resolvable;      // 1 = 可裁决（CI 整体落在 ε 一侧）；0 = ε 落在 CI 内，结论不可用
    double energy_mean;     // 聚合能耗均值
    double avg_f;           // 时间加权平均频率（反映仿真内真实档位，非固定参数复算）
    double offload_pct;     // OFFLOAD 状态节拍占比×100（诊断用：该状态下不服务任何任务）
    long   g3_offloaded;    // 聚合：经 OFFLOAD 卸载掉的 G3 数
} ss_dvfs_calib_t;

// ε 扫描档：一个 ε 对应一条"档位 / 能耗 / 实测 miss"记录
typedef struct {
    double eps;             // 该档的目标 miss 概率
    double chosen_f;        // 该 ε 下的**时间加权平均频率**（仿真内真实档位）
    double energy_mean;     // 聚合能耗均值
    long   n_arrived;
    long   n_samples;
    long   n_miss;
    long   n_unresolved;
    double actual_rate;
    double ci_lo, ci_hi;
    double predicted_mean;
    double conservatism;
} ss_dvfs_eps_point_t;

// 多 seed 蒙特卡洛标定：跑 n_runs 个派生 seed，聚合 G2 样本并给出 Wilson 区间。
// seed 派生为 cfg->seed + i*2654435761u（无符号溢出，确定性且可复现）。
// 返回 0 成功；<0 参数错误（含 cfg 非法——由 ss_dvfs_run 先探一次）。
int ss_dvfs_calibrate(const ss_dvfs_cfg_t *cfg, int n_runs, ss_dvfs_calib_t *cal);

// ε 扫描：对 eps_list 每个 ε 各跑 n_runs 个 seed，产出"ε → 能耗/实测 miss"对照表，
// 使 ε 的取法从"拍脑袋"变为可查的 trade-off 曲线（ε 越小 → 档位越高 → 越费电）。
// out 数组长度 = n_eps（调用方分配）。返回 0 成功；<0 参数错误。
int ss_dvfs_eps_sweep(const ss_dvfs_cfg_t *cfg, const double *eps_list, int n_eps,
                      int n_runs, ss_dvfs_eps_point_t *out);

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
