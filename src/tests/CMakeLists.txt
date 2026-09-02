find_package(doctest CONFIG REQUIRED)

add_executable(quartz_tests
    TestMain.cpp
    TestSmoke.cpp
    TestClockPaths.cpp
    TestSpscRingQueue.cpp
    TestBoundedQueue.cpp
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
    TestTemplatePlugin.cpp
    TestSimCamera.cpp
)
# 20260903 ZJH 改链 quartz_vision：本任务新增的 ToolRegistry/PluginHost 编进这个静态库，quartz_abi 与 quartz_foundation
# 的头文件目录、Qt6::Core 经它的 PUBLIC 链接依次传递过来，不必再单独列
target_link_libraries(quartz_tests PRIVATE quartz_vision doctest::doctest Qt6::Core)
add_test(NAME quartz_tests COMMAND quartz_tests)

# 20260902 ZJH 把 Qt6Core 的 DLL 拷到 exe 旁边：双击、ctest、脚本都不依赖 PATH
add_custom_command(TARGET quartz_tests POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:Qt6::Core>
        $<TARGET_FILE_DIR:quartz_tests>)

# 20260903 ZJH 必须放在 add_executable(quartz_tests ...) 之后：plugins/CMakeLists.txt 里的 add_dependencies 才找得到这个目标
add_subdirectory(plugins)
