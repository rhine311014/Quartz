// 20261012 ZJH Q9a-T3 IAsmLineIo 的生产适配器（见 TextLineIo.h）
#include "TextLineIo.h"

#include <QCoreApplication>   // QCoreApplication::translate：原因文字

namespace quartz::app {

// 20261031 ZJH 没绑通道时给调用方的原因文字
QString TextLineIo::unboundText() const {
    // 20261031 ZJH 按界面语言翻译并点名通道
    return QCoreApplication::translate("quartz::app::TextLineIo", "文本通道「%1」没接上（方案里没有这条通道，或装配没成）").arg(m_strChannel);
}

// 20261031 ZJH 一问一答：发一行后等对端回的下一行
bool TextLineIo::request(const QByteArray& line, QByteArray* pReply, int nTimeoutMs, bool* pbTimeout, QString* pErr) {
    if (pbTimeout) *pbTimeout = false;            // 20261031 ZJH 先清超时标志，只有真等超时才由通道置真
    comm::TextChannel* pCh = m_pChannel.load();   // 20261012 ZJH 当前绑的通道
    if (!pCh) {         // 20261031 ZJH 没绑通道（方案里没有或装配没成）
        if (pErr) *pErr = unboundText();   // 20261012 ZJH 没绑：说没接上
        return false;   // 20261012 ZJH 没绑：不发
    }
    return pCh->request(line, pReply, nTimeoutMs, pErr, pbTimeout);   // 20261012 ZJH 丢旧 → 发 → 等下一行（不重发）
}

// 20261031 ZJH 只发一行，不等回复
bool TextLineIo::sendLine(const QByteArray& line, QString* pErr) {
    comm::TextChannel* pCh = m_pChannel.load();   // 20261012 ZJH 当前绑的通道
    if (!pCh) {  // 20261031 ZJH 没绑通道
        if (pErr) *pErr = unboundText();   // 20261012 ZJH 没绑：说没接上
        return false;                      // 20261012 ZJH 不发
    }
    return pCh->sendLine(line, pErr);      // 20261012 ZJH 发一行（通道加结束符）
}

// 20261031 ZJH 取对端主动发来的一行
bool TextLineIo::takeLine(QByteArray* pLine, int nWaitMs) {
    comm::TextChannel* pCh = m_pChannel.load();    // 20261031 ZJH 当前绑的通道
    return pCh && pCh->takeLine(pLine, nWaitMs);   // 20261012 ZJH 没绑：没有行
}

// 20261031 ZJH 链路通不通：绑了通道且已连上
bool TextLineIo::linkUp() const {
    comm::TextChannel* pCh = m_pChannel.load();                 // 20261031 ZJH 当前绑的通道
    return pCh && pCh->state() == comm::LinkState::Connected;   // 20261012 ZJH 连着才算
}

}   // namespace quartz::app
