#pragma once
#include "RunRecord.h"
#include <QObject>
#include <QString>

namespace quartz::ui {

// 20260903 ZJH 内核到界面的唯一通道（07适配层 README）：发布回调在工位线程上跑，这里把需要显示的字段拷出来，
// queued 投递到本对象所在线程再发信号。不传 RunRecord 整体：界面只要计数与耗时，图像与结果表留在内核
class SignalBridge : public QObject {
    Q_OBJECT
public:
    explicit SignalBridge(QObject* pParent = nullptr) : QObject(pParent) {}
    vision::RecordPublisher publisher();   // 20260903 ZJH 返回的回调可在任意线程调用
signals:
    void recordPublished(const QString& strStation, quint64 nRunSeq, bool bOk, bool bAborted, bool bHasFrame, qint64 nTotalUs, quint64 nQueueDropped);
};

}
