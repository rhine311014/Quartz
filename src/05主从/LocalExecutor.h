#pragma once
// 20260913 ZJH HC6-T5：本机工位的执行器。**一行网络代码都没有**——四个动作直接落在
// `StationRunner` 上。它存在的理由不是「本机也需要一层包装」，而是让主机侧的调度
// 只写一遍：同一段代码驱动本机工位与远程工位，`StationDef::strExecutor` 选哪一个。
#include "IStationExecutor.h"
#include "StationRunner.h"
#include <functional>

namespace quartz::link {

// 20261031 ZJH 本机工位执行器：四个动作直接调本进程的 StationRunner
class LocalExecutor : public IStationExecutor {
public:
    // 20260913 ZJH 换流程在本机等于「改方案 → 重装配」，那是组合根的事（main.cpp 的
    // fnApplyTopology 就是现成的那一段）。本类**不自己发明一套**：重装配要停工位、重建相机、
    // 重配通道池，在这里抄一遍必然与组合根那份走歪。所以做成注入，没注入就明确拒绝
    using FlowApplyFn = std::function<bool(const QString& strStation, const QByteArray& flowJson,
                                           quint32 nFlowVersion, QString* pErr)>;

    // 20261031 ZJH strStation 是工位名，runner 是本机那个工位的运行器（只借用，不持有）
    LocalExecutor(const QString& strStation, vision::StationRunner& runner);

    void setFlowApply(FlowApplyFn fn) { m_flowApply = std::move(fn); }  // 20261031 ZJH 注入组合根的换流程回调，不注入则 pushFlow 一律拒绝

    // 20260913 ZJH 结果入口。**本类不去抢工位的发布回调**：一个工位只能有一个发布者，
    // 抢过来的话界面那条链就断了（装配层把发布回调接的是 SignalBridge）。
    // 由组合根在它那条扇出链上调本函数，与「内核到界面只有一条通道」的分层约束一致
    void onRecord(const vision::RunRecord& rec);

    QString station() const override { return m_strStation; }  // 20261031 ZJH 返回构造时给的工位名
    bool    isReady() const override { return m_pRunner->isRunning(); }  // 20261031 ZJH 本机工位跑起来了才算能接活
    bool    pushFlow(const QByteArray& flowJson, quint32 nFlowVersion, QString* pErr) override;  // 20261031 ZJH 交给注入的换流程回调去重装配
    bool    setParam(const QString& strNode, const QString& strKey, const QVariant& value, QString* pErr) override;  // 20261031 ZJH 转交工位自己的逐键校验与写入
    bool    trigger(quint64 nPartNo, qint64 nMasterTsUs, QString* pErr) override;                // 20261031 ZJH 本机直接软触发，主机时间戳不用
    void    setRecordSink(vision::RecordPublisher fn) override { m_sink = std::move(fn); }       // 20261031 ZJH 记下结果回调，onRecord 收到记录时转给它

private:
    QString                  m_strStation;  // 20261031 ZJH 本执行器负责的工位名
    vision::StationRunner*   m_pRunner;     // 20261031 ZJH 借用的工位运行器，生命周期由组合根管
    FlowApplyFn              m_flowApply;   // 20261031 ZJH 换流程回调，为空表示本机不支持换流程
    vision::RecordPublisher  m_sink;        // 20261031 ZJH 结果回调，下游如件号汇总从这里收记录
};

}
