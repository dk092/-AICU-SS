// tests/run_tests.c — ss-sim 单元测试入口
//
// 方案：直接 include 源码文件（无 gcc 环境下的单文件链接方案）。
// 这样测试和被测代码编译在同一个 .o 里，extern 声明自然解析。
// 注意：ss_neuron.c / ss_synapse.c 里的 AIC_EXPORT 宏在非 DLL 构建下为空，不影响。

// 先定义 AIC_BUILD_DLL 的反向——我们不构建动态库，所以让 AIC_EXPORT 为空
// （aicu_export.h 在没定义 AIC_BUILD_DLL 时是 __declspec(dllimport)，
// 但我们是单文件静态编译，这个符号根本不会被链接器看到，所以其实无所谓）

#include "../ss_neuron.c"
#include "../ss_synapse.c"
#include "../ss_ringbuf.c"

// 再 include 测试实现（它们会调用上面三个 .c 提供的 HAL）
#include "test_framework.h"

// 测试函数声明（test_*.c 里定义）
extern void test_neuron_all(void);
extern void test_synapse_all(void);
extern void test_ringbuf_all(void);

int main(void) {
    printf("===== ss-sim 单元测试 =====\n\n");

    test_neuron_all();
    test_synapse_all();
    test_ringbuf_all();

    printf("===== 全部汇总 =====\n");
    int all_pass = (_tests_pass == _tests_run);
    printf("  总计: %d / %d  %s\n",
           _tests_pass, _tests_run,
           all_pass ? "✅ 全部通过" : "❌ 有失败");

    return all_pass ? 0 : 1;
}
