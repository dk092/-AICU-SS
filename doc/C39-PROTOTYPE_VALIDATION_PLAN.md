# AICU-SS 原型验证方案：从 ¥42 手工板到 0 元 PC 模拟

- **状态**：Draft（可直接用于 v0.1–v0.7 原型验证）
- **日期**：2026-10-16
- **关联**：`C38-STRATEGIC_ROADMAP.md`（阶段一/二技术成熟度推演）、`B11-ADR-001-ideal-design.md` v2（v0.1 宪法）

---

## 0. 背景：为什么绕 PMEM

战略层推演发现：种子期（v0.1–v0.5）**95% 的组件今天就能做**，唯一的硬约束是 aicu-bus 依赖的 PMEM 载体（Intel Optane 已停产，国产 PCM/RRAM 2027–2028 才量产）。

但 aicu-bus 在 PMEM 里承担的不是一个功能，而是**四个独立需求**——我们逐项绕过：

| # | PMEM 需求 | 绕过方案 | 成熟度 |
|---|-----------|----------|--------|
| R1 | 传感器数据被硬件层捕获（绕过 CPU） | SRAM + SPI DMA | ✅ ESP32 原生支持 |
| R2 | 非易失保存（掉电不丢） | SPI NOR Flash 环形缓冲区 + 超级电容兜底 | ✅ 量产元件 |
| R3 | 足够低的写入延迟 | SRAM 延迟 5–20ns，反射动作与持久化**两条路径分离**（互不阻塞） | ✅ 比 PMEM 更快 |
| R4 | 原子性 + 磨损均衡 | 软件环形缓冲区 + LFSR 磨损均衡 | ✅ 30 行 C 代码 |

**核心洞察**：PMEM 在整个路线图里的位置被重新定位——aicu-bus v0.2 先用 SRAM + NOR Flash 跑通核心原理，v1.0 再接国产 PMEM 做"官方替代"，接口代码不变，只换存储介质。

---

## 1. 原型验证的三种形态

按验证深度和成本递增：

| 形态 | 成本 | 验证深度 | 谁用 |
|------|------|----------|------|
| **形态 1：纯 PC 模拟（¥0）** | ¥0 | 所有数学模型、宪法接口、SS 级联原理、环形缓冲区 | 开发者、学生、算法研究者 |
| **形态 2：手工焊接板（¥42–¥118 / 板）** | ¥42–¥118 | RC 模拟积分→阈值→spike 的**物理确定性**、传感器直写 DMA | 硬件原型验证者 |
| **形态 3：混合板（¥53 / 板 + PC 协同）** | ¥53 + 1 台 PC | 真实物理单元 + 完整 aicu-bus + 上层应用消费路径 | 完整端到端 Demo |

三者**共享同一套 AICU-SS 宪法接口**（`aic_hal_*` 五函数），只是 HAL 实现不同：PC 模拟的 HAL 是 Python 数值积分，手工板的 HAL 是 ESP32 + SPI DMA + GPIO 外部中断。

---

## 2. 形态 1：纯 PC 模拟（¥0）

### 2.1 最小实现：C / Python 数值积分

AICU-SS 宪法的核心原语是 **Leaky Integrate-and-Fire（LIF）神经元模型**，它的数学定义就是 RC 电路：

```
dv/dt = (v_rest - v)/tau + I_input / C

当 v >= threshold → spike → v = reset_level
```

其中 τ = RC（膜电位时间常数），I_input = 输入电流（由传感器信号转来），C = 膜电容。

**Python 10 行实现**（等价于手工板上的 RC + LM358）：

```python
import numpy as np

class AICNeuron:
    def __init__(self, tau=0.01, threshold=1.0, reset_level=0.0, dt=0.0001):
        self.tau = tau           # RC 时间常数 (s)
        self.threshold = threshold
        self.reset_level = reset_level
        self.v = reset_level
        self.dt = dt
    
    def feed_input(self, current):   # 对应 aic_hal_feed_input()
        self.v += (current - self.v / self.tau) * self.dt
    
    def check_spike(self):            # 对应 aic_hal_check_spike()
        if self.v >= self.threshold:
            self.v = self.reset_level
            return True
        return False
    
    def read_membrane(self):          # 对应 aic_hal_read_membrane()
        return self.v
```

**这就是一个 SS 单元**。喂入一段模拟信号（比如心率模拟波形），超过 threshold 时 check_spike() 返回 True——和手工板上 RC 积分 + LM358 比较器的行为**在数学上完全等价**。

### 2.2 SS 级联：可调电阻网络的模拟

组织期（v0.5）的核心是"SS 单元级联 + 突触权重"。纯 PC 模拟里，这就是**用一个神经元的 spike 触发另一个神经元的输入电流**，突触权重就是触发的输入电流大小：

```python
class AICNetwork:
    def __init__(self, neurons, weights):
        self.neurons = neurons   # List[AICNeuron]
        self.weights = weights   # np.ndarray, weights[i][j] = 神经元 j → 神经元 i 的突触权重 (0–1)
    
    def step(self, inputs):
        spikes = [0.0] * len(self.neurons)
        for i, n in enumerate(self.neurons):
            n.feed_input(inputs[i])
            if n.check_spike():
                spikes[i] = 1.0
        
        # 把 spike 按权重广播给下游神经元
        currents = self.weights @ np.array(spikes)
        return spikes, currents
```

**这等价于手工板方案 C 的可调电阻网络**——weights 矩阵就是电阻阻值的倒数（电阻越小权重越大）。

### 2.3 PC 模拟能走多远

| 能验证 | 说明 |
|--------|------|
| ✅ 宪法 `aic_hal_*` 五函数接口的**全部行为语义** | PC HAL 和硬件 HAL 对上层暴露完全相同的行为 |
| ✅ RC 膜电位积分 → 阈值 → spike 的**确定性反射** | 心率 > 140 → 延迟 = τ = 10ms → spike 触发 |
| ✅ 环形缓冲区 + LFSR 磨损均衡 + 原子时间戳 | 纯软件，几 100 行 |
| ✅ SS 级联 + 突触权重 + fan-in/fan-out + 最小 SNN | 可调电阻网络的完整数字仿真 |
| ✅ 数百个 SS 单元 + sleep staging 原型 | Python numpy 向量化运行，μs 级 per-step |
| ⚠️ 数千个 SS 单元 | 需要 Brian2/NEST（见 2.4），或换 C/C++ + CUDA |

| 不能验证 | 为什么 | 替代 |
|----------|--------|------|
| ❌ 物理模拟电路的**制造公差** | 真实电阻有 ±5% 误差、比较器有 ±10mV 失调 | ARCANA 框架（见 2.4），显式注入 device mismatch |
| ❌ 硬件 DMA "零 CPU 干扰" | PC 里无法绕过 OS 调度 | 手工板形态 2 |
| ❌ 物理确定性延迟（< 1μs） | PC 模拟用浮点数，不是真实电路传播 | 手工板形态 2 |

### 2.4 类似方案生态（都可以借鉴或集成）

| 项目 | 类型 | 能做什么 | 与 AICU-SS 的关系 |
|------|------|----------|-------------------|
| **Brian2**（[briansimulator.org](https://briansimulator.org/)） | Python SNN 模拟器 | 完整 LIF/HH/自适应神经元模型、突触可塑性（STDP）、Python 语法定义任意网络；有 Web 版（无需安装） | **直接复用**——AICU-SS 的 `aic_hal_*` 本质就是 Brian2 的 LIF 神经元子集。PC HAL 可以直接包装 Brian2 |
| **SNS-Toolbox**（[PMC10295960](https://pmc.ncbi.nlm.nih.gov/articles/PMC10295960/)） | Python SNN → 机器人 | 能模拟 1000+ 神经元的合成神经系统，**直接对接 Cyber-Physical 系统**（可以把模拟 spike 转发给串口/DMA） | 组织期 SS 级联的现成参考 |
| **ARCANA**（[arXiv 2409.14918](https://arxiv.org/pdf/2409.14918v2.pdf)） | 混合信号神经形态模拟器 | **显式建模 analog/digital 神经形态电路**的 device mismatch（真实电阻公差、比较器失调、ReRAM 非线性）+ GPU 加速 | 用来**验证"制造公差对 SS 网络性能的影响"**——这是纯理想模型做不到的 |
| **Project Tarski**（[eoghancollins.com/projects/tarski](https://eoghancollins.com/projects/tarski/)） | 分立元件纯模拟 SNN | **这就是 AICU-SS 手工板的高级版**——19 个分立元件神经元 + 电流镜突触网络 + MNIST 分类 @ 7.4μJ/推理 | **最直接的硬件参考**；已作为 `aicu-ss-ref-tarski` 子仓 pin 固定 commit，其电流镜突触已沉淀为 `specs/aicu_synapse_interface.h` |
| **PySpice** | Python SPICE 绑定 | 能用 Python 跑 NGSpice（工业级模拟电路仿真器） | 验证 AICU-SS 的 RC 积分电路在真实 SPICE 仿真里的行为 |
| **EBRAINS BrainScaleS/SpiNNaker**（[ebrains.eu](https://ebrains.eu/data-tools-services/modelling-simulation/neuromorphic-computing)） | 大学提供的远程神经形态硬件 | BrainScaleS：模拟神经形态芯片（真实物理电路）；SpiNNaker：大规模数字 SNN 芯片 | 免费远程访问真实神经形态硬件做交叉验证 |

**关键结论**：纯 PC 模拟**足够完成 v0.1–v0.5 的所有数学和接口验证**——唯一需要手工板的场景是**证明"真实物理电路"能以 < 1μs 确定性延迟触发反射**。这是 README 里"物理确定性"这个定位的核心证据。

---

## 3. 形态 2：手工焊接板（¥42–¥118 / 板）

### 3.1 方案 A：基础反射板（¥42，v0.1 Demo）

| 元件 | 型号 | 数量 | 单价 | 用途 |
|------|------|------|------|------|
| 异步 SRAM | IS62WV51216（512KB × 16bit SPI） | 1 | ¥12 | DMA 直写环形缓冲区 |
| 主控 | ESP32 DevKit | 1 | ¥20 | SPI DMA + GPIO 外部中断 |
| 运算放大器 | LM358（8 通道 4 比较器） | 2 | ¥1.4 | RC 积分 → 阈值比较 → spike 数字脉冲 |
| 电阻电容 | 10kΩ × 16 + 10μF × 16 | 16+16 | ¥3 | RC 积分网络（τ = RC） |
| 超级电容 | 0.1F 5.5V | 1 | ¥3 | 掉电兜底（30s 内把 SRAM 数据搬 Flash） |
| 传感器 | 心率光模块 / 模拟传感器 | 1–8 | ¥3 | 模拟信号源 |

**单板总价：~¥42**

**电路原理（以心率传感器为例）**：

```
心率光模块 (analog 0–3.3V)
    │
    ├── 10kΩ 电阻 ──┐
    │               │
    │           10μF 电容 ── GND    ← RC 积分电路
    │               │
    │               ├── LM358 正输入 (+)
    │
LM358 负输入 (-) ── 1.5V 参考电压（阈值）
    │
LM358 输出 ── ESP32 GPIO ── 外部中断触发 SPI DMA 写入 SRAM
    │
ESP32 低功耗模式 + 超级电容 ── 掉电保护
```

**能演示**：心率 > 140 → RC 积分饱和 → LM358 输出翻高 → ESP32 GPIO 中断 → SPI DMA 直写 SRAM → **OS 无感知、CPU 零参与、延迟 < 10ms（RC）+ 1μs（GPIO 传播）** → SOS 继电器触发。

### 3.2 方案 B：持久化环形缓冲区（+ ¥11，v0.3 Demo）

在方案 A 基础上追加：

| 元件 | 型号 | 数量 | 单价 | 用途 |
|------|------|------|------|------|
| SPI NOR Flash | W25Q128（16MB，XIP 支持） | 1 | ¥8 | 真正的非易失环形缓冲区 |
| 硬件 RTC | ESP32 内部 RTC 或 DS1307 | 1 | ¥3 | 原子时间戳（硬件计数器，不受 CPU 抖动影响） |

**追加成本：¥11**（方案 B 总价 ¥53）

**环形缓冲区 + 磨损均衡算法**（30 行 C 核心）：

```c
// W25Q128：16MB = 4096 块 × 4KB
// 环形缓冲区：128 块 × 4KB = 512KB 有效环形区

#define NUM_BLOCKS    128
#define BLOCK_SIZE    4096

struct ring_buffer {
    uint32_t current_block;     // 当前写到第几块
    uint32_t write_offset;      // 块内偏移
    uint32_t block_seq[NUM_BLOCKS];  // LFSR 磨损均衡序列
    uint8_t  initialized;
};

// 初始化：生成 LFSR 序列（让每次从不同块开始写）
void ring_buffer_init(struct ring_buffer *rb) {
    uint32_t state = 0xACE1u;
    for (int i = 0; i < NUM_BLOCKS; i++) {
        uint32_t bit = ((state >> 0) ^ (state >> 3) ^ (state >> 5) ^ (state >> 7)) & 1u;
        state = (state >> 1) | (bit << 15);
        rb->block_seq[i] = state % NUM_BLOCKS;
    }
    rb->current_block = rb->block_seq[0];
    rb->write_offset = 0;
    rb->initialized = 1;
}

// 写入 11 字节事件（8B 时间戳 + 1B 通道 + 2B 电压值）
void ring_buffer_write(struct ring_buffer *rb, const uint8_t *event, uint8_t size) {
    uint32_t addr = rb->current_block * BLOCK_SIZE + rb->write_offset;
    spi_nor_write(addr, event, size);
    rb->write_offset += size;
    
    // 当前块写满了 → 换下一块（磨损均衡序列）
    if (rb->write_offset + size >= BLOCK_SIZE) {
        static int seq_idx = 1;
        rb->current_block = rb->block_seq[seq_idx++ % NUM_BLOCKS];
        spi_nor_erase_block(rb->current_block * BLOCK_SIZE);
        rb->write_offset = 0;
    }
}
```

**磨损寿命估算**：

- 128 块 × 10^6 次擦写 × 4KB = **512GB 数据才能让任意一个块磨损到寿命尽头**
- 假设边缘设备 1kHz spike 写入 → 每秒 11KB → 512GB / 11KB/s ≈ **48000000 秒 ≈ 1.5 年连续运行才到单块寿命**
- 实际上传感器 spike 频率远低于 1kHz → **寿命 > 10 年**

### 3.3 方案 C：SS 级联 + 突触权重（双板 ¥118，v0.7 Demo）

**成本**：2 × 方案 B（¥53 × 2 = ¥106）+ 可调电阻排（¥10）+ 板间 SPI（¥2）= **¥118 / 双板**

| 元件 | 型号 | 数量 | 用途 |
|------|------|------|------|
| 可调电阻排 | 8 × 50kΩ 电位器 | 2 排 | 突触权重（电阻越小权重越大） |
| 板间连线 | SPI + GPIO 跳帽 | — | spike 传递通路 |

**电路原理**：

```
[Board 1: 4 路 RC 积分 + LM358]
    │
    │ spike 输出 (数字脉冲)
    │
    ├── 可调电阻网络 (4 × 50kΩ)
    │     每个电阻阻值 = 突触权重的倒数
    │     50kΩ → 权重 0.0 (无连接)
    │     1kΩ  → 权重 0.02
    │     100Ω → 权重 0.5
    │     10Ω  → 权重 1.0 (强连接)
    │
    ├── [Board 2: RC 积分输入 + LM358]
              │
              │ 多个 spike 通过可调电阻注入同一个 RC 输入
              │ → RC 积分电压逐步爬升
              │ → 到达阈值 → Board 2 spike
              │
              │ 这就是 **生物神经元的 fan-in + fan-out + 突触权重**
```

**能演示**：训练网络——**手动调整可调电阻阻值**（相当于神经网络的梯度下降），让"加速度 spike 频率 > X 且声音 spike 频率 > Y → Board 2 spike → 继电器触发"。这是组织期 sleep staging 的最小原型。

---

## 4. 形态 3：混合板 + PC 协同（完整端到端 Demo）

手工板 + PC 上跑的上层应用（Python/Go/Node.js），通过一个简单的 SPI-UART 桥接：

```
手工板（硬件层）
    │
    │ SPI / UART / BLE（ESP32 原生支持）
    │
PC（应用层）
    │
    ├── 上位机 Python 脚本：实时显示 SS 单元膜电位曲线、spike raster plot
    ├── 环形缓冲区数据抓取：读取 Flash 里的事件流，用 matplotlib 画时间线
    ├── AICU-Ready 认证测试套件：加载硬件 HAL 动态库，跑标准刺激波形
    └── 上层应用 Demo：心率 > 140 → 网页弹窗 + BLE 推送手机 SOS
```

**这就能做 README 愿景里写的"运行标准应用程序，同时无缝调用边缘物理智能"**——Windows PC 上一个 Python 脚本读 Flash 环形缓冲区，发现心率 spike 频率 > 140 次/分钟就发短信。

---

## 5. 三种形态的共享接口层

所有形态都实现同一个 `aic_hal_*` 接口——这就是 AICU-SS 宪法的价值：

```c
// specs/aicu_neuron_interface.h — AICU-SS 宪法 v0.1
struct aic_neuron_cfg {
    float tau;          // RC 时间常数
    float threshold;    // 发放阈值
    float reset_level;  // 复位电平
    float dt;           // 积分步长 (s)，<= 0 时实现取默认值
};

void aic_hal_init(const struct aic_neuron_cfg *cfg);
void aic_hal_feed_input(float voltage);   // 喂入模拟信号 → 触发积分
int  aic_hal_check_spike(void);           // 超阈值 → spike
void aic_hal_reset(void);                 // 复位
float aic_hal_read_membrane(void);        // 观测膜电位
```

**三种形态的 HAL 实现**：

| 形态 | HAL 实现方式 | 代码量 |
|------|-------------|--------|
| PC 模拟（Python） | 数值积分 `v += (I - v/τ)·Δt` | 50 行 |
| PC 模拟（C） | Euler 积分 + 标准波形刺激 | 40 行 |
| 手工板（ESP32） | SPI DMA + GPIO 外部中断 + LM358 comparator 轮询 | 150 行 |

**关键优势**：PC HAL 是"完美模拟器"——可以注入任意波形、可以测 spike 精确时间延迟、可以跑 1000 个 SS 单元。但**硬件 HAL 才是 README 里"物理确定性"这个定位的证据**——硬件 HAL 的 `check_spike()` 是 LM358 比较器的真实电平翻转，不是数字阈值比较。

---

## 6. 路线图：三种形态如何支撑 AICU-SS 各阶段

| 战略阶段 | 交付形态 | 核心价值 | PMEM 依赖 |
|----------|----------|----------|-----------|
| **v0.1 宪法落地** | 形态 1（PC）+ 形态 2A（手工板） | 宪法接口 + "物理确定性反射"的第一个实物证据 | ❌ 无 |
| **v0.2 aicu-bus 协议** | 形态 2B（持久化） | 环形缓冲区 + 原子时间戳 + 磨损均衡完整跑通 | ❌ 无 |
| **v0.3 认证测试套件** | 形态 1（PC） | cert-suite 加载 PC HAL 动态库 → 自动跑标准刺激 → spike 对比 | ❌ 无 |
| **v0.4 Watchdog4heart-BT** | 形态 2B + 形态 3（混合） | 手工板 + PC 上层应用完整端到端 Demo | ❌ 无 |
| **v0.5 双阈值 + 特征层** | 形态 2B + 形态 1（PC） | 双阈值在 PC 上先验证 → 硬件 HAL 加法 | ❌ 无 |
| **v0.7 SS 级联验证** | 形态 2C（双板 + 可调电阻） | 组织期核心原理的最小硬件原型 | ❌ 无 |
| **v1.0 芯片厂商合作** | 形态 1（PC）+ 形态 2B/2C 参考 | 把我们已跑通的 aicu-bus 和 HAL 接口给厂商当参考 | ✅ **这里才需要 PMEM**（2027–2028 国产量产） |

**PMEM 真正需要的时间点是 v1.0**——这时候 2027–2028 量产的国产 PCM/RRAM 正好跟上。种子期 + 组织期早期（v0.1–v0.7）**完全不依赖 PMEM**。

---

## 7. 与战略路线图的对齐

| 战略路线图假设 | 被本方案削弱 | 说明 |
|----------------|-------------|------|
| aicu-bus 依赖 PMEM → v1.0 才能验证 | ✅ 削弱 | v0.3 手工板就能完整验证 aicu-bus 四个核心需求，接口就绪，PMEM 只是存储介质替换 |
| 组织期 SS 级联需要专用模拟神经形态芯片 | ✅ 削弱 | v0.7 双板 + 可调电阻就能验证 fan-in/fan-out/突触权重——这是组织期最核心的原理 |
| "硬件厂商不会在无付费激励下做 AICU-Ready" | ⚠️ 部分削弱 | ¥42 手工板 + Brian2 PC 模拟 = **任何人、任何学校实验室都能复现 AICU-Ready 原型**——免费的参考实现本身就是激励 |

---

## 8. 立即可以开始的事情

| 优先级 | 事项 | 预计产出 |
|--------|------|----------|
| P0 | 写 `tools/ss-sim/` PC 模拟器（Python，参考 2.1 的 10 行实现 + Brian2 集成） | v0.1 核心交付物之一，纯软件，今天就能启动 |
| P1 | 淘宝下单 ESP32 DevKit + LM358 + RC 元件 + SRAM + NOR Flash + 可调电阻排 | 总价 ~¥120（所有三种形态一次购齐），3–5 天到货 |
| P2 | 手工板焊接 + Arduino 主程序（参考 3.1 电路原理） | v0.1 "物理确定性反射"实物 Demo |
| P3 | 扩展形态 1 到 Brian2/NEST，注入 device mismatch（参考 2.4 ARCANA） | 验证制造公差对 SS 网络的影响 |
| P4 | 注册 Open Neuromorphic / Brian 社区账号，发帖子介绍 AICU-SS 标准和 ¥42 Demo | 种子期生态启动（对应战略层 v0.1 决策节点"48h ≥ 3 外部 fork"） |

---

Sources:
- Brian2: briansimulator.org + brian2.readthedocs.io
- Project Tarski: tarski.works（Eoghan Collins）
- SNS-Toolbox: PMC10295960, Biomimetics 2023
- ARCANA: arXiv 2409.14918
- EBRAINS BrainScaleS/SpiNNaker: ebrains.eu
- ESP32 SPI DMA: ESP-IDF 官方文档
- W25Q128 规格书: Winbond
- IS62WV51216 规格书: ISSI
