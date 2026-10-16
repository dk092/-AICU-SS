# firmware/ss-balance-v1/Makefile — 固件参考实现的 PC 编译路径
#
# 目标：
#   make lib    → 编译动态库 libss-ref.so（仅 neuron_lif.c + synapse_mock.c，实现 9 个 HAL 函数）
#   make cert   → 编译 cert-suite（动态加载 libss-ref.so 验证 AICU-Ready）
#   make test   → 编译并运行 aic_ref_test.c（基础自测）
#   make clean  → 删除构建产物

CC       ?= gcc
CFLAGS   := -std=c99 -Wall -Wextra -O2
INCLUDES := -I ../../specs

HAL_SRCS := neuron_lif.c synapse_mock.c mismatch.c

.PHONY: all lib cert test clean

all: lib cert

# ---- 动态库（厂商可以直接把这个 .so 扔给 cert-suite 验证自己的实现）----
lib: libss-ref.so

libss-ref.so: $(HAL_SRCS)
	$(CC) $(CFLAGS) $(INCLUDES) -DAIC_BUILD_DLL -shared -fPIC \
	    $(HAL_SRCS) -lm -o $@

# ---- cert-suite（动态加载 libss-ref.so）----
cert: libss-ref.so
	$(CC) $(CFLAGS) $(INCLUDES) \
	    ../../tools/cert-suite/cert_runner.c \
	    ../../tools/cert-suite/cert_stimulus.c \
	    -lm -ldl -o cert-suite

	./cert-suite --impl ./libss-ref.so

# ---- 基础自测（可选：静态链接 HAL 跑简单检查）----
test:
	@echo "（自测脚本：如果未来加了 test_*.c 放这里编）"
	@echo "现在用 tools/ss-sim/tests/run_tests.c 即可验证 HAL 行为"

clean:
	rm -f libss-ref.so cert-suite *.o
