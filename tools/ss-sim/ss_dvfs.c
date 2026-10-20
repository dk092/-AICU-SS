// tools/ss-sim/ss_dvfs.c — 算电协同变频调度（DVFS）仿真核实现（应用层 demo，非宪法）
//
// 模型落地（设计注记 §3-§4，doc/AICU-SS-算电协同变频调度-设计注记-2026-10-20.md）：
//   - P-state 离散档位：f[p] = f_min * (f_max/f_min)^(p/(N-1))，几何间隔。
//   - 动态功耗 P_dyn = alpha * f^3（DVFS 立方律）；总功耗按状态累加。
//   - 排队稳定下限 f_stability = lambda*W（ρ<1）；硬实时 f_need = W/(D-Δt)。
//   - G2 软实时下限 f_soft_floor：M/D/1 尾近似 P_D ≈ ρ·e^{-(1-ρ)·D·μ}，
//     选最小满足 tail ≤ eps 的档位；同时实测 G2 miss 率做标定对照。
//   - EDF 调度（按 deadline 取队首）+ 单服务台 work-conserving。
//   - G3 低载窗口批量卸载（cane 一天一同步锚），耗 P_tx + 带宽。
//     ⚠ T-A′（2026-10-20 修复）：卸载配额由**累加器**承载。原实现
//     n = (long)(offload_bw * dt) 在 dt 小时截断为 0，卸载从未发生，而 OFFLOAD
//     状态又不服务任何任务 → 57.5% 节拍纯空转、G2 大面积饿死（实测 miss 率 14.3%）。
//     修复后 G3 全部处理完、G2 达标、省电反而由 71.4% 升至 75.8%（详见设计注记增补）。
//   - 低电量（E > battery*energy_low_pct）→ 全局降档节能。
//   - SATURATED（need > f_max 或 ρ≥1）：丢 G3、G2 让位，G1 仍以 f_max 服务。
//
// 诚实声明：相对能量单位 + 合成负载曲线，数值为演示性；真实功耗绝对值须由
// 工作项 4 bench 协议校准（见 ss_dvfs.h 文件头）。

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ss_dvfs.h"

// ===== 可复现随机源（LCG，与 ss_noise.c / ss_fanin.c / ss_sleep.c 同款同参）=====

typedef struct {
    unsigned long long state;
} dvfs_rng_t;

static void dvfs_rng_init(dvfs_rng_t *rng, unsigned int seed) {
    rng->state = (unsigned long long)seed * 6364136223846793005ULL
               + 1442695040888963407ULL;
    if (rng->state == 0) rng->state = 1;
}

static double dvfs_rng_uniform(dvfs_rng_t *rng) {
    rng->state = rng->state * 6364136223846793005ULL + 1442695040888963407ULL;
    return (double)((rng->state >> 33) & 0x7FFFFFFF) / (double)0x7FFFFFFF;
}

// ===== 尾概率（M/D/1 近似，设计注记 §3.4）=====

// P_D ≈ ρ·e^{-(1-ρ)·D·μ}，μ=f/W，ρ=λW/f。ρ≥1 视为不稳定 → 1.0。
static double dvfs_tail(double lambda, double f, double work, double D) {
    double mu  = f / work;
    double rho = lambda * work / f;
    if (rho >= 1.0) return 1.0;
    double P = rho * exp(-(1.0 - rho) * D * mu);
    if (P > 1.0) P = 1.0;
    if (P < 0.0) P = 0.0;
    return P;
}

// f_soft_floor：返回满足稳定性（f ≥ λW）且 tail ≤ eps 的最小档位 f；
// 无档位满足 tail ≤ eps 时返回满足稳定性的最小档位（此时按 eps 不可达，
// 由实测 miss 率暴露——这正是标定对照要揭示的）。
static double dvfs_soft_floor(const ss_dvfs_cfg_t *cfg, const float *f, int N,
                              double lambda, double work, double D, double eps) {
    double stable_min = cfg->f_max;
    int    have_stable = 0;
    for (int p = 0; p < N; p++) {
        if (f[p] + 1e-9 < lambda * work) continue;   // 不稳定档位跳过
        if (!have_stable || f[p] < stable_min) { stable_min = f[p]; have_stable = 1; }
        if (dvfs_tail(lambda, f[p], work, D) <= eps) return f[p];
    }
    return have_stable ? stable_min : cfg->f_max;
}

// ===== 默认参数 =====

void ss_dvfs_cfg_default(ss_dvfs_cfg_t *cfg) {
    if (!cfg) return;
    memset(cfg, 0, sizeof(*cfg));
    cfg->pstate_count   = 4;
    cfg->f_min          = 1.0f;
    cfg->f_max          = 8.0f;
    cfg->alpha          = 0.02f;
    cfg->p_leak         = 0.3f;
    cfg->p_sen          = 0.2f;
    cfg->p_act          = 0.4f;
    cfg->p_tx           = 0.8f;
    cfg->work           = 1.0f;
    cfg->dt             = 0.05f;
    cfg->battery        = 100.0f;
    cfg->eps_g2         = 0.02f;
    cfg->seed           = 42u;
    cfg->base_rate      = 1.0f;
    cfg->burst_rate     = 7.0f;
    cfg->burst_start    = 2.0f;
    cfg->burst_end      = 6.0f;
    cfg->g1_frac        = 0.2f;
    cfg->g2_frac        = 0.5f;
    cfg->d_g1           = 0.4f;
    cfg->d_g2           = 2.0f;
    cfg->duration_s     = 20.0f;
    cfg->offload_enable = 1;
    cfg->offload_bw     = 8.0f;
    cfg->energy_low_pct = 0.3f;
}

// ===== 待办任务 =====

typedef struct {
    int    grade;
    double deadline;   // 绝对截止时间（s）
    double work;
} dvfs_job_t;

// ===== 主仿真 =====

int ss_dvfs_run(const ss_dvfs_cfg_t *cfg, ss_dvfs_result_t *res) {
    if (!cfg || !res) return -1;

    // ---- 参数校验（非法一律拒绝，不崩溃不误判）----
    if (cfg->pstate_count < 1 || cfg->pstate_count > SS_DVFS_MAX_PSTATES) return -1;
    if (!(cfg->f_min > 0.0f) || !(cfg->f_max >= cfg->f_min)) return -1;
    if (cfg->alpha < 0.0f || cfg->p_leak < 0.0f || cfg->p_sen < 0.0f
        || cfg->p_act < 0.0f || cfg->p_tx < 0.0f) return -1;
    if (!(cfg->work > 0.0f) || !(cfg->dt > 0.0f) || !(cfg->battery > 0.0f)) return -1;
    if (!(cfg->eps_g2 > 0.0f) || !(cfg->eps_g2 < 1.0f)) return -1;
    if (cfg->base_rate < 0.0f || cfg->burst_rate < 0.0f) return -1;
    if (!(cfg->burst_start >= 0.0f) || !(cfg->burst_end >= cfg->burst_start)) return -1;
    if (cfg->g1_frac < 0.0f || cfg->g2_frac < 0.0f
        || (cfg->g1_frac + cfg->g2_frac) > 1.0f) return -1;
    if (!(cfg->d_g1 > 0.0f) || !(cfg->d_g2 > 0.0f) || !(cfg->duration_s > 0.0f)) return -1;
    if (cfg->offload_bw < 0.0f) return -1;
    if (!(cfg->energy_low_pct >= 0.0f) || !(cfg->energy_low_pct <= 1.0f)) return -1;

    memset(res, 0, sizeof(*res));
    res->used_pstates = cfg->pstate_count;

    // ---- P-state 表（几何间隔）----
    float f[SS_DVFS_MAX_PSTATES];
    int N = cfg->pstate_count;
    for (int p = 0; p < N; p++) {
        if (N == 1) f[p] = cfg->f_min;
        else f[p] = (float)(cfg->f_min
                            * pow(cfg->f_max / cfg->f_min, (double)p / (double)(N - 1)));
    }

    dvfs_rng_t rng;
    dvfs_rng_init(&rng, cfg->seed);

    static dvfs_job_t pending[SS_DVFS_MAX_PENDING];
    int q = 0;                 // 待办队列长度
    int cur_grade = -1;        // 当前服务任务分级（-1 = 空）
    double cur_deadline = 0.0, cur_work = 0.0;

    int steps = (int)(cfg->duration_s / cfg->dt);
    double E = 0.0, fullE = 0.0;
    int prev_pstate = -1;
    double lambda_now = 0.0, active_f = cfg->f_min;
    double offload_acc = 0.0;   // 卸载带宽累加器（跨 tick 保留，不丢份额；T-A′）

    double g2_pred_sum = 0.0;
    long   g2_pred_n = 0;
    long   qsum = 0, qtick = 0;

    for (int i = 0; i < steps; i++) {
        double t = (double)i * cfg->dt;
        lambda_now = (t >= cfg->burst_start && t < cfg->burst_end)
                         ? (double)cfg->burst_rate : (double)cfg->base_rate;

        // ---- 1. 到达（伯努利近似，泊松小概率；LCG 可复现）----
        double p_arr = lambda_now * cfg->dt;
        if (p_arr > 1.0) p_arr = 1.0;
        if (dvfs_rng_uniform(&rng) < p_arr) {
            if (q < SS_DVFS_MAX_PENDING) {
                double u = dvfs_rng_uniform(&rng);
                int grade = (u < cfg->g1_frac) ? SS_DVFS_G1
                          : (u < cfg->g1_frac + cfg->g2_frac) ? SS_DVFS_G2
                          : SS_DVFS_G3;
                double d = (grade == SS_DVFS_G1) ? (double)cfg->d_g1
                         : (grade == SS_DVFS_G2) ? (double)cfg->d_g2 : 1e30;
                pending[q].grade    = grade;
                pending[q].deadline = t + d;
                pending[q].work     = cfg->work;
                q++;
                if (grade == SS_DVFS_G1) res->g1_arrived++;
                else if (grade == SS_DVFS_G2) res->g2_arrived++;
                else res->g3_arrived++;
            }
            // 队列满：不再接收（等价于丢包；本演示负载不会触发）
        }

        // ---- 2. 频率决策（负载感知 → 变频/调压档位）----
        // G1 硬实时优先级：存在任一 G1（待办或当前）即满频保证（不可降频）
        int has_g1 = (cur_grade == SS_DVFS_G1);
        for (int k = 0; k < q; k++)
            if (pending[k].grade == SS_DVFS_G1) { has_g1 = 1; break; }

        // 稳定性下限
        double need = lambda_now * cfg->work;
        // deadline 下限（EDF 队首：含当前服务任务）
        int    head = -1;              // pending 索引；-2 = 当前服务任务
        double head_d = 1e300;
        if (cur_grade >= 0 && cur_deadline < head_d) { head_d = cur_deadline; head = -2; }
        for (int k = 0; k < q; k++)
            if (pending[k].deadline < head_d) { head_d = pending[k].deadline; head = k; }
        if (has_g1) {
            need = cfg->f_max;   // G1 硬实时：满频保证，不可降频
        } else if (head >= -2) {
            int    hg = (head == -2) ? cur_grade : pending[head].grade;
            double hw = (head == -2) ? cur_work : pending[head].work;
            double hd = head_d - t;              // 距 deadline 剩余
            if (hd < cfg->dt) hd = cfg->dt;
            if (hg == SS_DVFS_G2) {
                double ff = dvfs_soft_floor(cfg, f, N, lambda_now, hw, hd,
                                            (double)cfg->eps_g2);
                if (ff > need) need = ff;
            }
            // G3 无 deadline 约束
        }

        // 低电量 → 节能降档（把可用最高档压下一档）
        double cap = cfg->f_max;
        if (E > cfg->battery * cfg->energy_low_pct) cap = f[N > 1 ? N - 2 : 0];
        if (need > cap) need = cap;

        // 选档位：最小满足 need 的 P-state
        int pstate = 0;
        for (int p = 0; p < N; p++) {
            pstate = p;
            if (f[p] + 1e-9 >= need) break;
        }
        // 严格稳定性（ρ<1）：若所选档位恰在稳定边界（f == λW）则升一档，
        // 避免 ρ=1 退化（此时 M/D/1 尾近似发散为 1.0，污染标定）。
        while (pstate < N - 1 && f[pstate] <= lambda_now * cfg->work + 1e-9)
            pstate++;
        active_f = f[pstate];

        // ---- 3. 状态机判定 ----
        int state;
        if (need > cfg->f_max + 1e-9 || lambda_now * cfg->work > cfg->f_max + 1e-9) {
            state = SS_DVFS_SATURATED;
            res->saturations++;
        } else if (q == 0 && cur_grade < 0) {
            state = SS_DVFS_IDLE;
        } else {
            int urgent = has_g1;
            int has_g3 = 0;
            for (int k = 0; k < q; k++) if (pending[k].grade == SS_DVFS_G3) { has_g3 = 1; break; }
            if (cfg->offload_enable && has_g3 && !urgent && pstate <= 1) {
                state = SS_DVFS_OFFLOAD;
            } else if (!urgent && pstate <= 1) {
                state = SS_DVFS_MONITOR;      // 感知采样 / 常规处理，中频
            } else {
                state = SS_DVFS_ACTIVE;       // 判决 / 执行，高频
            }
        }

        // ---- 4. 服务 / 卸载 / 降级 ----
        if (state == SS_DVFS_ACTIVE || state == SS_DVFS_MONITOR) {
            double cap_work = f[pstate] * cfg->dt;
            // ---- 优先级抢占：G1（硬实时）> G2/G3（软/非实时）；G1 间 EDF ----
            int bg = -1; double bdg = 1e300;
            for (int k = 0; k < q; k++)
                if (pending[k].grade == SS_DVFS_G1 && pending[k].deadline < bdg) {
                    bdg = pending[k].deadline; bg = k;
                }
            if (cur_grade == SS_DVFS_G1) {
                if (bg >= 0 && bdg < cur_deadline && q < SS_DVFS_MAX_PENDING) {
                    // 抢占：更早的 G1
                    pending[q] = (dvfs_job_t){ cur_grade, cur_deadline, cur_work };
                    q++;
                    cur_grade = pending[bg].grade; cur_deadline = pending[bg].deadline; cur_work = pending[bg].work;
                    pending[bg] = pending[q - 1]; q--;
                }
            } else if (cur_grade >= 0 && bg >= 0 && q < SS_DVFS_MAX_PENDING) {
                // G1 抢占非 G1（硬实时 > 软/非实时，无论 deadline）
                pending[q] = (dvfs_job_t){ cur_grade, cur_deadline, cur_work };
                q++;
                cur_grade = pending[bg].grade; cur_deadline = pending[bg].deadline; cur_work = pending[bg].work;
                pending[bg] = pending[q - 1]; q--;
            }
            // ---- 服务 ----
            if (cur_grade >= 0) {
                cur_work -= cap_work;
                if (cur_work <= 0.0) {
                    double now = t + cfg->dt;
                    if (cur_grade == SS_DVFS_G1) {
                        res->g1_done++;
                        if (now > cur_deadline + 1e-9) res->g1_miss++;
                    } else if (cur_grade == SS_DVFS_G2) {
                        res->g2_done++;
                        if (now > cur_deadline + 1e-9) res->g2_miss++;
                        // 标定：以完成时刻的 λ 与所选档位算预测 tail
                        g2_pred_sum += dvfs_tail(lambda_now, active_f,
                                                 (double)cfg->work,
                                                 (double)cfg->d_g2);
                        g2_pred_n++;
                    } else {
                        res->g3_done++;        // G3 本地完成（offload 关闭时）
                    }
                    cur_grade = -1;
                }
            }
            // 拉取下一任务：G1 优先（G1 间 EDF），无 G1 则整体 EDF
            if (cur_grade < 0 && q > 0) {
                int pick = -1; double pd = 1e300;
                for (int k = 0; k < q; k++)
                    if (pending[k].grade == SS_DVFS_G1 && pending[k].deadline < pd) {
                        pd = pending[k].deadline; pick = k;
                    }
                if (pick < 0) {
                    pd = 1e300;
                    for (int k = 0; k < q; k++)
                        if (pending[k].deadline < pd) { pd = pending[k].deadline; pick = k; }
                }
                cur_grade = pending[pick].grade;
                cur_deadline = pending[pick].deadline;
                cur_work = pending[pick].work;
                pending[pick] = pending[q - 1];
                q--;
            }
        } else if (state == SS_DVFS_OFFLOAD) {
            // 带宽配额由累加器承载（T-A′）：原 (long)(bw*dt) 在 dt 小时截断为 0，
            // 卸载配额恒为 0 从未发生，且本状态不服务任何任务 → 整拍空转。
            // 每 tick 累积 bw*dt 的真实份额，够 1 个才发 1 个，余量不丢弃。
            offload_acc += (double)cfg->offload_bw * (double)cfg->dt;
            long n = (long)offload_acc;
            offload_acc -= (double)n;
            for (int k = q - 1; k >= 0 && n > 0; k--) {
                if (pending[k].grade == SS_DVFS_G3) {
                    res->g3_done++;            // 卸载视为处理完成（同步锚）
                    res->g3_offloaded++;
                    pending[k] = pending[q - 1];
                    q--;
                    n--;
                }
            }
        } else if (state == SS_DVFS_SATURATED) {
            // 降级：丢 G3
            for (int k = q - 1; k >= 0; k--) {
                if (pending[k].grade == SS_DVFS_G3) {
                    res->g3_dropped++;
                    pending[k] = pending[q - 1];
                    q--;
                }
            }
            // G1 仍以 f_max 服务；先做抢占式 EDF（保证最紧 deadline 优先）
            if (cur_grade >= 0 && q > 0) {
                int bi = -1; double bd = 1e300;
                for (int k = 0; k < q; k++)
                    if (pending[k].deadline < bd) { bd = pending[k].deadline; bi = k; }
                if (bi >= 0 && bd < cur_deadline && q < SS_DVFS_MAX_PENDING) {
                    pending[q].grade = cur_grade;
                    pending[q].deadline = cur_deadline;
                    pending[q].work = cur_work;
                    q++;
                    cur_grade = pending[bi].grade;
                    cur_deadline = pending[bi].deadline;
                    cur_work = pending[bi].work;
                    pending[bi] = pending[q - 1];
                    q--;
                }
            }
            if (cur_grade >= 0) {
                cur_work -= cfg->f_max * cfg->dt;
                if (cur_work <= 0.0) {
                    double now = t + cfg->dt;
                    if (cur_grade == SS_DVFS_G1) {
                        res->g1_done++;
                        if (now > cur_deadline + 1e-9) res->g1_miss++;
                    } else if (cur_grade == SS_DVFS_G2) {
                        res->g2_done++;
                        if (now > cur_deadline + 1e-9) res->g2_miss++;
                        g2_pred_sum += dvfs_tail(lambda_now, cfg->f_max,
                                                 (double)cfg->work,
                                                 (double)cfg->d_g2);
                        g2_pred_n++;
                    } else {
                        res->g3_dropped++;
                    }
                    cur_grade = -1;
                }
            }
            if (cur_grade < 0 && q > 0) {
                int bi = -1; double bd = 1e300;
                for (int k = 0; k < q; k++)
                    if (pending[k].deadline < bd) { bd = pending[k].deadline; bi = k; }
                cur_grade = pending[bi].grade;
                cur_deadline = pending[bi].deadline;
                cur_work = pending[bi].work;
                pending[bi] = pending[q - 1];
                q--;
            }
        }

        // ---- 5. 功耗记账 ----
        double P;
        double f0 = f[0];
        if (state == SS_DVFS_IDLE) {
            P = cfg->alpha * f0 * f0 * f0 + cfg->p_leak;
        } else if (state == SS_DVFS_OFFLOAD) {
            P = cfg->alpha * f0 * f0 * f0 + cfg->p_leak + cfg->p_tx;
        } else if (state == SS_DVFS_SATURATED) {
            P = cfg->alpha * cfg->f_max * cfg->f_max * cfg->f_max
              + cfg->p_leak + cfg->p_sen + cfg->p_act;
        } else { // ACTIVE / MONITOR
            P = cfg->alpha * f[pstate] * f[pstate] * f[pstate]
              + cfg->p_leak + cfg->p_sen
              + (state == SS_DVFS_ACTIVE ? cfg->p_act : 0.0);
        }
        E += P * cfg->dt;
        // 满算力反事实：全程 P_max + 全组件
        fullE += (cfg->alpha * cfg->f_max * cfg->f_max * cfg->f_max
                  + cfg->p_leak + cfg->p_sen + cfg->p_act) * cfg->dt;

        // ---- 6. 统计 ----
        res->state_visits[state]++;
        if (pstate != prev_pstate) { res->transitions++; prev_pstate = pstate; }
        res->pstate_usage[pstate]++;
        long inflight = (long)q + (cur_grade >= 0 ? 1 : 0);
        qsum += inflight;
        qtick++;
        if (inflight > res->peak_queue) res->peak_queue = inflight;
    }

    // ---- 收尾：未完成任务不许静默丢弃 ----
    // 仿真结束时仍在队列 / 正在服务的 G2：已超时的计入 miss（确实违约，只是
    // 系统没服务到）；未超时的单列 unresolved。**绝不静默丢弃**——否则排队越慢、
    // 积压越多，越多任务"压根没跑完"从而被漏出分母，低档位（最差的档）反而
    // 显示更低的 miss 率。这正是扫描表里 ε=0.10 出现 miss=0 的原因。
    double t_end = (double)steps * cfg->dt;
    if (cur_grade == SS_DVFS_G2) {
        if (t_end > cur_deadline + 1e-9) res->g2_miss++;
        else res->g2_unresolved++;
    }
    for (int k = 0; k < q; k++) {
        if (pending[k].grade == SS_DVFS_G2) {
            if (t_end > pending[k].deadline + 1e-9) res->g2_miss++;
            else res->g2_unresolved++;
        }
    }

    // ---- 汇总 ----
    res->total_energy = E;
    res->full_energy = fullE;
    if (fullE > 0.0) res->dvfs_saved_pct = (fullE - E) / fullE * 100.0;
    res->avg_power = (qtick > 0) ? E / (double)qtick / cfg->dt : 0.0;
    res->avg_queue = (qtick > 0) ? (double)qsum / (double)qtick : 0.0;
    res->predicted_g2_miss = (g2_pred_n > 0) ? g2_pred_sum / (double)g2_pred_n : 0.0;
    // 分母用**到达数**（无存活者偏差），见 ss_dvfs.h 口径注记
    res->actual_g2_miss = (res->g2_arrived > 0)
                              ? (double)res->g2_miss / (double)res->g2_arrived : 0.0;
    res->g2_pred_n = g2_pred_n;
    return 0;
}

// ===== 尾近似标定（T-A：把「保守上界」做成有统计分辨力的结论）=====

// Wilson score 区间（95%，z = Φ^{-1}(0.975)）
//
// 为什么不用 Wald（p̂ ± z·√(p̂(1−p̂)/n)）：k=0 时 p̂=0，Wald 退化成 [0,0]，
// 「实测 0 次 miss」于是被当成「真实 miss 率 = 0」。这正是旧标定把
// **"没观测到"当作"确实小"** 的病根。Wilson 在 k=0 时仍给出非退化上界：
//     hi = z²/(n + z²)
// n=20 → hi ≈ 0.161，比目标 ε=0.02 宽近一个数量级，直接暴露分辨力不足。
static void dvfs_wilson(long n, long k, double *lo, double *hi) {
    const double z  = 1.959963985;              // Φ^{-1}(0.975)
    const double z2 = z * z;
    if (n <= 0) { *lo = 0.0; *hi = 1.0; return; }
    double nn     = (double)n;
    double p      = (double)k / nn;
    double denom  = 1.0 + z2 / nn;
    double center = (p + z2 / (2.0 * nn)) / denom;
    double half   = (z / denom) * sqrt(p * (1.0 - p) / nn + z2 / (4.0 * nn * nn));
    *lo = center - half; if (*lo < 0.0) *lo = 0.0;
    *hi = center + half; if (*hi > 1.0) *hi = 1.0;
}

// 达到 eps 分辨力所需最小样本数：k=0 时 hi = z²/(n+z²) ≤ eps ⇒ n ≥ z²(1−eps)/eps
// eps=0.02 → n ≥ 189；单次仿真仅 ~20 个 G2 样本，差一个数量级。
static long dvfs_n_required(double eps) {
    const double z2 = 1.959963985 * 1.959963985;
    if (!(eps > 0.0) || !(eps < 1.0)) return 0;
    return (long)ceil(z2 * (1.0 - eps) / eps);
}

int ss_dvfs_calibrate(const ss_dvfs_cfg_t *cfg, int n_runs, ss_dvfs_calib_t *cal) {
    if (!cfg || !cal || n_runs <= 0) return -1;
    // cfg 合法性交给 ss_dvfs_run 探一次（复用其全部参数校验，不重复实现一遍）
    ss_dvfs_result_t probe;
    if (ss_dvfs_run(cfg, &probe) != 0) return -1;

    long   miss = 0, n = 0, arrived = 0, unresolved = 0;
    long   g3_offloaded = 0;
    double pred_sum = 0.0, energy_sum = 0.0, avgf_sum = 0.0;
    double offload_ticks = 0.0, tick_sum = 0.0;

    // P-state 表（与 ss_dvfs_run 内同一构造方式），用于时间加权平均频率
    float ftab[SS_DVFS_MAX_PSTATES];
    int N = cfg->pstate_count;
    for (int p = 0; p < N; p++)
        ftab[p] = (N == 1) ? cfg->f_min
                : (float)(cfg->f_min * pow(cfg->f_max / cfg->f_min, (double)p / (double)(N - 1)));

    for (int i = 0; i < n_runs; i++) {
        ss_dvfs_cfg_t c = *cfg;
        c.seed = cfg->seed + (unsigned int)i * 2654435761u;   // 无符号溢出，确定性
        ss_dvfs_result_t r;
        if (ss_dvfs_run(&c, &r) != 0) return -1;
        miss       += r.g2_miss;
        n          += r.g2_pred_n;
        arrived    += r.g2_arrived;
        unresolved += r.g2_unresolved;
        pred_sum += r.predicted_g2_miss * (double)r.g2_pred_n;   // 按样本数加权
        energy_sum += r.total_energy;

        long tot = 0; double fsum = 0.0;
        for (int p = 0; p < N; p++) {
            fsum += (double)r.pstate_usage[p] * (double)ftab[p];
            tot  += r.pstate_usage[p];
        }
        if (tot > 0) avgf_sum += fsum / (double)tot;
        offload_ticks += (double)r.state_visits[SS_DVFS_OFFLOAD];
        tick_sum      += (double)tot;
        g3_offloaded  += r.g3_offloaded;
    }

    memset(cal, 0, sizeof(*cal));
    cal->runs           = n_runs;
    cal->n_arrived      = arrived;
    cal->n_samples      = n;
    cal->n_miss         = miss;
    cal->n_unresolved   = unresolved;
    cal->avg_f          = avgf_sum / (double)n_runs;
    cal->g3_offloaded   = g3_offloaded;
    cal->offload_pct    = (tick_sum > 0.0) ? offload_ticks / tick_sum * 100.0 : 0.0;
    cal->actual_rate    = (arrived > 0) ? (double)miss / (double)arrived : 0.0;
    dvfs_wilson(n, miss, &cal->ci_lo, &cal->ci_hi);
    cal->predicted_mean = (n > 0) ? pred_sum / (double)n : 0.0;
    cal->energy_mean    = energy_sum / (double)n_runs;
    cal->n_required     = dvfs_n_required((double)cfg->eps_g2);
    cal->conservatism   = (cal->ci_hi > 0.0) ? cal->predicted_mean / cal->ci_hi : 0.0;
    // resolvable：能否以 95% 置信对「真实 G2 miss 率 ≤ eps」做出裁决。
    //   1 = 可裁决——CI 整体落在 ε 一侧（ci_hi ≤ eps 判"达标"，或 ci_lo > eps 判"超标"）
    //   0 = ε 落在 CI 内部——数据不足以支撑任何结论
    // 旧标定正卡在 0：单次仿真 CI=[0, 0.161] 把 ε=0.02 整个含在里头，
    // 此时无论说"达标"还是"超标"都是过拟合。
    cal->resolvable     = ((cal->ci_hi <= (double)cfg->eps_g2)
                           || (cal->ci_lo > (double)cfg->eps_g2)) ? 1 : 0;
    return 0;
}

int ss_dvfs_eps_sweep(const ss_dvfs_cfg_t *cfg, const double *eps_list, int n_eps,
                      int n_runs, ss_dvfs_eps_point_t *out) {
    if (!cfg || !eps_list || !out || n_eps <= 0 || n_runs <= 0) return -1;
    for (int i = 0; i < n_eps; i++) {
        ss_dvfs_cfg_t c = *cfg;
        c.eps_g2 = (float)eps_list[i];
        ss_dvfs_result_t probe;
        if (ss_dvfs_run(&c, &probe) != 0) return -1;      // 非法 ε 一律拒绝

        ss_dvfs_calib_t cal;
        if (ss_dvfs_calibrate(&c, n_runs, &cal) != 0) return -1;

        memset(&out[i], 0, sizeof(out[i]));
        out[i].eps            = eps_list[i];
        out[i].energy_mean    = cal.energy_mean;
        out[i].n_arrived      = cal.n_arrived;
        out[i].n_samples      = cal.n_samples;
        out[i].n_miss         = cal.n_miss;
        out[i].n_unresolved   = cal.n_unresolved;
        out[i].actual_rate    = cal.actual_rate;
        out[i].ci_lo          = cal.ci_lo;
        out[i].ci_hi          = cal.ci_hi;
        out[i].predicted_mean = cal.predicted_mean;
        out[i].conservatism   = cal.conservatism;

        // 该 ε 下的时间加权平均频率。不用"固定 λ/D 复算 soft_floor"——
        // 仿真内 D 是**逐 tick 变化的剩余时间**，固定参数复算会给出一个与
        // 实际运行无关的漂亮数字，反而掩盖 ε 的真实影响（初版即踩此坑）。
        out[i].chosen_f = cal.avg_f;
    }
    return 0;
}

// ===== 状态/分级名 =====

static const char *dvfs_state_name(int s) {
    switch (s) {
    case SS_DVFS_IDLE:       return "IDLE";
    case SS_DVFS_MONITOR:    return "MONITOR";
    case SS_DVFS_ACTIVE:     return "ACTIVE";
    case SS_DVFS_OFFLOAD:    return "OFFLOAD";
    case SS_DVFS_SATURATED:  return "SATURATED";
    default:                 return "?";
    }
}

static const char *dvfs_grade_name(int g) {
    switch (g) {
    case SS_DVFS_G1: return "G1硬实时";
    case SS_DVFS_G2: return "G2软实时";
    case SS_DVFS_G3: return "G3非实时";
    default:         return "?";
    }
}

// ===== CLI =====

int ss_dvfs_cli(const ss_dvfs_cfg_t *cfg) {
    ss_dvfs_cfg_t c;
    if (!cfg) {
        ss_dvfs_cfg_default(&c);
        cfg = &c;
    }
    ss_dvfs_result_t r;
    int rc = ss_dvfs_run(cfg, &r);
    if (rc != 0) {
        fprintf(stderr, "[致命] DVFS 仿真失败 (rc=%d)\n", rc);
        return 1;
    }

    printf("===== 算电协同变频调度（DVFS）仿真 =====\n");
    printf("诚实声明：相对能量单位 + 合成负载曲线，数值为演示性标定；\n");
    printf("          真实功耗绝对值须由 bench 功耗测量协议（电流探针+时间戳）\n");
    printf("          校准，不得把本仿真数字直接当实测功耗。\n");
    printf("参数: P-state=%d (f∈[%.1f,%.1f])  W=%.1f  dt=%.2fs  battery=%.1f\n",
           cfg->pstate_count, cfg->f_min, cfg->f_max, cfg->work, cfg->dt,
           cfg->battery);
    printf("负载: base=%.1f/s  burst=%.1f/s [%.1f-%.1fs]  "
           "grade mix G1=%.0f%% G2=%.0f%% G3=%.0f%%\n",
           cfg->base_rate, cfg->burst_rate, cfg->burst_start, cfg->burst_end,
           cfg->g1_frac * 100.0, cfg->g2_frac * 100.0,
           (1.0f - cfg->g1_frac - cfg->g2_frac) * 100.0);
    printf("deadline: G1=%.2fs  G2=%.2fs(eps=%.2f)  卸载=%s (bw=%.1f/s)\n",
           cfg->d_g1, cfg->d_g2, cfg->eps_g2,
           cfg->offload_enable ? "开" : "关", cfg->offload_bw);
    printf("----------------------------------------------------------------\n");

    printf("--- 能耗（DVFS vs 满算力反事实）---\n");
    printf("DVFS 能耗: %.3f  满算力能耗: %.3f  节省: %.1f%%  平均功率: %.3f\n",
           r.total_energy, r.full_energy, r.dvfs_saved_pct, r.avg_power);

    printf("--- 任务统计 ---\n");
    printf("  %s: 到达=%ld 完成=%ld  miss=%ld\n",
           dvfs_grade_name(SS_DVFS_G1), r.g1_arrived, r.g1_done, r.g1_miss);
    printf("  %s: 到达=%ld 完成=%ld  miss=%ld\n",
           dvfs_grade_name(SS_DVFS_G2), r.g2_arrived, r.g2_done, r.g2_miss);
    printf("  %s: 到达=%ld 处理=%ld  饱和丢弃=%ld\n",
           dvfs_grade_name(SS_DVFS_G3), r.g3_arrived, r.g3_done, r.g3_dropped);

    printf("--- f_soft_floor 标定对照（G2，eps=%.2f）---\n", cfg->eps_g2);
    printf("  预测平均 miss 率: %.4f   实测 miss 率: %.4f  (n=%ld)\n",
           r.predicted_g2_miss, r.actual_g2_miss, r.g2_pred_n);

    printf("--- 状态机 / 档位 ---\n");
    printf("  饱和节拍=%ld  档位切换=%ld  峰值队列=%ld  平均队列=%.2f\n",
           r.saturations, r.transitions, r.peak_queue, r.avg_queue);
    for (int s = 0; s < SS_DVFS_STATE_COUNT; s++)
        printf("  状态 %-9s: %ld ticks\n", dvfs_state_name(s), r.state_visits[s]);

    printf("--- 电池预算检查 ---\n");
    int within_budget = (r.total_energy <= cfg->battery + 1e-9);
    int g1_ok = (r.g1_miss == 0);
    printf("  能耗 %.3f ≤ 预算 %.1f: %s | G1 零 miss: %s\n",
           r.total_energy, cfg->battery,
           within_budget ? "OK" : "超支",
           g1_ok ? "OK" : "有 miss");

    int pass = (within_budget && g1_ok);
    printf("结论: %s —— 退出码 %d\n", pass ? "PASS" : "FAIL", pass ? 0 : 1);
    return pass ? 0 : 1;
}
