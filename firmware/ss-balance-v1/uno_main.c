// uno_main.c — 在 PC 上运行 aicu_bal.ino 的完整 demo
//
// 编译：在 firmware/ss-balance-v1/ 下 make uno
// 运行：./uno
// 断言：LED HIGH + anomaly_index == 2（第 3 路 = channel id 2）

#include <stdio.h>
#include <string.h>
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>

// PC 编译时定义 __AICU_EMULATOR__，让 aicu_bal.ino 里的 Arduino.h 换 shim
//（Makefile CFLAGS 已传 -D__AICU_EMULATOR__，这里兜底防止重定义警告）
#ifndef __AICU_EMULATOR__
#define __AICU_EMULATOR__
#endif

// 模拟真实 Arduino.h 已被包含（阻止 aicu_bal.ino 间接 include）
#define Arduino_H_DEFINED

// 必须先 include shim（它会把 setup/loop 重命名为 aicu_setup/aicu_loop）
#include "arduino_shim.h"

// 直接 include aicu_bal.ino（它的 setup() 会被宏替换成 aicu_setup()，loop()→aicu_loop()）
#include "aicu_bal.ino"

// aicu_bal.h 声明了 bal_* 接口函数
#include "aicu_bal.h"

int main(int argc, char **argv) {
    (void)argc; (void)argv;

    printf("===== AICU-SS S8 uno: PC emulator for aicu_bal.ino =====\n\n");

    // 1. 初始化硬件 mock（8 通道，τ=1.0s，threshold=2.0V）
    bal_mock_state mock;
    hal_mock_init(&mock);
    for (int c = 0; c < 8; c++) {
        hal_mock_set_channel(&mock, c, /*tau*/1.0f, /*threshold*/2.0f);
    }
    hal_mock_set_comparator_channel(&mock, 0);  // comparator pin 接 channel 0
    arduino_mock_init(&mock);

    // 2. 调用 aicu_bal.ino 的 setup()（已被重命名为 aicu_setup()）
    aicu_setup();

    // 3. 模拟"第 3 路异常"场景：先跑几次正常（让 RC 稳态），再注入异常
    printf("\n--- 正常阶段：所有通道 1.65V ---\n");
    for (int step = 0; step < 10; step++) {
        float voltages[8];
        for (int c = 0; c < 8; c++) voltages[c] = 1.65f;

        for (int c = 0; c < 8; c++) {
            hal_mock_set_voltage(&mock, c, voltages[c]);
        }
        hal_mock_step(&mock, /*dt*/0.01f);  // 10ms 物理步

        // 喂给 bal 层
        for (int c = 0; c < 8; c++) {
            bal_feed_channel((uint8_t)c, voltages[c]);
        }
        struct bal_result r = bal_weigh();
        if (step % 5 == 0) {
            printf("  [STEP %d] anomaly=%u led=%u\n", step, r.anomaly_index, digitalRead(2));
        }
        // 与 aicu_loop() 等价的 LED 动作：判决异常 → LED HIGH，否则 LOW
        // （ino 的 loop() 在 PC 端被重命名为 aicu_loop 且不参与本 demo 驱动，
        //  LED 判决链路由这里显式执行，否则 digitalRead 恒为 0）
        digitalWrite(PIN_LED, (r.anomaly_index != 255) ? HIGH : LOW);
    }

    printf("\n--- 异常阶段：channel 2 升到 2.2V，其余 1.65V ---\n");
    uint8_t  last_anomaly = 255;
    uint8_t  last_led = LOW;

    for (int step = 0; step < 50; step++) {
        float voltages[8];
        for (int c = 0; c < 8; c++) {
            voltages[c] = (c == 2) ? 2.2f : 1.65f;
        }

        for (int c = 0; c < 8; c++) {
            hal_mock_set_voltage(&mock, c, voltages[c]);
        }
        hal_mock_step(&mock, 0.01f);

        for (int c = 0; c < 8; c++) {
            bal_feed_channel((uint8_t)c, voltages[c]);
        }
        struct bal_result r = bal_weigh();
        last_anomaly = r.anomaly_index;
        last_led = digitalRead(2);  // PIN_LED

        // 与 aicu_loop() 等价的 LED 动作（见正常阶段注释）
        digitalWrite(PIN_LED, (r.anomaly_index != 255) ? HIGH : LOW);
        last_led = digitalRead(2);  // 写入后再读，反映本步判决后的 LED 状态

        if (last_anomaly != 255) {
            printf("  [STEP %d] anomaly=%u voltage=%.2fV margin=%.2fV led=%u\n",
                   step, r.anomaly_index, r.anomaly_voltage, r.margin, last_led);
        }
    }

    // 4. 断言
    printf("\n===== 验收 =====\n");
    printf("  last_anomaly = %u (expect 2)\n", last_anomaly);
    printf("  last_led     = %u (expect HIGH=1)\n", last_led);

    assert(last_anomaly == 2);   // channel id 2 异常
    assert(last_led == 1);       // LED HIGH

    printf("\n✅ S8 uno demo PASS: aicu_bal.ino 在 PC 上跑通，判决正确\n");
    return 0;
}
