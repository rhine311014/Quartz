#include "LocalExecutor.h"
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::link {

// 20261031 ZJH 构造：记下工位名，持有运行器的地址而不是拷贝
LocalExecutor::LocalExecutor(const QString& strStation, vision::StationRunner& runner)
    : m_strStation(strStation), m_pRunner(&runner) {}

// 20261031 ZJH 推方案：本机换流程交给组合根注入的回调去做
bool LocalExecutor::pushFlow(const QByteArray& flowJson, quint32 nFlowVersion, QString* pErr) {
    if (!m_flowApply) {  // 20261031 ZJH 没注入换流程回调
        // 20260913 ZJH 说清楚缺的是什么，而不是一句笼统的失败——更不能**假装成功**：
        // 主机会以为新方案已经在这一站跑了，接下来的结果全被按新方案解读
        if (pErr) *pErr = QCoreApplication::translate("LocalExecutor", "工位 %1 没有接流程应用回调，本机换流程要经组合根重装配").arg(m_strStation);
        return false;  // 20261031 ZJH 明确拒绝，不假装成功
    }
    return m_flowApply(m_strStation, flowJson, nFlowVersion, pErr);  // 20261031 ZJH 回调的成败与错误文本原样带回
}

// 20261031 ZJH 改参数：直接交给工位自己校验与写入
bool LocalExecutor::setParam(const QString& strNode, const QString& strKey, const QVariant& value, QString* pErr) {
    // 20260913 ZJH 直接交给工位自己的逐键校验（按 ParamSpec 校验、能修正的修正、不能的拒绝）。
    // 本类**不在这里加一层自己的校验**：两处校验迟早会走歪，而工位那一份是唯一有注册表的
    return m_pRunner->setParam(strNode, strKey, value, pErr);
}

bool LocalExecutor::trigger(quint64 nPartNo, qint64 /*nMasterTsUs*/, QString* pErr) {
    // 20260913 ZJH 主机时间戳在本机没有意义：本机就是主机，没有时钟偏移要折算
    if (!m_pRunner->isRunning()) {
        if (pErr) *pErr = QCoreApplication::translate("LocalExecutor", "工位 %1 没有运行").arg(m_strStation);  // 20261031 ZJH 工位没跑就不能触发，写明是哪个工位
        return false;  // 20261031 ZJH 拒绝触发
    }
    if (!m_pRunner->softTrigger(nPartNo)) {  // 20261031 ZJH 软触发被工位拒绝
        // 20260913 ZJH 软触发被拒有三种可能，工位那边各有原因：不是 Software 模式、
        // 上一次触发还在等帧（不叠加）、相机那一下没发出去。这里给出足以定位的那句话
        if (pErr) *pErr = QCoreApplication::translate("LocalExecutor", "工位 %1 拒绝软触发（非软触发模式、上一次触发仍在等帧、或相机未发出）").arg(m_strStation);
        return false;  // 20261031 ZJH 拒绝触发
    }
    return true;       // 20261031 ZJH 工位已接受这次软触发，结果稍后经 onRecord 回来
}

// 20261031 ZJH 组合根在扇出链上把本工位的每条记录喂进来
void LocalExecutor::onRecord(const vision::RunRecord& rec) {
    if (m_sink) m_sink(rec);  // 20261031 ZJH 有人接结果才转发，没接就丢弃
}

}
