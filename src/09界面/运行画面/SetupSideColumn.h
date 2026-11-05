#pragma once
// ============================================================================
// 20261103 ZJH S1a 调机态整页右栏（设计 docs/superpowers/specs/2026-11-03-quartz-field-layout-design.md §3 目标布局、§4 P1「右栏（新）」；
// 效果原型 docs/prototypes/调机界面重排/quartz-field-layout.html 的 rightCol）。检测工位调机态摆在网格 (1,10,7,2)，上下两块：
//   上块「参数 · <工具名>」：28 px 区块标题条 + 滚动区。20261104 ZJH P2a：一直露，装编辑器交出来的 SideParamPanel——工具说明、未标定提示、
//                           图像源页（选中图像源时）、判定 / 专家 / 显示三组参数；没选工具时是「还没选工具」。高度按内容、最多约占右栏 60%，长了自己滚。
//                           20261104 ZJH P3b：模板页就地摆着时（右栏放宽到 3 列），模板页的右栏（状态、键值、查找 / 建模参数、回测、版本）排在参数面板上面
//   下块：页签——运行画面把工具工作区的说明栏（ToolWorkspace::sideTabs：快速信息 / 全部结果 / 样本 / 检查器）整个交过来摆在这里；
//         第一页「最近一次」是本文件的 RecentRunList（全站每个工具一行 + 最后一行工位判定，点一行选中那个工具）；至少露得出页签条 + 几行
// 只摆、只报「点了」：上块的内容与标题跟着参数面板（它摆着哪个工具），说明栏交不交过来由运行画面按工位类型定
// ============================================================================
#include "DisplayPack.h"    // vision::NodeBrief
#include "Flow.h"
#include "FlowListRows.h"   // ResultTone（成没成的颜色档，与流程清单 / 流程框同一套）

#include <QPointer>   // 20261104 ZJH P3b：模板页交来的右栏（守卫指针）
#include <QString>
#include <QVector>
#include <QWidget>

class QScrollArea;   // 20261103 ZJH 前向声明：上块的滚动区
class QLabel;        // 20261104 ZJH P2b 前向声明：步骤页开着时上块的那一句
class QTableWidget;  // 20261103 ZJH 前向声明：「最近一次」的表
class QVBoxLayout;   // 20261103 ZJH 前向声明：上块内容与下块的竖排布局

namespace quartz::ui {

class RegionHeader;   // 20261103 ZJH 区块标题条（ThemedWidgets.h）
class SideParamPanel; // 20261104 ZJH P2a：上块的参数面板（工具流程/SideParamPanel.h，编辑器建的）

// 20261103 ZJH 「最近一次」的一行（纯数据，不含部件：TestFlowListRows.cpp 离屏钉住）
struct RecentRunRow {
    QString    strNode;               // 20261103 ZJH 工具名（工位判定那一行 = 空：点它不选工具）
    QString    strName;               // 20261103 ZJH 第一列显示的字（工具名；工位判定那一行写「工位判定」）
    QString    strResult;             // 20261103 ZJH 一行结果：OK / NG（#3）/ 未找到 · 没找到边 / 放行 · 读到 X / 沿用上次 / —
    QString    strTime;               // 20261103 ZJH 耗时：「1.2 ms」/「6 个 · 72.0 ms」/ 没结果、跳过「—」；工位判定那一行是合计
    ResultTone tone = ResultTone::Dim;   // 20261103 ZJH 成没成：绿（合格）/ 红（要人管）/ 琥珀（超时）/ 次要色（没有新结论）
    bool       bStation = false;      // 20261103 ZJH 是不是最后那一行工位判定
};

// 20261103 ZJH 全站每个工具一行（拓扑序，与流程清单同一份 flowListRows），最后加一行工位判定：
//   有一个工具要人管（红 / 琥珀）= 「NG · N 个工具没过」；都没事 = 「OK」；还没跑过 / 这一轮一个都没跑到 = 「还没跑」；耗时写这一轮跑了的合计。
// 结果、耗时、颜色档的字逐字沿用 flowRowResultText / flowRowTimeText / flowRowResultTone；要人管的那一行补上算子写的原因第一行（同流程框上那句）
// bHaveRun 假 = 还没跑过：简报一概不看（各行「—」）
QVector<RecentRunRow> recentRunRows(const vision::Flow& flow, const QVector<vision::NodeBrief>& vecBriefs, bool bHaveRun);

// 20261103 ZJH 「最近一次」页：一张三列表（工具 / 结果 / 耗时），行首圆点是成没成的颜色（选中行不吃字色，用图标圆点）
class RecentRunList : public QWidget {
    Q_OBJECT
public:
    explicit RecentRunList(QWidget* pParent = nullptr);   // 20261103 ZJH 构造：建表、接点击

    // 20261103 ZJH 换数据（流程或上次结果变了）：行的工具名与个数不变时只改字和圆点、不重建（产线记录流 100 ms 一条）
    void setRun(const vision::Flow& flow, const QVector<vision::NodeBrief>& vecBriefs, bool bHaveRun);
    void setCurrentNode(const QString& strNode);   // 20261103 ZJH 程序化选中这个工具那一行（不发 nodeActivated；没有这一行 = 不选）

    // ---- 20261103 ZJH 用例（与用户点同一条路）----
    int rowCount() const { return static_cast<int>(m_vecRows.size()); }   // 20261103 ZJH 行数（工具数 + 1 行工位判定）
    RecentRunRow row(int nRow) const;                 // 20261103 ZJH 某一行的数据（越界 = 空行）
    QString selectedNode() const;                     // 20261103 ZJH 此刻选中那一行的工具（没选 / 选的是工位判定 = 空）
    bool clickRow(int nRow);                          // 20261103 ZJH 点一行：工具行发 nodeActivated、交回真；工位判定那一行 / 越界 = 假
    QTableWidget* table() const { return m_pTable; }   // 20261103 ZJH 表本体（用例看露没露）

signals:
    void nodeActivated(const QString& strNode);   // 20261103 ZJH 用户点了一个工具那一行（宿主让编辑器选中它）

private:
    void rebuildRows();               // 20261103 ZJH 行的工具名 / 个数变了：整表重建
    void fillRow(int nRow);           // 20261103 ZJH 把 m_vecRows[nRow] 写进表的那一行（字、圆点、悬停）

    QTableWidget* m_pTable = nullptr;   // 20261103 ZJH 三列表
    QVector<RecentRunRow> m_vecRows;    // 20261103 ZJH 此刻摆着的行（与表同序）
    QString m_strCurrent;               // 20261103 ZJH 宿主给的当前选中工具（重建后照样选回）
};

// 20261103 ZJH 整页右栏：上块参数（20261104 ZJH P2a：编辑器的参数面板）、下块页签（宿主交来的说明栏，「最近一次」在最前）
class SetupSideColumn : public QWidget {
    Q_OBJECT
public:
    explicit SetupSideColumn(QWidget* pParent = nullptr);   // 20261103 ZJH 构造：上块标题条 + 滚动区（没给参数面板前藏着）、下块空着等宿主交说明栏

    // 20261104 ZJH P2a：参数面板放进上块滚动区（换父，只此一次；再给同一个不动）——之后上块一直露，标题跟着面板摆着的工具「参数 · <工具名>」
    void setParamPanel(SideParamPanel* pPanel);
    void setLowerWidget(QWidget* pLower);   // 20261103 ZJH 下块：宿主交来的说明栏（换父进来、露出；已在这里的不重复加）
    // 20261104 ZJH P2b（P2a 留的小项，原型 paramsHtml 里 S.page 的两句）：步骤页（判定 / 输出 / 运行）开着时上块不讲当前工具——
    // 给一句话 = 藏参数面板、标题只写「参数」、露这一句；空 = 换回工作区，参数面板与「参数 · <工具名>」回来
    void setStepNote(const QString& strNote);
    QString stepNote() const { return m_strStepNote; }   // 20261104 ZJH 用例看：此刻那一句（没开步骤页 = 空）
    // 20261104 ZJH P3b（设计 §4 P3「模板」、原型 paramsHtml 的 shape 分支）：模板页就地摆着时，它的右栏（模板状态、键值、查找 / 建模参数、回测、版本）
    // 放进上块滚动区最前（参数面板在它下面：判定 / 专家 / 显示照旧）。给空 = 忘掉（模板页收回时自己换父走，布局那一项随换父自动摘掉）
    void setTemplatePanel(QWidget* pPanel);
    QWidget* templatePanel() const;   // 20261104 ZJH P3b 用例：此刻摆在上块里的模板区（没摆 / 已被收回 = 空）

    RecentRunList* recentList() const { return m_pRecent; }    // 20261103 ZJH 「最近一次」页（宿主挂到说明栏最前）
    QWidget* paramBlock() const { return m_pParamBox; }        // 20261103 ZJH 上块（用例看露没露）
    RegionHeader* paramHeader() const { return m_pParamHeader; }   // 20261103 ZJH 上块标题条（用例读字）
    SideParamPanel* paramPanel() const { return m_pPanel; }    // 20261104 ZJH P2a：上块的参数面板（没给 = 空）
    QScrollArea* paramScroll() const { return m_pParamScroll; }   // 20261104 ZJH P2a：上块滚动区（用例看长了自己滚）
    QWidget* lowerBlock() const { return m_pLowerHost; }       // 20261103 ZJH 下块（用例看说明栏在不在这里）

protected:
    bool eventFilter(QObject* pWatched, QEvent* pEvent) override;   // 20261104 ZJH P2a：参数面板内容变了（布局请求）——上块的高度上限跟着内容

private:
    void setParamTitle(const QString& strTool);   // 20261104 ZJH P2a：标题「参数 · <工具名>」（没选 = 「参数」）
    void fitParamHeight();                        // 20261104 ZJH P2a：上块高度上限 = 标题条 + 内容（内容少不留白；多了由两块的伸缩比卡在约 60%）

    QWidget* m_pParamBox = nullptr;          // 20261103 ZJH 上块：标题条 + 滚动区
    RegionHeader* m_pParamHeader = nullptr;  // 20261103 ZJH 「参数 · <工具名>」
    QScrollArea* m_pParamScroll = nullptr;   // 20261103 ZJH 上块滚动区（相机区长短不撑窗口最小高度）
    QVBoxLayout* m_pParamBodyL = nullptr;    // 20261103 ZJH 滚动区内容的竖排（参数面板插在最前，底下一根弹簧）
    QWidget* m_pParamBody = nullptr;         // 20261104 ZJH P2a：滚动区的内容部件（量内容高度用）
    SideParamPanel* m_pPanel = nullptr;      // 20261104 ZJH P2a：放进来的参数面板（没给 = 空）
    QPointer<QWidget> m_pTplPanel;           // 20261104 ZJH P3b：模板页交来的右栏（守卫指针：模板页先销毁会连它一起删）
    QWidget* m_pLowerHost = nullptr;         // 20261103 ZJH 下块：宿主交来的说明栏住在这里
    QLabel* m_pStepNote = nullptr;           // 20261104 ZJH P2b：步骤页开着时上块的那一句（缺省藏）
    QString m_strStepNote;                   // 20261104 ZJH P2b：那一句（空 = 没开步骤页）
    QString m_strToolTitle;                  // 20261104 ZJH P2b：参数面板摆着的工具（步骤页关了按它把标题写回）
    RecentRunList* m_pRecent = nullptr;      // 20261103 ZJH 「最近一次」页（宿主挂走之前认本对象作父、藏着）
};

}  // namespace quartz::ui
