// 20261109 ZJH CPK 统计 P3：统计页（见头文件）
#include "CpkStatsPage.h"
#include "BackgroundIo.h"       // 20261109 ZJH 后台读库线程
#include "CpkSettingsPanel.h"   // 20261109 ZJH CPK 设置（第三个实例）
#include "IconNames.h"          // 20261109 ZJH 图标名
#include "Icons.h"              // 20261109 ZJH themedIcon
#include "Solution.h"           // 20261109 ZJH 方案的工位、统计项、规格
#include "SpcChart.h"           // 20261109 ZJH 单值图 / 移动极差图
#include "SpcMath.h"            // 20261109 ZJH 限线（computeLimits）
#include "Theme.h"              // 20261109 ZJH 行的字色取主题令牌
#include "ThemedWidgets.h"      // 20261109 ZJH 空状态、ⓘ
#include "UiMetrics.h"          // 20261109 ZJH 边距 / 间隔取刻度令牌、字号角色

#include <QBrush>
#include <QComboBox>
#include <QCoreApplication>
#include <QDateTime>
#include <QDateTimeEdit>
#include <QDir>          // 20261109 ZJH P4：另存框的起始目录、提示行里的路径
#include <QFileDialog>   // 20261109 ZJH P4：系统另存框（不另弹自定义窗口）
#include <QFileInfo>     // 20261109 ZJH P4：记下导出的目录
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QStackedWidget>
#include <QTableWidget>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>   // 20261109 ZJH std::isfinite

namespace quartz::ui {

namespace {
constexpr int kColCount = 13;          // 20261109 ZJH 汇总表的列数（Column 的个数）
constexpr int kFilterColWidth = 240;   // 20261109 ZJH 左栏筛选的宽（放得下「近 7 天」与日期时刻框）

// 20261109 ZJH 一般数字：6 位有效（同页签）
QString numText(double d) { return QString::number(d, 'g', 6); }
// 20261109 ZJH 能力指数：两位小数；不显示的写「—」（同页签）
QString indexText(bool bHas, double d) { return bHas ? QString::number(d, 'f', 2) : QStringLiteral("—"); }
// 20261109 ZJH 时刻：月-日 时:分（说明行、截断提示）
QString tsText(qint64 nMs) { return QDateTime::fromMSecsSinceEpoch(nMs).toString(QStringLiteral("MM-dd HH:mm")); }
// 20261109 ZJH 一行左栏：小标题 + 控件竖排
void addFilterRow(QVBoxLayout* pLay, const QString& strLabel, QWidget* pField, QWidget* pParent) {
    auto* pLabel = new QLabel(strLabel, pParent);     // 20261109 ZJH 小标题
    applyFontRole(pLabel, FontRole::Caption);          // 20261109 ZJH 辅助字号
    pLay->addWidget(pLabel);                           // 20261109 ZJH 标题在上
    pLay->addWidget(pField);                           // 20261109 ZJH 控件在下
}
}   // namespace

// 20261109 ZJH 构造：顶行（返回、标题、ⓘ、撤销 / 重做）→ 左栏筛选 | 右边（说明行、提示行、汇总表、图、CPK 设置）
CpkStatsPage::CpkStatsPage(vision::Solution& sol, QWidget* pParent) : QWidget(pParent), m_sol(sol) {
    setObjectName(QStringLiteral("cpkStatsPage"));                    // 20261109 ZJH 用例按名字找
    auto* pRoot = new QVBoxLayout(this);                              // 20261109 ZJH 整页竖排
    pRoot->setContentsMargins(uniformMargins(uiTokens().nSpace3));    // 20261109 ZJH 四边 12（刻度令牌）
    pRoot->setSpacing(uiTokens().nSpace2);                            // 20261109 ZJH 行间 8
    // ---- 顶行 ----
    auto* pTop = new QHBoxLayout;                                     // 20261109 ZJH 顶行横排
    pTop->setContentsMargins(0, 0, 0, 0);                             // 20261109 ZJH 不留边
    pTop->setSpacing(uiTokens().nSpace2);                             // 20261109 ZJH 控件之间 8
    m_pBtnBack = new QPushButton(themedIcon(QString::fromLatin1(icons::kChevronLeft)), tr("返回"), this);   // 20261109 ZJH 「返回」（同系统设置页）
    m_pBtnBack->setObjectName(QStringLiteral("cpkStatsBack"));        // 20261109 ZJH 用例按名字找
    connect(m_pBtnBack, &QPushButton::clicked, this, &CpkStatsPage::backRequested);   // 20261109 ZJH 交给宿主收起
    pTop->addWidget(m_pBtnBack);                                      // 20261109 ZJH 最左
    auto* pTitle = new QLabel(tr("统计"), this);                      // 20261109 ZJH 页标题
    applyFontRole(pTitle, FontRole::Title);                           // 20261109 ZJH 标题字号
    pTop->addWidget(pTitle);                                          // 20261109 ZJH 返回右边
    // 20261109 ZJH 本页是什么、规格在哪改、撤销怎么走：收进标题后面的 ⓘ（不常驻一段说明）
    pTop->addWidget(new InfoTip(tr("查记录库里的历史件：按时间段、班次、配方、工位筛，算 Cp / Cpk / Pp / Ppk，画直方图与单值 / 移动极差图。"
                                   "统计项与本配方的规格在下面「CPK 统计项」里改：改了就生效、每一步都能撤销（生产态用本页右上的撤销 / 重做）"), this), 0, Qt::AlignVCenter);
    pTop->addStretch(1);                                              // 20261109 ZJH 余宽推开
    // 20261109 ZJH P4：「导出 CSV…」——一次写两份（汇总 + 明细），两态都露；置灰时悬停说原因（syncExportButton）
    m_pBtnExport = new QPushButton(themedIcon(QString::fromLatin1(icons::kExport)), tr("导出 CSV…"), this);
    m_pBtnExport->setObjectName(QStringLiteral("cpkStatsExport"));    // 20261109 ZJH 用例按名字找
    connect(m_pBtnExport, &QPushButton::clicked, this, &CpkStatsPage::onExportClicked);   // 20261109 ZJH 取快照 → 另存框 → 后台写
    pTop->addWidget(m_pBtnExport);                                    // 20261109 ZJH 右上，撤销 / 重做左边
    m_pBtnUndo = new QPushButton(themedIcon(QString::fromLatin1(icons::kUndo)), tr("撤销"), this);   // 20261109 ZJH 「撤销」（生产态才露：调机态用顶栏那一对）
    m_pBtnUndo->setObjectName(QStringLiteral("cpkStatsUndo"));        // 20261109 ZJH 用例按名字找
    connect(m_pBtnUndo, &QPushButton::clicked, this, [this] { emit undoRequested(true); });   // 20261109 ZJH 交宿主走顶栏同一条路
    pTop->addWidget(m_pBtnUndo);                                      // 20261109 ZJH 右上
    m_pBtnRedo = new QPushButton(themedIcon(QString::fromLatin1(icons::kRedo)), tr("重做"), this);   // 20261109 ZJH 「重做」
    m_pBtnRedo->setObjectName(QStringLiteral("cpkStatsRedo"));        // 20261109 ZJH 用例按名字找
    connect(m_pBtnRedo, &QPushButton::clicked, this, [this] { emit undoRequested(false); });   // 20261109 ZJH 同上
    pTop->addWidget(m_pBtnRedo);                                      // 20261109 ZJH 最右
    m_pBtnUndo->hide();                                               // 20261109 ZJH 宿主接上会话、生产态才露
    m_pBtnRedo->hide();                                               // 20261109 ZJH 同上
    pRoot->addLayout(pTop);                                           // 20261109 ZJH 顶行在最上
    // ---- 主体：左栏筛选 | 右边 ----
    auto* pBody = new QHBoxLayout;                                    // 20261109 ZJH 主体横排
    pBody->setContentsMargins(0, 0, 0, 0);                            // 20261109 ZJH 不留边
    pBody->setSpacing(uiTokens().nSpace3);                            // 20261109 ZJH 左右两栏之间 12
    auto* pLeft = new QWidget(this);                                  // 20261109 ZJH 左栏
    pLeft->setObjectName(QStringLiteral("cpkStatsFilters"));          // 20261109 ZJH 用例按名字找
    pLeft->setFixedWidth(kFilterColWidth);                            // 20261109 ZJH 定宽
    auto* pLeftLay = new QVBoxLayout(pLeft);                          // 20261109 ZJH 竖排
    pLeftLay->setContentsMargins(0, 0, 0, 0);                         // 20261109 ZJH 不留边
    pLeftLay->setSpacing(uiTokens().nSpace1);                         // 20261109 ZJH 行间 4
    m_pPeriod = new QComboBox(pLeft);                                 // 20261109 ZJH 时间段
    m_pPeriod->setObjectName(QStringLiteral("cpkStatsPeriod"));       // 20261109 ZJH 用例按名字找
    m_pPeriod->addItem(tr("今天"), static_cast<int>(CpkPeriod::Today));            // 20261109 ZJH 今天零点到此刻
    m_pPeriod->addItem(tr("本班"), static_cast<int>(CpkPeriod::Shift));            // 20261109 ZJH 此刻这一班开始到此刻
    m_pPeriod->addItem(tr("昨天"), static_cast<int>(CpkPeriod::Yesterday));        // 20261109 ZJH 昨天一整天
    m_pPeriod->addItem(tr("近 7 天"), static_cast<int>(CpkPeriod::Last7Days));     // 20261109 ZJH 6 天前零点到此刻
    m_pPeriod->addItem(tr("自定义"), static_cast<int>(CpkPeriod::Custom));         // 20261109 ZJH 自己填起止
    addFilterRow(pLeftLay, tr("时间段"), m_pPeriod, pLeft);           // 20261109 ZJH 第一项
    m_pCustomRow = new QWidget(pLeft);                                // 20261109 ZJH 自定义起止那一块
    auto* pCustomLay = new QVBoxLayout(m_pCustomRow);                 // 20261109 ZJH 竖排：起、止
    pCustomLay->setContentsMargins(0, 0, 0, 0);                       // 20261109 ZJH 不留边
    pCustomLay->setSpacing(uiTokens().nSpace1);                       // 20261109 ZJH 行间 4
    m_pFrom = new QDateTimeEdit(m_pCustomRow);                        // 20261109 ZJH 起
    m_pFrom->setObjectName(QStringLiteral("cpkStatsFrom"));           // 20261109 ZJH 用例按名字找
    m_pTo = new QDateTimeEdit(m_pCustomRow);                          // 20261109 ZJH 止
    m_pTo->setObjectName(QStringLiteral("cpkStatsTo"));               // 20261109 ZJH 用例按名字找
    for (QDateTimeEdit* pEdit : {m_pFrom, m_pTo}) {                   // 20261109 ZJH 两个框同样设
        pEdit->setDisplayFormat(QStringLiteral("yyyy-MM-dd HH:mm"));  // 20261109 ZJH 到分钟
        pEdit->setCalendarPopup(true);                                // 20261109 ZJH 点开挑日期
        pEdit->setKeyboardTracking(false);                            // 20261109 ZJH 敲完才算（敲一位数就重查一次库不划算）
    }
    addFilterRow(pCustomLay, tr("起"), m_pFrom, m_pCustomRow);        // 20261109 ZJH 起
    addFilterRow(pCustomLay, tr("止"), m_pTo, m_pCustomRow);          // 20261109 ZJH 止
    pLeftLay->addWidget(m_pCustomRow);                                // 20261109 ZJH 时间段下面
    m_pShift = new QComboBox(pLeft);                                  // 20261109 ZJH 班次
    m_pShift->setObjectName(QStringLiteral("cpkStatsShift"));         // 20261109 ZJH 用例按名字找
    addFilterRow(pLeftLay, tr("班次"), m_pShift, pLeft);              // 20261109 ZJH 第二项
    m_pRecipe = new QComboBox(pLeft);                                 // 20261109 ZJH 配方
    m_pRecipe->setObjectName(QStringLiteral("cpkStatsRecipe"));       // 20261109 ZJH 用例按名字找
    m_pRecipe->setToolTip(tr("库里每一件记着当时的配方名：列的是读到过的与当前配方"));   // 20261109 ZJH 悬停说候选从哪来
    addFilterRow(pLeftLay, tr("配方"), m_pRecipe, pLeft);             // 20261109 ZJH 第三项
    m_pStation = new QComboBox(pLeft);                                // 20261109 ZJH 工位
    m_pStation->setObjectName(QStringLiteral("cpkStatsStation"));     // 20261109 ZJH 用例按名字找
    addFilterRow(pLeftLay, tr("工位"), m_pStation, pLeft);            // 20261109 ZJH 第四项
    m_pItem = new QComboBox(pLeft);                                   // 20261109 ZJH 统计项
    m_pItem->setObjectName(QStringLiteral("cpkStatsItem"));           // 20261109 ZJH 用例按名字找
    addFilterRow(pLeftLay, tr("统计项"), m_pItem, pLeft);             // 20261109 ZJH 第五项
    pLeftLay->addStretch(1);                                          // 20261109 ZJH 余高推到底
    pBody->addWidget(pLeft);                                          // 20261109 ZJH 左栏
    // ---- 右边 ----
    auto* pRight = new QVBoxLayout;                                   // 20261109 ZJH 竖排
    pRight->setContentsMargins(0, 0, 0, 0);                           // 20261109 ZJH 不留边
    pRight->setSpacing(uiTokens().nSpace1);                           // 20261109 ZJH 行间 4
    m_pQuery = new QLabel(this);                                      // 20261109 ZJH 说明行
    m_pQuery->setObjectName(QStringLiteral("cpkStatsQuery"));         // 20261109 ZJH 用例按名字找
    m_pQuery->setTextFormat(Qt::PlainText);                           // 20261109 ZJH 工位 / 配方名是人起的：纯文本
    m_pQuery->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);   // 20261109 ZJH 横向不报最小宽（全文在悬停）
    pRight->addWidget(m_pQuery);                                      // 20261109 ZJH 最上
    m_pNote = new QLabel(this);                                       // 20261109 ZJH 提示行
    m_pNote->setObjectName(QStringLiteral("cpkStatsNote"));           // 20261109 ZJH 用例按名字找
    m_pNote->setTextFormat(Qt::PlainText);                            // 20261109 ZJH 出错原因可能带路径：纯文本
    m_pNote->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);   // 20261109 ZJH 横向不报最小宽
    applyFontRole(m_pNote, FontRole::Caption);                        // 20261109 ZJH 辅助字号
    m_pNote->setTextInteractionFlags(Qt::TextSelectableByMouse);      // 20261109 ZJH P4：导出完成那一句带两份路径，鼠标选中能复制（同记录导出的结果行）
    m_pNote->hide();                                                  // 20261109 ZJH 没话说时藏起
    pRight->addWidget(m_pNote);                                       // 20261109 ZJH 说明行下面
    m_pTableStack = new QStackedWidget(this);                         // 20261109 ZJH 表 / 空状态
    m_pTable = new QTableWidget(0, kColCount, m_pTableStack);         // 20261109 ZJH 汇总表
    m_pTable->setObjectName(QStringLiteral("cpkStatsTable"));         // 20261109 ZJH 用例按名字找
    // 20261109 ZJH 表头（n、σ、Cp、Cpk、Pp、Ppk 是通用记号，不译）
    m_pTable->setHorizontalHeaderLabels({tr("统计项"), QStringLiteral("n"), tr("均值"), tr("σ组内"), tr("σ整体"), QStringLiteral("Cp"), QStringLiteral("Cpk"),
                                         QStringLiteral("Pp"), QStringLiteral("Ppk"), tr("最小"), tr("最大"), tr("超规格"), tr("状态")});
    // 20261109 ZJH 两个 σ 的口径写在表头悬停里
    if (QTableWidgetItem* pH = m_pTable->horizontalHeaderItem(static_cast<int>(Column::SigmaWithin))) pH->setToolTip(tr("组内 σ = MR̄/d₂（Cp / Cpk 用它）"));
    if (QTableWidgetItem* pH = m_pTable->horizontalHeaderItem(static_cast<int>(Column::SigmaOverall))) pH->setToolTip(tr("整体 σ：样本标准差 n−1（Pp / Ppk、直方图的正态曲线用它）；两者的中心都是这段的均值"));
    if (QTableWidgetItem* pH = m_pTable->horizontalHeaderItem(static_cast<int>(Column::OutOfSpec))) pH->setToolTip(tr("超出规格的值的个数（等于限值不算超）"));
    m_pTable->verticalHeader()->setVisible(false);                    // 20261109 ZJH 不要行号
    m_pTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);   // 20261109 ZJH 列宽按比例铺满（不量内容：见记忆「自动列宽 O(n²)」）
    m_pTable->setSelectionBehavior(QAbstractItemView::SelectRows);    // 20261109 ZJH 选整行（图跟着换）
    m_pTable->setSelectionMode(QAbstractItemView::SingleSelection);   // 20261109 ZJH 单选
    m_pTable->setEditTriggers(QAbstractItemView::NoEditTriggers);     // 20261109 ZJH 只读（规格在下面的设置里改）
    m_pTableStack->addWidget(m_pTable);                               // 20261109 ZJH 第 0 页：表
    m_pEmpty = new EmptyState(m_pTableStack);                         // 20261109 ZJH 空状态
    m_pEmpty->setContent(QString::fromLatin1(icons::kTable), tr("这个工位还没有统计项"), tr("在下面「CPK 统计项」里添加"));   // 20261109 ZJH 说去哪加
    m_pTableStack->addWidget(m_pEmpty);                               // 20261109 ZJH 第 1 页：空状态
    pRight->addWidget(m_pTableStack, 3);                              // 20261109 ZJH 表占三份高
    auto* pCharts = new QHBoxLayout;                                  // 20261109 ZJH 图那一行：直方图 | 单值 / 移动极差
    pCharts->setContentsMargins(0, 0, 0, 0);                          // 20261109 ZJH 不留边
    pCharts->setSpacing(uiTokens().nSpace2);                          // 20261109 ZJH 两块之间 8
    m_pHist = new CpkHistogramView(this);                             // 20261109 ZJH 直方图
    pCharts->addWidget(m_pHist, 1);                                   // 20261109 ZJH 左半
    auto* pControl = new QVBoxLayout;                                 // 20261109 ZJH 右半：单值图在上、移动极差图在下
    pControl->setContentsMargins(0, 0, 0, 0);                         // 20261109 ZJH 不留边
    pControl->setSpacing(uiTokens().nSpace1);                         // 20261109 ZJH 两张之间 4
    m_pIChart = new SpcChart(this);                                   // 20261109 ZJH 单值图
    m_pIChart->setObjectName(QStringLiteral("cpkStatsIChart"));       // 20261109 ZJH 用例按名字找
    m_pIChart->setToolTip(tr("单值图：限线按这段数据算（中心 = 均值，控制限 = 均值 ± 2.66·MR̄）；虚线是规格"));   // 20261109 ZJH 悬停说口径
    m_pMrChart = new SpcChart(this);                                  // 20261109 ZJH 移动极差图
    m_pMrChart->setObjectName(QStringLiteral("cpkStatsMrChart"));     // 20261109 ZJH 用例按名字找
    m_pMrChart->setToolTip(tr("移动极差图：相邻两件差的绝对值；上限 = 3.267·MR̄"));   // 20261109 ZJH 悬停说口径
    pControl->addWidget(m_pIChart, 1);                                // 20261109 ZJH 上
    pControl->addWidget(m_pMrChart, 1);                               // 20261109 ZJH 下
    pCharts->addLayout(pControl, 1);                                  // 20261109 ZJH 右半
    pRight->addLayout(pCharts, 4);                                    // 20261109 ZJH 图占四份高
    m_pSettings = new CpkSettingsPanel(m_sol, this);                  // 20261109 ZJH CPK 设置（第三个实例；缺省收起只占一行）
    m_pSettings->setObjectName(QStringLiteral("cpkSettingsPanelStats"));   // 20261109 ZJH 用例按名字找（与判定页、④ 页那两块分开）
    pRight->addWidget(m_pSettings);                                   // 20261109 ZJH 最下
    pBody->addLayout(pRight, 1);                                      // 20261109 ZJH 右边吃满余宽
    pRoot->addLayout(pBody, 1);                                       // 20261109 ZJH 主体吃满余高

    // ---- 接线：换筛选 → 重查（重列下拉时不算）；换统计项 → 只重算 ----
    connect(m_pPeriod, &QComboBox::currentIndexChanged, this, [this](int) {
        if (m_bFilling) return;   // 20261109 ZJH 重列中：不算用户换的
        if (static_cast<CpkPeriod>(m_pPeriod->currentData().toInt()) == CpkPeriod::Custom && m_pFrom->dateTime() >= m_pTo->dateTime()) {   // 20261109 ZJH 第一次切到自定义：起止给今天零点到此刻
            const QSignalBlocker b1(m_pFrom);   // 20261109 ZJH 摆的时候不回发
            const QSignalBlocker b2(m_pTo);     // 20261109 ZJH 同上
            const QDateTime dtNow = QDateTime::fromMSecsSinceEpoch(nowMs());    // 20261109 ZJH 此刻
            m_pFrom->setDateTime(dtNow.date().startOfDay());                     // 20261109 ZJH 今天零点
            m_pTo->setDateTime(dtNow);                                           // 20261109 ZJH 此刻
        }
        syncPeriodWidgets();   // 20261109 ZJH 自定义露起止、本班锁班次
        requery();             // 20261109 ZJH 重查
    });
    for (QDateTimeEdit* pEdit : {m_pFrom, m_pTo}) {   // 20261109 ZJH 自定义起止改了：重查
        connect(pEdit, &QDateTimeEdit::dateTimeChanged, this, [this](const QDateTime&) { if (!m_bFilling) requery(); });
    }
    connect(m_pShift, &QComboBox::currentIndexChanged, this, [this](int) { if (!m_bFilling) requery(); });    // 20261109 ZJH 换班次
    connect(m_pRecipe, &QComboBox::currentIndexChanged, this, [this](int) { if (!m_bFilling) requery(); });   // 20261109 ZJH 换配方
    connect(m_pStation, &QComboBox::currentIndexChanged, this, [this](int) {   // 20261109 ZJH 换工位：统计项下拉、设置块跟着换
        if (m_bFilling) return;                 // 20261109 ZJH 重列中：不算
        m_bFilling = true;                      // 20261109 ZJH 重列统计项下拉不回发
        refillItems();                          // 20261109 ZJH 这个工位的统计项
        m_bFilling = false;                     // 20261109 ZJH 重列完
        m_pSettings->setStation(station());     // 20261109 ZJH 设置块跟着工位
        emit stationChanged(station());         // 20261109 ZJH 宿主按权限设只读
        requery();                              // 20261109 ZJH 重查
    });
    connect(m_pItem, &QComboBox::currentIndexChanged, this, [this](int) { if (!m_bFilling) recompute(); });   // 20261109 ZJH 只看一条 / 看全部：库里的件不变，只重算
    connect(m_pTable, &QTableWidget::itemSelectionChanged, this, &CpkStatsPage::showSelected);   // 20261109 ZJH 选中行换了：图跟着
    connect(&Theme::instance(), &Theme::changed, this, [this](const ThemeTokens&) { recompute(); });   // 20261109 ZJH 换主题：行的字色跟着
    m_bFilling = true;     // 20261109 ZJH 先把下拉填一遍（还没有查询）
    refillShifts();        // 20261109 ZJH 班次
    refillRecipes();       // 20261109 ZJH 配方
    refillStations();      // 20261109 ZJH 工位
    refillItems();         // 20261109 ZJH 统计项
    m_bFilling = false;    // 20261109 ZJH 填完
    syncPeriodWidgets();   // 20261109 ZJH 自定义起止先藏
    recompute();           // 20261109 ZJH 空表 / 空状态
}

// 20261109 ZJH 析构：在途那一次置取消、停后台线程（收尾一律不再跑：它们会碰本页的成员）
CpkStatsPage::~CpkStatsPage() {
    if (m_pCancel) m_pCancel->store(true);   // 20261109 ZJH 读库函数逐行看它，尽快交回
    if (m_pIo) m_pIo->shutdown();            // 20261109 ZJH 限时停
    if (m_pExportIo) m_pExportIo->shutdown();   // 20261109 ZJH P4：在导的那一份看到停止标志就作废（两份都不提交，不留半截文件）
}

// 20261109 ZJH 接上读库函数
void CpkStatsPage::setFetchFn(CpkFetchFn fn) { m_fnFetch = std::move(fn); }

// 20261109 ZJH 换班次表：下拉重列；开着就重查（「本班」与按班筛都按新表）
void CpkStatsPage::setShifts(const CpkShiftTable& shifts) {
    if (shifts == m_shifts) return;   // 20261109 ZJH 没变：不动
    m_shifts = shifts;                // 20261109 ZJH 记下
    m_bFilling = true;                // 20261109 ZJH 重列不回发
    refillShifts();                   // 20261109 ZJH 班次下拉
    m_bFilling = false;               // 20261109 ZJH 重列完
    syncPeriodWidgets();              // 20261109 ZJH 本班时锁到新表里此刻那一班
    if (isVisible()) requery();       // 20261109 ZJH 开着才重查（藏着的等打开时 activate 查）
}

// 20261109 ZJH 打开
void CpkStatsPage::activate(const QString& strStation) {
    m_bFilling = true;                                                   // 20261109 ZJH 重列不回发
    refillStations();                                                    // 20261109 ZJH 工位按方案
    if (!strStation.isEmpty()) {                                         // 20261109 ZJH 指定了工位
        const int nIdx = m_pStation->findData(strStation);               // 20261109 ZJH 在不在
        if (nIdx >= 0) m_pStation->setCurrentIndex(nIdx);                // 20261109 ZJH 在：选它
    }
    refillShifts();                                                      // 20261109 ZJH 班次
    refillRecipes();                                                     // 20261109 ZJH 配方（当前配方可能换了）
    refillItems();                                                       // 20261109 ZJH 这个工位的统计项
    m_bFilling = false;                                                  // 20261109 ZJH 重列完
    m_pSettings->setStation(station());                                  // 20261109 ZJH 设置块跟着工位
    m_pSettings->refresh();                                              // 20261109 ZJH 按方案重读（候选也重列）
    syncPeriodWidgets();                                                 // 20261109 ZJH 本班时锁班次
    emit stationChanged(station());                                      // 20261109 ZJH 宿主按权限设只读
    requery();                                                           // 20261109 ZJH 查一遍
}

// 20261109 ZJH 换了方案 / 配方
void CpkStatsPage::reloadSolution() {
    m_bFilling = true;               // 20261109 ZJH 重列不回发
    refillStations();                // 20261109 ZJH 工位（选回原来的；没了选第一个）
    refillRecipes();                 // 20261109 ZJH 当前配方换了
    refillItems();                   // 20261109 ZJH 统计项
    m_bFilling = false;              // 20261109 ZJH 重列完
    m_pSettings->setStation(station());   // 20261109 ZJH 设置块跟着工位
    m_pSettings->refresh();          // 20261109 ZJH 按新方案重读
    if (isVisible()) {               // 20261109 ZJH 开着：重查
        emit stationChanged(station());   // 20261109 ZJH 宿主按权限设只读
        requery();                   // 20261109 ZJH 重查
        return;
    }
    ++m_nGen;                        // 20261109 ZJH 藏着：在途的作废，打开时再查
    if (m_pCancel) m_pCancel->store(true);   // 20261109 ZJH 读库尽快交回
    m_pCancel.reset();               // 20261109 ZJH 不再记它
    m_bLoading = false;              // 20261109 ZJH 不在查
}

// 20261109 ZJH 方案里的统计项 / 规格改了：取值变了重查，只差规格当场重算
void CpkStatsPage::syncFromSolution() {
    m_pSettings->syncFromSolution();   // 20261109 ZJH 设置块跟上（真变了才重填）
    m_bFilling = true;                 // 20261109 ZJH 统计项下拉重列（改名 / 加删）不回发
    refillItems();                     // 20261109 ZJH 重列
    m_bFilling = false;                // 20261109 ZJH 重列完
    if (!isVisible()) return;          // 20261109 ZJH 藏着（调机态在判定页改的）：不查不算，打开时 activate 查一遍
    if (itemsSignature() != m_strItemsSig) { requery(); return; }   // 20261109 ZJH 取值变了（加了一条 / 改了节点）：要库里的数
    recompute();                       // 20261109 ZJH 只差规格（或名字）：当场重算
}

// 20261109 ZJH 此刻筛选里的工位
QString CpkStatsPage::station() const { return m_pStation->currentData().toString(); }

// 20261109 ZJH 撤销 / 重做两颗钮
void CpkStatsPage::setUndoState(bool bVisible, bool bCanUndo, const QString& strUndoText, bool bCanRedo, const QString& strRedoText) {
    m_pBtnUndo->setVisible(bVisible);                                                        // 20261109 ZJH 露 / 藏
    m_pBtnRedo->setVisible(bVisible);                                                        // 20261109 ZJH 同上
    m_pBtnUndo->setEnabled(bCanUndo);                                                        // 20261109 ZJH 有可撤的才能按
    m_pBtnRedo->setEnabled(bCanRedo);                                                        // 20261109 ZJH 有可重做的才能按
    m_pBtnUndo->setToolTip(bCanUndo ? tr("撤销：%1").arg(strUndoText) : tr("没有可撤销的"));   // 20261109 ZJH 撤的是哪一步
    m_pBtnRedo->setToolTip(bCanRedo ? tr("重做：%1").arg(strRedoText) : tr("没有可重做的"));   // 20261109 ZJH 重做的是哪一步
}

// 20261109 ZJH 此刻左栏的筛选
CpkStatsFilter CpkStatsPage::filter() const {
    CpkStatsFilter f;                                                             // 20261109 ZJH 结果
    f.ePeriod = static_cast<CpkPeriod>(m_pPeriod->currentData().toInt());         // 20261109 ZJH 时间段
    f.nCustomFromMs = m_pFrom->dateTime().toMSecsSinceEpoch();                    // 20261109 ZJH 自定义：起
    f.nCustomToMs = m_pTo->dateTime().toMSecsSinceEpoch();                        // 20261109 ZJH 自定义：止
    f.nShift = m_pShift->currentData().isValid() ? m_pShift->currentData().toInt() : -1;   // 20261109 ZJH 班次（-1 = 全部）
    f.strRecipe = m_pRecipe->currentData().toString();                            // 20261109 ZJH 配方（空 = 全部）
    f.strStation = station();                                                     // 20261109 ZJH 工位
    return f;                                                                     // 20261109 ZJH 交回
}

// 20261109 ZJH 此刻工位的统计项（方案里现读）
QVector<vision::CpkItem> CpkStatsPage::stationItems() const {
    const vision::StationDef* pSt = m_sol.station(station());                     // 20261109 ZJH 工位
    return pSt ? vision::cpkItemsOf(*pSt) : QVector<vision::CpkItem>();           // 20261109 ZJH 没有 = 空
}

// 20261109 ZJH 取值签名：id + 种类 + 节点 + 键（改名 / 单位 / 规格不算）
QString CpkStatsPage::itemsSignature() const {
    QStringList lst;                                                              // 20261109 ZJH 逐条
    for (const vision::CpkItem& it : stationItems()) {                            // 20261109 ZJH 此刻工位的统计项
        lst << it.strId + QLatin1Char('|') + vision::cpkKindKey(it.eKind) + QLatin1Char('|') + it.strNode + QLatin1Char('|') + it.strKey;   // 20261109 ZJH 一条
    }
    return station() + QLatin1Char('#') + lst.join(QLatin1Char(';'));            // 20261109 ZJH 带上工位
}

// 20261109 ZJH 墙钟毫秒
qint64 CpkStatsPage::nowMs() const { return m_fnClock ? m_fnClock() : QDateTime::currentMSecsSinceEpoch(); }

// 20261109 ZJH 按此刻的筛选查一次（作废在途的那一次）
void CpkStatsPage::requery() {
    if (!m_bExporting) m_strExportNote.clear();     // 20261109 ZJH P4：上一次导出的结论说的是上一份数据，换筛选就清掉；在导时留着「正在导出」（导的是快照，照样写完）
    ++m_nGen;                                       // 20261109 ZJH 新一代：之前在途的回来作废
    if (m_pCancel) m_pCancel->store(true);          // 20261109 ZJH 在途那一次尽快交回
    m_pCancel.reset();                              // 20261109 ZJH 不再记它
    m_query = cpkStatsQueryOf(filter(), m_shifts, nowMs());   // 20261109 ZJH 筛选 → 查询
    m_vecItems = stationItems();                    // 20261109 ZJH 这一次的统计项（读回来的值与它平行）
    m_strItemsSig = itemsSignature();               // 20261109 ZJH 记下签名（之后只差规格不重查）
    m_query.req.vecItems = m_vecItems;              // 20261109 ZJH 请求带上统计项
    m_vecParts.clear();                             // 20261109 ZJH 上一次的件作废
    m_res = CpkFetchResult();                       // 20261109 ZJH 上一次的结果作废
    m_bHasResult = false;                           // 20261109 ZJH 还没回来
    m_bLoading = false;                             // 20261109 ZJH 先按不查算
    if (!m_query.bValid || !m_fnFetch || m_vecItems.isEmpty()) {   // 20261109 ZJH 查不了（原因在提示行）/ 库没开 / 没有统计项
        recompute();                                // 20261109 ZJH 按空的画（提示行说为什么）
        return;
    }
    m_bLoading = true;                              // 20261109 ZJH 在途
    ++m_nFetches;                                   // 20261109 ZJH 计数（用例核「只改规格不重查」）
    if (!m_pIo) m_pIo = std::make_unique<BackgroundIo>(QStringLiteral("CpkStatsPage"));   // 20261109 ZJH 第一次要读库才起线程
    auto pCancel = std::make_shared<std::atomic_bool>(false);   // 20261109 ZJH 这一次的取消标志
    m_pCancel = pCancel;                            // 20261109 ZJH 记下（下一次换筛选置位）
    const quint64 nGen = m_nGen;                    // 20261109 ZJH 这一代
    const CpkStatsQuery q = m_query;                // 20261109 ZJH 查询（按值带进后台）
    const CpkFetchFn fn = m_fnFetch;                // 20261109 ZJH 读库函数（拷一份：活里不碰本页）
    const QVector<vision::CpkItem> vecItems = m_vecItems;   // 20261109 ZJH 统计项（收尾时对平行表）
    // 20261109 ZJH 活在后台线程跑（只碰按值抓进去的查询、函数与取消标志），收尾回界面线程（本页析构之后不跑：BackgroundIo 的约定）
    m_pIo->post([this, fn, q, vecItems, nGen, pCancel](const std::atomic_bool& bShutdown) -> BackgroundIo::Done {
        CpkFetchResult res;                                     // 20261109 ZJH 结果
        if (!bShutdown.load() && !pCancel->load()) res = fn(q.req, *pCancel);   // 20261109 ZJH 读库（后台线程；已作废 / 在停就不读）
        return [this, nGen, q, vecItems, res = std::move(res)] { onFetched(nGen, q, vecItems, res); };   // 20261109 ZJH 收尾：界面线程上接回来
    }, [this, nGen, q, vecItems](const QString& strWhy) {     // 20261109 ZJH 读库函数抛了异常（不该发生）：当成读不成
        CpkFetchResult res;      // 20261109 ZJH 空结果
        res.strError = strWhy;   // 20261109 ZJH 原因
        onFetched(nGen, q, vecItems, res);   // 20261109 ZJH 照常收尾（清掉「在途」）
    });
    recompute();   // 20261109 ZJH 先画「正在读」
}

// 20261109 ZJH 查回来
void CpkStatsPage::onFetched(quint64 nGen, const CpkStatsQuery& q, const QVector<vision::CpkItem>& vecItems, const CpkFetchResult& res) {
    if (nGen != m_nGen) return;    // 20261109 ZJH 不是最新那一次（换过筛选）：作废
    m_bLoading = false;            // 20261109 ZJH 回来了
    m_pCancel.reset();             // 20261109 ZJH 不再记它
    m_res = res;                   // 20261109 ZJH 结果（出错原因、截断标志）
    m_bHasResult = true;           // 20261109 ZJH 回来过
    m_vecItems = vecItems;         // 20261109 ZJH 与值平行的统计项
    m_vecParts = res.bOk ? cpkPartsInShift(res.vecParts, m_shifts, q.nShift) : QVector<CpkPart>();   // 20261109 ZJH 按班次留（读不成 = 一件没有）
    bool bNewRecipe = false;       // 20261109 ZJH 读到了没见过的配方
    for (const CpkPart& p : res.vecParts) {   // 20261109 ZJH 逐件收配方名（班次筛之前：别的班的件也说明库里有这个配方）
        if (!p.strRecipe.isEmpty() && !m_lstRecipesSeen.contains(p.strRecipe)) { m_lstRecipesSeen << p.strRecipe; bNewRecipe = true; }   // 20261109 ZJH 没见过才收
    }
    if (bNewRecipe) {              // 20261109 ZJH 配方下拉多了候选
        m_bFilling = true;         // 20261109 ZJH 重列不回发
        refillRecipes();           // 20261109 ZJH 选回原来的
        m_bFilling = false;        // 20261109 ZJH 重列完
    }
    recompute();                   // 20261109 ZJH 重算表、提示、图
}

// 20261109 ZJH 某条统计项这一段的值（件的先后；同一件里几个值按先后）
QVector<double> CpkStatsPage::valuesOf(const QString& strId) const {
    QVector<double> vec;   // 20261109 ZJH 结果
    const auto it = std::find_if(m_vecItems.cbegin(), m_vecItems.cend(), [&strId](const vision::CpkItem& i) { return i.strId == strId; });   // 20261109 ZJH 查询时的第几条
    if (it == m_vecItems.cend()) return vec;   // 20261109 ZJH 查询时没有这一条（刚加的：重查回来才有）
    const qsizetype k = it - m_vecItems.cbegin();   // 20261109 ZJH 平行表里的下标
    for (const CpkPart& p : m_vecParts) {           // 20261109 ZJH 逐件
        if (k < p.vecValues.size()) vec += p.vecValues.at(k);   // 20261109 ZJH 这一件里这一条的值（可能几个：分穴）
    }
    return vec;   // 20261109 ZJH 交回
}

// 20261109 ZJH 重算汇总表、说明行、提示行、图
void CpkStatsPage::recompute() {
    const ThemeTokens& t = Theme::instance().tokens();          // 20261109 ZJH 此刻的主题令牌
    const QVector<vision::CpkItem> vecItems = stationItems();   // 20261109 ZJH 此刻工位的统计项（名字 / 单位按此刻）
    const vision::CpkSpecMap specs = vision::cpkSpecsOf(m_sol);  // 20261109 ZJH 本配方的规格
    const QString strOnly = m_pItem->currentData().toString();  // 20261109 ZJH 只看哪一条（空 = 全部）
    const QString strKeepId = selectedRow() >= 0 && selectedRow() < m_vecRowItems.size() ? m_vecRowItems.at(selectedRow()).strId : QString();   // 20261109 ZJH 重填后选回同一条
    m_vecRowItems.clear();                                       // 20261109 ZJH 行从头排
    m_vecRowSpecs.clear();                                       // 20261109 ZJH P4：与行平行的规格
    m_vecRowResults.clear();                                     // 20261109 ZJH P4：与行平行的能力数字（导出原样拷）
    QStringList lstNoSpec;                                       // 20261109 ZJH 未填规格的项（提示行点名）
    QStringList lstSince;                                        // 20261109 ZJH 这一段里从中途才有数据的工具字段（提示行点名）
    {
        const QSignalBlocker blocker(m_pTable);                  // 20261109 ZJH 重填期间不发选中变化
        int nRow = 0;                                            // 20261109 ZJH 行号
        m_pTable->setRowCount(0);                                // 20261109 ZJH 清表（行数少，重建最省事）
        for (const vision::CpkItem& item : vecItems) {           // 20261109 ZJH 逐条统计项
            if (!strOnly.isEmpty() && item.strId != strOnly) continue;   // 20261109 ZJH 只看一条：别的跳过
            const vision::CpkSpec spec = specs.value(item.strId);        // 20261109 ZJH 规格（没填 = 两侧不限）
            const CpkResult r = computeCpk(valuesOf(item.strId), spec);  // 20261109 ZJH 能力数字（同页签口径）
            QString strName = item.displayName();                        // 20261109 ZJH 显示名
            if (!item.strUnit.isEmpty()) strName += QStringLiteral(" (") + item.strUnit + QLatin1Char(')');   // 20261109 ZJH 带单位
            // 20261109 ZJH 工具字段从选进来那一刻才存：这一段的起点在它之前，状态与提示都说从几点起
            const bool bSince = item.eKind == vision::CpkKind::ToolField && item.nSinceMs > 0 && m_query.bValid && item.nSinceMs > m_query.span.nFromMs;
            if (bSince) lstSince << tr("「%1」从 %2 起才有数据（工具字段只存选进统计项之后的件）").arg(item.displayName(), tsText(item.nSinceMs));
            if (r.eStatus == CpkStatus::NoSpec) lstNoSpec << item.displayName();   // 20261109 ZJH 记下未填规格的
            const QString strStatus = (r.eStatus == CpkStatus::NoData && bSince) ? tr("从 %1 起有数据").arg(tsText(item.nSinceMs)) : cpkStatusText(r.eStatus);   // 20261109 ZJH 状态格
            const bool bHasData = r.n > 0;                               // 20261109 ZJH 有没有值
            // 20261109 ZJH 十三格的字（没有值的数字格写「—」）
            const QStringList lstText{strName, QString::number(r.n), bHasData ? numText(r.dMean) : QStringLiteral("—"),
                                      r.n >= 2 ? numText(r.dSigmaWithin) : QStringLiteral("—"), r.n >= 2 ? numText(r.dSigmaOverall) : QStringLiteral("—"),
                                      indexText(r.bHasCp, r.dCp), indexText(r.bHasCpk, r.dCpk), indexText(r.bHasPp, r.dPp), indexText(r.bHasPpk, r.dPpk),
                                      bHasData ? numText(r.dMin) : QStringLiteral("—"), bHasData ? numText(r.dMax) : QStringLiteral("—"),
                                      QString::number(r.nOutOfSpec), strStatus};
            // 20261109 ZJH 行的字色：低于门槛 NG 色、样本少次要字色、规格无效琥珀（同页签）
            QColor col;   // 20261109 ZJH 无效色 = 不设
            if (r.eStatus == CpkStatus::BelowTarget) col = t.colorNgText;        // 20261109 ZJH 标红
            else if (r.eStatus == CpkStatus::FewSamples) col = t.colorTextDim;  // 20261109 ZJH 灰色（不标红）
            else if (r.eStatus == CpkStatus::BadSpec) col = t.colorWarnText;    // 20261109 ZJH 规格无效
            m_pTable->insertRow(nRow);                                   // 20261109 ZJH 加一行
            for (int c = 0; c < kColCount; ++c) {                        // 20261109 ZJH 逐格
                auto* pItem = new QTableWidgetItem(lstText.at(c));       // 20261109 ZJH 字
                const bool bNumber = c >= static_cast<int>(Column::N) && c <= static_cast<int>(Column::OutOfSpec);   // 20261109 ZJH 数字列
                pItem->setTextAlignment(bNumber ? (Qt::AlignRight | Qt::AlignVCenter) : (Qt::AlignLeft | Qt::AlignVCenter));   // 20261109 ZJH 数字右对齐
                if (col.isValid()) pItem->setForeground(col);            // 20261109 ZJH 状态色
                m_pTable->setItem(nRow, c, pItem);                       // 20261109 ZJH 放进表
            }
            m_vecRowItems.push_back(item);                               // 20261109 ZJH 这一行是哪一条
            m_vecRowSpecs.push_back(spec);                               // 20261109 ZJH P4：这一行用的规格
            m_vecRowResults.push_back(r);                                // 20261109 ZJH P4：这一行的字就是从它来的（导出不另算）
            ++nRow;                                                      // 20261109 ZJH 下一行
        }
        int nSel = 0;                                                    // 20261109 ZJH 要选的行（缺省第一行）
        for (int i = 0; i < m_vecRowItems.size(); ++i) {                 // 20261109 ZJH 找原来选的那一条
            if (m_vecRowItems.at(i).strId == strKeepId) nSel = i;        // 20261109 ZJH 还在：选回它
        }
        if (!m_vecRowItems.isEmpty()) m_pTable->selectRow(nSel);         // 20261109 ZJH 有行就选一行（图总有东西画）
    }
    m_pTableStack->setCurrentIndex(vecItems.isEmpty() ? 1 : 0);          // 20261109 ZJH 这个工位没有统计项：空状态
    // 20261109 ZJH 说明行：工位 · 配方 · 时间段 · 班次 · 几件
    QString strQuery = station();                                        // 20261109 ZJH 先写工位
    if (m_query.bValid) {                                                // 20261109 ZJH 查询有效才写其余
        const QString strRecipe = m_query.req.strRecipe.isEmpty() ? tr("全部配方") : m_query.req.strRecipe;   // 20261109 ZJH 配方
        const QString strShift = m_query.nShift >= 0 && m_query.nShift < m_shifts.size() ? m_shifts.at(m_query.nShift).strName : tr("全部班次");   // 20261109 ZJH 班次
        strQuery = tr("%1 · %2 · %3 – %4 · %5 · %6 件").arg(station(), strRecipe, tsText(m_query.span.nFromMs), tsText(m_query.span.nToMs), strShift)
                       .arg(m_vecParts.size());                          // 20261109 ZJH 几件（按班次筛过的）
    }
    m_pQuery->setText(strQuery);                                         // 20261109 ZJH 字
    m_pQuery->setToolTip(strQuery);                                      // 20261109 ZJH 窄了悬停看全
    // 20261109 ZJH 提示行：查不了 / 库没开 / 读库中 / 出错 / 截断 / 没有件 / 未填规格 / 从几点起才有数据
    QStringList lstNote;                                                 // 20261109 ZJH 逐句
    // 20261109 ZJH 没有统计项时空状态已说去哪加，提示行不另说
    if (!m_query.bValid) {                                               // 20261109 ZJH 查不了
        lstNote << m_query.strWhy;                                       // 20261109 ZJH 原因（人话）
    } else if (vecItems.isEmpty()) {                                     // 20261109 ZJH 没有统计项
        lstNote.clear();                                                 // 20261109 ZJH 不说（空状态在说）
    } else if (!m_fnFetch) {                                             // 20261109 ZJH 库没开
        lstNote << tr("记录库没开（落盘出口没起来）：统计页查的是记录库里的历史件");
    } else if (m_bLoading) {                                             // 20261109 ZJH 在途
        lstNote << tr("正在读记录库…");
    } else if (m_bHasResult && !m_res.bOk) {                             // 20261109 ZJH 出错
        lstNote << tr("记录库读不了：%1").arg(m_res.strError);
    } else if (m_bHasResult) {                                           // 20261109 ZJH 读回来了
        if (m_res.bTruncated && !m_res.vecParts.isEmpty()) {             // 20261109 ZJH 截断：说清只统计了最近的多少件、从几点起
            lstNote << tr("超过 %1 件：只统计了最近的 %1 件（从 %2 起）").arg(kCpkMaxRows).arg(tsText(m_res.vecParts.first().nTsMs));
        }
        if (m_vecParts.isEmpty()) lstNote << tr("这段时间里没有符合条件的件（换一个时间段、班次或配方看看）");   // 20261109 ZJH 一件没有
        if (!lstNoSpec.isEmpty()) lstNote << tr("未填规格：%1——只出 n / 均值 / σ，在下面「CPK 统计项」里填 USL / LSL").arg(lstNoSpec.join(tr("、")));   // 20261109 ZJH 未填规格
        lstNote += lstSince;                                             // 20261109 ZJH 从几点起才有数据
    }
    m_strDataNote = lstNote.join(QLatin1Char('\n'));                     // 20261109 ZJH 一行一句（P4：先记下，导出那一句另接在后面）
    refreshNote();                                                       // 20261109 ZJH P4：数据那几句 + 导出那一句
    syncExportButton();                                                  // 20261109 ZJH P4：表 / 件 / 在途变了，导出按钮跟着
    showSelected();                                                      // 20261109 ZJH 图跟着选中那一行
}

// 20261109 ZJH 选中那一行的直方图与单值 / 移动极差图（没有行：画空）
void CpkStatsPage::showSelected() {
    const int nRow = selectedRow();                                      // 20261109 ZJH 选中的行
    if (nRow < 0 || nRow >= m_vecRowItems.size()) {                      // 20261109 ZJH 没有：三张图都画空
        m_pHist->setData(CpkHistogram(), vision::CpkSpec());             // 20261109 ZJH 直方图空
        m_pIChart->setData({}, SpcLimits(), false);                      // 20261109 ZJH 单值图空
        m_pMrChart->setData({}, SpcLimits(), true);                      // 20261109 ZJH 移动极差图空
        return;
    }
    const vision::CpkItem& item = m_vecRowItems.at(nRow);                // 20261109 ZJH 这一行的统计项
    const vision::CpkSpec spec = vision::cpkSpecsOf(m_sol).value(item.strId);   // 20261109 ZJH 它的规格
    QVector<double> vecValues;                                           // 20261109 ZJH 有限值（同 computeCpk 的口径）
    for (double d : valuesOf(item.strId)) {                              // 20261109 ZJH 逐个
        if (std::isfinite(d)) vecValues.push_back(d);                    // 20261109 ZJH 有限才收
    }
    m_pHist->setData(cpkHistogramOf(vecValues), spec);                   // 20261109 ZJH 直方图（Sturges 分箱、整体 σ 的正态曲线）
    QVector<SpcPoint> vecPoints;                                         // 20261109 ZJH 控制图的点（只用值）
    vecPoints.reserve(vecValues.size());                                 // 20261109 ZJH 预留
    for (double d : vecValues) {                                         // 20261109 ZJH 逐个
        SpcPoint p;                                                      // 20261109 ZJH 一点
        p.dValue = d;                                                    // 20261109 ZJH 值
        vecPoints.push_back(p);                                          // 20261109 ZJH 收下
    }
    const SpcLimits lim = computeLimits(vecValues);                      // 20261109 ZJH 限线按这段数据算（中心 = 这段均值）
    m_pIChart->setData(vecPoints, lim, false);                           // 20261109 ZJH 单值图
    m_pIChart->setSpec(spec.dLsl, spec.dUsl);                            // 20261109 ZJH 规格线（不限的一侧是哨兵，不画）
    m_pMrChart->setData(vecPoints, lim, true);                           // 20261109 ZJH 移动极差图（控件自己按相邻差算）
}

// 20261109 ZJH 工位下拉按方案重列（选回原来的；没了选第一个有统计项的，再没有选第一个）
void CpkStatsPage::refillStations() {
    const QString strKeep = m_pStation->currentData().toString();   // 20261109 ZJH 原来选的
    m_pStation->clear();                                            // 20261109 ZJH 清空
    int nFirstWithItems = -1;                                       // 20261109 ZJH 第一个有统计项的工位
    for (const vision::StationDef& st : m_sol.stations) {           // 20261109 ZJH 方案里的工位（先后照方案）
        if (nFirstWithItems < 0 && !vision::cpkItemsOf(st).isEmpty()) nFirstWithItems = m_pStation->count();   // 20261109 ZJH 记下
        m_pStation->addItem(st.strName, st.strName);                // 20261109 ZJH 一项
    }
    const int nKeep = m_pStation->findData(strKeep);                // 20261109 ZJH 原来的还在不在
    m_pStation->setCurrentIndex(nKeep >= 0 ? nKeep : std::max(0, nFirstWithItems));   // 20261109 ZJH 选回 / 第一个有统计项的 / 第一个
}

// 20261109 ZJH 统计项下拉按工位重列（全部 + 各条；选回原来的）
void CpkStatsPage::refillItems() {
    const QString strKeep = m_pItem->currentData().toString();      // 20261109 ZJH 原来选的（空 = 全部）
    m_pItem->clear();                                               // 20261109 ZJH 清空
    m_pItem->addItem(tr("全部统计项"), QString());                  // 20261109 ZJH 第 0 项：全部
    for (const vision::CpkItem& it : stationItems()) m_pItem->addItem(it.displayName(), it.strId);   // 20261109 ZJH 逐条
    const int nKeep = m_pItem->findData(strKeep);                   // 20261109 ZJH 原来的还在不在
    m_pItem->setCurrentIndex(std::max(0, nKeep));                   // 20261109 ZJH 在：选回；不在：全部
}

// 20261109 ZJH 班次下拉按班次表重列（全部 + 各班；选回原来的下标）
void CpkStatsPage::refillShifts() {
    const int nKeep = m_pShift->currentData().isValid() ? m_pShift->currentData().toInt() : -1;   // 20261109 ZJH 原来选的
    m_pShift->clear();                                              // 20261109 ZJH 清空
    m_pShift->addItem(tr("全部班次"), -1);                          // 20261109 ZJH 第 0 项：全部
    for (int i = 0; i < m_shifts.size(); ++i) m_pShift->addItem(cpkShiftText(m_shifts.at(i)), i);   // 20261109 ZJH 「白班 08:00–20:00」
    const int nIdx = m_pShift->findData(nKeep);                     // 20261109 ZJH 原来的还在不在
    m_pShift->setCurrentIndex(std::max(0, nIdx));                   // 20261109 ZJH 在：选回；不在：全部
}

// 20261109 ZJH 配方下拉：全部 + 当前配方 + 读到过的（选回原来的）
void CpkStatsPage::refillRecipes() {
    const QString strKeep = m_pRecipe->currentData().toString();    // 20261109 ZJH 原来选的（空 = 全部）
    m_pRecipe->clear();                                             // 20261109 ZJH 清空
    m_pRecipe->addItem(tr("全部配方"), QString());                  // 20261109 ZJH 第 0 项：全部
    const QString strCur = m_sol.strName;                           // 20261109 ZJH 当前配方（合成方案的名字 = 配方名 = 库里 recipe 列的写法）
    if (!strCur.isEmpty()) m_pRecipe->addItem(tr("%1（当前）").arg(strCur), strCur);   // 20261109 ZJH 当前配方排第一
    QStringList lstSeen = m_lstRecipesSeen;                         // 20261109 ZJH 读到过的
    lstSeen.sort();                                                 // 20261109 ZJH 按名字排（好找）
    for (const QString& strName : lstSeen) {                        // 20261109 ZJH 逐个
        if (strName != strCur) m_pRecipe->addItem(strName, strName);   // 20261109 ZJH 当前那个已经列了
    }
    if (!strKeep.isEmpty() && m_pRecipe->findData(strKeep) < 0) m_pRecipe->addItem(strKeep, strKeep);   // 20261109 ZJH 原来选的不在候选里（换了配方）：留着它
    m_pRecipe->setCurrentIndex(std::max(0, m_pRecipe->findData(strKeep)));   // 20261109 ZJH 选回
}

// 20261109 ZJH 自定义时露起止；本班时班次下拉锁在此刻那一班（灰着，读得出是哪一班）
void CpkStatsPage::syncPeriodWidgets() {
    const CpkPeriod e = static_cast<CpkPeriod>(m_pPeriod->currentData().toInt());   // 20261109 ZJH 时间段
    m_pCustomRow->setVisible(e == CpkPeriod::Custom);   // 20261109 ZJH 自定义才露起止
    m_pShift->setEnabled(e != CpkPeriod::Shift);        // 20261109 ZJH 本班：班次由此刻定，不能另选
    if (e == CpkPeriod::Shift) {                        // 20261109 ZJH 本班：下拉显示此刻那一班
        int nCur = -1;                                  // 20261109 ZJH 此刻那一班
        cpkCurrentShift(m_shifts, nowMs(), &nCur);      // 20261109 ZJH 算
        const QSignalBlocker blocker(m_pShift);         // 20261109 ZJH 摆的时候不回发
        m_pShift->setCurrentIndex(std::max(0, m_pShift->findData(nCur)));   // 20261109 ZJH 不在班内 = 全部（查询会说此刻不在班内）
    }
}

// 20261109 ZJH 用例：行数
int CpkStatsPage::rowCount() const { return m_pTable->rowCount(); }

// 20261109 ZJH 用例：某格的字
QString CpkStatsPage::cellText(int nRow, Column eCol) const {
    const QTableWidgetItem* pItem = m_pTable->item(nRow, static_cast<int>(eCol));   // 20261109 ZJH 格子（越界 = 空）
    return pItem ? pItem->text() : QString();                                        // 20261109 ZJH 字
}

// 20261109 ZJH 用例：这一行的字色（统计项那一格的）
QColor CpkStatsPage::rowColor(int nRow) const {
    const QTableWidgetItem* pItem = m_pTable->item(nRow, static_cast<int>(Column::Item));   // 20261109 ZJH 统计项格
    if (!pItem) return QColor();                                         // 20261109 ZJH 越界 / 没格子
    const QVariant v = pItem->data(Qt::ForegroundRole);                  // 20261109 ZJH 设过的字色
    return v.isValid() ? v.value<QBrush>().color() : QColor();           // 20261109 ZJH 没设 = 无效色
}

// 20261109 ZJH 选中这一行
void CpkStatsPage::selectRow(int nRow) {
    if (nRow >= 0 && nRow < m_pTable->rowCount()) m_pTable->selectRow(nRow);   // 20261109 ZJH 发 itemSelectionChanged → 图跟着
}

// 20261109 ZJH 选中的行
int CpkStatsPage::selectedRow() const {
    const QList<QTableWidgetSelectionRange> lst = m_pTable->selectedRanges();   // 20261109 ZJH 选中的范围（单选整行）
    return lst.isEmpty() ? -1 : lst.first().topRow();                           // 20261109 ZJH 没有 = -1
}

// 20261109 ZJH 用例：提示行
QString CpkStatsPage::noteText() const { return m_pNote->isHidden() ? QString() : m_pNote->text(); }

// 20261109 ZJH 用例：说明行
QString CpkStatsPage::queryText() const { return m_pQuery->text(); }

// 20261109 ZJH 没有在途查询、后台没有活（P4：也没有在途导出）
bool CpkStatsPage::idle() const {
    return !m_bLoading && !m_bExporting && (!m_pIo || m_pIo->idle()) && (!m_pExportIo || m_pExportIo->idle());   // 20261109 ZJH 四样都闲
}

// ============================================================================
// 20261109 ZJH P4 导出（设计「P4 定」）
// ============================================================================

// 20261109 ZJH 此刻页上那一份的快照：表上的行（统计项、规格、那一次 computeCpk 的结果）、按班次筛过的件、与件里各值平行的查询统计项、截断
CpkExportData CpkStatsPage::exportSnapshot() const {
    CpkExportData d;                                              // 20261109 ZJH 结果
    d.strStation = m_query.req.strStation;                        // 20261109 ZJH 工位（上一次查询的）
    d.strRecipe = m_query.req.strRecipe;                          // 20261109 ZJH 配方筛（空 = 全部）
    d.nFromMs = m_query.req.nFromMs;                              // 20261109 ZJH 起（含）
    d.nToMs = m_query.req.nToMs;                                  // 20261109 ZJH 止（含）
    d.bShift = m_query.nShift >= 0 && m_query.nShift < m_shifts.size();   // 20261109 ZJH 按班筛了（本班 / 选了某一班）
    if (d.bShift) d.shift = m_shifts.at(m_query.nShift);          // 20261109 ZJH 那一班（名字进文件名、名字 + 起止进汇总）
    for (int i = 0; i < m_vecRowItems.size() && i < m_vecRowSpecs.size() && i < m_vecRowResults.size(); ++i) {   // 20261109 ZJH 逐行（三张表平行）
        CpkExportRow row;                                         // 20261109 ZJH 一行
        row.item = m_vecRowItems.at(i);                           // 20261109 ZJH 统计项
        row.spec = m_vecRowSpecs.at(i);                           // 20261109 ZJH 规格
        row.result = m_vecRowResults.at(i);                       // 20261109 ZJH 表上那一次的结果（不另算）
        d.vecRows.push_back(row);                                 // 20261109 ZJH 收下
    }
    d.vecQueryItems = m_vecItems;                                 // 20261109 ZJH 与件里各值平行的统计项
    d.vecParts = m_vecParts;                                      // 20261109 ZJH 按班次筛过的件（隐式共享：拷得起，之后页上换数据也不影响它）
    d.bTruncated = m_bHasResult && m_res.bTruncated && !m_res.vecParts.isEmpty();   // 20261109 ZJH 截断了（同提示行的判据）
    if (d.bTruncated) d.nTruncFromMs = m_res.vecParts.first().nTsMs;   // 20261109 ZJH 留下的最早一件（班次筛之前，同提示行）
    return d;                                                     // 20261109 ZJH 交回
}

// 20261109 ZJH 另存框里的缺省文件名
QString CpkStatsPage::exportDefaultName() const { return cpkExportDefaultName(exportSnapshot()); }

// 20261109 ZJH 此刻不能导出的原因（先后：在导 → 在查 → 没有统计项 → 没有件）
QString CpkStatsPage::exportBlockedWhy() const {
    if (m_bExporting) {                                          // 20261109 ZJH 上一份还在写
        return tr("正在导出上一份：写完再导");
    }
    if (m_bLoading) {                                            // 20261109 ZJH 查询在途：表上的数还不是这一段的
        return tr("正在读记录库：读完再导出");
    }
    if (m_vecRowItems.isEmpty()) {                               // 20261109 ZJH 这个工位没有统计项：没有汇总的行
        return tr("这个工位还没有统计项：没有可导出的");
    }
    if (!m_bHasResult || !m_res.bOk || m_vecParts.isEmpty()) {   // 20261109 ZJH 查不了 / 读不成 / 这一段一件没有
        return tr("这段时间里没有件：没有可导出的（换一个时间段、班次或配方）");
    }
    return QString();   // 20261109 ZJH 能导
}

// 20261109 ZJH 按此刻的状态摆按钮
void CpkStatsPage::syncExportButton() {
    const QString strWhy = exportBlockedWhy();   // 20261109 ZJH 不能导的原因
    m_pBtnExport->setEnabled(strWhy.isEmpty());   // 20261109 ZJH 能导才可点
    // 20261109 ZJH 悬停：能导说导什么；不能导说为什么
    m_pBtnExport->setToolTip(strWhy.isEmpty() ? tr("按此刻的筛选导出两份 CSV：汇总（每项一行，与表上同一份数）与明细（每件一行）；明细写在汇总旁边") : strWhy);
}

// 20261109 ZJH 提示行 = 数据那几句 + 导出那一句
void CpkStatsPage::refreshNote() {
    QStringList lst;                                                   // 20261109 ZJH 逐句
    if (!m_strDataNote.isEmpty()) lst << m_strDataNote;                // 20261109 ZJH 数据那几句（读库中 / 截断 / 没有件 / 未填规格……）
    if (!m_strExportNote.isEmpty()) lst << m_strExportNote;            // 20261109 ZJH 导出那一句（正在导出 / 已导出 / 没成）
    const QString strNote = lst.join(QLatin1Char('\n'));               // 20261109 ZJH 一行一句
    m_pNote->setText(strNote);                                         // 20261109 ZJH 字
    m_pNote->setToolTip(strNote);                                      // 20261109 ZJH 窄了悬停看全
    m_pNote->setVisible(!strNote.isEmpty());                           // 20261109 ZJH 有话才露
}

// 20261109 ZJH 点「导出 CSV…」
void CpkStatsPage::onExportClicked() {
    if (!exportBlockedWhy().isEmpty()) return;                        // 20261109 ZJH 置灰时点不到；防御
    const CpkExportData snap = exportSnapshot();                      // 20261109 ZJH 点下那一刻的快照（另存框开着期间页上的变化不影响它）
    const QString strDir = m_strExportDir.isEmpty() ? QDir::homePath() : m_strExportDir;   // 20261109 ZJH 从上一次导出的目录开（第一次在用户目录）
    // 20261109 ZJH 系统另存框（不另弹自定义窗口）：选的是汇总文件，明细自动写在旁边
    const QString strFile = QFileDialog::getSaveFileName(this, tr("导出 CPK 统计（选汇总文件，明细自动写在同一目录）"), QDir(strDir).filePath(cpkExportDefaultName(snap)),
                                                         QStringLiteral("CSV (*.csv)"));
    if (strFile.isEmpty()) return;                                    // 20261109 ZJH 取消：不导
    startExport(snap, strFile);                                       // 20261109 ZJH 后台写
}

// 20261109 ZJH 用例口：同按钮那条路，不弹另存框
bool CpkStatsPage::exportTo(const QString& strSummaryPath) {
    if (!exportBlockedWhy().isEmpty()) return false;     // 20261109 ZJH 不能导（原因同按钮悬停）
    return startExport(exportSnapshot(), strSummaryPath);   // 20261109 ZJH 此刻的快照
}

// 20261109 ZJH 在导出线程上写两份
bool CpkStatsPage::startExport(const CpkExportData& snap, const QString& strSummaryPath) {
    if (m_bExporting || strSummaryPath.isEmpty()) return false;   // 20261109 ZJH 已在导 / 没给路径
    const QString strSum = strSummaryPath;                        // 20261109 ZJH 汇总
    const QString strDet = cpkExportDetailPath(strSum);           // 20261109 ZJH 明细（同目录、「cpk汇总」换「cpk明细」）
    m_strExportDir = QFileInfo(strSum).absolutePath();            // 20261109 ZJH 下次另存框从这里开
    m_bExporting = true;                                          // 20261109 ZJH 在导
    m_strExportNote = tr("正在导出 2 份 CSV（%1 件）…").arg(snap.vecParts.size());   // 20261109 ZJH 提示行说在做
    if (!m_pExportIo) m_pExportIo = std::make_unique<BackgroundIo>(QStringLiteral("CpkStatsExport"));   // 20261109 ZJH 第一次导出才起线程
    CpkStatsPage* pSelf = this;   // 20261109 ZJH 只带进收尾（收尾在界面线程跑、本页析构之后不跑：BackgroundIo 的约定）；活里不碰它
    // 20261109 ZJH 活：只碰按值抓进去的快照与路径；看停止标志（程序退出时作废，不留半截文件）
    m_pExportIo->post([pSelf, snap, strSum, strDet](const std::atomic_bool& bShutdown) -> BackgroundIo::Done {
        QString strErr;                                                                // 20261109 ZJH 没成的原因
        const bool bOk = cpkWriteExport(snap, strSum, strDet, bShutdown, &strErr);    // 20261109 ZJH 写两份
        const int nParts = static_cast<int>(snap.vecParts.size());                     // 20261109 ZJH 几件
        return [pSelf, bOk, strSum, strDet, nParts, strErr] { pSelf->finishExport(bOk, strSum, strDet, nParts, strErr); };   // 20261109 ZJH 收尾回界面线程
    }, [pSelf, strSum, strDet](const QString& strWhy) {           // 20261109 ZJH 活抛了异常（不该发生）：当成没成
        pSelf->finishExport(false, strSum, strDet, 0, strWhy);    // 20261109 ZJH 照常收尾（放开按钮）
    });
    refreshNote();                                  // 20261109 ZJH 提示行说在导
    syncExportButton();                             // 20261109 ZJH 置灰（在导）
    return true;                                    // 20261109 ZJH 开导了
}

// 20261109 ZJH 导出收尾（界面线程）
void CpkStatsPage::finishExport(bool bOk, const QString& strSummary, const QString& strDetail, int nParts, const QString& strWhy) {
    m_bExporting = false;   // 20261109 ZJH 导完了
    // 20261109 ZJH 成了：几件 + 两份全路径各一行（明细已存在时是覆盖的）；没成：原因
    m_strExportNote = bOk ? tr("已导出 2 份（%1 件）：\n%2\n%3").arg(nParts).arg(QDir::toNativeSeparators(strSummary), QDir::toNativeSeparators(strDetail))
                          : tr("导出没成：%1").arg(strWhy);
    refreshNote();                            // 20261109 ZJH 提示行跟上
    syncExportButton();                       // 20261109 ZJH 放开按钮
}

}   // namespace quartz::ui
