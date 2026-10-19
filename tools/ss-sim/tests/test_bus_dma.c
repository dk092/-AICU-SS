// tests/test_bus_dma.c — S10 aicu-bus DMA 直写模拟单元测试（非宪法）
//
// 锁定 ss_bus_dma.c 的四条不变量：
//   1. 写入完整性：N 个 spike 全部提交、回读零损坏；
//   2. 顺序保真：提交顺序与时间戳单调递增一致；
//   3. 延迟有界：min>=0、mean 落在合理 PC 区间、p99 不与 mean 数量级脱节；
//   4. 可复现性：固定种子 → 生成 spike 数、时间戳逐位一致（两次运行相等）。

#include "test_framework.h"
#include "../ss_bus_dma.h"

static ss_bus_dma_cfg_t default_cfg(void) {
    ss_bus_dma_cfg_t c;
    memset(&c, 0, sizeof(c));
    c.count      = 2000;
    c.rate_hz    = 100.0;
    c.channel    = 0;
    c.voltage_mv = 2800;   // 2.8V
    c.seed       = 42;
    c.verbose    = 0;
    return c;
}

void test_bus_dma_all(void) {
    printf("--- S10 aicu-bus DMA 直写模拟 ---\n");

    // ---- 不变量 1 & 2 & 3：完整 run ----
    {
        ss_bus_dma_cfg_t c = default_cfg();
        bus_dma_stats_t st;
        memset(&st, 0, sizeof(st));
        int rc = ss_bus_dma_run(&c, &st);
        TEST_ASSERT(rc == 0);                          // 完整性 + 顺序 + 无损坏
        TEST_ASSERT(st.n == c.count);                  // 全部提交
        TEST_ASSERT(st.min_ns >= 0.0);                 // 延迟非负
        // mean 落在合理 PC 区间：0 ~ 1ms（memcpy 级，不应离谱）
        TEST_ASSERT(st.mean_ns >= 0.0 && st.mean_ns < 1e6);
        // p99 不与 mean 数量级脱节（同一 PC 负载下，直写不应偶发百倍延迟）
        TEST_ASSERT(st.p99_ns < st.mean_ns * 1000.0 + 5e5);
        TEST_SUMMARY();
    }

    // ---- 不变量 4：可复现性（固定种子 → 时间戳逐位一致）----
    {
        ss_bus_dma_cfg_t c = default_cfg();
        int n1 = c.count, n2 = c.count;
        uint32_t *t1 = (uint32_t *)calloc((size_t)n1, sizeof(uint32_t));
        uint32_t *t2 = (uint32_t *)calloc((size_t)n2, sizeof(uint32_t));
        int g1 = ss_bus_dma_generate(&c, t1, NULL, NULL, n1);
        int g2 = ss_bus_dma_generate(&c, t2, NULL, NULL, n2);
        TEST_ASSERT(g1 == c.count && g2 == c.count);   // 生成数一致
        int identical = 1;
        for (int i = 0; i < c.count; i++) {
            if (t1[i] != t2[i]) { identical = 0; break; }
        }
        TEST_ASSERT(identical);                         // 时间戳逐位一致
        free(t1); free(t2);
        TEST_SUMMARY();
    }

    // ---- 不同种子应产生不同序列（交叉验证生成非平凡）----
    {
        ss_bus_dma_cfg_t c1 = default_cfg(); c1.seed = 42;
        ss_bus_dma_cfg_t c2 = default_cfg(); c2.seed = 99;
        uint32_t t1[64], t2[64];
        int g1 = ss_bus_dma_generate(&c1, t1, NULL, NULL, 64);
        int g2 = ss_bus_dma_generate(&c2, t2, NULL, NULL, 64);
        TEST_ASSERT(g1 == 64 && g2 == 64);
        int differs = 0;
        for (int i = 0; i < 64; i++) if (t1[i] != t2[i]) { differs = 1; break; }
        TEST_ASSERT(differs);                           // 不同种子 → 不同序列
        TEST_SUMMARY();
    }

    // ---- 参数边界：count<=0 应被拒 ----
    {
        ss_bus_dma_cfg_t c = default_cfg();
        c.count = 0;
        bus_dma_stats_t st;
        TEST_ASSERT(ss_bus_dma_run(&c, &st) < 0);       // 参数错误
        TEST_SUMMARY();
    }
}
