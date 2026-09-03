#pragma once
#include "RecordView.h"
#include "RunRecord.h"
#include <QObject>
#include <QString>

namespace quartz::ui {

// 20260903 ZJH 内核到界面的唯一通道（07适配层 README）：把整条记录（标量拷贝 + 帧与显示包的 shared_ptr）queued
// 投递到本对象所在线程再发信号；像素不拷（用户决策 6）
// 20260903 ZJH 终审 I2 生命周期契约：publisher() 返回的回调**裸捕获 this**。桥必须比所有持有该回调的
// StationRunner 活得久，或者调用方保证桥析构之前已经 stopAll()。最省事的做法是声明顺序上让桥排在
// SolutionAssembler（工位线程的拥有者）**之前**——作用域逆序析构，工位先停、桥后死，此后任何新增的提前 return
// 都自动安全，不必靠「记得先 stopAll」
class SignalBridge : public QObject {
    Q_OBJECT
public:
    explicit SignalBridge(QObject* pParent = nullptr) : QObject(pParent) {
        // 20260903 ZJH queued 信号带自定义类型必须先注册，否则连接时静默失败、一条记录都到不了
        qRegisterMetaType<quartz::ui::RecordView>("quartz::ui::RecordView");
        qRegisterMetaType<quartz::ui::StationCounters>("quartz::ui::StationCounters");
    }
    vision::RecordPublisher publisher();   // 20260903 ZJH 返回的回调可在任意线程调用；寿命见类注释
signals:
    void recordReady(const quartz::ui::RecordView& view);
};

}
