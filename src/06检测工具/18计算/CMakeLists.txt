# 20260929 ZJH P5b：「计算」节点（类型 Calc）——按规则算表达式、判上下限。表达式引擎在公共目录（公共目录不是目标，源文件直接编进来；裁定 P5-i）
quartz_add_tool_plugin(quartz_tool_calc
    SOURCES CalcParams.h CalcParams.cpp CalcTool.h CalcTool.cpp Plugin.cpp
            ${CMAKE_CURRENT_SOURCE_DIR}/../00公共/Expr.h ${CMAKE_CURRENT_SOURCE_DIR}/../00公共/Expr.cpp
            ${CMAKE_CURRENT_SOURCE_DIR}/../00公共/CalcRules.h ${CMAKE_CURRENT_SOURCE_DIR}/../00公共/CalcRules.cpp)   # 20260929 ZJH P5e-1：规则解析（裁定 P5-r）
