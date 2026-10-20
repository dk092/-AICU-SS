# tools/ss-sim/CMakeLists.txt — AICU-SS PC 模拟器：跨平台构建
#
# 使用：
#   mkdir build && cd build
#   cmake ..
#   cmake --build .
#
# Windows 上会生成 ss-sim.exe / ss-sim.dll / cert-suite.exe；
# Linux / macOS 上生成 ss-sim / libss-sim.so / cert-suite。

cmake_minimum_required(VERSION 3.15)
project(ss-sim C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

# ---- 动态库：HAL 实现（9 个 aic_hal_* + aic_syn_hal_* + 10 个 aic_net_*）----
# 缺口 B 导出重构（2026-10-18）后：ss_net.c 不再 #include ss_neuron.c /
# ss_synapse.c（多实例接口经 ss_neuron_multi.h 共享），故三个源文件在此
# **并列独立编译**进动态库——aic_net_* 契约符号随 .so/.dll 导出，cert T7
# 方可探测实测（Linux 与 Windows 路径一致）。
add_library(ss-sim SHARED
    ss_neuron.c
    ss_synapse.c
    ss_net.c
)
target_include_directories(ss-sim PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/../../specs
)
# 打开 AIC_BUILD_DLL 让 HAL/网络符号的 AIC_EXPORT 展开成
# __declspec(dllexport)（Windows）或 default visibility（Linux/macOS）。
target_compile_definitions(ss-sim PRIVATE AIC_BUILD_DLL)
# Linux/macOS 额外兜底：所有符号默认可见
set_target_properties(ss-sim PROPERTIES
    C_VISIBILITY_PRESET default
    VISIBILITY_INLINES_HIDDEN OFF
)

# ---- 主程序（应用层 + 网络引擎层）----
# 注意：目标名必须与动态库目标 ss-sim 区分（CMake 不允许重名），
# 通过 OUTPUT_NAME 保持产出二进制名为 ss-sim。
# P1 重构后 ss_net.c 不再带入 HAL 源，故此处显式编入 ss_neuron.c +
# ss_synapse.c（静态链接，AIC_STATIC 让 AIC_EXPORT 展开为空）。
add_executable(ss-sim-app
    ss_neuron.c
    ss_synapse.c
    main.c
    net_load.c
    ss_ringbuf.c
    ss_dual.c
    ss_noise.c
    ss_fanin.c
    ss_sleep.c
    ss_dvfs.c
    ss_bus_dma.c
    ss_net.c
)
target_include_directories(ss-sim-app PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../../specs
)
# Windows 静态链接出口（C10）：aicu_export.h 三态分支——AIC_STATIC 让
# AIC_EXPORT 展开为空（不出不进），静态 exe 引用 HAL 符号直达本地定义。
# C10 前此处补的是 AIC_BUILD_DLL（dllexport 语义错位补丁，仍有效但不再
# 使用）；Linux/macOS 下该宏不参与分支，是 no-op。
target_compile_definitions(ss-sim-app PRIVATE AIC_STATIC)
target_link_libraries(ss-sim-app PRIVATE m)
# 让 ss-sim 运行时能找到同目录的 ss-sim.dll / libss-sim.so
set_target_properties(ss-sim-app PROPERTIES
    OUTPUT_NAME ss-sim
    BUILD_RPATH "$ORIGIN"
    INSTALL_RPATH "$ORIGIN"
)

# ---- cert-suite（动态加载 ss-sim 动态库做 AICU-Ready 验证）----
add_executable(cert-suite
    ${CMAKE_CURRENT_SOURCE_DIR}/../cert-suite/cert_runner.c
    ${CMAKE_CURRENT_SOURCE_DIR}/../cert-suite/cert_stimulus.c
)
target_include_directories(cert-suite PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../../specs
    ${CMAKE_CURRENT_SOURCE_DIR}/../cert-suite
)
target_link_libraries(cert-suite PRIVATE ss-sim m ${CMAKE_DL_LIBS})
# BUILD_RPATH：让 cert-suite 运行时找到同目录的 ss-sim 动态库
set_target_properties(cert-suite PROPERTIES
    BUILD_RPATH "$ORIGIN"
    INSTALL_RPATH "$ORIGIN"
)

# ---- 单元测试（单文件包含方案：run_tests.c 直接 include 实现与测试源，
#      与 Makefile 的 test 目标保持同一条编译命令）----
add_executable(run_tests
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/run_tests.c
)
target_include_directories(run_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../../specs
)
# Windows 静态链接出口（C10）：同 ss-sim-app（AIC_STATIC 让 AIC_EXPORT 展开
# 为空，静态可执行引用直达定义）；Linux/macOS no-op。
# AIC_TEST：让 ss_fanin.c 的突触交叉验证走自包含模型（规避 ss_net.c 与
# net_load.h 各自重定义 struct 的 TU 冲突，见 ss_fanin.c 顶部注释）。
target_compile_definitions(run_tests PRIVATE AIC_STATIC AIC_TEST)
target_link_libraries(run_tests PRIVATE m)
