# 签名只证明「没被改过」：HMAC、时间窗与重放

**学科**：密码学 / 消息认证与协议安全
**仓库/模块**：`bizflow-server` / `SEC`（设备报文验签、防重放与密钥边界）
**项目锚点**：`internal/mqtt/verify.go:Verify`、`internal/mqtt/verify.go:signPayload`、`internal/handler/reconcile.go:checkNonce`、`internal/ledger/verify.go:VerifySignature`
**三层截断位置**：全层

**先修**：无
**建议课时**：28–30 分钟

---

## 0. 你将学到

- 能解释 MAC（message authentication code）与数字签名的差别，并说清"防篡改不防抵赖"的确切含义。
- 能写出 HMAC-SHA256 的构造层次（ipad/opad、两次哈希），说明它为什么不是 `SHA256(key ‖ msg)`。
- 能推导"时间戳窗口 + nonce"为什么必须同时存在，并算出 nonce 的最小存活时间。
- 能解释常量时间比较防的是什么侧信道，`==` 与 `hmac.Equal` 差在哪。
- 能定位本仓两处验签路径（MQTT 与 HTTP 见证端点）的差异，并指出密钥缺失时的行为方向。

## 1. 先建立直觉

快递箱上的封条。封条完好说明"路上没人打开过"（完整性），但封条是发货人自己贴的——**发货人随时可以再贴一条**，所以它证明不了"货是发货人说的那样"。类比在哪里失效：数字签名（非对称）能证明"只有私钥持有者能生成"，封条（对称 MAC）不能；本仓的 HMAC 属于后者。

本项目如果没有这层认识：会以为"服务端验签通过"就等于"设备无法抵赖这笔交易"。实际上服务端持有同一把 `device_secret`，理论上可以伪造任意设备报文——证据链在司法/审计场景里会断裂。README 的"已知差距 2"明确写了这一点，并把真 SM2 国密验签留作后续替换点。

## 2. 核心概念

### 2.1 MAC 与数字签名

| 维度 | MAC / HMAC（对称） | 数字签名（非对称，如 SM2/RSA） |
|---|---|---|
| 密钥 | 一把共享密钥 | 私钥签名、公钥验签 |
| 能证明 | 报文由**持有该密钥的一方**生成，且未被改动 | 报文由**私钥持有者**生成 |
| 抗抵赖 | 不能（双方都能生成） | 能（对方无私钥） |
| 性能 | 快（哈希级） | 慢 1–2 个数量级 |
| 本仓用途 | 传输层防篡改（MQTT/HTTP 报文） | 举证层（`cane_verify` 公钥表已建，实现待替换） |

### 2.2 HMAC 的构造

```
K'  = K 长度 == block_size ? K : (K 补零到 block_size)      // block_size = 64 B (SHA-256)
inner = SHA256( (K' XOR ipad) ‖ msg )        ipad = 0x36 重复 64 次
HMAC  = SHA256( (K' XOR opad) ‖ inner )      opad = 0x5c 重复 64 次
```

为什么不能写成 `SHA256(key ‖ msg)`：Merkle–Damgård 结构的哈希存在长度扩展攻击（length extension），攻击者可在已知 `H(key‖msg)` 的情况下续算 `H(key‖msg‖padding‖extra)`。HMAC 通过"外层再哈希一次"把这条路堵死。

数量级：输出 256 bit；暴力穷举密钥的代价按 2^256 计，与 SHA-256 的抗碰撞强度 2^128 是两回事——不要混用这两个数字。

### 2.3 重放（replay）与两个互补机制

重放不需要破解任何东西：攻击者录下一条合法报文，原样再发一次即可。防线有两层：

- **时间窗**（coarse filter）：只接受 `|now − ts| ≤ W` 的报文，把"可重放期"压到 W 秒。
- **nonce 去重**（exact filter）：同一 nonce 只接受一次，把"窗口内可重放次数"从 N 压到 0。

时间窗单独用不够（窗口内可无限重放），nonce 单独用也不够（攻击者每次换新 nonce，服务端要永久记住所有 nonce）。两者是"空间"与"时间"的互补。

### 2.4 常量时间比较

字符串 `==` 逐字节比较，遇到第一个不同的字节就返回，耗时与"前多少字节相同"相关。攻击者若能精确测时，可逐字节猜出正确的 MAC（每字节最多 256 次尝试，总代价从 2^256 降到约 256 × 长度）。`hmac.Equal` 做了两件事：长度不同时立即返回 false（长度不是秘密），长度相同时**对全部字节做异或累加**，不提前退出。

## 3. 关键公式与算例

### 3.1 签名域（本仓实际拼接方式）

```go
// internal/mqtt/verify.go: signPayload
raw := strings.Join([]string{p.BizFlowID, p.ClientReqID, p.DeviceID,
                             strconv.FormatInt(p.Ts, 10), p.Nonce}, "")
sign := hex(HMAC-SHA256(device_secret, raw))
```

即 `raw = biz_flow_id ‖ client_req_id ‖ device_id ‖ ts ‖ nonce`，**无分隔符、无长度前缀**。

### 3.2 算例一：拼接歧义

取 `ts` 与 `nonce` 相同，观察两组不同语义的字段：

```
组 A: biz_flow_id="BF1", client_req_id="23", device_id="4"
组 B: biz_flow_id="BF1", client_req_id="2",  device_id="34"
raw_A = "BF1" + "23" + "4"  = "BF1234"
raw_B = "BF1" + "2"  + "34" = "BF1234"
```

两组 `raw` 完全相同 → 同一个签名对两组语义都成立。当字段长度可变且由签名方控制时，签名域存在"一签多义"。规范做法是每个字段前置长度（如 `u16 len ‖ bytes`）或使用不可出现在值中的分隔符。本仓字段取值范围有约束（`device_id`/`client_req_id` 均为设备侧确定，`biz_flow_id` 由服务端生成），实际可利用性有限，但**审计与不可否认性论证会因此失效**——这是本文标注的观察点，T10/T11 未覆盖。

### 3.3 算例二：重放次数与 nonce 存储

- 无 nonce 时：窗口 `W = 300 s`，攻击者以 100 次/秒重放同一条 confirm → 可重放 `300 × 100 = 30,000` 次。若每次 confirm 触发一次统计累加，金额虚增 3 万倍。
- 有 nonce 时：`SetNX` 第二次即失败（`!ok` 直接丢弃），重放次数 = 0，代价是 1 次 Redis 往返。
- 存储预算：1000 报文/秒 × 600 s = 60 万个键；按每键约 80 B（键名 `mqtt:nonce:{device}:{nonce}` + 值 + 过期元数据）计 ≈ **48 MB**。流量 10 倍时 480 MB，此时淘汰策略**不能**用 LRU——nonce 被淘汰等于重放防护失效，方向必须是"内存不足即拒绝（fail-closed）"或缩短窗口。

### 3.4 算例三：窗口两侧对称的代价

`checkTS` 取绝对差，允许 `now − ts = ±300 s`。设备时钟只要向前偏 300 s，其报文的可用期就从"发出后 300 s"延长到"发出后 600 s"。这不是漏洞（nonce 仍生效），但意味着**时间窗的实际宽度是设备时钟偏移的函数**，不能把 W 当成硬保证。

## 4. 项目里怎么用（锚点逐条）

**4.1 `internal/mqtt/verify.go:Verify` — 先窗口、后签名**

`checkTS(p.Ts)` 在前，`hmac.Equal([]byte(want), []byte(p.Sign))` 在后。先校时间是有意的：过窗报文无需再算 HMAC（省一次哈希，也避免把"时钟错误"报成"签名错误"，排障方向不会跑偏）。改动它会破坏什么：把签名检查提前不影响安全性，但错误码语义会变得难以区分。

**4.2 `internal/service/mqtt.go:onMessage` — nonce 在验签通过之后占用**

`SetNX("mqtt:nonce:"+deviceID+":"+nonce, 1, 600*time.Second)`；`!ok` 直接 return 而不写工单（重复不是异常）。键带 `deviceID` 前缀：不同设备恰好用了同一个 nonce 不应互相误杀——nonce 的唯一性只在"同一设备"范围内被承诺。

**4.3 `internal/handler/reconcile.go:checkNonce` — HTTP 侧的 fail-closed 选择**

`h.rdb.SetNX` 出错时返回 500（拒绝），注释写明方向："误拒首发只是可用性抖动，放过重放是安全事件"。`httpNonceKey` 用 `http:nonce:` 前缀与 MQTT 分域，且抽成纯函数以便单测锁定键格式——前缀漂移会让两域共键、互相误杀，这类 bug 在集成测试里极难定位。

**4.4 `internal/handler/reconcile.go:verifyHMAC` — 一处需拍板的方向**

```go
sec, err := h.secretRepo.Get(ctx, deviceID)
if err != nil {
    return true // 设备未配置密钥：草案级跳过
}
```

代码把"未配置密钥"（`gorm.ErrRecordNotFound`）与"数据库故障"（连接失败/超时）合并成同一个分支，两者都放行。这与 4.3 的 fail-closed 方向相反，属于**待收紧的边界**：建议区分两类错误，前者按声明放行并留痕，后者拒绝。本文如实记录，不判为已确认缺陷（T10 A1 记录的是 nonce 缺失，未涉及此处）。

**4.5 `internal/ledger/verify.go:VerifySignature` — 举证层的对称占位**

`hmac.New(sha256.New, key)` 用公钥 hex 当作 HMAC 密钥来"模拟 SM2"验签。这一层的关键限制不是算法，而是密钥性质：**验签方持有同一把密钥**，因此无法抗抵赖。调用方（service 层）接口已按"公钥 + 报文 + 签名"设计，替换为真 SM2 时不需要改业务代码——这是把"算法可替换性"做进接口的价值。

**4.6 `internal/model/base.go:DeviceSecret` 与 `internal/config/fingerprint.go` — 密钥不落入指纹**

`device_secret` 是独立扩展表（注释：不放入基础冻结表以保持最小集），`json:"-"` 防止序列化外泄。`Config.Fingerprint()` 用显式脱敏视图逐字段声明，密钥四类不入指纹——不靠字段名匹配（`*KEY*`/`*PASS*`）过滤，因为新字段加入时会静默漏判。改动它会破坏什么：把密钥纳入指纹，`/health` 的 `attribution` 段就成了密钥的旁路信道。

## 5. 常见误区

- **误以为**验签通过就等于"数据可信" → **实际上**只证明"持有密钥者发的、且没被改"。设备被物理攻破、密钥被读出后，签名依然有效。
- **误以为**HMAC 可以抗抵赖 → **实际上**对称密钥双方都有，服务端可伪造；抗抵赖必须非对称签名 + 私钥不出设备。
- **误以为**有了时间窗就不需要 nonce → **实际上**窗口内仍可重放 N 次；时间窗只是把 N 的上界从"无限"压到"W 秒内的报文数"。
- **误以为**`hmac.Equal` 只是"更严格的 ==" → **实际上**它防的是时延侧信道，功能上等价。
- **误以为**签名里包住 `data` 才安全 → **实际上**本仓 `data` 不入签名域（`TestVerify_DataNotSigned` 明确锁定该语义），这要求业务字段必须走独立校验路径；若把金额放进 `data` 又不签名，等于金额无保护。

## 6. 自测题

1. 概念：MAC 与数字签名在"抗抵赖"上的差别，根源是哪一层性质？
2. 概念：为什么 `SHA256(key ‖ msg)` 不安全，而 HMAC 安全？各用一句话说清攻击面。
3. 计算：`W = 120 s`，攻击者以 50 次/秒重放，无 nonce 时可重放多少次？若要 nonce 覆盖全窗口且留 1 倍余量，TTL 取多少？
4. 计算：nonce 键每键 90 B，2,000 报文/秒、TTL 900 s，Redis 需要多少内存？若实例上限 1 GB，能撑多少报文/秒？
5. 定位：本仓哪两处做了 nonce 去重？它们的键前缀分别是什么，能否合并成一个？

### 参考答案

1. 思路：看"谁能生成这个证明"。结论：MAC 的密钥双方共享，因此任何一方都能生成，第三方无法判定是谁；数字签名的私钥只有一方持有，故能唯一归因。根源是密钥分发模型（对称 vs 非对称），不是哈希强度。
2. 思路：前者受长度扩展攻击，后者用双层结构阻断。结论：`SHA256(key‖msg)` 在 Merkle–Damgård 结构下可被续算（已知摘要即可追加数据得到新摘要）；HMAC 的外层哈希把内部状态封住，续算拿不到可用输入。
3. 解：`120 × 50 = 6,000` 次；TTL 需满足 `T ≥ 2W`（覆盖"首次在下界接收 + 报文可用到下界 + W"）→ `T ≥ 240 s`，取 240 s 即"全窗口 + 1 倍余量"（本仓即 `600 = 2 × 300`）。
4. 解：`2000 × 900 = 1.8×10⁶` 键 × 90 B ≈ **162 MB**；1 GB 上限对应 `1×10⁹ / (90 × 900) ≈ 12,345` 报文/秒（还需预留碎片与副本开销，实用值更低）。
5. 思路：两处都在"验签之后、业务之前"。结论：`internal/service/mqtt.go:onMessage`（前缀 `mqtt:nonce:`）与 `internal/handler/reconcile.go:checkNonce`（前缀 `http:nonce:`）。不建议合并：两域是独立入口，分域可防止同一 nonce 在 MQTT 用过之后被 HTTP 侧误杀；合并会引入跨入口的假阳性拒绝。

## 7. 延伸阅读

- 仓内：`README.md`「已知差距 2」（对称 HMAC 的能力边界与 SM2 替换计划）、`docs/T10-代码审查记录.md` §2 A1（HTTP 侧 nonce 缺失的修复与 fail-closed 论证）、`docs/T4-落地实现设计.md` §0 红线 8（HMAC 不降级）。
- 仓内代码：`internal/mqtt/verify.go`、`internal/service/mqtt.go`、`internal/handler/reconcile.go`、`internal/ledger/verify.go`、`internal/config/fingerprint.go`。
- 交叉知识：`BZ-MQTT01-MQTT服务质量与重复投递.md`（重复来源与业务层吸收）、`BZ-TENANT01-多租户隔离与RBAC.md`（设备密钥与用户身份是两套独立凭证体系）。
- 标准：RFC 2104（HMAC）、RFC 6234（US Secure Hash Algorithms）、GB/T 32918（SM2 椭圆曲线公钥密码算法）。
