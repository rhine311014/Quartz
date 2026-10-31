#pragma once
// ============================================================================
// 20261007 ZJH BetterVision 对位复刻 P2-5b：运行画面「就地手动选点」的顶部提示条（部件；逻辑在 AlignManualPickQueue，运行画面驱动它）。
//
// 一行：标题（「手动选点 · WS0 位置 1 目标（品种 2）」）· 说明（在哪一格点 / 已点的坐标 / 底图不是失败那一帧的提醒）· 倒计时 · 排队数 ·「确认」「放弃」。
// 没点之前「确认」是灰的（BV 对话框没选点不能确定）；倒计时只显示，到期由运行画面按队列出队（不靠本部件）。
// 文字一律 ElidedChip（运行时文字长度不可控：全屏窗口会被撑出屏幕，memory qt-fullscreen-window-outgrows-screen）。
// ============================================================================
#include "AlignHooks.h"   // AlignManualPickPrompt

#include <QFrame>    // 提示条底板
#include <QPointF>   // 已点的坐标

class QPushButton;   // 20261031 ZJH 前向声明：确认与放弃两个按钮

namespace quartz::ui {

class ElidedChip;  // 20261031 ZJH 前向声明：会让路的文字标签

// 20261031 ZJH 就地手动选点的顶部提示条：只管摆与转发按钮
class ManualPickBar : public QFrame {
    Q_OBJECT
public:
    explicit ManualPickBar(QWidget* pParent = nullptr);  // 20261031 ZJH 构造：摆好一行部件，缺省藏起

    // 20261007 ZJH 摆上一次请求：标题、在哪一格点（strWhere）、后面还排着几个（nQueued）；清掉已点状态
    void showPrompt(const AlignManualPickPrompt& prompt, const QString& strWhere, int nQueued);
    void setRemaining(int nRemainMs);                 // 20261007 ZJH 倒计时（毫秒）
    void setQueued(int nQueued);                      // 20261007 ZJH 后面还排着几个（0 = 不显示）
    // 20261007 ZJH 点过没有与点在哪（原图列、行）。「确认」亮 = 点过且 bCanConfirm（P2-5b 评审 M1：画面不是定位失败那一帧时灰着）
    void setPicked(bool bPicked, const QPointF& pt, bool bCanConfirm = true);
    void setNote(const QString& strNote);             // 20261007 ZJH 附加提醒（空 = 没有；琥珀色）
    QString titleText() const;                        // 20261007 ZJH 标题全文（用例与截图核对）
    QString remainText() const;                       // 20261007 ZJH 倒计时全文
    QString hintText() const;                         // 20261007 ZJH 说明全文
    QString noteText() const;                         // 20261007 ZJH P2-5b 评审 M1：附加提醒全文（空 = 没有；用例核对）
    bool confirmEnabled() const;                      // 20261007 ZJH 「确认」亮没亮

signals:
    void confirmClicked();   // 20261007 ZJH 点了「确认」（运行画面交出点好的回答）
    void abandonClicked();   // 20261007 ZJH 点了「放弃」（运行画面交出放弃的回答）

private:
    void applyTheme();       // 20261007 ZJH 换主题时重设底色与文字色

    ElidedChip* m_pTitle = nullptr;    // 20261007 ZJH 标题
    ElidedChip* m_pHint = nullptr;     // 20261007 ZJH 说明（在哪点 / 已点坐标）
    ElidedChip* m_pNote = nullptr;     // 20261007 ZJH 附加提醒
    ElidedChip* m_pRemain = nullptr;   // 20261007 ZJH 倒计时
    ElidedChip* m_pQueued = nullptr;   // 20261007 ZJH 排队数
    QPushButton* m_pBtnOk = nullptr;      // 20261007 ZJH 确认
    QPushButton* m_pBtnAbandon = nullptr;  // 20261007 ZJH 放弃
    QString m_strWhere;                // 20261007 ZJH 「在哪一格点」那句（点过之后换成坐标，放弃之前留着）
};

}  // namespace quartz::ui
