#include "LocalExecutor.h"
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::link {

LocalExecutor::LocalExecutor(const QString& strStation, vision::StationRunner& runner)
    : m_strStation(strStation), m_pRunner(&runner) {}

bool LocalExecutor::pushFlow(const QByteArray& flowJson, quint32 nFlowVersion, QString* pErr) {
    if (!m_flowApply) {
        // 20260913 ZJH 说清楚缺的是什么，而不是一句笼统的失败——更不能**假装成功**：
        // 主机会以为新方案已经在这一站跑了，接下来的结果全被按新方案解读
        if (pErr) *pErr = QCoreApplication::translate("LocalExecutor", "工位 %1 没有接流程应用回调，本机换流程要经组合根重装配").arg(m_strStation);
        return false;
    }
    return m_flowApply(m_strStation, flowJson, nFlowVersion, pErr);
}

bool LocalExecutor::setParam(const QString& strNode, const QString& strKey, const QVariant& value, QString* pErr) {
    // 20260913 ZJH 直接交给工位自己的逐键校验（按 ParamSpec 校验、能修正的修正、不能的拒绝）。
    // 本类**不在这里加一层自己的校验**：两处校验迟早会走歪，而工位那一份是唯一有注册表的
    return m_pRunner->setParam(strNode, strKey, value, pErr);
}

bool LocalExecutor::trigger(quint64 nPartNo, qint64 /*nMasterTsUs*/, QString* pErr) {
    // 20260913 ZJH 主机时间戳在本机没有意义：本机就是主机，没有时钟偏移要折算
    if (!m_pRunner->isRunning()) {
        if (pErr) *pErr = QCoreApplication::translate("LocalExecutor", "工位 %1 没有运行").arg(m_strStation);
        return false;
    }
    if (!m_pRunner->softTrigger(nPartNo)) {
        // 20260913 ZJH 软触发被拒有三种可能，工位那边各有原因：不是 Software 模式、
        // 上一次触发还在等帧（不叠加）、相机那一下没发出去。这里给出足以定位的那句话
        if (pErr) *pErr = QCoreApplication::translate("LocalExecutor", "工位 %1 拒绝软触发（非软触发模式、上一次触发仍在等帧、或相机未发出）").arg(m_strStation);
        return false;
    }
    return true;
}

void LocalExecutor::onRecord(const vision::RunRecord& rec) {
    if (m_sink) m_sink(rec);
}

}
