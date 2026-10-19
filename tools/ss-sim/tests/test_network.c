// tools/ss-sim/tests/test_network.c — ss_net 网络引擎层测试
//
// 测试项：
//   1. test_network_fanin_propagation — 2 神经元网络，验证 fan-in 能正确传播 spike
//
// 编译：由 run_tests.c 统一 include。

#include "test_framework.h"
#include "../ss_net.h"
#include "aicu_neuron_net.h"   // aic_net_* 契约声明 + aic_net_input

// 用 ss_net_init_states + ss_net_run 跑简单 2 神经元网络，验证 fan-in 传播正确
void test_network_fanin_propagation(void) {
    printf("  test_network_fanin_propagation\n");

    // 构造 2 神经元网络：神经元 0 → 神经元 1（weight=+7, unit_current=100.0）
    // 单位约定见 ss_net.c：100 A/单位权重 ≈ 0.1 V/步膜电位 kicks，与外部驱动同标度
    struct ss_net net;
    memset(&net, 0, sizeof(net));
    net.neuron_count  = 2;
    net.synapse_count = 1;

    struct aic_neuron_cfg cfgs[2] = {
        { .tau = 0.01f, .threshold = 2.0f, .reset_level = 0.0f, .dt = 0.001f },   // 神经元 0
        { .tau = 0.01f, .threshold = 0.5f, .reset_level = 0.0f, .dt = 0.001f }    // 神经元 1（threshold 低，更容易 spike）
    };
    net.neuron_cfgs = cfgs;

    struct ss_syn_node syns[1];
    syns[0].pre_id       = 0;
    syns[0].post_id      = 1;
    syns[0].weight       = 7;
    syns[0].unit_current = 100.0f;
    syns[0].delay        = 0.0f;
    net.synapses = syns;

    TEST_ASSERT(ss_net_init_states(&net) == 0);

    // 给神经元 0 喂阶跃 2.8V（肯定 spike），神经元 1 外部输入 0V（只能靠 fan-in spike）
    float input_fn(int nid, int step, float dt_s) {
        (void)dt_s;
        if (nid == 0 && (float)step * dt_s < 0.1f) return 2.8f;
        return 0.0f;
    }

    int fire_log[2000] = {0};  // 1000 步 × 2 神经元
    int spike_total[2] = {0};
    int total = ss_net_run(&net, 1000, 0.001f, input_fn, fire_log, spike_total);

    // 断言：
    // 1. 总 spike 数至少 2（神经元 0 肯定 spike 几次，神经元 1 也应该被 fan-in 触发）
    TEST_ASSERT(total >= 2);
    // 2. 神经元 0 有 spike
    TEST_ASSERT(spike_total[0] > 0);
    // 3. 神经元 1 也有 spike（证明 fan-in 传播了）
    TEST_ASSERT(spike_total[1] > 0);

    ss_net_free_states(&net);
}

// 完整 fan-in/fan-out 网络：4 输入 → 2 隐藏 → 1 输出
// 验证多层网络能正确传播 spike 到输出层
void test_network_multilayer(void) {
    printf("  test_network_multilayer\n");

    struct ss_net net;
    memset(&net, 0, sizeof(net));
    net.neuron_count  = 7;
    net.synapse_count = 10;

    // 所有神经元 threshold=2.0V
    // 注意：必须 ={0} 零初始化——否则 threshold_low / refractory_period /
    // rail_voltage / v_rest 等字段是栈垃圾，会被 aic_ss_neuron_init_state 读到，
    // 触发机制 A 滞回或不应期，导致神经元 spike 一次后锁死（跨平台未定义行为：
    // 本机 Windows 下 n5 因垃圾 threshold_low>0 被锁死 → spike_total[5]==0 →
    // 309/310 失败；Linux 因垃圾不同侥幸通过）。零初始化后行为确定且正确。
    struct aic_neuron_cfg cfgs[7] = {0};
    for (int i = 0; i < 7; i++) {
        cfgs[i].tau         = 0.01f;
        cfgs[i].threshold   = 2.0f;
        cfgs[i].reset_level = 0.0f;
        cfgs[i].dt          = 0.001f;
    }
    net.neuron_cfgs = cfgs;

    // 4 → 2 隐藏层（每个隐藏层接收全部 4 输入）
    // 2 → 1 输出层
    struct ss_syn_node syns[10] = {
        {0, 4, 3, 100.0f, 0.0f}, {1, 4, 2, 100.0f, 0.0f}, {2, 4, -3, 100.0f, 0.0f}, {3, 4, 1, 100.0f, 0.0f},
        {0, 5, -2, 100.0f, 0.0f}, {1, 5, 3, 100.0f, 0.0f}, {2, 5, 1, 100.0f, 0.0f}, {3, 5, 2, 100.0f, 0.0f},
        {4, 6, 4, 100.0f, 0.0f}, {5, 6, 4, 100.0f, 0.0f}
    };
    net.synapses = syns;

    TEST_ASSERT(ss_net_init_states(&net) == 0);

    // 给前 4 个输入神经元都喂 2.8V（足够 spike）
    float input_fn(int nid, int step, float dt_s) {
        (void)step; (void)dt_s;
        if (nid >= 0 && nid <= 3) return 2.8f;
        return 0.0f;
    }

    int spike_total[7] = {0};
    int total = ss_net_run(&net, 1000, 0.001f, input_fn, NULL, spike_total);

    // 断言：
    // 1. 输入层（0-3）都有 spike
    for (int i = 0; i < 4; i++) {
        TEST_ASSERT(spike_total[i] > 0);
    }
    // 2. 隐藏层（4-5）应该也有 spike（fan-in 求和应该超 threshold）
    TEST_ASSERT(spike_total[4] > 0);
    TEST_ASSERT(spike_total[5] > 0);
    // 3. 输出层（6）应该也有 spike（隐藏层 fan-in）
    TEST_ASSERT(spike_total[6] > 0);
    // 4. 总 spike 数合理（至少 7 个神经元各 spike 1 次以上）
    TEST_ASSERT(total >= 7);

    ss_net_free_states(&net);
}

// C6 扩展缺口 C：突触延迟语义验证
// 2 神经元网络（0→1），神经元 0 持续 2.8V 驱动自 step 100（稳定周期 spike），
// 神经元 1 仅接收延迟注入；验证 delay=0.05s（=50 步 @1ms）时神经元 1 首次
// spike 比 delay=0 晚约 50 步（允许 ±5），证明 delay 事件队列尊重连接延迟。
void test_network_delay(void) {
    printf("  test_network_delay\n");

    float input_fn(int nid, int step, float dt_s) {
        (void)dt_s;
        return (nid == 0 && step >= 100) ? 2.8f : 0.0f;
    }
    int run(float delay_s) {
        struct ss_net net;
        memset(&net, 0, sizeof(net));
        net.neuron_count  = 2;
        net.synapse_count = 1;
        struct aic_neuron_cfg cfgs[2] = {
            {.tau=0.01f, .threshold=2.0f, .reset_level=0.0f, .dt=0.001f},
            {.tau=0.01f, .threshold=2.0f, .reset_level=0.0f, .dt=0.001f}
        };
        net.neuron_cfgs = cfgs;
        struct ss_syn_node syn = {.pre_id=0, .post_id=1, .weight=7, .unit_current=100.0f, .delay=delay_s};
        net.synapses = &syn;
        if (ss_net_init_states(&net) != 0) return -2;
        int fire_log[2000] = {0};
        ss_net_run(&net, 1000, 0.001f, input_fn, fire_log, NULL);
        int first1 = -1;
        for (int s = 0; s < 1000; s++) if (fire_log[s*2+1]) { first1 = s; break; }
        ss_net_free_states(&net);
        return first1;
    }

    int f0 = run(0.0f);
    int fd = run(0.05f);
    TEST_ASSERT(f0 > 0);
    TEST_ASSERT(fd > 0);
    // delay=0.05s = 50 步 @1ms；神经元1首次spike应比delay=0晚约50步（允许±5）
    TEST_ASSERT(fd - f0 >= 45 && fd - f0 <= 55);
}

// 缺口 B 落地验证：aic_net_* 契约 API 端到端（1-based 句柄 + fan-in 时间总和 +
// 读回）。n0 经 weight=7 突触驱动 n1；n0 持续 2.8V 输入反复 spike，其突触事件
// 经时间总和注入无外部输入的 n1 → n1 累加 EPSP 越阈 spike（T7 本质）。
void test_aic_net_api(void) {
    printf("  test_aic_net_api\n");
    aic_net *net = aic_net_create();
    TEST_ASSERT(net != NULL);
    struct aic_neuron_cfg cfg = { .tau = 0.01f, .threshold = 2.0f,
                                 .reset_level = 0.0f, .dt = 0.001f, .v_rest = 0.0f };
    aic_neuron_id id0 = aic_net_add_neuron(net, &cfg);
    aic_neuron_id id1 = aic_net_add_neuron(net, &cfg);
    TEST_ASSERT(id0 != AIC_NET_INVALID_ID && id1 != AIC_NET_INVALID_ID);
    TEST_ASSERT(id0 != id1);                       // 1-based 句柄，互不冲突
    TEST_ASSERT(aic_net_connect(net, id0, id1, 7, 0.0f) == 1);
    TEST_ASSERT(aic_net_get_weight(net, id0, id1) == 7);
    TEST_ASSERT(aic_net_get_weight(net, id1, id0) == 0);   // 无反向连接
    TEST_ASSERT(aic_net_connect(net, id0, 99, 7, 0.0f) == 0);   // 越界拒绝
    int n0_spikes = 0, n1_spikes = 0;
    int set_ok = 1;
    struct aic_net_input vin = { .target = id0, .voltage = 2.8f, .priority = 255, .source_id = 0 };
    for (int s = 0; s < 5000; s++) {
        // set_input 每步累积、step 消费后清零——故须每步重设；返回值汇总断言，
        // 避免 5000 次 TEST_ASSERT 虚增计数（判定语义不变）。
        if (aic_net_set_input(net, &vin) != 1) set_ok = 0;
        aic_net_step(net, 0.001f);
        if (aic_net_read_spike(net, id0)) n0_spikes++;
        if (aic_net_read_spike(net, id1)) n1_spikes++;
    }
    TEST_ASSERT(set_ok);
    TEST_ASSERT(n0_spikes > 0);     // n0 被 2.8V 驱动 spike（sanity）
    TEST_ASSERT(n1_spikes > 0);     // n1 无外部输入，仅经 n0 突触 fan-in 时间总和越阈
    aic_net_destroy(net);
}

// #19 §6.5 分级裁定（设计注记 §5 例 1-6）：权威放行 / 权威+佐证 / 纯佐证压制 /
// 权威失效降级 / 降级下佐证有效 / 恢复健康后回到分级。单神经元网络，每步注入
// 一组输入（2.8V 单独即可驱动 spike——见 test_aic_net_api 的 416/5000 标定）。
void test_aic_net_arbitration(void) {
    printf("  test_aic_net_arbitration\n");

    // 在既有 net 上跑一个阶段：每步注入 ins[]（共 n_ins 条，target 补为 id），
    // 返回 spike 数；set_input 返回值经 *set_ok 汇总断言（避免热循环虚增计数）。
    int run_phase(aic_net *net, aic_neuron_id id,
                  const struct aic_net_input *ins, int n_ins,
                  int steps, int *set_ok) {
        int spikes = 0;
        for (int s = 0; s < steps; s++) {
            for (int k = 0; k < n_ins; k++) {
                struct aic_net_input in = ins[k];
                in.target = id;
                if (aic_net_set_input(net, &in) != 1) *set_ok = 0;
            }
            aic_net_step(net, 0.001f);
            if (aic_net_read_spike(net, id)) spikes++;
        }
        return spikes;
    }

    const int STEPS = 300;
    struct aic_net_input auth = { .voltage = 2.8f, .priority = 255, .source_id = 1 };
    struct aic_net_input corr = { .voltage = 2.8f, .priority = 0,   .source_id = 2 };
    struct aic_net_input both[2]  = { auth, corr };
    int ok = 1, sp = 0;

    // 例1：权威单独（源1健康）→ 放行 → spike
    aic_net *net = aic_net_create();
    TEST_ASSERT(net != NULL);
    struct aic_neuron_cfg cfg = { .tau = 0.01f, .threshold = 2.0f,
                                 .reset_level = 0.0f, .dt = 0.001f, .v_rest = 0.0f };
    aic_neuron_id id = aic_net_add_neuron(net, &cfg);
    TEST_ASSERT(id != AIC_NET_INVALID_ID);
    sp = run_phase(net, id, &auth, 1, STEPS, &ok);
    TEST_ASSERT(ok);
    TEST_ASSERT(sp > 0);
    aic_net_destroy(net);

    // 例2：权威+佐证 → 放行全部（合并 5.6V）→ spike 更快（总量多于单独）
    net = aic_net_create();
    TEST_ASSERT(net != NULL);
    id = aic_net_add_neuron(net, &cfg);
    TEST_ASSERT(id != AIC_NET_INVALID_ID);
    int sp_both = run_phase(net, id, both, 2, STEPS, &ok);
    TEST_ASSERT(ok);
    TEST_ASSERT(sp_both > sp);
    aic_net_destroy(net);

    // 例3：纯佐证（无任何权威输入）→ 压制 → 不 spike（平权误报面反向约束）
    net = aic_net_create();
    TEST_ASSERT(net != NULL);
    id = aic_net_add_neuron(net, &cfg);
    TEST_ASSERT(id != AIC_NET_INVALID_ID);
    sp = run_phase(net, id, &corr, 1, STEPS, &ok);
    TEST_ASSERT(ok);
    TEST_ASSERT(sp == 0);
    aic_net_destroy(net);

    // 例4：权威失效（源1标记不健康）→ 降级平权 → 仍 spike（防全聋）
    net = aic_net_create();
    TEST_ASSERT(net != NULL);
    id = aic_net_add_neuron(net, &cfg);
    TEST_ASSERT(id != AIC_NET_INVALID_ID);
    aic_net_set_authority_health(net, 1, 0);
    sp = run_phase(net, id, &auth, 1, STEPS, &ok);
    TEST_ASSERT(ok);
    TEST_ASSERT(sp > 0);
    aic_net_destroy(net);

    // 例6（同一 net 序列验证动态切换）：源1失效 → 权威+佐证降级放行 spike；
    // 恢复源1健康 → 切纯佐证 → 压制（门控随健康表动态回到分级）。
    net = aic_net_create();
    TEST_ASSERT(net != NULL);
    id = aic_net_add_neuron(net, &cfg);
    TEST_ASSERT(id != AIC_NET_INVALID_ID);
    aic_net_set_authority_health(net, 1, 0);                 // 源1失效
    sp = run_phase(net, id, both, 2, STEPS, &ok);            // 降级：佐证+失效权威有效
    TEST_ASSERT(ok);
    TEST_ASSERT(sp > 0);
    aic_net_set_authority_health(net, 1, 1);                 // 恢复源1健康
    sp = run_phase(net, id, &corr, 1, STEPS, &ok);           // 回到分级：纯佐证压制
    TEST_ASSERT(ok);
    TEST_ASSERT(sp == 0);
    aic_net_destroy(net);
}

void test_network_all(void) {
    printf("\n---- test_network ----\n");
    test_network_fanin_propagation();
    test_network_multilayer();
    test_network_delay();
    test_aic_net_api();
    test_aic_net_arbitration();
    TEST_SUMMARY();
}
