#include "NodeSetupBar.h"
#include "UiMetrics.h"   // 20261028 ZJH P3-i（审核 V10）：边距 / 间隔取刻度令牌
#include "ButtonTone.h"   // 20260925 ZJH B4：「确定」用主色
#include "IconNames.h"   // 20261028 ZJH P3-z（设计 §3「编辑器工具条、节点设置条同一套写法」）：按钮图标名
#include "Icons.h"       // 20261028 ZJH P3-z：themedIcon（跟主题取色、按缩放比画）

#include "Theme.h"
#include "EditorKeys.h"   // 20260925 ZJH A4：按键与提示从同一张表取

#include <QComboBox>        // 20260928 ZJH ⑤b P4：「看第几个」
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>   // 20260928 ZJH ⑤b P4：程序设值不发信号

namespace quartz::ui {

NodeSetupBar::NodeSetupBar(QWidget* pParent) : QWidget(pParent) {
    setFixedHeight(44);   // 20260909 ZJH 与 TopBar / EditorToolBar 同高：三个窗口的顶栏摆法保持同一种

    auto* pLayout = new QHBoxLayout(this);
    pLayout->setContentsMargins(hvMargins(uiTokens().nSpace3, 0));   // 同 EditorToolBar：左右边距 12，固定高度不留竖直边距（20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(12, 0, 12, 0)）
    pLayout->setSpacing(uiTokens().nSpace2);                       // 同 EditorToolBar：间距 8（20261028 ZJH P3-i：取刻度令牌，原 setSpacing(8)）

    // ---- 左侧：产品名 + 「工位 · 节点 · 类型」chip，贴左排列 ----
    m_pTitle = new QLabel(tr("节点设置"), this);
    m_pTitle->setObjectName(QStringLiteral("title"));   // 复用 Theme.cpp 的 QLabel#title 规则（字号/加粗），颜色下面再叠一层 colorAccent
    pLayout->addWidget(m_pTitle, 0, Qt::AlignVCenter);

    m_pChip = new QLabel(QStringLiteral("—"), this);   // 20260909 ZJH 占位：open() 之前还不知道是哪个节点
    m_pChip->setObjectName(QStringLiteral("chip"));
    // 20260909 ZJH 同 TopBar 三处 chip 的既有防御：工位名/节点名来自方案 JSON、由用户自己起名，强制 PlainText
    // 防止内容恰好含 '<'/'>' 被 Qt::AutoText 启发式误判成 HTML 标签（轻则名字被吞掉一段，重则当富文本渲染）
    m_pChip->setTextFormat(Qt::PlainText);
    pLayout->addWidget(m_pChip, 0, Qt::AlignVCenter);

    // ---- 中段：工作图来源（一格状态文字 + 两个换图按钮）----
    // 20260909 ZJH 这一段与两侧各留一个弹簧：来源这一格的文字长短不一（文件名可能很长），夹在两个弹簧
    // 中间才不会把右侧按钮挤出窗口，也不会在窗口拉宽时飘到正中间去
    pLayout->addStretch(1);

    auto* pSourceLabel = new QLabel(tr("工作图来源："), this);
    pLayout->addWidget(pSourceLabel, 0, Qt::AlignVCenter);

    m_pSource = new QLabel(tr("无工作图"), this);
    m_pSource->setObjectName(QStringLiteral("chip"));
    m_pSource->setTextFormat(Qt::PlainText);   // 20260909 ZJH 内容含用户选的文件名，同上防 HTML 误解析
    pLayout->addWidget(m_pSource, 0, Qt::AlignVCenter);

    m_pBtnPick = new QPushButton(tr("换图…"), this);
    m_pBtnPick->setObjectName(QStringLiteral("nsbPick"));   // 20261028 ZJH P3-z：用例按对象名找（同顶栏、编辑器工具条）
    m_pBtnPick->setIcon(themedIcon(QString::fromLatin1(icons::kFolderOpen)));   // 20261028 ZJH P3-z：图标 + 字（同 EditorToolBar 的写法）
    m_pBtnPick->setToolTip(tr("从磁盘选一张图片当工作图（参考图/试跑都用它）"));
    connect(m_pBtnPick, &QPushButton::clicked, this, &NodeSetupBar::pickImageClicked);
    pLayout->addWidget(m_pBtnPick, 0, Qt::AlignVCenter);

    m_pBtnGrab = new QPushButton(tr("抓当前帧"), this);
    m_pBtnGrab->setObjectName(QStringLiteral("nsbGrab"));   // 20261028 ZJH P3-z：用例按对象名找
    m_pBtnGrab->setIcon(themedIcon(QString::fromLatin1(icons::kCamera)));   // 20261028 ZJH P3-z：相机（从产线取帧；评审：用按钮的相机名，不借工具库的类别名）
    m_pBtnGrab->setToolTip(tr("把这个工位产线上最近一帧取过来当工作图"));
    connect(m_pBtnGrab, &QPushButton::clicked, this, &NodeSetupBar::grabFrameClicked);
    pLayout->addWidget(m_pBtnGrab, 0, Qt::AlignVCenter);

    pLayout->addStretch(1);

    // ---- 右侧：两个运行按钮 + 关闭 ----
    // 20260914 ZJH M0（缺口存档 U-09 文案统一）：原文是「试跑」，编辑器顶栏那个**同样动作**的按钮叫
    // 「试跑一帧」。同一个操作员在同一天里会先后用到这两个窗口，两个名字会让他怀疑是两件不同的事
    // （"试跑"会不会是连续跑？），而它们背后都是 runAllClicked → 本地把整条流程按一帧跑一遍。
    // 统一取更长的那个：「一帧」这三个字正是要和"连续运行"划清界限的那部分信息，删掉才是真的丢东西。
    // 宽度也不吃亏——与紧挨着的「运行到此」同为四字
    // 20260928 ZJH ⑤b P4（R14）：「看第几个」——本节点在逐个检测区里、上一轮跑出 N 个时才出现。选一个 = 只跑那一个看它；
    // 改参后的自动单跑也只跑它（调一个阈值不必等 N 个都跑完），「试跑一帧」「运行到此」照旧全跑
    m_pInstPick = new QComboBox(this);
    m_pInstPick->setToolTip(tr("逐个检测：看第几个。改参后只重跑这一个；「试跑一帧」「运行到此」照旧全跑"));
    m_pInstPick->setSizeAdjustPolicy(QComboBox::AdjustToContents);   // 「看 #12 · NG」这么宽就够，不占弹簧的地方
    m_pInstPick->hide();
    connect(m_pInstPick, &QComboBox::activated, this, &NodeSetupBar::instanceChosen);   // activated 只在用户选的时候发
    pLayout->addWidget(m_pInstPick, 0, Qt::AlignVCenter);

    m_pBtnRun = new QPushButton(tr("试跑一帧"), this);
    m_pBtnRun->setObjectName(QStringLiteral("nsbRun"));   // 20261028 ZJH P3-z：用例按对象名找
    m_pBtnRun->setIcon(themedIcon(QString::fromLatin1(icons::kPlay)));   // 20261028 ZJH P3-z：同编辑器顶栏「试跑一帧」的图标
    m_pBtnRun->setToolTip(keys::tipText(tr("用工作图在本地把这个工位的流程整条跑一遍"), keys::setupRunAll()));
    // 20260925 ZJH A4：与编辑器顶栏「试跑一帧」同一个键（F5），两个窗口手感一致。挂在按钮上：
    // 会话进行中按钮被禁用时（refreshBarEnabled），这个键也跟着失效，不用另写判断
    m_pBtnRun->setShortcut(keys::setupRunAll());
    connect(m_pBtnRun, &QPushButton::clicked, this, &NodeSetupBar::runAllClicked);
    pLayout->addWidget(m_pBtnRun, 0, Qt::AlignVCenter);

    m_pBtnRunTo = new QPushButton(tr("运行到此"), this);
    m_pBtnRunTo->setObjectName(QStringLiteral("nsbRunTo"));   // 20261028 ZJH P3-z：用例按对象名找
    m_pBtnRunTo->setIcon(themedIcon(QString::fromLatin1(icons::kSingle)));   // 20261028 ZJH P3-z：走到这一步为止
    m_pBtnRunTo->setToolTip(keys::tipText(tr("只跑到这个节点（含）为止，后面的节点不跑"), keys::setupRunTo()));
    m_pBtnRunTo->setShortcut(keys::setupRunTo());   // 20260925 ZJH A4：与编辑器的「运行到此」同一个键（F6）
    connect(m_pBtnRunTo, &QPushButton::clicked, this, &NodeSetupBar::runToNodeClicked);
    pLayout->addWidget(m_pBtnRunTo, 0, Qt::AlignVCenter);

    // 20260922 ZJH 确定 / 取消（用户 09-22）。摆在「关闭」左边：从左到右是
    // 「试跑一帧 | 运行到此 | 确定 | 取消 | 关闭」，动作在前、去留在后
    m_pBtnOk = new QPushButton(tr("确定"), this);
    m_pBtnOk->setObjectName(QStringLiteral("nsbOk"));   // 20261028 ZJH P3-z：用例按对象名找
    // 20261028 ZJH P3-z：主色实心底上的图标取彩底白（同顶栏绿 / 红实心按钮的写法）
    m_pBtnOk->setIcon(themedIcon(QString::fromLatin1(icons::kCheck), IconTone::OnAccent));
    m_pBtnOk->setToolTip(tr("保留这次改的全部参数并关窗"));
    connect(m_pBtnOk, &QPushButton::clicked, this, &NodeSetupBar::okClicked);
    // 20260925 ZJH B4：「确定」是这个窗里要做的那件事——主色。这里不是对话框，样式表的 :default 规则管不到，手动标
    setButtonTone(m_pBtnOk, ButtonTone::Primary);
    pLayout->addWidget(m_pBtnOk, 0, Qt::AlignVCenter);
    m_pBtnCancel = new QPushButton(tr("取消"), this);
    m_pBtnCancel->setObjectName(QStringLiteral("nsbCancel"));   // 20261028 ZJH P3-z：用例按对象名找
    m_pBtnCancel->setIcon(themedIcon(QString::fromLatin1(icons::kUndo)));   // 20261028 ZJH P3-z：撤回（参数退回开窗那一刻）
    m_pBtnCancel->setToolTip(tr("把参数退回打开这个窗口时的样子并关窗（已经训练出来的模型会按旧参数重训回去）"));
    connect(m_pBtnCancel, &QPushButton::clicked, this, &NodeSetupBar::cancelClicked);
    pLayout->addWidget(m_pBtnCancel, 0, Qt::AlignVCenter);
    m_pBtnClose = new QPushButton(tr("关闭"), this);
    m_pBtnClose->setObjectName(QStringLiteral("nsbClose"));   // 20261028 ZJH P3-z：用例按对象名找
    m_pBtnClose->setIcon(themedIcon(QString::fromLatin1(icons::kClose)));   // 20261028 ZJH P3-z：关窗
    // 20261028 ZJH P3-z：原来这颗没有提示（同一条里只有它没有）——补上，说清与「确定」同义
    m_pBtnClose->setToolTip(tr("关窗：保留这次改的参数（同「确定」）"));
    // 20260909 ZJH 「关闭」永远可点，不参与 setRunEnabled/setGrabEnabled 的禁用——用户任何时候都得能退出来，
    // 会话进行中关窗由 NodeSetupWindow::closeEvent 的 cancelAll() 负责收干净
    connect(m_pBtnClose, &QPushButton::clicked, this, &NodeSetupBar::closeClicked);
    pLayout->addWidget(m_pBtnClose, 0, Qt::AlignVCenter);

    // 20260909 ZJH 标题色不是纯 QSS 选择器能覆盖的（局部样式表随 kind 变），必须显式订阅 Theme::changed
    // 主动刷新，否则深浅切换那一刻它会停在旧配色上（同 EditorToolBar 构造函数末尾的既有写法）
    connect(&Theme::instance(), &Theme::changed, this, [this] { refreshTitleColor(); });
    refreshTitleColor();
}

void NodeSetupBar::setTitle(const QString& strStation, const QString& strNode, const QString& strType, bool bEnabled) {
    // 20260909 ZJH 三段用 " · " 连接，与运行画面 chip 的既有分隔符一致。两种情况只显示前两段：
    // ① 类型为空（未知算子 / 还没 open 过）——不留一个尾随的分隔符；
    // ② 节点名恰好就是类型的中文名（缺省方案里那个节点就叫「形状匹配」，很常见）——写成
    //    「工位1 · 形状匹配 · 形状匹配」像是控件出了错，重复那一段不带任何信息
    const bool bSame = (strType == strNode);
    m_pChip->setText((strType.isEmpty() || bSame) ? QStringLiteral("%1 · %2").arg(strStation, strNode)
                                                  : QStringLiteral("%1 · %2 · %3").arg(strStation, strNode, strType));
    // 20260922 ZJH 停用的节点把这件事写在标题最后。**不是装饰**：停用的节点试跑时被
    // FlowEngine 整个跳过（FlowEngine::run 的停用分支），在这里改的参数一个都不会生效，
    // 而窗口其余部分看起来与正常节点毫无分别
    if (!bEnabled) m_pChip->setText(m_pChip->text() + tr("\u3000·\u3000已停用（试跑会跳过它）"));
}

void NodeSetupBar::setSourceText(const QString& strText) {
    // 20260909 ZJH 空串按「无工作图」显示：这一格永远有字，空着会被当成控件坏了
    m_pSource->setText(strText.isEmpty() ? tr("无工作图") : strText);
}

void NodeSetupBar::setRunEnabled(bool bEnabled) {
    m_pBtnRun->setEnabled(bEnabled);
    m_pBtnRunTo->setEnabled(bEnabled);
    m_pInstPick->setEnabled(bEnabled);   // 20260928 ZJH ⑤b P4：选一个就是跑一次，跑着时同样不给点
}

void NodeSetupBar::setInstanceChoices(const QStringList& lstLabels, int nCurrent) {
    const QSignalBlocker blocker(m_pInstPick);   // 程序设值：清表、灌表、设选中都不发信号
    m_pInstPick->clear();
    m_pInstPick->addItems(lstLabels);
    if (nCurrent >= 0 && nCurrent < lstLabels.size()) m_pInstPick->setCurrentIndex(nCurrent);
    m_pInstPick->setVisible(!lstLabels.isEmpty());   // 空 = 本节点不是逐个的：收起
}

void NodeSetupBar::setGrabEnabled(bool bEnabled) {
    m_pBtnPick->setEnabled(bEnabled);
    m_pBtnGrab->setEnabled(bEnabled);
}

void NodeSetupBar::refreshTitleColor() {
    const ThemeTokens& t = Theme::instance().tokens();
    m_pTitle->setStyleSheet(QStringLiteral("color: %1;").arg(t.colorAccent.name()));
}

}
