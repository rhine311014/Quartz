#include "StatusFooter.h"
#include "UiMetrics.h"   // 20261028 ZJH P3-i（审核 V10）：边距 / 间隔取刻度令牌
#include "ThemedStyle.h"   // 20261028 ZJH P3-e（审核 V18）：烘进行内样式表的令牌色登记成跟主题（切主题重设）
#include "IconNames.h"   // 20261028 ZJH P3-c：相机格的图标名
#include "FooterText.h"   // 20260925 ZJH A8：已运行 / 内存 / 停用 N 的文字
#include "Theme.h"        // 20260925 ZJH A8：「停用 N」用琥珀字
#include <QEvent>         // 20260927 ZJH ① 「存图」格的点击
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPushButton>   // 20261025 ZJH P2-b2：提示后面的动作按钮
#include <QTimer>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {
namespace {

// 20260907 ZJH T5 终审 D4：OK/NG 与丢帧两个 chip 的格式化唯一产出点——setCounters（全量刷新）与新增的
// setCumulative（冻结期间只刷跨帧累计）共用，不允许两处各自拼一份格式字符串（同 RailBar.cpp paintNormal
// 等函数注释里反复出现的那条纪律：两条本该看起来完全一样的路径，不能因为各写各的而悄悄长出差异）
// 20260925 ZJH A8：「本班」改「本工位累计」——系统里并没有班次概念，这两个数是当前工位开机以来的累计，
// 写「本班」会让交接班的人以为换班时清过零
QString formatOkNg(quint64 nOk, quint64 nNg) { return QCoreApplication::translate("quartz::ui::StatusFooter", "本工位累计 OK %1 / NG %2").arg(nOk).arg(nNg); }
// 20261031 ZJH 丢帧 chip 的文字，与 OK / NG 同理只在这一处拼
QString formatDropped(quint64 nDropped) { return QCoreApplication::translate("quartz::ui::StatusFooter", "丢帧 %1").arg(nDropped); }

}   // namespace

// 20261031 ZJH 构造：从左到右依次是相机格、判异格、计数 chip、停用格、弹簧、提示与按钮、通信格、存图格、健康读数
StatusFooter::StatusFooter(QWidget* pParent) : QWidget(pParent) {
    auto* pLayout = new QHBoxLayout(this);  // 20261031 ZJH 底栏横排
    // 20260907 ZJH 简报只明写了 TopBar 的边距/间距（左右 12、间距 8）；StatusFooter 没单独给数字，但顶栏/底栏
    // 在 Task 4 的五区布局里是同一家族的两条固定高度横栏，沿用同一套边距间距，视觉上才像一对而不是两种风格
    pLayout->setContentsMargins(hvMargins(uiTokens().nSpace3, 0));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(12, 0, 12, 0)
    pLayout->setSpacing(uiTokens().nSpace2);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(8)

    // 20261028 ZJH P3-c：相机来源 / 链路格摆最左（原来在顶栏）。先给占位字，宿主第一次 setCameraLink 前也看得出这是哪一格
    m_pCameraChip = new ElidedChip(this);
    m_pCameraChip->setObjectName(QStringLiteral("chip"));            // 20261028 ZJH 对象名：样式表 #chip 那一套胶囊外观
    m_pCameraChip->setChipIcon(QString::fromLatin1(icons::kLive), IconTone::Dim);   // 20261028 ZJH 左边挂相机来源图标（次要色）
    m_pCameraChip->setChipText(tr("相机 —"));                          // 20261028 ZJH 占位字（还没收到相机事件）
    pLayout->addWidget(m_pCameraChip, 0, Qt::AlignVCenter);          // 20261028 ZJH 摆进底栏、竖直居中
    // 20261028 ZJH 评审 P3-bcd 重要 2：相机离线的红字跟主题（原来顶栏那颗挂在 Theme::changed 上，挪过来时漏了）
    connect(&Theme::instance(), &Theme::changed, this, [this] { refreshCameraChip(); });
    // 20261028 ZJH 评审 P3-bcd 重要 4：SPC 判异单独一格，缺省藏起
    m_pSpcChip = new ElidedChip(this);
    m_pSpcChip->setObjectName(QStringLiteral("chip"));               // 20261028 ZJH 对象名：样式表 #chip 那一套胶囊外观
    m_pSpcChip->setChipIcon(QString::fromLatin1(icons::kAlarm), IconTone::Warn);   // 20261028 ZJH 左边挂警示图标（警示色）
    m_pSpcChip->hide();   // 20261028 ZJH 缺省没有判异：藏起
    pLayout->addWidget(m_pSpcChip, 0, Qt::AlignVCenter);                           // 20261028 ZJH 摆进底栏、竖直居中
    m_pSpcTimer = new QTimer(this);   // 20261028 ZJH 8 秒自消的单发定时器
    m_pSpcTimer->setSingleShot(true);   // 20261028 ZJH 只响一次
    // 20261028 ZJH 到期：清字并藏起判异格
    connect(m_pSpcTimer, &QTimer::timeout, this, [this] {
        m_pSpcChip->setChipText(QString());   // 20261028 ZJH 清字
        m_pSpcChip->hide();                   // 20261028 ZJH 藏起
    });

    m_pPartChip = new QLabel(this);           // 20261031 ZJH 件号 chip
    m_pPartChip->setObjectName(QStringLiteral("chip"));  // 20261031 ZJH 对象名：样式表的胶囊外观
    pLayout->addWidget(m_pPartChip, 0, Qt::AlignVCenter);  // 20261031 ZJH 摆进底栏、竖直居中

    m_pOkNgChip = new QLabel(this);                        // 20261031 ZJH OK / NG 累计 chip
    m_pOkNgChip->setObjectName(QStringLiteral("chip"));    // 20261031 ZJH 对象名：样式表的胶囊外观
    pLayout->addWidget(m_pOkNgChip, 0, Qt::AlignVCenter);  // 20261031 ZJH 摆进底栏、竖直居中

    m_pCycleChip = new QLabel(this);                       // 20261031 ZJH 节拍 chip
    m_pCycleChip->setObjectName(QStringLiteral("chip"));   // 20261031 ZJH 对象名：样式表的胶囊外观
    pLayout->addWidget(m_pCycleChip, 0, Qt::AlignVCenter);  // 20261031 ZJH 摆进底栏、竖直居中

    m_pDroppedChip = new QLabel(this);                      // 20261031 ZJH 丢帧 chip
    m_pDroppedChip->setObjectName(QStringLiteral("chip"));  // 20261031 ZJH 对象名：样式表的胶囊外观
    pLayout->addWidget(m_pDroppedChip, 0, Qt::AlignVCenter);  // 20261031 ZJH 摆进底栏、竖直居中

    // 20260925 ZJH A8：「停用 N」紧跟计数——它说的也是"这条线现在检查了多少"。没有停用的时候藏起来
    m_pDisabledChip = new QLabel(this);
    m_pDisabledChip->setObjectName(QStringLiteral("chip"));  // 20261031 ZJH 对象名：样式表的胶囊外观
    m_pDisabledChip->hide();  // 20261031 ZJH 没有停用节点时藏起
    pLayout->addWidget(m_pDisabledChip, 0, Qt::AlignVCenter);  // 20261031 ZJH 摆进底栏、竖直居中

    pLayout->addStretch(1);   // 20260907 ZJH 四个计数 chip 贴左，提示文字贴右——提示通常比计数长，贴右不容易被遮一半

    // 20260907 ZJH 提示不挂 #chip：这是一次性告警/状态文案（相机重连、看门狗告警、软触发超时……），不是常驻计数，
    // 视觉上不该长得跟其余四个 chip 一样像"稳定不变的仪表读数"；保留 QWidget 基底默认样式即可
    m_pHint = new ElidedChip(this);           // 20260925 ZJH P1 复查 R5：窄了省略、全文进 tooltip（理由见头文件）
    m_pHint->setTextFormat(Qt::PlainText);   // 20260907 ZJH 提示文本来自程序拼接的告警文案，可能带用户/方案数据里的 '<'/'>'，同 PropertyPanel 的 m_pHint 一样锁死不解析
    pLayout->addWidget(m_pHint, 0, Qt::AlignVCenter);  // 20261031 ZJH 提示摆在弹簧右边、竖直居中
    // 20261025 ZJH P2-b2：紧跟提示的扁平按钮（「撤销这一步」）。按一次就藏起来、动作只做一次
    m_pHintAction = new QPushButton(this);
    m_pHintAction->setObjectName(QStringLiteral("hintAction"));  // 20261031 ZJH 对象名供样式表认
    m_pHintAction->setFlat(true);  // 20261031 ZJH 扁平样式，看着像一段可点的字
    m_pHintAction->setCursor(Qt::PointingHandCursor);            // 20261031 ZJH 指上去显示手形
    m_pHintAction->hide();         // 20261031 ZJH 没有动作时藏着
    // 20261031 ZJH 点了按钮：先藏起再做动作，保证只做一次
    connect(m_pHintAction, &QPushButton::clicked, this, [this] {
        const std::function<void()> fn = m_fnHintAction;   // 20261025 ZJH 先拷出来：动作里可能又换提示（会丢掉它）
        dropHintAction();          // 20261031 ZJH 藏按钮、清动作
        if (fn) fn();              // 20261031 ZJH 有动作才做
    });
    pLayout->addWidget(m_pHintAction, 0, Qt::AlignVCenter);  // 20261031 ZJH 按钮紧跟在提示右边

    // 20260925 ZJH A8：最右三格健康读数。宽度都有上限（已运行越久越粗、内存两位小数、时钟定长），
    // 不会像不省略的提示那样把窗口撑出屏幕；提示在它们左边，窄了是提示先省略
    // 20260925 ZJH B3：通信那一格排在健康读数之前、提示之后；没有通道时藏起来
    m_pCommChip = new ElidedChip(this);
    m_pCommChip->setObjectName(QStringLiteral("chip"));  // 20261031 ZJH 对象名：样式表的胶囊外观
    m_pCommChip->hide();  // 20261031 ZJH 没有通讯通道时藏起
    pLayout->addWidget(m_pCommChip, 0, Qt::AlignVCenter);  // 20261031 ZJH 摆进底栏、竖直居中
    // 20260927 ZJH ① 结果落库：「存图」格排在通信格之后、健康读数之前；出口没接（宿主不注入状态）时藏起来。
    // 手形光标 + 点击开存储设置——现场最该一眼看到「今天的 NG 图还存不存得下」，也最该一下就能点进去改
    m_pPersistChip = new ElidedChip(this);
    m_pPersistChip->setObjectName(QStringLiteral("chip"));  // 20261031 ZJH 对象名：样式表的胶囊外观
    m_pPersistChip->setCursor(Qt::PointingHandCursor);      // 20261031 ZJH 指上去显示手形，提示可点
    m_pPersistChip->installEventFilter(this);               // 20261031 ZJH 装事件过滤：点它开存储设置
    m_pPersistChip->hide();  // 20261031 ZJH 出口没接时藏起
    pLayout->addWidget(m_pPersistChip, 0, Qt::AlignVCenter);  // 20261031 ZJH 摆进底栏、竖直居中
    for (QLabel** ppChip : {&m_pUptimeChip, &m_pMemChip, &m_pClockChip}) {  // 20261031 ZJH 最右三格：已运行、内存、时钟
        *ppChip = new QLabel(this);  // 20261031 ZJH 新建这一格
        (*ppChip)->setObjectName(QStringLiteral("chip"));                   // 20261031 ZJH 对象名：样式表的胶囊外观
        pLayout->addWidget(*ppChip, 0, Qt::AlignVCenter);                   // 20261031 ZJH 摆进底栏、竖直居中
    }

    // 20260907 ZJH 单次定时器：到点只清空提示文字，不碰四个计数 chip。parent=this，随控件销毁自动释放，
    // 不需要在析构函数里手动 delete
    m_pHintTimer = new QTimer(this);
    m_pHintTimer->setSingleShot(true);     // 20261031 ZJH 只响一次
    // 20261031 ZJH 提示到期：清提示字并藏起按钮
    connect(m_pHintTimer, &QTimer::timeout, this, [this] {
        m_pHint->setChipText(QString());   // 20260925 ZJH 走 setChipText：连 tooltip 一起清
        dropHintAction();                  // 20261025 ZJH P2-b2：提示没了，按钮跟着藏
    });
}

// 20261031 ZJH 一次刷新全部计数：件号、OK / NG、节拍、丢帧
void StatusFooter::setCounters(quint64 nPartNo, quint64 nOk, quint64 nNg, qint64 nCycleUs, quint64 nDropped) {
    // 20260907 ZJH 评审修复轮 1 M4：与 VerdictBlock 同一约定（Frame.h "nPartNo==0 表示未知"）——件号 0
    // 不是真的第 0 件，是"这条没有件号"（超时记录没有帧，或这个工位从没产出过一条记录时 RunWindow 按 0
    // 传进来，onStationSelected 缓存未命中分支）。两处展示件号的地方必须说同一套话，不能判定块显示
    // 「件号 —」，底栏却显示「件号 0」，让操作员纳闷这是不是两个不同的状态
    m_pPartChip->setText(nPartNo == 0 ? tr("件号 —") : tr("件号 %1").arg(nPartNo));
    m_pOkNgChip->setText(formatOkNg(nOk, nNg));  // 20261031 ZJH 本工位累计 OK / NG
    // 20260907 ZJH us→ms 整数截断，与旧版状态栏 updateStatusBar 的"上轮 %3 ms"（c.nLastUs / 1000）同一口径，
    // 操作员看惯的读数不因为搬进新控件换算法
    m_pCycleChip->setText(tr("节拍 %1 ms").arg(nCycleUs / 1000));
    m_pDroppedChip->setText(formatDropped(nDropped));  // 20261031 ZJH 丢帧数
}

// 20261031 ZJH 冻结期间只刷跨帧累计：OK / NG 与丢帧
void StatusFooter::setCumulative(quint64 nOk, quint64 nNg, quint64 nDropped) {
    // 20260907 ZJH T5 终审 D4：只刷跨帧累计两个 chip，件号（m_pPartChip）/节拍（m_pCycleChip）两个 chip 原样
    // 保留——冻结期间它们必须跟图像一起停在冻结那一刻，不能被这个只管累计的窄接口顺带刷新掉
    m_pOkNgChip->setText(formatOkNg(nOk, nNg));
    m_pDroppedChip->setText(formatDropped(nDropped));  // 20261031 ZJH 丢帧数
}

// 20261031 ZJH 刷新最右三格健康读数
void StatusFooter::setHealth(qint64 nUptimeSecs, quint64 nPrivateBytes, const QString& strMemTip, const QString& strClock) {
    m_pUptimeChip->setText(uptimeText(nUptimeSecs));  // 20261031 ZJH 已运行时长
    m_pMemChip->setText(memoryText(nPrivateBytes));   // 20261031 ZJH 进程私有内存
    m_pMemChip->setToolTip(strMemTip);                // 20261031 ZJH 悬停显示内存明细
    m_pClockChip->setText(strClock);                  // 20261031 ZJH 时钟
}

// 20261031 ZJH 「停用 N」格：没有停用的就藏起，有就琥珀字并列出名字
void StatusFooter::setDisabledNodes(const QStringList& lstNames) {
    const QString strText = disabledChipText(static_cast<int>(lstNames.size()));  // 20261031 ZJH 按个数生成文字，0 个时为空
    if (strText.isEmpty()) {       // 20261031 ZJH 没有停用节点
        m_pDisabledChip->hide();   // 没有停用的：不占地方，也不教人习惯性无视一个常年的「停用 0」
        return;                    // 20261031 ZJH 不再往下摆
    }
    m_pDisabledChip->setText(strText);  // 20261031 ZJH 写「停用 N」
    // 20260925 ZJH 琥珀字：不是故障，但生产中这些节点**不检查**，要让人注意到。20261028 ZJH P3-e：登记成跟主题后，切主题当场换色
    bindThemedColor(m_pDisabledChip, &ThemeTokens::colorWarnText);   // 20261028 ZJH P3-e：登记成跟主题的行内样式（审核 V18）
    m_pDisabledChip->setToolTip(tr("这些节点已停用，生产中不检查：\n%1").arg(lstNames.join(QLatin1Char('\n'))));  // 20261031 ZJH 悬停列出被停用的节点名
    m_pDisabledChip->show();  // 20261031 ZJH 露出来
}

// 20261031 ZJH 通讯格：没有通道就藏起，断开用红字
void StatusFooter::setCommChip(const CommChip& chip) {
    if (chip.nTone == 0 || chip.strText.isEmpty()) {  // 20261031 ZJH 没有通道或没有字
        m_pCommChip->hide();                  // 20261031 ZJH 藏起
        return;  // 20261031 ZJH 不再往下摆
    }
    m_pCommChip->setChipText(chip.strText);   // 窄了省略；通道明细本来就在悬停提示里
    // 20260926 ZJH P3 复查 R11：Qt 的布局把压缩量在可压项之间**等分**——提示与通信格都是会让路的标签，一条长提示
    // 出现时红字「PLC1 断开 03:12」会跟着被压成「…」。给通信格一个按全文算、封顶的最小宽：封顶以内它不让路，
    // 压缩全落到提示上；封顶之外（通道名离谱地长）仍省略，主窗口不会被撑出屏幕
    m_pCommChip->setMinimumWidth(qMin(m_pCommChip->fontMetrics().horizontalAdvance(chip.strText) + 12, 320));
    m_pCommChip->setToolTip(chip.strTip);  // 20261031 ZJH 悬停显示各通道明细
    // 20260925 ZJH 断开用红字（与判 NG 同一个文字色令牌）；全通走 #chip 的缺省次要色——常驻但不抢眼
    if (chip.nTone == 2) bindThemedColor(m_pCommChip, &ThemeTokens::colorNgText);   // 20261028 ZJH P3-e：红字登记成跟主题（审核 V18）
    else clearThemedStyle(m_pCommChip);                                              // 20261028 ZJH 全通：清掉（回落 #chip 的次要色）
    m_pCommChip->show();  // 20261031 ZJH 露出来
}

// 20261028 ZJH P3-c：相机格（见头文件）
void StatusFooter::setCameraLink(const QString& strText, bool bOk) {
    m_pCameraChip->setChipText(strText.isEmpty() ? tr("相机 —") : strText);   // 20261028 ZJH 空 = 还没收到过相机事件
    m_bCameraOk = bOk;   // 20261028 ZJH 记下相机好坏（主题切换时按它重配色）
    refreshCameraChip();   // 20261028 ZJH 按好坏换图标色与字色
}

// 20261028 ZJH 相机格的图标色与字色：好 = 次要色，坏 = NG 色（主题切换时也走这里）
void StatusFooter::refreshCameraChip() {
    m_pCameraChip->setChipIcon(QString::fromLatin1(icons::kLive), m_bCameraOk ? IconTone::Dim : IconTone::Ng);   // 20261028 ZJH 图标：好 = 次要色，坏 = NG 色
    // 20261028 ZJH 不 ok 红字；ok 时清空本地样式表回落 #chip 的次要色（别让上一次的红字残留）
    m_pCameraChip->setStyleSheet(m_bCameraOk ? QString() : QStringLiteral("color: %1;").arg(Theme::instance().tokens().colorNgText.name()));
}

// 20261028 ZJH 相机格当前全文（用例读）
QString StatusFooter::cameraText() const {
    return m_pCameraChip->chipText();   // 20261028 ZJH 全文
}

// 20261028 ZJH P3-c：SPC 判异提示——单独一格（评审重要 4：不挤占提示格），8 秒自消；未到期再来一条重新计时
void StatusFooter::showSpcHint(const QString& strText) {
    m_pSpcChip->setChipText(strText);             // 20261028 ZJH 换字（全文进悬停提示）
    m_pSpcChip->setVisible(!strText.isEmpty());   // 20261028 ZJH 空串 = 没什么要说
    m_pSpcTimer->start(8000);                     // 20261028 ZJH 重新计时 8 秒（未到期再来一条也从头算）
}

// 20261028 ZJH 判异格当前全文（用例读）
QString StatusFooter::spcText() const {
    return m_pSpcChip->isHidden() ? QString() : m_pSpcChip->chipText();   // 20261028 ZJH 藏着交回空
}

// 20261031 ZJH 存图格：出口没接就藏起，按三档色上字
void StatusFooter::setPersistChip(const PersistChip& chip) {
    if (chip.nTone == 0 || chip.strText.isEmpty()) {  // 20261031 ZJH 出口没接或没有字
        m_pPersistChip->hide();                       // 20261031 ZJH 藏起
        return;  // 20261031 ZJH 不再往下摆
    }
    m_pPersistChip->setChipText(chip.strText);        // 20261031 ZJH 窄了省略，全文进悬停提示
    // 20260927 ZJH 与通信格同一条理由：给一个按全文算、封顶的最小宽，长提示出现时压缩先落到提示上，「存图已停」不被压成「…」
    m_pPersistChip->setMinimumWidth(qMin(m_pPersistChip->fontMetrics().horizontalAdvance(chip.strText) + 12, 320));
    m_pPersistChip->setToolTip(chip.strTip + tr("\n（点这里打开存储与存图设置）"));  // 20261031 ZJH 悬停显示明细，并提示点这里打开设置
    // 20260927 ZJH 三档色：正常走 #chip 缺省次要色；要注意用琥珀（与「停用 N」同一个令牌）；出事了用红（与判 NG 同一个令牌）
    // 20261028 ZJH P3-e（审核 V18）：两档色登记成跟主题的行内样式（原来烘进样式表、切主题不换）
    if (chip.nTone == 3) bindThemedColor(m_pPersistChip, &ThemeTokens::colorNgText);          // 20261028 ZJH 出事了：红
    else if (chip.nTone == 2) bindThemedColor(m_pPersistChip, &ThemeTokens::colorWarnText);   // 20261028 ZJH 要注意：琥珀
    else clearThemedStyle(m_pPersistChip);                                                     // 20261028 ZJH 正常：回落 #chip 缺省色
    m_pPersistChip->show();  // 20261031 ZJH 露出来
}

// 20261031 ZJH 事件过滤：左键松开在存图格上就报点击并吞掉
bool StatusFooter::eventFilter(QObject* pWatched, QEvent* pEvent) {
    if (pWatched == m_pPersistChip && pEvent->type() == QEvent::MouseButtonRelease  // 20261031 ZJH 是存图格、是松开、且是左键
        && static_cast<QMouseEvent*>(pEvent)->button() == Qt::LeftButton) {
        emit persistChipClicked();  // 20261031 ZJH 报存图格被点了
        return true;                // 20261031 ZJH 吞掉这次点击
    }
    return QWidget::eventFilter(pWatched, pEvent);  // 20261031 ZJH 其余交给基类
}

// 20261031 ZJH 提示此刻的全文（没有提示控件时为空）
QString StatusFooter::hintText() const { return m_pHint ? m_pHint->chipText() : QString(); }

// 20261031 ZJH 显示一条提示，nMs 毫秒后自清，不大于 0 为常驻
void StatusFooter::showHint(const QString& strText, int nMs) {
    dropHintAction();                // 20261025 ZJH P2-b2：换了提示，上一句的按钮不再属于它
    m_pHint->setChipText(strText);   // 20260925 ZJH 不能用 setText：ElidedChip 要记住全文，省略过一次原文就找不回来
    // 20260925 ZJH P3 复查 R9：<= 0 = 常驻，停掉定时器（上一句的倒计时不能把这一句清掉）
    if (nMs <= 0) { m_pHintTimer->stop(); return; }
    m_pHintTimer->start(nMs);   // 20260907 ZJH 已在跑的定时器 start() 会先停后启：这一行本身就是"重置计时"，不用先手动 stop()
}

// 20261031 ZJH 只在提示还是以 strPrefix 开头时才清掉它
void StatusFooter::clearHintIf(const QString& strPrefix) {
    if (!m_pHint->chipText().startsWith(strPrefix)) return;   // 已经被别的提示替掉了：不动它
    m_pHintTimer->stop();  // 20261031 ZJH 停掉自清计时
    m_pHint->setChipText(QString());  // 20261031 ZJH 清掉提示字
    dropHintAction();   // 20261025 ZJH P2-b2
}

// 20261031 ZJH 显示一条提示，后面挂一颗按钮，按下去做 fnAction
void StatusFooter::showHintAction(const QString& strText, int nMs, const QString& strAction, std::function<void()> fnAction) {
    showHint(strText, nMs);                  // 20261025 ZJH 先摆提示（会丢掉上一句的按钮）
    m_fnHintAction = std::move(fnAction);    // 20261025 ZJH 再挂这一句的
    m_pHintAction->setText(strAction);       // 20261031 ZJH 按钮上的字
    m_pHintAction->setVisible(static_cast<bool>(m_fnHintAction));  // 20261031 ZJH 有动作才露按钮
}

// 20261031 ZJH 藏起提示后面的按钮并丢掉它的动作
void StatusFooter::dropHintAction() {
    m_fnHintAction = nullptr;  // 20261031 ZJH 丢掉动作
    if (m_pHintAction) m_pHintAction->hide();  // 20261031 ZJH 藏起按钮
}

}
