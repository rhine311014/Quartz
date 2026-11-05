#include "EditorToolBar.h"
#include "UiMetrics.h"   // 20261028 ZJH P3-i（审核 V10）：边距 / 间隔取刻度令牌
#include "IconNames.h"   // 20261028 ZJH P3-c 视觉体系：工具条按钮的图标名
#include "Icons.h"       // 20261028 ZJH P3-c：themedIcon
#include <QToolButton>   // 20261021 ZJH Q17-P1：提示区动作按钮

#include <QFontMetrics>   // 20261011 ZJH Q2e 评审 B-I1：入口上的长工位名中间省略

#include "Theme.h"
#include "EditorKeys.h"   // 20260925 ZJH A4：快捷键与提示里的按键都从这张表取
#include "ElidedChip.h"   // 20260927 ZJH ③ P3：「真发已开」芯片（文字会变长，要能省略）

#include <QAbstractItemView>  // 20261007 ZJH P2-5a 复审 Minor 11：下拉列表里长名省略
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStyle>
#include <QStyleOptionComboBox>   // 20261007 ZJH P2-5a 复审 Minor 11：按内容算下拉宽度 / 画省略的当前项
#include <QStylePainter>          // 20261007 ZJH P2-5a 复审 Minor 11：同上
#include <QTimer>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
#include <algorithm>          // 20261007 ZJH P2-5a 复审 Minor 11：std::max / std::min

namespace quartz::ui {

namespace {
constexpr int kHintTimeoutMs = 5000;   // 20260907 ZJH 简报：提示区 5 秒自清
constexpr int kStationTextMinPx = 48;   // 20261007 ZJH P2-5a 复审 Minor 11：工位下拉文字区的下限（单字工位名也别窄成一条缝）
constexpr int kStationTextMaxPx = 240;  // 20261007 ZJH P2-5a 复审 Minor 11：上限（再长省略、悬停看全名，不把全屏主窗口撑出屏幕）

// 20261007 ZJH P2-5a 复审 Minor 11：当前项放不下时中间省略（「WS0-位…目标」两头都看得到）。QComboBox 自己画当前项不省略、只截断，
// 截图里只剩「WS0-」就是它；这里只换画的文字，itemText / currentText / findText 都还是全名（宿主按名字找工位不受影响）
class ElidedStationCombo : public QComboBox {
public:
    using QComboBox::QComboBox;  // 20261031 ZJH 沿用 QComboBox 的构造函数

protected:
    // 20261031 ZJH 自画当前项：框和箭头照常画，文字放不下时中间省略
    void paintEvent(QPaintEvent*) override {
        QStylePainter painter(this);                                             // 20261007 ZJH 与 QComboBox::paintEvent 同一套画法
        QStyleOptionComboBox opt;                                                // 20261007 ZJH 样式选项
        initStyleOption(&opt);                                                   // 20261007 ZJH 按当前状态填
        painter.drawComplexControl(QStyle::CC_ComboBox, opt);                    // 20261007 ZJH 框与箭头
        // 20261007 ZJH 文字区宽度（扣掉箭头与边框）：放不下就中间省略
        const QRect rText = style()->subControlRect(QStyle::CC_ComboBox, &opt, QStyle::SC_ComboBoxEditField, this);
        opt.currentText = fontMetrics().elidedText(opt.currentText, Qt::ElideMiddle, rText.width());   // 20261007 ZJH 省略
        painter.drawControl(QStyle::CE_ComboBoxLabel, opt);                      // 20261007 ZJH 当前项
    }
};

// 20260927 ZJH ③ P3：「试跑真发」开关可用时的提示（构造与恢复可用两处共用，一处写）
QString liveSwitchTip() {
    // 20261031 ZJH 试跑真发开关的悬停说明：缺省只拦截，打开后手点的试跑会真发
    return QCoreApplication::translate("quartz::ui::EditorToolBar", "缺省只拦截：试跑时写 PLC、发报文都不真发，只按产线口径校验并显示内容。\n"
                          "打开后，手点的试跑（试跑一帧 / 运行到此 / 只运行本节点）会真的发出去；打开时要再验一次身份");
}
}   // namespace

// 20261031 ZJH 构造：左边标题、方案名、工位下拉与入口，中间提示区，右边动作按钮
EditorToolBar::EditorToolBar(QWidget* pParent) : QWidget(pParent) {
    setFixedHeight(44);   // 20260907 ZJH 简报硬指标：与 TopBar 同高

    auto* pLayout = new QHBoxLayout(this);  // 20261031 ZJH 整条横排
    pLayout->setContentsMargins(hvMargins(uiTokens().nSpace3, 0));   // 同 TopBar：左右边距 12，固定高度不留竖直边距（20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(12, 0, 12, 0)）
    pLayout->setSpacing(uiTokens().nSpace2);                       // 同 TopBar：间距 8（20261028 ZJH P3-i：取刻度令牌，原 setSpacing(8)）

    // ---- 左侧：产品名 + 方案名 chip + 工位下拉，贴左排列 ----
    m_pTitle = new QLabel(tr("Quartz 编辑器"), this);
    m_pTitle->setObjectName(QStringLiteral("title"));   // 复用 Theme.cpp 的 QLabel#title 规则（字号/加粗），颜色本类再叠一层 colorAccent
    pLayout->addWidget(m_pTitle, 0, Qt::AlignVCenter);  // 20261031 ZJH 标题贴左、竖直居中

    m_pSolutionChip = new ElidedChip(this);   // 20261011 ZJH Q2c 评审 F19：会让路（方案名长度不可控），占位文案理由见头文件成员注释
    m_pSolutionChip->setChipText(tr("方案 —"));           // 20261031 ZJH 没有方案名时的占位字
    m_pSolutionChip->setObjectName(QStringLiteral("chip"));  // 20261031 ZJH 对象名，套 chip 的样式表规则
    // 20260907 ZJH 同 TopBar 三处 chip 的既有防御（TopBar.cpp 构造函数注释原文）：万一以后接上真实方案名，
    // 字符串来自方案 JSON、不完全可控，强制 PlainText 防止内容恰好含 '<'/'>' 被 Qt::AutoText 启发式误判成 HTML
    m_pSolutionChip->setTextFormat(Qt::PlainText);
    pLayout->addWidget(m_pSolutionChip, 0, Qt::AlignVCenter);  // 20261031 ZJH 方案名 chip 紧跟标题

    m_pStations = new ElidedStationCombo(this);                // 20261031 ZJH 工位下拉，长名中间省略
    // 20261007 ZJH P2-5a 复审 Minor 11：宽度不再交给 QComboBox 的缺省策略（AdjustToContentsOnFirstShow：第一次露面时按当时的项定宽、之后不再变——
    // 开机时只有短名，导入出「WS0-位置 0…」这类长名后下拉还是那么窄，截图只剩「WS0-」）。改成每次重填后按最长的名字定宽（fitStationWidth，有上限），
    // 最小尺寸提示压到几个字（不随长名撑宽工具条），长名中间省略、悬停看全名
    m_pStations->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);   // 20261007 ZJH 尺寸提示不跟内容走
    m_pStations->setMinimumContentsLength(4);                                    // 20261007 ZJH 提示只按 4 个字符算（真宽度由 fitStationWidth 定）
    m_pStations->view()->setTextElideMode(Qt::ElideMiddle);                      // 20261007 ZJH 展开的列表里长名也中间省略
    // 20260907 ZJH currentTextChanged 直连转发：setStations() 内部用 QSignalBlocker 包住 clear()/addItems()/
    // setCurrentIndex()，重建过程中的这些程序化变化不会被这条连接误当成"用户选择"转发出去；用户真的手动
    // 切换下拉项时才会经这条连接变成 stationChanged
    connect(m_pStations, &QComboBox::currentTextChanged, this, &EditorToolBar::stationChanged);
    // 20261007 ZJH P2-5a 复审 Minor 11：悬停提示跟着当前项（省略了也看得到全名）
    connect(m_pStations, &QComboBox::currentTextChanged, this, [this](const QString& strText) { m_pStations->setToolTip(strText); });
    pLayout->addWidget(m_pStations, 0, Qt::AlignVCenter);                  // 20261031 ZJH 工位下拉紧跟方案名
    // 20261011 ZJH Q2e-T6：「＋ 新建装配工位」紧跟工位下拉（新建工位与选工位是一回事的两面）；运行画面按权限与向导进度露 / 藏、改字
    m_pBtnNewAsm = new QPushButton(tr("新建装配工位"), this);   // 20261028 ZJH P3-c：「＋」字形换成图标
    m_pBtnNewAsm->setIcon(themedIcon(QString::fromLatin1(icons::kAdd)));   // 20261028 ZJH 「＋」图标（跟主题取色）
    m_pBtnNewAsm->setObjectName(QStringLiteral("asmWizardEntry"));   // i18n: skip（对象名）
    // 20261031 ZJH 悬停说明向导要做的四步（20261102 ZJH 第 1 刀 P1d：P2-f2 起是五步，标定在产品 Mark 之前）
    m_pBtnNewAsm->setToolTip(tr("新建装配工位：开「加工位」框（类型选好对位，主干、位置工位、标定点一起生成）；建好在左栏选中它，按六步调：拍照位置 › 标定 › 产品 Mark › 闭环试对 › PLC 指令 › 运行"));
    m_pBtnNewAsm->setVisible(false);  // 20261031 ZJH 缺省藏起，运行画面按权限露出
    connect(m_pBtnNewAsm, &QPushButton::clicked, this, &EditorToolBar::newAssemblyRequested);  // 20261031 ZJH 点了转成新建装配工位请求信号
    pLayout->addWidget(m_pBtnNewAsm, 0, Qt::AlignVCenter);                        // 20261031 ZJH 紧跟工位下拉
    // 20261012 ZJH Q6-T7：「精度体检」紧跟其后（调机态第四页；运行画面按权限露 / 藏）
    m_pBtnPrecision = new QPushButton(tr("精度体检"), this);
    m_pBtnPrecision->setIcon(themedIcon(QString::fromLatin1(icons::kCheckup)));   // 20261028 ZJH P3-c
    m_pBtnPrecision->setObjectName(QStringLiteral("precisionEntry"));   // i18n: skip（对象名）
    // 20261031 ZJH 悬停说明九步体检的内容
    m_pBtnPrecision->setToolTip(tr("九步精度排查：对金样、重复性、拟合残差、动静态差、内参、手眼残差、旋转中心、当量与间隙、贴合释放；结果导出报告"));
    m_pBtnPrecision->setVisible(false);  // 20261031 ZJH 缺省藏起，运行画面按权限露出
    connect(m_pBtnPrecision, &QPushButton::clicked, this, &EditorToolBar::precisionCheckRequested);  // 20261031 ZJH 点了转成精度体检请求信号
    pLayout->addWidget(m_pBtnPrecision, 0, Qt::AlignVCenter);  // 20261031 ZJH 紧跟新建装配工位入口

    // 20260907 ZJH 简报只给一处弹簧：左边（标题/方案/工位）贴左，右边（按钮+提示）贴右
    // 20260930 ZJH 用户 09-30「运行图像 UI 界面会变化，按理说不应该变化」：提示区原先是排在最右的普通 QLabel，
    // 它的最小宽度 = 整句话的宽度。试跑时冒出「已跑到「图像源」：1 个节点，全部正常，27.9 ms（…）」这种长句，
    // 按钮整排被推向左边，工具条的最小宽度还把调机态网格的中央列撑宽、左右两栏变窄；5 秒后提示清空又弹回去。
    // 改成：提示区顶替这根弹簧，住在工位下拉与按钮之间（stretch 1），而且是 ElidedChip——
    // 空的时候就是原来那根弹簧，按钮永远贴右不动；句子再长也只在这块空地里省略显示（全文在鼠标悬停提示里），不再撑宽任何东西
    m_pHint = new ElidedChip(this);
    // 20260907 ZJH 提示文字来自校验失败原因/应用失败原因等，内容可能包含节点名/JSON 片段等不受控字符串，
    // 同上防 HTML 误解析（ElidedChip 构造时已锁 PlainText，这句留着表明意图）
    m_pHint->setTextFormat(Qt::PlainText);
    m_pHint->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);   // 贴着工位下拉往右写，读起来顺
    // 20261101 ZJH P1-4（用户 11-01：顶栏提示被截断，只看得到半句）：放不下就折成两行（44 px 高放得下两行正文），两行还放不下才省略、悬停看全文
    m_pHint->setMaxLines(2);
    pLayout->addWidget(m_pHint, 1);                            // 吃掉原先弹簧那份伸缩空间
    m_pHintAction = new QToolButton(this);                     // 20261021 ZJH Q17-P1：提示区的动作按钮（「仍然写入」）
    m_pHintAction->setObjectName(QStringLiteral("hintAction"));  // 20261031 ZJH 对象名，给样式表和用例认
    m_pHintAction->hide();  // 20261031 ZJH 缺省藏起，挂了动作才露出
    pLayout->addWidget(m_pHintAction, 0, Qt::AlignVCenter);      // 20261031 ZJH 动作按钮紧跟提示区
    connect(m_pHintAction, &QToolButton::clicked, this, [this] { triggerHintAction(); });  // 20261031 ZJH 点了就执行挂着的动作

    // ---- 右侧：四个动作按钮 + 提示区 ----
    // 20260914 ZJH M1-T3（学基恩士 K3「按目的选工具」）：摆在动作组的最左——它是"往流程里放东西"，
    // 排在"跑一跑"（试跑）与"交出去"（应用）之前，顺序即用户做事的顺序
    m_pBtnAddTool = new QPushButton(tr("添加工具…"), this);
    m_pBtnAddTool->setIcon(themedIcon(QString::fromLatin1(icons::kAddBox)));   // 20261028 ZJH P3-c
    // 20261031 ZJH 悬停说明按目的选工具
    m_pBtnAddTool->setToolTip(tr("按「想做什么」选工具（有没有 / 在哪里 / 多大…），不必知道算子叫什么名"));
    connect(m_pBtnAddTool, &QPushButton::clicked, this, &EditorToolBar::addToolClicked);  // 20261031 ZJH 点了转成添加工具信号
    pLayout->addWidget(m_pBtnAddTool, 0, Qt::AlignVCenter);                // 20261031 ZJH 动作组最左

    m_pBtnTrial = new QPushButton(tr("试跑一帧"), this);                       // 20261031 ZJH 试跑一帧按钮
    m_pBtnTrial->setIcon(themedIcon(QString::fromLatin1(icons::kPlay)));   // 20261028 ZJH P3-c
    // 20260909 ZJH U1-d Task 3：按钮文字不变，但语义变了——原先是"给软触发工位发一次软触发"（连续/硬触发/
    // 通信三种模式下点了只会收到一句"不需要试跑"），现在改成"本地跑一遍当前草稿"，与工位的触发模式、甚至与
    // 产线跑没跑都无关。文字不动是为了不让熟手重新找按钮，语义差别写进 tooltip
    // 20261102 ZJH 钉图 P1（用户 11-02「一运行图像就变了」）：试跑在调机图上跑、不从盘上取下一张、不拿相机新帧——悬停照实说
    m_pBtnTrial->setToolTip(keys::tipText(tr("在调机图上把整条流程跑一遍（不换图）"), keys::trialRun()));
    // 20260925 ZJH A4：快捷键**挂在按钮上**。按钮不可见（生产态顶栏被藏）或禁用（试跑中）时 Qt 自动不触发，
    // 不必另写"现在能不能试跑"的判断——那种判断写两份（按钮一份、快捷键一份）迟早走岔
    m_pBtnTrial->setShortcut(keys::trialRun());
    connect(m_pBtnTrial, &QPushButton::clicked, this, &EditorToolBar::trialRunClicked);  // 20261031 ZJH 点了转成试跑信号
    pLayout->addWidget(m_pBtnTrial, 0, Qt::AlignVCenter);  // 20261031 ZJH 紧跟添加工具

    // 20261102 ZJH 钉图 P4a（用户 11-02「开关保持开，调机画面放个可见开关」）：「改了就跑」紧挨「试跑一帧」（像 VisionPro 运行键旁的闪电；
    // 闪电图标已给「触发器」用了，这里用刷新图标免得混）。与系统设置「改参后自动重跑」是同一个设置；按下态只由宿主 setAutoRunState 回写
    m_pBtnAutoRun = new QPushButton(tr("改了就跑"), this);                     // 20261102 ZJH 开关按钮
    m_pBtnAutoRun->setObjectName(QStringLiteral("tbAutoRun"));               // 20261102 ZJH 对象名：样式与用例按名找
    m_pBtnAutoRun->setIcon(themedIcon(QString::fromLatin1(icons::kRefresh)));   // 20261102 ZJH 刷新图标
    m_pBtnAutoRun->setCheckable(true);                                       // 20261102 ZJH 可按下：按下 = 开着
    m_pBtnAutoRun->setToolTip(tr("开着：改参数、拖框、撤销之后自动在调机图上重算，结果直接画在图上；关着：点「试跑一帧」才跑。"
                                 "与系统设置里「改参数后自动重跑这个节点」是同一个开关"));
    // 20261102 ZJH 点开关：先回到真实状态，再把想开还是想关转出去（没有权限时宿主不写、状态就不变）
    connect(m_pBtnAutoRun, &QPushButton::clicked, this, [this](bool bChecked) {
        {
            const QSignalBlocker blocker(m_pBtnAutoRun);   // 20261102 ZJH 程序化改按下态期间屏蔽信号
            m_pBtnAutoRun->setChecked(!bChecked);          // 20261102 ZJH 回到点之前的状态
        }
        emit autoRunToggled(bChecked);                     // 20261102 ZJH 转出用户想要的状态，真改由宿主回写
    });
    pLayout->addWidget(m_pBtnAutoRun, 0, Qt::AlignVCenter);   // 20261102 ZJH 紧挨试跑按钮

    // 20260927 ZJH ③ P3：「试跑真发」开关，紧挨着试跑按钮（它改的就是试跑的行为）。**不给快捷键**：
    // 这是会真写 PLC 的开关，只认鼠标点（与「应用到运行」不给快捷键同一条理由）
    m_pBtnLive = new QPushButton(tr("试跑真发"), this);
    m_pBtnLive->setIcon(themedIcon(QString::fromLatin1(icons::kSend)));   // 20261028 ZJH P3-c
    m_pBtnLive->setCheckable(true);  // 20261031 ZJH 可按下，按下态表示真发已开
    m_pBtnLive->setToolTip(liveSwitchTip());  // 20261031 ZJH 悬停说明缺省只拦截
    // 20261031 ZJH 点开关：按钮先回到真实状态，再把想打开或想关闭转出去
    connect(m_pBtnLive, &QPushButton::clicked, this, [this](bool bChecked) {
        // 按下态由控制器回写：先恢复成真实状态，再把「想要」转出去（打开可能被拒、可能起池失败）
        {
            const QSignalBlocker blocker(m_pBtnLive);  // 20261031 ZJH 程序化改按下态期间屏蔽信号
            m_pBtnLive->setChecked(m_bLiveOn);         // 20261031 ZJH 恢复成控制器回写的真实状态
        }
        emit liveToggleRequested(bChecked);            // 20261031 ZJH 转出用户想要的状态，真改由控制器回写
    });
    pLayout->addWidget(m_pBtnLive, 0, Qt::AlignVCenter);  // 20261031 ZJH 开关紧挨试跑按钮
    auto* pLiveChip = new ElidedChip(this);   // 开着时才显示
    pLiveChip->hide();                        // 20261031 ZJH 缺省藏起
    m_pLiveChip = pLiveChip;                  // 20261031 ZJH 存成基类指针
    pLayout->addWidget(m_pLiveChip, 0, Qt::AlignVCenter);  // 20261031 ZJH 芯片紧跟开关

    // 20261004 ZJH 「应用到运行」按钮删了（用户 10-04「拖到节点图后直接可以编辑，其他家都是这么做的，删除应用到运行按钮」）：
    // 画布改了就自动同步进方案，运行在「启动」/ 产线在跑时停手片刻后自己跟上（见 FlowEditController::applyTopology）

    m_pBtnSave = new QPushButton(tr("保存"), this);
    m_pBtnSave->setIcon(themedIcon(QString::fromLatin1(icons::kSave)));   // 20261028 ZJH P3-c
    m_pBtnSave->setToolTip(keys::tipText(tr("把当前方案写回它自己的文件"), keys::save()));  // 20261031 ZJH 悬停说明保存写回方案自己的文件
    // 20260925 ZJH A4 修复：Ctrl+S 原先挂在 FlowEditController 自己身上，而窗口收敛后那个控件从不显示，
    // 快捷键永远不触发。挂到这颗按钮上：调机态它在主窗口里、看得见，就生效
    m_pBtnSave->setShortcut(keys::save());
    connect(m_pBtnSave, &QPushButton::clicked, this, &EditorToolBar::saveClicked);  // 20261031 ZJH 点了转成保存信号
    pLayout->addWidget(m_pBtnSave, 0, Qt::AlignVCenter);  // 20261031 ZJH 保存按钮排在开关之后

    // 20260907 ZJH 「主题」按钮只转发 themeClicked，本类不认识 Theme::toggle()——是否真的切主题由 FlowEditController
    // 接线决定，符合 TopBar::m_pBtnTheme 同一条分层原则（TopBar.cpp 构造函数注释原文）
    m_pBtnTheme = new QPushButton(this);
    connect(m_pBtnTheme, &QPushButton::clicked, this, &EditorToolBar::themeClicked);  // 20261031 ZJH 点了转成主题信号
    pLayout->addWidget(m_pBtnTheme, 0, Qt::AlignVCenter);  // 20261031 ZJH 主题按钮在最右

    // 20260930 ZJH 提示区已挪到工位下拉与按钮之间（见上面弹簧那里），这里不再往行尾加

    m_pHintTimer = new QTimer(this);
    m_pHintTimer->setSingleShot(true);     // 20261031 ZJH 只响一次
    // 20261031 ZJH 到点清空提示区并回到普通字色
    connect(m_pHintTimer, &QTimer::timeout, this, [this] {
        m_pHint->setChipText(QString());   // 20260930 ZJH ElidedChip 清空要走 setChipText（直接 clear 不会清它记着的全文）
        m_bHintError = false;              // 20261031 ZJH 清掉错误标记
        refreshHintColor();                // 20261031 ZJH 按普通字色重刷提示区
    });

    // 20260907 ZJH 三处依赖令牌的展示——标题色、提示文字的错误红、主题按钮的 ☾/☀ 字样——都不是纯 QSS
    // 选择器能覆盖的（局部样式表/文字内容随 kind 变），必须显式订阅 Theme::changed 主动刷新，否则深浅切换
    // 那一刻这三处会停在旧配色/旧文字上（同 TopBar 构造函数末尾的既有写法）
    connect(&Theme::instance(), &Theme::changed, this, [this] {
        refreshTitleColor();  // 20261031 ZJH 标题色跟主题
        refreshHintColor();   // 20261031 ZJH 提示字色跟主题
        refreshThemeGlyph();  // 20261031 ZJH 主题按钮图标跟主题
        refreshLiveLook();   // 20260927 ZJH ③ P3：开关与芯片的红色跟主题换
    });

    // 20260907 ZJH 构造完立刻按当前令牌与缺省状态刷一遍，不等外部第一次调用——否则窗口一显示出来，标题是
    // 没上色的默认字、主题按钮是空文字（同 TopBar 构造函数末尾的既有写法）
    refreshTitleColor();
    refreshHintColor();  // 20261031 ZJH 提示字色按当前主题刷一遍
    refreshThemeGlyph();  // 20261031 ZJH 主题按钮按当前主题刷一遍
}

// 20261031 ZJH 构造时填工位下拉：单工位禁用，填完补发一次首项的换工位信号
void EditorToolBar::setStations(const QStringList& lstStations) {
    const QSignalBlocker blocker(m_pStations);   // 程序化重建，不当"用户选择"处理
    m_pStations->clear();                        // 20261031 ZJH 清空旧项
    m_pStations->addItems(lstStations);          // 20261031 ZJH 填入新工位表
    // 20260907 ZJH 简报：单工位时下拉禁用。修复轮 1（I3）起与外部意愿取与——外部（ROI 编辑期）说不许点，
    // 这里重建工位表时也不能把它又打开；反过来单工位方案里外部说可以点，也仍然该禁用
    m_pStations->setEnabled(m_bStationUserEnabled && lstStations.size() > 1);
    if (!lstStations.isEmpty()) m_pStations->setCurrentIndex(0);   // 20261007 ZJH 先定位首项（宽度与悬停提示按它摆）
    fitStationWidth();                                  // 20261007 ZJH P2-5a 复审 Minor 11：按最长的名字定宽
    if (lstStations.isEmpty()) return;                  // 没有工位可选：不发 stationChanged，同 RailBar::setStations 的既有约定
    emit stationChanged(lstStations.first());           // 显式补发：blocker 挡住了 setCurrentIndex 触发的那一次
}

// 20261031 ZJH 按最长的工位名给下拉定宽，有上限，并给每项挂上全名悬停提示
void EditorToolBar::fitStationWidth() {
    const QFontMetrics fm = m_pStations->fontMetrics();                          // 20261007 ZJH 下拉的字体
    int nText = kStationTextMinPx;                                               // 20261007 ZJH 文字区宽度（从下限起）
    for (int i = 0; i < m_pStations->count(); ++i) {                             // 20261007 ZJH 逐项：量宽、挂悬停提示
        const QString strName = m_pStations->itemText(i);                        // 20261007 ZJH 工位名
        nText = std::max(nText, fm.horizontalAdvance(strName));                  // 20261007 ZJH 最长的
        m_pStations->setItemData(i, strName, Qt::ToolTipRole);                   // 20261007 ZJH 列表里悬停看全名
    }
    const int nLongest = nText;                                                  // 20261007 ZJH 最长名字的真实宽度（展开的列表用）
    nText = std::min(nText, kStationTextMaxPx);                                  // 20261007 ZJH 上限（再长省略）
    // 20261007 ZJH 文字区 → 整个下拉的宽度（加上边框、箭头，按当前样式算，主题 / DPI 变了也对）
    QStyleOptionComboBox opt;                                                    // 20261007 ZJH 样式选项
    opt.initFrom(m_pStations);                                                   // 20261007 ZJH 按下拉现状
    const QSize szBox = m_pStations->style()->sizeFromContents(QStyle::CT_ComboBox, &opt, QSize(nText, fm.height()), m_pStations);   // 20261007 ZJH 整体尺寸
    m_pStations->setFixedWidth(szBox.width());                                   // 20261007 ZJH 定宽（最小 = 最大，布局不再按缺省策略撑或缩）
    // 20261007 ZJH 展开的列表可以比框宽一些、尽量摆下全名（再长也只多出一个上限的宽度，剩下的省略）
    m_pStations->view()->setMinimumWidth(std::min(nLongest + fm.horizontalAdvance(QStringLiteral("MM")), szBox.width() + kStationTextMaxPx));
    m_pStations->setToolTip(m_pStations->currentText());                         // 20261007 ZJH 当前项的全名（程序化重填时信号挡住了，这里补）
}

// 20261031 ZJH 下拉当前选中的工位名
QString EditorToolBar::currentStation() const {
    return m_pStations->currentText();  // 20261031 ZJH 返回当前项文字，就是工位名
}

// 20261031 ZJH 方案换过后重填工位表并定位到 strSelect，不发换工位信号
void EditorToolBar::replaceStations(const QStringList& lstStations, const QString& strSelect) {
    const QSignalBlocker blocker(m_pStations);                                   // 20261007 ZJH 程序化重建，不当"用户选择"
    m_pStations->clear();                                                                           // 20261007 ZJH 清空
    m_pStations->addItems(lstStations);                                                             // 20261007 ZJH 新表
    // 20261007 ZJH 可用性同 setStations：外部意愿与「工位数 > 1」取与
    m_pStations->setEnabled(m_bStationUserEnabled && lstStations.size() > 1);                       // 20261007 ZJH 可用性同 setStations
    const int nIdx = m_pStations->findText(strSelect);                           // 20261007 ZJH 要选的那个
    if (nIdx >= 0) m_pStations->setCurrentIndex(nIdx);                           // 20261007 ZJH 有就选它（没有：留在首项，宿主会重载）
    fitStationWidth();                                                           // 20261007 ZJH P2-5a 复审 Minor 11：导入 / 换型出了长名，宽度跟上
}

// 20261031 ZJH 下拉此刻列着的工位，按顺序
QStringList EditorToolBar::stations() const {
    QStringList lst;                                                             // 20261007 ZJH 输出
    for (int i = 0; i < m_pStations->count(); ++i) lst << m_pStations->itemText(i);   // 20261007 ZJH 逐项
    return lst;                                                                  // 20261007 ZJH 交回
}

// 20261031 ZJH 程序化把下拉定位到某个工位，不发换工位信号，表里没有就不动
void EditorToolBar::setCurrentStation(const QString& strStation) {
    const int nIdx = m_pStations->findText(strStation);  // 20261031 ZJH 要选的工位在下拉里的位置
    if (nIdx < 0) return;   // 表里没有这个工位（从机工位 / 名字打错）：什么都不改
    // 20260907 ZJH blocker 挡住 setCurrentIndex 触发的 currentTextChanged（同 setStations 的既有理由）：
    // 这条调用链是"外部已经决定看哪个工位，只是把下拉掰过去"，不是一次用户选择
    const QSignalBlocker blocker(m_pStations);
    m_pStations->setCurrentIndex(nIdx);                    // 20261031 ZJH 定位到这个工位
    m_pStations->setToolTip(m_pStations->currentText());   // 20261007 ZJH P2-5a 复审 Minor 11：信号挡住了，悬停提示在这里跟上
}

// 20261031 ZJH 记下外部是否允许换工位，再与工位数大于 1 取与
void EditorToolBar::setStationEnabled(bool bEnabled) {
    // 20260907 ZJH 记住外部意愿再取与（理由见头文件声明处）：调用方不必知道"单工位本来就禁用"这条规则，
    // 也就不必像修复前那样自己先读一次 isEnabled() 存起来、收尾时再还原——那份"记忆"放在调用方手里，
    // 一旦中途 setStations 改了工位数就会拿着过期值去还原
    m_bStationUserEnabled = bEnabled;
    m_pStations->setEnabled(m_bStationUserEnabled && m_pStations->count() > 1);  // 20261031 ZJH 两条规则取与才是真实可用性
}

// 20261031 ZJH 填方案名 chip，名字为空时写未命名
void EditorToolBar::setSolutionName(const QString& strName) {
    // 20260907 ZJH 空名字不留空 chip：方案 JSON 的 name 可以缺省，chip 上只印一个「方案」比印一个空框好读
    m_pSolutionChip->setChipText(tr("方案 %1").arg(strName.isEmpty() ? tr("未命名") : strName));   // 20261011 ZJH Q2c 评审 F19：走 setChipText（记全文、窄了省略）
}

// 20261004 ZJH setApplyPending（「应用到运行」的高亮）随按钮一起删了

// 20261031 ZJH 试跑真发开关是否可用，不可用时悬停说原因
void EditorToolBar::setLiveSwitchAvailable(bool bAvailable, const QString& strWhyNot) {
    m_pBtnLive->setEnabled(bAvailable);  // 20261031 ZJH 按可用与否置灰
    m_pBtnLive->setToolTip(bAvailable ? liveSwitchTip() : strWhyNot);   // 置灰时说为什么，可用时说它做什么
}

// 20261031 ZJH 控制器回写真发状态：按钮按下态、试跑按钮字样与芯片跟着变
void EditorToolBar::setLiveState(bool bOn, const QString& strStatus) {
    m_bLiveOn = bOn;   // 真实状态：按钮被点后恢复成它
    {
        const QSignalBlocker blocker(m_pBtnLive);   // 程序化改按下态，不当成用户点击
        m_pBtnLive->setChecked(bOn);                // 20261031 ZJH 按真实状态改按下态
    }
    // 试跑按钮字样跟着说清楚：开着时点下去是真发（快捷键不变，字样是唯一的提醒）
    m_pBtnTrial->setText(bOn ? tr("试跑一帧（真发）") : tr("试跑一帧"));
    emitTrialState();   // 20261103 ZJH S1b：「运行」步骤页那颗的字跟着
    auto* pChip = static_cast<ElidedChip*>(m_pLiveChip);   // 构造时就是 ElidedChip
    pChip->setChipText(bOn ? tr("真发已开 · %1").arg(strStatus) : QString());  // 20261031 ZJH 开着时芯片写状态，关着时清空
    pChip->setToolTip(pChip->chipText());   // 被省略时悬停看全文
    m_pLiveChip->setVisible(bOn);           // 20261031 ZJH 只有开着时露出芯片
    refreshLiveLook();                      // 20261031 ZJH 开关与芯片按状态重新上色
}

// 20261031 ZJH 按真发状态给开关与芯片上色，颜色取主题令牌
void EditorToolBar::refreshLiveLook() {
    const ThemeTokens& t = Theme::instance().tokens();  // 20261031 ZJH 当前主题颜色
    // 开着：开关字与芯片都用「不合格」红——这是在提醒「现在点试跑会真的写 PLC」，不是装饰色
    m_pBtnLive->setStyleSheet(m_bLiveOn ? QStringLiteral("color: %1; font-weight: bold;").arg(t.colorNgText.name()) : QString());
    m_pLiveChip->setStyleSheet(QStringLiteral("color: %1; border: 1px solid %1; border-radius: %2px; padding: 1px 6px;").arg(t.colorNgText.name()).arg(t.nRadiusSm));   // 20261028 ZJH P3-i（审核 V10）：圆角取刻度令牌「小」档（原 3px）
}

// 20261031 ZJH 只改试跑按钮的可用性，忙时禁用
void EditorToolBar::setTrialRunEnabled(bool bEnabled) {
    // 20260909 ZJH U1-d Task 3：只改可用性，不碰文字与 primary 属性——忙态期间按钮该是"灰着的试跑一帧"，
    // 不是"变成别的字的按钮"；忙不忙这件事由提示区那句「试跑中…」去说，两处各司其职
    m_pBtnTrial->setEnabled(bEnabled);
    emitTrialState();   // 20261103 ZJH S1b：「运行」步骤页那颗跟着灰 / 亮
}

// 20261103 ZJH S1b：「运行」步骤页的「试跑一帧」——与点这颗同一条路（灰着 / 藏着时 QAbstractButton::click 照样会发，所以先守可点）
void EditorToolBar::requestTrialRun() {
    if (!m_pBtnTrial->isEnabled() || m_pBtnTrial->isHidden()) return;   // 20261103 ZJH 试跑中 / 不试跑的工作区（装配节点）：不做（同按钮灰着、藏着点不到）
    m_pBtnTrial->click();                    // 20261103 ZJH 与鼠标点这颗同一条路（发 trialRunClicked）
}

// 20261103 ZJH 「试跑一帧」此刻可不可点
bool EditorToolBar::trialRunEnabled() const { return m_pBtnTrial->isEnabled(); }

// 20261103 ZJH 「试跑一帧」此刻的字
QString EditorToolBar::trialRunText() const { return m_pBtnTrial->text(); }

// 20261103 ZJH 「试跑一帧」的可点 / 字变了：发出去（步骤页那颗跟着）
void EditorToolBar::emitTrialState() {
    emit trialStateChanged(m_pBtnTrial->isEnabled(), m_pBtnTrial->text());   // 20261103 ZJH 带此刻的样子
}

// 20261103 ZJH S1b：行首挂宿主的部件（步骤条），插在最前（标题之前；嵌入主窗口时标题藏着）
void EditorToolBar::addLeadingWidget(QWidget* pWidget) {
    auto* pLayout = qobject_cast<QHBoxLayout*>(layout());   // 20261103 ZJH 构造时那条横排
    if (!pWidget || !pLayout) return;                        // 20261103 ZJH 部件为空或没有布局时不做
    pLayout->insertWidget(0, pWidget, 0, Qt::AlignVCenter);  // 20261103 ZJH 行首、竖直居中（换父到本条）
}

// 20261103 ZJH S1b：检测模式——藏方案标签、工位下拉、新建装配、精度体检、添加工具；退出时各按自己的规则回来
void EditorToolBar::setInspectionMode(bool bOn) {
    m_bInspectionMode = bOn;                                      // 20261103 ZJH 记下
    m_pSolutionChip->setVisible(!bOn);                            // 20261103 ZJH 方案标签（顶栏已有方案下拉）
    m_pStations->setVisible(!bOn);                                // 20261103 ZJH 工位下拉（左栏工位列表已有）
    m_pBtnNewAsm->setVisible(!bOn && m_bNewAsmWanted);            // 20261103 ZJH 新建装配工位（并进工位列表菜单）；回来照宿主最近一次的意愿
    m_pBtnPrecision->setVisible(!bOn && m_bPrecisionWanted);      // 20261103 ZJH 精度体检（进「运行」步骤页）；同上
    m_pBtnAddTool->setVisible(!bOn);                              // 20261103 ZJH 添加工具…（挪到工具库标题条）
}

// 20261031 ZJH 两参版提示：交给三参版，按非 sticky 处理
void EditorToolBar::setHint(const QString& strText, bool bError) {
    setHint(strText, bError, false);   // 20260909 ZJH 终审修复波（I3）：默认非 sticky，行为与修复前逐字一致
}

// 20261031 ZJH 提示区此刻的全文，没有提示时为空
QString EditorToolBar::hintText() const {
    return m_pHint ? m_pHint->chipText() : QString();   // 20261010 ZJH 全文（chip 记着没省略的原文）
}

// 20261101 ZJH P1-4：提示区那个标签（用例读它实际显示的字与尺寸）
const QLabel* EditorToolBar::hintLabel() const {
    return m_pHint;   // 20261101 ZJH ElidedChip 就是 QLabel
}

// 20261031 ZJH 写提示区：摘掉旧动作按钮，记下错误与 sticky，非 sticky 时 5 秒后自清
void EditorToolBar::setHint(const QString& strText, bool bError, bool bSticky) {
    m_fnHintAction = nullptr;          // 20261021 ZJH Q17-P1：新的提示摘掉上一句的动作按钮
    if (m_pHintAction) m_pHintAction->hide();  // 20261031 ZJH 藏起动作按钮
    m_bHintError = bError;     // 20261031 ZJH 记下是否按错误色显示
    m_bHintSticky = bSticky;   // 20260926 ZJH R16：任何一次 setHint 都会换掉上一条，sticky 与否以最后这次为准
    m_pHint->setChipText(strText);   // 20260930 ZJH 走 ElidedChip：放不下就省略，全文进悬停提示
    refreshHintColor();              // 20261031 ZJH 按新状态刷字色
    // 20260909 ZJH 终审修复波（I3）：无论 sticky 与否都先停掉计时器——sticky 时它不该再跑（哪怕上一条非
    // sticky 提示留下的计时器还没到期，也不能让它在这条提示挂了几十秒之后忽然把它清掉）；非 sticky 时紧接着
    // 又会重新 start，效果与直接 start（Qt 对运行中的单次定时器再 start 会自动重启）一致，写出来只是让两条
    // 分支的意图各自独立、不用去记"start 对运行中定时器意味着什么"这条隐含规则
    m_pHintTimer->stop();
    if (bSticky) return;  // 20261031 ZJH sticky 提示一直挂着，不起计时
    // 20260907 ZJH 每次调用重置计时：连续两条提示之间不足 5 秒时，清空时间点相应往后推，符合"最近一条提示
    // 5 秒后消失"的直觉，不会出现"第一条提示还没到 5 秒、第二条提示却先被第一条的计时器清掉"的错乱
    m_pHintTimer->start(kHintTimeoutMs);
}

// 20261031 ZJH 提示区右边挂一个动作按钮，挂着时提示不自清
void EditorToolBar::setHintAction(const QString& strText, std::function<void()> fn) {
    m_fnHintAction = std::move(fn);  // 20261031 ZJH 存下动作
    m_pHintAction->setText(strText);  // 20261031 ZJH 按钮上的字
    m_pHintAction->setVisible(static_cast<bool>(m_fnHintAction));  // 20261031 ZJH 有动作才露出按钮
    m_pHintTimer->stop();   // 20261021 ZJH 挂着按钮的提示不自清（人要读完再决定点不点）
}

// 20261031 ZJH 在主题按钮左边挂宿主给的部件，换父到本条
void EditorToolBar::addTrailingWidget(QWidget* pWidget) {
    auto* pLayout = qobject_cast<QHBoxLayout*>(layout());   // 20261021 ZJH 构造时那条横排
    if (!pWidget || !pLayout) return;                        // 20261031 ZJH 部件为空或没有布局时不做
    const int nAt = pLayout->indexOf(m_pBtnTheme);           // 20261021 ZJH 主题按钮之前（嵌进主窗口时主题按钮藏着：等于行尾）
    pLayout->insertWidget(nAt < 0 ? pLayout->count() : nAt, pWidget, 0, Qt::AlignVCenter);  // 20261031 ZJH 插在主题按钮之前，找不到就放行尾
}

// 20261031 ZJH 此刻挂着的动作按钮文字，没有动作时为空
QString EditorToolBar::hintActionText() const {
    return m_fnHintAction ? m_pHintAction->text() : QString();  // 20261031 ZJH 有动作才返回按钮字
}

// 20261031 ZJH 显示或藏起试跑一帧与试跑真发两颗按钮
void EditorToolBar::setTrialButtonsVisible(bool bVisible) {
    m_pBtnTrial->setVisible(bVisible);   // 20261021 ZJH 试跑一帧（藏着时快捷键也不触发）
    m_pBtnLive->setVisible(bVisible);    // 20261021 ZJH 试跑真发开关
    m_pBtnAutoRun->setVisible(bVisible); // 20261102 ZJH 钉图 P4a：「改了就跑」跟着（装配节点不试跑）
}

// 20261031 ZJH 两颗试跑按钮是否都露着，给用例看
bool EditorToolBar::trialButtonsShown() const { return !m_pBtnTrial->isHidden() && !m_pBtnLive->isHidden(); }

// 20261102 ZJH 钉图 P4a：宿主回写「改了就跑」的真实状态（不发信号）
void EditorToolBar::setAutoRunState(bool bOn) {
    const QSignalBlocker blocker(m_pBtnAutoRun);   // 20261102 ZJH 程序化改按下态，不当成用户点击
    m_pBtnAutoRun->setChecked(bOn);                // 20261102 ZJH 按真实状态摆
}

// 20261102 ZJH 钉图 P4a：「改了就跑」此刻按下没有（用例读）
bool EditorToolBar::autoRunChecked() const { return m_pBtnAutoRun->isChecked(); }

// 20261031 ZJH 只摘动作按钮，提示字留着
void EditorToolBar::clearHintAction() {
    m_fnHintAction = nullptr;   // 20261021 ZJH 摘掉闭包（它捕获的是旧工位 / 旧方案的东西）
    m_pHintAction->hide();      // 20261031 ZJH 藏起动作按钮
}

// 20261031 ZJH 执行挂着的动作：先摘按钮再调，没有动作返回假
bool EditorToolBar::triggerHintAction() {
    if (!m_fnHintAction) return false;                      // 20261031 ZJH 没有动作可执行
    std::function<void()> fn = std::move(m_fnHintAction);   // 20261021 ZJH 先摘再调：fn 里多半会 setHint
    m_fnHintAction = nullptr;  // 20261031 ZJH 闭包已移走，清空成员
    m_pHintAction->hide();     // 20261031 ZJH 藏起动作按钮
    fn();                      // 20261031 ZJH 执行动作
    return true;               // 20261031 ZJH 已执行
}

// 20261031 ZJH 标题色取主题强调色
void EditorToolBar::refreshTitleColor() {
    const ThemeTokens& t = Theme::instance().tokens();  // 20261031 ZJH 当前主题颜色
    m_pTitle->setStyleSheet(QStringLiteral("color: %1;").arg(t.colorAccent.name()));  // 20261031 ZJH 局部样式表只设字色
}

// 20261031 ZJH 提示字色：错误时用 NG 文字色，否则回到默认字色
void EditorToolBar::refreshHintColor() {
    const ThemeTokens& t = Theme::instance().tokens();  // 20261031 ZJH 当前主题颜色
    // 20260907 ZJH 清空本地样式表回退到 QWidget 基底默认字色；bError 时叠一层 colorNg（同 TopBar::refreshCameraChip 的既有写法）
    m_pHint->setStyleSheet(m_bHintError ? QStringLiteral("color: %1;").arg(t.colorNgText.name()) : QString());
}

// 20261031 ZJH 主题按钮换成当前主题对应的图标，名字放进悬停提示
void EditorToolBar::refreshThemeGlyph() {
    // 20260907 ZJH 图形隐喻同 TopBar::refreshThemeGlyph：月亮=当前深色、太阳=当前浅色，随 Theme::changed 保持同步
    const ThemeTokens& t = Theme::instance().tokens();
    // 20261028 ZJH P3-c：☾ / ☀ 字形换成月亮 / 太阳图标（只留图标，名字在提示里；同顶栏）
    m_pBtnTheme->setText(QString());
    m_pBtnTheme->setIcon(themedIcon(QString::fromLatin1(t.kind == ThemeKind::Dark ? icons::kThemeDark : icons::kThemeLight)));   // 20261028 ZJH 图标随当前主题换：深色 = 月亮、浅色 = 太阳
    m_pBtnTheme->setToolTip(tr("切换深色 / 浅色主题"));   // 20261028 ZJH 名字进提示
    m_pBtnTheme->setAccessibleName(tr("切换深色 / 浅色主题"));   // 20261028 ZJH 名字进无障碍名（读屏、用例按它找）
    m_pBtnTheme->setProperty("ghost", true);             // 20261028 ZJH 透明按钮（悬停才显形，同顶栏）
}

// 20260922 ZJH 见头文件。只动可见性，不动布局对象——setVisible(false) 之后 QHBoxLayout
// 会把它让出的宽度分给别人，不会留一个空洞
void EditorToolBar::setEmbedded(bool bEmbedded) {
    if (m_pTitle)    m_pTitle->setVisible(!bEmbedded);  // 20261031 ZJH 嵌入时藏起品牌字
    if (m_pBtnTheme) m_pBtnTheme->setVisible(!bEmbedded);  // 20261031 ZJH 嵌入时藏起主题按钮
}

// 20261031 ZJH 新建装配工位入口：露不露、有进行中的向导时改字
void EditorToolBar::setNewAssemblyEntry(bool bVisible, const QString& strResume) {
    if (!m_pBtnNewAsm) return;  // 20261031 ZJH 入口按钮还没建就不做
    // 20261011 ZJH 有进行中的向导：点了接着做。20261011 ZJH Q2e 评审 B-I1：工位名可长到 40 字，按钮不省略会抬高工具条最小宽、
    // 把窗口撑出屏幕（无边框全屏的老坑）——名字中间省略到约 10 个字宽，全名放悬停里
    const QString strShown = QFontMetrics(m_pBtnNewAsm->font()).elidedText(strResume, Qt::ElideMiddle, 160);   // 20261011 ZJH 按钮上显示的名字
    m_pBtnNewAsm->setText(strResume.isEmpty() ? tr("新建装配工位") : tr("装配向导：%1").arg(strShown));   // 20261028 ZJH P3-c：「＋」由图标表示
    // 20261031 ZJH 悬停说明：没有向导时说五步（20261102 ZJH 第 1 刀 P1d：原写四步），有向导时说接着做哪一个
    m_pBtnNewAsm->setToolTip(strResume.isEmpty() ? tr("新建装配工位：开「加工位」框（类型选好对位，主干、位置工位、标定点一起生成）；建好在左栏选中它，按六步调：拍照位置 › 标定 › 产品 Mark › 闭环试对 › PLC 指令 › 运行")
                                                 : tr("接着做装配工位「%1」的向导").arg(strResume));
    m_bNewAsmWanted = bVisible;                               // 20261103 ZJH S1b：记下宿主的意愿（退出检测模式时照它回来）
    m_pBtnNewAsm->setVisible(bVisible && !m_bInspectionMode);  // 20261031 ZJH 按权限与向导露出或藏起（20261103 ZJH S1b：检测模式下藏着，入口在工位列表菜单里）
}

// 20261031 ZJH 精度体检入口露不露
void EditorToolBar::setPrecisionEntry(bool bVisible) {
    m_bPrecisionWanted = bVisible;   // 20261103 ZJH S1b：记下宿主的意愿（退出检测模式时照它回来）
    if (m_pBtnPrecision) m_pBtnPrecision->setVisible(bVisible && !m_bInspectionMode);   // 20261012 ZJH Q6-T7：只动显隐（20261103 ZJH S1b：检测模式下藏着，入口在「运行」步骤页）
}

}
