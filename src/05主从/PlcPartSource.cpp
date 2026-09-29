#include "PlcPartSource.h"
#include "Logger.h"
#include <QVector>

namespace quartz::link {

PlcPartSource::PlcPartSource(const Config& cfg, abi::ICommAccess& comm) : m_cfg(cfg), m_pComm(&comm) {
    if (m_cfg.nPollMs < 1) m_cfg.nPollMs = 1;
    // 20260914 ZJH 只认 1 字与 2 字。别的值夹到 1——夹成「随便读几个字然后按前两个拼」
    // 会让一个配错的方案悄悄读出一个看着合理的数
    if (m_cfg.nWords != 2) m_cfg.nWords = 1;
}

bool PlcPartSource::readPartNo(quint64* pOut, QString* pErr) {
    QVector<quint16> words;
    if (!m_pComm->readWords(m_cfg.strChannel, m_cfg.nAddress, m_cfg.nWords, &words, pErr)) return false;
    if (words.size() < m_cfg.nWords) {
        // 20260914 ZJH 读回来的字数不够就是错，不是「按有多少算多少」——
        // 少一个字会让 32 位件号少掉高 16 位，读数看着正常而实际差 65536 的整数倍
        if (pErr) *pErr = QStringLiteral("件号寄存器读回 %1 个字，要 %2 个").arg(words.size()).arg(m_cfg.nWords);   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
        return false;
    }
    if (m_cfg.nWords == 1) { *pOut = words[0]; return true; }
    const quint32 nHi = m_cfg.bHighWordFirst ? words[0] : words[1];
    const quint32 nLo = m_cfg.bHighWordFirst ? words[1] : words[0];
    *pOut = (static_cast<quint64>(nHi) << 16) | nLo;
    return true;
}

void PlcPartSource::tick(qint64 nNowUs) {
    if (nNowUs < m_nNextPollUs) return;
    m_nNextPollUs = nNowUs + static_cast<qint64>(m_cfg.nPollMs) * 1000;
    { QMutexLocker locker(&m_statsMutex); ++m_stats.nPolls; }

    quint64 nNow = 0;
    QString strErr;
    if (!readPartNo(&nNow, &strErr)) {
        { QMutexLocker locker(&m_statsMutex); ++m_stats.nReadFailures; }
        // 20260914 ZJH 读失败**不改变状态**：下一拍照常再读。把它当成「没有件」而清掉 last，
        // 会让 PLC 恢复之后第一件被当成重复而漏掉
        int nSuppressed = 0;
        if (m_readThrottle.shouldLog(m_cfg.strChannel, 1, nNowUs, &nSuppressed))
            QZ_LOGW("PartSource", QStringLiteral("读件号寄存器失败（通道 %1 地址 %2）：%3%4")
                                      .arg(m_cfg.strChannel).arg(m_cfg.nAddress).arg(strErr)
                                      .arg(nSuppressed > 0 ? QStringLiteral("（期间压住 %1 条）").arg(nSuppressed) : QString()));
        return;
    }

    if (nNow == m_cfg.nIdleValue) return;          // 两件之间，没有件
    if (m_bHasLast && nNow == m_nLast) { QMutexLocker locker(&m_statsMutex); ++m_stats.nDuplicates; return; }   // 边沿检测：值没变就不是新件

    if (m_bHasLast) {
        if (nNow < m_nLast) {
            // 20260914 ZJH 复位 / 换班清零 / 16 位回绕。**照常当新件**——把它当错误丢掉，
            // 复位之后整条线就再也不出件了，而现场看到的是「按了复位反而全停」
            { QMutexLocker locker(&m_statsMutex); ++m_stats.nRewinds; }
            QZ_LOGW("PartSource", QStringLiteral("件号从 %1 退到 %2（PLC 复位或回绕），按新件继续")
                                      .arg(m_nLast).arg(nNow));
        } else if (nNow > m_nLast + 1) {
            // 20260914 ZJH 中间那些件本线一次都没检。必须计数并记 Warn——
            // 漏了而没人知道，等于给一批没检过的件盖了合格章
            const quint64 nGap = nNow - m_nLast - 1;
            { QMutexLocker locker(&m_statsMutex); m_stats.nMissed += nGap; }
            QZ_LOGW("PartSource", QStringLiteral("件号从 %1 跳到 %2，漏了 %3 件（本线一次都没检）")
                                      .arg(m_nLast).arg(nNow).arg(nGap));
        }
    }

    m_bHasLast = true;
    m_nLast = nNow;
    {
        // 20260914 ZJH 三个数一把锁里一起更新：界面读到的必须是**同一瞬间**的快照，
        // 不能出现「件号已经是 43 而时刻还是第 42 件那一下」的半截状态
        QMutexLocker locker(&m_statsMutex);
        ++m_stats.nParts;
        m_stats.nLastPartNo = nNow;
        m_stats.nLastPartUs = nNowUs;
    }
    // 20260914 ZJH 回调在**锁外**发：它会一路调到各工位的 trigger()，持锁发的话
    // 界面线程读一次统计就要等一趟网络往返
    if (m_sink) m_sink(nNow, nNowUs);
}

}
