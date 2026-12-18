# -*- coding: utf-8 -*-
"""
物理神经元执行链 · 求解器 MVP（同构小应用 / 纯标准库 / 零依赖）

同构关系（MVP ↔ 真机）：
    真机：24 路 RC 神经元 → 恒流源 → 自研 4 相单极性永磁步进 → 减速 → 关节
    MVP ：1 路 RC 神经元 → 恒流源 → 1 相永磁步进等效 → 减速比 → 单自由度踝关节

被求解的东西不是"策略"，而是**物理参数**：匝数、线径、恒流设定、神经元阈值、
神经元带宽、减速比、磁钢定位刚度。输出是一张绕线规格书。

求解方式：CMA-ES（无梯度）+ 可实现性投影（匝数取整 / 线径查表 / 减速比取档 / 磁钢取档）。
不引入 numpy / scipy，纯标准库，任何一台装了 Python 3 的机器都能跑。

用法：
    python rc_step_solver_mvp.py            # 完整搜索 + 规格书 + 灵敏度
    python rc_step_solver_mvp.py --quick    # 小预算快跑（约 1/4 时间）
"""
from __future__ import annotations

import json
import math
import random
import sys

# ---------------------------------------------------------------- 常量与器件表

G = 9.80665

# 可购漆包线线径（mm）—— 优化器只能从这张表里取，避免"0.37 mm"这种搜出来买不到的解
WIRE_TABLE = [0.10, 0.15, 0.20, 0.25, 0.30, 0.35, 0.40, 0.45, 0.50, 0.60, 0.70, 0.80]
# 手绕、无强制风冷的允许电流密度（A/mm²）
J_ALLOW = 4.0
RHO_CU = 1.68e-8          # Ω·m
# 磁钢牌号 → 齿槽定位刚度（N·m/rad，量级假设，待实测标定）
MAGNET_TABLE = [0.10, 0.20, 0.35, 0.55, 0.80, 1.10]
# 手搓/打印减速比可实现的档位
GEAR_TABLE = [1, 2, 3, 4, 5, 6, 8, 10, 12, 15, 20]

# 机械本体（约 1 kg 级小型双足的单腿等效）
M_BODY = 1.0              # kg
L_CM = 0.20               # m，重心到踝轴
J_PEND = M_BODY * L_CM ** 2
DAMP = 2.0e-3             # N·m·s/rad，关节粘性
L_LEVER = 0.05            # m，弹簧取力臂：本体倾斜 → 弹簧形变
D_FORMER = 0.042          # m，骨架外径（42 mm 级）

# 电机常数：力矩常数 K_T = KT_COEF · N（N·m/A），按 B≈0.3 T、极面积≈8e-5 m²、两极计
KT_COEF = 4.8e-5
# 热模型：一阶，稳态温升 ΔT = P/(hA)
H_A = 0.02                # W/K，自然对流+辐射的等效散热系数
C_TH = 12.0               # J/K，线圈+铁芯热容

T_STAND = 5.0             # s，静立考核时长
T_IMPULSE = 0.02          # s，冲量作用时长
IMPULSE_T = 0.05          # N·m，侧向扰动冲量
DT = 2e-3

# 搜索边界（物理量，非归一化）
BOUNDS = [
    ("turns",   80.0, 900.0),   # 每相匝数
    ("i_set",    0.15,   3.0),  # 恒流设定值 A
    ("th_shift", 5e-4,   6e-2), # 神经元阈值：弹簧形变 (m)
    ("th_width", 3e-4,   2e-2), # 神经元带宽：阈值过渡宽度 (m)
    ("gear",       1.0,  20.0), # 减速比
    ("k_det",      0.10,  1.10),# 磁钢定位刚度
]


# ---------------------------------------------------------------- 可实现性投影

def project(x):
    """把优化器的连续解投影成可制造参数，并返回投影误差（用于惩罚）。"""
    turns = max(10.0, round(x[0] / 5.0) * 5.0)
    err = abs(turns - x[0]) / max(1.0, x[0])

    i_set = min(max(x[1], 0.05), 3.0)
    # 线径由电流密度上限反推，再向上取最近可购档
    need_mm = math.sqrt(4.0 * i_set / (math.pi * J_ALLOW))
    d_mm = None
    for cand in WIRE_TABLE:
        if cand >= need_mm:
            d_mm = cand
            break
    if d_mm is None:
        d_mm = WIRE_TABLE[-1]
        err += 10.0 * (need_mm - d_mm)          # 买不到这么粗的线 → 重罚

    gear = min(GEAR_TABLE, key=lambda g: abs(g - x[4]))
    err += 0.5 * abs(gear - x[4]) / max(1.0, gear)

    k_det = min(MAGNET_TABLE, key=lambda k: abs(k - x[5]))
    err += 0.5 * abs(k_det - x[5]) / max(0.1, k_det)

    th_shift = min(max(x[2], 1e-4), 8e-2)
    th_width = min(max(x[3], 1e-4), 3e-2)

    return dict(turns=turns, i_set=i_set, d_mm=d_mm, gear=gear, k_det=k_det,
                th_shift=th_shift, th_width=th_width, proj_err=err)


def electrical(p):
    """由绕组几何算电阻、电感、力矩常数、稳态温升。"""
    d = p["d_mm"] * 1e-3
    area = math.pi * d * d / 4.0
    length = p["turns"] * math.pi * D_FORMER          # 单相导线总长
    R = RHO_CU * length / area
    # 一阶电感：L ≈ μ0·N²·A_pole/l（A_pole≈8e-5 m²、l≈0.03 m）
    L = 1.2566e-6 * p["turns"] ** 2 * 8e-5 / 0.03
    kt = KT_COEF * p["turns"]                          # N·m/A
    p.update(R=R, L=L, kt=kt, wire_len=length, tau_e=L / R if R > 0 else 0.0)
    return p


# ---------------------------------------------------------------- 动力学仿真

def _sigmoid(z):
    if z > 30:
        return 1.0
    if z < -30:
        return 0.0
    return 1.0 / (1.0 + math.exp(-z))


def simulate(p, impulse=True):
    """单自由度：踝关节倒立摆 + 齿槽定位 + 神经元调制恒流 + 一阶热模型。"""
    tau_n = 0.020                     # s，神经元 RC 时间常数（可调，但本 MVP 固定）
    th = 0.0
    w = 0.0
    s = 0.0                           # 神经元输出（0~1）
    dT = 0.0                          # 温升 K
    p_avg = 0.0
    n = int(T_STAND / DT)
    n_imp = int(40 * DT / DT)
    th_max = 0.0
    settle = T_STAND
    power_sum = 0.0
    fell = False

    for k in range(n):
        t = k * DT
        # 弹簧取力：本体倾斜压缩弹簧 → 神经元输入
        delta = abs(th) * L_LEVER
        target = _sigmoid((delta - p["th_shift"]) / p["th_width"])
        s += (target - s) * min(1.0, DT / tau_n)

        i_now = p["i_set"] * s
        power = i_now * i_now * p["R"] * s        # 只在导通时耗散
        power_sum += power * DT
        dT += (power - H_A * dT) / C_TH * DT

        t_motor = -math.copysign(1.0, th) * p["kt"] * i_now * p["gear"] if abs(th) > 1e-9 else 0.0
        t_det = -p["k_det"] * th
        t_grav = M_BODY * G * L_CM * math.sin(th)
        t_ext = 0.0
        if impulse and int(1.0 / DT) <= k < int(1.0 / DT) + n_imp:
            t_ext = IMPULSE_T
        acc = (t_grav + t_det + t_motor + t_ext - DAMP * w) / J_PEND
        w += acc * DT
        th += w * DT

        th_max = max(th_max, abs(th))
        if abs(th) > 0.20:
            fell = True
        if k > int(2.0 / DT) and abs(th) < 0.01 and settle == T_STAND:
            settle = t

    p_avg = power_sum / T_STAND
    return dict(th_ss=abs(th), th_max=th_max, fell=fell, settle=settle,
                p_avg=p_avg, dT_ss=H_A * 0 + power_sum / T_STAND / H_A)


# ---------------------------------------------------------------- 目标函数

ROBUST = "--robust" in sys.argv


def cost_once(x, k_scale=1.0, gear_last=True):
    p = electrical(project(x))
    if k_scale != 1.0:
        p["k_det"] *= k_scale
    r = simulate(p)

    j = 0.0
    j += 400.0 * r["th_max"] ** 2                       # 姿态幅值
    j += 3000.0 * r["th_ss"] ** 2                       # 稳态残余角
    j += 0.6 * r["p_avg"]                               # 平均电功率 W
    j += 40.0 * max(0.0, r["dT_ss"] - 35.0) ** 2        # 温升超 35 K 重罚
    j += 3.0 * max(0.0, r["settle"] - 2.5)              # 复位时间
    j += 30.0 * p["proj_err"]                           # 可实现性
    if r["fell"]:
        j += 5.0
    p["cost"] = j
    p["sim"] = r
    return j


def cost(x):
    """--robust：对磁钢定位刚度取 ±15% 的最差表现，避免收敛到"刚好站住"的刀锋解。"""
    if not ROBUST:
        return cost_once(x)
    return max(cost_once(x, k_scale=0.85),
               cost_once(x, k_scale=1.00),
               cost_once(x, k_scale=1.15))


# ---------------------------------------------------------------- CMA-ES（无梯度）

def cma_es(f, x0, sigma0, bounds, budget, seed=20261218, lam=None):
    n = len(x0)
    lam = lam or 4 + int(3 * math.log(n))
    mu = lam // 2
    weights = [math.log(mu + 0.5) - math.log(i + 1) for i in range(mu)]
    wsum = sum(weights)
    weights = [w / wsum for w in weights]
    mueff = 1.0 / sum(w * w for w in weights)

    cc = 4.0 / (n + 4.0)
    cs = (mueff + 2.0) / (n + mueff + 5.0)
    c1 = 2.0 / ((n + 1.3) ** 2 + mueff)
    cmu = min(1 - c1, 2.0 * (mueff - 2.0 + 1.0 / mueff) / ((n + 2.0) ** 2 + mueff))
    damps = 1.0 + 2.0 * max(0.0, math.sqrt((mueff - 1.0) / (n + 1.0)) - 1.0) + cs
    chi_n = math.sqrt(n) * (1.0 - 1.0 / (4.0 * n) + 1.0 / (21.0 * n * n))

    lo = [b[1] for b in bounds]
    hi = [b[2] for b in bounds]

    def clip(v):
        return [min(max(v[i], lo[i]), hi[i]) for i in range(n)]

    mean = list(x0)
    sigma = sigma0
    pc = [0.0] * n
    ps = [0.0] * n
    C = [[1.0 if i == j else 0.0 for j in range(n)] for i in range(n)]
    rng = random.Random(seed)
    evals = 0
    best_x, best_f = list(mean), f(mean)
    evals += 1
    gen = 0

    while evals < budget:
        gen += 1
        # Cholesky 分解
        A = [[0.0] * n for _ in range(n)]
        ok = True
        for i in range(n):
            for j in range(i + 1):
                s = C[i][j]
                for k in range(j):
                    s -= A[i][k] * A[j][k]
                if i == j:
                    if s <= 1e-20:
                        ok = False
                        s = 1e-20
                    A[i][i] = math.sqrt(s)
                else:
                    A[i][j] = s / A[j][j]
        if not ok:
            C = [[1.0 if i == j else 0.0 for j in range(n)] for i in range(n)]
            A = [[1.0 if i == j else 0.0 for j in range(n)] for i in range(n)]

        pop = []
        for _ in range(lam):
            z = [rng.gauss(0, 1) for _ in range(n)]
            y = [sum(A[i][j] * z[j] for j in range(n)) for i in range(n)]
            x = clip([mean[i] + sigma * y[i] for i in range(n)])
            fv = f(x)
            evals += 1
            pop.append((fv, x, y))
            if fv < best_f:
                best_f, best_x = fv, list(x)
        pop.sort(key=lambda t: t[0])
        sel = pop[:mu]

        mean_old = list(mean)
        mean = [sum(weights[i] * sel[i][1][k] for i in range(mu)) for k in range(n)]
        y_w = [(mean[k] - mean_old[k]) / sigma for k in range(n)]

        invsqrtC_y = [sum((1.0 / A[i][i]) * y_w[i] for i in range(n)) for _ in range(n)]
        csn = math.sqrt(cs * (2 - cs) * mueff)
        ps = [(1 - cs) * ps[i] + csn * y_w[i] for i in range(n)]
        hsig = (math.sqrt(sum(v * v for v in ps)) / math.sqrt(1 - (1 - cs) ** (2 * gen)) / chi_n) < (1.4 + 2.0 / (n + 1.0))
        ccn = math.sqrt(cc * (2 - cc) * mueff)
        pc = [(1 - cc) * pc[i] + (1.0 if hsig else 0.0) * ccn * y_w[i] for i in range(n)]

        for i in range(n):
            for j in range(n):
                rank_mu = sum(weights[r] * sel[r][2][i] * sel[r][2][j] for r in range(mu))
                C[i][j] = ((1 - c1 - cmu) * C[i][j]
                           + c1 * (pc[i] * pc[j] + (0.0 if hsig else c1 * (2 - c1)) * C[i][j])
                           + cmu * rank_mu)
        sigma *= math.exp((cs / damps) * (math.sqrt(sum(v * v for v in ps)) / chi_n - 1.0))
        sigma = min(max(sigma, 1e-6), 10.0)

        if sigma * max(hi[i] - lo[i] for i in range(n)) < 1e-4:
            break

    return best_x, best_f, evals, gen


# ---------------------------------------------------------------- 主流程

def spec_sheet(p, r):
    return {
        "每相匝数": f"{p['turns']:.0f} T",
        "线径": f"Ø{p['d_mm']:.2f} mm",
        "单相导线长": f"{p['wire_len']:.1f} m",
        "单相电阻": f"{p['R']:.2f} Ω",
        "单相电感": f"{p['L']*1e3:.2f} mH",
        "电气时间常数 τ": f"{p['tau_e']*1e3:.2f} ms",
        "力矩常数 K_T": f"{p['kt']:.4f} N·m/A",
        "恒流设定": f"{p['i_set']:.2f} A",
        "减速比": f"1:{p['gear']}",
        "磁钢定位刚度": f"{p['k_det']:.2f} N·m/rad",
        "神经元阈值形变": f"{p['th_shift']*1e3:.1f} mm",
        "神经元带宽": f"{p['th_width']*1e3:.1f} mm",
        "静立平均电功率": f"{r['p_avg']:.2f} W",
        "稳态温升": f"{r['dT_ss']:.1f} K",
        "最大倾角": f"{math.degrees(r['th_max']):.2f} °",
        "稳态残余角": f"{math.degrees(r['th_ss']):.3f} °",
        "复位时间": f"{r['settle']:.2f} s",
        "是否倾倒": "是" if r["fell"] else "否",
    }


def sensitivity(x_best, base_cost):
    """单参数 ±20% 扫描：哪些参数真正决定结果，哪些放到标称值就行。"""
    out = []
    for i, (name, lo, hi) in enumerate(BOUNDS):
        row = [name]
        for factor in (0.8, 1.2):
            x = list(x_best)
            x[i] = min(max(x[i] * factor, lo), hi)
            row.append(cost(x) / base_cost if base_cost > 0 else float("inf"))
        row.append(abs(row[2] - row[1]))
        out.append(row)
    out.sort(key=lambda r: -r[3])
    return out


def main():
    quick = "--quick" in sys.argv
    x0 = [(lo + hi) / 2.0 for _, lo, hi in BOUNDS]
    x0[0], x0[1], x0[4], x0[5] = 300.0, 0.8, 6.0, 0.35
    budget = 900 if quick else 3600
    best_x, best_f, evals, gen = cma_es(cost, x0, 0.25, BOUNDS, budget)
    p = electrical(project(best_x))
    r = simulate(p)

    print("=" * 62)
    print("物理神经元执行链 · 求解器 MVP（单自由度静立 + 冲扰复位）")
    print("=" * 62)
    print(f"评估次数 {evals}  代数 {gen}  目标值 {best_f:.4f}")
    print("-" * 62)
    for k, v in spec_sheet(p, r).items():
        print(f"  {k:<16}{v}")
    print("-" * 62)
    print("灵敏度（单参数 ±20%，数值为目标值倍数；越大越敏感）")
    for row in sensitivity(best_x, best_f)[:6]:
        print(f"  {row[0]:<10} -20%:{row[1]:8.3f}  +20%:{row[2]:8.3f}  摆幅:{row[3]:.3f}")
    print("-" * 62)
    print("结论口径：所有磁/热系数为量级假设，需上标定台实测后替换。")

    payload = dict(params={k: p[k] for k in ("turns", "d_mm", "R", "L", "kt", "i_set", "gear", "k_det")},
                   spec=spec_sheet(p, r), cost=best_f, evals=evals)
    with open("rc_step_solver_mvp_result.json", "w", encoding="utf-8") as fh:
        json.dump(payload, fh, ensure_ascii=False, indent=2)
    print("已写出 rc_step_solver_mvp_result.json")


if __name__ == "__main__":
    main()
