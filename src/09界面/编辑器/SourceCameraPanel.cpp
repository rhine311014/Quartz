// 20261026 ZJH P2-c3 图像源页的相机区（见头文件；20261104 ZJH P3a：改成图像源工具页图上方的一排卡片）
#include "SourceCameraPanel.h"
#include "UiMetrics.h"   // 20261028 ZJH P3-i（审核 V10）：边距 / 间隔取刻度令牌

#include "I18n.h"           // 20261104 ZJH P3a：trTool（来源三段的字、参数名按界面语言）
#include "Solution.h"   // 20261026 ZJH 方案（相机参数的方案值）
#include "Theme.h"      // 20261026 ZJH 评审 I3：页脚出错标红（取 NG 文字色，同设备窗口）
#include "ThemedStyle.h"   // 20261028 ZJH P3-e 评审（审核 V18）：出错红字登记成跟主题
#include "IconNames.h"     // 20261103 ZJH 「加一台相机」的加号图标（界面文字里不放字符图标）
#include "Icons.h"         // 20261103 ZJH themedIcon
#include "ToolWorkspace.h"     // 20261104 ZJH P3a：卡片右键的开放菜单（与工作区页签共用：addWsExposeActions）
#include "TriggerModeText.h"   // 20261103 ZJH U5：触发方式的中文（同顶栏工位 chip、设备页）
#include "WheelGuard.h"        // 20261103 ZJH U5 评审 1：下拉没展开时不吃滚轮
#include "WrapLayout.h"        // 20261104 ZJH P3a：卡片一行放不下折行（同工作区卡片行）

#include <QAction>
#include <QButtonGroup>
#include <QComboBox>
#include <QCoreApplication>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSlider>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <cmath>

namespace quartz::ui {

namespace {

constexpr int kSliderSteps = 1000;     // 20261104 ZJH P3a：滑条的格数（位置 0..1000 映射到相机给的范围）
constexpr double kLogRatio = 50.0;     // 20261104 ZJH P3a：上下限相差超过 50 倍按对数走（曝光 10 µs–1 s：线性一格就是 1 ms，短曝光拖不出来）
constexpr int kSliderMinWidth = 96;    // 20261104 ZJH P3a：滑条最窄（再窄拖不准；卡片折行，不撑工作区）

// 20261104 ZJH P3a：值 → 滑条位置（对数 / 线性；范围不成立给 0）
int sliderPosOf(double dValue, double dMin, double dMax, bool bLog) {
    if (!(dMax > dMin)) return 0;   // 20261104 ZJH 范围不成立
    // 20261104 ZJH 对数：按倍数走；线性：按差走
    const double dT = bLog ? std::log(std::max(dValue, dMin) / dMin) / std::log(dMax / dMin) : (dValue - dMin) / (dMax - dMin);
    return std::clamp(static_cast<int>(std::lround(dT * kSliderSteps)), 0, kSliderSteps);   // 20261104 ZJH 钳进 0..格数
}

// 20261104 ZJH P3a：滑条位置 → 值
double sliderValueOf(int nPos, double dMin, double dMax, bool bLog) {
    const double dT = static_cast<double>(nPos) / kSliderSteps;   // 20261104 ZJH 0..1
    return bLog ? dMin * std::pow(dMax / dMin, dT) : dMin + dT * (dMax - dMin);   // 20261104 ZJH 对数 / 线性
}

}  // namespace

// 20261031 ZJH 构造：上面放各卡的容器，下面是页脚，并备好停手计时器
SourceCameraPanel::SourceCameraPanel(QWidget* pParent) : QWidget(pParent) {
    setObjectName(QStringLiteral("srcCards"));   // 20261104 ZJH P3a：用例按名字找
    auto* pL = new QVBoxLayout(this);      // 20261026 ZJH 上：各卡；下：页脚
    pL->setContentsMargins(0, 0, 0, 0);    // 20261104 ZJH P3a：贴边（工具面板的卡片行自己留了边）
    pL->setSpacing(uiTokens().nSpace1);    // 20261104 ZJH P3a：卡片与页脚之间 4
    m_pRows = new QWidget(this);           // 20261026 ZJH 各卡的容器
    m_pCardsL = new WrapLayout(m_pRows, uiTokens().nSpace2, uiTokens().nSpace1);   // 20261104 ZJH P3a：卡与卡横隔 8、竖隔 4（同工作区卡片行）
    m_pCardsL->setContentsMargins(0, 0, 0, 0);                  // 20261031 ZJH 贴边，留白由外层给
    pL->addWidget(m_pRows);                // 20261031 ZJH 各卡排在最上面
    m_pLblStatus = new QLabel(this);       // 20261026 ZJH 页脚
    m_pLblStatus->setObjectName(QStringLiteral("srcStatus"));   // 20261026 ZJH 用例按名字找
    m_pLblStatus->setWordWrap(true);       // 20261026 ZJH 原因可能长
    m_pLblStatus->hide();                  // 20261104 ZJH P3a：没话说时不占一行（调机态竖向吃紧）
    pL->addWidget(m_pLblStatus);           // 20261031 ZJH 页脚排在各卡下面
    m_pTimer = new QTimer(this);           // 20261026 ZJH 评审 I2：停手 0.3 s 再交（拖箭头、滚轮每一下都下发相机会卡、也刷爆审计）
    m_pTimer->setSingleShot(true);         // 20261031 ZJH 只响一次，每次改值重新计时
    m_pTimer->setInterval(300);            // 20261031 ZJH 停手 300 毫秒后交
    connect(m_pTimer, &QTimer::timeout, this, &SourceCameraPanel::flushPending);   // 20261026 ZJH 到点交
}

// 20261031 ZJH 把停手中记下的那一次改值交给编辑器（20261104 ZJH P3 评审第 1 条：路径框里打了字没回车的也一并交）
void SourceCameraPanel::flushPending() {
    flushFeature();   // 20261104 ZJH 曝光 / 增益停手中的那一下
    commitPath();     // 20261104 ZJH 路径框改过没交的（正在重摆时不交：重摆那一头延后补交）
}

// 20261104 ZJH P3 评审第 1 条：只交停手中的曝光 / 增益（原 flushPending 的身子；换模型时用它——那时路径框由重摆那一头管）
void SourceCameraPanel::flushFeature() {
    m_pTimer->stop();                    // 20261026 ZJH 不管谁叫的：表停
    if (!m_pending.bValid) return;       // 20261026 ZJH 没有停手中的
    const Pending p = m_pending;         // 20261026 ZJH 先拷出来再清（交出去的那一下里可能又改值）
    m_pending = Pending();               // 20261031 ZJH 清掉记账，交出去的那一下里再改值也不会丢
    emit featureEdited(p.strCamera, p.strKey, p.strValue);   // 20261026 ZJH 交编辑器写
}

// 20261104 ZJH P3 评审第 1 条：路径框改过没交就交给编辑器（同回车那一下）。正在重摆时不交（假）：那是旧框藏起失焦，重摆那一头挡住并延后补交
bool SourceCameraPanel::commitPath() {
    if (m_bRebuilding) return false;                              // 20261104 ZJH 正在重摆：不在这里交（嵌套重摆会把卡建两遍）
    if (!m_pPathEdit || !m_pPathEdit->isModified()) return false; // 20261104 ZJH 没有路径框 / 没改过
    m_pPathEdit->setModified(false);                              // 20261104 ZJH 交过了（回车之后失焦还会再来一次）
    const QString strNode = m_strPathNode;                        // 20261104 ZJH 发信号前拷出来（接收方会重给模型、重摆）
    const QString strText = m_pPathEdit->text();                  // 20261104 ZJH 框里的字
    emit paramEdited(strNode, QStringLiteral("imageFile"), strText);   // 20261104 ZJH 交编辑器（同工作区路径页签那一条写路）
    resyncChoices();                                              // 20261104 ZJH 编辑器拒了（锁 / 权限）、模型没重给：框按模型摆回
    return true;                                                  // 20261104 ZJH 交了
}

// 20261104 ZJH P3 评审第 3 条：来源 / 转灰度两组按钮、路径框按此刻的模型摆回——交出去之后编辑器写成了（已重摆：新卡本来就对）或拒了（模型没重给：按下那段还停在没写成的值上）
void SourceCameraPanel::resyncChoices() {
    if (const WsParamTab* pTab = tabOf(QStringLiteral("source"))) {   // 20261104 ZJH 来源：此刻的那一段按下
        QWidget* pCard = m_mapCards.value(QStringLiteral("source"));   // 20261104 ZJH 来源卡
        auto* pBtn = pCard ? pCard->findChild<QToolButton*>(QStringLiteral("srcSource:") + pTab->varValue.toString()) : nullptr;   // 20261104 ZJH 模型里的那一段
        if (pBtn) pBtn->setChecked(true);   // 20261104 ZJH 互斥组：按下它，别的自动弹起（程序改不发 clicked）
    }
    if (const WsParamTab* pTab = tabOf(QStringLiteral("toGray"))) {   // 20261104 ZJH 转灰度：开 / 关按模型
        QWidget* pCard = m_mapCards.value(QStringLiteral("toGray"));   // 20261104 ZJH 转灰度卡
        auto* pBtn = pCard ? pCard->findChild<QToolButton*>(QStringLiteral("srcGray:") + (pTab->varValue.toBool() ? QStringLiteral("1") : QStringLiteral("0"))) : nullptr;   // 20261104 ZJH 那一段
        if (pBtn) pBtn->setChecked(true);   // 20261104 ZJH 按下
    }
    if (const WsParamTab* pTab = tabOf(QStringLiteral("imageFile")); pTab && m_pPathEdit && !m_pPathEdit->isModified()) {   // 20261104 ZJH 路径框：没在打字才摆回
        if (m_pPathEdit->text() != pTab->varValue.toString()) {   // 20261104 ZJH 与模型不同（被拒了）
            m_pPathEdit->setText(pTab->varValue.toString());      // 20261104 ZJH 摆回（setText 顺带清掉「改过」）
            m_pPathEdit->setCursorPosition(0);                    // 20261104 ZJH 从头看
        }
    }
}

// 20261031 ZJH 建一个相机参数的数值框：按相机此刻的值与范围摆好，改值停手后交出
QDoubleSpinBox* SourceCameraPanel::makeFeatureSpin(const QString& strCamera, const QString& strKey, const QString& strObjPrefix, int nDecimals,
                                                  const QString& strSuffix, bool bEditable, QWidget* pParent) {
    auto* pSpin = new QDoubleSpinBox(pParent);           // 20261026 ZJH 数值框
    pSpin->setObjectName(strObjPrefix + strCamera);      // 20261026 ZJH 用例按名字找（srcExposure:相机 / srcGain:相机）
    pSpin->setDecimals(nDecimals);                       // 20261026 ZJH 曝光整数 µs、增益 0.1 dB
    pSpin->setSuffix(strSuffix);                         // 20261026 ZJH 单位
    pSpin->setKeyboardTracking(false);   // 20261026 ZJH 手打的数回车 / 离开才交（不按每个字下发相机）
    pSpin->installEventFilter(new WheelGuard(pSpin));    // 20261104 ZJH P3a：卡片在工具面板里，鼠标路过不拨值
    vision::FeatureInfo fi;              // 20261026 ZJH 相机此刻
    QString strErr;                      // 20261026 ZJH 读不回的原因（提示里说）
    const bool bLive = m_hooks.fnFeatureInfo && m_hooks.fnFeatureInfo(strCamera, strKey, &fi, &strErr);   // 20261026 ZJH 相机开着、认这个键
    // 20261026 ZJH 范围：相机给了用相机的，没给放宽（读不回时本来就灰着）
    const double dMin = (bLive && fi.bHasRange) ? fi.dMin : 0.0;
    const double dMax = (bLive && fi.bHasRange) ? fi.dMax : 1.0e9;  // 20261031 ZJH 上限：相机给了用相机的，否则放宽
    pSpin->setRange(dMin, dMax);  // 20261031 ZJH 套用范围
    // 20261026 ZJH 评审 N4：步进用相机的；没给时曝光 100 µs、增益 0.5 dB 一步（1 µs 一步在箭头上没有意义）
    const double dStep = (bLive && fi.dInc > 0.0) ? fi.dInc : (strKey == QLatin1String("ExposureTime") ? 100.0 : 0.5);
    pSpin->setSingleStep(dStep);  // 20261031 ZJH 套用步进
    // 20261026 ZJH 此刻的值：相机优先、读不回用方案值（20261104 ZJH P3a：方案值在 setModel 时记下）
    const QString strValue = bLive ? fi.strValue : m_mapPlanFeature.value(strCamera + QLatin1Char('/') + strKey);
    bool bNum = false;                                          // 20261026 ZJH 是不是数
    const double dValue = strValue.toDouble(&bNum);             // 20261026 ZJH 按数读
    if (bNum) pSpin->setValue(dValue);                          // 20261026 ZJH 摆上（还没接信号：不算用户改）
    const bool bWritable = fi.strAccess.isEmpty() || fi.strAccess.contains(QLatin1Char('w'));   // 20261026 ZJH 只读节点（自动曝光开着）不让改
    const bool bInPlan = m_setInPlan.contains(strCamera);       // 20261026 ZJH 方案里有这台（缺省模拟相机没有）
    // 20261026 ZJH 评审 I1：能改 = 有权限且调机态 + 相机开着认这个键 + 可写 + 方案里有这台 + 接了下发钩子（相机没开只能写方案、下次打开生效：那一种去设备窗口改）
    pSpin->setEnabled(bEditable && bLive && bNum && bWritable && bInPlan && static_cast<bool>(m_hooks.fnApplyLive));
    if (!bLive) {   // 20261026 ZJH 读不回：说去哪改
        // 20261031 ZJH 读不回时说去哪改，有原因就附上
        pSpin->setToolTip(tr("相机此刻读不回（没开 / 不认这个参数）：显示的是方案里的值；只改方案（下次打开生效）在顶栏「设备」里改%1")
                              .arg(strErr.isEmpty() ? QString() : tr("（%1）").arg(strErr)));
    } else if (!bWritable) {  // 20261031 ZJH 相机说这个参数此刻只读
        pSpin->setToolTip(tr("相机说这个参数此刻只读（自动模式开着？）"));  // 20261031 ZJH 提示多半是自动模式开着
    } else if (!bInPlan) {  // 20261031 ZJH 方案里没有这台相机
        pSpin->setToolTip(tr("相机 %1 没写进方案（是缺省模拟相机）：先在顶栏「设备」里把它加入方案").arg(strCamera));                // 20261031 ZJH 提示先去设备窗口把它加进方案
    }
    const bool bInt = bLive && fi.strType.compare(QLatin1String("int"), Qt::CaseInsensitive) == 0;   // 20261026 ZJH 评审 N4：整型节点按整数交（不交「3.0」）
    // 20261026 ZJH 值都填好了才接信号（填值不算用户改）。评审 I2：改值先记下、停手 0.3 s 再交；换了参数先把上一个交掉
    connect(pSpin, &QDoubleSpinBox::valueChanged, this, [this, strCamera, strKey, nDecimals, bInt](double d) {
        if (m_pending.bValid && (m_pending.strCamera != strCamera || m_pending.strKey != strKey)) flushPending();   // 20261026 ZJH 换了参数
        m_pending.bValid = true;            // 20261026 ZJH 记下这一下
        m_pending.strCamera = strCamera;    // 20261031 ZJH 记下是哪台相机
        m_pending.strKey = strKey;          // 20261031 ZJH 记下是哪个参数
        m_pending.strValue = bInt ? QString::number(qRound64(d)) : QString::number(d, 'f', nDecimals);   // 20261026 ZJH 文本
        m_pTimer->start();                  // 20261026 ZJH 重新计时
    });
    connect(pSpin, &QDoubleSpinBox::editingFinished, this, &SourceCameraPanel::flushPending);   // 20261026 ZJH 回车 / 离开：当场交
    return pSpin;   // 20261026 ZJH 交回
}

// 20261104 ZJH P3a（原型「曝光滑条」「增益滑条」）：与数值框联动的滑条——拖滑条改数值框（同一停手 0.3 s 再交），松手当场交；
// 数值框改了滑条跟着走（挡着信号，不回头改数值框）。能不能拖跟数值框一样（相机读不回 / 只读 / 没权限都灰）
QSlider* SourceCameraPanel::makeFeatureSlider(QDoubleSpinBox* pSpin, const QString& strObjName, bool bLog, QWidget* pParent) {
    auto* pSlider = new QSlider(Qt::Horizontal, pParent);   // 20261104 ZJH 横向滑条
    pSlider->setObjectName(strObjName);                     // 20261104 ZJH 用例按名字找
    pSlider->setRange(0, kSliderSteps);                     // 20261104 ZJH 0..格数
    pSlider->setMinimumWidth(kSliderMinWidth);              // 20261104 ZJH 最窄
    pSlider->setFocusPolicy(Qt::NoFocus);                   // 20261104 ZJH 不收键盘（方向键改的是数值框）
    pSlider->installEventFilter(new WheelGuard(pSlider));   // 20261104 ZJH 鼠标路过不拨值（滚轮让给外层）
    pSlider->setEnabled(pSpin->isEnabled());                // 20261104 ZJH 同数值框
    pSlider->setToolTip(pSpin->toolTip());                  // 20261104 ZJH 灰着的原因同数值框
    const double dMin = pSpin->minimum();                   // 20261104 ZJH 相机给的下限
    const double dMax = pSpin->maximum();                   // 20261104 ZJH 相机给的上限
    const bool bLogNow = bLog && dMin > 0.0 && dMax / dMin > kLogRatio;   // 20261104 ZJH 能按对数走（下限为正、差得够多）
    pSlider->setValue(sliderPosOf(pSpin->value(), dMin, dMax, bLogNow));   // 20261104 ZJH 摆到此刻的值（还没接信号）
    // 20261104 ZJH 拖滑条：改数值框（数值框的改值信号记停手、重新计时）
    connect(pSlider, &QSlider::valueChanged, pSpin, [pSpin, dMin, dMax, bLogNow](int nPos) { pSpin->setValue(sliderValueOf(nPos, dMin, dMax, bLogNow)); });
    connect(pSlider, &QSlider::sliderReleased, this, &SourceCameraPanel::flushPending);   // 20261104 ZJH 松手：当场交
    // 20261104 ZJH 数值框改了（箭头 / 手输 / 撤销重摆）：滑条跟着走，挡着信号免得回头改数值框
    connect(pSpin, &QDoubleSpinBox::valueChanged, pSlider, [pSlider, dMin, dMax, bLogNow](double d) {
        const QSignalBlocker block(pSlider);                       // 20261104 ZJH 不发 valueChanged
        pSlider->setValue(sliderPosOf(d, dMin, dMax, bLogNow));    // 20261104 ZJH 跟着走
    });
    return pSlider;   // 20261104 ZJH 交回
}

// 20261104 ZJH P3a：一张卡——名字（辅助字号）+ 小标「方案 / 配方」在上，本体（同工作区卡片那一款描边框）在下；进卡片行、记进卡表
QWidget* SourceCameraPanel::newCard(const QString& strKey, const QString& strTitle, WsScope eScope, QWidget** ppBody) {
    auto* pBox = new QWidget(m_pRows);                        // 20261104 ZJH 卡
    pBox->setObjectName(QStringLiteral("srcCard:") + strKey); // 20261104 ZJH 用例按名字找
    auto* pV = new QVBoxLayout(pBox);                         // 20261104 ZJH 名字在上、本体在下
    pV->setContentsMargins(0, 0, 0, 0);                       // 20261104 ZJH 不留边
    pV->setSpacing(0);                                        // 20261104 ZJH 不留缝（同工作区卡片）
    auto* pHead = new QWidget(pBox);                          // 20261104 ZJH 名字一行
    auto* pHeadL = new QHBoxLayout(pHead);                    // 20261104 ZJH 名字 + 小标横排
    pHeadL->setContentsMargins(0, 0, 0, 0);                   // 20261104 ZJH 不留边
    pHeadL->setSpacing(uiTokens().nSpace1);                   // 20261104 ZJH 名字与小标之间 4
    auto* pName = new QLabel(strTitle, pHead);                // 20261104 ZJH 名字
    pName->setObjectName(QStringLiteral("srcCardName"));      // 20261104 ZJH 用例按名字找
    applyFontRole(pName, FontRole::Caption);                  // 20261104 ZJH 辅助字号（同工作区卡片名）
    pHeadL->addWidget(pName);                                 // 20261104 ZJH 名字
    if (eScope != WsScope::None && m_model.bScopeTags) {      // 20261104 ZJH 分层方案：名字右边小标（同工作区卡片的那一款、同一个翻译）
        const bool bSolution = eScope == WsScope::Solution;   // 20261104 ZJH 随方案还是随配方
        auto* pTag = new QLabel(bSolution ? QCoreApplication::translate("quartz::ui::ToolWorkspace", "方案") : QCoreApplication::translate("quartz::ui::ToolWorkspace", "配方"), pHead);
        pTag->setObjectName(QStringLiteral("wsScopeTag"));    // 20261104 ZJH 同工作区小标的名字（用例按它找）
        pTag->setProperty("scope", bSolution ? QStringLiteral("solution") : QStringLiteral("recipe"));   // i18n: skip（属性值）
        const ThemeTokens& tk = Theme::instance().tokens();   // 20261104 ZJH 当前主题令牌
        const QColor color = bSolution ? tk.colorScopeSolution : tk.colorScopeRecipe;   // 20261104 ZJH 字与描边同色
        pTag->setStyleSheet(QStringLiteral("color:%1;border:1px solid %1;border-radius:%2px;padding:0px 3px;").arg(color.name()).arg(tk.nRadiusSm));   // i18n: skip（样式）
        applyFontRole(pTag, FontRole::Caption);               // 20261104 ZJH 辅助字号
        // 20261104 ZJH 悬停说清这一层（同工作区小标的两句，同一个翻译）
        pTag->setToolTip(bSolution ? QCoreApplication::translate("quartz::ui::ToolWorkspace", "属于方案：所有配方共用——改了就是所有尺寸一起改（工具之间的连线都在这一层）")
                                   : QCoreApplication::translate("quartz::ui::ToolWorkspace", "随配方：每个尺寸一份，换型自动换"));
        pHeadL->addWidget(pTag);                              // 20261104 ZJH 小标
    }
    pHeadL->addStretch(1);                                    // 20261104 ZJH 靠左
    pV->addWidget(pHead);                                     // 20261104 ZJH 名字一行在上
    auto* pBody = new QFrame(pBox);                           // 20261104 ZJH 本体
    pBody->setObjectName(QStringLiteral("wsTabBody"));        // 20261104 ZJH 工具面板样式表按这个名字画描边框（同通用卡片）
    auto* pBodyL = new QHBoxLayout(pBody);                    // 20261104 ZJH 本体里横排控件
    pBodyL->setContentsMargins(uiTokens().nSpace2, uiTokens().nSpace1, uiTokens().nSpace2, uiTokens().nSpace1);   // 20261104 ZJH 左右 8、上下 4
    pBodyL->setSpacing(uiTokens().nSpace1);                   // 20261104 ZJH 控件之间 4
    pV->addWidget(pBody);                                     // 20261104 ZJH 本体在下
    m_pCardsL->addWidget(pBox);                               // 20261104 ZJH 进卡片行
    m_mapCards.insert(strKey, pBox);                          // 20261104 ZJH 记下
    m_lstCardKeys << strKey;                                  // 20261104 ZJH 顺序
    if (ppBody) *ppBody = pBody;                              // 20261104 ZJH 本体交出去（往里摆控件）
    return pBox;                                              // 20261104 ZJH 卡交回
}

// 20261104 ZJH P3a：卡灰掉——卡本身不灰（悬停照样弹），里面能点的控件都灰；卡、本体、控件都挂同一句原因
void SourceCameraPanel::setCardOff(QWidget* pCard, const QString& strWhy) {
    if (!pCard) return;                       // 20261104 ZJH 没有这张卡
    pCard->setProperty("off", true);          // 20261104 ZJH 记下（用例看）
    pCard->setToolTip(strWhy);                // 20261104 ZJH 卡上悬停说为什么
    for (QWidget* w : pCard->findChildren<QWidget*>()) {   // 20261104 ZJH 卡里的部件
        w->setToolTip(strWhy);                             // 20261104 ZJH 指到哪里都说同一句（灰着的控件也弹悬停）
        // 20261104 ZJH 能点的控件灰掉（标签、框只是摆设）
        if (qobject_cast<QAbstractButton*>(w) || qobject_cast<QComboBox*>(w) || qobject_cast<QAbstractSpinBox*>(w) || qobject_cast<QSlider*>(w)) w->setEnabled(false);
        if (auto* pEdit = qobject_cast<QLineEdit*>(w)) pEdit->setReadOnly(true);   // 20261104 ZJH P3 评审第 3 条：路径框只读（锁了 / 没权限：还能看、能复制，不能改）
    }
}

// 20261104 ZJH P3a：模型里这一格（来源 / 图片路径 / 转灰度）
const WsParamTab* SourceCameraPanel::tabOf(const QString& strKey) const {
    for (const WsParamTab& t : m_model.vecTabs) {
        if (t.strKey == strKey) return &t;   // 20261104 ZJH 就是它
    }
    return nullptr;   // 20261104 ZJH 没有（路径卡只在文件 / 文件夹时有）
}

// 20261031 ZJH 按编辑器给的一份重摆整页（20261104 ZJH P3a：记下来，换相机时按它重摆）
void SourceCameraPanel::setModel(const Model& model, const vision::Solution& sol, const SourceCameraHooks& hooks) {
    // 20261026 ZJH 停手中的先交掉（换工位 / 重摆不丢那一下）。20261104 ZJH P3 评审第 1 条：这里只交曝光 / 增益——路径框改过没交的不在这里交
    //（setModel 多半正处在编辑器刷新里，这里再写参会嵌套刷新、拿旧模型盖掉新的）：由下面重摆那一头挡住它藏起时那一次，延后补交
    flushFeature();
    const bool bSameStation = model.strStation == m_model.strStation;               // 20261104 ZJH 还是这个工位
    const bool bSameNode = bSameStation && model.strNode == m_model.strNode;        // 20261104 ZJH 还是这个图像源
    const QStringList lstOld = m_model.lstCameras;                                  // 20261104 ZJH 上一份的相机表（看有没有刚加的）
    m_model = model;                   // 20261104 ZJH 记下
    m_hooks = hooks;                   // 20261104 ZJH 读相机的钩子
    m_strStation = model.strStation;   // 20261026 ZJH 「去标定…」带出去的工位
    m_mapPlanFeature.clear();          // 20261104 ZJH 方案值重记
    m_setInPlan.clear();               // 20261104 ZJH 方案相机段重记
    for (const QString& strCam : model.lstCameras) {   // 20261104 ZJH 逐台
        for (const QString& strKey : {QStringLiteral("ExposureTime"), QStringLiteral("Gain")}) {   // 20261104 ZJH 曝光、增益
            m_mapPlanFeature.insert(strCam + QLatin1Char('/') + strKey, solutionCameraFeature(sol, strCam, strKey));   // 20261104 ZJH 方案里的值
        }
        if (sol.cameras.contains(strCam)) m_setInPlan.insert(strCam);   // 20261104 ZJH 方案相机段里有
    }
    // 20261104 ZJH 「相机」卡指着哪台：同一工位刚多出一台（加相机 / 接新相机）指新的那台（马上能调它的曝光）；
    // 换了图像源 / 原来那台没了指这个图像源读的那台；其余留着人选的
    QString strAdded;   // 20261104 ZJH 刚多出来的那台
    for (const QString& strCam : model.lstCameras) {
        if (!lstOld.contains(strCam)) strAdded = strCam;   // 20261104 ZJH 上一份没有
    }
    if (bSameStation && !lstOld.isEmpty() && !strAdded.isEmpty()) m_strChosen = strAdded;   // 20261104 ZJH 刚加的
    else if (!bSameNode || !model.lstCameras.contains(m_strChosen)) {                       // 20261104 ZJH 换了图像源 / 那台没了
        m_strChosen = model.lstCameras.contains(model.strReadCamera) ? model.strReadCamera : model.lstCameras.value(0);   // 20261104 ZJH 它读的那台（没有 = 第一台）
    }
    rebuild();   // 20261104 ZJH 重摆
}

// 20261104 ZJH P3a：选了「相机」下拉里的一台：先把停手中的交掉（那是上一台的），再按新的一台重摆曝光 / 增益
bool SourceCameraPanel::chooseCamera(const QString& strCamera) {
    if (!m_model.lstCameras.contains(strCamera)) return false;   // 20261104 ZJH 不在工位相机里
    if (strCamera == m_strChosen) return true;                   // 20261104 ZJH 就是它：不动
    flushPending();                                              // 20261104 ZJH 上一台停手中的先交（20261104 ZJH P3 评审第 1 条：路径框打了字没回车的也先交，自成一步）
    m_strChosen = strCamera;                                     // 20261104 ZJH 换上
    rebuild();                                                   // 20261104 ZJH 重摆（旧卡排着删：可能正在下拉自己的信号里）
    return true;                                                 // 20261104 ZJH 换了
}

// 20261104 ZJH P3a：按记下的模型重摆全部卡（整块换掉旧容器：可能正是旧卡里某个控件的信号走到这里，同步删会删在它自己的信号里——延后删）
void SourceCameraPanel::rebuild() {
    // 20261104 ZJH P3 评审第 1 条：正在重摆——这期间谁来交路径都不交（嵌套重摆会把卡建两遍、m_mapCards 只记外层）；出这个函数自动放下
    struct RebuildGuard {
        bool& bFlag;                                 // 20261104 ZJH 闸
        explicit RebuildGuard(bool& b) : bFlag(b) { bFlag = true; }   // 20261104 ZJH 进：合上
        ~RebuildGuard() { bFlag = false; }           // 20261104 ZJH 出（含中途 return）：放下
    } guard(m_bRebuilding);
    // 20261104 ZJH 旧路径框打了字没交（焦点还在里面、没回车）：挡住它下面藏起时失焦那一次交（那一次会嵌套写参、嵌套重摆），值推到下一拍补交（自成一步）
    if (m_pPathEdit) {
        if (m_pPathEdit->isModified()) {
            const QString strNode = m_strPathNode;      // 20261104 ZJH 它属于哪个图像源
            const QString strStation = m_strPathStation;   // 20261104 ZJH P4 评审修复第 3 条：它属于哪个工位（此刻 m_model 可能已是新工位的）
            const QString strText = m_pPathEdit->text();   // 20261104 ZJH 打的字
            m_pPathEdit->setModified(false);            // 20261104 ZJH 记账清掉（下面补交）
            // 20261104 ZJH 下一拍补交（同回车那一条写路）。20261104 ZJH P4 评审修复第 3 条：编辑器按节点名写此刻打开的工位——到点时卡片已不在那个工位 / 图像源
            //（远程换型、不抢焦点的入口切了工位、选了别的节点）就丢掉，不写进新工位的同名图像源。换工位之前编辑器先 flushPending，正常换走的走不到这里
            QTimer::singleShot(0, this, [this, strStation, strNode, strText] {
                if (m_model.strStation != strStation || m_model.strNode != strNode) return;   // 20261104 ZJH 已不在那里：丢掉（不写错地方）
                emit paramEdited(strNode, QStringLiteral("imageFile"), strText);   // 20261104 ZJH 还在那里：同回车那一条写路
            });
        }
        m_pPathEdit->blockSignals(true);   // 20261104 ZJH 旧框要被删了：藏起失焦的 editingFinished 不再发
    }
    m_pPathEdit = nullptr;   // 20261104 ZJH 这一轮的路径框下面再记
    QWidget* pOld = m_pRows;           // 20261026 ZJH 旧的一批
    m_pRows = new QWidget(this);       // 20261026 ZJH 新的一批
    m_pCardsL = new WrapLayout(m_pRows, uiTokens().nSpace2, uiTokens().nSpace1);   // 20261104 ZJH 换行排布（同构造）
    m_pCardsL->setContentsMargins(0, 0, 0, 0);  // 20261031 ZJH 贴边
    if (auto* pL = qobject_cast<QVBoxLayout*>(layout())) pL->insertWidget(0, m_pRows);   // 20261026 ZJH 摆在页脚上面
    // 20261031 ZJH 有旧的一批：藏起、摘下、延后删
    if (pOld) {
        pOld->hide();               // 20261026 ZJH 先藏
        pOld->setParent(nullptr);   // 20261026 ZJH 摘下来：延后删之前它不再算本页的孩子（找控件不会找到旧的一批）
        pOld->deleteLater();        // 20261026 ZJH 回到事件循环再删（可能正是它的信号走到这里）
    }
    m_mapCards.clear();       // 20261104 ZJH 卡表重记
    m_lstCardKeys.clear();    // 20261104 ZJH 顺序重记
    m_pRows->show();          // 20261104 ZJH 当场露（加进已显示的父部件时 Qt 是排队显示的，量高度、用例看那一刻要露着）
    if (m_model.strStation.isEmpty()) return;   // 20261026 ZJH 评审 N2：没打开工位——什么都不画
    const bool bNode = !m_model.strNode.isEmpty();   // 20261104 ZJH 选中了图像源
    const QString strSrc = m_model.strSource;        // 20261104 ZJH 它的来源
    const bool bFile = strSrc == QLatin1String("file");       // 20261104 ZJH 单张图片
    const bool bFolder = strSrc == QLatin1String("folder");   // 20261104 ZJH 图片文件夹
    // 20261104 ZJH 相机那几张起不起作用：选了图像源看它的来源（与 frameSourceOf 同口径：只有 file / folder 不读相机）；没选看工位有没有相机
    const bool bCam = bNode ? !(bFile || bFolder) : !m_model.lstCameras.isEmpty();
    QString strOffWhy;   // 20261104 ZJH 灰着的原因
    if (bFolder) strOffWhy = tr("来源是图片文件夹：相机、曝光、增益只对相机采集有效（图像来源改成「相机采集」才起作用）");   // 20261104 ZJH 文件夹
    else if (bFile) strOffWhy = tr("来源是单张图片：相机、曝光、增益只对相机采集有效（图像来源改成「相机采集」才起作用）");   // 20261104 ZJH 单张
    else if (!bCam) strOffWhy = tr("这个工位没接相机：相机、曝光、增益先不起作用");   // 20261104 ZJH 没选图像源、工位读文件
    const WsScope eSol = WsScope::Solution;   // 20261104 ZJH 相机参数、触发、相机表都存在方案（流程层：所有配方共用）
    // 20261104 ZJH P3 评审第 3 条（原相机区 bEditSource / setLockedSources 的语义搬回来）：来源 / 图片路径 / 转灰度是图像源的参数——
    // 没有改参数权限（或不在调机态）、或这个键锁了：那张卡灰掉，悬停说为什么（空 = 能改）
    const auto fnParamOffWhy = [this](const QString& strKey) -> QString {
        if (!m_model.bEditParams) return m_model.strNoParamsWhy;   // 20261104 ZJH 没权限 / 生产态（原因由编辑器给）
        return m_model.mapLockedWhy.value(strKey);                 // 20261104 ZJH 锁了：原因；没锁：空
    };
    // 20261104 ZJH 灰掉那张卡（没权限时原因可能是空的：也灰）
    const auto fnOffIfBlocked = [this, &fnParamOffWhy](QWidget* pCard, const QString& strKey) {
        if (m_model.bEditParams && !m_model.mapLockedWhy.contains(strKey)) return;   // 20261104 ZJH 能改：不动
        setCardOff(pCard, fnParamOffWhy(strKey));                                   // 20261104 ZJH 灰掉、悬停说为什么
    };
    // ---- 20261104 ZJH ① 图像来源三段（相机采集 / 单张图片 / 图片文件夹；字是规格里的，按界面语言）----
    if (const WsParamTab* pTab = tabOf(QStringLiteral("source")); pTab && bNode) {
        QWidget* pBody = nullptr;   // 20261104 ZJH 本体
        QWidget* pCard = newCard(QStringLiteral("source"), trTool(pTab->strLabel), pTab->eScope, &pBody);   // 20261104 ZJH 卡
        auto* pGroup = new QButtonGroup(pBody);   // 20261104 ZJH 三段互斥
        for (qsizetype i = 0; i < pTab->lstEnumValues.size(); ++i) {   // 20261104 ZJH 逐段
            const QString strValue = pTab->lstEnumValues.at(i);        // 20261104 ZJH 取值（英文键）
            const QString strText = i < pTab->lstEnumTexts.size() ? pTab->lstEnumTexts.at(i) : strValue;   // 20261104 ZJH 字（插件原文）
            auto* pBtn = new QToolButton(pBody);                       // 20261104 ZJH 一段
            pBtn->setObjectName(QStringLiteral("srcSource:") + strValue);   // 20261104 ZJH 用例按名字找
            pBtn->setText(trTool(strText));                            // 20261104 ZJH 界面语言
            pBtn->setCheckable(true);                                  // 20261104 ZJH 按下 = 此刻的
            pBtn->setChecked(strValue == pTab->varValue.toString());   // 20261104 ZJH 此刻的那一段按下
            pBtn->setFocusPolicy(Qt::NoFocus);                         // 20261104 ZJH 不收键盘
            pGroup->addButton(pBtn);                                   // 20261104 ZJH 进互斥组
            static_cast<QHBoxLayout*>(pBody->layout())->addWidget(pBtn);   // 20261104 ZJH 横排
            const QVariant varRaw = i < pTab->lstEnumRaw.size() ? pTab->lstEnumRaw.at(i) : QVariant(strValue);   // 20261104 ZJH 规格原值（写回用它）
            const QString strNode = m_model.strNode;                   // 20261104 ZJH 点的时候的图像源
            const QString strNow = pTab->varValue.toString();          // 20261104 ZJH 此刻的值
            // 20261104 ZJH 人点了另一段：交编辑器（同工作区下拉卡那一条写路）
            connect(pBtn, &QToolButton::clicked, this, [this, strNode, strValue, strNow, varRaw] {
                flushPending();                    // 20261104 ZJH P3 评审第 1 条：路径框打了字没回车的先交（自成一步，在来源这一步前面）
                if (strValue != strNow) emit paramEdited(strNode, QStringLiteral("source"), varRaw);   // 20261104 ZJH 点的就是此刻的：不写
                resyncChoices();                   // 20261104 ZJH P3 评审第 3 条：编辑器拒了（模型没重给）——按下那段摆回模型的值
            });
        }
        pCard->setToolTip(pTab->strHover);   // 20261104 ZJH 悬停：规格说明（三种来源各取什么图）
        fnOffIfBlocked(pCard, QStringLiteral("source"));   // 20261104 ZJH P3 评审第 3 条：没权限 / 锁了灰掉
    }
    // ---- 20261104 ZJH ② 图片路径（文件 / 文件夹时才有这一格）：框里手输回车交，或点按钮选（单张选文件、文件夹选目录，同属性表口径）----
    if (const WsParamTab* pTab = tabOf(QStringLiteral("imageFile")); pTab && bNode) {
        QWidget* pBody = nullptr;   // 20261104 ZJH 本体
        QWidget* pCard = newCard(QStringLiteral("imageFile"), trTool(pTab->strLabel), pTab->eScope, &pBody);   // 20261104 ZJH 卡
        auto* pEdit = new QLineEdit(pTab->varValue.toString(), pBody);   // 20261104 ZJH 路径框
        pEdit->setObjectName(QStringLiteral("srcPath"));                 // 20261104 ZJH 用例按名字找
        pEdit->setMinimumWidth(fontMetrics().horizontalAdvance(QStringLiteral("C:/0000000000/0000000000")));   // i18n: skip（量宽：一段典型路径放得下）
        pEdit->setToolTip(pTab->varValue.toString());                    // 20261104 ZJH 悬停看完整路径
        pEdit->setCursorPosition(0);                                     // 20261104 ZJH 从头看
        static_cast<QHBoxLayout*>(pBody->layout())->addWidget(pEdit, 1);  // 20261104 ZJH 框吃满
        m_pPathEdit = pEdit;                                             // 20261104 ZJH P3 评审第 1 条：记下这一轮的路径框（动作入口先交它）
        m_strPathNode = m_model.strNode;                                 // 20261104 ZJH 它属于哪个图像源
        m_strPathStation = m_model.strStation;                           // 20261104 ZJH P4 评审修复第 3 条：它属于哪个工位
        // 20261104 ZJH 回车 / 离开：改过才交（回车之后失焦还会再来一次）。20261104 ZJH P3 评审第 1 条：走 commitPath——正在重摆时不交（重摆那一头延后补交）
        connect(pEdit, &QLineEdit::editingFinished, this, [this] { commitPath(); });
        auto* pPick = new QToolButton(pBody);                            // 20261104 ZJH 选文件 / 选目录
        pPick->setObjectName(QStringLiteral("srcPathPick"));             // 20261104 ZJH 用例按名字找
        pPick->setIcon(themedIcon(QString::fromLatin1(pTab->bFolder ? icons::kFolderOpen : icons::kFile)));   // 20261104 ZJH 目录 / 文件图标
        pPick->setToolTip(pTab->bFolder ? tr("选目录") : tr("选文件"));  // 20261104 ZJH 悬停说做什么
        pPick->setAccessibleName(pPick->toolTip());                      // 20261104 ZJH 只有图标：读屏同悬停
        pPick->setAutoRaise(true);                                       // 20261104 ZJH 扁平
        static_cast<QHBoxLayout*>(pBody->layout())->addWidget(pPick);    // 20261104 ZJH 框右边
        connect(pPick, &QToolButton::clicked, this, &SourceCameraPanel::pickPath);   // 20261104 ZJH 点了弹选择框（推到下一拍）
        pCard->setToolTip(pTab->strHover);                               // 20261104 ZJH 悬停：规格说明
        fnOffIfBlocked(pCard, QStringLiteral("imageFile"));              // 20261104 ZJH P3 评审第 3 条：没权限 / 锁了灰掉（框只读、按钮灰）
    }
    // ---- 20261104 ZJH ③ 相机：下拉切换下面曝光 / 增益改的是哪台；旁边「加一台相机」与这台的「移除」（主帧那台不在这里移）----
    {
        QWidget* pBody = nullptr;   // 20261104 ZJH 本体
        QWidget* pCard = newCard(QStringLiteral("camera"), tr("相机"), eSol, &pBody);   // 20261104 ZJH 卡
        auto* pBodyL = static_cast<QHBoxLayout*>(pBody->layout());                      // 20261104 ZJH 本体横排
        auto* pCombo = new QComboBox(pBody);                     // 20261104 ZJH 工位相机
        pCombo->setObjectName(QStringLiteral("srcCamera"));      // 20261104 ZJH 用例按名字找
        pCombo->setFocusPolicy(Qt::NoFocus);                     // 20261104 ZJH 同触发下拉：方向键 / 首字母不改
        pCombo->installEventFilter(new WheelGuard(pCombo));      // 20261104 ZJH 滚轮让给外层
        for (int i = 0; i < m_model.lstCameras.size(); ++i) {    // 20261104 ZJH 逐台
            const QString& strCam = m_model.lstCameras.at(i);    // 20261104 ZJH 这台
            // 20261104 ZJH 多相机时标出主帧那台（同原来相机区的行名）
            pCombo->addItem((i == 0 && m_model.lstCameras.size() > 1) ? tr("%1（主）").arg(strCam) : strCam, strCam);
        }
        pCombo->setCurrentIndex(pCombo->findData(m_strChosen));  // 20261104 ZJH 指着此刻的那台（还没接信号）
        pCombo->setEnabled(m_model.lstCameras.size() > 1);       // 20261104 ZJH 一台就不用切
        pCombo->setToolTip(tr("曝光、增益改的是这台；这个图像源读哪台在右栏「图像源读」里改"));   // 20261104 ZJH 说清这个下拉管什么
        // 20261104 ZJH 人在展开的列表里选了一台（程序化改不发）
        connect(pCombo, qOverload<int>(&QComboBox::activated), this, [this, pCombo](int nIndex) { chooseCamera(pCombo->itemData(nIndex).toString()); });
        pBodyL->addWidget(pCombo, 1);                            // 20261104 ZJH 下拉吃满
        if (!m_model.lstCameras.isEmpty()) {   // 20261103 ZJH 相机来源的工位：「加一台相机」（读文件的工位没有相机表）
            auto* pAdd = new QPushButton(tr("加一台相机"), pBody);   // 20261103 ZJH 加相机
            pAdd->setIcon(themedIcon(QString::fromLatin1(icons::kAdd)));   // 20261103 ZJH 加号图标（P3-b：不在文字里放「＋」）
            pAdd->setObjectName(QStringLiteral("srcCamAdd"));             // 20261103 ZJH 用例按名字找
            pAdd->setEnabled(m_model.bEditCameras);                        // 20261103 ZJH 调机态 + 改流程权限 + 本机检测工位
            // 20261103 ZJH 悬停：能加时说加了是什么样，不能加时说为什么
            pAdd->setToolTip(m_model.bEditCameras ? tr("给这个工位再加一台相机（先记成模拟相机，在顶栏「设备」里接真相机）；一次触发每台各拍一张。"
                                                       "要让工具读它：工具库里再加一个图像源（自动读空着的那台），或在右栏「图像源读」里选")
                                                  : m_model.strNoCamerasWhy);
            const QString strSt = m_model.strStation;   // 20261103 ZJH 按下时的工位
            // 20261103 ZJH 交编辑器（20261104 ZJH P3 评审第 1 条：路径框打了字没回车的先交，自成一步）
            connect(pAdd, &QPushButton::clicked, this, [this, strSt] {
                flushPending();                      // 20261104 ZJH 先交路径
                emit addCameraRequested(strSt);      // 20261104 ZJH 再加相机
            });
            pBodyL->addWidget(pAdd);                    // 20261104 ZJH 下拉右边
        }
        const int nChosen = static_cast<int>(m_model.lstCameras.indexOf(m_strChosen));   // 20261104 ZJH 指着的那台是第几台
        if (nChosen > 0) {   // 20261103 ZJH 第二台起才有「移除」（主帧那台不在这里移：别的图像源空参数都读它）
            QStringList lstReaders;   // 20261103 ZJH 在读这台的图像源
            for (const auto& src : m_model.vecSources) {   // 20261103 ZJH 逐个图像源
                if (src.second == m_strChosen) lstReaders << src.first;   // 20261103 ZJH 明写读它的
            }
            auto* pRemove = new QPushButton(tr("移除"), pBody);         // 20261103 ZJH 移除这台
            pRemove->setObjectName(QStringLiteral("srcCamRemove:") + m_strChosen);   // 20261103 ZJH 用例按名字找
            pRemove->setEnabled(m_model.bEditCameras && lstReaders.isEmpty());   // 20261103 ZJH 能改相机表、且没有图像源在读它
            if (!m_model.bEditCameras) pRemove->setToolTip(m_model.strNoCamerasWhy);   // 20261103 ZJH 不能改：说为什么
            // 20261103 ZJH 有图像源在读：点名，先改读别的或删掉它
            else if (!lstReaders.isEmpty()) pRemove->setToolTip(tr("图像源「%1」在读它：先在右栏「图像源读」里把它改读别的相机，或者删掉那个图像源").arg(lstReaders.join(tr("、"))));
            else pRemove->setToolTip(tr("把 %1 从这个工位拿掉（一次触发不再拍它；方案里的相机参数留着，顶栏「设备」里还看得见）").arg(m_strChosen));   // 20261103 ZJH 说清拿掉的是什么
            const QString strSt = m_model.strStation;   // 20261103 ZJH 按下时的工位
            const QString strCam = m_strChosen;         // 20261104 ZJH 按下时指着的那台
            // 20261103 ZJH 交编辑器（20261104 ZJH P3 评审第 1 条：路径框打了字没回车的先交）
            connect(pRemove, &QPushButton::clicked, this, [this, strSt, strCam] {
                flushPending();                              // 20261104 ZJH 先交路径
                emit removeCameraRequested(strSt, strCam);   // 20261104 ZJH 再移除
            });
            pBodyL->addWidget(pRemove);                 // 20261104 ZJH 最右
        }
        if (!bCam) setCardOff(pCard, strOffWhy);        // 20261104 ZJH 来源不是相机：灰掉、说为什么
    }
    // ---- 20261104 ZJH ④⑤ 曝光、增益（指着的那台；滑条 + 数值框，改了就生效）----
    for (const bool bExposure : {true, false}) {
        const QString strKey = bExposure ? QStringLiteral("ExposureTime") : QStringLiteral("Gain");   // 20261104 ZJH 相机参数键
        const QString strCardKey = bExposure ? QStringLiteral("exposure") : QStringLiteral("gain");   // 20261104 ZJH 卡的键
        const QString strLabel = bExposure ? tr("曝光") : tr("增益");                                  // 20261104 ZJH 名字
        // 20261104 ZJH 多相机时名字带上是哪台（下拉换了台，名字跟着换）
        const QString strTitle = (m_model.lstCameras.size() > 1 && !m_strChosen.isEmpty()) ? tr("%1 · %2").arg(strLabel, m_strChosen) : strLabel;
        QWidget* pBody = nullptr;   // 20261104 ZJH 本体
        QWidget* pCard = newCard(strCardKey, strTitle, eSol, &pBody);   // 20261104 ZJH 卡
        auto* pBodyL = static_cast<QHBoxLayout*>(pBody->layout());      // 20261104 ZJH 本体横排
        if (m_strChosen.isEmpty()) {   // 20261104 ZJH 工位没有相机（读文件）：只摆一个横线
            pBodyL->addWidget(new QLabel(QStringLiteral("—"), pBody));   // i18n: skip（占位横线）——20261104 ZJH 没有值
        } else {
            QDoubleSpinBox* pSpin = bExposure ? makeFeatureSpin(m_strChosen, strKey, QStringLiteral("srcExposure:"), 0, tr(" µs"), m_model.bEditCamera, pBody)
                                              : makeFeatureSpin(m_strChosen, strKey, QStringLiteral("srcGain:"), 1, tr(" dB"), m_model.bEditCamera, pBody);   // 20261104 ZJH 数值框
            QSlider* pSlider = makeFeatureSlider(pSpin, (bExposure ? QStringLiteral("srcExposureSlider:") : QStringLiteral("srcGainSlider:")) + m_strChosen, bExposure, pBody);   // 20261104 ZJH 滑条
            pBodyL->addWidget(pSlider, 1);   // 20261104 ZJH 滑条吃满
            pBodyL->addWidget(pSpin);        // 20261104 ZJH 数值框在右（原型：滑条 + 值）
        }
        if (!bCam) setCardOff(pCard, strOffWhy);   // 20261104 ZJH 来源不是相机：灰掉、说为什么
    }
    // ---- 20261104 ZJH ⑥ 触发三段（连续 / 软触发 / 硬触发；同设备页 bindingModeChoices 总列的三种；20261103 ZJH 评审 2：通信触发还没接上，选了一定被拒，不列）；
    // 此刻是 IO / 通信的另列一段（按下着、能改走）；硬触发同步的另列一段、整张只读（装配向导里配）。选了交编辑器（组合根写方案、重装、一步撤销）----
    {
        using M = vision::TriggerMode;   // 20261103 ZJH 简写
        QWidget* pBody = nullptr;        // 20261104 ZJH 本体
        QWidget* pCard = newCard(QStringLiteral("trigger"), tr("触发（工位）"), eSol, &pBody);   // 20261104 ZJH 卡（原型：触发是工位的）
        QList<M> lstModes{M::Continuous, M::Software, M::Hardware};      // 20261103 ZJH 这里能改成的三种
        if (!lstModes.contains(m_model.eTrigger)) lstModes << m_model.eTrigger;   // 20261103 ZJH 此刻是别的（IO / 通信 / 硬同步）：列出来
        const bool bHwSync = m_model.eTrigger == M::HwSync;              // 20261103 ZJH 硬触发同步：只读
        auto* pGroup = new QButtonGroup(pBody);                          // 20261104 ZJH 互斥
        for (M m : lstModes) {   // 20261104 ZJH 逐段
            auto* pBtn = new QToolButton(pBody);                                                  // 20261104 ZJH 一段
            pBtn->setObjectName(QStringLiteral("srcTrigger:") + QString::number(static_cast<int>(m)));   // 20261104 ZJH 用例按名字找（数 = 枚举值）
            pBtn->setText(triggerModeText(m));                                                    // 20261104 ZJH 中文
            pBtn->setCheckable(true);                                                             // 20261104 ZJH 按下 = 此刻的
            pBtn->setChecked(m == m_model.eTrigger);                                              // 20261104 ZJH 此刻的那一段
            pBtn->setFocusPolicy(Qt::NoFocus);                                                    // 20261103 ZJH 评审 1：不收键盘（方向键 / 空格会改触发、整份重装）
            pBtn->setEnabled(m_model.bEditTrigger && !bHwSync);                                   // 20261103 ZJH 能改（调机态 + 权限 + 本机检测工位，且不是硬同步）
            pGroup->addButton(pBtn);                                                              // 20261104 ZJH 进互斥组
            static_cast<QHBoxLayout*>(pBody->layout())->addWidget(pBtn);                          // 20261104 ZJH 横排
            const QString strStation = m_model.strStation;   // 20261103 ZJH 带出去的工位
            const M eNow = m_model.eTrigger;                 // 20261104 ZJH 此刻的
            // 20261104 ZJH 人点了另一段：交编辑器（数据 = 枚举值）
            connect(pBtn, &QToolButton::clicked, this, [this, strStation, m, eNow] {
                flushPending();   // 20261104 ZJH P3 评审第 1 条：路径框打了字没回车的先交（自成一步；触发那一步的改前快照在它之后取）
                if (m != eNow) emit triggerChosen(strStation, static_cast<int>(m));   // 20261104 ZJH 点的就是此刻的：不改
            });
        }
        // 20261104 ZJH 悬停：不能改说原因；硬同步说去哪；能改说三种是什么（来源不是相机时说文件 / 文件夹回放里它们的意思——触发照样起作用，不灰）
        QString strTip = !m_model.bEditTrigger ? m_model.strNoTriggerWhy
                         : bHwSync ? tr("硬触发同步在装配向导「相机同步」里改")
                                   : tr("这个工位怎么出图：连续 = 一直拍；软触发 = 软件 / 单次按钮叫一张；硬触发 = 相机等外部信号。超时在右栏「等帧超时」改；边沿、延时与 IO 触发在顶栏「设备」里改");
        if (!bCam && bNode) strTip += QStringLiteral("\n") + tr("来源是图片：连续 = 按右栏「帧率」逐张回放；软触发 = 叫一次出一张；硬触发要相机等外部信号");   // 20261104 ZJH 读图片时的意思
        pCard->setToolTip(strTip);   // 20261104 ZJH 卡上
        for (QAbstractButton* pBtn : pGroup->buttons()) pBtn->setToolTip(strTip);   // 20261104 ZJH 各段上也是这一句
    }
    // ---- 20261104 ZJH ⑦ 转灰度（开 / 关两段）----
    if (const WsParamTab* pTab = tabOf(QStringLiteral("toGray")); pTab && bNode) {
        QWidget* pBody = nullptr;   // 20261104 ZJH 本体
        QWidget* pCard = newCard(QStringLiteral("toGray"), trTool(pTab->strLabel), pTab->eScope, &pBody);   // 20261104 ZJH 卡
        auto* pGroup = new QButtonGroup(pBody);   // 20261104 ZJH 互斥
        const bool bNow = pTab->varValue.toBool();   // 20261104 ZJH 此刻开着没有
        for (const bool bOn : {true, false}) {   // 20261104 ZJH 开、关两段
            auto* pBtn = new QToolButton(pBody);                                              // 20261104 ZJH 一段
            pBtn->setObjectName(QStringLiteral("srcGray:") + (bOn ? QStringLiteral("1") : QStringLiteral("0")));   // 20261104 ZJH 用例按名字找
            pBtn->setText(bOn ? tr("开") : tr("关"));                                         // 20261104 ZJH 字
            pBtn->setCheckable(true);                                                         // 20261104 ZJH 按下 = 此刻的
            pBtn->setChecked(bOn == bNow);                                                    // 20261104 ZJH 此刻的那一段
            pBtn->setFocusPolicy(Qt::NoFocus);                                                // 20261104 ZJH 不收键盘
            pGroup->addButton(pBtn);                                                          // 20261104 ZJH 进互斥组
            static_cast<QHBoxLayout*>(pBody->layout())->addWidget(pBtn);                      // 20261104 ZJH 横排
            const QString strNode = m_model.strNode;   // 20261104 ZJH 点的时候的图像源
            // 20261104 ZJH 人点了另一段：交编辑器（同工作区开关卡那一条写路）
            connect(pBtn, &QToolButton::clicked, this, [this, strNode, bOn, bNow] {
                flushPending();   // 20261104 ZJH P3 评审第 1 条：路径框打了字没回车的先交（自成一步）
                if (bOn != bNow) emit paramEdited(strNode, QStringLiteral("toGray"), bOn);   // 20261104 ZJH 点的就是此刻的：不写
                resyncChoices();  // 20261104 ZJH P3 评审第 3 条：编辑器拒了（模型没重给）——按下那段摆回模型的值
            });
        }
        pCard->setToolTip(pTab->strHover);   // 20261104 ZJH 悬停：规格说明
        fnOffIfBlocked(pCard, QStringLiteral("toGray"));   // 20261104 ZJH P3 评审第 3 条：没权限 / 锁了灰掉
    }
    // ---- 20261104 ZJH ⑧ 像素当量：工位一份（工位标定文件的 mm/px），只读 +「去标定…」；评审 N3：配了标定文件却是 0 = 没装载（工位没起来 / 文件坏了）----
    {
        QWidget* pBody = nullptr;   // 20261104 ZJH 本体
        newCard(QStringLiteral("pixel"), tr("像素当量"), WsScope::None, &pBody);   // 20261104 ZJH 卡（标定文件是工位的，不分配方）
        QString strPx;   // 20261026 ZJH 像素当量那一句
        // 20261111 ZJH P4（每台相机各自一份标定）：多相机工位按卡上指着的那台相机取；单相机 / 没给按相机分的表时退回主相机那一份
        const bool bPerCam = m_model.lstCameras.size() > 1 && m_model.mapCamCalib.contains(m_strChosen);
        const Model::CamCalib cc = bPerCam ? m_model.mapCamCalib.value(m_strChosen)
                                           : Model::CamCalib{m_model.dMmPerPixel, m_model.strCalibNote, m_model.bCalibConfigured};
        // 20261031 ZJH 有像素当量：写数值
        if (cc.dMmPerPixel > 0.0) strPx = bPerCam ? tr("%1 mm/px（相机 %2 的标定）").arg(cc.dMmPerPixel, 0, 'g', 6).arg(m_strChosen) : tr("%1 mm/px（工位标定）").arg(cc.dMmPerPixel, 0, 'g', 6);
        // 20261111 ZJH 两层共存：标定在但不可用（映射要重做）时，说的是状态说明，不是「没装载」（那会让人去查文件）
        else if (cc.bConfigured && !cc.strNote.isEmpty()) strPx = tr("标定不可用");
        // 20261031 ZJH 配了标定文件却是 0：没装载
        else if (cc.bConfigured) strPx = tr("标定文件没装载（工位没起来，或文件坏了）");
        else strPx = bPerCam ? tr("这一路（相机 %1）没标定（结果是像素）").arg(m_strChosen) : tr("没标定（结果是像素）");  // 20261031 ZJH 没配标定（P4：多相机说清是哪一路）
        // 20261111 ZJH 状态说明（比例 X ≠ Y 的两个值 / 叠用情况 / 映射要重做）接在后面另起一行
        if (!cc.strNote.isEmpty()) strPx += QLatin1Char('\n') + cc.strNote;
        auto* pPx = new QLabel(strPx, pBody);                // 20261026 ZJH 只读
        pPx->setWordWrap(true);                              // 20261111 ZJH 状态说明可能较长：自动折行
        pPx->setObjectName(QStringLiteral("srcPixelSize"));  // 20261026 ZJH 用例按名字找
        static_cast<QHBoxLayout*>(pBody->layout())->addWidget(pPx, 1);   // 20261104 ZJH 字吃满
        auto* pCalib = new QPushButton(tr("去标定…"), pBody);  // 20261031 ZJH 「去标定」按钮
        pCalib->setObjectName(QStringLiteral("srcCalib"));   // 20261026 ZJH 用例按名字找
        pCalib->setEnabled(m_model.bCanCalib);               // 20261026 ZJH 评审 I5：调机态 + 标定权限（同顶栏「标定」）
        const QString strSt = m_model.strStation;   // 20261026 ZJH 按下时的工位
        const QString strCamNow = m_model.lstCameras.size() > 1 ? m_strChosen : QString();   // 20261111 ZJH P4：多相机工位标卡上指着的那台
        // 20261026 ZJH 交编辑器（组合根再过一遍闸）。20261104 ZJH P3 评审第 1 条：路径框打了字没回车的先交（标定窗开着时它不该悬着）
        connect(pCalib, &QPushButton::clicked, this, [this, strSt, strCamNow] {
            flushPending();                       // 20261104 ZJH 先交路径
            emit calibRequested(strSt, strCamNow);     // 20261104 ZJH 再去标定（20261111 ZJH P4：带上相机）
        });
        static_cast<QHBoxLayout*>(pBody->layout())->addWidget(pCalib);   // 20261104 ZJH 字右边
    }
    // 20261104 ZJH 来源 / 路径 / 转灰度三张卡右键：开放成配方参数（同工作区页签那一份菜单本体与判定）
    for (const QString& strKey : {QStringLiteral("source"), QStringLiteral("imageFile"), QStringLiteral("toGray")}) {
        QWidget* pCard = m_mapCards.value(strKey);   // 20261104 ZJH 这张卡
        if (!pCard) continue;                        // 20261104 ZJH 没有（路径只在文件 / 文件夹时有）
        pCard->setContextMenuPolicy(Qt::CustomContextMenu);   // 20261104 ZJH 接自定义右键
        connect(pCard, &QWidget::customContextMenuRequested, this, [this, pCard, strKey](const QPoint& pt) {
            QMenu menu(this);                            // 20261104 ZJH 栈上菜单
            if (!fillCardMenu(menu, strKey)) return;     // 20261104 ZJH 没菜单：不弹
            menu.exec(pCard->mapToGlobal(pt));           // 20261104 ZJH 在按下处弹
        });
    }
}

// 20261104 ZJH P3a：卡片右键的菜单本体（开放 / 取消开放；与工作区页签同一份菜单项与判定）
bool SourceCameraPanel::fillCardMenu(QMenu& menu, const QString& strKey) {
    const WsParamTab* pTab = tabOf(strKey);                       // 20261104 ZJH 这一格
    if (!pTab || m_model.strNode.isEmpty() || !m_mapCards.value(strKey)) return false;   // 20261104 ZJH 没这张卡
    const QString strNode = m_model.strNode;                      // 20261104 ZJH 工具
    const QString strRef = strKey;                                // 20261104 ZJH 参数键
    addWsExposeActions(menu, this, pTab->strExposed, pTab->strExposed.isEmpty() ? m_model.mapExposeWhy.value(strKey) : QString(), true,
                       [this, strNode, strRef] { emit exposeRequested(strNode, strRef, true); },
                       [this, strNode, strRef] { emit unexposeRequested(strNode, strRef, true); });   // 20261104 ZJH 点了发请求，编辑器起名、分位号、进撤销栈
    return true;   // 20261104 ZJH 有菜单
}

// 20261104 ZJH P3a：路径卡的按钮——推到下一拍再弹（模态框的嵌套事件循环里这张卡可能被重摆删掉）；回来时换了图像源就作废
void SourceCameraPanel::pickPath() {
    const QString strNodeAt = m_model.strNode;   // 20261104 ZJH 点的时候的图像源
    QTimer::singleShot(0, this, [this, strNodeAt] {
        const WsParamTab* pTab = tabOf(QStringLiteral("imageFile"));   // 20261104 ZJH 这一格
        if (!pTab || m_model.strNode != strNodeAt) return;             // 20261104 ZJH 没了 / 换了图像源：作废
        const WsParamTab t = *pTab;                                    // 20261104 ZJH 拷一份（对话框开着时模型可能被重给）
        const QString strOld = t.varValue.toString();                  // 20261104 ZJH 此刻的路径（对话框从它所在的目录开）
        const QString strStart = strOld.isEmpty() ? QString() : (t.bFolder ? strOld : QFileInfo(strOld).absolutePath());   // 20261104 ZJH 起始目录
        const QString strNew = t.bFolder ? QFileDialog::getExistingDirectory(this, trTool(t.strLabel), strStart)
                                         : QFileDialog::getOpenFileName(this, trTool(t.strLabel), strStart, t.strFileFilter);   // 20261104 ZJH 弹框
        if (strNew.isEmpty() || m_model.strNode != strNodeAt) return;  // 20261104 ZJH 取消 / 期间换了图像源：不写
        emit paramEdited(strNodeAt, QStringLiteral("imageFile"), strNew);   // 20261104 ZJH 交编辑器
    });
}

// 20261031 ZJH 设页脚一句，出错时用红字
void SourceCameraPanel::setStatus(const QString& strText, bool bError) {
    m_pLblStatus->setText(strText);   // 20261026 ZJH 这一句
    m_pLblStatus->setVisible(!strText.isEmpty());   // 20261104 ZJH P3a：没话说不占一行
    // 20261026 ZJH 评审 I3：出错标红（取 NG 文字色，同设备窗口的页脚）；其余跟主题
    // 20261028 ZJH P3-e 评审（审核 V18）：登记成跟主题（原来烘死当时的令牌色）
    if (bError) bindThemedColor(m_pLblStatus, &ThemeTokens::colorNgText);
    else clearThemedStyle(m_pLblStatus);   // 20261028 ZJH 没出错：清掉行内样式（回落常规字色）
}

QString SourceCameraPanel::statusText() const { return m_pLblStatus->text(); }   // 20261026 ZJH 页脚此刻

// ---- 20261104 ZJH P3a 用例 ----

QStringList SourceCameraPanel::cardKeys() const { return m_lstCardKeys; }   // 20261104 ZJH 露着的卡（顺序）

QWidget* SourceCameraPanel::card(const QString& strKey) const { return m_mapCards.value(strKey).data(); }   // 20261104 ZJH 某张卡

// 20261104 ZJH 这张卡灰着没有
bool SourceCameraPanel::cardOff(const QString& strKey) const {
    const QWidget* pCard = card(strKey);                      // 20261104 ZJH 这张卡
    return pCard && pCard->property("off").toBool();          // 20261104 ZJH 灰着
}

// 20261104 ZJH 这张卡的悬停
QString SourceCameraPanel::cardTip(const QString& strKey) const {
    const QWidget* pCard = card(strKey);           // 20261104 ZJH 这张卡
    return pCard ? pCard->toolTip() : QString();   // 20261104 ZJH 没有 = 空
}

// 20261104 ZJH 「图像来源」点一段（与人点同一颗按钮）
bool SourceCameraPanel::chooseSource(const QString& strKey) {
    QWidget* pCard = card(QStringLiteral("source"));   // 20261104 ZJH 来源卡
    auto* pBtn = pCard ? pCard->findChild<QToolButton*>(QStringLiteral("srcSource:") + strKey) : nullptr;   // 20261104 ZJH 那一段
    if (!pBtn || !pBtn->isEnabled()) return false;     // 20261104 ZJH 没有 / 灰着
    pBtn->click();                                     // 20261104 ZJH 点
    return true;                                       // 20261104 ZJH 点了
}

// 20261104 ZJH 「触发」点一段
bool SourceCameraPanel::chooseTrigger(vision::TriggerMode mode) {
    QWidget* pCard = card(QStringLiteral("trigger"));   // 20261104 ZJH 触发卡
    auto* pBtn = pCard ? pCard->findChild<QToolButton*>(QStringLiteral("srcTrigger:") + QString::number(static_cast<int>(mode))) : nullptr;   // 20261104 ZJH 那一段
    if (!pBtn || !pBtn->isEnabled()) return false;      // 20261104 ZJH 没有 / 灰着
    pBtn->click();                                      // 20261104 ZJH 点
    return true;                                        // 20261104 ZJH 点了
}

// 20261104 ZJH 「转灰度」点开 / 关
bool SourceCameraPanel::chooseGray(bool bOn) {
    QWidget* pCard = card(QStringLiteral("toGray"));   // 20261104 ZJH 转灰度卡
    auto* pBtn = pCard ? pCard->findChild<QToolButton*>(QStringLiteral("srcGray:") + (bOn ? QStringLiteral("1") : QStringLiteral("0"))) : nullptr;   // 20261104 ZJH 那一段
    if (!pBtn || !pBtn->isEnabled()) return false;     // 20261104 ZJH 没有 / 灰着
    pBtn->click();                                     // 20261104 ZJH 点
    return true;                                       // 20261104 ZJH 点了
}

// 20261104 ZJH 「图片路径」框里填好回车（同人打字：改过才交）
bool SourceCameraPanel::typePath(const QString& strPath) {
    QWidget* pCard = card(QStringLiteral("imageFile"));   // 20261104 ZJH 路径卡
    auto* pEdit = pCard ? pCard->findChild<QLineEdit*>(QStringLiteral("srcPath")) : nullptr;   // 20261104 ZJH 路径框
    if (!pEdit || pEdit->isReadOnly()) return false;   // 20261104 ZJH 没这张卡（20261104 ZJH P3 评审第 3 条：只读——锁了 / 没权限，人也打不进去）
    pEdit->setText(strPath);           // 20261104 ZJH 填字
    pEdit->setModified(true);          // 20261104 ZJH 当作人打过
    emit pEdit->editingFinished();     // 20261104 ZJH 回车
    return true;                       // 20261104 ZJH 交了
}

// 20261104 ZJH 某张卡右键菜单各项的字
QStringList SourceCameraPanel::cardMenuTexts(const QString& strKey) {
    QMenu menu(this);                                 // 20261104 ZJH 栈上菜单（不弹）
    if (!fillCardMenu(menu, strKey)) return {};       // 20261104 ZJH 没菜单
    QStringList lst;                                  // 20261104 ZJH 各项
    for (QAction* pAct : menu.actions()) {
        if (!pAct->isSeparator()) lst << pAct->text();   // 20261104 ZJH 分隔线不算
    }
    return lst;   // 20261104 ZJH 交回
}

// 20261104 ZJH 右键「设为配方参数」（同菜单那一项）
bool SourceCameraPanel::exposeCard(const QString& strKey) {
    QMenu menu(this);                                 // 20261104 ZJH 栈上菜单（不弹）
    if (!fillCardMenu(menu, strKey)) return false;    // 20261104 ZJH 没菜单
    const WsParamTab* pTab = tabOf(strKey);           // 20261104 ZJH 这一格
    if (!pTab || !pTab->strExposed.isEmpty()) return false;   // 20261104 ZJH 已开放：给的是取消
    for (QAction* pAct : menu.actions()) {
        if (pAct->isSeparator() || !pAct->isEnabled()) continue;   // 20261104 ZJH 分隔线 / 灰着的跳过
        pAct->trigger();                                           // 20261104 ZJH 点
        return true;                                               // 20261104 ZJH 点了
    }
    return false;   // 20261104 ZJH 灰着
}

}   // namespace quartz::ui
