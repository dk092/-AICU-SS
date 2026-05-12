/** 待用场景
// aicu-ss/hal/aicu_features.h
#ifndef AIC_FEATURES_H
#define AIC_FEATURES_H

#include <stdint.h>

// ========== 预定义特征码模板 ==========

// 特征码1：心率异常早期预警
#define FEATURE_CODE_CARDIAC_EARLY  0x01
struct aic_feature_cfg FEATURE_CARDIAC_EARLY = {
    .type = AIC_FEAT_SLEW_RATE,
    .param1 = 0.5,  // 变化率阈值 (V/s)
    .param2 = 30.0  // 时间窗口 (s)
};

// 特征码2：体温持续微升（新冠早期）
#define FEATURE_CODE_FEVER_PERSIST  0x02
struct aic_feature_cfg FEATURE_FEVER_PERSIST = {
    .type = AIC_FEAT_DURATION,
    .param1 = 0.2,  // 温升幅度 (V)
    .param2 = 7200  // 持续时间 (s) = 2小时
};

// 特征码3：群体时空聚集性异常
#define FEATURE_CODE_CLUSTER_EVENT  0x03
struct aic_federation_cfg FEDERATION_CLUSTER_DETECT = {
    .correlation_threshold = 0.95  // 高相关性阈值
};

#endif
**/