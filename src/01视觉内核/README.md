# 01视觉内核

分两半。`abi/` 子目录进 `quartz_abi.dll`，是主程序与全部算子 DLL 共用的契约；其余进 `quartz_vision` 静态库，只有主程序用，算子看不见。两半都是 QtCore 加 HALCON，**禁止 QtGui 与 QtWidgets**。

命名的一条例外（终审 M8）：**与 JSON 键一一对应的 DTO 公开成员沿用键名，不加类型前缀**——`Flow::nodes/edges/extra`、`Solution::stations/comm/assets`、`StationDef::flow`、`FlowInstance::order/tools/preds`、`RunRecord::report/queueStats` 都是这一类，改成 `vecNodes`/`mapTools` 反而会破坏「读 JSON 就知道对应哪个成员」的往返可读性，与既有 abi 结构（`RunContext::frame`、`pTable`）也是一脉相承。这是有意的取舍，不是疏漏，别顺手「修正」。**私有成员一律按规范**：`m_` + 类型前缀。

## abi/（quartz_abi.dll，共享库）

| 文件 | 放什么 |
|---|---|
| `AbiExport.h` | `QUARTZ_ABI_API` 导出宏（S0-b2 已落地） |
| `Frame.h` | 不可变帧：帧号、时间戳、件号、相机名、触发来源、`pKeepAlive`（持住像素所在的池）、HImage；`FramePtr`。**`pKeepAlive` 必须声明在 `hoImage` 之前**（成员逆序析构，池要比引用它内存的 HImage 后死），别调换；算子把 `frame()->hoImage` 拷出去且寿命超过 `FramePtr` 时，必须同时持住 `pKeepAlive` 或先 `CopyImage()` 深拷贝 |
| `ITool.h` | 算子唯一接口；虚函数只准尾部追加 |
| `ParamSpec.h` | 参数静态声明：键、显示名、层级、分组、类型、范围、枚举、显示条件、奇数约束 |
| `ParamSet.h/.cpp` | 校验后的参数值集 |
| `FieldDesc.h` | 输出字段自描述 |
| `ToolStatus.h` | 算子状态码 |
| `ResultTable.h/.cpp` | 标量表、坐标系表、图像表，点云槽位 |
| `RunContext.h` | 一次运行共享的上下文 |
| `ToolContext.h` | 单个节点的运行上下文 |
| `IToolRegistry.h` | 主程序实现、递给插件的注册接口 |
| `IInferenceEngine.h` | 推理引擎接口（从 02引擎 挪来，ToolContext 持其指针） |
| `ToolPluginAbi.h/.cpp` | 插件指纹结构与两个导出函数的签名（S0-b2 已落地） |
| `CheckItem.h` | 检查项结构与 QVariantMap 往返（S1-a 已落地） |
| `Overlay.h` | 叠加图元结构与 QVariantMap 往返（S1-a 已落地） |
| `PathExpand.h` | 路径展开与相对 recipes 路径解析（S1-a 已落地） |
| `ICommAccess.h` `ICalibView.h` | 算子访问通信与标定的只读接口，实现在主程序 |

## 其余（quartz_vision，静态库）

| 文件 | 放什么 |
|---|---|
| `ToolRegistry.h/.cpp` | `IToolRegistry` 的实现，类型名到工厂，重名拒绝（S0-b2 已落地） |
| `PluginHost.h/.cpp` | 扫描 `plugins/tools/`、SEH 下加载、指纹校验、调注册函数、绝不卸载（S0-b2 已落地） |
| `Flow.h/.cpp` | DAG 数据模型，连线只定顺序（S0-b3） |
| `FlowEngine.h/.cpp` | 全静态可重入执行器，v1 串行（S0-b3） |
| `Station.h/.cpp` | 工位定义（S0-b3） |
| `StationRunner.h/.cpp` | 工位线程：触发、取帧、跑流程、发布（S0-b3） |
| `RunRecord.h` | 一次运行的冻结结果（S0-b3） |
| `DisplayPack.h` | 显示包：叠加图元、检查项、节点状态（S1-a 已落地） |
| `LogThrottle.h` | 日志节流器（S1-a 已落地） |
| `Solution.h/.cpp` | 方案文件读写、`setParam` 热更新、脏标记（S0-b3） |
| `CalibTable.h/.cpp` | 工位标定结果（mm/px、坐标系），对位扩展的落点（S5） |

## 装配/（quartz_assembly，静态库；Q1 起的装配工艺引擎）

> 20261029 ZJH 全仓审核补写（A3 审核：原来本文件没有这一节，约定只散在各头文件里）。设计 `docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md`，各 Q 的取舍在 `docs/superpowers/specs/*-q*-rulings.md`，ADR 0011–0023。

**分层**：可含 00、01abi、02、03、05，**不可含 04**（用到通信通道的实现放组合根 `src/10应用`）；与本模块其余部分一样禁止 QtGui / QtWidgets（`装配/CMakeLists.txt` 第 2 行）。

**几条硬约定**（审核时逐条核过，改代码别破）：
- **运动命令只发一次、从不重发**；到位与超时一律用单调时钟；写失败时「可能已送到」要按设备可能在走处置（周期交换置停止位、插件补发中止、PLC 寄存器补写请求 0）。
- **改引擎变量都核归属**（2026-11-02 起品种并进配方）：改补偿量、清偏置、清示教槽、设基准都走 `AsmVarsStore::updateForOwner`，界面带回的 owner（配方资产前缀）与这份对不上——换过配方了——就拒绝，不写进新配方。
- **触发入口拆工位时要能被叫停**：PLC 命令字轮询、IO 四相握手、机器人请求监听都在交出动作之后再看一眼 quiesce，看到就 `AsmTriggerHub::abort()`；中枢在「抢到忙 → 交出」之间有待中止标志。
- **偏置 EWMA 用增量写法** `B_k = B_{k−1} + λE_k`（ADR 0014），复检算残差要剔掉 B；单次限幅与总量限幅都在。
- **出站 / 待发队列先看不摘**：处理完连同结果一起摘，失败放回队头。
- **引擎变量与标定库原子写**（QSaveFile）；从文件读的时刻、件号等大数先判整数范围再转。

| 文件 | 内容 |
|---|---|
| `AsmTypes.h/.cpp` | 公共枚举与文字：动作、来源、用途、安装方式、运动方式、错误码 |
| `AssemblyDef.h/.cpp` | 装配工位定义（方案 JSON 的装配段：基址、轮询周期、超时、限位） |
| `AsmVars.h/.cpp` | 引擎变量（按配方的补偿量 / 偏置 / 示教槽 / 基准 / Mark，一个实例一个文件 + owner，`updateForOwner` 核归属；旧的按品种文件迁移、另存为照抄 `asmForkedVars`；QSaveFile 原子写） |
| `AsmTrunk.h/.cpp` `AsmSlots.h/.cpp` | 主干工步规格（引导 / 拾取 / 贴装 / 复检）、门与段、卡槽 |
| `AsmStepCore.h/.cpp` `AsmTools*.h/.cpp` `AsmToolRegistry.h/.cpp` `AsmToolHelpers.h` `AsmCapsule.h` | 工步节点的实现与登记（拍照、计算、判定、运动输出、标定、拾取、卡槽、动作） |
| `AsmRuntime.h/.cpp` | 装配运行时：补偿量 / 偏置 / 示教槽 / 基准的读写（核 owner）；打开时迁旧的当前品种文件（不再切品种） |
| `AsmTriggerHub.h/.cpp` | 触发中枢：动作共用一个「忙」，abort 与待中止；报文品种字段只认不换（2 起回错误码 3） |
| `AsmPlcPoller.h/.cpp` `AsmPlcCodec.h/.cpp` | PLC 命令字轮询与编解码（写序：结果 → 错误码 → 状态 / 完成） |
| `AsmIoListener.h/.cpp` `AsmLineIo.h` | 数字 I/O 四相握手 |
| `AsmRobotListener.h/.cpp` `AsmRobotProtocol.h/.cpp` `AsmRobotDrive.h/.cpp` | 机器人请求监听、文本协议、机械手作为运控平台（MOVE 不重发） |
| `AsmMotion.h` `AsmStageMotion.h/.cpp` `AsmPlcMotion.h/.cpp` `AsmCyclicMotion.h/.cpp` `AsmCyclicMap.h/.cpp` `AsmPluginMotion.h/.cpp` `AsmSimStage.h/.cpp` | 运动输出适配：平台运动学、PLC 寄存器、周期交换（序号 + 回显 + 停止位）、运动插件、仿真平台 |
| `AsmEwma.h/.cpp` | 贴后复检闭环的 EWMA 偏置 |
| `AsmCalibCore.h/.cpp` `AsmCalibStore.h/.cpp` | 装配标定计算与标定库 |
| `AsmPick.h/.cpp` | 拾取 / 贴装（抓取位、朝向分槽） |
| `AsmCompute.h/.cpp` `AsmPipeline.h/.cpp` | 对位计算与工步流水 |
| `AsmCreate.h/.cpp` | 新建 / 删除装配工位，IO 线占用核对（`asmCheckIoLineClaims`、`asmIoOutputClaimants`，设备页手动写输出共用同一口径） |
| `AsmMachine.h/.cpp` `AsmDxf.h/.cpp` `AsmSceneRenderer.h/.cpp` | 机台示意（机台系、DXF 工件外形、场景渲染） |
| `AsmAutoTune.h/.cpp` `AsmReplay.h/.cpp` `AsmTrace.h/.cpp` | 一键调优、单步重放、追踪 |
