#pragma once
// 20260913 ZJH HC6-T5：本机工位的执行器。**一行网络代码都没有**——四个动作直接落在
// `StationRunner` 上。它存在的理由不是「本机也需要一层包装」，而是让主机侧的调度
// 只写一遍：同一段代码驱动本机工位与远程工位，`StationDef::strExecutor` 选哪一个。
#include "IStationExecutor.h"
#include "StationRunner.h"
#include <functional>

namespace quartz::link {

class LocalExecutor : public IStationExecutor {
public:
    // 20260913 ZJH 换流程在本机等于「改方案 → 重装配」，那是组合根的事（main.cpp 的
    // fnApplyTopology 就是现成的那一段）。本类**不自己发明一套**：重装配要停工位、重建相机、
    // 重配通道池，在这里抄一遍必然与组合根那份走歪。所以做成注入，没注入就明确拒绝
    using FlowApplyFn = std::function<bool(const QString& strStation, const QByteArray& flowJson,
                                           quint32 nFlowVersion, QString* pErr)>;

    LocalExecutor(const QString& strStation, vision::StationRunner& runner);

    void setFlowApply(FlowApplyFn fn) { m_flowApply = std::move(fn); }

    // 20260913 ZJH 结果入口。**本类不去抢工位的发布回调**：一个工位只能有一个发布者，
    // 抢过来的话界面那条链就断了（装配层把发布回调接的是 SignalBridge）。
    // 由组合根在它那条扇出链上调本函数，与「内核到界面只有一条通道」的分层约束一致
    void onRecord(const vision::RunRecord& rec);

    QString station() const override { return m_strStation; }
    bool    isReady() const override { return m_pRunner->isRunning(); }
    bool    pushFlow(const QByteArray& flowJson, quint32 nFlowVersion, QString* pErr) override;
    bool    setParam(const QString& strNode, const QString& strKey, const QVariant& value, QString* pErr) override;
    bool    trigger(quint64 nPartNo, qint64 nMasterTsUs, QString* pErr) override;
    void    setRecordSink(vision::RecordPublisher fn) override { m_sink = std::move(fn); }

private:
    QString                  m_strStation;
    vision::StationRunner*   m_pRunner;
    FlowApplyFn              m_flowApply;
    vision::RecordPublisher  m_sink;
};

}
