// 20261011 ZJH Q2e-T6 调机态第三页「新建装配工位」向导（见头文件；20261026 ZJH P2-f2c 改五步）
#include "AsmWizardPage.h"
#include "UiMetrics.h"   // 20261028 ZJH P3-i（审核 V10）：边距 / 间隔取刻度令牌
#include "ThemedStyle.h"   // 20261028 ZJH P3-e（审核 V18）：烘进行内样式表的令牌色登记成跟主题（切主题重设）
#include "ButtonTone.h"   // 20261028 ZJH P3-e（审核 V9）：删除 / 清空这类按钮上危险语气

#include "AsmCalibCore.h"    // 20261014 ZJH Q10b 评审 B-I4：asmCalibTargets（第 3 步判门与走位同规则）
#include "AsmCreate.h"       // 20261013 ZJH Q9b 评审 B-M4：asmPairPoint（换回目标 / 对象补缺伴的点号）
#include "AsmStageBoard.h"   // 第 2 步那块阶段板
#include "AsmStepCore.h"     // 20261026 ZJH P2-g3 asmMissingReference / asmReferenceFromLastShot：第 4 步设基准、试跑门
#include "AsmTrunk.h"        // assembly::positionStationName
#include "ElidedChip.h"      // 会让路的状态行（原因可能很长：不撑宽窗口）
#include "Theme.h"           // 主题色令牌
#include "IconNames.h"       // 20261028 ZJH P3-b：步骤签的勾、「另建一个」的加号
#include "Icons.h"           // 20261028 ZJH P3-b：themedIcon
#include "ThemedWidgets.h"   // 20261028 ZJH P3-h：口径说明 / 步骤说明收进 ⓘ（InfoTip / withInfoTip）
#include "WheelGuard.h"      // 20261012 ZJH Q9a 评审 B-S1：没焦点的数值框、下拉、滑块不吃滚轮

#include <QApplication>      // 20261012 ZJH Q9a 评审 B-I1：开新工位时收回页内的焦点
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>   // 20261011 ZJH Q4-T6 UVW 连接点、允许转角
#include <QDateTime>
#include <QFontMetrics>   // 20261011 ZJH Q2e 评审 B-I1：长工位名中间省略
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QHideEvent>
#include <QJsonDocument>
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
constexpr int kDisarmMs = 3000;           // 20261011 ZJH 删除待确认 3 s 自清
constexpr qint64 kCalibTimeoutMs = 120000;   // 20261011 ZJH 标定两分钟没回算超时
constexpr qint64 kTrialTimeoutMs = 30000;    // 20261011 ZJH 一次试跑 30 秒没回算超时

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
void setChip(ElidedChip* pChip, const QString& strText, int nLevel) {
    if (!pChip) return;  // 20261031 ZJH 还没建这一行就不写
    pChip->setChipText(strText);  // 20261031 ZJH 写字（放不下中间省略）
    pChip->setToolTip(strText);   // 20261031 ZJH 悬停看全文
    bindThemedStyle(pChip, [nLevel](const ThemeTokens&) { return QStringLiteral("color:%1;").arg(levelColor(nLevel).name()); });   // i18n: skip（样式）；20261028 ZJH P3-e：登记成跟主题的行内样式（审核 V18）
}

// 20261011 ZJH 定义的紧凑字节（阶段板没变不重排的比对口径）
QByteArray defKey(const QString& strName, const assembly::AssemblyDef& def) {
    return strName.toUtf8() + '|' + QJsonDocument(def.toJson()).toJson(QJsonDocument::Compact);  // 20261031 ZJH 名字加分隔符加紧凑 JSON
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

// 20261031 ZJH 构造：建整页，再建停手应用、删除自清、模板自清、轮询四个定时器
AsmWizardPage::AsmWizardPage(QWidget* pParent) : QWidget(pParent) {
    buildUi();                        // 20261031 ZJH 先建各步页面与头尾
    m_pDebounce = new QTimer(this);   // 20261011 ZJH 停手定时器
    m_pDebounce->setSingleShot(true);     // 20261031 ZJH 只跑一次
    m_pDebounce->setInterval(kDebounceMs);  // 20261031 ZJH 0.8 秒
    connect(m_pDebounce, &QTimer::timeout, this, &AsmWizardPage::applyDraft);  // 20261031 ZJH 到点把草稿写进方案
    m_pDeleteDisarm = new QTimer(this);   // 20261011 ZJH 删除待确认自清
    m_pDeleteDisarm->setSingleShot(true);   // 20261031 ZJH 只跑一次
    m_pDeleteDisarm->setInterval(kDisarmMs);  // 20261031 ZJH 3 秒
    connect(m_pDeleteDisarm, &QTimer::timeout, this, [this] { setDeleteArmed(false); });  // 20261031 ZJH 到点退出删除待确认
    m_pTplDisarm = new QTimer(this);   // 20261013 ZJH Q9c 评审 B-I1 模板切换待确认自清
    m_pTplDisarm->setSingleShot(true);        // 20261031 ZJH 只跑一次
    m_pTplDisarm->setInterval(kDisarmMs);     // 20261031 ZJH 3 秒
    connect(m_pTplDisarm, &QTimer::timeout, this, [this] {  // 20261031 ZJH 到点退出模板切换的上膛
        disarmTemplateChip();                // 20261031 ZJH 清上膛的键并停定时器
        setChip(m_pTplNote, QString(), 0);   // 20261013 ZJH 「再点一次」作废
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

// 20261031 ZJH 撤销之前叫：阶段板的待提交表与停手里的草稿都当场生效
void AsmWizardPage::flushPendingForUndo() {
    if (AsmStageBoard* pBoard = board()) pBoard->flushPendingTable();   // 20261025 ZJH 第 2 步那块阶段板
    if (m_bApplyPending && m_pDebounce && m_pDebounce->isActive()) {    // 20261025 ZJH 停手里的草稿：当场生效
        m_pDebounce->stop();   // 20261025 ZJH 定时器别再到点生效第二次
        applyDraft();          // 20261025 ZJH 当场生效（登记成一步）
    }
}

// 20261031 ZJH 组合根给钩子（为空的功能如实说没接上）
void AsmWizardPage::setHooks(AsmWizardHooks hooks) {
    m_hooks = std::move(hooks);   // 20261011 ZJH 记下（下次 enter 起用）
}

// ============================================================================
// 摆
// ============================================================================

void AsmWizardPage::buildUi() {
    auto* pRoot = new QVBoxLayout(this);     // 20261031 ZJH 整页竖排：头、提示行、页栈、删除条
    pRoot->setContentsMargins(uniformMargins(uiTokens().nSpace3));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(12, 10, 12, 10)
    pRoot->setSpacing(uiTokens().nSpace2);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(8)
    // ---- 头：五个步骤签 +「＋ 另建一个」+「回工作台」（20261026 ZJH P2-f2c：先标定再做产品 Mark）----
    auto* pHead = new QHBoxLayout();
    const QStringList lstSteps = {tr("① 选模板与平台"), tr("② 生成主干"), tr("③ 标定"), tr("④ 产品 Mark"), tr("⑤ 试跑")};  // 20261031 ZJH 五个步骤签的字
    for (int i = 0; i < lstSteps.size(); ++i) {        // 20261031 ZJH 逐个建步骤签
        auto* p = new QPushButton(lstSteps.at(i), this);  // 20261031 ZJH 步骤签按钮
        p->setCheckable(true);  // 20261031 ZJH 可按下（当前步按下）
        p->setProperty("stepLabel", lstSteps.at(i));   // 20261011 ZJH 原字（做完的前面加勾）
        connect(p, &QPushButton::clicked, this, [this, i] { goToStep(i + 1); });  // 20261031 ZJH 点了去那一步（步号从 1 起）
        m_vecStepBtn << p;      // 20261031 ZJH 记下
        pHead->addWidget(p);    // 20261031 ZJH 摆进头部
    }
    pHead->addStretch(1);       // 20261031 ZJH 步骤签靠左，其余推到右边
    m_pNewAnother = new QPushButton(tr("另建一个"), this);                      // 20261028 ZJH P3-b：字里去掉了 ＋
    m_pNewAnother->setObjectName(QStringLiteral("asmWizNewAnother"));          // 20261028 ZJH 用例按名字找（原来按字「＋ 另建一个」找）
    m_pNewAnother->setIcon(themedIcon(QString::fromLatin1(icons::kAdd)));      // 20261028 ZJH P3-b：加号图标（原字前的 ＋）
    m_pNewAnother->setToolTip(tr("开一张空白新建（这个工位留在方案里，以后在工作台改）"));               // 20261031 ZJH 悬停说明另建一个不影响已建的
    connect(m_pNewAnother, &QPushButton::clicked, this, [this] { enter(true); });  // 20261031 ZJH 点了开一张空白
    pHead->addWidget(m_pNewAnother);  // 20261031 ZJH 摆进头部
    m_pLeave = new QPushButton(tr("回工作台"), this);  // 20261031 ZJH 「回工作台」按钮：建到哪一步都能随时离开
    m_pLeave->setToolTip(tr("随时可回：工位已经建了就留在方案里，工作台工位下拉旁的「装配向导」接着做"));              // 20261031 ZJH 悬停说明随时可回
    connect(m_pLeave, &QPushButton::clicked, this, [this] { pressLeave(); });      // 20261031 ZJH 点了先生效再回
    pHead->addWidget(m_pLeave);                    // 20261031 ZJH 摆进头部
    pRoot->addLayout(pHead);                       // 20261031 ZJH 头部加进整页
    // ---- 提示行 ----
    m_pMsg = new ElidedChip(this);
    pRoot->addWidget(m_pMsg);                      // 20261031 ZJH 提示行加进整页
    // ---- 四页 ----
    m_pPages = new QStackedWidget(this);
    m_pPages->addWidget(wrapScroll(buildStep1(), m_pPages));  // 20261031 ZJH 第 1 步
    m_pPages->addWidget(wrapScroll(buildStep2(), m_pPages));  // 20261031 ZJH 第 2 步
    m_pPages->addWidget(wrapScroll(buildStep3(), m_pPages));  // 20261031 ZJH 第 3 步
    m_pPages->addWidget(wrapScroll(buildStep4(), m_pPages));   // 20261031 ZJH 第 4 步
    m_pPages->addWidget(wrapScroll(buildStep5(), m_pPages));   // 20261026 ZJH P2-f2c
    pRoot->addWidget(m_pPages, 1);  // 20261031 ZJH 页栈吃满余下的高
    // ---- 底：删除条（建过之后露；页内确认，不弹框）----
    m_pDeleteBar = new QWidget(this);
    auto* pDel = new QHBoxLayout(m_pDeleteBar);  // 20261031 ZJH 横排
    pDel->setContentsMargins(0, 0, 0, 0);        // 20261031 ZJH 不留边
    pDel->addStretch(1);  // 20261031 ZJH 按钮靠右
    m_pDelete = new QPushButton(tr("删除这个工位"), m_pDeleteBar);  // 20261031 ZJH 删除按钮
    setButtonTone(m_pDelete, ButtonTone::Danger);   // 20261028 ZJH P3-e（审核 V9）：删工位不可轻点——红描边红字（悬停红底白字）
    connect(m_pDelete, &QPushButton::clicked, this, &AsmWizardPage::onDeletePressed);  // 20261031 ZJH 点了：第一下待确认，第二下删
    pDel->addWidget(m_pDelete);                     // 20261031 ZJH 加进删除条
    m_pDeleteBar->setVisible(false);                // 20261031 ZJH 没建之前藏着
    pRoot->addWidget(m_pDeleteBar);                 // 20261031 ZJH 删除条加进整页
}

// 20261031 ZJH 建第 1 步「选模板与平台」：两列表单（标签 / 控件），各行按设置分段
QWidget* AsmWizardPage::buildStep1() {
    auto* pPage = new QWidget();    // 20261031 ZJH 这一页（由滚动区接管）
    pPage->setMaximumWidth(1080);   // 20261011 ZJH 表单限宽（整屏铺开太散）；滚动区里靠左
    auto* pGrid = new QGridLayout(pPage);  // 20261031 ZJH 两列网格：左标签、右控件
    pGrid->setColumnMinimumWidth(0, 96);   // 20261031 ZJH 标签列至少这么宽
    pGrid->setColumnStretch(1, 1);         // 20261031 ZJH 控件列吃满余下的宽
    int nRow = 0;   // 20261011 ZJH 行号
    // 20261011 ZJH 一行「标签 | 控件」（照原型 120 px 标签列）
    auto addRow = [&](const QString& strLabel, QWidget* pField) {
        auto* pLbl = new QLabel(strLabel, pPage);  // 20261031 ZJH 行标签
        pLbl->setAlignment(Qt::AlignLeft | Qt::AlignTop);  // 20261031 ZJH 左上对齐
        pGrid->addWidget(pLbl, nRow, 0);                   // 20261031 ZJH 第 0 列：标签
        pGrid->addWidget(pField, nRow, 1);                 // 20261031 ZJH 第 1 列：控件
        ++nRow;  // 20261031 ZJH 行号下移，后面的行排在它下面
    };
    // 20261011 ZJH 一行横排的容器
    auto hbox = [pPage](QHBoxLayout** ppLay) {
        auto* w = new QWidget(pPage);  // 20261031 ZJH 容器
        auto* l = new QHBoxLayout(w);  // 20261031 ZJH 横排
        l->setContentsMargins(0, 0, 0, 0);  // 20261031 ZJH 不留边
        *ppLay = l;                    // 20261031 ZJH 横排交给调用方往里加
        return w;                      // 20261031 ZJH 交回容器
    };
    // ---- 工位名 ----
    m_pName = new QLineEdit(pPage);
    m_pName->setMaxLength(40);      // 20261031 ZJH 工位名最长 40 字
    connect(m_pName, &QLineEdit::textEdited, this, [this](const QString& strText) {  // 20261031 ZJH 用户打字时写进草稿
        if (m_bSyncing) return;     // 20261031 ZJH 程序化摆时不算
        m_model.setName(strText);   // 20261011 ZJH 建过之后模型不改名（框也只读）
        onDraftChanged();           // 20261031 ZJH 草稿改了：原因行跟上，建过就起停手定时器
    });
    addRow(tr("工位名"), m_pName);     // 20261031 ZJH 进表单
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
    pGrid->addWidget(m_pUvwLbl, nRow, 0);  // 20261031 ZJH 第 0 列：行标签
    pGrid->addWidget(m_pUvwBox, nRow, 1);  // 20261031 ZJH 第 1 列：参数区
    ++nRow;  // 20261031 ZJH 行号下移，后面的行排在它下面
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
    pGrid->addWidget(m_pRobotLbl, nRow, 0);  // 20261031 ZJH 第 0 列：行标签
    pGrid->addWidget(m_pRobotBox, nRow, 1);  // 20261031 ZJH 第 1 列：参数区
    ++nRow;  // 20261031 ZJH 行号下移，后面的行排在它下面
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
    // ---- 触发来源 + 通道 ----
    QHBoxLayout* pTrigLay = nullptr;
    QWidget* pTrig = hbox(&pTrigLay);       // 20261031 ZJH 这一行的容器
    m_pTrigger = new QComboBox(pTrig);      // 20261031 ZJH 触发来源下拉（目录由模型给）
    m_pTrigChannel = new QComboBox(pTrig);  // 20261031 ZJH 触发通道 / 设备下拉
    m_pTrigChannel->setToolTip(tr("PLC 命令字走的通信通道"));                  // 20261031 ZJH 缺省说 PLC 那种，换来源时由 syncTriggerRow 改
    auto onTrigger = [this] {               // 20261031 ZJH 选了一种触发来源时
        if (m_bSyncing) return;             // 20261031 ZJH 程序化摆时不算
        const QString strId = m_pTrigger->currentData().toString();   // 20261011 ZJH 选的来源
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
        onDraftChanged();        // 20261031 ZJH 草稿改了：原因行跟上，建过就起停手定时器
    });
    pTrigLay->addWidget(m_pTrigger);  // 20261031 ZJH 来源下拉
    pTrigLay->addWidget(m_pTrigChannel);  // 20261031 ZJH 通道下拉
    pTrigLay->addStretch(1);              // 20261031 ZJH 靠左
    addRow(tr("触发来源"), pTrig);            // 20261031 ZJH 进表单
    // ---- 20261012 ZJH Q9a-T4 机器人请求的口径说明（只在触发来源是机器人请求时露）----
    m_pReqLbl = new QLabel(tr("机器人请求"), pPage);
    m_pReqLbl->setAlignment(Qt::AlignLeft | Qt::AlignTop);  // 20261031 ZJH 左上对齐
    // 20261028 ZJH P3-h（设计 §8，审核 V13）：口径说明收进行标签「机器人请求」右边的 ⓘ（原来是这一格里一段常驻折行字；字由 syncTriggerRow 按方案里的关键字填进 ⓘ 的提示）
    m_pReqNote = new InfoTip(QString(), pPage);
    pGrid->addWidget(m_pReqLbl, nRow, 0);                   // 20261031 ZJH 第 0 列：行标签
    pGrid->addWidget(m_pReqNote, nRow, 1, Qt::AlignLeft | Qt::AlignVCenter);   // 20261028 ZJH ⓘ 靠左（紧跟行标签那一列）
    ++nRow;  // 20261031 ZJH 行号下移，后面的行排在它下面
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
    pGrid->addWidget(m_pIoLbl, nRow, 0);   // 20261018 ZJH 第 0 列：行标签
    pGrid->addWidget(m_pIoBox, nRow, 1);   // 20261018 ZJH 第 1 列：这一行
    ++nRow;                                // 20261018 ZJH 下一行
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
    pMotLay->addStretch(1);                // 20261031 ZJH 靠左
    addRow(tr("运动输出"), pMot);              // 20261031 ZJH 进表单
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
    pGrid->addWidget(m_pRobotProtoLbl, nRow, 0);     // 20261031 ZJH 第 0 列：行标签
    pGrid->addWidget(m_pRobotProtoBox, nRow, 1);     // 20261031 ZJH 第 1 列：协议区
    ++nRow;  // 20261031 ZJH 行号下移，后面的行排在它下面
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
    pGrid->addWidget(m_pCyclicLbl, nRow, 0);   // 20261014 ZJH 左列标签
    pGrid->addWidget(m_pCyclicBox, nRow, 1);   // 20261014 ZJH 右列映射区
    ++nRow;   // 20261014 ZJH 下一行
    // ---- 20261014 ZJH Q11b-T4 运动插件的轴映射说明（只在运动输出走运动插件时露；轴号在方案 motion.axisMap 里改，裁定 Q11b-R8） ----
    m_pPluginLbl = new QLabel(tr("运动插件"), pPage);              // 20261014 ZJH 行标签
    m_pPluginLbl->setAlignment(Qt::AlignLeft | Qt::AlignTop);       // 20261014 ZJH 顶对齐
    // 20261028 ZJH P3-h（设计 §8，审核 V13）：轴映射说明收进行标签「运动插件」右边的 ⓘ（原来是右列一段常驻折行字；字由 syncMotionRow 按草稿填进 ⓘ 的提示）
    m_pPluginNote = new InfoTip(QString(), pPage);                   // 20261014 ZJH 说明
    m_pPluginLbl->setVisible(false);                                 // 20261014 ZJH 缺省藏着
    m_pPluginNote->setVisible(false);  // 20261031 ZJH 说明同藏
    pGrid->addWidget(m_pPluginLbl, nRow, 0);                         // 20261014 ZJH 左列标签
    pGrid->addWidget(m_pPluginNote, nRow, 1, Qt::AlignLeft | Qt::AlignVCenter);   // 20261014 ZJH 右列说明（20261028 ZJH ⓘ 靠左）
    ++nRow;                                                          // 20261014 ZJH 下一行
    // ---- 原因行 + 下一步 ----
    m_pProblem = new ElidedChip(pPage);
    pGrid->addWidget(m_pProblem, nRow++, 0, 1, 2);                   // 20261031 ZJH 原因行横跨两列
    QHBoxLayout* pBtnLay = nullptr;  // 20261031 ZJH 按钮行的横排
    QWidget* pBtns = hbox(&pBtnLay);  // 20261031 ZJH 按钮行的容器
    pBtnLay->addStretch(1);           // 20261031 ZJH 按钮靠右
    m_pNext1 = new QPushButton(tr("下一步：生成主干"), pBtns);  // 20261031 ZJH 下一步：生成主干（建过之后字改成翻页）
    connect(m_pNext1, &QPushButton::clicked, this, &AsmWizardPage::onGenerate);  // 20261031 ZJH 点了：没建先建，建过先生效改动，再去第 2 步
    pBtnLay->addWidget(m_pNext1);    // 20261031 ZJH 加进按钮行
    pGrid->addWidget(pBtns, nRow++, 0, 1, 2);           // 20261031 ZJH 按钮行横跨两列
    pGrid->setRowStretch(nRow, 1);   // 20261011 ZJH 余下的空白在最下面
    // 20261012 ZJH Q9a 评审 B-S1：第 1 步所有数值框、下拉、位置数滑块装滚轮守卫（拍照位置表单元格里的下拉与点号框在 rebuildPositionTable 里装；
    // 表格自己的滚动条不装：滚表是有意的）
    for (QAbstractSpinBox* p : pPage->findChildren<QAbstractSpinBox*>()) guardWheel(p);
    for (QComboBox* p : pPage->findChildren<QComboBox*>()) guardWheel(p);  // 20261031 ZJH 下拉同样装滚轮守卫
    for (QSlider* p : pPage->findChildren<QSlider*>()) guardWheel(p);      // 20261031 ZJH 位置数滑块同样装
    return pPage;  // 20261031 ZJH 交给页栈
}

// 20261031 ZJH 建第 2 步「生成主干」：可选工段勾选一行、阶段板、上一步 / 下一步
QWidget* AsmWizardPage::buildStep2() {
    auto* pPage = new QWidget();  // 20261031 ZJH 这一页（由滚动区接管）
    auto* pV = new QVBoxLayout(pPage);  // 20261031 ZJH 竖排
    // 20261028 ZJH P3-b：按钮字已不带 ＋，说法跟着改
    // 20261028 ZJH P3-h（设计 §8，审核 V13）：这一步的说明收进下面「闭环对位（可选）/ 复检」那一行末尾的 ⓘ（原来是页顶一段常驻小字，原字原样）
    auto* pSecRow = new QWidget(pPage);
    auto* pSec = new QHBoxLayout(pSecRow);  // 20261031 ZJH 横排
    pSec->setContentsMargins(0, 0, 0, 0);   // 20261031 ZJH 行内不留边
    m_pLoop = new QCheckBox(tr("闭环对位（可选）"), pSecRow);  // 20261031 ZJH 闭环对位勾选
    connect(m_pLoop, &QCheckBox::toggled, this, [this](bool bOn) {  // 20261031 ZJH 勾 / 取消：草稿的闭环段跟着改
        if (m_bSyncing) return;                        // 20261031 ZJH 程序化摆时不算
        m_model.setLoop(bOn);   // 20261011 ZJH 闭环段跟着它
        onDraftChanged();       // 20261031 ZJH 草稿改了：原因行跟上，建过就起停手定时器
    });
    m_pRecheck = new QCheckBox(tr("复检"), pSecRow);  // 20261031 ZJH 复检勾选（只显示）
    m_pRecheck->setEnabled(false);   // 20261011 ZJH 复检随第 1 步的「复检」芯片：这里只显示
    pSec->addWidget(m_pLoop);        // 20261031 ZJH 闭环勾选
    pSec->addSpacing(16);            // 20261031 ZJH 两个勾选之间空一段
    pSec->addWidget(m_pRecheck);     // 20261031 ZJH 复检勾选
    // 20261028 ZJH P3-h：主干怎么生成、可选段、卡槽在哪挂——收进这一行末尾的 ⓘ
    pSec->addWidget(new InfoTip(tr("主干按第 1 步的选择从工艺模板生成、锁定；带「可选」的段可以不生成（不生成，它对应的动作就发不了）。"
                                   "卡槽在阶段 1 / 4 两列下的「挂卡槽」里挂，与工作台的阶段板同一套规则。改了就生效。"), pSecRow), 0, Qt::AlignVCenter);
    pSec->addStretch(1);                        // 20261031 ZJH 余下的宽推到右边
    pV->addWidget(pSecRow);                     // 20261031 ZJH 加进页面
    m_pBoard = new AsmStageBoard(pPage);        // 20261031 ZJH 阶段板：工步按阶段、卡槽「＋」与工作台同一套规则
    m_pBoard->setPositionTableVisible(false);   // 20261011 ZJH 位置表在第 1 步改（两处改同一张表会打架）
    m_pBoard->setMachinePageAvailable(false);   // 20261012 ZJH Q8 机台示意在调机态的阶段板里看（向导这块只看工步）
    m_pBoard->setMinimumHeight(360);            // 20261031 ZJH 阶段板最小高 360，免得被下面的按钮行压扁
    pV->addWidget(m_pBoard, 1);                 // 20261031 ZJH 阶段板吃满余下的高
    auto* pBtnRow = new QWidget(pPage);         // 20261031 ZJH 底部按钮行
    auto* pBtns = new QHBoxLayout(pBtnRow);     // 20261031 ZJH 横排
    pBtns->setContentsMargins(0, 0, 0, 0);      // 20261031 ZJH 行内不留边
    pBtns->addStretch(1);                       // 20261031 ZJH 按钮靠右
    auto* pPrev = new QPushButton(tr("上一步"), pBtnRow);  // 20261031 ZJH 上一步
    connect(pPrev, &QPushButton::clicked, this, [this] { goToStep(1); });  // 20261031 ZJH 回第 1 步
    pBtns->addWidget(pPrev);                    // 20261031 ZJH 加进按钮行
    m_pNext2 = new QPushButton(tr("下一步：标定"), pBtnRow);                     // 20261031 ZJH 下一步：标定
    connect(m_pNext2, &QPushButton::clicked, this, [this] { goToStep(3); });  // 20261031 ZJH 去第 3 步
    pBtns->addWidget(m_pNext2);                 // 20261031 ZJH 加进按钮行
    pV->addWidget(pBtnRow);                     // 20261031 ZJH 加进页面
    return pPage;  // 20261031 ZJH 交给页栈
}

// 20261031 ZJH 建第 3 步「标定」：标定方式、标定表、基准位编辑区、标定 Mark 一行、全部开始
QWidget* AsmWizardPage::buildStep3() {
    auto* pPage = new QWidget();    // 20261031 ZJH 这一页（由滚动区接管）
    pPage->setMaximumWidth(1080);   // 20261011 ZJH 同第 1 步
    auto* pV = new QVBoxLayout(pPage);  // 20261031 ZJH 竖排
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
    // 20261023 ZJH P2-f1 标定用的 Mark：标定走位拍的是标定来源的 Mark，没训过整次标定作废——在这一步就地给训练入口（不用跳到第 4 步）
    m_pCalibMarkRow = new QWidget(pPage);                    // 20261023 ZJH 这一行
    m_pCalibMarkLay = new QVBoxLayout(m_pCalibMarkRow);      // 20261023 ZJH 竖排：说明在上、训练按钮一颗一行（评审 A-4：相机多时横排会撑宽）
    m_pCalibMarkLay->setContentsMargins(0, 0, 0, 0);         // 20261023 ZJH 与上下几行对齐
    m_pCalibMarkLay->addWidget(new QLabel(tr("标定要拍的 Mark 还没训练："), m_pCalibMarkRow));   // 20261023 ZJH 说明
    m_pCalibMarkRow->setVisible(false);   // 20261023 ZJH 全训过（或没接上训没训的问法）不露
    pV->addWidget(m_pCalibMarkRow);       // 20261023 ZJH 摆在「全部开始」上面
    auto* pRunRow = new QWidget(pPage);   // 20261031 ZJH 全部开始一行
    auto* pRun = new QHBoxLayout(pRunRow);  // 20261031 ZJH 横排
    pRun->setContentsMargins(0, 0, 0, 0);   // 20261031 ZJH 行内不留边
    m_pCalibStart = new QPushButton(tr("全部开始"), pRunRow);  // 20261031 ZJH 全部开始
    connect(m_pCalibStart, &QPushButton::clicked, this, &AsmWizardPage::onCalibStart);  // 20261031 ZJH 点了发标定
    pRun->addWidget(m_pCalibStart);                        // 20261031 ZJH 加进这一行
    // 20261028 ZJH P3-h：「全部开始」做什么、只拍目标的相机怎么标、单独基准位——收进按钮后面的 ⓘ
    pRun->addWidget(new InfoTip(tr("「全部开始」发动作 6（标定）：平台按标定走位带着对象 / 标定点的 Mark 走一遍，能标的相机一次标完（同一台相机管的目标随对象一起标）；"
                                   "只拍目标的相机用标定点标（平台 / 机械手带一个 Mark 进它的视野，在第 1 步加；这个 Mark 要和这台相机生产时拍的 Mark 在同一高度，"
                                   "高度差会让比例差一截）。两台相机离得远、一个基准位拍不全时，给它设单独的标定基准位。标定没做完也能往下走。"), pRunRow), 0, Qt::AlignVCenter);
    m_pCalibWhy = new ElidedChip(pRunRow);  // 20261031 ZJH 原因 / 进度（会让路）
    pRun->addWidget(m_pCalibWhy, 1);        // 20261031 ZJH 吃满余下的宽
    pV->addWidget(pRunRow);                 // 20261031 ZJH 加进页面
    auto* pBtnRow = new QWidget(pPage);     // 20261031 ZJH 底部按钮行
    auto* pBtns = new QHBoxLayout(pBtnRow);  // 20261031 ZJH 横排
    pBtns->setContentsMargins(0, 0, 0, 0);   // 20261031 ZJH 行内不留边
    pBtns->addStretch(1);                    // 20261031 ZJH 按钮靠右
    auto* pPrev = new QPushButton(tr("上一步"), pBtnRow);        // 20261031 ZJH 上一步
    connect(pPrev, &QPushButton::clicked, this, [this] { goToStep(2); });  // 20261031 ZJH 回第 2 步
    pBtns->addWidget(pPrev);                 // 20261031 ZJH 加进按钮行
    m_pNext3 = new QPushButton(tr("下一步：产品 Mark"), pBtnRow);   // 20261026 ZJH P2-f2c
    connect(m_pNext3, &QPushButton::clicked, this, [this] { goToStep(4); });  // 20261031 ZJH 去第 4 步
    pBtns->addWidget(m_pNext3);              // 20261031 ZJH 加进按钮行
    pV->addWidget(pBtnRow);                  // 20261031 ZJH 加进页面
    return pPage;  // 20261031 ZJH 交给页栈
}

// 20261031 ZJH 建第 4 步「产品 Mark」：一键调优、去训练 Mark、目标+对象基准行、上一步 / 下一步
QWidget* AsmWizardPage::buildStep4() {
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
                              tr("产品 Mark 都还没训练——这一步真要做的是它：点一个位置跳到模板制作页，框选、训练、回测通过就生效。标定点的 Mark 在第 3 步，标定不靠这里的 Mark。"), pPage));
    m_pTrainBox = new QWidget(pPage);  // 20261031 ZJH 去训练 Mark 按钮们的容器
    m_pTrainLay = new QVBoxLayout(m_pTrainBox);  // 20261031 ZJH 竖排，一颗一行
    m_pTrainLay->setContentsMargins(0, 0, 0, 0);  // 20261031 ZJH 不留边
    pV->addWidget(m_pTrainBox);                   // 20261031 ZJH 加进页面
    // ---- 20261026 ZJH P2-g3 目标+对象的基准：每个目标+对象位置一行（当前这件 / 图像中心 / 填数），进撤销栈、记审计 ----
    m_pRefBox = new QWidget(pPage);               // 20261031 ZJH 基准行们的容器
    m_pRefLay = new QVBoxLayout(m_pRefBox);       // 20261031 ZJH 竖排，一个位置一行
    m_pRefLay->setContentsMargins(0, 0, 0, 0);    // 20261031 ZJH 不留边
    pV->addWidget(m_pRefBox);                     // 20261031 ZJH 加进页面
    pV->addStretch(1);  // 20261031 ZJH 余下的高推到下面
    {   // 20261026 ZJH P2-f2c：第 4 步的按钮
        auto* pBtnRow4 = new QWidget(pPage);      // 20261031 ZJH 底部按钮行
        auto* pBtns4 = new QHBoxLayout(pBtnRow4);  // 20261031 ZJH 横排
        pBtns4->setContentsMargins(0, 0, 0, 0);    // 20261031 ZJH 行内不留边
        pBtns4->addStretch(1);                     // 20261031 ZJH 按钮靠右
        auto* pPrev4 = new QPushButton(tr("上一步"), pBtnRow4);  // 20261031 ZJH 上一步
        connect(pPrev4, &QPushButton::clicked, this, [this] { goToStep(3); });  // 20261031 ZJH 回第 3 步
        pBtns4->addWidget(pPrev4);                 // 20261031 ZJH 加进按钮行
        m_pNext4 = new QPushButton(tr("下一步：试跑"), pBtnRow4);                     // 20261031 ZJH 下一步：试跑
        connect(m_pNext4, &QPushButton::clicked, this, [this] { goToStep(5); });  // 20261031 ZJH 去第 5 步
        pBtns4->addWidget(m_pNext4);               // 20261031 ZJH 加进按钮行
        pV->addWidget(pBtnRow4);                   // 20261031 ZJH 加进页面
    }
    return pPage;  // 20261031 ZJH 交给页栈
}

// 20261031 ZJH 建第 5 步「试跑」：拾取示教一行、试跑次数与按钮、汇总、完成
QWidget* AsmWizardPage::buildStep5() {
    auto* pPage = new QWidget();    // 20261031 ZJH 这一页（由滚动区接管）
    pPage->setMaximumWidth(1080);   // 20261026 ZJH 同第 1 步
    auto* pV = new QVBoxLayout(pPage);  // 20261031 ZJH 竖排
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
    // ---- 试跑 ----
    auto* pTrialRow = new QWidget(pPage);       // 20261031 ZJH 试跑一行
    auto* pTrial = new QHBoxLayout(pTrialRow);  // 20261031 ZJH 横排
    pTrial->setContentsMargins(0, 0, 0, 0);     // 20261031 ZJH 行内不留边
    pTrial->addWidget(new QLabel(tr("试跑"), pTrialRow));  // 20261031 ZJH 行标签
    m_pTrialN = new QSpinBox(pTrialRow);                 // 20261031 ZJH 试跑次数
    m_pTrialN->setRange(1, 50);                 // 20261031 ZJH 一次到 50 次
    m_pTrialN->setValue(5);                     // 20261031 ZJH 缺省 5 次
    m_pTrialN->setSuffix(tr(" 次"));             // 20261031 ZJH 单位后缀
    pTrial->addWidget(m_pTrialN);               // 20261031 ZJH 加进这一行
    m_pTrial = new QPushButton(tr("试跑（拍目标 → 拍对象 → 计算，不下发运动）"), pTrialRow);  // 20261031 ZJH 试跑按钮（字随模板换）
    connect(m_pTrial, &QPushButton::clicked, this, &AsmWizardPage::onTrialStart);  // 20261031 ZJH 点了开始试跑
    pTrial->addWidget(m_pTrial);                // 20261031 ZJH 加进这一行
    m_pTrialWhy = new ElidedChip(pTrialRow);    // 20261031 ZJH 不能按的原因 / 进度（会让路）
    pTrial->addWidget(m_pTrialWhy, 1);          // 20261031 ZJH 吃满余下的宽
    pV->addWidget(pTrialRow);                   // 20261031 ZJH 加进页面
    m_pTrialSummary = new QLabel(pPage);        // 20261031 ZJH 试跑汇总
    m_pTrialSummary->setWordWrap(true);         // 20261031 ZJH 多行：折行
    m_pTrialSummary->setTextInteractionFlags(Qt::TextSelectableByMouse);  // 20261031 ZJH 字可以选中复制
    pV->addWidget(m_pTrialSummary);             // 20261031 ZJH 加进页面
    pV->addStretch(1);  // 20261031 ZJH 余下的高推到下面
    // ---- 按钮 ----
    auto* pBtnRow = new QWidget(pPage);         // 20261031 ZJH 底部按钮行
    auto* pBtns = new QHBoxLayout(pBtnRow);     // 20261031 ZJH 横排
    pBtns->setContentsMargins(0, 0, 0, 0);      // 20261031 ZJH 行内不留边
    pBtns->addStretch(1);                       // 20261031 ZJH 按钮靠右
    auto* pPrev = new QPushButton(tr("上一步"), pBtnRow);                      // 20261031 ZJH 上一步
    connect(pPrev, &QPushButton::clicked, this, [this] { goToStep(4); });   // 20261026 ZJH P2-f2c：回产品 Mark
    pBtns->addWidget(pPrev);                    // 20261031 ZJH 加进按钮行
    m_pFinish = new QPushButton(tr("完成，出现在工作台"), pBtnRow);                  // 20261031 ZJH 完成
    connect(m_pFinish, &QPushButton::clicked, this, &AsmWizardPage::onFinish);  // 20261031 ZJH 点了完成
    pBtns->addWidget(m_pFinish);                // 20261031 ZJH 加进按钮行
    pV->addWidget(pBtnRow);                     // 20261031 ZJH 加进页面
    return pPage;  // 20261031 ZJH 交给页栈
}

// ============================================================================
// 进出与同步
// ============================================================================

// 20261031 ZJH 进向导：bNew 为真开空白，否则有进行中的就接着做
void AsmWizardPage::enter(bool bNew) {
    // 20261011 ZJH 没有权限：页面只读、说一句（入口本来就不露，这是第二道闸）
    const bool bPermit = !m_hooks.fnPermit || m_hooks.fnPermit();  // 20261031 ZJH 钩子没接上按有权限
    m_pPages->setEnabled(bPermit);  // 20261031 ZJH 没权限：各页只读
    m_pDeleteBar->setEnabled(bPermit);  // 20261031 ZJH 删除条也只读
    if (bNew || !inProgress()) {        // 20261031 ZJH 要新建或没有进行中的：开空白
        startNew();   // 20261011 ZJH 空白新建
        // 20261031 ZJH 有权限说怎么开始，没有说缺哪项权限
        showMessage(bPermit ? tr("新建装配工位：填好第 1 步，按「下一步：生成主干」建出来；之后每一步改了就生效") : tr("要「编辑流程」权限才能新建装配工位"),
                    bPermit ? 0 : 3);
        return;             // 20261031 ZJH 开好了
    }
    reloadFromSolution();   // 20261011 ZJH 接着做：读回方案里那份
    if (!m_model.created()) return;   // 20261011 ZJH 工位已不在方案里（reloadFromSolution 已开空白并说了）
    syncAll();                        // 20261031 ZJH 整页按读回的那份刷
    showMessage(tr("接着做「%1」（第 %2 步）").arg(m_model.createdName()).arg(m_model.step()), 0);  // 20261031 ZJH 告诉用户接着做哪个、第几步
}

// 20261031 ZJH 开一张空白：重取上下文、模型复位、清掉上一个工位留下的状态
void AsmWizardPage::startNew() {
    // 20261012 ZJH Q9a 评审 B-I1：开新工位时收回页内的焦点——「正在输入就不回填」不能把上一个工位敲了一半的字带到新工位
    if (QWidget* pFocus = QApplication::focusWidget(); pFocus && isAncestorOf(pFocus)) pFocus->clearFocus();
    const QStringList lstSt = m_hooks.fnStations ? m_hooks.fnStations() : QStringList();     // 20261011 ZJH 方案里的工位名
    const QStringList lstCam = m_hooks.fnCameras ? m_hooks.fnCameras() : QStringList();       // 20261011 ZJH 相机名
    const QStringList lstCh = m_hooks.fnChannels ? m_hooks.fnChannels() : QStringList();      // 20261011 ZJH 通道名
    m_model.setTextChannels(m_hooks.fnTextChannels ? m_hooks.fnTextChannels() : QStringList());   // 20261012 ZJH Q9a-T3 文本通道（机械手运动输出的候选）
    loadIoDevices();   // 20261013 ZJH Q10a-T6 IO 设备（硬触发同步的候选）；20261014 ZJH 评审 B-S1 带输出路数
    m_model.reset(lstSt, lstCam, lstCh);   // 20261011 ZJH 缺省名、缺省定义、回第 1 步
    m_bFinished = false;                   // 20261031 ZJH 新的这张还没完成
    m_bApplyPending = false;               // 20261031 ZJH 没有待生效的改动
    m_pDebounce->stop();    // 20261031 ZJH 停手定时器停
    m_eBusy = Busy::None;   // 20261011 ZJH 不再等哪次完成
    m_nTrialLeft = 0;       // 20261031 ZJH 剩余试跑次数清零
    m_strBoardKey.clear();                    // 20261031 ZJH 阶段板必须重排
    m_defApplied = assembly::AssemblyDef();   // 20261011 ZJH 还没建：方案里没有它
    m_vecTableRows.clear();                   // 20261011 ZJH 表格必须按新草稿重摆
    m_lstTableCameras.clear();    // 20261031 ZJH 相机候选也重比
    m_pAutoTuneResult->clear();   // 20261012 ZJH Q5 评审 B-9：上一个工位的一键调优汇总不留（新建、删了、工位没了都走这里）
    m_pAutoTuneResult->hide();            // 20261031 ZJH 收起汇总区
    setChip(m_pTeachWhy, QString(), 0);   // 20261013 ZJH Q9c 评审 B-M9：上一个工位的示教提示不留（新工位点示教会回「先记抓取位」）
    disarmTemplateChip();                  // 20261013 ZJH Q9c 评审 B-I1：模板切换的待确认作废
    setChip(m_pTplNote, QString(), 0);     // 20261031 ZJH 芯片旁那一句清掉
    setDeleteArmed(false);                 // 20261031 ZJH 删除退出待确认
    syncAll();                // 20261031 ZJH 整页按空白草稿刷
    emit progressChanged();   // 20261011 ZJH 工位下拉旁的入口回「新建」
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
    loadIoDevices();   // 20261014 ZJH Q10c 评审 B-m4：IO 设备、输出路数、采集序列与问题
    syncSyncRow();     // 20261014 ZJH 相机同步一行（设备候选）
    syncAcqRow();      // 20261014 ZJH 采集序列一行（候选与灰）
    syncStep1Problem();   // 20261014 ZJH 第 1 步原因行（序列可不可用）
}

// 20261031 ZJH 方案变了的真正处理：没建只换上下文，建过就读回方案里那份
void AsmWizardPage::doSolutionChanged() {
    m_bReloadQueued = false;  // 20261031 ZJH 排的这一拍到了
    if (!m_model.created()) {  // 20261031 ZJH 还没建
        // 20261011 ZJH 还没建：只换上下文（工位名、相机、通道），草稿不动
        m_model.setTextChannels(m_hooks.fnTextChannels ? m_hooks.fnTextChannels() : QStringList());   // 20261012 ZJH Q9a-T3
        loadIoDevices();   // 20261013 ZJH Q10a-T6 IO 设备（硬触发同步的候选）；20261014 ZJH 评审 B-S1 带输出路数
        // 20261031 ZJH 换工位名、相机、通道上下文
        m_model.setContext(m_hooks.fnStations ? m_hooks.fnStations() : QStringList(), m_hooks.fnCameras ? m_hooks.fnCameras() : QStringList(),
                           m_hooks.fnChannels ? m_hooks.fnChannels() : QStringList());
        const QSignalBlocker blk(m_pTable);  // 20261031 ZJH 刷第 1 步时挡住表的信号
        m_bSyncing = true;                   // 20261031 ZJH 程序化刷
        syncStep1();  // 20261031 ZJH 第 1 步跟新的候选
        m_bSyncing = false;                  // 20261031 ZJH 刷完
        syncHeader();                        // 20261031 ZJH 步骤签跟上
        return;       // 20261031 ZJH 草稿不动
    }
    reloadFromSolution();                    // 20261031 ZJH 建过：读回方案里那份
    if (m_model.created()) syncAll();        // 20261031 ZJH 工位还在才刷整页
}

// 20261031 ZJH 建过之后读回方案里那份：重取上下文，没有待生效的改动时草稿也换成它
void AsmWizardPage::reloadFromSolution() {
    if (!m_model.created()) return;                  // 20261031 ZJH 没建：没东西可读
    const QString strName = m_model.createdName();   // 20261011 ZJH 已建的工位
    assembly::AssemblyDef d;                         // 20261011 ZJH 方案里那份
    if (!m_hooks.fnDefOf || !m_hooks.fnDefOf(strName, &d)) {  // 20261031 ZJH 读不到 = 工位已不在方案里
        startNew();   // 20261011 ZJH 工位没了（别处删了 / 换了方案）：开空白
        showMessage(tr("工位「%1」已不在方案里：开了一张空白新建").arg(strName), 2);  // 20261031 ZJH 警告级说明
        return;       // 20261031 ZJH 已开空白
    }
    m_model.setTextChannels(m_hooks.fnTextChannels ? m_hooks.fnTextChannels() : QStringList());   // 20261012 ZJH Q9a-T3
    loadIoDevices();   // 20261013 ZJH Q10a-T6 IO 设备（硬触发同步的候选）；20261014 ZJH 评审 B-S1 带输出路数
    // 20261031 ZJH 换工位名、相机、通道上下文
    m_model.setContext(m_hooks.fnStations ? m_hooks.fnStations() : QStringList(), m_hooks.fnCameras ? m_hooks.fnCameras() : QStringList(),
                       m_hooks.fnChannels ? m_hooks.fnChannels() : QStringList());
    m_defApplied = d;                          // 20261011 ZJH Q2e 评审 B-I5：第 2–4 步按方案里这份摆
    if (!m_bApplyPending) m_model.setDef(d);   // 20261011 ZJH 有没应用的改动时不覆盖用户的草稿（同拍照位置表）
}

bool AsmWizardPage::inProgress() const { return m_model.created() && !m_bFinished; }  // 20261031 ZJH 建了、还没完成也没删
QString AsmWizardPage::progressName() const { return inProgress() ? m_model.createdName() : QString(); }  // 20261031 ZJH 进行中的工位名（没有为空）
QString AsmWizardPage::stationName() const { return m_model.created() ? m_model.createdName() : m_model.name(); }  // 20261031 ZJH 建过 = 已建的名，否则草稿名

// 20261031 ZJH 换页：模型说能去才去，往后走之前先让没应用的改动生效
void AsmWizardPage::goToStep(int nStep) {
    if (nStep == m_model.step()) {  // 20261031 ZJH 点的就是当前这一步
        syncHeader();   // 20261011 ZJH 点了当前那一签：按下态复原
        return;         // 20261031 ZJH 不换页
    }
    if (m_bApplyPending && nStep > m_model.step()) {   // 20261011 ZJH 往后走之前把没应用的改动生效
        m_pDebounce->stop();  // 20261031 ZJH 停手定时器别再到点生效第二次
        applyDraft();         // 20261031 ZJH 当场生效
    }
    if (!m_model.goTo(nStep)) {  // 20261031 ZJH 模型说去不了
        QString strWhy;   // 20261011 ZJH 去不了：说原因
        if (nStep > 1) m_model.canAdvance(nStep - 1, &strWhy);  // 20261031 ZJH 前一步的原因
        if (strWhy.isEmpty()) strWhy = tr("先把前面的步骤走完");         // 20261031 ZJH 没有具体原因时的通用说法
        showMessage(strWhy, 2);  // 20261031 ZJH 警告级说原因
        syncHeader();            // 20261031 ZJH 步骤签按下态复原
        return;                  // 20261031 ZJH 不换页
    }
    syncAll();                   // 20261031 ZJH 整页刷并翻到这一页
}

// 20261031 ZJH 按模型把各页的控件都刷一遍，再翻到当前步那一页
void AsmWizardPage::syncAll() {
    m_bSyncing = true;   // 20261011 ZJH 程序化刷控件：不当成用户改动
    syncHeader();        // 20261031 ZJH 步骤签与删除条
    syncStep1();         // 20261031 ZJH 第 1 步
    syncStep2();         // 20261031 ZJH 第 2 步
    syncStep3();         // 20261031 ZJH 第 3 步
    syncStep4();         // 20261031 ZJH 第 4 步（顺带第 5 步的门）
    m_bSyncing = false;  // 20261031 ZJH 刷完
    m_pPages->setCurrentIndex(m_model.step() - 1);   // 20261011 ZJH 当前这一页
}

// 20261031 ZJH 头部：步骤签的按下、打勾、能不能点，以及「另建一个」与删除条的显隐
void AsmWizardPage::syncHeader() {
    // 20261011 ZJH 步骤签：当前的按下、做完的打勾、走到过的（与下一步能去的）可点
    for (int i = 0; i < m_vecStepBtn.size(); ++i) {
        QPushButton* p = m_vecStepBtn.at(i);  // 20261031 ZJH 第 i 颗步骤签
        const int nStep = i + 1;                                          // 20261011 ZJH 这一签的步号
        const QString strLabel = p->property("stepLabel").toString();     // 20261011 ZJH 原字
        p->setText(strLabel);   // 20261028 ZJH P3-b：只写原字（做完的勾挪到图标）
        const bool bDone = nStep < m_model.reachedStep();   // 20261028 ZJH 这一步做完了
        if (p->icon().isNull() == bDone) p->setIcon(bDone ? themedIcon(QString::fromLatin1(icons::kCheck), IconTone::Ok) : QIcon());   // 20261028 ZJH 做完：绿勾（按下时自动取白；原字前的 ✓）；变了才设
        const QSignalBlocker blk(p);                        // 20261031 ZJH 摆的时候挡住它的信号
        p->setChecked(nStep == m_model.step());             // 20261031 ZJH 当前这一步按下
        // 20261031 ZJH 走到过的能点，下一步在建过且当前步合法时也能点
        const bool bReach = nStep <= m_model.reachedStep()
                            || (nStep == m_model.reachedStep() + 1 && m_model.created() && m_model.canAdvance(m_model.reachedStep(), nullptr));
        p->setEnabled(bReach);                      // 20261031 ZJH 能不能点
    }
    m_pNewAnother->setVisible(m_model.created());   // 20261011 ZJH 建过之后才有「另建一个」
    m_pDeleteBar->setVisible(m_model.created());    // 20261011 ZJH 建过之后才有删除
}

// 20261031 ZJH 第 1 步：工位名、模板芯片、平台、位置数与表、触发 / 同步 / 采集 / 运动各行、原因行
void AsmWizardPage::syncStep1() {
    const bool bCreated = m_model.created();  // 20261031 ZJH 建过没有
    // 20261011 ZJH 工位名（建了只读：名字进了位置工位名与标定目录）
    if (m_pName->text() != m_model.name()) m_pName->setText(m_model.name());
    m_pName->setReadOnly(bCreated);           // 20261031 ZJH 建过之后只读
    m_pName->setToolTip(bCreated ? tr("建好之后不能改名：名字进了位置工位名、标定目录与审计（起错名要删掉重建）") : tr("装配工位名（方案里唯一）"));  // 20261031 ZJH 悬停说明能不能改名
    syncTemplateChips();   // 20261013 ZJH Q9c-T6 四个模板芯片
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
    syncTriggerRow();  // 20261011 ZJH 触发来源下拉与通道（20261012 ZJH Q9a-T4 候选按来源种类、机器人请求说明）
    syncSyncRow();     // 20261013 ZJH Q10a-T6 相机同步
    syncAcqRow();      // 20261014 ZJH Q10c-T4 采集序列
    syncMotionRow();   // 20261012 ZJH Q9a-T3 运动输出、运动通道（候选按输出种类）、机械手协议区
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
    fillChoiceCombo(m_pTrigger, m_model.triggerChoices(), strId);   // 20261012 ZJH 目录变了才重填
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
                               "9 或 GRIP = 记抓取位；品种 1 起，0 = 不换）；做完视觉回「%2」，判 NG / 出错 / 忙回「%3」。x / y / rz 是运控平台前三根实轴的目标"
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
    fillChoiceCombo(m_pMotion, m_model.motionChoices(), strId);   // 20261012 ZJH 目录跟平台走（机械手要机械手平台）：变了才重填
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
            pRole->setItemData(pRole->count() - 1, tr("目标+对象：一个位置自己成一个点——拍到的是对象，目标是事先设好的基准图像位置（第 4 步「设为基准」）；只许固定安装"),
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
            });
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
        // 20261027 ZJH A2-a2b 定位方式（Mark 模板 / 找顶点）
        auto* pLoc = new QComboBox(m_pTable);
        guardWheel(pLoc);  // 20261031 ZJH 没焦点不吃滚轮
        pLoc->addItem(tr("Mark 模板"), QString());  // 20261031 ZJH 数据空 = Mark 模板
        pLoc->addItem(tr("找顶点"), QLatin1String(assembly::kAsmLocatorCorner));  // 20261031 ZJH 数据为找顶点的定位键
        pLoc->setItemData(1, tr("找顶点：两条边各拟合一条直线求交，角点 + 边 1 朝向当这个位置的点（不用训练 Mark；边缘来源可选 AI 边缘）"), Qt::ToolTipRole);  // 20261031 ZJH 找顶点的悬停说明
        pLoc->setCurrentIndex(p.strLocator.isEmpty() ? 0 : 1);                 // 20261031 ZJH 选中行里的定位方式
        connect(pLoc, qOverload<int>(&QComboBox::currentIndexChanged), this, [this, i, pLoc](int) {                // 20261031 ZJH 改了：只改模型
            if (m_bSyncing) return;  // 20261031 ZJH 程序化摆时不算
            const QString strLoc = pLoc->currentData().toString();   // 20261027 ZJH 选的
            editPosition(i, [strLoc](assembly::AsmPosition& q) { q.strLocator = strLoc; });                        // 20261031 ZJH 改这一行的定位方式
        });
        m_pTable->setCellWidget(i, 7, pLoc);   // 20261031 ZJH 第 7 列：定位方式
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

// 20261031 ZJH 第 1 步原因行与「下一步」：合法才能按，字随建没建换
void AsmWizardPage::syncStep1Problem() {
    QString strWhy;   // 20261011 ZJH 走不下去的原因
    const bool bOk = m_model.canAdvance(1, &strWhy);  // 20261031 ZJH 第 1 步合不合法
    if (bOk) setChip(m_pProblem, m_model.created() ? tr("改了停手 0.8 秒就生效") : tr("可以生成主干"), 0);  // 20261031 ZJH 合法：建过说停手生效，没建说可以生成
    else setChip(m_pProblem, strWhy, 3);              // 20261031 ZJH 不合法：错误级说原因
    m_pNext1->setEnabled(bOk);                        // 20261031 ZJH 合法才能按
    m_pNext1->setText(m_model.created() ? tr("下一步：主干与卡槽") : tr("下一步：生成主干"));                  // 20261031 ZJH 建过之后这颗只是翻页
}

// 20261031 ZJH 第 2 步：可选工段勾选、闭环能不能点、阶段板按方案那份摆
void AsmWizardPage::syncStep2() {
    const QVector<AsmWizardSection> vecSec = m_model.sections();   // 20261011 ZJH 闭环、复检（勾选按草稿：用户刚点的样子）
    if (vecSec.size() >= 2) {  // 20261031 ZJH 有闭环与复检两项
        const QSignalBlocker blkLoop(m_pLoop);                     // 20261031 ZJH 程序化摆：挡住闭环勾选的信号
        m_pLoop->setChecked(vecSec.at(0).bOn);                     // 20261031 ZJH 闭环勾不勾
        m_pLoop->setToolTip(vecSec.at(0).strNote);                 // 20261031 ZJH 闭环的说明
        const QSignalBlocker blkRe(m_pRecheck);                    // 20261031 ZJH 程序化摆：挡住复检勾选的信号
        m_pRecheck->setChecked(vecSec.at(1).bOn);                  // 20261031 ZJH 复检勾不勾（只显示）
        m_pRecheck->setToolTip(vecSec.at(1).strNote);              // 20261031 ZJH 复检的说明
    }
    m_pLoop->setEnabled(m_model.created() && !vecSec.isEmpty() && vecSec.at(0).bEditable);   // 20261013 ZJH Q9c-T6 贴装 / 只拾取：闭环开不了
    m_pNext2->setEnabled(m_model.created());                       // 20261031 ZJH 建过才能去第 3 步
    // 20261011 ZJH 阶段板：建过之后摆这个工位；工位名与定义都没变就不重排卡片。
    // 20261011 ZJH Q2e 评审 B-I5：按方案里现行那份摆（不是草稿）——草稿没生效前（忙时被拒、不合法）卡片与动作按钮要和运行时对得上
    if (!m_model.created()) return;
    const QByteArray key = defKey(m_model.createdName(), m_defApplied);  // 20261031 ZJH 工位名加方案那份定义的比对键
    if (QString::fromUtf8(key) == m_strBoardKey) return;                 // 20261031 ZJH 没变：不重排卡片
    m_strBoardKey = QString::fromUtf8(key);  // 20261031 ZJH 记下这次的键
    m_pBoard->setStation(m_model.createdName(), m_defApplied);           // 20261031 ZJH 阶段板摆这个工位
}

// 20261031 ZJH 第 3 步：标定表、基准位编辑区的相机下拉与编辑区、「全部开始」的门
void AsmWizardPage::syncStep3() {
    m_bUntrainedDirty = true;   // 20261023 ZJH P2-f1 进第 3 步：标定来源的 Mark 重问一次（可能刚从模板制作页训完回来）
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
    m_pNext3->setEnabled(m_model.created());  // 20261031 ZJH 建过才能去第 4 步
    refreshCalibGate();                       // 20261031 ZJH 「全部开始」的门跟上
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

// 20261031 ZJH 第 4 步：一键调优门、基准行、去训练 Mark 按钮，以及汇总与试跑门
void AsmWizardPage::syncStep4() {
    // 20261011 ZJH 一键调优（Q5）；20261012 ZJH Q5-T7：能调的工具由组合根按方案数（没建时不问）；Q5 评审 B-8：连同忙态一起在 refreshTuneGate 里摆
    refreshTuneGate();
    syncRefRows();   // 20261026 ZJH P2-g3 目标+对象的基准行
    // 20261011 ZJH 去训练 Mark：每个位置一颗（位置变了才重摆；旧按钮 deleteLater，不在它们自己的信号里删）
    const assembly::AssemblyDef& defShown = m_model.created() ? m_defApplied : m_model.def();   // 20261011 ZJH Q2e 评审 B-I5：按方案里那份（位置工位名是真的）
    QStringList lstPos;  // 20261031 ZJH 每个位置的比对键
    // 20261026 ZJH P2-f2c 评审次要 9：键带用途（改用途后第 4 步要重摆：标定点不列）；20261027 ZJH A2-a2b 也带定位方式（找顶点不列）
    for (const assembly::AsmPosition& p : defShown.vecPositions) {
        lstPos << p.strName + QLatin1Char('|') + p.strStation + QLatin1Char('|') + QString::number(static_cast<int>(p.eRole)) + QLatin1Char('|') + p.strLocator;  // 20261031 ZJH 键 = 位置名、位置工位、用途、定位方式
    }
    if (lstPos != m_lstTrainPositions) {  // 20261031 ZJH 位置变了才重摆按钮
        m_lstTrainPositions = lstPos;     // 20261031 ZJH 记下这次摆的位置
        for (QPushButton* b : m_pTrainBox->findChildren<QPushButton*>(QString(), Qt::FindDirectChildrenOnly)) {  // 20261031 ZJH 旧按钮逐个摘掉
            m_pTrainLay->removeWidget(b);  // 20261031 ZJH 先从布局里摘下
            b->hide();                     // 20261031 ZJH 先藏起
            b->deleteLater();              // 20261031 ZJH 推到下一拍删
        }
        for (const assembly::AsmPosition& p : defShown.vecPositions) {  // 20261031 ZJH 每个位置一颗
            if (p.eRole == assembly::AsmRole::Calib) continue;   // 20261026 ZJH P2-f2c：标定点的 Mark 在第 3 步训
            if (!p.strLocator.isEmpty()) continue;               // 20261027 ZJH A2-a2b 找顶点不用训练 Mark（两个框在位置工位的流程里调）
            const QString strSt = positionStationOf(p);   // 20261011 ZJH 位置工位（20261023 ZJH P2-f1 拼法收进 positionStationOf，与第 3 步同一处）
            auto* b = new QPushButton(tr("去训练「%1」的 Mark（%2）").arg(p.strName, strSt), m_pTrainBox);  // 20261031 ZJH 按钮字点名位置与位置工位
            b->setProperty("position", p.strName);        // 20261031 ZJH 记下位置名，用例按它找
            const QString strNode = p.strMarkNode;        // 20261031 ZJH 这个位置的 Mark 节点
            connect(b, &QPushButton::clicked, this, [this, strSt, strNode] { emit templateRequested(strSt, strNode); });  // 20261031 ZJH 点了请宿主跳模板制作页选中这一条
            m_pTrainLay->addWidget(b);                    // 20261031 ZJH 加进容器
        }
    }
    for (QPushButton* b : m_pTrainBox->findChildren<QPushButton*>(QString(), Qt::FindDirectChildrenOnly)) b->setEnabled(m_model.created());  // 20261031 ZJH 建过才能去训练（位置工位建了才有）
    m_pTrialSummary->setText(asmTrialSummaryText(asmTrialSummary(m_model.trialRuns())));  // 20261031 ZJH 试跑汇总全文
    refreshTrialGate();  // 20261031 ZJH 试跑门与完成按钮跟上
}

// ============================================================================
// 改动与应用
// ============================================================================

void AsmWizardPage::onDraftChanged() {
    syncStep1Problem();   // 20261011 ZJH 原因行与「下一步」跟上
    syncHeader();         // 20261011 ZJH 步骤签能不能点
    if (!m_model.created()) return;   // 20261011 ZJH 还没建：只是草稿
    m_bApplyPending = true;           // 20261011 ZJH 建过：停手 0.8 s 写进方案
    m_pDebounce->start();             // 20261031 ZJH 停手定时器重新计时
}

// 20261031 ZJH 停手定时器到点：合法且与方案不同才经钩子写进方案，生效后读回重摆
void AsmWizardPage::applyDraft() {
    if (!m_model.created() || !m_bApplyPending) return;  // 20261031 ZJH 没建或没有待生效的改动
    QString strWhy;   // 20261011 ZJH 不合法：说原因、等接着改（中间态必然不合法：加了一行目标、它的对象还没配上）
    if (!m_model.canAdvance(1, &strWhy)) {               // 20261031 ZJH 草稿还不合法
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
        syncHeader();             // 20261031 ZJH 步骤签跟上
        return;                   // 20261031 ZJH 不调钩子
    }
    if (!m_hooks.fnApplyDef) {    // 20261031 ZJH 改设置的钩子没接上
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
    if (!m_model.created()) return;  // 20261031 ZJH 读回发现工位没了：已回空白
    syncAll();                       // 20261031 ZJH 整页控件按新的那份刷
    QString strMsg = strErr.isEmpty() ? tr("已生效") : tr("已生效；%1").arg(strErr);   // 20261012 ZJH 提示行
    if (bPlatformChanged) strMsg += tr("；运控平台改了：已做的标定是按原来的平台标的，到第 3 步重标");      // 20261031 ZJH 平台改了要提示重标
    showMessage(strMsg, (strErr.isEmpty() && !bPlatformChanged) ? 1 : 2);       // 20261031 ZJH 干净生效报成功，带警告或平台改了报警告
}

// 20261031 ZJH 第 1 步「下一步：生成主干」：没建就建，建过先生效没应用的改动，再去第 2 步
void AsmWizardPage::onGenerate() {
    QString strWhy;   // 20261011 ZJH 第 1 步走不下去的原因
    if (!m_model.canAdvance(1, &strWhy)) {  // 20261031 ZJH 第 1 步还不合法
        showMessage(strWhy, 3);             // 20261031 ZJH 错误级说原因
        syncStep1Problem();                 // 20261031 ZJH 原因行跟上
        return;  // 20261031 ZJH 不往下走
    }
    if (!m_model.created()) {               // 20261031 ZJH 还没建：新建
        if (!m_hooks.fnCreate) {            // 20261031 ZJH 新建钩子没接上
            showMessage(tr("没接上：新建装配工位"), 3);     // 20261031 ZJH 错误级
            return;  // 20261031 ZJH 建不了
        }
        const QString strName = m_model.name();   // 20261011 ZJH 草稿名
        QString strErr;  // 20261031 ZJH 建不成的原因（建成也可能带一句警告）
        const QByteArray baUndo = m_fnUndoBegin ? m_fnUndoBegin() : QByteArray();   // 20261025 ZJH P2-b5a：改前
        // 20261026 ZJH P2-f2a（裁定 P2f2-1）：新建时每台相机补一个标定点（标定看它自己的 Mark，不借产品 Mark）；建好后表里看得到、可以删
        assembly::AssemblyDef defCreate = m_model.def();
        assembly::addMissingCalibPoints(&defCreate);  // 20261031 ZJH 每台相机补一个标定点
        const bool bCreated = m_hooks.fnCreate(strName, defCreate, &strErr);    // 20261025 ZJH 新建（全量重装）
        if (m_fnUndoEnd) m_fnUndoEnd(tr("新建装配工位「%1」").arg(strName), baUndo);   // 20261025 ZJH 一步（没建成：方案原样，不压）
        if (!bCreated) {  // 20261031 ZJH 没建成
            showMessage(tr("没建成：%1").arg(strErr), 3);  // 20261031 ZJH 错误级说原因
            return;                     // 20261031 ZJH 留在第 1 步
        }
        m_model.markCreated(strName);   // 20261011 ZJH 已建、名字锁住
        m_bApplyPending = false;        // 20261031 ZJH 建时已整份写进方案，没有待生效的
        reloadFromSolution();           // 20261011 ZJH 读回带位置工位名的那份
        if (!m_model.created()) return;  // 20261031 ZJH 读回发现工位没了：已回空白
        emit progressChanged();         // 20261011 ZJH 工位下拉旁的入口改成「装配向导：<名>」
        // 20261031 ZJH 建成：没警告报成功，带了就警告级报出
        showMessage(strErr.isEmpty() ? tr("已建「%1」：主干与位置工位都进了方案").arg(strName) : tr("已建「%1」；%2").arg(strName, strErr),
                    strErr.isEmpty() ? 1 : 2);
    } else if (m_bApplyPending) {       // 20261031 ZJH 建过且有没应用的改动
        m_pDebounce->stop();   // 20261011 ZJH 建过：先把没应用的改动生效
        applyDraft();          // 20261031 ZJH 当场生效
    }
    goToStep(2);               // 20261031 ZJH 去第 2 步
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
    if (m_bUntrainedDirty) {   // 20261023 ZJH 评审 A-2：只在进第 3 步、页面露面、点「全部开始」时重算（问一次要重列全方案模板清单，轮询每 200 ms 不重算）
        m_vecUntrainedCache = m_model.created() ? untrainedCalibSources(defNow) : QVector<assembly::AsmPosition>();   // 20261023 ZJH 没训的来源
        m_bUntrainedDirty = false;   // 20261023 ZJH 算过了
    }
    const QVector<assembly::AsmPosition>& vecUntrained = m_vecUntrainedCache;   // 20261023 ZJH 这一回用的
    syncCalibMarkRow(vecUntrained);   // 20261023 ZJH 「训练」按钮一行跟上（没变不重摆）
    if (strWhy.isEmpty() && !vecUntrained.isEmpty()) {   // 20261023 ZJH 产线能发、也有能标的相机，只差 Mark：门上点名（产线不能发时先说那一条）
        QStringList lstNames;   // 20261023 ZJH 没训的位置名
        for (const assembly::AsmPosition& p : vecUntrained) lstNames << p.strName;   // 20261023 ZJH 逐个收名字
        strWhy = tr("「%1」的 Mark 还没训练：标定走位要拍它，先点上面的「训练」").arg(lstNames.join(tr("、")));   // 20261023 ZJH 原因写全部没训的
    }
    if (m_eBusy == Busy::Calib) strWhy = tr("标定进行中…");             // 20261031 ZJH 标定在跑
    else if (m_eBusy == Busy::Tune) strWhy = tr("一键调优在跑：跑完再标定");   // 20261012 ZJH Q5 评审 B-8
    m_pCalibStart->setEnabled(strWhy.isEmpty());                   // 20261031 ZJH 没有任何原因才能按
    // 20261014 ZJH Q10b 评审 B-I4：说法分安装方式
    const QString strAll = tr("一次走完全部相机（固定相机：标定点或对象位置；随动 / 眼在手上：世界里固定的 Mark）");
    m_pCalibStart->setToolTip(strWhy.isEmpty() ? strAll : strWhy);  // 20261031 ZJH 能按说做什么，不能按说原因
    setChip(m_pCalibWhy, strWhy.isEmpty() ? strAll : strWhy, strWhy.isEmpty() ? 0 : 2);  // 20261031 ZJH 旁边一行同样写，有原因就警告色
}

// 20261031 ZJH 某个位置的位置工位名
QString AsmWizardPage::positionStationOf(const assembly::AsmPosition& p) const {
    // 20261023 ZJH P2-f1 位置工位名：表里写了用它，没写按装配工位名拼（第 3 步「训练」、第 4 步「去训练 Mark」、开始门三处同一个拼法）
    return p.strStation.isEmpty() ? assembly::positionStationName(stationName(), p.strName) : p.strStation;
}

// 20261031 ZJH 标定来源里 Mark 还没训的位置（钩子没接上不核，交回空）
QVector<assembly::AsmPosition> AsmWizardPage::untrainedCalibSources(const assembly::AssemblyDef& def) const {
    if (!m_hooks.fnMarkTrained) return {};   // 20261023 ZJH P2-f1 没接上训没训的问法：不核（同原来的门），交回空
    // 20261023 ZJH 按标定同一套来源规则逐个问组合根；交回没训的来源位置
    return assembly::asmCalibUntrainedSources(def, [this, &def](const assembly::AsmPosition& p) {
        // 20261023 ZJH 位置工位 + Mark 节点、按这个装配工位的当前品种（评审 A-1：走位下发的就是它）训过没有
        return m_hooks.fnMarkTrained(positionStationOf(p), p.strMarkNode, def.nProduct);
    });
}

// 20261031 ZJH 第 3 步「标定用的 Mark」一行：只列没训的，列表没变不重摆
void AsmWizardPage::syncCalibMarkRow(const QVector<assembly::AsmPosition>& vecUntrained) {
    QStringList lstKeys;   // 20261023 ZJH P2-f1 这一回该列的「位置名|位置工位」
    for (const assembly::AsmPosition& p : vecUntrained) lstKeys << p.strName + QLatin1Char('|') + p.strStation;   // 20261023 ZJH 逐个拼键
    m_pCalibMarkRow->setVisible(!vecUntrained.isEmpty());   // 20261023 ZJH 全训过就藏起来
    if (lstKeys == m_lstCalibMarkKeys) return;              // 20261023 ZJH 没变不重摆（轮询每一跳都来）
    m_lstCalibMarkKeys = lstKeys;                           // 20261023 ZJH 记下这一回摆的是哪些
    // 20261023 ZJH 旧按钮拿掉（同第 4 步：先藏、deleteLater，不在它们自己的信号里删）；那行标签是 QLabel，不在 QPushButton 里
    for (QPushButton* b : m_pCalibMarkRow->findChildren<QPushButton*>(QString(), Qt::FindDirectChildrenOnly)) {
        m_pCalibMarkLay->removeWidget(b);   // 20261023 ZJH 先从布局里摘
        b->hide();                          // 20261023 ZJH 等删的这一拍不露、用例也跳过它
        b->deleteLater();                   // 20261023 ZJH 回到事件循环再删
    }
    for (const assembly::AsmPosition& p : vecUntrained) {   // 20261023 ZJH 每个没训的来源一颗
        const QString strSt = positionStationOf(p);          // 20261023 ZJH 位置工位
        auto* b = new QPushButton(tr("训练「%1」的 Mark").arg(p.strName), m_pCalibMarkRow);   // 20261023 ZJH 按钮挂在这一行上
        b->setProperty("position", p.strName);   // 20261023 ZJH 界面用例按位置名找
        b->setToolTip(tr("到模板制作页框住「%1」（%2）的 Mark 训练；训好回来「全部开始」就放开").arg(p.strName, strSt));   // 20261023 ZJH 说点了去哪、回来会怎样
        const QString strNode = p.strMarkNode;   // 20261023 ZJH Mark 节点
        // 20261023 ZJH 点了：与第 4 步「去训练 Mark」同一个信号，运行画面跳模板制作页选中这一条
        connect(b, &QPushButton::clicked, this, [this, strSt, strNode] { emit templateRequested(strSt, strNode); });
        m_pCalibMarkLay->addWidget(b, 0, Qt::AlignLeft);   // 20261023 ZJH 一颗一行、靠左
    }
}

// 20261031 ZJH 第 5 步的门：「试跑」能不能按与原因、拾取示教一行、「完成」能不能按
void AsmWizardPage::refreshTrialGate() {
    QString strWhy = lineBlockedWhy();   // 20261011 ZJH 产线发不了的原因
    if (m_eBusy == Busy::Trial) strWhy = tr("试跑中：还剩 %1 次").arg(m_nTrialLeft);  // 20261031 ZJH 试跑中：报剩几次
    else if (m_eBusy == Busy::Calib) strWhy = tr("标定进行中…");        // 20261031 ZJH 标定在跑
    else if (m_eBusy == Busy::Tune) strWhy = tr("一键调优在跑：跑完再试跑");   // 20261012 ZJH Q5 评审 B-8
    else if (m_eBusy == Busy::Teach) strWhy = tr("拾取示教进行中…");   // 20261013 ZJH Q9c-T6
    else if (m_eBusy == Busy::PickTry) strWhy = tr("拾取进行中…");      // 20261013 ZJH Q9c 评审 B-I2
    // 20261026 ZJH P2-g3（裁定 P2g-5）：有目标+对象位置没设基准——试跑的「计算」会被拒，门上先点名
    if (strWhy.isEmpty() && m_model.created() && m_hooks.fnVarsOf) {
        assembly::AsmVarsData v;   // 20261026 ZJH 此刻的引擎变量
        // 20261031 ZJH 读得到引擎变量才核基准
        if (m_hooks.fnVarsOf(m_model.createdName(), &v, nullptr)) {
            const QString strNoRef = assembly::asmMissingReference(m_defApplied, v);  // 20261031 ZJH 第一个还没设基准的目标+对象位置（空 = 都设了）
            if (!strNoRef.isEmpty()) strWhy = tr("位置「%1」还没设基准：在第 4 步设为基准").arg(strNoRef);  // 20261031 ZJH 点名它，叫用户回第 4 步设
        }
    }
    m_pTrial->setEnabled(strWhy.isEmpty());  // 20261031 ZJH 没有任何原因才能试跑
    // 20261013 ZJH Q9c-T6 只拾取：每次发「拾取」（要先示教）
    const bool bCore = (m_model.created() ? m_defApplied : m_model.def()).hasCore();
    m_pTrial->setText(bCore ? tr("试跑（拍目标 → 拍对象 → 计算，不下发运动）") : tr("试跑（拾取：拍料 → 求抓取位姿，不下发运动）"));  // 20261031 ZJH 按钮字随模板换：有核心段三发，只拾取一发
    // 20261031 ZJH 能按时悬停说这次试跑发什么、不动什么，不能按时说原因
    m_pTrial->setToolTip(strWhy.isEmpty() ? (bCore ? tr("每次依次发「拍目标」「拍对象」「计算」并等各自完成：只拍照与计算，不动平台、不写 PLC")
                                                   : tr("每次发「拾取」并等完成：只拍料与求抓取位姿，不动平台、不写 PLC（先在上面示教）"))
                                        : strWhy);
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
    setChip(m_pTrialWhy, strWhy, strWhy.isEmpty() ? 0 : 2);  // 20261031 ZJH 试跑旁的原因行，有原因就警告色
    QString strFinish;   // 20261011 ZJH 完成不能按的原因
    const bool bFinish = m_model.canFinish(&strFinish) && m_eBusy == Busy::None;                        // 20261031 ZJH 能完成：模型说可以且手上没事
    m_pFinish->setEnabled(bFinish);  // 20261031 ZJH 「完成」亮不亮
    m_pFinish->setToolTip(bFinish ? tr("回工作台并选中这个工位") : strFinish);  // 20261031 ZJH 能按说去向，不能按说原因
    refreshTuneGate();   // 20261012 ZJH Q5 评审 B-8：忙态一变这里都会被调——一键调优的门跟着摆
}

// 20261031 ZJH 第 4 步目标+对象的基准行：位置变了才重摆，字与能不能点每次都刷
void AsmWizardPage::syncRefRows() {
    if (!m_pRefBox) return;  // 20261031 ZJH 第 4 步还没建
    const assembly::AssemblyDef& def = m_model.created() ? m_defApplied : m_model.def();   // 20261026 ZJH 方案里那份（位置工位名是真的）
    QStringList lstRef;   // 20261026 ZJH 目标+对象位置（名|位置工位）
    for (const assembly::AsmPosition& p : def.vecPositions) {  // 20261031 ZJH 收集所有目标+对象位置
        if (p.eRole == assembly::AsmRole::TargetRef) lstRef << p.strName + QLatin1Char('|') + p.strStation;  // 20261031 ZJH 用「位置名|位置工位」作比对键
    }
    if (lstRef != m_lstRefRows) {   // 20261026 ZJH 位置变了：重摆（旧行先藏、deleteLater，不在它们自己的信号里删）
        m_lstRefRows = lstRef;      // 20261031 ZJH 记下这次摆的位置
        for (QWidget* w : m_pRefBox->findChildren<QWidget*>(QString(), Qt::FindDirectChildrenOnly)) {  // 20261031 ZJH 旧行逐个摘掉
            m_pRefLay->removeWidget(w);     // 20261031 ZJH 先从布局里摘下
            w->setProperty("gone", true);   // 20261026 ZJH 等着删：刷字、用例口子都跳过它
            w->setObjectName(QString());    // 20261031 ZJH 清掉对象名，免得按名字找到它
            w->hide();                      // 20261031 ZJH 先藏起
            w->deleteLater();               // 20261031 ZJH 推到下一拍删（可能正在它自己的信号里）
        }
        for (const assembly::AsmPosition& p : def.vecPositions) {  // 20261031 ZJH 按位置逐个建一行
            if (p.eRole != assembly::AsmRole::TargetRef) continue;  // 20261031 ZJH 只给目标+对象位置建
            const QString strPos = p.strName;   // 20261026 ZJH 这一行的位置
            auto* pRow = new QWidget(m_pRefBox);                    // 20261031 ZJH 这一行的容器
            pRow->setObjectName(QStringLiteral("wizRef_") + strPos);  // 20261031 ZJH 对象名带位置名，按位置找这一行
            pRow->setProperty("position", strPos);                    // 20261031 ZJH 记下位置名，刷字时用
            auto* pH = new QHBoxLayout(pRow);                       // 20261031 ZJH 横排
            pH->setContentsMargins(0, 0, 0, 0);                     // 20261031 ZJH 行内不留边
            auto* pText = new ElidedChip(pRow);                     // 20261031 ZJH 左边一句基准说明（会让路）
            pText->setObjectName(QStringLiteral("wizRefText"));     // 20261031 ZJH 按名字找它刷字
            pH->addWidget(pText, 1);  // 20261031 ZJH 说明占满剩余宽度
            auto* pLast = new QPushButton(tr("设为基准（当前这件）"), pRow);  // 20261031 ZJH 设为基准：取最近一拍的对象位姿
            pLast->setObjectName(QStringLiteral("wizRefLast"));     // 20261031 ZJH 用例按名字找它
            pLast->setToolTip(tr("把这个位置最近一拍的对象位姿设为基准：先把件放在要对准的位置、拍一次对象"));  // 20261031 ZJH 怎么用
            connect(pLast, &QPushButton::clicked, this, [this, strPos] { onSetReference(strPos, 0); });  // 20261031 ZJH 点了按模式 0 设基准
            pH->addWidget(pLast);  // 20261031 ZJH 摆进这一行
            auto* pCenter = new QPushButton(tr("用图像中心"), pRow);             // 20261031 ZJH 用图像中心作基准
            pCenter->setObjectName(QStringLiteral("wizRefCenter"));         // 20261031 ZJH 用例按名字找它
            pCenter->setToolTip(tr("基准 = 这台相机最近一帧的图像中心、角度 0"));             // 20261031 ZJH 怎么算
            connect(pCenter, &QPushButton::clicked, this, [this, strPos] { onSetReference(strPos, 1); });  // 20261031 ZJH 点了按模式 1 设基准
            pH->addWidget(pCenter);  // 20261031 ZJH 摆进这一行
            const char* arrSpin[3] = {"wizRefX", "wizRefY", "wizRefA"};   // 20261026 ZJH 三个数框（像素、像素、度）
            for (int k = 0; k < 3; ++k) {  // 20261031 ZJH 三个数框依次建
                auto* pSpin = new QDoubleSpinBox(pRow);                   // 20261031 ZJH 手填的数
                pSpin->setObjectName(QLatin1String(arrSpin[k]));          // 20261031 ZJH 按名字找它取值
                pSpin->setDecimals(3);     // 20261031 ZJH 三位小数
                pSpin->setRange(k < 2 ? -100000.0 : -360.0, k < 2 ? 100000.0 : 360.0);  // 20261031 ZJH 前两个是像素坐标，第三个是角度
                pSpin->setSuffix(k < 2 ? tr(" px") : tr(" °"));           // 20261031 ZJH 单位后缀
                guardWheel(pSpin);         // 20261031 ZJH 没焦点不吃滚轮
                pH->addWidget(pSpin);      // 20261031 ZJH 摆进这一行
            }
            auto* pSet = new QPushButton(tr("填入"), pRow);  // 20261031 ZJH 填入：用左边三个数
            pSet->setObjectName(QStringLiteral("wizRefSet"));  // 20261031 ZJH 用例按名字找它
            pSet->setToolTip(tr("基准 = 左边三个数（像素列、像素行、角度）"));    // 20261031 ZJH 怎么用
            connect(pSet, &QPushButton::clicked, this, [this, strPos] { onSetReference(strPos, 2); });  // 20261031 ZJH 点了按模式 2 设基准
            pH->addWidget(pSet);  // 20261031 ZJH 摆进这一行
            m_pRefLay->addWidget(pRow);                        // 20261031 ZJH 这一行加进容器
        }
    }
    // 20261026 ZJH 字与能不能点（每次刷：试跑 / 生产拍了新的一件、设了基准、产线起停）
    assembly::AsmVarsData v;   // 20261026 ZJH 此刻的引擎变量
    const bool bVars = m_model.created() && m_hooks.fnVarsOf && m_hooks.fnVarsOf(m_model.createdName(), &v, nullptr);  // 20261031 ZJH 建过、钩子接上且读得到变量（工位已装配上）
    const bool bFree = bVars && static_cast<bool>(m_hooks.fnSetReference) && m_eBusy == Busy::None;   // 20261026 ZJH 能设
    const QString strWhyNot = !m_model.created() ? tr("先建工位") : !bVars ? tr("这个工位还没装配上：先按顶栏「启动」") : tr("忙：等手上的事做完");   // 20261031 ZJH 不能设时的原因：没建、没装配上或忙
    for (QWidget* pRow : m_pRefBox->findChildren<QWidget*>(QString(), Qt::FindDirectChildrenOnly)) {                   // 20261031 ZJH 逐行刷字与按钮
        if (pRow->property("gone").toBool()) continue;   // 20261026 ZJH 等着删的旧行
        const QString strPos = pRow->property("position").toString();  // 20261031 ZJH 这一行的位置名
        auto* pText = dynamic_cast<ElidedChip*>(pRow->findChild<QWidget*>(QStringLiteral("wizRefText")));   // 20261026 ZJH ElidedChip 没有 Q_OBJECT：按 QWidget 找
        if (pText) {                  // 20261031 ZJH 有说明那一格才刷字
            assembly::AsmRefPose r;   // 20261027 ZJH 评审重要 1：按位置工位名找、核相机
            const assembly::AsmPosition* pPosDef = def.positionNamed(strPos);  // 20261031 ZJH 方案里这个位置
            if (bVars && pPosDef && assembly::asmRefOf(*pPosDef, v, &r)) {     // 20261031 ZJH 读得到这个位置的基准
                pText->setChipText(tr("「%1」的基准：(%2, %3, %4°)").arg(strPos).arg(r.dX, 0, 'f', 3).arg(r.dY, 0, 'f', 3).arg(r.dDeg, 0, 'f', 3));  // 20261031 ZJH 报出基准三个数
            } else {  // 20261031 ZJH 没读到基准
                pText->setChipText(tr("「%1」还没设基准（试跑与生产前要设）").arg(strPos));     // 20261031 ZJH 提示还没设
            }
        }
        for (QPushButton* b : pRow->findChildren<QPushButton*>()) {            // 20261031 ZJH 这一行的三颗按钮
            if (!b->property("tipNormal").isValid()) b->setProperty("tipNormal", b->toolTip());   // 20261027 ZJH 评审次要 7：记下原来的说明（能点时还原）
            b->setEnabled(bFree);  // 20261031 ZJH 能设才亮
            b->setToolTip(bFree ? b->property("tipNormal").toString() : strWhyNot);               // 20261031 ZJH 能点还原原说明，不能点说原因
        }
    }
}

// 20261031 ZJH 设基准：按模式取位姿（0 当前这件、1 图像中心、2 填的数），经钩子写进当前品种
void AsmWizardPage::onSetReference(const QString& strPosition, int nMode) {
    if (!m_hooks.fnSetReference || !m_hooks.fnVarsOf || !m_model.created()) return;  // 20261031 ZJH 钩子没接上或还没建：不做
    assembly::AsmVarsData v;   // 20261026 ZJH 此刻的引擎变量
    QString strProduct;        // 20261026 ZJH 此刻的品种（基准随品种）
    if (!m_hooks.fnVarsOf(m_model.createdName(), &v, &strProduct)) {                 // 20261031 ZJH 读引擎变量与当前品种，读不到 = 没装配上
        showMessage(tr("这个工位还没装配上：先按顶栏「启动」"), 3);  // 20261031 ZJH 错误级说怎么办
        return;                // 20261031 ZJH 设不了
    }
    const assembly::AsmPosition* pPos = m_defApplied.positionNamed(strPosition);   // 20261026 ZJH 这个位置
    if (!pPos) return;  // 20261031 ZJH 方案里没有这个位置
    align::Pose pose;   // 20261026 ZJH 要设的基准
    QString strWhy;     // 20261026 ZJH 设不了的原因
    if (nMode == 0) {   // 20261026 ZJH 当前这件
        if (!assembly::asmReferenceFromLastShot(m_defApplied, v, strPosition, &pose, &strWhy)) {  // 20261031 ZJH 取这个位置最近一拍的对象位姿，取不到说原因
            showMessage(strWhy, 3);  // 20261031 ZJH 错误级说原因
            return;                  // 20261031 ZJH 设不了
        }
    } else if (nMode == 1) {   // 20261026 ZJH 图像中心（像素中心在整数坐标上：中心 = (宽 − 1) / 2）
        const QSize sz = m_hooks.fnImageSize ? m_hooks.fnImageSize(positionStationOf(*pPos)) : QSize();  // 20261031 ZJH 这个位置工位最近一帧的图幅（钩子没接上为空）
        if (sz.width() <= 0 || sz.height() <= 0) {  // 20261031 ZJH 还没有图
            showMessage(tr("位置「%1」还没有图：先拍一次对象（或启动产线）").arg(strPosition), 3);  // 20261031 ZJH 叫用户先拍一次
            return;  // 20261031 ZJH 设不了
        }
        pose = align::Pose{(sz.width() - 1) / 2.0, (sz.height() - 1) / 2.0, 0.0};  // 20261031 ZJH 基准 = 图像中心、角度 0
    } else {   // 20261026 ZJH 填的数
        QWidget* pRow = m_pRefBox->findChild<QWidget*>(QStringLiteral("wizRef_") + strPosition);  // 20261031 ZJH 找这个位置的那一行
        auto* pX = pRow ? pRow->findChild<QDoubleSpinBox*>(QStringLiteral("wizRefX")) : nullptr;  // 20261031 ZJH X 框
        auto* pY = pRow ? pRow->findChild<QDoubleSpinBox*>(QStringLiteral("wizRefY")) : nullptr;  // 20261031 ZJH Y 框
        auto* pA = pRow ? pRow->findChild<QDoubleSpinBox*>(QStringLiteral("wizRefA")) : nullptr;  // 20261031 ZJH 角度框
        if (!pX || !pY || !pA) return;  // 20261031 ZJH 缺框：不设
        pose = align::Pose{pX->value(), pY->value(), pA->value()};  // 20261031 ZJH 基准 = 三个框的数
    }
    if (!m_hooks.fnSetReference(m_model.createdName(), strProduct, strPosition, pose, &strWhy)) {  // 20261031 ZJH 写进当前品种，失败说原因
        showMessage(tr("没设上：%1").arg(strWhy), 3);                   // 20261031 ZJH 错误级说原因
    } else {  // 20261031 ZJH 设上了
        showMessage(tr("「%1」的基准设为 (%2, %3, %4°)").arg(strPosition).arg(pose.dX, 0, 'f', 3).arg(pose.dY, 0, 'f', 3).arg(pose.dDeg, 0, 'f', 3), 1);  // 20261031 ZJH 成功级报出设的数
    }
    syncRefRows();  // 20261031 ZJH 基准行的字跟上
    refreshTrialGate();  // 20261031 ZJH 试跑门跟上（没设基准时灰着）
}

// 20261031 ZJH 用例口子：某个位置那一行的基准说明（没有这一行为空）
QString AsmWizardPage::refRowText(const QString& strPosition) const {
    QWidget* pRow = m_pRefBox ? m_pRefBox->findChild<QWidget*>(QStringLiteral("wizRef_") + strPosition) : nullptr;       // 20261031 ZJH 按名字找这一行
    auto* pText = pRow ? dynamic_cast<ElidedChip*>(pRow->findChild<QWidget*>(QStringLiteral("wizRefText"))) : nullptr;   // 20261026 ZJH 同上
    return pText ? pText->chipText() : QString();  // 20261031 ZJH 交回说明的字
}

// 20261031 ZJH 用例口子：按某个位置那一行的三颗按钮之一（灰着或没有返回假）
bool AsmWizardPage::pressRefUi(const QString& strPosition, int nMode) {
    QWidget* pRow = m_pRefBox ? m_pRefBox->findChild<QWidget*>(QStringLiteral("wizRef_") + strPosition) : nullptr;  // 20261031 ZJH 按名字找这一行
    const char* arrName[3] = {"wizRefLast", "wizRefCenter", "wizRefSet"};  // 20261031 ZJH 三种模式对应的按钮名
    if (!pRow || nMode < 0 || nMode > 2) return false;                     // 20261031 ZJH 没有这一行或模式越界
    auto* b = pRow->findChild<QPushButton*>(QLatin1String(arrName[nMode]));  // 20261031 ZJH 按名字找那颗按钮
    if (!b || !b->isEnabled()) return false;  // 20261031 ZJH 没有或灰着
    b->click();   // 20261026 ZJH 与点按钮同一条路
    return true;  // 20261031 ZJH 按到了
}

// 20261031 ZJH 用例口子：在某个位置那一行三个数框里填数
bool AsmWizardPage::setRefSpinsUi(const QString& strPosition, double dX, double dY, double dDeg) {
    QWidget* pRow = m_pRefBox ? m_pRefBox->findChild<QWidget*>(QStringLiteral("wizRef_") + strPosition) : nullptr;  // 20261031 ZJH 按名字找这一行
    if (!pRow) return false;  // 20261031 ZJH 没有这一行
    const char* arrSpin[3] = {"wizRefX", "wizRefY", "wizRefA"};  // 20261031 ZJH 三个框的名字
    const double arrVal[3] = {dX, dY, dDeg};                     // 20261031 ZJH 依次要填的数
    for (int k = 0; k < 3; ++k) {  // 20261031 ZJH 逐框填
        auto* pSpin = pRow->findChild<QDoubleSpinBox*>(QLatin1String(arrSpin[k]));  // 20261031 ZJH 按名字找这个框
        if (!pSpin) return false;  // 20261031 ZJH 缺框
        pSpin->setValue(arrVal[k]);  // 20261031 ZJH 填数
    }
    return true;                     // 20261031 ZJH 都填上了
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
    // 20261012 ZJH Q5 评审 B-8：试跑 / 标定 / 别的装配工位动作进行中不调——写参当场热更新，试跑汇总会混着两套参数、标定走位中途换参
    if (tune.bAvailable) {
        QString strBusy;   // 20261012 ZJH 忙的原因（空 = 不忙）
        if (m_eBusy == Busy::Tune) strBusy = tr("一键调优在跑：各工位按最近一帧试跑一轮…");  // 20261031 ZJH 自己的一键调优在跑
        else if (m_eBusy == Busy::Trial) strBusy = tr("试跑中：跑完再调");        // 20261031 ZJH 试跑在跑
        else if (m_eBusy == Busy::Calib) strBusy = tr("标定进行中：完成后再调");     // 20261031 ZJH 标定在跑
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

// 20261031 ZJH 第 3 步「全部开始」：先让没生效的改动生效，再发动作 6 标定
void AsmWizardPage::onCalibStart() {
    // 20261013 ZJH Q9b 评审 B-S1：没生效的改动（刚敲完的基准位、刚读的当前位姿——数框失焦在按下、点击在松开，停手定时器还没到）先生效：
    // 动作 6 按方案里那份走，不然走的是旧基准位、界面却显示新的
    if (m_bApplyPending) {
        m_pDebounce->stop();     // 20261031 ZJH 停手定时器别再到点生效第二次
        applyDraft();            // 20261031 ZJH 当场生效
        if (m_bApplyPending) {   // 20261013 ZJH 还没生效（不合法 / 动作进行中，原因 applyDraft 已经说了）：不发
            refreshCalibGate();  // 20261031 ZJH 重判门（原因写在旁边）
            return;              // 20261031 ZJH 不发
        }
    }
    m_bUntrainedDirty = true;   // 20261023 ZJH P2-f1 按下时 Mark 也重问一次（别的入口刚训过 / 刚改过表）
    refreshCalibGate();   // 20261013 ZJH 整份重装之后产线可能还没起来：重判一次门
    if (!m_pCalibStart->isEnabled()) return;   // 20261011 ZJH 门没开（原因已在旁边）
    QString strErr;     // 20261031 ZJH 发不出去时的原因
    quint64 nReq = 0;   // 20261011 ZJH Q2e 评审 B-M5：这一发的请求号（按它认完成）
    if (!m_hooks.fnFire(m_model.createdName(), assembly::AsmAction::Calibrate, &nReq, &strErr)) {  // 20261031 ZJH 发标定动作，被拒说原因
        showMessage(tr("标定没发出去：%1").arg(strErr), 3);  // 20261031 ZJH 错误级说原因
        return;              // 20261031 ZJH 不进忙态
    }
    m_nWaitReq = nReq;       // 20261011 ZJH 等这一发
    m_eBusy = Busy::Calib;   // 20261011 ZJH 等完成（轮询里收）
    m_nSentMs = QDateTime::currentMSecsSinceEpoch();            // 20261031 ZJH 发出时刻，用来算超时
    showMessage(tr("标定已发出：平台按标定走位带着对象 / 标定点的 Mark 走一遍…"), 0);   // 20261013 ZJH Q9b 评审 B-M6
    refreshCalibGate();      // 20261031 ZJH 忙了，标定门灰
    refreshTrialGate();      // 20261031 ZJH 试跑门也灰
}

// 20261031 ZJH 标定轮询：等到这一发完成或超时就收，表与门跟上
void AsmWizardPage::onCalibTick() {
    const AsmStatusView v = m_hooks.fnStatus ? m_hooks.fnStatus(m_model.createdName()) : AsmStatusView();  // 20261031 ZJH 取装配工位此刻的状态（钩子没接上按空状态）
    const qint64 nNow = QDateTime::currentMSecsSinceEpoch();  // 20261031 ZJH 此刻墙钟毫秒
    // 20261011 ZJH 这一发的完成到了（最近一次完成就是它、不忙了）
    if (v.last.nReqId == m_nWaitReq && !v.bBusy) {
        m_eBusy = Busy::None;  // 20261031 ZJH 不再等
        showMessage(v.last.bOk ? tr("标定完成") : tr("标定没成：%1").arg(v.last.strErr), v.last.bOk ? 1 : 3);  // 20261031 ZJH 成了报成功，没成报原因
        syncStep3();           // 20261031 ZJH 标定表跟上
        refreshTrialGate();    // 20261031 ZJH 试跑门放开
        return;                // 20261031 ZJH 收了
    }
    if (nNow - m_nSentMs > kCalibTimeoutMs) {   // 20261011 ZJH 超时：不再等，看工步追踪
        m_eBusy = Busy::None;                   // 20261031 ZJH 不再等
        showMessage(tr("标定两分钟没回：到工作台看工步追踪"), 3);  // 20261031 ZJH 错误级，叫用户去看工步追踪
        syncStep3();  // 20261031 ZJH 标定表跟上
        refreshTrialGate();                       // 20261031 ZJH 试跑门放开
    }
}

// 20261031 ZJH 第 5 步「试跑」：门开着才清掉旧记录、按次数从头跑
void AsmWizardPage::onTrialStart() {
    refreshTrialGate();                   // 20261031 ZJH 发之前再核一次门
    if (!m_pTrial->isEnabled()) return;   // 20261011 ZJH 门没开
    m_model.clearTrial();                 // 20261011 ZJH 重新试跑
    m_nTrialLeft = m_pTrialN->value();    // 20261031 ZJH 跑几次取框里的数
    startTrialRun();                      // 20261031 ZJH 开始第一次
}

// 20261031 ZJH 一次试跑发哪几发：有核心段 = 拍目标、拍对象、计算，只拾取 = 拾取
QVector<assembly::AsmAction> AsmWizardPage::trialPhases() const {
    const bool bCore = (m_model.created() ? m_defApplied : m_model.def()).hasCore();   // 20261013 ZJH 按方案里那份（同标定门）
    if (!bCore) return {assembly::AsmAction::Pick};                                     // 20261013 ZJH 只拾取：拾取一发
    return {assembly::AsmAction::Target, assembly::AsmAction::Object, assembly::AsmAction::Compute};  // 20261031 ZJH 有核心段：三发串行
}

QString AsmWizardPage::trialText() const { return m_pTrial ? m_pTrial->text() : QString(); }          // 20261031 ZJH 「试跑」按钮上的字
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
            strTip = tr("上料定位：固定上料相机一次拍，目标是设好的基准图像位置——一行「目标+对象」、开环、不复检（第 4 步设基准）；再按一次换回目标 / 对象");  // 20261031 ZJH 上料定位的说明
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
    refreshTrialGate();     // 20261031 ZJH 忙了，试跑门跟着灰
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
    refreshTrialGate();  // 20261031 ZJH 忙态清了，试跑门重算
}

// 20261031 ZJH 第 5 步「拾取」：发动作 8，示教完看抓取位姿
void AsmWizardPage::onPickTry() {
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
    refreshTrialGate();       // 20261031 ZJH 忙了，试跑门跟着灰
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
    refreshTrialGate();  // 20261031 ZJH 忙态清了，试跑门重算
}

// 20261031 ZJH 开始一次试跑：从第一发起，按模板串行发
void AsmWizardPage::startTrialRun() {
    // 20261011 ZJH Q2e 评审 B-S1：一次试跑 = 拍目标 → 拍对象 → 计算三发串行（各等各的完成）。原来只发「计算」：计算段只用
    // 引擎变量里存着的 Mark，新工位从没拍过，必然全败；拍过的也只是对同一组旧 Mark 重算 N 遍，用时与偏差没有意义
    m_nRunStartMs = QDateTime::currentMSecsSinceEpoch();   // 20261011 ZJH 这一次从拍目标算起
    m_nTrialPhase = 0;  // 20261031 ZJH 从第一发起
    firePhase();        // 20261031 ZJH 发这一次的第一发
}

// 20261031 ZJH 发这一次试跑当前这一发，发出后由轮询等它完成
void AsmWizardPage::firePhase() {
    const QVector<assembly::AsmAction> vecPhase = trialPhases();   // 20261013 ZJH Q9c-T6 按模板：三发或拾取一发
    const assembly::AsmAction eA = vecPhase.at(std::clamp(m_nTrialPhase, 0, static_cast<int>(vecPhase.size()) - 1));   // 20261011 ZJH 这一发
    QString strErr;     // 20261031 ZJH 发不出去时的原因
    quint64 nReq = 0;   // 20261011 ZJH 请求号（按它认完成）
    if (!m_hooks.fnFire || !m_hooks.fnFire(m_model.createdName(), eA, &nReq, &strErr)) {  // 20261031 ZJH 钩子没接上或产线拒了
        // 20261011 ZJH Q2e 评审 B-M3：发不出去不算一次试跑（不然一次被拒就能「完成」）——停下、说原因
        m_nTrialLeft = 0;  // 20261031 ZJH 剩下的次数作废
        m_eBusy = Busy::None;  // 20261031 ZJH 不再等
        syncStep4();           // 20261031 ZJH 第 5 步按钮恢复
        showMessage(tr("试跑停了：「%1」没发出去：%2").arg(assembly::actionText(eA), strErr), 3);  // 20261031 ZJH 错误级：哪一发没发出去、为什么
        return;              // 20261031 ZJH 这次不记
    }
    m_nWaitReq = nReq;       // 20261011 ZJH 等这一发
    m_eBusy = Busy::Trial;   // 20261031 ZJH 轮询改等试跑这一发
    m_nSentMs = QDateTime::currentMSecsSinceEpoch();  // 20261031 ZJH 发出时刻，用来算超时
    refreshTrialGate();      // 20261031 ZJH 忙了，试跑门跟着灰
}

// 20261031 ZJH 记下一次试跑：还有次数就接着跑，跑完提示汇总的第一行
void AsmWizardPage::finishTrialRun(const AsmTrialRun& run) {
    m_model.addTrialRun(run);   // 20261011 ZJH 记一次
    --m_nTrialLeft;             // 20261031 ZJH 剩余次数减一
    if (m_nTrialLeft > 0) {     // 20261031 ZJH 还有次数
        startTrialRun();        // 20261011 ZJH 下一次
        syncStep4();            // 20261031 ZJH 刷第 5 步（次数与汇总）
        return;                 // 20261031 ZJH 接着跑，先不收尾
    }
    m_nTrialLeft = 0;           // 20261011 ZJH 跑完
    m_eBusy = Busy::None;       // 20261031 ZJH 不再等
    syncStep4();                // 20261031 ZJH 刷第 5 步，汇总与「完成」跟上
    const AsmTrialSummary s = asmTrialSummary(m_model.trialRuns());  // 20261031 ZJH 全部试跑的汇总
    showMessage(asmTrialSummaryText(s).section(QLatin1Char('\n'), 0, 0), s.nPassed == s.nRuns ? 1 : 2);   // 20261011 ZJH 提示行只放第一行
}



// 20261031 ZJH 试跑轮询：在等的这一发完成就发下一发，失败或超时就收这一次
void AsmWizardPage::onTrialTick() {
    const AsmStatusView v = m_hooks.fnStatus ? m_hooks.fnStatus(m_model.createdName()) : AsmStatusView();  // 20261031 ZJH 取装配工位此刻的状态（钩子没接上按空状态）
    const qint64 nNow = QDateTime::currentMSecsSinceEpoch();       // 20261031 ZJH 此刻墙钟毫秒
    const QVector<assembly::AsmAction> vecPhase = trialPhases();   // 20261013 ZJH Q9c-T6 按模板
    const int nLast = static_cast<int>(vecPhase.size()) - 1;       // 20261013 ZJH 最后一发的下标
    const assembly::AsmAction eA = vecPhase.at(std::clamp(m_nTrialPhase, 0, nLast));        // 20261011 ZJH 在等的这一发
    const bool bDone = v.last.nReqId == m_nWaitReq && !v.bBusy;                         // 20261011 ZJH 这一发完成了
    const bool bTimeout = nNow - m_nSentMs > kTrialTimeoutMs;                            // 20261011 ZJH 超时
    if (!bDone && !bTimeout) return;   // 20261011 ZJH 接着等
    AsmTrialRun r;                     // 20261011 ZJH 这一次试跑（失败时提前收）
    r.dMs = static_cast<double>(nNow - m_nRunStartMs);  // 20261031 ZJH 用时从拍目标算到此刻
    if (!bDone) {                      // 20261031 ZJH 超时：这一次不过
        r.strErr = tr("「%1」30 秒没回").arg(assembly::actionText(eA));  // 20261031 ZJH 原因点名是哪一发没回
        finishTrialRun(r);             // 20261031 ZJH 记这一次
        return;                        // 20261031 ZJH 不再往下发
    }
    if (!v.last.bOk) {   // 20261011 ZJH 这一发没过：这一次试跑不过（原因带上是哪一发）
        r.strErr = tr("「%1」：%2").arg(assembly::actionText(eA), v.last.strErr);  // 20261031 ZJH 原因带上是哪一发
        finishTrialRun(r);         // 20261031 ZJH 记这一次
        return;                    // 20261031 ZJH 不再往下发
    }
    if (m_nTrialPhase < nLast) {   // 20261011 ZJH 拍目标 / 拍对象过了：发下一发（20261013 ZJH Q9c-T6 只拾取一发就是最后一发）
        ++m_nTrialPhase;           // 20261031 ZJH 下一发
        firePhase();               // 20261031 ZJH 发出去
        return;                    // 20261031 ZJH 这一次还没完
    }
    r.bOk = true;                       // 20261011 ZJH 计算也过了：这一次通过
    r.bHasDev = v.last.bHasDev;         // 20261031 ZJH 带没带回偏差
    r.dev = v.last.poseDev;             // 20261031 ZJH 计算给的位姿偏差
    finishTrialRun(r);                  // 20261031 ZJH 记这一次
}

// 20261031 ZJH 轮询（上屏时 200 ms 一次）：在等完成就等，否则刷当前步的门
void AsmWizardPage::onPoll() {
    if (!m_model.created()) return;  // 20261031 ZJH 还没建：没什么可等可刷
    // 20261011 ZJH 在等完成就等；否则第 3 / 4 步刷门（产线可能刚启动）
    switch (m_eBusy) {
    case Busy::Calib: onCalibTick(); break;   // 20261031 ZJH 等标定完成
    case Busy::Trial: onTrialTick(); break;   // 20261031 ZJH 等试跑这一发完成
    case Busy::Tune: break;   // 20261012 ZJH Q5 评审：一键调优在跑——交回时自己刷门，轮询不碰
    case Busy::Teach: onTeachTick(); break;   // 20261013 ZJH Q9c-T6 拾取示教
    case Busy::PickTry: onPickTryTick(); break;   // 20261013 ZJH Q9c 评审 B-I2 拾取
    case Busy::None:             // 20261031 ZJH 没在等：按当前步刷门
        if (m_model.step() == 3) refreshCalibGate();  // 20261031 ZJH 第 3 步：标定门
        if (m_model.step() == 4) {                    // 20261031 ZJH 第 4 步：一键调优的门与基准行
            refreshTuneGate();   // 20261026 ZJH P2-f2c 评审次要 6：一键调优在第 4 步（原来借试跑门一起刷）
            syncRefRows();       // 20261026 ZJH P2-g3 基准行的字（试跑 / 生产拍了新的一件、设了基准）
        }
        if (m_model.step() == 5) refreshTrialGate();   // 20261026 ZJH P2-f2c：试跑在第 5 步
        break;
    }
}

// 20261031 ZJH 按「完成，出现在工作台」：试跑过才行，之后不再算进行中
void AsmWizardPage::onFinish() {
    QString strWhy;  // 20261031 ZJH 不能完成的原因
    if (!m_model.canFinish(&strWhy)) {  // 20261031 ZJH 模型说还不能完成
        showMessage(strWhy, 2);         // 20261031 ZJH 警告级说原因
        return;      // 20261031 ZJH 不完成
    }
    const QString strName = m_model.createdName();   // 20261011 ZJH 这个工位
    m_bFinished = true;                              // 20261011 ZJH 不再算进行中（下次进向导开空白）
    emit progressChanged();  // 20261031 ZJH 编辑器顶栏的向导入口跟着变
    showMessage(tr("「%1」已出现在工作台").arg(strName), 1);  // 20261031 ZJH 成功级提示
    emit finished(strName);  // 20261031 ZJH 宿主回工作台并选中它
}

// ============================================================================
// 删除
// ============================================================================

void AsmWizardPage::onDeletePressed() {
    if (!m_model.created()) return;  // 20261031 ZJH 还没建：没东西可删
    if (!m_bDeleteArmed) {   // 20261011 ZJH 第一下：待确认
        setDeleteArmed(true);        // 20261031 ZJH 上膛，按钮字改成再按一次
        return;                      // 20261031 ZJH 第一下不删
    }
    setDeleteArmed(false);           // 20261031 ZJH 第二下：先退出待确认
    if (!m_hooks.fnRemove) {         // 20261031 ZJH 删除钩子没接上
        showMessage(tr("没接上：删除装配工位"), 3);            // 20261031 ZJH 错误级
        return;                      // 20261031 ZJH 删不了
    }
    const QString strName = m_model.createdName();   // 20261011 ZJH 要删的工位
    m_pDebounce->stop();             // 20261031 ZJH 停掉停手定时器，草稿不再生效
    m_bApplyPending = false;         // 20261031 ZJH 没应用的改动随工位一起作废
    QString strErr;                  // 20261031 ZJH 删不成时的原因（删成了也可能带一句警告）
    const QByteArray baUndo = m_fnUndoBegin ? m_fnUndoBegin() : QByteArray();   // 20261025 ZJH P2-b5a：改前
    const bool bRemoved = m_hooks.fnRemove(strName, &strErr);                   // 20261025 ZJH 删（全量重装）
    if (m_fnUndoEnd) m_fnUndoEnd(tr("删除装配工位「%1」").arg(strName), baUndo);   // 20261025 ZJH 一步（标定目录本来就留着）
    if (!bRemoved) {  // 20261031 ZJH 没删成
        showMessage(tr("没删成：%1").arg(strErr), 3);  // 20261031 ZJH 错误级说原因
        return;   // 20261031 ZJH 留在原页
    }
    startNew();   // 20261011 ZJH 回第 1 步空白（工位名重取：删掉的名字又能用了）
    // 20261031 ZJH 删成了：没附带警告报成功，带了就警告级报出
    showMessage(strErr.isEmpty() ? tr("已删「%1」与它的位置工位（标定目录留着）").arg(strName) : tr("已删「%1」；%2").arg(strName, strErr),
                strErr.isEmpty() ? 1 : 2);
}

// 20261031 ZJH 删除按钮的待确认态：改字、改语气、起停 3 秒自清
void AsmWizardPage::setDeleteArmed(bool bArmed) {
    m_bDeleteArmed = bArmed;  // 20261031 ZJH 记下待确认与否
    if (!m_pDelete) return;   // 20261031 ZJH 按钮还没建
    // 20261011 ZJH Q2e 评审 B-I1：工位名可长到 40 字——按钮上的名字中间省略，全名放悬停里
    const QString strShort = QFontMetrics(m_pDelete->font()).elidedText(m_model.createdName(), Qt::ElideMiddle, 200);
    m_pDelete->setText(bArmed ? tr("再按一次：删除「%1」与它的位置工位（标定目录留着）").arg(strShort) : tr("删除这个工位"));  // 20261031 ZJH 待确认时字里点名要删的工位（名字已省略）
    m_pDelete->setToolTip(bArmed ? tr("再按一次：删除「%1」与它的位置工位（标定目录留着）").arg(m_model.createdName()) : QString());  // 20261031 ZJH 悬停里放全名
    // 20261028 ZJH P3-e（审核 V9）：不再自己染红字（行内样式切主题不换）——待确认 = 红实心白字，平时 = 红描边红字
    setButtonTone(m_pDelete, bArmed ? ButtonTone::Stop : ButtonTone::Danger);
    if (bArmed) m_pDeleteDisarm->start();  // 20261031 ZJH 待确认：3 秒内不再按就自清
    else if (m_pDeleteDisarm) m_pDeleteDisarm->stop();  // 20261031 ZJH 退出待确认：自清定时器停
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
}

// 20261031 ZJH 下屏：停轮询
void AsmWizardPage::hideEvent(QHideEvent* pEvent) {
    QWidget::hideEvent(pEvent);  // 20261031 ZJH 先交给基类
    m_pPoll->stop();    // 20261011 ZJH 下屏：停（在等的完成记着，回来接着等）
}

// ============================================================================
// 用例与截图夹具
// ============================================================================

QPushButton* AsmWizardPage::nextButton() const {
    switch (m_model.step()) {  // 20261031 ZJH 按当前步取它的「下一步」
    case 1: return m_pNext1;   // 20261031 ZJH 第 1 步：生成主干
    case 2: return m_pNext2;   // 20261031 ZJH 第 2 步：去标定
    case 3: return m_pNext3;   // 20261031 ZJH 第 3 步：去产品 Mark
    case 4: return m_pNext4;   // 20261026 ZJH P2-f2c 产品 Mark → 试跑
    default: return nullptr;   // 20261011 ZJH 最后一步（20261026 ZJH P2-f2c 第 5 步）没有「下一步」
    }
}

QString AsmWizardPage::nameText() const { return m_pName->text(); }  // 20261031 ZJH 工位名框里的字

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

// 20261031 ZJH 当前步的「下一步」能不能按（最后一步没有这颗）
bool AsmWizardPage::nextEnabled() const {
    const QPushButton* p = nextButton();  // 20261031 ZJH 当前这一步的那颗按钮
    return p && p->isEnabled();           // 20261031 ZJH 有这颗且亮着才算能按
}

// 20261031 ZJH 用例口子：按当前步的「下一步」，按不了返回假
bool AsmWizardPage::pressNext() {
    QPushButton* p = nextButton();  // 20261031 ZJH 当前这一步的那颗按钮
    if (!p || !p->isEnabled()) return false;  // 20261031 ZJH 没有或灰着：按不了
    p->click();                     // 20261031 ZJH 与用户点同一条路
    return true;                    // 20261031 ZJH 按到了
}

QString AsmWizardPage::problemText() const { return m_pProblem->chipText(); }  // 20261031 ZJH 第 1 步原因行的字
QString AsmWizardPage::messageText() const { return m_pMsg->chipText(); }      // 20261031 ZJH 页面提示行的字
bool AsmWizardPage::calibStartEnabled() const { return m_pCalibStart->isEnabled(); }  // 20261031 ZJH 第 3 步「全部开始」亮没亮
QString AsmWizardPage::calibStartTip() const { return m_pCalibWhy->chipText(); }      // 20261031 ZJH 「全部开始」旁的原因 / 进度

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
    refreshCalibGate();            // 20261031 ZJH 忙了，标定门跟着灰
    refreshTrialGate();            // 20261012 ZJH 末尾顺带摆一键调优的门
}

// 20261031 ZJH 一键调优交回汇总：清忙态，属于眼前这个工位才写到按钮下面
void AsmWizardPage::onAutoTuneDone(const QString& strStation, const assembly::AsmAutoTuneReport& r) {
    if (m_eBusy == Busy::Tune) m_eBusy = Busy::None;   // 20261012 ZJH 不再等（新建 / 删除已把忙态清掉时不动）
    // 20261012 ZJH 跑的期间换成了别的工位（新建、删了）：汇总不属于眼前这个，不写到按钮下面
    if (!m_model.created() || stationName() != strStation) {
        refreshCalibGate();  // 20261031 ZJH 忙态清了，标定门重算
        refreshTrialGate();  // 20261031 ZJH 试跑门重算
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
bool AsmWizardPage::trialEnabled() const { return m_pTrial->isEnabled(); }     // 20261031 ZJH 「试跑」亮没亮
QString AsmWizardPage::trialTip() const { return m_pTrialWhy->chipText(); }    // 20261031 ZJH 「试跑」旁的原因 / 进度
bool AsmWizardPage::finishEnabled() const { return m_pFinish->isEnabled(); }   // 20261031 ZJH 「完成，出现在工作台」亮没亮

// 20261031 ZJH 用例口子：第 3 步「训练标定要拍的 Mark」各按钮对应的位置名
QStringList AsmWizardPage::calibMarkPositions() const {
    QStringList lst;   // 20261023 ZJH P2-f1 结果
    if (m_pCalibMarkRow->isHidden()) return lst;   // 20261023 ZJH 行藏着 = 一个都没列，交回空
    for (QPushButton* b : m_pCalibMarkRow->findChildren<QPushButton*>(QString(), Qt::FindDirectChildrenOnly)) {   // 20261023 ZJH 这一行的按钮
        if (!b->isHidden()) lst << b->property("position").toString();   // 20261023 ZJH 跳过等着删的旧按钮
    }
    return lst;   // 20261023 ZJH 交回位置名
}

// 20261031 ZJH 用例口子：按第 3 步某个位置的「训练」
bool AsmWizardPage::pressCalibMark(const QString& strPosition) {
    for (QPushButton* b : m_pCalibMarkRow->findChildren<QPushButton*>(QString(), Qt::FindDirectChildrenOnly)) {   // 20261023 ZJH P2-f1 找这个位置的那颗
        if (b->isHidden() || b->property("position").toString() != strPosition) continue;   // 20261023 ZJH 跳过等着删的旧按钮与别的位置
        b->click();    // 20261023 ZJH 与点按钮同一条路
        return true;   // 20261023 ZJH 按到了
    }
    return false;   // 20261023 ZJH 没有这个位置的按钮
}

// 20261031 ZJH 用例口子：按第 4 步某个位置的「去训练 Mark」
bool AsmWizardPage::pressTrainMark(const QString& strPosition) {
    for (QPushButton* b : m_pTrainBox->findChildren<QPushButton*>(QString(), Qt::FindDirectChildrenOnly)) {    // 20261031 ZJH 只看容器的直接子按钮
        if (b->isHidden() || b->property("position").toString() != strPosition || !b->isEnabled()) continue;   // 20261011 ZJH 跳过等着删的旧按钮
        b->click();   // 20261011 ZJH 与点按钮同一条路
        return true;  // 20261031 ZJH 按到了
    }
    return false;     // 20261031 ZJH 没有这个位置或按钮灰着
}

// 20261031 ZJH 用例口子：按「删除这个工位」（删除条露着且按钮亮着才行）
bool AsmWizardPage::pressDelete() {
    if (!m_pDeleteBar->isVisible() || !m_pDelete->isEnabled()) return false;  // 20261031 ZJH 删除条藏着（还没建）或按钮灰着
    m_pDelete->click();  // 20261031 ZJH 与用户点同一条路（第一下只是待确认）
    return true;         // 20261031 ZJH 按到了
}

bool AsmWizardPage::deleteArmed() const { return m_bDeleteArmed; }  // 20261031 ZJH 「删除」正待确认

// 20261031 ZJH 用例口子：点第几个步骤签（从 1 起）
bool AsmWizardPage::pressStep(int nStep) {
    if (nStep < 1 || nStep > m_vecStepBtn.size()) return false;     // 20261031 ZJH 步号越界
    QPushButton* p = m_vecStepBtn.at(nStep - 1);                    // 20261031 ZJH 那颗步骤签
    if (!p->isEnabled()) return false;  // 20261031 ZJH 灰着（还去不了）
    p->click();   // 20261011 ZJH 与点步骤签同一条路
    return m_model.step() == nStep;     // 20261031 ZJH 返回真 = 真换到了这一步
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

// 20261031 ZJH 用例口子：在工位名框里打字
bool AsmWizardPage::setNameUi(const QString& strName) {
    if (m_pName->isReadOnly()) return false;  // 20261031 ZJH 建过之后工位名只读，改不了
    m_pName->setText(strName);           // 20261031 ZJH 先把字放进框里
    emit m_pName->textEdited(strName);   // 20261011 ZJH 与打字同一条路（程序化 setText 不发 textEdited）
    return m_model.name() == strName.trimmed();  // 20261031 ZJH 返回真 = 草稿的工位名（去首尾空白）已是它
}

// 20261031 ZJH 用例口子：改试跑次数
bool AsmWizardPage::setTrialCountUi(int n) {
    m_pTrialN->setValue(n);  // 20261031 ZJH 超出范围会被框钳住
    return m_pTrialN->value() == n;  // 20261031 ZJH 返回真 = 没被钳位
}

// 20261031 ZJH 用例口子：按「试跑」
bool AsmWizardPage::pressTrial() {
    if (!m_pTrial->isEnabled()) return false;  // 20261031 ZJH 灰着按不了
    m_pTrial->click();  // 20261031 ZJH 与用户点同一条路
    return true;        // 20261031 ZJH 按到了
}

// 20261031 ZJH 用例口子：按第 3 步「全部开始」
bool AsmWizardPage::pressCalibStart() {
    if (!m_pCalibStart->isEnabled()) return false;  // 20261031 ZJH 灰着按不了
    m_pCalibStart->click();  // 20261031 ZJH 与用户点同一条路
    return true;             // 20261031 ZJH 按到了
}

QString AsmWizardPage::trialSummaryText() const { return m_pTrialSummary->text(); }  // 20261031 ZJH 试跑汇总全文

// 20261031 ZJH 按「回工作台」：先把停手里的改动生效，再请宿主切回工作台
bool AsmWizardPage::pressLeave() {
    // 20261011 ZJH 走之前把没应用的改动生效（合法才生效；不合法的留在草稿里，回来接着改）
    if (m_bApplyPending) {
        m_pDebounce->stop();  // 20261031 ZJH 停手定时器别再到点生效第二次
        applyDraft();         // 20261031 ZJH 当场生效
    }
    emit leaveRequested();    // 20261031 ZJH 宿主收到后切回工作台
    return true;              // 20261031 ZJH 用例口子恒为真
}

}  // namespace quartz::ui
