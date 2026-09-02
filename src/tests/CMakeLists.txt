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
)
target_link_libraries(quartz_tests PRIVATE quartz_foundation doctest::doctest Qt6::Core)
add_test(NAME quartz_tests COMMAND quartz_tests)

# 20260902 ZJH 把 Qt6Core 的 DLL 拷到 exe 旁边：双击、ctest、脚本都不依赖 PATH
add_custom_command(TARGET quartz_tests POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:Qt6::Core>
        $<TARGET_FILE_DIR:quartz_tests>)
