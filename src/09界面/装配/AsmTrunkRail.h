#pragma once
// ============================================================================
// 20261103 ZJH P5 对位工位调机左栏的「对位主干」：每个主干段一张卡（拍照位置 / 标定 / 产品 Mark / 对位求解与闭环 / 复检 / 拾取 / PLC 指令），
// 卡上状态点（绿做完、黄有一项不对、灰没做）、卡名、一行摘要、右边「锁定」（主干工步由工艺模板生成，只能改参数、不能删不能挪）。
// 点一张卡 = 去那一步（发 cardClicked）。卡背后是哪些节点写在悬停里（每一步背后仍是流程节点，10-07 强制）。
// 本类不判断业务：卡片列表、状态与摘要全由 AsmSteps::asmTrunkCards 算（有用例），这里只画与发点击
// ============================================================================
#include "AsmSteps.h"   // AsmTrunkCardRow

#include <QVector>
#include <QWidget>

class QPushButton;   // 20261104 ZJH P5-3「主干 | 画布」两段
class QVBoxLayout;   // 20261103 ZJH 卡片竖排

namespace quartz::ui {

class AsmTrunkCardFrame;   // 20261103 ZJH 一张卡（cpp 里定义）
class ElidedChip;          // 20261103 ZJH 标题（会让路）

// 20261103 ZJH 左栏对位主干
class AsmTrunkRail : public QWidget {
    Q_OBJECT
public:
    explicit AsmTrunkRail(QWidget* pParent = nullptr);   // 20261103 ZJH 建标题与卡片区（滚动区里，卡片多时不撑高窗口）
    ~AsmTrunkRail() override;                            // 20261103 ZJH 卡片挂在本部件下，随它一起删
    // 20261103 ZJH 全量刷：标题（模板 · 平台）与卡片；卡片的种类与顺序没变就只改内容（不删不建，悬停 / 焦点不丢）
    void setCards(const QString& strTitle, const QVector<AsmTrunkCardRow>& vecCards);
    // 20261103 ZJH 程序化选中一张卡（不回发）；那一张不在了就谁都不选
    void setSelected(AsmTrunkCard eCard);
    // 20261103 ZJH 按步选中：选那一步的第一张卡（④ 有求解 / 复检 / 拾取几张：已选中的若属于这一步就留着）
    void selectStep(AsmStep eStep);
    bool hasSelection() const { return m_bHasSel; }       // 20261103 ZJH 有没有选中的卡
    AsmTrunkCard selected() const { return m_eSel; }      // 20261103 ZJH 选中的是哪一张（hasSelection 为假时无意义）

    // ---- 20261103 ZJH 用例口子（与用户点同一条路）----
    QStringList cardTitles() const;                 // 各卡卡名（按显示顺序）
    QString cardSub(AsmTrunkCard eCard) const;      // 那张卡的摘要（没有这张 = 空）
    QString cardTip(AsmTrunkCard eCard) const;      // 那张卡的悬停（背后的节点）
    AsmStepState cardState(AsmTrunkCard eCard) const;   // 那张卡的状态点
    bool pressCard(AsmTrunkCard eCard);             // 点那张卡（没有 = 假）
    QString titleText() const;                      // 标题全文
    // 20261104 ZJH P5-3（设计 §5「画布模式能看整张图」）：标题行右边「主干 | 画布」两段——画布 = 宿主把左栏下面换成这个对位工位的流程画布
    void setCanvasMode(bool bCanvas);               // 程序化切（不回发；画布时卡片区收起、只留标题行）
    bool canvasMode() const { return m_bCanvas; }   // 此刻是不是画布
    bool pressViewMode(bool bCanvas);               // 用例口子：点那一段（与人点同一条路；已是它 = 假）

signals:
    void cardClicked(AsmTrunkCard eCard, AsmStep eStep);   // 20261103 ZJH 用户点了一张卡（带它去的那一步）
    void viewModeRequested(bool bCanvas);                  // 20261104 ZJH P5-3 用户点了「主干」/「画布」（切不切由宿主 setCanvasMode 定）

private:
    void onCardClicked(int nIndex);                // 20261103 ZJH 第 nIndex 张卡被点
    void syncSelection();                          // 20261103 ZJH 各卡的选中框跟 m_eSel
    int indexOf(AsmTrunkCard eCard) const;         // 20261103 ZJH 这张卡在第几（没有 = -1）

    ElidedChip* m_pTitle = nullptr;                // 20261103 ZJH 「对位主干（模板 · 平台）」
    QPushButton* m_pBtnTrunk = nullptr;            // 20261104 ZJH P5-3「主干」那一段
    QPushButton* m_pBtnCanvas = nullptr;           // 20261104 ZJH P5-3「画布」那一段
    QWidget* m_pCardsArea = nullptr;               // 20261104 ZJH P5-3 卡片区（画布时收起）
    ElidedChip* m_pCanvasHint = nullptr;           // 20261104 ZJH P5 走查：画布时标题行下面那一句（点节点进工作区）
    bool m_bCanvas = false;                        // 20261104 ZJH P5-3 此刻是不是画布
    void syncViewButtons();                        // 20261104 ZJH P5-3 两段的按下态跟 m_bCanvas
    QVBoxLayout* m_pCardsLay = nullptr;            // 20261103 ZJH 卡片的竖排
    QVector<AsmTrunkCardFrame*> m_vecFrames;       // 20261103 ZJH 卡片，顺序同 m_vecRows
    QVector<AsmTrunkCardRow> m_vecRows;            // 20261103 ZJH 此刻显示的卡片内容
    bool m_bHasSel = false;                        // 20261103 ZJH 有没有选中
    AsmTrunkCard m_eSel = AsmTrunkCard::Shots;     // 20261103 ZJH 选中的那张
};

}  // namespace quartz::ui
