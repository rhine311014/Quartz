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

SetupNavigator::SetupNavigator(QWidget* pParent) : QWidget(pParent) {
    // 20260930 ZJH 调机界面改版：固定宽改成最小宽。导航早已摆进 12×8 网格，列宽由网格按比例定，
    // 固定 168 只会在它右边留一条空白；而改版后它夹在判定块与工具目录之间（两者都撑满左栏 2 列），
    // 唯独它窄一截，左栏三块的右边沿对不齐。最小宽留着：再窄 chip 里的提示语就要折成三四行
    setMinimumWidth(kNavWidth);
    auto* pLayout = new QVBoxLayout(this);
    pLayout->setContentsMargins(uniformMargins(chipPadV()));   // 20261028 ZJH P3-i：取刻度令牌（原常量 kChipPadV）
    pLayout->setSpacing(chipPadV());                           // 20261028 ZJH P3-i：同上

    // 20260914 ZJH 五个 chip 按 allSetupSteps() 的顺序建。遍历那张表而不是手写五遍：
    // 将来加一步只要动枚举，这里不会漏（SetupSteps.cpp 的 allSetupSteps 注释里是同一条理由）
    for (SetupStep step : allSetupSteps()) {
        Chip chip;
        chip.pRoot = new QWidget(this);
        chip.pRoot->setCursor(Qt::PointingHandCursor);   // 20260914 ZJH 明示可点：chip 没有按钮外形，光标是唯一的暗示
        auto* pChipLayout = new QVBoxLayout(chip.pRoot);
        pChipLayout->setContentsMargins(hvMargins(chipPadH(), chipPadV()));   // 20261028 ZJH P3-i：取刻度令牌（原常量 kChipPadH / kChipPadV）
        pChipLayout->setSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(2)

        chip.pTitle = new QLabel(chip.pRoot);
        chip.pHint = new QLabel(chip.pRoot);
        // 20260914 ZJH 提示语会比 chip 宽（"还有 3 条检查项没设上下限"），必须换行而不是被裁掉——
        // 那句话正是这条导航存在的理由，裁掉一半等于没写
        chip.pHint->setWordWrap(true);
        // 20260914 ZJH 两块文字都锁 PlainText：提示语里带用户起的方案名/节点名，AutoText 的启发式
        // 判断有机会把 "<3" 这样的片段当成标签开头吃掉（同 PropertyPanel 提示条的既有处理）
        chip.pTitle->setTextFormat(Qt::PlainText);
        chip.pHint->setTextFormat(Qt::PlainText);
        pChipLayout->addWidget(chip.pTitle);
        pChipLayout->addWidget(chip.pHint);

        // 20260914 ZJH 点击：chip 是个裸 QWidget 没有 clicked 信号，装事件过滤器比给每个 chip 派生
        // 一个子类省事得多，而且五个 chip 的行为完全一样，派生五次没有任何收益
        chip.pRoot->installEventFilter(this);
        chip.pRoot->setProperty("qzStep", static_cast<int>(step));   // 过滤器里靠它认出是哪一步

        pLayout->addWidget(chip.pRoot);
        m_vecChips.push_back(chip);
    }
    pLayout->addStretch(1);   // 20260914 ZJH 五个 chip 贴顶，余下空白在底部——不要让它们竖直方向均分拉开

    // 20260914 ZJH chip 的底色/文字色是**手算**的（按 StepState 从令牌取三档色），切主题时令牌的值
    // 本身会变，而已经写进样式表的那串十六进制不会。必须订阅 Theme::changed 主动重上色——这正是 M0
    // 刚在 PropertyPanel 上修过的那一类缺口，新写的自绘件不许再犯
    connect(&Theme::instance(), &Theme::changed, this, [this] { applyTheme(); });
    rebuild();
}

bool SetupNavigator::eventFilter(QObject* pWatched, QEvent* pEvent) {
    // 20260914 ZJH 只认左键释放，不认按下：按下就切会让"按下去发现点错了、拖开再松手"这个所有人
    // 都有的撤销习惯失效（同 QPushButton 的既有语义）
    if (pEvent->type() == QEvent::MouseButtonRelease) {
        auto* pMouse = static_cast<QMouseEvent*>(pEvent);
        if (pMouse->button() == Qt::LeftButton) {
            auto* pWidget = qobject_cast<QWidget*>(pWatched);
            // 20260914 ZJH 释放点必须仍在这个 chip 内：拖出去再松手 = 用户反悔了
            if (pWidget && pWidget->rect().contains(pMouse->position().toPoint())) {
                const QVariant varStep = pWidget->property("qzStep");
                if (varStep.isValid()) {
                    const auto step = static_cast<SetupStep>(varStep.toInt());
                    // 20260914 ZJH 选中态先落，再发信号：槽里若回头问 currentStep()，读到的得是新值
                    m_current = step;
                    rebuild();
                    emit stepChanged(step);   // 用户真的点了才发（程序化的 selectStep 不走这条路）
                    return true;
                }
            }
        }
    }
    return QWidget::eventFilter(pWatched, pEvent);
}

void SetupNavigator::setFacts(const SetupFacts& facts) {
    m_facts = facts;
    rebuild();
}

void SetupNavigator::selectStep(SetupStep step) {
    if (m_current == step) return;   // 20260914 ZJH 没变就不重刷，免得吃掉焦点
    m_current = step;
    rebuild();
    // 20260914 ZJH 刻意**不** emit stepChanged：见头文件，程序化选中回发会让接线方分不开
    // "界面在同步自己"与"用户点了"，只能加标志位去猜（RailBar::selectStation 的既有约定）
}

void SetupNavigator::setCompact(bool bCompact) {
    if (bCompact == m_bCompact) return;   // 20261011 ZJH 没变
    m_bCompact = bCompact;
    // 20261011 ZJH 竖排 ⇄ 横排：同一个盒式布局换方向（不重建 chip：事件过滤器与属性都在 chip 上）
    if (auto* pBox = qobject_cast<QBoxLayout*>(layout())) {
        pBox->setDirection(bCompact ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom);
        pBox->setContentsMargins(uniformMargins(bCompact ? uiTokens().nSpace1 : chipPadV()));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(bCompact ? 2 : kChipPadV, bCompact ? 2 : kChipPadV, bCompact ? 2 : kChipPadV, bCompact ? 2 : kChipPadV)
        pBox->setSpacing(bCompact ? uiTokens().nSpace1 : chipPadV());   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(bCompact ? 3 : kChipPadV)
    }
    for (Chip& chip : m_vecChips) {
        chip.pHint->setVisible(!bCompact);   // 20261011 ZJH 紧凑：提示进悬停提示（rebuild 里写）
        if (auto* pChipLayout = chip.pRoot->layout()) pChipLayout->setContentsMargins(hvMargins(bCompact ? uiTokens().nSpace2 : chipPadH(), bCompact ? uiTokens().nSpace1 : chipPadV()));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(bCompact ? 6 : kChipPadH, bCompact ? 2 : kChipPadV, bCompact ? 6 : kChipPadH, bCompact ? 2 : kChipPadV)
    }
    if (bCompact) {
        setMinimumWidth(0);   // 20261011 ZJH 横排不要竖排那条固定宽
        setFixedHeight(44);   // 20261011 ZJH 与编辑器顶栏同高（网格第 0 行锁在 44 px）
    } else {
        setMinimumHeight(0);
        setMaximumHeight(QWIDGETSIZE_MAX);
        setMinimumWidth(kNavWidth);
    }
    rebuild();
}

void SetupNavigator::rebuild() {
    for (int i = 0; i < m_vecChips.size() && i < kSetupStepCount; ++i) {
        const auto step = static_cast<SetupStep>(i);
        m_vecChips[i].pRoot->setToolTip(m_bCompact ? stepHintOf(step, m_facts) : QString());   // 20261011 ZJH Q2b-T6：紧凑时提示进悬停提示
        // 20260914 ZJH 状态与文字每次都**现算**，本类一个字都不缓存——缓存一份就会与 SetupSteps 的
        // 判据脱钩，那正是"手算颜色不订阅主题"那一类缺陷的同款成因
        m_vecChips[i].pTitle->setText(stepTitleOf(step));
        m_vecChips[i].pHint->setText(stepHintOf(step, m_facts));
    }
    applyTheme();
}

void SetupNavigator::applyTheme() {
    const ThemeTokens& t = Theme::instance().tokens();
    for (int i = 0; i < m_vecChips.size() && i < kSetupStepCount; ++i) {
        const auto step = static_cast<SetupStep>(i);
        const StepState state = stepStateOf(step, m_facts);
        const bool bCurrent = (step == m_current);

        // 20260914 ZJH 三档配色，语义各自对应一件事：
        //   Done    → colorOk（这一步齐了）
        //   Todo    → colorText（轮到你了，正常可读）
        //   Blocked → colorTextDim（还轮不到，灰着但**看得见**）
        // Blocked 用灰字而不是 setEnabled(false)：禁用控件在很多样式下连文字都糊掉，而那句
        // "先在第 ② 步把图配出来"恰恰是用户此刻最需要读到的一句话。chip 照样可点——点进去让他
        // 看见那一页长什么样没有坏处，真正的拦截在各页自己的入口上
        QColor colorTitle = t.colorText;
        switch (state) {
        case StepState::Done:    colorTitle = t.colorOkText; break;
        case StepState::Todo:    colorTitle = t.colorText; break;
        case StepState::Blocked: colorTitle = t.colorTextDim; break;
        }

        // 20260914 ZJH 选中的那一步用主色底 + colorOnAccent 文字。colorOnAccent 存在的理由正是这个：
        // colorText 是为中性背景设计的，压在饱和彩色块上对比度不够（ThemeTokens.h 那条注释的原话）
        const QColor colorBg = bCurrent ? t.colorPrimary : t.colorPanel;
        const QColor colorText = bCurrent ? t.colorOnAccent : colorTitle;
        const QColor colorHint = bCurrent ? t.colorOnAccent : t.colorTextDim;

        m_vecChips[i].pRoot->setStyleSheet(
            QStringLiteral("background: %1; border: 1px solid %2; border-radius: %3px;")
                .arg(colorBg.name(), t.colorBorder.name(), QString::number(t.nRadiusPx)));
        m_vecChips[i].pTitle->setStyleSheet(
            QStringLiteral("background: transparent; color: %1; font-size: %2pt;")
                .arg(colorText.name(), QString::number(t.nFontPt + 1)));
        m_vecChips[i].pHint->setStyleSheet(
            QStringLiteral("background: transparent; color: %1; font-size: %2pt;")
                .arg(colorHint.name(), QString::number(t.nFontPt - 1)));
    }
}

}
