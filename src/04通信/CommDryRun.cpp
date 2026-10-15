// 20260927 ZJH ③ P2：本地试跑用的「只校验、不发送」通道表（见头文件）
#include "CommDryRun.h"

#include "CommPool.h"        // makeProtocol / slaveOptionsOf / lookupErrorText：与通道池共用
#include "MasterChannel.h"   // 主站的地址拼法与编码失败文案：与通道共用
#include "TextChannel.h"     // 20261012 ZJH Q9a：文本通道「不读写字」的文案：与通道共用
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::comm {

void CommDryRun::build(const CommConfig& cfg) {
    m_vecEntries.clear();
    m_strConfigErr.clear();
    for (const ChannelConfig& c : cfg.channels) {
        Entry e;
        e.cfg = c;
        if (c.bSlave) {
            // 从站：构造一个**不启动**的真通道——只建映像（registerSize 个字），不起线程、不开端口
            e.pSlave = std::make_unique<SlaveChannel>(c.strName, slaveOptionsOf(c));
        } else if (c.strProtocol == QLatin1String("text")) {
            e.bText = true;   // 20261012 ZJH Q9a：文本通道没有协议对象（读写字恒拒、发字节原样）
        } else {
            e.pProtocol = makeProtocol(c);   // 与通道池同一张映射表
            if (!e.pProtocol) {
                // 两张表没对齐（CommConfig 认的协议名 makeProtocol 造不出来）：与装配期同一句
                m_strConfigErr = QCoreApplication::translate("CommDryRun", "通道 %1：协议「%2」无法实例化").arg(c.strName, c.strProtocol);
                m_vecEntries.clear();
                return;
            }
        }
        m_vecEntries.push_back(std::move(e));
    }
}

void CommDryRun::setConfigError(const QString& strErr) {
    m_vecEntries.clear();
    m_strConfigErr = strErr;   // 之后每个调用都报它
}

const CommDryRun::Entry* CommDryRun::find(const QString& strChannel) const {
    for (const Entry& e : m_vecEntries) {
        if (e.cfg.strName == strChannel) return &e;   // 通道数是个位数，线性找足够
    }
    return nullptr;
}

CommDryRun::Entry* CommDryRun::find(const QString& strChannel) {
    for (Entry& e : m_vecEntries) {
        if (e.cfg.strName == strChannel) return &e;
    }
    return nullptr;
}

QStringList CommDryRun::channelNames() const {
    QStringList lst;   // 按配置先后（与 CommPool::channelNames 同序）
    for (const Entry& e : m_vecEntries) lst << e.cfg.strName;
    return lst;
}

bool CommDryRun::hasChannel(const QString& strChannel, QString* pErr) const {
    if (!m_strConfigErr.isEmpty()) {   // comm 段本身有误：产线装配期就会失败，试跑也不装作能发
        if (pErr) *pErr = QCoreApplication::translate("CommDryRun", "方案 comm 段有误：%1").arg(m_strConfigErr);
        return false;
    }
    if (find(strChannel)) return true;
    if (pErr) *pErr = lookupErrorText(strChannel, channelNames());   // 与 CommPool::lookup 同一句（空表时说「没有定义任何通道」）
    return false;
}

bool CommDryRun::liveCapable(const QString& strChannel, QString* pWhyNot) const {
    const Entry* p = find(strChannel);
    if (!p) return false;   // 调用方先问过 hasChannel；防御
    if (p->cfg.bSlave) {
        if (pWhyNot) *pWhyNot = QCoreApplication::translate("CommDryRun", "从站通道：试跑不开监听（PLC 读写的是产线进程里的映像）");
        return false;
    }
    if (p->bText) {
        // 20261012 ZJH Q9a：文本通道的对端是机械手——试跑往它发一行可能让它动，一律只预览
        if (pWhyNot) *pWhyNot = QCoreApplication::translate("CommDryRun", "文本通道（机械手）：试跑不连、不真发");
        return false;
    }
    if (p->cfg.strTransport == QLatin1String("tcpServer")) {
        if (pWhyNot) *pWhyNot = QCoreApplication::translate("CommDryRun", "监听型主站通道：试跑不开监听（会与产线抢端口）");
        return false;
    }
    // 20261005 ZJH BV 复刻 P1-2：udp 也是我方主动发往 PLC 的形态（与 tcpClient 同），试跑另开一个本地端口发即可，不抢产线的
    return true;   // tcpClient / serial / udp 主站：试跑自有池可以另开一条连接
}

bool CommDryRun::checkWrite(const QString& strChannel, int nAddress, const QVector<quint16>& words, QString* pErr) {
    Entry* p = find(strChannel);
    if (!p) return hasChannel(strChannel, pErr);   // 查不到：回填同一句原文，返回假
    if (p->pSlave) return p->pSlave->writeWords(nAddress, words, pErr);   // 从站：产线那几行（空表直接成功、越界拒绝）
    if (p->bText) {   // 20261012 ZJH Q9a：文本通道不读写字（与通道同一句）
        if (pErr) *pErr = TextChannel::wordsRefusedText(p->cfg.strName);
        return false;
    }
    if (words.isEmpty()) return true;   // 主站：写零个字直接成功（MasterChannel::writeWords 同）
    const QString strAddr = MasterChannel::deviceAddress(p->cfg.strAddrPrefix, nAddress);
    if (p->pProtocol->encodeWriteWords(strAddr, words).isEmpty()) {   // 编不出报文（字数超协议上限、地址解析不了）
        if (pErr) *pErr = MasterChannel::writeEncodeError(p->pProtocol->name(), strAddr, static_cast<int>(words.size()));
        return false;
    }
    return true;
}

bool CommDryRun::checkSend(const QString& strChannel, const QByteArray& data, QByteArray* pWire, QString* pErr) {
    if (pWire) pWire->clear();
    Entry* p = find(strChannel);
    if (!p) return hasChannel(strChannel, pErr);   // 查不到：回填同一句原文，返回假
    if (p->pSlave) return p->pSlave->sendBytes(data, pErr);   // 从站：恒失败，文案来自通道本身
    if (data.isEmpty()) return true;   // 主站空载荷：直接成功、一个字节都不发（MasterChannel::sendBytes 同）
    if (p->bText) {   // 20261012 ZJH Q9a：文本通道原样发（不加结束符，同 TextChannel::sendBytes）
        if (pWire) *pWire = data;
        return true;
    }
    if (pWire) *pWire = p->pProtocol->wrapPayload(data);   // 套壳后的上线字节（ASCII 模板加起止符与校验，其余协议恒等）
    return true;
}

bool CommDryRun::checkRead(const QString& strChannel, int nAddress, int nCount, QString* pErr) {
    Entry* p = find(strChannel);
    if (!p) return hasChannel(strChannel, pErr);   // 查不到：回填同一句原文，返回假
    if (p->pSlave) {
        QVector<quint16> vecTmp;   // 从站：读试跑映像只为走越界检查，数据不用
        return p->pSlave->readWords(nAddress, nCount, &vecTmp, pErr);
    }
    if (p->bText) {   // 20261012 ZJH Q9a：文本通道不读写字（与通道同一句）
        if (pErr) *pErr = TextChannel::wordsRefusedText(p->cfg.strName);
        return false;
    }
    if (nCount <= 0) {   // 主站：数量不为正（MasterChannel::readWords 同一句）
        if (pErr) *pErr = MasterChannel::readCountError(nCount);
        return false;
    }
    const QString strAddr = MasterChannel::deviceAddress(p->cfg.strAddrPrefix, nAddress);
    if (p->pProtocol->encodeReadWords(strAddr, nCount).isEmpty()) {   // 编不出读请求（字数超协议上限等）
        if (pErr) *pErr = MasterChannel::readEncodeError(p->pProtocol->name(), strAddr, nCount);
        return false;
    }
    return true;
}

}   // namespace quartz::comm
