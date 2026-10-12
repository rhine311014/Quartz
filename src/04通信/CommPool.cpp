// 20260913 ZJH M4-P4 Task13：通道池实现
#include "CommPool.h"
#include "Logger.h"
#include "MasterChannel.h"
#include "SlaveChannel.h"
#include "TcpClientTransport.h"
#include "SerialTransport.h"
#include "TcpServerTransport.h"
#include "TextChannel.h"            // 20261012 ZJH Q9a：protocol.type = "text"
#include "UdpTransport.h"            // 20261005 ZJH BV 复刻 P1-2：transport.type = "udp"
#include "协议/AsciiTemplate.h"
#include "协议/KeyencePcLink.h"
#include "协议/KeyencePcLinkBv.h"   // 20261005 ZJH BV 复刻 P1-2：protocol.type = "pcLinkBv"
#include "协议/MitsubishiMc3e.h"
#include "协议/ModbusRtu.h"
#include "协议/ModbusTcp.h"
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::comm {

std::unique_ptr<IProtocol> makeProtocol(const ChannelConfig& c) {
    if (c.strProtocol == QLatin1String("modbusTcp")) return std::make_unique<ModbusTcp>(c.nUnitId, c.bForceFc16);
    // 20260913 ZJH RTU 复用 unitId 当**从站地址**：概念相同（总线上寻址哪一台），键名不另起
    if (c.strProtocol == QLatin1String("modbusRtu")) return std::make_unique<ModbusRtu>(c.nUnitId, c.bForceFc16);
    if (c.strProtocol == QLatin1String("mc3e"))      return std::make_unique<MitsubishiMc3e>();
    if (c.strProtocol == QLatin1String("pcLink"))    return std::make_unique<KeyencePcLink>();
    // 20261005 ZJH BV 复刻 P1-2：基恩士上位链路 BV 口径，选项（结束符 / 上限 / E1 开链路）由 CommConfig 解析好
    if (c.strProtocol == QLatin1String("pcLinkBv"))  return std::make_unique<KeyencePcLinkBv>(c.pcLinkBv);
    if (c.strProtocol == QLatin1String("ascii"))     return std::make_unique<AsciiTemplate>(c.ascii);
    return nullptr;   // 20260913 ZJH CommConfig 已经校验过协议名，走到这里说明两处表没对齐
}

TextChannelOptions textOptionsOf(const ChannelConfig& c) {
    TextChannelOptions o;   // 20261012 ZJH Q9a：与通道配置一一对应
    o.eTerminator = c.eTextTerminator;                                 // 20261012 ZJH 结束符
    o.bServer = c.strTransport == QLatin1String("tcpServer");          // 20261012 ZJH 机械手连进来
    o.nConnectTimeoutMs = c.nConnectTimeoutMs;                         // 20261012 ZJH start 等第一拍多久
    o.nReconnectIntervalMs = c.nReconnectIntervalMs;                   // 20261012 ZJH 0 = 退避表
    return o;
}

SlaveChannelOptions slaveOptionsOf(const ChannelConfig& c) {
    SlaveChannelOptions o;   // 20260927 ZJH ③ P2：从 CommPool::build 里抽出来，试跑校验件照同一张表建从站
    o.nPort = c.nPort;
    o.nUnitId = c.nUnitId;
    o.nRegisterSize = c.nRegisterSize;
    return o;
}

QString lookupErrorText(const QString& strName, const QStringList& lstChannelNames) {
    // 20260913 ZJH 文案要**列出有哪些**：通道名写错时，光说「找不到」还得让人去翻方案文件
    // 20260927 ZJH ③ P2：从 CommPool::lookup 抽出来，试跑校验件与产线说同一句话
    if (lstChannelNames.isEmpty()) return QCoreApplication::translate("CommPool", "通道 %1 不存在：本方案的 comm 段没有定义任何通道").arg(strName);
    return QCoreApplication::translate("CommPool", "通道 %1 不存在，本方案有：%2").arg(strName, lstChannelNames.join(QCoreApplication::translate("CommPool", "、")));
}

namespace {

std::unique_ptr<ITransport> makeTransport(const ChannelConfig& c) {
    if (c.strTransport == QLatin1String("serial")) {
        return std::make_unique<SerialTransport>(c.serial);
    }
    if (c.strTransport == QLatin1String("tcpServer")) {
        return std::make_unique<TcpServerTransport>(c.nPort, c.strName);
    }
    if (c.strTransport == QLatin1String("udp")) {
        // 20261005 ZJH BV 复刻 P1-2：协议号 35 / 36 强制 UDP；参数与 tcpClient 同（对端主机、端口、解析时限）
        return std::make_unique<UdpTransport>(c.strHost, c.nPort, c.nConnectTimeoutMs);
    }
    return std::make_unique<TcpClientTransport>(c.strHost, c.nPort, c.nConnectTimeoutMs);
}

}   // namespace

CommPool::CommPool() = default;

CommPool::~CommPool() {
    // 20260913 ZJH 析构自己收尾：异常路径下没人调 stopAll，漏了会留下 socket 与线程
    stopAll();
}

bool CommPool::build(const CommConfig& cfg, QString* pErr) {
    stopAll();
    m_channels.clear();
    m_index.clear();

    for (const ChannelConfig& c : cfg.channels) {
        if (c.bSlave) {
            auto pCh = std::make_unique<SlaveChannel>(c.strName, slaveOptionsOf(c));   // 20260927 ZJH ③ P2：与试跑校验件同一张表
            m_index.insert(c.strName, pCh.get());
            m_channels.push_back(std::move(pCh));
            continue;
        }
        if (c.strProtocol == QLatin1String("text")) {
            // 20261012 ZJH Q9a：文本通道不走协议对象。传输按值捕获这一条配置、每次 start 在通道线程上现造（线程亲和；停线再启动也走它）
            auto pCh = std::make_unique<TextChannel>(c.strName, [c] { return makeTransport(c); }, textOptionsOf(c));
            m_index.insert(c.strName, pCh.get());
            m_channels.push_back(std::move(pCh));
            continue;
        }
        auto pProto = makeProtocol(c);
        if (!pProto) {
            if (pErr) *pErr = QCoreApplication::translate("CommPool", "通道 %1：协议「%2」无法实例化").arg(c.strName, c.strProtocol);
            m_channels.clear();
            m_index.clear();
            return false;
        }
        MasterChannelOptions o;
        o.nRequestTimeoutMs = c.nRequestTimeoutMs;
        o.nConnectTimeoutMs = c.nConnectTimeoutMs;
        o.strAddrPrefix = c.strAddrPrefix;
        o.nReconnectIntervalMs = c.nReconnectIntervalMs;   // 20261005 ZJH BV 复刻 S-FRM-05：0 = 退避表
        o.bKeepLinkOnTimeout = c.bKeepLinkOnTimeout;       // 20261005 ZJH 评审 R1/R2：超时不断链（BV 口径）
        auto pCh = std::make_unique<MasterChannel>(c.strName, makeTransport(c), std::move(pProto), o);
        // 20260927 ZJH ③-P0：给重启工厂。按值捕获这一条通道的配置——池里的 cfg 是调用方的，build 返回后不保证还在。
        // 工位 / 件号源只持池、不持通道指针，通道对象不换，停线再启动对它们透明
        pCh->setRestartFactories([c] { return makeTransport(c); }, [c] { return makeProtocol(c); });
        m_index.insert(c.strName, pCh.get());
        m_channels.push_back(std::move(pCh));
    }
    return true;
}

bool CommPool::startAll(QString* pErr) {
    if (m_bStarted) return true;   // 幂等
    for (std::unique_ptr<ICommChannel>& p : m_channels) {
        QString strErr;
        bool bOk = false;
        // 20260913 ZJH 两种形态的启动语义不同，各自的 start 已经把差别封好了：
        // 主站首连失败仍返回 true（PLC 后上电是常态），从站监听失败返回 false（我方配置问题）
        if (auto* pMaster = dynamic_cast<MasterChannel*>(p.get())) {
            bOk = pMaster->start(&strErr);
        } else if (auto* pSlave = dynamic_cast<SlaveChannel*>(p.get())) {
            bOk = pSlave->start(&strErr);
        } else if (auto* pText = dynamic_cast<TextChannel*>(p.get())) {
            bOk = pText->start(&strErr);   // 20261012 ZJH Q9a：客户端首连失败仍为真；服务端监听失败为假（同主站 / 从站）
        } else {
            strErr = QCoreApplication::translate("CommPool", "未知通道类型");
        }
        if (!bOk) {
            if (pErr) *pErr = strErr;
            // 20260913 ZJH 一条起不来就整体回滚：留半套通道跑着会让「哪些能用」变成运气
            stopAll();
            return false;
        }
    }
    m_bStarted = true;
    if (!m_channels.empty()) {
        QZ_LOGI("Comm", QStringLiteral("通道池启动完成，共 %1 条：%2")
                            .arg(m_channels.size()).arg(channelNames().join(QStringLiteral("、"))));
    }
    return true;
}

void CommPool::stopAll() {
    for (std::unique_ptr<ICommChannel>& p : m_channels) {
        if (auto* pMaster = dynamic_cast<MasterChannel*>(p.get())) pMaster->stop();
        else if (auto* pSlave = dynamic_cast<SlaveChannel*>(p.get())) pSlave->stop();
        else if (auto* pText = dynamic_cast<TextChannel*>(p.get())) pText->stop();   // 20261012 ZJH Q9a
    }
    m_bStarted = false;
}

void CommPool::clear() {
    stopAll();
    m_channels.clear();
    m_index.clear();
}

ICommChannel* CommPool::channel(const QString& strName) {
    return m_index.value(strName, nullptr);
}

const ICommChannel* CommPool::channel(const QString& strName) const {
    return m_index.value(strName, nullptr);
}

QStringList CommPool::channelNames() const {
    QStringList out;
    out.reserve(static_cast<int>(m_channels.size()));
    for (const std::unique_ptr<ICommChannel>& p : m_channels) out << p->name();
    return out;   // 20260913 ZJH 按**建的顺序**返回，不按哈希顺序——界面列表要稳定
}

TextChannel* CommPool::textChannel(const QString& strName, QString* pErr) {
    ICommChannel* p = lookup(strName, pErr);   // 20261012 ZJH 查不到：与算子寻址同一句
    if (!p) return nullptr;
    auto* pText = dynamic_cast<TextChannel*>(p);   // 20261012 ZJH 形态对不对
    if (!pText && pErr) *pErr = QCoreApplication::translate("CommPool", "通道 %1 不是文本通道（protocol.type 要是 text）").arg(strName);
    return pText;
}

ICommChannel* CommPool::lookup(const QString& strName, QString* pErr) {
    ICommChannel* p = m_index.value(strName, nullptr);
    if (p) return p;
    if (pErr) *pErr = lookupErrorText(strName, channelNames());   // 20260927 ZJH ③ P2：与试跑校验件同一句
    return nullptr;
}

bool CommPool::readWords(const QString& strChannel, int nAddress, int nCount, QVector<quint16>* pOut, QString* pErr) {
    ICommChannel* p = lookup(strChannel, pErr);
    return p && p->readWords(nAddress, nCount, pOut, pErr);
}

bool CommPool::writeWords(const QString& strChannel, int nAddress, const QVector<quint16>& words, QString* pErr) {
    ICommChannel* p = lookup(strChannel, pErr);
    return p && p->writeWords(nAddress, words, pErr);
}

bool CommPool::sendBytes(const QString& strChannel, const QByteArray& data, QString* pErr) {
    ICommChannel* p = lookup(strChannel, pErr);
    return p && p->sendBytes(data, pErr);
}

}   // namespace quartz::comm
