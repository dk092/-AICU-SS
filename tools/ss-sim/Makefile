# tools/ss-sim/Makefile — AICU-SS PC 模拟器：构建脚本
#
# 目标（同时支持 Linux gcc 和 macOS clang）：
#   make sim   → 编译主程序 ss-sim（链接静态 HAL 实现）
#   make lib   → 编译动态库 libss-sim.so（仅 ss_neuron.c + ss_synapse.c）
#   make cert  → 编译 cert-suite 动态加载模式下的可执行文件
#   make test  → 编译并运行单元测试（tests/ 目录）
#   make clean → 删除构建产物
#
# 设计：
#   - 动态库只需要 ss_neuron.c + ss_synapse.c，因为它们实现了全部 9 个
#     aic_hal_* + aic_syn_hal_* 全局函数（见 specs/aicu_*_interface.h）。
#   - main.c / net_load.c / ss_ringbuf.c 是应用层，不进动态库。
#   - AIC_BUILD_DLL 宏打开 dllexport（Windows 需要，Linux 无效但无害）。

CC      ?= gcc
CFLAGS  := -std=c99 -Wall -Wextra -O2
INCLUDES := -I ../../specs

# Windows 静态链接出口（C10）：aicu_export.h 三态分支——-DAIC_STATIC 让
# AIC_EXPORT 展开为空（不出不进），静态可执行（sim / test）引用 HAL 符号
# 直达本地定义。C10 前此处补的是 -DAIC_BUILD_DLL（dllexport 语义错位补丁，
# 仍有效但不再使用）。Linux/macOS 下不参与分支，是 no-op。
STATIC_DEFS := -DAIC_STATIC

# dlopen 链接库：Linux 需要 -ldl；Windows（LoadLibrary，见 cert_runner.c
# 的 _WIN32 分支）无 libdl——mingw32-make 下 OS=Windows_NT。
ifeq ($(OS),Windows_NT)
DL_LIBS :=
else
DL_LIBS := -ldl
endif

# ---- 源文件 ----
HAL_SRCS  := ss_neuron.c ss_synapse.c
APP_SRCS  := main.c net_load.c ss_ringbuf.c ss_dual.c ss_noise.c ss_fanin.c
NET_SRCS  := ss_net.c                     # 网络引擎层（只编进主程序，不编进动态库）
CERT_SRCS := ../cert-suite/cert_runner.c ../cert-suite/cert_stimulus.c

.PHONY: all sim lib cert test test-clean clean

all: sim lib cert

# --- 主程序（静态链接 HAL 实现，经 ss_net.c 单 TU 编入）---
# 注意：ss_net.c 内部 #include 了 ss_neuron.c + ss_synapse.c（单 TU 技巧，
# 为访问 static 多实例接口），因此 HAL 全局符号（aic_hal_* 等）由 ss_net.c
# 所在翻译单元唯一提供——**不能**再单独编 $(HAL_SRCS)，否则链接期符号重复定义。
# $(HAL_SRCS) 保留在依赖列表里：HAL 实现改动也要触发主程序重编。
sim: $(HAL_SRCS) $(APP_SRCS) $(NET_SRCS)
	$(CC) $(CFLAGS) $(STATIC_DEFS) $(INCLUDES) $(HAL_SRCS) $(APP_SRCS) $(NET_SRCS) -lm -o ss-sim

# --- 动态库（仅 HAL 实现，AIC_BUILD_DLL 打开符号导出）---
lib: libss-sim.so

# 缺口 B 重构：ss_net.c 现已独立编译（不再 include ss_neuron.c/ss_synapse.c，
# 经 ss_neuron_multi.h 拿多实例接口），可随 .so 导出，使 aic_net_* 可被 cert 探测。
libss-sim.so: $(HAL_SRCS) $(NET_SRCS)
	$(CC) $(CFLAGS) $(INCLUDES) -DAIC_BUILD_DLL -shared -fPIC \
	    $(HAL_SRCS) $(NET_SRCS) -lm -o $@

# --- cert-suite（动态加载 libss-sim.so）---
cert: $(CERT_SRCS)
	$(CC) $(CFLAGS) $(INCLUDES) $(CERT_SRCS) -lm $(DL_LIBS) -o cert-suite

# --- 单元测试（tests/ 目录，直接 include 源码的单文件链接方案）---
test:
	$(CC) $(CFLAGS) $(STATIC_DEFS) -DAIC_TEST $(INCLUDES) tests/run_tests.c -lm -o run_tests
	./run_tests

test-clean:
	rm -f run_tests

clean:
	rm -f ss-sim libss-sim.so cert-suite run_tests *.o
