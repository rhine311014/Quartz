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

using vision::precision::PrecisionResult;  // 20261031 ZJH 体检结果，省得逐处写全名
using vision::precision::PrecisionStatus;  // 20261031 ZJH 体检状态（通过、超差、没测成……）
using vision::precision::PrecisionStep;    // 20261031 ZJH 九个步号
using vision::precision::PrecisionThresholds;  // 20261031 ZJH 各步阈值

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
    switch (eStep) {  // 20261031 ZJH 按步给阈值写法
    case PrecisionStep::Ods:  // 20261031 ZJH 第 1 步：峰值变化与灰度衰减两项
        // 20261031 ZJH 两项阈值拼一句
        return QCoreApplication::translate("PrecisionCheckPage", "峰值变化 ≤ %1%，灰度衰减 ≤ %2 DN").arg(t.dOdsPeakChangePct).arg(t.dOdsGrayDropDn);
    case PrecisionStep::StaticRepeat: return QStringLiteral("3σ ≤ %1 px").arg(t.dRepeat3SigmaPx);   // i18n: skip（符号 + 数）
    case PrecisionStep::FeatureFit: return QStringLiteral("RMS ≤ %1 px").arg(t.dFitRmsPx);         // i18n: skip（符号 + 数）
    case PrecisionStep::MotionSettle: return QStringLiteral("≤ %1 µm").arg(t.dSettleJumpUm);        // i18n: skip（符号 + 数）
    case PrecisionStep::Intrinsics: return QStringLiteral("RMS ≤ %1 px").arg(t.dReprojRmsPx);       // i18n: skip（符号 + 数）
    case PrecisionStep::HandEye: return QStringLiteral("≤ %1 µm").arg(t.dHandEyeUm);                // i18n: skip（符号 + 数）
    case PrecisionStep::RotationCenter: return QStringLiteral("≤ %1 µm").arg(t.dEccentricityUm);    // i18n: skip（符号 + 数）
    case PrecisionStep::StepLinearity:  // 20261031 ZJH 第 8 步：线性与死区两项
        // 20261031 ZJH 两项阈值拼一句
        return QCoreApplication::translate("PrecisionCheckPage", "线性 ≤ %1%，死区 ≤ %2 µm").arg(t.dLinearityPct).arg(t.dDeadZoneUm);
    case PrecisionStep::Placement: return QStringLiteral("≤ %1 µm").arg(t.dPlacementJumpUm);        // i18n: skip（符号 + 数）
    }
    return QString();  // 20261031 ZJH 枚举值之外：空串
}

// 20261012 ZJH 状态圆点的颜色：通过绿、超差红、没测成 / 待录入琥珀、没测 / 不适用灰
QColor statusColor(PrecisionStatus e) {
    const ThemeTokens& t = Theme::instance().tokens();  // 20261031 ZJH 当前主题的颜色
    switch (e) {  // 20261031 ZJH 按状态挑颜色
    case PrecisionStatus::Pass: return t.colorOkText;   // 20261031 ZJH 通过：合格色
    case PrecisionStatus::Fail: return t.colorNgText;   // 20261031 ZJH 超差：不合格色
    case PrecisionStatus::Error:                        // 20261031 ZJH 没测成
    case PrecisionStatus::Manual: return t.colorWarnText;  // 20261031 ZJH 待录入：与没测成同为警示色
    case PrecisionStatus::NotRun:                       // 20261031 ZJH 没测
    case PrecisionStatus::NotApplicable: break;         // 20261031 ZJH 不适用：与没测一起落到下面的次要色
    }
    return t.colorTextDim;   // 20261012 ZJH 返回灰
}

// 20261012 ZJH 一行说明（自动折行，不撑宽右栏）
QLabel* wrapLabel(const QString& strText, QWidget* pParent) {
    QLabel* p = new QLabel(strText, pParent);                // 20261031 ZJH 标签
    p->setWordWrap(true);  // 20261031 ZJH 长句折行
    p->setTextInteractionFlags(Qt::TextSelectableByMouse);   // 20261012 ZJH 现场能复制原因
    return p;   // 20261012 ZJH 返回标签
}

}   // 20261012 ZJH namespace

// 20261031 ZJH 构造：建界面，接控制器的变化、忙闲与提示，排一次重刷
PrecisionCheckPage::PrecisionCheckPage(PrecisionPageController* pCtl, QWidget* pParent) : QWidget(pParent), m_pCtl(pCtl) {
    buildUi();  // 20261031 ZJH 建顶栏与左右两栏
    if (m_pCtl) {  // 20261031 ZJH 有控制器才接信号
        connect(m_pCtl, &PrecisionPageController::changed, this, &PrecisionCheckPage::scheduleRefresh);  // 20261031 ZJH 工位、对象、结果、阈值变了：排一次重刷
        connect(m_pCtl, &PrecisionPageController::busyChanged, this, &PrecisionCheckPage::scheduleRefresh);  // 20261031 ZJH 开跑或跑完：排一次重刷（按钮可用性要变）
        // 20261031 ZJH 控制器的提示：写状态行，再转给宿主
        connect(m_pCtl, &PrecisionPageController::message, this, [this](const QString& strText, int nLevel) {
            m_pStatus->setChipText(strText);       // 20261012 ZJH 状态行
            emit pageMessage(strText, nLevel);     // 20261012 ZJH 宿主转到底栏
        });
    }
    scheduleRefresh();  // 20261031 ZJH 起始排一次重刷
}

PrecisionCheckPage::~PrecisionCheckPage() = default;  // 20261031 ZJH 缺省析构：子控件由 Qt 父子关系随本页一起释放

// 20261031 ZJH 建界面：顶栏（工位、对象、状态行、三颗按钮），下面左清单右详情，再接各控件信号
void PrecisionCheckPage::buildUi() {
    auto* pRoot = new QVBoxLayout(this);              // 20261031 ZJH 自上而下的竖排
    pRoot->setContentsMargins(uniformMargins(uiTokens().nSpace2));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(8, 8, 8, 8)
    // ---- 顶：工位、对象、按钮、状态行 ----
    auto* pTop = new QHBoxLayout;
    pTop->addWidget(new QLabel(tr("工位"), this));                     // 20261031 ZJH 「工位」字段名
    m_pStation = new QComboBox(this);  // 20261031 ZJH 工位下拉
    // 20261012 ZJH 下拉按最短内容定宽：工位名是现场起的，长名字不能把整页撑宽（窗口 ≤ 1600）
    m_pStation->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_pStation->setMinimumContentsLength(10);  // 20261031 ZJH 最少放得下 10 个字
    pTop->addWidget(m_pStation);               // 20261031 ZJH 工位下拉放进顶栏
    pTop->addWidget(new QLabel(tr("对象"), this));  // 20261031 ZJH 「对象」字段名
    m_pTarget = new QComboBox(this);              // 20261031 ZJH 对象下拉
    m_pTarget->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);  // 20261031 ZJH 同工位下拉，按最短内容定宽
    m_pTarget->setMinimumContentsLength(12);      // 20261031 ZJH 最少放得下 12 个字
    pTop->addWidget(m_pTarget);         // 20261031 ZJH 对象下拉放进顶栏
    m_pStatus = new ElidedChip(this);   // 20261012 ZJH 运行时文字：会让路，不撑宽
    pTop->addWidget(m_pStatus, 1);      // 20261031 ZJH 状态行占掉顶栏余下的宽
    m_pBtnPure = new QPushButton(tr("一键测纯视觉项"), this);  // 20261031 ZJH 「一键测纯视觉项」
    // 20261031 ZJH 悬停说明测哪几步、装配工位会被借用
    m_pBtnPure->setToolTip(tr("当前工位全部对象的第 1、2、3、5 步（适用的）：不走位；装配工位每个位置拍照时借它几秒（这期间 PLC 动作回忙）"));
    m_pBtnAbort = new QPushButton(tr("中止"), this);      // 20261031 ZJH 「中止」
    // 20261031 ZJH 悬停说明中止的时机与善后
    m_pBtnAbort->setToolTip(tr("当前这一拍做完就停；走位步照样回起始轴位、还装配工位"));
    m_pBtnExport = new QPushButton(tr("导出报告"), this);   // 20261031 ZJH 「导出报告」
    // 20261031 ZJH 悬停说明写哪两份、写到哪
    m_pBtnExport->setToolTip(tr("写 Markdown 与 CSV 两份到报告目录（缺省 <根目录>/reports/precision/）"));
    pTop->addWidget(m_pBtnPure);                        // 20261031 ZJH 按钮排在状态行右边
    pTop->addWidget(m_pBtnAbort);                       // 20261031 ZJH 「中止」
    pTop->addWidget(m_pBtnExport);                      // 20261031 ZJH 「导出报告」在最右
    pRoot->addLayout(pTop);  // 20261031 ZJH 顶栏放到最上面
    // ---- 左清单 + 右详情 ----
    auto* pBody = new QHBoxLayout;
    m_pTree = new QTreeWidget(this);  // 20261031 ZJH 九步清单
    m_pTree->setColumnCount(5);       // 20261031 ZJH 五列
    m_pTree->setHeaderLabels({tr("步"), tr("层"), tr("状态"), tr("测值"), tr("阈值")});  // 20261031 ZJH 列头：步、层、状态、测值、阈值
    m_pTree->setRootIsDecorated(false);  // 20261031 ZJH 不要树枝，按平表显示
    m_pTree->setUniformRowHeights(true);  // 20261031 ZJH 行高一致，刷新快
    m_pTree->setSelectionMode(QAbstractItemView::SingleSelection);       // 20261031 ZJH 一次选一步
    m_pTree->header()->setSectionResizeMode(QHeaderView::Interactive);   // 20261012 ZJH 不用自动列宽（逐项重摆慢）；填完量一次
    m_pTree->setMinimumWidth(420);        // 20261031 ZJH 清单最窄 420 像素，五列不至于挤没
    for (PrecisionStep e : vision::precision::allPrecisionSteps()) {   // 20261012 ZJH 九行建一次，之后原地刷
        auto* pItem = new QTreeWidgetItem(m_pTree);                    // 20261031 ZJH 建一行
        pItem->setData(kColName, kRoleStep, static_cast<int>(e));      // 20261031 ZJH 第 0 列记下步号
    }
    m_pSideScroll = new QScrollArea(this);  // 20261031 ZJH 右栏滚动区
    m_pSideScroll->setWidgetResizable(true);  // 20261031 ZJH 内容随宽度伸缩
    m_pSideScroll->setFrameShape(QFrame::NoFrame);  // 20261031 ZJH 不要框线
    pBody->addWidget(m_pTree, 5);                   // 20261031 ZJH 清单占 5 份宽
    pBody->addWidget(m_pSideScroll, 6);             // 20261031 ZJH 右栏占 6 份宽
    pRoot->addLayout(pBody, 1);                     // 20261031 ZJH 左右两栏占掉竖向的剩余空间

    // 20261031 ZJH 换工位（不是程序在同步）：交控制器选新工位
    connect(m_pStation, &QComboBox::currentIndexChanged, this, [this](int) {
        if (m_bSyncing || !m_pCtl) return;          // 20261031 ZJH 程序在同步或没控制器：不交
        m_pCtl->selectStation(m_pStation->currentData().toString());  // 20261031 ZJH 按下拉项挂的工位名选
    });
    // 20261031 ZJH 换对象（不是程序在同步）：交控制器选新对象
    connect(m_pTarget, &QComboBox::currentIndexChanged, this, [this](int nIndex) {
        if (m_bSyncing || !m_pCtl) return;  // 20261031 ZJH 程序在同步或没控制器：不交
        m_pCtl->selectTarget(nIndex);       // 20261031 ZJH 按下标选对象
    });
    connect(m_pTree, &QTreeWidget::currentItemChanged, this, [this]() { scheduleRefresh(); });  // 20261031 ZJH 换了选中步：排一次重刷右栏
    // 20261031 ZJH 点「一键测纯视觉项」：交控制器跑，拒了写状态行
    connect(m_pBtnPure, &QPushButton::clicked, this, [this]() {
        if (!m_pCtl) return;  // 20261031 ZJH 没控制器：不做
        QString strErr;       // 20261031 ZJH 拒绝原因
        if (!m_pCtl->runPureVision(&strErr)) {  // 20261031 ZJH 交控制器开跑，拒了
            m_pStatus->setChipText(strErr);     // 20261031 ZJH 状态行说原因
            emit pageMessage(strErr, 1);        // 20261031 ZJH 底栏也说（警告级）
        }
    });
    connect(m_pBtnAbort, &QPushButton::clicked, this, [this]() { if (m_pCtl) m_pCtl->abort(); });  // 20261031 ZJH 点「中止」：交控制器中止
    connect(m_pBtnExport, &QPushButton::clicked, this, &PrecisionCheckPage::onExportClicked);      // 20261031 ZJH 点「导出报告」：写缺省报告目录
}

// 20261031 ZJH 页面露面：重取工位，清单没选中就选第 1 步，排一次重刷
void PrecisionCheckPage::activate() {
    if (!m_pCtl) return;         // 20261031 ZJH 没控制器：不做
    m_pCtl->refreshStations();   // 20261012 ZJH 现取工位（方案可能换过）
    // 20261031 ZJH 清单没选中：选第 1 步
    if (!m_pTree->currentItem() && m_pTree->topLevelItemCount() > 0) m_pTree->setCurrentItem(m_pTree->topLevelItem(0));
    scheduleRefresh();           // 20261031 ZJH 排一次重刷
}

// 20261031 ZJH 选中某工位（A 面跳过来用）：重取工位再选，交回选中没有
bool PrecisionCheckPage::focusStation(const QString& strStation) {
    if (!m_pCtl) return false;  // 20261031 ZJH 没控制器：选不了
    m_pCtl->refreshStations();  // 20261031 ZJH 先重取工位（方案可能换过）
    const bool bOk = m_pCtl->selectStation(strStation);  // 20261031 ZJH 交控制器选，工位不存在为假
    scheduleRefresh();          // 20261031 ZJH 排一次重刷
    return bOk;   // 20261012 ZJH 返回选中没有
}

// 20261031 ZJH 排一次重刷：推到下一轮事件循环，多次合并成一次
void PrecisionCheckPage::scheduleRefresh() {
    if (m_bRefreshQueued) return;   // 20261012 ZJH 已排上：合并
    m_bRefreshQueued = true;        // 20261031 ZJH 标记已排上
    // 20261012 ZJH 推到下一轮：changed 可能从右栏某个控件自己的信号里发出来，当场重建会把它删掉
    QTimer::singleShot(0, this, [this]() {
        m_bRefreshQueued = false;   // 20261031 ZJH 放开下一次排队
        syncTop();                  // 20261031 ZJH 刷顶栏
        syncTree();                 // 20261031 ZJH 刷九步清单
        rebuildSide();              // 20261031 ZJH 按需重建右栏
    });
}

// 20261031 ZJH 刷顶栏：工位与对象下拉（内容变了才重填）、当前选择与按钮可用性
void PrecisionCheckPage::syncTop() {
    if (!m_pCtl) return;  // 20261031 ZJH 没控制器：不刷
    m_bSyncing = true;    // 20261031 ZJH 下面改下拉不回发给控制器
    // 20261012 ZJH 工位下拉：清单变了才重填
    QStringList lstNames;
    for (const PrecisionStationEntry& e : m_pCtl->stations()) lstNames << e.strName;  // 20261031 ZJH 控制器的工位名
    QStringList lstShown;  // 20261031 ZJH 下拉里现有的工位名
    for (int i = 0; i < m_pStation->count(); ++i) lstShown << m_pStation->itemData(i).toString();  // 20261031 ZJH 从下拉项的数据收集
    if (lstNames != lstShown) {  // 20261031 ZJH 工位表变了：重填
        m_pStation->clear();     // 20261031 ZJH 清空
        for (const PrecisionStationEntry& e : m_pCtl->stations()) {  // 20261031 ZJH 逐个工位
            // 20261031 ZJH 工位种类：装配或检测
            const QString strKind = e.eKind == vision::precision::PrecisionStationKind::Assembly ? tr("装配") : tr("检测");
            m_pStation->addItem(tr("%1（%2）").arg(e.strName, strKind), e.strName);  // 20261031 ZJH 显示「名字（种类）」，数据是工位名
        }
    }
    m_pStation->setCurrentIndex(m_pStation->findData(m_pCtl->currentStation()));   // 20261031 ZJH 选中控制器当前的工位
    // 20261012 ZJH 对象下拉
    QStringList lstTargets;
    if (const PrecisionStationEntry* pEntry = m_pCtl->currentEntry()) {            // 20261031 ZJH 有当前工位：收它的对象
        for (const PrecisionTarget& t : pEntry->vecTargets) lstTargets << t.strLabel;  // 20261031 ZJH 对象的显示名
    }
    QStringList lstTargetsShown;  // 20261031 ZJH 下拉里现有的对象名
    for (int i = 0; i < m_pTarget->count(); ++i) lstTargetsShown << m_pTarget->itemText(i);  // 20261031 ZJH 从下拉项的文字收集
    if (lstTargets != lstTargetsShown) {  // 20261031 ZJH 对象表变了：重填
        m_pTarget->clear();               // 20261031 ZJH 清空
        m_pTarget->addItems(lstTargets);  // 20261031 ZJH 填上对象名
    }
    m_pTarget->setCurrentIndex(m_pCtl->currentTargetIndex());  // 20261031 ZJH 选中控制器当前的对象
    // 20261012 ZJH 按钮：跑的时候只留「中止」
    const bool bBusy = m_pCtl->busy();
    const bool bHave = m_pCtl->currentTarget() != nullptr;     // 20261031 ZJH 有没有当前对象
    m_pBtnPure->setEnabled(!bBusy && bHave);                   // 20261031 ZJH 不在跑且有对象才可一键测
    m_pBtnExport->setEnabled(!bBusy && bHave);                 // 20261031 ZJH 不在跑且有对象才可导出
    m_pBtnAbort->setEnabled(bBusy);  // 20261031 ZJH 在跑才可中止
    m_pStation->setEnabled(!bBusy);  // 20261031 ZJH 在跑时不许换工位
    m_pTarget->setEnabled(!bBusy);   // 20261031 ZJH 在跑时不许换对象
    m_bSyncing = false;              // 20261031 ZJH 同步完，放开回发
}

// 20261031 ZJH 原地刷九步清单：名字、层、状态、测值、阈值与圆点，不适用的灰着并在提示里说原因
void PrecisionCheckPage::syncTree() {
    if (!m_pCtl) return;  // 20261031 ZJH 没控制器：不刷
    const ThemeTokens& tk = Theme::instance().tokens();        // 20261031 ZJH 当前主题的颜色
    for (int i = 0; i < m_pTree->topLevelItemCount(); ++i) {   // 20261012 ZJH 九行原地刷
        QTreeWidgetItem* pItem = m_pTree->topLevelItem(i);     // 20261031 ZJH 第 i 行
        // 20261031 ZJH 这一行的步号
        const PrecisionStep e = static_cast<PrecisionStep>(pItem->data(kColName, kRoleStep).toInt());
        // 20261031 ZJH 这一步的静态说明
        const vision::precision::PrecisionStepInfo info = vision::precision::precisionStepInfo(e);
        QString strWhy;  // 20261031 ZJH 不适用的原因
        const bool bApplicable = m_pCtl->applicable(e, &strWhy);  // 20261031 ZJH 当前对象做不做得了
        const PrecisionResult* pR = m_pCtl->resultOf(e);          // 20261031 ZJH 最近一次结果，没测过为空
        // 20261031 ZJH 第 0 列：步号加名字
        pItem->setText(kColName, QStringLiteral("%1 %2").arg(static_cast<int>(e)).arg(info.strName));
        pItem->setText(kColLayer, vision::precision::precisionLayerName(info.eLayer));  // 20261031 ZJH 第 1 列：层
        PrecisionStatus eShown = PrecisionStatus::NotRun;   // 20261012 ZJH 显示的状态：有结果按结果，没结果看适用不适用
        if (pR) eShown = pR->eStatus;                       // 20261031 ZJH 有结果：按结果
        else if (!bApplicable) eShown = PrecisionStatus::NotApplicable;                 // 20261031 ZJH 没结果且不适用：不适用
        else if (info.bManual) eShown = PrecisionStatus::Manual;                        // 20261031 ZJH 没结果的手工步：待录入
        pItem->setText(kColStatus, vision::precision::precisionStatusText(eShown));     // 20261031 ZJH 第 2 列：状态文字
        pItem->setText(kColValue, pR ? valueText(pR->dValue, pR->strUnit) : QString());  // 20261031 ZJH 第 3 列：测值，没结果为空
        pItem->setText(kColLimit, limitTextOf(e, m_pCtl->thresholds()));                 // 20261031 ZJH 第 4 列：阈值
        pItem->setIcon(kColName, dotIcon(statusColor(eShown), devicePixelRatioF()));     // 20261031 ZJH 第 0 列前挂状态圆点（选中行也不变色）
        pItem->setData(kColName, kRoleApplicable, bApplicable);  // 20261031 ZJH 记下适不适用（用例读）
        // 20261012 ZJH 不适用的灰着，提示里写原因；适用的提示写测法
        const QColor col = bApplicable ? tk.colorText : tk.colorTextDim;
        for (int c = 0; c < m_pTree->columnCount(); ++c) {       // 20261031 ZJH 逐列上色并设提示
            pItem->setForeground(c, col);                        // 20261031 ZJH 适用的正常色，不适用的次要色
            pItem->setToolTip(c, bApplicable ? info.strMethod : strWhy);  // 20261031 ZJH 适用的写测法，不适用的写原因
        }
    }
    // 20261031 ZJH 清单没选中：选第 1 步
    if (!m_pTree->currentItem() && m_pTree->topLevelItemCount() > 0) m_pTree->setCurrentItem(m_pTree->topLevelItem(0));
    for (int c = 0; c < m_pTree->columnCount(); ++c) m_pTree->resizeColumnToContents(c);   // 20261012 ZJH 填完量一次
}

// 20261031 ZJH 清单里选中的那一步，没选时当第 1 步
PrecisionStep PrecisionCheckPage::selectedStep() const {
    const QTreeWidgetItem* pItem = m_pTree->currentItem();  // 20261031 ZJH 当前选中的行
    return pItem ? static_cast<PrecisionStep>(pItem->data(kColName, kRoleStep).toInt()) : PrecisionStep::Ods;   // 20261012 ZJH 返回选中步（没选 = 第 1 步）
}

// 20261031 ZJH 在清单里选中这一步，并排一次重刷
void PrecisionCheckPage::selectStep(PrecisionStep eStep) {
    for (int i = 0; i < m_pTree->topLevelItemCount(); ++i) {  // 20261031 ZJH 逐行找
        QTreeWidgetItem* pItem = m_pTree->topLevelItem(i);    // 20261031 ZJH 第 i 行
        if (pItem->data(kColName, kRoleStep).toInt() == static_cast<int>(eStep)) {  // 20261031 ZJH 步号对上了
            m_pTree->setCurrentItem(pItem);                   // 20261031 ZJH 选中它
            break;
        }
    }
    scheduleRefresh();  // 20261031 ZJH 排一次重刷
}

// 20261031 ZJH 按选中步重建右栏：签名不变只原地刷结果行，变了就整栏重建（说明、参数、阈值、动作、手工录入、最近结果）
void PrecisionCheckPage::rebuildSide() {
    if (!m_pCtl) return;  // 20261031 ZJH 没有控制器：不建
    const PrecisionStep e = selectedStep();  // 20261031 ZJH 清单里选中的那一步
    const vision::precision::PrecisionStepInfo info = vision::precision::precisionStepInfo(e);  // 20261031 ZJH 这一步的静态说明（名字、层、测法、原因）
    QString strWhy;       // 20261031 ZJH 不适用的原因
    const bool bApplicable = m_pCtl->applicable(e, &strWhy);  // 20261031 ZJH 当前对象做不做得了这一步
    const PrecisionResult* pR = m_pCtl->resultOf(e);          // 20261031 ZJH 这一步最近一次结果，没测过为空
    const bool bBusy = m_pCtl->busy();                        // 20261031 ZJH 此刻在不在跑
    const PrecisionTarget* pT = m_pCtl->currentTarget();      // 20261031 ZJH 当前对象，没有为空
    const bool bAssembly = pT && pT->isAssembly();            // 20261031 ZJH 当前对象是不是装配工位的拍照位置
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
    // 20261031 ZJH 有结果：状态、测值与时刻也进签名
    if (pR) strSig += QStringLiteral("|%1|%2|%3").arg(static_cast<int>(pR->eStatus)).arg(pR->dValue).arg(pR->tsWhen.toMSecsSinceEpoch());
    if (strSig == m_strSideSig && m_pSide) {   // 20261012 ZJH 没变：不重建，只原地刷结果那一行
        refreshResultLine();                   // 20261031 ZJH 阈值可能改了：原地刷结果行
        return;                // 20261031 ZJH 不重建
    }
    m_strSideSig = strSig;     // 20261031 ZJH 记下新签名
    m_pResultLine = nullptr;   // 20261012 ZJH 旧右栏要换掉：先不指着它
    // 20261012 ZJH 评审 B-M7：第 9 步的草稿只属于当时那个对象——换了对象就清掉
    const QString strOwner = QStringLiteral("%1|%2").arg(m_pCtl->currentStation()).arg(m_pCtl->currentTargetIndex());
    if (strOwner != m_strDraftOwner) {  // 20261031 ZJH 换了对象（或工位）
        m_strDraftOwner = strOwner;     // 20261031 ZJH 草稿改归新对象
        m_bJumpDraft = false;           // 20261031 ZJH 跳变算没填过
        m_dJumpDraft = 0.0;             // 20261031 ZJH 跳变草稿归零
        m_strNoteDraft.clear();         // 20261031 ZJH 清掉备注草稿
    }

    auto* pSide = new QWidget;          // 20261031 ZJH 新的右栏内容，挂进滚动区时才有父对象
    auto* pLay = new QVBoxLayout(pSide);  // 20261031 ZJH 右栏竖排
    pLay->setContentsMargins(hvMargins(uiTokens().nSpace1, 0));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(4, 0, 4, 0)
    // ---- 标题与说明 ----
    auto* pTitle = new QLabel(QStringLiteral("%1 %2").arg(static_cast<int>(e)).arg(info.strName), pSide);
    applyFontRole(pTitle, FontRole::Subtitle);   // 20261028 ZJH P3-a（审核 V1）：原来加粗 ×1.2，改报角色「小标题」（11 pt 粗）
    pLay->addWidget(pTitle);                     // 20261031 ZJH 标题放在最上面
    pLay->addWidget(wrapLabel(tr("层：%1").arg(vision::precision::precisionLayerName(info.eLayer)), pSide));      // 20261031 ZJH 这一步属于哪一层
    pLay->addWidget(wrapLabel(tr("测法：%1").arg(info.strMethod), pSide));  // 20261031 ZJH 测法
    pLay->addWidget(wrapLabel(tr("超差常见原因：%1").arg(info.strCauses), pSide));  // 20261031 ZJH 超差的常见原因
    if (const PrecisionStationEntry* pEntry = m_pCtl->currentEntry(); pEntry && !pEntry->strNote.isEmpty()) {   // 20261012 ZJH 工位级提醒（IO 触发要停线）
        QLabel* pNote = wrapLabel(pEntry->strNote, pSide);     // 20261031 ZJH 工位级提醒
        bindThemedColor(pNote, &ThemeTokens::colorWarnText);   // 20261028 ZJH P3-e：登记成跟主题的行内样式（审核 V18）
        pLay->addWidget(pNote);  // 20261031 ZJH 提醒放在说明下面
    }
    if (!bApplicable) {          // 20261031 ZJH 不适用：说原因
        QLabel* pNa = wrapLabel(tr("不适用：%1").arg(strWhy), pSide);  // 20261031 ZJH 不适用的原因
        bindThemedColor(pNa, &ThemeTokens::colorWarnText);   // 20261028 ZJH P3-e：登记成跟主题的行内样式（审核 V18）
        pLay->addWidget(pNa);    // 20261031 ZJH 放在说明下面
    }
    // ---- 参数（改了就存）----
    const PrecisionParams p = m_pCtl->params();
    auto* pForm = new QFormLayout;  // 20261031 ZJH 参数与阈值共用一个表单
    // 20261031 ZJH 改参数：取控制器现行参数，按 fnEdit 改一处再交回存盘，失败写状态行
    auto fnSaveParams = [this](const std::function<void(PrecisionParams&)>& fnEdit) {
        if (!m_pCtl) return;        // 20261031 ZJH 控制器没了：不存
        PrecisionParams pNew = m_pCtl->params();  // 20261031 ZJH 从现行参数出发
        fnEdit(pNew);               // 20261031 ZJH 只改这一处
        QString strErr;             // 20261031 ZJH 存不下的原因
        // 20261031 ZJH 存不下：状态行与底栏都说一句（警告级）
        if (!m_pCtl->setParams(pNew, &strErr)) { m_pStatus->setChipText(strErr); emit pageMessage(strErr, 1); }
    };
    // 20261031 ZJH 造一个整数参数框：范围、初值，编辑完就按 fnSet 存进参数
    auto fnIntBox = [&](const QString& strLabel, int nMin, int nMax, int nValue, std::function<void(PrecisionParams&, int)> fnSet) {
        auto* pBox = new QSpinBox(pSide);  // 20261031 ZJH 整数框
        pBox->setRange(nMin, nMax);        // 20261031 ZJH 取值范围
        pBox->setValue(nValue);            // 20261031 ZJH 初值
        // 20261031 ZJH 编辑完（回车或离开）：取值存进参数
        connect(pBox, &QSpinBox::editingFinished, this, [pBox, fnSaveParams, fnSet]() {
            const int n = pBox->value();   // 20261031 ZJH 框里此刻的值
            fnSaveParams([&](PrecisionParams& q) { fnSet(q, n); });  // 20261031 ZJH 按 fnSet 写进参数并存盘
        });
        pForm->addRow(strLabel, pBox);     // 20261031 ZJH 放进表单一行
        return pBox;   // 20261012 ZJH Q9b-T5 交回框（要起对象名的自己起）
    };
    // 20261031 ZJH 造一个小数参数框：范围、小数位、初值，编辑完就按 fnSet 存进参数
    auto fnDblBox = [&](const QString& strLabel, double dMin, double dMax, int nDecimals, double dValue, std::function<void(PrecisionParams&, double)> fnSet) {
        auto* pBox = new QDoubleSpinBox(pSide);  // 20261031 ZJH 小数框
        pBox->setRange(dMin, dMax);              // 20261031 ZJH 取值范围
        pBox->setDecimals(nDecimals);            // 20261031 ZJH 小数位数
        pBox->setValue(dValue);                  // 20261031 ZJH 初值
        // 20261031 ZJH 编辑完（回车或离开）：取值存进参数
        connect(pBox, &QDoubleSpinBox::editingFinished, this, [pBox, fnSaveParams, fnSet]() {
            const double d = pBox->value();      // 20261031 ZJH 框里此刻的值
            fnSaveParams([&](PrecisionParams& q) { fnSet(q, d); });  // 20261031 ZJH 按 fnSet 写进参数并存盘
        });
        pForm->addRow(strLabel, pBox);           // 20261031 ZJH 放进表单一行
        return pBox;   // 20261012 ZJH Q9b-T5 交回框
    };
    // 20261031 ZJH 造一个文字参数框：初值、灰字提示，编辑完去首尾空白按 fnSet 存进参数
    auto fnTextBox = [&](const QString& strLabel, const QString& strValue, const QString& strHint, std::function<void(PrecisionParams&, const QString&)> fnSet) {
        auto* pEdit = new QLineEdit(strValue, pSide);  // 20261031 ZJH 文字框
        pEdit->setPlaceholderText(strHint);            // 20261031 ZJH 空着时的灰字提示
        // 20261031 ZJH 编辑完（回车或离开）：取文字存进参数
        connect(pEdit, &QLineEdit::editingFinished, this, [pEdit, fnSaveParams, fnSet]() {
            const QString s = pEdit->text().trimmed();  // 20261031 ZJH 去首尾空白后的文字
            fnSaveParams([&](PrecisionParams& q) { fnSet(q, s); });  // 20261031 ZJH 按 fnSet 写进参数并存盘
        });
        pForm->addRow(strLabel, pEdit);                 // 20261031 ZJH 放进表单一行
    };
    switch (e) {            // 20261031 ZJH 各步的参数
    case PrecisionStep::StaticRepeat:                   // 20261031 ZJH 第 2 步静态重复
        // 20261031 ZJH 重复拍几次
        fnIntBox(tr("次数"), 3, 1000, p.nRepeat, [](PrecisionParams& q, int n) { q.nRepeat = n; });
        if (!bAssembly) {   // 20261012 ZJH 检测工位：选特征节点与字段（装配按位置的 Mark）
            // 20261031 ZJH 检测工位：出坐标的特征节点名
            fnTextBox(tr("特征节点"), p.strFeatureNode, tr("出 x / y 的节点名"), [](PrecisionParams& q, const QString& s) { q.strFeatureNode = s; });
            // 20261031 ZJH x 坐标字段，空着回落 x
            fnTextBox(tr("x 字段"), p.strFieldX, QStringLiteral("x"), [](PrecisionParams& q, const QString& s) { q.strFieldX = s.isEmpty() ? QStringLiteral("x") : s; });
            // 20261031 ZJH y 坐标字段，空着回落 y
            fnTextBox(tr("y 字段"), p.strFieldY, QStringLiteral("y"), [](PrecisionParams& q, const QString& s) { q.strFieldY = s.isEmpty() ? QStringLiteral("y") : s; });
        }
        break;
    case PrecisionStep::MotionSettle:  // 20261031 ZJH 第 4 步运动停稳
        // 20261031 ZJH 先走开多远再回来
        fnDblBox(tr("先走开（mm）"), 0.05, 10.0, 2, p.dSettleAwayMm, [](PrecisionParams& q, double d) { q.dSettleAwayMm = d; });
        // 20261031 ZJH 回到位拍完第一张后再等多久拍第二张
        fnIntBox(tr("停稳等待（ms）"), 0, 5000, p.nSettleMs, [](PrecisionParams& q, int n) { q.nSettleMs = n; });
        break;
    case PrecisionStep::Intrinsics:  // 20261031 ZJH 第 5 步内参
        // 20261031 ZJH 标定板描述文件
        fnTextBox(tr("板描述文件"), p.strPlateDescr, tr("空 = 按标定记下的文件名去 HALCON 自带目录找"),
                  [](PrecisionParams& q, const QString& s) { q.strPlateDescr = s; });
        break;
    case PrecisionStep::RotationCenter:  // 20261031 ZJH 第 7 步旋转中心
        // 20261031 ZJH 来回转的角度
        fnDblBox(tr("转角（度）"), 0.1, 10.0, 1, p.dTurnDeg, [](PrecisionParams& q, double d) { q.dTurnDeg = d; });
        // 20261031 ZJH 每个角度拍几张
        fnIntBox(tr("每个角度拍几张"), 1, 20, p.nShotsPerAngle, [](PrecisionParams& q, int n) { q.nShotsPerAngle = n; });
        break;
    case PrecisionStep::StepLinearity:  // 20261031 ZJH 第 8 步步进线性
        // 20261031 ZJH 每步走多远
        fnDblBox(tr("步长（µm）"), 1.0, 1000.0, 1, p.dStepUm, [](PrecisionParams& q, double d) { q.dStepUm = d; });
        // 20261031 ZJH 去几步，再回同样几步
        fnIntBox(tr("去几步（回同样几步）"), 2, 50, p.nSteps, [](PrecisionParams& q, int n) { q.nSteps = n; });
        break;
    case PrecisionStep::HandEye:  // 20261031 ZJH 第 6 步手眼映射
        // 20261012 ZJH Q9b-T5 装配位置能走位时九宫格反向验证：步长 0 = 自动（视野短边 1/4，按 Mark 离图边的余量收小，再按标定走位步长 × 3 封顶）；
        // 检测工位读残差，没有参数
        // 20261013 ZJH Q9b 评审 B-M5：只有真走位（装配、Mark 随平台……）才给这两个参数；目标位置、检测工位读残差，给了也用不上
        if (m_pCtl->handEyeWalks()) {
            // 20261031 ZJH 走位步长，0 表示自动
            QDoubleSpinBox* pStep = fnDblBox(tr("走位步长（mm，0 = 自动）"), 0.0, 50.0, 3, p.dHandEyeStepMm,
                                             [](PrecisionParams& q, double d) { q.dHandEyeStepMm = d; });
            pStep->setObjectName(QStringLiteral("handEyeStep"));  // 20261031 ZJH 用例找它
            pStep->setSpecialValueText(tr("自动"));   // 20261013 ZJH 0 显示成「自动」
            // 20261031 ZJH 每个点拍几张，并起对象名供用例找
            fnIntBox(tr("每点拍几张"), 1, 20, p.nHandEyeShots, [](PrecisionParams& q, int n) { q.nHandEyeShots = n; })
                ->setObjectName(QStringLiteral("handEyeShots"));
        }
        break;
    case PrecisionStep::Ods:                // 20261031 ZJH 第 1 步：没有参数
    case PrecisionStep::FeatureFit:         // 20261031 ZJH 第 3 步：没有参数
    case PrecisionStep::Placement: break;   // 20261012 ZJH 没有参数
    }
    // ---- 阈值（改了就存）----
    const PrecisionThresholds thr = m_pCtl->thresholds();
    // 20261031 ZJH 造一个阈值框：先定小数位再定范围，编辑完写进阈值并存盘
    auto fnThrBox = [&](const QString& strLabel, double dValue, int nDecimals, std::function<void(PrecisionThresholds&, double)> fnSet) {
        auto* pBox = new QDoubleSpinBox(pSide);  // 20261031 ZJH 小数框
        // 20261012 ZJH 评审 B-M6：先定小数位再定范围——反过来 Qt 会把下限 0.001 舍成 0.00，阈值就能调成 0（本次会话全部判超差）；
        // 下限取这个小数位上能表示的最小正数
        pBox->setDecimals(nDecimals);
        pBox->setRange(std::pow(10.0, -nDecimals), 1000.0);    // 20261031 ZJH 下限取这个小数位能表示的最小正数，上限 1000
        pBox->setValue(dValue);  // 20261031 ZJH 初值
        pBox->setObjectName(QStringLiteral("thresholdBox"));   // 20261012 ZJH 用例按名字找
        // 20261031 ZJH 编辑完：取控制器现行阈值，改这一项再交回存盘，失败写状态行
        connect(pBox, &QDoubleSpinBox::editingFinished, this, [this, pBox, fnSet]() {
            if (!m_pCtl) return;  // 20261031 ZJH 控制器没了：不存
            PrecisionThresholds tNew = m_pCtl->thresholds();   // 20261031 ZJH 从现行阈值出发
            fnSet(tNew, pBox->value());                        // 20261031 ZJH 只改这一项
            QString strErr;       // 20261031 ZJH 存不下的原因
            // 20261031 ZJH 存不下：状态行与底栏都说一句（警告级）
            if (!m_pCtl->setThresholds(tNew, &strErr)) { m_pStatus->setChipText(strErr); emit pageMessage(strErr, 1); }
        });
        pForm->addRow(strLabel, pBox);  // 20261031 ZJH 放进表单一行
    };
    switch (e) {                        // 20261031 ZJH 各步的阈值
    case PrecisionStep::Ods:            // 20261031 ZJH 第 1 步光学一致性
        // 20261031 ZJH 峰值变化百分比上限
        fnThrBox(tr("阈值：峰值变化（%）"), thr.dOdsPeakChangePct, 2, [](PrecisionThresholds& t, double d) { t.dOdsPeakChangePct = d; });
        // 20261031 ZJH 灰度衰减上限
        fnThrBox(tr("阈值：灰度衰减（DN）"), thr.dOdsGrayDropDn, 2, [](PrecisionThresholds& t, double d) { t.dOdsGrayDropDn = d; });
        break;
    case PrecisionStep::StaticRepeat:  // 20261031 ZJH 第 2 步静态重复
        // 20261031 ZJH 重复定位 3σ 上限
        fnThrBox(tr("阈值：3σ（px）"), thr.dRepeat3SigmaPx, 3, [](PrecisionThresholds& t, double d) { t.dRepeat3SigmaPx = d; });
        break;
    case PrecisionStep::FeatureFit:    // 20261031 ZJH 第 3 步特征拟合
        // 20261031 ZJH 拟合残差 RMS 上限
        fnThrBox(tr("阈值：RMS（px）"), thr.dFitRmsPx, 3, [](PrecisionThresholds& t, double d) { t.dFitRmsPx = d; });
        break;
    case PrecisionStep::MotionSettle:  // 20261031 ZJH 第 4 步运动停稳
        // 20261031 ZJH 回来后的跳变上限
        fnThrBox(tr("阈值：跳变（µm）"), thr.dSettleJumpUm, 2, [](PrecisionThresholds& t, double d) { t.dSettleJumpUm = d; });
        break;
    case PrecisionStep::Intrinsics:    // 20261031 ZJH 第 5 步内参
        // 20261031 ZJH 重投影 RMS 上限
        fnThrBox(tr("阈值：重投影 RMS（px）"), thr.dReprojRmsPx, 3, [](PrecisionThresholds& t, double d) { t.dReprojRmsPx = d; });
        break;
    case PrecisionStep::HandEye:       // 20261031 ZJH 第 6 步手眼
        // 20261013 ZJH Q9b 评审 B-M5：走位时比的是最大偏差，不是拟合残差（阈值同一个数）
        fnThrBox(m_pCtl->handEyeWalks() ? tr("阈值：最大偏差（µm）") : tr("阈值：残差（µm）"), thr.dHandEyeUm, 2,
                 [](PrecisionThresholds& t, double d) { t.dHandEyeUm = d; });
        break;
    case PrecisionStep::RotationCenter:  // 20261031 ZJH 第 7 步旋转中心
        // 20261031 ZJH 偏心上限
        fnThrBox(tr("阈值：偏心（µm）"), thr.dEccentricityUm, 2, [](PrecisionThresholds& t, double d) { t.dEccentricityUm = d; });
        break;
    case PrecisionStep::StepLinearity:   // 20261031 ZJH 第 8 步步进线性
        // 20261031 ZJH 线性误差上限
        fnThrBox(tr("阈值：线性误差（%）"), thr.dLinearityPct, 2, [](PrecisionThresholds& t, double d) { t.dLinearityPct = d; });
        // 20261031 ZJH 死区上限
        fnThrBox(tr("阈值：死区（µm）"), thr.dDeadZoneUm, 2, [](PrecisionThresholds& t, double d) { t.dDeadZoneUm = d; });
        break;
    case PrecisionStep::Placement:  // 20261031 ZJH 第 9 步贴合释放
        // 20261031 ZJH 释放跳变上限
        fnThrBox(tr("阈值：跳变（µm）"), thr.dPlacementJumpUm, 2, [](PrecisionThresholds& t, double d) { t.dPlacementJumpUm = d; });
        break;
    }
    pLay->addLayout(pForm);  // 20261031 ZJH 参数与阈值表单放进右栏
    // ---- 动作 ----
    auto* pActs = new QHBoxLayout;
    m_pBtnRun = nullptr;     // 20261031 ZJH 先清空，能自动测的步才建
    m_pBtnGolden = nullptr;  // 20261031 ZJH 先清空，只第 1 步建
    if (!info.bManual) {     // 20261031 ZJH 能自动测的步才有「测这一步」
        m_pBtnRun = new QPushButton(tr("测这一步"), pSide);  // 20261031 ZJH 「测这一步」
        m_pBtnRun->setEnabled(bApplicable && !bBusy && pT);  // 20261031 ZJH 适用、不在跑、有对象才可点
        // 20261031 ZJH 点「测这一步」：交控制器测当前对象这一步，拒了写状态行
        connect(m_pBtnRun, &QPushButton::clicked, this, [this, e]() {
            if (!m_pCtl) return;  // 20261031 ZJH 控制器没了：不做
            QString strErr;       // 20261031 ZJH 拒绝原因
            // 20261031 ZJH 拒了：状态行与底栏都说一句（警告级）
            if (!m_pCtl->runStep(e, &strErr)) { m_pStatus->setChipText(strErr); emit pageMessage(strErr, 1); }
        });
        pActs->addWidget(m_pBtnRun);  // 20261031 ZJH 放进动作行
    }
    if (e == PrecisionStep::Ods) {   // 20261012 ZJH 第 1 步：设为金样（ROI 缺省整幅，裁定 Q6-R5）
        m_pBtnGolden = new QPushButton(tr("设为金样（取当前一帧）"), pSide);  // 20261031 ZJH 「设为金样」按钮
        m_pBtnGolden->setEnabled(!bBusy && pT && bApplicable);     // 20261031 ZJH 不在跑、有对象、适用才可点
        // 20261031 ZJH 点「设为金样」：交控制器取一帧存成金样，拒了写状态行
        connect(m_pBtnGolden, &QPushButton::clicked, this, [this]() {
            if (!m_pCtl) return;  // 20261031 ZJH 控制器没了：不做
            QString strErr;       // 20261031 ZJH 拒绝原因
            // 20261031 ZJH ROI 用缺省整幅，拒了状态行与底栏都说一句
            if (!m_pCtl->setGolden(vision::precision::GoldenRoi(), &strErr)) { m_pStatus->setChipText(strErr); emit pageMessage(strErr, 1); }
        });
        pActs->addWidget(m_pBtnGolden);  // 20261031 ZJH 放进动作行
        // 20261031 ZJH 说一句这个对象有没有金样
        pLay->addWidget(wrapLabel(m_pCtl->hasGolden() ? tr("这个对象有金样。") : tr("这个对象还没有金样：先在状态正常时「设为金样」。"), pSide));
    }
    pActs->addStretch(1);                // 20261031 ZJH 弹簧把按钮靠左
    pLay->addLayout(pActs);              // 20261031 ZJH 动作行放进右栏
    if (info.bManual && bApplicable) {   // 20261012 ZJH 第 9 步：手工录入
        auto* pManual = new QHBoxLayout;  // 20261031 ZJH 手工录入一行
        auto* pJump = new QDoubleSpinBox(pSide);   // 20261031 ZJH 跳变输入框
        pJump->setRange(-1000.0, 1000.0);          // 20261031 ZJH 正负 1000 µm
        pJump->setDecimals(2);                     // 20261031 ZJH 两位小数
        pJump->setSuffix(QStringLiteral(" µm"));   // i18n: skip（单位）
        pJump->setObjectName(QStringLiteral("manualJump"));   // 20261012 ZJH 用例按名字找
        auto* pNote = new QLineEdit(pSide);                   // 20261031 ZJH 备注输入框
        pNote->setPlaceholderText(tr("备注（怎么测的：高速相机 / 千分表……）"));  // 20261031 ZJH 空着时的灰字提示
        pNote->setObjectName(QStringLiteral("manualNote"));      // 20261031 ZJH 用例按名字找
        auto* pBtnEnter = new QPushButton(tr("录入"), pSide);      // 20261031 ZJH 「录入」按钮
        pBtnEnter->setObjectName(QStringLiteral("manualEnter"));  // 20261031 ZJH 用例按名字找
        {   // 20261012 ZJH 评审 B-M7：草稿放回（右栏因别的原因重建时敲了一半的不丢）；程序化放回不算「填过」
            const QSignalBlocker blockJump(pJump);                // 20261031 ZJH 放回时跳变框不发信号
            const QSignalBlocker blockNote(pNote);                // 20261031 ZJH 放回时备注框不发信号
            pJump->setValue(m_dJumpDraft);                        // 20261031 ZJH 放回跳变草稿
            pNote->setText(m_strNoteDraft);                       // 20261031 ZJH 放回备注草稿
        }
        // 20261012 ZJH 评审 B-M7：跳变没填过「录入」灰着——缺省 0 一点就记一条 0 µm 的「通过」
        pBtnEnter->setEnabled(!bBusy && pT && m_bJumpDraft);
        pBtnEnter->setToolTip(m_bJumpDraft ? QString() : tr("先填跳变"));  // 20261031 ZJH 没填过跳变时悬停说先填
        // 20261031 ZJH 跳变改了：记成填过，存草稿，放开「录入」
        connect(pJump, &QDoubleSpinBox::valueChanged, this, [this, pBtnEnter, bBusy](double d) {
            m_bJumpDraft = true;  // 20261031 ZJH 算填过了
            m_dJumpDraft = d;     // 20261031 ZJH 存跳变草稿
            pBtnEnter->setEnabled(!bBusy);  // 20261031 ZJH 不在跑就能录入
            pBtnEnter->setToolTip(QString());  // 20261031 ZJH 清掉「先填跳变」提示
        });
        // 20261031 ZJH 备注一改就存草稿
        connect(pNote, &QLineEdit::textChanged, this, [this](const QString& s) { m_strNoteDraft = s; });
        // 20261031 ZJH 点「录入」：取跳变与备注交控制器，草稿清掉
        connect(pBtnEnter, &QPushButton::clicked, this, [this, pJump, pNote]() {
            if (!m_pCtl || !m_bJumpDraft) return;  // 20261031 ZJH 控制器没了或没填过跳变：不录
            const double dJump = pJump->value();   // 20261031 ZJH 填的跳变
            const QString strNote = pNote->text();  // 20261031 ZJH 填的备注
            m_bJumpDraft = false;   // 20261012 ZJH 录完草稿清掉（下一次要重新填）
            m_dJumpDraft = 0.0;     // 20261031 ZJH 跳变草稿归零
            m_strNoteDraft.clear();                 // 20261031 ZJH 清掉备注草稿
            m_pCtl->enterManual(dJump, strNote);    // 20261031 ZJH 交控制器记一条手工结果
        });
        pManual->addWidget(new QLabel(tr("跳变"), pSide));  // 20261031 ZJH 「跳变」字段名
        pManual->addWidget(pJump);                        // 20261031 ZJH 跳变框
        pManual->addWidget(pNote, 1);                     // 20261031 ZJH 备注占掉余下的宽
        pManual->addWidget(pBtnEnter);                    // 20261031 ZJH 「录入」在最右
        pLay->addLayout(pManual);  // 20261031 ZJH 手工录入一行放进右栏
    }
    // ---- 最近一次结果 ----
    if (pR) {
        // 20261031 ZJH 结果行：状态、测值与阈值
        QLabel* pState = wrapLabel(tr("结果：%1　测值 %2（阈值 %3）").arg(vision::precision::precisionStatusText(pR->eStatus),
                                                                       valueText(pR->dValue, pR->strUnit), limitTextOf(e, m_pCtl->thresholds())),
                                   pSide);
        bindThemedStyle(pState, [eStatus = pR->eStatus](const ThemeTokens&) { return QStringLiteral("color: %1; font-weight: bold;").arg(statusColor(eStatus).name()); });   // 20261028 ZJH P3-e：登记成跟主题的行内样式（审核 V18）
        pLay->addWidget(pState);  // 20261031 ZJH 结果行放进右栏
        m_pResultLine = pState;   // 20261012 ZJH 评审 B-M8：阈值改了原地刷这一行
        if (!pR->strDetail.isEmpty()) pLay->addWidget(wrapLabel(pR->strDetail, pSide));  // 20261031 ZJH 有说明就再加一行
        for (const QString& strLine : pR->lstData) pLay->addWidget(wrapLabel(QStringLiteral("· ") + strLine, pSide));   // i18n: skip（项目符号）
        // 20261031 ZJH 测的时刻
        pLay->addWidget(wrapLabel(tr("测于 %1").arg(pR->tsWhen.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"))), pSide));
    }
    pLay->addStretch(1);  // 20261031 ZJH 底部弹簧，内容靠上
    // 20261012 ZJH 换右栏：先取下旧的再推迟删（旧控件可能正在发信号），不在它自己的信号里同步删
    if (QWidget* pOld = m_pSideScroll->takeWidget()) pOld->deleteLater();
    m_pSideScroll->setWidget(pSide);  // 20261031 ZJH 新内容挂进滚动区
    m_pSide = pSide;                  // 20261031 ZJH 记下当前右栏内容
}

// 20261031 ZJH 原地刷右栏结果行：阈值改了，行里的阈值跟着变，不重建右栏
void PrecisionCheckPage::refreshResultLine() {
    if (!m_pCtl || !m_pResultLine) return;  // 20261031 ZJH 没控制器或没有结果行：不刷
    const PrecisionStep e = selectedStep();  // 20261031 ZJH 选中的步
    const PrecisionResult* pR = m_pCtl->resultOf(e);  // 20261031 ZJH 这一步的结果
    if (!pR) return;   // 20261012 ZJH 没结果：没有这一行
    // 20261031 ZJH 按同一格式重写结果行
    m_pResultLine->setText(tr("结果：%1　测值 %2（阈值 %3）").arg(vision::precision::precisionStatusText(pR->eStatus),
                                                                  valueText(pR->dValue, pR->strUnit), limitTextOf(e, m_pCtl->thresholds())));
}

// 20261031 ZJH 状态行此刻的全文（用例读）
QString PrecisionCheckPage::statusShown() const {
    return m_pStatus ? m_pStatus->chipText() : QString();   // 20261012 ZJH 返回状态行全文
}

// 20261031 ZJH 右栏全部标签的文字，逐行拼起来（用例核说明与结果）
QString PrecisionCheckPage::sideText() const {
    QStringList lst;  // 20261031 ZJH 收集的文字
    if (m_pSide) {    // 20261031 ZJH 右栏已建才有
        for (const QLabel* p : m_pSide->findChildren<QLabel*>()) lst << p->text();   // 20261012 ZJH 右栏全部标签
    }
    return lst.join(QLatin1Char('\n'));   // 20261012 ZJH 返回拼好的文字
}

// 20261031 ZJH 把当前工位的报告写到 strDir：成了记下目录与文件并提示，失败说原因
bool PrecisionCheckPage::exportTo(const QString& strDir) {
    if (!m_pCtl) return false;  // 20261031 ZJH 没有控制器：导不了
    QStringList lstFiles;       // 20261031 ZJH 写出的文件
    QString strErr;             // 20261031 ZJH 失败原因
    if (!m_pCtl->exportReport(strDir, &lstFiles, &strErr)) {  // 20261031 ZJH 交控制器写 Markdown 与 CSV，写不成就说原因
        m_pStatus->setChipText(strErr);                       // 20261031 ZJH 状态行说原因
        emit pageMessage(strErr, 2);  // 20261031 ZJH 底栏也说（错误级）
        return false;   // 20261012 ZJH 返回失败
    }
    m_strExportDir = strDir;          // 20261031 ZJH 记下这次的目录
    m_lstExported = lstFiles;         // 20261031 ZJH 记下这次的文件
    const QString strMsg = tr("报告已导出：%1").arg(lstFiles.join(tr("、")));  // 20261031 ZJH 列出写好的文件
    m_pStatus->setChipText(strMsg);   // 20261031 ZJH 状态行给出文件
    emit pageMessage(strMsg, 0);      // 20261031 ZJH 底栏也说（信息级）
    return true;   // 20261012 ZJH 返回写好
}

// 20261031 ZJH 点「导出报告」：不弹选目录框，直接写缺省报告目录
void PrecisionCheckPage::onExportClicked() {
    // 20261012 ZJH 不弹选目录框（D9）：写缺省报告目录，状态行给出完整路径
    if (m_pCtl) exportTo(m_pCtl->defaultReportDir());
}

}   // 20261012 ZJH namespace quartz::ui
