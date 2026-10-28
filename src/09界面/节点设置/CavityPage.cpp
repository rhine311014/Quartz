// 20260928 ZJH ⑤b P6b：「穴位」页（见 CavityPage.h 头注）。只摆与转发；判据在 CavityTeach
#include "CavityPage.h"
#include "UiMetrics.h"   // 20261028 ZJH P3-i（审核 V10）：边距 / 间隔取刻度令牌
#include "ButtonTone.h"   // 20261028 ZJH P3-e（审核 V9）：删除 / 清空这类按钮上危险语气
#include "Theme.h"   // 提示文字的次要色 / 不合格色 / 提醒色（换主题跟着换）
#include "ThemedWidgets.h"   // 20261028 ZJH P3-h：页顶说明收进 ⓘ（InfoTip）

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStringList>
#include <QTableWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

namespace {
// 20260928 ZJH 表格三列
constexpr int kColNo  = 0;   // 号（不可改）
constexpr int kColRow = 1;   // 行
constexpr int kColCol = 2;   // 列

// 20260928 ZJH 编号方式的中文（提示行「按『先行后列 · 左上起』重新编号」）
QString orderText(CavityOrder order) { return order == CavityOrder::RowMajor ? QCoreApplication::translate("quartz::ui::CavityPage", "先行后列") : QCoreApplication::translate("quartz::ui::CavityPage", "先列后行"); }
QString cornerText(CavityCorner corner) {
    switch (corner) {
    case CavityCorner::TopLeft:     return QCoreApplication::translate("quartz::ui::CavityPage", "左上起");
    case CavityCorner::TopRight:    return QCoreApplication::translate("quartz::ui::CavityPage", "右上起");
    case CavityCorner::BottomLeft:  return QCoreApplication::translate("quartz::ui::CavityPage", "左下起");
    case CavityCorner::BottomRight: return QCoreApplication::translate("quartz::ui::CavityPage", "右下起");
    }
    return QString();   // 枚举全覆盖，走不到
}

// 20260928 ZJH 「在参考图上示教」两种悬停提示：有参考图时说它做什么，没有时说为什么灰着
QString teachRefTip(bool bHasRef) {
    return bHasRef ? QCoreApplication::translate("quartz::ui::CavityPage", "用上次建模的那张参考图，把整盘的件都找出来当穴位（参考图就是参考系，不用反投影）。"
                                    "参考图不是整盘的图时（合成模型 / 装模板来的）会找不到几个——改用当前工作图")
                   : QCoreApplication::translate("quartz::ui::CavityPage", "这个节点还没建过模（没有参考图）：先到「建模」页建模，或在当前工作图上示教");
}

// 20260928 ZJH 一行按钮：水平摆、左对齐、右边留伸缩
QHBoxLayout* rowLayout(QWidget* pHost) {
    auto* pLayout = new QHBoxLayout(pHost);
    pLayout->setContentsMargins(0, 0, 0, 0);
    pLayout->setSpacing(uiTokens().nSpace2);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(6)
    return pLayout;
}

// 20260928 ZJH 会换行的纯文本标签（运行时文字：不省略也不撑宽窗口——换行标签的最小宽度很小）
QLabel* wrapLabel(QWidget* pParent) {
    auto* pLabel = new QLabel(pParent);
    pLabel->setWordWrap(true);
    pLabel->setTextFormat(Qt::PlainText);
    return pLabel;
}

// 20260928 ZJH 坐标输入框：参考系像素，一位小数（穴位只为认件，JSON 里存两位）
QDoubleSpinBox* coordSpin(QWidget* pParent) {
    auto* pSpin = new QDoubleSpinBox(pParent);
    pSpin->setRange(-100000.0, 100000.0);   // 参考系可能在图外（上游基准把料盘挪开了），不钳到正数
    pSpin->setDecimals(1);
    return pSpin;
}
}   // namespace

CavityPage::CavityPage(QWidget* pParent) : QWidget(pParent) {
    auto* pLayout = new QVBoxLayout(this);
    pLayout->setContentsMargins(uniformMargins(uiTokens().nSpace2));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(8, 8, 8, 8)
    pLayout->setSpacing(uiTokens().nSpace2);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(6)

    // 20260928 ZJH 常驻一句：穴位跟什么走（R9 / R11）
    // 20261028 ZJH P3-h（设计 §8，审核 V13）：这句收进下面示教那一行末尾的 ⓘ（原来是页顶一段常驻折行字，原字原样）

    // 20260928 ZJH ① 示教
    auto* pTeachRow = new QWidget(this);
    auto* pTeachLayout = rowLayout(pTeachRow);
    m_pTeachRef = new QPushButton(tr("在参考图上示教"), pTeachRow);
    m_pTeachWork = new QPushButton(tr("在当前工作图上示教"), pTeachRow);
    m_pTeachWork->setToolTip(tr("把流程跑到本节点、找出当前工作图上的全部件当穴位；有上游定位时按这一刻的输入基准换回参考系"));
    pTeachLayout->addWidget(m_pTeachRef);
    pTeachLayout->addWidget(m_pTeachWork);
    // 20261028 ZJH P3-h：穴位跟什么走、示教后查找个数怎么设——收进示教按钮后面的 ⓘ
    auto* pHeadTip = new InfoTip(tr("穴位坐标相对本节点的输入基准：上游接了定位时穴位随料盘一起走，没接时固定在图上。"
                                    "示教后查找个数自动设为穴位数 + 1（多放的件才查得出）"), pTeachRow);
    pTeachLayout->addWidget(pHeadTip, 0, Qt::AlignVCenter);   // 20261028 ZJH 紧跟示教按钮、竖直居中（与按钮同一行）
    pTeachLayout->addStretch(1);
    pLayout->addWidget(pTeachRow);
    connect(m_pTeachRef, &QPushButton::clicked, this, [this] { emit teachRequested(true); });
    connect(m_pTeachWork, &QPushButton::clicked, this, [this] { emit teachRequested(false); });

    // 20260928 ZJH 模型改过的提醒（指纹对不上时才露）
    m_pStaleRow = new QWidget(this);
    auto* pStaleLayout = rowLayout(m_pStaleRow);
    auto* pStale = wrapLabel(m_pStaleRow);
    pStale->setObjectName(QStringLiteral("cavityStale"));
    pStale->setText(tr("模型改过，穴位是按旧模型示教的——核对一下，或按新模型重新归位"));
    m_pRelocate = new QPushButton(tr("按新模型重新归位"), m_pStaleRow);
    m_pRelocate->setToolTip(tr("在当前工作图上用新模型找全部件，每个穴换成离它最近的件（容差内）；编号不动，附近没找到件的穴留在原处"));
    pStaleLayout->addWidget(pStale, 1);
    pStaleLayout->addWidget(m_pRelocate);
    pLayout->addWidget(m_pStaleRow);
    connect(m_pRelocate, &QPushButton::clicked, this, [this] { emit relocateRequested(); });

    // 20260928 ZJH ② 编号方式
    auto* pOrderRow = new QWidget(this);
    auto* pOrderLayout = rowLayout(pOrderRow);
    pOrderLayout->addWidget(new QLabel(tr("编号"), pOrderRow));
    m_pOrder = new QComboBox(pOrderRow);
    m_pOrder->addItem(orderText(CavityOrder::RowMajor));   // 下标与 CavityOrder 的值一一对应
    m_pOrder->addItem(orderText(CavityOrder::ColMajor));
    m_pCorner = new QComboBox(pOrderRow);
    for (CavityCorner c : {CavityCorner::TopLeft, CavityCorner::TopRight, CavityCorner::BottomLeft, CavityCorner::BottomRight}) m_pCorner->addItem(cornerText(c));
    m_pRenumber = new QPushButton(tr("重新编号"), pOrderRow);
    m_pRenumber->setToolTip(tr("按左边选的方式给现有穴位重新排号（行差小于半个间距的算同一行）。穴位号进 SPC 与记录，产线跑过之后慎改"));
    pOrderLayout->addWidget(m_pOrder);
    pOrderLayout->addWidget(m_pCorner);
    pOrderLayout->addWidget(m_pRenumber);
    pOrderLayout->addStretch(1);
    pLayout->addWidget(pOrderRow);
    connect(m_pRenumber, &QPushButton::clicked, this, &CavityPage::onRenumber);

    // 20260928 ZJH ③ 穴位表：号 / 行 / 列。列宽按比例铺满（不量内容：见记忆「QTableWidget 自动列宽的 O(n²) 卡死」）
    m_pTable = new QTableWidget(0, 3, this);
    m_pTable->setHorizontalHeaderLabels({tr("号"), tr("行"), tr("列")});
    m_pTable->verticalHeader()->setVisible(false);
    m_pTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_pTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_pTable->setSelectionMode(QAbstractItemView::ExtendedSelection);
    pLayout->addWidget(m_pTable, 1);
    connect(m_pTable, &QTableWidget::cellChanged, this, &CavityPage::onCellChanged);
    // 20260928 ZJH 选中一行：手填加穴的两个框带上它的位置（在它旁边加一个时只改一个数）
    connect(m_pTable, &QTableWidget::currentCellChanged, this, [this](int nRow) {
        if (nRow < 0 || nRow >= m_view.vecCavities.size()) return;
        m_pAddRow->setValue(m_view.vecCavities[nRow].dRow);
        m_pAddCol->setValue(m_view.vecCavities[nRow].dCol);
    });

    // 20260928 ZJH 表下：删 / 清空 / 补新件
    auto* pEditRow = new QWidget(this);
    auto* pEditLayout = rowLayout(pEditRow);
    m_pDelete = new QPushButton(tr("删除选中"), pEditRow);
    m_pDelete->setToolTip(tr("删掉表里选中的穴；后面的号往前补"));
    setButtonTone(m_pDelete, ButtonTone::Danger);   // 20261028 ZJH P3-e（审核 V9）：删穴不可轻点——红描边红字（悬停红底白字）
    m_pClear = new QPushButton(tr("清空穴位"), pEditRow);
    m_pClear->setToolTip(tr("回到按找到的个数判（不分穴位）；查找个数不动"));
    setButtonTone(m_pClear, ButtonTone::Danger);   // 20261028 ZJH P3-e（审核 V9）：清空穴位不可轻点——红描边红字（悬停红底白字）
    m_pMerge = new QPushButton(tr("补上这次找到的新件"), pEditRow);
    m_pMerge->setToolTip(tr("在当前工作图上找全部件，不在任何已有穴上的补成新穴，号接在最后（已有的号不动）"));
    pEditLayout->addWidget(m_pDelete);
    pEditLayout->addWidget(m_pClear);
    pEditLayout->addWidget(m_pMerge);
    pEditLayout->addStretch(1);
    pLayout->addWidget(pEditRow);
    connect(m_pDelete, &QPushButton::clicked, this, &CavityPage::onDeleteSelected);
    connect(m_pClear, &QPushButton::clicked, this, &CavityPage::onClear);
    connect(m_pMerge, &QPushButton::clicked, this, [this] { emit mergeRequested(); });

    // 20260928 ZJH 手填加一个穴
    auto* pAddRow = new QWidget(this);
    auto* pAddLayout = rowLayout(pAddRow);
    pAddLayout->addWidget(new QLabel(tr("行"), pAddRow));
    m_pAddRow = coordSpin(pAddRow);
    pAddLayout->addWidget(m_pAddRow);
    pAddLayout->addWidget(new QLabel(tr("列"), pAddRow));
    m_pAddCol = coordSpin(pAddRow);
    pAddLayout->addWidget(m_pAddCol);
    m_pAdd = new QPushButton(tr("加一个穴"), pAddRow);
    m_pAdd->setToolTip(tr("按参考系坐标加一个穴，号接在最后；离已有的穴比容差还近时拒绝（两个穴会抢同一个件）"));
    pAddLayout->addWidget(m_pAdd);
    pAddLayout->addStretch(1);
    pLayout->addWidget(pAddRow);
    connect(m_pAdd, &QPushButton::clicked, this, &CavityPage::onAddByHand);

    // 20260928 ZJH ④ 容差
    auto* pTolRow = new QWidget(this);
    auto* pTolLayout = rowLayout(pTolRow);
    pTolLayout->addWidget(new QLabel(tr("容差"), pTolRow));
    m_pTol = new QDoubleSpinBox(pTolRow);
    m_pTol->setRange(0.0, 100000.0);
    m_pTol->setDecimals(1);
    m_pTol->setSuffix(QStringLiteral(" px"));
    m_pTol->setSpecialValueText(tr("自动"));   // 0 = 自动（相邻穴最小间距的一半）
    m_pTol->setKeyboardTracking(false);                     // 敲字时不逐字写回，回车 / 离开 / 点箭头才写
    m_pTol->setToolTip(tr("件离穴位多远还算在这个穴上（参考系像素）。0 = 自动 = 相邻穴最小间距的一半"));
    pTolLayout->addWidget(m_pTol);
    m_pTolHint = wrapLabel(pTolRow);
    pTolLayout->addWidget(m_pTolHint, 1);
    pLayout->addWidget(pTolRow);
    connect(m_pTol, &QDoubleSpinBox::valueChanged, this, &CavityPage::onTolChanged);

    // 20260928 ZJH ⑤ 核对
    auto* pVerifyRow = new QWidget(this);
    auto* pVerifyLayout = rowLayout(pVerifyRow);
    m_pVerify = wrapLabel(pVerifyRow);
    m_pVerifyBtn = new QPushButton(tr("核对"), pVerifyRow);
    m_pVerifyBtn->setToolTip(tr("在当前工作图上运行到本节点：几个穴有料、几个穴位外"));
    pVerifyLayout->addWidget(m_pVerify, 1);
    pVerifyLayout->addWidget(m_pVerifyBtn);
    pLayout->addWidget(pVerifyRow);
    connect(m_pVerifyBtn, &QPushButton::clicked, this, [this] { emit verifyRequested(); });

    m_pMessage = wrapLabel(this);
    m_pMessage->setObjectName(QStringLiteral("cavityMessage"));
    pLayout->addWidget(m_pMessage);

    // 20260928 ZJH 提醒文字的颜色取主题令牌；换主题时跟着换（与提示行同一做法）
    const auto fnColor = [this, pStale] {
        const ThemeTokens& t = Theme::instance().tokens();
        pStale->setStyleSheet(QStringLiteral("color: %1;").arg(t.colorWarnText.name()));
        m_pTolHint->setStyleSheet(QStringLiteral("color: %1;").arg(t.colorTextDim.name()));
    };
    fnColor();
    connect(&Theme::instance(), &Theme::changed, this, fnColor);

    setView(CavityView{});   // 空视图：表空、过期行藏、核对写「还没核对」
}

CavityOrder CavityPage::order() const { return m_pOrder->currentIndex() == 1 ? CavityOrder::ColMajor : CavityOrder::RowMajor; }

CavityCorner CavityPage::corner() const {
    switch (m_pCorner->currentIndex()) {
    case 1:  return CavityCorner::TopRight;
    case 2:  return CavityCorner::BottomLeft;
    case 3:  return CavityCorner::BottomRight;
    default: return CavityCorner::TopLeft;   // 0 或空
    }
}

void CavityPage::setView(const CavityView& view) {
    // 20260928 ZJH 每轮试跑回来窗口都重喂一份。列表没变就不重摆表格——重摆会冲掉用户的选中与正在改的那一格
    const bool bListChanged = !sameCavities(m_view.vecCavities, view.vecCavities) || m_pTable->rowCount() != view.vecCavities.size();
    m_view = view;   // 记下：删 / 加 / 编号都在它上面算
    if (bListChanged) rebuildTable();
    // 20260928 ZJH 容差值没变就不碰输入框：setValue 即使同值也会重写框里的字，正在敲、还没回车的数会被冲掉
    const double dTolShown = std::max(0.0, view.dTol);
    if (std::abs(m_pTol->value() - dTolShown) > 1e-9) {
        const QSignalBlocker blocker(m_pTol);   // 程序设值不回发 toleranceEdited
        m_pTol->setValue(dTolShown);
    }
    m_pTolHint->setText(cavityToleranceText(view.dTol, halfMinSpacing(view.vecCavities), static_cast<int>(view.vecCavities.size())));
    m_pStaleRow->setVisible(view.bStale);
    if (!view.strVerify.isEmpty()) m_pVerify->setText(view.strVerify);
    else if (view.vecCavities.isEmpty()) m_pVerify->setText(tr("还没示教穴位：本节点按找到的个数判"));
    else m_pVerify->setText(tr("%1 个穴——点「核对」在当前工作图上跑一次").arg(view.vecCavities.size()));
    refreshEnabled();
}

void CavityPage::setBusy(bool bBusy) {
    m_bBusy = bBusy;
    refreshEnabled();
}

void CavityPage::setMessage(const QString& strText, bool bError) {
    m_pMessage->setText(strText);
    m_pMessage->setStyleSheet(bError ? QStringLiteral("color: %1;").arg(Theme::instance().tokens().colorNgText.name()) : QString());
}

void CavityPage::rebuildTable() {
    m_bFilling = true;   // 填表期间的 cellChanged 不是用户改的
    const QSignalBlocker blocker(m_pTable);
    m_pTable->setRowCount(static_cast<int>(m_view.vecCavities.size()));
    for (int i = 0; i < m_view.vecCavities.size(); ++i) {
        auto* pNo = new QTableWidgetItem(QString::number(i + 1));
        pNo->setFlags(pNo->flags() & ~Qt::ItemIsEditable);   // 号 = 数组顺序，不能直接改（要改用「重新编号」）
        m_pTable->setItem(i, kColNo, pNo);
        m_pTable->setItem(i, kColRow, new QTableWidgetItem(QString::number(m_view.vecCavities[i].dRow, 'f', 2)));
        m_pTable->setItem(i, kColCol, new QTableWidgetItem(QString::number(m_view.vecCavities[i].dCol, 'f', 2)));
    }
    m_bFilling = false;
}

void CavityPage::onCellChanged(int nRow, int nCol) {
    if (m_bFilling || nRow < 0 || nRow >= m_view.vecCavities.size()) return;   // 程序填表 / 越界：不是用户改的
    if (nCol != kColRow && nCol != kColCol) return;
    const QTableWidgetItem* pItem = m_pTable->item(nRow, nCol);
    bool bOk = false;
    const double dValue = pItem ? pItem->text().trimmed().toDouble(&bOk) : 0.0;
    if (!bOk || !std::isfinite(dValue)) {
        setMessage(tr("「%1」不是数——%2 号穴没改").arg(pItem ? pItem->text() : QString()).arg(nRow + 1), true);
        rebuildTable();   // 退回原值
        return;
    }
    QVector<CavityPt> vec = m_view.vecCavities;
    CavityPt& pt = vec[nRow];
    if (nCol == kColRow) pt.dRow = dValue;
    else pt.dCol = dValue;
    emit cavitiesEdited(vec, tr("改了 %1 号穴的位置").arg(nRow + 1));
}

void CavityPage::onDeleteSelected() {
    QVector<int> vecRows;   // 选中的行（去重、越界由 removeCavities 管）
    for (const QModelIndex& idx : m_pTable->selectionModel()->selectedRows()) vecRows << idx.row();
    QStringList lstNo;
    const QVector<CavityPt> vec = removeCavities(m_view.vecCavities, vecRows, &lstNo);
    if (lstNo.isEmpty()) {
        setMessage(tr("先在表里选中要删的穴"), true);
        return;
    }
    emit cavitiesEdited(vec, tr("删了 %1 号穴（后面的号往前补）").arg(lstNo.join(tr("、"))));
}

void CavityPage::onClear() {
    if (m_view.vecCavities.isEmpty()) return;
    // 20260928 ZJH 标准按钮：Esc / × 算「否」（没有自定义按钮，不落逃逸键陷阱）
    const auto btn = QMessageBox::question(this, tr("清空穴位"),
                                           tr("清空 %1 个穴位后，本节点回到按找到的个数判（不分穴位、不判空穴）。确定？").arg(m_view.vecCavities.size()));
    if (btn != QMessageBox::Yes) return;
    emit cavitiesEdited({}, tr("清空了穴位：回到按找到的个数判"));
}

void CavityPage::onAddByHand() {
    const CavityPt pt{m_pAddRow->value(), m_pAddCol->value()};
    QVector<CavityPt> vec = m_view.vecCavities;
    // 20260928 ZJH 拒重合的距离与算子归位同口径（容差钳到半间距）；一个穴都定不出间距时只拒完全重合
    const double dGap = std::max(cavityGap(vec, {}, m_view.dTol), 1.0);
    if (!addCavity(&vec, pt, dGap)) {
        setMessage(tr("(%1, %2) 离已有的穴不到 %3 px——两个穴会抢同一个件，没加")
                       .arg(pt.dRow, 0, 'f', 1).arg(pt.dCol, 0, 'f', 1).arg(dGap, 0, 'f', 1), true);
        return;
    }
    emit cavitiesEdited(vec, tr("加了 %1 号穴").arg(vec.size()));
}

void CavityPage::onRenumber() {
    if (m_view.vecCavities.size() < 2) return;   // 零或一个穴：无号可排
    const QVector<CavityPt> vec = numberCavities(m_view.vecCavities, order(), corner(), halfMinSpacing(m_view.vecCavities));
    emit cavitiesEdited(vec, tr("按「%1 · %2」重新编号").arg(orderText(order()), cornerText(corner())));
}

void CavityPage::onTolChanged(double dValue) {
    if (std::abs(dValue - m_view.dTol) < 1e-9) return;   // 没变（程序设值已被 blocker 挡住，这里防回车重复提交）
    emit toleranceEdited(dValue);
}

void CavityPage::refreshEnabled() {
    const bool bHas = !m_view.vecCavities.isEmpty();
    m_pTeachRef->setEnabled(!m_bBusy && m_view.bHasRefImage);
    m_pTeachRef->setToolTip(teachRefTip(m_view.bHasRefImage));
    m_pTeachWork->setEnabled(!m_bBusy);
    m_pRelocate->setEnabled(!m_bBusy && bHas);
    m_pRenumber->setEnabled(!m_bBusy && m_view.vecCavities.size() >= 2);
    m_pTable->setEnabled(!m_bBusy);
    m_pDelete->setEnabled(!m_bBusy && bHas);
    m_pClear->setEnabled(!m_bBusy && bHas);
    m_pMerge->setEnabled(!m_bBusy && bHas);   // 没有穴时「补」就是示教：用上面两颗
    m_pAdd->setEnabled(!m_bBusy);
    m_pTol->setEnabled(!m_bBusy);
    m_pVerifyBtn->setEnabled(!m_bBusy && bHas);
}

}   // namespace quartz::ui
