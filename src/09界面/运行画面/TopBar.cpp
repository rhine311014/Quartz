#include "TopBar.h"
#include "UiMetrics.h"   // 20261028 ZJH P3-i（审核 V10）：边距 / 间隔取刻度令牌
#include <QStyle>               // 20261102 ZJH P4-5 补：按样式算按钮宽（sizeFromContents）
#include <QStyleOptionButton>   // 20261102 ZJH P4-5 补：同上
#include "Theme.h"
#include <QAbstractButton>   // 20260907 ZJH U1-c Task 2：QButtonGroup::buttonClicked(QAbstractButton*) 的槽形参类型
#include <QButtonGroup>       // 20260907 ZJH U1-c Task 2：「实时/单帧」互斥两段开关
#include <QHBoxLayout>
#include "ElidedChip.h"   // 20260920 ZJH 顶栏中间那几条动态文案要能让路，否则把「退出」挤出界面
#include "IconNames.h"   // 20261028 ZJH P3-c 视觉体系：顶栏按钮的图标名
#include "Icons.h"       // 20261028 ZJH P3-c：themedIcon（跟主题取色、按缩放比画）
#include <QFrame>        // 20261028 ZJH P3-c：组与组之间的竖分隔线

#include <QLabel>
#include <QPushButton>
#include <QComboBox>   // 20260914 ZJH M1-T2：换型下拉
#include <QAbstractItemView>   // 20260925 ZJH A1：判下拉是否展开（view()->isVisible）
#include <QEvent>              // 20260925 ZJH A1：eventFilter 吞滚轮
#include <QSignalBlocker>   // 20260907 ZJH 评审修复轮 1 I3：setViewMode() 程序化改按钮态时挡住 toggled 信号用
#include "ButtonTone.h"   // 20260925 ZJH B4：按钮语气（预览琥珀 / 单帧主色）
#include <QStyle>             // 20260907 ZJH U1-c Task 2：refreshViewModeStyle() 里 style()->unpolish/polish 触发 QSS [primary] 选择器重新匹配
#include <QTimer>             // 20260913 ZJH H2 P2：showSpcHint() 的 8 秒自动消失用成员定时器 m_pTimerSpcHint（非 QTimer::singleShot，见下方构造处注释）
#include <QResizeEvent>       // 20261029 ZJH P3 终审修 F1：宽度变了重选收字级别

namespace quartz::ui {

namespace {

// 20261028 ZJH P3-c（设计 §3，原型 A）：顶栏分三组，组与组之间一条 1 px 竖线（对象名 tbSep，样式表给色）
QFrame* makeTopBarSeparator(QWidget* pParent) {
    auto* pSep = new QFrame(pParent);                  // 20261028 ZJH 1 px 竖线（用 QFrame：样式表能给它边框色）
    pSep->setObjectName(QStringLiteral("tbSep"));      // 20261028 ZJH 样式表 QFrame#tbSep 给边框色
    pSep->setFrameShape(QFrame::NoFrame);              // 20261028 ZJH 不要 QFrame 自己的线（深浅两套画法不一）
    pSep->setFixedSize(1, 22);                         // 20261028 ZJH 1 px 宽、比按钮略矮
    return pSep;   // 20261028 ZJH 交回分隔线（调用方摆进顶栏横排）
}

// 20261028 ZJH 只留图标的按钮（注销 / 系统设置 / 主题 / 退出 / 撤销 / 重做 / 配方管理）：透明底、悬停才显形；
// 名字进悬停提示与无障碍名（读屏、界面用例都按它找）
void makeIconOnly(QPushButton* pBtn, const char* szIcon, const QString& strName, IconTone tone = IconTone::Text) {
    pBtn->setText(QString());                                    // 20261028 ZJH 不写字
    pBtn->setIcon(themedIcon(QString::fromLatin1(szIcon), tone));  // 20261028 ZJH 跟主题取色
    pBtn->setIconSize(QSize(16, 16));                            // 20261028 ZJH 图标 16 px
    pBtn->setAccessibleName(strName);                            // 20261028 ZJH 无障碍名 = 名字
    if (pBtn->toolTip().isEmpty()) pBtn->setToolTip(strName);    // 20261028 ZJH 已有更长的说明就留着
    pBtn->setProperty("ghost", true);                            // 20261028 ZJH 样式表 [ghost="true"]：透明底
}

constexpr int kMaxCompact = 3;        // 20261029 ZJH P3 终审修 F1：收字最多两级（见头文件 compactLevel）；20261102 ZJH P4-5 补：加第 3 级「挤紧」
constexpr int kSqueezeLevel = 3;      // 20261102 ZJH P4-5 补：第 3 级——间隔收紧、「新建方案」并进方案下拉、版本只写号、藏产品名
constexpr int kChipComfortPx = 160;   // 20261029 ZJH 会让路的条先省略到这么宽（逻辑像素），再收按钮上的字

// 20261028 ZJH 图标加字的按钮
void setTextIcon(QPushButton* pBtn, const char* szIcon, IconTone tone = IconTone::Text) {
    pBtn->setIcon(themedIcon(QString::fromLatin1(szIcon), tone));   // 20261028 ZJH 跟主题取色的图标
    pBtn->setIconSize(QSize(16, 16));                            // 20261028 ZJH 图标 16 px
}

}  // 20261028 ZJH namespace

// 20261031 ZJH 构造：从左到右依次是产品名、版本、方案、换型、工位、模式两段、撤销重做、产线控制、弹簧、报警、页面入口、用户与系统按钮
TopBar::TopBar(QWidget* pParent) : QWidget(pParent) {
    auto* pLayout = new QHBoxLayout(this);  // 20261031 ZJH 顶栏横排
    pLayout->setContentsMargins(hvMargins(uiTokens().nSpace3, 0));   // 20260907 ZJH 简报硬指标：左右边距 12；上下边距 0——本控件固定高 44（Task 4），交给外层撑满，这里不用再留竖直边距（20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(12, 0, 12, 0)）
    pLayout->setSpacing(uiTokens().nSpace2);                       // 20260907 ZJH 简报硬指标：间距 8（20261028 ZJH P3-i：取刻度令牌，原 setSpacing(8)）
    m_nSpacingWide = pLayout->spacing();                           // 20261102 ZJH P4-5 补：记下平时的间隔（挤紧后放宽时还原）

    // ---- 左侧：产品名 + 方案名 + 工位/触发，贴左排列 ----
    m_pTitle = new QLabel(QStringLiteral("Quartz"), this);
    m_pTitle->setObjectName(QStringLiteral("title"));   // 20260907 ZJH QSS 的 QLabel#title 段给字号（nTitleFontPt）与加粗，颜色本类再叠一层 colorAccent（见 refreshTitleColor）
    pLayout->addWidget(m_pTitle, 0, Qt::AlignVCenter);  // 20261031 ZJH 产品名贴左、竖直居中
    // 20260915 ZJH M8-T4（U-08）：版本 chip 紧贴产品名。扁平按钮而不是标签——点它开关于框，报障时截一张图就说清版本
    m_pBtnVersion = new QPushButton(this);
    m_pBtnVersion->setFlat(true);                       // 20261031 ZJH 扁平样式，看着像一段可点的字
    m_pBtnVersion->setCursor(Qt::PointingHandCursor);   // 20261031 ZJH 指上去显示手形
    m_pBtnVersion->setToolTip(tr("关于 Quartz：版本、构建、Qt / HALCON、许可"));  // 20261031 ZJH 悬停说明点它看什么
    connect(m_pBtnVersion, &QPushButton::clicked, this, &TopBar::aboutClicked);  // 20261031 ZJH 点了报「关于」，对话框由外层开
    pLayout->addWidget(m_pBtnVersion, 0, Qt::AlignVCenter);                      // 20261031 ZJH 版本 chip 紧贴产品名

    m_pSolutionChip = new ElidedChip(this);                   // 20261031 ZJH 方案名 chip（只读，会让路）
    m_pSolutionChip->setObjectName(QStringLiteral("chip"));   // 20260907 ZJH 纯 QSS 着色，不需要本类再手动上色，主题切换时 qApp 的样式表整体重发即可自动跟着换
    // 20260907 ZJH T3 评审 minor ⑥：三处 chip（本行 + 下面工位 chip + 下方相机 chip）强制 PlainText——文字来自
    // 方案名/工位名/相机名/告警文案，这些字符串源头是配方 JSON 或设备返回的原始文本（不是完全可控），万一恰好
    // 含 '<'/'>' 字符，QLabel 默认 Qt::AutoText 的启发式可能把它当成没写全的 HTML 标签而截断/错渲染——
    // 同 PropertyPanel::m_pTitle 已经踩过并修过的同一类坑（PropertyPanel.cpp 构造函数那处的既有注释）
    m_pSolutionChip->setTextFormat(Qt::PlainText);
    pLayout->addWidget(m_pSolutionChip, 0, Qt::AlignVCenter);  // 20261031 ZJH 方案名 chip 摆进顶栏
    // 20261011 ZJH Q2c-T11：方案受口令保护时，方案名后面挂一枚「已保护」（会让路的 chip，不撑宽顶栏）；缺省藏着
    m_pProtectChip = new ElidedChip(this);
    m_pProtectChip->setObjectName(QStringLiteral("chip"));     // 20261031 ZJH 对象名：样式表的胶囊外观
    m_pProtectChip->setTextFormat(Qt::PlainText);              // 20261031 ZJH 按纯文本显示
    m_pProtectChip->setVisible(false);  // 20261031 ZJH 缺省藏着，方案受保护时才露
    pLayout->addWidget(m_pProtectChip, 0, Qt::AlignVCenter);   // 20261031 ZJH 摆在方案名后面

    // 20260914 ZJH M1-T2（D4）：换型下拉。**两态都在**——换型是生产时的动作（PLC 换型号、人工换批），
    // 不是调机才做的事；把它藏进调机态等于逼着操作员为了换个型号先进一次工程师界面。
    // 它与旁边那个只读的方案名 chip 并存而不是取代它：chip 上挂着插件加载明细的 tooltip，
    // 而且方案库为空时（recipes 目录还没建）下拉是空的，chip 仍要说得出当前跑的是什么
    // 20261024 ZJH P2-a4「方案 ▾」（原型 v13 顶栏）：方案库里的方案 + 末尾「＋ 新建方案…」。选别的方案 = 换到它的第一份配方（RunWindow 确认后换）。
    // 同配方下拉的两道闸：不收键盘、吞掉未展开时的滚轮（换方案同样停线）
    m_pSolutionCombo = new QComboBox(this);
    m_pSolutionCombo->setToolTip(tr("方案 = 工位 + 工具流程 + 相机 + 标定 + PLC：一个项目一份，调好就不动；另起一个项目才新建"));  // 20261031 ZJH 悬停说明方案是什么、什么时候新建
    m_pSolutionCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);   // 20261024 ZJH 同配方下拉：按最少字数定宽、硬上限，不撑宽顶栏
    m_pSolutionCombo->setMinimumContentsLength(8);         // 20261031 ZJH 最少按 8 个字定宽
    m_pSolutionCombo->setMaximumWidth(200);                // 20261031 ZJH 硬上限 200 px
    m_pSolutionCombo->setPlaceholderText(tr("（没打开方案）"));   // 20261024 ZJH 没打开方案时不选任何一项（占位字承重：加项不自动选第 0 项）
    m_pSolutionCombo->setVisible(false);                          // 20261024 ZJH 方案库空不摆（setSolutions 给了才显示）
    m_pSolutionCombo->setFocusPolicy(Qt::NoFocus);                // 20261031 ZJH 不收键盘（方向键 / 首字母换方案会停线）
    m_pSolutionCombo->installEventFilter(this);                   // 20261031 ZJH 装事件过滤：吞掉未展开时的滚轮
    connect(m_pSolutionCombo, &QComboBox::activated, this, [this](int nIndex) {   // 20261024 ZJH 只由用户选择触发
        refillSolutionCombo();   // 20261024 ZJH 先拨回开着的那个（换不换由 RunWindow 定，换成了会重灌）
        if (nIndex == m_lstSolutionLabels.size()) {               // 20261031 ZJH 选的是末尾那一项
            emit newSolutionClicked();   // 20261024 ZJH 末尾「＋ 新建方案…」
            return;                      // 20261031 ZJH 新建不算换方案
        }
        if (nIndex >= 0 && nIndex < m_lstSolutionLabels.size() && nIndex != m_nSolutionCur) emit solutionIndexSelected(nIndex);   // 20261024 ZJH 选了别的方案
    });
    pLayout->addWidget(m_pSolutionCombo, 0, Qt::AlignVCenter);             // 20261031 ZJH 方案下拉摆进顶栏

    m_pRecipeCombo = new QComboBox(this);  // 20261031 ZJH 配方下拉（换型）
    m_pRecipeCombo->setToolTip(tr("换型：选一份配方切过去（配方 = 一个尺寸一份参数、模板、测量框）"));   // 20261024 ZJH P2-a4 评审：有了「方案 ▾」，这里说配方
    // 20260914 ZJH 截图复核改的：缺省的 AdjustToContents 会让下拉宽到**最长的那一项**，方案库里有几个
    // bench_* 长名字，结果一个下拉吃掉顶栏三分之一，把右边的按钮挤出去。改成按"最少显示几个字"定宽、
    // 再加一道硬上限：下拉里选中项被截断没关系（展开时看得全，tooltip 也有），顶栏被挤乱才是真麻烦
    m_pRecipeCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_pRecipeCombo->setMinimumContentsLength(12);  // 20261031 ZJH 最少按 12 个字定宽
    m_pRecipeCombo->setMaximumWidth(240);          // 20261031 ZJH 硬上限 240 px
    // 20261015 ZJH Q13b 评审 A-M3 / B-M10：当前方案不在方案库里时（下拉不选任何一项）显示的占位字——短，不撑宽顶栏。
    // 这行承重：有占位字时 QComboBox 往空表里加项不自动选第 0 项，setRecipes 靠它在「不在库」时保持不选；删了它「下拉显示乙、实际跑甲」就回来
    m_pRecipeCombo->setPlaceholderText(tr("（不在方案库）"));
    m_pRecipeCombo->setVisible(false);   // 20260914 ZJH 没有方案库时不占地方，setRecipes 给了才显示
    // 20260914 ZJH 订阅 activated 而不是 currentIndexChanged：前者**只由用户的选择**触发，
    // 程序化 setCurrentIndex 不会走到它。换型是个会停产线的动作，绝不能被一次界面自我同步误触发
    // 20260925 ZJH **订正上面那句**（阿丘对照时挖出来的真缺陷）："只由用户的选择触发"只对了一半——
    // 程序化 setCurrentIndex 确实不发 activated，但 Qt 的 QComboBox 在**未展开**时，
    // wheelEvent 滚一格、keyPressEvent 按一下方向键或一个首字母，都会调 emitActivated。
    // 于是鼠标从顶栏划过去滚一下，就停线换成了另一份配方。
    // 两道闸：① 这里让下拉不可能收到键盘（NoFocus）、并吞掉未展开时的滚轮；
    // ② RunWindow 收到 activated 后先弹确认窗（默认按钮是「取消」）
    m_pRecipeCombo->setFocusPolicy(Qt::NoFocus);   // 鼠标点开照样能选；展开的列表自己抢键盘，不受影响
    m_pRecipeCombo->installEventFilter(this);      // 20261031 ZJH 装事件过滤：吞掉未展开时的滚轮
    // 20261031 ZJH 用户选了一项：末尾那项是新建配方，其余交给 RunWindow 换型
    connect(m_pRecipeCombo, &QComboBox::activated, this, [this](int nIndex) {
        if (nIndex == m_lstRecipeLabels.size()) {   // 20261024 ZJH P2-a4：末尾「＋ 新建配方…」——拨回开着的那份、交给 RunWindow 开框
            refillRecipeCombo();                    // 20261031 ZJH 拨回开着的那份
            emit newRecipeClicked();                // 20261031 ZJH 交给 RunWindow 开新建配方框
            return;  // 20261031 ZJH 新建不算换型
        }
        emit recipeIndexSelected(nIndex);   // 20261024 ZJH 选了一份配方（RunWindow 确认后换；不换会拨回）
    });
    pLayout->addWidget(m_pRecipeCombo, 0, Qt::AlignVCenter);  // 20261031 ZJH 配方下拉摆进顶栏

    // 20260922 ZJH **配方管理入口**（用户 09-22：「主界面加载的流程没办法删除」）。
    // 摆在下拉**右边紧挨着**：它管的就是这个下拉里的东西，隔开放会让人找不到。
    // **不做成下拉的右键菜单**：QComboBox 展开后的弹出列表是另一个视图，右键落不到 combo 自己身上，
    // 用户十有八九会在展开状态下右键、然后发现没反应。
    // 可见性挂在 setEditEntriesVisible 上（调机态才露出）：增删配方是不可逆的配置变更，
    // 生产态操作员误点删掉一份，那个型号就再也生产不了了
    m_pBtnRecipeManage = new QPushButton(tr("配方…"), this);
    m_pBtnRecipeManage->setToolTip(tr("配方管理：另存为新配方、重命名、删除"));  // 20261031 ZJH 悬停说明能做什么
    m_pBtnRecipeManage->setObjectName(QStringLiteral("tbRecipeManage"));                 // 20261028 ZJH P3-c：只留图标后按对象名找
    makeIconOnly(m_pBtnRecipeManage, icons::kRecipeManage, tr("配方管理"));               // 20261028 ZJH P3-c（用户选原型 A）：配方管理只留图标
    m_pBtnRecipeManage->setVisible(false);   // 同下拉：没有方案库时不占地方，由 setRecipes + setEditEntriesVisible 决定
    connect(m_pBtnRecipeManage, &QPushButton::clicked, this, &TopBar::recipeManageClicked);  // 20261031 ZJH 只报「点了」，权限闸在 RunWindow
    pLayout->addWidget(m_pBtnRecipeManage, 0, Qt::AlignVCenter);                      // 20261031 ZJH 紧挨着配方下拉
    // 20261024 ZJH P2-a2：「新建方案…」——方案库空时占下拉与「配方…」的位置（那两个此时都藏着，顶栏不变宽）。
    // 开机没有方案时会自己弹「新建方案」框；点了「取消」靠它再开，不然这台机器上就没有路建方案
    m_pBtnNewSolution = new QPushButton(tr("新建方案…"), this);
    setTextIcon(m_pBtnNewSolution, icons::kAdd);   // 20261028 ZJH P3-c
    m_pBtnNewSolution->setToolTip(tr("这台机器上还没有方案：定工位表（几个工位、检测还是对位、用哪几台相机）和第一个配方"));         // 20261031 ZJH 悬停说明新建方案要定什么
    m_pBtnNewSolution->setVisible(false);   // 20261024 ZJH RunWindow 接上方案库、且库是空的才露（syncRecipeManageVisible）
    connect(m_pBtnNewSolution, &QPushButton::clicked, this, &TopBar::newSolutionClicked);   // 20261024 ZJH 只报「点了」，闸与开框在 RunWindow
    pLayout->addWidget(m_pBtnNewSolution, 0, Qt::AlignVCenter);  // 20261031 ZJH 摆在配方管理的位置（两者不会同时露）

    m_pStationChip = new ElidedChip(this);          // 20261031 ZJH 工位 chip：「工位 · 触发模式」（会让路）
    m_pStationChip->setObjectName(QStringLiteral("chip"));                // 20261031 ZJH 对象名：样式表的胶囊外观
    m_pStationChip->setTextFormat(Qt::PlainText);   // 20260907 ZJH 同上：工位名同样来自配方 JSON
    pLayout->addWidget(m_pStationChip, 0, Qt::AlignVCenter);              // 20261031 ZJH 工位 chip 摆进顶栏
    pLayout->addWidget(makeTopBarSeparator(this), 0, Qt::AlignVCenter);   // 20261028 ZJH P3-c：方案一组到此

    // 20260914 ZJH M1-T1（D1：三窗口收敛为一主窗口）：「生产 / 调机」两段互斥开关。做法照抄下面
    // 「实时 / 单帧」那一对——同一条顶栏上两个二选一用两种外观，会让人以为它们是不同性质的东西。
    //
    // **摆在左侧、与右边那组动作按钮隔着弹簧**，是截图复核之后改的：初版挨着「实时/单帧」放，四个同样
    // 大小的按钮连成一排，看不出这是两组毫不相干的二选一（一个决定整个界面摆成什么样，一个只决定画面刷不刷）。
    // 应用态是这条栏上最全局的东西，理应和产品名/方案名/工位站在一起——那是用户视线的起点。
    //
    // **文案用「生产 / 调机」而不是「运行 / 设置」**，同样是截图复核改的：初版叫「设置」，与右边那个开
    // 系统设置对话框的按钮**撞名**，顶栏上同时出现两个「设置」。生产/调机是现场本来就在用的说法，
    // 没有歧义，也正好对上下面两句 tooltip 里的「生产态」「调机态」
    m_pBtnRunMode = new QPushButton(tr("生产"), this);
    m_pBtnRunMode->setCheckable(true);                        // 20261031 ZJH 两段式可按下
    m_pBtnRunMode->setChecked(true);  // 20261031 ZJH 缺省是生产态
    m_pBtnRunMode->setToolTip(tr("生产态：只看不改，所有改参入口都不出现"));     // 20261031 ZJH 悬停说明生产态只看不改
    setTextIcon(m_pBtnRunMode, icons::kModeRun);              // 20261028 ZJH P3-c：图标加字
    m_pBtnRunMode->setProperty("segment", QStringLiteral("first"));   // 20261028 ZJH P3-c：两段并成一组（左段只留左圆角）
    // 20261028 ZJH P3-c：两段装进一个间距 0 的小容器——挨在一起才像一个开关（原来隔 8 px，像两颗不相干的按钮）
    auto* pModeGroup = new QWidget(this);
    auto* pModeLayout = new QHBoxLayout(pModeGroup);                  // 20261028 ZJH 横排：两段挨着
    pModeLayout->setContentsMargins(0, 0, 0, 0);                      // 20261028 ZJH 不留边
    pModeLayout->setSpacing(0);   // 20261028 ZJH 两段之间间距 0（无缝）
    pModeLayout->addWidget(m_pBtnRunMode);                            // 20261028 ZJH 左段「生产」
    pLayout->addWidget(pModeGroup, 0, Qt::AlignVCenter);              // 20261028 ZJH 小容器摆进顶栏、竖直居中

    m_pBtnSetupMode = new QPushButton(tr("调机"), this);                // 20261031 ZJH 「调机」段
    m_pBtnSetupMode->setCheckable(true);  // 20261031 ZJH 两段式可按下
    m_pBtnSetupMode->setToolTip(tr("调机态：在工具面板上改参数、在工具流程里搭流程"));       // 20261031 ZJH 悬停说明调机态能做什么
    setTextIcon(m_pBtnSetupMode, icons::kModeSetup);                  // 20261028 ZJH 图标加字（同「生产」）
    m_pBtnSetupMode->setProperty("segment", QStringLiteral("last"));  // 20261028 ZJH 右段只留右圆角
    pModeLayout->addWidget(m_pBtnSetupMode);   // 20261028 ZJH P3-c：进同一个小容器

    m_pAppModeGroup = new QButtonGroup(this);  // 20261031 ZJH 两段互斥分组
    m_pAppModeGroup->setExclusive(true);       // 20261031 ZJH 同一时刻只能按下一段
    m_pAppModeGroup->addButton(m_pBtnRunMode);  // 20261031 ZJH 「生产」段入组
    m_pAppModeGroup->addButton(m_pBtnSetupMode);  // 20261031 ZJH 「调机」段入组
    // 20260914 ZJH 订阅 buttonClicked 而不是 toggled，与「实时/单帧」同一条理由：buttonClicked 只由**用户
    // 亲手点击**触发，程序化 setChecked 不会走到它。这与 setAppMode() 里的 QSignalBlocker 是两条独立防线
    connect(m_pAppModeGroup, &QButtonGroup::buttonClicked, this, [this](QAbstractButton* pButton) {
        const bool bSetup = (pButton == m_pBtnSetupMode);  // 20261031 ZJH 点的是不是「调机」
        refreshAppModeStyle();  // 20261031 ZJH 按下的那段换成主色
        emit appModeToggled(bSetup);                       // 20261031 ZJH 报给 RunWindow，切态由它裁决
    });
    // 20261025 ZJH P2-b（设计 P2b-7）：「↶ 撤销」「↷ 重做」挨着「生产 / 调机」两段——调机每一步都能退回去（用户 10-22「点错了不能回退」）。
    // 缺省藏、灰：RunWindow 接上方案会话、进了调机态才露面，能不能按按会话给
    m_pBtnUndo = new QPushButton(this);
    m_pBtnUndo->setObjectName(QStringLiteral("tbUndo"));          // 20261028 ZJH P3-c：只留图标（原「↶ 撤销」），按对象名找
    makeIconOnly(m_pBtnUndo, icons::kUndo, tr("撤销"));             // 20261028 ZJH 只留图标，名字「撤销」进提示与无障碍名
    m_pBtnUndo->setEnabled(false);  // 20261031 ZJH 缺省灰着（没有可撤的）
    m_pBtnUndo->setVisible(false);  // 20261031 ZJH 缺省藏着（接上会话且调机态才露）
    connect(m_pBtnUndo, &QPushButton::clicked, this, &TopBar::undoClicked);  // 20261031 ZJH 点了报撤销，撤哪一步由 RunWindow 定
    pLayout->addWidget(m_pBtnUndo, 0, Qt::AlignVCenter);          // 20261031 ZJH 撤销摆在模式两段之后
    m_pBtnRedo = new QPushButton(this);                           // 20261028 ZJH 重做按钮（同撤销）
    m_pBtnRedo->setObjectName(QStringLiteral("tbRedo"));          // 20261028 ZJH P3-c：只留图标（原「↷ 重做」）
    makeIconOnly(m_pBtnRedo, icons::kRedo, tr("重做"));             // 20261028 ZJH 只留图标，名字「重做」进提示与无障碍名
    m_pBtnRedo->setEnabled(false);  // 20261031 ZJH 缺省灰着
    m_pBtnRedo->setVisible(false);  // 20261031 ZJH 缺省藏着
    connect(m_pBtnRedo, &QPushButton::clicked, this, &TopBar::redoClicked);  // 20261031 ZJH 点了报重做
    pLayout->addWidget(m_pBtnRedo, 0, Qt::AlignVCenter);                     // 20261031 ZJH 重做紧挨撤销
    setUndoState(false, QString(), false, QString());   // 20261025 ZJH 悬停文字先摆上

    // 20260907 ZJH 简报只给一处弹簧：左边这一组（产品名/方案名/工位）贴左，右边这一组（运行态起到主题按钮）贴右
    // 20261028 ZJH P3-c（设计 §3）：弹簧挪到产线控制组之后——左边「方案与模式｜产线控制」，右边「报警｜入口｜用户与系统」
    pLayout->addWidget(makeTopBarSeparator(this), 0, Qt::AlignVCenter);   // 20261028 ZJH 模式一组到此

    // ---- 右侧：运行态 + 相机 + 四个动作按钮 ----
    // 20261015 ZJH Q13a 评审 B-I7：改 ElidedChip（宽度不够时让路、全文进 tooltip）——英文的「Reassembling · taken over」比中文长好几倍，
    // 不省略的 QLabel 会把已经满了的顶栏撑出屏幕。整段纯文字、按色调给整段上色（原来只给圆点上色，要局部富文本，ElidedChip 不认）
    // 20261022 ZJH 界面 P1-b（docs/界面审核-2026-10-22.md）：报警徽标「⚠ 报警 N」——原来报警只在底栏闪 5 秒，出厂画面又没有报警面板，
    // 操作员确认不了、塔灯一直亮。摆在运行态左边（顶栏右组的最前面：最醒目），没有未确认报警时藏起
    m_pAlarmChip = new ElidedChip(this);
    m_pAlarmChip->setObjectName(QStringLiteral("chip"));  // 20261031 ZJH 对象名：样式表的胶囊外观
    m_pAlarmChip->setTextFormat(Qt::PlainText);   // 20261022 ZJH 纯文本（文字是程序拼的，防 AutoText 误判）
    m_pAlarmChip->setCursor(Qt::PointingHandCursor);   // 20261022 ZJH 能点
    m_pAlarmChip->installEventFilter(this);       // 20261022 ZJH 点它：RunWindow 切到右栏报警页（见 eventFilter）
    m_pAlarmChip->setVisible(false);              // 20261022 ZJH 缺省没有报警

    m_pRunChip = new ElidedChip(this);         // 20261031 ZJH 运行态 chip（会让路）
    m_pRunChip->setObjectName(QStringLiteral("chip"));  // 20261031 ZJH 对象名：样式表的胶囊外观
    m_pRunChip->installEventFilter(this);      // 20261015 ZJH Q13a-T5：点它弹产线菜单（接管 / 交还 / 复位 / 停机）

    // 20261028 ZJH P3-c（设计 §3）：相机来源 chip（「文件回放（不开相机）」、相机离线）与 SPC 判异提示挪到状态栏（StatusFooter），
    // 顶栏只放能点的——用户选的原型 A 调机态顶栏放不下这两条状态


    // 20260907 ZJH 「启动/停止」不是 checkable：按钮上写的是"按下去会发生什么"（同 S1-b 那版运行画面窗口类
    // updateRunButton 的既有设计——该方法已随 U1-a Task 4 的五区重组删除，职责整个搬进本类自己算，见下方
    // refreshRunChip），不是当前状态的开关外观；真实状态由旁边运行态 chip 回答，两者互补不重复
    m_pBtnRun = new QPushButton(tr("启动"), this);
    m_pBtnRun->setObjectName(QStringLiteral("tbRun"));   // 20261028 ZJH 对象名（样式表、用例按它找）
    m_pBtnRun->setIconSize(QSize(16, 16));   // 20261028 ZJH P3-c：图标与语气随要发的命令换（refreshRunButtonLook）
    connect(m_pBtnRun, &QPushButton::clicked, this, &TopBar::runToggleClicked);  // 20261031 ZJH 点了只报「点了」，启停由 RunWindow 裁决

    // 20261022 ZJH 界面 P1-d（docs/界面审核-2026-10-22.md）：「单次」——调试时每天点很多次，原来只能点开运行态 chip 再挑「运行一次」。
    // 设过产线显示才露面（没有运行时就没有「运行一次」这回事）；能不能按由 RunWindow 按 lineWidgetStateOf 给
    m_pBtnSingle = new QPushButton(tr("单次"), this);
    setTextIcon(m_pBtnSingle, icons::kSingle);   // 20261028 ZJH P3-c
    m_pBtnSingle->setEnabled(false);              // 20261022 ZJH 等 RunWindow 给状态
    m_pBtnSingle->setVisible(false);              // 20261022 ZJH 设过产线显示才露面（refreshSingleVisible）
    connect(m_pBtnSingle, &QPushButton::clicked, this, &TopBar::singleRunClicked);  // 20261031 ZJH 点了报「单次」，由 RunWindow 走运行一次

    // 20260914 ZJH 用户 09-14 反馈重做：原来是「实时/单帧」互斥两段（U1-c Task 2 那版），有两个毛病——
    // ① 占两个按钮位，而顶栏是最挤的地方；② 语义不清：用户读不出"实时"到底是"相机实时"还是"结果实时"。
    // 改成**一个按钮轮换三态**，按钮上写的是**当前是什么态**（不是"按下去会变成什么"）：
    //   实时  每条被检测过的记录都刷新画面。生产常态
    //   单帧  停在当前这一帧，按「下一帧」才前进一条。核对用
    //   预览  相机脱离触发自由出图、连续刷新，且**不做检测**。对焦/对位用
    // 三者的轮换顺序在 StepGate::nextMode（纯函数，有用例）：Live → Step → Preview → Live，
    // Preview 排最后是故意的——生产中手一滑就把相机抢走停了产，那个代价太大，让它多按一下才到得了。
    // **按钮上写当前态**而不是"下一个态"：现场随时有人接手操作，他第一眼要回答的是"现在是什么情况"，
    // 而不是"我按下去会怎样"；后者写进 tooltip
    m_pBtnViewMode = new QPushButton(this);
    m_pBtnViewMode->setIconSize(QSize(16, 16));   // 20261028 ZJH P3-c：图标随三态换（setViewMode）
    // 20261031 ZJH 点了只喊一声，切成哪一态由 RunWindow 裁决后回调
    connect(m_pBtnViewMode, &QPushButton::clicked, this, [this] {
        // 20260914 ZJH 本类**不自己推进状态**：只喊一声"用户要下一态了"，真正切成哪一态、能不能切
        // （预览要抢相机，可能失败）由 RunWindow 裁决，再回头调 setViewMode 把按钮摆成结果的样子。
        // 自己先改外观再发信号的话，一旦切换失败按钮就与事实对不上了
        emit viewModeCycleClicked();
    });

    m_pBtnNextFrame = new QPushButton(tr("下一帧"), this);  // 20261031 ZJH 「下一帧」按钮
    setTextIcon(m_pBtnNextFrame, icons::kNextFrame);   // 20261028 ZJH P3-c
    m_pBtnNextFrame->setVisible(false);   // 20260907 ZJH 简报硬指标：缺省隐藏，只有单帧态才有意义
    connect(m_pBtnNextFrame, &QPushButton::clicked, this, &TopBar::nextFrameClicked);  // 20261031 ZJH 点了报「下一帧」

    m_pBtnEditFlow = new QPushButton(tr("编辑流程"), this);  // 20261031 ZJH 「编辑流程」按钮
    setTextIcon(m_pBtnEditFlow, icons::kEdit);   // 20261028 ZJH P3-c
    connect(m_pBtnEditFlow, &QPushButton::clicked, this, &TopBar::editFlowClicked);  // 20261031 ZJH 点了报「编辑流程」

    // 20260909 ZJH U1-d Task 6（设计 §5.3）：「模板设置」——为当前选中的节点做模板（改模板/ROI/掩模，
    // 产线跑着也能改；20261111 ZJH S5：原来开独立设置窗口，窗口已撤，现在进调机态并把节点摆到模板页 / 工作台）。摆在「编辑流程」右边：两者是运行画面上仅有的两个"从看跳到改"的入口，挨着放才好找；
    // 顺序按"粒度从大到小"（改整条流程 → 改一个节点）。
    // 缺省禁用：窗口刚起来还没有选中节点，此时按下去无从知道该设置哪一个。RunWindow 在切工位/换节点时用
    // setNodeSetupEnabled(!node.isEmpty()) 现算，本类自己不判断（不认识 RailBar，同本类其余按钮的既有分层）
    // 20260914 ZJH 用户 09-14 要求：加「界面」入口，让现场自己定制画面。摆在编辑类按钮这一组里，
    // 因而与「编辑流程」「模板设置」一样只在调机态出现（setEditEntriesVisible 一并管）——
    // 改界面是调机行为，生产态误触会把操作员正看着的画面拆掉
    m_pBtnUiEdit = new QPushButton(tr("界面"), this);
    setTextIcon(m_pBtnUiEdit, icons::kUiDesign);   // 20261028 ZJH P3-c：图标加字（用户选原型 A）
    m_pBtnUiEdit->setToolTip(tr("界面设计：从控件库拖控件进来、改位置大小与属性、加视图；改了就生效，随方案存"));   // 20261019 ZJH Q14a：打开调机态的界面设计页
    connect(m_pBtnUiEdit, &QPushButton::clicked, this, &TopBar::uiEditClicked);  // 20261031 ZJH 点了报「界面」，由 RunWindow 开界面设计页
    // 20260915 ZJH M5-T2：「标定」——为当前工位开标定向导（比例 / 九点 / 标定板）。摆在「界面」与「模板设置」之间：
    // 三者都是调机时"从看跳到改"的入口
    m_pBtnCalib = new QPushButton(tr("标定"), this);
    setTextIcon(m_pBtnCalib, icons::kCalib);   // 20261028 ZJH P3-c
    m_pBtnCalib->setToolTip(tr("为当前工位做标定：比例 / 九点 / 标定板，五步向导"));  // 20261031 ZJH 悬停说明标定做什么
    connect(m_pBtnCalib, &QPushButton::clicked, this, &TopBar::calibClicked);  // 20261031 ZJH 点了报「标定」
    // 20260929 ZJH M9 C4b：「设备」——看实时画面、调曝光增益与图幅、定每个工位用哪台相机怎么触发。同属调机入口，摆在「标定」之后
    m_pBtnDevice = new QPushButton(tr("设备"), this);
    setTextIcon(m_pBtnDevice, icons::kDevice);   // 20261028 ZJH P3-c
    m_pBtnDevice->setToolTip(tr("相机：实时画面、曝光 / 增益 / 图幅；工位：每个工位用哪台相机、怎么触发"));  // 20261031 ZJH 悬停说明设备页能做什么
    connect(m_pBtnDevice, &QPushButton::clicked, this, &TopBar::deviceClicked);  // 20261031 ZJH 点了报「设备」

    m_pBtnNodeSetup = new QPushButton(tr("模板设置"), this);  // 20261031 ZJH 「模板设置」按钮
    setTextIcon(m_pBtnNodeSetup, icons::kTemplate);   // 20261028 ZJH P3-c
    m_pBtnNodeSetup->setEnabled(false);               // 20261031 ZJH 缺省禁用：还没选中节点，不知道设置哪一个
    // 20260930 ZJH 调机界面改版 P2（用户 09-30「后期在运行生产界面要能直接改模板」）：这颗按钮两态都在，
    // 不再归 setEditEntriesVisible 管（见那里）。提示语把"产线跑着改"的后果说在前面
    // 20261102 ZJH 第 1 刀 P1d：没有「取消」了（P2 改了就生效、靠撤销兜），生产态点它先进调机（h-10）
    m_pBtnNodeSetup->setToolTip(tr("为选中的节点打开模板设置：建模、ROI、掩模、判定。生产态点它先进调机；改动当场生效，点错了用撤销（Ctrl+Z）；要「改参数」权限"));
    connect(m_pBtnNodeSetup, &QPushButton::clicked, this, &TopBar::nodeSetupClicked);  // 20261031 ZJH 点了报「模板设置」，RunWindow 补上工位与节点
    // 20261011 ZJH Q2c-T9：调机态子页「工作台 | 模板制作」（原型第 7 版 B 面顶上那排子页签的 Quartz 形态）。
    // 两颗互斥的可按下按钮，摆在「模板设置」原来的位置：调机态有模板制作页时它取代「模板设置」；缺省隐藏，组合根接了页面才露面
    m_pBtnPageWork = new QPushButton(tr("工作台"), this);
    setTextIcon(m_pBtnPageWork, icons::kWorkbench);   // 20261028 ZJH P3-c
    m_pBtnPageWork->setCheckable(true);               // 20261031 ZJH 可按下（两段互斥由 setSetupPage 拨）
    m_pBtnPageWork->setChecked(true);                 // 20261031 ZJH 缺省在工作台
    m_pBtnPageWork->setToolTip(tr("调机工作台：工具流程、工具库、工具工作区"));  // 20261031 ZJH 悬停说明工作台有什么
    m_pBtnPageTpl = new QPushButton(tr("模板制作"), this);       // 20261031 ZJH 「模板制作」段
    setTextIcon(m_pBtnPageTpl, icons::kTemplate);   // 20261028 ZJH P3-c
    m_pBtnPageTpl->setCheckable(true);              // 20261031 ZJH 可按下
    m_pBtnPageTpl->setToolTip(tr("模板制作：全方案要训练的模板一处做——改框、换图、训练后自动回测，通过才生效，留版本可撤回"));  // 20261031 ZJH 悬停说明模板制作页做什么
    // 20261031 ZJH 点「工作台」：先拨按下态，再报子页 0
    connect(m_pBtnPageWork, &QPushButton::clicked, this, [this] {
        setSetupPage(0);  // 20261031 ZJH 拨到工作台
        emit setupPageSelected(0);  // 20261031 ZJH 报给 RunWindow
    });
    // 20261031 ZJH 点「模板制作」：先拨按下态，再报子页 1
    connect(m_pBtnPageTpl, &QPushButton::clicked, this, [this] {
        setSetupPage(1);            // 20261031 ZJH 拨到模板制作
        emit setupPageSelected(1);  // 20261031 ZJH 报给 RunWindow
    });
    m_pBtnPageWork->setVisible(false);  // 20261031 ZJH 缺省藏着，调机态且接了模板制作页才露
    m_pBtnPageTpl->setVisible(false);   // 20261031 ZJH 缺省藏着

    // 20260907 ZJH 「主题」按钮点击只转发 themeToggleClicked，本类不认识 Theme::toggle()——Task 4 接线时决定
    // 点它到底调不调 Theme::instance().toggle()；本类只负责喊一声"有人点了"，符合裁定 7 的分层原则
    // 20260909 ZJH 用户 09-09「启动后自己运行了」→ 加系统设置入口；按钮只发信号，对话框由 main.cpp 打开（顶栏不认识设置存储）
    // 20260914 ZJH M1-T1 截图复核：原文按钮上只写「设置」，而它开的是**系统设置**对话框（启动后是否自动
    // 运行工位），与左边新加的应用态开关撞名。改叫「系统设置」——它本来就该叫这个，自己的 tooltip 第一句
    // 写的就是「系统设置：」
    // 20260915 ZJH M8-T1：当前用户 + 登录/注销。摆在系统设置左边：都是"与画面无关的全局态"
    m_pUserChip = new ElidedChip(this);   // 20261028 ZJH P3-c：改用 ElidedChip（左边挂用户图标、窄了让路）
    m_pUserChip->setChipIcon(QString::fromLatin1(icons::kUser), IconTone::Dim);   // 20261028 ZJH 左边挂用户图标（次要色）
    m_pUserChip->setChipText(tr("操作员"));                    // 20261028 ZJH 缺省角色字（setUser 换成「角色 · 名字」）
    m_pUserChip->setObjectName(QStringLiteral("tbUser"));   // 20261028 ZJH 评审：按对象名找（用例看提示）；样式另给 #tbUser 与 #chip 同一套
    m_pUserChip->setToolTip(tr("当前用户与角色。操作员只能切方案、看结果、确认报警；进调机要工程师或管理员登录"));       // 20261031 ZJH 悬停说明各角色能做什么
    m_pBtnLogin = new QPushButton(tr("登录"), this);           // 20261031 ZJH 「登录 / 注销」按钮
    m_pBtnLogin->setObjectName(QStringLiteral("tbLogin"));   // 20261028 ZJH P3-c：只留图标，图标与名字随登录态换（setUser）
    makeIconOnly(m_pBtnLogin, icons::kLogin, tr("登录"));      // 20261028 ZJH 只留图标；缺省是「登录」，登录后 setUser 换成「注销」
    connect(m_pBtnLogin, &QPushButton::clicked, this, &TopBar::loginClicked);  // 20261031 ZJH 点了报登录（已登录时由外层当注销处理）
    m_pBtnSettings = new QPushButton(tr("系统设置"), this);                        // 20261031 ZJH 「系统设置」按钮
    // 20260927 ZJH ① 产品评审：原提示「启动后是否自动运行工位」早就只是其中一项，存储与存图、用户、日志、诊断包都在里面
    m_pBtnSettings->setToolTip(tr("系统设置：自动运行、存储与存图（记录库 / 存图条件 / 磁盘清理 / 导出）、用户、日志与诊断包"));
    connect(m_pBtnSettings, &QPushButton::clicked, this, &TopBar::settingsClicked);  // 20261031 ZJH 点了报「系统设置」
    m_pBtnSettings->setObjectName(QStringLiteral("tbSettings"));  // 20261028 ZJH 对象名（用例按它找）
    makeIconOnly(m_pBtnSettings, icons::kSettings, tr("系统设置"));   // 20261028 ZJH P3-c：只留图标（提示里写全）
    // 20261109 ZJH CPK 统计 P3：「统计」入口（同「系统设置」：两态都能开、盖住面板区的一页；只留图标，提示里写全）
    m_pBtnStats = new QPushButton(tr("统计"), this);
    m_pBtnStats->setObjectName(QStringLiteral("tbStats"));                     // 20261109 ZJH 用例按名字找
    m_pBtnStats->setToolTip(tr("统计：按时间段 / 班次 / 配方看 CPK（直方图、单值 / 移动极差图），填统计项的规格限"));   // 20261109 ZJH 悬停说明
    connect(m_pBtnStats, &QPushButton::clicked, this, &TopBar::statsClicked);  // 20261109 ZJH 点了报「统计」
    makeIconOnly(m_pBtnStats, icons::kChart, tr("统计"));                       // 20261109 ZJH 只留图标（名字进提示与无障碍名）
    m_pBtnTheme = new QPushButton(this);          // 20261031 ZJH 主题按钮（只留图标，见主题图标刷新）
    m_pBtnTheme->setObjectName(QStringLiteral("tbTheme"));        // 20261028 ZJH 对象名（用例按它找）
    m_pBtnTheme->setToolTip(tr("切换深色 / 浅色主题"));   // 20261028 ZJH P3-c：原来只有 ☾ / ☀ 字形、没有提示（图标在 refreshThemeGlyph 里按当前主题换）
    connect(m_pBtnTheme, &QPushButton::clicked, this, &TopBar::themeToggleClicked);  // 20261031 ZJH 点了报「主题」，深浅切换由外层做
    // 20260916 ZJH 用户要求：主窗口无标题栏、全屏，系统的关闭按钮没了，退出入口放顶栏最右。RunWindow 收到后先问一句再 close()，
    // 关窗自动存等收尾照旧走 closeEvent
    m_pBtnExit = new QPushButton(tr("退出"), this);
    m_pBtnExit->setToolTip(tr("退出 Quartz（会先确认；方案改动按关窗规则自动保存）"));      // 20261031 ZJH 悬停说明退出会先确认、会自动保存
    connect(m_pBtnExit, &QPushButton::clicked, this, &TopBar::exitClicked);  // 20261031 ZJH 点了报「退出」，RunWindow 先问再关窗
    m_pBtnExit->setObjectName(QStringLiteral("tbExit"));              // 20261028 ZJH 对象名（用例按它找）
    makeIconOnly(m_pBtnExit, icons::kExit, tr("退出"), IconTone::Ng);   // 20261028 ZJH P3-c（审核 V9）：退出只留图标、红色（危险）

    // 20261028 ZJH P3-c（设计 §3）：右半边按新分组一次摆完——产线控制贴着模式组，弹簧之后是报警、入口、用户与系统。
    // 调机态页面入口按原型 A 的次序：工作台、模板制作、设备、标定、界面（编辑流程与「模板设置」各在自己那一态才露面；20261102 ZJH 删 BV：去掉「对位」）
    for (QWidget* pW : {static_cast<QWidget*>(m_pBtnRun), static_cast<QWidget*>(m_pBtnSingle), static_cast<QWidget*>(m_pRunChip),
                        static_cast<QWidget*>(m_pBtnViewMode), static_cast<QWidget*>(m_pBtnNextFrame)})
        pLayout->addWidget(pW, 0, Qt::AlignVCenter);                         // 20261028 ZJH 依次摆进顶栏、竖直居中
    pLayout->addStretch(1);                                                  // 20261028 ZJH 唯一的弹簧
    pLayout->addWidget(m_pAlarmChip, 0, Qt::AlignVCenter);                   // 20261028 ZJH 报警徽标贴弹簧右边（最醒目）
    pLayout->addWidget(makeTopBarSeparator(this), 0, Qt::AlignVCenter);      // 20261028 ZJH 竖线：报警与页面入口分开
    pLayout->addWidget(m_pBtnEditFlow, 0, Qt::AlignVCenter);                 // 20261028 ZJH 「编辑流程」入口（调机态才露）
    m_pPageGroup = new QWidget(this);                                        // 20261102 ZJH 五个页面入口无缝并成一组（原型 A）
    m_pPageGroup->setObjectName(QStringLiteral("tbPageGroup"));             // 20261102 ZJH P4-5：样式表按它收窄组里按钮的左右内边距（窄了也带字）
    auto* pPageLayout = new QHBoxLayout(m_pPageGroup);                       // 20261102 ZJH 五个入口横排
    pPageLayout->setContentsMargins(0, 0, 0, 0);                             // 20261028 ZJH 不留边
    pPageLayout->setSpacing(0);   // 20261028 ZJH 间距 0（无缝并成一组）
    for (QPushButton* pB : {m_pBtnPageWork, m_pBtnPageTpl, m_pBtnDevice, m_pBtnCalib, m_pBtnUiEdit}) pPageLayout->addWidget(pB);   // 20261102 ZJH 依次摆：工作台、模板制作、设备、标定、界面
    pLayout->addWidget(m_pPageGroup, 0, Qt::AlignVCenter);                 // 20261028 ZJH 整组摆进顶栏
    pLayout->addWidget(m_pBtnNodeSetup, 0, Qt::AlignVCenter);              // 20261028 ZJH 生产态的「模板设置」单独一颗
    // 20261102 ZJH P3-c：界面 / 设备也显示「当前在这一页」（原来只有工作台 / 模板制作两段会按下）。可按下，但点了以后
    // 按下态一律以 RunWindow 报回来的当前页为准（它可能因权限不切）——见下面两个 connect 后面的 refreshPageChecks
    for (QPushButton* pB : {m_pBtnUiEdit, m_pBtnDevice}) pB->setCheckable(true);
    for (QPushButton* pB : {m_pBtnUiEdit, m_pBtnDevice}) connect(pB, &QPushButton::clicked, this, [this] { refreshPageChecks(); });   // 20261028 ZJH 点了以后按 RunWindow 报回的当前页重拨按下态
    syncSegments();   // 20261028 ZJH 按露面的按钮排首 / 中 / 尾
    pLayout->addWidget(makeTopBarSeparator(this), 0, Qt::AlignVCenter);    // 20261028 ZJH 竖线：页面入口与用户系统组分开
    pLayout->addWidget(m_pBtnStats, 0, Qt::AlignVCenter);                  // 20261109 ZJH CPK 统计 P3：「统计」（两态都露，排在用户 chip 前）
    pLayout->addWidget(m_pUserChip, 0, Qt::AlignVCenter);                  // 20261028 ZJH 当前用户 chip
    for (QPushButton* pB : {m_pBtnLogin, m_pBtnSettings, m_pBtnTheme, m_pBtnExit}) pLayout->addWidget(pB, 0, Qt::AlignVCenter);                    // 20261028 ZJH 登录 / 系统设置 / 主题 / 退出四颗只留图标的按钮

    // 20260907 ZJH 四处依赖令牌（或依赖令牌 kind）的展示——标题色、运行态圆点色、相机不 ok 时的红字、主题按钮的
    // ☾/☀ 字样——都不是纯 QSS 选择器能覆盖的（要么是局部富文本着色，要么文字内容本身随 kind 变），必须显式订阅
    // Theme::changed 主动刷新，否则深浅切换那一刻这四处会停在旧配色/旧文字上
    // 20261031 ZJH 主题切换：重刷四处现算颜色或图标的展示
    connect(&Theme::instance(), &Theme::changed, this, [this] {
        refreshTitleColor();  // 20261031 ZJH 标题色
        refreshRunChip();     // 20261031 ZJH 运行态 chip 的颜色与图标
        refreshThemeGlyph();  // 20261031 ZJH 主题按钮的图标
        refreshAlarmChip();   // 20261022 ZJH 界面 P1-b：报警徽标的红 / 黄跟主题
    });

    // 20260907 ZJH 构造完立刻按当前令牌与缺省状态（m_bRunning=false、m_bCameraOk=true）刷一遍，不等外部第一次
    // setXxx 调用——否则窗口一显示出来，标题是没上色的默认字、主题按钮是空文字，直到第一条业务事件才会补上
    refreshTitleColor();
    refreshRunChip();         // 20261031 ZJH 运行态 chip 与启停按钮
    refreshThemeGlyph();      // 20261031 ZJH 主题按钮的图标
    refreshViewModeStyle();   // 20260907 ZJH 缺省选中「实时」段也要立刻上 primary 色，不等第一次点击

    // 20261029 ZJH P3 终审修 F1：登记能收字的按钮。启停（启动 / 停止）与视图模式（实时 / 单帧 / 预览）字样会变、又是最常按的，不收
    // 20261102 ZJH P4-5（用户 11-01 现场走查第 14 条「顶栏页入口只剩图标，不认识图标就点错」）：次序倒过来——
    // 1 级 = 其余字样固定的带字按钮先让（生产 / 调机 / 单次 / 下一帧 / 新建方案只留图标；撤销重做、用户名本来就只有图标或会省略）；
    // 2 级 = 调机态页面入口与「编辑流程」「模板设置」只缩短字（太长的加省略号），不收成只有图标（原来 1 级就收成图标）
    for (QPushButton* pB : {m_pBtnRunMode, m_pBtnSetupMode, m_pBtnSingle, m_pBtnNextFrame, m_pBtnNewSolution})  // 20261031 ZJH 字样固定的带字按钮
        addCollapsible(pB, 1, false);   // 20261102 ZJH 第 1 级：只留图标
    for (QPushButton* pB : {m_pBtnPageWork, m_pBtnPageTpl, m_pBtnDevice, m_pBtnCalib, m_pBtnUiEdit, m_pBtnEditFlow, m_pBtnNodeSetup})
        addCollapsible(pB, 2, true);    // 20261102 ZJH 第 2 级：缩短字、留字
}

// ---- 20261029 ZJH P3 终审修 F1：按宽度收字（见头文件） ----

void TopBar::addCollapsible(QPushButton* pBtn, int nStage, bool bKeepText) {
    Collapsible c;                // 20261029 ZJH 这一颗
    c.pBtn = pBtn;                // 20261029 ZJH 按钮
    c.strName = pBtn->text();     // 20261029 ZJH 名字 = 此刻按钮上的字（构造时都带字）
    c.nStage = nStage;            // 20261029 ZJH 第几级收
    c.bKeepText = bKeepText;      // 20261102 ZJH P4-5：收的时候留不留字（留 = 缩短加省略号）
    pBtn->setAccessibleName(c.strName);                     // 20261029 ZJH 无障碍名一直是名字（收了字读屏、用例照样按它找）
    if (pBtn->toolTip().isEmpty()) pBtn->setToolTip(c.strName);   // 20261029 ZJH 没有更长的说明：悬停至少写名字
    m_vecCollapsible.push_back(c);   // 20261029 ZJH 登记
}

// 20261102 ZJH P4-5：这一颗收了以后按钮上写什么——只留图标的写空；留字的按三个汉字宽缩短（短名原样，长名截成开头加省略号）
QString TopBar::compactText(const Collapsible& c) const {
    if (!c.bKeepText) return QString();   // 20261102 ZJH 只留图标
    const QFontMetrics fm = c.pBtn->fontMetrics();             // 20261102 ZJH 按钮此刻的字体（套了样式表以后的）
    const int nBudget = 3 * fm.horizontalAdvance(QChar(0x4E2D));   // 20261102 ZJH 三个汉字宽（「工作台」原样、「模板制作」成「模板…」；英文同宽截）
    return fm.elidedText(c.strName, Qt::ElideRight, nBudget);  // 20261102 ZJH 放得下原样，放不下开头加省略号
}

// 20261031 ZJH 收掉这一颗的字能省多少宽
int TopBar::textSaving(const Collapsible& c) const {
    // 20261029 ZJH 字宽：QPushButton::sizeHint 带字时比只留图标多出的正好是这串字的宽（图标与字的间隔算在图标那头）
    // 20261102 ZJH P4-5：留字的按钮省下的是全名与缩短后的字宽之差（多半为 0：短名不缩）
    const QFontMetrics fm = c.pBtn->fontMetrics();   // 20261102 ZJH 按钮此刻的字体
    const int nFull = fm.size(Qt::TextShowMnemonic, c.strName).width();   // 20261102 ZJH 全名的字宽
    const QString strShort = compactText(c);                              // 20261102 ZJH 收了以后的字
    const int nShort = strShort.isEmpty() ? 0 : fm.size(Qt::TextShowMnemonic, strShort).width();   // 20261102 ZJH 收了以后的字宽
    if (strShort == c.strName) return 0;   // 20261102 ZJH 收了也一样（短名）：省不下
    // 20261029 ZJH 两头都量过：用实测（底层样式给带字按钮设了最小宽时，实测比字宽大）
    if (c.nTextW > 0 && c.nIconW > 0) return qMax(0, c.nTextW - c.nIconW);
    return qMax(0, nFull - nShort);   // 20261029 ZJH 只量过一头：按字宽估（套了全局样式表时就是准的）
}

// 20261031 ZJH 全带字（会让路的条不短于舒适宽）时顶栏要的宽
int TopBar::comfortWidth() const {
    const QLayout* pLay = layout();   // 20261029 ZJH 顶栏的横排
    if (!pLay) return 0;              // 20261029 ZJH 防御：没有布局
    const QMargins m = pLay->contentsMargins();   // 20261029 ZJH 左右边距
    int nW = m.left() + m.right();   // 20261029 ZJH 累计宽（从边距起）
    int nCount = 0;                  // 20261029 ZJH 露面的项数（算间隔用）
    for (int i = 0; i < pLay->count(); ++i) {       // 20261031 ZJH 逐项累计
        QLayoutItem* pItem = pLay->itemAt(i);       // 20261031 ZJH 这一项
        if (!pItem || pItem->isEmpty()) continue;   // 20261029 ZJH 藏着的部件、弹簧都不占宽
        int nItemW = pItem->minimumSize().width();  // 20261029 ZJH 这一项最窄能到多少
        // 20261029 ZJH 会让路的条：不让到 kChipComfortPx 以下（本来就比它短的按本来的宽）——先收按钮上的字，再让条省略
        if (dynamic_cast<ElidedChip*>(pItem->widget())) nItemW = qMax(nItemW, qMin(pItem->sizeHint().width(), kChipComfortPx));
        nW += nItemW;   // 20261029 ZJH 累计
        ++nCount;       // 20261029 ZJH 多一项
    }
    return nW + pLay->spacing() * qMax(0, nCount - 1);   // 20261029 ZJH 加上项与项之间的间隔
}

// 20261031 ZJH 按此刻的宽度选收字级别，级别变了才换字
void TopBar::updateCompact() {
    if (m_bApplyingCompact || !layout()) return;   // 20261029 ZJH 换字引起的重排不重选；没有布局不管
    // 20261029 ZJH 先记下各按钮此刻那一头的实测宽（带字的记带字宽、收了字的记图标宽）——之后放字 / 收字用实测，不靠估，不会来回跳
    for (Collapsible& c : m_vecCollapsible) {
        const int nW = c.pBtn->sizeHint().width();   // 20261029 ZJH 此刻的宽（藏着也量得出）
        // 20261102 ZJH P4-5：按此刻写的是不是全名分两头（留字的收了写缩短的字，不是空）；nIconW 记的是「收了以后」的宽
        if (c.pBtn->text() != c.strName) c.nIconW = nW;  // 20261029 ZJH 收着：收了以后的宽
        else c.nTextW = nW;                              // 20261029 ZJH 带着全名：带字宽
    }
    // 20261029 ZJH 全带字时要的宽 = 此刻要的宽 + 已经收掉的那些（露面的）字宽——与此刻在第几级无关，所以选出来的级别不会来回跳
    int nFull = comfortWidth();
    for (const Collapsible& c : m_vecCollapsible) {  // 20261031 ZJH 逐颗已登记的按钮
        if (c.nStage <= m_nCompact && collapsibleShown(c)) nFull += textSaving(c);   // 20261029 ZJH 已收的加回去（20261102 ZJH 「新建方案」挤紧时藏着也算）
    }
    if (m_nCompact >= kSqueezeLevel) nFull += squeezeSaving();   // 20261102 ZJH P4-5 补：已挤紧的加回去（与此刻在第几级无关）
    // 20261029 ZJH 从 0 级起往上收，收到放得下（或收满）为止
    int nLevel = 0;   // 20261029 ZJH 选中的级别
    int nNeed = nFull;   // 20261029 ZJH 这一级要的宽
    while (nNeed > width() && nLevel < kMaxCompact) {  // 20261031 ZJH 还放不下且没收满就再收一级
        ++nLevel;   // 20261029 ZJH 再收一级
        for (const Collapsible& c : m_vecCollapsible) {  // 20261031 ZJH 逐颗看是不是这一级收
            if (c.nStage == nLevel && collapsibleShown(c)) nNeed -= textSaving(c);   // 20261029 ZJH 这一级收掉的字宽
        }
        if (nLevel == kSqueezeLevel) nNeed -= squeezeSaving();   // 20261102 ZJH P4-5 补：第 3 级省下的宽
    }
    if (nLevel != m_nCompact) applyCompact(nLevel);   // 20261029 ZJH 级别变了才换字
}

// 20261031 ZJH 按级别给各颗按钮写字或收字
void TopBar::applyCompact(int nLevel) {
    m_bApplyingCompact = true;   // 20261029 ZJH 换字期间不重选（setText 会排一次重排）
    for (const Collapsible& c : m_vecCollapsible) {  // 20261031 ZJH 逐颗已登记的按钮
        const QString strWant = c.nStage <= nLevel ? compactText(c) : c.strName;   // 20261029 ZJH 这一级收它就不写字（20261102 ZJH P4-5：留字的写缩短的字）
        if (c.pBtn->text() != strWant) c.pBtn->setText(strWant);              // 20261029 ZJH 变了才写
    }
    m_nCompact = nLevel;          // 20261029 ZJH 记下级别
    // 20261102 ZJH P4-5 补（主控 11-02：开着方案、1280 / 1366 宽也要排得下）：第 3 级挤紧——都不碰页面入口的字（不收成纯图标）。
    // 先藏、再收窄（记忆「先藏后露」：先露会让布局当场按多出来的那颗把窗口撑宽）
    const bool bSqueeze = nLevel >= kSqueezeLevel;   // 20261102 ZJH 这一级挤紧
    syncRecipeManageVisible();                       // 20261102 ZJH 「新建方案…」挤紧时并进方案下拉（下拉末项就是它），放宽时露回来
    m_pTitle->setVisible(!bSqueeze);                 // 20261102 ZJH 产品名「Quartz」挤紧时让开（版本号还在，点它看关于）
    if (layout()) layout()->setSpacing(bSqueeze ? uiTokens().nSpace1 : m_nSpacingWide);   // 20261102 ZJH 项与项的间隔 8 → 4
    const QString strVersion = bSqueeze ? versionShort() : m_strVersionFull;            // 20261102 ZJH 版本只写号（哈希在关于框里）
    if (m_pBtnVersion->text() != strVersion) m_pBtnVersion->setText(strVersion);        // 20261102 ZJH 变了才写
    m_bApplyingCompact = false;   // 20261029 ZJH 换完
}

// 20261102 ZJH P4-5 补：「新建方案…」该不该露（不看挤紧）：调机态接了方案库，或这台机器上还没有方案
bool TopBar::newSolutionWanted() const {
    return (m_bNewSolutionEntry && m_bEditEntriesVisible) || (m_bNewSolutionAvailable && !m_bHasRecipes);   // 20261102 ZJH 同 syncRecipeManageVisible 的口径
}

// 20261102 ZJH P4-5 补：算收字用的「露没露」——「新建方案…」挤紧时藏着、并进下拉，按该不该露算（不然挤紧前后算出的全带字宽不一样，级别来回跳）
bool TopBar::collapsibleShown(const Collapsible& c) const {
    if (c.pBtn == m_pBtnNewSolution) return newSolutionWanted();   // 20261102 ZJH 新建方案：按该不该露
    return c.pBtn->isVisibleTo(this);                               // 20261102 ZJH 其余：此刻露没露
}

// 20261102 ZJH P4-5 补：版本只写号——「v0.1 · a440eceb」写成「v0.1」（没有分隔就原样）
QString TopBar::versionShort() const {
    const QString strShort = m_strVersionFull.section(QStringLiteral(" · "), 0, 0).trimmed();   // 20261102 ZJH 分隔前那一段
    return strShort.isEmpty() ? m_strVersionFull : strShort;                                    // 20261102 ZJH 取不出就原样
}

// 20261102 ZJH P4-5 补：按钮写 strText 时要的宽——照 QPushButton::sizeHint 的算法（字宽 + 图标位，再交样式按样式表加内边距与下限），不用真改字去量
int TopBar::flatButtonW(const QPushButton* pBtn, const QString& strText) const {
    QStyleOptionButton opt;                    // 20261102 ZJH 样式选项
    opt.initFrom(pBtn);                        // 20261102 ZJH 字体、状态、方向取自按钮
    opt.text = strText;                        // 20261102 ZJH 换成要量的字
    opt.features = pBtn->isFlat() ? QStyleOptionButton::Flat : QStyleOptionButton::None;   // 20261102 ZJH 扁平与否
    const QFontMetrics fm = pBtn->fontMetrics();                       // 20261102 ZJH 按钮字体
    const QSize szText = fm.size(Qt::TextShowMnemonic, strText);      // 20261102 ZJH 字的宽高
    int nW = szText.width();                                           // 20261102 ZJH 内容宽从字宽起
    int nH = qMax(szText.height(), fm.height());                       // 20261102 ZJH 内容高
    if (!pBtn->icon().isNull()) {                                      // 20261102 ZJH 有图标：同 QPushButton 加图标位
        opt.icon = pBtn->icon();                                       // 20261102 ZJH 图标
        opt.iconSize = pBtn->iconSize();                               // 20261102 ZJH 图标大小
        nW += opt.iconSize.width() + 4;                                // 20261102 ZJH 图标与字的间隔
        nH = qMax(nH, opt.iconSize.height());                          // 20261102 ZJH 高取大的
    }
    opt.rect.setSize(QSize(nW, nH));                                   // 20261102 ZJH 内容区
    return pBtn->style()->sizeFromContents(QStyle::CT_PushButton, &opt, QSize(nW, nH), pBtn).width();   // 20261102 ZJH 交样式加边距与下限
}

// 20261102 ZJH P4-5 补：第 3 级挤紧省下的宽——与此刻挤没挤无关（都按「不挤」与「挤紧」两种样子现算），updateCompact 与 minimumSizeHint 共用
int TopBar::squeezeSaving() const {
    const QLayout* pLay = layout();   // 20261102 ZJH 顶栏的横排
    if (!pLay) return 0;              // 20261102 ZJH 防御：没有布局
    const bool bSqueezed = m_nCompact >= kSqueezeLevel;   // 20261102 ZJH 此刻挤着没有（挤着时产品名与「新建方案」藏着，按不挤的样子补回来）
    const bool bMergeNew = newSolutionWanted() && !m_lstSolutionLabels.isEmpty();   // 20261102 ZJH 「新建方案」能并进方案下拉（下拉露着才并）
    int nCount = 0;   // 20261102 ZJH 不挤时露面的项数
    for (int i = 0; i < pLay->count(); ++i) {   // 20261102 ZJH 逐项
        const QLayoutItem* pItem = pLay->itemAt(i);   // 20261102 ZJH 这一项
        if (pItem && !pItem->isEmpty()) ++nCount;     // 20261102 ZJH 露着的
    }
    if (bSqueezed) nCount += 1 + (bMergeNew ? 1 : 0);   // 20261102 ZJH 挤着：补回藏起的产品名（与「新建方案」）
    const int nTight = uiTokens().nSpace1;               // 20261102 ZJH 挤紧后的间隔
    int nSave = qMax(0, nCount - 1) * qMax(0, m_nSpacingWide - nTight);   // 20261102 ZJH ① 每个间隔省下的
    nSave += m_pTitle->sizeHint().width() + nTight;                       // 20261102 ZJH ② 产品名连同它的间隔
    if (bMergeNew) {   // 20261102 ZJH ③ 「新建方案」那颗（第 1 级已收成只有图标：按图标宽算，字宽在第 1 级里算过）
        int nNewW = m_pBtnNewSolution->sizeHint().width();   // 20261102 ZJH 此刻的宽（藏着也量得出）
        for (const Collapsible& c : m_vecCollapsible) {      // 20261102 ZJH 找它的登记
            if (c.pBtn == m_pBtnNewSolution && c.pBtn->text() == c.strName && !c.strName.isEmpty()) nNewW -= textSaving(c);   // 20261102 ZJH 此刻还带字：扣掉字宽
        }
        nSave += qMax(0, nNewW) + nTight;   // 20261102 ZJH 连同它的间隔
    }
    // 20261102 ZJH ④ 版本只写号：按样式算两种字的按钮宽（扁平按钮另有内边距与下限，只差字宽会估多）
    nSave += qMax(0, flatButtonW(m_pBtnVersion, m_strVersionFull) - flatButtonW(m_pBtnVersion, versionShort()));
    return nSave;   // 20261102 ZJH 交回
}

// 20261031 ZJH 顶栏能让到的最窄：各条省略到最短、能收的字全收
QSize TopBar::minimumSizeHint() const {
    QSize sz = QWidget::minimumSizeHint();   // 20261029 ZJH 此刻这一级的布局最小值（会让路的条按最短算）
    int nSave = 0;                           // 20261029 ZJH 还能收掉的字宽
    for (const Collapsible& c : m_vecCollapsible) {  // 20261031 ZJH 逐颗已登记的按钮
        if (c.nStage > m_nCompact && collapsibleShown(c)) nSave += textSaving(c);   // 20261029 ZJH 露面、还带着字的
    }
    if (m_nCompact < kSqueezeLevel) nSave += squeezeSaving();   // 20261102 ZJH P4-5 补：还没挤紧：第 3 级还能省的
    sz.setWidth(qMax(0, sz.width() - nSave));   // 20261029 ZJH 全收之后的宽
    return sz;   // 20261029 ZJH 交回顶栏能让到的最窄
}

// 20261031 ZJH 事件入口：布局重算后重选收字级别
bool TopBar::event(QEvent* pEvent) {
    const bool bHandled = QWidget::event(pEvent);   // 20261029 ZJH 先照常处理（LayoutRequest 到这里时布局已重算）
    if (pEvent->type() == QEvent::LayoutRequest) updateCompact();   // 20261029 ZJH 按钮显隐 / 条换字之后重选级别
    return bHandled;   // 20261029 ZJH 交回基类的处理结果
}

// 20261031 ZJH 宽度变了：重选收字级别
void TopBar::resizeEvent(QResizeEvent* pEvent) {
    QWidget::resizeEvent(pEvent);   // 20261029 ZJH 先照常处理
    updateCompact();                // 20261029 ZJH 宽度变了重选级别
}

// 20261031 ZJH 版本 chip 上的字
void TopBar::setVersionText(const QString& strText) {
    m_strVersionFull = strText;   // 20261102 ZJH P4-5 补：记下全文（挤紧时只写号）
    m_pBtnVersion->setText(m_nCompact >= kSqueezeLevel ? versionShort() : m_strVersionFull);  // 20261031 ZJH 写上版本字（20261102 ZJH 挤紧时只写号）
}

// 20261031 ZJH 用户 chip 写「角色 · 名字」，登录按钮的图标与名字随登录态换
void TopBar::setUser(const QString& strName, const QString& strRole, bool bLoggedIn) {
    m_pUserChip->setChipText(bLoggedIn ? QStringLiteral("%1 · %2").arg(strRole, strName) : strRole);   // 20261028 ZJH P3-c：ElidedChip 走 setChipText
    // 20261028 ZJH 评审 P3-bcd 重要 5：setChipText 会把全文挂成提示——排在它之后重设说明（同 setSolutionName 的手法）
    m_pUserChip->setToolTip(tr("当前用户与角色。操作员只能切方案、看结果、确认报警；进调机要工程师或管理员登录"));
    // 20261028 ZJH P3-c：登录 / 注销只留图标，名字进提示与无障碍名（原来按钮上写字）
    const QString strLoginName = bLoggedIn ? tr("注销") : tr("登录");  // 20261031 ZJH 按钮名字：已登录是注销，否则是登录
    m_pBtnLogin->setIcon(themedIcon(QString::fromLatin1(bLoggedIn ? icons::kLogout : icons::kLogin)));   // 20261028 ZJH 图标随登录态换：已登录 = 注销、没登录 = 登录
    m_pBtnLogin->setToolTip(strLoginName);   // 20261028 ZJH 名字进提示
    m_pBtnLogin->setAccessibleName(strLoginName);   // 20261028 ZJH 名字进无障碍名（读屏、用例按它找）
}

// 20261031 ZJH 方案名 chip 与悬停明细，配方下拉里有同名项就选中它
void TopBar::setSolutionName(const QString& strName, const QString& strTooltip) {
    m_pSolutionChip->setChipText(strName);     // 20261031 ZJH 方案名，窄了省略
    // 20260920 ZJH 这一句必须排在 setChipText **之后**：ElidedChip 会把全文挂成 tooltip（被省略后
    // 那是唯一能读到全文的地方），而方案 chip 的 tooltip 另有用处（插件加载明细），以这一句为准
    m_pSolutionChip->setToolTip(strTooltip);   // 20260907 ZJH U1-a Task 4：空串等价于清空 tooltip（QLabel 的既有行为），不需要额外判断
    // 20260914 ZJH M1-T2：方案名变了（换型换过来的），下拉也要跟上。若表里恰好有同名的一项就选中它——
    // 不用 setCurrentText（那会在找不到时把一个不在表里的字塞进去，看上去像是多了一份方案）
    if (m_pRecipeCombo) {
        const int nIdx = m_pRecipeCombo->findText(strName);  // 20261031 ZJH 按方案名找配方下拉里的项
        if (nIdx >= 0) {  // 20261031 ZJH 找到才选
            const QSignalBlocker block(m_pRecipeCombo);   // 程序化同步不当成用户换型
            m_pRecipeCombo->setCurrentIndex(nIdx);        // 20261031 ZJH 选中同名那一项
        }
    }
}

// 20261031 ZJH 「已保护」小标签：受保护才露，悬停说本次有没有解过锁
void TopBar::setProtectedMark(bool bProtected, bool bUnlocked) {
    if (!m_pProtectChip) return;  // 20261031 ZJH 小标签还没建：不动
    m_pProtectChip->setVisible(bProtected);  // 20261031 ZJH 受保护才露面
    if (!bProtected) return;                 // 20261031 ZJH 不受保护：藏起即可
    m_pProtectChip->setChipText(tr("（已保护）"));  // 20261031 ZJH 小标签文字
    // 20261011 ZJH 提示写在 setChipText 之后（ElidedChip 会把全文挂成提示）
    m_pProtectChip->setToolTip(bUnlocked ? tr("方案受口令保护；本次已输过口令，可以调机、改模板（换人、换到别的锁后要重输）")
                                         : tr("方案受口令保护：进调机态、改模板、生产态开模板设置、配方对比要先输口令"));
}

// 20261031 ZJH 「已保护」小标签此刻的文字，藏着交回空
QString TopBar::protectedMarkText() const {
    return (m_pProtectChip && !m_pProtectChip->isHidden()) ? m_pProtectChip->chipText() : QString();  // 20261031 ZJH 露着才交文字
}

// 20261031 ZJH 工位 chip 写「工位 · 触发模式」
void TopBar::setStation(const QString& strStation, const QString& strTriggerMode) {
    m_pStationChip->setChipText(QStringLiteral("%1 · %2").arg(strStation, strTriggerMode));  // 20261031 ZJH 窄了省略
}

// 20261031 ZJH 按产线运行时的状态摆运行态 chip 与启停按钮
void TopBar::setLineView(const LineViewState& view) {
    m_lineView = view;          // 20261015 ZJH 记下（换主题时 refreshRunChip 重摆要用）
    m_bHasLineView = true;      // 20261015 ZJH 之后按它摆
    refreshRunChip();           // 20261031 ZJH 重摆运行态 chip 与启停按钮
    refreshSingleVisible();     // 20261022 ZJH 界面 P1-d：有了产线显示，「单次」露面
}

// 20261022 ZJH 界面 P1-d：「单次」能不能按与悬停说明（见头文件）
void TopBar::setSingleRunState(bool bEnabled, const QString& strTip) {
    m_pBtnSingle->setEnabled(bEnabled);   // 20261022 ZJH 就绪、不忙、能控制才可按
    m_pBtnSingle->setToolTip(strTip);     // 20261022 ZJH 不能按时写为什么（同运行态菜单）
}

// 20261022 ZJH 界面 P1-d：有启停能力且设过产线显示才露面
void TopBar::refreshSingleVisible() {
    // 20261031 ZJH 「单次」露面：有启停能力且设过产线显示
    m_pBtnSingle->setVisible(m_bRunAvail && m_bHasLineView);
}

// 20261022 ZJH 界面 P1-b：报警徽标（见头文件）
void TopBar::setAlarmState(int nUnacked, bool bError) {
    if (m_nAlarmCount == nUnacked && m_bAlarmError == bError) return;   // 20261022 ZJH 没变：不重摆
    m_nAlarmCount = nUnacked;   // 20261022 ZJH 未确认条数
    m_bAlarmError = bError;     // 20261022 ZJH 有没有错误级
    // 20261031 ZJH 按新条数与级别重摆徽标
    refreshAlarmChip();
}

// 20261031 ZJH 报警徽标此刻的文字
QString TopBar::alarmChipText() const {
    return m_pAlarmChip->isVisibleTo(this) ? m_pAlarmChip->chipText() : QString();   // 20261022 ZJH 藏着交回空（相对顶栏判：顶栏自己没显示也照算）
}

// 20261031 ZJH 报警徽标部件（RunWindow 按它定位弹菜单）
QWidget* TopBar::alarmChipWidget() const {
    return m_pAlarmChip;  // 20261031 ZJH 交回徽标部件
}

// 20261031 ZJH 按未确认条数与级别摆报警徽标
void TopBar::refreshAlarmChip() {
    if (m_nAlarmCount <= 0) {             // 20261022 ZJH 没有未确认报警：藏起
        m_pAlarmChip->setVisible(false);  // 20261031 ZJH 藏起
        return;  // 20261031 ZJH 不再往下摆
    }
    const ThemeTokens& t = Theme::instance().tokens();  // 20261031 ZJH 颜色取主题令牌
    // 20261022 ZJH 错误级红、只有警告黄（与报警面板行色同一套文字色令牌）；本地样式表只追加 color（#chip 的其余属性照旧级联）
    // 20261028 ZJH P3-c（原型 A）：错误级整块红底白字（顶栏右半边最醒目的一块）；只有警告时琥珀字 + 琥珀描边。⚠ 字形换成图标
    if (m_bAlarmError) {
        // 20261028 ZJH 错误级：整块 NG 色底、彩底白字、加粗
        m_pAlarmChip->setStyleSheet(QStringLiteral("color: %1; background-color: %2; border-color: %2; font-weight: bold;").arg(t.colorOnAccent.name(), t.colorNg.name()));
        m_pAlarmChip->setChipIcon(QString::fromLatin1(icons::kAlarm), IconTone::OnAccent);   // 20261028 ZJH 图标也取彩底白
    } else {  // 20261031 ZJH 只有警告级
        // 20261028 ZJH 只有警告：警示字色 + 同色描边、加粗
        m_pAlarmChip->setStyleSheet(QStringLiteral("color: %1; border-color: %1; font-weight: bold;").arg(t.colorWarnText.name()));
        m_pAlarmChip->setChipIcon(QString::fromLatin1(icons::kAlarm), IconTone::Warn);       // 20261028 ZJH 图标取警示色
    }
    m_pAlarmChip->setChipText(tr("报警 %1").arg(m_nAlarmCount));   // 20261022 ZJH 「报警 3」（20261028 ZJH P3-c：去掉 ⚠，图标在左）
    m_pAlarmChip->setToolTip(tr("%1 条报警没确认：点这里查看并确认").arg(m_nAlarmCount));   // 20261022 ZJH 排在 setChipText 之后（它会挂自己的 tooltip）
    m_pAlarmChip->setVisible(true);  // 20261031 ZJH 露出来
}

// 20261031 ZJH 运行态 chip 此刻的全文
QString TopBar::runChipText() const {
    return m_pRunChip->chipText();   // 20261015 ZJH 全文（没被省略的那一份）
}

// 20261031 ZJH 运行态 chip 部件（RunWindow 按它定位弹菜单）
QWidget* TopBar::runChipWidget() const {
    return m_pRunChip;  // 20261031 ZJH 交回 chip 部件
}

// 20261031 ZJH 设运行态（没接产线显示时用），同步 chip 与启停按钮
void TopBar::setRunning(bool bRunning) {
    m_bRunning = bRunning;  // 20261031 ZJH 记下运行态
    refreshRunChip();   // 20260907 ZJH 同一个布尔驱动两处：运行态 chip 的圆点/文字，与「启动/停止」按钮的文字——单一数据源，不会两处说法不一致
}

// 20261031 ZJH 有没有启停能力：没有就把启停按钮与运行态 chip 一起藏起
void TopBar::setRunControlAvailable(bool bAvailable) {
    // 20260907 ZJH 隐藏而不是禁用：简报原话"隐藏启动按钮"——这不是"暂时不能点"的禁用态，是"这个场景压根不该有这个动作"
    // （比如某些只读查看器场景），禁用态的灰按钮反而会让人以为点了会有反应、只是暂时不给点
    m_pBtnRun->setVisible(bAvailable);
    m_bRunAvail = bAvailable;   // 20261022 ZJH 界面 P1-d：「单次」与启停按钮同显隐
    refreshSingleVisible();     // 20261031 ZJH 「单次」跟着重算显隐
    // 20260907 ZJH 评审修复轮 1 M6：运行态 chip 跟着一起隐藏——没有启停能力时 m_bRunning 永远停在构造时的
    // 缺省值 false（RunWindow::setRunControl 只在三个回调齐全时才调 setRunning），chip 会一直显示「已停止」，
    // 那是一句关于"当前有没有在跑"的断言，但压根没有装配器在背后驱动这套状态，这句断言无从谈起真假；索性
    // 跟启动按钮一起藏起来，不谎报一个无法验证的状态
    m_pRunChip->setVisible(bAvailable);
}

// 20261031 ZJH 把三态按钮摆成某一态的样子（只摆外观，不发信号）
void TopBar::setViewMode(StepGate::Mode mode) {
    // 20260914 ZJH 用户 09-14 反馈重做：一个按钮轮换三态。按钮上写的是**当前是什么态**——现场随时有人
    // 接手操作，他第一眼要回答的是"现在是什么情况"，而不是"我按下去会怎样"；后者写进 tooltip。
    // 本方法**只摆外观**，不发信号：状态由 RunWindow 裁决之后回头调它（预览要抢相机、可能切不成，
    // 所以"按了"与"切成了"必须分开）
    m_pBtnViewMode->setText(viewModeLabel(mode));
    m_pBtnViewMode->setToolTip(viewModeHint(mode));  // 20261031 ZJH 悬停写当前态与按下去会变成什么
    // 20261028 ZJH P3-c：图标随态换——实时 = 胶片（画面在走）、单帧 = 暂停、预览 = 眼睛（只看不检）
    const char* szViewIcon = (mode == StepGate::Mode::Step) ? icons::kPause : (mode == StepGate::Mode::Preview ? icons::kView : icons::kLive);
    // 20261028 ZJH 评审 P3-bcd 重要 3：图标色跟按钮语气走——实时普通按钮正文色、单帧主色底白、预览琥珀底深色（原来预览也白，压琥珀约 2:1）
    const IconTone toneView = mode == StepGate::Mode::Live ? IconTone::Text : (mode == StepGate::Mode::Preview ? IconTone::OnWarn : IconTone::OnAccent);
    m_pBtnViewMode->setIcon(themedIcon(QString::fromLatin1(szViewIcon), toneView));   // 20261028 ZJH 图标与图标色随态换
    // 20260907 ZJH 「下一帧」按钮：单帧态才有意义显示，其余态整个藏起来——不是禁用，同
    // setRunControlAvailable 隐藏启动按钮那处注释同一条道理，实时/预览态"下一帧"这个动作压根不该存在
    m_pBtnNextFrame->setVisible(mode == StepGate::Mode::Step);
    m_viewMode = mode;  // 20261031 ZJH 记下当前态
    refreshViewModeStyle();  // 20261031 ZJH 非常态高亮
}

// 20261031 ZJH 三态按钮上的字：当前是什么态
QString TopBar::viewModeLabel(StepGate::Mode mode) {
    switch (mode) {  // 20261031 ZJH 按态取字
    case StepGate::Mode::Live:    return tr("实时");  // 20261031 ZJH 实时
    case StepGate::Mode::Step:    return tr("单帧");  // 20261031 ZJH 单帧
    case StepGate::Mode::Preview: return tr("预览");  // 20261031 ZJH 预览
    }
    return tr("实时");   // 20260914 ZJH 堵 /W4 C4715，不用 default（新增枚举值仍要报警告）
}

// 20261031 ZJH 三态按钮的悬停说明：当前态与按下去变成什么
QString TopBar::viewModeHint(StepGate::Mode mode) {
    // 20260914 ZJH 每句话都写清**当前态是什么**加**按下去变成什么**。预览那一句必须把代价说出来：
    // 相机被从检测链上抢走、产线不出结果——那是会停产的动作，不能只写"自由出图"就完了
    switch (mode) {
    case StepGate::Mode::Live:  // 20261031 ZJH 实时态
        return tr("实时：每检测一次就刷新画面\n点一下 → 单帧（停在当前这一帧）");  // 20261031 ZJH 说明实时，并预告下一态是单帧
    case StepGate::Mode::Step:  // 20261031 ZJH 单帧态
        return tr("单帧：停在当前这一帧，按「下一帧」前进一条\n点一下 → 预览（相机自由出图，期间不检测）");  // 20261031 ZJH 说明单帧，并预告下一态是预览
    case StepGate::Mode::Preview:                       // 20261031 ZJH 预览态
        return tr("预览：相机脱离触发自由出图，期间不做检测、产线不出结果\n点一下 → 回到实时");        // 20261031 ZJH 说明预览的代价，并预告回到实时
    }
    return QString();  // 20261031 ZJH 新增枚举值没写说明时为空
}

// 20261031 ZJH 「下一帧」能不能按
void TopBar::setNextFrameEnabled(bool bEnabled) {
    m_pBtnNextFrame->setEnabled(bEnabled);  // 20261031 ZJH 写入可用性
}

// 20261031 ZJH 「模板设置」能不能按（只翻可用性，不藏）
void TopBar::setNodeSetupEnabled(bool bEnabled) {
    // 20260909 ZJH U1-d Task 6：只翻可用性，不动可见性——理由见头文件声明处（"没选中节点"是暂时不能点，
    // 不是这个动作不存在）。产线运行中同样可点：模板在调机图（静态工作图）上做，与产线跑不跑无关（设计 §5.3；20261111 ZJH S5：原来写的是设置窗口）
    m_pBtnNodeSetup->setEnabled(bEnabled);
}

// 20261031 ZJH 标题色：只追加字色一条，其余属性仍吃全局样式表
void TopBar::refreshTitleColor() {
    // 20260907 ZJH QSS 的 QLabel#title 规则已经给了 font-weight/font-size，这里本地样式表只追加 color 一条属性；
    // Qt 样式表按属性级联，widget 自己的样式表对同名属性优先级最高，未覆盖的属性仍然吃 app 级样式表——
    // 不会因为本地设了 color 就把 #title 规则的字号/加粗一并冲掉
    const ThemeTokens& t = Theme::instance().tokens();
    m_pTitle->setStyleSheet(QStringLiteral("color: %1;").arg(t.colorAccent.name()));  // 20261031 ZJH 标题用强调色
}

// 20261031 ZJH 运行态 chip 与启停按钮：设过产线显示按它摆，否则按运行布尔摆
void TopBar::refreshRunChip() {
    // 20261015 ZJH Q13a-T5：设过产线显示就照它摆——圆点按色调上色，文字带控制方后缀；启停按钮的字样 / 可用 / 提示也照它
    if (m_bHasLineView) {
        const ThemeTokens& tk = Theme::instance().tokens();  // 20261031 ZJH 颜色取主题令牌
        QString strColor;                                                                    // 20261015 ZJH 停着：不设（沿用 #chip 的次文字色）
        if (m_lineView.eTone == LineTone::Good) strColor = tk.colorOkText.name();            // 20261015 ZJH 运行中：绿
        else if (m_lineView.eTone == LineTone::Bad) strColor = tk.colorNgText.name();        // 20261015 ZJH 出错：红
        else if (m_lineView.eTone == LineTone::Busy) strColor = tk.colorWarnText.name();     // 20261015 ZJH 在做事：黄
        QString strLabel = m_lineView.strText;                                               // 20261015 ZJH 状态文字
        if (!m_lineView.strSuffix.isEmpty()) strLabel += QStringLiteral(" · ") + m_lineView.strSuffix;   // 20261015 ZJH 受控后缀
        // 20261015 ZJH 本地样式表只追加 color 一条（同 refreshTitleColor：#chip 规则的其余属性照旧级联）
        m_pRunChip->setStyleSheet(strColor.isEmpty() ? QString() : QStringLiteral("color: %1;").arg(strColor));
        // 20261028 ZJH P3-z（设计 §2 禁 ● ○ ✕ 当图标）：状态圆点字换成左边的状态图标，色调同字色（运行绿 / 出错红 / 忙琥珀 / 停着次要色）
        IconTone toneIcon = IconTone::Dim;                                                   // 20261028 ZJH 停着：次要色
        if (m_lineView.eTone == LineTone::Good) toneIcon = IconTone::Ok;                     // 20261028 ZJH 运行中：OK 绿
        else if (m_lineView.eTone == LineTone::Bad) toneIcon = IconTone::Ng;                 // 20261028 ZJH 出错：NG 红
        else if (m_lineView.eTone == LineTone::Busy) toneIcon = IconTone::Warn;              // 20261028 ZJH 在做事：琥珀
        m_pRunChip->setChipIcon(m_lineView.strIcon, toneIcon);                               // 20261028 ZJH 左边的状态图标
        // 20261022 ZJH 界面 P1-d：结尾带「▾」——原来它看着像个标签，没人知道点开有接管 / 复位 / 停机菜单
        // 20261028 ZJH P3-z：「▾」字换成右边的 chevron-down 图标（同样一眼看出点开有菜单），字里只剩状态与控制方
        m_pRunChip->setChipTrailingIcon(QString::fromLatin1(icons::kChevronDown));   // 20261028 ZJH 右边的下拉箭头（点开有产线菜单）
        m_pRunChip->setChipText(strLabel);                                           // 20261028 ZJH 字：状态 + 控制方后缀（不再夹圆点字与 ▾）
        m_pRunChip->setToolTip(m_lineView.strTooltip);                             // 20261015 ZJH 全文（排在 setChipText 之后：它会挂自己的 tooltip）
        m_pRunChip->setCursor(Qt::PointingHandCursor);                             // 20261015 ZJH 能点（弹菜单）
        m_pBtnRun->setText(m_lineView.strButton);                                  // 20261015 ZJH 启动 / 停止 / 复位
        m_pBtnRun->setEnabled(m_lineView.bButtonEnabled);  // 20261031 ZJH 能不能按
        m_pBtnRun->setToolTip(m_lineView.strButtonTip);    // 20261031 ZJH 悬停写为什么
        refreshRunButtonLook(m_lineView.eButtonCmd);                               // 20261028 ZJH P3-c：图标与语气跟着要发的命令
        return;  // 20261031 ZJH 产线显示这一支摆完
    }
    // 20260907 ZJH 只有圆点字符局部上色（简报原话"圆点字符颜色"），圆点后面的文字沿用 #chip 的默认次文字色——
    // 富文本 span 只包住圆点这一个字符，label 的其余文字走 QLabel 自身颜色（即 QSS #chip 的 color）
    const ThemeTokens& t = Theme::instance().tokens();
    const QString strLabel = m_bRunning ? tr("运行中") : tr("已停止");  // 20261031 ZJH 停着与在跑的两种字
    // 20261015 ZJH Q13a 评审 B-I7：ElidedChip 只认纯文字——在跑整段绿，停着沿用 #chip 的次文字色
    m_pRunChip->setStyleSheet(m_bRunning ? QStringLiteral("color: %1;").arg(t.colorOkText.name()) : QString());
    // 20261028 ZJH P3-z（设计 §2）：● / ○ 字换成左边的状态图标（在跑 circle-dot 绿、停着 circle 次要色），与接了产线视图时同一套
    m_pRunChip->setChipIcon(QString::fromLatin1(m_bRunning ? icons::kCircleDot : icons::kCircle), m_bRunning ? IconTone::Ok : IconTone::Dim);   // 20261028 ZJH 左边的状态图标
    m_pRunChip->setChipTrailingIcon(QString());   // 20261028 ZJH 没接产线视图：点了不弹菜单，不挂下拉箭头
    m_pRunChip->setChipText(strLabel);            // 20261028 ZJH 字只剩「运行中 / 已停止」
    // 20260907 ZJH 缺陷预防（沿用 S1-b 那版运行画面窗口类 updateRunButton 的既有设计教训）：按钮文字写"按下去会发生什么"，
    // 运行中就该显示「停止」；与运行态 chip 同一个 m_bRunning 驱动，不会出现按钮说停止、chip 说已停止的自相矛盾
    m_pBtnRun->setText(m_bRunning ? tr("停止") : tr("启动"));
    refreshRunButtonLook(m_bRunning ? vision::LineCommand::Stop : vision::LineCommand::StartContinuous);   // 20261028 ZJH P3-c
}

// 20261028 ZJH P3-c（审核 V7，原型 A）：启动绿实心、停止 / 停机 / 中止红实心，复位等其余命令普通按钮；图标同步
void TopBar::refreshRunButtonLook(vision::LineCommand eCmd) {
    using vision::LineCommand;   // 20261028 ZJH 下面直接写命令名
    const bool bGo = (eCmd == LineCommand::StartContinuous || eCmd == LineCommand::StartSingleJob);   // 20261028 ZJH 开跑
    const bool bStop = (eCmd == LineCommand::Stop || eCmd == LineCommand::Halt || eCmd == LineCommand::Abort);   // 20261028 ZJH 停
    setButtonTone(m_pBtnRun, bGo ? ButtonTone::Go : (bStop ? ButtonTone::Stop : ButtonTone::Normal));            // 20261028 ZJH 按钮语气：开跑 = 绿实心、停 = 红实心、其余普通
    const char* szIcon = bGo ? icons::kPlay : (bStop ? icons::kStop : icons::kRefresh);   // 20261028 ZJH 复位 = 刷新
    m_pBtnRun->setIcon(themedIcon(QString::fromLatin1(szIcon), (bGo || bStop) ? IconTone::OnAccent : IconTone::Text));   // 20261028 ZJH 图标：实心底上取彩底白，普通按钮取正文色
}

// 20261031 ZJH 主题按钮的图标：月亮是当前深色，太阳是当前浅色
void TopBar::refreshThemeGlyph() {
    // 20260907 ZJH 文字含义是"点了会切到哪种主题"还是"当前是哪种主题"，简报没有明说是哪一种；这里选"当前主题"
    // 的图形隐喻（月亮=当前深色、太阳=当前浅色，与很多系统的主题图标语义一致），随 Theme::changed 保持同步，
    // 不管这次切换是不是本按钮自己点出来的（比如以后有另一个设置入口也能切主题）
    const ThemeTokens& t = Theme::instance().tokens();
    // 20261028 ZJH P3-c：☾ / ☀ 字形换成月亮 / 太阳图标（只留图标，名字在提示里）
    makeIconOnly(m_pBtnTheme, t.kind == ThemeKind::Dark ? icons::kThemeDark : icons::kThemeLight, tr("切换深色 / 浅色主题"));
}

// 20261031 ZJH 记下配方表与当前项，重灌配方下拉
void TopBar::setRecipes(const QStringList& lstLabels, int nCurrentIndex) {
    m_lstRecipeLabels = lstLabels;     // 20261024 ZJH P2-a4：记下（切态 / 开关「＋ 新建配方…」时按它重灌）
    m_nRecipeCur = nCurrentIndex;      // 20261031 ZJH 当前开着的配方下标（-1 = 不在库）
    refillRecipeCombo();               // 20261031 ZJH 按记下的表重灌
}

// 20261031 ZJH 整表重灌配方下拉，选中当前项，按有没有下拉收起方案名 chip
void TopBar::refillRecipeCombo() {
    // 20260914 ZJH 整表重灌。QSignalBlocker 挡住的是 currentIndexChanged——本类订阅的是 activated
    // （程序化改动本来就不触发它），这里仍然挡一道：将来若有人把订阅改成 currentIndexChanged，
    // 这条防线还在，不会静默变成"刷新一次方案列表就换一次型"。那可是会停产线的
    const QSignalBlocker block(m_pRecipeCombo);
    m_pRecipeCombo->clear();  // 20261031 ZJH 清掉旧项
    m_pRecipeCombo->addItems(m_lstRecipeLabels);  // 20261031 ZJH 按记下的表加回各配方
    // 20261024 ZJH P2-a4：调机态且开着方案时末尾多一项「＋ 新建配方…」（生产态不露：新建配方是调机行为）
    if (m_bNewRecipeAvailable && m_bEditEntriesVisible && !m_lstRecipeLabels.isEmpty()) m_pRecipeCombo->addItem(themedIcon(QString::fromLatin1(icons::kAdd)), tr("新建配方…"));   // 20261028 ZJH P3-b2：「＋」字形换成图标
    // 20261015 ZJH Q13b 评审 A-M3 / B-M10：当前方案不在方案库里（-1）就不选任何一项、显示占位字——没有占位字时 QComboBox 往空表里加项会自动选中第 0 项，
    // 那就是「下拉显示乙、实际跑甲」（开机配方装不上退回空方案时必然出现）。不选靠的是构造时设的占位字（有占位字时加项不自动选），
    // 上面 clear() 已把当前项清成 -1，所以这里只在给了有效下标时选；变异实测再补一句 setCurrentIndex(-1) 是死代码，已删
    if (m_nRecipeCur >= 0 && m_nRecipeCur < m_lstRecipeLabels.size()) m_pRecipeCombo->setCurrentIndex(m_nRecipeCur);
    // 20260914 ZJH 只有一份方案时也显示：那时它虽然换不了型，却是"当前跑的是哪一份"的明确回答，
    // 而且用户新增第二份方案之后不必重启就能用。一份都没有才藏起来
    m_pRecipeCombo->setVisible(!m_lstRecipeLabels.isEmpty());
    // 20260914 ZJH 截图复核改的：下拉显示的就是方案名，旁边那个只读 chip 再写一遍同一个名字是纯噪音。
    // 有下拉时把 chip 收起来，没有下拉（方案库为空，比如 recipes 目录还没建）时它仍要说得出当前跑的是什么。
    // 插件加载明细那条 tooltip 一并挂到下拉上，免得收起 chip 之后那条信息就没处看了
    // 20261024 ZJH P2-a4：方案下拉也算「有下拉」
    m_pSolutionChip->setVisible(m_lstRecipeLabels.isEmpty() && m_lstSolutionLabels.isEmpty());
    if (!m_lstRecipeLabels.isEmpty() && !m_pSolutionChip->toolTip().isEmpty()) {  // 20261031 ZJH 有下拉且方案 chip 带着插件明细
        m_pRecipeCombo->setToolTip(tr("换型：选一份配方切过去\n%1").arg(m_pSolutionChip->toolTip()));  // 20261031 ZJH 把插件明细挂到配方下拉的悬停上
    }
}

// 20261031 ZJH 记下方案表与当前项，重灌方案下拉并重算相关按钮
void TopBar::setSolutions(const QStringList& lstLabels, int nCurrentIndex) {
    m_lstSolutionLabels = lstLabels;     // 20261024 ZJH 记下
    m_nSolutionCur = nCurrentIndex;         // 20261031 ZJH 当前开着的方案下标（-1 = 没打开）
    m_bHasRecipes = !lstLabels.isEmpty();   // 20260922 ZJH 方案库空不空（配方管理、新建方案按钮要用；见 syncRecipeManageVisible）；20261024 ZJH P2-a4：改由方案表定
    refillSolutionCombo();                  // 20261031 ZJH 重灌方案下拉
    syncRecipeManageVisible();              // 20261031 ZJH 配方管理与新建方案按钮的显隐
    m_pSolutionChip->setVisible(m_lstRecipeLabels.isEmpty() && m_lstSolutionLabels.isEmpty());   // 20261024 ZJH 有下拉就收起 chip
}

// 20261031 ZJH 整表重灌方案下拉，末尾加新建方案
void TopBar::refillSolutionCombo() {
    const QSignalBlocker block(m_pSolutionCombo);   // 20261024 ZJH 程序化重灌不发信号（同配方下拉）
    m_pSolutionCombo->clear();                      // 20261031 ZJH 清掉旧项
    m_pSolutionCombo->addItems(m_lstSolutionLabels);                // 20261031 ZJH 按记下的表加回各方案
    m_pSolutionCombo->addItem(themedIcon(QString::fromLatin1(icons::kAdd)), tr("新建方案…"));   // 20261024 ZJH 末尾：新建（权限闸在 RunWindow）（20261028 ZJH P3-b2：「＋」换图标）
    if (m_nSolutionCur >= 0 && m_nSolutionCur < m_lstSolutionLabels.size()) m_pSolutionCombo->setCurrentIndex(m_nSolutionCur);   // 20261024 ZJH 开着的那个（-1 = 占位字）
    m_pSolutionCombo->setVisible(!m_lstSolutionLabels.isEmpty());   // 20261024 ZJH 方案库空不摆（a2 的「新建方案…」按钮占这个位置）
}

// 20261031 ZJH 有没有「新建配方」入口，变了才重灌配方下拉
void TopBar::setNewRecipeAvailable(bool bAvailable) {
    if (m_bNewRecipeAvailable == bAvailable) return;   // 20261024 ZJH 没变：不重灌
    m_bNewRecipeAvailable = bAvailable;                // 20261031 ZJH 记下
    refillRecipeCombo();  // 20261031 ZJH 按新状态重灌配方下拉
}

// 20261031 ZJH 换型进行中禁掉两个下拉
void TopBar::setRecipeSwitchEnabled(bool bEnabled) {
    // 20260914 ZJH 换型进行中禁掉它：连点两下会让第二次换型撞进第一次的停机/装配中间
    m_pRecipeCombo->setEnabled(bEnabled);
    m_pSolutionCombo->setEnabled(bEnabled);   // 20261024 ZJH P2-a4 评审：换方案同样是换型，一起禁
}

// 20261031 ZJH 程序化同步生产 / 调机两段的按下态（不发信号）
void TopBar::setAppMode(bool bSetup) {
    // 20260914 ZJH 程序化同步两段的按下态。QSignalBlocker 挡住 toggled——虽然上面订阅的是 buttonClicked
    // （程序化 setChecked 本来就不触发它），这里仍然挡一道：将来若有人把订阅改成 toggled，这条防线还在，
    // 不会静默变成"界面同步自己时也发一条用户点击"。同 setViewMode 的既有双保险
    const QSignalBlocker blockRun(m_pBtnRunMode);
    const QSignalBlocker blockSetup(m_pBtnSetupMode);  // 20261031 ZJH 挡住「调机」段的信号
    m_pBtnRunMode->setChecked(!bSetup);                // 20261031 ZJH 生产态按下「生产」
    m_pBtnSetupMode->setChecked(bSetup);               // 20261031 ZJH 调机态按下「调机」
    refreshAppModeStyle();  // 20261031 ZJH 按下的那段换成主色
}

// 20261031 ZJH 有没有模板制作页，重算子页按钮显隐
void TopBar::setSetupPagesAvailable(bool bAvailable) {
    m_bSetupPagesAvail = bAvailable;  // 20261031 ZJH 记下
    syncSetupPageButtons();           // 20261031 ZJH 重算两段与「模板设置」的显隐
}

// 20261031 ZJH 记下当前调机子页号，重拨入口按下态
void TopBar::setSetupPage(int nPage) {
    m_nSetupPage = nPage;   // 20261028 ZJH P3-c：记下（入口点了但 RunWindow 没切时按它拨回）
    refreshPageChecks();    // 20261028 ZJH 按新页号重拨入口的按下态
}

// 20261028 ZJH 页面入口的按下态按当前页号重拨（程序化同步，不发信号）
void TopBar::refreshPageChecks() {
    if (!m_pBtnPageWork || !m_pBtnPageTpl) return;   // 20261028 ZJH 构造期还没建好
    // 20261102 ZJH 页号 → 入口（RunWindow::setSetupPage 的编号：0 工作台、1 模板制作、4 界面设计、6 设备）
    const QList<QPair<QPushButton*, int>> lst = {{m_pBtnPageWork, 0}, {m_pBtnPageTpl, 1}, {m_pBtnUiEdit, 4}, {m_pBtnDevice, 6}};
    for (const auto& pr : lst) {                     // 20261028 ZJH 逐个入口
        const QSignalBlocker block(pr.first);                      // 20261028 ZJH 程序化同步不发信号
        pr.first->setChecked(m_nSetupPage == pr.second);           // 20261028 ZJH 是当前页才按下
        // 20261028 ZJH 按下的那一段主色实心白字（QPushButton:checked 只换底色、不换字色，浅色主题下深字压主色读不清——同 refreshAppModeStyle）
        setButtonTone(pr.first, pr.first->isChecked() ? ButtonTone::Primary : ButtonTone::Normal);
    }
}

// 20261028 ZJH P3-c：分段组里按露面的按钮排「首 / 中 / 尾 / 独」——样式表按它去掉接缝处的圆角
void TopBar::syncSegments() {
    if (!m_pPageGroup) return;   // 20261028 ZJH 构造期还没建好：不动
    QList<QPushButton*> lstShown;   // 20261028 ZJH 露面的按钮（按摆放次序）
    for (QPushButton* pB : {m_pBtnPageWork, m_pBtnPageTpl, m_pBtnDevice, m_pBtnCalib, m_pBtnUiEdit})   // 20261102 ZJH 五个页面入口
        if (pB && !pB->isHidden()) lstShown << pB;                 // 20261028 ZJH 用 isHidden（自己藏没藏），窗口没显示前 isVisible 一律假
    for (int i = 0; i < lstShown.size(); ++i) {                    // 20261028 ZJH 逐个排位置
        // 20261028 ZJH 只有一颗 = 独；否则第一颗 = 首、最后一颗 = 尾、其余 = 中
        const QString strSeg = lstShown.size() == 1 ? QStringLiteral("only") : (i == 0 ? QStringLiteral("first") : (i == lstShown.size() - 1 ? QStringLiteral("last") : QStringLiteral("middle")));
        if (lstShown[i]->property("segment").toString() == strSeg) continue;   // 20261028 ZJH 没变不重摆
        lstShown[i]->setProperty("segment", strSeg);               // 20261028 ZJH 记下位置（样式表按它去掉接缝处的圆角）
        lstShown[i]->style()->unpolish(lstShown[i]);               // 20261028 ZJH 属性选择器要重新匹配
        lstShown[i]->style()->polish(lstShown[i]);                 // 20261028 ZJH 按新属性重新套样式表
    }
    m_pPageGroup->setVisible(!lstShown.isEmpty());                 // 20261028 ZJH 评审次要 10：一颗都不露时整组藏起（空容器也占一格间距）
}

// 20261031 ZJH 子页两段与「模板设置」的显隐：调机态且有模板制作页时两段取代「模板设置」
void TopBar::syncSetupPageButtons() {
    // 20261011 ZJH Q2c-T9：调机态 + 有模板制作页 → 两段露面、「模板设置」藏起（模板制作页取代它）；
    // 其余情况（生产态、无头 / 测试宿主没接页面）→ 两段藏、「模板设置」照 09-30 的规矩两态都在
    if (!m_pBtnPageWork || !m_pBtnPageTpl || !m_pBtnNodeSetup) return;   // 20261011 ZJH 构造期还没建好：不动
    const bool bPages = m_bSetupMode && m_bSetupPagesAvail;              // 20261031 ZJH 是否要露子页两段
    // 20261011 ZJH 先藏后露：先露的话「两段 + 模板设置」三颗同时可见的那一下，布局当场按它们算最小宽、把窗口撑宽，
    // 之后藏掉一颗窗口也不缩回（无边框全屏会被撑出屏幕；界面子进程用例 tplpage 实测 1600 → 1624）
    if (bPages) {
        m_pBtnNodeSetup->setVisible(false);  // 20261031 ZJH 藏「模板设置」
        m_pBtnPageWork->setVisible(true);    // 20261031 ZJH 露「工作台」
        m_pBtnPageTpl->setVisible(false);    // 20261103 ZJH U4（11-02 裁定）：模板在工作台上就地做，不再有「模板制作」页签（页本身留给向导等整页做）
    } else {  // 20261031 ZJH 生产态或没接模板制作页
        m_pBtnPageWork->setVisible(false);   // 20261031 ZJH 藏「工作台」
        m_pBtnPageTpl->setVisible(false);    // 20261031 ZJH 藏「模板制作」
        m_pBtnNodeSetup->setVisible(true);   // 20261031 ZJH 「模板设置」照常露
    }
    syncSegments();   // 20261028 ZJH P3-c：分段组里露面的变了，重排首尾
}

// 20261031 ZJH 调机入口的显隐：只在调机态露面（生产态误触会改到产线）
void TopBar::setEditEntriesVisible(bool bVisible) {
    // 20260914 ZJH M1-T1：Run 态"一个改参入口都没有"那条硬约束的**第一道**闸（设计 §3.3）。
    // 用 setVisible 而不是 setEnabled：禁用的按钮还看得见、还能被程序化 click()，而这条闸要挡的正是
    // "产线上误触"。第二道闸在各入口函数自己那里（再判一次 AppMode），两道都要——按钮不是唯一的入口，
    // 还有快捷键、右键菜单，以及将来某人新加的第三条路
    // 20260922 ZJH 窗口收敛第②步：编辑区已经常驻调机态，这颗按钮被 m_bEditFlowEntry 关掉了就一直不露面
    m_pBtnEditFlow->setVisible(bVisible && m_bEditFlowEntry);
    // 20260930 ZJH P2：「模板设置」不再跟着藏——用户 09-30 要求生产界面能直接改模板（09-08 的原始要求就是「生产可改」，
    // 09-14 M1-T1 把它一并收进了这道闸）。它照旧有权限门（「改参数」，操作员点了弹登录框），且只放开这一个入口：
    // 编辑流程、界面、标定、设备、配方管理仍然只在调机态露面
    m_pBtnUiEdit->setVisible(bVisible);   // 20260914 ZJH 改界面也是调机行为，生产态误触会把操作员正看着的画面拆掉
    m_pBtnCalib->setVisible(bVisible);    // 20260915 ZJH M5-T2：标定同理
    m_pBtnDevice->setVisible(bVisible);   // 20260929 ZJH M9 C4b：设备同理（改相机参数是调机行为）
    m_bSetupMode = bVisible;              // 20261011 ZJH Q2c-T9：调机态才有「工作台 | 模板制作」
    syncSetupPageButtons();               // 20261031 ZJH 重算子页两段与「模板设置」
    syncUndoVisible();                    // 20261025 ZJH P2-b：「↶ / ↷」只在调机态
    syncSegments();                       // 20261102 ZJH 界面 / 标定 / 设备跟着显隐，分段首尾重排
    // 20260922 ZJH 配方管理同理，而且更硬：增删配方不可逆——误删一份配方，那个型号要重新调机。
    // 可见性的第二个条件（方案库非空）在 setRecipes 里才确定，两处共用 syncRecipeManageVisible
    m_bEditEntriesVisible = bVisible;
    syncRecipeManageVisible();  // 20261031 ZJH 重算配方管理与新建方案按钮
    refillRecipeCombo();   // 20261024 ZJH P2-a4：「＋ 新建配方…」只在调机态露
}

// 20261031 ZJH 有没有撤销会话，重算撤销重做按钮的显隐
void TopBar::setUndoAvailable(bool bAvailable) {
    m_bUndoAvail = bAvailable;   // 20261025 ZJH 有没有方案会话
    syncUndoVisible();           // 20261031 ZJH 有会话且调机态才露
}

// 20261031 ZJH 撤销重做按钮的显隐：有会话且调机态
void TopBar::syncUndoVisible() {
    // 20261025 ZJH 用两个自己记的布尔量取与（同 syncRecipeManageVisible 的理由：别拿部件的 isVisible 当条件）
    if (m_pBtnUndo) m_pBtnUndo->setVisible(m_bUndoAvail && m_bSetupMode);
    if (m_pBtnRedo) m_pBtnRedo->setVisible(m_bUndoAvail && m_bSetupMode);  // 20261031 ZJH 重做与撤销同显隐
}

// 20261031 ZJH 撤销重做按钮能不能按，悬停写要撤 / 重做的是哪一步
void TopBar::setUndoState(bool bCanUndo, const QString& strUndoText, bool bCanRedo, const QString& strRedoText) {
    m_pBtnUndo->setEnabled(bCanUndo);  // 20261031 ZJH 有可撤的才能按
    // 20261025 ZJH 悬停写要撤的是哪一步（P2b-7）；快捷键跟着说
    m_pBtnUndo->setToolTip(bCanUndo ? tr("撤销：%1（Ctrl+Z）").arg(strUndoText) : tr("没有可撤销的操作"));
    m_pBtnRedo->setEnabled(bCanRedo);  // 20261031 ZJH 有可重做的才能按
    m_pBtnRedo->setToolTip(bCanRedo ? tr("重做：%1（Ctrl+Y）").arg(strRedoText) : tr("没有可重做的操作"));  // 20261031 ZJH 悬停写要重做的那一步与快捷键
}

// 20261031 ZJH 配方管理与新建方案按钮的显隐，只看自己记的布尔量、不看部件此刻显没显示
void TopBar::syncRecipeManageVisible() {
    // 20260922 ZJH 复审查出来的真缺陷：这里原本写的是
    //   setVisible(bVisible && m_pRecipeCombo && m_pRecipeCombo->isVisible())
    // ——**部件在窗口 show() 之前 isVisible() 一律为假**（它算的是"连同所有祖先都可见"），
    // 而 setEditEntriesVisible 在构造期就会被调一次，于是那一刻判出来是 false，
    // 此后除非有人再调一次 setEditEntriesVisible，按钮就再也不会出现。
    // 实测后果：整个配方管理功能压根点不开。
    // 改成用两个**自己记的**布尔量取与，与部件的显示状态无关，也不依赖两个 setter 谁先谁后
    if (m_pBtnRecipeManage) m_pBtnRecipeManage->setVisible(m_bEditEntriesVisible && m_bHasRecipes);
    // 20261024 ZJH P2-a2：「新建方案…」= 有入口且方案库空（两态都露：没有方案时生产态也无事可做，闸在 RunWindow 的权限）
    // 20261102 ZJH P4-1（用户 11-01 现场走查第 1 条「新建方案入口藏着」）：接上了方案库时调机态一直露（开着方案也露，原来只能从「方案 ▾」下拉里找）；
    // 生产态照旧只在「没打开方案且方案库空」时露
    if (m_pBtnNewSolution) {   // 20261102 ZJH 构造期还没建好时不动
        const bool bNoLibrary = m_bNewSolutionAvailable && !m_bHasRecipes;   // 20261102 ZJH 这台机器上还没有方案（两态都露）
        // 20261102 ZJH 调机态有方案库，或还没有方案；P4-5 补：顶栏挤紧（第 3 级）且方案下拉露着时并进下拉（末项就是「新建方案…」），自己那颗让开
        const bool bMerged = m_nCompact >= kSqueezeLevel && !m_lstSolutionLabels.isEmpty();   // 20261102 ZJH 并进下拉了
        m_pBtnNewSolution->setVisible(newSolutionWanted() && !bMerged);
        // 20261102 ZJH 悬停按场合说：还没有方案时说先建一个；已有方案时说新建是另起一个项目（新尺寸在「配方…」里另存）
        m_pBtnNewSolution->setToolTip(bNoLibrary ? tr("这台机器上还没有方案：定工位表（几个工位、检测还是对位、用哪几台相机）和第一个配方")
                                                 : tr("新建方案（另起一个项目）：定工位表和第一个配方；来新尺寸不用新建方案，在顶栏配方下拉里点「新建配方…」"));
    }
}

// 20261102 ZJH P4-1：接没接上方案库（见头文件）
void TopBar::setNewSolutionEntry(bool bEntry) {
    m_bNewSolutionEntry = bEntry;   // 20261102 ZJH 记下（与调机态取与）
    syncRecipeManageVisible();      // 20261102 ZJH 补齐结论
}

// 20261031 ZJH 有没有新建方案入口
void TopBar::setNewSolutionAvailable(bool bAvailable) {
    m_bNewSolutionAvailable = bAvailable;   // 20261024 ZJH 记下（与方案库空不空取与）
    syncRecipeManageVisible();              // 20261024 ZJH 补齐结论
}

// 20261031 ZJH 生产 / 调机两段：按下的那段钉成主色白字
void TopBar::refreshAppModeStyle() {
    // 20260914 ZJH 与 refreshViewModeStyle 同一套手法（[primary="true"] 是 U1-b Task 4 就有的 QSS 规则）：
    // QPushButton:checked 会把底色变成 colorPrimary，但文字色不跟着变，浅色主题下 colorText 压在
    // colorPrimary 这种饱和色块上对比度不够；primary 属性额外把文字钉成 colorOnAccent
    for (QPushButton* pBtn : {m_pBtnRunMode, m_pBtnSetupMode}) {
        pBtn->setProperty("primary", pBtn->isChecked());   // 未选中段显式 false，防上一次的属性残留
        pBtn->style()->unpolish(pBtn);                     // 20261031 ZJH 让属性选择器重新匹配
        pBtn->style()->polish(pBtn);                       // 20261031 ZJH 按新属性重新套样式表
        pBtn->update();  // 20261031 ZJH 重画
    }
}

// 20261031 ZJH 三态按钮的语气：预览琥珀、单帧主色、实时普通
void TopBar::refreshViewModeStyle() {
    // 20260907 ZJH 评审修复轮 1 M6 订正出处：[primary="true"] 是 U1-b Task 4 已有的 QSS 规则（Theme.cpp
    // buildStyleSheet，EditorToolBar「应用到运行」高亮态引入），本任务只是复用，不是新增。
    // 20260914 ZJH 三态轮换之后这里的判据变了：不再是"哪一段选中给哪一段"，而是**非常态才高亮**。
    // 实时是生产常态，天天如此，高亮它等于整条产线永远亮着一个色块，久了就没人看得见了；
    // 单帧与预览都是"现在不是正常在跑"的状态，尤其预览还停着产——让它们跳出来才有意义
    // 20260925 ZJH B4（Ruling B4）：两种非常态分开——**预览停检**用琥珀（现在不检测，最该被看见），
    // 单帧不停产，仍用主色；实时是常态，普通按钮
    ButtonTone tone = ButtonTone::Normal;
    if (m_viewMode == StepGate::Mode::Preview) tone = ButtonTone::Warn;  // 20261031 ZJH 预览停检：琥珀
    else if (m_viewMode != StepGate::Mode::Live) tone = ButtonTone::Primary;  // 20261031 ZJH 单帧：主色
    setButtonTone(m_pBtnViewMode, tone);  // 20261031 ZJH 套上语气
}

// 20260922 ZJH 见头文件。改完要重算一次可见性——本方法可能在 setEditEntriesVisible 之后才被调到，
// 只记标志不重算的话，这一轮按钮还亮着，要等下一次换态才消失
void TopBar::setEditFlowEntryVisible(bool bVisible) {
    if (m_bEditFlowEntry == bVisible) return;  // 20261031 ZJH 没变：不重算
    m_bEditFlowEntry = bVisible;               // 20261031 ZJH 记下
    if (m_pBtnEditFlow) m_pBtnEditFlow->setVisible(m_bEditEntriesVisible && m_bEditFlowEntry);  // 20261031 ZJH 按调机态与入口开关重算显隐
}

// 20261031 ZJH 事件过滤：点运行态 chip / 报警徽标报点击，吞掉下拉未展开时的滚轮
bool TopBar::eventFilter(QObject* pWatched, QEvent* pEvent) {
    // 20261015 ZJH Q13a-T5：点运行态 chip（左键松开）→ 交给 RunWindow 弹产线菜单（只在设过产线显示时）
    if (pWatched == m_pRunChip && pEvent->type() == QEvent::MouseButtonRelease && m_bHasLineView) {
        emit runChipClicked();  // 20261031 ZJH 报运行态 chip 被点
        return true;            // 20261031 ZJH 吞掉这次点击
    }
    // 20261022 ZJH 界面 P1-b：点报警徽标（左键松开）→ RunWindow 切到右栏报警页 / 弹小菜单
    if (pWatched == m_pAlarmChip && pEvent->type() == QEvent::MouseButtonRelease) {
        emit alarmChipClicked();  // 20261031 ZJH 报报警徽标被点
        return true;              // 20261031 ZJH 吞掉这次点击
    }
    // 20260925 ZJH 只拦配方下拉上的滚轮。展开后的列表是另一个部件（view），滚轮落在它上面，
    // 这里根本收不到，所以展开时照样能滚着挑；判一下 view 可见只是防某些样式把事件转回下拉本身
    // 20261024 ZJH P2-a4：方案下拉同样拦（换方案同样停线）
    auto* pCombo = qobject_cast<QComboBox*>(pWatched);
    // 20261031 ZJH 是两个下拉之一、是滚轮、且下拉没展开
    if ((pWatched == m_pRecipeCombo || pWatched == m_pSolutionCombo) && pCombo && pEvent->type() == QEvent::Wheel
        && !(pCombo->view() && pCombo->view()->isVisible())) {
        return true;   // 吞掉：不换项、不发 activated，也不往父控件冒泡（顶栏没有要滚的东西）
    }
    return QWidget::eventFilter(pWatched, pEvent);  // 20261031 ZJH 其余交给基类
}

}
