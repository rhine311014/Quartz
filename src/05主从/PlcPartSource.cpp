#include "PlcPartSource.h"
#include "Logger.h"
#include <QVector>

namespace quartz::link {

// 20261031 ZJH 构造：记下参数与通讯接口，并把不合法的参数夹回可用值
PlcPartSource::PlcPartSource(const Config& cfg, abi::ICommAccess& comm) : m_cfg(cfg), m_pComm(&comm) {
    if (m_cfg.nPollMs < 1) m_cfg.nPollMs = 1;  // 20261031 ZJH 轮询周期至少 1 毫秒，防止 0 或负数让每拍都读
    // 20260914 ZJH 只认 1 字与 2 字。别的值夹到 1——夹成「随便读几个字然后按前两个拼」
    // 会让一个配错的方案悄悄读出一个看着合理的数
    if (m_cfg.nWords != 2) m_cfg.nWords = 1;
}

// 20261031 ZJH 读件号寄存器，按字数与字序拼成一个件号，成功返回 true
bool PlcPartSource::readPartNo(quint64* pOut, QString* pErr) {
    QVector<quint16> words;  // 20261031 ZJH 读回的原始字
    if (!m_pComm->readWords(m_cfg.strChannel, m_cfg.nAddress, m_cfg.nWords, &words, pErr)) return false;  // 20261031 ZJH 一次读 nWords 个字，读失败时错误文本已在 pErr 里
    if (words.size() < m_cfg.nWords) {  // 20261031 ZJH 字数不够
        // 20260914 ZJH 读回来的字数不够就是错，不是「按有多少算多少」——
        // 少一个字会让 32 位件号少掉高 16 位，读数看着正常而实际差 65536 的整数倍
        if (pErr) *pErr = QStringLiteral("件号寄存器读回 %1 个字，要 %2 个").arg(words.size()).arg(m_cfg.nWords);   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
        return false;  // 20261031 ZJH 读数不完整，当作读失败
    }
    if (m_cfg.nWords == 1) { *pOut = words[0]; return true; }  // 20261031 ZJH 16 位件号直接取第一个字
    const quint32 nHi = m_cfg.bHighWordFirst ? words[0] : words[1];  // 20261031 ZJH 32 位时按配置的字序取高字
    const quint32 nLo = m_cfg.bHighWordFirst ? words[1] : words[0];  // 20261031 ZJH 另一个字是低字
    *pOut = (static_cast<quint64>(nHi) << 16) | nLo;                 // 20261031 ZJH 高字左移 16 位拼上低字
    return true;  // 20261031 ZJH 拼好的件号已写进 pOut
}

// 20261031 ZJH 推进一拍：到轮询时刻就读一次件号，按边沿检测决定出不出件
void PlcPartSource::tick(qint64 nNowUs) {
    if (nNowUs < m_nNextPollUs) return;  // 20261031 ZJH 没到轮询时刻，这拍什么都不做
    m_nNextPollUs = nNowUs + static_cast<qint64>(m_cfg.nPollMs) * 1000;  // 20261031 ZJH 先排好下一次轮询时刻，读失败也按周期重试
    { QMutexLocker locker(&m_statsMutex); ++m_stats.nPolls; }            // 20261031 ZJH 轮询次数加一，加锁是因为界面线程会读

    quint64 nNow = 0;  // 20261031 ZJH 这一拍读到的件号
    QString strErr;    // 20261031 ZJH 读失败时的原因
    if (!readPartNo(&nNow, &strErr)) {  // 20261031 ZJH 读件号寄存器失败
        { QMutexLocker locker(&m_statsMutex); ++m_stats.nReadFailures; }  // 20261031 ZJH 读失败计数加一
        // 20260914 ZJH 读失败**不改变状态**：下一拍照常再读。把它当成「没有件」而清掉 last，
        // 会让 PLC 恢复之后第一件被当成重复而漏掉
        int nSuppressed = 0;
        if (m_readThrottle.shouldLog(m_cfg.strChannel, 1, nNowUs, &nSuppressed))  // 20261031 ZJH 限流后才写日志，nSuppressed 是被压住的条数
            QZ_LOGW("PartSource", QStringLiteral("读件号寄存器失败（通道 %1 地址 %2）：%3%4")
                                      .arg(m_cfg.strChannel).arg(m_cfg.nAddress).arg(strErr)
                                      .arg(nSuppressed > 0 ? QStringLiteral("（期间压住 %1 条）").arg(nSuppressed) : QString()));
        return;  // 20261031 ZJH 这一拍不出件，状态保持不变
    }

    if (nNow == m_cfg.nIdleValue) return;          // 两件之间，没有件
    if (m_bHasLast && nNow == m_nLast) { QMutexLocker locker(&m_statsMutex); ++m_stats.nDuplicates; return; }   // 边沿检测：值没变就不是新件

    if (m_bHasLast) {  // 20261031 ZJH 有上一次的值才谈得上倒退或跳号，第一次读到的直接出件
        if (nNow < m_nLast) {  // 20261031 ZJH 件号变小
            // 20260914 ZJH 复位 / 换班清零 / 16 位回绕。**照常当新件**——把它当错误丢掉，
            // 复位之后整条线就再也不出件了，而现场看到的是「按了复位反而全停」
            { QMutexLocker locker(&m_statsMutex); ++m_stats.nRewinds; }
            QZ_LOGW("PartSource", QStringLiteral("件号从 %1 退到 %2（PLC 复位或回绕），按新件继续")  // 20261031 ZJH 记一条警告，写明从几退到几
                                      .arg(m_nLast).arg(nNow));
        } else if (nNow > m_nLast + 1) {  // 20261031 ZJH 跳号超过 1，中间有漏件
            // 20260914 ZJH 中间那些件本线一次都没检。必须计数并记 Warn——
            // 漏了而没人知道，等于给一批没检过的件盖了合格章
            const quint64 nGap = nNow - m_nLast - 1;
            { QMutexLocker locker(&m_statsMutex); m_stats.nMissed += nGap; }  // 20261031 ZJH 漏件数累加
            QZ_LOGW("PartSource", QStringLiteral("件号从 %1 跳到 %2，漏了 %3 件（本线一次都没检）")  // 20261031 ZJH 记一条警告，写明漏了几件
                                      .arg(m_nLast).arg(nNow).arg(nGap));
        }
    }

    m_bHasLast = true;  // 20261031 ZJH 从这次起有上一次的值了
    m_nLast = nNow;     // 20261031 ZJH 记下本次件号，供下一拍边沿检测
    {
        // 20260914 ZJH 三个数一把锁里一起更新：界面读到的必须是**同一瞬间**的快照，
        // 不能出现「件号已经是 43 而时刻还是第 42 件那一下」的半截状态
        QMutexLocker locker(&m_statsMutex);
        ++m_stats.nParts;  // 20261031 ZJH 出件计数加一
        m_stats.nLastPartNo = nNow;  // 20261031 ZJH 记下最近一件的件号
        m_stats.nLastPartUs = nNowUs;  // 20261031 ZJH 记下最近一件的时刻
    }
    // 20260914 ZJH 回调在**锁外**发：它会一路调到各工位的 trigger()，持锁发的话
    // 界面线程读一次统计就要等一趟网络往返
    if (m_sink) m_sink(nNow, nNowUs);
}

}
