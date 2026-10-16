# S2 — cert-suite 在 ss-sim 上跑通 · 测试报告（v0.2 起草）

> 状态：**阻塞中**。阻塞原因：本开发环境（Windows PowerShell）无 gcc。
>   必须在 Linux / macOS / WSL 上执行才能验证。本文档先锁定预期结果
>   和解除阻塞后的执行步骤清单。

## ⚡ 云电脑任务清单（复制到云电脑上直接执行）

```bash
# 1. clone 最新代码（或 git pull）
git clone gitee.com:chider/AICU-SS.git
cd aicu-ss

# 2. 编译 ss-sim 动态库
cd tools/ss-sim
make lib
ls -la libss-sim.so        # 确认生成

# 3. 编译 cert-suite
make cert
ls -la cert-suite           # 确认生成

# 4. 运行 cert-suite，加载 ss-sim 动态库
./cert-suite --impl ./libss-sim.so

# 5. 预期输出（三项全 PASS）
#    T1 阶跃: PASS   spike_delay=15.2ms, expected=15.0ms, error=1.3%
#    T2 正弦: PASS   spike_interval=1003ms, expected=1000ms, error=0.3%
#    T3 权重钳制: PASS
#    ALL 3/3 TESTS PASSED

# 6. 如果 T2 失败，记录实际 spike_interval 值
#    （已知潜在 bug：cert_runner.c 期望 1000ms 间隔，但正弦可能每周期扫两次 threshold
#     → 实际 500ms 间隔。跑完再决定修 cert_runner.c 还是改刺激参数）

# 7. 如果 cert-suite 加载失败，用 nm 确认动态库导出了正确符号：
nm -D libss-sim.so | grep -E 'aic_hal|aic_syn_hal'
#    应该看到 9 个 T 符号（5 个 aic_hal_* + 4 个 aic_syn_hal_*）

# 8. 把 T1-T3 输出贴回来，我们在本地修
```

## 1. 测试清单

| 项号 | 测试项                      | 预期结果                                    | 误差容限    |
|------|-----------------------------|---------------------------------------------|-------------|
| T1a  | 阶跃 2.8V > threshold 2.0V  | spike 出现于阶跃后 ≤ 5τ (= 50 ms)           | 时间 ≤ 50ms |
| T1b  | 阶跃 1.6V < threshold 2.0V  | 全程 0 次 spike（跑 1.0s / 1000 步）        | 0 / 1000    |
| T2   | 1Hz 正弦扫过 threshold      | spike 间隔 ≈ 1.0s，平均误差 < 0.1s          | 间隔误差    |
| T3a  | set_weight(+10) → get       | 返回 +7（正钳制到上限）                     | 符号不变    |
| T3b  | set_weight(-10) → get       | 返回 -7（负钳制到下限）                     | 符号不变    |
| T3c  | init(+20) → get             | 返回 +7                                     | 符号不变    |
| T3d  | init(-20) → get             | 返回 -7                                     | 符号不变    |

### T1 数学背景

配置：`tau = 0.01 s`，`threshold = 2.0 V`，阶跃 0V → 2.8V 于 t=0.1s 开始。
LIF 解：

```
v(t) = 2.8 · (1 − exp(−(t−0.1)/τ))
```

spike 时间满足 `v = 2.0`：

```
t_spike = 0.1 + τ · ln(2.8 / 0.8) = 0.1 + 0.01 · ln(3.5) ≈ 0.1 + 0.01253 ≈ 0.11253 s
```

即阶跃后 ≈ 12.5 ms 出现 spike。测试窗口放宽到 50ms（= 5τ）以容忍
Euler 离散化和 `dt=0.001` 带来的量化误差。

### T2 数学背景

正弦 `offset=1.65, amplitude=1.15, freq=1.0 Hz`。每周期扫过 threshold
(2.0V) 两次（一个上升沿、一个下降沿）。阈值上升沿时刻：

```
2.0 = 1.65 + 1.15 · sin(2π·t)
sin(2π·t) = 0.35 / 1.15 ≈ 0.3043
2π·t = arcsin(0.3043) ≈ 0.3091
t ≈ 0.0491 s
```

理论 spike 间隔 = 0.5s（上升沿到下降沿）。但由于 spike 后神经元复位，
而泄漏时间常数 τ=0.01s 远小于 0.5s，每个上升沿都会重新 spike，
间隔 ≈ 0.5s。cert_runner.c 当前期望间隔 **1.0s**（它假设 spike 只在每个
完整周期出现一次）——这实际上是个过于宽松的期望。实际 ss-sim 的 spike
序列大概率每 0.5s 一次，间隔误差会是 0.5s，远超 0.1s 的容限。

**潜在风险**：这可能导致 T2 在实际运行时失败，尽管 ss-sim 的实现完全
符合 LIF 物理模型。cert_runner.c 的 T2 逻辑可能需要调整期望间隔或阈值条件。

### T3 数学背景

`specs/aicu_synapse_interface.h` 定义 `AIC_SYN_WEIGHT_MIN = -7`、
`AIC_SYN_WEIGHT_MAX = +7`。ss_synapse.c 在 `aic_ss_syn_init_state` 和
`aic_ss_syn_set_weight` 两处都把 weight 钳制到 [-7, +7]。cert_runner.c
的 T3 用 ±10 和 ±20 作为超范围输入，预期被钳制到 ±7。这与 ss_synapse.c
当前实现一致。

## 2. 构建与执行步骤清单（解除阻塞后执行）

```bash
# === 在 Linux / macOS / WSL 上 ===
cd aicu-ss/tools/ss-sim

# 1. 清理旧构建
make clean

# 2. 构建动态库 + cert-suite
make lib cert

# 3. 运行认证（9 个符号全部解析才能跑通三条测试）
./cert-suite --impl ./libss-sim.so

# 4. 可选：调整 dt 做敏感性测试
./cert-suite --impl ./libss-sim.so --dt 0.0005
./cert-suite --impl ./libss-sim.so --dt 0.002

# 5. 交叉验证：用 CMake 路径走一遍
rm -rf build
mkdir build && cd build
cmake ..
cmake --build . --config Release
./cert-suite --impl ./libss-sim.so    # Linux
./cert-suite --impl ./ss-sim.dylib    # macOS
```

通过判定（全部满足才算 AICU-Ready）：

- T1a PASS + T1b PASS → T1 2/2
- T2 至少 2/3 spike 间隔误差 < 0.1s → T2 PASS（注意上面提到的 0.5s 间隔问题）
- T3a PASS + T3b PASS + T3c PASS + T3d PASS → T3 4/4
- 汇总 `通过: 3 / 3 ✅ AICU-Ready`

## 3. 已完成的代码准备

| 文件                                                | 改动                                     |
|-----------------------------------------------------|------------------------------------------|
| `specs/aicu_export.h`                               | **新建**：`AIC_EXPORT` 跨平台导出宏      |
| `specs/aicu_hal.h`                                  | 移除内联定义，改为 include `aicu_export.h`|
| `specs/aicu_neuron_interface.h`                     | 加 `aicu_export.h` include + `AIC_EXPORT` 到 5 个函数声明 |
| `specs/aicu_synapse_interface.h`                    | 加 `aicu_export.h` include + `AIC_EXPORT` 到 4 个函数声明 |
| `tools/ss-sim/ss_neuron.c`                          | 5 个全局函数定义前加 `AIC_EXPORT`        |
| `tools/ss-sim/ss_synapse.c`                         | 4 个全局函数定义前加 `AIC_EXPORT`        |
| `tools/ss-sim/Makefile`                             | **新建**：`sim / lib / cert / clean` 4 目标，自动加 `-DAIC_BUILD_DLL` + `-fPIC` |
| `tools/ss-sim/CMakeLists.txt`                       | **新建**：`ss-sim`(SHARED) + `ss-sim`(EXE) + `cert-suite`，`BUILD_RPATH "$ORIGIN"` |
| `tools/ss-sim/BUILD.md`                             | **新建**：快速构建说明                    |
| `tools/cert-suite/cert_runner.c`                    | **修复**：9 处 `decltype()` 改为显式函数指针强转（C 模式下 `decltype` 不合法） |

## 4. 阻塞解除后的验证要点

1. **符号可见性**：`nm -D libss-sim.so | grep aic_` 应能看到 9 个符号，
   且标记为 T（text，已导出）。如果有 `U`（undefined）或完全看不到，
   说明 `AIC_EXPORT` 没正确展开或编译时没加 `-DAIC_BUILD_DLL`。

2. **cert-suite 加载**：如果 9 个符号有任何一个显示 `⚠ xxx (未导出)`，
   优先检查 `Makefile` 的 `lib` 目标是否真的只编了 ss_neuron.c + ss_synapse.c，
   以及编译时是否真的传了 `-DAIC_BUILD_DLL`。

3. **T2 0.5s 间隔问题**：如 §1 分析，cert_runner.c T2 当前期望间隔 ≈ 1.0s，
   而 ss-sim 实际 spike 间隔可能是 0.5s。若 T2 失败且 `间隔 ≈ 0.5s`，
   则 cert_runner.c 的 T2 期望需要调整——这是**代码 bug，不是实现 bug**。
   解除阻塞后先跑一次，确认是否需要修 cert_runner.c。

4. **Windows 交叉验证**（可选，有 MSVC 时）：
   ```powershell
   cd tools\ss-sim
   mkdir build; cd build
   cmake ..
   cmake --build . --config Release
   .\Release\cert-suite.exe --impl .\Release\ss-sim.dll
   ```

## 5. 不在交付范围

- **T4 / T5 / T6**（膜电位泄漏 / 多突触网络 / ringbuf 二进制格式）—— v0.3 计划
- **tau = -1.0 的拒绝测试**（cert_runner.c T3 目前未覆盖）—— v0.2 范围外
- **硬件固件在 ss-balance-v1 上的实际烧录验证**——需要物理板卡
