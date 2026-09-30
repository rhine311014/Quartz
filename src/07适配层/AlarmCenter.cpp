// 20260915 ZJH M3-T5：报警中心（见 AlarmCenter.h 头注）
#include "AlarmCenter.h"
#include "I18n.h"   // 20260930 ZJH P6g：trTool（插件给的检查项名 / 单位按界面语言上屏）
#include "CheckItem.h"   // 20260928 ZJH ⑤b P7：instanceTagText（SPC 报警来源里的「3 号穴」）
#include "Logger.h"   // 20260925 ZJH B3：新增的报警落日志

#include <QDateTime>

namespace quartz::ui {

AlarmCenter::AlarmCenter(int nCapacity, QObject* pParent)
    : QObject(pParent), m_nCapacity(nCapacity < 1 ? 1 : nCapacity) {
    qRegisterMetaType<quartz::ui::AlarmRecord>("quartz::ui::AlarmRecord");   // 将来若有人队列连接 raised，元类型得已登记
}

quint64 AlarmCenter::raise(AlarmLevel level, const QString& strSource, const QString& strText, quint64 nPartNo) {
    // 20260915 ZJH 去重：同源同文且未确认的已有一条 → 不新增。相机断开会每秒来一条"断开"，台账里只该有一条
    for (AlarmRecord& r : m_vecRecords) {
        if (!r.bAcked && r.strSource == strSource && r.strText == strText) {
            // 20260915 ZJH 去重命中：不新增，计次并记最近件号。changed 照发——"×37"是操作员要看的信息；面板那头合并重摆
            ++r.nRepeat;
            if (nPartNo != 0) r.nPartNo = nPartNo;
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
    m_vecRecords.push_back(rec);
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
    }
    if (n > 0) emit changed();
    return n;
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
