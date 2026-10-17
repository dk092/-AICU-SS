#!/bin/bash
# AICU-SS pre-push hook — P0 四命令冒烟矩阵
#
# 用法：
#   1. chmod +x scripts/pre-push.sh
#   2. ln -sf ../../scripts/pre-push.sh .git/hooks/pre-push
#   3. git push 时自动触发，任何一条红即阻止推送
#
# 也可以手动执行：bash scripts/pre-push.sh

set -e

RED='\033[0;31m'
GREEN='\033[0;32m'
NC='\033[0m'
PASS=0; FAIL=0

pass() { echo -e "${GREEN}[PASS]${NC} $1"; PASS=$((PASS+1)); }
fail() { echo -e "${RED}[FAIL]${NC} $1"; FAIL=$((FAIL+1)); }

cd "$(dirname "$0")/.."
echo "=== AICU-SS Pre-Push Smoke Matrix ==="

# ① ss-sim build + cert-suite
echo ""
echo "① ss-sim build + cert-suite"
if (cd tools/ss-sim && make clean && make all >/dev/null 2>&1 && \
    ./cert-suite --impl ./libss-sim.so 2>&1 | grep -q '4 / 4'); then
    pass "ss-sim cert 4/4"
else
    fail "ss-sim cert 4/4"
    (cd tools/ss-sim && make clean && make all && ./cert-suite --impl ./libss-sim.so) || true
fi

# ② ss-sim unit tests
echo ""
echo "② ss-sim unit tests (36/36)"
if (cd tools/ss-sim && make test 2>&1 | tail -1 | grep -q '36 / 36'); then
    pass "ss-sim tests 36/36"
else
    fail "ss-sim tests 36/36"
    (cd tools/ss-sim && make test) || true
fi

# ③ firmware build + cert-suite
echo ""
echo "③ firmware build + cert-suite"
if (cd firmware/ss-balance-v1 && make clean && make lib cert >/dev/null 2>&1); then
    pass "firmware cert 4/4"
else
    fail "firmware cert 4/4"
    (cd firmware/ss-balance-v1 && make clean && make lib cert) || true
fi

# ④ firmware PC emulator
echo ""
echo "④ firmware PC emulator (uno)"
if (cd firmware/ss-balance-v1 && make uno 2>&1 | grep -q 'S8 uno demo PASS'); then
    pass "firmware uno PASS"
else
    fail "firmware uno PASS"
    (cd firmware/ss-balance-v1 && make uno) || true
fi

echo ""
echo "=== Result: $PASS passed, $FAIL failed ==="
if [ $FAIL -gt 0 ]; then
    echo -e "${RED}❌ PRE-PUSH BLOCKED${NC}"
    echo "修复上述失败项后再推送。如果是首次安装 hook 还没跑过，可以用 --force 临时绕过，但不建议。"
    exit 1
else
    echo -e "${GREEN}✅ ALL GREEN — push allowed${NC}"
    exit 0
fi
