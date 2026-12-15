# 纯函数 handler 模式：把"统一协议"收窄成三件不带协议假设的纯函数

**学科**：软件工程 / 协议工程 / 接口边界
**仓库/模块**：`aicu-ss/impl/bus/aicu_bus_handler.{h,c}`、`aicu-ss/specs/aicu_bus_protocol.h`、`aicu-ss/doc/bus-protocol.md`
**项目锚点**：B36 §1.5「FW-HANDLER01」；`impl/README.md` §7；`tests/test_bus_handler.c`
**三层截断位置**：🔴→🟠 物理层→判决层（事件在"上总线"这一步的语义归一）

**先修**：`H18-AICU总线三张表与协议枚举.md`（本篇讲的是三张表的**代码形态**，先读语义）
**建议课时**：15 分钟

> 反向建库来源：B36 §6「FW-HANDLER01」。本文提取自 A6 阶段的三次收敛过程，
> 以及在这次收敛中发现的一个真实安全缺陷。

---

## 0. 你将学到

- 能解释为什么"统一 handler"这个说法本身就是错的靶子。
- 能列出那三件真正可以公共化的纯函数，以及它们各自的判据来源。
- 能说出 `DISARM / ARM` 子串匹配缺陷的成因，以及"精确 token 全等"为什么必须由调用方切 token。

## 1. 问题：两个 app 都有"handler"，但它们不是一个东西

初版文档假设存在"统一的纯函数 handler"：协议报文进、事件结构出。实际侦察后发现两边形态完全不同：

| | tomato | cane |
|---|---|---|
| 传输 | HTTP + JSON，手解析 body | 二进制帧 `'C''V'` + seq/len + HMAC-SHA256 + CRC32 |
| 风险模型 | 家用局域网，无对手 | 载具安全边界，有 MAC 校验 / 防重放 / S0–S4 会话状态机 |
| 解析代码量 | 几十行 `strstr` | 帧解析器 + 重同步 + MAC 降级防护 |

而 `specs/aicu_bus_protocol.h` 与 `doc/bus-protocol.md` 只约束**语义**：三张表、事件字段集合 `{event, source, intensity, device_ts, sealed, hash}`、查询接口 `GET /api/aicu/events?since=`。**它们一行都没有定义字节怎么排。**

所以"统一 handler"要落地，只有两条路，都不可接受：

- 往 `specs/` 里加编码定义 → 走修宪，且必然要么把 MAC/重放降级成可选开关，要么把 JSON 解析塞进载具固件；
- 任选一方的编码当"标准" → 另一方的安全模型被削平。

## 2. 收窄后的三件

把"handler"拆成"与编码无关"和"与编码有关"两部分，只上升前者：

| 函数 | 替代的重复 | 为什么与编码无关 |
|---|---|---|
| `aicu_bus_hex` / `aicu_bus_unhex` | 两边都在手写 `for + snprintf("%02x")` | 32 字节哈希 ↔ 64 字符，可往返，不问它从哪来 |
| `aicu_bus_cmd_token` / `aicu_bus_cmd_name` | tomato 里 5 条 `strstr` 分支 | 输入是**已切好的单个 token**，输出是枚举；不负责从报文里切 |
| `aicu_bus_evt_to_json` | tomato `_serializeEvent` | 键顺序由 `bus-protocol.md` 固定，与旧实现逐字节一致 |

关键设计：**`aicu_bus_cmd_token` 只接受一个 token，不接收整段 body。** 切分责任留在 app——因为"什么算一个 token"本身是报文格式问题（HTTP body 的切法与二进制帧的切法不同）。

## 3. 那个真实缺陷：`strstr("ARM")` 会命中 `"DISARM"`

tomato 旧 `_parseCmd` 的写法是顺序 `strstr` 匹配，且 `"ARM"` 排在 `"DISARM"` 之前：

```
if (strstr(body, "ARM"))    → 启用物理反射
else if (strstr(body, "DISARM")) → 停用物理反射
```

而 `"DISARM"` 包含子串 `"ARM"`。于是：**停用指令被解析成启用**——该停的反射没停。这不是风格问题，是安全语义反了。

上升版的判据：**精确全等**，并显式接受三种别名（`SET_MODE` / `1` / `0x01`），其余一律拒绝。`tests/test_bus_handler.c` 专门留了回归用例：

```
REGRESSION: DISARM resolved as DISARM, never ARM
```

> 判据：**子串匹配用在有语义分支的地方，就是把"顺序"当成了"优先级"。** 只要一个分支名是另一个的子串，顺序匹配必然出错——而且错的方向由代码书写顺序决定，极其隐蔽。

### 3.1 这个缺陷后来怎么收的（2026-12-15）

tomato 侧的实现已经从"顺序 `strstr`"改成 token 边界匹配，做法是一个 12 行的 `_hasToken()`：命中位置的前后字符都不得是 `[A-Za-z0-9_]`。这一下同时解决三个问题——

| 误判 | 旧 `strstr` | `_hasToken` |
|---|---|---|
| `"DISARM"` 命中 `"ARM"` | 是 | 否（前一个字符是 `S`） |
| `"ALARM"` 命中 `"ARM"` | 是 | 否（前一个字符是 `L`） |
| `"cmd":12` 命中 `"cmd":1` | 是 | 否（后一个字符是 `2`） |

配套的顺序调整：数字形式 `"cmd":N` 整体优先于字符串名解析，字符串名内部从长到短（`SET_THRESHOLD` → `SET_MODE` → `DISARM` → `ARM` → `PING`）。

值得留意的是**为什么原有测试没抓到**：既有用例走的是数字形式 `{"cmd":4}`，那一路根本不经过 `strstr("ARM")` 分支。所以回归用例必须用字符串形式 `{"cmd":"DISARM"}`。加上它之后，修复前 FAIL=1、修复后 47/47 PASS。

上升版 `aicu_bus_cmd_token` 依旧是更彻底的答案：它压根不接触"整段 body"，只对一个已经切好的 token 做全等比较，从接口形状上就杜绝了子串问题。

## 4. 事件 → JSON：键顺序也是契约

`aicu_bus_evt_to_json` 输出固定键序：

```json
{"event":N,"source":N,"intensity":X.XXX,"device_ts":N,"sealed":true,"hash":"<hex64>"}
```

为什么键序要点死：HTML 侧与 mock 侧对同一事件做逐字节比对（活印章式对拍）。键序一变，diff 全红，看起来像逻辑错，实际是序列化顺序问题——浪费一整轮排查。

> 判据：**凡是要被逐字节比对的东西，序列化顺序必须写进契约，不能交给实现自由。**

## 5. 明确不做什么

| 不做 | 理由 |
|---|---|
| 帧格式 | cane 的安全边界，`dock_link.h` 永久持有 |
| JSON 解析器 | 与序列化不对称：解析需要容错策略，而容错策略是 app 的业务判断 |
| MAC / 防重放 / S0–S4 状态机 | 依赖会话概念，不是纯函数 |
| 传输泵 | 见 `H19-传输端口抽象与send-recv契约.md` |

## 6. 失效条件

| 场景 | 为什么 |
|---|---|
| 三张表本身要改（加 source 枚举） | 那是 `specs/` 变更，不是 handler 的事；handler 只消费枚举 |
| 某个 app 的 JSON 需要不同键序 | 说明它不该用这份序列化器，"统一"是幻觉 |
| 报文里有多个指令 token | 切分策略留在 app，正是为了避免在这里猜 |

## 7. 相关文件锚点

| 主题 | 位置 |
|---|---|
| 实现 | `aicu-ss/impl/bus/aicu_bus_handler.{h,c}` |
| 判据测试（47 断言，含 DISARM 回归） | `aicu-ss/tests/test_bus_handler.c` |
| 语义契约 | `aicu-ss/specs/aicu_bus_protocol.h`、`aicu-ss/doc/bus-protocol.md` |
| 为什么不含线路编码 | `aicu-ss/impl/README.md` §7 |
| 语义侧教案 | `H-架构与组织/H18-AICU总线三张表与协议枚举.md` |
