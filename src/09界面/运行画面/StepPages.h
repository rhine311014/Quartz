#pragma once
// ============================================================================
// 20261103 ZJH S1b 检测工位调机态的三个步骤页（设计 docs/superpowers/specs/2026-11-03-quartz-field-layout-design.md §4 P1「左栏页签去掉」；
// 效果原型 docs/prototypes/调机界面重排/quartz-field-layout.html 的 judgePage / outputPage / runReadyPage）。
// 步骤页与工具工作区共用中间那一格（运行画面摆）：
//   判定 = StepPageFrame「判定 · 上下限」，里面是原左栏「上下限」页签的 LimitSheetPanel（换父进来）；
//          20261104 ZJH P3d：改成 JudgeStepPage——图在上（调机图 + 最近一次叠加）、上下限总表在下，步骤条「判定」与选中判定工具都开它；
//   输出 = StepPageFrame「输出 · 配方参数和结果」，里面是原左栏「配方参数和结果」页签的 ExposePage（换父进来）；
//   运行 = RunReadyPage「运行 · 开跑前核一遍」：前五步的检查单（点一行去那一步）、「精度体检」「试跑一帧」（与原顶栏那两颗同一条路）。
// 只摆、只报「点了」：内容由宿主交进来，按钮的去向由运行画面接
// ============================================================================
#include "InspectSteps.h"   // 20261103 ZJH 检查单的行（前五步）

#include <QString>
#include <QVector>
#include <QWidget>
#include <memory>   // 20261104 ZJH P3 评审第 6 条：判定页记着上一回画的帧与显示包

class QLabel;        // 20261103 ZJH 前向声明：检查单每行的字
class QPushButton;   // 20261103 ZJH 前向声明：「去这一步」与两颗动作按钮
class QVBoxLayout;   // 20261103 ZJH 前向声明：页身的竖排

namespace quartz::ui {

class RegionHeader;   // 20261103 ZJH 区块标题条（ThemedWidgets.h）
class HalconView;     // 20261104 ZJH P3d：判定页上方的图（原生 HALCON 窗口；只在 .cpp 里 new）
struct RecordView;    // 20261104 ZJH P3d：判定页的图画哪一条（帧 + 显示包）

// 20261103 ZJH 步骤页的框：28 px 区块标题条 + 页身（宿主交来的部件换父进来、吃满）
class StepPageFrame : public QWidget {
    Q_OBJECT
public:
    StepPageFrame(const QString& strIcon, const QString& strTitle, QWidget* pParent = nullptr);   // 20261103 ZJH 图标名 + 标题
    void setBody(QWidget* pBody);   // 20261103 ZJH 页身：换父进来、露出（再给同一个不动；给别的先把旧的摘掉藏起）
    QWidget* body() const { return m_pBody; }                  // 20261103 ZJH 此刻的页身（用例看）
    RegionHeader* header() const { return m_pHeader; }         // 20261103 ZJH 标题条（用例读字）

protected:
    QVBoxLayout* bodyLayout() const { return m_pBodyL; }       // 20261104 ZJH P3d：页身的竖排（派生页在页身上面插自己的块：判定页的图）

private:
    RegionHeader* m_pHeader = nullptr;   // 20261103 ZJH 标题条
    QVBoxLayout* m_pBodyL = nullptr;     // 20261103 ZJH 页身的竖排（标题条下面）
    QWidget* m_pBody = nullptr;          // 20261103 ZJH 页身（没给 = 空）
};

// ============================================================================
// 20261104 ZJH P3d 判定步骤页（设计 docs/superpowers/specs/2026-11-03-quartz-field-layout-design.md §4 P3「判定」，原型 judgePage）：
//   标题条「判定 · 上下限」（选中判定工具开的：右端露「工具页」）→ 图在上（工位钉住的调机图 + 最近一次的叠加：本页自己的 HalconView，
//   构造时就建在本页里、之后不换父——原生 HALCON 窗口不许换父；本页只在网格里 removeWidget / addWidget）→ 页身在下（上下限总表，换父进来）。
// 图与表各占一半高；图上方一行小字写调机图是哪张、叠加是哪一次。只摆、只报「点了」：画哪一条、工具页去哪由运行画面定
// ============================================================================
class JudgeStepPage : public StepPageFrame {
    Q_OBJECT
public:
    explicit JudgeStepPage(QWidget* pParent = nullptr);   // 20261104 ZJH 构造：标题条、「工具页」（藏）、图块（小字 + 图）
    // 图换成这一条（帧空 = 留原来那张，只换叠加）；strCaption = 图上方那一行（调机图名 · 叠加来自哪一次）
    void showRecord(const RecordView& view, const QString& strCaption);
    // 选中判定工具开的：右端露「工具页」（悬停写工具名）；空 = 从步骤条进的（藏）
    void setTool(const QString& strTool);
    // 20261109 ZJH CPK 统计 P1：页底一块（CPK 设置：可折叠，收起时只占一行）——换父进来、摆在上下限总表下面、不伸缩。在 setBody 之后调
    void setFootBlock(QWidget* pFoot);
    QWidget* footBlock() const { return m_pFoot; }             // 20261109 ZJH 用例：页底那一块
    QString tool() const { return m_strTool; }                 // 20261104 ZJH 此刻按哪个判定工具开的（空 = 步骤条进的）
    HalconView* imageView() const { return m_pView; }          // 20261104 ZJH 用例：图（不是工具页那张预览图）
    QWidget* imageBlock() const { return m_pImageBox; }        // 20261104 ZJH 用例：图块（小字 + 图；量它在表上面）
    QPushButton* toolPageButton() const { return m_pBtnTool; } // 20261104 ZJH 用例：「工具页」
    QString captionText() const;                               // 20261104 ZJH 用例：图上方那一行
    int drawCount() const { return m_nDraws; }                 // 20261104 ZJH P3 评审第 6 条用例：大图真画过几回（同一条记录再给不重画）

signals:
    void toolPageRequested();   // 20261104 ZJH 点了「工具页」（宿主把中间那一格换成这个判定工具的工作区，左上「‹ 判定」回来）

private:
    QWidget* m_pImageBox = nullptr;     // 20261104 ZJH 图块：小字 + 图
    QLabel* m_pCaption = nullptr;       // 20261104 ZJH 图上方那一行（调机图 · 叠加来自哪一次）
    HalconView* m_pView = nullptr;      // 20261104 ZJH 本页自己的图（构造时建在图块里，之后不换父）
    int m_nDraws = 0;                   // 20261104 ZJH P3 评审第 6 条：大图画过几回（用例数）
    // 20261104 ZJH P3 评审第 6 条：上一回画的那一条的帧与显示包（攥着引用：认「同一条」靠它们，攥着就不会被释放后地址复用骗过；图本来就攥着这一帧）
    bool m_bHasLast = false;                         // 20261104 ZJH 画过没有
    std::shared_ptr<const void> m_pLastFrame;        // 20261104 ZJH 上一回的帧
    std::shared_ptr<const void> m_pLastDisplay;      // 20261104 ZJH 上一回的显示包
    QString m_strLastStation;                        // 20261104 ZJH 上一回的工位
    quint64 m_nLastSeq = 0;                          // 20261104 ZJH 上一回的运行序号
    quint64 m_nLastPartNo = 0;                       // 20261104 ZJH P4 评审修复第 7 条：上一回的件号（记录号之一：与运行序号任一个不同就重画）
    QPushButton* m_pBtnTool = nullptr;  // 20261104 ZJH 「工具页」（选中判定工具开的才露）
    QString m_strTool;                  // 20261104 ZJH 此刻按哪个判定工具开的
    QWidget* m_pFoot = nullptr;         // 20261109 ZJH CPK 统计 P1：页底那一块（没给 = 空）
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
