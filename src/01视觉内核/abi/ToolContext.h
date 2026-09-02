#pragma once
#include "RunContext.h"
#include <QString>
namespace quartz::abi {
// 20260902 ZJH 单个节点的运行上下文（spec §5.4）：RunContext 全部内容加节点名、基准坐标系、错误文本。
// hoBase 默认单位阵：算子里不许出现「有没有基准坐标系」的分支
struct ToolContext {
    QString               strNode;
    RunContext*           pRun = nullptr;
    HalconCpp::HHomMat2D  hoBase;
    QString               strError;
    ToolContext() { hoBase.HomMat2dIdentity(); }
    ResultTable& table() const { return *pRun->pTable; }
    const Frame* frame() const { return pRun ? pRun->frame.get() : nullptr; }
    bool stopRequested() const { return pRun && pRun->pStop && pRun->pStop->load(); }
};
}
