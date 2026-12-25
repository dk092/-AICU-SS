# 修宪案 · 载具域归因键 `AIC_IMPL_VEHICLE=4` 升 specs

> 状态：**已合入 master（先合后签，签核补办中）**——2026-11-19 审评后更正抬头，如实记录流程倒置，不倒填日期、不伪造签名。
> 原抬头（保留作历史记录）：PROPOSAL（分支 `feat/specs-vehicle-impl-id` 已就绪，待三域≥两域签核后合 `master`）。
> 提案域：盲杖×三轮车载具域（文档仓 `aicu-app-cane-docs` + 代码仓 `aicu-app-cane-fw`）
> 日期：2026-11-15。流程依据：`../CONSTRAINTS.md` §六「宪法升格流程」；本仓 `TASKS.md` §4 第 3 条（改 specs 等同修宪）。

> ⚠️ **流程倒置事实（2026-11-19 审评确认）**：commit `a4c6d18`（2026-11-15 13:04 +0800，**已合入 origin/master**）实际修改了 `specs/aicu_witness_record.h`（新增 `AIC_IMPL_VEHICLE=4`）与本修宪案，但本文件抬头当时仍写 PROPOSAL/待签核；tag `v0.9.1`（2026-11-18）正指向该提交，其 tag message 却称"无内容变更"，与 specs 实际改动不符。签核表（§5）至今仅载具域一域，未达"三域≥两域"。**更正见 §5「实际时间线」与「补办动作」；任何旧文档称"待签核合入"的口径均以本节为准。**

---

## 1. 背景

盲杖×无人驾驶三轮车是**人-车协同系统**，核心安全内核是**控制权交接（人↔车）**。每次"谁在控制"的变化都须可被见证、可被追责——这要求载具域把"模式切换事件 / 硬开启事件"写入见证链（链式哈希 + 锚点），复用 `specs/aicu_witness_record.h` v0.9 域中立封套。

见证封套的 `§3.3 算力归因段` 含 `impl_id` 字段（精度链最小归因键之一）。载具域固件/仿真作为**独立的实现来源**，理应拥有自己的 `impl_id` 归因键，与既有 `AIC_IMPL_SS_SIM=0` / `AIC_IMPL_FIRMWARE=1` / `AIC_IMPL_CANE_CLOUD=2` / `AIC_IMPL_BIZFLOW_CLOUD=3` 并列。当前枚举 `4..255` 为保留扩展位，本修宪仅填充 `4` 给载具域。

---

## 2. 范围界定（关键：哪些进 specs，哪些不进）

> ⚠️ **v0.9 域中立硬约束**（见 `specs/aicu_witness_record.h` 头部注释第 8–10 行、第 97–111 行）：
> 本文件**仅定义技术层封套骨架**，**不定义任何应用域 payload 语义**；payload 由各域参考实现自有。

据此严格切分：

| 内容 | 是否进 `specs/` | 归属 |
|---|---|---|
| `impl_id` 枚举 `+ AIC_IMPL_VEHICLE 4` | ✅ **进（本修宪）** | `specs/aicu_witness_record.h` §3.3 |
| 封套字节布局 / 链式哈希输入域 / 锚点 | ❌ 不改 | v0.9 已定，本次零变动 |
| `EVT_MODE_SWITCH`（模式切换事件） | ❌ **不进** | 载具域 payload（aicu-app-cane-fw） |
| `EVT_ARM`（硬开启事件） | ❌ **不进** | 载具域 payload（aicu-app-cane-fw） |
| `user_class`（视障/普通） | ❌ **不进** | 载具域 payload |
| `MODE_COMPLEX` / `MODE_SIMPLE`（复杂/简单模式，原 A/B） | ❌ **不进** | 载具域 payload |
| 场景标签 / 传感证据 / 杖位置 等字段 | ❌ **不进** | 载具域 payload |

**命名决议（已采纳方向）**：升 specs 时**弃用 A/B 字母**，载具域 payload 统一用场景命名 `MODE_COMPLEX`（复杂·人持杖自主）/ `MODE_SIMPLE`（简单·车带领）+ `user_class`。这消解了"终版 A=简单/B=复杂"与"既有文档+草案 A=复杂/B=简单"的标签反写隐患——该消解发生在**载具域 payload 层**，不影响域中立封套。

---

## 3. 极简 diff

`specs/aicu_witness_record.h` §3.3 `impl_id` 枚举：

```c
// 改前
#define AIC_IMPL_BIZFLOW_CLOUD 3 // bizflow 云端
// 保留扩展位 4..255

// 改后
#define AIC_IMPL_BIZFLOW_CLOUD 3 // bizflow 云端
#define AIC_IMPL_VEHICLE       4 // 盲杖×三轮车载具域（aicu-app-cane-fw 固件/仿真）
// 保留扩展位 5..255
```

修订史注释同步追加一条"2026-11-15 补遗"（纯枚举扩展，不改变封套字节布局 / 链式哈希输入域，零回归）。

---

## 4. 兼容性与回归分析

- **封套字节布局不变**：`impl_id` 字段宽度（uint8）未变，仅枚举取值空间扩展；既有实现填 0–3 行为完全不变。
- **链式哈希输入域不变**：哈希输入域不依赖 `impl_id` 的具体取值语义，仅逐字节纳入；新增取值不改变算法。
- **零回归**：不影响 cert 7/7、单测 392/392 基线；不影响 cane-sdk / watchdog / bizflow 任何现有路径。
- **前向兼容**：载具域固件在 `impl_id=4` 正式合入前，本地可用 `4` 自测（uint8 字段本就接受任意值）；合入后枚举名对齐，便于年检精度链溯源。

---

## 5. 修宪流程遵循（草案 → 三域≥两域 → 升 specs）

本修宪已落分支 `feat/specs-vehicle-impl-id`（工作区：`specs/aicu_witness_record.h` + 本文件 + `TASKS.md §0` 登记）。按 `../CONSTRAINTS.md` §六，须满足 **三域≥两域** 签核方可合 `master`：

| 域 | 代表仓 | 签核状态（实际，2026-11-19 更正） | 备注 |
|---|---|---|---|
| 载具域（提案方） | `aicu-app-cane-docs` / `aicu-app-cane-fw` | ✅ 已提名（本提案即其立场） | 模式切换见证需求发起方 |
| 支付域 | `cane-sdk` | ⬜ **待补签核**（合入时尚未取得） | 同基准 v0.9，payload 不冲突 |
| 健康域 | `watchdog4heart-bt` | ⬜ **待补签核**（合入时尚未取得） | 同基准 v0.9，归因键扩展无影响 |

**合入条件**：载具域 + 支付域/健康域 任一方批准（≥两域）。合入动作由主仓维护者执行（非子仓反向改 specs）。

#### 5.1 实际时间线（如实记录，禁止倒填）

| 日期 | 事件 | 与流程的偏差 |
|---|---|---|
| 2026-11-15 13:04 +0800 | `a4c6d18` 合入 `origin/master`：`specs/aicu_witness_record.h` 新增 `AIC_IMPL_VEHICLE=4` + 本修宪案落盘 | **签核未完成即合入**：当时签核表仅载具域 1 域，未达 ≥两域 |
| 2026-11-18 | tag `v0.9.1` 指向 `a4c6d18` | tag message 称"无内容变更、补丁位标记"，但所指提交含 specs 内容变更 → **tag 说明失实**（tag 本身不撤回，作为历史事实保留） |
| 2026-11-19 | 架构审评发现流程倒置；本文件更正抬头与签核状态 | 更正而非追认：仍如实标注两域待补签核 |

#### 5.2 补办动作（不伪造时间线）

1. **补签核**：由 `cane-sdk`（支付域）或 `watchdog4heart-bt`（健康域）任一域维护者对 `impl_id=4` 出具明确同意（域中立枚举键、无 payload 语义冲突），签核日期用实际签署日，回填上表并保留原 ⬜ 状态作历史。
2. **tag 说明更正**：`v0.9.1` 保留（不 rewrite 历史），但在主仓 README 与组织开发计划中把"无内容变更"改为"补丁位标记，所指提交含 `impl_id=4` 枚举补遗（2026-11-19 更正）"。
3. **纪律固化**：后续任何 specs 改动，合入前须在修宪案签核表凑齐 ≥两域；主仓维护者仅在签核齐全后执行合入。本次属流程倒置案例，纳入 `CONSTRAINTS.md` 的经验记录（由用户决定是否入根文档）。
4. **子仓口径统一**：`aicu-app-cane-docs` / `aicu-app-cane-fw` 中"待签核合入"的表述改为"已合入 master（先合后签，签核补办中）"，指向本文件 §5。

---

## 6. 关联文档

- 载具域 payload schema 草案：`aicu-app-cane/doc/_reference/doc-history/08-载具域事件payload草案-v0.9-2026-11-14.md`（**已更正定位**：vehicle 域 payload schema，不进 specs）→ （2026-11-14 后一度判定丢失，2026-12-19 从 `_archive/cane-history/_reference-old/` 回迁；payload 语义仍以 `aicu-app-cane-fw` 代码为权威实现）。
- AI 入口/导航：`aicu-app-cane/doc/导航/00-AI入口与协作纪律-2026-11-15.md` §3（AI 指引旧文件已丢失，新版入口）。
- 既有修宪案范式：`doc/A06-记录格式规范方向A升specs修宪案.md`（方向 A 升 specs 参考）。
