# 20260918 ZJH 缺省方案的种子策略开关。OFF（缺省）= 只补 exe 旁 recipes/ 里缺的文件，已存在的
# 一律保留（那是用户在界面里配好的现场方案）；ON = 恢复老行为，仓库版强制覆盖，用于"我就是要回到
# 仓库里的缺省方案"这一种情形。定义在这里而不是顶层 CMakeLists——用它的只有本目录这一条 POST_BUILD，
# 而顶层那个文件正被多条线同时改着，能不碰就不碰
option(QUARTZ_FORCE_SEED_RECIPES "构建时用仓库 recipes/ 覆盖 exe 旁的同名方案（缺省 OFF：只补缺失）" OFF)

# 20260903 ZJH 主程序：控制台子系统，无头模式的输出直接进 stdout（S1 切 WIN32 子系统再 AttachConsole）
# 20261110 ZJH 用户 11-10「release 版本不要有后台窗口出现」：Release 改窗口子系统（见下面 target_link_options），
# Debug 仍是控制台子系统——开发夹具与脚本照旧直接看输出
add_executable(quartz
    main.cpp
    # 20260929 ZJH 规范审查 P0-5：覆写 notify 的应用类——界面事件处理里漏出的异常在这里接住，不让整个进程 terminate
    QuartzApplication.h
    QuartzApplication.cpp
    CommandLine.h
    CommandLine.cpp
    HeadlessRunner.h
    HeadlessRunner.cpp
    SoakVerdict.h
    SoakVerdict.cpp
    SolutionAssembler.h
    SolutionAssembler.cpp
    # 20261014 ZJH Q10c-T2 采集序列：帧到达通知（装配器持有）与执行器（通道并行、屏障、延时、回滚；产线设备访问接装配器）
    FrameArrivalBoard.h
    AcqSequenceRunner.h
    AcqSequenceRunner.cpp
    DeviceIoHooks.cpp         # 20260929 ZJH M9 C6d：设备窗口 IO 页的三个钩子（从组合根抽出来好测）
    DeviceMotionHooks.cpp     # 20261014 ZJH Q11b-T5：设备窗口运动页的四个钩子（从组合根抽出来好测）
    DeviceCommHooks.h         # 20261020 ZJH Q15b-P1：设备窗口通讯页的钩子（转换、调宿主、存盘、审计）
    DeviceCommHooks.cpp
    # 20260913 ZJH HC6-T8：主从链路的生产传输绑定。放组合根而不是 05主从——那个目录的
    # 第 ① 条约束是「不依赖 04通信」，方向只能是 10应用 → 05主从
    CommLinkTransport.h
    CommLinkTransport.cpp
    # 20260914 ZJH HC7-T3/T4：主从接线。另起一个类而不是塞进 SolutionAssembler——
    # 那个管「相机 → 本机工位」，这个管「工位在哪台机器上跑」，失败模式与启停顺序都不一样
    LinkAssembler.h
    LinkAssembler.cpp
    # 20261102 ZJH 决定 U2 删 BV：对位接线（AlignAssembler）删除；它里面的通道 → 字读写适配器搬成 ChannelWordIo（装配工位与产线控制服务用）
    ChannelWordIo.h
    ChannelWordIo.cpp
    # 20261006 ZJH 位置端口（拆工位门 + 按请求运行 + 共用相机一帧多站），装配工位经它拍照（20261102 ZJH 原随对位接线而建，删 BV 后只剩装配用）
    AssemblerPositionPort.h
    AssemblerPositionPort.cpp
    # 20261010 ZJH Q1 装配工艺引擎底座：装配工位的组合根接线（虚拟场景、运行时、位置端口、运动输出、触发中枢、PLC 命令字），照 LinkAssembler 另起一类
    AssemblyAssembler.h
    AssemblyAssembler.cpp
    # 20261012 ZJH Q9a-T3：01 装配的一行一问一答 → 04 文本通道（机械手运动输出）
    TextLineIo.h
    TextLineIo.cpp
    # 20261012 ZJH Q6-T7 精度体检的组合根接线（取帧 / 诊断运行 / 拍 Mark / 借还中枢 / 走平台 / 标定残差；拆工位前先停体检）
    PrecisionWiring.h
    PrecisionWiring.cpp
    # 20261015 ZJH Q13a-T2 产线运行时的生命周期步骤：原 main 的 assembleOnly / assembleAndStart 与顶栏、换型两份启动回调收成一份（main 与组合根用例共用）
    LineSteps.h
    LineSteps.cpp
    # 20261015 ZJH Q13a-T4 产线控制服务：机器级配置 config/line_control.json → 自建通道 → 字读写适配器 → 产线控制块（PLC 远程启停复位）
    LineControlService.h
    LineControlService.cpp
    # 20261018 ZJH Q13e-T3 IO 控制线服务：机器级配置 config/line_io.json → 自己开一台 IO 设备（常驻）→ IO 控制线（PLC 经数字 I/O 线启停、准备配方）
    LineIoService.h
    LineIoService.cpp
    # 20261024 ZJH P2-a3 调机态左栏增删工位的组合根那一跳（产线闸 → 改方案 → 清同流程其它配方的参数键 → 重装 → 重铺）
    StationEdit.h
    StationEdit.cpp
    # 20261024 ZJH P2-a5 工位改名的盘上那一层（资产路径 / 配方 / 布局 / 版本清单改写、搬目录、失败整体退回）
    StationRename.h
    StationRename.cpp
    # 20261111 ZJH P4 评审：标定接线里可独立测的几块（标哪台相机 / 存哪个文件 / 复制来源 / 复制审计 / 按相机取像素当量）
    CalibHost.h
    CalibHost.cpp
    # 20261029 ZJH 审核 A6-2：不跟随链接 / 联接点的目录树操作（StationRename 收回源与拷 / 比对前核用；20261102 ZJH 原来共用的 AlignImport 随删 BV 删除）
    # 20261031 ZJH 审核 P3e：TreeNoFollow.h/.cpp 已下沉到 00工程底座（09界面 也要用），经 quartz_foundation 链接，这里不再列
    # 20261020 ZJH Q15a-T2 通讯插件的纯逻辑（机器级配置 config/comm_plugins.json、声明式参数、动作 / 事件 JSON、事件队列、结果仓库）
    CommPluginModel.h
    CommPluginModel.cpp
    # 20261020 ZJH Q15a-T3 通讯插件宿主（发现加载、实例起停、事件扇出、动作排到界面线程、查询快照、受控位）
    CommPluginHost.h
    CommPluginHost.cpp
    # 20261012 ZJH Q8 机台示意的组合根接线（取示意：运行时 / 读盘两条路；改机台设置、导入 DXF 进工位数据目录，记审计）
    AsmMachineWiring.h
    AsmMachineWiring.cpp
    # 20260927 ZJH ③ P2：试跑通信的组合根接线——把 04通信 的 CommDryRun 包成 07适配层 的 ICommDryRun，
    # 外加「试跑真发」用的试跑自有真通道池（只建能主动去连的主站）。两层互不认识，只有组合根同时看得见
    TrialCommAdapter.h
    TrialCommAdapter.cpp
    # 20260927 ZJH ① 结果落库与按条件存图：写库（Qt6::Sql + QSQLITE）、清盘线程、落盘出口。编进 quartz 与测试目标，
    # **不进 quartz_host.dll**——装配器只认 IRunPersist 这个纯虚接口，宿主不注入就不落盘，也就不背 Qt6Sql
    存储/RecordStore.h
    存储/RecordStore.cpp
    存储/DiskJanitor.h
    存储/DiskJanitor.cpp
    # 20260927 ZJH ① P4：落盘出口本体（IRunPersist 的实现；装配器只认接口）与记录导出 CSV
    IRunPersist.h
    存储/PersistService.h
    存储/PersistService.cpp
    存储/RecordExport.h
    存储/RecordExport.cpp
    # 20261011 ZJH Q2c-T6 记录库里最近的生产图（模板制作页回测样本、最近一张 NG 图；只读连接）
    存储/RecentImages.h
    存储/RecentImages.cpp
    # 20261109 ZJH CPK 统计 P1：从记录库读一个工位的逐件检查项值（只读连接、后台线程上调；见 TestCpkRecords.cpp）
    存储/CpkRecords.h
    存储/CpkRecords.cpp
    # 20260908 ZJH SM Task 10：评测纯逻辑
    评测/EvalConfig.h
    评测/EvalConfig.cpp
    # 20260908 ZJH SM Task 10：评测纯逻辑
    评测/EvalSynth.h
    评测/EvalSynth.cpp
    # 20260908 ZJH SM Task 10：评测纯逻辑
    评测/EvalReport.h
    评测/EvalReport.cpp
    # 20260908 ZJH SM Task 11：评测引擎（经典 HALCON classic API 内联 / 通用真插件包装）与主循环
    评测/EvalEngine.h
    评测/EvalEngine.cpp
    评测/EvalRunner.h
    评测/EvalRunner.cpp
)
# 20260925 ZJH A8：程序图标。任务栏、Alt-Tab、资源管理器原先都是通用图标——现场多开几个程序时认不出哪个是 Quartz。
# quartz.rc 里的 IDI_ICON1 是 Qt 的约定名，Windows 平台插件拿它当所有窗口的缺省图标，不用再在代码里设
if(WIN32)
    target_sources(quartz PRIVATE quartz.rc)
endif()
# 20261110 ZJH Release 不带黑色控制台窗口：窗口子系统 + 入口仍是 main（/ENTRY:mainCRTStartup，不用另写 WinMain）。
# QUARTZ_WINDOWS_SUBSYSTEM 让 main.cpp 在从命令行启动时把 stdout / stderr 接回父控制台——无头 / 评测模式的输出不丢；
# 被脚本用管道或「> 文件」接着的输出本来就继承句柄，不受影响
if(MSVC)
    target_link_options(quartz PRIVATE $<$<CONFIG:Release>:/SUBSYSTEM:WINDOWS> $<$<CONFIG:Release>:/ENTRY:mainCRTStartup>)
    target_compile_definitions(quartz PRIVATE $<$<CONFIG:Release>:QUARTZ_WINDOWS_SUBSYSTEM>)
endif()
# 20260908 ZJH SM Task 10：Task 11 的 EvalEngine.cpp 等 main.cpp 侧代码用 #include "EvalConfig.h"（不带 评测/ 前缀），
# 与本目录下既有源文件的 include 习惯一致；把 评测/ 加进 quartz 目标自己的 include 目录，其余头文件目录
# （vision/相机/abi/底座、Qt）由 target_link_libraries 的 PUBLIC 链接传递，不受影响
# 20260927 ZJH ① 结果落库：加本目录——存储/ 下的 PersistService.h 要 #include "IRunPersist.h"（在本目录，不在存储/ 里）
target_include_directories(quartz PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/评测 ${CMAKE_CURRENT_SOURCE_DIR}/存储)
# 20261020 ZJH Q15a：通讯插件的 C 边界（src/12通讯插件/CommAbi.h，纯 C、header-only）
target_include_directories(quartz PRIVATE "${CMAKE_SOURCE_DIR}/src/12通讯插件")
# 20260905 ZJH S2-b Task 5：psapi 给 HeadlessRunner.cpp 的 soak 分支用（GetProcessMemoryInfo 采 RSS，见该文件
# 顶部 <psapi.h> 引入处的注释）；系统库名不带 .lib 后缀，MSVC 链接器自己解析成 psapi.lib
# 20260913 ZJH M4-P4：加链 quartz_comm。SolutionAssembler 按值持有 CommPool（RunContext::pComm 的来源）。
# 它 PUBLIC 链了 Qt6::Network，所以 Qt6Network.dll 也要跟着拷到 exe 旁，见下面 POST_BUILD 那段
# 20260927 ZJH ① 结果落库：加链 Qt6::Sql（写库）。find_package 就在下一行——导入目标是目录作用域的，本目录要自己找一次
find_package(Qt6 REQUIRED COMPONENTS Sql)
target_link_libraries(quartz PRIVATE quartz_ui quartz_vision quartz_comm Qt6::Core Qt6::Widgets Qt6::Sql psapi)
# 20261102 ZJH 第 3 刀 P3：原来链对位库 quartz_align（协议 / 配置 / 引擎）随 BV 删除；ChannelWordIo 用的字读写接口（vision::IWordIo）
# 在 quartz_runtime、位置端口的接口（align::IPositionPort）在 quartz_assembly，下面两行已链；对位数学经 quartz_ui / quartz_assembly 传过来
# 20261010 ZJH Q1 装配工艺引擎底座：装配库（内置工步、运行时、触发中枢、运动输出、虚拟场景；头文件目录经 PUBLIC 传过来）
target_link_libraries(quartz PRIVATE quartz_assembly)
# 20261015 ZJH Q13 运行时与流程集成：quartz_runtime（产线运行时、产线控制块）
target_link_libraries(quartz PRIVATE quartz_runtime)
# 20261102 ZJH 第 3 刀 P3：原来这里给组合根加 06检测工具/00公共 的包含路径（位置端口用 BvImageTransferModel.h），最后一个使用方随 BV 删了，路径一并去掉
# 20260929 ZJH P6a：界面语言的英文译文（resources/i18n/quartz_en.ts）——lrelease 成 .qm、嵌进程序的 :/i18n/（i18n::install 装它；切换重启生效）
find_package(Qt6 REQUIRED COMPONENTS LinguistTools)
# 20260930 ZJH P6g：tools_en.ts = 插件给界面的显示串（上下文 Tools，scripts/i18n.py tools-update 生成），同样 lrelease 进 :/i18n/
qt_add_lrelease(TS_FILES ${CMAKE_SOURCE_DIR}/resources/i18n/quartz_en.ts ${CMAKE_SOURCE_DIR}/resources/i18n/tools_en.ts LRELEASE_TARGET quartz_lrelease
    QM_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/i18n QM_FILES_OUTPUT_VARIABLE QZ_QM_FILES)
qt_add_resources(quartz "quartz_i18n" PREFIX "/i18n" BASE ${CMAKE_CURRENT_BINARY_DIR}/i18n FILES ${QZ_QM_FILES})
# 20260903 ZJH Qt 的三个 DLL 与平台插件拷到 exe 旁：双击、测试、脚本都不依赖 PATH；插件目标名带配置后缀由 Qt 自己处理
add_custom_command(TARGET quartz POST_BUILD
    # 20260913 ZJH H1 P1：Qt6OpenGL.dll / Qt6OpenGLWidgets.dll 一并拷（quartz_ui 链了它们）。
    # 漏拷的表现是 exe 双击即"找不到 Qt6OpenGLWidgets.dll"——与 CLAUDE.md #9 记的 HttpServer 同一类坑
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:Qt6::Core> $<TARGET_FILE:Qt6::Gui> $<TARGET_FILE:Qt6::Widgets> $<TARGET_FILE:Qt6::OpenGL> $<TARGET_FILE:Qt6::OpenGLWidgets> $<TARGET_FILE_DIR:quartz>
    # 20261028 ZJH P3-b：界面图标用 QSvgRenderer（quartz_ui 链了 Qt6::Svg），Qt6Svg.dll 同样拷到 exe 旁
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:Qt6::Svg> $<TARGET_FILE_DIR:quartz>
    COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:quartz>/platforms
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:Qt6::QWindowsIntegrationPlugin> $<TARGET_FILE_DIR:quartz>/platforms
    # 20260903 ZJH S1：仓库里的 recipes/ 拷到 exe 旁（Paths::recipes() 的缺省根），缺省方案随构建走
    # 20260918 ZJH 改为「只补缺失、不覆盖现场」：exe 旁的 recipes/ 同时是用户在界面里配好的方案的存档，
    # 原先的 copy_directory 每次构建都把仓库版无声盖回去——用户 09-17 配好的方案就是这么丢的。
    # 判据与逃生口都在 cmake/QuartzSeedRecipes.cmake 里（构建输出会点名哪些文件被保留、没被覆盖）
    COMMAND ${CMAKE_COMMAND} -DSRC_DIR=${CMAKE_SOURCE_DIR}/recipes -DDST_DIR=$<TARGET_FILE_DIR:quartz>/recipes
            -DFORCE_SEED=${QUARTZ_FORCE_SEED_RECIPES} -P ${CMAKE_SOURCE_DIR}/cmake/QuartzSeedRecipes.cmake)

# 20260913 ZJH M4-P4：Qt6Network.dll 拷到 exe 旁。单开一条 add_custom_command 而不去改上面那条
# 已有的多 DLL 行——那一行正被界面线改着（H1 刚加了 OpenGL 两个），挤进同一行会让按 hunk 提交失效。
# 漏拷的表现是 exe 双击即「找不到 Qt6Network.dll」，与 CLAUDE.md #9 记的 HttpServer 同一类坑
find_package(Qt6 REQUIRED COMPONENTS Network SerialPort)
add_custom_command(TARGET quartz POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:Qt6::Network> $<TARGET_FILE_DIR:quartz>)
# 20260913 ZJH M4 串口切片：Qt6SerialPort.dll 同理，理由见上一条
add_custom_command(TARGET quartz POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:Qt6::SerialPort> $<TARGET_FILE_DIR:quartz>)

# 20260927 ZJH ① 结果落库：Qt6Sql.dll 与 SQLite 驱动插件拷到 exe 旁（sqldrivers/）。单开一条，理由同上面 Network 那条。
# 开发机装了 Qt，驱动能从 Qt 安装目录加载，漏拷也照样跑——现场机器没有 Qt，漏拷的表现是运行时「QSQLITE driver not loaded」，
# 编译期看不出来（与 CLAUDE.md #8/#9 同一类坑）。启动日志会打出已加载的驱动清单
add_custom_command(TARGET quartz POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:Qt6::Sql> $<TARGET_FILE_DIR:quartz>
    COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:quartz>/sqldrivers
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:Qt6::QSQLiteDriverPlugin> $<TARGET_FILE_DIR:quartz>/sqldrivers)

# 20261019 ZJH Q14e（设计 R6）：图片框 / 视图背景图认 jpg——qjpeg 图片格式插件拷到 exe 旁（imageformats/）。PNG / BMP 是 QtGui 内建的、不用插件；
# 开发机从 Qt 安装目录能加载，漏拷也照样跑——现场机器没有 Qt 时 jpg 读不出（同上面 sqldrivers 那一类坑）。没有这个插件目标的 Qt（裁剪过）就不拷
if(TARGET Qt6::QJpegPlugin)
    add_custom_command(TARGET quartz POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:quartz>/imageformats
        COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:Qt6::QJpegPlugin> $<TARGET_FILE_DIR:quartz>/imageformats)
else()
    message(WARNING "Qt6::QJpegPlugin not found: jpg images in picture boxes / view backgrounds will not load on machines without a Qt install")
endif()

# 20261108 ZJH T3：内置板描述文件（HALCON 官方标定板 22 个 .descr / .cpd，resources/calib/）拷到 exe 旁 calib/——标定向导「板描述文件」下拉列的就是它们，
# 方案里记成 ${APPDIR}/calib/<名>。现场机器只装 HALCON 运行时、多半没有 %HALCONROOT%\calib\（用户 11-08「应该是软件内置」）。
# 只读资源、不是现场存档，整目录覆盖拷（与 recipes/ 只补缺失不同）
add_custom_command(TARGET quartz POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/resources/calib $<TARGET_FILE_DIR:quartz>/calib)

# 20261010 ZJH Q1-12 装配引擎性能闸门（设计 §1 验收 3、裁定 Q1-k）：独立小程序，只链装配库（经 PUBLIC 带上 vision / 对位 / abi / QtCore）。
# 主干里的五个条件门是插件（类型 Condition），程序从 exe 旁的 plugins/tools 加载它——加一条依赖，单编本目标也会先把它编出来。
# 结论只在 Release 下作数：cmake --build --preset release --target quartz_asm_bench，然后跑 build/Release/quartz_asm_bench.exe
add_executable(quartz_asm_bench 评测/AsmBench.cpp)
target_link_libraries(quartz_asm_bench PRIVATE quartz_assembly Qt6::Core)
add_dependencies(quartz_asm_bench quartz_tool_condition)
# 20261010 ZJH Qt6Core.dll 拷到 exe 旁（与 quartz_tests 同一个理由：不依赖 PATH 就能跑；Release 版 exe 旁原本没有 Qt 的 DLL）
add_custom_command(TARGET quartz_asm_bench POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:Qt6::Core> $<TARGET_FILE_DIR:quartz_asm_bench>)
