// 20261011 ZJH Q2e-T6 调机态第三页「新建装配工位」向导（见头文件；20261026 ZJH P2-f2c 改五步；20261103 ZJH P5 改成对位工位调机的六步页）
#include "AsmWizardPage.h"

#include "AsmMarkCards.h"   // 20261104 ZJH P5-2 一排 Mark 卡
#include "AsmMarkChainBar.h"   // 20261109 ZJH 对位 Mark 工具链条
#include "AsmMarkChain.h"      // 20261109 ZJH 对位 Mark 工具链的纯逻辑（链上的工具、卡上的一句话）
#include "AsmLocatorUi.h"   // 20261105 ZJH P6-1 定位方式下拉的共用填法（七种；标定点三种匹配）
#include "AsmKeyParams.h"   // 20261104 ZJH P5-3 ④ 关键参数卡
#include "AsmInspectorRows.h"   // 20261104 ZJH P5-3 asmNodeDescription / asmValueText：卡上的说法与值
#include "UiMetrics.h"   // 20261028 ZJH P3-i（审核 V10）：边距 / 间隔取刻度令牌
#include "ThemedStyle.h"   // 20261028 ZJH P3-e（审核 V18）：烘进行内样式表的令牌色登记成跟主题（切主题重设）

#include "AsmCalibCore.h"    // 20261014 ZJH Q10b 评审 B-I4：asmCalibTargets（第 ② 步判门与走位同规则）
#include "AsmPlcCodec.h"     // 20261106 ZJH 现场简化 P4：PLC 整数倍率（范围、换算提示）
#include "AsmCreate.h"       // 20261013 ZJH Q9b 评审 B-M4：asmPairPoint（换回目标 / 对象补缺伴的点号）
#include "AsmStepCore.h"     // 20261026 ZJH P2-g3 asmMissingReference / asmReferenceFromLastShot：第 ③ 步设基准、试跑门
#include "AsmStepStrip.h"    // 20261103 ZJH P5 六步步骤条
#include "AsmRefPanel.h"     // 20261102 ZJH 第 2 刀 P1：第 ③ 步的基准面板（与检查器共用）
#include "AsmTrunk.h"        // assembly::positionStationName
#include "AsmTrunkRail.h"    // 20261103 ZJH P5 左栏对位主干
#include "ElidedChip.h"      // 会让路的状态行（原因可能很长：不撑宽窗口）
#include "Theme.h"           // 主题色令牌
#include "IconNames.h"       // 20261028 ZJH P3-b：图标名
#include "Icons.h"           // 20261028 ZJH P3-b：themedIcon
#include "ThemedWidgets.h"   // 20261028 ZJH P3-h：口径说明 / 步骤说明收进 ⓘ（InfoTip / withInfoTip）
#include "WheelGuard.h"      // 20261012 ZJH Q9a 评审 B-S1：没焦点的数值框、下拉、滑块不吃滚轮
#include "AppMode.h"         // 20261104 ZJH P5-4 评审 M1：改曝光只在调机态
#include "PermGuard.h"       // 20261104 ZJH P5-4 评审 M1：改曝光要「设备设置」权限
#include "PathExpand.h"      // 20261104 ZJH P5-5 abi::expandEnv：选文件框从图像源此刻的路径起

#include <QApplication>      // 20261012 ZJH Q9a 评审 B-I1：换工位时收回页内的焦点
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>   // 20261011 ZJH Q4-T6 UVW 连接点、允许转角
#include <QDateTime>
#include <QDir>          // 20261104 ZJH P5-5 路径按系统分隔符写
#include <QFileDialog>   // 20261104 ZJH P5-5 ① 卡上选图片文件夹 / 单张图片
#include <QFileInfo>     // 20261104 ZJH P5-5 起始目录
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QHideEvent>
#include <QSet>         // 20261103 ZJH P5 配成的点号去重
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStandardItemModel>
#include <QTableWidget>
#include <QPointer>   // 20261012 ZJH Q5 评审：一键调优交回时页面可能已经没了
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>

namespace quartz::ui {

namespace {

constexpr int kDebounceMs = 800;          // 20261011 ZJH 停手 0.8 s 应用（同拍照位置表）
constexpr int kPollMs = 200;              // 20261011 ZJH 轮询周期（同阶段板取状态）
constexpr int kDisarmMs = 3000;           // 20261011 ZJH 模板切换待确认 3 s 自清
constexpr int kFactsEveryTicks = 5;       // 20261103 ZJH P5 轮询每 5 跳（1 s）重算一次轻的事实（拍到没有、最近一次计算）
constexpr qint64 kTrialTimeoutMs = 30000;    // 20261011 ZJH 一发（示教 / 拾取）30 秒没回算超时（20261106 ZJH 试跑撤了，名字照旧）
// 20261107 ZJH ⑤ 触发来源 / 运动输出下拉末项「新建 PLC 通道…」的键（不是来源：选它 = 开框；带「+」不会撞上目录里的键）
constexpr const char* kNewPlcChoice = "+newPlcChannel";

// 20261011 ZJH 每一步一页包进滚动区：页面再长也不把窗口撑高撑宽（无边框全屏被撑出屏幕的老坑）
QScrollArea* wrapScroll(QWidget* pInner, QWidget* pParent) {
    auto* p = new QScrollArea(pParent);  // 20261031 ZJH 滚动区，挂在调用方给的父对象下（这里传的是页栈）
    p->setWidgetResizable(true);        // 20261011 ZJH 内容跟着视口宽
    p->setFrameShape(QFrame::NoFrame);  // 20261011 ZJH 不要框
    p->setWidget(pInner);               // 20261031 ZJH 内容交给滚动区接管
    return p;  // 20261031 ZJH 交回包好的滚动区
}

// 20261011 ZJH 一行说明（折行，不撑宽）
QLabel* noteLabel(const QString& strText, QWidget* pParent) {
    auto* p = new QLabel(strText, pParent);           // 20261031 ZJH 说明文字标签
    p->setWordWrap(true);  // 20261031 ZJH 长句折行，不撑宽
    bindThemedColor(p, &ThemeTokens::colorTextDim);   // i18n: skip（样式）；20261028 ZJH P3-e：登记成跟主题的行内样式（审核 V18）
    return p;              // 20261031 ZJH 交回建好的标签
}

// 20261011 ZJH 按状态级别取字色（0 普通 / 1 成功 / 2 警告 / 3 错误）
QColor levelColor(int nLevel) {
    const ThemeTokens& t = Theme::instance().tokens();  // 20261031 ZJH 当前主题的色令牌
    // 20261031 ZJH 按级别挑字色
    switch (nLevel) {
    case 1: return t.colorOkText;     // 20261011 ZJH 成功
    case 2: return t.colorWarnText;   // 20261011 ZJH 警告
    case 3: return t.colorNgText;     // 20261011 ZJH 错误
    default: return t.colorTextDim;   // 20261011 ZJH 普通
    }
}

// 20261011 ZJH 给会让路的状态行写字并上色（悬停看全文）
// 20261106 ZJH 现场走查（AlignSim：标定模板框歪了、又画了搜索框，走位第一步就「标定点1没有定位成功」）：标定走位拍照 / 定位失败时补一句去哪查
QString calibFailHint(const assembly::AsmCompletion& c) {
    if (c.eErr != assembly::AsmErr::CaptureFailed) return QString();   // 20261106 ZJH 别的错误码：原因自己说得清
    return QCoreApplication::translate("quartz::ui::AsmWizardPage", "——点下面标定模板卡的「训练」，在模板页点「测试」看找不找得到；画了搜索框的，框要罩住整个走位范围");
}

void setChip(ElidedChip* pChip, const QString& strText, int nLevel) {
    if (!pChip) return;  // 20261031 ZJH 还没建这一行就不写
    pChip->setChipText(strText);  // 20261031 ZJH 写字（放不下中间省略）
    pChip->setToolTip(strText);   // 20261031 ZJH 悬停看全文
    bindThemedStyle(pChip, [nLevel](const ThemeTokens&) { return QStringLiteral("color:%1;").arg(levelColor(nLevel).name()); });   // i18n: skip（样式）；20261028 ZJH P3-e：登记成跟主题的行内样式（审核 V18）
}

// 20261012 ZJH Q9a 评审 B-S1：数值框、下拉、滑块没焦点不吃滚轮——第 1 步整页在滚动区里，翻页时指针扫过就会改真机参数（Z、姿态、运动输出种类），
// 建过之后 0.8 秒自动生效。同 Q8 评审 B-I2 的机台页做法
void guardWheel(QWidget* pWidget) {
    pWidget->setFocusPolicy(Qt::StrongFocus);              // 20261012 ZJH 滚轮不给焦点（缺省 WheelFocus 时守卫拦不住）
    pWidget->installEventFilter(new WheelGuard(pWidget));  // 20261012 ZJH 没焦点的滚轮交给外层滚动区
}

// 20261012 ZJH Q9a 评审 B-I1：正在输入（字还没提交）——有焦点且框里的字不是值的写法（同 Q8 评审 B-I1 的机台页）
bool isEditing(const QDoubleSpinBox* pSpin) {
    return pSpin->hasFocus() && pSpin->cleanText() != pSpin->textFromValue(pSpin->value());  // 20261031 ZJH 有焦点且框里的字还不是值的写法 = 正在输入
}

// 20261014 ZJH Q10a 评审 B-M3：整数框同上
bool isEditing(const QSpinBox* pSpin) {
    // 20261014 ZJH QSpinBox::textFromValue 是受保护的：照它的缺省写法转（本地化数字，不显示千分位时去掉分隔符）
    QString strValue = pSpin->locale().toString(pSpin->value());
    if (!pSpin->isGroupSeparatorShown()) strValue.remove(pSpin->locale().groupSeparator());  // 20261031 ZJH 不显示千分位时也去掉分隔符
    return pSpin->hasFocus() && pSpin->cleanText() != strValue;  // 20261031 ZJH 有焦点且框里的字与值的写法不同 = 正在输入
}

// 20261012 ZJH 回填一个数值框：正在输入的那个跳过（停手生效后的读回、方案重铺不打断输入）
void fillSpin(QDoubleSpinBox* pSpin, double dValue) {
    if (isEditing(pSpin)) return;   // 20261012 ZJH 留着用户的字
    pSpin->setValue(dValue);        // 20261012 ZJH 回填
}

// 20261012 ZJH Q9a-T4 候选里挑一条：现在的是候选且不是要避开的就留着；否则第一条不是要避开的；都要避开就第一条（模型照收，原因行点名）
QString pickChannel(const QStringList& lst, const QString& strCur, const QString& strAvoid) {
    if (lst.contains(strCur) && (strAvoid.isEmpty() || strCur != strAvoid)) return strCur;   // 20261012 ZJH 留着
    for (const QString& strCand : lst) {  // 20261031 ZJH 依次看每条候选
        if (strAvoid.isEmpty() || strCand != strAvoid) return strCand;   // 20261012 ZJH 第一条能用的
    }
    return lst.value(0);   // 20261012 ZJH 只有要避开的那条（或没有 = 空）
}

}   // namespace

// 20261031 ZJH 构造：建整页，再建停手应用、模板自清、轮询三个定时器
AsmWizardPage::AsmWizardPage(QWidget* pParent) : QWidget(pParent) {
    buildUi();                        // 20261031 ZJH 先建各步页面与头尾
    m_pDebounce = new QTimer(this);   // 20261011 ZJH 停手定时器
    m_pDebounce->setSingleShot(true);     // 20261031 ZJH 只跑一次
    m_pDebounce->setInterval(kDebounceMs);  // 20261031 ZJH 0.8 秒
    connect(m_pDebounce, &QTimer::timeout, this, &AsmWizardPage::applyDraft);  // 20261031 ZJH 到点把草稿写进方案
    m_pTplDisarm = new QTimer(this);   // 20261013 ZJH Q9c 评审 B-I1 模板切换待确认自清
    m_pTplDisarm->setSingleShot(true);        // 20261031 ZJH 只跑一次
    m_pTplDisarm->setInterval(kDisarmMs);     // 20261031 ZJH 3 秒
    connect(m_pTplDisarm, &QTimer::timeout, this, [this] {  // 20261031 ZJH 到点退出模板切换的上膛
        disarmTemplateChip();                // 20261031 ZJH 清上膛的键并停定时器
        setChip(m_pTplNote, QString(), 0);   // 20261013 ZJH 「再点一次」作废
    });
    m_pLayoutDisarm = new QTimer(this);   // 20261107 ZJH S1 对位方式上膛自清（同模板芯片：3 秒没再选就作废）
    m_pLayoutDisarm->setSingleShot(true);     // 20261107 ZJH 只跑一次
    m_pLayoutDisarm->setInterval(kDisarmMs);  // 20261107 ZJH 3 秒
    connect(m_pLayoutDisarm, &QTimer::timeout, this, [this] {   // 20261107 ZJH 到点退出上膛
        m_strLayoutArmed.clear();             // 20261107 ZJH 没上膛
        setChip(m_pAlignNote, QString(), 0);  // 20261107 ZJH 「再选一次」作废
    });
    m_pPoll = new QTimer(this);   // 20261011 ZJH 轮询（上屏时才跑）
    m_pPoll->setInterval(kPollMs);           // 20261031 ZJH 200 ms 一次
    connect(m_pPoll, &QTimer::timeout, this, &AsmWizardPage::onPoll);  // 20261031 ZJH 每跳等完成或刷门
}

AsmWizardPage::~AsmWizardPage() = default;  // 20261031 ZJH 析构：子控件与定时器都挂在本页下，随本页一起删

// 20261031 ZJH 宿主给撤销步的两个函数：动手前取改前、做完登记一步（空 = 不登记）
void AsmWizardPage::setUndoStepFns(std::function<QByteArray()> fnBegin, std::function<void(const QString&, const QByteArray&)> fnEnd) {
    m_fnUndoBegin = std::move(fnBegin);   // 20261025 ZJH 宿主的取改前
    m_fnUndoEnd = std::move(fnEnd);       // 20261025 ZJH 宿主的登记
}

// 20261031 ZJH 撤销之前叫：停手里的草稿当场生效（20261103 ZJH P5：原第 2 步那块阶段板退了，工作台那块由宿主自己冲）
void AsmWizardPage::flushPendingForUndo() {
    if (m_bApplyPending && m_pDebounce && m_pDebounce->isActive()) {    // 20261025 ZJH 停手里的草稿：当场生效
        m_pDebounce->stop();   // 20261025 ZJH 定时器别再到点生效第二次
        applyDraft();          // 20261025 ZJH 当场生效（登记成一步）
    }
}

// 20261031 ZJH 组合根给钩子（为空的功能如实说没接上）
void AsmWizardPage::setHooks(AsmWizardHooks hooks) {
    m_hooks = std::move(hooks);   // 20261011 ZJH 记下（下次 enter 起用）
    if (m_pRefPanel) {            // 20261102 ZJH 第 2 刀 P1：基准面板要的三样从向导钩子里转交
        AsmRefPanelHooks rh;                        // 20261102 ZJH 面板钩子
        rh.fnVarsOf = m_hooks.fnVarsOf;             // 20261102 ZJH 此刻的引擎变量与它是谁的
        rh.fnSetReference = m_hooks.fnSetReference;   // 20261102 ZJH 设基准（运行画面包过撤销的那一份）
        rh.fnImageSize = m_hooks.fnImageSize;       // 20261102 ZJH 位置工位最近一帧的图幅
        m_pRefPanel->setHooks(rh);                  // 20261102 ZJH 交给面板
    }
    // 20261104 ZJH P5-4 接上了取帧才露「拍」与「全部位置一起拍」
    const bool bGrab = static_cast<bool>(m_hooks.fnGrabPosition);
    for (AsmMarkCards* pCards : {m_pShotCards, m_pCalibCards, m_pMarkCards}) {
        if (pCards) pCards->setGrabAvailable(bGrab);   // 20261104 ZJH 三排卡
    }
    if (m_pGrabAll) m_pGrabAll->setVisible(bGrab);     // 20261104 ZJH 「全部位置一起拍」
    syncExposureRow();                                 // 20261104 ZJH 曝光框露不露
}

// ============================================================================
// 摆
// ============================================================================

// 20261103 ZJH P5：步骤条在最上（P1 的步骤条行落地后由宿主挪走），下面原因行、提示行，再下面六页
void AsmWizardPage::buildUi() {
    setObjectName(QStringLiteral("asmStepsPage"));   // 20261103 ZJH 用例 / 截图按名字找
    auto* pRoot = new QVBoxLayout(this);     // 20261031 ZJH 整页竖排：步骤条、原因行、提示行、页栈
    pRoot->setContentsMargins(uniformMargins(uiTokens().nSpace2));   // 20261103 ZJH P5：嵌在三栏中间，边距比整页时窄一档
    pRoot->setSpacing(uiTokens().nSpace2);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(8)
    // ---- 20261103 ZJH 六步步骤条：点一步 = 去那一步（不按顺序锁，同原型）----
    m_pStrip = new AsmStepStrip(this);
    connect(m_pStrip, &AsmStepStrip::stepClicked, this, [this](AsmStep eStep) { goToStep(eStep); });
    pRoot->addWidget(m_pStrip);              // 20261103 ZJH 最上一行
    // ---- 原因行：草稿不合法、改动没生效时露（原第 1 步底下那一行；三页表单的改动都在这里说）----
    m_pProblem = new ElidedChip(this);
    m_pProblem->setObjectName(QStringLiteral("asmStepsProblem"));   // 20261103 ZJH 用例按名字找
    m_pProblem->hide();                      // 20261103 ZJH 缺省藏着
    pRoot->addWidget(m_pProblem);            // 20261103 ZJH 步骤条下面
    // ---- 提示行 ----
    m_pMsg = new ElidedChip(this);
    pRoot->addWidget(m_pMsg);                      // 20261031 ZJH 提示行加进整页
    // ---- 六页（下标 = AsmStep）----
    QWidget* pShots = nullptr;                     // 20261103 ZJH ① 拍照位置表单
    QWidget* pCalibForm = nullptr;                 // 20261103 ZJH ② 上半：运控平台表单
    QWidget* pPlc = nullptr;                       // 20261103 ZJH ⑤ PLC 指令表单
    buildFormPages(&pShots, &pCalibForm, &pPlc);   // 20261103 ZJH 原第 1 步那张大表单拆三页
    m_pPages = new QStackedWidget(this);
    m_pPages->addWidget(wrapScroll(pShots, m_pPages));                       // 20261103 ZJH ① 拍照位置
    m_pPages->addWidget(wrapScroll(buildCalibPage(pCalibForm), m_pPages));   // 20261103 ZJH ② 标定
    m_pPages->addWidget(wrapScroll(buildMarkPage(), m_pPages));              // 20261103 ZJH ③ 产品 Mark
    m_pPages->addWidget(wrapScroll(buildLoopPage(), m_pPages));              // 20261103 ZJH ④ 闭环试对
    m_pPages->addWidget(wrapScroll(pPlc, m_pPages));                         // 20261103 ZJH ⑤ PLC 指令
    m_pPages->addWidget(wrapScroll(buildRunPage(), m_pPages));               // 20261103 ZJH ⑥ 运行
    pRoot->addWidget(m_pPages, 1);  // 20261031 ZJH 页栈吃满余下的高
}

AsmTrunkRail* AsmWizardPage::trunkRail() const { return m_pRail.data(); }   // 20261103 ZJH 交给本页的那块主干栏
AsmStepStrip* AsmWizardPage::stepStrip() const { return m_pStrip.data(); }   // 20261104 ZJH P5-3 本页建的六步步骤条（宿主挂进顶栏后归顶栏所有，没了 = 空）

// 20261103 ZJH P5：交给本页驱动的左栏对位主干（点卡片 = 去那一步）
void AsmWizardPage::setTrunkRail(AsmTrunkRail* pRail) {
    if (m_pRail == pRail) return;                 // 20261103 ZJH 同一块：不重接
    if (m_pRail) disconnect(m_pRail, nullptr, this, nullptr);   // 20261103 ZJH 旧的断开
    m_pRail = pRail;                              // 20261103 ZJH 记下
    if (!pRail) return;                           // 20261103 ZJH 给空 = 不驱动
    connect(pRail, &AsmTrunkRail::cardClicked, this, [this](AsmTrunkCard, AsmStep eStep) { goToStep(eStep); });   // 20261103 ZJH 点卡片去那一步（选中框主干栏自己留着）
    syncStrip();                                  // 20261103 ZJH 按此刻的事实刷一次
}

// 20261103 ZJH P5：原第 1 步那张两列表单（标签 / 控件）拆到三页——① 拍照位置（工艺模板、拍照位置、相机同步、采集序列）、
// ② 标定上半（运控平台、UVW / 机械手参数）、⑤ PLC 指令（触发来源、机器人请求、数字 I/O、运动输出及其协议）。
// 控件与接线照旧，只换摆在哪一页；工位名不在这里了（「加工位」框里起名，建好后不改，同原来建过之后只读）
void AsmWizardPage::buildFormPages(QWidget** ppShots, QWidget** ppCalibForm, QWidget** ppPlc) {
    // 20261103 ZJH 一页两列网格（照原型 120 px 标签列）
    struct Form {
        QWidget* pPage = nullptr;      // 20261103 ZJH 这一页（由滚动区接管）
        QGridLayout* pGrid = nullptr;  // 20261103 ZJH 两列网格：左标签、右控件
        int nRow = 0;                  // 20261103 ZJH 下一行的行号
    };
    // 20261103 ZJH 建一页空表单
    auto makeForm = [] {
        Form f;                                      // 20261103 ZJH 这一页
        f.pPage = new QWidget();                     // 20261103 ZJH 页（交给滚动区接管）
        f.pPage->setMaximumWidth(1080);              // 20261011 ZJH 表单限宽（整屏铺开太散）；滚动区里靠左
        f.pGrid = new QGridLayout(f.pPage);          // 20261031 ZJH 两列网格：左标签、右控件
        f.pGrid->setColumnMinimumWidth(0, 96);       // 20261031 ZJH 标签列至少这么宽
        f.pGrid->setColumnStretch(1, 1);             // 20261031 ZJH 控件列吃满余下的宽
        return f;                                    // 20261103 ZJH 交回
    };
    Form fShots = makeForm();   // 20261103 ZJH ① 拍照位置
    Form fCalib = makeForm();   // 20261103 ZJH ② 标定上半：运控平台
    Form fPlc = makeForm();     // 20261103 ZJH ⑤ PLC 指令
    Form* pCur = &fShots;       // 20261103 ZJH 正在往哪一页摆（下面按段切）
    QWidget* pPage = fShots.pPage;   // 20261103 ZJH 建控件时的父对象（摆进别的页的网格时 addWidget 自动换父）
    // 20261011 ZJH 一行「标签 | 控件」，摆进正在摆的那一页
    auto addRow = [&](const QString& strLabel, QWidget* pField) {
        auto* pLbl = new QLabel(strLabel, pCur->pPage);    // 20261031 ZJH 行标签
        pLbl->setAlignment(Qt::AlignLeft | Qt::AlignTop);  // 20261031 ZJH 左上对齐
        pCur->pGrid->addWidget(pLbl, pCur->nRow, 0);       // 20261031 ZJH 第 0 列：标签
        pCur->pGrid->addWidget(pField, pCur->nRow, 1);     // 20261031 ZJH 第 1 列：控件
        ++pCur->nRow;  // 20261031 ZJH 行号下移，后面的行排在它下面
    };
    // 20261011 ZJH 一行横排的容器
    auto hbox = [&pCur](QHBoxLayout** ppLay) {
        auto* w = new QWidget(pCur->pPage);  // 20261031 ZJH 容器
        auto* l = new QHBoxLayout(w);  // 20261031 ZJH 横排
        l->setContentsMargins(0, 0, 0, 0);  // 20261031 ZJH 不留边
        *ppLay = l;                    // 20261031 ZJH 横排交给调用方往里加
        return w;                      // 20261031 ZJH 交回容器
    };
// ---- 工艺模板（芯片）----
    QHBoxLayout* pTplLay = nullptr;
    QWidget* pTpl = hbox(&pTplLay);  // 20261031 ZJH 这一行的容器
    // 20261013 ZJH Q9c-T6 四个芯片：引导对位 / 贴装互斥（核心），拾取、复检叠加；按下与能不能点由 syncTemplateChips 按草稿摆
    for (const assembly::AsmChoice& c : assembly::asmTemplateChoices()) {
        auto* b = new QPushButton(c.strLabel, pTpl);              // 20261031 ZJH 一颗芯片
        b->setCheckable(true);  // 20261031 ZJH 可按下
        b->setProperty("choiceId", c.strId);                      // 20261031 ZJH 记下模板键
        b->setObjectName(QStringLiteral("tplChip_") + c.strId);   // 20261013 ZJH 界面用例按名找
        connect(b, &QPushButton::clicked, this, [this, b](bool bChecked) { onTemplateChip(b->property("choiceId").toString(), bChecked); });  // 20261031 ZJH 点了按模板规则改草稿（会删位置工位的先上膛）
        pTplLay->addWidget(b);           // 20261031 ZJH 摆进这一行
        m_vecTplBtn << b;                // 20261031 ZJH 记下
    }
    m_pTplNote = new ElidedChip(pTpl);   // 20261013 ZJH Q9c 评审 B-I1：建好之后会删位置工位的切换在这里说清楚、等第二下（会让路，不撑宽）
    pTplLay->addWidget(m_pTplNote, 1);   // 20261031 ZJH 吃满余下的宽
    addRow(tr("工艺模板"), pTpl);            // 20261031 ZJH 进表单
    pCur = &fCalib;   // 20261103 ZJH P5：运控平台那几行进 ② 标定
    // ---- 运控平台 + 轴向 ----
    QHBoxLayout* pPlatLay = nullptr;
    QWidget* pPlat = hbox(&pPlatLay);    // 20261031 ZJH 这一行的容器
    for (const assembly::AsmChoice& c : assembly::asmPlatformChoices()) {  // 20261031 ZJH 每种平台一颗
        auto* b = new QPushButton(c.strLabel, pPlat);                      // 20261031 ZJH 平台按钮
        b->setCheckable(true);           // 20261031 ZJH 可按下（单选由 syncPlatform 摆）
        b->setProperty("choiceId", c.strId);                 // 20261011 ZJH Q4-T6 按键找平台
        b->setChecked(c.strId == QStringLiteral("xyd"));     // 20261031 ZJH 缺省按下 XYθ
        if (!c.bAvailable) {             // 20261031 ZJH 这个版本还不支持的平台
            b->setEnabled(false);        // 20261031 ZJH 灰着
            b->setToolTip(c.strWhyNot);  // 20261031 ZJH 悬停说出处
        } else {  // 20261031 ZJH 能选的平台
            const QString strId = c.strId;  // 20261031 ZJH 这颗的平台键
            connect(b, &QPushButton::clicked, this, [this, strId] { onPlatformClicked(strId); });   // 20261011 ZJH Q4-T6 换平台（按下态在 syncPlatform 里按模型摆）
        }
        pPlatLay->addWidget(b);             // 20261031 ZJH 摆进这一行
        m_vecPlatBtn << b;                  // 20261031 ZJH 记下
    }
    pPlatLay->addSpacing(16);               // 20261031 ZJH 与轴向按钮之间空一段
    m_pSignLbl = new QLabel(tr("轴向"), pPlat);  // 20261031 ZJH 「轴向」两个字
    pPlatLay->addWidget(m_pSignLbl);           // 20261031 ZJH 摆进这一行
    for (int a = 0; a < 3; ++a) {              // 20261031 ZJH 三颗轴向按钮
        m_pSignBtn[a] = new QPushButton(pPlat);  // 20261031 ZJH 字由 syncSignButtons 写
        m_pSignBtn[a]->setToolTip(tr("平台这根轴的方向：点一下换 + / −（标定走位与运动输出按它换算）"));   // 20261031 ZJH 悬停说明点了会怎样
        connect(m_pSignBtn[a], &QPushButton::clicked, this, [this, a] {        // 20261031 ZJH 点了：这根轴的方向反过来
            // 20261011 ZJH Q4-T6 θXY：物理轴向；20261012 ZJH Q9a 机械手：控制器方向——按平台取显示的那一份
            const align::AxisSign s = m_model.shownSign();                     // 20261011 ZJH 此刻的轴向
            const int nCur = a == 0 ? s.nX : (a == 1 ? s.nY : s.nD);      // 20261011 ZJH 这根轴
            m_model.setSign(a, -nCur);                                    // 20261011 ZJH 反过来
            syncSignButtons();                                            // 20261011 ZJH 只改三颗按钮的字（按钮自己不删）
            onDraftChanged();  // 20261031 ZJH 草稿改了：原因行跟上，建过就起停手定时器
        });
        pPlatLay->addWidget(m_pSignBtn[a]);  // 20261031 ZJH 摆进这一行
    }
    pPlatLay->addStretch(1);                 // 20261031 ZJH 靠左
    addRow(tr("运控平台"), pPlat);               // 20261031 ZJH 进表单
    // ---- 20261011 ZJH Q4-T6 UVW 参数（只在 UVW 时露）：构型、滑块、允许转角；各轴连接点（mm，相对旋转中心、Y 向上）与方向 ----
    m_pUvwLbl = new QLabel(tr("UVW 参数"), pPage);
    m_pUvwLbl->setAlignment(Qt::AlignLeft | Qt::AlignTop);  // 20261031 ZJH 左上对齐
    m_pUvwBox = new QWidget(pPage);  // 20261031 ZJH UVW 参数区容器
    {
        auto* pV = new QVBoxLayout(m_pUvwBox);              // 20261031 ZJH 竖排：构型一行、轴表
        pV->setContentsMargins(0, 0, 0, 0);                 // 20261031 ZJH 不留边
        auto* pTop = new QHBoxLayout();                     // 20261031 ZJH 第一行：构型、滑块、允许转角
        m_pUvwLayout = new QComboBox(m_pUvwBox);            // 20261031 ZJH 构型下拉
        m_pUvwLayout->addItem(tr("X1X2Y（两根 X 一根 Y）"), static_cast<int>(align::UvwLayout::X1X2Y));  // 20261031 ZJH 两根 X 一根 Y
        m_pUvwLayout->addItem(tr("XY1Y2（一根 X 两根 Y）"), static_cast<int>(align::UvwLayout::XY1Y2));  // 20261031 ZJH 一根 X 两根 Y
        m_pUvwLayout->addItem(tr("X1X2Y1Y2（四轴）"), static_cast<int>(align::UvwLayout::X1X2Y1Y2));   // 20261031 ZJH 四轴
        m_pUvwLayout->setToolTip(tr("UVW 构型：换构型时各轴连接点回这个构型的缺省值"));  // 20261031 ZJH 悬停说明换构型的后果
        connect(m_pUvwLayout, &QComboBox::currentIndexChanged, this, [this](int) {                 // 20261031 ZJH 换了构型
            if (m_bSyncing) return;  // 20261031 ZJH 程序化摆时不算
            m_model.setUvwLayout(static_cast<align::UvwLayout>(m_pUvwLayout->currentData().toInt()));  // 20261031 ZJH 写进草稿（连接点回缺省）
            syncPlatform();   // 20261011 ZJH 只改字与值、显隐第 4 根（下拉自己不删）
            syncMotionRow();  // 20261014 ZJH Q11a 评审 B-m3：三轴 / 四轴之间换，周期交换说明里的地址范围与实轴顺序跟上
            onDraftChanged();  // 20261031 ZJH 草稿改了：原因行跟上，建过就起停手定时器
        });
        m_pUvwSlider = new QComboBox(m_pUvwBox);  // 20261031 ZJH 滑块形式下拉（固定滑块 / 移动滑块）
        m_pUvwSlider->addItem(tr("固定滑块"), static_cast<int>(align::UvwSlider::Fixed));  // 20261031 ZJH 固定滑块
        m_pUvwSlider->addItem(tr("移动滑块"), static_cast<int>(align::UvwSlider::Moving));  // 20261031 ZJH 移动滑块
        m_pUvwSlider->setToolTip(tr("固定滑块：转动副在滑座上（常见）；移动滑块：转动副在台面上"));                  // 20261031 ZJH 悬停说明两种滑块
        connect(m_pUvwSlider, &QComboBox::currentIndexChanged, this, [this](int) {      // 20261031 ZJH 换了滑块
            if (m_bSyncing) return;  // 20261031 ZJH 程序化摆时不算
            m_model.setUvwSlider(static_cast<align::UvwSlider>(m_pUvwSlider->currentData().toInt()));  // 20261031 ZJH 写进草稿
            onDraftChanged();        // 20261031 ZJH 草稿改了：原因行跟上，建过就起停手定时器
        });
        m_pUvwMaxDeg = new QDoubleSpinBox(m_pUvwBox);  // 20261031 ZJH 允许转角框
        m_pUvwMaxDeg->setRange(0.1, 45.0);             // 20261031 ZJH 0.1 到 45 度
        m_pUvwMaxDeg->setDecimals(1);                  // 20261031 ZJH 一位小数
        m_pUvwMaxDeg->setPrefix(tr("允许转角 ±"));          // 20261031 ZJH 前缀
        m_pUvwMaxDeg->setSuffix(QStringLiteral("°"));   // i18n: skip（单位）
        m_pUvwMaxDeg->setToolTip(tr("平台最多转这么多度：超出就不下发（防 tan / sec 发散的奇点）"));  // 20261031 ZJH 悬停说明超出就不下发
        m_pUvwMaxDeg->setKeyboardTracking(false);   // 20261012 ZJH Q4 评审 B-7：回车 / 离焦才算一次改动（边打字边生效会按半截数整份重装）
        connect(m_pUvwMaxDeg, &QDoubleSpinBox::valueChanged, this, [this](double d) {  // 20261031 ZJH 改了允许转角
            if (m_bSyncing) return;                 // 20261031 ZJH 程序化摆时不算
            m_model.setUvwMaxDeg(d);                // 20261031 ZJH 写进草稿
            onDraftChanged();                       // 20261031 ZJH 草稿改了：原因行跟上，建过就起停手定时器
        });
        pTop->addWidget(m_pUvwLayout);              // 20261031 ZJH 构型
        pTop->addWidget(m_pUvwSlider);              // 20261031 ZJH 滑块
        pTop->addWidget(m_pUvwMaxDeg);              // 20261031 ZJH 允许转角
        // 20261028 ZJH P3-h（设计 §8，审核 V13）：连接点口径的说明收进这一行末尾的 ⓘ（原来是轴表下面一行常驻折行字，原字原样）
        pTop->addWidget(new InfoTip(tr("连接点相对旋转中心、Y 向上（BV 口径）；求解在虚拟 XYθ 里做，下发前逆解成各轴"), m_pUvwBox), 0, Qt::AlignVCenter);
        pTop->addStretch(1);                        // 20261031 ZJH 靠左
        pV->addLayout(pTop);                        // 20261031 ZJH 第一行加进参数区
        auto* pAxes = new QGridLayout();            // 20261031 ZJH 轴表：轴名、连接点 x、y、方向
        pAxes->addWidget(new QLabel(tr("轴"), m_pUvwBox), 0, 0);  // 20261031 ZJH 表头：轴
        pAxes->addWidget(new QLabel(tr("连接点 x"), m_pUvwBox), 0, 1);  // 20261031 ZJH 表头：连接点 x
        pAxes->addWidget(new QLabel(tr("连接点 y"), m_pUvwBox), 0, 2);  // 20261031 ZJH 表头：连接点 y
        pAxes->addWidget(new QLabel(tr("方向"), m_pUvwBox), 0, 3);     // 20261031 ZJH 表头：方向
        for (int a = 0; a < align::kStageAxisMax; ++a) {             // 20261031 ZJH 最多 4 根轴逐根建
            m_pUvwAxisName[a] = new QLabel(m_pUvwBox);               // 20261031 ZJH 轴名（syncPlatform 写）
            auto mkSpin = [this]() {  // 20261031 ZJH 建一个连接点数框
                auto* p = new QDoubleSpinBox(m_pUvwBox);             // 20261031 ZJH 数框
                p->setRange(-2000.0, 2000.0);                        // 20261031 ZJH 正负 2000 mm
                p->setDecimals(3);                     // 20261031 ZJH 三位小数
                p->setSuffix(QStringLiteral(" mm"));   // i18n: skip（单位）
                p->setKeyboardTracking(false);         // 20261012 ZJH Q4 评审 B-7：回车 / 离焦才算一次改动
                return p;  // 20261031 ZJH 交回
            };
            m_pUvwAxisX[a] = mkSpin();                 // 20261031 ZJH 连接点 x
            m_pUvwAxisY[a] = mkSpin();                 // 20261031 ZJH 连接点 y
            m_pUvwAxisSign[a] = new QPushButton(m_pUvwBox);  // 20261031 ZJH 方向按钮
            m_pUvwAxisSign[a]->setToolTip(tr("这根轴的方向 σ：点一下换 + / −（轴的正向与算法方向相反时选 −）"));  // 20261031 ZJH 悬停说明点了会怎样
            // 20261011 ZJH 一根轴的连接点写进模型。20261012 ZJH Q4 评审 B-7：只写改的那一格——另一格框里是显示值（3 位小数、±2000 夹住），
            // 一并写回会把方案里更精的值改掉
            auto push = [this, a](bool bX, double dValue) {
                if (m_bSyncing) return;  // 20261031 ZJH 程序化摆时不算
                const align::UvwAxis& ax = m_model.def().stage.uvw.arrAxis[static_cast<std::size_t>(a)];   // 20261012 ZJH 模型里现行的这根轴
                m_model.setUvwAxis(a, bX ? dValue : ax.vLink.dX, bX ? ax.vLink.dY : dValue, ax.nSigma);    // 20261031 ZJH 只换改的那一格，方向不变
                onDraftChanged();        // 20261031 ZJH 草稿改了：原因行跟上，建过就起停手定时器
            };
            connect(m_pUvwAxisX[a], &QDoubleSpinBox::valueChanged, this, [push](double d) { push(true, d); });  // 20261031 ZJH 改了 x
            connect(m_pUvwAxisY[a], &QDoubleSpinBox::valueChanged, this, [push](double d) { push(false, d); });  // 20261031 ZJH 改了 y
            connect(m_pUvwAxisSign[a], &QPushButton::clicked, this, [this, a] {  // 20261031 ZJH 点了方向：反过来
                const align::UvwAxis& ax = m_model.def().stage.uvw.arrAxis[static_cast<std::size_t>(a)];         // 20261031 ZJH 草稿里这根轴
                m_model.setUvwAxis(a, ax.vLink.dX, ax.vLink.dY, -ax.nSigma);   // 20261011 ZJH 反过来
                syncPlatform();   // 20261011 ZJH 只改按钮的字（按钮自己不删）
                onDraftChanged();  // 20261031 ZJH 草稿改了：原因行跟上，建过就起停手定时器
            });
            pAxes->addWidget(m_pUvwAxisName[a], a + 1, 0);  // 20261031 ZJH 第 a+1 行：轴名
            pAxes->addWidget(m_pUvwAxisX[a], a + 1, 1);     // 20261031 ZJH 连接点 x
            pAxes->addWidget(m_pUvwAxisY[a], a + 1, 2);     // 20261031 ZJH 连接点 y
            pAxes->addWidget(m_pUvwAxisSign[a], a + 1, 3);  // 20261031 ZJH 方向
        }
        pAxes->setColumnStretch(4, 1);                      // 20261031 ZJH 末列吃余下的宽，表靠左
        pV->addLayout(pAxes);  // 20261031 ZJH 轴表加进参数区
        // 20261028 ZJH P3-h：原来轴表下面这行口径说明挪到上面一行末尾的 ⓘ
    }
    pCur->pGrid->addWidget(m_pUvwLbl, pCur->nRow, 0);  // 20261031 ZJH 第 0 列：行标签
    pCur->pGrid->addWidget(m_pUvwBox, pCur->nRow, 1);  // 20261031 ZJH 第 1 列：参数区
    ++pCur->nRow;  // 20261031 ZJH 行号下移，后面的行排在它下面
    // ---- 20261012 ZJH Q9a-T1 机械手参数（只在机械手时露）：基座（控制器坐标）、工作范围（TCP 到基座的平面距离）----
    m_pRobotLbl = new QLabel(tr("机械手参数"), pPage);
    m_pRobotLbl->setAlignment(Qt::AlignLeft | Qt::AlignTop);  // 20261031 ZJH 左上对齐
    m_pRobotBox = new QWidget(pPage);              // 20261031 ZJH 机械手参数区容器
    {
        auto* pV = new QVBoxLayout(m_pRobotBox);   // 20261012 ZJH 一行数 + 一行说明
        pV->setContentsMargins(0, 0, 0, 0);        // 20261031 ZJH 不留边
        auto* pRow = new QHBoxLayout();            // 20261031 ZJH 一行四个数
        // 20261012 ZJH 一个毫米数值框（回车 / 离焦才算一次改动：边打字边生效会按半截数整份重装）
        auto mkSpin = [this](const QString& strPrefix, double dMin, double dMax, const QString& strTip) {
            auto* p = new QDoubleSpinBox(m_pRobotBox);  // 20261031 ZJH 数框
            p->setRange(dMin, dMax);                    // 20261031 ZJH 范围由调用方给
            p->setDecimals(3);                     // 20261031 ZJH 三位小数
            p->setPrefix(strPrefix);               // 20261031 ZJH 前缀写字段名
            p->setSuffix(QStringLiteral(" mm"));   // i18n: skip（单位）
            p->setKeyboardTracking(false);         // 20261031 ZJH 敲完才算改
            p->setToolTip(strTip);                 // 20261031 ZJH 悬停说明
            return p;  // 20261031 ZJH 交回
        };
        // 20261031 ZJH 基座 X、Y 与内、外半径四个框
        m_pRobotBaseX = mkSpin(tr("基座 X "), -align::kRobotBaseMaxMm, align::kRobotBaseMaxMm, tr("机械手基座在控制器坐标里的 X（用基座坐标系时是 0）"));
        // 20261031 ZJH 基座 Y（mm，控制器坐标）
        m_pRobotBaseY = mkSpin(tr("基座 Y "), -align::kRobotBaseMaxMm, align::kRobotBaseMaxMm, tr("机械手基座在控制器坐标里的 Y（用基座坐标系时是 0）"));
        // 20261031 ZJH 内半径：TCP 离基座的最小平面距离
        m_pRobotRMin = mkSpin(tr("内半径 "), 0.0, align::kRobotRangeMaxMm, tr("TCP 离基座至少这么远（mm；SCARA 内侧够不着的那一圈）"));
        // 20261031 ZJH 外半径：TCP 离基座的最大平面距离
        m_pRobotRMax = mkSpin(tr("外半径 "), 0.0, align::kRobotRangeMaxMm, tr("TCP 离基座最多这么远（mm；样本上的工作半径）"));
        // 20261012 ZJH 只写改的那一格（同 UVW 连接点，Q4 评审 B-7：另一格框里是显示值，一并写回会把方案里更精的值改掉）
        connect(m_pRobotBaseX, &QDoubleSpinBox::valueChanged, this, [this](double d) {
            if (m_bSyncing) return;  // 20261031 ZJH 程序化摆时不算
            m_model.setRobotBase(d, m_model.def().stage.robot.vBase.dY);  // 20261031 ZJH 只换 X，Y 用草稿里的
            onDraftChanged();        // 20261031 ZJH 草稿改了：原因行跟上，建过就起停手定时器
        });
        connect(m_pRobotBaseY, &QDoubleSpinBox::valueChanged, this, [this](double d) {  // 20261031 ZJH 改了基座 Y
            if (m_bSyncing) return;  // 20261031 ZJH 程序化摆时不算
            m_model.setRobotBase(m_model.def().stage.robot.vBase.dX, d);                // 20261031 ZJH 只换 Y，X 用草稿里的
            onDraftChanged();        // 20261031 ZJH 草稿改了：原因行跟上，建过就起停手定时器
        });
        connect(m_pRobotRMin, &QDoubleSpinBox::valueChanged, this, [this](double d) {   // 20261031 ZJH 改了内半径
            if (m_bSyncing) return;  // 20261031 ZJH 程序化摆时不算
            m_model.setRobotRange(d, m_model.def().stage.robot.dRMax);                  // 20261031 ZJH 只换内半径
            onDraftChanged();        // 20261031 ZJH 草稿改了：原因行跟上，建过就起停手定时器
        });
        connect(m_pRobotRMax, &QDoubleSpinBox::valueChanged, this, [this](double d) {   // 20261031 ZJH 改了外半径
            if (m_bSyncing) return;  // 20261031 ZJH 程序化摆时不算
            m_model.setRobotRange(m_model.def().stage.robot.dRMin, d);                  // 20261031 ZJH 只换外半径
            onDraftChanged();        // 20261031 ZJH 草稿改了：原因行跟上，建过就起停手定时器
        });
        pRow->addWidget(m_pRobotBaseX);  // 20261031 ZJH 基座 X
        pRow->addWidget(m_pRobotBaseY);  // 20261031 ZJH 基座 Y
        pRow->addWidget(m_pRobotRMin);   // 20261031 ZJH 内半径
        pRow->addWidget(m_pRobotRMax);   // 20261031 ZJH 外半径
        // 20261028 ZJH P3-h（设计 §8，审核 V13）：机械手参数的说明收进这一行末尾的 ⓘ（原来是下面一行常驻折行字，原字原样）
        pRow->addWidget(new InfoTip(tr("平面机械手（SCARA，或锁住 Z、Rx、Ry 的六轴）当一台 XYθ 用：轴向按钮是控制器 X / Y / Rz 相对平台的方向；"
                                       "下发的目标离基座不在内、外半径之间就不下发（够不着）"), m_pRobotBox), 0, Qt::AlignVCenter);
        pRow->addStretch(1);  // 20261031 ZJH 靠左
        pV->addLayout(pRow);  // 20261031 ZJH 这一行加进参数区
    }
    pCur->pGrid->addWidget(m_pRobotLbl, pCur->nRow, 0);  // 20261031 ZJH 第 0 列：行标签
    pCur->pGrid->addWidget(m_pRobotBox, pCur->nRow, 1);  // 20261031 ZJH 第 1 列：参数区
    ++pCur->nRow;  // 20261031 ZJH 行号下移，后面的行排在它下面
    pCur = &fShots;   // 20261103 ZJH P5：拍照位置、相机同步、采集序列回 ① 拍照位置
    // ---- 20261107 ZJH S1 对位方式（用户 11-07「单相机双位置时为什么是一个对象一个目标，我的产品上有两个 mark 这样都做不了」
    //      「现场会有情况是将产品对位到固定 mark 上，也有可能是将产品对到另一件上」）：方式下拉 + Mark 数 + 一句说明——
    //      显示位置表认出来的方式（认不出写「自定义」）；改了 = 按新方式重排位置表、当场生效、一步撤销；位置表的用途照旧能逐行手改 ----
    QHBoxLayout* pModeLay = nullptr;
    QWidget* pModeRow = hbox(&pModeLay);   // 20261107 ZJH 这一行的容器
    m_pAlignMode = new QComboBox(pModeRow);   // 20261107 ZJH 对位方式
    m_pAlignMode->setObjectName(QStringLiteral("asmAlignMode"));   // 20261107 ZJH 用例 / 截图按名字找
    for (const assembly::AsmChoice& c : assembly::asmAlignModeChoices()) {   // 20261107 ZJH 三种方式（数据 = 方式的整数值）
        assembly::AsmAlignMode e = assembly::AsmAlignMode::Custom;          // 20261107 ZJH 这一项的方式
        assembly::asmAlignModeFromKey(c.strId, &e);                         // 20261107 ZJH 键 → 方式
        m_pAlignMode->addItem(c.strLabel, static_cast<int>(e));             // 20261107 ZJH 显示名 + 方式
        m_pAlignMode->setItemData(m_pAlignMode->count() - 1, assembly::asmAlignModeTip(e), Qt::ToolTipRole);   // 20261107 ZJH 展开时悬停看各自生成什么
    }
    // 20261107 ZJH 末项「自定义」：只认不选（认不出时显示它），灰着
    m_pAlignMode->addItem(assembly::asmAlignModeText(assembly::AsmAlignMode::Custom), static_cast<int>(assembly::AsmAlignMode::Custom));
    m_pAlignMode->setItemData(m_pAlignMode->count() - 1, assembly::asmAlignModeTip(assembly::AsmAlignMode::Custom), Qt::ToolTipRole);
    if (auto* pModel = qobject_cast<QStandardItemModel*>(m_pAlignMode->model())) pModel->item(m_pAlignMode->count() - 1)->setEnabled(false);   // 20261107 ZJH 灰着
    guardWheel(m_pAlignMode);   // 20261107 ZJH 没焦点不吃滚轮（翻页时指针扫过不能重排位置表）
    connect(m_pAlignMode, &QComboBox::currentIndexChanged, this, [this](int) {   // 20261107 ZJH 选了一种方式
        if (m_bSyncing) return;                                                  // 20261107 ZJH 程序化摆时不算
        const auto eMode = static_cast<assembly::AsmAlignMode>(m_pAlignMode->currentData().toInt());   // 20261107 ZJH 选的方式
        const int nMarks = m_pMarkCount->value();                                // 20261107 ZJH 照此刻的 Mark 数
        // 20261107 ZJH 推到下一拍：改完要重摆整页（下拉自己的信号里不重摆自己）
        QTimer::singleShot(0, this, [this, eMode, nMarks] { onAlignLayoutPicked(eMode, nMarks); });
    });
    m_pMarkCount = new QSpinBox(pModeRow);   // 20261107 ZJH Mark 数
    m_pMarkCount->setObjectName(QStringLiteral("asmMarkCount"));   // 20261107 ZJH 用例按名字找
    m_pMarkCount->setRange(1, assembly::asmAlignMaxMarks(assembly::AsmAlignMode::Fixture));   // 20261107 ZJH 1–上限（按方式在 syncAlignRow 里改）
    m_pMarkCount->setSuffix(tr(" 个 Mark"));   // 20261107 ZJH 数字后面带单位
    m_pMarkCount->setKeyboardTracking(false);  // 20261107 ZJH 敲完回车 / 离焦才算（边敲边改会按半截数重排位置表）
    guardWheel(m_pMarkCount);                  // 20261107 ZJH 没焦点不吃滚轮
    connect(m_pMarkCount, &QSpinBox::valueChanged, this, [this](int n) {   // 20261107 ZJH 改了 Mark 数
        if (m_bSyncing) return;                                            // 20261107 ZJH 程序化摆时不算
        const auto eMode = static_cast<assembly::AsmAlignMode>(m_pAlignMode->currentData().toInt());   // 20261107 ZJH 照此刻的方式
        if (eMode == assembly::AsmAlignMode::Custom) return;               // 20261107 ZJH 自定义没有方式可按（框也灰着）
        QTimer::singleShot(0, this, [this, eMode, n] { onAlignLayoutPicked(eMode, n); });   // 20261107 ZJH 推到下一拍
    });
    m_pAlignNote = new ElidedChip(pModeRow);   // 20261107 ZJH 方式旁一句（会删训好的 Mark 时先在这里说、等第二下；会让路，不撑宽）
    m_pAlignNote->setObjectName(QStringLiteral("asmAlignNote"));
    pModeLay->addWidget(m_pAlignMode);         // 20261107 ZJH 方式
    pModeLay->addWidget(m_pMarkCount);         // 20261107 ZJH Mark 数
    pModeLay->addWidget(m_pAlignNote, 1);      // 20261107 ZJH 说明吃满余下的宽
    addRow(tr("对位方式"), pModeRow);           // 20261107 ZJH 进表单（在拍照位置表上面）
    // ---- 拍照位置：滑块 + 表 ----
    auto* pPos = new QWidget(pPage);
    auto* pPosV = new QVBoxLayout(pPos);  // 20261031 ZJH 竖排：滑块一行、表
    pPosV->setContentsMargins(0, 0, 0, 0);  // 20261031 ZJH 不留边
    QHBoxLayout* pCountLay = nullptr;       // 20261031 ZJH 滑块一行的横排
    QWidget* pCountRow = hbox(&pCountLay);  // 20261031 ZJH 滑块一行的容器
    pCountRow->setParent(pPos);             // 20261031 ZJH 挂到拍照位置这一格下
    m_pCount = new QSlider(Qt::Horizontal, pCountRow);  // 20261031 ZJH 位置数滑块
    m_pCount->setRange(1, assembly::kAsmMaxPositions);  // 20261031 ZJH 1 到上限
    // 20261013 ZJH Q9b 评审 B-M6：有了标定点，「两行一个点」不再全对
    m_pCount->setToolTip(tr("拍照位置数 1–16（目标与对象两行一个点；标定点单独一行、不配对；一台相机可以管几个位置）"));
    m_pCountLbl = new QLabel(pCountRow);                // 20261031 ZJH 「N 个」
    m_pCountLbl->setMinimumWidth(48);                   // 20261031 ZJH 定宽，数变了不跳
    connect(m_pCount, &QSlider::valueChanged, this, [this](int n) {  // 20261031 ZJH 拖了滑块
        if (m_bSyncing) return;         // 20261031 ZJH 程序化摆时不算
        m_model.setPositionCount(n);    // 20261011 ZJH 增减从尾部，已填的保留
        m_pCountLbl->setText(tr("%1 个").arg(m_model.positionCount()));  // 20261031 ZJH 「N 个」跟模型
        rebuildPositionTable();         // 20261011 ZJH 滑块不在表里：在它的信号里重摆表是安全的
        onDraftChanged();               // 20261031 ZJH 草稿改了：原因行跟上，建过就起停手定时器
    });
    pCountLay->addWidget(m_pCount, 1);  // 20261031 ZJH 滑块吃满余下的宽
    pCountLay->addWidget(m_pCountLbl);  // 20261031 ZJH 「N 个」
    pPosV->addWidget(pCountRow);        // 20261031 ZJH 滑块一行加进这一格
    // 20261014 ZJH Q10b-T6 加「安装」列；20261026 ZJH P2-g3 加「看哪个 Mark」「目标从哪来」；20261027 ZJH A2-a2b 加「定位方式」
    m_pTable = new QTableWidget(0, 8, pPos);
    m_pTable->setHorizontalHeaderLabels({tr("位置名"), tr("相机"), tr("用途"), tr("点号"), tr("安装"), tr("看哪个 Mark"), tr("目标从哪来"), tr("定位方式")});  // 20261031 ZJH 八列表头
    m_pTable->verticalHeader()->setVisible(false);  // 20261031 ZJH 不要行号
    m_pTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);   // 20261011 ZJH 不用 ResizeToContents（逐项量内容的老坑）
    m_pTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);    // 20261011 ZJH 位置名列吃剩下的宽
    m_pTable->horizontalHeader()->setStretchLastSection(false);                     // 20261031 ZJH 最后一列不自动撑满
    m_pTable->setColumnWidth(1, 160);  // 20261031 ZJH 相机列
    m_pTable->setColumnWidth(2, 100);  // 20261031 ZJH 用途列
    m_pTable->setColumnWidth(3, 80);   // 20261031 ZJH 点号列
    m_pTable->setColumnWidth(4, 96);   // 20261014 ZJH Q10b-T6 安装
    m_pTable->setColumnWidth(5, 110);  // 20261026 ZJH P2-g3 看哪个 Mark
    m_pTable->setColumnWidth(6, 104);  // 20261026 ZJH P2-g3 目标从哪来
    m_pTable->setColumnWidth(7, 96);   // 20261027 ZJH A2-a2b 定位方式
    m_pTable->setSelectionMode(QAbstractItemView::NoSelection);  // 20261031 ZJH 不能选中
    m_pTable->setMinimumHeight(170);   // 20261031 ZJH 至少显示几行
    // 20261011 ZJH 位置名改了：只改模型（不在这个信号里重摆表）
    connect(m_pTable, &QTableWidget::itemChanged, this, [this](QTableWidgetItem* pItem) {
        if (m_bSyncing || !pItem) return;  // 20261031 ZJH 程序化摆时不算
        if (pItem->column() == 5) {   // 20261026 ZJH P2-g3 看哪个 Mark（空 = 按相机）
            const QString strLook = pItem->text().trimmed();  // 20261031 ZJH 新填的字（去首尾空白）
            editPosition(pItem->row(), [strLook](assembly::AsmPosition& p) { p.strLookAt = strLook; });  // 20261031 ZJH 改这一行看哪个 Mark
            return;                   // 20261031 ZJH 这一列处理完，不走下面的改位置名
        }
        if (pItem->column() != 0) return;                  // 20261031 ZJH 只有名字列与看哪个 Mark 列是文字格
        const QString strName = pItem->text().trimmed();   // 20261011 ZJH 新名字
        editPosition(pItem->row(), [strName](assembly::AsmPosition& p) { p.strName = strName; });  // 20261031 ZJH 改这一行的位置名
    });
    pPosV->addWidget(m_pTable);  // 20261031 ZJH 表加进这一格
    addRow(tr("拍照位置"), pPos);    // 20261031 ZJH 进表单
    // ---- 20261104 ZJH P5-4（用户 11-04「这个图像源都没有怎么做」；原型 ① 拍照位置：曝光、「全部位置一起拍」、每个位置一张图与「拍」）----
    // 拍 = 从这个位置的相机取一帧（不用开线），钉成位置工位的调机图：② ③ 的卡、就地模板都用这一张
    auto* pShot = new QWidget(pPage);                // 20261104 ZJH 这一格：按钮一行 + 位置卡
    auto* pShotV = new QVBoxLayout(pShot);           // 20261104 ZJH 竖排
    pShotV->setContentsMargins(0, 0, 0, 0);          // 20261104 ZJH 不留边
    QHBoxLayout* pShotLay = nullptr;                 // 20261104 ZJH 按钮一行的横排
    QWidget* pShotRow = hbox(&pShotLay);             // 20261104 ZJH 按钮一行的容器
    pShotRow->setParent(pShot);                      // 20261104 ZJH 挂到这一格下
    m_pGrabAll = new QPushButton(tr("全部位置一起拍"), pShotRow);   // 20261104 ZJH 每个位置各取一帧
    m_pGrabAll->setObjectName(QStringLiteral("asmGrabAll"));        // 20261104 ZJH 用例 / 截图按名字找
    m_pGrabAll->setProperty("primary", true);        // 20261104 ZJH 这一步的主按钮
    // 20261107 ZJH S2：悬停改说按一拍组取帧（同一台相机、同一侧的几个位置只取一次）
    m_pGrabAll->setToolTip(tr("每一拍组（同一台相机、同一侧的位置）从相机取一帧（不用开线），钉成组里每个位置的调机图：② ③ 训练、框 Mark 都用这一张"));
    connect(m_pGrabAll, &QPushButton::clicked, this, [this] { startGrabs(m_pShotCards->positions()); });   // 20261104 ZJH 全部位置排队拍
    // 20261106 ZJH 现场简化 P6（AlignSim 实测：产线在跑时「拍」只能钉最近一帧，要现拍得先去顶栏停线）：在跑时露「停线并拍」——先停线（等动作做完），停稳后每个位置现拍
    m_pStopGrab = new QPushButton(tr("停线并拍"), pShotRow);
    m_pStopGrab->setObjectName(QStringLiteral("asmStopGrab"));    // 20261106 ZJH 用例按名字找
    m_pStopGrab->setToolTip(tr("产线在跑时「拍」只能用最近一帧：点它先停线（等在跑的动作做完），停稳后每个位置现拍一张"));
    m_pStopGrab->hide();                                         // 20261106 ZJH 产线在跑才露
    connect(m_pStopGrab, &QPushButton::clicked, this, [this] {
        if (!m_hooks.fnStopLine || m_bStoppingForGrab) return;   // 20261106 ZJH 没接上 / 已在停
        m_bStoppingForGrab = true;                               // 20261106 ZJH 记下
        m_pStopGrab->setEnabled(false);                          // 20261106 ZJH 停稳前不再点
        setChip(m_pShotWhy, tr("正在停线：等在跑的动作做完…"), 0);
        const QPointer<AsmWizardPage> pSelf(this);               // 20261106 ZJH 停稳回来时页面可能已不在
        QString strErr;                                          // 20261106 ZJH 发不出去的原因
        const bool bSent = m_hooks.fnStopLine([pSelf](bool bOk, const QString& strWhy) {
            if (!pSelf) return;
            pSelf->m_bStoppingForGrab = false;
            pSelf->m_pStopGrab->setEnabled(true);
            if (!bOk) {                                          // 20261106 ZJH 没停成：说原因，不拍
                pSelf->showMessage(tr("停线没成：%1").arg(strWhy), 3);
                return;
            }
            pSelf->startGrabs(pSelf->m_pShotCards->positions());   // 20261106 ZJH 停稳了：每个位置现拍
        }, &strErr);
        if (!bSent) {                                            // 20261106 ZJH 发不出去
            m_bStoppingForGrab = false;
            m_pStopGrab->setEnabled(true);
            showMessage(tr("停线没成：%1").arg(strErr), 3);
        }
    });
    m_pExpo = new QSpinBox(pShotRow);                // 20261104 ZJH 曝光（工位级：下发到位置用到的全部相机）
    m_pExpo->setObjectName(QStringLiteral("asmExposure"));          // 20261104 ZJH 用例按名字找
    m_pExpo->setRange(0, 10000000);                  // 20261104 ZJH 0 = 读不到（下面的特殊字）；上限 10 s
    m_pExpo->setSpecialValueText(tr("曝光读不到"));  // 20261104 ZJH 读不到时框里写这句
    m_pExpo->setPrefix(tr("曝光 "));                 // 20261104 ZJH 框里写「曝光 3000 µs」
    m_pExpo->setSuffix(QStringLiteral(" µs"));       // 20261104 ZJH 单位   // i18n: skip（单位）
    m_pExpo->setKeyboardTracking(false);             // 20261104 ZJH 敲完才算改（不是每个键一次）
    connect(m_pExpo, &QSpinBox::valueChanged, this, &AsmWizardPage::onExposureEdited);   // 20261104 ZJH 改了就下发（程序化刷值由信号阻断挡掉）
    m_pShotWhy = new ElidedChip(pShotRow);           // 20261104 ZJH 说明 / 结果（会让路，不撑宽）
    m_pShotWhy->setObjectName(QStringLiteral("asmShotWhy"));        // 20261104 ZJH 用例按名字找
    pShotLay->addWidget(m_pGrabAll);                 // 20261104 ZJH 左边主按钮
    pShotLay->addWidget(m_pStopGrab);                // 20261106 ZJH 现场简化 P6 停线并拍（在跑时露）
    pShotLay->addWidget(m_pExpo);                    // 20261104 ZJH 曝光
    pShotLay->addWidget(m_pShotWhy, 1);              // 20261104 ZJH 说明吃余下的宽
    pShotV->addWidget(pShotRow);                     // 20261104 ZJH 按钮一行
    m_pShotCards = new AsmMarkCards(pShot);          // 20261104 ZJH 每个位置一张卡（不训：只露图、「拍」、拍没拍到）
    m_pShotCards->setObjectName(QStringLiteral("asmShotCards"));    // 20261104 ZJH 用例 / 截图按名字找
    m_pShotCards->setThumbFn([this](const QString& strSt) { return m_hooks.fnThumbnail ? m_hooks.fnThumbnail(strSt) : QImage(); });   // 20261104 ZJH 小图走组合根
    connect(m_pShotCards, &AsmMarkCards::grabRequested, this, [this](const QString& strPos) { startGrabs({strPos}); });   // 20261104 ZJH 点了「拍」：拍这一个
    connect(m_pShotCards, &AsmMarkCards::sourcePicked, this, &AsmWizardPage::onSourcePicked);      // 20261104 ZJH P5-5 换了图像来源
    connect(m_pShotCards, &AsmMarkCards::browseRequested, this, &AsmWizardPage::onSourceBrowse);   // 20261104 ZJH P5-5 点了「选…」
    pShotV->addWidget(m_pShotCards);                 // 20261104 ZJH 卡片一排
    addRow(tr("拍照"), pShot);                       // 20261104 ZJH 进表单（位置表下面）
    // 20261014 ZJH Q10b-T6：「安装方式」不再是工位级的一行——挂在拍照位置表每一行（「安装」列，按相机联动）
    // ---- 20261013 ZJH Q10a-T6 相机同步（设计 docs/superpowers/specs/2026-10-13-quartz-q10a-sync-capture-design.md §5）：并行软触发 / IO 硬触发同步 ----
    // 20261014 ZJH Q10a 评审 B-M2：放在「安装方式」之后（相机与位置那一块），机器人请求说明紧跟触发来源（20261014 ZJH Q10b-T6 安装方式进了位置表）
    QHBoxLayout* pSyncLay = nullptr;            // 20261014 ZJH 这一行的横排
    QWidget* pSync = hbox(&pSyncLay);           // 20261014 ZJH 这一行的容器
    m_pSync = new QComboBox(pSync);             // 20261014 ZJH 选项下拉（并行软触发 / IO 硬触发同步）
    // 20261031 ZJH 悬停说明两种同步方式的区别与接线要求
    m_pSync->setToolTip(tr("并行软触发：一拍的相机同时戳（各相机的帧时刻差约一次触发调用）。\n"
                           "IO 硬触发同步：视觉的一根 IO 输出线接到全部相机的触发输入，上膛之后打一个脉冲、同一刻曝光——"
                           "这根线只能由视觉驱动（别的触发源接在上面会被当成这一拍）；相机用哪根触发线在设备窗口配"));
    m_pSyncFields = new QWidget(pSync);                         // 20261014 ZJH 三格的容器（只在硬触发同步时露）
    auto* pFieldsLay = new QHBoxLayout(m_pSyncFields);          // 20261014 ZJH 三格横排
    pFieldsLay->setContentsMargins(0, 0, 0, 0);                 // 20261014 ZJH 不留边（与左边的下拉对齐）
    m_pSyncDev = new QComboBox(m_pSyncFields);                  // 20261014 ZJH 打脉冲的 IO 设备
    m_pSyncDev->setToolTip(tr("打同步脉冲的 IO 设备（方案 io 段里的）"));      // 20261031 ZJH 悬停说明这台设备的用途
    m_pSyncLine = new QSpinBox(m_pSyncFields);                  // 20261014 ZJH 输出线号
    m_pSyncLine->setRange(0, 63);                               // 20261014 ZJH 缺省上限；知道输出路数时 syncSyncRow 收紧
    m_pSyncLine->setPrefix(tr("输出 "));                        // 20261014 ZJH 框里写「输出 3」
    m_pSyncLine->setKeyboardTracking(false);                    // 20261013 ZJH 敲完才算改（不是每个键一次）
    m_pSyncLine->setToolTip(tr("接相机触发输入的那根输出线（0 起）"));          // 20261031 ZJH 悬停说明线号的含义
    m_pSyncPulse = new QSpinBox(m_pSyncFields);                 // 20261014 ZJH 脉宽
    m_pSyncPulse->setRange(1, 1000);                            // 20261014 ZJH 与装配定义的校验同范围
    m_pSyncPulse->setSuffix(QStringLiteral(" ms"));             // 20261014 ZJH Q10a 评审 B-M9：单位不译   // i18n: skip（单位）
    m_pSyncPulse->setKeyboardTracking(false);                   // 20261014 ZJH 敲完才算改
    // 20261014 ZJH Q10a 评审 R10：脉宽也定了同一根线两拍之间的最短间隔（脉宽 + 1 ms），提示里说清楚
    m_pSyncPulse->setToolTip(tr("脉宽：相机认得到的最短宽度以上即可（缺省 5 ms）。同一根线两拍之间至少隔「脉宽 + 1 ms」，快相机把它调小"));
    pFieldsLay->addWidget(m_pSyncDev);                          // 20261014 ZJH 设备
    pFieldsLay->addWidget(m_pSyncLine);                         // 20261014 ZJH 线号
    pFieldsLay->addWidget(m_pSyncPulse);                        // 20261014 ZJH 脉宽
    // 20261014 ZJH 用户改了任一格都写进草稿（activated 只在用户操作时发；valueChanged 的程序化刷值由 m_bSyncing 挡掉）
    connect(m_pSync, qOverload<int>(&QComboBox::activated), this, &AsmWizardPage::onSyncEdited);
    connect(m_pSyncDev, qOverload<int>(&QComboBox::activated), this, &AsmWizardPage::onSyncEdited);  // 20261031 ZJH 换了设备
    connect(m_pSyncLine, &QSpinBox::valueChanged, this, &AsmWizardPage::onSyncEdited);               // 20261031 ZJH 改了线号（敲完才发）
    connect(m_pSyncPulse, &QSpinBox::valueChanged, this, &AsmWizardPage::onSyncEdited);              // 20261031 ZJH 改了脉宽（敲完才发）
    // 20261014 ZJH Q10a 评审 B-M4：滚轮守卫由本页末尾的 findChildren 统一装（原来这里又装一次）
    pSyncLay->addWidget(m_pSync);                               // 20261014 ZJH 下拉
    pSyncLay->addWidget(m_pSyncFields);                         // 20261014 ZJH 三格
    pSyncLay->addStretch(1);                                    // 20261014 ZJH 靠左
    m_pSyncFields->hide();                                      // 20261014 ZJH 缺省并行软触发：三格藏着
    addRow(tr("相机同步"), pSync);                              // 20261014 ZJH 进表单
    // ---- 20261014 ZJH Q10c-T4 采集序列（设计 docs/superpowers/specs/2026-10-14-quartz-q10c-acq-sequence-design.md §6、裁定 Q10c-R11）：阶段 + 这一阶段用的序列 ----
    QHBoxLayout* pAcqLay = nullptr;             // 20261014 ZJH 这一行的横排
    QWidget* pAcq = hbox(&pAcqLay);             // 20261014 ZJH 这一行的容器
    m_pAcqShot = new QComboBox(pAcq);           // 20261014 ZJH 拍照阶段（按工段有的列）
    m_pAcqShot->setToolTip(tr("选一个拍照阶段，再在右边选它用哪条采集序列"));  // 20261031 ZJH 悬停说明先选阶段再选序列
    m_pAcqSeq = new QComboBox(pAcq);            // 20261014 ZJH 这一阶段的序列
    // 20261031 ZJH 悬停说明基本与序列的区别、取图规则与灰着的情形
    m_pAcqSeq->setToolTip(tr("基本 = 每台相机按方案参数各拍一张（并行软触发）。序列在方案的 acquisition 段（设备窗口「采集序列」页导入 MERLIC 的 .seq）；"
                             "位置取序列里与位置同名的那张图，对不上取这台相机通道的第一张。有问题的序列灰着、悬停看原因；硬触发同步时只能用基本"));
    m_pAcqNote = new ElidedChip(pAcq);          // 20261014 ZJH 各阶段用了什么（会让路，不撑宽）
    connect(m_pAcqShot, qOverload<int>(&QComboBox::activated), this, [this] { syncAcqRow(); });   // 20261014 ZJH 换阶段：序列下拉跟着这一阶段
    connect(m_pAcqSeq, qOverload<int>(&QComboBox::activated), this, &AsmWizardPage::onAcqEdited);  // 20261031 ZJH 选了一条序列：写进草稿
    pAcqLay->addWidget(m_pAcqShot);             // 20261014 ZJH 阶段
    pAcqLay->addWidget(m_pAcqSeq);              // 20261014 ZJH 序列
    pAcqLay->addWidget(m_pAcqNote, 1);          // 20261014 ZJH 汇总（占剩下的宽）
    addRow(tr("采集序列"), pAcq);               // 20261014 ZJH 进表单
    pCur = &fPlc;     // 20261103 ZJH P5：触发、运动输出及其协议进 ⑤ PLC 指令
    // ---- 触发来源 + 通道 ----
    QHBoxLayout* pTrigLay = nullptr;
    QWidget* pTrig = hbox(&pTrigLay);       // 20261031 ZJH 这一行的容器
    m_pTrigger = new QComboBox(pTrig);      // 20261031 ZJH 触发来源下拉（目录由模型给）
    m_pTrigChannel = new QComboBox(pTrig);  // 20261031 ZJH 触发通道 / 设备下拉
    m_pTrigChannel->setToolTip(tr("PLC 命令字走的通信通道"));                  // 20261031 ZJH 缺省说 PLC 那种，换来源时由 syncTriggerRow 改
    auto onTrigger = [this] {               // 20261031 ZJH 选了一种触发来源时
        if (m_bSyncing) return;             // 20261031 ZJH 程序化摆时不算
        const QString strId = m_pTrigger->currentData().toString();   // 20261011 ZJH 选的来源
        // 20261107 ZJH 选的是末项「新建 PLC 通道…」：不是来源——下拉先回到原来那项，下一拍开框（不在下拉自己的信号里弹模态框）
        if (strId == QLatin1String(kNewPlcChoice)) {
            syncTriggerRow();                                                 // 20261107 ZJH 显示回到草稿里的来源
            QTimer::singleShot(0, this, [this] { onNewPlcChannel(false); });  // 20261107 ZJH 建成切的是触发来源
            return;                                                           // 20261107 ZJH 草稿不动
        }
        QString strWhy;                     // 20261031 ZJH 被拒的原因
        // 20261012 ZJH Q9a-T4 通道按这种来源的候选取（PLC 字读写通道 / 机器人请求文本通道），不拿通道框此刻的字
        if (!m_model.setTrigger(strId, triggerChannelFor(strId), &strWhy)) showMessage(strWhy, 3);
        // 20261011 ZJH 下拉的显示与通道框按模型复位（目录没变：只对当前项，不重填）
        syncTriggerRow();
        onDraftChanged();  // 20261031 ZJH 草稿改了：原因行跟上，建过就起停手定时器
    };
    connect(m_pTrigger, qOverload<int>(&QComboBox::activated), this, onTrigger);  // 20261031 ZJH 用户选了来源才处理
    connect(m_pTrigChannel, qOverload<int>(&QComboBox::activated), this, [this] {  // 20261031 ZJH 用户选了一条通道
        if (m_bSyncing) return;  // 20261031 ZJH 程序化摆时不算
        QString strWhy;          // 20261031 ZJH 被拒的原因
        // 20261012 ZJH Q9a-T4 跟着当前来源（PLC / 机器人请求）换通道
        if (!m_model.setTrigger(m_model.triggerId(), m_pTrigChannel->currentText(), &strWhy)) showMessage(strWhy, 3);
        refreshBaseClash();      // 20261106 ZJH 现场简化 P5：换了通道，撞没撞重看
        onDraftChanged();        // 20261031 ZJH 草稿改了：原因行跟上，建过就起停手定时器
    });
    pTrigLay->addWidget(m_pTrigger);  // 20261031 ZJH 来源下拉
    pTrigLay->addWidget(m_pTrigChannel);  // 20261031 ZJH 通道下拉
    // 20261106 ZJH 现场简化 P5（用户 11-06「PLC 基址可以改，和别的工位撞了当场提示」）：命令字基址（PLC 命令字时露）
    m_pPlcBaseLbl = new QLabel(tr("基址"), pTrig);
    m_pPlcBase = new QSpinBox(pTrig);
    guardWheel(m_pPlcBase);                         // 20261106 ZJH 滚页面不改数
    m_pPlcBase->setRange(0, 65535);                 // 20261106 ZJH 映射末字超 65535 由校验点名
    m_pPlcBase->setKeyboardTracking(false);         // 20261106 ZJH 敲完离开才算
    m_pPlcBase->setObjectName(QStringLiteral("plcBase"));   // 20261106 ZJH 用例按名字找
    m_pPlcBase->setToolTip(tr("PLC 通用映射从这个寄存器起（命令字 B+0、状态字 B+10、结果 B+20…占 48 个字）；两个工位接同一台 PLC 要错开"));
    connect(m_pPlcBase, qOverload<int>(&QSpinBox::valueChanged), this, [this](int nBase) {
        if (m_bSyncing) return;           // 20261106 ZJH 程序化摆时不算
        m_model.setPlcBase(nBase);        // 20261106 ZJH 草稿的 plc.nBase
        refreshBaseClash();               // 20261106 ZJH 撞没撞当场说
        onDraftChanged();                 // 20261106 ZJH 原因行跟上，停手生效
    });
    pTrigLay->addWidget(m_pPlcBaseLbl);
    pTrigLay->addWidget(m_pPlcBase);
    pTrigLay->addStretch(1);              // 20261031 ZJH 靠左
    addRow(tr("触发来源"), pTrig);            // 20261031 ZJH 进表单
    // ---- 20261012 ZJH Q9a-T4 机器人请求的口径说明（只在触发来源是机器人请求时露）----
    m_pReqLbl = new QLabel(tr("机器人请求"), pPage);
    m_pReqLbl->setAlignment(Qt::AlignLeft | Qt::AlignTop);  // 20261031 ZJH 左上对齐
    // 20261028 ZJH P3-h（设计 §8，审核 V13）：口径说明收进行标签「机器人请求」右边的 ⓘ（原来是这一格里一段常驻折行字；字由 syncTriggerRow 按方案里的关键字填进 ⓘ 的提示）
    m_pReqNote = new InfoTip(QString(), pPage);
    pCur->pGrid->addWidget(m_pReqLbl, pCur->nRow, 0);                   // 20261031 ZJH 第 0 列：行标签
    pCur->pGrid->addWidget(m_pReqNote, pCur->nRow, 1, Qt::AlignLeft | Qt::AlignVCenter);   // 20261028 ZJH ⓘ 靠左（紧跟行标签那一列）
    ++pCur->nRow;  // 20261031 ZJH 行号下移，后面的行排在它下面
    // ---- 20261018 ZJH Q13e-T5 数字 I/O 一行（设计 R11；只在触发来源是数字 I/O 时露）：PLC 置 1 的那根输入要什么动作、握手输出接哪几根 ----
    m_pIoLbl = new QLabel(tr("数字 I/O"), pPage);   // 20261018 ZJH 行标签
    m_pIoLbl->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);   // 20261018 ZJH 左对齐、竖直居中（一行控件高）
    m_pIoBox = new QWidget(pPage);                 // 20261018 ZJH 一行的容器（整行一起露藏）
    auto* pIoLay = new QHBoxLayout(m_pIoBox);   // 20261018 ZJH 一行横排
    pIoLay->setContentsMargins(0, 0, 0, 0);       // 20261018 ZJH 不留边（与上面的下拉对齐）
    // 20261018 ZJH 一格线号：前缀写信号名；输出可选「不接」（= -1，显示成「X 不接」）；敲完才算改
    const auto ioSpin = [this](const QString& strName, bool bOptional, const QString& strTip) {
        auto* p = new QSpinBox(m_pIoBox);   // 20261018 ZJH 线号框
        p->setRange(bOptional ? -1 : 0, 63);                                   // 20261018 ZJH 缺省上限；知道输出路数时 syncTriggerRow 收紧
        p->setPrefix(strName + QLatin1Char(' '));                              // 20261018 ZJH 框里写「忙 1」
        if (bOptional) p->setSpecialValueText(tr("%1 不接").arg(strName));    // 20261018 ZJH -1 显示成「忙 不接」
        p->setKeyboardTracking(false);   // 20261018 ZJH 敲完才算改（不是每个键提交一次）
        p->setToolTip(strTip);           // 20261018 ZJH 悬停说这根线的用处
        connect(p, &QSpinBox::valueChanged, this, &AsmWizardPage::onIoEdited);   // 20261018 ZJH 程序化刷值由 m_bSyncing 挡掉
        return p;                        // 20261018 ZJH 交回建好的框
    };
    // 20261018 ZJH 输入线：必须接（不给「不接」）
    m_pIoIn = ioSpin(tr("输入"), false, tr("PLC 置 1 要这个动作的那根输入线（0 起；按电平：置 1 → 忙 → 完成，全部撤回 0 才接下一单）。"
                                         "别的动作的线在方案 io.actions 里加"));
    m_pIoAction = new QComboBox(m_pIoBox);   // 20261018 ZJH 这根输入线要的动作
    m_pIoAction->setToolTip(tr("这根输入线要的动作（工段没生成的灰着，悬停看原因）"));   // 20261018 ZJH 悬停提示
    // 20261018 ZJH 用户选了一项才提交（程序化改当前项不发 activated）
    connect(m_pIoAction, qOverload<int>(&QComboBox::activated), this, &AsmWizardPage::onIoEdited);
    m_pIoBusy = ioSpin(tr("忙"), true, tr("受理到做完为 1 的输出线"));   // 20261018 ZJH 忙（可不接）
    // 20261018 ZJH 完成（可不接；与忙至少接一根由模型核）
    m_pIoDone = ioSpin(tr("完成"), true, tr("结果写好之后置 1、PLC 撤掉动作输入才清的输出线（忙与完成至少接一根）"));
    // 20261018 ZJH OK（可不接；信号名不翻译）
    m_pIoOk = ioSpin(QStringLiteral("OK"), true, tr("这一单合格（保持到下一单开始）"));   // 20261018 ZJH OK 框
    // 20261018 ZJH NG（可不接）；出错线向导里不显示，在方案里接
    m_pIoNg = ioSpin(QStringLiteral("NG"), true, tr("这一单工艺上不合格：超限、没收敛、复检超差、卡槽判 NG（保持到下一单开始）；"
                                                      "出错线在方案 io.outputs.error 里接"));   // 20261018 ZJH NG 框
    pIoLay->addWidget(m_pIoIn);       // 20261018 ZJH 输入线
    pIoLay->addWidget(m_pIoAction);   // 20261018 ZJH 它要的动作
    pIoLay->addWidget(m_pIoBusy);     // 20261018 ZJH 忙
    pIoLay->addWidget(m_pIoDone);     // 20261018 ZJH 完成
    pIoLay->addWidget(m_pIoOk);       // 20261018 ZJH OK
    pIoLay->addWidget(m_pIoNg);       // 20261018 ZJH NG
    pIoLay->addStretch(1);                        // 20261018 ZJH 靠左
    pCur->pGrid->addWidget(m_pIoLbl, pCur->nRow, 0);   // 20261018 ZJH 第 0 列：行标签
    pCur->pGrid->addWidget(m_pIoBox, pCur->nRow, 1);   // 20261018 ZJH 第 1 列：这一行
    ++pCur->nRow;                                // 20261018 ZJH 下一行
    m_pIoLbl->hide();                             // 20261018 ZJH 缺省手动：藏着
    m_pIoBox->hide();                             // 20261018 ZJH 容器同藏
    // ---- 运动输出 + 通道 ----
    QHBoxLayout* pMotLay = nullptr;
    QWidget* pMot = hbox(&pMotLay);               // 20261031 ZJH 这一行的容器
    m_pMotion = new QComboBox(pMot);              // 20261031 ZJH 运动输出下拉（目录跟平台走）
    m_pMotionChannel = new QComboBox(pMot);       // 20261031 ZJH 运动通道 / 设备下拉
    m_pMotionChannel->setToolTip(tr("运动输出写目标轴位的通信通道"));              // 20261031 ZJH 缺省说通信通道那种，换输出时由 syncMotionRow 改
    connect(m_pMotion, qOverload<int>(&QComboBox::activated), this, [this] {  // 20261031 ZJH 用户选了一种运动输出
        if (m_bSyncing) return;                   // 20261031 ZJH 程序化摆时不算
        const QString strId = m_pMotion->currentData().toString();   // 20261011 ZJH 选的输出
        // 20261107 ZJH 末项「新建 PLC 通道…」：同触发来源那一条（下拉回原项、下一拍开框），建成切的是运动输出
        if (strId == QLatin1String(kNewPlcChoice)) {
            syncMotionRow();                                                 // 20261107 ZJH 显示回到草稿里的输出
            QTimer::singleShot(0, this, [this] { onNewPlcChannel(true); });  // 20261107 ZJH 建成切的是运动输出
            return;                                                          // 20261107 ZJH 草稿不动
        }
        QString strWhy;    // 20261031 ZJH 被拒的原因
        // 20261012 ZJH Q9a-T3 通道按这种输出的候选取（PLC 字读写通道 / 机械手文本通道），不拿通道框此刻的字（那是上一种输出的候选）
        if (!m_model.setMotion(strId, motionChannelFor(strId), &strWhy)) showMessage(strWhy, 3);
        syncMotionRow();   // 20261012 ZJH 下拉当前项、通道框、机械手协议区按模型复位（目录没变：只对当前项，不重填）
        onDraftChanged();  // 20261031 ZJH 草稿改了：原因行跟上，建过就起停手定时器
    });
    connect(m_pMotionChannel, qOverload<int>(&QComboBox::activated), this, [this] {  // 20261031 ZJH 用户选了一条通道
        if (m_bSyncing) return;  // 20261031 ZJH 程序化摆时不算
        QString strWhy;          // 20261031 ZJH 被拒的原因
        // 20261012 ZJH Q9a-T3 跟着当前输出（PLC / 机械手）换通道
        if (!m_model.setMotion(m_model.motionId(), m_pMotionChannel->currentText(), &strWhy)) showMessage(strWhy, 3);
        syncMotionRow();   // 20261014 ZJH Q11b-T4 说明行跟上（运动插件的说明点名设备；下拉没变时不重填）
        onDraftChanged();  // 20261031 ZJH 草稿改了：原因行跟上，建过就起停手定时器
    });
    pMotLay->addWidget(m_pMotion);  // 20261031 ZJH 输出下拉
    pMotLay->addWidget(m_pMotionChannel);  // 20261031 ZJH 通道下拉
    // 20261106 ZJH 现场简化 P5：运动输出基址（走 PLC 时露；与命令字同一台 PLC、同一基址 = 共用一份映射）
    m_pMotionBaseLbl = new QLabel(tr("基址"), pMot);
    m_pMotionBase = new QSpinBox(pMot);
    guardWheel(m_pMotionBase);                      // 20261106 ZJH 滚页面不改数
    m_pMotionBase->setRange(0, 65535);
    m_pMotionBase->setKeyboardTracking(false);
    m_pMotionBase->setObjectName(QStringLiteral("motionBase"));
    m_pMotionBase->setToolTip(tr("运动输出的 PLC 通用映射从这个寄存器起（目标 B+40、请求 B+46、到位 B+47）；与命令字同一台 PLC 时一般同一个基址"));
    connect(m_pMotionBase, qOverload<int>(&QSpinBox::valueChanged), this, [this](int nBase) {
        if (m_bSyncing) return;           // 20261106 ZJH 程序化摆时不算
        m_model.setMotionBase(nBase);     // 20261106 ZJH 草稿的 motion.nBase
        refreshBaseClash();               // 20261106 ZJH 撞没撞当场说
        onDraftChanged();                 // 20261106 ZJH 停手生效
    });
    pMotLay->addWidget(m_pMotionBaseLbl);
    pMotLay->addWidget(m_pMotionBase);
    pMotLay->addStretch(1);                // 20261031 ZJH 靠左
    addRow(tr("运动输出"), pMot);              // 20261031 ZJH 进表单
    // ---- 20261107 ZJH 两个下拉下面的说明行（用户 11-07「这里改不了」：方案里没通道时灰项的原因只在悬停里、界面上又没地方配）：
    // 缺什么说什么，PLC 通道那一句带「新建 PLC 通道…」按钮；网格第 1 列自己占一行（与下面的撞车提示各一行、不互相盖）；都不缺整行藏 ----
    m_pChanNote = new QWidget(pPage);                                    // 20261107 ZJH 说明行容器
    m_pChanNote->setObjectName(QStringLiteral("asmChannelNote"));       // 20261107 ZJH 用例 / 截图按名字找
    auto* pNoteV = new QVBoxLayout(m_pChanNote);                         // 20261107 ZJH 一句一行（别一句话太长）
    pNoteV->setContentsMargins(0, 0, 0, 0);                              // 20261107 ZJH 不留边（与上面的下拉对齐）
    pNoteV->setSpacing(uiTokens().nSpace1);                              // 20261107 ZJH 句与句之间留一点
    m_pNoPlcRow = new QWidget(m_pChanNote);                              // 20261107 ZJH PLC 通道那一句 + 按钮
    auto* pNoPlcLay = new QHBoxLayout(m_pNoPlcRow);                      // 20261107 ZJH 横排
    pNoPlcLay->setContentsMargins(0, 0, 0, 0);                           // 20261107 ZJH 不留边
    m_pNoPlcLbl = noteLabel(tr("方案里还没有 PLC 通道，PLC / 周期交换选不了"), m_pNoPlcRow);   // 20261107 ZJH 说缺什么、哪几种选不了
    m_pNoPlcLbl->setWordWrap(false);                                     // 20261107 ZJH 一句短话不折行（折行的标签在横排里会被挤成按字宽一列）
    m_pNewPlcBtn = new QPushButton(tr("新建 PLC 通道…"), m_pNoPlcRow);  // 20261107 ZJH 同触发来源下拉末项那一条
    m_pNewPlcBtn->setObjectName(QStringLiteral("asmNewPlcChannel"));    // 20261107 ZJH 用例按名字找
    // 20261107 ZJH 悬停说按下去会怎样
    m_pNewPlcBtn->setToolTip(tr("开一个小框填协议、IP / 端口、站号（同检测输出页那一个）；建好当场选作触发来源，Ctrl+Z 两件一起撤回"));
    // 20261107 ZJH 点了：下一拍开框（同下拉末项：不在按钮自己的信号里弹模态框、重摆页面），建成切的是触发来源
    connect(m_pNewPlcBtn, &QPushButton::clicked, this, [this] { QTimer::singleShot(0, this, [this] { onNewPlcChannel(false); }); });
    pNoPlcLay->addWidget(m_pNoPlcLbl);                                   // 20261107 ZJH 那一句
    pNoPlcLay->addWidget(m_pNewPlcBtn);                                  // 20261107 ZJH 紧跟着按钮
    pNoPlcLay->addStretch(1);                                            // 20261107 ZJH 靠左
    m_pNoTextLbl = noteLabel(tr("方案里还没有文本通道，机器人请求、机械手（文本协议）选不了"), m_pChanNote);   // 20261107 ZJH 文本通道那一句（这次不加新建入口）
    m_pNoIoLbl = noteLabel(tr("方案里还没有 IO 设备，数字 I/O 选不了"), m_pChanNote);                       // 20261107 ZJH IO 设备那一句（同上）
    pNoteV->addWidget(m_pNoPlcRow);                                      // 20261107 ZJH 第一句
    pNoteV->addWidget(m_pNoTextLbl);                                     // 20261107 ZJH 第二句
    pNoteV->addWidget(m_pNoIoLbl);                                       // 20261107 ZJH 第三句
    pCur->pGrid->addWidget(m_pChanNote, pCur->nRow, 1);                  // 20261107 ZJH 第 1 列（标签列空着）
    ++pCur->nRow;                                                        // 20261107 ZJH 下一行（撞车提示排在它下面）
    // 20261106 ZJH 现场走查（对位2 把基址改成 100 撞上对位1：提示挤在运动输出那一行末尾、被截成「…」看不全）：撞车提示单占一行（标签列空着，整行宽）
    m_pBaseClash = new ElidedChip(pPage);  // 20261106 ZJH 撞车提示（会让路；悬停看全文）
    m_pBaseClash->setObjectName(QStringLiteral("baseClash"));
    m_pBaseClash->hide();                  // 20261106 ZJH 没撞藏着（整行藏：不留空行）
    pCur->pGrid->addWidget(m_pBaseClash, pCur->nRow, 1);
    ++pCur->nRow;                          // 20261106 ZJH 下一行
    // ---- 20261012 ZJH Q9a-T3 机械手协议（只在运动输出走机械手时露）：MOVE 模板、到位方式、恒定的 Z / Rx / Ry ----
    m_pRobotProtoLbl = new QLabel(tr("机械手文本协议"), pPage);   // 20261012 ZJH Q9a 评审 B-M5：同 CONTEXT 的叫法
    m_pRobotProtoLbl->setAlignment(Qt::AlignLeft | Qt::AlignTop);  // 20261031 ZJH 左上对齐
    m_pRobotProtoBox = new QWidget(pPage);              // 20261031 ZJH 协议区容器
    {
        auto* pV = new QVBoxLayout(m_pRobotProtoBox);   // 20261012 ZJH 模板一行、恒定值一行、口径说明一行
        pV->setContentsMargins(0, 0, 0, 0);             // 20261031 ZJH 不留边
        auto* pRow1 = new QHBoxLayout();                // 20261031 ZJH 第一行：模板、到位方式、说明
        m_pRobotMove = new QLineEdit(m_pRobotProtoBox);  // 20261031 ZJH MOVE 模板框
        // 20261012 ZJH Q9b-T6 增量占位 {dx} {dy} {drz}（相对下发前读回的当前位姿）
        m_pRobotMove->setToolTip(tr("下发一步的命令行（不带结束符）：{x} {y} {rz} 换成控制器 X / Y / Rz，{z} {rx} {ry} 换成下面的恒定值；"
                                    "按偏置走的机器人程序用 {dx} {dy} {drz}（相对下发前读回的当前位姿的增量，每次下发前先读一次位姿）"));
        // 20261012 ZJH 回车 / 离焦才算一次改动（边打字边生效会按半截模板整份重装）；没改不算
        connect(m_pRobotMove, &QLineEdit::editingFinished, this, [this] {
            if (m_bSyncing) return;             // 20261031 ZJH 程序化摆时不算
            m_pRobotMove->setModified(false);   // 20261012 ZJH Q9a 评审 B-I1：提交了（之后的读回照常回填）
            if (m_pRobotMove->text().trimmed() == m_model.def().motion.robot.strMove) return;  // 20261031 ZJH 没改（去首尾空白后与草稿相同）：不算改动
            m_model.setRobotMove(m_pRobotMove->text());  // 20261031 ZJH 写进草稿
            onDraftChanged();                   // 20261031 ZJH 草稿改了：原因行跟上，建过就起停手定时器
        });
        m_pRobotWait = new QComboBox(m_pRobotProtoBox);  // 20261031 ZJH 到位方式下拉
        m_pRobotWait->addItem(tr("等到位行"), true);    // 20261031 ZJH 数据真 = 等到位行
        m_pRobotWait->addItem(tr("轮询到位"), false);   // 20261012 ZJH Q9a 评审 B-M5：与看板同一个词
        m_pRobotWait->setToolTip(tr("等到位行：控制器走到位后主动发一行到位关键字（之后再读一次位姿核对）；轮询到位：发读位姿命令，读回的位姿与目标差在门限内算到位"));  // 20261031 ZJH 悬停说明两种到位方式
        connect(m_pRobotWait, qOverload<int>(&QComboBox::activated), this, [this] {                       // 20261031 ZJH 用户选了到位方式
            if (m_bSyncing) return;                 // 20261031 ZJH 程序化摆时不算
            m_model.setRobotWaitDone(m_pRobotWait->currentData().toBool());  // 20261031 ZJH 写进草稿
            syncMotionRow();   // 20261012 ZJH 口径说明跟着换
            onDraftChanged();  // 20261031 ZJH 草稿改了：原因行跟上，建过就起停手定时器
        });
        pRow1->addWidget(new QLabel(tr("MOVE 模板"), m_pRobotProtoBox));  // 20261031 ZJH 行标签
        pRow1->addWidget(m_pRobotMove, 1);  // 20261031 ZJH 模板框吃满余下的宽
        pRow1->addWidget(m_pRobotWait);     // 20261031 ZJH 到位方式
        // 20261028 ZJH P3-h（设计 §8，审核 V13）：应答口径说明收进这一行末尾的 ⓘ（原来是第三行一段常驻折行字；字由 syncMotionRow 按方案里的关键字填）
        m_pRobotProtoNote = new InfoTip(QString(), m_pRobotProtoBox);
        pRow1->addWidget(m_pRobotProtoNote, 0, Qt::AlignVCenter);   // 20261028 ZJH ⓘ 摆在第一行末尾、竖直居中
        pV->addLayout(pRow1);  // 20261031 ZJH 第一行加进协议区
        auto* pRow2 = new QHBoxLayout();  // 20261031 ZJH 第二行：恒定 Z、Rx、Ry
        // 20261012 ZJH 一个恒定值框（回车 / 离焦才算一次改动）
        auto mkSpin = [this](const QString& strPrefix, double dLimit, const QString& strSuffix, const QString& strTip) {
            auto* p = new QDoubleSpinBox(m_pRobotProtoBox);  // 20261031 ZJH 数框
            p->setRange(-dLimit, dLimit);                    // 20261031 ZJH 正负对称的范围
            p->setDecimals(3);  // 20261031 ZJH 三位小数
            p->setPrefix(strPrefix);  // 20261031 ZJH 前缀写轴名
            p->setSuffix(strSuffix);  // 20261031 ZJH 单位后缀
            p->setKeyboardTracking(false);  // 20261031 ZJH 敲完才算改
            p->setToolTip(strTip);          // 20261031 ZJH 悬停说明
            return p;                       // 20261031 ZJH 交回建好的框
        };
        m_pRobotZ = mkSpin(QStringLiteral("Z "), 5000.0, QStringLiteral(" mm"), tr("下发时恒定的 Z（mm；平面对位不动它）"));   // i18n: skip（轴名与单位）
        m_pRobotRx = mkSpin(QStringLiteral("Rx "), 360.0, QStringLiteral("°"), tr("恒定的 Rx（度；六轴锁住姿态用）"));      // i18n: skip（轴名与单位）
        m_pRobotRy = mkSpin(QStringLiteral("Ry "), 360.0, QStringLiteral("°"), tr("恒定的 Ry（度）"));                       // i18n: skip（轴名与单位）
        // 20261012 ZJH 只写改的那一格（另两格框里是显示值，一并写回会把方案里更精的值改掉；同机械手参数区）
        connect(m_pRobotZ, &QDoubleSpinBox::valueChanged, this, [this](double d) {
            if (m_bSyncing) return;  // 20261031 ZJH 程序化摆时不算
            const assembly::AsmRobotMotionDef& r = m_model.def().motion.robot;  // 20261031 ZJH 草稿里的协议
            m_model.setRobotConst(d, r.dRx, r.dRy);  // 20261031 ZJH 只换 Z，另两个用草稿里的
            onDraftChanged();                        // 20261031 ZJH 草稿改了：原因行跟上，建过就起停手定时器
        });
        connect(m_pRobotRx, &QDoubleSpinBox::valueChanged, this, [this](double d) {  // 20261031 ZJH 改了 Rx
            if (m_bSyncing) return;                  // 20261031 ZJH 程序化摆时不算
            const assembly::AsmRobotMotionDef& r = m_model.def().motion.robot;       // 20261031 ZJH 草稿里的协议
            m_model.setRobotConst(r.dZ, d, r.dRy);   // 20261031 ZJH 只换 Rx，另两个用草稿里的
            onDraftChanged();                        // 20261031 ZJH 草稿改了：原因行跟上，建过就起停手定时器
        });
        connect(m_pRobotRy, &QDoubleSpinBox::valueChanged, this, [this](double d) {  // 20261031 ZJH 改了 Ry
            if (m_bSyncing) return;                  // 20261031 ZJH 程序化摆时不算
            const assembly::AsmRobotMotionDef& r = m_model.def().motion.robot;       // 20261031 ZJH 草稿里的协议
            m_model.setRobotConst(r.dZ, r.dRx, d);   // 20261031 ZJH 只换 Ry，另两个用草稿里的
            onDraftChanged();                        // 20261031 ZJH 草稿改了：原因行跟上，建过就起停手定时器
        });
        pRow2->addWidget(m_pRobotZ);                 // 20261031 ZJH Z 框
        pRow2->addWidget(m_pRobotRx);                // 20261031 ZJH Rx 框
        pRow2->addWidget(m_pRobotRy);                // 20261031 ZJH Ry 框
        pRow2->addStretch(1);                        // 20261031 ZJH 靠左
        pV->addLayout(pRow2);                        // 20261031 ZJH 第二行加进协议区
        // 20261028 ZJH P3-h：原来这里第三行的口径说明挪到第一行末尾的 ⓘ
    }
    pCur->pGrid->addWidget(m_pRobotProtoLbl, pCur->nRow, 0);     // 20261031 ZJH 第 0 列：行标签
    pCur->pGrid->addWidget(m_pRobotProtoBox, pCur->nRow, 1);     // 20261031 ZJH 第 1 列：协议区
    ++pCur->nRow;  // 20261031 ZJH 行号下移，后面的行排在它下面
    // ---- 20261014 ZJH Q11a-T5 周期交换的映射（只在运动输出走周期交换时露）：输出块、输入块基址、数值格式、字序 ----
    m_pCyclicLbl = new QLabel(tr("周期交换映射"), pPage);
    m_pCyclicLbl->setAlignment(Qt::AlignLeft | Qt::AlignTop);   // 20261014 ZJH 标签顶对齐（右边两行）
    m_pCyclicBox = new QWidget(pPage);   // 20261014 ZJH 映射区容器
    {
        auto* pV = new QVBoxLayout(m_pCyclicBox);   // 20261014 ZJH 四格一行、约定说明一行
        pV->setContentsMargins(0, 0, 0, 0);   // 20261014 ZJH 贴边
        auto* pRow = new QHBoxLayout();   // 20261014 ZJH 四格一行
        auto mkBase = [this](const QString& strPrefix, const QString& strTip) {   // 20261014 ZJH 一个基址框（回车 / 离焦才算一次改动）
            auto* p = new QSpinBox(m_pCyclicBox);   // 20261014 ZJH 基址框
            p->setRange(0, 65535);   // 20261014 ZJH 寄存器地址范围
            p->setPrefix(strPrefix);   // 20261014 ZJH 前缀说是哪一块
            p->setKeyboardTracking(false);   // 20261014 ZJH 边打字边生效会按半截地址整份重装
            p->setToolTip(strTip);   // 20261014 ZJH 悬停说映射
            connect(p, &QSpinBox::valueChanged, this, [this] {   // 20261014 ZJH 改完（回车 / 离焦）提交
                if (m_bSyncing) return;   // 20261014 ZJH 程序化刷值不算改动
                commitCyclic();   // 20261014 ZJH 整份写进草稿
            });
            return p;   // 20261014 ZJH 交回
        };
        // 20261014 ZJH 输出块基址框
        m_pCyclicOut = mkBase(tr("输出块 "), tr("视觉写的那一块的基址 O：O+0 控制字（bit0 停止）、O+1 序号、O+2 起每根实轴目标两个字"));
        // 20261014 ZJH 输入块基址框
        m_pCyclicIn = mkBase(tr("输入块 "), tr("执行机构写的那一块的基址 I：I+0 状态字（bit0 就绪、bit1 到位、bit2 故障、bit3 运动中）、I+1 回显序号、I+2 故障码、I+3 起每根实际位置两个字"));
        m_pCyclicFormat = new QComboBox(m_pCyclicBox);   // 20261014 ZJH 数值格式下拉
        // 20261014 ZJH 32 位浮点（缺省）
        m_pCyclicFormat->addItem(assembly::asmWordFormatText(assembly::AsmWordFormat::F32), static_cast<int>(assembly::AsmWordFormat::F32));
        // 20261014 ZJH × 1000 整数
        m_pCyclicFormat->addItem(assembly::asmWordFormatText(assembly::AsmWordFormat::I32k), static_cast<int>(assembly::AsmWordFormat::I32k));
        // 20261014 ZJH 悬停说格式
        m_pCyclicFormat->setToolTip(tr("目标与实际位置的数值格式（长度 mm、角度度）：32 位浮点 = 现场总线的 REAL；× 1000 整数同 PLC 通用映射"));
        m_pCyclicOrder = new QComboBox(m_pCyclicBox);   // 20261014 ZJH 字序下拉
        // 20261014 ZJH 低字在前（缺省）
        m_pCyclicOrder->addItem(assembly::asmWordOrderText(assembly::AsmWordOrder::LowFirst), static_cast<int>(assembly::AsmWordOrder::LowFirst));
        // 20261014 ZJH 高字在前
        m_pCyclicOrder->addItem(assembly::asmWordOrderText(assembly::AsmWordOrder::HighFirst), static_cast<int>(assembly::AsmWordOrder::HighFirst));
        // 20261014 ZJH 悬停说字序
        m_pCyclicOrder->setToolTip(tr("一个值占两个字时哪个字在前（照 PLC / 网关的手册选）"));
        connect(m_pCyclicFormat, qOverload<int>(&QComboBox::activated), this, [this] {   // 20261014 ZJH 用户选了格式
            if (m_bSyncing) return;   // 20261014 ZJH 程序化刷值不算改动
            commitCyclic();   // 20261014 ZJH 整份写进草稿
        });
        connect(m_pCyclicOrder, qOverload<int>(&QComboBox::activated), this, [this] {   // 20261014 ZJH 用户选了字序
            if (m_bSyncing) return;   // 20261014 ZJH 程序化刷值不算改动
            commitCyclic();   // 20261014 ZJH 整份写进草稿
        });
        pRow->addWidget(m_pCyclicOut);   // 20261014 ZJH 输出块
        pRow->addWidget(m_pCyclicIn);   // 20261014 ZJH 输入块
        pRow->addWidget(m_pCyclicFormat);   // 20261014 ZJH 格式
        pRow->addWidget(m_pCyclicOrder);   // 20261014 ZJH 字序
        // 20261028 ZJH P3-h（设计 §8，审核 V13）：约定说明收进这一行末尾的 ⓘ（原来是第二行一段常驻折行字；字由 syncMotionRow 按草稿填）
        m_pCyclicNote = new InfoTip(QString(), m_pCyclicBox);   // 20261014 ZJH 约定说明
        pRow->addWidget(m_pCyclicNote, 0, Qt::AlignVCenter);   // 20261028 ZJH 紧跟字序
        pRow->addStretch(1);   // 20261014 ZJH 余下的空白放右边
        pV->addLayout(pRow);   // 20261014 ZJH 第一行
    }
    m_pCyclicLbl->setVisible(false);   // 20261014 ZJH 缺省藏着（运动输出不走周期交换）
    m_pCyclicBox->setVisible(false);   // 20261014 ZJH 映射区也藏
    pCur->pGrid->addWidget(m_pCyclicLbl, pCur->nRow, 0);   // 20261014 ZJH 左列标签
    pCur->pGrid->addWidget(m_pCyclicBox, pCur->nRow, 1);   // 20261014 ZJH 右列映射区
    ++pCur->nRow;   // 20261014 ZJH 下一行
    // ---- 20261014 ZJH Q11b-T4 运动插件的轴映射说明（只在运动输出走运动插件时露；轴号在方案 motion.axisMap 里改，裁定 Q11b-R8） ----
    m_pPluginLbl = new QLabel(tr("运动插件"), pPage);              // 20261014 ZJH 行标签
    m_pPluginLbl->setAlignment(Qt::AlignLeft | Qt::AlignTop);       // 20261014 ZJH 顶对齐
    // 20261028 ZJH P3-h（设计 §8，审核 V13）：轴映射说明收进行标签「运动插件」右边的 ⓘ（原来是右列一段常驻折行字；字由 syncMotionRow 按草稿填进 ⓘ 的提示）
    m_pPluginNote = new InfoTip(QString(), pPage);                   // 20261014 ZJH 说明
    m_pPluginLbl->setVisible(false);                                 // 20261014 ZJH 缺省藏着
    m_pPluginNote->setVisible(false);  // 20261031 ZJH 说明同藏
    pCur->pGrid->addWidget(m_pPluginLbl, pCur->nRow, 0);                         // 20261014 ZJH 左列标签
    pCur->pGrid->addWidget(m_pPluginNote, pCur->nRow, 1, Qt::AlignLeft | Qt::AlignVCenter);   // 20261014 ZJH 右列说明（20261028 ZJH ⓘ 靠左）
    ++pCur->nRow;                                                          // 20261014 ZJH 下一行
    // 20261103 ZJH 三页各自收尾：余下的空白在最下面；所有数值框、下拉、位置数滑块装滚轮守卫
    // （20261012 ZJH Q9a 评审 B-S1：拍照位置表单元格里的下拉与点号框在 rebuildPositionTable 里装；表格自己的滚动条不装：滚表是有意的）
    for (Form* pF : {&fShots, &fCalib, &fPlc}) {
        pF->pGrid->setRowStretch(pF->nRow, 1);                                                // 20261011 ZJH 余下的空白在最下面
        for (QAbstractSpinBox* p : pF->pPage->findChildren<QAbstractSpinBox*>()) guardWheel(p);   // 20261031 ZJH 数值框
        for (QComboBox* p : pF->pPage->findChildren<QComboBox*>()) guardWheel(p);            // 20261031 ZJH 下拉
        for (QSlider* p : pF->pPage->findChildren<QSlider*>()) guardWheel(p);                // 20261031 ZJH 位置数滑块
    }
    *ppShots = fShots.pPage;       // 20261103 ZJH 交回三页
    *ppCalibForm = fCalib.pPage;
    *ppPlc = fPlc.pPage;
}

// 20261103 ZJH P5 ② 标定：上面运控平台表单（原第 1 步那几行），下面原第 3 步——标定方式、标定表、基准位编辑区、标定 Mark 一行、全部开始
QWidget* AsmWizardPage::buildCalibPage(QWidget* pPlatformForm) {
    auto* pPage = new QWidget();    // 20261031 ZJH 这一页（由滚动区接管）
    pPage->setMaximumWidth(1080);   // 20261011 ZJH 同第 1 步
    auto* pV = new QVBoxLayout(pPage);  // 20261031 ZJH 竖排
    pV->addWidget(pPlatformForm);       // 20261103 ZJH P5：运控平台与轴向（标定走位与运动换算按它）在标定页最上
    // 20261026 ZJH P2-f2c（裁定 P2f2-7）：标定方式——这个版本只有模板；二维码 / 棋盘格要 P6（灰着写明，不让选）
    {
        auto* pMethodRow = new QWidget(pPage);  // 20261031 ZJH 标定方式一行
        auto* pMethod = new QHBoxLayout(pMethodRow);  // 20261031 ZJH 横排
        pMethod->setContentsMargins(0, 0, 0, 0);      // 20261031 ZJH 行内不留边
        pMethod->addWidget(new QLabel(tr("标定方式"), pMethodRow));  // 20261031 ZJH 行标签
        m_pCalibMethod = new QComboBox(pMethodRow);              // 20261031 ZJH 标定方式下拉
        m_pCalibMethod->setObjectName(QStringLiteral("wizCalibMethod"));  // 20261031 ZJH 用例按名字找
        m_pCalibMethod->addItem(tr("模板（每台相机一个标定点 Mark）"), QStringLiteral("template"));  // 20261031 ZJH 模板：这个版本唯一可选的
        m_pCalibMethod->addItem(tr("二维码（自动）· P6"), QStringLiteral("qrAuto"));           // 20261031 ZJH 二维码自动（灰着）
        m_pCalibMethod->addItem(tr("全局二维码 · P6"), QStringLiteral("qrGlobal"));          // 20261031 ZJH 全局二维码（灰着）
        m_pCalibMethod->addItem(tr("棋盘格（手动）· P6"), QStringLiteral("chessboard"));       // 20261031 ZJH 棋盘格手动（灰着）
        if (auto* pItems = qobject_cast<QStandardItemModel*>(m_pCalibMethod->model())) {            // 20261031 ZJH 标准项模型才能把单项灰掉
            for (int i = 1; i < m_pCalibMethod->count(); ++i) pItems->item(i)->setEnabled(false);   // 20261026 ZJH 后三项灰着（P6）
        }
        m_pCalibMethod->setToolTip(tr("标定只看标定点自己的 Mark：换配方、重训产品 Mark 都不作废标定；换相机、改运控平台、换方式才要重标"));   // 20261031 ZJH 悬停说明什么情况才要重标
        pMethod->addWidget(m_pCalibMethod);  // 20261031 ZJH 加进这一行
        pMethod->addStretch(1);              // 20261031 ZJH 余下的宽推到右边
        pV->addWidget(pMethodRow);           // 20261031 ZJH 加进页面
    }
    // 20261013 ZJH Q9b 评审 B-I3 / B-M6：写明标定点的 Mark 要与生产拍的 Mark 同一高度；有标定点时走位带的不只是对象 Mark
    // 20261028 ZJH P3-h（设计 §8，审核 V13）：这段说明收进「全部开始」按钮后面的 ⓘ（原来是页顶一段常驻小字，原字原样）
    m_pCalib = new QTableWidget(0, 3, pPage);
    m_pCalib->setHorizontalHeaderLabels({tr("标定"), tr("状态"), tr("基准位")});  // 20261031 ZJH 三列：标定、状态、基准位
    m_pCalib->verticalHeader()->setVisible(false);  // 20261031 ZJH 不要行号
    m_pCalib->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);  // 20261031 ZJH 列宽可拖
    // 20261013 ZJH Q9b-T7 状态列吃剩下的宽（说明长）；基准位列按「(x, y, θ°)」定宽——原来基准位列撑满、状态被挤成两行截断（截图看出）
    m_pCalib->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_pCalib->horizontalHeader()->setStretchLastSection(false);                    // 20261031 ZJH 最后一列不自动撑满
    m_pCalib->setColumnWidth(0, 200);  // 20261031 ZJH 标题列定宽
    m_pCalib->setColumnWidth(2, 220);  // 20261031 ZJH 基准位列定宽
    m_pCalib->setEditTriggers(QAbstractItemView::NoEditTriggers);                  // 20261031 ZJH 只看不改
    m_pCalib->setSelectionMode(QAbstractItemView::NoSelection);                    // 20261031 ZJH 不能选中
    m_pCalib->setMinimumHeight(180);   // 20261031 ZJH 至少显示几行
    pV->addWidget(m_pCalib, 1);        // 20261031 ZJH 表吃满余下的高
    // 20261012 ZJH Q9b-T3 标定基准位编辑区（设计 §1.2）：选相机 → 勾「单独基准位」→ 三个数手填或「读当前」
    auto* pBaseRow = new QWidget(pPage);
    auto* pBase = new QHBoxLayout(pBaseRow);  // 20261031 ZJH 横排
    pBase->setContentsMargins(0, 0, 0, 0);    // 20261031 ZJH 行内不留边
    pBase->addWidget(new QLabel(tr("标定基准位"), pBaseRow));  // 20261031 ZJH 行标签
    m_pBaseCam = new QComboBox(pBaseRow);                 // 20261031 ZJH 相机下拉（数据是标定用的位置名）
    guardWheel(m_pBaseCam);   // 20261012 ZJH 滚页面时指针扫过不换相机
    connect(m_pBaseCam, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int) { syncBaseEditor(); });  // 20261031 ZJH 换相机：编辑区跟过去
    pBase->addWidget(m_pBaseCam);  // 20261031 ZJH 加进这一行
    m_pBaseOwn = new QCheckBox(tr("单独基准位"), pBaseRow);  // 20261031 ZJH 单独基准位勾选
    m_pBaseOwn->setToolTip(tr("勾上：标定走位先走到这个位姿再走 12 步（两台相机离得远、一个基准位拍不全时用）；不勾：与别的相机共用走位前的当前位姿"));        // 20261031 ZJH 悬停说明勾与不勾的区别
    connect(m_pBaseOwn, &QCheckBox::toggled, this, &AsmWizardPage::onBaseOwnToggled);   // 20261013 ZJH Q9b 评审 B-I2
    pBase->addWidget(m_pBaseOwn);                       // 20261031 ZJH 加进这一行
    const QString arrBaseLabel[3] = {QStringLiteral("X"), QStringLiteral("Y"), QStringLiteral("θ")};   // 20261012 ZJH 轴名不译
    for (int k = 0; k < 3; ++k) {                       // 20261031 ZJH X、Y、θ 三个数框
        pBase->addWidget(new QLabel(arrBaseLabel[k], pBaseRow));  // 20261031 ZJH 轴名标签
        auto* pSpin = new QDoubleSpinBox(pBaseRow);               // 20261031 ZJH 数框
        guardWheel(pSpin);                         // 20261012 ZJH 滚页面不改数
        pSpin->setDecimals(3);                     // 20261031 ZJH 三位小数
        pSpin->setRange(-100000.0, 100000.0);      // 20261031 ZJH 范围放宽，越界由走位核
        pSpin->setSuffix(k == 2 ? QStringLiteral(" °") : QStringLiteral(" mm"));  // 20261031 ZJH 前两个 mm，第三个度
        pSpin->setKeyboardTracking(false);         // 20261012 ZJH 敲完回车 / 离开才算一次改动（同 UVW 数框，Q4 评审 B-7）
        pSpin->setObjectName(QStringLiteral("calibBase%1").arg(k));   // 20261013 ZJH 界面用例按名字找
        connect(pSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double) { onBaseEdited(); });  // 20261031 ZJH 改了写进草稿
        m_arrBaseSpin[k] = pSpin;                  // 20261031 ZJH 记下这个框
        pBase->addWidget(pSpin);                   // 20261031 ZJH 加进这一行
    }
    m_pBaseRead = new QPushButton(tr("读当前"), pBaseRow);  // 20261031 ZJH 读当前
    m_pBaseRead->setToolTip(tr("读运动输出此刻的位姿当这台相机的基准位（装配工位要在跑；动作进行中读不了）"));  // 20261031 ZJH 悬停说明读的是什么
    connect(m_pBaseRead, &QPushButton::clicked, this, &AsmWizardPage::onReadPose);  // 20261031 ZJH 点了读平台此刻位姿
    pBase->addWidget(m_pBaseRead);                       // 20261031 ZJH 加进这一行
    m_pBaseWhy = new ElidedChip(pBaseRow);               // 20261031 ZJH 说明 / 原因（会让路）
    pBase->addWidget(m_pBaseWhy, 1);                     // 20261031 ZJH 吃满余下的宽
    pV->addWidget(pBaseRow);  // 20261031 ZJH 加进页面
    // 20261023 ZJH P2-f1 标定用的 Mark：标定走位拍的是标定来源的 Mark，没训过整次标定作废——在这一步就地训（不用跳到别的步）
    // 20261104 ZJH P5-2：每个标定来源一张卡（训没训、最近一帧小图），点「训练」在下面就地做它的模板（宿主摆），做完「收起」
    pV->addWidget(withInfoTip(new QLabel(tr("标定模板"), pPage),
                              tr("标定走位拍的是这些 Mark（每个标定来源一张：对象位置或标定点）——没训过拍不到、整次标定作废。"
                                 "点卡上的「训练」在下面就地框选、训练，回测通过就生效；有一张没训，PLC 发的标定当场拒（错误码 20）。"), pPage));
    m_pCalibCards = new AsmMarkCards(pPage);   // 20261104 ZJH 标定模板卡
    m_pCalibCards->setObjectName(QStringLiteral("asmCalibCards"));   // 20261104 ZJH 用例 / 截图按名字找
    m_pCalibCards->setThumbFn([this](const QString& strSt) { return m_hooks.fnThumbnail ? m_hooks.fnThumbnail(strSt) : QImage(); });   // 20261104 ZJH 小图走组合根（没接上 = 不画）
    connect(m_pCalibCards, &AsmMarkCards::trainRequested, this, &AsmWizardPage::requestTemplateFor);   // 20261104 ZJH 点了「训练」：请宿主就地开
    connect(m_pCalibCards, &AsmMarkCards::closeRequested, this, &AsmWizardPage::templateClosed);       // 20261104 ZJH 点了「收起」
    connect(m_pCalibCards, &AsmMarkCards::grabRequested, this, [this](const QString& strPos) { startGrabs({strPos}); });   // 20261104 ZJH P5-4 点了「拍」
    connect(m_pCalibCards, &AsmMarkCards::locatorPicked, this, &AsmWizardPage::pickCardLocator);   // 20261105 ZJH P6-1 标定卡也能换（只给三种匹配）
    pV->addWidget(m_pCalibCards);              // 20261104 ZJH 摆在参数与状态行上面
    // 20261109 ZJH 对位 Mark 工具链（用户 11-09 拍板「标定点也做」）：开着的那张卡下面一条——链头是匹配才能加工具
    m_pChainCalib = new AsmMarkChainBar(pPage);
    m_pChainCalib->setObjectName(QStringLiteral("asmCalibChainBar"));   // 20261109 ZJH 用例 / 截图按名字找
    wireChainBar(m_pChainCalib, m_pCalibCards);   // 20261109 ZJH 点芯片 / 加删 / 取数交钩子
    m_pChainCalib->hide();                        // 20261109 ZJH 有卡开着才露
    pV->addWidget(m_pChainCalib);
    // 20261106 ZJH 现场简化 P4（用户 11-06「全套流程执行应该是PLC触发控制软件上只需要做好模板选好单位幂，移动步长等就可以了」）：
    // 「全部开始」去掉——标定由 PLC 发命令字 6；这一页只填走位步长与 PLC 整数倍率，下面一行说此刻的状态
    auto* pParamRow = new QWidget(pPage);     // 20261106 ZJH 走位步长与倍率一行
    auto* pParam = new QHBoxLayout(pParamRow);  // 20261106 ZJH 横排
    pParam->setContentsMargins(0, 0, 0, 0);     // 20261106 ZJH 行内不留边
    pParam->addWidget(new QLabel(tr("走位步长"), pParamRow));   // 20261106 ZJH 行标签
    const QString arrStepLabel[3] = {QStringLiteral("X"), QStringLiteral("Y"), QStringLiteral("θ")};   // 20261106 ZJH 轴名不译
    for (int k = 0; k < 3; ++k) {               // 20261106 ZJH X、Y、θ 三个数框（范围、位数同「标定走位」节点的参数声明）
        pParam->addWidget(new QLabel(arrStepLabel[k], pParamRow));   // 20261106 ZJH 轴名
        auto* pSpin = new QDoubleSpinBox(pParamRow);                 // 20261106 ZJH 数框
        guardWheel(pSpin);                                           // 20261106 ZJH 滚页面不改数
        pSpin->setDecimals(k == 2 ? 3 : 4);                          // 20261106 ZJH mm 四位、度三位
        pSpin->setRange(k == 2 ? 0.01 : 0.001, k == 2 ? 30.0 : 50.0);   // 20261106 ZJH 同参数声明
        pSpin->setSingleStep(k == 2 ? 0.1 : 0.05);                   // 20261106 ZJH 点上下箭头一格
        pSpin->setSuffix(k == 2 ? QStringLiteral(" °") : QStringLiteral(" mm"));   // 20261106 ZJH 单位
        pSpin->setKeyboardTracking(false);                           // 20261106 ZJH 敲完回车 / 离开才算一次改动
        pSpin->setObjectName(QStringLiteral("calibStep%1").arg(k));  // 20261106 ZJH 用例按名字找
        connect(pSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this, k](double) { onCalibStepEdited(k); });   // 20261106 ZJH 改了写进节点参数
        m_arrStepSpin[k] = pSpin;                                    // 20261106 ZJH 记下
        pParam->addWidget(pSpin);                                    // 20261106 ZJH 加进这一行
    }
    pParam->addSpacing(16);                                          // 20261106 ZJH 与倍率隔开
    pParam->addWidget(new QLabel(tr("PLC 整数倍率 ×10^"), pParamRow));   // 20261106 ZJH 前面固定「×10^」（用户 11-06：后面填 1–4）
    m_pIntExp = new QSpinBox(pParamRow);                             // 20261106 ZJH 指数框
    guardWheel(m_pIntExp);                                           // 20261106 ZJH 滚页面不改数
    m_pIntExp->setRange(assembly::kPlcIntExpMin, assembly::kPlcIntExpMax);   // 20261106 ZJH 只收 1–4
    m_pIntExp->setValue(assembly::kPlcIntExpDefault);                // 20261106 ZJH 缺省 3
    m_pIntExp->setKeyboardTracking(false);                           // 20261106 ZJH 敲完才算
    m_pIntExp->setObjectName(QStringLiteral("calibIntExp"));         // 20261106 ZJH 用例按名字找
    connect(m_pIntExp, qOverload<int>(&QSpinBox::valueChanged), this, &AsmWizardPage::onIntExpEdited);   // 20261106 ZJH 改了写进草稿
    pParam->addWidget(m_pIntExp);                                    // 20261106 ZJH 加进这一行
    m_pIntExpHint = noteLabel(QString(), pParamRow);                 // 20261106 ZJH 换算提示（随填的数换）
    m_pIntExpHint->setObjectName(QStringLiteral("calibIntExpHint"));   // 20261106 ZJH 用例按名字找
    pParam->addWidget(m_pIntExpHint, 1);                             // 20261106 ZJH 吃满余下的宽
    // 20261106 ZJH 步长与倍率各是什么、改了什么时候起作用——收进 ⓘ
    pParam->addWidget(new InfoTip(tr("走位步长：标定走位每一步平台挪多少（X / Y 毫米、θ 度），改了就生效、可撤销；Mark 走出视野就调小，九点挤成一团就调大。"
                                     "PLC 整数倍率：PLC 寄存器里放整数——轴位、偏差乘 10^n 取整写进去，读回时除 10^n；n 填 1–4（缺省 3 = ×1000），"
                                     "要和 PLC 程序里的换算一致，改了就生效（工位重新装配）。"), pParamRow), 0, Qt::AlignVCenter);
    pV->addWidget(pParamRow);                                        // 20261106 ZJH 加进页面
    auto* pRunRow = new QWidget(pPage);     // 20261106 ZJH 状态一行
    auto* pRun = new QHBoxLayout(pRunRow);  // 20261031 ZJH 横排
    pRun->setContentsMargins(0, 0, 0, 0);   // 20261031 ZJH 行内不留边
    pRun->addWidget(new QLabel(tr("标定状态"), pRunRow));   // 20261106 ZJH 行标签（原来这里是「全部开始」按钮）
    // 20261028 ZJH P3-h：标定做什么、只拍目标的相机怎么标、单独基准位——收进 ⓘ（20261106 ZJH 现场简化 P4：改成 PLC 发命令字 6）
    pRun->addWidget(new InfoTip(tr("标定由 PLC 发命令字 6 触发：平台按标定走位带着对象 / 标定点的 Mark 走一遍，能标的相机一次标完（同一台相机管的目标随对象一起标）；"
                                   "只拍目标的相机用标定点标（平台 / 机械手带一个 Mark 进它的视野，在第 1 步加；这个 Mark 要和这台相机生产时拍的 Mark 在同一高度，"
                                   "高度差会让比例差一截）。两台相机离得远、一个基准位拍不全时，给它设单独的标定基准位。标定没做完也能先做别的步。"), pRunRow), 0, Qt::AlignVCenter);
    m_pCalibWhy = new ElidedChip(pRunRow);  // 20261031 ZJH 状态 / 原因（会让路）
    m_pCalibWhy->setObjectName(QStringLiteral("calibStatus"));   // 20261106 ZJH 用例 / 截图按名字找
    pRun->addWidget(m_pCalibWhy, 1);        // 20261031 ZJH 吃满余下的宽
    pV->addWidget(pRunRow);                 // 20261031 ZJH 加进页面
    return pPage;  // 20261031 ZJH 交给页栈
}

// 20261103 ZJH P5 ③ 产品 Mark（原第 4 步）：一键调优、去训练 Mark、目标+对象基准行
QWidget* AsmWizardPage::buildMarkPage() {
    auto* pPage = new QWidget();    // 20261031 ZJH 这一页（由滚动区接管）
    pPage->setMaximumWidth(1080);   // 20261011 ZJH 同第 1 步
    auto* pV = new QVBoxLayout(pPage);  // 20261031 ZJH 竖排
    // ---- 一键调优（Q5）----
    auto* pTuneRow = new QWidget(pPage);  // 20261031 ZJH 一键调优一行
    auto* pTune = new QHBoxLayout(pTuneRow);  // 20261031 ZJH 横排
    pTune->setContentsMargins(0, 0, 0, 0);    // 20261031 ZJH 行内不留边
    m_pAutoTune = new QPushButton(tr("一键调优"), pTuneRow);  // 20261031 ZJH 一键调优
    m_pAutoTuneWhy = noteLabel(QString(), pTuneRow);      // 20261031 ZJH 它的原因 / 出处
    connect(m_pAutoTune, &QPushButton::clicked, this, &AsmWizardPage::onAutoTune);   // 20261012 ZJH Q5-T7
    pTune->addWidget(m_pAutoTune);                        // 20261031 ZJH 加进这一行
    pTune->addWidget(m_pAutoTuneWhy, 1);                  // 20261031 ZJH 说明吃满余下的宽
    pV->addWidget(pTuneRow);                 // 20261031 ZJH 加进页面
    m_pAutoTuneResult = new QLabel(pPage);   // 20261012 ZJH Q5-T7：按完之后的汇总写在按钮下面
    m_pAutoTuneResult->setWordWrap(true);    // 20261031 ZJH 汇总可能多行：折行
    m_pAutoTuneResult->setTextInteractionFlags(Qt::TextSelectableByMouse);  // 20261031 ZJH 字可以选中复制
    m_pAutoTuneResult->hide();               // 20261012 ZJH 没按过不占地方
    pV->addWidget(m_pAutoTuneResult);        // 20261031 ZJH 加进页面
    // ---- 去训练 Mark ----
    // 20261026 ZJH P2-f2c：这一步只管产品 Mark（标定点的 Mark 在第 3 步训，标定只看它）
    // 20261028 ZJH P3-h（设计 §8，审核 V13）：这一步的说明收进短标题「产品 Mark」后面的 ⓘ（原来是一段常驻小字，原字原样）；训练按钮照旧排在它下面
    pV->addWidget(withInfoTip(new QLabel(tr("产品 Mark"), pPage),
                              tr("产品 Mark 随配方：每个拍照位置一张卡，点「训练」在下面就地做它的模板——框选、训练、回测通过就生效，参数在模板图右边、改了就生效，做完点「收起」。"
                                 "卡上可换定位方式：形状 / 灰度 / 形变匹配要训练；找圆、找矩形、找顶点、Blob 质心不用训练，点「设置」在下面就地调框与参数。"
                                 "标定点的 Mark 在「② 标定」，标定不靠这里的 Mark。"), pPage));
    m_pMarkCards = new AsmMarkCards(pPage);    // 20261104 ZJH P5-2 产品 Mark 卡
    m_pMarkCards->setThumbFn([this](const QString& strSt) { return m_hooks.fnThumbnail ? m_hooks.fnThumbnail(strSt) : QImage(); });   // 20261104 ZJH 小图走组合根
    connect(m_pMarkCards, &AsmMarkCards::trainRequested, this, &AsmWizardPage::requestTemplateFor);   // 20261104 ZJH 点了「训练」：请宿主就地开
    connect(m_pMarkCards, &AsmMarkCards::closeRequested, this, &AsmWizardPage::templateClosed);       // 20261104 ZJH 点了「收起」
    connect(m_pMarkCards, &AsmMarkCards::grabRequested, this, [this](const QString& strPos) { startGrabs({strPos}); });   // 20261104 ZJH P5-4 点了「拍」
    // 20261104 ZJH 卡上换定位方式：与 ① 位置表那一列同一处（草稿里按位置名找到那一行改，停手 0.8 s 生效）
    connect(m_pMarkCards, &AsmMarkCards::locatorPicked, this, &AsmWizardPage::pickCardLocator);   // 20261105 ZJH P6-1 与 ② 标定卡同一处
    pV->addWidget(m_pMarkCards);               // 20261104 ZJH 加进页面
    // 20261109 ZJH 对位 Mark 工具链（用户 11-09「海康对位能组合不同算法工具再选数据」，摆法 A）：开着的那张卡下面一条——工具芯片、加工具、Mark 取数
    m_pChainMark = new AsmMarkChainBar(pPage);
    m_pChainMark->setObjectName(QStringLiteral("asmMarkChainBar"));   // 20261109 ZJH 用例 / 截图按名字找
    wireChainBar(m_pChainMark, m_pMarkCards);     // 20261109 ZJH 点芯片 / 加删 / 取数交钩子
    m_pChainMark->hide();                         // 20261109 ZJH 有卡开着才露
    pV->addWidget(m_pChainMark);
    // ---- 20261026 ZJH P2-g3 目标+对象的基准：每个目标+对象位置一行（当前这件 / 图像中心 / 填数），进撤销栈、记审计 ----
    // 20261102 ZJH 第 2 刀 P1（A8）：换成与检查器共用的基准面板——数框改完离开（或停手 0.8 s）就写进去，没有「填入」
    m_pRefPanel = new AsmRefPanel(pPage);         // 20261102 ZJH 基准面板
    m_pRefPanel->setObjectName(QStringLiteral("wizRefPanel"));   // 20261102 ZJH 用例按名字找它
    connect(m_pRefPanel, &AsmRefPanel::message, this, [this](const QString& strText, int nLevel) { showMessage(strText, nLevel); });   // 20261102 ZJH 结论写进提示行
    connect(m_pRefPanel, &AsmRefPanel::referenceChanged, this, [this] { computeFacts(false); syncStrip(); });   // 20261102 ZJH 设上了：步骤条跟上（20261106 ZJH 试跑门随试跑撤了）
    pV->addWidget(m_pRefPanel);                   // 20261102 ZJH 加进页面
    pV->addStretch(1);  // 20261031 ZJH 余下的高推到下面
    return pPage;  // 20261031 ZJH 交给页栈
}

// 20261103 ZJH P5 ④ 闭环试对：闭环 / 复检开关（原第 2 步那一行）、拾取示教与试跑（原第 5 步）
QWidget* AsmWizardPage::buildLoopPage() {
    auto* pPage = new QWidget();    // 20261103 ZJH 这一页（由滚动区接管）
    pPage->setMaximumWidth(1080);   // 20261103 ZJH 同 ①
    auto* pV = new QVBoxLayout(pPage);  // 20261103 ZJH 竖排
    auto* pSecRow = new QWidget(pPage);
    auto* pSec = new QHBoxLayout(pSecRow);  // 20261031 ZJH 横排
    pSec->setContentsMargins(0, 0, 0, 0);   // 20261031 ZJH 行内不留边
    m_pLoop = new QCheckBox(tr("闭环对位（可选）"), pSecRow);  // 20261031 ZJH 闭环对位勾选
    connect(m_pLoop, &QCheckBox::toggled, this, [this](bool bOn) {  // 20261031 ZJH 勾 / 取消：草稿的闭环段跟着改
        if (m_bSyncing) return;                        // 20261031 ZJH 程序化摆时不算
        m_model.setLoop(bOn);   // 20261011 ZJH 闭环段跟着它
        onDraftChanged();       // 20261031 ZJH 草稿改了：原因行跟上，建过就起停手定时器
    });
    m_pRecheck = new QCheckBox(tr("复检"), pSecRow);  // 20261031 ZJH 复检勾选
    // 20261103 ZJH P5：复检在这里也能改（与 ① 的「复检」芯片同一处：都改草稿的复检段）
    connect(m_pRecheck, &QCheckBox::toggled, this, [this](bool bOn) {
        if (m_bSyncing) return;       // 20261103 ZJH 程序化摆时不算
        m_model.setRecheck(bOn);      // 20261103 ZJH 复检段跟着它
        syncTemplateChips();          // 20261103 ZJH ① 的复检芯片跟上（只改按下态，不重摆）
        onDraftChanged();             // 20261103 ZJH 草稿改了：原因行跟上，停手生效
    });
    pSec->addWidget(m_pLoop);        // 20261031 ZJH 闭环勾选
    pSec->addSpacing(16);            // 20261031 ZJH 两个勾选之间空一段
    pSec->addWidget(m_pRecheck);     // 20261031 ZJH 复检勾选
    // 20261028 ZJH P3-h：主干怎么生成、可选段、卡槽在哪挂——收进这一行末尾的 ⓘ
    // 20261103 ZJH P5：说法跟着新的六步改（阶段板挪进了「⑥ 运行」）
    pSec->addWidget(new InfoTip(tr("主干按工艺模板生成、锁定；闭环 / 复检是可选的段（不生成，它对应的动作就发不了：关闭环「全流程」发不了，PLC 用「计算」自己走位）。"
                                   "卡槽在「⑥ 运行」的阶段板上挂。改了就生效。"), pSecRow), 0, Qt::AlignVCenter);
    pSec->addStretch(1);                        // 20261031 ZJH 余下的宽推到右边
    pV->addWidget(pSecRow);                     // 20261031 ZJH 加进页面
    // ---- 20261106 ZJH 现场简化 P5（AlignSim 实测：超限缺省 ±5 mm，15 mm 来料全判超限、界面改不了）：超限上下限就地改，停手生效 ----
    auto* pLimRow = new QWidget(pPage);          // 20261106 ZJH 超限一行
    auto* pLim = new QHBoxLayout(pLimRow);       // 20261106 ZJH 横排
    pLim->setContentsMargins(0, 0, 0, 0);        // 20261106 ZJH 行内不留边
    pLim->addWidget(new QLabel(tr("超限"), pLimRow));   // 20261106 ZJH 行标签
    const QString arrLimAxis[3] = {QStringLiteral("X"), QStringLiteral("Y"), QStringLiteral("θ")};   // 20261106 ZJH 轴名不译
    for (int k = 0; k < 3; ++k) {                // 20261106 ZJH X、Y、θ
        pLim->addSpacing(k == 0 ? 4 : 12);
        pLim->addWidget(new QLabel(arrLimAxis[k], pLimRow));   // 20261106 ZJH 轴名
        for (int m = 0; m < 2; ++m) {            // 20261106 ZJH 0 下限、1 上限
            auto* pSpin = new QDoubleSpinBox(pLimRow);
            guardWheel(pSpin);                   // 20261106 ZJH 滚页面不改数
            pSpin->setDecimals(3);               // 20261106 ZJH 三位小数
            pSpin->setRange(-100000.0, 100000.0);   // 20261106 ZJH 放宽，下限 ≤ 上限由校验核
            pSpin->setSingleStep(1.0);           // 20261106 ZJH 点一下 1 mm / 1°
            pSpin->setSuffix(k == 2 ? QStringLiteral(" °") : QStringLiteral(" mm"));   // 20261106 ZJH 单位
            pSpin->setKeyboardTracking(false);   // 20261106 ZJH 敲完离开才算
            pSpin->setObjectName(QStringLiteral("loopLimit%1%2").arg(k).arg(m));   // 20261106 ZJH 用例按名字找
            connect(pSpin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this](double) { onLimitsEdited(); });   // 20261106 ZJH 改了写进草稿
            m_arrLimitSpin[k][m] = pSpin;        // 20261106 ZJH 记下
            pLim->addWidget(pSpin);              // 20261106 ZJH 加进这一行
            if (m == 0) pLim->addWidget(new QLabel(QStringLiteral("~"), pLimRow));   // 20261106 ZJH 下限 ~ 上限
        }
    }
    pLim->addWidget(new InfoTip(tr("对位求出的单次修正量（平台坐标：X / Y 毫米、θ 度）超出这个范围就判超限（NG、平台不动）；来料偏得多就放宽。改了就生效"), pLimRow), 0, Qt::AlignVCenter);
    pLim->addStretch(1);                         // 20261106 ZJH 靠左
    pV->addWidget(pLimRow);                      // 20261106 ZJH 加进页面
    // ---- 20261104 ZJH P5-3 关键参数：对位求解、补偿、超限判定、闭环、复检各一张卡——参数不另存一份，「打开」进那个节点的工作区改 ----
    m_pKeyTitle = withInfoTip(new QLabel(tr("关键参数"), pPage),
                              tr("每一步背后仍是流程节点：这里列它们此刻的几个关键参数（精度、最多几轮、补偿……）。"
                                 "点「打开」中间换成那个节点的工作区，在那里改、改了就生效；左上「返回对位」回来。"), pPage);
    pV->addWidget(m_pKeyTitle);                 // 20261104 ZJH 标题（没有卡时藏）
    m_pKeyParams = new AsmKeyParams(pPage);     // 20261104 ZJH 关键参数卡
    connect(m_pKeyParams, &AsmKeyParams::openRequested, this, &AsmWizardPage::nodeRequested);   // 20261104 ZJH 「打开」交给宿主
    pV->addWidget(m_pKeyParams);                // 20261104 ZJH 加进页面
    // ---- 20261013 ZJH Q9c-T6 拾取示教（有拾取段才露）：先记抓取位、移开、再示教；20261013 ZJH Q9c 评审 B-I2 挪到试跑上面、加「拾取」 ----
    m_pTeachRow = new QWidget(pPage);   // 20261031 ZJH 示教一行的容器
    auto* pTeach = new QHBoxLayout(m_pTeachRow);  // 20261031 ZJH 横排
    pTeach->setContentsMargins(0, 0, 0, 0);       // 20261031 ZJH 行内不留边
    pTeach->addWidget(new QLabel(tr("拾取示教"), m_pTeachRow));  // 20261031 ZJH 行标签
    m_pGripBtn = new QPushButton(tr("记抓取位"), m_pTeachRow);   // 20261031 ZJH 记抓取位
    m_pGripBtn->setObjectName(QStringLiteral("wizRecordGrip"));  // 20261031 ZJH 用例按名字找
    connect(m_pGripBtn, &QPushButton::clicked, this, &AsmWizardPage::onRecordGrip);  // 20261031 ZJH 点了记平台此刻位姿
    pTeach->addWidget(m_pGripBtn);  // 20261031 ZJH 加进这一行
    m_pTeachBtn = new QPushButton(tr("示教（拍料 → 写进当前朝向那一槽）"), m_pTeachRow);            // 20261031 ZJH 示教
    m_pTeachBtn->setObjectName(QStringLiteral("wizPickTeach"));                      // 20261031 ZJH 用例按名字找
    connect(m_pTeachBtn, &QPushButton::clicked, this, &AsmWizardPage::onPickTeach);  // 20261031 ZJH 点了发示教动作
    pTeach->addWidget(m_pTeachBtn);  // 20261031 ZJH 加进这一行
    m_pPickTryBtn = new QPushButton(tr("拾取"), m_pTeachRow);   // 20261013 ZJH Q9c 评审 B-I2：示教完当场拾一次看抓取位姿
    m_pPickTryBtn->setObjectName(QStringLiteral("wizPickTry"));                      // 20261031 ZJH 用例按名字找
    connect(m_pPickTryBtn, &QPushButton::clicked, this, &AsmWizardPage::onPickTry);  // 20261031 ZJH 点了发拾取动作
    pTeach->addWidget(m_pPickTryBtn);  // 20261031 ZJH 加进这一行
    m_pTeachWhy = new ElidedChip(m_pTeachRow);  // 20261031 ZJH 示教的说明 / 结果（会让路）
    pTeach->addWidget(m_pTeachWhy, 1);          // 20261031 ZJH 吃满余下的宽
    m_pTeachRow->hide();                        // 20261031 ZJH 缺省藏着，有拾取段才露
    pV->addWidget(m_pTeachRow);                 // 20261031 ZJH 加进页面
    // 20261106 ZJH 现场简化 P4（用户 11-06「试跑也撤掉，按钮太多现场都分不清」）：试跑一行去掉——对位让 PLC 发「计算」/「全流程」试，模板在模板页「测试」
    pV->addStretch(1);  // 20261031 ZJH 余下的高推到下面
    m_pLoopLay = pV;    // 20261109 ZJH CPK 统计 P2：记下这一页的竖排（宿主给的页底那一块插在弹簧之前）
    for (QAbstractSpinBox* p : pPage->findChildren<QAbstractSpinBox*>()) guardWheel(p);   // 20261103 ZJH 数框不吃滚轮（同 ①）
    return pPage;  // 20261103 ZJH 交给页栈
}

// 20261109 ZJH CPK 统计 P2：④ 页底一块（见头文件）
void AsmWizardPage::setLoopFootBlock(QWidget* pFoot) {
    if (pFoot == m_pLoopFoot) return;              // 20261109 ZJH 同一个：不动
    if (m_pLoopFoot && m_pLoopLay) {               // 20261109 ZJH 有旧的
        m_pLoopLay->removeWidget(m_pLoopFoot);     // 20261109 ZJH 摘下
        m_pLoopFoot->hide();                       // 20261109 ZJH 藏起
    }
    m_pLoopFoot = pFoot;                           // 20261109 ZJH 记下
    if (!pFoot || !m_pLoopLay) return;             // 20261109 ZJH 清空 / 页还没建：到此为止
    pFoot->setParent(m_pLoopLay->parentWidget());  // 20261109 ZJH 换父进 ④ 页（普通部件，没有原生窗口）
    m_pLoopLay->insertWidget(m_pLoopLay->count() - 1, pFoot, 0);   // 20261109 ZJH 插在末尾弹簧之前、不伸缩（拾取示教下面）
    pFoot->show();                                 // 20261109 ZJH 露出（页本身藏着时它跟着不可见）
}

// 20261103 ZJH P5 ⑥ 运行：还差什么 / 全部就绪、精度体检（阶段板与工步追踪由运行画面摆在这一页下面，不在本页里）
QWidget* AsmWizardPage::buildRunPage() {
    auto* pPage = new QWidget();        // 20261103 ZJH 这一页（由滚动区接管）
    auto* pH = new QHBoxLayout(pPage);  // 20261103 ZJH 一行横排：那一句、精度体检、说明
    pH->setContentsMargins(0, 0, 0, 0); // 20261103 ZJH 不留边
    m_pRunReady = new ElidedChip(pPage);   // 20261103 ZJH 「还差：…」/「全部就绪」（随事实换的状态行：最多两行，放不下省略）
    m_pRunReady->setObjectName(QStringLiteral("asmRunReady"));   // 20261103 ZJH 用例按名字找
    m_pRunReady->setMaxLines(2);           // 20261103 ZJH 两行
    pH->addWidget(m_pRunReady, 1);      // 20261103 ZJH 吃满余下的宽
    m_pPrecision = new QPushButton(tr("精度体检"), pPage);   // 20261103 ZJH 设计 §4 P1：精度体检从编辑器顶栏挪进「运行」
    m_pPrecision->setObjectName(QStringLiteral("asmPrecision"));                      // 20261103 ZJH 用例按名字找
    m_pPrecision->setIcon(themedIcon(QString::fromLatin1(icons::kCheckup)));          // 20261103 ZJH 同顶栏那一颗的图标
    // 20261103 ZJH 悬停说明九步体检的内容（同顶栏那一颗）
    m_pPrecision->setToolTip(tr("九步精度排查：对金样、重复性、拟合残差、动静态差、内参、手眼残差、旋转中心、当量与间隙、贴合释放；结果导出报告"));
    connect(m_pPrecision, &QPushButton::clicked, this, [this] { emit precisionRequested(); });   // 20261103 ZJH 交给宿主开体检页
    pH->addWidget(m_pPrecision);        // 20261103 ZJH 摆在那一句右边
    // 20261103 ZJH 下面摆的是什么
    pH->addWidget(new InfoTip(tr("下面是阶段板（动作条：拍目标 / 拍对象 / 计算 / 复检 / 全流程 / 标定，各阶段工步卡，挂卡槽，机台页）与工步追踪；"
                                 "点工步卡在中间看它的参数与检查器"), pPage), 0, Qt::AlignVCenter);
    return pPage;  // 20261103 ZJH 交给页栈
}

// ============================================================================
// 进出与同步
// ============================================================================

// 20261103 ZJH P5：对着方案里的一个对位工位（见头文件）
void AsmWizardPage::openStation(const QString& strStation) {
    m_vecGrabQueue.clear();   // 20261104 ZJH P5-4 排着要拍的是上一个工位的位置：不拍了（在拍的那一张回来照常收尾）
    // 20261011 ZJH 没有权限：页面只读（入口本来就要「编辑流程」，这是第二道闸）
    const bool bPermit = !m_hooks.fnPermit || m_hooks.fnPermit();  // 20261031 ZJH 钩子没接上按有权限
    m_pPages->setEnabled(bPermit);  // 20261031 ZJH 没权限：各页只读
    assembly::AssemblyDef d;        // 20261103 ZJH 方案里那份（读不到 = 不是对位工位 / 不在方案里）
    const bool bReadable = !strStation.isEmpty() && m_hooks.fnDefOf && m_hooks.fnDefOf(strStation, &d);
    if (!bReadable) {               // 20261103 ZJH 读不到：不再对着任何工位
        if (m_model.created()) detach();   // 20261103 ZJH 原来对着一个：复位
        syncAll();                  // 20261103 ZJH 整页按空白刷（步骤全灰、主干空）
        return;                     // 20261103 ZJH 没东西可对
    }
    if (m_model.created() && m_model.createdName() == strStation) {   // 20261103 ZJH 还是这个工位：只读回、不换步
        reloadFromSolution();       // 20261103 ZJH 方案里那份可能改过
        // 20261104 ZJH 评审 3：宿主每次摆中间都叫到这里——只算轻的（训没训、标没标在换步 / 生效 / 方案变了 / 露面时重问）
        computeFacts(false);
        syncAll();                  // 20261103 ZJH 整页刷
        return;                     // 20261103 ZJH 留在原来那一步
    }
    // 20261103 ZJH 换了工位：上一个的停手改动先生效（写进的是上一个工位：此刻 createdName 还是它）。
    // 20261104 ZJH 评审 1：生效那一跳的重铺留在左栏此刻选中的工位（宿主按 reloadStationsStayPut 接）；生效不了的换过去就没了——明说
    QString strCarry;               // 20261104 ZJH 上一个工位的改动怎么样了（换过去之后和提示一起说）
    bool bCarryLost = false;        // 20261104 ZJH 上一个工位的改动丢了（提示报错误级）
    if (m_model.created()) {
        const QString strOld = m_model.createdName();   // 20261104 ZJH 上一个工位
        m_mapStepOf.insert(strOld, m_eStep);             // 20261104 ZJH 评审：记下它停在哪一步（换回来接着那一步）
        if (m_bApplyPending) {
            m_pDebounce->stop();    // 20261103 ZJH 停手定时器别再到点生效第二次
            applyDraft();           // 20261103 ZJH 当场生效
            // 20261104 ZJH 还挂着 = 没生效（草稿不合法 / 动作进行中 / 被拒）：说 applyDraft 记下的原因（忙时那句「改动留着」换过去就不成立了，改说动作进行中）
            const bool bBusyNow = m_hooks.fnBusy && m_hooks.fnBusy();
            bCarryLost = m_bApplyPending;   // 20261104 ZJH 下面 detach 会把它清掉
            strCarry = bCarryLost ? tr("「%1」的改动没生效、已丢掉（%2）").arg(strOld, bBusyNow ? tr("动作进行中") : m_strApplyWhy)
                                  : tr("「%1」的改动已生效").arg(strOld);
        }
    }
    detach();                       // 20261103 ZJH 页面复位（上一个工位的试跑、汇总、待确认都不带过来）
    m_model.markCreated(strStation);   // 20261103 ZJH 对着它（名字锁住：建好之后不改名）
    reloadFromSolution();           // 20261103 ZJH 读回方案里那份（带位置工位名）
    computeFacts(true);             // 20261103 ZJH 六步事实（训没训、标没标都问一次）
    // 20261103 ZJH 停在第一个没做完的一步（都做完停在运行）；20261104 ZJH 来过的工位回到离开时那一步；
    // 没有「编辑流程」权限停在 ⑥ 运行（①–⑤ 只读，阶段板上的动作与原来工作台上一样能点）
    m_eStep = !bPermit ? AsmStep::Run : m_mapStepOf.value(strStation, asmNextStep(m_facts));
    syncAll();                      // 20261103 ZJH 整页按读回的那份刷并翻到那一步
    const QString strHow = bPermit ? tr("「%1」：改了停手 0.8 秒就生效；点上面的步骤或左边的主干卡换一步").arg(strStation)
                                   : tr("要「编辑流程」权限才能改对位工位");   // 20261103 ZJH 有权限说怎么改，没有说缺哪项
    showMessage(strCarry.isEmpty() ? strHow : strCarry + tr("；") + strHow, (bCarryLost || !bPermit) ? 3 : 0);   // 20261104 ZJH 丢了改动 / 没权限报错误级
    emit stepChanged(m_eStep);      // 20261103 ZJH 宿主按这一步摆中间
}

// 20261103 ZJH 不再对着任何工位：重取上下文、模型复位、清掉上一个工位留下的状态（原「开一张空白新建」）
void AsmWizardPage::detach() {
    // 20261012 ZJH Q9a 评审 B-I1：换工位时收回页内的焦点——「正在输入就不回填」不能把上一个工位敲了一半的字带到新工位
    if (QWidget* pFocus = QApplication::focusWidget(); pFocus && isAncestorOf(pFocus)) pFocus->clearFocus();
    const QStringList lstSt = m_hooks.fnStations ? m_hooks.fnStations() : QStringList();     // 20261011 ZJH 方案里的工位名
    const QStringList lstCam = m_hooks.fnCameras ? m_hooks.fnCameras() : QStringList();       // 20261011 ZJH 相机名
    const QStringList lstCh = m_hooks.fnChannels ? m_hooks.fnChannels() : QStringList();      // 20261011 ZJH 通道名
    m_model.setTextChannels(m_hooks.fnTextChannels ? m_hooks.fnTextChannels() : QStringList());   // 20261012 ZJH Q9a-T3 文本通道（机械手运动输出的候选）
    loadIoDevices();   // 20261013 ZJH Q10a-T6 IO 设备（硬触发同步的候选）；20261014 ZJH 评审 B-S1 带输出路数
    m_model.reset(lstSt, lstCam, lstCh);   // 20261011 ZJH 缺省名、缺省定义
    m_bApplyPending = false;               // 20261031 ZJH 没有待生效的改动
    m_pDebounce->stop();    // 20261031 ZJH 停手定时器停
    m_eBusy = Busy::None;   // 20261011 ZJH 不再等哪次完成
    m_strCalibSeenSt.clear();   // 20261106 ZJH 现场简化 P4：换了工位，标定结局重新「头一次看」
    m_defApplied = assembly::AssemblyDef();   // 20261011 ZJH 没对着工位：方案里没有它
    m_vecTableRows.clear();                   // 20261011 ZJH 表格必须按新草稿重摆
    m_lstTableCameras.clear();    // 20261031 ZJH 相机候选也重比
    m_pAutoTuneResult->clear();   // 20261012 ZJH Q5 评审 B-9：上一个工位的一键调优汇总不留
    m_pAutoTuneResult->hide();            // 20261031 ZJH 收起汇总区
    setChip(m_pTeachWhy, QString(), 0);   // 20261013 ZJH Q9c 评审 B-M9：上一个工位的示教提示不留（新工位点示教会回「先记抓取位」）
    setChip(m_pShotWhy, QString(), 0);    // 20261106 ZJH 现场走查（对位2 / 对位3 的 ① 还写着「对位1-标定点1 拍了一张」）：上一个工位的拍照结果不留
    disarmTemplateChip();                  // 20261013 ZJH Q9c 评审 B-I1：模板切换的待确认作废
    setChip(m_pTplNote, QString(), 0);     // 20261031 ZJH 芯片旁那一句清掉
    m_mapTrained.clear();                  // 20261104 ZJH P5-2 训没训的缓存作废
    m_strTplOpenStation.clear();           // 20261104 ZJH P5-2 宿主说开着的模板也作废（换工位时宿主自己收）
    m_strTplOpenNode.clear();
    m_nCalibDoneCache = 0;                 // 20261103 ZJH 标没标的缓存作废
    m_nCalibCanCache = 0;
    m_bUntrainedDirty = true;              // 20261103 ZJH 标定来源的 Mark 重问
    m_eStep = AsmStep::Shots;              // 20261103 ZJH 回第 ① 步
    computeFacts(false);                   // 20261103 ZJH 事实回「没有工位」
}

// 20261031 ZJH 方案变了：推到下一拍再读回
void AsmWizardPage::solutionChanged() {
    // 20261011 ZJH 推到下一拍：可能正处在阶段板改卡槽、或本页改设置的回调链里（当场重排会抽走调用方手里的控件）
    if (m_bReloadQueued) return;  // 20261031 ZJH 已排过：不重复排
    m_bReloadQueued = true;       // 20261031 ZJH 记下已排
    QTimer::singleShot(0, this, &AsmWizardPage::doSolutionChanged);  // 20261031 ZJH 下一拍真去做
}

// 20261014 ZJH 方案里的设备 / 序列候选变了：重取候选、刷相关几行（见头文件）
void AsmWizardPage::contextChanged() {
    // 20261107 ZJH P1 子代理报（检测工位 PLC 工具里建了通道，⑤ 还说「方案里还没有 PLC 通道」）：comm 段也会变——字读写 / 文本通道一起重取
    //（原来只重取 IO 设备）；草稿不动
    m_model.setTextChannels(m_hooks.fnTextChannels ? m_hooks.fnTextChannels() : QStringList());
    m_model.setContext(m_hooks.fnStations ? m_hooks.fnStations() : QStringList(), m_hooks.fnCameras ? m_hooks.fnCameras() : QStringList(),
                       m_hooks.fnChannels ? m_hooks.fnChannels() : QStringList());
    loadIoDevices();   // 20261014 ZJH Q10c 评审 B-m4：IO 设备、输出路数、采集序列与问题
    syncSyncRow();     // 20261014 ZJH 相机同步一行（设备候选）
    syncAcqRow();      // 20261014 ZJH 采集序列一行（候选与灰）
    syncTriggerRow();  // 20261107 ZJH 触发来源：「PLC · 通用映射」能不能选、通道候选
    syncMotionRow();   // 20261107 ZJH 运动输出同理
    syncChannelNote();    // 20261107 ZJH IO 设备 / 通道变了：⑤ 说明行跟上
    syncStep1Problem();   // 20261014 ZJH 原因行（序列可不可用）
}

// 20261031 ZJH 方案变了的真正处理：没对着工位只换上下文，对着就读回方案里那份
void AsmWizardPage::doSolutionChanged() {
    m_bReloadQueued = false;  // 20261031 ZJH 排的这一拍到了
    if (!m_model.created()) {  // 20261031 ZJH 没对着工位
        // 20261011 ZJH 只换上下文（工位名、相机、通道），草稿不动
        m_model.setTextChannels(m_hooks.fnTextChannels ? m_hooks.fnTextChannels() : QStringList());   // 20261012 ZJH Q9a-T3
        loadIoDevices();   // 20261013 ZJH Q10a-T6 IO 设备（硬触发同步的候选）；20261014 ZJH 评审 B-S1 带输出路数
        // 20261031 ZJH 换工位名、相机、通道上下文
        m_model.setContext(m_hooks.fnStations ? m_hooks.fnStations() : QStringList(), m_hooks.fnCameras ? m_hooks.fnCameras() : QStringList(),
                           m_hooks.fnChannels ? m_hooks.fnChannels() : QStringList());
        return;       // 20261031 ZJH 草稿不动
    }
    reloadFromSolution();                    // 20261031 ZJH 对着工位：读回方案里那份
    if (!m_model.created()) {                // 20261103 ZJH 工位没了（别处删了 / 换了方案）
        syncAll();                           // 20261103 ZJH 整页按空白刷
        return;
    }
    m_bUntrainedDirty = true;                // 20261103 ZJH 位置工位可能换了：标定来源的 Mark 重问
    computeFacts(true);                      // 20261103 ZJH 六步事实重算（位置、标定、Mark 都可能变了）
    syncAll();                               // 20261031 ZJH 整页刷
}

// 20261031 ZJH 对着工位时读回方案里那份：重取上下文，没有待生效的改动时草稿也换成它
void AsmWizardPage::reloadFromSolution() {
    if (!m_model.created()) return;                  // 20261031 ZJH 没对着工位：没东西可读
    const QString strName = m_model.createdName();   // 20261011 ZJH 对着的工位
    assembly::AssemblyDef d;                         // 20261011 ZJH 方案里那份
    if (!m_hooks.fnDefOf || !m_hooks.fnDefOf(strName, &d)) {  // 20261031 ZJH 读不到 = 工位已不在方案里
        detach();     // 20261103 ZJH 工位没了：不再对着它（左栏会换到别的工位，宿主再 openStation）
        return;       // 20261031 ZJH 已复位
    }
    m_model.setTextChannels(m_hooks.fnTextChannels ? m_hooks.fnTextChannels() : QStringList());   // 20261012 ZJH Q9a-T3
    loadIoDevices();   // 20261013 ZJH Q10a-T6 IO 设备（硬触发同步的候选）；20261014 ZJH 评审 B-S1 带输出路数
    // 20261031 ZJH 换工位名、相机、通道上下文
    m_model.setContext(m_hooks.fnStations ? m_hooks.fnStations() : QStringList(), m_hooks.fnCameras ? m_hooks.fnCameras() : QStringList(),
                       m_hooks.fnChannels ? m_hooks.fnChannels() : QStringList());
    m_defApplied = d;                          // 20261011 ZJH Q2e 评审 B-I5：②–⑥ 按方案里这份摆
    if (!m_bApplyPending) m_model.setDef(d);   // 20261011 ZJH 有没应用的改动时不覆盖用户的草稿（同拍照位置表）
}

QString AsmWizardPage::stationName() const { return m_model.created() ? m_model.createdName() : m_model.name(); }  // 20261031 ZJH 对着的工位名，否则草稿名

// 20261103 ZJH P5 去某一步：停手里的改动先生效（看到的就是方案里的），再翻页、告诉宿主
void AsmWizardPage::goToStep(AsmStep eStep) {
    if (static_cast<int>(eStep) < 0 || static_cast<int>(eStep) >= kAsmStepCount) return;   // 20261103 ZJH 越界不理
    if (m_bApplyPending) {    // 20261011 ZJH 换页之前把没应用的改动生效
        m_pDebounce->stop();  // 20261031 ZJH 停手定时器别再到点生效第二次
        applyDraft();         // 20261031 ZJH 当场生效
    }
    const bool bChanged = eStep != m_eStep;   // 20261103 ZJH 真换了一步
    m_eStep = eStep;                          // 20261103 ZJH 记下
    if (eStep == AsmStep::Calib) m_bUntrainedDirty = true;   // 20261023 ZJH P2-f1 进 ② 标定：标定来源的 Mark 重问一次
    computeFacts(true);                       // 20261103 ZJH 换一步时事实整份重算（训没训也重问：可能刚训完）
    syncAll();                                // 20261031 ZJH 整页刷并翻到这一页
    if (bChanged) emit stepChanged(eStep);    // 20261103 ZJH 宿主按这一步摆中间（⑥ 摆阶段板）
}

// 20261031 ZJH 按模型把各页的控件都刷一遍，再翻到当前步那一页
void AsmWizardPage::syncAll() {
    m_bSyncing = true;   // 20261011 ZJH 程序化刷控件：不当成用户改动
    syncStep1();         // 20261031 ZJH 表单三页（① ② 上半 ⑤）
    syncSections();      // 20261103 ZJH ④ 闭环 / 复检开关
    syncStep3();         // 20261031 ZJH ② 标定
    syncStep4();         // 20261031 ZJH ③ 产品 Mark（顺带 ④ 试跑的门）
    m_bSyncing = false;  // 20261031 ZJH 刷完
    m_pPages->setCurrentIndex(static_cast<int>(m_eStep));   // 20261103 ZJH 当前这一页（下标 = AsmStep）
    syncStrip();         // 20261103 ZJH 步骤条、主干卡跟上
}

// 20261103 ZJH P5 重算六步的事实。bHeavy：训没训（要重列全方案模板清单）、标没标（读标定库）也重问；否则用上回问到的
void AsmWizardPage::computeFacts(bool bHeavy) {
    AsmStepFacts f;                           // 20261103 ZJH 这一回的事实
    f.bAttached = m_model.created();          // 20261103 ZJH 对着工位没有
    const assembly::AssemblyDef& def = m_defApplied;   // 20261103 ZJH 按方案里现行那份（同标定表、试跑门）
    const QString strName = stationName();    // 20261103 ZJH 工位名
    QStringList lstCams;                      // 20261103 ZJH 用到的相机
    QSet<int> setPoints;                      // 20261103 ZJH 配成的点号
    int nGrabbed = 0;                         // 20261103 ZJH 拍到过图的位置数（20261104 ZJH 本次运行内拍到过就算：重铺清掉最近一帧不倒退）
    const bool bSizeHook = static_cast<bool>(m_hooks.fnImageSize);   // 20261103 ZJH 看得到拍没拍过
    for (const assembly::AsmPosition& p : def.vecPositions) {        // 20261103 ZJH 逐个位置
        if (p.eRole == assembly::AsmRole::Calib) continue;           // 20261103 ZJH 标定点不算拍照位置（只在标定走位时拍）
        ++f.nShots;                                                  // 20261103 ZJH 一个拍照位置
        if (!lstCams.contains(p.strCamera)) lstCams << p.strCamera;  // 20261103 ZJH 相机去重
        // 20261103 ZJH 目标 / 对象 / 目标+对象按点号配点（料的点号是 Mark 序号，不算）
        if (p.eRole != assembly::AsmRole::Part && p.nPoint > 0) setPoints.insert(p.nPoint);
        const QString strPosSt = positionStationOf(p);                // 20261104 ZJH 这个位置的位置工位
        if (f.bAttached && bSizeHook && m_hooks.fnImageSize(strPosSt).isValid()) m_setShotSeen.insert(strPosSt);   // 20261104 ZJH 此刻有一帧：记下
        if (f.bAttached && m_setShotSeen.contains(strPosSt)) ++nGrabbed;   // 20261103 ZJH 位置工位拍到过图
    }
    f.nCameras = static_cast<int>(lstCams.size());   // 20261103 ZJH 相机台数
    f.nPoints = static_cast<int>(setPoints.size());  // 20261103 ZJH 点数
    // 20261104 ZJH 评审 2：一个都还没拍过（重开软件、产线没起）也算看不到——只按表判，不让刚打开的工位停在 ①
    f.nGrabbed = (bSizeHook && nGrabbed > 0) ? nGrabbed : -1;
    if (bHeavy && f.bAttached) {                     // 20261103 ZJH 重的几样这一回重问
        // 20261103 ZJH 标定：按标定表（同 ② 的表）数能标的、标完的
        const QVector<AsmWizardCalibKey> vecHave = m_hooks.fnCalibKeys ? m_hooks.fnCalibKeys(strName) : QVector<AsmWizardCalibKey>();
        int nCan = 0;    // 20261103 ZJH 能标的行
        int nDone = 0;   // 20261103 ZJH 其中标完的
        for (const AsmWizardCalibRow& r : AsmWizardModel::calibRowsOf(def, vecHave)) {   // 20261103 ZJH 逐行
            if (!r.bCanCalib) continue;   // 20261103 ZJH 这样标不了的（手眼标定等）不算
            ++nCan;                       // 20261103 ZJH 能标
            if (r.bDone) ++nDone;         // 20261103 ZJH 标完了
        }
        m_nCalibCanCache = nCan;          // 20261103 ZJH 记下
        m_nCalibDoneCache = nDone;
        refreshTrainedCache(def);         // 20261104 ZJH P5-2 各位置 Mark 训没训（卡片、③ 的判据、② 的开始门同一份）
    }
    f.nCalibCan = f.bAttached ? m_nCalibCanCache : 0;      // 20261103 ZJH 用问到的（没对着工位 = 0）
    f.nCalibDone = f.bAttached ? m_nCalibDoneCache : 0;
    // 20261103 ZJH 产品 Mark：要训的（不含标定点、找顶点）训了几个；20261104 ZJH 读缓存——钩子没接上、有一个没问过 = 看不到
    int nTrained = 0;                                           // 20261104 ZJH 训过的
    bool bTrainedUnknown = !m_hooks.fnMarkTrained;              // 20261104 ZJH 看不到
    for (const assembly::AsmPosition& p : def.vecPositions) {   // 20261103 ZJH 逐个位置（便宜：只读缓存）
        if (p.eRole == assembly::AsmRole::Calib || !assembly::asmLocatorTrained(p.strLocator)) continue;   // 20261103 ZJH 标定点 / 找顶点不用训产品 Mark（20261105 ZJH P6-1 几何类都不用训）
        ++f.nMarks;                                             // 20261103 ZJH 要训的一个
        const int nOne = trainedOf(p);                          // 20261104 ZJH 它训没训
        if (nOne < 0) bTrainedUnknown = true;                   // 20261104 ZJH 没问过
        else nTrained += nOne;                                  // 20261104 ZJH 训过记一个
    }
    f.nMarksTrained = (f.bAttached && !bTrainedUnknown) ? nTrained : -1;   // 20261103 ZJH 用问到的
    // 20261103 ZJH 目标+对象没设基准的（同试跑门的判法：第一个没设的点名）
    // 20261104 ZJH 评审 2：读不到引擎变量（没接上 / 产线没装配上）不算「都设了」——有目标+对象位置时记成看不到
    const bool bNeedRef = std::any_of(def.vecPositions.cbegin(), def.vecPositions.cend(),
                                      [](const assembly::AsmPosition& p) { return p.eRole == assembly::AsmRole::TargetRef; });   // 20261104 ZJH 有要设基准的位置
    if (f.bAttached && bNeedRef) {
        assembly::AsmVarsData v;   // 20261103 ZJH 此刻的引擎变量
        if (m_hooks.fnVarsOf && m_hooks.fnVarsOf(strName, &v, nullptr)) {   // 20261103 ZJH 读得到才核
            const QString strNoRef = assembly::asmMissingReference(def, v);   // 20261103 ZJH 第一个没设的（空 = 都设了）
            if (!strNoRef.isEmpty()) f.lstRefMissing << strNoRef;
        } else {
            f.bRefUnknown = true;  // 20261104 ZJH 看不到
        }
    }
    f.bHasCore = def.hasCore();                                  // 20261103 ZJH 有没有核心段
    // 20261103 ZJH 最近一次完成是计算 / 全流程 / 拾取成功：记下这个工位这一回成功算过（20261104 ZJH 评审 2：只看「有过」，PLC 接着发拍照也不倒退）
    if (f.bAttached && m_hooks.fnStatus) {
        const AsmStatusView v = m_hooks.fnStatus(strName);       // 20261103 ZJH 此刻的状态
        const assembly::AsmAction eA = v.last.req.eAction;       // 20261103 ZJH 最近一次完成的动作
        const bool bAlignAction = eA == assembly::AsmAction::Compute || eA == assembly::AsmAction::Full || eA == assembly::AsmAction::Pick;   // 20261106 ZJH 计算 / 全流程 / 拾取
        if (v.last.nReqId > 0 && v.last.bOk && bAlignAction) {
            m_setAlignOkSeen.insert(strName);                    // 20261104 ZJH 记下
        }
        // 20261106 ZJH 现场走查（AlignSim：精度 0.005 太严、11 次全判 NG，④ 还说「让 PLC 发一次」）：最近一次没成——④ 说错误码与原因
        if (v.last.nReqId > 0 && !v.last.bOk && bAlignAction) {
            f.strAlignNg = v.last.strErr.isEmpty() ? tr("错误码 %1 %2").arg(static_cast<int>(v.last.eErr)).arg(assembly::errText(v.last.eErr))
                                                   : tr("错误码 %1 %2：%3").arg(static_cast<int>(v.last.eErr)).arg(assembly::errText(v.last.eErr), v.last.strErr);
        }
    }
    f.bAlignOkSeen = f.bAttached && m_setAlignOkSeen.contains(strName);   // 20261104 ZJH 这一回成功算过
    f.strTriggerId = m_model.triggerId();   // 20261103 ZJH 触发来源（草稿：与 ⑤ 的控件一致）
    f.strMotionId = m_model.motionId();     // 20261103 ZJH 运动输出
    for (const assembly::AsmChoice& c : m_model.triggerChoices()) if (c.strId == f.strTriggerId) f.strTriggerText = c.strLabel;   // 20261103 ZJH 显示名
    for (const assembly::AsmChoice& c : m_model.motionChoices()) if (c.strId == f.strMotionId) f.strMotionText = c.strLabel;      // 20261103 ZJH 显示名
    m_facts = f;   // 20261103 ZJH 记下
}

// 20261103 ZJH 宿主叫：整份重算并刷
void AsmWizardPage::refreshFacts() {
    m_bUntrainedDirty = true;   // 20261103 ZJH 标定来源的 Mark 也重问
    computeFacts(true);         // 20261103 ZJH 重的也问
    syncStrip();                // 20261103 ZJH 步骤条、主干卡跟上
    syncMarkCards();            // 20261104 ZJH P5-2 ③ 的卡（训没训）
    refreshCalibGate();         // 20261104 ZJH P5-2 ② 的卡与开始门（缓存刚问过，不重问）
}

// 20261103 ZJH P5 步骤条、主干卡、⑥ 那一句按事实刷（不重算事实）
void AsmWizardPage::syncStrip() {
    m_pStrip->setFacts(m_facts);     // 20261103 ZJH 六颗签与「下一步」
    m_pStrip->setCurrent(m_eStep);   // 20261103 ZJH 当前这一步按下
    if (m_pRunReady) {   // 20261103 ZJH ⑥ 那一句（悬停看全文）
        m_pRunReady->setChipText(asmStepHint(AsmStep::Run, m_facts));
        m_pRunReady->setToolTip(m_pRunReady->chipText());
    }
    if (m_pPrecision) m_pPrecision->setEnabled(m_facts.bAttached);               // 20261103 ZJH 对着工位才能体检
    emit factsChanged();             // 20261103 ZJH 告诉宿主（底栏、别的部件）
    if (!m_pRail) return;            // 20261103 ZJH 没交主干栏：到此为止
    // 20261103 ZJH 主干栏的标题：工艺模板 · 运控平台（照原型「对位主干（引导对位 + 复检 · XYθ 运控平台）」）
    QString strPlat;                 // 20261103 ZJH 平台的显示名
    for (const assembly::AsmChoice& c : m_model.platformChoices()) if (c.strId == m_model.platformId()) strPlat = c.strLabel;
    const QString strTitle = m_model.created() ? tr("对位主干（%1 · %2）").arg(assembly::asmTemplateText(m_defApplied), strPlat) : tr("对位主干");
    m_pRail->setCards(strTitle, m_model.created() ? asmTrunkCards(m_defApplied, m_facts) : QVector<AsmTrunkCardRow>());   // 20261103 ZJH 没对着工位：空
    m_pRail->selectStep(m_eStep);    // 20261103 ZJH 选中这一步的卡（④ 已选中的复检 / 拾取卡留着）
}

// 20261031 ZJH 表单三页：模板芯片、平台、位置数与表、触发 / 同步 / 采集 / 运动各行、原因行
void AsmWizardPage::syncStep1() {
    // 20261103 ZJH P5：工位名不在这一页了（「加工位」框里起名，建好不改）
    syncTemplateChips();   // 20261013 ZJH Q9c-T6 四个模板芯片
    syncAlignRow();        // 20261107 ZJH S1 对位方式一行（认出的方式与 Mark 数）
    syncPlatform();   // 20261011 ZJH Q4-T6 平台按钮、轴向按钮、UVW 参数区
    // 20261011 ZJH 位置数与表
    {
        const QSignalBlocker blk(m_pCount);  // 20261031 ZJH 程序化摆：挡住滑块的信号
        m_pCount->setValue(m_model.positionCount());  // 20261031 ZJH 位置数照草稿
    }
    m_pCountLbl->setText(tr("%1 个").arg(m_model.positionCount()));  // 20261031 ZJH 滑块旁的「N 个」
    // 20261011 ZJH Q2e 评审 B-I3：表上显示的行（名 / 相机 / 用途 / 点号）与相机候选都没变就不整张重摆——重摆会删掉单元格部件，
    // 正在输入的位置名、展开着的下拉一起没了（停手生效后的读回、方案重铺、换页都会走到这里）
    auto sameShown = [](const QVector<assembly::AsmPosition>& a, const QVector<assembly::AsmPosition>& b) {
        if (a.size() != b.size()) return false;  // 20261031 ZJH 行数不同：变了
        for (qsizetype i = 0; i < a.size(); ++i) {  // 20261031 ZJH 逐行比
            const assembly::AsmPosition& p = a.at(i);  // 20261031 ZJH 表上这一行
            const assembly::AsmPosition& q = b.at(i);  // 20261031 ZJH 草稿里这一行
            // 20261014 ZJH Q10b-T6 安装方式也在表上
            // 20261026 ZJH P2-g3 看哪个 Mark、目标从哪来也在表上
            if (p.strName != q.strName || p.strCamera != q.strCamera || p.eRole != q.eRole || p.nPoint != q.nPoint || p.eMount != q.eMount
                || p.strLookAt != q.strLookAt || p.bTargetEvery != q.bTargetEvery || p.strLocator != q.strLocator) {   // 20261027 ZJH A2-a2b
                return false;  // 20261031 ZJH 有一项不同：变了
            }
        }
        return true;   // 20261031 ZJH 都一样
    };
    if (!sameShown(m_vecTableRows, m_model.def().vecPositions) || m_lstTableCameras != m_model.cameras()) rebuildPositionTable();  // 20261031 ZJH 表上的行或相机候选变了才整张重摆
    syncShotCards();     // 20261104 ZJH P5-4 拍照位置卡（位置没变只改字）
    syncExposureRow();   // 20261104 ZJH P5-4 曝光框
    syncTriggerRow();  // 20261011 ZJH 触发来源下拉与通道（20261012 ZJH Q9a-T4 候选按来源种类、机器人请求说明）
    syncSyncRow();     // 20261013 ZJH Q10a-T6 相机同步
    syncAcqRow();      // 20261014 ZJH Q10c-T4 采集序列
    syncMotionRow();   // 20261012 ZJH Q9a-T3 运动输出、运动通道（候选按输出种类）、机械手协议区
    syncChannelNote();   // 20261107 ZJH 两个下拉下面的说明行（缺什么说什么）
    syncStep1Problem();  // 20261031 ZJH 原因行与「下一步」跟上
}

// 20261031 ZJH 选项下拉：目录（键、显示名、能不能选）变了才重填，没变只对当前项（重填会收起展开着的下拉）
void AsmWizardPage::fillChoiceCombo(QComboBox* pCombo, const QVector<assembly::AsmChoice>& vec, const QString& strCur) {
    QStringList lstSig;   // 20261011 ZJH 目录的指纹：键、显示名、能不能选
    for (const assembly::AsmChoice& c : vec) lstSig << c.strId + QLatin1Char('|') + c.strLabel + QLatin1Char('|') + (c.bAvailable ? QLatin1Char('1') : QLatin1Char('0'));  // 20261031 ZJH 每项拼一行指纹
    const QString strSig = lstSig.join(QLatin1Char('\n'));  // 20261031 ZJH 整份指纹
    const QSignalBlocker blk(pCombo);                       // 20261031 ZJH 摆的时候挡住下拉的信号
    if (pCombo->property("choiceSig").toString() != strSig) {  // 20261031 ZJH 指纹变了才重填
        pCombo->clear();  // 20261031 ZJH 清空重填
        for (const assembly::AsmChoice& c : vec) {             // 20261031 ZJH 逐项加
            pCombo->addItem(c.strLabel, c.strId);              // 20261031 ZJH 显示名，数据是键
            const int nIdx = pCombo->count() - 1;              // 20261031 ZJH 刚加的这一项的下标
            if (!c.bAvailable) {  // 20261031 ZJH 不能选的项
                if (auto* pModel = qobject_cast<QStandardItemModel*>(pCombo->model())) {       // 20261031 ZJH 标准项模型才能把单项灰掉
                    if (QStandardItem* pItem = pModel->item(nIdx)) pItem->setEnabled(false);   // 20261011 ZJH 灰掉
                }
                pCombo->setItemData(nIdx, c.strWhyNot, Qt::ToolTipRole);   // 20261011 ZJH 悬停说出处
            }
        }
        pCombo->setProperty("choiceSig", strSig);  // 20261031 ZJH 记下这次的指纹
    }
    pCombo->setCurrentIndex(std::max(0, pCombo->findData(strCur)));  // 20261031 ZJH 选中当前那项（找不到落第一项）
}

// 20261031 ZJH 通道下拉：候选加上方案里没有了的当前值，候选变了才重填
void AsmWizardPage::fillChannelCombo(QComboBox* pCombo, QStringList lstCand, const QString& strCur) {
    if (!strCur.isEmpty() && !lstCand.contains(strCur)) lstCand << strCur;   // 20261011 ZJH 方案里没有了也照实显示
    const QSignalBlocker blk(pCombo);  // 20261031 ZJH 摆的时候挡住下拉的信号
    QStringList lstNow;   // 20261011 ZJH 下拉此刻的项
    for (int i = 0; i < pCombo->count(); ++i) lstNow << pCombo->itemText(i);  // 20261031 ZJH 逐项取显示文字
    if (lstNow != lstCand) {           // 20261031 ZJH 候选变了才重填
        pCombo->clear();               // 20261031 ZJH 清空
        pCombo->addItems(lstCand);     // 20261031 ZJH 换成新候选
    }
    pCombo->setCurrentIndex(std::max(0, pCombo->findText(strCur)));  // 20261031 ZJH 选中当前那条（找不到落第一项）
}

// 20261031 ZJH 换到这种运动输出时用哪条通道：记过的是候选就留着，否则挑第一条能用的
QString AsmWizardPage::motionChannelFor(const QString& strId) const {
    // 20261012 ZJH Q9a-T3 这种输出的候选（20261014 ZJH Q11b-T4 运动插件：方案里的运动设备）
    const QStringList lst = strId == QStringLiteral("robot") ? m_model.textChannels() : (strId == QStringLiteral("plugin") ? m_model.motionDevices() : m_model.channels());
    // 20261012 ZJH Q9a-T4 机械手运动输出避开机器人请求那条（裁定 Q9a-R5）
    const assembly::AssemblyDef& d = m_model.def();
    const QString strAvoid = (strId == QStringLiteral("robot") && d.robotReq.bEnabled) ? d.robotReq.strChannel : QString();  // 20261031 ZJH 机械手运动且开了机器人请求：避开请求那条
    // 20261012 ZJH Q9a 评审 B-M1：PLC 与机械手各记各的通道（共用一个字段时绕 PLC 一圈回来，选过的那条就丢了）
    return pickChannel(lst, m_model.motionChannelMemo(strId), strAvoid);
}

// 20261031 ZJH 换到这种触发来源时用哪条通道：机器人请求避开机械手运动输出那条
QString AsmWizardPage::triggerChannelFor(const QString& strId) const {
    const bool bRobot = strId == QStringLiteral("robot");   // 20261012 ZJH Q9a-T4 机器人请求
    const assembly::AssemblyDef& d = m_model.def();         // 20261031 ZJH 草稿
    // 20261018 ZJH Q13e-T5 数字 I/O：候选是方案里的 IO 设备（草稿里的优先）
    if (strId == QStringLiteral("io")) return pickChannel(m_model.ioDevices(), d.io.strDevice, QString());
    const QStringList lst = bRobot ? m_model.textChannels() : m_model.channels();   // 20261012 ZJH 这种来源的候选
    const QString strCur = bRobot ? d.robotReq.strChannel : d.plc.strChannel;      // 20261012 ZJH 草稿里的
    const QString strAvoid = (bRobot && d.motion.eKind == assembly::AsmMotionKind::Robot) ? d.motion.strChannel : QString();   // 20261012 ZJH 避开运动那条
    return pickChannel(lst, strCur, strAvoid);  // 20261031 ZJH 留着草稿的，否则挑第一条能用的
}

// 20261031 ZJH 触发来源一行：下拉、通道、机器人请求说明与数字 I/O 一行（程序化刷值，先藏后露）
void AsmWizardPage::syncTriggerRow() {
    const bool bWasSyncing = m_bSyncing;         // 20261031 ZJH 记下进来时的同步标志，结束时还原
    m_bSyncing = true;   // 20261012 ZJH 程序化刷值（不当成用户改动）
    const QString strId = m_model.triggerId();   // 20261012 ZJH manual / plc / robot
    const bool bRobot = strId == QStringLiteral("robot");           // 20261031 ZJH 此刻是机器人请求
    const bool bIo = strId == QStringLiteral("io");   // 20261018 ZJH Q13e-T5 数字 I/O
    const assembly::AssemblyDef& d = m_model.def();    // 20261018 ZJH 草稿
    fillChoiceCombo(m_pTrigger, withNewPlcChoice(m_model.triggerChoices()), strId);   // 20261012 ZJH 目录变了才重填（20261107 ZJH 末尾带「新建 PLC 通道…」）
    // 20261018 ZJH Q13e-T5 候选按来源：文本通道 / IO 设备 / 字读写通道
    fillChannelCombo(m_pTrigChannel, bRobot ? m_model.textChannels() : (bIo ? m_model.ioDevices() : m_model.channels()),
                     bRobot ? d.robotReq.strChannel : (bIo ? d.io.strDevice : d.plc.strChannel));
    // 20261018 ZJH 下拉的悬停提示也按来源（IO 设备不能是 IO 控制线用的那一台）
    m_pTrigChannel->setToolTip(bRobot ? tr("机械手发请求的文本通道（不能与机械手运动输出同一条）")
                                      : (bIo ? tr("接 PLC 线的 IO 设备（方案 io 段里的；不能是 IO 控制线 line_io.json 用的那台）") : tr("PLC 命令字走的通信通道")));
    // 20261012 ZJH 先藏后露（互相取代的控件先露后藏那一下会把窗口撑开）
    if (!bRobot) {
        m_pReqLbl->setVisible(false);  // 20261031 ZJH 藏行标签
        m_pReqNote->setVisible(false);  // 20261031 ZJH 藏说明
    }
    if (!bIo) {   // 20261018 ZJH Q13e-T5 数字 I/O 一行同理先藏
        m_pIoLbl->setVisible(false);   // 20261018 ZJH 不是数字 I/O：藏行标签
        m_pIoBox->setVisible(false);   // 20261018 ZJH 藏这一行
    }
    m_pTrigChannel->setVisible(strId == QStringLiteral("plc") || bRobot || bIo);   // 20261018 ZJH 三种外部触发都要选通道 / 设备；手动不要
    // 20261106 ZJH 现场简化 P5：命令字基址只在 PLC 命令字时露，值照草稿（正在敲不覆盖）
    m_pPlcBaseLbl->setVisible(strId == QStringLiteral("plc"));
    m_pPlcBase->setVisible(strId == QStringLiteral("plc"));
    if (!m_pPlcBase->hasFocus()) m_pPlcBase->setValue(d.plc.nBase);
    refreshBaseClash();   // 20261106 ZJH 撞没撞
    if (bIo) {   // 20261018 ZJH 数字 I/O：按草稿刷这一行，再露出来
        // 20261018 ZJH Q13e-T5 一行按草稿刷：输入线、动作（目录按工段）、四根输出；知道路数就把框收到「路数 − 1」
        const assembly::AsmIoAction first = d.io.vecActions.value(0);   // 20261018 ZJH 第一根动作线（没有 = 缺省）
        const int nOut = m_model.ioOutputCount(d.io.strDevice);          // 20261018 ZJH −1 = 不知道
        const int nIn = m_model.ioInputCount(d.io.strDevice);            // 20261018 ZJH Q13e 评审 B-M9：输入路数（−1 = 不知道）
        // 20261018 ZJH 框的上限收到「路数 − 1」（不知道路数用缺省上限 63）；Q13e 评审 A-I6：草稿里已经超出的线号照实显示（不让框把它夹成别的数、
        // 下次改别的格时把夹过的值写回草稿），由第 1 步的原因行点名
        const int nOutMax = nOut >= 0 ? nOut - 1 : 63;   // 20261018 ZJH 输出框的上限
        const QVector<QPair<QSpinBox*, int>> vecOutBoxes = {{m_pIoBusy, d.io.nBusy}, {m_pIoDone, d.io.nDone}, {m_pIoOk, d.io.nOk}, {m_pIoNg, d.io.nNg}};   // 20261018 ZJH 框 → 草稿里的线号
        for (const auto& pr : vecOutBoxes) pr.first->setMaximum(std::max(nOutMax, pr.second));   // 20261018 ZJH 逐个收上限（不小于草稿值）
        m_pIoIn->setMaximum(std::max(nIn >= 0 ? nIn - 1 : 63, first.nLine));   // 20261018 ZJH 输入框同理
        if (!isEditing(m_pIoIn)) m_pIoIn->setValue(first.nLine);   // 20261018 ZJH 正在输入的框不回填（不打断用户）
        fillChoiceCombo(m_pIoAction, m_model.ioActionChoices(), QString::number(first.nAction));   // 20261018 ZJH 动作目录按工段，选中草稿里的动作
        if (!isEditing(m_pIoBusy)) m_pIoBusy->setValue(d.io.nBusy);   // 20261018 ZJH 忙
        if (!isEditing(m_pIoDone)) m_pIoDone->setValue(d.io.nDone);   // 20261018 ZJH 完成
        if (!isEditing(m_pIoOk)) m_pIoOk->setValue(d.io.nOk);         // 20261018 ZJH OK
        if (!isEditing(m_pIoNg)) m_pIoNg->setValue(d.io.nNg);         // 20261018 ZJH NG
        m_pIoLbl->setVisible(true);   // 20261018 ZJH 刷好了再露（先藏后露）
        m_pIoBox->setVisible(true);   // 20261018 ZJH 这一行露出
    }
    if (bRobot) {                     // 20261031 ZJH 机器人请求：写口径说明再露
        const assembly::AsmRobotReqDef& r = m_model.def().robotReq;   // 20261012 ZJH 草稿里的请求设置
        // 20261012 ZJH Q9a 评审 B-M11 / B-1：说清各字段的口径（x / y / rz 只有计算、全流程有意义；偏差与它们同一个坐标系；品种 0 = 不换）
        // 20261013 ZJH Q9c 评审 B-M1：动作 1–8 + 9 / GRIP 记抓取位；拾取（8）的 x / y / rz 是抓取位姿、dx / dy / dd 是料偏差
        // 20261028 ZJH P3-h：说明写进 ⓘ 的提示（原来 setText 到常驻折行标签）
        m_pReqNote->setTip(tr("机械手发「%1 <动作> [品种] [件号]」（动作 1–8 或 TARGET / OBJECT / COMPUTE / RECHECK / FULL / CALIB / PICKTEACH / PICK；"
                               "9 或 GRIP = 记抓取位；品种写 0 或 1——品种已并进配方，写 2 起回错误码 3、换型用配方号）；做完视觉回「%2」，判 NG / 出错 / 忙回「%3」。x / y / rz 是运控平台前三根实轴的目标"
                               "（机械手平台 = 控制器坐标）：计算、全流程是放置 / 对位的目标，拾取（8）是抓取位姿，记抓取位（9）是记下的位姿，别的动作写 0；"
                               "dx / dy / dd 与它们同一个坐标系（拾取是料偏差）。要按件号配对就在模板里加 {part}。模板在方案 robotReq 段里改")
                                .arg(r.strRequest, r.strOk, r.strNg));
        m_pReqLbl->setVisible(true);  // 20261031 ZJH 露行标签
        m_pReqNote->setVisible(true);  // 20261031 ZJH 露说明
    }
    m_bSyncing = bWasSyncing;          // 20261031 ZJH 还原同步标志
}

// 20261031 ZJH 相机同步一行：选项、设备候选、线号与脉宽（只在硬触发同步时露）
void AsmWizardPage::syncSyncRow() {
    const bool bWasSyncing = m_bSyncing;                  // 20261031 ZJH 记下进来时的同步标志，结束时还原
    m_bSyncing = true;   // 20261013 ZJH 程序化刷值（不当成用户改动）
    const assembly::AsmSyncDef& s = m_model.def().sync;   // 20261013 ZJH 草稿里的相机同步
    fillChoiceCombo(m_pSync, m_model.syncChoices(), m_model.syncId());   // 20261013 ZJH 目录变了才重填
    fillChannelCombo(m_pSyncDev, m_model.ioDevices(), s.strDevice);       // 20261013 ZJH 设备候选（方案里没有的照原样列出）
    // 20261014 ZJH Q10a 评审 B-S1：知道这块卡几路输出就把线号框收到「路数 − 1」（不知道仍 0–63）
    const int nOut = m_model.ioOutputCount(s.strDevice);
    m_pSyncLine->setMaximum(nOut > 0 ? std::max(nOut - 1, s.nLine) : 63);   // 20261014 ZJH 草稿里已有的越界值照实显示（原因行点名）
    // 20261014 ZJH Q10a 评审 B-M3：正在输入（字还没提交）的不回填；有焦点但字已提交的照模型复位（被拒时显示跟上模型）
    if (!isEditing(m_pSyncLine)) m_pSyncLine->setValue(s.nLine);
    if (!isEditing(m_pSyncPulse)) m_pSyncPulse->setValue(s.nPulseMs);     // 20261031 ZJH 脉宽同理
    m_pSyncFields->setVisible(s.bIo);                                     // 20261013 ZJH 三格只在硬触发同步时露
    m_bSyncing = bWasSyncing;  // 20261031 ZJH 还原同步标志
}

// 20261018 ZJH Q13e-T5 数字 I/O 一行任一格改了：整行交模型核（被拒提示原因），再按模型刷回
void AsmWizardPage::onIoEdited() {
    if (m_bSyncing) return;   // 20261018 ZJH 程序化刷值不算用户改动
    QString strWhy;           // 20261018 ZJH 被拒的原因
    // 20261018 ZJH 六格整行写进草稿（输入线、动作码、忙、完成、OK、NG）；被拒：
    if (!m_model.setIoLines(m_pIoIn->value(), m_pIoAction->currentData().toInt(), m_pIoBusy->value(), m_pIoDone->value(), m_pIoOk->value(), m_pIoNg->value(), &strWhy)) {
        showMessage(strWhy, 3);   // 20261018 ZJH 提示行按错误级别（3）写原因
    }
    syncTriggerRow();   // 20261018 ZJH 显示按模型复位（被拒时回到草稿的值）
    onDraftChanged();   // 20261018 ZJH 草稿改了：原因行跟上；建过就停手后写进方案
}

// 20261031 ZJH 相机同步一行任一格改了：写进草稿，被拒说原因，显示按模型复位
void AsmWizardPage::onSyncEdited() {
    if (m_bSyncing) return;  // 20261031 ZJH 程序化刷值不算用户改动
    const QString strId = m_pSync->currentData().toString();   // 20261013 ZJH soft / io
    QString strWhy;          // 20261031 ZJH 被拒的原因
    // 20261014 ZJH Q10a 评审 B-M3：设备照通道的挑法——下拉里的是方案里的就留着，不是（残留的旧名 / 空）就挑第一台
    const QString strDev = pickChannel(m_model.ioDevices(), m_pSyncDev->currentText(), QString());
    if (!m_model.setSync(strId, strDev, m_pSyncLine->value(), m_pSyncPulse->value(), &strWhy)) showMessage(strWhy, 3);  // 20261031 ZJH 写进草稿，被拒错误级说原因
    syncSyncRow();     // 20261013 ZJH 显示按模型复位
    syncAcqRow();      // 20261014 ZJH Q10c-T4 硬触发同步时采集序列一行灰
    onDraftChanged();  // 20261031 ZJH 草稿改了：原因行跟上，建过就起停手定时器
}

// 20261031 ZJH 采集序列一行：阶段下拉按工段有的列、序列下拉跟着阶段、一句汇总（硬触发同步整行灰）
void AsmWizardPage::syncAcqRow() {
    const bool bWasSyncing = m_bSyncing;     // 20261031 ZJH 记下进来时的同步标志，结束时还原
    m_bSyncing = true;   // 20261014 ZJH 程序化刷值（不当成用户改动）
    QVector<assembly::AsmChoice> vecShots;   // 20261014 ZJH 阶段目录（按工段有的列）
    for (assembly::AsmShot e : m_model.acqShots()) vecShots << assembly::AsmChoice{QString::number(static_cast<int>(e)), assembly::shotText(e), true, QString()};  // 20261031 ZJH 工段里有的每个拍照阶段一项
    fillChoiceCombo(m_pAcqShot, vecShots, m_pAcqShot->currentData().toString());   // 20261014 ZJH 选回原来那个阶段（没有了落第一个）
    const auto eShot = static_cast<assembly::AsmShot>(m_pAcqShot->currentData().toInt());   // 20261014 ZJH 此刻的阶段
    fillChoiceCombo(m_pAcqSeq, m_model.acqSequenceChoices(), m_model.acqSequenceId(eShot));   // 20261014 ZJH 这一阶段的序列
    const bool bIo = m_model.def().sync.bIo;   // 20261014 ZJH 硬触发同步：整行灰（裁定 Q10c-R7）
    m_pAcqShot->setEnabled(!bIo);              // 20261031 ZJH 阶段下拉
    m_pAcqSeq->setEnabled(!bIo);               // 20261031 ZJH 序列下拉
    QStringList lst;   // 20261014 ZJH 设了序列的阶段
    for (assembly::AsmShot e : m_model.acqShots()) {  // 20261031 ZJH 逐个阶段看
        const QString strSeq = m_model.acqSequenceId(e);  // 20261031 ZJH 这个阶段用的序列（空 = 基本）
        if (!strSeq.isEmpty()) lst << tr("%1：%2").arg(assembly::shotText(e), strSeq);  // 20261031 ZJH 设了才列
    }
    if (bIo) setChip(m_pAcqNote, tr("硬触发同步下只能用基本（每台相机各拍一张）"), 0);                      // 20261031 ZJH 硬触发同步：只能用基本
    else setChip(m_pAcqNote, lst.isEmpty() ? tr("各阶段都用基本") : lst.join(tr("；")), 0);    // 20261031 ZJH 列出设了序列的阶段，都没设说都用基本
    m_bSyncing = bWasSyncing;  // 20261031 ZJH 还原同步标志
}

// 20261031 ZJH 选了某阶段的序列：写进草稿，被拒说原因
void AsmWizardPage::onAcqEdited() {
    if (m_bSyncing) return;  // 20261031 ZJH 程序化刷值不算用户改动
    const auto eShot = static_cast<assembly::AsmShot>(m_pAcqShot->currentData().toInt());   // 20261014 ZJH 阶段
    QString strWhy;    // 20261031 ZJH 被拒的原因
    if (!m_model.setAcqSequence(eShot, m_pAcqSeq->currentData().toString(), &strWhy)) showMessage(strWhy, 3);   // 20261014 ZJH 灰着的被拒：说出处
    syncAcqRow();      // 20261014 ZJH 显示按模型复位
    onDraftChanged();  // 20261031 ZJH 草稿改了：原因行跟上，建过就起停手定时器
}

// 20261031 ZJH 从钩子取 IO 设备、路数、采集序列与运动设备交给模型（钩子没接上给空）
void AsmWizardPage::loadIoDevices() {
    m_model.setIoDevices(m_hooks.fnIoDevices ? m_hooks.fnIoDevices() : QStringList());                        // 20261013 ZJH 方案里的 IO 设备名
    m_model.setIoOutputCounts(m_hooks.fnIoOutputCounts ? m_hooks.fnIoOutputCounts() : QHash<QString, int>());   // 20261014 ZJH 输出路数（不知道 = 空）
    m_model.setIoInputCounts(m_hooks.fnIoInputCounts ? m_hooks.fnIoInputCounts() : QHash<QString, int>());      // 20261018 ZJH Q13e 评审 B-M9：输入路数（不知道 = 空）
    m_model.setAcqSequences(m_hooks.fnAcqSequences ? m_hooks.fnAcqSequences() : QMap<QString, QStringList>());   // 20261014 ZJH Q10c-T4 采集序列与问题
    m_model.setMotionDevices(m_hooks.fnMotionDevices ? m_hooks.fnMotionDevices() : QStringList());   // 20261014 ZJH Q11b-T4 运动设备（运动插件的候选）
}

// 20261031 ZJH 运动输出一行：下拉、通道、运动插件说明、周期交换映射与机械手协议区（程序化刷值，先藏后露）
void AsmWizardPage::syncMotionRow() {
    const bool bWasSyncing = m_bSyncing;        // 20261031 ZJH 记下进来时的同步标志，结束时还原
    m_bSyncing = true;   // 20261012 ZJH 程序化刷值（不当成用户改动）
    const QString strId = m_model.motionId();   // 20261012 ZJH sim / plc / robot / cyclic / plugin
    const bool bRobot = strId == QStringLiteral("robot");     // 20261031 ZJH 此刻是机械手运动
    const bool bCyclic = strId == QStringLiteral("cyclic");   // 20261014 ZJH Q11a-T5 周期交换
    const bool bPlugin = strId == QStringLiteral("plugin");   // 20261014 ZJH Q11b-T4 运动插件
    fillChoiceCombo(m_pMotion, withNewPlcChoice(m_model.motionChoices()), strId);   // 20261012 ZJH 目录跟平台走（机械手要机械手平台）：变了才重填（20261107 ZJH 末尾带「新建 PLC 通道…」）
    // 20261014 ZJH Q11b-T4 运动插件的「通道」框列运动设备、当前项是设备名
    fillChannelCombo(m_pMotionChannel, bRobot ? m_model.textChannels() : (bPlugin ? m_model.motionDevices() : m_model.channels()),
                     bPlugin ? m_model.def().motion.strDevice : m_model.def().motion.strChannel);
    // 20261031 ZJH 通道下拉的悬停按输出种类说
    m_pMotionChannel->setToolTip(bRobot ? tr("连机械手控制器的文本通道")
                                        : (bPlugin ? tr("运动输出用的运动设备（方案 motion.devices 里配）") : tr("运动输出写目标轴位的通信通道")));
    if (!bPlugin) {   // 20261014 ZJH Q11b-T4 同上：先藏
        m_pPluginLbl->setVisible(false);    // 20261014 ZJH 藏标签
        m_pPluginNote->setVisible(false);   // 20261014 ZJH 藏说明
    }
    // 20261012 ZJH 先藏后露（互相取代的控件先露后藏那一下会把窗口撑开）
    if (!bRobot) {
        m_pRobotProtoLbl->setVisible(false);  // 20261031 ZJH 藏行标签
        m_pRobotProtoBox->setVisible(false);  // 20261031 ZJH 藏协议区
    }
    if (!bCyclic) {   // 20261014 ZJH Q11a-T5 同上：先藏
        m_pCyclicLbl->setVisible(false);   // 20261014 ZJH 藏标签
        m_pCyclicBox->setVisible(false);   // 20261014 ZJH 藏映射区
    }
    m_pMotionChannel->setVisible(strId == QStringLiteral("plc") || bRobot || bCyclic || bPlugin);   // 20261014 ZJH Q11a-T5 周期交换也要通道；Q11b-T4 运动插件要设备
    // 20261106 ZJH 现场简化 P5：运动输出基址只在走 PLC 时露，值照草稿（正在敲不覆盖）
    m_pMotionBaseLbl->setVisible(strId == QStringLiteral("plc"));
    m_pMotionBase->setVisible(strId == QStringLiteral("plc"));
    if (!m_pMotionBase->hasFocus()) m_pMotionBase->setValue(m_model.def().motion.nBase);
    refreshBaseClash();   // 20261106 ZJH 撞没撞
    if (bPlugin) {   // 20261014 ZJH Q11b-T4 轴映射说明：实轴名 ← 设备轴号（轴名是数据不译，句式进翻译）
        const QVector<int> vecMap = assembly::asmPluginAxisMap(m_model.def());   // 20261014 ZJH 实际用的轴映射
        QStringList lstPairs;                                                   // 20261014 ZJH 「X ← 轴 0」
        for (int k = 0; k < vecMap.size(); ++k) {  // 20261031 ZJH 逐根实轴拼一对
            lstPairs << tr("%1 ← 轴 %2").arg(QString::fromStdString(align::stageAxisName(m_model.def().stage, k)), QString::number(vecMap.at(k)));  // 20261031 ZJH 实轴名与设备轴号
        }
        // 20261014 ZJH Q11b 评审 B-M11：中止的情形列全（含读不出状态、途中掉就绪）
        // 20261028 ZJH P3-h：说明写进 ⓘ 的提示（原来 setText 到常驻折行标签）
        m_pPluginNote->setTip(tr("运动设备 %1：%2。轴号在方案 motion.axisMap 里改（缺省按顺序 0、1、2…）；下发后按方案 motion.pollMs 读状态等到位，"
                                  "被停、超时、故障、掉就绪、读不出状态都中止")
                                   .arg(m_model.def().motion.strDevice, lstPairs.join(tr("，"))));
        m_pPluginLbl->setVisible(true);    // 20261014 ZJH 露标签
        m_pPluginNote->setVisible(true);   // 20261014 ZJH 露说明
    }
    if (bCyclic) {   // 20261014 ZJH Q11a-T5 周期交换映射：按草稿回填（正在输入的框不回填）、说清两块的地址范围
        const assembly::AsmCyclicDef& c = m_model.def().motion.cyclic;   // 20261014 ZJH 草稿里的映射
        const int nAxes = align::stageAxisCount(m_model.def().stage);   // 20261014 ZJH 实轴根数（块的长短）
        if (!isEditing(m_pCyclicOut)) m_pCyclicOut->setValue(c.nOutBase);   // 20261014 ZJH 输出块基址
        if (!isEditing(m_pCyclicIn)) m_pCyclicIn->setValue(c.nInBase);   // 20261014 ZJH 输入块基址
        m_pCyclicFormat->setCurrentIndex(m_pCyclicFormat->findData(static_cast<int>(c.eFormat)));   // 20261014 ZJH 数值格式
        m_pCyclicOrder->setCurrentIndex(m_pCyclicOrder->findData(static_cast<int>(c.eOrder)));   // 20261014 ZJH 字序
        // 20261014 ZJH 评审 B-I4 / B-m5：按平台列出实轴顺序（PLC / 网关程序员照着排映射）；回显与到位同一拍、「这一笔到位」、故障也置停止位写进说明
        QStringList lstAxes;   // 20261014 ZJH 实轴名（数据，不翻译）
        // 20261014 ZJH 平台的实轴名逐根列
        for (int k = 0; k < nAxes; ++k) lstAxes << QString::fromStdString(align::stageAxisName(m_model.def().stage, k));
        // 20261014 ZJH 两块地址范围、实轴顺序、约定
        // 20261028 ZJH P3-h：说明写进 ⓘ 的提示（原来 setText 到常驻折行标签）
        m_pCyclicNote->setTip(tr("输出块 %1–%2（视觉写：控制字、序号、目标），输入块 %3–%4（执行机构写：状态字、回显、故障码、实际位置）；"
                                  "实轴顺序 %5，每根两个字。序号与回显不同 = 新指令（执行机构收下时回显与到位位同一拍更新），回显等于序号且到位位为 1 = 这一笔到位；"
                                  "被停、超时、故障都置停止位（中止这一笔，清 0 不续走）。轮询周期在方案 motion.pollMs 里改")
                                   .arg(QString::number(c.nOutBase), QString::number(c.nOutBase + assembly::cyclicmap::outWords(nAxes) - 1),
                                        QString::number(c.nInBase), QString::number(c.nInBase + assembly::cyclicmap::inWords(nAxes) - 1),
                                        lstAxes.join(QStringLiteral(" / "))));
        m_pCyclicLbl->setVisible(true);   // 20261014 ZJH 露标签
        m_pCyclicBox->setVisible(true);   // 20261014 ZJH 露映射区
    }
    if (bRobot) {  // 20261031 ZJH 机械手：按草稿回填协议区并写应答口径说明
        const assembly::AsmRobotMotionDef& r = m_model.def().motion.robot;   // 20261012 ZJH 草稿里的协议
        // 20261012 ZJH Q9a 评审 B-I1：正在输入的框不回填（停手生效后的读回会把改到一半的模板、数冲掉，接着敲的字拼在旧模板后面）
        const bool bTypingMove = m_pRobotMove->hasFocus() && m_pRobotMove->isModified();   // 20261012 ZJH 模板框敲过、还没提交
        if (!bTypingMove && m_pRobotMove->text() != r.strMove) m_pRobotMove->setText(r.strMove);  // 20261031 ZJH 没在敲字才回填模板
        m_pRobotWait->setCurrentIndex(r.bWaitDone ? 0 : 1);  // 20261031 ZJH 第 0 项等到位行，第 1 项轮询到位
        fillSpin(m_pRobotZ, r.dZ);  // 20261031 ZJH 恒定 Z
        fillSpin(m_pRobotRx, r.dRx);  // 20261031 ZJH 恒定 Rx
        fillSpin(m_pRobotRy, r.dRy);  // 20261031 ZJH 恒定 Ry
        // 20261012 ZJH 应答口径按方案里的关键字说（改过关键字的老方案照实显示）。20261012 ZJH Q9a 评审 B-M11：数先写成字，一次多参数替换
        //（用户写的关键字里带「%3」一类不会被后面的 arg 串改）
        const QString strArrive = r.bWaitDone ? tr("走到位后控制器发「%1」，之后再读一次位姿核对").arg(r.strDone)
                                              : tr("轮询发「%1」、回「%2 …」，与目标差在 %3 mm / %4° 内算到位；控制器走动时也要回读位姿")
                                                    .arg(r.strGetPos, r.strPos, QString::number(r.dInPosMm), QString::number(r.dInPosDeg));
        // 20261028 ZJH P3-h：说明写进 ⓘ 的提示（原来 setText 到常驻折行标签）
        m_pRobotProtoNote->setTip(tr("回「%1」= 接了、「%2」= 拒了；%3。超时不重发（重发会让机械手把同一步做两遍）。"
                                      "机器人程序先回应答再走，运动通道上不主动发别的行。应答、到位、读位姿的关键字、位姿字段、门限、时限在方案 motion.robot 段里改")
                                       .arg(r.strAck, r.strError, strArrive));
        m_pRobotProtoLbl->setVisible(true);  // 20261031 ZJH 露行标签
        m_pRobotProtoBox->setVisible(true);  // 20261031 ZJH 露协议区
    }
    m_bSyncing = bWasSyncing;                // 20261031 ZJH 还原同步标志
}

bool AsmWizardPage::cyclicBoxVisible() const { return m_pCyclicBox && !m_pCyclicBox->isHidden(); }   // 20261014 ZJH Q11a-T5

// 20261014 ZJH Q11a-T5 用例口：在四格里改（评审 B-I2 后走真实信号）
bool AsmWizardPage::setCyclicUi(int nOutBase, int nInBase, assembly::AsmWordFormat eFormat, assembly::AsmWordOrder eOrder) {
    if (!cyclicBoxVisible()) return false;   // 20261014 ZJH 藏着（不是周期交换）
    // 20261014 ZJH 评审 B-I2：逐格走真实信号（基址框 valueChanged、下拉选中 + activated），与用户一格一格改同一条路——删掉哪条连线用例都会红；
    // 返回值核对模型里的四项
    const int nFmt = m_pCyclicFormat->findData(static_cast<int>(eFormat));   // 20261014 ZJH 格式那一项
    const int nOrd = m_pCyclicOrder->findData(static_cast<int>(eOrder));     // 20261014 ZJH 字序那一项
    if (nFmt < 0 || nOrd < 0) return false;                                  // 20261014 ZJH 下拉里没有
    m_pCyclicOut->setValue(nOutBase);                                        // 20261014 ZJH 变了才发 valueChanged（→ 提交）
    m_pCyclicIn->setValue(nInBase);   // 20261014 ZJH 同上
    m_pCyclicFormat->setCurrentIndex(nFmt);                                  // 20261014 ZJH 与选下拉同一条路
    emit m_pCyclicFormat->activated(nFmt);   // 20261014 ZJH 与用户选同一条路
    m_pCyclicOrder->setCurrentIndex(nOrd);   // 20261014 ZJH 选中字序
    emit m_pCyclicOrder->activated(nOrd);   // 20261014 ZJH 与用户选同一条路
    const assembly::AsmCyclicDef& c = m_model.def().motion.cyclic;           // 20261014 ZJH 模型里的
    return c.nOutBase == nOutBase && c.nInBase == nInBase && c.eFormat == eFormat && c.eOrder == eOrder;   // 20261014 ZJH 四项都进了模型
}

QString AsmWizardPage::cyclicNoteText() const { return m_pCyclicNote ? m_pCyclicNote->tip() : QString(); }   // 20261014 ZJH Q11a-T5（20261028 ZJH P3-h：说明在 ⓘ 的提示里）

bool AsmWizardPage::pluginNoteVisible() const { return m_pPluginNote && !m_pPluginNote->isHidden(); }      // 20261014 ZJH Q11b-T4
QString AsmWizardPage::pluginNoteText() const { return m_pPluginNote ? m_pPluginNote->tip() : QString(); }   // 20261014 ZJH Q11b-T4（20261028 ZJH P3-h：说明在 ⓘ 的提示里）

// 20261014 ZJH Q11a-T5 四格整份写进草稿（没变不写）
void AsmWizardPage::commitCyclic() {
    const auto eFormat = static_cast<assembly::AsmWordFormat>(m_pCyclicFormat->currentData().toInt());   // 20261014 ZJH 数值格式
    const auto eOrder = static_cast<assembly::AsmWordOrder>(m_pCyclicOrder->currentData().toInt());      // 20261014 ZJH 字序
    const assembly::AsmCyclicDef& c = m_model.def().motion.cyclic;                                         // 20261014 ZJH 草稿里的
    if (c.nOutBase == m_pCyclicOut->value() && c.nInBase == m_pCyclicIn->value() && c.eFormat == eFormat && c.eOrder == eOrder) return;   // 20261014 ZJH 没变不写
    m_model.setCyclic(m_pCyclicOut->value(), m_pCyclicIn->value(), eFormat, eOrder);   // 20261014 ZJH 整份写（合法与否第 1 步原因行说）
    syncMotionRow();   // 20261014 ZJH 说明里的地址范围跟上
    onDraftChanged();   // 20261014 ZJH 停手生效计时
}

// 20261031 ZJH 三颗轴向按钮的字：轴名按平台换，后面跟方向正负
void AsmWizardPage::syncSignButtons() {
    // 20261011 ZJH Q4-T6 θXY：物理轴向、第三根叫 θ；XYθ：逻辑轴向 X / Y / D；20261012 ZJH Q9a 机械手：控制器方向、第三根叫 Rz
    const QString strId = m_model.platformId();                                                    // 20261012 ZJH 此刻的平台
    const align::AxisSign s = m_model.shownSign();                                                 // 20261012 ZJH 按平台显示的那一份
    const int arrSign[3] = {s.nX, s.nY, s.nD};                                                     // 20261011 ZJH 三根轴的方向
    const QString strThird = strId == QStringLiteral("dxy") ? QStringLiteral("θ") : (strId == QStringLiteral("robot") ? QStringLiteral("Rz") : QStringLiteral("D"));   // i18n: skip（轴名）
    const QString arrAxis[3] = {QStringLiteral("X"), QStringLiteral("Y"), strThird};               // i18n: skip（轴名）
    for (int a = 0; a < 3; ++a) {  // 20261031 ZJH X、Y、第三根逐颗写字
        m_pSignBtn[a]->setText(QStringLiteral("%1 %2").arg(arrAxis[a], arrSign[a] > 0 ? QStringLiteral("+") : QStringLiteral("−")));   // i18n: skip（轴名与符号）
    }
}

// 20261031 ZJH 平台一行按模型摆：按下态、轴向显隐、UVW 与机械手参数区（只改字与值，不重摆）
void AsmWizardPage::syncPlatform() {
    const bool bWasSyncing = m_bSyncing;          // 20261031 ZJH 记下进来时的同步标志，结束时还原
    m_bSyncing = true;   // 20261011 ZJH 程序化刷值（不当成用户改动）
    const QString strId = m_model.platformId();   // 20261011 ZJH xyd / uvw / dxy
    for (QPushButton* b : m_vecPlatBtn) {         // 20261031 ZJH 平台按钮逐颗摆
        const QSignalBlocker blk(b);              // 20261031 ZJH 摆的时候挡住它的信号
        b->setChecked(b->property("choiceId").toString() == strId);   // 20261011 ZJH 按模型摆按下态（单选）
    }
    const bool bUvw = strId == QStringLiteral("uvw");                 // 20261031 ZJH 此刻是 UVW 平台
    m_pSignLbl->setVisible(!bUvw);   // 20261011 ZJH UVW 的方向在每根轴的 σ 里
    for (QPushButton* b : m_pSignBtn) b->setVisible(!bUvw);           // 20261031 ZJH UVW 时轴向按钮也藏
    syncSignButtons();               // 20261031 ZJH 轴向按钮的字跟平台
    m_pUvwLbl->setVisible(bUvw);     // 20261031 ZJH UVW 参数区的行标签
    m_pUvwBox->setVisible(bUvw);     // 20261031 ZJH UVW 参数区
    // 20261012 ZJH Q9a-T1 机械手参数区
    const bool bRobot = strId == QStringLiteral("robot");  // 20261031 ZJH 此刻是机械手平台
    m_pRobotLbl->setVisible(bRobot);                       // 20261031 ZJH 机械手参数区的行标签
    m_pRobotBox->setVisible(bRobot);                       // 20261031 ZJH 机械手参数区
    if (bRobot) {  // 20261031 ZJH 机械手：回填基座与工作范围
        const align::RobotParam& r = m_model.def().stage.robot;   // 20261012 ZJH 草稿里的机械手参数
        fillSpin(m_pRobotBaseX, r.vBase.dX);   // 20261012 ZJH Q9a 评审 B-I1：正在输入的不回填
        fillSpin(m_pRobotBaseY, r.vBase.dY);   // 20261031 ZJH 基座 Y
        fillSpin(m_pRobotRMin, r.dRMin);       // 20261031 ZJH 内半径
        fillSpin(m_pRobotRMax, r.dRMax);       // 20261031 ZJH 外半径
    }
    if (bUvw) {  // 20261031 ZJH UVW：回填构型、滑块、允许转角与各轴连接点
        const align::StageParam& st = m_model.def().stage;  // 20261031 ZJH 草稿里的平台参数
        m_pUvwLayout->setCurrentIndex(std::max(0, m_pUvwLayout->findData(static_cast<int>(st.uvw.eLayout))));  // 20261031 ZJH 构型下拉对到草稿（找不到落第一项）
        m_pUvwSlider->setCurrentIndex(std::max(0, m_pUvwSlider->findData(static_cast<int>(st.uvw.eSlider))));  // 20261031 ZJH 滑块下拉对到草稿
        fillSpin(m_pUvwMaxDeg, st.uvw.dMaxDeg);   // 20261012 ZJH Q9a 评审 B-I1：UVW 数值框同病一起修
        const int nAxes = align::stageAxisCount(st);   // 20261011 ZJH 3 或 4
        for (int a = 0; a < align::kStageAxisMax; ++a) {  // 20261031 ZJH 逐根轴摆（最多 4 根）
            const bool bShow = a < nAxes;                 // 20261031 ZJH 这根轴在此构型里有没有
            m_pUvwAxisName[a]->setVisible(bShow);         // 20261031 ZJH 轴名
            m_pUvwAxisX[a]->setVisible(bShow);            // 20261031 ZJH 连接点 x
            m_pUvwAxisY[a]->setVisible(bShow);            // 20261031 ZJH 连接点 y
            m_pUvwAxisSign[a]->setVisible(bShow);         // 20261031 ZJH 方向按钮
            if (!bShow) continue;                    // 20261031 ZJH 没有这根轴：只藏不填
            const align::UvwAxis& ax = st.uvw.arrAxis[static_cast<std::size_t>(a)];            // 20261031 ZJH 草稿里这根轴
            m_pUvwAxisName[a]->setText(QString::fromStdString(align::stageAxisName(st, a)));   // 20261011 ZJH 轴名（数据，不译）
            fillSpin(m_pUvwAxisX[a], ax.vLink.dX);   // 20261012 ZJH Q9a 评审 B-I1：正在输入的不回填
            fillSpin(m_pUvwAxisY[a], ax.vLink.dY);   // 20261031 ZJH 连接点 y，正在输入的不回填
            m_pUvwAxisSign[a]->setText(ax.nSigma > 0 ? QStringLiteral("+") : QStringLiteral("−"));   // i18n: skip（符号）
        }
    }
    m_bSyncing = bWasSyncing;  // 20261031 ZJH 还原同步标志
}

// 20261031 ZJH 点了某个运控平台按钮：模型拒了说原因，按钮按模型弹回
void AsmWizardPage::onPlatformClicked(const QString& strId) {
    QString strWhy;   // 20261011 ZJH 不能换的原因
    if (!m_model.setPlatform(strId, &strWhy)) showMessage(strWhy, 3);   // 20261011 ZJH 同触发 / 运动拒的级别
    syncPlatform();   // 20261011 ZJH 按模型摆按下态（拒了也要把刚点下的那颗弹回去）
    syncMotionRow();  // 20261012 ZJH Q9a-T3 运动输出的目录跟平台走（机械手要机械手平台；离开机械手时模型已换回仿真）
    onDraftChanged();  // 20261031 ZJH 草稿改了：原因行跟上，建过就起停手定时器
}

// 20261031 ZJH 拍照位置表按模型整张重摆：每行名、相机、用途、点号、安装、看哪个 Mark、目标从哪来、定位方式
void AsmWizardPage::rebuildPositionTable() {
    // 20261011 ZJH 只在定时器 / 滑块 / 换页里调（不在单元格自己的信号里：重摆会删掉正在发信号的那个下拉）
    const bool bWasSyncing = m_bSyncing;
    m_bSyncing = true;          // 20261031 ZJH 程序化摆：单元格回调不当用户改动
    const QSignalBlocker blkTable(m_pTable);  // 20261031 ZJH 摆的时候挡住表的信号（itemChanged 等）
    m_pTable->setRowCount(0);   // 20261011 ZJH 旧的单元格部件一起删
    const QVector<assembly::AsmPosition>& vec = m_model.def().vecPositions;  // 20261031 ZJH 草稿里的位置行
    m_pTable->setRowCount(static_cast<int>(vec.size()));                     // 20261031 ZJH 行数照草稿
    for (int i = 0; i < vec.size(); ++i) {            // 20261031 ZJH 逐行建
        const assembly::AsmPosition& p = vec.at(i);   // 20261011 ZJH 第 i 行
        m_pTable->setItem(i, 0, new QTableWidgetItem(p.strName));            // 20261031 ZJH 第 0 列：位置名
        // 20261011 ZJH 相机下拉：方案里的相机（行里的相机已不在方案里也照实显示）
        auto* pCam = new QComboBox(m_pTable);
        guardWheel(pCam);   // 20261012 ZJH Q9a 评审 B-S1：滚表时指针扫过不换相机
        pCam->addItems(m_model.cameras());  // 20261031 ZJH 候选是方案里的相机
        if (pCam->findText(p.strCamera) < 0) pCam->addItem(p.strCamera);  // 20261031 ZJH 行里的相机方案里没有了：照实补一项
        pCam->setCurrentIndex(std::max(0, pCam->findText(p.strCamera)));  // 20261031 ZJH 选中行里的相机
        connect(pCam, &QComboBox::currentTextChanged, this, [this, i](const QString& strCam) {  // 20261031 ZJH 换了相机：只改模型，不在这里重摆
            if (m_bSyncing) return;  // 20261031 ZJH 程序化摆时不算
            editPosition(i, [strCam](assembly::AsmPosition& q) { q.strCamera = strCam; });      // 20261031 ZJH 改这一行的相机
            syncMountCombos();   // 20261014 ZJH Q10b-T6 换了相机：这一行跟那台相机的安装方式（模型已改，下拉跟上）
        });
        m_pTable->setCellWidget(i, 1, pCam);  // 20261031 ZJH 第 1 列：相机
        // 20261011 ZJH 用途下拉
        auto* pRole = new QComboBox(m_pTable);
        guardWheel(pRole);   // 20261012 ZJH Q9a 评审 B-S1：不换用途
        pRole->addItem(tr("目标"), static_cast<int>(assembly::AsmRole::Target));  // 20261031 ZJH 目标
        pRole->addItem(tr("对象"), static_cast<int>(assembly::AsmRole::Object));  // 20261031 ZJH 对象
        // 20261012 ZJH Q9b-T3 标定点：平台 / 机械手带进这台相机视野的 Mark，只在标定走位时拍、不配对
        pRole->addItem(tr("标定点"), static_cast<int>(assembly::AsmRole::Calib));
        // 20261013 ZJH Q9b 评审 B-I3：写明同一高度
        // 20261014 ZJH Q10b 评审 B-I6：固定与随动相机下标定点的意思相反，两种都写
        pRole->setItemData(2, tr("标定点：只在标定走位时拍、不配对（点号 0）。固定相机：平台 / 机械手带进这台相机视野的 Mark；随动 / 眼在手上的相机：桌面上固定的 Mark，"
                                 "平台 / 机械手带着相机过去看它。这个 Mark 要和这台相机生产时拍的 Mark 在同一高度"),
                           Qt::ToolTipRole);
        // 20261013 ZJH Q9c-T6 料：有拾取段才列（没有拾取段的料行校验通不过，也拍不到）
        if (m_model.def().hasPick()) {
            pRole->addItem(tr("料"), static_cast<int>(assembly::AsmRole::Part));  // 20261031 ZJH 料（数据是用途枚举值）
            pRole->setItemData(pRole->count() - 1, tr("料：料盘 / 供料器里待抓零件上的 Mark（世界里固定），只在拾取时拍；点号是料 Mark 的序号 1 / 2"), Qt::ToolTipRole);  // 20261031 ZJH 料的悬停说明
        }
        // 20261026 ZJH P2-g3 目标+对象：固定上料相机一次拍——拍到的是对象，目标是第 4 步设好的基准图像位置；一个位置自己成一个点、只许固定安装
        if (m_model.def().hasCore()) {
            pRole->addItem(tr("目标+对象"), static_cast<int>(assembly::AsmRole::TargetRef));  // 20261031 ZJH 目标+对象（有核心段才列）
            // 20261031 ZJH 目标+对象的悬停说明
            pRole->setItemData(pRole->count() - 1, tr("目标+对象：一个位置自己成一个点——拍到的是对象，目标是事先设好的基准图像位置（「③ 产品 Mark」里「设为基准」）；只许固定安装"),
                               Qt::ToolTipRole);
        }
        pRole->setCurrentIndex(std::max(0, pRole->findData(static_cast<int>(p.eRole))));       // 20261031 ZJH 选中行里的用途
        connect(pRole, qOverload<int>(&QComboBox::currentIndexChanged), this, [this, i, pRole](int) {  // 20261031 ZJH 换了用途：改点号与名字，只改模型与这一行的格子
            if (m_bSyncing) return;  // 20261031 ZJH 程序化摆时不算
            const auto eRole = static_cast<assembly::AsmRole>(pRole->currentData().toInt());   // 20261012 ZJH 选的用途
            // 20261012 ZJH Q9b-T3 换成标定点：点号 0；从标定点换回目标 / 对象：点号（点号框跟着换范围与能不能改）。
            // 20261013 ZJH Q9b 评审 B-M4：换回时补缺伴的那个点号（原来一律给 1，常撞「点 1 有两个对象」）
            const int nPair = assembly::asmPairPoint(m_model.def(), i, eRole);   // 20261013 ZJH 该给的点号
            const int nNowPoint = m_model.def().vecPositions.value(i).nPoint;     // 20261013 ZJH 现在的点号
            // 20261013 ZJH Q9c-T6 点号含义变了（料是 Mark 序号、标定点是 0）就补该给的号；目标 ↔ 对象保留现在的点号
            const assembly::AsmRole eWas = m_model.def().vecPositions.value(i).eRole;   // 20261013 ZJH 换之前的用途
            // 20261026 ZJH P2-g3 目标+对象自己成点：换进 / 换出都重给空着的点号
            const bool bKindChange = (eWas == assembly::AsmRole::Part) != (eRole == assembly::AsmRole::Part) || eWas == assembly::AsmRole::Calib
                                     || (eWas == assembly::AsmRole::TargetRef) != (eRole == assembly::AsmRole::TargetRef);
            const int nPoint = eRole == assembly::AsmRole::Calib ? 0 : ((bKindChange || nNowPoint < 1) ? nPair : nNowPoint);   // 20261013 ZJH 换后的点号
            // 20261013 ZJH Q9b 评审 B-I4：还没建工位、名字还是缺省的——名字跟着用途换（不然标定点叫「目标3」，建好后位置工位名永久带着它）
            const QString strNewName = m_model.created() ? QString() : m_model.defaultNameAfterRole(i, eRole, nPoint);
            editPosition(i, [eRole, nPoint, strNewName](assembly::AsmPosition& q) {  // 20261031 ZJH 一并改用途、点号与名字
                q.eRole = eRole;  // 20261031 ZJH 用途
                q.nPoint = nPoint;  // 20261031 ZJH 点号
                if (!strNewName.isEmpty()) q.strName = strNewName;                // 20261031 ZJH 没建时名字跟着用途换
                if (eRole != assembly::AsmRole::Target) q.bTargetEvery = false;   // 20261026 ZJH P2-g3「目标从哪来」只给目标行
                if (eRole == assembly::AsmRole::TargetRef) q.eMount = assembly::AsmMount::Fixed;   // 20261026 ZJH 目标+对象只许固定
                // 20261105 ZJH P6-1 标定点只许三种匹配（同 AssemblyDef::validate）：找圆等换成标定点时回形状匹配
                if (eRole == assembly::AsmRole::Calib && !assembly::asmLocatorCalibOk(q.strLocator)) q.strLocator.clear();
            });
            if (auto* pLocCell = qobject_cast<QComboBox*>(m_pTable->cellWidget(i, 7))) {   // 20261105 ZJH P6-1 定位方式下拉跟用途收 / 放（程序化改）
                syncAsmLocatorCombo(pLocCell, eRole == assembly::AsmRole::Calib, m_model.def().vecPositions.value(i).strLocator, false);
            }
            if (auto* pFrom = qobject_cast<QComboBox*>(m_pTable->cellWidget(i, 6))) {   // 20261026 ZJH 「目标从哪来」跟用途（程序化改）
                const QSignalBlocker blkFrom(pFrom);  // 20261031 ZJH 程序化改：挡住它的信号
                pFrom->setCurrentIndex(0);            // 20261031 ZJH 回到第 0 项
                pFrom->setEnabled(eRole == assembly::AsmRole::Target);                  // 20261031 ZJH 只有目标行能选
            }
            if (!strNewName.isEmpty()) {   // 20261013 ZJH 表上名字那一格跟着改（只改文字，不删控件）
                const QSignalBlocker blk(m_pTable);  // 20261031 ZJH 改名字格时挡住表的信号
                if (QTableWidgetItem* pItem = m_pTable->item(i, 0)) pItem->setText(strNewName);  // 20261031 ZJH 名字那一格换字
            }
            syncPointSpin(i);                        // 20261031 ZJH 点号框的范围与能不能改跟用途
        });
        m_pTable->setCellWidget(i, 2, pRole);        // 20261031 ZJH 第 2 列：用途
        // 20261011 ZJH 点号（20261012 ZJH Q9b-T3 范围与能不能改跟用途：syncPointSpin）
        auto* pPt = new QSpinBox(m_pTable);
        guardWheel(pPt);   // 20261012 ZJH Q9a 评审 B-S1：不改点号
        connect(pPt, qOverload<int>(&QSpinBox::valueChanged), this, [this, i](int nPt) {  // 20261031 ZJH 改了点号：只改模型
            if (m_bSyncing) return;  // 20261031 ZJH 程序化摆时不算
            editPosition(i, [nPt](assembly::AsmPosition& q) { q.nPoint = nPt; });         // 20261031 ZJH 改这一行的点号
        });
        m_pTable->setCellWidget(i, 3, pPt);  // 20261031 ZJH 第 3 列：点号
        syncPointSpin(i);                    // 20261031 ZJH 点号框的范围与值跟用途
        // 20261014 ZJH Q10b-T6 安装（设计 docs/superpowers/specs/2026-10-14-quartz-q10b-follow-mount-design.md §6、裁定 Q10b-R11）：
        // 固定 / 随动 / 眼在手上，按相机联动——改一行，这台相机的别的行跟着换（只改选中项，不重摆表）
        auto* pMount = new QComboBox(m_pTable);
        guardWheel(pMount);   // 20261014 ZJH 滚表时指针扫过不换安装方式
        for (const assembly::AsmMount e : {assembly::AsmMount::Fixed, assembly::AsmMount::Follow, assembly::AsmMount::FollowRot}) {  // 20261031 ZJH 三种安装方式逐项加
            pMount->addItem(assembly::mountText(e), static_cast<int>(e));  // 20261031 ZJH 显示名，数据是枚举值
            pMount->setItemData(pMount->count() - 1, assembly::mountTip(e), Qt::ToolTipRole);  // 20261031 ZJH 每项的悬停说明
        }
        pMount->setCurrentIndex(std::max(0, pMount->findData(static_cast<int>(p.eMount))));    // 20261031 ZJH 选中行里的安装方式
        connect(pMount, qOverload<int>(&QComboBox::currentIndexChanged), this, [this, i, pMount](int) {  // 20261031 ZJH 换了安装：这台相机的别的行一起换
            if (m_bSyncing) return;  // 20261031 ZJH 程序化摆时不算
            const auto eMount = static_cast<assembly::AsmMount>(pMount->currentData().toInt());   // 20261014 ZJH 选的安装方式
            const int nChanged = m_model.setCameraMount(i, eMount);                                   // 20261014 ZJH 这台相机全部换
            // 20261014 ZJH Q10b 评审 B-M11：远处几行也跟着换了——说一声（表长要滚动时看不见）
            if (nChanged > 1) {
                const QString strCam = m_model.def().vecPositions.value(i).strCamera;   // 20261014 ZJH 这台相机
                showMessage(tr("相机「%1」的另 %2 个位置也改成了%3（一台相机只能一种安装方式）").arg(strCam).arg(nChanged - 1).arg(assembly::mountText(eMount)), 0);  // 20261031 ZJH 普通级说明还有几个位置跟着换了
            }
            syncMountCombos();                                    // 20261014 ZJH 同一台相机的别的行跟上
            m_vecTableRows = m_model.def().vecPositions;          // 20261014 ZJH 表上已经是这个样子
            onDraftChanged();  // 20261031 ZJH 草稿改了：原因行跟上，建过就起停手定时器
        });
        m_pTable->setCellWidget(i, 4, pMount);                    // 20261031 ZJH 第 4 列：安装
        // 20261026 ZJH P2-g3 看哪个 Mark（文字格；空 = 按相机）
        auto* pLook = new QTableWidgetItem(p.strLookAt);
        pLook->setToolTip(tr("这个位置看哪个 Mark（方案级，生产画面格子标题写它）；空 = 按相机"));  // 20261031 ZJH 悬停说明这一格的用法
        m_pTable->setItem(i, 5, pLook);  // 20261031 ZJH 第 5 列：看哪个 Mark（文字格，改了走 itemChanged）
        // 20261026 ZJH P2-g3 目标从哪来（只目标行能选）
        auto* pFrom = new QComboBox(m_pTable);
        guardWheel(pFrom);               // 20261031 ZJH 没焦点不吃滚轮
        pFrom->addItem(tr("拍一次留着"), false);  // 20261031 ZJH 数据假 = 拍一次留着
        pFrom->addItem(tr("每次拍"), true);     // 20261031 ZJH 数据真 = 每次拍
        pFrom->setItemData(1, tr("每一件都重拍目标：这一件做完（有复检 = 复检之后，没有 = 对位之后）目标作废"), Qt::ToolTipRole);  // 20261031 ZJH 「每次拍」的悬停说明
        pFrom->setCurrentIndex(p.bTargetEvery ? 1 : 0);  // 20261031 ZJH 选中行里的设置
        pFrom->setEnabled(p.eRole == assembly::AsmRole::Target);  // 20261031 ZJH 只有目标行能选
        connect(pFrom, qOverload<int>(&QComboBox::currentIndexChanged), this, [this, i, pFrom](int) {  // 20261031 ZJH 改了：只改模型
            if (m_bSyncing) return;                      // 20261031 ZJH 程序化摆时不算
            const bool bEvery = pFrom->currentData().toBool();   // 20261026 ZJH 选的
            editPosition(i, [bEvery](assembly::AsmPosition& q) { q.bTargetEvery = q.eRole == assembly::AsmRole::Target && bEvery; });  // 20261031 ZJH 只有目标行才记「每次拍」
        });
        m_pTable->setCellWidget(i, 6, pFrom);                    // 20261031 ZJH 第 6 列：目标从哪来
        // 20261027 ZJH A2-a2b 定位方式；20261105 ZJH P6-1 七种（共用填法与每项悬停说明），标定点只给三种匹配（换用途时在用途那一格的回调里跟着收）
        auto* pLoc = new QComboBox(m_pTable);
        guardWheel(pLoc);  // 20261031 ZJH 没焦点不吃滚轮
        syncAsmLocatorCombo(pLoc, p.eRole == assembly::AsmRole::Calib, p.strLocator, false);   // 20261105 ZJH 填好、选中行里的定位方式
        connect(pLoc, qOverload<int>(&QComboBox::currentIndexChanged), this, [this, i, pLoc](int) {                // 20261031 ZJH 改了：只改模型
            if (m_bSyncing) return;  // 20261031 ZJH 程序化摆时不算
            const QString strLoc = pLoc->currentData().toString();   // 20261027 ZJH 选的
            editPosition(i, [strLoc](assembly::AsmPosition& q) { q.strLocator = strLoc; });                        // 20261031 ZJH 改这一行的定位方式
            warnLocatorWithoutBase(m_model.def().vecPositions.value(i).strName, strLoc);                         // 20261105 ZJH P6 评审 7
        });
        m_pTable->setCellWidget(i, 7, pLoc);   // 20261031 ZJH 第 7 列：定位方式
    }
    // 20261104 ZJH P5 走查：表的最小高跟着行数（全露出来，不用在表里滚）；封顶约 16 行（最多 16 个位置）、托底原来的 170
    {
        const int nHead = m_pTable->horizontalHeader()->sizeHint().height();      // 20261104 ZJH 表头高
        const int nRowH = m_pTable->verticalHeader()->defaultSectionSize();       // 20261104 ZJH 一行高
        const int nWant = nHead + nRowH * m_pTable->rowCount() + 2 * m_pTable->frameWidth() + 2;   // 20261104 ZJH 全露要的高
        m_pTable->setMinimumHeight(std::clamp(nWant, 170, nHead + nRowH * assembly::kAsmMaxPositions + 2 * m_pTable->frameWidth() + 2));
    }
    m_vecTableRows = vec;                      // 20261011 ZJH Q2e 评审 B-I3：表上这一份（没变就不再整张重摆）
    m_lstTableCameras = m_model.cameras();     // 20261031 ZJH 记下这次相机下拉的候选（变了才重摆）
    m_bSyncing = bWasSyncing;                  // 20261031 ZJH 还原同步标志
}

// 20261031 ZJH 各行安装下拉按模型摆（按相机联动之后，不发改动、不重摆）
void AsmWizardPage::syncMountCombos() {
    // 20261014 ZJH Q10b-T6 安装下拉按模型摆（程序化改：不算改动、不删控件）
    for (int r = 0; r < m_pTable->rowCount() && r < m_model.positionCount(); ++r) {
        auto* pMount = qobject_cast<QComboBox*>(m_pTable->cellWidget(r, 4));   // 20261014 ZJH 这一行的安装下拉
        if (!pMount) continue;  // 20261031 ZJH 这一格还没建
        const QSignalBlocker blk(pMount);  // 20261031 ZJH 程序化改：挡住它的信号
        pMount->setCurrentIndex(std::max(0, pMount->findData(static_cast<int>(m_model.def().vecPositions.at(r).eMount))));  // 20261031 ZJH 对到草稿里这一行的安装方式
    }
}

// 20261031 ZJH 某一行的点号框跟用途：标定点固定 0 且灰，料按 Mark 序号限范围（不发改动）
void AsmWizardPage::syncPointSpin(int nRow) {
    auto* pSpin = qobject_cast<QSpinBox*>(m_pTable->cellWidget(nRow, 3));   // 20261012 ZJH 这一行的点号框
    if (!pSpin || nRow < 0 || nRow >= m_model.positionCount()) return;        // 20261012 ZJH 表正在重摆
    const assembly::AsmPosition& p = m_model.def().vecPositions.at(nRow);     // 20261012 ZJH 这一行
    const bool bCalib = p.eRole == assembly::AsmRole::Calib;                  // 20261012 ZJH 标定点
    const bool bPart = p.eRole == assembly::AsmRole::Part;                    // 20261013 ZJH Q9c-T6 料：点号是 Mark 序号 1–2
    const QSignalBlocker blk(pSpin);                                          // 20261012 ZJH 程序化改：不算改动
    pSpin->setRange(bCalib ? 0 : 1, bCalib ? 0 : (bPart ? assembly::kAsmMaxPartMarks : assembly::kAsmMaxPoints));  // 20261031 ZJH 标定点 0 到 0，料 1 到料 Mark 上限，其余 1 到点号上限
    pSpin->setValue(p.nPoint);  // 20261031 ZJH 值照草稿
    pSpin->setEnabled(!bCalib);  // 20261031 ZJH 标定点改不了
    pSpin->setToolTip(bCalib ? tr("标定点不配对：点号固定 0") : bPart ? tr("料：点号是料 Mark 的序号（一个 Mark 用 1，两个用 1、2）") : QString());  // 20261031 ZJH 标定点与料各说一句，其余不说
}

// 20261031 ZJH 改拍照位置表一行（单元格回调用）：只改模型，行数或相机连带变了才推到下一拍重摆
void AsmWizardPage::editPosition(int nRow, const std::function<void(assembly::AsmPosition&)>& fn) {
    if (nRow < 0 || nRow >= m_model.positionCount()) return;   // 20261011 ZJH 越界（表正在重摆）
    assembly::AsmPosition p = m_model.def().vecPositions.at(nRow);   // 20261011 ZJH 这一行
    fn(p);                                                          // 20261011 ZJH 改
    const int nCount0 = m_model.positionCount();                  // 20261026 ZJH P2-f2a 改之前的行数
    m_model.setPosition(nRow, p);                                   // 20261011 ZJH 写回模型（表不重摆）
    if (m_model.positionCount() != nCount0 || m_model.def().vecPositions.at(nRow).strCamera != p.strCamera || nCount0 != m_vecTableRows.size()) {  // 20261031 ZJH 行数变了、相机被模型改过或表与模型行数对不上
        // 20261026 ZJH P2-f2a 评审重要 3：换相机时标定点跟着换 / 删了（别的行变了）——不在单元格自己的信号里重摆：排到下一拍按模型重摆
        QTimer::singleShot(0, this, [this] { syncStep1(); });
    } else if (nRow < m_vecTableRows.size()) {  // 20261031 ZJH 只改了这一行
        // 20261011 ZJH Q2e 评审 B-I3：表上已经是这个样子（20261014 ZJH Q10b-T6 取模型里的：换相机时安装方式已跟着改）
        m_vecTableRows[nRow] = m_model.def().vecPositions.at(nRow);
    }
    onDraftChanged();  // 20261031 ZJH 草稿改了：原因行跟上，建过就起停手定时器
}

// 20261031 ZJH 原因行：草稿不合法（改动生效不了）时露、写原因；合法时藏起（20261103 ZJH P5：没有「下一步：生成主干」了）
void AsmWizardPage::syncStep1Problem() {
    QString strWhy;   // 20261011 ZJH 不合法的原因
    const bool bOk = m_model.draftValid(&strWhy);   // 20261031 ZJH 草稿合不合法
    // 20261103 ZJH 没对着工位时什么都不说（页面本来就空着）
    const bool bShow = !bOk && m_model.created();
    setChip(m_pProblem, bShow ? tr("改动还没生效：%1").arg(strWhy) : QString(), 3);   // 20261103 ZJH 错误级说原因
    m_pProblem->setVisible(bShow);   // 20261103 ZJH 合法就不占地方
}

// 20261104 ZJH P5-3 第 ④ 步关键参数卡（见头文件）：每个节点挑几个关键参数（同与用户对好的表：精度、最多几轮、补偿），值读方案那份
void AsmWizardPage::syncKeyParams() {
    if (!m_pKeyParams) return;                   // 20261104 ZJH 构造期还没建好
    // 20261104 ZJH 每个节点要列的参数：键 + 显示名（键是数据，不译；显示名同工具的参数声明）
    struct KeySpec { const char* szKey; QString strLabel; };
    const QVector<QPair<QString, QVector<KeySpec>>> vecPlan = {
        // 20261104 ZJH 评审：按流程里的先后排（补偿 → 求解 → 判定 → 闭环 → 复检）
        {assembly::trunk::kCompensate, {{"group", tr("补偿组")}, {"coord", tr("坐标系")}, {"targetComp", tr("目标补偿")}}},
        {assembly::trunk::kAlignSolve, {{"method", tr("求解方法")}}},
        {assembly::trunk::kJudge, {{"precX", tr("精度 X")}, {"precY", tr("精度 Y")}, {"precD", tr("精度 D")}}},
        {assembly::trunk::kLoop, {{"maxTimes", tr("最多下发次数")}, {"moveTimeoutMs", tr("到位超时")}}},
        {assembly::trunk::kRecheck, {{"tolX", tr("容差 X")}, {"tolY", tr("容差 Y")}, {"tolD", tr("容差 D")}}},
    };
    // 20261104 ZJH 两个枚举的显示（同工具的参数声明：存的是下标）
    const QStringList lstCoord = {tr("Mark 坐标系"), tr("平台坐标系"), tr("混合"), tr("对角"), tr("对角 2")};
    const QStringList lstMethod = {tr("自动（按点数）"), tr("刚体最小二乘")};
    QVector<AsmKeyParamRow> vec;                 // 20261104 ZJH 这一回的卡
    const assembly::AssemblyDef& def = m_defApplied;   // 20261104 ZJH 按方案里那份（有哪些段）
    if (m_model.created() && def.hasCore()) {    // 20261104 ZJH 只拾取的工位没有计算段：不列
        for (const auto& plan : vecPlan) {       // 20261104 ZJH 逐个节点
            const QString& strNode = plan.first; // 20261104 ZJH 节点名
            if (strNode == assembly::trunk::kLoop && !def.hasLoop()) continue;        // 20261104 ZJH 没生成闭环段
            if (strNode == assembly::trunk::kRecheck && !def.hasRecheck()) continue;  // 20261104 ZJH 没生成复检段
            AsmKeyParamRow r;                    // 20261104 ZJH 一张卡
            r.strNode = strNode;                 // 20261104 ZJH 身份
            r.strTitle = strNode;                // 20261104 ZJH 卡顶写节点名（与画布、阶段板同一个名字）
            r.strTip = asmNodeDescription(strNode);   // 20261104 ZJH 悬停说这个节点做什么（检查器那一句）
            // 20261104 ZJH 参数：先读方案那份，没接上再读运行时镜像
            abi::ParamSet ps;
            if (m_hooks.fnFlowParams) ps = m_hooks.fnFlowParams(m_model.createdName(), strNode);
            else if (m_hooks.fnNodeParams) ps = m_hooks.fnNodeParams(m_model.createdName(), strNode);
            for (const KeySpec& k : plan.second) {   // 20261104 ZJH 逐个关键参数
                const QString strKey = QString::fromLatin1(k.szKey);   // 20261104 ZJH 键
                QString strValue = tr("缺省");                         // 20261104 ZJH 方案里没写 = 用工具的缺省
                if (ps.contains(strKey)) {                             // 20261104 ZJH 写了：按类型说
                    const QVariant v = ps.value(strKey);               // 20261104 ZJH 值
                    if (strKey == QLatin1String("coord")) strValue = lstCoord.value(v.toInt(), asmValueText({v}));         // 20261104 ZJH 枚举：写名字
                    else if (strKey == QLatin1String("method")) strValue = lstMethod.value(v.toInt(), asmValueText({v}));  // 20261104 ZJH 枚举：写名字
                    else strValue = asmValueText({v});                 // 20261104 ZJH 数 / 是否：同检查器的写法
                }
                r.lstLines << tr("%1：%2").arg(k.strLabel, strValue);   // 20261104 ZJH 一行「名：值」
            }
            vec << r;                            // 20261104 ZJH 收下
        }
    }
    m_pKeyParams->setCards(vec);                 // 20261104 ZJH 节点没变只改字
    if (m_pKeyTitle) m_pKeyTitle->setVisible(!vec.isEmpty());   // 20261104 ZJH 评审：没有卡（只拾取的工位）标题与 ⓘ 一起藏
    m_pKeyParams->setVisible(!vec.isEmpty());    // 20261104 ZJH 同上
}

// 20261103 ZJH P5 ④ 的闭环 / 复检开关（原第 2 步那一行；原来那块阶段板挪进了 ⑥，在工作台那块）
void AsmWizardPage::syncSections() {
    syncKeyParams();   // 20261104 ZJH P5-3 关键参数卡跟着段（有没有闭环 / 复检）与方案里的参数
    const QVector<AsmWizardSection> vecSec = m_model.sections();   // 20261011 ZJH 闭环、复检（勾选按草稿：用户刚点的样子）
    if (vecSec.size() >= 2) {  // 20261031 ZJH 有闭环与复检两项
        const QSignalBlocker blkLoop(m_pLoop);                     // 20261031 ZJH 程序化摆：挡住闭环勾选的信号
        m_pLoop->setChecked(vecSec.at(0).bOn);                     // 20261031 ZJH 闭环勾不勾
        m_pLoop->setToolTip(vecSec.at(0).strNote);                 // 20261031 ZJH 闭环的说明
        const QSignalBlocker blkRe(m_pRecheck);                    // 20261031 ZJH 程序化摆：挡住复检勾选的信号
        m_pRecheck->setChecked(vecSec.at(1).bOn);                  // 20261031 ZJH 复检勾不勾
        // 20261103 ZJH P5：复检这里也能改——说明不再指去第 1 步（只拾取照旧说没有复检段）
        m_pRecheck->setToolTip(m_model.def().hasCore() ? tr("贴完按拍照位置再拍一遍，量对象相对目标还差多少；超了判 NG（与「① 拍照位置」的复检芯片是同一处）")
                                                       : vecSec.at(1).strNote);
    }
    // 20261106 ZJH 现场简化 P5：超限框照草稿（程序化摆不发改动；正在敲的不覆盖）
    {
        const align::AxisMoveLimit& lim = m_model.def().limits;
        const double arrV[3][2] = {{lim.dMinX, lim.dMaxX}, {lim.dMinY, lim.dMaxY}, {lim.dMinD, lim.dMaxD}};
        for (int k = 0; k < 3; ++k) {
            for (int m = 0; m < 2; ++m) {
                QDoubleSpinBox* pSpin = m_arrLimitSpin[k][m];
                if (pSpin->hasFocus()) continue;
                const QSignalBlocker blk(pSpin);
                pSpin->setValue(arrV[k][m]);
            }
        }
    }
    m_pLoop->setEnabled(m_model.created() && !vecSec.isEmpty() && vecSec.at(0).bEditable);   // 20261013 ZJH Q9c-T6 贴装 / 只拾取：闭环开不了
    m_pRecheck->setEnabled(m_model.created() && m_model.def().hasCore());                    // 20261103 ZJH 只拾取没有复检段：灰
}

// 20261031 ZJH 第 3 步：标定表、基准位编辑区的相机下拉与编辑区、「全部开始」的门
void AsmWizardPage::syncStep3() {
    // 20261104 ZJH P5-2 评审 7：这里不再置「训没训要重问」——每回整页刷都整份重问会把一次点击放大成几倍扫描；
    // 要新数据的入口自己置（换到 ②、露面、生效、方案变了、点「全部开始」、模板训完的 refreshFacts）
    // 20261011 ZJH 标定表：每个「相机 / 用途」一行 + 旋转中心 + 手眼标定（灰）。Q2e 评审 B-I5：按方案里那份（标定标的是方案里的位置）
    const QVector<AsmWizardCalibKey> vecHave =
        (m_model.created() && m_hooks.fnCalibKeys) ? m_hooks.fnCalibKeys(m_model.createdName()) : QVector<AsmWizardCalibKey>();
    const QVector<AsmWizardCalibRow> rows = AsmWizardModel::calibRowsOf(m_model.created() ? m_defApplied : m_model.def(), vecHave);  // 20261031 ZJH 每个「相机 / 用途」一行（已做的标定按钩子给的键认）
    const ThemeTokens& t = Theme::instance().tokens();  // 20261031 ZJH 主题色令牌
    m_pCalib->setRowCount(static_cast<int>(rows.size()));  // 20261031 ZJH 行数照模型
    for (int i = 0; i < rows.size(); ++i) {        // 20261031 ZJH 逐行填
        const AsmWizardCalibRow& r = rows.at(i);   // 20261011 ZJH 第 i 行
        auto* pTitle = new QTableWidgetItem(r.strTitle);   // 20261031 ZJH 第 0 列：标题
        auto* pStatus = new QTableWidgetItem(r.strStatus);  // 20261031 ZJH 第 1 列：状态
        pStatus->setToolTip(r.strStatus);                   // 20261031 ZJH 状态可能长：悬停看全文
        // 20261011 ZJH 已标定绿、不能这样标的灰、未做照常
        const QColor c = r.bDone ? t.colorOkText : (r.bCanCalib ? t.colorText : t.colorTextDim);
        pStatus->setForeground(c);  // 20261031 ZJH 状态字按完成与否上色
        if (!r.bCanCalib) pTitle->setForeground(t.colorTextDim);  // 20261031 ZJH 不能这样标的行标题也压暗
        m_pCalib->setItem(i, 0, pTitle);  // 20261031 ZJH 放进第 0 列
        m_pCalib->setItem(i, 1, pStatus);  // 20261031 ZJH 放进第 1 列
        // 20261012 ZJH Q9b-T3 基准位列：管基准位的行写「当前位姿」或 (X, Y, θ)；旋转中心 / 手眼 / 随对象标的目标行空着
        QString strBase;
        if (!r.strBasePosition.isEmpty()) {  // 20261031 ZJH 这一行管基准位
            // 20261031 ZJH 设了单独基准位写三个数，否则写当前位姿
            strBase = r.bBase ? tr("(%1, %2, %3°)").arg(r.axisBase.dX, 0, 'f', 3).arg(r.axisBase.dY, 0, 'f', 3).arg(r.axisBase.dD, 0, 'f', 3)
                              : tr("当前位姿");
        }
        auto* pBaseItem = new QTableWidgetItem(strBase);  // 20261031 ZJH 第 2 列：基准位
        pBaseItem->setToolTip(r.strBasePosition.isEmpty() ? QString() : tr("挂在位置「%1」上").arg(r.strBasePosition));  // 20261031 ZJH 悬停说明挂在哪个位置上
        m_pCalib->setItem(i, 2, pBaseItem);               // 20261031 ZJH 放进第 2 列
    }
    // 20261012 ZJH Q9b-T3 基准位编辑区的相机下拉：能标的相机（按标定表顺序），保住原来选的那台
    const QString strKeep = m_pBaseCam->currentText();   // 20261012 ZJH 原来选的相机
    {
        const QSignalBlocker blk(m_pBaseCam);            // 20261031 ZJH 重填时挡住下拉的信号
        m_pBaseCam->clear();  // 20261031 ZJH 清空重填
        for (const AsmWizardCalibRow& r : rows) {        // 20261031 ZJH 按标定表顺序
            if (!r.strBasePosition.isEmpty() && m_pBaseCam->findText(r.strCamera) < 0) m_pBaseCam->addItem(r.strCamera, r.strBasePosition);  // 20261031 ZJH 管基准位的相机各一项，数据是标定用的位置名
        }
        m_pBaseCam->setCurrentIndex(std::max(0, m_pBaseCam->findText(strKeep)));  // 20261031 ZJH 保住原来选的那台（没有了落第一项）
    }
    syncBaseEditor();  // 20261031 ZJH 编辑区跟当前选的相机
    syncCalibParams();   // 20261106 ZJH 现场简化 P4：走位步长与 PLC 整数倍率跟上
    refreshCalibGate();                       // 20261031 ZJH 状态行跟上
}

// 20261106 ZJH 现场简化 P4 走位步长与 PLC 整数倍率跟方案（见头文件）：程序化摆，不发改动；正在敲的框不覆盖
void AsmWizardPage::syncCalibParams() {
    static const char* const s_arrKeys[3] = {"stepX", "stepY", "stepD"};   // 20261106 ZJH 「标定走位」的三个键
    const bool bCanWrite = m_model.created() && static_cast<bool>(m_hooks.fnSetFlowParam);   // 20261106 ZJH 建了工位、接上了才能改
    abi::ParamSet ps;   // 20261106 ZJH 方案里那份（带缺省）
    if (m_model.created() && m_hooks.fnFlowParams) ps = m_hooks.fnFlowParams(m_model.createdName(), assembly::trunk::kCalibWalk);
    for (int k = 0; k < 3; ++k) {   // 20261106 ZJH 逐个框
        QDoubleSpinBox* pSpin = m_arrStepSpin[k];
        pSpin->setEnabled(bCanWrite);   // 20261106 ZJH 没建 / 没接上：灰
        pSpin->setToolTip(bCanWrite ? QString() : tr("先建工位"));
        if (pSpin->hasFocus()) continue;   // 20261106 ZJH 正在敲：不覆盖
        const QString strKey = QString::fromLatin1(s_arrKeys[k]);
        if (!ps.contains(strKey)) continue;   // 20261106 ZJH 读不到：留着框里的
        const QSignalBlocker blk(pSpin);      // 20261106 ZJH 程序化摆：不发改动
        pSpin->setValue(ps.value(strKey).toDouble());
    }
    {
        const QSignalBlocker blk(m_pIntExp);   // 20261106 ZJH 程序化摆
        if (!m_pIntExp->hasFocus()) m_pIntExp->setValue(m_model.def().plc.nIntExp);   // 20261106 ZJH 草稿里那份（改了没生效时也显示改后的）
    }
    // 20261106 ZJH 换算提示：寄存器里的 1 是多少（用户 11-06「做好提示即可」）
    const int nExp = m_pIntExp->value();
    const QString strUnit = QString::number(1.0 / assembly::plcIntScale(nExp), 'f', nExp);   // 20261106 ZJH 0.1 / 0.01 / 0.001 / 0.0001
    m_pIntExpHint->setText(tr("寄存器里的 1 = %1 mm（角度 %1°）；PLC 程序要按同一个倍率换算").arg(strUnit));
}

// 20261106 ZJH 现场简化 P4 走位步长框改了（见头文件）
void AsmWizardPage::onCalibStepEdited(int nAxis) {
    if (m_bSyncing || nAxis < 0 || nAxis > 2) return;   // 20261106 ZJH 程序化摆时不算
    if (!m_model.created() || !m_hooks.fnSetFlowParam) return;   // 20261106 ZJH 没建 / 没接上
    static const char* const s_arrKeys[3] = {"stepX", "stepY", "stepD"};   // 20261106 ZJH 同 syncCalibParams
    static const char* const s_arrAxis[3] = {"X", "Y", "θ"};
    QDoubleSpinBox* pSpin = m_arrStepSpin[nAxis];
    QVariant vFixed;   // 20261106 ZJH 实际写进的
    QString strErr;    // 20261106 ZJH 写不进的原因
    if (!m_hooks.fnSetFlowParam(m_model.createdName(), assembly::trunk::kCalibWalk, QString::fromLatin1(s_arrKeys[nAxis]), pSpin->value(), &vFixed, &strErr)) {
        showMessage(tr("走位步长没改成：%1").arg(strErr), 3);   // 20261106 ZJH 说原因
        syncCalibParams();                                       // 20261106 ZJH 框回方案里那份
        return;
    }
    if (vFixed.isValid() && !qFuzzyCompare(vFixed.toDouble(), pSpin->value())) {   // 20261106 ZJH 被修正了：框跟上
        const QSignalBlocker blk(pSpin);
        pSpin->setValue(vFixed.toDouble());
    }
    showMessage(tr("走位步长 %1 = %2%3（下次 PLC 发标定起作用）").arg(QString::fromUtf8(s_arrAxis[nAxis])).arg(pSpin->value()).arg(pSpin->suffix()), 1);
}

// 20261106 ZJH 现场简化 P5 ④ 超限框改了（见头文件）
void AsmWizardPage::onLimitsEdited() {
    if (m_bSyncing) return;   // 20261106 ZJH 程序化摆时不算
    align::AxisMoveLimit lim = m_model.def().limits;   // 20261106 ZJH 从草稿那份起
    lim.dMinX = m_arrLimitSpin[0][0]->value();
    lim.dMaxX = m_arrLimitSpin[0][1]->value();
    lim.dMinY = m_arrLimitSpin[1][0]->value();
    lim.dMaxY = m_arrLimitSpin[1][1]->value();
    lim.dMinD = m_arrLimitSpin[2][0]->value();
    lim.dMaxD = m_arrLimitSpin[2][1]->value();
    m_model.setLimits(lim);   // 20261106 ZJH 写进草稿（下限大于上限由校验在原因行点名）
    onDraftChanged();         // 20261106 ZJH 停手生效
}

// 20261106 ZJH 现场简化 P5 ⑤ 基址撞没撞（见头文件）：拿草稿与方案里别的装配工位比
void AsmWizardPage::refreshBaseClash() {
    if (!m_pBaseClash) return;   // 20261106 ZJH 还没建好
    QVector<QPair<QString, assembly::AssemblyDef>> vecOthers;   // 20261106 ZJH 别的装配工位
    if (m_hooks.fnStations && m_hooks.fnDefOf) {
        for (const QString& strSt : m_hooks.fnStations()) {
            if (strSt == m_model.createdName()) continue;   // 20261106 ZJH 自己不比
            assembly::AssemblyDef d;
            if (m_hooks.fnDefOf(strSt, &d)) vecOthers << qMakePair(strSt, d);   // 20261106 ZJH 读得出的才是装配工位
        }
    }
    const QStringList lst = assembly::asmPlcMapClashes(m_model.def(), vecOthers);   // 20261106 ZJH 同通道地址交叠的
    if (lst.isEmpty()) {
        m_pBaseClash->hide();
        return;
    }
    setChip(m_pBaseClash, lst.join(tr("；")), 2);   // 20261106 ZJH 警告色点名
    m_pBaseClash->setToolTip(lst.join(QLatin1Char('\n')));
    m_pBaseClash->show();
}

// 20261106 ZJH 用例口子：改超限框（两个都敲完离开）
bool AsmWizardPage::setLimitUi(int nAxis, double dMin, double dMax) {
    if (nAxis < 0 || nAxis > 2) return false;
    m_arrLimitSpin[nAxis][0]->setValue(dMin);
    m_arrLimitSpin[nAxis][1]->setValue(dMax);
    return qFuzzyCompare(m_arrLimitSpin[nAxis][0]->value(), dMin) && qFuzzyCompare(m_arrLimitSpin[nAxis][1]->value(), dMax);
}

// 20261106 ZJH 用例口子：超限框此刻的值
double AsmWizardPage::limitUi(int nAxis, bool bMax) const { return (nAxis < 0 || nAxis > 2) ? 0.0 : m_arrLimitSpin[nAxis][bMax ? 1 : 0]->value(); }

// 20261106 ZJH 用例口子：改命令字基址
bool AsmWizardPage::setPlcBaseUi(int nBase) {
    if (m_pPlcBase->isHidden()) return false;   // 20261106 ZJH 不是 PLC 命令字：藏着
    m_pPlcBase->setValue(nBase);
    return m_pPlcBase->value() == nBase;
}

// 20261106 ZJH 用例口子：改运动输出基址
bool AsmWizardPage::setMotionBaseUi(int nBase) {
    if (m_pMotionBase->isHidden()) return false;   // 20261106 ZJH 不走 PLC：藏着
    m_pMotionBase->setValue(nBase);
    return m_pMotionBase->value() == nBase;
}

QString AsmWizardPage::baseClashText() const { return m_pBaseClash->isHidden() ? QString() : m_pBaseClash->chipText(); }   // 20261106 ZJH 撞车提示（藏着 = 没撞）

// 20261106 ZJH 现场简化 P4 PLC 整数倍率改了（见头文件）：写草稿，停手生效（工位重新装配）
void AsmWizardPage::onIntExpEdited(int nExp) {
    if (m_bSyncing) return;           // 20261106 ZJH 程序化摆时不算
    m_model.setPlcIntExp(nExp);       // 20261106 ZJH 草稿的 plc.intExp
    syncCalibParams();                // 20261106 ZJH 提示跟上
    onDraftChanged();                 // 20261106 ZJH 原因行跟上，建过就起停手定时器
}

// 20261031 ZJH 基准位编辑区跟当前选的相机：勾选、三个数、「读当前」与说明（程序化摆，不发改动）
void AsmWizardPage::syncBaseEditor() {
    const QString strPos = m_pBaseCam->currentData().toString();                            // 20261012 ZJH 标定用的位置名
    const assembly::AsmPosition* pPos = strPos.isEmpty() ? nullptr : m_model.def().positionNamed(strPos);   // 20261012 ZJH 草稿里的那一行
    const bool bHave = pPos != nullptr;               // 20261012 ZJH 有能标的相机
    const bool bOwn = bHave && pPos->bCalibBase;      // 20261012 ZJH 设了单独基准位
    // 20261013 ZJH Q9b 评审 B-I1 / B-I2：换了位置（换相机、第一次）才强制回填三个数；同一个位置正在输入的不回填、没设基准位时留着框里的数
    const bool bSamePos = strPos == m_strBaseShownPos;   // 20261013 ZJH 编辑区里的数就是这个位置的
    if (!bSamePos) {                 // 20261031 ZJH 换了位置或第一次：重置编辑区的状态
        m_strBaseShownPos = strPos;  // 20261031 ZJH 记下编辑区现在摆的是哪个位置
        m_bBaseOwnPending = false;   // 20261013 ZJH 别的位置上「先勾着」作废
        m_bBaseSpinsFilled = bOwn;   // 20261013 ZJH 设了基准位 = 数是填过的
    }
    if (bOwn) m_bBaseOwnPending = false;               // 20261013 ZJH 已写进草稿
    const bool bChecked = bOwn || m_bBaseOwnPending;   // 20261013 ZJH 界面上勾不勾
    const bool bWasSyncing = m_bSyncing;              // 20261031 ZJH 记下进来时的同步标志，结束时还原
    m_bSyncing = true;                                // 20261012 ZJH 程序化摆：不算改动
    {
        const QSignalBlocker blk(m_pBaseOwn);         // 20261031 ZJH 改勾选时挡住它的信号
        m_pBaseOwn->setChecked(bChecked);             // 20261031 ZJH 勾不勾照草稿或「先勾着」
    }
    m_pBaseOwn->setEnabled(bHave);                    // 20261031 ZJH 有能标的相机才能勾
    const double arrV[3] = {bOwn ? pPos->axisCalibBase.dX : 0.0, bOwn ? pPos->axisCalibBase.dY : 0.0, bOwn ? pPos->axisCalibBase.dD : 0.0};  // 20261031 ZJH 设了单独基准位用它的三个数，否则摆 0
    for (int k = 0; k < 3; ++k) {                   // 20261031 ZJH 三个数框逐个摆
        QDoubleSpinBox* pSpin = m_arrBaseSpin[k];   // 20261013 ZJH 这一个数框
        const QSignalBlocker blk(pSpin);            // 20261031 ZJH 摆的时候挡住它的信号
        if (!bSamePos) {  // 20261031 ZJH 换了位置：强制回填
            if (pSpin->hasFocus()) pSpin->clearFocus();   // 20261013 ZJH 换了位置：先收回焦点再强制回填（上一台相机敲了一半的字作废）
            pSpin->setValue(arrV[k]);                     // 20261031 ZJH 回填这个位置的数
        } else if (bOwn) {              // 20261031 ZJH 同一个位置且设了基准位
            fillSpin(pSpin, arrV[k]);   // 20261013 ZJH 同一个位置：正在输入的不回填（停手生效、方案重铺不打断）
        }
        pSpin->setEnabled(bChecked);    // 20261031 ZJH 勾着才能改数
    }
    // 20261013 ZJH Q9b 评审 B-M1：产线发不了（没装配、没启动、动作进行中）时「读当前」灰着、悬停说原因
    const QString strLine = m_model.created() ? lineBlockedWhy() : tr("先建工位");   // 20261013 ZJH 读不了的原因（空 = 能读）
    const bool bCanRead = bHave && static_cast<bool>(m_hooks.fnCurrentPose) && strLine.isEmpty();  // 20261031 ZJH 能读：有相机、钩子接上、产线能发
    m_pBaseRead->setEnabled(bCanRead);           // 20261031 ZJH 「读当前」亮不亮
    m_pBaseRead->setToolTip(bCanRead || !bHave ? tr("读运动输出此刻的位姿当这台相机的基准位（装配工位要在跑；动作进行中读不了）") : strLine);  // 20261031 ZJH 能读或没相机时说做什么，否则说原因
    if (!bHave) {  // 20261031 ZJH 没有能标的相机
        setChip(m_pBaseWhy, tr("没有能标的相机"), 2);   // 20261013 ZJH Q9b 评审 B-M6：不是成功色
    } else if (m_bBaseOwnPending) {              // 20261031 ZJH 勾着但还没写进草稿
        setChip(m_pBaseWhy, tr("先「读当前」或手填三个数（填过才生效）"), 2);  // 20261031 ZJH 警告级提示要先填数
    } else if (!bOwn) {  // 20261031 ZJH 没设单独基准位：共用当前位姿
        setChip(m_pBaseWhy, tr("「%1」与别的相机共用走位前的当前位姿").arg(m_pBaseCam->currentText()), 0);  // 20261031 ZJH 普通级说明共用
    } else {  // 20261031 ZJH 设了单独基准位
        // 20261013 ZJH Q9b 评审 B-M6：不说行话
        setChip(m_pBaseWhy, tr("标定走位先走到 (%1, %2, %3°) 再走 12 步（动之前会先核平台 / 机械手够不够得着）")
                                .arg(arrV[0], 0, 'f', 3).arg(arrV[1], 0, 'f', 3).arg(arrV[2], 0, 'f', 3), 0);
    }
    m_bSyncing = bWasSyncing;  // 20261031 ZJH 还原同步标志
}

// 20261031 ZJH 基准位三个数框改了：写进草稿，停手后生效
void AsmWizardPage::onBaseEdited() {
    if (m_bSyncing) return;                                         // 20261012 ZJH 程序化摆
    const QString strPos = m_pBaseCam->currentData().toString();    // 20261012 ZJH 标定用的位置名
    if (strPos.isEmpty() || !m_pBaseOwn->isChecked()) return;       // 20261013 ZJH 没勾：数框灰着，不会到这里
    // 20261013 ZJH Q9b 评审 B-I2：数框改了 = 填过，写进草稿
    m_bBaseSpinsFilled = true;
    m_bBaseOwnPending = false;  // 20261031 ZJH 写进草稿了，不再是「先勾着」
    if (m_model.setCalibBase(strPos, align::Axis3{m_arrBaseSpin[0]->value(), m_arrBaseSpin[1]->value(), m_arrBaseSpin[2]->value()})) {  // 20261031 ZJH 模型收下了这组数才算改动
        onDraftChanged();   // 20261012 ZJH 停手 0.8 秒生效（同第 1 步）
    }
    syncBaseEditor();       // 20261031 ZJH 编辑区跟草稿
}

// 20261031 ZJH 勾 / 取消「单独基准位」：取消清掉草稿里那份，勾上先试读当前位姿
void AsmWizardPage::onBaseOwnToggled(bool bOn) {
    if (m_bSyncing) return;                                         // 20261013 ZJH 程序化摆
    const QString strPos = m_pBaseCam->currentData().toString();    // 20261013 ZJH 标定用的位置名
    if (strPos.isEmpty()) return;  // 20261031 ZJH 没有能标的相机
    if (!bOn) {   // 20261013 ZJH 取消：回到共用当前位姿；框里的数留着（再勾上还在）
        m_bBaseOwnPending = false;  // 20261031 ZJH 不再是「先勾着」
        if (m_model.clearCalibBase(strPos)) onDraftChanged();  // 20261031 ZJH 草稿里有才算改动
        syncBaseEditor();           // 20261031 ZJH 编辑区跟草稿
        return;                     // 20261031 ZJH 取消到此为止
    }
    // 20261013 ZJH Q9b 评审 B-I2：勾上——先试着读当前位姿，读到就填上写进草稿；读不到时，框里的数是填过的（取消前留下的）就照它写；
    // 都没有只勾界面、不写草稿（原来当场把 (0, 0, 0°) 写进草稿，0.8 秒后进方案，下次标定先大跨度走到原点）
    align::Axis3 axis;     // 20261013 ZJH 读到的当前位姿
    QString strReadErr;    // 20261013 ZJH 读不到的原因
    if (readCurrentPose(&axis, &strReadErr)) {  // 20261031 ZJH 读到了当前位姿
        const double arrV[3] = {axis.dX, axis.dY, axis.dD};  // 20261031 ZJH 读到的三个数
        for (int k = 0; k < 3; ++k) {                        // 20261031 ZJH 逐框填
            const QSignalBlocker blk(m_arrBaseSpin[k]);      // 20261031 ZJH 填的时候挡住信号（下面整组提交一次）
            m_arrBaseSpin[k]->setValue(arrV[k]);             // 20261031 ZJH 填进框里
        }
        onBaseEdited();  // 20261031 ZJH 与手填同一条路写进草稿
        // 20261031 ZJH 点名是哪台相机的基准位
        setChip(m_pBaseWhy, tr("已读当前位姿 (%1, %2, %3°)，作「%4」的基准位").arg(axis.dX, 0, 'f', 3).arg(axis.dY, 0, 'f', 3).arg(axis.dD, 0, 'f', 3)
                                .arg(m_pBaseCam->currentText()), 0);
        return;                 // 20261031 ZJH 勾上到此为止
    }
    if (m_bBaseSpinsFilled) {   // 20261013 ZJH 框里是填过的数：照它写
        onBaseEdited();         // 20261031 ZJH 照框里的数写进草稿
        return;                 // 20261031 ZJH 勾上到此为止
    }
    m_bBaseOwnPending = true;   // 20261013 ZJH 只勾界面
    syncBaseEditor();           // 20261031 ZJH 编辑区按「先勾着」摆
    // 20261031 ZJH 读不到时说原因，叫用户手填
    setChip(m_pBaseWhy, strReadErr.isEmpty() ? tr("先「读当前」或手填三个数（填过才生效）")
                                             : tr("读不到当前位姿：%1——手填三个数（填过才生效）").arg(strReadErr), 2);
}

// 20261031 ZJH 读平台此刻的位姿：产线发不了时不读，读的时候界面线程等应答所以给忙光标
bool AsmWizardPage::readCurrentPose(align::Axis3* pOut, QString* pErr) {
    if (!m_hooks.fnCurrentPose || !m_model.created()) return false;   // 20261013 ZJH 没接上 / 没建：不读（不算原因）
    const QString strLine = lineBlockedWhy();   // 20261013 ZJH Q9b 评审 B-M1：产线发不了时不读（读不了还卡界面）
    if (!strLine.isEmpty()) {                   // 20261031 ZJH 产线发不了
        if (pErr) *pErr = strLine;              // 20261031 ZJH 原因交给调用方
        return false;  // 20261031 ZJH 不读
    }
    // 20261013 ZJH Q9b 评审 B-M1：一问一答在界面线程上，机械手不应答时最长卡两个应答时限——这期间忙光标
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const bool bOk = m_hooks.fnCurrentPose(m_model.createdName(), pOut, pErr);  // 20261031 ZJH 经钩子一问一答读位姿
    QApplication::restoreOverrideCursor();  // 20261031 ZJH 恢复光标
    return bOk;   // 20261013 ZJH 读到没有
}

// 20261031 ZJH 「读当前」：读到就勾上单独基准位、填上三个数并写进草稿
void AsmWizardPage::onReadPose() {
    align::Axis3 axis;   // 20261012 ZJH 读到的当前位姿
    QString strErr;      // 20261012 ZJH 读不到的原因
    if (!readCurrentPose(&axis, &strErr)) {  // 20261031 ZJH 读不到
        if (!strErr.isEmpty()) setChip(m_pBaseWhy, tr("读不到当前位姿：%1").arg(strErr), 2);  // 20261031 ZJH 有原因才说（没接上 / 没建时不说）
        return;          // 20261031 ZJH 不改
    }
    // 20261012 ZJH 读到了：勾上单独基准位、三个数填上，与手填同一条路写进草稿
    {
        const QSignalBlocker blk(m_pBaseOwn);  // 20261031 ZJH 改勾选时挡住它的信号（不走取消 / 勾上那条路）
        m_pBaseOwn->setChecked(true);          // 20261031 ZJH 勾上单独基准位
    }
    const double arrV[3] = {axis.dX, axis.dY, axis.dD};  // 20261031 ZJH 读到的三个数
    for (int k = 0; k < 3; ++k) {                        // 20261031 ZJH 逐框填
        const QSignalBlocker blk(m_arrBaseSpin[k]);      // 20261031 ZJH 填的时候挡住信号（下面整组提交一次）
        m_arrBaseSpin[k]->setValue(arrV[k]);             // 20261031 ZJH 填进框里
    }
    onBaseEdited();  // 20261031 ZJH 与手填同一条路写进草稿
    // 20261013 ZJH Q9b 评审 B-M6：点名是哪台相机的基准位（选错相机看得出来）
    setChip(m_pBaseWhy, tr("已读当前位姿 (%1, %2, %3°)，作「%4」的基准位").arg(axis.dX, 0, 'f', 3).arg(axis.dY, 0, 'f', 3).arg(axis.dD, 0, 'f', 3)
                            .arg(m_pBaseCam->currentText()), 0);
}

// 20261031 ZJH 第 4 步：一键调优门、基准行、去训练 Mark 按钮，以及示教一行
void AsmWizardPage::syncStep4() {
    // 20261011 ZJH 一键调优（Q5）；20261012 ZJH Q5-T7：能调的工具由组合根按方案数（没建时不问）；Q5 评审 B-8：连同忙态一起在 refreshTuneGate 里摆
    refreshTuneGate();
    syncRefRows();   // 20261026 ZJH P2-g3 目标+对象的基准行
    syncMarkCards();     // 20261104 ZJH P5-2 产品 Mark 卡（每个拍照位置一张；位置没变只改字）
    refreshTeachGate();  // 20261031 ZJH 示教一行跟上
}

// 20261105 ZJH P6-1 卡上换了定位方式（见头文件）：与 ① 位置表那一列同一处——草稿里按位置名找到那一行改，停手 0.8 s 生效
void AsmWizardPage::pickCardLocator(const QString& strPos, const QString& strLoc) {
    for (int i = 0; i < m_model.positionCount(); ++i) {                                   // 20261104 ZJH 草稿里逐行找
        if (m_model.def().vecPositions.at(i).strName != strPos) continue;                 // 20261104 ZJH 不是这一行
        editPosition(i, [strLoc](assembly::AsmPosition& q) { q.strLocator = strLoc; });   // 20261104 ZJH 改这一行的定位方式
        warnLocatorWithoutBase(strPos, strLoc);   // 20261105 ZJH P6 评审 7
        // 20261104 ZJH 评审 3：editPosition 把 ① 的表当成「已经是这个样子」（那是给表格自己的格子改用的）——这一路不是，下回整张重摆
        m_vecTableRows.clear();
        // 20261104 ZJH 开着的就是它（马上换定位节点了）：请宿主收起（20261105 ZJH 两排卡都看：没有标定点时同一个位置两排都有）
        if (m_pMarkCards->openPosition() == strPos || (m_pCalibCards && m_pCalibCards->openPosition() == strPos)) emit templateClosed();
        syncMarkCards();    // 20261104 ZJH 卡上当场显示草稿的定位方式（状态字、「训练 / 设置」）
        syncCalibCards();   // 20261105 ZJH ② 的卡同上
        return;             // 20261104 ZJH 改完
    }
}

// 20261105 ZJH P6 评审 7 见头文件
void AsmWizardPage::warnLocatorWithoutBase(const QString& strPos, const QString& strLoc) {
    const bool bNoBase = strLoc == QLatin1String(assembly::kAsmLocatorCircle) || strLoc == QLatin1String(assembly::kAsmLocatorRect)
                         || strLoc == QLatin1String(assembly::kAsmLocatorBlob);   // 20261105 ZJH 不发基准的三种
    if (!bNoBase) return;
    const auto& vecSlots = m_model.def().vecSlots;   // 20261105 ZJH 草稿里的卡槽
    const bool bHasSlot = std::any_of(vecSlots.cbegin(), vecSlots.cend(), [&strPos](const assembly::AsmSlot& s) { return s.strPosition == strPos; });
    if (!bHasSlot) return;
    showMessage(tr("「%1」挂着卡槽工具：%2不发基准，卡槽工具的框不跟着件走（要跟就用三种匹配或找顶点）").arg(strPos, asmLocatorText(strLoc)), 2);
}

// 20261104 ZJH P5-2 一张卡的内容（见头文件）
AsmMarkCardRow AsmWizardPage::cardRowOf(const assembly::AsmPosition& p, bool bProduct) const {
    AsmMarkCardRow r;                         // 20261104 ZJH 结果
    r.strPosition = p.strName;                // 20261104 ZJH 位置名（卡的身份）
    r.strStation = positionStationOf(p);      // 20261104 ZJH 位置工位
    r.strNode = p.strMarkNode;                // 20261104 ZJH Mark 节点
    r.strCamera = p.strCamera;                // 20261104 ZJH 相机
    // 20261104 ZJH 用途一行：产品 Mark 卡带「看哪个 Mark」；标定模板卡说标定走位拍它
    const QString strRole = assembly::roleText(p.eRole);
    r.strSub = bProduct ? (p.strLookAt.isEmpty() ? strRole : tr("%1 · %2").arg(strRole, p.strLookAt)) : tr("%1 · 标定走位拍它").arg(strRole);
    r.strLocator = p.strLocator;              // 20261104 ZJH 定位方式（方案里那份）
    // 20261104 ZJH 草稿里改过还没生效：卡上先显示草稿的（不然停手那 0.8 s 里下拉跳回旧的）；20261105 ZJH P6-1 标定卡也能换了，同样看草稿
    for (const assembly::AsmPosition& q : m_model.def().vecPositions) {
        if (q.strName == p.strName) r.strLocator = q.strLocator;   // 20261104 ZJH 同名那一行
    }
    r.bLocatorEditable = true;                // 20261105 ZJH P6-1 产品 Mark 卡七种、标定卡三种匹配都能换
    r.bCalibLocator = !bProduct;              // 20261105 ZJH 标定卡（① 拍照位置的卡不训、不露下拉）
    r.nTrained = trainedOf(p);                // 20261104 ZJH 训没训（缓存）
    // 20261109 ZJH 对位 Mark 工具链：有链的卡上用途一行后面写组合与取数（「+ 找圆1 → 点取 找圆1，角度取 Mark」）
    vision::Flow flow;                        // 20261109 ZJH 位置工位此刻的流程
    if (m_hooks.fnFlowOf && m_hooks.fnFlowOf(r.strStation, &flow)) {
        const QString strChain = assembly::asmMarkChainSummary(flow, p.strMarkNode);
        if (!strChain.isEmpty()) r.strSub = tr("%1 · %2").arg(r.strSub, strChain);
    }
    return r;                                 // 20261104 ZJH 交回
}

// 20261104 ZJH P5-2 ③ 产品 Mark 卡：每个拍照位置（标定点不列：它的 Mark 在 ②）一张；没对着工位时位置工位还不存在，不列
void AsmWizardPage::syncMarkCards() {
    if (!m_pMarkCards) return;                // 20261104 ZJH 构造期还没建好
    const assembly::AssemblyDef& defShown = m_model.created() ? m_defApplied : m_model.def();   // 20261011 ZJH Q2e 评审 B-I5：按方案里那份（位置工位名是真的）
    QVector<AsmMarkCardRow> vec;              // 20261104 ZJH 这一回的卡
    if (m_model.created()) {
        const QVector<QStringList> vecGroups = shotGroups();             // 20261107 ZJH S2 一拍组（卡上标与谁同一拍）
        for (const assembly::AsmPosition& p : defShown.vecPositions) {   // 20261104 ZJH 逐个位置
            if (p.eRole == assembly::AsmRole::Calib) continue;           // 20261026 ZJH P2-f2c：标定点的 Mark 在「② 标定」训
            AsmMarkCardRow r = cardRowOf(p, true);                       // 20261104 ZJH 一张产品 Mark 卡（每个 Mark 一张：各自训练）
            // 20261107 ZJH S2 卡上「拍」拍的是它所在的整组：标出与谁同一拍
            if (const QString strSame = sameShotText(vecGroups, p.strName); !strSame.isEmpty()) r.strSub = tr("%1 · %2").arg(r.strSub, strSame);
            vec << r;                                                    // 20261107 ZJH 一张
        }
    }
    m_pMarkCards->setCards(vec);              // 20261104 ZJH 位置没变只改字
    syncCardsBusy();                          // 20261104 ZJH 跑着的时候不开训练
    syncCardsOpen();                          // 20261104 ZJH 开着的那张跟上（重建过的卡要重新框）
}

// 20261104 ZJH P5-2 ② 标定模板卡：每个标定来源一张（同标定走位的来源规则；没对着工位不列）
void AsmWizardPage::syncCalibCards() {
    if (!m_pCalibCards) return;               // 20261104 ZJH 构造期还没建好
    const assembly::AssemblyDef& defNow = m_model.created() ? m_defApplied : m_model.def();   // 20261104 ZJH 按方案里那份
    QVector<AsmMarkCardRow> vec;              // 20261104 ZJH 这一回的卡
    if (m_model.created()) {
        // 20261104 ZJH 全部来源 = 「没训的来源」那套挑法里把每个都当没训（同一套规则，不另写一份）
        const QVector<assembly::AsmPosition> vecSrc = assembly::asmCalibUntrainedSources(defNow, [](const assembly::AsmPosition&) { return false; });
        const QVector<QStringList> vecGroups = shotGroups();             // 20261107 ZJH S2 一拍组（卡上标与谁同一拍）
        for (const assembly::AsmPosition& p : vecSrc) {                  // 20261104 ZJH 一张标定模板卡
            AsmMarkCardRow r = cardRowOf(p, false);                      // 20261107 ZJH 卡的内容
            // 20261107 ZJH S2 卡上「拍」拍的是它所在的整组：标出与谁同一拍
            if (const QString strSame = sameShotText(vecGroups, p.strName); !strSame.isEmpty()) r.strSub = tr("%1 · %2").arg(r.strSub, strSame);
            vec << r;                                                    // 20261107 ZJH 一张
        }
    }
    m_pCalibCards->setCards(vec);             // 20261104 ZJH 位置没变只改字
    syncCardsBusy();                          // 20261104 ZJH 跑着的时候不开训练
    syncCardsOpen();                          // 20261104 ZJH 开着的那张跟上
}

// 20261104 ZJH P5-2 评审 4 见头文件（setBusy 没变不动：轮询每一跳叫也便宜）
void AsmWizardPage::syncCardsBusy() {
    const bool bGrabbing = !m_strGrabbing.isEmpty();                     // 20261104 ZJH P5-4 有一张在拍
    const bool bBusy = m_eBusy != Busy::None || bGrabbing || m_bCalibRunning;   // 20261104 ZJH 有动作 / 调优在跑，或在拍（20261106 ZJH PLC 发的标定在跑也算）
    // 20261104 ZJH 悬停说为什么灰（在拍点名哪一个）
    const QString strWhy = bGrabbing ? tr("正在拍「%1」：拍回来再点").arg(m_strGrabbing) : tr("标定 / 一键调优 / 示教在跑：跑完再拍、再训");
    for (AsmMarkCards* pCards : {m_pShotCards, m_pCalibCards, m_pMarkCards}) {   // 20261104 ZJH 三排
        if (pCards) pCards->setBusy(bBusy, strWhy);
    }
    // 20261104 ZJH P5-4 「全部位置一起拍」：有位置、不忙才能点
    if (m_pGrabAll) {
        // 20261104 ZJH P5-5 真软件走查：灰掉之前放掉它身上的焦点（不然 Qt 把焦点挪到下一个，页面跟着滚到曝光框 / 卡片那头）
        if (bBusy && m_pGrabAll->hasFocus()) m_pGrabAll->clearFocus();
        m_pGrabAll->setEnabled(!bBusy && m_pShotCards && !m_pShotCards->positions().isEmpty());
        m_pGrabAll->setToolTip(bBusy ? strWhy : tr("每一拍组（同一台相机、同一侧的位置）从相机取一帧（不用开线），钉成组里每个位置的调机图：② ③ 训练、框 Mark 都用这一张"));
    }
}

// 20261104 ZJH P5-4 ① 拍照位置卡：每个位置（标定点也列：标定模板也要它的图）一张；没对着工位时位置工位还不存在，不列
void AsmWizardPage::syncShotCards() {
    if (!m_pShotCards) return;                // 20261104 ZJH 构造期还没建好
    QVector<AsmMarkCardRow> vec;              // 20261104 ZJH 这一回的卡
    if (m_model.created()) {                  // 20261104 ZJH 对着工位才列
        // 20261107 ZJH S2（用户 11-07「产品上是两个 mark，不是直接拍一次就搞定了吗」）：同一拍组合成一张组卡——一张图、一颗「拍」，卡上列出组里各位置
        for (const QStringList& lstGroup : shotGroups()) {                   // 20261107 ZJH 按方案里那份（位置工位名是真的）逐组
            const assembly::AsmPosition* pFirst = m_defApplied.positionNamed(lstGroup.value(0));   // 20261107 ZJH 组里第一个：卡的身份、小图、来源都按它
            if (!pFirst) continue;                                           // 20261107 ZJH 防御：组是按这份表分的
            const assembly::AsmPosition& p = *pFirst;                        // 20261107 ZJH 下面沿用原来按位置的写法
            AsmMarkCardRow r = cardRowOf(p, false);                          // 20261104 ZJH 名字、工位、相机同 ② ③
            const QString strRole = assembly::roleText(p.eRole);             // 20261104 ZJH 用途
            r.strSub = p.strLookAt.isEmpty() ? strRole : tr("%1 · %2").arg(strRole, p.strLookAt);   // 20261104 ZJH 用途 · 看哪个 Mark
            r.bTrainable = false;                                            // 20261104 ZJH 这一排不训
            // 20261104 ZJH P5-5 图像来源：两个钩子都接上、读得到才露（读不到 = 没有图像源）
            QString strSrc;                                                  // 20261104 ZJH camera / folder / file
            QString strPath;                                                 // 20261104 ZJH 路径原文
            r.bSourceEditable = m_hooks.fnPositionSourceOf && m_hooks.fnSetPositionSource && m_hooks.fnPositionSourceOf(r.strStation, &strSrc, &strPath);
            r.strSource = strSrc;                                            // 20261104 ZJH 下拉选这一项
            r.strSourcePath = strPath;                                       // 20261104 ZJH 悬停看全文
            if (lstGroup.size() > 1) {                                       // 20261107 ZJH S2 组卡：几个位置同一拍
                r.lstMembers = lstGroup;                                     // 20261107 ZJH 卡上的位置
                r.strTitle = lstGroup.join(QStringLiteral(" + "));           // 20261107 ZJH 顶行「对象1 + 对象2」   // i18n: skip（拼名字）
                r.strSub = tr("同一拍：%1 个位置共用一张图").arg(lstGroup.size());   // 20261107 ZJH 用途一行改说同一拍
                QStringList lstLines;                                        // 20261107 ZJH 逐个位置一行
                for (const QString& strName : lstGroup) {                    // 20261107 ZJH 组里逐个位置
                    const assembly::AsmPosition* q = m_defApplied.positionNamed(strName);   // 20261107 ZJH 这个位置
                    if (!q) continue;                                        // 20261107 ZJH 防御：组是按这份表分的
                    QString strLoc = q->strLocator;                          // 20261107 ZJH 定位方式：草稿里改过还没生效的先显示草稿的（同 cardRowOf）
                    if (const assembly::AsmPosition* d = m_model.def().positionNamed(strName)) strLoc = d->strLocator;
                    const int nTrained = trainedOf(*q);                      // 20261107 ZJH 训没训（缓存）
                    // 20261107 ZJH 训没训的说法同 ③ 卡：几何类写定位方式（不用训）、匹配类写训过 / 没训 / 看不到
                    const QString strState = !assembly::asmLocatorTrained(strLoc) ? asmLocatorText(strLoc)
                                             : nTrained > 0                       ? tr("已训练")
                                             : nTrained == 0                      ? tr("没训练")
                                                                                  : tr("训没训看不到");
                    lstLines << tr("%1 · %2 · %3").arg(strName, assembly::roleText(q->eRole), strState);   // 20261107 ZJH 名字 · 用途 · 训没训
                }
                r.strMembers = lstLines.join(QLatin1Char('\n'));             // 20261107 ZJH 一行一个
                // 20261107 ZJH 一张图里几个一样的 Mark 整图搜索只报一个、还随机：每个 Mark 框自己的搜索区，或者用形状不同的 Mark
                r.strNote = tr("同一张图里找几个 Mark：每个 Mark 框自己的搜索区，或者 Mark 形状不同");
            }
            vec << r;                                                        // 20261104 ZJH 一张
        }
    }
    m_pShotCards->setCards(vec);              // 20261104 ZJH 位置没变只改字
    syncCardsBusy();                          // 20261104 ZJH 「拍」「全部位置一起拍」跟忙态
}

// 20261104 ZJH P5-4 位置用到的相机（去重、按表顺序）；20261104 ZJH P5-5 评审 L7：读图片文件夹 / 单张图片的位置不读相机，它的相机不算（曝光不下发给它）
QStringList AsmWizardPage::positionCameras() const {
    QStringList lst;                                                       // 20261104 ZJH 结果
    for (const assembly::AsmPosition& p : m_defApplied.vecPositions) {     // 20261104 ZJH 按方案里那份
        QString strSrc;                                                    // 20261104 ZJH P5-5 这个位置的图像来源
        if (m_hooks.fnPositionSourceOf && m_hooks.fnPositionSourceOf(positionStationOf(p), &strSrc, nullptr) && strSrc != QLatin1String("camera")) continue;   // 20261104 ZJH 读盘：跳过
        if (!p.strCamera.isEmpty() && !lst.contains(p.strCamera)) lst << p.strCamera;   // 20261104 ZJH 没见过的才加
    }
    return lst;                                                            // 20261104 ZJH 交回
}

// 20261107 ZJH S2 一拍组（见头文件）：取图来源按位置工位问（读盘的写「种类|路径」，相机来源不写）——同相机同侧、读同一个来源的才同一拍
QVector<QStringList> AsmWizardPage::shotGroups() const {
    QHash<QString, QString> mapSource;                                     // 20261107 ZJH 位置名 → 取图来源键
    for (const assembly::AsmPosition& p : m_defApplied.vecPositions) {     // 20261107 ZJH 按方案里那份（位置工位名是真的）
        QString strSrc;                                                    // 20261107 ZJH camera / folder / file
        QString strPath;                                                   // 20261107 ZJH 路径原文
        if (!m_hooks.fnPositionSourceOf || !m_hooks.fnPositionSourceOf(positionStationOf(p), &strSrc, &strPath)) continue;   // 20261107 ZJH 问不到：按相机
        if (strSrc != QLatin1String("camera")) mapSource.insert(p.strName, strSrc + QLatin1Char('|') + strPath);   // 20261107 ZJH 读盘：种类 + 路径
    }
    return assembly::asmShotGroups(m_defApplied.vecPositions, mapSource);  // 20261107 ZJH 同生产拍照阶段的口径分组
}

// 20261107 ZJH S2 ②③ 卡上「与 X 同一拍」（见头文件）
QString AsmWizardPage::sameShotText(const QVector<QStringList>& vecGroups, const QString& strPosition) const {
    for (const QStringList& lstGroup : vecGroups) {                        // 20261107 ZJH 找它所在的组
        if (!lstGroup.contains(strPosition)) continue;                     // 20261107 ZJH 不是这一组
        QStringList lstOthers = lstGroup;                                  // 20261107 ZJH 组里别的位置
        lstOthers.removeAll(strPosition);                                  // 20261107 ZJH 去掉它自己
        if (lstOthers.isEmpty()) return QString();                         // 20261107 ZJH 自己一组：不说
        return tr("与「%1」同一拍").arg(lstOthers.join(tr("、")));          // 20261107 ZJH 卡上点「拍」拍的是整组
    }
    return QString();                                                      // 20261107 ZJH 不在任何组里（防御）
}

// 20261104 ZJH P5-4 ① 曝光框跟方案：接上了、对着工位、有相机才露；正在敲时不覆盖
void AsmWizardPage::syncExposureRow() {
    if (!m_pExpo) return;                                                    // 20261104 ZJH 构造期还没建好
    const QStringList lstCams = m_model.created() ? positionCameras() : QStringList();   // 20261104 ZJH 位置用到的相机
    const bool bOn = m_hooks.fnExposureOf && m_hooks.fnSetExposure && !lstCams.isEmpty();   // 20261104 ZJH 露不露
    m_pExpo->setVisible(bOn);                                                // 20261104 ZJH 露 / 藏
    if (!bOn || m_pExpo->hasFocus()) return;                                 // 20261104 ZJH 藏着 / 正在敲：不刷值
    const double dUs = m_hooks.fnExposureOf(lstCams.first());                // 20261104 ZJH 第一台的曝光（几台不一样时悬停说）
    {
        const QSignalBlocker blk(m_pExpo);                                   // 20261104 ZJH 程序化刷值不下发
        m_pExpo->setValue(dUs > 0 ? qRound(dUs) : 0);                        // 20261104 ZJH 读不到写「曝光读不到」
    }
    // 20261104 ZJH 悬停：下发到哪几台
    m_pExpo->setToolTip(tr("曝光（µs）：改了下发到这个对位工位用的全部相机（%1）、写进方案，能撤销；显示的是第一台的").arg(lstCams.join(tr("、"))));
}

// 20261104 ZJH P5-4 ① 改了曝光：逐台下发、写方案（每台记一步撤销），说结果；完了按方案重刷框
void AsmWizardPage::onExposureEdited(int nUs) {
    if (nUs <= 0 || !m_hooks.fnSetExposure) return;    // 20261104 ZJH 「曝光读不到」那一格 / 没接上：不写
    // 20261104 ZJH 评审 M1：同图像源页——调机态、有「设备设置」权限才改（页开着时可能注销 / 降权了）；不改就把框退回此刻的值
    if (AppMode::instance().mode() != AppMode::Mode::Setup || !PermGuard::instance().can(Capability::EditDevice)) {
        showMessage(tr("改曝光要在调机态、有「设备设置」权限"), 2);   // 20261104 ZJH 说原因
        QTimer::singleShot(0, this, [this] { syncExposureRow(); });   // 20261104 ZJH 下一拍退回（别在框自己的信号里改它的值）
        return;                                        // 20261104 ZJH 不写
    }
    QString strMsg;                                    // 20261104 ZJH 结果（没成的点名相机）
    // 20261104 ZJH 评审 M2：位置用到的几台一次交给组合根（合记一步撤销）
    const bool bOk = m_hooks.fnSetExposure(positionCameras(), nUs, &strMsg);
    setChip(m_pShotWhy, strMsg, bOk ? 1 : 3);          // 20261104 ZJH 这一行：成了绿、有没成的红
    showMessage(strMsg, bOk ? 1 : 3);                  // 20261104 ZJH 提示行 / 底栏
    QTimer::singleShot(0, this, [this] { syncExposureRow(); }); // 20261104 ZJH 下一拍按方案重刷（别在框自己的信号里改它的值）
}

// 20261104 ZJH P5-4 评审 M5 见头文件
bool AsmWizardPage::refuseWhileGrabbing() {
    if (m_strGrabbing.isEmpty() && m_vecGrabQueue.isEmpty()) return false;   // 20261104 ZJH 没在拍：放行
    showMessage(tr("正在拍「%1」：拍完再开始").arg(m_strGrabbing), 2);       // 20261104 ZJH 说一句
    return true;                                                             // 20261104 ZJH 拦下
}

// 20261104 ZJH P5-5 ① 卡上换了图像来源：相机直接写；读盘的先选路径（从此刻的路径起）
void AsmWizardPage::onSourcePicked(QString strPosition, QString strSource) {
    // 20261104 ZJH 评审 M2：下一拍再做——此刻还在卡上下拉自己的 activated 里，弹模态框的嵌套事件循环里卡排重建会删掉正在发信号的那张卡
    QTimer::singleShot(0, this, [this, strPosition, strSource] {
        QString strNow;                                                          // 20261104 ZJH 此刻的来源（用不上）
        QString strPath;                                                         // 20261104 ZJH 此刻的路径：选文件框从它起
        const QString strSt = m_pShotCards ? m_pShotCards->stationOf(strPosition) : QString();   // 20261104 ZJH 位置工位
        if (m_hooks.fnPositionSourceOf && !strSt.isEmpty()) m_hooks.fnPositionSourceOf(strSt, &strNow, &strPath);
        applyPositionSource(strPosition, strSource, abi::expandEnv(strPath));
    });
}

// 20261104 ZJH P5-5 ① 卡上点了「选…」：按此刻的来源（图片文件夹 / 单张图片）重选路径
void AsmWizardPage::onSourceBrowse(QString strPosition) {
    QTimer::singleShot(0, this, [this, strPosition] {                        // 20261104 ZJH 评审 M2：下一拍再弹框（同 onSourcePicked）
        QString strSrc;                                                      // 20261104 ZJH 此刻的来源
        QString strPath;                                                     // 20261104 ZJH 此刻的路径
        const QString strSt = m_pShotCards ? m_pShotCards->stationOf(strPosition) : QString();   // 20261104 ZJH 位置工位
        if (!m_hooks.fnPositionSourceOf || strSt.isEmpty() || !m_hooks.fnPositionSourceOf(strSt, &strSrc, &strPath)) return;   // 20261104 ZJH 读不到：不管
        if (strSrc == QLatin1String("camera")) return;                      // 20261104 ZJH 相机来源没有路径可选（按钮本来就藏着）
        applyPositionSource(strPosition, strSrc, abi::expandEnv(strPath));
    });
}

// 20261104 ZJH P5-5 选路径（读盘时）→ 交组合根写 → 说结果、刷卡（见头文件）
void AsmWizardPage::applyPositionSource(QString strPosition, QString strSource, QString strStart) {
    if (!m_hooks.fnSetPositionSource || !m_pShotCards) return;               // 20261104 ZJH 没接上
    const QString strSt = m_pShotCards->stationOf(strPosition);             // 20261104 ZJH 位置工位
    if (strSt.isEmpty()) return;                                             // 20261104 ZJH 卡没了（重建中途）
    // 20261104 ZJH 在拍 / 标定 / 试跑：换来源要重装运行，不在半路换（卡上的下拉此刻也是灰的，这里防程序化调用）
    if (!m_strGrabbing.isEmpty() || !m_vecGrabQueue.isEmpty() || m_eBusy != Busy::None) {
        showMessage(tr("正在拍或标定 / 试跑在跑：做完再换图像来源"), 2);
        return;
    }
    // 20261104 ZJH 评审 L8：先核调机态与改参数权限再弹选路径框（不然选完了才被拒；组合根再核一次）
    if (AppMode::instance().mode() != AppMode::Mode::Setup || !PermGuard::instance().can(Capability::EditParams)) {
        setChip(m_pShotWhy, tr("改图像来源要在调机态、有「改参数」权限"), 3);
        return;
    }
    QString strPath;                                                         // 20261104 ZJH 要写的路径（相机来源空）
    if (strSource != QLatin1String("camera")) {                              // 20261104 ZJH 读盘：先选路径
        const bool bFolder = strSource == QLatin1String("folder");           // 20261104 ZJH 选目录还是选图
        if (m_fnPickImagePath) {                                             // 20261104 ZJH 用例注入
            strPath = m_fnPickImagePath(bFolder, strStart);
        } else if (bFolder) {                                                // 20261104 ZJH 选目录（起始：此刻那张所在目录 / 此刻的目录）
            strPath = QFileDialog::getExistingDirectory(this, tr("选「%1」读的图片文件夹").arg(strPosition), QFileInfo(strStart).isFile() ? QFileInfo(strStart).absolutePath() : strStart);
        } else {                                                             // 20261104 ZJH 选一张图（与新建方案框认同一组扩展名）
            strPath = QFileDialog::getOpenFileName(this, tr("选「%1」读的图片").arg(strPosition), strStart,
                                                   tr("图像文件 (*.png *.bmp *.jpg *.jpeg *.tif *.tiff);;所有文件 (*)"));
        }
        if (strPath.isEmpty()) return;                                       // 20261104 ZJH 取消：什么都不改（下拉已退回方案里那一项）
    }
    QString strMsg;                                                          // 20261104 ZJH 结果 / 原因
    const bool bOk = m_hooks.fnSetPositionSource(strSt, strSource, strPath, &strMsg);   // 20261104 ZJH 组合根：再核调机态与权限、写方案、记一步撤销、欠重装
    if (!bOk) {                                                              // 20261104 ZJH 没成：说原因（下拉已退回）
        setChip(m_pShotWhy, strMsg.isEmpty() ? tr("「%1」的图像来源没改成").arg(strPosition) : strMsg, 3);
        return;
    }
    // 20261104 ZJH 成了：这一行说读的是什么，卡按方案刷（下拉、「选…」、小图）
    const QString strText = strSource == QLatin1String("camera") ? tr("「%1」改回从相机取图").arg(strPosition)
                            : strSource == QLatin1String("folder") ? tr("「%1」读图片文件夹 %2：点「拍」换下一张").arg(strPosition, QDir::toNativeSeparators(strPath))
                                                                   : tr("「%1」读单张图片 %2").arg(strPosition, QDir::toNativeSeparators(strPath));
    setChip(m_pShotWhy, strText, 1);
    syncShotCards();                                                         // 20261104 ZJH 下拉对到新来源
    refreshAllThumbs();                                                      // 20261104 ZJH 小图换成新来源的那张
}

// 20261104 ZJH P5-4 排队拍（见头文件）：忙着不拍，说一句
void AsmWizardPage::startGrabs(const QStringList& lstPositions) {
    if (!m_hooks.fnGrabPosition || lstPositions.isEmpty()) return;   // 20261104 ZJH 没接上 / 没有位置
    if (!m_strGrabbing.isEmpty() || m_eBusy != Busy::None) {         // 20261104 ZJH 在拍 / 标定 / 试跑：不插队
        showMessage(tr("正在拍或标定 / 试跑在跑：做完再拍"), 2);     // 20261104 ZJH 说一句
        return;                                                      // 20261104 ZJH 不排
    }
    m_vecGrabQueue.clear();           // 20261107 ZJH S2 按组排：点到的位置换成它所在的整组（卡上「拍」、全部一起拍、停线并拍同一条路）
    const QVector<QStringList> vecGroups = shotGroups();   // 20261107 ZJH 此刻的一拍组
    for (const QString& strPos : lstPositions) {   // 20261107 ZJH 点到的位置逐个
        QStringList lstGroup{strPos};              // 20261107 ZJH 它所在的组（不在任何组里：自己一组）
        for (const QStringList& g : vecGroups) {   // 20261107 ZJH 在组里找它
            if (g.contains(strPos)) lstGroup = g;  // 20261107 ZJH 找到了：整组
        }
        if (!m_vecGrabQueue.contains(lstGroup)) m_vecGrabQueue << lstGroup;   // 20261107 ZJH 同一组只排一次
    }
    m_lstGrabFails.clear();           // 20261104 ZJH 这一轮的账清零
    m_nGrabOk = 0;                    // 20261104 ZJH 拍到的个数清零
    m_nGrabShots = 0;                 // 20261107 ZJH S2 拍了几次清零
    m_strGrabLastMsg.clear();         // 20261104 ZJH 最后一句清掉
    grabNext();                       // 20261104 ZJH 拍第一个
}

// 20261104 ZJH P5-4 拍下一个；钩子当场拒的记下原因接着下一个；队列空了收尾
void AsmWizardPage::grabNext() {
    // 20261104 ZJH 评审 M5：标定 / 试跑 / 调优 / 示教开始了（别处点的）——剩下的不拍（产线在跑时拍到的会是走位途中的图）
    if (m_eBusy != Busy::None && !m_vecGrabQueue.isEmpty()) {
        int nLeft = 0;                                                // 20261107 ZJH S2 剩下几个位置（不是几组）
        for (const QStringList& lstGroup : m_vecGrabQueue) nLeft += static_cast<int>(lstGroup.size());
        m_lstGrabFails << tr("标定 / 试跑开始了：剩下 %1 个没拍").arg(nLeft);   // 20261104 ZJH 记一句
        m_vecGrabQueue.clear();                                       // 20261104 ZJH 不拍了
    }
    while (!m_vecGrabQueue.isEmpty()) {                               // 20261104 ZJH 逐组拍（当场拒的接着下一组）
        const QStringList lstGroup = m_vecGrabQueue.takeFirst();      // 20261107 ZJH S2 下一组（同一拍的位置名）
        QStringList lstPos;                                           // 20261107 ZJH 这一组里还在表里的位置
        QStringList lstSt;                                            // 20261107 ZJH 它们的位置工位（同序）
        for (const QString& strPos : lstGroup) {                      // 20261107 ZJH 逐个按方案里那份找位置工位
            const assembly::AsmPosition* p = m_defApplied.positionNamed(strPos);   // 20261104 ZJH 按方案里那份找
            if (!p) continue;                                         // 20261104 ZJH 位置没了（改过表）：跳过
            lstPos << strPos;                                         // 20261107 ZJH 记下位置名（提示与记账用）
            lstSt << positionStationOf(*p);                           // 20261107 ZJH 记下它的位置工位（交组合根）
        }
        if (lstSt.isEmpty()) continue;                                // 20261107 ZJH 整组都没了：下一组
        // 20261104 ZJH 评审 M4：宿主的拍照闸（就地模板正画着笔的那一条）；20261107 ZJH S2 组里每个都过——有一个过不了整组不拍、说是哪个
        QString strGate;                                              // 20261107 ZJH 拦下的原因（闸自己点名工位）
        for (const QString& strSt : lstSt) {                          // 20261107 ZJH 组里逐个过闸
            if (m_fnGrabGate) strGate = m_fnGrabGate(strSt);          // 20261104 ZJH 不能拍的原因
            if (!strGate.isEmpty()) break;                            // 20261107 ZJH 一个过不了就够了
        }
        if (!strGate.isEmpty()) {                                     // 20261104 ZJH 拦下：记原因，接着下一组
            // 20261107 ZJH 组里几个：说整组都没拍、闸的原因点名是哪个；只一个照原样说闸的原因
            m_lstGrabFails << (lstPos.size() > 1 ? tr("同一拍的「%1」都没拍：%2").arg(lstPos.join(tr("、")), strGate) : strGate);
            continue;                                                 // 20261107 ZJH 下一组
        }
        const QString strKey = lstPos.join(tr("、"));                 // 20261107 ZJH S2 这一组的键（也是提示里的叫法）
        m_strGrabbing = strKey;                                       // 20261104 ZJH 在拍它
        m_nGrabbingCount = static_cast<int>(lstPos.size());           // 20261107 ZJH S2 这一组几个位置（拍到了按它记账）
        syncCardsBusy();                                              // 20261104 ZJH 「拍」「训练」灰
        setChip(m_pShotWhy, tr("正在拍「%1」…").arg(strKey), 0);      // 20261104 ZJH 这一行说一句
        QString strErr;                                               // 20261104 ZJH 当场拒的原因
        const QPointer<AsmWizardPage> pSelf(this);                    // 20261104 ZJH 回调晚于本次调用：页可能已经没了
        // 20261107 ZJH S2 一组交组合根一次：只取一次图、钉给组里每个位置工位、一步撤销
        if (m_hooks.fnGrabPosition(lstSt, [pSelf, strKey](bool bOk, const QString& strMsg) {
                if (pSelf) pSelf->onGrabDone(strKey, bOk, strMsg);    // 20261104 ZJH 拍回来了
            }, &strErr)) {
            return;                                                   // 20261104 ZJH 开始了：等它回来（回来时接着拍下一组）
        }
        if (m_strGrabbing == strKey) m_strGrabbing.clear();           // 20261104 ZJH 当场拒了：不在拍了
        m_lstGrabFails << strErr;                                     // 20261104 ZJH 记原因，接着下一组
    }
    if (!m_strGrabbing.isEmpty()) return;                             // 20261104 ZJH 防御：还有一张在拍（回调同步回来时外层不再收一次尾）
    // 20261104 ZJH 队列空了：收尾——卡换图、步骤条跟上、说结果
    syncCardsBusy();                                                  // 20261104 ZJH 「拍」「训练」亮回来
    refreshAllThumbs();                                               // 20261104 ZJH 三排卡换图
    computeFacts(false);                                              // 20261104 ZJH ① 拍到没有
    syncStrip();                                                      // 20261104 ZJH 步骤条跟上
    if (m_nGrabOk == 0 && m_lstGrabFails.isEmpty()) return;           // 20261104 ZJH 一个都没拍（位置都没了）：不说
    const bool bHadFails = !m_lstGrabFails.isEmpty();                 // 20261104 ZJH 有没拍到的
    m_lstGrabFails.removeAll(QString());                              // 20261104 ZJH 评审 L9：空原因不拼进去（不留空的「；」段）
    if (bHadFails && m_lstGrabFails.isEmpty()) m_lstGrabFails << tr("没拍到（没说原因）");   // 20261104 ZJH 有没拍到的、原因全空：至少说一句
    QString strText;                                                  // 20261104 ZJH 结果那句
    int nLevel = 1;                                                   // 20261104 ZJH 全拍到：绿
    if (m_lstGrabFails.isEmpty()) {                                   // 20261104 ZJH 全拍到
        // 20261107 ZJH S2：只拍了一次（一组）原样说那一句；每组一个位置照旧说几个位置；有同一拍的说几次、几个位置
        if (m_nGrabShots == 1) strText = m_strGrabLastMsg;
        else if (m_nGrabShots == m_nGrabOk) strText = tr("拍了 %1 个位置，各自钉成了调机图").arg(m_nGrabOk);
        else strText = tr("拍了 %1 次、%2 个位置（同一拍的几个位置共用一张图），各自钉成了调机图").arg(m_nGrabShots).arg(m_nGrabOk);
        // 20261107 ZJH S2 产线在跑：拍的是各组第一个位置的产线最近一帧（不是现拍）——几次合起来说时也点明
        const bool bLine = m_hooks.fnStatus && m_model.created() && m_hooks.fnStatus(m_model.createdName()).bLineRunning;
        if (m_nGrabShots > 1 && bLine) strText += tr("；产线在跑：用的是各组第一个位置的产线最近一帧");
    } else {                                                          // 20261104 ZJH 有没拍到的：点名原因
        strText = (m_nGrabOk > 0 ? tr("拍到 %1 个；").arg(m_nGrabOk) : QString()) + m_lstGrabFails.join(tr("；"));
        nLevel = m_nGrabOk > 0 ? 2 : 3;                               // 20261104 ZJH 拍到一部分黄、全没拍到红
    }
    setChip(m_pShotWhy, strText, nLevel);                             // 20261104 ZJH 这一行
    showMessage(strText, nLevel);                                     // 20261104 ZJH 提示行 / 底栏
}

// 20261104 ZJH P5-4 一张拍回来了：记账、换图、接着下一个
void AsmWizardPage::onGrabDone(const QString& strGroupKey, bool bOk, const QString& strMsg) {
    if (strGroupKey != m_strGrabbing) return;   // 20261104 ZJH 不是在等的那张（防御）
    m_strGrabbing.clear();                      // 20261104 ZJH 不在拍了
    if (bOk) {                                  // 20261104 ZJH 拍到了
        m_nGrabOk += m_nGrabbingCount;          // 20261107 ZJH S2 记这一组的位置数
        ++m_nGrabShots;                         // 20261107 ZJH S2 拍了一次
        m_strGrabLastMsg = strMsg;              // 20261104 ZJH 只拍一次时原样说
    } else {                                    // 20261104 ZJH 没拍到
        m_lstGrabFails << strMsg;               // 20261104 ZJH 记原因
    }
    refreshAllThumbs();                         // 20261104 ZJH 先换上这一张
    grabNext();                                 // 20261104 ZJH 接着下一个 / 收尾
}

// 20261104 ZJH P5-4 宿主叫（见头文件）
void AsmWizardPage::refreshCardImages() {
    syncShotCards();        // 20261104 ZJH P5-5 ① 的卡来源下拉跟方案（撤销 / 重做换回了来源）
    refreshAllThumbs();     // 20261104 ZJH 三排卡换图
    if (!m_model.created()) return;   // 20261104 ZJH 没对着工位：步骤条不用算（到此为止）
    computeFacts(false);    // 20261104 ZJH ① 拍到没有（轻的）
    syncStrip();            // 20261104 ZJH 步骤条跟上
}

// 20261104 ZJH P5-4 三排卡都换图
void AsmWizardPage::refreshAllThumbs() {
    for (AsmMarkCards* pCards : {m_pShotCards, m_pCalibCards, m_pMarkCards}) {   // 20261104 ZJH 三排
        if (pCards) pCards->refreshThumbs();   // 20261104 ZJH 重取小图（① 的卡拍没拍到跟着变）
    }
}

// 20261104 ZJH P5-4 用例口子：点「全部位置一起拍」
bool AsmWizardPage::pressGrabAll() {
    if (!m_pGrabAll || m_pGrabAll->isHidden() || !m_pGrabAll->isEnabled()) return false;   // 20261104 ZJH 藏着 / 灰着
    m_pGrabAll->click();   // 20261104 ZJH 与用户点同一条路
    return true;           // 20261104 ZJH 点到了
}

// 20261104 ZJH P5-4 用例口子：① 拍照那一行的说明
QString AsmWizardPage::shotNote() const { return m_pShotWhy ? m_pShotWhy->chipText() : QString(); }

// 20261104 ZJH P5-2 宿主说下面开着哪一条（见头文件）
void AsmWizardPage::setTemplateOpen(const QString& strStation, const QString& strNode) {
    m_strTplOpenStation = strStation;   // 20261104 ZJH 记下（卡片重建后靠它重新框）
    m_strTplOpenNode = strNode;         // 20261104 ZJH 同上
    syncCardsOpen();                    // 20261104 ZJH 两排卡跟上
    if (strStation.isEmpty()) return;   // 20261104 ZJH 收了：不用滚
    scrollOpenCardIntoView();           // 20261110 ZJH 开着的那排卡（与它下面的链条）滚进视口
}

// 20261104 ZJH 评审 6：六步页缩到三行时这一页在滚动区里——下一拍（布局落定）把开着的那排卡滚进视口。
// 20261110 ZJH 真软件走查：卡片下面的 Mark 工具链条被滚在视口外（要自己往下滚才看得见、每加一个工具又滚回顶）——
// 链条露着就滚到链条（卡的按钮行紧挨在它上面，一起进视口），没有链条照旧滚到卡
void AsmWizardPage::scrollOpenCardIntoView() {
    QTimer::singleShot(0, this, [this] {
        const struct {
            AsmMarkCards* pCards;    // 20261110 ZJH 一排卡
            AsmMarkChainBar* pBar;   // 20261110 ZJH 它下面的链条
        } arr[] = {{m_pCalibCards, m_pChainCalib}, {m_pMarkCards, m_pChainMark}};
        for (const auto& it : arr) {                                                  // 20261104 ZJH 两排里开着的那排
            if (!it.pCards || it.pCards->openPosition().isEmpty() || !it.pCards->isVisible()) continue;
            QWidget* pTarget = it.pBar && it.pBar->isVisible() ? static_cast<QWidget*>(it.pBar) : static_cast<QWidget*>(it.pCards);   // 20261110 ZJH 滚到谁
            for (QWidget* w = it.pCards->parentWidget(); w; w = w->parentWidget()) {  // 20261104 ZJH 往上找它所在的滚动区
                if (auto* pScroll = qobject_cast<QScrollArea*>(w)) {
                    if (pScroll->widget()) pScroll->widget()->layout()->activate();   // 20261110 ZJH 链条刚露出来 / 刚多一行：先让布局落定，位置才是对的
                    pScroll->ensureWidgetVisible(pTarget, 0, 4);                      // 20261104 ZJH 滚到它
                    break;
                }
            }
        }
    });
}

// 20261104 ZJH P5-2 两排卡里对得上「位置工位 + Mark 节点」的那张框出来（一个对象位置同时是标定来源时两排都框）
void AsmWizardPage::syncCardsOpen() {
    QString strPos;   // 20261104 ZJH 开着的那条是哪个位置（空 = 没开）
    if (!m_strTplOpenStation.isEmpty()) {
        for (const assembly::AsmPosition& p : m_defApplied.vecPositions) {   // 20261104 ZJH 按方案里那份找
            // 20261109 ZJH 对位 Mark 工具链：模板页开着的可能是链上别的工具（同一个位置工位）——按位置工位认
            if (positionStationOf(p) != m_strTplOpenStation) continue;   // 20261109 ZJH 不是这个位置工位
            // 20261109 ZJH 评审次要 8：同一个位置工位里还有卡槽的模板条目——只认 Mark、链上的工具与取数
            vision::Flow flow;
            const bool bChain = m_hooks.fnFlowOf && m_hooks.fnFlowOf(m_strTplOpenStation, &flow)
                                && (assembly::asmMarkChainTools(flow, p.strMarkNode).contains(m_strTplOpenNode)
                                    || (m_strTplOpenNode == assembly::kMarkPickNode && assembly::asmMarkReadNode(flow, p.strMarkNode) == assembly::kMarkPickNode)
                                    // 20261109 ZJH 开着的那个工具刚被撤销 / 删掉（流程里已经没有它）：仍是这张卡（refreshMarkChain 会把模板页退回 Mark）
                                    || !flow.node(m_strTplOpenNode));
            if (p.strMarkNode == m_strTplOpenNode || bChain) strPos = p.strName;   // 20261104 ZJH 对上了
        }
    }
    for (AsmMarkCards* pCards : {m_pCalibCards, m_pMarkCards}) {   // 20261104 ZJH 两排
        if (pCards) pCards->setOpen(pCards->positions().contains(strPos) ? strPos : QString());   // 20261104 ZJH 这一排没有它 = 谁都不框
    }
    syncChainBars();   // 20261109 ZJH 两条 Mark 工具链条跟着开着的卡
}

// 20261109 ZJH 对位 Mark 工具链：宿主叫（见头文件）——卡上的一句话与两条链条跟上
void AsmWizardPage::refreshMarkChain() {
    refreshTrainedCache(m_defApplied);   // 20261109 ZJH 链上多了 / 少了二次匹配：训没训重问
    // 20261109 ZJH 模板页开着的那个工具没了（撤销 / 删掉）：退回这个位置的 Mark（不然模板页对着一个不存在的条目、链条上没有芯片按下）
    vision::Flow flow;
    if (!m_strTplOpenStation.isEmpty() && m_hooks.fnFlowOf && m_hooks.fnFlowOf(m_strTplOpenStation, &flow) && !flow.node(m_strTplOpenNode)) {
        for (const assembly::AsmPosition& p : m_defApplied.vecPositions) {
            if (positionStationOf(p) != m_strTplOpenStation) continue;
            const QString strSt = m_strTplOpenStation;   // 20261109 ZJH 先拷：宿主在槽里会改它
            const QString strMark = p.strMarkNode;
            emit templateRequested(strSt, strMark);
            break;
        }
    }
    syncMarkCards();    // 20261109 ZJH ③ 的卡（里面会摆链条）
    syncCalibCards();   // 20261109 ZJH ② 的卡
    scrollOpenCardIntoView();   // 20261110 ZJH 走查：卡重摆后滚动区回了顶——链条滚回视口
}

// 20261109 ZJH 这排卡开着的那张对应的位置（见头文件）
const assembly::AsmPosition* AsmWizardPage::openChainPosition(AsmMarkCards* pCards) const {
    if (!pCards || !m_model.created()) return nullptr;   // 20261109 ZJH 没对着工位：位置工位还不存在
    const QString strPos = pCards->openPosition();       // 20261109 ZJH 开着的那张（卡的身份 = 位置名）
    if (strPos.isEmpty()) return nullptr;
    for (const assembly::AsmPosition& p : m_defApplied.vecPositions) {   // 20261109 ZJH 按方案里那份找（位置工位名是真的）
        if (p.strName == strPos) return &p;
    }
    return nullptr;
}

// 20261109 ZJH 一条链的内容（见头文件）
bool AsmWizardPage::chainViewOf(const assembly::AsmPosition& p, bool bCalib, AsmChainView* pOut) const {
    vision::Flow flow;                                                   // 20261109 ZJH 位置工位此刻的流程（方案那份）
    const QString strSt = positionStationOf(p);                          // 20261109 ZJH 位置工位
    if (!m_hooks.fnFlowOf || !m_hooks.fnFlowOf(strSt, &flow) || !flow.node(p.strMarkNode)) return false;   // 20261109 ZJH 读不到 / 没有 Mark：不露
    AsmChainView v;                                                      // 20261109 ZJH 交回
    v.strPosition = p.strName;
    v.strStation = strSt;
    v.strMark = p.strMarkNode;
    for (const QString& strName : assembly::asmMarkChainTools(flow, p.strMarkNode)) {   // 20261109 ZJH 链上的工具（Mark 打头）
        const vision::FlowNode* pNode = flow.node(strName);
        v.vecTools.push_back(AsmChainTool{strName, pNode ? pNode->strType : QString()});
        if (pNode && pNode->strType == QLatin1String("GeoCalc")) {      // 20261109 ZJH 几何运算：元素与算法
            v.mapGeo.insert(strName, {pNode->params.value(QStringLiteral("nodeA")).toString(), pNode->params.value(QStringLiteral("nodeB")).toString(),
                                      pNode->params.value(QStringLiteral("measure")).toString()});
        }
    }
    v.bPick = assembly::asmMarkReadNode(flow, p.strMarkNode) == assembly::kMarkPickNode;   // 20261109 ZJH 有链
    if (v.bPick) v.psPick = flow.node(assembly::kMarkPickNode)->params;
    v.strSelected = m_strTplOpenStation == strSt ? m_strTplOpenNode : QString();         // 20261109 ZJH 模板页此刻对着的
    v.bCanAdd = m_hooks.fnChainAdd && m_hooks.fnChainRemove && m_hooks.fnChainSetPick && m_hooks.fnChainSetGeo;   // 20261109 ZJH 钩子都接上才能改
    if (bCalib && !assembly::asmLocatorCalibOk(p.strLocator)) {          // 20261109 ZJH 标定点的链头要是匹配（用户 11-09 拍板「标定点也做」）
        v.bCanAdd = false;
        v.strCantAdd = tr("标定来源的链头要是形状 / 灰度 / 形变匹配：标定走位时件在图里挪几毫米，后面的工具靠匹配的基准跟着走");
    }
    *pOut = v;
    return true;
}

// 20261109 ZJH 两条链条按开着的卡摆（见头文件）
void AsmWizardPage::syncChainBars() {
    const struct {
        AsmMarkChainBar* pBar;   // 20261109 ZJH 链条
        AsmMarkCards* pCards;    // 20261109 ZJH 它上面那排卡
        bool bCalib;             // 20261109 ZJH ② 标定页
    } arr[] = {{m_pChainMark, m_pMarkCards, false}, {m_pChainCalib, m_pCalibCards, true}};
    for (const auto& it : arr) {
        if (!it.pBar) continue;                                          // 20261109 ZJH 构造期还没建好
        const assembly::AsmPosition* p = openChainPosition(it.pCards);   // 20261109 ZJH 开着的那张
        AsmChainView v;                                                  // 20261109 ZJH 它的链
        const bool bShow = p && chainViewOf(*p, it.bCalib, &v);
        it.pBar->setVisible(bShow);                                      // 20261109 ZJH 没开卡 / 读不到流程：藏
        if (bShow) it.pBar->setView(v);
    }
}

// 20261109 ZJH 链条发来的请求交钩子写（见头文件）。写成后编辑器发 markChainChangedFor，宿主叫 refreshMarkChain 刷回来；写不成提示行说原因、按方案刷回
void AsmWizardPage::wireChainBar(AsmMarkChainBar* pBar, AsmMarkCards* pCards) {
    // 20261109 ZJH 点芯片：模板页调它（就地模板开到这个位置工位的这个节点）
    connect(pBar, &AsmMarkChainBar::toolSelected, this, [this, pCards](const QString& strNode) {
        const assembly::AsmPosition* p = openChainPosition(pCards);
        if (p) emit templateRequested(positionStationOf(*p), strNode);
    });
    // 20261109 ZJH 加工具：接在链尾，模板页开到新工具上（拖框、改参数）
    connect(pBar, &AsmMarkChainBar::addRequested, this, [this, pCards](const QString& strKey) {
        const assembly::AsmPosition* p = openChainPosition(pCards);
        if (!p || !m_hooks.fnChainAdd) return;
        const QString strSt = positionStationOf(*p);   // 20261109 ZJH 先拷：钩子里宿主会刷方案、换掉 m_defApplied
        const QString strMark = p->strMarkNode;
        QString strNew, strErr;
        if (!m_hooks.fnChainAdd(strSt, strMark, strKey, &strNew, &strErr)) {
            showMessage(tr("没加上：%1").arg(strErr), 2);
            syncChainBars();
            return;
        }
        showMessage(tr("加了「%1」：在下面的图上拖框、改参数；在「Mark 取数」里选它，对位才用它的点 / 角度").arg(strNew), 0);
        emit templateRequested(strSt, strNew);
    });
    // 20261109 ZJH 删工具：模板页开着的正是它就回到 Mark
    connect(pBar, &AsmMarkChainBar::removeRequested, this, [this, pCards](const QString& strNode) {
        const assembly::AsmPosition* p = openChainPosition(pCards);
        if (!p || !m_hooks.fnChainRemove) return;
        const QString strSt = positionStationOf(*p);
        const QString strMark = p->strMarkNode;
        const bool bWasOpen = m_strTplOpenStation == strSt && m_strTplOpenNode == strNode;   // 20261109 ZJH 模板页正开着它
        QString strErr;
        if (!m_hooks.fnChainRemove(strSt, strMark, strNode, &strErr)) {
            showMessage(tr("没删掉：%1").arg(strErr), 2);
            syncChainBars();
            return;
        }
        showMessage(tr("删了「%1」（可撤销）").arg(strNode), 0);
        if (bWasOpen) emit templateRequested(strSt, strMark);
    });
    // 20261109 ZJH 改取数：成了模板页开到「Mark 取数」——图上画最终的 Mark、提示行说位置与角度（当场看到改对没有）
    connect(pBar, &AsmMarkChainBar::pickChanged, this, [this, pCards](const abi::ParamSet& psRefs) {
        const assembly::AsmPosition* p = openChainPosition(pCards);
        if (!p || !m_hooks.fnChainSetPick) return;
        const QString strSt = positionStationOf(*p);
        const QString strMark = p->strMarkNode;
        QString strErr;
        if (!m_hooks.fnChainSetPick(strSt, strMark, psRefs, &strErr)) {
            showMessage(tr("Mark 取数没改成：%1").arg(strErr), 2);
            syncChainBars();
            return;
        }
        emit templateRequested(strSt, assembly::kMarkPickNode);
    });
    // 20261109 ZJH 改几何运算：模板页留在它上面（重算出新的交点 / 中点）
    connect(pBar, &AsmMarkChainBar::geoChanged, this, [this, pCards](const QString& strNode, const QString& strA, const QString& strB, const QString& strMeasure) {
        const assembly::AsmPosition* p = openChainPosition(pCards);
        if (!p || !m_hooks.fnChainSetGeo) return;
        const QString strSt = positionStationOf(*p);
        const QString strMark = p->strMarkNode;
        QString strErr;
        if (!m_hooks.fnChainSetGeo(strSt, strMark, strNode, strA, strB, strMeasure, &strErr)) {
            showMessage(tr("「%1」没改成：%2").arg(strNode, strErr), 2);
            syncChainBars();
            return;
        }
        emit templateRequested(strSt, strNode);
    });
}

// 20261104 ZJH P5-2 卡片点了「训练」（见头文件）
void AsmWizardPage::requestTemplateFor(const QString& strPosition) {
    for (const assembly::AsmPosition& p : m_defApplied.vecPositions) {   // 20261104 ZJH 按方案里那份找（位置工位名是真的）
        if (p.strName != strPosition) continue;                          // 20261104 ZJH 不是它
        // 20261104 ZJH 评审 1：先拷出来再发——宿主在槽里会重摆、读回方案（m_defApplied 换掉），传引用会悬空
        const QString strSt = positionStationOf(p);   // 20261104 ZJH 位置工位
        const QString strNode = p.strMarkNode;        // 20261104 ZJH Mark 节点
        emit templateRequested(strSt, strNode);       // 20261104 ZJH 请宿主在下面就地开这一条
        return;                                       // 20261104 ZJH 发过了
    }
}

// ============================================================================
// 改动与应用
// ============================================================================

void AsmWizardPage::onDraftChanged() {
    syncStep1Problem();   // 20261011 ZJH 原因行跟上
    syncAlignRow();       // 20261107 ZJH S1 表里逐行手改了用途 / 点号：方式跟着认（认不出写「自定义」；只摆下拉与数框，不重摆表）
    computeFacts(false);  // 20261103 ZJH P5 触发 / 运动输出这类轻的事实跟草稿（步骤条 ⑤ 跟着变）
    syncStrip();          // 20261103 ZJH 步骤条、主干卡跟上
    if (!m_model.created()) return;   // 20261011 ZJH 没对着工位：只是草稿
    m_bApplyPending = true;           // 20261011 ZJH 对着工位：停手 0.8 s 写进方案
    m_pDebounce->start();             // 20261031 ZJH 停手定时器重新计时
}

// 20261031 ZJH 停手定时器到点：合法且与方案不同才经钩子写进方案，生效后读回重摆
void AsmWizardPage::applyDraft() {
    if (!m_model.created() || !m_bApplyPending) return;  // 20261031 ZJH 没对着工位或没有待生效的改动
    m_strApplyWhy.clear();   // 20261104 ZJH 这一次没生效的原因（下面各条拒绝路径填）
    QString strWhy;   // 20261011 ZJH 不合法：说原因、等接着改（中间态必然不合法：加了一行目标、它的对象还没配上）
    if (!m_model.draftValid(&strWhy)) {                  // 20261031 ZJH 草稿还不合法
        m_strApplyWhy = strWhy;                          // 20261104 ZJH 记下原因
        showMessage(tr("还没生效：%1").arg(strWhy), 3);       // 20261031 ZJH 错误级说原因
        return;       // 20261031 ZJH 不生效，等接着改
    }
    // 20261011 ZJH Q2e 评审 B-I2：与方案里那份一样（勾掉又勾回、轴向点两下、通道重选同一个）就没有要生效的改动——
    // 不调钩子（整份重装会让产线停一下、界面整个重铺）
    assembly::AssemblyDef cur;   // 20261011 ZJH 方案里现行那份
    const bool bHaveCur = m_hooks.fnDefOf && m_hooks.fnDefOf(m_model.createdName(), &cur);   // 20261012 ZJH 读到了没有
    if (bHaveCur && assembly::sameAssemblySettings(cur, m_model.def())) {                    // 20261031 ZJH 与方案里那份设置一样
        m_bApplyPending = false;  // 20261031 ZJH 没有要生效的改动
        showMessage(tr("与方案里的一样：没有要生效的改动"), 0);  // 20261031 ZJH 普通级说明
        return;                   // 20261031 ZJH 不调钩子
    }
    if (!m_hooks.fnApplyDef) {    // 20261031 ZJH 改设置的钩子没接上
        m_strApplyWhy = tr("没接上：改装配工位设置");   // 20261104 ZJH 记下原因
        showMessage(tr("没接上：改装配工位设置"), 3);  // 20261031 ZJH 错误级
        return;       // 20261031 ZJH 不生效
    }
    QString strErr;   // 20261011 ZJH 拒绝原因 / 附带告警
    // 20261025 ZJH P2-b5a：改前（评审：别的装配工位在忙时钩子必拒、0.8 s 后重试——这时不取改前，省两次整方案序列化、也不顺手核栈）
    const bool bBusyNow = m_hooks.fnBusy && m_hooks.fnBusy();
    const QByteArray baUndo = (m_fnUndoBegin && !bBusyNow) ? m_fnUndoBegin() : QByteArray();   // 20261031 ZJH 不忙才取改前，作撤销步的底
    const bool bApplied = m_hooks.fnApplyDef(m_model.createdName(), m_model.def(), &strErr);   // 20261025 ZJH 改设置（全量重装）
    if (m_fnUndoEnd) m_fnUndoEnd(tr("改装配工位「%1」的设置").arg(m_model.createdName()), baUndo);   // 20261025 ZJH 一步（被拒没写：不压）
    if (!bApplied) {  // 20261031 ZJH 钩子拒了
        // 20261011 ZJH 动作进行中被拒：改动留着，跑完自己生效（同拍照位置表 Q1 M10）
        if (m_hooks.fnBusy && m_hooks.fnBusy()) {  // 20261031 ZJH 是因为装配工位有动作在跑
            showMessage(tr("动作进行中：改动留着，跑完自己生效"), 2);  // 20261031 ZJH 警告级说明
            m_pDebounce->start();                     // 20261031 ZJH 停手定时器再起，稍后重试
            return;  // 20261031 ZJH 改动留着
        }
        m_strApplyWhy = strErr;                           // 20261104 ZJH 记下原因
        showMessage(tr("没生效：%1").arg(strErr), 3);     // 20261031 ZJH 别的原因：错误级
        return;      // 20261031 ZJH 改动留在草稿里
    }
    // 20261012 ZJH Q4 评审 B-12：运控平台（构型、UVW 参数、θXY 轴向、逻辑轴向）改了——已做的标定是按原来的平台走位标的，提示回第 3 步重标
    const assembly::AssemblyDef next = m_model.def();   // 20261012 ZJH 生效的这份
    // 20261031 ZJH 平台构型、UVW 参数或任一轴向改了
    const bool bPlatformChanged = bHaveCur && (!assembly::sameStage(cur.stage, next.stage) || cur.platform.sign.nX != next.platform.sign.nX
                                               || cur.platform.sign.nY != next.platform.sign.nY || cur.platform.sign.nD != next.platform.sign.nD);
    m_bApplyPending = false;  // 20261031 ZJH 已生效
    reloadFromSolution();   // 20261011 ZJH 读回（新位置的位置工位名）
    if (!m_model.created()) {        // 20261031 ZJH 读回发现工位没了：已复位
        syncAll();                   // 20261103 ZJH 整页按空白刷
        return;
    }
    m_bUntrainedDirty = true;        // 20261103 ZJH P5 位置可能变了：标定来源的 Mark 重问
    computeFacts(true);              // 20261103 ZJH P5 六步事实整份重算（标定可能作废、位置工位换了）
    syncAll();                       // 20261031 ZJH 整页控件按新的那份刷
    QString strMsg = strErr.isEmpty() ? tr("已生效") : tr("已生效；%1").arg(strErr);   // 20261012 ZJH 提示行
    if (bPlatformChanged) strMsg += tr("；运控平台改了：已做的标定是按原来的平台标的，在「② 标定」重标");      // 20261031 ZJH 平台改了要提示重标
    showMessage(strMsg, (strErr.isEmpty() && !bPlatformChanged) ? 1 : 2);       // 20261031 ZJH 干净生效报成功，带警告或平台改了报警告
}

// ============================================================================
// 20261107 ZJH ⑤「新建 PLC 通道…」（用户 11-07 试用截图「这里改不了」：方案里一条通道都没有，触发来源 / 运动输出只剩手动、仿真能选）
// ============================================================================

// 20261107 ZJH 选项目录末尾加一项「新建 PLC 通道…」（键带「+」不撞来源键；没接上钩子灰着、悬停说原因）
QVector<assembly::AsmChoice> AsmWizardPage::withNewPlcChoice(QVector<assembly::AsmChoice> vec) const {
    const bool bCan = static_cast<bool>(m_hooks.fnCreatePlcChannel);   // 20261107 ZJH 组合根接上了才能建
    vec << assembly::AsmChoice{QLatin1String(kNewPlcChoice), tr("新建 PLC 通道…"), bCan, tr("没接上：新建 PLC 通道")};   // 20261107 ZJH 末项
    return vec;   // 20261107 ZJH 交回带末项的目录
}

// 20261107 ZJH 两个下拉下面的说明行：方案里缺 PLC 通道 / 文本通道 / IO 设备的各说一句（PLC 那句带按钮），都不缺整行藏
void AsmWizardPage::syncChannelNote() {
    if (!m_pChanNote) return;                                   // 20261107 ZJH 还没建好
    const bool bNoPlc = m_model.channels().isEmpty();           // 20261107 ZJH 没有字读写通道：PLC / 周期交换选不了
    const bool bNoText = m_model.textChannels().isEmpty();      // 20261107 ZJH 没有文本通道：机器人请求、机械手选不了
    const bool bNoIo = m_model.ioDevices().isEmpty();           // 20261107 ZJH 没有 IO 设备：数字 I/O 选不了
    // 20261107 ZJH 悬停看全文：文本通道 / IO 设备两句取选项目录里的原因（去哪配，与下拉灰项的悬停同一句）
    for (const assembly::AsmChoice& c : m_model.triggerChoices()) {
        if (c.strId == QStringLiteral("robot")) m_pNoTextLbl->setToolTip(c.strWhyNot);   // 20261107 ZJH 文本通道去 comm 段配
        if (c.strId == QStringLiteral("io")) m_pNoIoLbl->setToolTip(c.strWhyNot);        // 20261107 ZJH IO 设备去 io 段配
    }
    m_pNewPlcBtn->setEnabled(static_cast<bool>(m_hooks.fnCreatePlcChannel));   // 20261107 ZJH 没接上灰着
    m_pNoPlcRow->setVisible(bNoPlc);                            // 20261107 ZJH 有通道了这一句藏起
    // 20261107 ZJH 主控裁定：文本通道 / IO 设备两句只在 PLC 那句也露着时（新工位什么都没配）跟着说——多数对位工位不接机械手 / IO，
    // 配好 PLC 通道之后它们常驻就是噪声；原因照旧在下拉灰项的悬停里
    m_pNoTextLbl->setVisible(bNoPlc && bNoText);                // 20261107 ZJH 有文本通道了、或已配 PLC：藏起
    m_pNoIoLbl->setVisible(bNoPlc && bNoIo);                    // 20261107 ZJH 有 IO 设备了、或已配 PLC：藏起
    m_pChanNote->setVisible(bNoPlc);                            // 20261107 ZJH 有 PLC 通道：整行藏（不留空行）
}

// 20261107 ZJH 开框建通道（下拉末项 / 说明行按钮都走这里，推到下一拍才进来）：建成把点的那个下拉切到 PLC、通道选新的，两件一步撤销
void AsmWizardPage::onNewPlcChannel(bool bMotion) {
    if (m_bNewPlcBusy) return;   // 20261107 ZJH 框已开着（连点两下）：不叠第二个
    if (!m_model.created()) {    // 20261107 ZJH 没对着工位：建了也没处切
        showMessage(tr("先在左栏选一个对位工位"), 3);
        return;
    }
    if (!m_hooks.fnCreatePlcChannel) {   // 20261107 ZJH 组合根没接上
        showMessage(tr("没接上：新建 PLC 通道"), 3);
        return;
    }
    // 20261107 ZJH 装配工位动作进行中：切过去要整份重装，必被拒——框都不开（免得白填）
    if (m_hooks.fnBusy && m_hooks.fnBusy()) {
        showMessage(tr("装配工位动作进行中：跑完再新建 PLC 通道"), 3);
        return;
    }
    // 20261107 ZJH 停手里的改动先生效（它自己一步，不并进这一步、也不被这一步的整份重装冲掉）
    if (m_bApplyPending) {
        m_pDebounce->stop();   // 20261107 ZJH 停手定时器别再到点生效第二次
        applyDraft();          // 20261107 ZJH 当场生效
    }
    if (m_bApplyPending) {     // 20261107 ZJH 还挂着 = 生效不了（草稿不合法 / 被拒）：先处理它
        showMessage(tr("还有没生效的改动（%1）：先处理它再新建 PLC 通道").arg(m_strApplyWhy), 3);
        return;
    }
    m_bNewPlcBusy = true;      // 20261107 ZJH 框开着
    QString strName;           // 20261107 ZJH 新通道名
    QString strSummary;        // 20261107 ZJH 一句话说这条通道
    QString strWhy;            // 20261107 ZJH 不成的原因（取消为空）
    QString strWarn;           // 20261107 ZJH 切过去时附带的告警（重装没成之类）
    // 20261107 ZJH 宿主开框、核、写 comm 段，再叫回来把点的那个下拉切过去，两件合成一步撤销
    const bool bOk = m_hooks.fnCreatePlcChannel([this, bMotion, &strWarn](const QString& strChannel, QString* pWhy) {
        return useNewPlcChannel(bMotion, strChannel, &strWarn, pWhy);   // 20261107 ZJH 切触发 / 运动、写进方案
    }, &strName, &strSummary, &strWhy);
    m_bNewPlcBusy = false;     // 20261107 ZJH 框关了
    // 20261107 ZJH 候选与草稿按方案读回（建成：新通道、切过去的那份；没成 / 取消：原样）
    reloadFromSolution();
    if (!m_model.created()) {  // 20261107 ZJH 读回发现工位没了：已复位
        syncAll();
        return;
    }
    computeFacts(false);       // 20261107 ZJH 触发 / 运动是轻的事实（步骤条 ⑤ 跟上）
    syncAll();                 // 20261107 ZJH 下拉、通道、说明行按读回的刷
    if (!bOk) {                // 20261107 ZJH 没成：取消不说（什么都没改），被拒说原因
        if (!strWhy.isEmpty()) showMessage(strWhy, 3);
        return;
    }
    // 20261107 ZJH 建成：说建了什么、切了哪一个、怎么撤
    QString strMsg = bMotion ? tr("已新建 PLC 通道「%1」（%2），运动输出切到 PLC（Ctrl+Z 两件一起撤回）").arg(strName, strSummary)
                             : tr("已新建 PLC 通道「%1」（%2），触发来源切到 PLC · 通用映射（Ctrl+Z 两件一起撤回）").arg(strName, strSummary);
    // 20261107 ZJH 触发是外部的而运动还是仿真：与 ② 标定状态行同一句提醒（asmCalibSimMotionWarn，口径只有一份）
    const QString strSim = asmCalibSimMotionWarn(m_defApplied);
    if (!strSim.isEmpty()) strMsg += tr("，") + strSim;
    if (!strWarn.isEmpty()) strMsg += tr("；") + strWarn;   // 20261107 ZJH 附带的告警（重装没成之类）
    showMessage(strMsg, strWarn.isEmpty() ? 1 : 2);         // 20261107 ZJH 干净成功 / 带告警
}

// 20261107 ZJH 宿主写好 comm 段之后叫：点的那个下拉切到 PLC、通道选新的，当场写进方案（不登记撤销：宿主合成一步）
bool AsmWizardPage::useNewPlcChannel(bool bMotion, const QString& strChannel, QString* pWarn, QString* pWhy) {
    // 20261107 ZJH 候选重取（新通道刚进方案 comm 段；模型按候选核通道）
    m_model.setContext(m_hooks.fnStations ? m_hooks.fnStations() : QStringList(), m_hooks.fnCameras ? m_hooks.fnCameras() : QStringList(),
                       m_hooks.fnChannels ? m_hooks.fnChannels() : QStringList());
    QString strWhy;   // 20261107 ZJH 不成的原因
    // 20261107 ZJH 点的那个下拉切到 PLC、通道 = 新的（运动输出的基址照草稿现有的缺省）
    bool bOk = bMotion ? m_model.setMotion(QStringLiteral("plc"), strChannel, &strWhy) : m_model.setTrigger(QStringLiteral("plc"), strChannel, &strWhy);
    if (bOk) bOk = m_model.draftValid(&strWhy);   // 20261107 ZJH 草稿要合法才写得进方案
    if (bOk && !m_hooks.fnApplyDef) {             // 20261107 ZJH 改设置的钩子没接上
        strWhy = tr("没接上：改装配工位设置");
        bOk = false;
    }
    QString strErr;   // 20261107 ZJH 钩子的拒绝原因 / 附带告警
    // 20261107 ZJH 当场写进方案、整份重装（不等停手 0.8 s：comm 段已经写了，两件要一起成）
    if (bOk) bOk = m_hooks.fnApplyDef(m_model.createdName(), m_model.def(), &strErr);
    if (!bOk) {       // 20261107 ZJH 切不过去：草稿由调用方按方案读回（宿主放回 comm 段）
        if (pWhy) *pWhy = strWhy.isEmpty() ? strErr : strWhy;   // 20261107 ZJH 说原因
        return false;
    }
    m_bApplyPending = false;           // 20261107 ZJH 已生效（没有待生效的改动）
    if (pWarn) *pWarn = strErr;        // 20261107 ZJH 附带的告警（空 = 没有）
    return true;                       // 20261107 ZJH 切过去了
}

// ============================================================================
// 标定与试跑
// ============================================================================

// 20261031 ZJH 产线发不了动作的原因：没建、钩子没接上、没装配上、没启动或忙（空 = 能发）
QString AsmWizardPage::lineBlockedWhy() const {
    if (!m_model.created()) return tr("先建工位");  // 20261031 ZJH 没建
    if (!m_hooks.fnStatus || !m_hooks.fnFire) return tr("没接上：发动作");    // 20261031 ZJH 发动作或取状态的钩子没接上
    const AsmStatusView v = m_hooks.fnStatus(m_model.createdName());   // 20261011 ZJH 此刻的状态
    if (!v.bHasRuntime) return tr("这个工位还没装配上：先按顶栏「启动」（装配并启动产线）");      // 20261031 ZJH 运行时里没有这个工位
    if (!v.bLineRunning) return tr("产线没启动：先按顶栏「启动」");                  // 20261031 ZJH 产线停着
    if (v.bBusy) return tr("动作进行中：跑完再发");  // 20261031 ZJH 有动作在跑
    return QString();   // 20261011 ZJH 能发
}

// 20261031 ZJH 第 3 步「全部开始」的门：产线能发、有能标的相机、标定 Mark 都训过，且不在标定或一键调优中
void AsmWizardPage::refreshCalibGate() {
    QString strWhy = lineBlockedWhy();   // 20261011 ZJH 产线发不了的原因
    const assembly::AssemblyDef& defNow = m_model.created() ? m_defApplied : m_model.def();   // 20261011 ZJH Q2e 评审 B-I5：动作 6 按方案里那份走
    // 20261013 ZJH Q9c-T6 能标的来源：对象位置或标定点（只拍目标 / 只拍料的相机靠标定点；原来只认对象位置，只拾取的工位在这里卡死）
    // 20261014 ZJH Q10b 评审 B-I4：每台相机按走位同一套来源规则判（asmCalibSourceIndex：固定 标定点 > 对象；随动 / 眼在手上 标定点 > 目标 > 料，
    // 随 XY 另要对象）——有一台能标就放行（同原来的口径）；一台都标不了才灰，原因用走位会报的那一句。原来只认对象位置或标定点，只拾取 + 眼在手上（用料标）的工位被拦住
    bool bAnySource = false;   // 20261014 ZJH 有能标的相机
    for (const assembly::AsmPosition& p : defNow.vecPositions) {  // 20261031 ZJH 逐个位置看它的相机能不能标
        // 20261031 ZJH 不是随 XY 安装，或随 XY 但有转角的来源
        const bool bHasD = assembly::asmCameraMount(defNow, p.strCamera) != assembly::AsmMount::Follow
                           || assembly::asmCalibSourceDIndex(defNow, p.strCamera) >= 0;   // 20261014 ZJH 随 XY 还要 D± 的来源
        if (assembly::asmCalibSourceIndex(defNow, p.strCamera) >= 0 && bHasD) bAnySource = true;  // 20261031 ZJH 有来源且转角也有来源：这台能标
    }
    if (strWhy.isEmpty() && !bAnySource) {  // 20261031 ZJH 产线能发但一台都标不了
        QString strNoSource;   // 20261014 ZJH 标不了的原因（走位会报的那一句）
        assembly::asmCalibTargets(defNow, nullptr, &strNoSource);  // 20261031 ZJH 取走位会报的那一句原因
        strWhy = strNoSource.isEmpty() ? tr("没有能标的相机") : strNoSource;  // 20261031 ZJH 没有具体原因时用通用说法
    }
    // 20261023 ZJH P2-f1 标定来源的 Mark 训过没有（设计 P2 §3 P2-f1）：标定走位拍的就是它，没训过拍不到、整次标定作废——
    // 没训的列成「训练」按钮（就地，不用跳第 4 步），门上点名；没建工位时位置工位还不存在，不问
    if (m_bUntrainedDirty) {   // 20261023 ZJH 评审 A-2：只在进第 ② 步、页面露面、点「全部开始」时重算（问一次要重列全方案模板清单，轮询不重算）
        refreshTrainedCache(defNow);   // 20261104 ZJH P5-2 训没训整份重问，顺带算没训的来源（清掉要重算的标记）
    }
    const QVector<assembly::AsmPosition>& vecUntrained = m_vecUntrainedCache;   // 20261023 ZJH 这一回用的
    syncCalibCards();   // 20261104 ZJH P5-2 标定模板卡跟上（位置没变只改字）
    if (strWhy.isEmpty() && !vecUntrained.isEmpty()) {   // 20261023 ZJH 产线能发、也有能标的相机，只差 Mark：门上点名（产线不能发时先说那一条）
        QStringList lstNames;   // 20261023 ZJH 没训的位置名
        for (const assembly::AsmPosition& p : vecUntrained) lstNames << p.strName;   // 20261023 ZJH 逐个收名字
        strWhy = tr("「%1」的 Mark 还没训练：标定走位要拍它，先在上面那排卡里点「训练」").arg(lstNames.join(tr("、")));   // 20261023 ZJH 原因写全部没训的
    }
    if (m_eBusy == Busy::Tune) strWhy = tr("一键调优在跑：跑完再标定");   // 20261012 ZJH Q5 评审 B-8
    // 20261106 ZJH 现场简化 P4：刚改的设置（基准位、倍率……）还没生效——PLC 这时发 6 会按方案里的旧设置走（原来「全部开始」按下时先让它生效）
    if (strWhy.isEmpty() && m_bApplyPending) {
        strWhy = m_strApplyWhy.isEmpty() ? tr("刚改的设置还没生效（停手 0.8 秒自动生效）") : tr("刚改的设置还没生效：%1").arg(m_strApplyWhy);
    }
    // 20261106 ZJH 现场简化 P4（用户 11-06「去掉全部开始」）：标定由 PLC 发命令字 6——这里不再有按钮，只把前提与此刻的状态写成一行
    const AsmStatusView v = (m_hooks.fnStatus && m_model.created()) ? m_hooks.fnStatus(m_model.createdName()) : AsmStatusView();   // 20261106 ZJH 此刻的状态
    const bool bRunning = v.bBusy && (v.lstLive.contains(assembly::trunk::kCalibWalk) || v.lstLive.contains(assembly::trunk::kCalibSolve)
                                      || v.lstLive.contains(assembly::trunk::kCalibSave));   // 20261106 ZJH 这一轮跑的是标定段
    if (bRunning) strWhy.clear();   // 20261106 ZJH 在标：「动作进行中」不算还差
    m_bCalibReady = strWhy.isEmpty();   // 20261106 ZJH 前提都齐了
    QString strText;   // 20261106 ZJH 状态行
    int nLevel = 0;    // 20261106 ZJH 0 普通、1 成功、2 警告、3 错误
    if (bRunning) {    // 20261106 ZJH 标定中：说走到第几步（走位工步每步之前记）
        if (v.nCalibPlanned > 0 && v.nCalibStep <= v.nCalibPlanned) {   // 20261106 ZJH 主走位
            strText = tr("标定中：走位第 %1 / %2 步").arg(std::max(1, v.nCalibStep)).arg(v.nCalibPlanned);
        } else if (v.nCalibPlanned > 0) {   // 20261106 ZJH 走完主走位：求精 / 回起点
            strText = tr("标定中：求精 / 回起点（第 %1 步）").arg(v.nCalibStep);
        } else {                             // 20261106 ZJH 还没开走（核范围 / 求解 / 存）
            strText = tr("标定中…");
        }
    } else if (!strWhy.isEmpty()) {   // 20261106 ZJH 还差：PLC 发了也会被拒，先说清
        strText = tr("PLC 发标定（命令字 6）之前还差：%1").arg(strWhy);
        nLevel = 2;
    } else {   // 20261106 ZJH 就绪：说上次的结果（被拒 / 没成也说），再等 PLC
        // 20261106 ZJH 现场走查：等谁发按触发来源说（手动触发时命令字进不来：去 ⑥ 阶段板点「标定」）
        const QString strWait = asmCalibWaitText(defNow);
        strText = tr("就绪：%1").arg(strWait);
        const assembly::AsmCompletion& c = v.lastCalib;   // 20261106 ZJH 最近一次标定（跑完或被拒）
        if (c.nTsMs > 0) {
            const QString strAt = QDateTime::fromMSecsSinceEpoch(c.nTsMs).toString(QStringLiteral("HH:mm:ss"));   // 20261106 ZJH 时刻
            if (c.bOk) {                    // 20261106 ZJH 上次成了
                strText = tr("上次标定 %1 成功；就绪：%2").arg(strAt, strWait);
                nLevel = 1;
            } else if (c.nReqId == 0) {     // 20261106 ZJH 上次被当场拒（没走位）
                strText = tr("%1 PLC 发的标定没接（错误码 %2 %3）：%4").arg(strAt).arg(static_cast<int>(c.eErr)).arg(assembly::errText(c.eErr), c.strErr);
                nLevel = 3;
            } else {                        // 20261106 ZJH 上次走了没成（20261106 ZJH 现场走查：拍照失败补一句去哪查）
                strText = tr("%1 标定没成（错误码 %2 %3）：%4").arg(strAt).arg(static_cast<int>(c.eErr)).arg(assembly::errText(c.eErr), c.strErr) + calibFailHint(c);
                nLevel = 3;
            }
        }
        // 20261106 ZJH 现场走查：有外部触发、运动却是仿真——警告色说清（不拦：演示方案就是仿真）
        if (const QString strSim = asmCalibSimMotionWarn(defNow); m_model.created() && nLevel < 2 && !strSim.isEmpty()) {
            strText = tr("%1；%2").arg(strText, strSim);
            nLevel = 2;
        }
        // 20261105 ZJH P6 评审 9：有标定来源用的是几何类（没有标定点时对象位置当来源，它可选找圆等）——不拦（框够大照样能标），
        // 状态行警告色说清可能拍丢、怎么改（20261106 ZJH 接在状态后面）
        if (m_model.created() && nLevel < 2) {
            QStringList lstGeo;   // 20261105 ZJH 「位置（定位方式）」
            for (const assembly::AsmPosition& p : assembly::asmCalibUntrainedSources(defNow, [](const assembly::AsmPosition&) { return false; })) {
                if (!assembly::asmLocatorCalibOk(p.strLocator)) lstGeo << tr("「%1」（%2）").arg(p.strName, asmLocatorText(p.strLocator));
            }
            if (!lstGeo.isEmpty()) {
                strText = tr("%1；但 %2 是标定来源：标定走位时件在图里挪动，它的搜索区不跟着走，可能拍丢——换成形状 / 灰度 / 形变匹配，或加一个标定点")
                              .arg(strText, lstGeo.join(tr("、")));
                nLevel = 2;
            }
        }
    }
    setChip(m_pCalibWhy, strText, nLevel);   // 20261106 ZJH 状态行
}

// 20261031 ZJH 某个位置的位置工位名
QString AsmWizardPage::positionStationOf(const assembly::AsmPosition& p) const {
    // 20261023 ZJH P2-f1 位置工位名：表里写了用它，没写按装配工位名拼（第 3 步「训练」、第 4 步「去训练 Mark」、开始门三处同一个拼法）
    return p.strStation.isEmpty() ? assembly::positionStationName(stationName(), p.strName) : p.strStation;
}

// 20261104 ZJH P5-2 重问各位置的 Mark 训没训（见头文件）：标定点、对象、目标都问（找顶点的也问——它当标定来源时标定照样拍 Mark）
void AsmWizardPage::refreshTrainedCache(const assembly::AssemblyDef& def) {
    m_mapTrained.clear();                                  // 20261104 ZJH 整份重问
    const bool bAsk = m_hooks.fnMarkTrained && m_model.created();   // 20261023 ZJH P2-f1 没接上不核；没建工位时位置工位还不存在，不问
    if (bAsk) {
        for (const assembly::AsmPosition& p : def.vecPositions) {   // 20261104 ZJH 逐个位置
            const QString strSt = positionStationOf(p);              // 20261104 ZJH 位置工位
            // 20261023 ZJH 位置工位 + Mark 节点训过没有（20261102 ZJH 删 BV：不再按这个装配工位的当前品种问）
            bool bTrained = m_hooks.fnMarkTrained(strSt, p.strMarkNode);   // 20261109 ZJH Mark 自己
            // 20261109 ZJH 对位 Mark 工具链：链上的二次匹配也要训过才算（几何工具不用训）
            vision::Flow flow;
            if (bTrained && m_hooks.fnFlowOf && m_hooks.fnFlowOf(strSt, &flow)) {
                for (const QString& strTool : assembly::asmMarkChainTools(flow, p.strMarkNode).mid(1)) {
                    const vision::FlowNode* pTool = flow.node(strTool);
                    const bool bMatch = pTool && (pTool->strType == QLatin1String("ShapeMatch") || pTool->strType == QLatin1String("NccMatch")
                                                  || pTool->strType == QLatin1String("DeformableMatch"));   // 20261109 ZJH 二次匹配要训练
                    if (bMatch) bTrained = bTrained && m_hooks.fnMarkTrained(strSt, strTool);
                }
            }
            m_mapTrained.insert(strSt + QLatin1Char('|') + p.strMarkNode, bTrained);
        }
    }
    // 20261023 ZJH 没训的标定来源（按标定同一套来源规则；不问时交回空 = 不核，同原来的门）
    m_vecUntrainedCache = bAsk ? assembly::asmCalibUntrainedSources(def, [this](const assembly::AsmPosition& p) { return trainedOf(p) > 0; })
                               : QVector<assembly::AsmPosition>();
    m_bUntrainedDirty = false;   // 20261023 ZJH 算过了
}

// 20261104 ZJH P5-2 缓存里这个位置的 Mark（见头文件）
int AsmWizardPage::trainedOf(const assembly::AsmPosition& p) const {
    const auto it = m_mapTrained.constFind(positionStationOf(p) + QLatin1Char('|') + p.strMarkNode);   // 20261104 ZJH 按「位置工位|Mark 节点」找
    if (it == m_mapTrained.constEnd()) return -1;   // 20261104 ZJH 没问过 / 钩子没接上：看不到
    return it.value() ? 1 : 0;                      // 20261104 ZJH 训过 1、没训 0
}

// 20261031 ZJH 第 ④ 步拾取示教一行（20261106 ZJH 现场简化 P4：试跑撤了，原来的试跑门只剩这一半）
void AsmWizardPage::refreshTeachGate() {
    // 20261013 ZJH Q9c-T6 拾取示教一行：有拾取段才露；忙时灰
    const bool bPickNow = (m_model.created() ? m_defApplied : m_model.def()).hasPick();
    m_pTeachRow->setVisible(bPickNow);          // 20261031 ZJH 有拾取段才露示教一行
    const QString strLine = lineBlockedWhy();   // 20261013 ZJH 产线发不了的原因
    const bool bTeachFree = bPickNow && strLine.isEmpty() && m_eBusy == Busy::None;  // 20261031 ZJH 示教一行能点：有拾取段、产线能发、手上没事
    // 20261013 ZJH Q9c 评审 B-S2：「拾取求解」的抓取位来源是当前位姿时不用记抓取位（照「记 → 移开 → 示教」做，槽里存的是移开后的位姿）
    const bool bGripCurrent = m_hooks.fnNodeParams && m_model.created()
                              && m_hooks.fnNodeParams(m_model.createdName(), assembly::trunk::kPickSolve).value(QStringLiteral("gripSource"), 1).toInt() == 0;
    m_pGripBtn->setEnabled(bTeachFree && static_cast<bool>(m_hooks.fnRecordGrip) && !bGripCurrent);  // 20261031 ZJH 记抓取位还要钩子接上，且抓取位不是取当前位姿
    m_pTeachBtn->setEnabled(bTeachFree);  // 20261031 ZJH 示教按钮
    m_pPickTryBtn->setEnabled(bTeachFree);  // 20261031 ZJH 拾取按钮
    if (!strLine.isEmpty()) {               // 20261031 ZJH 产线发不了：悬停说原因
        m_pGripBtn->setToolTip(strLine);    // 20261031 ZJH 产线发不了的原因
    } else if (bGripCurrent) {              // 20261031 ZJH 抓取位来源是当前位姿：不用记
        m_pGripBtn->setToolTip(tr("「拾取求解」的抓取位来源是当前位姿：不用记，机械手 / 平台停在抓取位直接点「示教」"));  // 20261031 ZJH 说明直接去示教
    } else {  // 20261031 ZJH 平时：说怎么记抓取位
        m_pGripBtn->setToolTip(tr("把机械手 / 平台开到抓取位（夹爪对准料），点它记下此刻的位姿，移开后再示教"));      // 20261031 ZJH 记抓取位的做法
    }
    // 20261031 ZJH 示教按钮的悬停：发不了说原因，否则按抓取位来源说明示教做什么
    m_pTeachBtn->setToolTip(!strLine.isEmpty() ? strLine
                            : bGripCurrent ? tr("拍料、把此刻的位姿当抓取位写进当前朝向那一槽（机械手 / 平台要停在抓取位、相机拍得到料）")
                                           : tr("拍料、把记下的抓取位写进当前朝向那一槽（先「记抓取位」再移开）"));
    m_pPickTryBtn->setToolTip(!strLine.isEmpty() ? strLine : tr("发一次「拾取」：拍料、按示教求抓取位姿（只算不走），结果写在这一行"));  // 20261031 ZJH 拾取按钮的悬停：发不了说原因，否则说明它只算不走
    refreshTuneGate();   // 20261012 ZJH Q5 评审 B-8：忙态一变这里都会被调——一键调优的门跟着摆
}

// 20261031 ZJH 第 4 步目标+对象的基准行：位置变了才重摆，字与能不能点每次都刷
// 20261102 ZJH 第 2 刀 P1（A8）：行交给共用面板（检查器也用它）——这里只交定义、忙不忙，面板自己刷字与亮灭
void AsmWizardPage::syncRefRows() {
    if (!m_pRefPanel) return;  // 20261031 ZJH 第 4 步还没建
    const assembly::AssemblyDef& def = m_model.created() ? m_defApplied : m_model.def();   // 20261026 ZJH 方案里那份（位置工位名是真的）
    // 20261102 ZJH 不能设的原因：还没建 / 忙（没装配上由面板自己问钩子）
    m_pRefPanel->setBlocked(!m_model.created() ? tr("先建工位") : m_eBusy != Busy::None ? tr("忙：等手上的事做完") : QString());
    m_pRefPanel->setStation(m_model.created() ? m_model.createdName() : stationName(), def);   // 20261102 ZJH 位置变了重摆，并按此刻的引擎变量刷一次
}

// 20261031 ZJH 用例口子：某个位置那一行的基准说明（没有这一行为空）
QString AsmWizardPage::refRowText(const QString& strPosition) const {
    return m_pRefPanel ? m_pRefPanel->rowText(strPosition) : QString();   // 20261102 ZJH 交给面板
}

// 20261031 ZJH 用例口子：按某个位置那一行的两颗按钮之一（灰着或没有返回假）
bool AsmWizardPage::pressRefUi(const QString& strPosition, int nMode) {
    return m_pRefPanel && m_pRefPanel->pressUi(strPosition, nMode);   // 20261102 ZJH 交给面板（与点按钮同一条路）
}

// 20261102 ZJH 用例口子：在某个位置那一行三个数框里敲数再离开（改了就写进去，没有「填入」）
bool AsmWizardPage::typeRefSpinsUi(const QString& strPosition, double dX, double dY, double dDeg) {
    return m_pRefPanel && m_pRefPanel->typeSpinsUi(strPosition, dX, dY, dDeg);   // 20261102 ZJH 交给面板（与用户敲完按 Tab 同一条路）
}

// 20261031 ZJH 用例口子：第 1 步某一行「看哪个 Mark」格里打字
bool AsmWizardPage::setLookAtUi(int nRow, const QString& strLookAt) {
    QTableWidgetItem* pItem = m_pTable->item(nRow, 5);   // 20261026 ZJH 「看哪个 Mark」格
    if (!pItem) return false;    // 20261031 ZJH 没有这一格
    pItem->setText(strLookAt);   // 20261026 ZJH 与打字同一条路（itemChanged）
    return true;                 // 20261031 ZJH 写进去了
}

// 20261031 ZJH 用例口子：第 1 步某一行「定位方式」下拉
bool AsmWizardPage::setLocatorUi(int nRow, const QString& strLocator) {
    auto* pLoc = qobject_cast<QComboBox*>(m_pTable->cellWidget(nRow, 7));   // 20261027 ZJH 「定位方式」格
    if (!pLoc) return false;       // 20261031 ZJH 没有这一格
    const int nIdx = pLoc->findData(strLocator);  // 20261031 ZJH 下拉数据是定位方式键（空 = Mark 模板）
    if (nIdx < 0) return false;    // 20261031 ZJH 没有这种定位方式
    pLoc->setCurrentIndex(nIdx);   // 20261027 ZJH 与选下拉同一条路
    return true;                   // 20261031 ZJH 选上了
}

// 20261031 ZJH 用例口子：第 1 步某一行「目标从哪来」（只目标行能选）
bool AsmWizardPage::setTargetEveryUi(int nRow, bool bEvery) {
    auto* pFrom = qobject_cast<QComboBox*>(m_pTable->cellWidget(nRow, 6));  // 20261031 ZJH 第 6 列是「目标从哪来」下拉
    if (!pFrom || !pFrom->isEnabled()) return false;   // 20261026 ZJH 不是目标行
    pFrom->setCurrentIndex(bEvery ? 1 : 0);            // 20261031 ZJH 第 1 项 = 每次拍，第 0 项 = 拍一次留着
    return true;  // 20261031 ZJH 选上了
}

// 20261031 ZJH 第 4 步「一键调优」的门：能不能按与原因（忙的时候一律灰）
void AsmWizardPage::refreshTuneGate() {
    const bool bTuneHooked = static_cast<bool>(m_hooks.fnTunable) && static_cast<bool>(m_hooks.fnAutoTune);   // 20261012 ZJH 两个钩子都接上了
    const QStringList lstTunable = (bTuneHooked && m_model.created()) ? m_hooks.fnTunable(stationName()) : QStringList();   // 20261012 ZJH 没建时不问
    assembly::AsmChoice tune = m_model.autoTuneChoice(lstTunable, bTuneHooked);  // 20261031 ZJH 模型按能调的工具与钩子给出能不能调、为什么
    // 20261012 ZJH Q5 评审 B-8：标定 / 别的装配工位动作进行中不调——写参当场热更新，标定走位中途换参
    if (tune.bAvailable) {
        QString strBusy;   // 20261012 ZJH 忙的原因（空 = 不忙）
        if (m_eBusy == Busy::Tune) strBusy = tr("一键调优在跑：各工位按最近一帧试跑一轮…");  // 20261031 ZJH 自己的一键调优在跑
        else if (m_bCalibRunning) strBusy = tr("标定进行中：完成后再调");     // 20261031 ZJH 标定在跑（20261106 ZJH PLC 发的）
        else if (m_hooks.fnBusy && m_hooks.fnBusy()) strBusy = tr("装配工位有动作在跑：跑完再调");  // 20261031 ZJH 装配工位有别的动作在跑
        if (!strBusy.isEmpty()) {  // 20261031 ZJH 忙：灰掉并说忙的原因
            tune.bAvailable = false;  // 20261031 ZJH 不能按
            tune.strWhyNot = strBusy;  // 20261031 ZJH 原因换成忙的那一句
        }
    }
    m_pAutoTune->setEnabled(tune.bAvailable);  // 20261031 ZJH 亮不亮
    m_pAutoTune->setToolTip(tune.strWhyNot);   // 20261031 ZJH 悬停说原因
    m_pAutoTuneWhy->setText(tune.strWhyNot);   // 20261031 ZJH 旁边一行也写原因
}

// 20261106 ZJH 现场简化 P4：PLC 发的标定有了新结局（见头文件）——成了刷标定表、事实与步骤条，没成 / 被拒在提示行说原因。
// 头一次看（开页 / 换工位）只记下不报：那是之前的
void AsmWizardPage::pollCalibOutcome(const AsmStatusView& v) {
    const QString strSt = m_model.createdName();   // 20261106 ZJH 对着的工位
    const qint64 nTs = v.lastCalib.nTsMs;          // 20261106 ZJH 最近一次标定的时刻（0 = 开机后没发过）
    if (strSt != m_strCalibSeenSt) {               // 20261106 ZJH 头一次看这个工位
        m_strCalibSeenSt = strSt;
        m_nCalibSeenTs = nTs;
        return;
    }
    // 20261106 ZJH 现场走查（AlignSim：停线 / 加工位重装后中枢是新的、没有「上次」）：不算一次结局——原来报「PLC 发的标定没接（错误码 0）：」
    if (nTs == 0) {
        m_nCalibSeenTs = 0;                        // 20261106 ZJH 记成「没发过」（之后 PLC 发的照常报）
        return;
    }
    if (nTs == m_nCalibSeenTs) return;             // 20261106 ZJH 没变
    m_nCalibSeenTs = nTs;                          // 20261106 ZJH 记下
    const assembly::AsmCompletion& c = v.lastCalib;
    if (c.bOk) {   // 20261106 ZJH 成了：标定表、事实、步骤条跟上（原来 PLC 触发的标定表不刷新）
        showMessage(tr("标定完成（PLC 触发）"), 1);
        syncStep3();           // 20261106 ZJH 标定表（里面也刷状态行）
        computeFacts(true);    // 20261106 ZJH 重读标定库
        syncStrip();           // 20261106 ZJH 步骤条、主干卡
        return;
    }
    if (c.nReqId == 0) {   // 20261106 ZJH 当场拒（没走位）：说错误码与原因
        showMessage(tr("PLC 发的标定没接（错误码 %1）：%2").arg(static_cast<int>(c.eErr)).arg(c.strErr), 3);
        return;
    }
    showMessage(tr("标定没成（错误码 %1）：%2").arg(static_cast<int>(c.eErr)).arg(c.strErr) + calibFailHint(c), 3);   // 20261106 ZJH 走了没成（20261106 ZJH 现场走查：拍照失败补去哪查）
    syncStep3();   // 20261106 ZJH 标定表照实（旧标定还在）
}

QString AsmWizardPage::teachWhyText() const { return m_pTeachWhy ? m_pTeachWhy->chipText() : QString(); }  // 20261031 ZJH 示教一行的说明 / 结果

namespace {

// 20261013 ZJH 芯片点下去对草稿做的事（真改与上膛前的试算同一份）
void applyTemplateChip(AsmWizardModel& model, const QString& strId, bool bChecked) {
    if (strId == QStringLiteral("guide") || strId == QStringLiteral("place")) {  // 20261031 ZJH 两个核心模板：引导对位、贴装
        if (bChecked && model.isFeed()) model.setFeed(false);   // 20261026 ZJH P2-g4 从上料定位按回引导 / 贴装：目标 / 对象行换回来
        if (bChecked) {  // 20261031 ZJH 按下：换成这个核心
            model.setTemplate(strId, nullptr);   // 20261013 ZJH 换核心（另一个弹起）
        } else if (model.def().hasPick()) {                       // 20261031 ZJH 弹起且有拾取：变成只拾取
            model.setTemplate(QStringLiteral("pick"), nullptr);   // 20261013 ZJH 两个核心都弹起 = 只拾取（拾取按着）
        }
        // 20261013 ZJH 没按拾取时最后一个核心弹不起：重摆把它按回去
    } else if (strId == QStringLiteral("pick")) {                 // 20261031 ZJH 拾取的开关
        model.setPick(bChecked);   // 20261013 ZJH 只拾取时关不掉（模型不理，重摆按回去）
    } else if (strId == QStringLiteral("recheck")) {  // 20261031 ZJH 复检的开关
        model.setRecheck(bChecked);  // 20261031 ZJH 复检段跟着勾选
    } else if (strId == QStringLiteral("feed")) {  // 20261031 ZJH 上料定位的开关
        model.setFeed(bChecked);   // 20261026 ZJH P2-g4 上料定位预设（弹起 = 换回目标 / 对象）
    }
}

}   // namespace

// 20261031 ZJH 点了一颗模板芯片：会删位置工位的切换先上膛，3 秒内再点才改
void AsmWizardPage::onTemplateChip(const QString& strId, bool bChecked) {
    if (m_bSyncing) return;  // 20261031 ZJH 程序化摆芯片时不当用户点
    // 20261013 ZJH Q9c 评审 B-I1：建好之后，会让方案里的位置工位被删的切换（弹起核心 = 只拾取删目标 / 对象、关拾取删料）先上膛——
    // 位置工位里有训练好的 Mark 与卡槽，删了再切回来只是新建的空模板；点名删哪些、挂着几个卡槽，3 秒内再点同一下才改（同「删这一行」）
    if (m_model.created()) {              // 20261031 ZJH 建好之后才要核会不会删位置工位
        AsmWizardModel probe = m_model;   // 20261013 ZJH 照着改一份，看会少哪些位置
        applyTemplateChip(probe, strId, bChecked);  // 20261031 ZJH 先在副本上试改
        QStringList lstGone;   // 20261013 ZJH 方案里有、改完没了的位置
        for (const assembly::AsmPosition& p : m_defApplied.vecPositions) {  // 20261031 ZJH 逐个看方案里现有的位置
            if (!probe.def().positionNamed(p.strName)) lstGone << p.strName;  // 20261031 ZJH 改完没有了的记下
        }
        int nSlots = 0;   // 20261013 ZJH 挂在它们上面的卡槽
        for (const assembly::AsmSlot& s : m_defApplied.vecSlots) {            // 20261031 ZJH 数挂在要删位置上的卡槽
            if (lstGone.contains(s.strPosition)) ++nSlots;                    // 20261031 ZJH 卡槽挂在要删的位置上
        }
        // 20261031 ZJH 这一下切换的键（芯片加按下或弹起）
        const QString strKey = strId + (bChecked ? QStringLiteral("+") : QStringLiteral("-"));   // i18n: skip（内部键）
        if (!lstGone.isEmpty() && m_strTplArmed != strKey) {                  // 20261031 ZJH 会删位置且不是上膛那一下：先上膛
            m_strTplArmed = strKey;  // 20261031 ZJH 记下上膛的是哪一下
            m_pTplDisarm->start();   // 20261031 ZJH 3 秒没再点就自清
            setChip(m_pTplNote, tr("再点一次确认：会删掉 %1 的位置工位（训练好的 Mark 与挂在上面的 %2 个卡槽一起没了）").arg(lstGone.join(tr("、"))).arg(nSlots), 2);  // 20261031 ZJH 警告级点名会删哪些、带走几个卡槽
            syncStep1();   // 20261013 ZJH 芯片按回原样（草稿没改）
            return;        // 20261031 ZJH 草稿不改
        }
    }
    disarmTemplateChip();  // 20261031 ZJH 真改了：退出上膛
    setChip(m_pTplNote, QString(), 0);  // 20261031 ZJH 清掉芯片旁那一句
    applyTemplateChip(m_model, strId, bChecked);  // 20261031 ZJH 真改草稿
    syncStep1();   // 20261013 ZJH 芯片、位置表（行随模板调过）一起重摆
    onDraftChanged();                   // 20261031 ZJH 草稿改了：原因行跟上，建过就起停手定时器
}

// 20261031 ZJH 模板芯片退出上膛
void AsmWizardPage::disarmTemplateChip() {
    m_strTplArmed.clear();   // 20261013 ZJH 没上膛
    if (m_pTplDisarm) m_pTplDisarm->stop();  // 20261031 ZJH 自清定时器停
}

QString AsmWizardPage::templateNoteText() const { return m_pTplNote ? m_pTplNote->chipText() : QString(); }  // 20261031 ZJH 芯片旁那一句（上膛时点名要删的位置工位）

// ============================================================================
// 20261107 ZJH S1 ① 对位方式一行
// ============================================================================

// 20261107 ZJH 按草稿摆：认出的方式与 Mark 数（认不出 = 「自定义」、数框灰）、只拾取 / 没对着工位整行灰、悬停说明（程序化摆，不发改动）
void AsmWizardPage::syncAlignRow() {
    if (!m_pAlignMode || !m_pMarkCount) return;                  // 20261107 ZJH 还没建好
    const assembly::AsmAlignLayout lay = m_model.alignLayout();   // 20261107 ZJH 草稿位置表认出来的样子
    const bool bCustom = lay.eMode == assembly::AsmAlignMode::Custom;   // 20261107 ZJH 认不出
    const bool bCore = m_model.def().hasCore();                  // 20261107 ZJH 有对位的点（只拾取没有：方式不生效）
    const bool bCan = bCore && m_model.created();                // 20261107 ZJH 能改：对着工位、不是只拾取
    const QSignalBlocker blkMode(m_pAlignMode);                  // 20261107 ZJH 程序化摆：挡住信号
    const QSignalBlocker blkCount(m_pMarkCount);
    m_pAlignMode->setCurrentIndex(m_pAlignMode->findData(static_cast<int>(lay.eMode)));   // 20261107 ZJH 显示认出的方式（自定义 = 末项）
    m_pAlignMode->setEnabled(bCan);                              // 20261107 ZJH 只拾取 / 没对着工位：灰
    // 20261107 ZJH 悬停：只拾取说为什么灰；否则说这种方式生成什么（自定义说怎么来的、选了会怎样）
    m_pAlignMode->setToolTip(!bCore ? tr("只拾取的工位没有对位方式（拾取照旧）：要对位先在「工艺模板」里按下引导对位或贴装") : assembly::asmAlignModeTip(lay.eMode));
    // 20261107 ZJH Mark 数：上限按方式（自定义按对治具的上限摆着）；自定义显示用到几个点（至少 1），灰着等先选方式
    const assembly::AsmAlignMode eForMax = bCustom ? assembly::AsmAlignMode::Fixture : lay.eMode;   // 20261107 ZJH 按哪种方式定上限
    const int nMax = std::max(1, assembly::asmAlignMaxMarks(eForMax));                            // 20261107 ZJH 上限
    m_pMarkCount->setMaximum(nMax);
    int nShown = lay.nMarks;                                     // 20261107 ZJH 显示的数
    if (bCustom) {                                               // 20261107 ZJH 自定义：数一数目标 / 对象 / 目标+对象用到几个点
        QSet<int> setPoints;                                     // 20261107 ZJH 用到的点号
        for (const assembly::AsmPosition& p : m_model.def().vecPositions) {
            const bool bAlign = p.eRole == assembly::AsmRole::Target || p.eRole == assembly::AsmRole::Object || p.eRole == assembly::AsmRole::TargetRef;   // 20261107 ZJH 对位的点上的行
            if (bAlign) setPoints.insert(p.nPoint);
        }
        nShown = std::clamp(static_cast<int>(setPoints.size()), 1, nMax);   // 20261107 ZJH 夹进框的范围
    }
    m_pMarkCount->setValue(nShown);                              // 20261107 ZJH 摆上
    m_pMarkCount->setEnabled(bCan && !bCustom);                  // 20261107 ZJH 自定义：先选方式
    // 20261107 ZJH 悬停：自定义说先选方式；否则说改了会怎样（同一个点的位置与训好的 Mark 留着，多出来的点连模板一起删）
    m_pMarkCount->setToolTip(bCustom ? tr("位置表是自定义的：先选一种对位方式，再改 Mark 数")
                                     : tr("产品上有几个 Mark（一个 Mark 一个点）：改了就按这种方式重排位置表——同一个点上的位置与训好的 Mark 留着，减掉的点连模板一起删（会删训好的 Mark 时先在旁边说一句、再改一次才删）"));
}

// 20261107 ZJH 选了 / 改了对位方式与 Mark 数（见头文件；下一拍才进来）
void AsmWizardPage::onAlignLayoutPicked(assembly::AsmAlignMode eMode, int nMarks) {
    if (eMode == assembly::AsmAlignMode::Custom) {   // 20261107 ZJH 自定义只认不选（灰项选不上；防御）
        syncAlignRow();
        return;
    }
    if (!m_model.created()) {                        // 20261107 ZJH 没对着工位：没有表可改
        showMessage(tr("先在左栏选一个对位工位"), 3);
        syncAlignRow();
        return;
    }
    // 20261107 ZJH 没「编辑流程」权限（页开着时可能注销 / 降权了）：拒、说缺哪项
    if (m_hooks.fnPermit && !m_hooks.fnPermit()) {
        showMessage(tr("要「编辑流程」权限才能改对位方式"), 3);
        syncAlignRow();   // 20261107 ZJH 下拉 / 数框回到原来那样
        return;
    }
    // 20261107 ZJH 装配工位动作进行中：重排要整份重装，必被拒——当场拒（同新建 PLC 通道）
    if (m_hooks.fnBusy && m_hooks.fnBusy()) {
        showMessage(tr("装配工位动作进行中：跑完再改对位方式"), 3);
        syncAlignRow();
        return;
    }
    const assembly::AsmAlignLayout layNow = m_model.alignLayout();   // 20261107 ZJH 此刻的
    if (layNow.eMode == eMode && layNow.nMarks == nMarks) {          // 20261107 ZJH 没变：什么都不做
        syncAlignRow();
        return;
    }
    // 20261107 ZJH 停手里的改动先生效（它自己一步，不并进这一步；也不被这一步的整份重装冲掉）
    if (m_bApplyPending) {
        m_pDebounce->stop();   // 20261107 ZJH 停手定时器别再到点生效第二次
        applyDraft();          // 20261107 ZJH 当场生效
    }
    if (m_bApplyPending) {     // 20261107 ZJH 还挂着 = 生效不了：先处理它
        showMessage(tr("还有没生效的改动（%1）：先处理它再改对位方式").arg(m_strApplyWhy), 3);
        syncAlignRow();
        return;
    }
    AsmWizardModel probe = m_model;   // 20261107 ZJH 照着改一份，看会少哪些位置、能不能改
    QString strWhy;                   // 20261107 ZJH 改不了的原因
    if (!probe.setAlignLayout(eMode, nMarks, &strWhy)) {
        showMessage(tr("改不了对位方式：%1").arg(strWhy), 3);   // 20261107 ZJH 只拾取 / 放不下等：说原因
        syncAlignRow();
        return;
    }
    // 20261107 ZJH 方案里有、改完没了的位置工位（按位置工位名比：对象 ↔ 目标+对象就地换的那一行改了名也是同一个位置工位）
    QSet<QString> setAfter;           // 20261107 ZJH 改完的表用到的位置工位
    for (const assembly::AsmPosition& p : probe.def().vecPositions) setAfter.insert(positionStationOf(p));
    QSet<QString> setBefore;          // 20261107 ZJH 方案里现有的位置工位
    QStringList lstGone;              // 20261107 ZJH 会删的位置（名字）
    bool bTrainedLoss = false;        // 20261107 ZJH 会丢训好的 Mark（训过或看不到训没训都算：宁可多问一下）
    for (const assembly::AsmPosition& p : m_defApplied.vecPositions) {
        setBefore.insert(positionStationOf(p));                         // 20261107 ZJH 记下现有的
        if (setAfter.contains(positionStationOf(p))) continue;          // 20261107 ZJH 留着
        lstGone << p.strName;                                           // 20261107 ZJH 会删
        if (assembly::asmLocatorTrained(p.strLocator) && trainedOf(p) != 0) bTrainedLoss = true;   // 20261107 ZJH 要训的定位方式、没确认没训过
    }
    int nSlots = 0;                   // 20261107 ZJH 挂在会删的位置上的卡槽
    for (const assembly::AsmSlot& s : m_defApplied.vecSlots) {
        if (lstGone.contains(s.strPosition)) ++nSlots;
    }
    QStringList lstAdded;             // 20261107 ZJH 新加的位置（要去 ③ 训 Mark）
    for (const assembly::AsmPosition& p : probe.def().vecPositions) {
        if (!setBefore.contains(positionStationOf(p))) lstAdded << p.strName;
    }
    // 20261107 ZJH 会丢训好的 Mark / 卡槽：先在页上说一句、等第二下（不弹第三级窗口；同模板芯片上膛）
    const QString strKey = QStringLiteral("%1:%2").arg(static_cast<int>(eMode)).arg(nMarks);   // i18n: skip（内部键）
    if ((bTrainedLoss || nSlots > 0) && m_strLayoutArmed != strKey) {
        m_strLayoutArmed = strKey;    // 20261107 ZJH 上膛
        m_pLayoutDisarm->start();     // 20261107 ZJH 3 秒没再选就作废
        setChip(m_pAlignNote, tr("3 秒内再选一次确认：会删掉 %1 的位置工位（训好的 Mark 与挂在上面的 %2 个卡槽一起没了；改了能 Ctrl+Z 撤回）")
                                  .arg(lstGone.join(tr("、")), QString::number(nSlots)), 2);   // 20261107 ZJH 警告级点名删哪些、带走几个卡槽
        syncAlignRow();               // 20261107 ZJH 下拉 / 数框回到原来那样（草稿没改）
        return;
    }
    m_strLayoutArmed.clear();         // 20261107 ZJH 真改了：退出上膛
    m_pLayoutDisarm->stop();
    setChip(m_pAlignNote, QString(), 0);
    m_model = probe;                  // 20261107 ZJH 换上重排好的草稿
    m_bApplyPending = true;           // 20261107 ZJH 当场写进方案（不等停手 0.8 s：一个改法一步撤销，不跟别的改动并成一步）
    applyDraft();                     // 20261107 ZJH 生效、登记一步撤销、读回、整页重摆（步骤条与卡片跟上）
    if (m_bApplyPending) {            // 20261107 ZJH 没生效（原因 applyDraft 已说）：草稿留着，原因行跟上
        syncStep1();
        return;
    }
    // 20261107 ZJH 生效了：说改成了什么、删了哪些、新加的去哪训；applyDraft 带的告警（重装没成、平台改了）接在后面
    const QString strApplied = messageText();   // 20261107 ZJH applyDraft 刚说的那句（干净生效 = 「已生效」）
    const bool bWarn = strApplied != tr("已生效");   // 20261107 ZJH 带告警
    QString strMsg = tr("对位方式改成「%1」、%2 个 Mark").arg(assembly::asmAlignModeText(eMode), QString::number(nMarks));
    if (!lstGone.isEmpty()) strMsg += tr("；删了 %1 的位置工位").arg(lstGone.join(tr("、")));
    if (!lstAdded.isEmpty()) strMsg += tr("；新加 %1（去「③ 产品 Mark」训）").arg(lstAdded.join(tr("、")));
    strMsg += tr("（Ctrl+Z 撤回）");
    if (bWarn) strMsg += tr("；") + strApplied;   // 20261107 ZJH 告警照原话
    showMessage(strMsg, bWarn ? 2 : 1);           // 20261107 ZJH 干净成功 / 带告警
}

// 20261107 ZJH 用例口子：选对位方式下拉的一项（同用户点；灰着 / 自定义 / 没有 = 假）
bool AsmWizardPage::pickAlignModeUi(assembly::AsmAlignMode eMode) {
    if (!m_pAlignMode->isEnabled() || eMode == assembly::AsmAlignMode::Custom) return false;   // 20261107 ZJH 灰着 / 自定义选不上
    const int nIdx = m_pAlignMode->findData(static_cast<int>(eMode));   // 20261107 ZJH 那一项
    if (nIdx < 0) return false;                                         // 20261107 ZJH 没有
    m_pAlignMode->setCurrentIndex(nIdx);   // 20261107 ZJH 同用户选（下一拍才改）
    return true;
}

// 20261107 ZJH 用例口子：改 Mark 数（同用户敲完离开；灰着 / 越界 = 假）
bool AsmWizardPage::setMarkCountUi(int n) {
    if (!m_pMarkCount->isEnabled() || n < m_pMarkCount->minimum() || n > m_pMarkCount->maximum()) return false;   // 20261107 ZJH 灰着 / 越界
    m_pMarkCount->setValue(n);   // 20261107 ZJH 同用户改（下一拍才改）
    return true;
}

QString AsmWizardPage::alignModeText() const { return m_pAlignMode ? m_pAlignMode->currentText() : QString(); }   // 20261107 ZJH 下拉此刻显示的
int AsmWizardPage::markCountUi() const { return m_pMarkCount ? m_pMarkCount->value() : 0; }                       // 20261107 ZJH 数框此刻的值
QString AsmWizardPage::alignNoteText() const { return m_pAlignNote ? m_pAlignNote->chipText() : QString(); }      // 20261107 ZJH 方式旁那一句

// 20261031 ZJH 模板芯片按草稿摆：按下态、能不能点、悬停说明（程序化摆，不发 toggled）
void AsmWizardPage::syncTemplateChips() {
    const QString strTpl = m_model.templateId();   // 20261013 ZJH guide / place / pick
    const QVector<assembly::AsmChoice> vecChoice = m_model.templateChoices();  // 20261031 ZJH 目录给的各芯片能不能选及原因
    for (QPushButton* b : m_vecTplBtn) {           // 20261031 ZJH 逐颗芯片摆
        const QString strId = b->property("choiceId").toString();              // 20261031 ZJH 这颗芯片代表的模板键
        const QSignalBlocker blk(b);               // 20261031 ZJH 摆的时候挡住它的信号，免得被当成用户点
        bool bOn = false;      // 20261013 ZJH 按下
        QString strTip;        // 20261013 ZJH 悬停说明
        // 20261013 ZJH Q9c 评审 B-M3：按着的那个核心说清楚再按一下会怎样（没按拾取弹不起；按着拾取 = 只拾取）
        const QString strCoreTail = m_model.def().hasPick() ? tr("\n再按一次弹起 = 只拾取") : tr("\n三个都不按不行：要只拾取先按下「拾取」");
        if (strId == QStringLiteral("guide")) {  // 20261031 ZJH 引导对位：核心模板之一
            bOn = strTpl == QStringLiteral("guide") && !m_model.isFeed();   // 20261026 ZJH P2-g4 上料定位时按下的是它
            strTip = tr("引导对位：平台带着对象对到目标（拍目标 / 拍对象 / 计算，可闭环）；与贴装二选一");      // 20261031 ZJH 引导对位的说明
            if (bOn) strTip += strCoreTail;      // 20261031 ZJH 按着的那个核心补一句再按会怎样
        } else if (strId == QStringLiteral("place")) {                      // 20261031 ZJH 贴装：与引导对位二选一的另一个核心
            bOn = strTpl == QStringLiteral("place");                        // 20261031 ZJH 草稿模板是贴装才按下
            // 20261031 ZJH 贴装的说明
            strTip = tr("贴装：机械手 / 吸嘴拿着零件放到目标上——上看相机拍零件、下看相机拍目标，「计算」一次给放置位姿（开环，不生成闭环段）；与引导对位二选一");
            if (bOn) strTip += strCoreTail;  // 20261031 ZJH 按着时补一句再按会怎样
        } else if (strId == QStringLiteral("pick")) {                       // 20261031 ZJH 拾取：可叠加在核心模板上
            bOn = m_model.def().hasPick();   // 20261031 ZJH 草稿里有拾取段就按下
            // 20261031 ZJH 只拾取时说明拾取关不掉，否则说明可叠加
            strTip = strTpl == QStringLiteral("pick") ? tr("只拾取：料盘相机找料、给抓取位姿（引导对位 / 贴装都没按，拾取关不掉）")
                                                      : tr("拾取：料盘相机找料、按示教给抓取位姿（动作 7 示教、8 拾取）；可叠在引导对位 / 贴装上");
        } else if (strId == QStringLiteral("recheck")) {  // 20261031 ZJH 复检：随草稿有没有复检段
            bOn = m_model.def().hasRecheck();  // 20261031 ZJH 草稿有复检段就按下
            strTip = tr("勾上 = 主干生成复检段（复检：贴完再拍对象、算残差）");  // 20261031 ZJH 复检的说明
        } else if (strId == QStringLiteral("feed")) {    // 20261031 ZJH 上料定位预设
            bOn = m_model.isFeed();   // 20261026 ZJH P2-g4
            strTip = tr("上料定位：固定上料相机一次拍，目标是设好的基准图像位置——一行「目标+对象」、开环、不复检（「③ 产品 Mark」里设基准）；再按一次换回目标 / 对象");  // 20261031 ZJH 上料定位的说明
        }
        b->setChecked(bOn);   // 20261031 ZJH 按下态照草稿
        bool bAvail = true;   // 20261013 ZJH 目录里能不能选（只拾取时复检灰）
        for (const assembly::AsmChoice& c : vecChoice) {  // 20261031 ZJH 在目录里找这颗芯片
            if (c.strId != strId) continue;               // 20261031 ZJH 不是这颗就跳过
            bAvail = c.bAvailable;                        // 20261031 ZJH 目录说能不能选
            if (!c.bAvailable) strTip = c.strWhyNot;      // 20261031 ZJH 不能选时悬停改说原因
        }
        b->setEnabled(bAvail);  // 20261031 ZJH 灰着 = 目录说不能选
        b->setToolTip(strTip);  // 20261031 ZJH 悬停说明（能选说作用，不能选说原因）
    }
}

// 20261031 ZJH 第 5 步「记抓取位」：经钩子读平台此刻位姿记成抓取位
void AsmWizardPage::onRecordGrip() {
    if (!m_hooks.fnRecordGrip) return;  // 20261031 ZJH 钩子没接上：什么都不做
    align::Axis3 axis;   // 20261013 ZJH 读到的位姿
    QString strErr;      // 20261031 ZJH 读不到时的原因
    if (!m_hooks.fnRecordGrip(m_model.createdName(), &axis, &strErr)) {  // 20261031 ZJH 读当前位姿，失败说原因
        setChip(m_pTeachWhy, tr("记不了抓取位：%1").arg(strErr), 3);            // 20261031 ZJH 错误级写在示教那一行
        return;          // 20261031 ZJH 没记成
    }
    setChip(m_pTeachWhy, tr("已记抓取位 (%1, %2, %3°)：移开机械手 / 平台，再点「示教」").arg(axis.dX, 0, 'f', 3).arg(axis.dY, 0, 'f', 3).arg(axis.dD, 0, 'f', 3), 0);  // 20261031 ZJH 记好了：报出位姿并提示下一步去示教
}

// 20261031 ZJH 第 5 步「拾取示教」：发动作 7，之后由轮询等它完成
void AsmWizardPage::onPickTeach() {
    if (refuseWhileGrabbing()) return;   // 20261104 ZJH P5-4 评审 M5：在拍时不开
    QString strErr;     // 20261031 ZJH 发不出去时的原因
    quint64 nReq = 0;   // 20261013 ZJH 请求号（按它认完成）
    if (!m_hooks.fnFire || !m_hooks.fnFire(m_model.createdName(), assembly::AsmAction::PickTeach, &nReq, &strErr)) {  // 20261031 ZJH 钩子没接上或产线拒了：说原因
        setChip(m_pTeachWhy, tr("示教没发出去：%1").arg(strErr), 3);  // 20261031 ZJH 错误级写在示教那一行
        return;         // 20261031 ZJH 不进忙态
    }
    m_nWaitReq = nReq;  // 20261031 ZJH 记下在等的请求号
    m_eBusy = Busy::Teach;  // 20261031 ZJH 轮询改等示教完成
    m_nSentMs = QDateTime::currentMSecsSinceEpoch();  // 20261031 ZJH 发出时刻，用来算超时
    setChip(m_pTeachWhy, tr("示教已发出：拍料、写槽…"), 0);      // 20261031 ZJH 告诉用户已发出
    refreshTeachGate();     // 20261031 ZJH 忙了，试跑门跟着灰
}

// 20261031 ZJH 示教轮询：等到完成或超时就收，结论写在示教那一行
void AsmWizardPage::onTeachTick() {
    const AsmStatusView v = m_hooks.fnStatus ? m_hooks.fnStatus(m_model.createdName()) : AsmStatusView();  // 20261031 ZJH 取装配工位此刻的状态（钩子没接上按空状态）
    const bool bDone = v.last.nReqId == m_nWaitReq && !v.bBusy;                                   // 20261013 ZJH 这一发完成了
    const bool bTimeout = QDateTime::currentMSecsSinceEpoch() - m_nSentMs > kTrialTimeoutMs;      // 20261013 ZJH 超时
    if (!bDone && !bTimeout) return;  // 20261031 ZJH 没完成也没超时：接着等
    m_eBusy = Busy::None;             // 20261031 ZJH 不再等
    if (!bDone) setChip(m_pTeachWhy, tr("示教 30 秒没回"), 3);                  // 20261031 ZJH 超时
    else if (v.last.bOk) setChip(m_pTeachWhy, tr("示教好了：点「拾取」看抓取位姿"), 1);   // 20261013 ZJH Q9c 评审 B-I2：原来叫人发试跑（引导 / 贴装的试跑不跑拾取）
    else setChip(m_pTeachWhy, tr("示教没成：%1").arg(v.last.strErr), 3);        // 20261031 ZJH 完成了但没成：带上原因
    refreshTeachGate();  // 20261031 ZJH 忙态清了，试跑门重算
}

// 20261031 ZJH 第 5 步「拾取」：发动作 8，示教完看抓取位姿
void AsmWizardPage::onPickTry() {
    if (refuseWhileGrabbing()) return;   // 20261104 ZJH P5-4 评审 M5：在拍时不开
    QString strErr;     // 20261031 ZJH 发不出去时的原因
    quint64 nReq = 0;   // 20261013 ZJH 请求号（按它认完成）
    if (!m_hooks.fnFire || !m_hooks.fnFire(m_model.createdName(), assembly::AsmAction::Pick, &nReq, &strErr)) {  // 20261031 ZJH 钩子没接上或产线拒了：说原因
        setChip(m_pTeachWhy, tr("拾取没发出去：%1").arg(strErr), 3);  // 20261031 ZJH 错误级写在示教那一行
        return;         // 20261031 ZJH 不进忙态
    }
    m_nWaitReq = nReq;  // 20261031 ZJH 记下在等的请求号
    m_eBusy = Busy::PickTry;  // 20261031 ZJH 轮询改等拾取完成
    m_nSentMs = QDateTime::currentMSecsSinceEpoch();  // 20261031 ZJH 发出时刻，用来算超时
    setChip(m_pTeachWhy, tr("拾取已发出：拍料、求抓取位姿…"), 0);   // 20261031 ZJH 告诉用户已发出
    refreshTeachGate();       // 20261031 ZJH 忙了，试跑门跟着灰
}

// 20261031 ZJH 拾取轮询：等到完成或超时就收，成了报出抓取位姿与料偏差
void AsmWizardPage::onPickTryTick() {
    const AsmStatusView v = m_hooks.fnStatus ? m_hooks.fnStatus(m_model.createdName()) : AsmStatusView();  // 20261031 ZJH 取装配工位此刻的状态（钩子没接上按空状态）
    const bool bDone = v.last.nReqId == m_nWaitReq && !v.bBusy;                                   // 20261013 ZJH 这一发完成了
    const bool bTimeout = QDateTime::currentMSecsSinceEpoch() - m_nSentMs > kTrialTimeoutMs;      // 20261013 ZJH 超时
    if (!bDone && !bTimeout) return;  // 20261031 ZJH 没完成也没超时：接着等
    m_eBusy = Busy::None;             // 20261031 ZJH 不再等
    if (!bDone) {                     // 20261031 ZJH 超时
        setChip(m_pTeachWhy, tr("拾取 30 秒没回"), 3);  // 20261031 ZJH 错误级
    } else if (v.last.bOk && v.last.bHasAxis) {    // 20261031 ZJH 成了且带回了位姿
        // 20261013 ZJH 抓取位姿与料偏差（与回给 PLC / 机械手的同一组数）
        const align::Axis3& a = v.last.axisOut;    // 20261031 ZJH 回出去的抓取位姿
        QString str = tr("拾取好了：抓取位姿 (%1, %2, %3°)").arg(a.dX, 0, 'f', 3).arg(a.dY, 0, 'f', 3).arg(a.dD, 0, 'f', 3);  // 20261031 ZJH 成功那一句
        if (v.last.bHasDev) {                      // 20261031 ZJH 带了料偏差就接在后面
            str += tr(" · 料偏差 (%1, %2, %3°)").arg(v.last.poseDev.dX, 0, 'f', 3).arg(v.last.poseDev.dY, 0, 'f', 3).arg(v.last.poseDev.dDeg, 0, 'f', 3);  // 20261031 ZJH 料偏差三个数
        }
        setChip(m_pTeachWhy, str, 1);              // 20261031 ZJH 成功级
    } else {  // 20261031 ZJH 没成
        setChip(m_pTeachWhy, tr("拾取没成：%1").arg(v.last.strErr.isEmpty() ? assembly::errText(v.last.eErr) : v.last.strErr), 3);  // 20261031 ZJH 有文字原因用文字，没有就按错误码翻
    }
    refreshTeachGate();  // 20261031 ZJH 忙态清了，试跑门重算
}


// 20261031 ZJH 轮询（上屏时 200 ms 一次）：在等完成就等，否则刷当前步的门
void AsmWizardPage::onPoll() {
    if (!m_model.created()) return;  // 20261031 ZJH 还没建：没什么可等可刷
    // 20261106 ZJH 现场简化 P4：标定由 PLC 发——每拍看一眼它在不在跑、有没有新结局（不在 ② 也看：结局写提示行、标定表下回进 ② 就是新的）
    if (m_hooks.fnStatus) {
        const AsmStatusView v = m_hooks.fnStatus(m_model.createdName());   // 20261106 ZJH 此刻的状态
        m_bCalibRunning = v.bBusy && (v.lstLive.contains(assembly::trunk::kCalibWalk) || v.lstLive.contains(assembly::trunk::kCalibSolve)
                                      || v.lstLive.contains(assembly::trunk::kCalibSave));   // 20261106 ZJH 这一轮跑的是标定段
        pollCalibOutcome(v);   // 20261106 ZJH 有新结局就说、刷表
        // 20261106 ZJH 现场简化 P6：产线在跑、接了停线钩子才露「停线并拍」（在停时照露、灰着）
        const bool bShowStop = static_cast<bool>(m_hooks.fnStopLine) && (v.bLineRunning || m_bStoppingForGrab);
        if (m_pStopGrab->isHidden() == bShowStop) m_pStopGrab->setVisible(bShowStop);
    }
    syncCardsBusy();                 // 20261104 ZJH P5-2 评审 4：忙态变了（调优 / 标定 / 示教开始或结束）两排卡的「训练」跟上
    // 20261011 ZJH 在等完成就等；否则第 2 / 3 / 4 步刷门（产线可能刚启动）
    switch (m_eBusy) {
    case Busy::Tune: break;   // 20261012 ZJH Q5 评审：一键调优在跑——交回时自己刷门，轮询不碰
    case Busy::Teach: onTeachTick(); break;   // 20261013 ZJH Q9c-T6 拾取示教
    case Busy::PickTry: onPickTryTick(); break;   // 20261013 ZJH Q9c 评审 B-I2 拾取
    case Busy::None:             // 20261031 ZJH 没在等：按当前步刷门
        if (m_eStep == AsmStep::Calib) refreshCalibGate();  // 20261031 ZJH ②：标定门
        if (m_eStep == AsmStep::Mark) {                     // 20261031 ZJH ③：一键调优的门与基准行
            refreshTuneGate();   // 20261026 ZJH P2-f2c 评审次要 6：一键调优在产品 Mark 那一步（原来借试跑门一起刷）
            syncRefRows();       // 20261026 ZJH P2-g3 基准行的字（试跑 / 生产拍了新的一件、设了基准）
        }
        if (m_eStep == AsmStep::Loop) refreshTeachGate();   // 20261026 ZJH ④：示教一行
        break;
    }
    // 20261103 ZJH P5：每 1 s 算一次轻的事实（拍到没有、最近一次计算、基准）——产线一拍、PLC 一触发，步骤条就跟上
    if (++m_nPollTicks >= kFactsEveryTicks) {
        m_nPollTicks = 0;        // 20261103 ZJH 重新数
        computeFacts(false);     // 20261103 ZJH 只算轻的（训没训、标没标用上回问到的）
        syncStrip();             // 20261103 ZJH 步骤条、主干卡跟上
        if (m_eStep == AsmStep::Shots) m_pShotCards->refreshThumbs();    // 20261104 ZJH P5-4 ① 的卡（产线拍了、别处钉了调机图）
        if (m_eStep == AsmStep::Calib) m_pCalibCards->refreshThumbs();   // 20261104 ZJH P5-2 ② 的卡换上最近一帧（20261104 ZJH P5-4：与拍的那张取新的）
        if (m_eStep == AsmStep::Mark) m_pMarkCards->refreshThumbs();     // 20261104 ZJH P5-2 ③ 的卡换上最近一帧（同上）
    }
}

// 20261031 ZJH 提示行写字上色，同时发给宿主进底栏
void AsmWizardPage::showMessage(const QString& strText, int nLevel) {
    setChip(m_pMsg, strText, nLevel);  // 20261031 ZJH 页面上的提示行
    emit pageMessage(strText, nLevel);  // 20261031 ZJH 宿主转到底栏
}

// 20261031 ZJH 上屏：标定来源的 Mark 重问一次、起轮询
void AsmWizardPage::showEvent(QShowEvent* pEvent) {
    QWidget::showEvent(pEvent);  // 20261031 ZJH 先交给基类
    m_bUntrainedDirty = true;   // 20261023 ZJH P2-f1 露面：标定来源的 Mark 重问一次
    m_pPoll->start();   // 20261011 ZJH 上屏：轮询
    // 20261104 ZJH 评审 3：露面（从模板页 / 别的子页回来）重问一次训没训、标没标——推到下一拍（正在摆布局），同一拍露几次只算一回
    if (!m_bShowRefreshQueued) {
        m_bShowRefreshQueued = true;
        QTimer::singleShot(0, this, [this] {
            m_bShowRefreshQueued = false;                        // 20261104 ZJH 这一拍到了
            if (isVisible() && m_model.created()) refreshFacts();   // 20261104 ZJH 还露着、还对着工位才算
        });
    }
}

// 20261031 ZJH 下屏：停轮询
void AsmWizardPage::hideEvent(QHideEvent* pEvent) {
    QWidget::hideEvent(pEvent);  // 20261031 ZJH 先交给基类
    m_pPoll->stop();    // 20261011 ZJH 下屏：停（在等的完成记着，回来接着等）
}

// ============================================================================
// 用例与截图夹具
// ============================================================================

// 20261031 ZJH 用例口子：拖位置数滑块
bool AsmWizardPage::setPositionCountUi(int n) {
    if (!m_pCount->isEnabled()) return false;                        // 20261031 ZJH 滑块灰着（没权限时整页禁用）就拖不了
    m_pCount->setValue(n);   // 20261011 ZJH 与拖滑块同一条路
    return m_model.positionCount() == std::clamp(n, 1, assembly::kAsmMaxPositions);  // 20261031 ZJH 返回真 = 草稿位置数是钳到范围里的那个数
}

// 20261031 ZJH 用例口子：点某个运控平台按钮
bool AsmWizardPage::pressPlatformUi(const QString& strId) {
    for (QPushButton* b : m_vecPlatBtn) {    // 20261031 ZJH 在平台按钮里找这一颗
        if (b->property("choiceId").toString() != strId) continue;  // 20261031 ZJH 不是这颗就跳过
        if (!b->isEnabled()) return false;   // 20261011 ZJH 灰着的点不了
        b->click();                          // 20261011 ZJH 与用户点同一条路
        return m_model.platformId() == strId;                       // 20261031 ZJH 返回真 = 草稿的平台已换成它
    }
    return false;  // 20261031 ZJH 没有这个平台
}

// 20261031 ZJH 用例口子：选 UVW 构型下拉
bool AsmWizardPage::setUvwLayoutUi(align::UvwLayout eLayout) {
    if (!m_pUvwBox->isVisible()) return false;  // 20261031 ZJH 不是 UVW：参数区藏着
    const int nIdx = m_pUvwLayout->findData(static_cast<int>(eLayout));  // 20261031 ZJH 下拉数据是构型枚举值
    if (nIdx < 0) return false;            // 20261031 ZJH 没有这种构型
    m_pUvwLayout->setCurrentIndex(nIdx);   // 20261011 ZJH 与选下拉同一条路
    return m_model.def().stage.uvw.eLayout == eLayout;                   // 20261031 ZJH 返回真 = 草稿的构型已是它
}

// 20261031 ZJH 用例口子：改 UVW 某根轴的连接点 x、y
bool AsmWizardPage::setUvwAxisUi(int nAxis, double dX, double dY) {
    if (!m_pUvwBox->isVisible() || nAxis < 0 || nAxis >= align::stageAxisCount(m_model.def().stage)) return false;  // 20261031 ZJH 参数区藏着或轴号越界
    m_pUvwAxisX[nAxis]->setValue(dX);   // 20261011 ZJH 与在框里改数同一条路
    m_pUvwAxisY[nAxis]->setValue(dY);   // 20261031 ZJH 再改 y
    const align::Vec2 v = m_model.def().stage.uvw.arrAxis[static_cast<std::size_t>(nAxis)].vLink;                   // 20261031 ZJH 草稿里这根轴的连接点
    return v.dX == m_pUvwAxisX[nAxis]->value() && v.dY == m_pUvwAxisY[nAxis]->value();  // 20261031 ZJH 返回真 = 草稿与两个框一致
}

// 20261031 ZJH 用例口子：UVW 数值框里有没有哪个每敲一个键就算一次改动
bool AsmWizardPage::uvwSpinsTrackKeys() const {
    bool b = m_pUvwMaxDeg && m_pUvwMaxDeg->keyboardTracking();   // 20261012 ZJH 允许转角
    for (int a = 0; a < align::kStageAxisMax; ++a) {             // 20261031 ZJH 逐根轴看连接点 x、y 两个框
        b = b || (m_pUvwAxisX[a] && m_pUvwAxisX[a]->keyboardTracking()) || (m_pUvwAxisY[a] && m_pUvwAxisY[a]->keyboardTracking());   // 20261012 ZJH 连接点
    }
    return b;   // 20261012 ZJH 有一个就算
}

bool AsmWizardPage::uvwBoxVisible() const { return m_pUvwBox->isVisible(); }       // 20261031 ZJH UVW 参数区露着没有

bool AsmWizardPage::robotBoxVisible() const { return m_pRobotBox->isVisible(); }   // 20261012 ZJH Q9a-T1

// 20261031 ZJH 用例口子：改机械手基座 X、Y
bool AsmWizardPage::setRobotBaseUi(double dX, double dY) {
    if (!m_pRobotBox->isVisible()) return false;   // 20261012 ZJH 不是机械手：没有这一区
    m_pRobotBaseX->setValue(dX);                   // 20261012 ZJH 与在框里改数同一条路
    m_pRobotBaseY->setValue(dY);                   // 20261031 ZJH 再改 Y
    const align::Vec2 v = m_model.def().stage.robot.vBase;   // 20261012 ZJH 写进草稿的
    return v.dX == m_pRobotBaseX->value() && v.dY == m_pRobotBaseY->value();  // 20261031 ZJH 返回真 = 草稿与两个框一致
}

// 20261031 ZJH 用例口子：改机械手工作范围内、外半径
bool AsmWizardPage::setRobotRangeUi(double dRMin, double dRMax) {
    if (!m_pRobotBox->isVisible()) return false;   // 20261012 ZJH 不是机械手：没有这一区
    m_pRobotRMax->setValue(dRMax);                 // 20261012 ZJH 先外后内（与用户先放大外圈同一顺序）
    m_pRobotRMin->setValue(dRMin);                 // 20261031 ZJH 再改内半径
    const align::RobotParam& r = m_model.def().stage.robot;   // 20261012 ZJH 写进草稿的
    return r.dRMin == m_pRobotRMin->value() && r.dRMax == m_pRobotRMax->value();  // 20261031 ZJH 返回真 = 草稿与两个框一致
}

// 20261031 ZJH 用例口子：照用户选下拉那条路换运动输出，灰着的项点不了
bool AsmWizardPage::pickMotionUi(const QString& strId) {
    const int nIdx = m_pMotion->findData(strId);   // 20261012 ZJH Q9a-T3 这一项
    if (nIdx < 0) return false;                    // 20261031 ZJH 没有这一项
    if (auto* pModel = qobject_cast<QStandardItemModel*>(m_pMotion->model())) {                      // 20261031 ZJH 下拉的模型是标准项模型时才看得出项灰没灰
        if (QStandardItem* pItem = pModel->item(nIdx); pItem && !pItem->isEnabled()) return false;   // 20261012 ZJH 灰着：点不了
    }
    m_pMotion->setCurrentIndex(nIdx);   // 20261012 ZJH 与用户选下拉同一条路（选中 + activated）
    emit m_pMotion->activated(nIdx);    // 20261031 ZJH 程序化选中不发 activated，补发一次走用户选的那条槽
    return m_model.motionId() == strId;  // 20261031 ZJH 返回真 = 草稿的运动输出已换成它
}

// 20261031 ZJH 用例口子：运动通道下拉此刻的全部项（藏着时为空）
QStringList AsmWizardPage::motionChannelItems() const {
    QStringList lst;   // 20261012 ZJH Q9a-T3 运动通道下拉的项
    if (m_pMotionChannel->isHidden()) return lst;  // 20261031 ZJH 通道下拉藏着（这种输出不用通道）：交回空表
    for (int i = 0; i < m_pMotionChannel->count(); ++i) lst << m_pMotionChannel->itemText(i);  // 20261031 ZJH 逐项取显示文字
    return lst;        // 20261031 ZJH 交回各项文字
}

bool AsmWizardPage::robotProtoVisible() const { return !m_pRobotProtoBox->isHidden(); }   // 20261012 ZJH Q9a-T3

// 20261031 ZJH 用例口子：照用户选下拉那条路选一条运动通道，返回草稿是否记成了它
bool AsmWizardPage::pickMotionChannelUi(const QString& strName) {
    const int nIdx = m_pMotionChannel->findText(strName);   // 20261012 ZJH Q9a-T4 这一项
    if (nIdx < 0 || m_pMotionChannel->isHidden()) return false;  // 20261031 ZJH 没有这一项或下拉藏着：选不了
    m_pMotionChannel->setCurrentIndex(nIdx);   // 20261012 ZJH 与用户选下拉同一条路
    emit m_pMotionChannel->activated(nIdx);    // 20261031 ZJH 补发 activated，走用户选的那条槽
    // 20261014 ZJH Q11b-T4 运动插件选的是运动设备（另一个字段）
    return (m_model.motionId() == QStringLiteral("plugin") ? m_model.def().motion.strDevice : m_model.def().motion.strChannel) == strName;
}

// 20261031 ZJH 用例口子：选相机同步方式（软触发并行 / IO 硬触发同步），灰着的项选不了
bool AsmWizardPage::pickSyncUi(const QString& strId) {
    const int nIdx = m_pSync->findData(strId);   // 20261013 ZJH Q10a-T6 这一项
    if (nIdx < 0) return false;                  // 20261031 ZJH 没有这一项
    if (auto* pModel = qobject_cast<QStandardItemModel*>(m_pSync->model())) {                        // 20261031 ZJH 标准项模型才看得出项灰没灰
        if (QStandardItem* pItem = pModel->item(nIdx); pItem && !pItem->isEnabled()) return false;   // 20261013 ZJH 灰着
    }
    m_pSync->setCurrentIndex(nIdx);  // 20261031 ZJH 选中这一项（不发 activated）
    onSyncEdited();                  // 20261031 ZJH 直接走改了同步一行的那条路，写进草稿
    return m_model.syncId() == strId;  // 20261031 ZJH 返回真 = 草稿的同步方式已是它
}

// 20261031 ZJH 用例口子：先选拍照阶段、再选它用的采集序列，任一步选不了返回假
bool AsmWizardPage::pickAcqUi(assembly::AsmShot eShot, const QString& strId) {
    if (!m_pAcqSeq->isEnabled()) return false;                                   // 20261014 ZJH Q10c-T4 整行灰（硬触发同步）
    const int nShot = m_pAcqShot->findData(QString::number(static_cast<int>(eShot)));   // 20261014 ZJH 这个阶段
    if (nShot < 0) return false;  // 20261031 ZJH 工段里没有这个阶段
    m_pAcqShot->setCurrentIndex(nShot);  // 20261031 ZJH 阶段下拉换到它
    syncAcqRow();                                                                // 20261014 ZJH 序列下拉跟着阶段
    const int nIdx = m_pAcqSeq->findData(strId);                                 // 20261014 ZJH 这条序列
    if (nIdx < 0) return false;          // 20261031 ZJH 序列下拉里没有这一条
    if (auto* pModel = qobject_cast<QStandardItemModel*>(m_pAcqSeq->model())) {                      // 20261031 ZJH 标准项模型才看得出项灰没灰
        if (QStandardItem* pItem = pModel->item(nIdx); pItem && !pItem->isEnabled()) return false;   // 20261014 ZJH 灰着
    }
    m_pAcqSeq->setCurrentIndex(nIdx);  // 20261031 ZJH 选中这条序列
    onAcqEdited();                     // 20261031 ZJH 与用户选了序列同一条路，写进草稿
    return m_model.acqSequenceId(eShot) == strId;  // 20261031 ZJH 返回真 = 草稿里这个阶段已用这条序列
}

QString AsmWizardPage::acqNoteText() const { return m_pAcqNote ? m_pAcqNote->toolTip() : QString(); }   // 20261014 ZJH Q10c-T4 全文在悬停里
bool AsmWizardPage::acqRowEnabled() const { return m_pAcqSeq && m_pAcqSeq->isEnabled(); }              // 20261014 ZJH Q10c-T4

// 20261031 ZJH 用例口子：在同步线的设备、线号、脉宽三格里改，藏着返回假
bool AsmWizardPage::setSyncFieldsUi(const QString& strDevice, int nLine, int nPulseMs) {
    if (m_pSyncFields->isHidden()) return false;   // 20261013 ZJH 藏着（不是硬触发同步）
    const int nDev = m_pSyncDev->findText(strDevice);  // 20261031 ZJH 设备下拉里找这台
    if (nDev < 0) return false;                        // 20261031 ZJH 没有这台设备
    m_pSyncDev->setCurrentIndex(nDev);                 // 20261031 ZJH 选中这台设备
    m_pSyncLine->setValue(nLine);     // 20261013 ZJH valueChanged → onSyncEdited
    m_pSyncPulse->setValue(nPulseMs);                  // 20261031 ZJH 改脉宽（同样经 valueChanged 提交）
    onSyncEdited();                   // 20261013 ZJH 设备换了（setCurrentIndex 不发 activated）
    return true;                      // 20261031 ZJH 三格都摆过了
}

bool AsmWizardPage::syncFieldsVisible() const { return !m_pSyncFields->isHidden(); }   // 20261013 ZJH Q10a-T6

// 20261031 ZJH 用例口子：照用户选下拉那条路换触发来源，灰着的项点不了
bool AsmWizardPage::pickTriggerUi(const QString& strId) {
    const int nIdx = m_pTrigger->findData(strId);   // 20261012 ZJH Q9a-T4 这一项
    if (nIdx < 0) return false;                     // 20261031 ZJH 没有这一项
    if (auto* pModel = qobject_cast<QStandardItemModel*>(m_pTrigger->model())) {                     // 20261031 ZJH 标准项模型才看得出项灰没灰
        if (QStandardItem* pItem = pModel->item(nIdx); pItem && !pItem->isEnabled()) return false;   // 20261012 ZJH 灰着：点不了
    }
    m_pTrigger->setCurrentIndex(nIdx);   // 20261012 ZJH 与用户选下拉同一条路
    emit m_pTrigger->activated(nIdx);    // 20261031 ZJH 补发 activated，走用户选的那条槽
    return m_model.triggerId() == strId;  // 20261031 ZJH 返回真 = 草稿的触发来源已换成它
}

// 20261031 ZJH 用例口子：触发通道下拉此刻的全部项（藏着时为空）
QStringList AsmWizardPage::triggerChannelItems() const {
    QStringList lst;   // 20261012 ZJH Q9a-T4 触发通道下拉的项
    if (m_pTrigChannel->isHidden()) return lst;  // 20261031 ZJH 通道下拉藏着：交回空表
    for (int i = 0; i < m_pTrigChannel->count(); ++i) lst << m_pTrigChannel->itemText(i);  // 20261031 ZJH 逐项取显示文字
    return lst;        // 20261031 ZJH 交回各项文字
}

// 20261031 ZJH 用例口子：选一条触发通道，按当前来源核草稿里对应的那个字段
bool AsmWizardPage::pickTriggerChannelUi(const QString& strName) {
    const int nIdx = m_pTrigChannel->findText(strName);   // 20261012 ZJH Q9a-T4 这一项
    if (nIdx < 0 || m_pTrigChannel->isHidden()) return false;  // 20261031 ZJH 没有这一项或下拉藏着：选不了
    m_pTrigChannel->setCurrentIndex(nIdx);   // 20261012 ZJH 与用户选下拉同一条路
    emit m_pTrigChannel->activated(nIdx);    // 20261031 ZJH 补发 activated，走用户选的那条槽
    // 20261012 ZJH Q9a 评审 B-M12：按当前来源只比那一个字段（原来两个字段任一相等就算，PLC 与机器人请求分不清）
    // 20261018 ZJH Q13e-T5 数字 I/O 比设备名
    const QString strId = m_model.triggerId();   // 20261018 ZJH 此刻的触发来源
    if (strId == QStringLiteral("io")) return m_model.def().io.strDevice == strName;   // 20261018 ZJH 返回真 = 草稿里的设备就是选的那台
    // 20261018 ZJH 机器人请求比文本通道，PLC 比字读写通道
    return strId == QStringLiteral("robot") ? m_model.def().robotReq.strChannel == strName : m_model.def().plc.strChannel == strName;
}

// 20261018 ZJH 数字 I/O 一行露着没有（用例核）
bool AsmWizardPage::ioLinesVisible() const { return !m_pIoBox->isHidden(); }   // 20261018 ZJH Q13e-T5

// 20261018 ZJH Q13e-T5 照用户改格子那条路写数字 I/O 一整行（见头文件）：藏着返回假，写完按草稿核
bool AsmWizardPage::setIoLinesUi(int nIn, int nAction, int nBusy, int nDone, int nOk, int nNg) {
    if (m_pIoBox->isHidden()) return false;   // 20261018 ZJH Q13e-T5 不是数字 I/O：没有这一行
    const int nIdx = m_pIoAction->findData(QString::number(nAction));   // 20261018 ZJH 动作那一项
    if (nIdx < 0) return false;   // 20261018 ZJH 目录里没有这个动作：写不了
    {
        const bool bWas = m_bSyncing;   // 20261018 ZJH 先把六格都摆好（中途不提交半行）
        m_bSyncing = true;                    // 20261018 ZJH 挡住每格的 valueChanged（不逐格提交）
        m_pIoIn->setValue(nIn);               // 20261018 ZJH 输入线
        m_pIoAction->setCurrentIndex(nIdx);   // 20261018 ZJH 动作
        m_pIoBusy->setValue(nBusy);           // 20261018 ZJH 忙
        m_pIoDone->setValue(nDone);           // 20261018 ZJH 完成
        m_pIoOk->setValue(nOk);               // 20261018 ZJH OK
        m_pIoNg->setValue(nNg);               // 20261018 ZJH NG
        m_bSyncing = bWas;                    // 20261018 ZJH 还原
    }
    onIoEdited();   // 20261018 ZJH 与用户改完一格同一条路：整行交模型
    const assembly::AsmIoDef& io = m_model.def().io;   // 20261018 ZJH 核草稿
    const assembly::AsmIoAction first = io.vecActions.value(0);   // 20261018 ZJH 草稿里的第一根动作线
    // 20261018 ZJH 返回真 = 六格都进了草稿（被模型拒了就对不上）
    return first.nLine == nIn && first.nAction == nAction && io.nBusy == nBusy && io.nDone == nDone && io.nOk == nOk && io.nNg == nNg;
}

bool AsmWizardPage::robotReqNoteVisible() const { return !m_pReqNote->isHidden(); }   // 20261012 ZJH Q9a-T4
QString AsmWizardPage::robotReqNoteText() const { return m_pReqNote->tip(); }            // 20261013 ZJH Q9c 评审 B-M1（20261028 ZJH P3-h：说明在 ⓘ 的提示里）

// 20261031 ZJH 用例口子：在 MOVE 模板框里改字并回车
bool AsmWizardPage::setRobotMoveUi(const QString& strTemplate) {
    if (m_pRobotProtoBox->isHidden()) return false;   // 20261012 ZJH Q9a-T3 不走机械手：没有这一区
    m_pRobotMove->setText(strTemplate);                // 20261012 ZJH 与打字 + 回车同一条路
    emit m_pRobotMove->editingFinished();              // 20261031 ZJH 程序化 setText 不发 editingFinished，补发一次走提交那条槽
    return m_model.def().motion.robot.strMove == strTemplate.trimmed();  // 20261031 ZJH 返回真 = 草稿里的模板（去首尾空白）就是它
}

// 20261031 ZJH 用例口子：选到位方式（等到位行 / 轮询到位）
bool AsmWizardPage::setRobotWaitUi(bool bWaitDone) {
    if (m_pRobotProtoBox->isHidden()) return false;   // 20261012 ZJH Q9a-T3
    const int nIdx = m_pRobotWait->findData(bWaitDone);  // 20261031 ZJH 下拉数据就是「等不等到位行」
    if (nIdx < 0) return false;            // 20261031 ZJH 没有这一项
    m_pRobotWait->setCurrentIndex(nIdx);   // 20261012 ZJH 与选下拉同一条路
    emit m_pRobotWait->activated(nIdx);    // 20261031 ZJH 补发 activated，走用户选的那条槽
    return m_model.def().motion.robot.bWaitDone == bWaitDone;  // 20261031 ZJH 返回真 = 草稿里的到位方式已是它
}

// 20261031 ZJH 用例口子：点一颗轴向按钮（0 X、1 Y、2 第三根）
bool AsmWizardPage::pressSignUi(int nAxis) {
    if (nAxis < 0 || nAxis >= 3 || !m_pSignBtn[nAxis]->isVisible() || !m_pSignBtn[nAxis]->isEnabled()) return false;   // 20261012 ZJH 藏着 / 灰着点不了
    m_pSignBtn[nAxis]->click();   // 20261012 ZJH Q9a 评审 B-T2：与用户点同一条路
    return true;                  // 20261031 ZJH 点到了
}

// 20261031 ZJH 用例口子：某颗轴向按钮上的字
QString AsmWizardPage::signButtonText(int nAxis) const {
    if (nAxis < 0 || nAxis >= 3 || !m_pSignBtn[nAxis]->isVisible()) return QString();  // 20261031 ZJH 下标越界或按钮藏着：交回空
    return m_pSignBtn[nAxis]->text();  // 20261031 ZJH 按钮上的字（轴名与方向）
}

// 20261031 ZJH 用例口子：勾 / 取消第 2 步「闭环对位」
bool AsmWizardPage::setLoopUi(bool bOn) {
    if (!m_pLoop->isEnabled()) return false;  // 20261031 ZJH 灰着点不了
    m_pLoop->setChecked(bOn);   // 20261011 ZJH 与点勾选同一条路
    return m_model.def().sections.bLoop == bOn;  // 20261031 ZJH 返回真 = 草稿的闭环工段开关已跟上
}

// 20261103 ZJH P5 用例口子：勾 / 取消第 ④ 步「复检」
bool AsmWizardPage::setRecheckUi(bool bOn) {
    if (!m_pRecheck->isEnabled()) return false;  // 20261103 ZJH 灰着点不了（只拾取）
    m_pRecheck->setChecked(bOn);   // 20261103 ZJH 与点勾选同一条路
    return m_model.def().sections.bRecheck == bOn;  // 20261103 ZJH 返回真 = 草稿的复检段已跟上
}

// 20261103 ZJH P5 用例口子：⑥ 那一句、精度体检
QString AsmWizardPage::runReadyText() const { return m_pRunReady ? m_pRunReady->chipText() : QString(); }
bool AsmWizardPage::pressPrecision() {
    if (!m_pPrecision || !m_pPrecision->isEnabled()) return false;   // 20261103 ZJH 灰着按不了
    m_pPrecision->click();   // 20261103 ZJH 与用户点同一条路
    return true;             // 20261103 ZJH 按到了
}

QString AsmWizardPage::problemText() const { return m_pProblem->isHidden() ? QString() : m_pProblem->chipText(); }  // 20261103 ZJH 原因行的字（藏着 = 没问题，交回空）
QString AsmWizardPage::messageText() const { return m_pMsg->chipText(); }      // 20261031 ZJH 页面提示行的字
bool AsmWizardPage::calibReady() const { return m_bCalibReady; }                     // 20261106 ZJH 现场简化 P4 PLC 发标定的前提都齐了
QString AsmWizardPage::calibStatusText() const { return m_pCalibWhy->chipText(); }   // 20261106 ZJH 现场简化 P4 ② 状态行

// 20261106 ZJH 用例口子：改走位步长框（与用户敲完离开同一条路）
bool AsmWizardPage::setCalibStepUi(int nAxis, double dValue) {
    if (nAxis < 0 || nAxis > 2 || !m_arrStepSpin[nAxis]->isEnabled()) return false;   // 20261106 ZJH 越界 / 灰着
    m_arrStepSpin[nAxis]->setValue(dValue);   // 20261106 ZJH 超范围被钳
    return qFuzzyCompare(m_arrStepSpin[nAxis]->value(), dValue);   // 20261106 ZJH 真 = 没被钳
}

// 20261106 ZJH 用例口子：走位步长框此刻的值
double AsmWizardPage::calibStepUi(int nAxis) const { return (nAxis < 0 || nAxis > 2) ? 0.0 : m_arrStepSpin[nAxis]->value(); }

// 20261106 ZJH 用例口子：改 PLC 整数倍率框
bool AsmWizardPage::setPlcIntExpUi(int nExp) {
    m_pIntExp->setValue(nExp);              // 20261106 ZJH 超范围被钳
    return m_pIntExp->value() == nExp;      // 20261106 ZJH 真 = 没被钳
}

QString AsmWizardPage::plcIntExpHint() const { return m_pIntExpHint->text(); }   // 20261106 ZJH 倍率旁的换算提示

// 20261031 ZJH 用例口子：标定表逐行「标题 | 状态」
QStringList AsmWizardPage::calibRowTexts() const {
    QStringList lst;   // 20261011 ZJH 逐行「标题 | 状态」
    for (int i = 0; i < m_pCalib->rowCount(); ++i) {  // 20261031 ZJH 逐行读表
        const QTableWidgetItem* pT = m_pCalib->item(i, 0);  // 20261031 ZJH 第 0 列：标题
        const QTableWidgetItem* pS = m_pCalib->item(i, 1);  // 20261031 ZJH 第 1 列：状态
        lst << QStringLiteral("%1 | %2").arg(pT ? pT->text() : QString(), pS ? pS->text() : QString());  // 20261031 ZJH 拼成一行，格子为空按空串
    }
    return lst;  // 20261031 ZJH 交回各行
}

bool AsmWizardPage::autoTuneEnabled() const { return m_pAutoTune->isEnabled(); }      // 20261031 ZJH 「一键调优」亮没亮
// 20261031 ZJH 用例口子：按「一键调优」
bool AsmWizardPage::pressAutoTune() {
    if (!m_pAutoTune->isEnabled() || !m_pAutoTune->isVisibleTo(this)) return false;   // 20261012 ZJH 灰着 / 不在第 4 步
    m_pAutoTune->click();   // 20261012 ZJH 与用户点同一条路
    return true;            // 20261031 ZJH 按到了
}
QString AsmWizardPage::autoTuneResultText() const { return m_pAutoTuneResult->text(); }  // 20261031 ZJH 按完之后按钮下面那段汇总

// 20261031 ZJH 第 4 步「一键调优」：经钩子异步调，跑完从 onAutoTuneDone 回来写汇总
void AsmWizardPage::onAutoTune() {
    if (refuseWhileGrabbing()) return;   // 20261104 ZJH P5-4 评审 M5：在拍时不开
    refreshTuneGate();   // 20261012 ZJH Q5 评审 B-8：发之前再核一次（此刻忙了就不发）
    if (!m_pAutoTune->isEnabled() || !m_hooks.fnAutoTune || !m_model.created()) return;   // 20261012 ZJH 没接上 / 没建 / 忙（按钮本来就灰着，兜底）
    const QString strAsm = stationName();   // 20261012 ZJH 调哪个装配工位（交回时核对还是不是它）
    QPointer<AsmWizardPage> pSelf(this);    // 20261012 ZJH 交回时页面可能已经没了
    QString strErr;  // 20261031 ZJH 钩子没起动时的原因
    // 20261012 ZJH Q5 评审 A-4 / A-5：组合根在专用执行器上把各工位按最近一帧试跑一轮，跑完回来调、写方案，再交回汇总
    const bool bStarted = m_hooks.fnAutoTune(strAsm, [pSelf, strAsm](const assembly::AsmAutoTuneReport& rDone) {
        if (pSelf) pSelf->onAutoTuneDone(strAsm, rDone);  // 20261031 ZJH 页面还在才交回
    }, &strErr);  // 20261031 ZJH 末参数接收没起动的原因
    if (!bStarted) {  // 20261031 ZJH 钩子没起动：说原因，不进忙态
        showMessage(tr("一键调优没开始：%1").arg(strErr), 3);     // 20261031 ZJH 错误级提示
        return;                    // 20261031 ZJH 不进忙态
    }
    m_eBusy = Busy::Tune;          // 20261012 ZJH 跑完之前：一键调优、试跑、标定、完成都灰着
    m_pAutoTuneResult->clear();    // 20261012 ZJH 上一次的汇总先撤掉
    m_pAutoTuneResult->hide();     // 20261031 ZJH 收起汇总区，跑完再露
    showMessage(tr("一键调优：各工位按最近一帧试跑一轮，再逐个调…"), 0);  // 20261031 ZJH 告诉用户正在跑
    refreshCalibGate();            // 20261031 ZJH 忙了，标定门跟着灰（20261104 ZJH P5-2 评审 4：两排 Mark 卡的「训练」也在这里跟着灰）
    refreshTeachGate();            // 20261012 ZJH 末尾顺带摆一键调优的门
}

// 20261031 ZJH 一键调优交回汇总：清忙态，属于眼前这个工位才写到按钮下面
void AsmWizardPage::onAutoTuneDone(const QString& strStation, const assembly::AsmAutoTuneReport& r) {
    if (m_eBusy == Busy::Tune) m_eBusy = Busy::None;   // 20261012 ZJH 不再等（新建 / 删除已把忙态清掉时不动）
    // 20261012 ZJH 跑的期间换成了别的工位（新建、删了）：汇总不属于眼前这个，不写到按钮下面
    if (!m_model.created() || stationName() != strStation) {
        refreshCalibGate();  // 20261031 ZJH 忙态清了，标定门重算
        refreshTeachGate();  // 20261031 ZJH 试跑门重算
        return;              // 20261031 ZJH 汇总不写
    }
    QStringList lst;   // 20261012 ZJH 汇总一句 + 逐个工具一行
    lst << assembly::asmAutoTuneSummary(r);  // 20261031 ZJH 第一行：调成 / 没调成的总数
    lst << r.lstLines;                       // 20261031 ZJH 其后逐个工具一行
    m_pAutoTuneResult->setText(lst.join(QLatin1Char('\n')));  // 20261031 ZJH 多行汇总写进按钮下面那段
    m_pAutoTuneResult->show();               // 20261031 ZJH 露出汇总区
    // 20261012 ZJH 页面提示行同步一句：有没调成的黄、调了的绿、什么都没动的普通
    showMessage(tr("一键调优：%1").arg(assembly::asmAutoTuneSummary(r)), r.nFailed > 0 ? 2 : (r.nTuned > 0 ? 1 : 0));
    syncStep4();   // 20261012 ZJH 能调的工具数可能变了（重算一遍按钮）
    refreshCalibGate();   // 20261012 ZJH Q5 评审：忙态清了，标定门放开
}
QString AsmWizardPage::autoTuneTip() const { return m_pAutoTune->toolTip(); }  // 20261031 ZJH 「一键调优」的悬停说明

// 20261104 ZJH P5-2 用例口子：② 标定模板卡的位置名
QStringList AsmWizardPage::calibMarkPositions() const { return m_pCalibCards->positions(); }

// 20261104 ZJH P5-2 用例口子：按 ② 某张标定模板卡的按钮（与用户点同一条路）
bool AsmWizardPage::pressCalibMark(const QString& strPosition) { return m_pCalibCards->pressTrain(strPosition); }

// 20261104 ZJH P5-2 用例口子：按 ③ 某张产品 Mark 卡的按钮（与用户点同一条路）
bool AsmWizardPage::pressTrainMark(const QString& strPosition) { return m_pMarkCards->pressTrain(strPosition); }

// 20261031 ZJH 用例口子：点步骤条第几步（从 1 起，与圈号一致）
bool AsmWizardPage::pressStep(int nStep) {
    if (nStep < 1 || nStep > kAsmStepCount) return false;           // 20261031 ZJH 步号越界
    const AsmStep eStep = static_cast<AsmStep>(nStep - 1);          // 20261103 ZJH 那一步
    if (!m_pStrip->pressStep(eStep)) return false;                  // 20261103 ZJH 与点步骤签同一条路（灰着 = 假）
    return m_eStep == eStep;            // 20261031 ZJH 返回真 = 真换到了这一步
}

QWidget* AsmWizardPage::positionCellWidget(int nRow, int nCol) const { return m_pTable->cellWidget(nRow, nCol); }  // 20261031 ZJH 拍照位置表某一格的部件（用例核没整张重摆）

// 20261031 ZJH 用例口子：改第 1 步某一行的用途下拉
bool AsmWizardPage::setRoleUi(int nRow, assembly::AsmRole eRole) {
    auto* pRole = qobject_cast<QComboBox*>(m_pTable->cellWidget(nRow, 2));   // 20261012 ZJH 用途下拉
    const int nIdx = pRole ? pRole->findData(static_cast<int>(eRole)) : -1;  // 20261031 ZJH 下拉数据是用途枚举值
    if (nIdx < 0) return false;     // 20261031 ZJH 没有这一格或没有这种用途
    pRole->setCurrentIndex(nIdx);   // 20261012 ZJH 发 currentIndexChanged（与用户选同一条路）
    return nRow < m_model.positionCount() && m_model.def().vecPositions.at(nRow).eRole == eRole;  // 20261031 ZJH 返回真 = 草稿里这一行的用途已是它
}

// 20261031 ZJH 用例口子：改第 1 步某一行的安装下拉
bool AsmWizardPage::setMountUi(int nRow, assembly::AsmMount eMount) {
    auto* pMount = qobject_cast<QComboBox*>(m_pTable->cellWidget(nRow, 4));   // 20261014 ZJH 安装下拉
    const int nIdx = pMount ? pMount->findData(static_cast<int>(eMount)) : -1;  // 20261031 ZJH 下拉数据是安装枚举值
    if (nIdx < 0) return false;      // 20261031 ZJH 没有这一格或没有这种安装
    pMount->setCurrentIndex(nIdx);   // 20261014 ZJH 发 currentIndexChanged（与用户选同一条路）
    return nRow < m_model.positionCount() && m_model.def().vecPositions.at(nRow).eMount == eMount;  // 20261031 ZJH 返回真 = 草稿里这一行的安装已是它
}

// 20261031 ZJH 用例口子：某一行安装下拉此刻选的
assembly::AsmMount AsmWizardPage::mountUi(int nRow) const {
    const auto* pMount = qobject_cast<const QComboBox*>(m_pTable->cellWidget(nRow, 4));   // 20261014 ZJH 安装下拉
    return pMount ? static_cast<assembly::AsmMount>(pMount->currentData().toInt()) : assembly::AsmMount::Fixed;  // 20261031 ZJH 没有这一格时按固定安装交回
}

// 20261031 ZJH 用例口子：某一行的点号框能不能改
bool AsmWizardPage::pointSpinEnabled(int nRow) const {
    const auto* pSpin = qobject_cast<const QSpinBox*>(m_pTable->cellWidget(nRow, 3));  // 20261031 ZJH 第 3 列是点号框
    return pSpin && pSpin->isEnabled();  // 20261031 ZJH 有这一格且亮着
}

// 20261031 ZJH 用例口子：标定表逐行「标题 | 基准位」
QStringList AsmWizardPage::calibBaseTexts() const {
    QStringList lst;   // 20261012 ZJH 逐行「标题 | 基准位」
    for (int i = 0; i < m_pCalib->rowCount(); ++i) {  // 20261031 ZJH 逐行读表
        const QTableWidgetItem* pT = m_pCalib->item(i, 0);  // 20261031 ZJH 第 0 列：标题
        const QTableWidgetItem* pB = m_pCalib->item(i, 2);  // 20261031 ZJH 第 2 列：基准位
        lst << QStringLiteral("%1 | %2").arg(pT ? pT->text() : QString(), pB ? pB->text() : QString());  // 20261031 ZJH 拼成一行，格子为空按空串
    }
    return lst;  // 20261031 ZJH 交回各行
}

// 20261031 ZJH 用例口子：基准位编辑区选一台相机
bool AsmWizardPage::selectBaseCameraUi(const QString& strCamera) {
    const int nIdx = m_pBaseCam->findText(strCamera);   // 20261012 ZJH 这台相机
    if (nIdx < 0) return false;  // 20261031 ZJH 没有这台
    m_pBaseCam->setCurrentIndex(nIdx);                  // 20261031 ZJH 选中它，编辑区随 currentIndexChanged 跟上
    return true;                 // 20261031 ZJH 选到了
}

// 20261031 ZJH 用例口子：勾 / 取消「单独基准位」
bool AsmWizardPage::setOwnBaseUi(bool bOn) {
    if (!m_pBaseOwn->isEnabled()) return false;  // 20261031 ZJH 灰着点不了
    m_pBaseOwn->setChecked(bOn);   // 20261012 ZJH 发 toggled（与点勾同一条路）
    return true;                   // 20261031 ZJH 改到了
}

// 20261031 ZJH 用例口子：在基准位三个数框里填 X、Y、θ
bool AsmWizardPage::setBaseUi(double dX, double dY, double dDeg) {
    if (!m_arrBaseSpin[0]->isEnabled()) return false;   // 20261012 ZJH 没勾单独基准位
    const double arrV[3] = {dX, dY, dDeg};              // 20261031 ZJH 三个框依次的值
    for (int k = 0; k < 3; ++k) m_arrBaseSpin[k]->setValue(arrV[k]);   // 20261012 ZJH 发 valueChanged（与敲完回车同一条路）
    return true;  // 20261031 ZJH 填完了
}

// 20261031 ZJH 用例口子：按「读当前」
bool AsmWizardPage::pressReadPoseUi() {
    if (!m_pBaseRead->isEnabled()) return false;  // 20261031 ZJH 灰着按不了
    m_pBaseRead->click();  // 20261031 ZJH 与用户点同一条路
    return true;           // 20261031 ZJH 按到了
}

QString AsmWizardPage::baseWhyText() const { return m_pBaseWhy->text(); }  // 20261031 ZJH 基准位编辑区的说明 / 原因

// 20261107 ZJH 用例口子：照用户选下拉那条路选末项「新建 PLC 通道…」（开框推到下一拍：调完 pump 再看）
bool AsmWizardPage::pickNewPlcChannelUi(bool bMotion) {
    QComboBox* pCombo = bMotion ? m_pMotion : m_pTrigger;               // 20261107 ZJH 点的是哪个下拉
    const int nIdx = pCombo->findData(QLatin1String(kNewPlcChoice));    // 20261107 ZJH 末项
    if (nIdx < 0) return false;                                         // 20261107 ZJH 没有这一项
    if (auto* pModel = qobject_cast<QStandardItemModel*>(pCombo->model())) {                         // 20261107 ZJH 标准项模型才看得出项灰没灰
        if (QStandardItem* pItem = pModel->item(nIdx); pItem && !pItem->isEnabled()) return false;   // 20261107 ZJH 灰着：点不了
    }
    pCombo->setCurrentIndex(nIdx);   // 20261107 ZJH 与用户选下拉同一条路
    emit pCombo->activated(nIdx);    // 20261107 ZJH 补发 activated，走用户选的那条槽
    return true;                     // 20261107 ZJH 选上了（开框在下一拍）
}

// 20261107 ZJH 用例口子：点说明行的「新建 PLC 通道…」（藏着 / 灰着 = 假）
bool AsmWizardPage::pressNewPlcButtonUi() {
    if (m_pChanNote->isHidden() || m_pNoPlcRow->isHidden() || !m_pNewPlcBtn->isEnabled()) return false;   // 20261107 ZJH 藏着 / 灰着
    m_pNewPlcBtn->click();   // 20261107 ZJH 与用户点同一条路
    return true;             // 20261107 ZJH 点了（开框在下一拍）
}

// 20261107 ZJH 说明行里「还没有 PLC 通道」那一句露着没有
bool AsmWizardPage::plcNoteVisible() const { return !m_pChanNote->isHidden() && !m_pNoPlcRow->isHidden(); }

// 20261107 ZJH 说明行此刻露着的那几句（换行隔开；整行藏着 = 空）
QString AsmWizardPage::channelNoteText() const {
    if (m_pChanNote->isHidden()) return QString();   // 20261107 ZJH 整行藏着
    QStringList lst;   // 20261107 ZJH 露着的句子
    if (!m_pNoPlcRow->isHidden()) lst << m_pNoPlcLbl->text();   // 20261107 ZJH PLC 通道那一句
    if (!m_pNoTextLbl->isHidden()) lst << m_pNoTextLbl->text();  // 20261107 ZJH 文本通道那一句
    if (!m_pNoIoLbl->isHidden()) lst << m_pNoIoLbl->text();      // 20261107 ZJH IO 设备那一句
    return lst.join(QLatin1Char('\n'));   // 20261107 ZJH 交回
}

}  // namespace quartz::ui
