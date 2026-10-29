#include "RemoteExecutor.h"
#include "LinkConfig.h"   // 20260914 ZJH HC10：flowAllowedOnSlave（只许主机用的算子）
#include "Logger.h"
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::link {

RemoteExecutor::RemoteExecutor(const QString& strStation, ILinkSender& sender)
    : m_strStation(strStation), m_pSender(&sender) {}

bool RemoteExecutor::pushFlow(const QByteArray& flowJson, quint32 nFlowVersion, QString* pErr) {
    // 20260914 ZJH HC10（用户 2026-09-14 裁定「拦，并报明是哪个工位哪个节点」）：
    // 从机不许跑 PLC 类算子（架构文档 §8.2：PLC 是主机全线唯一出口）。
    // **拦在这里**而不是拦在从机侧：拦在这里，方案根本不会离开主机，现场看到的是
    // 「推方案失败 + 一句说清是哪一行」；拦在从机侧的话方案已经过了网，
    // 而主机那边只会收到一条 Ack 说「拒了」——要再翻一次日志才知道拒在哪
    if (!flowAllowedOnSlave(m_strStation, flowJson, pErr)) return false;
    // 20260914 ZJH HC11：参数规格闸。同样拦在主机这边——方案不离开主机，现场看到的是
    // 「推方案失败 + 一句点名哪个算子哪些键」，而不是从机那头一条 Ack 说「拒了」
    if (m_pushGate && !m_pushGate(flowJson, pErr)) return false;
    PushFlowMsg m;
    m.strStation = m_strStation;
    m.flowJson = flowJson;        // 原样转发不解释
    m.nFlowVersion = nFlowVersion;
    return m_pSender->send(LinkMsgType::PushFlow, m.toPayload(), pErr);
}

bool RemoteExecutor::setParam(const QString& strNode, const QString& strKey, const QVariant& value, QString* pErr) {
    // 20260913 ZJH 这里**不做参数校验**：注册表在从机那一端，只有它知道这个算子的规格。
    // 在主机猜一遍的话，两端规格不同的那一天（正是滚动升级要面对的那一天）会出现
    // 「主机说合法、从机说越界」的互相矛盾，而主机那句是没有依据的
    SetParamMsg m;
    m.strStation = m_strStation;
    m.strNode = strNode;
    m.strKey = strKey;
    m.strValueJson = encodeParamValue(value);
    if (m.strValueJson.isEmpty()) {
        // 20260913 ZJH 编不出来就别发。能走到这里的是 QJsonValue 装不下的类型
        // （自定义 QVariant、QImage 之类），发一条空值过去等于让从机把参数设成零值
        if (pErr) *pErr = QCoreApplication::translate("RemoteExecutor", "参数 %1.%2 的值无法编成 JSON（类型 %3）")
                              .arg(strNode, strKey, QString::fromLatin1(value.typeName()));
        return false;
    }
    return m_pSender->send(LinkMsgType::SetParam, m.toPayload(), pErr);
}

bool RemoteExecutor::trigger(quint64 nPartNo, qint64 nMasterTsUs, QString* pErr) {
    if (m_triggerGate && !m_triggerGate(pErr)) return false;   // 20261018 ZJH Q13f-T4（设计 R7）：从机报了产线没在跑：不发（原因已写）
    TriggerMsg m;
    m.strStation = m_strStation;
    m.nPartNo = nPartNo;
    m.nMasterTsUs = nMasterTsUs;   // 从机按时钟偏移折算，见架构文档 §8.4 的四时间戳往返法
    return m_pSender->send(LinkMsgType::Trigger, m.toPayload(), pErr);
}

bool RemoteExecutor::dispatch(const LinkFrame& frame) {
    if (frame.type != LinkMsgType::RunRecord) return false;
    RunRecordMsg m;
    QString strErr;
    if (!RunRecordMsg::fromPayload(frame.payload, &m, &strErr)) {
        // 20260913 ZJH 解不出来的上报**不能静默丢**：那是「结果没回来」的一种，
        // 而它与「从机还没跑完」在主机看来一模一样。记下来，好让现场查得到
        QZ_LOGW("RemoteExecutor", QStringLiteral("工位 %1 收到解不开的运行记录：%2").arg(m_strStation, strErr));
        return false;
    }
    if (m.strStation != m_strStation) return false;   // 不是我的，原样让给下一个

    // 20260914 ZJH HC10：是我的，但是用**另一份方案**算出来的——丢弃。返回 true：这一帧
    // 已经被消化（它确实是这个工位的），不该再让给下一个执行器去猜。
    // 两边任一是 0 都不比：0 = 未知，拿未知去判错比不判更糟
    if (m_nExpectedFlow != 0 && m.nFlowVersion != 0 && m.nFlowVersion != m_nExpectedFlow) {
        m_nStale.fetch_add(1);
        if (m_stale) m_stale(m.nFlowVersion, m_nExpectedFlow);
        return true;
    }

    vision::RunRecord rec;
    rec.strStation = m.strStation;
    rec.nRunSeq = m.nRunSeq;
    rec.nPartNo = m.nPartNo;
    rec.bOk = m.bOk;
    // 20261029 ZJH 审核 A3（README ⑧「对时只报偏移……消费者自己加偏移」）：完成时刻是从机自己的单调时钟，两台机开机时刻不同、差多少是随机的——
    // 接了对时就折成主机时钟再交出（还没对上时 toMasterUs 原样返回）；原来原样交给判定回调与记录视图。0 = 老版本没给，照留 0（不折出一个负的时刻）
    rec.nDoneTsUs = (m_pTimeSync && m.nDoneTsUs != 0) ? m_pTimeSync->toMasterUs(m.nDoneTsUs) : m.nDoneTsUs;
    rec.report.nTotalUs = m.nTotalUs;
    rec.report.bOk = m.bOk;
    // 20260913 ZJH 像素不上线（LinkMessage.h 的明文），所以 pFrame / pDisplay 恒为空，
    // 而 bHasFrame 照实说「那一轮本来有没有帧」——这两件事不是一回事，07适配层/README
    // 早就把这条契约立好了：**bHasFrame 为真也可能没有像素**。
    // 要看图就另发 RequestImage 按 ImageChunk 取，不是把图挂在每条记录上（一条 10 fps 的线
    // 那样会占满百兆网，而绝大多数记录根本没人看）
    rec.bHasFrame = m.bHasFrame;
    // 20260913 ZJH nFrameId / nFrameTsUs / source 报文里没有，保持缺省。
    // 主机侧**不该依赖**它们；真要用，先给 RunRecordMsg 加字段（加字段是安全的，
    // 同协议大版本下多出来的字段一律忽略）
    if (m_sink) m_sink(rec);
    return true;
}

}
