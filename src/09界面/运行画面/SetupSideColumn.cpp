// 20261103 ZJH S1a 调机态整页右栏（见头文件）
#include "SetupSideColumn.h"
#include "DotIcon.h"         // 20261103 ZJH 成没成的圆点图标（选中行不吃字色）
#include "SideParamPanel.h"  // 20261104 ZJH P2a：上块的参数面板（标题跟着它摆着的工具）
#include "IconNames.h"       // 20261103 ZJH 上块标题条的图标名
#include "RunSummary.h"      // 20261103 ZJH resultToneColor：颜色档 → 字色（与流程清单同一份）
#include "Theme.h"           // 20261103 ZJH 主题令牌（字色、区块缝）
#include "ThemedWidgets.h"   // 20261103 ZJH 区块标题条
#include "UiMetrics.h"       // 20261103 ZJH 边距取刻度令牌

#include <QCoreApplication>  // 20261103 ZJH 纯函数里的界面文字走翻译
#include <QEvent>            // 20261104 ZJH P2a：滚动区内容的布局请求
#include <QFont>             // 20261103 ZJH 工位判定那一行加粗
#include <QHeaderView>
#include <QLabel>           // 20261104 ZJH P2b：步骤页开着时上块的那一句
#include <QScrollArea>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QVBoxLayout>
#include <QVariant>          // 20261103 ZJH 工具行清掉字体角色
#include <algorithm>         // 20261104 ZJH P2a：std::max

namespace quartz::ui {

namespace {
constexpr int kColName = 0;     // 20261103 ZJH 第一列：工具名（行首圆点 = 成没成）
constexpr int kColResult = 1;   // 20261103 ZJH 第二列：一行结果
constexpr int kColTime = 2;     // 20261103 ZJH 第三列：耗时
}  // namespace

// 20261103 ZJH 全站每个工具一行 + 工位判定（口径见头文件）
QVector<RecentRunRow> recentRunRows(const vision::Flow& flow, const QVector<vision::NodeBrief>& vecBriefs, bool bHaveRun) {
    // 20261103 ZJH 与流程清单同一份行表（拓扑序、按名字合并简报）；没跑过就一份简报都不认
    const QVector<FlowListRow> vecList = flowListRows(flow, bHaveRun ? vecBriefs : QVector<vision::NodeBrief>{});
    QVector<RecentRunRow> vecOut;   // 20261103 ZJH 交回的行
    vecOut.reserve(vecList.size() + 1);   // 20261103 ZJH 工具数 + 工位判定
    int nBad = 0;       // 20261103 ZJH 要人管的工具数（红 / 琥珀）
    int nRan = 0;       // 20261103 ZJH 这一轮有结论的工具数（0 = 还没跑）
    qint64 nSumUs = 0;  // 20261103 ZJH 这一轮真跑了的耗时合计（跳过的不算）
    for (const FlowListRow& r : vecList) {   // 20261103 ZJH 逐个工具一行
        RecentRunRow row;                     // 20261103 ZJH 这一行
        row.strNode = r.strName;              // 20261103 ZJH 工具名（点它选中的就是它）
        row.strName = r.strName;              // 20261103 ZJH 第一列写工具名
        // 20261103 ZJH 结果：与流程清单逐字一样；要人管的补上为什么（20261104 ZJH S2：这条口径收进 flowRowLineText，清单行的「一行结果」同一份）
        row.strResult = flowRowLineText(r);
        row.strTime = flowRowTimeText(r);     // 20261103 ZJH 耗时：同上
        row.tone = flowRowResultTone(r);      // 20261103 ZJH 成没成：同上
        if (r.bHasResult) ++nRan;             // 20261103 ZJH 有结论
        if (row.tone == ResultTone::Ng || row.tone == ResultTone::Warn) ++nBad;   // 20261103 ZJH 没过（超差 / 没量出来 / 超时）
        if (r.bHasResult && r.status != abi::ToolStatus::Skipped) nSumUs += r.nUs;   // 20261103 ZJH 真跑了的才算进合计
        vecOut.push_back(row);                // 20261103 ZJH 收下
    }
    RecentRunRow st;          // 20261103 ZJH 最后一行：工位判定
    st.bStation = true;       // 20261103 ZJH 标成工位判定（点它不选工具）
    st.strName = QCoreApplication::translate("quartz::ui::SetupSideColumn", "工位判定");   // 20261103 ZJH 第一列
    if (!bHaveRun || nRan == 0) {   // 20261103 ZJH 还没跑过 / 这一轮一个都没跑到
        st.strResult = QCoreApplication::translate("quartz::ui::SetupSideColumn", "还没跑");   // 20261103 ZJH 没有判定可说
        st.strTime = QStringLiteral("—");   // 20261103 ZJH 没有合计
        st.tone = ResultTone::Dim;          // 20261103 ZJH 次要色
    } else {
        st.strTime = nodeTimeText(nSumUs, -1);   // 20261103 ZJH 合计（同流程清单的写法「12.3 ms」）
        if (nBad > 0) {                          // 20261103 ZJH 有没过的
            st.strResult = QCoreApplication::translate("quartz::ui::SetupSideColumn", "NG · %1 个工具没过").arg(nBad);
            st.tone = ResultTone::Ng;            // 20261103 ZJH 红
        } else {                                 // 20261103 ZJH 都没事
            st.strResult = QStringLiteral("OK");   // 20261103 ZJH 与工具行同一个词
            st.tone = ResultTone::Ok;            // 20261103 ZJH 绿
        }
    }
    vecOut.push_back(st);   // 20261103 ZJH 收下
    return vecOut;          // 20261103 ZJH 交回
}

// 20261103 ZJH 构造：三列表，整行选、不可编辑，表头不随内容量宽（逐项写字时 ResizeToContents 会整表重摆）
RecentRunList::RecentRunList(QWidget* pParent) : QWidget(pParent) {
    auto* pL = new QVBoxLayout(this);    // 20261103 ZJH 竖排：只有一张表
    pL->setContentsMargins(0, 0, 0, 0);  // 20261103 ZJH 贴边（页签页自己有边框）
    pL->setSpacing(0);                   // 20261103 ZJH 不留缝
    m_pTable = new QTableWidget(0, 3, this);   // 20261103 ZJH 三列：工具 / 结果 / 耗时
    m_pTable->setObjectName(QStringLiteral("recentRuns"));   // 20261103 ZJH 用例按名字找
    m_pTable->setHorizontalHeaderLabels({tr("工具"), tr("结果"), tr("耗时")});   // 20261103 ZJH 表头
    m_pTable->verticalHeader()->hide();                                   // 20261103 ZJH 不要行号
    m_pTable->setEditTriggers(QAbstractItemView::NoEditTriggers);         // 20261103 ZJH 只看不改
    m_pTable->setSelectionBehavior(QAbstractItemView::SelectRows);        // 20261103 ZJH 点一格选整行
    m_pTable->setSelectionMode(QAbstractItemView::SingleSelection);       // 20261103 ZJH 一次一行
    m_pTable->setWordWrap(false);                                         // 20261103 ZJH 一行结果不折行（长的省略，全文在悬停）
    m_pTable->setTextElideMode(Qt::ElideRight);                           // 20261103 ZJH 放不下从右边省略
    QHeaderView* pHead = m_pTable->horizontalHeader();                    // 20261103 ZJH 横表头
    pHead->setSectionResizeMode(kColName, QHeaderView::Stretch);          // 20261103 ZJH 工具名与结果两列分剩下的宽
    pHead->setSectionResizeMode(kColResult, QHeaderView::Stretch);        // 20261103 ZJH 同上
    pHead->setSectionResizeMode(kColTime, QHeaderView::Interactive);      // 20261103 ZJH 耗时列定宽（人可以拖）
    pHead->setStretchLastSection(false);                                  // 20261103 ZJH 最后一列不自动吃宽
    pHead->resizeSection(kColTime, m_pTable->fontMetrics().horizontalAdvance(QStringLiteral("999.9 ms")) + uiTokens().nSpace3);   // i18n: skip（量宽）
    m_pTable->setToolTip(tr("这一轮全站每个工具的结果；每改一次参数当场重算，这里跟着变。点一行跳到那个工具"));   // 20261103 ZJH 原型里那句说明收进悬停
    pL->addWidget(m_pTable, 1);   // 20261103 ZJH 表吃满
    // 20261103 ZJH 认 cellClicked（只由用户点击触发）：程序化 setCurrentNode 不发，重建时不会误切工具
    connect(m_pTable, &QTableWidget::cellClicked, this, [this](int nRow, int) { clickRow(nRow); });
    // 20261103 ZJH 换主题：圆点与字色跟着换
    connect(&Theme::instance(), &Theme::changed, this, [this] {
        for (int i = 0; i < static_cast<int>(m_vecRows.size()); ++i) fillRow(i);   // 20261103 ZJH 逐行重写
    });
}

// 20261103 ZJH 换数据：工具名与个数不变只改字（不动选中、不重建）；变了整表重建
void RecentRunList::setRun(const vision::Flow& flow, const QVector<vision::NodeBrief>& vecBriefs, bool bHaveRun) {
    const QVector<RecentRunRow> vecNew = recentRunRows(flow, vecBriefs, bHaveRun);   // 20261103 ZJH 这一份行
    bool bSameShape = vecNew.size() == m_vecRows.size();   // 20261103 ZJH 行数一样才可能只改字
    for (qsizetype i = 0; bSameShape && i < vecNew.size(); ++i) {   // 20261103 ZJH 逐行比工具名
        bSameShape = vecNew.at(i).strNode == m_vecRows.at(i).strNode && vecNew.at(i).bStation == m_vecRows.at(i).bStation;   // 20261103 ZJH 同一个工具
    }
    m_vecRows = vecNew;   // 20261103 ZJH 换上
    if (!bSameShape) {    // 20261103 ZJH 加 / 删 / 改名 / 换工位：整表重建
        rebuildRows();
        return;
    }
    for (int i = 0; i < static_cast<int>(m_vecRows.size()); ++i) fillRow(i);   // 20261103 ZJH 只改字与圆点
}

// 20261103 ZJH 程序化选中：记下（重建后照样选回），表里有这一行就选它
void RecentRunList::setCurrentNode(const QString& strNode) {
    m_strCurrent = strNode;                  // 20261103 ZJH 记下
    if (!strNode.isEmpty() && selectedNode() == strNode) return;   // 20261103 ZJH 已经选着它：不再选一遍（选中会把表滚回那一行，人往下翻着看时别拽回来）
    const QSignalBlocker block(m_pTable);    // 20261103 ZJH 不发选择信号
    for (int i = 0; i < static_cast<int>(m_vecRows.size()); ++i) {   // 20261103 ZJH 找这个工具那一行
        if (!strNode.isEmpty() && !m_vecRows.at(i).bStation && m_vecRows.at(i).strNode == strNode) {
            m_pTable->selectRow(i);          // 20261103 ZJH 选中
            return;                          // 20261103 ZJH 选上了
        }
    }
    m_pTable->clearSelection();              // 20261103 ZJH 没有这一行：不选
}

// 20261103 ZJH 用例口：某一行的数据
RecentRunRow RecentRunList::row(int nRow) const {
    return nRow >= 0 && nRow < static_cast<int>(m_vecRows.size()) ? m_vecRows.at(nRow) : RecentRunRow{};   // 20261103 ZJH 越界交空行
}

// 20261103 ZJH 用例口：此刻选中那一行的工具
QString RecentRunList::selectedNode() const {
    const QList<QTableWidgetSelectionRange> lst = m_pTable->selectedRanges();   // 20261103 ZJH 选中的范围（单选整行：最多一段）
    if (lst.isEmpty()) return QString();                                        // 20261103 ZJH 没选
    return row(lst.first().topRow()).strNode;                                   // 20261103 ZJH 那一行的工具（工位判定那一行 = 空）
}

// 20261103 ZJH 点一行（鼠标与用例同一条路）：工具行报给宿主
bool RecentRunList::clickRow(int nRow) {
    const RecentRunRow r = row(nRow);                        // 20261103 ZJH 那一行
    if (r.bStation || r.strNode.isEmpty()) return false;     // 20261103 ZJH 工位判定那一行 / 越界：不是工具
    emit nodeActivated(r.strNode);                           // 20261103 ZJH 宿主让编辑器选中它（选中变了再回来 setCurrentNode）
    return true;                                             // 20261103 ZJH 报了
}

// 20261103 ZJH 整表重建（行数 = m_vecRows），重建后按记下的当前工具选回
void RecentRunList::rebuildRows() {
    const QSignalBlocker block(m_pTable);   // 20261103 ZJH 重建期间不发信号
    m_pTable->setRowCount(static_cast<int>(m_vecRows.size()));   // 20261103 ZJH 行数
    for (int i = 0; i < static_cast<int>(m_vecRows.size()); ++i) fillRow(i);   // 20261103 ZJH 逐行写
    setCurrentNode(m_strCurrent);           // 20261103 ZJH 选回
}

// 20261103 ZJH 写一行：工具名带圆点、结果按档上色（工位判定那一行加粗）、悬停是全文
void RecentRunList::fillRow(int nRow) {
    const RecentRunRow& r = m_vecRows.at(nRow);             // 20261103 ZJH 这一行
    const ThemeTokens& t = Theme::instance().tokens();      // 20261103 ZJH 主题令牌
    auto fnItem = [this, nRow](int nCol) {                  // 20261103 ZJH 取或建这一格
        QTableWidgetItem* p = m_pTable->item(nRow, nCol);   // 20261103 ZJH 已有的格
        if (!p) {                                           // 20261103 ZJH 没有：建一格
            p = new QTableWidgetItem();
            m_pTable->setItem(nRow, nCol, p);               // 20261103 ZJH 交给表
        }
        return p;                                           // 20261103 ZJH 交回
    };
    QTableWidgetItem* pName = fnItem(kColName);             // 20261103 ZJH 工具名格
    pName->setText(r.strName);                              // 20261103 ZJH 工具名 / 「工位判定」
    pName->setIcon(dotIcon(resultToneColor(r.tone, t), m_pTable->devicePixelRatioF()));   // 20261103 ZJH 成没成的圆点（选中行也看得见）
    pName->setToolTip(r.strName);                           // 20261103 ZJH 名字长了省略：悬停看全名
    QTableWidgetItem* pResult = fnItem(kColResult);         // 20261103 ZJH 结果格
    pResult->setText(r.strResult);                          // 20261103 ZJH 一行结果
    pResult->setForeground(resultToneColor(r.tone, t));     // 20261103 ZJH 按档上色（同流程清单结果列）
    pResult->setToolTip(r.strResult);                       // 20261103 ZJH 省略了也看得全
    QTableWidgetItem* pTime = fnItem(kColTime);             // 20261103 ZJH 耗时格
    pTime->setText(r.strTime);                              // 20261103 ZJH 耗时
    pTime->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);   // 20261103 ZJH 数字右对齐
    QFont fontBold = m_pTable->font();                      // 20261103 ZJH 工位判定那一行加粗（与工具行分开），字号跟着表
    fontBold.setBold(true);                                 // 20261103 ZJH 粗
    for (QTableWidgetItem* p : {pName, pResult, pTime}) {   // 20261103 ZJH 三格同字重
        if (r.bStation) p->setFont(fontBold);               // 20261103 ZJH 工位判定那一行：粗
        else p->setData(Qt::FontRole, QVariant());          // 20261103 ZJH 工具行：不钉字体，跟着表（换字号 / 主题照样生效）
    }
}

// 20261103 ZJH 构造：上块（标题条 + 滚动区，缺省藏）在上、下块在下；两块之间留区块缝（同网格的缝）
SetupSideColumn::SetupSideColumn(QWidget* pParent) : QWidget(pParent) {
    setObjectName(QStringLiteral("setupSideColumn"));   // 20261103 ZJH 用例按名字找
    auto* pL = new QVBoxLayout(this);                   // 20261103 ZJH 竖排：上块、下块
    pL->setContentsMargins(0, 0, 0, 0);                 // 20261103 ZJH 贴边（网格自己留缝）
    pL->setSpacing(Theme::instance().tokens().nRegionGapPx);   // 20261103 ZJH 两块之间 8 px（同网格区块缝）
    m_pParamBox = new QWidget(this);                    // 20261103 ZJH 上块
    m_pParamBox->setObjectName(QStringLiteral("sideParams"));   // 20261103 ZJH 用例按名字找
    auto* pParamL = new QVBoxLayout(m_pParamBox);       // 20261103 ZJH 上块竖排：标题条、滚动区
    pParamL->setContentsMargins(0, 0, 0, 0);            // 20261103 ZJH 标题条贴边
    pParamL->setSpacing(0);                             // 20261103 ZJH 标题条与内容之间不留缝
    m_pParamHeader = new RegionHeader(QString::fromLatin1(icons::kSettings), tr("参数"), m_pParamBox);   // 20261103 ZJH 28 px 区块标题条
    pParamL->addWidget(m_pParamHeader);                 // 20261103 ZJH 标题条在最上
    m_pParamScroll = new QScrollArea(m_pParamBox);      // 20261103 ZJH 滚动区：相机多了、右栏窄了都不撑窗口
    m_pParamScroll->setWidgetResizable(true);           // 20261103 ZJH 内容随宽度伸缩
    m_pParamScroll->setFrameShape(QFrame::NoFrame);     // 20261103 ZJH 不画边框
    auto* pBody = new QWidget();                        // 20261103 ZJH 滚动区内容
    m_pParamBody = pBody;                               // 20261104 ZJH P2a：记下（量内容高度）
    m_pParamBodyL = new QVBoxLayout(pBody);             // 20261103 ZJH 竖排：参数面板、弹簧
    m_pParamBodyL->setContentsMargins(0, 0, 0, 0);      // 20261103 ZJH 贴边（参数面板自己留边）
    m_pParamBodyL->setSpacing(0);                       // 20261103 ZJH 不留缝
    // 20261104 ZJH P2b：步骤页（判定 / 输出 / 运行）开着时露的一句（原型 paramsHtml：这一步没有工具参数）；缺省藏，参数面板插在它前面
    m_pStepNote = new QLabel(pBody);
    m_pStepNote->setObjectName(QStringLiteral("sideStepNote"));   // 20261104 ZJH 用例按名字找
    m_pStepNote->setWordWrap(true);                               // 20261104 ZJH 右栏窄：折行
    m_pStepNote->setContentsMargins(hvMargins(uiTokens().nSpace3, uiTokens().nSpace2));   // 20261104 ZJH 左右 12、上下 8
    applyFontRole(m_pStepNote, FontRole::Caption);                // 20261104 ZJH 辅助字号（原型 .dim）
    m_pStepNote->hide();                                          // 20261104 ZJH 缺省藏
    m_pParamBodyL->addWidget(m_pStepNote);                        // 20261104 ZJH 放进滚动区内容
    m_pParamBodyL->addStretch(1);                       // 20261103 ZJH 内容少时靠上
    m_pParamScroll->setWidget(pBody);                   // 20261103 ZJH 交给滚动区
    m_pParamScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);   // 20261104 ZJH P2a：只竖着滚（行都按右栏宽摆，不横着拖）
    pParamL->addWidget(m_pParamScroll, 1);              // 20261103 ZJH 滚动区吃满上块
    m_pParamBox->hide();                                // 20261103 ZJH 缺省藏（20261104 ZJH P2a：给了参数面板就一直露）
    // 20261104 ZJH P2a：上块最多约占 60%（与下块 3 : 2 分高），内容少时按内容（fitParamHeight 设高度上限，多出来的给下块）
    pL->addWidget(m_pParamBox, 3);
    m_pLowerHost = new QWidget(this);                   // 20261103 ZJH 下块
    m_pLowerHost->setObjectName(QStringLiteral("sideLower"));   // 20261103 ZJH 用例按名字找
    auto* pLowL = new QVBoxLayout(m_pLowerHost);        // 20261103 ZJH 竖排：只放宿主交来的说明栏
    pLowL->setContentsMargins(0, 0, 0, 0);              // 20261103 ZJH 贴边
    pLowL->setSpacing(0);                               // 20261103 ZJH 不留缝
    // 20261104 ZJH P2a：下块至少露得出页签条 + 四五行（上块内容再多也不把它挤没）
    m_pLowerHost->setMinimumHeight(Theme::instance().tokens().nRegionHeaderPx + (fontMetrics().height() + uiTokens().nSpace2) * 5);
    pL->addWidget(m_pLowerHost, 2);                     // 20261103 ZJH 下块约 40%；上块内容少时多出来的都给它
    pBody->installEventFilter(this);                    // 20261104 ZJH P2a：内容变了（布局请求 / 宽度变了）上块高度上限跟着
    m_pRecent = new RecentRunList(this);                // 20261103 ZJH 「最近一次」页（宿主挂到说明栏最前时换父）
    m_pRecent->hide();                                  // 20261103 ZJH 挂走之前藏着（不进任何布局，不会浮在左上角）
}

// 20261104 ZJH P2a：参数面板放进上块滚动区最前（弹簧前面）；之后上块一直露，标题跟着面板摆着的工具
void SetupSideColumn::setParamPanel(SideParamPanel* pPanel) {
    if (!pPanel || pPanel == m_pPanel) return;   // 20261104 ZJH 没给 / 已放过：不动
    m_pPanel = pPanel;                           // 20261104 ZJH 记下
    m_pParamBodyL->insertWidget(0, pPanel);      // 20261104 ZJH 换父进滚动区内容、排在弹簧前面（普通部件：图像源页与相机区随它一起，没有原生窗口）
    pPanel->show();                              // 20261104 ZJH 露出
    connect(pPanel, &SideParamPanel::shownNodeChanged, this, &SetupSideColumn::setParamTitle);   // 20261104 ZJH 换了工具：标题跟着
    setParamTitle(pPanel->model().bValid ? pPanel->model().strNode : QString());   // 20261104 ZJH 先按此刻摆着的写
    m_pParamBox->show();                         // 20261104 ZJH 上块露（没选工具时露「还没选工具」）
    fitParamHeight();                            // 20261104 ZJH 高度上限按内容
}

// 20261104 ZJH P2a：标题「参数 · <工具名>」（没选 = 「参数」）
void SetupSideColumn::setParamTitle(const QString& strTool) {
    m_strToolTitle = strTool;   // 20261104 ZJH P2b：记下（步骤页关了按它写回）
    if (!m_strStepNote.isEmpty()) return;   // 20261104 ZJH P2b：步骤页开着——标题只写「参数」，不跟工具
    m_pParamHeader->setTitle(strTool.isEmpty() ? tr("参数") : tr("参数 · %1").arg(strTool));   // 20261103 ZJH 标题带工具名
}

// 20261104 ZJH P2b：步骤页开着时上块只写一句（藏参数面板、标题「参数」）；空 = 换回工作区（参数面板、「参数 · <工具名>」回来）
void SetupSideColumn::setStepNote(const QString& strNote) {
    if (strNote == m_strStepNote) return;   // 20261104 ZJH 没变（反复摆不抖）
    m_strStepNote = strNote;                // 20261104 ZJH 记下
    const bool bOn = !strNote.isEmpty();    // 20261104 ZJH 步骤页开着
    m_pStepNote->setText(strNote);          // 20261104 ZJH 那一句
    m_pStepNote->setVisible(bOn);           // 20261104 ZJH 开着才露
    if (m_pPanel) m_pPanel->setVisible(!bOn);   // 20261104 ZJH 参数面板：开着藏、关了露（还在滚动区里，不换父）
    if (bOn) m_pParamHeader->setTitle(tr("参数"));   // 20261104 ZJH 标题不讲工具（原型 S.page 时「参数」后面不写工具名）
    else setParamTitle(m_strToolTitle);              // 20261104 ZJH 写回「参数 · <工具名>」
    fitParamHeight();                       // 20261104 ZJH 内容变了：上块高度上限跟着
}

// 20261104 ZJH P2a：上块高度上限 = 标题条 + 滚动区内容按此刻宽度要的高（内容少时不留白；内容多时伸缩比把上块卡在约 60%，滚动区自己滚）
void SetupSideColumn::fitParamHeight() {
    if (!m_pParamBody || !m_pParamScroll) return;   // 20261104 ZJH 还没建好
    const int nViewW = m_pParamScroll->viewport()->width();   // 20261104 ZJH 滚动区此刻的宽（内容按它折行）
    // 20261104 ZJH 内容要的高：能按宽算的（有折行的字）按宽算，算不了按尺寸提示
    const int nBodyH = (nViewW > 0 && m_pParamBody->hasHeightForWidth()) ? m_pParamBody->heightForWidth(nViewW) : m_pParamBody->sizeHint().height();
    const int nWant = m_pParamHeader->sizeHint().height() + std::max(0, nBodyH) + 2 * m_pParamScroll->frameWidth();   // 20261104 ZJH 标题条 + 内容 + 边框
    m_pParamBox->setMaximumHeight(std::max(nWant, m_pParamHeader->sizeHint().height()));   // 20261104 ZJH 上限（至少露得出标题条）
}

// 20261104 ZJH P2a：滚动区内容的布局请求 / 宽度变化——重算上块高度上限（设的值没变时 Qt 不再排布局，不会来回抖）
bool SetupSideColumn::eventFilter(QObject* pWatched, QEvent* pEvent) {
    if (pWatched == m_pParamBody && (pEvent->type() == QEvent::LayoutRequest || pEvent->type() == QEvent::Resize)) fitParamHeight();   // 20261104 ZJH 内容变了
    return QWidget::eventFilter(pWatched, pEvent);   // 20261104 ZJH 照常往下走
}

// 20261103 ZJH 下块：宿主交来的说明栏换父进来
void SetupSideColumn::setLowerWidget(QWidget* pLower) {
    if (!pLower) return;                                   // 20261103 ZJH 没给：不动
    QLayout* pLowL = m_pLowerHost->layout();               // 20261103 ZJH 下块的竖排
    if (pLowL->indexOf(pLower) < 0) pLowL->addWidget(pLower);   // 20261103 ZJH 不在这里才加（换父；收回工作区时布局项随换父自动摘掉）
    pLower->show();                                        // 20261103 ZJH 换父会藏起：重新露出
}

// 20261104 ZJH P3b：模板页交来的右栏放进上块滚动区最前（参数面板排在它下面）；给空 = 忘掉（模板页收回时自己换父走，布局里那一项随换父自动摘掉）
void SetupSideColumn::setTemplatePanel(QWidget* pPanel) {
    if (pPanel && pPanel == m_pTplPanel.data() && pPanel->parentWidget() == m_pParamBody) return;   // 20261104 ZJH 已经摆在这里：不动（反复摆不抖）
    m_pTplPanel = pPanel;                        // 20261104 ZJH 记下（空 = 忘掉）
    if (pPanel) {                                // 20261104 ZJH 给了一块
        m_pParamBodyL->insertWidget(0, pPanel);  // 20261104 ZJH 换父进滚动区内容、排在最前（普通部件，不含原生窗口）
        pPanel->show();                          // 20261104 ZJH 换父会藏起：重新露出
    }
    fitParamHeight();                            // 20261104 ZJH 内容变了：上块高度上限跟着
}

// 20261104 ZJH P3b：此刻摆在上块里的模板区——记下的那一块还住在滚动区内容里才算（已被模板页收回 / 删掉 = 空）
QWidget* SetupSideColumn::templatePanel() const {
    return (m_pTplPanel && m_pTplPanel->parentWidget() == m_pParamBody) ? m_pTplPanel.data() : nullptr;   // 20261104 ZJH 交回
}

}  // namespace quartz::ui
