# ss-sim 快速构建说明

ss-sim 是 AICU-SS 宪法的 PC 模拟器，实现了 `specs/aicu_*_interface.h`
声明的全部 9 个 HAL 函数 + `specs/aicu_neuron_net.h` 的 `aic_net_*`
网络契约符号（缺口 B 导出重构，2026-10-18）。它既可以作为独立程序运行
网络模拟，也可以作为动态库被 `cert-suite` 动态加载做 AICU-Ready 认证测试。

## 两种构建方式

### 方式 A：Makefile（Linux / macOS / WSL / Windows MinGW）

依赖：gcc（Windows 用 MinGW-w64）+ GNU make（Windows 用 MSYS2 的
mingw32-make，其 `OS=Windows_NT` 分支自动切换动态库扩展名与链接库）。

```bash
cd tools/ss-sim

# 构建全部
make all

# 分别构建
make sim   # → 主程序 ss-sim（静态链接 HAL + 网络引擎层）
make lib   # → 动态库（Linux libss-sim.so / Windows libss-sim.dll）
make cert  # → cert-suite 认证测试程序（动态加载上述动态库）
make test  # → 单元测试（230/230）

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
| `ss-sim.dll`    | HAL 动态库（9 个 `aic_hal_*` + `aic_syn_hal_*` + 10 个 `aic_net_*`） |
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

# Windows（MinGW + MSYS2，Makefile 路径）
cd tools\ss-sim
mingw32-make lib cert
.\cert-suite --impl .\libss-sim.dll

# Windows（CMake + PowerShell，假设构建输出在 build\Release）
cd tools\ss-sim\build\Release
.\cert-suite.exe --impl .\ss-sim.dll
```

预期输出（9 个 HAL 符号 + aic_net_* 全部解析，现行判定 5/5 + T7 候选四判据）：

```
===== AICU-Ready Cert Suite 判据体系（spec v6.0）=====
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
    ✅ aic_net_*（10 符号，缺口 B）
  共 19 / 19 个符号已解析

--- T1 Threshold 行为验证 ---
[PASS] ...
  → T1 PASS (2/2)
...
===== 汇总 =====
[AICU-Ready 判定] 通过: 5 / 5（T1–T4 + T5d） ✅ AICU-Ready
[候选判据] T6 比例式免疫: PASS ✅
[候选判据] T7 fan-in 时间总和: PASS ✅（aic_net_* 已导出：物理面 + 分级裁定三判据实测）
```

## Windows 开发说明（诚实状态，2026-10-18）

| 能力 | 状态 |
|------|------|
| cert-suite 动态加载 | ✅ `cert_runner.c` 有 `_WIN32` 分支（`LoadLibraryA` / `GetProcAddress` / `FreeLibrary`），`aicu_export.h` 三态分支（C10）覆盖 dllexport/dllimport/静态 |
| Makefile 路径 | ✅ `OS=Windows_NT` 分支：动态库产 `.dll`（LoadLibrary 只认 .dll）、不链 `-ldl`；**须 MinGW-w64 gcc**（单测源码用 GCC 嵌套函数扩展，MSVC 编不了 `tests/`） |
| CMake 路径 | ✅ 动态库含 `ss_neuron.c` + `ss_synapse.c` + `ss_net.c`（缺口 B 后 aic_net_* 随之导出，T7 可实测）；MSVC 生成器经 C10 三态交叉验证先例 |
| firmware 路径 | ✅ `firmware/ss-balance-v1/Makefile` 同样有 `Windows_NT` 分支（`.dll` + 无 `-ldl`）；未在真机 Windows 实测过——本项目四命令矩阵在 Linux 验证，首次 Windows 跑如有偏差按矩阵逐条对照上报 |
| 版本守卫 | ✅ 运行期 `aic_ss_specs_version()` 与 `AICU_SPEC_VERSION` 比对，跨平台同语义（旧 .so/.dll 静默跑会被拒） |

## 动态库导出机制

- 头文件：`specs/aicu_export.h` 提供 `AIC_EXPORT` 宏，按构建形态三选一（C10，2026-10-18）：
  - Windows MSVC + `-DAIC_BUILD_DLL`：`__declspec(dllexport)`（构建 DLL）
  - Windows 静态构建 + `-DAIC_STATIC`：宏为空（不出不进，exe / 静态库 / 裸机）
  - Windows MSVC + 两者都不定义：`__declspec(dllimport)`（作为 DLL 消费者）
  - Linux / macOS：`__attribute__((visibility("default")))`
- `ss_neuron.c` / `ss_synapse.c` / `ss_net.c` 在编译动态库时加 `-DAIC_BUILD_DLL`，
  让 9 个 HAL 全局函数 + 10 个 `aic_net_*` 契约符号被正确导出。
- 静态可执行目标（`sim` / `run_tests` / firmware 的 `uno`）加 `-DAIC_STATIC`。C10 前静态目标补的是
  `-DAIC_BUILD_DLL`（dllexport 语义错位补丁，仍有效但不再使用）；mingw 三态
  交叉验证见 `doc/AICU-SS-C10静态出口修宪案-2026-10-18.md` §3.2。
- CMake 额外兜底 `C_VISIBILITY_PRESET default`，避免隐式符号隐藏。

## 动态库包含 HAL + 网络两层

`ss-sim` 动态库编译 `ss_neuron.c` + `ss_synapse.c`（9 个 HAL 符号）+
`ss_net.c`（10 个 `aic_net_*` 网络契约符号，缺口 B 导出重构后）。
`main.c` / `net_load.c` / `ss_ringbuf.c` 等是应用层，编译进独立的 `ss-sim`
可执行文件，**不**在动态库里。这样任何想验证自己实现的 HAL 厂商，
都只需要提供一份实现相同符号集的 `.so/.dll`，就可以直接喂给
`cert-suite` 跑通 AICU-Ready 认证（含 cert T7 网络判据）。
