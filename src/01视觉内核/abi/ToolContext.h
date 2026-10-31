#pragma once
#include "RunContext.h"
#include "Clock.h"
#include <QString>
namespace quartz::abi {
// 20260903 ZJH 单个节点的运行上下文（spec §5.4）。只能由 RunContext 构造：pRun 永不为空；pTable 由引擎保证非空。
// hoBase 默认单位阵：算子里不许出现「有没有基准坐标系」的分支。ABI 规则见 RunContext.h
struct ToolContext {
    explicit ToolContext(RunContext& run) : pRun(&run) { hoBase.HomMat2dIdentity(); }  // 20261031 ZJH 只能挂在一次运行上构造，基准坐标系先置单位阵
    QString               strNode;           // 20261031 ZJH 节点名，日志与报告用
    int                   nNodeIndex = -1;   // 20260903 ZJH 拓扑序里的位置，报告与界面用
    RunContext*           pRun;              // 20261031 ZJH 所属的一次运行，构造时绑定，永不为空
    HalconCpp::HHomMat2D  hoBase;            // 20261031 ZJH 基准坐标系（位置修正），缺省单位阵
    QString               strError;          // 20261031 ZJH 算子失败时写的原因，界面与报告显示
    ResultTable& table() const { Q_ASSERT(pRun->pTable); return *pRun->pTable; }  // 20261031 ZJH 取本轮结果表，引擎保证它存在
    const Frame* frame() const { return pRun->frame.get(); }                      // 20261031 ZJH 取本轮的帧（只读裸指针，寿命跟着本轮运行）
    bool stopRequested() const { return pRun->pStop && pRun->pStop->load(); }     // 20261031 ZJH 有没有人叫停：有停止标志且已置位
    // 20260903 ZJH S1 起有生产写入方（StationDef.budgetMs → runOne）：长循环里查它，过期就返回 Timeout（模板算子是范例）
    bool deadlinePassed() const { return pRun->nDeadlineUs > 0 && quartz::foundation::nowUs() > pRun->nDeadlineUs; }
};
}
