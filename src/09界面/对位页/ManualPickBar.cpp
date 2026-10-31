// 20261007 ZJH BetterVision 对位复刻 P2-5b：就地手动选点的顶部提示条（说明见 ManualPickBar.h）
#include "ManualPickBar.h"
#include "UiMetrics.h"   // 20261028 ZJH P3-i（审核 V10）：边距 / 间隔取刻度令牌

#include "AlignManualPick.h"   // alignManualPickTitle / alignManualPickRemainText
#include "ButtonTone.h"        // setButtonTone：「确认」主色
#include "ElidedChip.h"        // 会让路的文字
#include "Theme.h"             // 主题令牌

#include <QHBoxLayout>   // 一行
#include <QPushButton>   // 两个按钮

namespace quartz::ui {

// 20261031 ZJH 构造：一行排开标题、说明、提醒、倒计时、排队数和两个按钮，缺省藏起
ManualPickBar::ManualPickBar(QWidget* pParent) : QFrame(pParent) {
    setObjectName(QStringLiteral("manualPickBar"));   // 20261007 ZJH 样式表与用例按名找
    setFrameShape(QFrame::StyledPanel);               // 20261007 ZJH 有边框的一条
    auto* pLay = new QHBoxLayout(this);               // 20261007 ZJH 一行
    pLay->setContentsMargins(hvMargins(uiTokens().nSpace2, uiTokens().nSpace1));             // 20261007 ZJH 留边（20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(8, 4, 8, 4)）
    pLay->setSpacing(uiTokens().nSpace3);                             // 20261007 ZJH 间距（20261028 ZJH P3-i：取刻度令牌，原 setSpacing(10)）
    m_pTitle = new ElidedChip(this);                  // 20261007 ZJH 标题
    QFont fontTitle = m_pTitle->font();               // 20261007 ZJH 标题加粗
    fontTitle.setBold(true);  // 20261031 ZJH 标题字加粗
    m_pTitle->setFont(fontTitle);                     // 20261031 ZJH 设回标题
    m_pHint = new ElidedChip(this);                   // 20261007 ZJH 说明
    m_pNote = new ElidedChip(this);                   // 20261007 ZJH 附加提醒
    m_pRemain = new ElidedChip(this);                 // 20261007 ZJH 倒计时
    m_pQueued = new ElidedChip(this);                 // 20261007 ZJH 排队数
    m_pBtnOk = new QPushButton(tr("确认"), this);       // 20261007 ZJH 确认
    m_pBtnAbandon = new QPushButton(tr("放弃"), this);  // 20261007 ZJH 放弃
    m_pBtnOk->setObjectName(QStringLiteral("manualPickOk"));            // 20261007 ZJH 用例按名找
    m_pBtnAbandon->setObjectName(QStringLiteral("manualPickAbandon"));  // 20261007 ZJH 用例按名找
    setButtonTone(m_pBtnOk, ButtonTone::Primary);     // 20261007 ZJH 要做的那件事：主色
    m_pBtnOk->setToolTip(tr("用这个点作为该位置的 Mark（按成功回复 PLC，BV 手动选点同样按成功回报）"));   // 20261007 ZJH 悬停说明
    m_pBtnAbandon->setToolTip(tr("不选了：这条指令整体按定位失败回复 PLC（BV 对话框点取消同样整体失败）"));   // 20261007 ZJH 悬停说明
    pLay->addWidget(m_pTitle, 2);                     // 20261007 ZJH 标题占宽
    pLay->addWidget(m_pHint, 3);                      // 20261007 ZJH 说明占宽
    pLay->addWidget(m_pNote, 2);                      // 20261007 ZJH 提醒
    pLay->addWidget(m_pRemain);                       // 20261007 ZJH 倒计时
    pLay->addWidget(m_pQueued);                       // 20261007 ZJH 排队数
    pLay->addWidget(m_pBtnOk);                        // 20261007 ZJH 确认
    pLay->addWidget(m_pBtnAbandon);                   // 20261007 ZJH 放弃
    connect(m_pBtnOk, &QPushButton::clicked, this, &ManualPickBar::confirmClicked);        // 20261007 ZJH 转发
    connect(m_pBtnAbandon, &QPushButton::clicked, this, &ManualPickBar::abandonClicked);   // 20261007 ZJH 转发
    connect(&Theme::instance(), &Theme::changed, this, [this] { applyTheme(); });           // 20261007 ZJH 换主题重设颜色
    applyTheme();                                     // 20261007 ZJH 先上一次色
    m_pBtnOk->setEnabled(false);                      // 20261007 ZJH 没点不能确认
    hide();                                           // 20261007 ZJH 没有请求时不占地方
}

// 20261031 ZJH 按当前主题设琥珀底条与条上文字色
void ManualPickBar::applyTheme() {
    const ThemeTokens& t = Theme::instance().tokens();   // 20261007 ZJH 当前令牌
    // 20261007 ZJH 琥珀底条：这是要人立刻处理的事（产线在等），与普通提示区分开
    setStyleSheet(QStringLiteral("QFrame#manualPickBar { background: %1; border: 1px solid %2; border-radius: %3px; }")   // 20261028 ZJH P3-i：%3 圆角取令牌
                      .arg(t.colorWarnFill.name(), t.colorBorder.name()).arg(t.nRadiusSm));   // 20261028 ZJH P3-i（审核 V10）：圆角取刻度令牌「小」档（原 3px）
    const QString strText = QStringLiteral("color: %1; background: transparent;").arg(t.colorOnWarn.name());   // 20261007 ZJH 琥珀底上的字色
    for (ElidedChip* p : {m_pTitle, m_pHint, m_pNote, m_pRemain, m_pQueued}) p->setStyleSheet(strText);       // 20261007 ZJH 逐个上色
}

// 20261031 ZJH 摆上一次新的选点请求：标题、在哪点、排队数，确认先灰着
void ManualPickBar::showPrompt(const AlignManualPickPrompt& prompt, const QString& strWhere, int nQueued) {
    m_pTitle->setChipText(alignManualPickTitle(prompt));   // 20261007 ZJH 标题
    m_strWhere = strWhere;                                 // 20261007 ZJH 在哪一格点
    m_pHint->setChipText(strWhere);                        // 20261007 ZJH 说明
    m_pNote->setChipText(QString());                       // 20261007 ZJH 清提醒
    setQueued(nQueued);                                    // 20261007 ZJH 排队数
    m_pBtnOk->setEnabled(false);                           // 20261007 ZJH 新请求：还没点
    show();                                                // 20261007 ZJH 露面
}

// 20261031 ZJH 显示后面还排着几个，没有排队就藏起
void ManualPickBar::setQueued(int nQueued) {
    m_pQueued->setChipText(nQueued > 0 ? tr("还有 %1 个排队").arg(nQueued) : QString());   // 20261007 ZJH 排队数
    m_pQueued->setVisible(nQueued > 0);                                                    // 20261007 ZJH 没排队不占地方
}

// 20261031 ZJH 倒计时只显示，到期出队由运行画面负责
void ManualPickBar::setRemaining(int nRemainMs) {
    m_pRemain->setChipText(alignManualPickRemainText(nRemainMs));   // 20261007 ZJH 「剩 N s」
}

// 20261031 ZJH 记点过没有：点过显示坐标，确认按钮按能否确认亮灭
void ManualPickBar::setPicked(bool bPicked, const QPointF& pt, bool bCanConfirm) {
    m_pBtnOk->setEnabled(bPicked && bCanConfirm);   // 20261007 ZJH 点过才能确认；20261007 ZJH 评审 M1：画面不是失败那一帧时不能确认
    // 20261007 ZJH 点过：说明换成坐标（原图像素），提醒可再点改；没点：回到「在哪一格点」
    m_pHint->setChipText(bPicked ? tr("已点：列 %1 · 行 %2（可再点改，点「确认」交出）").arg(pt.x(), 0, 'f', 1).arg(pt.y(), 0, 'f', 1) : m_strWhere);
}

// 20261031 ZJH 附加提醒：空串就藏起
void ManualPickBar::setNote(const QString& strNote) {
    m_pNote->setChipText(strNote);        // 20261007 ZJH 提醒
    m_pNote->setVisible(!strNote.isEmpty());   // 20261007 ZJH 没有不占地方
}

QString ManualPickBar::titleText() const { return m_pTitle->chipText(); }     // 20261007 ZJH 标题全文
QString ManualPickBar::remainText() const { return m_pRemain->chipText(); }   // 20261007 ZJH 倒计时全文
QString ManualPickBar::hintText() const { return m_pHint->chipText(); }       // 20261007 ZJH 说明全文
QString ManualPickBar::noteText() const { return m_pNote->chipText(); }       // 20261007 ZJH P2-5b 评审 M1：附加提醒全文
bool ManualPickBar::confirmEnabled() const { return m_pBtnOk->isEnabled(); }  // 20261007 ZJH 确认亮没亮

}  // namespace quartz::ui
