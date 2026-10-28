// 20260915 ZJH M3-T5：报警中心（见 AlarmCenter.h 头注）
#include "AlarmCenter.h"
#include "I18n.h"   // 20260930 ZJH P6g：trTool（插件给的检查项名 / 单位按界面语言上屏）
#include "CheckItem.h"   // 20260928 ZJH ⑤b P7：instanceTagText（SPC 报警来源里的「3 号穴」）
#include "Logger.h"   // 20260925 ZJH B3：新增的报警落日志
#include "Audit.h"    // 20261021 ZJH HC13-P5：确认报警记审计

#include <QDateTime>

namespace quartz::ui {

AlarmCenter::AlarmCenter(int nCapacity, QObject* pParent)
    : QObject(pParent), m_nCapacity(nCapacity < 1 ? 1 : nCapacity),
      m_strSession(QString::number(QDateTime::currentMSecsSinceEpoch(), 36)) {   // 20261021 ZJH HC13-P5：本进程的身份号前缀
    qRegisterMetaType<quartz::ui::AlarmRecord>("quartz::ui::AlarmRecord");   // 将来若有人队列连接 raised，元类型得已登记
}

quint64 AlarmCenter::raise(AlarmLevel level, const QString& strSource, const QString& strText, quint64 nPartNo) {
    // 20260915 ZJH 去重：同源同文且未确认的已有一条 → 不新增。相机断开会每秒来一条"断开"，台账里只该有一条
    for (AlarmRecord& r : m_vecRecords) {
        if (!r.bAcked && r.strSource == strSource && r.strText == strText) {
            // 20260915 ZJH 去重命中：不新增，计次并记最近件号。changed 照发——"×37"是操作员要看的信息；面板那头合并重摆
            ++r.nRepeat;
            if (nPartNo != 0) r.nPartNo = nPartNo;
            journal(QStringLiteral("repeat"), r);   // 20261021 ZJH HC13-P5：计次落盘（落盘出口自己节流）
            emit changed();
            return r.nId;
        }
    }
    AlarmRecord rec;
    rec.nId = m_nNextId++;
    rec.nTsMs = QDateTime::currentMSecsSinceEpoch();
    rec.level = level;
    rec.strSource = strSource;
    rec.strText = strText;
    rec.nPartNo = nPartNo;
    rec.strUid = m_strSession + QLatin1Char('-') + QString::number(rec.nId);   // 20261021 ZJH HC13-P5：跨重启的身份号
    m_vecRecords.push_back(rec);
    journal(QStringLiteral("raise"), rec);   // 20261021 ZJH HC13-P5：新增落盘
    while (m_vecRecords.size() > m_nCapacity) m_vecRecords.removeFirst();   // 环形：最旧的先丢（哪怕它还没确认——台账不是无限的）
    // 20260925 ZJH B3：**新增的报警落一行日志**。台账只在内存里，重启就没了；7x24 产线第二天问「夜里报过什么」，
    // 只有日志答得上来。只记新增的那一条——去重命中（同源同文未确认）不记，相机断开每秒一次也只一行
    QZ_LOGW("Alarm", QStringLiteral("[%1] %2 — %3").arg(level == AlarmLevel::Error ? QStringLiteral("错误") : QStringLiteral("警告"),
                                                        strSource, strText));
    emit raised(rec);
    emit changed();
    return rec.nId;
}

bool AlarmCenter::ack(quint64 nId) {
    for (AlarmRecord& r : m_vecRecords) {
        if (r.nId != nId) continue;
        if (r.bAcked) return false;
        r.bAcked = true;
        r.nAckTsMs = QDateTime::currentMSecsSinceEpoch();
        // 20261021 ZJH HC13-P5（设计 R5-5）：确认记审计（谁确认了哪条：用户名由审计上下文补）并落盘（按原身份号，下次开机不再恢复它）
        foundation::Audit::record(QStringLiteral("确认报警"), r.strSource, r.strText);
        journal(QStringLiteral("ack"), r);
        emit changed();
        return true;
    }
    return false;   // 不存在（可能已被环形丢掉）
}

int AlarmCenter::ackAll() {
    int n = 0;
    const qint64 nNow = QDateTime::currentMSecsSinceEpoch();
    for (AlarmRecord& r : m_vecRecords) {
        if (r.bAcked) continue;
        r.bAcked = true; r.nAckTsMs = nNow; ++n;
        foundation::Audit::record(QStringLiteral("确认报警"), r.strSource, r.strText);   // 20261021 ZJH HC13-P5：逐条记审计（同 ack）
        journal(QStringLiteral("ack"), r);                                                 // 20261021 ZJH HC13-P5：逐条落盘
    }
    if (n > 0) emit changed();
    return n;
}

int AlarmCenter::restore(const QVector<AlarmRecord>& vecRecords) {
    int nRestored = 0;   // 20261021 ZJH 恢复了几条
    for (const AlarmRecord& src : vecRecords) {
        if (src.bAcked) continue;   // 20261021 ZJH 已确认的不回填（历史看文件）
        bool bDup = false;          // 20261021 ZJH 同源同文已经有一条未确认的
        for (const AlarmRecord& r : m_vecRecords) bDup = bDup || (!r.bAcked && r.strSource == src.strSource && r.strText == src.strText);
        if (bDup) continue;
        AlarmRecord rec = src;      // 20261021 ZJH 身份号、时刻、计次、件号原样
        rec.nId = m_nNextId++;      // 20261021 ZJH 进程内号重新分配（面板按它确认）
        if (rec.strUid.isEmpty()) rec.strUid = m_strSession + QLatin1Char('-') + QString::number(rec.nId);   // 20261021 ZJH 没身份号的补一个
        m_vecRecords.push_back(rec);
        ++nRestored;
    }
    while (m_vecRecords.size() > m_nCapacity) m_vecRecords.removeFirst();   // 20261021 ZJH 环形上限照旧
    if (nRestored > 0) emit changed();
    return nRestored;
}

void AlarmCenter::clear() {
    m_vecRecords.clear();
    m_mapNgStreak.clear();
    m_mapRecent.clear();
    m_mapYieldLow.clear();
    emit changed();
}

int AlarmCenter::activeCount() const {
    int n = 0;
    for (const AlarmRecord& r : m_vecRecords) if (!r.bAcked) ++n;
    return n;
}

QVector<AlarmRecord> AlarmCenter::records() const {
    QVector<AlarmRecord> out;
    out.reserve(m_vecRecords.size());
    for (qsizetype i = m_vecRecords.size() - 1; i >= 0; --i) out.push_back(m_vecRecords[i]);   // 最新在前
    return out;
}

const AlarmRecord* AlarmCenter::find(quint64 nId) const {
    for (const AlarmRecord& r : m_vecRecords) if (r.nId == nId) return &r;
    return nullptr;
}

void AlarmCenter::onRecord(const quartz::ui::RecordView& view) {
    if (view.bAborted) return;   // 被停止的那一轮不算 OK 也不算 NG
    const QString strSource = tr("工位 %1").arg(view.strStation);
    // 20261021 ZJH HC13-P3（设计 R3-3）：漏检记录——硬触发工位的帧在队列里被丢了，这一件没检（按 NG 出给了 PLC）。
    // 报一条错误（同源同文去重：台账里一条 × N）；**不进**连续 NG / 良率滑窗——那两条是质量规则，漏检是设备 / 节拍问题，
    // 混进去会让「连续 NG 3 件」在丢帧时误报成质量问题
    if (view.bMissed) {
        // 20261021 ZJH 评审 B-I4 / A-N4：两种原因各一条（去重按原因分开）；带上件号（计次时换成最新那件的）
        raise(AlarmLevel::Error, strSource,
              view.nMissedKind == 2 ? tr("漏检：触发来时上一件还没检完，这一件没拍（已按 NG 出）")
                                    : tr("漏检：帧在队列里被丢弃，这一件没检（已按 NG 出）"),
              view.nPartNo);
        return;
    }
    // ---- 连续 NG ----
    int& nStreak = m_mapNgStreak[view.strStation];
    if (view.bOk) nStreak = 0;
    else if (++nStreak == m_rules.nNgStreak && m_rules.nNgStreak > 0) {
        raise(AlarmLevel::Error, strSource, tr("连续 NG %1 件").arg(nStreak));
    }
    // ---- 最近 M 件良率 ----
    if (m_rules.nYieldWindow > 0) {
        QVector<bool>& vecRecent = m_mapRecent[view.strStation];
        vecRecent.push_back(view.bOk);
        while (vecRecent.size() > m_rules.nYieldWindow) vecRecent.removeFirst();
        if (vecRecent.size() == m_rules.nYieldWindow) {
            int nOk = 0;
            for (bool b : vecRecent) if (b) ++nOk;
            const double dYield = static_cast<double>(nOk) / vecRecent.size();
            bool& bLow = m_mapYieldLow[view.strStation];
            if (dYield < m_rules.dYieldMin && !bLow) {
                bLow = true;   // 跌破报一次；回升到阈值之上后再跌破才会再报
                raise(AlarmLevel::Warn, strSource,
                      tr("最近 %1 件良率 %2%（低于 %3%）").arg(vecRecent.size()).arg(dYield * 100.0, 0, 'f', 1).arg(m_rules.dYieldMin * 100.0, 0, 'f', 0));
            } else if (dYield >= m_rules.dYieldMin) {
                bLow = false;
            }
        }
    }
}

void AlarmCenter::onCameraLink(const QString& strCam, bool bConnected, int nAttempt, int nReconnects, const QString& strDetail) {
    Q_UNUSED(nReconnects);
    if (bConnected) return;   // 重连成功不算报警；那条"断开"留着等人确认（现场要知道它断过）
    raise(AlarmLevel::Error, tr("相机 %1").arg(strCam),
          strDetail.isEmpty() ? tr("链路断开（第 %1 次重连）").arg(nAttempt)
                              : tr("链路断开：%1（第 %2 次重连）").arg(strDetail).arg(nAttempt));
}

void AlarmCenter::onCameraLoss(const QString& strCam, quint64 nNewLost) {
    if (nNewLost == 0) return;   // 20261021 ZJH 没有增量：不报
    // 20261021 ZJH 文案不带数量（带了每次都是新条目，台账被刷满）：去重计次说「又丢了几回」，数量进日志
    QZ_LOGW("Alarm", QStringLiteral("相机 %1 采集侧丢帧 %2 帧（池借不到 / 采集队列满）").arg(strCam).arg(nNewLost));
    raise(AlarmLevel::Error, tr("相机 %1").arg(strCam), tr("采集侧丢帧（池借不到 / 采集队列满）"));
}

void AlarmCenter::onWatchdog(const QString& strWorker, int nState, qint64 nSilentMs) {
    if (nState == 0) return;   // 0 = 正常（Watchdog::State 的第一个枚举值），恢复不报
    raise(AlarmLevel::Error, tr("看门狗 %1").arg(strWorker), tr("线程 %1 ms 无心跳").arg(nSilentMs));
}

void AlarmCenter::onSpcViolation(const QString& strStation, const QString& strNode, const QString& strItem, int nRule, quint64 nPartNo, int nCavity) {
    // 20260915 ZJH 件号不进文案（进 nPartNo）：进了文案每件都是新条目，12 工位 × 10 fps 就是每秒上百条——真机上主线程被面板重摆吃死
    QString strSource = QStringLiteral("SPC %1/%2/%3").arg(strStation, strNode, trTool(strItem));   // 20260930 ZJH P6g：项名上屏译（去重键同一口径，日志随界面语言，P6-j）
    if (nCavity >= 0) strSource += QLatin1Char('/') + abi::instanceTagText(nCavity, true);   // 20260928 ZJH ⑤b P7：分穴的序列各记一条
    raise(AlarmLevel::Warn, strSource, tr("触发规则 %1").arg(nRule), nPartNo);
}

}
