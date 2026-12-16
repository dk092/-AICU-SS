# AICU-SS AI 协作指南（项目状态交接文档）

| 属性 | 内容 |
|------|------|
| 日期 | 2026-10-17 |
| 状态 | 生效中；随每次拍板/合并更新 |
| 读者 | 任何即将参与本仓的 AI 协作者，或借助 AI 工作的人类协作者 |
| 目的 | 10 分钟内建立"可行动的准确状态"：知道现状、知道红线、知道坑 |
| 上位文档 | `README.md`（前门/营销叙事）、`doc/B17-REVERSE_CONSTRAINT_AUDIT-v0.5.md`（12 项审计发现）、`doc/_archive-C类-2026-12/C50-ORG_EVOLUTION_PLAN.md`（组织五仓分层） |

---

## 0. 如何使用本文档

- **中文为准**。本仓所有文档以中文为权威版本，英文为 AI 辅助翻译（README 有双语惯例，`doc/` 下多数文档仅中文）。
- **事实分级**：代码与 git 历史 > 本文档 > README 营销性表述。README 的愿景段落（量子 AI、共生体等）是叙事锚，不是工程现状；判断工程状态时以 `specs/`、`tools/ss-sim/`、cert 结果为准。
- 动任何代码前，先读 §8（红线）与 §9（已证实的坑）。

---

## 1. 项目一句话定位

AICU-SS 是一个**从硬件出发定义智能形态的开源架构标准**：以模拟 LIF 神经元（RC 膜电位电路）+ 可编程模拟突触构成基本单元 **SS（硅基种子）**，通过标准化接口互连，走向"组织期"专用网络。当前阶段的核心任务不是发明新器件，而是把**已被 Project Tarski（PoC 级）验证可行的原语**，做成**标准化、可复制、可认证**的宪法与参考实现。

> 验证边界（引用时不可丢）：Tarski 是概念验证，端到端 MNIST 未经板测，精度数据来自模拟器而非 bench 实测。AICU-SS 的一切主张以"独立验证"为前提。

---

## 2. 组织七仓与分层（2026-10-18 更新）

```
标准层    AICU-SS（本仓）────── 宪法 + EXAMPLE 双轨共仓，双锚演进
          aicu-ss-ref-tarski ── 物理参数基准（submodule pin 上游，只背书不被吸收）
参考层    Watchdog4heart-BT ──── 第一应用锚：医疗看护域参考实现（蓝牙 + ESP32）
应用层    thetomatolight ─────── 番茄灯产品（ESP32 固件 + 硬件，独立演进）
          TheTomatoLight4Wechat  微信小程序（独立演进）
支付域    bizflow-server ─────── 云端验证中间产物（低级参考；商超自行适配，我方不参与改造）
          cane-sdk ───────────── 第二应用锚：设备端参考实现（无障碍支付手杖，默认分支 main）
```

仓际纪律：应用层两仓与本仓**仅 doc 级互链 + 未来 cert 判据关系；无代码共享、无 CI 共享、无版本号共享**。两应用仓之间独立版本/分支/发布，未来经蓝牙/aicu-bus 联动。支付域两仓见各自仓内 `TASKS.md`（任务状态唯一来源）与主仓《组织扩张审评》（2026-10-18）。

关键事实（2026-10-17 实检）：thetomatolight 产品功能可用但**无神经元建设**（GPIO 数字读取 + 软件状态机），其**硬件图纸不采信**（BOM 列 LM358/LM393 而原理图/PCB 中不存在，图纸与 BOM 不同步）；TheTomatoLight4Wechat 功能完整、纯 `wx.*` API、零 AICU-SS 引用。"不能实现神经元番茄灯"不是缺陷，是分层正确的表现——SS 架构的卖点是物理层模拟积分，数字 MCU 里跑 LIF 只是软件仿真。

---

## 3. 代码地图与构建/测试

### 3.1 目录

| 路径 | 内容 |
|------|------|
| `specs/` | **宪法**（四件套）：`aicu_neuron_interface.h`（LIF 神经元 HAL 五函数）、`aicu_synapse_interface.h`（突触 HAL 四函数）、`aicu_hal.h`（总入口）、`aicu_export.h`（符号导出宏）。AICU-Ready 强制遵循 |
| `tools/ss-sim/` | 宪法 v0.1 PC 模拟器 + 实验核（详见 3.3） |
| `firmware/ss-balance-v1/` | EXAMPLE：天平异常检测应用，双 HAL 实现交叉验证 |
| `hardware/ss-balance-v1/` | EXAMPLE：面包板原型硬件（BOM ~¥25） |
| `doc/` | 全部决策/计划/审计文档（见 §10 索引） |

### 3.2 宪法接口（v0.6，现行）

- 神经元 HAL（厂商必须实现）：`aic_hal_init` / `aic_hal_feed_input` / `aic_hal_check_spike` / `aic_hal_reset` / `aic_hal_read_membrane`；配置结构含 `threshold` / `reset_level` / `dt`（≤0 回落默认 0.001）、`v_rest` / `threshold_low` / `refractory_period` / `rail_voltage`（停止机制三选一与比例式模式，见 B 批修宪案 C1/C2/C3/C5）。
- 突触 HAL：`aic_syn_hal_init` / `aic_syn_hal_fire` / `aic_syn_hal_get_weight` / `aic_syn_hal_set_weight`；权重 int8 有符号，钳制范围 [−7, +7]，`unit_current` 由电流镜基准决定。
- **网络连接契约（v0.6 新增，`aicu_neuron_net.h`）**：`aic_net_create/destroy/add_neuron/connect/get_weight/step` + 外部输入通道 `aic_net_set_input`（`aic_net_input` 携带 `priority` 0=佐证 / 255=权威 + `source_id`）+ `aic_net_set_authority_health`（分级裁定的失效降级表）；`connect` 的 `delay` 语义：≤0 退化固有 1-step，>0 则 `round(delay/dt)` 步后注入。分级裁定算法（逐步门控：权威在场放行 / 权威全失效降级平权 / 纯佐证压制）见《分级裁定算法设计注记》。
- **认证基线数值（改动后必须回归一致）**：T1 延迟 11.0ms / T2 25 spike 周期 / 9.0ms 延迟 / cert-suite **5/5 AICU-Ready**（现行判定口径：T1–T4 + T5d legacy 回归；T6/T7 为候选判据不计入）/ 单元测试 **310/310**（189→198：C6 扩展 delay 语义与 T7 契约位单测，2026-10-18；198→208：缺口 B `aic_net_*` 端到端单测；208→230：分级裁定六例；230→310：睡眠分期最小原型 80 断言，含端到端 6/6 与 3 种子鲁棒）。

### 3.3 常用命令

```bash
# 单元测试（tools/ss-sim/ 内）
make test && ./run_tests

# 认证（注意：cert-suite 必须显式传 --impl，否则加载不到被测库）
make cert && ./cert-suite --impl ./libss-sim.so

# 双阈值实验模式（非宪法扩展，默认关闭）
./ss-sim --dual-threshold --tomato-cycles 4

# 固件侧 HAL mock 演示
make uno && ./uno
```

`tools/ss-sim/` 内的 `ss_dual.c/h` 是**双阈值 + 不应期实验核**（v0.5 草案停止机制的 PC 先行），与 `--mismatch` 同级：**非宪法、不进 specs/、不动 cert 路径、默认路径零变化**。这是本仓"加法演进纪律"的既有实践模式，新实验一律照此办理。

---

## 4. 宪法状态速览

### v0.6（现行宪法，tag `v0.6` → a4527d4）

v0.5 全套（停止机制三选一 / v_rest 地板 / 比例式阈值 / 版本守卫 / 合法性分级）+ C6 扩展：

- **网络连接契约**（`aicu_neuron_net.h`）：`aic_net_*` 连接/步进原语（已导出到 `libss-sim.so`，缺口 B 闭合）；
- **外部输入通道**：`aic_net_input`（target/voltage/priority/source_id）+ `aic_net_set_input`；
- **分级语义契约位**：`priority`（0=佐证 / 255=权威）+ `aic_net_set_authority_health`——参考实现为**带失效降级的分级**（#19 定调算法化，见《分级裁定算法设计注记》）；
- **delay 语义**：≤0 退化固有 1-step，>0 则 `round(delay/dt)` 步后注入；
- **cert T7**：由 [SKIP] 转**候选判据实测 PASS**（物理面 + 分级裁定三判据；不计入 5/5，待多实现落地再议转正）。

历史形态（v0.1 种子 / v0.5 草案框架）见下文存档段。

### v0.1（历史宪法，legacy 退化出口的语义基准）

单启动种子：启动强制 = `threshold`（唯一强制项）+ Euler 积分 LIF + 有符号权重突触。无停止机制——spike 后复位到 `reset_level`，靠被动漏电自然回落。

### v0.5 草案（`doc/A10-双阈值详解与延后计划-v2.md`，已定稿为 v0.5 并入 v0.6）

**双阈值 + 停止机制可枚举框架**：

- 启动强制唯一：`threshold`（VT+）。
- 停止机制三选一、可组合：
  - **机制 A** 电压域：`threshold_low`（VT−，施密特滞回，跌落后重新武装）；
  - **机制 B** 时间域：`refractory_period`（绝对不应期）；
  - **机制 C** 网络委托复位：无新字段，依赖有符号权重 + `aic_hal_reset()` 外部触发。
- **legacy 退化出口语义**：单阈值无独立存在形式，是"停止机制全 ≤0"的配置结果；legacy 种子过不了 T5a/T5c/T5d，认证标注"legacy 单启动种子"。
- **双锚驱动**：v0.1 只有 ss-balance 一个应用锚；番茄灯干扰检测已登记为**第二锚**（覆盖 T5a/T5c/T7/T8——不应期=专注屏蔽输入、双阈值=干扰分级、fan-in=三传感汇入、噪声基线=零输入行为）。
- 进化/退化三形态：架构退化（砍低收益级）/ 运行退化（欠压进已知安全状态）/ 版本退化（legacy 退回 v0.1 cert）。

### 实验核已验证的关键纪律（reset_level 语义修正）

机制 A 下若 `membrane` 被钳制在 `reset_level`（当 reset_level ≥ VT− 时），spike 后将永远跌不破 VT−，被动漏电重新武装被锁死、滞回退化 chatter 回归——这是审计 F3 在实验核的复现。**修正：地板是 `v_rest`；`reset_level` 只是 spike 后的瞬时复位值，不是膜电位持续地板。** 该修正已在 `ss_dual.c` 实施并留有单测（`test_dual_reset_discipline`），但**宪法层尚未拍板采纳**（见 §7 第 3 项）。

---

## 5. 关键术语表

| 术语 | 含义 |
|------|------|
| SS | Silicon Seed 硅基种子，AICU-SS 基本功能单元（RC 膜电位 + 阈值 + 突触） |
| AICU | Analog Integration & Comprehension Unit，承载 SS 的硬件平台与中间件 |
| aicu-bus | 总线协议概念：传感器数据直写持久内存，"边缘反射"的确定性来源 |
| VT+ / VT− | 启动线 `threshold` / 重新武装线 `threshold_low` |
| 机制 A/B/C | 停止机制三选一：电压域滞回 / 时间域不应期 / 网络委托复位 |
| legacy 种子 | 停止机制全 ≤0 的退化出口，退回 v0.1 cert 语义 |
| 双锚 | ss-balance（已锚）+ 番茄灯干扰检测（v0.5 第二锚） |
| 加法演进纪律 | 实验代码与 `--mismatch` 同级：非宪法、不进 specs/、不动 cert 路径、默认零变化；v0.5 定稿时才沉淀进宪法层 |
| cert / AICU-Ready | 认证测试套件（现行判据体系：T1–T4 + T5d 计入 5/5，T5a/b1/c/e/f/8 为机制选用项，T5f legacy 硬门，T6/T7 为候选判据实测 PASS 不计入）与认证标签 |

---

## 6. 当前工作计划：有依赖的双线

**不是对等并行的双线**：线一（实现层）多数宪法级修复的输入依赖线二（架构层）拍板；线二的数值判据依赖线一实验数据。两线仅在两个接口交汇：实验数据上行、宪法定稿下行。

### 线一：实现层对齐 + 实验数据产出

| 批次 | 范围 | 状态 |
|------|------|------|
| **A 批** | v0.2 零成本项，不动宪法：T5d 判据（F2）/ check_spike 消歧（F1）/ hysteresis 补齐或删除（F12）/ SchematicDiagram 补比例式推理链（F6）/ 噪声基线实验（F11）/ 参考常量清单化（F5） | ✅ **v0.2 完成**（2026-10-17；check_spike 宪法层定夺留线二 §7-1，实现层消歧记录在 `tools/ss-sim/README.md`；F11 数据报告见 `doc/B27-噪声chatter基线实验-F11.md`） |
| **B 批** | v0.5 宪法级修复：停止机制枚举 + reset_level 地板解除（F3）/ v_rest 字段（F7）/ 比例式阈值（F5）/ 版本守卫（F9）/ 合法性分级（F8）/ 连接原语（F4）/ T5-T6 判据全套 | ✅ **v0.5 已落地**（2026-10-18 用户终审后实施：specs/ v0.5 + 双实现 + cert 5/5 + 单测 189/189 + 版本守卫，详见 [B 批修宪案](A04-B批修宪案.md) §7 签署区） |
| **C6 扩展批** | T7 解 SKIP：外部输入通道（`aic_net_set_input`）/ 分级语义契约位（`priority` + `authority_health`）/ delay 语义定义 / 缺口 B 导出重构（`aic_net_*` 10 符号进 `libss-sim.so`）/ 分级裁定算法（#19 §6.5 算法化） | ✅ **v0.6 已落地**（2026-10-18：C6 扩展修宪案 `87d3d4e` → 实施 `482c381`；缺口 B 导出重构修宪案 `7388baf` → P1 `f58d67d` / P2 `f91067c`；分级裁定算法设计注记 + 实施 `f863e86`。cert T7 由 [SKIP] 转**候选判据四判据实测 PASS**（物理面 416/1038 + 放行面 + 误报面反向 + 漏报面反向），单测 230/230，tag `v0.6` 已打） |
| **C 批** | 番茄灯硬件 SS 化（重绘模拟前端，图纸不采信） | 🟡 **闸开**（线二评估 2026-10-19：10/10 线二拍板宪法层闭合，v0.5/v0.6 已定稿）；待本地卫生前置（S1–S6 + H1 图纸同步）后启动 H2–H5 重绘；执行全在本地 `E:\code\FocusGuard_Tomato_Light`，云端仅协验 |

### 线二：架构完善 + 拍板

即 §7 清单逐项决断。**不要在实现层擅自决定这些**——审计报告的警告：实现层反过来定义标准，是本仓最大的架构风险。

---

## 7. 未决拍板清单（线二的核心工作）

> ✅ **2026-10-18 更新**：下表第 **1–8 项已全部拍板并落地**（C1–C9 实施完毕，specs/ 已升 v0.5，方向与终审结论见 [约束检查文档](_archive-C类-2026-12/C36-主仓约束检查与方向研判.md) §4 与 [B 批修宪案](A04-B批修宪案.md) §7）；**第 10 项当日追加拍板并落地**（T5b-2 判据形态选「放宽」：max-over-N ≤30%，cert 输出保留最严 ≤10% 口径说明、备选方案整理备查本版不采用，双路径实测 max +16.0% PASS）；**第 9 项当日拍板并落地**（C10：`aicu_export.h` 加 `AIC_STATIC` 静态出口三态分支，构建脚本 4 处迁移，mingw 三态交叉验证通过，见 [C10 修宪案](B21-C10静态出口修宪案.md)）。**拍板清单 10 项全部关闭。**
>
> ✅ **2026-10-18 深夜更新（C6 扩展链）**：T7 解 SKIP 全链闭合，specs/ 升 **v0.6**（tag `v0.6` 已打）——C6 扩展修宪案（外部输入通道 + 分级契约位 + delay 语义）→ 缺口 B 导出重构修宪案（`aic_net_*` 导出 `libss-sim.so`）→ 分级裁定算法设计注记（#19 §6.5 算法化）。cert T7 转候选判据四判据实测 PASS；单测 230/230。**遗留诚实项**（不在拍板清单，记录在案）：priority 中间值（1..254）语义未定义（参考实现二值化）/ 降级条件量化 / 人工升级链（体外机制）/ 抑制协议硬件化 / T7 转正待 firmware 网络层等多实现落地。

| # | 待拍板项 | 对应 |
|---|---------|------|
| 1 | check_spike 三处实现统一到哪个语义（阈值比较 / armed 态 / 事件计数） | 审计 F1 |
| 2 | T5d 判据形式（纯阈值检查是否可判定） | 审计 F2 |
| 3 | reset_level 只做瞬时复位值，宪法层是否照此采纳 | 审计 F3 |
| 4 | 连接原语补实现，还是 deprecated | 审计 F4 |
| 5 | hysteresis 补齐消费，还是从 v0.1 删除 | 审计 F12 |
| 6 | 机制 A/B/C 最小合规集（是否允许全 ≤0 legacy 出口） | v0.5 草案 |
| 7 | T5b 噪声判据数值（A 批实验数据已产出：输入噪声源 max +4.0% 成立 / 制造公差源 max +20~28% 击穿 ≤10%，见 F11 报告修订） | v0.5 草案 |
| 8 | T7/T8 是否入 v0.5 | 番茄灯锚点 |
| 9 | `aicu_export.h` 静态构建出口：Windows 静态可执行现由构建层补 `-DAIC_BUILD_DLL` 绕过（Linux no-op）；宪法头是否加正式静态出口（如 `AIC_STATIC`）——✅ **已拍板并落地（2026-10-18，C10）**：用户选方案 A（宪法头加正式静态出口）；`aicu_export.h` 三态分支（`AIC_BUILD_DLL` / `AIC_STATIC` / 消费者 dllimport），构建脚本 4 处迁移至 `-DAIC_STATIC`，mingw 三态交叉验证（无宏失败已复现 / AIC_STATIC 通过 / DLL 兼容通过）+ Linux 四命令矩阵全绿。修宪案：[B21-C10静态出口修宪案.md](B21-C10静态出口修宪案.md) | 2026-10-17 Windows 复现发现 |
| 10 | T5b 判据形态：max-over-N 对制造公差源过严；按扰动源拆分 / 放宽至 ~±30% / 改均值或分位数判据，三选一——✅ **已拍板（2026-10-18）：选「放宽」**（max-over-N ≤30%；最严 ≤10% 口径说明保留、备选方案整理备查本版不采用；cert 双路径实测 max +16.0% PASS） | F11 报告 §3（2026-10-17 修订） |

---

## 8. 红线与纪律（操作规则）

1. **不动 `specs/`**：修宪是线二拍板后的显式动作，任何人/任何 AI 不得在修复实现时顺手改宪法语义。（v0.5 已按此流程走完：修宪案先行 → 终审 → 实施 → 回归。）
2. **实验代码三不**：不进 `specs/`、不进 cert 路径、不改默认行为（`--dual-threshold` / `--mismatch` 默认关闭是纪律，回归 cert 5/5 是验收）。
3. **基线回归**：改任何 HAL 实现后必须重跑：cert 5/5 + 单测全过（现行 310/310）+ 基线数值（11.0ms / 25 spike / 9.0ms）不变；有意图的扩展（如新增 T 判据）需在提交信息中明示。
4. **凭证不落地**：推送用显式 URL（`https://<user>:<token>@gitee.com/...`），**不写入 `.git/config`**；推送后回拉验证远端 HEAD。
5. **文档双语惯例**：README 新增内容跟随中英对照（`| EN:` 行）；`doc/` 下决策文档用中文，命名 `主题-YYYY-MM-DD.md`。
6. **事实纪律**：thetomatolight 硬件图纸不采信；Tarski 数据未经板测；引用任何数字须能追到来源。
7. **加法演进**：新机制先以"实验核 + CLI 开关"落地（ss_dual 模式），v0.5 定稿时再沉淀进宪法层——不要跳级。

---

## 9. 已证实的坑（避坑指南）

按踩到概率排序，每条都有事故记录：

1. **LIF 渐近不可达**：输入电压恰好等于阈值对应稳态电压时，Euler 积分永远差一点摸不到阈值。刺激设计必须**显著超阈**（实验核用 2.8V/3.0V/4.0V 脉冲）。这直接影响 T5b 判据的设计思路。
2. **reset_level 地板锁死重新武装**（审计 F3）：`membrane` 被 clamp 到 reset_level 且 reset_level ≥ VT− 时，被动漏电永远跌不破 VT−。地板必须是 `v_rest`；reset_level 只做 spike 后瞬时复位值。
3. **退化 cfg 无法表达单阈值**：把 `vt_lo = reset_level = 0` 当"legacy 配置"是错的——有输入时 membrane > 0 永远不满足 ≤ vt_lo，spike 后反而锁死（与单阈值语义相反）。单阈值对照模型必须独立实现（armed 恒真，与 `ss_neuron.c` 同公式）。
4. **cert-suite 用法**：必须 `./cert-suite --impl ./libss-sim.so`，否则加载不到被测实现。
5. **测试 include 路径**：`tests/` 下的测试包含被测实现用 `#include "../ss_dual.c"`（同一 TU 编译，非链接）。
6. **`.ino` 不能当 C 源**：直接传给 cc 会被当作链接脚本（S8 事故）；须以宏重命名（`aicu_setup`/`aicu_loop`）后 include 进同一 TU。
7. **fan-in 标度**：突触后电流按膜时间常数指数衰减（时间总和），**不能每步清零**——清零会让后神经元永不 spike（S7 事故，修正为电流直注 + `unit_current` 重置标度）。
8. **JSON 解析**：`net_load.c` 曾有不消费 `}` 导致加载 100% 失败的潜伏 bug（S7 修复）——解析器类改动必须配加载成功测试。
9. **Windows 静态链接 `__imp_` 陷阱**（2026-10-17 发现，2026-10-18 C10 修宪根治）：`specs/aicu_export.h` 曾在 `_WIN32` + 未定义 `AIC_BUILD_DLL` 时把 `AIC_EXPORT` 展开成 `__declspec(dllimport)`，静态可执行（`sim` / `uno` / `run_tests`）引用 HAL 符号全部变成 `__imp_*` 导入项、链接失败——Linux 上完全不可见（非 `_WIN32` 分支走 visibility），CI 只跑 Ubuntu 所以从未暴露。**临时方案**：构建层对静态目标补 `-DAIC_BUILD_DLL` 绕过（语义错位，四处补丁）。**根治（C10）**：宪法头加 `AIC_STATIC` 三态分支（DLL 导出 / 静态出口空宏 / 消费者导入），构建脚本迁移至 `-DAIC_STATIC`，mingw 交叉编译器三态验证纳入回归面。**教训：涉及 Windows 的构建结论不能只在 Linux 验证**——本项目已装 `gcc-mingw-w64-x86-64`，Windows 构建路径可交叉实测。
10. **libc `rand()` 平台依赖**（2026-10-17 发现并修复）：mismatch 的 `gauss_rand()` 原用 `rand()`/`srand()`——glibc 与 MSVCRT 算法不同且 `RAND_MAX` 不同，同种子序列不同，实验数字跨平台不可复现（F11 B 组数字因此修订）。凡实验基础设施的随机源一律用自含 LCG（ss_noise.c 模式）；用 libc rand 的实验结论默认不可跨平台复现。

---

## 10. 关键文档索引

| 文档 | 作用 |
|------|------|
| `README.md` | 前门：愿景、项目构成、S1–S14 路线、双线计划摘要 |
| `doc/_archive-C类-2026-12/C37-DEVELOPMENT_PLAN.md` | 四阶段演进总计划（种子期→共生体） |
| `doc/B11-ADR-001-ideal-design.md` | 架构设计决策记录 |
| `doc/A10-双阈值详解与延后计划-v2.md` | **v0.5 宪法草案**（停止机制框架 + cert 判据表 + 行动清单） |
| `doc/B17-REVERSE_CONSTRAINT_AUDIT-v0.5.md` | **审计报告 F1–F12 + 修复路线图**（本文档 §7 的出处） |
| `doc/_archive-C类-2026-12/C50-ORG_EVOLUTION_PLAN.md` | 组织五仓分层 + 番茄灯 SS 化三阶段 + 开放待办 |
| `doc/B32-reference-tarski.md` / `B33-reference-sgf.md` / `B34-reference-ngpm.md` | 三级参考（代码级 / 理论级 / 理论级-不吸收） |
| `doc/B16-SchematicDiagram.md` | ss-balance 硬件原理（双比例式免疫的实践记录，审计 F6） |
| `doc/B27-噪声chatter基线实验-F11.md` | 噪声/chatter 基线数据（T5b 校准；**注意 §0 修订记录**——B 组数字因 libc rand 平台依赖已修订） |
| `doc/B26-双阈值S_D对比实验.md` | 番茄灯场景 S/D 对比数据（T5a/T5c 应用级证据；含 Windows 复现配套修复记录） |
| `tools/ss-sim/README.md` + `BUILD.md` + `FORMAT.md` | 模拟器使用、构建、代码格式规范 |
| `doc/_archive-C类-2026-12/C36-主仓约束检查与方向研判.md` | 回归基线实测、B 批拍板结果、未来工作方向 |
| `doc/A04-B批修宪案.md` | **B 批修宪案**（C1–C9 逐项 specs/ 前后文本 + cert T5–T6 全套 + 回归影响面 + 修订后全文草案；已终审已实施，签署区/实施记录见 §7/§8） |
| `doc/B21-C10静态出口修宪案.md` | **C10 修宪案**（`aicu_export.h` `AIC_STATIC` 静态出口三态分支 + 构建脚本迁移 + mingw 三态交叉验证；已终审已实施） |
| `doc/A05-C6扩展修宪案.md` | **C6 扩展修宪案**（T7 四缺口闭合：外部输入通道 + 分级契约位 + delay 语义；宪法 bump v0.6；含缺口 B 留组织期→后续闭合的回灌） |
| `doc/_archive-C类-2026-12/C40-缺口B导出重构修宪案.md` | **缺口 B 修宪案**（`aic_net_*` 导出 `libss-sim.so`：多实例接口提头文件 + opaque-cast 类型方案；P1 行为等价重构 / P2 导出 + cert T7 实测 PASS） |
| `doc/B13-分级裁定算法设计注记.md` | **分级裁定设计注记**（#19 §6.5 算法化：逐步门控三态 + 每项设计决策的阐述与被否方案 + 诚实保留边界；非修宪案——契约位已在 v0.6 落地） |
| `doc/D52-固件网络层设计注记.md` | **固件网络层设计注记**（firmware/ss-balance-v1 落地 `aic_net_*` 第二实现：对拍语义映射 + 静态池/定容队列等决策 + Windows DLL 导出缺口与 CI 盲区修复；非修宪案） |
| `doc/D53-睡眠分期最小原型设计注记.md` | **睡眠分期最小原型设计注记**（S12 剩余项：4 特征通道 rate coding → 3 状态单元加权 fan-in 分类；演示性标定 + 两条诚实声明；实施轮两处物理校准记录于 §6；非修宪案、不宣称临床） |
| `doc/B20-多实例冲突与跨系统场景分析.md` | 多实例冲突 + #19 分级/平权定调（带失效降级的分级；T7 语义前提） |
| `doc/_archive-C类-2026-12/C41-T7解跳过前置研究.md` | T7 解 SKIP 预研（四缺口分解 + 四路径建议；文末含两次状态回灌：缺口 B 闭合 + 分级算法落地） |
| `doc/B31-组织扩张审评-bizflow与cane两仓.md` | 支付域两仓关联性、差距清单、归位计划 |
| `doc/B29-云端AI协作指令指南.md` | **给人类操作者**：如何对云端 AI 下达不丢需求的指令（含模板） |

---

*Licensed under the Apache License, Version 2.0*
