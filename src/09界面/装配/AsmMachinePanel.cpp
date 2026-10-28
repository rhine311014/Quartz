// 20261012 ZJH Q8 阶段板的「机台」页（见 AsmMachinePanel.h）
#include "AsmMachinePanel.h"
#include "UiMetrics.h"   // 20261028 ZJH P3-i（审核 V10）：边距 / 间隔取刻度令牌
#include "AsmMachineView.h"   // 示意视图
#include "ElidedChip.h"       // 会让路的 chip（摘要、文件名、悬停坐标）
#include "Theme.h"            // 主题令牌：状态行的语气色
#include "ThemedWidgets.h"    // 20261028 ZJH P3-h：机械手平台的说明收进 ⓘ（withInfoTip）
#include "WheelGuard.h"       // 20261012 ZJH Q8 评审 B-I2：没焦点的数值框不吃滚轮

#include <QApplication>       // 20261012 ZJH Q8 评审 B 次要 9：导入时的忙光标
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

constexpr int kSettingsWidth = 236;          // 20261012 ZJH 设置栏定宽（像素）
constexpr qint64 kRefreshMs = 1000;          // 20261012 ZJH 轮询里取示意的最短间隔
constexpr double kPlaceMaxMm = 100000.0;     // 20261012 ZJH 摆放与基座 |x|、|y| 上限（与 AsmMachineDef::validate 同口径）
constexpr double kDegMax = 360.0;            // 20261012 ZJH 转角 |θ| 上限
constexpr double kRobotMaxMm = 5000.0;       // 20261012 ZJH 外半径上限

// 20261012 ZJH 一个毫米 / 度的数值框
QDoubleSpinBox* makeSpin(QWidget* pParent, double dMin, double dMax, const QString& strSuffix, const QString& strTip) {
    auto* pSpin = new QDoubleSpinBox(pParent);        // 20261012 ZJH 数值框
    pSpin->setRange(dMin, dMax);                      // 20261012 ZJH 范围（越界的组合由钩子拒，这里只挡离谱的数）
    pSpin->setDecimals(kAsmMachineSpinDecimals);      // 20261012 ZJH 三位小数（与预填取整同一个常量）
    pSpin->setSingleStep(1.0);                        // 20261012 ZJH 箭头一步 1 mm / 1°（Q8 评审 B-I2：不开加速，按住箭头不连写一串审计）
    pSpin->setSuffix(strSuffix);                      // 20261012 ZJH 单位
    pSpin->setKeyboardTracking(false);                // 20261012 ZJH 只在回车 / 离开 / 点箭头时发 valueChanged（边输边写方案会写出半截数）
    pSpin->setFocusPolicy(Qt::StrongFocus);           // 20261012 ZJH Q8 评审 B-I2：滚轮不给焦点（缺省 WheelFocus 时守卫拦不住）
    pSpin->installEventFilter(new WheelGuard(pSpin)); // 20261012 ZJH 没焦点不吃滚轮，交给设置栏滚动
    pSpin->setToolTip(strTip);                        // 20261012 ZJH 说清是什么
    return pSpin;                                     // 20261012 ZJH 交回
}

// 20261012 ZJH 设置栏里的小标题
QLabel* makeHeading(QWidget* pParent, const QString& strText) {
    auto* pLabel = new QLabel(strText, pParent);   // 20261012 ZJH 标题
    QFont fontBold = pLabel->font();               // 20261012 ZJH 加粗
    fontBold.setBold(true);
    pLabel->setFont(fontBold);
    return pLabel;                                 // 20261012 ZJH 交回
}

// 20261012 ZJH Q8 评审 B-I1：正在输入（文字还没提交）——有焦点且框里的字不是值的写法。
// 回车 / 点箭头提交之后字就是值的写法：提交的那个框照样回填（被拒时回到方案里的值）
bool isEditing(const QDoubleSpinBox* pSpin) {
    return pSpin->hasFocus() && pSpin->cleanText() != pSpin->textFromValue(pSpin->value());
}

// 20261012 ZJH 回填一个数值框（bForce 假时跳过正在输入的那个：轮询不打断输入）
void fillSpin(QDoubleSpinBox* pSpin, double dValue, bool bForce) {
    if (!bForce && isEditing(pSpin)) return;   // 20261012 ZJH 正在输入：留着用户的字
    pSpin->setValue(dValue);
}

// 20261012 ZJH Q8 评审 B 次要 9：导入在界面线程同步读 DXF（大文件要一会儿）——这段时间给忙光标，出作用域一定还原
class BusyCursor {
public:
    BusyCursor() { QApplication::setOverrideCursor(Qt::WaitCursor); }   // 20261012 ZJH 换上忙光标
    ~BusyCursor() { QApplication::restoreOverrideCursor(); }            // 20261012 ZJH 还原
    BusyCursor(const BusyCursor&) = delete;
    BusyCursor& operator=(const BusyCursor&) = delete;
};

}  // namespace

AsmMachinePanel::AsmMachinePanel(QWidget* pParent) : QWidget(pParent) {
    auto* pRoot = new QHBoxLayout(this);   // 20261012 ZJH 左：摘要 + 视图；右：设置栏
    pRoot->setContentsMargins(0, 0, 0, 0);
    pRoot->setSpacing(uiTokens().nSpace2);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(6)
    // 20261012 ZJH 左边
    auto* pLeft = new QVBoxLayout();         // 20261012 ZJH 摘要行在上、视图在下
    pLeft->setSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(4)
    auto* pTop = new QHBoxLayout();          // 20261012 ZJH 摘要行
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
    // 20261012 ZJH 右边：定宽、可滚的设置栏（内容不把窗口撑高）
    auto* pScroll = new QScrollArea(this);
    pScroll->setWidgetResizable(true);                               // 20261012 ZJH 内容随栏宽
    pScroll->setFrameShape(QFrame::NoFrame);                         // 20261012 ZJH 不要边框
    pScroll->setFixedWidth(kSettingsWidth);                          // 20261012 ZJH 定宽
    pScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);   // 20261012 ZJH 只竖着滚
    auto* pSet = new QWidget(pScroll);                               // 20261012 ZJH 设置栏内容
    auto* pSetV = new QVBoxLayout(pSet);
    pSetV->setContentsMargins(hvMargins(uiTokens().nSpace1, 0));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(4, 0, 4, 0)
    pSetV->setSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(4)
    // 20261012 ZJH Q8 评审 B-I1：状态放在设置栏顶上（原在底部，常在可视区外）；同一句也交给阶段板提示行
    m_pStatus = new QLabel(pSet);
    m_pStatus->setWordWrap(true);                                    // 20261012 ZJH 长的原因折行
    m_pStatus->setTextInteractionFlags(Qt::TextSelectableByMouse);   // 20261012 ZJH 原因可选中复制
    pSetV->addWidget(m_pStatus);
    // 20261012 ZJH 工件外形
    pSetV->addWidget(makeHeading(pSet, QCoreApplication::translate("AsmMachinePanel", "工件外形（DXF）")));
    auto* pDxfBtns = new QHBoxLayout();   // 20261012 ZJH 导入 / 清除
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
    m_pFollow->setToolTip(QCoreApplication::translate("AsmMachinePanel", "勾上：DXF 原点放在目标 Mark 的质心（每次拍目标后跟着走）；不勾：用下面的 X / Y（取消时先填上此刻的质心，外形不跳）"));
    pSetV->addWidget(m_pFollow);
    auto* pDxfForm = new QFormLayout();   // 20261012 ZJH 摆放
    pDxfForm->setContentsMargins(0, 0, 0, 0);
    m_pDxfX = makeSpin(pSet, -kPlaceMaxMm, kPlaceMaxMm, QStringLiteral(" mm"),   // i18n: skip（单位）
                       QCoreApplication::translate("AsmMachinePanel", "DXF 原点放在机台系的 X（mm）；跟随目标 Mark 质心时不用"));
    m_pDxfY = makeSpin(pSet, -kPlaceMaxMm, kPlaceMaxMm, QStringLiteral(" mm"),   // i18n: skip（单位）
                       QCoreApplication::translate("AsmMachinePanel", "DXF 原点放在机台系的 Y（mm，向下为正）；跟随目标 Mark 质心时不用"));
    m_pDxfDeg = makeSpin(pSet, -kDegMax, kDegMax, QStringLiteral(" °"),          // i18n: skip（单位）
                         QCoreApplication::translate("AsmMachinePanel", "绕 DXF 原点转（度，顺时针为正）"));
    pDxfForm->addRow(QCoreApplication::translate("AsmMachinePanel", "X"), m_pDxfX);
    pDxfForm->addRow(QCoreApplication::translate("AsmMachinePanel", "Y"), m_pDxfY);
    pDxfForm->addRow(QCoreApplication::translate("AsmMachinePanel", "转角"), m_pDxfDeg);
    pSetV->addLayout(pDxfForm);
    // 20261012 ZJH 机械手范围
    pSetV->addSpacing(6);
    // 20261012 ZJH Q9a 评审 B-M4：这一栏是「旁边另有一台机械手」的示意，不拦下发——不叫「机械手工作范围」（术语表里那是下发会被拦的范围）
    // 20261028 ZJH P3-h（设计 §8，审核 V13）：机械手平台时那句说明收进小标题后面的 ⓘ（原来是这一栏下面一行常驻折行字，原字原样）；
    // ⓘ 只在机械手平台时露（同原来那行字），m_pRobotStageNote 就是它
    InfoTip* pRobotStageTip = nullptr;   // 20261028 ZJH withInfoTip 交回的 ⓘ
    pSetV->addWidget(withInfoTip(makeHeading(pSet, QCoreApplication::translate("AsmMachinePanel", "旁边的机械手（示意）")),
                                 QCoreApplication::translate("AsmMachinePanel", "机械手平台：工作范围按平台参数画（在装配向导第 1 步改；向导完成后暂时只能改方案）"),
                                 pSet, &pRobotStageTip));   // 20261028 ZJH 小标题 + ⓘ 一行摆进设置栏（交回 ⓘ）
    m_pRobot = new QCheckBox(QCoreApplication::translate("AsmMachinePanel", "显示"), pSet);
    m_pRobot->setToolTip(QCoreApplication::translate("AsmMachinePanel", "按基座与内、外半径画圆环（显示用：旁边另有一台机械手时；不拦下发）"));
    pSetV->addWidget(m_pRobot);
    // 20261012 ZJH Q9a 评审 B-M4 / B-M10：机械手平台时这一栏不用，栏下直接一行说明（原来只在悬停里）
    m_pRobotStageNote = pRobotStageTip;     // 20261028 ZJH P3-h：说明 = 小标题后面的 ⓘ（说明在它的 toolTip 里）
    m_pRobotStageNote->setVisible(false);   // 20261012 ZJH 机械手平台才露
    auto* pRobotForm = new QFormLayout();   // 20261012 ZJH 基座与半径
    pRobotForm->setContentsMargins(0, 0, 0, 0);
    m_pRobotX = makeSpin(pSet, -kPlaceMaxMm, kPlaceMaxMm, QStringLiteral(" mm"),   // i18n: skip（单位）
                         QCoreApplication::translate("AsmMachinePanel", "机械手基座在机台系的 X（mm）"));
    m_pRobotY = makeSpin(pSet, -kPlaceMaxMm, kPlaceMaxMm, QStringLiteral(" mm"),   // i18n: skip（单位）
                         QCoreApplication::translate("AsmMachinePanel", "机械手基座在机台系的 Y（mm，向下为正）"));
    // 20261012 ZJH Q8 评审 B-I3：是半径不是直径（样本上写「工作范围 Φ1000」要填 500）
    m_pRobotRMin = makeSpin(pSet, 0.0, kRobotMaxMm, QStringLiteral(" mm"),        // i18n: skip（单位）
                            QCoreApplication::translate("AsmMachinePanel", "工作范围的内半径（mm；0 = 实心圆）"));
    m_pRobotRMax = makeSpin(pSet, 0.0, kRobotMaxMm, QStringLiteral(" mm"),        // i18n: skip（单位）
                            QCoreApplication::translate("AsmMachinePanel", "工作范围的外半径（mm；样本上的 Φ 要除以 2）"));
    pRobotForm->addRow(QCoreApplication::translate("AsmMachinePanel", "基座 X"), m_pRobotX);
    pRobotForm->addRow(QCoreApplication::translate("AsmMachinePanel", "基座 Y"), m_pRobotY);
    pRobotForm->addRow(QCoreApplication::translate("AsmMachinePanel", "内半径"), m_pRobotRMin);
    pRobotForm->addRow(QCoreApplication::translate("AsmMachinePanel", "外半径"), m_pRobotRMax);
    pSetV->addLayout(pRobotForm);
    // 20261012 ZJH 说明
    pSetV->addSpacing(6);
    pSetV->addWidget(makeHeading(pSet, QCoreApplication::translate("AsmMachinePanel", "说明")));
    m_pNotes = new QLabel(pSet);
    m_pNotes->setWordWrap(true);                                    // 20261012 ZJH 折行
    m_pNotes->setTextInteractionFlags(Qt::TextSelectableByMouse);   // 20261012 ZJH 可选中复制
    pSetV->addWidget(m_pNotes);
    pSetV->addStretch(1);
    pScroll->setWidget(pSet);
    pRoot->addWidget(pScroll);
    // 20261012 ZJH 改了就生效：每个控件只改它那一项（Q8 评审 A 转 B）。数值框只在提交时发 valueChanged；勾选马上发
    connect(m_pDxfX, &QDoubleSpinBox::valueChanged, this, [this](double dValue) { editField([dValue](assembly::AsmMachineDef& machineEdit) { machineEdit.dDxfX = dValue; }); });
    connect(m_pDxfY, &QDoubleSpinBox::valueChanged, this, [this](double dValue) { editField([dValue](assembly::AsmMachineDef& machineEdit) { machineEdit.dDxfY = dValue; }); });
    connect(m_pDxfDeg, &QDoubleSpinBox::valueChanged, this, [this](double dValue) { editField([dValue](assembly::AsmMachineDef& machineEdit) { machineEdit.dDxfDeg = dValue; }); });
    connect(m_pRobotX, &QDoubleSpinBox::valueChanged, this, [this](double dValue) { editField([dValue](assembly::AsmMachineDef& machineEdit) { machineEdit.dRobotX = dValue; }); });
    connect(m_pRobotY, &QDoubleSpinBox::valueChanged, this, [this](double dValue) { editField([dValue](assembly::AsmMachineDef& machineEdit) { machineEdit.dRobotY = dValue; }); });
    connect(m_pRobotRMin, &QDoubleSpinBox::valueChanged, this, [this](double dValue) { editField([dValue](assembly::AsmMachineDef& machineEdit) { machineEdit.dRobotRMin = dValue; }); });
    connect(m_pRobotRMax, &QDoubleSpinBox::valueChanged, this, [this](double dValue) { editField([dValue](assembly::AsmMachineDef& machineEdit) { machineEdit.dRobotRMax = dValue; }); });
    connect(m_pRobot, &QCheckBox::toggled, this, [this](bool bOn) { editField([bOn](assembly::AsmMachineDef& machineEdit) { machineEdit.bRobot = bOn; }); });
    connect(m_pFollow, &QCheckBox::toggled, this, [this](bool bFollow) { onFollowToggled(bFollow); });
    connect(m_pImport, &QPushButton::clicked, this, [this] { onImportClicked(); });
    connect(m_pClear, &QPushButton::clicked, this, [this] { onClearDxf(); });
    connect(&Theme::instance(), &Theme::changed, this, [this] { applyStatusColor(); });   // 20261012 ZJH 换主题：状态色跟上
    fillSettings(true);   // 20261012 ZJH 缺省值
    applyStatusColor();   // 20261012 ZJH 状态先套一次颜色
    m_timer.start();      // 20261012 ZJH 开始计时（m_bDue 真：第一次轮询立刻取）
}

void AsmMachinePanel::setHooks(const AssemblyHooks& hooks) {
    m_hooks = hooks;   // 20261012 ZJH 换上
}

void AsmMachinePanel::setStation(const QString& strStation, const assembly::AssemblyDef& def) {
    const bool bNew = strStation != m_strStation;   // 20261012 ZJH 换了工位
    m_strStation = strStation;
    m_machine = def.machine;     // 20261012 ZJH 设置栏先按定义回填
    m_bRobotStage = def.stage.eKind == align::StageKind::Robot;   // 20261012 ZJH Q9a 机械手平台：机械手范围那一栏灰掉
    // 20261012 ZJH 换了工位：上一个工位的东西都作废
    if (bNew) {
        setStatus(QString(), false);                      // 20261012 ZJH 状态
        m_pView->setScene(assembly::AsmMachineScene());   // 20261012 ZJH 示意先清掉
        m_pView->fitAll();                                // 20261012 ZJH 新工位从适配看起
        // 20261012 ZJH Q8 评审 B 次要 2：摘要、说明、悬停坐标也清（不在屏上时不取，切回来之前不能还挂着上一个工位的字）
        m_pSummary->setChipText(QString());
        m_pNotes->setText(QString());
        m_pHover->setChipText(QString());
        m_bDue = true;                                    // 20261012 ZJH 下一次轮询不等 1 秒
    }
    fillSettings(bNew);           // 20261012 ZJH 换了工位强制回填（正在输入的是上一个工位的）；同一工位不打断输入
    if (isVisible()) refresh();   // 20261012 ZJH 不在屏上不取（切过来时立刻取一次）
}

void AsmMachinePanel::refresh() {
    m_timer.restart();   // 20261012 ZJH 记下这一次
    m_bDue = false;      // 20261012 ZJH 取过了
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
    // 20261012 ZJH 方案里的机台设置变了（别处改的、刚导入的）：设置栏跟上（不动正在输入的框）
    if (!m_strStation.isEmpty() && m_hooks.fnMachine && scene.machine != m_machine) {
        m_machine = scene.machine;
        fillSettings(false);
    }
}

void AsmMachinePanel::refreshIfDue() {
    if (m_bDue || m_timer.elapsed() >= kRefreshMs) refresh();   // 20261012 ZJH 至多每秒一次；换了工位不等
}

void AsmMachinePanel::fillSettings(bool bForce) {
    m_bFilling = true;   // 20261012 ZJH 程序化回填：不当成用户改
    const bool bHasDxf = !m_machine.strDxfFile.isEmpty();   // 20261012 ZJH 导入过工件外形
    m_pDxfName->setChipText(bHasDxf ? (m_machine.strDxfSource.isEmpty() ? m_machine.strDxfFile : m_machine.strDxfSource) : QCoreApplication::translate("AsmMachinePanel", "没导入"));
    m_pDxfName->setToolTip(bHasDxf ? QCoreApplication::translate("AsmMachinePanel", "工位数据目录里的「%1」").arg(m_machine.strDxfFile) : QString());   // 20261012 ZJH 拷进来叫什么
    m_pFollow->setChecked(m_machine.bDxfFollow);
    fillSpin(m_pDxfX, m_machine.dDxfX, bForce);
    fillSpin(m_pDxfY, m_machine.dDxfY, bForce);
    fillSpin(m_pDxfDeg, m_machine.dDxfDeg, bForce);
    m_pRobot->setChecked(m_machine.bRobot && !m_bRobotStage);   // 20261012 ZJH Q9a 评审 B-M4：机械手平台时不画它，就不显示成勾着
    fillSpin(m_pRobotX, m_machine.dRobotX, bForce);
    fillSpin(m_pRobotY, m_machine.dRobotY, bForce);
    fillSpin(m_pRobotRMin, m_machine.dRobotRMin, bForce);
    fillSpin(m_pRobotRMax, m_machine.dRobotRMax, bForce);
    // 20261012 ZJH 可用状态（Q8 评审 B 次要 9）：没导入工件外形时摆放各项灰掉（改了也看不到、却要写方案记审计）；
    // 跟随时 X / Y 不用；机械手范围关着时四个数不用
    m_pClear->setEnabled(bHasDxf);
    m_pFollow->setEnabled(bHasDxf);
    m_pDxfDeg->setEnabled(bHasDxf);
    m_pDxfX->setEnabled(bHasDxf && !m_machine.bDxfFollow);
    m_pDxfY->setEnabled(bHasDxf && !m_machine.bDxfFollow);
    // 20261012 ZJH Q9a 机械手平台：工作范围按平台参数画（裁定 Q9a-R7），这一栏整栏灰掉并说明在哪改
    m_pRobot->setEnabled(!m_bRobotStage);
    // 20261012 ZJH Q9a 评审 B-M10：说法对上入口（向导「完成」后回不到这个工位，原来说「在新建装配工位的向导里改」让人去找不存在的入口）
    m_pRobot->setToolTip(m_bRobotStage ? QCoreApplication::translate("AsmMachinePanel", "机械手平台：工作范围按平台参数画（在装配向导第 1 步改；向导完成后暂时只能改方案）")
                                       : QCoreApplication::translate("AsmMachinePanel", "按基座与内、外半径画圆环（显示用：旁边另有一台机械手时；不拦下发）"));
    m_pRobotStageNote->setVisible(m_bRobotStage);   // 20261012 ZJH 机械手平台：栏下说明
    for (QDoubleSpinBox* pSpin : {m_pRobotX, m_pRobotY, m_pRobotRMin, m_pRobotRMax}) pSpin->setEnabled(m_machine.bRobot && !m_bRobotStage);
    m_bFilling = false;   // 20261012 ZJH 回填完
}

assembly::AsmMachineDef AsmMachinePanel::shownSettings() const {
    assembly::AsmMachineDef machineShown = m_machine;   // 20261012 ZJH 从方案里那份起（文件名等设置栏不改的项），换上设置栏的值
    machineShown.bDxfFollow = m_pFollow->isChecked();
    machineShown.dDxfX = m_pDxfX->value();
    machineShown.dDxfY = m_pDxfY->value();
    machineShown.dDxfDeg = m_pDxfDeg->value();
    machineShown.bRobot = m_bRobotStage ? m_machine.bRobot : m_pRobot->isChecked();   // 20261012 ZJH Q9a 评审 B-M4：机械手平台时勾选框不作数（不悄悄改方案）
    machineShown.dRobotX = m_pRobotX->value();
    machineShown.dRobotY = m_pRobotY->value();
    machineShown.dRobotRMin = m_pRobotRMin->value();
    machineShown.dRobotRMax = m_pRobotRMax->value();
    return machineShown;   // 20261012 ZJH 交回
}

void AsmMachinePanel::editField(const std::function<void(assembly::AsmMachineDef&)>& fnEdit) {
    if (m_bFilling) return;   // 20261012 ZJH 程序化回填不算
    assembly::AsmMachineDef machineNew = m_machine;   // 20261012 ZJH 从方案里那份起：只改这一项（别的项不被数值框的范围 / 小数位改写）
    fnEdit(machineNew);
    if (machineNew == m_machine) return;   // 20261012 ZJH 没变：不写方案、不记审计
    applySettings(machineNew);
}

void AsmMachinePanel::onFollowToggled(bool bFollow) {
    if (m_bFilling) return;   // 20261012 ZJH 程序化回填不算
    assembly::AsmMachineDef machineNew = m_machine;   // 20261012 ZJH 只改跟随（取消时连带预填 X / Y）
    machineNew.bDxfFollow = bFollow;
    // 20261012 ZJH Q8 评审 B 次要 9：取消跟随时 X / Y 先填此刻的锚点（目标质心；还没有目标 Mark 时外形在原点，按显示的小数位取整），
    // 外形不跳到上次手填的位置
    if (!bFollow) {
        const align::Vec2 vAnchor = asmMachineUnfollowAnchor(m_pView->scene());   // 20261012 ZJH 纯函数（有用例）
        machineNew.dDxfX = vAnchor.dX;
        machineNew.dDxfY = vAnchor.dY;
    }
    if (machineNew == m_machine) return;   // 20261012 ZJH 没变
    applySettings(machineNew);
}

bool AsmMachinePanel::applySettings(const assembly::AsmMachineDef& machineNew) {
    // 20261012 ZJH 没接改设置的入口：说清楚，回到方案里的值
    if (!m_hooks.fnSetMachine) {
        setStatus(QCoreApplication::translate("AsmMachinePanel", "没接上：组合根没给改机台设置的入口"), true);
        fillSettings(true);
        return false;   // 20261012 ZJH 没改成
    }
    QString strErr;   // 20261012 ZJH 被拒的原因
    if (!m_hooks.fnSetMachine(m_strStation, machineNew, &strErr)) {
        setStatus(QCoreApplication::translate("AsmMachinePanel", "没改成：%1").arg(strErr), true);
        fillSettings(true);   // 20261012 ZJH Q8 评审 B-I1：强制回到方案里的值（有焦点的那个框也回）
        return false;         // 20261012 ZJH 没改成
    }
    m_machine = machineNew;   // 20261012 ZJH 方案里已是这份
    // 20261012 ZJH Q8 评审 B 次要 9：与位置表、向导同一个说法；只置脏不存盘，说清楚
    setStatus(QCoreApplication::translate("AsmMachinePanel", "已生效（记了审计；保存方案后落盘）"), false);
    fillSettings(false);
    refresh();       // 20261012 ZJH 立刻重画
    return true;     // 20261012 ZJH 改成了
}

bool AsmMachinePanel::importDxfFrom(const QString& strPath) {
    // 20261012 ZJH 没接导入入口：说清楚
    if (!m_hooks.fnImportDxf) {
        setStatus(QCoreApplication::translate("AsmMachinePanel", "没接上：组合根没给导入 DXF 的入口"), true);
        return false;
    }
    QString strErr;      // 20261012 ZJH 读不出 / 拷不进的原因
    bool bOk = false;    // 20261012 ZJH 导入成没成
    {
        const BusyCursor busy;   // 20261012 ZJH 读文件期间忙光标（出作用域还原）
        bOk = m_hooks.fnImportDxf(m_strStation, strPath, &strErr);
    }
    if (!bOk) {
        setStatus(QCoreApplication::translate("AsmMachinePanel", "没导入：%1").arg(strErr), true);
        return false;   // 20261012 ZJH 没导入
    }
    setStatus(QCoreApplication::translate("AsmMachinePanel", "已导入「%1」").arg(QFileInfo(strPath).fileName()), false);
    refresh();      // 20261012 ZJH 示意带回新的机台设置，设置栏跟着回填
    return true;    // 20261012 ZJH 导入成了
}

void AsmMachinePanel::onImportClicked() {
    const QString strPath = QFileDialog::getOpenFileName(this, QCoreApplication::translate("AsmMachinePanel", "导入工件外形"), QString(), QCoreApplication::translate("AsmMachinePanel", "DXF 图纸 (*.dxf)"));
    if (!strPath.isEmpty()) importDxfFrom(strPath);   // 20261012 ZJH 取消了不动
}

void AsmMachinePanel::onClearDxf() {
    assembly::AsmMachineDef machineNew = m_machine;   // 20261012 ZJH 只清工件外形（摆放留着）
    machineNew.strDxfFile.clear();
    machineNew.strDxfSource.clear();
    applySettings(machineNew);
}

void AsmMachinePanel::setStatus(const QString& strText, bool bError) {
    m_bStatusError = bError;   // 20261012 ZJH 记下语气
    m_pStatus->setText(strText);
    applyStatusColor();
    if (m_fnHint && !strText.isEmpty()) m_fnHint(strText, bError);   // 20261012 ZJH Q8 评审 B-I1：同一句交给宿主提示行（清空不报）
}

void AsmMachinePanel::applyStatusColor() {
    const ThemeTokens& t = Theme::instance().tokens();   // 20261012 ZJH 主题
    m_pStatus->setStyleSheet(QStringLiteral("color: %1;").arg((m_bStatusError ? t.colorNgText : t.colorTextDim).name()));   // i18n: skip（样式表）
}

QString AsmMachinePanel::statusText() const { return m_pStatus->text(); }      // 20261012 ZJH 状态全文
QString AsmMachinePanel::summaryText() const { return m_pSummary->chipText(); }  // 20261012 ZJH 摘要全文
QString AsmMachinePanel::notesText() const { return m_pNotes->text(); }        // 20261012 ZJH 说明全文
QString AsmMachinePanel::hoverText() const { return m_pHover->chipText(); }    // 20261012 ZJH 悬停坐标

}  // namespace quartz::ui
