// test_seal.c — 主仓 impl/seal/ 单元测试（纯 C99，零外部依赖）。
//
// 覆盖：
//   1. 大端序列化器逐字节正确 + 溢出保护
//   2. 链式哈希内核与「按 specs §3.4 输入域手写序列化」的参考实现逐字节等价
//      —— 这是"上升不改变已封印字节流"的证明
//   3. 锚点推进：seq / write_pointer / 链尾哈希 / prev 链接
//   4. 文件后端持久化：关闭重开后锚点不丢，续链序号连续
//   5. 重算校验拦篡改、续链判定拦跳号与错链
//
// 用法：test_seal            （无参数）
//       test_seal <any>      （忽略参数，便于与 test_sha256 共用构建脚本）
#include "aicu_seal.h"
#include "sha256.h"

#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, msg) do { \
    if (cond) { g_pass++; } \
    else { g_fail++; printf("FAIL  %s  (line %d)\n", (msg), __LINE__); } \
} while (0)

/* ============================================================
 * 参考实现：照抄 aicu-app-cane fw/src/envelope.c 的 compute_hash 布局
 *   H( prev_hash ‖ version ‖ seq ‖ ts_uptime_ms ‖ ts_utc ‖ clock_trust ‖ len
 *      ‖ 判决核状态段(54B 置零) ‖ impl_id ‖ build_tag(16) ‖ config_hash(8)
 *      ‖ payload ‖ clock_trust )
 * 用于证明 impl/seal 内核产出与既有子仓字节流完全一致。
 * ============================================================ */
#define REF_NEURON_ZERO_LEN 54

static void ref_put_u8(uint8_t *b, size_t *o, uint8_t v) { b[(*o)++] = v; }
static void ref_put_u32(uint8_t *b, size_t *o, uint32_t v) {
    b[(*o)++] = (uint8_t)(v >> 24); b[(*o)++] = (uint8_t)(v >> 16);
    b[(*o)++] = (uint8_t)(v >> 8);  b[(*o)++] = (uint8_t)v;
}
static void ref_put_u64(uint8_t *b, size_t *o, uint64_t v) {
    int i;
    for (i = 0; i < 8; i++) b[(*o)++] = (uint8_t)(v >> (56 - 8 * i));
}

static void ref_compute_hash(const uint8_t prev_hash[AIC_RECORD_HASH_LEN],
                             uint8_t version, uint32_t seq,
                             uint64_t ts_uptime_ms, int64_t ts_utc,
                             uint8_t clock_trust, uint32_t len,
                             uint8_t impl_id,
                             const char build_tag[AIC_RECORD_BUILD_TAG_LEN],
                             const uint8_t config_hash[AIC_RECORD_CONFIG_HASH_LEN],
                             const uint8_t *payload, size_t plen,
                             uint8_t out[AIC_RECORD_HASH_LEN]) {
    uint8_t buf[512];
    size_t o = 0;

    memcpy(buf + o, prev_hash, AIC_RECORD_HASH_LEN); o += AIC_RECORD_HASH_LEN;
    ref_put_u8 (buf, &o, version);
    ref_put_u32(buf, &o, seq);
    ref_put_u64(buf, &o, ts_uptime_ms);
    ref_put_u64(buf, &o, (uint64_t)ts_utc);
    ref_put_u8 (buf, &o, clock_trust);
    ref_put_u32(buf, &o, len);
    memset(buf + o, 0, REF_NEURON_ZERO_LEN); o += REF_NEURON_ZERO_LEN;
    ref_put_u8 (buf, &o, impl_id);
    memcpy(buf + o, build_tag, AIC_RECORD_BUILD_TAG_LEN); o += AIC_RECORD_BUILD_TAG_LEN;
    memcpy(buf + o, config_hash, AIC_RECORD_CONFIG_HASH_LEN); o += AIC_RECORD_CONFIG_HASH_LEN;
    if (plen) { memcpy(buf + o, payload, plen); o += plen; }
    ref_put_u8 (buf, &o, clock_trust);

    sha256(buf, o, out);
}

/* ============================================================
 * 1. 序列化器
 * ============================================================ */
static void test_writer(void) {
    uint8_t buf[32];
    aicu_seal_writer_t w;

    aicu_seal_w_begin(&w, buf, sizeof buf);
    aicu_seal_w_u8(&w, 0xAB);
    aicu_seal_w_u16be(&w, 0x1234);
    aicu_seal_w_u32be(&w, 0xDEADBEEFu);
    aicu_seal_w_u64be(&w, 0x0102030405060708ULL);
    CHECK(aicu_seal_w_ok(&w), "writer ok flag");
    CHECK(aicu_seal_w_len(&w) == 15u, "writer length 1+2+4+8");

    CHECK(buf[0] == 0xAB, "u8 byte");
    CHECK(buf[1] == 0x12 && buf[2] == 0x34, "u16 big-endian");
    CHECK(buf[3] == 0xDE && buf[4] == 0xAD && buf[5] == 0xBE && buf[6] == 0xEF, "u32 big-endian");
    CHECK(buf[7] == 0x01 && buf[13] == 0x07 && buf[14] == 0x08, "u64 big-endian");

    /* 溢出：容量不够时置 err 且不越界 */
    {
        uint8_t small[4];
        aicu_seal_writer_t s;
        aicu_seal_w_begin(&s, small, sizeof small);
        aicu_seal_w_u32be(&s, 1u);
        aicu_seal_w_u32be(&s, 2u);      /* 越界：应被拒绝 */
        CHECK(!aicu_seal_w_ok(&s), "writer overflow sets err");
        CHECK(aicu_seal_w_len(&s) == 4u, "writer overflow does not advance");
        CHECK(small[0] == 0 && small[3] == 1, "writer overflow leaves buffer intact");
    }

    /* 置零段 */
    {
        uint8_t z[8];
        aicu_seal_writer_t s;
        memset(z, 0xFF, sizeof z);
        aicu_seal_w_begin(&s, z, sizeof z);
        aicu_seal_w_zeros(&s, 4);
        CHECK(z[0] == 0 && z[3] == 0 && z[4] == 0xFF, "w_zeros clears exactly n bytes");
    }
}

/* ============================================================
 * 2. 内核 vs 参考实现：字节等价
 * ============================================================ */
static void test_chain_hash_matches_reference(void) {
    const uint8_t prev[AIC_RECORD_HASH_LEN] = {
        0x01,0x02,0x03,0x04,0x05,0x06,0x07,0x08,
        0x09,0x0A,0x0B,0x0C,0x0D,0x0E,0x0F,0x10,
        0x11,0x12,0x13,0x14,0x15,0x16,0x17,0x18,
        0x19,0x1A,0x1B,0x1C,0x1D,0x1E,0x1F,0x20
    };
    const uint8_t version      = AIC_RECORD_FORMAT_VERSION;
    const uint32_t seq         = 7u;
    const uint64_t ts_uptime   = 123456789ULL;
    const int64_t  ts_utc      = 0;
    const uint8_t  clock_trust = AIC_CLOCK_STALE;
    const uint32_t len         = 310u;
    const uint8_t  impl_id     = AIC_IMPL_VEHICLE;
    const char build_tag[AIC_RECORD_BUILD_TAG_LEN] = "cvfw-0.0.1";
    const uint8_t config_hash[AIC_RECORD_CONFIG_HASH_LEN] = {
        0xC1,0x4E,0x57,0x65,0x68,0x69,0x63,0x6C
    };
    const uint8_t payload[16] = {
        0xAA,0xBB,0xCC,0xDD,0x01,0x02,0x03,0x04,
        0x11,0x22,0x33,0x44,0x55,0x66,0x77,0x88
    };

    uint8_t ref_hash[AIC_RECORD_HASH_LEN];
    uint8_t body[512];
    uint8_t kernel_hash[AIC_RECORD_HASH_LEN];
    aicu_seal_writer_t w;
    size_t body_len;

    /* (a) 参考实现：照抄 cane compute_hash */
    ref_compute_hash(prev, version, seq, ts_uptime, ts_utc, clock_trust, len,
                     impl_id, build_tag, config_hash,
                     payload, sizeof payload, ref_hash);

    /* (b) 内核路径：writer 按同一输入域顺序组装 body，再喂 chain_hash */
    aicu_seal_w_begin(&w, body, sizeof body);
    /* 注意：chain_hash 自己会前置 prev_hash，所以 body 从 prev 之后开始 */
    aicu_seal_w_u8 (&w, version);
    aicu_seal_w_u32be(&w, seq);
    aicu_seal_w_u64be(&w, ts_uptime);
    aicu_seal_w_i64be(&w, ts_utc);
    aicu_seal_w_u8 (&w, clock_trust);
    aicu_seal_w_u32be(&w, len);
    aicu_seal_w_zeros(&w, REF_NEURON_ZERO_LEN);
    aicu_seal_w_u8 (&w, impl_id);
    aicu_seal_w_bytes(&w, (const uint8_t *)build_tag, AIC_RECORD_BUILD_TAG_LEN);
    aicu_seal_w_bytes(&w, config_hash, AIC_RECORD_CONFIG_HASH_LEN);
    aicu_seal_w_bytes(&w, payload, sizeof payload);
    aicu_seal_w_u8 (&w, clock_trust);
    CHECK(aicu_seal_w_ok(&w), "equivalence body assembled");

    body_len = aicu_seal_w_len(&w);
    CHECK(body_len == (size_t)(1 + 4 + 8 + 8 + 1 + 4 + REF_NEURON_ZERO_LEN + 1
                               + AIC_RECORD_BUILD_TAG_LEN + AIC_RECORD_CONFIG_HASH_LEN
                               + sizeof payload + 1),
          "equivalence body length");

    CHECK(aicu_seal_chain_hash(prev, body, body_len, kernel_hash) == AICU_SEAL_OK,
          "chain_hash returns OK");
    CHECK(memcmp(kernel_hash, ref_hash, AIC_RECORD_HASH_LEN) == 0,
          "KERNEL == cane envelope.compute_hash (byte-identical)");

    /* 链首：prev 传 NULL 应等价于 32 个 0 */
    {
        uint8_t zero_prev[AIC_RECORD_HASH_LEN];
        uint8_t h_null[AIC_RECORD_HASH_LEN];
        uint8_t h_zero[AIC_RECORD_HASH_LEN];
        memset(zero_prev, 0, sizeof zero_prev);
        aicu_seal_chain_hash(NULL, body, body_len, h_null);
        aicu_seal_chain_hash(zero_prev, body, body_len, h_zero);
        CHECK(memcmp(h_null, h_zero, AIC_RECORD_HASH_LEN) == 0,
              "NULL prev == zero prev (genesis)");
    }
}

/* ============================================================
 * 3 + 4. 锚点推进 / 文件后端持久化
 * ============================================================ */
#define TEST_ANCHOR_PATH "test_seal_anchor.tmp"

static void build_body(aicu_seal_writer_t *w, uint8_t *buf, size_t cap,
                       uint8_t marker, uint32_t seq) {
    aicu_seal_w_begin(w, buf, cap);
    aicu_seal_w_u8(w, AIC_RECORD_FORMAT_VERSION);
    aicu_seal_w_u32be(w, seq);
    aicu_seal_w_u8(w, marker);
}

static void test_advance_and_persist(void) {
    aicu_seal_backend_t bk;
    aicu_seal_anchor_t anc0, anc1, anc2, anc3;
    uint8_t body[16];
    uint8_t h1[AIC_RECORD_HASH_LEN], h2[AIC_RECORD_HASH_LEN], h3[AIC_RECORD_HASH_LEN];
    uint8_t expect[AIC_RECORD_HASH_LEN];
    aicu_seal_writer_t w;

    remove(TEST_ANCHOR_PATH);
    bk = aicu_seal_file_open(TEST_ANCHOR_PATH);
    CHECK(bk.load != NULL && bk.save != NULL && bk.ctx != NULL, "file backend opened");
    if (!bk.load) return;

    /* 创世态 */
    CHECK(bk.load(bk.ctx, &anc0) == 0, "genesis load ok");
    CHECK(anc0.chain_tail_seq == 0u && anc0.write_pointer == 0u, "genesis seq/write are 0");
    {
        int i, all_zero = 1;
        for (i = 0; i < AIC_RECORD_HASH_LEN; i++) if (anc0.chain_tail_hash[i]) all_zero = 0;
        CHECK(all_zero, "genesis tail hash is all zero");
    }

    /* 第 1 条 */
    build_body(&w, body, sizeof body, 0x11, 1u);
    CHECK(aicu_seal_advance(&bk, body, aicu_seal_w_len(&w), h1, &anc1) == AICU_SEAL_OK,
          "advance #1 ok");
    CHECK(anc1.chain_tail_seq == 1u && anc1.write_pointer == 1u, "advance #1 seq=1 write=1");
    CHECK(memcmp(anc1.chain_tail_hash, h1, AIC_RECORD_HASH_LEN) == 0, "advance #1 tail==hash");
    aicu_seal_chain_hash(anc0.chain_tail_hash, body, aicu_seal_w_len(&w), expect);
    CHECK(memcmp(h1, expect, AIC_RECORD_HASH_LEN) == 0, "advance #1 hash chains from genesis");

    /* 第 2、3 条 */
    build_body(&w, body, sizeof body, 0x22, 2u);
    CHECK(aicu_seal_advance(&bk, body, aicu_seal_w_len(&w), h2, &anc2) == AICU_SEAL_OK,
          "advance #2 ok");
    CHECK(anc2.chain_tail_seq == 2u, "advance #2 seq=2");
    aicu_seal_chain_hash(h1, body, aicu_seal_w_len(&w), expect);
    CHECK(memcmp(h2, expect, AIC_RECORD_HASH_LEN) == 0, "advance #2 chains from #1 hash");

    build_body(&w, body, sizeof body, 0x33, 3u);
    CHECK(aicu_seal_advance(&bk, body, aicu_seal_w_len(&w), h3, &anc3) == AICU_SEAL_OK,
          "advance #3 ok");

    aicu_seal_file_close(&bk);
    CHECK(bk.load == NULL && bk.ctx == NULL, "file backend closed and nulled");

    /* 重开：锚点必须还在 */
    bk = aicu_seal_file_open(TEST_ANCHOR_PATH);
    {
        aicu_seal_anchor_t reload;
        CHECK(bk.load(bk.ctx, &reload) == 0, "reopen load ok");
        CHECK(reload.chain_tail_seq == 3u, "reopen keeps seq=3");
        CHECK(reload.write_pointer == 3u, "reopen keeps write=3");
        CHECK(memcmp(reload.chain_tail_hash, h3, AIC_RECORD_HASH_LEN) == 0,
              "reopen keeps tail hash");
    }

    /* 续一条：序号必须接着 4 */
    build_body(&w, body, sizeof body, 0x44, 4u);
    {
        aicu_seal_anchor_t anc4;
        CHECK(aicu_seal_advance(&bk, body, aicu_seal_w_len(&w), NULL, &anc4) == AICU_SEAL_OK,
              "advance after reopen ok");
        CHECK(anc4.chain_tail_seq == 4u, "advance after reopen seq=4");
    }
    aicu_seal_file_close(&bk);
    remove(TEST_ANCHOR_PATH);
}

/* ============================================================
 * 5. 校验：篡改 / 断链
 * ============================================================ */
static void test_verify(void) {
    aicu_seal_anchor_t anc;
    uint8_t prev[AIC_RECORD_HASH_LEN];
    uint8_t body[12];
    uint8_t h[AIC_RECORD_HASH_LEN];
    uint8_t tampered[12];
    aicu_seal_writer_t w;
    int i;

    memset(&anc, 0, sizeof anc);
    memset(prev, 0, sizeof prev);

    aicu_seal_w_begin(&w, body, sizeof body);
    aicu_seal_w_u8(&w, 0x01);
    aicu_seal_w_u32be(&w, 42u);
    aicu_seal_chain_hash(prev, body, aicu_seal_w_len(&w), h);

    /* 正常：重算通过 */
    CHECK(aicu_seal_rehash_ok(prev, body, aicu_seal_w_len(&w), h) == AICU_SEAL_OK,
          "rehash ok on pristine body");

    /* 篡改 payload 一字节 → 判篡改 */
    memcpy(tampered, body, sizeof body);
    tampered[2] ^= 0x01;
    CHECK(aicu_seal_rehash_ok(prev, tampered, aicu_seal_w_len(&w), h) == AICU_SEAL_E_TAMPER,
          "rehash detects single-byte tamper");

    /* 变换 prev → 判篡改（链上下文也进哈希） */
    {
        uint8_t other_prev[AIC_RECORD_HASH_LEN];
        memset(other_prev, 0x5A, sizeof other_prev);
        CHECK(aicu_seal_rehash_ok(other_prev, body, aicu_seal_w_len(&w), h) == AICU_SEAL_E_TAMPER,
              "rehash detects wrong prev_hash");
    }

    /* 续链：锚点推进后，seq 与 prev 都对 → OK */
    memcpy(anc.chain_tail_hash, h, AIC_RECORD_HASH_LEN);
    anc.chain_tail_seq = 1u;
    anc.write_pointer = 1u;
    CHECK(aicu_seal_link_ok(2u, h, NULL, &anc) == AICU_SEAL_OK, "link ok: seq+1 and prev match");

    /* seq 跳号 */
    CHECK(aicu_seal_link_ok(4u, h, NULL, &anc) == AICU_SEAL_E_BREAK, "link rejects seq jump");
    CHECK(aicu_seal_link_ok(1u, h, NULL, &anc) == AICU_SEAL_E_BREAK, "link rejects seq reuse");

    /* prev 不接链尾 */
    {
        uint8_t bad_prev[AIC_RECORD_HASH_LEN];
        for (i = 0; i < AIC_RECORD_HASH_LEN; i++) bad_prev[i] = (uint8_t)(h[i] ^ 0xFF);
        CHECK(aicu_seal_link_ok(2u, bad_prev, NULL, &anc) == AICU_SEAL_E_BREAK,
              "link rejects prev mismatch");
    }

    /* 尾一致性：记录自带 hash 与锚点尾不一致 */
    {
        uint8_t bad_hash[AIC_RECORD_HASH_LEN];
        for (i = 0; i < AIC_RECORD_HASH_LEN; i++) bad_hash[i] = (uint8_t)(h[i] ^ 0x01);
        CHECK(aicu_seal_link_ok(2u, h, bad_hash, &anc) == AICU_SEAL_E_BREAK,
              "link rejects tail hash mismatch");
    }

    /* 参数防御 */
    CHECK(aicu_seal_link_ok(2u, h, NULL, NULL) == AICU_SEAL_E_ARG, "link arg guard");
    CHECK(aicu_seal_rehash_ok(prev, body, 4u, NULL) == AICU_SEAL_E_ARG, "rehash arg guard");
    CHECK(aicu_seal_advance(NULL, body, 4u, NULL, NULL) == AICU_SEAL_E_ARG, "advance arg guard");
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;

    printf("=== test_seal (impl/seal kernel) ===\n");

    test_writer();
    test_chain_hash_matches_reference();
    test_advance_and_persist();
    test_verify();

    printf("\n%d PASS / %d FAIL\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
