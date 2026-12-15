// test_bus_handler.c — 主仓 impl/bus/ 单元测试（纯 C99）。
//
// 覆盖三件纯函数：
//   1. hex 编解码（含大小写、奇数长度、缓冲不足）
//   2. 指令 token 归一（精确全等；重点回归：DISARM 不得被当成 ARM）
//   3. 事件 → JSON（键顺序与 bus-protocol.md 一致，逐字节比对）
#include "aicu_bus_handler.h"

#include <stdio.h>
#include <string.h>

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, msg) do { \
    if (cond) { g_pass++; } \
    else { g_fail++; printf("FAIL  %s  (line %d)\n", (msg), __LINE__); } \
} while (0)

/* ================= 1. hex ================= */
static void test_hex(void) {
    uint8_t bin[4] = { 0x00, 0x0F, 0xA5, 0xFF };
    char hex[9];
    uint8_t back[4];
    char buf[4];

    CHECK(aicu_bus_hex(bin, 4, hex, sizeof hex) == 8, "hex len 8");
    CHECK(strcmp(hex, "000fa5ff") == 0, "hex lowercase output");

    CHECK(aicu_bus_hex(bin, 0, hex, sizeof hex) == 0, "hex of empty is empty");
    CHECK(hex[0] == '\0', "hex empty terminates");

    CHECK(aicu_bus_hex(bin, 4, buf, sizeof buf) == -1, "hex rejects small buffer");

    CHECK(aicu_bus_unhex("000fa5ff", 8, back, sizeof back) == 4, "unhex len 4");
    CHECK(memcmp(back, bin, 4) == 0, "unhex round-trip");

    /* 大写也接受 */
    CHECK(aicu_bus_unhex("000FA5FF", 8, back, sizeof back) == 4, "unhex accepts uppercase");
    CHECK(memcmp(back, bin, 4) == 0, "unhex uppercase round-trip");

    CHECK(aicu_bus_unhex("000fa5f", 7, back, sizeof back) == -1, "unhex rejects odd length");
    CHECK(aicu_bus_unhex("000fa5zz", 8, back, sizeof back) == -1, "unhex rejects non-hex");
    CHECK(aicu_bus_unhex("000fa5ff", 8, back, 3) == -1, "unhex rejects small buffer");

    /* 32 字节哈希 → 64 字符 */
    {
        uint8_t h[32];
        char hx[65];
        int i;
        for (i = 0; i < 32; i++) h[i] = (uint8_t)i;
        CHECK(aicu_bus_hex(h, 32, hx, sizeof hx) == 64, "hex 32B -> 64 chars");
        CHECK(strncmp(hx, "0001020304050607", 16) == 0, "hex 32B prefix");
    }
}

/* ================= 2. token ================= */
static void test_token(void) {
    aicu_cmd_t c;

    CHECK(aicu_bus_cmd_token("SET_MODE", 8, &c) == 0 && c == CMD_SET_MODE, "token SET_MODE");
    CHECK(aicu_bus_cmd_token("SET_THRESHOLD", 13, &c) == 0 && c == CMD_SET_THRESHOLD, "token SET_THRESHOLD");
    CHECK(aicu_bus_cmd_token("ARM", 3, &c) == 0 && c == CMD_ARM, "token ARM");
    CHECK(aicu_bus_cmd_token("DISARM", 6, &c) == 0 && c == CMD_DISARM, "token DISARM");
    CHECK(aicu_bus_cmd_token("PING", 4, &c) == 0 && c == CMD_PING, "token PING");

    CHECK(aicu_bus_cmd_token("1", 1, &c) == 0 && c == CMD_SET_MODE, "token decimal 1");
    CHECK(aicu_bus_cmd_token("4", 1, &c) == 0 && c == CMD_DISARM, "token decimal 4");
    CHECK(aicu_bus_cmd_token("0x03", 4, &c) == 0 && c == CMD_ARM, "token hex 0x03");
    CHECK(aicu_bus_cmd_token("0x04", 4, &c) == 0 && c == CMD_DISARM, "token hex 0x04");

    /* 🔴 回归：tomato 旧实现 strstr("ARM") 会先命中 "DISARM" 里的子串，把停用当启用。
     *    精确全等必须区分二者，且任何子串/前后缀都不得命中。 */
    CHECK(aicu_bus_cmd_token("DISARM", 6, &c) == 0 && c == CMD_DISARM,
          "REGRESSION: DISARM resolved as DISARM, never ARM");

    CHECK(aicu_bus_cmd_token("XARM", 4, &c) == -1, "token rejects XARM (suffix only)");
    CHECK(aicu_bus_cmd_token("DISAR", 5, &c) == -1, "token rejects prefix DISAR");
    CHECK(aicu_bus_cmd_token("disarm", 6, &c) == -1, "token is case-sensitive");
    CHECK(aicu_bus_cmd_token("", 0, &c) == -1, "token rejects empty");
    CHECK(aicu_bus_cmd_token("NOPE", 4, &c) == -1, "token rejects unknown");
    CHECK(aicu_bus_cmd_token("ARM", 3, NULL) == -1, "token arg guard");

    /* 名称往返 */
    CHECK(strcmp(aicu_bus_cmd_name(CMD_SET_MODE), "SET_MODE") == 0, "cmd_name SET_MODE");
    CHECK(strcmp(aicu_bus_cmd_name(CMD_DISARM), "DISARM") == 0, "cmd_name DISARM");
    CHECK(aicu_bus_cmd_name((aicu_cmd_t)0x7F) == NULL, "cmd_name unknown -> NULL");
}

/* ================= 3. evt -> JSON ================= */
static void test_evt_json(void) {
    aicu_evt_record_t e;
    char out[256];
    char expect[256];
    char hash_hex[65];
    int n, i;

    memset(&e, 0, sizeof e);
    e.event = EVT_DISTURBANCE;
    e.source = SRC_PIR;
    e.intensity = 0.8f;
    e.device_ts = 1234567890123ULL;
    e.sealed = 1;
    for (i = 0; i < 32; i++) e.hash[i] = (uint8_t)i;
    aicu_bus_hex(e.hash, 32, hash_hex, sizeof hash_hex);

    /* 期望串照抄 tomato HttpEventsApi::_serializeEvent 的格式（键名/顺序/小数位） */
    n = snprintf(expect, sizeof expect,
                 "{\"event\":%u,\"source\":%u,\"intensity\":%.3f,"
                 "\"device_ts\":%llu,\"sealed\":%s,\"hash\":\"%s\"}",
                 (unsigned)e.event, (unsigned)e.source, (double)e.intensity,
                 (unsigned long long)e.device_ts, "true", hash_hex);

    {
        int got = aicu_bus_evt_to_json(&e, out, sizeof out);
        CHECK(got == n, "json length matches reference format");
        CHECK(strcmp(out, expect) == 0, "json byte-identical to reference");
        CHECK(strstr(out, "\"intensity\":0.800") != NULL, "intensity 3 decimals");
        CHECK(strstr(out, "\"sealed\":true") != NULL, "sealed true renders true");
        CHECK(strstr(out, "\"hash\":\"000102") != NULL, "hash hex prefix");
    }

    /* sealed=0 → false */
    e.sealed = 0;
    CHECK(aicu_bus_evt_to_json(&e, out, sizeof out) > 0, "json with sealed=false ok");
    CHECK(strstr(out, "\"sealed\":false") != NULL, "sealed false renders false");

    /* 全 0 哈希不省略字段：仍 64 个 '0' */
    memset(e.hash, 0, sizeof e.hash);
    CHECK(aicu_bus_evt_to_json(&e, out, sizeof out) > 0, "json with zero hash ok");
    {
        const char *p = strstr(out, "\"hash\":\"");
        CHECK(p != NULL, "hash key present");
        if (p) {
            p += 8;
            CHECK(strncmp(p, "0000000000000000", 16) == 0, "zero hash still 64 zeros");
            CHECK(p[64] == '"', "zero hash field well terminated");
        }
    }

    /* 缓冲不足 */
    CHECK(aicu_bus_evt_to_json(&e, out, 20) == -1, "json rejects small buffer");
    CHECK(aicu_bus_evt_to_json(NULL, out, sizeof out) == -1, "json arg guard evt");
    CHECK(aicu_bus_evt_to_json(&e, NULL, sizeof out) == -1, "json arg guard out");
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;

    printf("=== test_bus_handler (impl/bus pure helpers) ===\n");

    test_hex();
    test_token();
    test_evt_json();

    printf("\n%d PASS / %d FAIL\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
