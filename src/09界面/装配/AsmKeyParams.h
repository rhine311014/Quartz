#pragma once
// ============================================================================
// 20261104 ZJH P5-3（设计 docs/superpowers/specs/2026-11-03-quartz-field-layout-design.md §5；与用户 11-03 对好的六步表「④ 闭环试对：精度 / 最多几轮 / 固定补偿卡」）：
// ④ 闭环试对页上的一排关键参数卡——对位求解、补偿、超限判定、闭环对位、复检各一张：节点名、它此刻的几个关键参数、「打开」。
// 每一步背后仍是流程节点（10-07 强制）：参数不在这里另存一份，「打开」= 中间换成那个节点的工作区（与阶段板点工步卡同一条路），在那里改、改了就生效。
// 本类不判断业务：卡片内容由页面按方案里那份定义与节点参数算好递进来，这里只画与发点击
// ============================================================================
#include <QString>
#include <QStringList>
#include <QVector>
#include <QWidget>

class QHBoxLayout;   // 20261104 ZJH 卡片横排

namespace quartz::ui {

class AsmKeyParamFrame;   // 20261104 ZJH 一张卡（cpp 里定义）

// 20261104 ZJH 一张关键参数卡要显示的全部
struct AsmKeyParamRow {
    QString strNode;        // 主干节点名（卡的身份，「打开」按它）
    QString strTitle;       // 卡顶的字（节点名）
    QString strTip;         // 悬停：这个节点做什么（检查器那一句）
    QStringList lstLines;   // 关键参数，一行一个「名：值」（空 = 「参数在节点里看」）
};

// 20261104 ZJH 一排关键参数卡
class AsmKeyParams : public QWidget {
    Q_OBJECT
public:
    explicit AsmKeyParams(QWidget* pParent = nullptr);   // 20261104 ZJH 建横排
    ~AsmKeyParams() override;                            // 20261104 ZJH 卡片挂在本部件下
    // 20261104 ZJH 全量刷：节点与顺序没变就只改字（不删不建）
    void setCards(const QVector<AsmKeyParamRow>& vecCards);

    // ---- 20261104 ZJH 用例口子（与用户点同一条路）----
    QStringList nodes() const;                           // 各卡的节点名（按显示顺序）
    QString cardText(const QString& strNode) const;      // 那张卡的参数行（换行连起来；没有这张 = 空）
    bool pressOpen(const QString& strNode);              // 点那张卡的「打开」（没有 = 假）

signals:
    void openRequested(const QString& strNode);          // 20261104 ZJH 点了「打开」：请宿主把中间换成这个节点的工作区

private:
    int indexOf(const QString& strNode) const;           // 20261104 ZJH 这张卡在第几（没有 = -1）

    QHBoxLayout* m_pLay = nullptr;                       // 20261104 ZJH 卡片横排
    QVector<AsmKeyParamFrame*> m_vecFrames;              // 20261104 ZJH 卡片，顺序同 m_vecRows
    QVector<AsmKeyParamRow> m_vecRows;                   // 20261104 ZJH 此刻的内容
};

}  // namespace quartz::ui
