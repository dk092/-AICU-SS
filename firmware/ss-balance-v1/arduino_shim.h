// arduino_shim.h — Arduino 兼容层（PC 端实现）
//
// 用法：
//   在 aicu_bal.ino 开头加：
//     #ifdef __AICU_EMULATOR__
//     #include "arduino_shim.h"
//     #define Arduino_H_DEFINED   // 阻止真实 Arduino.h 被后续代码间接引入
//     #else
//     #include <Arduino.h>
//     #endif
//   PC 编译时传 -D__AICU_EMULATOR__，Arduino 编译时不传

#ifndef ARDUINO_SHIM_H
#define ARDUINO_SHIM_H

#include <stdint.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdbool.h>
#include "hal_mock.h"

// Arduino.h 提供的宏
#define INPUT   0
#define OUTPUT  1
#define LOW     0
#define HIGH    1
#define PI      3.14159265358979
#define LED_BUILTIN 2

// Arduino 类型
typedef uint8_t  byte;
typedef uint16_t word;
typedef bool     boolean;

// Arduino Serial（printf 映射）
typedef struct {
    int (*begin)(unsigned long baud);
    void (*printf)(const char *fmt, ...);
    void (*print)(const char *s);
    void (*println)(const char *s);
} MockSerial;

// 全局 Serial 实例（直接 printf 到 stdout）
extern MockSerial Serial;

// 全局 mock 状态（arduino_shim 持有）
extern bal_mock_state *_mock_state;

// 必须先调用 arduino_mock_init 才能用 Arduino API
void arduino_mock_init(bal_mock_state *mock);

// Arduino API（PC 端实现）
void     pinMode(uint8_t pin, uint8_t mode);
void     digitalWrite(uint8_t pin, uint8_t val);
uint8_t  digitalRead(uint8_t pin);
int      analogRead(uint8_t pin);
void     analogReadResolution(int bits);
void     delay(unsigned long ms);
void     delayMicroseconds(unsigned int us);
unsigned long millis(void);
unsigned long micros(void);
long     random(long min_v, long max_v);
float    map(long x, long in_min, long in_max, long out_min, long out_max);
float    constrain(float x, float lo, float hi);
#undef min
#undef max
float    min_f(float a, float b);
float    max_f(float a, float b);

// 帮助：为了避免 aicu_bal.ino 里的 setup/loop 与 PC main 冲突
// 我们把 setup/loop 重命名为 aicu_setup/aicu_loop，uno_main.c 调用这两个
#define setup   aicu_setup
#define loop    aicu_loop

#endif // ARDUINO_SHIM_H
