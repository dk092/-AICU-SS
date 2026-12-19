# 为什么「列差查表」不是经验阈值，而是有数学根基的包络？

**学科**：控制理论 / 嵌入式软件架构
**仓库/模块**：`aicu-app-cane` / `CONT`（列差查表控制框架；实现在 `aicu-app-cane/fw` 的 `diff_schedule.h` + `straight_fsm.c`）
**项目锚点**：`aicu-app-cane/fw/src/diff_schedule.h:cv_diff_schedule()`（查表三步核心函数）、`:CV_LOW_E_ALLOW_MM / CV_LOW_E_FAULT_MM`（E_allow/E_fault 包络）、`:cv_diff_is_stable()`（滞环防抖）、`:CV_MM_PER_PULSE`（编码器换算系数）；`aicu-app-cane/doc/_reference/doc-history/10-列差查表框架与控制路线-2026-11-17.md` §二–§三
**三层截断位置**：全层
**先修**：`CV-ARCH01-三层壳架构与Simplex安全控制器.md`
**建议课时**：25–30 分钟

---

## 0. 你将学到

- 能解释割圆法的"列差（一阶差分）"为什么能迁移到"用离散执行逼近连续路径"的误差模型上。
- 能在脑子里画出三层安全壳（比例/微分/积分）各自管什么，并说清为什么微分层能"提前预警"。
- 能计算一个真实的 Δ_k 并查表判断，同时能解释滞环参数为什么要设 `CV_HYSTERESIS_RATIO=0.3`。
- 能区分 `DIFF_STABLE / DIFF_ADJUST / DIFF_FAULT` 三个返回值各自触发什么动作。
- 能在 `diff_schedule.h` 里定位四个精度档（low/mid/high/ultra），并说明为什么 MVP 只启用 low 档。

## 1. 先建立直觉

想象你在高速上开车，眼睛盯着前方车道线。你的方向盘调整不是"车道线歪了就猛打一把"——而是：
- 车道线轻微偏移（在你的感知包络内）→ 不动方向盘
- 偏移有点大但还能救 → 微调
- 偏移超出安全范围 → 猛打或刹车

这就是列差查表的直觉：**列差 Δ_k 就是你的"车道线偏移量"，E_allow 就是"感知包络"，E_fault 就是"安全红线"**。三层安全壳就是方向盘调整的三层策略。

这个类比的失效点在：你开车时同时在看"偏移趋势"（车道线还在往我这边歪吗？）和"偏移累积"（已经歪了多久了？）——这就是微分层和积分层。而很多循迹小车只看当前偏差（只有比例层），这在复杂路况下会"等到偏出包络才反应"，而微分层能提前预警。

没有这层知识会犯的错：直接把经验阈值写进 if-else（比如"偏 5 mm 就调"），不知道这个 5 mm 背后有"割圆法反推 → 设备标定 → 真机修正"的数学链。阈值变成经验值，换底盘/换传感器就得重新瞎拍。

## 2. 核心概念

### 2.1 列差 Δ_k：不是"误差"，是"逼近过程的步长"

传统割圆法：

```
圆内接正 n 边形周长 → π_n = L_n / 2r
相邻两次的一阶差分：Δ_n = π_{2n} − π_n
```

这个 Δ_n 随 n 增大而收缩，误差大约按 `1/n²` 下降。

**迁移**：任何"用离散执行逼近连续路径"的过程都有这个结构。在我们的项目里：

```
Δ_k = 编码器位移差 = 实际位移_k − 实际位移_{k-1}（或：左右轮位移差）
```

关键区分：Δ_k 不是"传感器读数的噪声"，是**离散逼近连续路径时必然产生的步长偏差**。精度档越高（越高曲率、越复杂路况），允许的 Δ_k 包络越窄。

### 2.2 三层安全壳：比例/微分/积分

| 层 | 公式 | 管什么 | 触发 |
|---|---|---|---|
| 比例（主判据） | Δ_k 本身 | 现在准不准 | 与 E_allow/E_fault 比较 |
| 微分（趋势） | `e_k_dot = (Δ_k − Δ_{k-1}) / Δt` | 会不会很快不准 | 趋势超阈值 → 提前升档/降速 |
| 积分（累积） | `E_k += Δ_k × Δt` | 长期准不准 | 累积超阈值 → 慢校准，防死区漂移 |

**在线只做加减法和查表**，不算曲率/三角/圆弧——这是硬纪律，F103 没 FPU。

### 2.3 滞环防抖：为什么超 E_allow 才调、调到 E_allow - δ 才停

如果没有滞环，列差刚好在 E_allow 边界抖动时，舵机会反复调停调停，反而制造噪声。

`diff_schedule.h:cv_diff_is_stable()` 的实现：

```c
const float ea = CV_LOW_E_ALLOW_MM * (1.0f - CV_HYSTERESIS_RATIO);  // = 3.5 mm
const float ad = (delta_k < 0) ? -delta_k : delta_k;
return (ad <= ea) ? 1 : 0;
```

滞环收紧到 `5.0 × (1-0.3) = 3.5 mm` 才算稳定。**进去用 E_allow=5.0 放开，出来用 3.5 收紧**——单向阈值差 1.5 mm，刚好消化掉边界抖动。

### 2.4 四个精度档与当前 MVP 策略

```
low    直道/大弯      E_a=5.0mm   E_f=20.0mm   5 Hz    ← MVP 只启用这档
mid    常规弯道      E_a=2.0mm   E_f=8.0mm   10 Hz
high   窄弯/密障      E_a=1.0mm   E_f=4.0mm   20 Hz
ultra  高曲率变化     E_a=0.5mm   E_f=2.0mm   40 Hz
```

每个档的控制频率是查表密度的另一面——档越高，表越密，算得越快。MVP 只启用 low 档，因为直线引路场景不需要处理高曲率，多档切换依赖曲率传感器（硬件未购）。

## 3. 关键公式与算例

### 3.1 编码器换算系数

```
MM_PER_PULSE = π × D / (N × G)
  D = 65.0 mm（TT 马达驱动轮径）
  N = 11（霍尔编码器线数）
  G = 90（1:90 减速比）
```

手算：

```
MM_PER_PULSE = π × 65 / (11 × 90) ≈ 204.20 / 990 ≈ 0.2063 mm/pulse
```

这个值在 `diff_schedule.h:CV_MM_PER_PULSE = 0.206266f` 是固定宏，不是变量。换底盘必须重算，因为轮径/编码器/减速比都变了。

### 3.2 查表三步的执行结果

```c
static inline cv_diff_action_t cv_diff_schedule(float delta_k, cv_band_t band) {
    const float ea = CV_LOW_E_ALLOW_MM;   // 5.0 mm
    const float ef = CV_LOW_E_FAULT_MM;   // 20.0 mm（= 5.0 × 4.0）
    const float ad = (delta_k < 0) ? -delta_k : delta_k;
    if (ad > ef) return DIFF_FAULT;
    if (ad > ea) return DIFF_ADJUST;
    return DIFF_STABLE;
}
```

### 3.3 完整算例

左轮 100 pulse、右轮 112 pulse：

```
Δ_k = (112 − 100) × 0.2063 = 12 × 0.2063 ≈ 2.47 mm
|Δ_k| = 2.47 ≤ 5.0 (E_allow)
→ DIFF_STABLE，放行主控制环，舵机不调
```

左轮 100 pulse、右轮 130 pulse：

```
Δ_k = 30 × 0.2063 ≈ 6.19 mm
5.0 < 6.19 ≤ 20.0
→ DIFF_ADJUST，安全壳拦截，先 cv_emit 封印，再以 SLOW 档放行
```

左轮 100 pulse、右轮 200 pulse：

```
Δ_k = 100 × 0.2063 ≈ 20.63 mm
20.63 > 20.0
→ DIFF_FAULT，先 cv_emit(EVT_ENVELOPE) 封印，再发停车命令
```

### 3.4 滞环算例

`CV_HYSTERESIS_RATIO=0.3`，`CV_HYSTERESIS_COUNT=3`，包络内要连续 3 次稳定才确认稳定。Δ_k 序列：

```
第 1 拍：|Δ| = 4.2 mm → > 3.5（滞环线）→ unstable
第 2 拍：|Δ| = 3.8 mm → > 3.5 → unstable
第 3 拍：|Δ| = 3.4 mm → ≤ 3.5 → stable_count++ = 1
第 4 拍：|Δ| = 3.2 mm → ≤ 3.5 → stable_count++ = 2
第 5 拍：|Δ| = 2.9 mm → ≤ 3.5 → stable_count++ = 3（确认稳定）
```

## 4. 项目里怎么用（锚点逐条）

| 锚点 | 符号 | 对应本文哪条 |
|---|---|---|
| `diff_schedule.h` | `CV_MM_PER_PULSE = 0.206266f` | §3.1 编码器换算系数；固定宏，换底盘必须重算 |
| `diff_schedule.h` | `CV_LOW_E_ALLOW_MM = 5.0f` + `CV_LOW_E_FAULT_MM = E_ALLOW × 4.0` | §2.4 的 low 档包络；E_allow 来自数学反推（注释"K 反推值"），E_fault 是经验×4 |
| `diff_schedule.h` | `CV_HYSTERESIS_RATIO = 0.3f` + `CV_HYSTERESIS_COUNT = 3` | §2.3 滞环参数；注释明写"硬件到货后以实测标定替换" |
| `diff_schedule.h` | `cv_diff_schedule()`（static inline） | 查表三步核心；注释"MVP 硬编码走 low 档（跳过曲率传感器档位映射）" |
| `diff_schedule.h` | `cv_diff_is_stable()` | 滞环防抖；3.5 mm 是 `5.0 × (1 - 0.3)` 的直接翻译 |
| `diff_schedule.h` | `cv_diff_action_t`（`DIFF_STABLE/ADJUST/FAULT`） | §2 的三个返回值枚举 |
| `straight_fsm.h` | `cv_str_fsm_t.stable_count` | §2.3 的滞环计数器；`cv_str_tick()` 里用它累计 |
| `straight_fsm.h` | `cv_str_fsm_t.band = BAND_LOW` | §2.4 的 MVP 档位锁定；硬编码不走曲率映射 |

**参数为什么取这个值**：`CV_LOW_E_ALLOW_MM = 5.0` 注释说明是"数学反推定标"——`Δ_12 × K ≈ 5.0`，割圆法算出的基准，真机再实测校正。`CV_FAULT_MULT = 4.0` 是经验系数（E_fault = E_allow × 4.0），没有理论依据，注释明写"硬件到货后以实测标定替换"。

**改动会破坏什么**：如果把 `CV_MM_PER_PULSE` 改成一个变量（比如在电机初始化后动态设置），就失去了编译期可验证性——嵌入式固件里的参数必须是宏常量，运行时不能改（这也是 `diff_schedule.h` 整个用 static inline 实现的原因）；如果去掉 `cv_diff_is_stable()` 的滞环，边界抖动会让舵机反复调整，反而制造路径噪声。

## 5. 常见误区

- **误以为**「E_allow 是传感器噪声阈值」→ **实际上**它是**数学包络**——来自割圆法的"离散逼近连续路径"的误差模型，不是传感器噪声的工程值。当然真机噪声会叠加在这个包络上，但包络本身有数学根基。
- **误以为**「E_fault 就是 E_allow 的四倍」→ **实际上** `CV_FAULT_MULT=4.0` 是**经验系数**（注释明写），不是数学推导。它的来源是"从 E_allow 超到真正危险之间需要留多少距离才能刹住"——这个数必须真机测，拍脑袋的 4.0 只是起点。
- **误以为**「微分层是高阶导数，噪声太大没用」→ **实际上**微分层用的是"差分的差分"，在嵌入式上就是两次减法，没有浮点运算。它的作用是"提前预警"——当 Δ_k 还没到 E_allow，但趋势在加速变坏时，提前降速，不等到超包络才反应。
- **误以为**「滞环是"额外的防坑"可以不做」→ **实际上**没有滞环，舵机会在 E_allow 边界反复调整，等于在制造噪声。`diff_schedule.h` 里把滞环写成 `cv_diff_is_stable()` 独立函数，就是强制每层壳都要有滞环。
- **误以为**「四个精度档现在都要实现」→ **实际上** MVP 硬编码只启用 low 档，注释明写"跳过曲率传感器档位映射"。mid/high/ultra 等曲率传感器到货后再启用——现在写了也没用。

## 6. 自测题

1. **概念题**：割圆法的"列差 Δ_n"为什么能迁移到"循迹小车的编码器位移差"上？两者的同构点是什么？
2. **概念题**：E_allow 和 E_fault 的"数学根基"和"经验成分"分别是什么？哪个可以在设计时定，哪个必须真机测？
3. **计算题**：左轮 300 pulse、右轮 336 pulse，编码器参数同前（11 线、1:90、65 mm）。算 Δ_k 毫米数，并查表返回哪个 DIFF_*。
4. **计算题**：滞环 RATIO=0.3、COUNT=3。Δ_k 序列：4.1 → 3.9 → 3.3 → 2.8 → 3.6。在第几拍确认稳定？
5. **定位题**：`diff_schedule.h` 里哪个宏注释明确写了"硬件到货后以实测标定替换"？`cv_diff_schedule` 函数上方注释写了什么关于 MVP 策略？

### 参考答案

1. 两者都是"**离散执行逼近连续目标**"产生的一阶差分。割圆法是"正 n 边形逼近圆（连续曲线）"，编码器位移差是"两轮离散脉冲驱动小车逼近连续路径"。同构点：列差的包络随"精度档"（割圆法的 n、小车的路况复杂度）提高而单调收缩。
2. E_allow 有数学根基：`K_DEVICE × Δ_12`（割圆法反推），可以在设计时定基准值 5.0 mm；E_fault = E_allow × FAULT_MULT，FAUT_MULT 是经验系数，必须真机测刹车距离和可接受的制动延迟才能定。
3. `Δ_k = (336-300) × 0.2063 ≈ 36 × 0.2063 ≈ 7.43 mm`，5.0 < 7.43 ≤ 20.0 → **DIFF_ADJUST**。
4. 滞环线 3.5 mm。序列 4.1(>3.5, unstable) → 3.9(>3.5) → 3.3(≤3.5, stable_count=1) → 2.8(≤3.5, count=2) → 3.6(>3.5, count清零)。所以在第 4 拍本来要确认，但第 5 拍又超过了，**永远没确认成功**——滞环要求连续 3 次在 3.5 mm 以内才算稳定。
5. `diff_schedule.h` 第 23 行 `CV_FAULT_MULT` 上方注释"FAULT_MULT 和 HYSTERESIS_RATIO 是经验系数，硬件到货后以实测标定替换"；`cv_diff_schedule` 函数上方注释"MVP 硬编码走 low 档（跳过曲率传感器档位映射）"。

## 7. 延伸阅读

- 仓内：`aicu-app-cane/doc/_reference/doc-history/10-列差查表框架与控制路线-2026-11-17.md`（§二 数学基座、§三 查表控制框架、§五 人机责任分层）、`aicu-app-cane/doc/_reference/doc-history/13-带壳循迹车架构设计-2026-11-19.md`（§2 安全壳边界引用了 doc/10）
- 知识库：`CV-ARCH01-三层壳架构与Simplex安全控制器.md`（列差包络就是 Simplex 的 Safety Controller 内核）、`CF-CTRL01-差速驱动与PID循迹.md`（底层执行层）
- 经典：智能车电磁组的微弱噪声滤除（死区设计）；曲率感知 PID 增益调度（分段控制，与本文精度档切换同构）
