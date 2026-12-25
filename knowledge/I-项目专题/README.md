# I-项目专题 —— 从工程仓反推的基础科学

> 本目录回答一个问题：**组织里的每个工程仓，究竟依赖哪些基础科学？**
>
> 每篇都是可独立阅读的入门教案：生活类比 → 核心概念 → 公式/协议帧 → 回到项目源码的锚点 → 常见误区 → 自测题。
**三层截断位置**：全层

>
> A–H 是学科主线（先读）；I 是项目支线（按仓读）。交叉处在文末「延伸阅读」互相链接。

## 一、编码规则

```
{仓库码}-{模块码}{两位序号}-{主题}.md
```

- 仓库码 2 个字母，模块码 2–6 个字母；同一模块内序号连续。
- 例：`WD-BLE02-心率测量特征0x2A37帧解析.md` = watchdog4heart-bt 仓 / BLE 模块 / 第 02 篇。
- 目录按仓库分；新增文章时在对应模块末尾顺延编号，并在 `knowledge/` 下运行 `python build_reader.py` 重建阅读器。

## 二、仓库索引

| 代号 | 仓库 | 定位 | 模块码 | 篇数 | 建议入口 |
|---|---|---|---|---|---|
| `WD` | `watchdog4heart-bt` | 第一应用锚：夜间心率数值与 RR 间期的本地记录、分级提示与见证链 | BLE / HASH / PHYS / PPG / TIME | 6 | [WD-BLE01-蓝牙低功耗与GATT心率服务.md](WD-watchdog4heart-bt/WD-BLE01-蓝牙低功耗与GATT心率服务.md) |
| `CN` | `cane-sdk` | 第二应用锚：无障碍支付手杖的设备端 SDK（NFC、离线优先、UNKNOWN 终态、两级账本） | CLOCK / FS / NFC / RECON / SEC | 6 | [CN-NFC01-NFC非接通信与APDU指令.md](CN-cane-sdk/CN-NFC01-NFC非接通信与APDU指令.md) |
| `CV` | `aicu-app-cane` | 载具域设计：盲杖 × 跟随车的系统设计与交互约束 | ARCH / CONT / FSM / HRI / INTERACT / MECH / MIGRATE / PLAT / SCM | 15 | [CV-MECH01-三轮四轮静力学与侧倾稳定性.md](CV-cane-docs/CV-MECH01-三轮四轮静力学与侧倾稳定性.md) |
| `CF` | `aicu-app-cane-fw` | 载具域固件：循迹、避障、回波判据与监督 | CTRL / ECHO / SONAR | 3 | [CF-SONAR01-超声波测距物理与温度补偿.md](CF-cane-fw/CF-SONAR01-超声波测距物理与温度补偿.md) |
| `BZ` | `bizflow-server` | 支付域云端：多租户收银、幂等、对账与举证口 | HOOK / ID / IDEM / MQTT / SEC / TEMP / TENANT / TXN | 8 | [BZ-IDEM01-幂等性与双层幂等键.md](BZ-bizflow-server/BZ-IDEM01-幂等性与双层幂等键.md) |
| `TM` | `TheTomatoLight4Wechat` | 应用域④：番茄灯专注助手（归因、效率、认知分级、端侧见证） | COG / MEAS / SENSOR / STAT / WIT | 6 | [TM-COG01-注意力残留与任务切换代价.md](TM-TheTomatoLight4Wechat/TM-COG01-注意力残留与任务切换代价.md) |
| `TW` | `aicu-app-tomato` | 应用域④：番茄灯固件公版层与 HTML core 中立内核 | FW / HTML | 2 | [TW-HTML01-Tomato从微信小程序到HTMLcore中立内核的架构演进.md](TW-番茄灯/TW-HTML01-Tomato从微信小程序到HTMLcore中立内核的架构演进.md) |
| `TR` | `aicu-ss-ref-tarski` | 参考实现：模拟 LIF 神经元与电流镜突触的上游印证 | DEV / EMU / GEAR / MIS / NEUR / NN / SYN | 7 | [TR-DEV01-亚阈值MOSFET与指数电流律.md](TR-aicu-ss-ref-tarski/TR-DEV01-亚阈值MOSFET与指数电流律.md) |
| `SD` | `SSeed` | 实现域：参考模拟器、认证套件、硬件原型与工具链 | CERT / DMA / DVFS / SLEEP | 7 | [SD-DVFS01-数字电路能耗与DVFS.md](SD-SSeed/SD-DVFS01-数字电路能耗与DVFS.md) |
| `FW` | `aicu-ss/impl` | 跨仓公共实现母版：crypto / seal / bus / transport 的上升判定与分发门禁 | CRYPTO / HANDLER / VENDOR | 4 | [FW-VENDOR01-母版抄本与漂移门禁.md](FW-公共实现/FW-VENDOR01-母版抄本与漂移门禁.md) |
| [FW-SEAL02-C纯函数指针vsC++虚函数两种跨平台抽象路径.md](FW-公共实现/FW-SEAL02-C纯函数指针vsC++虚函数两种跨平台抽象路径.md) | 为什么 cane-fw 选纯 C 函数指针而不是 C++ 虚函数做跨平台抽象 | 嵌入式系统工程 / 跨平台抽象 |

## 三、建议阅读路径

**先补共同底座**（任选，约 30 分钟）：`A01-RC电路与时间常数.md`、`A02-前向Euler数值积分.md`、`B01-施密特滞回.md`、`C01-LIF生物原型.md`、`D02-滞回系统稳定性.md`。

| 你想理解 | 建议顺序 |
|---|---|
| 医疗看护 / 心率记录 | `WD-BLE01` → `WD-BLE02` → `WD-PHYS01` → `WD-PPG01` → `WD-TIME01` → `WD-HASH01` |
| 支付设备端 | `CN-NFC01` → `CN-SEC01` → `CN-FS01` → `CN-CLOCK01` → `CN-RECON01` → `CN-SEC02` |
| 支付云端 | `BZ-IDEM01` → `BZ-TXN01` → `BZ-HOOK01` → `BZ-TEMP01` → `BZ-MQTT01` → `BZ-SEC01` → `BZ-TENANT01` → `BZ-ID01` |
| 载具 / 跟随车 | `CV-MECH01` → `CV-MECH02` → `CV-FSM01` → `CV-FSM02` → `CV-FSM03` → `CV-HRI01` → `CV-HRI03` → `CV-HRI02` → `CV-PLAT01` → `CF-SONAR01` → `CF-ECHO01` → `CF-CTRL01` |
| 番茄灯 / 专注助手 | `TM-COG01` → `TM-COG02` → `TM-STAT01` → `TM-MEAS01` → `TM-SENSOR01` → `TM-WIT01` |
| 神经形态 / 模拟计算 | `TR-DEV01` → `TR-SYN01` → `TR-NEUR01` → `TR-MIS01` → `TR-EMU01` → `TR-NN01` |
| 分压梯 / 三级搭建课 | `A01` → `B04` → `TR-DEV01` → `TR-GEAR01` |
| 仿真器 / 认证 / 实现域 | `SD-DVFS01` → `SD-DVFS02` → `SD-DVFS03` → `SD-DVFS04` → `SD-DMA01` → `SD-CERT01` → `SD-SLEEP01` |
| 跨仓公共实现 / 上升与分发 | `FW-CRYPTO01` → `FW-VENDOR01` → `FW-HANDLER01` |

> 顺序不是硬要求：每篇开头有「先修」，文末有「延伸阅读」，可以按依赖跳读。

---

## WD — watchdog4heart-bt

> 第一应用锚：夜间心率数值与 RR 间期的本地记录、分级提示与见证链

| 文件 | 主题 | 学科 |
|---|---|---|
| [WD-BLE01-蓝牙低功耗与GATT心率服务.md](WD-watchdog4heart-bt/WD-BLE01-蓝牙低功耗与GATT心率服务.md) | 为什么「听广播」拿不到心率：BLE 连接、GATT 与 0x180D/0x2A37 | 通信工程 / 无线个人域网（WPAN，Wireless Personal Area Network） |
| [WD-BLE02-心率测量特征0x2A37帧解析.md](WD-watchdog4heart-bt/WD-BLE02-心率测量特征0x2A37帧解析.md) | 一帧 4 到 8 字节怎么读成心率和 RR：0x2A37 的 flags 逐位解析 | 通信协议 / 二进制帧解析（含生理量纲换算） |
| [WD-HASH01-SHA256与链式哈希.md](WD-watchdog4heart-bt/WD-HASH01-SHA256与链式哈希.md) | 改了第 37 条记录，为什么第 38 条会先喊出来 | 密码学 / 哈希函数与完整性证明 |
| [WD-PHYS01-心率变异性与RR间期生理学.md](WD-watchdog4heart-bt/WD-PHYS01-心率变异性与RR间期生理学.md) | 只记一个「每分钟多少下」，到底丢了什么：RR 间期与 HRV 的三个数 | 生理学 / 心血管生理（心率调控与自主神经） |
| [WD-PPG01-光电容积脉搏波与运动伪影.md](WD-watchdog4heart-bt/WD-PPG01-光电容积脉搏波与运动伪影.md) | 手环那束绿光到你手上的记录之间，丢了多少东西 | 生物医学光学 / 生物信号采集（PPG） |
| [WD-TIME01-可信时间与晶振漂移.md](WD-watchdog4heart-bt/WD-TIME01-可信时间与晶振漂移.md) | ±20 ppm 意味着什么：一块晶振如何让「夜里 3 点」变成猜测 | 计量学 / 时频与嵌入式时间管理 |

## CN — cane-sdk

> 第二应用锚：无障碍支付手杖的设备端 SDK（NFC、离线优先、UNKNOWN 终态、两级账本）

| 文件 | 主题 | 学科 |
|---|---|---|
| [CN-CLOCK01-单调时钟与UTC双时钟.md](CN-cane-sdk/CN-CLOCK01-单调时钟与UTC双时钟.md) | 离线一天，手杖还知道"现在几点"吗？ | 计算机系统 / 时钟、时标与漂移 |
| [CN-FS01-原子写与掉电一致性.md](CN-cane-sdk/CN-FS01-原子写与掉电一致性.md) | 掉电那一刻，账本到底写坏了什么？ | 计算机系统 / 存储一致性与崩溃恢复 |
| [CN-NFC01-NFC非接通信与APDU指令.md](CN-cane-sdk/CN-NFC01-NFC非接通信与APDU指令.md) | 手杖凭什么被 POS 当成一张卡？——13.56 MHz 非接通信与 APDU | 电子工程 / 近场射频识别与智能卡协议 |
| [CN-RECON01-UNKNOWN终态与分布式对账.md](CN-cane-sdk/CN-RECON01-UNKNOWN终态与分布式对账.md) | 扣没扣款说不清时，系统该怎么办？ | 分布式系统 / 消息语义与对账 |
| [CN-SEC01-Ed25519非对称签名入门.md](CN-cane-sdk/CN-SEC01-Ed25519非对称签名入门.md) | 云端握着公钥，为什么伪造不出手杖的签名？ | 密码学 / 非对称签名与可证明安全 |
| [CN-SEC02-哈希链锚点与防篡改日志.md](CN-cane-sdk/CN-SEC02-哈希链锚点与防篡改日志.md) | 只改哈希链够吗？——为什么还要一个"锚点" | 密码学 / 哈希链、承诺与审计日志 |

## CV — aicu-app-cane

> 载具域设计：盲杖 × 跟随车的系统设计与交互约束

| 文件 | 主题 | 学科 |
|---|---|---|
| [CV-ARCH01-三层壳架构与Simplex安全控制器.md](CV-cane-docs/CV-ARCH01-三层壳架构与Simplex安全控制器.md) | 为什么「给循迹小车套三层壳」而不是「重写它」？——Simplex 安全控制器与三层壳的职责边界 | 功能安全（Functional Safety）/ 运行时保障（Runtime Assurance） |
| [CV-CONT01-列差查表框架与E_allowE_fault包络.md](CV-cane-docs/CV-CONT01-列差查表框架与E_allowE_fault包络.md) | 为什么「列差查表」不是经验阈值，而是有数学根基的包络？——E_allow/E_fault 两条边界线 | 控制理论 / 嵌入式软件架构 |
| [CV-FSM01-双层状态机与模式切换联锁.md](CV-cane-docs/CV-FSM01-双层状态机与模式切换联锁.md) | 一辆车被「人」和「车」同时控制时，切换凭什么不出事？ | 控制科学与工程 / 离散事件系统（Discrete Event Systems, DES） |
| [CV-FSM02-安全层的不可降级性与熔断.md](CV-cane-docs/CV-FSM02-安全层的不可降级性与熔断.md) | 为什么「软件模式」不能关掉「硬件兜底」？——安全层级、只收严的仲裁、屏蔽判定 vs 禁用保护、熔断三段 | 安全工程 / 功能安全（Functional Safety） |
| [CV-FSM03-直行段的三层保底与租约降档.md](CV-cane-docs/CV-FSM03-直行段的三层保底与租约降档.md) | 为什么「直行段」不是一个描述，而是一段有租约的状态？——G0/G1/G2 写权限分层、7 稳定态、TTL 预算式与心跳双边窗口 | 功能安全（Functional Safety）/ 可靠性工程（AUTOSAR WdgM 三监督） |
| [CV-FSM04-G0G1G2三层保底与FTTI租约模型.md](CV-cane-docs/CV-FSM04-G0G1G2三层保底与FTTI租约模型.md) | 为什么「5 秒 FTTI 上限」不等于「5 秒租约」？——G0/G1/G2 三层保底与 FTTI 租约模型 | 功能安全（Functional Safety）/ ISO 26262 |
| [CV-HRI01-软牵引力觉交互与张力控制.md](CV-cane-docs/CV-HRI01-软牵引力觉交互与张力控制.md) | 一根松掉的绳子，为什么不能用「放多长」来判断人还在不在？ | 人机交互（Human-Robot Interaction, HRI）/ 力觉控制 |
| [CV-HRI02-面向视障用户的无障碍问卷.md](CV-cane-docs/CV-HRI02-面向视障用户的无障碍问卷.md) | 一份盲人用户要填的问卷，为什么不能用「点一下这块区域」？——可访问性树、原生控件的四类隐式语义、ARIA 用得越少越好 | 人机交互（Human-Robot Interaction, HRI）/ 无障碍计算（accessibility） |
| [CV-HRI03-手部占用与站立任务的需求分层.md](CV-cane-docs/CV-HRI03-手部占用与站立任务的需求分层.md) | 为什么「能带路」不等于「能出门」？——T1–T4 任务链、手部占用自由度、站立裕度与恢复动作、阶段×场景两张正交表 | 人因工程（Human Factors）/ 需求工程 |
| [CV-INTERACT01-14项风险清单与缓解设计.md](CV-cane-docs/CV-INTERACT01-14项风险清单与缓解设计.md) | 为什么「解决了手部占用」不等于「产品就能用」？——14 项风险清单与缓解设计 | 人机交互（Human-Robot Interaction, HRI）/ 用户体验（UX） |
| [CV-MECH01-三轮四轮静力学与侧倾稳定性.md](CV-cane-docs/CV-MECH01-三轮四轮静力学与侧倾稳定性.md) | 为什么「三轮更灵活」和「三轮更容易翻」是同一件事？ | 机械工程 / 车辆工程（地面车辆静力学与操纵稳定性） |
| [CV-MECH02-形态可切不等于形态可行驶.md](CV-cane-docs/CV-MECH02-形态可切不等于形态可行驶.md) | 为什么四轮车「能收起一对轮」，却不能「两轮行驶」？——支撑多边形归零与倒立摆带宽不可达 | 机械工程 / 移动机器人控制（形态切换与静态稳定性） |
| [CV-PLAT01-末端配送底盘改视障载具的复用边界.md](CV-cane-docs/CV-PLAT01-末端配送底盘改视障载具的复用边界.md) | 末端配送底盘能直接改成视障出行载具吗？——底盘、感知、算法三层复用边界与成本口径 | 机器人平台工程 / 移动机器人选型（能力边界与成本复用） |
| [CV-MIGRATE01-三轮盲杖时期架构演进总结.md](CV-cane-docs/CV-MIGRATE01-三轮盲杖时期架构演进总结.md) | 为什么「三轮可收放」是过渡产品，而不是最终形态？——三轮/盲杖时期架构演进总结 | 产品架构演进 / 技术决策史 |
| [CV-SCM01-M1到M16实现映射与硬件采购门禁.md](CV-cane-docs/CV-SCM01-M1到M16实现映射与硬件采购门禁.md) | 为什么「对话验证不通过」比「没钱」更能阻止买硬件？——M1→M16 实现映射与采购门禁 | 软件工程 / 项目管理 |

## CF — aicu-app-cane-fw

> 载具域固件：循迹、避障、回波判据与监督

| 文件 | 主题 | 学科 |
|---|---|---|
| [CF-CTRL01-差速驱动与PID循迹.md](CF-cane-fw/CF-CTRL01-差速驱动与PID循迹.md) | 左右轮差 5 毫米，车头转了多少度 | 自动控制原理 / 运动学与反馈控制 |
| [CF-ECHO01-回波包络与阈值检测.md](CF-cane-fw/CF-ECHO01-回波包络与阈值检测.md) | 为什么不能拿瞬时电压直接比阈值 | 模拟电子技术 / 信号检测 |
| [CF-SONAR01-超声波测距物理与温度补偿.md](CF-cane-fw/CF-SONAR01-超声波测距物理与温度补偿.md) | HC-SR04 测的到底是时间还是距离 | 物理学 / 声学 · 计量与误差补偿 |

## BZ — bizflow-server

> 支付域云端：多租户收银、幂等、对账与举证口

| 文件 | 主题 | 学科 |
|---|---|---|
| [BZ-HOOK01-主链路与旁路钩子的边界.md](BZ-bizflow-server/BZ-HOOK01-主链路与旁路钩子的边界.md) | 收银不能等保险：主链路与旁路的四条判据、异步三纪律、`count-then-act` 的残余竞态 | 软件工程 / 事务边界与最终一致性 |
| [BZ-ID01-雪花算法与时钟回拨.md](BZ-bizflow-server/BZ-ID01-雪花算法与时钟回拨.md) | 64 位里塞进时间与机器：雪花 ID 的位段与时钟回拨 | 分布式系统 / 唯一标识生成 |
| [BZ-IDEM01-幂等性与双层幂等键.md](BZ-bizflow-server/BZ-IDEM01-幂等性与双层幂等键.md) | 一次重试为什么会变成两笔账：幂等键与双层幂等 | 分布式系统 / 可靠交付与幂等设计 |
| [BZ-MQTT01-MQTT服务质量与重复投递.md](BZ-bizflow-server/BZ-MQTT01-MQTT服务质量与重复投递.md) | 至少一次投递：QoS 1 为什么必须由业务层再幂等 | 网络协议 / 消息中间件与投递语义 |
| [BZ-SEC01-HMAC与重放攻击防护.md](BZ-bizflow-server/BZ-SEC01-HMAC与重放攻击防护.md) | 签名只证明「没被改过」：HMAC、时间窗与重放 | 密码学 / 消息认证与协议安全 |
| [BZ-TEMP01-时点快照与当前态的双表拆分.md](BZ-bizflow-server/BZ-TEMP01-时点快照与当前态的双表拆分.md) | 合并之后旧账为什么不能跟着设备走：当前态、归属时间线、事件时点快照三张表 | 数据库设计 / 时态数据（temporal data） |
| [BZ-TENANT01-多租户隔离与RBAC.md](BZ-bizflow-server/BZ-TENANT01-多租户隔离与RBAC.md) | 越权要在两处被拦住：行级 tenant_id 与 RBAC 的两道防线 | 数据库安全 / 访问控制 |
| [BZ-TXN01-数据库事务与隔离级别.md](BZ-bizflow-server/BZ-TXN01-数据库事务与隔离级别.md) | 回滚会带走什么：事务边界与「必须留痕」的冲突 | 数据库 / 事务处理与并发控制 |

## TM — TheTomatoLight4Wechat

> 应用域④：番茄灯专注助手（归因、效率、认知分级、端侧见证）

| 文件 | 主题 | 学科 |
|---|---|---|
| [TM-COG01-注意力残留与任务切换代价.md](TM-TheTomatoLight4Wechat/TM-COG01-注意力残留与任务切换代价.md) | 打断之后那几分钟去哪了：注意力残留与任务切换代价 | 心理学 / 认知心理学（注意与执行控制） |
| [TM-COG02-番茄工作法与超日节律.md](TM-TheTomatoLight4Wechat/TM-COG02-番茄工作法与超日节律.md) | 25 分钟是生理常数吗：番茄工作法与超日节律的证据边界 | 时间生物学 / 人因工程（工作节律与休息安排） |
| [TM-MEAS01-效率指标的效度与古德哈特定律.md](TM-TheTomatoLight4Wechat/TM-MEAS01-效率指标的效度与古德哈特定律.md) | 指标一旦成为目标就失真：效率分的效度与古德哈特定律 | 测量学 / 科学哲学（指标批判与评价设计） |
| [TM-SENSOR01-事件帧解码与离线缓存同步.md](TM-TheTomatoLight4Wechat/TM-SENSOR01-事件帧解码与离线缓存同步.md) | 一帧从蓝牙到归因：事件分帧、校验与断网对账 | 通信工程 / 计算机网络（数据链路层与应用层契约） |
| [TM-STAT01-ABC分档的统计口径.md](TM-TheTomatoLight4Wechat/TM-STAT01-ABC分档的统计口径.md) | 四个样本能分几档：ABC 分档的统计口径与抖动 | 统计学 / 测量与抽样（归一化、抽样误差、常模参照） |
| [TM-WIT01-本地优先与端侧见证链.md](TM-TheTomatoLight4Wechat/TM-WIT01-本地优先与端侧见证链.md) | 断网时谁说了算：本地优先与端侧见证链 | 分布式系统 / 信息安全（数据完整性与信任边界） |

## TW — aicu-app-tomato

> 应用域④固件与调试台：番茄灯固件公版层与中立内核的架构演进

| 文件 | 主题 | 学科 |
|---|---|---|
| [TW-FW01-TomatoRC积分器阈值检测与硬件绑定的解耦点.md](TW-番茄灯/TW-FW01-TomatoRC积分器阈值检测与硬件绑定的解耦点.md) | Tomato RC 积分器阈值检测与硬件绑定的解耦点 | 嵌入式系统 / 传感器信号处理 |
| [TW-HTML01-Tomato从微信小程序到HTMLcore中立内核的架构演进.md](TW-番茄灯/TW-HTML01-Tomato从微信小程序到HTMLcore中立内核的架构演进.md) | Tomato 从微信小程序到 HTML core 中立内核的架构演进 | 软件工程 / 前端架构重构 |

## FW — aicu-ss/impl（公共实现母版）

> 跨仓共用的固件实现：什么该上升、怎么分发、怎么守漂移

| 文件 | 主题 | 学科 |
|---|---|---|
| [FW-CRYPTO01-SHA256分块边界的自证方式.md](FW-公共实现/FW-CRYPTO01-SHA256分块边界的自证方式.md) | 只跑 `""` 和 `"abc"` 为什么证明不了实现是对的：分块边界组与两道防假绿闸 | 密码学 / 验证方法学 |
| [FW-HANDLER01-纯函数handler模式.md](FW-公共实现/FW-HANDLER01-纯函数handler模式.md) | "统一协议"为什么是错的靶子：只上升三件不带协议假设的纯函数，以及 `DISARM` 被当 `ARM` 的子串缺陷 | 软件工程 / 协议工程与接口边界 |
| [FW-VENDOR01-母版抄本与漂移门禁.md](FW-公共实现/FW-VENDOR01-母版抄本与漂移门禁.md) | 单线开发为什么也会分叉：母版清单、抄本锁与四类漂移门禁 | 软件工程 / 多仓治理 |
| [FW-SEAL02-C纯函数指针vsC++虚函数两种跨平台抽象路径.md](FW-公共实现/FW-SEAL02-C纯函数指针vsC++虚函数两种跨平台抽象路径.md) | 为什么 cane-fw 选纯 C 函数指针而不是 C++ 虚函数做跨平台抽象 | 嵌入式系统工程 / 跨平台抽象 |

## TR — aicu-ss-ref-tarski

> 参考实现：模拟 LIF 神经元与电流镜突触的上游印证

| 文件 | 主题 | 学科 |
|---|---|---|
| [TR-DEV01-亚阈值MOSFET与指数电流律.md](TR-aicu-ss-ref-tarski/TR-DEV01-亚阈值MOSFET与指数电流律.md) | 为什么模拟神经形态电路宁愿让 MOS 管工作在亚阈值区？ | 电子工程 / 模拟集成电路（弱反型器件物理） |
| [TR-EMU01-硬件精确仿真的数值方法.md](TR-aicu-ss-ref-tarski/TR-EMU01-硬件精确仿真的数值方法.md) | 仿真器的步长该取多大？——从显式 Euler 到事件驱动的四条判据 | 应用数学 / 数值分析（常微分方程数值解） |
| [TR-GEAR01-分压梯三级教程.md](TR-aicu-ss-ref-tarski/TR-GEAR01-分压梯三级教程.md) | 一条分压梯能教出几阶系统：从三树突一轴突到多阶极点的三级搭建课 | 模拟电子技术 / 控制理论 / 计算神经科学（分压、时间常数与极点） |
| [TR-MIS01-器件失配与Pelgrom定律.md](TR-aicu-ss-ref-tarski/TR-MIS01-器件失配与Pelgrom定律.md) | 两个"应该一样"的管子差多少？——Pelgrom 定律与模拟网络的良率 | 电子工程 / 集成电路制造（器件匹配与统计设计） |
| [TR-NEUR01-模拟LIF神经元的电路实现.md](TR-aicu-ss-ref-tarski/TR-NEUR01-模拟LIF神经元的电路实现.md) | 一块电容、一个比较器，怎么就是一个神经元？——模拟 LIF 的电路实现 | 电子工程 / 模拟电路（神经形态的积分-发放单元） |
| [TR-NN01-模拟神经网络的量化与噪声鲁棒性.md](TR-aicu-ss-ref-tarski/TR-NN01-模拟神经网络的量化与噪声鲁棒性.md) | 权重只有 3 位、电流还抖 5%，为什么 MNIST 还能到 85%？ | 机器学习 / 神经形态计算（量化与噪声鲁棒性） |
| [TR-SYN01-电流镜突触与模拟权重存储.md](TR-aicu-ss-ref-tarski/TR-SYN01-电流镜突触与模拟权重存储.md) | 模拟突触的权重到底存在哪里？——从电流镜复制到电荷记账 | 电子工程 / 模拟集成电路（电流模电路与模拟存储） |

## SD — SSeed

> 实现域：参考模拟器、认证套件、硬件原型与工具链

| 文件 | 主题 | 学科 |
|---|---|---|
| [SD-CERT01-认证判据与测量不确定度.md](SD-SSeed/SD-CERT01-认证判据与测量不确定度.md) | 7/7 到底证明了什么？——判据、容差与测量不确定度 | 计量学 / 测试与质量工程 |
| [SD-DMA01-DMA与总线仲裁.md](SD-SSeed/SD-DMA01-DMA与总线仲裁.md) | 一次 spike 写入为什么不该占用 CPU？——轮询、中断与 DMA 直写 | 计算机体系结构 / 总线与 I/O 子系统 |
| [SD-DVFS01-数字电路能耗与DVFS.md](SD-SSeed/SD-DVFS01-数字电路能耗与DVFS.md) | 降频降压到底省了多少电？——从 P=αCV²f 到四档 P-state | 电子工程 / 低功耗数字电路（计算机体系结构） |
| [SD-DVFS02-实时调度与截止时间保证.md](SD-SSeed/SD-DVFS02-实时调度与截止时间保证.md) | 三个截止时间，凭什么只有一类能硬保证？——G1/G2/G3 分级与抢占式 EDF | 计算机科学与工程 / 实时系统 |
| [SD-DVFS03-排队尾概率与档位标定.md](SD-SSeed/SD-DVFS03-排队尾概率与档位标定.md) | 流量到九成，排队不是九成——M/D/1 尾近似与 Wilson 区间标定 | 运筹学 / 排队论 · 统计推断 |
| [SD-DVFS04-功耗测量与系数回填.md](SD-SSeed/SD-DVFS04-功耗测量与系数回填.md) | 仿真说省了 76%，凭什么信？——相对单位、电流探针与系数回填 | 计量学 / 电测量与能量计量 |
| [SD-SLEEP01-睡眠分期的生理信号基础.md](SD-SSeed/SD-SLEEP01-睡眠分期的生理信号基础.md) | 「睡着了」和「睡得怎么样」差在哪？——睡眠分期的信号基础与一个 7 单元原型 | 神经科学 / 睡眠生理与生物医学信号 |

---

## 四、维护约定

- 新增/改标题后：更新本索引 → 在 `knowledge/` 运行 `python build_reader.py` → 在 `../README.md` 的 I 分类表补行。
- 锚点必须能在仓库里 grep 到；行号不确定就只写函数名，**禁止编造**。
- 上游 Tarski 的锚点统一写 `third_party/Tarski-Emulator/...` 或 `third_party/Gilgamesh/...`，便于核对。
