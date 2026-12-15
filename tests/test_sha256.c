// test_sha256.c — 数据驱动的 SHA-256 KAT 自证（主仓 impl/crypto 母版用）
//
// 判据来源：specs/kat/sha256-v1.txt（不内联硬编码期望值，避免测试与实现一起错）
// 比对规则按 KAT 文件 [format] 段：name / input_length_bytes / expected_sha256_hex 三项全等。
//
// 防"假绿"两道闸：
//   1. 向量条数下限（至少 10 条）—— KAT 被裁剪时直接失败，而不是少跑几条仍报绿
//   2. 必须命中分块边界组（len55/56/63/64/65/119/120）—— 只跑 ""/"abc" 不算通过
//
// 构建：tests/build.ps1（或 gcc -I ../impl/crypto test_sha256.c ../impl/crypto/sha256.c）
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "sha256.h"

#define MAX_INPUT 4096
#define LINE_MAX_LEN 2048
#define MIN_VECTORS 10

static const char *REQUIRED_NAMES[] = {
    "empty", "abc", "len55", "len56", "len63", "len64", "len65", "len119", "len120"
};
#define REQUIRED_COUNT (sizeof(REQUIRED_NAMES)/sizeof(REQUIRED_NAMES[0]))

static char *trim(char *s) {
    while (*s && isspace((unsigned char)*s)) s++;
    if (!*s) return s;
    char *e = s + strlen(s) - 1;
    while (e > s && isspace((unsigned char)*e)) *e-- = '\0';
    return s;
}

static int hexval(int c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

/* 把 KAT 的 input 字段解析为真实字节序列，返回字节数；失败返回 -1 */
static long parse_input(const char *raw, uint8_t *out, size_t cap) {
    char buf[LINE_MAX_LEN];
    strncpy(buf, raw, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';
    char *s = trim(buf);

    if (strncmp(s, "0x", 2) == 0 || strncmp(s, "0X", 2) == 0) {
        const char *h = s + 2;
        size_t n = strlen(h);
        if (n % 2 != 0 || n / 2 > cap) return -1;
        for (size_t i = 0; i < n / 2; i++) {
            int hi = hexval((unsigned char)h[i*2]);
            int lo = hexval((unsigned char)h[i*2+1]);
            if (hi < 0 || lo < 0) return -1;
            out[i] = (uint8_t)((hi << 4) | lo);
        }
        return (long)(n / 2);
    }

    if (s[0] == '"') {
        char *close = strchr(s + 1, '"');
        if (!close) return -1;
        *close = '\0';
        const char *lit = s + 1;
        size_t litlen = strlen(lit);
        /* "A" x 55 形式 */
        char *rest = trim(close + 1);
        if (*rest == 'x' || *rest == 'X') {
            long rep = strtol(trim(rest + 1), NULL, 10);
            if (rep < 0 || (size_t)rep * litlen > cap) return -1;
            for (long i = 0; i < rep; i++) memcpy(out + i * litlen, lit, litlen);
            return rep * (long)litlen;
        }
        if (litlen > cap) return -1;
        memcpy(out, lit, litlen);
        return (long)litlen;
    }
    return -1;
}

static void to_hex(const uint8_t *d, size_t n, char *out) {
    static const char *H = "0123456789abcdef";
    for (size_t i = 0; i < n; i++) { out[i*2] = H[d[i] >> 4]; out[i*2+1] = H[d[i] & 0x0F]; }
    out[n*2] = '\0';
}

int main(int argc, char **argv) {
    const char *kat = (argc > 1) ? argv[1] : "../specs/kat/sha256-v1.txt";
    FILE *f = fopen(kat, "r");
    if (!f) { fprintf(stderr, "KAT 文件打不开: %s\n", kat); return 2; }

    char line[LINE_MAX_LEN];
    int total = 0, pass = 0, fail = 0;
    int seen_required[REQUIRED_COUNT] = {0};
    int in_vectors = 1;   /* 无段标题时默认按向量区处理，兼容只含向量的裁剪版 KAT */

    while (fgets(line, sizeof(line), f)) {
        char *p = trim(line);
        if (!*p || *p == '#') continue;
        if (*p == '[') {                  /* 段标题：[format] / [vectors] */
            in_vectors = (strncmp(p, "[vectors]", 9) == 0);
            continue;
        }
        if (!in_vectors) continue;        /* [format] 等说明段内不含向量 */

        /* 四段：name | len | input | expected */
        char *bar1 = strchr(p, '|');
        if (!bar1) continue;
        *bar1 = '\0';
        char *bar2 = strchr(bar1 + 1, '|');
        if (!bar2) continue;
        *bar2 = '\0';
        char *bar3 = strchr(bar2 + 1, '|');
        if (!bar3) continue;
        *bar3 = '\0';

        char *name  = trim(p);
        char *len_s = trim(bar1 + 1);
        char *in_s  = trim(bar2 + 1);
        char *exp_s = trim(bar3 + 1);

        if (!*name || !*exp_s) continue;

        long declared = strtol(len_s, NULL, 10);
        uint8_t input[MAX_INPUT];
        long got = parse_input(in_s, input, sizeof(input));
        if (got < 0) {
            printf("[FAIL] %-14s 输入的 input 字段无法解析: %s\n", name, in_s);
            fail++; total++;
            continue;
        }

        uint8_t dg[SHA256_DIGEST_LEN];
        char hex[SHA256_DIGEST_LEN * 2 + 1];
        sha256(input, (size_t)got, dg);
        to_hex(dg, SHA256_DIGEST_LEN, hex);

        for (char *q = exp_s; *q; q++) *q = (char)tolower((unsigned char)*q);

        int ok_len = (got == declared);
        int ok_hash = (strcmp(hex, exp_s) == 0);
        total++;
        if (ok_len && ok_hash) {
            pass++;
            printf("[PASS] %-14s len=%-5ld %s\n", name, got, hex);
        } else {
            fail++;
            printf("[FAIL] %-14s len=%ld(声明 %ld) got=%s want=%s\n",
                   name, got, declared, hex, exp_s);
        }
        for (size_t i = 0; i < REQUIRED_COUNT; i++)
            if (strcmp(name, REQUIRED_NAMES[i]) == 0) seen_required[i] = 1;
    }
    fclose(f);

    printf("\n==== 合计 %d 条：通过 %d，失败 %d ====\n", total, pass, fail);

    int coverage_ok = 1;
    for (size_t i = 0; i < REQUIRED_COUNT; i++) {
        if (!seen_required[i]) { printf("[覆盖缺失] 未命中必需向量: %s\n", REQUIRED_NAMES[i]); coverage_ok = 0; }
    }
    if (total < MIN_VECTORS) { printf("[覆盖缺失] 只用 %d 条向量，低于下限 %d\n", total, MIN_VECTORS); coverage_ok = 0; }

    if (fail || !coverage_ok) { printf("结果：不通过\n"); return 1; }
    printf("结果：通过（SHA-256 KAT v1，含分块边界组）\n");
    return 0;
}
