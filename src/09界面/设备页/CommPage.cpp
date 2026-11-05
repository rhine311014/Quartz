// 20261020 ZJH Q15b-P2 设备窗口「通讯」页（见头文件；设计 docs/superpowers/specs/2026-10-20-quartz-q15b-comm-page-design.md R3–R8、R11）
#include "CommPage.h"
#include "UiMetrics.h"   // 20261028 ZJH P3-i（审核 V10）：边距 / 间隔取刻度令牌
#include "ButtonTone.h"   // 20261028 ZJH P3-e：「删除」上危险语气
#include "Capability.h"   // 20261020 ZJH 「通讯设置」
#include "DotIcon.h"      // 20261020 ZJH 状态圆点
#include "IconNames.h"    // 20261028 ZJH P3-b：「添加插件实例」的加号图标名
#include "Icons.h"        // 20261028 ZJH P3-b：themedIcon
#include "PermGuard.h"    // 20261020 ZJH 权限
#include "Theme.h"        // 20261022 ZJH 界面 P1-e：消息条取主题的状态填充色
#include "ThemedStyle.h"  // 20261028 ZJH P3-e：提示行 / 页脚 / 段标题的颜色跟主题（行内样式切主题重设）
#include "ThemedWidgets.h"   // 20261028 ZJH P3-e：消息条换成统一的行内横幅
#include "WheelGuard.h"   // 20261020 ZJH 没焦点的编辑器不吃滚轮

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFileDialog>   // 20261020 ZJH Q15f 评审 B-I3：参数的「选目录 / 选文件」
#include <QFileInfo>
#include <QPointer>
#include <QRegularExpression>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSpinBox>
#include <QSplitter>
#include <QStyle>
#include <QTimer>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <limits>

namespace quartz::ui {

namespace {   // 20261020 ZJH 本文件私有

// 20261020 ZJH Q15f 评审 B-I3：选目录 / 选文件对话框从哪里开——把输入框里的 %名字% 按本进程的环境变量展开（找不到的原样），存在就从它开，否则从用户目录开
QString browseStartOf(const QString& strText) {
    QString strOut = strText;   // 20261020 ZJH 展开后的
    static const QRegularExpression s_reVar(QStringLiteral("%([^%]+)%"));   // 20261020 ZJH %名字%
    QRegularExpressionMatchIterator it = s_reVar.globalMatch(strText);   // 20261020 ZJH 逐个变量
    while (it.hasNext()) {      // 20261031 ZJH 输入里还有下一个变量就继续
        const QRegularExpressionMatch m = it.next();   // 20261020 ZJH 一个变量
        const QString strValue = qEnvironmentVariable(m.captured(1).toUtf8().constData());   // 20261020 ZJH 它的值
        if (!strValue.isEmpty()) strOut.replace(m.captured(0), strValue);   // 20261020 ZJH 有：换掉（没有：原样，下面判不存在）
    }
    const QFileInfo fi(strOut);   // 20261020 ZJH 看存不存在
    if (fi.isDir()) return fi.absoluteFilePath();   // 20261020 ZJH 是目录：从它开
    if (fi.exists() || fi.dir().exists()) return fi.dir().absolutePath();   // 20261020 ZJH 是文件 / 文件还没有但目录在：从所在目录开
    return QDir::homePath();   // 20261020 ZJH 都不在：用户目录
}

constexpr int kRoleKind = Qt::UserRole;          // 20261020 ZJH 左栏行：1 内置条目、2 实例
constexpr int kRoleId = Qt::UserRole + 1;        // 20261020 ZJH 左栏行：内置条目下标 / 实例编号
constexpr int kRoleText = Qt::UserRole + 2;      // 20261020 ZJH 左栏行：状态文字（用例读）
constexpr int kApplyDelayRunningMs = 1500;       // 20261020 ZJH 运行中的实例停手多久再生效（取舍 B-b）
constexpr int kApplyDelayStoppedMs = 300;        // 20261020 ZJH 停着的实例停手多久再存（评审 A-M6：数值框连点不逐步存盘、记审计；同相机即时参数的防抖）

// 20261020 ZJH 圆点颜色（信号本身的含义，不跟主题：同 IO 页的灯）
// 20261028 ZJH P3-e（审核 V8）：原来写死 GitHub 的绿 / Bootstrap 的红 / 灰，与全软件的状态色不是一套。改取令牌里给面板上的
// 小圆点、细线用的那一档（OK 文字色 / NG 文字色 / 次要字色）——含义不变，深浅两套都过对比度用例；切主题由页面订阅重画
QColor dotColor(CommDot e) {
    const ThemeTokens& t = Theme::instance().tokens();   // 20261028 ZJH 此刻的主题令牌
    if (e == CommDot::Running) return t.colorOkText;     // 20261020 ZJH 绿（20261028 ZJH 令牌）
    if (e == CommDot::Failed) return t.colorNgText;      // 20261020 ZJH 红（20261028 ZJH 令牌）
    return t.colorTextDim;                               // 20261020 ZJH 灰（20261028 ZJH 令牌）
}

// 20261020 ZJH 段标题条（照 MERLIC 的灰色标题条）
// 20261028 ZJH P3-e（原型 A 的段标题）：灰底白字的整条色块（#6e7681 那种，深色主题里比面板还亮）改成「次要色粗字 + 下沿 1 px 边框线」，
// 颜色跟主题（行内样式登记成按令牌生成，切主题重设）
QLabel* sectionBar(const QString& strTitle, QWidget* pParent) {
    auto* p = new QLabel(strTitle, pParent);   // 20261020 ZJH 一条
    bindThemedStyle(p, [](const ThemeTokens& t) {   // 20261028 ZJH 次要色粗字、下沿一条边框色细线、上下留白
        return QStringLiteral("color: %1; font-weight: bold; padding: 6px 0px 4px 0px; border-bottom: 1px solid %2;").arg(t.colorTextDim.name(), t.colorBorder.name());   // 20261028 ZJH 交回样式串（%1 次要字色、%2 边框色）
    });
    return p;   // 20261028 ZJH 交回（调用方摆进布局）
}

// 20261020 ZJH 编辑器挂上滚轮守卫（没焦点不吃滚轮，滚动区照常滚）
void guardWheel(QWidget* w) {
    w->setFocusPolicy(Qt::StrongFocus);  // 20261031 ZJH 能点击或 Tab 拿焦点，滚轮只给有焦点的
    w->installEventFilter(new WheelGuard(w));  // 20261031 ZJH 装滚轮守卫，随控件一起销毁
}

// 20261020 ZJH 换一个动态属性后让样式表重新求值
void repolish(QWidget* w) {
    w->style()->unpolish(w);  // 20261031 ZJH 先撤掉旧样式
    w->style()->polish(w);    // 20261031 ZJH 按新属性重新套样式
}

// 20261020 ZJH 单位后缀：插件写的「Hz」前面补一个空格（数值框里显示「2.5 Hz」，不是「2.5Hz」）
QString suffixShown(const QString& strSuffix) {
    if (strSuffix.isEmpty() || strSuffix.startsWith(QLatin1Char(' '))) return strSuffix;   // 20261020 ZJH 没有 / 已带空格
    return QLatin1Char(' ') + strSuffix;  // 20261031 ZJH 补一个空格再接后缀
}

// 20261020 ZJH 实数框的小数位：按步长的小数位（0.5 → 1、0.01 → 2），没写步长 3 位
int decimalsOf(double dStep) {
    if (dStep <= 0.0) return 3;   // 20261020 ZJH 没写步长
    const QString s = QString::number(dStep, 'f', 6);   // 20261020 ZJH 固定 6 位再去掉尾零
    const qsizetype nDot = s.indexOf(QLatin1Char('.'));  // 20261031 ZJH 小数点的位置
    int n = 0;   // 20261020 ZJH 有效小数位
    for (qsizetype i = s.size() - 1; i > nDot; --i) {    // 20261031 ZJH 从末位往前找第一个非零位，边界是小数点
        if (s[i] != QLatin1Char('0')) { n = static_cast<int>(i - nDot); break; }  // 20261031 ZJH 第一个非零位到小数点的距离即小数位
    }
    return std::max(1, n);   // 20261020 ZJH 整数步长也留 1 位
}

// 20261020 ZJH 一个 JSON 值的显示文字（枚举选项没标题时、插件没加载时的原样参数）
QString jsonShown(const QJsonValue& v) {
    if (v.isString()) return v.toString();  // 20261031 ZJH 字符串原样
    if (v.isBool()) return v.toBool() ? QStringLiteral("true") : QStringLiteral("false");  // 20261031 ZJH 布尔写 true / false
    if (v.isDouble()) return QString::number(v.toDouble(), 'g', 12);                       // 20261031 ZJH 数按 12 位有效数字写
    return QString();                       // 20261031 ZJH 缺或 null 显示空
}

// 20261020 ZJH 两份实例的配置一不一样（名字、访问等级、日志级别、参数）
bool sameConfig(const CommUiInstance& a, const CommUiInstance& b) {
    return a.strName == b.strName && a.nAccess == b.nAccess && a.strLogLevel == b.strLogLevel && a.objParams == b.objParams;  // 20261031 ZJH 运行态与开机启动不比
}

// 20261020 ZJH 把宿主那一份的配置项抄进 dst（运行态字段不动）
void copyConfig(CommUiInstance* pDst, const CommUiInstance& src) {
    pDst->strName = src.strName;  // 20261031 ZJH 名字
    pDst->nAccess = src.nAccess;  // 20261031 ZJH 访问等级
    pDst->strLogLevel = src.strLogLevel;  // 20261031 ZJH 日志级别
    pDst->objParams = src.objParams;      // 20261031 ZJH 用户参数整份
}

}   // namespace

// 20261031 ZJH 通讯页：左栏实例列表、右栏滚动区加固定底部、整页页脚，并接好计时器与信号
CommPage::CommPage(CommHooks hooks, QWidget* pParent) : QWidget(pParent), m_hooks(std::move(hooks)) {
    auto* pLay = new QVBoxLayout(this);   // 20261020 ZJH 整页：左右分栏 + 页脚
    auto* pSplit = new QSplitter(Qt::Horizontal, this);  // 20261031 ZJH 左右分栏，可拖
    // ---- 左栏 ----
    auto* pLeft = new QWidget(pSplit);                   // 20261031 ZJH 左栏容器
    auto* pLeftLay = new QVBoxLayout(pLeft);             // 20261031 ZJH 左栏竖排：标题行、提示、实例表、添加按钮
    auto* pHead = new QHBoxLayout();   // 20261020 ZJH 标题 + 刷新
    auto* pTitle = new QLabel(tr("插件实例"), pLeft);        // 20261031 ZJH 左栏标题
    pTitle->setStyleSheet(QStringLiteral("font-weight: bold;"));  // 20261031 ZJH 标题加粗
    pHead->addWidget(pTitle);          // 20261031 ZJH 标题靠左
    pHead->addStretch();               // 20261031 ZJH 弹簧把刷新按钮推到右边
    m_pBtnRescan = new QPushButton(tr("刷新"), pLeft);              // 20261031 ZJH 刷新按钮
    m_pBtnRescan->setToolTip(tr("再扫一遍插件目录（新放进 plugins/comm 的插件），刷新实例"));  // 20261031 ZJH 悬停说明刷新会再扫插件目录
    pHead->addWidget(m_pBtnRescan);         // 20261031 ZJH 刷新按钮靠右
    pLeftLay->addLayout(pHead);             // 20261031 ZJH 标题行放进左栏
    m_pLblConfigNote = new QLabel(pLeft);   // 20261020 ZJH 配置读坏过的提示（评审 B-I4）
    m_pLblConfigNote->setWordWrap(true);    // 20261031 ZJH 长提示折行
    bindThemedColor(m_pLblConfigNote, &ThemeTokens::colorWarnText);   // 20261028 ZJH P3-e：琥珀字取令牌（原写死 GitHub 琥珀），切主题跟着换
    m_pLblConfigNote->setVisible(false);    // 20261031 ZJH 缺省藏起，有提示才露
    pLeftLay->addWidget(m_pLblConfigNote);  // 20261031 ZJH 提示放在标题下面
    m_pList = new QTreeWidget(pLeft);   // 20261020 ZJH 三列：状态 / 编号 / 名称
    m_pList->setColumnCount(3);         // 20261031 ZJH 三列
    m_pList->setHeaderLabels({tr("状态"), tr("编号"), tr("名称")});  // 20261031 ZJH 表头文字
    m_pList->setRootIsDecorated(false);                        // 20261031 ZJH 不画展开箭头，表是平的
    m_pList->setSelectionMode(QAbstractItemView::SingleSelection);       // 20261031 ZJH 只能选一行
    m_pList->setContextMenuPolicy(Qt::CustomContextMenu);                // 20261031 ZJH 右键菜单由页自己弹
    m_pList->header()->setSectionResizeMode(QHeaderView::Interactive);   // 20261020 ZJH 不用按内容算列宽（记忆：自动列宽 O(n²)）
    m_pList->setColumnWidth(0, 52);  // 20261031 ZJH 状态列宽
    m_pList->setColumnWidth(1, 52);  // 20261031 ZJH 编号列宽
    pLeftLay->addWidget(m_pList, 1);         // 20261031 ZJH 实例表吃满左栏剩余高度
    m_pBtnAdd = new QPushButton(tr("添加插件实例"), pLeft);                    // 20261028 ZJH P3-b：字里去掉了 ＋
    m_pBtnAdd->setIcon(themedIcon(QString::fromLatin1(icons::kAdd)));          // 20261028 ZJH P3-b：加号图标（原字前的 ＋）
    auto* pAddMenu = new QMenu(m_pBtnAdd);   // 20261020 ZJH 弹出插件清单（每次弹出前现取）
    pAddMenu->setToolTipsVisible(true);      // 20261031 ZJH 菜单项的悬停说明要能显示
    m_pBtnAdd->setMenu(pAddMenu);            // 20261031 ZJH 按钮点开就是这个菜单
    pLeftLay->addWidget(m_pBtnAdd);          // 20261031 ZJH 添加按钮放在左栏底部
    // ---- 右栏：滚动区（参数段）+ 固定在底部的消息条、提示、按钮、日志（照 MERLIC，评审 B-I2）----
    auto* pRight = new QWidget(pSplit);      // 20261031 ZJH 右栏容器
    auto* pRightLay = new QVBoxLayout(pRight);  // 20261031 ZJH 右栏竖排：滚动区在上，底部区在下
    pRightLay->setContentsMargins(0, 0, 0, 0);  // 20261031 ZJH 不留边
    m_pScroll = new QScrollArea(pRight);        // 20261031 ZJH 参数段放在滚动区里
    m_pScroll->setWidgetResizable(true);        // 20261031 ZJH 内容随滚动区宽度伸缩
    m_pRightInner = new QWidget();              // 20261031 ZJH 占位内容，之后由右栏重建换掉
    m_pScroll->setWidget(m_pRightInner);        // 20261031 ZJH 先装上占位内容
    pRightLay->addWidget(m_pScroll, 1);         // 20261031 ZJH 滚动区吃满右栏剩余高度
    m_pBottom = new QWidget(pRight);            // 20261031 ZJH 固定在底部的区，只有实例才露
    auto* pBottomLay = new QVBoxLayout(m_pBottom);  // 20261031 ZJH 底部区竖排：消息条、提示、按钮、日志
    pBottomLay->setContentsMargins(0, 0, 0, 0);     // 20261031 ZJH 不留边
    m_pBanner = new InlineBanner(m_pBottom);   // 20261020 ZJH 消息条（20261028 ZJH P3-e：统一的行内横幅，没字自己藏起）
    pBottomLay->addWidget(m_pBanner);            // 20261028 ZJH 消息条摆进底部区
    m_pLblRunningHint = new QLabel(m_pBottom);   // 20261020 ZJH 提示行
    m_pLblRunningHint->setWordWrap(true);        // 20261031 ZJH 长提示折行
    m_pLblRunningHint->setVisible(false);        // 20261031 ZJH 缺省藏起，有提示才露
    pBottomLay->addWidget(m_pLblRunningHint);    // 20261031 ZJH 提示行放在消息条下面
    auto* pBtns = new QHBoxLayout();             // 20261031 ZJH 按钮横排
    m_pBtnStart = new QPushButton(tr("启动"), m_pBottom);  // 20261031 ZJH 启动按钮
    m_pBtnStop = new QPushButton(tr("停止"), m_pBottom);   // 20261031 ZJH 停止按钮
    m_pBtnRemove = new QPushButton(tr("删除"), m_pBottom);  // 20261031 ZJH 删除按钮
    setButtonTone(m_pBtnRemove, ButtonTone::Danger);   // 20261028 ZJH P3-e（审核 V9）：删除实例不可轻点——红描边红字
    m_pBtnStart->setToolTip(tr("起这个实例，开机也起"));         // 20261031 ZJH 悬停说明启动会记开机启动
    m_pBtnStop->setToolTip(tr("停这个实例，开机不起"));          // 20261031 ZJH 悬停说明停止会清开机启动
    pBtns->addWidget(m_pBtnStart);                     // 20261031 ZJH 启动靠左
    pBtns->addWidget(m_pBtnStop);                      // 20261031 ZJH 停止挨着启动
    pBtns->addStretch();  // 20261031 ZJH 弹簧把删除推到右边，离开启停
    pBtns->addWidget(m_pBtnRemove);                    // 20261031 ZJH 删除靠右
    pBottomLay->addLayout(pBtns);                      // 20261031 ZJH 按钮行放进底部区
    pBottomLay->addWidget(new QLabel(tr("实例日志（最近 200 条）"), m_pBottom));  // 20261031 ZJH 日志框的标题
    m_pLog = new QPlainTextEdit(m_pBottom);   // 20261020 ZJH 实例日志
    m_pLog->setReadOnly(true);                // 20261031 ZJH 只读
    m_pLog->setMaximumBlockCount(200);        // 20261031 ZJH 最多留 200 行，旧的自动丢
    m_pLog->setFixedHeight(130);              // 20261031 ZJH 固定高度
    pBottomLay->addWidget(m_pLog);            // 20261031 ZJH 日志框放在最下面
    m_pBottom->setVisible(false);             // 20261031 ZJH 缺省藏起，选中实例才露
    pRightLay->addWidget(m_pBottom);          // 20261031 ZJH 底部区放在滚动区下面
    pSplit->addWidget(pLeft);                 // 20261031 ZJH 左栏进分栏
    pSplit->addWidget(pRight);                // 20261031 ZJH 右栏进分栏
    pSplit->setStretchFactor(0, 0);           // 20261031 ZJH 拉宽窗口时左栏不伸
    pSplit->setStretchFactor(1, 1);           // 20261031 ZJH 多出的宽度都给右栏
    pSplit->setSizes({320, 900});             // 20261031 ZJH 初始宽度：左 320，右 900
    pLay->addWidget(pSplit, 1);        // 20261031 ZJH 分栏吃满整页剩余高度
    m_pLblStatus = new QLabel(this);   // 20261020 ZJH 页脚
    m_pLblStatus->setWordWrap(true);   // 20261031 ZJH 长提示折行
    pLay->addWidget(m_pLblStatus);     // 20261031 ZJH 页脚放在最下面
    // ---- 计时器 ----
    m_pApplyTimer = new QTimer(this);   // 20261020 ZJH 停手再生效（间隔按运行状态定）
    m_pApplyTimer->setSingleShot(true);  // 20261031 ZJH 只走一次，连着改会被重新计时
    connect(m_pApplyTimer, &QTimer::timeout, this, &CommPage::applyNow);  // 20261031 ZJH 到点就把等着的改动交给宿主
    m_pTickTimer = new QTimer(this);    // 20261020 ZJH 页可见时 1 s 刷一次计数（取舍 B-i）
    m_pTickTimer->setInterval(1000);    // 20261031 ZJH 1 秒一跳
    // 20261031 ZJH 每跳刷左栏状态，右栏按选中种类刷
    connect(m_pTickTimer, &QTimer::timeout, this, [this] {
        refreshListStates();            // 20261031 ZJH 左栏圆点与计数
        if (m_eKind == Kind::Builtin) rebuildRight();   // 20261020 ZJH 内置条目的连接状态跟着（评审 A：原来选中后就不刷）
        else refreshInstanceStatus();                   // 20261031 ZJH 实例：刷状态行与按钮
    });
    // ---- 信号 ----
    connect(m_pList, &QTreeWidget::itemSelectionChanged, this, &CommPage::onSelectionChanged);  // 20261031 ZJH 换选中：交掉上一个的改动并重建右栏
    connect(m_pList, &QTreeWidget::customContextMenuRequested, this, &CommPage::showListMenu);  // 20261031 ZJH 右键：弹实例菜单
    connect(pAddMenu, &QMenu::aboutToShow, this, &CommPage::fillAddMenu);                       // 20261031 ZJH 菜单弹出前现取插件清单
    connect(m_pBtnStart, &QPushButton::clicked, this, &CommPage::onStart);                      // 20261031 ZJH 点启动
    connect(m_pBtnStop, &QPushButton::clicked, this, &CommPage::onStop);                        // 20261031 ZJH 点停止
    connect(m_pBtnRemove, &QPushButton::clicked, this, [this] { onRemove(true); });             // 20261031 ZJH 点删除：要弹确认框
    // 20261031 ZJH 点刷新：查权限、交改动、再扫插件目录、整页刷新
    connect(m_pBtnRescan, &QPushButton::clicked, this, [this] {
        // 20261020 ZJH 再扫会加载新的 DLL：要「通讯设置」权限（评审 A）
        if (!canEdit()) {  // 20261031 ZJH 没权限：不扫
            setStatus(tr("没有「通讯设置」权限：没刷新"), true);          // 20261031 ZJH 页脚报没权限
            return;
        }
        flushPending();                                     // 20261020 ZJH 先交改动
        if (m_hooks.fnRescan) m_hooks.fnRescan();           // 20261020 ZJH 再扫插件目录
        refresh();  // 20261031 ZJH 整页按宿主现况刷
        setStatus(tr("已刷新"), false);                        // 20261031 ZJH 页脚报已刷新
    });
    // 20261028 ZJH P3-e：圆点、内置条目灰字、参数行图标是按令牌现画的（不是样式表），切主题当场按新令牌重画（原来要等下一拍刷新）
    connect(&Theme::instance(), &Theme::changed, this, [this] {
        refreshListStates();                                  // 20261028 ZJH 左栏圆点与灰字
        if (m_eKind == Kind::Instance) {                      // 20261028 ZJH 右栏是实例：状态行圆点、参数行图标
            refreshInstanceStatus();                          // 20261028 ZJH 状态行圆点按新令牌重画
            applyValidationVisuals();                         // 20261028 ZJH 参数行的校验图标按新令牌重画
        }
    });
    rebuildList();  // 20261031 ZJH 首次建左栏
    rebuildRight();  // 20261031 ZJH 首次建右栏
}

// ===========================================================================
// 刷新与宿主推送
// ===========================================================================
void CommPage::refresh() {
    flushPending();   // 20261020 ZJH 先交掉防抖中的改动
    rebuildList();    // 20261031 ZJH 左栏按宿主重建，选回原来那一项
    rebuildRight();                        // 20261031 ZJH 右栏按选中重建
    m_pBtnAdd->setEnabled(canEdit());      // 20261020 ZJH 没权限不能加
    m_pBtnRescan->setEnabled(canEdit());   // 20261020 ZJH 没权限不能再扫
}

// 20261031 ZJH 宿主推送实例变了：刷左栏与状态，没在编辑时右栏跟上
void CommPage::onInstancesChanged() {
    if (!isVisible()) return;       // 20261020 ZJH Q15b 评审 A-M12：页看不见不刷（切进来时 setActive 整页刷）
    const Kind eBefore = m_eKind;   // 20261020 ZJH 刷列表之前选中的是什么
    refreshListStates();            // 20261020 ZJH 列表跟上（增删、改名、状态；选中的实例没了 rebuildList 会置「没选」）
    // 20261020 ZJH Q15b 评审 A-M1 / B-I5：选中的实例被别处删了：右栏重建（不留着一个已经不存在的实例）
    if (eBefore == Kind::Instance && m_eKind != Kind::Instance) {
        m_bDirty = false;         // 20261031 ZJH 选中的没了：等着的改动作废
        m_bEditInSetup = false;   // 20261025 ZJH P2-b3b：等着的改动作废了
        m_pApplyTimer->stop();    // 20261031 ZJH 防抖定时器停掉
        deferRebuildRight();      // 20261031 ZJH 推迟一拍重建右栏
        return;                   // 20261031 ZJH 不往下走
    }
    if (m_eKind != Kind::Instance) return;   // 20261020 ZJH 右栏不是实例：不用管
    CommUiInstance now;   // 20261020 ZJH 宿主此刻的样子
    if (!currentInstance(&now)) return;      // 20261031 ZJH 宿主那边没有了：不刷
    refreshInstanceStatus();   // 20261020 ZJH 状态、按钮
    // 20261020 ZJH 配置被别处改了，而这边没有正在编辑的：编辑器跟上（有等着生效的改动、或焦点在右栏里，都不动：免得冲掉）
    QWidget* pFocus = QApplication::focusWidget();   // 20261020 ZJH 此刻的焦点
    // 20261031 ZJH 正在编辑：有等着的、定时器在走、有错，或焦点在右栏里
    const bool bEditing = m_bDirty || m_pApplyTimer->isActive() || m_valid.hasError() || (pFocus && m_pRightInner && m_pRightInner->isAncestorOf(pFocus));
    if (!sameConfig(now, m_cur) && !bEditing) deferRebuildRight();  // 20261031 ZJH 配置被别处改了且没在编辑：右栏按宿主重建
}

// 20261031 ZJH 宿主推送某实例日志多了
void CommPage::onLogChanged(int nId) {
    if (isVisible() && m_eKind == Kind::Instance && nId == m_nSelId) refreshLog();   // 20261020 ZJH 只刷选中的那个；页看不见不刷（评审 A-M12）
}

// 20261031 ZJH 把右栏里有焦点的编辑器的字交掉
void CommPage::commitFocusedEditor() {
    // 20261020 ZJH 有焦点、打过字没交的编辑框：清焦点会同步发 editingFinished / 数值框交值
    QWidget* pFocus = QApplication::focusWidget();  // 20261031 ZJH 此刻的焦点控件
    if (pFocus && m_pRightInner && m_pRightInner->isAncestorOf(pFocus)) pFocus->clearFocus();  // 20261031 ZJH 焦点在右栏里才清，清焦点会触发交值
}

// 20261031 ZJH 把防抖中的改动当场交掉
void CommPage::flushPending() {
    commitFocusedEditor();      // 20261020 ZJH 先让打了没交的字交
    if (m_bDirty) applyNow();   // 20261020 ZJH 等着生效的改动当场交
}

// 20261031 ZJH 页看得见与看不见时的切换
void CommPage::setActive(bool bOn) {
    if (bOn) {                   // 20261031 ZJH 看得见了
        refresh();               // 20261020 ZJH 切进来：按宿主现况刷
        m_pTickTimer->start();   // 20261020 ZJH 1 s 刷计数
        return;                  // 20261031 ZJH 刷完就结束
    }
    m_pTickTimer->stop();   // 20261020 ZJH 看不见：停刷
    flushPending();         // 20261020 ZJH 交掉改动
}

// ===========================================================================
// 左栏
// ===========================================================================
// 20261031 ZJH 配置读坏过的提示，没有就藏起
void CommPage::refreshConfigNote() {
    const QString strNote = m_hooks.fnConfigNote ? m_hooks.fnConfigNote() : QString();   // 20261020 ZJH 读坏过的提示
    m_pLblConfigNote->setText(strNote);  // 20261031 ZJH 写提示文字
    m_pLblConfigNote->setVisible(!strNote.isEmpty());  // 20261031 ZJH 没提示就藏起
}

// 20261031 ZJH 左栏整表重建：表顶内置条目、下面实例，选回原来那一项
void CommPage::rebuildList() {
    const QSignalBlocker blocker(m_pList);   // 20261020 ZJH 重建时不触发换选中
    m_pList->clear();                        // 20261031 ZJH 清空旧行
    const qreal dDpr = devicePixelRatioF();  // 20261020 ZJH 圆点按屏幕倍率画
    QTreeWidgetItem* pSel = nullptr;         // 20261020 ZJH 要选回的那一行
    // 20261020 ZJH 内置条目（灰字、斜体：只读）
    const QVector<CommUiBuiltin> vecBuiltins = m_hooks.fnBuiltins ? m_hooks.fnBuiltins() : QVector<CommUiBuiltin>();  // 20261031 ZJH 宿主的内置条目
    for (int i = 0; i < vecBuiltins.size(); ++i) {                    // 20261031 ZJH 逐个内置条目建一行，i 是条目下标
        const CommStatusView v = commBuiltinStatus(vecBuiltins[i]);   // 20261020 ZJH 状态
        auto* pItem = new QTreeWidgetItem(m_pList);                   // 20261031 ZJH 新行挂到表上
        pItem->setIcon(0, dotIcon(dotColor(v.eDot), dDpr));           // 20261031 ZJH 状态圆点
        pItem->setToolTip(0, v.strText);  // 20261031 ZJH 状态列悬停写状态文字
        pItem->setText(2, vecBuiltins[i].strTitle);                   // 20261031 ZJH 名称列写条目名
        pItem->setToolTip(2, tr("内置：配置在本机的配置文件里，这里只看状态"));            // 20261031 ZJH 名称列悬停说明只读
        QFont f = pItem->font(2);         // 20261031 ZJH 取名称列字体
        f.setItalic(true);                // 20261031 ZJH 改斜体，表示只读
        pItem->setFont(2, f);             // 20261031 ZJH 写回斜体
        pItem->setForeground(2, Theme::instance().tokens().colorTextDim);   // 20261020 ZJH 灰字（评审 B：设计说的灰字；20261028 ZJH P3-e：取令牌次要字色，原写死 GitHub 灰）
        pItem->setData(0, kRoleKind, 1);  // 20261031 ZJH 行种类：内置条目
        pItem->setData(0, kRoleId, i);    // 20261031 ZJH 行编号：条目下标
        pItem->setData(0, kRoleText, v.strText);  // 20261031 ZJH 状态文字存进数据角色，用例读
        if (m_eKind == Kind::Builtin && m_nSelBuiltin == i) pSel = pItem;  // 20261031 ZJH 原来选中的就是它：记下要选回
    }
    // 20261020 ZJH 实例（按编号）
    const QVector<CommUiInstance> vecInst = m_hooks.fnInstances ? m_hooks.fnInstances() : QVector<CommUiInstance>();  // 20261031 ZJH 宿主的实例表，按编号排
    for (const CommUiInstance& inst : vecInst) {       // 20261031 ZJH 逐个实例建一行
        const CommStatusView v = commStatusOf(inst);   // 20261020 ZJH 状态
        auto* pItem = new QTreeWidgetItem(m_pList);    // 20261031 ZJH 新行挂到表上
        pItem->setIcon(0, dotIcon(dotColor(v.eDot), dDpr));  // 20261031 ZJH 状态圆点
        pItem->setToolTip(0, v.strTip.isEmpty() ? v.strText : v.strText + QLatin1Char('\n') + v.strTip);  // 20261031 ZJH 悬停先写状态，再写悬停说明
        pItem->setText(1, QString::number(inst.nId));        // 20261031 ZJH 编号列
        pItem->setText(2, inst.strName);                     // 20261031 ZJH 名称列写实例名
        pItem->setToolTip(2, tr("插件 %1\n右键：启动 / 停止 / 删除").arg(inst.strPlugin));   // 20261020 ZJH Q15b 评审 B-M3：右键菜单在界面上看不出来
        pItem->setData(0, kRoleKind, 2);                     // 20261031 ZJH 行种类：实例
        pItem->setData(0, kRoleId, inst.nId);                // 20261031 ZJH 行编号：实例编号
        pItem->setData(0, kRoleText, v.strText);             // 20261031 ZJH 状态文字存进数据角色，用例读
        if (m_eKind == Kind::Instance && m_nSelId == inst.nId) pSel = pItem;  // 20261031 ZJH 原来选中的就是它：记下要选回
    }
    // 20261020 ZJH 选回原来那一项；没了就什么都不选
    if (pSel) m_pList->setCurrentItem(pSel);  // 20261031 ZJH 有要选回的：选中它，信号已挡住
    else m_eKind = Kind::None;                // 20261031 ZJH 原来那一项没了：置没选
    refreshConfigNote();   // 20261020 ZJH 读坏的提示跟着（第一次存盘之后就没了）
}

// 20261031 ZJH 左栏原地刷新状态与名字，行的集合变了就整表重建
void CommPage::refreshListStates() {
    // 20261020 ZJH 行的集合变了（增删、内置条目数）：整表重建；没变就原地改图标、文字
    const QVector<CommUiBuiltin> vecBuiltins = m_hooks.fnBuiltins ? m_hooks.fnBuiltins() : QVector<CommUiBuiltin>();  // 20261031 ZJH 宿主的内置条目
    const QVector<CommUiInstance> vecInst = m_hooks.fnInstances ? m_hooks.fnInstances() : QVector<CommUiInstance>();  // 20261031 ZJH 宿主的实例表
    if (m_pList->topLevelItemCount() != vecBuiltins.size() + vecInst.size()) {  // 20261031 ZJH 总行数对不上：整表重建
        rebuildList();  // 20261031 ZJH 整表重建
        return;         // 20261031 ZJH 重建完就结束
    }
    const qreal dDpr = devicePixelRatioF();                        // 20261031 ZJH 圆点按屏幕倍率画
    for (int i = 0; i < vecInst.size(); ++i) {                     // 20261031 ZJH 逐个实例行原地刷
        QTreeWidgetItem* pItem = m_pList->topLevelItem(static_cast<int>(vecBuiltins.size()) + i);   // 20261020 ZJH 实例行在内置条目之后
        if (pItem->data(0, kRoleId).toInt() != vecInst[i].nId) {   // 20261020 ZJH 编号对不上（换了一个）：整表重建
            rebuildList();  // 20261031 ZJH 整表重建
            return;         // 20261031 ZJH 重建完就结束
        }
        const CommStatusView v = commStatusOf(vecInst[i]);  // 20261031 ZJH 实例的状态
        pItem->setIcon(0, dotIcon(dotColor(v.eDot), dDpr));  // 20261031 ZJH 状态圆点
        pItem->setToolTip(0, v.strTip.isEmpty() ? v.strText : v.strText + QLatin1Char('\n') + v.strTip);  // 20261031 ZJH 悬停先写状态，再写悬停说明
        pItem->setText(2, vecInst[i].strName);    // 20261031 ZJH 名称列跟上改名
        pItem->setData(0, kRoleText, v.strText);  // 20261031 ZJH 状态文字存进数据角色，用例读
    }
    for (int i = 0; i < vecBuiltins.size(); ++i) {  // 20261031 ZJH 表顶的内置条目逐行刷，行序与条目下标一致
        QTreeWidgetItem* pItem = m_pList->topLevelItem(i);  // 20261031 ZJH 第 i 行就是第 i 个内置条目
        const CommStatusView v = commBuiltinStatus(vecBuiltins[i]);         // 20261031 ZJH 内置条目的状态
        pItem->setIcon(0, dotIcon(dotColor(v.eDot), dDpr));                 // 20261031 ZJH 状态圆点按屏幕缩放比画
        pItem->setToolTip(0, v.strText);                    // 20261031 ZJH 悬停写状态文字
        pItem->setForeground(2, Theme::instance().tokens().colorTextDim);   // 20261028 ZJH P3-e：灰字跟主题（切主题时这里重设）
        pItem->setData(0, kRoleText, v.strText);            // 20261031 ZJH 状态文字存进数据角色，用例读
    }
    refreshConfigNote();   // 20261020 ZJH 读坏的提示跟着（改 / 启停存过盘之后就没了）
}

// 20261031 ZJH 左栏选中变了：交掉上一个的改动，按新选中重建右栏
void CommPage::onSelectionChanged() {
    // 20261020 ZJH 先记下点的是哪一行：交上一个的改动可能让列表按旧选中重建（Q15b 评审 A-M11：原来会把人刚点的选中改回去）
    QTreeWidgetItem* pItem = m_pList->currentItem();   // 20261020 ZJH 新选中
    const int nKind = pItem ? pItem->data(0, kRoleKind).toInt() : 0;    // 20261020 ZJH 1 内置、2 实例、0 没选
    const int nRowId = pItem ? pItem->data(0, kRoleId).toInt() : 0;    // 20261020 ZJH 下标 / 编号
    flushPending();   // 20261020 ZJH 换选中前交掉上一个的改动
    m_eKind = Kind::None;  // 20261031 ZJH 先置没选，下面按行种类改
    if (nKind == 1) {      // 20261031 ZJH 点的是内置条目
        m_eKind = Kind::Builtin;  // 20261031 ZJH 右栏显示内置条目
        m_nSelBuiltin = nRowId;   // 20261031 ZJH 记下内置条目下标
    } else if (nKind == 2) {      // 20261031 ZJH 点的是实例
        m_eKind = Kind::Instance;  // 20261031 ZJH 右栏显示实例
        m_nSelId = nRowId;         // 20261031 ZJH 记下实例编号
    }
    // 20261020 ZJH 交改动时列表重建过（当前行不是刚点的那一行了）：按新选中重建一次（不发信号）
    QTreeWidgetItem* pNow = m_pList->currentItem();
    // 20261031 ZJH 点的是一项且当前行已不是它：按新选中重建左栏
    if (nKind != 0 && (!pNow || pNow->data(0, kRoleKind).toInt() != nKind || pNow->data(0, kRoleId).toInt() != nRowId)) rebuildList();
    rebuildRight();   // 20261020 ZJH 选中来自左栏（不是右栏自己的控件）：当场重建
}

// 20261031 ZJH 左栏右键菜单：只有实例行有，项与底部按钮同一判据
void CommPage::showListMenu(const QPoint& pos) {
    QTreeWidgetItem* pItem = m_pList->itemAt(pos);   // 20261020 ZJH 右键点的那一行
    if (!pItem || pItem->data(0, kRoleKind).toInt() != 2) return;   // 20261020 ZJH 只有实例有菜单
    m_pList->setCurrentItem(pItem);   // 20261020 ZJH 先选中它（右栏跟着）
    QMenu menu(this);                 // 20261031 ZJH 右键菜单，栈上建、弹完就销毁
    QAction* pStart = menu.addAction(tr("启动"));                     // 20261031 ZJH 启动
    QAction* pStop = menu.addAction(tr("停止"));                      // 20261031 ZJH 停止
    menu.addSeparator();              // 20261031 ZJH 分隔开删除，避免误点
    QAction* pRemove = menu.addAction(tr("删除"));     // 20261031 ZJH 删除
    pStart->setEnabled(m_pBtnStart->isEnabled());    // 20261020 ZJH 与右栏按钮同一个判据
    pStop->setEnabled(m_pBtnStop->isEnabled());      // 20261031 ZJH 停止与右栏按钮同一个判据
    pRemove->setEnabled(m_pBtnRemove->isEnabled());  // 20261031 ZJH 删除与右栏按钮同一个判据
    QAction* pChosen = menu.exec(m_pList->viewport()->mapToGlobal(pos));  // 20261031 ZJH 模态弹出，交回点了哪一项，没点为空
    if (pChosen == pStart) onStart();                // 20261031 ZJH 点了启动
    else if (pChosen == pStop) onStop();             // 20261031 ZJH 点了停止
    else if (pChosen == pRemove) onRemove(true);     // 20261031 ZJH 点了删除：要弹确认框
}

// 20261031 ZJH 重填「添加插件实例」菜单：加载了的能点，没加载的灰着说原因
void CommPage::fillAddMenu() {
    QMenu* pMenu = m_pBtnAdd->menu();   // 20261020 ZJH 菜单
    pMenu->clear();                  // 20261031 ZJH 清掉上次的项
    pMenu->addSection(tr("可用插件"));   // 20261020 ZJH 标题（照 MERLIC；评审 B-M5）
    const QVector<CommUiPlugin> vec = m_hooks.fnPlugins ? m_hooks.fnPlugins() : QVector<CommUiPlugin>();  // 20261031 ZJH 宿主的插件清单
    bool bAny = false;   // 20261020 ZJH 有没有能加的
    for (const CommUiPlugin& p : vec) {  // 20261031 ZJH 逐个插件
        // 20261020 ZJH 加载了的：名字 + 版本，能点；没加载的：文件名，灰着、悬停说原因
        if (p.bLoaded) {                 // 20261031 ZJH 加载了：能加
            // 20261020 ZJH 版本空不带空括号（评审 B-M5）
            // 20261031 ZJH 名字后面带两个空格，用例按这个前缀找
            QAction* pAct = pMenu->addAction(p.strVersion.isEmpty() ? p.strName + QStringLiteral("  ") : QStringLiteral("%1  (%2)").arg(p.strName, p.strVersion));
            pAct->setToolTip(p.strDescription);  // 20261031 ZJH 悬停写插件说明
            pAct->setEnabled(canEdit());         // 20261031 ZJH 没权限时灰着
            const QString strName = p.strName;   // 20261031 ZJH 拷一份名字给槽用
            connect(pAct, &QAction::triggered, this, [this, strName] { onAdd(strName); });  // 20261031 ZJH 点了就按这个插件加实例
            bAny = true;  // 20261031 ZJH 有能加的
        } else {          // 20261031 ZJH 没加载：只显示文件名
            QAction* pAct = pMenu->addAction(QFileInfo(p.strFile).fileName());              // 20261031 ZJH 显示插件文件名
            pAct->setToolTip(p.strReason);  // 20261031 ZJH 悬停写加载失败的原因
            pAct->setEnabled(false);        // 20261031 ZJH 灰着不能点
        }
    }
    // 20261020 ZJH 一个能加的都没有：说怎么办
    if (!bAny) pMenu->addAction(tr("没有可用的插件（放进 plugins/comm 后按「刷新」）"))->setEnabled(false);
}

// ===========================================================================
// 右栏
// ===========================================================================
void CommPage::deferRebuildRight() {
    if (m_bRebuildQueued) return;   // 20261020 ZJH 已排着
    m_bRebuildQueued = true;        // 20261031 ZJH 记为已排，同一拍只重建一次
    // 20261020 ZJH 推迟一拍：不当场删掉正在发信号的控件（记忆「控件在自己的信号里被删」）
    QTimer::singleShot(0, this, [this] { rebuildRight(); });
}

void CommPage::rebuildRight() {
    m_bRebuildQueued = false;  // 20261031 ZJH 重建开始：排队标志清掉
    // 20261020 ZJH 旧编辑器先挡信号：换掉时有焦点的编辑框会同步发 editingFinished（记忆「编辑框焦点与交值时机」），不能让它交进新的那一份
    for (auto it = m_mapEditors.begin(); it != m_mapEditors.end(); ++it) {  // 20261031 ZJH 逐个参数编辑器挡信号
        if (it.value()) it.value()->blockSignals(true);                     // 20261031 ZJH 编辑器还在才挡
    }
    if (m_pEditName) m_pEditName->blockSignals(true);                       // 20261031 ZJH 名字框挡信号
    if (m_pComboAccess) m_pComboAccess->blockSignals(true);                 // 20261031 ZJH 访问等级下拉挡信号
    if (m_pComboLog) m_pComboLog->blockSignals(true);                       // 20261031 ZJH 日志级别下拉挡信号
    QWidget* pOld = m_pScroll->takeWidget();   // 20261020 ZJH 取下旧的（不同步删：可能是从它里面的控件的槽来的）
    if (pOld) pOld->deleteLater();             // 20261031 ZJH 推迟删除旧内容
    m_mapEditors.clear();                      // 20261031 ZJH 编辑器表随旧内容作废
    m_mapParamItems.clear();                   // 20261031 ZJH 参数行表随旧内容作废
    m_pEditName = nullptr;                     // 20261031 ZJH 名字框随旧内容作废
    m_pComboAccess = nullptr;                  // 20261031 ZJH 访问等级下拉随旧内容作废
    m_pLblAccessWarn = nullptr;                // 20261031 ZJH 含控制提示随旧内容作废
    m_pComboLog = nullptr;                     // 20261031 ZJH 日志级别下拉随旧内容作废
    m_pLblState = nullptr;      // 20261031 ZJH 状态文字随旧内容作废
    m_pLblStateDot = nullptr;   // 20261028 ZJH P3-b：状态圆点随滚动区重建
    m_pParamTree = nullptr;     // 20261031 ZJH 参数树随旧内容作废
    m_pLblBuiltin = nullptr;   // 20261031 ZJH 内置条目说明随旧内容作废
    m_strApplyError.clear();   // 20261020 ZJH 上一个的问题不带过来（评审 A-M3）
    m_bDirty = false;          // 20261020 ZJH 重建之前已交过（flushPending）或作废了
    m_bEditInSetup = false;    // 20261025 ZJH P2-b3b 评审 5：等着的改动没了，登记标志跟着清
    m_pApplyTimer->stop();          // 20261031 ZJH 防抖定时器停掉
    auto* pInner = new QWidget();   // 20261020 ZJH 新的滚动区内容
    auto* pLay = new QVBoxLayout(pInner);  // 20261031 ZJH 竖排：插件参数段在上，用户参数段在下
    bool bInstance = false;   // 20261020 ZJH 右栏是不是实例
    if (m_eKind == Kind::Instance && currentInstance(&m_cur)) {  // 20261031 ZJH 选中实例且宿主那边还有：抄进正在编辑的那一份
        m_vecSpecs = m_hooks.fnParamSpecs ? m_hooks.fnParamSpecs(m_cur.strPlugin) : QVector<CommUiParamSpec>();  // 20261031 ZJH 取这个插件的参数声明
        m_valid = m_hooks.fnValidate ? m_hooks.fnValidate(m_cur) : CommUiValidation{};  // 20261031 ZJH 当场校验一次，着色用
        m_applyCfg = m_cur;  // 20261031 ZJH 要交的那份从宿主此刻起步
        buildInstancePanel(pInner);  // 20261031 ZJH 建插件参数与用户参数两段
        bInstance = true;            // 20261031 ZJH 右栏是实例
    } else if (m_eKind == Kind::Builtin) {  // 20261031 ZJH 选中内置条目
        const QVector<CommUiBuiltin> vec = m_hooks.fnBuiltins ? m_hooks.fnBuiltins() : QVector<CommUiBuiltin>();  // 20261031 ZJH 宿主的内置条目
        if (m_nSelBuiltin >= 0 && m_nSelBuiltin < vec.size()) buildBuiltinPanel(pInner, vec[m_nSelBuiltin]);      // 20261031 ZJH 下标还有效才建说明
    } else {  // 20261031 ZJH 没选或选中的实例已经没了
        // 20261020 ZJH 没选：说怎么用
        if (m_eKind == Kind::Instance) m_eKind = Kind::None;   // 20261020 ZJH 选中的实例已经没了
        // 20261028 ZJH P3-b：按钮字已不带 ＋，说法跟着改
        // 20261028 ZJH P3-g（审核 V12）：原来左上角一行折行字，改成居中的空状态（图标 + 标题 + 说明）
        auto* pHint = new EmptyState(pInner);   // 20261028 ZJH 空状态（随右栏一起重建）
        pHint->setObjectName(QStringLiteral("commEmpty"));   // 20261028 ZJH 用例按名字找
        pHint->setContent(QString::fromLatin1(icons::kEmptySelect), tr("在左边选一项"), tr("还没有实例就按「添加插件实例」"));   // 20261028 ZJH 图标 + 标题 + 下一步
        pLay->addWidget(pHint, 1);   // 20261028 ZJH 占满右栏（空状态自己上下居中，不再要弹簧）
    }
    m_pScroll->setWidget(pInner);       // 20261031 ZJH 装进滚动区
    m_pRightInner = pInner;             // 20261031 ZJH 记下新内容
    m_pBottom->setVisible(bInstance);   // 20261020 ZJH 底部只有实例才有
    // 20261020 ZJH 实例：着色、状态、按钮、日志；没权限页脚说原因（评审 B：设计说的页脚）
    if (bInstance) {
        m_pLog->clear();                // 20261031 ZJH 先清空日志框，下面按宿主重写
        applyValidationVisuals();       // 20261031 ZJH 着色、压灰、消息条
        refreshInstanceStatus();        // 20261031 ZJH 状态行与按钮
        refreshLog();                   // 20261031 ZJH 日志框
        if (!canEdit()) setStatus(tr("只读：要「通讯设置」权限"), false);  // 20261031 ZJH 没权限：页脚说只读
    }
}

// 20261031 ZJH 内置条目的右栏：段标题加几行只读说明
void CommPage::buildBuiltinPanel(QWidget* pInner, const CommUiBuiltin& b) {
    auto* pLay = qobject_cast<QVBoxLayout*>(pInner->layout());   // 20261020 ZJH 滚动区的布局
    pLay->addWidget(sectionBar(b.strTitle, pInner));             // 20261031 ZJH 段标题是条目名
    const CommStatusView v = commBuiltinStatus(b);   // 20261020 ZJH 状态
    QStringList lst;   // 20261020 ZJH 几行说明
    lst << tr("状态：%1").arg(v.strText);               // 20261031 ZJH 第一行是状态
    if (!b.strSummary.isEmpty()) lst << tr("设置：%1").arg(b.strSummary);  // 20261031 ZJH 有设置摘要就写
    if (!b.strConfigPath.isEmpty()) lst << tr("配置文件：%1").arg(b.strConfigPath);  // 20261031 ZJH 有配置文件就写路径
    lst << tr("这一条是内置的：在本机的配置文件里配，改了重启生效；这里只看状态。");                     // 20261031 ZJH 说明这一条在这里只能看
    auto* pText = new QLabel(lst.join(QLatin1Char('\n')), pInner);      // 20261031 ZJH 几行说明合成一个标签
    pText->setWordWrap(true);  // 20261031 ZJH 长路径折行
    pText->setTextInteractionFlags(Qt::TextSelectableByMouse);          // 20261031 ZJH 能用鼠标选中复制
    pLay->addWidget(pText);    // 20261031 ZJH 放进滚动区
    pLay->addStretch();        // 20261031 ZJH 下面留空，说明顶在上面
    m_pLblBuiltin = pText;     // 20261031 ZJH 记下标签，用例读
}

// 20261031 ZJH 实例的右栏：插件参数段与用户参数段，编辑器随宿主的实例与声明建
void CommPage::buildInstancePanel(QWidget* pInner) {
    auto* pLay = qobject_cast<QVBoxLayout*>(pInner->layout());   // 20261020 ZJH 滚动区的布局
    const CommAbility a = commAbilityOf(m_cur, canEdit());       // 20261020 ZJH 能做什么
    // ---- 插件参数段 ----
    pLay->addWidget(sectionBar(tr("插件参数"), pInner));             // 20261031 ZJH 插件参数段标题
    auto* pForm = new QFormLayout();  // 20261031 ZJH 插件参数段用表单排
    // 20261020 ZJH 插件：名字、版本、说明（只读）
    QString strPluginText = m_cur.strPlugin;                     // 20261031 ZJH 缺省只写插件名，找到加载了的再补版本与说明
    quint32 nCaps = 0;   // 20261020 ZJH 插件能做什么
    const QVector<CommUiPlugin> vecPlugins = m_hooks.fnPlugins ? m_hooks.fnPlugins() : QVector<CommUiPlugin>();  // 20261031 ZJH 宿主的插件清单
    for (const CommUiPlugin& p : vecPlugins) {                   // 20261031 ZJH 找这个实例用的插件
        if (p.bLoaded && p.strName == m_cur.strPlugin) {         // 20261031 ZJH 加载了且名字对上
            // 20261031 ZJH 有说明就接在版本后面
            strPluginText = p.strDescription.isEmpty() ? QStringLiteral("%1  %2").arg(p.strName, p.strVersion)
                                                       : QStringLiteral("%1  %2 — %3").arg(p.strName, p.strVersion, p.strDescription);
            nCaps = p.nCapabilities;  // 20261031 ZJH 记下插件支持的访问等级
        }
    }
    auto* pLblPlugin = new QLabel(strPluginText, pInner);  // 20261031 ZJH 插件那一行，只读
    pLblPlugin->setWordWrap(true);  // 20261031 ZJH 说明长时折行
    pForm->addRow(tr("插件"), pLblPlugin);                   // 20261031 ZJH 表单第一行：插件
    // 20261020 ZJH 实例名
    m_pEditName = new QLineEdit(m_cur.strName, pInner);    // 20261031 ZJH 名字框，初值是实例名
    m_pEditName->setObjectName(QStringLiteral("commName"));  // 20261031 ZJH 对象名，用例按名字找
    connect(m_pEditName, &QLineEdit::editingFinished, this, &CommPage::onSettingsCommitted);  // 20261031 ZJH 回车或失焦交值
    pForm->addRow(tr("名称"), m_pEditName);                    // 20261031 ZJH 表单一行：名称
    // 20261020 ZJH 访问等级：只列插件支持的（插件没加载：只列当前的）
    m_pComboAccess = new QComboBox(pInner);                  // 20261031 ZJH 访问等级下拉
    guardWheel(m_pComboAccess);  // 20261031 ZJH 没焦点不吃滚轮
    QVector<CommAccessChoice> vecChoices = commAccessChoices(nCaps);  // 20261031 ZJH 插件支持的选项
    bool bHasCur = false;   // 20261020 ZJH 当前等级在不在选项里
    for (const CommAccessChoice& c : vecChoices) bHasCur = bHasCur || c.nAccess == m_cur.nAccess;          // 20261031 ZJH 看当前等级在不在选项里
    if (!bHasCur) vecChoices.push_back(CommAccessChoice{m_cur.nAccess, commAccessTitle(m_cur.nAccess)});   // 20261020 ZJH 照实显示
    for (const CommAccessChoice& c : vecChoices) {  // 20261031 ZJH 逐项加入下拉
        m_pComboAccess->addItem(c.strTitle, c.nAccess);  // 20261031 ZJH 显示文字，项数据存位掩码
        if (c.nAccess == m_cur.nAccess) m_pComboAccess->setCurrentIndex(m_pComboAccess->count() - 1);      // 20261031 ZJH 是当前等级就选中它
    }
    connect(m_pComboAccess, &QComboBox::currentIndexChanged, this, [this](int) { onSettingsCommitted(); });  // 20261031 ZJH 选项变了就交值
    auto* pAccessBox = new QWidget(pInner);   // 20261020 ZJH 下拉 + 常驻提示
    auto* pAccessLay = new QVBoxLayout(pAccessBox);  // 20261031 ZJH 竖排：下拉在上，提示在下
    pAccessLay->setContentsMargins(0, 0, 0, 0);      // 20261031 ZJH 不留边，与表单其它行对齐
    pAccessLay->addWidget(m_pComboAccess);           // 20261031 ZJH 下拉放上面
    m_pLblAccessWarn = new QLabel(pAccessBox);       // 20261031 ZJH 含控制时的常驻提示
    m_pLblAccessWarn->setWordWrap(true);             // 20261031 ZJH 长提示折行
    bindThemedColor(m_pLblAccessWarn, &ThemeTokens::colorWarnText);   // 20261028 ZJH P3-e：琥珀字取令牌（原写死 GitHub 琥珀），切主题跟着换
    pAccessLay->addWidget(m_pLblAccessWarn);         // 20261031 ZJH 提示放下拉下面
    pForm->addRow(tr("访问等级"), pAccessBox);           // 20261031 ZJH 表单一行：访问等级
    // 20261020 ZJH 日志级别
    m_pComboLog = new QComboBox(pInner);             // 20261031 ZJH 日志级别下拉
    guardWheel(m_pComboLog);  // 20261031 ZJH 没焦点不吃滚轮
    for (const QString& k : commLogLevelKeys()) {    // 20261031 ZJH 按宿主的级别顺序逐项加
        m_pComboLog->addItem(commLogLevelTitle(k), k);  // 20261031 ZJH 显示中文，项数据存配置写法
        if (k == m_cur.strLogLevel) m_pComboLog->setCurrentIndex(m_pComboLog->count() - 1);  // 20261031 ZJH 是当前级别就选中它
    }
    connect(m_pComboLog, &QComboBox::currentIndexChanged, this, [this](int) { onSettingsCommitted(); });  // 20261031 ZJH 选项变了就交值
    pForm->addRow(tr("日志级别"), m_pComboLog);            // 20261031 ZJH 表单一行：日志级别
    // 20261020 ZJH 状态行
    // 20261028 ZJH P3-b 视觉体系：状态行 = 圆点图标（原富文本里的 ● 字）+ 纯文字
    auto* pStateRow = new QWidget(pInner);             // 20261028 ZJH 一行
    auto* pStateL = new QHBoxLayout(pStateRow);        // 20261028 ZJH 横排：圆点 + 文字
    pStateL->setContentsMargins(0, 0, 0, 0);           // 20261028 ZJH 不留边（与表单其它行对齐）
    pStateL->setSpacing(uiTokens().nSpace2);                            // 20261028 ZJH 圆点与字之间（20261028 ZJH P3-i：取刻度令牌，原 setSpacing(6)）
    m_pLblStateDot = new QLabel(pStateRow);            // 20261028 ZJH 只放圆点位图
    m_pLblStateDot->setFixedSize(12, m_pLblStateDot->fontMetrics().height());   // 20261028 ZJH 一行字高：圆点与第一行字居中对齐
    m_pLblStateDot->setAlignment(Qt::AlignCenter);     // 20261028 ZJH 位图在格子里居中
    pStateL->addWidget(m_pLblStateDot, 0, Qt::AlignTop);   // 20261028 ZJH 贴第一行（文字换行时不跑到中间）
    m_pLblState = new QLabel(pStateRow);                   // 20261028 ZJH 状态文字
    m_pLblState->setWordWrap(true);                    // 20261031 ZJH 长文字折行
    m_pLblState->setTextFormat(Qt::PlainText);         // 20261028 ZJH P3-b：圆点挪出去后只剩纯文字（不再拼富文本）
    pStateL->addWidget(m_pLblState, 1);                // 20261028 ZJH 文字吃满
    pForm->addRow(tr("状态"), pStateRow);                // 20261028 ZJH 「状态」一行：圆点 + 文字
    pLay->addLayout(pForm);  // 20261031 ZJH 插件参数段表单放进滚动区
    // ---- 用户参数段 ----
    pLay->addWidget(sectionBar(tr("用户参数"), pInner));   // 20261031 ZJH 用户参数段标题
    if (m_cur.bPluginMissing) {                        // 20261031 ZJH 插件没加载：不知道声明，只列原样参数
        // 20261020 ZJH 插件没加载：原样列出（只读；键名像密码的打码——评审 A / B：屏幕上也不露）
        QStringList lst;  // 20261031 ZJH 各行 键 = 值
        for (auto it = m_cur.objParams.constBegin(); it != m_cur.objParams.constEnd(); ++it) {  // 20261031 ZJH 逐个参数
            lst << QStringLiteral("%1 = %2").arg(it.key(), commLooksSecret(it.key()) ? QStringLiteral("****") : jsonShown(it.value()));  // 20261031 ZJH 像密码的键打码，其余照写
        }
        auto* pRaw = new QLabel(lst.isEmpty() ? tr("（没有参数）") : lst.join(QLatin1Char('\n')), pInner);  // 20261031 ZJH 没参数时说一句
        pRaw->setWordWrap(true);  // 20261031 ZJH 长值折行
        pRaw->setTextInteractionFlags(Qt::TextSelectableByMouse);  // 20261031 ZJH 能用鼠标选中复制
        pLay->addWidget(pRaw);    // 20261031 ZJH 放进滚动区
    } else if (m_vecSpecs.isEmpty()) {            // 20261031 ZJH 插件没有声明任何参数
        pLay->addWidget(new QLabel(tr("这个插件没有参数。"), pInner));      // 20261031 ZJH 说一句没参数
    } else {                      // 20261031 ZJH 有声明：按类别分组建参数树
        m_pParamTree = new QTreeWidget(pInner);   // 20261020 ZJH 两列：名称 / 值；分组行可折叠（照 MERLIC）
        m_pParamTree->setColumnCount(2);          // 20261031 ZJH 名称列与值列
        m_pParamTree->setHeaderHidden(true);      // 20261031 ZJH 不要表头
        m_pParamTree->setSelectionMode(QAbstractItemView::NoSelection);      // 20261031 ZJH 不选中行，编辑器自己拿焦点
        m_pParamTree->header()->setSectionResizeMode(QHeaderView::Interactive);  // 20261031 ZJH 名称列宽可拖
        m_pParamTree->setColumnWidth(0, 240);     // 20261031 ZJH 名称列初始宽度
        const QVector<CommParamGroup> groups = commGroupSpecs(m_vecSpecs);   // 20261020 ZJH 分组
        int nRows = 0;   // 20261020 ZJH 行数（定树的高度）
        for (const CommParamGroup& g : groups) {  // 20261031 ZJH 逐组建分组行
            auto* pGroup = new QTreeWidgetItem(m_pParamTree);                // 20261031 ZJH 分组行
            pGroup->setText(0, g.strTitle);       // 20261031 ZJH 分组标题
            QFont f = pGroup->font(0);            // 20261031 ZJH 取行的字体改粗
            f.setBold(true);                      // 20261031 ZJH 分组标题加粗
            pGroup->setFont(0, f);                // 20261031 ZJH 写回粗体
            pGroup->setFirstColumnSpanned(true);  // 20261031 ZJH 分组行跨两列
            ++nRows;  // 20261031 ZJH 分组行也算一行
            for (int idx : g.vecIndex) {                      // 20261031 ZJH 组里的参数，按声明下标取
                const CommUiParamSpec& s = m_vecSpecs[idx];   // 20261020 ZJH 这一项
                auto* pRow = new QTreeWidgetItem(pGroup);     // 20261031 ZJH 参数行挂在分组下
                pRow->setText(0, s.strTitle.isEmpty() ? s.strKey : s.strTitle);  // 20261031 ZJH 名称列：有标题用标题，否则用键名
                pRow->setToolTip(0, commParamTooltip(s));                        // 20261031 ZJH 名称列悬停写键名、范围与缺省
                pRow->setData(0, Qt::UserRole, s.strKey);                        // 20261031 ZJH 键存进行数据，用例与图标查找用
                QWidget* pEditor = buildEditor(s, a.bEdit);                      // 20261031 ZJH 按类型建值列编辑器
                m_pParamTree->setItemWidget(pRow, 1, pEditor);                   // 20261031 ZJH 编辑器放进值列
                m_mapEditors.insert(s.strKey, pEditor);  // 20261031 ZJH 按键记下编辑器
                m_mapParamItems.insert(s.strKey, pRow);  // 20261031 ZJH 按键记下参数行，画图标用
                ++nRows;  // 20261031 ZJH 参数行计数
            }
            pGroup->setExpanded(true);                   // 20261031 ZJH 分组缺省展开
        }
        m_pParamTree->setMinimumHeight(std::min(640, 30 * nRows + 12));  // 20261031 ZJH 按行数定最小高度，最高 640
        pLay->addWidget(m_pParamTree);                   // 20261031 ZJH 参数树放进滚动区
    }
    pLay->addStretch();  // 20261031 ZJH 下面留空，内容顶在上面
}

// 20261031 ZJH 按参数类型建一个编辑器：初值取正在编辑的那份，交值都走 onParamCommitted
QWidget* CommPage::buildEditor(const CommUiParamSpec& spec, bool bEditable) {
    const QVariant vNow = commEditorFromJson(spec, m_cur.objParams.value(spec.strKey));   // 20261020 ZJH 当前值
    const QString strKey = spec.strKey;                                                  // 20261020 ZJH 交值时用
    QWidget* pEditor = nullptr;   // 20261020 ZJH 结果
    switch (spec.eType) {         // 20261031 ZJH 按参数类型分
        case CommUiParamType::Int: {    // 20261031 ZJH 整数参数用整数框
            auto* p = new QSpinBox();   // 20261020 ZJH 整数
            // 20261031 ZJH 范围：插件写了就钳进 int 范围，没写就取 int 全域
            p->setRange(spec.bHasMin ? static_cast<int>(std::max<double>(spec.dMin, std::numeric_limits<int>::min())) : std::numeric_limits<int>::min(),
                        spec.bHasMax ? static_cast<int>(std::min<double>(spec.dMax, std::numeric_limits<int>::max())) : std::numeric_limits<int>::max());
            p->setSingleStep(spec.dStep >= 1.0 ? static_cast<int>(spec.dStep) : 1);  // 20261031 ZJH 步长不足 1 按 1
            p->setSuffix(suffixShown(spec.strSuffix));  // 20261031 ZJH 单位后缀，前面补空格
            p->setKeyboardTracking(false);   // 20261020 ZJH 打字不逐位交
            p->setValue(static_cast<int>(vNow.toLongLong()));                        // 20261031 ZJH 显示当前值
            guardWheel(p);                   // 20261031 ZJH 没焦点不吃滚轮
            connect(p, &QSpinBox::valueChanged, this, [this, strKey](int n) { onParamCommitted(strKey, n); });  // 20261031 ZJH 数值变了就交值，键名随信号带过去
            pEditor = p;  // 20261031 ZJH 交给函数末尾统一设名字与提示
            break;
        }
        case CommUiParamType::Real: {         // 20261031 ZJH 实数参数用实数框
            auto* p = new QDoubleSpinBox();   // 20261020 ZJH 实数
            p->setDecimals(decimalsOf(spec.dStep));   // 20261020 ZJH 先定小数位再定范围
            p->setRange(spec.bHasMin ? spec.dMin : -1e9, spec.bHasMax ? spec.dMax : 1e9);  // 20261031 ZJH 范围：插件没写就放到正负十亿
            p->setSingleStep(spec.dStep > 0.0 ? spec.dStep : 0.1);  // 20261031 ZJH 步长：插件没写按 0.1
            p->setSuffix(suffixShown(spec.strSuffix));              // 20261031 ZJH 单位后缀，前面补空格
            p->setKeyboardTracking(false);  // 20261031 ZJH 打字过程中不发变化，回车或失焦才交
            p->setValue(vNow.toDouble());   // 20261031 ZJH 显示当前值
            guardWheel(p);                  // 20261031 ZJH 没焦点不吃滚轮
            connect(p, &QDoubleSpinBox::valueChanged, this, [this, strKey](double d) { onParamCommitted(strKey, d); });  // 20261031 ZJH 数值变了就交值
            pEditor = p;                    // 20261031 ZJH 交给函数末尾统一设名字与提示
            break;
        }
        case CommUiParamType::Bool: {    // 20261031 ZJH 布尔参数用勾选框
            auto* p = new QCheckBox();   // 20261020 ZJH 布尔
            p->setChecked(vNow.toBool());  // 20261031 ZJH 显示当前值
            connect(p, &QCheckBox::toggled, this, [this, strKey](bool b) { onParamCommitted(strKey, b); });  // 20261031 ZJH 勾选变了就交值
            pEditor = p;                   // 20261031 ZJH 交给函数末尾统一设名字与提示
            break;
        }
        case CommUiParamType::Text:                     // 20261031 ZJH 文本与密码都用单行输入框
        case CommUiParamType::Password: {               // 20261031 ZJH 密码：同文本，只是遮住显示
            auto* p = new QLineEdit(vNow.toString());   // 20261020 ZJH 文字 / 密码
            if (spec.eType == CommUiParamType::Password) p->setEchoMode(QLineEdit::Password);  // 20261031 ZJH 密码类遮住显示
            // 20261020 ZJH 失焦无条件发：交值处按新旧比（没变不算改）
            connect(p, &QLineEdit::editingFinished, this, [this, strKey, p] { onParamCommitted(strKey, p->text()); });
            // 20261020 ZJH Q15f 评审 B-I3：控件提示 directory / file——输入框尾部一个「选目录 / 选文件」按钮（编辑器仍是这个输入框：着色、压灰、用例按名字找都不变）
            if (spec.eType == CommUiParamType::Text && (spec.strWidget == QStringLiteral("directory") || spec.strWidget == QStringLiteral("file"))) {
                const bool bDir = spec.strWidget == QStringLiteral("directory");   // 20261020 ZJH 选目录还是选文件
                QAction* pBrowse = p->addAction(style()->standardIcon(bDir ? QStyle::SP_DirOpenIcon : QStyle::SP_FileIcon), QLineEdit::TrailingPosition);   // 20261020 ZJH 尾部按钮
                pBrowse->setObjectName(QStringLiteral("commParamBrowse_") + strKey);   // 20261020 ZJH 用例按名字找
                pBrowse->setProperty("widget", spec.strWidget);                        // 20261020 ZJH 用例读是哪种（不靠提示文字：会翻译）
                // 20261031 ZJH 尾部按钮的悬停说明
                pBrowse->setToolTip(bDir ? tr("选目录…") : tr("选文件…"));
                QPointer<QLineEdit> pGuard(p);   // 20261020 ZJH 对话框开着时右栏可能被重建（状态变了），输入框会被删：回来先看还在不在
                // 20261031 ZJH 点尾部按钮：弹选目录或选文件对话框，选好写回并交值
                connect(pBrowse, &QAction::triggered, this, [this, strKey, pGuard, bDir] {
                    if (!pGuard || !pGuard->isEnabled()) return;   // 20261020 ZJH 没了 / 压灰（没权限）
                    const QString strStart = browseStartOf(pGuard->text());   // 20261020 ZJH 从哪里开
                    // 20261031 ZJH 按种类弹模态对话框
                    const QString strPicked = bDir ? QFileDialog::getExistingDirectory(this, tr("选目录"), strStart)
                                                   : QFileDialog::getOpenFileName(this, tr("选文件"), strStart);   // 20261020 ZJH 模态选
                    if (strPicked.isEmpty() || !pGuard) return;   // 20261020 ZJH 取消了 / 对话框开着时输入框被删了
                    pGuard->setText(QDir::toNativeSeparators(strPicked));   // 20261020 ZJH 写回（Windows 写法的反斜杠）
                    onParamCommitted(strKey, pGuard->text());   // 20261020 ZJH 同失焦：交值（交值处再查一次权限）
                });
            }
            pEditor = p;  // 20261031 ZJH 交给函数末尾统一设名字与提示
            break;
        }
        case CommUiParamType::Enum: {    // 20261031 ZJH 枚举参数用下拉
            auto* p = new QComboBox();   // 20261020 ZJH 枚举：显示标题，存值
            for (const CommUiItem& it : spec.vecItems) p->addItem(it.strTitle.isEmpty() ? jsonShown(it.value) : it.strTitle);  // 20261031 ZJH 每个选项显示标题，没标题显示值
            p->setCurrentIndex(vNow.toInt());  // 20261031 ZJH vNow 已是选项下标
            guardWheel(p);                     // 20261031 ZJH 没焦点不吃滚轮
            connect(p, &QComboBox::currentIndexChanged, this, [this, strKey](int n) { onParamCommitted(strKey, n); });         // 20261031 ZJH 选项变了就交值，交的是下标
            pEditor = p;                       // 20261031 ZJH 交给函数末尾统一设名字与提示
            break;
        }
    }
    pEditor->setObjectName(QStringLiteral("commParam_") + strKey);  // 20261031 ZJH 对象名带键，用例按名字找
    pEditor->setToolTip(commParamTooltip(spec));                    // 20261031 ZJH 悬停写键名、范围与缺省
    pEditor->setEnabled(bEditable);  // 20261031 ZJH 没权限或插件没加载时压灰
    return pEditor;                  // 20261031 ZJH 交回建好的编辑器
}

// ===========================================================================
// 交值与生效
// ===========================================================================
// 20261031 ZJH 一项参数编辑器交值：转成 JSON，变了才当场校验并排防抖生效
void CommPage::onParamCommitted(const QString& strKey, const QVariant& vEditor) {
    if (m_eKind != Kind::Instance) return;   // 20261020 ZJH 右栏不是实例（迟到的信号）
    // 20261020 ZJH 交值那一刻再查一次权限（打开之后可能已经降权）：没有就把编辑器换回宿主的值
    if (!canEdit()) {
        setStatus(tr("没有「通讯设置」权限：没改"), true);  // 20261031 ZJH 页脚报没权限
        deferRebuildRight();                   // 20261031 ZJH 推迟一拍重建，当前在编辑器自己的信号里
        return;  // 20261031 ZJH 不改
    }
    const CommUiParamSpec* pSpec = nullptr;   // 20261020 ZJH 这一项的声明
    for (const CommUiParamSpec& s : m_vecSpecs) {  // 20261031 ZJH 按键在本实例的参数声明里找
        if (s.strKey == strKey) pSpec = &s;        // 20261031 ZJH 找到这一项的声明
    }
    if (!pSpec) return;   // 20261020 ZJH 没有这一项（不该发生）
    const QJsonValue vNew = commJsonFromEditor(*pSpec, vEditor);   // 20261020 ZJH 新值
    if (m_cur.objParams.value(strKey) == vNew) return;              // 20261020 ZJH 没变（失焦、写回）
    m_cur.objParams.insert(strKey, vNew);  // 20261031 ZJH 写进正在编辑的那一份
    m_strApplyError.clear();               // 20261031 ZJH 上次写回被拒的原因作废
    validateAndSchedule();                 // 20261031 ZJH 校验并排防抖生效
}

// 20261031 ZJH 插件参数段里实例名、访问等级、日志级别交值
void CommPage::onSettingsCommitted() {
    if (m_eKind != Kind::Instance || !m_pEditName || !m_pComboAccess || !m_pComboLog) return;   // 20261020 ZJH 迟到的信号
    if (!canEdit()) {  // 20261031 ZJH 没权限：不改，右栏按宿主重建把值换回去
        setStatus(tr("没有「通讯设置」权限：没改"), true);  // 20261031 ZJH 页脚报没权限
        deferRebuildRight();                   // 20261031 ZJH 推迟一拍重建
        return;                    // 20261031 ZJH 不改
    }
    CommUiInstance next = m_cur;   // 20261020 ZJH 新的一份
    next.strName = m_pEditName->text().trimmed();  // 20261031 ZJH 名字去掉首尾空白
    next.nAccess = m_pComboAccess->currentData().toUInt();  // 20261031 ZJH 访问等级取下拉项数据里的位掩码
    next.strLogLevel = m_pComboLog->currentData().toString();  // 20261031 ZJH 日志级别取下拉项数据里的配置写法
    // 20261020 ZJH 没变：不算改（名字框失焦也会发）
    if (next.strName == m_cur.strName && next.nAccess == m_cur.nAccess && next.strLogLevel == m_cur.strLogLevel) return;
    m_cur = next;             // 20261031 ZJH 有变化：换成新的一份
    m_strApplyError.clear();  // 20261031 ZJH 上次写回被拒的原因作废
    if (m_pLblAccessWarn) {   // 20261020 ZJH 含控制的提示跟着
        const QString strWarn = commAccessWarning(m_cur.nAccess);  // 20261031 ZJH 按新访问等级取提示
        m_pLblAccessWarn->setText(strWarn);                        // 20261031 ZJH 写提示文字
        m_pLblAccessWarn->setVisible(!strWarn.isEmpty());          // 20261031 ZJH 没提示就藏起
    }
    validateAndSchedule();  // 20261031 ZJH 校验并排防抖生效
}

// 20261031 ZJH 校验正在编辑的那一份，没错就按运行与否排防抖定时器生效
void CommPage::validateAndSchedule() {
    m_valid = m_hooks.fnValidate ? m_hooks.fnValidate(m_cur) : CommUiValidation{};   // 20261020 ZJH 当场校验
    applyValidationVisuals();                // 20261031 ZJH 按校验结果着色、压灰、更新消息条
    // 20261020 ZJH 有错：这一项不生效、实例照旧（取舍 B-c）。之前已通过校验、还在等的改动当场生效——不能被这一项连带吞掉（评审 A-I2）
    if (m_valid.hasError()) {
        const bool bHadPending = m_bDirty;   // 20261020 ZJH 有没有在等的
        if (bHadPending) applyNow();         // 20261020 ZJH 交 m_applyCfg（出错这一项之前的样子）
        refreshInstanceStatus();             // 20261020 ZJH 有错时「启动」灰着
        setStatus(bHadPending ? tr("有错：这一项没生效（之前的改动已生效）") : tr("有错：这次改动没生效（实例照旧）"), true);  // 20261031 ZJH 页脚说明这次改动没生效
        return;           // 20261031 ZJH 有错：不排定时器
    }
    // 20261020 ZJH 改回了宿主此刻的样子（例如把出错的那一项改回去）：不用生效——运行中的不白白重起一次
    CommUiInstance now;   // 20261020 ZJH 宿主此刻
    if (currentInstance(&now) && sameConfig(now, m_cur)) {  // 20261031 ZJH 宿主此刻与编辑中的一样：不用生效
        m_applyCfg = m_cur;       // 20261031 ZJH 要交的就是宿主此刻这份
        m_bDirty = false;         // 20261031 ZJH 没有要交的了
        m_bEditInSetup = false;   // 20261025 ZJH P2-b3b：没有要交的了
        m_pApplyTimer->stop();    // 20261031 ZJH 防抖定时器停掉
        refreshInstanceStatus();  // 20261031 ZJH 状态与按钮跟上
        setStatus(tr("改回了原样：不用生效"), false);  // 20261031 ZJH 页脚说明改回了原样
        return;           // 20261031 ZJH 不排定时器
    }
    m_applyCfg = m_cur;   // 20261020 ZJH 这一份等着生效
    m_bDirty = true;      // 20261031 ZJH 记为有改动等着交
    if (undoRecordingNow()) m_bEditInSetup = true;   // 20261025 ZJH P2-b3b：调机态改的——交的那一刻已切到生产态也照样登记
    refreshInstanceStatus();  // 20261031 ZJH 状态与按钮跟上，有改动时提示会变
    // 20261020 ZJH 运行中：停手 1.5 s 再生效（连着改几项只重起一次）；停着：停手 0.3 s 存（评审 A-M6）
    const bool bRunning = m_cur.eState == CommUiState::Running;
    m_pApplyTimer->setInterval(bRunning ? kApplyDelayRunningMs : kApplyDelayStoppedMs);  // 20261031 ZJH 运行中 1.5 秒，停着 0.3 秒
    m_pApplyTimer->start();  // 20261031 ZJH 重新开始计时，连着改只交一次
    if (bRunning) setStatus(tr("运行中：停手 1.5 秒后按新参数重起"), false);  // 20261031 ZJH 运行中提醒会重起
}

// 20261031 ZJH 把等着的改动当场交给宿主，成功后登记撤销步并按宿主回读对齐界面
void CommPage::applyNow() {
    m_pApplyTimer->stop();   // 20261031 ZJH 防抖定时器停掉，这次就交
    if (!m_bDirty) return;   // 20261020 ZJH 没有要交的
    m_bDirty = false;        // 20261031 ZJH 先清标志，下面无论成败都不再重交
    const bool bRecord = m_fnUndoRecord && (m_bEditInSetup || undoRecordingNow());   // 20261025 ZJH P2-b3b：这一份是调机态改的，或此刻是调机态
    m_bEditInSetup = false;  // 20261031 ZJH 登记判定已算好，清掉调机态标记
    // 20261020 ZJH 没接钩子：做不了
    if (!m_hooks.fnUpdate) {
        setStatus(tr("没接通讯钩子：改动没生效"), true);  // 20261031 ZJH 页脚报缺钩子
        return;         // 20261031 ZJH 不交
    }
    if (!canEdit()) {   // 20261020 ZJH 防抖期间降了权
        setStatus(tr("没有「通讯设置」权限：没改"), true);  // 20261031 ZJH 页脚报没权限
        deferRebuildRight();                   // 20261031 ZJH 推迟一拍重建把值换回宿主的
        return;         // 20261031 ZJH 不交
    }
    const bool bWasRunning = m_applyCfg.eState == CommUiState::Running;   // 20261020 ZJH 交之前在跑
    const bool bCurIsApplied = sameConfig(m_cur, m_applyCfg);              // 20261020 ZJH 界面上的就是要交的这一份（没有出错的后来改动）
    QString strErr;   // 20261020 ZJH 被拒的原因 / 已生效但有的问题
    CommUiInstance before;   // 20261025 ZJH P2-b3b：宿主改前的样子（撤销按它改回去）
    const bool bHaveBefore = bRecord && commFindInstance(m_hooks, m_applyCfg.nId, &before);  // 20261031 ZJH 要登记且找得到改前样子才记下
    const bool bOk = m_hooks.fnUpdate(m_applyCfg, &strErr);  // 20261031 ZJH 交宿主写回，实例运行中的话宿主会按新参数重起
    if (bOk && bHaveBefore) {   // 20261025 ZJH P2-b3b：宿主真改了（拒了 / 一样不算）：登记一步，改后按宿主实际的样子（收拾过的参数、补的名字）
        CommUiInstance after;   // 20261031 ZJH 宿主收下之后的样子
        if (commFindInstance(m_hooks, m_applyCfg.nId, &after) && !commSameConfig(before, after)) m_fnUndoRecord(commUpdateStep(m_hooks, before, after));  // 20261031 ZJH 宿主那边真变了才登记撤销步
    }
    m_strApplyError = strErr;   // 20261020 ZJH 消息条第一行（没问题 = 空）
    // 20261020 ZJH 生效了、界面上没有后来出错的改动：编辑中的那一份跟宿主（宿主补的名字等，评审 A-M4）
    if (bOk && bCurIsApplied) {
        CommUiInstance now;   // 20261020 ZJH 宿主此刻
        if (currentInstance(&now)) {  // 20261031 ZJH 读得到宿主此刻
            copyConfig(&m_cur, now);  // 20261031 ZJH 配置项跟宿主，运行态不动
            if (m_pEditName && m_pEditName->text() != m_cur.strName && !m_pEditName->hasFocus()) {  // 20261031 ZJH 名字框没在编辑且与宿主不同：改成宿主的
                const QSignalBlocker blocker(m_pEditName.data());  // 20261031 ZJH 写回时不再触发交值信号
                m_pEditName->setText(m_cur.strName);               // 20261031 ZJH 写回宿主收拾后的名字
            }
        }
    }
    applyValidationVisuals();  // 20261031 ZJH 按交值结果重画着色与消息条
    refreshInstanceStatus();   // 20261031 ZJH 状态与按钮跟上
    refreshListStates();   // 20261020 ZJH 名字可能改了
    if (!bOk) {            // 20261031 ZJH 宿主拒了
        setStatus(tr("没生效：%1").arg(strErr), true);  // 20261031 ZJH 页脚报没生效的原因
        return;            // 20261031 ZJH 结束
    }
    if (!strErr.isEmpty()) {                        // 20261031 ZJH 生效了但有告警
        setStatus(tr("已生效，但%1").arg(strErr), true);  // 20261031 ZJH 页脚带上告警
        return;  // 20261031 ZJH 结束
    }
    setStatus(bWasRunning ? tr("已生效：按新参数重起了") : tr("已生效（已存盘）"), false);  // 20261031 ZJH 干净生效：运行中的说重起了，停着的说存盘了
}

// 20261031 ZJH 按校验结果给各编辑器着色、压灰、画名称列图标，再更新消息条
void CommPage::applyValidationVisuals() {
    const CommAbility a = commAbilityOf(m_cur, canEdit());   // 20261020 ZJH 能不能改
    const qreal dDpr = devicePixelRatioF();                  // 20261031 ZJH 图标按屏幕缩放比画
    for (auto it = m_mapEditors.begin(); it != m_mapEditors.end(); ++it) {  // 20261031 ZJH 逐个参数编辑器
        QWidget* pEditor = it.value();                       // 20261031 ZJH 这一项的编辑器
        if (!pEditor) continue;  // 20261031 ZJH 编辑器已被删：跳过
        const QString strLevel = commFieldLevel(m_valid, it.key());   // 20261020 ZJH 这一项的级别
        if (pEditor->property("commLevel").toString() != strLevel) {  // 20261031 ZJH 级别变了才重设，避免无谓重刷样式
            pEditor->setProperty("commLevel", strLevel);              // 20261031 ZJH 记下级别，样式表按它着色
            repolish(pEditor);  // 20261031 ZJH 让样式表按新属性重新求值
        }
        pEditor->setEnabled(a.bEdit && !m_valid.lstDisabled.contains(it.key()));   // 20261020 ZJH 压灰
        QTreeWidgetItem* pRow = m_mapParamItems.value(it.key());                   // 20261031 ZJH 这一项在参数树里的行
        if (pRow) {   // 20261020 ZJH 名称列的图标：错误红、警告琥珀（照 MERLIC 的单项图标）
            const ThemeTokens& t = Theme::instance().tokens();   // 20261028 ZJH P3-e：红 / 琥珀取令牌的面板圆点色（原写死 Bootstrap 红 / GitHub 琥珀）
            if (strLevel == QStringLiteral("error")) pRow->setIcon(0, dotIcon(t.colorNgText, dDpr));   // 20261028 ZJH 错误：NG 字色圆点
            else if (strLevel == QStringLiteral("warning")) pRow->setIcon(0, dotIcon(t.colorWarnText, dDpr));   // 20261028 ZJH 警告：警示字色圆点
            else pRow->setIcon(0, QIcon());                        // 20261031 ZJH 没问题：不带图标
        }
    }
    const CommBanner b = commBannerOf(m_valid, m_strApplyError);   // 20261020 ZJH 消息条
    m_strBannerLevel = b.strLevel;   // 20261028 ZJH P3-e：级别原样记下（没字也记，同原来先设属性再判空）
    // 20261020 ZJH 底色按级别（照 MERLIC 的黄色消息条；错误红、提示蓝）
    // 20261022 ZJH 界面 P1-e（审核 V8）：原来写死 Bootstrap 的浅粉 / 亮黄 / 浅蓝，暗色主题里是一块刺眼的浅色横幅（对页面 13:1）。
    // 20261028 ZJH P3-e（设计 §5）：P1-e 的「整块饱和填充 + 白字」再换成统一的行内横幅——淡底 + 左 3 px 色条 + 图标 + 一行字，
    // 三档（提示 / 警示 / 出错）的颜色全在全局样式表里按令牌给，切主题不用这里重设；没字横幅自己藏起
    InlineBanner::Level eLevel = InlineBanner::Level::Info;   // 20261028 ZJH 缺省提示
    if (b.strLevel == QStringLiteral("error")) eLevel = InlineBanner::Level::Error;          // 20261028 ZJH 错误
    else if (b.strLevel == QStringLiteral("warning")) eLevel = InlineBanner::Level::Warn;    // 20261028 ZJH 警告
    m_pBanner->setMessage(eLevel, b.strText);   // 20261028 ZJH 空字 = 藏起
}

// 20261031 ZJH 选中实例的运行态跟宿主，刷新状态行、圆点、按钮、提示
void CommPage::refreshInstanceStatus() {
    if (m_eKind != Kind::Instance || !m_pLblState) return;   // 20261020 ZJH 右栏不是实例
    CommUiInstance now;   // 20261020 ZJH 宿主此刻
    if (!currentInstance(&now)) return;                      // 20261031 ZJH 宿主那边没有了：不刷
    // 20261020 ZJH 运行态字段跟宿主；配置字段保留正在编辑的那一份
    for (CommUiInstance* p : {&m_cur, &m_applyCfg}) {
        p->eState = now.eState;  // 20261031 ZJH 运行态
        p->strError = now.strError;  // 20261031 ZJH 出错原因
        p->nGranted = now.nGranted;  // 20261031 ZJH 宿主实际给到的访问等级
        p->nQueued = now.nQueued;    // 20261031 ZJH 在排事件数
        p->nDropped = now.nDropped;  // 20261031 ZJH 丢弃事件数
        p->bPluginMissing = now.bPluginMissing;  // 20261031 ZJH 插件没加载
        p->bPoisoned = now.bPoisoned;            // 20261031 ZJH 插件异常过
        p->bEnabled = now.bEnabled;              // 20261031 ZJH 开机启动
    }
    const CommStatusView v = commStatusOf(m_cur);   // 20261020 ZJH 状态
    // 20261020 ZJH 运行中直接带上在排 / 丢弃（评审 B-I3：不只在悬停里）
    QString strText = v.strText;
    if (m_cur.eState == CommUiState::Running && !m_cur.bPluginMissing && !m_cur.bPoisoned) strText += tr("（事件在排 %1 · 丢弃 %2）").arg(m_cur.nQueued).arg(m_cur.nDropped);  // 20261031 ZJH 运行中才在文字里带计数
    m_pLblState->setText(strText);   // 20261028 ZJH P3-b：纯文字（圆点挪到左边的图标）
    if (m_pLblStateDot) {   // 20261028 ZJH 圆点：与左栏同一种实心点、同一套信号色，按标签所在屏的缩放比画
        const qreal dDotDpr = m_pLblStateDot->devicePixelRatioF();   // 20261028 ZJH 缩放比
        m_pLblStateDot->setPixmap(dotIcon(dotColor(v.eDot), dDotDpr).pixmap(QSize(12, 12), dDotDpr));   // 20261028 ZJH 12 px 实心点，按缩放比渲染成位图
    }
    m_pLblState->setProperty("plain", strText);              // 20261031 ZJH 原文另存属性，用例读
    m_pLblState->setToolTip(v.strTip);                       // 20261031 ZJH 悬停写开机起不起或出错原因
    const CommAbility a = commAbilityOf(m_cur, canEdit());   // 20261020 ZJH 能做什么
    // 20261020 ZJH 有错的改动没生效时不让起（起的会是上次生效的配置；照 MERLIC「有未保存改动不能启动」，评审 B）
    const bool bStart = a.bStart && !m_valid.hasError();
    m_pBtnStart->setEnabled(bStart);  // 20261031 ZJH 启动按钮
    m_pBtnStop->setEnabled(a.bStop);  // 20261031 ZJH 停止按钮
    m_pBtnRemove->setEnabled(a.bRemove);  // 20261031 ZJH 删除按钮
    if (m_pEditName) m_pEditName->setEnabled(a.bEdit);  // 20261031 ZJH 名字框
    if (m_pComboAccess) m_pComboAccess->setEnabled(a.bEdit);  // 20261031 ZJH 访问等级下拉
    if (m_pComboLog) m_pComboLog->setEnabled(a.bEdit);        // 20261031 ZJH 日志级别下拉
    for (auto it = m_mapEditors.begin(); it != m_mapEditors.end(); ++it) {  // 20261031 ZJH 各参数编辑器跟着能不能改
        if (it.value()) it.value()->setEnabled(a.bEdit && !m_valid.lstDisabled.contains(it.key()));  // 20261031 ZJH 能改且校验没压灰才可用
    }
    // 20261020 ZJH 提示行：做不了的原因优先；有错时说先改好；运行中能改时说「改了会重起」
    QString strHint = a.strWhyNot;
    if (strHint.isEmpty() && a.bStart && m_valid.hasError()) strHint = tr("有错的改动没生效：改好之后才能启动");  // 20261031 ZJH 能起但有错：说先改好
    if (strHint.isEmpty() && m_cur.eState == CommUiState::Running && a.bEdit) strHint = tr("运行中：改完停手 1.5 秒按新参数重起（断开重连一次）");  // 20261031 ZJH 运行中能改：说改了会断开重连一次
    m_pLblRunningHint->setText(strHint);  // 20261031 ZJH 写提示
    m_pLblRunningHint->setVisible(!strHint.isEmpty());  // 20261031 ZJH 没提示就藏起
    if (m_pLblAccessWarn) {   // 20261020 ZJH 含控制的常驻提示
        const QString strWarn = commAccessWarning(m_cur.nAccess);  // 20261031 ZJH 按访问等级取提示
        m_pLblAccessWarn->setText(strWarn);                        // 20261031 ZJH 写提示文字
        m_pLblAccessWarn->setVisible(!strWarn.isEmpty());          // 20261031 ZJH 没提示就藏起
    }
}

// 20261031 ZJH 从宿主取选中实例的日志重写日志框，人往上翻时不拽回底部
void CommPage::refreshLog() {
    if (m_eKind != Kind::Instance) return;   // 20261020 ZJH 右栏不是实例
    const QStringList lst = m_hooks.fnLog ? m_hooks.fnLog(m_nSelId) : QStringList();   // 20261020 ZJH 旧的在前
    QScrollBar* pBar = m_pLog->verticalScrollBar();            // 20261031 ZJH 日志框的竖滚动条
    const bool bAtBottom = pBar->value() >= pBar->maximum();   // 20261020 ZJH 原来在底：跟到底；不在底：留在原处（评审 A：人在往上翻看时不拽回去）
    const int nOld = pBar->value();  // 20261031 ZJH 记下原位置
    m_pLog->setPlainText(lst.join(QLatin1Char('\n')));         // 20261031 ZJH 整份重写
    pBar->setValue(bAtBottom ? pBar->maximum() : nOld);        // 20261031 ZJH 原来在底就跟到底，否则回原位
}

// ===========================================================================
// 启停、删除、添加
// ===========================================================================
// 20261031 ZJH 启动选中的实例，宿主会把开机启动一起记上
void CommPage::onStart() {
    if (m_eKind != Kind::Instance) return;  // 20261031 ZJH 选中的不是实例：没东西可起
    flushPending();   // 20261020 ZJH 先交改动（按新参数起）
    if (!canEdit()) {                       // 20261031 ZJH 没权限：不起
        setStatus(tr("没有「通讯设置」权限：没启动"), true);  // 20261031 ZJH 页脚报没权限
        return;       // 20261031 ZJH 不起
    }
    if (!m_hooks.fnStart) {                     // 20261031 ZJH 没接启动钩子：做不了
        setStatus(tr("没接通讯钩子：没启动"), true);      // 20261031 ZJH 页脚报缺钩子
        return;       // 20261031 ZJH 不起
    }
    QString strErr;   // 20261020 ZJH 起不来的原因 / 起来了但有的问题
    const bool bOk = m_hooks.fnStart(m_nSelId, &strErr);  // 20261031 ZJH 交宿主启动
    refreshInstanceStatus();  // 20261031 ZJH 状态与按钮跟上
    refreshListStates();      // 20261031 ZJH 左栏圆点跟上
    refreshLog();             // 20261031 ZJH 日志框跟上启动时写的日志
    if (!bOk) setStatus(tr("起不来：%1").arg(strErr), true);  // 20261031 ZJH 起不来：带原因
    else if (!strErr.isEmpty()) setStatus(tr("已启动，但%1").arg(strErr), true);  // 20261031 ZJH 起来了但有告警：带上告警
    else setStatus(tr("已启动（开机也起）"), false);               // 20261031 ZJH 干净起来：说明开机也起
}

// 20261031 ZJH 停止选中的实例，宿主会清掉开机启动
void CommPage::onStop() {
    if (m_eKind != Kind::Instance) return;  // 20261031 ZJH 选中的不是实例：没东西可停
    // 20261020 ZJH 先停、再交等着的改动（停着的改不重起；评审 A-M7：原来先交改动会多重起一次）
    commitFocusedEditor();
    m_pApplyTimer->stop();                  // 20261031 ZJH 防抖定时器停掉，等停完再交
    if (!canEdit()) {                       // 20261031 ZJH 没权限：不停
        setStatus(tr("没有「通讯设置」权限：没停止"), true);  // 20261031 ZJH 页脚报没权限
        return;  // 20261031 ZJH 不停
    }
    if (!m_hooks.fnStop) {                      // 20261031 ZJH 没接停止钩子：做不了
        setStatus(tr("没接通讯钩子：没停止"), true);      // 20261031 ZJH 页脚报缺钩子
        return;       // 20261031 ZJH 不停
    }
    QString strErr;   // 20261020 ZJH 停时的问题
    const bool bOk = m_hooks.fnStop(m_nSelId, &strErr);  // 20261031 ZJH 交宿主停止
    if (m_bDirty) applyNow();  // 20261020 ZJH 等着的改动：停着交，不重起（宿主那边已经停了；applyNow 的页脚由下面的「已停止」盖掉）
    refreshInstanceStatus();   // 20261020 ZJH 状态、按钮当场跟上（宿主的推送也会来）
    refreshListStates();       // 20261031 ZJH 左栏各行的状态圆点跟上
    refreshLog();              // 20261031 ZJH 日志框跟上停止时写的日志
    if (!bOk) setStatus(tr("没停成：%1").arg(strErr), true);   // 20261020 ZJH 评审 B-M16：原来「停止：%1」意思不清
    else if (!strErr.isEmpty()) setStatus(tr("已停止，但%1").arg(strErr), true);  // 20261031 ZJH 停成了但有告警：带上告警
    else setStatus(tr("已停止（开机不起）"), false);                // 20261031 ZJH 干净停下：说明开机也不再起
}

// 20261031 ZJH 删除选中的实例，bAskUser 为假时不弹确认框
void CommPage::onRemove(bool bAskUser) {
    if (m_eKind != Kind::Instance) return;  // 20261031 ZJH 选中的不是实例：没东西可删
    if (!canEdit()) {                       // 20261031 ZJH 没权限：不删，页脚说原因
        setStatus(tr("没有「通讯设置」权限：没删除"), true);  // 20261031 ZJH 页脚报没权限
        return;  // 20261031 ZJH 不删
    }
    // 20261020 ZJH 问一句（删了连参数一起没了）
    if (bAskUser) {
        // 20261031 ZJH 弹确认框，缺省按钮是「否」
        const auto eAns = QMessageBox::question(this, tr("删除实例"), tr("删除实例「%1」？它的参数一起删掉；运行中的先停。").arg(m_cur.strName),
                                                QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (eAns != QMessageBox::Yes) return;  // 20261031 ZJH 用户没点「是」：不删
    }
    if (!m_hooks.fnRemove) {                   // 20261031 ZJH 没接删除钩子：做不了
        setStatus(tr("没接通讯钩子：没删除"), true);     // 20261031 ZJH 页脚报缺钩子
        return;       // 20261031 ZJH 不删
    }
    QString strErr;   // 20261020 ZJH 原因
    const QString strName = m_cur.strName;  // 20261031 ZJH 先记下名字，删完后页脚报结果用
    CommUiInstance removed;   // 20261025 ZJH P2-b3b：删之前宿主的样子（含开机启动、运行态：撤销按它加回、在跑的再起）
    const bool bRecord = m_fnUndoRecord && undoRecordingNow() && commFindInstance(m_hooks, m_nSelId, &removed);  // 20261031 ZJH 此刻要登记撤销且找得到删前样子才登记
    if (!m_hooks.fnRemove(m_nSelId, &strErr)) {      // 20261031 ZJH 交宿主删，失败就报原因
        setStatus(tr("没删除：%1").arg(strErr), true);   // 20261020 ZJH 等着的改动留着（评审 A-M8）
        return;                // 20261031 ZJH 没删成：留在原处
    }
    m_bDirty = false;          // 20261020 ZJH 删掉了：没交的改动作废
    m_bEditInSetup = false;    // 20261031 ZJH 等着的改动没了，调机态登记标记跟着清
    if (bRecord) m_fnUndoRecord(commRemoveStep(m_hooks, removed));   // 20261025 ZJH P2-b3b：登记
    m_pApplyTimer->stop();     // 20261031 ZJH 防抖定时器停掉，不再交
    m_eKind = Kind::None;      // 20261031 ZJH 删完左栏不选任何一项
    rebuildList();         // 20261031 ZJH 左栏按宿主重建
    deferRebuildRight();   // 20261020 ZJH 从底部的按钮来：推迟一拍
    setStatus(strErr.isEmpty() ? tr("已删除「%1」").arg(strName) : tr("已删除「%1」，但%2").arg(strName, strErr), !strErr.isEmpty());  // 20261031 ZJH 页脚报删除结果，有告警就标红
}

// 20261031 ZJH 按插件名添加一个新实例，加完选中它、名字框聚焦
void CommPage::onAdd(const QString& strPlugin) {
    if (!canEdit()) {  // 20261031 ZJH 没权限：不加，页脚说原因
        setStatus(tr("没有「通讯设置」权限：没添加"), true);  // 20261031 ZJH 页脚报没权限
        return;        // 20261031 ZJH 不加
    }
    if (!m_hooks.fnAdd) {                       // 20261031 ZJH 没接添加钩子：做不了
        setStatus(tr("没接通讯钩子：没添加"), true);      // 20261031 ZJH 页脚报缺钩子
        return;       // 20261031 ZJH 不加
    }
    flushPending();   // 20261031 ZJH 先交掉上一个实例防抖中的改动
    QString strErr;   // 20261020 ZJH 原因
    const int nId = m_hooks.fnAdd(strPlugin, &strErr);  // 20261031 ZJH 交宿主添加，返回新实例编号，不大于 0 为失败
    if (nId <= 0) {   // 20261031 ZJH 没加成
        setStatus(tr("没添加：%1").arg(strErr), true);      // 20261031 ZJH 页脚报原因
        return;       // 20261031 ZJH 不往下走
    }
    if (m_fnUndoRecord && undoRecordingNow()) {   // 20261025 ZJH P2-b3b：登记（按宿主刚加上的样子：撤销删掉、重做按原编号加回）
        CommUiInstance added;                     // 20261031 ZJH 宿主刚加上的样子
        if (commFindInstance(m_hooks, nId, &added)) m_fnUndoRecord(commAddStep(m_hooks, added));  // 20261031 ZJH 找得到才登记撤销步
    }
    m_eKind = Kind::Instance;   // 20261020 ZJH 选中新实例
    m_nSelId = nId;             // 20261031 ZJH 记下新实例编号
    rebuildList();              // 20261031 ZJH 左栏重建，新实例会被选回
    rebuildRight();             // 20261020 ZJH 清掉上一个的问题（评审 A-M3）
    if (m_pEditName) {   // 20261020 ZJH 名字框聚焦、全选（多半要改个名字）
        m_pEditName->setFocus();  // 20261031 ZJH 名字框拿焦点
        m_pEditName->selectAll();  // 20261031 ZJH 全选，直接打字就能改名
    }
    setStatus(strErr.isEmpty() ? tr("已添加「%1」（停着；按「启动」起）").arg(m_cur.strName) : tr("已添加，但%1").arg(strErr), !strErr.isEmpty());  // 20261031 ZJH 页脚报添加结果，有告警标红
}

// ===========================================================================
// 公用
// ===========================================================================
// 20261031 ZJH 组合根接撤销栈：fnRecording 问此刻要不要登记，fnRecord 登记一步
void CommPage::setUndoRecorder(std::function<bool()> fnRecording, std::function<void(const CommUndoStep&)> fnRecord) {
    m_fnUndoRecording = std::move(fnRecording);  // 20261031 ZJH 记下问不问登记的钩子
    m_fnUndoRecord = std::move(fnRecord);        // 20261031 ZJH 记下登记钩子
}

// 20261031 ZJH 撤销 / 重做改了宿主之后，把页面状态与宿主重新对齐
void CommPage::resyncAfterUndo() {
    m_bDirty = false;           // 20261025 ZJH 没交的作废（撤之前已落过盘，剩下的只有交不了的）
    m_bEditInSetup = false;     // 20261031 ZJH 等着的改动作废，调机态登记标记跟着清
    m_pApplyTimer->stop();          // 20261031 ZJH 防抖定时器停掉
    m_valid = CommUiValidation{};   // 20261025 ZJH 有错的那一项跟着作废（rebuildRight 按宿主重新校验）
    m_strApplyError.clear();    // 20261031 ZJH 写回被拒的原因作废
    refreshListStates();        // 20261025 ZJH 左栏（加 / 删 / 改名）；选中的没了会置「没选」
    deferRebuildRight();        // 20261025 ZJH 右栏按宿主重建（推迟一拍：可能是右栏控件所在窗口的快捷键里来的）
}

// 20261031 ZJH 此刻改动要不要登记成撤销步
bool CommPage::undoRecordingNow() const {
    return m_fnUndoRecord && m_fnUndoRecording && m_fnUndoRecording();   // 20261025 ZJH 接了登记、且宿主说此刻要登记
}

// 20261031 ZJH 当前用户有没有「通讯设置」权限
bool CommPage::canEdit() const {
    return PermGuard::instance().can(Capability::EditComm);   // 20261020 ZJH 取舍 B-e
}

// 20261031 ZJH 选中实例此刻在宿主那边的样子，抄进 pOut
bool CommPage::currentInstance(CommUiInstance* pOut) const {
    if (m_eKind != Kind::Instance || !m_hooks.fnInstances) return false;   // 20261020 ZJH 选中的不是实例 / 没接钩子
    for (const CommUiInstance& i : m_hooks.fnInstances()) {                // 20261031 ZJH 按编号在宿主实例表里找
        if (i.nId == m_nSelId) {  // 20261031 ZJH 就是选中的那个
            *pOut = i;            // 20261031 ZJH 抄出去
            return true;          // 20261031 ZJH 找到了
        }
    }
    return false;   // 20261020 ZJH 没了
}

// 20261031 ZJH 页脚提示行写字，bError 为真标红
void CommPage::setStatus(const QString& strText, bool bError) {
    m_pLblStatus->setText(strText);        // 20261031 ZJH 页脚写字
    // 20261020 ZJH 出错标红；其余跟主题（20261028 ZJH P3-e：红取令牌 NG 文字色，原写死 Bootstrap 红；登记成跟主题的行内样式）
    if (bError) bindThemedColor(m_pLblStatus, &ThemeTokens::colorNgText);
    else clearThemedStyle(m_pLblStatus);   // 20261028 ZJH 没出错：清掉行内样式（回落常规字色）
}

// ===========================================================================
// 用例口子
// ===========================================================================
QStringList CommPage::rowsForTest() const {
    QStringList lst;   // 20261020 ZJH 各行
    // 20261031 ZJH 左栏各行写成 状态|编号|名称
    for (int i = 0; i < m_pList->topLevelItemCount(); ++i) {
        const QTreeWidgetItem* p = m_pList->topLevelItem(i);  // 20261031 ZJH 第 i 行
        lst << QStringLiteral("%1|%2|%3").arg(p->data(0, kRoleText).toString(), p->text(1), p->text(2));  // 20261031 ZJH 状态文字取自数据角色，另两列取显示文字
    }
    return lst;  // 20261031 ZJH 交回各行
}

// 20261031 ZJH 用例口子：按编号选中左栏的实例行
bool CommPage::selectInstanceForTest(int nId) {
    for (int i = 0; i < m_pList->topLevelItemCount(); ++i) {  // 20261031 ZJH 逐行找
        QTreeWidgetItem* p = m_pList->topLevelItem(i);        // 20261031 ZJH 第 i 行
        if (p->data(0, kRoleKind).toInt() == 2 && p->data(0, kRoleId).toInt() == nId) {  // 20261031 ZJH 种类为实例且编号对得上
            m_pList->setCurrentItem(p);   // 20261020 ZJH 与点那一行同一条路
            return true;                  // 20261031 ZJH 选中了
        }
    }
    return false;  // 20261031 ZJH 没有这个实例
}

// 20261031 ZJH 用例口子：按下标选中左栏的内置条目行
bool CommPage::selectBuiltinForTest(int nIndex) {
    for (int i = 0; i < m_pList->topLevelItemCount(); ++i) {  // 20261031 ZJH 逐行找
        QTreeWidgetItem* p = m_pList->topLevelItem(i);        // 20261031 ZJH 第 i 行
        if (p->data(0, kRoleKind).toInt() == 1 && p->data(0, kRoleId).toInt() == nIndex) {  // 20261031 ZJH 种类为内置条目且下标对得上
            m_pList->setCurrentItem(p);                       // 20261031 ZJH 与点那一行同一条路
            return true;  // 20261031 ZJH 选中了
        }
    }
    return false;         // 20261031 ZJH 没有这个内置条目
}

// 20261031 ZJH 用例口子：添加菜单各项写成 文字|可用
QStringList CommPage::addMenuForTest() const {
    const_cast<CommPage*>(this)->fillAddMenu();   // 20261020 ZJH 与弹出前同一条路
    QStringList lst;  // 20261031 ZJH 各项
    for (QAction* p : m_pBtnAdd->menu()->actions()) lst << QStringLiteral("%1|%2").arg(p->text()).arg(p->isEnabled() ? 1 : 0);  // 20261031 ZJH 可用写 1，灰着写 0
    return lst;       // 20261031 ZJH 交回各项
}

// 20261031 ZJH 用例口子：照菜单点一项添加，交回新实例编号，做不了交回 0
int CommPage::addInstanceForTest(const QString& strPlugin) {
    fillAddMenu();   // 20261020 ZJH 找菜单里的那一项（灰着 = 做不了）
    for (QAction* p : m_pBtnAdd->menu()->actions()) {  // 20261031 ZJH 逐项找
        if (p->text().startsWith(strPlugin + QStringLiteral("  ")) && p->isEnabled()) {  // 20261031 ZJH 文字以插件名加两个空格开头且可用
            p->trigger();  // 20261031 ZJH 与用户点菜单同一条路
            return m_eKind == Kind::Instance ? m_nSelId : 0;  // 20261031 ZJH 加成了就是选中的编号
        }
    }
    return 0;  // 20261031 ZJH 菜单里没有或灰着
}

// 20261031 ZJH 用例口子：参数树各组标题
QStringList CommPage::groupTitlesForTest() const {
    QStringList lst;  // 20261031 ZJH 各组标题
    if (!m_pParamTree) return lst;  // 20261031 ZJH 还没建参数树：空表
    for (int i = 0; i < m_pParamTree->topLevelItemCount(); ++i) lst << m_pParamTree->topLevelItem(i)->text(0);  // 20261031 ZJH 逐组取第 0 列标题
    return lst;                     // 20261031 ZJH 交回标题
}

// 20261031 ZJH 用例口子：参数树各行写成 组|项名|键
QStringList CommPage::paramRowsForTest() const {
    QStringList lst;  // 20261031 ZJH 各行
    if (!m_pParamTree) return lst;  // 20261031 ZJH 还没建参数树：空表
    for (int i = 0; i < m_pParamTree->topLevelItemCount(); ++i) {  // 20261031 ZJH 逐组
        const QTreeWidgetItem* g = m_pParamTree->topLevelItem(i);  // 20261031 ZJH 第 i 组
        for (int j = 0; j < g->childCount(); ++j) lst << QStringLiteral("%1|%2|%3").arg(g->text(0), g->child(j)->text(0), g->child(j)->data(0, Qt::UserRole).toString());  // 20261031 ZJH 逐项写出组名、项名与存在数据里的键
    }
    return lst;  // 20261031 ZJH 交回各行
}

// 20261031 ZJH 用例口子：按编辑器种类设一项参数的值，走与用户改同一条交值路
bool CommPage::setParamForTest(const QString& strKey, const QVariant& v) {
    QWidget* pEditor = m_mapEditors.value(strKey);   // 20261020 ZJH 编辑器
    if (!pEditor || !pEditor->isEnabled()) return false;  // 20261031 ZJH 没这项或压灰：设不了
    if (auto* p = qobject_cast<QSpinBox*>(pEditor)) p->setValue(v.toInt());  // 20261031 ZJH 整数框
    else if (auto* p2 = qobject_cast<QDoubleSpinBox*>(pEditor)) p2->setValue(v.toDouble());  // 20261031 ZJH 实数框
    else if (auto* p3 = qobject_cast<QCheckBox*>(pEditor)) p3->setChecked(v.toBool());       // 20261031 ZJH 勾选框
    else if (auto* p4 = qobject_cast<QComboBox*>(pEditor)) p4->setCurrentIndex(v.toInt());   // 20261031 ZJH 下拉，v 是下标
    else if (auto* p5 = qobject_cast<QLineEdit*>(pEditor)) {  // 20261031 ZJH 文本框：设字后手动发交值信号
        p5->setText(v.toString());    // 20261031 ZJH 写入文字
        emit p5->editingFinished();   // 20261020 ZJH 同回车 / 失焦
    }
    return true;                      // 20261031 ZJH 设成了
}

// 20261031 ZJH 用例口子：只在文本框里打字不交值，交值等之后失焦
bool CommPage::typeParamForTest(const QString& strKey, const QString& strText) {
    auto* p = qobject_cast<QLineEdit*>(m_mapEditors.value(strKey).data());   // 20261020 ZJH 只管文本框
    if (!p || !p->isEnabled()) return false;  // 20261031 ZJH 不是文本框或压灰：打不了
    p->setFocus();          // 20261020 ZJH 拿到焦点（交值靠之后失焦）
    p->setText(strText);    // 20261020 ZJH 打了字、不按回车
    return p->hasFocus();   // 20261020 ZJH 焦点没落上（窗口不是活动窗口）：这个口子测不了失焦交值，如实返回假
}

// 20261031 ZJH 用例口子：改实例名，同回车交值
bool CommPage::setNameForTest(const QString& strName) {
    if (!m_pEditName || !m_pEditName->isEnabled()) return false;  // 20261031 ZJH 没有名字框或压灰：改不了
    m_pEditName->setText(strName);  // 20261031 ZJH 写入新名字
    emit m_pEditName->editingFinished();  // 20261031 ZJH 同回车 / 失焦交值
    return true;                    // 20261031 ZJH 改成了
}

// 20261031 ZJH 用例口子：名字框此刻的字
QString CommPage::nameTextForTest() const {
    return m_pEditName ? m_pEditName->text() : QString();   // 20261020 ZJH 名字框此刻的字
}

// 20261031 ZJH 用例口子：按位掩码选访问等级
bool CommPage::setAccessForTest(quint32 nAccess) {
    if (!m_pComboAccess || !m_pComboAccess->isEnabled()) return false;  // 20261031 ZJH 没有下拉或压灰：选不了
    const int nIndex = m_pComboAccess->findData(nAccess);               // 20261031 ZJH 按项数据找这个等级
    if (nIndex < 0) return false;  // 20261031 ZJH 插件不支持这个等级
    m_pComboAccess->setCurrentIndex(nIndex);  // 20261031 ZJH 与用户选同一条路
    return true;                   // 20261031 ZJH 选成了
}

// 20261031 ZJH 用例口子：访问等级下拉的各项文字
QStringList CommPage::accessChoicesForTest() const {
    QStringList lst;  // 20261031 ZJH 各项文字
    if (!m_pComboAccess) return lst;  // 20261031 ZJH 还没建下拉：空表
    for (int i = 0; i < m_pComboAccess->count(); ++i) lst << m_pComboAccess->itemText(i);  // 20261031 ZJH 逐项取文字
    return lst;                       // 20261031 ZJH 交回各项
}

// 20261031 ZJH 用例口子：点「启动」
bool CommPage::startForTest() {
    if (m_pBottom->isHidden() || !m_pBtnStart->isEnabled()) return false;  // 20261031 ZJH 底部隐藏或按钮灰着：点不了
    m_pBtnStart->click();  // 20261031 ZJH 与用户点按钮同一条路
    return true;           // 20261031 ZJH 点了
}

// 20261031 ZJH 用例口子：点「停止」
bool CommPage::stopForTest() {
    if (m_pBottom->isHidden() || !m_pBtnStop->isEnabled()) return false;  // 20261031 ZJH 底部隐藏或按钮灰着：点不了
    m_pBtnStop->click();  // 20261031 ZJH 与用户点按钮同一条路
    return true;          // 20261031 ZJH 点了
}

// 20261031 ZJH 用例口子：删除，不弹确认框
bool CommPage::removeForTest() {
    if (m_pBottom->isHidden() || !m_pBtnRemove->isEnabled()) return false;  // 20261031 ZJH 底部隐藏或按钮灰着：删不了
    onRemove(false);   // 20261020 ZJH 替人答「删」
    return true;       // 20261031 ZJH 走了删除
}

// 20261031 ZJH 用例口子：消息条的字
QString CommPage::bannerTextForTest() const {
    return (!m_pBottom->isHidden() && !m_pBanner->isHidden()) ? m_pBanner->text() : QString();   // 20261028 ZJH 底部区与横幅都露着才交回横幅的字（用例读）
}

// 20261031 ZJH 用例口子：消息条的级别原样
QString CommPage::bannerLevelForTest() const {
    return m_strBannerLevel;   // 20261028 ZJH P3-e：横幅自己的属性是 info / warn / error，用例要的是模型的原样
}

// 20261031 ZJH 用例口子：一项编辑器的着色级别
QString CommPage::fieldLevelForTest(const QString& strKey) const {
    QWidget* p = m_mapEditors.value(strKey);  // 20261031 ZJH 这一项的编辑器
    return p ? p->property("commLevel").toString() : QString();  // 20261031 ZJH 取编辑器上记的级别属性，没有就空
}

// 20261031 ZJH 用例口子：一项编辑器可不可改
bool CommPage::fieldEnabledForTest(const QString& strKey) const {
    QWidget* p = m_mapEditors.value(strKey);  // 20261031 ZJH 这一项的编辑器
    return p && p->isEnabled();               // 20261031 ZJH 有且没压灰
}

// 20261031 ZJH 用例口子：按编辑器种类读一项的当前值
QVariant CommPage::fieldValueForTest(const QString& strKey) const {
    QWidget* pEditor = m_mapEditors.value(strKey);   // 20261020 ZJH 编辑器
    if (auto* p = qobject_cast<QSpinBox*>(pEditor)) return p->value();  // 20261031 ZJH 整数框的值
    if (auto* p2 = qobject_cast<QDoubleSpinBox*>(pEditor)) return p2->value();  // 20261031 ZJH 实数框的值
    if (auto* p3 = qobject_cast<QCheckBox*>(pEditor)) return p3->isChecked();   // 20261031 ZJH 勾选框的值
    if (auto* p4 = qobject_cast<QComboBox*>(pEditor)) return p4->currentIndex();  // 20261031 ZJH 下拉读下标
    if (auto* p5 = qobject_cast<QLineEdit*>(pEditor)) return p5->text();          // 20261031 ZJH 文本框的字
    return QVariant();  // 20261031 ZJH 没有这一项
}

// 20261031 ZJH 用例口子：编辑器的种类与特征写成一串文字
QString CommPage::editorTraitsForTest(const QString& strKey) const {
    QWidget* pEditor = m_mapEditors.value(strKey);   // 20261020 ZJH 编辑器
    if (auto* p = qobject_cast<QSpinBox*>(pEditor)) return QStringLiteral("int|%1|%2..%3").arg(p->suffix()).arg(p->minimum()).arg(p->maximum());  // 20261031 ZJH 整数框：后缀与范围
    if (auto* p2 = qobject_cast<QDoubleSpinBox*>(pEditor)) return QStringLiteral("real|%1|%2|%3").arg(p2->suffix()).arg(p2->decimals()).arg(p2->singleStep());  // 20261031 ZJH 实数框：后缀、小数位、步长
    if (qobject_cast<QCheckBox*>(pEditor)) return QStringLiteral("bool");  // 20261031 ZJH 勾选框
    if (auto* p4 = qobject_cast<QComboBox*>(pEditor)) {                    // 20261031 ZJH 下拉：列出各项
        QStringList lst;   // 20261020 ZJH 选项
        for (int i = 0; i < p4->count(); ++i) lst << p4->itemText(i);      // 20261031 ZJH 逐项取文字
        return QStringLiteral("enum|") + lst.join(QLatin1Char(','));       // 20261031 ZJH 用逗号连起来
    }
    if (auto* p5 = qobject_cast<QLineEdit*>(pEditor)) {                    // 20261031 ZJH 文本框：分密码、带浏览按钮、普通三种
        if (p5->echoMode() == QLineEdit::Password) return QStringLiteral("password");   // 20261020 ZJH 密码框
        // 20261020 ZJH Q15f 评审 B-I3：带「选目录 / 选文件」按钮的写成 text|<提示>|<按钮可用>
        for (QAction* pAct : p5->actions()) {  // 20261031 ZJH 找带浏览按钮的动作
            if (pAct->objectName() == QStringLiteral("commParamBrowse_") + strKey) {    // 20261031 ZJH 动作名对得上这一项
                return QStringLiteral("text|%1|%2").arg(pAct->property("widget").toString()).arg(p5->isEnabled() ? 1 : 0);  // 20261031 ZJH 带上提示种类与按钮可用
            }
        }
        return QStringLiteral("text");   // 20261020 ZJH 普通文字框
    }
    return QString();                    // 20261031 ZJH 没有这一项
}

// 20261031 ZJH 用例口子：页脚提示行的字
QString CommPage::statusTextForTest() const {
    return m_pLblStatus->text();  // 20261031 ZJH 页脚的字
}

// 20261031 ZJH 用例口子：插件参数段状态行的原文
QString CommPage::stateTextForTest() const {
    return m_pLblState ? m_pLblState->property("plain").toString() : QString();  // 20261031 ZJH 取不带格式的原文属性
}

// 20261031 ZJH 用例口子：含控制的常驻提示，没显示就空
QString CommPage::accessWarningForTest() const {
    return (m_pLblAccessWarn && !m_pLblAccessWarn->isHidden()) ? m_pLblAccessWarn->text() : QString();  // 20261031 ZJH 露着才交回
}

// 20261031 ZJH 用例口子：运行中改参数的提示，没显示就空
QString CommPage::runningHintForTest() const {
    return (!m_pBottom->isHidden() && !m_pLblRunningHint->isHidden()) ? m_pLblRunningHint->text() : QString();  // 20261031 ZJH 底部与提示都露着才交回
}

// 20261031 ZJH 用例口子：内置条目说明的字
QString CommPage::builtinTextForTest() const {
    return m_pLblBuiltin ? m_pLblBuiltin->text() : QString();  // 20261031 ZJH 没选内置条目时为空
}

// 20261031 ZJH 用例口子：配置读坏过的提示，没显示就空
QString CommPage::configNoteForTest() const {
    return m_pLblConfigNote->isHidden() ? QString() : m_pLblConfigNote->text();  // 20261031 ZJH 露着才交回
}

// 20261031 ZJH 用例口子：有没有还没交掉的改动
bool CommPage::pendingForTest() const {
    return m_bDirty || m_pApplyTimer->isActive();  // 20261031 ZJH 记着改了或防抖定时器在走
}

// 20261031 ZJH 用例口子：日志框各行，空行不要
QStringList CommPage::logLinesForTest() const {
    return m_pLog->toPlainText().split(QLatin1Char('\n'), Qt::SkipEmptyParts);  // 20261031 ZJH 按换行拆开
}

// 20261031 ZJH 用例口子：按名字问某个按钮能不能点
bool CommPage::buttonEnabledForTest(const QString& strWhich) const {
    const bool bBottom = !m_pBottom->isHidden();   // 20261020 ZJH 底部（只有实例才有）
    if (strWhich == QStringLiteral("start")) return bBottom && m_pBtnStart->isEnabled();  // 20261031 ZJH 启动
    if (strWhich == QStringLiteral("stop")) return bBottom && m_pBtnStop->isEnabled();    // 20261031 ZJH 停止
    if (strWhich == QStringLiteral("remove")) return bBottom && m_pBtnRemove->isEnabled();  // 20261031 ZJH 删除
    if (strWhich == QStringLiteral("add")) return m_pBtnAdd->isEnabled();                   // 20261031 ZJH 添加，不在底部
    if (strWhich == QStringLiteral("rescan")) return m_pBtnRescan->isEnabled();             // 20261031 ZJH 刷新，不在底部
    return false;  // 20261031 ZJH 不认识的按钮名
}

}   // namespace quartz::ui
