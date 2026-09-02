# 20260902 ZJH 静态库。源文件显式列举，不用 GLOB：GLOB 在增删文件后不会自动重新配置
add_library(quartz_foundation STATIC
    Foundation.h
    Foundation.cpp
    Clock.h
    Paths.h
    Paths.cpp
    SpscRingQueue.h
    BoundedQueue.h
    ObjectPool.h
    ByteBlockPool.h
    ByteBlockPool.cpp
    Logger.h
    Logger.cpp
    Watchdog.h
    Watchdog.cpp
    WorkerHost.h
    WorkerHost.cpp
    CrashGuard.h
    CrashGuard.cpp
)
# 20260902 ZJH PUBLIC：让使用者 #include "Foundation.h" 直接命中，不必在 include 里写中文目录名
target_include_directories(quartz_foundation PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
# 20260902 ZJH dbghelp：MiniDumpWriteDump 所在，Windows SDK 自带，链接器按 WindowsTargetPlatformVersion 自动找到
target_link_libraries(quartz_foundation PUBLIC Qt6::Core dbghelp)
