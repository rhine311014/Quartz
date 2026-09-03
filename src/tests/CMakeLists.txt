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
    TestFlow.cpp
    TestFlowEngine.cpp
    TestStationRunner.cpp
    TestSolution.cpp
    TestTemplatePlugin.cpp
    TestSimCamera.cpp
    TestHeadless.cpp
    TestSignalBridge.cpp
)
# 20260903 ZJH 改链 quartz_ui：本任务新增的 SignalBridge/MainWindow 编进这个静态库，quartz_vision/quartz_abi/
# quartz_foundation 的头文件目录、Qt6::Core 经它的 PUBLIC 链接依次传递过来，不必再单独列；Qt6Widgets 的 DLL
# 由下面 quartz 目标的 POST_BUILD 拷到同一输出目录，add_dependencies(quartz_tests quartz) 保证先于测试构建完成
target_link_libraries(quartz_tests PRIVATE quartz_ui doctest::doctest Qt6::Core)
add_test(NAME quartz_tests COMMAND quartz_tests)

# 20260902 ZJH 把 Qt6Core 的 DLL 拷到 exe 旁边：双击、ctest、脚本都不依赖 PATH
add_custom_command(TARGET quartz_tests POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:Qt6::Core>
        $<TARGET_FILE_DIR:quartz_tests>)

# 20260903 ZJH 无头测试要跑 quartz.exe：quartz_tests 只声明链接 quartz_vision，构建期不会自动把 quartz 这个可执行目标编出来，
# 必须显式加编译期依赖，否则单独编 quartz_tests 时 TestHeadless.cpp 会因为找不到 quartz.exe 而 REQUIRE 失败
add_dependencies(quartz_tests quartz)

# 20260903 ZJH 必须放在 add_executable(quartz_tests ...) 之后：plugins/CMakeLists.txt 里的 add_dependencies 才找得到这个目标
add_subdirectory(plugins)
