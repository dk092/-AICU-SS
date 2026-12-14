# 越权要在两处被拦住：行级 tenant_id 与 RBAC 的两道防线

**学科**：数据库安全 / 访问控制
**仓库/模块**：`bizflow-server` / `TENANT`（多租户隔离与角色校验）
**项目锚点**：`internal/middleware/tenant.go:Tenant`、`internal/store/tenant_loader.go:LoadTenantSet`、`internal/service/query.go:ListByTenant`、`internal/auth/jwt.go:GenerateToken`
**三层截断位置**：全层

**先修**：无
**建议课时**：27–30 分钟

---

## 0. 你将学到

- 能说出三种多租户隔离（独立库 / 独立 schema / 共享表行级）的成本与失效面，并说明本项目为什么选第三种。
- 能画出 RBAC 的"用户—角色—权限"三段关系，解释 `sys_user_tenant_role` 为什么是四元组而不是三元组。
- 能用"代理混淆（confused deputy）"解释为什么不能信任前端传来的 `tenant_id`。
- 能算出越权枚举的命中概率，并说明为什么 403 与 404 必须不可区分。
- 能指出本项目"接口级权限"与"行级权限"的撤销时延差异。

## 1. 先建立直觉

酒店前台。你报房号 1208 要开门，前台不会只凭"你说得出房号"就给钥匙——他会核对这张房卡是不是 1208 的（行级校验），并且核对你是不是有权进入客房区的人（角色校验）。类比在哪里失效：酒店只有一栋楼，而多租户系统的"房号"是攻击者可以任意构造的整数；一旦后端把"你报的房号"当成过滤条件，攻击者换个数就进了别人家。

本项目如果没有行级二次校验：`GET /api/transactions?tenant_id=42` 里 `tenant_id` 由前端传入，SQL 直接 `WHERE tenant_id = 42`，任何持有效 token 的用户都能读任意租户的流水——接口层 `RequireRole(merchant)` 只校验"你是商户"，不校验"你是哪个商户"。

## 2. 核心概念

### 2.1 三种隔离模型

| 模型 | 隔离强度 | 成本 | 失效面 | 迁移难度 |
|---|---|---|---|---|
| 独立数据库（database per tenant） | 最强 | 每租户一套实例/备份/监控 | 连接数爆炸、运维复杂度线性增长 | 低（迁库即可） |
| 独立 schema（schema per tenant） | 强 | 一套实例多 schema | 表数量 = 租户数 × 表数；DDL 变更要遍历 | 中 |
| 共享表 + 行级 `tenant_id` | 弱（依赖代码） | 最低 | **任何一处漏写 `tenant_id` 条件都是全量泄露** | 高（要拆数据） |

本项目选第三种。需求基线 D3 的定稿原文是"行级 `tenant_id`，后端统一注入过滤，前端无权控权"，并额外规定"基础老表禁止 GORM 自动 scope"。这个选择的代价必须被正视：**安全性完全由代码纪律承担**，所以才有下面两道防线。

### 2.2 RBAC 三要素与本仓的四元组

经典 RBAC 是"用户—角色—权限"三段：用户被授予角色，角色被授予权限，权限对应操作。本仓多了一个维度——租户：

```
sys_user (user_id, account, password_hash, status)
        │
        ├── sys_user_tenant_role (user_id, tenant_id, role_code)   UNIQUE(user_id, tenant_id)
        │            │
        │            └── role_code ∈ { mall_admin, supervisor, merchant, legacy_readonly }
        │
        └── JWT (user_id, role_code, exp)   —— 不含 tenant_id
```

关键设计：**"一用户在不同租户可不同角色"由数据层承载，会话层固定单角色**。登录时必须选定 `role_code`，服务端校验 `(user_id, role_code)` 在关联表存在，然后签发只含 `user_id + role_code` 的 token。租户集合不入 token，每次请求现查 PG。

### 2.3 最小权限（least privilege）与职责分离（separation of duties）

RBAC 草案的四个角色就是按这两条原则切的：

- `mall_admin`：本租户 + 子租户，**只读**（统计/监管/对账），禁写子租户业务与资金。
- `supervisor`：全租户只读（含已合并旧租户），无写权限。
- `merchant`：仅本租户，自己数据全权。
- `legacy_readonly`：仅原旧租户的历史快照。

职责分离在本仓的具体体现：没有任何一个角色同时拥有"写交易"与"改对账结论"。代价是运营上需要两个账号协同，这是设计意图，不是缺陷。

### 2.4 代理混淆（confused deputy）

代理混淆指：一个有权限的程序被低权限调用者"借道"，用程序自己的权限完成了调用者本不该做的事。本仓的典型形态就是查询接口——服务进程有读全库的权限，如果它按调用者传来的 `tenant_id` 直接查，就成了替攻击者执行的代理。防法只有一条：**权限判断的真值必须来自服务端（PG），不能来自请求参数**。JWT 不含 `tenant_id` 是同一原则的另一面。

## 3. 关键公式与算例

### 3.1 判据：行级校验必须先判成员资格

```go
// internal/service/query.go: ListByTenant
if !containsTenant(tenantSet, tenantID) {
    return nil, 0, errors.New("tenant not in user accessible set")
}
// 再执行 JOIN biz_flow_map 的过滤
```

两条都要有：`containsTenant` 挡"请求的租户不在我的集合里"；`JOIN ... WHERE m.tenant_id = ?` 挡"SQL 只查基础表导致漏过滤"。少任何一条，另一条都可能被绕过（例如未来有人复用 service 但传入错误的 `tenantSet`）。

### 3.2 算例一：越权枚举的命中概率

租户总数 10,000，某用户可访问 3 个。单次盲猜命中率 `3 / 10,000 = 0.03%`；枚举 10,000 次（若无限流，单机每秒 100 次约 100 秒跑完）的期望命中数：

```
E[命中] = 10,000 × 0.0003 = 3
```

结论：**租户 ID 必须不可枚举**，因此 403 与 404 的响应体、响应时间要不可区分；同时需要速率限制。`ListByTenant` 对"不在集合"统一返回 403 且文案固定，方向是对的；但 `GetByBizFlowID` 在 `biz_flow_id` 不存在时返回 404、越权时同样返回 404（`Scan` 无结果），两者恰好一致，属于巧合而非显式设计——若要长期维持，应加注释锁定。

### 3.3 算例二：关联表规模与唯一索引的副作用

2,000 租户 × 平均 40 名员工 × 平均 1.2 个角色 = **96,000 行**。`UNIQUE(user_id, tenant_id)`（`model/user.go` 的 `uniqueIndex:idx_user_tenant`）意味着同一用户在同一租户**只能有一个角色**。于是"某商户员工既要录单又要复核"这种职责分离诉求无法在同一租户内用两个角色表达，只能靠 `role_code` 细化或引入权限表。这是模型约束，不是 bug，但会直接影响角色设计。

### 3.4 算例三：撤权的两条时延不同

设 09:00 撤销用户 U 对租户 A 的授权，09:01 U 用旧 token 访问：

- `GET /api/transactions?tenant_id=A`：`Tenant` 中间件每次请求都 `LoadTenantSet` 查 PG → A 已不在集合 → `containsTenant` 失败 → **403，立即生效**。
- `GET /api/supervisor/devices/{id}/lifecycle`：该路由组只挂 `Auth + RequireRole(supervisor)`（`router/router.go`），`role_code` 来自 **JWT**，`jwt.expire: 24h` → 最长 **24 小时后**才失效。

结论：行级权限是"即时"，接口级权限是"最长 token 有效期"。要缩短后者，只能缩短 `expire`、维护吊销列表，或让 `RequireRole` 也查库（每请求一次额外查询）。

## 4. 项目里怎么用（锚点逐条）

**4.1 `internal/auth/jwt.go:GenerateToken` — 最小载荷是安全边界**

`Claims{UserID, RoleCode}` + `ExpiresAt/IssuedAt`，**不含 tenant 集合**。红线 #7 的依据：JWT 一旦签发无法撤销，若把租户集合写进去，撤销授权要等 token 过期；不写则每次查库即时生效。改动的代价：多一次 PG 查询/请求（`LoadTenantSet` 单表 `Pluck`），换来撤销的实时性。

**4.2 `internal/store/tenant_loader.go:LoadTenantSet` — 真值查询的唯一入口**

```go
l.db.Model(&model.SysUserTenantRole{}).
    Where("user_id = ? AND role_code = ?", userID, roleCode).
    Pluck("tenant_id", &tenantIDs)
```

两点要注意：其一，过滤条件是 `(user_id, role_code)`，即"本次会话选定的角色"决定可见租户集合——同一用户以 `merchant` 登录与以 `supervisor` 登录看到的范围不同；其二，它**不沿 `parent_tenant_id` 链展开子租户**，而 RBAC 草案 §5 写的是"商场超管经 `parent_tenant_id` 链查子租户"。若关联表未逐条登记子租户，`mall_admin` 将看不到子租户数据。这是草案与实现的口径差，属于**观察点**（T10 未记录），需要拍板是"关联表预先登记"还是"查询时展开"。

**4.3 `internal/middleware/tenant.go:Tenant` — 失败方向必须是拒绝**

`uid == 0` → 401；`loader` 报错 → 500（不放行）；成功则 `c.Set(CtxKeyTenantSet, set)`。配套的 `router.go` 里 `if tenantLoader != nil { api.Use(middleware.Tenant(tenantLoader)) }`：loader 为 nil 时 tenantSet 为空 → `containsTenant` 全部失败 → **fail-closed**。T10 R2 明确记录了这个方向是对的。

**4.4 `internal/middleware/tenant.go:RequireRole` — 第一层，只管"能不能调"**

路由声明允许的角色集合，不匹配 → 403。它不碰数据，因此**不能**替代行级校验；反过来行级校验也不能替代它（否则一个 `legacy_readonly` 用户可能通过参数构造触发写接口）。

**4.5 `internal/service/query.go` — 第二层，只管"能看哪些行"**

`ListByTenant` 双重条件：先 `containsTenant`，再 `JOIN biz_flow_map m ON m.biz_flow_id = t.biz_flow_id` 并 `WHERE m.tenant_id = ?`。为什么必须 JOIN：`trace_flow` 是基础冻结表，**没有 `tenant_id` 列**（`model/base.go` 注释："租户过滤走 biz_flow_map JOIN"）。`GetByBizFlowID` 用 `m.tenant_id IN ?`（传整个集合），语义是"这笔流水属于我可见的任一租户"。改动它会破坏什么：改成 `tenant_id = ?` 单值会让"用户跨自有多个租户查同一笔"失效；改成裸查 `trace_flow` 则完全失去租户边界。

**4.6 `internal/router/router.go` — 一个有意为之的例外**

`sup` 组只挂 `Auth + RequireRole(supervisor)`，**不挂 `Tenant`**。理由是监管接口跨租户只读、不读 `tenantSet`。T10 R1 建议在文档固化此例外——否则后来的人极易"补上"中间件（导致监管看不到任何数据）或误判为漏洞。

## 5. 常见误区

- **误以为**接口层加了 `RequireRole` 就有租户隔离 → **实际上**角色只回答"能不能调这个接口"，不回答"能看哪些行"。
- **误以为**把 `tenant_id` 放进 JWT 更省一次查询 → **实际上**撤权要等 token 过期（最长 24 h），且 token 泄露即租户集合泄露。
- **误以为**GORM 的 `scope` 自动加租户条件更安全 → **实际上**本仓明确禁用（红线 #6）：隐式过滤会让"跨租户只读"的监管接口无法工作，且出问题时极难排查。
- **误以为**`supervisor` 是"超级管理员" → **实际上**它是**只读**跨租户角色，没有任何写权限。
- **误以为** 403 与 404 无所谓 → **实际上**两者的差异就是枚举预言机；本仓恰好统一（3.2），但未显式锁定。

## 6. 自测题

1. 概念：为什么本仓的关联表是四元组（user, tenant, role）而不是三元组，唯一索引又带来了什么限制？
2. 概念：用一句话解释"代理混淆"，并指出本仓哪一行代码在防它。
3. 计算：租户 20,000 个，用户可访问 5 个，枚举 20,000 次的期望命中数是多少？单次命中率？
4. 计算：`jwt.expire = 8h`，撤销 `supervisor` 角色后，旧 token 最长还能访问监管接口多久？若把 `expire` 改为 1h，每用户日均请求 2,000 次，登录次数会增加多少次/日？
5. 定位：`ListByTenant` 中哪两处分别实现"接口级之外的行级校验"？若删掉 JOIN 只留 `containsTenant` 会怎样？

### 参考答案

1. 思路：看"角色属于谁"的粒度。结论：角色不是授予"用户"而是授予"用户在某租户下的身份"，因此必须有 `tenant_id`；`UNIQUE(user_id, tenant_id)` 保证同一用户在同一租户只有一条角色记录，代价是同一租户内无法同时持有两个角色（职责分离只能靠细化 `role_code` 或引入权限表）。
2. 思路：程序自己的权限被调用者借用。结论：服务进程有全库读权限，若按请求参数里的 `tenant_id` 过滤，就替攻击者完成了越权查询；防线是 `if !containsTenant(tenantSet, tenantID)` 这一行——真值来自 PG 查出的集合，不来自请求。
3. 解：单次 `5 / 20,000 = 0.025%`；期望命中 `20,000 × 0.00025 = 5`。
4. 解：最长 8 小时（token 过期前一直有效，因为 `RequireRole` 只读 JWT 里的 `role_code`）；`expire` 改 1h 时，8 小时工作制下每用户每天需重新登录约 8 次（原 1 次），日增登录 7 次/用户，2,000 请求/日不受影响但登录接口 QPS 上升。
5. 思路：一处是集合成员判断，一处是 SQL 过滤。结论：`containsTenant(tenantSet, tenantID)` 与 `JOIN biz_flow_map m ... WHERE m.tenant_id = ?`；删掉 JOIN 后 `trace_flow` 无 `tenant_id` 列，查询无法按租户过滤，`containsTenant` 只挡住了"请求参数"层面的越权——一旦调用方传入的 `tenantID` 恰好在集合内但想查的 `biz_flow_id` 属于别人，就会读到越权数据（`GetByBizFlowID` 正是靠 `IN tenantSet` 兜住这一类）。

## 7. 延伸阅读

- 仓内：`BizFlow第一阶段RBAC模型草案.md`（四角色权限矩阵与 B4/B5 张力解法）、`docs/T10-代码审查记录.md` 红线 #2/#6/#7 与 R1/R2、`docs/T12-端到端联调记录.md` 第 7 步（权限隔断 3 条断言）。
- 仓内代码：`internal/middleware/tenant.go`、`internal/store/tenant_loader.go`、`internal/service/query.go`、`internal/router/router.go`、`internal/model/user.go`。
- 交叉知识：`BZ-SEC01-HMAC与重放攻击防护.md`（设备密钥与用户身份是两套独立凭证）、`BZ-TXN01-数据库事务与隔离级别.md`（基础表无 `tenant_id` 是"冻结表"决策的连带后果）。
- 经典文献：Sandhu 等提出 RBAC 的经典论文（Role-Based Access Control Models, IEEE Computer）；OWASP "Confused Deputy" 与 "Insecure Direct Object Reference" 条目。
