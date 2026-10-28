#pragma once
// 20260914 ZJH 跨线协调（架构线 → 界面线，docs/跨线协调-主从上屏.md）：主从状态那一条。
// 一台从机一个 chip（四档配色）、漏件计数（非 0 才出现）、件号错位横幅 + 「复位对齐」按钮。
//
// 分层与全项目一致：**四档显示成什么字/什么色**在 LinkStatusText（纯函数，有用例），本类只负责摆与刷。
// 主从没配时整条隐藏（isActive 为假的机器上它一个像素都不该占）。
//
// **件号错位横幅是本条上最要紧的东西**，做成红底、比其余 chip 高一档的醒目程度：
// 用户 09-14 裁定「发现数据可能有错时默认停线 + 要求人工复位」，而件号错位是最安静的一种错数据——
// 每条记录看着都正常、汇总照样"凑齐"，只是凑的是别的件的数据。架构线**故意不自动重连对齐**
// （自动修会把故障悄悄抹平），所以这颗按钮不是可选项：不点它，失准状态永远清不掉。
#include "LinkSession.h"
#include "PartAggregator.h"   // 20260914 ZJH 全线判定（setLineVerdict 的参数类型）

#include <QHash>
#include <QSet>
#include <QString>
#include <QWidget>

class QHBoxLayout;
class QLabel;
class QPushButton;
class QTimer;

namespace quartz::ui {

class InlineBanner;   // 20261028 ZJH P3-e：件号错位横幅换成统一的行内横幅（ThemedWidgets.h）

class LinkStatusStrip : public QWidget {
    Q_OBJECT
public:
    explicit LinkStatusStrip(QWidget* pParent = nullptr);

    // 20260914 ZJH 主从有没有配。没配就整条隐藏——它不该在单机上占任何地方
    void setActive(bool bActive);

    // 20260914 ZJH 某条链路的档位变了（LinkBridge::linkStateChanged 的槽）。第一次见到的链路名自动建 chip
    void setLinkState(const QString& strLink, link::SessionState state);
    // 20261018 ZJH Q13f-T5（设计 R9）：某条链路那头从机的产线状态（LinkBridge::slaveLineChanged 的槽）。在线时接在链路状态后面显示，
    // 出错 / 停机字变红、tooltip 带原因；第一次见到的链路名同样自动建 chip
    void setSlaveLine(const QString& strLink, bool bKnown, int nBits, const QString& strError);
    // 20260914 ZJH 某工位件号错位（bAligned=false）或复位恢复（true）。横幅与按钮按"还有没有错位的工位"刷
    void setPartAligned(const QString& strStation, bool bAligned, const QString& strWhy);
    // 20260914 ZJH 漏件累计。0 不占地方；非 0 是累计值不会自己降回去
    void setMissed(quint64 nMissed);

    // 20260914 ZJH 全线判定（架构线文档 §3 Q2）。一个 chip 显示最近一件，tooltip 里是这一件的明细；
    // 最近 N 件的列表本轮先不做（横栏放不下），明细先靠 tooltip 兜住
    void setLineVerdict(const link::PartVerdict& verdict);

    bool anyMisaligned() const { return !m_setMisaligned.isEmpty(); }

signals:
    // 20260914 ZJH 用户点了「复位对齐」。本类不认识 LinkAssembler，只喊一声；调用方去调 realignParts()
    void realignClicked();

private:
    void applyTheme();   // 所有 chip 重上一遍色（Theme::changed 的槽 + 每次状态变化后）
    QLabel* chipFor(const QString& strLink);   // 20261018 ZJH Q13f-T5：这条链路的 chip（没有就建；setLinkState 原来那段挪进来）
    void refreshBanner();

    QHBoxLayout*                               m_pLinksLayout = nullptr;
    QHash<QString, QLabel*>                    m_mapLinkChips;   // 链路名 → chip
    QHash<QString, link::SessionState>         m_mapLinkStates;
    // 20261018 ZJH Q13f-T5：链路名 → 那头从机的产线状态（知不知道、状态位、出错原因）
    struct SlaveLineView {
        bool    bKnown = false;   // 20261018 ZJH 知道没有
        quint16 nBits = 0;        // 20261018 ZJH 状态位
        QString strError;         // 20261018 ZJH 出错原因
    };
    QHash<QString, SlaveLineView>              m_mapSlaveLines;  // 20261019 ZJH 链路名 → 那头从机的产线状态（主线程）
    QLabel*                                    m_pMissedChip = nullptr;
    QLabel*                                    m_pVerdictChip = nullptr;   // 全线判定：最近一件
    bool                                       m_bVerdictOk = true;        // applyTheme 按它上色
    InlineBanner*                              m_pBanner = nullptr;      // 件号错位横幅（20261028 ZJH P3-e：红底白字 QLabel → 出错级行内横幅）
    QPushButton*                               m_pBtnRealign = nullptr;
    QSet<QString>                              m_setMisaligned;          // 当前错位的工位
    QHash<QString, QString>                    m_mapWhy;                 // 工位 → 原因（横幅显示最近那条）
    QTimer*                                    m_pBlinkTimer = nullptr;  // Connecting 闪
    bool                                       m_bBlinkOn = true;
};

}
