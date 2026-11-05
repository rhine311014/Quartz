// 20260927 ZJH ③ P2：本地试跑用的「只校验、不发送」通道表（见头文件）
#include "CommDryRun.h"

#include "CommPool.h"        // makeProtocol / slaveOptionsOf / lookupErrorText：与通道池共用
#include "MasterChannel.h"   // 主站的地址拼法与编码失败文案：与通道共用
#include "TextChannel.h"     // 20261012 ZJH Q9a：文本通道「不读写字」的文案：与通道共用
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::comm {

// 20261031 ZJH 按 comm 段逐条建校验件：从站建不启动的真通道，文本通道只记标志，主站造协议对象
void CommDryRun::build(const CommConfig& cfg) {
    m_vecEntries.clear();  // 20261031 ZJH 清掉上一次的通道表
    m_strConfigErr.clear();  // 20261031 ZJH 清掉上一次的配置错
    for (const ChannelConfig& c : cfg.channels) {  // 20261031 ZJH 逐条通道配置
        Entry e;             // 20261031 ZJH 这一条的校验件
        e.cfg = c;           // 20261031 ZJH 按值留一份配置
        if (c.bSlave) {      // 20261031 ZJH 从站
            // 从站：构造一个**不启动**的真通道——只建映像（registerSize 个字），不起线程、不开端口
            e.pSlave = std::make_unique<SlaveChannel>(c.strName, slaveOptionsOf(c));
        } else if (c.strProtocol == QLatin1String("text")) {  // 20261031 ZJH 文本通道
            e.bText = true;   // 20261012 ZJH Q9a：文本通道没有协议对象（读写字恒拒、发字节原样）
        } else {              // 20261031 ZJH 主站：造协议对象
            e.pProtocol = makeProtocol(c);   // 与通道池同一张映射表
            if (!e.pProtocol) {              // 20261031 ZJH 造不出协议
                // 两张表没对齐（CommConfig 认的协议名 makeProtocol 造不出来）：与装配期同一句
                m_strConfigErr = QCoreApplication::translate("CommDryRun", "通道 %1：协议「%2」无法实例化").arg(c.strName, c.strProtocol);
                m_vecEntries.clear();        // 20261031 ZJH 整张表作废
                return;                      // 20261031 ZJH 后面的不再建
            }
        }
        m_vecEntries.push_back(std::move(e));  // 20261031 ZJH 收进通道表
    }
}

// 20261031 ZJH 记下 comm 段的解析错，并清空通道表
void CommDryRun::setConfigError(const QString& strErr) {
    m_vecEntries.clear();      // 20261031 ZJH 通道表作废
    m_strConfigErr = strErr;   // 之后每个调用都报它
}

// 20261031 ZJH 按名字找校验件（只读版），没有返回空
const CommDryRun::Entry* CommDryRun::find(const QString& strChannel) const {
    for (const Entry& e : m_vecEntries) {             // 20261031 ZJH 按配置先后逐条比名字
        if (e.cfg.strName == strChannel) return &e;   // 通道数是个位数，线性找足够
    }
    return nullptr;  // 20261031 ZJH 没有这条通道
}

// 20261031 ZJH 按名字找校验件（可写版），没有返回空
CommDryRun::Entry* CommDryRun::find(const QString& strChannel) {
    for (Entry& e : m_vecEntries) {  // 20261031 ZJH 按配置先后逐条比名字
        if (e.cfg.strName == strChannel) return &e;  // 20261031 ZJH 名字相同就是它
    }
    return nullptr;                  // 20261031 ZJH 没有这条通道
}

// 20261031 ZJH 全部通道名，按配置先后
QStringList CommDryRun::channelNames() const {
    QStringList lst;   // 按配置先后（与 CommPool::channelNames 同序）
    for (const Entry& e : m_vecEntries) lst << e.cfg.strName;  // 20261031 ZJH 逐条取名
    return lst;        // 20261031 ZJH 返回名字表
}

// 20261031 ZJH 通道在不在：comm 段有误或查不到都返回假并写产线原文
bool CommDryRun::hasChannel(const QString& strChannel, QString* pErr) const {
    if (!m_strConfigErr.isEmpty()) {   // comm 段本身有误：产线装配期就会失败，试跑也不装作能发
        // 20261031 ZJH 报 comm 段有误，带上解析时的原因
        if (pErr) *pErr = QCoreApplication::translate("CommDryRun", "方案 comm 段有误：%1").arg(m_strConfigErr);
        return false;                  // 20261031 ZJH comm 段有误，一律不在
    }
    if (find(strChannel)) return true;  // 20261031 ZJH 找到了
    if (pErr) *pErr = lookupErrorText(strChannel, channelNames());   // 与 CommPool::lookup 同一句（空表时说「没有定义任何通道」）
    return false;                       // 20261031 ZJH 查不到
}

// 20261031 ZJH 试跑能不能真发：只有主动去连的主站可以，其余返回假并写原因
bool CommDryRun::liveCapable(const QString& strChannel, QString* pWhyNot) const {
    const Entry* p = find(strChannel);  // 20261031 ZJH 按名字找校验件
    if (!p) return false;   // 调用方先问过 hasChannel；防御
    if (p->cfg.bSlave) {    // 20261031 ZJH 从站
        // 20261031 ZJH 报从站不开监听
        if (pWhyNot) *pWhyNot = QCoreApplication::translate("CommDryRun", "从站通道：试跑不开监听（PLC 读写的是产线进程里的映像）");
        return false;       // 20261031 ZJH 不能真发
    }
    if (p->bText) {         // 20261031 ZJH 文本通道
        // 20261012 ZJH Q9a：文本通道的对端是机械手——试跑往它发一行可能让它动，一律只预览
        if (pWhyNot) *pWhyNot = QCoreApplication::translate("CommDryRun", "文本通道（机械手）：试跑不连、不真发");
        return false;       // 20261031 ZJH 不能真发
    }
    if (p->cfg.strTransport == QLatin1String("tcpServer")) {  // 20261031 ZJH 监听型主站
        // 20261031 ZJH 报监听型主站不开监听
        if (pWhyNot) *pWhyNot = QCoreApplication::translate("CommDryRun", "监听型主站通道：试跑不开监听（会与产线抢端口）");
        return false;  // 20261031 ZJH 不能真发
    }
    // 20261005 ZJH BV 复刻 P1-2：udp 也是我方主动发往 PLC 的形态（与 tcpClient 同），试跑另开一个本地端口发即可，不抢产线的
    return true;   // tcpClient / serial / udp 主站：试跑自有池可以另开一条连接
}

// 20261031 ZJH 校验一次写：从站走映像真写，文本通道恒拒，主站按协议编一次报文
bool CommDryRun::checkWrite(const QString& strChannel, int nAddress, const QVector<quint16>& words, QString* pErr) {
    Entry* p = find(strChannel);                   // 20261031 ZJH 按名字找校验件
    if (!p) return hasChannel(strChannel, pErr);   // 查不到：回填同一句原文，返回假
    if (p->pSlave) return p->pSlave->writeWords(nAddress, words, pErr);   // 从站：产线那几行（空表直接成功、越界拒绝）
    if (p->bText) {   // 20261012 ZJH Q9a：文本通道不读写字（与通道同一句）
        if (pErr) *pErr = TextChannel::wordsRefusedText(p->cfg.strName);  // 20261031 ZJH 文本通道不读写字，与通道同一句
        return false;                   // 20261031 ZJH 拒绝
    }
    if (words.isEmpty()) return true;   // 主站：写零个字直接成功（MasterChannel::writeWords 同）
    const QString strAddr = MasterChannel::deviceAddress(p->cfg.strAddrPrefix, nAddress);  // 20261031 ZJH 按前缀拼出协议认的地址串，与主站通道同一拼法
    if (p->pProtocol->encodeWriteWords(strAddr, words).isEmpty()) {   // 编不出报文（字数超协议上限、地址解析不了）
        // 20261031 ZJH 报编码失败，与主站通道同一句
        if (pErr) *pErr = MasterChannel::writeEncodeError(p->pProtocol->name(), strAddr, static_cast<int>(words.size()));
        return false;  // 20261031 ZJH 编不出报文
    }
    return true;       // 20261031 ZJH 校验通过
}

// 20261031 ZJH 校验一次发字节：从站恒失败，空载荷直接成功，文本通道原样，主站按协议套壳
bool CommDryRun::checkSend(const QString& strChannel, const QByteArray& data, QByteArray* pWire, QString* pErr) {
    if (pWire) pWire->clear();                     // 20261031 ZJH 先清空回填的上线字节
    Entry* p = find(strChannel);                   // 20261031 ZJH 按名字找校验件
    if (!p) return hasChannel(strChannel, pErr);   // 查不到：回填同一句原文，返回假
    if (p->pSlave) return p->pSlave->sendBytes(data, pErr);   // 从站：恒失败，文案来自通道本身
    if (data.isEmpty()) return true;   // 主站空载荷：直接成功、一个字节都不发（MasterChannel::sendBytes 同）
    if (p->bText) {   // 20261012 ZJH Q9a：文本通道原样发（不加结束符，同 TextChannel::sendBytes）
        if (pWire) *pWire = data;      // 20261031 ZJH 上线字节就是原样载荷
        return true;                   // 20261031 ZJH 校验通过
    }
    if (pWire) *pWire = p->pProtocol->wrapPayload(data);   // 套壳后的上线字节（ASCII 模板加起止符与校验，其余协议恒等）
    return true;                       // 20261031 ZJH 校验通过
}

// 20261031 ZJH 校验一次读：从站走映像越界检查，文本通道恒拒，主站校验字数并按协议编一次请求
bool CommDryRun::checkRead(const QString& strChannel, int nAddress, int nCount, QString* pErr) {
    Entry* p = find(strChannel);                   // 20261031 ZJH 按名字找校验件
    if (!p) return hasChannel(strChannel, pErr);   // 查不到：回填同一句原文，返回假
    if (p->pSlave) {               // 20261031 ZJH 从站
        QVector<quint16> vecTmp;   // 从站：读试跑映像只为走越界检查，数据不用
        return p->pSlave->readWords(nAddress, nCount, &vecTmp, pErr);  // 20261031 ZJH 越界时失败并写原文
    }
    if (p->bText) {   // 20261012 ZJH Q9a：文本通道不读写字（与通道同一句）
        if (pErr) *pErr = TextChannel::wordsRefusedText(p->cfg.strName);  // 20261031 ZJH 文本通道不读写字，与通道同一句
        return false;    // 20261031 ZJH 拒绝
    }
    if (nCount <= 0) {   // 主站：数量不为正（MasterChannel::readWords 同一句）
        if (pErr) *pErr = MasterChannel::readCountError(nCount);  // 20261031 ZJH 报数量不为正，与主站通道同一句
        return false;    // 20261031 ZJH 数量不对
    }
    const QString strAddr = MasterChannel::deviceAddress(p->cfg.strAddrPrefix, nAddress);  // 20261031 ZJH 按前缀拼出协议认的地址串，与主站通道同一拼法
    if (p->pProtocol->encodeReadWords(strAddr, nCount).isEmpty()) {   // 编不出读请求（字数超协议上限等）
        // 20261031 ZJH 报编码失败，与主站通道同一句
        if (pErr) *pErr = MasterChannel::readEncodeError(p->pProtocol->name(), strAddr, nCount);
        return false;  // 20261031 ZJH 编不出请求
    }
    return true;       // 20261031 ZJH 校验通过
}

}   // namespace quartz::comm
