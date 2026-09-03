#pragma once
#include "RunContext.h"
#include "Clock.h"
#include <QString>
namespace quartz::abi {
// 20260903 ZJH 单个节点的运行上下文（spec §5.4）。只能由 RunContext 构造：pRun 永不为空；pTable 由引擎保证非空。
// hoBase 默认单位阵：算子里不许出现「有没有基准坐标系」的分支。ABI 规则见 RunContext.h
struct ToolContext {
    explicit ToolContext(RunContext& run) : pRun(&run) { hoBase.HomMat2dIdentity(); }
    QString               strNode;
    int                   nNodeIndex = -1;   // 20260903 ZJH 拓扑序里的位置，报告与界面用
    RunContext*           pRun;
    HalconCpp::HHomMat2D  hoBase;
    QString               strError;
    ResultTable& table() const { Q_ASSERT(pRun->pTable); return *pRun->pTable; }
    const Frame* frame() const { return pRun->frame.get(); }
    bool stopRequested() const { return pRun->pStop && pRun->pStop->load(); }
    // 20260903 ZJH S1 起有生产写入方（StationDef.budgetMs → runOne）：长循环里查它，过期就返回 Timeout（模板算子是范例）
    bool deadlinePassed() const { return pRun->nDeadlineUs > 0 && quartz::foundation::nowUs() > pRun->nDeadlineUs; }
};
}
