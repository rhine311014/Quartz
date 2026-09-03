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
    // 20260903 ZJH 终审 M2：S0-b3 的 nDeadlineUs 没有生产写入方（恒为 0），所以本函数在线上恒返回 false；
    // S1 由 StationDef 的节拍预算填上之后才会真正生效。算子照常在长循环里查它（写法不用改），只是现在还不会触发
    bool deadlinePassed() const { return pRun->nDeadlineUs > 0 && quartz::foundation::nowUs() > pRun->nDeadlineUs; }
};
}
