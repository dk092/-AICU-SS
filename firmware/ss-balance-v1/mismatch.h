// mismatch.h — 固件参考实现的 Device Mismatch 模拟接口
//
// 与 tools/ss-sim/ss_neuron.c 的 mismatch 模块行为完全一致：
// 相同的 Box-Muller 高斯生成、相同的随机种子 → 相同的抖动序列，
// 方便 PC 模拟器和固件参考实现做一一对比。
//
// 不进 specs/ 宪法——制造公差是硬件层细节，宪法不知道它的存在。
// 默认关闭（enabled = 0），完全向后兼容。

#ifndef AIC_LIF_MISMATCH_H
#define AIC_LIF_MISMATCH_H

#include <stdint.h>
#include "neuron_lif.h"

// 开启制造公差模拟（tau 相对抖动、threshold mV 抖动、比较器失调 mV、reset 百分比）
// seed = 0 时用 time(NULL)，非 0 时固定种子用于复现
void aic_lif_set_mismatch(float tau_stddev, float threshold_mv,
                          float threshold_ov_mv, float reset_pct,
                          unsigned int seed);

// 内部：在 aic_lif_init_state 末尾调用，把抖动注入到 aic_lif_state
// （不进 specs/ 宪法，属于固件参考实现的扩展钩子）
void aic_lif_apply_mismatch(aic_lif_state *st);

#endif // AIC_LIF_MISMATCH_H
