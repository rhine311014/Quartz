#pragma once
#include "Frame.h"
#include "ResultTable.h"
#include <QString>
#include <atomic>
namespace quartz::abi {
class ICommAccess; class ICalibView; class ICalibSource; class IInferenceEngine;  // 20261031 ZJH 前向声明：本结构只存它们的指针，不必包含实现头
// 20260903 ZJH 一次运行共享的东西（spec §5.4），由 StationRunner 准备；算子经 ToolContext 间接访问。
// ABI 规则：本结构与 ToolContext 的任何字段增删改序 = 升 kAbiVersion。S0-b3 一次加齐可预见字段后冻结（abi v2）
struct RunContext {
    FramePtr           frame;  // 20261031 ZJH 本轮处理的帧
    ResultTable*       pTable = nullptr;  // 20261031 ZJH 本轮结果表，算子往里写输出，引擎保证非空
    std::atomic_bool*  pStop  = nullptr;  // 20261031 ZJH 停止请求标志，空 = 没人会叫停
    ICommAccess*       pComm  = nullptr;  // 20261031 ZJH 通信访问接口，没有通信时为空
    const ICalibView*  pCalib = nullptr;  // 20261031 ZJH 标定只读视图，工位没标定时为空
    IInferenceEngine*  pInfer = nullptr;  // 20261031 ZJH 推理引擎接口，预留槽位，宿主目前不注入、恒为空
    QString            strStation;        // 20260903 ZJH 工位名：日志与记录用
    quint64            nRunSeq = 0;       // 20260903 ZJH 工位内运行序号，单调递增
    // 20260903 ZJH 本轮截止（nowUs 单位），0 = 无限。S1 起由 StationRunner::runOne 按 StationDef.budgetMs 填（S0-b3 终审 M2 的
    // 生产写入方）；引擎在节点间查它，算子在长循环里查 ToolContext::deadlinePassed()
    qint64             nDeadlineUs = 0;
    // 20261111 ZJH P4（abi v6）：按节点问「本节点那台相机的标定」（多路检测工位每台相机各自一份）。**尾部追加**，空 = 宿主没给，算子退回上面的 pCalib（主相机那一份）
    const ICalibSource* pCalibs = nullptr;
};
}
