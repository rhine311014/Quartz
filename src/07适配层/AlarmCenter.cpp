// 20260915 ZJH M3-T5：报警中心（见 AlarmCenter.h 头注）
#include "AlarmCenter.h"
#include "I18n.h"   // 20260930 ZJH P6g：trTool（插件给的检查项名 / 单位按界面语言上屏）
#include "CheckItem.h"   // 20260928 ZJH ⑤b P7：instanceTagText（SPC 报警来源里的「3 号穴」）
#include "Logger.h"   // 20260925 ZJH B3：新增的报警落日志
#include "Audit.h"    // 20261021 ZJH HC13-P5：确认报警记审计

#include <QDateTime>

namespace quartz::ui {

// 20261031 ZJH 构造：台账容量至少 1 条，身份号前缀取构造时刻，并注册报警记录的元类型
AlarmCenter::AlarmCenter(int nCapacity, QObject* pParent)
    : QObject(pParent), m_nCapacity(nCapacity < 1 ? 1 : nCapacity),
      m_strSession(QString::number(QDateTime::currentMSecsSinceEpoch(), 36)) {   // 20261021 ZJH HC13-P5：本进程的身份号前缀
    qRegisterMetaType<quartz::ui::AlarmRecord>("quartz::ui::AlarmRecord");   // 将来若有人队列连接 raised，元类型得已登记
}

// 20261031 ZJH 入账一条：同源同文未确认的已有就计次并交回它的号，否则新增、落盘、记日志并发信号
quint64 AlarmCenter::raise(AlarmLevel level, const QString& strSource, const QString& strText, quint64 nPartNo) {
    // 20260915 ZJH 去重：同源同文且未确认的已有一条 → 不新增。相机断开会每秒来一条"断开"，台账里只该有一条
    for (AlarmRecord& r : m_vecRecords) {
        // 20261031 ZJH 同源同文且还没确认：算同一条
        if (!r.bAcked && r.strSource == strSource && r.strText == strText) {
            // 20260915 ZJH 去重命中：不新增，计次并记最近件号。changed 照发——"×37"是操作员要看的信息；面板那头合并重摆
            ++r.nRepeat;
            if (nPartNo != 0) r.nPartNo = nPartNo;  // 20261031 ZJH 带了件号才换成最新的
            journal(QStringLiteral("repeat"), r);   // 20261021 ZJH HC13-P5：计次落盘（落盘出口自己节流）
            emit changed();  // 20261031 ZJH 通知面板重摆（计次也要显示）
            return r.nId;    // 20261031 ZJH 交回已有那条的号
        }
    }
    AlarmRecord rec;         // 20261031 ZJH 新的一条
    rec.nId = m_nNextId++;   // 20261031 ZJH 分配进程内号
    rec.nTsMs = QDateTime::currentMSecsSinceEpoch();  // 20261031 ZJH 发生时刻取墙钟
    rec.level = level;       // 20261031 ZJH 级别
    rec.strSource = strSource;                        // 20261031 ZJH 来源
    rec.strText = strText;   // 20261031 ZJH 一句人话
    rec.nPartNo = nPartNo;   // 20261031 ZJH 最近件号，0 表示无
    rec.strUid = m_strSession + QLatin1Char('-') + QString::number(rec.nId);   // 20261021 ZJH HC13-P5：跨重启的身份号
    m_vecRecords.push_back(rec);             // 20261031 ZJH 入账（最旧在前）
    journal(QStringLiteral("raise"), rec);   // 20261021 ZJH HC13-P5：新增落盘
    while (m_vecRecords.size() > m_nCapacity) m_vecRecords.removeFirst();   // 环形：最旧的先丢（哪怕它还没确认——台账不是无限的）
    // 20260925 ZJH B3：**新增的报警落一行日志**。台账只在内存里，重启就没了；7x24 产线第二天问「夜里报过什么」，
    // 只有日志答得上来。只记新增的那一条——去重命中（同源同文未确认）不记，相机断开每秒一次也只一行
    QZ_LOGW("Alarm", QStringLiteral("[%1] %2 — %3").arg(level == AlarmLevel::Error ? QStringLiteral("错误") : QStringLiteral("警告"),
                                                        strSource, strText));
    emit raised(rec);  // 20261031 ZJH 新增才发「raised」
    emit changed();    // 20261031 ZJH 通知面板重摆
    return rec.nId;    // 20261031 ZJH 交回新条目的号
}

// 20261031 ZJH 确认一条：找到且还没确认就盖确认时刻、记审计、落盘，否则交回假
bool AlarmCenter::ack(quint64 nId) {
    // 20261031 ZJH 按进程内号找
    for (AlarmRecord& r : m_vecRecords) {
        if (r.nId != nId) continue;  // 20261031 ZJH 不是这条：看下一条
        if (r.bAcked) return false;  // 20261031 ZJH 已确认过：不重复确认
        r.bAcked = true;             // 20261031 ZJH 标为已确认
        r.nAckTsMs = QDateTime::currentMSecsSinceEpoch();  // 20261031 ZJH 确认时刻取墙钟
        // 20261021 ZJH HC13-P5（设计 R5-5）：确认记审计（谁确认了哪条：用户名由审计上下文补）并落盘（按原身份号，下次开机不再恢复它）
        foundation::Audit::record(QStringLiteral("确认报警"), r.strSource, r.strText);
        journal(QStringLiteral("ack"), r);                 // 20261031 ZJH 按原身份号落一条确认事件
        emit changed();  // 20261031 ZJH 通知面板重摆
        return true;     // 20261031 ZJH 确认成功
    }
    return false;   // 不存在（可能已被环形丢掉）
}

// 20261031 ZJH 确认全部未确认的报警，交回确认了几条
int AlarmCenter::ackAll() {
    int n = 0;  // 20261031 ZJH 本次确认的条数
    const qint64 nNow = QDateTime::currentMSecsSinceEpoch();  // 20261031 ZJH 统一用同一个确认时刻
    // 20261031 ZJH 逐条确认
    for (AlarmRecord& r : m_vecRecords) {
        if (r.bAcked) continue;  // 20261031 ZJH 已确认的跳过
        r.bAcked = true; r.nAckTsMs = nNow; ++n;              // 20261031 ZJH 标确认、盖时刻、计数
        foundation::Audit::record(QStringLiteral("确认报警"), r.strSource, r.strText);   // 20261021 ZJH HC13-P5：逐条记审计（同 ack）
        journal(QStringLiteral("ack"), r);                                                 // 20261021 ZJH HC13-P5：逐条落盘
    }
    if (n > 0) emit changed();  // 20261031 ZJH 确认了才通知面板
    return n;                   // 20261031 ZJH 交回确认了几条
}

// 20261031 ZJH 开机恢复上次留下的未确认报警：跳过已确认与同源同文重复的，重新分配进程内号
int AlarmCenter::restore(const QVector<AlarmRecord>& vecRecords) {
    int nRestored = 0;   // 20261021 ZJH 恢复了几条
    // 20261031 ZJH 逐条看要不要回填
    for (const AlarmRecord& src : vecRecords) {
        if (src.bAcked) continue;   // 20261021 ZJH 已确认的不回填（历史看文件）
        bool bDup = false;          // 20261021 ZJH 同源同文已经有一条未确认的
        // 20261031 ZJH 在现有台账里找同源同文且未确认的
        for (const AlarmRecord& r : m_vecRecords) bDup = bDup || (!r.bAcked && r.strSource == src.strSource && r.strText == src.strText);
        if (bDup) continue;         // 20261031 ZJH 已有一条：跳过
        AlarmRecord rec = src;      // 20261021 ZJH 身份号、时刻、计次、件号原样
        rec.nId = m_nNextId++;      // 20261021 ZJH 进程内号重新分配（面板按它确认）
        if (rec.strUid.isEmpty()) rec.strUid = m_strSession + QLatin1Char('-') + QString::number(rec.nId);   // 20261021 ZJH 没身份号的补一个
        m_vecRecords.push_back(rec);  // 20261031 ZJH 入账
        ++nRestored;                  // 20261031 ZJH 恢复条数加一，最后交回给调用方
    }
    while (m_vecRecords.size() > m_nCapacity) m_vecRecords.removeFirst();   // 20261021 ZJH 环形上限照旧
    if (nRestored > 0) emit changed();  // 20261031 ZJH 恢复了才通知面板
    return nRestored;                   // 20261031 ZJH 交回恢复了几条
}

// 20261031 ZJH 清空台账与两条规则的滑窗状态（换方案、停机时）
void AlarmCenter::clear() {
    m_vecRecords.clear();  // 20261031 ZJH 清台账
    m_mapNgStreak.clear();  // 20261031 ZJH 清各工位连续 NG 计数
    m_mapRecent.clear();    // 20261031 ZJH 清各工位良率滑窗
    m_mapYieldLow.clear();  // 20261031 ZJH 清良率低状态
    emit changed();         // 20261031 ZJH 通知面板重摆
}

// 20261031 ZJH 未确认的报警条数
int AlarmCenter::activeCount() const {
    int n = 0;  // 20261031 ZJH 未确认的条数，从 0 数起
    for (const AlarmRecord& r : m_vecRecords) if (!r.bAcked) ++n;  // 20261031 ZJH 数未确认的
    return n;   // 20261031 ZJH 交回条数
}

// 20261031 ZJH 台账拷贝，最新在前
QVector<AlarmRecord> AlarmCenter::records() const {
    QVector<AlarmRecord> out;  // 20261031 ZJH 交回的拷贝
    out.reserve(m_vecRecords.size());  // 20261031 ZJH 按条数预留
    for (qsizetype i = m_vecRecords.size() - 1; i >= 0; --i) out.push_back(m_vecRecords[i]);   // 最新在前
    return out;                        // 20261031 ZJH 交回最新在前的台账拷贝
}

// 20261031 ZJH 按进程内号找一条，找不到返回空指针
const AlarmRecord* AlarmCenter::find(quint64 nId) const {
    for (const AlarmRecord& r : m_vecRecords) if (r.nId == nId) return &r;  // 20261031 ZJH 逐条比对，命中交回地址
    return nullptr;  // 20261031 ZJH 没找到（可能已被环形丢掉）
}

// 20261031 ZJH 收每一条运行记录：漏检单独报，其余算连续 NG 与最近 M 件良率
void AlarmCenter::onRecord(const quartz::ui::RecordView& view) {
    if (view.bAborted) return;   // 被停止的那一轮不算 OK 也不算 NG
    const QString strSource = tr("工位 %1").arg(view.strStation);  // 20261031 ZJH 报警来源：工位名
    // 20261021 ZJH HC13-P3（设计 R3-3）：漏检记录——硬触发工位的帧在队列里被丢了，这一件没检（按 NG 出给了 PLC）。
    // 报一条错误（同源同文去重：台账里一条 × N）；**不进**连续 NG / 良率滑窗——那两条是质量规则，漏检是设备 / 节拍问题，
    // 混进去会让「连续 NG 3 件」在丢帧时误报成质量问题
    if (view.bMissed) {
        // 20261021 ZJH 评审 B-I4 / A-N4：两种原因各一条（去重按原因分开）；带上件号（计次时换成最新那件的）
        raise(AlarmLevel::Error, strSource,
              view.nMissedKind == 2 ? tr("漏检：触发来时上一件还没检完，这一件没拍（已按 NG 出）")
                                    : tr("漏检：帧在队列里被丢弃，这一件没检（已按 NG 出）"),
              view.nPartNo);
        return;  // 20261031 ZJH 漏检不进连续 NG 与良率滑窗
    }
    // ---- 连续 NG ----
    int& nStreak = m_mapNgStreak[view.strStation];
    if (view.bOk) nStreak = 0;  // 20261031 ZJH OK 一件就把连续 NG 清零
    else if (++nStreak == m_rules.nNgStreak && m_rules.nNgStreak > 0) {  // 20261031 ZJH NG：计数加一，恰好等于阈值时报一次
        raise(AlarmLevel::Error, strSource, tr("连续 NG %1 件").arg(nStreak));  // 20261031 ZJH 报一条错误：连续 NG 件数
    }
    // ---- 最近 M 件良率 ----
    if (m_rules.nYieldWindow > 0) {
        QVector<bool>& vecRecent = m_mapRecent[view.strStation];  // 20261031 ZJH 这个工位的良率滑窗
        vecRecent.push_back(view.bOk);  // 20261031 ZJH 记这一件的 OK、NG
        while (vecRecent.size() > m_rules.nYieldWindow) vecRecent.removeFirst();  // 20261031 ZJH 滑窗超长从最旧的丢
        // 20261031 ZJH 滑窗满了才算良率
        if (vecRecent.size() == m_rules.nYieldWindow) {
            int nOk = 0;                // 20261031 ZJH 滑窗里的 OK 件数
            for (bool b : vecRecent) if (b) ++nOk;  // 20261031 ZJH 数 OK
            const double dYield = static_cast<double>(nOk) / vecRecent.size();  // 20261031 ZJH 最近 M 件良率
            bool& bLow = m_mapYieldLow[view.strStation];                        // 20261031 ZJH 这个工位是否已处于良率低状态
            // 20261031 ZJH 跌破阈值且之前不在低状态：报一次
            if (dYield < m_rules.dYieldMin && !bLow) {
                bLow = true;   // 跌破报一次；回升到阈值之上后再跌破才会再报
                // 20261031 ZJH 报一条警告：最近几件、良率多少、阈值多少
                raise(AlarmLevel::Warn, strSource,
                      tr("最近 %1 件良率 %2%（低于 %3%）").arg(vecRecent.size()).arg(dYield * 100.0, 0, 'f', 1).arg(m_rules.dYieldMin * 100.0, 0, 'f', 0));
            } else if (dYield >= m_rules.dYieldMin) {  // 20261031 ZJH 回升到阈值及以上
                bLow = false;  // 20261031 ZJH 清掉低状态，下次跌破再报
            }
        }
    }
}

// 20261031 ZJH 相机通断变化：断开才报错误，重连成功不报
void AlarmCenter::onCameraLink(const QString& strCam, bool bConnected, int nAttempt, int nReconnects, const QString& strDetail) {
    Q_UNUSED(nReconnects);    // 20261031 ZJH 累计重连次数不进文案
    if (bConnected) return;   // 重连成功不算报警；那条"断开"留着等人确认（现场要知道它断过）
    // 20261031 ZJH 报一条错误：来源是相机，文案带说明与第几次重连
    raise(AlarmLevel::Error, tr("相机 %1").arg(strCam),
          strDetail.isEmpty() ? tr("链路断开（第 %1 次重连）").arg(nAttempt)
                              : tr("链路断开：%1（第 %2 次重连）").arg(strDetail).arg(nAttempt));
}

// 20261031 ZJH 相机采集侧丢帧：有增量才报，数量只进日志
void AlarmCenter::onCameraLoss(const QString& strCam, quint64 nNewLost) {
    if (nNewLost == 0) return;   // 20261021 ZJH 没有增量：不报
    // 20261021 ZJH 文案不带数量（带了每次都是新条目，台账被刷满）：去重计次说「又丢了几回」，数量进日志
    QZ_LOGW("Alarm", QStringLiteral("相机 %1 采集侧丢帧 %2 帧（池借不到 / 采集队列满）").arg(strCam).arg(nNewLost));
    // 20261031 ZJH 报一条错误（同源同文去重计次）
    raise(AlarmLevel::Error, tr("相机 %1").arg(strCam), tr("采集侧丢帧（池借不到 / 采集队列满）"));
}

// 20261031 ZJH 看门狗：线程静默才报，恢复不报
void AlarmCenter::onWatchdog(const QString& strWorker, int nState, qint64 nSilentMs) {
    if (nState == 0) return;   // 0 = 正常（Watchdog::State 的第一个枚举值），恢复不报
    // 20261031 ZJH 报一条错误：哪个线程多少毫秒没心跳
    raise(AlarmLevel::Error, tr("看门狗 %1").arg(strWorker), tr("线程 %1 ms 无心跳").arg(nSilentMs));
}

// 20261031 ZJH SPC 违规：来源拼成工位、节点、检查项（分穴的再加穴号），件号不进文案
void AlarmCenter::onSpcViolation(const QString& strStation, const QString& strNode, const QString& strItem, int nRule, quint64 nPartNo, int nCavity) {
    // 20260915 ZJH 件号不进文案（进 nPartNo）：进了文案每件都是新条目，12 工位 × 10 fps 就是每秒上百条——真机上主线程被面板重摆吃死
    QString strSource = QStringLiteral("SPC %1/%2/%3").arg(strStation, strNode, trTool(strItem));   // 20260930 ZJH P6g：项名上屏译（去重键同一口径，日志随界面语言，P6-j）
    if (nCavity >= 0) strSource += QLatin1Char('/') + abi::instanceTagText(nCavity, true);   // 20260928 ZJH ⑤b P7：分穴的序列各记一条
    raise(AlarmLevel::Warn, strSource, tr("触发规则 %1").arg(nRule), nPartNo);                   // 20261031 ZJH 报一条警告：触发了第几条规则
}

}
