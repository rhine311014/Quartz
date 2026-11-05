// 20261010 ZJH Q1-13 工步追踪面板（见头文件）
#include "AsmTracePanel.h"
#include "UiMetrics.h"   // 20261028 ZJH P3-i（审核 V10）：边距 / 间隔取刻度令牌
#include "DotIcon.h"      // dotIcon：结果列的语气圆点（选中行会把文字色换成高亮色，圆点不会）
#include "ElidedChip.h"   // 会让路的 chip：装运行时文字
#include "Theme.h"        // 主题令牌：语气色、边框色

#include <QCoreApplication>   // translate（时间轴类没有 Q_OBJECT）
#include <QHBoxLayout>    // 左右排
#include <QHeaderView>    // 列表表头
#include <QHelpEvent>     // 时间轴悬停说明
#include <QPainter>       // 时间轴自己画
#include <QScrollArea>    // 时间轴竖着滚
#include <QTreeWidget>    // 左边列表
#include <QVBoxLayout>    // 右边竖排
#include <algorithm>      // std::max

namespace quartz::ui {

namespace {

constexpr int kRowH = 22;          // 20261010 ZJH 时间轴一行高（逻辑像素）
constexpr int kLabelW = 190;       // 20261010 ZJH 左边标签列宽
constexpr int kSubIndent = 18;     // 20261010 ZJH 子步标签缩进
constexpr int kTimeW = 74;         // 20261010 ZJH 右边耗时文字留宽

// 20261010 ZJH 语气 → 主题文字色（与流程清单同口径）
QColor toneColor(ResultTone eTone) {
    const ThemeTokens& t = Theme::instance().tokens();   // 20261010 ZJH 当前主题
    // 20261031 ZJH 按语气挑文字色
    switch (eTone) {
    case ResultTone::Ok: return t.colorOkText;       // 20261010 ZJH 绿
    case ResultTone::Ng: return t.colorNgText;       // 20261010 ZJH 红
    case ResultTone::Warn: return t.colorWarnText;   // 20261010 ZJH 琥珀
    case ResultTone::Dim: return t.colorTextDim;     // 20261010 ZJH 次要灰
    }
    return t.colorText;   // 20261010 ZJH 越界值：正文色
}

}  // namespace

// 20261010 ZJH 时间轴：每行一条，左边标签、中间按开始偏移与耗时画横条、右边耗时文字。自己画（条数少、要精确对齐）
class AsmTimelineView : public QWidget {
public:
    // 20261031 ZJH 构造：时间轴只自己画，不带子控件
    explicit AsmTimelineView(QWidget* pParent) : QWidget(pParent) {
        setMinimumHeight(kRowH);   // 20261010 ZJH 空的时候也留一行高（写「没有选中」）
    }
    // 20261010 ZJH 换一组条（nSpanUs = 横轴满刻度）
    void setBars(const QVector<AsmTimelineBar>& vec, qint64 nSpanUs) {
        m_vecBars = vec;                                      // 20261010 ZJH 收下
        m_nSpanUs = std::max<qint64>(1, nSpanUs);             // 20261010 ZJH 满刻度至少 1 μs（防除零）
        setMinimumHeight(std::max(1, static_cast<int>(m_vecBars.size())) * kRowH + 8);   // 20261010 ZJH 高度随条数（滚动区据此出竖滚动条）
        updateGeometry();                                     // 20261010 ZJH 通知布局
        update();                                             // 20261010 ZJH 重画
    }
    int barCount() const { return static_cast<int>(m_vecBars.size()); }   // 20261010 ZJH 条数

protected:
    // 20261031 ZJH 画时间轴：每条一行，标签、横条、耗时文字
    void paintEvent(QPaintEvent* pEvent) override {
        Q_UNUSED(pEvent);  // 20261031 ZJH 整幅重画，不看脏区
        QPainter p(this);                                    // 20261010 ZJH 画笔
        const ThemeTokens& t = Theme::instance().tokens();   // 20261010 ZJH 主题
        p.fillRect(rect(), t.colorPanel);                    // 20261010 ZJH 底色
        // 20261010 ZJH 没有条：一句话说明
        if (m_vecBars.isEmpty()) {
            p.setPen(t.colorTextDim);                        // 20261031 ZJH 说明文字用次要色
            // 20261010 ZJH 本类没有 Q_OBJECT，tr() 会按 QWidget 的上下文查译文——显式写面板的上下文
            p.drawText(rect().adjusted(8, 0, 0, 0), Qt::AlignLeft | Qt::AlignVCenter,
                       QCoreApplication::translate("quartz::ui::AsmTracePanel", "选中左边一次触发，这里画它走过的工步"));
            return;  // 20261031 ZJH 没有条就只写这一句
        }
        const int nBarX = kLabelW;                                          // 20261010 ZJH 横条区起点
        const int nBarW = std::max(40, width() - kLabelW - kTimeW - 8);     // 20261010 ZJH 横条区宽
        // 20261010 ZJH 逐行画
        for (int i = 0; i < m_vecBars.size(); ++i) {
            const AsmTimelineBar& b = m_vecBars.at(i);   // 20261010 ZJH 这一条
            const int nY = 4 + i * kRowH;                // 20261010 ZJH 行顶
            // 20261010 ZJH 标签：子步缩进、次要色
            p.setPen(b.bSub ? t.colorTextDim : t.colorText);
            // 20261031 ZJH 标签区：子步往右缩进，宽度相应扣掉
            const QRect rcLabel(b.bSub ? 6 + kSubIndent : 6, nY, kLabelW - 12 - (b.bSub ? kSubIndent : 0), kRowH);
            p.drawText(rcLabel, Qt::AlignLeft | Qt::AlignVCenter, fontMetrics().elidedText(b.strLabel, Qt::ElideRight, rcLabel.width()));  // 20261031 ZJH 标签放不下时末尾省略
            // 20261010 ZJH 横条：起点与长度按满刻度折算，太短的至少 2 px 看得见
            const double dK = static_cast<double>(nBarW) / static_cast<double>(m_nSpanUs);   // 20261010 ZJH 像素 / 微秒
            const int nX0 = nBarX + static_cast<int>(static_cast<double>(b.nStartUs) * dK);    // 20261010 ZJH 起点
            const int nW = std::max(2, static_cast<int>(static_cast<double>(b.nUs) * dK));     // 20261010 ZJH 长度
            QColor col = toneColor(b.eTone);                  // 20261010 ZJH 语气色
            if (b.bSub) col.setAlpha(170);                    // 20261010 ZJH 子步淡一点
            p.fillRect(QRect(nX0, nY + 5, nW, kRowH - 10), col);  // 20261031 ZJH 画横条（上下各留 5 像素空隙）
            // 20261010 ZJH 耗时文字：横条右边
            p.setPen(t.colorTextDim);
            p.drawText(QRect(nBarX + nBarW + 6, nY, kTimeW, kRowH), Qt::AlignLeft | Qt::AlignVCenter, asmUsText(b.nUs));  // 20261031 ZJH 耗时文字写在横条区右边
        }
    }

    // 20261010 ZJH 悬停：哪一行就给那一条的说明
    bool event(QEvent* pEvent) override {
        if (pEvent->type() == QEvent::ToolTip) {                    // 20261031 ZJH 只处理悬停说明事件
            const auto* pHelp = static_cast<QHelpEvent*>(pEvent);   // 20261010 ZJH 悬停事件
            const int nRow = (pHelp->pos().y() - 4) / kRowH;        // 20261010 ZJH 第几行
            // 20261010 ZJH 落在某一行上：显示它的说明；否则收起
            if (nRow >= 0 && nRow < m_vecBars.size() && !m_vecBars.at(nRow).strNote.isEmpty()) {
                setToolTip(m_vecBars.at(nRow).strNote);             // 20261031 ZJH 悬停说明 = 这一条的说明
            } else {  // 20261031 ZJH 不在任何一行上、或这条没说明
                setToolTip(QString());   // 20261031 ZJH 清掉悬停说明，不弹
            }
        }
        return QWidget::event(pEvent);   // 20261010 ZJH 其余照常
    }

private:
    QVector<AsmTimelineBar> m_vecBars;   // 20261010 ZJH 当前的条
    qint64 m_nSpanUs = 1;                // 20261010 ZJH 满刻度（微秒）
};

// 20261031 ZJH 构造：左边触发列表、右边一句话加时间轴
AsmTracePanel::AsmTracePanel(QWidget* pParent) : QWidget(pParent) {
    auto* pLayout = new QHBoxLayout(this);   // 20261010 ZJH 左列表、右时间轴
    pLayout->setContentsMargins(uniformMargins(uiTokens().nSpace2));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(6, 6, 6, 6)
    pLayout->setSpacing(uiTokens().nSpace2);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(8)
    // 20261010 ZJH 左边列表：五列，最新在上
    m_pList = new QTreeWidget(this);
    m_pList->setColumnCount(5);                // 20261031 ZJH 五列：时刻 / 动作 / 来源 / 结果 / 耗时
    m_pList->setHeaderLabels({tr("时刻"), tr("动作"), tr("来源"), tr("结果"), tr("耗时")});  // 20261031 ZJH 表头文字
    m_pList->setRootIsDecorated(false);                                         // 20261010 ZJH 平铺，不要展开箭头
    m_pList->setUniformRowHeights(true);                                        // 20261010 ZJH 行高一致（快）
    m_pList->setSelectionMode(QAbstractItemView::SingleSelection);              // 20261010 ZJH 一次看一条
    m_pList->header()->setSectionResizeMode(QHeaderView::Interactive);          // 20261010 ZJH 列宽固定量一次（别用 ResizeToContents，见 memory）
    m_pList->header()->setStretchLastSection(true);                             // 20261010 ZJH 耗时列吃剩余
    m_pList->setColumnWidth(0, 72);                                             // 20261010 ZJH 时刻
    m_pList->setColumnWidth(1, 64);                                             // 20261010 ZJH 动作
    m_pList->setColumnWidth(2, 52);                                             // 20261010 ZJH 来源
    m_pList->setColumnWidth(3, 64);                                             // 20261010 ZJH 结果
    connect(m_pList, &QTreeWidget::itemSelectionChanged, this, &AsmTracePanel::onSelectionChanged);   // 20261010 ZJH 点行 → 画时间轴
    pLayout->addWidget(m_pList, 2);           // 20261031 ZJH 列表占左边，按 2 份分宽
    // 20261010 ZJH 右边：一句话 + 时间轴（竖着滚）
    auto* pRight = new QVBoxLayout();
    pRight->setSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(4)
    m_pSummary = new ElidedChip(this);        // 20261031 ZJH 右上一句话（装运行时文字，会让路）
    pRight->addWidget(m_pSummary);            // 20261031 ZJH 摆在时间轴上方
    m_pScroll = new QScrollArea(this);        // 20261031 ZJH 时间轴的滚动区（条多时竖着滚）
    m_pScroll->setWidgetResizable(true);                                        // 20261010 ZJH 时间轴宽度跟滚动区
    m_pScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);           // 20261010 ZJH 横向按宽度折算，不要横滚
    m_pTimeline = new AsmTimelineView(m_pScroll);  // 20261031 ZJH 时间轴挂在滚动区里
    m_pScroll->setWidget(m_pTimeline);             // 20261031 ZJH 交给滚动区托管
    pRight->addWidget(m_pScroll, 1);               // 20261031 ZJH 滚动区吃右边剩下的高度
    pLayout->addLayout(pRight, 3);                 // 20261031 ZJH 右边按 3 份分宽
    showEntry(-1);   // 20261010 ZJH 初始：没有选中
}

// 20261031 ZJH 清空：换工位、钩子没接时用
void AsmTracePanel::clear() {
    m_vecEntries.clear();   // 20261010 ZJH 丢快照
    m_bFilling = true;      // 20261010 ZJH 程序化清空不算用户操作
    m_pList->clear();       // 20261031 ZJH 列表清空（途中的选中变化被标志挡住）
    m_bFilling = false;     // 20261031 ZJH 程序化清空结束
    showEntry(-1);          // 20261010 ZJH 时间轴清空
}

// 20261031 ZJH 换一份追踪快照，按跟随规则保持或跟到最新的选中
void AsmTracePanel::setEntries(const QVector<assembly::AsmTraceEntry>& vecEntries) {
    // 20261010 ZJH 记下原来选着哪一次、是不是最新那一条（跟随规则见头文件）
    const quint64 nWasSel = selectedRunSeq();                                          // 20261010 ZJH 原选中
    const bool bFollow = (nWasSel == 0) || m_vecEntries.isEmpty() || nWasSel == m_vecEntries.last().nRunSeq;   // 20261010 ZJH 跟随最新
    m_vecEntries = vecEntries;   // 20261010 ZJH 换快照
    m_bFilling = true;           // 20261010 ZJH 下面的清空与选中都是程序化的
    m_pList->clear();            // 20261031 ZJH 清空列表重填（途中的选中变化被标志挡住）
    const qreal dDpr = devicePixelRatioF();   // 20261010 ZJH 圆点按本控件所在屏的缩放画
    QTreeWidgetItem* pSelect = nullptr;       // 20261010 ZJH 要选中的那一行
    // 20261010 ZJH 最新在上：倒着加
    for (int i = static_cast<int>(m_vecEntries.size()) - 1; i >= 0; --i) {
        const assembly::AsmTraceEntry& e = m_vecEntries.at(i);   // 20261010 ZJH 这一次
        const AsmTraceListRow r = asmTraceListRow(e);             // 20261010 ZJH 这一行的文字
        auto* pItem = new QTreeWidgetItem(m_pList, {r.strTime, r.strAction, r.strSource, r.strResult, r.strCost});  // 20261031 ZJH 一行五列，文字由 asmTraceListRow 出
        pItem->setData(0, Qt::UserRole, i);                       // 20261010 ZJH 记快照下标
        pItem->setForeground(3, toneColor(r.eTone));              // 20261010 ZJH 结果列语气色
        pItem->setIcon(3, dotIcon(toneColor(r.eTone), dDpr));     // 20261010 ZJH 选中行也看得出语气
        // 20261010 ZJH 选中：跟随时选最新；否则选回原来那一次
        if (bFollow ? (i == static_cast<int>(m_vecEntries.size()) - 1) : (e.nRunSeq == nWasSel)) pSelect = pItem;
    }
    if (pSelect) m_pList->setCurrentItem(pSelect);   // 20261010 ZJH 选上
    m_bFilling = false;     // 20261031 ZJH 程序化填表结束
    onSelectionChanged();   // 20261010 ZJH 按选中摆时间轴（程序化填完统一摆一次）
}

// 20261031 ZJH 列表选中变了：按选中那一行的快照下标摆时间轴
void AsmTracePanel::onSelectionChanged() {
    if (m_bFilling) return;   // 20261010 ZJH 程序化填列表途中：等填完统一摆
    const QList<QTreeWidgetItem*> lst = m_pList->selectedItems();   // 20261010 ZJH 选中的行
    showEntry(lst.isEmpty() ? -1 : lst.first()->data(0, Qt::UserRole).toInt());   // 20261010 ZJH 没选 = 清空
}

// 20261031 ZJH 按快照下标摆时间轴与上方一句话（越界 = 清空）
void AsmTracePanel::showEntry(int nIndex) {
    // 20261010 ZJH 下标越界（含 -1）：清空
    if (nIndex < 0 || nIndex >= m_vecEntries.size()) {
        m_pSummary->setChipText(m_vecEntries.isEmpty() ? tr("还没有触发：在阶段板上按一个动作，这里记下它走过的工步")  // 20261031 ZJH 有没有触发过，说法不同
                                                       : tr("选中左边一次触发看它的时间轴"));
        m_pTimeline->setBars({}, 1);  // 20261031 ZJH 时间轴清空（满刻度给 1 防除零）
        return;                       // 20261031 ZJH 清空完就结束
    }
    const assembly::AsmTraceEntry& e = m_vecEntries.at(nIndex);   // 20261010 ZJH 这一次
    qint64 nSpan = 0;                                              // 20261010 ZJH 满刻度
    const QVector<AsmTimelineBar> vec = asmTimelineBars(e, &nSpan);  // 20261031 ZJH 算这一次的各条与满刻度
    const AsmTraceListRow r = asmTraceListRow(e);                  // 20261010 ZJH 摘要用同一份文字
    // 20261010 ZJH 一句话：#轮次 动作（来源）· 结果 · 耗时 · 品种 · 结论
    QString str = tr("#%1 %2（%3）· %4 · %5").arg(e.nRunSeq).arg(r.strAction, r.strSource, r.strResult, r.strCost);
    if (!e.strProduct.isEmpty()) str += QStringLiteral(" · ") + e.strProduct;   // 20261010 ZJH 品种
    if (!e.strSummary.isEmpty()) str += QStringLiteral(" · ") + e.strSummary;   // 20261010 ZJH 第一个出错的节点
    m_pSummary->setChipText(str);                // 20261031 ZJH 摆上这一句
    m_pSummary->setToolTip(str);                 // 20261010 ZJH 窄了被省略时悬停看全文
    m_pTimeline->setBars(vec, nSpan);            // 20261031 ZJH 时间轴换上这一组条
}

int AsmTracePanel::entryCount() const { return m_pList->topLevelItemCount(); }   // 20261010 ZJH 列表行数

// 20261031 ZJH 选中那一次的轮次号（0 = 没选）
quint64 AsmTracePanel::selectedRunSeq() const {
    const QList<QTreeWidgetItem*> lst = m_pList->selectedItems();   // 20261010 ZJH 选中的行
    if (lst.isEmpty()) return 0;                                      // 20261010 ZJH 没选
    const int n = lst.first()->data(0, Qt::UserRole).toInt();         // 20261010 ZJH 快照下标
    return (n >= 0 && n < m_vecEntries.size()) ? m_vecEntries.at(n).nRunSeq : 0;   // 20261010 ZJH 轮次号
}

int AsmTracePanel::timelineBarCount() const { return m_pTimeline->barCount(); }   // 20261010 ZJH 条数

QString AsmTracePanel::summaryText() const { return m_pSummary->chipText(); }     // 20261010 ZJH 全文

// 20261031 ZJH 选第 nRow 行（0 = 最新），越界返回假
bool AsmTracePanel::selectRow(int nRow) {
    QTreeWidgetItem* pItem = m_pList->topLevelItem(nRow);   // 20261010 ZJH 第 nRow 行
    if (!pItem) return false;                               // 20261010 ZJH 越界
    m_pList->setCurrentItem(pItem);                         // 20261010 ZJH 与用户点行同一条路（发 itemSelectionChanged）
    return true;  // 20261031 ZJH 选上了
}

// 20261031 ZJH 按轮次号选中那一次，列表里没有返回假
bool AsmTracePanel::selectRunSeq(quint64 nRunSeq) {
    for (int i = 0; i < m_pList->topLevelItemCount(); ++i) {   // 20261011 ZJH Q3-T5 逐行找轮次号对得上的那一次
        QTreeWidgetItem* pItem = m_pList->topLevelItem(i);         // 20261031 ZJH 第 i 行
        const int nIndex = pItem->data(0, Qt::UserRole).toInt();   // 20261011 ZJH 快照下标
        if (nIndex >= 0 && nIndex < m_vecEntries.size() && m_vecEntries.at(nIndex).nRunSeq == nRunSeq) {  // 20261031 ZJH 下标有效且轮次号对上
            m_pList->setCurrentItem(pItem);   // 20261011 ZJH 与用户点行同一条路（之后的刷新按「选回原来那一次」保持）
            return true;                      // 20261031 ZJH 找到并选上
        }
    }
    return false;   // 20261011 ZJH 列表里没有（追踪环已经滚掉它，或还没取到）
}

}  // namespace quartz::ui
