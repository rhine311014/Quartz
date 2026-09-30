#include "CommLinkTransport.h"
#include "TcpClientTransport.h"

namespace quartz::app {

CommLinkTransport::CommLinkTransport(std::unique_ptr<comm::ITransport> pInner, const Config& cfg)
    : m_pInner(std::move(pInner)), m_cfg(cfg) {
    if (m_cfg.nWriteTimeoutMs < 1) m_cfg.nWriteTimeoutMs = 1;
    if (m_cfg.nReadTimeoutMs < 0) m_cfg.nReadTimeoutMs = 0;
}

CommLinkTransport::CommLinkTransport(std::unique_ptr<comm::TcpServerTransport> pServer, const Config& cfg)
    : m_cfg(cfg) {
    m_pServer = pServer.get();
    m_pInner = std::move(pServer);
    if (m_cfg.nWriteTimeoutMs < 1) m_cfg.nWriteTimeoutMs = 1;
    if (m_cfg.nReadTimeoutMs < 0) m_cfg.nReadTimeoutMs = 0;
}

CommLinkTransport::~CommLinkTransport() = default;

bool CommLinkTransport::open(QString* pErr) {
    if (!m_pInner) { if (pErr) *pErr = QStringLiteral("无底层传输"); return false; }   // 20260930 ZJH P6f：只进日志（i18n: skip）
    return m_pInner->open(pErr);
}

void CommLinkTransport::close() { if (m_pInner) m_pInner->close(); }

bool CommLinkTransport::isOpen() const {
    if (!m_pInner) return false;
    // 20260913 ZJH 监听端：还没人连进来也算「开着」。会话那时停在 Handshaking 等对方的 Hello，
    // 恰好是该等的状态；照搬底层「有活动连接」的判据，会话每拍都会以为断线而 close 掉监听，
    // 退避、再监听——一直在自己踹自己，而且每次 close 都可能踢掉一个正要连进来的主机
    if (m_pServer && m_pServer->isListening()) return true;
    return m_pInner->isOpen();
}

bool CommLinkTransport::writeAll(const QByteArray& data, QString* pErr) {
    if (!m_pInner) { if (pErr) *pErr = QStringLiteral("无底层传输"); return false; }   // 20260930 ZJH P6f：只进日志（i18n: skip）
    return m_pInner->writeAll(data, m_cfg.nWriteTimeoutMs, pErr);
}

bool CommLinkTransport::readAvailable(QByteArray* pBuf, QString* pErr) {
    if (!m_pInner) { if (pErr) *pErr = QStringLiteral("无底层传输"); return false; }   // 20260930 ZJH P6f：只进日志（i18n: skip）
    QString strErr;
    if (m_pInner->readAvailable(pBuf, m_cfg.nReadTimeoutMs, &strErr)) return true;
    // 20260913 ZJH 整个适配器唯一有决策含量的地方（理由见头文件）：底层对「这一拍没数据」
    // 与「断了」都返回 false，而会话对两者的处置完全相反。靠**状态**分辨，不靠错误文案——
    // 文案哪天改一个字，靠匹配的判断就静默失灵了。
    // 监听端还多一层：「还没人连进来」对一个监听者根本不是错误，是它的常态。
    // 判据与 isOpen() 保持同一套，否则会出现「说自己开着、读却报断了」的自相矛盾
    if (m_pServer && m_pServer->isListening()) return true;
    if (m_pInner->isOpen() && m_pInner->state() == comm::LinkState::Connected) return true;
    if (pErr) *pErr = strErr;
    return false;
}

std::unique_ptr<link::ILinkTransport> makeTcpLinkTransport(const QString& strHost, quint16 nPort,
                                                           int nConnectTimeoutMs) {
    auto pTcp = std::make_unique<comm::TcpClientTransport>(strHost, nPort, nConnectTimeoutMs);
    return std::make_unique<CommLinkTransport>(std::move(pTcp));
}

std::unique_ptr<link::ILinkTransport> makeTcpLinkAcceptor(quint16 nPort, quint16* pBoundPort) {
    auto pSrv = std::make_unique<comm::TcpServerTransport>(nPort, QStringLiteral("主从链路"));   // 20260930 ZJH P6f：当键 / 名字用（i18n: skip）
    // 20260913 ZJH 端口要在这里就绑上：调用方多半要把实际端口写进日志或配置，
    // 而那发生在会话 start() 之前。open() 是幂等的，会话稍后再开一次没有副作用
    QString strIgnored;
    pSrv->open(&strIgnored);
    if (pBoundPort) *pBoundPort = pSrv->boundPort();
    return std::make_unique<CommLinkTransport>(std::move(pSrv));
}

}
