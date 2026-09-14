#pragma once
// 20260913 ZJH HC6-T5：远程工位的执行器。四个动作编成消息，经 `LinkSession` 发给从机。
//
// **返回 true 只表示「发出去了」**，不表示从机照做了——这条在 `IStationExecutor.h` 里
// 写了整段，是本类最容易被误用的地方。
//
// 与会话的分工：会话管一条连接（握手、心跳、重连），本类管一个工位。
// **一条会话上可以挂多个远程工位**（一台从机跑三个工位是常态），所以入站方向做成
// `dispatch(frame)` 由拥有者逐个问过去，而不是各自去抢会话那个唯一的 frameSink。
#include "IStationExecutor.h"
#include "LinkSession.h"

namespace quartz::link {

class RemoteExecutor : public IStationExecutor {
public:
    // 20260914 ZJH HC7：吃 ILinkSender 而不是 LinkSession——远程执行器在界面线程或主循环上
    // 被调，而会话底下那个 socket 有线程亲和。生产上传进来的是 LinkWorker（认得出调用方
    // 在不在链路线程上），用例里直接传 LinkSession
    RemoteExecutor(const QString& strStation, ILinkSender& sender);

    // 20260913 ZJH 问「这一帧是不是我这个工位的」。是就消化掉并返回 true，拥有者据此停止
    // 往下问；不是就返回 false，**一个字节都不动**。
    // 分不开的话，A 工位的结果会被算到 B 工位头上——那比丢结果更糟：主机会给一个没检过的
    // 件盖上合格章
    bool dispatch(const LinkFrame& frame);

    QString station() const override { return m_strStation; }
    // 20260913 ZJH 会话没上线就是没上线。此时发任何业务消息都会被会话那道闸挡下，
    // 本类不做「先缓存等上线再补发」——补发的命令到达时现场早已换了件甚至换了产品，
    // 那是比丢命令危险得多的事。补发只对**上报**方向有意义（SlaveAgent 的失联缓冲）
    bool    isReady() const override { return m_pSender->state() == SessionState::Online; }
    bool    pushFlow(const QByteArray& flowJson, quint32 nFlowVersion, QString* pErr) override;
    bool    setParam(const QString& strNode, const QString& strKey, const QVariant& value, QString* pErr) override;
    bool    trigger(quint64 nPartNo, qint64 nMasterTsUs, QString* pErr) override;
    void    setRecordSink(vision::RecordPublisher fn) override { m_sink = std::move(fn); }

private:
    QString                  m_strStation;
    ILinkSender*             m_pSender;
    vision::RecordPublisher  m_sink;
};

}
