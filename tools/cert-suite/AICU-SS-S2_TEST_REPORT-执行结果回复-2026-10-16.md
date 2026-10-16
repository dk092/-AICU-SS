# AICU-SS · S2_TEST_REPORT.md 执行结果回复

| 元信息  | 内容                                          |
| ---- | ------------------------------------------- |
| 日期   | 2026-10-16                                  |
| 环境   | Linux（Ubuntu 22.04，gcc 13.3.0，cmake 3.28.3） |
| 执行方  | AI 助手（云电脑任务清单执行）                            |
| 对应文档 | `tools/cert-suite/S2_TEST_REPORT.md`        |
| 仓库   | `gitee.com:chider/AICU-SS.git` @ `cae57b0`  |

---

## 1. 执行摘要

S2 报告云电脑任务清单的适用项已全部执行完毕。核心结论：

- **构建链跑通**：`make lib` / `make cert` 均成功；9/9 个 HAL 符号正确导出（`nm -D` 验证）。
- **认证结果 2/3**：T1 PASS、T3 PASS、**T2 FAIL**。根因是 `cert_runner.c` 的测试预期 bug，**不是 ss-sim 实现 bug**（已用独立数值模拟复算验证）。
- **补充验证新暴露 3 个 bug**：dt 硬编码导致 `--dt` 参数失真、CMakeLists 目标名冲突导致 CMake 路径完全不可用、Makefile 产出名与文档不一致。
- **累计 5 个待修 bug**，修复计划见 §6。

---

## 2. 云电脑任务清单执行情况（S2 报告步骤 1-8）

| 步骤 | 内容            | 状态 | 备注                                                                    |
| -- | ------------- | -- | --------------------------------------------------------------------- |
| 1  | git clone     | ✅  | SSH 方式失败（无密钥），回退 HTTPS 成功                                             |
| 2  | make lib      | ✅  | `libss-sim.so` 生成，零警告                                                 |
| 3  | make cert     | ✅  | 通过；**产出二进制名为 `cert` 而非文档所述 `cert-suite`**（bug #2），已建 symlink 后按文档命令运行 |
| 4  | 运行 cert-suite | ✅  | 2/3：T1 ✅ / T2 ❌ / T3 ✅                                                |
| 5  | 预期 3/3 全 PASS | ❌  | T2 FAIL                                                               |
| 6  | 记录实际 spike 间隔 | ✅  | dt=0.001 时间隔 24/20/17ms；另测 0.0005 与 0.002 两组                          |
| 7  | nm 符号检查       | ✅  | 9/9 导出为 T，无 U                                                         |
| 8  | T1-T3 输出贴回    | ✅  | 即本文件 + 项目任务评论记录                                                       |

§2 附加项：dt 敏感性测试 ✅（暴露 bug #3）；CMake 交叉验证 ❌ configure 失败（暴露 bug #4）。  
§4 Windows 交叉验证：N/A（无 MSVC，报告标可选）。

---

## 3. T1-T3 完整输出（dt=0.001，默认）

```
===== AICU-Ready Cert Suite v0.2 =====
加载被测实现: ./libss-sim.so
    ✅ aic_hal_init
    ✅ aic_hal_feed_input
    ✅ aic_hal_check_spike
    ✅ aic_hal_reset
    ✅ aic_hal_read_membrane
    ✅ aic_syn_hal_init
    ✅ aic_syn_hal_fire
    ✅ aic_syn_hal_get_weight
    ✅ aic_syn_hal_set_weight
  共 9 / 9 个符号已解析

--- T1 Threshold 行为验证 ---
[PASS] 超阈值 spike 延迟 11.0 ms (窗口 ≤ 50.0 ms)
[PASS] 低阈值 (1.6V < 2.0V) 零 spike（跑了 999 步）
  → T1 PASS (2/2)

--- T2 正弦刺激延迟验证 ---
  spike[0..1] 间隔 0.024s  误差 0.976s ⚠
  spike[1..2] 间隔 0.020s  误差 0.980s ⚠
  spike[2..3] 间隔 0.017s  误差 0.983s ⚠
  平均间隔误差 0.9797s
  → T2 FAIL (0/3)

--- T3 权重钳制验证 ---
[PASS] set_weight(+10) → get_weight() = +7
[PASS] set_weight(-10) → get_weight() = -7
[PASS] init(+20) → get_weight() = +7
[PASS] init(-20) → get_weight() = -7
  → T3 PASS (4/4)

===== 汇总 =====
通过: 2 / 3  ❌ 未达标
```

---

## 4. T2 失败根因分析（数值模拟已复算验证）

**结论：测试预期 bug，非实现 bug**（与 S2 报告 §4.3 预判方向一致，但实际间隔与报告预测的 0.5s 不同）。

`ss_neuron.c` 是标准 LIF：spike 后复位到 0V，输入只要仍高于 threshold，神经元就会以 ≈τ（10ms）时标反复充电再放电。T2 的正弦刺激（offset=1.65V, amplitude=1.15V, 1Hz）每周期约 0.4s 高于 2.0V 阈值，独立 Python 模拟结果与实测完全吻合：

- 5s 共 **125 个 spike**，每 1s 周期 **25 个**（burst 结构稳定）
- 前 6 个 spike 时刻：0.059 / 0.083 / 0.103 / 0.120 / 0.136 / 0.151 s
- 前 5 个间隔：24 / 20 / 17 / 16 / 15 ms（向峰值收敛，峰值处理论最小间隔 12.5ms）

`cert_runner.c` 的 `t2_sine_delay()` 期望「每秒 1 个 spike、间隔 1.0s（容差 0.1s）」，与 LIF 复位后再放电的物理行为矛盾。S2 报告预测的「0.5s 间隔」（每半周一次）同样不准确——复位后在阈值上方会持续重发。

**修复方向**：T2 判据改为验证 burst 结构（每周期 spike 数稳定性 / 首个 spike 越阈值后 ≤5τ 出现 / spike 只发生于输入高于阈值的时间窗），而非 1.0s 等间隔。

---

## 5. 补充验证结果

### 5.1 符号可见性（S2 步骤 7）

```
$ nm -D libss-sim.so | grep -E 'aic_hal|aic_syn_hal'
00000000000011e0 T aic_hal_check_spike
0000000000001150 T aic_hal_feed_input
0000000000001100 T aic_hal_init
0000000000001210 T aic_hal_read_membrane
00000000000011f0 T aic_hal_reset
0000000000001260 T aic_syn_hal_fire
0000000000001270 T aic_syn_hal_get_weight
0000000000001220 T aic_syn_hal_init
0000000000001280 T aic_syn_hal_set_weight
```

9/9 全部 `T`（text，已导出），无 `U`。

### 5.2 dt 敏感性测试（暴露 bug #3）

| `--dt`    | T1 spike 延迟 | T2 前 3 个间隔      | 汇总  |
| --------- | ----------- | --------------- | --- |
| 0.001（默认） | 11.0 ms     | 24 / 20 / 17 ms | 2/3 |
| 0.0005    | **5.5 ms**  | 15 / 12 / 10 ms | 2/3 |
| 0.002     | **22.0 ms** | 38 / 32 / 28 ms | 2/3 |

延迟随 `--dt` **线性缩放**。根因：宪法 `struct aic_neuron_cfg` 只有 tau/threshold/reset_level、**无 dt 字段**，`ss_neuron.c` 与 firmware `neuron_lif.c` 的 `aic_hal_init` 均把积分步长写死 `0.001f`。cert-suite 的 `--dt` 只改变刺激采样间隔和时间戳记录（`i*dt`），HAL 真实积分步长不变 → 所有时间测量按 dt 比例失真。

### 5.3 CMake 交叉验证（暴露 bug #4）

```
CMake Error at CMakeLists.txt:35 (add_executable):
  add_executable cannot create target "ss-sim" because another target with
  the same name already exists.
```

`CMakeLists.txt` 第 18 行 `add_library(ss-sim SHARED ...)` 与第 35 行 `add_executable(ss-sim ...)` 目标名冲突，configure 阶段直接失败，**CMake 构建路径完全不可用**（Windows 上 ss-sim.dll 与 ss-sim.exe 同样撞名）。

---

## 6. 发现的 bug 清单（5 个）

| # | 严重度      | 位置                                          | 问题                                                     | 修法                                           |
| - | -------- | ------------------------------------------- | ------------------------------------------------------ | -------------------------------------------- |
| 1 | **阻塞认证** | `cert_runner.c` `t2_sine_delay()`           | 期望 1.0s 等间隔，与 LIF 复位后再放电矛盾                             | 改判据为 burst 结构验证                              |
| 2 | 中        | `ss-sim/Makefile`                           | `cert` 目标产出 `cert`，文档全写 `cert-suite`；`clean` 漏删 `cert` | 统一输出名 `cert-suite`                           |
| 3 | 低        | `cert_runner.c` / `cert_stimulus.c`         | 缺 `#include <math.h>`（fabsf 隐式声明）；未使用变量 `f_t`          | 补 include、删变量                                |
| 4 | 中（设计级）   | `specs/aicu_neuron_interface.h` + 两个 HAL 实现 | 宪法无 dt 字段，积分步长硬编码 0.001f，`--dt` 失真                     | 宪法 `aic_neuron_cfg` 增加 `float dt`            |
| 5 | 中        | `ss-sim/CMakeLists.txt`                     | SHARED 库与 EXE 目标同名 `ss-sim`                            | EXE 改名 `ss-sim-app`（OUTPUT_NAME 保持 `ss-sim`） |

---

## 7. 下一步工作计划

1. 按 §6 清单修复 5 个 bug（spec / ss-sim / cert-suite / firmware / 文档同步更新）；
2. 双路径验收：Makefile 与 CMake 均构建，`./cert-suite --impl ./libss-sim.so` 输出 **3/3 全 PASS**、编译零警告；
3. dt 敏感性复测：修复后 T1 延迟应在 0.0005/0.001/0.002 三档 dt 下保持一致（≈11-13ms）；
4. 结果回贴本文件并同步项目任务记录。

---

# 附：修复执行结果（2026-10-16 20:25 更新）

§7 计划已全部执行完毕，**5 个 bug 全部修复，另清理 3 个顺带暴露的问题**，双路径验收通过。

## 修复清单（13 个文件，+117/-51 行）

| #  | 修复                                                                                                                                                   | 文件                                                                                                                                                            |
| -- | ---------------------------------------------------------------------------------------------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| 1  | T2 判据重写：由「间隔≈1.0s」改为三项物理不变量——**周期性**（每 1s 周期 spike 数极差 ≤2）、**响应延迟**（首个 spike 于输入越阈值后 ≤5τ）、**阈值因果**（spike 只发生于输入>threshold 的步，±1 步容差）                 | `tools/cert-suite/cert_runner.c`                                                                                                                              |
| 2  | Makefile 产出名统一：`cert`→`cert-suite`、`sim`→`ss-sim`（与 BUILD.md/README/clean 目标一致）                                                                      | `tools/ss-sim/Makefile`                                                                                                                                       |
| 3  | 补 `#include <math.h>`；删未使用变量 `f_t`                                                                                                                   | `cert_runner.c` / `cert_stimulus.c`                                                                                                                           |
| 4  | 宪法 `aic_neuron_cfg` 增加 `float dt` 字段；ss-sim 与 firmware 两个 HAL 实现改用 `cfg->dt`（≤0 回落 0.001）；cert-suite T1/T2 传入 `--dt`；net_load JSON 支持 `dt` 键；3 处文档同步 | `specs/aicu_neuron_interface.h`、`ss_neuron.c`、`firmware/.../neuron_lif.c`、`cert_runner.c`、`net_load.c`、ADR-001 / DEVELOPMENT_PLAN / PROTOTYPE_VALIDATION_PLAN |
| 5  | CMake 可执行目标改名 `ss-sim-app`（OUTPUT_NAME 保持 `ss-sim`），解决与 SHARED 库重名                                                                                   | `tools/ss-sim/CMakeLists.txt`                                                                                                                                 |
| +1 | 修复 `net_load.c:422` `cs_eof(cs)` 漏取地址（CMake 路径编译 app 层才暴露的真 bug）                                                                                     | `net_load.c`                                                                                                                                                  |
| +2 | 清理既往死代码/告警：`filled_synapses` 只写不读、`ss_ringbuf_read` 无调用方                                                                                             | `net_load.c` / `ss_ringbuf.c`                                                                                                                                 |
| +3 | `.gitignore` 增加构建产物（`ss-sim`、`cert-suite`、`build/`）                                                                                                  | `.gitignore`                                                                                                                                                  |

## 验收结果

**Makefile 路径**（`make clean && make all`）：

```
通过: 3 / 3  ✅ AICU-Ready        # 编译零警告
```

新 T2 输出：

```
--- T2 正弦刺激延迟验证 ---
[PASS] 周期性稳定：5 个周期 spike 数 25~25（极差 ≤ 2）
[PASS] 首个 spike 延迟 9.0 ms（输入越阈值后 ≤ 5τ = 50 ms）
[PASS] 全部 125 个 spike 均发生于输入 > threshold 的步（阈值因果成立）
  → T2 PASS (3/3)
```

**CMake 路径**（`cmake .. && cmake --build .`）：configure 通过、零警告，`./cert-suite --impl ./libss-sim.so` → **3/3 AICU-Ready**，`./ss-sim` 主程序正常加载内嵌 8 路天平网络。

**dt 一致性复测**（修复前 5.5/11/22ms 线性失真 → 修复后稳定）：

| `--dt` | T1 spike 延迟 | 汇总    |
| ------ | ----------- | ----- |
| 0.0005 | 12.0 ms     | 3/3 ✅ |
| 0.001  | 11.0 ms     | 3/3 ✅ |
| 0.002  | 10.0 ms     | 3/3 ✅ |

**结论：AICU-SS 现已达成 AICU-Ready（3/3），Makefile 与 CMake 双构建路径均可用。**

## 推送记录（2026-10-16 20:35）

- 提交：`b8d2e36`（`fix: 修复认证与构建链路 5 个 bug，cert-suite 达成 AICU-Ready 3/3`，14 文件 +121/-51）
- 已推送至 `gitee.com/chider/AICU-SS.git` `master` 分支（`cae57b0..b8d2e36`），远端 HEAD 已验证一致，本地工作区干净。
