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
    # 20260930 ZJH 合 main：计算规则的语法（表达式引擎 + 规则解析）是界面、内核、计算插件三方共用的契约，从 06检测工具/00公共 搬来
    #（规范审查的依赖方向规则不许内核 / 界面包含检测工具目录）；只导出公开成员函数与自由函数，不改任何结构布局
    Expr.h
    Expr.cpp
    CalcRules.h
    CalcRules.cpp
    RunContext.h
    ToolContext.h
    ITool.h
    IToolRegistry.h
    IInferenceEngine.h
    ICommAccess.h
    ICalibView.h
    # 20260903 ZJH S1 的 header-only 助手：不进导出表，不改布局，kAbiVersion 不动
    CheckItem.h
    Overlay.h
    PathExpand.h
    # 20261111 ZJH 评审 G1：同组帧（_C<n>）文件名判据，图像源算子与内核共用；header-only，不进导出表
    PeerImageName.h
    # 20260909 ZJH T2 P1：基准系点变换口径（像素口径）的唯一实现，八个下游算子共用；同样是 header-only，不进导出表
    BaseTransform.h
    # 20260914 ZJH HC11：算子参数规格签名，主从握手比对用；同样 header-only，不进导出表
    ParamSignature.h
    # 20261102 ZJH 第 3 刀 P3：BV 粗定位「品种模板」外层的解析（BvProductTable.h）随 BV 删除
    # 20261027 ZJH A3：DL 工具「送进模型的那张图」的裁剪数学（推理与样本库取图共用）；header-only，不进导出表
    DlCropMath.h
    # 20261029 ZJH 全仓审核：「PLC 写」分配表 format / wordOrder 白名单与 scale 规则（运行期插件与编辑期体检共用）；header-only，不进导出表
    PlcWordNames.h
    # 20261101 ZJH P2-3「PLC 写」输出分配表的行模型、读写与地址跨度（界面表格编辑、摘要与用例共用一份）；header-only，不进导出表
    PlcRows.h
    # 20261109 ZJH R1：匹配工具模型框的两种存法（老四键 / rect2 五键）与几何口径（算子、模板页、取样共用一份）；header-only，不进导出表
    ModelBox.h
    # 20260902 ZJH 进程唯一件：头文件留在 00工程底座，源码由本 DLL 编译，保证每进程只有一份单例
    ${QZ_FOUNDATION_DIR}/Foundation.cpp
    # 20260902 ZJH Paths 的 s_strRoot 同理是进程唯一状态，混进静态库会被 DLL 与 exe 各链一份（终审 Ruling 5）
    ${QZ_FOUNDATION_DIR}/Paths.cpp
    ${QZ_FOUNDATION_DIR}/Logger.cpp
    ${QZ_FOUNDATION_DIR}/Audit.cpp   # 20260915 ZJH M8-T1：审计上下文，与 Logger 同一份进程唯一状态
    ${QZ_FOUNDATION_DIR}/Watchdog.cpp
    # 20261014 ZJH Q12a-T1：延迟探针的开关与键表也是进程唯一状态（链路上的打点分布在相机、工位、端口几处，必须共用一份）
    ${QZ_FOUNDATION_DIR}/LatencyProbe.cpp
    ${QZ_FOUNDATION_DIR}/CrashGuard.cpp
    ${QZ_FOUNDATION_DIR}/WorkerHost.cpp
    # 20260913 ZJH A4-T2 SIMD 三档运行时分发。放进 abi.dll 而不是 quartz_foundation 静态库，
    # 与上面几个"进程唯一件"同一条理由：分发表与档位探测结果都是**进程唯一状态**，留在静态库会让
    # 每个算子 DLL 各探测一次、各绑一张表，`QUARTZ_SIMD` 降档时还会出现"有的 DLL 降了有的没降"。
    # 五个文件的分工见 simd/Kernels.h 顶部；**/arch 只按文件加在下面两个内核单元上**，
    # 其余（尤其是 CpuFeatures.cpp 与 Dispatch.cpp）绝不能带——那两处正是"用来判断能不能用新指令"的代码
    ${QZ_FOUNDATION_DIR}/simd/CpuFeatures.h
    ${QZ_FOUNDATION_DIR}/simd/CpuFeatures.cpp
    ${QZ_FOUNDATION_DIR}/simd/Kernels.h
    ${QZ_FOUNDATION_DIR}/simd/KernelImpl.inl
    ${QZ_FOUNDATION_DIR}/simd/Dispatch.cpp
    ${QZ_FOUNDATION_DIR}/simd/Kernels_sse2.cpp
    ${QZ_FOUNDATION_DIR}/simd/Kernels_avx2.cpp
    ${QZ_FOUNDATION_DIR}/simd/Kernels_avx512.cpp
)
# 20260913 ZJH A4-T2：/arch **按文件**加，不是按 target。MSVC 的 /arch 对整个编译单元生效——
# 加在 target 上等于给每一个源文件都开，包括 CPUID 探测本身，那在不支持的机器上第一条指令就崩。
# KernelImpl.inl 是被 include 的实现体、不是独立编译单元，所以不在这里列（它跟着 include 它的那个 .cpp 的档位走）。
# 这两行是整套「一个二进制跑遍 i5–i9」机制里唯一允许出现 /arch 的地方，改动前请先读 simd/Kernels.h 顶部的三条纪律
if(MSVC)
    set_source_files_properties(${QZ_FOUNDATION_DIR}/simd/Kernels_avx2.cpp   PROPERTIES COMPILE_OPTIONS "/arch:AVX2")
    set_source_files_properties(${QZ_FOUNDATION_DIR}/simd/Kernels_avx512.cpp PROPERTIES COMPILE_OPTIONS "/arch:AVX512")
endif()
# 20260902 ZJH QUARTZ_ABI_BUILD 只在编本 DLL 时定义：两个导出宏靠它切换 dllexport / dllimport
target_compile_definitions(quartz_abi PRIVATE QUARTZ_ABI_BUILD)
target_include_directories(quartz_abi PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
# 20260902 ZJH dbghelp 随 CrashGuard 一起搬过来；HALCON 从这里起对全部下游可见
target_link_libraries(quartz_abi PUBLIC quartz_foundation Qt6::Core halcon::cppxl PRIVATE dbghelp)
