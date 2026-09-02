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
)
# 20260902 ZJH 改链 quartz_abi：进程唯一件的源码已迁入该 DLL，quartz_foundation 的头文件目录与 Qt6::Core 经它的 PUBLIC 链接传递过来
target_link_libraries(quartz_tests PRIVATE quartz_abi doctest::doctest Qt6::Core)
add_test(NAME quartz_tests COMMAND quartz_tests)

# 20260902 ZJH 把 Qt6Core 的 DLL 拷到 exe 旁边：双击、ctest、脚本都不依赖 PATH
add_custom_command(TARGET quartz_tests POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:Qt6::Core>
        $<TARGET_FILE_DIR:quartz_tests>)
