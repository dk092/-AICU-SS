// tests/run_tests.c — ss-sim 单元测试入口
//
// 方案：直接 include 源码文件（无 gcc 环境下的单文件链接方案）。
// 这样测试和被测代码编译在同一个 .o 里，extern 声明自然解析。
// 注意：ss_neuron.c / ss_synapse.c 里的 AIC_EXPORT 宏在非 DLL 构建下为空，不影响。
// （_POSIX_C_SOURCE 已由 Makefile CFLAGS 全局定义，使 clock_gettime 可用。）


// 先定义 AIC_BUILD_DLL 的反向——我们不构建动态库，所以让 AIC_EXPORT 为空
// （aicu_export.h 在没定义 AIC_BUILD_DLL 时是 __declspec(dllimport)，
// 但我们是单文件静态编译，这个符号根本不会被链接器看到，所以其实无所谓）
//
// 缺口 B 重构：ss_net.c 不再 #include ss_neuron.c / ss_synapse.c（改为经
// ss_neuron_multi.h 拿多实例接口），因此这里须显式 include 三者。顺序：先 HAL
// 实现（ss_neuron.c / ss_synapse.c 提供多实例 ops 定义），后网络引擎层（ss_net.c
// 引用其 ops，不重编 .c）——同一翻译单元内每文件仅一份定义，无双定义。
// ss_ringbuf.c 不被上述任何文件带入，需单独 include。

#include "../ss_neuron.c"   // 多实例神经元接口（去 static，提供定义）
#include "../ss_synapse.c"  // 多实例突触接口（去 static，提供定义）
#include "../ss_net.c"      // 网络引擎层（引用上面 ops，不重编 .c）
#include "../ss_ringbuf.c"
#include "../ss_sleep.c"    // 睡眠分期最小原型（S12 剩余项；同 TU 拿 ss_net_run）
#include "../ss_bus_dma.c"   // aicu-bus DMA 直写模拟（S10；复用 ss_ringbuf）
#include "../ss_dvfs.c"     // 算电协同变频调度仿真核（P1 工作项 3，自包含）

// 再 include 测试实现（它们会调用上面三个 .c 提供的 HAL）
// 注意：必须与实现源码编入同一个翻译单元——test_framework.h 的通过/失败
// 计数器是 static 变量，分开编译会各自持有一份、汇总对不上。
#include "test_framework.h"
#include "test_neuron.c"
#include "test_synapse.c"
#include "test_ringbuf.c"
#include "test_mismatch.c"
#include "test_network.c"
#include "test_dual.c"
#include "test_noise.c"
#include "test_fanin.c"
#include "test_v05.c"
#include "test_sleep.c"
#include "test_bus_dma.c"
#include "test_dvfs.c"

int main(void) {
    printf("===== ss-sim 单元测试 =====\n\n");

    test_neuron_all();
    test_synapse_all();
    test_ringbuf_all();
    test_mismatch_all();
    test_network_all();
    test_dual_all();
    test_noise_all();
    test_fanin_all();
    test_v05_all();
    test_sleep_all();
    test_bus_dma_all();
    test_dvfs_all();

    printf("===== 全部汇总 =====\n");
    int all_pass = (_tests_pass == _tests_run);
    printf("  总计: %d / %d  %s\n",
           _tests_pass, _tests_run,
           all_pass ? "✅ 全部通过" : "❌ 有失败");

    return all_pass ? 0 : 1;
}
