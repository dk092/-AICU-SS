# tools/ss-sim/Makefile — AICU-SS PC 模拟器：构建脚本
#
# 目标（同时支持 Linux gcc、macOS clang 与 Windows MinGW-w64 + MSYS2）：
#   make sim   → 编译主程序 ss-sim（静态链接 HAL 实现 + 网络引擎层）
#   make lib   → 编译动态库（Linux libss-sim.so / Windows libss-sim.dll：
#                ss_neuron.c + ss_synapse.c + ss_net.c）
#   make cert  → 编译 cert-suite 动态加载模式下的可执行文件
#   make test  → 编译并运行单元测试（tests/ 目录）
#   make clean → 删除构建产物
#
# 设计：
#   - 动态库编 ss_neuron.c + ss_synapse.c + ss_net.c：前两者实现全部 9 个
#     aic_hal_* + aic_syn_hal_* 全局函数，后者（缺口 B 后）实现 aic_net_*
#     网络契约符号（见 specs/aicu_neuron_net.h）。
#   - main.c / net_load.c / ss_ringbuf.c 等是应用层，不进动态库。
#   - Windows 需 MinGW-w64 gcc（GCC 扩展：单测的嵌套函数）+ MSYS2 的
#     mingw32-make（OS=Windows_NT 分支见下）；MSVC 未经充分验证。

CC      ?= gcc
CFLAGS  := -std=c99 -Wall -Wextra -O2 -D_POSIX_C_SOURCE=199309L
INCLUDES := -I ../../specs

# Windows 静态链接出口（C10）：aicu_export.h 三态分支——-DAIC_STATIC 让
# AIC_EXPORT 展开为空（不出不进），静态可执行（sim / test）引用 HAL 符号
# 直达本地定义。C10 前此处补的是 -DAIC_BUILD_DLL（dllexport 语义错位补丁，
# 仍有效但不再使用）。Linux/macOS 下不参与分支，是 no-op。
STATIC_DEFS := -DAIC_STATIC

# dlopen 链接库：Linux 需要 -ldl；Windows（LoadLibrary，见 cert_runner.c
# 的 _WIN32 分支）无 libdl——mingw32-make 下 OS=Windows_NT。
# 动态库扩展名：Windows 的 LoadLibrary 只认 .dll（Linux dlopen 用 .so）。
ifeq ($(OS),Windows_NT)
DL_LIBS  :=
LIB_EXT  := dll
else
DL_LIBS  := -ldl
LIB_EXT  := so
endif

# ---- 源文件 ----
HAL_SRCS  := ss_neuron.c ss_synapse.c
APP_SRCS  := main.c net_load.c ss_ringbuf.c ss_dual.c ss_noise.c ss_fanin.c ss_sleep.c ss_bus_dma.c ss_dvfs.c
NET_SRCS  := ss_net.c                     # 网络引擎层（缺口 B 后随动态库导出）
CERT_SRCS := ../cert-suite/cert_runner.c ../cert-suite/cert_stimulus.c

.PHONY: all sim lib cert test test-clean clean

all: sim lib cert

# --- 主程序（静态链接 HAL 实现 + 网络引擎层）---
# P1 重构（缺口 B）后 ss_net.c 不再 #include ss_neuron.c / ss_synapse.c
# （多实例接口经 ss_neuron_multi.h 共享），故此处显式并列编译
# $(HAL_SRCS) + $(NET_SRCS)（AIC_STATIC 静态出口）。
sim: $(HAL_SRCS) $(APP_SRCS) $(NET_SRCS)
	$(CC) $(CFLAGS) $(STATIC_DEFS) $(INCLUDES) $(HAL_SRCS) $(APP_SRCS) $(NET_SRCS) -lm -o ss-sim

# --- 动态库（HAL 实现 + 网络引擎层，AIC_BUILD_DLL 打开符号导出）---
lib: libss-sim.$(LIB_EXT)

# 缺口 B 重构：ss_net.c 现已独立编译（不再 include ss_neuron.c/ss_synapse.c，
# 经 ss_neuron_multi.h 拿多实例接口），随 .so/.dll 导出 aic_net_*，使 cert T7
# 可探测实测（Linux 与 Windows 路径一致）。
libss-sim.$(LIB_EXT): $(HAL_SRCS) $(NET_SRCS)
	$(CC) $(CFLAGS) $(INCLUDES) -DAIC_BUILD_DLL -shared -fPIC \
	    $(HAL_SRCS) $(NET_SRCS) -lm -o $@

# --- cert-suite（动态加载 libss-sim.so / libss-sim.dll）---
cert: $(CERT_SRCS)
	$(CC) $(CFLAGS) $(INCLUDES) $(CERT_SRCS) -lm $(DL_LIBS) -o cert-suite

# --- 单元测试（tests/ 目录，直接 include 源码的单文件链接方案）---
# 注意：测试源码用 GCC 嵌套函数扩展（input_fn 等），Windows 须 MinGW gcc。
test:
	$(CC) $(CFLAGS) $(STATIC_DEFS) -DAIC_TEST $(INCLUDES) tests/run_tests.c -lm -o run_tests
	./run_tests

test-clean:
	rm -f run_tests

clean:
	rm -f ss-sim libss-sim.so libss-sim.dll cert-suite cert-suite.exe run_tests run_tests.exe *.o
