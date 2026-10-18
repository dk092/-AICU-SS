// net_demo.c — 固件网络层 PC 对拍 demo（net_engine：aic_net_* 第二实现）
//
// 目的：在 PC 上对固件侧 aic_net_* 实现做语义硬断言 + 数字打印，与 ss-sim
// 参考实现对拍。场景镜像 cert-suite 的 t7_fanin_summation（tools/cert-suite/
// cert_runner.c），数字基准 = ss-sim 参考实现（Linux 记录，2026-10-18
// Windows 导出修复后复测逐位一致）：
//   T7-1 物理面（突触时间总和）：n0=416 / n1=1038（5000 步，weight=7）
//   T7-2 分级放行面：权威单独 83 / 权威+佐证 200（1000 步）
//   T7-3 平权误报面（反向）：纯佐证 0
//   T7-4 主源失效漏报面（反向）：失效权威单独 83 / 佐证+失效权威 200
// 另：delay 语义（镜像 test_network_delay 的 ±5 步窗口）与 API 健全性。
//
// 编译：由 firmware Makefile 的 `net` 目标静态链接（-DAIC_STATIC）。
// 退出码：0=全过，1=存在 FAIL（供冒烟矩阵判定）。

#include <stdio.h>
#include "net_engine.h"

static int g_fail = 0;
static int g_check = 0;

#define CHECK(cond, ...) do { \
    g_check++; \
    if (!(cond)) { \
        printf("  [FAIL] "); \
        printf(__VA_ARGS__); \
        printf("\n"); \
        g_fail++; \
    } \
} while (0)

// cert T7 同款 cfg（tau=0.01 / threshold=2.0 / dt=0.001 / v_rest=0）
static const struct aic_neuron_cfg T7_CFG = {
    .tau = 0.01f, .threshold = 2.0f, .reset_level = 0.0f,
    .dt = 0.001f, .v_rest = 0.0f
};

// ---- T7-1 物理面：突触时间总和（T7 判据本质，不受分级影响）----
// n0 经 weight=7 突触驱动 n1；n0 持续 2.8V 反复 spike，突触事件经时间
// 总和注入无外部输入的 n1 → n1 累加 EPSP 越阈。
static void scenario_t71_physical(void) {
    printf("  T7-1 物理面（突触时间总和）\n");
    aic_net *net = aic_net_create();
    CHECK(net != NULL, "aic_net_create 返回 NULL");
    if (!net) return;
    aic_neuron_id id0 = aic_net_add_neuron(net, &T7_CFG);   // 1-based 句柄
    aic_neuron_id id1 = aic_net_add_neuron(net, &T7_CFG);
    CHECK(id0 != AIC_NET_INVALID_ID && id1 != AIC_NET_INVALID_ID && id0 != id1,
          "add_neuron 句柄无效或冲突（id0=%u id1=%u）", (unsigned)id0, (unsigned)id1);
    CHECK(aic_net_connect(net, id0, id1, 7, 0.0f) == 1,
          "aic_net_connect(id0→id1, w=7) 失败");

    int n0_spikes = 0, n1_spikes = 0, set_ok = 1;
    struct aic_net_input vin = { .target = id0, .voltage = 2.8f,
                                 .priority = 255, .source_id = 0 };
    const int STEPS = 5000;
    for (int s = 0; s < STEPS; s++) {
        if (aic_net_set_input(net, &vin) != 1) set_ok = 0;   // 汇总断言，勿虚增计数
        aic_net_step(net, 0.001f);
        if (aic_net_read_spike(net, id0)) n0_spikes++;
        if (aic_net_read_spike(net, id1)) n1_spikes++;
    }
    CHECK(set_ok, "set_input 在有效 net 上应始终返回 1");
    printf("    n0 驱动 %d 次 spike；n1 经突触时间总和 spike %d 次（ss-sim 基准 416/1038）\n",
           n0_spikes, n1_spikes);
    CHECK(n0_spikes == 416 && n1_spikes == 1038,
          "T7-1 数字偏离 ss-sim 基准：n0=%d（应 416）n1=%d（应 1038）", n0_spikes, n1_spikes);
    CHECK(aic_fw_net_dropped_events(net) == 0,
          "事件队列丢弃计数应恒 0（对拍 envelope 内）");
    aic_net_destroy(net);
}

// ---- T7 分级裁定面单场景驱动器（镜像 cert t7_run_inputs）----
static int run_inputs(const struct aic_net_input *ins, int n_ins,
                      int sid, int healthy) {
    aic_net *n = aic_net_create();
    if (!n) return -1;
    aic_neuron_id id = aic_net_add_neuron(n, &T7_CFG);
    if (id == AIC_NET_INVALID_ID) { aic_net_destroy(n); return -1; }
    if (sid >= 0) aic_net_set_authority_health(n, (uint8_t)sid, healthy);
    int sp = 0;
    const int STEPS = 1000;                 // cert T7_ARB_STEPS 同值
    for (int s = 0; s < STEPS; s++) {
        for (int k = 0; k < n_ins; k++) {
            struct aic_net_input in = ins[k];
            in.target = id;
            if (aic_net_set_input(n, &in) != 1) { /* 由调用方 set_ok 汇总 */ }
        }
        aic_net_step(n, 0.001f);
        if (aic_net_read_spike(n, id)) sp++;
    }
    aic_net_destroy(n);
    return sp;
}

// ---- T7-2/3/4 分级裁定面（外部输入门控）----
static void scenario_t72_34_arbitration(void) {
    printf("  T7-2/3/4 分级裁定面（外部输入门控）\n");
    struct aic_net_input auth = { .voltage = 2.8f, .priority = 255, .source_id = 1 };
    struct aic_net_input corr = { .voltage = 2.8f, .priority = 0,   .source_id = 2 };

    // T7-2 分级放行面：权威单独 → 触发；权威+佐证 → 触发
    int sp_auth = run_inputs(&auth, 1, 1, 1);
    struct aic_net_input both[2] = { auth, corr };
    int sp_both = run_inputs(both, 2, 1, 1);
    printf("    放行面：权威单独 %d / 权威+佐证 %d（ss-sim 基准 83/200）\n", sp_auth, sp_both);
    CHECK(sp_auth == 83 && sp_both == 200,
          "T7-2 数字偏离：单独=%d（应 83）合并=%d（应 200）", sp_auth, sp_both);

    // T7-3 平权误报面（反向约束）：纯佐证 → 不得触发
    int sp_corr = run_inputs(&corr, 1, -1, 1);
    printf("    误报面（反向）：纯佐证 %d（ss-sim 基准 0）\n", sp_corr);
    CHECK(sp_corr == 0, "T7-3 纯佐证应被压制：sp=%d（应 0）", sp_corr);

    // T7-4 主源失效漏报面（反向约束）：权威失效 → 降级平权 → 仍触发
    int sp_dead = run_inputs(&auth, 1, 1, 0);
    int sp_corr_dead = run_inputs(both, 2, 1, 0);
    printf("    漏报面（反向）：失效权威单独 %d / 佐证+失效权威 %d（ss-sim 基准 83/200）\n",
           sp_dead, sp_corr_dead);
    CHECK(sp_dead == 83 && sp_corr_dead == 200,
          "T7-4 数字偏离：单独=%d（应 83）合并=%d（应 200）", sp_dead, sp_corr_dead);
}

// ---- delay 语义（镜像 test_network_delay：±5 步窗口）----
// n0 自 step 100 起持续 2.8V 驱动；n1 仅经延迟突触注入。
// delay=0.05s = 50 步 @1ms，n1 首 spike 应比 delay=0 晚约 50 步。
static int run_delay(float delay_s) {
    aic_net *net = aic_net_create();
    if (!net) return -2;
    aic_neuron_id id0 = aic_net_add_neuron(net, &T7_CFG);
    aic_neuron_id id1 = aic_net_add_neuron(net, &T7_CFG);
    if (id0 == AIC_NET_INVALID_ID || id1 == AIC_NET_INVALID_ID
        || aic_net_connect(net, id0, id1, 7, delay_s) != 1) {
        aic_net_destroy(net);
        return -2;
    }
    int first1 = -1;
    const int STEPS = 1000;
    for (int s = 0; s < STEPS; s++) {
        if (s >= 100) {
            struct aic_net_input vin = { .target = id0, .voltage = 2.8f,
                                         .priority = 255, .source_id = 0 };
            if (aic_net_set_input(net, &vin) != 1) { aic_net_destroy(net); return -2; }
        }
        aic_net_step(net, 0.001f);
        if (first1 < 0 && aic_net_read_spike(net, id1)) first1 = s;
    }
    aic_net_destroy(net);
    return first1;
}

static void scenario_delay(void) {
    printf("  delay 语义（事件队列 + round(delay/dt)）\n");
    int f0 = run_delay(0.0f);
    int fd = run_delay(0.05f);
    printf("    n1 首 spike 步：delay=0 → %d；delay=0.05s → %d（差应 ≈50，窗口 ±5）\n", f0, fd);
    CHECK(f0 > 0 && fd > 0, "delay 场景应均产生 spike：f0=%d fd=%d", f0, fd);
    CHECK(fd - f0 >= 45 && fd - f0 <= 55,
          "delay=0.05s 应晚约 50 步：实测差 %d（窗口 [45,55]）", fd - f0);
}

// ---- API 健全性（句柄 / 钳制 / 拒绝路径 / 池复用）----
static void scenario_api(void) {
    printf("  API 健全性（句柄 / 钳制 / 拒绝路径 / 池复用）\n");
    aic_net *net = aic_net_create();
    CHECK(net != NULL, "create 失败");
    if (!net) return;

    // 1-based 句柄
    aic_neuron_id id0 = aic_net_add_neuron(net, &T7_CFG);
    aic_neuron_id id1 = aic_net_add_neuron(net, &T7_CFG);
    CHECK(id0 == 1 && id1 == 2, "句柄应 1-based 连续：id0=%u id1=%u",
          (unsigned)id0, (unsigned)id1);

    // 连接 + 权重查询
    CHECK(aic_net_connect(net, id0, id1, 7, 0.0f) == 1, "connect 失败");
    CHECK(aic_net_get_weight(net, id0, id1) == 7, "get_weight 应返回 7");
    CHECK(aic_net_get_weight(net, id1, id0) == 0, "反向无连接应返回 0");

    // 权重钳制 [−7,+7]（用干净神经元对：get_weight 首匹配语义，同 ss-sim）
    aic_neuron_id id2 = aic_net_add_neuron(net, &T7_CFG);
    aic_neuron_id id3 = aic_net_add_neuron(net, &T7_CFG);
    CHECK(id2 == 3 && id3 == 4, "追加句柄应连续：id2=%u id3=%u",
          (unsigned)id2, (unsigned)id3);
    CHECK(aic_net_connect(net, id2, id3, 99, 0.0f) == 1, "connect(id2→id3,+99) 失败");
    CHECK(aic_net_get_weight(net, id2, id3) == 7, "+99 应钳制到 +7");
    CHECK(aic_net_connect(net, id3, id2, -99, 0.0f) == 1, "connect(id3→id2,−99) 失败");
    CHECK(aic_net_get_weight(net, id3, id2) == -7, "−99 应钳制到 −7");

    // 越界拒绝
    CHECK(aic_net_connect(net, id0, 99, 7, 0.0f) == 0, "越界 post 应拒绝");
    CHECK(aic_net_connect(net, 0, id1, 7, 0.0f) == 0, "无效 pre(0) 应拒绝");
    CHECK(aic_net_add_neuron(NULL, &T7_CFG) == AIC_NET_INVALID_ID, "NULL net 应拒绝");
    CHECK(aic_net_add_neuron(net, NULL) == AIC_NET_INVALID_ID, "NULL cfg 应拒绝");

    // 外部输入：越界 target 拒绝；step 消费后清零
    struct aic_net_input in = { .target = id0, .voltage = 1.0f,
                                .priority = 0, .source_id = 0 };
    CHECK(aic_net_set_input(net, &in) == 1, "有效 set_input 应返回 1");
    struct aic_net_input bad = in;
    bad.target = 99;
    CHECK(aic_net_set_input(net, &bad) == 0, "越界 target 应拒绝");

    // 输入缓冲容量 = AIC_MAX_FANIN(8)：填满后第 9 条拒绝，step 后可再设
    aic_net *n2 = aic_net_create();
    CHECK(n2 != NULL, "第二个 create 失败（池容量应 ≥2）");
    if (n2) {
        aic_neuron_id id = aic_net_add_neuron(n2, &T7_CFG);
        CHECK(id != AIC_NET_INVALID_ID, "n2 add_neuron 失败");
        int set_ok = 1;
        for (int k = 0; k < AIC_MAX_FANIN; k++) {
            struct aic_net_input t = { .target = id, .voltage = 0.1f,
                                       .priority = 0, .source_id = 0 };
            if (aic_net_set_input(n2, &t) != 1) set_ok = 0;
        }
        CHECK(set_ok, "前 8 条输入应全部接受（容量=fan-in 上限）");
        struct aic_net_input overflow = { .target = id, .voltage = 0.1f,
                                          .priority = 0, .source_id = 0 };
        CHECK(aic_net_set_input(n2, &overflow) == 0, "第 9 条应拒绝");
        aic_net_step(n2, 0.001f);                          // 消费清零
        CHECK(aic_net_set_input(n2, &overflow) == 1, "step 消费后应可再设");
        aic_net_destroy(n2);
    }

    // fan-in 上限 8：同一 post 第 9 条连接拒绝
    aic_net *n3 = aic_net_create();
    CHECK(n3 != NULL, "第三个 create 失败");
    if (n3) {
        aic_neuron_id pre[9];
        int add_ok = 1;
        for (int k = 0; k < 9; k++) {
            pre[k] = aic_net_add_neuron(n3, &T7_CFG);
            if (pre[k] == AIC_NET_INVALID_ID) add_ok = 0;
        }
        aic_neuron_id post = aic_net_add_neuron(n3, &T7_CFG);
        CHECK(add_ok && post != AIC_NET_INVALID_ID, "n3 加 10 神经元应全部成功");
        int conn_ok = 1;
        for (int k = 0; k < 8; k++)
            if (aic_net_connect(n3, pre[k], post, 1, 0.0f) != 1) conn_ok = 0;
        CHECK(conn_ok, "前 8 条 fan-in 连接应成功");
        CHECK(aic_net_connect(n3, pre[8], post, 1, 0.0f) == 0,
              "第 9 条 fan-in 应拒绝（AIC_MAX_FANIN=8）");
        aic_net_destroy(n3);
    }

    // 读回：越界句柄安全默认值
    CHECK(aic_net_read_spike(net, 99) == 0, "越界 read_spike 应返回 0");
    CHECK(aic_net_read_membrane(net, 99) == 0.0f, "越界 read_membrane 应返回 0");

    aic_net_destroy(net);   // 先释放主实例，池测试才能占满

    // 池复用：destroy 后 first-free 应还同一槽；销毁后句柄安全（ss-sim 为 UAF）
    aic_net *p1 = aic_net_create();
    CHECK(p1 != NULL, "池内 create 应成功");
    aic_net_destroy(p1);
    aic_net *p2 = aic_net_create();
    CHECK(p2 == p1, "销毁后槽位应可复用（first-free）");
    aic_net_destroy(p2);
    CHECK(aic_net_read_spike(p2, 1) == 0, "销毁后 read_spike 应安全返回 0");
    CHECK(aic_net_set_input(p2, &in) == 0, "销毁后 set_input 应安全拒绝");
    CHECK(aic_fw_net_dropped_events(p2) == 0, "销毁后诊断应安全返回 0");

    // 池耗尽：持有 AIC_FW_NET_POOL 个实例后，再 create 应返回 NULL
    aic_net *hold[AIC_FW_NET_POOL];
    int hold_ok = 1;
    for (int k = 0; k < AIC_FW_NET_POOL; k++) {
        hold[k] = aic_net_create();
        if (!hold[k]) hold_ok = 0;
    }
    CHECK(hold_ok, "池容量内的 create 应全部成功");
    CHECK(aic_net_create() == NULL, "池耗尽后 create 应返回 NULL（诚实失败）");
    for (int k = 0; k < AIC_FW_NET_POOL; k++)
        if (hold[k]) aic_net_destroy(hold[k]);
}

int main(void) {
    printf("==== 固件网络层 PC 对拍 demo（net_engine：aic_net_* 第二实现）====\n");
    scenario_t71_physical();
    scenario_t72_34_arbitration();
    scenario_delay();
    scenario_api();
    printf("\n==== 汇总：%d/%d 通过，%s ====\n",
           g_check - g_fail, g_check, g_fail == 0 ? "全部 PASS" : "存在 FAIL");
    return g_fail == 0 ? 0 : 1;
}
