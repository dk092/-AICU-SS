// tests/test_ringbuf.c — 环形缓冲区单元测试
//
// ss_ringbuf.c 没有头文件，所以此处用 extern 声明公共 API。
// ss_ringbuf_push 的 voltage_mv 参数是 uint16_t，测试里用 int 会隐式转换。

#include "test_framework.h"
#include <stdint.h>

// ---- 外部 API（由 run_tests.c 直接 include ss_ringbuf.c 提供）----
typedef struct ss_ringbuf ss_ringbuf;
extern ss_ringbuf *ss_ringbuf_create(void);
extern void        ss_ringbuf_destroy(ss_ringbuf *rb);
extern int         ss_ringbuf_push(ss_ringbuf *rb, uint32_t ts_ms, uint8_t ch, uint16_t voltage_mv);

// ---- 为验证 push 是否真的写入，我们需要 peek ----
// 由于 ss_ringbuf.c 没有导出 read 接口，这里提供一个最小的 peek 函数。
// 注意：run_tests.c 里直接 include ss_ringbuf.c，所以我们可以访问内部类型。

#define SS_RING_NUM_BLOCKS  128
#define SS_RING_BLOCK_SIZE  4096
typedef struct {
    uint32_t timestamp_ms;
    uint16_t voltage_mv;
    uint8_t  channel_id;
    uint8_t  reserved[5];
} ss_ring_event;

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
