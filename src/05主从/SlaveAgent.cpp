#include "SlaveAgent.h"
#include "LinkConfig.h"   // 20260914 ZJH HC10：flowFingerprint——推方案成功后从推来的那份重算指纹
#include "Logger.h"
#include "Clock.h"
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::link {

SlaveAgent::SlaveAgent(const Config& cfg, ILinkSender& sender) : m_cfg(cfg), m_pSender(&sender) {
    if (m_cfg.nMaxBufferedRecords < 1) m_cfg.nMaxBufferedRecords = 1;
    if (m_cfg.nResendPerPoll < 1) m_cfg.nResendPerPoll = 1;
    if (m_cfg.nImageChunkBytes < 1024) m_cfg.nImageChunkBytes = 1024;
}

QByteArray SlaveAgent::heartbeatPayload() const {
    HeartbeatMsg hb;
    if (m_status) hb = m_status();
    QMutexLocker locker(&m_mutex);
    // 20260913 ZJH 上行丢弃数**无论如何都要带**：组合根忘了接 StatusFn 时，
    // 主机至少还知道那一段有没有洞
    hb.nUplinkDropped = m_stats.nRecordsDropped;
    hb.mapLastPartNo = m_mapLastPartNo;   // 20260914 ZJH HC9：主机靠它发现件号错位
    hb.mapFlowVersion = m_mapFlowVersion;  // 20260914 ZJH HC10：主机靠它发现两台机方案不一致
    // 20261018 ZJH Q13f-T1：产线状态（设过才带；主机靠它对账发启动、远程工位的触发认它）
    hb.bHasLine = m_bHasLine;
    hb.nLineCode = m_nLineCode;        // 20261018 ZJH 状态码
    hb.nLineBits = m_nLineBits;        // 20261018 ZJH 状态位
    hb.strLineError = m_strLineError;  // 20261018 ZJH 出错原因
    return hb.toPayload();
}

void SlaveAgent::setFlowVersion(const QString& strStation, quint32 nFlowVersion) {
    QMutexLocker locker(&m_mutex);
    m_mapFlowVersion.insert(strStation, nFlowVersion);
}

void SlaveAgent::addStation(const QString& strStation, IStationExecutor* pExecutor) {
    if (pExecutor) m_mapStations.insert(strStation, pExecutor);
}

void SlaveAgent::setStatusProvider(StatusFn fn) { m_status = std::move(fn); }

// 20261018 ZJH Q13f-T1：记下本机产线此刻的状态（见头文件）
void SlaveAgent::setLineStatus(int nCode, quint16 nBits, const QString& strError) {
    QMutexLocker locker(&m_mutex);   // 20261018 ZJH 与 heartbeatPayload 互斥
    m_bHasLine = true;               // 20261018 ZJH 设过了：心跳从此带 line 段
    m_nLineCode = nCode;             // 20261018 ZJH 状态码
    m_nLineBits = nBits;             // 20261018 ZJH 状态位
    m_strLineError = strError;       // 20261018 ZJH 出错原因
}

// 20261018 ZJH Q13f-T1：开 / 关工位门（见头文件）——取派发同一把锁：关门返回时，正在派的那一条已经派完
void SlaveAgent::setStationsOpen(bool bOpen) {
    QMutexLocker gate(&m_gateMutex);   // 20261018 ZJH 等在途的触发 / 改参派完
    m_bStationsOpen = bOpen;           // 20261018 ZJH 之后来的按它判
}

bool SlaveAgent::stationsOpen() const {  // 20261019 ZJH 工位门开没开（见头文件）
    QMutexLocker gate(&m_gateMutex);   // 20261018 ZJH 与派发互斥
    return m_bStationsOpen;            // 20261018 ZJH 此刻开没开
}

// 20261019 ZJH Q13f 评审 A-C2 / B-C1：清掉各工位记的最后件号（见头文件）
void SlaveAgent::resetPartTracking() {
    QMutexLocker locker(&m_mutex);   // 20261019 ZJH 与 onRecord（工位线程）/ heartbeatPayload（链路线程）互斥
    m_mapLastPartNo.clear();         // 20261019 ZJH 上一轮的作废
}

IStationExecutor* SlaveAgent::executorOf(const QString& strStation) const {
    const auto it = m_mapStations.constFind(strStation);
    return it == m_mapStations.constEnd() ? nullptr : it.value();
}

void SlaveAgent::ack(quint32 nCmdSeq, bool bOk, const QString& strError) {
    AckMsg a;
    a.nAckSeq = nCmdSeq;
    a.bOk = bOk;
    a.strError = strError;
    QString strIgnored;
    m_pSender->send(LinkMsgType::Ack, a.toPayload(), &strIgnored);   // 尽力而为：链路断了就断了
    QMutexLocker locker(&m_mutex);
    if (bOk) ++m_stats.nCmdOk; else ++m_stats.nCmdRejected;
    if (!bOk) QZ_LOGW("SlaveAgent", QStringLiteral("拒绝命令（seq %1）：%2").arg(nCmdSeq).arg(strError));
}

QByteArray SlaveAgent::encodeRecord(const vision::RunRecord& rec, quint32 nFlowVersion) {
    RunRecordMsg m;
    m.nFlowVersion = nFlowVersion;   // 20260914 ZJH HC10：这条记录是用哪份方案算的
    m.strStation = rec.strStation;
    m.nPartNo = rec.nPartNo;
    m.nRunSeq = rec.nRunSeq;
    m.bOk = rec.bOk;
    m.nTotalUs = rec.report.nTotalUs;
    m.nDoneTsUs = rec.nDoneTsUs;
    m.bHasFrame = rec.bHasFrame;
    return m.toPayload();
}

void SlaveAgent::bufferLocked(const QByteArray& payload) {
    m_lstBuffer.append(payload);
    // 20260913 ZJH 环满丢**最旧**：断网期间产线仍在跑，重连后主机最想知道的是现在什么情况。
    // 丢掉的条数累计上报（心跳的 nUplinkDropped）——主机必须知道那一段有个洞
    while (m_lstBuffer.size() > m_cfg.nMaxBufferedRecords) {
        m_lstBuffer.removeFirst();
        ++m_stats.nRecordsDropped;
    }
    m_stats.nRecordsBuffered = static_cast<quint64>(m_lstBuffer.size());
}

void SlaveAgent::onRecord(const vision::RunRecord& rec) {
    // 20260914 ZJH **一律先进缓冲，绝不在这里发**（理由见头文件）。本函数在工位线程上跑，
    // 而链路的 socket 只许在链路线程上碰。真正发出去由 poll() 做，最多晚一个 tick。
    // 顺带的好处：「在线直发 / 离线缓着」两条路合成一条，少一处会走歪的分支——
    // HC6 那版里「发失败也要进缓冲」是靠一句注释维持的，现在它是结构上唯一的可能
    QMutexLocker locker(&m_mutex);
    // 20260914 ZJH HC10：盖上这一站现在跑的方案指纹。没登记过就是 0（未知），主机对 0 不判
    const QByteArray payload = encodeRecord(rec, m_mapFlowVersion.value(rec.strStation, 0));
    // 20260914 ZJH HC9：记下这一站最后出的那个件号。件号为 0（未知）时不记——
    // 记了的话主机比对时会看到一个永远停在 0 的数，那比没有更误导
    if (rec.nPartNo != 0) m_mapLastPartNo.insert(rec.strStation, rec.nPartNo);
    bufferLocked(payload);
}

void SlaveAgent::handlePushFlow(const LinkFrame& f) {
    PushFlowMsg m;
    QString strErr;
    if (!PushFlowMsg::fromPayload(f.payload, &m, &strErr)) { ack(f.nSeq, false, strErr); return; }
    IStationExecutor* pEx = executorOf(m.strStation);
    if (!pEx) { ack(f.nSeq, false, QCoreApplication::translate("SlaveAgent", "本机没有工位 %1").arg(m.strStation)); return; }
    const bool bOk = pEx->pushFlow(m.flowJson, m.nFlowVersion, &strErr);
    // 20260914 ZJH HC10：推成功了，这一站从此跑的是推来的那份——指纹从**那份**重算，
    // 不拿主机在消息里写的 nFlowVersion 当真。报的永远是实际在跑的，不是被告知的
    // 20261015 ZJH Q13a 评审 A-C2：应用是异步的（配置关了）时不在这里改——真装上之后由组合根按方案登记
    if (bOk && m_cfg.bFlowVersionOnPush) setFlowVersion(m.strStation, flowFingerprint(m.flowJson));
    ack(f.nSeq, bOk, bOk ? QString() : strErr);
}

void SlaveAgent::handleSetParam(const LinkFrame& f) {
    SetParamMsg m;
    QString strErr;
    if (!SetParamMsg::fromPayload(f.payload, &m, &strErr)) { ack(f.nSeq, false, strErr); return; }
    IStationExecutor* pEx = executorOf(m.strStation);
    if (!pEx) { ack(f.nSeq, false, QCoreApplication::translate("SlaveAgent", "本机没有工位 %1").arg(m.strStation)); return; }
    QVariant value;
    // 20260913 ZJH 解不出来就拒。放过去的话算子会拿到一个默认构造的 QVariant，
    // 行为等同于那个类型的零值——「阈值被悄悄设成 0」是查不出来的那种故障
    if (!decodeParamValue(m.strValueJson, &value, &strErr)) { ack(f.nSeq, false, strErr); return; }
    QMutexLocker gate(&m_gateMutex);   // 20261018 ZJH Q13f-T1（设计 R2）：工位门——派完才放（关门的人等这一条）
    if (!m_bStationsOpen) {            // 20261018 ZJH 从机产线没在跑：不碰工位
        gate.unlock();                 // 20261018 ZJH 先放门锁再应答
        ack(f.nSeq, false, QCoreApplication::translate("SlaveAgent", "从机产线没有在跑：不改工位 %1 的参数").arg(m.strStation));  // 20261019 ZJH 回拒并点名工位
        return;                        // 20261018 ZJH 拒了
    }
    const bool bOk = pEx->setParam(m.strNode, m.strKey, value, &strErr);
    gate.unlock();                     // 20261018 ZJH 派完了：放门锁再应答
    ack(f.nSeq, bOk, bOk ? QString() : strErr);
}

void SlaveAgent::handleTrigger(const LinkFrame& f) {
    TriggerMsg m;
    QString strErr;
    if (!TriggerMsg::fromPayload(f.payload, &m, &strErr)) { ack(f.nSeq, false, strErr); return; }
    IStationExecutor* pEx = executorOf(m.strStation);
    if (!pEx) { ack(f.nSeq, false, QCoreApplication::translate("SlaveAgent", "本机没有工位 %1").arg(m.strStation)); return; }
    QMutexLocker gate(&m_gateMutex);   // 20261018 ZJH Q13f-T1（设计 R2）：工位门——派完才放（关门的人等这一条）
    if (!m_bStationsOpen) {            // 20261018 ZJH 从机产线没在跑：不碰工位
        gate.unlock();                 // 20261018 ZJH 先放门锁再应答
        ack(f.nSeq, false, QCoreApplication::translate("SlaveAgent", "从机产线没有在跑：工位 %1 不收触发").arg(m.strStation));  // 20261019 ZJH 回拒并点名工位
        return;                        // 20261018 ZJH 拒了
    }
    const bool bOk = pEx->trigger(m.nPartNo, m.nMasterTsUs, &strErr);
    gate.unlock();                     // 20261018 ZJH 派完了：放门锁再应答
    ack(f.nSeq, bOk, bOk ? QString() : strErr);
}

void SlaveAgent::handleControl(const LinkFrame& f) {
    ControlMsg m;
    QString strErr;
    if (!ControlMsg::fromPayload(f.payload, &m, &strErr)) { ack(f.nSeq, false, strErr); return; }
    // 20260913 ZJH 动作是字符串而不是枚举值（ControlMsg 的设计注释）：不认识的动作要能
    // **原样说出它的名字**被拒，而不是把一个陌生的整数当成某个已知动作执行
    if (m.strAction != QStringLiteral("Start") && m.strAction != QStringLiteral("Stop")
        && m.strAction != QStringLiteral("SwitchProduct")) {
        ack(f.nSeq, false, QCoreApplication::translate("SlaveAgent", "不认识的控制动作 %1").arg(m.strAction));
        return;
    }
    if (!m_control) { ack(f.nSeq, false, QCoreApplication::translate("SlaveAgent", "本机没有接控制回调，无法执行 %1").arg(m.strAction)); return; }
    const bool bOk = m_control(m.strAction, m.strArg, &strErr);
    ack(f.nSeq, bOk, bOk ? QString() : strErr);
}

void SlaveAgent::handleRequestImage(const LinkFrame& f) {
    RequestImageMsg m;
    QString strErr;
    if (!RequestImageMsg::fromPayload(f.payload, &m, &strErr)) { ack(f.nSeq, false, strErr); return; }
    if (!m_image) { ack(f.nSeq, false, QCoreApplication::translate("SlaveAgent", "本机没有接取图回调")); return; }
    QByteArray bytes;
    if (!m_image(m.strStation, m.nFrameId, m.nQuality, &bytes, &strErr)) { ack(f.nSeq, false, strErr); return; }
    if (bytes.isEmpty()) { ack(f.nSeq, false, QCoreApplication::translate("SlaveAgent", "取到的图像为空")); return; }

    const int nChunk = m_cfg.nImageChunkBytes;
    const qsizetype nCount = (bytes.size() + nChunk - 1) / nChunk;   // 20260929 ZJH 分片数（向上取整）；与字节数同型不收窄
    for (qsizetype i = 0; i < nCount; ++i) {   // 20260929 ZJH i 用 qsizetype：下面 i * nChunk 是字节偏移，int 相乘会先溢出
        ImageChunkMsg c;
        c.strStation = m.strStation;
        c.nFrameId = m.nFrameId;
        c.nChunkIndex = static_cast<quint32>(i);
        c.nChunkCount = static_cast<quint32>(nCount);
        c.bytes = bytes.mid(i * nChunk, nChunk);
        QString strSendErr;
        if (!m_pSender->send(LinkMsgType::ImageChunk, c.toPayload(), &strSendErr)) {
            // 20260913 ZJH 中途断了就别接着发剩下的：主机拿到半张图也拼不出来，
            // 而 Ack 里说清楚发到第几片，好让它决定重取还是算了
            ack(f.nSeq, false, QCoreApplication::translate("SlaveAgent", "第 %1/%2 片发送失败：%3").arg(i + 1).arg(nCount).arg(strSendErr));
            return;
        }
        QMutexLocker locker(&m_mutex);
        ++m_stats.nImageChunksSent;
    }
    ack(f.nSeq, true, QString());
}

void SlaveAgent::handlePartBase(const LinkFrame& f) {
    PartBaseMsg m;
    QString strErr;
    if (!PartBaseMsg::fromPayload(f.payload, &m, &strErr)) { ack(f.nSeq, false, strErr); return; }
    if (!executorOf(m.strStation)) { ack(f.nSeq, false, QCoreApplication::translate("SlaveAgent", "本机没有工位 %1").arg(m.strStation)); return; }
    if (!m_partBase) { ack(f.nSeq, false, QCoreApplication::translate("SlaveAgent", "本机没有接件号发号器")); return; }
    const bool bOk = m_partBase(m.strStation, m.nNextPartNo, &strErr);
    if (bOk) QZ_LOGI("SlaveAgent", QStringLiteral("工位 %1 件号对齐：下一次触发是第 %2 件")
                                       .arg(m.strStation).arg(m.nNextPartNo));
    ack(f.nSeq, bOk, bOk ? QString() : strErr);
}

void SlaveAgent::handleTimeSync(const LinkFrame& f, qint64 nNowUs) {
    TimeSyncMsg m;
    QString strErr;
    if (!TimeSyncMsg::fromPayload(f.payload, &m, &strErr)) { ack(f.nSeq, false, strErr); return; }
    TimeSyncAckMsg a;
    a.nT1Us = m.nT1Us;   // 原样回带：主机靠它把乱序/重复的应答对上号
    a.nT2Us = nNowUs;    // 从机收到的时刻
    // 20260913 ZJH t3 单独取一次「现在」而不是复用 t2：两者之间隔着一次编码，
    // 把这段时间算进单向时延会让偏移估计整体偏一点。四时间戳法的意义正在于把它减掉
    a.nT3Us = foundation::nowUs();
    QString strIgnored;
    m_pSender->send(LinkMsgType::TimeSyncAck, a.toPayload(), &strIgnored);
}

bool SlaveAgent::dispatch(const LinkFrame& frame) {
    switch (frame.type) {
        case LinkMsgType::PushFlow:     handlePushFlow(frame); return true;
        case LinkMsgType::SetParam:     handleSetParam(frame); return true;
        case LinkMsgType::Trigger:      handleTrigger(frame); return true;
        case LinkMsgType::Control:      handleControl(frame); return true;
        case LinkMsgType::RequestImage: handleRequestImage(frame); return true;
        case LinkMsgType::TimeSync:     handleTimeSync(frame, foundation::nowUs()); return true;
        case LinkMsgType::PartBase:     handlePartBase(frame); return true;
        default: return false;   // 不是给从机的命令，让给别的消费者
    }
}

void SlaveAgent::poll(qint64 /*nNowUs*/) {
    if (m_pSender->state() != SessionState::Online) return;
    for (int i = 0; i < m_cfg.nResendPerPoll; ++i) {
        QByteArray payload;
        {
            QMutexLocker locker(&m_mutex);
            if (m_lstBuffer.isEmpty()) return;
            payload = m_lstBuffer.first();   // 20260913 ZJH 先看不摘：发失败要原样留着
        }
        QString strErr;
        if (!m_pSender->send(LinkMsgType::RunRecord, payload, &strErr)) return;   // 又断了，下一拍再说
        QMutexLocker locker(&m_mutex);
        if (!m_lstBuffer.isEmpty()) m_lstBuffer.removeFirst();
        ++m_stats.nRecordsSent;
        m_stats.nRecordsBuffered = static_cast<quint64>(m_lstBuffer.size());
    }
}

SlaveAgent::Stats SlaveAgent::stats() const {
    QMutexLocker locker(&m_mutex);
    return m_stats;
}

}
