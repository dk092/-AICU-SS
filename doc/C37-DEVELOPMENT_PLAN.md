# AICU-SS 开发计划

- **状态**：Draft（v0.1 里程碑已启动，后续阶段待社区确认）
- **日期**：2026-10-16
- **关联文档**：`README.md`（愿景）、`B11-ADR-001-ideal-design.md`（架构设计边界）

---

## 0. 总览：四阶段演进路线

| 阶段 | 代号 | 核心形态 | 与量子 AI 的关系 | 本仓角色 |
|------|------|----------|------------------|----------|
| 1 | **种子期 Seed** | 独立 RC 膜电位电路 | 无直接交互，定义标准接口 | **主战场**（v0.1 ~ v0.5） |
| 2 | **组织期 Tissue** | SS 并联/级联形成专用网络 | 量子 AI 视其为"反射外设" | 标准演进 + 认证扩展（v0.5 ~ v1.0） |
| 3 | **器官期 Organ** | 大规模 SS 集群 + 异构计算 | 量子 AI 在物理世界的"身体" | 标准 + 芯片厂商协作（v1.0 ~ v2.0） |
| 4 | **共生体 Symbiosis** | 百亿级广域智能网络 | 量子-经典-物理混合智能体 | 联盟驱动，标准对齐国家/行业标准（v2.0+） |

> **本计划重点覆盖阶段 1 与 2**。阶段 3/4 以方向指引为主，具体路线在阶段 1 完成后重新评估。

---

## 1. 阶段一：种子期 Seed — v0.1 ~ v0.5

### 1.1 v0.1 — 架构宪法落地（当前迭代）

**目标**：交付一份自洽的标准规格 + 一个能跑通的参考实现，消除当前仓库中的所有矛盾。

#### 1.1.1 规范层（specs/）— "宪法"

| # | 交付物 | 说明 |
|---|--------|------|
| S-01 | `specs/aicu_neuron_interface.h` | **核心原语**：`aic_neuron_cfg(tau, threshold, reset_level, dt)` + `aic_hal_init / feed_input / check_spike / reset / read_membrane` 五个 HAL 函数（详见 ADR-001 第 4 节） |
| S-02 | `specs/aicu_hal.h` | HAL 总入口头，include `aicu_neuron_interface.h` + 平台无关宏（`AIC_MAX_INPUTS` 等） |
| S-03 | 移除 `specs/aicu_bal.h` | 降为参考实现应用层头，移入 `firmware/ss-balance-v1/` |
| S-04 | 清理 `specs/aicu_features.h` | v0.1 阶段直接删除（整体注释且引用未定义符号）；特征提取层纳入 v0.5 |

#### 1.1.2 参考实现层（firmware/ + hardware/）— "EXAMPLE"

| # | 交付物 | 说明 |
|---|--------|------|
| F-01 | `firmware/ss-balance-v1/` 统一目录 | 合并当前分散的 `firmware/aicu_bal.*`，删除当前 Arduino `.ino` 旧版本；**v0.1 新建以 `ss_balance.ino` 为主框架**（用户拍板 Q2），保留 `.c` 应用特化实现；v0.4 迁移 ESP-IDF |
| F-02 | `bal_weigh()` 真实判决逻辑 | 当前永远返回 255；实现 LM358 滞回比较器的软件模型（8 路轮询 → RC 积分 → 阈值判决 → 锁定异常路） |
| F-03 | `bal_config` 对齐宪法 | `bal_config` 内含 `aic_neuron_cfg`，`bal_feed_channel` 内部调用 `aic_hal_feed_input`，体现"天平是神经元膜电位的一个应用实例" |
| H-01 | `hardware/ss-balance-v1/` 补实 | KiCad 文件当前为 0 字节空壳；补实原理图或明确标注"原理图见 schematic.md"，并保证 BOM.md 与电路一致 |

#### 1.1.3 文档层（doc/）

| # | 交付物 | 说明 |
|---|--------|------|
| D-01 | `README.md` 重写 | 修复 LICENSE 链接，定位改为"架构宪法 + 参考实现双轨"，删除对不存在的 `aicu_hal.h`/`aicu_neuron_interface.h` 的引用，更新项目结构图 |
| D-02 | `doc/Readme.md` 或删除 | 当前内容已过时且与 ADR-001 矛盾；删除或改写为指向 ADR-001 的入口 |
| D-03 | `doc/B16-SchematicDiagram.md` | doc 曾承诺但未建，补建：ASCII/代码块形式画出 ss-balance-v1 电路（传感器→RC→LM358→MCU GPIO） |
| D-04 | 清理孤儿文件 | 删除 `core/integrate.c`、`reference_impl/rc_membrane.c`（0 字节未跟踪） |

#### 1.1.4 验收标准（Definition of Done）

- [ ] `specs/` 下仅 `aicu_neuron_interface.h` + `aicu_hal.h`，其余已清理
- [ ] `firmware/ss-balance-v1/` 可在 ESP32 上编译烧录，`bal_weigh()` 对模拟输入能正确返回异常路编号
- [ ] `hardware/ss-balance-v1/` 原理图与 BOM 自洽，KiCad 非空或明确标注"仅 schematic.md"
- [ ] README 定位、接口名、LICENSE 全部正确，无失效引用
- [ ] `firmware/` 和 `hardware/` 目录顶部有 `EXAMPLE / 非标准参考实现` 声明
- [ ] 首次 `git tag v0.1.0` + Gitee Release

#### 1.1.5 依赖与前置

- **已拍板，无阻塞**：阈值模型（v0.1 单阈值，Q1）、固件框架（Arduino 为主，后迁移 ESP-IDF，Q2）、features.h（v0.1 删除，Q3）、示例定位（双轨并行，Q4）——详见 `B11-ADR-001-ideal-design.md` v2 第 5 节决策日志 + `C38-STRATEGIC_ROADMAP.md` 第九章
- 直接执行 ADR-001 v2 第 6 节 13 项落地清单

---

### 1.2 v0.2 — aicu-bus 协议定义 + 模拟器

**目标**：在宪法之上，补上 README 提到的关键创新——aicu-bus（传感器直写持久内存的总线协议），以及一个 PC 端的 SS 行为模拟器用于验证标准、降低硬件门槛。

| # | 交付物 | 说明 |
|---|--------|------|
| B-01 | `specs/aicu_bus.h` | 总线协议头：直写语义、64bit 时间戳 + 32bit 传感器 ID + 可变长 payload 的 frame 结构、PMEM 环形缓冲区布局、背压机制 |
| B-02 | `specs/aicu_bus_dsl.md` | 协议自然语言规范：时序图、冲突解决、原子性保证（为何能达"法律证据级数据完整性"） |
| B-03 | `tools/ss-sim/` PC 模拟器 | 纯 C 实现 `aic_hal_*` 接口：模拟 RC 膜电位的数值积分（Euler/Heun 方法），`check_spike()` 按阈值判决；作为硬件开发者的"入门沙盒" |
| B-04 | `tools/ss-sim/examples/` | 示例：喂入模拟心率信号 → 阈值 140bpm 触发 spike；喂入多路传感器 → 演示"天平找钥匙" |

**验收**：模拟器可复现 ss-balance-v1 的判决行为；任何未接触硬件的开发者可以在 PC 上验证 AICU-SS 标准语义。

---

### 1.3 v0.3 — 认证测试套件雏形

**目标**：为 "AICU-Ready" 认证打地基，先在模拟器上跑通，再落到真实硬件。

| # | 交付物 | 说明 |
|---|--------|------|
| C-01 | `tools/cert-suite/` | 用 Go 或 Rust 写的可执行测试程序：加载一个实现了 `aic_hal_*` 的动态库（.so/.dll），执行一组规范化的刺激（标准波形 + 期望 spike 序列） |
| C-02 | `cert_suite/README.md` | 测试规范：tau 误差容忍 ±5%、threshold 精度 ±10mV、spike 时间延迟上限、reset_level 收敛时间 |
| C-03 | CI 集成 | Gitee CI 跑 cert-suite against ss-sim，v0.3 要求所有测试绿 |

**验收**：任何 SS 实现（模拟器或真实固件）通过 cert-suite 即可自证"基本合规"。

---

### 1.4 v0.4 — Watchdog4heart-BT 参考实现对接

**目标**：与 README 提到的兄弟仓 `Watchdog4heart-BT` 对齐。该仓展示的是"上层应用如何消费 AICU-SS 标准"，而非硬件实现。

| # | 交付物 | 说明 |
|---|--------|------|
| W-01 | `Watchdog4heart-BT` 仓拉取 + 审阅 | 定位：CC2540/ESP32 的 HAL 实现是否已对齐 v0.1 宪法？若未对齐，发 PR 补齐 |
| W-02 | 心率看门狗应用层（应用特化） | 基于 `aic_hal_*` 实现一个 `feature_hr_watchdog.h`（v0.5 特征层的预演）：当 SS 单元 spike 频率 > X 次/分钟时触发 SOS |
| W-03 | 与 aicu-bus 直写对接 | 心率数据直写 PMEM 环形缓冲区，供上层 OS/应用"拉取"而非实时订阅 |

**验收**：iOS/Android 应用通过标准 API 能读 PMEM，且能收到心率异常的硬件级 spike 事件，延迟 < 1ms（由 SS 物理触发保证）。

---

### 1.5 v0.5 — 种子期封顶

**目标**：双阈值模型纳入宪法，特征提取层落位，aicu-bus 走通真实 PMEM，AICU-Ready 认证具备商业价值。

| # | 交付物 | 说明 |
|---|--------|------|
| 5-01 | `specs/aicu_neuron_interface.h` v0.5 | 新增 `threshold_low`（复位阈值）和 `refractory_period`（不应期），双阈值模型定稿 |
| 5-02 | `specs/aicu_feature.h` | 特征提取层：将 v0.1 被删除的 `aicu_features.h` 重新设计为"可插拔特征码"——心率异常早期预警、体温持续微升、群体时空聚集性异常各自对应一个 `aic_feature_fn` 函数 |
| 5-03 | aicu-bus + 真实 PMEM 验证 | 选择一块带 PMEM 的开发板（如 Intel Optane 模块或国产替代），跑通直写 + 环形缓冲区消费 + 断电恢复 |
| 5-04 | AICU-Ready 认证 v0.5 | 发布首个通过认证的参考硬件设计（与 v0.5 宪法对齐），接受硬件厂商自测申报 |
| 5-05 | v0.5.0 Tag + Release | 种子期正式结束，标记"可对外推荐给硬件厂商" |

**验收**：至少有一个外部团队（非本组织成员）基于 v0.5 标准实现了 AICU-Ready 设备。

---

## 2. 阶段二：组织期 Tissue — v0.5 ~ v1.0

### 2.1 组织期要解决什么

种子期的 SS 是**单核反射器**（单积分 → 单阈值 → 单 spike）。组织期要让多个 SS 单元通过标准化接口**互连**，形成能处理"模式"的专用网络——比如睡眠分期、手势识别、简单关键词检测。

### 2.2 核心交付方向（纲领级，细节 v0.5 后重新拆解）

| 方向 | 关键问题 | 预期产物 |
|------|----------|----------|
| SS 互连标准 | SS 单元之间的 spike 如何传递？是直接硬件连线还是走 aicu-bus？级联时 tau/threshold 如何协同？ | `specs/aicu_neuron_net.h`：突触权重、延迟、 fan-in/fan-out 上限 |
| 特征组合引擎 | 多个 SS 的 spike 序列如何被上层解读为"睡眠分期"？需要一个轻量的状态机，让 4-16 个 SS 的 spike 模式映射为离散事件 | `tools/ss_pattern_engine/`：基于 spike 时间相关性的轻量匹配器 |
| 异构计算桥接 | MCU/NPU/GPU 如何消费 SS 网络输出？aicu-bus 的"直写 PMEM"要扩展到"PMEM → 异构核 cache"的零拷贝路径 | `specs/aicu_bridge.h`：桥接原语（DMA 描述符 + fence 语义） |
| 认证体系升级 | AICU-Ready v1.0 不再只验证单个 SS，还要验证 SS 网络的互连正确性、spike 延迟上限 | cert-suite v1.0：网络拓扑级测试 |

### 2.3 v1.0 封顶条件

- 与国内至少一家芯片设计厂商（如寒武纪、平头哥、天数智芯）达成合作，推出原生支持 AICU-SS 标准的商用芯片
- AICU-SS 标准被行业联盟采纳为推荐标准（立项）
- 进入**器官期**准备

---

## 3. 阶段三：器官期 Organ — v1.0 ~ v2.0（方向指引）

- 大规模 SS 集群（至少 10^4 单元）+ 异构计算单元（MCU + NPU + GPU）
- 构成完整的"感官-效应"闭环：传感器 → SS 网络 → 异构核推理 → 执行器
- 成为量子 AI 在物理世界的"身体"——量子处理高维概率，SS 网络把概率坍缩为物理行动
- 具体技术路线 **v1.0 完成后由芯片合作伙伴 + 神经形态计算研究员联合拆解**

---

## 4. 阶段四：共生体 Symbiosis — v2.0+（方向指引）

- 百亿级 SS 构成的广域智能网络
- 与量子 AI 深度融合，定义"量子-边缘"协同计算协议
- 推动 AICU-SS 成为**国家推荐标准**
- 具体路线 **器官期达到 50% 规模后由联盟驱动**

---

## 5. 每阶段的"必须做 vs 可以做"

| 原则 | 说明 |
|------|------|
| **宪法不动** | 一旦 `specs/aicu_neuron_interface.h` v0.1 发布，任何破坏性变更必须走 ADR 流程 + 社区投票。加法可以做（v0.5 加双阈值、v1.0 加互连），减法和改名不行 |
| **实现可换** | `firmware/` 和 `hardware/` 永远是参考实现，可以随时换。Watchdog4heart-BT 是另一个参考，未来还可以有第三个、第四个 |
| **模拟器先行** | 每新增一个宪法级接口，先在 `tools/ss-sim/` 里实现 + cert-suite 验证通过，再下发到固件和硬件。硬件团队拿到的永远是"已验证"的接口 |
| **版本对齐** | `specs/` 版本号必须与 `cert-suite` 版本号一致。v0.5 specs 必须配 v0.5 cert-suite，否则"标准"和"验收"脱节 |

---

## 6. 风险与应对

| 风险 | 等级 | 应对 |
|------|------|------|
| 标准制定过快、硬件厂商跟不上 | 中 | v0.5 前不推硬件强制要求；v1.0 前 cert-suite 保持向后兼容 |
| aicu-bus "直写 PMEM"方案被技术质疑 | 高 | v0.2 设计阶段即引入外部硬件工程师审阅，不做纯纸面设计 |
| 量子 AI 协作方缺失 | 低 | v1.0 前仅准备"标准接口"，不依赖实际量子硬件 |
| 社区贡献不足 | 中 | 种子期（v0.1~v0.5）以核心团队为主；v0.5 起开放 ISSUE 模板 + 认证自测入口 |

---

## 7. 当前迭代：v0.1 — 无阻塞，可直接启动

四个战略决策已于 2026-10-16 拍板（Q2 固件框架偏离推荐：Arduino 为主而非 ESP-IDF 为主，接受 v0.4 迁移成本）。完整决策日志见 `B11-ADR-001-ideal-design.md` v2。

**执行入口**：直接按 ADR-001 v2 第 6 节 13 项落地清单动手。

---

## 8. v0.1 进度快照（2026-10-16）

纳入 aicu-ss-ref-tarski 子仓（Tarski 三仓 pin 固定 commit）后，标准/参考层获得实质补充；v0.1 工程重构主体现已推进（清仓 / README / SchematicDiagram / firmware 对齐宪法 / KiCad 骨架），详见 `B11-ADR-001-ideal-design.md` §8。

### 8.1 本期新增（相对 v0.1 原计划）
- **新增宪法原语** `specs/aicu_synapse_interface.h`（可编程模拟突触）——计划外补充，直接补齐标准悬空的"突触"层，印证自 Tarski 电流镜突触。
- 双仓方案 + 参考实现治理（ADR-001 §6 / D9）落地；doc/B32-reference-tarski.md 完成作者/经历/作用介绍。
- 三个设计文档（本文件 + STRATEGIC_ROADMAP + PROTOTYPE_VALIDATION_PLAN）随进度评估一并纳入版本管理。

### 8.2 待办分状态
| 组 | 状态 |
|---|---|
| S-01 aicu_neuron_interface.h 文件（宪法核心，v0.1 单阈值 LIF） | ✅ |
| S-02 aicu_hal.h 总入口 | ✅ |
| S-03 降 bal.h（删 specs 版）/ S-04 删 features.h | ✅ |
| F-01~F-03 firmware 重构（神经元+突触模型 + 真实 bal_weigh） | ✅ |
| H-01 KiCad 骨架（可打开空工程，待 EDA 布线） | ✅ |
| D-01 README 重写 / D-02 删旧 Readme / D-03 SchematicDiagram | ✅ / ✅ / ✅ |
| D-04 删孤儿 core/ reference_impl/ | ✅ |
| 首次 tag v0.1.0 | ⏳ 待打 |

### 8.3 进度判断
- 架构/治理层 ≈ 95%；宪法文件 ≈ 100%（S-01/S-02/S-03/S-04 已落地）；v0.1 工程重构 ≈ 60%（清仓/README/SchematicDiagram/firmware 对齐宪法/KiCad 骨架）；**v0.1 整体 ≈ 80%**。
- 下一步：① 打 tag v0.1.0 + Gitee Release ② 真实硬件设计（KiCad 布线）归 v0.2 ③ SNN cert-suite / tools/ss-sim 归 v0.2+。

