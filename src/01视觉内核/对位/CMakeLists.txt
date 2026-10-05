# 20261005 ZJH BetterVision 对位复刻 P1-1：对位数学库（计划 docs/superpowers/plans/2026-10-05-bv-align-p1.md「P1-1」）。
# 只用 C++20 标准库：不链 Qt、不含 HALCON，单测与将来的对位引擎（P1-4）都直接链它。
# 源文件显式列出（不用 GLOB）：新增文件忘了列会在链接期报未解析符号，而 GLOB 会在别人放进来的临时文件上静默编译
add_library(quartz_align_math STATIC
    # 20261005 ZJH 公共类型（含 B 阶段补偿 / 求解 / 输出 / 迭代要用的类型），纯头文件
    数学/AlignTypes.h
    # 20261005 ZJH 角度规范化与平面旋转（S-NUM-01/02/04）
    数学/AlignAngle.h
    数学/AlignAngle.cpp
    # 20261005 ZJH 单应矩阵拟合 / 投影 / 逆投影（S-NUM-06、S-CAL-09）
    数学/AlignHomography.h
    数学/AlignHomography.cpp
    # 20261005 ZJH 平台标定：走位、九点 H、旋转中心、求精、后处理、评价诊断（S-CAL-01…11、13）
    数学/AlignCalib.h
    数学/AlignCalib.cpp
    # 20261005 ZJH 像素 ↔ 平台、目标轴修正、轴符号、错误码（S-NUM-05/07、S-PIX-01…06、10）
    数学/AlignPixelToPlatform.h
    数学/AlignPixelToPlatform.cpp
    # 20261005 ZJH PLC 数值整数化、指数选择、32 位拆拼（S-REG-08/09、S-FRM-04）
    数学/BvNumeric.h
    数学/BvNumeric.cpp
    # 20261005 ZJH B 阶段：对位求解——产品位姿、分支选择、几何法、垂直模式（S-SOL-01…03）
    数学/AlignSolve.h
    数学/AlignSolve.cpp
    # 20261005 ZJH B 阶段：补偿——补偿号、合成、Mark / 平台 / 混合坐标系、目标补偿（S-OFS-01…06、S-NUM-03）
    数学/AlignOffset.h
    数学/AlignOffset.cpp
    # 20261005 ZJH B 阶段：输出四量 P / C / O / A、a0、超限（S-OUT-01…05）
    数学/AlignOutput.h
    数学/AlignOutput.cpp
    # 20261005 ZJH B 阶段：精度判定与迭代决策（S-ITR-01…05）
    数学/AlignIterate.h
    数学/AlignIterate.cpp
)
# 20261005 ZJH 头文件按文件名直接包含（全仓头文件名唯一），所以把 数学/ 作为 PUBLIC include 目录
target_include_directories(quartz_align_math PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/数学)
# 20261005 ZJH 顶层开了 CMAKE_AUTOMOC；本库不链 Qt、没有 Q_OBJECT，显式关掉免得 AutoGen 去找 Qt 版本
set_target_properties(quartz_align_math PROPERTIES AUTOMOC OFF)
