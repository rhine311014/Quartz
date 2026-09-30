# 20260929 ZJH P5b：「计算」节点（类型 Calc）——按规则算表达式、判上下限。
# 20260930 ZJH 合 main：表达式引擎与规则解析搬进 abi（quartz_abi.dll 导出），插件链接 quartz_abi 即得，不再自己编源文件
quartz_add_tool_plugin(quartz_tool_calc
    SOURCES CalcParams.h CalcParams.cpp CalcTool.h CalcTool.cpp Plugin.cpp)
