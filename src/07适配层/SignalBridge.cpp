#include "SignalBridge.h"
#include <QMetaObject>

namespace quartz::ui {

vision::RecordPublisher SignalBridge::publisher() {
    return [this](const vision::RunRecord& rec) {
        // 20260903 ZJH 标量拷出来、帧与显示包只加引用；回调返回后 rec 就没了，但 shared_ptr 把帧与显示包留住了
        RecordView v;
        v.strStation = rec.strStation;
        v.nRunSeq = rec.nRunSeq;
        v.bOk = rec.bOk;
        v.bEngineOk = rec.report.bOk;
        v.bAborted = rec.report.bAborted;
        v.bHasFrame = rec.bHasFrame;
        v.nTotalUs = rec.report.nTotalUs;
        v.nQueueDropped = rec.queueStats.nDropped;
        v.pFrame = rec.pFrame;
        v.pDisplay = rec.pDisplay;
        QMetaObject::invokeMethod(this, [this, v = std::move(v)] { emit recordReady(v); }, Qt::QueuedConnection);
    };
}

}
