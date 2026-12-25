# 03 · aicu-app-cane（载具应用仓）专属说明

> 实测：274 文件 / 83 md / 684 KB · master `4f8e20f`（2026-12-17 修 Windows 下 `make testrun` 的 `./x.exe` 问题）· 工作区干净 · Apache-2.0

## 1. 定位（一句话）

**载具域第二应用锚**：把「盲道 / 社区道路上的导盲车与杖」做成一条带**三层壳接口契约**的执行链，并顺手把杖端支付（NFC 非接 + 离线收款 + 见证）跑通到 PC 雏形。

方向选择很明确：不追求「一根手杖解决全部出行」，而是「车—杖—手机」三端分工：手不动只做感知与反馈，车做承载。

## 2. 三目录分工（唯一远端 `aicu-app-cane`）

| 目录 | 规模 | 内容 | 读者 |
|---|---|---|---|
| `doc/` | 99 文件 / 75 md | CONTROL 规约（🔵/🟠/编排/scenarios data）+ REFERENCE（`_reference/`、`doc-history/`）+ OUTPUT（`products/`、`导航/`、`_archive/`、`问卷回收/`） | 开发者 / AI / 产品 |
| `fw/` | 112 文件 / 1.5 MB | 载具固件 + 仿真（C99，Makefile + tests/） | 固件 |
| `sdk/` | 41 文件 / 395 KB | 杖端支付 SDK（lightapp 接入、对账、见证） | 集成方 |
| `html/` | 17 文件 / 97 KB | 调试台 + `node tests/run_all.js`（零依赖） | 全员 |

`doc/` 内部再分三性：**CONTROL**（`🔵-physical/`、`🟠-decision/`、`编排/`、`scenarios/data/`，改代码前必读、改了必须同步 `fw/`）、**REFERENCE**（可自由读、不约束代码）、**OUTPUT**（手册、导航、归档）。

## 3. 合并史与远端纪律（读这段能省一小时）

- 2026-12-15 由三个独立仓合并：`-fw` → `fw/`、`-sdk` → `sdk/`、`-docs` → `docs/` → 再并进 `doc/`。
- 2026-12-16 新结构 root-commit **force push** 覆盖旧 `-fw` 的 master；旧 master 存为 `legacy/fw-history-2026-12-16`，另留 `docs/diff-schedule-framework`、`feat/fsm-sim` 两个旧分支。
- **代价**：重开初始提交，逐行历史不连续；旧 `.git` 备份在容器 `_archive/merged-repos-2026-12-15/`。
- **规矩**：旧远端一律不挂、不推、不 clone。

## 4. 固件侧的真实约束（这批才是 CONTROL）

| 约束 | 内容 |
|---|---|
| 写权唯一通道 | `exec_gate` 是执行器唯一写通道；`holder` 变化入链一条 `EVT_WRITE_CLAIM=10`（19 B）；首条命令不发、同值不重复、该条封印失败即拦截命令 |
| 安全优先序 | 安全降档 > 本地判决 > 手机请求；远程只有请求权 |
| 三层壳契约 | `doc/🟠-decision/13`（16 KB）+ 资源占用 `doc/🔵-physical/31`（15 KB） |
| 保底租约 | `G0/G1/G2`（`doc/🟠-decision/14`）配合双层状态机（`12`） |
| 列差查表 | `doc/🔵-physical/10` 阈值与策略 |
| 错误通道 | `doc/🟠-decision/33`（22 KB 条件枚举）+ `34` |

## 5. 抄本边界（跨仓唯一允许的「复制」）

| 抄本 | 母版 | 说明 |
|---|---|---|
| `fw/src/sha256.{h,c}` | `aicu-ss/impl/crypto/` | 12 向量 KAT 守护 |
| `fw/src/aicu_seal.{h,c}`、`aicu_seal_file.c` | `aicu-ss/impl/seal/` | 链式哈希内核 + 文件后端；记录字节布局仍留本仓 |
| `fw/.vendor/impl.lock` | `aicu-ss/impl/MANIFEST.txt` | `vendor_impl.ps1 -Command verify` 双向校验四类漂移 |

**刻意不上升的东西**：`cv_dock_pump_*`（帧解析 + HMAC + S0–S4 会话）、`sim/port_mem.c` 的具体尺寸、记录 schema 与字节布局——理由都是它们绑本仓的链路安全边界与帧长常量。

## 6. 场景库：本仓独有的资产，也是最重的部分

- `scenarios/data/场景并集全量总表-864组合-2026-11-15.csv`（241 KB）→ JS 镜像 `prototype-js/combinations-864.js`（564 KB）+ `compare-routes-93.js`（84 KB）+ 8 个 scene-nXX + `single-scenes`、`route-chain`、`scene-registry`。
- REFERENCE 侧还有 6 份分析（北京地图与数据可用性、动线人流与地形分级、场景并集、选址判断、盲人日常行为准则）、气候 6 类、季节 4 类、天气 6 类、使用场景 5 类、模式 4 类（手持 / 伴随 / 软牵引 / 全托管）。
- **权威源问题**：CSV 是 CONTROL，JS 是镜像；目前靠 864 CSV diff 一类方法保证一致，但镜像本身没有独立的「谁改谁」声明（见 `11-显影与缩减判定清单.md`）。

## 7. 测试与自检（自报，未复跑）

| 入口 | 内容 |
|---|---|
| `cd fw; make testrun` | 静态校验 7 项 + 十套单测（**580 断言**）+ **864 CSV diff**，回归主入口 |
| `make check` | 只跑静态：L3 零平台依赖 / L3-6 裸引脚号规则自证 / L2 pinout×2 / M 双份一致×2 |
| `make test` | SHA-256 KAT + 链式哈希自证 |
| `cd sdk; make test` | 支付 SDK PC 雏形 |
| `cd html; node tests/run_all.js` | 调试台（零依赖） |
| 跨仓 | `aicu-ss/scripts/vendor_impl.ps1 -Command verify` |

Windows 注意：无 `make` 用 `mingw32-make`；`fw/Makefile` 未显式指定 `CC` 时回退 `gcc`（GNU make 内置 `CC=cc`，本机无 `cc` 会直接失败）；交叉编译 `make CC=arm-none-eabi-gcc`。

## 8. 知识引用（只读主仓 `knowledge/`，但有「改前必读」效力）

| 主题 | 篇 |
|---|---|
| 视障用户支付习惯、通道评估与三个必要条件 | `G14` |
| 离线收款三层分级（数币硬钱包 / 交通卡 / ETC） | `G13` |
| 双离线成立条件与风险窗口（额度、双花、名单下发延迟） | `G12` |
| 硬钱包载体边界与整机集成资质 | `G05` |
| NFC 非接通信与 APDU | `I-项目专题/CN-cane-sdk/CN-NFC01` |

**硬约束**：`sdk/include/lightapp_proto.h` 的 `RESULT_CODE` / `BALANCE_FEN` / `PROTO_INTERVENE_STRANGER` / `PROTO_INTERVENE_FAMILY_RECH` 与 `G14 §3.2` 三条必要条件一一对应。改协议字段前先读 G14，否则会把「可听化 / 额度挂失 / 代付兜底」当体验细节删掉。

## 9. 结构问题与缺口

1. **`doc/` 里 99 个文件平铺**：CONTROL / REFERENCE / OUTPUT 靠 `🔵🟠🟣` 前缀与目录名区分，但 `scenarios/` 下又嵌了 `_reference/`、`data/`，形成「第二套三层」。这是跨仓最该统一的一处，见 `12-模块化重构与规划.md` §4。
2. **产品物料（5 份 html，最大 81 KB 工作台）与规约同仓同层**：它们不改代码，却和 CONTROL 文档并列。
3. **`doc-history/` 8 份** 与 `_reference/` 层叠，历史文档缺统一「作废 / 已承接」标记——`cane-demo` 引用的 `game-design/` 已不存在就是后果（见 `09`）。
4. 缺一句**边界声明**：本仓不做云端（在 bizflow）、不做手机 App，现在只在两处括注里隐含。
