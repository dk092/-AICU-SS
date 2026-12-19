# 为什么 cane-fw 选纯 C 函数指针而不是 C++ 虚函数做跨平台抽象

**学科**：嵌入式系统工程 / 跨平台抽象
**仓库/模块**：`CF-cane-fw` / `SEAL`（见证封印内核的跨平台后端抽象）
**项目锚点**：`fw/src/aicu_seal.h:aicu_seal_backend_t`、`fw/src/aicu_seal_file.c`、`fw/Makefile:OBJS`、`fw/.vendor/impl.lock`
**先修**：`FW-VENDOR01-母版抄本与漂移门禁`、`FW-HANDLER01-纯函数handler模式`
**建议课时**：25 分钟

---

## 0. 你将学到

- 能解释 tomato-fw（C++ 虚函数）和 cane-fw（C 函数指针）两条跨平台抽象路径的本质差异
- 能看懂 `aicu_seal_backend_t` 结构体里每个字段的设计意图
- 能定位 vendor lock 机制如何防止子仓副本漂移
- 能说清为什么 STM32F103 选纯 C 不是口味问题而是硬约束

---

## 1. 先建立直觉

### 生活类比

想象你要给一个保温桶配盖子。有两种方案：

- **C++ 虚函数 = 规格化的盖子接口**：你买的是"某品牌保温桶专用盖子"，盖子厂家必须先继承桶厂家的 `ILid` 基类。好处是桶厂家定义好接口就一劳永逸；坏处是你不能随便换别家牌子的盖子——人家可能没继承这个基类。而且如果桶厂家倒闭了，`ILid` 这个类定义本身可能就消失了。

- **C 函数指针 = 三条标准尺寸的密封圈**：桶上只有三个孔（load、save、close），你只要给我三根能塞进这三个孔的杆就行，杆的材质随便（塑料、橡胶、金属都行）。好处是随便谁都能做适配；坏处是少了编译期类型检查——你拿错了杆的直径，编译不报错但运行会漏水。

cane-fw 选了后者，因为它的"保温桶"是 STM32F103 微控制器——这个桶**根本没装 C++ 工厂**（零 C++ 运行时）。

### 如果选错会犯什么错

如果 cane-fw 硬上 C++ 虚函数：

1. 编译期就会失败——STM32F103 的 ARM GCC 工具链默认关闭 C++ 异常和 RTTI，但虚函数表本身仍需要 `-fno-exceptions -fno-rtti` 编译选项。问题不在虚函数表本身有多贵（几十字节），而在于整个嵌入式工具链配置要改。
2. 即使编译过了，C++ 引入的 name mangling 会让链接器更复杂，ROM 占用增加。
3. 最要命的是：tomato-fw 用 C++ 是因为它跑在 ESP32-C6（有完整 Arduino C++ 环境），cane-fw 将来既要跑 ESP32 又要跑更轻量的 MCU，选了 C++ 就是自绑一条腿。

---

## 2. 核心概念

### 概念 1：函数指针表（vtable 的 C 版本）

C++ 的虚函数表是编译器自动生成的 `void**` 数组，每个虚函数对应一个槽位。C 手动写就是把这个数组当作一个普通结构体的成员。

```c
typedef struct aicu_seal_backend_s {
    int  (*load)(void *ctx, aicu_seal_anchor_t *anc);     // 槽位 0
    int  (*save)(void *ctx, const aicu_seal_anchor_t *anc); // 槽位 1
    void (*close)(void *ctx);                              // 槽位 2
    void *ctx;                                             // 共享状态
} aicu_seal_backend_t;
```

调用点 `backend->load(backend->ctx, &anchor)` 等价于 C++ 版的 `backend->load(&anchor)`（ctx 自动传 `this`）。

**数量级**：结构体大小 24 字节（64 位）/ 12 字节（32 位嵌入式）。一个实例的开销可以忽略。

### 概念 2：ctx（上下文指针）= C 版的 this 指针

`void *ctx` 是整个设计的关键。它让每个不同的后端实现可以存**各自私有的状态**，而不污染接口定义。

| 后端 | ctx 存什么 | load/save 怎么用 |
|---|---|---|
| 文件桩（sim/ 和 demo）| `FILE*`（打开的文件句柄）| fread / fwrite 到这个 FILE* |
| ESP32 NVS（将来上真机）| `nvs_handle_t` + key 字符串 | nvs_get_blob / nvs_set_blob |
| FRAM（将来）| I2C 地址 + 偏移 | fram_read / fram_write |

**常见误解**：有人以为 `ctx` 是某种复杂的多态容器——不是，它就是一个裸指针，指向任何实现自己想存的东西。这就是 C 的哲学：给你绳子，自己绑东西。

### 概念 3：Vendor lock 机制

子仓不能直接 `#include` 主仓 impl/ 的源码（跨仓零依赖硬约束），所以用"抄本 + 锁哈希"的方式保证漂移门禁。

```
格式：<子仓路径>|<主仓 impl/ 路径>|<sha256>
示例：
src/aicu_seal.h|seal/aicu_seal.h|a6e6eee4...
src/aicu_seal_file.c|seal/storage_file.c|fd3808e4...
```

脚本 `vendor_impl.ps1 -Command sync` 每次同步时会：
1. 读 impl.lock 每行
2. 从主仓 impl/ 源文件复制到子仓路径
3. 对源文件算 sha256，写入 impl.lock

**常见误解**：impl.lock 不是"检查点"，它是**单向同步的输入描述**。直接改子仓里的副本 = 下次 sync 会被覆盖。

---

## 3. 关键公式 / 协议帧 / 判据

### 判据：C vs C++ 抽象选型决策树

```
项目是否要求 STM32 / 裸机 C 编译器？
├── 是 → 纯 C 函数指针（唯一选择）
└── 否（有完整 C++ 运行时）
    ├── 后端数量 ≥ 3 且接口会经常改 → C++ 虚函数（编译期类型检查有价值）
    └── 后端数量 ≤ 2 且接口稳定 → C 函数指针（减少依赖）
```

### 算例：两种抽象的代码开销对比（实际项目数据）

**tomato-fw C++ 版三个后端**：

```cpp
class IEventStorage { virtual EventRecord* load(...); virtual bool save(...); };
class IConfigStorage { virtual Config* load(); virtual bool save(); };
class ITimeProvider { virtual uint64_t now_ms(); };

// 一个实例：3 个 vtable × 4 字节/函数 × 平均 3 虚函数 ≈ 36 字节 vtable
// 加上 3 个对象实例 ≈ 150 字节 total
```

**cane-fw C 版一个后端**：

```c
typedef struct aicu_seal_backend_s {
    int (*load)(void*, aicu_seal_anchor_t*);
    int (*save)(void*, const aicu_seal_anchor_t*);
    void (*close)(void*);
    void *ctx;
} aicu_seal_backend_t;

// 一个实例：函数指针表 12 字节（32 位）+ ctx 指向外部
// ≈ 12 字节 total
```

差一个数量级的开销，在 RAM 紧张的嵌入式场景不可忽略。

---

## 4. 项目里怎么用（锚点逐条）

### 锚点 1：`fw/src/aicu_seal.h` — 后端契约定义

| 位置 | 符号 | 对应概念 | 为什么这么设计 |
|---|---|---|---|
| `aicu_seal.h:61-66` | `aicu_seal_backend_t` | 概念 1（函数指针表） | 3 个槽位（load/save/close）+ ctx。close 是可选的，可为 NULL |
| `aicu_seal.h:106-109` | `aicu_seal_advance()` | 概念 2（ctx 传递） | 调用点 `bk->load(bk->ctx, ...)` — ctx 随 backend 传入 advance |
| `aicu_seal.h:129` | `aicu_seal_file_open()` | 文件后端工厂 | 返回一个初始化好的 backend 实例，ctx 指向 FILE* |

### 锚点 2：`fw/src/aicu_seal_file.c` — 文件后端实现

这个文件就是概念 2 里 ctx 实际用法的真实例子：

```c
// 工厂：打开文件，把 FILE* 塞进 ctx
aicu_seal_backend_t aicu_seal_file_open(const char *path) {
    FILE *f = fopen(path, "rb+");
    // ... 创世逻辑 ...
    aicu_seal_backend_t bk;
    bk.load  = _file_load;    // 函数指针赋值
    bk.save  = _file_save;
    bk.close = _file_close;
    bk.ctx   = f;             // ctx = FILE*
    return bk;
}
```

改动它会破坏什么：如果 `_file_load` 的 ctx 类型转换写错了（比如把 FILE* 当成 int 用），编译不报错但运行时会 segfault。这就是 C 函数指针的代价——**编译器不会帮你检查类型**。

### 锚点 3：`fw/Makefile:OBJS` — 编译链

```
OBJS = src/sha256.o src/aicu_seal.o src/aicu_seal_file.o src/envelope.o ...
```

注意 `aicu_seal.o` 和 `aicu_seal_file.o` 在 `envelope.o` 之前——因为 envelope.h 已经 `#include "aicu_seal.h"`，并且 envelope.c 里大量调用 `aicu_seal_*` 函数。这是 vendor 过来的依赖链。

改动 OBJS 会破坏什么：如果你加了一个新的后端文件但忘加进 OBJS，link 阶段会报 undefined symbol。C 编译链比 C++ 简单，但也更显式。

### 锚点 4：`fw/.vendor/impl.lock` — Vendor lock

```
src/aicu_seal.h|seal/aicu_seal.h|a6e6eee41f3c8953d4e07e588a0e712c36c3d94173feacd38010dd9e853ddcc6
```

**怎么查这个文件**：`cat .vendor/impl.lock`，每行三列用 `|` 分隔。

**怎么用 vendor 脚本同步**（如果将来主仓 impl/seal 改了）：在主仓根目录执行 `scripts/vendor_impl.ps1 -Command sync`。

---

## 5. 常见误区

- **误以为**：函数指针是"比虚函数更底层"的原始方案 → **实际上**：它是**同一抽象模式在不同语言中的写法**。C++ 虚函数表在本质上就是编译器帮你自动管理的函数指针表。选择哪条路径不取决于"高级 vs 低级"，而取决于目标平台是否有完整的 C++ 运行时。

- **误以为**：C 函数指针容易出错，应该统一用 C++ → **实际上**：STM32F103、MSP430、PIC 等常见 8/16 位 MCU 要么没有 C++ 编译器，要么即使有也会让 ROM 暴涨 30-50%。这不是口味问题，是硬件预算问题。

- **误以为**：vendor lock 就是个 README 里写一下就好 → **实际上**：它是**可执行的门禁**。脚本可以校验 sha256 看子仓副本和主仓 impl/ 源文件是否一致。如果有人绕过脚本直接改副本，下次跑 sync 会被覆盖回去。

- **误以为**：`ctx` 必须是复杂结构体 → **实际上**：它可以是 FILE*、nvs_handle_t、甚至 NULL（无状态后端）。 cane-fw 的文件后端就把 FILE* 直接塞进 ctx，零额外包装。

---

## 6. 自测题

### 概念题

**Q1**：tomato-fw 有 3 个虚函数后端（IEventStorage/IConfigStorage/ITimeProvider），cane-fw 只有 1 个函数指针后端。为什么 cane-fw 不需要像 tomato 一样拆多个后端？

**Q2**：`aicu_seal_backend_t.close` 函数指针为什么可以为 NULL？如果调用方忘了检查就直接调用会怎样？

### 计算题

**Q3**：假设一个后端结构体有 4 个函数指针槽位 + 1 个 ctx（64 位平台）。这个结构体本身占多少字节？加上实例化一个文件后端的开销（ctx 是 FILE*，不是动态分配），总 RAM 开销是多少？

**Q4**：vendor impl.lock 里某行的 sha256 是 `a6e6eee4...`。如果有人把子仓里的 aicu_seal.h 改了一行注释但没动主仓 impl/seal/aicu_seal.h，下次跑 vendor sync 后会发生什么？

### 定位题

**Q5**：在 `fw/src/aicu_seal_file.c` 里找到 `_file_load` 函数。解释它的 `ctx` 参数在函数体内被转换成了什么类型，以及为什么这个类型转换在 C++ 里可以用虚函数自动保证类型安全。

### 参考答案

**Q1 思路**：回到 cross-platform-lite.md 的现状审计。cane-fw 的 dock_settings、vehicle_supervision、fsm 全是内存结构体，只有 envelope 有文件持久化耦合。所以只抽一个后端。tomato-fw 因为三个模块（事件存储、配置、时间）都跨平台，所以要三个后端。

**Q1 结论**：cane-fw 设计时就最大化避免了平台耦合，只剩 envelope 一个文件 IO 点需要抽象。后端数量 = 需要跨平台的耦合点数量，不是越多越"现代"。

**Q2 思路**：看 aicu_seal.h:129 的文件后端，close 实际就是 fclose。但如果某个后端（比如从 NVS 读数据但不需要关闭），close 可以为 NULL。

**Q2 结论**：设计上允许 close=NULL 是为了支持无状态后端。调用方必须先判空再调——这是 C 的责任（不像 C++ 可以设为空实现）。如果忘了判空直接调 NULL 函数指针，会 segfault。

**Q3 思路**：64 位平台上函数指针 8 字节 × 4 + ctx 8 字节 = 40 字节。FILE* 本身也是指针（8 字节），所以总开销 ≈ 40 + 8 = 48 字节。

**Q3 结论**：后端结构体 40 字节 + ctx 指向的 FILE* 8 字节 ≈ 48 字节（不包括打开文件本身的 OS 资源开销，那不算应用层 RAM）。

**Q4 思路**：vendor 脚本会从主仓 impl/seal/aicu_seal.h 复制到子仓 src/aicu_seal.h，覆盖所有内容。然后对复制过来的文件算新 sha256。

**Q4 结论**：手动改子仓副本会被**完全覆盖**，impl.lock 里的 sha256 也会被更新为主仓源文件的 sha256。子仓改动零残留。这就是 vendor lock 的"强制回滚"效果。

**Q5 思路**：用 `FILE *f = (FILE*)ctx` 把 void* 强转回 FILE*。在 C++ 里，如果 ctx 用模板或基类指针，编译器会在编译期保证类型正确；如果错了直接编译报错。

**Q5 结论**：`(FILE*)ctx` 是裸类型转换，编译器不检查。在 C++ 里如果用 `template<typename T>` 或 `std::any` + `std::any_cast`，类型错了会在编译期或抛异常时被捕获。这就是 C 函数指针换来了平台兼容性，但丢掉了类型安全。

---

## 7. 延伸阅读

- **仓内文档**：`fw/doc/cross-platform-lite.md`（本教案的原始设计依据，已并入 `doc/🟠-decision/29-seal跨平台抽象规约.md`）
- **已有知识**：`FW-VENDOR01-母版抄本与漂移门禁.md`（vendor 同步机制详解）、`FW-HANDLER01-纯函数handler模式.md`（函数指针在其他场景的用法）
- **经典教材**：《C 专家编程》第 7 章（函数指针）、《嵌入式系统设计》（选型决策框架）
