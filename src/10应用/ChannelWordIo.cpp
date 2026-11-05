// 20261102 ZJH 决定 U2 删 BV：通信通道 → 字读写适配器（说明见 ChannelWordIo.h 文件头；原为 AlignAssembler.cpp 里的 BvChannelWordIo）
#include "ChannelWordIo.h"
#include "ICommChannel.h"       // comm::ICommChannel：通道
#include <QCoreApplication>     // QCoreApplication::translate：报错在产生处翻译

namespace quartz::app {

// 20261031 ZJH 04 的失败分类逐值映射成 01 的失败分类
vision::WordIoError ChannelWordIo::toWordIoError(comm::CommErrorKind eKind) {
    switch (eKind) {                                                               // 20261006 ZJH 枚举全覆盖、不写 default（漏值 /w44062 报）
        case comm::CommErrorKind::None:     return vision::WordIoError::None;      // 20261006 ZJH 成功
        case comm::CommErrorKind::LinkDown: return vision::WordIoError::LinkDown;  // 20261006 ZJH 链路不通
        case comm::CommErrorKind::Timeout:  return vision::WordIoError::Timeout;   // 20261006 ZJH 应答超时
        case comm::CommErrorKind::PlcNak:   return vision::WordIoError::PlcNak;    // 20261006 ZJH PLC 拒绝
        case comm::CommErrorKind::Encode:   return vision::WordIoError::Encode;    // 20261006 ZJH 编码失败
        case comm::CommErrorKind::Decode:   return vision::WordIoError::Decode;    // 20261006 ZJH 解码失败
    }
    return vision::WordIoError::LinkDown;   // 20261006 ZJH 兜底（上面已全覆盖）
}

// 20261031 ZJH 通道单帧能读写的字数上限，没绑通道为 0
int ChannelWordIo::maxWords() const {
    comm::ICommChannel* pChannel = m_pChannel.load();          // 20261006 ZJH 当前通道
    return pChannel != nullptr ? pChannel->maxWordsPerRequest() : 0;   // 20261006 ZJH 没绑为 0
}

// 20261031 ZJH 发之前的检查：没绑通道按链路不通，字数越界按编码失败，通过才交回通道
comm::ICommChannel* ChannelWordIo::precheck(int nCount, vision::WordIoError* pError, QString* pMsg) const {
    comm::ICommChannel* pChannel = m_pChannel.load();   // 20261006 ZJH 当前通道
    // 20261006 ZJH 没绑通道（装配失败、或方案里删了这条通道）：按链路不通
    if (pChannel == nullptr) {
        if (pError != nullptr) *pError = vision::WordIoError::LinkDown;   // 20261006 ZJH 分类
        if (pMsg != nullptr) *pMsg = QCoreApplication::translate("quartz::app::ChannelWordIo", "PLC 通道「%1」没有装配").arg(m_strChannel);   // 20261006 ZJH 原文
        return nullptr;  // 20261031 ZJH 没绑通道，不能发
    }
    const int nMax = pChannel->maxWordsPerRequest();   // 20261006 ZJH 通道单帧上限（主站 = 协议上限，从站 = 映像字数）
    // 20261006 ZJH 字数不在 [1, 上限]：通道不自动拆包，发了也是编码失败——这里不发，原因说清楚（使用方按通道上限自己分包，
    // 走到这里说明配置被绕过了）
    if (nCount <= 0 || (nMax > 0 && nCount > nMax)) {
        if (pError != nullptr) *pError = vision::WordIoError::Encode;   // 20261006 ZJH 分类
        // 20261031 ZJH 写原文：通道单帧上限与这一笔要的字数
        if (pMsg != nullptr) *pMsg = QCoreApplication::translate("quartz::app::ChannelWordIo", "PLC 通道「%1」一次最多 %2 个字，这一笔要 %3 个").arg(m_strChannel).arg(nMax).arg(nCount);
        return nullptr;  // 20261031 ZJH 字数越界，不发
    }
    return pChannel;   // 20261006 ZJH 可以发
}

// 20261031 ZJH 一笔读字，等读应答，绝不重发
bool ChannelWordIo::readWords(int nAddr, int nCount, QVector<quint16>* pOut, vision::WordIoError* pError, QString* pMsg) {
    comm::ICommChannel* pChannel = precheck(nCount, pError, pMsg);   // 20261006 ZJH 检查
    // 20261006 ZJH 不能发
    if (pChannel == nullptr) {
        return false;  // 20261031 ZJH 检查没过，分类与原文已写
    }
    comm::CommErrorKind eKind = comm::CommErrorKind::None;   // 20261006 ZJH 失败分类
    QString strErr;                                          // 20261006 ZJH 失败原文
    // 20261102 ZJH 决定 U2 删 BV：原来走「被拒不补发开链路」的读（readWordsNoLinkOpen）——只有 BV 口径的基恩士方言会补发开链路，
    // 那个方言随删 BV 删了，两种读已无分别，改走通道的普通读
    const bool bOk = pChannel->readWords(nAddr, nCount, pOut, &strErr, &eKind);
    if (pError != nullptr) *pError = bOk ? vision::WordIoError::None : toWordIoError(eKind);   // 20261006 ZJH 分类（成功一律 None）
    if (!bOk && pMsg != nullptr) *pMsg = strErr;                                               // 20261006 ZJH 失败才写原文
    return bOk;   // 20261006 ZJH 结论
}

// 20261031 ZJH 一笔写字，等写应答，绝不重发
bool ChannelWordIo::writeWords(int nAddr, const QVector<quint16>& vecWords, vision::WordIoError* pError, QString* pMsg) {
    comm::ICommChannel* pChannel = precheck(static_cast<int>(vecWords.size()), pError, pMsg);   // 20261006 ZJH 检查（字数）
    // 20261006 ZJH 不能发
    if (pChannel == nullptr) {
        return false;  // 20261031 ZJH 检查没过，分类与原文已写
    }
    comm::CommErrorKind eKind = comm::CommErrorKind::None;   // 20261006 ZJH 失败分类
    QString strErr;                                          // 20261006 ZJH 失败原文
    const bool bOk = pChannel->writeWords(nAddr, vecWords, &strErr, &eKind);   // 20261006 ZJH 一笔写（等写应答，绝不重发）
    if (pError != nullptr) *pError = bOk ? vision::WordIoError::None : toWordIoError(eKind);   // 20261006 ZJH 分类
    if (!bOk && pMsg != nullptr) *pMsg = strErr;                                               // 20261006 ZJH 原文
    return bOk;   // 20261006 ZJH 结论
}

}  // namespace quartz::app
