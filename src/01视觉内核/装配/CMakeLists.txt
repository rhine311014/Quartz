# 20261010 ZJH Q1 装配工艺引擎底座（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md）。
# 归模块 01（分层规则：可含 00、01abi、02、03、05，不可含 04）；用到通信通道的实现放组合根 src/10应用。
# 源文件显式列出（不用 GLOB）：新增文件忘了列会在链接期报未解析符号，而 GLOB 会在别人放进来的临时文件上静默编译
add_library(quartz_assembly STATIC
    # 20261010 ZJH Q1-1 公共枚举与文字（动作、来源、用途、安装、运动方式、错误码）
    AsmTypes.h
    AsmTypes.cpp
    # 20261010 ZJH Q1-1 装配工位定义（拍照位置表、平台、超限、运动输出、PLC 命令字）与校验
    AssemblyDef.h
    AssemblyDef.cpp
    # 20261010 ZJH Q1-2 主干生成、结构校验与位置工位增删
    AsmTrunk.h
    AsmTrunk.cpp
    # 20261109 ZJH 对位 Mark 工具链：端口读哪个节点、链上游的执行顺序（设计 docs/superpowers/specs/2026-11-09-quartz-mark-tool-chain-design.md）
    AsmMarkChain.h
    AsmMarkChain.cpp
    # 20261010 ZJH Q1-3 引擎变量（工位 × 品种落盘）与标定存取（按工位）
    AsmVars.h
    AsmVars.cpp
    # 20261012 ZJH Q7 贴后复检闭环：EWMA 偏置的滤波与保护（纯逻辑）
    AsmEwma.h
    AsmEwma.cpp
    AsmCalibStore.h
    AsmCalibStore.cpp
    # 20261012 ZJH Q8 机台示意的几何（机台系里的视野、Mark、基线、旋转中心、运控平台、机械手、工件外形）
    AsmMachine.h
    AsmMachine.cpp
    # 20261012 ZJH Q8 工件外形（DXF，HALCON 读 R12）的读入、缓存与摆放
    AsmDxf.h
    AsmDxf.cpp
    # 20261010 ZJH Q1-5 工步追踪环、运动输出接口、装配运行时与目录、主干头节点「动作」
    AsmTrace.h
    AsmTrace.cpp
    AsmMotion.h
    AsmRuntime.h
    AsmRuntime.cpp
    # 20261102 ZJH 决定 U2 删 BV：位置端口接口（原在 对位/引擎/，引擎删除后搬来；实现在组合根 AssemblerPositionPort，用例用场景端口）
    IPositionPort.h
    AsmToolsAction.h
    AsmToolsAction.cpp
    # 20261010 ZJH Q1-6 PLC 通用映射地址表与 32 位 × 1000 编解码、仿真平台、PLC 寄存器运动输出（四相握手）
    AsmPlcCodec.h
    AsmPlcCodec.cpp
    AsmSimStage.h
    AsmSimStage.cpp
    AsmPlcMotion.h
    AsmPlcMotion.cpp
    # 20261014 ZJH Q11a-T3 周期交换（现场总线 / 网关式）：寄存器映射与设置、实轴驱动（序号握手、状态字、停止位）
    AsmCyclicMap.h
    AsmCyclicMap.cpp
    AsmCyclicMotion.h
    AsmCyclicMotion.cpp
    AsmPluginMotion.h     # 20261014 ZJH Q11b-T3 运动插件实轴驱动
    AsmPluginMotion.cpp
    # 20261011 ZJH Q4-T3 平台换算：UVW / θXY 的实轴驱动外面包一层，下发前逆解、读轴后正解（引擎只看虚拟 XYD）
    AsmStageMotion.h
    AsmStageMotion.cpp
    # 20261012 ZJH Q9a 机械手：一行一问一答的接口（01 不含 04，实现在组合根）、通用 TCP 文本协议的设置与编解码、实轴驱动（MOVE → 应答 → 等 DONE / 轮询到位，不重发）
    AsmLineIo.h
    AsmRobotProtocol.h
    AsmRobotProtocol.cpp
    AsmRobotDrive.h
    AsmRobotDrive.cpp
    # 20261012 ZJH Q9a-T4 机器人请求（文本通道上的 REQ → 中枢 → OK / NG）
    AsmRobotListener.h
    AsmRobotListener.cpp
    # 20261013 ZJH Q9c-T1 拾取数学（料坐标系、朝向分槽、示教与拾取求解；口径照 BV S-PK-01，在以旋转中心为原点的平台坐标里就是刚体运动）
    AsmPick.h
    AsmPick.cpp
    # 20261013 ZJH Q9c-T3 拾取求解工步（示教写槽 / 拾取求抓取位姿、实轴、判定；只算不走）
    AsmToolsPick.h
    AsmToolsPick.cpp
    # 20261010 ZJH Q1-7 触发中枢（动作校验、忙、品种、临时参数下发、完成整理）与 PLC 命令字轮询（握手状态机）
    AsmTriggerHub.h
    AsmTriggerHub.cpp
    AsmPlcPoller.h
    AsmPlcPoller.cpp
    # 20261018 ZJH Q13e-T4 数字 I/O 触发：动作输入线按电平轮询、四相握手（照 PLC 命令字），走触发中枢（来源 IO）
    AsmIoListener.h
    AsmIoListener.cpp
    # 20261010 ZJH Q1-8 计算核心（按 AlignEngine FACO 顺序：像素 → 平台、补偿、目标轴修正、按点数求解、四个输出量、超限）
    AsmCompute.h
    AsmCompute.cpp
    AsmPipeline.cpp
    # 20261011 ZJH Q2a-T5 标定纯函数（φ、走位序列、九点求解 + 求精 + 评价、按相机分组）
    AsmCalibCore.h
    AsmCalibCore.cpp
    # 20261010 ZJH Q1-9 工步共用的拍照与按引擎变量计算、四个工步（拍照定位 / 对位计算 / 闭环对位 / 复检）、五个内置工具的注册
    AsmStepCore.h
    AsmStepCore.cpp
    AsmToolsSteps.h
    AsmToolsCompute.cpp
    AsmToolsSteps.cpp
    # 20261011 ZJH Q2a-T5 标定段三个工步（标定走位 / 标定求解 / 存标定）
    AsmToolsCalib.h
    AsmToolsCalib.cpp
    # 20261011 ZJH Q2a-T7 工步胶囊与重放（计算段五个工步、标定求解能重放；字段在线与重放同一套）
    AsmCapsule.h
    AsmReplay.h
    AsmReplay.cpp
    # 20261011 ZJH Q2a-T9 阶段卡槽：挂载 / 摘除 / 按卡槽表对齐位置工位，卡槽区的内置节点「拍照阶段」
    AsmSlots.h
    AsmSlots.cpp
    AsmToolsSlot.h
    AsmToolsSlot.cpp
    AsmToolRegistry.h
    AsmToolRegistry.cpp
    # 20261011 ZJH Q2e-T3 新建 / 删除装配工位（方案层事务）与向导的选项目录
    AsmCreate.h
    AsmCreate.cpp
    # 20261012 ZJH Q5-T7 装配向导一键调优：位置 / 记录工位里的卡尺、找圆、拟合直线按各工位最近一帧调、写进方案
    AsmAutoTune.h
    AsmAutoTune.cpp
    # 20261010 ZJH Q1-11 虚拟场景：按平台位姿画各相机的图（目标方框固定、对象方块随平台），模拟相机回放它
    AsmSceneRenderer.h
    AsmSceneRenderer.cpp
)
# 20261010 ZJH 头文件按文件名直接包含（全仓头文件名唯一），本目录作为 PUBLIC include 目录
target_include_directories(quartz_assembly PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
# 20261010 ZJH quartz_vision：Flow / StationDef / StationRunner / ToolRegistry；quartz_align_math：对位数学（求解、补偿、标定、平台构型）。
# 20261102 ZJH 决定 U2 删 BV：quartz_align 库删除；字读写接口改在运行时库（vision::IWordIo，PLC 运动输出与命令字轮询用），改链 quartz_runtime
target_link_libraries(quartz_assembly PUBLIC quartz_vision quartz_runtime quartz_align_math quartz_abi Qt6::Core)
# 20261010 ZJH 没有 Q_OBJECT，关掉 AutoMoc 省一趟扫描
set_target_properties(quartz_assembly PROPERTIES AUTOMOC OFF)
