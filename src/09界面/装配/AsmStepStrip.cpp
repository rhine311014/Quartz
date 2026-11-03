// 20261103 ZJH P5 对位工位调机的六步步骤条（见头文件）
#include "AsmStepStrip.h"

#include "ElidedChip.h"   // 「下一步」那句：会让路、悬停看全文
#include "IconNames.h"    // 勾、注意
#include "Icons.h"        // themedIcon / iconImage
#include "Theme.h"        // 箭头图标的令牌色
#include "UiMetrics.h"    // 间隔刻度令牌

#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>

namespace quartz::ui {

// 20261103 ZJH 建六颗步骤签（签之间一个「›」）与右边那句
AsmStepStrip::AsmStepStrip(QWidget* pParent) : QWidget(pParent) {
    setObjectName(QStringLiteral("asmStepStrip"));   // 20261103 ZJH 用例 / 截图按名字找
    auto* pLay = new QHBoxLayout(this);              // 20261103 ZJH 一行横排
    pLay->setContentsMargins(0, 0, 0, 0);            // 20261103 ZJH 不留边（宿主给外边距）
    pLay->setSpacing(uiTokens().nSpace1);            // 20261103 ZJH 签之间窄一点
    for (int k = 0; k < kAsmStepCount; ++k) {        // 20261103 ZJH 逐步建签
        if (k > 0) {                                 // 20261103 ZJH 第二颗起前面一个「›」
            auto* pArrow = new QLabel(this);         // 20261103 ZJH 「›」用图标画（P3-b：界面字里不放字形图标）
            pArrow->setFixedSize(12, 12);            // 20261103 ZJH 一个小箭头
            // 20261103 ZJH 次要色画、切主题重画
            auto fnPaint = [pArrow] {
                pArrow->setPixmap(QPixmap::fromImage(iconImage(QStringLiteral("chevron-right"), iconToneColor(Theme::instance().tokens(), IconTone::Faint), 12,
                                                               pArrow->devicePixelRatioF())));
            };
            fnPaint();                                                              // 20261103 ZJH 第一次画
            connect(&Theme::instance(), &Theme::changed, pArrow, fnPaint);         // 20261103 ZJH 切主题重画
            pLay->addWidget(pArrow, 0, Qt::AlignVCenter);   // 20261103 ZJH 摆进去
        }
        const AsmStep eStep = static_cast<AsmStep>(k);                // 20261103 ZJH 这一颗是哪一步
        auto* p = new QPushButton(asmStepTitle(eStep), this);         // 20261103 ZJH 字带圈号
        p->setCheckable(true);                                        // 20261103 ZJH 当前这一步按下
        p->setObjectName(QStringLiteral("asmStep_%1").arg(k));        // 20261103 ZJH 用例按名字找
        // 20261103 ZJH 用户点了：发出去（宿主换页后再 setCurrent 回来；这里先复原按下态，免得两颗同时按着）
        connect(p, &QPushButton::clicked, this, [this, eStep] {
            sync();                    // 20261103 ZJH 按下态按 m_eCurrent 复原
            emit stepClicked(eStep);   // 20261103 ZJH 交给宿主
        });
        m_vecChip << p;               // 20261103 ZJH 记下
        pLay->addWidget(p);           // 20261103 ZJH 摆进去
    }
    pLay->addSpacing(uiTokens().nSpace3);   // 20261103 ZJH 签与那句话之间空一段
    m_pNext = new ElidedChip(this);         // 20261103 ZJH 「下一步：…」
    m_pNext->setObjectName(QStringLiteral("asmStepNext"));   // 20261103 ZJH 用例按名字找
    pLay->addWidget(m_pNext, 1);            // 20261103 ZJH 吃满余下的宽（放不下中间省略）
    // 20261104 ZJH P5-3：挂进编辑器顶栏那一行后，1600 宽时这一行本来就紧（右端按钮先占）——这句话按全文要宽、放不下省略（悬停全文）；
    // 不设下限：设了会把顶栏那一行的最小宽度抬高，挤窄左栏的工位列表与主干卡
    sync();                                 // 20261103 ZJH 起始画一遍（没有工位：全灰）
}

// 20261103 ZJH 换事实：整条重画
void AsmStepStrip::setFacts(const AsmStepFacts& facts) {
    m_facts = facts;   // 20261103 ZJH 记下
    sync();            // 20261103 ZJH 重画
}

// 20261103 ZJH 程序化选中一步（不回发）
void AsmStepStrip::setCurrent(AsmStep eStep) {
    if (static_cast<int>(eStep) < 0 || static_cast<int>(eStep) >= kAsmStepCount) return;   // 20261103 ZJH 越界不理
    m_eCurrent = eStep;   // 20261103 ZJH 记下
    sync();               // 20261103 ZJH 重画按下态
}

// 20261103 ZJH 六颗签：字、按下、图标（做完勾、不对注意）、悬停；右边那句
void AsmStepStrip::sync() {
    for (int k = 0; k < m_vecChip.size(); ++k) {           // 20261103 ZJH 逐颗
        QPushButton* p = m_vecChip.at(k);                  // 20261103 ZJH 第 k 颗
        const AsmStep eStep = static_cast<AsmStep>(k);     // 20261103 ZJH 它是哪一步
        const AsmStepState eState = asmStepState(eStep, m_facts);   // 20261103 ZJH 此刻的状态
        const QSignalBlocker blk(p);                       // 20261103 ZJH 程序化改按下态不发信号
        p->setChecked(eStep == m_eCurrent);                // 20261103 ZJH 当前这一步按下
        // 20261103 ZJH 图标：做完绿勾、不对黄注意、没做不放（按下时取白，themedIcon 的第二个语气）
        const int nWant = static_cast<int>(eState);        // 20261103 ZJH 要的样子（图标没变不重设）
        if (p->property("asmState").toInt() != nWant || p->icon().isNull() != (eState == AsmStepState::Todo)) {
            if (eState == AsmStepState::Done) p->setIcon(themedIcon(QString::fromLatin1(icons::kCheck), IconTone::Ok));            // 20261103 ZJH 勾
            else if (eState == AsmStepState::Warn) p->setIcon(themedIcon(QString::fromLatin1(icons::kWarnCircle), IconTone::Warn));  // 20261103 ZJH 注意
            else p->setIcon(QIcon());                                                                                              // 20261103 ZJH 没做：不放
            p->setProperty("asmState", nWant);             // 20261103 ZJH 记下画的是哪种（用例读、下次比对）
        }
        p->setToolTip(asmStepHint(eStep, m_facts));        // 20261103 ZJH 悬停说这一步有什么 / 还差什么
    }
    // 20261103 ZJH 右边那句：全做完说就绪，否则点名第一个没做完的一步与它缺什么
    const AsmStep eNext = asmNextStep(m_facts);   // 20261103 ZJH 第一个没做完的
    const bool bReady = asmStepState(AsmStep::Run, m_facts) == AsmStepState::Done;   // 20261103 ZJH 都做完了
    const QString strText = bReady ? asmStepHint(AsmStep::Run, m_facts)
                                   : tr("下一步：%1 — %2").arg(asmStepTitle(eNext), asmStepHint(eNext, m_facts));   // 20261103 ZJH 下一步是谁、缺什么
    m_pNext->setChipText(strText);   // 20261103 ZJH 写字（放不下中间省略）
    m_pNext->setToolTip(strText);    // 20261103 ZJH 悬停看全文
    m_pNext->setChipIcon(QString::fromLatin1(bReady ? icons::kOk : icons::kInfo), bReady ? IconTone::Ok : IconTone::Dim);   // 20261103 ZJH 就绪绿、否则普通
}

// 20261103 ZJH 用例口子：点一颗签
bool AsmStepStrip::pressStep(AsmStep eStep) {
    QPushButton* p = chip(eStep);   // 20261103 ZJH 那一颗
    if (!p || !p->isEnabled()) return false;   // 20261103 ZJH 越界或灰着
    p->click();                     // 20261103 ZJH 与用户点同一条路
    return true;                    // 20261103 ZJH 点到了
}

// 20261103 ZJH 用例口子：那颗签画成什么状态
AsmStepState AsmStepStrip::chipState(AsmStep eStep) const {
    const QPushButton* p = chip(eStep);   // 20261103 ZJH 那一颗
    return p ? static_cast<AsmStepState>(p->property("asmState").toInt()) : AsmStepState::Todo;   // 20261103 ZJH 没有按没做
}

// 20261103 ZJH 用例口子：那颗签的悬停
QString AsmStepStrip::chipTip(AsmStep eStep) const {
    const QPushButton* p = chip(eStep);   // 20261103 ZJH 那一颗
    return p ? p->toolTip() : QString();  // 20261103 ZJH 没有交回空
}

QString AsmStepStrip::nextText() const { return m_pNext->chipText(); }   // 20261103 ZJH 右边那句全文

// 20261103 ZJH 那颗签本身
QPushButton* AsmStepStrip::chip(AsmStep eStep) const {
    const int k = static_cast<int>(eStep);                     // 20261103 ZJH 下标
    return (k >= 0 && k < m_vecChip.size()) ? m_vecChip.at(k) : nullptr;   // 20261103 ZJH 越界交回空
}

}  // namespace quartz::ui
