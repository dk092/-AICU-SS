# impl/ — 主仓公共实现层（母版）

> 定位：`specs/` 放**标准**（只有 `.h` 契约与 `kat/` 纯文本判据），`impl/` 放**实现**（`.c` 与最小可跑代码）。
> 立档：2026-12-15（B36 Phase A）。上游依据：`../doc/B36`、`../doc/B37`、`../CONSTRAINTS.md`。

## 1. 这里放什么

| 目录 | 内容 | 状态 |
|---|---|---|
| `crypto/` | `sha256.c/h`（FIPS 180-4，自含，零外部依赖） | ✅ 已通过 `specs/kat/sha256-v1.txt`（12/12，含分块边界组） |
| `seal/` | 链式哈希内核：大端序列化器 + `H(prev_hash ‖ body)` + 锚点/后端契约 + 续链与重算校验 + FILE 后端 | ✅ `tests/test_seal.c` 45/45，含与 cane `envelope.c` **逐字节等价**用例；尚未接消费方（见 §6） |
| `bus/` | 纯函数工具：hex 编解码 + 指令 token 全等归一 + 事件→JSON；**不含任何线路编码** | ✅ `tests/test_bus_handler.c` 47/47；尚未接消费方（见 §7） |
| `transport/` | 端口形状 `{ctx,send,recv}` + 写满助手 + 内存管道桩；**泵（含帧解析）不上升** | ✅ `tests/test_port.c` 22/22；尚无消费方（见 §8） |
| `simulator/` | 协议级模拟器（`--offline` / `--inject` / `--clock`） | ⏳ 未开始 |

## 2. 铁律：子仓怎么用它（不破零代码依赖）

`impl/` 是**母版**，子仓拿的是**抄本**。禁止 symlink、禁止 git submodule、禁止跨仓 `#include`（CONSTRAINTS §一.1 原文禁令）。

```
主仓 impl/crypto/sha256.c  ──复制──▶  子仓 src/sha256.c        （子仓内自含编译）
        │                                    │
        └── impl/MANIFEST.txt 记录母版摘要     └── .vendor/impl.lock 记录抄本来源摘要
```

**为什么不用 include**：一旦子仓 include 主仓路径，别人单独 clone 该子仓就编译不过，等于拆掉"子仓独立可运行"的地基。

**一致性靠三样东西**（不是靠人记得）：

| 机制 | 文件 | 作用 |
|---|---|---|
| 母版清单 | `impl/MANIFEST.txt` | 母版每个文件的 SHA-256 + 每个抄本的去处 |
| 抄本锁 | `<子仓>/.vendor/impl.lock` | 该仓的抄本是从哪个母版摘要复制来的 |
| 校验 | `scripts/vendor_impl.ps1 -Command verify` | 母版被手改、抄本落后、抄本被本地改，三种情况全部报红 |

`verify` 的四种报错：`MASTER DRIFT`（改了 impl/ 没更新 MANIFEST）、`STALE COPY`（母版更新了没同步）、`COPY TAMPERED`（有人在子仓里直接改了抄本）、`NO LOCK`（从没同步过）。

> 摘要口径：SHA-256 基于 CRLF→LF 归一化后的 UTF-8 内容（`vendor_impl.ps1` 的 `Get-Sha` 与 `MANIFEST.txt` 同口径）。Windows `core.autocrlf=true` 工作区是 CRLF、git blob 是 LF；只换行不算漂移，真实内容改动仍会报红。

**标准头也在同一套锁里**：`MANIFEST.txt` 的母版路径允许用 `../specs/xxx.h` 跳出 `impl/`，把只读标准头（如 `aicu_bus_protocol.h`）的抄本一起纳管。这样"子仓编译用的是哪一版协议"是可验证的，且 CI 不必 clone 主仓。`specs/` 本身保持只读，不会因为 vendoring 而被改动。

## 3. 日常操作

```powershell
# 改了 impl/ 下任何文件之后的固定动作（两步都要）
# 1) 更新 impl/MANIFEST.txt 里该文件的 sha256（同一次提交）
# 2) 同步到所有消费它的子仓
.\scripts\vendor_impl.ps1 -Command sync

# 任意时刻（建议挂进 CI / 提交前钩子）
.\scripts\vendor_impl.ps1 -Command verify
.\scripts\vendor_impl.ps1 -Command verify -OnlyRepos aicu-app-cane/fw

# 跑母版自己的单测（不依赖 make）
.\tests\build.ps1
```

## 4. 上升门槛（什么时候才允许搬进来）

1. **两个以上 app 真实消费**，且不是"为了统一而统一"；
2. 搬进来时**同一次提交**带上 `tests/` 单测 + `MANIFEST` 条目 + 子仓 sync；
3. 纯函数类（crypto）用 KAT 即充分；**有状态/有 IO 类（seal、transport）KAT 只是必要条件**，还须补行为契约测试（同一输入序列 → 同一输出序列），否则两边 KAT 全绿也可能掉电行为不同。

> 现状（2026-12-15 实测）：`sha256` 有**两个真实消费方**，而且是"同算法、两种接口"的典型：
>
> | 消费方 | 原状态 | 切换后 |
> |---|---|---|
> | `aicu-app-cane/fw` | `src/sha256.c`，纯 C 签名 `sha256_init/update/final` | 直接复制母版，接口不变 |
> | `aicu-app-tomato/fw` | `sim/stub_sha256.h`，header-only 真实现，**mbedtls 签名** `mbedtls_sha256_*` | 改成薄适配头，内部转调 vendored `sha256.h`；算法与 K 常量已从本仓删除 |
>
> 由此上升门槛成立（两个 app）。被消掉的重复是"同一算法两份代码"；**接口差异留在消费方用适配层消化，不把 mbedtls 兼容层塞进母版**——母版只保留一种干净接口。

## 5. 禁止事项

- ❌ 在子仓里直接改抄本修 bug —— 改 `impl/` 母版，然后 `sync`；
- ❌ 改了 `impl/` 却不更新 `MANIFEST.txt` —— `verify` 会拦，但别指望它替你改；
- ❌ 把 `impl/` 变成 submodule 或让子仓 `#include` 它。

## 6. `seal/` 为什么只上升"内核"，不上升"记录组装"

封印层有三件事，只有前两件是公共的：

| 层 | 内容 | 归属 | 理由 |
|---|---|---|---|
| 序列化 | 大端写字段（`u8/u16/u32/u64/i64/bytes/zeros`） | **母版** | 避免结构体 padding 差异，specs §3.4 明文要求按字段写 |
| 链式内核 | `H(prev_hash ‖ body)`、锚点推进、续链/重算校验 | **母版** | 两 app 完全同构，且有跨仓 KAT 可守 |
| 记录 schema | 固定头字段顺序、判决核状态段长度、payload 语义 | **各 app** | cane 是 54B 置零段 + 载具 payload；tomato 是 bus 事件结构 |

**字节等价是硬约束**：`aicu_seal_chain_hash` 必须与 `aicu-app-cane/fw/src/envelope.c` 的 `compute_hash` 逐字节一致，否则已落盘 `anchor.bin`（48B）的链会被判污染，历史封印失效。`tests/test_seal.c` 里保留了 cane 那份 `compute_hash` 的照抄版作参考实现，用同一组输入两条路径各算一遍、`memcmp` 比对——这条用例挂了就说明"上升改变了链"。

**为什么暂不挂 `[targets]`**：
- cane 侧可无损切（布局不变，只改调用点：`cv_emit` → `aicu_seal_advance`）；
- tomato 侧**不能无损切**：它现在按 `offsetof(aicu_evt_record_t, hash)` 把结构体裸切片丢进哈希，字节流含编译器 padding，换编译器/换平台就会变。切到内核等于换字节流，已封印的 NVS 历史会被判断链。

所以 `seal/` 先用 `[files]` 摘要锁住母版，等消费方切换方案定下来再加 `[targets]`。

**`impl/inc/aicu_seal_common.h` 没有单独建**：统一接口就在 `seal/aicu_seal.h` 一个头里（`aicu_seal_anchor_t` + `aicu_seal_backend_t` + 内核函数）。多一层转发头只会让 vendored 路径更难追。

**编译入口两套并存**：`tests/build.ps1`（本机 Windows 无 make）与根 `Makefile`（Linux / CI，等价 flags）。两者跑的是同一批用例与同一组 `-I`。

## 7. `bus/` 为什么不含线路编码

`specs/aicu_bus_protocol.h` 与 `doc/bus-protocol.md` 约束的是**语义**——三张表、事件字段集合 `{event, source, intensity, device_ts, sealed, hash}`、`GET /api/aicu/events?since=`。**它们没有一行定义字节怎么排**。而两个消费方的编码是两种风险模型：

| | tomato | cane |
|---|---|---|
| 编码 | HTTP + JSON（手解析 body） | 二进制帧 `'C''V'` + seq 2B + len 2B + payload + HMAC-SHA256 32B + CRC32，小端 |
| 场景 | 家用局域网，无对手 | 载具安全边界，有 MAC 校验 / 防重放 / MAC 降级防护 / S0–S4 会话状态机 |

把两者合成"统一协议"等于给 `specs/` 加编码定义（走修宪），且必然要么把 MAC/重放降级成可选开关，要么把 JSON 解析塞进载具固件。所以 `bus/` 只放三件与编码无关的东西：

| 函数 | 替代的重复 | 说明 |
|---|---|---|
| `aicu_bus_hex` / `aicu_bus_unhex` | 两边都在手写 `for + snprintf("%02x")` | 32B 哈希 → 64 字符，可往返 |
| `aicu_bus_cmd_token` / `aicu_bus_cmd_name` | tomato 里 5 条 `strstr` 分支 | **精确全等**匹配，只接受已切好的单 token |
| `aicu_bus_evt_to_json` | tomato `_serializeEvent` | 键顺序由 `bus-protocol.md` 固定，与旧实现逐字节一致 |

**为什么 token 必须精确全等**：tomato 旧 `_parseCmd` 里 `strstr(body,"ARM")` 排在 `strstr(body,"DISARM")` 之前，而 `"DISARM"` 含子串 `"ARM"`，于是 **DISARM 会被解析成 ARM——停用物理反射变成启用**。这是真实缺陷，2026-12-15 已在 tomato 侧修：改为 `_hasToken()` 做 token 边界检查（命中处前后不得紧邻 `[A-Za-z0-9_]`），数字形式 `"cmd":N` 优先解析，`DISARM` 走自己的分支；`sim/tests/test_api.cpp` 加了字符串形式回归用例（`{"cmd":"DISARM"}` → armed 必须为 false），修复前 FAIL、修复后 PASS，45→47 PASS。上升版 `aicu_bus_cmd_token` 仍是更彻底的形态：调用方先切出 token 再全等比较，`tests/test_bus_handler.c` 保留了同名回归用例。

**不做什么**：帧格式、JSON 解析器、MAC、状态机、transport 泵的协议部分——这些永久留在 `aicu-app-cane/fw/src/dock_link.*` 与 `aicu-app-tomato/.../HttpEventsApi.*`。

## 8. `transport/` 只上升形状，不上升帧解析

`aicu_port_t { ctx, send, recv }` 是"一串字节进、一串字节出"，USB-CDC / BLE / socket 各自实现一次，与协议无关。`aicu_port_write_all` 补的是真实链路的常态：非阻塞 `send` 会部分写，所以必须循环写满，并且**遇到返回 0 要按失败处理**，否则死循环。

泵不能上升。cane 的 `cv_dock_pump_t` 绑着 `cv_dock_parser_t`——`'C''V'` magic + seq 2B + len 2B + payload + 可选 HMAC-SHA256 32B + CRC32 4B，配 S0–S4 会话状态机、防重放、MAC 降级防护。这是载具链路的安全边界，不是公共层。

**cane 的 `sim/port_mem.c` 暂不切过来**：它的缓冲大小绑 `CV_DOCK_MAX_FRAME`（cane 域常量）；而且目前只有 cane 一个字节流消费方（tomato 走 HTTP+JSON，没有字节流层）。按 `impl/` 的上升门槛（两个以上 app 真实消费）它还不该被替换——切了没有收益，只多一层间接。第二个字节流消费方出现时再动。


