#pragma once
#include "Frame.h"
#include "ResultTable.h"
#include <atomic>
namespace quartz::abi {
class ICommAccess; class ICalibView; class IInferenceEngine;
// 20260902 ZJH 一次运行共享的东西（spec §5.4），由 StationRunner 准备；算子经 ToolContext 间接访问
struct RunContext {
    FramePtr           frame;
    ResultTable*       pTable = nullptr;
    std::atomic_bool*  pStop  = nullptr;
    ICommAccess*       pComm  = nullptr;
    const ICalibView*  pCalib = nullptr;
    IInferenceEngine*  pInfer = nullptr;
};
}
