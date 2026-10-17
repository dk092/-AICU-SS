# S7 多神经元 fanin 6 bug 链：理论追赶代码的完整序列

**commit**：`36b0a05` → `d7c3180`（修复 6 个 bug，S7 验收通过）
**锚点**：数学模型 §3.3 fanin 一阶低通 / `ss_net.c:117-178`

---

## 1. 背景

S7 是多神经元 SNN 网络引擎——在单神经元 v0.1 宪法之上叠加 fan-in/fan-out。目标：4→2→1 三层节点网络，前层 spike 向后层 fanin 槽注入，后层在 fanin 累积后触发自身 spike。

**第一次写代码的想法**：fanin 就是"多突触后电流相加"。写 `fanin[i] += w·fire_count[j]`，搞定。

**结果**：全部 7 个神经元都产生 spike 了，但时序完全错误——每个神经元几乎在同一时刻 spike，完全没有层级感。

---

## 2. Bug 链（按发现顺序）

### Bug 1：fanin 不衰减

**症状**：fanin 槽只增不减，运行几步后 fanin 值超过任何合理范围。

**原因**：第一次写只写了 fanin 注入（`+=`），没写 fanin 衰减（`*=`）。

**修正**（`ss_net.c:162-163`）：每步末尾加
```c
float decay = 1.0f - dt_s / tau;
fanin[i] *= decay;
```

### Bug 2：衰减-注入时序反了

**症状**：fanin 衰减数值对，但比理论值小 1 步。

**原因**：先 fanin *= decay，后 fanin += w·I_unit·fire[j]——这意味着 spike 的注入先衰减了 1 步才被用到。但正确时序是**先衰减 fanin（上一步的残留）、后注入新 spike（本步刚产生的）**。

等等，这就是 `ss_net.c:157-178` 的正确顺序啊？为什么数值差 1 步？

**实际原因**：fanin 衰减和神经元积分是在**同一个 step 循环里**做的，不是两个分离的阶段。我最初把 fanin 衰减放在神经元积分**之前**，导致神经元吃到的是"刚被衰减过的旧 fanin"，而不是"被上一步 spike 注入后还没衰减的 fanin"。

**修正**（`ss_net.c` 重构为 step 循环 + 末尾衰减注入分离阶段）：
```
step:
  ① 每个神经元跑积分 + spike 捕获 → fire_count[]
  ② 记录 fire_log
  ③ fanin 槽整体衰减
  ④ fanin 槽累加本步 fire_count 的注入
```

### Bug 3：fanin 量纲错了（最严重）

**症状**：修完 Bug 1/2 后 fanin 数值看起来合理了（不再爆炸也不太小），但神经元的膜电位完全不响应 fanin——外部输入能触发 spike，fanin 死活不行。

**原因**：`ss_net.c:89` 里我写了
```c
float i_in = input_voltage[i] / tau + (fanin ? fanin[i] : 0.0f);
```
左边 `i_in` 是**电流标度**（V/s，§1.1-2 的电压/τ 标度约定），右边 `fanin[i]` 是**电压标度**（我把 fanin 当成外部输入电压累加了）。标度不一致！

外部 2.8V → 2.8/0.01 = 280（电流标度）
内部 fanin = 700（电压标度）→ 和 280 加在一起变成 980 → 不对

**修正**：fanin 应该直接用和 `w·I_unit` 一致的标度单位（不是电压），因为它最终进入的是**膜电位积分器的 i_in 项**。所以 fanin 槽里存的就是 **w × I_unit 的累积和**，标度单位和外部的 voltage/τ 一致（都是 V/s，或说 "标度单位"）。

修正后的公式（`ss_net.c:89`，§3.3 正确形式）：
```c
float i_in = input_voltage[i] / tau + (fanin ? fanin[i] : 0.0f);
// fanin[i] 就是 w·I_unit 的累积和，标度和 voltage/τ 一致
```

### Bug 4：spike 传递的因果性

**症状**：某个神经元在 step N spike，它的后神经元在 step N **也** spike（同一步）——这违反因果性，因为 step N 的积分发生在 step N 的 spike 捕获**之前**。

**原因**：fanin 衰减和注入的分离阶段放在了每个神经元的积分循环**内部**，导致早期神经元的 spike 立即被后期神经元看到。

**修正**：fanin 衰减和注入必须放在**全部神经元积分完成之后**——即"先跑完所有神经元这一步，统一收集 fire_count，再把 fire_count 汇入 fanin，下一个 step 才能被后神经元看到"。这就是现在 `ss_net_run` 的结构：step 循环里先全部神经元跑，最后统一 fanin 阶段。

### Bug 5：单 TU 编译符号重复

**症状**：`#include ss_neuron.c` 和 `#include ss_synapse.c` 编入 `ss_net.c` 时，`aic_hal_*` 全局符号重复定义（因为 ss_neuron.c 和 ss_synapse.c 都带了全局 HAL 实现）。

**原因**：`ss_net.c` 需要的是 `aic_ss_neuron_state` 等 static 多实例接口，不是全局 HAL。但 ss_neuron.c/ss_synapse.c 被完整 include 后全局符号跟着进来了。

**修正**：加 include guard `#ifndef SS_NEURON_C`，让 ss_net.c 能 include ss_neuron.c 拿到 static 接口但跳过 HAL 全局实现段。同时声明 ss_net.c **不能编进 libss-sim.so**（会和 HAL 全局符号冲突），只能编进 ss-sim 主程序。

### Bug 6：JSON 权重加载解析失败

**症状**：加载 net.json 后某些神经元 weight 为 0（本该有 weight）。

**原因**：JSON 解析器在对象耗尽时没有正确消费闭合括号 `}`，导致后续元素解析失败（对象解析器把下一个对象的 `{` 当成了当前对象的"属性名"）。

**修正**：JSON 解析器在检测到对象耗尽时主动消费一个 `}`，然后把解析位置推进到下一个元素的起始位置。

---

## 3. 这条 bug 链告诉我们什么

| Bug | 对应的知识 | 学到的时候 |
|-----|----------|-----------|
| 1：fanin 不衰减 | 一阶低通滤波器的存在 | 代码跑起来但结果怪 → 去查 fanin 方程 → 发现我写漏了衰减项 |
| 2：时序反了 | 时间步序的因果性约束 | fanin 数值差 1 步 → 加 `printf` 看每步的 fanin 值 → 发现是循环顺序问题 |
| 3：量纲错了 | 电流标度约定 §1.1-2 | fanin 对膜电位没影响 → 翻回数学模型 §3.3 → 发现 fanin 应该是"和 w·I_unit 同标度"的累积，不是电压累加 |
| 4：同一步 spike 传递 | 混合动态系统事件捕获规则 | 因果性 violation → 回忆混合系统论文里的"事件在时间步末尾捕获"的惯例 → 重构循环结构 |
| 5：符号重复 | C/C++ 单 TU 编译技巧 | 链接错误 → 加 include guard |
| 6：JSON 括号 | 纯实现 bug | 加 printf 逐步排查 |

**核心洞察**：Bug 1-4 都是"我以为 fanin 是什么"到"fanin 实际上是什么"的学习曲线——**fanin 不是计数器，是一阶低通的冲激响应叠加**。第一次写它是在没有这条理论的情况下靠直觉写的，直觉恰好撞上了"把 fanin 当计数器"的错误方向。
