#include "LinkSession.h"
#include "Logger.h"

namespace quartz::link {

// 20261031 ZJH 构造：接管传输，并把配置里不合理的值夹回可用范围
LinkSession::LinkSession(const Config& cfg, std::unique_ptr<ILinkTransport> pTransport)
    : m_cfg(cfg), m_pTransport(std::move(pTransport)) {
    // 20260913 ZJH 配置在这里夹一次而不是信调用方：周期为 0 会让心跳在 poll 里空转，
    // 封顶小于起点会让退避第一次就往回缩。都是配置文件写错就能造出来的值
    if (m_cfg.nHeartbeatMs < 1) m_cfg.nHeartbeatMs = 1;
    if (m_cfg.nMissesToLose < 1) m_cfg.nMissesToLose = 1;  // 20261031 ZJH 失联门限至少漏 1 次
    if (m_cfg.nBackoffStartMs < 1) m_cfg.nBackoffStartMs = 1;  // 20261031 ZJH 退避起点至少 1 毫秒
    if (m_cfg.nBackoffMaxMs < m_cfg.nBackoffStartMs) m_cfg.nBackoffMaxMs = m_cfg.nBackoffStartMs;  // 20261031 ZJH 封顶不能小于起点
    m_nBackoffMs = m_cfg.nBackoffStartMs;                      // 20261031 ZJH 退避从起点开始
}

LinkSession::~LinkSession() { stop(); }                        // 20261031 ZJH 析构时停会话，关掉传输

// 20261031 ZJH 起会话：连一次，连上进握手，连不上进退避重连
bool LinkSession::start(qint64 nNowUs, QString* pErr) {
    m_bStarted = true;  // 20261031 ZJH 标记已启动，之后 poll 才会推进与重连
    QString strErr;     // 20261031 ZJH 传输或发送报的错
    if (!m_pTransport || !m_pTransport->open(&strErr)) {  // 20261031 ZJH 没有传输，或连不上
        enterConnecting(nNowUs, strErr.isEmpty() ? QStringLiteral("无传输") : strErr);  // 20261031 ZJH 进退避重连，原因记进最近错误
        if (pErr) *pErr = m_strLastError;                 // 20261031 ZJH 把最近错误交给调用方
        return false;             // 20261031 ZJH 这一次没连上
    }
    m_state = SessionState::Handshaking;                  // 20261031 ZJH 连上了，进入握手阶段
    m_parser = FrameParser();     // 新连接 ⇒ 旧缓冲作废，否则半条旧帧会污染新流
    m_lstRemoteTools.clear();     // 20261031 ZJH 新连接，清掉上一条连接对端报的算子清单
    m_mapRemoteToolSpecs.clear();  // 20261031 ZJH 同上，清掉对端报的签名表
    // 20260913 ZJH 主机先开口（架构文档 §8.4：主机主动连从机）；从机等对方的 Hello 再回
    if (m_cfg.bIsMaster && !sendFrame(LinkMsgType::Hello, m_cfg.hello.toPayload(), &strErr)) {
        enterConnecting(nNowUs, strErr);  // 20261031 ZJH 主机发 Hello 失败，按断开处理
        if (pErr) *pErr = m_strLastError;  // 20261031 ZJH 把最近错误交给调用方
        return false;                      // 20261031 ZJH 这一次没连成
    }
    return true;  // 20261031 ZJH 连上了，握手还没完成
}

// 20261031 ZJH 停会话：关传输、转离线，之后不再重连
void LinkSession::stop() {
    m_bStarted = false;  // 20261031 ZJH 清启动标记，poll 不再推进
    if (m_pTransport) m_pTransport->close();  // 20261031 ZJH 有传输就关掉
    m_state = SessionState::Offline;          // 20261031 ZJH 转为离线
}

// 20261031 ZJH 断开当前连接并排好下一次重连时刻
void LinkSession::enterConnecting(qint64 nNowUs, const QString& strWhy) {
    if (!strWhy.isEmpty()) m_strLastError = strWhy;  // 20261031 ZJH 有原因才覆盖最近错误，空原因保留旧的
    // 20261029 ZJH 审核 P3c（P2b 报；README ⑨「退避 100 ms 起，翻倍，封顶 5 s」）：从握手阶段进来 = 连上了、还没走到 goOnline 就断——算一次失败的重连，
    // 20261029 ZJH 翻倍（封顶）再等，同连不上、握手被拒。原来只有 rejectHandshake 翻倍：发 Hello / HelloAck 失败、刚连上就被对端断开都按当前间隔重连，
    // 20261029 ZJH 对端「一连就断」时（上线归位后）永远 100 ms 一次、两端日志刷屏。从在线进来不翻倍：退避在 goOnline 已归位，断网恢复后要快重连
    if (m_state == SessionState::Handshaking) m_nBackoffMs = qMin(m_nBackoffMs * 2, m_cfg.nBackoffMaxMs);
    if (m_pTransport) m_pTransport->close();  // 20261031 ZJH 关掉当前连接
    m_state = m_bStarted ? SessionState::Connecting : SessionState::Offline;  // 20261031 ZJH 已启动就进退避重连，已停则离线
    m_parser = FrameParser();                 // 20261031 ZJH 丢掉旧连接的半截缓冲
    m_nNextAttemptUs = nNowUs + static_cast<qint64>(m_nBackoffMs) * 1000;     // 20261031 ZJH 按当前退避间隔排下一次重连
}

// 20261031 ZJH 到点重连一次
void LinkSession::tryConnect(qint64 nNowUs) {
    ++m_stats.nReconnectAttempts;  // 20261031 ZJH 重连尝试计数加一
    QString strErr;                // 20261031 ZJH 连接失败的原因
    if (m_pTransport && m_pTransport->open(&strErr)) {  // 20261031 ZJH 这次连上了
        // 20261029 ZJH 审核 A3-5（README ⑨）：TCP 打开**不算**重连成功，退避不在这里归位——口令 / 版本配错时 TCP 每次都通、握手每次被拒，
        // 在这里归位的话被拒之后永远 100 ms 重连一次（两端每秒十几行日志）。归位挪到 goOnline（握手成了才算成功）
        m_state = SessionState::Handshaking;
        m_parser = FrameParser();  // 20261031 ZJH 新连接，旧缓冲作废
        m_lstRemoteTools.clear();  // 20261031 ZJH 清掉上一条连接对端报的算子清单
        m_mapRemoteToolSpecs.clear();  // 20261031 ZJH 清掉对端报的签名表
        if (m_cfg.bIsMaster && !sendFrame(LinkMsgType::Hello, m_cfg.hello.toPayload(), &strErr))  // 20261031 ZJH 主机连上后先发 Hello，发失败就再进退避
            enterConnecting(nNowUs, strErr);
        return;                        // 20261031 ZJH 连上了，握手结果等后续帧
    }
    // 20260913 ZJH 还是不通：翻倍再等，封顶不再涨
    m_strLastError = strErr;
    m_nBackoffMs = qMin(m_nBackoffMs * 2, m_cfg.nBackoffMaxMs);  // 20261031 ZJH 退避间隔翻倍，不超过封顶
    m_nNextAttemptUs = nNowUs + static_cast<qint64>(m_nBackoffMs) * 1000;  // 20261031 ZJH 按新的间隔排下一次重连
}

// 20261031 ZJH 编一帧写到传输上，不检查会话阶段
bool LinkSession::sendFrame(LinkMsgType type, const QByteArray& payload, QString* pErr) {
    if (!m_pTransport) { if (pErr) *pErr = QStringLiteral("无传输"); return false; }   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
    LinkFrame f;  // 20261031 ZJH 要发出的帧
    f.type = type;  // 20261031 ZJH 消息类型
    f.nSeq = m_nNextSeq++;  // 20261031 ZJH 分配序号，下一帧序号随之加一
    f.payload = payload;    // 20261031 ZJH 消息体
    if (!m_pTransport->writeAll(encodeFrame(f), pErr)) return false;  // 20261031 ZJH 编帧并整段写出，写失败原因在 pErr 里
    ++m_stats.nSent;        // 20261031 ZJH 发出帧数加一
    return true;            // 20261031 ZJH 已写到传输上
}

// 20261031 ZJH 发一条业务消息，只有在线时才放行
bool LinkSession::send(LinkMsgType type, const QByteArray& payload, QString* pErr) {
    // 20260913 ZJH 握手完成前一律拒。「还没确认对端是谁就把方案推过去」必须挡住——
    // 万一接错了机器，推过去的是别条线的方案，而那台机会照着跑
    if (m_state != SessionState::Online) {
        if (pErr) *pErr = QStringLiteral("会话尚未握手完成（当前状态 %1），不发业务消息")   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
                              .arg(static_cast<int>(m_state));
        return false;  // 20261031 ZJH 不在线，拒发
    }
    return sendFrame(type, payload, pErr);  // 20261031 ZJH 在线，编帧写出
}

// 20261031 ZJH 握手成功后转为在线
void LinkSession::goOnline(qint64 nNowUs) {
    m_state = SessionState::Online;  // 20261031 ZJH 转为在线，业务消息从此可发
    m_strLastError.clear();          // 20261031 ZJH 上线了，旧的断开原因不再有意义
    // 20260913 ZJH 连上了，退避**归位**。不归位的话，一次长时间断网之后即使网络已经恢复，
    // 下一次抖动也要等满封顶时长才重连——那是现场最容易骂人的那种「明明网好了还不通」。
    // 20261029 ZJH 审核 A3-5：从 tryConnect 的「TCP 打开」挪到这里——握手成了才算重连成功（README ⑨）
    m_nBackoffMs = m_cfg.nBackoffStartMs;
    // 20260913 ZJH 上线这一刻就给两个心跳时刻盖戳。拿 0 当「还没发过/收过」的哨兵是不行的：
    // 调用方的时钟可以正好是 0（用例里就是），那会让从机每次 poll 都补发一次心跳，
    // 也会让主机在刚上线的那一拍就把对方判失联
    m_nLastHeartbeatSentUs = nNowUs;
    m_nLastHeartbeatGotUs  = nNowUs;  // 20261031 ZJH 收心跳的基准也从上线这一刻算
}

// 20261031 ZJH 拒绝握手：按需先告诉对端原因，再断开进退避
void LinkSession::rejectHandshake(qint64 nNowUs, const QString& strWhy, bool bNotifyPeer) {
    ++m_stats.nHandshakeRejects;  // 20261031 ZJH 握手被拒计数加一
    QZ_LOGW("LinkSession", QStringLiteral("握手被拒：%1").arg(strWhy));  // 20261031 ZJH 记一条警告，原因里不含口令
    // 20260913 ZJH 先把原因**告诉对端**再断。只断不说的话，对端那头看到的是
    // 「连上了又断了」，反复几次也查不出到底是版本不同还是口令漏配。
    // 这条 Ack 的 strError 直接用本地判定的原因文本——那些文本是 LinkMessage 那边
    // 专门写过的，口令校验的原因里**绝不含口令本身**
    if (bNotifyPeer) {
        AckMsg nak;  // 20261031 ZJH 否定应答
        nak.bOk = false;  // 20261031 ZJH 明确标为不成
        nak.strError = strWhy;  // 20261031 ZJH 把拒绝原因带给对端
        QString strIgnored;     // 20261031 ZJH 发送失败的原因，不再追究
        sendFrame(LinkMsgType::Ack, nak.toPayload(), &strIgnored);   // 尽力而为：断在路上也不再追究
    }
    // 20260913 ZJH **主动断开**而不是挂在半握手状态：挂着的话对端会一直等，
    // 现场看到的是「连上了但什么都不动」，比干脆断开难查得多。
    // 断开后照常进退避重连——对端可能正在升级，升完就通了
    // 20261029 ZJH 审核 A3-5（README「退避 100 ms 起，翻倍，封顶 5 s」）：被拒算一次失败的重连——翻倍（封顶）再等，同连不上
    // 20261029 ZJH 审核 P3c：握手阶段被拒的翻倍挪进 enterConnecting（凡没走到 goOnline 就断都在那里翻一次，这里再翻就成了 ×4）；
    // 20261029 ZJH 这里只补「在线时又被拒」那一种——从机在线时新主机连进来、口令 / 版本不对（Hello / HelloAck 不论状态都会处理）
    if (m_state != SessionState::Handshaking) m_nBackoffMs = qMin(m_nBackoffMs * 2, m_cfg.nBackoffMaxMs);
    enterConnecting(nNowUs, strWhy);  // 20261031 ZJH 断开并进退避重连
}

// 20261031 ZJH 从机侧处理主机的 Hello：解包、校验口令与版本，通过就回 HelloAck 并上线
void LinkSession::handleHello(const LinkFrame& frame, qint64 nNowUs) {
    // 从机侧：收到主机的 Hello，校验之后回 HelloAck
    HelloMsg remote;
    QString strErr;  // 20261031 ZJH 解包或校验失败的原因
    if (!HelloMsg::fromPayload(frame.payload, &remote, &strErr)) { rejectHandshake(nNowUs, strErr, true); return; }  // 20261031 ZJH 解不开 Hello，告诉对端后断开

    if (!passwordAccepted(m_cfg.hello.strPassword, remote.strPassword, &strErr)) { rejectHandshake(nNowUs, strErr, true); return; }  // 20261031 ZJH 口令对不上，告诉对端后断开

    // 20260913 ZJH 版本比对两端用同一个函数：把对方的 Hello 转成 HelloAck 的形状再比，
    // 免得主从两侧各写一套比对规则、将来改一处漏一处
    HelloAckMsg asAck;
    asAck.nProtocolVersion = remote.nProtocolVersion;  // 20261031 ZJH 对方的协议版本
    asAck.strSoftwareVersion = remote.strSoftwareVersion;  // 20261031 ZJH 对方的软件版本
    asAck.strHalconVersion = remote.strHalconVersion;      // 20261031 ZJH 对方的 HALCON 版本
    if (!handshakeCompatible(m_cfg.hello, asAck, &strErr)) { rejectHandshake(nNowUs, strErr, true); return; }  // 20261031 ZJH 版本不兼容，告诉对端后断开

    HelloAckMsg ack;  // 20261031 ZJH 本端要回的 HelloAck
    ack.nProtocolVersion = m_cfg.hello.nProtocolVersion;  // 20261031 ZJH 本端协议版本
    ack.strSoftwareVersion = m_cfg.hello.strSoftwareVersion;  // 20261031 ZJH 本端软件版本
    ack.strHalconVersion = m_cfg.hello.strHalconVersion;      // 20261031 ZJH 本端 HALCON 版本
    ack.lstTools = m_cfg.lstLocalTools;           // 20261031 ZJH 本机已加载的算子清单，主机推方案前比对用
    ack.mapToolSpecs = m_cfg.mapLocalToolSpecs;   // 20260914 ZJH HC11：参数规格签名，主机拿它比
    if (!sendFrame(LinkMsgType::HelloAck, ack.toPayload(), &strErr)) { enterConnecting(nNowUs, strErr); return; }  // 20261031 ZJH 回 HelloAck 失败，按断开处理
    goOnline(nNowUs);  // 20261031 ZJH 握手完成，转为在线
}

// 20261031 ZJH 主机侧处理从机的 HelloAck：解包、校验版本，通过就上线
void LinkSession::handleHelloAck(const LinkFrame& frame, qint64 nNowUs) {
    // 主机侧：收到从机的 HelloAck，校验之后上线
    HelloAckMsg remote;
    QString strErr;                       // 20261031 ZJH 解包或校验失败的原因
    if (!HelloAckMsg::fromPayload(frame.payload, &remote, &strErr)) { rejectHandshake(nNowUs, strErr, true); return; }  // 20261031 ZJH 解不开 HelloAck，告诉对端后断开
    if (!handshakeCompatible(m_cfg.hello, remote, &strErr)) { rejectHandshake(nNowUs, strErr, true); return; }          // 20261031 ZJH 版本不兼容，告诉对端后断开
    m_lstRemoteTools = remote.lstTools;   // 推方案前比对就靠它
    m_mapRemoteToolSpecs = remote.mapToolSpecs;   // 20260914 ZJH HC11
    goOnline(nNowUs);                     // 20261031 ZJH 握手完成，转为在线
}

// 20261031 ZJH 处理拆出来的一帧：握手与心跳在这里消化，其余在线时交给业务回调
void LinkSession::onFrame(const LinkFrame& frame, qint64 nNowUs) {
    ++m_stats.nGot;  // 20261031 ZJH 收到帧数加一
    switch (frame.type) {  // 20261031 ZJH 按消息类型分派
        case LinkMsgType::Hello:                      // 20261031 ZJH Hello 只有从机处理，主机收到就忽略
            if (!m_cfg.bIsMaster) handleHello(frame, nNowUs);  // 20261031 ZJH 从机侧走 Hello 校验
            return;                                   // 握手帧不派发给业务回调
        case LinkMsgType::HelloAck:                   // 20261031 ZJH HelloAck 只有主机处理
            if (m_cfg.bIsMaster) handleHelloAck(frame, nNowUs);  // 20261031 ZJH 主机侧走 HelloAck 校验
            return;  // 20261031 ZJH 握手帧不派发给业务回调
        case LinkMsgType::Heartbeat: {                // 20261031 ZJH 心跳帧
            ++m_stats.nHeartbeatsGot;                 // 20261031 ZJH 收到心跳计数加一
            m_nLastHeartbeatGotUs = nNowUs;           // 20261031 ZJH 刷新收到心跳的时刻，失联判定以它为基准
            // 20260914 ZJH 心跳仍然**不进 frameSink**（它是链路的事不是业务的事），
            // 但里面装着从机的运行状况与每站最后的件号，主机侧要拿它比对——走单独的出口
            if (m_heartbeatSink) {
                HeartbeatMsg hb;  // 20261031 ZJH 解出来的心跳内容
                QString strErr;   // 20261031 ZJH 解包失败的原因
                if (HeartbeatMsg::fromPayload(frame.payload, &hb, &strErr)) m_heartbeatSink(hb);  // 20261031 ZJH 解得开才交给拥有者
                else QZ_LOGW("LinkSession", QStringLiteral("解不开心跳：%1").arg(strErr));              // 20261031 ZJH 解不开只记警告，链路照常
            }
            return;  // 20261031 ZJH 心跳不进业务回调
        }
        case LinkMsgType::Ack:  // 20261031 ZJH 应答帧
            // 20260913 ZJH 握手期间的否定应答 = 对端在告诉我们它为什么拒。照办断开，
            // 并把**对端给的原因**记下来：本地什么都没测出来，能查的线索只有这一句。
            // 这里不再回执（bNotifyPeer=false），否则两边能互相回执停不下来
            if (m_state == SessionState::Handshaking) {
                AckMsg ack;  // 20261031 ZJH 解出来的应答
                QString strErr;  // 20261031 ZJH 解包失败的原因
                if (AckMsg::fromPayload(frame.payload, &ack, &strErr) && !ack.bOk) {  // 20261031 ZJH 是对端发来的否定应答
                    rejectHandshake(nNowUs, QStringLiteral("对端拒绝握手：%1").arg(ack.strError), false);  // 20261031 ZJH 照对端给的原因断开，不再回执
                    return;      // 20261031 ZJH 握手已作废，不往下派发
                }
            }
            break;
        default:  // 20261031 ZJH 其它业务帧
            break;
    }
    if (m_state == SessionState::Online && m_sink) m_sink(frame);  // 20261031 ZJH 只有在线时才把帧交给业务回调
}

// 20261031 ZJH 推进一拍：重连、读字节拆帧、处理握手与心跳、判失联
void LinkSession::poll(qint64 nNowUs) {
    if (!m_bStarted) return;  // 20261031 ZJH 没 start 或已 stop，什么都不做

    if (m_state == SessionState::Connecting) {  // 20261031 ZJH 正在退避重连
        if (nNowUs >= m_nNextAttemptUs) tryConnect(nNowUs);  // 20261031 ZJH 到点才重连一次
        return;  // 20261031 ZJH 重连阶段不读数据
    }
    if (!m_pTransport || !m_pTransport->isOpen()) { enterConnecting(nNowUs, QStringLiteral("连接已断开")); return; }  // 20261031 ZJH 连接已经不在了，进退避重连

    // 读并拆帧
    QByteArray chunk;
    QString strErr;  // 20261031 ZJH 读数据或发心跳失败的原因
    if (!m_pTransport->readAvailable(&chunk, &strErr)) { enterConnecting(nNowUs, strErr); return; }  // 20261031 ZJH 读失败说明连接出了问题，进退避重连
    if (!chunk.isEmpty()) m_parser.append(chunk);  // 20261031 ZJH 有新字节才喂给拆帧器
    LinkFrame f;     // 20261031 ZJH 拆出来的一帧
    while (m_parser.next(&f)) {                    // 20261031 ZJH 把缓冲里的完整帧逐个取出
        onFrame(f, nNowUs);                        // 20261031 ZJH 处理这一帧，可能改变会话阶段
        // 20260913 ZJH 握手被拒或链路断了就别再处理缓冲里剩下的帧——那些字节属于一条
        // 已经作废的连接，而且 m_parser 刚被重置过
        if (m_state != SessionState::Handshaking && m_state != SessionState::Online) return;
    }

    if (m_state != SessionState::Online) return;  // 20261031 ZJH 还没上线就不发心跳也不判失联

    // 20260913 ZJH 心跳：从机发、主机盯（架构文档 §8.5 把 Heartbeat 列为从 → 主）
    if (!m_cfg.bIsMaster) {
        if (nNowUs - m_nLastHeartbeatSentUs >= static_cast<qint64>(m_cfg.nHeartbeatMs) * 1000) {  // 20261031 ZJH 离上次发心跳已满一个周期
            const QByteArray payload = m_heartbeatPayload ? m_heartbeatPayload() : HeartbeatMsg{}.toPayload();  // 20261031 ZJH 心跳内容由拥有者填，没接就发一条空心跳
            if (sendFrame(LinkMsgType::Heartbeat, payload, &strErr)) {  // 20261031 ZJH 发心跳成功
                ++m_stats.nHeartbeatsSent;  // 20261031 ZJH 发出心跳计数加一
                m_nLastHeartbeatSentUs = nNowUs;                        // 20261031 ZJH 记下这次发心跳的时刻
            } else {                        // 20261031 ZJH 发心跳失败
                enterConnecting(nNowUs, strErr);                        // 20261031 ZJH 按断开处理，进退避重连
            }
        }
        return;  // 20261031 ZJH 从机不判失联，到此为止
    }

    // 20260913 ZJH 主机侧判失联：从「上一次收到心跳的时刻」起，连续漏满 nMissesToLose 个周期。
    // 基准在 goOnline 里就盖过戳，所以刚上线的那一拍不会被误判
    const qint64 nLimitUs = static_cast<qint64>(m_cfg.nHeartbeatMs) * 1000 * m_cfg.nMissesToLose;
    if (nNowUs - m_nLastHeartbeatGotUs >= nLimitUs) {  // 20261031 ZJH 离上次收到心跳已超门限
        ++m_stats.nLost;  // 20261031 ZJH 失联计数加一
        QZ_LOGW("LinkSession", QStringLiteral("连续 %1 个周期没收到心跳，判失联").arg(m_cfg.nMissesToLose));  // 20261031 ZJH 记一条警告
        enterConnecting(nNowUs, QStringLiteral("心跳失联"));  // 20261031 ZJH 断开并进退避重连
    }
}

}
