// tools/ss-sim/ss_sleep.h — 睡眠分期最小原型（ss-sim 应用层 demo，非宪法）
//
// 定位：README S12 剩余项「sleep staging 最小原型」——验证路线图第 2 阶段
//       愿景「多 SS 单元经标准接口互连做模式分类」：4 路生理特征通道各驱动
//       1 个输入 SS 单元（rate coding），经 12 条加权突触汇聚到 3 个状态
//       判定单元（Wake / NREM / REM），30s AASM epoch argmax 判定。
//       与 ss_dual / ss_noise / ss_fanin 同级：只存在于 tools/ss-sim，
//       不进 specs/、不动 cert 路径、默认关闭（--sleep-staging 显式启用）。
//
// 两条诚实声明（设计注记 §2/§7，防下游误用）：
//   ① 特征数值为演示性合成——按睡眠医学方向性定性规律设定、放大类别间距
//      以保证演示可分；未引用任何临床数据集、未做标定。不得对外宣称
//      睡眠监测/诊断能力（项目宣称红线：小字免责无效，须根本不宣称）。
//   ② 权重矩阵为手设演示标定，非学习产物。
//
// 物理口径：复用 v0.5/v0.6 登记常量（tau=0.01s / threshold=2.0V /
//       reset_level=0 / dt=1ms / unit_current=100A），经 ss_net_run
//       参考引擎驱动；本模块只调用既有入口，零触及契约层。
//
// 线程安全：非可重入（input_fn 回调经文件级静态上下文取脉冲表，
//       与 aic_hal 全局单实例同级的演示期约束；单线程 CLI/单测场景）。

#ifndef SS_SLEEP_H
#define SS_SLEEP_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// ===== 判定码 =====
#define SS_SLEEP_WAKE        0
#define SS_SLEEP_NREM        1
#define SS_SLEEP_REM         2
#define SS_SLEEP_UNCERTAIN  (-1)   // 三状态单元全零发放或并列 → 不强行判定
#define SS_SLEEP_TRANSITION  3     // 仅 expected 用：转移 epoch（不计准确率）

// ss_sleep_run / ss_sleep_cli 内部栈数组容量上限（默认脚本 7 个）
#define SS_SLEEP_MAX_EPOCHS  16

// 特征向量（演示性合成值，期望归一化到 [0,1]；越界值被钳制）
typedef struct {
    float hr;    // 平均心率（归一）
    float hrv;   // HRV（RMSSD 归一）
    float mov;   // 体动（归一）
    float dhr;   // 心率波动（归一）
} ss_sleep_features_t;

// 单 epoch 仿真结果
typedef struct {
    int                 epoch_index;
    ss_sleep_features_t f;        // 本 epoch 实际使用（抖动后）的特征
    int                 spikes[3]; // [Wake/NREM/REM] 状态单元 spike 数
    int                 decision;  // SS_SLEEP_WAKE / NREM / REM / UNCERTAIN
    int                 expected;  // SS_SLEEP_*（转移 epoch = SS_SLEEP_TRANSITION）
    int                 correct;   // expected != TRANSITION 且 decision == expected
} ss_sleep_epoch_result_t;

// 运行参数
typedef struct {
    unsigned int seed;              // LCG 种子（默认 42，固定可复现）
    float        jitter;            // 每 epoch 特征乘性抖动幅度（默认 0.05 = ±5%）
    int          epoch_s;           // epoch 时长 (s，默认 30)
    float        rate_gain;         // rate coding 增益 (Hz/单位，默认 12)
    int          include_transition; // 1 = 默认脚本末尾追加转移 epoch（默认 1）
} ss_sleep_cfg_t;

// 填默认参数（seed=42 / jitter=0.05 / epoch_s=30 / rate_gain=12 /
//             include_transition=1）
void ss_sleep_cfg_default(ss_sleep_cfg_t *cfg);

// 默认脚本的 epoch 总数（6 标注 + include_transition）
int ss_sleep_epoch_count(const ss_sleep_cfg_t *cfg);

// 纯函数：设计期 separability 验算用的线性 score（Σ w_j·f_j）。
// 注意：这是设计注记 §3.4 的线性模型，不是仿真发放率模型——
// 真实动力学为 LIF + 突触事件（实测发放率见设计注记 §6 回灌）。
void ss_sleep_score(const ss_sleep_features_t *f, float out[3]);

// 端到端跑默认脚本（W/N/R/W/N/R[/T]）。results 容量需 ≥
// ss_sleep_epoch_count(cfg)；*n_results 输出实际 epoch 数。
// 返回 0 成功，<0 失败（参数错误 / 内存不足）。
int ss_sleep_run(const ss_sleep_cfg_t *cfg,
                 ss_sleep_epoch_result_t *results, int *n_results);

// 端到端跑自定义特征脚本（单测用：任意特征向量 + 期望标注）。
// features / expected 各 n_epochs 项（1..SS_SLEEP_MAX_EPOCHS）；
// expected 中的 SS_SLEEP_TRANSITION 不计准确率。
int ss_sleep_run_features(const ss_sleep_cfg_t *cfg,
                          const ss_sleep_features_t *features,
                          const int *expected, int n_epochs,
                          ss_sleep_epoch_result_t *results);

// CLI：打印诚实声明 + 参数 + per-epoch 判定表 + 准确率。
// 返回退出码：0 = 全部标注 epoch 判对（自检语义，非 0 即失败）。
int ss_sleep_cli(const ss_sleep_cfg_t *cfg);

#ifdef __cplusplus
}
#endif

#endif // SS_SLEEP_H
