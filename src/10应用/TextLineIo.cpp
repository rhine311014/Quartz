// 20261012 ZJH Q9a-T3 IAsmLineIo 的生产适配器（见 TextLineIo.h）
#include "TextLineIo.h"

#include <QCoreApplication>   // QCoreApplication::translate：原因文字

namespace quartz::app {

QString TextLineIo::unboundText() const {
    return QCoreApplication::translate("quartz::app::TextLineIo", "文本通道「%1」没接上（方案里没有这条通道，或装配没成）").arg(m_strChannel);
}

bool TextLineIo::request(const QByteArray& line, QByteArray* pReply, int nTimeoutMs, bool* pbTimeout, QString* pErr) {
    if (pbTimeout) *pbTimeout = false;
    comm::TextChannel* pCh = m_pChannel.load();   // 20261012 ZJH 当前绑的通道
    if (!pCh) {
        if (pErr) *pErr = unboundText();   // 20261012 ZJH 没绑：说没接上
        return false;   // 20261012 ZJH 没绑：不发
    }
    return pCh->request(line, pReply, nTimeoutMs, pErr, pbTimeout);   // 20261012 ZJH 丢旧 → 发 → 等下一行（不重发）
}

bool TextLineIo::sendLine(const QByteArray& line, QString* pErr) {
    comm::TextChannel* pCh = m_pChannel.load();   // 20261012 ZJH 当前绑的通道
    if (!pCh) {
        if (pErr) *pErr = unboundText();   // 20261012 ZJH 没绑：说没接上
        return false;                      // 20261012 ZJH 不发
    }
    return pCh->sendLine(line, pErr);      // 20261012 ZJH 发一行（通道加结束符）
}

bool TextLineIo::takeLine(QByteArray* pLine, int nWaitMs) {
    comm::TextChannel* pCh = m_pChannel.load();
    return pCh && pCh->takeLine(pLine, nWaitMs);   // 20261012 ZJH 没绑：没有行
}

bool TextLineIo::linkUp() const {
    comm::TextChannel* pCh = m_pChannel.load();
    return pCh && pCh->state() == comm::LinkState::Connected;   // 20261012 ZJH 连着才算
}

}   // namespace quartz::app
