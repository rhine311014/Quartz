#pragma once
#include "Frame.h"
#include "ResultTable.h"
#include <QString>
#include <atomic>
namespace quartz::abi {
class ICommAccess; class ICalibView; class IInferenceEngine;
// 20260903 ZJH 一次运行共享的东西（spec §5.4），由 StationRunner 准备；算子经 ToolContext 间接访问。
// ABI 规则：本结构与 ToolContext 的任何字段增删改序 = 升 kAbiVersion。S0-b3 一次加齐可预见字段后冻结（abi v2）
struct RunContext {
    FramePtr           frame;
    ResultTable*       pTable = nullptr;
    std::atomic_bool*  pStop  = nullptr;
    ICommAccess*       pComm  = nullptr;
    const ICalibView*  pCalib = nullptr;
    IInferenceEngine*  pInfer = nullptr;
    QString            strStation;        // 20260903 ZJH 工位名：日志与记录用
    quint64            nRunSeq = 0;       // 20260903 ZJH 工位内运行序号，单调递增
    // 20260903 ZJH 本轮截止（nowUs 单位），0 = 无限
    // 20260903 ZJH 终审 M2：S0-b3 **没有生产写入方**——StationRunner::runOne 组 RunContext 时不设它，StationDef 也
    // 还没有节拍预算字段，所以线上恒为 0，ToolContext::deadlinePassed() 恒返回 false，引擎里那条 Timeout 分支只有
    // 单测走得到。S1 给 StationDef 加节拍预算后由 runOne 填（nowUs() + 预算），算子那时写的提前退出才真正生效
    qint64             nDeadlineUs = 0;
};
}
