#include "SignalBridge.h"
#include <QMetaObject>

namespace quartz::ui {

vision::RecordPublisher SignalBridge::publisher() {
    return [this](const vision::RunRecord& rec) {
        // 20260903 ZJH 先拷字段再跨线程：回调返回后 rec 就没了；Qt::QueuedConnection 让 lambda 在 bridge 的线程执行
        const QString strStation = rec.strStation;
        const quint64 nRunSeq = rec.nRunSeq;
        const bool bOk = rec.report.bOk;
        const bool bAborted = rec.report.bAborted;
        const bool bHasFrame = rec.bHasFrame;
        const qint64 nTotalUs = rec.report.nTotalUs;
        const quint64 nDropped = rec.queueStats.nDropped;
        QMetaObject::invokeMethod(this, [this, strStation, nRunSeq, bOk, bAborted, bHasFrame, nTotalUs, nDropped] {
            emit recordPublished(strStation, nRunSeq, bOk, bAborted, bHasFrame, nTotalUs, nDropped);
        }, Qt::QueuedConnection);
    };
}

}
