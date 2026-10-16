# ss-sim 单元测试

参考实现自身的正确性自证。cert-suite 是"外部验证"（动态加载 + 宪法接口），这里是"内部验证"（直接链接源码 + 内部状态验证）。

## 目录结构

| 文件 | 作用 |
|------|------|
| `test_framework.h` | 10 行最小测试框架（`TEST_ASSERT` / `TEST_ASSERT_NEAR` / `TEST_SUMMARY`） |
| `test_neuron.c` | LIF 神经元行为测试（稳态 / spike 计数 / reset / 阈值下零发放） |
| `test_synapse.c` | 突触权重钳制测试（边界值 + init 钳制） |
| `test_ringbuf.c` | 环形缓冲区测试（创建销毁 / push / 溢出不崩溃） |
| `run_tests.c` | 测试入口（`#include` 三个被测 .c，静态链接） |

## 构建与运行

```bash
cd tools/ss-sim
gcc -I ../../specs tests/run_tests.c ss_neuron.c ss_synapse.c ss_ringbuf.c -lm -o run_tests
./run_tests
# 预期：全部测试 PASS
```

或者用 Makefile：

```bash
cd tools/ss-sim
make test
```

## 测试清单

### test_neuron.c（4 组）
| 测试 | 验证点 |
|------|--------|
| test_lif_steady_state | feed_input(2.5V) 稳态 membrane ≈ 2.5V |
| test_lif_spike_count | feed_input(3.0V) 1s 内 spike 次数在理论范围内 |
| test_lif_reset | spike 后 membrane ≈ reset_level |
| test_lif_no_spike_below_threshold | 1V < threshold(2V) 全程零 spike |

### test_synapse.c（4 组）
| 测试 | 验证点 |
|------|--------|
| test_syn_weight_clamp_positive | +100 → +7 |
| test_syn_weight_clamp_negative | -100 → -7 |
| test_syn_weight_boundary | +7 保持 / +8 钳到 +7 / -7 保持 / -8 钳到 -7 |
| test_syn_init_clamp | init 时超范围 weight 正确钳制 |

### test_ringbuf.c（3 组）
| 测试 | 验证点 |
|------|--------|
| test_ringbuf_create_destroy | create → 非空 → destroy → 不崩溃 |
| test_ringbuf_push_read | push 事件返回 0（成功） |
| test_ringbuf_overflow | push 50000 事件不崩溃（容量 ≈ 43690） |

## 设计说明

- **单文件链接方案**：`run_tests.c` 直接 `#include` 三个被测 `.c`，不需要额外的头文件或链接步骤。
- **float 而非 double**：所有断言用 `TEST_ASSERT_NEAR`（内部 `fabsf`）以匹配宪法接口的 float 类型。
- **与 cert-suite 的区别**：cert-suite 是黑盒（只看 HAL 接口），单元测试是白盒（可直接测试内部函数和状态）。两者互补。
