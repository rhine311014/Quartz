#pragma once
#include "BoundedQueue.h"
#include "FlowEngine.h"
#include "Frame.h"
#include <QString>
#include <functional>

namespace quartz::vision {

// 20260903 ZJH 一次运行的冻结结果（spec §5.5）。v1 只有引擎报告与队列统计；检查项列表、叠加图元、缩略图随判定算子在 S1 加。
// bHasFrame=false 是软触发超时的记录（§16 第 1 条的落点在 StationRunner.h）
struct RunRecord {
    QString                  strStation;
    quint64                  nRunSeq = 0;
    quint64                  nFrameId = 0;
    quint64                  nPartNo = 0;
    qint64                   nFrameTsUs = 0;
    qint64                   nDoneTsUs = 0;
    abi::TriggerSource       source = abi::TriggerSource::Continuous;
    bool                     bHasFrame = false;
    RunReport                report;
    foundation::QueueStats   queueStats;
};

// 20260903 ZJH 发布走 std::function（spec §5.5）：在工位线程上调用，接收方必须线程安全且不阻塞；适配层转成 Qt 信号
using RecordPublisher = std::function<void(const RunRecord&)>;

}
