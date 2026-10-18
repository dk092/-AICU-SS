// net_engine.h — AICU-SS 固件侧网络引擎层（specs/aicu_neuron_net.h v0.6 契约的第二实现）
//
// 职责：在 neuron_lif.c（LIF 神经元）+ synapse_mock.c（可编程模拟突触）的
// 多实例原语之上，实现 aic_net_* 网络契约——与 tools/ss-sim/ss_net.c 参考
// 实现逐行同语义（对拍基准），使 cert T7 候选判据获得多实现覆盖。
//
// 阶段：2026-10-18 固件网络层轮（README S12 剩余项）；设计注记见
// doc/AICU-SS-固件网络层设计注记-2026-10-18.md。本模块不进 specs/ 宪法
// （网络互连是应用层逻辑，宪法只管单神经元 + 单突触 + 连接契约声明）。
//
// 与 ss-sim 参考实现的差异（设计注记 §2，均在对拍 envelope 之外）：
//   1. 静态实例池（first-free）替代 malloc——固件语例，无分配失败路径；
//   2. add_neuron 即时初始化状态（ss-sim 惰性到首个 step）——行为等价；
//   3. 事件队列定容 1024，满则丢弃并诚实计数（ss-sim realloc 增长）；
//   4. 每步临时数组做结构体成员（ss-sim 每步 calloc）——零值语义靠显式清零。
//
// 本文件为纯 C（仅依赖 stdint.h 与 specs 头 + 本目录 HAL 头），不绑定 MCU 平台。

#ifndef FW_NET_ENGINE_H
#define FW_NET_ENGINE_H

#include <stdint.h>
#include "aicu_hal.h"            // 宪法统一入口（含 aicu_neuron_interface.h / aicu_synapse_interface.h / AIC_EXPORT）
#include "aicu_neuron_net.h"     // aic_net_* 契约声明 + aic_net_input + AIC_MAX_FANIN/OUT

#ifdef __cplusplus
extern "C" {
#endif

// ---- 容量（可 -D 覆盖；MCU 移植时调小以省 RAM）----
// 神经元上限对齐 ss-sim 的 AIC_NET_MAX_NEURONS=256（对拍要求同上限）；
// 单个 net 实例静态内存约 50KB（PC 参考构建可接受），实机移植应调小。
#ifndef AIC_FW_NET_MAX_NEURONS
#define AIC_FW_NET_MAX_NEURONS 256
#endif
#ifndef AIC_FW_NET_MAX_SYN
#define AIC_FW_NET_MAX_SYN 1024
#endif
#ifndef AIC_FW_NET_EV_CAP
#define AIC_FW_NET_EV_CAP 1024
#endif
// 并发网络实例数（cert T7 场景并发持有 ≤1：各场景顺序 create/destroy）
#ifndef AIC_FW_NET_POOL
#define AIC_FW_NET_POOL 2
#endif

// ---- 参考实现读回（诊断，非 specs 契约；与 ss-sim ss_net.h 同声明）----
// cert T7 经 dlsym 探测本符号做每神经元 spike 可见性；AIC_EXPORT 保证
// Windows DLL 导出表可见（2026-10-18 修复：PE 只导出显式 dllexport，
// 缺导出时 cert T7-1 呈现假 FAIL——见设计注记 §3）。
AIC_EXPORT int   aic_net_read_spike(aic_net *net, aic_neuron_id id);
AIC_EXPORT float aic_net_read_membrane(aic_net *net, aic_neuron_id id);

// ---- 固件侧实现层诊断（非契约，ss-sim 无对应符号）----
// 事件队列定容丢弃计数：突触事件入队时队列已满则丢弃并 +1。cert/对拍
// envelope 内恒 0（net_demo 硬断言）；非 0 即拓扑超出 AIC_FW_NET_EV_CAP，
// 调用方应调大容量或减少并发延迟事件——禁静默丢失。
AIC_EXPORT int aic_fw_net_dropped_events(aic_net *net);

#ifdef __cplusplus
}
#endif

#endif // FW_NET_ENGINE_H
