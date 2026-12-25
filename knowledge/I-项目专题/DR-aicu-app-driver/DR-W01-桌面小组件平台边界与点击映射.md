# 桌面小组件（AppWidget）平台边界：预览、尺寸、缩放、刷新与点击映射

**学科**：Android 平台 / 桌面控件 / 端侧 UI 架构
**仓库/模块**：`aicu-app-driver` / `widget/`（Provider、RemoteViews、`res/layout/widget_*.xml`、`res/xml/widget_*.xml`）
**三层截断位置**：🟠→🟣 判决层→认知层（平台把"桌面可见什么、能点什么"封成一组受限接口，业务层只能在这组接口内编排）
**项目锚点**：`doc/🟠-decision/09-小组件待确认项与行业默认假设.md`、`10-桌面组件形态复盘-支付宝式卡片方向.md`、`11-信息模块分级与展示层映射方案.md`
**先修**：`H26-一份状态多个呈现.md`（同一帧 B 被多宿主渲染）、`H31-分级不是一个维度.md`
**建议课时**：20 分钟

---

## 0. 你将学到

- 桌面小组件在平台模型里是什么：Provider 经 `AppWidgetManager` 中介与宿主（启动器）通信，桌面实例不是一个普通 Java/Kotlin 对象，所有渲染走 `RemoteViews` 这个跨进程信息载体。
- 声明元数据里每个尺寸属性的真实含义：`minWidth/minHeight`、`targetCellWidth/Height`、`minResizeWidth/Height`、`maxResizeWidth/Height`、`resizeMode` 各管什么、新旧 API 怎么回退。
- 选择器预览怎么来：`previewLayout`（Android 12+，可缩放）与 `previewImage`（Android 11 及更早，静态截图），不配会退化成图标。
- 刷新的两条路：周期回调（`updatePeriodMillis`，**小于 30 分钟不被支持**）与事件驱动刷新（`updateAppWidget` / `notifyAppWidgetViewDataChanged`）；广播接收器有 10 秒 ANR 预算。
- 点击怎么落：`setOnClickPendingIntent` + `PendingIntent`（`getActivity` 拉 App / `getBroadcast` 走本地动作 / `getService` 调服务）；集合控件才用模板 + fill-in intent；区分 intent 要靠 `requestCode` 或 data URI，光改 extras 不算不同。
- 哪些事平台做不到：桌面内拖拽排序、直接操纵宿主视图、普通 `OnClickListener`、通用负一屏入口——这些边界直接决定本仓规约哪些能做、哪些必须进 App 配置。

## 1. 先建立直觉：小组件是"寄住在别人家里的一张卡片"

桌面启动器（宿主）不是你的 App。你不能在小组件里放一个随便的 View 树、不能挂普通点击监听、不能实时读写宿主界面。你能做的只有三件事：

1. 在 `res/xml/` 里声明这个卡片"想多大、长什么样预览、多久想更新一次"；
2. 用 `RemoteViews` 把要改的控件和改动打包，交给 `AppWidgetManager` 派发给宿主；
3. 给控件绑一个 `PendingIntent`，用户点下去后由系统按这条挂起意图拉起目标。

> 本仓架构铁律（05）：小组件是**输出口 + 极轻动作口**，不是第二套首页；数字与首页 A 同源，不自带第二套时薪/单量计算。这一节的平台边界正是这条铁律的外部依据。

## 2. 元数据逐项：尺寸、预览、缩放、配置

### 2.1 尺寸属性与新旧回退

| 属性 | 作用 | 平台事实 |
|---|---|---|
| `minWidth` / `minHeight` | 默认尺寸的 dp 值 | 与格子尺寸对不齐时，**向上取整到最近格子**；API 11 起即有 |
| `targetCellWidth` / `targetCellHeight` | 默认占几格（Android 12 / API 31+） | 宿主支持网格时**优先于** `minWidth/minHeight`；旧版与不支持网格的宿主忽略它，回退 dp 值。两套都配最稳 |
| `minResizeWidth` / `minResizeHeight` | 绝对最小尺寸 | 小于这个就不可读/不可用；大于 `minWidth` 或对应方向没开缩放时被忽略 |
| `maxResizeWidth` / `maxResizeHeight` | 推荐最大尺寸（API 31+） | 非格子倍数时向上取整；小于 `minWidth` 或未开对应方向缩放时被忽略 |
| `resizeMode` | 允许怎么缩放 | `horizontal` / `vertical` / `none`；两方向都可拉用 `horizontal|vertical`。用户长按卡片出现拉柄再拖 |

**映射到本仓**：信息卡不锁尺寸，拉伸只加支撑信息、不重排；按钮/决策卡保触控下限（48dp 基准，K3/K4 更大）。尺寸桶与最小可用宽度见 09 §2 与 README A3/C8，落码时按真机格子复核。

### 2.2 选择器预览

| 属性 | 版本 | 形态 |
|---|---|---|
| `previewLayout` | Android 12（API 31）+ | 可缩放的 XML 布局，按默认尺寸渲染；理想情况与正式布局同源静态映射 |
| `previewImage` | Android 11（API 30）及更早 | 静态截图 drawable，显示在组件选择器里 |

- **两者都配**做旧平台回退；只配新版属性，老机器选择器里就退化成应用图标。
- 现状：本仓 7 个元数据都**未配**预览（09 §3-7 已登记），落码时补 `previewLayout`，旧机回退用一张静态图。

### 2.3 配置活动与可重配

- `configure`：用户添加组件时启动的配置 `Activity`；Android 12+ 可声明 `widgetFeatures="reconfigurable|configuration_optional"`，允许事后重新配置。
- **映射到本仓**（10 Q3）：桌面组件与 App 首页卡片共用一套模块配置；**桌面内拖拽排序系统做不到**，配置/排序入口进 App，桌面内不做拖拽。
- `description`：API 31+ 选择器里展示的组件说明文案。

### 2.4 周期刷新为什么不够用

- `updatePeriodMillis` 控制框架多久回调一次 `onUpdate()`。**小于 30 分钟（1800000ms）的值框架不接受**；设 `0` 关闭周期更新。
- 官方建议周期更新尽量不超过一小时一次以省电；需要更细粒度时改用事件驱动刷新，而不是把周期改小。
- 周期更新只是兜底，不能承担"状态一变桌面就准"的要求；本仓动作后回刷全部已装组件走的是事件路径（见 §3.3）。

## 3. 点击与交互：挂起意图怎么落

### 3.1 非集合控件：直接绑挂起意图

`RemoteViews.setOnClickPendingIntent(viewId, pendingIntent)`：

- `PendingIntent.getActivity(...)`：拉起一个 Activity（信息类跳转、进主页）。
- `PendingIntent.getBroadcast(...)`：发一条本地广播，动作在自己的 Receiver 里处理（决策/按钮类卡上就地执行）。
- `PendingIntent.getService(...)`：拉起一个 Service。

### 3.2 集合控件：模板 + fill-in intent

列表/网格类集合（`ListView`/`StackView`/`GridView`）的单个条目不能各自绑挂起意图，而是：集合整体设 `setPendingIntentTemplate`，条目用 `setOnClickFillInIntent` 填自己的 extras；模板必须可变（`FLAG_MUTABLE`）。本仓卡片为非集合形态，直接用 `setOnClickPendingIntent` 即可。

### 3.3 事件驱动刷新

- 普通卡片：状态迁移、落账、建议变化后，调 `AppWidgetManager.updateAppWidget(appWidgetId, remoteViews)`（可按 id、按 id 数组、按 `ComponentName` 更新一类实例）。
- 集合控件：`notifyAppWidgetViewDataChanged()` 触发 `RemoteViewsFactory.onDataSetChanged()` 重新取数。
- **预算**：广播接收器（含 `AppWidgetProvider`）一般在主线程跑，**最多 10 秒**，超时按 ANR 处理；重活不能塞在回调里同步做。

### 3.4 PendingIntent 区分要点

两个 intent 除 extras 外一致时会被视为同一个；要区分不同动作/不同组件，靠不同 `requestCode` 或在 `intent.data` 里嵌入 URI 标识，不能只换 extras。

## 4. 点击语义映射（对应 10 Q4 两级跳转）

| 卡片类型 | 平台实现 | 落点 |
|---|---|---|
| 决策/按钮类（出车、推进等已拍板动作） | `getBroadcast` → `WidgetActionReceiver` 本地处理；记录机本机走状态机 + 落库，接单机只经 `LinkClient.cmdSafe` 转发 | 卡上就地执行，不进 App |
| 信息类（看依据、看口径） | `getActivity` → **L1 详情提示层**（独立轻量 Activity，不是主页） | 两级跳转：L0 卡片 → L1 → L2 主页 |
| 录入/纠错/报表/设置（I3/I4） | 仍 `getActivity` 进 App 的 L2/L3 | 不上卡片、不上 L1 |

> 边界（11 §7）：原生 AOSP 没有通用负一屏接口；Google Discover 是系统级不开放，厂商助理页各自自研。第一版只走标准 `AppWidget`，不预留进负一屏。

## 5. 平台做不到的事（避免在规约里造平台不存在的能力）

- ❌ 在小组件里用普通 `OnClickListener` / 直接操作宿主视图；只能经 `RemoteViews` 声明改动。
- ❌ 桌面内拖拽排序、自定义组件布局编排；配置入口必须进 App。
- ❌ 用 `updatePeriodMillis` 拿到分钟级以下刷新；实时性靠事件驱动。
- ❌ 保证所有启动器行为一致：格子尺寸、预览渲染、缩放行为有宿主差异，落码需真机复核。
- ❌ 通用负一屏入口（见 §4 边界）。

## 6. 与本仓规约的接线

- **09**：11 项行业默认项里，预览机制（§2.2）、尺寸弹性（§2.1）、事件驱动刷新（§3.3）、离线反馈样式均可在本篇找到平台事实依据。
- **10**：只留一级 W1/W2/W3、决策类卡上就地执行、信息类两级跳转，平台实现路径见 §4。
- **11**：L0 卡片 / L1 详情层 / L2 主页 / L3 二级页的跳转，平台侧对应 `getActivity` 的不同目标 Activity；卡片本身只是 L0 输出口。
- **12**：车速分档只改呈现档位与入口强弱，不做平台级硬拦截；平台也不提供"按车速锁组件"的接口，与 12 §3.1 原则一致。

## 7. 来源

- Android Developers · Views widget 基础与高级：`<appwidget-provider>` 属性、`updatePeriodMillis` 30 分钟下限、广播 10 秒预算、`configure`/`widgetFeatures`。
- Android Developers · Collection widgets：`setPendingIntentTemplate`、`setOnClickFillInIntent`、`notifyAppWidgetViewDataChanged`。
- `AppWidgetProviderInfo.java`（AOSP）：`updatePeriodMillis` 注释——"Updates requested with updatePeriodMillis will not be delivered more than once every 30 minutes."
