# 20260913 ZJH 宿主接口（设计 §2）。产出 quartz_host.dll（C ABI），供上位机加载。
# Qt6::Gui 是 QPainter 与字体数据库要的；本 DLL 不建窗口，走 offscreen 平台插件。
# 导入目标是**目录作用域**的，不随 PUBLIC 链接传递，所以下面拷 DLL 的裸生成表达式
# $<TARGET_FILE:Qt6::Gui> 要求在本目录再找一次（踩过一次，见 src/tests/CMakeLists.txt 的同款注释）
find_package(Qt6 REQUIRED COMPONENTS Gui)

add_library(quartz_host SHARED
    quartz_host.h
    HostApi.cpp
    HostCore.h
    HostCore.cpp
    HostResultQueue.h
    HostResultQueue.cpp
    HostImage.h
    HostImage.cpp
    OverlayPainter.h
    OverlayPainter.cpp
    # 20260913 ZJH SolutionAssembler.cpp 属 quartz 这个可执行目标、没有独立库可链，
    # 只能把这一个源文件也编进来——与 src/tests 的既有做法一致（那边的注释写了同一个理由）
    ${CMAKE_SOURCE_DIR}/src/10应用/SolutionAssembler.cpp
)
# 20260913 ZJH quartz_host.h 是交付给客户的那份头，装在库的 PUBLIC 接口上：
# 探针与测试目标 #include "quartz_host.h" 不必再写路径
target_include_directories(quartz_host PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
# 20260913 ZJH 上面那个源文件的 #include "SolutionAssembler.h" 要找得到。
# 其余头文件目录（vision/引擎/相机/abi/底座、HALCON、Qt）由 quartz_vision 的 PUBLIC 链接一路传过来
target_include_directories(quartz_host PRIVATE ${CMAKE_SOURCE_DIR}/src/10应用)
# 20260913 ZJH quartz_comm 是装配器解析方案 comm 段要的；两个都是静态库，整体进这个 DLL
target_link_libraries(quartz_host PRIVATE quartz_vision quartz_comm Qt6::Core Qt6::Gui)
target_compile_definitions(quartz_host PRIVATE QUARTZ_HOST_BUILDING)
# 20260913 ZJH 去掉 CMake 默认的 lib 前缀：客户拿到的文件名必须就是 quartz_host.dll
set_target_properties(quartz_host PROPERTIES PREFIX "")

# 20260913 ZJH Qt6Gui.dll 拷到输出目录。本 DLL 是第一个用 Gui 的非界面目标，
# 漏拷的表现是加载 quartz_host.dll 即报「找不到 Qt6Gui.dll」——与 CLAUDE.md #9 记的同一类坑
add_custom_command(TARGET quartz_host POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:Qt6::Gui>
        $<TARGET_FILE_DIR:quartz_host>)

# 20260913 ZJH 探针程序：既是自动化用例的载体，**也是要交付给客户的 C++ 示例**。
# 一份代码两用——示例与用例各写一套的话，迟早有一套过时而没人发现。
# 它只链 quartz_host，一个 Qt 头都不 include：模拟的就是「不知道 Qt 存在的上位机」
add_executable(quartz_host_probe probe/main.cpp)
target_link_libraries(quartz_host_probe PRIVATE quartz_host)
set_target_properties(quartz_host_probe PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/$<CONFIG>")

# 20260913 ZJH **本切片最容易致命的一处部署**：qoffscreen 平台插件。
# HostCore 建 QGuiApplication 前把 QT_QPA_PLATFORM 设成 offscreen；这个插件不在旁边时，
# 进程会在 QGuiApplication 构造处**静默挂死**——无错误、无日志、无 stderr（CLAUDE.md 陷阱 #8）。
# 所以这里宁可**配置期就报死**，也不留一个「跑起来才吊住」的坑给现场。
# 09界面 拷的是 QWindowsIntegrationPlugin（有窗口那条路），本 DLL 没有窗口，走的是另一个
if(TARGET Qt6::QOffscreenIntegrationPlugin)
    add_custom_command(TARGET quartz_host POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory $<TARGET_FILE_DIR:quartz_host>/platforms
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_FILE:Qt6::QOffscreenIntegrationPlugin>
            $<TARGET_FILE_DIR:quartz_host>/platforms)
else()
    message(FATAL_ERROR
        "找不到导入目标 Qt6::QOffscreenIntegrationPlugin。quartz_host 必须带上 offscreen 平台插件，"
        "否则加载它的进程会在 QGuiApplication 构造处静默挂死。"
        "请确认 Qt 安装里有 plugins/platforms/qoffscreen.dll，并且本目录 find_package(Qt6 COMPONENTS Gui) 成功。")
endif()