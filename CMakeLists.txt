cmake_minimum_required(VERSION 3.25)
project(Quartz VERSION 0.1.0 LANGUAGES CXX)

# 20260902 ZJH C++20：设计文档 §17 定稿；关掉扩展让 /permissive- 有意义
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# 20260902 ZJH S0-b 的 WorkerHost 要用 QObject，AUTOMOC 现在就开，避免届时改顶层
set(CMAKE_AUTOMOC ON)

# 20260902 ZJH 可执行文件输出到 build/Debug 或 build/Release，便于脚本查找
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/$<CONFIG>)

# 20260902 ZJH 三个全项目统一的宏（设计文档 §17）：
#   HC_LARGE_IMAGES  HALCON 的 Hlong 变 8 字节，少一个 target 就是 ODR 违例
#   NOMINMAX         windows.h 不定义 min/max 宏，否则 std::max 被展开坏
#   WIN32_LEAN_AND_MEAN 精简 windows.h
add_compile_definitions(HC_LARGE_IMAGES NOMINMAX WIN32_LEAN_AND_MEAN)
# 20260929 ZJH 规范审查 P1-1：QT_CC_WARNINGS——Qt 的 qcompilerdetection.h 在没定义它时对 MSVC 全局关掉 C4244（有损收窄）、
# C4800（强转 bool）、C4706（条件里赋值），凡包含 Qt 头的编译单元都看不见。「/W4 零警告」因此对收窄完全失明：
# 审查时打开它扫出 82 条收窄，其中一条是真缺陷（轮廓缺陷的提边阈值小数被截断，P0-4 已修）。打开后全部告警照零警告纪律修掉
add_compile_definitions(QT_CC_WARNINGS)
if(MSVC)
    # 20260902 ZJH /utf-8 让含中文注释与字符串的源码在 MSVC 下按 UTF-8 编译；/MP 多进程编译
    # 20260929 ZJH 规范审查 P1-2：/w44062 打开 C4062（switch 漏处理枚举值且没有 default）。MSVC 缺省关着它、/W4 也不开——
    # 探针实测漏掉枚举值一声不吭，而项目 92 个枚举 switch 都靠「不写 default、漏了编译器会报」这条约定兜底，约定其实没生效。
    # 按 4 级告警开（配合零警告纪律即等同必须修），不设成错误：别的线合并进来时先看到告警，而不是整个构建直接失败
    add_compile_options(/W4 /permissive- /utf-8 /Zc:__cplusplus /MP /w44062)
endif()

# 20260913 ZJH H1 P1：OpenGLWidgets（QOpenGLWidget）与 OpenGL（QOpenGLFunctions_3_3_Core / 着色器类）
# 供 src/09界面/图像视图/GlImageView 用——大图瓦片渲染器。CLAUDE.md #9 那条 vcpkg 子集陷阱在这里不适用：
# 本项目的 CMAKE_PREFIX_PATH 指向系统 Qt 安装（E:/DevelopmentTools/QT/6.10.1/msvc2022_64），
# 两个模块的 cmake 配置都在那里；DLL 随 src/10应用/CMakeLists.txt 的 POST_BUILD 一起拷到 exe 旁
find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets OpenGL OpenGLWidgets)
# 20261028 ZJH P3-b 视觉体系：Qt6::Svg（QSvgRenderer）——界面图标是 Lucide 的 SVG，运行时着色、按缩放比渲染。
# 同在系统 Qt 安装里；DLL 随 src/10应用 / src/tests 的 POST_BUILD 拷到 exe 旁（漏拷 = 双击报「找不到 Qt6Svg.dll」，CLAUDE.md #9 同类坑）
find_package(Qt6 REQUIRED COMPONENTS Svg)

# 20260902 ZJH HALCON 不走 vcpkg：根目录来自预设或环境变量，写错在配置期就报错（设计文档 §17）
if(NOT HALCON_ROOT)
    set(HALCON_ROOT "$ENV{HALCONROOT}" CACHE PATH "HALCON 安装根目录")
endif()
file(TO_CMAKE_PATH "${HALCON_ROOT}" HALCON_ROOT)
if(NOT EXISTS "${HALCON_ROOT}/include/halconcpp/HalconCpp.h")
    message(FATAL_ERROR "HALCON_ROOT 无效：'${HALCON_ROOT}'，找不到 include/halconcpp/HalconCpp.h；请在 CMakePresets.json 或环境变量 HALCONROOT 里指向 HALCON 26.05 安装目录")
endif()
if(NOT EXISTS "${HALCON_ROOT}/lib/x64-win64/halconcppxl.lib")
    message(FATAL_ERROR "HALCON_ROOT 下缺少 lib/x64-win64/halconcppxl.lib：本项目要求 XL 版（HC_LARGE_IMAGES）")
endif()
# 20260902 ZJH 一个接口目标承载头文件目录与两个 XL 库；运行时 DLL 在 bin/x64-win64，由安装器写进 PATH，不拷贝（每个 100 MB 以上）
add_library(halcon::cppxl INTERFACE IMPORTED)
target_include_directories(halcon::cppxl INTERFACE "${HALCON_ROOT}/include" "${HALCON_ROOT}/include/halconcpp")
target_link_libraries(halcon::cppxl INTERFACE
    "${HALCON_ROOT}/lib/x64-win64/halconcppxl.lib"
    "${HALCON_ROOT}/lib/x64-win64/halconxl.lib")
message(STATUS "HALCON: ${HALCON_ROOT}")

include(cmake/QuartzToolPlugin.cmake)
include(cmake/QuartzCameraPlugin.cmake)
include(cmake/QuartzCommPlugin.cmake)   # 20261020 ZJH Q15c：通讯插件宏（C 边界、不链 Qt，产物落 plugins/comm）

enable_testing()
# 20260915 ZJH M8-T4（U-08 版本上屏）：git 短哈希 + 配置时间生成 build/generated/BuildInfo.h。configure 时刷新——
# cmake --build 不会重新配置，发版前重新 configure 一次；没有 git 的机器上哈希是 "nogit"
find_package(Git QUIET)
set(QUARTZ_GIT_HASH "nogit")
if(GIT_FOUND)
    execute_process(COMMAND ${GIT_EXECUTABLE} rev-parse --short HEAD
                    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
                    OUTPUT_VARIABLE QUARTZ_GIT_HASH_OUT OUTPUT_STRIP_TRAILING_WHITESPACE
                    ERROR_QUIET RESULT_VARIABLE QUARTZ_GIT_RC)
    if(QUARTZ_GIT_RC EQUAL 0 AND NOT QUARTZ_GIT_HASH_OUT STREQUAL "")
        set(QUARTZ_GIT_HASH "${QUARTZ_GIT_HASH_OUT}")
    endif()
endif()
string(TIMESTAMP QUARTZ_BUILD_DATE "%Y-%m-%d %H:%M")
configure_file(src/00工程底座/BuildInfo.h.in ${CMAKE_BINARY_DIR}/generated/BuildInfo.h @ONLY)

add_subdirectory(src/00工程底座)
add_subdirectory(src/01视觉内核/abi)
add_subdirectory(src/01视觉内核)
# 20260913 ZJH M4：通信层。排在视觉内核之后、检测工具之前——装配层要用它，算子用不到它
add_subdirectory(src/04通信)
add_subdirectory(src/06检测工具)
add_subdirectory(src/03相机/插件/假相机)
add_subdirectory(src/03相机/插件/假IO)   # 20260929 ZJH M9 C6a：假 IO / 光源插件（产物落 plugins/io）
add_subdirectory(src/03相机/插件/假运动)   # 20261014 ZJH Q11b-T1：假运动控制器插件（产物落 plugins/motion）
add_subdirectory(src/03相机/插件/海康)
add_subdirectory(src/03相机/插件/奥普特)   # 20261110 ZJH OPT 相机插件（SciCam SDK；没装 SDK 的机器自动跳过）
add_subdirectory(src/03相机/插件/埃科)     # 20261110 ZJH 埃科相机插件（IKapC SDK；没有 SDK 头与库的机器自动跳过）
# 20261020 ZJH Q15c：出厂通讯插件——事件记录（示例，也是脚手架 new_comm_plugin.ps1 的模板）、TCP 文本（Winsock 行协议）。产物落 plugins/comm。
# new_comm_plugin.ps1 按行首找 TCP文本那一行、在它后面登记新插件（那一行别改写、别删）
add_subdirectory(src/12通讯插件/插件/事件记录)
add_subdirectory(src/12通讯插件/插件/MQTT)   # 20261020 ZJH Q15d：出厂通讯插件「MQTT」
add_subdirectory(src/12通讯插件/插件/REST)   # 20261020 ZJH Q15e：出厂通讯插件「REST」
add_subdirectory(src/12通讯插件/插件/存结果)   # 20261020 ZJH Q15f：出厂通讯插件「存结果」（每条结果一行 CSV）
add_subdirectory(src/12通讯插件/插件/OPCUA)    # 20261020 ZJH Q15g：出厂通讯插件「OPC UA」（open62541；没装就不建）
add_subdirectory(src/12通讯插件/插件/TCP文本)
add_subdirectory(src/09界面)
# 20260913 ZJH 宿主接口：C ABI 的 DLL，供上位机加载。排在应用之前——它编入 SolutionAssembler.cpp
add_subdirectory(src/11宿主)
add_subdirectory(src/10应用)
add_subdirectory(src/tests)
