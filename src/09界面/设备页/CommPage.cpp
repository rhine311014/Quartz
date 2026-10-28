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
    while (it.hasNext()) {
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
    w->setFocusPolicy(Qt::StrongFocus);
    w->installEventFilter(new WheelGuard(w));
}

// 20261020 ZJH 换一个动态属性后让样式表重新求值
void repolish(QWidget* w) {
    w->style()->unpolish(w);
    w->style()->polish(w);
}

// 20261020 ZJH 单位后缀：插件写的「Hz」前面补一个空格（数值框里显示「2.5 Hz」，不是「2.5Hz」）
QString suffixShown(const QString& strSuffix) {
    if (strSuffix.isEmpty() || strSuffix.startsWith(QLatin1Char(' '))) return strSuffix;   // 20261020 ZJH 没有 / 已带空格
    return QLatin1Char(' ') + strSuffix;
}

// 20261020 ZJH 实数框的小数位：按步长的小数位（0.5 → 1、0.01 → 2），没写步长 3 位
int decimalsOf(double dStep) {
    if (dStep <= 0.0) return 3;   // 20261020 ZJH 没写步长
    const QString s = QString::number(dStep, 'f', 6);   // 20261020 ZJH 固定 6 位再去掉尾零
    const qsizetype nDot = s.indexOf(QLatin1Char('.'));
    int n = 0;   // 20261020 ZJH 有效小数位
    for (qsizetype i = s.size() - 1; i > nDot; --i) {
        if (s[i] != QLatin1Char('0')) { n = static_cast<int>(i - nDot); break; }
    }
    return std::max(1, n);   // 20261020 ZJH 整数步长也留 1 位
}

// 20261020 ZJH 一个 JSON 值的显示文字（枚举选项没标题时、插件没加载时的原样参数）
QString jsonShown(const QJsonValue& v) {
    if (v.isString()) return v.toString();
    if (v.isBool()) return v.toBool() ? QStringLiteral("true") : QStringLiteral("false");
    if (v.isDouble()) return QString::number(v.toDouble(), 'g', 12);
    return QString();
}

// 20261020 ZJH 两份实例的配置一不一样（名字、访问等级、日志级别、参数）
bool sameConfig(const CommUiInstance& a, const CommUiInstance& b) {
    return a.strName == b.strName && a.nAccess == b.nAccess && a.strLogLevel == b.strLogLevel && a.objParams == b.objParams;
}

// 20261020 ZJH 把宿主那一份的配置项抄进 dst（运行态字段不动）
void copyConfig(CommUiInstance* pDst, const CommUiInstance& src) {
    pDst->strName = src.strName;
    pDst->nAccess = src.nAccess;
    pDst->strLogLevel = src.strLogLevel;
    pDst->objParams = src.objParams;
}

}   // namespace

CommPage::CommPage(CommHooks hooks, QWidget* pParent) : QWidget(pParent), m_hooks(std::move(hooks)) {
    auto* pLay = new QVBoxLayout(this);   // 20261020 ZJH 整页：左右分栏 + 页脚
    auto* pSplit = new QSplitter(Qt::Horizontal, this);
    // ---- 左栏 ----
    auto* pLeft = new QWidget(pSplit);
    auto* pLeftLay = new QVBoxLayout(pLeft);
    auto* pHead = new QHBoxLayout();   // 20261020 ZJH 标题 + 刷新
    auto* pTitle = new QLabel(tr("插件实例"), pLeft);
    pTitle->setStyleSheet(QStringLiteral("font-weight: bold;"));
    pHead->addWidget(pTitle);
    pHead->addStretch();
    m_pBtnRescan = new QPushButton(tr("刷新"), pLeft);
    m_pBtnRescan->setToolTip(tr("再扫一遍插件目录（新放进 plugins/comm 的插件），刷新实例"));
    pHead->addWidget(m_pBtnRescan);
    pLeftLay->addLayout(pHead);
    m_pLblConfigNote = new QLabel(pLeft);   // 20261020 ZJH 配置读坏过的提示（评审 B-I4）
    m_pLblConfigNote->setWordWrap(true);
    bindThemedColor(m_pLblConfigNote, &ThemeTokens::colorWarnText);   // 20261028 ZJH P3-e：琥珀字取令牌（原写死 GitHub 琥珀），切主题跟着换
    m_pLblConfigNote->setVisible(false);
    pLeftLay->addWidget(m_pLblConfigNote);
    m_pList = new QTreeWidget(pLeft);   // 20261020 ZJH 三列：状态 / 编号 / 名称
    m_pList->setColumnCount(3);
    m_pList->setHeaderLabels({tr("状态"), tr("编号"), tr("名称")});
    m_pList->setRootIsDecorated(false);
    m_pList->setSelectionMode(QAbstractItemView::SingleSelection);
    m_pList->setContextMenuPolicy(Qt::CustomContextMenu);
    m_pList->header()->setSectionResizeMode(QHeaderView::Interactive);   // 20261020 ZJH 不用按内容算列宽（记忆：自动列宽 O(n²)）
    m_pList->setColumnWidth(0, 52);
    m_pList->setColumnWidth(1, 52);
    pLeftLay->addWidget(m_pList, 1);
    m_pBtnAdd = new QPushButton(tr("添加插件实例"), pLeft);                    // 20261028 ZJH P3-b：字里去掉了 ＋
    m_pBtnAdd->setIcon(themedIcon(QString::fromLatin1(icons::kAdd)));          // 20261028 ZJH P3-b：加号图标（原字前的 ＋）
    auto* pAddMenu = new QMenu(m_pBtnAdd);   // 20261020 ZJH 弹出插件清单（每次弹出前现取）
    pAddMenu->setToolTipsVisible(true);
    m_pBtnAdd->setMenu(pAddMenu);
    pLeftLay->addWidget(m_pBtnAdd);
    // ---- 右栏：滚动区（参数段）+ 固定在底部的消息条、提示、按钮、日志（照 MERLIC，评审 B-I2）----
    auto* pRight = new QWidget(pSplit);
    auto* pRightLay = new QVBoxLayout(pRight);
    pRightLay->setContentsMargins(0, 0, 0, 0);
    m_pScroll = new QScrollArea(pRight);
    m_pScroll->setWidgetResizable(true);
    m_pRightInner = new QWidget();
    m_pScroll->setWidget(m_pRightInner);
    pRightLay->addWidget(m_pScroll, 1);
    m_pBottom = new QWidget(pRight);
    auto* pBottomLay = new QVBoxLayout(m_pBottom);
    pBottomLay->setContentsMargins(0, 0, 0, 0);
    m_pBanner = new InlineBanner(m_pBottom);   // 20261020 ZJH 消息条（20261028 ZJH P3-e：统一的行内横幅，没字自己藏起）
    pBottomLay->addWidget(m_pBanner);            // 20261028 ZJH 消息条摆进底部区
    m_pLblRunningHint = new QLabel(m_pBottom);   // 20261020 ZJH 提示行
    m_pLblRunningHint->setWordWrap(true);
    m_pLblRunningHint->setVisible(false);
    pBottomLay->addWidget(m_pLblRunningHint);
    auto* pBtns = new QHBoxLayout();
    m_pBtnStart = new QPushButton(tr("启动"), m_pBottom);
    m_pBtnStop = new QPushButton(tr("停止"), m_pBottom);
    m_pBtnRemove = new QPushButton(tr("删除"), m_pBottom);
    setButtonTone(m_pBtnRemove, ButtonTone::Danger);   // 20261028 ZJH P3-e（审核 V9）：删除实例不可轻点——红描边红字
    m_pBtnStart->setToolTip(tr("起这个实例，开机也起"));
    m_pBtnStop->setToolTip(tr("停这个实例，开机不起"));
    pBtns->addWidget(m_pBtnStart);
    pBtns->addWidget(m_pBtnStop);
    pBtns->addStretch();
    pBtns->addWidget(m_pBtnRemove);
    pBottomLay->addLayout(pBtns);
    pBottomLay->addWidget(new QLabel(tr("实例日志（最近 200 条）"), m_pBottom));
    m_pLog = new QPlainTextEdit(m_pBottom);   // 20261020 ZJH 实例日志
    m_pLog->setReadOnly(true);
    m_pLog->setMaximumBlockCount(200);
    m_pLog->setFixedHeight(130);
    pBottomLay->addWidget(m_pLog);
    m_pBottom->setVisible(false);
    pRightLay->addWidget(m_pBottom);
    pSplit->addWidget(pLeft);
    pSplit->addWidget(pRight);
    pSplit->setStretchFactor(0, 0);
    pSplit->setStretchFactor(1, 1);
    pSplit->setSizes({320, 900});
    pLay->addWidget(pSplit, 1);
    m_pLblStatus = new QLabel(this);   // 20261020 ZJH 页脚
    m_pLblStatus->setWordWrap(true);
    pLay->addWidget(m_pLblStatus);
    // ---- 计时器 ----
    m_pApplyTimer = new QTimer(this);   // 20261020 ZJH 停手再生效（间隔按运行状态定）
    m_pApplyTimer->setSingleShot(true);
    connect(m_pApplyTimer, &QTimer::timeout, this, &CommPage::applyNow);
    m_pTickTimer = new QTimer(this);    // 20261020 ZJH 页可见时 1 s 刷一次计数（取舍 B-i）
    m_pTickTimer->setInterval(1000);
    connect(m_pTickTimer, &QTimer::timeout, this, [this] {
        refreshListStates();
        if (m_eKind == Kind::Builtin) rebuildRight();   // 20261020 ZJH 内置条目的连接状态跟着（评审 A：原来选中后就不刷）
        else refreshInstanceStatus();
    });
    // ---- 信号 ----
    connect(m_pList, &QTreeWidget::itemSelectionChanged, this, &CommPage::onSelectionChanged);
    connect(m_pList, &QTreeWidget::customContextMenuRequested, this, &CommPage::showListMenu);
    connect(pAddMenu, &QMenu::aboutToShow, this, &CommPage::fillAddMenu);
    connect(m_pBtnStart, &QPushButton::clicked, this, &CommPage::onStart);
    connect(m_pBtnStop, &QPushButton::clicked, this, &CommPage::onStop);
    connect(m_pBtnRemove, &QPushButton::clicked, this, [this] { onRemove(true); });
    connect(m_pBtnRescan, &QPushButton::clicked, this, [this] {
        // 20261020 ZJH 再扫会加载新的 DLL：要「通讯设置」权限（评审 A）
        if (!canEdit()) {
            setStatus(tr("没有「通讯设置」权限：没刷新"), true);
            return;
        }
        flushPending();                                     // 20261020 ZJH 先交改动
        if (m_hooks.fnRescan) m_hooks.fnRescan();           // 20261020 ZJH 再扫插件目录
        refresh();
        setStatus(tr("已刷新"), false);
    });
    // 20261028 ZJH P3-e：圆点、内置条目灰字、参数行图标是按令牌现画的（不是样式表），切主题当场按新令牌重画（原来要等下一拍刷新）
    connect(&Theme::instance(), &Theme::changed, this, [this] {
        refreshListStates();                                  // 20261028 ZJH 左栏圆点与灰字
        if (m_eKind == Kind::Instance) {                      // 20261028 ZJH 右栏是实例：状态行圆点、参数行图标
            refreshInstanceStatus();                          // 20261028 ZJH 状态行圆点按新令牌重画
            applyValidationVisuals();                         // 20261028 ZJH 参数行的校验图标按新令牌重画
        }
    });
    rebuildList();
    rebuildRight();
}

// ===========================================================================
// 刷新与宿主推送
// ===========================================================================
void CommPage::refresh() {
    flushPending();   // 20261020 ZJH 先交掉防抖中的改动
    rebuildList();
    rebuildRight();
    m_pBtnAdd->setEnabled(canEdit());      // 20261020 ZJH 没权限不能加
    m_pBtnRescan->setEnabled(canEdit());   // 20261020 ZJH 没权限不能再扫
}

void CommPage::onInstancesChanged() {
    if (!isVisible()) return;       // 20261020 ZJH Q15b 评审 A-M12：页看不见不刷（切进来时 setActive 整页刷）
    const Kind eBefore = m_eKind;   // 20261020 ZJH 刷列表之前选中的是什么
    refreshListStates();            // 20261020 ZJH 列表跟上（增删、改名、状态；选中的实例没了 rebuildList 会置「没选」）
    // 20261020 ZJH Q15b 评审 A-M1 / B-I5：选中的实例被别处删了：右栏重建（不留着一个已经不存在的实例）
    if (eBefore == Kind::Instance && m_eKind != Kind::Instance) {
        m_bDirty = false;
        m_bEditInSetup = false;   // 20261025 ZJH P2-b3b：等着的改动作废了
        m_pApplyTimer->stop();
        deferRebuildRight();
        return;
    }
    if (m_eKind != Kind::Instance) return;   // 20261020 ZJH 右栏不是实例：不用管
    CommUiInstance now;   // 20261020 ZJH 宿主此刻的样子
    if (!currentInstance(&now)) return;
    refreshInstanceStatus();   // 20261020 ZJH 状态、按钮
    // 20261020 ZJH 配置被别处改了，而这边没有正在编辑的：编辑器跟上（有等着生效的改动、或焦点在右栏里，都不动：免得冲掉）
    QWidget* pFocus = QApplication::focusWidget();   // 20261020 ZJH 此刻的焦点
    const bool bEditing = m_bDirty || m_pApplyTimer->isActive() || m_valid.hasError() || (pFocus && m_pRightInner && m_pRightInner->isAncestorOf(pFocus));
    if (!sameConfig(now, m_cur) && !bEditing) deferRebuildRight();
}

void CommPage::onLogChanged(int nId) {
    if (isVisible() && m_eKind == Kind::Instance && nId == m_nSelId) refreshLog();   // 20261020 ZJH 只刷选中的那个；页看不见不刷（评审 A-M12）
}

void CommPage::commitFocusedEditor() {
    // 20261020 ZJH 有焦点、打过字没交的编辑框：清焦点会同步发 editingFinished / 数值框交值
    QWidget* pFocus = QApplication::focusWidget();
    if (pFocus && m_pRightInner && m_pRightInner->isAncestorOf(pFocus)) pFocus->clearFocus();
}

void CommPage::flushPending() {
    commitFocusedEditor();      // 20261020 ZJH 先让打了没交的字交
    if (m_bDirty) applyNow();   // 20261020 ZJH 等着生效的改动当场交
}

void CommPage::setActive(bool bOn) {
    if (bOn) {
        refresh();               // 20261020 ZJH 切进来：按宿主现况刷
        m_pTickTimer->start();   // 20261020 ZJH 1 s 刷计数
        return;
    }
    m_pTickTimer->stop();   // 20261020 ZJH 看不见：停刷
    flushPending();         // 20261020 ZJH 交掉改动
}

// ===========================================================================
// 左栏
// ===========================================================================
void CommPage::refreshConfigNote() {
    const QString strNote = m_hooks.fnConfigNote ? m_hooks.fnConfigNote() : QString();   // 20261020 ZJH 读坏过的提示
    m_pLblConfigNote->setText(strNote);
    m_pLblConfigNote->setVisible(!strNote.isEmpty());
}

void CommPage::rebuildList() {
    const QSignalBlocker blocker(m_pList);   // 20261020 ZJH 重建时不触发换选中
    m_pList->clear();
    const qreal dDpr = devicePixelRatioF();  // 20261020 ZJH 圆点按屏幕倍率画
    QTreeWidgetItem* pSel = nullptr;         // 20261020 ZJH 要选回的那一行
    // 20261020 ZJH 内置条目（灰字、斜体：只读）
    const QVector<CommUiBuiltin> vecBuiltins = m_hooks.fnBuiltins ? m_hooks.fnBuiltins() : QVector<CommUiBuiltin>();
    for (int i = 0; i < vecBuiltins.size(); ++i) {
        const CommStatusView v = commBuiltinStatus(vecBuiltins[i]);   // 20261020 ZJH 状态
        auto* pItem = new QTreeWidgetItem(m_pList);
        pItem->setIcon(0, dotIcon(dotColor(v.eDot), dDpr));
        pItem->setToolTip(0, v.strText);
        pItem->setText(2, vecBuiltins[i].strTitle);
        pItem->setToolTip(2, tr("内置：配置在本机的配置文件里，这里只看状态"));
        QFont f = pItem->font(2);
        f.setItalic(true);
        pItem->setFont(2, f);
        pItem->setForeground(2, Theme::instance().tokens().colorTextDim);   // 20261020 ZJH 灰字（评审 B：设计说的灰字；20261028 ZJH P3-e：取令牌次要字色，原写死 GitHub 灰）
        pItem->setData(0, kRoleKind, 1);
        pItem->setData(0, kRoleId, i);
        pItem->setData(0, kRoleText, v.strText);
        if (m_eKind == Kind::Builtin && m_nSelBuiltin == i) pSel = pItem;
    }
    // 20261020 ZJH 实例（按编号）
    const QVector<CommUiInstance> vecInst = m_hooks.fnInstances ? m_hooks.fnInstances() : QVector<CommUiInstance>();
    for (const CommUiInstance& inst : vecInst) {
        const CommStatusView v = commStatusOf(inst);   // 20261020 ZJH 状态
        auto* pItem = new QTreeWidgetItem(m_pList);
        pItem->setIcon(0, dotIcon(dotColor(v.eDot), dDpr));
        pItem->setToolTip(0, v.strTip.isEmpty() ? v.strText : v.strText + QLatin1Char('\n') + v.strTip);
        pItem->setText(1, QString::number(inst.nId));
        pItem->setText(2, inst.strName);
        pItem->setToolTip(2, tr("插件 %1\n右键：启动 / 停止 / 删除").arg(inst.strPlugin));   // 20261020 ZJH Q15b 评审 B-M3：右键菜单在界面上看不出来
        pItem->setData(0, kRoleKind, 2);
        pItem->setData(0, kRoleId, inst.nId);
        pItem->setData(0, kRoleText, v.strText);
        if (m_eKind == Kind::Instance && m_nSelId == inst.nId) pSel = pItem;
    }
    // 20261020 ZJH 选回原来那一项；没了就什么都不选
    if (pSel) m_pList->setCurrentItem(pSel);
    else m_eKind = Kind::None;
    refreshConfigNote();   // 20261020 ZJH 读坏的提示跟着（第一次存盘之后就没了）
}

void CommPage::refreshListStates() {
    // 20261020 ZJH 行的集合变了（增删、内置条目数）：整表重建；没变就原地改图标、文字
    const QVector<CommUiBuiltin> vecBuiltins = m_hooks.fnBuiltins ? m_hooks.fnBuiltins() : QVector<CommUiBuiltin>();
    const QVector<CommUiInstance> vecInst = m_hooks.fnInstances ? m_hooks.fnInstances() : QVector<CommUiInstance>();
    if (m_pList->topLevelItemCount() != vecBuiltins.size() + vecInst.size()) {
        rebuildList();
        return;
    }
    const qreal dDpr = devicePixelRatioF();
    for (int i = 0; i < vecInst.size(); ++i) {
        QTreeWidgetItem* pItem = m_pList->topLevelItem(static_cast<int>(vecBuiltins.size()) + i);   // 20261020 ZJH 实例行在内置条目之后
        if (pItem->data(0, kRoleId).toInt() != vecInst[i].nId) {   // 20261020 ZJH 编号对不上（换了一个）：整表重建
            rebuildList();
            return;
        }
        const CommStatusView v = commStatusOf(vecInst[i]);
        pItem->setIcon(0, dotIcon(dotColor(v.eDot), dDpr));
        pItem->setToolTip(0, v.strTip.isEmpty() ? v.strText : v.strText + QLatin1Char('\n') + v.strTip);
        pItem->setText(2, vecInst[i].strName);
        pItem->setData(0, kRoleText, v.strText);
    }
    for (int i = 0; i < vecBuiltins.size(); ++i) {
        QTreeWidgetItem* pItem = m_pList->topLevelItem(i);
        const CommStatusView v = commBuiltinStatus(vecBuiltins[i]);
        pItem->setIcon(0, dotIcon(dotColor(v.eDot), dDpr));
        pItem->setToolTip(0, v.strText);
        pItem->setForeground(2, Theme::instance().tokens().colorTextDim);   // 20261028 ZJH P3-e：灰字跟主题（切主题时这里重设）
        pItem->setData(0, kRoleText, v.strText);
    }
    refreshConfigNote();   // 20261020 ZJH 读坏的提示跟着（改 / 启停存过盘之后就没了）
}

void CommPage::onSelectionChanged() {
    // 20261020 ZJH 先记下点的是哪一行：交上一个的改动可能让列表按旧选中重建（Q15b 评审 A-M11：原来会把人刚点的选中改回去）
    QTreeWidgetItem* pItem = m_pList->currentItem();   // 20261020 ZJH 新选中
    const int nKind = pItem ? pItem->data(0, kRoleKind).toInt() : 0;    // 20261020 ZJH 1 内置、2 实例、0 没选
    const int nRowId = pItem ? pItem->data(0, kRoleId).toInt() : 0;    // 20261020 ZJH 下标 / 编号
    flushPending();   // 20261020 ZJH 换选中前交掉上一个的改动
    m_eKind = Kind::None;
    if (nKind == 1) {
        m_eKind = Kind::Builtin;
        m_nSelBuiltin = nRowId;
    } else if (nKind == 2) {
        m_eKind = Kind::Instance;
        m_nSelId = nRowId;
    }
    // 20261020 ZJH 交改动时列表重建过（当前行不是刚点的那一行了）：按新选中重建一次（不发信号）
    QTreeWidgetItem* pNow = m_pList->currentItem();
    if (nKind != 0 && (!pNow || pNow->data(0, kRoleKind).toInt() != nKind || pNow->data(0, kRoleId).toInt() != nRowId)) rebuildList();
    rebuildRight();   // 20261020 ZJH 选中来自左栏（不是右栏自己的控件）：当场重建
}

void CommPage::showListMenu(const QPoint& pos) {
    QTreeWidgetItem* pItem = m_pList->itemAt(pos);   // 20261020 ZJH 右键点的那一行
    if (!pItem || pItem->data(0, kRoleKind).toInt() != 2) return;   // 20261020 ZJH 只有实例有菜单
    m_pList->setCurrentItem(pItem);   // 20261020 ZJH 先选中它（右栏跟着）
    QMenu menu(this);
    QAction* pStart = menu.addAction(tr("启动"));
    QAction* pStop = menu.addAction(tr("停止"));
    menu.addSeparator();
    QAction* pRemove = menu.addAction(tr("删除"));
    pStart->setEnabled(m_pBtnStart->isEnabled());    // 20261020 ZJH 与右栏按钮同一个判据
    pStop->setEnabled(m_pBtnStop->isEnabled());
    pRemove->setEnabled(m_pBtnRemove->isEnabled());
    QAction* pChosen = menu.exec(m_pList->viewport()->mapToGlobal(pos));
    if (pChosen == pStart) onStart();
    else if (pChosen == pStop) onStop();
    else if (pChosen == pRemove) onRemove(true);
}

void CommPage::fillAddMenu() {
    QMenu* pMenu = m_pBtnAdd->menu();   // 20261020 ZJH 菜单
    pMenu->clear();
    pMenu->addSection(tr("可用插件"));   // 20261020 ZJH 标题（照 MERLIC；评审 B-M5）
    const QVector<CommUiPlugin> vec = m_hooks.fnPlugins ? m_hooks.fnPlugins() : QVector<CommUiPlugin>();
    bool bAny = false;   // 20261020 ZJH 有没有能加的
    for (const CommUiPlugin& p : vec) {
        // 20261020 ZJH 加载了的：名字 + 版本，能点；没加载的：文件名，灰着、悬停说原因
        if (p.bLoaded) {
            // 20261020 ZJH 版本空不带空括号（评审 B-M5）
            QAction* pAct = pMenu->addAction(p.strVersion.isEmpty() ? p.strName + QStringLiteral("  ") : QStringLiteral("%1  (%2)").arg(p.strName, p.strVersion));
            pAct->setToolTip(p.strDescription);
            pAct->setEnabled(canEdit());
            const QString strName = p.strName;
            connect(pAct, &QAction::triggered, this, [this, strName] { onAdd(strName); });
            bAny = true;
        } else {
            QAction* pAct = pMenu->addAction(QFileInfo(p.strFile).fileName());
            pAct->setToolTip(p.strReason);
            pAct->setEnabled(false);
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
    m_bRebuildQueued = true;
    // 20261020 ZJH 推迟一拍：不当场删掉正在发信号的控件（记忆「控件在自己的信号里被删」）
    QTimer::singleShot(0, this, [this] { rebuildRight(); });
}

void CommPage::rebuildRight() {
    m_bRebuildQueued = false;
    // 20261020 ZJH 旧编辑器先挡信号：换掉时有焦点的编辑框会同步发 editingFinished（记忆「编辑框焦点与交值时机」），不能让它交进新的那一份
    for (auto it = m_mapEditors.begin(); it != m_mapEditors.end(); ++it) {
        if (it.value()) it.value()->blockSignals(true);
    }
    if (m_pEditName) m_pEditName->blockSignals(true);
    if (m_pComboAccess) m_pComboAccess->blockSignals(true);
    if (m_pComboLog) m_pComboLog->blockSignals(true);
    QWidget* pOld = m_pScroll->takeWidget();   // 20261020 ZJH 取下旧的（不同步删：可能是从它里面的控件的槽来的）
    if (pOld) pOld->deleteLater();
    m_mapEditors.clear();
    m_mapParamItems.clear();
    m_pEditName = nullptr;
    m_pComboAccess = nullptr;
    m_pLblAccessWarn = nullptr;
    m_pComboLog = nullptr;
    m_pLblState = nullptr;
    m_pLblStateDot = nullptr;   // 20261028 ZJH P3-b：状态圆点随滚动区重建
    m_pParamTree = nullptr;
    m_pLblBuiltin = nullptr;
    m_strApplyError.clear();   // 20261020 ZJH 上一个的问题不带过来（评审 A-M3）
    m_bDirty = false;          // 20261020 ZJH 重建之前已交过（flushPending）或作废了
    m_bEditInSetup = false;    // 20261025 ZJH P2-b3b 评审 5：等着的改动没了，登记标志跟着清
    m_pApplyTimer->stop();
    auto* pInner = new QWidget();   // 20261020 ZJH 新的滚动区内容
    auto* pLay = new QVBoxLayout(pInner);
    bool bInstance = false;   // 20261020 ZJH 右栏是不是实例
    if (m_eKind == Kind::Instance && currentInstance(&m_cur)) {
        m_vecSpecs = m_hooks.fnParamSpecs ? m_hooks.fnParamSpecs(m_cur.strPlugin) : QVector<CommUiParamSpec>();
        m_valid = m_hooks.fnValidate ? m_hooks.fnValidate(m_cur) : CommUiValidation{};
        m_applyCfg = m_cur;
        buildInstancePanel(pInner);
        bInstance = true;
    } else if (m_eKind == Kind::Builtin) {
        const QVector<CommUiBuiltin> vec = m_hooks.fnBuiltins ? m_hooks.fnBuiltins() : QVector<CommUiBuiltin>();
        if (m_nSelBuiltin >= 0 && m_nSelBuiltin < vec.size()) buildBuiltinPanel(pInner, vec[m_nSelBuiltin]);
    } else {
        // 20261020 ZJH 没选：说怎么用
        if (m_eKind == Kind::Instance) m_eKind = Kind::None;   // 20261020 ZJH 选中的实例已经没了
        // 20261028 ZJH P3-b：按钮字已不带 ＋，说法跟着改
        // 20261028 ZJH P3-g（审核 V12）：原来左上角一行折行字，改成居中的空状态（图标 + 标题 + 说明）
        auto* pHint = new EmptyState(pInner);   // 20261028 ZJH 空状态（随右栏一起重建）
        pHint->setObjectName(QStringLiteral("commEmpty"));   // 20261028 ZJH 用例按名字找
        pHint->setContent(QString::fromLatin1(icons::kEmptySelect), tr("在左边选一项"), tr("还没有实例就按「添加插件实例」"));   // 20261028 ZJH 图标 + 标题 + 下一步
        pLay->addWidget(pHint, 1);   // 20261028 ZJH 占满右栏（空状态自己上下居中，不再要弹簧）
    }
    m_pScroll->setWidget(pInner);
    m_pRightInner = pInner;
    m_pBottom->setVisible(bInstance);   // 20261020 ZJH 底部只有实例才有
    // 20261020 ZJH 实例：着色、状态、按钮、日志；没权限页脚说原因（评审 B：设计说的页脚）
    if (bInstance) {
        m_pLog->clear();
        applyValidationVisuals();
        refreshInstanceStatus();
        refreshLog();
        if (!canEdit()) setStatus(tr("只读：要「通讯设置」权限"), false);
    }
}

void CommPage::buildBuiltinPanel(QWidget* pInner, const CommUiBuiltin& b) {
    auto* pLay = qobject_cast<QVBoxLayout*>(pInner->layout());   // 20261020 ZJH 滚动区的布局
    pLay->addWidget(sectionBar(b.strTitle, pInner));
    const CommStatusView v = commBuiltinStatus(b);   // 20261020 ZJH 状态
    QStringList lst;   // 20261020 ZJH 几行说明
    lst << tr("状态：%1").arg(v.strText);
    if (!b.strSummary.isEmpty()) lst << tr("设置：%1").arg(b.strSummary);
    if (!b.strConfigPath.isEmpty()) lst << tr("配置文件：%1").arg(b.strConfigPath);
    lst << tr("这一条是内置的：在本机的配置文件里配，改了重启生效；这里只看状态。");
    auto* pText = new QLabel(lst.join(QLatin1Char('\n')), pInner);
    pText->setWordWrap(true);
    pText->setTextInteractionFlags(Qt::TextSelectableByMouse);
    pLay->addWidget(pText);
    pLay->addStretch();
    m_pLblBuiltin = pText;
}

void CommPage::buildInstancePanel(QWidget* pInner) {
    auto* pLay = qobject_cast<QVBoxLayout*>(pInner->layout());   // 20261020 ZJH 滚动区的布局
    const CommAbility a = commAbilityOf(m_cur, canEdit());       // 20261020 ZJH 能做什么
    // ---- 插件参数段 ----
    pLay->addWidget(sectionBar(tr("插件参数"), pInner));
    auto* pForm = new QFormLayout();
    // 20261020 ZJH 插件：名字、版本、说明（只读）
    QString strPluginText = m_cur.strPlugin;
    quint32 nCaps = 0;   // 20261020 ZJH 插件能做什么
    const QVector<CommUiPlugin> vecPlugins = m_hooks.fnPlugins ? m_hooks.fnPlugins() : QVector<CommUiPlugin>();
    for (const CommUiPlugin& p : vecPlugins) {
        if (p.bLoaded && p.strName == m_cur.strPlugin) {
            strPluginText = p.strDescription.isEmpty() ? QStringLiteral("%1  %2").arg(p.strName, p.strVersion)
                                                       : QStringLiteral("%1  %2 — %3").arg(p.strName, p.strVersion, p.strDescription);
            nCaps = p.nCapabilities;
        }
    }
    auto* pLblPlugin = new QLabel(strPluginText, pInner);
    pLblPlugin->setWordWrap(true);
    pForm->addRow(tr("插件"), pLblPlugin);
    // 20261020 ZJH 实例名
    m_pEditName = new QLineEdit(m_cur.strName, pInner);
    m_pEditName->setObjectName(QStringLiteral("commName"));
    connect(m_pEditName, &QLineEdit::editingFinished, this, &CommPage::onSettingsCommitted);
    pForm->addRow(tr("名称"), m_pEditName);
    // 20261020 ZJH 访问等级：只列插件支持的（插件没加载：只列当前的）
    m_pComboAccess = new QComboBox(pInner);
    guardWheel(m_pComboAccess);
    QVector<CommAccessChoice> vecChoices = commAccessChoices(nCaps);
    bool bHasCur = false;   // 20261020 ZJH 当前等级在不在选项里
    for (const CommAccessChoice& c : vecChoices) bHasCur = bHasCur || c.nAccess == m_cur.nAccess;
    if (!bHasCur) vecChoices.push_back(CommAccessChoice{m_cur.nAccess, commAccessTitle(m_cur.nAccess)});   // 20261020 ZJH 照实显示
    for (const CommAccessChoice& c : vecChoices) {
        m_pComboAccess->addItem(c.strTitle, c.nAccess);
        if (c.nAccess == m_cur.nAccess) m_pComboAccess->setCurrentIndex(m_pComboAccess->count() - 1);
    }
    connect(m_pComboAccess, &QComboBox::currentIndexChanged, this, [this](int) { onSettingsCommitted(); });
    auto* pAccessBox = new QWidget(pInner);   // 20261020 ZJH 下拉 + 常驻提示
    auto* pAccessLay = new QVBoxLayout(pAccessBox);
    pAccessLay->setContentsMargins(0, 0, 0, 0);
    pAccessLay->addWidget(m_pComboAccess);
    m_pLblAccessWarn = new QLabel(pAccessBox);
    m_pLblAccessWarn->setWordWrap(true);
    bindThemedColor(m_pLblAccessWarn, &ThemeTokens::colorWarnText);   // 20261028 ZJH P3-e：琥珀字取令牌（原写死 GitHub 琥珀），切主题跟着换
    pAccessLay->addWidget(m_pLblAccessWarn);
    pForm->addRow(tr("访问等级"), pAccessBox);
    // 20261020 ZJH 日志级别
    m_pComboLog = new QComboBox(pInner);
    guardWheel(m_pComboLog);
    for (const QString& k : commLogLevelKeys()) {
        m_pComboLog->addItem(commLogLevelTitle(k), k);
        if (k == m_cur.strLogLevel) m_pComboLog->setCurrentIndex(m_pComboLog->count() - 1);
    }
    connect(m_pComboLog, &QComboBox::currentIndexChanged, this, [this](int) { onSettingsCommitted(); });
    pForm->addRow(tr("日志级别"), m_pComboLog);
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
    m_pLblState->setWordWrap(true);
    m_pLblState->setTextFormat(Qt::PlainText);         // 20261028 ZJH P3-b：圆点挪出去后只剩纯文字（不再拼富文本）
    pStateL->addWidget(m_pLblState, 1);                // 20261028 ZJH 文字吃满
    pForm->addRow(tr("状态"), pStateRow);                // 20261028 ZJH 「状态」一行：圆点 + 文字
    pLay->addLayout(pForm);
    // ---- 用户参数段 ----
    pLay->addWidget(sectionBar(tr("用户参数"), pInner));
    if (m_cur.bPluginMissing) {
        // 20261020 ZJH 插件没加载：原样列出（只读；键名像密码的打码——评审 A / B：屏幕上也不露）
        QStringList lst;
        for (auto it = m_cur.objParams.constBegin(); it != m_cur.objParams.constEnd(); ++it) {
            lst << QStringLiteral("%1 = %2").arg(it.key(), commLooksSecret(it.key()) ? QStringLiteral("****") : jsonShown(it.value()));
        }
        auto* pRaw = new QLabel(lst.isEmpty() ? tr("（没有参数）") : lst.join(QLatin1Char('\n')), pInner);
        pRaw->setWordWrap(true);
        pRaw->setTextInteractionFlags(Qt::TextSelectableByMouse);
        pLay->addWidget(pRaw);
    } else if (m_vecSpecs.isEmpty()) {
        pLay->addWidget(new QLabel(tr("这个插件没有参数。"), pInner));
    } else {
        m_pParamTree = new QTreeWidget(pInner);   // 20261020 ZJH 两列：名称 / 值；分组行可折叠（照 MERLIC）
        m_pParamTree->setColumnCount(2);
        m_pParamTree->setHeaderHidden(true);
        m_pParamTree->setSelectionMode(QAbstractItemView::NoSelection);
        m_pParamTree->header()->setSectionResizeMode(QHeaderView::Interactive);
        m_pParamTree->setColumnWidth(0, 240);
        const QVector<CommParamGroup> groups = commGroupSpecs(m_vecSpecs);   // 20261020 ZJH 分组
        int nRows = 0;   // 20261020 ZJH 行数（定树的高度）
        for (const CommParamGroup& g : groups) {
            auto* pGroup = new QTreeWidgetItem(m_pParamTree);
            pGroup->setText(0, g.strTitle);
            QFont f = pGroup->font(0);
            f.setBold(true);
            pGroup->setFont(0, f);
            pGroup->setFirstColumnSpanned(true);
            ++nRows;
            for (int idx : g.vecIndex) {
                const CommUiParamSpec& s = m_vecSpecs[idx];   // 20261020 ZJH 这一项
                auto* pRow = new QTreeWidgetItem(pGroup);
                pRow->setText(0, s.strTitle.isEmpty() ? s.strKey : s.strTitle);
                pRow->setToolTip(0, commParamTooltip(s));
                pRow->setData(0, Qt::UserRole, s.strKey);
                QWidget* pEditor = buildEditor(s, a.bEdit);
                m_pParamTree->setItemWidget(pRow, 1, pEditor);
                m_mapEditors.insert(s.strKey, pEditor);
                m_mapParamItems.insert(s.strKey, pRow);
                ++nRows;
            }
            pGroup->setExpanded(true);
        }
        m_pParamTree->setMinimumHeight(std::min(640, 30 * nRows + 12));
        pLay->addWidget(m_pParamTree);
    }
    pLay->addStretch();
}

QWidget* CommPage::buildEditor(const CommUiParamSpec& spec, bool bEditable) {
    const QVariant vNow = commEditorFromJson(spec, m_cur.objParams.value(spec.strKey));   // 20261020 ZJH 当前值
    const QString strKey = spec.strKey;                                                  // 20261020 ZJH 交值时用
    QWidget* pEditor = nullptr;   // 20261020 ZJH 结果
    switch (spec.eType) {
        case CommUiParamType::Int: {
            auto* p = new QSpinBox();   // 20261020 ZJH 整数
            p->setRange(spec.bHasMin ? static_cast<int>(std::max<double>(spec.dMin, std::numeric_limits<int>::min())) : std::numeric_limits<int>::min(),
                        spec.bHasMax ? static_cast<int>(std::min<double>(spec.dMax, std::numeric_limits<int>::max())) : std::numeric_limits<int>::max());
            p->setSingleStep(spec.dStep >= 1.0 ? static_cast<int>(spec.dStep) : 1);
            p->setSuffix(suffixShown(spec.strSuffix));
            p->setKeyboardTracking(false);   // 20261020 ZJH 打字不逐位交
            p->setValue(static_cast<int>(vNow.toLongLong()));
            guardWheel(p);
            connect(p, &QSpinBox::valueChanged, this, [this, strKey](int n) { onParamCommitted(strKey, n); });
            pEditor = p;
            break;
        }
        case CommUiParamType::Real: {
            auto* p = new QDoubleSpinBox();   // 20261020 ZJH 实数
            p->setDecimals(decimalsOf(spec.dStep));   // 20261020 ZJH 先定小数位再定范围
            p->setRange(spec.bHasMin ? spec.dMin : -1e9, spec.bHasMax ? spec.dMax : 1e9);
            p->setSingleStep(spec.dStep > 0.0 ? spec.dStep : 0.1);
            p->setSuffix(suffixShown(spec.strSuffix));
            p->setKeyboardTracking(false);
            p->setValue(vNow.toDouble());
            guardWheel(p);
            connect(p, &QDoubleSpinBox::valueChanged, this, [this, strKey](double d) { onParamCommitted(strKey, d); });
            pEditor = p;
            break;
        }
        case CommUiParamType::Bool: {
            auto* p = new QCheckBox();   // 20261020 ZJH 布尔
            p->setChecked(vNow.toBool());
            connect(p, &QCheckBox::toggled, this, [this, strKey](bool b) { onParamCommitted(strKey, b); });
            pEditor = p;
            break;
        }
        case CommUiParamType::Text:
        case CommUiParamType::Password: {
            auto* p = new QLineEdit(vNow.toString());   // 20261020 ZJH 文字 / 密码
            if (spec.eType == CommUiParamType::Password) p->setEchoMode(QLineEdit::Password);
            // 20261020 ZJH 失焦无条件发：交值处按新旧比（没变不算改）
            connect(p, &QLineEdit::editingFinished, this, [this, strKey, p] { onParamCommitted(strKey, p->text()); });
            // 20261020 ZJH Q15f 评审 B-I3：控件提示 directory / file——输入框尾部一个「选目录 / 选文件」按钮（编辑器仍是这个输入框：着色、压灰、用例按名字找都不变）
            if (spec.eType == CommUiParamType::Text && (spec.strWidget == QStringLiteral("directory") || spec.strWidget == QStringLiteral("file"))) {
                const bool bDir = spec.strWidget == QStringLiteral("directory");   // 20261020 ZJH 选目录还是选文件
                QAction* pBrowse = p->addAction(style()->standardIcon(bDir ? QStyle::SP_DirOpenIcon : QStyle::SP_FileIcon), QLineEdit::TrailingPosition);   // 20261020 ZJH 尾部按钮
                pBrowse->setObjectName(QStringLiteral("commParamBrowse_") + strKey);   // 20261020 ZJH 用例按名字找
                pBrowse->setProperty("widget", spec.strWidget);                        // 20261020 ZJH 用例读是哪种（不靠提示文字：会翻译）
                pBrowse->setToolTip(bDir ? tr("选目录…") : tr("选文件…"));
                QPointer<QLineEdit> pGuard(p);   // 20261020 ZJH 对话框开着时右栏可能被重建（状态变了），输入框会被删：回来先看还在不在
                connect(pBrowse, &QAction::triggered, this, [this, strKey, pGuard, bDir] {
                    if (!pGuard || !pGuard->isEnabled()) return;   // 20261020 ZJH 没了 / 压灰（没权限）
                    const QString strStart = browseStartOf(pGuard->text());   // 20261020 ZJH 从哪里开
                    const QString strPicked = bDir ? QFileDialog::getExistingDirectory(this, tr("选目录"), strStart)
                                                   : QFileDialog::getOpenFileName(this, tr("选文件"), strStart);   // 20261020 ZJH 模态选
                    if (strPicked.isEmpty() || !pGuard) return;   // 20261020 ZJH 取消了 / 对话框开着时输入框被删了
                    pGuard->setText(QDir::toNativeSeparators(strPicked));   // 20261020 ZJH 写回（Windows 写法的反斜杠）
                    onParamCommitted(strKey, pGuard->text());   // 20261020 ZJH 同失焦：交值（交值处再查一次权限）
                });
            }
            pEditor = p;
            break;
        }
        case CommUiParamType::Enum: {
            auto* p = new QComboBox();   // 20261020 ZJH 枚举：显示标题，存值
            for (const CommUiItem& it : spec.vecItems) p->addItem(it.strTitle.isEmpty() ? jsonShown(it.value) : it.strTitle);
            p->setCurrentIndex(vNow.toInt());
            guardWheel(p);
            connect(p, &QComboBox::currentIndexChanged, this, [this, strKey](int n) { onParamCommitted(strKey, n); });
            pEditor = p;
            break;
        }
    }
    pEditor->setObjectName(QStringLiteral("commParam_") + strKey);
    pEditor->setToolTip(commParamTooltip(spec));
    pEditor->setEnabled(bEditable);
    return pEditor;
}

// ===========================================================================
// 交值与生效
// ===========================================================================
void CommPage::onParamCommitted(const QString& strKey, const QVariant& vEditor) {
    if (m_eKind != Kind::Instance) return;   // 20261020 ZJH 右栏不是实例（迟到的信号）
    // 20261020 ZJH 交值那一刻再查一次权限（打开之后可能已经降权）：没有就把编辑器换回宿主的值
    if (!canEdit()) {
        setStatus(tr("没有「通讯设置」权限：没改"), true);
        deferRebuildRight();
        return;
    }
    const CommUiParamSpec* pSpec = nullptr;   // 20261020 ZJH 这一项的声明
    for (const CommUiParamSpec& s : m_vecSpecs) {
        if (s.strKey == strKey) pSpec = &s;
    }
    if (!pSpec) return;   // 20261020 ZJH 没有这一项（不该发生）
    const QJsonValue vNew = commJsonFromEditor(*pSpec, vEditor);   // 20261020 ZJH 新值
    if (m_cur.objParams.value(strKey) == vNew) return;              // 20261020 ZJH 没变（失焦、写回）
    m_cur.objParams.insert(strKey, vNew);
    m_strApplyError.clear();
    validateAndSchedule();
}

void CommPage::onSettingsCommitted() {
    if (m_eKind != Kind::Instance || !m_pEditName || !m_pComboAccess || !m_pComboLog) return;   // 20261020 ZJH 迟到的信号
    if (!canEdit()) {
        setStatus(tr("没有「通讯设置」权限：没改"), true);
        deferRebuildRight();
        return;
    }
    CommUiInstance next = m_cur;   // 20261020 ZJH 新的一份
    next.strName = m_pEditName->text().trimmed();
    next.nAccess = m_pComboAccess->currentData().toUInt();
    next.strLogLevel = m_pComboLog->currentData().toString();
    // 20261020 ZJH 没变：不算改（名字框失焦也会发）
    if (next.strName == m_cur.strName && next.nAccess == m_cur.nAccess && next.strLogLevel == m_cur.strLogLevel) return;
    m_cur = next;
    m_strApplyError.clear();
    if (m_pLblAccessWarn) {   // 20261020 ZJH 含控制的提示跟着
        const QString strWarn = commAccessWarning(m_cur.nAccess);
        m_pLblAccessWarn->setText(strWarn);
        m_pLblAccessWarn->setVisible(!strWarn.isEmpty());
    }
    validateAndSchedule();
}

void CommPage::validateAndSchedule() {
    m_valid = m_hooks.fnValidate ? m_hooks.fnValidate(m_cur) : CommUiValidation{};   // 20261020 ZJH 当场校验
    applyValidationVisuals();
    // 20261020 ZJH 有错：这一项不生效、实例照旧（取舍 B-c）。之前已通过校验、还在等的改动当场生效——不能被这一项连带吞掉（评审 A-I2）
    if (m_valid.hasError()) {
        const bool bHadPending = m_bDirty;   // 20261020 ZJH 有没有在等的
        if (bHadPending) applyNow();         // 20261020 ZJH 交 m_applyCfg（出错这一项之前的样子）
        refreshInstanceStatus();             // 20261020 ZJH 有错时「启动」灰着
        setStatus(bHadPending ? tr("有错：这一项没生效（之前的改动已生效）") : tr("有错：这次改动没生效（实例照旧）"), true);
        return;
    }
    // 20261020 ZJH 改回了宿主此刻的样子（例如把出错的那一项改回去）：不用生效——运行中的不白白重起一次
    CommUiInstance now;   // 20261020 ZJH 宿主此刻
    if (currentInstance(&now) && sameConfig(now, m_cur)) {
        m_applyCfg = m_cur;
        m_bDirty = false;
        m_bEditInSetup = false;   // 20261025 ZJH P2-b3b：没有要交的了
        m_pApplyTimer->stop();
        refreshInstanceStatus();
        setStatus(tr("改回了原样：不用生效"), false);
        return;
    }
    m_applyCfg = m_cur;   // 20261020 ZJH 这一份等着生效
    m_bDirty = true;
    if (undoRecordingNow()) m_bEditInSetup = true;   // 20261025 ZJH P2-b3b：调机态改的——交的那一刻已切到生产态也照样登记
    refreshInstanceStatus();
    // 20261020 ZJH 运行中：停手 1.5 s 再生效（连着改几项只重起一次）；停着：停手 0.3 s 存（评审 A-M6）
    const bool bRunning = m_cur.eState == CommUiState::Running;
    m_pApplyTimer->setInterval(bRunning ? kApplyDelayRunningMs : kApplyDelayStoppedMs);
    m_pApplyTimer->start();
    if (bRunning) setStatus(tr("运行中：停手 1.5 秒后按新参数重起"), false);
}

void CommPage::applyNow() {
    m_pApplyTimer->stop();
    if (!m_bDirty) return;   // 20261020 ZJH 没有要交的
    m_bDirty = false;
    const bool bRecord = m_fnUndoRecord && (m_bEditInSetup || undoRecordingNow());   // 20261025 ZJH P2-b3b：这一份是调机态改的，或此刻是调机态
    m_bEditInSetup = false;
    // 20261020 ZJH 没接钩子：做不了
    if (!m_hooks.fnUpdate) {
        setStatus(tr("没接通讯钩子：改动没生效"), true);
        return;
    }
    if (!canEdit()) {   // 20261020 ZJH 防抖期间降了权
        setStatus(tr("没有「通讯设置」权限：没改"), true);
        deferRebuildRight();
        return;
    }
    const bool bWasRunning = m_applyCfg.eState == CommUiState::Running;   // 20261020 ZJH 交之前在跑
    const bool bCurIsApplied = sameConfig(m_cur, m_applyCfg);              // 20261020 ZJH 界面上的就是要交的这一份（没有出错的后来改动）
    QString strErr;   // 20261020 ZJH 被拒的原因 / 已生效但有的问题
    CommUiInstance before;   // 20261025 ZJH P2-b3b：宿主改前的样子（撤销按它改回去）
    const bool bHaveBefore = bRecord && commFindInstance(m_hooks, m_applyCfg.nId, &before);
    const bool bOk = m_hooks.fnUpdate(m_applyCfg, &strErr);
    if (bOk && bHaveBefore) {   // 20261025 ZJH P2-b3b：宿主真改了（拒了 / 一样不算）：登记一步，改后按宿主实际的样子（收拾过的参数、补的名字）
        CommUiInstance after;
        if (commFindInstance(m_hooks, m_applyCfg.nId, &after) && !commSameConfig(before, after)) m_fnUndoRecord(commUpdateStep(m_hooks, before, after));
    }
    m_strApplyError = strErr;   // 20261020 ZJH 消息条第一行（没问题 = 空）
    // 20261020 ZJH 生效了、界面上没有后来出错的改动：编辑中的那一份跟宿主（宿主补的名字等，评审 A-M4）
    if (bOk && bCurIsApplied) {
        CommUiInstance now;   // 20261020 ZJH 宿主此刻
        if (currentInstance(&now)) {
            copyConfig(&m_cur, now);
            if (m_pEditName && m_pEditName->text() != m_cur.strName && !m_pEditName->hasFocus()) {
                const QSignalBlocker blocker(m_pEditName.data());
                m_pEditName->setText(m_cur.strName);
            }
        }
    }
    applyValidationVisuals();
    refreshInstanceStatus();
    refreshListStates();   // 20261020 ZJH 名字可能改了
    if (!bOk) {
        setStatus(tr("没生效：%1").arg(strErr), true);
        return;
    }
    if (!strErr.isEmpty()) {
        setStatus(tr("已生效，但%1").arg(strErr), true);
        return;
    }
    setStatus(bWasRunning ? tr("已生效：按新参数重起了") : tr("已生效（已存盘）"), false);
}

void CommPage::applyValidationVisuals() {
    const CommAbility a = commAbilityOf(m_cur, canEdit());   // 20261020 ZJH 能不能改
    const qreal dDpr = devicePixelRatioF();
    for (auto it = m_mapEditors.begin(); it != m_mapEditors.end(); ++it) {
        QWidget* pEditor = it.value();
        if (!pEditor) continue;
        const QString strLevel = commFieldLevel(m_valid, it.key());   // 20261020 ZJH 这一项的级别
        if (pEditor->property("commLevel").toString() != strLevel) {
            pEditor->setProperty("commLevel", strLevel);
            repolish(pEditor);
        }
        pEditor->setEnabled(a.bEdit && !m_valid.lstDisabled.contains(it.key()));   // 20261020 ZJH 压灰
        QTreeWidgetItem* pRow = m_mapParamItems.value(it.key());
        if (pRow) {   // 20261020 ZJH 名称列的图标：错误红、警告琥珀（照 MERLIC 的单项图标）
            const ThemeTokens& t = Theme::instance().tokens();   // 20261028 ZJH P3-e：红 / 琥珀取令牌的面板圆点色（原写死 Bootstrap 红 / GitHub 琥珀）
            if (strLevel == QStringLiteral("error")) pRow->setIcon(0, dotIcon(t.colorNgText, dDpr));   // 20261028 ZJH 错误：NG 字色圆点
            else if (strLevel == QStringLiteral("warning")) pRow->setIcon(0, dotIcon(t.colorWarnText, dDpr));   // 20261028 ZJH 警告：警示字色圆点
            else pRow->setIcon(0, QIcon());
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

void CommPage::refreshInstanceStatus() {
    if (m_eKind != Kind::Instance || !m_pLblState) return;   // 20261020 ZJH 右栏不是实例
    CommUiInstance now;   // 20261020 ZJH 宿主此刻
    if (!currentInstance(&now)) return;
    // 20261020 ZJH 运行态字段跟宿主；配置字段保留正在编辑的那一份
    for (CommUiInstance* p : {&m_cur, &m_applyCfg}) {
        p->eState = now.eState;
        p->strError = now.strError;
        p->nGranted = now.nGranted;
        p->nQueued = now.nQueued;
        p->nDropped = now.nDropped;
        p->bPluginMissing = now.bPluginMissing;
        p->bPoisoned = now.bPoisoned;
        p->bEnabled = now.bEnabled;
    }
    const CommStatusView v = commStatusOf(m_cur);   // 20261020 ZJH 状态
    // 20261020 ZJH 运行中直接带上在排 / 丢弃（评审 B-I3：不只在悬停里）
    QString strText = v.strText;
    if (m_cur.eState == CommUiState::Running && !m_cur.bPluginMissing && !m_cur.bPoisoned) strText += tr("（事件在排 %1 · 丢弃 %2）").arg(m_cur.nQueued).arg(m_cur.nDropped);
    m_pLblState->setText(strText);   // 20261028 ZJH P3-b：纯文字（圆点挪到左边的图标）
    if (m_pLblStateDot) {   // 20261028 ZJH 圆点：与左栏同一种实心点、同一套信号色，按标签所在屏的缩放比画
        const qreal dDotDpr = m_pLblStateDot->devicePixelRatioF();   // 20261028 ZJH 缩放比
        m_pLblStateDot->setPixmap(dotIcon(dotColor(v.eDot), dDotDpr).pixmap(QSize(12, 12), dDotDpr));   // 20261028 ZJH 12 px 实心点，按缩放比渲染成位图
    }
    m_pLblState->setProperty("plain", strText);
    m_pLblState->setToolTip(v.strTip);
    const CommAbility a = commAbilityOf(m_cur, canEdit());   // 20261020 ZJH 能做什么
    // 20261020 ZJH 有错的改动没生效时不让起（起的会是上次生效的配置；照 MERLIC「有未保存改动不能启动」，评审 B）
    const bool bStart = a.bStart && !m_valid.hasError();
    m_pBtnStart->setEnabled(bStart);
    m_pBtnStop->setEnabled(a.bStop);
    m_pBtnRemove->setEnabled(a.bRemove);
    if (m_pEditName) m_pEditName->setEnabled(a.bEdit);
    if (m_pComboAccess) m_pComboAccess->setEnabled(a.bEdit);
    if (m_pComboLog) m_pComboLog->setEnabled(a.bEdit);
    for (auto it = m_mapEditors.begin(); it != m_mapEditors.end(); ++it) {
        if (it.value()) it.value()->setEnabled(a.bEdit && !m_valid.lstDisabled.contains(it.key()));
    }
    // 20261020 ZJH 提示行：做不了的原因优先；有错时说先改好；运行中能改时说「改了会重起」
    QString strHint = a.strWhyNot;
    if (strHint.isEmpty() && a.bStart && m_valid.hasError()) strHint = tr("有错的改动没生效：改好之后才能启动");
    if (strHint.isEmpty() && m_cur.eState == CommUiState::Running && a.bEdit) strHint = tr("运行中：改完停手 1.5 秒按新参数重起（断开重连一次）");
    m_pLblRunningHint->setText(strHint);
    m_pLblRunningHint->setVisible(!strHint.isEmpty());
    if (m_pLblAccessWarn) {   // 20261020 ZJH 含控制的常驻提示
        const QString strWarn = commAccessWarning(m_cur.nAccess);
        m_pLblAccessWarn->setText(strWarn);
        m_pLblAccessWarn->setVisible(!strWarn.isEmpty());
    }
}

void CommPage::refreshLog() {
    if (m_eKind != Kind::Instance) return;   // 20261020 ZJH 右栏不是实例
    const QStringList lst = m_hooks.fnLog ? m_hooks.fnLog(m_nSelId) : QStringList();   // 20261020 ZJH 旧的在前
    QScrollBar* pBar = m_pLog->verticalScrollBar();
    const bool bAtBottom = pBar->value() >= pBar->maximum();   // 20261020 ZJH 原来在底：跟到底；不在底：留在原处（评审 A：人在往上翻看时不拽回去）
    const int nOld = pBar->value();
    m_pLog->setPlainText(lst.join(QLatin1Char('\n')));
    pBar->setValue(bAtBottom ? pBar->maximum() : nOld);
}

// ===========================================================================
// 启停、删除、添加
// ===========================================================================
void CommPage::onStart() {
    if (m_eKind != Kind::Instance) return;
    flushPending();   // 20261020 ZJH 先交改动（按新参数起）
    if (!canEdit()) {
        setStatus(tr("没有「通讯设置」权限：没启动"), true);
        return;
    }
    if (!m_hooks.fnStart) {
        setStatus(tr("没接通讯钩子：没启动"), true);
        return;
    }
    QString strErr;   // 20261020 ZJH 起不来的原因 / 起来了但有的问题
    const bool bOk = m_hooks.fnStart(m_nSelId, &strErr);
    refreshInstanceStatus();
    refreshListStates();
    refreshLog();
    if (!bOk) setStatus(tr("起不来：%1").arg(strErr), true);
    else if (!strErr.isEmpty()) setStatus(tr("已启动，但%1").arg(strErr), true);
    else setStatus(tr("已启动（开机也起）"), false);
}

void CommPage::onStop() {
    if (m_eKind != Kind::Instance) return;
    // 20261020 ZJH 先停、再交等着的改动（停着的改不重起；评审 A-M7：原来先交改动会多重起一次）
    commitFocusedEditor();
    m_pApplyTimer->stop();
    if (!canEdit()) {
        setStatus(tr("没有「通讯设置」权限：没停止"), true);
        return;
    }
    if (!m_hooks.fnStop) {
        setStatus(tr("没接通讯钩子：没停止"), true);
        return;
    }
    QString strErr;   // 20261020 ZJH 停时的问题
    const bool bOk = m_hooks.fnStop(m_nSelId, &strErr);
    if (m_bDirty) applyNow();  // 20261020 ZJH 等着的改动：停着交，不重起（宿主那边已经停了；applyNow 的页脚由下面的「已停止」盖掉）
    refreshInstanceStatus();   // 20261020 ZJH 状态、按钮当场跟上（宿主的推送也会来）
    refreshListStates();
    refreshLog();
    if (!bOk) setStatus(tr("没停成：%1").arg(strErr), true);   // 20261020 ZJH 评审 B-M16：原来「停止：%1」意思不清
    else if (!strErr.isEmpty()) setStatus(tr("已停止，但%1").arg(strErr), true);
    else setStatus(tr("已停止（开机不起）"), false);
}

void CommPage::onRemove(bool bAskUser) {
    if (m_eKind != Kind::Instance) return;
    if (!canEdit()) {
        setStatus(tr("没有「通讯设置」权限：没删除"), true);
        return;
    }
    // 20261020 ZJH 问一句（删了连参数一起没了）
    if (bAskUser) {
        const auto eAns = QMessageBox::question(this, tr("删除实例"), tr("删除实例「%1」？它的参数一起删掉；运行中的先停。").arg(m_cur.strName),
                                                QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (eAns != QMessageBox::Yes) return;
    }
    if (!m_hooks.fnRemove) {
        setStatus(tr("没接通讯钩子：没删除"), true);
        return;
    }
    QString strErr;   // 20261020 ZJH 原因
    const QString strName = m_cur.strName;
    CommUiInstance removed;   // 20261025 ZJH P2-b3b：删之前宿主的样子（含开机启动、运行态：撤销按它加回、在跑的再起）
    const bool bRecord = m_fnUndoRecord && undoRecordingNow() && commFindInstance(m_hooks, m_nSelId, &removed);
    if (!m_hooks.fnRemove(m_nSelId, &strErr)) {
        setStatus(tr("没删除：%1").arg(strErr), true);   // 20261020 ZJH 等着的改动留着（评审 A-M8）
        return;
    }
    m_bDirty = false;          // 20261020 ZJH 删掉了：没交的改动作废
    m_bEditInSetup = false;
    if (bRecord) m_fnUndoRecord(commRemoveStep(m_hooks, removed));   // 20261025 ZJH P2-b3b：登记
    m_pApplyTimer->stop();
    m_eKind = Kind::None;
    rebuildList();
    deferRebuildRight();   // 20261020 ZJH 从底部的按钮来：推迟一拍
    setStatus(strErr.isEmpty() ? tr("已删除「%1」").arg(strName) : tr("已删除「%1」，但%2").arg(strName, strErr), !strErr.isEmpty());
}

void CommPage::onAdd(const QString& strPlugin) {
    if (!canEdit()) {
        setStatus(tr("没有「通讯设置」权限：没添加"), true);
        return;
    }
    if (!m_hooks.fnAdd) {
        setStatus(tr("没接通讯钩子：没添加"), true);
        return;
    }
    flushPending();
    QString strErr;   // 20261020 ZJH 原因
    const int nId = m_hooks.fnAdd(strPlugin, &strErr);
    if (nId <= 0) {
        setStatus(tr("没添加：%1").arg(strErr), true);
        return;
    }
    if (m_fnUndoRecord && undoRecordingNow()) {   // 20261025 ZJH P2-b3b：登记（按宿主刚加上的样子：撤销删掉、重做按原编号加回）
        CommUiInstance added;
        if (commFindInstance(m_hooks, nId, &added)) m_fnUndoRecord(commAddStep(m_hooks, added));
    }
    m_eKind = Kind::Instance;   // 20261020 ZJH 选中新实例
    m_nSelId = nId;
    rebuildList();
    rebuildRight();             // 20261020 ZJH 清掉上一个的问题（评审 A-M3）
    if (m_pEditName) {   // 20261020 ZJH 名字框聚焦、全选（多半要改个名字）
        m_pEditName->setFocus();
        m_pEditName->selectAll();
    }
    setStatus(strErr.isEmpty() ? tr("已添加「%1」（停着；按「启动」起）").arg(m_cur.strName) : tr("已添加，但%1").arg(strErr), !strErr.isEmpty());
}

// ===========================================================================
// 公用
// ===========================================================================
void CommPage::setUndoRecorder(std::function<bool()> fnRecording, std::function<void(const CommUndoStep&)> fnRecord) {
    m_fnUndoRecording = std::move(fnRecording);
    m_fnUndoRecord = std::move(fnRecord);
}

void CommPage::resyncAfterUndo() {
    m_bDirty = false;           // 20261025 ZJH 没交的作废（撤之前已落过盘，剩下的只有交不了的）
    m_bEditInSetup = false;
    m_pApplyTimer->stop();
    m_valid = CommUiValidation{};   // 20261025 ZJH 有错的那一项跟着作废（rebuildRight 按宿主重新校验）
    m_strApplyError.clear();
    refreshListStates();        // 20261025 ZJH 左栏（加 / 删 / 改名）；选中的没了会置「没选」
    deferRebuildRight();        // 20261025 ZJH 右栏按宿主重建（推迟一拍：可能是右栏控件所在窗口的快捷键里来的）
}

bool CommPage::undoRecordingNow() const {
    return m_fnUndoRecord && m_fnUndoRecording && m_fnUndoRecording();   // 20261025 ZJH 接了登记、且宿主说此刻要登记
}

bool CommPage::canEdit() const {
    return PermGuard::instance().can(Capability::EditComm);   // 20261020 ZJH 取舍 B-e
}

bool CommPage::currentInstance(CommUiInstance* pOut) const {
    if (m_eKind != Kind::Instance || !m_hooks.fnInstances) return false;   // 20261020 ZJH 选中的不是实例 / 没接钩子
    for (const CommUiInstance& i : m_hooks.fnInstances()) {
        if (i.nId == m_nSelId) {
            *pOut = i;
            return true;
        }
    }
    return false;   // 20261020 ZJH 没了
}

void CommPage::setStatus(const QString& strText, bool bError) {
    m_pLblStatus->setText(strText);
    // 20261020 ZJH 出错标红；其余跟主题（20261028 ZJH P3-e：红取令牌 NG 文字色，原写死 Bootstrap 红；登记成跟主题的行内样式）
    if (bError) bindThemedColor(m_pLblStatus, &ThemeTokens::colorNgText);
    else clearThemedStyle(m_pLblStatus);   // 20261028 ZJH 没出错：清掉行内样式（回落常规字色）
}

// ===========================================================================
// 用例口子
// ===========================================================================
QStringList CommPage::rowsForTest() const {
    QStringList lst;   // 20261020 ZJH 各行
    for (int i = 0; i < m_pList->topLevelItemCount(); ++i) {
        const QTreeWidgetItem* p = m_pList->topLevelItem(i);
        lst << QStringLiteral("%1|%2|%3").arg(p->data(0, kRoleText).toString(), p->text(1), p->text(2));
    }
    return lst;
}

bool CommPage::selectInstanceForTest(int nId) {
    for (int i = 0; i < m_pList->topLevelItemCount(); ++i) {
        QTreeWidgetItem* p = m_pList->topLevelItem(i);
        if (p->data(0, kRoleKind).toInt() == 2 && p->data(0, kRoleId).toInt() == nId) {
            m_pList->setCurrentItem(p);   // 20261020 ZJH 与点那一行同一条路
            return true;
        }
    }
    return false;
}

bool CommPage::selectBuiltinForTest(int nIndex) {
    for (int i = 0; i < m_pList->topLevelItemCount(); ++i) {
        QTreeWidgetItem* p = m_pList->topLevelItem(i);
        if (p->data(0, kRoleKind).toInt() == 1 && p->data(0, kRoleId).toInt() == nIndex) {
            m_pList->setCurrentItem(p);
            return true;
        }
    }
    return false;
}

QStringList CommPage::addMenuForTest() const {
    const_cast<CommPage*>(this)->fillAddMenu();   // 20261020 ZJH 与弹出前同一条路
    QStringList lst;
    for (QAction* p : m_pBtnAdd->menu()->actions()) lst << QStringLiteral("%1|%2").arg(p->text()).arg(p->isEnabled() ? 1 : 0);
    return lst;
}

int CommPage::addInstanceForTest(const QString& strPlugin) {
    fillAddMenu();   // 20261020 ZJH 找菜单里的那一项（灰着 = 做不了）
    for (QAction* p : m_pBtnAdd->menu()->actions()) {
        if (p->text().startsWith(strPlugin + QStringLiteral("  ")) && p->isEnabled()) {
            p->trigger();
            return m_eKind == Kind::Instance ? m_nSelId : 0;
        }
    }
    return 0;
}

QStringList CommPage::groupTitlesForTest() const {
    QStringList lst;
    if (!m_pParamTree) return lst;
    for (int i = 0; i < m_pParamTree->topLevelItemCount(); ++i) lst << m_pParamTree->topLevelItem(i)->text(0);
    return lst;
}

QStringList CommPage::paramRowsForTest() const {
    QStringList lst;
    if (!m_pParamTree) return lst;
    for (int i = 0; i < m_pParamTree->topLevelItemCount(); ++i) {
        const QTreeWidgetItem* g = m_pParamTree->topLevelItem(i);
        for (int j = 0; j < g->childCount(); ++j) lst << QStringLiteral("%1|%2|%3").arg(g->text(0), g->child(j)->text(0), g->child(j)->data(0, Qt::UserRole).toString());
    }
    return lst;
}

bool CommPage::setParamForTest(const QString& strKey, const QVariant& v) {
    QWidget* pEditor = m_mapEditors.value(strKey);   // 20261020 ZJH 编辑器
    if (!pEditor || !pEditor->isEnabled()) return false;
    if (auto* p = qobject_cast<QSpinBox*>(pEditor)) p->setValue(v.toInt());
    else if (auto* p2 = qobject_cast<QDoubleSpinBox*>(pEditor)) p2->setValue(v.toDouble());
    else if (auto* p3 = qobject_cast<QCheckBox*>(pEditor)) p3->setChecked(v.toBool());
    else if (auto* p4 = qobject_cast<QComboBox*>(pEditor)) p4->setCurrentIndex(v.toInt());
    else if (auto* p5 = qobject_cast<QLineEdit*>(pEditor)) {
        p5->setText(v.toString());
        emit p5->editingFinished();   // 20261020 ZJH 同回车 / 失焦
    }
    return true;
}

bool CommPage::typeParamForTest(const QString& strKey, const QString& strText) {
    auto* p = qobject_cast<QLineEdit*>(m_mapEditors.value(strKey).data());   // 20261020 ZJH 只管文本框
    if (!p || !p->isEnabled()) return false;
    p->setFocus();          // 20261020 ZJH 拿到焦点（交值靠之后失焦）
    p->setText(strText);    // 20261020 ZJH 打了字、不按回车
    return p->hasFocus();   // 20261020 ZJH 焦点没落上（窗口不是活动窗口）：这个口子测不了失焦交值，如实返回假
}

bool CommPage::setNameForTest(const QString& strName) {
    if (!m_pEditName || !m_pEditName->isEnabled()) return false;
    m_pEditName->setText(strName);
    emit m_pEditName->editingFinished();
    return true;
}

QString CommPage::nameTextForTest() const {
    return m_pEditName ? m_pEditName->text() : QString();   // 20261020 ZJH 名字框此刻的字
}

bool CommPage::setAccessForTest(quint32 nAccess) {
    if (!m_pComboAccess || !m_pComboAccess->isEnabled()) return false;
    const int nIndex = m_pComboAccess->findData(nAccess);
    if (nIndex < 0) return false;
    m_pComboAccess->setCurrentIndex(nIndex);
    return true;
}

QStringList CommPage::accessChoicesForTest() const {
    QStringList lst;
    if (!m_pComboAccess) return lst;
    for (int i = 0; i < m_pComboAccess->count(); ++i) lst << m_pComboAccess->itemText(i);
    return lst;
}

bool CommPage::startForTest() {
    if (m_pBottom->isHidden() || !m_pBtnStart->isEnabled()) return false;
    m_pBtnStart->click();
    return true;
}

bool CommPage::stopForTest() {
    if (m_pBottom->isHidden() || !m_pBtnStop->isEnabled()) return false;
    m_pBtnStop->click();
    return true;
}

bool CommPage::removeForTest() {
    if (m_pBottom->isHidden() || !m_pBtnRemove->isEnabled()) return false;
    onRemove(false);   // 20261020 ZJH 替人答「删」
    return true;
}

QString CommPage::bannerTextForTest() const {
    return (!m_pBottom->isHidden() && !m_pBanner->isHidden()) ? m_pBanner->text() : QString();   // 20261028 ZJH 底部区与横幅都露着才交回横幅的字（用例读）
}

QString CommPage::bannerLevelForTest() const {
    return m_strBannerLevel;   // 20261028 ZJH P3-e：横幅自己的属性是 info / warn / error，用例要的是模型的原样
}

QString CommPage::fieldLevelForTest(const QString& strKey) const {
    QWidget* p = m_mapEditors.value(strKey);
    return p ? p->property("commLevel").toString() : QString();
}

bool CommPage::fieldEnabledForTest(const QString& strKey) const {
    QWidget* p = m_mapEditors.value(strKey);
    return p && p->isEnabled();
}

QVariant CommPage::fieldValueForTest(const QString& strKey) const {
    QWidget* pEditor = m_mapEditors.value(strKey);   // 20261020 ZJH 编辑器
    if (auto* p = qobject_cast<QSpinBox*>(pEditor)) return p->value();
    if (auto* p2 = qobject_cast<QDoubleSpinBox*>(pEditor)) return p2->value();
    if (auto* p3 = qobject_cast<QCheckBox*>(pEditor)) return p3->isChecked();
    if (auto* p4 = qobject_cast<QComboBox*>(pEditor)) return p4->currentIndex();
    if (auto* p5 = qobject_cast<QLineEdit*>(pEditor)) return p5->text();
    return QVariant();
}

QString CommPage::editorTraitsForTest(const QString& strKey) const {
    QWidget* pEditor = m_mapEditors.value(strKey);   // 20261020 ZJH 编辑器
    if (auto* p = qobject_cast<QSpinBox*>(pEditor)) return QStringLiteral("int|%1|%2..%3").arg(p->suffix()).arg(p->minimum()).arg(p->maximum());
    if (auto* p2 = qobject_cast<QDoubleSpinBox*>(pEditor)) return QStringLiteral("real|%1|%2|%3").arg(p2->suffix()).arg(p2->decimals()).arg(p2->singleStep());
    if (qobject_cast<QCheckBox*>(pEditor)) return QStringLiteral("bool");
    if (auto* p4 = qobject_cast<QComboBox*>(pEditor)) {
        QStringList lst;   // 20261020 ZJH 选项
        for (int i = 0; i < p4->count(); ++i) lst << p4->itemText(i);
        return QStringLiteral("enum|") + lst.join(QLatin1Char(','));
    }
    if (auto* p5 = qobject_cast<QLineEdit*>(pEditor)) {
        if (p5->echoMode() == QLineEdit::Password) return QStringLiteral("password");   // 20261020 ZJH 密码框
        // 20261020 ZJH Q15f 评审 B-I3：带「选目录 / 选文件」按钮的写成 text|<提示>|<按钮可用>
        for (QAction* pAct : p5->actions()) {
            if (pAct->objectName() == QStringLiteral("commParamBrowse_") + strKey) {
                return QStringLiteral("text|%1|%2").arg(pAct->property("widget").toString()).arg(p5->isEnabled() ? 1 : 0);
            }
        }
        return QStringLiteral("text");   // 20261020 ZJH 普通文字框
    }
    return QString();
}

QString CommPage::statusTextForTest() const {
    return m_pLblStatus->text();
}

QString CommPage::stateTextForTest() const {
    return m_pLblState ? m_pLblState->property("plain").toString() : QString();
}

QString CommPage::accessWarningForTest() const {
    return (m_pLblAccessWarn && !m_pLblAccessWarn->isHidden()) ? m_pLblAccessWarn->text() : QString();
}

QString CommPage::runningHintForTest() const {
    return (!m_pBottom->isHidden() && !m_pLblRunningHint->isHidden()) ? m_pLblRunningHint->text() : QString();
}

QString CommPage::builtinTextForTest() const {
    return m_pLblBuiltin ? m_pLblBuiltin->text() : QString();
}

QString CommPage::configNoteForTest() const {
    return m_pLblConfigNote->isHidden() ? QString() : m_pLblConfigNote->text();
}

bool CommPage::pendingForTest() const {
    return m_bDirty || m_pApplyTimer->isActive();
}

QStringList CommPage::logLinesForTest() const {
    return m_pLog->toPlainText().split(QLatin1Char('\n'), Qt::SkipEmptyParts);
}

bool CommPage::buttonEnabledForTest(const QString& strWhich) const {
    const bool bBottom = !m_pBottom->isHidden();   // 20261020 ZJH 底部（只有实例才有）
    if (strWhich == QStringLiteral("start")) return bBottom && m_pBtnStart->isEnabled();
    if (strWhich == QStringLiteral("stop")) return bBottom && m_pBtnStop->isEnabled();
    if (strWhich == QStringLiteral("remove")) return bBottom && m_pBtnRemove->isEnabled();
    if (strWhich == QStringLiteral("add")) return m_pBtnAdd->isEnabled();
    if (strWhich == QStringLiteral("rescan")) return m_pBtnRescan->isEnabled();
    return false;
}

}   // namespace quartz::ui
