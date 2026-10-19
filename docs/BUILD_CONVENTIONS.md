# AICU-SS 构建约定与提交前冒烟矩阵

> 版本：v1.7（2026-10-19：方向 A 升 specs（v0.9 见证内核记录层）；tag 语义表补 v0.9；v1.6：2026-10-19：冒烟矩阵口径 7/7 AICU-Ready（v0.8 T7 计入修宪案）；tag 语义表补 v0.8；v1.5：2026-10-19：冒烟矩阵口径 6/6 AICU-Ready（v0.7 T6 计入修宪案）；tag 语义表补 v0.7；v1.4：2026-10-18 深夜：冒烟矩阵口径 310/310（睡眠分期最小原型 80 断言并入）、扩展回归增 ss_sleep 行；v1.3：2026-10-18 晚：冒烟矩阵口径 230/230、约定 2 表格补网络引擎两行、扩展回归增固件网络层对拍项、win-cross DLL 导出检查改查导出表的教训固化；v1.2：2026-10-17 基于 S2-S8 七轮验收的 18 个 bug 固化；2026-10-18 更新：冒烟矩阵口径 5/5 + 189/189、CI 增加 win-cross job、新增扩展回归节、新增 tag 语义节）

## 一、P0 提交前硬门禁：四命令冒烟矩阵

**任何 push 前必须全绿，任何一条红即禁止推送。** 这不是建议——是机制。

| # | 命令 | 预期 | 拦截的 bug 类型 |
|---|------|------|-----------------|
| ① | `cd tools/ss-sim && make clean && make all && ./cert-suite --impl ./libss-sim.so` | **7/7 AICU-Ready**（v0.8 判据体系，2026-10-19 T7 计入修宪案落地：T1–T4 + T5d + T6 + T7；旧 6/6 = v0.7 口径含 T6 计入；T7 由候选升格） | 符号双定义、目标重名、HAL 实现契约破、dt/tau 参数失真、HAL 实现缺版本守卫 |
| ② | `cd tools/ss-sim && make test` | **310/310 通过**（v0.5 机制三件套 + test_v05.c 31 断言 + C6 扩展分级裁定六例 + 睡眠分期最小原型 80 断言，2026-10-18 深夜口径） | 新功能零测试、include 漏/重、宏冲突、typedef 冲突 |
| ③ | `cd firmware/ss-balance-v1 && make clean && make lib cert` | **7/7 AICU-Ready**（同 ① 口径） | 固件 HAL 改动破兼容、unit_current 标度错、tau≤0 NaN、双实现数学漂移 |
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
| 改动 firmware 网络层（net_engine.c/h）或 ss-sim 网络层（ss_net.c/h） | `cd firmware/ss-balance-v1 && make net`（45/45 语义断言 + T7 四场景数字对拍 416/1038、83/200、0、83/200）+ firmware cert T7 四判据 + ss-sim cert T7 四判据，三方数字逐位一致 |
| 改动睡眠分期原型（ss_sleep.c/h）或 SS_SLEEP_* 权重/rate_gain/脉冲参数 | `cd tools/ss-sim && make test`（separability + 端到端 6/6 + 3 种子 + 零特征 + 可复现，共 80 断言）+ `./ss-sim --sleep-staging`（退出码 0 = 全部标注 epoch 判对；判定边际 ≥1.5× 次高） |

---

## 二、构建约定（隐性约定机械化，违反就是 bug）

### 约定 1：单 TU 技巧（ss_net.c）

`ss_net.c` 通过内部 `#include "ss_neuron.c" + #include "ss_synapse.c"` 访问 static 多实例接口。

**硬性规则**：
- 一个二进制里，HAL 实现（`ss_neuron.c` / `ss_synapse.c`）**只能经 ss_net.c 一条路径进入**
- `Makefile sim` / `CMake ss-sim-app` / `tests/run_tests.c` **禁止显式编 ss_neuron.c / ss_synapse.c**
- 被 include 的 .c 文件已有 `SS_NEURON_C` / `SS_SYNAPSE_C` include guard 兜底，重复 include 无害化

### 约定 2：动态库 vs 主程序的 HAL 分离

| 目标 | 编进 HAL 实现？ | 编进网络引擎？ |
|------|------|------|
| `libss-sim.so`（SHARED） | ✅ 是（ss_neuron.c + ss_synapse.c） | ✅ 是（ss_net.c——缺口 B 导出重构后随 .so 导出 `aic_net_*` 契约符号 + 2 个诊断读回，使 cert T7 可 dlsym 实测） |
| `ss-sim`（主程序） | 间接（并列编译） | ✅ 是 |
| `run_tests`（单测） | 间接（并列编译） | ✅ 是 |
| `libss-ref.so/dll`（固件 SHARED） | ✅ 是（neuron_lif.c + synapse_mock.c + mismatch.c） | ✅ 是（net_engine.c——2026-10-18 晚固件网络层轮新增：`aic_net_*` 第二实现，与 libss-sim 同符号集，cert T7 双路径对拍） |
| `uno` / `uno-test`（PC demo） | ✅ 是 | ❌ 否（.ino 硬件 demo 路径不编网络层，回归面最小化） |
| `net_demo`（固件网络层对拍） | ✅ 是（静态链接） | ✅ 是（net_demo.c + net_engine.c） |

> **导出表教训（2026-10-18 晚固化）**：Windows PE 只导出显式 `dllexport`（ELF 默认可见性无此问题）。诊断读回（`aic_net_read_spike`/`read_membrane`，非契约）曾缺 `AIC_EXPORT` → Windows DLL 导出表缺失 → cert T7-1 计数跳过、呈现**假 FAIL**（Linux 才真实测）。CI 的 `objdump -t`（符号表）检查恒真、查不出此缺口——**导出类检查必须查导出表**（`objdump -p` 的 [Ordinal/Name Pointer] Table，行尾为符号名；地址表行尾为 "Export RVA" 天然区分）。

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
| `v0.x`（annotated） | **宪法版本**（specs/ 四件套 + cert 判据体系口径） | `v0.5` = 停止机制三选一 + v_rest + 比例式阈值 + 版本守卫 + 网络契约（2026-10-18，B 批修宪案落地）；`v0.6` = C6 扩展修宪案实施（T7 四缺口闭合：外部输入通道 + `aic_net_*` 导出 + delay 语义 + 分级裁定）+ 缺口 B 导出重构（2026-10-18，tag 对象 `a4527d4` → commit `f91067c`；注意 `v0.6` 是宪法 tag，与下方阶段 tag `v0.6.0/0.6.1/0.6.2/0.6.3` 数值相邻但语义无关）；`v0.7` = T6 计入修宪案实施（T6 比例式免疫由候选升格为现行判定 → AICU-Ready 5/5→6/6，2026-10-19 用户终审签字；specs/ 四头文件不变，认证口径变更非契约变更；双实现 ss-sim + firmware 实跑 6/6 PASS、退出码 0）；`v0.8` = T7 计入修宪案实施（T7 fan-in 时间总和 + 分级裁定由候选升格为现行判定 → AICU-Ready 6/6→7/7，2026-10-19 用户授权「先 T7」后实施；specs/ 四头文件不变，认证口径变更非契约变更；双实现 ss-sim + firmware 实跑 7/7 PASS、退出码 0；背书含义：分级窗内求和 + 主源失效降级行为正确，非「100% 放行」）；`v0.9` = 方向 A 升 specs 实施（见证链「记录封套」由 doc 草案升 `specs/aicu_witness_record.h` 为正式规范域：固定头 + 判决核状态字段布局 + 算力归因 + 链式哈希布局 + 锚点；域中立，不改现有头文件、零回归；触发条件 bizflow T6 + cane T6 ≥两域对齐已满足，2026-10-19 用户免审批授权下实施） |
| `vX.Y.Z`（轻量） | **阶段/流程里程碑**（某轮验收、某次 CI 固化），与宪法版本号无意涵对应 | `v0.5.0` = S6 mismatch 双路径验收；`v0.5.1` = S7 多神经元验收；`v0.6.0` = pre-push 冒烟矩阵 + 构建约定机制化；`v0.6.1` = v0.5 阈值架构反向审计；`v0.6.2` = firmware 网络层第二实现落地（d8a6273）；`v0.6.3` = 睡眠分期最小原型落地（3860c83） |

**纪律**：升宪法版本必须走修宪案 + 用户终审 + 新 annotated tag；阶段 tag 随手打、不写进口径文档。引用"当前宪法版本"时只认 `v0.x`。
