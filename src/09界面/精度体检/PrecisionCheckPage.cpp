#include "PrecisionCheckPage.h"
#include "ThemedStyle.h"   // 20261028 ZJH P3-e（审核 V18）：烘进行内样式表的令牌色登记成跟主题（切主题重设）

#include "DotIcon.h"       // 20261012 ZJH 状态圆点（选中行也不被换色）
#include "ElidedChip.h"    // 20261012 ZJH 会让路的状态行
#include "Theme.h"         // 20261012 ZJH 主题色
#include "UiMetrics.h"   // 20261028 ZJH P3-a / i（审核 V1 V10）：字号角色、刻度令牌

#include <QComboBox>
#include <QCoreApplication>
#include <QJsonDocument>
#include <QSignalBlocker>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <cmath>

namespace quartz::ui {

using vision::precision::PrecisionResult;
using vision::precision::PrecisionStatus;
using vision::precision::PrecisionStep;
using vision::precision::PrecisionThresholds;

namespace {

constexpr int kRoleStep = Qt::UserRole;            // 20261012 ZJH 清单项：步号
constexpr int kRoleApplicable = Qt::UserRole + 1;  // 20261012 ZJH 清单项：适不适用（用例读）
constexpr int kColName = 0, kColLayer = 1, kColStatus = 2, kColValue = 3, kColLimit = 4;   // 20261012 ZJH 清单的列

// 20261012 ZJH 测值的写法：NaN 写「—」
QString valueText(double dValue, const QString& strUnit) {
    if (!std::isfinite(dValue)) return QStringLiteral("—");   // i18n: skip（占位符）
    return QStringLiteral("%1 %2").arg(QString::number(dValue, 'g', 4), strUnit).trimmed();   // 20261012 ZJH 返回「值 单位」
}

// 20261012 ZJH 这一步的阈值写法（清单「阈值」列与右栏共用）
QString limitTextOf(PrecisionStep eStep, const PrecisionThresholds& t) {
    switch (eStep) {
    case PrecisionStep::Ods:
        return QCoreApplication::translate("PrecisionCheckPage", "峰值变化 ≤ %1%，灰度衰减 ≤ %2 DN").arg(t.dOdsPeakChangePct).arg(t.dOdsGrayDropDn);
    case PrecisionStep::StaticRepeat: return QStringLiteral("3σ ≤ %1 px").arg(t.dRepeat3SigmaPx);   // i18n: skip（符号 + 数）
    case PrecisionStep::FeatureFit: return QStringLiteral("RMS ≤ %1 px").arg(t.dFitRmsPx);         // i18n: skip（符号 + 数）
    case PrecisionStep::MotionSettle: return QStringLiteral("≤ %1 µm").arg(t.dSettleJumpUm);        // i18n: skip（符号 + 数）
    case PrecisionStep::Intrinsics: return QStringLiteral("RMS ≤ %1 px").arg(t.dReprojRmsPx);       // i18n: skip（符号 + 数）
    case PrecisionStep::HandEye: return QStringLiteral("≤ %1 µm").arg(t.dHandEyeUm);                // i18n: skip（符号 + 数）
    case PrecisionStep::RotationCenter: return QStringLiteral("≤ %1 µm").arg(t.dEccentricityUm);    // i18n: skip（符号 + 数）
    case PrecisionStep::StepLinearity:
        return QCoreApplication::translate("PrecisionCheckPage", "线性 ≤ %1%，死区 ≤ %2 µm").arg(t.dLinearityPct).arg(t.dDeadZoneUm);
    case PrecisionStep::Placement: return QStringLiteral("≤ %1 µm").arg(t.dPlacementJumpUm);        // i18n: skip（符号 + 数）
    }
    return QString();
}

// 20261012 ZJH 状态圆点的颜色：通过绿、超差红、没测成 / 待录入琥珀、没测 / 不适用灰
QColor statusColor(PrecisionStatus e) {
    const ThemeTokens& t = Theme::instance().tokens();
    switch (e) {
    case PrecisionStatus::Pass: return t.colorOkText;
    case PrecisionStatus::Fail: return t.colorNgText;
    case PrecisionStatus::Error:
    case PrecisionStatus::Manual: return t.colorWarnText;
    case PrecisionStatus::NotRun:
    case PrecisionStatus::NotApplicable: break;
    }
    return t.colorTextDim;   // 20261012 ZJH 返回灰
}

// 20261012 ZJH 一行说明（自动折行，不撑宽右栏）
QLabel* wrapLabel(const QString& strText, QWidget* pParent) {
    QLabel* p = new QLabel(strText, pParent);
    p->setWordWrap(true);
    p->setTextInteractionFlags(Qt::TextSelectableByMouse);   // 20261012 ZJH 现场能复制原因
    return p;   // 20261012 ZJH 返回标签
}

}   // 20261012 ZJH namespace

PrecisionCheckPage::PrecisionCheckPage(PrecisionPageController* pCtl, QWidget* pParent) : QWidget(pParent), m_pCtl(pCtl) {
    buildUi();
    if (m_pCtl) {
        connect(m_pCtl, &PrecisionPageController::changed, this, &PrecisionCheckPage::scheduleRefresh);
        connect(m_pCtl, &PrecisionPageController::busyChanged, this, &PrecisionCheckPage::scheduleRefresh);
        connect(m_pCtl, &PrecisionPageController::message, this, [this](const QString& strText, int nLevel) {
            m_pStatus->setChipText(strText);       // 20261012 ZJH 状态行
            emit pageMessage(strText, nLevel);     // 20261012 ZJH 宿主转到底栏
        });
    }
    scheduleRefresh();
}

PrecisionCheckPage::~PrecisionCheckPage() = default;

void PrecisionCheckPage::buildUi() {
    auto* pRoot = new QVBoxLayout(this);
    pRoot->setContentsMargins(uniformMargins(uiTokens().nSpace2));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(8, 8, 8, 8)
    // ---- 顶：工位、对象、按钮、状态行 ----
    auto* pTop = new QHBoxLayout;
    pTop->addWidget(new QLabel(tr("工位"), this));
    m_pStation = new QComboBox(this);
    // 20261012 ZJH 下拉按最短内容定宽：工位名是现场起的，长名字不能把整页撑宽（窗口 ≤ 1600）
    m_pStation->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_pStation->setMinimumContentsLength(10);
    pTop->addWidget(m_pStation);
    pTop->addWidget(new QLabel(tr("对象"), this));
    m_pTarget = new QComboBox(this);
    m_pTarget->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_pTarget->setMinimumContentsLength(12);
    pTop->addWidget(m_pTarget);
    m_pStatus = new ElidedChip(this);   // 20261012 ZJH 运行时文字：会让路，不撑宽
    pTop->addWidget(m_pStatus, 1);
    m_pBtnPure = new QPushButton(tr("一键测纯视觉项"), this);
    m_pBtnPure->setToolTip(tr("当前工位全部对象的第 1、2、3、5 步（适用的）：不走位；装配工位每个位置拍照时借它几秒（这期间 PLC 动作回忙）"));
    m_pBtnAbort = new QPushButton(tr("中止"), this);
    m_pBtnAbort->setToolTip(tr("当前这一拍做完就停；走位步照样回起始轴位、还装配工位"));
    m_pBtnExport = new QPushButton(tr("导出报告"), this);
    m_pBtnExport->setToolTip(tr("写 Markdown 与 CSV 两份到报告目录（缺省 <根目录>/reports/precision/）"));
    pTop->addWidget(m_pBtnPure);
    pTop->addWidget(m_pBtnAbort);
    pTop->addWidget(m_pBtnExport);
    pRoot->addLayout(pTop);
    // ---- 左清单 + 右详情 ----
    auto* pBody = new QHBoxLayout;
    m_pTree = new QTreeWidget(this);
    m_pTree->setColumnCount(5);
    m_pTree->setHeaderLabels({tr("步"), tr("层"), tr("状态"), tr("测值"), tr("阈值")});
    m_pTree->setRootIsDecorated(false);
    m_pTree->setUniformRowHeights(true);
    m_pTree->setSelectionMode(QAbstractItemView::SingleSelection);
    m_pTree->header()->setSectionResizeMode(QHeaderView::Interactive);   // 20261012 ZJH 不用自动列宽（逐项重摆慢）；填完量一次
    m_pTree->setMinimumWidth(420);
    for (PrecisionStep e : vision::precision::allPrecisionSteps()) {   // 20261012 ZJH 九行建一次，之后原地刷
        auto* pItem = new QTreeWidgetItem(m_pTree);
        pItem->setData(kColName, kRoleStep, static_cast<int>(e));
    }
    m_pSideScroll = new QScrollArea(this);
    m_pSideScroll->setWidgetResizable(true);
    m_pSideScroll->setFrameShape(QFrame::NoFrame);
    pBody->addWidget(m_pTree, 5);
    pBody->addWidget(m_pSideScroll, 6);
    pRoot->addLayout(pBody, 1);

    connect(m_pStation, &QComboBox::currentIndexChanged, this, [this](int) {
        if (m_bSyncing || !m_pCtl) return;
        m_pCtl->selectStation(m_pStation->currentData().toString());
    });
    connect(m_pTarget, &QComboBox::currentIndexChanged, this, [this](int nIndex) {
        if (m_bSyncing || !m_pCtl) return;
        m_pCtl->selectTarget(nIndex);
    });
    connect(m_pTree, &QTreeWidget::currentItemChanged, this, [this]() { scheduleRefresh(); });
    connect(m_pBtnPure, &QPushButton::clicked, this, [this]() {
        if (!m_pCtl) return;
        QString strErr;
        if (!m_pCtl->runPureVision(&strErr)) {
            m_pStatus->setChipText(strErr);
            emit pageMessage(strErr, 1);
        }
    });
    connect(m_pBtnAbort, &QPushButton::clicked, this, [this]() { if (m_pCtl) m_pCtl->abort(); });
    connect(m_pBtnExport, &QPushButton::clicked, this, &PrecisionCheckPage::onExportClicked);
}

void PrecisionCheckPage::activate() {
    if (!m_pCtl) return;
    m_pCtl->refreshStations();   // 20261012 ZJH 现取工位（方案可能换过）
    if (!m_pTree->currentItem() && m_pTree->topLevelItemCount() > 0) m_pTree->setCurrentItem(m_pTree->topLevelItem(0));
    scheduleRefresh();
}

bool PrecisionCheckPage::focusStation(const QString& strStation) {
    if (!m_pCtl) return false;
    m_pCtl->refreshStations();
    const bool bOk = m_pCtl->selectStation(strStation);
    scheduleRefresh();
    return bOk;   // 20261012 ZJH 返回选中没有
}

void PrecisionCheckPage::scheduleRefresh() {
    if (m_bRefreshQueued) return;   // 20261012 ZJH 已排上：合并
    m_bRefreshQueued = true;
    // 20261012 ZJH 推到下一轮：changed 可能从右栏某个控件自己的信号里发出来，当场重建会把它删掉
    QTimer::singleShot(0, this, [this]() {
        m_bRefreshQueued = false;
        syncTop();
        syncTree();
        rebuildSide();
    });
}

void PrecisionCheckPage::syncTop() {
    if (!m_pCtl) return;
    m_bSyncing = true;
    // 20261012 ZJH 工位下拉：清单变了才重填
    QStringList lstNames;
    for (const PrecisionStationEntry& e : m_pCtl->stations()) lstNames << e.strName;
    QStringList lstShown;
    for (int i = 0; i < m_pStation->count(); ++i) lstShown << m_pStation->itemData(i).toString();
    if (lstNames != lstShown) {
        m_pStation->clear();
        for (const PrecisionStationEntry& e : m_pCtl->stations()) {
            const QString strKind = e.eKind == vision::precision::PrecisionStationKind::Assembly ? tr("装配") : tr("检测");
            m_pStation->addItem(tr("%1（%2）").arg(e.strName, strKind), e.strName);
        }
    }
    m_pStation->setCurrentIndex(m_pStation->findData(m_pCtl->currentStation()));
    // 20261012 ZJH 对象下拉
    QStringList lstTargets;
    if (const PrecisionStationEntry* pEntry = m_pCtl->currentEntry()) {
        for (const PrecisionTarget& t : pEntry->vecTargets) lstTargets << t.strLabel;
    }
    QStringList lstTargetsShown;
    for (int i = 0; i < m_pTarget->count(); ++i) lstTargetsShown << m_pTarget->itemText(i);
    if (lstTargets != lstTargetsShown) {
        m_pTarget->clear();
        m_pTarget->addItems(lstTargets);
    }
    m_pTarget->setCurrentIndex(m_pCtl->currentTargetIndex());
    // 20261012 ZJH 按钮：跑的时候只留「中止」
    const bool bBusy = m_pCtl->busy();
    const bool bHave = m_pCtl->currentTarget() != nullptr;
    m_pBtnPure->setEnabled(!bBusy && bHave);
    m_pBtnExport->setEnabled(!bBusy && bHave);
    m_pBtnAbort->setEnabled(bBusy);
    m_pStation->setEnabled(!bBusy);
    m_pTarget->setEnabled(!bBusy);
    m_bSyncing = false;
}

void PrecisionCheckPage::syncTree() {
    if (!m_pCtl) return;
    const ThemeTokens& tk = Theme::instance().tokens();
    for (int i = 0; i < m_pTree->topLevelItemCount(); ++i) {   // 20261012 ZJH 九行原地刷
        QTreeWidgetItem* pItem = m_pTree->topLevelItem(i);
        const PrecisionStep e = static_cast<PrecisionStep>(pItem->data(kColName, kRoleStep).toInt());
        const vision::precision::PrecisionStepInfo info = vision::precision::precisionStepInfo(e);
        QString strWhy;
        const bool bApplicable = m_pCtl->applicable(e, &strWhy);
        const PrecisionResult* pR = m_pCtl->resultOf(e);
        pItem->setText(kColName, QStringLiteral("%1 %2").arg(static_cast<int>(e)).arg(info.strName));
        pItem->setText(kColLayer, vision::precision::precisionLayerName(info.eLayer));
        PrecisionStatus eShown = PrecisionStatus::NotRun;   // 20261012 ZJH 显示的状态：有结果按结果，没结果看适用不适用
        if (pR) eShown = pR->eStatus;
        else if (!bApplicable) eShown = PrecisionStatus::NotApplicable;
        else if (info.bManual) eShown = PrecisionStatus::Manual;
        pItem->setText(kColStatus, vision::precision::precisionStatusText(eShown));
        pItem->setText(kColValue, pR ? valueText(pR->dValue, pR->strUnit) : QString());
        pItem->setText(kColLimit, limitTextOf(e, m_pCtl->thresholds()));
        pItem->setIcon(kColName, dotIcon(statusColor(eShown), devicePixelRatioF()));
        pItem->setData(kColName, kRoleApplicable, bApplicable);
        // 20261012 ZJH 不适用的灰着，提示里写原因；适用的提示写测法
        const QColor col = bApplicable ? tk.colorText : tk.colorTextDim;
        for (int c = 0; c < m_pTree->columnCount(); ++c) {
            pItem->setForeground(c, col);
            pItem->setToolTip(c, bApplicable ? info.strMethod : strWhy);
        }
    }
    if (!m_pTree->currentItem() && m_pTree->topLevelItemCount() > 0) m_pTree->setCurrentItem(m_pTree->topLevelItem(0));
    for (int c = 0; c < m_pTree->columnCount(); ++c) m_pTree->resizeColumnToContents(c);   // 20261012 ZJH 填完量一次
}

PrecisionStep PrecisionCheckPage::selectedStep() const {
    const QTreeWidgetItem* pItem = m_pTree->currentItem();
    return pItem ? static_cast<PrecisionStep>(pItem->data(kColName, kRoleStep).toInt()) : PrecisionStep::Ods;   // 20261012 ZJH 返回选中步（没选 = 第 1 步）
}

void PrecisionCheckPage::selectStep(PrecisionStep eStep) {
    for (int i = 0; i < m_pTree->topLevelItemCount(); ++i) {
        QTreeWidgetItem* pItem = m_pTree->topLevelItem(i);
        if (pItem->data(kColName, kRoleStep).toInt() == static_cast<int>(eStep)) {
            m_pTree->setCurrentItem(pItem);
            break;
        }
    }
    scheduleRefresh();
}

void PrecisionCheckPage::rebuildSide() {
    if (!m_pCtl) return;
    const PrecisionStep e = selectedStep();
    const vision::precision::PrecisionStepInfo info = vision::precision::precisionStepInfo(e);
    QString strWhy;
    const bool bApplicable = m_pCtl->applicable(e, &strWhy);
    const PrecisionResult* pR = m_pCtl->resultOf(e);
    const bool bBusy = m_pCtl->busy();
    const PrecisionTarget* pT = m_pCtl->currentTarget();
    const bool bAssembly = pT && pT->isAssembly();
    // 20261012 ZJH 签名：步、工位、对象、适用性、忙闲、金样有无、结果——都不变就不重建（正在敲的编辑器不被换掉）。
    // 20261012 ZJH 评审 B-M8：阈值与参数不进签名——它们是右栏自己的编辑器改的，改一下就整栏重建会把 Tab 到下一个框的焦点换掉；
    // 换工位时它们随工位重读，工位本身在签名里。结果那一行里的阈值原地刷（refreshResultLine）
    QString strSig = QStringLiteral("%1|%2|%3|%4|%5|%6")
                         .arg(static_cast<int>(e))
                         .arg(m_pCtl->currentStation())
                         .arg(m_pCtl->currentTargetIndex())
                         .arg(bApplicable ? 1 : 0)
                         .arg(bBusy ? 1 : 0)
                         .arg(e == PrecisionStep::Ods && m_pCtl->hasGolden() ? 1 : 0);
    if (pR) strSig += QStringLiteral("|%1|%2|%3").arg(static_cast<int>(pR->eStatus)).arg(pR->dValue).arg(pR->tsWhen.toMSecsSinceEpoch());
    if (strSig == m_strSideSig && m_pSide) {   // 20261012 ZJH 没变：不重建，只原地刷结果那一行
        refreshResultLine();
        return;
    }
    m_strSideSig = strSig;
    m_pResultLine = nullptr;   // 20261012 ZJH 旧右栏要换掉：先不指着它
    // 20261012 ZJH 评审 B-M7：第 9 步的草稿只属于当时那个对象——换了对象就清掉
    const QString strOwner = QStringLiteral("%1|%2").arg(m_pCtl->currentStation()).arg(m_pCtl->currentTargetIndex());
    if (strOwner != m_strDraftOwner) {
        m_strDraftOwner = strOwner;
        m_bJumpDraft = false;
        m_dJumpDraft = 0.0;
        m_strNoteDraft.clear();
    }

    auto* pSide = new QWidget;
    auto* pLay = new QVBoxLayout(pSide);
    pLay->setContentsMargins(hvMargins(uiTokens().nSpace1, 0));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(4, 0, 4, 0)
    // ---- 标题与说明 ----
    auto* pTitle = new QLabel(QStringLiteral("%1 %2").arg(static_cast<int>(e)).arg(info.strName), pSide);
    applyFontRole(pTitle, FontRole::Subtitle);   // 20261028 ZJH P3-a（审核 V1）：原来加粗 ×1.2，改报角色「小标题」（11 pt 粗）
    pLay->addWidget(pTitle);
    pLay->addWidget(wrapLabel(tr("层：%1").arg(vision::precision::precisionLayerName(info.eLayer)), pSide));
    pLay->addWidget(wrapLabel(tr("测法：%1").arg(info.strMethod), pSide));
    pLay->addWidget(wrapLabel(tr("超差常见原因：%1").arg(info.strCauses), pSide));
    if (const PrecisionStationEntry* pEntry = m_pCtl->currentEntry(); pEntry && !pEntry->strNote.isEmpty()) {   // 20261012 ZJH 工位级提醒（IO 触发要停线）
        QLabel* pNote = wrapLabel(pEntry->strNote, pSide);
        bindThemedColor(pNote, &ThemeTokens::colorWarnText);   // 20261028 ZJH P3-e：登记成跟主题的行内样式（审核 V18）
        pLay->addWidget(pNote);
    }
    if (!bApplicable) {
        QLabel* pNa = wrapLabel(tr("不适用：%1").arg(strWhy), pSide);
        bindThemedColor(pNa, &ThemeTokens::colorWarnText);   // 20261028 ZJH P3-e：登记成跟主题的行内样式（审核 V18）
        pLay->addWidget(pNa);
    }
    // ---- 参数（改了就存）----
    const PrecisionParams p = m_pCtl->params();
    auto* pForm = new QFormLayout;
    auto fnSaveParams = [this](const std::function<void(PrecisionParams&)>& fnEdit) {
        if (!m_pCtl) return;
        PrecisionParams pNew = m_pCtl->params();
        fnEdit(pNew);
        QString strErr;
        if (!m_pCtl->setParams(pNew, &strErr)) { m_pStatus->setChipText(strErr); emit pageMessage(strErr, 1); }
    };
    auto fnIntBox = [&](const QString& strLabel, int nMin, int nMax, int nValue, std::function<void(PrecisionParams&, int)> fnSet) {
        auto* pBox = new QSpinBox(pSide);
        pBox->setRange(nMin, nMax);
        pBox->setValue(nValue);
        connect(pBox, &QSpinBox::editingFinished, this, [pBox, fnSaveParams, fnSet]() {
            const int n = pBox->value();
            fnSaveParams([&](PrecisionParams& q) { fnSet(q, n); });
        });
        pForm->addRow(strLabel, pBox);
        return pBox;   // 20261012 ZJH Q9b-T5 交回框（要起对象名的自己起）
    };
    auto fnDblBox = [&](const QString& strLabel, double dMin, double dMax, int nDecimals, double dValue, std::function<void(PrecisionParams&, double)> fnSet) {
        auto* pBox = new QDoubleSpinBox(pSide);
        pBox->setRange(dMin, dMax);
        pBox->setDecimals(nDecimals);
        pBox->setValue(dValue);
        connect(pBox, &QDoubleSpinBox::editingFinished, this, [pBox, fnSaveParams, fnSet]() {
            const double d = pBox->value();
            fnSaveParams([&](PrecisionParams& q) { fnSet(q, d); });
        });
        pForm->addRow(strLabel, pBox);
        return pBox;   // 20261012 ZJH Q9b-T5 交回框
    };
    auto fnTextBox = [&](const QString& strLabel, const QString& strValue, const QString& strHint, std::function<void(PrecisionParams&, const QString&)> fnSet) {
        auto* pEdit = new QLineEdit(strValue, pSide);
        pEdit->setPlaceholderText(strHint);
        connect(pEdit, &QLineEdit::editingFinished, this, [pEdit, fnSaveParams, fnSet]() {
            const QString s = pEdit->text().trimmed();
            fnSaveParams([&](PrecisionParams& q) { fnSet(q, s); });
        });
        pForm->addRow(strLabel, pEdit);
    };
    switch (e) {
    case PrecisionStep::StaticRepeat:
        fnIntBox(tr("次数"), 3, 1000, p.nRepeat, [](PrecisionParams& q, int n) { q.nRepeat = n; });
        if (!bAssembly) {   // 20261012 ZJH 检测工位：选特征节点与字段（装配按位置的 Mark）
            fnTextBox(tr("特征节点"), p.strFeatureNode, tr("出 x / y 的节点名"), [](PrecisionParams& q, const QString& s) { q.strFeatureNode = s; });
            fnTextBox(tr("x 字段"), p.strFieldX, QStringLiteral("x"), [](PrecisionParams& q, const QString& s) { q.strFieldX = s.isEmpty() ? QStringLiteral("x") : s; });
            fnTextBox(tr("y 字段"), p.strFieldY, QStringLiteral("y"), [](PrecisionParams& q, const QString& s) { q.strFieldY = s.isEmpty() ? QStringLiteral("y") : s; });
        }
        break;
    case PrecisionStep::MotionSettle:
        fnDblBox(tr("先走开（mm）"), 0.05, 10.0, 2, p.dSettleAwayMm, [](PrecisionParams& q, double d) { q.dSettleAwayMm = d; });
        fnIntBox(tr("停稳等待（ms）"), 0, 5000, p.nSettleMs, [](PrecisionParams& q, int n) { q.nSettleMs = n; });
        break;
    case PrecisionStep::Intrinsics:
        fnTextBox(tr("板描述文件"), p.strPlateDescr, tr("空 = 按标定记下的文件名去 HALCON 自带目录找"),
                  [](PrecisionParams& q, const QString& s) { q.strPlateDescr = s; });
        break;
    case PrecisionStep::RotationCenter:
        fnDblBox(tr("转角（度）"), 0.1, 10.0, 1, p.dTurnDeg, [](PrecisionParams& q, double d) { q.dTurnDeg = d; });
        fnIntBox(tr("每个角度拍几张"), 1, 20, p.nShotsPerAngle, [](PrecisionParams& q, int n) { q.nShotsPerAngle = n; });
        break;
    case PrecisionStep::StepLinearity:
        fnDblBox(tr("步长（µm）"), 1.0, 1000.0, 1, p.dStepUm, [](PrecisionParams& q, double d) { q.dStepUm = d; });
        fnIntBox(tr("去几步（回同样几步）"), 2, 50, p.nSteps, [](PrecisionParams& q, int n) { q.nSteps = n; });
        break;
    case PrecisionStep::HandEye:
        // 20261012 ZJH Q9b-T5 装配位置能走位时九宫格反向验证：步长 0 = 自动（视野短边 1/4，按 Mark 离图边的余量收小，再按标定走位步长 × 3 封顶）；
        // 检测工位读残差，没有参数
        // 20261013 ZJH Q9b 评审 B-M5：只有真走位（装配、Mark 随平台……）才给这两个参数；目标位置、检测工位读残差，给了也用不上
        if (m_pCtl->handEyeWalks()) {
            QDoubleSpinBox* pStep = fnDblBox(tr("走位步长（mm，0 = 自动）"), 0.0, 50.0, 3, p.dHandEyeStepMm,
                                             [](PrecisionParams& q, double d) { q.dHandEyeStepMm = d; });
            pStep->setObjectName(QStringLiteral("handEyeStep"));
            pStep->setSpecialValueText(tr("自动"));   // 20261013 ZJH 0 显示成「自动」
            fnIntBox(tr("每点拍几张"), 1, 20, p.nHandEyeShots, [](PrecisionParams& q, int n) { q.nHandEyeShots = n; })
                ->setObjectName(QStringLiteral("handEyeShots"));
        }
        break;
    case PrecisionStep::Ods:
    case PrecisionStep::FeatureFit:
    case PrecisionStep::Placement: break;   // 20261012 ZJH 没有参数
    }
    // ---- 阈值（改了就存）----
    const PrecisionThresholds thr = m_pCtl->thresholds();
    auto fnThrBox = [&](const QString& strLabel, double dValue, int nDecimals, std::function<void(PrecisionThresholds&, double)> fnSet) {
        auto* pBox = new QDoubleSpinBox(pSide);
        // 20261012 ZJH 评审 B-M6：先定小数位再定范围——反过来 Qt 会把下限 0.001 舍成 0.00，阈值就能调成 0（本次会话全部判超差）；
        // 下限取这个小数位上能表示的最小正数
        pBox->setDecimals(nDecimals);
        pBox->setRange(std::pow(10.0, -nDecimals), 1000.0);
        pBox->setValue(dValue);
        pBox->setObjectName(QStringLiteral("thresholdBox"));   // 20261012 ZJH 用例按名字找
        connect(pBox, &QDoubleSpinBox::editingFinished, this, [this, pBox, fnSet]() {
            if (!m_pCtl) return;
            PrecisionThresholds tNew = m_pCtl->thresholds();
            fnSet(tNew, pBox->value());
            QString strErr;
            if (!m_pCtl->setThresholds(tNew, &strErr)) { m_pStatus->setChipText(strErr); emit pageMessage(strErr, 1); }
        });
        pForm->addRow(strLabel, pBox);
    };
    switch (e) {
    case PrecisionStep::Ods:
        fnThrBox(tr("阈值：峰值变化（%）"), thr.dOdsPeakChangePct, 2, [](PrecisionThresholds& t, double d) { t.dOdsPeakChangePct = d; });
        fnThrBox(tr("阈值：灰度衰减（DN）"), thr.dOdsGrayDropDn, 2, [](PrecisionThresholds& t, double d) { t.dOdsGrayDropDn = d; });
        break;
    case PrecisionStep::StaticRepeat:
        fnThrBox(tr("阈值：3σ（px）"), thr.dRepeat3SigmaPx, 3, [](PrecisionThresholds& t, double d) { t.dRepeat3SigmaPx = d; });
        break;
    case PrecisionStep::FeatureFit:
        fnThrBox(tr("阈值：RMS（px）"), thr.dFitRmsPx, 3, [](PrecisionThresholds& t, double d) { t.dFitRmsPx = d; });
        break;
    case PrecisionStep::MotionSettle:
        fnThrBox(tr("阈值：跳变（µm）"), thr.dSettleJumpUm, 2, [](PrecisionThresholds& t, double d) { t.dSettleJumpUm = d; });
        break;
    case PrecisionStep::Intrinsics:
        fnThrBox(tr("阈值：重投影 RMS（px）"), thr.dReprojRmsPx, 3, [](PrecisionThresholds& t, double d) { t.dReprojRmsPx = d; });
        break;
    case PrecisionStep::HandEye:
        // 20261013 ZJH Q9b 评审 B-M5：走位时比的是最大偏差，不是拟合残差（阈值同一个数）
        fnThrBox(m_pCtl->handEyeWalks() ? tr("阈值：最大偏差（µm）") : tr("阈值：残差（µm）"), thr.dHandEyeUm, 2,
                 [](PrecisionThresholds& t, double d) { t.dHandEyeUm = d; });
        break;
    case PrecisionStep::RotationCenter:
        fnThrBox(tr("阈值：偏心（µm）"), thr.dEccentricityUm, 2, [](PrecisionThresholds& t, double d) { t.dEccentricityUm = d; });
        break;
    case PrecisionStep::StepLinearity:
        fnThrBox(tr("阈值：线性误差（%）"), thr.dLinearityPct, 2, [](PrecisionThresholds& t, double d) { t.dLinearityPct = d; });
        fnThrBox(tr("阈值：死区（µm）"), thr.dDeadZoneUm, 2, [](PrecisionThresholds& t, double d) { t.dDeadZoneUm = d; });
        break;
    case PrecisionStep::Placement:
        fnThrBox(tr("阈值：跳变（µm）"), thr.dPlacementJumpUm, 2, [](PrecisionThresholds& t, double d) { t.dPlacementJumpUm = d; });
        break;
    }
    pLay->addLayout(pForm);
    // ---- 动作 ----
    auto* pActs = new QHBoxLayout;
    m_pBtnRun = nullptr;
    m_pBtnGolden = nullptr;
    if (!info.bManual) {
        m_pBtnRun = new QPushButton(tr("测这一步"), pSide);
        m_pBtnRun->setEnabled(bApplicable && !bBusy && pT);
        connect(m_pBtnRun, &QPushButton::clicked, this, [this, e]() {
            if (!m_pCtl) return;
            QString strErr;
            if (!m_pCtl->runStep(e, &strErr)) { m_pStatus->setChipText(strErr); emit pageMessage(strErr, 1); }
        });
        pActs->addWidget(m_pBtnRun);
    }
    if (e == PrecisionStep::Ods) {   // 20261012 ZJH 第 1 步：设为金样（ROI 缺省整幅，裁定 Q6-R5）
        m_pBtnGolden = new QPushButton(tr("设为金样（取当前一帧）"), pSide);
        m_pBtnGolden->setEnabled(!bBusy && pT && bApplicable);
        connect(m_pBtnGolden, &QPushButton::clicked, this, [this]() {
            if (!m_pCtl) return;
            QString strErr;
            if (!m_pCtl->setGolden(vision::precision::GoldenRoi(), &strErr)) { m_pStatus->setChipText(strErr); emit pageMessage(strErr, 1); }
        });
        pActs->addWidget(m_pBtnGolden);
        pLay->addWidget(wrapLabel(m_pCtl->hasGolden() ? tr("这个对象有金样。") : tr("这个对象还没有金样：先在状态正常时「设为金样」。"), pSide));
    }
    pActs->addStretch(1);
    pLay->addLayout(pActs);
    if (info.bManual && bApplicable) {   // 20261012 ZJH 第 9 步：手工录入
        auto* pManual = new QHBoxLayout;
        auto* pJump = new QDoubleSpinBox(pSide);
        pJump->setRange(-1000.0, 1000.0);
        pJump->setDecimals(2);
        pJump->setSuffix(QStringLiteral(" µm"));   // i18n: skip（单位）
        pJump->setObjectName(QStringLiteral("manualJump"));   // 20261012 ZJH 用例按名字找
        auto* pNote = new QLineEdit(pSide);
        pNote->setPlaceholderText(tr("备注（怎么测的：高速相机 / 千分表……）"));
        pNote->setObjectName(QStringLiteral("manualNote"));
        auto* pBtnEnter = new QPushButton(tr("录入"), pSide);
        pBtnEnter->setObjectName(QStringLiteral("manualEnter"));
        {   // 20261012 ZJH 评审 B-M7：草稿放回（右栏因别的原因重建时敲了一半的不丢）；程序化放回不算「填过」
            const QSignalBlocker blockJump(pJump);
            const QSignalBlocker blockNote(pNote);
            pJump->setValue(m_dJumpDraft);
            pNote->setText(m_strNoteDraft);
        }
        // 20261012 ZJH 评审 B-M7：跳变没填过「录入」灰着——缺省 0 一点就记一条 0 µm 的「通过」
        pBtnEnter->setEnabled(!bBusy && pT && m_bJumpDraft);
        pBtnEnter->setToolTip(m_bJumpDraft ? QString() : tr("先填跳变"));
        connect(pJump, &QDoubleSpinBox::valueChanged, this, [this, pBtnEnter, bBusy](double d) {
            m_bJumpDraft = true;
            m_dJumpDraft = d;
            pBtnEnter->setEnabled(!bBusy);
            pBtnEnter->setToolTip(QString());
        });
        connect(pNote, &QLineEdit::textChanged, this, [this](const QString& s) { m_strNoteDraft = s; });
        connect(pBtnEnter, &QPushButton::clicked, this, [this, pJump, pNote]() {
            if (!m_pCtl || !m_bJumpDraft) return;
            const double dJump = pJump->value();
            const QString strNote = pNote->text();
            m_bJumpDraft = false;   // 20261012 ZJH 录完草稿清掉（下一次要重新填）
            m_dJumpDraft = 0.0;
            m_strNoteDraft.clear();
            m_pCtl->enterManual(dJump, strNote);
        });
        pManual->addWidget(new QLabel(tr("跳变"), pSide));
        pManual->addWidget(pJump);
        pManual->addWidget(pNote, 1);
        pManual->addWidget(pBtnEnter);
        pLay->addLayout(pManual);
    }
    // ---- 最近一次结果 ----
    if (pR) {
        QLabel* pState = wrapLabel(tr("结果：%1　测值 %2（阈值 %3）").arg(vision::precision::precisionStatusText(pR->eStatus),
                                                                       valueText(pR->dValue, pR->strUnit), limitTextOf(e, m_pCtl->thresholds())),
                                   pSide);
        bindThemedStyle(pState, [eStatus = pR->eStatus](const ThemeTokens&) { return QStringLiteral("color: %1; font-weight: bold;").arg(statusColor(eStatus).name()); });   // 20261028 ZJH P3-e：登记成跟主题的行内样式（审核 V18）
        pLay->addWidget(pState);
        m_pResultLine = pState;   // 20261012 ZJH 评审 B-M8：阈值改了原地刷这一行
        if (!pR->strDetail.isEmpty()) pLay->addWidget(wrapLabel(pR->strDetail, pSide));
        for (const QString& strLine : pR->lstData) pLay->addWidget(wrapLabel(QStringLiteral("· ") + strLine, pSide));   // i18n: skip（项目符号）
        pLay->addWidget(wrapLabel(tr("测于 %1").arg(pR->tsWhen.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"))), pSide));
    }
    pLay->addStretch(1);
    // 20261012 ZJH 换右栏：先取下旧的再推迟删（旧控件可能正在发信号），不在它自己的信号里同步删
    if (QWidget* pOld = m_pSideScroll->takeWidget()) pOld->deleteLater();
    m_pSideScroll->setWidget(pSide);
    m_pSide = pSide;
}

void PrecisionCheckPage::refreshResultLine() {
    if (!m_pCtl || !m_pResultLine) return;
    const PrecisionStep e = selectedStep();
    const PrecisionResult* pR = m_pCtl->resultOf(e);
    if (!pR) return;   // 20261012 ZJH 没结果：没有这一行
    m_pResultLine->setText(tr("结果：%1　测值 %2（阈值 %3）").arg(vision::precision::precisionStatusText(pR->eStatus),
                                                                  valueText(pR->dValue, pR->strUnit), limitTextOf(e, m_pCtl->thresholds())));
}

QString PrecisionCheckPage::statusShown() const {
    return m_pStatus ? m_pStatus->chipText() : QString();   // 20261012 ZJH 返回状态行全文
}

QString PrecisionCheckPage::sideText() const {
    QStringList lst;
    if (m_pSide) {
        for (const QLabel* p : m_pSide->findChildren<QLabel*>()) lst << p->text();   // 20261012 ZJH 右栏全部标签
    }
    return lst.join(QLatin1Char('\n'));   // 20261012 ZJH 返回拼好的文字
}

bool PrecisionCheckPage::exportTo(const QString& strDir) {
    if (!m_pCtl) return false;
    QStringList lstFiles;
    QString strErr;
    if (!m_pCtl->exportReport(strDir, &lstFiles, &strErr)) {
        m_pStatus->setChipText(strErr);
        emit pageMessage(strErr, 2);
        return false;   // 20261012 ZJH 返回失败
    }
    m_strExportDir = strDir;
    m_lstExported = lstFiles;
    const QString strMsg = tr("报告已导出：%1").arg(lstFiles.join(tr("、")));
    m_pStatus->setChipText(strMsg);
    emit pageMessage(strMsg, 0);
    return true;   // 20261012 ZJH 返回写好
}

void PrecisionCheckPage::onExportClicked() {
    // 20261012 ZJH 不弹选目录框（D9）：写缺省报告目录，状态行给出完整路径
    if (m_pCtl) exportTo(m_pCtl->defaultReportDir());
}

}   // 20261012 ZJH namespace quartz::ui
