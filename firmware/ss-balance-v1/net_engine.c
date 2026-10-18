// net_engine.c — AICU-SS 固件侧网络引擎层实现（aic_net_* 契约第二实现）
//
// 实现 net_engine.h 声明的全部函数。语义基准 = tools/ss-sim/ss_net.c 的
// aic_net_* 参考实现（缺口 B 落地）——本文件逐函数对齐，差异仅限设计注记
// §2 记录的四项（静态池 / 即时 init / 定容事件队列 / 成员化临时数组），
// 全部落在对拍 envelope 之外。
//
// 标定约定（与 ss_net.c 一致）：
//   - 外部电压 → 电流 I = v / tau（读状态 cfg.tau，≤0 钳 1.0）；
//   - 突触注入 = weight × unit_current，unit_current 契约不携带，取默认
//     AIC_NET_DEFAULT_UNIT_CURRENT=100.0f（与 ss_net_run 电流标度一致：
//     100 A/单位权重 ≈ 0.1 V/步膜电位 kicks，与外部驱动同量级）；
//   - EPSP 按膜时间常数指数衰减（禁每步清零，协作指南坑 #7）；
//   - delay：到期 = step + 1 + round(delay/dt)（固有 1-step 传播）。

#include "net_engine.h"
#include "neuron_lif.h"     // aic_lif_state / aic_lif_init_state / aic_lif_step / aic_lif_read
#include "synapse_mock.h"   // aic_syn_state / aic_syn_init_state / aic_syn_inject
#include <string.h>         // memset

// 契约未携带 unit_current，取默认（ss_net.c 同值同注释）
#define AIC_NET_DEFAULT_UNIT_CURRENT 100.0f

// 固件侧连接记录（与 ss-sim struct ss_syn_node 同字段；0-based 内部索引）
struct aic_fw_syn {
    int     pre_id;
    int     post_id;
    int8_t  weight;
    float   unit_current;
    float   delay;
};

// 网络实例（ss-sim 的 struct aic_net_impl 对应物；静态池承载）
struct aic_fw_net {
    int   in_use;                        // 池占用标记（0=空闲）
    // ---- 拓扑 ----
    int   neuron_count;                  // 已加入神经元数（add 次序）
    int   synapse_count;                 // 已建立连接数
    // ---- 运行时状态（add_neuron 即时初始化；cfg 单副本存于状态内）----
    aic_lif_state      neurons[AIC_FW_NET_MAX_NEURONS];
    struct aic_fw_syn  synapses[AIC_FW_NET_MAX_SYN];
    float              fanin[AIC_FW_NET_MAX_NEURONS];    // 突触后电流（按 tau 衰减，跨步持久）
    int                last_fire[AIC_FW_NET_MAX_NEURONS]; // 上一步是否 spike（读回用）
    // ---- 突触延迟事件队列（定容；满则丢弃 + 诚实计数）----
    int    ev_post[AIC_FW_NET_EV_CAP];
    float  ev_amt[AIC_FW_NET_EV_CAP];
    int    ev_due[AIC_FW_NET_EV_CAP];
    int    ev_count;
    int    ev_dropped;
    int    engine_step;                  // 累计步数（delay 到期判定基准）
    // ---- 外部输入累积缓冲 + 权威源健康表 ----
    int                 input_count;
    struct aic_net_input input_buf[AIC_MAX_FANIN];       // 容量 = 单步 fan-in 上限
    uint8_t             authority_health[256];           // 默认全 1（失效是显式事件）
    // ---- 每步临时（成员化：免 4KB+ 栈压与堆抖动；ss-sim 每步 calloc，
    //      零值语义在本实现靠每步显式 memset 保证）----
    float step_input[AIC_FW_NET_MAX_NEURONS];
    int   auth_ok[AIC_FW_NET_MAX_NEURONS];
    int   auth_dead[AIC_FW_NET_MAX_NEURONS];
    int   fire_count[AIC_FW_NET_MAX_NEURONS];
};

// 静态实例池（first-free）。单实例约 50KB .bss（PC 参考构建；MCU 移植用
// -D 调小容量宏）。零初始化 = 空闲槽。
static struct aic_fw_net g_net_pool[AIC_FW_NET_POOL];

#define FW(anet) ((struct aic_fw_net *)(anet))

// 句柄有效性：必须是池内槽且 in_use。ss-sim 直接强转（销毁后是 UAF）；
// 固件侧销毁即清零，销毁后的句柄落到本检查返回安全默认值。
static struct aic_fw_net *fw_net_slot(aic_net *anet) {
    if (!anet) return NULL;
    for (int i = 0; i < AIC_FW_NET_POOL; i++) {
        if ((aic_net *)&g_net_pool[i] == anet && g_net_pool[i].in_use)
            return &g_net_pool[i];
    }
    return NULL;
}

aic_net *aic_net_create(void) {
    for (int i = 0; i < AIC_FW_NET_POOL; i++) {
        if (!g_net_pool[i].in_use) {
            memset(&g_net_pool[i], 0, sizeof(g_net_pool[i]));   // 清零复用槽
            g_net_pool[i].in_use = 1;
            // 权威源健康表默认全健康（分级裁定设计注记 §3 决策 1：
            // 失效是显式事件，默认信任避免「忘设健康表 = 全聋」陷阱）
            memset(g_net_pool[i].authority_health, 1,
                   sizeof(g_net_pool[i].authority_health));
            return (aic_net *)&g_net_pool[i];
        }
    }
    return NULL;   // 池耗尽（cert 并发 ≤1，不触达；见设计注记 §2 决策 1）
}

void aic_net_destroy(aic_net *anet) {
    struct aic_fw_net *im = fw_net_slot(anet);
    if (!im) return;                 // 无效/已销毁句柄：无害返回（ss-sim 为 UAF）
    memset(im, 0, sizeof(*im));      // 整槽清零 = 释放（in_use 归 0）
}

aic_neuron_id aic_net_add_neuron(aic_net *anet, const struct aic_neuron_cfg *cfg) {
    struct aic_fw_net *im = fw_net_slot(anet);
    if (!im || !cfg) return AIC_NET_INVALID_ID;
    int idx = im->neuron_count;                       // 0-based 内部索引
    if (idx >= AIC_FW_NET_MAX_NEURONS) return AIC_NET_INVALID_ID;
    // dt 归一化（与 ss-sim ss_net_init_states 同式；init_state 内亦有兜底）
    float dt = cfg->dt;
    if (dt <= 0.0f) dt = 0.001f;
    // 即时初始化状态（ss-sim 惰性到首个 step；行为等价——cfg 无添加后
    // 修改 API，init 确定性；mismatch 注入次序两侧一致：按 add 顺序）
    aic_lif_init_state(&im->neurons[idx], cfg, dt);
    im->neuron_count++;
    return (aic_neuron_id)(idx + 1);                  // 1-based 句柄（0 留作 INVALID_ID）
}

int aic_net_connect(aic_net *anet, aic_neuron_id pre, aic_neuron_id post,
                    int8_t weight, float delay) {
    struct aic_fw_net *im = fw_net_slot(anet);
    if (!im) return 0;
    // 句柄 1-based → 索引 0-based
    if (pre < 1 || pre > im->neuron_count
        || post < 1 || post > im->neuron_count) return 0;
    int pre_i = (int)pre - 1, post_i = (int)post - 1;
    // fan-in / fan-out 宪法上限（与 AIC_MAX_FANIN/OUT 对齐）
    int fanin = 0, fanout = 0;
    for (int j = 0; j < im->synapse_count; j++) {
        if (im->synapses[j].post_id == post_i) fanin++;
        if (im->synapses[j].pre_id == pre_i)   fanout++;
    }
    if (fanin >= AIC_MAX_FANIN || fanout >= AIC_MAX_FANOUT) return 0;
    // 权重钳制 [−7,+7]（与 loader / synapse_mock 一致）
    if (weight > AIC_SYN_WEIGHT_MAX) weight = AIC_SYN_WEIGHT_MAX;
    if (weight < AIC_SYN_WEIGHT_MIN) weight = AIC_SYN_WEIGHT_MIN;
    if (im->synapse_count >= AIC_FW_NET_MAX_SYN) return 0;   // 定容（ss-sim 无此限）
    struct aic_fw_syn *n = &im->synapses[im->synapse_count++];
    n->pre_id = pre_i; n->post_id = post_i; n->weight = weight;
    n->unit_current = AIC_NET_DEFAULT_UNIT_CURRENT;   // 契约未传 unit_current，取默认
    n->delay = delay;
    return 1;
}

int8_t aic_net_get_weight(aic_net *anet, aic_neuron_id pre, aic_neuron_id post) {
    struct aic_fw_net *im = fw_net_slot(anet);
    if (!im) return 0;
    int pre_i = (pre >= 1) ? (int)pre - 1 : -1;
    int post_i = (post >= 1) ? (int)post - 1 : -1;
    for (int j = 0; j < im->synapse_count; j++) {
        if (im->synapses[j].pre_id == pre_i && im->synapses[j].post_id == post_i)
            return im->synapses[j].weight;
    }
    return 0;
}

int aic_net_set_input(aic_net *anet, const aic_net_input *in) {
    struct aic_fw_net *im = fw_net_slot(anet);
    if (!im || !in) return 0;
    if (in->target < 1 || in->target > im->neuron_count) return 0;
    if (im->input_count >= AIC_MAX_FANIN) return 0;   // 缓冲容量 = 单步 fan-in 上限
    im->input_buf[im->input_count++] = *in;            // 累积，aic_net_step 消费后清零
    return 1;
}

void aic_net_set_authority_health(aic_net *anet, uint8_t source_id, int healthy) {
    struct aic_fw_net *im = fw_net_slot(anet);
    if (!im) return;
    im->authority_health[source_id] = (uint8_t)(healthy ? 1 : 0);
}

// 推进一个积分步（与 ss_net.c aic_net_step 逐段同构）
int aic_net_step(aic_net *anet, float dt) {
    struct aic_fw_net *im = fw_net_slot(anet);
    if (!im || dt <= 0.0f) return 0;
    int n = im->neuron_count;
    if (n <= 0) return 0;

    int step = im->engine_step;

    // 1. 外部输入电压裁定（分级裁定设计注记 §2）：逐步门控，仅外部输入受
    //    裁定——突触事件是物理量、保持平权可加（T7 时间总和不受影响）。
    //     第一遍：按 target 统计健康/失效权威输入数（priority==255=权威，
    //             契约 v0.6；其余含 0=佐证；中间值 1..254 二值化，诚实保留）
    //     第二遍：门控求和——权威在场→放行全部（主源+佐证均可触发）；
    //             权威全失效→降级平权放行（防全聋）；纯佐证→压制（误报面）
    //    零值语义：ss-sim 每步 calloc 天然为零，本实现显式 memset 等价。
    memset(im->step_input, 0, sizeof(float) * (size_t)n);
    memset(im->auth_ok,     0, sizeof(int)   * (size_t)n);
    memset(im->auth_dead,   0, sizeof(int)   * (size_t)n);
    for (int k = 0; k < im->input_count; k++) {
        uint16_t t = im->input_buf[k].target;
        if (t < 1 || t > (uint16_t)n) continue;
        if (im->input_buf[k].priority != 255) continue;      // 佐证不参与权威统计
        if (im->authority_health[im->input_buf[k].source_id]) im->auth_ok[t - 1]++;
        else                                                  im->auth_dead[t - 1]++;
    }
    for (int k = 0; k < im->input_count; k++) {
        uint16_t t = im->input_buf[k].target;
        if (t < 1 || t > (uint16_t)n) continue;
        if (im->auth_ok[t - 1] > 0 || im->auth_dead[t - 1] > 0)
            im->step_input[t - 1] += im->input_buf[k].voltage;
    }
    im->input_count = 0;

    // 2. 突触后电流按膜时间常数指数衰减（Euler：fanin *= 1 - dt/tau）
    for (int i = 0; i < n; i++) {
        float tau = im->neurons[i].cfg.tau;
        if (tau <= 0.0f) tau = 1.0f;
        float decay = 1.0f - dt / tau;
        if (decay < 0.0f) decay = 0.0f;   // dt > tau 时一步耗尽
        im->fanin[i] *= decay;
    }
    // 2b. 处理到期突触延迟事件（C6 扩展：delay 最小实现）
    int w = 0;
    for (int e = 0; e < im->ev_count; e++) {
        if (im->ev_due[e] == step) {
            im->fanin[im->ev_post[e]] += im->ev_amt[e];
        } else {
            if (w != e) {
                im->ev_post[w] = im->ev_post[e];
                im->ev_amt[w]  = im->ev_amt[e];
                im->ev_due[w]  = im->ev_due[e];
            }
            w++;
        }
    }
    im->ev_count = w;

    // 3. 跑一步（外部电压 / tau + fanin 直接进膜电位积分器；与 ss_net_step 同式）
    memset(im->fire_count, 0, sizeof(int) * (size_t)n);
    int fires = 0;
    for (int i = 0; i < n; i++) {
        float tau = im->neurons[i].cfg.tau;
        if (tau <= 0.0f) tau = 1.0f;
        float i_in = im->step_input[i] / tau + im->fanin[i];
        aic_lif_step(&im->neurons[i], i_in);
        im->fire_count[i] = im->neurons[i].spiked ? 1 : 0;
        im->last_fire[i] = im->fire_count[i];               // 读回用
        if (im->fire_count[i]) fires++;
    }

    // 4. push 本步 spike 的突触事件（含 delay；round(delay/dt) 步后注入）
    for (int j = 0; j < im->synapse_count; j++) {
        const struct aic_fw_syn *syn = &im->synapses[j];
        if (syn->pre_id >= 0 && syn->pre_id < n
            && syn->post_id >= 0 && syn->post_id < n
            && im->fire_count[syn->pre_id]) {
            // 与 ss-sim 同式：经突触状态算注入量（weight 已在 connect 钳制）
            struct aic_synapse_cfg scfg;
            scfg.weight       = syn->weight;
            scfg.unit_current = syn->unit_current;
            aic_syn_state tmp_state;
            aic_syn_init_state(&tmp_state, &scfg);
            float amt = aic_syn_inject(&tmp_state);
            int due = step + 1 + (int)(syn->delay / dt + 0.5f);   // round
            if (im->ev_count < AIC_FW_NET_EV_CAP) {
                im->ev_post[im->ev_count] = syn->post_id;
                im->ev_amt[im->ev_count]  = amt;
                im->ev_due[im->ev_count]  = due;
                im->ev_count++;
            } else {
                im->ev_dropped++;   // 定容丢弃 + 诚实计数（禁静默丢失）
            }
        }
    }

    im->engine_step++;
    return fires;
}

// ---- 参考实现读回（诊断，非契约；供 cert T7 / net_demo 每神经元可见性）----
int aic_net_read_spike(aic_net *anet, aic_neuron_id id) {
    struct aic_fw_net *im = fw_net_slot(anet);
    if (!im) return 0;
    if (id < 1 || id > im->neuron_count) return 0;
    return im->last_fire[id - 1];
}

float aic_net_read_membrane(aic_net *anet, aic_neuron_id id) {
    struct aic_fw_net *im = fw_net_slot(anet);
    if (!im) return 0.0f;
    if (id < 1 || id > im->neuron_count) return 0.0f;
    return aic_lif_read(&im->neurons[id - 1]);
}

// ---- 固件侧实现层诊断（非契约）----
int aic_fw_net_dropped_events(aic_net *anet) {
    struct aic_fw_net *im = fw_net_slot(anet);
    if (!im) return 0;
    return im->ev_dropped;
}
