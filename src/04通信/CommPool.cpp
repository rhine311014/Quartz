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

// 20261031 ZJH 按配置里的协议名造协议对象，造不出返回空（文本协议不走协议对象）
std::unique_ptr<IProtocol> makeProtocol(const ChannelConfig& c) {
    // 20261031 ZJH Modbus TCP：单元号与强制 FC16
    if (c.strProtocol == QLatin1String("modbusTcp")) return std::make_unique<ModbusTcp>(c.nUnitId, c.bForceFc16);
    // 20260913 ZJH RTU 复用 unitId 当**从站地址**：概念相同（总线上寻址哪一台），键名不另起
    if (c.strProtocol == QLatin1String("modbusRtu")) return std::make_unique<ModbusRtu>(c.nUnitId, c.bForceFc16);
    if (c.strProtocol == QLatin1String("mc3e"))      return std::make_unique<MitsubishiMc3e>();  // 20261031 ZJH 三菱 MC 3E：网络号等取缺省值
    if (c.strProtocol == QLatin1String("pcLink"))    return std::make_unique<KeyencePcLink>();   // 20261031 ZJH 基恩士上位链路原口径，无参数
    // 20261005 ZJH BV 复刻 P1-2：基恩士上位链路 BV 口径，选项（结束符 / 上限 / E1 开链路）由 CommConfig 解析好
    if (c.strProtocol == QLatin1String("pcLinkBv"))  return std::make_unique<KeyencePcLinkBv>(c.pcLinkBv);
    if (c.strProtocol == QLatin1String("ascii"))     return std::make_unique<AsciiTemplate>(c.ascii);  // 20261031 ZJH ASCII 模板：外壳选项
    return nullptr;   // 20260913 ZJH CommConfig 已经校验过协议名，走到这里说明两处表没对齐
}

// 20261031 ZJH 文本通道选项：结束符、是否服务端、连接时限、重连间隔
TextChannelOptions textOptionsOf(const ChannelConfig& c) {
    TextChannelOptions o;   // 20261012 ZJH Q9a：与通道配置一一对应
    o.eTerminator = c.eTextTerminator;                                 // 20261012 ZJH 结束符
    o.bServer = c.strTransport == QLatin1String("tcpServer");          // 20261012 ZJH 机械手连进来
    o.nConnectTimeoutMs = c.nConnectTimeoutMs;                         // 20261012 ZJH start 等第一拍多久
    o.nReconnectIntervalMs = c.nReconnectIntervalMs;                   // 20261012 ZJH 0 = 退避表
    return o;  // 20261031 ZJH 返回选项
}

// 20261031 ZJH 从站选项：端口、单元号、映像字数
SlaveChannelOptions slaveOptionsOf(const ChannelConfig& c) {
    SlaveChannelOptions o;   // 20260927 ZJH ③ P2：从 CommPool::build 里抽出来，试跑校验件照同一张表建从站
    o.nPort = c.nPort;       // 20261031 ZJH 监听端口
    o.nUnitId = c.nUnitId;   // 20261031 ZJH 单元号
    o.nRegisterSize = c.nRegisterSize;  // 20261031 ZJH 映像字数
    return o;                // 20261031 ZJH 返回选项
}

// 20261031 ZJH 通道名查不到时的报错原文：有通道就全部列出，没有就说 comm 段没定义
QString lookupErrorText(const QString& strName, const QStringList& lstChannelNames) {
    // 20260913 ZJH 文案要**列出有哪些**：通道名写错时，光说「找不到」还得让人去翻方案文件
    // 20260927 ZJH ③ P2：从 CommPool::lookup 抽出来，试跑校验件与产线说同一句话
    if (lstChannelNames.isEmpty()) return QCoreApplication::translate("CommPool", "通道 %1 不存在：本方案的 comm 段没有定义任何通道").arg(strName);
    // 20261031 ZJH 列出本方案全部通道名，用顿号分隔
    return QCoreApplication::translate("CommPool", "通道 %1 不存在，本方案有：%2").arg(strName, lstChannelNames.join(QCoreApplication::translate("CommPool", "、")));
}

namespace {

// 20261031 ZJH 按配置里的传输类型造传输对象：串口、监听、UDP，其余按 tcpClient 主动连
std::unique_ptr<ITransport> makeTransport(const ChannelConfig& c) {
    if (c.strTransport == QLatin1String("serial")) {  // 20261031 ZJH 串口传输
        return std::make_unique<SerialTransport>(c.serial);  // 20261031 ZJH 按串口参数造
    }
    if (c.strTransport == QLatin1String("tcpServer")) {      // 20261031 ZJH 监听式 TCP
        return std::make_unique<TcpServerTransport>(c.nPort, c.strName);  // 20261031 ZJH 监听端口，通道名做日志前缀
    }
    if (c.strTransport == QLatin1String("udp")) {            // 20261031 ZJH UDP 传输
        // 20261005 ZJH BV 复刻 P1-2：协议号 35 / 36 强制 UDP；参数与 tcpClient 同（对端主机、端口、解析时限）
        return std::make_unique<UdpTransport>(c.strHost, c.nPort, c.nConnectTimeoutMs);
    }
    return std::make_unique<TcpClientTransport>(c.strHost, c.nPort, c.nConnectTimeoutMs);  // 20261031 ZJH tcpClient：主动连 PLC
}

}   // namespace

CommPool::CommPool() = default;  // 20261031 ZJH 缺省构造：空池

// 20261031 ZJH 析构：停掉全部通道
CommPool::~CommPool() {
    // 20260913 ZJH 析构自己收尾：异常路径下没人调 stopAll，漏了会留下 socket 与线程
    stopAll();
}

// 20261031 ZJH 按配置建全部通道：先停掉并清空旧的，再逐条按形态建
bool CommPool::build(const CommConfig& cfg, QString* pErr) {
    stopAll();  // 20261031 ZJH 先停掉旧通道
    m_channels.clear();  // 20261031 ZJH 销毁旧通道
    m_index.clear();     // 20261031 ZJH 清掉旧索引

    for (const ChannelConfig& c : cfg.channels) {  // 20261031 ZJH 逐条通道配置
        if (c.bSlave) {  // 20261031 ZJH 从站：监听加寄存器映像
            auto pCh = std::make_unique<SlaveChannel>(c.strName, slaveOptionsOf(c));   // 20260927 ZJH ③ P2：与试跑校验件同一张表
            m_index.insert(c.strName, pCh.get());  // 20261031 ZJH 名字索引指向通道对象
            m_channels.push_back(std::move(pCh));  // 20261031 ZJH 所有权交给容器
            continue;
        }
        if (c.strProtocol == QLatin1String("text")) {  // 20261031 ZJH 文本通道：机械手控制器的一行一问一答
            // 20261012 ZJH Q9a：文本通道不走协议对象。传输按值捕获这一条配置、每次 start 在通道线程上现造（线程亲和；停线再启动也走它）
            auto pCh = std::make_unique<TextChannel>(c.strName, [c] { return makeTransport(c); }, textOptionsOf(c));
            m_index.insert(c.strName, pCh.get());      // 20261031 ZJH 名字索引指向通道对象
            m_channels.push_back(std::move(pCh));      // 20261031 ZJH 所有权交给容器
            continue;
        }
        auto pProto = makeProtocol(c);                 // 20261031 ZJH 其余都是主站：先造协议对象
        if (!pProto) {  // 20261031 ZJH 造不出协议：两张协议表没对齐
            // 20261031 ZJH 报协议无法实例化，带通道名与协议名
            if (pErr) *pErr = QCoreApplication::translate("CommPool", "通道 %1：协议「%2」无法实例化").arg(c.strName, c.strProtocol);
            m_channels.clear();                        // 20261031 ZJH 已建的通道也作废
            m_index.clear();  // 20261031 ZJH 清空索引
            return false;     // 20261031 ZJH 建池失败
        }
        MasterChannelOptions o;  // 20261031 ZJH 主站选项，取自通道配置
        o.nRequestTimeoutMs = c.nRequestTimeoutMs;         // 20261031 ZJH 请求超时
        o.nConnectTimeoutMs = c.nConnectTimeoutMs;         // 20261031 ZJH 连接超时
        o.strAddrPrefix = c.strAddrPrefix;                 // 20261031 ZJH 地址前缀
        o.nReconnectIntervalMs = c.nReconnectIntervalMs;   // 20261005 ZJH BV 复刻 S-FRM-05：0 = 退避表
        o.bKeepLinkOnTimeout = c.bKeepLinkOnTimeout;       // 20261005 ZJH 评审 R1/R2：超时不断链（BV 口径）
        // 20261031 ZJH 建主站通道：传输与协议各造一个交给它
        auto pCh = std::make_unique<MasterChannel>(c.strName, makeTransport(c), std::move(pProto), o);
        // 20260927 ZJH ③-P0：给重启工厂。按值捕获这一条通道的配置——池里的 cfg 是调用方的，build 返回后不保证还在。
        // 工位 / 件号源只持池、不持通道指针，通道对象不换，停线再启动对它们透明
        pCh->setRestartFactories([c] { return makeTransport(c); }, [c] { return makeProtocol(c); });
        m_index.insert(c.strName, pCh.get());  // 20261031 ZJH 名字索引指向通道对象
        m_channels.push_back(std::move(pCh));  // 20261031 ZJH 所有权交给容器
    }
    return true;  // 20261031 ZJH 全部建成
}

// 20261031 ZJH 按建的顺序启动全部通道，一条起不来就整体停掉并返回假
bool CommPool::startAll(QString* pErr) {
    if (m_bStarted) return true;   // 幂等
    for (std::unique_ptr<ICommChannel>& p : m_channels) {  // 20261031 ZJH 按建的顺序逐条启动
        QString strErr;            // 20261031 ZJH 这一条的失败原因
        bool bOk = false;          // 20261031 ZJH 这一条起没起来
        // 20260913 ZJH 两种形态的启动语义不同，各自的 start 已经把差别封好了：
        // 主站首连失败仍返回 true（PLC 后上电是常态），从站监听失败返回 false（我方配置问题）
        if (auto* pMaster = dynamic_cast<MasterChannel*>(p.get())) {
            bOk = pMaster->start(&strErr);  // 20261031 ZJH 主站：首连失败也算起来了
        } else if (auto* pSlave = dynamic_cast<SlaveChannel*>(p.get())) {  // 20261031 ZJH 从站
            bOk = pSlave->start(&strErr);  // 20261031 ZJH 从站：监听失败为假
        } else if (auto* pText = dynamic_cast<TextChannel*>(p.get())) {  // 20261031 ZJH 文本通道
            bOk = pText->start(&strErr);   // 20261012 ZJH Q9a：客户端首连失败仍为真；服务端监听失败为假（同主站 / 从站）
        } else {  // 20261031 ZJH 不认识的通道形态
            strErr = QCoreApplication::translate("CommPool", "未知通道类型");  // 20261031 ZJH 报未知通道类型
        }
        if (!bOk) {  // 20261031 ZJH 这一条没起来
            if (pErr) *pErr = strErr;  // 20261031 ZJH 把原因交给调用方
            // 20260913 ZJH 一条起不来就整体回滚：留半套通道跑着会让「哪些能用」变成运气
            stopAll();
            return false;              // 20261031 ZJH 启动失败
        }
    }
    m_bStarted = true;                 // 20261031 ZJH 全部起来了
    if (!m_channels.empty()) {         // 20261031 ZJH 有通道才记日志
        // 20261031 ZJH 记一条启动完成日志，带条数与全部通道名
        QZ_LOGI("Comm", QStringLiteral("通道池启动完成，共 %1 条：%2")
                            .arg(m_channels.size()).arg(channelNames().join(QStringLiteral("、"))));
    }
    return true;  // 20261031 ZJH 启动成功
}

// 20261031 ZJH 按建的顺序停掉全部通道，通道对象保留
void CommPool::stopAll() {
    for (std::unique_ptr<ICommChannel>& p : m_channels) {  // 20261031 ZJH 逐条停
        if (auto* pMaster = dynamic_cast<MasterChannel*>(p.get())) pMaster->stop();  // 20261031 ZJH 主站停
        else if (auto* pSlave = dynamic_cast<SlaveChannel*>(p.get())) pSlave->stop();  // 20261031 ZJH 从站停
        else if (auto* pText = dynamic_cast<TextChannel*>(p.get())) pText->stop();   // 20261012 ZJH Q9a
    }
    m_bStarted = false;  // 20261031 ZJH 标记未启动，下次 startAll 重新起
}

// 20261031 ZJH 停掉并清空：池回到从未 build 过的状态
void CommPool::clear() {
    stopAll();  // 20261031 ZJH 先停
    m_channels.clear();  // 20261031 ZJH 销毁全部通道
    m_index.clear();     // 20261031 ZJH 清掉索引
}

// 20261031 ZJH 按名字取通道，没有返回空
ICommChannel* CommPool::channel(const QString& strName) {
    return m_index.value(strName, nullptr);  // 20261031 ZJH 查索引，查不到给空
}

// 20261031 ZJH 按名字取通道（只读版），没有返回空
const ICommChannel* CommPool::channel(const QString& strName) const {
    return m_index.value(strName, nullptr);  // 20261031 ZJH 查索引，查不到给空
}

// 20261031 ZJH 全部通道名，按建的顺序
QStringList CommPool::channelNames() const {
    QStringList out;  // 20261031 ZJH 结果
    out.reserve(static_cast<int>(m_channels.size()));  // 20261031 ZJH 预留通道条数
    for (const std::unique_ptr<ICommChannel>& p : m_channels) out << p->name();  // 20261031 ZJH 按容器顺序逐条取名
    return out;   // 20260913 ZJH 按**建的顺序**返回，不按哈希顺序——界面列表要稳定
}

// 20261031 ZJH 按名字取文本通道：查不到或不是文本通道都返回空并写 pErr
TextChannel* CommPool::textChannel(const QString& strName, QString* pErr) {
    ICommChannel* p = lookup(strName, pErr);   // 20261012 ZJH 查不到：与算子寻址同一句
    if (!p) return nullptr;                        // 20261031 ZJH 查不到，pErr 已写好
    auto* pText = dynamic_cast<TextChannel*>(p);   // 20261012 ZJH 形态对不对
    // 20261031 ZJH 是通道但不是文本通道：报形态不对
    if (!pText && pErr) *pErr = QCoreApplication::translate("CommPool", "通道 %1 不是文本通道（protocol.type 要是 text）").arg(strName);
    return pText;  // 20261031 ZJH 文本通道，或空
}

// 20261031 ZJH 按名字找通道，找不到时写明本方案有哪些通道
ICommChannel* CommPool::lookup(const QString& strName, QString* pErr) {
    ICommChannel* p = m_index.value(strName, nullptr);            // 20261031 ZJH 查索引
    if (p) return p;  // 20261031 ZJH 找到了
    if (pErr) *pErr = lookupErrorText(strName, channelNames());   // 20260927 ZJH ③ P2：与试跑校验件同一句
    return nullptr;   // 20261031 ZJH 找不到
}

// 20261031 ZJH 按通道名读字：找不到写 pErr，找到交给通道
bool CommPool::readWords(const QString& strChannel, int nAddress, int nCount, QVector<quint16>* pOut, QString* pErr) {
    ICommChannel* p = lookup(strChannel, pErr);  // 20261031 ZJH 按名字找通道
    return p && p->readWords(nAddress, nCount, pOut, pErr);  // 20261031 ZJH 找到才读，结果以通道的为准
}

// 20261031 ZJH 按通道名写字：找不到写 pErr，找到交给通道
bool CommPool::writeWords(const QString& strChannel, int nAddress, const QVector<quint16>& words, QString* pErr) {
    ICommChannel* p = lookup(strChannel, pErr);  // 20261031 ZJH 按名字找通道
    return p && p->writeWords(nAddress, words, pErr);  // 20261031 ZJH 找到才写，结果以通道的为准
}

// 20261101 ZJH P2-4：方案的通道表里有没有这条通道（只查索引，不碰通道；PLC 读 / 写失败之后据此换报错的话）
bool CommPool::hasChannel(const QString& strChannel) {
    return m_index.contains(strChannel);   // 20261101 ZJH 建池时登记过才算有
}

// 20261031 ZJH 按通道名发字节：找不到写 pErr，找到交给通道
bool CommPool::sendBytes(const QString& strChannel, const QByteArray& data, QString* pErr) {
    ICommChannel* p = lookup(strChannel, pErr);  // 20261031 ZJH 按名字找通道
    return p && p->sendBytes(data, pErr);        // 20261031 ZJH 找到才发，结果以通道的为准
}

}   // namespace quartz::comm
