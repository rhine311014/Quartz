// 20261012 ZJH Q8 阶段板的「机台」页（见 AsmMachinePanel.h）
#include "AsmMachinePanel.h"
#include "AsmMachineView.h"   // 示意视图
#include "ElidedChip.h"       // 会让路的 chip（摘要、文件名）
#include "Theme.h"            // 主题令牌：状态行的语气色

#include <QCheckBox>
#include <QCoreApplication>   // QCoreApplication::translate（本类没有 Q_OBJECT）
#include <QDoubleSpinBox>
#include <QFileDialog>        // 「导入 DXF…」选文件
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

namespace quartz::ui {

namespace {

constexpr int kSettingsWidth = 236;      // 20261012 ZJH 设置栏定宽（像素）
constexpr qint64 kRefreshMs = 1000;      // 20261012 ZJH 轮询里取示意的最短间隔

// 20261012 ZJH 一个毫米 / 度的数值框（只在回车 / 离开 / 点上下箭头时发 valueChanged：边输边写方案会写出半截数）
QDoubleSpinBox* makeSpin(QWidget* pParent, double dMin, double dMax, const QString& strSuffix) {
    auto* p = new QDoubleSpinBox(pParent);
    p->setRange(dMin, dMax);
    p->setDecimals(3);
    p->setSingleStep(1.0);
    p->setSuffix(strSuffix);
    p->setKeyboardTracking(false);
    p->setAccelerated(true);
    return p;
}

// 20261012 ZJH 设置栏里的小标题
QLabel* makeHeading(QWidget* pParent, const QString& strText) {
    auto* p = new QLabel(strText, pParent);
    QFont f = p->font();
    f.setBold(true);
    p->setFont(f);
    return p;
}

}  // namespace

AsmMachinePanel::AsmMachinePanel(QWidget* pParent) : QWidget(pParent) {
    auto* pRoot = new QHBoxLayout(this);   // 20261012 ZJH 左：摘要 + 视图；右：设置栏
    pRoot->setContentsMargins(0, 0, 0, 0);
    pRoot->setSpacing(6);
    // 20261012 ZJH 左边
    auto* pLeft = new QVBoxLayout();
    pLeft->setSpacing(4);
    auto* pTop = new QHBoxLayout();
    m_pSummary = new ElidedChip(this);                       // 20261012 ZJH 摘要（会让路）
    pTop->addWidget(m_pSummary, 1);
    m_pHover = new ElidedChip(this);                         // 20261012 ZJH 悬停坐标（会让路）
    m_pHover->setMinimumWidth(180);                          // 20261012 ZJH 「X −123.456  Y −123.456 mm」放得下（摘要先让）
    pTop->addWidget(m_pHover);
    m_pFit = new QPushButton(QCoreApplication::translate("AsmMachinePanel", "适配"), this);              // 20261012 ZJH 回到适配（同双击）
    m_pFit->setToolTip(QCoreApplication::translate("AsmMachinePanel", "把示意整个放进视图（同双击视图）"));
    pTop->addWidget(m_pFit);
    pLeft->addLayout(pTop);
    m_pView = new AsmMachineView(this);                      // 20261012 ZJH 示意
    pLeft->addWidget(m_pView, 1);
    pRoot->addLayout(pLeft, 1);
    connect(m_pFit, &QPushButton::clicked, this, [this] { m_pView->fitAll(); });
    m_pView->setHoverFn([this](const QString& strText) { m_pHover->setChipText(strText); });   // 20261012 ZJH 悬停坐标显示在摘要行右边
    // 20261012 ZJH 右边：定宽、可滚的设置栏
    auto* pScroll = new QScrollArea(this);
    pScroll->setWidgetResizable(true);
    pScroll->setFrameShape(QFrame::NoFrame);
    pScroll->setFixedWidth(kSettingsWidth);
    pScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto* pSet = new QWidget(pScroll);
    auto* pSetV = new QVBoxLayout(pSet);
    pSetV->setContentsMargins(4, 0, 4, 0);
    pSetV->setSpacing(4);
    // 20261012 ZJH 工件外形
    pSetV->addWidget(makeHeading(pSet, QCoreApplication::translate("AsmMachinePanel", "工件外形（DXF）")));
    auto* pDxfBtns = new QHBoxLayout();
    m_pImport = new QPushButton(QCoreApplication::translate("AsmMachinePanel", "导入 DXF…"), pSet);
    m_pImport->setToolTip(QCoreApplication::translate("AsmMachinePanel", "选一个 R12 格式的 DXF：读得出才拷进工位数据目录，原文件以后删了也不影响"));
    m_pClear = new QPushButton(QCoreApplication::translate("AsmMachinePanel", "清除"), pSet);
    m_pClear->setToolTip(QCoreApplication::translate("AsmMachinePanel", "不再画工件外形（拷进来的文件留着）"));
    pDxfBtns->addWidget(m_pImport, 1);
    pDxfBtns->addWidget(m_pClear);
    pSetV->addLayout(pDxfBtns);
    m_pDxfName = new ElidedChip(pSet);                       // 20261012 ZJH 文件名（会让路）
    pSetV->addWidget(m_pDxfName);
    m_pFollow = new QCheckBox(QCoreApplication::translate("AsmMachinePanel", "跟随目标 Mark 质心"), pSet);
    m_pFollow->setToolTip(QCoreApplication::translate("AsmMachinePanel", "勾上：DXF 原点放在目标 Mark 的质心（每次拍目标后跟着走）；不勾：用下面的 X / Y"));
    pSetV->addWidget(m_pFollow);
    auto* pDxfForm = new QFormLayout();
    pDxfForm->setContentsMargins(0, 0, 0, 0);
    m_pDxfX = makeSpin(pSet, -100000.0, 100000.0, QStringLiteral(" mm"));   // i18n: skip（单位）
    m_pDxfY = makeSpin(pSet, -100000.0, 100000.0, QStringLiteral(" mm"));   // i18n: skip（单位）
    m_pDxfDeg = makeSpin(pSet, -360.0, 360.0, QStringLiteral(" °"));        // i18n: skip（单位）
    pDxfForm->addRow(QCoreApplication::translate("AsmMachinePanel", "X"), m_pDxfX);
    pDxfForm->addRow(QCoreApplication::translate("AsmMachinePanel", "Y"), m_pDxfY);
    pDxfForm->addRow(QCoreApplication::translate("AsmMachinePanel", "转角"), m_pDxfDeg);
    pSetV->addLayout(pDxfForm);
    // 20261012 ZJH 机械手范围
    pSetV->addSpacing(6);
    pSetV->addWidget(makeHeading(pSet, QCoreApplication::translate("AsmMachinePanel", "机械手工作范围")));
    m_pRobot = new QCheckBox(QCoreApplication::translate("AsmMachinePanel", "显示"), pSet);
    m_pRobot->setToolTip(QCoreApplication::translate("AsmMachinePanel", "按基座与内外径画圆环（机械手的正式定义在 Q9 接入）"));
    pSetV->addWidget(m_pRobot);
    auto* pRobotForm = new QFormLayout();
    pRobotForm->setContentsMargins(0, 0, 0, 0);
    m_pRobotX = makeSpin(pSet, -100000.0, 100000.0, QStringLiteral(" mm"));   // i18n: skip（单位）
    m_pRobotY = makeSpin(pSet, -100000.0, 100000.0, QStringLiteral(" mm"));   // i18n: skip（单位）
    m_pRobotRMin = makeSpin(pSet, 0.0, 5000.0, QStringLiteral(" mm"));        // i18n: skip（单位）
    m_pRobotRMax = makeSpin(pSet, 0.0, 5000.0, QStringLiteral(" mm"));        // i18n: skip（单位）
    pRobotForm->addRow(QCoreApplication::translate("AsmMachinePanel", "基座 X"), m_pRobotX);
    pRobotForm->addRow(QCoreApplication::translate("AsmMachinePanel", "基座 Y"), m_pRobotY);
    pRobotForm->addRow(QCoreApplication::translate("AsmMachinePanel", "内径"), m_pRobotRMin);
    pRobotForm->addRow(QCoreApplication::translate("AsmMachinePanel", "外径"), m_pRobotRMax);
    pSetV->addLayout(pRobotForm);
    // 20261012 ZJH 状态与说明
    m_pStatus = new QLabel(pSet);
    m_pStatus->setWordWrap(true);
    pSetV->addWidget(m_pStatus);
    pSetV->addSpacing(6);
    pSetV->addWidget(makeHeading(pSet, QCoreApplication::translate("AsmMachinePanel", "说明")));
    m_pNotes = new QLabel(pSet);
    m_pNotes->setWordWrap(true);
    m_pNotes->setTextInteractionFlags(Qt::TextSelectableByMouse);
    pSetV->addWidget(m_pNotes);
    pSetV->addStretch(1);
    pScroll->setWidget(pSet);
    pRoot->addWidget(pScroll);
    // 20261012 ZJH 改了就生效：数值框只在提交时发 valueChanged；勾选马上发
    for (QDoubleSpinBox* p : {m_pDxfX, m_pDxfY, m_pDxfDeg, m_pRobotX, m_pRobotY, m_pRobotRMin, m_pRobotRMax}) {
        connect(p, &QDoubleSpinBox::valueChanged, this, [this] { onSettingsEdited(); });
    }
    for (QCheckBox* p : {m_pFollow, m_pRobot}) {
        connect(p, &QCheckBox::toggled, this, [this] { onSettingsEdited(); });
    }
    connect(m_pImport, &QPushButton::clicked, this, [this] { onImportClicked(); });
    connect(m_pClear, &QPushButton::clicked, this, [this] { onClearDxf(); });
    connect(&Theme::instance(), &Theme::changed, this, [this] { setStatus(m_pStatus->text(), m_bStatusError); });   // 20261012 ZJH 换主题：状态色跟上
    fillSettings();   // 20261012 ZJH 缺省值
    m_timer.start();
}

void AsmMachinePanel::setHooks(const AssemblyHooks& hooks) {
    m_hooks = hooks;   // 20261012 ZJH 换上
}

void AsmMachinePanel::setStation(const QString& strStation, const assembly::AssemblyDef& def) {
    const bool bNew = strStation != m_strStation;   // 20261012 ZJH 换了工位
    m_strStation = strStation;
    m_machine = def.machine;     // 20261012 ZJH 设置栏先按定义回填
    fillSettings();
    if (bNew) {
        setStatus(QString(), false);                      // 20261012 ZJH 上一个工位的状态作废
        m_pView->setScene(assembly::AsmMachineScene());   // 20261012 ZJH 旧工位的示意先清掉
        m_pView->fitAll();                                // 20261012 ZJH 新工位从适配看起
    }
    if (isVisible()) refresh();   // 20261012 ZJH 不在屏上不取（切过来时立刻取一次）
}

void AsmMachinePanel::refresh() {
    m_timer.restart();   // 20261012 ZJH 记下这一次
    assembly::AsmMachineScene scene;   // 20261012 ZJH 这一次的示意
    if (m_strStation.isEmpty()) {
        scene.lstNotes << QCoreApplication::translate("AsmMachinePanel", "没有选中装配工位");
    } else if (!m_hooks.fnMachine) {
        scene.lstNotes << QCoreApplication::translate("AsmMachinePanel", "没接上：组合根没给机台示意的入口");
    } else {
        scene = m_hooks.fnMachine(m_strStation);   // 20261012 ZJH 组合根现算（不阻塞）
    }
    m_pView->setScene(scene);
    m_pSummary->setChipText(asmMachineSummary(scene));   // 20261012 ZJH 摘要
    m_pNotes->setText(scene.lstNotes.isEmpty() ? QCoreApplication::translate("AsmMachinePanel", "（没有缺的）") : QStringLiteral("• ") + scene.lstNotes.join(QStringLiteral("\n• ")));   // i18n: skip（项目符号）
    // 20261012 ZJH 方案里的机台设置变了（别处改的、刚导入的）：设置栏跟上
    if (!m_strStation.isEmpty() && m_hooks.fnMachine && !(scene.machine == m_machine)) {
        m_machine = scene.machine;
        fillSettings();
    }
}

void AsmMachinePanel::refreshIfDue() {
    if (m_timer.elapsed() >= kRefreshMs) refresh();   // 20261012 ZJH 至多每秒一次
}

void AsmMachinePanel::fillSettings() {
    m_bFilling = true;   // 20261012 ZJH 程序化回填：不当成用户改
    const bool bHasDxf = !m_machine.strDxfFile.isEmpty();   // 20261012 ZJH 导入过工件外形
    m_pDxfName->setChipText(bHasDxf ? (m_machine.strDxfSource.isEmpty() ? m_machine.strDxfFile : m_machine.strDxfSource) : QCoreApplication::translate("AsmMachinePanel", "没导入"));
    m_pClear->setEnabled(bHasDxf);
    // 20261012 ZJH 正在输入的那个框不回填（不打断输入）
    auto setSpin = [](QDoubleSpinBox* p, double d) {
        if (!p->hasFocus()) p->setValue(d);
    };
    m_pFollow->setChecked(m_machine.bDxfFollow);
    setSpin(m_pDxfX, m_machine.dDxfX);
    setSpin(m_pDxfY, m_machine.dDxfY);
    setSpin(m_pDxfDeg, m_machine.dDxfDeg);
    m_pDxfX->setEnabled(!m_machine.bDxfFollow);   // 20261012 ZJH 跟随时 X / Y 不用
    m_pDxfY->setEnabled(!m_machine.bDxfFollow);
    m_pRobot->setChecked(m_machine.bRobot);
    setSpin(m_pRobotX, m_machine.dRobotX);
    setSpin(m_pRobotY, m_machine.dRobotY);
    setSpin(m_pRobotRMin, m_machine.dRobotRMin);
    setSpin(m_pRobotRMax, m_machine.dRobotRMax);
    for (QDoubleSpinBox* p : {m_pRobotX, m_pRobotY, m_pRobotRMin, m_pRobotRMax}) p->setEnabled(m_machine.bRobot);   // 20261012 ZJH 关着不用
    m_bFilling = false;
}

assembly::AsmMachineDef AsmMachinePanel::shownSettings() const {
    assembly::AsmMachineDef m = m_machine;   // 20261012 ZJH 从方案里那份起（文件名等设置栏不改的项），换上设置栏的值
    m.bDxfFollow = m_pFollow->isChecked();
    m.dDxfX = m_pDxfX->value();
    m.dDxfY = m_pDxfY->value();
    m.dDxfDeg = m_pDxfDeg->value();
    m.bRobot = m_pRobot->isChecked();
    m.dRobotX = m_pRobotX->value();
    m.dRobotY = m_pRobotY->value();
    m.dRobotRMin = m_pRobotRMin->value();
    m.dRobotRMax = m_pRobotRMax->value();
    return m;   // 20261012 ZJH 交回
}

void AsmMachinePanel::onSettingsEdited() {
    if (m_bFilling) return;   // 20261012 ZJH 程序化回填不算
    const assembly::AsmMachineDef m = shownSettings();   // 20261012 ZJH 设置栏拼出来的一份
    if (m == m_machine) return;   // 20261012 ZJH 没变：不写方案
    applySettings(m);
}

bool AsmMachinePanel::applySettings(const assembly::AsmMachineDef& m) {
    if (!m_hooks.fnSetMachine) {
        setStatus(QCoreApplication::translate("AsmMachinePanel", "没接上：组合根没给改机台设置的入口"), true);
        fillSettings();   // 20261012 ZJH 回到方案里的值
        return false;
    }
    QString strErr;   // 20261012 ZJH 被拒的原因
    if (!m_hooks.fnSetMachine(m_strStation, m, &strErr)) {
        setStatus(QCoreApplication::translate("AsmMachinePanel", "没改成：%1").arg(strErr), true);
        fillSettings();   // 20261012 ZJH 回到方案里的值
        return false;
    }
    m_machine = m;   // 20261012 ZJH 方案里已是这份
    setStatus(QCoreApplication::translate("AsmMachinePanel", "已改（写进方案，记了审计）"), false);
    fillSettings();
    refresh();       // 20261012 ZJH 立刻重画
    return true;
}

bool AsmMachinePanel::importDxfFrom(const QString& strPath) {
    if (!m_hooks.fnImportDxf) {
        setStatus(QCoreApplication::translate("AsmMachinePanel", "没接上：组合根没给导入 DXF 的入口"), true);
        return false;
    }
    QString strErr;   // 20261012 ZJH 读不出 / 拷不进的原因
    if (!m_hooks.fnImportDxf(m_strStation, strPath, &strErr)) {
        setStatus(QCoreApplication::translate("AsmMachinePanel", "没导入：%1").arg(strErr), true);
        return false;
    }
    setStatus(QCoreApplication::translate("AsmMachinePanel", "已导入「%1」").arg(QFileInfo(strPath).fileName()), false);
    refresh();   // 20261012 ZJH 示意带回新的机台设置，设置栏跟着回填
    return true;
}

void AsmMachinePanel::onImportClicked() {
    const QString strPath = QFileDialog::getOpenFileName(this, QCoreApplication::translate("AsmMachinePanel", "导入工件外形"), QString(), QCoreApplication::translate("AsmMachinePanel", "DXF 图纸 (*.dxf)"));
    if (!strPath.isEmpty()) importDxfFrom(strPath);   // 20261012 ZJH 取消了不动
}

void AsmMachinePanel::onClearDxf() {
    assembly::AsmMachineDef m = m_machine;   // 20261012 ZJH 只清工件外形（摆放留着）
    m.strDxfFile.clear();
    m.strDxfSource.clear();
    applySettings(m);
}

void AsmMachinePanel::setRobotFromUi(bool bOn, double dX, double dY, double dRMin, double dRMax) {
    // 20261012 ZJH 像用户那样：先填数（关着时框是灰的，先勾上）、最后一次性发一次改动
    m_bFilling = true;
    m_pRobot->setChecked(bOn);
    m_pRobotX->setValue(dX);
    m_pRobotY->setValue(dY);
    m_pRobotRMin->setValue(dRMin);
    m_pRobotRMax->setValue(dRMax);
    m_bFilling = false;
    onSettingsEdited();
}

void AsmMachinePanel::setStatus(const QString& strText, bool bError) {
    m_bStatusError = bError;   // 20261012 ZJH 记下语气
    m_pStatus->setText(strText);
    const ThemeTokens& t = Theme::instance().tokens();
    m_pStatus->setStyleSheet(QStringLiteral("color: %1;").arg((bError ? t.colorNgText : t.colorTextDim).name()));   // i18n: skip（样式表）
}

QString AsmMachinePanel::statusText() const { return m_pStatus->text(); }
QString AsmMachinePanel::summaryText() const { return m_pSummary->chipText(); }
QString AsmMachinePanel::notesText() const { return m_pNotes->text(); }
QString AsmMachinePanel::hoverText() const { return m_pHover->chipText(); }

}  // namespace quartz::ui
