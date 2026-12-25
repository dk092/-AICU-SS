# 09 · aicu-ref/cane-demo（导盲车场景流通原型）专属说明

> 实测：121 文件 / 3 md / 13 KB（`js/` 72 文件 1.7 MB、`tools/` 24 文件 253 KB、`css/` 17、`_shots/` 3）· master `b2682c0`（2026-12-17）· **没有 LICENSE 文件** · 工作区干净

## 1. 定位（一句话）

**动线可视化**：让开发者不跑真机就能看到三层截断在载具域「哪一段断了」。双击 `index.html` 即可运行（零 npm、零构建、`file://` 直开）。

它明确**不产生任何安全结论**：不模拟真实传感器读数、不实现密码学原语、阈值待真机 bench。这是全组织把「原型的免责边界」写得最直白的一处。

## 2. 结构：单一顺序源 + 三层自检

| 关键约定 | 内容 |
|---|---|
| 唯一顺序来源 | `js/manifest.js`（`CANE_DEMO_ORDER` / `CANE_DEMO_MANIFEST`）——浏览器 `loader.js` 与 Node smoke **都从它派生**；新增 / 删除脚本只改清单 |
| 顺序分层 | constants → data → core → art → view → main |
| file:// 兼容 | 清单是经典 `<script>`（非 fetch / JSON / ES module）；`createElement('script')` + `onload` 链式串行 |
| 自检 | `node tools/run_all.js` = 18 个 smoke + `check-views.js`（静态校验）+ `headless-dom.js`（真 Edge headless 回归），任一失败退出码 1 |
| 静态一致性 | `data-view` ↔ 视图模块 ↔ manifest 登记三方对拍 |

**实测记录（2026-12-17，file:// 直开）**：业务脚本注入 **70/70**（与 manifest 零缺零多）；顶栏入口 **13**；卡牌墙 **45 张**（8 主动线 + 37 场景）；`#app-note` 空；未捕获错误 0。

## 3. 目录

```
index.html        只引入 manifest.js + loader.js
css/              17 个视图私有样式
js/  manifest.js / loader.js / main.js / constants / core / view(18) / art / data
tools/ run_all.js / run_all.cmd / check-views.js / headless-dom.js / lib/manifest.js / 18 smoke / gen-data.js
_shots/           3 张 echo 截图
```

## 4. 规约链——**这里有 3 处断链，是本轮最确定的修复项**

README「规约链」表三条来源全部指向 `aicu-app-cane-docs/`：

| README 写的 | 实测 |
|---|---|
| `aicu-app-cane-docs/doc/_reference/game-design/` | 该仓 2026-12-15 已并入 `aicu-app-cane`；且 `aicu-app-cane/doc/_reference/game-design/` **不存在** |
| `aicu-app-cane-docs/scenarios/data/` | 现址 `aicu-app-cane/doc/scenarios/data/` |
| `aicu-app-cane-docs/scenarios/data/prototype-js/` | 现址 `aicu-app-cane/doc/scenarios/data/prototype-js/`（本仓 `js/data/` 是它的下游镜像） |

**判据**：这个仓的全部数据都来自 cane 仓 `scenarios/data/` 的 CSV/JS。路径一旦失效，本仓的「数据从哪来」就断了——而它自己只有 3 个 md，没有第二处记录。

## 5. 三层截断定位（自述）

- 🔵 物理层：原型里的「传感器数据」都是模拟的，不对应真实硬件；
- 🟠 判决层：场景分级、保底降级、阈值判决 → 可视化判决层行为；
- 🟣 认知层：AI 日志聚合、对账 → 动线可视化的重点。

## 6. 反向建库触发（值得保留的机制）

> 原型里引入了新的动线分析方法、新的分级判据 → 触发知识反向建库（主仓 `knowledge/`）。

这条把「原型 → 知识」的回流写成了规则，是本仓与主仓之间唯一的语义通道。

## 7. 问题与缺口

1. **断链 3 处**（见 §4），改路径即可，但必须先确认 `game-design/` 到底搬到哪去了（本次在 `aicu-app-cane/doc/` 下未见该目录，可能已随 `docs/` 合并丢失或改名）。
2. **无 `LICENSE`**：仓内无许可文件，而组织其余仓统一 Apache-2.0；原型含大量数据镜像，缺许可等于默认保留全部权利。
3. **只有 3 个 md**：README 之外没有任何设计说明，「18 个视图各自管什么」只存在于代码里。
4. `js/data/` 与 cane 仓 `scenarios/data/prototype-js/` 是**镜像的镜像**，没有校验和机制；`gen-data.js` 存在但未接入自检（自述「不参与自检」）。
