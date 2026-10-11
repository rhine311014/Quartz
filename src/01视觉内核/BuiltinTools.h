#pragma once
// ============================================================================
// 20261011 ZJH Q2d：内核自带的流程工具（不是插件 DLL、也不属于装配主干）的注册入口。
// 组合根（main、无头）在装完插件之后调一次；用例的注册表照同一口径调。目前只有「触发工位」（TriggerStationTool）。
// ============================================================================
#include <QString>

namespace quartz::vision {

class ToolRegistry;

// 20261011 ZJH 登记内置流程工具；类型名已被占（插件里有同名）返回假并说明
bool registerBuiltinFlowTools(ToolRegistry& registry, QString* pErr);

}   // namespace quartz::vision
