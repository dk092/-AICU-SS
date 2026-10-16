# AICU-SS S7 多神经元 SNN 模式 — 验收执行结果回复

> 文件命名带日期与内容，方便其他 AI / 协作者快速定位。
> 验收对象：作者提交 `36b0a05 feat(S7): multi-neuron SNN mode (fan-in/fan-out)`
> 执行时间：2026-10-16 ｜ 执行人：验收代理（本地修复 + 双构建验证 + 推送）

---

## 0. 结论速览

| 协议项 | 结果 |
|---|---|
| 路径 1：`make clean && make all` | ✅ 通过（修复后零警告） |
| 路径 1：`./cert-suite --impl ./libss-sim.so` | ✅ **4/4 AICU-Ready**，T1–T4 数值与 S6 后完全一致 |
| 路径 1：`make test` | ✅ **36/36 全部通过**（含 network 13 断言，fan-in 传播断言成立） |
| 路径 2：legacy `--duration 5 --bpm 150` | ✅ 行为不变（8 路天平 + 全局单实例 + SPIKE #1 11.0ms + 150.3 bpm MATCH） |
| 路径 2：`--mode network` | ✅ 7 神经元全部 spike（输出 id=6：312；隐藏 id=4/5：91/130） |
| 路径 2：`--weight-file ...json` | ✅ 加载成功，各 neuron spike 统计与内嵌网络完全一致 |
| CMake 交叉构建 | ✅ 4/4 + 36/36（与 Make 一致） |

**S7 判定：通过（verification passed）**。但作者原提交**构建即失败且网络模式功能不成立**，共发现并修复 **6 个 bug**（含 2 个从未被调用方触发的潜伏 bug），修复后全部协议项通过。

---

## 1. 路径 1：向后兼容（cert-suite + 单元测试）

### 1.1 首轮构建即失败（bug #1）

```
$ make clean && make all
/usr/bin/ld: multiple definition of `aic_hal_init'; ss_neuron.c first defined here
... （9 个 aic_hal_* / aic_syn_hal_* + aic_ss_set_mismatch 全部双定义）
make: *** [Makefile:33: sim] Error 1
```

**根因**：作者用「单 TU 技巧」——`ss_net.c` 内部 `#include "ss_neuron.c" + "ss_synapse.c"` 以访问 static 多实例接口，因此 `ss_net.c` 所在翻译单元已导出全部 HAL 全局符号；而 Makefile `sim` 目标把 `$(HAL_SRCS)` 与 `$(NET_SRCS)` 同时编入同一二进制，符号重复定义。`ss_net.c` 文件头注释本身写明了该约束，但构建脚本没遵守。

**修复**：`sim` 目标只编 `$(APP_SRCS) $(NET_SRCS)`（HAL 源码保留在依赖列表中以保证增量重编）；CMake `ss-sim-app` 同步去掉 `ss_neuron.c`/`ss_synapse.c`。

### 1.2 run_tests.c 同类双 include（bug #2）

`tests/run_tests.c` 先 `#include "../ss_neuron.c"` / `"../ss_synapse.c"`，再 `#include "../ss_net.c"`（其内部又 include 这两个文件）——同一 TU 内双定义。修复：run_tests.c 改为只 include `ss_net.c`（自带 HAL）+ `ss_ringbuf.c`。

**根因防护**：给 `ss_neuron.c` / `ss_synapse.c` 加 include guard（`SS_NEURON_C` / `SS_SYNAPSE_C`）。单 TU 技巧下重复 include 是易犯错误，guard 让这类失误在编译期无害化；直接编译 .c 时宏未定义，行为不变。

### 1.3 修复后认证结果（数值零变化）

```
--- T1 Threshold 行为验证 ---
[PASS] 超阈值 spike 延迟 11.0 ms (窗口 ≤ 50.0 ms)
[PASS] 低阈值 (1.6V < 2.0V) 零 spike（跑了 999 步）
  → T1 PASS (2/2)

--- T2 正弦刺激延迟验证 ---
[PASS] 周期性稳定：5 个周期 spike 数 25~25（极差 ≤ 2）
[PASS] 首个 spike 延迟 9.0 ms（输入越阈值后 ≤ 5τ = 50 ms）
[PASS] 全部 125 个 spike 均发生于输入 > threshold 的步（阈值因果成立）
  → T2 PASS (3/3)

--- T3 权重钳制验证 --- → T3 PASS (4/4)
--- T4 参数合法性验证 --- → T4 PASS (10/10)

===== 汇总 =====
通过: 4 / 4  ✅ AICU-Ready
```

T1 11.0ms / T2 每周期 25 spike、延迟 9.0ms、125 spike 全因果 / T3 4/4 / T4 10/10——**与 S6 验收时的数值逐项一致**，向后兼容成立。

### 1.4 单元测试：首轮 network 4 条 FAIL → 功能 bug（bug #3）

```
---- test_network ----
  test_network_fanin_propagation
  FAIL: tests/test_network.c:53: spike_total[1] > 0     ← 协议点名必须成立的断言
  test_network_multilayer
  FAIL: tests/test_network.c:105/106/108                ← 隐藏层/输出层无 spike
```

其余四组保持历史水平：神经元 4/4 + 突触 10/10 + 环形 6/6 + mismatch 3/3（23/23）。

**根因（两层缺陷，均为功能级）**：

1. **标度失效**：`ss_net_run` 把突触电流 `weight × unit_current` 经 `× tau` 换算成电压后只注入一步——0.5~1.0 A × 0.01 s = **0.005~0.01 V** 有效输入，而神经元阈值是 0.5~2.0 V，差约 **两个数量级**；仿真器电流标度由输入路径确立（2.8 V → I = v/τ = 280 A），unit_current=1.0 A 相对该标度可忽略。
2. **无时间总和**：`fanin` 每步 `memset` 清零，单步脉冲耗尽即消失，LIF 神经元赖以工作的突触整合不存在。

数值验证：`spike_total[1]` 恒 0——后神经元在原作者设计下**永远不可能**被 fan-in 触发，network 模式整体不成立。

**修复（模型 + 标度双修）**：

- **模型**：fan-in 改为**突触后电流**，在 `ss_net_step` 中与外部输入电流相加后直接进膜积分器（`i_in = v/tau + fanin[i]`）；`ss_net_run` 每步末按膜时间常数做 Euler 衰减（`fanin *= 1 - dt/tau`），形成标准 EPSP + 时间总和。`ss_net_step` 签名增加 `const float *fanin` 参数（内部 API，仅 `ss_net_run` 调用）。
- **标度**：`unit_current` 重置到仿真器自身电流标度 **100.0 A/单位权重**（单个突触事件 ≈ 0.1 V/步膜电位 kicks，与外部驱动 0.28 V/步同量级；weight=7 单事件 700 A ≈ 0.7 V/步，不足以一次越过 2.0 V 阈值——需要多事件总和，这正是 LIF 应有行为）。涉及：`tests/test_network.c`、`main.c` 两个内嵌网络、`net_load.c` `DEFAULT_UNIT_CUR`、`examples/network_4in_2hid_1out.json`、`FORMAT.md` 示例与字段表（补单位约定说明）。

**修复后**：36/36 全部通过，fan-in 传播断言成立（神经元 1 被 0→1 突触驱动 spike），多层网络输入/隐藏/输出三层全部 spike。

---

## 2. 路径 2：网络模式

### 2.1 legacy 向后兼容（行为不变）

```
[加载] 使用内嵌默认网络 (8 路天平, legacy 全局单实例模式)
[ss_net] neurons=8  synapses=8
  SPIKE #1  t=0.011s  membrane=0.000V  v_in=2.80V
--- 仿真摘要 (legacy 单实例模式) ---
Duration: 5.0s  Steps: 5000  Total spikes: 13
Expected spikes (~150 bpm × 5.0s / 60): ~12
Detected avg interval: 0.399s → 150.3 bpm
✅ MATCH (AICU-SS neuron mirrors heart rate correctly)
```

与 v0.5.0 行为完全一致：8 路天平、全局单实例、SPIKE #1 11.0ms、150 bpm 镜像正确。

### 2.2 network 模式（fan-in/fan-out）

```
[加载] 使用内嵌 fan-in/fan-out 网络 (4in→2hid→1out)
[ss_net] neurons=7  synapses=10
--- 仿真摘要 (network fan-in/fan-out) ---
Duration: 5.0s  Steps: 5000  Total spikes: 1105
  neuron[0]: 143 spikes      ← 输入层
  neuron[1]: 143 spikes
  neuron[2]: 143 spikes
  neuron[3]: 143 spikes
  neuron[4]: 91 spikes       ← 隐藏层 id=4 ✅ 有 spike
  neuron[5]: 130 spikes      ← 隐藏层 id=5 ✅ 有 spike
  neuron[6]: 312 spikes      ← 输出层 id=6 ✅ 有 spike
```

7 个神经元各自 spike，隐藏层与输出层均被 fan-in 驱动。raster 显示清晰因果链：输入 0.011s → 隐藏5 0.025s → 隐藏4 0.037s → 输出6 0.038s（pre 先于 post，传播时延 ~1-2 步，物理合理）。

输入层 143 spike/5s 的定量核对：150 bpm 方波 HIGH 相 133 ms/拍，LIF 再放电周期 ≈13 ms（复位后 0.28 V/步起爬、漏电流随膜电位增长），(133-4)/13 ≈ 10 spike/拍 × 12.5 拍 ≈ 125，加相位边界效应 = 143 ✅。

### 2.3 JSON 权重加载（首轮失败 → bug #4）

首轮 `--weight-file` 直接 `[致命] 网络加载失败` 且 loader 无任何错误输出。排查发现 **`net_load.c` 的 `next_object_key` 在对象末尾遇到 `}` 时返回 NULL 但不消费 `}`**——`aicu_cfg`/`synapses` 分支的内层键循环退出后光标停在 `}` 上，外层数组循环遂把 `}` 当作下一个元素，`cs_expect('{')` 失败 → 静默 `return -1`。**任何含元素的权重文件都 100% 加载失败**。该 loader 自 v0.2 引入后从未有调用方触达（S7 前 main.c 无 `--weight-file` 分支、cert-suite 不用它、无对应单测）——典型潜伏 bug。

**修复**：`next_object_key` 对象耗尽时消费 `}` 再返回 NULL（顶层循环行为不受影响）；附带两项 hardening：`aicu_cfg` 比 `neurons` 长时的越界读防护、删除预扫描后误导性的死代码 `cs = cs_peek`（第 7 步实际从头重解析）。

**修复后**：加载成功，且各 neuron spike 统计与内嵌 network 模式**逐项一致**（143×4 / 91 / 130 / 312，总计 1105）——同一网络的两种加载路径结果相同，交叉验证成立。

---

## 3. 附带修复（协议外发现，均为低风险）

| # | 文件 | 问题 | 修复 |
|---|---|---|---|
| 5 | `main.c` | raster CSV off-by-one（v0.5.0 既存）：`spike_total` 先自增再写 buffer，导致 `spike_buf[0]` 永不写入 → CSV 首行幻影 `0.000,0,1`，且第 `MAX_SPIKES` 个真实 spike 被丢弃（5s@150bpm 实测：13 真实 spike → 幻影行 + 12 行，丢失 t=4.803s） | 按 `spike_total - 1` 索引，边界改 `<=`。修复后 13 行全真实（0.011 → 4.803） |
| 6 | `main.c` / `ss_net.c` | 死变量 `net_is_static`（set but not used）；`ss_net_step` 未用参数 `dt_s` 告警 | 删除死变量（保留说明注释）；`(void)dt_s` |

修复后 `make all` 在 `-Wall -Wextra` 下**零警告**。（CMake 构建有 1 条 `requires executable stack` 链接告警，源于 test_network.c 的 GCC 嵌套函数写法——作者既有代码风格，仅告警不影响构建与运行，留待后续统一整改。）

---

## 4. 改动文件清单

| 文件 | 改动 |
|---|---|
| `tools/ss-sim/Makefile` | `sim` 目标去掉重复的 HAL 源编入（附约束注释） |
| `tools/ss-sim/CMakeLists.txt` | `ss-sim-app` 同步去掉 `ss_neuron.c`/`ss_synapse.c` |
| `tools/ss-sim/ss_net.c` | fan-in 模型重写（电流直注 + EPSP 衰减）；`(void)dt_s` |
| `tools/ss-sim/ss_net.h` | `ss_net_step` 签名 + 文档同步 |
| `tools/ss-sim/net_load.c` | `next_object_key` 消费 `}`；aicu_cfg 越界读防护；死代码清理；`DEFAULT_UNIT_CUR` → 100.0 |
| `tools/ss-sim/main.c` | 删除 `net_is_static`；raster off-by-one；两内嵌网络 unit_current → 100.0 |
| `tools/ss-sim/ss_neuron.c` / `ss_synapse.c` | include guard |
| `tools/ss-sim/tests/run_tests.c` | 去掉与 ss_net.c 重复的直接 include |
| `tools/ss-sim/tests/test_network.c` | unit_current → 100.0（含注释） |
| `tools/ss-sim/examples/network_4in_2hid_1out.json` | synapses 补 `"unit_current": 100.0` |
| `tools/ss-sim/FORMAT.md` | 示例值 + unit_current 单位约定说明 |
| `README.md` | 路线图 S7 标记 v0.5 完成（含 bug 清单与验证摘要） |

---

## 5. 验证矩阵（终态）

| 验证项 | Make 构建 | CMake 构建 |
|---|---|---|
| `cert-suite --impl ./libss-sim.so` | **4/4**（11.0ms / 25 spike / 9.0ms / 125 全因果 / T3 4/4 / T4 10/10） | **4/4**（同左） |
| `make test` / `run_tests` | **36/36**（神经元 4/4、突触 10/10、环形 6/6、mismatch 3/3、network 13/13） | **36/36**（同左） |
| legacy 5s@150bpm | 13 spike，150.3 bpm ✅ MATCH，SPIKE #1 11.0ms | — |
| network 5s@150bpm | 7 神经元全 spike（143×4 / 91 / 130 / 312） | — |
| JSON 加载 5s | 统计与内嵌网络逐项一致 | — |
| 编译告警 | 零警告（-Wall -Wextra） | 1 条既有 executable-stack 链接告警 |

---

## 6. 经验记录（供后续 AI 参考）

1. **单 TU 技巧的约束必须写进构建脚本**：`ss_net.c` include HAL 实现的设计本身自洽（文件头有注释），但 Makefile/CMake/run_tests.c 三处消费方都违反了它。给被 include 的 .c 加 guard 只是兜底，正确的消费方式是「一个二进制里 HAL 实现只经 ss_net.c 一条路径进入」。
2. **潜伏 bug 的暴露依赖调用方**：`net_load.c` 的 JSON 解析器从 v0.2 躺到 S7 才第一次被跑，一跑就 100% 失败。教训：新增数据入口（`--weight-file`）时必须先写最小加载冒烟测试，再谈功能。（S8 候选：为 loader 补独立 TU 的单测——注意 net_load.h 的 `aic_ss_neuron_state` typedef 与 ss_neuron.c 匿名 typedef 在同一 TU 冲突，测试需独立链接。）
3. **量纲标度要在设计时锚定**：fan-in 失效的本质是 unit_current（A）与神经元输入标度（v/τ ≈ 280 A@2.8V）之间没有锚定关系。已在 FORMAT.md 字段表写明锚定规则（推荐 100.0），后续新增突触参数都应遵循「与外部驱动同量级」原则。
4. **EPSP 衰减用后神经元自己的 τ**：保持每神经元单一时间常数，与 Euler 积分风格一致；`dt > τ` 时衰减钳到 0，数值安全。

---

## 7. 下一步

- **S8**：固件硬件 HAL mock 层（RC 延迟 + 比较器失调），`hal_mock.c` 让 Arduino 固件无硬件也能烧录验证。
- 建议（非协议项）：为 `ss_net_load` 补独立 TU 冒烟测试；统一整改 test_network.c 嵌套函数写法消除 executable-stack 告警。
