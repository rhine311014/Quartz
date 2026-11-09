// 20261109 ZJH CPK 统计 P1：右栏页签「CPK」（见头文件）
#include "CpkPanel.h"
#include "CpkStore.h"        // 20261109 ZJH 数据层
#include "IconNames.h"       // 20261109 ZJH 空状态的图标名
#include "Theme.h"           // 20261109 ZJH 行的字色取主题令牌
#include "ThemedWidgets.h"   // 20261109 ZJH 空状态
#include "UiMetrics.h"       // 20261109 ZJH 边距 / 间隔取刻度令牌

#include <QBrush>             // 20261109 ZJH 行的字色读回
#include <QComboBox>
#include <QCoreApplication>   // 20261109 ZJH 匿名空间里的帮手函数用 translate
#include <QDateTime>          // 20261109 ZJH P2：工具字段从几点起有数据
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTableWidget>
#include <QVBoxLayout>
#include <algorithm>          // 20261109 ZJH P3：std::max（按种类找下拉项）

namespace quartz::ui {

namespace {
constexpr int kColCount = 8;   // 20261109 ZJH 表的物理列数（工位列不露时藏起来，不删）

// 20261109 ZJH 一般数字：6 位有效（均值、σ 的量级随单位变：0.00x mm 到上千像素都有）
QString numText(double d) {
    return QString::number(d, 'g', 6);   // 20261109 ZJH 6 位有效数字
}
// 20261109 ZJH 能力指数：两位小数（现场抄数的习惯）；不显示的写「—」
QString indexText(bool bHas, double d) {
    return bHas ? QString::number(d, 'f', 2) : QStringLiteral("—");   // 20261109 ZJH 没有（σ = 0、没规格）写破折号
}
// 20261109 ZJH 规格的一侧：不限写「不限」
QString specSideText(bool bHas, double d) {
    return bHas ? numText(d) : QCoreApplication::translate("quartz::ui::CpkPanel", "不限");   // 20261109 ZJH 不限的一侧
}
}   // namespace

// 20261109 ZJH 构造：顶行（范围、N、弹簧、设置…）、状态小字、表 / 空状态
CpkPanel::CpkPanel(CpkStore* pStore, QWidget* pParent) : QWidget(pParent), m_pStore(pStore) {
    auto* pLay = new QVBoxLayout(this);                             // 20261109 ZJH 整体竖排
    pLay->setContentsMargins(uniformMargins(uiTokens().nSpace2));   // 20261109 ZJH 四边 8 px（刻度令牌）
    pLay->setSpacing(uiTokens().nSpace1);                           // 20261109 ZJH 行间 4 px
    auto* pTop = new QHBoxLayout;                                   // 20261109 ZJH 顶行横排
    pTop->setContentsMargins(0, 0, 0, 0);                           // 20261109 ZJH 顶行不留边
    pTop->setSpacing(uiTokens().nSpace1);                           // 20261109 ZJH 控件之间 4 px
    m_pRange = new QComboBox(this);                                 // 20261109 ZJH 范围下拉
    m_pRange->setObjectName(QStringLiteral("cpkRange"));            // 20261109 ZJH 用例按名字找
    m_pRange->addItem(tr("最近 N 件"), static_cast<int>(CpkRange::Kind::LastN));   // 20261109 ZJH 第 0 项：最近 N 件
    m_pRange->addItem(tr("今天"), static_cast<int>(CpkRange::Kind::Today));        // 20261109 ZJH 第 1 项：今天（本地零点起）
    m_pRange->addItem(tr("本班"), static_cast<int>(CpkRange::Kind::Shift));        // 20261109 ZJH P3 第 2 项：本班（此刻这一班开始以来；班次在系统设置「常规」里设）
    m_pRange->setToolTip(tr("统计哪一段：最近 N 件、今天零点以来，或本班（班次在系统设置「常规」里设）"));   // 20261109 ZJH 悬停说明
    pTop->addWidget(m_pRange);                                      // 20261109 ZJH 放进顶行
    m_pLastN = new QSpinBox(this);                                  // 20261109 ZJH N
    m_pLastN->setObjectName(QStringLiteral("cpkLastN"));            // 20261109 ZJH 用例按名字找
    m_pLastN->setRange(2, kCpkMaxRows);                             // 20261109 ZJH 至少 2 件（σ 才算得出）、至多读库上限
    m_pLastN->setValue(kCpkDefaultLastN);                           // 20261109 ZJH 缺省 125
    m_pLastN->setSuffix(tr(" 件"));                                 // 20261109 ZJH 单位
    m_pLastN->setKeyboardTracking(false);                           // 20261109 ZJH 敲完回车 / 离开才算（敲一位数就重查一遍库不划算）
    m_pLastN->setToolTip(tr("最近多少件"));                         // 20261109 ZJH 悬停说明
    pTop->addWidget(m_pLastN);                                      // 20261109 ZJH 放进顶行
    pTop->addStretch(1);                                            // 20261109 ZJH 余宽推开
    m_pBtnSettings = new QPushButton(tr("设置…"), this);            // 20261109 ZJH 「设置…」
    m_pBtnSettings->setObjectName(QStringLiteral("cpkSettings"));   // 20261109 ZJH 用例按名字找
    // 20261109 ZJH 悬停说去哪（P2：对位工位挂在「④ 闭环试对」页下面；P3：改成开统计页，不进调机态）
    m_pBtnSettings->setToolTip(tr("统计哪几项、本配方的规格与门槛：开统计页改（不用进调机态）；调机态检测工位「判定」页、对位工位「④ 闭环试对」页下面也能改"));
    pTop->addWidget(m_pBtnSettings);                                // 20261109 ZJH 右上
    pLay->addLayout(pTop);                                          // 20261109 ZJH 顶行在最上
    m_pNote = new QLabel(this);                                     // 20261109 ZJH 状态小字
    m_pNote->setObjectName(QStringLiteral("cpkNote"));              // 20261109 ZJH 用例按名字找
    m_pNote->setTextFormat(Qt::PlainText);                          // 20261109 ZJH 出错原因里可能有路径：纯文本
    m_pNote->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);   // 20261109 ZJH 横向不报最小宽：长原因不撑页签（全文在悬停）
    applyFontRole(m_pNote, FontRole::Caption);                      // 20261109 ZJH 辅助字号
    m_pNote->hide();                                                // 20261109 ZJH 没话说时藏起
    pLay->addWidget(m_pNote);                                       // 20261109 ZJH 顶行下面
    m_pStack = new QStackedWidget(this);                            // 20261109 ZJH 表 / 空状态
    m_pTable = new QTableWidget(0, kColCount, m_pStack);            // 20261109 ZJH 表
    m_pTable->setObjectName(QStringLiteral("cpkTable"));            // 20261109 ZJH 用例按名字找
    // 20261109 ZJH 表头：工位 | 统计项 | n | 均值 | σ | Cpk | Ppk | 状态（n、σ、Cpk、Ppk 是通用记号，不译）
    m_pTable->setHorizontalHeaderLabels({tr("工位"), tr("统计项"), QStringLiteral("n"), tr("均值"), QStringLiteral("σ"),
                                         QStringLiteral("Cpk"), QStringLiteral("Ppk"), tr("状态")});
    // 20261109 ZJH σ 与 Ppk 的口径写在表头悬停里
    if (QTableWidgetItem* pH = m_pTable->horizontalHeaderItem(static_cast<int>(Column::Sigma))) pH->setToolTip(tr("组内 σ = MR̄/d₂（Cpk 用它）；整体 σ 在每行的悬停里"));
    if (QTableWidgetItem* pH = m_pTable->horizontalHeaderItem(static_cast<int>(Column::Ppk))) pH->setToolTip(tr("Ppk 用整体 σ（样本标准差，n−1）；两者的中心都是这段的均值"));
    m_pTable->verticalHeader()->setVisible(false);                  // 20261109 ZJH 不要行号
    m_pTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);   // 20261109 ZJH 列宽按比例铺满（不量内容：见记忆「自动列宽 O(n²)」）
    m_pTable->setSelectionBehavior(QAbstractItemView::SelectRows);  // 20261109 ZJH 选整行（「设置…」带选中行的工位）
    m_pTable->setSelectionMode(QAbstractItemView::SingleSelection); // 20261109 ZJH 单选
    m_pTable->setEditTriggers(QAbstractItemView::NoEditTriggers);   // 20261109 ZJH 只读（改在调机态的设置里）
    m_pTable->setColumnHidden(static_cast<int>(Column::Station), true);   // 20261109 ZJH 工位列先藏（多工位才露）
    m_pStack->addWidget(m_pTable);                                  // 20261109 ZJH 第 0 页：表
    m_pEmpty = new EmptyState(m_pStack);                            // 20261109 ZJH 空状态
    // 20261109 ZJH 说去哪加（P2：对位工位在「④ 闭环试对」页下面）
    // 20261109 ZJH P3：先说统计页（右上「设置…」就去那里），调机态那两处照旧能加
    m_pEmpty->setContent(QString::fromLatin1(icons::kTable), tr("还没有统计项"), tr("点右上「设置…」在统计页里添加（调机态检测工位「判定」页、对位工位「④ 闭环试对」页下面也能加）"));
    m_pStack->addWidget(m_pEmpty);                                  // 20261109 ZJH 第 1 页：空状态
    pLay->addWidget(m_pStack, 1);                                   // 20261109 ZJH 吃满余下高度

    // 20261109 ZJH 范围下拉 / N 改了：交给数据层（N 只在「最近 N 件」时露）
    connect(m_pRange, &QComboBox::currentIndexChanged, this, [this](int) { applyRange(); });
    connect(m_pLastN, &QSpinBox::valueChanged, this, [this](int) { applyRange(); });   // 20261109 ZJH 不跟键盘：敲完才发
    // 20261109 ZJH 「设置…」：带选中行（没选 = 第一行）的工位
    connect(m_pBtnSettings, &QPushButton::clicked, this, [this] {
        QString strStation;   // 20261109 ZJH 要去的工位
        if (m_pStore) {       // 20261109 ZJH 数据层还在
            const QVector<CpkRow> vecRows = m_pStore->rows();   // 20261109 ZJH 此刻的行
            const int nRow = m_pTable->currentRow();             // 20261109 ZJH 选中的行
            if (nRow >= 0 && nRow < vecRows.size()) strStation = vecRows.at(nRow).item.strStation;   // 20261109 ZJH 选中行的工位
            else if (!vecRows.isEmpty()) strStation = vecRows.first().item.strStation;              // 20261109 ZJH 没选：第一行的
        }
        emit settingsRequested(strStation);   // 20261109 ZJH 交给运行画面
    });
    if (m_pStore) connect(m_pStore, &CpkStore::changed, this, &CpkPanel::refresh);   // 20261109 ZJH 数据层变了就重填
    connect(&Theme::instance(), &Theme::changed, this, [this](const ThemeTokens&) { refresh(); });   // 20261109 ZJH 换主题：行的字色跟着换
    if (m_pStore) {   // 20261109 ZJH 下拉与 N 按数据层此刻的范围摆（不回发）
        const QSignalBlocker b1(m_pRange);   // 20261109 ZJH 摆的时候不回发
        const QSignalBlocker b2(m_pLastN);   // 20261109 ZJH 同上
        m_pRange->setCurrentIndex(std::max(0, m_pRange->findData(static_cast<int>(m_pStore->range().eKind))));   // 20261109 ZJH 范围（P3：按种类找，不按下标猜）
        m_pLastN->setValue(m_pStore->range().nLastN);   // 20261109 ZJH N
    }
    m_pLastN->setVisible(m_pRange->currentIndex() == 0);   // 20261109 ZJH 「今天」时不露 N
    refresh();   // 20261109 ZJH 先填一次
}

// 20261109 ZJH 范围交给数据层
void CpkPanel::applyRange() {
    m_pLastN->setVisible(m_pRange->currentIndex() == 0);   // 20261109 ZJH 「今天」「本班」时不露 N
    if (!m_pStore) return;                                 // 20261109 ZJH 数据层没了
    CpkRange r;                                            // 20261109 ZJH 新范围
    r.eKind = static_cast<CpkRange::Kind>(m_pRange->currentData().toInt());   // 20261109 ZJH 下拉的选项（P3：按数据认种类：最近 N 件 / 今天 / 本班）
    r.nLastN = m_pLastN->value();                          // 20261109 ZJH N
    m_pStore->setRange(r);                                 // 20261109 ZJH 交给数据层（变了才重查、发 changed）
}

// 20261109 ZJH 按数据层重填表
void CpkPanel::refresh() {
    if (!m_pStore) return;                                  // 20261109 ZJH 数据层没了
    const QVector<CpkRow> vecRows = m_pStore->rows();       // 20261109 ZJH 现算的行
    const ThemeTokens& t = Theme::instance().tokens();      // 20261109 ZJH 此刻的主题令牌
    m_bStationCol = m_pStore->stationCount() > 1;           // 20261109 ZJH 多工位才露工位列
    m_pTable->setColumnHidden(static_cast<int>(Column::Station), !m_bStationCol);   // 20261109 ZJH 露 / 藏工位列
    m_pStack->setCurrentIndex(vecRows.isEmpty() ? 1 : 0);   // 20261109 ZJH 没有统计项：空状态
    const int nKeep = m_pTable->currentRow();               // 20261109 ZJH 重填后选回原来那一行
    m_pTable->setRowCount(static_cast<int>(vecRows.size()));   // 20261109 ZJH 行数
    for (int i = 0; i < vecRows.size(); ++i) {              // 20261109 ZJH 逐行
        const CpkRow& row = vecRows.at(i);                  // 20261109 ZJH 这一行
        const CpkResult& r = row.result;                    // 20261109 ZJH 能力数字
        const bool bHasData = r.n > 0;                      // 20261109 ZJH 有没有值
        QString strName = row.item.displayName();           // 20261109 ZJH 统计项名
        if (!row.item.strUnit.isEmpty()) strName += QStringLiteral(" (") + row.item.strUnit + QLatin1Char(')');   // 20261109 ZJH 带单位
        // 20261109 ZJH P2：工具字段只存选进来之后的件——还没有数据时状态写「从 HH:MM 起有数据」（不让人以为库里该有却读不到）
        const bool bFieldSince = row.item.eKind == vision::CpkKind::ToolField && row.item.nSinceMs > 0;   // 20261109 ZJH 工具字段且知道从几点起
        const QString strSince = bFieldSince ? QDateTime::fromMSecsSinceEpoch(row.item.nSinceMs).toString(QStringLiteral("HH:mm")) : QString();   // 20261109 ZJH 几点起
        const QString strStatus = (r.eStatus == CpkStatus::NoData && bFieldSince) ? tr("从 %1 起有数据").arg(strSince) : cpkStatusText(r.eStatus);   // 20261109 ZJH 状态格的字
        // 20261109 ZJH 八格的字（没有值的数字格写「—」）
        const QStringList lstText{row.item.strStation, strName, QString::number(r.n),
                                  bHasData ? numText(r.dMean) : QStringLiteral("—"),
                                  r.n >= 2 ? numText(r.dSigmaWithin) : QStringLiteral("—"),
                                  indexText(r.bHasCpk, r.dCpk), indexText(r.bHasPpk, r.dPpk), strStatus};
        // 20261109 ZJH 这一行的字色：低于门槛 NG 色、样本少次要字色、规格无效琥珀；别的跟主题缺省
        QColor col;   // 20261109 ZJH 无效色 = 不设
        if (r.eStatus == CpkStatus::BelowTarget) col = t.colorNgText;        // 20261109 ZJH 标红
        else if (r.eStatus == CpkStatus::FewSamples) col = t.colorTextDim;  // 20261109 ZJH 灰色（不标红）
        else if (r.eStatus == CpkStatus::BadSpec) col = t.colorWarnText;    // 20261109 ZJH 规格无效：提示色
        // 20261109 ZJH 悬停：整体 σ、Cp、Pp、最小 / 最大、超规格数、规格与门槛（现场抄数在这里）
        QString strTip = tr("Cp %1 · Pp %2 · 整体 σ %3\n最小 %4 · 最大 %5 · 超规格 %6\n规格 [%7, %8] · 门槛 %9")
                             .arg(indexText(r.bHasCp, r.dCp), indexText(r.bHasPp, r.dPp), r.n >= 2 ? numText(r.dSigmaOverall) : QStringLiteral("—"),
                                  bHasData ? numText(r.dMin) : QStringLiteral("—"), bHasData ? numText(r.dMax) : QStringLiteral("—"))
                             .arg(r.nOutOfSpec)
                             .arg(specSideText(row.spec.hasLsl(), row.spec.dLsl), specSideText(row.spec.hasUsl(), row.spec.dUsl), QString::number(row.spec.dTarget, 'f', 2));
        // 20261109 ZJH P2：工具字段在悬停末尾补一句从几点起有数据（日期也带上：跨天看得出）
        if (bFieldSince) strTip += QLatin1Char('\n') + tr("工具输出：从 %1 起有数据").arg(QDateTime::fromMSecsSinceEpoch(row.item.nSinceMs).toString(QStringLiteral("MM-dd HH:mm")));
        for (int c = 0; c < kColCount; ++c) {               // 20261109 ZJH 逐格
            QTableWidgetItem* pItem = m_pTable->item(i, c);   // 20261109 ZJH 已有的格子
            if (!pItem) {                                   // 20261109 ZJH 没有：建一个
                pItem = new QTableWidgetItem;               // 20261109 ZJH 新格子
                m_pTable->setItem(i, c, pItem);             // 20261109 ZJH 放进表
            }
            pItem->setText(lstText.at(c));                  // 20261109 ZJH 字
            pItem->setToolTip(strTip);                      // 20261109 ZJH 悬停
            const bool bNumber = c >= static_cast<int>(Column::N) && c <= static_cast<int>(Column::Ppk);   // 20261109 ZJH 数字列
            pItem->setTextAlignment(bNumber ? (Qt::AlignRight | Qt::AlignVCenter) : (Qt::AlignLeft | Qt::AlignVCenter));   // 20261109 ZJH 数字右对齐
            if (col.isValid()) pItem->setForeground(col);   // 20261109 ZJH 状态色
            else pItem->setData(Qt::ForegroundRole, QVariant());   // 20261109 ZJH 跟主题缺省（清掉上一回设的色）
        }
    }
    if (nKeep >= 0 && nKeep < m_pTable->rowCount()) m_pTable->setCurrentCell(nKeep, static_cast<int>(Column::Item));   // 20261109 ZJH 选回原来那一行
    // 20261109 ZJH 状态小字：读库中 / 出错 / 截断（都没有就藏起）
    QString strNote;   // 20261109 ZJH 要说的
    // 20261109 ZJH P3：范围是「本班」时先说是哪一班（没在任何一班也说清，免得以为表空是坏了）
    if (m_pStore->range().eKind == CpkRange::Kind::Shift) {
        const int nShift = m_pStore->currentShift();   // 20261109 ZJH 此刻那一班
        strNote = nShift >= 0 ? tr("本班：%1").arg(cpkShiftText(m_pStore->shifts().at(nShift))) : tr("此刻不在任何一班（班次在系统设置「常规」里设）");
    }
    auto fnAdd = [&strNote](const QString& s) { strNote = strNote.isEmpty() ? s : strNote + QStringLiteral(" · ") + s; };   // 20261109 ZJH 接在后面
    if (m_pStore->loading()) fnAdd(tr("正在读记录库…"));   // 20261109 ZJH 回填中
    else if (!m_pStore->lastError().isEmpty()) fnAdd(tr("记录库读不了：%1（只统计开着这一页以后来的件）").arg(m_pStore->lastError()));   // 20261109 ZJH 出错
    else if (m_pStore->truncated()) fnAdd(tr("超过 %1 件：只统计了最近的 %1 件").arg(kCpkMaxRows));   // 20261109 ZJH 截断
    m_pNote->setText(strNote);                 // 20261109 ZJH 字
    m_pNote->setToolTip(strNote);              // 20261109 ZJH 截断时悬停看全
    m_pNote->setVisible(!strNote.isEmpty());   // 20261109 ZJH 有话才露
}

// 20261109 ZJH 用例：行数
int CpkPanel::rowCount() const { return m_pTable->rowCount(); }

// 20261109 ZJH 逻辑列 → 表里的列号（物理列不删，工位列只是藏起来：同号）
int CpkPanel::physicalColumn(Column eCol) const {
    if (eCol == Column::Station && !m_bStationCol) return -1;   // 20261109 ZJH 工位列没露
    return static_cast<int>(eCol);                              // 20261109 ZJH 同号
}

// 20261109 ZJH 用例：某行某列的字
QString CpkPanel::cellText(int nRow, Column eCol) const {
    const int nCol = physicalColumn(eCol);               // 20261109 ZJH 表里的列
    if (nCol < 0 || nRow < 0 || nRow >= m_pTable->rowCount()) return QString();   // 20261109 ZJH 越界 / 没露
    const QTableWidgetItem* pItem = m_pTable->item(nRow, nCol);   // 20261109 ZJH 格子
    return pItem ? pItem->text() : QString();            // 20261109 ZJH 字
}

// 20261109 ZJH 用例：这一行的字色（统计项那一格的）
QColor CpkPanel::rowColor(int nRow) const {
    if (nRow < 0 || nRow >= m_pTable->rowCount()) return QColor();   // 20261109 ZJH 越界
    const QTableWidgetItem* pItem = m_pTable->item(nRow, static_cast<int>(Column::Item));   // 20261109 ZJH 统计项格
    if (!pItem) return QColor();                                     // 20261109 ZJH 没格子
    const QVariant v = pItem->data(Qt::ForegroundRole);              // 20261109 ZJH 设过的字色
    return v.isValid() ? v.value<QBrush>().color() : QColor();       // 20261109 ZJH 没设 = 无效色
}

// 20261109 ZJH 用例：工位列露没露
bool CpkPanel::stationColumnShown() const { return m_bStationCol; }

// 20261109 ZJH 用例：状态小字
QString CpkPanel::noteText() const { return m_pNote->isHidden() ? QString() : m_pNote->text(); }   // 20261109 ZJH 看它自己藏没藏（页签藏着时也照读）

// 20261109 ZJH 用例：露的是空状态
bool CpkPanel::emptyShown() const { return m_pStack->currentIndex() == 1; }

}   // namespace quartz::ui
