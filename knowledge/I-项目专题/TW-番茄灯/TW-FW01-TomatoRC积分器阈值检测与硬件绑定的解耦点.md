# Tomato RC 积分器阈值检测与硬件绑定的解耦点

**学科**：嵌入式系统 / 传感器信号处理
**仓库/模块**：`aicu-app-tomato-fw` / `shared`（固件公版层）
**项目锚点**：`Firmware/now/v2.0.0/shared/RCIntegrator.cpp`、`Firmware/now/v2.0.0/c6/PirSensor.cpp`
**先修**：无
**建议课时**：25–30 分钟

---

## 0. 你将学到

- 能解释 RC 积分器（一阶低通滤波器）在番茄灯判决层的物理含义和阈值触发机制。
- 能对比 Tomato 的 RC 积分与 Cane 的三层壳判决模型，说出两者的复杂度差异及设计原因。
- 能在 shared/RCIntegrator.cpp 中定位 `integrate()` / `detect()` / `coolDown()` 三个核心函数，解释它们如何对应"积分 → 阈值 → 冷却"三阶段。
- 能说出 RCIntegrator 解耦点：哪些部分是公版（shared/ 跨平台）、哪些是专属（c6/ 平台实现），以及"蜕皮"边界在哪里。

## 1. 先建立直觉

想象一个**漏水的水桶**——每隔 1ms 往桶里倒一杯水（传感器读数），同时桶底有个小孔在漏（时间常数 τ 的指数衰减）。如果水面（积分值 v(t)）超过阈值，就判定为"被打湿了"（DISTURBANCE 事件）。触发后关水龙头 5 秒（冷却），让桶底的水漏光再开。

如果没有这个 RC 积分器，项目会犯的错：PIR 传感器的数字输出有**抖动**（人走过一下就触发），直接拿原始读数判，会产生大量误触发的 DISTURBANCE 事件。番茄灯的用户会因为"红灯一直闪"而放弃使用。积分效果就是**把瞬时尖峰抹平**——只有持续的高位（人真的在桌旁）才会积分到阈值以上。

## 2. 核心概念

**概念 1：RC 积分器（一阶低通 + 阈值检测 + 冷却）**
- 定义：用指数衰减积分器对传感器读数加权求和，积分值超阈值时触发事件，触发后进入冷却期（强制不响应）。
- 数学模型：`v(t+Δt) = v(t) × exp(-Δt/τ) + input(t) × (1 - exp(-Δt/τ))`。
- 数量级：τ 通常 3–10 秒，Δt = 1ms（固件快系统周期）。
- 常见误解：把 RC 积分器当成"平均滤波"。实际上 exp 衰减的权重是**按时间指数递减**的——最近的读数权重最大，越老越轻，不是均等权重。

**概念 2：判决层（Decision Layer）**
- 定义：三层架构里**从传感器原始读数到语义事件**的那一层。不做业务判断（那是业务层的事），只做"传感器值 → 事件"的判决。
- Tomato 的判决层：只有 RCIntegrator + EventSeal。**非常薄**——因为番茄灯只需要"传感器越阈 → DISTURBANCE"这一种判决。
- Cane 的判决层：三层壳（阈值 + 滞回 + 积分）+ 帧级协议解析。**非常厚**——因为 Cane 要处理 USB-C 线缆噪声、手机握手协议、支付确认等复杂判决。

**概念 3：公版 vs 专属（Generic vs Concrete）**
- 定义：shared/ 层（公版）跨 ESP32 C6 / S3 / 全志 Linux 共用，c6/ / s3/ / linux/ 层（专属）各平台独立实现。
- 解耦规则：shared/ 层**零平台专属 include**（禁 Arduino.h / Preferences.h / c6/config.h）。
- RCIntegrator 的常量（τ、阈值、冷却）都在自己头文件里定义，不从 config.h 读——这就是解耦。

## 3. 关键公式 / 协议帧 / 判据

**RC 积分更新公式**（来自 RCIntegrator.cpp `integrate()`）：

```
v_new = v_old * exp(-dt / TAU) + raw * (1 - exp(-dt / TAU))
```

| 符号 | 含义 | 单位 | 番茄灯实际值 |
|---|---|---|---|
| v_old | 上一时刻积分值 | 0.0–1.0 | float |
| v_new | 当前积分值 | 0.0–1.0 | float |
| dt | 距上次积分的时间 | ms | 1（快系统周期）|
| TAU | 积分时间常数 | ms | 3000（3 秒）|
| raw | 当前传感器原始读数 | 0.0–1.0 | PIR 触发时 ~1.0，否则 ~0.0 |

**阈值检测判据**（来自 RCIntegrator.cpp `detect()`）：

```
if (v_new >= FIRE_THRESHOLD && !cooling) {
    firing = true;
    lastFireTs = now;
    intensity = (v_new - FIRE_THRESHOLD) / (1.0 - FIRE_THRESHOLD);
}
```

- FIRE_THRESHOLD：0.7（需要至少 70% 的积分值才触发）
- intensity：超阈部分归一化到 0.0–1.0，作为 DISTURBANCE 事件的"严重程度"字段
- 冷却期：FIRE_COOLDOWN_MS = 5000（触发后 5 秒内不响应）

**算例**：PIR 传感器持续 HIGH（raw=1.0），τ=3s，dt=1ms，FIRE_THRESHOLD=0.7。

exp(-0.001/3000) ≈ 0.9999997

逐步算：
- 第 0 ms：v=0
- 第 1 ms：v = 0 × 0.9999997 + 1.0 × (1-0.9999997) ≈ 0.0000003
- 第 100 ms：v ≈ 1 - exp(-0.1/3) ≈ 0.0328
- 第 1000 ms（1秒）：v ≈ 1 - exp(-1/3) ≈ 0.2835
- 第 3000 ms（3秒）：v ≈ 1 - exp(-3/3) ≈ 0.6321
- 第 4200 ms：v ≈ 1 - exp(-4.2/3) ≈ **0.7630 ≥ 0.7 → 触发！** intensity = (0.7630 - 0.7) / 0.3 ≈ 0.210

**结论**：人在座位上**持续坐 4.2 秒**才会触发 PIR DISTURBANCE。路过一下（<1 秒）不会触发。

## 4. 项目里怎么用（锚点逐条）

**锚点 1：shared/RCIntegrator.cpp — `integrate()`**
- 符号：`void integrate(float raw)`
- 对应概念：RC 积分器指数衰减更新
- 为什么这么写：`exp(-dt/TAU)` 是一阶 RC 电路的解析解。注意 dt 在快系统里恒为 1ms，但函数签名接受任意 dt——这是跨平台设计（Linux 下调度可能不精确 1ms）。

**锚点 2：shared/RCIntegrator.cpp — 常量定义**
- 符号：`static constexpr float FIRE_THRESHOLD = 0.7f`、`static constexpr uint32_t RC_FIRE_COOLDOWN_MS = 5000`、`static constexpr float TAU_MS = 3000.0f`
- 对应概念：公版 vs 专属解耦
- 为什么这么写：常量**直接定义在 RCIntegrator.h**，不从 c6/config.h 读。如果换平台（S3 钉核后想改阈值到 0.8），改 RCIntegrator.h 就行——shared/ 层可以在公版接口不变的前提下"蜕皮"内部实现。

**锚点 3：c6/PirSensor.cpp — `read()`**
- 符号：`uint16_t read()`（数字读数）
- 对应概念：物理层 → 判决层的数据契约
- 为什么这么写：PirSensor 是**纯物理层**——它只调 `digitalRead(GPIO_NUM)` 读电平，**不做任何阈值判断**。判决逻辑全在 RCIntegrator。这就是三层截断的纪律——物理层只出原始数据，判决层才判。

**锚点 4：main_sim.cpp（sim/） — 注入修复**
- 符号：`lastFireTs` 初值哨兵修复为 `0u - RC_FIRE_COOLDOWN_MS`
- 对应概念：冷却误判 bug + shared/ 层跨平台一致性
- 为什么这么写：旧代码 `lastFireTs = 0` 导致开机前 5 秒（冷却期内）持续 HIGH 也不触发。哨兵让"仿真时间 0"等价于"5 秒前已触发过"——首次 HIGH 立即触发冷却判定不阻塞。**这是真机也受益的 shared/ 层修复**。

## 5. 常见误区

**误以为**：RC 积分器里要调 config.h 里的引脚号才能工作。
**实际上**：RCIntegrator 只接受 **0.0–1.0 的 float 读数**，完全不关心数据来自哪个 GPIO。GPIO 号在 c6/PirSensor.cpp 里读电平，归一化后传给 RCIntegrator——两层解耦。

**误以为**：τ 越大越"稳定"，应该调大。
**实际上**：τ 决定**响应速度**。τ 太大（比如 10 秒）→ 人离开座位 10 秒后才检测到→ 红灯闪得晚，失去意义。τ 太小（比如 0.5 秒）→ 路过也触发→ 误报。3 秒是 PIR 数字传感器的经验平衡点。

**误以为**：Cane 三层壳（阈值 + 滞回 + 积分）比 Tomato 一层积分"更高级"。
**实际上**：**复杂度 = 需求**。Tomato 只需要"传感器持续 HIGH → DISTURBANCE"，一层 RC 积分够了。Cane 要处理 USB-C 线缆噪声（施密特滞回消抖）、手机帧级协议校验（CRC + 长度校验）、支付确认（三阈值壳）——三层壳是必要的，不是"更高级"。

**误以为**：RCIntegrator 里的 expf() 很慢，应该换成整型。
**实际上**：当前 tomato 判决层**非常薄**——只有一个 RCIntegrator。如果未来真机实测 expf 占快系统时间 > 10%，可以蜕皮为**施密特滞回 + peak hold**（无 expf，快 5x），但**接口签名 + 输出字段不变**——上层 EventSeal 和 HTML 侧零改动。

## 6. 自测题

### 概念题

**Q1**：番茄灯判决层和 cane 判决层在"厚度"上有什么区别？为什么？

**Q2**：如果 RCIntegrator 的 `integrate()` 函数内部 include 了 `c6/config.h` 来读 TAU，这违反了什么纪律？应该怎么改？

### 计算题

**Q3**：PIR 传感器持续 HIGH（raw=1.0），τ=3s。人坐了 1 秒就起身（切换为 raw=0）。积分值在 1 秒时是多少？起身 2 秒后（t=3s 总时间）积分值衰减到多少？会不会触发 DISTURBANCE（FIRE_THRESHOLD=0.7）？

**Q4**：如果固件快系统周期从 1ms 改成 10ms（性能降级），τ=3000ms 不变，FIRE_THRESHOLD=0.7 不变。人坐多久会触发？跟原来 1ms 周期的触发时间差多少？

### 回到代码定位题

**Q5**：打开 `shared/RCIntegrator.cpp`，找到 `coolDown()` 函数（或类似名字）。它用什么方法判断"冷却期是否结束"？如果 `now` 是 device_ts（独立时钟），它跟墙钟的时间关系是什么？

### 参考答案

**Q1**：Tomato 判决层**极薄**——只有 RCIntegrator + EventSeal。因为番茄灯只有"传感器越阈 → DISTURBANCE"一种判决，不需要复杂的帧级协议处理。Cane 判决层**很厚**——三层壳（阈值 + 滞回 + 积分）+ 帧级解析 + CRC 校验。因为 Cane 要处理 USB-C 线缆噪声、手机 BLE 握手、支付确认这些多源复杂判决。**复杂度匹配需求**。

**Q2**：违反了 `CONSTRAINTS.md §三` 的跨平台抽象纪律——shared/ 层禁 include 平台专属头。应该把常量定义**直接写在 RCIntegrator.h** 里作为 `static constexpr`，不从 config.h 读。

**Q3**：t=1s 时 v = 1 - exp(-1/3) ≈ 0.2835（< 0.7，未触发）。t=3s 总时间（起身 2s 后）：`v = 0.2835 × exp(-2/3) + 0 × (1-exp(-2/3))` ≈ 0.2835 × 0.5134 ≈ 0.1456。全程**不会触发 DISTURBANCE**——符合"路过一下不报"的需求。

**Q4**：τ=3000ms 不变，但 dt=10ms。exp(-10/3000) ≈ 0.996664。逐步积分到 0.7 的时间：解 `1 - exp(-t/3000) = 0.7` → t = -3000 × ln(0.3) ≈ 3612ms。跟 dt=1ms 的解**一样**（τ 是主要时间常数，dt 影响可以忽略）。触发时间差 < 1ms，实际无区别。**RC 积分的稳态响应只跟 τ 有关，跟采样频率无关**——这是它作为判决层的核心优势。

**Q5**：冷却判断通常是 `now - lastFireTs >= COOLDOWN_MS`。device_ts 是**固件内部独立时钟**（由快系统 tick 推进，跟墙钟可能有偏差）。HTML 侧对账时用的就是 device_ts——它是 EventSeal 封印链的锚点时间戳。

## 7. 延伸阅读

- 仓内文档：`doc/🟠-decision/02-设计决策规约.md`（选型背景）、`doc/🟠-decision/04-自检清单规约.md`（抽象纪律）、`fw/README.md · 🧬`（公版 vs 专属蜕皮模型）
- 已有知识：主仓 `knowledge/D-控制理论与系统/D14-快慢系统解耦与钉核纪律.md`、`knowledge/B-电子工程/B01-施密特滞回.md`
- 经典参考：Analog Devices《一阶滤波器设计指南》（RC 积分器的工程实现）
