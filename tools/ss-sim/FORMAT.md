# 消费接口格式定义（v0.2）

> 本文件定义 AICU-SS 生态内部的"网络产物"标准格式，供 `tools/ss-sim`、`tools/cert-suite`、`firmware/*` 等工具消费。
> Project Tarski 或其他第三方实现如果愿意可以输出这些格式（但我们不强求）；AICU-SS 实现者只要能读/写这里定义的格式，就自动融入整个生态。

---

## 1. 概述

AICU-SS 的"宪法级原语"只有两个：**神经元**（膜电位 LIF）和 **突触**（权重化电流镜）。任何一个可运行的 AICU-SS 网络都可以被拆成以下三类产物：

| 产物 | 格式 | 说明 |
|------|------|------|
| 权重/拓扑 | JSON（本文件 §2） | 定义多少神经元、每个神经元的宪法配置（τ/threshold/reset）、哪些突触连接哪些神经元、权重多大 |
| Spike Raster | CSV（本文件 §3） | 一段时间内的发放时间戳序列——是 cert-suite 的"标准刺激/响应"交换格式 |
| 环形缓冲区事件 | 二进制（本文件 §4） | aicu-bus 协议层在 NOR Flash 上的真实落盘格式，PC 模拟器用内存镜像 |

三个格式互相独立：权重 JSON 描述"静态网络"，Spike CSV 描述"动态响应"，环形缓冲区描述"量产设备内部落盘"。

---

## 2. 权重文件格式（JSON）

### 2.1 Schema

顶层结构：

```json
{
  "version": "0.2",
  "aicu_cfg": [
    { "id": 0, "tau": 0.01, "threshold": 2.0, "reset_level": 0.0 }
  ],
  "neurons": [
    { "id": 0, "label": "channel_0" }
  ],
  "synapses": [
    { "id": 0, "pre": 0, "post": 1, "weight": 3, "unit_current": 100.0 }
  ]
}
```

字段说明：

| 字段 | 类型 | 必填 | 说明 |
|------|------|------|------|
| `version` | string | 是 | 固定 `"0.2"` |
| `aicu_cfg` | array | 是 | 每个神经元的宪法配置（可多个，与 `neurons` 一一对应） |
| `neurons` | array | 是 | 神经元列表；`id` 是唯一整数 ID，`label` 可选（调试用） |
| `synapses` | array | 是 | 突触连接列表；`pre`/`post` 是两端神经元的 `id` |

`aicu_cfg` 元素：

| 字段 | 类型 | 说明 |
|------|------|------|
| `id` | int | 与 `neurons` 对应 |
| `tau` | float | 膜电位时间常数 (s)，由硬件 RC 决定 |
| `threshold` | float | 发放阈值 (V) |
| `reset_level` | float | 发放后复位电平 (V) |

`synapses` 元素：

| 字段 | 类型 | 说明 |
|------|------|------|
| `id` | int | 突触唯一 ID |
| `pre` | int | 前神经元 `id` |
| `post` | int | 后神经元 `id` |
| `weight` | int | 权重 ∈ **[-7, +7]**（超出会被 loader 钳制） |
| `unit_current` | float | 单位权重对应的注入电流 (A)。仿真器电流标度由神经元输入路径确立（外部驱动 v V → I = v/tau A，如 2.8 V @ τ=0.01 s → 280 A），推荐取 **100.0**：单个突触事件 ≈ 0.1 V/步的膜电位 kicks，与外部驱动同量级；过小（如 0.001）的突触电流对膜电位无可见影响 |

### 2.2 示例：ss-balance-v1 8 路天平

8 个神经元，每个通道一个神经元 + 自连接（weight=+1 直通）：

```json
{
  "version": "0.2",
  "aicu_cfg": [
    { "id": 0, "tau": 0.01, "threshold": 2.0, "reset_level": 0.0 },
    { "id": 1, "tau": 0.01, "threshold": 2.0, "reset_level": 0.0 },
    { "id": 2, "tau": 0.01, "threshold": 2.0, "reset_level": 0.0 },
    { "id": 3, "tau": 0.01, "threshold": 2.0, "reset_level": 0.0 },
    { "id": 4, "tau": 0.01, "threshold": 2.0, "reset_level": 0.0 },
    { "id": 5, "tau": 0.01, "threshold": 2.0, "reset_level": 0.0 },
    { "id": 6, "tau": 0.01, "threshold": 2.0, "reset_level": 0.0 },
    { "id": 7, "tau": 0.01, "threshold": 2.0, "reset_level": 0.0 }
  ],
  "neurons": [
    { "id": 0, "label": "channel_0" },
    { "id": 1, "label": "channel_1" },
    { "id": 2, "label": "channel_2" },
    { "id": 3, "label": "channel_3" },
    { "id": 4, "label": "channel_4" },
    { "id": 5, "label": "channel_5" },
    { "id": 6, "label": "channel_6" },
    { "id": 7, "label": "channel_7" }
  ],
  "synapses": [
    { "id": 0, "pre": 0, "post": 0, "weight": 1, "unit_current": 100.0 },
    { "id": 1, "pre": 1, "post": 1, "weight": 1, "unit_current": 100.0 },
    { "id": 2, "pre": 2, "post": 2, "weight": 1, "unit_current": 100.0 },
    { "id": 3, "pre": 3, "post": 3, "weight": 1, "unit_current": 100.0 },
    { "id": 4, "pre": 4, "post": 4, "weight": 1, "unit_current": 100.0 },
    { "id": 5, "pre": 5, "post": 5, "weight": 1, "unit_current": 100.0 },
    { "id": 6, "pre": 6, "post": 6, "weight": 1, "unit_current": 100.0 },
    { "id": 7, "pre": 7, "post": 7, "weight": 1, "unit_current": 100.0 }
  ]
}
```

### 2.3 校验规则

Loader（`tools/ss-sim/net_load.c`）会硬性校验：

1. `weight` ∈ **[-7, +7]**；超出则钳制并打印警告（不返回错误）
2. 每个 `synapse.pre` / `synapse.post` 必须在 `neurons` 列表中存在；否则返回 `-1`
3. 每个 `tau` **> 0**；否则返回 `-1`
4. `aicu_cfg`、`neurons`、`synapses` 三个数组非空；空数组合法（零神经元的"空网络"在测试里有用）
5. 顶层 `version` 必须能被 loader 识别

---

## 3. Spike Raster 格式（CSV）

### 3.1 规范

- 编码：UTF-8，无 BOM
- 分隔符：英文逗号 `,`
- 第一行表头（**必须有**）：`timestamp_s,neuron_id,spike`
- 后续每行一条 spike 事件

| 列 | 类型 | 说明 |
|----|------|------|
| `timestamp_s` | float | spike 发生时刻（秒，仿真内时间轴） |
| `neuron_id` | int | 发放的神经元 ID（与权重 JSON 的 `neurons[].id` 对应） |
| `spike` | int | spike 标记；固定 `1`（为未来扩展保留 `0` 表示"检测但未发放"的可能性） |

### 3.2 示例

60 秒、150 bpm、单通道的 spike 序列前几行：

```csv
timestamp_s,neuron_id,spike
0.400,0,1
0.800,0,1
1.200,0,1
1.600,0,1
...
```

### 3.3 消费方约定

- **cert-suite**：用这个格式作为"标准刺激 → 预期响应"的对比基准
- **ss-sim main.c**：`--duration` 跑完后输出到 stdout 或 `--raster out.csv` 指定文件
- **firmware/***：设备落盘的 aicu-bus 事件可以离线转成这个格式供分析

---

## 4. 环形缓冲区事件格式（二进制）

与 `tools/ss-sim/ss_ringbuf.c` 的 `ss_ring_event` 一致，供 aicu-bus 协议层落盘使用。

### 4.1 C 结构（无 padding）

```c
// 12 字节，自然对齐
typedef struct {
    uint32_t timestamp_ms;   // 时间戳（ms）
    uint16_t voltage_mv;     // spike 时膜电位（mV，0~3300 对应 0.0~3.3V）
    uint8_t  channel_id;     // 触发通道（0~7）
    uint8_t  reserved[5];    // 预留 / flags（供扩展用）
} ss_ring_event;

// 编译期断言（实现者应加）：
// _Static_assert(sizeof(ss_ring_event) == 12, "ss_ring_event must be 12 bytes");
```

> **注意**：本仓库历史上曾出现过 `timestamp_ns`、`voltage_mv` 在 `channel_id` 之后的排列，v0.2 明确上面的顺序。如升级需做版本检测。

### 4.2 与 Spike Raster 的转换

离线分析时，可以把环形缓冲区文件逐条转成 Spike Raster CSV：

```
timestamp_s = timestamp_ms / 1000.0
neuron_id   = channel_id
spike       = 1
```

---

## 5. 版本兼容（v0.1 → v0.2）

| 项目 | v0.1 | v0.2 | 升级说明 |
|------|------|------|---------|
| 权重 JSON `version` | （无该字段） | `"0.2"` | Loader 需兼容无 version 字段（视为 v0.1） |
| `aicu_cfg` | 无 | 有 | 新增：每个神经元可以有独立的 τ/threshold/reset |
| `synapses.unit_current` | 无（固定 1.0） | 有 | 新增：允许每个突触有不同的单位电流 |
| 环形缓冲区 `reserved[5]` | 无（4 B） | 有（5 B，对齐 12 B） | v0.1 事件 11 B，v0.2 事件 12 B |

向后兼容：v0.2 loader 应能读 v0.1 文件（缺少 `aicu_cfg` 时使用 JSON 顶层的全局默认配置；缺少 `unit_current` 时默认为 `1.0`）。
