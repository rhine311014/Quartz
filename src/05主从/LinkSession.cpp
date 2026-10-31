#include "LinkSession.h"
#include "Logger.h"

namespace quartz::link {

LinkSession::LinkSession(const Config& cfg, std::unique_ptr<ILinkTransport> pTransport)
    : m_cfg(cfg), m_pTransport(std::move(pTransport)) {
    // 20260913 ZJH 配置在这里夹一次而不是信调用方：周期为 0 会让心跳在 poll 里空转，
    // 封顶小于起点会让退避第一次就往回缩。都是配置文件写错就能造出来的值
    if (m_cfg.nHeartbeatMs < 1) m_cfg.nHeartbeatMs = 1;
    if (m_cfg.nMissesToLose < 1) m_cfg.nMissesToLose = 1;
    if (m_cfg.nBackoffStartMs < 1) m_cfg.nBackoffStartMs = 1;
    if (m_cfg.nBackoffMaxMs < m_cfg.nBackoffStartMs) m_cfg.nBackoffMaxMs = m_cfg.nBackoffStartMs;
    m_nBackoffMs = m_cfg.nBackoffStartMs;
}

LinkSession::~LinkSession() { stop(); }

bool LinkSession::start(qint64 nNowUs, QString* pErr) {
    m_bStarted = true;
    QString strErr;
    if (!m_pTransport || !m_pTransport->open(&strErr)) {
        enterConnecting(nNowUs, strErr.isEmpty() ? QStringLiteral("无传输") : strErr);
        if (pErr) *pErr = m_strLastError;
        return false;
    }
    m_state = SessionState::Handshaking;
    m_parser = FrameParser();     // 新连接 ⇒ 旧缓冲作废，否则半条旧帧会污染新流
    m_lstRemoteTools.clear();
    m_mapRemoteToolSpecs.clear();
    // 20260913 ZJH 主机先开口（架构文档 §8.4：主机主动连从机）；从机等对方的 Hello 再回
    if (m_cfg.bIsMaster && !sendFrame(LinkMsgType::Hello, m_cfg.hello.toPayload(), &strErr)) {
        enterConnecting(nNowUs, strErr);
        if (pErr) *pErr = m_strLastError;
        return false;
    }
    return true;
}

void LinkSession::stop() {
    m_bStarted = false;
    if (m_pTransport) m_pTransport->close();
    m_state = SessionState::Offline;
}

void LinkSession::enterConnecting(qint64 nNowUs, const QString& strWhy) {
    if (!strWhy.isEmpty()) m_strLastError = strWhy;
    // 20261029 ZJH 审核 P3c（P2b 报；README ⑨「退避 100 ms 起，翻倍，封顶 5 s」）：从握手阶段进来 = 连上了、还没走到 goOnline 就断——算一次失败的重连，
    // 20261029 ZJH 翻倍（封顶）再等，同连不上、握手被拒。原来只有 rejectHandshake 翻倍：发 Hello / HelloAck 失败、刚连上就被对端断开都按当前间隔重连，
    // 20261029 ZJH 对端「一连就断」时（上线归位后）永远 100 ms 一次、两端日志刷屏。从在线进来不翻倍：退避在 goOnline 已归位，断网恢复后要快重连
    if (m_state == SessionState::Handshaking) m_nBackoffMs = qMin(m_nBackoffMs * 2, m_cfg.nBackoffMaxMs);
    if (m_pTransport) m_pTransport->close();
    m_state = m_bStarted ? SessionState::Connecting : SessionState::Offline;
    m_parser = FrameParser();
    m_nNextAttemptUs = nNowUs + static_cast<qint64>(m_nBackoffMs) * 1000;
}

void LinkSession::tryConnect(qint64 nNowUs) {
    ++m_stats.nReconnectAttempts;
    QString strErr;
    if (m_pTransport && m_pTransport->open(&strErr)) {
        // 20261029 ZJH 审核 A3-5（README ⑨）：TCP 打开**不算**重连成功，退避不在这里归位——口令 / 版本配错时 TCP 每次都通、握手每次被拒，
        // 在这里归位的话被拒之后永远 100 ms 重连一次（两端每秒十几行日志）。归位挪到 goOnline（握手成了才算成功）
        m_state = SessionState::Handshaking;
        m_parser = FrameParser();
        m_lstRemoteTools.clear();
        m_mapRemoteToolSpecs.clear();
        if (m_cfg.bIsMaster && !sendFrame(LinkMsgType::Hello, m_cfg.hello.toPayload(), &strErr))
            enterConnecting(nNowUs, strErr);
        return;
    }
    // 20260913 ZJH 还是不通：翻倍再等，封顶不再涨
    m_strLastError = strErr;
    m_nBackoffMs = qMin(m_nBackoffMs * 2, m_cfg.nBackoffMaxMs);
    m_nNextAttemptUs = nNowUs + static_cast<qint64>(m_nBackoffMs) * 1000;
}

bool LinkSession::sendFrame(LinkMsgType type, const QByteArray& payload, QString* pErr) {
    if (!m_pTransport) { if (pErr) *pErr = QStringLiteral("无传输"); return false; }   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
    LinkFrame f;
    f.type = type;
    f.nSeq = m_nNextSeq++;
    f.payload = payload;
    if (!m_pTransport->writeAll(encodeFrame(f), pErr)) return false;
    ++m_stats.nSent;
    return true;
}

bool LinkSession::send(LinkMsgType type, const QByteArray& payload, QString* pErr) {
    // 20260913 ZJH 握手完成前一律拒。「还没确认对端是谁就把方案推过去」必须挡住——
    // 万一接错了机器，推过去的是别条线的方案，而那台机会照着跑
    if (m_state != SessionState::Online) {
        if (pErr) *pErr = QStringLiteral("会话尚未握手完成（当前状态 %1），不发业务消息")   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
                              .arg(static_cast<int>(m_state));
        return false;
    }
    return sendFrame(type, payload, pErr);
}

void LinkSession::goOnline(qint64 nNowUs) {
    m_state = SessionState::Online;
    m_strLastError.clear();
    // 20260913 ZJH 连上了，退避**归位**。不归位的话，一次长时间断网之后即使网络已经恢复，
    // 下一次抖动也要等满封顶时长才重连——那是现场最容易骂人的那种「明明网好了还不通」。
    // 20261029 ZJH 审核 A3-5：从 tryConnect 的「TCP 打开」挪到这里——握手成了才算重连成功（README ⑨）
    m_nBackoffMs = m_cfg.nBackoffStartMs;
    // 20260913 ZJH 上线这一刻就给两个心跳时刻盖戳。拿 0 当「还没发过/收过」的哨兵是不行的：
    // 调用方的时钟可以正好是 0（用例里就是），那会让从机每次 poll 都补发一次心跳，
    // 也会让主机在刚上线的那一拍就把对方判失联
    m_nLastHeartbeatSentUs = nNowUs;
    m_nLastHeartbeatGotUs  = nNowUs;
}

void LinkSession::rejectHandshake(qint64 nNowUs, const QString& strWhy, bool bNotifyPeer) {
    ++m_stats.nHandshakeRejects;
    QZ_LOGW("LinkSession", QStringLiteral("握手被拒：%1").arg(strWhy));
    // 20260913 ZJH 先把原因**告诉对端**再断。只断不说的话，对端那头看到的是
    // 「连上了又断了」，反复几次也查不出到底是版本不同还是口令漏配。
    // 这条 Ack 的 strError 直接用本地判定的原因文本——那些文本是 LinkMessage 那边
    // 专门写过的，口令校验的原因里**绝不含口令本身**
    if (bNotifyPeer) {
        AckMsg nak;
        nak.bOk = false;
        nak.strError = strWhy;
        QString strIgnored;
        sendFrame(LinkMsgType::Ack, nak.toPayload(), &strIgnored);   // 尽力而为：断在路上也不再追究
    }
    // 20260913 ZJH **主动断开**而不是挂在半握手状态：挂着的话对端会一直等，
    // 现场看到的是「连上了但什么都不动」，比干脆断开难查得多。
    // 断开后照常进退避重连——对端可能正在升级，升完就通了
    // 20261029 ZJH 审核 A3-5（README「退避 100 ms 起，翻倍，封顶 5 s」）：被拒算一次失败的重连——翻倍（封顶）再等，同连不上
    // 20261029 ZJH 审核 P3c：握手阶段被拒的翻倍挪进 enterConnecting（凡没走到 goOnline 就断都在那里翻一次，这里再翻就成了 ×4）；
    // 20261029 ZJH 这里只补「在线时又被拒」那一种——从机在线时新主机连进来、口令 / 版本不对（Hello / HelloAck 不论状态都会处理）
    if (m_state != SessionState::Handshaking) m_nBackoffMs = qMin(m_nBackoffMs * 2, m_cfg.nBackoffMaxMs);
    enterConnecting(nNowUs, strWhy);
}

void LinkSession::handleHello(const LinkFrame& frame, qint64 nNowUs) {
    // 从机侧：收到主机的 Hello，校验之后回 HelloAck
    HelloMsg remote;
    QString strErr;
    if (!HelloMsg::fromPayload(frame.payload, &remote, &strErr)) { rejectHandshake(nNowUs, strErr, true); return; }

    if (!passwordAccepted(m_cfg.hello.strPassword, remote.strPassword, &strErr)) { rejectHandshake(nNowUs, strErr, true); return; }

    // 20260913 ZJH 版本比对两端用同一个函数：把对方的 Hello 转成 HelloAck 的形状再比，
    // 免得主从两侧各写一套比对规则、将来改一处漏一处
    HelloAckMsg asAck;
    asAck.nProtocolVersion = remote.nProtocolVersion;
    asAck.strSoftwareVersion = remote.strSoftwareVersion;
    asAck.strHalconVersion = remote.strHalconVersion;
    if (!handshakeCompatible(m_cfg.hello, asAck, &strErr)) { rejectHandshake(nNowUs, strErr, true); return; }

    HelloAckMsg ack;
    ack.nProtocolVersion = m_cfg.hello.nProtocolVersion;
    ack.strSoftwareVersion = m_cfg.hello.strSoftwareVersion;
    ack.strHalconVersion = m_cfg.hello.strHalconVersion;
    ack.lstTools = m_cfg.lstLocalTools;
    ack.mapToolSpecs = m_cfg.mapLocalToolSpecs;   // 20260914 ZJH HC11：参数规格签名，主机拿它比
    if (!sendFrame(LinkMsgType::HelloAck, ack.toPayload(), &strErr)) { enterConnecting(nNowUs, strErr); return; }
    goOnline(nNowUs);
}

void LinkSession::handleHelloAck(const LinkFrame& frame, qint64 nNowUs) {
    // 主机侧：收到从机的 HelloAck，校验之后上线
    HelloAckMsg remote;
    QString strErr;
    if (!HelloAckMsg::fromPayload(frame.payload, &remote, &strErr)) { rejectHandshake(nNowUs, strErr, true); return; }
    if (!handshakeCompatible(m_cfg.hello, remote, &strErr)) { rejectHandshake(nNowUs, strErr, true); return; }
    m_lstRemoteTools = remote.lstTools;   // 推方案前比对就靠它
    m_mapRemoteToolSpecs = remote.mapToolSpecs;   // 20260914 ZJH HC11
    goOnline(nNowUs);
}

void LinkSession::onFrame(const LinkFrame& frame, qint64 nNowUs) {
    ++m_stats.nGot;
    switch (frame.type) {
        case LinkMsgType::Hello:
            if (!m_cfg.bIsMaster) handleHello(frame, nNowUs);
            return;                                   // 握手帧不派发给业务回调
        case LinkMsgType::HelloAck:
            if (m_cfg.bIsMaster) handleHelloAck(frame, nNowUs);
            return;
        case LinkMsgType::Heartbeat: {
            ++m_stats.nHeartbeatsGot;
            m_nLastHeartbeatGotUs = nNowUs;
            // 20260914 ZJH 心跳仍然**不进 frameSink**（它是链路的事不是业务的事），
            // 但里面装着从机的运行状况与每站最后的件号，主机侧要拿它比对——走单独的出口
            if (m_heartbeatSink) {
                HeartbeatMsg hb;
                QString strErr;
                if (HeartbeatMsg::fromPayload(frame.payload, &hb, &strErr)) m_heartbeatSink(hb);
                else QZ_LOGW("LinkSession", QStringLiteral("解不开心跳：%1").arg(strErr));
            }
            return;
        }
        case LinkMsgType::Ack:
            // 20260913 ZJH 握手期间的否定应答 = 对端在告诉我们它为什么拒。照办断开，
            // 并把**对端给的原因**记下来：本地什么都没测出来，能查的线索只有这一句。
            // 这里不再回执（bNotifyPeer=false），否则两边能互相回执停不下来
            if (m_state == SessionState::Handshaking) {
                AckMsg ack;
                QString strErr;
                if (AckMsg::fromPayload(frame.payload, &ack, &strErr) && !ack.bOk) {
                    rejectHandshake(nNowUs, QStringLiteral("对端拒绝握手：%1").arg(ack.strError), false);
                    return;
                }
            }
            break;
        default:
            break;
    }
    if (m_state == SessionState::Online && m_sink) m_sink(frame);
}

void LinkSession::poll(qint64 nNowUs) {
    if (!m_bStarted) return;

    if (m_state == SessionState::Connecting) {
        if (nNowUs >= m_nNextAttemptUs) tryConnect(nNowUs);
        return;
    }
    if (!m_pTransport || !m_pTransport->isOpen()) { enterConnecting(nNowUs, QStringLiteral("连接已断开")); return; }

    // 读并拆帧
    QByteArray chunk;
    QString strErr;
    if (!m_pTransport->readAvailable(&chunk, &strErr)) { enterConnecting(nNowUs, strErr); return; }
    if (!chunk.isEmpty()) m_parser.append(chunk);
    LinkFrame f;
    while (m_parser.next(&f)) {
        onFrame(f, nNowUs);
        // 20260913 ZJH 握手被拒或链路断了就别再处理缓冲里剩下的帧——那些字节属于一条
        // 已经作废的连接，而且 m_parser 刚被重置过
        if (m_state != SessionState::Handshaking && m_state != SessionState::Online) return;
    }

    if (m_state != SessionState::Online) return;

    // 20260913 ZJH 心跳：从机发、主机盯（架构文档 §8.5 把 Heartbeat 列为从 → 主）
    if (!m_cfg.bIsMaster) {
        if (nNowUs - m_nLastHeartbeatSentUs >= static_cast<qint64>(m_cfg.nHeartbeatMs) * 1000) {
            const QByteArray payload = m_heartbeatPayload ? m_heartbeatPayload() : HeartbeatMsg{}.toPayload();
            if (sendFrame(LinkMsgType::Heartbeat, payload, &strErr)) {
                ++m_stats.nHeartbeatsSent;
                m_nLastHeartbeatSentUs = nNowUs;
            } else {
                enterConnecting(nNowUs, strErr);
            }
        }
        return;
    }

    // 20260913 ZJH 主机侧判失联：从「上一次收到心跳的时刻」起，连续漏满 nMissesToLose 个周期。
    // 基准在 goOnline 里就盖过戳，所以刚上线的那一拍不会被误判
    const qint64 nLimitUs = static_cast<qint64>(m_cfg.nHeartbeatMs) * 1000 * m_cfg.nMissesToLose;
    if (nNowUs - m_nLastHeartbeatGotUs >= nLimitUs) {
        ++m_stats.nLost;
        QZ_LOGW("LinkSession", QStringLiteral("连续 %1 个周期没收到心跳，判失联").arg(m_cfg.nMissesToLose));
        enterConnecting(nNowUs, QStringLiteral("心跳失联"));
    }
}

}
