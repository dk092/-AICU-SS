# ss-sim 快速构建说明

ss-sim 是 AICU-SS 宪法 v0.1 的 PC 模拟器，实现了 `specs/aicu_*_interface.h`
声明的全部 9 个 HAL 函数。它既可以作为独立程序运行网络模拟，也可以作为
动态库被 `cert-suite` 动态加载做 AICU-Ready 认证测试。

## 两种构建方式

### 方式 A：Makefile（Linux / macOS / WSL）

依赖：gcc / clang + GNU make。

```bash
cd tools/ss-sim

# 构建全部
make all

# 分别构建
make sim   # → 主程序 ss-sim
make lib   # → 动态库 libss-sim.so
make cert  # → cert-suite 认证测试程序（动态加载 libss-sim.so）

make clean
```

### 方式 B：CMake（Windows / Linux / macOS）

依赖：CMake 3.15+。

```bash
cd tools/ss-sim
mkdir build && cd build
cmake ..
cmake --build . --config Release
```

Windows MSVC 下产物位置（以 CMake 默认输出为准，一般在 `build/Release/`）：

| 产物            | 说明                                                  |
|-----------------|-------------------------------------------------------|
| `ss-sim.exe`    | 主程序（应用层，运行时加载同目录 `ss-sim.dll`）       |
| `ss-sim.dll`    | HAL 动态库（9 个 `aic_hal_*` + `aic_syn_hal_*`）      |
| `cert-suite.exe`| 认证测试程序（运行时动态加载 `ss-sim.dll`）           |

Linux / macOS 下产物位置（cmake 默认直接在 build/ 目录）：

| 产物             | 说明                                                   |
|------------------|--------------------------------------------------------|
| `ss-sim`         | 主程序                                                 |
| `libss-sim.so`   | HAL 动态库                                             |
| `cert-suite`     | 认证测试程序                                           |

## cert-suite 运行示例

```bash
# Linux / macOS / WSL
cd tools/ss-sim
make lib cert
./cert-suite --impl ./libss-sim.so

# Windows（PowerShell，假设 cmake 构建输出在 build\Release）
cd tools\ss-sim\build\Release
.\cert-suite.exe --impl .\ss-sim.dll
```

预期输出（9 个符号全部解析，T1/T2/T3 全 PASS）：

```
===== AICU-Ready Cert Suite v0.2 =====
加载被测实现: ./libss-sim.so
    ✅ aic_hal_init
    ✅ aic_hal_feed_input
    ✅ aic_hal_check_spike
    ✅ aic_hal_reset
    ✅ aic_hal_read_membrane
    ✅ aic_syn_hal_init
    ✅ aic_syn_hal_fire
    ✅ aic_syn_hal_get_weight
    ✅ aic_syn_hal_set_weight
  共 9 / 9 个符号已解析

--- T1 Threshold 行为验证 ---
[PASS] ...
  → T1 PASS (2/2)

--- T2 正弦刺激延迟验证 ---
  → T2 PASS (3/3)

--- T3 权重钳制验证 ---
  → T3 PASS (4/4)

===== 汇总 =====
通过: 3 / 3  ✅ AICU-Ready
```

## 动态库导出机制

- 头文件：`specs/aicu_export.h` 提供 `AIC_EXPORT` 宏，按构建形态三选一（C10，2026-10-18）：
  - Windows MSVC + `-DAIC_BUILD_DLL`：`__declspec(dllexport)`（构建 DLL）
  - Windows 静态构建 + `-DAIC_STATIC`：宏为空（不出不进，exe / 静态库 / 裸机）
  - Windows MSVC + 两者都不定义：`__declspec(dllimport)`（作为 DLL 消费者）
  - Linux / macOS：`__attribute__((visibility("default")))`
- `ss_neuron.c` / `ss_synapse.c` 在编译动态库时加 `-DAIC_BUILD_DLL`，
  让 9 个全局函数被正确导出。
- 静态可执行目标（`sim` / `run_tests`）加 `-DAIC_STATIC`。C10 前静态目标补的是
  `-DAIC_BUILD_DLL`（dllexport 语义错位补丁，仍有效但不再使用）；mingw 三态
  交叉验证见 `doc/AICU-SS-C10静态出口修宪案-2026-10-18.md` §3.2。
- CMake 额外兜底 `C_VISIBILITY_PRESET default`，避免隐式符号隐藏。

## 动态库只包含 HAL 实现

`ss-sim` 动态库**只**编译 `ss_neuron.c` + `ss_synapse.c`。
`main.c` / `net_load.c` / `ss_ringbuf.c` 是应用层，编译进独立的 `ss-sim`
可执行文件，**不**在动态库里。这样任何想验证自己实现的 HAL 厂商，
都只需要提供一份实现相同 9 个符号的 `.so/.dll`，就可以直接喂给
`cert-suite` 跑通 AICU-Ready 认证。
