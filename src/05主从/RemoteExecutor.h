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
#include "TimeSync.h"   // 20261029 ZJH 审核 A3（README ⑧）：上报记录的完成时刻按对时偏移折算成主机时钟
#include <atomic>

namespace quartz::link {

// 20261031 ZJH 远程工位执行器：把推方案、改参数、触发编成消息发给从机，并收回这个工位的结果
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

    QString station() const override { return m_strStation; }  // 20261031 ZJH 返回构造时给的工位名
    // 20260913 ZJH 会话没上线就是没上线。此时发任何业务消息都会被会话那道闸挡下，
    // 本类不做「先缓存等上线再补发」——补发的命令到达时现场早已换了件甚至换了产品，
    // 那是比丢命令危险得多的事。补发只对**上报**方向有意义（SlaveAgent 的失联缓冲）
    bool    isReady() const override { return m_pSender->state() == SessionState::Online; }
    bool    pushFlow(const QByteArray& flowJson, quint32 nFlowVersion, QString* pErr) override;  // 20261031 ZJH 编成 PushFlow 发出，true 只表示发出去了
    bool    setParam(const QString& strNode, const QString& strKey, const QVariant& value, QString* pErr) override;  // 20261031 ZJH 编成 SetParam 发出，true 只表示发出去了
    bool    trigger(quint64 nPartNo, qint64 nMasterTsUs, QString* pErr) override;                // 20261031 ZJH 编成 Trigger 发出，true 只表示发出去了
    void    setRecordSink(vision::RecordPublisher fn) override { m_sink = std::move(fn); }       // 20261031 ZJH 记下结果回调，dispatch 收到本工位记录时转给它

    // 20260914 ZJH HC10：主机那份方案里这个工位的指纹（`flowFingerprint`）。设了之后，
    // 上报的记录若带着**另一个**指纹就地丢弃、不进 sink——那条记录是用别的方案算出来的，
    // 进了汇总就是给一批按旧规格检的件盖了新规格的章。
    // 0 = 不比。记录上的指纹是 0（老版本从机）时也不比——「未知」不等于「错」
    void    setExpectedFlowVersion(quint32 nFlowVersion) { m_nExpectedFlow = nFlowVersion; }
    // 20260914 ZJH 丢了一条时回调（跑在链路线程上）。拥有者拿它去报警与推界面；
    // 本类自己**不**记日志——每条记录都记会刷屏，「一个工位只报一次」那层判断归拥有者
    using StaleRecordFn = std::function<void(quint32 nGot, quint32 nExpected)>;
    void    setStaleRecordSink(StaleRecordFn fn) { m_stale = std::move(fn); }  // 20261031 ZJH 记下丢弃回调
    quint64 staleRecords() const { return m_nStale.load(); }   // 丢掉的累计条数，任意线程可读

    // 20260914 ZJH HC11：推方案前的闸（用户裁定「参数规格不一致 ⇒ 拒绝推送，报明哪个算子哪些键」）。
    // 闸怎么判由拥有者定——它手里才有主机的算子表与对端报的签名表；本类只负责**方案不离开主机**。
    // 返回 false 时 pErr 已写明原因，本类原样往外传
    using PushGate = std::function<bool(const QByteArray& flowJson, QString* pErr)>;
    void    setPushGate(PushGate fn) { m_pushGate = std::move(fn); }  // 20261031 ZJH 记下推方案前的闸
    // 20261018 ZJH Q13f-T4（设计 R7）：触发前的闸——这台从机此刻收不收触发（从机心跳报了产线没在跑就不收）。怎么判由拥有者定（它手里有心跳）；
    // 返回 false 时 pErr 已写明原因，trigger 不发、原样往外传（件号源计入触发失败，原来是照发、被从机拒、主机不看 Ack）。没设 = 照发。
    // trigger 在件号源线程上调，闸要线程安全
    using TriggerGate = std::function<bool(QString* pErr)>;
    void    setTriggerGate(TriggerGate fn) { m_triggerGate = std::move(fn); }  // 20261019 ZJH 装配期接（主机侧装配器按链路名判）
    // 20261029 ZJH 审核 A3（README ⑧「对时只报偏移……消费者自己加偏移」）：这台从机那条链路的对时（借用，装配期接、活得比本对象久）。
    // 接了之后上报记录的完成时刻 nDoneTsUs 按它折算成主机时钟再交出（还没对上时 toMasterUs 原样返回）；没接 = 原样交出。
    // 线程：dispatch 与对时的 tick / dispatch 都在同一条链路线程上，不加锁
    void    setTimeSync(const TimeSync* pSync) { m_pTimeSync = pSync; }

private:
    QString                  m_strStation;  // 20261031 ZJH 本执行器负责的工位名，入站帧按它认领
    ILinkSender*             m_pSender;     // 20261031 ZJH 发消息的通道，借用不持有
    vision::RecordPublisher  m_sink;        // 20261031 ZJH 结果回调
    quint32                  m_nExpectedFlow = 0;  // 20261031 ZJH 期望的流程指纹，0 表示不比
    StaleRecordFn            m_stale;              // 20261031 ZJH 记录因指纹不符被丢时的回调
    std::atomic<quint64>     m_nStale{0};          // 20261031 ZJH 因指纹不符丢掉的累计条数，跨线程读所以是原子量
    PushGate                 m_pushGate;      // 20261031 ZJH 推方案前的闸，没设表示不拦
    TriggerGate              m_triggerGate;   // 20261018 ZJH Q13f-T4：触发前的闸（见 setTriggerGate）
    const TimeSync*          m_pTimeSync = nullptr;   // 20261029 ZJH 审核 A3：对时（借用；空 = 不折算，见 setTimeSync）
};

}
