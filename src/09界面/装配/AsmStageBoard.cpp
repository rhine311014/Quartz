// 20261010 ZJH Q1-13 阶段板（见头文件）
#include "AsmStageBoard.h"
#include "UiMetrics.h"   // 20261028 ZJH P3-i（审核 V10）：边距 / 间隔取刻度令牌
#include "AsmPositionTable.h"   // 20261010 ZJH Q1-14：拍照位置表
#include "AsmCreate.h"          // 20261013 ZJH Q9c-T6 asmTemplateText：主干说明里的模板名
#include "AsmMachinePanel.h"    // 20261012 ZJH Q8 机台页
#include "AsmTracePanel.h"   // 喂追踪
#include "AsmTrunk.h"        // trunk::kAction：头节点
#include "ButtonTone.h"      // 「全流程」用主色实心
#include "ElidedChip.h"      // 会让路的 chip
#include "Theme.h"           // 主题令牌：边框、语气色
#include "IconNames.h"       // 20261028 ZJH P3-b：锁、门段箭头、挂卡槽加号的图标名
#include "Icons.h"           // 20261028 ZJH P3-b：themedIcon / iconImage
#include "ThemedWidgets.h"   // 20261028 ZJH P3-h：主干说明收进 ⓘ（InfoTip）
#include "ToolCatalog.h"     // 20261011 ZJH Q2a-T11 挂卡槽的工具目录

#include <QCheckBox>         // 20261011 ZJH Q2a-T11 挂法勾选
#include <QComboBox>         // 品种下拉
#include <QCoreApplication>  // translate（卡片类没有 Q_OBJECT）
#include <QFrame>            // 卡片、阶段列
#include <QHBoxLayout>       // 横排
#include <QKeyEvent>         // 卡片键盘操作
#include <QLabel>            // 文字
#include <QMouseEvent>       // 卡片点击
#include <QPushButton>       // 动作按钮
#include <QScrollArea>       // 四列的滚动区
#include <QStackedWidget>    // 20261012 ZJH Q8 工步页 | 机台页
#include <QToolButton>       // 20261012 ZJH Q8 切页按钮
#include <QTimer>            // 轮询与提示自清
#include <QVBoxLayout>       // 竖排
#include <functional>        // 卡片的点击回调

namespace quartz::ui {

namespace {

constexpr int kPollMs = 200;          // 20261010 ZJH 上屏时取状态的周期（毫秒）：动作是毫秒到秒级，200 ms 看得出逐段亮起又不费
constexpr int kHintMs = 5000;         // 20261010 ZJH 提示行自清（毫秒）
constexpr int kArmMs = 3000;          // 20261011 ZJH Q2a-T11 「摘」待确认多久作废（毫秒；与位置表删行同口径）
constexpr int kColumnMinW = 230;      // 20261010 ZJH 一列的最小宽（窄了滚动区出横滚动条）

// 20261010 ZJH 语气 → 主题文字色（与流程清单同口径）
QColor toneColor(ResultTone eTone) {
    const ThemeTokens& t = Theme::instance().tokens();   // 20261010 ZJH 当前主题
    switch (eTone) {
    case ResultTone::Ok: return t.colorOkText;       // 20261010 ZJH 绿
    case ResultTone::Ng: return t.colorNgText;       // 20261010 ZJH 红
    case ResultTone::Warn: return t.colorWarnText;   // 20261010 ZJH 琥珀
    case ResultTone::Dim: return t.colorTextDim;     // 20261010 ZJH 次要灰
    }
    return t.colorText;   // 20261010 ZJH 越界值：正文色
}

// 20261010 ZJH 「color: #rrggbb;」一段样式（标签着色用；样式表比调色板稳：主题样式表不会把它盖掉）
QString colorCss(const QColor& c) { return QStringLiteral("color:%1;").arg(c.name()); }   // i18n: skip（样式）

// 20261028 ZJH P3-b 视觉体系：一枚只做标示的图标标签（卡片的锁、门段标题前的箭头；原来是 🔒 ▸ 字：字形随字体走样、150% 屏发糊、切主题不变色）
// 参数: szIcon - IconNames.h 里的图标名；tone - 语气色；pParent - 父控件。返回: 新标签（按当前主题与所在屏缩放比画，切主题时自己重画）
QLabel* boardIconLabel(const char* szIcon, IconTone tone, QWidget* pParent) {
    constexpr int kSide = 14;                          // 20261028 ZJH 边长（逻辑像素；卡片顶行一行字高）
    auto* pLabel = new QLabel(pParent);                // 20261028 ZJH 只放位图
    pLabel->setFixedSize(kSide, kSide);                // 20261028 ZJH 固定方块：不随字体撑大
    const QString strIcon = QString::fromLatin1(szIcon);   // 20261028 ZJH 图标名
    // 20261028 ZJH 按当前令牌的语气色、标签所在屏的缩放比画
    auto fnPaint = [pLabel, strIcon, tone] {
        pLabel->setPixmap(QPixmap::fromImage(iconImage(strIcon, iconToneColor(Theme::instance().tokens(), tone), kSide, pLabel->devicePixelRatioF())));   // 20261028 ZJH 渲染成位图摆进标签
    };
    fnPaint();                                                               // 20261028 ZJH 第一次画
    QObject::connect(&Theme::instance(), &Theme::changed, pLabel, fnPaint);  // 20261028 ZJH 切主题重画（标签销毁自动断开）
    return pLabel;                                                           // 20261028 ZJH 交给调用方摆进布局
}

}  // namespace

// ============================ 卡片 ============================
// 20261010 ZJH 一张工步卡片：顶行「🔒 名字 …… 状态 耗时」，下面逐行细节，再下面原因（NG / 失败时）。点它 = 选中节点
class AsmCardFrame : public QFrame {
public:
    AsmCardFrame(const QString& strNode, std::function<void(const QString&)> fnClick, QWidget* pParent)
        : QFrame(pParent), m_strNode(strNode), m_fnClick(std::move(fnClick)) {
        setObjectName(QStringLiteral("asmCard"));   // 20261010 ZJH 样式表按名字选中本卡片（本类没有 Q_OBJECT，类名选择器认不出）
        setCursor(Qt::PointingHandCursor);          // 20261010 ZJH 看得出能点
        setFocusPolicy(Qt::StrongFocus);            // 20261010 ZJH 能用 Tab 走到、回车 / 空格点
        auto* pLayout = new QVBoxLayout(this);      // 20261010 ZJH 竖排
        pLayout->setContentsMargins(uniformMargins(uiTokens().nSpace2));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(8, 6, 8, 6)
        pLayout->setSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(2)
        auto* pTop = new QHBoxLayout();             // 20261010 ZJH 顶行
        pTop->setSpacing(uiTokens().nSpace2);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(6)
        QLabel* pLock = boardIconLabel(icons::kLock, IconTone::Dim, this);   // 20261028 ZJH P3-b：锁图标（原 🔒 字），次要色
        pLock->setToolTip(QCoreApplication::translate("AsmStageBoard", "主干工步：锁定（结构由拍照位置表生成，只能改参数）"));
        pTop->addWidget(pLock);
        m_pName = new QLabel(strNode, this);        // 20261010 ZJH 节点名
        QFont f = m_pName->font();
        f.setBold(true);
        m_pName->setFont(f);
        pTop->addWidget(m_pName);
        pTop->addStretch(1);
        m_pStatus = new QLabel(this);               // 20261010 ZJH 状态词
        pTop->addWidget(m_pStatus);
        m_pTime = new QLabel(this);                 // 20261010 ZJH 耗时
        pTop->addWidget(m_pTime);
        pLayout->addLayout(pTop);
        m_pLines = new QLabel(this);                // 20261010 ZJH 逐行细节
        m_pLines->setWordWrap(true);                // 20261010 ZJH 窄了折行（在滚动区里，不撑窗口）
        m_pLines->setTextInteractionFlags(Qt::NoTextInteraction);
        pLayout->addWidget(m_pLines);
        m_pWhy = new QLabel(this);                  // 20261010 ZJH 原因
        m_pWhy->setWordWrap(true);
        pLayout->addWidget(m_pWhy);
        restyle();                                  // 20261010 ZJH 按主题上色
        setContent(AsmCardState{QStringLiteral("—"), ResultTone::Dim, QString(), QString()}, {});   // i18n: skip（占位符）
    }

    // 20261010 ZJH 换内容
    void setContent(const AsmCardState& s, const QStringList& lstLines) {
        m_state = s;                                // 20261010 ZJH 记下（用例读）
        m_lstLines = lstLines;
        m_pStatus->setText(s.strStatus);
        m_pStatus->setStyleSheet(colorCss(toneColor(s.eTone)));
        m_pTime->setText(s.strTime);
        m_pLines->setText(lstLines.join(QLatin1Char('\n')));
        m_pLines->setVisible(!lstLines.isEmpty());  // 20261010 ZJH 没有细节就不占地方
        m_pWhy->setText(s.strWhy);
        m_pWhy->setVisible(!s.strWhy.isEmpty());
        m_pWhy->setStyleSheet(colorCss(toneColor(s.eTone)));
    }
    // 20261010 ZJH 选中高亮
    void setSelected(bool bOn) {
        if (m_bSelected == bOn) return;   // 20261010 ZJH 没变
        m_bSelected = bOn;
        restyle();
    }
    // 20261010 ZJH 按主题与选中态重设样式
    void restyle() {
        const ThemeTokens& t = Theme::instance().tokens();   // 20261010 ZJH 主题
        setStyleSheet(QStringLiteral("#asmCard{border:%1px solid %2;border-radius:%4px;background:%3;}")   // i18n: skip（样式）
                          .arg(m_bSelected ? 2 : 1)
                          .arg((m_bSelected ? t.colorAccent : t.colorBorder).name(), t.colorPanel.name())   // 20261028 ZJH %2 边框色、%3 底色
                          .arg(t.nRadiusPx));   // 20261028 ZJH P3-i（审核 V10）：圆角取刻度令牌「中」档（原 6px）
        m_pTime->setStyleSheet(colorCss(t.colorTextDim));    // 20261010 ZJH 耗时次要色
        m_pLines->setStyleSheet(colorCss(t.colorTextDim));   // 20261010 ZJH 细节次要色
        if (m_pStatus) m_pStatus->setStyleSheet(colorCss(toneColor(m_state.eTone)));
    }
    QString status() const { return m_state.strStatus; }   // 20261010 ZJH 状态词
    QStringList lines() const { return m_lstLines; }        // 20261010 ZJH 逐行细节

protected:
    void mousePressEvent(QMouseEvent* pEvent) override {
        if (pEvent->button() == Qt::LeftButton && m_fnClick) m_fnClick(m_strNode);   // 20261010 ZJH 左键 = 选中
        QFrame::mousePressEvent(pEvent);
    }
    void keyPressEvent(QKeyEvent* pEvent) override {
        // 20261010 ZJH 回车 / 空格与点一下一样
        if ((pEvent->key() == Qt::Key_Return || pEvent->key() == Qt::Key_Enter || pEvent->key() == Qt::Key_Space) && m_fnClick) {
            m_fnClick(m_strNode);
            return;
        }
        QFrame::keyPressEvent(pEvent);
    }

private:
    QString m_strNode;                                // 20261010 ZJH 节点名
    std::function<void(const QString&)> m_fnClick;    // 20261010 ZJH 点了交给阶段板
    bool m_bSelected = false;                         // 20261010 ZJH 选中
    AsmCardState m_state;                             // 20261010 ZJH 当前状态
    QStringList m_lstLines;                           // 20261010 ZJH 当前细节
    QLabel* m_pName = nullptr;                        // 20261010 ZJH 名字
    QLabel* m_pStatus = nullptr;                      // 20261010 ZJH 状态
    QLabel* m_pTime = nullptr;                        // 20261010 ZJH 耗时
    QLabel* m_pLines = nullptr;                       // 20261010 ZJH 细节
    QLabel* m_pWhy = nullptr;                         // 20261010 ZJH 原因
};

// ============================ 卡槽卡片（20261011 ZJH Q2a-T11） ============================
// 20261011 ZJH 一张卡槽卡片：顶行「卡槽名 · 工具 …… 状态」，一行「位置 · 挂法」，原因（NG / 失败时），底下「改挂法」「摘」两个按钮。
// 两个按钮的回调只把事交给阶段板（阶段板排队去改方案：改完宿主会重排卡片，这张卡片那时就没了）
class AsmSlotCard : public QFrame {
public:
    AsmSlotCard(const QString& strSlot, std::function<void(const QString&)> fnToggle, std::function<void(const QString&)> fnRemove, QWidget* pParent)
        : QFrame(pParent), m_strSlot(strSlot) {
        setObjectName(QStringLiteral("asmSlotCard"));   // 20261011 ZJH 样式表按名字选中本卡片
        auto* pLayout = new QVBoxLayout(this);          // 20261011 ZJH 竖排
        pLayout->setContentsMargins(uniformMargins(uiTokens().nSpace2));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(8, 6, 8, 6)
        pLayout->setSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(2)
        auto* pTop = new QHBoxLayout();                 // 20261011 ZJH 顶行：标题 + 状态
        pTop->setSpacing(uiTokens().nSpace2);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(6)
        m_pTitle = new QLabel(this);
        m_pTitle->setWordWrap(true);                    // 20261011 ZJH 窄了折行（在滚动区里，不撑窗口）
        QFont f = m_pTitle->font();
        f.setBold(true);
        m_pTitle->setFont(f);
        pTop->addWidget(m_pTitle, 1);
        m_pStatus = new QLabel(this);
        pTop->addWidget(m_pStatus);
        pLayout->addLayout(pTop);
        m_pLine = new QLabel(this);                     // 20261011 ZJH 位置 · 挂法
        m_pLine->setWordWrap(true);
        pLayout->addWidget(m_pLine);
        m_pWhy = new QLabel(this);                      // 20261011 ZJH 原因
        m_pWhy->setWordWrap(true);
        pLayout->addWidget(m_pWhy);
        auto* pBtns = new QHBoxLayout();                // 20261011 ZJH 按钮行
        pBtns->addStretch(1);
        m_pMode = new QPushButton(QCoreApplication::translate("AsmStageBoard", "改挂法"), this);
        m_pMode->setToolTip(QCoreApplication::translate("AsmStageBoard", "影响回复 ⇄ 只记录：影响回复挂在位置工位、判 NG 时拍照定位失败；只记录挂在记录工位、结果只进记录库与 NG 图"));
        QObject::connect(m_pMode, &QPushButton::clicked, m_pMode, [fnToggle, strSlot] { if (fnToggle) fnToggle(strSlot); });
        pBtns->addWidget(m_pMode);
        m_pRemove = new QPushButton(this);
        QObject::connect(m_pRemove, &QPushButton::clicked, m_pRemove, [fnRemove, strSlot] { if (fnRemove) fnRemove(strSlot); });
        pBtns->addWidget(m_pRemove);
        pLayout->addLayout(pBtns);
        setArmed(false);   // 20261011 ZJH 「摘」的初始字
        const ThemeTokens& t = Theme::instance().tokens();   // 20261011 ZJH 主题：虚线边框（与主干卡片区分：卡槽可增删）
        setStyleSheet(QStringLiteral("#asmSlotCard{border:1px dashed %1;border-radius:%3px;background:%2;}").arg(t.colorBorder.name(), t.colorPanel.name()).arg(t.nRadiusPx));   // i18n: skip（样式）（20261028 ZJH P3-i：圆角取令牌「中」档，原 6px）
        m_pLine->setStyleSheet(colorCss(t.colorTextDim));
    }

    // 20261011 ZJH 换内容
    void setView(const AsmSlotCardView& v) {
        m_view = v;
        m_pTitle->setText(v.strTitle);
        m_pLine->setText(v.strLine);
        m_pStatus->setText(v.state.strStatus);
        m_pStatus->setStyleSheet(colorCss(toneColor(v.state.eTone)));
        m_pWhy->setText(v.state.strWhy);
        m_pWhy->setVisible(!v.state.strWhy.isEmpty());
        m_pWhy->setStyleSheet(colorCss(toneColor(v.state.eTone)));
    }
    // 20261011 ZJH 「摘」待确认：按钮换字、换颜色；不待确认时恢复
    void setArmed(bool bOn) {
        m_bArmed = bOn;
        m_pRemove->setText(bOn ? QCoreApplication::translate("AsmStageBoard", "再点一次摘掉") : QCoreApplication::translate("AsmStageBoard", "摘"));
        m_pRemove->setToolTip(QCoreApplication::translate("AsmStageBoard", "摘掉这个卡槽（它在挂载处工位里的参数一起删掉）：点一下待确认，3 秒内再点一次才摘"));
        // 20261028 ZJH P3-e 评审：平时危险语气（红描边红字），待确认红实心白字——与配置表「删除」、模板页「删除」同一套（原琥珀字烘进行内样式，切主题不换）
        setButtonTone(m_pRemove, bOn ? ButtonTone::Stop : ButtonTone::Danger);
    }
    bool armed() const { return m_bArmed; }                       // 20261011 ZJH 正待确认
    QString status() const { return m_view.state.strStatus; }     // 20261011 ZJH 状态词
    // 20261011 ZJH 全文（用例读）
    QString text() const {
        QStringList lst{m_view.strTitle, m_view.strLine, m_view.state.strStatus};
        if (!m_view.state.strWhy.isEmpty()) lst << m_view.state.strWhy;
        return lst.join(QLatin1Char('\n'));
    }

private:
    QString m_strSlot;                    // 20261011 ZJH 卡槽名
    AsmSlotCardView m_view;               // 20261011 ZJH 当前内容
    bool m_bArmed = false;                // 20261011 ZJH 「摘」待确认
    QLabel* m_pTitle = nullptr;           // 20261011 ZJH 标题
    QLabel* m_pStatus = nullptr;          // 20261011 ZJH 状态
    QLabel* m_pLine = nullptr;            // 20261011 ZJH 位置 · 挂法
    QLabel* m_pWhy = nullptr;             // 20261011 ZJH 原因
    QPushButton* m_pMode = nullptr;       // 20261011 ZJH 改挂法
    QPushButton* m_pRemove = nullptr;     // 20261011 ZJH 摘
};

// ============================ 挂卡槽的就地编辑行（20261011 ZJH Q2a-T11） ============================
// 20261011 ZJH 「＋」展开的一行：工具（工具目录里能当检测用的：测量 / 读码识别 / 匹配）→ 位置 → 「影响回复」勾选（缺省按工具类别）→「挂上」/「取消」。
// 主界面就地，不弹窗（用户 09-30「后面都用这种模式」）
class AsmSlotEditor : public QFrame {
public:
    AsmSlotEditor(int nStage, const assembly::AssemblyDef& def, const QStringList& lstAvailable, std::function<void(int)> fnConfirm,
                  std::function<void()> fnCancel, QWidget* pParent)
        : QFrame(pParent) {
        setObjectName(QStringLiteral("asmSlotEditor"));
        auto* pLayout = new QVBoxLayout(this);
        pLayout->setContentsMargins(uniformMargins(uiTokens().nSpace2));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(6, 6, 6, 6)
        pLayout->setSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(4)
        m_pTool = new QComboBox(this);                   // 20261011 ZJH 工具
        m_pTool->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);   // 20261011 ZJH 不按内容撑宽
        m_pTool->setMinimumContentsLength(8);
        for (const ToolInfo& ti : ToolCatalog::all()) {
            // 20261011 ZJH 只列能当检测用的（20261027 ZJH A1：判据收进 asmSlotToolOffered，加了 AI 类）
            if (!asmSlotToolOffered(ti)) continue;
            if (!lstAvailable.isEmpty() && !lstAvailable.contains(ti.strType)) continue;   // 20261011 ZJH 插件没装上的不列
            m_pTool->addItem(ti.strDisplay, ti.strType);
        }
        pLayout->addWidget(m_pTool);
        m_pPos = new QComboBox(this);                    // 20261011 ZJH 位置
        m_pPos->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
        m_pPos->setMinimumContentsLength(6);
        for (const assembly::AsmPosition& p : def.vecPositions) {
            // 20261011 ZJH Q2a 评审 I5：贴后质检只在复检时跑、复检只拍对象——阶段 4 只列对象位置
            if (nStage == 4 && !assembly::asmObjectSide(p.eRole)) continue;   // 20261027 ZJH P2-g 评审次要 4：复检也拍目标+对象
            if (p.eRole == assembly::AsmRole::Calib) continue;   // 20261012 ZJH Q9b-T3 标定点只在标定走位时拍：卡槽挂上去永远跑不了
            m_pPos->addItem(QStringLiteral("%1（%2）").arg(p.strName, assembly::roleText(p.eRole)), p.strName);   // i18n: skip（数据 + 已译用途）
        }
        m_pPos->setCurrentIndex(std::max(0, m_pPos->findData(asmSlotDefaultPosition(def))));   // 20261011 ZJH 缺省：第一个对象位置
        pLayout->addWidget(m_pPos);
        m_pAffect = new QCheckBox(QCoreApplication::translate("AsmStageBoard", "影响回复（判 NG 时拍照定位失败）"), this);
        m_pAffect->setToolTip(QCoreApplication::translate("AsmStageBoard", "勾上：挂进位置工位，判 NG 时这个位置拍照定位失败、动作回「卡槽判 NG」；不勾：挂进记录工位，结果只进记录库与 NG 图"));
        pLayout->addWidget(m_pAffect);
        // 20261011 ZJH 换工具：挂法回到这个工具的缺省（读码识别类影响回复，其余只记录）
        QObject::connect(m_pTool, &QComboBox::currentIndexChanged, m_pTool, [this] {
            m_pAffect->setChecked(asmSlotDefaultMode(m_pTool->currentData().toString()) == assembly::AsmSlotMode::Affect);
        });
        m_pAffect->setChecked(asmSlotDefaultMode(m_pTool->currentData().toString()) == assembly::AsmSlotMode::Affect);
        auto* pBtns = new QHBoxLayout();
        pBtns->addStretch(1);
        m_pOk = new QPushButton(QCoreApplication::translate("AsmStageBoard", "挂上"), this);
        QObject::connect(m_pOk, &QPushButton::clicked, m_pOk, [fnConfirm, nStage] { if (fnConfirm) fnConfirm(nStage); });
        pBtns->addWidget(m_pOk);
        auto* pCancel = new QPushButton(QCoreApplication::translate("AsmStageBoard", "取消"), this);
        QObject::connect(pCancel, &QPushButton::clicked, pCancel, [fnCancel] { if (fnCancel) fnCancel(); });
        pBtns->addWidget(pCancel);
        pLayout->addLayout(pBtns);
        const ThemeTokens& t = Theme::instance().tokens();
        setStyleSheet(QStringLiteral("#asmSlotEditor{border:1px solid %1;border-radius:%2px;}").arg(t.colorAccent.name()).arg(t.nRadiusPx));   // i18n: skip（样式）（20261028 ZJH P3-i：圆角取令牌「中」档，原 6px）
    }
    QString toolType() const { return m_pTool->currentData().toString(); }       // 20261011 ZJH 选的工具
    QString toolDisplay() const { return m_pTool->currentText(); }               // 20261011 ZJH 它的显示名
    QString position() const { return m_pPos->currentData().toString(); }        // 20261011 ZJH 选的位置
    bool affect() const { return m_pAffect->isChecked(); }                       // 20261011 ZJH 影响回复
    bool setTool(const QString& strType) {                                       // 20261011 ZJH 选工具（不在目录里返回假）
        const int n = m_pTool->findData(strType);
        if (n < 0) return false;
        m_pTool->setCurrentIndex(n);
        return true;
    }
    bool setPosition(const QString& strPos) {                                    // 20261011 ZJH 选位置
        const int n = m_pPos->findData(strPos);
        if (n < 0) return false;
        m_pPos->setCurrentIndex(n);
        return true;
    }
    void setAffect(bool bOn) { m_pAffect->setChecked(bOn); }                     // 20261011 ZJH 挂法
    void pressOk() { m_pOk->click(); }                                           // 20261011 ZJH 按「挂上」（与用户点同一条路）

private:
    QComboBox* m_pTool = nullptr;     // 20261011 ZJH 工具
    QComboBox* m_pPos = nullptr;      // 20261011 ZJH 位置
    QCheckBox* m_pAffect = nullptr;   // 20261011 ZJH 影响回复
    QPushButton* m_pOk = nullptr;     // 20261011 ZJH 挂上
};

// ============================ 阶段板 ============================

AsmStageBoard::AsmStageBoard(QWidget* pParent) : QWidget(pParent) {
    auto* pLayout = new QVBoxLayout(this);   // 20261010 ZJH 动作条 / 提示 / 滚动区
    pLayout->setContentsMargins(uniformMargins(uiTokens().nSpace2));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(6, 6, 6, 6)
    pLayout->setSpacing(uiTokens().nSpace2);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(6)
    // 20261010 ZJH 动作条：手动动作（20261011 ZJH Q2a-T5 加「标定」）+ 机器人（灰）+ 品种 + 忙闲 + 最近结果
    auto* pBar = new QHBoxLayout();
    pBar->setSpacing(uiTokens().nSpace2);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(6)
    for (assembly::AsmAction eA : {assembly::AsmAction::Target, assembly::AsmAction::Object, assembly::AsmAction::Compute,
                                    assembly::AsmAction::Recheck, assembly::AsmAction::Full, assembly::AsmAction::Calibrate}) {
        auto* pBtn = new QPushButton(assembly::actionText(eA), this);                 // 20261010 ZJH 按钮字 = 动作名
        pBtn->setToolTip(tr("手动触发「%1」（与 PLC 命令字同一条路：触发中枢 → 装配工位）").arg(assembly::actionText(eA)));
        connect(pBtn, &QPushButton::clicked, this, [this, eA] { onAction(eA); });   // 20261010 ZJH 按下 → 发动作
        m_mapAction.insert(static_cast<int>(eA), pBtn);
        pBar->addWidget(pBtn);
    }
    setButtonTone(m_mapAction.value(static_cast<int>(assembly::AsmAction::Full)), ButtonTone::Primary);   // 20261010 ZJH 全流程是主动作
    m_pBtnRobot = new QPushButton(tr("机器人"), this);                    // 20261010 ZJH 机器人请求入口
    m_pBtnRobot->setEnabled(false);                                        // 20261012 ZJH Q9a-T4 有机械手链路才亮（applyStatus 按状态摆）
    // 20261012 ZJH Q9a-T4 点一下：链路状态与最近一次请求写进提示行（只读状态快照，不阻塞界面线程）
    connect(m_pBtnRobot, &QPushButton::clicked, this, [this] {
        setHint(m_view.strRobotLink.isEmpty() ? tr("没有机械手链路") : QString(m_view.strRobotLink).replace(QLatin1Char('\n'), tr("；")), false);
    });
    pBar->addWidget(m_pBtnRobot);
    pBar->addSpacing(12);
    pBar->addWidget(new QLabel(tr("品种"), this));
    m_pProduct = new QComboBox(this);                                                       // 20261010 ZJH 品种下拉
    m_pProduct->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);     // 20261010 ZJH 不按内容撑宽（品种名长了也不撑窗口）
    m_pProduct->setMinimumContentsLength(8);
    connect(m_pProduct, &QComboBox::activated, this, &AsmStageBoard::onProductActivated);   // 20261010 ZJH activated 只在用户选时发
    pBar->addWidget(m_pProduct);
    m_pState = new QLabel(this);                                           // 20261010 ZJH 忙 / 空闲 / 没装配
    m_pState->setMinimumWidth(48);
    pBar->addWidget(m_pState);
    m_pLast = new ElidedChip(this);                                        // 20261010 ZJH 最近结果（会让路）
    pBar->addWidget(m_pLast, 1);
    pLayout->addLayout(pBar);
    // 20261013 ZJH Q9c-T6 拾取行（设计 docs/superpowers/specs/2026-10-13-quartz-q9c-pick-place-design.md §7）：有拾取段才露。
    // 动作条已满（按钮有 Fusion 80 px 下限），另起一行只加高度；示教的顺序照现场：机械手停在抓料的位置 → 记抓取位 → 拾取示教 → 换料 → 拾取
    m_pPickRow = new QWidget(this);
    auto* pPickBar = new QHBoxLayout(m_pPickRow);
    pPickBar->setContentsMargins(0, 0, 0, 0);
    pPickBar->setSpacing(uiTokens().nSpace2);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(6)
    m_pBtnGrip = new QPushButton(tr("记抓取位"), m_pPickRow);                  // 20261013 ZJH 读运动输出此刻的位姿记下来
    connect(m_pBtnGrip, &QPushButton::clicked, this, &AsmStageBoard::onRecordGrip);
    pPickBar->addWidget(m_pBtnGrip);
    for (assembly::AsmAction eA : {assembly::AsmAction::PickTeach, assembly::AsmAction::Pick}) {
        auto* pBtn = new QPushButton(assembly::actionText(eA), m_pPickRow);          // 20261013 ZJH 按钮字 = 动作名
        connect(pBtn, &QPushButton::clicked, this, [this, eA] { onAction(eA); });   // 20261013 ZJH 按下 → 发动作（同动作条）
        m_mapAction.insert(static_cast<int>(eA), pBtn);                              // 20261013 ZJH 亮灭与悬停跟动作条同一套（applyStatus 统一摆）
        pPickBar->addWidget(pBtn);
    }
    m_pGripChip = new ElidedChip(m_pPickRow);                              // 20261013 ZJH 抓取位一句话（会让路，不撑宽）
    pPickBar->addWidget(m_pGripChip, 1);
    pLayout->addWidget(m_pPickRow);
    m_pPickRow->hide();                                                     // 20261013 ZJH 没有拾取段不占地方（setStation 按定义露）
    // 20261012 ZJH Q8 提示行右端放「工步 | 机台」切页（动作条已满）
    auto* pHintRow = new QHBoxLayout();
    pHintRow->setSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(4)
    m_pHint = new ElidedChip(this);                                        // 20261010 ZJH 提示行（发没发出去、换品种结果）
    pHintRow->addWidget(m_pHint, 1);
    m_pTabCards = new QToolButton(this);                                   // 20261012 ZJH Q8 「工步」
    m_pTabCards->setText(tr("工步"));
    m_pTabCards->setToolTip(tr("工步卡片：头节点与各阶段的工步、卡槽"));
    m_pTabCards->setCheckable(true);                                       // 20261012 ZJH 按下 = 当前页
    m_pTabCards->setChecked(true);                                         // 20261012 ZJH 缺省在工步页
    m_pTabMachine = new QToolButton(this);                                 // 20261012 ZJH Q8 「机台」
    m_pTabMachine->setText(tr("机台"));
    m_pTabMachine->setToolTip(tr("机台示意：相机视野、Mark、基线、旋转中心、运控平台、机械手范围、工件外形"));
    m_pTabMachine->setCheckable(true);                                     // 20261012 ZJH 按下 = 当前页
    pHintRow->addWidget(m_pTabCards);                                      // 20261012 ZJH 两个按钮挨着放在提示行右端
    pHintRow->addWidget(m_pTabMachine);
    pLayout->addLayout(pHintRow);
    connect(m_pTabCards, &QToolButton::clicked, this, [this] { showMachinePage(false); });   // 20261012 ZJH Q8 切到工步
    connect(m_pTabMachine, &QToolButton::clicked, this, [this] { showMachinePage(true); });  // 20261012 ZJH Q8 切到机台
    m_pWarn = new ElidedChip(this);                                        // 20261011 ZJH Q2a-T8 装配告警行（Q1 M2）：常驻到告警消失
    pLayout->addWidget(m_pWarn);
    m_pWarn->hide();                                                       // 20261011 ZJH 没有告警不占地方
    m_pHintTimer = new QTimer(this);
    m_pHintTimer->setSingleShot(true);
    m_pHintTimer->setInterval(kHintMs);
    connect(m_pHintTimer, &QTimer::timeout, this, [this] { m_pHint->setChipText(QString()); });   // 20261010 ZJH 到点清掉
    // 20261010 ZJH 头节点与四列放进滚动区
    // 20261012 ZJH Q8 滚动区与机台页放进同一个叠页（切页不动窗口格子）
    m_pStack = new QStackedWidget(this);           // 20261012 ZJH Q8 叠页
    m_pScroll = new QScrollArea(m_pStack);         // 20261010 ZJH 工步页：头节点与四列
    m_pScroll->setWidgetResizable(true);           // 20261010 ZJH 内容随宽
    m_pScroll->setFrameShape(QFrame::NoFrame);     // 20261010 ZJH 不要边框
    m_pStack->addWidget(m_pScroll);                // 20261012 ZJH 第 0 页：工步
    m_pMachine = new AsmMachinePanel(m_pStack);   // 20261012 ZJH Q8 机台页
    m_pStack->addWidget(m_pMachine);               // 20261012 ZJH 第 1 页：机台
    // 20261012 ZJH Q8 评审 B-I1：机台页的状态（改成没改成、导入成没成）也放进提示行——设置栏顶上那行可能被滚走
    m_pMachine->setHintFn([this](const QString& strText, bool bError) { setHint(strText, bError); });
    pLayout->addWidget(m_pStack, 1);               // 20261012 ZJH 叠页占剩下的高度
    // 20261010 ZJH Q1-14：拍照位置表（可折叠），改表经组合根的 fnApplyTable 生效
    m_pTable = new AsmPositionTable(this);
    m_pTable->setApplyFn([this](const assembly::AssemblyDef& def, QString* pErr) {
        // 20261010 ZJH 没接改表入口：说清楚
        if (!m_hooks.fnApplyTable) {
            if (pErr) *pErr = tr("没接上：组合根没给改表入口");
            return false;
        }
        return m_hooks.fnApplyTable(m_strStation, def.vecPositions, pErr);   // 20261010 ZJH 评审 I2：只交位置行
    });
    // 20261011 ZJH Q2a-T11（Q1 M10）应用被拒时问中枢忙不忙：忙就留着改动、动作结束自己生效
    m_pTable->setBusyFn([this] { return m_hooks.fnStatus && !m_strStation.isEmpty() && m_hooks.fnStatus(m_strStation).bBusy; });
    pLayout->addWidget(m_pTable);
    m_pPoll = new QTimer(this);                                            // 20261010 ZJH 上屏时取状态
    m_pPoll->setInterval(kPollMs);
    connect(m_pPoll, &QTimer::timeout, this, &AsmStageBoard::refreshNow);
    m_pSlotArm = new QTimer(this);                                         // 20261011 ZJH Q2a-T11 「摘」待确认 3 秒自清
    m_pSlotArm->setSingleShot(true);
    m_pSlotArm->setInterval(kArmMs);
    connect(m_pSlotArm, &QTimer::timeout, this, [this] {
        m_strArmedSlot.clear();   // 20261011 ZJH 作废
        refreshSlotCards();       // 20261011 ZJH 按钮字恢复
    });
    // 20261010 ZJH 换主题：卡片与列的边框、语气色跟着换（重建一次最省事，卡片内容随后按缓存的状态写回）
    connect(&Theme::instance(), &Theme::changed, this, [this] {
        rebuildColumns();
        refreshCards();
    });
    rebuildColumns();         // 20261010 ZJH 空定义也先摆出四列（没选工位时）
    applyStatus(m_view);      // 20261010 ZJH 初始：没接上 / 没装配
}

void AsmStageBoard::setHooks(AssemblyHooks hooks) {
    m_hooks = std::move(hooks);   // 20261010 ZJH 换上
    m_pMachine->setHooks(m_hooks);   // 20261012 ZJH Q8 机台页用同一份
    m_nTraceRev = ~0ULL;          // 20261010 ZJH 下一次一定重取追踪
    refreshNow();                 // 20261010 ZJH 立刻取一次
}

void AsmStageBoard::setTracePanel(AsmTracePanel* pPanel) {
    m_pTrace = pPanel;                          // 20261010 ZJH 借用
    if (m_pTrace) m_pTrace->setEntries(m_vecTrace);   // 20261010 ZJH 先喂一次手上的
}

void AsmStageBoard::setStation(const QString& strStation, const assembly::AssemblyDef& def) {
    const bool bNewStation = (strStation != m_strStation);   // 20261010 ZJH 换了工位
    m_strStation = strStation;
    m_def = def;
    // 20261010 ZJH 换工位：上一个工位的追踪、选中、状态都作废
    if (bNewStation) {
        m_vecTrace.clear();
        m_nTraceRev = ~0ULL;
        m_strSelected.clear();
        m_view = AsmStatusView();
        if (m_pTrace) m_pTrace->clear();
    }
    rebuildColumns();   // 20261010 ZJH 按（新）定义重排卡片
    // 20261013 ZJH Q9c-T6 拾取行：有拾取段才露；露藏之后当场 updateGeometry（嵌套布局的外层别拿旧的尺寸缓存）
    const bool bPick = def.hasPick();
    if (m_pPickRow->isHidden() == bPick) {
        m_pPickRow->setVisible(bPick);
        updateGeometry();
    }
    m_pTable->setDef(strStation, def);   // 20261010 ZJH Q1-14：拍照位置表跟上（同一工位正在改时它自己不覆盖用户的改动）
    m_pMachine->setStation(strStation, def);   // 20261012 ZJH Q8 机台页跟上（不在屏上不取示意）
    refreshNow();       // 20261010 ZJH 取一次状态
}

void AsmStageBoard::setPositionTableVisible(bool bVisible) {
    if (m_pTable) m_pTable->setVisible(bVisible);   // 20261011 ZJH Q2e-T6：只藏不删（钩子与定时器照旧）
}

void AsmStageBoard::setMachinePageAvailable(bool bAvailable) {
    m_bMachineAvailable = bAvailable;          // 20261012 ZJH Q8 记下
    m_pTabCards->setVisible(bAvailable);       // 20261012 ZJH 切换只藏不删
    m_pTabMachine->setVisible(bAvailable);     // 20261012 ZJH 两个一起藏 / 露
    if (!bAvailable) showMachinePage(false);   // 20261012 ZJH 留在工步页
}

bool AsmStageBoard::showMachinePage(bool bMachine) {
    if (bMachine && !m_bMachineAvailable) return false;   // 20261012 ZJH Q8 这块阶段板没有机台页
    m_pStack->setCurrentWidget(bMachine ? static_cast<QWidget*>(m_pMachine) : static_cast<QWidget*>(m_pScroll));   // 20261012 ZJH 换页
    m_pTabCards->setChecked(!bMachine);       // 20261012 ZJH 两个按钮互斥（程序化切页也对得上）
    m_pTabMachine->setChecked(bMachine);
    if (bMachine) m_pMachine->refresh();      // 20261012 ZJH 切过来立刻取一次
    return true;
}

bool AsmStageBoard::machinePageShown() const {
    return m_pStack->currentWidget() == m_pMachine;   // 20261012 ZJH Q8
}

void AsmStageBoard::setCameraNames(const QStringList& lstCameras) {
    m_pTable->setCameras(lstCameras);   // 20261010 ZJH 转给拍照位置表
}

void AsmStageBoard::rebuildColumns() {
    m_mapCards.clear();     // 20261010 ZJH 旧卡片随旧容器一起删
    m_lstCardOrder.clear();
    m_lstGates.clear();
    m_mapSlotCards.clear();    // 20261011 ZJH Q2a-T11 卡槽卡片、「＋」、编辑行同样随旧容器删
    m_mapSlotAdd.clear();
    m_mapSlotEditor.clear();
    const ThemeTokens& t = Theme::instance().tokens();   // 20261010 ZJH 主题
    auto* pInner = new QWidget();                        // 20261010 ZJH 新容器（setWidget 会删掉旧的）
    auto* pV = new QVBoxLayout(pInner);
    pV->setContentsMargins(0, 0, 0, 0);
    pV->setSpacing(uiTokens().nSpace2);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(8)
    // 20261010 ZJH 卡片点击。20261011 ZJH Q2a-T8（Q1 M8）：排到鼠标 / 键盘事件处理完之后再做——激活会让编辑器选中节点，
    // 宿主可能借机重排卡片（setWidget 删掉旧容器连同这张卡片），卡片的事件处理函数还在栈上，返回时就是释放后使用
    auto fnClick = [this](const QString& strNode) {
        QMetaObject::invokeMethod(this, [this, strNode] { onCardClicked(strNode); }, Qt::QueuedConnection);
    };
    // 20261010 ZJH 头一行：头节点「动作」卡片 + 主干说明
    auto* pHead = new QHBoxLayout();
    pHead->setSpacing(uiTokens().nSpace3);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(10)
    auto* pHeadCard = new AsmCardFrame(assembly::trunk::kAction, fnClick, pInner);
    pHeadCard->setMinimumWidth(kColumnMinW);
    m_mapCards.insert(assembly::trunk::kAction, pHeadCard);
    m_lstCardOrder << assembly::trunk::kAction;
    pHead->addWidget(pHeadCard);
    // 20261013 ZJH Q9c-T6 模板名按定义说（原来写死「引导贴装」：贴装、只拾取、叠了拾取段的都说错）
    // 20261028 ZJH P3-h（设计 §8，审核 V13）：主干说明收进头节点卡片右边的 ⓘ（原来是卡片右边一段常驻折行小字，原字原样，模板名照填）
    auto* pNote = new InfoTip(tr("主干由工艺模板「%1」生成并锁定：结构随拍照位置表变，节点只改参数——点卡片进它的面板改，改了就生效")
                                  .arg(assembly::asmTemplateText(m_def)), pInner);
    pHead->addWidget(pNote, 0, Qt::AlignVCenter);   // 20261028 ZJH 紧跟头节点卡片（竖直居中：卡片高，不贴顶）
    pHead->addStretch(1);      // 20261028 ZJH 余宽放右边（原来由说明标签吃掉）
    m_pHeadNote = pNote;   // 20261013 ZJH 用例读
    pV->addLayout(pHead);
    // 20261010 ZJH 四列
    auto* pCols = new QHBoxLayout();
    pCols->setSpacing(uiTokens().nSpace2);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(8)
    for (const AsmBoardColumn& col : asmBoardColumns(m_def)) {
        auto* pCol = new QFrame(pInner);                     // 20261010 ZJH 一列
        pCol->setObjectName(QStringLiteral("asmStage"));
        pCol->setStyleSheet(QStringLiteral("#asmStage{border:1px solid %1;border-radius:%2px;}").arg(t.colorBorder.name()).arg(t.nRadiusPx));   // i18n: skip（样式）（20261028 ZJH P3-i：圆角取令牌「中」档，原 6px）
        pCol->setMinimumWidth(kColumnMinW);
        auto* pColV = new QVBoxLayout(pCol);
        pColV->setContentsMargins(uniformMargins(uiTokens().nSpace2));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(8, 8, 8, 8)
        pColV->setSpacing(uiTokens().nSpace2);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(6)
        auto* pTitle = new QLabel(col.strTitle, pCol);       // 20261010 ZJH 列标题
        QFont f = pTitle->font();
        f.setBold(true);
        pTitle->setFont(f);
        pColV->addWidget(pTitle);
        // 20261010 ZJH 门 = 段标题，工步 = 卡片
        for (const AsmBoardItem& it : col.vecItems) {
            if (it.bGate) {
                // 20261028 ZJH P3-b：门段标题一行 = 箭头图标（原字前的 ▸）+ 已译标题
                auto* pGateRow = new QHBoxLayout();          // 20261028 ZJH 横排：箭头 + 标题
                pGateRow->setContentsMargins(0, 0, 0, 0);   // 20261028 ZJH 不留边
                pGateRow->setSpacing(uiTokens().nSpace1);                     // 20261028 ZJH 箭头贴着字（20261028 ZJH P3-i：取刻度令牌，原 setSpacing(2)）
                pGateRow->addWidget(boardIconLabel(icons::kChevronRight, IconTone::Dim, pCol), 0, Qt::AlignTop);   // 20261028 ZJH 次要色箭头，贴标题第一行
                auto* pGate = new QLabel(it.strTitle, pCol);   // 20261028 ZJH P3-b：只写标题；i18n: skip（已译标题）
                pGate->setWordWrap(true);
                pGate->setStyleSheet(colorCss(t.colorTextDim));
                pGate->setToolTip(tr("门：本轮动作是上面这几个时放行这一段（条件节点，参数随主干生成）"));
                m_lstGates << pGate;
                pGateRow->addWidget(pGate, 1);               // 20261028 ZJH 标题吃满（长标题换行）
                pColV->addLayout(pGateRow);                  // 20261028 ZJH 整行进列
            } else {
                auto* pCard = new AsmCardFrame(it.strNode, fnClick, pCol);
                m_mapCards.insert(it.strNode, pCard);
                m_lstCardOrder << it.strNode;
                pColV->addWidget(pCard);
            }
        }
        // 20261010 ZJH 卡槽占位（虚线框）。20261011 ZJH Q2a-T11 阶段 1 / 4 有卡槽区时，没卡槽才摆这句说明
        // 20261011 ZJH 能挂卡槽的列。20261013 ZJH Q9c 评审 B-M6：没生成复检段时阶段 4 不摆「＋」（挂上去校验也会拒：贴后质检只在复检时跑）
        const bool bSlotStage = col.nStage == 1 || (col.nStage == 4 && m_def.hasRecheck());
        bool bHasSlot = false;                                           // 20261011 ZJH 这一列挂了卡槽
        for (const assembly::AsmSlot& s : m_def.vecSlots) {
            if (s.nStage == col.nStage) bHasSlot = true;
        }
        if (!col.strSlotNote.isEmpty() && !bHasSlot) {
            auto* pSlot = new QLabel(col.strSlotNote, pCol);
            pSlot->setWordWrap(true);
            pSlot->setAlignment(Qt::AlignCenter);
            pSlot->setMinimumHeight(60);
            pSlot->setStyleSheet(QStringLiteral("QLabel{border:1px dashed %1;border-radius:%3px;%2}").arg(t.colorBorder.name(), colorCss(t.colorTextDim)).arg(t.nRadiusPx));   // i18n: skip（样式）（20261028 ZJH P3-i：圆角取令牌「中」档，原 6px）
            pColV->addWidget(pSlot);
        }
        if (bSlotStage) buildSlotArea(col.nStage, pCol, pColV);   // 20261011 ZJH Q2a-T11 卡槽卡片 + 「＋」
        pColV->addStretch(1);
        pCols->addWidget(pCol, 1);
    }
    pV->addLayout(pCols, 1);
    m_pScroll->setWidget(pInner);   // 20261010 ZJH 换上（旧容器连同旧卡片一起删掉）
    setSelectedNode(m_strSelected);   // 20261010 ZJH 高亮跟回来
    refreshCards();                   // 20261010 ZJH 内容按缓存写回
}

void AsmStageBoard::refreshNow() {
    // 20261010 ZJH 没接钩子 / 没选工位：按「没装配」摆（动作条整条灰）
    if (!m_hooks.fnStatus || m_strStation.isEmpty()) {
        applyStatus(AsmStatusView());
        return;
    }
    const AsmStatusView v = m_hooks.fnStatus(m_strStation);   // 20261010 ZJH 取状态
    // 20261010 ZJH 追踪改动计数变了：重取一次，同一份也喂给追踪面板
    if (v.nTraceRev != m_nTraceRev && m_hooks.fnTrace) {
        m_vecTrace = m_hooks.fnTrace(m_strStation);
        m_nTraceRev = v.nTraceRev;
        if (m_pTrace) m_pTrace->setEntries(m_vecTrace);
    }
    applyStatus(v);   // 20261010 ZJH 摆
    if (machinePageShown() && m_pMachine->isVisible()) m_pMachine->refreshIfDue();   // 20261012 ZJH Q8 机台页在屏上：至多每秒取一次示意
}

void AsmStageBoard::applyStatus(const AsmStatusView& v) {
    m_view = v;                                          // 20261010 ZJH 记下
    // 20261010 ZJH 状态词：没接上 / 没装配 / 产线停着 / 忙 / 空闲（与纯函数同一份，见 AsmBoardRows）
    ResultTone eStateTone = ResultTone::Warn;
    m_pState->setText(asmStateText(v, static_cast<bool>(m_hooks.fnStatus), &eStateTone));
    m_pState->setStyleSheet(colorCss(toneColor(eStateTone)));
    // 20261010 ZJH 动作按钮：装配上了、产线在跑、不忙、有触发入口才能按
    // 20261011 ZJH Q2e-T2 可选工段：这个工位没生成那一段的动作（没有闭环的「全流程」、没有复检段的「复检」）一直灰，悬停说原因
    const bool bCanFire = asmCanFire(v) && static_cast<bool>(m_hooks.fnFire);
    for (auto it = m_mapAction.cbegin(); it != m_mapAction.cend(); ++it) {
        const auto eA = static_cast<assembly::AsmAction>(it.key());   // 20261011 ZJH 这个按钮的动作
        QString strWhy;                                                // 20261011 ZJH 发不了的原因
        const bool bAvail = assembly::actionAvailable(m_def, eA, &strWhy);
        it.value()->setEnabled(bCanFire && bAvail);
        it.value()->setToolTip(bAvail ? tr("手动触发「%1」（与 PLC 命令字同一条路：触发中枢 → 装配工位）").arg(assembly::actionText(eA)) : strWhy);
    }
    // 20261012 ZJH Q9a-T4 「机器人」按钮：有机械手运动输出或机器人请求时可点；悬停说链路状态与最近一次请求
    m_pBtnRobot->setEnabled(v.bRobotLink);
    // 20261012 ZJH Q9a 评审 B-I2：灰着时按板子手上这个工位的定义说原因——配了机械手链路、只是还没装配上（产线没启动、装配失败）时不能说「没开」，
    // 用户会回向导重选一遍、再触发一次整份重装，真正原因反而看不到
    QString strRobotWhy;   // 20261012 ZJH 灰着的原因
    if (!v.bRobotLink) {
        QStringList lstLinks;   // 20261012 ZJH 方案里配了的链路
        if (m_def.motion.eKind == assembly::AsmMotionKind::Robot) lstLinks << tr("运动输出 %1").arg(m_def.motion.strChannel);
        if (m_def.robotReq.bEnabled) lstLinks << tr("机器人请求 %1").arg(m_def.robotReq.strChannel);
        strRobotWhy = lstLinks.isEmpty() ? tr("这个装配工位没有机械手链路：运动输出不走机械手，也没开机器人请求（向导第 1 步）")
                                         : tr("配了机械手链路（%1），还没装配上：先按顶栏「启动」；装配报错看提示行").arg(lstLinks.join(tr("、")));
    }
    m_pBtnRobot->setToolTip(v.bRobotLink ? v.strRobotLink : strRobotWhy);
    // 20261013 ZJH Q9c-T6 拾取行：「记抓取位」同动作按钮的条件（中枢要借得到：装配上、产线在跑、不忙），另要有拾取段与入口；灰着时悬停说原因
    QString strGripWhy;   // 20261013 ZJH 点不了的原因（空 = 点得了）
    if (!m_hooks.fnRecordGrip) strGripWhy = tr("记抓取位没接上（无头或测试宿主）");
    else if (!m_def.hasPick()) strGripWhy = tr("这个工位没生成拾取段");
    // 20261013 ZJH Q9c 评审 B-S2：抓取位来源是当前位姿时示教不用记下的——照「记 → 移开 → 示教」做，槽里存的是移开后的位姿
    else if (m_hooks.fnNodeParams && m_hooks.fnNodeParams(m_strStation, assembly::trunk::kPickSolve).value(QStringLiteral("gripSource"), 1).toInt() == 0) {
        strGripWhy = tr("「拾取求解」的抓取位来源是当前位姿：不用记，机械手停在抓取位直接发「拾取示教」");
    }
    else if (!asmCanFire(v)) strGripWhy = asmStateText(v, static_cast<bool>(m_hooks.fnStatus), nullptr);
    m_pBtnGrip->setEnabled(strGripWhy.isEmpty());
    const QString strGripTip = tr("读运动输出此刻的位姿（机械手停在抓料的位置）记下来：下一次「拾取示教」用它，用掉就清；记审计");
    m_pBtnGrip->setToolTip(strGripWhy.isEmpty() ? strGripTip : strGripTip + tr("\n现在点不了：%1").arg(strGripWhy));
    const QString strGrip = asmGripText(v.vars.pick);   // 20261013 ZJH 抓取位一句话（同值不重画由 chip 自己管）
    m_pGripChip->setChipText(strGrip);
    m_pGripChip->setToolTip(strGrip);
    // 20261010 ZJH 品种下拉：表变了才重填；当前项跟上
    QStringList lstNow;   // 20261010 ZJH 下拉里现在的表
    for (int i = 0; i < m_pProduct->count(); ++i) lstNow << m_pProduct->itemText(i);
    m_bFillingProducts = true;
    if (lstNow != v.lstProducts) {
        m_pProduct->clear();
        m_pProduct->addItems(v.lstProducts);
    }
    if (v.nProduct >= 0 && v.nProduct < m_pProduct->count()) m_pProduct->setCurrentIndex(v.nProduct);
    m_bFillingProducts = false;
    m_pProduct->setEnabled(v.bHasRuntime && !v.bBusy && static_cast<bool>(m_hooks.fnSelectProduct));   // 20261010 ZJH 忙时不换品种
    // 20261010 ZJH 最近结果
    ResultTone eTone = ResultTone::Dim;
    const QString strLast = m_hooks.fnStatus ? asmLastText(v, &eTone) : tr("装配界面没接上组合根（无头或测试宿主）");
    m_pLast->setChipText(strLast);
    m_pLast->setToolTip(strLast);
    m_pLast->setStyleSheet(colorCss(toneColor(m_hooks.fnStatus ? eTone : ResultTone::Warn)));
    // 20261011 ZJH Q2a-T8 装配告警（Q1 M2）：有就常驻显示，没有就藏起来
    const QString strWarn = v.lstWarnings.join(QStringLiteral("；"));   // i18n: skip（分隔符）
    m_pWarn->setChipText(strWarn.isEmpty() ? QString() : tr("装配告警：%1").arg(strWarn));
    m_pWarn->setToolTip(v.lstWarnings.join(QLatin1Char('\n')));
    m_pWarn->setStyleSheet(colorCss(toneColor(ResultTone::Warn)));
    m_pWarn->setVisible(!strWarn.isEmpty());
    refreshCards();   // 20261010 ZJH 卡片跟上
}

void AsmStageBoard::refreshCards() {
    const assembly::AsmTraceEntry* pLast = m_vecTrace.isEmpty() ? nullptr : &m_vecTrace.last();   // 20261010 ZJH 最近一次触发
    // 20261010 ZJH 每张卡片：状态 + 细节
    for (auto it = m_mapCards.cbegin(); it != m_mapCards.cend(); ++it) {
        // 20261011 ZJH Q2a-T8 本轮已开跑的节点逐段亮起（Q1 M5）：m_view.lstLive 为空时同原来
        it.value()->setContent(asmCardState(it.key(), pLast, m_view.lstLive), asmCardLines(it.key(), m_view, pLast));
    }
    refreshSlotCards();   // 20261011 ZJH Q2a-T11 卡槽卡片跟上
}

void AsmStageBoard::onAction(assembly::AsmAction eAction) {
    // 20261010 ZJH 没接触发入口：说清楚
    if (!m_hooks.fnFire) {
        setHint(tr("没接上：组合根没给触发入口"), true);
        return;
    }
    QString strErr;   // 20261010 ZJH 没发出去的原因
    // 20261010 ZJH 发出去：说一句；没发出去：标红说原因（不弹框）
    if (m_hooks.fnFire(m_strStation, eAction, &strErr)) {
        setHint(tr("已触发「%1」").arg(assembly::actionText(eAction)), false);
    } else {
        setHint(tr("「%1」没发出去：%2").arg(assembly::actionText(eAction), strErr), true);
    }
    refreshNow();   // 20261010 ZJH 立刻取一次（忙了按钮马上灰）
}

void AsmStageBoard::onProductActivated(int nIndex) {
    if (m_bFillingProducts) return;   // 20261010 ZJH 程序化填的不算
    // 20261010 ZJH 没接换品种入口：说清楚，下拉退回
    if (!m_hooks.fnSelectProduct) {
        setHint(tr("没接上：组合根没给换品种入口"), true);
        refreshNow();
        return;
    }
    QString strErr;   // 20261010 ZJH 换不了的原因
    if (m_hooks.fnSelectProduct(m_strStation, nIndex, &strErr)) {
        setHint(tr("当前品种：%1").arg(m_pProduct->itemText(nIndex)), false);
    } else {
        setHint(tr("换品种没成：%1").arg(strErr), true);
    }
    refreshNow();   // 20261010 ZJH 下拉跟回真实的当前品种
}

void AsmStageBoard::onCardClicked(const QString& strNode) {
    setSelectedNode(strNode);                     // 20261010 ZJH 先高亮
    emit nodeActivated(m_strStation, strNode);    // 20261010 ZJH 宿主让编辑器选中它
}

void AsmStageBoard::setSelectedNode(const QString& strNode) {
    m_strSelected = strNode;   // 20261010 ZJH 记下
    for (auto it = m_mapCards.cbegin(); it != m_mapCards.cend(); ++it) it.value()->setSelected(it.key() == strNode);   // 20261010 ZJH 只高亮这一张
}

void AsmStageBoard::setHint(const QString& strText, bool bError) {
    const ThemeTokens& t = Theme::instance().tokens();   // 20261010 ZJH 主题
    m_pHint->setChipText(strText);
    m_pHint->setToolTip(strText);
    m_pHint->setStyleSheet(colorCss(bError ? t.colorNgText : t.colorTextDim));
    m_pHintTimer->start();   // 20261010 ZJH 5 秒后清（每次重新计时）
}

void AsmStageBoard::showEvent(QShowEvent* pEvent) {
    QWidget::showEvent(pEvent);
    refreshNow();        // 20261010 ZJH 上屏立刻取一次
    m_pPoll->start();    // 20261010 ZJH 开始定时
}

void AsmStageBoard::hideEvent(QHideEvent* pEvent) {
    QWidget::hideEvent(pEvent);
    m_pPoll->stop();     // 20261010 ZJH 下屏不取
}

bool AsmStageBoard::clickCard(const QString& strNode) {
    if (!m_mapCards.contains(strNode)) return false;   // 20261010 ZJH 没有这张卡片
    onCardClicked(strNode);                             // 20261010 ZJH 与鼠标点同一条路
    return true;
}

void AsmStageBoard::onRecordGrip() {
    m_bLastGripOk = false;
    // 20261013 ZJH 没接入口：说清楚（按钮本来就灰）
    if (!m_hooks.fnRecordGrip) {
        setHint(tr("没接上：组合根没给记抓取位的入口"), true);
        return;
    }
    align::Axis3 axis;   // 20261013 ZJH 记下的位姿
    QString strErr;      // 20261013 ZJH 没记成的原因
    m_bLastGripOk = m_hooks.fnRecordGrip(m_strStation, &axis, &strErr);   // 20261013 ZJH 借中枢、读、写、落盘、记审计、还
    if (m_bLastGripOk) {
        setHint(tr("已记抓取位 (%1, %2, %3°)：下一次「拾取示教」用它")
                    .arg(QString::number(axis.dX, 'f', 3), QString::number(axis.dY, 'f', 3), QString::number(axis.dD, 'f', 3)), false);
    } else {
        setHint(tr("没记成抓取位：%1").arg(strErr), true);
    }
    refreshNow();   // 20261013 ZJH 抓取位一句话跟上
}

bool AsmStageBoard::pickRowShown() const { return !m_pPickRow->isHidden(); }   // 20261013 ZJH 不看祖先是否可见

bool AsmStageBoard::clickRecordGrip() {
    if (m_pPickRow->isHidden() || !m_pBtnGrip->isEnabled()) return false;   // 20261013 ZJH 藏着 / 灰着
    m_pBtnGrip->click();     // 20261013 ZJH 与用户点同一条路
    return m_bLastGripOk;    // 20261013 ZJH 记没记成
}

bool AsmStageBoard::recordGripEnabled() const { return m_pBtnGrip->isEnabled(); }

QString AsmStageBoard::recordGripTip() const { return m_pBtnGrip->toolTip(); }

QString AsmStageBoard::gripText() const { return m_pGripChip->chipText(); }

QString AsmStageBoard::headNoteText() const {   // 20261028 ZJH P3-h：说明在 ⓘ 里
    const auto* pTip = qobject_cast<const InfoTip*>(m_pHeadNote);   // 20261028 ZJH P3-h 评审 1：是 ⓘ——读原文（toolTip 长句会被包成限宽富文本）
    return pTip ? pTip->tip() : QString();                          // 20261028 ZJH 没有（还没建）= 空串
}

bool AsmStageBoard::clickAction(assembly::AsmAction eAction) {
    QPushButton* pBtn = m_mapAction.value(static_cast<int>(eAction));   // 20261010 ZJH 这个动作的按钮
    if (!pBtn || !pBtn->isEnabled()) return false;                     // 20261010 ZJH 没有 / 灰着
    pBtn->click();                                                     // 20261010 ZJH 与用户点同一条路
    return true;
}

QString AsmStageBoard::actionTip(assembly::AsmAction eAction) const {
    const QPushButton* pBtn = m_mapAction.value(static_cast<int>(eAction), nullptr);   // 20261011 ZJH 这个动作的按钮
    return pBtn ? pBtn->toolTip() : QString();
}

bool AsmStageBoard::actionEnabled(assembly::AsmAction eAction) const {
    const QPushButton* pBtn = m_mapAction.value(static_cast<int>(eAction));   // 20261010 ZJH 这个动作的按钮
    return pBtn && pBtn->isEnabled();
}

QStringList AsmStageBoard::cardNodes() const { return m_lstCardOrder; }   // 20261010 ZJH 卡片顺序

QStringList AsmStageBoard::gateTitles() const {
    QStringList lst;   // 20261010 ZJH 门标题全文
    for (const QLabel* p : m_lstGates) lst << p->text();
    return lst;
}

QString AsmStageBoard::cardStatus(const QString& strNode) const {
    const AsmCardFrame* p = m_mapCards.value(strNode);   // 20261010 ZJH 卡片
    return p ? p->status() : QString();
}

QStringList AsmStageBoard::cardLines(const QString& strNode) const {
    const AsmCardFrame* p = m_mapCards.value(strNode);   // 20261010 ZJH 卡片
    return p ? p->lines() : QStringList();
}

QString AsmStageBoard::lastText() const { return m_pLast->chipText(); }   // 20261010 ZJH 最近结果全文

QString AsmStageBoard::hintText() const { return m_pHint->chipText(); }   // 20261010 ZJH 提示全文

QString AsmStageBoard::warningText() const { return m_pWarn->chipText(); }   // 20261011 ZJH 告警全文

bool AsmStageBoard::pressCard(const QString& strNode) {
    AsmCardFrame* pCard = m_mapCards.value(strNode);   // 20261011 ZJH 卡片
    if (!pCard) return false;                          // 20261011 ZJH 没有这张卡片
    const QPointF pt(4.0, 4.0);                        // 20261011 ZJH 卡片左上角里面一点
    QMouseEvent ev(QEvent::MouseButtonPress, pt, pCard->mapToGlobal(pt), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QCoreApplication::sendEvent(pCard, &ev);           // 20261011 ZJH 与真鼠标同一条路（同步投递）
    return true;
}

// ============================ 卡槽区（20261011 ZJH Q2a-T11） ============================

void AsmStageBoard::setBriefFn(BriefFn fn) {
    m_fnBrief = std::move(fn);   // 20261011 ZJH 换上
    refreshSlotCards();          // 20261011 ZJH 立刻按它摆一次
}

void AsmStageBoard::setAvailableTools(const QStringList& lstTypes) {
    if (lstTypes == m_lstAvailableTools) return;   // 20261011 ZJH 没变
    m_lstAvailableTools = lstTypes;
    rebuildColumns();   // 20261011 ZJH 编辑行的工具下拉跟上（随列重建）
}

void AsmStageBoard::buildSlotArea(int nStage, QWidget* pCol, QVBoxLayout* pColV) {
    const ThemeTokens& t = Theme::instance().tokens();   // 20261011 ZJH 主题
    auto* pTitle = new QLabel(tr("卡槽"), pCol);          // 20261011 ZJH 小标题
    pTitle->setStyleSheet(colorCss(t.colorTextDim));
    pColV->addWidget(pTitle);
    // 20261011 ZJH 卡片两个按钮：只交给阶段板（排队改方案）
    auto fnToggle = [this](const QString& strSlot) { onSlotModeToggled(strSlot); };
    auto fnRemove = [this](const QString& strSlot) { onSlotRemovePressed(strSlot); };
    for (const assembly::AsmSlot& s : m_def.vecSlots) {
        if (s.nStage != nStage) continue;   // 20261011 ZJH 别的阶段
        auto* pCard = new AsmSlotCard(s.strName, fnToggle, fnRemove, pCol);
        m_mapSlotCards.insert(s.strName, pCard);
        pColV->addWidget(pCard);
    }
    // 20261011 ZJH 「＋」：展开就地编辑行
    auto* pAdd = new QPushButton(tr("挂卡槽"), pCol);                          // 20261028 ZJH P3-b：字里去掉了 ＋
    pAdd->setIcon(themedIcon(QString::fromLatin1(icons::kAdd)));               // 20261028 ZJH P3-b：加号图标（原字前的 ＋）
    // 20261013 ZJH Q9c 评审 B-M6：拍料也是来料（裁定 Q9c-R12）
    pAdd->setToolTip(nStage == 1 ? tr("来料预检：拍目标 / 拍对象 / 拍料时跑（复检、标定走位时不跑）")
                                 : tr("贴后质检：只在复检时跑"));
    m_mapSlotAdd.insert(nStage, pAdd);
    pColV->addWidget(pAdd);
    auto* pEditor = new AsmSlotEditor(nStage, m_def, m_lstAvailableTools, [this](int n) { onSlotAddConfirmed(n); },
                                      [this, nStage] {
                                          if (AsmSlotEditor* p = m_mapSlotEditor.value(nStage)) p->hide();   // 20261011 ZJH 取消：收起
                                      },
                                      pCol);
    pEditor->hide();   // 20261011 ZJH 缺省收起
    m_mapSlotEditor.insert(nStage, pEditor);
    pColV->addWidget(pEditor);
    connect(pAdd, &QPushButton::clicked, this, [this, nStage] {
        if (AsmSlotEditor* p = m_mapSlotEditor.value(nStage)) p->setVisible(!p->isVisible());   // 20261011 ZJH 再点一次收起
    });
}

void AsmStageBoard::refreshSlotCards() {
    for (const assembly::AsmSlot& s : m_def.vecSlots) {
        AsmSlotCard* pCard = m_mapSlotCards.value(s.strName);   // 20261011 ZJH 卡片
        if (!pCard) continue;
        vision::NodeBrief b;   // 20261011 ZJH 挂载处工位最近一条记录里这个节点
        const bool bHas = m_fnBrief && m_fnBrief(asmSlotHost(m_strStation, m_def, s), s.strName, &b);
        pCard->setView(asmSlotCard(s, ToolCatalog::info(s.strToolType).strDisplay, bHas ? &b : nullptr));
        pCard->setArmed(s.strName == m_strArmedSlot);   // 20261011 ZJH 「摘」待确认
    }
}

void AsmStageBoard::requestSlots(const QVector<assembly::AsmSlot>& vecSlots, const QString& strOkHint) {
    // 20261011 ZJH 排到事件处理完之后：改方案会让宿主重排卡片（setWidget 删掉旧容器），点按钮的处理函数此刻还在栈上（同 Q1 M8）
    QMetaObject::invokeMethod(this, [this, vecSlots, strOkHint] { applySlots(vecSlots, strOkHint); }, Qt::QueuedConnection);
}

void AsmStageBoard::applySlots(const QVector<assembly::AsmSlot>& vecSlots, const QString& strOkHint) {
    // 20261011 ZJH 没接改卡槽入口：说清楚
    if (!m_hooks.fnApplySlots) {
        setHint(tr("没接上：组合根没给改卡槽入口"), true);
        return;
    }
    QString strErr;   // 20261011 ZJH 没改成的原因 / 改成了但附带的告警
    if (!m_hooks.fnApplySlots(m_strStation, vecSlots, &strErr)) {
        setHint(tr("卡槽没改成：%1").arg(strErr), true);   // 20261011 ZJH 方案原样（忙时拒、校验不过……）
        return;
    }
    setHint(strErr.isEmpty() ? strOkHint : tr("%1；但：%2").arg(strOkHint, strErr), !strErr.isEmpty());
}

void AsmStageBoard::onSlotAddConfirmed(int nStage) {
    AsmSlotEditor* pEditor = m_mapSlotEditor.value(nStage);   // 20261011 ZJH 这一列的编辑行
    if (!pEditor || pEditor->toolType().isEmpty() || pEditor->position().isEmpty()) {
        setHint(tr("挂不上：没选工具或位置"), true);
        return;
    }
    assembly::AsmSlot s;                                                    // 20261011 ZJH 新卡槽
    s.strName = asmSlotNewName(m_def, pEditor->toolDisplay());             // 20261011 ZJH 缺省名 = 工具显示名（撞名加序号）
    s.nStage = nStage;
    s.strPosition = pEditor->position();
    s.strToolType = pEditor->toolType();
    s.eMode = pEditor->affect() ? assembly::AsmSlotMode::Affect : assembly::AsmSlotMode::Record;
    QVector<assembly::AsmSlot> vec = m_def.vecSlots;                       // 20261011 ZJH 新的卡槽表
    vec.push_back(s);
    pEditor->hide();                                                       // 20261011 ZJH 收起
    requestSlots(vec, asmSlotMountedHint(m_def, s));                       // 20261011 ZJH 挂上之后的提示（输入图、跟随）
}

void AsmStageBoard::onSlotModeToggled(const QString& strSlot) {
    QVector<assembly::AsmSlot> vec = m_def.vecSlots;   // 20261011 ZJH 新的卡槽表
    for (assembly::AsmSlot& s : vec) {
        if (s.strName != strSlot) continue;
        s.eMode = s.eMode == assembly::AsmSlotMode::Affect ? assembly::AsmSlotMode::Record : assembly::AsmSlotMode::Affect;   // 20261011 ZJH 翻过来
        requestSlots(vec, asmSlotMountedHint(m_def, s));
        return;
    }
}

void AsmStageBoard::onSlotRemovePressed(const QString& strSlot) {
    // 20261011 ZJH 第一下（或换了一个卡槽）：待确认 3 秒，按钮换字
    if (m_strArmedSlot != strSlot || !m_pSlotArm->isActive()) {
        m_strArmedSlot = strSlot;
        m_pSlotArm->start();
        refreshSlotCards();
        setHint(tr("再点一次「摘」才摘掉卡槽「%1」（3 秒内）").arg(strSlot), false);
        return;
    }
    // 20261011 ZJH 3 秒内第二下：摘
    m_strArmedSlot.clear();
    m_pSlotArm->stop();
    QVector<assembly::AsmSlot> vec;   // 20261011 ZJH 去掉它的卡槽表
    for (const assembly::AsmSlot& s : m_def.vecSlots) {
        if (s.strName != strSlot) vec.push_back(s);
    }
    refreshSlotCards();
    requestSlots(vec, tr("已摘掉卡槽「%1」").arg(strSlot));
}

bool AsmStageBoard::canAddSlot(int nStage) const { return m_mapSlotAdd.contains(nStage); }   // 20261011 ZJH 只阶段 1 / 4 有「＋」

bool AsmStageBoard::addSlot(int nStage, const QString& strToolType, const QString& strPosition, int nMode) {
    QPushButton* pAdd = m_mapSlotAdd.value(nStage);              // 20261011 ZJH 「＋」
    AsmSlotEditor* pEditor = m_mapSlotEditor.value(nStage);      // 20261011 ZJH 编辑行
    if (!pAdd || !pEditor) return false;                         // 20261011 ZJH 这一列不能挂
    if (pEditor->isHidden()) pAdd->click();                      // 20261011 ZJH 按「＋」展开（与用户点同一条路）
    if (!pEditor->setTool(strToolType)) return false;            // 20261011 ZJH 目录里没有这个工具
    if (!strPosition.isEmpty() && !pEditor->setPosition(strPosition)) return false;   // 20261011 ZJH 没有这个位置
    if (nMode >= 0) pEditor->setAffect(nMode == static_cast<int>(assembly::AsmSlotMode::Affect));   // 20261011 ZJH 指定挂法
    pEditor->pressOk();                                          // 20261011 ZJH 按「挂上」
    return true;
}

QStringList AsmStageBoard::slotCards(int nStage) const {
    QStringList lst;   // 20261011 ZJH 卡槽表顺序
    for (const assembly::AsmSlot& s : m_def.vecSlots) {
        if (s.nStage == nStage && m_mapSlotCards.contains(s.strName)) lst << s.strName;
    }
    return lst;
}

QString AsmStageBoard::slotCardText(const QString& strSlot) const {
    const AsmSlotCard* p = m_mapSlotCards.value(strSlot);   // 20261011 ZJH 卡片
    return p ? p->text() : QString();
}

QString AsmStageBoard::slotCardStatus(const QString& strSlot) const {
    const AsmSlotCard* p = m_mapSlotCards.value(strSlot);   // 20261011 ZJH 卡片
    return p ? p->status() : QString();
}

bool AsmStageBoard::toggleSlotMode(const QString& strSlot) {
    if (!m_mapSlotCards.contains(strSlot)) return false;   // 20261011 ZJH 没有这张卡片
    onSlotModeToggled(strSlot);                             // 20261011 ZJH 与按卡片上的「改挂法」同一条路
    return true;
}

bool AsmStageBoard::pressSlotRemove(const QString& strSlot) {
    if (!m_mapSlotCards.contains(strSlot)) return false;   // 20261011 ZJH 没有这张卡片
    onSlotRemovePressed(strSlot);                           // 20261011 ZJH 与按卡片上的「摘」同一条路
    return true;
}

bool AsmStageBoard::slotRemoveArmed(const QString& strSlot) const {
    const AsmSlotCard* p = m_mapSlotCards.value(strSlot);   // 20261011 ZJH 卡片
    return p && p->armed();
}

bool AsmStageBoard::removeSlot(const QString& strSlot) {
    return pressSlotRemove(strSlot) && pressSlotRemove(strSlot);   // 20261011 ZJH 连按两下
}

void AsmStageBoard::flushPendingTable() {
    if (m_pTable && m_pTable->pending()) m_pTable->applyNow();   // 20261025 ZJH 停手里的改动当场走「校验 → 应用」（不合法的照旧留着、说原因）
}

}  // namespace quartz::ui
