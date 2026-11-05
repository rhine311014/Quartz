#include "SlaveAgent.h"
#include "LinkConfig.h"   // 20260914 ZJH HC10：flowFingerprint——推方案成功后从推来的那份重算指纹
#include "Logger.h"
#include "Clock.h"
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::link {

// 20261031 ZJH 构造：记下参数与发送通道，把不合理的参数夹回可用值
SlaveAgent::SlaveAgent(const Config& cfg, ILinkSender& sender) : m_cfg(cfg), m_pSender(&sender) {
    if (m_cfg.nMaxBufferedRecords < 1) m_cfg.nMaxBufferedRecords = 1;  // 20261031 ZJH 失联缓冲至少放 1 条
    if (m_cfg.nResendPerPoll < 1) m_cfg.nResendPerPoll = 1;            // 20261031 ZJH 每拍至少补发 1 条
    if (m_cfg.nImageChunkBytes < 1024) m_cfg.nImageChunkBytes = 1024;  // 20261031 ZJH 图像分片至少 1 KiB
}

// 20261031 ZJH 拼一条心跳载荷：运行状况由组合根提供，丢弃数、件号、指纹、产线状态由本类补上
QByteArray SlaveAgent::heartbeatPayload() const {
    HeartbeatMsg hb;  // 20261031 ZJH 要发出的心跳
    if (m_status) hb = m_status();  // 20261031 ZJH 接了提供者就先取运行状况
    QMutexLocker locker(&m_mutex);  // 20261031 ZJH 下面读的字段都受这把锁保护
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
    return hb.toPayload();             // 20261031 ZJH 编成载荷交给会话发出
}

// 20261031 ZJH 登记某工位当前跑的方案指纹
void SlaveAgent::setFlowVersion(const QString& strStation, quint32 nFlowVersion) {
    QMutexLocker locker(&m_mutex);  // 20261031 ZJH 与工位线程、链路线程上的读互斥
    m_mapFlowVersion.insert(strStation, nFlowVersion);  // 20261031 ZJH 覆盖这一站的指纹
}

// 20261031 ZJH 登记本机工位，空指针忽略
void SlaveAgent::addStation(const QString& strStation, IStationExecutor* pExecutor) {
    if (pExecutor) m_mapStations.insert(strStation, pExecutor);  // 20261031 ZJH 只登记非空的执行器
}

void SlaveAgent::setStatusProvider(StatusFn fn) { m_status = std::move(fn); }  // 20261031 ZJH 记下心跳运行状况的提供者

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

// 20261031 ZJH 按工位名找执行器
IStationExecutor* SlaveAgent::executorOf(const QString& strStation) const {
    const auto it = m_mapStations.constFind(strStation);  // 20261031 ZJH 查登记表
    return it == m_mapStations.constEnd() ? nullptr : it.value();  // 20261031 ZJH 没登记返回空，否则返回执行器
}

// 20261031 ZJH 给一条命令回应答，并按成败计数
void SlaveAgent::ack(quint32 nCmdSeq, bool bOk, const QString& strError) {
    AckMsg a;  // 20261031 ZJH 要回的应答
    a.nAckSeq = nCmdSeq;  // 20261031 ZJH 应答的是哪一帧命令
    a.bOk = bOk;          // 20261031 ZJH 做成没有
    a.strError = strError;  // 20261031 ZJH 没做成时的原因
    QString strIgnored;     // 20261031 ZJH 发送失败的原因，不追究
    m_pSender->send(LinkMsgType::Ack, a.toPayload(), &strIgnored);   // 尽力而为：链路断了就断了
    QMutexLocker locker(&m_mutex);  // 20261031 ZJH 计数在锁里改
    if (bOk) ++m_stats.nCmdOk; else ++m_stats.nCmdRejected;          // 20261031 ZJH 按成败分别计数
    if (!bOk) QZ_LOGW("SlaveAgent", QStringLiteral("拒绝命令（seq %1）：%2").arg(nCmdSeq).arg(strError));  // 20261031 ZJH 拒绝时记一条警告，写明序号与原因
}

// 20261031 ZJH 把一条运行记录编成 RunRecordMsg 载荷，像素不上线
QByteArray SlaveAgent::encodeRecord(const vision::RunRecord& rec, quint32 nFlowVersion) {
    RunRecordMsg m;                  // 20261031 ZJH 要编的消息
    m.nFlowVersion = nFlowVersion;   // 20260914 ZJH HC10：这条记录是用哪份方案算的
    m.strStation = rec.strStation;   // 20261031 ZJH 工位名
    m.nPartNo = rec.nPartNo;         // 20261031 ZJH 件号
    m.nRunSeq = rec.nRunSeq;         // 20261031 ZJH 工位运行序号
    m.bOk = rec.bOk;                 // 20261031 ZJH 判定
    m.nTotalUs = rec.report.nTotalUs;  // 20261031 ZJH 这一轮的总耗时
    m.nDoneTsUs = rec.nDoneTsUs;       // 20261031 ZJH 完成时刻，从机时钟
    m.bHasFrame = rec.bHasFrame;       // 20261031 ZJH 那一轮本来有没有帧
    return m.toPayload();              // 20261031 ZJH 编成 JSON 载荷
}

// 20261031 ZJH 放进失联缓冲，超上限就丢最旧并计数
void SlaveAgent::bufferLocked(const QByteArray& payload) {
    m_lstBuffer.append(payload);  // 20261031 ZJH 新记录排在队尾
    // 20260913 ZJH 环满丢**最旧**：断网期间产线仍在跑，重连后主机最想知道的是现在什么情况。
    // 丢掉的条数累计上报（心跳的 nUplinkDropped）——主机必须知道那一段有个洞
    while (m_lstBuffer.size() > m_cfg.nMaxBufferedRecords) {
        m_lstBuffer.removeFirst();  // 20261031 ZJH 丢掉最旧的那条
        ++m_stats.nRecordsDropped;  // 20261031 ZJH 丢弃计数加一，随心跳上报
    }
    m_stats.nRecordsBuffered = static_cast<quint64>(m_lstBuffer.size());  // 20261031 ZJH 更新当前缓着的条数
}

// 20261031 ZJH 工位发布一条记录时调进来，编好后放进缓冲等链路线程发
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
    bufferLocked(payload);  // 20261031 ZJH 放进失联缓冲，由 poll 发出
}

// 20261031 ZJH 处理推方案：解包、找工位、交执行器，成功就重算指纹
void SlaveAgent::handlePushFlow(const LinkFrame& f) {
    PushFlowMsg m;  // 20261031 ZJH 解出来的推方案消息
    QString strErr;  // 20261031 ZJH 失败原因
    if (!PushFlowMsg::fromPayload(f.payload, &m, &strErr)) { ack(f.nSeq, false, strErr); return; }  // 20261031 ZJH 解不开就回拒
    IStationExecutor* pEx = executorOf(m.strStation);  // 20261031 ZJH 找目标工位
    if (!pEx) { ack(f.nSeq, false, QCoreApplication::translate("SlaveAgent", "本机没有工位 %1").arg(m.strStation)); return; }  // 20261031 ZJH 本机没有这个工位，回拒并点名
    const bool bOk = pEx->pushFlow(m.flowJson, m.nFlowVersion, &strErr);  // 20261031 ZJH 交本机执行器换流程
    // 20260914 ZJH HC10：推成功了，这一站从此跑的是推来的那份——指纹从**那份**重算，
    // 不拿主机在消息里写的 nFlowVersion 当真。报的永远是实际在跑的，不是被告知的
    // 20261015 ZJH Q13a 评审 A-C2：应用是异步的（配置关了）时不在这里改——真装上之后由组合根按方案登记
    if (bOk && m_cfg.bFlowVersionOnPush) setFlowVersion(m.strStation, flowFingerprint(m.flowJson));
    ack(f.nSeq, bOk, bOk ? QString() : strErr);  // 20261031 ZJH 按结果回应答
}

// 20261031 ZJH 处理改参数：解包、找工位、解值，工位门开着才交执行器
void SlaveAgent::handleSetParam(const LinkFrame& f) {
    SetParamMsg m;  // 20261031 ZJH 解出来的改参数消息
    QString strErr;  // 20261031 ZJH 失败原因
    if (!SetParamMsg::fromPayload(f.payload, &m, &strErr)) { ack(f.nSeq, false, strErr); return; }  // 20261031 ZJH 解不开就回拒
    IStationExecutor* pEx = executorOf(m.strStation);  // 20261031 ZJH 找目标工位
    if (!pEx) { ack(f.nSeq, false, QCoreApplication::translate("SlaveAgent", "本机没有工位 %1").arg(m.strStation)); return; }  // 20261031 ZJH 本机没有这个工位，回拒并点名
    QVariant value;  // 20261031 ZJH 解出来的参数值
    // 20260913 ZJH 解不出来就拒。放过去的话算子会拿到一个默认构造的 QVariant，
    // 行为等同于那个类型的零值——「阈值被悄悄设成 0」是查不出来的那种故障
    if (!decodeParamValue(m.strValueJson, &value, &strErr)) { ack(f.nSeq, false, strErr); return; }
    QMutexLocker gate(&m_gateMutex);   // 20261018 ZJH Q13f-T1（设计 R2）：工位门——派完才放（关门的人等这一条）
    if (!m_bStationsOpen) {            // 20261018 ZJH 从机产线没在跑：不碰工位
        gate.unlock();                 // 20261018 ZJH 先放门锁再应答
        ack(f.nSeq, false, QCoreApplication::translate("SlaveAgent", "从机产线没有在跑：不改工位 %1 的参数").arg(m.strStation));  // 20261019 ZJH 回拒并点名工位
        return;                        // 20261018 ZJH 拒了
    }
    const bool bOk = pEx->setParam(m.strNode, m.strKey, value, &strErr);  // 20261031 ZJH 交本机执行器改参数
    gate.unlock();                     // 20261018 ZJH 派完了：放门锁再应答
    ack(f.nSeq, bOk, bOk ? QString() : strErr);  // 20261031 ZJH 按结果回应答
}

// 20261031 ZJH 处理触发：解包、找工位，工位门开着才交执行器
void SlaveAgent::handleTrigger(const LinkFrame& f) {
    TriggerMsg m;  // 20261031 ZJH 解出来的触发消息
    QString strErr;  // 20261031 ZJH 失败原因
    if (!TriggerMsg::fromPayload(f.payload, &m, &strErr)) { ack(f.nSeq, false, strErr); return; }  // 20261031 ZJH 解不开就回拒
    IStationExecutor* pEx = executorOf(m.strStation);  // 20261031 ZJH 找目标工位
    if (!pEx) { ack(f.nSeq, false, QCoreApplication::translate("SlaveAgent", "本机没有工位 %1").arg(m.strStation)); return; }  // 20261031 ZJH 本机没有这个工位，回拒并点名
    QMutexLocker gate(&m_gateMutex);   // 20261018 ZJH Q13f-T1（设计 R2）：工位门——派完才放（关门的人等这一条）
    if (!m_bStationsOpen) {            // 20261018 ZJH 从机产线没在跑：不碰工位
        gate.unlock();                 // 20261018 ZJH 先放门锁再应答
        ack(f.nSeq, false, QCoreApplication::translate("SlaveAgent", "从机产线没有在跑：工位 %1 不收触发").arg(m.strStation));  // 20261019 ZJH 回拒并点名工位
        return;                        // 20261018 ZJH 拒了
    }
    const bool bOk = pEx->trigger(m.nPartNo, m.nMasterTsUs, &strErr);  // 20261031 ZJH 交本机执行器触发，件号与主机时间戳一并带上
    gate.unlock();                     // 20261018 ZJH 派完了：放门锁再应答
    ack(f.nSeq, bOk, bOk ? QString() : strErr);                        // 20261031 ZJH 按结果回应答
}

// 20261031 ZJH 处理控制命令：只认启动、停止、切换产品，执行交给组合根的回调
void SlaveAgent::handleControl(const LinkFrame& f) {
    ControlMsg m;  // 20261031 ZJH 解出来的控制消息
    QString strErr;  // 20261031 ZJH 失败原因
    if (!ControlMsg::fromPayload(f.payload, &m, &strErr)) { ack(f.nSeq, false, strErr); return; }  // 20261031 ZJH 解不开就回拒
    // 20260913 ZJH 动作是字符串而不是枚举值（ControlMsg 的设计注释）：不认识的动作要能
    // **原样说出它的名字**被拒，而不是把一个陌生的整数当成某个已知动作执行
    if (m.strAction != QStringLiteral("Start") && m.strAction != QStringLiteral("Stop")
        && m.strAction != QStringLiteral("SwitchProduct")) {
        ack(f.nSeq, false, QCoreApplication::translate("SlaveAgent", "不认识的控制动作 %1").arg(m.strAction));  // 20261031 ZJH 回拒并说出那个动作名
        return;  // 20261031 ZJH 不认识的动作不执行
    }
    if (!m_control) { ack(f.nSeq, false, QCoreApplication::translate("SlaveAgent", "本机没有接控制回调，无法执行 %1").arg(m.strAction)); return; }  // 20261031 ZJH 没接控制回调，回拒
    const bool bOk = m_control(m.strAction, m.strArg, &strErr);  // 20261031 ZJH 交组合根执行动作
    ack(f.nSeq, bOk, bOk ? QString() : strErr);                  // 20261031 ZJH 按结果回应答
}

// 20261031 ZJH 处理取图：取到图像字节后按片发回，最后回应答
void SlaveAgent::handleRequestImage(const LinkFrame& f) {
    RequestImageMsg m;  // 20261031 ZJH 解出来的取图请求
    QString strErr;     // 20261031 ZJH 失败原因
    if (!RequestImageMsg::fromPayload(f.payload, &m, &strErr)) { ack(f.nSeq, false, strErr); return; }  // 20261031 ZJH 解不开就回拒
    if (!m_image) { ack(f.nSeq, false, QCoreApplication::translate("SlaveAgent", "本机没有接取图回调")); return; }  // 20261031 ZJH 没接取图回调，明确回拒
    QByteArray bytes;   // 20261031 ZJH 取到的已编码图像字节
    if (!m_image(m.strStation, m.nFrameId, m.nQuality, &bytes, &strErr)) { ack(f.nSeq, false, strErr); return; }  // 20261031 ZJH 取图失败，回拒
    if (bytes.isEmpty()) { ack(f.nSeq, false, QCoreApplication::translate("SlaveAgent", "取到的图像为空")); return; }    // 20261031 ZJH 取到的是空图，回拒

    const int nChunk = m_cfg.nImageChunkBytes;                       // 20261031 ZJH 每片字节数
    const qsizetype nCount = (bytes.size() + nChunk - 1) / nChunk;   // 20260929 ZJH 分片数（向上取整）；与字节数同型不收窄
    for (qsizetype i = 0; i < nCount; ++i) {   // 20260929 ZJH i 用 qsizetype：下面 i * nChunk 是字节偏移，int 相乘会先溢出
        ImageChunkMsg c;                       // 20261031 ZJH 要发出的一片
        c.strStation = m.strStation;           // 20261031 ZJH 工位名
        c.nFrameId = m.nFrameId;               // 20261031 ZJH 帧号
        c.nChunkIndex = static_cast<quint32>(i);  // 20261031 ZJH 第几片，从 0 起
        c.nChunkCount = static_cast<quint32>(nCount);  // 20261031 ZJH 一共几片
        c.bytes = bytes.mid(i * nChunk, nChunk);       // 20261031 ZJH 截出这一片的字节
        QString strSendErr;                       // 20261031 ZJH 这一片的发送失败原因
        if (!m_pSender->send(LinkMsgType::ImageChunk, c.toPayload(), &strSendErr)) {  // 20261031 ZJH 发这一片，失败就停下
            // 20260913 ZJH 中途断了就别接着发剩下的：主机拿到半张图也拼不出来，
            // 而 Ack 里说清楚发到第几片，好让它决定重取还是算了
            ack(f.nSeq, false, QCoreApplication::translate("SlaveAgent", "第 %1/%2 片发送失败：%3").arg(i + 1).arg(nCount).arg(strSendErr));
            return;  // 20261031 ZJH 不再发剩下的片
        }
        QMutexLocker locker(&m_mutex);  // 20261031 ZJH 计数在锁里改
        ++m_stats.nImageChunksSent;     // 20261031 ZJH 已发分片计数加一
    }
    ack(f.nSeq, true, QString());       // 20261031 ZJH 全部分片发完，回成功
}

// 20261031 ZJH 处理件号对齐：解包、核工位，交给组合根落到发号器上
void SlaveAgent::handlePartBase(const LinkFrame& f) {
    PartBaseMsg m;  // 20261031 ZJH 解出来的件号对齐消息
    QString strErr;  // 20261031 ZJH 失败原因
    if (!PartBaseMsg::fromPayload(f.payload, &m, &strErr)) { ack(f.nSeq, false, strErr); return; }  // 20261031 ZJH 解不开就回拒
    if (!executorOf(m.strStation)) { ack(f.nSeq, false, QCoreApplication::translate("SlaveAgent", "本机没有工位 %1").arg(m.strStation)); return; }  // 20261031 ZJH 本机没有这个工位，回拒并点名
    if (!m_partBase) { ack(f.nSeq, false, QCoreApplication::translate("SlaveAgent", "本机没有接件号发号器")); return; }  // 20261031 ZJH 没接发号器回调，回拒
    const bool bOk = m_partBase(m.strStation, m.nNextPartNo, &strErr);  // 20261031 ZJH 交组合根落到对应相机的发号器
    if (bOk) QZ_LOGI("SlaveAgent", QStringLiteral("工位 %1 件号对齐：下一次触发是第 %2 件")  // 20261031 ZJH 成功时记一条日志
                                       .arg(m.strStation).arg(m.nNextPartNo));
    ack(f.nSeq, bOk, bOk ? QString() : strErr);  // 20261031 ZJH 按结果回应答
}

// 20261031 ZJH 处理对时请求：带回 t1，补上收到时刻 t2 与回包时刻 t3
void SlaveAgent::handleTimeSync(const LinkFrame& f, qint64 nNowUs) {
    TimeSyncMsg m;  // 20261031 ZJH 解出来的对时请求
    QString strErr;      // 20261031 ZJH 失败原因
    if (!TimeSyncMsg::fromPayload(f.payload, &m, &strErr)) { ack(f.nSeq, false, strErr); return; }  // 20261031 ZJH 解不开就回拒
    TimeSyncAckMsg a;    // 20261031 ZJH 要回的对时应答
    a.nT1Us = m.nT1Us;   // 原样回带：主机靠它把乱序/重复的应答对上号
    a.nT2Us = nNowUs;    // 从机收到的时刻
    // 20260913 ZJH t3 单独取一次「现在」而不是复用 t2：两者之间隔着一次编码，
    // 把这段时间算进单向时延会让偏移估计整体偏一点。四时间戳法的意义正在于把它减掉
    a.nT3Us = foundation::nowUs();
    QString strIgnored;  // 20261031 ZJH 发送失败的原因，不追究
    m_pSender->send(LinkMsgType::TimeSyncAck, a.toPayload(), &strIgnored);  // 20261031 ZJH 回对时应答，尽力而为
}

// 20261031 ZJH 会话收到的业务帧交到这里，按类型派给各处理函数
bool SlaveAgent::dispatch(const LinkFrame& frame) {
    switch (frame.type) {  // 20261031 ZJH 按消息类型分派
        case LinkMsgType::PushFlow:     handlePushFlow(frame); return true;  // 20261031 ZJH 推方案
        case LinkMsgType::SetParam:     handleSetParam(frame); return true;  // 20261031 ZJH 改参数
        case LinkMsgType::Trigger:      handleTrigger(frame); return true;   // 20261031 ZJH 触发
        case LinkMsgType::Control:      handleControl(frame); return true;   // 20261031 ZJH 控制
        case LinkMsgType::RequestImage: handleRequestImage(frame); return true;  // 20261031 ZJH 取图
        case LinkMsgType::TimeSync:     handleTimeSync(frame, foundation::nowUs()); return true;  // 20261031 ZJH 对时，用此刻作 t2
        case LinkMsgType::PartBase:     handlePartBase(frame); return true;                       // 20261031 ZJH 件号对齐
        default: return false;   // 不是给从机的命令，让给别的消费者
    }
}

// 20261031 ZJH 推进一拍：在线时按原顺序补发缓冲里的记录，每拍有上限
void SlaveAgent::poll(qint64 /*nNowUs*/) {
    if (m_pSender->state() != SessionState::Online) return;  // 20261031 ZJH 不在线就不发，记录留在缓冲里
    for (int i = 0; i < m_cfg.nResendPerPoll; ++i) {         // 20261031 ZJH 本拍最多补发 nResendPerPoll 条
        QByteArray payload;  // 20261031 ZJH 本次要发的记录
        {
            QMutexLocker locker(&m_mutex);   // 20261031 ZJH 与工位线程的入缓冲互斥
            if (m_lstBuffer.isEmpty()) return;  // 20261031 ZJH 缓冲空了，这拍结束
            payload = m_lstBuffer.first();   // 20260913 ZJH 先看不摘：发失败要原样留着
        }
        QString strErr;                      // 20261031 ZJH 发送失败的原因
        if (!m_pSender->send(LinkMsgType::RunRecord, payload, &strErr)) return;   // 又断了，下一拍再说
        QMutexLocker locker(&m_mutex);       // 20261031 ZJH 发出去了，加锁摘掉
        if (!m_lstBuffer.isEmpty()) m_lstBuffer.removeFirst();                    // 20261031 ZJH 摘掉已发出的那条
        ++m_stats.nRecordsSent;              // 20261031 ZJH 已送出计数加一
        m_stats.nRecordsBuffered = static_cast<quint64>(m_lstBuffer.size());      // 20261031 ZJH 更新当前缓着的条数
    }
}

// 20261031 ZJH 取计数快照
SlaveAgent::Stats SlaveAgent::stats() const {
    QMutexLocker locker(&m_mutex);  // 20261031 ZJH 与各线程改计数互斥
    return m_stats;                 // 20261031 ZJH 返回拷贝
}

}
