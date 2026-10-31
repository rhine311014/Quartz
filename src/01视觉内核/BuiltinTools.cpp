// 20261011 ZJH Q2d：内核自带的流程工具注册——见头文件
#include "BuiltinTools.h"

#include "ToolRegistry.h"
#include "TriggerStationTool.h"
#include <memory>

namespace quartz::vision {

// 20261031 ZJH 把内核自带的流程工具（目前只有「触发工位」）登记进注册表，失败时经 pErr 带回原因
bool registerBuiltinFlowTools(ToolRegistry& registry, QString* pErr) {
    // 20261011 ZJH 已经登记过（同一个注册表调两次）：当作成功，不重复登记
    if (registry.has(QString::fromLatin1(kTriggerStationType))) return true;
    return registry.registerTool(QString::fromLatin1(kTriggerStationType), [] { return std::unique_ptr<abi::ITool>(new TriggerStationTool); }, pErr);  // 20261031 ZJH 登记类型名与工厂，工厂每次新建一个触发工位工具，返回是否登记成功
}

}   // namespace quartz::vision
