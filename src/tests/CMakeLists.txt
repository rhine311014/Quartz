find_package(doctest CONFIG REQUIRED)
# 20260905 ZJH S2-b Task 3：TestAlarmBridge.cpp 用 QSignalSpy 验证跨线程投递；顶层 CMakeLists.txt 只找了
# Core/Gui/Widgets（quartz.exe 本身用不到 Test 模块），Test 组件只有测试目标需要，单独在这里找，
# 不逼主程序也背上这个依赖。Qt6 的 find_package 允许对同一个包分次要不同组件，两次调用会合并
find_package(Qt6 REQUIRED COMPONENTS Test)
# 20260913 ZJH M4-P1：Qt6::Network 也要在**本目录**再找一次。
# quartz_comm 已经 PUBLIC 链了它，所以编译与链接本来就通；但下面拷 DLL 用的
# $<TARGET_FILE:Qt6::Network> 是裸生成表达式，它要求这个**导入目标在本目录作用域可见**，
# 而 find_package 建的导入目标默认只在调用它的那个目录及其子目录里可见，不随
# target_link_libraries 的 PUBLIC 传递。少了这一行，配置期就报「Error evaluating
# generator expression: $<TARGET_FILE:Qt6::Network>」——踩过一次
find_package(Qt6 REQUIRED COMPONENTS Network)

add_executable(quartz_tests
    TestMain.cpp
    TestSmoke.cpp
    TestClockPaths.cpp
    TestSpscRingQueue.cpp
    TestBoundedQueue.cpp
    # 20260913 ZJH HC1-T1：延迟分桶直方图。四种分布（均匀/对数正态/双峰/长尾）与离线排序逐一比对——
    # 产线延迟是双峰加长尾，这正是不用 P² 估计而用分桶的理由（HC1 设计 §3.1）
    TestLatencyHistogram.cpp
    # 20260913 ZJH HC1-T2：进程内存与系统物理内存查询。判据是「分配 200 MB 后私有提交真的涨了」，
    # 而不是「函数返回了非零」——后者连把 KB 当字节这种单位错都抓不住
    TestProcMemory.cpp
    # 20260913 ZJH HC1-T4：池块公式与装配期内存闸门。三条公式判据里有一条**故意钉住旧公式不够用**——
    # 它是回归护栏，将来谁把公式改回 base+2N+2，那条会立刻炸（U1-c 延后项 M-8）
    TestPoolBudget.cpp
    TestObjectPool.cpp
    TestByteBlockPool.cpp
    TestLogger.cpp
    TestWatchdog.cpp
    TestWorkerHost.cpp
    TestCrashGuard.cpp
    TestAbi.cpp
    TestParamSet.cpp
    TestResultTable.cpp
    TestPluginHost.cpp
    TestFlow.cpp
    TestFlowEngine.cpp
    TestDisplayPack.cpp
    TestStationRunner.cpp
    TestSolution.cpp
    TestTemplatePlugin.cpp
    TestImageSource.cpp
    TestJudge.cpp
    TestShapeMatch.cpp
    TestShapeMatchGenericApi.cpp
    TestShapeMatchMask.cpp
    TestShapeMatchMulti.cpp
    TestRegionEdit.cpp
    # 20260908 ZJH SM Task 10：评测纯逻辑——配置解析/合成真值/CSV 与汇总报告
    TestEvalCore.cpp
    # 20260908 ZJH SM Task 11：评测端到端——经典/通用引擎跑合成用例，检出率与误检门槛
    TestEvalRunner.cpp
    # 20260909 ZJH T2 P1：基准系点变换口径判定——两条独立判据（AffineTransContourXld 落点、旋转 180° 的地面真值）
    TestBaseTransform.cpp
    # 20260913 ZJH A4-T2/T3：SIMD 三档运行时分发。守两条不变量——生效档位绝不高于探测档位
    # （高于就意味着会在不支持的机器上执行宽指令），以及三档内核结果**逐位**相等（整数累加，不给容差）
    TestSimdDispatch.cpp
    # 20260912 ZJH A2-T1：亚像素精度评测台。真值由 SyntheticEdge.h 解析渲染（阶跃 + 高斯 PSF + 像元面积积分）
    # 精确给出，不靠另一套算法反推；系统偏差与重复性分开判，门槛留实测值 1.5–3 倍余量并各自注了实测数
    TestSubpixelAccuracy.cpp
    TestCaliper.cpp
    TestFindCircle.cpp
    TestBlob.cpp
    TestGray.cpp
    TestFitLine.cpp
    TestGeoCalc.cpp
    # 20260913 ZJH M2-T1：位置修正。四组判据——像素口径（基准把参考点精确映到当前点，含 180° 姿态）、
    # 三种来源与判定、端到端（图旋转后下游卡尺 ROI 跟随，含不接基准的分辨力自证）、参数校验与错误路径
    TestFixture.cpp
    # 20260913 ZJH M6a：预处理五段流水。重点两条——帧平均按约 √N 压低噪声（自研 SIMD 内核的生产消费者）、
    # 各段与直接调 HALCON 的结果逐字节相同（挡参数传错，尤其中值的边长→半径换算与形态学的 (高,宽) 参数序）
    TestPreprocess.cpp
    # 20260913 ZJH M6a：几何校正。核心判据是计划写明的「圆环展开后卡尺量宽」——展开图上量到的壁厚
    # 必须等于「真实壁厚 × 径向放大倍数」，并用改放大倍数的对照证明这条不是巧合
    TestRectify.cpp
    TestBarCode.cpp
    TestDataCode.cpp
    TestOcr.cpp
    # 20260906 ZJH T1 终审修复波 F（延后项 ⑤ 落地）：参数不变量回归，守 Ruling 18 两级 validate 钳制的坑
    # 与 Enum 默认值不在表内会让算子加载即失败——遍历全部已登记算子的 paramSpecs()，不针对单个算子
    TestParamSpecInvariants.cpp
    TestSimCamera.cpp
    TestCameraAbi.cpp
    TestCameraPluginHost.cpp
    TestCameraSpec.cpp
    TestPluginCamera.cpp
    TestAcquisitionWorker.cpp
    TestCameraSupervisor.cpp
    TestHikCamera.cpp
    TestHeadless.cpp
    TestSignalBridge.cpp
    TestDisplayThrottle.cpp
    TestViewGeometry.cpp
    TestSolutionAssembler.cpp
    TestRuntimeStats.cpp
    TestTriggerWiring.cpp
    TestPropertyModel.cpp
    TestAlarmBridge.cpp
    TestSoakVerdict.cpp
    # 20260906 ZJH U1-a Task 1：主题引擎令牌表 + QSS 生成 + 深浅切换/持久化用例
    TestTheme.cpp
    TestAppSettings.cpp
    # 20260906 ZJH U1-a Task 2：工具目录（类型名→中文名/类别/类别色）与检查项行生成（五列文本+行状态）用例，纯数据/纯函数
    TestToolCatalog.cpp
    TestCheckItemRows.cpp
    # 20260907 ZJH U1-b Task 1：Solution::replaceFlow 整段替换工位流程——校验通过才替换/置脏/回调，无效流程原方案不变
    TestSolutionReplaceFlow.cpp
    # 20260907 ZJH U1-b Task 2：FlowCanvasModel 纯模型——去重命名/缺省参数/成环拒绝/删节点连带删边/自动布局
    TestFlowCanvasModel.cpp
    # 20260907 ZJH U1-c Task 1：gridShape 工位数→行列映射 + StepGate 逐帧步进状态机，两段纯 QtCore 逻辑
    TestGridShape.cpp
    TestStepGate.cpp
    # 20260908 ZJH U1-d Task 2：LocalFlowRunner——本地执行器工作线程跑草稿流程、按拓扑键缓存实例、
    # 相机来源无帧报错、stopAfter、源图回填、异步 start/finished 用例
    TestLocalFlowRunner.cpp
    # 20260909 ZJH U1-d Task 3 修复轮 1（I1 附带）：节点卡「运行到此」▶ 热区的几何契约——runButtonRect() 是
    # static 纯函数（不碰图元状态、不需要 QGuiApplication），是 mousePressEvent/mouseReleaseEvent/paint 三处
    # 共用的唯一判据，改歪了三处会一起走样且不报编译错误。文件头注释写明了为何只测几何、不测事件
    TestNodeItemHitZone.cpp
    # 20260909 ZJH U1-d Task 4：NodeSetupController（训练链/掩模-负区域会话/检视/ROI 收放）——视图依赖走
    # ISetupView 假实现，控制器不碰任何部件，本测试进程只有 QCoreApplication 也能跑
    TestNodeSetupController.cpp
    # 20260909 ZJH U1-d Task 7（终审 m4）：LocalRunHint 三函数——编辑器与节点设置窗口共用的那句提示。
    # 守 Ruling 6 的措辞分野（整条试跑才写 OK/NG，「运行到此」一律只报事实）、异常节点只列第一个、
    # bOfferUnfreeze 的尾句。纯 QtCore + vision，无部件依赖
    TestLocalRunHint.cpp
    # 20260909 ZJH U1-e A：工位取图来源的唯一判据（纯函数）与文件来源工位的内部节拍器（std::thread，不依赖 Qt 事件循环）
    TestStationFrameSource.cpp
    TestFrameClock.cpp
    # 20260909 ZJH U1-e B：loadTemplateArtifacts——模板资产读取的唯一实现（「检视」链与模板浏览窗共用）。
    # 用真算子训练一份模型再读回来，钉住 stem 规则/缺键校验/轮廓平移；本身也是"不依赖 QWidget"那条约束的回归保护
    TestTemplateArtifacts.cpp
    # 20260903 ZJH 终审 I4/I6：装配器的热更新接线与共用相机冲突要在进程内真跑（不是起 quartz.exe 看输出），
    # 而 SolutionAssembler.cpp 属于 quartz 这个可执行目标、没有独立库可链，只能把这一个源文件也编进测试。
    # main.cpp / HeadlessRunner.cpp 的符号一个都用不上，不要编进来——那会把 main() 与 doctest 的 main 撞在一起
    ${CMAKE_SOURCE_DIR}/src/10应用/SolutionAssembler.cpp
    # 20260905 ZJH S2-b Task 5：soakVerdict() 是纯函数（不依赖 Qt 事件循环/相机/工位任何运行期对象），同理
    # 属于 quartz 可执行目标却没有独立库可链，跟 SolutionAssembler.cpp 一样直接把源文件编进测试目标
    ${CMAKE_SOURCE_DIR}/src/10应用/SoakVerdict.cpp
    # 20260908 ZJH SM Task 10：EvalConfig/EvalSynth/EvalReport 是纯函数（无 Qt 事件循环/相机/工位依赖），
    # 同样属于 quartz 可执行目标却没有独立库可链，跟上面两个源文件一样直接把源文件编进测试目标
    ${CMAKE_SOURCE_DIR}/src/10应用/评测/EvalConfig.cpp
    ${CMAKE_SOURCE_DIR}/src/10应用/评测/EvalSynth.cpp
    ${CMAKE_SOURCE_DIR}/src/10应用/评测/EvalReport.cpp
    # 20260908 ZJH SM Task 11：EvalEngine（经典内联 HALCON 分类算子 + 通用真插件包装）与 EvalRunner（主循环）同理直接编源文件
    ${CMAKE_SOURCE_DIR}/src/10应用/评测/EvalEngine.cpp
    ${CMAKE_SOURCE_DIR}/src/10应用/评测/EvalRunner.cpp
)
# 20260903 ZJH 上面那一个源文件的 #include "SolutionAssembler.h" 要找得到；其余头文件目录（vision/相机/abi/底座、Qt）
# 由 quartz_ui 的 PUBLIC 链接一路传递过来，不必再列
target_include_directories(quartz_tests PRIVATE ${CMAKE_SOURCE_DIR}/src/10应用 ${CMAKE_SOURCE_DIR}/src/10应用/评测)
# 20260903 ZJH 改链 quartz_ui：本任务新增的 SignalBridge/运行画面窗口类编进这个静态库，quartz_vision/quartz_abi/
# quartz_foundation 的头文件目录、Qt6::Core 经它的 PUBLIC 链接依次传递过来，不必再单独列；Qt6Widgets 的 DLL
# 由下面 quartz 目标的 POST_BUILD 拷到同一输出目录，add_dependencies(quartz_tests quartz) 保证先于测试构建完成
# 20260913 ZJH M4-P1：加链 quartz_comm（通信层静态库）。它 PUBLIC 链了 Qt6::Network，
# 头文件目录也经 PUBLIC 传过来，所以用例里 #include "TcpClientTransport.h" 不必再列路径
target_link_libraries(quartz_tests PRIVATE quartz_ui quartz_comm doctest::doctest Qt6::Core Qt6::Test)
add_test(NAME quartz_tests COMMAND quartz_tests)

# 20260902 ZJH 把 Qt6Core 的 DLL 拷到 exe 旁边：双击、ctest、脚本都不依赖 PATH
add_custom_command(TARGET quartz_tests POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:Qt6::Core>
        $<TARGET_FILE_DIR:quartz_tests>)
# 20260905 ZJH S2-b Task 3：QSignalSpy 所在的 Qt6::Test 也是共享库，同一个理由再拷一份
add_custom_command(TARGET quartz_tests POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:Qt6::Test>
        $<TARGET_FILE_DIR:quartz_tests>)

# 20260903 ZJH 无头测试要跑 quartz.exe：quartz_tests 只声明链接 quartz_vision，构建期不会自动把 quartz 这个可执行目标编出来，
# 必须显式加编译期依赖，否则单独编 quartz_tests 时 TestHeadless.cpp 会因为找不到 quartz.exe 而 REQUIRE 失败
add_dependencies(quartz_tests quartz)

# 20260903 ZJH 必须放在 add_executable(quartz_tests ...) 之后：plugins/CMakeLists.txt 里的 add_dependencies 才找得到这个目标
add_subdirectory(plugins)
    # 20260913 ZJH M4-P1：TCP 传输层。自带最小回声服务端，不依赖假 PLC 夹具（那个在 P2 才有）——
    # 传输层的判据只有三条：连得上/连不上都给得出带地址的原因、写全再读回（追加语义）、
    # 服务端模式「新连接踢旧」这条架构文档的明文要求
    TestTransport.cpp
    # 20260913 ZJH M4-P1：收发流水。三条判据各照一个设计选择——环满丢最旧（排障看的是最近发生了什么）、
    # 计数器统计全部而不受环容量影响、clear() 只清流水不清计数器
    TestCommMonitor.cpp
    # 20260913 ZJH M4-P1：主站通道。照通道自己的四件事（与协议无关，用替身协议）——跨线程编组、
    # 半包拼齐、**超时只断连不重发**（用「服务端只收到一次请求」钉住）、断线后退避自愈
    TestMasterChannel.cpp
    # 20260913 ZJH M4-P2：Modbus TCP。报文**逐字节**钉住手册——往返自洽的用例照不出
    # 「我和别人算得不一样」，而协议长得不一样就完全不通。另照长度字段的差一坑（总长 6+len 不是 7+len）
    TestModbusTcp.cpp
    # 20260913 ZJH M4-P2：三菱 MC 3E。照两处最容易错的——副头之后一律小端（刚写完全大端的
    # Modbus 接着写它最容易顺手写错）、请求数据长算的是「它之后」的字节数。两处都不是往返自洽能照出的
    TestMitsubishiMc3e.cpp
    # 20260913 ZJH M4-P2：基恩士 PC-Link。核心判据是应答数值为**十进制定宽五位**——
    # 当十六进制解会把 00123 读成 291；另有一条专照 toUInt 的基数（前导零不许被当八进制）
    TestKeyencePcLink.cpp
    # 20260913 ZJH M4-P2：自定义 ASCII 模板。两个校验算法用**公认测试向量**钉住而非自洽往返——
    # 自己算自己验照不出「我和对方算得不一样」，而校验算不同就完全不通，且报文肉眼看着全对
    TestAsciiTemplate.cpp
    # 20260913 ZJH M4-P2 收口：假 PLC 夹具 + 三协议端到端。判据是「写进去再读回来，
    # 并从 PLC 那一侧 peek 核对」而不是回声——回声式假设备会让编码与解码一起错却照样对上
    FakePlc.h
    FakePlc.cpp
    TestFakePlcLoop.cpp
    # 20260913 ZJH M4-P1：TCP 传输层。自带最小回声服务端，不依赖假 PLC 夹具（那个在 P2 才有）——
    # 传输层的判据只有三条：连得上/连不上都给得出带地址的原因、写全再读回（追加语义）、
    # 服务端模式「新连接踢旧」这条架构文档的明文要求
    TestTransport.cpp
    # 20260913 ZJH M4-P1：收发流水。三条判据各照一个设计选择——环满丢最旧（排障看的是最近发生了什么）、
    # 计数器统计全部而不受环容量影响、clear() 只清流水不清计数器
    TestCommMonitor.cpp
    # 20260913 ZJH M4-P1：主站通道。照通道自己的四件事（与协议无关，用替身协议）——跨线程编组、
    # 半包拼齐、**超时只断连不重发**（用「服务端只收到一次请求」钉住）、断线后退避自愈
    TestMasterChannel.cpp
    # 20260913 ZJH M4-P2：Modbus TCP。报文**逐字节**钉住手册——往返自洽的用例照不出
    # 「我和别人算得不一样」，而协议长得不一样就完全不通。另照长度字段的差一坑（总长 6+len 不是 7+len）
    TestModbusTcp.cpp
    # 20260913 ZJH M4-P2：三菱 MC 3E。照两处最容易错的——副头之后一律小端（刚写完全大端的
    # Modbus 接着写它最容易顺手写错）、请求数据长算的是「它之后」的字节数。两处都不是往返自洽能照出的
    TestMitsubishiMc3e.cpp
    # 20260913 ZJH M4-P2：基恩士 PC-Link。核心判据是应答数值为**十进制定宽五位**——
    # 当十六进制解会把 00123 读成 291；另有一条专照 toUInt 的基数（前导零不许被当八进制）
    TestKeyencePcLink.cpp
    # 20260913 ZJH M4-P2：自定义 ASCII 模板。两个校验算法用**公认测试向量**钉住而非自洽往返——
    # 自己算自己验照不出「我和对方算得不一样」，而校验算不同就完全不通，且报文肉眼看着全对
    TestAsciiTemplate.cpp
    # 20260913 ZJH M4-P1：TCP 传输层。自带最小回声服务端，不依赖假 PLC 夹具（那个在 P2 才有）——
    # 传输层的判据只有三条：连得上/连不上都给得出带地址的原因、写全再读回（追加语义）、
    # 服务端模式「新连接踢旧」这条架构文档的明文要求
    TestTransport.cpp
    # 20260913 ZJH M4-P1：收发流水。三条判据各照一个设计选择——环满丢最旧（排障看的是最近发生了什么）、
    # 计数器统计全部而不受环容量影响、clear() 只清流水不清计数器
    TestCommMonitor.cpp
    # 20260913 ZJH M4-P1：主站通道。照通道自己的四件事（与协议无关，用替身协议）——跨线程编组、
    # 半包拼齐、**超时只断连不重发**（用「服务端只收到一次请求」钉住）、断线后退避自愈
    TestMasterChannel.cpp
    # 20260913 ZJH M4-P2：Modbus TCP。报文**逐字节**钉住手册——往返自洽的用例照不出
    # 「我和别人算得不一样」，而协议长得不一样就完全不通。另照长度字段的差一坑（总长 6+len 不是 7+len）
    TestModbusTcp.cpp
    # 20260913 ZJH M4-P2：三菱 MC 3E。照两处最容易错的——副头之后一律小端（刚写完全大端的
    # Modbus 接着写它最容易顺手写错）、请求数据长算的是「它之后」的字节数。两处都不是往返自洽能照出的
    TestMitsubishiMc3e.cpp
    # 20260913 ZJH M4-P2：基恩士 PC-Link。核心判据是应答数值为**十进制定宽五位**——
    # 当十六进制解会把 00123 读成 291；另有一条专照 toUInt 的基数（前导零不许被当八进制）
    TestKeyencePcLink.cpp
    # 20260913 ZJH M4-P1：TCP 传输层。自带最小回声服务端，不依赖假 PLC 夹具（那个在 P2 才有）——
    # 传输层的判据只有三条：连得上/连不上都给得出带地址的原因、写全再读回（追加语义）、
    # 服务端模式「新连接踢旧」这条架构文档的明文要求
    TestTransport.cpp
    # 20260913 ZJH M4-P1：收发流水。三条判据各照一个设计选择——环满丢最旧（排障看的是最近发生了什么）、
    # 计数器统计全部而不受环容量影响、clear() 只清流水不清计数器
    TestCommMonitor.cpp
    # 20260913 ZJH M4-P1：主站通道。照通道自己的四件事（与协议无关，用替身协议）——跨线程编组、
    # 半包拼齐、**超时只断连不重发**（用「服务端只收到一次请求」钉住）、断线后退避自愈
    TestMasterChannel.cpp
    # 20260913 ZJH M4-P2：Modbus TCP。报文**逐字节**钉住手册——往返自洽的用例照不出
    # 「我和别人算得不一样」，而协议长得不一样就完全不通。另照长度字段的差一坑（总长 6+len 不是 7+len）
    TestModbusTcp.cpp
    # 20260913 ZJH M4-P1：TCP 传输层。自带最小回声服务端，不依赖假 PLC 夹具（那个在 P2 才有）——
    # 传输层的判据只有三条：连得上/连不上都给得出带地址的原因、写全再读回（追加语义）、
    # 服务端模式「新连接踢旧」这条架构文档的明文要求
    TestTransport.cpp
    # 20260913 ZJH M4-P1：收发流水。三条判据各照一个设计选择——环满丢最旧（排障看的是最近发生了什么）、
    # 计数器统计全部而不受环容量影响、clear() 只清流水不清计数器
    TestCommMonitor.cpp
    # 20260913 ZJH M4-P1：主站通道。照通道自己的四件事（与协议无关，用替身协议）——跨线程编组、
    # 半包拼齐、**超时只断连不重发**（用「服务端只收到一次请求」钉住）、断线后退避自愈
    TestMasterChannel.cpp
    # 20260913 ZJH M4-P1：TCP 传输层。自带最小回声服务端，不依赖假 PLC 夹具（那个在 P2 才有）——
    # 传输层的判据只有三条：连得上/连不上都给得出带地址的原因、写全再读回（追加语义）、
    # 服务端模式「新连接踢旧」这条架构文档的明文要求
    TestTransport.cpp
    # 20260913 ZJH M4-P1：收发流水。三条判据各照一个设计选择——环满丢最旧（排障看的是最近发生了什么）、
    # 计数器统计全部而不受环容量影响、clear() 只清流水不清计数器
    TestCommMonitor.cpp
    # 20260913 ZJH M4-P1：TCP 传输层。自带最小回声服务端，不依赖假 PLC 夹具（那个在 P2 才有）——
    # 传输层的判据只有三条：连得上/连不上都给得出带地址的原因、写全再读回（追加语义）、
    # 服务端模式「新连接踢旧」这条架构文档的明文要求
    TestTransport.cpp
# 20260913 ZJH M4-P1：quartz_comm 链了 Qt6::Network，它的 DLL 同理要拷。
# 漏拷的表现是测试进程启动即"找不到 Qt6Network.dll"——与 CLAUDE.md #9 记的 HttpServer 同一类坑
add_custom_command(TARGET quartz_tests POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:Qt6::Network>
        $<TARGET_FILE_DIR:quartz_tests>)
