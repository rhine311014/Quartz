#pragma once
// ============================================================================
// 20261010 ZJH Q1-13 工步追踪面板（设计 §5.8、§6）：装配工位在调机态时，编辑器画布那一格换成它。
//
// 左边最近 50 次触发的列表（时刻 / 动作 / 来源 / 结果 / 耗时，最新在上）；右边选中那一次的时间轴——
// 工步按开始偏移与耗时画成横条，复合节点（闭环对位）的子步缩进画在它下面，门不上轴（阶段板上它们也不是卡片）。
// 数据由阶段板喂（setEntries：追踪的改动计数变了才喂一次），本面板自己不取数、不开定时器。
// 选中跟随：选着最新那一条（或什么都没选）时，新的一条到了自动选中新的；选着旧的那一条就停在它上面，不被刷走。
// ============================================================================
#include "AsmBoardRows.h"   // asmTraceListRow / asmTimelineBars：列表与时间轴的文字

#include <QVector>   // 追踪快照
#include <QWidget>   // 面板

class QTreeWidget;   // 20261031 ZJH 左边最近触发的列表
class QScrollArea;   // 20261031 ZJH 时间轴外面的滚动区

namespace quartz::ui {

class ElidedChip;        // 20261031 ZJH 右上一句话（会让路）
class AsmTimelineView;   // 时间轴（cpp 里定义，自己画）

// 20261031 ZJH 工步追踪面板：左列最近触发、右画选中那次的时间轴
class AsmTracePanel : public QWidget {
    Q_OBJECT
public:
    explicit AsmTracePanel(QWidget* pParent = nullptr);  // 20261031 ZJH 构造：搭列表、摘要与时间轴，接选中变化
    // 20261010 ZJH 换一份追踪快照（最旧在前，与 AsmTraceRing::snapshot 同序）；保持选中规则见文件头
    void setEntries(const QVector<assembly::AsmTraceEntry>& vecEntries);
    // 20261010 ZJH 清空（换工位、钩子没接）
    void clear();
    // ---- 20261010 ZJH 用例与截图夹具用的只读访问（与界面上看到的同一份）----
    int entryCount() const;                // 列表行数
    quint64 selectedRunSeq() const;        // 选中那一次的轮次号（0 = 没选）
    int timelineBarCount() const;          // 时间轴上的条数（工步 + 子步）
    QString summaryText() const;           // 时间轴上方那一句
    bool selectRow(int nRow);              // 选第 nRow 行（0 = 最新），与用户点行同一条路；越界返回假
    bool selectRunSeq(quint64 nRunSeq);    // 20261011 ZJH Q3-T5 选中轮次号为它的那一次（A 面看板双击最近触发跳过来）；列表里没有返回假

private:
    void onSelectionChanged();             // 列表选中变了：重画时间轴
    void showEntry(int nIndex);            // 按快照下标摆时间轴（-1 = 清空）

    QVector<assembly::AsmTraceEntry> m_vecEntries;   // 20261010 ZJH 当前快照（最旧在前）
    QTreeWidget* m_pList = nullptr;                  // 20261010 ZJH 左边列表（最新在上）
    ElidedChip* m_pSummary = nullptr;                // 20261010 ZJH 右上一句话（装运行时文字，用会让路的 chip，不把窗口撑出屏幕）
    QScrollArea* m_pScroll = nullptr;                // 20261010 ZJH 时间轴的滚动区（条多时竖着滚）
    AsmTimelineView* m_pTimeline = nullptr;          // 20261010 ZJH 时间轴
    bool m_bFilling = false;                         // 20261010 ZJH 正在程序化填列表（不把选中变化当成用户操作）
};

}  // namespace quartz::ui
