# AICU-SS 构建约定与提交前冒烟矩阵

> 版本：v1.2（2026-10-17 基于 S2-S8 七轮验收的 18 个 bug 固化；2026-10-18 更新：冒烟矩阵口径 5/5 + 189/189、CI 增加 win-cross job、新增扩展回归节、新增 tag 语义节）

## 一、P0 提交前硬门禁：四命令冒烟矩阵

**任何 push 前必须全绿，任何一条红即禁止推送。** 这不是建议——是机制。

| # | 命令 | 预期 | 拦截的 bug 类型 |
|---|------|------|-----------------|
| ① | `cd tools/ss-sim && make clean && make all && ./cert-suite --impl ./libss-sim.so` | **5/5 AICU-Ready**（v0.5 判据体系，2026-10-18 B 批修宪案落地后口径；旧 4/4 = v0.2 口径，含 T5d legacy 回归） | 符号双定义、目标重名、HAL 实现契约破、dt/tau 参数失真、HAL 实现缺版本守卫 |
| ② | `cd tools/ss-sim && make test` | **189/189 通过**（v0.5 机制三件套 + test_v05.c 31 断言并入后口径，2026-10-18） | 新功能零测试、include 漏/重、宏冲突、typedef 冲突 |
| ③ | `cd firmware/ss-balance-v1 && make clean && make lib cert` | **5/5 AICU-Ready**（同 ① 口径） | 固件 HAL 改动破兼容、unit_current 标度错、tau≤0 NaN、双实现数学漂移 |
| ④ | `cd firmware/ss-balance-v1 && make uno` | **✅ S8 uno demo PASS** | .ino 进 PC 构建方式错、LED/判决链缺、shim 不生效 |

### 落地方式

- **Gitee CI**（push 自动触发）：`.gitee/workflows/ci.yml`
  - `smoke` job：Ubuntu 跑上表四命令（①–④）
  - `win-cross` job（2026-10-18 C10 教训固化）：Ubuntu + mingw-w64 交叉编译器验证 Windows 构建路径——态① 无宏必须失败（`__imp_*` 陷阱回归防线）/ 态② `-DAIC_STATIC` 必须通过（零 `__imp_`）/ 态③ `-DAIC_BUILD_DLL` DLL 兼容 / Windows 静态目标全量（uno / sim / run_tests / cert-suite 消费者态）。详见 C10 修宪案 §3.2
- **本地 pre-push hook**（手动安装一次）：
  ```bash
  chmod +x scripts/pre-push.sh
  ln -sf ../../scripts/pre-push.sh .git/hooks/pre-push
  ```
- **临时绕过**：`git push --force`（仅限 hook 首次安装还没跑过时，**不要滥用**）

### 扩展回归（非 P0 门禁，改动涉及面触发时必跑）

| 场景 | 命令 / 动作 |
|---|---|
| 改动 `specs/aicu_export.h` 或任何 Windows 构建路径 | 跑 `win-cross` job 等价命令序列（本地需 `apt install gcc-mingw-w64-x86-64`；命令序列见 `.gitee/workflows/ci.yml` 原样复制） |
| 改动 cert 判据数值/协议 | 双路径（ss-sim + firmware）各跑一遍完整 cert 输出，逐项对拍 |

---

## 二、构建约定（隐性约定机械化，违反就是 bug）

### 约定 1：单 TU 技巧（ss_net.c）

`ss_net.c` 通过内部 `#include "ss_neuron.c" + #include "ss_synapse.c"` 访问 static 多实例接口。

**硬性规则**：
- 一个二进制里，HAL 实现（`ss_neuron.c` / `ss_synapse.c`）**只能经 ss_net.c 一条路径进入**
- `Makefile sim` / `CMake ss-sim-app` / `tests/run_tests.c` **禁止显式编 ss_neuron.c / ss_synapse.c**
- 被 include 的 .c 文件已有 `SS_NEURON_C` / `SS_SYNAPSE_C` include guard 兜底，重复 include 无害化

### 约定 2：动态库 vs 主程序的 HAL 分离

| 目标 | 编进 ss_neuron.c / ss_synapse.c？ | 编进 ss_net.c？ |
|------|------|------|
| `libss-sim.so`（SHARED） | ✅ 是 | ❌ 否（ss_net.c 是网络引擎，非宪法 HAL） |
| `ss-sim`（主程序） | 间接（通过 ss_net.c） | ✅ 是 |
| `run_tests`（单测） | 间接（通过 ss_net.c） | ✅ 是 |
| `libss-ref.so`（固件 SHARED） | ✅ neuron_lif.c + synapse_mock.c | ❌ 否 |

### 约定 3：Arduino sketch 进 PC 构建

`.ino` 只能经 `#include` 进带 `arduino_shim.h` 的翻译单元（`setup/loop` 宏重命名为 `aicu_setup/aicu_loop`）。**永远不要作为独立源文件传给 cc**——gcc 不识别 `.ino` 扩展名。

### 约定 4：新参数必须写标度锚定

新参数（如 `unit_current`、`threshold`、`tau`）必须在 `FORMAT.md` / 头注释里写明：
- 与哪个既有参数同量纲
- 推荐值
- 取值过小的后果（如 unit_current 太小 → fan-in 电流弱 2 个数量级，后神经元永不 spike）

### 约定 5：新增可执行路径 = 新增冒烟命令

新 `--mode`、新 Makefile 目标、新 demo——**先跑通再提交**，禁止"写了没跑"。

### 约定 6：修改测试判据 = 必须附独立复算

禁止"让测试迁就实现"。任何 T 项的判据调整必须附独立数值复算（手算或独立脚本）。

---

## 三、提交前 checklist（commit message 必须附实际输出片段）

```
[ ] 四命令冒烟矩阵全绿（①②③④ 实际输出贴进 commit message）
[ ] specs/ 宪法头只改了 dt（已向后兼容 ≤0 回落）
[ ] unit_current 新值锚定到 FORMAT.md
[ ] 新增功能路径有冒烟测试覆盖
[ ] git status 干净（无临时 debug 输出 / .obj / .so / .o）
```

## 四、已知盲区（P1 待补）

| 盲区 | 现状 | 待补 |
|------|------|------|
| net_load.c JSON 解析器 | 独立 TU 才安全（typedef 冲突） | 独立链接冒烟测试 |
| raster CSV 输出 | 无内容断言（off-by-one 历史） | 行数 == spike 总数 + 首行时间戳断言 |
| ss_net_run 标度敏感性 | test_network.c 只覆盖当前标度 | 不同 unit_current/tau 发放计数回归 |

## 五、tag 语义（版本真相源，2026-10-18 立）

两类 tag 并存，勿混淆——**宪法版本以 annotated tag `v0.x` 为准，阶段 tag `vX.Y.Z` 只是里程碑快照，不代表宪法版本**：

| tag | 语义 | 实例 |
|-----|------|------|
| `v0.x`（annotated） | **宪法版本**（specs/ 四件套 + cert 判据体系口径） | `v0.5` = 停止机制三选一 + v_rest + 比例式阈值 + 版本守卫 + 网络契约（2026-10-18，B 批修宪案落地） |
| `vX.Y.Z`（轻量） | **阶段/流程里程碑**（某轮验收、某次 CI 固化），与宪法版本号无意涵对应 | `v0.5.0` = S6 mismatch 双路径验收；`v0.5.1` = S7 多神经元验收；`v0.6.0` = pre-push 冒烟矩阵 + 构建约定机制化；`v0.6.1` = v0.5 阈值架构反向审计 |

**纪律**：升宪法版本必须走修宪案 + 用户终审 + 新 annotated tag；阶段 tag 随手打、不写进口径文档。引用"当前宪法版本"时只认 `v0.x`。
