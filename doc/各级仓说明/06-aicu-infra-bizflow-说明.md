# 06 · aicu-infra/bizflow（多租户商户收银集群）专属说明

> 实测：167 文件 / 32 md / 473 KB（`internal/` 60 文件、`mvp/` 67 文件 11.6 MB）· 分支 **`main`**（其余仓多为 master）· `5cf581e`（2026-12-17 回灌 `go test` 实测口径）· 工作区干净 · Apache-2.0

## 1. 定位（这句话必须照抄，否则会当产品用）

**「验证的中间产物，较低级的水准参考」**，唯一目的是把「导盲手杖服务请求 → 云端收银」的基本流程跑通；后期商超按自己的系统适配，**本项目不参与开发和改造，只提供参考。不是产品，不是产品线，不面向运营。**

它在组织里的位置：支付域的**云端侧**参考实现（设备端在 `aicu-app-cane/sdk`）；**不定义标准**，标准在 `aicu-ss/specs`。

## 2. 截断层级：第三级·认知层

云端对账 = 只读拉取封印记录 → 链式哈希校验 → 对账落账。铁律是**慢系统解耦**：对账失败 / 延迟不得影响设备端判决层（`D14` 钉核纪律）。

## 3. 技术骨架（自报）

Go + Gin + GORM + MQTT + PostgreSQL + Redis + JWT + RBAC；`biz_flow_id` 双层幂等（`client_req_id` + `nonce`）+ MQTT HMAC 验签 + ts 时间窗；Go 后端已显式分三层，**纯逻辑层本地零依赖可跑**（方案 B 解耦，2026-12-15 验证）。

## 4. 全组织唯一「三语言字节对拍」的硬约束

| 语言 | 文件 |
|---|---|
| Go | `internal/ledger/ledger.go` |
| Node | `mvp/lib/ledger-hash.js` |
| Python | `tools/t7_verify.py` |

**三者必须逐字节一致**（T7 断裂点 #1），且要与 cane 设备侧 `fw/firmware/sseed/lightapp_witness.c` 的记录封套对齐（T6 对齐 specs v0.9）。这是跨仓最脆弱的一处一致性——它没有编译期保护。

## 5. 规约链（改代码前查这张表，原样保留）

| 代码动作 | 查什么 | 类型 |
|---|---|---|
| 改 Go 后端内部逻辑 | `internal/` 注释 + `doc/🔵-base/勘误建议-specs-v0.9-3.4-clock_trust输入域歧义` | 参考 |
| 改 HTTP API / 状态机 / 鉴权链 | `mvp/doc/协议与UI契约.md` + `doc/🟠-business/P0设备鉴权链修复-H01-H02-H03` | ⛔ CONTROL |
| 改广告分级投放分成 / 门户 / 商户保单 / 清分对账发票 | `doc/🟠-business/游戏收银-商户出口模拟与清结算方案`（M0/M1/M1.5 已落地，M2 草案，M3 契约）+ `mvp/docs/协议与UI契约.md §10/§11` | 参考（M2 落地后升） |
| 改数据库 schema | `mvp/migrations/*.sql` + `deploy/init.sql` + `mvp/README.md` | ⛔ CONTROL |
| 改账本哈希字节布局 | 上面三语言 + `doc/🟣-聚合层/D67` + cane `lightapp_witness.c` | ⛔ 三语言对拍 |
| 改传输层（PG/Redis/MQTT） | `configs/config.yaml` + `deploy/docker-compose.yml` | 参考 |
| 改对账举证口（Proof 包） | `doc/🟠-business/第二阶段轻量见证-云端哈希链校验与对账举证口协议草案` + `internal/service/reconcile.go` | ⛔ CONTROL |
| 涉及 `specs/aicu_witness_record.h` | 主仓修宪流程 | ⛔ 必须走主仓 |

## 6. 测试现状（自报，2026-12-17 本机实测口径）

| 面 | 数字 |
|---|---|
| Go | 8 个测试包、**96 例顶层测试函数全绿**（另 7 子测试），go1.27.5 |
| Node mvp | 10 套件 **343 断言**：ledger-hash 22 / cane-parser 65 / hmac-verify 32 / reconcile-verdict 72 / ad-check 11 / restart-check 15 / concurrency-check 14 / game-cashier-check 26 / m1-check 47 / experiment 39 |
| 端到端 | T12 本地 Docker（PG16/Redis7/EMQX5.7）`cmd/e2e` 8 步 20 断言，全新库首跑 20/20 |
| 真机 | **ESP32 未参与**；cane 源由 e2e 按设备侧语义复刻上送 |

## 7. 已修复的真 bug（值得记住的三条）

1. **断链异常工单随主事务回滚丢失** → 改为独立事务补写（`BZ-TXN01`）；
2. **良性 MQTT 重投落成异常工单** → 消重窗口与判据修正（`BZ-MQTT01`）；
3. **`StatHook` 幂等缺失**（done 态重跑重复累加金额，T10 唯一阻断项 B1）→ 留痕判据 + 单事务 + 抽窄接口，并做**反向验证**（拆守卫复现 3× / 2× 金额错误）。

## 8. 知识反哺（8 份教案，全组织最多的项目专题）

`knowledge/I-项目专题/BZ-bizflow-server/`：BZ-ID01 雪花与时钟回拨、BZ-SEC01 HMAC 与重放、BZ-IDEM01 双层幂等键、BZ-MQTT01 QoS 与重复投递、BZ-HOOK01 主链路与旁路钩子边界、BZ-TEMP01 时点快照与当前态双表、BZ-TENANT01 多租户隔离与 RBAC、BZ-TXN01 事务与隔离级别。

## 9. 结构问题与缺口

1. **`doc/archive/` 两批 22 份**（phase1-豆包 9 份、takeover-T4-T13 13 份）与现行三层 doc 混在同一棵树下，只在名字上叫 archive；`README` 的「本仓 doc/ 迁入的文档」一节需要给「现行 / 归档」一张明确边界表。
2. **`mvp/` 11.6 MB / 67 文件**：含 Node 侧运行产物或依赖，体积与「参考实现」定位不匹配，需要口径（什么进仓、什么 gitignore）。
3. **许可与归属链接过期**：README 顶部指向个人仓 `gitee.com/chider/AICU-SS`（现行组织仓是 `gitee.com/aicu-ss/aicu-ss`）。
4. **分支名与组织不一致**：本仓 `main`，其余仓 `master`。跨仓脚本（`clone-all.md`、`sync-org-docs`）若假设 master 会静默失败。
5. 缺一句**「谁在用」**：现在没有写明「cane 真机尚未接入、e2e 是复刻」，容易被读成已联调完成——虽然 §「当前状态」里写了，但位置太深。
