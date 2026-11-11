# 20260903 ZJH 主程序自己用的内核（spec §3、§12）：01 其余、02引擎、03相机 都在这一个静态库里；算子看不见它
set(QZ_ENGINE_DIR "${CMAKE_SOURCE_DIR}/src/02引擎")
set(QZ_CAMERA_DIR "${CMAKE_SOURCE_DIR}/src/03相机")
add_library(quartz_vision STATIC
    ToolRegistry.h
    ToolRegistry.cpp
    PluginHost.h
    PluginHost.cpp
    Flow.h
    Flow.cpp
    FlowEngine.h
    FlowEngine.cpp
    # 20261011 ZJH Q2d：内核自带的流程工具（触发工位）与注册入口
    TriggerStationTool.h
    TriggerStationTool.cpp
    BuiltinTools.h
    BuiltinTools.cpp
    # 20261011 ZJH Q2d：群组（Flow.extra 里的显示与编辑单位）
    FlowGroups.h
    FlowGroups.cpp
    # 20260929 ZJH 规范审查 P0-6：兜底处把异常说成人话，认得 HALCON 的 HException（它不派生自 std::exception）
    ExceptionText.h
    ExceptionText.cpp
    # 20260927 ZJH ④ 条件跳过：Skipped 的细分原因（已停用 / 沿用上次 / 不适用），NodeReport 与 NodeBrief 共用
    SkipReason.h
    # 20260927 ZJH ④：应用流程时审计写逐项差异（增删节点、停用 / 启用、改参带值、连线增删），不再只记「N 节点 / M 边」
    FlowDiff.h
    FlowDiff.cpp
    # 20260925 ZJH A3b：节点参数里对别的节点的引用——集中登记，粘贴/改名时按格式改写
    NodeRefs.h
    NodeRefs.cpp
    # 20260928 ZJH ⑤b 逐个检测：区的纯逻辑（引擎、体检、拾取器、画布共用）
    InstanceRegions.h
    InstanceRegions.cpp
    # 20260928 ZJH ⑤b P2：引擎逐个执行的纯函数（源的第 i 个视图、合并报告、写回）
    InstanceRun.h
    InstanceRun.cpp
    LogThrottle.h
    Station.h
    Station.cpp
    # 20260909 ZJH U1-e A：工位取图来源的唯一判定（装配器与运行画面共用）+ 文件来源工位的内部节拍器
    StationFrameSource.h
    StationFrameSource.cpp
    FrameClock.h
    FrameClock.cpp
    # 20260913 ZJH HC3-T2：异步存图。AsyncSink<ImageWriteJob> 的具体化——M3-T1 的 ImageSave 节点
    # 只管往里扔活，工位线程一行磁盘代码都不碰。与显示出口相反：必须**持住**源帧直到写完
    ImageWriter.h
    ImageWriter.cpp
    # 20260927 ZJH ① 结果落库与按条件存图：机器级落盘配置（config/storage.json）与出口的纯函数（存不存、存哪、叫什么、
    # 清盘认不认）。都不碰 HALCON 线程、不碰磁盘以外的东西，界面对话框与用例直接用；写库 / 清盘 / 出口本体在 10应用/存储
    StorageConfig.h
    StorageConfig.cpp
    PersistPolicy.h
    PersistPolicy.cpp
    # 20260927 ZJH ① P4：落盘出口的状态快照（纯数据，界面与报警轮询读）
    PersistStatus.h
    # 20260913 ZJH HC4-T1：帧持有者账。把池块预算从一个越改越长的表达式改成逐项列名的清单——
    # 每加一条出口就有人要记得改那个表达式，而忘了改不会报错，只会在某天现场丢帧
    FramePoolPlan.h
    FramePoolPlan.cpp
    # 20260913 ZJH HC6-T1：件号汇总。文件在 src/05主从/ 但编进 quartz_vision、命名空间 quartz::link
    # （05主从/README.md 与架构文档 §12 的既定归属）。它**不含一行网络代码**——
    # 输入 RunRecord、输出全线判定，单机多工位现在就用得上；将来主从，主机把从机上报的
    # RunRecord 喂进同一个对象即可，这正是「单机是主从的特例」那句话的落法
    ${CMAKE_SOURCE_DIR}/src/05主从/PartAggregator.h
    ${CMAKE_SOURCE_DIR}/src/05主从/PartAggregator.cpp
    # 20260913 ZJH HC6-T2：链路帧格式（架构文档 §8.4）。纯编解码，不碰 socket——
    # 健壮性是重点：损坏后扫 magic 重对齐、长度不可信时分配前就拒、版本不认识时精确跳过
    ${CMAKE_SOURCE_DIR}/src/05主从/LinkFrame.h
    ${CMAKE_SOURCE_DIR}/src/05主从/LinkFrame.cpp
    # 20260913 ZJH HC6-T3：消息集。控制消息用 UTF-8 JSON（抓包就能看懂），只有 ImageChunk
    # 走二进制（像素 base64 要膨胀三分之一）。解码一律「返回 false + 给原因」，
    # 不靠 Qt 的静默退化——那会让类型写错的报文变成合法但全零的命令
    ${CMAKE_SOURCE_DIR}/src/05主从/LinkMessage.h
    ${CMAKE_SOURCE_DIR}/src/05主从/LinkMessage.cpp
    # 20260913 ZJH HC6-T4：主从会话（握手、心跳、退避重连）。传输是注入的接口，
    # 本文件不依赖 04通信——会话不该关心字节从 TCP 还是串口来，而且用例用替身就能造出
    # 真 socket 上最难造的「连不上」「写一半断了」，不占端口、不靠时序
    ${CMAKE_SOURCE_DIR}/src/05主从/LinkSession.h
    ${CMAKE_SOURCE_DIR}/src/05主从/LinkSession.cpp
    # 20260913 ZJH HC6-T5：工位执行器。「单机是主从的特例」那句话在代码里的落点——
    # 主机侧调度只认 IStationExecutor，本机走 LocalExecutor（一行网络代码都没有），
    # 远程走 RemoteExecutor；StationDef::strExecutor 的 "local" / "slave:<名字>" 就是选哪一个
    ${CMAKE_SOURCE_DIR}/src/05主从/IStationExecutor.h
    ${CMAKE_SOURCE_DIR}/src/05主从/LocalExecutor.h
    ${CMAKE_SOURCE_DIR}/src/05主从/LocalExecutor.cpp
    ${CMAKE_SOURCE_DIR}/src/05主从/RemoteExecutor.h
    ${CMAKE_SOURCE_DIR}/src/05主从/RemoteExecutor.cpp
    # 20260913 ZJH HC6-T6：从机代理。收命令、派给本机工位、送回结果，断网时缓着重连后补发。
    # 缓冲是有界环 + 丢最旧 + **丢了多少随心跳上报**——主机知不知道有洞是两件完全不同的事
    ${CMAKE_SOURCE_DIR}/src/05主从/SlaveAgent.h
    ${CMAKE_SOURCE_DIR}/src/05主从/SlaveAgent.cpp
    # 20260913 ZJH HC6-T7：时钟偏移估计（四时间戳往返法）。只报偏移**绝不动本机时钟**——
    # 本进程所有耗时测量都建立在单调时钟上，拨一下就让那些数全部失真一次
    ${CMAKE_SOURCE_DIR}/src/05主从/TimeSync.h
    ${CMAKE_SOURCE_DIR}/src/05主从/TimeSync.cpp
    # 20260914 ZJH HC7-T1：方案里的 link 段。纯解析不碰网络；**没有这个段就是单机**，
    # 既有方案一个字不改、行为完全不变
    ${CMAKE_SOURCE_DIR}/src/05主从/LinkConfig.h
    ${CMAKE_SOURCE_DIR}/src/05主从/LinkConfig.cpp
    # 20260914 ZJH HC7-T2：一条链路一条线程（架构文档 §9）。本目录**唯一起线程的东西**——
    # socket 有线程亲和，只许在首次 open 的那条线程上碰；传输因此是在工作线程上现造的
    ${CMAKE_SOURCE_DIR}/src/05主从/LinkWorker.h
    ${CMAKE_SOURCE_DIR}/src/05主从/LinkWorker.cpp
    # 20260914 ZJH HC8-T1：线级件号源（架构文档 §8.6，用户裁定走 PLC 件号寄存器）。
    # 与通讯线的 CommTrigger 分得开：那个是「报文转软触发、逐工位」，这个是「读寄存器、
    # 出线级件号」；本类只认 abi::ICommAccess，**不依赖 04通信**，约束 ① 仍然成立
    ${CMAKE_SOURCE_DIR}/src/05主从/PlcPartSource.h
    ${CMAKE_SOURCE_DIR}/src/05主从/PlcPartSource.cpp
    # 20260914 ZJH HC9：硬触发从机的件号发号器（架构文档 §8.6）。纯头文件，带锁——
    # next() 在相机回调线程上调、setBase() 在链路线程上调
    ${CMAKE_SOURCE_DIR}/src/05主从/PartSequencer.h
    DisplayPack.h
    DisplayPack.cpp
    RunRecord.h
    StationRunner.h
    StationRunner.cpp
    RuntimeStats.h
    Solution.h
    Solution.cpp
    # 20261015 ZJH Q13c 方案接口：开放参数与结果（节点上的开放标记、收齐、核对、位号、运行时抄值；纯逻辑，见 TestSolutionInterface）
    ExposeTypes.h
    SolutionInterface.h
    SolutionInterface.cpp
    # 20261014 ZJH Q10c-T1 采集序列的模型与校验（MERLIC v2 序列文件 + Io / SetLight 扩展；方案 acquisition 段）
    AcqSequence.h
    AcqSequence.cpp
    # 20260927 ZJH ②-V1：方案 / 流程 / 配方文件的格式版本（比程序新就拒绝）
    FileFormat.h
    FileFormat.cpp
    # 20260927 ZJH ②：节点参数引用的编辑期体检（画布角标、属性面板、应用前确认、装载日志共用）
    NodeRefCheck.h
    NodeRefCheck.cpp
    # 20260914 ZJH M1-T2（D4：方案编号制）：方案库的纯逻辑层——扫目录、读名片、定编号。
    # recipeNo 是上位机换型号与方案的一一对应关系，答错一个数产线就拿错配方测错件；
    # 判据摘出来才测得住重号与"新增方案不许挤走别人的号"这两条（见 TestRecipeCatalog.cpp）
    RecipeCatalog.h
    RecipeCatalog.cpp
    # 20260914 ZJH M1-T2：换型编排与回滚。含 Q_OBJECT。停机/装配/启动三件事由组合根以回调注入
    # （本类不认识 SolutionAssembler），于是回滚这条几乎撞不到的路径可以被完整单测
    RecipeManager.h
    RecipeManager.cpp
    RecipeDoc.h
    RecipeDoc.cpp
    # 20261109 ZJH CPK 统计 P1：统计项（工位 extra）与规格（配方 extra）的数据层，见 TestCpk.cpp
    CpkConfig.h
    CpkConfig.cpp
    # 20261105 ZJH P6 评审 3：对位 Mark 定位节点参数的认主（locatorOf）与按类型暂存（locatorStash）——改表换类型、合成配方后共用
    LocatorParams.h
    LocatorParams.cpp
    # 20261103 ZJH 退役算子的装载期迁移（用户 11-03「位置修正整个删掉」：老方案里的位置修正摘掉、前后接上；见 TestRetiredTools.cpp）
    RetiredTools.h
    RetiredTools.cpp
    # 20261102 ZJH 第 3 刀 P1（U2 删 BV / D1）：老方案的 BV 粗定位节点装载时换成形状匹配（训练输入带过去，要重新训练）
    LegacyLocate.h
    LegacyLocate.cpp
    # 20261102 ZJH 第 3 刀 P3（U2 删 BV / D2）：老方案通信段里基恩士上位链路的 BV 口径（pcLinkBv）装载时换成普通上位链路（pcLink）
    LegacyComm.h
    LegacyComm.cpp
    # 20261102 ZJH 第 3 刀（U2 删 BV）：老方案的 BV 对位配置段（align）装载时拿掉，点名它当年请来拍照、如今没人触发的位置工位
    LegacyAlign.h
    LegacyAlign.cpp
    # 20261011 ZJH Q2c-T4 模板版本库（每条模板条目一份清单：版本快照、文件指纹、最近一次回测；见 TestTemplateVersions.cpp）
    模板版本/TemplateVersions.h
    模板版本/TemplateVersions.cpp
    # 20261012 ZJH Q5 easyTouch 式取样与一键调优（卡尺、找圆、拟合直线；纯 HALCON，不碰界面；见 TestTouchSample / TestTouchContract）
    取样/TouchSample.h
    取样/TouchSample.cpp
    # 20261021 ZJH Q16b 取样补齐：斑点 / 三个匹配（TouchObjects）、一维码 / 二维码 / OCR（TouchReaders）；内部件 TouchInternal.h（见 TestTouchObjects / TestTouchReaders）
    取样/TouchInternal.h
    取样/TouchObjects.cpp
    取样/TouchReaders.cpp
    # 20261021 ZJH Q16c-P2 教颜色（颜色识别的取样；颜色模型在 abi/ColorClasses.h，与插件共用）
    取样/TouchColor.cpp
    # 20261026 ZJH P2-d1 按形状把 ROI 在参考系与这一帧之间换算（编辑器画框 / 摆柄与取样共用；见 TestRoiBase）
    取样/RoiBase.h
    取样/RoiBase.cpp
    # 20261012 ZJH Q6 精度体检核心（九步目录、适用性、阈值、结果与报告；金样指标与比对；3σ、拟合圆、步进线性度；纯逻辑，见 TestPrecisionCheck）
    体检/PrecisionCheck.h
    体检/PrecisionCheck.cpp
    体检/GoldenSample.h
    体检/GoldenSample.cpp
    体检/PrecisionMath.h
    体检/PrecisionMath.cpp
    # 20260913 ZJH M5：标定与物理单位（A-19）。CalibTable 是 abi::ICalibView 的唯一实现，
    # 也是 <工位>.calib.json 的唯一读写方，运行期每个工位注入一个；求解在 CalibSolver 里，只在向导与单测跑
    CalibTable.h
    CalibTable.cpp
    # 20261111 ZJH P4：一个工位全部相机的标定 + 节点 → 来源相机的静态解析（产线 StationRunner / 本地试跑 / 界面共用）
    CalibSet.h
    CalibSet.cpp
    # 20260913 ZJH M5 P2：标定求解器。与承载分家——求解只在向导与单测跑（一年几次），
    # 却要拖进标定板检测与多姿态非线性优化，不该出现在每个工位都要 new 一份的生产路径上
    CalibSolver.h
    CalibSolver.cpp
    # 20260913 ZJH M5-T2 Q1：标定质量评估。回答「这套标定能保证多少微米」，
    # 与求解器给的重投影残差（「拟合得多好」）不是一回事
    CalibQuality.h
    CalibQuality.cpp
    # 20260913 ZJH M5-T2 Q3：采点会话。存在的理由只有一条——**指得出是哪一个点采错了**
    #（留一法：逐个拿掉重解，看总残差改善多少）。界面归 UI 会话，本类只出模型与诊断
    CalibPointSession.h
    CalibPointSession.cpp
    # 20260913 ZJH M5-T2 Q4：DataMatrix 编码棋盘格检测。码给绝对身份（板拍不全/转 90° 也不含糊），
    # 鞍点给亚像素精度，两者合成「像素 ↔ 板坐标」点对喂 HALCON 的自定义标定物
    CalibCodedBoard.h
    CalibCodedBoard.cpp
    # 20261107 ZJH 无码规则板检测：棋盘格 / 对称圆点 / 非对称圆点（AlignSim 的板，现场用）。纯 HALCON + 自己的网格认定，
    # 检测结果与编码板同一结构，求解走同一条自定义标定物路
    CalibGridBoard.h
    CalibGridBoard.cpp
    # 20261108 ZJH T3：内置板描述文件（HALCON 官方标定板的 22 个 .descr / .cpd 随软件发、拷到 exe 旁 calib/；老路径 ${HALCONROOT}/calib/<名> 映射到内置）
    CalibPlateFiles.h
    CalibPlateFiles.cpp
    ${QZ_ENGINE_DIR}/HalconEngine.h
    ${QZ_ENGINE_DIR}/HalconEngine.cpp
    ${QZ_CAMERA_DIR}/ICamera.h
    ${QZ_CAMERA_DIR}/FrameQueue.h
    ${QZ_CAMERA_DIR}/FrameBuilder.h
    ${QZ_CAMERA_DIR}/FrameBuilder.cpp
    ${QZ_CAMERA_DIR}/SimCamera.h
    ${QZ_CAMERA_DIR}/SimCamera.cpp
    ${QZ_CAMERA_DIR}/CameraPluginHost.h
    ${QZ_CAMERA_DIR}/CameraPluginHost.cpp
    ${QZ_CAMERA_DIR}/CameraSpec.h
    ${QZ_CAMERA_DIR}/CameraSpec.cpp
    ${QZ_CAMERA_DIR}/PluginCamera.h
    ${QZ_CAMERA_DIR}/PluginCamera.cpp
    # 20260929 ZJH M9 C5：通用 GenICam 相机（内置，走 HALCON 采集接口），见设计 §1「C5 细化」
    ${QZ_CAMERA_DIR}/HalconAcqCamera.h
    ${QZ_CAMERA_DIR}/HalconAcqCamera.cpp
    # 20260929 ZJH M9 C6a：IO 卡与光源控制器（C 接口、插件宿主、设备包装类），见设计 §1「C6 细化」
    ${QZ_CAMERA_DIR}/PluginDllLoader.h
    ${QZ_CAMERA_DIR}/PluginDllLoader.cpp
    ${QZ_CAMERA_DIR}/IoAbi.h
    ${QZ_CAMERA_DIR}/IoPluginHost.h
    ${QZ_CAMERA_DIR}/IoPluginHost.cpp
    ${QZ_CAMERA_DIR}/IoDevice.h
    ${QZ_CAMERA_DIR}/IoDevice.cpp
    # 20261014 ZJH Q11b-T1：运动控制器（C 接口、插件宿主、设备包装类），见设计 docs/superpowers/specs/2026-10-14-quartz-q11b-motion-plugins-design.md
    ${QZ_CAMERA_DIR}/MotionAbi.h
    ${QZ_CAMERA_DIR}/MotionPluginHost.h
    ${QZ_CAMERA_DIR}/MotionPluginHost.cpp
    ${QZ_CAMERA_DIR}/MotionDevice.h
    ${QZ_CAMERA_DIR}/MotionDevice.cpp
    # 20260929 ZJH M9 C6b：三色塔灯 + 蜂鸣（经 IO 输出，报警压过运行 / 停机）
    ${QZ_CAMERA_DIR}/TowerLight.h
    ${QZ_CAMERA_DIR}/TowerLight.cpp
    ${QZ_CAMERA_DIR}/AcquisitionWorker.h
    ${QZ_CAMERA_DIR}/AcquisitionWorker.cpp
    ${QZ_CAMERA_DIR}/CameraSupervisor.h
    ${QZ_CAMERA_DIR}/CameraSupervisor.cpp
)
# 20260913 ZJH HC6-T1：05主从 的头文件也要能被找到（PartAggregator.h 编进本库，
# 用例与将来的主机主循环都要 include 它）
target_include_directories(quartz_vision PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${QZ_ENGINE_DIR} ${QZ_CAMERA_DIR} ${CMAKE_SOURCE_DIR}/src/05主从 ${CMAKE_CURRENT_SOURCE_DIR}/模板版本
                           ${CMAKE_CURRENT_SOURCE_DIR}/取样   # 20261012 ZJH Q5：取样模块的头文件
                           ${CMAKE_CURRENT_SOURCE_DIR}/体检)   # 20261012 ZJH Q6：精度体检核心的头文件
# 20260930 ZJH 合 main：表达式引擎与计算规则搬进 abi（quartz_abi.dll），内核经 PUBLIC 链接的 quartz_abi 拿到，不再私自包含检测工具的公共目录
target_link_libraries(quartz_vision PUBLIC quartz_abi Qt6::Core)
# 20261005 ZJH BetterVision 对位复刻 P1-1：对位数学库 quartz_align_math（纯 C++20 标准库，不链 Qt / HALCON）
add_subdirectory(对位)
# 20261010 ZJH Q1 装配工艺引擎底座：quartz_assembly（装配工位定义、主干生成、引擎变量、运行时、内置工步、触发中枢、运动输出）。
# 设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md；链 quartz_vision（流程、工位）与 quartz_align（位置端口、字读写接口）
add_subdirectory(装配)
# 20261015 ZJH Q13 运行时与流程集成：quartz_runtime（产线状态与命令、产线运行时、产线控制块）。
# 设计 docs/superpowers/specs/2026-10-15-quartz-q13a-line-runtime-design.md；链 quartz_vision（RecipeManager、底座）
add_subdirectory(运行时)
