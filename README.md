# AICU-SS: 硅基种子与模拟集成理解单元

> **想接入 AICU-SS？**
> 1. 读协议：`aicu-ss/specs/aicu_bus_protocol.h`（C 头文件）或 `aicu-ss/doc/bus-protocol.md`（三张表）
> 2. 无硬件调试：`aicu-app-tomato/html`，`node web/serve.js`，选 mock 通道
> 3. 有硬件烧录：`aicu-app-tomato/fw`，bin 文件 + 三张表
> 4. 做新业务：写 `core/business-你的业务.js`，固件不改
> 5. 写跨仓共用的固件实现：`impl/`（母版）→ `scripts/vendor_impl.ps1` 抄到子仓；流程见 `doc/B37-开发流程规约.md`

> **🧭 不知道从哪读起？** 先看 **[`doc/各级仓说明/00-总览与索引.md`](doc/各级仓说明/00-总览与索引.md)**（2026-12-25 建立）：
> 11 仓名册 + 每仓一份专属说明（`01`–`10`）+ 显影/缩减判定清单（`11`）+ 模块化重构规划（`12`）+ README 回灌方案（`13`）+ 知识库补充稿（`14`）+ 分级回灌清单（`15`，按**固件 → app → 外部**三级）。
> **口径**：本 README 与生态矩阵是**投影**，各仓 README 才是该仓状态的权威；两者冲突以子仓为准并回改本表。

> **📚 本 README 已按五模块收口（2026-12-25，原 35.4 KB）**：原理与硬件分级 → [`doc/B44`](doc/B44-架构原理与硬件分级.md)；断言校准与检查节律（S1–S7 / L0–L3）→ [`doc/B45`](doc/B45-断言校准与检查节律.md)；
> 数字只在 [`doc/00-口径台账.md`](doc/00-口径台账.md) 定义；本册只留**入口 + 现状 + 生态矩阵 + 指针**。

---

## 三条硬骨架（读完这一段，架构就懂了 80%）

1. **三层截断**：物理层（不可逆的采样/量化，就地封印）→ 判决层（阈值与状态机，确定、可复算）→ 认知层（语义、规划、对账，可失败）。**判据：改动会不会迫使下一层跟着改**。
2. **快慢解耦**：快系统（固定周期、不依赖网络、负责积分与反射）与慢系统（协议栈、Web、云对账）在物理上调度的隔离。**上层认知可以短暂失效，底层物理生存必须持续**。
3. **数字三标注（S1）**：任何性能数字必须带 `[源:官方|实测|估算] [条件:芯片/内核/配置] [口径:均值|p99|max]`，答不全写「未实测」。

细节与推演见 `doc/B44`；S1–S7 与检查节律见 `doc/B45`。

### 硬件能力分级（一句话版）

| 等级 | 硬件 | 快慢隔离方式 | 状态 |
|---|---|---|---|
| **Level 1** | ESP32-C6 单核 | 时间片 + 优先级 | 🔶 `aicu-app-tomato/fw` v2.0.0 重构中 |
| **Level 2** | ESP32-S3 双核 | 钉核隔离（三条前提） | ⚪ 待 C6 稳定后平移 |
| **Level 3** | 全志（Linux） | 进程隔离 + 硬件定时器 | ⚪ 未开始 |

钉核三条前提、NVS `0x6000`=24KB 的分区坑、RAM+NVS 双层封印、公版/专属「蜕皮模型」→ 全在 `doc/B44`。

---

## 现阶段验证状态

AICU-SS 的 SS（硅基种子）物理范式——模拟 LIF 神经元（RC 膜电位）+ 可编程模拟突触——已在设备层被参考实现 Project Tarski（分立元件模拟 SNN）验证为可行且有用的原语（µJ/推理量级功耗、MNIST 仿真 \~85%、含硬件精确模拟器 / 训练链）。SS 因此从"设想"转为"被验证的原语"；AICU-SS 当前阶段的核心任务，是把这个已验证原语标准化、可复制、可认证。

> 验证边界：Tarski 为概念验证（PoC），端到端 MNIST 尚未在板测，精度来自模拟器而非 bench 实测。

逐项现状与推进方向以 `TASKS.md` §2 为准；论证细节见 `doc/B32-reference-tarski.md` 第 7 节。

> 知识库批次记录（物理神经元执行链与策略编译、求解器 MVP、E15 五条已知缺陷等）见 [`knowledge/README.md`](knowledge/README.md) 与 `knowledge/E-案例与实测数据/E15-*`，本册不再复制。

---

## 公共实现层 `impl/`

`specs/` 放**标准**（`.h` 契约 + `kat/` 纯文本判据），`impl/` 放**实现**（`.c` + 最小可跑代码）。被两个以上 app 消费的固件代码上升到 `impl/`，子仓拿**复制件**，不拿引用——禁 symlink / submodule / 跨仓 `#include`（CONSTRAINTS §一.1）。

```powershell
.\tests\build.ps1                      # 母版单测（KAT 黄金向量）
.\scripts\vendor_impl.ps1 -Command sync    # 改了 impl/ 之后抄到各子仓
.\scripts\vendor_impl.ps1 -Command verify  # 母版漂移 / 抄本落后 / 抄本被改，全部报红
.\scripts\lint_docs.py                  # 文档索引 / 链接 / 数字型号 / knowledge 台账自检
```

现有四个模块（`crypto/sha256` 12 断言 · `seal` 45 · `bus` 47 · `transport` 22，共 **126 条**），上升门槛是"两个以上 app 真实消费"，各自单测独立可跑；每条边界"为什么不在公共层、什么时候该搬回来"写在 [`impl/README.md`](impl/README.md) §6–§8，本节不复述。

---

## 项目构成

本组织包含以下核心仓库：

### 生态矩阵（`aicu-core/app/infra/ref` 前缀体系）

**依赖流向**：应用锚 (`aicu-app-*`) 提供场景与不对称代价 → 凝练为宪法判据（`specs/`）→ `cert-suite` 认证各域实现 → 基础设施 (`aicu-infra-*`) 对账落账 → 参考实现 (`aicu-ref-*`) 对拍验证。组织级开发计划见 doc/A02-组织开发计划与仓库关系.md。

| 系列        | 仓库                                                                         | 定位                                         | 进度                 |
| :-------- | :------------------------------------------------------------------------- | :----------------------------------------- | :----------------- |
| **宪法**    | [aicu-ss](https://gitee.com/aicu-ss/aicu-ss)（本仓）                           | specs/ 四件套 + impl/ 公共实现层 + 见证内核记录层 + cert-suite | —                  |
| **app**   | [aicu-app-watchdog](https://gitee.com/aicu-ss/aicu-app-watchdog)           | 医疗心率看护 · 第一应用锚（`fw/` ESP32+MAX30102 固件 · `html/` 调试台） | 🔶 **已解除归档（2026-12-15）**，推进中：数据源换自制 DIY 设备；固件 2478 / 前端 652 断言全绿 |
| **app**   | [aicu-app-cane](https://gitee.com/aicu-ss/aicu-app-cane)                   | 载具域 · 第二应用锚（`fw/` 固件仿真 · `sdk/` 支付 SDK · `docs/` 项目资料 · `doc/` 规约） | 🔶 推进中（SDK PC 雏形全绿 / 固件仿真闭环 / 场景库地图）|
| **app**   | [aicu-app-tomato](https://gitee.com/aicu-ss/aicu-app-tomato)               | 番茄灯 · 第三应用锚（`fw/` 固件+C6 通用固件 · `html/` 无硬件调试台） | 🔶 v2.0.0 重构中；**PC 模拟器 6 场景 + 47 断言 + 参数三级 27 断言全绿**；HTML **739 断言 / 37 套件**；**多源融合决策定版**（source 枚举 0x20-0x2F 通信渠道）|
| **app**   | [aicu-app-biped](https://gitee.com/aicu-ss/aicu-app-biped)                 | 双足载具 · 第四应用锚（`sim/` RC/LIF 仿真 · `doc/` 判决层 18 篇） | 🔶 推进中（2026-12-19 远端已建并推送；本仓无 `fw/`，先在仿真层立制度）|
| **app**   | aicu-app-driver（远端待建）                                                   | 司机助手 · 车载终端域（Android APK：工作状态四态 + 里程账本 + 悬浮窗；设备通道**沿用 tomato 的 HTTP 口径**，零代码依赖） | 🔶 P0 手机即前台已闭环（真机跑通）；P1 接 ESP32 屏+按钮未开始 |
| **infra** | [aicu-infra-bizflow](https://gitee.com/aicu-ss/aicu-infra-bizflow)         | 云端对账服务                                     | ✅ 已稳定（已接入 v0.9）    |
| **infra** | [aicu-infra-sseed](https://gitee.com/aicu-ss/aicu-infra-sseed)             | 硬件/固件实现域                                   | 🔶 推进中             |
| **ref**   | [aicu-ref-tarski](https://gitee.com/aicu-ss/aicu-ref-tarski)               | LIF 神经元参考实现                                | 🔶 **已成仓（2026-12-14）**，非「未开始」：`emulator_ref/` + `synapse_ref/` + 三个 pin 子模块骨架；Schematics 尚未检出 |
| **ref**   | [aicu-ref-cane-demo](https://gitee.com/aicu-ss/aicu-ref-cane-demo)         | 导盲车场景流通原型 · 动线可视化游戏化演示            | ✅ 原型已迁入（2026-12-14，从 cane-vehicle-game 拆分） |
| 机制        | [conversations](https://gitee.com/aicu-ss/conversations)                   | 对话知识归档                                     | —                  |

> **本表口径（2026-12-25 校准）**：状态列与断言数按各仓 README / `doc/` 最新自报填写；单仓细节见 [`doc/各级仓说明/`](doc/各级仓说明/00-总览与索引.md)（一仓一份）。
> 本表只作导航——**发现与本表不一致时以各仓 README 为准**，并顺手回改本表，不要另立第二份状态表。

> **仓结构铁律（2026-12-15 立）**：一个 app 一个仓，**app 目录本身就是 git 根**。
> cane 与 tomato 原各拆 3 / 2 个独立仓，已合并为单一仓（重开初始提交，接受历史断代）。
> 仓内可再分 `fw/ sdk/ doc/ docs/ html/` 子目录，但**仓与仓之间仍零代码依赖**
> （禁 submodule / subtree / symlink / 跨仓 `#include`）。

### 面向行业的应用锚点

行业锚点的价值定位（医疗看护 / 辅助出行 / 支付与清算 / 专注力管理 / 营运出行）按**域**分散在各 app 仓与 `aicu-infra` 的 README 里，本表不再维护第二份；
域级取舍与代价评估见 `doc/B30-组织仓库登记簿.md` 与各仓 `doc/🟣-产品/`。

---

## 本仓文档地图（五模块）

| 模块 | 去哪看 |
|---|---|
| **入口**（本文） | 接入 5 步 · 三条硬骨架 · 现状 · 生态矩阵 |
| **设计原理** | [`doc/B44-架构原理与硬件分级.md`](doc/B44-架构原理与硬件分级.md)、`doc/A01-AI具身设计路线-收敛版.md` |
| **纪律与校准** | [`doc/B45-断言校准与检查节律.md`](doc/B45-断言校准与检查节律.md)、`doc/00-口径台账.md`、`CONSTRAINTS.md`（容器根） |
| **标准与实现** | `specs/*.h`（⛔ CONTROL，改走修宪）· `impl/`（母版）· `doc/B37-开发流程规约.md` |
| **知识** | [`knowledge/`](knowledge/README.md)（294 篇，11 分区）· `doc/各级仓说明/`（跨仓投影） |

---

*Licensed under the Apache License, Version 2.0*
