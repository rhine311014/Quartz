#pragma once
#include "RunRecord.h"
#include <QObject>
#include <QString>

namespace quartz::ui {

// 20260903 ZJH 内核到界面的唯一通道（07适配层 README）：发布回调在工位线程上跑，这里把需要显示的字段拷出来，
// queued 投递到本对象所在线程再发信号。不传 RunRecord 整体：界面只要计数与耗时，图像与结果表留在内核
// 20260903 ZJH 终审 I2 生命周期契约：publisher() 返回的回调**裸捕获 this**。桥必须比所有持有该回调的
// StationRunner 活得久，或者调用方保证桥析构之前已经 stopAll()。最省事的做法是声明顺序上让桥排在
// SolutionAssembler（工位线程的拥有者）**之前**——作用域逆序析构，工位先停、桥后死，此后任何新增的提前 return
// 都自动安全，不必靠「记得先 stopAll」
class SignalBridge : public QObject {
    Q_OBJECT
public:
    explicit SignalBridge(QObject* pParent = nullptr) : QObject(pParent) {}
    vision::RecordPublisher publisher();   // 20260903 ZJH 返回的回调可在任意线程调用；寿命见类注释
signals:
    void recordPublished(const QString& strStation, quint64 nRunSeq, bool bOk, bool bAborted, bool bHasFrame, qint64 nTotalUs, quint64 nQueueDropped);
};

}
