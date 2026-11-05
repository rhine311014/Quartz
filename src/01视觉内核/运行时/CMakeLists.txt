# 20261015 ZJH Q13 运行时与流程集成（设计 docs/superpowers/specs/2026-10-15-quartz-q13a-line-runtime-design.md）：quartz_runtime。
# 产线状态与命令（MERLIC 命令码）、产线运行时（统一启停、开机、重装、换型接入、写入权限）、产线控制块（PLC 字块握手）。
# 归模块 01（分层规则：可含 00、01abi、02、03、05，不可含 04）；接通信通道的适配器与机器级配置放组合根 src/10应用。
# 源文件显式列出（不用 GLOB），理由同 装配/CMakeLists.txt
add_library(quartz_runtime STATIC
    # 20261015 ZJH Q13a-T1 公共类型：状态、命令码、来源、错误码、状态位与编码
    LineTypes.h
    LineTypes.cpp
    # 20261015 ZJH Q13a-T1 产线运行时：状态机、统一入口、优雅停止、开机、重装、换型接入、写入权限、审计
    LineRuntime.h
    LineRuntime.cpp
    # 20261102 ZJH 决定 U2 删 BV：字读写接口（原 对位/协议/IBvWordIo.h，改名 vision::IWordIo；产线控制块与装配工位的 PLC 读写都只认它）
    IWordIo.h
    # 20261015 ZJH Q13a-T4 产线控制块：PLC 字块握手（MERLIC 命令码、回显、状态码、错误队列与确认、心跳）；只认 vision::IWordIo
    LineControlBlock.h
    LineControlBlock.cpp
    # 20261015 ZJH Q13d-T2 产线结果汇集器：作业的结果（单次一单一条、连续每条记录一条）、结果号、结果区清单、收件人
    LineResults.h
    LineResults.cpp
    # 20261015 ZJH Q13d-T5 产线控制块的结果区与迭代参数区：按每类型预留个数排、编码结果、解码迭代参数（纯函数）
    LineControlLayout.h
    LineControlLayout.cpp
    # 20261018 ZJH Q13e-T2 IO 控制线：PLC 经数字 I/O 线控制产线（照 MERLIC 数字 I/O 插件：单次运行电平、准备配方号位；多给复位、启停）
    LineIoControl.h
    LineIoControl.cpp
    # 20261026 ZJH P2-e1 单机整线判定：参与工位各一条记录 = 一件（按件号 / 按计数对齐）、全齐判、超时缺席判 NG
    LineVerdict.h
    LineVerdict.cpp
)
# 20261015 ZJH 头文件按文件名直接包含（全仓头文件名唯一），本目录作为 PUBLIC include 目录
target_include_directories(quartz_runtime PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
# 20261015 ZJH quartz_vision：RecipeManager（换型接入）、底座的 Audit / Logger 经它传过来
# 20261102 ZJH 决定 U2 删 BV：原来链 quartz_align 只为字读写接口，接口已搬进本库（IWordIo.h），不再链
target_link_libraries(quartz_runtime PUBLIC quartz_vision Qt6::Core)
