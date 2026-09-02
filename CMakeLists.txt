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
if(MSVC)
    # 20260902 ZJH /utf-8 让含中文注释与字符串的源码在 MSVC 下按 UTF-8 编译；/MP 多进程编译
    add_compile_options(/W4 /permissive- /utf-8 /Zc:__cplusplus /MP)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core)

enable_testing()
add_subdirectory(src/00工程底座)
add_subdirectory(src/tests)
