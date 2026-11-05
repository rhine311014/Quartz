// 20261011 ZJH Q2a-T8 检查器（见头文件）
#include "AsmInspector.h"
#include "ThemedStyle.h"   // 20261028 ZJH P3-e（审核 V18）：烘进行内样式表的令牌色登记成跟主题（切主题重设）
#include "ButtonTone.h"    // 20261028 ZJH P3-e 评审：「清零 / 清这一槽」危险语气，上膛时红实心
#include "I18n.h"   // 20261021 ZJH Q17-P4：trToolField
#include "ToolRegistry.h"   // 20261021 ZJH Q17-P4：参数规格与输出字段
#include "AsmDashboardRows.h"   // 20261012 ZJH Q7-T5 asmEwmaLine：EWMA 偏置一行（与看板同一句）
#include "AsmRefPanel.h"        // 20261102 ZJH 第 2 刀 P1：「拍照定位·对象」页的基准面板（与向导第 4 步共用）
#include "AsmTrunk.h"       // trunkSteps：认主干节点（锁定标记）
#include "Theme.h"          // 主题令牌：语气色
#include "UiMetrics.h"   // 20261028 ZJH P3-a / i（审核 V1 V10）：字号角色、刻度令牌
#include "IconNames.h"      // 20261028 ZJH P3-b：锁、当前组的图标名
#include "Icons.h"          // 20261028 ZJH P3-b：themedIcon / iconImage

#include <QApplication>       // focusWidget：补偿量表正在编辑时不重填
#include <QCoreApplication>   // translate：自由函数里的表头
#include <QFont>
#include <QHBoxLayout>        // 20261028 ZJH P3-b：名称一行（锁图标 + 名称）
#include <QPixmap>            // 20261028 ZJH P3-b：锁图标位图
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QTableWidget>
#include <QTime>     // 20261012 ZJH Q7 评审 B-M5：清零结论带时刻
#include <QTimer>
#include <QVBoxLayout>

namespace quartz::ui {

namespace {

constexpr int kPollMs = 1000;   // 20261011 ZJH 上屏时看胶囊的周期（毫秒）：一轮是百毫秒到秒级，每秒看一次够了

// 20261011 ZJH 「color: #rrggbb;」一段样式
QString colorCss(const QColor& c) { return QStringLiteral("color:%1;").arg(c.name()); }   // i18n: skip（样式）

// 20261011 ZJH 语气 → 主题文字色（与阶段板同口径）
QColor toneColor(ResultTone eTone) {
    const ThemeTokens& t = Theme::instance().tokens();   // 20261011 ZJH 当前主题
    // 20261031 ZJH 按语气挑文字色
    switch (eTone) {
    case ResultTone::Ok: return t.colorOkText;           // 20261031 ZJH 成：OK 色
    case ResultTone::Ng: return t.colorNgText;           // 20261031 ZJH 败：NG 色
    case ResultTone::Warn: return t.colorWarnText;       // 20261031 ZJH 警示色
    case ResultTone::Dim: return t.colorTextDim;         // 20261031 ZJH 次要色
    }
    return t.colorText;   // 20261011 ZJH 越界值：正文色
}

// 20261011 ZJH 一张「键 · 值」表（只读、不选中、列宽填完量一次——别用 ResizeToContents：逐项重摆是 O(n²)）
QTableWidget* makeTable(QWidget* pParent) {
    auto* p = new QTableWidget(0, 2, pParent);  // 20261031 ZJH 两列：项、值
    p->setHorizontalHeaderLabels({QCoreApplication::translate("AsmInspector", "项"), QCoreApplication::translate("AsmInspector", "值")});  // 20261031 ZJH 表头文字
    p->verticalHeader()->hide();                // 20261031 ZJH 不要行号
    p->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);  // 20261031 ZJH 列宽不随内容逐项重摆
    p->horizontalHeader()->setStretchLastSection(true);                     // 20261031 ZJH 值列吃剩余宽度
    p->setEditTriggers(QAbstractItemView::NoEditTriggers);                  // 20261031 ZJH 只读
    p->setSelectionMode(QAbstractItemView::NoSelection);                    // 20261031 ZJH 不选中（变了的行靠前景色标，选中态会盖掉）
    p->setFocusPolicy(Qt::NoFocus);  // 20261031 ZJH 不拿焦点
    p->setWordWrap(false);           // 20261031 ZJH 单行显示，长的悬停看
    return p;                        // 20261031 ZJH 交回
}

// 20261011 ZJH 一段小标题
QLabel* makeSection(const QString& strText, QWidget* pParent) {
    auto* p = new QLabel(strText, pParent);  // 20261031 ZJH 标题标签
    QFont f = p->font();                     // 20261031 ZJH 取当前字体
    f.setBold(true);  // 20261031 ZJH 加粗
    p->setFont(f);    // 20261031 ZJH 套回去
    return p;         // 20261031 ZJH 交回
}

// 20261011 ZJH 折行标签（在滚动区里，不撑窗口）
QLabel* makeWrapLabel(QWidget* pParent) {
    auto* p = new QLabel(pParent);  // 20261031 ZJH 标签
    p->setWordWrap(true);           // 20261031 ZJH 长的折行
    p->setTextInteractionFlags(Qt::TextSelectableByMouse);   // 20261011 ZJH 能复制（报问题时贴原因）
    return p;                       // 20261031 ZJH 交回
}

}  // namespace

// 20261031 ZJH 构造：整页放进滚动区，自上而下摆抬头、名称、说明、补偿量、EWMA、示教槽、参数、输入输出、重放、最近改动
AsmInspector::AsmInspector(QWidget* pParent) : QWidget(pParent) {
    auto* pOuter = new QVBoxLayout(this);   // 20261011 ZJH 外层：整页放进滚动区（右栏窄、内容长）
    pOuter->setContentsMargins(0, 0, 0, 0);  // 20261031 ZJH 外层不留边
    auto* pScroll = new QScrollArea(this);   // 20261031 ZJH 整页的滚动区
    pScroll->setWidgetResizable(true);       // 20261031 ZJH 内容随滚动区宽度
    pScroll->setFrameShape(QFrame::NoFrame);  // 20261031 ZJH 不要边框
    pOuter->addWidget(pScroll);               // 20261031 ZJH 滚动区占满外层
    auto* pInner = new QWidget();             // 20261031 ZJH 滚动区里的内容
    auto* pV = new QVBoxLayout(pInner);       // 20261031 ZJH 内容竖排
    pV->setContentsMargins(uniformMargins(uiTokens().nSpace2));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(6, 6, 6, 6)
    pV->setSpacing(uiTokens().nSpace2);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(6)
    m_pHead = makeWrapLabel(pInner);      // 20261011 ZJH 抬头
    pV->addWidget(m_pHead);               // 20261031 ZJH 抬头摆最上
    m_pTitle = makeWrapLabel(pInner);     // 20261011 ZJH 名称与锁定
    // 20261011 ZJH 像素字号的字体 pointSizeF 是 -1：不放大
    applyFontRole(m_pTitle, FontRole::Subtitle);   // 20261028 ZJH P3-a（审核 V1）：原来加粗 ×1.15，改报角色「小标题」（11 pt 粗）
    // 20261028 ZJH P3-b 视觉体系：名称一行 = 锁图标（主干工步才露；原字前的 🔒）+ 名称
    auto* pTitleRow = new QHBoxLayout();          // 20261028 ZJH 横排：锁 + 名称
    pTitleRow->setContentsMargins(0, 0, 0, 0);   // 20261028 ZJH 不留边（与上下各行对齐）
    pTitleRow->setSpacing(uiTokens().nSpace1);                     // 20261028 ZJH 图标与字之间（20261028 ZJH P3-i：取刻度令牌，原 setSpacing(4)）
    m_pTitleLock = new QLabel(pInner);            // 20261028 ZJH 只放位图
    m_pTitleLock->setFixedSize(16, 16);           // 20261028 ZJH 16 逻辑像素
    m_pTitleLock->setToolTip(tr("主干工步：锁定（结构由拍照位置表生成，只能改参数）"));   // 20261028 ZJH 悬停说为什么锁
    m_pTitleLock->hide();                         // 20261028 ZJH 缺省不露（refresh 按是不是主干定）
    // 20261028 ZJH 按当前主题的次要字色、标签所在屏的缩放比画锁；切主题时重画
    auto fnLockIcon = [this] {
        // 20261031 ZJH 锁图标：次要色、16 逻辑像素
        m_pTitleLock->setPixmap(QPixmap::fromImage(iconImage(QString::fromLatin1(icons::kLock), iconToneColor(Theme::instance().tokens(), IconTone::Dim), 16,
                                                             m_pTitleLock->devicePixelRatioF())));   // 20261028 ZJH 16 px 锁，按标签所在屏的缩放比渲染
    };
    fnLockIcon();                                 // 20261028 ZJH 第一次画
    connect(&Theme::instance(), &Theme::changed, m_pTitleLock, fnLockIcon);   // 20261028 ZJH 切主题按新令牌重画
    pTitleRow->addWidget(m_pTitleLock, 0, Qt::AlignTop);   // 20261028 ZJH 锁贴名称第一行
    pTitleRow->addWidget(m_pTitle, 1);                     // 20261028 ZJH 名称吃满（长名换行）
    pV->addLayout(pTitleRow);             // 20261028 ZJH 名称行（锁 + 名称）摆进检查器竖排
    m_pDesc = makeWrapLabel(pInner);      // 20261011 ZJH 实现说明
    pV->addWidget(m_pDesc);               // 20261031 ZJH 实现说明摆在名称下面
    // 20261102 ZJH 第 2 刀 P1（对照 A8）：「拍照定位·对象」页的基准段——目标+对象位置在这里设基准（原来只在向导第 4 步，
    // 新建方案建出的上料工位不进向导就没地方设）。与向导第 4 步同一个面板：两颗按钮 + 三个数框，改完离开就生效、进撤销栈
    m_pRefHead = makeSection(tr("基准（改了就生效；撤销用 Ctrl+Z）"), pInner);
    m_pRefHead->setToolTip(tr("目标+对象位置：拍到的是对象，目标是这里设的图像位置；对位偏差 = 对象 − 基准。没设基准时计算、全流程、复检都会被拒"));   // 20261102 ZJH 悬停说基准是什么
    pV->addWidget(m_pRefHead);                     // 20261102 ZJH 基准段标题
    m_pRefPanel = new AsmRefPanel(pInner);         // 20261102 ZJH 基准面板
    m_pRefPanel->setObjectName(QStringLiteral("inspRefPanel"));   // 20261102 ZJH 用例按名字找它
    pV->addWidget(m_pRefPanel);                    // 20261102 ZJH 摆在标题下
    m_pRefNote = makeWrapLabel(pInner);            // 20261102 ZJH 最近一次设基准的结论
    pV->addWidget(m_pRefNote);                     // 20261102 ZJH 摆在面板下
    // 20261102 ZJH 面板的结论按级别上色写在下面（成功绿、错误红，同补偿量表下的结论）
    connect(m_pRefPanel, &AsmRefPanel::message, this, [this](const QString& strText, int nLevel) {
        m_pRefNote->setText(strText);   // 20261102 ZJH 写结论
        bindThemedColor(m_pRefNote, nLevel == 1 ? &ThemeTokens::colorOkText : nLevel >= 2 ? &ThemeTokens::colorNgText : &ThemeTokens::colorTextDim);   // 20261102 ZJH 按级别跟主题上色
    });
    // 20261011 ZJH Q2a 评审 I3（设计 §3.2）：补偿节点页的补偿量表——随品种存；改一格就写进引擎变量、落盘、记审计（改了就生效，没有「应用」）
    m_pOffsetHead = makeSection(tr("补偿量（随配方；改了就生效）"), pInner);
    pV->addWidget(m_pOffsetHead);                  // 20261031 ZJH 补偿量段标题
    m_pOffsets = new QTableWidget(0, 4, pInner);   // 20261011 ZJH 列：名称、X、Y、D
    // 20261031 ZJH 列头：项、X、Y、D
    m_pOffsets->setHorizontalHeaderLabels({QCoreApplication::translate("AsmInspector", "项"), QStringLiteral("X (mm)"), QStringLiteral("Y (mm)"),
                                           QStringLiteral("D (°)")});   // i18n: skip（轴名与单位）
    m_pOffsets->verticalHeader()->hide();          // 20261031 ZJH 不要行号
    m_pOffsets->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);   // 20261011 ZJH 列宽填完量一次（别用 ResizeToContents）
    m_pOffsets->horizontalHeader()->setStretchLastSection(true);                      // 20261031 ZJH 最后一列吃剩余宽度
    m_pOffsets->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed | QAbstractItemView::AnyKeyPressed);   // 20261011 ZJH 双击 / F2 / 直接敲数
    m_pOffsets->setSelectionMode(QAbstractItemView::SingleSelection);                       // 20261031 ZJH 一次选一格
    m_pOffsets->setWordWrap(false);          // 20261031 ZJH 单行显示
    connect(m_pOffsets, &QTableWidget::itemChanged, this, &AsmInspector::onOffsetEdited);   // 20261011 ZJH 格子改了（程序填的由 m_bFillingOffsets 挡掉）
    pV->addWidget(m_pOffsets);               // 20261031 ZJH 补偿量表
    m_pOffsetNote = makeWrapLabel(pInner);   // 20261011 ZJH 最近一次改格子的结论 / 改不了的原因
    pV->addWidget(m_pOffsetNote);            // 20261031 ZJH 结论摆在表下
    // 20261012 ZJH Q7-T5（设计 §6、§8）：补偿节点页的 EWMA 偏置——只读一行（开没开、B 与件数）+「清零」（经 fnClearBias：归零、落盘、记审计）
    m_pBiasHead = makeSection(tr("EWMA 偏置（随配方）"), pInner);   // 20261012 ZJH Q7 评审 B-M13：标题短（窄栏不出横向滚动条），说明放悬停
    m_pBiasHead->setToolTip(tr("贴合之后的复检逐件学系统偏差 B，「计算」与闭环对位时目标整体扣掉 B；复检自己在不扣 B 的理想位置上算残差"));  // 20261031 ZJH 悬停说明 EWMA 偏置是什么
    pV->addWidget(m_pBiasHead);  // 20261031 ZJH EWMA 段标题
    m_pBiasText = makeWrapLabel(pInner);                  // 20261031 ZJH EWMA 偏置那一行（折行）
    pV->addWidget(m_pBiasText);  // 20261031 ZJH 摆在标题下
    m_pBtnClearBias = new QPushButton(tr("清零"), pInner);  // 20261031 ZJH 「清零」按钮
    setButtonTone(m_pBtnClearBias, ButtonTone::Danger);   // 20261028 ZJH P3-e 评审：清掉要重新学十来件——红描边红字（悬停红底白字）
    connect(m_pBtnClearBias, &QPushButton::clicked, this, &AsmInspector::onClearBias);  // 20261031 ZJH 按下：上膛或真清
    m_pClearArm = new QTimer(this);          // 20261012 ZJH Q7 评审 B-I4：「再点一次清零」只等 3 秒
    m_pClearArm->setSingleShot(true);        // 20261031 ZJH 只跑一次
    m_pClearArm->setInterval(3000);          // 20261031 ZJH 3 秒
    // 20261031 ZJH 3 秒到了还没第二下：复原并清提示
    connect(m_pClearArm, &QTimer::timeout, this, [this] {
        disarmClearBias();      // 20261012 ZJH 没等到第二下：复原
        m_pBiasNote->clear();   // 20261012 ZJH 「再点一次」的提示作废
    });
    pV->addWidget(m_pBtnClearBias, 0, Qt::AlignLeft);  // 20261031 ZJH 按钮靠左摆
    m_pBiasNote = makeWrapLabel(pInner);     // 20261012 ZJH 最近一次清零的结论
    pV->addWidget(m_pBiasNote);              // 20261031 ZJH 结论摆在按钮下
    // 20261013 ZJH Q9c-T6（设计 docs/superpowers/specs/2026-10-13-quartz-q9c-pick-place-design.md §7）：拾取求解页的示教槽表（当前品种）——
    // 选一槽「清这一槽」：点一下变「再点一次清掉」，3 秒内再点才清（经 fnClearPickSlot：认品种、清、落盘、记审计；不弹框）
    m_pPickHead = makeSection(tr("示教槽（随配方）"), pInner);
    m_pPickHead->setToolTip(tr("拾取示教（动作 7）把料坐标系与抓取位姿记进料的朝向所在的槽；拾取（动作 8）按它算抓取位姿。没示教的槽回 NG（不回落 0 槽）"));  // 20261031 ZJH 悬停说明示教槽是什么
    pV->addWidget(m_pPickHead);                      // 20261031 ZJH 示教槽段标题
    m_pPickSlots = new QTableWidget(0, 4, pInner);   // 20261013 ZJH 列：槽、示教时刻、抓取位姿、料坐标系
    m_pPickSlots->setHorizontalHeaderLabels({tr("槽"), tr("示教时刻"), tr("抓取位姿"), tr("料坐标系")});            // 20261031 ZJH 列头：槽、示教时刻、抓取位姿、料坐标系
    m_pPickSlots->verticalHeader()->hide();          // 20261031 ZJH 不要行号
    m_pPickSlots->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);   // 20261013 ZJH 列宽填完量一次（别用 ResizeToContents）
    m_pPickSlots->horizontalHeader()->setStretchLastSection(true);       // 20261031 ZJH 最后一列吃剩余宽度
    m_pPickSlots->setEditTriggers(QAbstractItemView::NoEditTriggers);    // 20261013 ZJH 只读：示教在阶段板 / 向导里做
    m_pPickSlots->setSelectionBehavior(QAbstractItemView::SelectRows);   // 20261013 ZJH 整行选（清哪一槽）
    m_pPickSlots->setSelectionMode(QAbstractItemView::SingleSelection);  // 20261031 ZJH 一次选一行
    m_pPickSlots->setWordWrap(false);  // 20261031 ZJH 单行显示
    // 20261013 ZJH 换了一槽：「再点一次」作废（不能第二下清到换了的那一槽）、按钮亮灭跟上
    // 20261013 ZJH Q9c 评审 B-S1：这里只摆按钮、不重填表——表从 4 行缩到 1 行时，选中行在被删的行里，removeRows 半路上就发选中变化；
    // 原来在这里再 setRowCount 会嵌套删一遍，回到外层按旧下标删项越界（Debug 断言挂住、Release 野指针）
    connect(m_pPickSlots, &QTableWidget::itemSelectionChanged, this, [this] {
        disarmClearPickSlot();  // 20261031 ZJH 上膛作废
        updateClearSlotButton(m_hooks.fnStatus ? m_hooks.fnStatus(m_strStation) : AsmStatusView());  // 20261031 ZJH 按此刻的状态摆按钮亮灭与悬停
    });
    pV->addWidget(m_pPickSlots);  // 20261031 ZJH 示教槽表
    m_pBtnClearSlot = new QPushButton(tr("清这一槽"), pInner);  // 20261031 ZJH 「清这一槽」按钮
    setButtonTone(m_pBtnClearSlot, ButtonTone::Danger);   // 20261028 ZJH P3-e 评审：清掉要重新示教——红描边红字（悬停红底白字）
    connect(m_pBtnClearSlot, &QPushButton::clicked, this, &AsmInspector::onClearPickSlot);  // 20261031 ZJH 按下：上膛或真清
    m_pSlotArm = new QTimer(this);           // 20261013 ZJH 「再点一次」只等 3 秒
    m_pSlotArm->setSingleShot(true);         // 20261031 ZJH 只跑一次
    m_pSlotArm->setInterval(3000);           // 20261031 ZJH 3 秒
    // 20261031 ZJH 3 秒到了还没第二下：复原并清提示
    connect(m_pSlotArm, &QTimer::timeout, this, [this] {
        disarmClearPickSlot();   // 20261013 ZJH 没等到第二下：复原
        m_pPickNote->clear();    // 20261013 ZJH 「再点一次」的提示作废
    });
    pV->addWidget(m_pBtnClearSlot, 0, Qt::AlignLeft);  // 20261031 ZJH 按钮靠左摆
    m_pPickNote = makeWrapLabel(pInner);     // 20261013 ZJH 最近一次清槽的结论
    pV->addWidget(m_pPickNote);              // 20261031 ZJH 结论摆在按钮下
    pV->addWidget(makeSection(tr("上次用的参数（在面板上沿的页签改，改了就生效）"), pInner));  // 20261031 ZJH 「上次用的参数」段标题
    m_pParams = makeTable(pInner);           // 20261031 ZJH 参数表
    pV->addWidget(m_pParams);                // 20261031 ZJH 摆在标题下
    pV->addWidget(makeSection(tr("上次输入"), pInner));                     // 20261031 ZJH 「上次输入」段标题
    m_pInputs = makeTable(pInner);           // 20261031 ZJH 输入表
    pV->addWidget(m_pInputs);                // 20261031 ZJH 摆在标题下
    pV->addWidget(makeSection(tr("上次输出"), pInner));                     // 20261031 ZJH 「上次输出」段标题
    m_pOutputs = makeTable(pInner);       // 20261031 ZJH 输出表
    pV->addWidget(m_pOutputs);            // 20261031 ZJH 摆在标题下
    m_pExtra = makeWrapLabel(pInner);     // 20261011 ZJH 附加内容（判定的超限值、拍照逐位置）
    pV->addWidget(m_pExtra);              // 20261031 ZJH 附加内容摆在输出表下
    m_pBtnReplay = new QPushButton(tr("用上次输入重放"), pInner);  // 20261031 ZJH 「用上次输入重放」按钮
    m_pBtnReplay->setToolTip(tr("用上次在生产轮里的输入、此刻的参数重算一次：不拍照、不动平台、不写引擎变量；变了的输出标出来"));  // 20261031 ZJH 悬停说明：只重算、不拍照不动平台
    connect(m_pBtnReplay, &QPushButton::clicked, this, &AsmInspector::onReplay);     // 20261031 ZJH 按下：重放
    pV->addWidget(m_pBtnReplay);             // 20261031 ZJH 摆进竖排
    m_pReplayNote = makeWrapLabel(pInner);   // 20261011 ZJH 重放结论 / 不能重放的原因
    pV->addWidget(m_pReplayNote);            // 20261031 ZJH 重放结论摆在按钮下
    m_pReplay = makeTable(pInner);           // 20261011 ZJH 重放的新输出
    m_pReplay->hide();                       // 20261031 ZJH 缺省藏着，重放过才露
    pV->addWidget(m_pReplay);                // 20261031 ZJH 摆在结论下
    pV->addWidget(makeSection(tr("最近改动"), pInner));  // 20261031 ZJH 「最近改动」段标题
    m_pAudit = makeWrapLabel(pInner);        // 20261011 ZJH 审计里这个节点的参数改动
    pV->addWidget(m_pAudit);                 // 20261031 ZJH 摆在标题下
    pV->addStretch(1);                       // 20261031 ZJH 下面留空，内容靠上
    pScroll->setWidget(pInner);              // 20261031 ZJH 内容交给滚动区
    m_pPoll = new QTimer(this);              // 20261011 ZJH 上屏时每秒看一次胶囊
    m_pPoll->setInterval(kPollMs);           // 20261031 ZJH 每秒一次
    connect(m_pPoll, &QTimer::timeout, this, &AsmInspector::pollCapsule);  // 20261031 ZJH 到点：看胶囊变没变
    refresh();                               // 20261011 ZJH 初始：没选工步
}

// 20261031 ZJH 换钩子：立刻按新钩子重取
void AsmInspector::setHooks(const AssemblyHooks& hooks) {
    m_hooks = hooks;   // 20261011 ZJH 换上
    // 20261102 ZJH 第 2 刀 P1：基准面板的三样——引擎变量从状态快照取（与补偿量表同一份），设基准与图幅照转
    AsmRefPanelHooks rh;   // 20261102 ZJH 面板钩子
    if (m_hooks.fnStatus) {   // 20261102 ZJH 有状态快照才读得到引擎变量
        rh.fnVarsOf = [fn = m_hooks.fnStatus](const QString& strSt, assembly::AsmVarsData* pOut, QString* pOwner) {
            const AsmStatusView v = fn(strSt);    // 20261102 ZJH 此刻的状态
            if (!v.bHasRuntime) return false;     // 20261102 ZJH 没装配上
            if (pOut) *pOut = v.vars;             // 20261102 ZJH 引擎变量快照
            if (pOwner) *pOwner = v.strVarsOwner;   // 20261102 ZJH 这份是谁的（运行时据此核对）
            return true;                          // 20261102 ZJH 取到了
        };
    }
    rh.fnSetReference = m_hooks.fnSetReference;   // 20261102 ZJH 设基准（运行画面包过撤销的那一份）
    rh.fnImageSize = m_hooks.fnImageSize;         // 20261102 ZJH 位置工位最近一帧的图幅
    m_pRefPanel->setHooks(rh);                    // 20261102 ZJH 交给面板
    refresh();         // 20261031 ZJH 立刻重取
}

// 20261031 ZJH 换装配工位：换了就清掉上一个工位的工步与各结论
void AsmInspector::setStation(const QString& strStation, const assembly::AssemblyDef& def) {
    if (strStation != m_strStation) {  // 20261031 ZJH 真换了工位
        m_strNode.clear();          // 20261011 ZJH 换工位：上一个工位的工步作废
        m_pOffsetNote->clear();     // 20261011 ZJH 上一个工位的补偿量改动结论也作废
        m_pBiasNote->clear();       // 20261012 ZJH Q7-T5 清零结论同样作废
        disarmClearBias();          // 20261012 ZJH Q7 评审 B-I4：「再点一次」也作废
        m_pPickNote->clear();       // 20261013 ZJH Q9c-T6 清槽结论同样作废
        disarmClearPickSlot();      // 20261031 ZJH 「清这一槽」的上膛也作废
        m_pRefNote->clear();        // 20261102 ZJH 第 2 刀 P1：上一个工位的设基准结论也作废
    }
    m_strStation = strStation;      // 20261031 ZJH 记下当前工位
    m_def = def;                    // 20261031 ZJH 它的定义（附加内容的超限值）
    m_pRefPanel->setStation(strStation, def);   // 20261102 ZJH 基准面板：目标+对象位置变了才重摆
    refresh();                      // 20261031 ZJH 立刻重取
}

// 20261031 ZJH 换注册表：参数 / 输出的显示名从这里查
void AsmInspector::setRegistry(const vision::ToolRegistry* pRegistry) {
    m_pRegistry = pRegistry;   // 20261021 ZJH 借用
    refresh();                 // 20261021 ZJH 键名当场换
}

// 20261031 ZJH 按此刻胶囊的工具类型给一张表的行贴显示名与枚举文字
void AsmInspector::labelRows(QVector<AsmFieldRow>* pRows, int nTable) const {
    QHash<QString, QString> mapLabels;                    // 20261021 ZJH 键 → 显示名
    QHash<QString, QHash<QString, QString>> mapEnums;     // 20261021 ZJH 键 → (值文字 → 枚举文字)
    // 20261031 ZJH 参数表：按参数规格贴名字（带单位）与枚举文字
    if (m_pRegistry && !m_cap.strType.isEmpty() && nTable == 0) {
        // 20261031 ZJH 逐个参数规格
        for (const abi::ParamSpec& sp : m_pRegistry->paramSpecs(m_cap.strType)) {
            const QString strUnit = trToolField(sp.strSuffix.trimmed());   // 20261021 ZJH 单位（「 ms」→「ms」；Q17 评审 B-F23：按界面语言）
            mapLabels.insert(sp.strKey, strUnit.isEmpty() ? trToolField(sp.strLabel) : QStringLiteral("%1（%2）").arg(trToolField(sp.strLabel), strUnit));   // i18n: skip（名字 + 单位）
            if (sp.type != abi::ParamType::Enum) continue;                 // 20261031 ZJH 不是枚举：只要名字
            QHash<QString, QString> mapText;   // 20261021 ZJH 值文字 → 枚举文字
            // 20261031 ZJH 枚举：值文字对到枚举文字
            for (int i = 0; i < sp.lstEnumValue.size() && i < sp.lstEnumText.size(); ++i) {
                const QString strText = trToolField(sp.lstEnumText.at(i));                           // 20261021 ZJH 枚举文字
                mapText.insert(asmValueText(QVariantList{sp.lstEnumValue.at(i)}), strText);          // 20261021 ZJH 整数写法
                mapText.insert(asmValueText(QVariantList{sp.lstEnumValue.at(i).toDouble()}), strText);   // 20261021 ZJH 方案 JSON 读回来是浮点时的写法
            }
            mapEnums.insert(sp.strKey, mapText);  // 20261031 ZJH 登记这个键的枚举对照
        }
    } else if (m_pRegistry && !m_cap.strType.isEmpty() && nTable == 2) {  // 20261031 ZJH 输出表：按输出字段贴显示名（带单位）
        // 20261031 ZJH 逐个输出字段
        for (const abi::FieldDesc& fd : m_pRegistry->outputFields(m_cap.strType)) {
            const QString strName = fd.strDisplay.isEmpty() ? QString() : trToolField(fd.strDisplay);   // 20261021 ZJH 没写显示名 = 不换
            if (strName.isEmpty()) continue;  // 20261031 ZJH 没显示名：不换
            mapLabels.insert(fd.strName, fd.strUnit.isEmpty() ? strName : QStringLiteral("%1（%2）").arg(strName, trToolField(fd.strUnit)));   // i18n: skip（名字 + 单位；单位按界面语言）
        }
    }
    asmLabelRows(pRows, mapLabels, mapEnums, nTable == 1);  // 20261031 ZJH 贴上，输入表另查对照表
}

// 20261031 ZJH 用例口子：一张表第 0 列的字
QStringList AsmInspector::shownKeys(int nTable) const {
    const QTableWidget* pTable = nTable == 0 ? m_pParams : (nTable == 1 ? m_pInputs : m_pOutputs);   // 20261021 ZJH 哪张表
    QStringList lst;  // 20261031 ZJH 结果
    for (int i = 0; pTable && i < pTable->rowCount(); ++i) lst << (pTable->item(i, 0) ? pTable->item(i, 0)->text() : QString());  // 20261031 ZJH 逐行取第 0 列
    return lst;       // 20261031 ZJH 交回
}

// 20261031 ZJH 换工步（空 = 没选）：清掉各结论与上膛，立刻重取
void AsmInspector::setNode(const QString& strNode) {
    if (strNode == m_strNode) return;   // 20261011 ZJH 没变（编辑器选中信号可能重复发）
    m_strNode = strNode;                // 20261031 ZJH 记下当前工步
    m_pOffsetNote->clear();             // 20261011 ZJH 换工步：补偿量改动结论作废
    m_pBiasNote->clear();               // 20261012 ZJH Q7-T5 清零结论同样作废
    disarmClearBias();                  // 20261012 ZJH Q7 评审 B-I4：「再点一次」也作废
    m_pPickNote->clear();               // 20261013 ZJH Q9c-T6 清槽结论同样作废
    disarmClearPickSlot();              // 20261031 ZJH 「清这一槽」的上膛也作废
    m_pRefNote->clear();                // 20261102 ZJH 第 2 刀 P1：设基准结论同样作废
    refresh();  // 20261031 ZJH 立刻重取
}

// 20261031 ZJH 立刻重取：名称与说明、胶囊抬头、补偿量与示教槽、参数输入输出、附加内容、重放按钮、最近改动
void AsmInspector::refresh() {
    // 20261011 ZJH 换了胶囊 / 工步：上一次的重放结果作废
    m_bReplayOk = false;
    m_lstChanged.clear();  // 20261031 ZJH 差异键清掉
    m_pReplay->hide();     // 20261031 ZJH 重放表藏起
    m_pReplayNote->clear();  // 20261031 ZJH 重放结论清掉
    // 20261011 ZJH 名称与锁定、实现说明（不要胶囊也能给）
    bool bTrunk = false;   // 20261011 ZJH 是不是主干节点
    // 20261031 ZJH 认这个节点是不是主干工步
    for (const assembly::AsmTrunkStep& st : assembly::trunkSteps(m_def)) {
        if (st.strNode == m_strNode) bTrunk = true;  // 20261031 ZJH 是主干
    }
    if (m_strNode.isEmpty()) {  // 20261031 ZJH 没选工步
        m_pTitle->setText(tr("没选工步：点阶段板的卡片或流程清单的一行"));  // 20261031 ZJH 名称处说怎么选
        m_pTitleLock->hide();   // 20261028 ZJH P3-b：没选工步不露锁
        m_pDesc->clear();       // 20261031 ZJH 没有说明
    } else {                    // 20261031 ZJH 选了工步
        m_pTitle->setText(m_strNode);        // 20261028 ZJH P3-b：只写节点名（锁挪到左边的图标）；i18n: skip（节点名）
        m_pTitleLock->setVisible(bTrunk);    // 20261028 ZJH 主干工步才露锁
        m_pTitle->setToolTip(bTrunk ? tr("主干工步：锁定（结构由拍照位置表生成，只能改参数）") : QString());  // 20261031 ZJH 主干工步悬停说为什么锁
        m_pDesc->setText(asmNodeDescription(m_strNode));  // 20261031 ZJH 实现说明
    }
    // 20261011 ZJH 胶囊
    m_bHave = !m_strNode.isEmpty() && m_hooks.fnCapsule && m_hooks.fnCapsule(m_strStation, m_strNode, &m_cap);
    if (!m_bHave) m_cap = assembly::AsmCapsule();  // 20261031 ZJH 没取到：用缺省胶囊（后面的表都空）
    m_nShownSeq = m_bHave ? m_cap.nRunSeq : 0;     // 20261031 ZJH 记下画着的轮次
    m_nShownTs = m_bHave ? m_cap.nTsMs : 0;        // 20261031 ZJH 记下画着的时刻
    if (!m_hooks.fnCapsule) {                      // 20261031 ZJH 组合根没给取胶囊的入口
        m_pHead->setText(tr("检查器没接上组合根（无头或测试宿主）"));              // 20261031 ZJH 抬头说没接上
        bindThemedColor(m_pHead, &ThemeTokens::colorWarnText);   // 20261028 ZJH P3-e：登记成跟主题的行内样式（审核 V18）
    } else if (m_strNode.isEmpty()) {              // 20261031 ZJH 没选工步
        m_pHead->clear();  // 20261031 ZJH 抬头空着
    } else if (!m_bHave) {  // 20261031 ZJH 选了但还没跑过
        m_pHead->setText(tr("这个工步还没在生产轮里跑过：按阶段板上的动作按钮跑一次"));    // 20261031 ZJH 抬头说怎么跑一次
        bindThemedColor(m_pHead, &ThemeTokens::colorTextDim);   // 20261028 ZJH P3-e：登记成跟主题的行内样式（审核 V18）
    } else {  // 20261031 ZJH 有胶囊
        ResultTone eTone = ResultTone::Dim;   // 20261011 ZJH 抬头语气
        m_pHead->setText(asmCapsuleHead(m_cap, &eTone));        // 20261031 ZJH 抬头：第几轮、时刻、结论
        bindThemedStyle(m_pHead, [eTone](const ThemeTokens&) { return colorCss(toneColor(eTone)); });   // 20261028 ZJH P3-e：登记成跟主题的行内样式（审核 V18）
    }
    refreshRefs();      // 20261102 ZJH 第 2 刀 P1：基准段（不是「拍照定位·对象」或没有目标+对象位置就藏起来）
    refreshOffsets();   // 20261011 ZJH Q2a 评审 I3：补偿量表（不是补偿节点就藏起来）
    refreshPickSlots();  // 20261013 ZJH Q9c-T6 示教槽表（不是拾取求解就藏起来）
    refreshParams();    // 20261031 ZJH 参数表
    QVector<AsmFieldRow> vecIn = asmFieldRows(m_cap.inputs);    // 20261021 ZJH Q17-P4：键名换中文再上表
    labelRows(&vecIn, 1);  // 20261031 ZJH 输入表贴名字
    fillTable(m_pInputs, vecIn);  // 20261031 ZJH 填输入表
    QVector<AsmFieldRow> vecOut = asmFieldRows(m_cap.outputs);  // 20261031 ZJH 输出字段的行
    labelRows(&vecOut, 2);        // 20261031 ZJH 输出表贴名字
    fillTable(m_pOutputs, vecOut);  // 20261031 ZJH 填输出表
    const QStringList lstExtra = m_bHave ? asmExtraLines(m_strNode, m_cap, m_def) : QStringList();   // 20261011 ZJH 附加内容
    m_pExtra->setText(lstExtra.join(QLatin1Char('\n')));  // 20261031 ZJH 附加内容逐行
    m_pExtra->setVisible(!lstExtra.isEmpty());            // 20261031 ZJH 没有就藏起
    // 20261011 ZJH 重放按钮：有胶囊且能重放才亮；不能重放把原因写在下面
    m_pBtnReplay->setEnabled(m_bHave && m_cap.bReplayable && static_cast<bool>(m_hooks.fnReplay));
    if (m_bHave && !m_cap.bReplayable) {                  // 20261031 ZJH 有胶囊但不能重放
        m_pReplayNote->setText(tr("不能重放：%1").arg(m_cap.strNoReplay));  // 20261031 ZJH 写明原因
        bindThemedColor(m_pReplayNote, &ThemeTokens::colorTextDim);   // 20261028 ZJH P3-e：登记成跟主题的行内样式（审核 V18）
    }
    // 20261011 ZJH 最近改动（审计里这个节点的参数改动，最近 10 条）
    QStringList lstAudit;   // 20261011 ZJH 行
    // 20261031 ZJH 选了工步且有审计入口：取这个节点最近 10 条改动
    if (!m_strNode.isEmpty() && m_hooks.fnAudit) lstAudit = asmAuditRows(m_hooks.fnAudit(m_strStation, m_strNode), m_strStation, m_strNode, 10);
    // 20261031 ZJH 没有就写「没有改动记录」
    m_pAudit->setText(lstAudit.isEmpty() ? tr("（没有改动记录）") : lstAudit.join(QLatin1Char('\n')));
    bindThemedColor(m_pAudit, (lstAudit.isEmpty()) ? &ThemeTokens::colorTextDim : &ThemeTokens::colorText);   // 20261028 ZJH P3-e：登记成跟主题的行内样式（审核 V18）
}

// 20261031 ZJH 只重算参数表：上次用的值对照此刻的镜像
void AsmInspector::refreshParams() {
    const abi::ParamSet now = (!m_strNode.isEmpty() && m_hooks.fnNodeParams) ? m_hooks.fnNodeParams(m_strStation, m_strNode) : abi::ParamSet();   // 20261011 ZJH 镜像
    m_vecParamRows = m_bHave ? asmParamRows(m_cap.params, now) : QVector<AsmFieldRow>();  // 20261031 ZJH 有胶囊才有「上次用的」
    labelRows(&m_vecParamRows, 0);   // 20261021 ZJH Q17-P4：键名、枚举值换中文（changedParamKeys 仍读原键）
    fillTable(m_pParams, m_vecParamRows);  // 20261031 ZJH 填参数表
}

// 20261031 ZJH 按了重放：经钩子用上次输入、此刻参数重算一次
void AsmInspector::onReplay() {
    if (!m_hooks.fnReplay || m_strNode.isEmpty()) return;   // 20261011 ZJH 没接上 / 没选（按钮本来就灰）
    refreshParams();                                          // 20261011 ZJH 参数镜像可能刚改过：参数表先跟上
    const assembly::AsmReplayResult r = m_hooks.fnReplay(m_strStation, m_strNode);   // 20261011 ZJH 重放
    m_bReplayOk = r.bOk;  // 20261031 ZJH 记下成没成
    m_lstChanged = r.lstChanged;  // 20261031 ZJH 记下差异键
    if (!r.bOk) {                 // 20261031 ZJH 没成
        m_pReplayNote->setText(r.strWhy);                    // 20261011 ZJH 没成：原因
        bindThemedColor(m_pReplayNote, &ThemeTokens::colorNgText);   // 20261028 ZJH P3-e：登记成跟主题的行内样式（审核 V18）
        m_pReplay->hide();        // 20261031 ZJH 重放表藏起
        return;                   // 20261031 ZJH 到此为止
    }
    // 20261031 ZJH 结论：有没有差异、变了几项
    QString strReplay = r.lstChanged.isEmpty() ? tr("与上次在线相比：没有差异")
                                               : tr("与上次在线相比：变了 %1 项（标色的行）").arg(r.lstChanged.size());
    // 20261012 ZJH Q7 评审 B-M8：差异里有 EWMA 偏置——重放用的是此刻的 B（Q7-R5），在线那一轮之后复检又更新过它
    if (r.lstChanged.contains(QStringLiteral("biasX")) || r.lstChanged.contains(QStringLiteral("biasY")) || r.lstChanged.contains(QStringLiteral("biasD"))) {
        strReplay += tr("（含 EWMA 偏置：在线那一轮之后复检又更新了 B，重放用的是此刻的 B）");  // 20261031 ZJH 差异里含偏置时补一句原因
    }
    m_pReplayNote->setText(strReplay);  // 20261031 ZJH 摆上结论
    bindThemedColor(m_pReplayNote, (r.lstChanged.isEmpty()) ? &ThemeTokens::colorOkText : &ThemeTokens::colorWarnText);   // 20261028 ZJH P3-e：登记成跟主题的行内样式（审核 V18）
    QVector<AsmFieldRow> vecReplay = asmFieldRows(r.fields, r.lstChanged);   // 20261021 ZJH Q17-P4：重放结果与输出同键
    labelRows(&vecReplay, 2);           // 20261031 ZJH 贴名字
    fillTable(m_pReplay, vecReplay);    // 20261031 ZJH 填重放表
    m_pReplay->show();                  // 20261031 ZJH 露出来
}

// 20261031 ZJH 定时看胶囊：补偿量与示教槽每秒跟一次，胶囊轮次或时刻变了才整页重取
void AsmInspector::pollCapsule() {
    if (m_strNode.isEmpty()) return;                          // 20261011 ZJH 没选
    refreshRefs();                                            // 20261102 ZJH 第 2 刀 P1：基准与能不能设（产线起停、动作忙闲、拍了新的一件）每秒跟一次
    refreshOffsets();                                         // 20261011 ZJH 补偿量可能被 PLC / 别的界面改了：每秒跟一次（同值不重画）
    refreshPickSlots();                                       // 20261013 ZJH Q9c-T6 示教槽可能被 PLC 的示教改了：每秒跟一次（同值不重画）
    if (!m_hooks.fnCapsule) return;                           // 20261011 ZJH 胶囊没接上
    assembly::AsmCapsule cap;                                 // 20261011 ZJH 现在的
    const bool bHave = m_hooks.fnCapsule(m_strStation, m_strNode, &cap);  // 20261031 ZJH 取此刻的胶囊
    // 20261011 ZJH 轮次与时刻都没变：不重画（重放结果也留着）
    if (bHave == m_bHave && (!bHave || (cap.nRunSeq == m_nShownSeq && cap.nTsMs == m_nShownTs))) return;
    refresh();  // 20261031 ZJH 变了：整页重取
}

// 20261031 ZJH 填一张「键 · 值」表：变了的行加粗标色，表高按行数定
void AsmInspector::fillTable(QTableWidget* pTable, const QVector<AsmFieldRow>& rows) {
    const ThemeTokens& t = Theme::instance().tokens();   // 20261011 ZJH 主题
    pTable->setRowCount(static_cast<int>(rows.size()));  // 20261031 ZJH 行数
    // 20261031 ZJH 逐行填
    for (int i = 0; i < rows.size(); ++i) {
        const AsmFieldRow& r = rows.at(i);               // 20261031 ZJH 这一行
        auto* pKey = new QTableWidgetItem(r.strLabel.isEmpty() ? r.strKey : r.strLabel);   // 20261021 ZJH Q17-P4：有中文名写中文
        pKey->setToolTip(r.strKey);   // 20261021 ZJH 悬停看原键（对日志、对方案文件时用）
        auto* pVal = new QTableWidgetItem(r.strValue);   // 20261031 ZJH 值那一格
        pVal->setToolTip(r.strValue);   // 20261011 ZJH 值太长时悬停看全
        if (r.bChanged) {               // 20261031 ZJH 变了的行
            // 20261011 ZJH 变了：加粗 + 琥珀色（表不可选中，前景色不会被选中态盖掉）
            QFont fb = pKey->font();
            fb.setBold(true);           // 20261031 ZJH 加粗
            pKey->setFont(fb);          // 20261031 ZJH 键加粗
            pVal->setFont(fb);          // 20261031 ZJH 值加粗
            pKey->setForeground(t.colorWarnText);  // 20261031 ZJH 键用警示色
            pVal->setForeground(t.colorWarnText);  // 20261031 ZJH 值用警示色
        }
        pTable->setItem(i, 0, pKey);               // 20261031 ZJH 放进第 0 列
        pTable->setItem(i, 1, pVal);               // 20261031 ZJH 放进第 1 列
    }
    pTable->resizeColumnToContents(0);   // 20261011 ZJH 填完量一次（不逐项重摆）
    // 20261011 ZJH 表高按行数定（整页在滚动区里滚，表自己不再出滚动条）
    const int nRowH = pTable->verticalHeader()->defaultSectionSize();
    // 20261031 ZJH 表头加各行高加一点余量（至少一行高）
    pTable->setFixedHeight(pTable->horizontalHeader()->height() + nRowH * qMax(1, static_cast<int>(rows.size())) + 4);
}

// 20261031 ZJH 用例口子：按「用上次输入重放」，灰着返回假
bool AsmInspector::clickReplay() {
    if (!m_pBtnReplay->isEnabled()) return false;   // 20261011 ZJH 灰着
    m_pBtnReplay->click();                           // 20261011 ZJH 与用户点同一条路
    return true;  // 20261031 ZJH 按过了
}

// 20261031 ZJH 参数表里标出来（现在改过）的键
QStringList AsmInspector::changedParamKeys() const {
    QStringList lst;   // 20261011 ZJH 标出来的键
    // 20261031 ZJH 逐行收标出来的键
    for (const AsmFieldRow& r : m_vecParamRows) {
        if (r.bChanged) lst << r.strKey;  // 20261031 ZJH 现在改过的
    }
    return lst;  // 20261031 ZJH 交回
}

int AsmInspector::inputRowCount() const { return m_pInputs->rowCount(); }     // 20261011 ZJH 上次输入行数
int AsmInspector::outputRowCount() const { return m_pOutputs->rowCount(); }   // 20261011 ZJH 上次输出行数
QString AsmInspector::headText() const { return m_pHead->text(); }            // 20261011 ZJH 抬头全文

// 20261031 ZJH 补偿量表的行数（不是补偿节点 = 0）
int AsmInspector::offsetRowCount() const {
    return m_pOffsets->isHidden() ? 0 : m_pOffsets->rowCount();   // 20261011 ZJH 不是补偿节点（表藏着）= 0
}

// 20261031 ZJH 用例口子：改补偿量表的一格，交回写进引擎变量没有
bool AsmInspector::setOffsetCell(int nRow, int nCol, double dValue) {
    if (m_pOffsets->isHidden()) return false;                                   // 20261011 ZJH 不是补偿节点
    QTableWidgetItem* pItem = m_pOffsets->item(nRow, nCol + 1);                 // 20261011 ZJH 列 0 是名称：轴 nCol 在第 nCol+1 列
    if (!pItem || !(pItem->flags() & Qt::ItemIsEditable)) return false;         // 20261011 ZJH 越界 / 不可改（目标补偿的角度、没装配上）
    m_bLastOffsetOk = false;  // 20261031 ZJH 先按没成算（回调里改写）
    pItem->setText(QString::number(dValue, 'g', 12));                           // 20261011 ZJH 与用户敲完回车同一条路：itemChanged → onOffsetEdited
    return m_bLastOffsetOk;                                                     // 20261011 ZJH 写进引擎变量了没有
}

// 20261031 ZJH 补偿量表第 nRow 行的名称
QString AsmInspector::offsetRowName(int nRow) {
    if (nRow == 0) return tr("基础补偿");   // 20261011 ZJH 与组号无关，叠加
    if (nRow == 1) return tr("目标补偿");   // 20261011 ZJH 平台坐标系平移（没有角度）
    return tr("组 %1").arg(nRow - 2);       // 20261011 ZJH 补偿组（组号由补偿节点的 group 参数选）
}

// 20261031 ZJH 按引擎变量快照重填补偿量表（只在补偿节点页上屏）
void AsmInspector::refreshOffsets() {
    refreshBias();   // 20261012 ZJH Q7-T5 同页的 EWMA 偏置一起刷（放在最前：不受下面「格子正在编辑不重填」的提前返回影响）
    const bool bShow = m_strNode == assembly::trunk::kCompensate;   // 20261011 ZJH 只在补偿节点页上屏
    m_pOffsetHead->setVisible(bShow);  // 20261031 ZJH 补偿量段标题
    m_pOffsets->setVisible(bShow);     // 20261031 ZJH 补偿量表
    m_pOffsetNote->setVisible(bShow);  // 20261031 ZJH 表下的结论
    if (!bShow) return;                // 20261031 ZJH 不是补偿节点：藏起就完
    // 20261011 ZJH 用户正在敲数（编辑器是表视口里的子控件、拿着焦点）：不冲掉。QAbstractItemView::state() 是保护成员，改看焦点
    const QWidget* pFocus = QApplication::focusWidget();
    if (pFocus && pFocus != m_pOffsets && m_pOffsets->isAncestorOf(pFocus)) return;                 // 20261031 ZJH 焦点在表里的编辑器上：正在敲数，这次不填
    const ThemeTokens& t = Theme::instance().tokens();                   // 20261011 ZJH 主题
    const AsmStatusView st = m_hooks.fnStatus ? m_hooks.fnStatus(m_strStation) : AsmStatusView();   // 20261011 ZJH 引擎变量快照（没装配 = 全零）
    const bool bCan = st.bHasRuntime && static_cast<bool>(m_hooks.fnSetOffset);                    // 20261011 ZJH 改得了
    // 20261011 ZJH 当前组：补偿节点此刻的 group 参数（读不出 = 不标）
    int nGroup = -1;
    // 20261031 ZJH 有取参数镜像的钩子才读
    if (m_hooks.fnNodeParams) {
        bool bInt = false;   // 20261011 ZJH 读出来是不是整数
        const int n = m_hooks.fnNodeParams(m_strStation, assembly::trunk::kCompensate).value(QStringLiteral("group")).toInt(&bInt);  // 20261031 ZJH 补偿节点此刻的「group」参数
        if (bInt) nGroup = n;  // 20261031 ZJH 是整数才认
    }
    const int nRows = 2 + assembly::kAsmOffsetGroups;   // 20261011 ZJH 基础、目标、25 组
    m_strOffsetOwner = st.strVarsOwner;                  // 20261029 ZJH 审核 A3-2：下面填的是这个品种的补偿量（改格子时带它，运行时核）
    m_bFillingOffsets = true;                            // 20261011 ZJH 下面的 setText / setFlags 都会发 itemChanged：不当用户改动
    m_pOffsets->setRowCount(nRows);                      // 20261011 ZJH 行数不变时是空操作
    // 20261031 ZJH 逐行填：基础、目标、各组
    for (int i = 0; i < nRows; ++i) {
        // 20261011 ZJH 这一行的补偿量
        const align::OffsetEntry e = i == 0 ? st.vars.baseOffset : (i == 1 ? st.vars.targetOffset : st.vars.offsetGroup(i - 2));
        const double arrValue[3] = {e.dX, e.dY, e.dD};     // 20261031 ZJH X / Y / D 三个量
        const bool bCurrent = i >= 2 && i - 2 == nGroup;   // 20261011 ZJH 补偿节点现在用的组：名称前加「▶」、整行加粗（选中态盖不掉）
        // 20261031 ZJH 四列：名称、X、Y、D
        for (int c = 0; c < 4; ++c) {
            QTableWidgetItem* pItem = m_pOffsets->item(i, c);  // 20261031 ZJH 这一格
            if (!pItem) {  // 20261031 ZJH 还没建过
                pItem = new QTableWidgetItem();   // 20261011 ZJH 第一次填：建格子
                m_pOffsets->setItem(i, c, pItem);              // 20261031 ZJH 放进表里
            }
            const bool bCell = c > 0 && !(i == 1 && c == 3);   // 20261011 ZJH 数值格（目标补偿没有角度格）
            QString strText;                                    // 20261011 ZJH 显示
            if (c == 0) strText = offsetRowName(i);   // 20261028 ZJH P3-b：名称格只写行名（现在用的组前面的 ▶ 挪到图标）
            else strText = bCell ? QString::number(arrValue[c - 1], 'g', 8) : QStringLiteral("—");         // i18n: skip（数值 / 占位）
            pItem->setText(strText);   // 20261011 ZJH 同值不发信号、不重画
            // 20261028 ZJH P3-b：现在用的组在名称格前挂一个播放图标（强调色）；有没有变了才设（QIcon 比不出相等，照设会每轮重画）
            if (c == 0 && pItem->icon().isNull() == bCurrent) pItem->setIcon(bCurrent ? themedIcon(QString::fromLatin1(icons::kPlay), IconTone::Accent) : QIcon());
            Qt::ItemFlags fl = Qt::ItemIsEnabled | Qt::ItemIsSelectable;   // 20261011 ZJH 名称格与占位格只可选
            if (bCell && bCan) fl |= Qt::ItemIsEditable;                   // 20261011 ZJH 数值格且改得了：可改
            if (pItem->flags() != fl) pItem->setFlags(fl);                 // 20261011 ZJH setFlags 必发 itemChanged：变了才设
            QFont f = m_pOffsets->font();  // 20261031 ZJH 表的字体
            f.setBold(bCurrent);       // 20261031 ZJH 当前组整行加粗
            pItem->setFont(f);         // 20261011 ZJH 同值不发信号
            if (!bCell && c > 0) pItem->setForeground(t.colorTextDim);   // 20261011 ZJH 占位格灰
        }
    }
    m_bFillingOffsets = false;                   // 20261031 ZJH 程序化填表结束
    // 20261031 ZJH 名称列宽只量一次
    if (!m_bOffsetsSized) {
        m_pOffsets->resizeColumnToContents(0);   // 20261011 ZJH 名称列填完量一次（不逐项重摆）
        m_bOffsetsSized = true;                  // 20261031 ZJH 量过了
    }
    // 20261011 ZJH 表高按行数定（整页在滚动区里滚，表自己不出滚动条）
    const int nRowH = m_pOffsets->verticalHeader()->defaultSectionSize();
    m_pOffsets->setFixedHeight(m_pOffsets->horizontalHeader()->height() + nRowH * nRows + 4);  // 20261031 ZJH 表头加各行高加一点余量
    // 20261031 ZJH 改不了：表下写原因
    if (!bCan) {
        // 20261011 ZJH 改不了：说原因（灰）
        m_pOffsetNote->setText(!m_hooks.fnSetOffset ? tr("改补偿量没接上（无头或测试宿主）")
                                                    : tr("装配工位没装配上：补偿量改不了（启动一次或重装之后再试）"));
        bindThemedColor(m_pOffsetNote, &ThemeTokens::colorTextDim);   // 20261028 ZJH P3-e：登记成跟主题的行内样式（审核 V18）
        m_bOffsetBlockedNote = true;     // 20261031 ZJH 记下表下现在写的是「改不了」
    } else if (m_bOffsetBlockedNote) {   // 20261031 ZJH 改得了、表下还挂着「改不了」
        m_pOffsetNote->clear();          // 20261011 ZJH 现在改得了（例如刚装配上）：「改不了」的原因作废
        m_bOffsetBlockedNote = false;    // 20261031 ZJH 清掉了
    }
}

// 20261031 ZJH EWMA 偏置那一行的字（不是补偿节点 = 空）
QString AsmInspector::biasText() const {
    return m_pBiasText->isHidden() ? QString() : m_pBiasText->text();   // 20261012 ZJH 不是补偿节点（藏着）= 空
}

// 20261031 ZJH EWMA 段下面的结论（不是补偿节点 = 空）
QString AsmInspector::biasNoteText() const {
    return m_pBiasNote->isHidden() ? QString() : m_pBiasNote->text();   // 20261012 ZJH 不是补偿节点（藏着）= 空
}

QString AsmInspector::clearBiasTip() const { return m_pBtnClearBias->toolTip(); }   // 20261012 ZJH 悬停说明
QString AsmInspector::replayNoteText() const { return m_pReplayNote->text(); }      // 20261012 ZJH 重放结论

// 20261031 ZJH 用例口子：在补偿量表的一格上打开编辑器
bool AsmInspector::openOffsetEditor(int nRow, int nCol) {
    if (m_pOffsets->isHidden()) return false;                         // 20261012 ZJH 不是补偿节点
    QTableWidgetItem* pItem = m_pOffsets->item(nRow, nCol + 1);       // 20261012 ZJH 列 0 是名称
    if (!pItem || !(pItem->flags() & Qt::ItemIsEditable)) return false;  // 20261031 ZJH 越界或不可改
    m_pOffsets->setCurrentItem(pItem);  // 20261031 ZJH 选中这一格
    m_pOffsets->editItem(pItem);                                      // 20261012 ZJH 与用户双击同一条路：编辑器拿到焦点
    return true;                        // 20261031 ZJH 打开了
}

// 20261031 ZJH 退出「再点一次清零」：按钮文字与语气复原
void AsmInspector::disarmClearBias() {
    if (!m_bClearArmed) return;                 // 20261012 ZJH 本来就没上膛
    m_bClearArmed = false;                      // 20261012 ZJH 复原
    m_pClearArm->stop();                        // 20261031 ZJH 停倒计时
    m_pBtnClearBias->setText(tr("清零"));                   // 20261031 ZJH 按钮字复原
    setButtonTone(m_pBtnClearBias, ButtonTone::Danger);   // 20261028 ZJH P3-e 评审：撤了上膛，回平时的红描边
}

// 20261031 ZJH 用例口子：按「清零」一下，交回清没清成
bool AsmInspector::clickClearBias() {
    if (m_pBtnClearBias->isHidden() || !m_pBtnClearBias->isEnabled()) return false;   // 20261012 ZJH 不是补偿节点 / 灰着
    m_pBtnClearBias->click();   // 20261012 ZJH 与用户点按钮同一条路
    return m_bLastClearOk;      // 20261012 ZJH 清没清成
}

// 20261031 ZJH 按引擎变量快照重写 EWMA 偏置那一行与清零按钮（只在补偿节点页上屏）
void AsmInspector::refreshBias() {
    const bool bShow = m_strNode == assembly::trunk::kCompensate;   // 20261012 ZJH 只在补偿节点页上屏
    m_pBiasHead->setVisible(bShow);  // 20261031 ZJH EWMA 段标题
    m_pBiasText->setVisible(bShow);  // 20261031 ZJH EWMA 偏置一行
    m_pBtnClearBias->setVisible(bShow);  // 20261031 ZJH 清零按钮
    m_pBiasNote->setVisible(bShow);      // 20261031 ZJH 清零结论
    if (!bShow) return;                  // 20261031 ZJH 不是补偿节点：藏起就完
    const AsmStatusView st = m_hooks.fnStatus ? m_hooks.fnStatus(m_strStation) : AsmStatusView();   // 20261012 ZJH 引擎变量快照（没装配 = 全零）
    // 20261012 ZJH 补偿节点此刻的参数（开关、总量限幅；读不出 = 没开）
    const abi::ParamSet psComp = m_hooks.fnNodeParams ? m_hooks.fnNodeParams(m_strStation, assembly::trunk::kCompensate) : abi::ParamSet();
    const AsmEwmaLine el = asmEwmaLine(m_def, st.vars.ewma, psComp, st.bHasRuntime);   // 20261012 ZJH 与看板同一句（同值不重画）
    m_pBiasText->setText(el.strText);  // 20261031 ZJH 摆上那一句
    if (el.bWarn) bindThemedColor(m_pBiasText, &ThemeTokens::colorWarnText); else clearThemedStyle(m_pBiasText);   // 20261012 ZJH Q7 评审 B-M7：到了总量限幅用警示色；20261028 ZJH P3-e：登记成跟主题的行内样式（审核 V18）
    // 20261012 ZJH Q7 评审 B-M5：结论只属于当时那个品种——换了品种清掉
    if (!m_strBiasNoteOwner.isEmpty() && st.strVarsOwner != m_strBiasNoteOwner) {
        m_pBiasNote->clear();  // 20261031 ZJH 清掉结论
        m_strBiasNoteOwner.clear();  // 20261031 ZJH 结论不再属于哪个品种
        disarmClearBias();             // 20261031 ZJH 上膛也作废
    }
    // 20261012 ZJH 清零按钮：接上了、装配上了、不忙、学过（B-M2）才亮；灰着时悬停说原因（Q7 评审 B-M1 / B-I4）
    QString strWhyNot;   // 20261012 ZJH 点不了的原因（空 = 点得了）
    if (!m_hooks.fnClearBias) strWhyNot = tr("清零没接上（无头或测试宿主）");  // 20261031 ZJH 组合根没给清零入口
    else if (!st.bHasRuntime) strWhyNot = tr("装配工位没装配上");        // 20261031 ZJH 装配工位没装配上
    else if (st.bBusy) strWhyNot = tr("动作进行中，跑完再清");             // 20261031 ZJH 正忙
    else if (!assembly::asmEwmaLearned(st.vars.ewma)) strWhyNot = tr("还没学到 B，没什么可清");  // 20261031 ZJH 还没学到偏置
    const bool bCan = strWhyNot.isEmpty();   // 20261012 ZJH 点得了
    m_pBtnClearBias->setEnabled(bCan);       // 20261031 ZJH 按能不能点亮灭
    if (!bCan) disarmClearBias();            // 20261012 ZJH 上膛之后变得点不了：复原
    // 20261012 ZJH Q7 评审 B-M9：固化的做法写在悬停里（目标补偿与 B 方向相反）
    const QString strTip = tr("把这份配方学到的 B 与件数清掉（记审计、立即存盘）：点一下变「再点一次清零」，3 秒内再点才清；重新标定会自动清。\n"
                              "要把 B 固化进目标补偿：填 −B（只有 X / Y），再关掉 EWMA、清零");
    // 20261031 ZJH 灰着时悬停说明后面接上原因
    m_pBtnClearBias->setToolTip(bCan ? strTip : strTip + tr("\n现在点不了：%1").arg(strWhyNot));
}

// 20261031 ZJH 按了清零：第一下上膛，3 秒内第二下经钩子归零、落盘、记审计
void AsmInspector::onClearBias() {
    m_bLastClearOk = false;  // 20261031 ZJH 先按没清成算
    if (!m_hooks.fnClearBias) return;                     // 20261012 ZJH 没接上（按钮本来就灰）
    const AsmStatusView st = m_hooks.fnStatus ? m_hooks.fnStatus(m_strStation) : AsmStatusView();   // 20261012 ZJH 界面上看到的品种与 B
    if (!m_bClearArmed) {    // 20261031 ZJH 还没上膛：这一下只上膛
        // 20261012 ZJH Q7 评审 B-I4：第一下只上膛——清掉要重新学十来件，3 秒内再点一次才清（不弹框）
        m_bClearArmed = true;
        m_pBtnClearBias->setText(tr("再点一次清零"));             // 20261031 ZJH 按钮字换成「再点一次」
        setButtonTone(m_pBtnClearBias, ButtonTone::Stop);   // 20261028 ZJH P3-e 评审：上膛 = 红实心白字（再点就清），与平时分得开
        m_pClearArm->start();  // 20261031 ZJH 起 3 秒倒计时
        // 20261031 ZJH 结论处写清楚要清的是哪个品种的 B 与件数
        m_pBiasNote->setText(tr("再点一次确认：清掉这份配方学到的 B = %1（%2 件）；清掉之后要重新学十来件")   // 20261102 ZJH 第 2 刀 P2：品种并进配方
                                 .arg(asmEwmaUmText(st.vars.ewma.poseBias))
                                 .arg(st.vars.ewma.nUpdates));
        bindThemedColor(m_pBiasNote, &ThemeTokens::colorWarnText);   // 20261028 ZJH P3-e：登记成跟主题的行内样式（审核 V18）
        m_strBiasNoteOwner = st.strVarsOwner;   // 20261012 ZJH 提示属于这个品种
        return;          // 20261031 ZJH 等第二下
    }
    disarmClearBias();   // 20261012 ZJH 第二下：复原按钮，真清
    QString strErr;      // 20261012 ZJH 没清成的原因
    // 20261012 ZJH Q7 评审 A-M4：带上界面上看到的品种（运行时核对：PLC 刚换了品种就拒）
    // 20261013 ZJH Q9c 评审 B-M2：同清这一槽——带上膛时的品种
    const QString strArmedOwner = m_strBiasNoteOwner.isEmpty() ? st.strVarsOwner : m_strBiasNoteOwner;
    m_bLastClearOk = m_hooks.fnClearBias(m_strStation, strArmedOwner, &strErr);   // 20261012 ZJH 认品种、归零、落盘、记审计
    const QString strTime = QTime::currentTime().toString(QStringLiteral("HH:mm:ss"));   // i18n: skip（时刻格式）
    const AsmStatusView after = m_hooks.fnStatus ? m_hooks.fnStatus(m_strStation) : AsmStatusView();   // 20261012 ZJH 清过之后
    if (m_bLastClearOk) {  // 20261031 ZJH 清成了
        m_pBiasNote->setText(tr("%1 EWMA 偏置已清零（已存盘、记审计）").arg(strTime));                 // 20261031 ZJH 说清成了
        bindThemedColor(m_pBiasNote, &ThemeTokens::colorOkText);   // 20261028 ZJH P3-e：登记成跟主题的行内样式（审核 V18）
    } else if (!assembly::asmEwmaLearned(after.vars.ewma)) {       // 20261031 ZJH 内存里已清（B 已没学到），只是没存上盘
        // 20261012 ZJH Q7 评审 B-M5：内存里已清、只是没存上盘——不说「没清成」，琥珀色写运行时给的原因
        m_pBiasNote->setText(tr("%1 %2").arg(strTime, strErr));
        bindThemedColor(m_pBiasNote, &ThemeTokens::colorWarnText);   // 20261028 ZJH P3-e：登记成跟主题的行内样式（审核 V18）
    } else {  // 20261031 ZJH 没清成
        m_pBiasNote->setText(tr("%1 EWMA 偏置没清成：%2").arg(strTime, strErr));  // 20261031 ZJH 说原因
        bindThemedColor(m_pBiasNote, &ThemeTokens::colorNgText);   // 20261028 ZJH P3-e：登记成跟主题的行内样式（审核 V18）
    }
    m_strBiasNoteOwner = st.strVarsOwner;   // 20261012 ZJH 结论属于这个品种
    refreshBias();   // 20261012 ZJH 按引擎现值重写那一行（清成了按钮随之变灰）
}

// 20261031 ZJH 按引擎变量快照重填示教槽表（只在拾取求解页上屏）
void AsmInspector::refreshPickSlots() {
    const bool bShow = m_strNode == assembly::trunk::kPickSolve;   // 20261013 ZJH 只在拾取求解页上屏
    m_pPickHead->setVisible(bShow);  // 20261031 ZJH 示教槽段标题
    m_pPickSlots->setVisible(bShow);  // 20261031 ZJH 示教槽表
    m_pBtnClearSlot->setVisible(bShow);  // 20261031 ZJH 「清这一槽」按钮
    m_pPickNote->setVisible(bShow);      // 20261031 ZJH 表下的结论
    if (!bShow) return;                  // 20261031 ZJH 不是拾取求解：藏起就完
    const AsmStatusView st = m_hooks.fnStatus ? m_hooks.fnStatus(m_strStation) : AsmStatusView();   // 20261013 ZJH 引擎变量快照（没装配 = 全空）
    // 20261013 ZJH 分不分槽：拾取求解此刻的参数（读不出 = 不分，只列槽 0）
    const bool bSlots = m_hooks.fnNodeParams && m_hooks.fnNodeParams(m_strStation, assembly::trunk::kPickSolve).value(QStringLiteral("slots")).toBool();
    m_vecPickRows = asmPickSlotRows(st.vars.pick, bSlots);  // 20261031 ZJH 算出表上的行
    // 20261013 ZJH 结论只属于当时那个品种——换了品种清掉（同 EWMA 清零，Q7 评审 B-M5）
    if (!m_strSlotNoteOwner.isEmpty() && st.strVarsOwner != m_strSlotNoteOwner) {
        m_pPickNote->clear();  // 20261031 ZJH 清掉结论
        m_strSlotNoteOwner.clear();  // 20261031 ZJH 结论不再属于哪个品种
        disarmClearPickSlot();         // 20261031 ZJH 上膛也作废
    }
    // 20261013 ZJH 填表：行数不变时 setRowCount 是空操作、同值 setText 不重画——选中行留着。
    // 20261013 ZJH Q9c 评审 B-S1：改模型时挡住表的信号（选中变化的槽不在删行半路上跑）；行数变了，上膛的那一槽作废
    const int nRows = static_cast<int>(m_vecPickRows.size());
    if (m_pPickSlots->rowCount() != nRows) disarmClearPickSlot();  // 20261031 ZJH 行数变了：上膛的那一槽作废
    const QSignalBlocker blkTable(m_pPickSlots);                   // 20261031 ZJH 挡住表的信号，出作用域恢复
    m_pPickSlots->setRowCount(nRows);  // 20261031 ZJH 行数不变时是空操作
    // 20261031 ZJH 逐行填
    for (int i = 0; i < nRows; ++i) {
        const AsmPickSlotRow& r = m_vecPickRows.at(i);             // 20261031 ZJH 这一行
        const QString arrText[4] = {r.strSlot, r.strTime, r.strGrip, r.strFrame};   // 20261013 ZJH 四列
        // 20261031 ZJH 四列：槽、示教时刻、抓取位姿、料坐标系
        for (int c = 0; c < 4; ++c) {
            QTableWidgetItem* pItem = m_pPickSlots->item(i, c);                     // 20261031 ZJH 这一格
            if (!pItem) {  // 20261031 ZJH 还没建过
                pItem = new QTableWidgetItem();   // 20261013 ZJH 第一次填：建格子
                pItem->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);          // 20261031 ZJH 只可选，不可改
                m_pPickSlots->setItem(i, c, pItem);  // 20261031 ZJH 放进表里
            }
            pItem->setText(arrText[c]);    // 20261013 ZJH 同值不发信号、不重画
            pItem->setToolTip(arrText[c]);  // 20261013 ZJH 窄栏里截断时悬停看全
        }
    }
    // 20261031 ZJH 列宽只量一次（有行才量）
    if (!m_bPickSized && nRows > 0) {
        for (int c = 0; c < 3; ++c) m_pPickSlots->resizeColumnToContents(c);   // 20261013 ZJH 填完量一次（不逐项重摆）
        m_bPickSized = true;  // 20261031 ZJH 量过了
    }
    // 20261013 ZJH 表高按行数定（整页在滚动区里滚，表自己不出滚动条）
    const int nRowH = m_pPickSlots->verticalHeader()->defaultSectionSize();
    // 20261031 ZJH 表头加各行高加一点余量（至少一行高）
    m_pPickSlots->setFixedHeight(m_pPickSlots->horizontalHeader()->height() + nRowH * qMax(1, nRows) + 4);
    updateClearSlotButton(st);   // 20261013 ZJH 按钮跟上
}

// 20261031 ZJH 只摆「清这一槽」的亮灭与悬停，不动表
void AsmInspector::updateClearSlotButton(const AsmStatusView& st) {
    // 20261013 ZJH 「清这一槽」：接上了、装配上了、不忙、选中的那一槽示教过才亮；灰着时悬停说原因
    const int nRow = selectedPickRow();     // 20261013 ZJH 选中的行
    QString strWhyNot;                      // 20261013 ZJH 点不了的原因（空 = 点得了）
    if (!m_hooks.fnClearPickSlot) strWhyNot = tr("清示教槽没接上（无头或测试宿主）");  // 20261031 ZJH 组合根没给清槽入口
    else if (!st.bHasRuntime) strWhyNot = tr("装配工位没装配上");              // 20261031 ZJH 装配工位没装配上
    else if (st.bBusy) strWhyNot = tr("动作进行中，跑完再清");                   // 20261031 ZJH 正忙
    else if (nRow < 0) strWhyNot = tr("先在表里选一槽");                      // 20261031 ZJH 还没选一槽
    else if (!m_vecPickRows.value(nRow).bTaught) strWhyNot = tr("这一槽没示教过，没什么可清");  // 20261031 ZJH 选中的槽没示教过
    const bool bCan = strWhyNot.isEmpty();  // 20261031 ZJH 原因为空才点得了
    m_pBtnClearSlot->setEnabled(bCan);  // 20261031 ZJH 按能不能点亮灭
    if (!bCan) disarmClearPickSlot();   // 20261013 ZJH 上膛之后变得点不了：复原
    const QString strTip = tr("清掉选中那一槽的示教（记审计、立即存盘）：点一下变「再点一次清掉」，3 秒内再点才清；清掉之后这个朝向的料要重新示教才能拾取");  // 20261031 ZJH 悬停说明
    // 20261031 ZJH 灰着时悬停说明后面接上原因
    m_pBtnClearSlot->setToolTip(bCan ? strTip : strTip + tr("\n现在点不了：%1").arg(strWhyNot));
}

// 20261031 ZJH 选中的行（没选 = −1，只有一行时就是它）
int AsmInspector::selectedPickRow() const {
    const int nRow = m_pPickSlots->currentRow();   // 20261013 ZJH 选中的行（没选 = −1）
    if (nRow >= 0 && nRow < m_vecPickRows.size()) return nRow;  // 20261031 ZJH 选中的有效
    return m_vecPickRows.size() == 1 ? 0 : -1;     // 20261013 ZJH 只有一行（不分槽、别的槽都没示教）：就是它
}

// 20261031 ZJH 退出「再点一次清掉」：按钮文字与语气复原
void AsmInspector::disarmClearPickSlot() {
    if (m_nArmedSlot < 0) return;          // 20261013 ZJH 本来就没上膛
    m_nArmedSlot = -1;                     // 20261013 ZJH 复原
    m_pSlotArm->stop();                    // 20261031 ZJH 停倒计时
    m_pBtnClearSlot->setText(tr("清这一槽"));                 // 20261031 ZJH 按钮字复原
    setButtonTone(m_pBtnClearSlot, ButtonTone::Danger);   // 20261028 ZJH P3-e 评审：撤了上膛，回平时的红描边
}

// 20261031 ZJH 按了「清这一槽」：第一下上膛，3 秒内对同一槽第二下才经钩子清
void AsmInspector::onClearPickSlot() {
    m_bLastClearSlotOk = false;  // 20261031 ZJH 先按没清成算
    const int nRow = selectedPickRow();                   // 20261013 ZJH 选中的行
    if (!m_hooks.fnClearPickSlot || nRow < 0) return;     // 20261013 ZJH 没接上 / 没选（按钮本来就灰）
    const int nSlot = m_vecPickRows.value(nRow).nSlot;    // 20261013 ZJH Q9c 评审 B-M10 清哪一槽（行号不一定是槽号）
    const AsmStatusView st = m_hooks.fnStatus ? m_hooks.fnStatus(m_strStation) : AsmStatusView();   // 20261013 ZJH 界面上看到的品种
    const QString strSlot = m_vecPickRows.value(nRow).strSlot;   // 20261013 ZJH 这一槽的说法
    if (m_nArmedSlot != nSlot) {  // 20261031 ZJH 还没对这一槽上膛：这一下只上膛
        // 20261013 ZJH 第一下（或换了一槽）只上膛——清掉要重新示教，3 秒内再点一次才清（不弹框）
        m_nArmedSlot = nSlot;
        m_pBtnClearSlot->setText(tr("再点一次清掉"));             // 20261031 ZJH 按钮字换成「再点一次」
        setButtonTone(m_pBtnClearSlot, ButtonTone::Stop);   // 20261028 ZJH P3-e 评审：上膛 = 红实心白字（再点就清）
        m_pSlotArm->start();                    // 20261031 ZJH 起 3 秒倒计时
        // 20261031 ZJH 结论处写清楚要清的是哪个品种的哪一槽
        m_pPickNote->setText(tr("再点一次确认：清掉「%1」示教；清掉之后这个朝向的料要重新示教才能拾取").arg(strSlot));
        bindThemedColor(m_pPickNote, &ThemeTokens::colorWarnText);   // 20261028 ZJH P3-e：登记成跟主题的行内样式（审核 V18）
        m_strSlotNoteOwner = st.strVarsOwner;   // 20261013 ZJH 提示属于这个品种
        return;              // 20261031 ZJH 等第二下
    }
    disarmClearPickSlot();   // 20261013 ZJH 第二下：复原按钮，真清
    QString strErr;          // 20261013 ZJH 没清成的原因
    // 20261013 ZJH Q9c 评审 B-M2：带上膛时提示里的品种（第一下与第二下之间 PLC 换了品种，运行时就拒；原来带第二下那一刻的，会清掉别的品种那一槽）
    const QString strArmedOwner = m_strSlotNoteOwner.isEmpty() ? st.strVarsOwner : m_strSlotNoteOwner;
    m_bLastClearSlotOk = m_hooks.fnClearPickSlot(m_strStation, strArmedOwner, nSlot, &strErr);   // 20261013 ZJH 认品种、清、落盘、记审计
    const QString strTime = QTime::currentTime().toString(QStringLiteral("HH:mm:ss"));   // i18n: skip（时刻格式）
    if (m_bLastClearSlotOk) {  // 20261031 ZJH 清成了
        m_pPickNote->setText(tr("%1 「%2」的示教已清掉（已存盘、记审计）").arg(strTime, strSlot));        // 20261031 ZJH 说清成了
        bindThemedColor(m_pPickNote, &ThemeTokens::colorOkText);   // 20261028 ZJH P3-e：登记成跟主题的行内样式（审核 V18）
    } else {                   // 20261031 ZJH 没清成
        m_pPickNote->setText(tr("%1 「%2」没清掉：%3").arg(strTime, strSlot, strErr));         // 20261031 ZJH 说原因
        bindThemedColor(m_pPickNote, &ThemeTokens::colorNgText);   // 20261028 ZJH P3-e：登记成跟主题的行内样式（审核 V18）
    }
    m_strSlotNoteOwner = st.strVarsOwner;   // 20261013 ZJH 结论属于这个品种
    refreshPickSlots();   // 20261013 ZJH 按引擎现值重填（清成了那一行变「—」、按钮随之变灰）
}

int AsmInspector::pickSlotRowCount() const { return m_pPickSlots->isHidden() ? 0 : m_pPickSlots->rowCount(); }   // 20261013 ZJH 藏着 = 0

// 20261031 ZJH 示教槽表一格的字（没有这一格 = 空）
QString AsmInspector::pickSlotCell(int nRow, int nCol) const {
    const QTableWidgetItem* pItem = m_pPickSlots->item(nRow, nCol);   // 20261013 ZJH 那一格
    return pItem ? pItem->text() : QString();  // 20261031 ZJH 交回它的字
}

// 20261031 ZJH 用例口子：选中示教槽表的一行
bool AsmInspector::selectPickSlot(int nRow) {
    if (m_pPickSlots->isHidden() || nRow < 0 || nRow >= m_pPickSlots->rowCount()) return false;   // 20261013 ZJH 藏着 / 越界
    m_pPickSlots->selectRow(nRow);                 // 20261013 ZJH 与用户点一行同一条路（发选中变了）
    m_pPickSlots->setCurrentCell(nRow, 0);         // 20261031 ZJH 当前格跟着到这一行（「清这一槽」按它认）
    return true;  // 20261031 ZJH 选上了
}

// 20261031 ZJH 用例口子：按「清这一槽」一下，交回清没清成
bool AsmInspector::clickClearPickSlot() {
    if (m_pBtnClearSlot->isHidden() || !m_pBtnClearSlot->isEnabled()) return false;   // 20261013 ZJH 不是拾取求解 / 灰着
    m_pBtnClearSlot->click();      // 20261013 ZJH 与用户点按钮同一条路
    return m_bLastClearSlotOk;     // 20261013 ZJH 清没清成
}

// 20261031 ZJH 「清这一槽」能不能按（露着且亮着）
bool AsmInspector::clearPickSlotEnabled() const { return !m_pBtnClearSlot->isHidden() && m_pBtnClearSlot->isEnabled(); }

QString AsmInspector::clearPickSlotTip() const { return m_pBtnClearSlot->toolTip(); }  // 20261031 ZJH 「清这一槽」的悬停说明

QString AsmInspector::pickSlotNoteText() const { return m_pPickNote->isHidden() ? QString() : m_pPickNote->text(); }   // 20261013 ZJH 藏着 = 空

// 20261031 ZJH 用户改了补偿量表的一格：经钩子写引擎变量，成没成都排队按现值重填
void AsmInspector::onOffsetEdited(QTableWidgetItem* pItem) {
    if (m_bFillingOffsets || !pItem) return;   // 20261011 ZJH 程序填的 / 防御
    const int nRow = pItem->row();             // 20261011 ZJH 表行（0 基础、1 目标、2 起组）
    const int nAxis = pItem->column() - 1;     // 20261011 ZJH 列 1–3 → 轴 0–2
    if (nAxis < 0 || nAxis > 2) return;        // 20261011 ZJH 名称列（不可改，防御）
    const QString strTyped = pItem->text().trimmed();    // 20261011 ZJH 敲进来的
    bool bNum = false;                                    // 20261011 ZJH 是不是数
    const double dValue = strTyped.toDouble(&bNum);       // 20261031 ZJH 敲进来的能不能换成数
    // 20261011 ZJH 表行 → 运行时行号：行 0 基础、行 1 目标、行 2 起组号
    const int nEngineRow = nRow == 0 ? assembly::kAsmOffsetRowBase : (nRow == 1 ? assembly::kAsmOffsetRowTarget : nRow - 2);
    QString strErr;   // 20261011 ZJH 没改成的原因
    m_bLastOffsetOk = false;  // 20261031 ZJH 先按没改成算
    if (!bNum) strErr = tr("「%1」不是数").arg(strTyped);  // 20261031 ZJH 不是数
    else if (!m_hooks.fnSetOffset) strErr = tr("改补偿量没接上（无头或测试宿主）");  // 20261031 ZJH 组合根没给改补偿量的入口
    // 20261029 ZJH 审核 A3-2：带上表上显示的那个品种（PLC 刚换了品种、表还没刷时运行时拒，不往别的品种里写）
    else m_bLastOffsetOk = m_hooks.fnSetOffset(m_strStation, m_strOffsetOwner, nEngineRow, nAxis, dValue, &strErr);   // 20261011 ZJH 改引擎变量、落盘、记审计
    const QString strAxis = nAxis == 0 ? QStringLiteral("X") : (nAxis == 1 ? QStringLiteral("Y") : QStringLiteral("D"));   // i18n: skip（轴名）
    m_bOffsetBlockedNote = false;   // 20261011 ZJH 下面写的是这次改动的结论
    if (m_bLastOffsetOk) {          // 20261031 ZJH 改成了
        // 20261031 ZJH 说改成了：哪一行、哪个轴、新值
        m_pOffsetNote->setText(tr("%1 %2 已改为 %3（已存盘、记审计）").arg(offsetRowName(nRow), strAxis, QString::number(dValue, 'g', 8)));
        bindThemedColor(m_pOffsetNote, &ThemeTokens::colorOkText);   // 20261028 ZJH P3-e：登记成跟主题的行内样式（审核 V18）
    } else {                        // 20261031 ZJH 没改成
        m_pOffsetNote->setText(tr("%1 %2 没改成：%3").arg(offsetRowName(nRow), strAxis, strErr));  // 20261031 ZJH 说原因
        bindThemedColor(m_pOffsetNote, &ThemeTokens::colorNgText);   // 20261028 ZJH P3-e：登记成跟主题的行内样式（审核 V18）
    }
    // 20261011 ZJH 按引擎现值重填（没改成的格子回到原值；落盘失败时改动留在内存里，格子显示新值）。
    // 排到事件循环里：用户回车提交时编辑器还开着（EditingState），这里直接填会被跳过
    QMetaObject::invokeMethod(this, [this] { refreshOffsets(); }, Qt::QueuedConnection);
}

// 20261102 ZJH 第 2 刀 P1（A8）：基准段——选中「拍照定位·对象」且定义里有目标+对象位置才露；动作在跑时灰着（闭环正用着基准）
void AsmInspector::refreshRefs() {
    const bool bShow = m_strNode == assembly::trunk::kCapObject && m_pRefPanel->hasRows();   // 20261102 ZJH 该不该露
    m_pRefHead->setVisible(bShow);    // 20261102 ZJH 标题
    m_pRefPanel->setVisible(bShow);   // 20261102 ZJH 面板
    m_pRefNote->setVisible(bShow && !m_pRefNote->text().isEmpty());   // 20261102 ZJH 结论（有才占地方）
    if (!bShow) return;               // 20261102 ZJH 不露就不刷
    const AsmStatusView st = m_hooks.fnStatus ? m_hooks.fnStatus(m_strStation) : AsmStatusView();   // 20261102 ZJH 此刻的状态
    m_pRefPanel->setBlocked(st.bBusy ? tr("动作进行中：跑完再设基准") : QString());   // 20261102 ZJH 忙时灰着、说原因
    m_pRefPanel->refresh();           // 20261102 ZJH 字与数框跟引擎变量（正在输入的那一行不动）
}

// 20261102 ZJH 用例口子：基准段露着
bool AsmInspector::refShown() const { return !m_pRefPanel->isHidden(); }

// 20261102 ZJH 用例口子：基准段下面的结论
QString AsmInspector::refNoteText() const { return m_pRefNote->text(); }

// 20261031 ZJH 上屏：立刻取一次、开始定时
void AsmInspector::showEvent(QShowEvent* pEvent) {
    QWidget::showEvent(pEvent);  // 20261031 ZJH 先走基类
    refresh();          // 20261011 ZJH 上屏立刻取一次
    m_pPoll->start();   // 20261011 ZJH 开始定时
}

// 20261031 ZJH 下屏：停定时
void AsmInspector::hideEvent(QHideEvent* pEvent) {
    QWidget::hideEvent(pEvent);  // 20261031 ZJH 先走基类
    m_pPoll->stop();    // 20261011 ZJH 下屏不取
}

}  // namespace quartz::ui
