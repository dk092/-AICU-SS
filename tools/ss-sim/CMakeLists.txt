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

# ---- 动态库：HAL 实现（9 个 aic_hal_* + aic_syn_hal_* 全局函数）----
add_library(ss-sim SHARED
    ss_neuron.c
    ss_synapse.c
)
target_include_directories(ss-sim PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/../../specs
)
# 打开 AIC_BUILD_DLL 让 ss_neuron.c / ss_synapse.c 的 AIC_EXPORT 展开
# 成 __declspec(dllexport)（Windows）或 default visibility（Linux/macOS）。
target_compile_definitions(ss-sim PRIVATE AIC_BUILD_DLL)
# Linux/macOS 额外兜底：所有符号默认可见
set_target_properties(ss-sim PROPERTIES
    C_VISIBILITY_PRESET default
    VISIBILITY_INLINES_HIDDEN OFF
)

# ---- 主程序（应用层 + 网络引擎层）----
# 注意：目标名必须与动态库目标 ss-sim 区分（CMake 不允许重名），
# 通过 OUTPUT_NAME 保持产出二进制名为 ss-sim。
# ss_net.c 内部 #include ss_neuron.c + ss_synapse.c（单 TU 技巧），
# HAL 符号由 ss_net.c 所在 TU 唯一提供，**不能**在此再列 ss_neuron.c /
# ss_synapse.c（否则 aic_hal_* 符号重复定义，与 Makefile sim 目标同理）。
add_executable(ss-sim-app
    main.c
    net_load.c
    ss_ringbuf.c
    ss_dual.c
    ss_net.c
)
target_include_directories(ss-sim-app PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../../specs
)
# Windows 静态链接补丁：aicu_export.h 在 _WIN32 下未定义 AIC_BUILD_DLL 时
# 将 AIC_EXPORT 展开为 __declspec(dllimport)，静态 exe 引用 HAL 符号会变成
# __imp_* 导入项而链接失败。补 AIC_BUILD_DLL 让宏展开为 dllexport（静态 exe
# 导出符号无害，引用直达定义）；Linux/macOS 下该宏不参与分支，是 no-op。
target_compile_definitions(ss-sim-app PRIVATE AIC_BUILD_DLL)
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
# Windows 静态链接补丁：同 ss-sim-app（AIC_BUILD_DLL 让 AIC_EXPORT 为
# dllexport，静态可执行引用直达定义）；Linux/macOS no-op。
target_compile_definitions(run_tests PRIVATE AIC_BUILD_DLL)
target_link_libraries(run_tests PRIVATE m)
