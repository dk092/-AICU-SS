// ss_noise.h — 噪声/chatter 基线实验（ss-sim 扩展，非宪法）
//
// 定位：审计 F11 的落地——v2 延后计划 §5.2-5「噪声 chatter 基线实验
//       （±0.05V 跑 cert T2）」。与 --mismatch / --dual-threshold 同级：
//       只存在于 tools/ss-sim，不进 specs/，不动 cert 路径，默认关闭。
// 目的：为 v0.5 判据 T5b（threshold 邻域 ±0.05V 噪声下 spike 计数与无噪
//       参考偏差 ≤10%）提供实测校准数据——v2 §5.4 明确"必须先用 5.2-5
//       实测数据校准，不拍脑袋"。
// 协议：刺激与 cert T2 逐项一致（tau=0.01s / threshold=2.0V /
//       reset_level=0V / dt=0.001s / 1Hz 正弦 amp=1.15V offset=1.65V），
//       数据可直接回填 T5b 判据数值校准。

#ifndef SS_NOISE_H
#define SS_NOISE_H

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int          trials;      // 每组试验次数（>= 1，默认 20）
    float        noise_v;     // 输入高斯噪声标准差 (V，默认 0.05 = ±50mV)
    float        duration_s;  // 单次试验时长 (s，默认 5.0，对齐 cert T2)
    unsigned int seed;        // LCG 种子（默认 42，固定可复现）
} ss_noise_cfg_t;

// 跑完整基线实验（参考 + 输入噪声 + 制造公差 + 阈下稳定 + 组合场景），
// 打印统计表。返回 0 正常，< 0 参数错误。不改变任何 HAL 全局状态的持久语义
// （结束时会关闭 mismatch，恢复默认行为）。
int ss_noise_run(const ss_noise_cfg_t *cfg);

#ifdef __cplusplus
}
#endif

#endif // SS_NOISE_H
