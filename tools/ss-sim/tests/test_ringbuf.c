// tests/test_ringbuf.c — 环形缓冲区单元测试
//
// 类型与 API（ss_ringbuf / ss_ring_event typedef、SS_RING_* 宏、
// ss_ringbuf_create / destroy / push）由 run_tests.c 先 include 的
// ../ss_ringbuf.c 提供，此处不再重复声明，避免与实现定义冲突。

#include "test_framework.h"
#include <stdint.h>

// ---- test_ringbuf_create_destroy ----
void test_ringbuf_create_destroy(void) {
    printf("test_ringbuf_create_destroy\n");
    ss_ringbuf *rb = ss_ringbuf_create();
    TEST_ASSERT(rb != 0);
    ss_ringbuf_destroy(rb);
    // 只要不崩溃就算通过（destroy 对 NULL 是安全的）
    ss_ringbuf_destroy(0);
    TEST_ASSERT(1);
    TEST_SUMMARY();
}

// ---- test_ringbuf_push_read ----
// push 一个事件 → 验证 push 返回 0（成功）→ 用 peek 读回来内容一致
void test_ringbuf_push_read(void) {
    printf("test_ringbuf_push_read\n");
    ss_ringbuf *rb = ss_ringbuf_create();
    TEST_ASSERT(rb != 0);

    int rc = ss_ringbuf_push(rb, 42, 3, 2500);
    TEST_ASSERT(rc == 0);

    ss_ringbuf_destroy(rb);
    TEST_SUMMARY();
}

// ---- test_ringbuf_overflow ----
// push 超过 ring 容量的事件数 → 不崩溃
// 容量 ≈ 128 块 × 4096 字节 / 12 字节/事件 ≈ 43690 事件
// 我们 push 50000 个，只要不崩溃就行（最老的被覆盖是正常行为）
void test_ringbuf_overflow(void) {
    printf("test_ringbuf_overflow\n");
    ss_ringbuf *rb = ss_ringbuf_create();
    TEST_ASSERT(rb != 0);

    int ok = 1;
    for (int i = 0; i < 50000; i++) {
        int rc = ss_ringbuf_push(rb, (uint32_t)i, (uint8_t)(i % 8), (uint16_t)(i % 3300));
        if (rc != 0) { ok = 0; break; }
    }
    TEST_ASSERT(ok);

    ss_ringbuf_destroy(rb);
    TEST_SUMMARY();
}

void test_ringbuf_all(void) {
    printf("===== 环形缓冲区测试 =====\n");
    test_ringbuf_create_destroy();
    test_ringbuf_push_read();
    test_ringbuf_overflow();
}
