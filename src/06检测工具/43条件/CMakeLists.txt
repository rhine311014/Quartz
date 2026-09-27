# 20260927 ZJH ④ 条件跳过：「条件」门控节点（类型 Condition）。谁跑谁不跑由引擎定，本算子只写 branch
quartz_add_tool_plugin(quartz_tool_condition
    SOURCES ConditionParams.h ConditionParams.cpp ConditionTool.h ConditionTool.cpp Plugin.cpp)
