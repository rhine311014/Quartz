#pragma once
// 20260914 ZJH 跨线协调（架构线 → 界面线，docs/跨线协调-主从上屏.md §1b）：主从那三个推送出口的桥。
//
// 架构线给的是 `std::function` 回调（与本仓 `RecordPublisher` / `CameraSupervisor::StateFn` 同一条路子），
// **在链路线程 / 汇总线程上被调**，而界面对象只能在主线程碰。本类照 `AlarmBridge` 的样板：
// 三个 `post*` 从任意线程调，内部 `QMetaObject::invokeMethod(Qt::QueuedConnection)` 投递到主线程再发信号。
//
// **两条约定来自架构线文档，必须守住**：
// ① 回调里**别做耗时的事**——它跑在链路线程上，堵住了心跳就跟着晚。所以 post* 只做值拷贝 + 投递，
//    不碰任何界面、不查表、不格式化文案（文案是 LinkStatusText 那一层的事，在主线程做）。
// ② 参数**一律值语义**，不传引用到架构线内部的容器。lambda 全部按值捕获——投递之后原调用方那份
//    引用可能已经失效，lambda 真正跑起来是排到主线程事件循环之后的事。
#include "LinkSession.h"
#include "PartAggregator.h"

#include <QObject>
#include <QString>

namespace quartz::ui {

// 20261031 ZJH 主从推送出口的跨线程桥：链路线程与汇总线程的回调经它转到主线程发信号
class LinkBridge : public QObject {
    Q_OBJECT
public:
    explicit LinkBridge(QObject* pParent = nullptr);  // 20261031 ZJH 构造时就注册两个主从类型的元类型

    // 20260914 ZJH 链路状态每一档的转变。**在那条链路自己的线程上**被调
    void postLinkState(const QString& strLink, link::SessionState state);
    // 20260914 ZJH 件号错位 / 复位恢复。在收心跳的那条链路线程上被调。
    // bAligned=false 是"错位了"，true 是"复位之后恢复了"——两者共用一个出口，界面据此点亮/熄灭告警
    void postPartAlign(const QString& strStation, bool bAligned, const QString& strWhy);
    // 20260914 ZJH 全线判定。**在汇总线程**上被调（架构线文档明确点名的唯一例外）
    void postVerdict(const link::PartVerdict& verdict);
    // 20261018 ZJH Q13f-T5（设计 R9）：那头从机的产线状态（知不知道、状态位、出错原因）。在收心跳 / 链路状态变化的那条链路线程上被调。
    // 只传内建类型（bool / int / QString）：不再多注册一个元类型
    void postSlaveLine(const QString& strLink, bool bKnown, int nBits, const QString& strError);

signals:
    // 20260914 ZJH 以下全部在主线程发。
    // **状态原样带 SessionState 而不是转成 bool**：与 AlarmBridge::cameraLinkChanged 把 CameraLink 压成
    // bConnected 的做法**有意不同**——相机只有"通没通"两档，而链路有四档，其中「握手中」与「重试中」
    // 的分别正是排查时最有用的信息，压成布尔就把它丢了。`link::SessionState` 是 05主从 的纯枚举
    // （不带任何实现），界面认识它不算破分层
    void linkStateChanged(const QString& strLink, quartz::link::SessionState state);
    void partAlignChanged(const QString& strStation, bool bAligned, const QString& strWhy);  // 20261031 ZJH 件号错位（bAligned 为假）或复位后恢复，strWhy 是原因
    void verdictReady(const quartz::link::PartVerdict& verdict);  // 20261031 ZJH 一件的全线判定，带没到与不合格的工位清单
    // 20261018 ZJH Q13f-T5：在主线程发——从机产线状态变了（bKnown = 假：离线 / 刚上线 / 老版本从机）
    void slaveLineChanged(const QString& strLink, bool bKnown, int nBits, const QString& strError);
};

}
// 20260914 ZJH 队列连接要求参数类型已注册元类型。放命名空间外（Q_DECLARE_METATYPE 宏要求全局作用域
// 可见的完整类型名），同 ThemeTokens 的既有做法。**不注册的话信号会在运行期静默失效**——
// Qt 只在控制台吐一句 "Cannot queue arguments of type"，界面上表现为"主从状态永远不更新"，
// 而那正是最难往回查的一类症状
Q_DECLARE_METATYPE(quartz::link::SessionState)
Q_DECLARE_METATYPE(quartz::link::PartVerdict)
