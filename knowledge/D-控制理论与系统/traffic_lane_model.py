#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""traffic_lane_model.py —— 高架车道分区 / 公交优先通道的零依赖可复现模型

配套教案（同目录）：
    D06-保护基线通道要付多少代价.md
    D07-扰动积分与扰动离散度.md
    D08-公交优先通道的可执行判据.md

零第三方依赖，只用标准库。运行：

    python traffic_lane_model.py            # 跑全部演示
    python traffic_lane_model.py queue      # 只跑排队动力学（D06）
    python traffic_lane_model.py perturb    # 只跑扰动积分与离散度（D07）
    python traffic_lane_model.py zipper     # 只跑拉链交替与公交优先（D08）
    python traffic_lane_model.py check      # 跑自检断言，全部通过返回码 0

单位约定（全文统一，改参数时不要混用）：
    流量 D、放行能力 f    辆/分钟（veh/min）；1 veh/min = 60 veh/h
    排队 N               辆（veh）
    排队积分 ∫N dt       辆·分钟（veh·min）；等价于"全体车辆多等了多少分钟"
    扰动事件代价 c       辆·秒（veh·s）；n 辆后车各损 brake_s 秒
    扰动积分 I           辆·秒（veh·s）
"""

from __future__ import annotations

import math
import random
import sys

# ============================================================
# 一、排队动力学（D06 的锚点）
# ============================================================

EXITS = {
    # 出口放行能力 f_k：匝道几何 + 交织能力决定的硬上限，改它等于改路
    "A": {"f": 20.0},   # 20 veh/min = 1200 veh/h
    "B": {"f": 17.5},   # 1050 veh/h
    "C": {"f": 18.3},   # 1100 veh/h
}

N_TH = 40.0             # 排队溢出阈值（辆）：队列尾部开始回灌直行主线
DT_MIN = 1.0            # 时间步长（分钟）
MINUTES = 120.0         # 观测窗口：晚高峰爬坡 2 小时


def queue_step(n: float, arrival: float, service: float, dt: float) -> float:
    """一步排队演化 dn/dt = D − f 的显式欧拉更新。返回非负排队。

    n        当前排队（veh）
    arrival  该步到达率 D（veh/min）
    service  该步放行率 f（veh/min）
    dt       步长（min）

    注意：排队不能为负（放行能力过剩时队列直接清空，不会"欠账"）。
    这在离散仿真里很容易写错成 `n = n + (D-f)*dt` 而不钳零，
    导致后续的积分把负数累计进去、总延误被低估。
    """
    return max(0.0, n + (arrival - service) * dt)


def queue_clear_time(n0: float, f: float, lam: float) -> float:
    """排 N 辆的队列以净速率 (f − λ) 清除需要多久（分钟）。

    f <= lam 时永远清不掉，返回 inf —— 这是"禁排队"类政策的物理下界：
    任何一条通道只要服务能力不高于高峰到达率，排队长度必然无界增长，
    标线、抓拍、"自觉驶离"都改变不了这个事实。
    """
    if f <= lam:
        return math.inf
    return n0 / (f - lam)


def integrate(series, dt: float) -> float:
    """左矩形积分 ∫ x(t) dt ≈ Σ x_k · dt。

    D06 的核心恒等式：Σ_k ∫ N_k dt  ≡  Σ_i ΔT_i
    （排队积分 = 全体车辆的额外等待之和），证明见教案 §3。
    """
    return sum(x * dt for x in series)


def route_split(demand: float, n: dict, exits: dict, quantum: float = 0.1) -> dict:
    """合规司机的路由：把 demand 逐份分给"预估等待 n_k/f_k 最小"的出口。

    这就是 D06 §4 里那条个体最优策略的代码化：
    司机看导航给出的排队长度，选清空时间最短的那个出口；
    不允许临口跨线变道，所以决策必须发生在进入转换区之前。

    用 0.1 veh/min 的小份贪心分配，等价于"所有理性司机同时把 n/f 拉平"。
    """
    assigned = {k: 0.0 for k in exits}
    steps = int(round(demand / quantum))
    for _ in range(steps):
        best = min(exits, key=lambda k: (n[k] + assigned[k]) / exits[k]["f"])
        assigned[best] += quantum
    return assigned


def run_queue_scenario(name: str, base: float, slope: float,
                       use_guide: bool, minutes: float = MINUTES,
                       dt: float = DT_MIN) -> dict:
    """跑一个出口场景，返回排队序列、积分、溢出时刻。

    base   初始总到达量（veh/min）
    slope  每分钟增长量（veh/min per min），模拟晚高峰爬坡
    use_guide  True = 导航前置分流（司机按 n/f 选出口）
               False = 固定分流 55/30/15（传统：大家都按习惯往下第一个出口挤）
    """
    n = {k: 0.0 for k in EXITS}
    series = {k: [] for k in EXITS}
    overflow_min = None

    steps = int(round(minutes / dt))
    for i in range(steps):
        t = i * dt
        demand = base + slope * t
        if use_guide:
            split = route_split(demand, n, EXITS, quantum=0.2)
        else:
            split = {"A": demand * 0.55, "B": demand * 0.30, "C": demand * 0.15}
        for k in EXITS:
            n[k] = queue_step(n[k], split[k], EXITS[k]["f"], dt)
            series[k].append(n[k])
        if overflow_min is None and max(n.values()) > N_TH:
            overflow_min = t

    integrals = {k: integrate(series[k], dt) for k in EXITS}
    return {
        "name": name,
        "n": n, "series": series, "integrals": integrals,
        "total_integral": sum(integrals.values()),
        "peak": max(max(s) if s else 0.0 for s in series.values()),
        "overflow_min": overflow_min,
    }


# ============================================================
# 二、扰动积分与扰动离散度（D07 的锚点）
# ============================================================

def event_cost(n_follower: int, brake_s: float) -> float:
    """单次临口变道的总代价 c（veh·s）：n 辆后车各损失 brake_s 秒。

    取 6–10 辆后车、每次 2–4 s 刹车的量级来源见 D07 §2.1；
    这是**量级推断**，不是实测标定值。
    """
    return n_follower * brake_s


def make_events(kind: str, count: int, minutes: float = MINUTES,
                seed: int = 20261201) -> list[float]:
    """生成扰动事件时刻表（分钟）。

    kind="clustered"  短时扎堆脉冲：分若干组，组内密集（现状的无规则插队）
    kind="uniform"    时序均匀：被转换区排队整形后的事件（本方案的目标形态）
    两者数量可比，用来分离"总量"与"聚集度"两个维度。
    """
    rng = random.Random(seed)
    if kind == "clustered":
        bursts = 6
        centers = [rng.uniform(0, minutes) for _ in range(bursts)]
        groups = [count // bursts + (1 if i < count % bursts else 0) for i in range(bursts)]
        out = []
        for c, g in zip(centers, groups):     # 基数均摊到尾组，保证总数恰为 count
            for _ in range(g):
                out.append(min(minutes - 1e-6, max(0.0, rng.gauss(c, 1.2))))
        return sorted(out)
    return sorted(rng.uniform(0, minutes) for _ in range(count))


def perturbation_integral(events: list[float], cost: float,
                          minutes: float = MINUTES, dt: float = 1.0) -> tuple[float, list[float]]:
    """I = ∫ ε(t) dt。把脉冲代价摊到时间栅格上，返回 (I, ε 序列)。

    ε(t) 被定义为"该分钟内的扰动代价率"（veh·s/min）。
    左矩形积分后 I = Σ c_i，与事件怎么分布无关 —— 这正是 D07 §2.2
    要说明的：积分只量总剂量，量不出扎堆。
    """
    steps = int(round(minutes / dt))
    eps = [0.0] * steps
    for t in events:
        idx = min(steps - 1, int(t / dt))
        eps[idx] += cost
    return integrate(eps, dt), eps


def cluster_cv(events: list[float], window: float = 5.0,
               minutes: float = MINUTES) -> float:
    """把事件落进定长窗口，算每窗计数的变异系数 CV = σ/μ。

    CV 是"离散度"最便宜的可采集代理：交管侧本来就在按 5 分钟窗口
    统计违规事件，直接算 CV 即可，不需要连续积分器。
    """
    bins = [0] * max(1, int(round(minutes / window)))
    for t in events:
        bins[min(len(bins) - 1, int(t / window))] += 1
    mu = sum(bins) / len(bins)
    if mu == 0:
        return 0.0
    var = sum((b - mu) ** 2 for b in bins) / len(bins)
    return math.sqrt(var) / mu


def kingman_wait(rho: float, cv_a: float, cv_s: float, mean_service_s: float) -> float:
    """Kingman 近似：E[W_q] ≈ (ρ/(1−ρ)) · (CV_a² + CV_s²)/2 · E[S]。

    这是 M/G/1 排队在非泊松到达下的常用近似，D07 §3 用它说明
    "同样总量、聚集度不同 → 等待时长成倍不同"。
    ρ 必须 < 1，否则返回 inf。
    """
    if rho >= 1.0:
        return math.inf
    return rho / (1.0 - rho) * (cv_a ** 2 + cv_s ** 2) / 2.0 * mean_service_s


# ============================================================
# 三、拉链交替与公交优先通道（D08 的锚点）
# ============================================================

def zipper_throughput(f_merge: float, ratio: float = 0.5) -> float:
    """交替插入下，单条支流的最大通过率（veh/min）。

    f_merge 是汇入点的物理服务能力；1:1 交替意味着两条流各得一半。
    一旦支流到达率超过返回值，该支流排队无界增长 —— 与"是否拉链"无关。
    """
    return f_merge * ratio


def should_cite(in_bus_zone: bool, queue_over_threshold: bool,
                warned_s: float, left_after_warn: bool,
                warn_grace_s: float = 20.0) -> bool:
    """抓拍判定：三个条件必须同时成立（合取，不是任一）。

    1. 空间：车的排队位置已侵入公交基线子区（不是"车在这条宽车道里"）
    2. 时序：系统已下发腾退预警，且已过了合理反应时间 warn_grace_s
    3. 行为：过了宽限期仍未驶离

    只要有一条不成立就不罚。这条合取是"不误罚正常社会车"的唯一保障，
    也是 D08 §5 的执法红线。
    """
    return (in_bus_zone and queue_over_threshold
            and warned_s >= warn_grace_s and not left_after_warn)


def lane_changes_to_exit(bus_index: int, total_lanes: int, exit_on_right: bool = True) -> int:
    """公交从第 bus_index 条车道到右侧出口需要几次强制变道（从 1 计）。

    中间布置的复合车道只要 1 次；最左侧专用道要 2–3 次。
    D08 §2.3 用它论证"变道次数越多，冲突窗口越多"。
    """
    if not exit_on_right:
        return bus_index - 1
    return total_lanes - bus_index


def violation_rate(day: int, p0: float = 0.35, floor: float = 0.06,
                   tau: float = 9.0) -> float:
    """熟练度周期：违规率随时间指数衰减到地板值。

    p(day) = floor + (p0 − floor) · exp(−day/τ)
    这是 D06 §5 / D08 §6 里"初期能拦大头、长尾要靠熟练度"的定量版本；
    τ 是时间常数（天），是唯一需要现场标定的参数。
    """
    return floor + (p0 - floor) * math.exp(-day / tau)


# ============================================================
# 四、演示与自检
# ============================================================

def _fmt_kv(label: str, value: str, width: int = 26) -> str:
    return f"  {label:<{width}} {value}"


def demo_queue() -> None:
    print("\n=== [1] 排队动力学：单点固定分流 vs 导航均衡分流（D06） ===")
    print(_fmt_kv("出口 A/B/C 放行能力 f", "20.0 / 17.5 / 18.3 veh/min"))
    print(_fmt_kv("合计能力", f"{sum(v['f'] for v in EXITS.values()):.1f} veh/min"))
    print(_fmt_kv("溢出阈值 N_th", f"{N_TH:.0f} veh"))

    cases = [
        ("① 现状：固定 55/30/15，D=15+0.30t", 15.0, 0.30, False),
        ("② 方案：导航按 n/f 分流，同流量", 15.0, 0.30, True),
        ("③ 总量超载：D=15+0.45t，仍分流", 15.0, 0.45, True),
    ]
    for name, base, slope, guide in cases:
        r = run_queue_scenario(name, base, slope, guide)
        print(f"\n{name}")
        for k in "ABC":
            print(_fmt_kv(f"  出口 {k} 期末排队", f"{r['n'][k]:5.1f} veh"
                          f"　队列积分 {r['integrals'][k]:8.0f} veh·min"))
        ov = "无溢出" if r["overflow_min"] is None else f"第 {r['overflow_min']:.0f} 分钟起溢出"
        print(_fmt_kv("  排队总积分 Σ∫N dt", f"{r['total_integral']:.0f} veh·min"))
        print(_fmt_kv("  溢出判定", ov))

    print("\n读法：①→② 是同一批车换个出口排队，总能力够但单点不够；")
    print("      ②→③ 是总需求超过 A+B+C 合计能力，排队只是被摊平、不会消失。")


def demo_perturb() -> None:
    print("\n=== [2] 扰动积分与离散度：同总量、不同聚集度（D07） ===")
    cost = event_cost(8, 3.0)
    print(_fmt_kv("单次事件代价 c", f"{cost:.0f} veh·s（8 辆后车 × 3 s）"))

    old = make_events("clustered", 60)
    new = make_events("uniform", 40)
    i_old, _ = perturbation_integral(old, cost)
    i_new, _ = perturbation_integral(new, cost)
    print(_fmt_kv("现状（60 次扎堆）", f"I={i_old:.0f} veh·s　CV={cluster_cv(old):.2f}"))
    print(_fmt_kv("方案（40 次均匀）", f"I={i_new:.0f} veh·s　CV={cluster_cv(new):.2f}"))

    print("\nKingman 近似：同样的 ρ 与服务时间，只改到达的变异系数 ——")
    e_s, rho = 2.0, 0.8
    for cv_a in (0.5, 1.0, 1.5):
        w = kingman_wait(rho, cv_a, 0.5, e_s)
        print(_fmt_kv(f"  CV_a={cv_a:.1f}", f"E[W_q] ≈ {w:5.1f} s"))
    print("  读法：ρ 不动、CV_a 从 0.5 涨到 1.5，等待从 2 s 变 10 s，是 5 倍。")
    print("        所以只压总量不够，必须同时压离散度。")


def demo_zipper() -> None:
    print("\n=== [3] 拉链交替与公交优先通道（D08） ===")
    f_merge = 30.0                       # 30 veh/min = 1800 veh/h
    cap = zipper_throughput(f_merge)
    print(_fmt_kv("汇入点能力 f_merge", f"{f_merge:.0f} veh/min"))
    print(_fmt_kv("单支流上限（1:1 交替）", f"{cap:.1f} veh/min"))
    for lam in (12.0, 14.9, 16.0):
        t = queue_clear_time(6.0, cap, lam)
        s = "永远清不掉" if t == math.inf else f"{t:.1f} 分钟清完 6 辆"
        print(_fmt_kv(f"  支流到达 λ={lam:.1f}", s))

    print("\n熟练度周期（违规率随天数衰减）：")
    for d in (0, 3, 7, 14, 30):
        print(_fmt_kv(f"  第 {d:2d} 天", f"违规率 {violation_rate(d)*100:4.1f}%"))

    print("\n抓拍判定合取示例（三条同时成立才罚）：")
    rows = [
        ("公交在场、未预警、车在道内", True, False, 0.0, False),
        ("已预警、宽限期内、尚未驶离", True, True, 8.0, False),
        ("已预警、超宽限期、仍未驶离", True, True, 45.0, False),
        ("已预警、超宽限期、已驶离", True, True, 45.0, True),
    ]
    for label, zone, over, warned, left in rows:
        print(_fmt_kv(f"  {label}", "抓拍" if should_cite(zone, over, warned, left) else "不抓拍"))

    print("\n公交到右侧出口要几次强制变道（三车道主线）：")
    for idx, label in ((1, "最左侧专用道"), (2, "中间复合车道")):
        print(_fmt_kv(f"  {label}", f"{lane_changes_to_exit(idx, 3)} 次"))


def check() -> int:
    """自检断言。全部通过返回 0；任何一条失败抛异常。"""
    # 1. 排队不会为负
    assert queue_step(1.0, 0.0, 20.0, 1.0) == 0.0
    # 2. 净速率为 0 时永远清不掉
    assert queue_clear_time(6.0, 10.0, 10.0) == math.inf
    # 3. 排队积分 = 线性增长下 ½·Δ·T²
    delta, minutes = 5.0, 10.0
    n_list = [delta * i for i in range(1, int(minutes) + 1)]
    assert abs(integrate(n_list, 1.0) - 0.5 * delta * minutes * (minutes + 1)) < 1e-9
    # 4. 路由：谁排队短就给谁
    n = {"A": 30.0, "B": 2.0, "C": 2.0}
    s = route_split(1.0, n, EXITS)
    assert s["A"] == 0.0 and s["B"] + s["C"] > 0
    # 5. 扰动积分与分布无关，只与总量有关
    cost = 24.0
    a, _ = perturbation_integral(make_events("clustered", 10), cost)
    b, _ = perturbation_integral(make_events("uniform", 10), cost)
    assert abs(a - b) < 1e-9 and abs(a - 10 * cost) < 1e-9
    # 6. 聚集度确实不同
    assert cluster_cv(make_events("clustered", 60)) > cluster_cv(make_events("uniform", 60))
    # 7. Kingman 单调
    assert kingman_wait(0.8, 1.5, 0.5, 2.0) > kingman_wait(0.8, 0.5, 0.5, 2.0)
    # 8. 抓拍合取：少一条就不罚
    assert not should_cite(True, False, 45.0, False)
    assert not should_cite(True, True, 5.0, False)
    assert not should_cite(True, True, 45.0, True)
    assert should_cite(True, True, 45.0, False)
    # 9. 中间车道变道次数最少
    assert lane_changes_to_exit(2, 3) <= lane_changes_to_exit(1, 3)
    # 10. 熟练度单调下降
    assert violation_rate(0) > violation_rate(7) > violation_rate(60)
    print("check: 10/10 断言通过")
    return 0


def main(argv: list[str]) -> int:
    cmd = argv[1] if len(argv) > 1 else "all"
    if cmd in ("all", "queue"):
        demo_queue()
    if cmd in ("all", "perturb"):
        demo_perturb()
    if cmd in ("all", "zipper"):
        demo_zipper()
    if cmd in ("check", "all"):
        check()
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
