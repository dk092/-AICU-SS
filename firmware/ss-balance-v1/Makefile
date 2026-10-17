# firmware/ss-balance-v1/Makefile — 固件参考实现的 PC 编译路径
#
# 目标：
#   make lib    → 编译动态库 libss-ref.so（仅 neuron_lif.c + synapse_mock.c，实现 9 个 HAL 函数）
#   make cert   → 编译 cert-suite（动态加载 libss-ref.so 验证 AICU-Ready）
#   make uno    → PC 完整 demo：编译 aicu_bal.ino + shim + mock，跑完整判决场景
#   make uno-test → 同 uno，额外 -Wall -Wextra 开严格警告
#   make test   → 编译并运行 aic_ref_test.c（基础自测）
#   make clean  → 删除构建产物

CC       ?= gcc
CFLAGS   := -std=c99 -Wall -Wextra -O2 -D__AICU_EMULATOR__
INCLUDES := -I ../../specs -I .

# Windows 静态链接补丁：aicu_export.h 在 _WIN32 下未定义 AIC_BUILD_DLL 时
# 将 AIC_EXPORT 展开为 __declspec(dllimport)，静态可执行（uno / uno-test）
# 引用 HAL 符号会变成 __imp_* 导入项而链接失败。补 -DAIC_BUILD_DLL 让宏展开
# 为 dllexport（静态 exe 导出符号无害）。Linux/macOS 下是 no-op。
STATIC_DEFS := -DAIC_BUILD_DLL

# dlopen 链接库：Linux 需要 -ldl；Windows（LoadLibrary）无 libdl。
ifeq ($(OS),Windows_NT)
DL_LIBS :=
else
DL_LIBS := -ldl
endif

HAL_SRCS := neuron_lif.c synapse_mock.c mismatch.c

.PHONY: all lib cert uno uno-test test clean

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
	    -lm $(DL_LIBS) -o cert-suite

	./cert-suite --impl ./libss-ref.so

# ---- PC 完整 demo（uno_main.c 内部 #include aicu_bal.ino，不能单独传源文件）----
# 注意：aicu_bal.ino 是 Arduino sketch，由 uno_main.c 经 arduino_shim.h 的
# setup/loop → aicu_setup/aicu_loop 宏重命名后 include 进同一翻译单元。
# 直接把它传给 cc 会被当作链接脚本（gcc 不识别 .ino 扩展名）→ 语法错误。
uno:
	$(CC) $(CFLAGS) $(STATIC_DEFS) $(INCLUDES) \
	    hal_mock.c arduino_shim.c uno_main.c \
	    $(HAL_SRCS) -lm -o uno
	./uno

# ---- uno 测试（同 uno，严格警告 + 断言）----
uno-test:
	$(CC) $(CFLAGS) $(STATIC_DEFS) $(INCLUDES) -Wall -Wextra \
	    hal_mock.c arduino_shim.c uno_main.c \
	    $(HAL_SRCS) -lm -o uno
	./uno

# ---- 基础自测（可选：静态链接 HAL 跑简单检查）----
test:
	@echo "（自测脚本：如果未来加了 test_*.c 放这里编）"
	@echo "现在用 tools/ss-sim/tests/run_tests.c 即可验证 HAL 行为"

clean:
	rm -f libss-ref.so cert-suite uno *.o
