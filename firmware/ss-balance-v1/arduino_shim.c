// arduino_shim.c — Arduino API 的 PC 端实现
// 硬件交互委托给 hal_mock，时间用虚拟累加器（不阻塞）

#include "arduino_shim.h"
#include <stdlib.h>
#include <string.h>
#include <time.h>

// 全局 mock 状态指针（由 arduino_mock_init 设置）
bal_mock_state *_mock_state = NULL;

// 虚拟时间（毫秒）
static unsigned long _virtual_time_ms = 0;

// 初始化 mock 状态指针
void arduino_mock_init(bal_mock_state *mock) {
    _mock_state = mock;
    _virtual_time_ms = 0;
}

// ---- Serial 实现 ----

static int serial_begin(unsigned long baud) {
    (void)baud;
    return 0;
}

static void serial_printf(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
}

static void serial_print(const char *s) {
    printf("%s", s ? s : "(null)");
}

static void serial_println(const char *s) {
    printf("%s\n", s ? s : "(null)");
}

MockSerial Serial = {
    .begin   = serial_begin,
    .printf  = serial_printf,
    .print   = serial_print,
    .println = serial_println
};

// ---- 数字 IO ----

void pinMode(uint8_t pin, uint8_t mode) {
    (void)pin;
    (void)mode;
    // mock 不需要设置模式
}

void digitalWrite(uint8_t pin, uint8_t val) {
    if (!_mock_state) return;
    hal_mock_digital_write(_mock_state, pin, val);
}

uint8_t digitalRead(uint8_t pin) {
    if (!_mock_state) return 0;
    return hal_mock_digital_read(_mock_state, pin);
}

// ---- 模拟 IO ----

int analogRead(uint8_t pin) {
    if (!_mock_state) return 0;
    return hal_mock_analog_read(_mock_state, pin);
}

void analogReadResolution(int bits) {
    if (!_mock_state) return;
    if (bits < 1 || bits > 16) bits = 12;
    _mock_state->analog_resolution = bits;
}

// ---- 时间（虚拟，不阻塞）----

void delay(unsigned long ms) {
    _virtual_time_ms += ms;
}

void delayMicroseconds(unsigned int us) {
    _virtual_time_ms += (us + 999) / 1000; // 微秒转毫秒累加
}

unsigned long millis(void) {
    return _virtual_time_ms;
}

unsigned long micros(void) {
    return _virtual_time_ms * 1000;
}

// ---- 工具函数 ----

long random(long min_v, long max_v) {
    if (min_v >= max_v) return min_v;
    long range = max_v - min_v;
    return min_v + (rand() % range);
}

float map(long x, long in_min, long in_max, long out_min, long out_max) {
    return (float)(x - in_min) * (out_max - out_min) / (float)(in_max - in_min) + out_min;
}

float constrain(float x, float lo, float hi) {
    if (x < lo) return lo;
    if (x > hi) return hi;
    return x;
}

float min_f(float a, float b) { return (a < b) ? a : b; }
float max_f(float a, float b) { return (a > b) ? a : b; }
