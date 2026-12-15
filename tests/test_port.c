// test_port.c — 主仓 impl/transport/ 单元测试（端口形状 + 内存桩，零帧知识）。
#include "aicu_port.h"

#include <stdio.h>
#include <string.h>

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, msg) do { \
    if (cond) { g_pass++; } \
    else { g_fail++; printf("FAIL  %s  (line %d)\n", (msg), __LINE__); } \
} while (0)

/* ===== 自定义端口：模拟"每次只能写 3 字节"的真实分片写 ===== */
typedef struct {
    uint8_t buf[64];
    size_t  len;
    int     fail_at;    /* >0: 第 N 次调用返回 -1；<0 不失败 */
    int     zero;       /* 1: send 恒返回 0（无法推进） */
    int     calls;
} part_port_t;

static int part_send(void *ctx, const uint8_t *b, size_t n) {
    part_port_t *p = (part_port_t *)ctx;
    size_t take;

    p->calls++;
    if (p->zero) return 0;
    if (p->fail_at > 0 && p->calls >= p->fail_at) return -1;

    take = (n < 3u) ? n : 3u;         /* 每次最多 3 字节 */
    memcpy(p->buf + p->len, b, take);
    p->len += take;
    return (int)take;
}

static int part_recv(void *ctx, uint8_t *b, size_t cap) {
    (void)ctx; (void)b; (void)cap;
    return 0;
}

static void test_write_all(void) {
    part_port_t p;
    aicu_port_t port;
    uint8_t data[10] = { 0,1,2,3,4,5,6,7,8,9 };

    memset(&p, 0, sizeof p);
    port.ctx = &p; port.send = part_send; port.recv = part_recv;

    CHECK(aicu_port_write_all(&port, data, sizeof data) == 10, "write_all writes every byte");
    CHECK(p.len == 10 && memcmp(p.buf, data, 10) == 0, "write_all content correct");
    CHECK(p.calls == 4, "write_all loops on partial writes (3+3+3+1)");

    /* send 恒返回 0 → 必须 -1，不能死循环 */
    memset(&p, 0, sizeof p);
    p.zero = 1;
    CHECK(aicu_port_write_all(&port, data, sizeof data) == -1, "write_all fails on zero progress");

    /* 中途链路错误 → -1 */
    memset(&p, 0, sizeof p);
    p.fail_at = 2;
    CHECK(aicu_port_write_all(&port, data, sizeof data) == -1, "write_all fails on link error");

    /* 参数防御 */
    CHECK(aicu_port_write_all(NULL, data, 4) == -1, "write_all arg guard port");
    CHECK(aicu_port_write_all(&port, NULL, 4) == -1, "write_all arg guard buf");
    CHECK(aicu_port_write_all(&port, data, 0) == 0, "write_all zero length is ok");
}

static void test_mem_port(void) {
    aicu_port_mem_t m;
    aicu_port_t port;
    uint8_t in[6]  = { 0xA1,0xA2,0xA3,0xA4,0xA5,0xA6 };
    uint8_t out[6];
    uint8_t tx[4]  = { 0x11,0x22,0x33,0x44 };
    int n;

    aicu_port_mem_init(&m);
    port = aicu_port_mem_get(&m);

    /* 对端 → 本端 */
    CHECK(aicu_port_mem_feed(&m, in, sizeof in) == 0, "mem feed ok");
    n = port.recv(port.ctx, out, sizeof out);
    CHECK(n == 6, "mem recv returns all fed bytes");
    CHECK(memcmp(out, in, 6) == 0, "mem recv content correct");
    CHECK(port.recv(port.ctx, out, sizeof out) == 0, "mem recv empty returns 0");

    /* 分片到达：chunk=2 时每次 recv 最多 2 字节 */
    aicu_port_mem_feed(&m, in, sizeof in);
    aicu_port_mem_set_chunk(&m, 2);
    n = port.recv(port.ctx, out, sizeof out);
    CHECK(n == 2, "mem recv honors chunk size");
    CHECK(m.to_self_len == 4, "mem recv leaves remainder queued");
    aicu_port_mem_set_chunk(&m, 0);

    /* 本端 → 对端：send 落到 to_peer */
    CHECK(port.send(port.ctx, tx, sizeof tx) == 4, "mem send returns len");
    CHECK(m.to_peer_len == 4 && memcmp(m.to_peer, tx, 4) == 0, "mem send content lands in to_peer");

    /* 容量不足 */
    {
        uint8_t big[AICU_PORT_MEM_CAP];
        memset(big, 0, sizeof big);
        CHECK(aicu_port_mem_feed(&m, big, sizeof big) == -1, "mem feed rejects overflow");
    }

    /* send_fail */
    m.send_fail = 1;
    CHECK(port.send(port.ctx, tx, sizeof tx) == -1, "mem send fails when send_fail set");
    m.send_fail = 0;

    /* 断链：recv/send 都 -1 */
    aicu_port_mem_close(&m);
    CHECK(port.recv(port.ctx, out, sizeof out) == -1, "mem recv fails when closed");
    CHECK(port.send(port.ctx, tx, sizeof tx) == -1, "mem send fails when closed");

    /* write_all 走 mem 端口 */
    {
        aicu_port_mem_t m2;
        aicu_port_t p2;
        uint8_t payload[8] = { 9,8,7,6,5,4,3,2 };
        aicu_port_mem_init(&m2);
        p2 = aicu_port_mem_get(&m2);
        CHECK(aicu_port_write_all(&p2, payload, sizeof payload) == 8, "write_all over mem port");
        CHECK(m2.to_peer_len == 8 && memcmp(m2.to_peer, payload, 8) == 0, "write_all over mem content");
    }
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;

    printf("=== test_port (impl/transport shape + mem stub) ===\n");

    test_write_all();
    test_mem_port();

    printf("\n%d PASS / %d FAIL\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
