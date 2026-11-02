#pragma once
// ============================================================================
// 20261102 ZJH 决定 U2 删 BV（用户决定 D3：类名去掉「Bv」）：通信通道 → 字读写适配器，从已删除的 AlignAssembler.h 原样搬出，
// 原名 BvChannelWordIo。装配工位（PLC 运动输出、PLC 命令字）与产线控制服务都经它读写 PLC 寄存器。
// 它实现内核的字读写接口 align::IBvWordIo（01 不许包含 04 的头，这一跳只能在组合根做）；接口改名留给 P3。
// ============================================================================
#include "CommErrorKind.h"   // comm::CommErrorKind：04 的失败分类（组合根两边都看得见）
#include "IBvWordIo.h"       // align::IBvWordIo：内核访问 PLC 的字读写接口
#include <QString>           // 通道名与报错
#include <QVector>           // 字串
#include <atomic>            // 适配器的通道指针

namespace quartz::comm {
class ICommChannel;   // 20261006 ZJH 前置声明：适配器只存指针
}

namespace quartz::app {

// ----------------------------------------------------------------------------
// 20261006 ZJH IBvWordIo 的生产适配器：内核的字读写语义（模块 01，不许包含 04 的头）→ 方案 comm 段里的一条 04 通道。
// 失败分类逐值映射（CommErrorKind ↔ BvIoError，上层只按分类处置、绝不解析文案）；读写字数超过通道单帧上限时不发、记 Encode；
// 心跳的 ReOpenComm 转给通道（只投递不等）。通道对象每次装配都会换：用它的装配器在停着时重新绑定。
// 线程：读写只在使用方的工作线程上调（通道本身线程安全，几处共用一条通道也行）；bind 只在控制线程、使用方停着时调。
// ----------------------------------------------------------------------------
class ChannelWordIo final : public align::IBvWordIo {
public:
    explicit ChannelWordIo(const QString& strChannel) : m_strChannel(strChannel) {}   // 20261006 ZJH 记下通道名（报错点名用）
    // 20261006 ZJH 绑到这一次装配建出来的通道（空指针 = 解绑：之后每一笔都按链路不通失败）
    void bind(comm::ICommChannel* pChannel) { m_pChannel.store(pChannel); }
    comm::ICommChannel* channel() const { return m_pChannel.load(); }   // 20261006 ZJH 当前绑的通道
    const QString& channelName() const { return m_strChannel; }         // 20261006 ZJH 通道名
    int maxWords() const;                                                // 20261006 ZJH 通道单帧字数上限（没绑为 0）

    // ---- align::IBvWordIo ----
    bool readWords(int nAddr, int nCount, QVector<quint16>* pOut, align::BvIoError* pError, QString* pMsg) override;  // 20261031 ZJH 普通读字，PLC 拒绝时不补发开链路
    bool writeWords(int nAddr, const QVector<quint16>& vecWords, align::BvIoError* pError, QString* pMsg) override;  // 20261031 ZJH 把一串字写到 PLC 起始地址，失败按分类回报
    bool readWordsOpenLinkOnReject(int nAddr, int nCount, QVector<quint16>* pOut, align::BvIoError* pError, QString* pMsg) override;  // 20261031 ZJH 读字，PLC 拒绝时让通道按协议补发开链路，本笔仍算失败
    void reopenIfFaulted() override;  // 20261031 ZJH 心跳发现上一笔超时后一直没恢复时，让通道重开（只投递不等）

    static align::BvIoError toBvError(comm::CommErrorKind eKind);   // 20261006 ZJH 04 的失败分类 → 01 的失败分类（逐值同名）

private:
    // 20261006 ZJH 发之前的检查：没绑通道 → LinkDown；字数不在 [1, 上限] → Encode（不发）。通过返回通道指针，不通过返回空并写分类与原文
    comm::ICommChannel* precheck(int nCount, align::BvIoError* pError, QString* pMsg) const;

    QString m_strChannel;                                  // 20261006 ZJH 通道名
    std::atomic<comm::ICommChannel*> m_pChannel{nullptr};  // 20261006 ZJH 借用的通道（归 SolutionAssembler 的通道池，或产线控制服务自建的池）
};

}  // namespace quartz::app
