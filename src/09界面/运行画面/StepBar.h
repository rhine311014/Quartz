#pragma once
// ============================================================================
// 20261103 ZJH S1b 检测工位调机态的步骤条（设计 docs/superpowers/specs/2026-11-03-quartz-field-layout-design.md §3 第二行、§4 P1「步骤条行」；
// 效果原型 docs/prototypes/调机界面重排/quartz-field-layout.html 的 stepBar）：「相机 › 定位 › 测量 › 判定 › 输出 › 运行」六个签，
// 每个签 = 圆标（✓ / ! / 序号）+ 步骤名 + 一句说明；做完绿、标黄琥珀、未做次要色（取主题令牌）；当前步底色高亮；点一个发 stepClicked。
// 自己画（不是六颗按钮）：说明那句长短不可控，最小宽只算圆标与步骤名（说明省略、悬停看全文），挂进编辑器顶栏不撑窗口最小宽。
// 只画、只报「点了」：状态与说明由 InspectSteps 算、当前步由运行画面按选中的工具 / 步骤页定
// ============================================================================
#include "InspectSteps.h"   // 20261103 ZJH InspectStep / InspectStepInfo

#include <QRect>
#include <QVector>
#include <QWidget>

namespace quartz::ui {

// 20261103 ZJH 步骤条：六个签，自己画；点签发 stepClicked
class StepBar : public QWidget {
    Q_OBJECT
public:
    explicit StepBar(QWidget* pParent = nullptr);   // 20261103 ZJH 构造：先按六个空签摆（名字有、说明空、全未做）

    void setSteps(const QVector<InspectStepInfo>& vecSteps);   // 20261103 ZJH 换六步的状态与说明（不是 6 项时按名字补齐缺的）
    void setCurrentStep(InspectStep step);                     // 20261103 ZJH 当前步（底色高亮；Count = 没有当前步）
    InspectStep currentStep() const { return m_eCurrent; }     // 20261103 ZJH 此刻的当前步
    const QVector<InspectStepInfo>& steps() const { return m_vecSteps; }   // 20261103 ZJH 此刻的六步（用例读）
    QColor stateColor(InspectStep step) const;                 // 20261103 ZJH 这一步此刻的状态色（用例核：做完绿 / 标黄琥珀 / 未做次要色，取主题令牌）
    QRect stepRect(InspectStep step) const;                    // 20261103 ZJH 这一签此刻画在哪（部件坐标；用例按它点）
    QString stepToolTip(InspectStep step) const;               // 20261103 ZJH 这一签的悬停全文（名字 + 说明 + 去哪）
    bool clickStep(InspectStep step);                          // 20261103 ZJH 用例口：点这一签（与鼠标点同一条路；没有这一签 = 假）

    QSize sizeHint() const override;          // 20261103 ZJH 理想宽：每签说明都写全（单签说明有上限）
    QSize minimumSizeHint() const override;   // 20261103 ZJH 最小宽：只算圆标、步骤名与分隔符（说明全省略）

signals:
    void stepClicked(quartz::ui::InspectStep step);   // 20261103 ZJH 用户点了一签（带哪一步）

protected:
    void paintEvent(QPaintEvent* pEvent) override;          // 20261103 ZJH 画六签
    void mousePressEvent(QMouseEvent* pEvent) override;     // 20261103 ZJH 点中哪一签就报哪一步
    void mouseMoveEvent(QMouseEvent* pEvent) override;      // 20261103 ZJH 悬停的签换底色
    void leaveEvent(QEvent* pEvent) override;               // 20261103 ZJH 鼠标离开：悬停底色收掉
    bool event(QEvent* pEvent) override;                    // 20261103 ZJH 悬停提示按签给
    void resizeEvent(QResizeEvent* pEvent) override;        // 20261103 ZJH 宽度变了：重算每签的位置与说明能写多宽

private:
    // 20261103 ZJH 一签的量法（字宽按当前字体量）
    struct Metrics {
        int nBadge = 18;      // 20261103 ZJH 圆标直径
        int nPad = 6;         // 20261103 ZJH 签内左右留白
        int nGap = 4;         // 20261103 ZJH 圆标、名字、说明之间的缝
        int nArrow = 14;      // 20261103 ZJH 「›」那一格的宽
        int nWhyMax = 150;    // 20261103 ZJH 一签说明在理想宽里最多占多宽（再长省略、悬停看全文）
    };
    int nameWidth(int nIndex) const;   // 20261103 ZJH 第 nIndex 签名字的宽（正文字体）
    int whyWidth(int nIndex) const;    // 20261103 ZJH 第 nIndex 签说明写全的宽（辅助字号，封顶 nWhyMax）
    int fixedWidth() const;            // 20261103 ZJH 六签不含说明的总宽（最小宽）
    void relayoutRects();              // 20261103 ZJH 按此刻宽度重算每签矩形与说明宽度
    int stepAt(const QPoint& pt) const;   // 20261103 ZJH 这一点落在哪一签（没有 = -1）

    QVector<InspectStepInfo> m_vecSteps;       // 20261103 ZJH 六步（恒 6 项，按枚举顺序）
    InspectStep m_eCurrent = InspectStep::Count;   // 20261103 ZJH 当前步（Count = 没有）
    QVector<QRect> m_vecRects;                 // 20261103 ZJH 每签此刻的矩形（与 m_vecSteps 同序）
    QVector<int> m_vecWhyShown;                // 20261103 ZJH 每签说明此刻能写多宽（0 = 不写）
    int m_nHover = -1;                         // 20261103 ZJH 鼠标悬停在哪一签（-1 = 没有）
    Metrics m_m;                               // 20261103 ZJH 量法
};

}  // namespace quartz::ui
