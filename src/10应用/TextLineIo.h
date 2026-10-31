#pragma once
// ----------------------------------------------------------------------------
// 20261012 ZJH Q9a-T3 IAsmLineIo 的生产适配器（设计 docs/superpowers/specs/2026-10-12-quartz-q9a-robot-stage-design.md §1.4）：
// 01 装配（不许包含 04 的头）的「一行一问一答」→ 方案 comm 段里的一条 04 文本通道。同 BvChannelWordIo 的做法：
// 通道对象归 SolutionAssembler 的通道池，每次装配都会换，build 时绑定；没绑（解绑）时每一笔都按「没接上」失败、不发。
// 线程：request / takeLine 在工位线程（运动输出）或机器人请求监听线程上调（通道本身线程安全）；bind 只在控制线程、引擎停着时调
// ----------------------------------------------------------------------------
#include "AsmLineIo.h"
#include "TextChannel.h"

#include <QString>
#include <atomic>

namespace quartz::app {

// 20261031 ZJH 「IAsmLineIo」的生产实现：一行一问一答走方案 comm 段里的一条文本通道
class TextLineIo final : public assembly::IAsmLineIo {
public:
    explicit TextLineIo(const QString& strChannel) : m_strChannel(strChannel) {}   // 20261012 ZJH 记下通道名（报错点名用）
    void bind(comm::TextChannel* pChannel) { m_pChannel.store(pChannel); }        // 20261012 ZJH 绑到这一次装配建出来的通道（空 = 解绑）
    comm::TextChannel* channel() const { return m_pChannel.load(); }               // 20261012 ZJH 当前绑的通道
    const QString& channelName() const { return m_strChannel; }                    // 20261012 ZJH 通道名

    // ---- assembly::IAsmLineIo ----
    bool request(const QByteArray& line, QByteArray* pReply, int nTimeoutMs, bool* pbTimeout, QString* pErr) override;
    bool sendLine(const QByteArray& line, QString* pErr) override;  // 20261031 ZJH 只发一行不等回，没绑通道时按没接上失败
    bool takeLine(QByteArray* pLine, int nWaitMs) override;         // 20261031 ZJH 取一行对端主动发来的，最多等 nWaitMs 毫秒
    bool linkUp() const override;  // 20261031 ZJH 绑了通道且处于已连接才为真

private:
    QString unboundText() const;   // 20261012 ZJH 「文本通道 X 没接上」

    QString m_strChannel;                                 // 20261012 ZJH 通道名
    std::atomic<comm::TextChannel*> m_pChannel{nullptr};  // 20261012 ZJH 借用的通道（归 SolutionAssembler 的通道池）
};

}   // namespace quartz::app
