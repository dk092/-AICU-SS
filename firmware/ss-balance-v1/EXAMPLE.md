# firmware/ss-balance-v1 — EXAMPLE / 非标准参考实现

> **本目录下所有文件均为 EXAMPLE（示例），不是 AICU-SS 宪法（specs/）的一部分。**
> AICU-Ready 认证只检查 `specs/` 下的接口契约，不检查本目录下的任何实现。

## 本目录是什么

本目录展示**如何基于 AICU-SS 宪法（specs/）构建一个具体的应用**——天平找钥匙（8 路异常检测）。它的作用是：

1. **具象化宪法**：把 `aicu_neuron_interface.h`（LIF 神经元 + RC 膜电位）和 `aicu_synapse_interface.h`（可编程模拟突触）两个原语，拼装成一个能实际跑的异常检测器
2. **验证宪法语义**：证明 specs/ 里的接口定义站得住、能被实现、能做出有用的东西
3. **给实现者起点**：硬件厂商/开发者可以参考这里的代码，实现自己平台上的 AICU-Ready HAL

## 本目录不是什么

- ❌ **不是标准**：本目录下的任何接口（如 `bal_*`、`aic_lif_state`、`aic_syn_state`）都不进 specs/，**不要求** AICU-Ready 认证的厂商实现
- ❌ **不是参考设计**：Arduino `.ino` 和 ESP-IDF 条件编译都只是**软件模拟**，不代表真实硬件 RC + LM358 + SPI DMA 的最佳实践
- ❌ **不是 Tarski 代码**：本目录的突触/神经元实现是简化版，真实电流镜突触/硬件精确模拟器在 `aicu-ss-ref-tarski/` 独立参考仓

## 文件说明

| 文件 | 作用 |
|------|------|
| `aicu_bal.c` / `aicu_bal.h` | 天平应用接口（应用层，基于宪法之上） |
| `aicu_bal.ino` | Arduino 主程序（setup + loop），也可在 ESP-IDF 编译（条件编译自动选择） |
| `neuron_lif.c` / `neuron_lif.h` | LIF 神经元软件实现（满足 `aic_hal_*` 五函数契约） |
| `synapse_mock.c` / `synapse_mock.h` | 可编程突触软件实现（满足 `aic_syn_hal_*` 四函数契约） |

## 与 specs/ 的边界

```
specs/                     宪法（强制，AICU-Ready 必须实现）
├── aicu_neuron_interface.h   ← neuron_lif.c 实现这里声明的 aic_hal_*
└── aicu_synapse_interface.h  ← synapse_mock.c 实现这里声明的 aic_syn_hal_*

firmware/ss-balance-v1/    EXAMPLE（非强制，参考用）
└── aicu_bal.c/h/ino          ← 应用层：组装 neuron_lif + synapse_mock 做异常检测
```

## 许可证

与 AICU-SS 主仓一致：Apache License 2.0。
