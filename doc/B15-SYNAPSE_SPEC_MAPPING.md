# 突触标准 ↔ Project Tarski 印证映射

`| EN: Synapse Standard ↔ Project Tarski Correspondence Mapping`

> 本文档说明 AICU-SS 宪法原语 `specs/aicu_synapse_interface.h`（可编程模拟突触）与
> Project Tarski 分立元件电流镜突触的对应关系。Tarski 为概念验证（PoC），下列映射为
> **设计层印证**，硬件 bench 实测需独立验证（见 `doc/B32-reference-tarski.md` 验证边界）。
>
> `| EN: This document maps AICU-SS's constitutional primitive specs/aicu_synapse_interface.h
> (programmable analog synapse) to Project Tarski's discrete current-mirror synapse.
> Tarski is a PoC; the mapping is design-level corroboration, pending independent bench verification.`

## 0. 背景

`| EN: Background`

AICU-SS 的"突触"抽象源自 Tarski 在板验证的物理原语：用 BJT 电流镜实现权重化的模拟
电流源，前神经元脉冲到来时按权重向后神经元膜电位积分器注入电流。其标志性洞见是
**"乘法退化为一个开关"**——在模拟电流镜突触里，权重乘法并不真的做模拟乘法，而是
按权重选通若干电流镜支路（开关），脉冲事件触发瞬时电流注入。

`| EN: AICU-SS's "synapse" abstraction derives from Tarski's board-validated primitive: a
weighted analog current source using BJT current mirrors, injecting current into the
postsynaptic membrane integrator on a presynaptic pulse. The key insight is "multiplication
degenerates to a switch" — weight multiplication is realized by gating current-mirror
branches, triggered by the pulse event.`

## 1. 字段级映射

`| EN: 1. Field-level Mapping`

| `specs/aicu_synapse_interface.h` | Tarski 电流镜突触 | 说明 |
|---|---|---|
| `int8_t weight` (范围 −7…+7) | 权重幅度 0…7 + 符号拓扑 | Tarski 幅度由 ×1/×2/×4 二进制加权覆盖 0…7；符号由 PNP/NPN 拓扑决定。本宪法用对称 `[-7,+7]` 同时表达幅度与符号。 |
| `float unit_current` | 电流镜基准电流 I_ref | 单权重单位对应的注入电流，由电流镜基准决定，是物理标定参数。 |
| `AIC_SYN_WEIGHT_MIN(-7)` / `MAX(+7)` | 电流镜支路数（×1/×2/×4 = 3 bit） | 幅度 0…7 正好由 3 条二进制加权支路覆盖；`weight=0` 等效开路。 |
| `aic_syn_hal_init(cfg)` | 移位寄存器锁存权重 | 把 `weight` 解码为 ×1/×2/×4 支路选通码并载入移位寄存器。 |
| `aic_syn_hal_fire()` | 前神经元脉冲事件 | 脉冲到来→按已锁存权重把 `weight×unit_current` 注入后神经元膜电位积分器（事件驱动，非连续）。 |
| `aic_syn_hal_get_weight()` | 读回移位寄存器 | 观测当前已编程权重。 |
| `aic_syn_hal_set_weight(w)` | 重写移位寄存器 | 在线重编程；按宪法约定需再次 `init` 重新锁存。 |

## 2. "乘法退化为开关"与 `fire()` 语义

`| EN: 2. "Multiplication degenerates to a switch" and fire() semantics`

Tarski 的物理实现中，突触权重乘法 = 按 `weight` 选通 0…3 条电流镜支路（×1、×2、×4）。
当 `weight=0`，所有支路断开（等效开路，无注入）；当 `weight>0`，对应支路在脉冲沿注入
正向电流；符号由 PNP/NPN 拓扑反转注入方向。

`| EN: In Tarski's physical implementation, synaptic weight multiplication = gating 0…3
current-mirror branches (×1, ×2, ×4) by weight. weight=0 → all branches open (no injection);
weight>0 → corresponding branches inject forward current on the pulse edge; sign inverts
injection direction via PNP/NPN topology.`

这直接印证了 `aic_syn_hal_fire()` 的事件语义：**突触不在静息时连续乘法，只在脉冲事件
触发一次权重化电流注入**。后神经元侧通过其膜电位累加器（即 `aic_hal_feed_input` /
`aic_hal_read_membrane` 所建模的 RC 积分器）吸收该电流。

`| EN: This directly corroborates aic_syn_hal_fire()'s event semantics: the synapse does
not multiply continuously at rest, it injects a weighted current once per pulse event.
The postsynaptic side absorbs it via its membrane integrator (the RC integrator modeled by
aic_hal_feed_input / aic_hal_read_membrane).`

## 3. 边界与待办

`| EN: 3. Boundaries & TODO`

- **未验证**：Tarski 端到端 MNIST 尚未板测，电流镜支路的工艺/温度漂移未在 bench 量化；
  上述映射基于其原理图与模拟器，需独立验证后方可写入认证集（见方向④）。
- **实现位置**：印证实现位于独立参考仓 `aicu-ss-ref-tarski/synapse_ref/`（经
  `.gitmodules` 固定 commit 引入），**不混入本宪法仓**。本仓库 `specs/` 仅定义接口契约。
- **后续**：落实 `tools/ss-sim` golden reference 与 cert-suite（方向②）时，应以
  Tarski-Emulator 的物理精确模型校验 `unit_current` 与权重解码。

## 4. 参考

`| EN: 4. References`

- `specs/aicu_synapse_interface.h` — 宪法原语（接口契约）
- `specs/aicu_neuron_interface.h` — 后神经元 LIF 膜电位原语（吸收突触电流的一侧）
- `doc/B32-reference-tarski.md` — Tarski 作者/经历/作用与验证边界
- 子仓 `aicu-ss-ref-tarski/`（Apache 2.0，ETM-Code / Eoghan Collins / Mateusz Brucki）
