// aicu_port_mem.c — 内存管道桩 + 写满助手（零帧知识，纯逻辑）。
// 母版位置：主仓 impl/transport/。
#include "aicu_port.h"

#include <string.h>

int aicu_port_write_all(aicu_port_t *port, const uint8_t *buf, size_t len) {
    size_t off = 0;

    if (!port || !port->send) return -1;
    if (!buf && len) return -1;

    while (off < len) {
        int n = port->send(port->ctx, buf + off, len - off);
        if (n <= 0) return -1;          /* 链路错误，或无法推进（防死循环） */
        off += (size_t)n;
    }
    return (int)off;
}

void aicu_port_mem_init(aicu_port_mem_t *m) {
    if (!m) return;
    memset(m, 0, sizeof(*m));
}

void aicu_port_mem_set_chunk(aicu_port_mem_t *m, size_t chunk) {
    if (m) m->chunk = chunk;
}

void aicu_port_mem_close(aicu_port_mem_t *m) {
    if (m) m->closed = 1;
}

int aicu_port_mem_feed(aicu_port_mem_t *m, const uint8_t *buf, size_t n) {
    if (!m || (!buf && n)) return -1;
    if (sizeof m->to_self - m->to_self_len < n) return -1;
    if (n) memcpy(m->to_self + m->to_self_len, buf, n);
    m->to_self_len += n;
    return 0;
}

int aicu_port_mem_read(aicu_port_mem_t *m, uint8_t *buf, size_t cap) {
    size_t take;

    if (!m || !buf) return -1;
    if (m->closed) return -1;

    take = (m->to_self_len < cap) ? m->to_self_len : cap;
    if (take) memcpy(buf, m->to_self, take);
    if (take < m->to_self_len) {
        memmove(m->to_self, m->to_self + take, m->to_self_len - take);
    }
    m->to_self_len -= take;
    return (int)take;
}

static int mem_send(void *ctx, const uint8_t *buf, size_t len) {
    aicu_port_mem_t *m = (aicu_port_mem_t *)ctx;

    if (!m || m->closed || m->send_fail || !buf) return -1;
    if (sizeof m->to_peer - m->to_peer_len < len) return -1;
    memcpy(m->to_peer + m->to_peer_len, buf, len);
    m->to_peer_len += len;
    return (int)len;
}

static int mem_recv(void *ctx, uint8_t *buf, size_t cap) {
    aicu_port_mem_t *m = (aicu_port_mem_t *)ctx;
    size_t take;

    if (!m || !buf || m->closed) return -1;

    take = (m->to_self_len < cap) ? m->to_self_len : cap;
    if (m->chunk && take > m->chunk) take = m->chunk;   /* 模拟分片到达 */
    if (take) memcpy(buf, m->to_self, take);
    if (take < m->to_self_len) {
        memmove(m->to_self, m->to_self + take, m->to_self_len - take);
    }
    m->to_self_len -= take;
    return (int)take;
}

aicu_port_t aicu_port_mem_get(aicu_port_mem_t *m) {
    aicu_port_t port;
    port.ctx  = m;
    port.send = mem_send;
    port.recv = mem_recv;
    return port;
}
