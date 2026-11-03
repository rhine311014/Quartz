#pragma once
// ============================================================================
// 20261103 ZJH S1b 检测工位调机态的三个步骤页（设计 docs/superpowers/specs/2026-11-03-quartz-field-layout-design.md §4 P1「左栏页签去掉」；
// 效果原型 docs/prototypes/调机界面重排/quartz-field-layout.html 的 judgePage / outputPage / runReadyPage）。
// 步骤页与工具工作区共用中间那一格（运行画面摆）：
//   判定 = StepPageFrame「判定 · 上下限」，里面是原左栏「上下限」页签的 LimitSheetPanel（换父进来）；
//   输出 = StepPageFrame「输出 · 配方参数和结果」，里面是原左栏「配方参数和结果」页签的 ExposePage（换父进来）；
//   运行 = RunReadyPage「运行 · 开跑前核一遍」：前五步的检查单（点一行去那一步）、「精度体检」「试跑一帧」（与原顶栏那两颗同一条路）。
// 只摆、只报「点了」：内容由宿主交进来，按钮的去向由运行画面接
// ============================================================================
#include "InspectSteps.h"   // 20261103 ZJH 检查单的行（前五步）

#include <QString>
#include <QVector>
#include <QWidget>

class QLabel;        // 20261103 ZJH 前向声明：检查单每行的字
class QPushButton;   // 20261103 ZJH 前向声明：「去这一步」与两颗动作按钮
class QVBoxLayout;   // 20261103 ZJH 前向声明：页身的竖排

namespace quartz::ui {

class RegionHeader;   // 20261103 ZJH 区块标题条（ThemedWidgets.h）

// 20261103 ZJH 步骤页的框：28 px 区块标题条 + 页身（宿主交来的部件换父进来、吃满）
class StepPageFrame : public QWidget {
    Q_OBJECT
public:
    StepPageFrame(const QString& strIcon, const QString& strTitle, QWidget* pParent = nullptr);   // 20261103 ZJH 图标名 + 标题
    void setBody(QWidget* pBody);   // 20261103 ZJH 页身：换父进来、露出（再给同一个不动；给别的先把旧的摘掉藏起）
    QWidget* body() const { return m_pBody; }                  // 20261103 ZJH 此刻的页身（用例看）
    RegionHeader* header() const { return m_pHeader; }         // 20261103 ZJH 标题条（用例读字）

private:
    RegionHeader* m_pHeader = nullptr;   // 20261103 ZJH 标题条
    QVBoxLayout* m_pBodyL = nullptr;     // 20261103 ZJH 页身的竖排（标题条下面）
    QWidget* m_pBody = nullptr;          // 20261103 ZJH 页身（没给 = 空）
};

// 20261103 ZJH 运行步骤页：前五步一行一项（圆标 + 步骤名 + 说明 +「去这一步」），底下「精度体检」「试跑一帧」
class RunReadyPage : public QWidget {
    Q_OBJECT
public:
    explicit RunReadyPage(QWidget* pParent = nullptr);   // 20261103 ZJH 构造：标题条、五行检查单、底下两颗按钮

    void setSteps(const QVector<InspectStepInfo>& vecSteps);   // 20261103 ZJH 换检查单（只取前五步：运行这一步自己不列）
    void setPrecisionAvailable(bool bAvailable);               // 20261103 ZJH 「精度体检」露不露（接了体检页且有「做标定」能力；同原顶栏那颗的规则）
    void setTrialState(bool bEnabled, const QString& strText); // 20261103 ZJH 「试跑一帧」可不可点、字（跟顶栏那颗：试跑中灰、真发开着写「（真发）」）

    // ---- 20261103 ZJH 用例（与用户点同一条路）----
    int rowCount() const { return static_cast<int>(m_vecRows.size()); }   // 20261103 ZJH 检查单行数（恒 5）
    InspectStepInfo row(int nRow) const;                     // 20261103 ZJH 第 nRow 行的那一步（越界 = 缺省）
    QString rowText(int nRow) const;                         // 20261103 ZJH 第 nRow 行写的字（「名字 说明」）
    bool clickRow(InspectStep step);                         // 20261103 ZJH 点这一步那一行的「去这一步」（没有这一行 = 假）
    QPushButton* precisionButton() const { return m_pBtnPrecision; }   // 20261103 ZJH 「精度体检」
    QPushButton* trialButton() const { return m_pBtnTrial; }           // 20261103 ZJH 「试跑一帧」
    RegionHeader* header() const { return m_pHeader; }                 // 20261103 ZJH 标题条

signals:
    void stepRequested(quartz::ui::InspectStep step);   // 20261103 ZJH 点了某一行的「去这一步」
    void precisionRequested();                          // 20261103 ZJH 点了「精度体检」
    void trialRequested();                              // 20261103 ZJH 点了「试跑一帧」

private:
    // 20261103 ZJH 检查单的一行
    struct Row {
        QLabel* pBadge = nullptr;     // 20261103 ZJH 圆标（✓ / ! / ·）
        QLabel* pName = nullptr;      // 20261103 ZJH 步骤名（加粗）
        QLabel* pWhy = nullptr;       // 20261103 ZJH 说明（状态色）
        QPushButton* pGo = nullptr;   // 20261103 ZJH 「去这一步」
        InspectStepInfo info;         // 20261103 ZJH 这一行此刻的那一步
    };
    void refreshRow(int nRow);        // 20261103 ZJH 把 m_vecRows[nRow].info 写进那一行（字、颜色）

    RegionHeader* m_pHeader = nullptr;       // 20261103 ZJH 标题条
    QVector<Row> m_vecRows;                  // 20261103 ZJH 五行
    QPushButton* m_pBtnPrecision = nullptr;  // 20261103 ZJH 「精度体检」（缺省藏）
    QPushButton* m_pBtnTrial = nullptr;      // 20261103 ZJH 「试跑一帧」
};

}  // namespace quartz::ui
