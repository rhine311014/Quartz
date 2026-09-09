# 20260902 ZJH 契约共享库：主程序、全部算子 DLL、测试都链接它。源文件显式列举
set(QZ_FOUNDATION_DIR "${CMAKE_SOURCE_DIR}/src/00工程底座")
add_library(quartz_abi SHARED
    AbiExport.h
    ToolPluginAbi.h
    ToolPluginAbi.cpp
    Frame.h
    ToolStatus.h
    ParamSpec.h
    ParamSet.h
    ParamSet.cpp
    FieldDesc.h
    ResultTable.h
    ResultTable.cpp
    RunContext.h
    ToolContext.h
    ITool.h
    IToolRegistry.h
    IInferenceEngine.h
    ICommAccess.h
    ICalibView.h
    # 20260903 ZJH S1 的 header-only 助手：不进导出表，不改布局，kAbiVersion 保持 2
    CheckItem.h
    Overlay.h
    PathExpand.h
    # 20260909 ZJH T2 P1：基准系点变换口径（像素口径）的唯一实现，八个下游算子共用；同样是 header-only，不进导出表
    BaseTransform.h
    # 20260902 ZJH 进程唯一件：头文件留在 00工程底座，源码由本 DLL 编译，保证每进程只有一份单例
    ${QZ_FOUNDATION_DIR}/Foundation.cpp
    # 20260902 ZJH Paths 的 s_strRoot 同理是进程唯一状态，混进静态库会被 DLL 与 exe 各链一份（终审 Ruling 5）
    ${QZ_FOUNDATION_DIR}/Paths.cpp
    ${QZ_FOUNDATION_DIR}/Logger.cpp
    ${QZ_FOUNDATION_DIR}/Watchdog.cpp
    ${QZ_FOUNDATION_DIR}/CrashGuard.cpp
    ${QZ_FOUNDATION_DIR}/WorkerHost.cpp
)
# 20260902 ZJH QUARTZ_ABI_BUILD 只在编本 DLL 时定义：两个导出宏靠它切换 dllexport / dllimport
target_compile_definitions(quartz_abi PRIVATE QUARTZ_ABI_BUILD)
target_include_directories(quartz_abi PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
# 20260902 ZJH dbghelp 随 CrashGuard 一起搬过来；HALCON 从这里起对全部下游可见
target_link_libraries(quartz_abi PUBLIC quartz_foundation Qt6::Core halcon::cppxl PRIVATE dbghelp)
