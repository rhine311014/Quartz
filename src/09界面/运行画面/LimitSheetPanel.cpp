// 20260925 ZJH B8：判定上下限总表面板（见 LimitSheetPanel.h 头注）
#include "LimitSheetPanel.h"
#include "I18n.h"   // 20260930 ZJH P6g：trTool（插件给的检查项名 / 单位按界面语言上屏）
#include "RunSummary.h"   // 20261104 ZJH P3d：resultToneColor（判定格与「最近一次」页同一套颜色档）
#include "Theme.h"   // 越限的实测用 NG 字色、说明用次要字色
#include "PermGuard.h"   // 20261111 ZJH S4 评审 S13：写入前现问「改参数」权限（setRows 之后自动登出也不按旧权限写）
#include "IconNames.h"       // 20261028 ZJH P3-g：空状态图标名
#include "ThemedWidgets.h"   // 20261028 ZJH P3-g：空状态（20261028 ZJH P3-h：口径收进 ⓘ，InfoTip 也在这里）
#include "UiMetrics.h"       // 20261102 ZJH P3-3：applyFontRole（表头下那行小字报「辅助」字号）

#include <QDialog>               // 20261111 ZJH S4a：「± 公差…」小对话框
#include <QDialogButtonBox>      // 20261111 ZJH S4a：对话框的写入 / 取消
#include <QDoubleSpinBox>
#include <QMenu>                 // 20261111 ZJH S4a：行右键菜单
#include <QRadioButton>          // 20261111 ZJH S4a：绝对值 / 百分比二选一
#include <QFont>         // 20261104 ZJH P3d：突出的工具那几行加粗
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QMetaObject>   // 延后重铺表格
#include <QPushButton>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QVBoxLayout>

#include <algorithm>   // 20261104 ZJH P3d：stable_sort（突出的工具排前）、min / max
#include <cmath>

namespace quartz::ui {

namespace {
constexpr int kColItem = 0;   // 检查项（节点 · 名字 单位）
constexpr int kColMin  = 1;   // 下限（可改）
constexpr int kColSeen = 2;   // 实测（只读）
constexpr int kColMax  = 3;   // 上限（可改）
constexpr int kColVerdict = 4;   // 20261104 ZJH P3d：判定（只读：最近一次 OK / NG / 缺值）

// 20261104 ZJH P3d：判定格的颜色档——与「最近一次」页同一套（合格绿、不合格红、缺值琥珀、不判次要色）
ResultTone verdictTone(LatestVerdict verdict) {
    switch (verdict) {   // 20261104 ZJH 逐种
    case LatestVerdict::Ok:      return ResultTone::Ok;     // 20261104 ZJH 合格：绿
    case LatestVerdict::Ng:      return ResultTone::Ng;     // 20261104 ZJH 不合格：红
    case LatestVerdict::Missing: return ResultTone::Warn;   // 20261104 ZJH 缺值：琥珀（同原型 pill.miss）
    case LatestVerdict::None:    break;                     // 20261104 ZJH 不判：落到下面
    }
    return ResultTone::Dim;   // 20261104 ZJH AI 说明行：次要色
}

QString undoKey(const QString& strNode, const QString& strKey) { return strNode + QLatin1Char('|') + strKey; }  // 20261031 ZJH 撤回记录的键「节点|参数键」

// 20260925 ZJH 按小数位取整：写回的数与参数表显示的一致（同改限小窗 / 判定页）
double roundTo(double d, int nDecimals) {
    if (std::abs(d) >= 1e9) return d;   // 哨兵不取整
    const double dScale = std::pow(10.0, qBound(0, nDecimals, 10));  // 20261031 ZJH 10 的小数位次方（位数夹在 0 到 10）
    return std::round(d * dScale) / dScale;  // 20261031 ZJH 放大、四舍五入、再缩回
}

// 20261102 ZJH P3-4：总表用的表格——只多一个「此刻有没有格子开着输入框」（QAbstractItemView::state() 是保护成员，宿主推迟刷新要问它）
class LimitTable : public QTableWidget {
public:   // 20261102 ZJH 对总表本身公开
    using QTableWidget::QTableWidget;   // 20261102 ZJH 构造照原样
    bool editingNow() const { return state() == QAbstractItemView::EditingState; }   // 20261102 ZJH 输入框开着 = 编辑态
};
}

// 20261031 ZJH 建表头、限值总表、空状态与底部按钮行
LimitSheetPanel::LimitSheetPanel(QWidget* pParent) : QWidget(pParent) {
    auto* pRoot = new QVBoxLayout(this);     // 20261031 ZJH 竖向：表头行、表格、底部按钮行
    pRoot->setContentsMargins(0, 0, 0, 0);   // 20261031 ZJH 面板不留边
    m_pHead = new QLabel(this);              // 20261031 ZJH 表头字：工位、项数、只读原因
    m_pHead->setTextFormat(Qt::PlainText);   // 工位名、节点名来自方案
    m_pHead->setWordWrap(true);              // 20261031 ZJH 表头字可能较长，允许折行
    // 20261028 ZJH P3-h（设计 §8，审核 V13）：表头一行 = 表头字 + 右端 ⓘ（改限口径收进 ⓘ，原来是表下面一段常驻小字）
    auto* pHeadRow = new QHBoxLayout;                 // 20261028 ZJH 表头一行
    pHeadRow->addWidget(m_pHead, 1);                  // 20261028 ZJH 表头字吃满（动态：工位 + 数据来源 + 只读原因）
    // 20260925 ZJH 口径写在表下：改了就生效但不存盘、SPC 会重新计数——这两件事不说，用户会以为点了就存了、或以为 SPC 坏了
    // 20261028 ZJH P3-h：这段口径收进表头右端的 ⓘ（原字原样）
    auto* pTip = new InfoTip(tr("双击下限 / 上限直接改，改完立即生效（下一件起）；清空或写「不限」= 放开这一边。"
                                "不单独存盘：用「保存」或 Ctrl+S。改限之后，生产 SPC 这一项会重新计数。"), this);
    pHeadRow->addWidget(pTip, 0, Qt::AlignTop);       // 20261028 ZJH 贴表头第一行
    pRoot->addLayout(pHeadRow);   // 20261028 ZJH 表头一行摆在表格上面
    // 20261102 ZJH P3-3（用户 11-01 现场走查第 10 条「要双击格子才能改，界面上没有提示」）：表头下一行小字说怎么改（一行、辅助字号、次要字色；不折行）。
    // 有行且可改才露（setRows 摆）；口径的长说明仍在表头右端的 ⓘ
    m_pEditHint = new QLabel(tr("双击下限 / 上限格子输入，回车生效"), this);
    m_pEditHint->setObjectName(QStringLiteral("limitEditHint"));   // 20261102 ZJH 用例 / 样式按名字找
    applyFontRole(m_pEditHint, FontRole::Caption);                 // 20261102 ZJH 辅助字号（比表头小一号）
    // 20261102 ZJH 次要字色跟主题（切主题重套）
    const auto fnHintColor = [this] { m_pEditHint->setStyleSheet(QStringLiteral("color: %1;").arg(Theme::instance().tokens().colorTextDim.name())); };   // i18n: skip（样式表）
    fnHintColor();   // 20261102 ZJH 先套一次
    connect(&Theme::instance(), &Theme::changed, m_pEditHint, fnHintColor);   // 20261102 ZJH 主题一换就重套
    m_pEditHint->hide();              // 20261102 ZJH 起始没有行：不露
    pRoot->addWidget(m_pEditHint);    // 20261102 ZJH 摆在表头下、表格上

    m_pTable = new LimitTable(this);                  // 20261031 ZJH 限值总表（20261102 ZJH P3-4：能问编辑态的那一种）
    m_pTable->setColumnCount(5);                      // 20261031 ZJH 四列：检查项、下限、实测、上限（20261104 ZJH P3d：加第五列「判定」）
    m_pTable->setHorizontalHeaderLabels({tr("检查项"), tr("下限"), tr("实测"), tr("上限"), tr("判定")});  // 20261031 ZJH 列表头（20261104 ZJH P3d：判定列排最后，前四列下标不变）
    m_pTable->verticalHeader()->setVisible(false);    // 20261031 ZJH 不要行号列
    m_pTable->setSelectionBehavior(QAbstractItemView::SelectItems);                  // 20261031 ZJH 按格子选，好双击改某一格
    // 20260925 ZJH 双击（或选中后再点、或按 F2）进编辑；列宽 Interactive、填完量一次（ResizeToContents 配逐项 setItem 是 O(n²)）
    m_pTable->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::SelectedClicked | QAbstractItemView::EditKeyPressed);
    m_pTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);    // 20261031 ZJH 列宽可拖，填完再量一次
    m_pTable->horizontalHeader()->setStretchLastSection(false);                      // 20261031 ZJH 末列不拉伸
    connect(m_pTable, &QTableWidget::cellChanged, this, &LimitSheetPanel::onCellChanged);  // 20261031 ZJH 格子改了：当用户输入处理
    // 20261111 ZJH S4a：选中行变了 → 底部「± 公差…」的可用性跟着变；右键弹行菜单（± 公差 / 本行按图集）
    connect(m_pTable, &QTableWidget::currentCellChanged, this, [this] { refreshToleranceButton(); });
    m_pTable->setContextMenuPolicy(Qt::CustomContextMenu);   // 20261111 ZJH S4a：右键走自定义菜单
    connect(m_pTable, &QWidget::customContextMenuRequested, this, &LimitSheetPanel::onRowContextMenu);   // 20261111 ZJH S4a：右键位置（表格视口坐标）
    pRoot->addWidget(m_pTable, 1);     // 20261031 ZJH 表格吃满剩余高度
    // 20261028 ZJH P3-g（审核 V12）：这个工位还没有可改的判定项时，表格位摆空状态（原来只在表头写一长句、下面一张空表）
    m_pEmpty = new EmptyState(this);   // 20261028 ZJH 空状态（归本面板所有）
    // 20261028 ZJH 图标 + 标题 + 下一步（20261102 ZJH P3-4：下一步改成「试跑一帧 / 开线」——试跑的检查项也算进来了，图集模拟运行仍认）
    m_pEmpty->setContent(QString::fromLatin1(icons::kListChecks), tr("还没有可改的判定项"), tr("先点「试跑一帧」（相机来源还没有调机图时，先「用最新一帧」或「从文件打开…」），或启动产线跑一轮"));   // 20261112 ZJH 评审建议 7：补上没有调机图时走得通的做法
    m_pTable->hide();   // 20261028 ZJH P3-gi 评审 7：起始还没有行——先摆空状态（同报警面板、图集；setRows 按有没有行换），不先露一张空表
    pRoot->addWidget(m_pEmpty, 1);   // 20261028 ZJH 与表格同一格位（两者只露一个）

    // ---- 底部一行：按图集 + 边距 + 撤回 ----
    auto* pRow = new QHBoxLayout;    // 20261031 ZJH 底部按钮行，横向
    m_pBtnImageSet = new QPushButton(tr("全部按图集"), this);  // 20261031 ZJH 「全部按图集」按钮
    // 20261031 ZJH 悬停说按图集定限怎么算、先做哪一步
    m_pBtnImageSet->setToolTip(tr("有图集统计的项，按图集里的极值 ± 边距（按极差）定上下限——新尺寸一次设完。"
                                              "先在第 ② 步对图集「模拟运行」"));
    connect(m_pBtnImageSet, &QPushButton::clicked, this, &LimitSheetPanel::onApplyImageSet);  // 20261031 ZJH 点了：按图集给全部有统计的项定限
    m_pMargin = new QDoubleSpinBox(this);  // 20261031 ZJH 「按图集」的边距框
    m_pMargin->setRange(0.0, 1000.0);      // 20261031 ZJH 边距 0 到 1000 %
    m_pMargin->setDecimals(1);   // 20261031 ZJH 一位小数
    m_pMargin->setValue(10.0);   // 与节点设置窗口判定页「按图集」同一个缺省：极值再放宽一成
    m_pMargin->setPrefix(tr("边距 "));       // 20261031 ZJH 前缀「边距」
    m_pMargin->setSuffix(QStringLiteral(" %"));  // 20261031 ZJH 后缀百分号
    m_pBtnRevert = new QPushButton(this);        // 20261031 ZJH 「撤回本页改动」按钮，文字由 refreshRevertButton 定
    connect(m_pBtnRevert, &QPushButton::clicked, this, &LimitSheetPanel::onRevert);  // 20261031 ZJH 点了：逐键写回原值
    // 20261104 ZJH P3d（设计 §4 P3「判定」：按钮 全部按图集 / 按最近 20 件定上下限 / 边距 / 撤回本页改动）：「按最近 20 件」用产线近期实测（SPC 序列），
    // 算法同「全部按图集」（极值 ± 边距，按极差）；改了就生效、整批一步撤销（不弹确认：Ctrl+Z 一步退回）
    m_pBtnRecent = new QPushButton(tr("按最近 %1 件定上下限").arg(kRecentPieces), this);
    m_pBtnRecent->setObjectName(QStringLiteral("limitRecentButton"));   // 20261104 ZJH 用例按名字找
    connect(m_pBtnRecent, &QPushButton::clicked, this, &LimitSheetPanel::onApplyRecent);   // 20261104 ZJH 点了：按最近 20 件给有产线实测的项定限
    m_pRecentNote = new QLabel(this);            // 20261104 ZJH 「只有 N 件，按这 N 件算」
    m_pRecentNote->setObjectName(QStringLiteral("limitRecentNote"));    // 20261104 ZJH 用例按名字找
    m_pRecentNote->setTextFormat(Qt::PlainText); // 20261104 ZJH 纯文本
    m_pRecentNote->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);   // 20261104 ZJH 横向不报最小宽：这一句不撑窗口（全文在悬停）
    applyFontRole(m_pRecentNote, FontRole::Caption);   // 20261104 ZJH 辅助字号
    // 20261104 ZJH 琥珀字（不够数是要人留意的事），跟主题
    const auto fnNoteColor = [this] { m_pRecentNote->setStyleSheet(QStringLiteral("color: %1;").arg(Theme::instance().tokens().colorWarnText.name())); };   // i18n: skip（样式表）
    fnNoteColor();   // 20261104 ZJH 先套一次
    connect(&Theme::instance(), &Theme::changed, m_pRecentNote, fnNoteColor);   // 20261104 ZJH 主题一换就重套
    m_pRecentNote->hide();                       // 20261104 ZJH 起始没有行：不露
    pRow->addWidget(m_pBtnImageSet);             // 20261031 ZJH 从左到右：按图集
    pRow->addWidget(m_pBtnRecent);               // 20261104 ZJH P3d：按最近 20 件
    pRow->addWidget(m_pMargin);                  // 20261031 ZJH 边距框（两颗共用）
    // 20261111 ZJH S4a（节点设置窗口判定页每行「±」搬进总表）：选中一行，按「± 公差…」问公差与绝对 / 百分比，按该项最近一次实测的中位数一次写上下限；
    // 不选中 / 没有实测 / 只读时灰着、悬停说原因（refreshToleranceButton）。右键行菜单也有（± 公差 / 本行按图集）
    m_pBtnTol = new QPushButton(tr("± 公差…"), this);
    m_pBtnTol->setObjectName(QStringLiteral("limitToleranceButton"));   // 20261111 ZJH 用例按名字找
    connect(m_pBtnTol, &QPushButton::clicked, this, &LimitSheetPanel::onTolerance);   // 20261111 ZJH 点了：弹公差小对话框
    pRow->addWidget(m_pBtnTol);                  // 20261111 ZJH 放在边距框后面
    pRow->addWidget(m_pRecentNote, 1);           // 20261104 ZJH P3d：「只有 N 件」吃掉中间（藏着时弹簧顶上）
    pRow->addStretch(1);  // 20261031 ZJH 中间留空，撤回按钮靠右
    pRow->addWidget(m_pBtnRevert);               // 20261031 ZJH 撤回按钮
    pRoot->addLayout(pRow);                      // 20261031 ZJH 按钮行放在最下面

    // 20261028 ZJH P3-h：原来这里表下的口径说明（次要色，P3-e 登记成跟主题）挪到表头右端的 ⓘ
    refreshRevertButton();
    refreshRecentButton();   // 20261104 ZJH P3d：起始没有行——灰着、悬停说原因
    refreshToleranceButton();   // 20261111 ZJH S4a：起始没选中行——灰着、悬停说先选一行
}

// 20261031 ZJH 换一批行：重写表头、按有没有行换表格或空状态、重铺并刷撤回按钮
void LimitSheetPanel::setRows(const QString& strStation, const QVector<LimitSheetRow>& vecRows, const QString& strReadOnlyNote) {
    ++m_nFills;   // 20261102 ZJH P3-4：换过一回（用例数刷新次数）
    if (strStation != m_strStation) m_mapOriginal.clear();   // 换了工位：撤回记录属于另一个工位，作废
    if (strStation != m_strStation) m_mapRuleOriginal.clear();   // 20261104 ZJH P3 评审第 11 条：规则那一份同理
    m_strStation = strStation;  // 20261031 ZJH 记下工位
    m_vecRows = vecRows;        // 20261031 ZJH 记下行
    m_mapOrder.clear();         // 20261104 ZJH P3d：记下给的原顺序（突出 / 取消突出按它排）
    for (int i = 0; i < m_vecRows.size(); ++i) {   // 20261104 ZJH 逐行记「节点|来源|名称」→ 第几
        const LimitSheetRow& r = m_vecRows.at(i);  // 20261104 ZJH 这一行
        m_mapOrder.insert(r.strNode + QLatin1Char('|') + r.strSource + QLatin1Char('|') + r.strItem, i);   // 20261104 ZJH 同 buildLimitSheet 的去重键
    }
    m_bReadOnly = !strReadOnlyNote.isEmpty();                // 20261031 ZJH 有只读原因就整表只读
    m_strReadOnlyNote = strReadOnlyNote;                     // 20261111 ZJH S4a：记下原因（「± 公差…」灰着时悬停写它）
    // 表头：哪个工位、多少项、有几项有图集；只读时写原因
    int nImageSet = 0;
    int nLimits = 0;   // 20261027 ZJH A1 评审次要：说明行（AI 工具自带判定）不算「判定限」
    for (const LimitSheetRow& row : m_vecRows) {  // 20261031 ZJH 数有图集的项与真正的判定限项
        if (row.bHasImageSet) ++nImageSet;        // 20261031 ZJH 有图集统计
        if (!row.bSelfJudged) ++nLimits;          // 20261031 ZJH 不是说明行才算判定限
    }
    // 20261028 ZJH P3-g：没有行时表头只写工位名，「还没有可改的判定项」与下一步改由下面的空状态说
    QString strHead = m_vecRows.isEmpty()
        ? tr("工位「%1」").arg(strStation)   // 20261028 ZJH 没有行：只写工位名
        : tr("工位「%1」 · %2 项判定限，%3 项有图集统计").arg(strStation).arg(nLimits).arg(nImageSet);
    m_pEmpty->setVisible(m_vecRows.isEmpty());   // 20261028 ZJH P3-g：没有行 → 空状态代替表格
    m_pTable->setVisible(!m_vecRows.isEmpty());   // 20261028 ZJH 有行才摆表
    if (m_bReadOnly) strHead += tr("\n只读：%1").arg(strReadOnlyNote);  // 20261031 ZJH 只读：表头第二行写原因
    m_pHead->setText(strHead);                    // 20261031 ZJH 写上表头
    m_pEditHint->setVisible(!m_vecRows.isEmpty() && !m_bReadOnly);   // 20261102 ZJH P3-3：有行且可改才说怎么改（只读时表头已写原因）
    m_pBtnImageSet->setEnabled(!m_bReadOnly && nImageSet > 0);       // 20261031 ZJH 有图集且可改时才能「全部按图集」
    applyFocusOrder();      // 20261104 ZJH P3d：突出的工具排前（换了一批行照样按它排）
    refreshRecentButton();  // 20261104 ZJH P3d：「按最近 20 件」按新行的产线实测摆（边距框按两颗任一能点摆）
    refill();  // 20261031 ZJH 按新行重铺表格
    refreshRevertButton();  // 20261031 ZJH 撤回按钮跟着刷新
}

// 20261031 ZJH 按行重铺整张表：检查项、下限、实测、上限四格
void LimitSheetPanel::refill() {
    // 20261111 ZJH S4 评审 S5：重铺前记下当前行的身份与列，重铺后恢复（setRowCount(0) 会丢掉当前行，「± 公差…」随之变灰）
    const int nCurRow = m_pTable->currentRow();
    const int nCurCol = m_pTable->currentColumn();
    const QString strCurIdentity = (nCurRow >= 0 && nCurRow < m_vecRows.size()) ? identityOf(m_vecRows.at(nCurRow)) : QString();
    const QSignalBlocker blocker(m_pTable);   // 填表不算用户改格子
    m_bFilling = true;                        // 20261031 ZJH 填表期间格子变化不当用户输入
    const ThemeTokens& tk = Theme::instance().tokens();  // 20261031 ZJH 主题色：灰字与 NG 字
    m_pTable->setUpdatesEnabled(false);                  // 20261031 ZJH 填表期间不重绘
    m_pTable->setRowCount(0);                 // 20261031 ZJH 清空旧行
    for (int i = 0; i < m_vecRows.size(); ++i) {         // 20261031 ZJH 每行一个检查项
        const LimitSheetRow& row = m_vecRows.at(i);      // 20261031 ZJH 这一行的数据
        m_pTable->insertRow(i);               // 20261031 ZJH 插入新的一行
        // 检查项：「节点 · 名字（单位）」；悬停给出来源键，查配置时对得上
        // 20260930 ZJH P6g：项名与单位上屏译（行里存的是原文：去重、对图集统计、取产线值都按原文）
        QString strItem = QStringLiteral("%1 · %2").arg(row.strNode, trTool(row.strItem));
        if (!row.strUnit.isEmpty()) strItem += tr("（%1）").arg(trTool(row.strUnit));          // 20261031 ZJH 有单位就在括号里补上
        auto* pItem = new QTableWidgetItem(strItem);  // 20261031 ZJH 检查项格
        pItem->setFlags(pItem->flags() & ~Qt::ItemIsEditable);  // 20261031 ZJH 检查项不可改
        // 20261031 ZJH 悬停：说明行说阈值在工具里改，其余给来源与两个键名
        pItem->setToolTip(row.bSelfJudged ? tr("这个 AI 工具的判定阈值（置信度、异常分数、各类面积……）在工具自己的参数里改")   // 20261027 ZJH A1 评审次要
                                          : tr("%1\n下限键：%2\n上限键：%3").arg(row.strSource,
                          row.keys.strMinKey.isEmpty() ? QStringLiteral("—") : row.keys.strMinKey,
                          row.keys.strMaxKey.isEmpty() ? QStringLiteral("—") : row.keys.strMaxKey));
        if (!m_strFocusNode.isEmpty() && row.strNode == m_strFocusNode) {   // 20261104 ZJH P3d：选中的判定工具自己的项——加粗（已排在最前）
            QFont fBold = m_pTable->font();   // 20261104 ZJH 跟表的字号
            fBold.setBold(true);              // 20261104 ZJH 粗
            pItem->setFont(fBold);            // 20261104 ZJH 用上
        }
        m_pTable->setItem(i, kColItem, pItem);  // 20261031 ZJH 放进检查项列
        // 下限 / 上限：没有这一边的键、或只读时不可编辑
        auto makeLimit = [&](bool bLower) {
            // 20261031 ZJH 这一边有没有参数键
            const bool bHasKey = !(bLower ? row.keys.strMinKey : row.keys.strMaxKey).isEmpty();
            auto* p = new QTableWidgetItem(limitCellText(bLower ? row.dMin : row.dMax, bHasKey, row.nDecimals));  // 20261031 ZJH 按现值写成「—」「不限」或数
            p->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);  // 20261031 ZJH 数字右对齐
            if (!bHasKey || m_bReadOnly) {  // 20261031 ZJH 没这一边的键或只读：不可改、灰字
                p->setFlags(p->flags() & ~Qt::ItemIsEditable);       // 20261031 ZJH 不可改
                p->setForeground(tk.colorTextDim);                   // 20261031 ZJH 灰字
            }
            return p;  // 20261031 ZJH 交回造好的格子
        };
        m_pTable->setItem(i, kColMin, makeLimit(true));  // 20261031 ZJH 下限格
        m_pTable->setItem(i, kColMax, makeLimit(false));  // 20261031 ZJH 上限格
        // 实测：只读；越限用 NG 字色；悬停给均值与 σ
        auto* pSeen = new QTableWidgetItem(seenCellText(row));  // 20261031 ZJH 实测格
        pSeen->setFlags(pSeen->flags() & ~Qt::ItemIsEditable);  // 20261031 ZJH 实测不可改
        if (row.seen == LimitSheetRow::Seen::None) pSeen->setForeground(tk.colorTextDim);  // 20261031 ZJH 未运行：灰字
        else if (row.bOutside) pSeen->setForeground(tk.colorNgText);                       // 20261031 ZJH 越限：NG 字色
        if (row.seen == LimitSheetRow::Seen::Trial || row.seen == LimitSheetRow::Seen::LastPiece) {   // 20261112 ZJH 走查修复二评审 I3 / I4 / 建议 5：最近一次的值——悬停写真实最小 / 最大、来源、基准，并说清两列的口径
            const QString strSrc = row.seen == LimitSheetRow::Seen::LastPiece ? tr("产线最近一件") : tr("最近一次试跑");   // 20261112 ZJH 来源
            const QString strBase = row.nTolCount > 1 ? tr("（± 公差的基准是本件 %1 个值的中位数 %2）").arg(row.nTolCount).arg(QString::number(row.dMean, 'g', 6)) : QString();   // 20261112 ZJH 多值说基准
            pSeen->setToolTip(tr("%1：最小 %2  最大 %3%4\n越限按当前限值判；判定列按上一次运行时的限值判，重跑后更新").arg(strSrc, QString::number(row.dSeenMin, 'g', 6), QString::number(row.dSeenMax, 'g', 6), strBase));
        } else if (row.seen != LimitSheetRow::Seen::None) {            // 20261031 ZJH 有数据：悬停写来源、样本数、极值、均值（图集补标准差）
            // 20261031 ZJH 悬停：来源、样本数、最小、最大、均值，图集再补标准差
            pSeen->setToolTip(tr("%1 %2 个样本\n最小 %3  最大 %4  均值 %5%6")
                                  .arg(row.seen == LimitSheetRow::Seen::ImageSet ? tr("图集") : (row.seen == LimitSheetRow::Seen::Trial ? tr("最近一次试跑") : tr("产线近期")))   // 20261112 ZJH 走查修复二项 2：试跑值也写明来源
                                  .arg(row.n)
                                  .arg(QString::number(row.dSeenMin, 'g', 6), QString::number(row.dSeenMax, 'g', 6),
                                       QString::number(row.dMean, 'g', 6),
                                       row.seen == LimitSheetRow::Seen::ImageSet ? QStringLiteral("  σ %1").arg(QString::number(row.dSigma, 'g', 4)) : QString()));
        }
        m_pTable->setItem(i, kColSeen, pSeen);  // 20261031 ZJH 放进实测列
        // 20261104 ZJH P3d：判定格——最近一次这一项 OK / NG / 缺值（与步骤条「判定」那一步同一份检查项），颜色同「最近一次」页
        auto* pVerdict = new QTableWidgetItem(latestVerdictText(row.latest));   // 20261104 ZJH 判定格
        pVerdict->setFlags(pVerdict->flags() & ~Qt::ItemIsEditable);            // 20261104 ZJH 只读
        pVerdict->setTextAlignment(Qt::AlignCenter);                            // 20261104 ZJH 居中（同原型的小胶囊）
        pVerdict->setForeground(resultToneColor(verdictTone(row.latest), tk));  // 20261104 ZJH 颜色档同「最近一次」
        // 20261104 ZJH 悬停：量到的写实测；缺值说为什么；说明行说判定在工具里
        if (row.latest == LatestVerdict::None) {
            pVerdict->setToolTip(tr("这个 AI 工具自己判（阈值在工具里），这里不另判"));
        } else if (row.latest == LatestVerdict::Missing && row.bNoValue) {   // 20261112 ZJH 评审 B1：旧值作废的缺值：说原因与怎么办
            pVerdict->setToolTip(tr("需重跑：上游改过（或这个工具这次没量出值），旧值已作废——重跑一遍（点「试跑一帧」）后才有值"));
        } else if (row.latest == LatestVerdict::Missing) {
            pVerdict->setToolTip(tr("缺值：最近一次（试跑或产线）没有这一项的实测——没跑到这个工具，或者没量出来"));
        } else {
            pVerdict->setToolTip(tr("最近一次（试跑或产线）的判定，实测 %1；改了上下限，下一次试跑 / 下一件起按新限判")
                                     .arg(QString::number(row.dLatest, 'g', 6)));
        }
        m_pTable->setItem(i, kColVerdict, pVerdict);   // 20261104 ZJH 放进判定列
    }
    m_pTable->resizeColumnsToContents();   // 填完量一次
    for (int c = 0; c < m_pTable->columnCount(); ++c) {  // 20261031 ZJH 每列封顶 220 像素
        if (m_pTable->columnWidth(c) > 220) m_pTable->setColumnWidth(c, 220);   // 单列封顶：面板只占右栏一窄条
    }
    m_pTable->setUpdatesEnabled(true);                   // 20261031 ZJH 填完恢复重绘
    m_bFilling = false;  // 20261031 ZJH 填表结束
    if (!strCurIdentity.isEmpty()) {   // 20261111 ZJH S5：恢复当前行（还在表里才恢复；信号被挡着：不触发编辑）
        const int nBack = rowOfIdentity(strCurIdentity);
        if (nBack >= 0) m_pTable->setCurrentCell(nBack, std::max(0, nCurCol));
    }
    refreshToleranceButton();   // 20261111 ZJH S4a：重铺后选中行没了（信号被挡住）：按钮按新状态摆
}

// 20261031 ZJH 用户改了下限或上限格：解析、取整、查合法、写回方案，再在底栏说结果
void LimitSheetPanel::onCellChanged(int nRow, int nCol) {
    if (m_bFilling || m_bReadOnly) return;  // 20261031 ZJH 程序填表或只读：不处理
    if (nRow < 0 || nRow >= m_vecRows.size() || (nCol != kColMin && nCol != kColMax)) return;  // 20261031 ZJH 行号越界或不是限值列：不处理
    const bool bLower = nCol == kColMin;    // 20261031 ZJH 改的是下限还是上限
    const LimitSheetRow& row = m_vecRows.at(nRow);  // 20261031 ZJH 这一行的数据
    QTableWidgetItem* pCell = m_pTable->item(nRow, nCol);  // 20261031 ZJH 被改的格子
    if (!pCell) return;      // 20261031 ZJH 格子不在（不该发生）：不处理
    double dNew = 0.0;       // 20261031 ZJH 解析出的新值
    double dWritten = 0.0;   // 20260925 ZJH P3 复查 R8：真正写进方案的值（可能被规格钳过）
    QString strErr;          // 20261031 ZJH 失败原因，空 = 成功
    if (!parseLimitCell(pCell->text(), bLower, &dNew)) {  // 20261031 ZJH 敲的不是数也不是「不限」
        strErr = tr("「%1」不是数——写数，或清空 / 写「不限」放开这一边").arg(pCell->text().trimmed());  // 20261031 ZJH 原因：不是数
    } else {                 // 20261031 ZJH 是数或「不限」
        dNew = roundTo(dNew, row.nDecimals);              // 20261031 ZJH 按参数规格的小数位取整
        // 与另一边一起查：下限不能大于上限（写反之后每一件都判 NG）
        const double dMinCheck = bLower ? dNew : row.dMin;  // 20261031 ZJH 拿来查合法性的下限
        const double dMaxCheck = bLower ? row.dMax : dNew;  // 20261031 ZJH 拿来查合法性的上限
        strErr = limitEditError(row.keys, dMinCheck, dMaxCheck);  // 20261031 ZJH 查有没有写反
        if (strErr.isEmpty() && dNew == (bLower ? row.dMin : row.dMax)) {  // 20261031 ZJH 合法但与现值一样
            // 没改（比如只是把 12.50 敲成 12.5）：不写、不记审计，把格子摆回规范写法
            QMetaObject::invokeMethod(this, [this] { refill(); }, Qt::QueuedConnection);
            return;  // 20261031 ZJH 不写也不报
        }
        if (strErr.isEmpty()) writeLimit(nRow, bLower, dNew, &dWritten, &strErr);  // 20261031 ZJH 合法且有变化：写回方案
    }
    const QString strSide = bLower ? tr("下限") : tr("上限");  // 20261031 ZJH 底栏提示里写下限还是上限
    if (!strErr.isEmpty()) {  // 20261031 ZJH 失败：说原因
        emit hintRequested(tr("「%1」%2没改：%3").arg(trTool(row.strItem), strSide, strErr), 6000);  // 20261031 ZJH 停留 6 秒
    } else if (dWritten != dNew) {  // 20261031 ZJH 写成了但被规格钳过
        // 20260925 ZJH P3 复查 R8：规格把它钳了——照实说写进去的是多少，不说用户敲的那个数
        // 20261031 ZJH 说实际写成的值，停留 8 秒
        emit hintRequested(tr("「%1」%2超出这个参数的范围，已按规格写成 %3（下一件起生效，未存盘）")
                               .arg(trTool(row.strItem), strSide, limitCellText(dWritten, true, row.nDecimals)), 8000);
    } else {  // 20261031 ZJH 照写成功
        emit hintRequested(tr("「%1」%2已改为 %3，下一件起生效（未存盘）").arg(trTool(row.strItem), strSide, limitCellText(dNew, true, row.nDecimals)), 4000);  // 20261031 ZJH 停留 4 秒
    }
    // 成功：显示规范写法与新的越限判断；失败：格子退回原值。**延后一拍**重铺：本槽是在这个格子的 setData 里发出来的，
    // 当场 setRowCount(0) 会删掉正在提交的那个格子，从它自己的调用栈底下抽走对象
    QMetaObject::invokeMethod(this, [this] { refill(); }, Qt::QueuedConnection);
}

// 20261111 ZJH S4 评审 S8：计算节点的规则项——两个限值一次交宿主（改 rules 原文那一条、整段写回一次），撤回按「节点|规则名」另记。
// writeLimit 的规则分支与批写（writeProposals）共用：原来先写下限再写上限，rules 整段写两次（两条审计、中间还有瞬时写反）
bool LimitSheetPanel::writeRuleBoth(int nRow, double dMinNew, double dMaxNew, QString* pErr) {
    LimitSheetRow& row = m_vecRows[nRow];  // 20261111 ZJH 这一行（要改它）
    if (!m_fnWriteRule) { if (pErr) *pErr = tr("这一项的限值在计算工具的规则里：这里接不上写回，到它的规则页改"); return false; }   // 20261104 ZJH 没接写回
    if (!m_fnWriteRule(m_strStation, row.strNode, row.keys.strRuleItem, dMinNew, dMaxNew, pErr)) return false;   // 20261104 ZJH 宿主写回，失败时原因填进 pErr
    const QString strUndo = undoKey(row.strNode, row.keys.strRuleItem);   // 20261104 ZJH 撤回记录的键「节点|规则名」
    if (!m_mapRuleOriginal.contains(strUndo)) m_mapRuleOriginal.insert(strUndo, qMakePair(row.dMin, row.dMax));   // 20261104 ZJH 只记第一次改之前的一对
    row.dMin = dMinNew;    // 20261104 ZJH 行里的现值跟上
    row.dMax = dMaxNew;    // 20261104 ZJH 同上
    recomputeSeen(row);    // 20261104 ZJH 超限件数按新限值重算
    emit limitWritten(m_strStation, row.strNode, QStringLiteral("rules"), row.keys.strRuleItem);   // 20261104 ZJH 宿主登记撤销、刷新（键就是参数 rules；带规则名，合并键按条分）
    refreshRevertButton(); // 20261104 ZJH 撤回按钮上的条数跟着变
    return true;           // 20261104 ZJH 写成了
}

// 20261031 ZJH 写一边的限值进方案：记撤回、更新行与实测、发信号
bool LimitSheetPanel::writeLimit(int nRow, bool bLower, double dValue, double* pWritten, QString* pErr) {
    LimitSheetRow& row = m_vecRows[nRow];  // 20261031 ZJH 这一行（要改它）
    // 20261104 ZJH P3 评审第 11 条：计算节点的规则项——两边一起交宿主（20261111 ZJH S8：抽成 writeRuleBoth）
    if (row.keys.isRule()) {
        const double dMinNew = bLower ? dValue : row.dMin;   // 20261104 ZJH 改后的下限（改的是上限就照旧）
        const double dMaxNew = bLower ? row.dMax : dValue;   // 20261104 ZJH 改后的上限（改的是下限就照旧）
        if (!writeRuleBoth(nRow, dMinNew, dMaxNew, pErr)) return false;   // 20261111 ZJH 写失败：原因已填进 pErr
        if (pWritten) *pWritten = dValue;                    // 20261104 ZJH 规则原文不钳：写进去的就是这个
        return true;                                         // 20261104 ZJH 写成了
    }
    const QString strKey = bLower ? row.keys.strMinKey : row.keys.strMaxKey;  // 20261031 ZJH 这一边的参数键
    if (strKey.isEmpty() || !m_fnWrite) { if (pErr) *pErr = tr("这一项没有这一边的限值参数"); return false; }  // 20261031 ZJH 没这一边的键或没注入写回函数：失败
    const double dOld = bLower ? row.dMin : row.dMax;  // 20261031 ZJH 写之前的值，撤回用
    double dActual = dValue;   // 20260925 ZJH P3 复查 R8：宿主回填真正写进去的值（规格钳位之后）
    if (!m_fnWrite(m_strStation, row.strNode, strKey, dValue, &dActual, pErr)) return false;      // 20261031 ZJH 宿主写回，失败时原因填进 pErr
    if (pWritten) *pWritten = dActual;                 // 20261031 ZJH 调用方要实际写成的值就回填
    const QString strUndo = undoKey(row.strNode, strKey);                        // 20261031 ZJH 撤回记录的键
    if (!m_mapOriginal.contains(strUndo)) m_mapOriginal.insert(strUndo, dOld);   // 只记第一次改之前的值
    if (bLower) row.dMin = dActual; else row.dMax = dActual;                     // 20261031 ZJH 行里的现值换成实际写成的值
    recomputeSeen(row);   // 20260925 ZJH P3 复查 R8：超限件数按保存的逐件值重算，不再按极值估
    // 发信号放在最后：宿主收到后会（延后一拍）按方案重建整张表，本函数里对 row 的引用不能在那之后再用
    emit limitWritten(m_strStation, row.strNode, strKey, QString());   // 20261104 ZJH 按键写的：没有规则名
    refreshRevertButton();  // 20261031 ZJH 撤回按钮上的条数跟着变
    return true;            // 20261031 ZJH 写成了
}

// 20261031 ZJH 「全部按图集」：确认后给有图集统计的每一项按极值加边距定上下限
void LimitSheetPanel::onApplyImageSet() {
    if (m_bReadOnly) return;  // 20261031 ZJH 只读：不处理
    // 20260925 ZJH 先确认再写：一次改十几项、立即生效，不能点一下就悄悄全换了
    int nCandidates = 0;
    for (const LimitSheetRow& row : m_vecRows) if (row.bHasImageSet) ++nCandidates;  // 20261031 ZJH 数有图集统计的项
    if (nCandidates == 0) return;  // 20261031 ZJH 一项都没有：不处理
    // 20261031 ZJH 确认框：写明边距与要改几项
    QMessageBox box(QMessageBox::Question, tr("按图集定限"),
                    tr("按图集极值 ± %1%（按极差）给 %2 项定上下限，改完立即生效。").arg(m_pMargin->value()).arg(nCandidates),
                    QMessageBox::NoButton, this);
    box.setInformativeText(tr("只写有键的那一边（单边限的另一边不动）。写反或出错的项跳过并在底栏说明；「撤回本页改动」可以退回。"));  // 20261031 ZJH 补充说明：只写有键的一边、出错的跳过、可撤回
    QPushButton* pGo = box.addButton(tr("写入"), QMessageBox::AcceptRole);              // 20261031 ZJH 确认按钮「写入」
    box.addButton(tr("取消"), QMessageBox::RejectRole);  // 20261031 ZJH 取消按钮
    box.setDefaultButton(pGo);  // 20261031 ZJH 回车即写入
    box.exec();                 // 20261031 ZJH 等用户选（嵌套事件循环）
    if (box.clickedButton() != pGo) return;            // 20261031 ZJH 没点「写入」：不改
    // 20260925 ZJH P3 复查 R8：**确认之后按此刻的表重新算**，不用确认前记下的行号。确认框是嵌套事件循环，
    // 期间一批图集跑完就会重建整张表（行数、行序都可能变），按旧行号写会把 C 的建议值写进 D 的键、或者越界
    // 20261104 ZJH P3d：逐行写的身子抽成 writeProposals（与「按最近 20 件」共用；整批登记成一步撤销）
    const double dMargin = m_pMargin->value();   // 20261104 ZJH 边距（确认之后的值）
    QStringList lstFail;  // 20261031 ZJH 没写成的项与原因
    const int nDone = writeProposals([dMargin](const LimitSheetRow& row, LimitProposal* pProp) {
        if (!row.bHasImageSet) return false;                              // 20261031 ZJH 没图集统计的不改
        *pProp = proposeLimits(row.imageSet, dMargin, row.nDecimals);     // 20261031 ZJH 按图集统计与边距算出建议限
        return true;                                                      // 20261104 ZJH 这一行要改
    }, tr("全部按图集定上下限"), &lstFail);
    // 20261031 ZJH 底栏汇报：全成功说几项，有失败列出原因并停留更久
    emit hintRequested(lstFail.isEmpty()
                           ? tr("已按图集给 %1 项定限，下一件起生效（未存盘）").arg(nDone)
                           : tr("按图集定限：%1 项写入，%2 项没写：%3").arg(nDone).arg(lstFail.size()).arg(lstFail.join(tr("；"))),
                       lstFail.isEmpty() ? 5000 : 12000);
}

// 20261104 ZJH P3d：「按最近 20 件定上下限」——有产线实测的行按最近 20 件（不够按有的）的极值 ± 边距定限，算法同「全部按图集」；
// 改了就生效、整批一步撤销（不弹确认）
void LimitSheetPanel::onApplyRecent() {
    if (m_bReadOnly) return;                     // 20261104 ZJH 只读：不处理（按钮也灰着）
    const double dMargin = m_pMargin->value();   // 20261104 ZJH 边距（与按图集共用那一格）
    QStringList lstFail;                         // 20261104 ZJH 没写成的项与原因
    int nNoData = 0;                             // 20261104 ZJH 没有产线实测、没改的项数
    const int nDone = writeProposals([dMargin, &nNoData](const LimitSheetRow& row, LimitProposal* pProp) {
        if (row.bSelfJudged || !row.keys.found()) return false;              // 20261104 ZJH 说明行 / 没有键：不改
        int nPieces = 0;                                                     // 20261104 ZJH 这一项取到几件
        const ItemStats st = recentLineStats(row, kRecentPieces, &nPieces);  // 20261104 ZJH 最近 20 件的统计（同图集统计的口径）
        if (nPieces <= 0 || st.n <= 0) {                                     // 20261104 ZJH 一件都没有
            ++nNoData;                                                       // 20261104 ZJH 记一项
            return false;                                                    // 20261104 ZJH 不改
        }
        *pProp = proposeLimits(st, dMargin, row.nDecimals);                  // 20261104 ZJH 同「全部按图集」：极值 ± 边距（按极差），下限向下、上限向上取整
        return true;                                                         // 20261104 ZJH 这一行要改
    }, tr("按最近 %1 件定上下限").arg(kRecentPieces), &lstFail);
    QString strHint = lstFail.isEmpty()   // 20261104 ZJH 底栏那一句
        ? tr("已按产线最近的实测给 %1 项定限，下一件起生效（未存盘；Ctrl+Z 一步撤回）").arg(nDone)
        : tr("按最近 %1 件定限：%2 项写入，%3 项没写：%4").arg(kRecentPieces).arg(nDone).arg(lstFail.size()).arg(lstFail.join(tr("；")));
    if (!m_pRecentNote->isHidden()) strHint += tr("（%1）").arg(m_pRecentNote->text());   // 20261104 ZJH 不够 20 件：照实说按几件算的
    if (nNoData > 0) strHint += tr("；%1 项还没有产线实测，没改").arg(nNoData);           // 20261104 ZJH 没数据的项说一句
    emit hintRequested(strHint, lstFail.isEmpty() ? 5000 : 12000);   // 20261104 ZJH 有失败停留更久
}

// 20261104 ZJH P3d：一批建议限值写进方案（口径见头文件）
int LimitSheetPanel::writeProposals(const std::function<bool(const LimitSheetRow&, LimitProposal*)>& fnPropose, const QString& strUndoText, QStringList* pFails) {
    int nDone = 0;           // 20261031 ZJH 写成的项数
    bool bWrote = false;     // 20261104 ZJH 至少写成一个键（才登记一步撤销）
    m_bBatch = true;         // 20261104 ZJH 进批：宿主收到逐键的 limitWritten 不各登记一步
    for (int i = 0; i < m_vecRows.size(); ++i) {     // 20261031 ZJH 按此刻的表逐行处理
        const LimitSheetRow row = m_vecRows.at(i);   // 拷贝：writeLimit 会改 m_vecRows[i]
        LimitProposal prop;                          // 20261104 ZJH 这一行的建议值
        if (!fnPropose(row, &prop)) continue;        // 20261104 ZJH 这一行不改
        const double dMin = row.keys.strMinKey.isEmpty() ? row.dMin : prop.dMin;   // 20261031 ZJH 没有下限键的保留原值，否则用建议值
        const double dMax = row.keys.strMaxKey.isEmpty() ? row.dMax : prop.dMax;   // 20261031 ZJH 没有上限键的保留原值，否则用建议值
        QString strErr = limitEditError(row.keys, dMin, dMax);  // 20261031 ZJH 先查一对建议值合法不合法
        if (row.keys.isRule()) {   // 20261111 ZJH S4 评审 S8：计算规则行两个限值一次交（变了才写；不先写下限再写上限、rules 只写一次）
            if (strErr.isEmpty() && (dMin != row.dMin || dMax != row.dMax) && writeRuleBoth(i, dMin, dMax, &strErr)) bWrote = true;
        } else {
            // 先下限后上限，第一个失败就停（只写一半会造出 min>max 这种比不改更糟的状态，与判定页同款）
            if (strErr.isEmpty() && !row.keys.strMinKey.isEmpty() && dMin != row.dMin && writeLimit(i, true, dMin, nullptr, &strErr)) bWrote = true;
            if (strErr.isEmpty() && !row.keys.strMaxKey.isEmpty() && dMax != row.dMax && writeLimit(i, false, dMax, nullptr, &strErr)) bWrote = true;  // 20261031 ZJH 再写上限（变了才写）
        }
        if (strErr.isEmpty()) ++nDone;  // 20261031 ZJH 都写成了：计数
        else if (pFails) *pFails << tr("%1：%2").arg(trTool(row.strItem), strErr);  // 20261031 ZJH 没写成：记项名与原因
    }
    m_bBatch = false;        // 20261104 ZJH 出批
    if (bWrote) emit limitsBatchWritten(m_strStation, strUndoText);   // 20261104 ZJH 整批登记成一步撤销（一个键都没写成不登记）
    refill();  // 20261031 ZJH 写完整表重铺一次
    return nDone;            // 20261104 ZJH 交回写成了几行
}

// ---- 20261111 ZJH S4a：±公差 与「本行按图集」（节点设置窗口判定页每行的「±」「按图集」搬进总表）----

// 20261111 ZJH 一行的身份键「节点|来源|名称」（同 setRows 的去重键；批写期间 m_vecRows 不重排，用它认回这一行）
static QString rowKeyOf(const LimitSheetRow& r) { return r.strNode + QLatin1Char('|') + r.strSource + QLatin1Char('|') + r.strItem; }

// 20261111 ZJH S4 评审 S3：带工位的身份键——对话框 / 菜单开着期间换了工位，同名节点不会被认成原来那一行
QString LimitSheetPanel::identityOf(const LimitSheetRow& r) const { return m_strStation + QLatin1Char('\x1F') + rowKeyOf(r); }

// 20261111 ZJH 按身份键在此刻的表里找行（没有 = -1）
int LimitSheetPanel::rowOfIdentity(const QString& strIdentity) const {
    for (int i = 0; i < m_vecRows.size(); ++i) {   // 20261111 ZJH 逐行找
        if (identityOf(m_vecRows.at(i)) == strIdentity) return i;   // 20261111 ZJH 找到
    }
    return -1;   // 20261111 ZJH 不在表里（表刷新了 / 换了工位）
}

// 20261111 ZJH 现问权限：总表整体只读、或此刻没有「改参数」权限（setRows 之后自动登出也不按旧权限写）。空 = 能写
QString LimitSheetPanel::writeDeniedWhy() const {
    if (m_bReadOnly) return tr("只读：%1").arg(m_strReadOnlyNote);   // 20261111 ZJH 从机 / 没有改参数权限 / 生产态：总表整体只读（与格子直改同口径）
    if (!PermGuard::instance().can(Capability::EditParams)) return tr("当前身份没有「修改参数」权限");   // 20261111 ZJH S4 评审 S13：写入前现问
    return QString();   // 20261111 ZJH 能写
}

// 20261111 ZJH 按「±公差」定第 nRow 行的上下限
bool LimitSheetPanel::applyTolerance(int nRow, double dTol, bool bPercent, QString* pWhy, double dBase) {
    QString strWhy;   // 20261111 ZJH 拒绝原因，空 = 能写
    if (nRow < 0 || nRow >= m_vecRows.size()) strWhy = tr("没有选中的行");   // 20261111 ZJH 越界
    else if (!(strWhy = writeDeniedWhy()).isEmpty()) {}                      // 20261111 ZJH 只读 / 没权限（S13）
    else if (!std::isnan(dBase) && std::abs(m_vecRows.at(nRow).dTolBase - dBase) > 1e-12 * std::max(1.0, std::abs(dBase)))
        strWhy = tr("基准值变了（表刷新了）：请重新点「± 公差…」");   // 20261111 ZJH S4 评审 S3：对话框里看到的基准与此刻这一行的不一样，不按新基准悄悄写
    else strWhy = toleranceUnavailableWhy(m_vecRows.at(nRow));                // 20261111 ZJH 说明行 / 没有键 / 没有基准值
    double dNewMin = 0.0, dNewMax = 0.0;   // 20261111 ZJH 算出的上下限
    if (strWhy.isEmpty() && !toleranceLimitsFor(m_vecRows.at(nRow), dTol, bPercent, &dNewMin, &dNewMax, &strWhy) && strWhy.isEmpty()) strWhy = tr("算不出上下限");   // 20261111 ZJH S6：基准≈0 / 带宽被压没
    if (!strWhy.isEmpty()) {   // 20261111 ZJH 拒绝：总表不变，底栏说原因
        if (pWhy) *pWhy = strWhy;                                  // 20261111 ZJH 交回原因
        emit hintRequested(tr("±公差没写：%1").arg(strWhy), 6000);   // 20261111 ZJH 底栏停留 6 秒
        return false;                                              // 20261111 ZJH 一个键都没写
    }
    const LimitSheetRow target = m_vecRows.at(nRow);   // 20261111 ZJH 拷一份：批写会改 m_vecRows
    const QString strIdentity = identityOf(target);    // 20261111 ZJH 这一行的身份键
    const QString strKeyOnly = rowKeyOf(target);       // 20261111 ZJH 批写的回调里认行用（批写期间工位不变）
    QStringList lstFail;   // 20261111 ZJH 没写成的原因
    // 20261111 ZJH 走批写那一条路：先下后上（规则行一次交）、写反整行跳过、整批登记成一步撤销（只认这一行）
    writeProposals([&strKeyOnly, dTol, bPercent](const LimitSheetRow& row, LimitProposal* pProp) {
        if (rowKeyOf(row) != strKeyOnly) return false;                                 // 20261111 ZJH 别的行不动
        return toleranceLimitsFor(row, dTol, bPercent, &pProp->dMin, &pProp->dMax);    // 20261111 ZJH 这一行按 ±公差 算
    }, tr("按 ± 公差定上下限：%1").arg(trTool(target.strItem)), &lstFail);
    if (!lstFail.isEmpty()) {   // 20261111 ZJH 没写成（写反 / 宿主拒绝）：说原因
        if (pWhy) *pWhy = lstFail.join(tr("；"));   // 20261111 ZJH 交回原因
        emit hintRequested(tr("±公差没写：%1").arg(lstFail.join(tr("；"))), 8000);   // 20261111 ZJH 停留更久
        return false;   // 20261111 ZJH 失败
    }
    // 20261111 ZJH S4 评审 S7：提示里写的是写进去之后这一行的实际限值（宿主按规格钳位后可能不是算出来的那个）
    const int nNow = rowOfIdentity(strIdentity);   // 20261111 ZJH 写完后这一行的位置
    const LimitSheetRow& rowNow = nNow >= 0 ? m_vecRows.at(nNow) : target;   // 20261111 ZJH 找不到就退回写前的行
    if (nNow >= 0) m_pTable->setCurrentCell(nNow, std::max(0, m_pTable->currentColumn()));   // 20261111 ZJH S5：写完重铺后恢复当前行
    emit hintRequested(tr("「%1」按基准 %2 ± %3%4 定为 %5 ~ %6，下一件起生效（未存盘；Ctrl+Z 一步撤回）")
                           .arg(trTool(target.strItem), QString::number(target.dTolBase, 'g', 6), QString::number(std::abs(dTol), 'g', 6),
                                bPercent ? QStringLiteral("%") : QString(),
                                limitCellText(rowNow.dMin, !target.keys.strMinKey.isEmpty(), target.nDecimals),
                                limitCellText(rowNow.dMax, !target.keys.strMaxKey.isEmpty(), target.nDecimals)), 5000);
    return true;   // 20261111 ZJH 写成了
}

// 20261111 ZJH 只给第 nRow 行按图集定限
bool LimitSheetPanel::applyImageSetToRow(int nRow, QString* pWhy) {
    QString strWhy;   // 20261111 ZJH 拒绝原因，空 = 能写
    if (nRow < 0 || nRow >= m_vecRows.size()) strWhy = tr("没有选中的行");   // 20261111 ZJH 越界
    else if (!(strWhy = writeDeniedWhy()).isEmpty()) {}                      // 20261111 ZJH 只读 / 没权限（S13）
    else if (m_vecRows.at(nRow).bSelfJudged || !m_vecRows.at(nRow).keys.found()) strWhy = tr("这一项没有可改的判定限参数");   // 20261111 ZJH 说明行 / 没有键
    else if (!m_vecRows.at(nRow).bHasImageSet) strWhy = tr("这一项还没有图集统计：先在第 ② 步对图集「模拟运行」");      // 20261111 ZJH 没有图集统计
    if (!strWhy.isEmpty()) {   // 20261111 ZJH 拒绝：总表不变
        if (pWhy) *pWhy = strWhy;                                     // 20261111 ZJH 交回原因
        emit hintRequested(tr("按图集定限没写：%1").arg(strWhy), 6000);   // 20261111 ZJH 底栏停留 6 秒
        return false;                                                 // 20261111 ZJH 一个键都没写
    }
    const QString strIdentity = identityOf(m_vecRows.at(nRow));    // 20261111 ZJH 这一行的身份键
    const QString strKeyOnly = rowKeyOf(m_vecRows.at(nRow));       // 20261111 ZJH 批写回调里认行用
    const QString strItem = trTool(m_vecRows.at(nRow).strItem);    // 20261111 ZJH 项名（上屏）
    const double dMargin = m_pMargin->value();                     // 20261111 ZJH 边距（与「全部按图集」共用表下那一格）
    QStringList lstFail;   // 20261111 ZJH 没写成的原因
    writeProposals([&strKeyOnly, dMargin](const LimitSheetRow& row, LimitProposal* pProp) {
        if (rowKeyOf(row) != strKeyOnly || !row.bHasImageSet) return false;       // 20261111 ZJH 只改这一行
        *pProp = proposeLimits(row.imageSet, dMargin, row.nDecimals);             // 20261111 ZJH 同「全部按图集」与窗口判定页「按图集」：极值 ± 边距（按极差）
        return true;                                                              // 20261111 ZJH 这一行要改
    }, tr("按图集定上下限：%1").arg(strItem), &lstFail);
    if (!lstFail.isEmpty()) {   // 20261111 ZJH 没写成：说原因
        if (pWhy) *pWhy = lstFail.join(tr("；"));   // 20261111 ZJH 交回原因
        emit hintRequested(tr("按图集定限没写：%1").arg(lstFail.join(tr("；"))), 8000);   // 20261111 ZJH 停留更久
        return false;   // 20261111 ZJH 失败
    }
    const int nNow = rowOfIdentity(strIdentity);   // 20261111 ZJH S5：写完重铺后恢复当前行
    if (nNow >= 0) m_pTable->setCurrentCell(nNow, std::max(0, m_pTable->currentColumn()));
    emit hintRequested(tr("「%1」已按图集定限（边距 %2%），下一件起生效（未存盘；Ctrl+Z 一步撤回）").arg(strItem).arg(dMargin), 5000);   // 20261111 ZJH 底栏说一句
    return true;   // 20261111 ZJH 写成了
}

// 20261111 ZJH 「± 公差…」：弹一个小对话框问公差值（前缀 ±，缺省 2）与绝对 / 百分比（缺省百分比），确定后写选中行
void LimitSheetPanel::onTolerance() {
    const int nRow = m_pTable->currentRow();   // 20261111 ZJH 选中的行
    if (nRow < 0 || nRow >= m_vecRows.size()) return;   // 20261111 ZJH 没选中（按钮本应灰着）
    const LimitSheetRow row = m_vecRows.at(nRow);   // 20261111 ZJH 拷一份：对话框 exec 期间表可能被重铺
    if (!writeDeniedWhy().isEmpty() || !toleranceUnavailableWhy(row).isEmpty()) return;   // 20261111 ZJH 只读 / 没权限 / 定不了：不弹（按钮本应灰着）
    const QString strIdentity = identityOf(row);   // 20261111 ZJH S4 评审 S3：带工位的身份键（对话框开着期间表可能换行、换工位）
    const double dBaseShown = row.dTolBase;        // 20261111 ZJH 对话框里给用户看的基准：写入时核对
    // 20261111 ZJH 自建对话框而不是 QInputDialog：给不了绝对 / 百分比二选一，而「2 是 2 mm 还是 2%」正是最容易填错的地方（同窗口判定页）
    QDialog dlg(this);
    dlg.setObjectName(QStringLiteral("limitToleranceDialog"));   // 20261111 ZJH 用例按名字找
    dlg.setWindowTitle(tr("定公差：%1").arg(trTool(row.strItem)));   // 20261111 ZJH 标题写项名
    auto* pRoot = new QVBoxLayout(&dlg);   // 20261111 ZJH 竖排：说明、公差框、两个单选、按钮
    // 20261111 ZJH 说明基准值：最近一次实测；逐个检测的写明取几个值的中位数（S2：同窗口「本件 N 个的中位数」）
    const QString strBase = QString::number(row.dTolBase, 'g', 6) + (row.strUnit.isEmpty() ? QString() : QStringLiteral(" ") + trTool(row.strUnit));
    pRoot->addWidget(new QLabel(row.bPerInstance && row.nTolCount > 0 ? tr("当前值 %1（本件 %2 个的中位数）").arg(strBase).arg(row.nTolCount) : tr("当前值 %1").arg(strBase), &dlg));
    auto* pSpin = new QDoubleSpinBox(&dlg);   // 20261111 ZJH 公差输入框
    pSpin->setObjectName(QStringLiteral("tolSpin"));   // 20261111 ZJH 用例按名字找
    pSpin->setRange(0.0, 1e9);                // 20261111 ZJH 公差范围只限非负
    pSpin->setDecimals(3);                    // 20261111 ZJH 三位小数
    pSpin->setValue(2.0);                     // 20261111 ZJH 缺省 ±2（同窗口）
    pSpin->setPrefix(QStringLiteral("± "));   // 20261111 ZJH 前缀显示「±」
    pRoot->addWidget(pSpin);                  // 20261111 ZJH 放进对话框
    auto* pAbs = new QRadioButton(tr("绝对值（%1）").arg(row.strUnit.isEmpty() ? tr("同当前值单位") : trTool(row.strUnit)), &dlg);   // 20261111 ZJH 「绝对值」单选，括号里写单位
    pAbs->setObjectName(QStringLiteral("tolAbs"));   // 20261111 ZJH 用例按名字找
    auto* pPct = new QRadioButton(tr("百分比（%）"), &dlg);   // 20261111 ZJH 「百分比」单选
    pPct->setObjectName(QStringLiteral("tolPct"));   // 20261111 ZJH 用例按名字找
    pPct->setChecked(true);   // 20261111 ZJH 缺省百分比：现场定公差多按比例，且与当前值量级无关不容易填错量级（同窗口）
    pRoot->addWidget(pAbs);   // 20261111 ZJH 绝对值单选放进对话框
    pRoot->addWidget(pPct);   // 20261111 ZJH 百分比单选放进对话框
    auto* pButtons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);   // 20261111 ZJH 写入与取消两颗按钮
    pButtons->button(QDialogButtonBox::Ok)->setText(tr("写入"));       // 20261111 ZJH 确定键改叫「写入」
    pButtons->button(QDialogButtonBox::Cancel)->setText(tr("取消"));   // 20261111 ZJH 取消键文字
    connect(pButtons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);   // 20261111 ZJH 点写入关窗并返回接受
    connect(pButtons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);   // 20261111 ZJH 点取消关窗并返回拒绝
    pRoot->addWidget(pButtons);   // 20261111 ZJH 按钮放在最下面
    if (dlg.exec() != QDialog::Accepted) return;   // 20261111 ZJH 取消就什么都不写
    // 20261111 ZJH 确认之后按身份键重新认行（对话框是嵌套事件循环，期间表可能被重铺、行序变、换工位）
    const int nNow = rowOfIdentity(strIdentity);   // 20261111 ZJH 此刻这一行在表里的位置
    if (nNow < 0) {   // 20261111 ZJH S4 评审 S3：找不到——说清是表刷新了，不答「没有选中的行」
        emit hintRequested(tr("±公差没写：这一行已不在表里（表刷新了）"), 6000);
        return;
    }
    applyTolerance(nNow, pSpin->value(), pPct->isChecked(), nullptr, dBaseShown);   // 20261111 ZJH 写（带上对话框显示过的基准；拒绝时底栏说原因）
}

// 20261111 ZJH 按选中行与只读摆「± 公差…」：能用时悬停说怎么算；灰着时悬停说原因
void LimitSheetPanel::refreshToleranceButton() {
    if (!m_pBtnTol) return;   // 20261111 ZJH 构造中尚未建
    const int nRow = m_pTable->currentRow();   // 20261111 ZJH 选中的行
    QString strWhy;   // 20261111 ZJH 灰着的原因，空 = 能用
    if (m_vecRows.isEmpty()) strWhy = tr("还没有可改的判定项");   // 20261111 ZJH 没有行
    else if (m_bReadOnly) strWhy = tr("只读：%1").arg(m_strReadOnlyNote);   // 20261111 ZJH 整表只读
    else if (nRow < 0 || nRow >= m_vecRows.size()) strWhy = tr("先选中一行，再按「± 公差…」定这一行的上下限");   // 20261111 ZJH 没选中
    else strWhy = toleranceUnavailableWhy(m_vecRows.at(nRow));   // 20261111 ZJH 说明行 / 没有键 / 没有基准
    m_pBtnTol->setEnabled(strWhy.isEmpty());   // 20261111 ZJH 能用才可点
    m_pBtnTol->setToolTip(strWhy.isEmpty()
        ? tr("按选中这一行最近一次的实测值 ± 公差（绝对值或百分比）一次定上下限；Ctrl+Z 一步撤回。右键点行也有")
        : strWhy);   // 20261111 ZJH 能用说怎么算，灰着说原因
}

// 20261111 ZJH 第 nRow 行的右键菜单：「按 ± 公差定上下限…」「本行按图集定限」，不能用的灰着、悬停说原因
QMenu* LimitSheetPanel::makeRowMenu(int nRow) {
    if (nRow < 0 || nRow >= m_vecRows.size()) return nullptr;   // 20261111 ZJH 越界：没有菜单
    const LimitSheetRow& row = m_vecRows.at(nRow);   // 20261111 ZJH 这一行
    auto* pMenu = new QMenu(this);   // 20261111 ZJH 菜单（调用方释放）
    // 20261111 ZJH ± 公差
    QAction* pTol = pMenu->addAction(tr("按 ± 公差定上下限…"));
    pTol->setObjectName(QStringLiteral("limitRowTolerance"));   // 20261111 ZJH 用例按名字找
    const QString strTolWhy = !writeDeniedWhy().isEmpty() ? writeDeniedWhy() : toleranceUnavailableWhy(row);   // 20261111 ZJH 不能用的原因（只读 / 没权限 / 定不了）
    pTol->setEnabled(strTolWhy.isEmpty());   // 20261111 ZJH 能用才可点
    pTol->setToolTip(strTolWhy);             // 20261111 ZJH 灰着说原因
    const QString strTolIdentity = identityOf(row);   // 20261111 ZJH S4 评审 S4：点的时候按身份键认回这一行（菜单是嵌套事件循环，期间行序可能变）
    connect(pTol, &QAction::triggered, this, [this, strTolIdentity] {   // 20261111 ZJH 点了：选中这一行再弹公差对话框
        const int nFound = rowOfIdentity(strTolIdentity);   // 20261111 ZJH 此刻这一行的位置
        if (nFound < 0) { emit hintRequested(tr("±公差没写：这一行已不在表里（表刷新了）"), 6000); return; }   // 20261111 ZJH 表刷新了，找不到
        m_pTable->setCurrentCell(nFound, 0);   // 20261111 ZJH 选中这一行（onTolerance 认选中行）
        onTolerance();                         // 20261111 ZJH 弹小对话框
    });
    // 20261111 ZJH 本行按图集
    QAction* pSet = pMenu->addAction(tr("本行按图集定限（边距 %1%）").arg(m_pMargin->value()));   // 20261111 ZJH S4 评审：文字带当前边距（边距格与「按最近 20 件」共用，可能留着上次的值）
    pSet->setObjectName(QStringLiteral("limitRowImageSet"));   // 20261111 ZJH 用例按名字找
    QString strSetWhy;   // 20261111 ZJH 不能用的原因
    if (!writeDeniedWhy().isEmpty()) strSetWhy = writeDeniedWhy();   // 20261111 ZJH 整表只读 / 没权限
    else if (row.bSelfJudged || !row.keys.found()) strSetWhy = tr("这一项没有可改的判定限参数");   // 20261111 ZJH 说明行 / 没有键
    else if (!row.bHasImageSet) strSetWhy = tr("这一项还没有图集统计：先在第 ② 步对图集「模拟运行」");   // 20261111 ZJH 没有图集统计
    pSet->setEnabled(strSetWhy.isEmpty());   // 20261111 ZJH 能用才可点
    pSet->setToolTip(strSetWhy.isEmpty() ? tr("只给这一行按图集里的极值 ± 边距（按极差，边距取表下那一格）定上下限；Ctrl+Z 一步撤回") : strSetWhy);   // 20261111 ZJH 悬停
    const QString strIdentity = identityOf(row);   // 20261111 ZJH 点的时候按身份键认回这一行（菜单开着期间表可能重铺）
    connect(pSet, &QAction::triggered, this, [this, strIdentity] {
        const int nFound = rowOfIdentity(strIdentity);   // 20261111 ZJH 找回这一行
        if (nFound >= 0) applyImageSetToRow(nFound);     // 20261111 ZJH 找到：按图集写这一行
    });
    return pMenu;   // 20261111 ZJH 交出菜单
}

// 20261111 ZJH 表上右键：选中点到的行并弹行菜单
void LimitSheetPanel::onRowContextMenu(const QPoint& pos) {
    const int nRow = m_pTable->rowAt(pos.y());   // 20261111 ZJH 点到哪一行
    if (nRow < 0) return;   // 20261111 ZJH 点在空白处：不弹
    m_pTable->setCurrentCell(nRow, 0);   // 20261111 ZJH 选中这一行（「± 公差…」按钮跟着亮）
    QMenu* pMenu = makeRowMenu(nRow);    // 20261111 ZJH 行菜单
    if (!pMenu) return;                  // 20261111 ZJH 越界：不弹
    pMenu->exec(m_pTable->viewport()->mapToGlobal(pos));   // 20261111 ZJH 在点的位置弹出，选完返回
    pMenu->deleteLater();                // 20261111 ZJH 用完释放
}

// 20261104 ZJH P3d：突出的工具（选中判定工具开的这一页）
void LimitSheetPanel::setFocusNode(const QString& strNode) {
    if (strNode == m_strFocusNode) return;   // 20261104 ZJH 没变：不动
    m_strFocusNode = strNode;                // 20261104 ZJH 记下
    if (editing()) return;                   // 20261104 ZJH 有格子开着输入框：不当场重排（下一次 setRows 按它排）
    applyFocusOrder();                       // 20261104 ZJH 这个工具的行挪到最前
    refill();                                // 20261104 ZJH 重铺（加粗跟着换）
}

// 20261104 ZJH P3d：突出的工具的行挪到最前，其余按 setRows 给的原顺序（取消突出 = 回原顺序）；撤回记录按「节点|键」记，行序变了不影响
void LimitSheetPanel::applyFocusOrder() {
    const QString strFocus = m_strFocusNode;   // 20261104 ZJH 按值捕获
    // 20261104 ZJH 一行在原顺序里排第几（setRows 那一刻记的；不在表里的排最后）
    const auto fnOrder = [this](const LimitSheetRow& r) {
        return m_mapOrder.value(r.strNode + QLatin1Char('|') + r.strSource + QLatin1Char('|') + r.strItem, static_cast<int>(m_mapOrder.size()));
    };
    // 20261104 ZJH 先按「是不是突出的工具」，再按原顺序（稳定排序：同键的不乱）
    std::stable_sort(m_vecRows.begin(), m_vecRows.end(), [&strFocus, &fnOrder](const LimitSheetRow& a, const LimitSheetRow& b) {
        const bool bA = !strFocus.isEmpty() && a.strNode == strFocus;   // 20261104 ZJH a 是突出的工具
        const bool bB = !strFocus.isEmpty() && b.strNode == strFocus;   // 20261104 ZJH b 是突出的工具
        if (bA != bB) return bA;                                        // 20261104 ZJH 突出的排前
        return fnOrder(a) < fnOrder(b);                                 // 20261104 ZJH 其余按原顺序
    });
}

// 20261104 ZJH P3d：按各行产线实测的件数摆「按最近 20 件」：一件都没有 = 灰、悬停说原因；不够 20 件 = 旁边说「只有 N 件」
void LimitSheetPanel::refreshRecentButton() {
    int nMin = 0;   // 20261104 ZJH 有实测的项里最少几件
    int nMax = 0;   // 20261104 ZJH 最多几件
    bool bAny = false;   // 20261104 ZJH 有没有一项有实测
    // 20261104 ZJH 逐行数件（能改限的才算）
    for (const LimitSheetRow& row : m_vecRows) {
        if (row.bSelfJudged || !row.keys.found()) continue;   // 20261104 ZJH 说明行 / 没有键：不算
        // 20261104 ZJH P3 评审第 6 条：件数建表时数好存在行里（每秒刷新不再逐行建集合、排序）；手拼的行没数过才现数（O(n)）
        const int nPieces = row.nRecentPieces >= 0 ? row.nRecentPieces : recentPieceCount(row.vecLine, row.vecLineRecords, kRecentPieces);
        if (nPieces <= 0) continue;                            // 20261104 ZJH 没有实测：不算进「最少」
        nMin = bAny ? std::min(nMin, nPieces) : nPieces;       // 20261104 ZJH 最少
        nMax = std::max(nMax, nPieces);                        // 20261104 ZJH 最多
        bAny = true;                                           // 20261104 ZJH 有了
    }
    m_pBtnRecent->setEnabled(!m_bReadOnly && bAny);   // 20261104 ZJH 可改且有实测才能点
    if (!bAny) {   // 20261104 ZJH 0 件：灰着，悬停说原因与怎么办（试跑不进 SPC）
        m_pBtnRecent->setToolTip(tr("产线还没有这几项的实测（SPC 里一件都没有）：开线跑几件再按它定。试跑一帧不进 SPC"));
    } else {       // 20261104 ZJH 有实测：说怎么算
        // 20261104 ZJH P3 评审第 9 条：写明「件」的口径——同一记录号算一件（与改限小窗数件同一口径）；穴位模式一件含它各个穴的值（限值是各穴共用的）
        m_pBtnRecent->setToolTip(tr("用产线最近 %1 件的实测（SPC 序列），按极值 ± 边距（按极差）定上下限——与「全部按图集」同一套算法。"
                                    "同一记录号算一件；穴位模式一件含它各个穴的值（逐个检测的含它各个个的值），都参与定限。"
                                    "改完立即生效（下一件起），Ctrl+Z 一步撤回").arg(kRecentPieces));
    }
    const QString strNote = recentPiecesNote(nMin, nMax, kRecentPieces);   // 20261104 ZJH 不够 20 件那一句
    m_pRecentNote->setText(strNote);                                       // 20261104 ZJH 写上
    m_pRecentNote->setToolTip(strNote);                                    // 20261104 ZJH 窄了截断时悬停看全
    m_pRecentNote->setVisible(!strNote.isEmpty());                         // 20261104 ZJH 有话才露
    int nImageSet = 0;   // 20261104 ZJH 有图集统计的项数（边距框按两颗任一能点摆）
    for (const LimitSheetRow& row : m_vecRows) if (row.bHasImageSet) ++nImageSet;   // 20261104 ZJH 数
    m_pMargin->setEnabled(!m_bReadOnly && (nImageSet > 0 || bAny));        // 20261104 ZJH 两颗任一能点，边距就能改
}

// 20261031 ZJH 「撤回本页改动」：逐键写回第一次改之前的值
void LimitSheetPanel::onRevert() {
    if (m_mapOriginal.isEmpty() && m_mapRuleOriginal.isEmpty()) return;  // 20261031 ZJH 没有可撤回的：不处理（20261104 ZJH P3 评审第 11 条：规则那一份也算）
    int nBack = 0;  // 20261031 ZJH 退回成功的条数
    QStringList lstFail;  // 20261031 ZJH 退回失败的键与原因
    // 逐键写回第一次改之前的值；写成功的从记录里拿掉，失败的留着（再点一次还能试）
    const QHash<QString, double> mapTodo = m_fnWrite ? m_mapOriginal : QHash<QString, double>();  // 20261031 ZJH 拷一份来遍历：循环里要从原表删（没注入写回函数：这一份不动）
    for (auto it = mapTodo.cbegin(); it != mapTodo.cend(); ++it) {  // 20261031 ZJH 每个改过的键都写回
        const QString strNode = it.key().section(QLatin1Char('|'), 0, 0);  // 20261031 ZJH 从键里拆出节点名
        const QString strKey = it.key().section(QLatin1Char('|'), 1);      // 20261031 ZJH 从键里拆出参数键
        QString strErr;  // 20261031 ZJH 写回失败的原因
        double dActual = it.value();  // 20261031 ZJH 实际写成的值，缺省就是原值
        if (!m_fnWrite(m_strStation, strNode, strKey, it.value(), &dActual, &strErr)) { lstFail << tr("%1.%2：%3").arg(strNode, strKey, strErr); continue; }  // 20261031 ZJH 写不进：记下原因、留着下次再试
        m_mapOriginal.remove(it.key());          // 20261031 ZJH 写回成功：从撤回记录拿掉
        ++nBack;                      // 20261031 ZJH 计数
        for (LimitSheetRow& row : m_vecRows) {   // 表上的现值跟着退回，实测按退回后的限值重算（R8）
            if (row.strNode != strNode) continue;  // 20261031 ZJH 不是这个节点：跳过
            if (row.keys.strMinKey == strKey) row.dMin = dActual;  // 20261031 ZJH 是下限键：退回下限
            if (row.keys.strMaxKey == strKey) row.dMax = dActual;  // 20261031 ZJH 是上限键：退回上限
            recomputeSeen(row);                    // 20261031 ZJH 按退回后的限值重算实测
        }
        emit limitWritten(m_strStation, strNode, strKey, QString());   // 20261031 ZJH 通知宿主这个键变了（按键写的：没有规则名）
    }
    // 20261104 ZJH P3 评审第 11 条：计算节点的规则逐条写回第一次改之前的一对（写成的拿掉，失败的留着）
    const QHash<QString, QPair<double, double>> mapRuleTodo = m_fnWriteRule ? m_mapRuleOriginal : QHash<QString, QPair<double, double>>();   // 20261104 ZJH 拷一份来遍历
    for (auto it = mapRuleTodo.cbegin(); it != mapRuleTodo.cend(); ++it) {   // 20261104 ZJH 每条改过的规则
        const QString strNode = it.key().section(QLatin1Char('|'), 0, 0);   // 20261104 ZJH 节点名
        const QString strItem = it.key().section(QLatin1Char('|'), 1);      // 20261104 ZJH 规则名
        QString strErr;   // 20261104 ZJH 写回失败的原因
        if (!m_fnWriteRule(m_strStation, strNode, strItem, it.value().first, it.value().second, &strErr)) { lstFail << tr("%1.%2：%3").arg(strNode, strItem, strErr); continue; }   // 20261104 ZJH 写不进：留着
        m_mapRuleOriginal.remove(it.key());      // 20261104 ZJH 写回成功：拿掉
        ++nBack;                                 // 20261104 ZJH 计数
        for (LimitSheetRow& row : m_vecRows) {   // 20261104 ZJH 表上这一条的现值跟着退回
            if (row.strNode != strNode || !row.keys.isRule() || row.keys.strRuleItem != strItem) continue;   // 20261104 ZJH 不是这一条
            row.dMin = it.value().first;         // 20261104 ZJH 退回下限
            row.dMax = it.value().second;        // 20261104 ZJH 退回上限
            recomputeSeen(row);                  // 20261104 ZJH 按退回后的限值重算实测
        }
        emit limitWritten(m_strStation, strNode, QStringLiteral("rules"), strItem);   // 20261104 ZJH 通知宿主（20261104 ZJH 评审修复第 4 条：带规则名）
    }
    refill();  // 20261031 ZJH 全部写完重铺表格
    refreshRevertButton();  // 20261031 ZJH 撤回按钮的条数跟着变
    // 20261031 ZJH 底栏汇报撤回结果，有失败列出原因并停留更久
    emit hintRequested(lstFail.isEmpty() ? tr("已撤回 %1 项限值改动").arg(nBack)
                                         : tr("撤回 %1 项，%2 项没退回：%3").arg(nBack).arg(lstFail.size()).arg(lstFail.join(tr("；"))),
                       lstFail.isEmpty() ? 4000 : 10000);
}

// 20261031 ZJH 换了配方：撤回记录作废
void LimitSheetPanel::resetUndo() {
    m_mapOriginal.clear();   // 20260925 ZJH P3 复查 R8：换了配方，旧配方的原值一个都不能再写（见头文件）
    m_mapRuleOriginal.clear();   // 20261104 ZJH P3 评审第 11 条：规则那一份同理
    refreshRevertButton();   // 20261031 ZJH 撤回按钮跟着刷新
}

// ---- 20261102 ZJH P3-3 / P3-4 ----

// 20261102 ZJH 表里有没有这个工具的判定项（AI 工具的说明行不算：那一行改不了限）
bool LimitSheetPanel::hasRowsFor(const QString& strNode) const {
    // 20261102 ZJH 逐行找这个工具
    for (const LimitSheetRow& row : m_vecRows) {
        if (row.strNode == strNode && !row.bSelfJudged) return true;   // 20261102 ZJH 有一项就算
    }
    return false;   // 20261102 ZJH 一项都没有
}

// 20261102 ZJH P3-3：选中这个工具这一项（来源对得上的那行，没有就这个工具的第一行），进下限格编辑（改不了退上限格）
bool LimitSheetPanel::focusLimit(const QString& strNode, const QString& strSource) {
    int nRow = -1;   // 20261102 ZJH 要选的行
    // 20261102 ZJH 逐行找：来源完全对上的优先，否则记下这个工具的第一行
    for (int i = 0; i < m_vecRows.size(); ++i) {
        const LimitSheetRow& row = m_vecRows.at(i);                    // 20261102 ZJH 这一行
        if (row.strNode != strNode || row.bSelfJudged) continue;       // 20261102 ZJH 别的工具 / 说明行：跳过
        if (row.strSource == strSource) { nRow = i; break; }           // 20261102 ZJH 就是右键的那个结果：选它
        if (nRow < 0) nRow = i;                                        // 20261102 ZJH 先记下这个工具的第一行（没有对上的就选它）
    }
    if (nRow < 0 || nRow >= m_pTable->rowCount()) return false;        // 20261102 ZJH 表里没有这个工具
    // 20261102 ZJH 先挑下限格：能改就进它；不能改（没有下限键 / 只读）换上限格；两边都改不了只选中检查项格
    int nCol = kColItem;   // 20261102 ZJH 落到哪一格
    for (const int c : {kColMin, kColMax}) {   // 20261102 ZJH 先下限后上限
        const QTableWidgetItem* p = m_pTable->item(nRow, c);   // 20261102 ZJH 这一格
        if (p && (p->flags() & Qt::ItemIsEditable)) { nCol = c; break; }   // 20261102 ZJH 能改：就它
    }
    m_pTable->setFocus();   // 20261102 ZJH 焦点先给表格（排在开输入框之前：之后再抢焦点会让输入框失焦、当场交值收起）
    m_pTable->setCurrentCell(nRow, nCol);   // 20261102 ZJH 选中这一格
    m_pTable->scrollToItem(m_pTable->item(nRow, nCol));   // 20261102 ZJH 保证看得见
    if (nCol != kColItem) m_pTable->editItem(m_pTable->item(nRow, nCol));   // 20261102 ZJH 直接开输入框（敲数回车就生效，同双击）
    return true;            // 20261102 ZJH 选上了
}

// 20261102 ZJH 有格子正开着输入框
bool LimitSheetPanel::editing() const { return static_cast<const LimitTable*>(m_pTable)->editingNow(); }   // 20261102 ZJH 表格是构造里建的 LimitTable

// 20261102 ZJH 用例口：选中的行
int LimitSheetPanel::currentRow() const { return m_pTable->currentRow(); }

// 20261102 ZJH 用例口：选中的列
int LimitSheetPanel::currentColumn() const { return m_pTable->currentColumn(); }

// 20261102 ZJH 用例口：这一行检查项格的字
QString LimitSheetPanel::rowText(int nRow) const { return cellText(nRow, kColItem); }

// 20261102 ZJH 用例口：这一格的字
QString LimitSheetPanel::cellText(int nRow, int nCol) const {
    const QTableWidgetItem* p = m_pTable->item(nRow, nCol);   // 20261102 ZJH 这一格（越界为空）
    return p ? p->text() : QString();                         // 20261102 ZJH 有就交回字
}

// 20261102 ZJH 用例口：表头下那行小字
QString LimitSheetPanel::editHintText() const { return m_pEditHint->isHidden() ? QString() : m_pEditHint->text(); }   // 20261102 ZJH 藏着交空

// 20261104 ZJH P3d 用例口：这一行「判定」格的字
QString LimitSheetPanel::verdictText(int nRow) const { return cellText(nRow, kColVerdict); }

// 20261104 ZJH P3d 用例口：这一行「判定」格的字色
QColor LimitSheetPanel::verdictColor(int nRow) const {
    const QTableWidgetItem* p = m_pTable->item(nRow, kColVerdict);   // 20261104 ZJH 这一格（越界为空）
    return p ? p->foreground().color() : QColor();                   // 20261104 ZJH 有就交回字色
}

// 20261104 ZJH P3d 用例口：这一行检查项格加粗了没有
bool LimitSheetPanel::rowEmphasized(int nRow) const {
    const QTableWidgetItem* p = m_pTable->item(nRow, kColItem);   // 20261104 ZJH 这一格（越界为空）
    return p && p->font().bold();                                 // 20261104 ZJH 加粗 = 突出的工具
}

// 20261104 ZJH P3d 用例口：「只有 N 件」那一句
QString LimitSheetPanel::recentNoteText() const { return m_pRecentNote->isHidden() ? QString() : m_pRecentNote->text(); }   // 20261104 ZJH 藏着交空

// 20261031 ZJH 按撤回记录的条数改按钮文字与可用性
void LimitSheetPanel::refreshRevertButton() {
    const qsizetype nRecords = m_mapOriginal.size() + m_mapRuleOriginal.size();   // 20261104 ZJH P3 评审第 11 条：按键的与按规则的两份一起数
    m_pBtnRevert->setText(nRecords == 0 ? tr("撤回本页改动")  // 20261031 ZJH 有记录时在括号里写条数
                                        : tr("撤回本页改动（%1）").arg(nRecords));
    m_pBtnRevert->setEnabled(nRecords > 0 && !m_bReadOnly);  // 20261031 ZJH 有记录且不只读才能点
    m_pBtnRevert->setToolTip(tr("把这一页改过的限值退回到第一次改之前（逐键写回，审计照记）"));       // 20261031 ZJH 悬停说明撤回的做法
}

}
