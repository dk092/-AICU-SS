# TASKS — 任务交互文档（aicu-ss 主仓）

> 用途：本仓任务与交互状态的**唯一管理入口**。任何会话/协作者（含 AI）开工前先读本文件；状态变化必须回写本文件。
> 立档：2026-10-20（组织级并行纪律落地轮）。上游依据：`../AGENTS.md`、`../CONSTRAINTS.md`。
> ⚠️ 本仓另有 `doc/` 下大量专题报告与拍板记录（宪法演进、修宪案、实验报告等）。
> 本文件**只做任务状态索引**，不重复其内容，也不替代它们。

## 0. 进行中（并行互斥登记区）

> **开工前必读** —— 组织级约束见 `../CONSTRAINTS.md` §4.3。

> 本组织是「单人开发者 + 多个 AI 助手」模式，多个 AI 可能被同时派到本仓。
>
> - **开工前**：在下方登记一行
> - **收工后**：把条目移到 §6 完成记录，清空本区
> - **撞车**：若已有他人条目且涉及**相同文件** → **停手，报告用户请求仲裁，不得抢改**
> - **不撞车**（不同文件）：允许并行，但登记必须写明文件清单以便判重

登记格式：

```
- [进行中] <AI 标识/会话> · <YYYY-MM-DD> · <目标文件清单> · <一句话目标>
```

**当前条目**：

- [已收工] Doubao（第 4 个应用锚 aicu-app-driver 入列） · 2026-12-19 · `README.md`（生态矩阵 + 面向行业应用锚点表加 driver 行）、`doc/B30-组织仓库登记簿.md`（**只追加**「额外仓（第 14 个）」小节，未触碰第 13 行 biped 段落）、`TASKS.md`（本登记） · 第 4 个应用锚 `aicu-app-driver` 入列：原 `E:\code\DriverAssistant` 迁入容器为 `E:/code/AICU-SS/aicu-app-driver`（**git 历史连续**，非重开初始提交），仓内已补 README 对齐声明（v0.9 文档层）+ 规约→代码转换表 + `doc/` 索引 + TASKS §0，远端改指 `aicu-ss/aicu-app-driver`（**Gitee 尚未建仓，push 待建**）。**未改 specs/**；与同处 B30 的 biped 并行条目仅同文件不同段落，无覆盖

- [进行中] Doubao · 2026-12-19 · `doc/B30-组织仓库登记簿.md`、`TASKS.md`（本登记） · 子仓 `aicu-app-biped` 远端建立后回补登记：B30 第 13 行「远端」由"暂不建"改为 `gitee.com/aicu-ss/aicu-app-biped.git`（2026-12-19 建，私有，`master` 已推 29 提交）。触发依据是子仓 README §9 条件①"要在第二台机器上开发"（换机工作）。**未改 specs/、未动他人未提交改动**

- [进行中] WorkBuddy · 2026-12-19 · `knowledge/B-电子工程/B17-自研永磁步进替代线性电磁铁-三个新收益与七个新风险.md`、`knowledge/E-案例与实测数据/E15-求解器MVP-单自由度静立与冲扰复位.md`、`TASKS.md`（本登记） · 按子仓 `aicu-app-biped/OPEN-QUESTIONS.md` Q1 拍板（选 A「保留原文 + 顶部勘误块」）：两篇顶部加勘误块，指向子仓 `doc/🟠-decision/A03 §5`；三处作废口径——① `mgl=0.196` 应为 `1.96`（`l=0.20 m`）；② "静立 0.08 W 验证零电流保持"中 0.08 W 是电机纠偏耗电，折算后 0.00 W 才是零电流保持；③ `k_joint=k_det×N²` 须同侧比较。正文原文不动，仅追加勘误。**未改 specs/、未动他人未提交改动**

- [进行中] WorkBuddy · 2026-12-19 · `.gitignore`、`TASKS.md`（本登记） · 按 OPEN-QUESTIONS Q6 拍板（选 B）：主仓 `knowledge/E-案例与实测数据/rc_step_solver_mvp_result.json`（子仓仿真的可复现运行产物，随 E15 复制过来）此前未 ignore，追加规则忽略；其余并行会话遗留文件与子仓 `sim/` 产物原样不动

- [已收工] Doubao（三仓结构对比 + 分批推送 + 阅读器收尾） · 2026-12-18 · `knowledge/B-电子工程/B15-能量收集与无源自供电节点.md`、`knowledge/B-电子工程/B16-无线范式横评-从BLE4.0到WiFi-Zigbee-Thread.md`、`knowledge/H-架构与组织/H38-抽象不省引脚也不省时间-番茄灯七轮问答的五类错配与三条判据.md`（三篇并行会话草稿入库）、`knowledge/README.md`（去掉「未提交」表述，标明 264 已含三篇）、`TASKS.md`（本登记） · 1) 逐仓 `git fetch` 后按阶段批次推送（aicu-ss 7 / cane 1 / tomato 2，推后均已落后 0）；2) 复核 cane `CONFIRM` 按钮与 headless 回归已在库（`run_all` 145/145），交接单该项作废；3) 重建阅读器（241 篇）并跑 `check_reader.js` / `check_reader_mobile.js`，`KB_SITE_BASE` 写死 doubao.link 站点根；4) 产出并发布三仓结构对比 HTML。**未动** `specs/`；tomato 工作区 3 个改动文件与新增决策文档原样保留未提交

- [已收工·待提交] Doubao（新子仓 aicu-app-biped 立仓登记） · 2026-12-18 · `doc/B30-组织仓库登记簿.md`（新增「额外仓（第 13 个）」小节，登记 `aicu-app-biped` 定位/本地路径/远端待建/主仓关联）、`TASKS.md`（本登记） · 双足机器人单独立仓，方法按工程控制论五问组织（建模→能控能观→稳定→相平面与描述函数→综合），仓内 18 文件已 root-commit `34b235f`；主仓只做登记，**未改 specs/、未动他人未提交改动**
- [已收工·待提交] Doubao（物理神经元执行链知识补录 + 求解器 MVP） · 2026-12-18 · `knowledge/B-电子工程/B17-自研永磁步进替代线性电磁铁-三个新收益与七个新风险.md`（新建）、`knowledge/D-控制理论与系统/D17-物理神经元驱动链的带宽预算与相位锁定.md`（新建）、`knowledge/F-愿景与方法论/F29-BEAM的断点与策略编译-从手调电阻到物理ROM.md`（新建）、`knowledge/G-行业参考与竞品地图/G15-三只开源机械鸭的执行器路线与许可分层-2026-12.md`（新建）、`knowledge/E-案例与实测数据/E15-求解器MVP-单自由度静立与冲扰复位.md`（新建）、`knowledge/E-案例与实测数据/rc_step_solver_mvp.py`（新建，纯标准库可运行）、`knowledge/README.md`（总数 257→264、B/D/E/F/G 五行计数与说明，**该文件同时携带并行会话 H38 的未提交表头改动**）、`README.md`（新增「知识库批次：物理神经元执行链与策略编译」小节）、`TASKS.md`（本登记） · 把「自研永磁步进替代线性电磁铁 / 五级带宽预算与相位锁定 / BEAM 断点与策略编译（物理 ROM 模式库）/ 三只开源机械鸭与许可四层 / 求解器 MVP 单自由度静立」落成五篇教案 + 一个零依赖求解脚本；MVP 实测：静立平均 0.08 W（验证零电流保持）、标定自由度从 6 压到「传动比 + 定位刚度」2 个、并暴露优化器"贴边界解"缺陷；**未重建 reader.html**（生成物不入库）；全部数值为纯仿真量级假设，已在 E15 §1/§6 标明口径与 5 条缺陷
- [进行中] Doubao（三端计算分工入知识库） · 2026-12-17 · `knowledge/H-架构与组织/H36-计算放在哪一层-ESP32-S3本地判决与手机增强的三端分工.md`（新建）、`knowledge/README.md`（总篇数 254→255、H 行 36→37 并补 H36 条目）、`TASKS.md`（本登记） · 把"阅读器优化影响哪层 / ESP32-S3 能算什么不能算什么 / 计算交手机端省什么与代价 / 安全联锁必须本地"整理成 H36；仅改本机 PC 端知识库，未重建 reader.html（生成物不入库）

- [进行中] Doubao（知识库阅读器静态化与朗读改造） · 2026-12-17 · `knowledge/F-愿景与方法论/F28-追光朗读与混合语音打断-无障碍阅读器的行业做法与我们的取值.md`（新建）、`knowledge/build_reader.py`（重写：静态多页/L0–L4/kb-index/llms/sitemap/英文 lang 包裹）、`knowledge/_reader_template.html`（重写：语义骨架/朗读追光/四档语音打断/暂停解读图层/批注）、`knowledge/check_reader.js`（新建自检脚本）、`knowledge/README.md`（总篇数 253→254、F 行 27→28）、`scripts/lint_docs.py`（排除生成物 `knowledge/kb/`）、`.gitignore`（忽略生成物）、`TASKS.md`（本登记） · 补 F28 行业通用做法（WCAG 2.2 / APG / EPUB Media Overlays / DAISY / 沉浸式阅读器 / barge-in / 浏览器 TTS）并按用户默认值落地 P0 静态化 + P1 朗读追光 + P2 语音打断 + 主观暂停解读图层；生成后 node 自检与 headless 验证；**续：移动端适配**（`_reader_template.html`/`build_reader.py`：触控 48px、顶栏精简 + 搜索展开 + Aa 更多面板、底部两层控制条 + 更多抽屉、正文 16.5px/1.7、pre/table 横向滚动、追光留白与防遮挡、暗场默认 0.35、修 `header` 全局选择器误伤 `.hero`；新增 `knowledge/check_reader_mobile.js` CDP 双视口实测，`check_reader.js` 增补移动端断言，F28 增 §3.9）

- [进行中] Doubao（Boom 结构分析入知识库） · 2026-12-16 · `knowledge/H-架构与组织/H35-抄结构不抄宽松-前端起手模板的五层边界与配置表驱动.md`（新建）、`knowledge/README.md`（总篇数 252→253、H 行 35→36 并补 H35 条目）、`TASKS.md`（本登记） · 把 `boom/ARCHITECTURE-ANALYSIS.md` 整理成 H35 教案入库（五层边界 / 配置表驱动 / 存储单一出口 / 11 条别抄问题 / 起手模板改造清单 / 不跨仓共享代码的边界）；附各子仓优化方案（只读勘察，未改其他仓文件）

- [进行中] Doubao（garage-tycoon 对接 mvp） · 2026-12-02 · `knowledge/K-游戏化/prototype/`（`garage-tycoon.html`、`mvp-bridge.js`、`start-game.cmd`、`mvp对接方案.md`、`README.md`（新建）、`screenshots/`）、`TASKS.md`（本登记） · 按用户拍板落地三条：①钱包只承接外部收支（采购/广告/营业款结转）+ 右栏对账面板与结转按钮；②配件采购真扣款、余额不足拒单（不赊账不降级）；③广告曝光按「会话+广告位+30min 窗口」在 SQLite 唯一键去重、点击 60s 频控 + 会话封顶。另新增第二广告位（车间等候区，CPC）、客户报价决策玩法（广告曝光影响原厂件接受度）、2 个新故障 + 配件行会员卡升级。**跨仓**：只读 `bizflow-server/mvp`，为「结转入账」新增 1 个 `POST /api/v1/account/{id}/credit` 接口（该仓其余不动、未提交，已向用户报备；约束「bizflow-server 不再产生改动」与「结转必须真实入账」冲突时的取捨）。⚠️ 不碰 `specs/`、不碰 `knowledge/README.md` 与 `reader.html`（他人未提交改动）

- [进行中] Trae（本会话） · 2026-11-19 · `README.md`、`doc/A02-组织开发计划与仓库关系.md`（另含容器根 `../README.md`、`../AICU-SS-meta/README.md`） · 全仓进度核查（fetch 后 10 仓）+ 子仓与宪法 v0.9 对齐差距台账，回灌组织级入口文档

- [进行中] Doubao（本会话） · 2026-10-20 · `doc/D62-新工作法-效率评价与ABC分档.md`（新建）、`doc/D59-番茄灯归因前端与ESP32任务模型设计.md`（新建 + 增补 §8 目标架构）、`doc/D61-小程序全新构架改造计划.md`（新建）、`README.md`（回灌） · 「新工作法」效率策略 + 「归因前端与 ESP32 任务模型 + 目标架构（云边端四角色 / 认知分级 / 中间层双模式 / C6 选型）」设计 + 「小程序全新构架改造计划」，并回灌 README

- [进行中] WorkBuddy（aicu-app-cane-docs 上下文） · 2026-11-15 · `specs/aicu_witness_record.h`（增补 AIC_IMPL_VEHICLE=4）、`doc/A07-vehicle-impl-id升specs修宪案.md`（新建）、`TASKS.md`（本登记） · 载具域归因键升 specs（域中立极简 diff：impl_id 保留位 4 填 vehicle）；EVT_MODE_SWITCH 等 payload 不进 specs，归 aicu-app-cane-fw 代码仓。⚠️ 主动避开 README.md（Doubao 陈旧条目仍列 README 回灌，防 §0 同文件撞车）

- [进行中] Doubao（知识库补录） · 2026-12-01 · `knowledge/B-电子工程/B04-多级PN分压减速梯.md`（新建）、`knowledge/I-项目专题/TR-aicu-ss-ref-tarski/TR-GEAR01-分压梯三级教程.md`（新建） · 把「多级 PN 分压减速梯 + 三级搭建教程」落成知识库文章（原理篇 + 教案篇），锚定 `third_party/Gilgamesh/neuron_comparison/spice_output_test/single_neuron_test.cir`

- [进行中] Doubao（载具域知识补录 + 索引回灌） · 2026-12-01 · `knowledge/I-项目专题/CV-cane-docs/CV-FSM02-安全层的不可降级性与熔断.md`（新建）、`CV-HRI03-手部占用与站立任务的需求分层.md`（新建）、`CV-MECH02-形态可切不等于形态可行驶.md`（新建）、`knowledge/_2026-12-01-本对话知识归档-盲人跟随载具三线矩阵与安全红线.md`（新建，`_` 前缀不入索引）、`knowledge/README.md`（I 表 CV 行 + 总篇数）、`knowledge/I-项目专题/README.md`（CV 段表格 + 阅读路径）、`knowledge/reader.html`（`build_reader.py` 重建）；跨仓：`../aicu-app-cane/doc/_reference/doc-history/02-系统设计主文档-终版-2026-11-15.md`（§15 可切换清单补全 + 新增 §16 临替定位与安全红线） · 把盲人跟随载具的「安全层不可降级 / 手部占用需求分层 / 形态可切≠可行驶」落成三篇教案，并把对话终版的红线写回设计主文档

- [进行中] Doubao（交通流知识补录） · 2026-12-01 · `knowledge/D-控制理论与系统/D06-保护基线通道要付多少代价.md`（新建）、`D07-扰动积分与扰动离散度.md`（新建）、`D08-公交优先通道的可执行判据.md`（新建）、`knowledge/D-控制理论与系统/traffic_lane_model.py`（新建，可运行锚点）、`knowledge/_2026-12-01-本对话知识归档-高架车道分区与公交优先通道.md`（新建，`_` 前缀不入索引）、`knowledge/README.md`（D 段三行 + 一条使用说明，**只增量编辑、不提交该文件**：其内已有他人未提交的 B05/H08 回灌）、`knowledge/reader.html`（`build_reader.py` 重建） · 把「高架车道分区 / 扰动积分与离散度 / 公交优先通道的可执行判据」落成三篇教案 + 零依赖模型脚本

- [进行中] Doubao（可收纳盲杖知识补录） · 2026-12-01 · `knowledge/A-数理基础/A07-支撑三角形与收纳外径的尺寸链冲突.md`（新建）、`knowledge/_2026-12-01-本对话知识归档-可收纳静稳定盲道直行盲杖.md`（新建，`_` 前缀不入索引）、`knowledge/_2026-12-01-物料清单-可收纳盲杖BOM.md`（新建，`_` 前缀不入索引）、`TASKS.md`（本登记） · 把「三点支撑自立 + 错层收纳盲杖」落成一篇静力学教案 + 对话归档 + 打样 BOM；含两处对前轮的自我修正（`Ø16` 轮爬不上 4 mm 侧壁、错层只省一个半径）。**未动 `knowledge/README.md` 与 `reader.html`**，索引回灌待用户拍板（该文件同时承载并行会话未提交的改动）

- [进行中] Doubao（瞬态边缘与双中断对齐知识补录） · 2026-12-01 · `knowledge/D-控制理论与系统/D09-预测时刻与物理时刻的残差对齐.md`（新建）、`knowledge/F-愿景与方法论/F11-无常驻固件的瞬态计算范式.md`（新建）、`F12-意图封装.md`（新建）、`knowledge/H-架构与组织/H09-哪个状态该永久存.md`（新建）、`knowledge/_2026-12-01-本对话知识归档-瞬态边缘与双中断对齐.md`（新建，`_` 前缀不入索引）、`knowledge/README.md`（D/F/H 三段各 +1/+2/+1 行，**只增量编辑、不提交该文件**：其内已有他人未提交的 B05/H08 回灌）、`knowledge/reader.html`（`build_reader.py` 重建，若本机依赖缺失则跳过） · 把「瞬态计算范式 / 双中断时序残差对齐 / 存储写域判据 / 意图封装」落成四篇教案 + 对话归档；锚点全部改用 `specs/*.h` 真实宏与 `doc/A11`、`doc/A12`、`doc/A08` 真实章节，不编造行号；安全主张按「三个必要条件 + 反例」降级，不写绝对不可入侵

- [进行中] Doubao（分段信标导航知识补录） · 2026-12-01 · `knowledge/A-数理基础/A10-分段接力的到达判定与节点间距.md`（新建）、`knowledge/B-电子工程/B07-定向扬声器与多源混音的可辨识边界.md`（新建）、`knowledge/C-神经科学/C08-听觉方位分辨与节奏配对.md`（新建）、`knowledge/D-控制理论与系统/D11-确认驱动接力的调度与降级.md`（新建）、`knowledge/_2026-12-01-本对话知识归档-极简手杖的分段信标导航与滴嗒协议.md`（新建，`_` 前缀不入索引）、`knowledge/README.md`（A/B/C/D 四段各 +1 行 + 一条说明）、`knowledge/reader.html`（`build_reader.py` 重建）、`TASKS.md`（本登记） · 把「极简手杖 + 场景外置算力 + 滴/嗒/嘟声码 + 用户按键确认驱动的分段信标接力」落成四篇教案 + 对话归档；无专属代码仓，锚点全部落在知识库内文件与本批归档章节，不编造行号

- [进行中] Doubao（志愿者互助与银发视觉协助知识补录） · 2026-12-01 · `knowledge/G-行业参考与竞品地图/G09-BeMyEyes产品与志愿者体系对标.md`（新建）、`G10-公益主体与技术服务方的收益解耦.md`（新建）、`knowledge/F-愿景与方法论/F13-志愿者自治与开源式能力晋升.md`（新建）、`F14-银发远程视觉协助的场景分层与直播入口.md`（新建）、`knowledge/_2026-12-01-本对话知识归档-志愿者互助与银发视觉协助.md`（新建，`_` 前缀不入索引）、`TASKS.md`（本登记） · 把「Be My Eyes 对标 / 公益主体与技术服务方收益解耦 / 志愿自治与 fork 式能力晋升 / 银发场景分层与直播入口」落成两篇外部地图 + 两篇方法论教案 + 对话归档；并按用户指示回灌 `knowledge/README.md`（F 表 +2、G 表 +2、F 段说明 +1）与 `reader.html`（121 篇）。无源码锚点已在各篇顶部显式声明，所有规模/续航/人力数字标注为估算；提交 README 时**一并携带并行会话此前未提交的 B05/H08/H09/D09/F11/F12 索引行**（同一文件无法分离，已按用户指示提交并在说明中注明）

- [进行中] Doubao（公共场景硬件需求主体 × 中立网关知识补录） · 2026-12-01 · `knowledge/F-愿景与方法论/F16-需求主体的三分法与硬件不可让渡项.md`（新建）、`knowledge/G-行业参考与竞品地图/G11-公共场所应答方的需求采集与根因定责.md`（新建）、`knowledge/H-架构与组织/H10-中立网关的双接口与责任切割.md`（新建）、`knowledge/_2026-12-01-本对话知识归档-公共场景硬件需求主体与中立网关.md`（新建，`_` 前缀不入索引）、`knowledge/README.md`（F/G/H 三段各 +1 行 + 一条说明）、`knowledge/reader.html`（`build_reader.py` 重建）、`TASKS.md`（本登记） · 把「硬件不可让渡项与需求主体三分法 / 公共场所应答方需求采集与根因定责 / 中立网关双接口与责任切割」落成三篇教案 + 对话归档；锚点全部落在 `doc/智能导盲手杖系统设计_v1.1.md` §6.5/§11/§13.1 与知识库内文件，不编造行号；金额/比例/法条一律按「量级假设 + 义务结构口径」写，不写条文编号

- [进行中] Doubao（硬件双刷闭环 × HDN 计量单元知识补录） · 2026-12-01 · `knowledge/D-控制理论与系统/D12-双触确认闭环与计量时点.md`（新建）、`knowledge/H-架构与组织/H12-计量单元的命名与语义剥离.md`（新建）、`knowledge/F-愿景与方法论/F17-单人全栈的AI分工与串行排期.md`（新建）、`knowledge/_2026-12-01-本对话知识归档-硬件双刷闭环与HDN计量单元.md`（新建，`_` 前缀不入索引）、`knowledge/README.md`（D/F/H 三段各 +1 行 + 一条批次说明）、`knowledge/reader.html`（`build_reader.py` 重建，若本机依赖缺失则跳过）、`TASKS.md`（本登记） · 把「ESP32 视角的双触闭环计量 / 计量单元命名与语义剥离（Token→HDN）/ 单人全栈的 AI 分工与串行排期」落成三篇教案 + 对话归档；无专属代码仓，锚点全部落在知识库内既有文章与本批归档章节，不编造行号

- [进行中] Doubao（ADC→具身黑匣子知识补录） · 2026-12-02 · `knowledge/A-数理基础/A11-ADC量化与原始码到工程值的换算.md`（新建）、`knowledge/B-电子工程/B09-片选选通与总线字节的可信边界.md`（新建）、`knowledge/H-架构与组织/H13-C的最小运行时与汇编混编边界.md`（新建）、`H14-配置快照与基线绑定.md`（新建）、`knowledge/F-愿景与方法论/F18-证据型产品的三方采信链与年检.md`（新建）、`F19-有限急救的责任切割与预案执行器.md`（新建）、`F20-从原始采样到采信链的读法.md`（新建，六篇顺序导读）、`knowledge/README.md`（A/B/F/H 四段共 +6 行 + 一条批次说明，按用户拍板「只补 README、不重建 reader.html」执行）、`knowledge/_2026-12-02-本对话知识归档-从ADC回调到具身黑匣子.md`（新建，`_` 前缀不入索引）、`TASKS.md`（本登记） · 把「ADC 量化与定点换算 / 片选与总线字节边界 / C 最小运行时与汇编混编 / 配置快照与基线绑定 / 证据型产品三方采信链与年检 / 有限急救责任切割」落成七篇教案 + 对话归档；无专属代码仓，锚点全部落在 `specs/aicu_witness_record.h`、`specs/aicu_hal.h` 真实宏与 `doc/A11`、`doc/A12`、`doc/B19`、`doc/D52` 真实章节，不编造行号；**未重建 `reader.html`**（本机未验证 markdown 依赖）

> **Doubao P1 算电协同条目已移入 §6 完成记录（2026-10-20，工作项1-5 完成并提交推送）。**

### ⚠️ 并发告警（非本条目，但任何进入本仓的 AI 必须知悉）

截至 2026-10-20，主仓工作区存在**未提交改动**，已于本轮由用户授权一并提交推送（显式 add、禁 `git add -A`）。提交后工作区应干净：

```
 M README.md                                        ← 方向提案回灌 + P1 落地回灌（中英双语）
?? doc/（三张方向提案卡 + 设计注记 + 可视化 + bench 功耗协议）
?? specs/kat/                                      ← 跨仓黄金测试向量（sha256/sha512 v1）
?? tools/ss-sim/ss_dvfs.c/.h + tests/test_dvfs.c     ← P1 工作项3
 M tools/ss-sim/{main.c,Makefile,CMakeLists.txt,tests/run_tests.c}
?? TASKS.md                                        ← 本文件
```

> 上述内容由 Doubao（本会话）按用户指令「按顺序做 3~5 然后 git 推送」提交。
> 提交前 `git status --short` 逐个确认；只显式列自己的文件。
>
> ⚠️ **2026-12-01 更新**：实现域已迁出主仓，上表 `tools/ss-sim/*.c` 现存于
> `SSeed/tools/ss-sim/`（`ss_dvfs.c`/`ss_dvfs.h`/`tests/test_dvfs.c` 随迁，SSeed `14eeee2`）。
> 上方 `??` 清单是当时快照，**勿按其中的路径去主仓找代码**；主仓只余 `doc/` 与 `specs/`。

🔴 **提交纪律**：本仓存在并行工作时，

- **禁止** `git add -A` / `git add .` / `git commit -a`
- 只准**显式指定自己改动的文件路径**提交
- 提交前必须 `git status --short` 逐个确认
- 否则会把他人半成品一并提交（详见 `../CONSTRAINTS.md` §4.5）

---

## 1. 本仓定位（一句话）

AICU-SS 架构的**底盘定义**：宪法 + 标准接口 `specs/`（含跨仓 KAT）+ 工具链。无任何子仓也能独立成立和运行。

## 2. 当前状态

| 项 | 状态 | 证据 |
|---|---|---|
| 宪法版本 | ✅ **v0.9**（2026-10-19 升格） | `d281ac2 feat(specs): 方向 A 升 specs——新增 specs/aicu_witness_record.h`；annotated tag `v0.9` |
| 认证基线 | cert **7/7** + 单测 **392/392**（本机 MinGW gcc 16.2 实跑，2026-10-20） | ⚠️ **历史口径勿再照抄**，演进：320/320（原基线，含 S10 `test_bus_dma`）→ 357（P1 落地，DVFS 8 组）→ 391（T-A 尾近似标定）→ **392**（T-A′ 修复 + 重构 1 条断言）。本机 `test_network` 两条非确定性失败本次**未复现**，见 §5 第 2 条 |
| 本地同步状态 | ⚠️ 本轮已 `fetch`，`origin/master` = `9fb9307`；**本地 master 仍停留在 `4cb046c`**（落后 12 提交，未 merge） | 见 §5 风险条第 3 项 |
| `specs/` 标准层 | 5 个 .h + 1 个 KAT 文本 | `aicu_export.h` / `aicu_hal.h` / `aicu_neuron_interface.h` / `aicu_neuron_net.h` / `aicu_synapse_interface.h` + `specs/kat/sha256-v1.txt` |
| 跨仓黄金测试向量 | ✅ v1 已发布（2026-10-20） | `specs/kat/sha256-v1.txt`（64B 分块边界组）+ `specs/kat/sha512-v1.txt`（128B 分块边界组，应 cane C6 Ed25519 需求补） |
| 记录格式规范 | 🟡 **草案阶段，未升 specs** | `doc/B25-记录格式规范草案-方向A.md` |
| 方向 A 升 specs 触发条件 | 🟡 **2/3 已满足，未执行** | 提交 `3f69081`：bizflow T6 + cane T6（触发条件由 cane M3 修正为 cane T6）；第三域 watchdog 待定 |
| 宪法升格流程 | ✅ 流程已定义（2026-10-20） | `../CONSTRAINTS.md` §六 |
| 对齐宪法版本声明（各子仓） | ⚠️ 全部待声明 | 见 §4 第 9 条 |

## 3. 任务清单

| # | 任务 | 负责 | 状态 | 验收标准 |
|---|---|---|---|---|
| M1 | **方向 A《记录格式规范》升 specs/** | 主仓侧 | ✅ **已完成（v0.9）** | `d281ac2` 已落地 `specs/aicu_witness_record.h`；修宪案见 `doc/A06-记录格式规范方向A升specs修宪案.md`。升格后反查各子仓影响面 → 转为 M2 |
| M6 | **澄清宪法版本不一致** | 本轮（WorkBuddy） | ✅ **已完成（2026-10-20）** | 结论：**无版本冲突，根因是本地未 fetch**。v0.9 真实存在于远端 master；cane 声明正确无需回退。详见 §5 风险条第 1 项 |
| M2 | 通知各子仓在 README 顶部补「对齐宪法版本 + 对齐层级」 | 待派 | 🟡 **进行中**（watchdog 已交） | 验收：四自有仓 README 均有声明；文档层对齐须附技术债清单。**进度**：watchdog ✅ `dbd2ff7`（v0.9 + 第一应用锚层级 + TD-1~TD-7）；bizflow / cane / tomatolight 待派（cane 的 docs/T6 已对齐 specs v0.9，README 顶部声明仍缺） |
| M3 | **组织元数据仓 `AICU-SS-meta` 建设** | 用户裁决 → 本轮（WorkBuddy）执行 | ✅ **已完成（2026-10-20）** | 已建独立 git 仓（根目录子文件夹，不违反 §一.2）并 **push 至 gitee 组织（main 分支）**；收纳三份组织文档的版本化镜像 + `scripts/sync-org-docs.sh`；**AI 记忆 `.workbuddy/memory/` 为用户决定的本机本地、git 忽略项，不纳入本仓**（后续 commit `260b49c` 移除）；根目录副本仍为权威实时副本，meta 为只读镜像/备份（避免 reintroduce 双权威）；establish `a955790` + 剔除记忆 `260b49c` |
| M4 | 主仓 remote 改为组织地址 | 用户 | 🟢 待办 | `git remote set-url origin https://gitee.com/aicu-ss/aicu-ss.git` |
| M5 | 番茄灯两仓归属确认（`thetomatolight` / `TheTomatoLight4Wechat`） | — | ✅ **归属已澄清**（应用域④ 第一实体锚 + 配套小程序，见 `../AGENTS.md` §3）；🟢 仅剩**本地是否克隆**待用户定 | 依据：主仓 `doc/B30-组织仓库登记簿.md`（7/7 在册） |
| M7 | **两份组织级入口文档合并（降级执行）**：容器根目录 `AGENTS.md` 降级为"导航+硬约束速查"，权威入口交主仓 `doc/A02-组织开发计划与仓库关系.md`（受 git 保护）；`CONSTRAINTS.md` 加横幅保留为主仓未覆盖的补充 | 用户裁决 → 本轮（WorkBuddy）执行 | ✅ **已完成（2026-10-20）** | 本文件 §3 表格 + 风险条已对齐；任何冲突以主仓文档为准（见 `../CONSTRAINTS.md` 顶部横幅） |

### 3.1 方向提案 · 任务卡（未入拍板清单，待认领）

> 三张卡位于 `doc/`，状态为 **proposal**，**不改变收敛版已定结论**（Witness 先行 / Egress Node /
> 先封印后上总线 / append-only），能力边界不变（防伪造+防篡改，非防劫持）。
> 认领前请先读收敛版「速览」，确认自己要做的确实未被覆盖。

| # | 方向卡 | 负责 | 状态 | 阻塞关系 | 验收标准 |
|---|---|---|---|---|---|
| P1 | **算电协同变频调度** — 变频器范式 → 边端 DVFS，状态机 + 排队论建模，ss-sim 仿真 | Doubao（本会话） | ✅ **已完成（工作项1-5，2026-10-20）** | 不依赖 M6（不进 specs/，只动 tools/ss-sim/） | 见卡片 §8：调度模型有可复核数学表达 ✅（设计注记 §3/§4）；`--dvfs` 仿真可复现 ✅（LCG + 8 组单测全绿）；bench 功耗协议文档化 ✅（cane-sdk 锚，doc/）；零警告双构建 ✅（Makefile+CMake，MinGW gcc 16.2）；README 与卡片回灌 ✅。⚠️ 本条原记「demo 省 71.4%、f_soft_floor 保守上界成立」，**已被同日 T-A/T-A′ 轮修正**为「75.8%」「尾近似保守 5~10 倍」，引用以 §6 T-A/T-A′ 条目为准 |

#### P1 遗留项（2026-10-20 T-A 轮，WorkBuddy）

> 设计注记 §6「待仿真确认的项」共 3 项。T-A 完成第 1 项（尾近似标定），并**推翻了立项判断**
> ——详见 [doc/D55-算电协同尾近似标定-设计注记增补.md](doc/D55-算电协同尾近似标定-设计注记增补.md)。
> 关键实测（本机，20 seed 聚合）：实测 G2 miss 率 **0.1432**，95% CI [0.1385, 0.2181]，
> 而 M/D/1 尾近似只预测 0.0899 → **尾近似不是保守，而是乐观（安全方向的错误）**。

| # | 事项 | 负责 | 状态 | 阻塞 |
|---|---|---|---|---|
| T-A | 尾近似标定（Wilson 区间 + 多 seed 聚合 + 分辨力判据 + ε 扫描表） | WorkBuddy | ✅ **已完成（2026-10-20）** | 不依赖 M6；不动 `specs/` |
| **T-A′** | **修 OFFLOAD 空转**（`n=(long)(bw·dt)` 截断为 0 → 卸载永不发生，57.5% 节拍纯空转） | WorkBuddy | ✅ **已完成（2026-10-20）**：累加器配额，约 5 行 | 已获用户裁决"保留并完整回灌" |
| T-A″ | 尾近似保守性校正（预测 0.097 vs 实测 CI 上界 0.009~0.021，保守 5~10 倍） | 待派 | 🟢 待办，**T-A′ 阻塞已解除** | 无 |
| T-B | P-state 档位切换暂态功耗（设计注记 §6 第 2 项） | 待派 | 🟢 待办 | 无 |
| T-C | SATURATED 降级阈值量化（设计注记 §6 第 3 项） | 待派 | 🟢 待办 | 无 |
| M8 | 本机 `test_network` 间歇性失败确认（是否 Linux/MinGW 平台专属） | 待派 | 🟢 待办 | 需 Linux CI 复跑 |

**T-A′ 效果（默认演示场景，实测）**：省电 **71.4% → 75.8%**（↑ 反而更高，因空转时无线发射机白开）；
G2 统计 deadline 由**超标 7 倍**（实测 14.3%）变为**达标**（实测 0%，CI 上界 0.91%）；
G3 后台任务 9/14 → **14/14**；OFFLOAD 节拍 57.5% → 3.75%；平均队列 3.13 → 0.77。
G1 硬实时 miss 保持 **0**。⚠️ 旧数字"省 71.4%"系**空转状态下**的产物，勿再引用。
| P2 | **RC 神经元定点稳定性** — `Δt<τ/2` 欧拉稳定 / Nyquist / 定点近似，实验核不进 specs/ | 待认领 | 🟢 可开工 | 不依赖 M6 | 见卡片 §8 |
| P3 | **云边感知可信通道** — 见证链 C4/C5 由"账本"升级为"感知数据→云端"可信通道 | 待认领 | 🟢 **可开工（阻塞已解除）** | 见卡片 §8 + 下方"P3 对齐依据" |

### P3 对齐依据（M6 澄清后确立）

P3 触及记录格式（C4 时钟可信度 / C5 UNKNOWN 对账），此前因宪法版本不明而挂起。现已确认：

- 基准 = **`specs/aicu_witness_record.h` v0.9**（域中立，只定义封套骨架 + 判决核状态字段布局
  + 算力归因 + 链式哈希布局 + 锚点，**不定义 payload 语义**）
- 因此 P3 的"感知数据 → 云端"属于**应用域 payload**，**不得**写进 specs/，
  只能在 `firmware/`（EXAMPLE）或本仓 `tools/` 内定义，再按 v0.9 封套封装
- 与 cane-sdk 的对齐关系：cane 已声明基准 v0.9，P3 与之**同基准、不同 payload**——
  参考其设计思路，不引入代码依赖（`../CONSTRAINTS.md` §一.1）

**排序建议**：P1/P2 与宪法解耦，可先推；P3 现在也已解锁，但开工前建议先读
`specs/aicu_witness_record.h` 全文（约 200 行）确认封套字段，避免二次返工。

## 4. 交互协议

1. **状态唯一来源**：本文件。状态变化必须回写并提交，不得只在对话里说。
2. **验证回报**：任何"跑通/通过"必须附命令与输出摘要；跨仓基线数字须注明来源提交。
3. **specs/ 只读**：改 specs/ 等同修宪，走 `../CONSTRAINTS.md` §六 流程。
4. **子仓不得反向改 specs/**：子仓认为需变更，只能在本仓提草案文档（§6.1）。
5. **并行互斥**：开工前登记 §0；撞车停手交用户仲裁（`../CONSTRAINTS.md` §4.3）。
6. **回灌纪律**：新增 `.c`/`.h`/测试文件，同一提交内更新本文件与 README（§4.4）。
7. **提交纪律**：禁止 `git add -A`，详见上文 §0 并发告警与 `../CONSTRAINTS.md` §4.5。
8. **提交规范**：commit message 用中文、`类型: 描述` 格式（feat/fix/docs/chore）。
9. **README 双语**：中文改动必须同步 `| EN:` 英文行（本仓既有约定）。
10. **结论回灌**：若结论影响组织级定位，须回灌本仓 README 与容器根目录 `../AGENTS.md`。

## 5. 风险与备忘

- ✅ **宪法版本已澄清**（原 M6，2026-10-20）：**不存在版本冲突**。
  此前"v0.9 不存在"的判断是**误判**——根因是本地未 fetch，`origin/master` 落后远端 12 个提交。
  `git fetch` 后确认：远端 `master` = `9fb9307`，`v0.9` = `d281ac2`，
  `specs/aicu_witness_record.h` 确实存在。**cane-sdk 的基准引用正确，无需回退。**
  🔑 **留下的教训（已升为纪律）**：本组织多 AI 各自推送，**本地落后是常态**。
  判断"某物是否存在"之前必须先 `git fetch`。据此已修订 `../AGENTS.md` §5.1 第 2 条。
- ⚠️ **M8｜本机 `test_network` 间歇性失败（2026-10-20 正式登记，补上原"另行登记"缺口）**：
  `tests/test_network.c:105/:108` 的 `spike_total` 断言（均属 `test_network_multilayer`），
  在本工具链上**非确定性**（多次运行失败 1~2 项不等）；隔离基线（仅 ss_net 源 +
  test_network，不含 ss_dvfs）同样复现 → 证明与 P1 算电协同无关。
  **2026-10-20 复核（T-A′ 轮再次确认）**：本轮实跑 **392/392 全绿，两条失败仍未复现**。
  故其定性须修正为**间歇性**而非"恒定存在"——此前"357 中 355~356 通过"只是某次运行的快照，
  不应被当作稳定基线引用。疑为工具链/平台差异（原 320/320 基线在 Linux CI 达成）。
  属 ss_net 既有问题，不越界修复。**待 Linux CI 复跑确认是否平台专属。**
- ✅ **本地落后已消除（原第 3 条风险，2026-10-20 复核后撤销）**：`git fetch` 后实测
  **HEAD = `origin/master` = `227cd45`，落后 0 / 领先 0**，工作区干净。
  此前"落后 12 提交（`4cb046c` → `9fb9307`）"是工作区有未提交改动期间的历史状态，
  已由后续提交（含 `227cd45`：ss-sim CMakeLists 补 `ss_bus_dma.c`，修双构建缺口）消化完毕。
  🔑 **保留的教训不变**：判断"某物是否存在 / 落后多少"之前必须先 `git fetch`。
- ✅ **两份组织级入口文档并存（已解决，2026-10-20）**：用户裁决「容器降级」——
  容器根目录 `../AGENTS.md` 降级为"导航 + 硬约束速查"，权威组织级入口交主仓
  `doc/A02-组织开发计划与仓库关系.md`（受 git 保护，原 M7）。
  `../CONSTRAINTS.md` 加横幅保留为主仓未覆盖的纪律补充。冲突以主仓文档为准。
- ✅ **组织级文件无版本保护（已解决，2026-10-20）**：用户裁决执行 M3 —— 已建独立 git 仓
  `AICU-SS-meta/`（根目录子文件夹，git 操作在自身仓内，不违反 §一.2）并 **push 至 gitee 组织（main 分支）**。
  容器根三份组织文档（`../AGENTS.md`/`../CONSTRAINTS.md`/`../clone-all.md`）的**版本化镜像/备份**现存入该仓
  （establish `a955790`；剔除记忆 `260b49c`）。
  **AI 记忆 `.workbuddy/memory/` 为用户决定的本机本地、git 忽略项，不纳入本仓。**
  **关键约定**：根目录副本为权威实时副本，meta 为只读镜像/备份；改后跑 `AICU-SS-meta/scripts/sync-org-docs.sh`
  同步提交。remote：`https://gitee.com/aicu-ss/AICU-SS-meta.git`。
- **specs/ 只放 .h 与 KAT 文本**：KAT 为"输入→输出"字面值清单，非代码，
  故允许置于 `specs/kat/`，不构成跨仓依赖（§二）。
- **KAT 边界**：v1 只锁 SHA-256 基础原语。链式哈希构造的黄金向量须待 M1（记录格式升 specs）后才能发布——
  过早发布等于把某个子仓的现行设计升格为标准。

## 6. 完成记录

- **2026-12-24（TM-06 计时归属教案入知识库，Doubao，本地 commit，未推送）**。
  - **新建** `knowledge/I-项目专题/TM-番茄灯/TM-06-计时归属-设备自己数还是App数.md`：25 分钟由谁数（App-only / 固件-only / 两边都数先到先赢，判据=失效时谁承担）/ "字段被持久化"≠"逻辑被消费"（`duration_sec` 存了不用户、40s 后仍 `armed:true` 的真机证据）/ 单核实现到期的三个细节（在主循环观测 armed 跳变而非各入口分别记起点、改时长要重锚、`duration=0` 定义成不限时、重启不跨断电累计）/ 借 `intensity` 当状态子码的代价与偿还时机 / 颜色是输出映射且映射表作为能力上报 / 规范推断不可写成既成事实（https 页连私网 http，豆包内嵌浏览器实测可通而 Chrome 未测）/ 失效条件 / 一句话判据。
  - **来源**：`aicu-app-tomato` 2026-12-24 C6 单硬件 MVP 真机（`SET_MODE(1,1500)`→`ARM`→`remaining_sec` 倒数→到期自动 `disarm` + `EVT_STATE_CHANGE intensity=0xFD`）。口径细节见该仓 `doc/🟠-decision/18-番茄钟标准流程-从App到灯.md`。
  - **未做**：`knowledge/README.md` 总篇数与分区计数**未重测**（本轮只加 1 篇，未重建 `build_reader.py` 阅读器），下次动知识库时一并校正，别据旧口径宣称总数。

- **2026-12-17（H37 番茄工作法母体—子体架构入知识库，Doubao，本地 commit，未推送）**。
  - **新建** `knowledge/H-架构与组织/H37-母体与子体-番茄工作法如何经抽象端口协调番茄灯等执行子体.md`：概念归属≠运行依赖 / 职责边界表 / 分层架构与依赖方向（界面→应用编排→领域核心→抽象端口←子体实现）/ 母体 8 模块 / 6 个抽象端口 + 场景对象 / 三层状态与阶段到时处理 / 硬件边界 / 建议落地结构 / 9 步开发计划（P1–P9）/ 8 项未决 / 自测题。
  - **索引回灌**：`knowledge/README.md` 总篇数 255→256、分区合计 233→234、H 行 37→38 并补 H37 条目；`knowledge/build_reader.py` 重建阅读器（文章 233 篇）；`node knowledge/check_reader.js` 结构自检 0 错误（44 条存量 `file:///e:/` 外链告警）。
  - **口径**：只存讨论稿与开发计划，未改任何代码；未 push。

- **2026-12-17（续）B41 文档小修订 + 复发覆盖，doubao-subagent-aicu-ss doc，本地 commit，未推送**。
  - **cane html 口径更新**：另一路已固化 `html/tests/test_browser.js`（headless Edge CDP 点击回归，无 msedge 时 SKIP 不计失败）并接入 run_all；复跑 `node tests/run_all.js` 实测 **4 套 145/145**（test_core 35 · test_schema 58 · test_browser 26 · e2e_http_test 26，e2e 补 1 断言 25→26）。文档同步：结构文件清单补 test_browser.js；流程注记补 CMD_ACTIONS 含 CONFIRM 边界确认按钮（CMD_STR 6，跨 holder 先 pending_confirm 再 CONFIRM 落地）。
  - **过时表述修正**：原「子仓抄本漂移门禁待统一 sync」条已改为已闭环——2026-12-16 主控统一 sync 后 verify `VERIFY OK (3 repo(s), 29 file mapping(s))`，LF 归一化口径，93ae601 版 bus_protocol.h 已同步三仓；本轮复查 verify 仍 OK（3 repo / 29 mapping）。
  - **纪律**：未改任何固件/前端源码；lint 无新增 INDEX_MISSING/PHANTOM（存量 MISFILE 2 / NH 4 / RM 36 不变）；shot 快检 markup PASS、console 0、裂图 0；复发覆盖同一 app_id `app_17m46fe4ya7`。

- **2026-12-17（三仓应用结构对照 HTML 文档，doubao-subagent-aicu-ss doc，本地 commit，未推送）**。
  - **交付**：`doc/B41-三仓应用结构与对照地图.html`（单文件自包含、原生 JS、内联 CSS/SVG、零外网依赖、离线 file:// 可开）；`doc/README.md` B 表登记 B41、计数 30→31。lint 复跑无新增 INDEX_MISSING/PHANTOM（aicu-ss 存量 MISFILE 2 / NH 4 / RM 36 不变）。shot 快检：markup PASS、console 0、裂图 0。
  - **内容依据**：逐仓读码核对 cane / tomato / watchdog 目录分层、核心状态机与调用链；三张对照表——三仓横向、与 boom 五层模板对照（依据 `boom/ARCHITECTURE-ANALYSIS.md` + knowledge/H35 教案）、与常见 React/Vite SPA / 嵌入式固件+上位机 / 小程序+云函数结构对照。
  - **测试数字（本地实测 2026-12-17，msys2 UCRT64 gcc/g++ 16.2.0 / make 4.4.1 / node v22.23.2）**：
    - cane：html `node tests/run_all.js` 118/118（core 35 / schema 58 / e2e 25）；fw `make testall` 10 套 580 断言 / 0 失败；sdk `make test` 8 个 C 程序 / 0 失败（announce 54 passed）。
    - watchdog：html `node tests/run_all.js` 652/652（11 套）；fw `make testrun` 15 程序 2478 checks / 0 失败（main_test 未进 testrun 顺序；README 口径 16 程序）。
    - tomato：html `node tests/run_all.js` 32 套 683/683；fw sim `make test-api` 47 PASS / 0 FAIL，KAT 12/12。
  - **纪律**：未改任何固件/前端源码；构建产物已在各仓清理；未碰 specs/、未写其他仓文件；tomato `html/TASKS.md` 他 agent 未提交改动原样保留。
  - **发布**：doubao-html 应用 `app_17m46fe4ya7`，release `7720076342527839160` finished（online_url 经 present_files 交付，不入正文）。

- **2026-12-17（msys2 实跑 C 套件 + KAT；lint 存量 REF_MISSING 研判，doubao-subagent-aicu-ss，本地 commit，未推送）**。
  ① **两入口实跑全绿**（gcc 16.2.0 / make 4.4.1 / cmake 4.5.1，PATH 临时加 `C:\msys64\ucrt64\bin;C:\msys64\usr\bin`）：
     - `pwsh tests/build.ps1`：test_sha256 **12/12** KAT v1（含 55/56/63/64/65/119/120 分块边界 + 1000B）、test_seal **45 PASS / 0 FAIL**、test_bus_handler **47 PASS / 0 FAIL**、test_port **22 PASS / 0 FAIL**，合计 126 断言，`ALL PASS`。
     - `make test`：同口径复跑，KAT 12/12、seal 45、bus 47、port 22，全部退出码 0。无编译/运行失败，未改任何 C 源码。
  ② **lint 存量处置**：REF_MISSING 40 → 36。实修 4 处本地现存 typo：`doc/B36…` 两处 `` `doc/README` ``→`` `doc/README.md` ``（索引文件缺后缀）；`doc/B28` 两条 C40/C41 归档文档引用补 `_archive-C类-2026-12/` 前缀（与同节 C37/C50/C36 已归一的行同口径）。
  ③ **未改清单（按 `doc/00-检查记录.md` 判例）**：
     - 历史快照（A* 修宪案 / B11 ADR / 实验记录）引旧 specs 头（`aicu_bal.h`、`aicu_features.h`）与旧 ss-sim 测试（`test_v05/network/neuron/synapse/noise/mismatch/dual.c`、`run_tests.c`）——不改路径，归档 README 兜底。
     - 跨仓指向：D52/D53 在 `aicu-infra/sseed/tools/ss-sim/doc/`、`scenarios/data` 在 cane、`fw/doc/` 与 `🟠-decision/` 三档在各 app 仓——lint 只在本仓解析，留待跨仓校验。
     - 规划未落地：`impl/simulator/`；模块名/成对记号（`impl/crypto/sha256`、`sha256.c/h`）；`doc/D68-…` 在 bizflow 未找到，存疑待核。
     - NUMBER_HINT 4 项（不同范围/对象/时点）与 MISFILE 2 项（deliberate 跨区放置）按判例只研判不改。
  ④ **纪律**：构建产物（*.exe/*.o）已 `make clean` 清理，`git status` 只含本轮改动文档；未碰 `specs/`、未写他仓文件；未 push。

- **2026-12-16（P1 缺陷 3：vendor_impl CRLF 假报修复 + lint_docs 扩展 / knowledge 台账自检，doubao-subagent-aicu-ss，本地 2 commits，未推送）**。
  ① **`scripts/vendor_impl.ps1`**：`Get-Sha` 改为哈希前 CRLF→LF 归一化（UTF-8 文本 → 去 CR → UTF8 字节 SHA-256 → 小写 hex），纯换行差异不再误报 MASTER DRIFT，真实内容改动仍报红；脚本保持纯 ASCII、无 BOM，兼容 PS 5.1 / 7。
  ② **`impl/MANIFEST.txt`**：[files] 摘要口径统一为 LF 归一化（与 `Get-Sha` 同口径，头部注释写明）。9 条 impl/ 文件摘要本就是 LF 口径未动；6 条 specs 头（export/hal/neuron_interface/neuron_net/synapse_interface/witness_record）由旧 CRLF 磁盘快照口径（raw 字节）重记为 LF 口径，内容本身无漂移；`aicu_bus_protocol.h` 追记 93ae601（source/channel 枚举拆分）漏更——旧摘要 `6278e587…` 对应改前 blob，现记当前母版 blob LF 摘要 `637f54e8…`。
  ③ **验证（本机 autocrlf=true）**：修前 verify 在母版检查 abort，报 10 条 MASTER DRIFT；修后母版 16 条全过（MASTER DRIFT = 0）。子仓侧仍报 14 条 STALE COPY：其中 12 条为 cane/watchdog 的 6 个 specs 头——子仓 `.vendor/impl.lock` 缓存的是旧 raw 口径摘要，待主控收工后统一 `vendor_impl.ps1 -Command sync` 重写 lock 即清；另 2 条（tomato `.vendor/specs/aicu_bus_protocol.h`、watchdog `specs/aicu_bus_protocol.h`）是真实陈旧抄本，仍为 93ae601 前的旧变体，待 sync 复制新母版。反向自证：临时副本改 1 字节 → 摘要变（真漂移不被吞）；LF↔CRLF 互换 → 归一化后摘要不变（换行假报已消）。
  ④ **`scripts/lint_docs.py`**：REPOS 扩入 `aicu-infra/bizflow`、`aicu-infra/sseed`、`aicu-ref/cane-demo`；新增 `--all` 自动发现容器内带 README.md / doc/README.md 的仓（跳过 `.git`/`node_modules`/`AICU-SS-meta`/`conversations` 等）；`archive` 纳入历史快照目录标记；新增 knowledge 台账自检（KNOWLEDGE_COUNT / KNOWLEDGE_GAP / KNOWLEDGE_MISFILE，H 系列信息项不计失败）。
  ⑤ **knowledge 自检口径**：总篇数 = `knowledge/` 递归全部 .md（含分区 README 索引、`_` 前缀归档、根层 README 与扩写规范）；分区篇数 = 该分区递归全部 .md（含子索引 README）；编号系列 = `A-K` + 数字 + `-` 开头。实测总篇数 253 = 台账 253；11 分区 231 + 根层 22。台账 B 行原记 12、实测 13（矩阵处本就写 13），已更正为 13。H 系列：编号在册 35 篇、最大 H35、无断号；H 目录 36 个文件，差额为编号错位的 `B10-精度裁剪与三级查询链.md`。另有两篇跨区放置（`H-架构与组织/B10…`、`K-游戏化/A14…`）系按教学区 deliberate 放置，前缀与目录不一致，列 MISFILE 供人工复核。
  ⑥ **lint 存量（未改他仓文档）**：`--all` 8 仓合计 153 项待研判——cane REF_MISSING 33；tomato MODEL_CONFLICT 1 / NUMBER_HINT 2；watchdog NUMBER_HINT 3 / REF_MISSING 30；bizflow LINK_BROKEN 9 / NUMBER_HINT 1 / REF_MISSING 9；sseed LINK_BROKEN 4 / REF_MISSING 9；cane-demo 无问题；tarski REF_MISSING 6（多为跨仓指向主仓 specs/doc 的指针）；aicu-ss MISFILE 2 / NUMBER_HINT 4 / REF_MISSING 40（均为本仓历史文档存量，未在本轮修）。
  ⑦ **未做 / 遗留**：未跑 sync，未写 cane/tomato/watchdog 仓内任何文件；子仓 lock 与 bus_protocol 陈旧抄本由主控统一处理；aicu-ss 自身存量 REF_MISSING/NUMBER_HINT 未清；`specs/` 未碰。

- **2026-12-16（续）**：**新增 H29 从异常清单反推系统边界（Doubao，主仓本轮 1 commit，未推送）**。
  ① 教案 `knowledge/H-架构与组织/H29-从异常清单反推系统边界-为什么前提校验必须前移.md`（218 行）：六断点（① 拿不到卡 ② 资格未生效 ③ 进场被拒 ④ 进得去出不来 ⑤ 出来账错了 ⑥ 不走闸机）；前提失效 + 后置暴露；可预判性作为责任分界（静态/时间/计数/状态 四类可算，现场型不可算）；设备在替政策执法（"机器不好用"常是"政策没有可读界面"）；错误的传染性（一次未闭合行程在后续每次尝试各计一笔）。三个算例：限次耗尽不等式（70 次/月第 19 天用 62 → 可支撑 2.45 天 < 剩余 11 天）、时段边界误差区间跨边界必报 UNCERTAIN、1 次缺失 → 3 次被拒即触限制阈值。
  ② 索引回灌 `knowledge/README.md`：篇数 247 = 分区 225 + 根层 22，H 区 30 篇；`reader.html` 已重建（gitignore 内）。
  ③ 跨仓落点：`aicu-app-cane/doc/🟠-decision/32-出行资格与异常预判-开发说明.md`（commit `03b55cb`，草案未落码）。

- **2026-12-16（续）**：**新增 H28 可扩展性的边界（Doubao，主仓本轮 1 commit，未推送）**。
  ① 教案 `knowledge/H-架构与组织/H28-可扩展性的边界-什么必须不动什么可以一直加.md`（203 行）：可扩展性的真判据是"加一个东西要改几处"（新驱动数 / 注册表行数 / 是否触碰会话状态机）；不可动核（五态机、禁 toggle、`slot-busy`、TTL、审计出口、`(epoch,seq)` 围栏）vs 可加壳（驱动 / 输出样式 / 配对方式 / 采样策略）；总线优于引脚但换来共因故障；模拟是瓶颈（可用 ADC 仅 1~2 通道）。三个算例：I2C 10 器件 10 Hz 占用 4.5%、按键 30 ms vs 轮询 100 ms 漏检 70%、I2C 地址 112 但同类器件实限 2~8。三道红线：不绕状态机 / 不阻塞主循环 / 审计单一出口。
  ② 索引回灌 `knowledge/README.md`：篇数 246 = 分区 224 + 根层 22，H 区 29 篇；`reader.html` 已用 `build_reader.py` 重建（gitignore 内）。
  ③ 口径仍以 `find knowledge -name '*.md' | wc -l` 实测为准（本轮 246）。

- **2026-12-16**：**双灯接续与双开双控知识化（Doubao，主仓本轮 1 commit，未推送）**。
  ① 新增教案两篇：`knowledge/H-架构与组织/H26-一份状态多个呈现-为什么接续不该靠迁移.md`（session/intent/presentation 三分离、幂等键 `sessionId|epoch|seq`、`(epoch,seq)` 字典序围栏、重锚 vs 逐跳递减、定容环形表深度由 `TTL×事件率` 决定、不做 CRDT 的理由）、`H27-位置决定通断-双控的目标状态语义与身份分权.md`（电工双控三性质映射、目标态语义禁 toggle、CAS + 回执 + 离线更严者胜、静音是输出开关不是会话状态、断电回默认态与 `discarded/mustRecord`、`control|request` 身份分权）。七节骨架按 `_扩写规范-A13模板.md`，各含 3 个数值算例（均标"量级推算"）。
  ② 对话归档：`knowledge/_2026-12-16-本对话知识归档-双灯接续与双开双控.md`（16 条判据 / 落了什么没落什么 / 5 个未决问题）。
  ③ **索引口径修正（重要）**：`knowledge/README.md` 旧记"251 篇 = 11 分区 230 + 根层 21"含两处虚高——I 区按递归误算为 69，实测 60；根层旧记 21，实测归档 19 + BOM 1 + README + 扩写规范 = 22。本轮以 `find knowledge -name '*.md' | wc -l = 245` 为准重写顶部四行与分区表（223 + 22），并在文首注明旧数应为 243、本轮 +2。**今后该文件只认 `find` 实测**。
  ④ 生成物：`knowledge/reader.html` 已用 `build_reader.py` 重建（在 .gitignore 内，不入库）。
  ⑤ 未做：`specs/` 未碰；两仓代码侧的接线（按钮→`press()`、SSE 广播、L2 沙箱宿主）仍是空位，见归档 §4。

- **2026-12-15**：**B36 `impl/` 初始化与文档治理六阶段收官（Doubao，主仓 `c9db56c`–`e96160c` 9 commits，五仓全部推送）**。
  ① **Phase A5`impl/seal`**：只上升四件纯逻辑（链式哈希 / 48B 锚点 / 后端契约 / 大端序列化器），记录 schema 与字节布局永远留 app。cane 切换后做改造前后对照实验：`git show HEAD:fw/src/envelope.{h,c}` 取回旧实现，新旧各编 `cmp_emit.exe` 跑固定 3 条 emit，`hash/seq/len/uptime` 与最终 48B anchor 全部 **IDENTICAL**（`a5e027db…`、`49e0827…`、`46f3885…`），顺带修掉旧实现 body 超内部缓冲的栈溢出 UB（新版显式返回 `-1`）。tomato 挂起，三条真实理由：走 mbedtls 后端、NVS 已有旧算法 seal 记录会断代、`offsetof(evt,hash)` 裸切片带 padding。
  ② **Phase A6`impl/bus`**：只上升三件不带协议假设的纯函数（`aicu_bus_hex/unhex`、`aicu_bus_cmd_token/cmd_name` 精确全等、`aicu_bus_evt_to_json` 键序固定），**不含线路编码**——`specs/aicu_bus_protocol.h` 只定义语义，cane 走二进制帧、tomato 走 HTTP+JSON，编码无法共用。过程中发现 tomato `HttpEventsApi::_parseCmd` 的真实缺陷：`strstr(body,"ARM")` 排在 `DISARM` 之前，`"DISARM"` 含子串 `"ARM"`，**停用被解析成启用**；母版留了 REGRESSION 用例，tomato 源码未动（待拍板）。
  ③ **Phase A7`impl/transport`**：只上升端口形状 `aicu_port_t{ctx,send,recv}` + `aicu_port_write_all`（非阻塞部分写循环，零推进判失败防死循环）+ 内存管道桩；泵与帧解析不上（`cane/fw/src/dock_link.h:17-29` 是 HMAC-SHA256 + 防重放 + S0–S4 的完整协议，属 cane 域）。`cane/sim/port_mem.c` 故意不切：绑 `CV_DOCK_MAX_FRAME` 域常量且无第二个字节流消费方，理由写入 `MANIFEST.txt` NOTE。
  ④ **门禁**：四套件 126 断言 `ALL PASS`；`vendor_impl.ps1 -Command verify` → `VERIFY OK (2 repo(s), 14 file mapping(s))`；`MANIFEST.txt` `[files]` 15 条 / `[targets]` 14 条（cane 11 + tomato 3）。
  ⑤ **Phase B/C/E/F**：D52–D68 共 17 份分流（sseed 7 / cane 1 / tomato 5 / bizflow 1 / knowledge 升格 3），`doc/README.md` 建 17 行迁移指针；C36–C51 共 16 份 `git mv` 归档 `doc/_archive-C类-2026-12/`；编入 9 篇教案并新建 `knowledge/I-项目专题/FW-公共实现/`，knowledge 实测 **225 篇 = 11 分区 204 + 根层对话归档 21**（较 12-14 的 213 增 12）；cane/tomato/bizflow 三仓 README 回灌。`B36` 状态行、§4 六行表、§7 全改结项。
  ⑥ **padding 实测补记**：`aicu_evt_record_t` `sizeof=64`、`offsetof(hash)=25`，padding 落在 `@12–@15`。零初始化与赋值拷贝摘要一致（`…f724881`），而**取自栈垃圾的对象摘要随 `-O0`/`-O2` 变化**（`…6c1d41c9` vs `…fcc87ca`）——切片哈希的稳定性完全依赖调用方零初始化，这是 tomato 切 seal 前必须处理的那一刀。
  ⑦ **未完成（诚实项）**：DUP01/DUP02 无原文不编造（B36 §7 已声明）；tomato `_parseCmd` 缺陷未修；sseed / tarski / cane-demo 三仓 README 按用户要求"先不动"。
  ⑧ **推送**：主仓 `6dd7800..e96160c`(master)、cane `0b91cae..921941d`、tomato `528f68c..3481c41`、sseed `17e448d..7053901`、bizflow `bd4b2b9..7f315f6`(main)，全部 exit=0；先 fetch 后 push，五仓 behind=0。⚠️ 本仓 32 项他人未提交改动原样保留未碰（其中 `knowledge/README.md` 因 Phase F 计数口径必须回灌，改动仅限标题行与分区表，已单独说明）。

- **2026-12-04**：**B01 WebGL 写实工作台原型（WorkBuddy/小玄子，未提交、未推送）**。承接同日游戏化方案的 V1 切片，新建 `knowledge/B-电子工程/prototype/webgl-schmitt-workbench.html`（约 26 KB，单文件、原生 WebGL、零外部资源）。内容：程序化几何（木工作台/示波器/面包板/触摸片/探针/噪声源/线缆）+ Phong 光照 + 可旋转缩放相机；示波器屏为运行时 2D Canvas 上传的动态纹理；θ/VT−/σ 三滑块与五个预设（F11 达标/脏环境/无滞回/阈值过高/吞双击）；点击「施加两次触摸」后 4× 慢放探针点地并逐帧画波形，结束按 B01 判据给出 chatter/漏检/侥幸/通过。校验：JS 语法通过、Node 桩环境执行无运行时引用错误、独立 Python 复算预设 spike 数 2/2/3/0/1。诚实边界：程序化几何 + Phong，非照片级 PBR，未上 glTF/HDRI。未碰 `knowledge/README.md`、`reader.html`、`K-游戏化/prototype/`；未提交、未推送。

- **2026-12-04**：**B-电子工程目录游戏化方案（WorkBuddy/小玄子，未提交、未推送）**。通读 `knowledge/B-电子工程/B01`–`B09` 九篇后，新建单文件 `knowledge/B-电子工程/游戏化方案-电子工程.html`（约 39 KB，零依赖，双击可开）。内容：否掉"答题闯关"劣化方案 → 核心循环（读现场/设旋钮/跑一次/读失败签名/改一处复测）→ 三幕九关机制表（判决与时序 B01/B03/B09；剂量与能量 B02/B04/B06；通道与形态 B05/B07/B08）→ 跨关代价账本八条守恒律 → V1/V2/V3 分层落地与四验收口径 → 来源映射与诚实边界。内嵌 B01 施密特阈值台（Canvas + 纯 JS，五个预设：F11 达标 / 脏环境 / 近似无滞回 / 阈值过高 / 带宽过宽吞双击），预设触发数用独立 Python 复算核对（2/2/3/0/1）。校验：JS 语法通过、HTML 标签闭合与页内锚点零缺陷。**未碰** `knowledge/README.md`、`reader.html`、`K-游戏化/prototype/`（他人未提交改动）；未提交、未推送，留用户批次。

- **2026-12-02**：**knowledge/README.md 索引回灌 + reader.html 重建（WorkBuddy，提交 `4cc98f0` 之后的收尾）**。扩写后 118 篇编号教程中有 23 篇未进总索引（A12/A13、D13、J01–J07、K01–K13）。① `knowledge/README.md`（+39/−2）：开头分类口径改为「A–H 学科主线 + J 按非遗技艺 / K 按游戏化应用各立专题 + I 按工程仓反推的项目支线（收尾）」；A 表补 A12/A13 两行（含 12-02 钝楔与刃长更正的口径指针）、D 表补 D13 一行；H14 之后、I 段之前新增 J（7 篇）与 K（13 篇）两个完整分类段（各带一段「为什么单独立专题」的说明与 README 链接）；I 段说明同步改写。**机器校验**：按表格首列正则统计，条目 116 + 加粗带 ⭐ 的 F01/F02 两行 = **118/118 全覆盖，表格零缺失、零重复、零幽灵行**。② `knowledge/reader.html` 用 `python build_reader.py` 重建：174 篇 / 5.60 MB，分类 A13/B9/C8/D13/E9/F20/G12/H14/I1/J8/K15。**未碰** `knowledge/build_reader.py` 与 `knowledge/J-非遗剁面/prototype/`、`knowledge/K-游戏化/prototype/`（另一会话 garage-tycoon 联调中，见 §0 登记）。⚠️ 已知：`build_reader.py` 递归扫全部 `.md`（只跳过 `.` 开头目录与 `_` 开头文件名），故 K 计数 15 = 13 篇教案 + `README.md` + `prototype/mvp对接方案.md`；该文件是联调方案文档而非教案，留在阅读器里不影响教案正文，如需剔除须改生成器（属他人文件，未擅动）。

- **2026-12-02**：**知识库全部编号教程按 A13 模板扩写（WorkBuddy，未提交，留用户批次）**。用户诉求：12 月以前的教程写得太少，按 A13 的格式与深度扩写全部编号教程。范围经用户拍板：A-K 全部编号文件、只学格式与深度（不硬塞 A13 数值）、目标 200-250 行/篇。执行：先建 `knowledge/_扩写规范-A13模板.md`（七节骨架/纪律/自检清单，内部文件不入索引），再分 4 批并行子 agent（A/B/C/D → E/F 上/F 下 → G/H/J+K → A11 补漏）。**结果：118 篇编号教程全部达标（≥200 行、§0-§7 齐全），0 篇未达标**；git diff 显示 93 个 tracked 文件 +9584 行，其余为未跟踪新文件。质量抽查 A01：原文锚点/数值全保留，七节齐全，直觉有"类比+两处失效+后果"层次。A13 专属数值（454Hz/1.8751/200GPa）仅存于 A13/J02/归档/规范，未混入其他主题。**未碰** `README.md`、`reader.html`、`build_reader.py`（他人未提交改动）、`_2026-12-*` 归档。⚠️ 注意：目标文件多为未跟踪新文件；提交时须显式列路径，禁 `git add -A`，并留意 README/reader.html 尚未随篇幅变化更新索引（待用户拍板是否回灌）。

- **2026-12-02**：**知识库 12 月钝楔/宽刃口径回灌（WorkBuddy，未提交，留用户批次）**。以 A13/J02 的 12 月新口径修正早期文档正文残留：① `knowledge/A-数理基础/A12-冲击起裂与切向撕裂的断裂判据.md`——头部钝楔声明已有但正文 11 处仍是旧锐刃/V 刃/托盘搓动/合力摩擦窗口/精确深度控制口径，逐处补「就地钝楔修正注」（与原文既有 3 处注同风格），指向 J02；核心结论「不切透才撕得开」不变，旧正文保留作被否定的对照。② `knowledge/J-非遗剁面/J05`、`J07`——压溃临界力 `L=300→350mm`、`F_need=18N→21N`（与 J03 §2.2「按 21N 起算、总压 33N 余量 1.6 倍」对齐；J05 自身「余量 1.6 倍」本就按 21N 算，18N 是漏改残留）。**未改** A01（与更正域无交集）、`_` 归档历史记录（含 §10「低约 4 倍」与 J02 §3.5「1.3 倍/差 26%」的数字冲突，待用户裁定）。三个目标文件为未跟踪新文件（整批剁面知识库尚未入库）；`git status` 另有 `knowledge/build_reader.py` 为他人未提交改动，未触碰。

- **2026-12-01**：**泛在 I/O 云 × 双杖融合——三篇教案 + 归档记录 + 索引回灌**（Doubao，提交 `bcf3b82`(部分入库) / `a92a9db`）。
  ① 新增 `knowledge/A-数理基础/A09-多传感器融合的三问与三层仲裁.md`：位置（卡尔曼，连续状态+协方差）/ 存在（贝叶斯）/ 类别（D-S，含 `m(Θ)`）是三个数学对象，不能共用一个置信度；两路测距 3 cm+15 cm 融合后 `σ≈2.94 cm`（`1/9+1/225=1155.6`）；贝叶斯 LR 算例先验 0.2→后验 0.983（仅视觉 0.368）；`K=0.12` 可组合、`K→0.9` 须换 Yager；**触觉接触是硬证据，不参与投票**，直接置栅格并反向校正传感器权重。
  ② 新增 `knowledge/C-神经科学/C07-触感迁移的生理边界与空间编码.md`：四类机械感受器（RA-I 峰值 20–40 Hz / RA-II 200–300 Hz / SA-I / SA-II）；阈值随部位与年龄升高，腰部按 1/8 敏感度作量级推算（指尖 0.03 µm→腰部约 0.24 µm，老年 ×2–5）；韦伯—费希纳要求 `A∝F^γ` 指数映射；8 点位≈45° 扇区、3 m 处横向分辨 3 m，更细方位靠差频而非加点位；**频谱只能迁移不能复制**（纹理主能量可达 2 kHz vs LRA/ERM 80–300 Hz）；持续事件必须变速否则 RA 适应。
  ③ 新增 `knowledge/D-控制理论与系统/D10-反馈闭环的延迟预算与抖动.md`：五段串联预算 5+10+20+10+15=60 ms；验收用 P95/P99 + 抖动 `σ<15 ms` 而非均值；由 80 ms 因果窗口反推 60 ms 上限；**`0.5 m 检出 → 净余量 −0.02 s`**（1.2 m/s、选择反应 0.4 s）证明"降低延迟不改善人的反应时间"，优化顺序应先买检出距离；P95>60/>80/P99>100 三级降级。
  ④ 新增 `knowledge/_2026-12-01-本对话知识归档-泛在I-O云与双杖融合的双模式导盲杖.md`（`_` 前缀不入索引）：五轮推演链、与仓内既有对象关系、知识落库映射、重叠处理、未成篇条目（泛在 I/O 体系 / 8 通道 BOM / 场景脚本 / 校准指标 / 安全分层）、事实三档口径、两处必要条件；并点明设计稿 §7.4.3 反馈载体为**腕带/臂带**、本轮升级为**腰带 8 通道**，该取舍无实测数据，故 C07 未把 8 通道写成结论。
  ⑤ 索引回灌：`knowledge/README.md` A 表 +A09、C 表 +C07、D 表 +D10，批次说明 +1 段；`reader.html` 本地重建 **128 篇 / 2.93 MB**（A 9、C 7、D 10），该文件在 `.gitignore`，未入库。**回灌过程中发现这三行在 `bcf3b82` 已存在，形成重复，已在 `e7f6cf6` 去重（各保留一行）**——教训：回灌前应先在 HEAD 里 grep 目标编号，而不是只看上一轮的自我报告。
  ⑥ 校正与自查：三篇篇幅 176 / 140 / 160 行，均在模板 120–200 区间；锚点逐条 grep 复核，修正了初稿两处**章节指错**（D10 原写"§6 实时性条目"→ 实为 §6.1/§6.3；C07 原写"§7.4.3 学习/解放模式差异"→ 实为"采集差异"），并改正一条**说反**的架构描述（Core 0 才是硬实时感知/反馈核）。
  ⑦ 并行处理说明：`A09` 与 `README.md` 的回灌行已被并行会话的 `bcf3b82` 一并入库（该提交同时带了他人 5 篇教案与 3 份 doc，非本轮可分离）；本轮 `a92a9db` 只显式 add `C07`、`D10`、归档、`TASKS.md` 四项。**未 push**，按偏好留作批次。
  ⑧ 报告回传：`doc/智能导盲杖系统开发指南与需求报告.docx`（89,204 B）/ `.pdf`（839,854 B）从云主机取回本地仓，MD5 与源端逐一比对一致（`69665f3…` / `6783f02…`），docx 的 17 个 zip 条目校验通过；云主机原件保留。

- **2026-12-01**：**仿生单足栖息与物理神经元接管——四篇教案 + 归档记录 + 索引回灌**（Doubao，提交 `406b70e`）。
  ① 新增 `knowledge/A-数理基础/A08-风扰下单足栖息的力矩预算.md`：蒲福风级→动压 `q=½ρv²`→风矩 `C_d·q·A·h_w`→重力恢复力矩 `m·g·h_c·sinδ`→纠偏预算 `M_c ≥ M_w·G − m·g·h_c·sinδ_allow`；三档重量 × 3/5 级风的算例；反直觉结论「越轻的机身要越大的 `M_c`」；§5 明确修正上一轮 `0.28–1.06 N·m` 属**重力偏心口径**而非风载（严格风压口径只有 0.278 N·m）。
  ② 新增 `knowledge/B-电子工程/B06-电磁线圈的三重角色与恒流驱动的不变性.md`：突触「`(NI)²/g²` 的确定性」/ 人工肌肉「平均电流的线性度」/ 相线「`T/3` 的相位精度」三种角色；修正「恒压换线圈吸力腰斩」→ **1/4**（`F∝(NI)²`，饱和区近似平台）；`τ=L/R` 变不变取决于轴向是否同比放大；铜耗 `P=j²·ρ·V_Cu` 与匝数无关；24 路常通 15.4 W 的账与「永磁偏置 / 短气隙」两条出路。
  ③ 新增 `knowledge/C-神经科学/C06-神经肌肉的四层冗余与拮抗配置.md`：3 轴 × 2 向 × 4 层 = 24 的编号体系；四层对应**四个正交失效方向**（力矩充足 / 连续性 / 收敛性 / 可回中性）；备用静息偏置 0.2–0.3 与接管空窗 `t_detect+t_build+t_stroke`；共同激活「买刚度不买力矩」的功耗账；单层失效矩阵。
  ④ 新增 `knowledge/F-愿景与方法论/F15-功能迁移的四段接管与软件退场判据.md`：S0→S3 四段（先搬节律、后搬稳态）；三条准入「可观测 / 可回退 / 有对照」须同时成立；「撤掉软件看指标」的假接管实验；把上一轮「彻底剥离所有软件」收紧为**摘回路、留三项约束**（自诊断 / 人可介入 / 可举证）。
  ⑤ 新增 `knowledge/_2026-12-01-本对话知识归档-仿生单足栖息无人机与物理神经元接管.md`（`_` 开头不进索引）：本轮 16 步推演链、与既有文档的对应关系、四处自我修正（吸力 1/4、力矩口径、`τ` 标度、「全摘软件」）、五条未成篇的理由（8051 对标 / 军事场景 / 命名发音 / 商用四死坑 / 可滑行盲杖）。
  ⑥ 索引回灌：`knowledge/README.md` A 表 +A08、B 表 +B06、C 表 +C06、F 表 +F15，F 段说明补一段（标注四篇无专属工程仓、锚点在知识库内）；`reader.html` 本地重建 **125 篇 / 2.86 MB**（A 8、B 6、C 6、F 15），该文件在 `.gitignore`，未入库。
  ⑦ 并行处理说明：提交时 `git status --short` 逐个确认，只显式 add 本轮 7 个文件；工作区中他人的 `doc/` 三份 HTML+MD 与 `B05`、`D09`、`F11`、`F12`、`H08`、`H09` 六篇讲义**原样保留、未暂存、未提交**。本轮 README 的 diff 仅含本轮 5 行（并行会话此前的索引行已在更早提交中入库），不存在「带他人索引行」问题。

- **2026-12-01**：**cane-vehicle 对话知识归档——四篇教案 + 归档记录**（WorkBuddy，提交 `0ab1927`）。
  ① 新增 `knowledge/A-数理基础/A05-比例的抽样误差与样本量.md`：定性饱和（9–17 次，中位数 12–13；意义饱和 16–24）与比例估计（`n=z²p(1−p)/ε²`：43/96/151/385）是两种样本量；有限总体校正算例（N=200 时 96→66）；Wilson 与 `k=0` 上界（n=20→16.1%，n=10→27.8%）。**不重推** `SD-CERT01`/`SD-DVFS03` 已有结论，只指路；新增的是「p 未知 + 绝对误差 ε」这条另一用途的公式族。
  ② 新增 `knowledge/I-项目专题/CV-cane-docs/CV-HRI02-面向视障用户的无障碍问卷.md`：可访问性树映射、原生控件四类隐式语义、`aria-valuenow` 与 `aria-live` 分工、`:focus-within` 焦点环、数字键增强的作用域边界；核心论点「ARIA 用得越少越好」——`doc/22` 全文仅 5 个 `aria-` 属性。
  ③ 新增 `knowledge/F-愿景与方法论/F09-手册先行与概念验证对话.md`：手册是承诺清单非交付物；四种验证方法分工；Wizard of Oz 被操纵的是「系统智能」被测的是「人的行为」（据此判定「人扮演车」为误用）；道具比喻必须主动讲失效点；四条地基 M2/M5/M10/M15 构成行程的最小完备集；门禁按「必须硬件才能回答」排序；弃用 A/B 命名的术语治理理由。
  ④ 新增 `knowledge/_2026-12-01-本对话知识归档.md`（`_` 开头不进索引）：产出物清单、知识点落库映射、三条未成篇的及原因、索引待回灌清单、事实核对说明。
  ⑤ 事实核对：文献数字全部联网复核（Hennink & Kaiser 2022 / Guest 2006 / Hennink 2017 / Malterud 2016 / Braun & Clarke 2021）；代码锚点逐条 grep 验证；**一处自我修正**——实为「焦点在选项上直接按数字键 1–9」，非「Alt+数字键」。算例全部代回验算（含修正 383→381）。
  ⑥ `reader.html` 本地重建：**90 篇 / 1.94 MB**，三篇新文均已入索引（A 5、F 9、CV 5）。
  ⑦ 索引回灌（用户指示补做）：`knowledge/README.md` A 表 +A05、F 表 +F09、I 表 CV 4→5、「共 45 篇」→46；`I-项目专题/README.md` CV 行 4→5、CV 段表格 +CV-HRI02、阅读路径插 `CV-HRI01→CV-HRI02`。校验：逐目录实文件数 WD 6 / CN 6 / CV 5 / CF 3 / BZ 6 / TM 6 / TR 7 / SD 7 = **46**，与索引一致。
  ⑧ 补第四篇 `knowledge/F-愿景与方法论/F10-前端交付物的无人值守自证.md`（`--dump-dom` + `document.title` 结果通道、`file://` 不透明源、四类断言模板、测试自指假失败）。**成文前重跑实测，修正了归档里一条错话**：原记「加 `--allow-file-access-from-files` 也不稳」不成立——实测同目录 `eval=2/docLen=104`、跨目录同样通过；准确说法是「有效但依赖能控制启动参数」，注入法的优势改为「少一个活动部件」（无 `onload` 时序、无 `src` 相对路径问题）。另实测 `let` 不挂 `window`（`w.secret=undefined` 但 `w.eval('typeof secret')='number'`）。`--dump-dom` 0 字节一条未能复现，成文中已标注为操作经验而非定理。

- **2026-12-01**：**组织内 8 仓基础科学教案 + 知识阅读器**（WorkBuddy）。
  ① 新增 `knowledge/I-项目专题/`，编码 `{仓库码}-{模块码}{序号}-{主题}.md`（WD/CN/CV/CF/BZ/TM/TR/SD），
  由 8 个子 agent 分仓读源码后编写 **40 篇**入门教案（生活类比→概念→公式/协议帧→源码锚点→误区→自测题）。
  ② 新增 `knowledge/build_reader.py` + `_reader_template.html`，生成自包含 `reader.html`（75 篇、1.55 MB）：
  全文搜索、分组目录、文章 TOC、选中文字批注、localStorage 持久化、批注定位/编辑/删除、深浅色、JSON 导入导出。
  批注 schema `aicu-knowledge-annotations/v1`，含 `for_ai.instruction` 与逐条 `question`，可直接交给 AI 追问。
  ③ 校验：40/40 通过命名、锚点可 grep、≥2 有效锚点、参考答案、篇幅、合规词审计；索引与总入口链接 0 断链；
  Edge 无头截图布局正常；CDP 全链路实测「选区→批注→高亮→导出 JSON」成功。
  ④ 未改任何业务源码；子 agent 报的 4 条代码风险经抽查均未复现，未采信。
  ⚠️ 本轮全部新增/修改文件**未提交**，待用户明确许可后按显式路径提交。

- **2026-12-01**：**doc/ 与 knowledge/ 物理编号重命名收口**（WorkBuddy）。
  ① `knowledge/` 34 篇按 `{类别}{序号}-{主题}.md` 命名（A–H 分类不变，类内按重要性重排）；
  `knowledge/README.md` 八张分类表按新编号升序重排，并注明顶部锚点 `B14-数学模型拆解.md`
  位于 `../doc/`（校验器按 knowledge 目录查找时的正常外部引用）；顺带修正残留简称
  「环形缓冲区.md」→ `D01-环形缓冲区与确定性延迟.md`。
  ② 全容器按旧文件名扫描补修 7 处代码注释：`specs/aicu_hal.h`、
  `SSeed/firmware/ss-balance-v1/aicu_bal.h`、`SSeed/tools/ss-sim/{main.c,ss_dual.h,ss_ringbuf.c,ss_ringbuf.h,ss_synapse.c}`；
  另修正 `knowledge/E-案例与实测数据/E03-硬件双比例式免疫性.md` 中被误改的硬件原理图路径
  （`SSeed/hardware/ss-balance-v1/schematic.md`，物理↔宪法映射见 `doc/B16-SchematicDiagram.md`）。
  ③ 校验：独立旧文件名残留 **0**，Markdown 链接断链 **0**，knowledge 八表编号全升序。
  ⚠️ 本轮 doc/ 62 + knowledge/ 34 的重命名及引用修复**尚未提交**，待用户明确许可后按显式路径提交。

- **2026-10-23**：**陈旧任务 #26/#27 验证性复核销项**（WorkBuddy/小玄子）。任务系统中 #26「接线 main/summary 与 README 同步」/#27「构建验证与提交推送」滞留 pending，经核查为**状态未更新而非工作未完成**——方向 B 收尾本体已于 2026-10-19 完工推送（`6ce1e8b` 代码+双 README 同步+修宪案、`382dc59` JJG 760 误引更正、`bf4c905` S19 占位）。本次按「trust but verify」从干净重建复跑全部验收面：`make all` 零警告；`make test` **392/392**（310→392 为 dvfs/bus_dma 等后续批次增长，无回归）；默认模式 cert **AICU-Ready 7/7 + 年检层 T9/T10/T11 全 PASS，exit 0**；文件模式五路径（`--baseline`/`--compare`/`--verify-seal` 干净均 exit 0，篡改 fingerprint/seal 均 exit 1）；固件侧 `make cert` 同过（7/7 + 年检层 exit 0）。**跨实现确定性实证**：ss-sim（impl_id=0）与固件（impl_id=1）T9 指纹逐位一致（`895d0434...`），且与 10-19 记录相同——双实现数学等价 + 确定性跨周复现双确认。任务 #26/#27 标记 completed，本记录为销项依据。
- **2026-10-22**：**组织开发计划队列刷新 + M2 进度回记**（WorkBuddy/小玄子）。
  ① `doc/A02-组织开发计划与仓库关系.md`：S10（`c3c4ba3` DMA 直写 + CI）、
  S11（`37daa96` kicad-extract 对 Tarski 验证）均已完成——自「未开始/占位」表与
  开发队列出队（原 P0/P1），新 P0 让位 M2 收尾；S19 阻塞注记更新为「watchdog S1-1
  已落地（`5b0c3e7`），待 S1-2/S1-3/S2/S3」；修正过期口径「单测 320/320」→
  **392/392**（2026-10-20 实跑，演进链照 TASKS §2 注）；补「应用侧进展」段
  （watchdog A1/A2、bizflow T10 A1/A2 + A4 UTC 拍板）。
  ② M2 状态回记：watchdog ✅ `dbd2ff7`（README 对齐声明：宪法 v0.9 + 第一应用锚
  层级 + 技术债清单 TD-1~TD-7），bizflow / cane / tomatolight 待派。
  ③ §0 清理：WorkBuddy KAT 向量轮条目结转（`specs/kat/sha256-v1.txt` 已发布且被
  watchdog A2 以 12/12 消费，KAT 纪律闭环）。
- **2026-10-20**：**P1 遗留项 T-A（尾近似标定）完成**（WorkBuddy）。
  交付：`ss_dvfs_calibrate()`（多 seed 蒙特卡洛 + Wilson 95% 区间 + 可裁决判据 + 所需样本数）、
  `ss_dvfs_eps_sweep()`（ε → 档位/能耗/实测 miss 对照表）；新增测试 2 组共 24 条断言，
  `mingw32-make test` **392/392 全绿**（原 367；T-A +24、T-A′ 净 +1）；既有 8 组核心断言未改动。
  **口径修正（向后不兼容）**：`actual_g2_miss` 分母由 `g2_done` 改为 `g2_arrived`
  （原分母引入存活者偏差，使低档位显示虚低 miss 率）；仿真结束未服务完的 G2
  已超时计 miss、未超时计 `g2_unresolved`，不再静默丢弃。
  **核心结论两次反转**：① 无偏口径下尾近似**乐观**（实测 0.1432 vs 预测 0.0899，CI 上界被击穿）
  → **推翻**立项判断"过度保守"；② 修好 OFFLOAD 空转后尾近似**保守 5~10 倍**
  → 立项判断**重新成立**。完整机制：空转 bug 污染标定数据，把保守性掩盖成"击穿"。
  文档：`doc/D55-算电协同尾近似标定-设计注记增补.md`。
- **2026-10-20**：**P1 遗留项 T-A′（OFFLOAD 空转）完成并保留**（WorkBuddy；用户裁决"保留并完整回灌"）。
  修法：带宽配额改由累加器承载（`offload_acc += bw·dt`，够 1 个发 1 个，余量不丢），约 5 行，
  **不动状态机结构**、不改 `specs/`。
  效果（默认演示场景实测）：省电 **71.4% → 75.8%**（↑ 反而更高——空转时无线发射机白开 P_tx）；
  G2 统计 deadline 由**超标 7 倍**（实测 14.3%）变**达标**（实测 0%，CI 上界 0.91%）；
  G3 后台 9/14 → **14/14**；OFFLOAD 节拍 57.5% → 3.75%；平均队列 3.13 → 0.77；G1 miss 保持 **0**。
  ⚠️ **对外数字已按修复后回灌**（README 中英双语 + 本文档 + 设计注记）；
  旧"省 71.4%"系**空转状态下**的产物，勿再引用。
  附带：miss 数随 ε 的单调性断言在容量充足后失效（噪声主导），已改为"各 ε 下 CI 上界 ≤ 0.05"。
- **2026-10-20**：P1 算电协同完成（工作项1-5）。工作项1-2（调度模型+五态状态机设计注记+可视化）、3（`tools/ss-sim --dvfs` 仿真核 + 8 组单测，Makefile/CMake 双构建零警告，demo 当时口径省 71.4%、G1 零 miss、f_soft_floor 标定保守上界成立）、4（cane-sdk 锚 bench 功耗协议 doc/）、5（README 云边具身 P1 落地回灌 + TASKS.md 完成记录）。已提交并推送（详见 §5 本机 2 项既有失败备注）。
  ⚠️ 本条"省 71.4%"与"f_soft_floor 保守上界成立"两项结论**已被同日 T-A/T-A′ 轮修正**
  （分别为 75.8% 与"尾近似保守 5~10 倍"），引用时以 T-A/T-A′ 条目为准。
- **2026-10-20**：建立本文件（组织级并行纪律落地轮）。
  同轮新增 `specs/kat/sha256-v1.txt`（跨仓黄金测试向量 v1）；
  容器根目录 `AGENTS.md` / `CONSTRAINTS.md` / `clone-all.md` 同步修订（并行互斥、跨仓 KAT、
  宪法向下触发、回灌纪律、提交纪律、文档漂移修正）。
- **2026-10-21**：**M8 PC 侧 proc 进程设计文档 + PID→proc 术语清扫**（WorkBuddy）。
  触发：小程序仓 M8 PC 侧 proc 进程轮（S-A~S-D 软件半）同源；用户拍板术语 PID→proc（OS 进程号 / PID 控制器双冲突 + 英文无自解释力）。
  交付：`doc/D60-番茄灯PC侧proc进程与双proc架构.md`（新建，§2 拍板表 7 项 / §3 双冲突分析+迁移注记 / §4 翻译链+译者单点边界 / §5 proc 软硬关系读写对称+三可+红线 / §6 PC 设计（守护组成+封套+三层进程映射）/ §6.4 线协议 NDJSON+固件发流参考 / §7 实施阶段 S-A~S-D）+ 既有文档术语清扫（`doc/D59-番茄灯归因前端与ESP32任务模型设计.md`、`doc/D61-小程序全新构架改造计划.md`、`README.md` 中英、`TASKS.md`）。
  提交：`e5b83fe`（与小程序仓 `41aa307` 同源；S-D 硬件 bench 受组织约束阻塞——无本地固件仓 + 无硬件）。
