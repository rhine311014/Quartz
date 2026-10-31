#include "CommLinkTransport.h"
#include "TcpClientTransport.h"

namespace quartz::app {

// 20261031 ZJH 客户端式构造：接管底层传输，并把超时钳到合法范围
CommLinkTransport::CommLinkTransport(std::unique_ptr<comm::ITransport> pInner, const Config& cfg)
    : m_pInner(std::move(pInner)), m_cfg(cfg) {
    if (m_cfg.nWriteTimeoutMs < 1) m_cfg.nWriteTimeoutMs = 1;  // 20261031 ZJH 写超时至少 1 ms，不允许 0 或负数
    if (m_cfg.nReadTimeoutMs < 0) m_cfg.nReadTimeoutMs = 0;    // 20261031 ZJH 读超时负数按 0 处理，即不阻塞
}

// 20261031 ZJH 监听式构造：额外记下监听端指针，供 isOpen 判「在等人连进来」
CommLinkTransport::CommLinkTransport(std::unique_ptr<comm::TcpServerTransport> pServer, const Config& cfg)
    : m_cfg(cfg) {
    m_pServer = pServer.get();  // 20261031 ZJH 先取裸指针，所有权随后转给 m_pInner
    m_pInner = std::move(pServer);  // 20261031 ZJH 底层传输由 m_pInner 统一持有
    if (m_cfg.nWriteTimeoutMs < 1) m_cfg.nWriteTimeoutMs = 1;  // 20261031 ZJH 写超时至少 1 ms
    if (m_cfg.nReadTimeoutMs < 0) m_cfg.nReadTimeoutMs = 0;    // 20261031 ZJH 读超时负数按 0 处理
}

CommLinkTransport::~CommLinkTransport() = default;             // 20261031 ZJH 底层传输由 unique_ptr 自动释放

// 20261031 ZJH 打开底层传输，没有底层时直接报错
bool CommLinkTransport::open(QString* pErr) {
    if (!m_pInner) { if (pErr) *pErr = QStringLiteral("无底层传输"); return false; }   // 20260930 ZJH P6f：只进日志（i18n: skip）
    return m_pInner->open(pErr);  // 20261031 ZJH 交给底层传输去开，失败原因由它写进 pErr
}

void CommLinkTransport::close() { if (m_pInner) m_pInner->close(); }  // 20261031 ZJH 有底层才关，没有就什么都不做

// 20261031 ZJH 链路是否可用：监听端在听就算开着，否则看底层是否连着
bool CommLinkTransport::isOpen() const {
    if (!m_pInner) return false;  // 20261031 ZJH 没有底层传输，一律不算开着
    // 20260913 ZJH 监听端：还没人连进来也算「开着」。会话那时停在 Handshaking 等对方的 Hello，
    // 恰好是该等的状态；照搬底层「有活动连接」的判据，会话每拍都会以为断线而 close 掉监听，
    // 退避、再监听——一直在自己踹自己，而且每次 close 都可能踢掉一个正要连进来的主机
    if (m_pServer && m_pServer->isListening()) return true;
    return m_pInner->isOpen();  // 20261031 ZJH 客户端式：照底层「是否连着」回答
}

// 20261031 ZJH 把整帧一次写出去，按配置的写超时
bool CommLinkTransport::writeAll(const QByteArray& data, QString* pErr) {
    if (!m_pInner) { if (pErr) *pErr = QStringLiteral("无底层传输"); return false; }   // 20260930 ZJH P6f：只进日志（i18n: skip）
    return m_pInner->writeAll(data, m_cfg.nWriteTimeoutMs, pErr);                 // 20261031 ZJH 写不全由底层判失败，原因写进 pErr
}

// 20261031 ZJH 不阻塞地读一拍，把「没数据」与「断了」区分开
bool CommLinkTransport::readAvailable(QByteArray* pBuf, QString* pErr) {
    if (!m_pInner) { if (pErr) *pErr = QStringLiteral("无底层传输"); return false; }   // 20260930 ZJH P6f：只进日志（i18n: skip）
    QString strErr;  // 20261031 ZJH 底层的错误文案先暂存，确认真断了才交给调用方
    if (m_pInner->readAvailable(pBuf, m_cfg.nReadTimeoutMs, &strErr)) return true;  // 20261031 ZJH 读到了数据，直接成功
    // 20260913 ZJH 整个适配器唯一有决策含量的地方（理由见头文件）：底层对「这一拍没数据」
    // 与「断了」都返回 false，而会话对两者的处置完全相反。靠**状态**分辨，不靠错误文案——
    // 文案哪天改一个字，靠匹配的判断就静默失灵了。
    // 监听端还多一层：「还没人连进来」对一个监听者根本不是错误，是它的常态。
    // 判据与 isOpen() 保持同一套，否则会出现「说自己开着、读却报断了」的自相矛盾
    if (m_pServer && m_pServer->isListening()) return true;
    if (m_pInner->isOpen() && m_pInner->state() == comm::LinkState::Connected) return true;  // 20261031 ZJH 读失败但仍连着，说明只是这一拍没数据
    if (pErr) *pErr = strErr;  // 20261031 ZJH 真断了才把底层的错误原因交出去
    return false;              // 20261031 ZJH 链路已断，会话据此进入重连
}

// 20261031 ZJH 主机一端：建 TCP 客户端连从机，再包一层适配器
std::unique_ptr<link::ILinkTransport> makeTcpLinkTransport(const QString& strHost, quint16 nPort,
                                                           int nConnectTimeoutMs) {
    auto pTcp = std::make_unique<comm::TcpClientTransport>(strHost, nPort, nConnectTimeoutMs);  // 20261031 ZJH 底层 TCP 客户端，带连接超时
    return std::make_unique<CommLinkTransport>(std::move(pTcp));  // 20261031 ZJH 包成会话要的传输接口返回
}

// 20261031 ZJH 从机一端：建 TCP 监听并立即绑端口，再包一层适配器
std::unique_ptr<link::ILinkTransport> makeTcpLinkAcceptor(quint16 nPort, quint16* pBoundPort) {
    auto pSrv = std::make_unique<comm::TcpServerTransport>(nPort, QStringLiteral("主从链路"));   // 20260930 ZJH P6f：当键 / 名字用（i18n: skip）
    // 20260913 ZJH 端口要在这里就绑上：调用方多半要把实际端口写进日志或配置，
    // 而那发生在会话 start() 之前。open() 是幂等的，会话稍后再开一次没有副作用
    QString strIgnored;
    pSrv->open(&strIgnored);  // 20261031 ZJH 立即绑端口，失败原因不在这里处理，会话稍后再开
    if (pBoundPort) *pBoundPort = pSrv->boundPort();  // 20261031 ZJH 调用方要实际端口时取回，端口传 0 时由系统挑
    return std::make_unique<CommLinkTransport>(std::move(pSrv));  // 20261031 ZJH 包成监听式适配器返回
}

}
