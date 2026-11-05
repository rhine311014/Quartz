#include "SetupNavigator.h"
#include "UiMetrics.h"   // 20261028 ZJH P3-i（审核 V10）：边距 / 间隔取刻度令牌

#include "Theme.h"

#include <QBoxLayout>   // 20261011 ZJH Q2b-T6：紧凑模式换方向
#include <QLabel>
#include <QMouseEvent>
#include <QVBoxLayout>

namespace quartz::ui {

namespace {
// 20260914 ZJH chip 的内边距与两块文字之间的行距。写成常量而不是散在布局调用里：五个 chip 必须
// 一模一样宽高，否则 chip 条看上去会像随机排的方块
// 20261028 ZJH P3-i（审核 V10）：两个内边距改取刻度令牌（原 constexpr 10 / 8）——横向 10 → 12（nSpace3）、竖向 8（nSpace2）；
// 写成函数而不是常量：令牌在运行期才有（深浅两套同值，读一次与读多次一样）
int chipPadH() { return uiTokens().nSpace3; }   // 20261028 ZJH chip 左右内边距
int chipPadV() { return uiTokens().nSpace2; }   // 20261028 ZJH chip 上下内边距、chip 之间与整条外边距
constexpr int kNavWidth = 168;   // 20260914 ZJH 导航条固定宽：中央图像区才是主角，导航不参与拉伸
                                 // 20260930 ZJH 改版后是**最小宽**，见构造函数
}   // namespace

// 20261031 ZJH 建导航条：竖排五个 chip，每个两块文字，装事件过滤器收点击
SetupNavigator::SetupNavigator(QWidget* pParent) : QWidget(pParent) {
    // 20260930 ZJH 调机界面改版：固定宽改成最小宽。导航早已摆进 12×8 网格，列宽由网格按比例定，
    // 固定 168 只会在它右边留一条空白；而改版后它夹在判定块与工具目录之间（两者都撑满左栏 2 列），
    // 唯独它窄一截，左栏三块的右边沿对不齐。最小宽留着：再窄 chip 里的提示语就要折成三四行
    setMinimumWidth(kNavWidth);
    auto* pLayout = new QVBoxLayout(this);                     // 20261031 ZJH 竖排放五个 chip
    pLayout->setContentsMargins(uniformMargins(chipPadV()));   // 20261028 ZJH P3-i：取刻度令牌（原常量 kChipPadV）
    pLayout->setSpacing(chipPadV());                           // 20261028 ZJH P3-i：同上

    // 20260914 ZJH 五个 chip 按 allSetupSteps() 的顺序建。遍历那张表而不是手写五遍：
    // 将来加一步只要动枚举，这里不会漏（SetupSteps.cpp 的 allSetupSteps 注释里是同一条理由）
    for (SetupStep step : allSetupSteps()) {
        Chip chip;  // 20261031 ZJH 这一步的 chip
        chip.pRoot = new QWidget(this);                  // 20261031 ZJH chip 外框
        chip.pRoot->setCursor(Qt::PointingHandCursor);   // 20260914 ZJH 明示可点：chip 没有按钮外形，光标是唯一的暗示
        auto* pChipLayout = new QVBoxLayout(chip.pRoot);                      // 20261031 ZJH chip 内竖排：标题在上、提示在下
        pChipLayout->setContentsMargins(hvMargins(chipPadH(), chipPadV()));   // 20261028 ZJH P3-i：取刻度令牌（原常量 kChipPadH / kChipPadV）
        pChipLayout->setSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(2)

        chip.pTitle = new QLabel(chip.pRoot);          // 20261031 ZJH 标题行
        chip.pHint = new QLabel(chip.pRoot);           // 20261031 ZJH 提示行
        // 20260914 ZJH 提示语会比 chip 宽（"还有 3 条检查项没设上下限"），必须换行而不是被裁掉——
        // 那句话正是这条导航存在的理由，裁掉一半等于没写
        chip.pHint->setWordWrap(true);
        // 20260914 ZJH 两块文字都锁 PlainText：提示语里带用户起的方案名/节点名，AutoText 的启发式
        // 判断有机会把 "<3" 这样的片段当成标签开头吃掉（同 PropertyPanel 提示条的既有处理）
        chip.pTitle->setTextFormat(Qt::PlainText);
        chip.pHint->setTextFormat(Qt::PlainText);  // 20261031 ZJH 提示行也按纯文本
        pChipLayout->addWidget(chip.pTitle);       // 20261031 ZJH 标题放上面
        pChipLayout->addWidget(chip.pHint);        // 20261031 ZJH 提示放下面

        // 20260914 ZJH 点击：chip 是个裸 QWidget 没有 clicked 信号，装事件过滤器比给每个 chip 派生
        // 一个子类省事得多，而且五个 chip 的行为完全一样，派生五次没有任何收益
        chip.pRoot->installEventFilter(this);
        chip.pRoot->setProperty("qzStep", static_cast<int>(step));   // 过滤器里靠它认出是哪一步

        pLayout->addWidget(chip.pRoot);  // 20261031 ZJH chip 依次往下排
        m_vecChips.push_back(chip);      // 20261031 ZJH 记下 chip，下标就是步骤号
    }
    pLayout->addStretch(1);   // 20260914 ZJH 五个 chip 贴顶，余下空白在底部——不要让它们竖直方向均分拉开

    // 20260914 ZJH chip 的底色/文字色是**手算**的（按 StepState 从令牌取三档色），切主题时令牌的值
    // 本身会变，而已经写进样式表的那串十六进制不会。必须订阅 Theme::changed 主动重上色——这正是 M0
    // 刚在 PropertyPanel 上修过的那一类缺口，新写的自绘件不许再犯
    connect(&Theme::instance(), &Theme::changed, this, [this] { applyTheme(); });
    rebuild();  // 20261031 ZJH 按初始事实画一遍
}

// 20261031 ZJH 收 chip 上的鼠标事件：在 chip 内松开左键就选中那一步并发信号
bool SetupNavigator::eventFilter(QObject* pWatched, QEvent* pEvent) {
    // 20260914 ZJH 只认左键释放，不认按下：按下就切会让"按下去发现点错了、拖开再松手"这个所有人
    // 都有的撤销习惯失效（同 QPushButton 的既有语义）
    if (pEvent->type() == QEvent::MouseButtonRelease) {  // 20261031 ZJH 只看鼠标释放
        auto* pMouse = static_cast<QMouseEvent*>(pEvent);  // 20261031 ZJH 转成鼠标事件取按键与位置
        if (pMouse->button() == Qt::LeftButton) {          // 20261031 ZJH 只认左键
            auto* pWidget = qobject_cast<QWidget*>(pWatched);  // 20261031 ZJH 被点的 chip 外框
            // 20260914 ZJH 释放点必须仍在这个 chip 内：拖出去再松手 = 用户反悔了
            if (pWidget && pWidget->rect().contains(pMouse->position().toPoint())) {
                const QVariant varStep = pWidget->property("qzStep");  // 20261031 ZJH chip 上记的步骤号
                if (varStep.isValid()) {  // 20261031 ZJH 是我们装过的 chip 才处理
                    const auto step = static_cast<SetupStep>(varStep.toInt());  // 20261031 ZJH 还原成步骤枚举
                    // 20260914 ZJH 选中态先落，再发信号：槽里若回头问 currentStep()，读到的得是新值
                    m_current = step;
                    rebuild();                // 20261031 ZJH 按新选中重刷
                    emit stepChanged(step);   // 用户真的点了才发（程序化的 selectStep 不走这条路）
                    return true;              // 20261031 ZJH 事件已处理，不再往下传
                }
            }
        }
    }
    return QWidget::eventFilter(pWatched, pEvent);  // 20261031 ZJH 别的事件照基类处理
}

// 20261031 ZJH 收新的事实快照，整条重算
void SetupNavigator::setFacts(const SetupFacts& facts) {
    m_facts = facts;  // 20261031 ZJH 记下全量快照
    rebuild();        // 20261031 ZJH 按新事实重刷
}

// 20261031 ZJH 程序化选中某一步，不回发信号
void SetupNavigator::selectStep(SetupStep step) {
    if (m_current == step) return;   // 20260914 ZJH 没变就不重刷，免得吃掉焦点
    m_current = step;                // 20261031 ZJH 记下新选中
    rebuild();                       // 20261031 ZJH 按新选中重刷
    // 20260914 ZJH 刻意**不** emit stepChanged：见头文件，程序化选中回发会让接线方分不开
    // "界面在同步自己"与"用户点了"，只能加标志位去猜（RailBar::selectStation 的既有约定）
}

// 20261031 ZJH 切换紧凑与竖排两种摆法，只改摆法不改状态
void SetupNavigator::setCompact(bool bCompact) {
    if (bCompact == m_bCompact) return;   // 20261011 ZJH 没变
    m_bCompact = bCompact;                // 20261031 ZJH 记下新模式
    // 20261011 ZJH 竖排 ⇄ 横排：同一个盒式布局换方向（不重建 chip：事件过滤器与属性都在 chip 上）
    if (auto* pBox = qobject_cast<QBoxLayout*>(layout())) {
        pBox->setDirection(bCompact ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom);       // 20261031 ZJH 紧凑横排，否则竖排
        pBox->setContentsMargins(uniformMargins(bCompact ? uiTokens().nSpace1 : chipPadV()));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(bCompact ? 2 : kChipPadV, bCompact ? 2 : kChipPadV, bCompact ? 2 : kChipPadV, bCompact ? 2 : kChipPadV)
        pBox->setSpacing(bCompact ? uiTokens().nSpace1 : chipPadV());   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(bCompact ? 3 : kChipPadV)
    }
    for (Chip& chip : m_vecChips) {          // 20261031 ZJH 逐个 chip 调整提示显隐与内边距
        chip.pHint->setVisible(!bCompact);   // 20261011 ZJH 紧凑：提示进悬停提示（rebuild 里写）
        if (auto* pChipLayout = chip.pRoot->layout()) pChipLayout->setContentsMargins(hvMargins(bCompact ? uiTokens().nSpace2 : chipPadH(), bCompact ? uiTokens().nSpace1 : chipPadV()));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(bCompact ? 6 : kChipPadH, bCompact ? 2 : kChipPadV, bCompact ? 6 : kChipPadH, bCompact ? 2 : kChipPadV)
    }
    if (bCompact) {           // 20261031 ZJH 紧凑：去掉最小宽，钉死高度
        setMinimumWidth(0);   // 20261011 ZJH 横排不要竖排那条固定宽
        setFixedHeight(44);   // 20261011 ZJH 与编辑器顶栏同高（网格第 0 行锁在 44 px）
    } else {                  // 20261031 ZJH 竖排：解除高度钉死，恢复最小宽
        setMinimumHeight(0);  // 20261031 ZJH 解除最小高
        setMaximumHeight(QWIDGETSIZE_MAX);  // 20261031 ZJH 解除最大高
        setMinimumWidth(kNavWidth);         // 20261031 ZJH 恢复竖排的最小宽
    }
    rebuild();  // 20261031 ZJH 按新模式重刷文字与悬停
}

// 20261031 ZJH 按当前事实与选中重写每个 chip 的文字，再重上色
void SetupNavigator::rebuild() {
    for (int i = 0; i < m_vecChips.size() && i < kSetupStepCount; ++i) {                       // 20261031 ZJH 逐个 chip，不越过步骤总数
        const auto step = static_cast<SetupStep>(i);  // 20261031 ZJH 下标就是步骤号
        m_vecChips[i].pRoot->setToolTip(m_bCompact ? stepHintOf(step, m_facts) : QString());   // 20261011 ZJH Q2b-T6：紧凑时提示进悬停提示
        // 20260914 ZJH 状态与文字每次都**现算**，本类一个字都不缓存——缓存一份就会与 SetupSteps 的
        // 判据脱钩，那正是"手算颜色不订阅主题"那一类缺陷的同款成因
        m_vecChips[i].pTitle->setText(stepTitleOf(step));  // 20261031 ZJH 标题文字
        m_vecChips[i].pHint->setText(stepHintOf(step, m_facts));  // 20261031 ZJH 提示文字（紧凑时被藏起，内容照写）
    }
    applyTheme();  // 20261031 ZJH 文字写完重上色
}

// 20261031 ZJH 只重上色：按状态与是否选中取标题、提示与底色
void SetupNavigator::applyTheme() {
    const ThemeTokens& t = Theme::instance().tokens();  // 20261031 ZJH 当前主题的颜色令牌
    for (int i = 0; i < m_vecChips.size() && i < kSetupStepCount; ++i) {  // 20261031 ZJH 逐个 chip 上色
        const auto step = static_cast<SetupStep>(i);                      // 20261031 ZJH 下标就是步骤号
        const StepState state = stepStateOf(step, m_facts);               // 20261031 ZJH 这一步此刻的状态
        const bool bCurrent = (step == m_current);                        // 20261031 ZJH 是不是选中的那一步

        // 20260914 ZJH 三档配色，语义各自对应一件事：
        //   Done    → colorOk（这一步齐了）
        //   Todo    → colorText（轮到你了，正常可读）
        //   Blocked → colorTextDim（还轮不到，灰着但**看得见**）
        // Blocked 用灰字而不是 setEnabled(false)：禁用控件在很多样式下连文字都糊掉，而那句
        // "先在第 ② 步把图配出来"恰恰是用户此刻最需要读到的一句话。chip 照样可点——点进去让他
        // 看见那一页长什么样没有坏处，真正的拦截在各页自己的入口上
        QColor colorTitle = t.colorText;
        switch (state) {  // 20261031 ZJH 按状态挑标题色
        case StepState::Done:    colorTitle = t.colorOkText; break;  // 20261031 ZJH 齐了：绿字
        case StepState::Todo:    colorTitle = t.colorText; break;    // 20261031 ZJH 待办：正常字
        case StepState::Blocked: colorTitle = t.colorTextDim; break;  // 20261031 ZJH 还轮不到：灰字
        }

        // 20260914 ZJH 选中的那一步用主色底 + colorOnAccent 文字。colorOnAccent 存在的理由正是这个：
        // colorText 是为中性背景设计的，压在饱和彩色块上对比度不够（ThemeTokens.h 那条注释的原话）
        const QColor colorBg = bCurrent ? t.colorPrimary : t.colorPanel;
        // 20261031 ZJH 选中时字压在主色底上，用专配的对比色
        const QColor colorText = bCurrent ? t.colorOnAccent : colorTitle;
        const QColor colorHint = bCurrent ? t.colorOnAccent : t.colorTextDim;  // 20261031 ZJH 提示色：选中同上，否则次要色

        // 20261031 ZJH chip 外框：底色、边框与圆角
        m_vecChips[i].pRoot->setStyleSheet(
            QStringLiteral("background: %1; border: 1px solid %2; border-radius: %3px;")
                .arg(colorBg.name(), t.colorBorder.name(), QString::number(t.nRadiusPx)));
        // 20261031 ZJH 标题：透明底，字号比正文大一号
        m_vecChips[i].pTitle->setStyleSheet(
            QStringLiteral("background: transparent; color: %1; font-size: %2pt;")
                .arg(colorText.name(), QString::number(t.nFontPt + 1)));
        // 20261031 ZJH 提示：透明底，字号比正文小一号
        m_vecChips[i].pHint->setStyleSheet(
            QStringLiteral("background: transparent; color: %1; font-size: %2pt;")
                .arg(colorHint.name(), QString::number(t.nFontPt - 1)));
    }
}

}
