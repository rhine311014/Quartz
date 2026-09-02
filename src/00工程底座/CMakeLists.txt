# 20260902 ZJH 静态库只留值语义件；Logger/Watchdog/CrashGuard/WorkerHost 的 .cpp 由 ../01视觉内核/abi 编进 quartz_abi.dll，
# 否则每个插件 DLL 里都会各有一份单例（spec §3 回写）。头文件仍在本目录，导出宏见 FoundationExport.h
add_library(quartz_foundation STATIC
    FoundationExport.h
    Foundation.h
    Clock.h
    Paths.h
    Paths.cpp
    SpscRingQueue.h
    BoundedQueue.h
    ObjectPool.h
    ByteBlockPool.h
    ByteBlockPool.cpp
    Logger.h
    Watchdog.h
    WorkerHost.h
    CrashGuard.h
)
target_include_directories(quartz_foundation PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(quartz_foundation PUBLIC Qt6::Core)
# 20260902 ZJH WorkerHost.h 的 Q_OBJECT 类 WorkerBase，真正的实现（WorkerHost.cpp）已迁去 ../01视觉内核/abi 编进 quartz_abi.dll；
# 本目标不定义 QUARTZ_ABI_BUILD，WorkerBase 在这里是 dllimport。若仍对本头跑 AUTOMOC，moc 生成的
# staticMetaObject 等静态成员定义会撞 C2491（不允许给 dllimport 静态数据成员下定义）——真正的 moc 由 abi 目标里
# WorkerHost.cpp 的同名配对触发，此处只关掉这一个头的 AUTOMOC，不整个移出上面的源文件列表（保留 IDE 分组可见）
set_source_files_properties(WorkerHost.h PROPERTIES SKIP_AUTOMOC ON)
