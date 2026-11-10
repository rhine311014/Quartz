// 20261109 ZJH CPK 统计 P1：CPK 设置（见头文件）
#include "CpkSettingsPanel.h"
#include "IconNames.h"      // 20261109 ZJH 折叠钮、删除钮的图标名
#include "Icons.h"          // 20261109 ZJH themedIcon
#include "Solution.h"       // 20261109 ZJH 方案（工位、置脏）
#include "UiMetrics.h"      // 20261109 ZJH 边距 / 间隔取刻度令牌

#include <QComboBox>
#include <QDateTime>       // 20261109 ZJH P2：工具字段从几点起有数据
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonDocument>   // 20261109 ZJH 重填签名（紧凑 JSON）
#include <QJsonObject>
#include <QLabel>
#include <QLocale>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QTableWidget>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>   // 20261109 ZJH std::any_of / remove_if / find_if
#include <cmath>       // 20261109 ZJH std::fabs

namespace quartz::ui {

namespace {
constexpr int kColCount = 6;   // 20261109 ZJH 表的列数：统计项 | 单位 | LSL | USL | 门槛 | 删除

// 20261109 ZJH 规格数字写进格子：10 位有效（现场填的 0.005 这类不被截）
QString specCellText(double d) {
    return QString::number(d, 'g', 10);   // 20261109 ZJH 10 位有效数字
}
// 20261109 ZJH 格子里的字 → 数：先按 C 区域（小数点），再按系统区域（小数逗号）；都不成交回假
bool parseNumber(const QString& strText, double* pOut) {
    bool bOk = false;                                         // 20261109 ZJH 成没成
    double d = QLocale::c().toDouble(strText, &bOk);          // 20261109 ZJH 小数点写法
    if (!bOk) d = QLocale::system().toDouble(strText, &bOk);  // 20261109 ZJH 系统区域写法（小数逗号）
    if (bOk && pOut) *pOut = d;                               // 20261109 ZJH 成了才交出
    return bOk;                                               // 20261109 ZJH 交回成没成
}
}   // namespace

// 20261109 ZJH 构造：标题行（折叠钮、标题、添加下拉与按钮）+ 展开块（表、提示行）；缺省收起
CpkSettingsPanel::CpkSettingsPanel(vision::Solution& sol, QWidget* pParent) : QWidget(pParent), m_sol(sol) {
    setObjectName(QStringLiteral("cpkSettingsPanel"));                         // 20261109 ZJH 用例按名字找
    auto* pLay = new QVBoxLayout(this);                                        // 20261109 ZJH 竖排：标题行、展开块
    pLay->setContentsMargins(hvMargins(uiTokens().nSpace2, uiTokens().nSpace1));   // 20261109 ZJH 左右 8、上下 4（刻度令牌）
    pLay->setSpacing(uiTokens().nSpace1);                                      // 20261109 ZJH 行间 4
    auto* pHead = new QHBoxLayout;                                             // 20261109 ZJH 标题行
    pHead->setContentsMargins(0, 0, 0, 0);                                     // 20261109 ZJH 不留边
    pHead->setSpacing(uiTokens().nSpace1);                                     // 20261109 ZJH 控件之间 4
    m_pToggle = new QToolButton(this);                                         // 20261109 ZJH 折叠钮
    m_pToggle->setObjectName(QStringLiteral("cpkSettingsToggle"));             // 20261109 ZJH 用例按名字找
    m_pToggle->setAutoRaise(true);                                             // 20261109 ZJH 平时不画边框
    m_pToggle->setToolTip(tr("展开 / 收起 CPK 统计项"));                       // 20261109 ZJH 悬停说明
    m_pToggle->setAccessibleName(tr("展开 / 收起 CPK 统计项"));                // 20261109 ZJH 只有图标：读屏要名字
    connect(m_pToggle, &QToolButton::clicked, this, [this] { setExpanded(!m_bExpanded); });   // 20261109 ZJH 点了翻转
    pHead->addWidget(m_pToggle);                                               // 20261109 ZJH 最左
    m_pTitle = new QLabel(this);                                               // 20261109 ZJH 标题
    m_pTitle->setObjectName(QStringLiteral("cpkSettingsTitle"));               // 20261109 ZJH 用例按名字找
    applyFontRole(m_pTitle, FontRole::Subtitle);                               // 20261109 ZJH 小标题字号
    pHead->addWidget(m_pTitle);                                                // 20261109 ZJH 折叠钮右边
    pHead->addStretch(1);                                                      // 20261109 ZJH 余宽推开
    m_pAddCombo = new QComboBox(this);                                         // 20261109 ZJH 添加的下拉
    m_pAddCombo->setObjectName(QStringLiteral("cpkAddCombo"));                 // 20261109 ZJH 用例按名字找
    // 20261109 ZJH 悬停说候选从哪来（P2：三类——见过的检查项、工具的数值输出、对位工位的对位结果）
    m_pAddCombo->setToolTip(tr("可加的取值：这个工位见过的检查项（记录库里的、来过的件、最近一次）、工具的数值输出、对位工位的对位结果"));
    m_pAddCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);       // 20261109 ZJH 不按最长的项撑宽
    m_pAddCombo->setMinimumContentsLength(12);                                 // 20261109 ZJH 至少放下 12 个字
    pHead->addWidget(m_pAddCombo);                                             // 20261109 ZJH 标题行右侧
    m_pBtnAdd = new QPushButton(themedIcon(QString::fromLatin1(icons::kAdd)), tr("添加"), this);   // 20261109 ZJH 「添加」
    m_pBtnAdd->setObjectName(QStringLiteral("cpkAdd"));                        // 20261109 ZJH 用例按名字找
    m_pBtnAdd->setToolTip(tr("把下拉里选的取值加成统计项（规格在表里填）"));   // 20261109 ZJH 悬停说明（P2：不只检查项）
    connect(m_pBtnAdd, &QPushButton::clicked, this, [this] { addCandidate(m_pAddCombo->currentIndex()); });   // 20261109 ZJH 加下拉选的那一个
    pHead->addWidget(m_pBtnAdd);                                               // 20261109 ZJH 最右
    pLay->addLayout(pHead);                                                    // 20261109 ZJH 标题行在上
    m_pBody = new QWidget(this);                                               // 20261109 ZJH 展开块
    auto* pBodyL = new QVBoxLayout(m_pBody);                                   // 20261109 ZJH 竖排：表、提示行
    pBodyL->setContentsMargins(0, 0, 0, 0);                                    // 20261109 ZJH 不留边
    pBodyL->setSpacing(uiTokens().nSpace1);                                    // 20261109 ZJH 行间 4
    m_pTable = new QTableWidget(0, kColCount, m_pBody);                        // 20261109 ZJH 表
    m_pTable->setObjectName(QStringLiteral("cpkSettingsTable"));               // 20261109 ZJH 用例按名字找
    // 20261109 ZJH 表头（LSL / USL 是通用记号，不译；删除那一列不写字）
    m_pTable->setHorizontalHeaderLabels({tr("统计项"), tr("单位"), QStringLiteral("LSL"), QStringLiteral("USL"), tr("门槛"), QString()});
    if (QTableWidgetItem* pH = m_pTable->horizontalHeaderItem(static_cast<int>(Column::Lsl))) pH->setToolTip(tr("规格下限：空着 = 不限（与判 OK / NG 的公差分开填）"));   // 20261109 ZJH 悬停说明
    if (QTableWidgetItem* pH = m_pTable->horizontalHeaderItem(static_cast<int>(Column::Usl))) pH->setToolTip(tr("规格上限：空着 = 不限"));   // 20261109 ZJH 悬停说明
    if (QTableWidgetItem* pH = m_pTable->horizontalHeaderItem(static_cast<int>(Column::Target))) pH->setToolTip(tr("Cpk 低于它标红；空着 = 1.33"));   // 20261109 ZJH 悬停说明
    m_pTable->verticalHeader()->setVisible(false);                             // 20261109 ZJH 不要行号
    m_pTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);  // 20261109 ZJH 列宽按比例铺满（不量内容）
    m_pTable->horizontalHeader()->setSectionResizeMode(static_cast<int>(Column::Remove), QHeaderView::Fixed);   // 20261109 ZJH 删除列固定窄
    m_pTable->horizontalHeader()->resizeSection(static_cast<int>(Column::Remove), uiTokens().nSpace5 + uiTokens().nSpace2);   // 20261109 ZJH 放下一个图标钮
    m_pTable->setSelectionMode(QAbstractItemView::SingleSelection);            // 20261109 ZJH 单选格子
    m_pTable->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed | QAbstractItemView::AnyKeyPressed);   // 20261109 ZJH 双击 / F2 / 直接敲
    m_pTable->setMinimumHeight(uiTokens().nSpace5 * 4);                        // 20261109 ZJH 至少放下表头 + 两三行
    m_pTable->setMaximumHeight(uiTokens().nSpace5 * 10);                       // 20261109 ZJH 至多约 8 行（判定页的图与上下限总表还要地方）
    connect(m_pTable, &QTableWidget::itemChanged, this, &CpkSettingsPanel::onItemChanged);   // 20261109 ZJH 敲完回车 / 离开：生效
    pBodyL->addWidget(m_pTable);                                               // 20261109 ZJH 表
    m_pHint = new QLabel(m_pBody);                                             // 20261109 ZJH 提示行
    m_pHint->setObjectName(QStringLiteral("cpkSettingsHint"));                 // 20261109 ZJH 用例按名字找
    m_pHint->setTextFormat(Qt::PlainText);                                     // 20261109 ZJH 名字是人起的：纯文本
    m_pHint->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);      // 20261109 ZJH 横向不报最小宽（全文在悬停）
    applyFontRole(m_pHint, FontRole::Caption);                                 // 20261109 ZJH 辅助字号
    m_pHint->hide();                                                           // 20261109 ZJH 没话说时藏起
    pBodyL->addWidget(m_pHint);                                                // 20261109 ZJH 表下面
    pLay->addWidget(m_pBody);                                                  // 20261109 ZJH 展开块在标题行下面
    setExpanded(false);   // 20261109 ZJH 缺省收起（判定页的图与上下限总表不被挤小）
    refresh();            // 20261109 ZJH 先填一次（还没有工位：空表）
}

// 20261109 ZJH 换工位
void CpkSettingsPanel::setStation(const QString& strStation) {
    if (strStation == m_strStation) return;   // 20261109 ZJH 同一个：不重填
    m_strStation = strStation;                // 20261109 ZJH 记下
    showHint(QString());                      // 20261109 ZJH 上一个工位的提示不留
    refresh();                                // 20261109 ZJH 按新工位重填
}

// 20261109 ZJH 只读：表不可改、添加 / 删除灰掉
void CpkSettingsPanel::setReadOnly(bool bReadOnly, const QString& strWhy) {
    if (bReadOnly == m_bReadOnly && strWhy == m_strReadOnlyWhy) return;   // 20261109 ZJH 没变：不重填
    m_bReadOnly = bReadOnly;        // 20261109 ZJH 记下
    m_strReadOnlyWhy = strWhy;      // 20261109 ZJH 原因
    refresh();                      // 20261109 ZJH 按新状态重填（格子的可改、删除钮的灰）
}

// 20261109 ZJH 展开 / 收起
void CpkSettingsPanel::setExpanded(bool bExpanded) {
    const bool bChanged = bExpanded != m_bExpanded;   // 20261109 ZJH 真的变了
    m_bExpanded = bExpanded;                          // 20261109 ZJH 记下
    m_pBody->setVisible(bExpanded);                   // 20261109 ZJH 表与提示行跟着露 / 藏
    m_pAddCombo->setVisible(bExpanded);               // 20261109 ZJH 添加的下拉也只在展开时露
    m_pBtnAdd->setVisible(bExpanded);                 // 20261109 ZJH 「添加」同上
    refreshToggleIcon();                              // 20261109 ZJH 折叠钮换图标
    if (bChanged && bExpanded) rebuildCandidates();   // 20261109 ZJH 展开时候选按此刻见过的重列（收起期间来过的新项也列上）
    if (bChanged) emit expandedChanged(bExpanded);    // 20261109 ZJH 告诉宿主
}

// 20261109 ZJH 折叠钮的图标：收起 = 向右、展开 = 向下
void CpkSettingsPanel::refreshToggleIcon() {
    m_pToggle->setIcon(themedIcon(QString::fromLatin1(m_bExpanded ? icons::kChevronDown : icons::kChevronRight), IconTone::Dim));   // 20261109 ZJH 次要字色
}

// 20261109 ZJH 此刻方案对应的签名：工位、这个工位的统计项、规格表、只读
QString CpkSettingsPanel::fillSignature() const {
    const vision::StationDef* pSt = m_sol.station(m_strStation);   // 20261109 ZJH 此刻的工位
    const QJsonValue vItems = pSt ? pSt->extra.value(QLatin1String(vision::kCpkItemsKey)) : QJsonValue();   // 20261109 ZJH 统计项原文
    const QJsonObject oSig{{QStringLiteral("st"), m_strStation}, {QStringLiteral("items"), vItems},
                           {QStringLiteral("specs"), m_sol.extra.value(QLatin1String(vision::kCpkSpecsKey))}, {QStringLiteral("ro"), m_bReadOnly}};   // 20261109 ZJH 拼成一个对象
    return QString::fromUtf8(QJsonDocument(oSig).toJson(QJsonDocument::Compact));   // 20261109 ZJH 紧凑 JSON 当签名
}

// 20261109 ZJH 别处改了方案：真变了才重填
void CpkSettingsPanel::syncFromSolution() {
    if (fillSignature() == m_strFilledSig) return;   // 20261109 ZJH 没变：不动（下拉里正选着的、提示行都留着）
    refresh();                                       // 20261109 ZJH 变了：重填
}

// 20261109 ZJH 按方案重填表与候选
void CpkSettingsPanel::refresh() {
    m_strFilledSig = fillSignature();                // 20261109 ZJH 记下这一次按什么填的
    const vision::StationDef* pSt = m_sol.station(m_strStation);   // 20261109 ZJH 此刻的工位（没有 = 空表）
    const QVector<vision::CpkItem> vecItems = pSt ? vision::cpkItemsOf(*pSt) : QVector<vision::CpkItem>();   // 20261109 ZJH 这个工位的统计项
    const vision::CpkSpecMap specs = vision::cpkSpecsOf(m_sol);    // 20261109 ZJH 本配方的规格
    m_pTitle->setText(tr("CPK 统计项（%1）").arg(vecItems.size()));   // 20261109 ZJH 标题带条数（收起时也看得出有几条）
    {
        m_bFilling = true;                          // 20261109 ZJH 下面改格子不当成用户改的
        const QSignalBlocker blocker(m_pTable);     // 20261109 ZJH 不发 itemChanged
        m_pTable->setRowCount(static_cast<int>(vecItems.size()));   // 20261109 ZJH 行数
        for (int i = 0; i < vecItems.size(); ++i) {   // 20261109 ZJH 逐行
            const vision::CpkItem& it = vecItems.at(i);         // 20261109 ZJH 这一条
            const vision::CpkSpec spec = specs.value(it.strId);   // 20261109 ZJH 它的规格（没填 = 两侧不限）
            // 20261109 ZJH 五格的字：统计项、单位、LSL（不限 = 空）、USL、门槛
            const QStringList lstText{it.displayName(), it.strUnit, spec.hasLsl() ? specCellText(spec.dLsl) : QString(),
                                      spec.hasUsl() ? specCellText(spec.dUsl) : QString(), specCellText(spec.dTarget)};
            // 20261109 ZJH P2：统计项那一格的悬停——工具字段说从几点起有数据（只存选进来之后的件），对位结果说取的是哪个数
            QString strItemTip;   // 20261109 ZJH 悬停（空 = 不设）
            if (it.eKind == vision::CpkKind::ToolField && it.nSinceMs > 0) {   // 20261109 ZJH 工具字段：从加进来那一刻起有数据
                strItemTip = tr("工具输出 %1：从 %2 起有数据（工具字段只存选进统计项之后的件）")
                                 .arg(vision::cpkFieldValueKey(it.strNode, it.strKey), QDateTime::fromMSecsSinceEpoch(it.nSinceMs).toString(QStringLiteral("MM-dd HH:mm")));
            } else if (it.eKind == vision::CpkKind::Assembly) {             // 20261109 ZJH 对位结果：每件都存，历史可算
                strItemTip = tr("对位结果 %1：对位工位每件都存").arg(it.strKey);
            }
            for (int c = 0; c < static_cast<int>(Column::Remove); ++c) {   // 20261109 ZJH 逐格（删除列另放按钮）
                QTableWidgetItem* pItem = m_pTable->item(i, c);   // 20261109 ZJH 已有的格子（重填时复用：别在它自己的信号里删它）
                if (!pItem) {                                     // 20261109 ZJH 没有：建
                    pItem = new QTableWidgetItem;                 // 20261109 ZJH 新格子
                    m_pTable->setItem(i, c, pItem);               // 20261109 ZJH 放进表
                }
                pItem->setText(lstText.at(c));                    // 20261109 ZJH 字
                pItem->setToolTip(c == static_cast<int>(Column::Item) ? strItemTip : QString());   // 20261109 ZJH P2：只有统计项那一格有悬停
                pItem->setData(Qt::UserRole, it.strId);           // 20261109 ZJH 记着是哪一条（按 id 认，不按行号）
                const bool bEditable = !m_bReadOnly && c >= static_cast<int>(Column::Lsl);   // 20261109 ZJH 只有规格三格可改
                pItem->setFlags(bEditable ? (Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsEditable)
                                          : (Qt::ItemIsEnabled | Qt::ItemIsSelectable));   // 20261109 ZJH 可改 / 只读
            }
            auto* pBtn = new QToolButton(m_pTable);               // 20261109 ZJH 这一行的删除钮
            pBtn->setIcon(themedIcon(QString::fromLatin1(icons::kDelete), IconTone::Dim));   // 20261109 ZJH 垃圾桶（次要字色）
            pBtn->setAutoRaise(true);                             // 20261109 ZJH 平时不画边框
            pBtn->setToolTip(tr("删除这一条统计项（连同本配方里它的规格）"));   // 20261109 ZJH 悬停说删什么
            pBtn->setAccessibleName(tr("删除统计项"));            // 20261109 ZJH 只有图标：读屏要名字
            pBtn->setEnabled(!m_bReadOnly);                       // 20261109 ZJH 只读时灰
            const QString strId = it.strId;                       // 20261109 ZJH 按 id 删（行号会变）
            // 20261109 ZJH 排队连接：删完会重填表、换掉这颗钮——不能在它自己的 clicked 里当场删它
            connect(pBtn, &QToolButton::clicked, this, [this, strId] {
                for (int r = 0; r < m_pTable->rowCount(); ++r) {   // 20261109 ZJH 按 id 找此刻的行
                    const QTableWidgetItem* pIt = m_pTable->item(r, static_cast<int>(Column::Item));   // 20261109 ZJH 统计项格
                    if (pIt && pIt->data(Qt::UserRole).toString() == strId) { removeRow(r); return; }  // 20261109 ZJH 找到：删
                }
            }, Qt::QueuedConnection);
            m_pTable->setCellWidget(i, static_cast<int>(Column::Remove), pBtn);   // 20261109 ZJH 放进删除列（旧钮由表 deleteLater）
        }
        m_bFilling = false;   // 20261109 ZJH 重填完
    }
    m_pTable->setEditTriggers(m_bReadOnly ? QAbstractItemView::EditTriggers(QAbstractItemView::NoEditTriggers)
                                          : (QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed | QAbstractItemView::AnyKeyPressed));   // 20261109 ZJH 只读时不进编辑
    rebuildCandidates();   // 20261109 ZJH 候选跟着（已加的不列）
    if (m_bReadOnly) showHint(m_strReadOnlyWhy);   // 20261109 ZJH 只读：说原因
}

// 20261109 ZJH 按候选来源重填添加下拉（已加的不列）
void CpkSettingsPanel::rebuildCandidates() {
    m_vecCandidates.clear();   // 20261109 ZJH 从头收
    const vision::StationDef* pSt = m_sol.station(m_strStation);   // 20261109 ZJH 此刻的工位
    if (pSt && m_fnCandidates) {   // 20261109 ZJH 有工位、接了来源
        const QVector<vision::CpkItem> vecItems = vision::cpkItemsOf(*pSt);   // 20261109 ZJH 已加的
        for (const CpkSeenItem& s : m_fnCandidates(m_strStation)) {         // 20261109 ZJH 逐个候选
            // 20261109 ZJH P2：同种类、同节点、同项 = 已加（工具字段与同名检查项不是一回事；对位键节点都是空的）
            const bool bAdded = std::any_of(vecItems.cbegin(), vecItems.cend(), [&s](const vision::CpkItem& it) {
                return it.eKind == s.eKind && it.strNode == s.strNode && it.strKey == s.strItem;
            });
            if (!bAdded && !s.strItem.isEmpty() && !m_vecCandidates.contains(s)) m_vecCandidates.push_back(s);   // 20261109 ZJH 没加过、有名字、没列过才列
        }
    }
    const QSignalBlocker blocker(m_pAddCombo);   // 20261109 ZJH 重填不发信号
    m_pAddCombo->clear();                        // 20261109 ZJH 清空
    for (const CpkSeenItem& s : m_vecCandidates) {   // 20261109 ZJH 逐个候选
        // 20261109 ZJH P2：宿主给了显示字就用它（工具字段「节点 · 字段显示名」、对位键的显示名），没给按「节点 · 项」拼（P1 检查项）
        QString strText = !s.strDisplay.isEmpty() ? s.strDisplay : s.strNode + QStringLiteral(" · ") + s.strItem;
        if (!s.strUnit.isEmpty()) strText += QStringLiteral(" (") + s.strUnit + QLatin1Char(')');   // 20261109 ZJH 带单位
        m_pAddCombo->addItem(strText);           // 20261109 ZJH 一项
    }
    if (m_vecCandidates.isEmpty()) m_pAddCombo->setPlaceholderText(tr("没有可加的取值（检查项要先跑一件）"));   // 20261109 ZJH 空着时说为什么
    m_pAddCombo->setEnabled(!m_bReadOnly && !m_vecCandidates.isEmpty());   // 20261109 ZJH 没候选 / 只读：灰
    m_pBtnAdd->setEnabled(!m_bReadOnly && !m_vecCandidates.isEmpty());     // 20261109 ZJH 同上
}

// 20261109 ZJH 格子改了：规格三格换算、写一步
void CpkSettingsPanel::onItemChanged(QTableWidgetItem* pItem) {
    if (m_bFilling || !pItem || m_bReadOnly) return;   // 20261109 ZJH 重填 / 只读：不是用户改的
    const int nCol = pItem->column();                  // 20261109 ZJH 哪一列
    if (nCol < static_cast<int>(Column::Lsl) || nCol > static_cast<int>(Column::Target)) return;   // 20261109 ZJH 只认规格三格
    const QString strId = pItem->data(Qt::UserRole).toString();   // 20261109 ZJH 哪一条
    const vision::StationDef* pSt = m_sol.station(m_strStation);   // 20261109 ZJH 工位
    const QVector<vision::CpkItem> vecItems = pSt ? vision::cpkItemsOf(*pSt) : QVector<vision::CpkItem>();   // 20261109 ZJH 统计项
    const auto itItem = std::find_if(vecItems.cbegin(), vecItems.cend(), [&strId](const vision::CpkItem& it) { return it.strId == strId; });   // 20261109 ZJH 按 id 找
    if (itItem == vecItems.cend()) { refresh(); return; }   // 20261109 ZJH 这一条已经不在（别处删了）：按方案退回
    const QString strText = pItem->text().trimmed();        // 20261109 ZJH 敲的字
    const Column eCol = static_cast<Column>(nCol);          // 20261109 ZJH 列
    double dValue = 0.0;                                    // 20261109 ZJH 换算出的数
    if (strText.isEmpty()) {                                // 20261109 ZJH 空着
        // 20261109 ZJH LSL 空 = −不限、USL 空 = 不限、门槛空 = 缺省 1.33
        dValue = eCol == Column::Lsl ? -vision::kCpkUnlimited : (eCol == Column::Usl ? vision::kCpkUnlimited : vision::kCpkDefaultTarget);
    } else if (!parseNumber(strText, &dValue)) {            // 20261109 ZJH 不是数
        showHint(tr("「%1」不是数：填数字，空着 = 不限").arg(strText));   // 20261109 ZJH 说为什么没收
        refresh();                                          // 20261109 ZJH 格子按方案退回
        return;
    } else if (eCol == Column::Target && dValue <= 0.0) {   // 20261109 ZJH 门槛要正数
        showHint(tr("门槛要大于 0（常用 1.33 / 1.67）"));    // 20261109 ZJH 说为什么没收
        refresh();                                          // 20261109 ZJH 格子按方案退回
        return;
    } else if (eCol != Column::Target && std::fabs(dValue) >= vision::kCpkUnlimited) {   // 20261109 ZJH 撞上「不限」哨兵的数
        showHint(tr("规格的绝对值要小于 1e9（不限就空着）"));   // 20261109 ZJH 说为什么没收
        refresh();                                          // 20261109 ZJH 格子按方案退回
        return;
    }
    vision::CpkSpecMap specs = vision::cpkSpecsOf(m_sol);   // 20261109 ZJH 本配方此刻的规格表
    vision::CpkSpec spec = specs.value(strId);              // 20261109 ZJH 这一条的（没填 = 缺省）
    if (eCol == Column::Lsl) spec.dLsl = dValue;            // 20261109 ZJH 改下限
    else if (eCol == Column::Usl) spec.dUsl = dValue;       // 20261109 ZJH 改上限
    else spec.dTarget = dValue;                             // 20261109 ZJH 改门槛
    if (specs.contains(strId) && specs.value(strId) == spec) { refresh(); return; }   // 20261109 ZJH 没变（同值、空着本来就不限）：不写
    if (!specs.contains(strId) && spec == vision::CpkSpec()) { refresh(); return; }   // 20261109 ZJH 没填过、改完还是缺省：不写
    specs.insert(strId, spec);                              // 20261109 ZJH 放回
    // 20261109 ZJH 这一步的名字与合并键（连着改同一格 1 s 内合成一步）
    const QString strField = eCol == Column::Lsl ? QStringLiteral("LSL") : (eCol == Column::Usl ? QStringLiteral("USL") : tr("门槛"));
    const QString strStep = tr("改 CPK「%1」的 %2").arg(itItem->displayName(), strField);
    const QString strMerge = QStringLiteral("cpk/%1/%2/%3").arg(m_strStation, strId).arg(nCol);
    commit(strStep, strMerge, [this, specs](QString*) {     // 20261109 ZJH 写规格表（当前配方）
        vision::setCpkSpecs(m_sol, specs);                  // 20261109 ZJH 写回、置脏
        return true;                                        // 20261109 ZJH 写成
    });
}

// 20261109 ZJH 经宿主（没接就直接）写一步
bool CpkSettingsPanel::commit(const QString& strText, const QString& strMergeKey, const WriteFn& fnWrite) {
    QString strWhy;   // 20261109 ZJH 没写成的原因
    const bool bOk = m_fnCommit ? m_fnCommit(strText, strMergeKey, fnWrite, &strWhy) : fnWrite(&strWhy);   // 20261109 ZJH 宿主管权限 / 撤销 / 通知
    showHint(bOk ? QString() : (strWhy.isEmpty() ? tr("没改成") : strWhy));   // 20261109 ZJH 没成说原因，成了清掉旧提示
    refresh();        // 20261109 ZJH 表按方案重填（成了是新值、没成退回）
    return bOk;       // 20261109 ZJH 交回成没成
}

// 20261109 ZJH 删一行：统计项连同本配方里它的规格（一步）
bool CpkSettingsPanel::removeRow(int nRow) {
    if (m_bReadOnly || nRow < 0 || nRow >= m_pTable->rowCount()) return false;   // 20261109 ZJH 只读 / 越界
    const QTableWidgetItem* pIt = m_pTable->item(nRow, static_cast<int>(Column::Item));   // 20261109 ZJH 统计项格
    if (!pIt) return false;                                        // 20261109 ZJH 没格子
    const QString strId = pIt->data(Qt::UserRole).toString();     // 20261109 ZJH 哪一条
    const QString strName = pIt->text();                          // 20261109 ZJH 名字（撤销栈里显示）
    const QString strStation = m_strStation;                      // 20261109 ZJH 工位
    // 20261109 ZJH 写：统计项去掉这一条、规格表去掉它（同一步，撤销一起回来）
    return commit(tr("删除 CPK 统计项「%1」").arg(strName), QString(), [this, strId, strStation](QString* pWhy) {
        const vision::StationDef* pSt = m_sol.station(strStation);   // 20261109 ZJH 工位
        if (!pSt) return false;                                      // 20261109 ZJH 工位没了
        QVector<vision::CpkItem> vecItems = vision::cpkItemsOf(*pSt);   // 20261109 ZJH 此刻的统计项
        vecItems.erase(std::remove_if(vecItems.begin(), vecItems.end(), [&strId](const vision::CpkItem& it) { return it.strId == strId; }), vecItems.end());   // 20261109 ZJH 去掉这一条
        if (!vision::setCpkItems(m_sol, strStation, vecItems, pWhy)) return false;   // 20261109 ZJH 写统计项（失败原因交回）
        vision::CpkSpecMap specs = vision::cpkSpecsOf(m_sol);       // 20261109 ZJH 规格表
        if (specs.remove(strId) > 0) vision::setCpkSpecs(m_sol, specs);   // 20261109 ZJH 有它的规格才写
        return true;                                                 // 20261109 ZJH 写成
    });
}

// 20261109 ZJH 用例：添加下拉里的候选
QStringList CpkSettingsPanel::candidateTexts() const {
    QStringList lst;   // 20261109 ZJH 结果
    for (int i = 0; i < m_pAddCombo->count(); ++i) lst << m_pAddCombo->itemText(i);   // 20261109 ZJH 逐项
    return lst;        // 20261109 ZJH 交回
}

// 20261109 ZJH 加下拉里第 n 个候选
bool CpkSettingsPanel::addCandidate(int nIndex) {
    if (m_bReadOnly || nIndex < 0 || nIndex >= m_vecCandidates.size()) return false;   // 20261109 ZJH 只读 / 越界
    const CpkSeenItem s = m_vecCandidates.at(nIndex);   // 20261109 ZJH 选的那一个（拷贝：下面重填会换掉候选表）
    vision::CpkItem item;                              // 20261109 ZJH 新统计项
    item.strId = vision::newCpkItemId(m_sol);          // 20261109 ZJH 新 id（不与已有的、规格表里的撞）
    item.strStation = m_strStation;                    // 20261109 ZJH 工位
    item.eKind = s.eKind;                              // 20261109 ZJH P2：照候选的种类（检查项 / 工具字段 / 对位结果）
    item.strNode = s.strNode;                          // 20261109 ZJH 节点（对位键为空）
    item.strKey = s.strItem;                           // 20261109 ZJH 检查项名 / 字段名 / 对位键
    item.strUnit = s.strUnit;                          // 20261109 ZJH 单位
    if (s.eKind == vision::CpkKind::ToolField) {       // 20261109 ZJH P2 工具字段：显示名照候选（「节点 · 字段显示名」），记下从几点起有数据
        item.strName = s.strDisplay;                   // 20261109 ZJH 显示名（空 = 按「节点 · 字段名」拼）
        item.nSinceMs = QDateTime::currentMSecsSinceEpoch();   // 20261109 ZJH 只存选进来之后的件：之前的件库里没有它
    }
    const QString strStation = m_strStation;           // 20261109 ZJH 工位（写时再找）
    const bool bOk = commit(tr("添加 CPK 统计项「%1」").arg(item.displayName()), QString(), [this, item, strStation](QString* pWhy) {
        const vision::StationDef* pSt = m_sol.station(strStation);   // 20261109 ZJH 工位
        if (!pSt) return false;                                      // 20261109 ZJH 工位没了
        QVector<vision::CpkItem> vecItems = vision::cpkItemsOf(*pSt);   // 20261109 ZJH 此刻的统计项
        vecItems.push_back(item);                                    // 20261109 ZJH 接在末尾
        return vision::setCpkItems(m_sol, strStation, vecItems, pWhy);   // 20261109 ZJH 写（失败原因交回；成了经方案回调热换运行器的选中组）
    });
    // 20261109 ZJH P2 工具字段：说清从几点起有数据（之前的件库里没存这个字段，页签这一条从下一件开始数）
    if (bOk && item.eKind == vision::CpkKind::ToolField) {
        showHint(tr("「%1」从 %2 起有数据：工具字段只存选进统计项之后的件").arg(item.displayName(), QDateTime::fromMSecsSinceEpoch(item.nSinceMs).toString(QStringLiteral("HH:mm"))));
    }
    return bOk;   // 20261109 ZJH 交回写成没有
}

// 20261109 ZJH 用例：行数
int CpkSettingsPanel::rowCount() const { return m_pTable->rowCount(); }

// 20261109 ZJH 用例：某格的字
QString CpkSettingsPanel::cellText(int nRow, Column eCol) const {
    const QTableWidgetItem* pItem = m_pTable->item(nRow, static_cast<int>(eCol));   // 20261109 ZJH 格子（越界 = 空）
    return pItem ? pItem->text() : QString();   // 20261109 ZJH 字
}

// 20261109 ZJH 用例：在格子里敲字回车（同用户编辑完提交：表发 itemChanged）
bool CpkSettingsPanel::editCell(int nRow, Column eCol, const QString& strText) {
    if (eCol != Column::Lsl && eCol != Column::Usl && eCol != Column::Target) return false;   // 20261109 ZJH 只有规格三格可敲
    QTableWidgetItem* pItem = m_pTable->item(nRow, static_cast<int>(eCol));   // 20261109 ZJH 格子
    if (!pItem || !(pItem->flags() & Qt::ItemIsEditable)) return false;       // 20261109 ZJH 没有 / 只读
    pItem->setText(strText);   // 20261109 ZJH 改字：表发 itemChanged → onItemChanged 写一步
    return true;               // 20261109 ZJH 敲进去了（写没写成看提示行与方案）
}

// 20261109 ZJH 提示行说一句（空 = 藏起）
void CpkSettingsPanel::showHint(const QString& strText) {
    m_pHint->setText(strText);                 // 20261109 ZJH 字
    m_pHint->setToolTip(strText);              // 20261109 ZJH 截断时悬停看全
    m_pHint->setVisible(!strText.isEmpty());   // 20261109 ZJH 有话才露
}

// 20261109 ZJH 用例：提示行的字
QString CpkSettingsPanel::hintText() const { return m_pHint->isHidden() ? QString() : m_pHint->text(); }   // 20261109 ZJH 收起时展开块藏着也照读（看的是它自己藏没藏）

// 20261109 ZJH 用例：标题的字
QString CpkSettingsPanel::titleText() const { return m_pTitle->text(); }

}   // namespace quartz::ui
