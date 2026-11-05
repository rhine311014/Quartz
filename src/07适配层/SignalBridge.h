#pragma once
#include "RecordView.h"
#include "RunRecord.h"
#include <QObject>
#include <QString>
#include <atomic>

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
    // 20261031 ZJH 构造：先注册排队信号要带的自定义类型
    explicit SignalBridge(QObject* pParent = nullptr) : QObject(pParent) {
        // 20260903 ZJH queued 信号带自定义类型必须先注册，否则连接时静默失败、一条记录都到不了
        qRegisterMetaType<quartz::ui::RecordView>("quartz::ui::RecordView");
        qRegisterMetaType<quartz::ui::StationCounters>("quartz::ui::StationCounters");  // 20261031 ZJH 工位计数也要注册，节流器的「flushed」信号带它
    }
    // 20260904 ZJH 终审 I4：已投递未消费的桥事件是一个**无界**的持帧方——`QMetaObject::invokeMethod` 的 queued 事件队列
    // 没有上限，主线程一被挡住（模态框、ROI 拖拽、HWindow 重绘），事件就堆积，每个事件里的 RecordView 都钉住一块相机池块。
    // 十来块池 ÷ 10 fps ≈ 主线程卡 1 秒池就空，采集侧开始丢帧，而检测机漏件是严重后果。
    // 上限之上只丢**帧**、不丢事件：计数、bOk、显示包照常到，界面的计数与工位行不会缺一拍，只是那几条没有像素可画
    // ——反正主线程正卡着，画了也看不见。取舍就是「宁可少画几帧，绝不让界面把相机饿死」。
    // 4 是「主线程正常时的在途深度」的宽松上界（每工位最多 1 条在途 + 余量），不是调优出来的数
    static constexpr int kMaxInFlight = 4;
    vision::RecordPublisher publisher();   // 20260903 ZJH 返回的回调可在任意线程调用；寿命见类注释
    int inFlight() const { return m_nInFlight.load(); }   // 20260904 ZJH 已投递未消费的事件数，用例与排障用
signals:
    void recordReady(const quartz::ui::RecordView& view);  // 20261031 ZJH 主线程上发：一条运行记录的跨线程视图
private:
    // 20260904 ZJH 投递时 +1、queued lambda 真正跑起来时 -1。工位线程写、主线程写，必须是原子的
    std::atomic<int> m_nInFlight{0};
};

}
