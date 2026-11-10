# 20260902 ZJH 静态库只留值语义件；Logger/Watchdog/CrashGuard/WorkerHost/Paths 的 .cpp 由 ../01视觉内核/abi 编进 quartz_abi.dll，
# 否则每个插件 DLL 里都会各有一份单例（spec §3 回写）；Paths 虽不是单例类，但 s_strRoot 是进程唯一状态，道理一样：
# 留在静态库会被 DLL 与 exe 各链一份，exe 里 setRoot() 改不到 DLL 里 Logger/CrashGuard 读的那份（终审 Ruling 5）。
# 头文件仍在本目录，导出宏见 FoundationExport.h
add_library(quartz_foundation STATIC
    FoundationExport.h
    Foundation.h
    Clock.h
    Paths.h
    SpscRingQueue.h
    BoundedQueue.h
    LatencyHistogram.h
    MeanAccumulator.h   # 20260929 ZJH 规范审查 P0-3：平均耗时累加器（总和 / 个数，不再用整数增量均值）
    # 20260913 ZJH HC3-T1：落盘出口的通用件（有界队列 + 工作线程 + 写函数）。
    # 与显示出口语义相反：队列满**拒绝最新**而不是丢最旧，停机**排空**而不是丢掉——
    # 落盘的每一条都是证据。两条出口共同的铁律是「绝不阻塞提交方」
    AsyncSink.h
    ObjectPool.h
    ByteBlockPool.h
    ByteBlockPool.cpp
    # 20260913 ZJH HC1-T2：ProcMemory.cpp 留在静态库里（不像 Logger/Watchdog 那样挪进 quartz_abi.dll）——
    # 它是**无状态的纯查询**，被 exe 与各插件各链一份也只是多一份同样的代码，
    # 不存在「两份单例状态对不上」那个问题，所以不必付跨 DLL 的代价
    ProcMemory.h
    ProcMemory.cpp
    # 20261014 ZJH Q12a-T3 C1：进程的节能调度设定（无状态，只调系统接口：同 ProcMemory 留在静态库里）
    ProcessQos.h
    ProcessQos.cpp
    # 20261021 ZJH HC13-P1：配置 / 方案文件的原子写（无状态：同 ProcMemory 留在静态库里）
    AtomicFile.h
    AtomicFile.cpp
    # 20261031 ZJH 审核 P3e：不跟随链接 / 联接点的删目录树与找链接（无状态：同 AtomicFile 留在静态库里）。
    # 原在 10应用（审核 A6-2），09界面 也要用而依赖不到组合根，下沉到这里，只此一份
    TreeNoFollow.h
    TreeNoFollow.cpp
    # 20261109 ZJH CPK 统计 P4：CSV 字段转义（无状态：同 TreeNoFollow 留在静态库里）。原在 10应用/存储/RecordExport，
    # 09界面 的统计页导出也要用而依赖不到 10应用，下沉到这里，只此一份（RecordExport.h 里的 quartz::app::csvField 留成转发）
    CsvField.h
    CsvField.cpp
    # 20261021 ZJH HC13-P2：界面线程上的慢等待不冻界面（只被 exe 里的代码调用：留在静态库里）
    ResponsiveWait.h
    ResponsiveWait.cpp
    Logger.h
    Audit.h          # 20260915 ZJH M8-T1：审计上下文（当前用户）。.cpp 同 Logger 编进 quartz_abi.dll——它是进程唯一状态
    Watchdog.h
    LatencyProbe.h   # 20261014 ZJH Q12a-T1：延迟探针（进程唯一状态：.cpp 同 Watchdog 编进 quartz_abi.dll）
    WorkerHost.h
    CrashGuard.h
)
# 20260913 ZJH A4-T2：simd/ 的头文件（CpuFeatures.h、Kernels.h）跟着底座走，源码编进 quartz_abi.dll
# （理由同 Logger 等进程唯一件，见 ../01视觉内核/abi/CMakeLists.txt 的注释）。这里只加搜索路径
# 20260915 ZJH M8-T4：BuildInfo.h 由根 CMakeLists configure 生成到 build/generated，随底座的头文件目录一起传递
target_include_directories(quartz_foundation PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/simd ${CMAKE_BINARY_DIR}/generated)
# 20260913 ZJH HC1-T2：psapi 给 ProcMemory.cpp 用（GetProcessMemoryInfo）。静态库的系统依赖必须传递给
# 所有消费者（quartz.exe、quartz_tests、算子插件 DLL），所以是 PUBLIC 不是 PRIVATE；
# 系统库名不带 .lib 后缀，MSVC 链接器自己解析成 psapi.lib（同 ../10应用/CMakeLists.txt 既有写法）
target_link_libraries(quartz_foundation PUBLIC Qt6::Core psapi)
# 20260902 ZJH WorkerHost.h 的 Q_OBJECT 类 WorkerBase，真正的实现（WorkerHost.cpp）已迁去 ../01视觉内核/abi 编进 quartz_abi.dll；
# 本目标不定义 QUARTZ_ABI_BUILD，WorkerBase 在这里是 dllimport。若仍对本头跑 AUTOMOC，moc 生成的
# staticMetaObject 等静态成员定义会撞 C2491（不允许给 dllimport 静态数据成员下定义）——真正的 moc 由 abi 目标里
# WorkerHost.cpp 的同名配对触发，此处只关掉这一个头的 AUTOMOC，不整个移出上面的源文件列表（保留 IDE 分组可见）
set_source_files_properties(WorkerHost.h PROPERTIES SKIP_AUTOMOC ON)
