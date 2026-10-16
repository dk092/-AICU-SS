// tests/test_framework.h — 最小单元测试框架（10 行量级）
//
// 无外部依赖（仅 stdio.h + math.h），不引入 CUnit/Unity 等重型框架。
// 设计目标：让 ss-sim 用 gcc 一条命令就能跑完所有测试。

#ifndef AIC_SS_TEST_H
#define AIC_SS_TEST_H

#include <stdio.h>
#include <math.h>

static int _tests_run = 0, _tests_pass = 0;

#define TEST_ASSERT(cond) do { _tests_run++; if (cond) _tests_pass++; \
    else printf("  FAIL: %s:%d: %s\n", __FILE__, __LINE__, #cond); } while(0)

#define TEST_ASSERT_NEAR(a, b, tol) TEST_ASSERT(fabsf((a) - (b)) <= (tol))

#define TEST_SUMMARY() printf("  %d/%d passed\n\n", _tests_pass, _tests_run)

#endif // AIC_SS_TEST_H
