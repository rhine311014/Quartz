# 20261005 ZJH BetterVision 对位复刻 P1-1：对位数学库（计划 docs/superpowers/plans/2026-10-05-bv-align-p1.md「P1-1」）。
# 只用 C++20 标准库：不链 Qt、不含 HALCON，单测与将来的对位引擎（P1-4）都直接链它。
# 源文件显式列出（不用 GLOB）：新增文件忘了列会在链接期报未解析符号，而 GLOB 会在别人放进来的临时文件上静默编译
add_library(quartz_align_math STATIC
    # 20261005 ZJH 公共类型（含 B 阶段补偿 / 求解 / 输出 / 迭代要用的类型），纯头文件
    数学/AlignTypes.h
    # 20261005 ZJH 角度规范化与平面旋转（S-NUM-01/02/04）
    数学/AlignAngle.h
    数学/AlignAngle.cpp
    # 20261005 ZJH 单应矩阵拟合 / 投影 / 逆投影（S-NUM-06、S-CAL-09）
    数学/AlignHomography.h
    数学/AlignHomography.cpp
    # 20261005 ZJH 平台标定：走位、九点 H、旋转中心、求精、后处理、评价诊断（S-CAL-01…11、13）
    数学/AlignCalib.h
    数学/AlignCalib.cpp
    # 20261005 ZJH 像素 ↔ 平台、目标轴修正、轴符号、错误码（S-NUM-05/07、S-PIX-01…06、10）
    数学/AlignPixelToPlatform.h
    数学/AlignPixelToPlatform.cpp
    # 20261005 ZJH PLC 数值整数化、指数选择、32 位拆拼（S-REG-08/09、S-FRM-04）
    数学/BvNumeric.h
    数学/BvNumeric.cpp
    # 20261005 ZJH B 阶段：对位求解——产品位姿、分支选择、几何法、垂直模式（S-SOL-01…03）
    数学/AlignSolve.h
    数学/AlignSolve.cpp
    # 20261005 ZJH B 阶段：补偿——补偿号、合成、Mark / 平台 / 混合坐标系、目标补偿（S-OFS-01…06、S-NUM-03）
    数学/AlignOffset.h
    数学/AlignOffset.cpp
    # 20261005 ZJH B 阶段：输出四量 P / C / O / A、a0、超限（S-OUT-01…05）
    数学/AlignOutput.h
    数学/AlignOutput.cpp
    # 20261005 ZJH B 阶段：精度判定与迭代决策（S-ITR-01…05）
    数学/AlignIterate.h
    数学/AlignIterate.cpp
    # 20261011 ZJH Q4：运控平台构型的严格正逆解（UVW 三构型 × 两种滑块、θXY；轴增量、奇点防护）
    数学/AlignStage.h
    数学/AlignStage.cpp
    # 20261006 ZJH P2-1：刚体最小二乘（S-SOL-04 最优化法的内核）
    数学/AlignRigid.h
    数学/AlignRigid.cpp
    # 20261006 ZJH P2-1：自选点编码与解码（S-SOL-06、K-14）
    数学/AlignCustomPoint.h
    数学/AlignCustomPoint.cpp
    # 20261006 ZJH P2-1：scRect 像素化、仿射矩形角点、位置虚拟补角点（S-NUM-09、S-NUM-10）
    数学/AlignAffineRect.h
    数学/AlignAffineRect.cpp
    # 20261006 ZJH P2-1：八字、目标固定补偿、分区域补偿、居中基准的数学部分（S-OFS-07/08/09、S-ITR-07）
    数学/AlignSpecialOffset.h
    数学/AlignSpecialOffset.cpp
    # 20261006 ZJH P2-2b：尺寸复核（CheckMode）的边长 / 夹角与超差判定（S-IN-04、K-24、X-47）
    数学/AlignSizeCheck.h
    数学/AlignSizeCheck.cpp
    # 20261006 ZJH P2-3：虚拟对象 Mark（求偏移 / 回放）与位置虚拟（实拍子集、补角点、标定虚拟拷贝）的几何（S-PIX-09）
    数学/AlignVirtual.h
    数学/AlignVirtual.cpp
)
# 20261005 ZJH 头文件按文件名直接包含（全仓头文件名唯一），所以把 数学/ 作为 PUBLIC include 目录
target_include_directories(quartz_align_math PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/数学)
# 20261005 ZJH 顶层开了 CMAKE_AUTOMOC；本库不链 Qt、没有 Q_OBJECT，显式关掉免得 AutoGen 去找 Qt 版本
set_target_properties(quartz_align_math PROPERTIES AUTOMOC OFF)

# 20261005 ZJH BetterVision 对位复刻 P1-2（B 阶段）：BV 寄存器协议语义层 quartz_align（计划「P1-2」B 部分）。
# 只认自己定义的字读写接口 IBvWordIo，不包含 04 通信的任何头（分层规则：01 不可依赖 04）；接到 04 通道的适配器在组合根与测试里。
# 链 Qt6::Core（QString / QVector 做接口类型）与 quartz_abi（对位引擎 P1-4 经它拿工位与运行时接口）；不链 HALCON
add_library(quartz_align STATIC
    # 20261005 ZJH 字读写接口与失败分类（纯头文件）
    协议/IBvWordIo.h
    # 20261005 ZJH 寄存器地图：双字 / 单字地址表、读块长度、绝对地址区（S-REG-01、02）
    协议/BvRegisterMap.h
    协议/BvRegisterMap.cpp
    # 20261005 ZJH 指令码表：双字 / 单字码、回显码、合帧带轴、结果合帧分支（S-REG-03）
    协议/BvCommandTable.h
    协议/BvCommandTable.cpp
    # 20261005 ZJH P 参数解码：1 起编号与例外、钳位、位置码、拍完即对位码、对位族复用字段（S-REG-05…07）
    协议/BvParamDecode.h
    协议/BvParamDecode.cpp
    # 20261005 ZJH 协议语义：轮询清触发、回复写序、结果码、MMVA、心跳、FCHK 握手（S-HSK、S-MV）
    协议/BvLink.h
    协议/BvLink.cpp
    # 20261005 ZJH BetterVision 对位复刻 P1-3（A 阶段）：对位配置数据模型与持久化（计划「P1-3」数据模型 1–3 条）。
    # 带路径的严格 JSON 读取（点名报错、未知键记账、有限数检查）
    配置/AlignJsonUtil.h
    配置/AlignJsonUtil.cpp
    # 20261005 ZJH 运行数据文件的公共约定：形状、文件头（版本 / 种类）、QSaveFile 原子写
    配置/AlignDataFile.h
    配置/AlignDataFile.cpp
    # 20261005 ZJH 结构配置：方案 align 段（BV 工位、平台、位置 ↔ 工位 / 节点、PLC 形态、平台选项）
    配置/AlignConfig.h
    配置/AlignConfig.cpp
    # 20261005 ZJH 运行数据：品种表 products.json
    配置/AlignProduct.h
    配置/AlignProduct.cpp
    # 20261005 ZJH 运行数据：标定 calib/NNN.json
    配置/AlignCalibRecord.h
    配置/AlignCalibRecord.cpp
    # 20261005 ZJH 运行数据：SearchData search/NNN.json
    配置/AlignSearchData.h
    配置/AlignSearchData.cpp
    # 20261005 ZJH 运行数据的唯一读写方：写时复制快照 + 串行化原子写 + 整套写的目录对换
    配置/AlignDataStore.h
    配置/AlignDataStore.cpp
    # 20261005 ZJH BetterVision 对位复刻 P1-3（B 阶段）：BV 配置导入器（计划「P1-3」导入器）。只用 Qt Core（QXmlStreamReader），不链 Qt6::Xml。
    # 导入报告（导入了什么 / 缺省 / 假缺省 / P1 不执行 / 不支持 / 告警）
    导入/BvImportReport.h
    导入/BvImportReport.cpp
    # 最小 XML 元素树 + 按 BV 缺键规则（必需 / 可选 / 假缺省）取值、点名报错的读取器
    导入/BvXmlTree.h
    导入/BvXmlTree.cpp
    # 公共接口：importDir（只读、内存组装 + 自检）与 commit（旁路写 + 逐工位对换）
    导入/BvConfigImporter.h
    导入/BvConfigImporter.cpp
    # 内部分工：系统级与平台表、工位配置与协议号映射、品种级、标定级
    导入/BvImportInternal.h
    导入/BvImportSystem.cpp
    导入/BvImportWorkstation.cpp
    导入/BvImportJobs.cpp
    导入/BvImportCalib.cpp
    # 20261005 ZJH BetterVision 对位复刻 P1-4（B 阶段）：对位引擎（计划「P1-4」引擎 1–4 条）。每个 BV 工位一条线程（foundation::WorkerHost，
    # 实现随 quartz_abi.dll 导出），BvLink 轮询 → 指令分派 → 执行体 → 回复；只认位置端口接口，不碰 StationRunner / SolutionAssembler
    # 位置端口接口（引擎只认它；生产实现在组合根，用例实现 FakePositionPort）
    引擎/IPositionPort.h
    # 内部错误码（BV ErrType 原值，只进状态与日志）、引擎选项、状态快照
    引擎/AlignEngineTypes.h
    引擎/AlignEngineTypes.cpp
    # 引擎本体：线程与分拍、分派、回复、运行数据与状态
    引擎/AlignEngine.h
    引擎/AlignEngine.cpp
    # 管理族执行体：FRST / FCHK / FSPC / FGSP / FSSV / FGAL / FALL / FGAC / FALC / FGOF / FOFS / FGPO
    引擎/AlignEngineManage.cpp
    # 拍照族执行体：FTGT / FTGC / FOBJ / FOBC / FCNT / FCNO
    引擎/AlignEngineSnap.cpp
    # 20261005 ZJH P1-4（C 阶段）：对位族执行体 FACO / FALG / FAAL / FAAC / FXYA 与拍完即对位（对位计算、MMVA 驱动、迭代闭环）
    引擎/AlignEngineAlign.cpp
    # 20261006 ZJH P2-2a：扩展槽 / 多目标槽、居中基准、分区域补偿与 FMCO / FAFO 执行体
    引擎/AlignEngineP2.cpp
    # 20261006 ZJH P2-2b：跨 PC 目标与 FGTW / FGTP、FGAP / FGTC、FTGG / FOBG、FWLD / FWDR / FGOW、FSPE、FCPI、FPEP / FPCP / FPRN 执行体
    引擎/AlignEngineP2b.cpp
    # 20261006 ZJH P2-2b：尺寸复核（CheckMode）与手动选点的引擎侧；手动选点端口接口（界面实现在 P2-5，用例用替身）
    引擎/AlignEngineCheck.cpp
    # 20261006 ZJH P2-3：FVAS / FVPC、虚拟对象示教、虚拟对象 Mark 回放与位置虚拟补角点的引擎接线
    引擎/AlignEngineVirtual.cpp
    引擎/IManualPickPort.h
    # 20261005 ZJH P1-4（C 阶段）：标定族执行体 FCLB（nMarkType=1 九点 + 求精）/ FCCI
    引擎/AlignEngineCalib.cpp
)
# 20261005 ZJH 头文件按文件名直接包含（全仓头文件名唯一），协议/、配置/、导入/ 与 引擎/ 作为 PUBLIC include 目录；数学/ 经 quartz_align_math 传过来
target_include_directories(quartz_align PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/协议 ${CMAKE_CURRENT_SOURCE_DIR}/配置 ${CMAKE_CURRENT_SOURCE_DIR}/导入
                                               ${CMAKE_CURRENT_SOURCE_DIR}/引擎)
target_link_libraries(quartz_align PUBLIC quartz_align_math quartz_abi Qt6::Core)
# 20261005 ZJH 没有 Q_OBJECT，关掉 AutoMoc 省一趟扫描
set_target_properties(quartz_align PROPERTIES AUTOMOC OFF)
