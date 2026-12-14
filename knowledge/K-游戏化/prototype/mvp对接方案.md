# 《mvp 与游戏对接方案》v2（三条拍板落地版）

> 对象：主仓游戏原型 `aicu-ss/knowledge/K-游戏化/prototype/garage-tycoon.html`
> 服务端：`bizflow-server/mvp/`（本地交易中心，SQLite + 哈希链）
> 本文件放在**游戏目录**而不是 `mvp/docs/`：读它的人就在游戏目录，且 `bizflow-server` 既已提交入库（`14841a6`），文档写进去会把那个仓再弄脏。
> 版本：2026-12-02 · v2。v1 是「先接上账」的切片记录；v2 是**三条拍板结论落地**后的完整口径（决定 1 钱包边界 / 决定 2 采购真扣款 / 决定 3 广告去重），并新增第二广告位、客户报价决策玩法、两个新故障与一条经营升级。

---

## 0. 一页结论

| 问题 | 结论 |
|---|---|
| 通信 | HTTP REST，走**同源网关** `mvp-bridge.js`(`:8790`) 转发 mvp(`:8787`)。无 WS。 |
| 密钥 | **页面零密钥**：签名只在网关进程里做。页面只有 `fetch('/api/v1/*')`。 |
| 谁是真账 | mvp 的 SQLite（`orders / account / ledger_record / ad_event / ad_settlement`）。游戏的 `S.money`、`#log` 都是投影。 |
| **钱怎么分（决定 1）** | 服务端钱包**只承接外部收支**：配件/耗材采购支出、广告收入、营业款结转。**修车收款、ECONOMY 参数、口碑/工时留在本地**。 |
| 为什么这么分 | 不让每笔修车收款都打接口 → 断网也能正常经营，不改变玩法节奏。**代价**：平台账户 ≠ 门店总资产，靠右栏「对账面板」解释差额。 |
| **配件采购（决定 2）** | **立刻真扣平台账户**，不赊账、**不自动降级副厂件**。余额不足**拒单**，文案固定：`平台账户余额不足，先结算营业款或接单收入再来`。 |
| **广告去重（决定 3）** | 曝光：同一 session + 同一 placement + **30 分钟滚动窗口**只计 1 次；刷新/重开屏不计。点击：同 session 同 placement **60 秒频控** + **单会话封顶 3 次**。判重**落在 SQLite 唯一键**（不是前端拦）。 |
| 广告位 | 两个，各自独立计费与频控：`slot-home-banner`（门头屏 CPM 800 分/千次）、`slot-shop-inter`（车间等候区屏 CPC 50 分/次）。 |
| 新玩法 | 车间屏曝光 → 提升客户对原厂件的**接受度**，玩家在「②.5 客户报价决策」里推原厂/副厂，两者都走服务端采购扣款 → **广告真的影响玩法决策**，不是墙上装饰。 |
| 死锁逃生口 | 右栏「结算营业款 N 元到平台账户（差额对半拉平）」——把本地资金 1:1 转入平台，走真实 ledger + 余额入账。**平台账户花光时必须能自救**。 |

---

## 1. 两边现状

### 1.1 游戏侧

- 单文件原型 `garage-tycoon.html`：HTML + 内联 CSS + 内联 `<script>`，**零依赖、零构建、无 package.json**。
- 状态全在内存对象 `S` 里，刷新即重开；`log()` 生成 `BIZ-0001` 递增事件号渲染到右栏 `#log`（「游戏层只展示，不裁决」）。
- 接入点：`#adScreen` 门头屏、中栏 `#wsAd` 车间等候区屏、`setScreen/startWork` 天然曝光时机、`pickPart` 天然扣款点、`settleOrder` 天然结算点。

### 1.2 服务端（mvp）

- 零 npm 依赖 Node 后端：`server.js` + `lib/{db,store,statemachine,httpapi}.js`；SQLite `data/bizflow.db`（WAL + `BEGIN IMMEDIATE`）。
- `/api/v1` 接口：`health`、`meta/schema`（免签）、`catalog`、`account/{id}`、`orders`、`orders/{id}`、`orders/{id}/pay`、`orders/{id}/refund`、`ad/slots`、`ad/events`、`ad/stats`、`ad/settle`、`ledger/{device_id}`，**本轮新增 `account/{id}/credit`**（见 §8.1）。
- 鉴权：单租户 HMAC-SHA256 + 设备号，签名域 `METHOD\npathname(含 /api/v1、不含 query)\nsha256hex(rawBody)\nts(秒)\nnonce`，ts ±300s、nonce 600s。
- 迁移：`lib/db.js` 按 `migrations/*.sql` 文件名顺序执行，已执行版本记 `schema_migrations`，**已执行的不再跑** → 新 SKU 必须新开文件。本轮新开 `004_garage_tycoon_skus.sql`。

---

## 2. 通信与鉴权（v1 结论不变，此处只留要点）

| 打开方式 | 能否连服务端 | 密钥在哪 | 用途 |
|---|---|---|---|
| 双击 `file://` | 不能（相对路径无宿主） | — | 只能玩本地玩法，面板显示「未接入（file:// 直开）」 |
| `http://127.0.0.1:8790/`（**采用**） | 同源经网关转发 | 只在网关进程内存 | 标准试玩姿势 |

三条鉴权路：A 内嵌 dev key（拒用，密钥进前端等于公开）／**B 本地网关代签（采用）**／C 游戏服务端代签（生产形态，迁移只改路径前缀）。

两个已踩的坑：`ts` 是**秒**不是毫秒；`pathname` 含 `/api/v1` 且不含 query，GET 的 body 摘要为**空串 sha256**。排障先看 `GET /api/v1/health` 的 `mode`（`experiment.js` 会把 9 个缺陷开关全开，其中 H03 改签名域，重启即恢复）。

---

## 3. 决定 1：钱包边界（只承接外部收支）

### 3.1 分工表

| 钱 | 在哪 | 为什么 |
|---|---|---|
| 配件 / 耗材 / 会员卡采购支出 | **平台账户**（真扣，`POST /orders`） | 这是对外部供应商的支出，本来就该有单据 |
| 广告收入 | **平台账户**（结算入账） | 客户（广告主）付钱给门店，属外部收支 |
| 营业款结转 | 本地 → 平台（`POST /credit`） | 玩家把赚到的现金存进平台账户，用于继续采购 |
| 修车收款（试车成功 `+309`） | **本地** `S.money` | 每笔都打接口会：①断网就经营不了 ②改玩法节奏 ③把账本塞满无意义小额流水 |
| ECONOMY 参数、口碑、工时、压力、成功率 | **本地** | 玩法数值，不进账本 |

**代价（写清楚）**：`平台账户余额 ≠ 门店总资产`。门店总资产 ≈ 本地资金 + 平台账户 − 已重复计入的配件成本（见 §3.4）。为了避免玩家以为钱丢了，右栏给一块**对账面板**，把两个口袋并排放。

### 3.2 对账面板（右栏 `#srvCard`）

| 行 | 来源 | 说明 |
|---|---|---|
| 链路 | `/api/bf/session` | `网关 8790 → mvp 8787 · 在线` |
| 本地资金（玩法账） | `S.money` | 修车收款与日固定支出都在这里 |
| 平台账户余额（真账） | `GET /account/acc-player-1` → `balance_fen/100` | 采购与广告在这里 |
| 差额 = 本地 − 平台 | 两者相减 | 标记「已平 / 待结转」 |
| 账本链尾 | `GET /ledger/DEV-GAME` → `data.anchor{seq,hash}` | 注意接口字段叫 `seq/hash`，表列名才是 `tail_*` |
| 最近订单 | 最近一次下单 | `BF…` · `done/3` |
| 会话 / 设备 / 频控口径 | `x-bf-session` | `GS-xxxxxxxx · DEV-GAME · 曝光窗 30min · 点击窗 60s / 封顶 3 次` |
| 服务端今日（全站曝光/点击） | `GET /ad/slots` → `data.today` | 全站口径 |
| 本会话门头屏 / 车间屏 | 网关 `counted/dedup/capped` | **本会话**计了几次、撞了几次 |
| 结算结果 | `POST /ad/settle` 的 `basis` | 每个广告位各自的算式原文 |

### 3.3 结转按钮 = 死锁逃生口

**问题**：平台账户被采购花光、本地现金还有一大笔 → 玩家再也买不了件，演示会当场卡死。
**解法**：按钮「结算营业款 N 元到平台账户（差额对半拉平）」，实现 `srvSettleLocal()`：

```
diffFen  = round(S.money*100) - SRV.balance
halfYuan = floor(diffFen/100/2)
若 diffFen<=0 或 halfYuan<1 → 提示「没有待结转的营业款」，不发请求
否则  POST /credit {amount_fen: halfYuan*100, reason:'营业款结转（本地→平台，对半拉平）'}
      S.money -= halfYuan
```

- **金额 1:1**，不做汇率；服务端真落一条 ledger（`pay_type=transfer`，`seq` 递增，`hash` 续链）+ 余额入账。
- **为什么是「对半」而不是「整笔搬正差额」**：最初按整笔搬，实测发现**会把本地现金抽干**（配件还要从本地扣一次，见 §3.4），反而更难自救。对半之后搬完 `local == platform`，两个口袋都还有钱买件，差额归零。
- 按钮文案**动态显示金额**，玩家看得见这次要搬多少。
- 这不是「作弊按钮」：它是**现金存入平台**的业务动作，有账本记录、有幂等键（每次点击一个新 `CRED-SETTLE-*`）。
- **奇数元的小尾巴**：差额是单数时「对半」会剩 1 元，面板显示「已平 · 不足 2 元无从对半」，按钮变灰说「无待结转营业款」——两者口径一致，不装死。

### 3.4 对账恒等式（这套账为什么能自洽）

- 平台只承接外部收支；本地承接收款与日固定支出；
- **配件采购两边同扣**（平台真扣 + 本地扣一次，保玩法成本口径），因此配件成本对「门店合计」是重复记账；
- 于是差额 `本地 − 平台` 只在**「只在本地发生的流水」**上移动：修车收款、房租工资日结、广告日结；
- 开局注入后两边各 1200 → 差额 0；结转（对半）后差额归 0（单数元会留 1 元尾巴，见 §3.3）。

**已知取舍**：会员卡只扣平台（`−300`，本地不动）→ 差额 +300；这就是面板实测里「交车后差额 285、买完会员卡差额 300」的来源。面板文案已写明「两账不合并，差额就是解释」。

---

## 4. 决定 2：配件采购立刻真扣款

### 4.1 口径

- **真扣平台账户**，不赊账、**不自动降级副厂件**（静默换件会被当成 bug）。
- 余额不足 → **拒单**，卡片上红条固定文案：`平台账户余额不足，先结算营业款或接单收入再来`。
- 开局 1200 元落在平台账户（种子 `acc-player-1` 原为 200 元，用 `credit` 做一次**幂等注入**补到 120000 分，见 §8.2）。

### 4.2 价随故障浮动 vs SKU 固定价 → 「额度」SKU

游戏里配件价是 `cost = round(PARTS.cost × pf)`（`pf` 0.6~3.0，随故障浮动），mvp 的 SKU 是固定价。解法：新增 SKU `SKU-PART-CREDIT`（配件采购额度，`price_fen=100` 即 1 元/份），下单 `qty = 该单配件实付元数`。

- 平台扣款与本地扣款 **1:1 对齐**，玩法成本口径完全不变（不引入汇率、不引入新单位）。
- 代价：`player_item` 落的是**额度份数**而不是具体配件 SKU。要落到具体配件，需要「按配件维度建 SKU + 动态改价」，属下一阶段。

### 4.3 双道闸（页面预检 + 服务端兜底）

```
pickPart(key) [async]
  ├ S.money < cost → 本地拒（'门店资金不足…'），不发请求
  └ await srvRefresh() → 若 SRV.balance < fen → 拒单（固定文案），不发请求
      └ 发 POST /orders ×qty → POST /pay → 成功才 S.money -= cost
```

- 页面先预检是有原因的：`createFlow` 下单即预占库存，`settleOrder` 余额不足整单回滚但订单留 `pending`，而 `refundOrder` 要求 `biz_step===DONE` → **pending 单无法冲正**。所以「不发请求」是止损，服务端 `409 INSUFFICIENT_BALANCE` 只作兜底。
- 实测：平台 1.00 元时选 144 元原厂件 → 页面拒单、`part=null`、`S.money` 未变（1401）、时钟未推进、日志 `PART 拒单：平台账户 1.00 元 不足本单 144.00 元，未发下单请求`。

---

## 5. 决定 3：广告曝光去重（SQLite 唯一键）

### 5.1 会话怎么来

- 网关首次请求下发 `bf_sess` cookie：`Path=/; Max-Age=86400; SameSite=Lax`，值形如 `GS-bf57514d`（8 位随机）。
- **刷新沿用同一 cookie → 同一会话**；换浏览器/清 cookie 才是新会话。
- 服务端只认网关给的 `player_id = sess:<id>`（`garage-tycoon-local` 不再使用）。

### 5.2 窗口键

```
windowKey(kind, ts) = (kind==='click' ? 'w60-' : 'w30-') + floor(ts / (kind==='click' ? 60s : 30min))
```

滚动窗口＝时间片；`w30-997903` 是「第 997903 个 30 分钟片」，`w60-29937091` 是「第 29937091 个 60 秒片」。

### 5.3 判重怎么落 DB（不是前端拦）

把 `(广告位, 会话, 窗口)` **确定性编码**进两个键，借既有约束实现数据库级判重：

```
event_id      = 'ADIMP:' | 'ADCLK:' + slot + ':' + sess + ':' + wkey     → ad_event.event_id  PRIMARY KEY
client_req_id = 'adi:'   | 'adc:'   + slot + ':' + sess + ':' + wkey     → ad_event.client_req_id UNIQUE
```

- 同一 `(slot, sess, window)` 第二次上报必然撞主键 → mvp 返回 `DUPLICATE_EVENT`，`billed_fen` 不累加。
- **不动 mvp 表结构**（v1 约束「不改 mvp」与「必须落 DB 唯一键」的冲突，用确定性键化解）。
- 网关拿响应再判一次，把 `billed_fen` 改写为 `0` 并加 `note:'repeat_not_billed'`，避免客户端误读成二次扣费；同时回 `x-bf-ad: dedup` 与 `x-bf-window`。

### 5.4 点击的两条约束

| 约束 | 落在哪 | 现状 |
|---|---|---|
| 同 session 同 placement **60 秒**频控 1 次 | 确定性键（`w60-`）→ DB 唯一键 | **已落 DB** |
| 单会话**封顶 3 次** | 次数上限是**计数**约束，确定性键表达不了 | **网关内存计数**（`SESSIONS` Map），超限回 `200 {code:'SESSION_CAP_REACHED'}`、`billed_fen=0`、`x-bf-ad: cap` |

→ **已知缺口**：封顶计数在网关内存里，**网关重启归零**。要落表需要 `ad_event` 加 `sess` 列或建计数表，属 mvp 表结构变更（本轮不做，见 §9）。

### 5.5 结算能不能看出「窗口数 / 实际曝光次数」

能，两处：

1. `POST /ad/settle` 的 `basis` 是**算式原文**：`CPM 800 分/千次 × 1 次曝光 ÷ 1000 = 1 分（四舍五入到分）`、`CPC 50 分/次 × 1 次点击 = 50 分`。
2. `ad_event` 的行数就是**实际计入的曝光/点击次数**（每行一个窗口），而 `x-bf-ad: dedup` 的次数就是**撞掉的重复上报**。客户问「凭什么算 1 次」，答：DB 里 3 行事件（2 曝光 + 1 点击）、结算表 `1+1`，另外 3 次重复上报被唯一键挡在门外（见 §10.4 的 `bridge.log` 逐条判定）。

---

## 6. 两个广告位

| | 门头广告屏 | 车间等候区屏 |
|---|---|---|
| DOM | `#adScreen` | 中栏 `#wsAd`（`.wsAd`） |
| slot / campaign | `slot-home-banner` / `cmp-banner-cpm` | `slot-shop-inter` / `cmp-shop-cpc` |
| 计费 | CPM 800 分/千次（曝光计费，点击只记 CTR） | CPC 50 分/次（点击计费，曝光不计费） |
| 曝光时机 | 页面加载 + `setScreen` 换广告 | **开工 `startWork()`**（`src=work-start-<carId>`） |
| 点击时机 | 点门头屏 | 点车间屏（`src=workshop-wait`） |
| 文案 | 三态：空置 / 低价广告（+90 元、口碑 −1）/ 优质广告（+45 元、口碑 +1） | 固定：「隔壁配件行 · 原厂件直供 · 质保 12 个月 · 本周到店送四轮定位」 |

- **各自独立**：两个 slot 各有自己的窗口计数、自己的 `ad_settlement` 行、自己的算式。实测两条算式并列输出、`today` 为 `2 / 1`，互不串账（§10.4）。
- 车间屏的曝光**免费**（CPC 只在点击收费），所以「打点」不会给玩家带来收入——它带来的是玩法上的接受度提升（§7）。这一点在卡片上写明了，避免玩家以为白点。

---

## 7. 新玩法：客户报价决策（广告影响玩法）

### 7.1 循环

```
开工（车间屏曝光，免费）
  ↓
检测 ×2 → 确诊
  ↓
②.5 客户报价决策：三按钮「推原厂件 / 推副厂件 / 不干预」
  ↓  客户接受度 A 决定原厂件是否被接受
③ 选件：三档（原厂 / 品牌 / 副厂）——**全部走服务端平台扣款**
  ↓
试车 → 交车（settleOrder 结算 pushGain）
```

### 7.2 接受度公式

```
A = 0.55
  + 0.25 × (本会话已有 slot-shop-inter 曝光)        ← 广告的真实作用
  + clamp(口碑/100 × 0.10, 0, 0.10)                 ← 口碑外溢
  - (pf >= 2.5 ? 0.05 : 0)                          ← 疑难故障客户更敏感
```

- 推原厂件：`A ≥ 0.60` → 被接受，**报价 +8%**、口碑 +1；否则「被嫌贵」，**报价 −3%**、不扣口碑。
- 推副厂件：**报价 −5%**、口碑 −1。
- 不干预：无加成。
- 交车时 `settleOrder` 比对「最终选的档」与「推荐档」：一致 **口碑 +1**，不一致 **−1**（`pushGain`）。

### 7.3 为什么这条能证明「交易中心有价值」

广告不再是装饰：**看过车间屏 → A 从 0.55 涨到 0.80+ → 推原厂件才会被接受 → 报价 +8% 且口碑 +1**。玩家于是有理由：①投放/保留车间屏广告位 ②推贵的原厂件（但它要真扣平台账户的钱）。

实测同一单（radiator）：`A=0.85`（0.55 + 0.25 广告 + 0.06 口碑）、`accept=1`、`quote=+8%(281)`、`rep=+1` → 交车 `+309`、`push=oem final=oem match=1`。

### 7.4 游戏侧延展（不动玩法骨架）

| 新增 | 内容 | 走真扣款？ |
|---|---|---|
| 故障 `radiator` 散热器堵塞 | `fee 260 / pf 0.9`，车主话术「水温高、风扇不转」，`HW_KEY.oilTemp` 有通道 | 是（选件时扣） |
| 故障 `suspension` 减震器失效 | `fee 300 / pf 1.2`，话术「过坎像坐船」，**故意不映射 HW 通道** → 演示 `HW_MISS no_bonus`（严格模式不估算） | 是 |
| 经营升级：配件行会员卡（月卡） | `S.vip=true` 后配件实付 `round(cost × 0.95)`；`SKU-VIP-CARD` 30000 分（300 元）真扣 | **是**（`POST /orders` + `/pay`） |

选这三样而不是「工位扩容」的理由：工位扩容（1200 元）只改 `maxSlots`，账面看不出增长；**会员卡是「花 300 换长期 −5%」的复利决策**，配合浮动配件价，一天多修几单就能回本，能看出增长曲线；两个新故障直接把「故障谱系」和「硬件通道映射」两个既有系统都摸了一遍。

---

## 8. 本轮唯一的 mvp 改动（必须报备）

### 8.1 `POST /api/v1/account/{id}/credit`

结转与广告入账都需要「余额增加」的事务入口，而 mvp 原本**没有**：12 个接口里唯一加钱的是 `refund`（语义是退款），`POST /orders` 的 `amount_fen` 是买家扣款。

- 新增 `store.creditAccount(o, opts)`：幂等前置查 `ledger_record(device_id, client_req_id)`、`UPDATE account.balance_fen +`、复用既有 `buildLedgerRecord` 构造 `pay_type=transfer / biz_step=3` 的合成记录、CAS 更新 anchor。
- **不改表结构、不动其它接口**；路由 `POST /api/v1/account/{account_id}/credit`，body `{client_req_id, amount_fen, reason}`，回 `{ok,code,data:{credit,balance_fen,ledger{seq,hash}}}`；幂等回 `OK_IDEMPOTENT`；错误 `BAD_AMOUNT / ACCOUNT_NOT_FOUND / BAD_REQUEST`。
- 为什么不让网关直写 SQLite：会绕过状态机与哈希链（那样账本就不再是「自证」的），并且构成 `aicu-ss → bizflow-server` 的跨仓代码依赖，违反容器纪律。
- **这是本轮 mvp 的全部改动**（`lib/store.js`、`lib/httpapi.js` 两个文件 + 新迁移 `004_garage_tycoon_skus.sql`），**未 commit**。

### 8.2 开局 1200 元的注入（口径改写）

种子 `acc-player-1` 是 20000 分 = 200 元，而玩法开局是 1200 元。用 `credit` 做一次补足：

```
若 balance_fen >= 120000 → 不注入（日志「平台账户 X 元，高于起点 1200 元，不注资」）
否则 credit 差额，client_req_id 固定 = 'CRED-INIT-GARAGETYCOON-v1'（**不含金额**）
```

- 键不含金额 → **一辈子只生效一次**；否则每次刷新都补钱，「把平台账户花光」根本做不到（死锁逃生口的测试前提就没了）。
- 副作用：账本 seq 1 是一条 100000 分的 `transfer` 记录，属于「初始资本注入」，看账时要认得它。

---

## 9. 仍未实现 / 已知缺口

| 项 | 现状 | 缺口 |
|---|---|---|
| **多租户** | mvp 单租户 T1，设备→租户硬编码 | 无租户隔离、无租户入驻 |
| **玩家身份** | `player_id = sess:<cookie>`，仅为**浏览器会话** | 无登录、无跨设备「我的订单」、无防刷 |
| **真实支付** | `pay_type` 只是字段 | 无微信/支付宝、无回调、无对账文件、无拒付 |
| **撮合** | 无 | 没有「真人车主 ↔ 门店」的双边交易；修车收款仍在本地 |
| **点击封顶落表** | 网关内存计数 | 网关重启归零（§5.4） |
| **配件落到具体 SKU** | 用 `SKU-PART-CREDIT` 额度份数 | `player_item` 里看不出是哪个件 |
| **退款闭环** | `/refund` 接口在，游戏未接 | 无退款 UI，`pending` 单无法冲正（§4.3） |
| **存档 / 防作弊** | 刷新即重开 | 权威只在已接入的两条链路上，本地数值仍可改 |
| **WS / 多端同步 / 离线队列** | 无 | 需要时才上（服务端主动推送场景） |

---

## 10. v2 实测（2026-12-02，干净库 + 本机 Edge headless/CDP 驱动 `e2e-check.js`）

环境：mvp `:8787`（重置后的干净库）、网关 `:8790`、浏览器会话 `GS-0e85ef16`。全部由脚本真点 UI 完成，非手工；结束打印 `E2E_OK`。

### 10.1 开局对账

```
本地 1200.00 / 平台 1200.00（120000 分）/ 差额 0.00（已平）/ 链尾 seq 1 · 914d797ff9e9… / 会话 GS-0e85ef16
[BIZ-0001] DAY BOOT version=0.4 balance=1200 stage=1 hwStrict=true biz=full staff=2 maxSlots=4
[BIZ-0003] SERVER 平台账户 1200.00 元，高于起点 1200 元，不注资        ← 注入幂等
```

### 10.2 决定 1 证据：差额、结转、逃生

```
交车后：本地 1366 / 平台 1128 / 差额 238 待结转 / 按钮「结算营业款 119 元…」
抽干：  单 1127 元 → 平台 1.00 元
结转：  点按钮 → 平台 683.00 / 本地 684 / 差额 1.00（已平 · 不足 2 元无从对半）/ 账本 seq 4
[BIZ-0031] SERVER 入账 68200 分（营业款结转（本地→平台，对半拉平））→ 平台余额 68300 分 / 账本 seq=4
[BIZ-0032] SETTLE 结转 682 元：本地 684 元 / 平台 683.00 元（差额 1.00 元）
```

### 10.3 决定 2 证据：拒单 → 结转到能买

```
[BIZ-0029] PUSH order=WO-01002 push=oem A=0.85 accept=1 quote=+8%(329) rep=+1
[BIZ-0030] PART 拒单：平台账户 1.00 元 不足本单 144.00 元，未发下单请求
   面板：part=null，本地仍 1366（未扣），时钟未推进，红条文案 = 规定文案
[BIZ-0033] SERVER 原厂件 采购 144 元 下单 BF1796225875347687 ×144 → done/step=3 账本 seq=5 平台余额 539.00 元
```

即：**平台花光 → 拒单（文案固定、钱一分没动）→ 结转 → 同一张单立刻买成功**，闭环成立。结转成功后红条会自动撤掉（不再出现「余额 683、差额已平、却仍报余额不足」的自相矛盾）。

### 10.4 决定 3 证据：刷新不重复计 / 两广告位不串账

```
刷新前 banner 计 1 / 撞 0 / 点计 0，today 1 / 0
刷新后 banner 计 1 / 撞 2 / 点计 0，today 仍 1 / 0，window w30-997903
[BIZ-0004] AD 曝光 门头广告屏[slot-home-banner] 窗口内已计过，不计费（window=w30-997903 code=DUPLICATE_EVENT） src=page-load
[BIZ-0025] AD 曝光 车间等候区屏[slot-shop-inter] 窗口内已计过，不计费  src=work-start-CAR-002   ← 第二次开工也撞
[BIZ-0035] AD 点击 车间等候区屏 计入 window=w60-29937097 code=OK 计费=50分  src=workshop-wait
结算：slot-home-banner CPM 800 分/千次 × 1 次曝光 ÷ 1000 = 1 分
      slot-shop-inter  CPC 50 分/次 × 1 次点击 = 50 分
```

网关逐条判定（`bridge.log`）：门头屏上报 3 次 → `counted / dedup / dedup`；车间屏上报 2 次 → `counted / dedup`；点击 1 次 → `counted`。

### 10.5 点击封顶（`cap-check.js`，61 秒间隔跨 3 个 60s 窗口）

```
#1 counted billed=50   #2 counted billed=50   #3 counted billed=50
#4 verdict=cap code=SESSION_CAP_REACHED billed=0
slots: {counted:3, dedup:0, capped:3}
```

### 10.6 玩法侧

```
battery 单：A=0.85（广告 0.25 + 口碑 0.06）→ accept=1 → 报价 +8%(216) → 原厂件 72 元（真扣）→ p=0.98 PASS +238 → 交车 rep 54
suspension 单：A=0.85 → quote +8%(329) → 原厂件 144 元（结转后才买成）→ 交车
会员卡：平台 539.00 → 239.00（−300），S.vip=true，此后配件实付 −5%
```

**原链路回归**：接待 → 开工 → 检测×2 → 确诊 → 原厂件 → 试车 → 交车 全程跑通；HUD 口径不变（`资金 / 口碑 / 工时 x/4`），`SETTLE amount=+238 rep=+3`。

### 10.7 sqlite 逐表取证（`bizflow-server/mvp/data/bizflow.db`）

```
account        acc-player-1 23900                                   （acc-a1/a2/b1 各 100000，未动）
orders         BF…868784102  SKU-PART-CREDIT ×72    7200   done/3   （首单原厂件）
               BF…871450743  SKU-PART-CREDIT ×1127 112700 done/3   （抽干平台账户用单）
               BF…875347687  SKU-PART-CREDIT ×144  14400  done/3   （结转后那单）
               BF…878145610  SKU-VIP-CARD    ×1     30000  done/3   （会员卡）
ledger_record  1 100000 prev 19affba7a8 hash 914d797ff9   ← 初始注入（credit）
               2   7200 prev 914d797ff9 hash 83b48ba5f0   ← 配件采购
               3 112700 prev 83b48ba5f0 hash d7b68e31c5   ← 抽干
               4  68200 prev d7b68e31c5 hash 025b7fe804   ← 营业款结转（credit）
               5  14400 prev 025b7fe804 hash b99d2df897   ← 结转后再买
               6  30000 prev b99d2df897 hash b231b7d128   ← 会员卡
ledger_anchor  DEV-GAME tail_seq=6 tail_hash=b231b7d128c6       ← 与 seq6 一致，链连续无缺口
ad_event       ADIMP:slot-home-banner:GS-0e85ef16:w30-997903   0
               ADIMP:slot-shop-inter :GS-0e85ef16:w30-997903   0
               ADCLK:slot-shop-inter :GS-0e85ef16:w60-29937097  50
ad_settlement  slot-home-banner 2026-12-02 imp 1 clk 0 amount 1
               slot-shop-inter  2026-12-02 imp 1 clk 1 amount 50
player_item    SKU-PART-CREDIT 1343（=72+1127+144，3 单）· SKU-VIP-CARD 1
```

`ad_event` **只有 3 行**——上报了 5 次曝光 + 1 次点击，被唯一键挡掉 3 次。这就是「判重在 SQLite 层」的直接证据：不是前端没发，是数据库拒收。

### 10.8 截图

`screenshots/03…09`（整页、无遮罩）：03 开局对齐 1200、04 报价决策与选件（A=0.85、平台真扣款）、05 交车后差额 238、06 余额不足拒单（红条 + 面板 1366 / 1.00 / 待结转 1365）、07 结转后（684 / 683 / 已平）、08 两个广告位与两条算式、09 收尾全链路。

---

## 11. 怎么跑

```bat
:: 1) mvp（8787）
E:\code\AICU-SS\bizflow-server\mvp\start.cmd

:: 2) 游戏 + 网关（8790，自动开浏览器）
E:\code\AICU-SS\aicu-ss\knowledge\K-游戏化\prototype\start-game.cmd
```

自动化实测（本机已装 Edge）：

```bat
cd /d E:\code\AICU-SS\aicu-ss\knowledge\K-游戏化\prototype
node e2e-check.js     :: 全链路，输出 [01-开局]…[16-日志尾]，成功打印 E2E_OK
node cap-check.js     :: 点击封顶，约 3 分钟，成功打印 CAP_CHECK_OK
```

两脚本零 npm 依赖：拉 `msedge --headless=new --remote-debugging-port=9222`，用 Node 内置 WebSocket 走 CDP。

只双击 `garage-tycoon.html`（`file://`）也能玩，但面板显示「未接入（file:// 直开）」、购买与打点不发请求——**刻意**，避免误以为在跑真账。
