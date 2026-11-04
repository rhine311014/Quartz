// 20261104 ZJH P2a 整页右栏上块「参数 · <工具名>」的内容（见头文件）
#include "SideParamPanel.h"
#include "I18n.h"            // 20261104 ZJH trTool：插件给的参数名 / 选项字按界面语言
#include "IconNames.h"       // 20261104 ZJH 图标名（空状态、开放记号、路径按钮）
#include "Icons.h"           // 20261104 ZJH themedIcon
#include "Theme.h"           // 20261104 ZJH 主题令牌（字色、小标色）
#include "ThemedWidgets.h"   // 20261104 ZJH 空状态、行内提示
#include "ToolCatalog.h"     // 20261104 ZJH 工具说明（目录里那句人话）
#include "ToolWorkspace.h"   // 20261104 ZJH 开放判定与开放菜单（与工作区页签共用：wsExposeRefusal / addWsExposeActions）
#include "UiMetrics.h"       // 20261104 ZJH 边距 / 间隔取刻度令牌、字号角色

#include <QAction>
#include <QApplication>   // 20261104 ZJH focusWidget：重建前记下焦点在哪一行
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QResizeEvent>
#include <QSignalBlocker>
#include <QStandardItemModel>   // 20261104 ZJH P3 评审第 3 条：下拉里灰掉的选项
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

namespace quartz::ui {

namespace {

constexpr double kSpinLimit = 1e12;   // 20261104 ZJH 数值框自己的上下限放宽：越界的值交给方案钳（钳了顶栏说改成多少，同工作区页签），框不偷偷钳
constexpr int kTailIconPx = 14;       // 20261104 ZJH 尾巴上开放记号的边长（同工作区页签里的标示图标）

// 20261104 ZJH 数值框：没拿焦点时滚轮不改值、交给外面的滚动区翻页（右栏一长列，滚着看时不能顺手把参数拨了）
class SideSpin : public QDoubleSpinBox {
public:
    using QDoubleSpinBox::QDoubleSpinBox;   // 20261104 ZJH 沿用基类构造
protected:
    // 20261104 ZJH 滚轮：有焦点才按步长改，没焦点放过去
    void wheelEvent(QWheelEvent* pEvent) override {
        if (!hasFocus()) {     // 20261104 ZJH 没拿焦点（只是鼠标路过）
            pEvent->ignore();  // 20261104 ZJH 不认：事件往上冒到滚动区
            return;            // 20261104 ZJH 不改值
        }
        QDoubleSpinBox::wheelEvent(pEvent);   // 20261104 ZJH 拿着焦点：照常按步长改
    }
};

// 20261104 ZJH 下拉：同上，没拿焦点时滚轮不换选项
class SideCombo : public QComboBox {
public:
    using QComboBox::QComboBox;   // 20261104 ZJH 沿用基类构造
protected:
    // 20261104 ZJH 滚轮：有焦点才换项，没焦点放过去
    void wheelEvent(QWheelEvent* pEvent) override {
        if (!hasFocus()) {     // 20261104 ZJH 没拿焦点
            pEvent->ignore();  // 20261104 ZJH 不认：往上冒
            return;            // 20261104 ZJH 不换项
        }
        QComboBox::wheelEvent(pEvent);   // 20261104 ZJH 拿着焦点：照常换项
    }
};

// 20261104 ZJH 一行说明：放不下从右边省略（按自己此刻的宽现算；全文由调用方放进悬停）
class SideElidedLabel : public QLabel {
public:
    using QLabel::QLabel;   // 20261104 ZJH 沿用基类构造
    // 20261104 ZJH 换全文：按此刻的宽省略
    void setFullText(const QString& strText) {
        m_strFull = strText;   // 20261104 ZJH 记下全文
        refreshElided();       // 20261104 ZJH 当场省略
    }
    QString fullText() const { return m_strFull; }   // 20261104 ZJH 全文
protected:
    // 20261104 ZJH 宽度变了（右栏拖窄、第一次露出摆好）：按新宽重新省略
    void resizeEvent(QResizeEvent* pEvent) override {
        QLabel::resizeEvent(pEvent);   // 20261104 ZJH 先照常
        refreshElided();               // 20261104 ZJH 再省略
    }
private:
    // 20261104 ZJH 按此刻的宽省略（宽还没摆好时至少给 1，交回省略号；摆好后 resizeEvent 再来）
    void refreshElided() { setText(fontMetrics().elidedText(m_strFull, Qt::ElideRight, std::max(1, width()))); }
    QString m_strFull;   // 20261104 ZJH 全文
};

// 20261104 ZJH 行的样子（除了值以外的全部）一样不一样：一样就原地改值、不重建（编辑器不被删、焦点不丢）
bool sameRowShape(const WsParamTab& a, const WsParamTab& b) {
    return a.strKey == b.strKey && a.eKind == b.eKind && a.strLabel == b.strLabel && a.lstEnumValues == b.lstEnumValues && a.lstEnumTexts == b.lstEnumTexts
        && a.lstEnumRaw == b.lstEnumRaw && a.bInt == b.bInt && a.nDecimals == b.nDecimals && a.dStep == b.dStep && a.bOddOnly == b.bOddOnly && a.bFolder == b.bFolder
        && a.strFileFilter == b.strFileFilter && a.bMultiLine == b.bMultiLine && a.strSuffix == b.strSuffix && a.strExposed == b.strExposed && a.eScope == b.eScope
        && a.nRefFormat == b.nRefFormat   // 20261104 ZJH 值（dValue / varValue / strValue）与悬停不算样子
        && wsRowShowsSummary(a) == wsRowShowsSummary(b)    // 20261104 ZJH P2 评审第 4 条：摘要 / 原值换了，框的只读跟着换（重建）
        && a.lstEnumOff == b.lstEnumOff;                   // 20261104 ZJH P3 评审第 3 条：灰掉的选项变了（锁上 / 解锁、权限变了）：重建
}

// 20261104 ZJH 整份模型的样子一样不一样（工具、组、每一行的样子）
bool sameShape(const WsSideModel& a, const WsSideModel& b) {
    if (a.bValid != b.bValid || a.bGroup != b.bGroup || a.strNode != b.strNode || a.strType != b.strType) return false;   // 20261104 ZJH 换了工具 / 有效性变了
    if (a.vecGroups.size() != b.vecGroups.size()) return false;   // 20261104 ZJH 组数变了
    for (qsizetype g = 0; g < a.vecGroups.size(); ++g) {          // 20261104 ZJH 逐组
        const WsSideGroup& ga = a.vecGroups.at(g);                // 20261104 ZJH 这一组（旧）
        const WsSideGroup& gb = b.vecGroups.at(g);                // 20261104 ZJH 这一组（新）
        if (ga.eTier != gb.eTier || ga.vecRows.size() != gb.vecRows.size()) return false;   // 20261104 ZJH 档或行数变了（依赖链露 / 藏）
        if (ga.strTitle != gb.strTitle) return false;   // 20261104 ZJH P3a：组标题变了（编辑器出的那两组）：重建
        for (qsizetype r = 0; r < ga.vecRows.size(); ++r) {       // 20261104 ZJH 逐行
            if (!sameRowShape(ga.vecRows.at(r), gb.vecRows.at(r))) return false;   // 20261104 ZJH 一行的样子变了
        }
    }
    return true;   // 20261104 ZJH 只有值变了
}

// 20261104 ZJH 组标题：档名（插件原文写法）按界面语言（三个字直接写在 translate 里，抽取认得）
QString groupTitleOf(const QString& strTier) {
    if (strTier == QStringLiteral("判定")) return QCoreApplication::translate("quartz::ui::SideParamPanel", "判定");   // i18n: skip（左边是模型里的档名键）
    if (strTier == QStringLiteral("专家")) return QCoreApplication::translate("quartz::ui::SideParamPanel", "专家");   // i18n: skip（左边是模型里的档名键）
    if (strTier == QStringLiteral("显示")) return QCoreApplication::translate("quartz::ui::SideParamPanel", "显示");   // i18n: skip（左边是模型里的档名键）
    return strTier;   // 20261104 ZJH 认不出的档原样
}

// 20261104 ZJH 次要字色的标签（组标题、单位、说明那一句）：字色取令牌、切主题跟着换
void applyDimText(QLabel* pLabel) {
    auto fnPaint = [pLabel] {   // 20261104 ZJH 按当前主题上字色
        pLabel->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::instance().tokens().colorTextDim.name()));   // i18n: skip（样式）
    };
    fnPaint();   // 20261104 ZJH 先上一次
    QObject::connect(&Theme::instance(), &Theme::changed, pLabel, fnPaint);   // 20261104 ZJH 切主题重上（标签销毁自动断开）
}

}  // namespace

// 20261104 ZJH 构造：说明（一行）、「群组没有参数」那一句、「还没选工具」、「未标定」、图像源位、参数行容器，从上到下竖排
SideParamPanel::SideParamPanel(QWidget* pParent) : QWidget(pParent) {
    setObjectName(QStringLiteral("sideParamPanel"));   // 20261104 ZJH 用例按名字找
    m_nNameWidth = fontMetrics().horizontalAdvance(QStringLiteral("最小节距下限")) + uiTokens().nSpace1;   // i18n: skip（量宽：六个字的参数名一行放得下）
    m_pMainL = new QVBoxLayout(this);   // 20261104 ZJH 整体竖排
    m_pMainL->setContentsMargins(uiTokens().nSpace3, uiTokens().nSpace2, uiTokens().nSpace3, uiTokens().nSpace2);   // 20261104 ZJH 左右 12、上下 8（同图像源页的相机区）
    m_pMainL->setSpacing(uiTokens().nSpace2);   // 20261104 ZJH 块与块之间 8
    m_pHint = new SideElidedLabel(this);        // 20261104 ZJH 工具说明（一行，放不下省略）
    m_pHint->setObjectName(QStringLiteral("sideToolHint"));   // 20261104 ZJH 用例按名字找
    m_pHint->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);   // 20261104 ZJH 横向不报宽：说明长短不撑右栏（放不下省略）
    m_pHint->setTextInteractionFlags(Qt::TextSelectableByMouse);           // 20261104 ZJH 能选中复制
    m_pMainL->addWidget(m_pHint);               // 20261104 ZJH 最上面
    m_pNote = new QLabel(this);                 // 20261104 ZJH 说明位置的一句（群组 / 没有可调参数）
    m_pNote->setObjectName(QStringLiteral("sideNote"));   // 20261104 ZJH 用例按名字找
    m_pNote->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);   // 20261104 ZJH 同上：不撑宽
    applyDimText(m_pNote);                      // 20261104 ZJH 次要字色（原型 .dim）
    m_pNote->hide();                            // 20261104 ZJH 缺省藏
    m_pMainL->addWidget(m_pNote);               // 20261104 ZJH 说明下面
    m_pEmpty = new EmptyState(this);            // 20261104 ZJH 「还没选工具」（从快速信息页搬来：选中前就看得见，不用翻页）
    m_pEmpty->setObjectName(QStringLiteral("sideEmpty"));   // 20261104 ZJH 用例按名字找
    // 20261104 ZJH 标题与快速信息页那一块同一句（同一个翻译）；说明按右栏改写：参数在这里、常用参数与连接在中间
    const QString strEmptyTitle = QCoreApplication::translate("quartz::ui::ToolWorkspace", "还没选工具");   // 20261104 ZJH 标题
    const QString strEmptyDesc = tr("在左边的工具流程里点一个工具：判定与专家参数在这里，常用参数与前后连接在中间的工具面板");   // 20261104 ZJH 说明（单独一句：抽取认得本类的上下文）
    m_pEmpty->setContent(QString::fromLatin1(icons::kEmptySelect), strEmptyTitle, strEmptyDesc);   // 20261104 ZJH 图标 + 标题 + 说明
    m_pMainL->addWidget(m_pEmpty);              // 20261104 ZJH 没选工具时只有它
    m_pCalib = new InlineBanner(this);          // 20261104 ZJH 「未标定」（从快速信息页搬来：选中就看得见）
    m_pCalib->setObjectName(QStringLiteral("sideCalibHint"));   // 20261104 ZJH 用例按名字找
    m_pCalib->setAction(QCoreApplication::translate("quartz::ui::ToolWorkspace", "去标定"), [this] { clickCalib(); });   // 20261104 ZJH 按钮字与快速信息页那一颗同一句；与用例同一条路
    m_pCalib->setMessage(InlineBanner::Level::Warn, QString());   // 20261104 ZJH 缺省藏（空字 = 藏）
    m_pMainL->addWidget(m_pCalib);              // 20261104 ZJH 说明下面
    m_pMainL->addStretch(1);                    // 20261104 ZJH 内容少时靠上（图像源页、参数行插在弹簧前面）
    m_pPendTimer = new QTimer(this);            // 20261104 ZJH P3 评审第 2 条：工位级数值行的停手计时（同相机卡片的曝光 / 增益：0.3 s）
    m_pPendTimer->setSingleShot(true);          // 20261104 ZJH 只响一次，每改一下重新计时
    m_pPendTimer->setInterval(300);             // 20261104 ZJH 停手 300 毫秒后交
    connect(m_pPendTimer, &QTimer::timeout, this, &SideParamPanel::flushPending);   // 20261104 ZJH 到点交
    // 20261104 ZJH 切主题：小标与开放记号的颜色跟着换——原地重摆一遍行（样子没变也重建：颜色写在各标签上）
    connect(&Theme::instance(), &Theme::changed, this, [this] { rebuildRows(); });
    rebuildRows();   // 20261104 ZJH 先按空模型摆一次（「还没选工具」）
    refreshHead();   // 20261104 ZJH 说明 / 空状态露藏
}

// 20261104 ZJH 换内容：没变不动；只有值变了原地改；样子变了整排重建
void SideParamPanel::setModel(const WsSideModel& model, const vision::ToolRegistry* pRegistry) {
    m_pRegistry = pRegistry;   // 20261104 ZJH 注册表（流程不再随模型收：右键 / 选引用时按 setFlowSource 现取）
    m_modelRaw = model;        // 20261104 ZJH P3b：原样记下（跳过的键变了按它重滤）
    showModel(model);          // 20261104 ZJH P3b：滤掉跳过的键后换上
}

// 20261104 ZJH P3b：模板页右栏已经列的键这里不再列（同一个键两个编辑器、两条写路）；键集没变不动
void SideParamPanel::setSkipKeys(const QStringList& lstKeys) {
    const QSet<QString> setNew(lstKeys.cbegin(), lstKeys.cend());   // 20261104 ZJH 新键集
    if (setNew == m_setSkip) return;   // 20261104 ZJH 没变：不动（模板页每次重建右栏都会来一次）
    m_setSkip = setNew;                // 20261104 ZJH 换上
    showModel(m_modelRaw);             // 20261104 ZJH 按原样模型重滤（行少了 / 回来了 = 样子变了，整排重建）
    refreshHead();                     // 20261104 ZJH 「没有判定 / 专家参数」那一句跟着跳过与否（重滤后模型没变时 showModel 不刷它）
}

// 20261104 ZJH P3b 用例：此刻跳过的键（排过序，好比对）
QStringList SideParamPanel::skipKeys() const {
    QStringList lst(m_setSkip.cbegin(), m_setSkip.cend());   // 20261104 ZJH 拷出
    lst.sort();                                              // 20261104 ZJH 排序（集合无序）
    return lst;                                              // 20261104 ZJH 交回
}

// 20261104 ZJH P3b：滤掉跳过的键（空组不列）后换上——原 setModel 的身子：没变不动；只有值变了原地改；样子变了整排重建
void SideParamPanel::showModel(const WsSideModel& modelIn) {
    WsSideModel model = modelIn;   // 20261104 ZJH 拷一份来滤
    if (!m_setSkip.isEmpty()) {    // 20261104 ZJH 有要跳过的键
        for (WsSideGroup& g : model.vecGroups) g.vecRows.removeIf([this](const WsParamTab& t) { return m_setSkip.contains(t.strKey); });   // 20261104 ZJH 逐组去掉
        model.vecGroups.removeIf([](const WsSideGroup& g) { return g.vecRows.isEmpty(); });   // 20261104 ZJH 去空了的组不列（同 buildSideParams「空组不列」）
    }
    if (model == m_model) return;   // 20261104 ZJH 一模一样：不动（编辑器、焦点都留着）
    const bool bNodeChanged = model.bValid != m_model.bValid || model.strNode != m_model.strNode;   // 20261104 ZJH 换了工具（标题要跟）
    const bool bSameShape = sameShape(model, m_model);   // 20261104 ZJH 只有值变了
    m_model = model;           // 20261104 ZJH 换上
    refreshHead();             // 20261104 ZJH 说明 / 空状态 / 群组那一句 / 图像源页
    if (bSameShape) refreshValues();   // 20261104 ZJH 原地改值（正在打字的框不动）
    else rebuildRows();                // 20261104 ZJH 整排重建（依赖链露藏、换工具、开放了 / 取消开放）
    if (bNodeChanged) emit shownNodeChanged(m_model.bValid ? m_model.strNode : QString());   // 20261104 ZJH 宿主改标题
}

// 20261104 ZJH 图像源页放进来：换父进竖排（排在提示下面、参数行上面），露不露按模型
void SideParamPanel::setSourcePage(QWidget* pPage) {
    if (!pPage || pPage == m_pSourcePage) return;          // 20261104 ZJH 没给 / 已放过：不动
    m_pSourcePage = pPage;                                  // 20261104 ZJH 记下
    m_pMainL->insertWidget(m_pMainL->indexOf(m_pCalib) + 1, pPage);   // 20261104 ZJH 换父进来、排在「未标定」下面（参数行在它下面）
    refreshHead();                                          // 20261104 ZJH 按此刻选中的是不是图像源露 / 藏
}

// 20261104 ZJH 「未标定」提示露 / 藏（判据在工作区；这里只摆）
void SideParamPanel::setCalibHint(bool bShown) {
    m_bCalibShown = bShown;   // 20261104 ZJH 记下
    // 20261104 ZJH 露：与快速信息页那一条同一句（同一个翻译）；不露：空字 = 藏。
    // 20261104 ZJH P2 评审第 1 条：群组不再另排除——判据只有 wsCalibHintDue 一个（群组露着的结果有像素单位、工位没标定就露，同原来快速信息页）
    m_pCalib->setMessage(InlineBanner::Level::Warn, bShown && m_model.bValid
                                                        ? QCoreApplication::translate("quartz::ui::ToolWorkspace", "未标定：结果是像素（px）") : QString());
}

// 20261104 ZJH 说明 / 「还没选工具」/ 群组那一句 / 图像源页按模型露藏
void SideParamPanel::refreshHead() {
    const bool bTool = m_model.bValid && !m_model.bGroup;   // 20261104 ZJH 选的是单个工具
    m_pEmpty->setVisible(!m_model.bValid);                  // 20261104 ZJH 没选工具：只露「还没选工具」
    m_strHintFull = bTool ? ToolCatalog::info(m_model.strType).strHint : QString();   // 20261104 ZJH 目录里那句人话（已按界面语言）
    m_pHint->setToolTip(m_strHintFull);                     // 20261104 ZJH 全文在悬停
    static_cast<SideElidedLabel*>(m_pHint)->setFullText(m_strHintFull);   // 20261104 ZJH 一行，放不下省略（按它自己的宽）
    m_pHint->setVisible(!m_strHintFull.isEmpty());          // 20261104 ZJH 没有说明不占地方
    QString strNote;                                        // 20261104 ZJH 说明位置的那一句
    if (m_model.bValid && m_model.bGroup) strNote = tr("群组没有自己的参数：成员的常用数值在中间的工具面板上改");   // 20261104 ZJH 群组
    // 20261104 ZJH 一行都没有：说一句，不留白（20261104 ZJH P3b：跳过了模板区已列的键之后空了不说——参数都在上面模板区里，这句反而误导）
    else if (bTool && m_model.vecGroups.isEmpty() && m_setSkip.isEmpty()) strNote = tr("这个工具没有判定 / 专家参数：常用参数在中间的工具面板上");
    m_pNote->setText(strNote);                              // 20261104 ZJH 写上
    m_pNote->setToolTip(strNote);                           // 20261104 ZJH 窄了省略时悬停看全
    m_pNote->setVisible(!strNote.isEmpty());                // 20261104 ZJH 没有就藏
    const bool bSource = bTool && m_model.strType == QLatin1String("ImageSource");   // 20261104 ZJH 选中的是图像源
    if (m_pSourcePage) m_pSourcePage->setVisible(bSource);  // 20261104 ZJH 图像源页只在选中图像源时露（20261104 ZJH P3a：只剩一行摘要 + ⓘ，相机区在工具面板卡片上）
    setCalibHint(m_bCalibShown);                            // 20261104 ZJH 提示跟着（没选不露；群组同判据）
}

// 20261104 ZJH 整排重建：旧容器连子部件先挡信号（藏起时失焦交值的那一下丢掉）、藏、排着删；按模型摆新的；原来焦点在哪一行就还给那一行
void SideParamPanel::rebuildRows() {
    ++m_nRebuilds;   // 20261104 ZJH 用例数重建次数
    QString strFocusKey;   // 20261104 ZJH 焦点原来在哪一行（重建后还给它）
    QWidget* pFocus = QApplication::focusWidget();   // 20261104 ZJH 此刻的焦点部件
    for (const Row& r : m_vecRows) {   // 20261104 ZJH 找焦点所在的那一行
        if (pFocus && r.pEditor && (r.pEditor == pFocus || r.pEditor->isAncestorOf(pFocus))) strFocusKey = r.tab.strKey;   // 20261104 ZJH 就是它
    }
    if (QWidget* pOld = m_pRowsHost) {   // 20261104 ZJH 旧容器
        pOld->blockSignals(true);                                                       // 20261104 ZJH 容器自己
        for (QWidget* w : pOld->findChildren<QWidget*>()) w->blockSignals(true);        // 20261104 ZJH 子部件：藏起时失焦的交值丢掉（模型已换，那是旧行）
        m_pMainL->removeWidget(pOld);   // 20261104 ZJH 摘出竖排
        pOld->hide();                   // 20261104 ZJH 藏起
        pOld->deleteLater();            // 20261104 ZJH 排着删：可能正处在它某个编辑器自己的信号里（交值 → 写 → 重给模型 → 到这里）
    }
    m_vecRows.clear();          // 20261104 ZJH 行表清空
    m_lstGroupTitles.clear();   // 20261104 ZJH 组标题清空
    m_pRowsHost = new QWidget(this);   // 20261104 ZJH 新容器
    m_pRowsHost->setObjectName(QStringLiteral("sideRows"));   // 20261104 ZJH 用例按名字找
    auto* pGrid = new QGridLayout(m_pRowsHost);   // 20261104 ZJH 三列：名字 / 编辑器 / 尾巴
    pGrid->setContentsMargins(0, 0, 0, 0);        // 20261104 ZJH 贴边（外面竖排留了边）
    pGrid->setHorizontalSpacing(uiTokens().nSpace2);   // 20261104 ZJH 列与列之间 8（原型 gap 8）
    pGrid->setVerticalSpacing(uiTokens().nSpace1);     // 20261104 ZJH 行与行之间 4（原型 padding 3 上下）
    pGrid->setColumnStretch(1, 1);                // 20261104 ZJH 编辑器那一列吃剩下的宽
    int nRow = 0;   // 20261104 ZJH 网格行号
    for (const WsSideGroup& g : m_model.vecGroups) {   // 20261104 ZJH 逐组
        auto* pTitle = new QLabel(g.strTitle.isEmpty() ? groupTitleOf(g.strTier) : g.strTitle, m_pRowsHost);   // 20261104 ZJH 组标题（原型 .pgrp：辅助字号、次要字色；20261104 ZJH P3a：编辑器给了标题用它）
        pTitle->setObjectName(QStringLiteral("sideGroup"));                // 20261104 ZJH 用例按名字找
        applyFontRole(pTitle, FontRole::Caption);                          // 20261104 ZJH 辅助字号
        applyDimText(pTitle);                                              // 20261104 ZJH 次要字色
        if (nRow > 0) pTitle->setContentsMargins(0, uiTokens().nSpace2, 0, 0);   // 20261104 ZJH 第二组起上面多留 8（原型 margin-top 8）
        pGrid->addWidget(pTitle, nRow++, 0, 1, 3);                         // 20261104 ZJH 横跨三列
        m_lstGroupTitles << pTitle->text();                                // 20261104 ZJH 记下（用例看）
        for (const WsParamTab& t : g.vecRows) addRow(pGrid, nRow++, t);    // 20261104 ZJH 组里逐行
    }
    m_pMainL->insertWidget(m_pMainL->count() - 1, m_pRowsHost);   // 20261104 ZJH 摆在弹簧前面（最下面那一块）
    m_pRowsHost->setVisible(!m_vecRows.isEmpty());                // 20261104 ZJH 一行都没有不占地方
    if (strFocusKey.isEmpty()) return;   // 20261104 ZJH 焦点原来不在行里：不用还
    if (const Row* p = rowOf(strFocusKey)) {   // 20261104 ZJH 新的同一行
        if (p->pEditor) p->pEditor->setFocus(Qt::OtherFocusReason);   // 20261104 ZJH 焦点还给它（依赖行露 / 藏时人正在这一行上）
    }
}

// 20261104 ZJH 样子没变：原地改各行的值与悬停（正在打字的框跳过，等人交了值再按新模型刷）
void SideParamPanel::refreshValues() {
    QVector<const WsParamTab*> vecNew;   // 20261104 ZJH 新模型的行（与摆着的行同序同数：样子一样）
    for (const WsSideGroup& g : m_model.vecGroups) {
        for (const WsParamTab& t : g.vecRows) vecNew.push_back(&t);   // 20261104 ZJH 逐行收
    }
    for (qsizetype i = 0; i < m_vecRows.size() && i < vecNew.size(); ++i) {   // 20261104 ZJH 逐行
        Row& r = m_vecRows[i];                 // 20261104 ZJH 摆着的那一行
        r.tab = *vecNew.at(i);                 // 20261104 ZJH 换成新模型（键、样子一样，值可能变了）
        const QString strName = trTool(r.tab.strLabel);   // 20261104 ZJH 名字（界面语言）
        r.pName->setToolTip(r.tab.strHover.isEmpty() ? strName : strName + QStringLiteral("\n") + r.tab.strHover);   // 20261104 ZJH 悬停全名 + 说明（缺省、范围）
        if (editorBusy(r.pEditor)) continue;   // 20261104 ZJH 正在打字：不改（不打断）
        setEditorValue(r.pEditor, r.tab);      // 20261104 ZJH 写进编辑器（挡着信号）
    }
}

// 20261104 ZJH 摆一行：名字（定宽、省略、悬停全名 + 说明）、编辑器、尾巴；名字与尾巴上右键弹开放菜单
void SideParamPanel::addRow(QGridLayout* pGrid, int nRow, const WsParamTab& t) {
    Row r;          // 20261104 ZJH 这一行
    r.tab = t;      // 20261104 ZJH 模型
    const QString strName = trTool(t.strLabel);   // 20261104 ZJH 名字（界面语言）
    r.pName = new QLabel(fontMetrics().elidedText(strName, Qt::ElideRight, m_nNameWidth), m_pRowsHost);   // 20261104 ZJH 过长省略
    r.pName->setObjectName(QStringLiteral("sideName:") + t.strKey);   // i18n: skip（对象名）
    r.pName->setFixedWidth(m_nNameWidth);                              // 20261104 ZJH 定宽：编辑器一列对齐
    r.pName->setToolTip(t.strHover.isEmpty() ? strName : strName + QStringLiteral("\n") + t.strHover);   // 20261104 ZJH 悬停全名 + 规格说明（同工作区页签的悬停全文）
    r.pName->setProperty("fullName", strName);                         // 20261104 ZJH 全名（用例读）
    r.pEditor = makeEditor(t, m_pRowsHost);                            // 20261104 ZJH 编辑器
    r.pTail = makeTail(t, m_pRowsHost);                                // 20261104 ZJH 尾巴
    const QString strKey = t.strKey;   // 20261104 ZJH 拷出键给右键回调
    for (QWidget* w : {static_cast<QWidget*>(r.pName), r.pTail}) {     // 20261104 ZJH 名字与尾巴上右键 = 开放菜单（编辑器上的右键留给它自己的复制粘贴）
        w->setContextMenuPolicy(Qt::CustomContextMenu);                // 20261104 ZJH 接自定义右键
        connect(w, &QWidget::customContextMenuRequested, this, [this, w, strKey](const QPoint& pt) { showRowMenu(strKey, w->mapToGlobal(pt)); });   // 20261104 ZJH 弹菜单
    }
    // 20261104 ZJH 下拉与开关没有自己的右键菜单：它们身上右键也弹开放菜单
    if (qobject_cast<QComboBox*>(r.pEditor) || qobject_cast<QCheckBox*>(r.pEditor)) {
        QWidget* pEd = r.pEditor;   // 20261104 ZJH 拷出指针给回调
        pEd->setContextMenuPolicy(Qt::CustomContextMenu);   // 20261104 ZJH 接自定义右键
        connect(pEd, &QWidget::customContextMenuRequested, this, [this, pEd, strKey](const QPoint& pt) { showRowMenu(strKey, pEd->mapToGlobal(pt)); });   // 20261104 ZJH 弹菜单
    }
    pGrid->addWidget(r.pName, nRow, 0);     // 20261104 ZJH 第一列
    pGrid->addWidget(r.pEditor, nRow, 1);   // 20261104 ZJH 第二列
    pGrid->addWidget(r.pTail, nRow, 2);     // 20261104 ZJH 第三列
    m_vecRows.push_back(r);                 // 20261104 ZJH 收下
}

// 20261104 ZJH 按种类造编辑器：数值框（回车 / 失焦 / 点箭头交值）、下拉（选了就交）、开关（拨了就交）、文字框（回车 / 失焦交）、
// 路径（框里手输回车交，或点按钮选）；多行文字框只读、点「编辑…」弹编辑框。工具名在造的这一刻抓下：交值只写给它
QWidget* SideParamPanel::makeEditor(const WsParamTab& t, QWidget* pParent) {
    const QString strKey = t.strKey;   // 20261104 ZJH 参数键
    const QString strHover = t.strHover;   // 20261104 ZJH 悬停（编辑器上也给说明）
    QWidget* pEd = nullptr;   // 20261104 ZJH 造出来的编辑器
    if (t.eKind == WsTabKind::Number) {   // 20261104 ZJH 数值
        auto* pSpin = new SideSpin(pParent);   // 20261104 ZJH 数值框（没焦点滚轮不改）
        pSpin->setDecimals(t.bInt ? 0 : std::max(0, t.nDecimals));   // 20261104 ZJH 小数位同工作区页签
        pSpin->setRange(-kSpinLimit, kSpinLimit);                    // 20261104 ZJH 框不钳：越界交给方案钳并在顶栏说
        pSpin->setSingleStep(t.dStep > 0.0 ? t.dStep : 1.0);         // 20261104 ZJH 点箭头按步长（整数 1、小数最后一位、只收奇数 2）
        pSpin->setKeyboardTracking(false);                           // 20261104 ZJH 打字时不交、回车 / 失焦才交（不然 12 会先交 1 再交 12）
        pSpin->setFocusPolicy(Qt::StrongFocus);                      // 20261104 ZJH 点了才拿焦点（滚轮路过不拿）
        pSpin->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);   // 20261104 ZJH 横向不报宽（上下限放宽后宽度提示很长，不撑右栏）
        pSpin->setMinimumWidth(fontMetrics().horizontalAdvance(QStringLiteral("00000.00")));   // i18n: skip（量宽：窄到放不下几位数字时不再缩）
        pSpin->setAlignment(Qt::AlignRight);                         // 20261104 ZJH 数字右对齐
        if (strKey.startsWith(QLatin1String(kWsStationKeyPrefix))) {   // 20261104 ZJH P3 评审第 2 条：工位级的行（等帧超时：改了整份重装、重开相机）
            // 20261104 ZJH 箭头 / 长按 / 滚轮每一下都发 valueChanged——不当场交：记下、停手 0.3 s 再交（连着改合成一次重装、一步撤销）
            connect(pSpin, &QDoubleSpinBox::valueChanged, this, [this, strKey, bInt = t.bInt](double dValue) { pendStation(strKey, bInt ? std::round(dValue) : dValue); });
            connect(pSpin, &QDoubleSpinBox::editingFinished, this, &SideParamPanel::flushPending);   // 20261104 ZJH 回车 / 失焦：当场交
        } else {   // 20261104 ZJH 工具参数
            // 20261104 ZJH 值变了（回车 / 失焦 / 箭头）：交给编辑器（数值那条路：钳了顶栏说改成多少）；整数取整
            connect(pSpin, &QDoubleSpinBox::valueChanged, this, [this, strKey, bInt = t.bInt](double dValue) { commitNumber(strKey, bInt ? std::round(dValue) : dValue); });
        }
        pEd = pSpin;   // 20261104 ZJH 交回它
    } else if (t.eKind == WsTabKind::Enum) {   // 20261104 ZJH 下拉
        auto* pCombo = new SideCombo(pParent);   // 20261104 ZJH 下拉（没焦点滚轮不换）
        for (qsizetype i = 0; i < t.lstEnumValues.size(); ++i) {   // 20261104 ZJH 逐个选项
            const QString strText = i < t.lstEnumTexts.size() ? t.lstEnumTexts.at(i) : t.lstEnumValues.at(i);   // 20261104 ZJH 显示文字（插件原文；缺了写取值）
            pCombo->addItem(trTool(strText), static_cast<int>(i));  // 20261104 ZJH 按界面语言；数据 = 第几项
            // 20261104 ZJH P3 评审第 3 条：列着但点不了的那几项（相机锁住 / 没权限时的「加进本工位」「新增一台相机…」）灰掉——为什么在行的悬停里
            if (t.lstEnumOff.contains(t.lstEnumValues.at(i))) {
                if (auto* pItems = qobject_cast<QStandardItemModel*>(pCombo->model())) {   // 20261104 ZJH 下拉缺省的条目模型
                    if (QStandardItem* pItem = pItems->item(static_cast<int>(i))) pItem->setEnabled(false);   // 20261104 ZJH 这一项灰掉（列表里点不了）
                }
            }
        }
        pCombo->setFocusPolicy(Qt::StrongFocus);                         // 20261104 ZJH 点了才拿焦点
        pCombo->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);   // 20261104 ZJH 长选项不撑右栏
        // 20261104 ZJH 人选了一项（activated 只由人触发；程序设当前项不发）：与此刻的值不同才交，写规格原值（整数枚举不写成字符串）
        connect(pCombo, &QComboBox::activated, this, [this, strKey](int nIdx) {
            const Row* p = rowOf(strKey);   // 20261104 ZJH 这一行此刻的模型
            if (!p || nIdx < 0 || nIdx >= p->tab.lstEnumValues.size()) return;   // 20261104 ZJH 行没了 / 越界
            if (p->tab.lstEnumValues.at(nIdx) == p->tab.varValue.toString()) return;   // 20261104 ZJH 选的就是此刻的值：不写
            commitParam(strKey, nIdx < p->tab.lstEnumRaw.size() ? p->tab.lstEnumRaw.at(nIdx) : QVariant(p->tab.lstEnumValues.at(nIdx)));   // 20261104 ZJH 交值
        });
        pEd = pCombo;   // 20261104 ZJH 交回它
    } else if (t.eKind == WsTabKind::Bool) {   // 20261104 ZJH 开关
        auto* pCheck = new QCheckBox(pParent);   // 20261104 ZJH 勾选框（字写开 / 关）
        // 20261104 ZJH 人点了（clicked 只由人触发）：交新值
        connect(pCheck, &QCheckBox::clicked, this, [this, strKey](bool bOn) { commitParam(strKey, bOn); });
        pEd = pCheck;   // 20261104 ZJH 交回它
    } else {   // 20261104 ZJH 文字 / 路径：一个框（路径带选择按钮、多行带「编辑…」）
        auto* pBox = new QWidget(pParent);       // 20261104 ZJH 框 + 按钮
        auto* pH = new QHBoxLayout(pBox);        // 20261104 ZJH 横排
        pH->setContentsMargins(0, 0, 0, 0);      // 20261104 ZJH 贴边
        pH->setSpacing(uiTokens().nSpace1);      // 20261104 ZJH 框与按钮之间 4
        auto* pEdit = new QLineEdit(pBox);       // 20261104 ZJH 文字框
        pEdit->setObjectName(QStringLiteral("sideText"));   // 20261104 ZJH 用例按名字找
        pEdit->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);   // 20261104 ZJH 长文字不撑右栏
        pH->addWidget(pEdit, 1);                 // 20261104 ZJH 框吃满
        if (t.bMultiLine) {                      // 20261104 ZJH 多行 / JSON 表：框只读（压成一行看），点「编辑…」弹编辑框
            pEdit->setReadOnly(true);            // 20261104 ZJH 不就地改（换行会丢）
            auto* pBtn = new QToolButton(pBox);  // 20261104 ZJH 「编辑…」
            pBtn->setIcon(themedIcon(QString::fromLatin1(icons::kEdit)));   // 20261104 ZJH 铅笔图标
            pBtn->setToolTip(tr("打开编辑框改这一项"));                     // 20261104 ZJH 悬停说做什么
            pBtn->setAccessibleName(pBtn->toolTip());                       // 20261104 ZJH 只有图标：读屏说的与悬停同一句
            pBtn->setAutoRaise(true);                                       // 20261104 ZJH 扁平
            pH->addWidget(pBtn);                                            // 20261104 ZJH 框右边
            // 20261104 ZJH 点了推到下一拍再弹（模态框的嵌套事件循环里这一行可能被重建）；弹之前抓下工具，回来时换了工具就作废
            connect(pBtn, &QToolButton::clicked, this, [this, strKey] {
                const QString strNodeAt = m_model.strNode;   // 20261104 ZJH 点的时候摆着的工具
                QTimer::singleShot(0, this, [this, strKey, strNodeAt] {
                    const Row* p = rowOf(strKey);   // 20261104 ZJH 这一行
                    if (!p || m_model.strNode != strNodeAt) return;   // 20261104 ZJH 行没了 / 换了工具：作废
                    bool bOk = false;   // 20261104 ZJH 点了确定没有
                    const QString strNew = QInputDialog::getMultiLineText(this, trTool(p->tab.strLabel), trTool(p->tab.strLabel), p->tab.varValue.toString(), &bOk);   // 20261104 ZJH 弹编辑框
                    if (!bOk || m_model.strNode != strNodeAt) return;   // 20261104 ZJH 取消 / 期间换了工具：不写
                    commitParam(strKey, strNew);                        // 20261104 ZJH 交值
                });
            });
        } else if (wsRowShowsSummary(t)) {   // 20261104 ZJH P2 评审第 4 条：写的是摘要（PLC 分配表这类）——框只读，摘要不能当原文写回；悬停说去哪改（setEditorValue 里写）
            pEdit->setReadOnly(true);        // 20261104 ZJH 不就地改
        } else {   // 20261104 ZJH 单行 / 路径：回车或失焦交（改过才交）
            connect(pEdit, &QLineEdit::editingFinished, this, [this, strKey, pEdit] {
                if (!pEdit->isModified()) return;   // 20261104 ZJH 没改过（回车之后失焦还会再来一次）
                pEdit->setModified(false);          // 20261104 ZJH 交过了
                commitParam(strKey, pEdit->text()); // 20261104 ZJH 交值（引用格式的由编辑器过引用闸）
            });
        }
        if (t.eKind == WsTabKind::Path) {   // 20261104 ZJH 路径：再加一颗选择按钮
            auto* pPick = new QToolButton(pBox);   // 20261104 ZJH 选文件 / 选目录
            pPick->setObjectName(QStringLiteral("sidePick"));   // 20261104 ZJH 用例按名字找
            pPick->setIcon(themedIcon(QString::fromLatin1(t.bFolder ? icons::kFolderOpen : icons::kFile)));   // 20261104 ZJH 目录 / 文件图标
            pPick->setToolTip(t.bFolder ? tr("选目录") : tr("选文件"));   // 20261104 ZJH 悬停说做什么
            pPick->setAccessibleName(pPick->toolTip());                   // 20261104 ZJH 读屏同悬停
            pPick->setAutoRaise(true);                                    // 20261104 ZJH 扁平
            pH->addWidget(pPick);                                         // 20261104 ZJH 框右边
            connect(pPick, &QToolButton::clicked, this, [this, strKey] { choosePath(strKey); });   // 20261104 ZJH 点了弹选择框
        }
        pEd = pBox;   // 20261104 ZJH 交回框 + 按钮
    }
    pEd->setObjectName(pEd->objectName().isEmpty() ? QStringLiteral("sideEdit:") + strKey : pEd->objectName());   // i18n: skip（对象名）
    pEd->setProperty("sideKey", strKey);   // 20261104 ZJH 记下是哪一行（用例与焦点还原）
    pEd->setToolTip(strHover);             // 20261104 ZJH 悬停给参数说明（同名字）
    setEditorValue(pEd, t);                // 20261104 ZJH 写上此刻的值
    return pEd;   // 20261104 ZJH 交回
}

// 20261104 ZJH 尾巴：单位（次要字色）、小标「方案 / 配方」（同工作区页签的描边小标）、开放记号（强调色菱形，悬停说开放名）
QWidget* SideParamPanel::makeTail(const WsParamTab& t, QWidget* pParent) {
    auto* pTail = new QWidget(pParent);    // 20261104 ZJH 尾巴容器
    auto* pH = new QHBoxLayout(pTail);     // 20261104 ZJH 横排
    pH->setContentsMargins(0, 0, 0, 0);    // 20261104 ZJH 贴边
    pH->setSpacing(uiTokens().nSpace1);    // 20261104 ZJH 之间 4
    const ThemeTokens& tk = Theme::instance().tokens();   // 20261104 ZJH 当前主题令牌
    if (!t.strSuffix.trimmed().isEmpty()) {   // 20261104 ZJH 有单位
        auto* pUnit = new QLabel(t.strSuffix.trimmed(), pTail);   // 20261104 ZJH 单位
        pUnit->setObjectName(QStringLiteral("sideUnit"));          // 20261104 ZJH 用例按名字找
        applyDimText(pUnit);                                       // 20261104 ZJH 次要字色（原型 .dim）
        pH->addWidget(pUnit);                                      // 20261104 ZJH 摆上
    }
    if (t.eScope != WsScope::None) {   // 20261104 ZJH 分层的方案：小标
        const bool bSolution = t.eScope == WsScope::Solution;   // 20261104 ZJH 随方案还是随配方
        auto* pTag = new QLabel(bSolution ? QCoreApplication::translate("quartz::ui::ToolWorkspace", "方案") : QCoreApplication::translate("quartz::ui::ToolWorkspace", "配方"), pTail);   // 20261104 ZJH 同工作区小标的字（同一个翻译）
        pTag->setObjectName(QStringLiteral("sideScopeTag"));   // 20261104 ZJH 用例按名字找
        const QColor color = bSolution ? tk.colorScopeSolution : tk.colorScopeRecipe;   // 20261104 ZJH 字与描边同色（同工作区）
        pTag->setStyleSheet(QStringLiteral("color:%1;border:1px solid %1;border-radius:%2px;padding:0px 3px;").arg(color.name()).arg(tk.nRadiusSm));   // i18n: skip（样式）
        applyFontRole(pTag, FontRole::Caption);   // 20261104 ZJH 辅助字号
        // 20261104 ZJH 悬停说清这一层（同工作区小标的两句，同一个翻译）
        pTag->setToolTip(bSolution ? QCoreApplication::translate("quartz::ui::ToolWorkspace", "属于方案：所有配方共用——改了就是所有尺寸一起改（工具之间的连线都在这一层）")
                                   : QCoreApplication::translate("quartz::ui::ToolWorkspace", "随配方：每个尺寸一份，换型自动换"));
        pH->addWidget(pTag);   // 20261104 ZJH 摆上
    }
    if (!t.strExposed.isEmpty()) {   // 20261104 ZJH 开放成配方参数了：强调色菱形（同工作区页签前面那一枚），悬停说开放名
        auto* pMark = new QLabel(pTail);   // 20261104 ZJH 只放位图
        pMark->setObjectName(QStringLiteral("sideExposeMark"));   // 20261104 ZJH 用例按名字找
        pMark->setPixmap(themedIcon(QString::fromLatin1(icons::kDiamond), IconTone::Accent).pixmap(QSize(kTailIconPx, kTailIconPx), devicePixelRatioF()));   // 20261104 ZJH 菱形
        // 20261104 ZJH 悬停说开放名、去哪改（同工作区页签那一句，同一个翻译）
        pMark->setToolTip(QCoreApplication::translate("quartz::ui::ToolWorkspace", "配方参数「%1」（在步骤条「输出」那一页改名、改位号）").arg(t.strExposed));
        pH->addWidget(pMark);   // 20261104 ZJH 摆上
    }
    return pTail;   // 20261104 ZJH 交回（什么都没有时是个空的窄容器）
}

// 20261104 ZJH 把模型里的值写进编辑器（挡着信号：程序写值不算人改、不交）
void SideParamPanel::setEditorValue(QWidget* pEditor, const WsParamTab& t) {
    if (auto* pSpin = qobject_cast<QDoubleSpinBox*>(pEditor)) {   // 20261104 ZJH 数值框
        const QSignalBlocker block(pSpin);   // 20261104 ZJH 不发 valueChanged
        pSpin->setValue(t.dValue);           // 20261104 ZJH 此刻的值
        return;                              // 20261104 ZJH 写完
    }
    if (auto* pCombo = qobject_cast<QComboBox*>(pEditor)) {   // 20261104 ZJH 下拉
        const QSignalBlocker block(pCombo);   // 20261104 ZJH 不发信号
        pCombo->setCurrentIndex(static_cast<int>(t.lstEnumValues.indexOf(t.varValue.toString())));   // 20261104 ZJH 此刻的值那一项（规格里没有 = 不选）
        return;                               // 20261104 ZJH 写完
    }
    if (auto* pCheck = qobject_cast<QCheckBox*>(pEditor)) {   // 20261104 ZJH 开关
        const QSignalBlocker block(pCheck);   // 20261104 ZJH 不发信号
        pCheck->setChecked(t.varValue.toBool());   // 20261104 ZJH 开 / 关
        pCheck->setText(t.strValue);               // 20261104 ZJH 字写已译的开 / 关（同工作区页签）
        return;                                    // 20261104 ZJH 写完
    }
    if (auto* pEdit = pEditor ? pEditor->findChild<QLineEdit*>(QStringLiteral("sideText")) : nullptr) {   // 20261104 ZJH 文字 / 路径框
        const QSignalBlocker block(pEdit);   // 20261104 ZJH 不发信号
        // 20261104 ZJH PLC 分配表这类写的是摘要（模型里换过）、多行压成一行看；其余写原值
        const QString strShown = (t.bMultiLine || t.strValue != t.varValue.toString()) ? t.strValue.simplified() : t.varValue.toString();
        pEdit->setText(strShown);            // 20261104 ZJH 写上（setText 顺带清掉「改过」标记）
        // 20261104 ZJH 全文在悬停；P2 评审第 4 条：摘要行不露原文（JSON），说这是摘要、去哪改
        pEdit->setToolTip(wsRowShowsSummary(t) ? tr("这里只显示摘要、不能在这一格改：到中间工具面板的卡片上点开改") : t.varValue.toString());
        pEdit->setCursorPosition(0);         // 20261104 ZJH 从头看
    }
}

// 20261104 ZJH 这个编辑器正在打字：有焦点、框里的字与它的值对不上（还没交）
bool SideParamPanel::editorBusy(QWidget* pEditor) const {
    if (!pEditor) return false;   // 20261104 ZJH 没有编辑器
    // 20261104 ZJH P3 评审第 2 条：工位级的行停手中（箭头点了、还没交）——不按模型摆回（不然框里先跳回旧值、交了再跳到新值）
    if (m_pending.bValid && pEditor->property("sideKey").toString() == m_pending.strKey) return true;
    if (auto* pSpin = qobject_cast<QDoubleSpinBox*>(pEditor)) {   // 20261104 ZJH 数值框：框里的字 ≠ 它的值的字 = 打了没交
        return pSpin->hasFocus() && pSpin->cleanText() != pSpin->textFromValue(pSpin->value());   // 20261104 ZJH 交回
    }
    if (auto* pEdit = pEditor->findChild<QLineEdit*>(QStringLiteral("sideText"))) {   // 20261104 ZJH 文字 / 路径框：有焦点且改过没交
        return pEdit->hasFocus() && pEdit->isModified();   // 20261104 ZJH 交回
    }
    return false;   // 20261104 ZJH 下拉 / 开关：点了就交，不存在打一半
}

// 20261104 ZJH 数值框交值：发给编辑器（工具名 = 此刻摆着的工具；行一换工具就整排重建，摆着的行一定属于它）
void SideParamPanel::commitNumber(const QString& strKey, double dValue) {
    if (!m_model.bValid || !rowOf(strKey)) return;   // 20261104 ZJH 没选工具 / 行没了：不发
    const QString strNode = m_model.strNode;         // 20261104 ZJH 发信号前拷出来（接收方会重给模型）
    const QString strRowKey = strKey;                // 20261104 ZJH 同上（调用方给的可能是行里的字段）
    emit valueEdited(strNode, strRowKey, dValue);    // 20261104 ZJH 编辑器：写方案、进撤销栈、钳了顶栏说
    resyncRow(strRowKey);                            // 20261104 ZJH 被钳 / 被拒时模型没变、不会重给：框里按模型摆回
}

// 20261104 ZJH P3 评审第 2 条：工位级数值行改了一下——记下（工具名按此刻摆着的）、重新计时；换了一行先把上一行交掉
void SideParamPanel::pendStation(const QString& strKey, double dValue) {
    if (!m_model.bValid || !rowOf(strKey)) return;                                   // 20261104 ZJH 没选工具 / 行没了：不记
    if (m_pending.bValid && m_pending.strKey != strKey) flushPending();             // 20261104 ZJH 换了一行：上一行先交
    m_pending.bValid = true;                // 20261104 ZJH 记下这一下
    m_pending.strNode = m_model.strNode;    // 20261104 ZJH 此刻摆着的工具（交的时候换了工具也交给它：工位属性不分工具）
    m_pending.strKey = strKey;              // 20261104 ZJH 哪一行
    m_pending.dValue = dValue;              // 20261104 ZJH 最新的值（连着点只留最后一下）
    m_pPendTimer->start();                  // 20261104 ZJH 重新计时
}

// 20261104 ZJH P3 评审第 2 条：停手中的那一下当场交（回车 / 失焦 / 到点 / 撤销之前 / 换工位之前）
void SideParamPanel::flushPending() {
    m_pPendTimer->stop();                 // 20261104 ZJH 不管谁叫的：表停
    if (!m_pending.bValid) return;        // 20261104 ZJH 没有停手中的
    const Pending p = m_pending;          // 20261104 ZJH 先拷出来再清（交出去的那一下里会重给模型、可能又改值）
    m_pending = Pending();                // 20261104 ZJH 清掉记账
    emit valueEdited(p.strNode, p.strKey, p.dValue);   // 20261104 ZJH 编辑器：工位写路（组合根写方案、重装、一步撤销）
    resyncRow(p.strKey);                  // 20261104 ZJH 被拒时模型没变、不会重给：框里按模型摆回
}

// 20261104 ZJH 别的种类交值：同上，发 paramEdited
void SideParamPanel::commitParam(const QString& strKey, const QVariant& value) {
    if (!m_model.bValid || !rowOf(strKey)) return;   // 20261104 ZJH 没选工具 / 行没了：不发
    const QString strNode = m_model.strNode;         // 20261104 ZJH 发信号前拷出来
    const QString strRowKey = strKey;                // 20261104 ZJH 同上
    const QVariant varValue = value;                 // 20261104 ZJH 同上（下拉交的是行里规格原值的引用）
    emit paramEdited(strNode, strRowKey, varValue);  // 20261104 ZJH 编辑器：写方案、进撤销栈
    resyncRow(strRowKey);                            // 20261104 ZJH 被拒时模型没变、不会重给：下拉 / 开关 / 框按模型摆回
}

// 20261104 ZJH 交值之后按此刻的模型把这一行摆回一次：写成了模型早已重给（这一步没变化）；被钳成与原来一样的值、被拒时模型没变、setModel 不动，
// 编辑器上还留着人填的那个值（框里 5e9、方案里 1e9）——这里补摆。正在打字的不动；行没了（换工具重建了）不管
void SideParamPanel::resyncRow(const QString& strKey) {
    const Row* p = rowOf(strKey);                       // 20261104 ZJH 这一行（可能已重建成新的一行）
    if (!p || editorBusy(p->pEditor)) return;           // 20261104 ZJH 行没了 / 正在打字
    setEditorValue(p->pEditor, p->tab);                 // 20261104 ZJH 按模型摆回（挡着信号）
}

// 20261104 ZJH 路径行的选择按钮：推到下一拍再弹（模态框的嵌套事件循环里这一行可能被重建）；回来时换了工具就作废
void SideParamPanel::choosePath(const QString& strKey) {
    const QString strNodeAt = m_model.strNode;   // 20261104 ZJH 点的时候摆着的工具
    QTimer::singleShot(0, this, [this, strKey, strNodeAt] {
        const Row* p = rowOf(strKey);   // 20261104 ZJH 这一行
        if (!p || m_model.strNode != strNodeAt) return;   // 20261104 ZJH 行没了 / 换了工具：作废
        const WsParamTab t = p->tab;    // 20261104 ZJH 拷一份（对话框开着时模型可能被重给）
        const QString strOld = t.varValue.toString();   // 20261104 ZJH 此刻的路径（对话框从它所在的目录开）
        const QString strStart = strOld.isEmpty() ? QString() : (t.bFolder ? strOld : QFileInfo(strOld).absolutePath());   // 20261104 ZJH 起始目录
        const QString strNew = t.bFolder ? QFileDialog::getExistingDirectory(this, trTool(t.strLabel), strStart)
                                         : QFileDialog::getOpenFileName(this, trTool(t.strLabel), strStart, t.strFileFilter);   // 20261104 ZJH 弹框
        if (strNew.isEmpty() || m_model.strNode != strNodeAt) return;   // 20261104 ZJH 取消 / 期间换了工具：不写
        commitParam(strKey, strNew);   // 20261104 ZJH 交值
    });
}

// 20261104 ZJH 摆右键菜单：开放 / 取消开放（与工作区页签同一份菜单本体与判定）；20261104 ZJH P2 评审第 3 条：引用格式的文字行另有「选引用…」（同工作区页签右键）
bool SideParamPanel::fillRowMenu(QMenu& menu, const QString& strKey) {
    const Row* p = rowOf(strKey);   // 20261104 ZJH 这一行
    if (!p || !m_model.bValid) return false;   // 20261104 ZJH 行不在
    if (strKey.startsWith(QLatin1String(kWsStationKeyPrefix))) return false;   // 20261104 ZJH P3a：工位属性的行（等帧超时）：不是工具参数，没有开放菜单
    const QString strNode = m_model.strNode;   // 20261104 ZJH 工具
    if (p->tab.eKind == WsTabKind::Text && p->tab.nRefFormat >= 0) {   // 20261104 ZJH 引用格式的文字（发送模板这类）
        // 20261104 ZJH 推到下一拍再开选择器（菜单的嵌套事件循环里这一行可能被重建）；同工作区页签那一项的字（同一个翻译）
        menu.addAction(QCoreApplication::translate("quartz::ui::ToolWorkspace", "选引用…"), this, [this, strKey] {
            QTimer::singleShot(0, this, [this, strKey] { pickRef(strKey); });   // 20261104 ZJH 下一拍开
        });
    }
    const QString strExposed = p->tab.strExposed;   // 20261104 ZJH 开放名
    const QString strWhy = strExposed.isEmpty() ? wsExposeRefusal(flowNow(), m_pRegistry, strNode, strKey, true) : QString();   // 20261104 ZJH 不能开放的原因（流程此刻现取）
    addWsExposeActions(menu, this, strExposed, strWhy, true, [this, strNode, strKey] { emit exposeRequested(strNode, strKey, true); },
                       [this, strNode, strKey] { emit unexposeRequested(strNode, strKey, true); });   // 20261104 ZJH 点了发请求，编辑器起名、分位号、进撤销栈
    return true;   // 20261104 ZJH 有菜单
}

// 20261104 ZJH 弹右键菜单
void SideParamPanel::showRowMenu(const QString& strKey, const QPoint& ptGlobal) {
    QMenu menu(this);                         // 20261104 ZJH 栈上菜单
    if (!fillRowMenu(menu, strKey)) return;   // 20261104 ZJH 行不在：不弹
    menu.exec(ptGlobal);                      // 20261104 ZJH 在鼠标处弹
}

// 20261104 ZJH 按键找摆着的行
const SideParamPanel::Row* SideParamPanel::rowOf(const QString& strKey) const {
    for (const Row& r : m_vecRows) {
        if (r.tab.strKey == strKey) return &r;   // 20261104 ZJH 就是它
    }
    return nullptr;   // 20261104 ZJH 没有
}

// ---- 20261104 ZJH 用例 ----

QStringList SideParamPanel::groupTitles() const { return m_lstGroupTitles; }   // 20261104 ZJH 摆着的组标题

// 20261104 ZJH 摆着的行的键
QStringList SideParamPanel::rowKeys() const {
    QStringList lst;   // 20261104 ZJH 交回的键
    for (const Row& r : m_vecRows) lst << r.tab.strKey;   // 20261104 ZJH 逐行
    return lst;
}

// 20261104 ZJH 某一行的编辑器
QWidget* SideParamPanel::rowEditor(const QString& strKey) const {
    const Row* p = rowOf(strKey);         // 20261104 ZJH 这一行
    return p ? p->pEditor : nullptr;      // 20261104 ZJH 没有 = 空
}

// 20261104 ZJH 某一行左边名字的全名
QString SideParamPanel::rowNameText(const QString& strKey) const {
    const Row* p = rowOf(strKey);                                   // 20261104 ZJH 这一行
    return p ? p->pName->property("fullName").toString() : QString();   // 20261104 ZJH 全名
}

// 20261104 ZJH 某一行尾巴上的字：单位、小标、开放名
QString SideParamPanel::rowTail(const QString& strKey) const {
    const Row* p = rowOf(strKey);   // 20261104 ZJH 这一行
    if (!p) return QString();       // 20261104 ZJH 没有
    QStringList lst;                // 20261104 ZJH 各段
    for (QLabel* pL : p->pTail->findChildren<QLabel*>()) {   // 20261104 ZJH 尾巴上的标签（单位、小标）
        if (!pL->text().isEmpty()) lst << pL->text();         // 20261104 ZJH 有字的
    }
    if (!p->tab.strExposed.isEmpty()) lst << p->tab.strExposed;   // 20261104 ZJH 开放名（记号只有图，名字在悬停）
    return lst.join(QLatin1Char(' '));   // 20261104 ZJH 空格隔开
}

// 20261104 ZJH 某一行编辑器上此刻的字
QString SideParamPanel::rowValueText(const QString& strKey) const {
    QWidget* pEd = rowEditor(strKey);   // 20261104 ZJH 编辑器
    if (auto* pSpin = qobject_cast<QDoubleSpinBox*>(pEd)) return pSpin->cleanText();   // 20261104 ZJH 数值框里的字
    if (auto* pCombo = qobject_cast<QComboBox*>(pEd)) return pCombo->currentText();    // 20261104 ZJH 下拉的当前项
    if (auto* pCheck = qobject_cast<QCheckBox*>(pEd)) return pCheck->text();           // 20261104 ZJH 开 / 关
    if (auto* pEdit = pEd ? pEd->findChild<QLineEdit*>(QStringLiteral("sideText")) : nullptr) return pEdit->text();   // 20261104 ZJH 文字 / 路径框
    return QString();   // 20261104 ZJH 没有这一行
}

// 20261104 ZJH 改一行（与人操作走编辑器同一个信号）
bool SideParamPanel::editRow(const QString& strKey, const QVariant& value) {
    QWidget* pEd = rowEditor(strKey);   // 20261104 ZJH 编辑器
    if (!pEd) return false;             // 20261104 ZJH 行不在
    if (auto* pSpin = qobject_cast<QDoubleSpinBox*>(pEd)) {   // 20261104 ZJH 数值：框里填好回车
        bool bOk = false;                                     // 20261104 ZJH 是不是数
        const double dValue = value.toDouble(&bOk);           // 20261104 ZJH 要填的数
        if (!bOk) return false;                               // 20261104 ZJH 不是数
        pSpin->setValue(dValue);                              // 20261104 ZJH 同回车交值：值变了发 valueChanged → commitNumber
        emit pSpin->editingFinished();                        // 20261104 ZJH P3 评审第 2 条：同回车——工位级的行停手中的那一下当场交（工具参数行不接它）
        return true;                                          // 20261104 ZJH 交了
    }
    if (auto* pCombo = qobject_cast<QComboBox*>(pEd)) {       // 20261104 ZJH 下拉：选那一项
        const Row* p = rowOf(strKey);                         // 20261104 ZJH 这一行
        const int nIdx = p ? static_cast<int>(p->tab.lstEnumValues.indexOf(value.toString())) : -1;   // 20261104 ZJH 按取值找第几项
        if (nIdx < 0) return false;                           // 20261104 ZJH 不在选项里
        pCombo->setCurrentIndex(nIdx);                        // 20261104 ZJH 选上
        emit pCombo->activated(nIdx);                         // 20261104 ZJH 同人选：activated → 交值
        return true;                                          // 20261104 ZJH 交了
    }
    if (auto* pCheck = qobject_cast<QCheckBox*>(pEd)) {       // 20261104 ZJH 开关：拨到
        if (pCheck->isChecked() == value.toBool()) return true;   // 20261104 ZJH 已经是：不用拨
        pCheck->click();                                      // 20261104 ZJH 同人点（clicked → 交值）
        return true;                                          // 20261104 ZJH 交了
    }
    if (auto* pEdit = pEd->findChild<QLineEdit*>(QStringLiteral("sideText"))) {   // 20261104 ZJH 文字 / 路径
        const Row* p = rowOf(strKey);                         // 20261104 ZJH 这一行
        if (pEdit->isReadOnly()) {                            // 20261104 ZJH 多行：同编辑框点了确定
            if (!p || !p->tab.bMultiLine) return false;       // 20261104 ZJH 行不在；P2 评审第 4 条：摘要行只读、没有编辑框——人改不了，这里也不改
            commitParam(strKey, value.toString());            // 20261104 ZJH 交值
            return true;                                      // 20261104 ZJH 交了
        }
        pEdit->setText(value.toString());                     // 20261104 ZJH 框里填好
        pEdit->setModified(true);                             // 20261104 ZJH 算人改过
        emit pEdit->editingFinished();                        // 20261104 ZJH 同回车：交值
        return true;                                          // 20261104 ZJH 交了
    }
    return false;   // 20261104 ZJH 认不出的编辑器
}

// 20261104 ZJH 某一行右键菜单各项的字（与弹出来的同一份）
QStringList SideParamPanel::rowMenuTexts(const QString& strKey) {
    QMenu menu;                                        // 20261104 ZJH 不弹，只摆
    if (!fillRowMenu(menu, strKey)) return QStringList();   // 20261104 ZJH 行不在
    QStringList lst;                                   // 20261104 ZJH 交回的字
    for (QAction* pAct : menu.actions()) {             // 20261104 ZJH 逐项
        if (!pAct->isSeparator()) lst << pAct->text();  // 20261104 ZJH 分隔线不算
    }
    return lst;   // 20261104 ZJH 交回
}

// 20261104 ZJH 右键「设为配方参数」（与菜单项同一条判定）
bool SideParamPanel::exposeRow(const QString& strKey) {
    const Row* p = rowOf(strKey);   // 20261104 ZJH 这一行
    if (!p || !m_model.bValid || !p->tab.strExposed.isEmpty()) return false;   // 20261104 ZJH 行不在 / 已开放
    if (strKey.startsWith(QLatin1String(kWsStationKeyPrefix))) return false;   // 20261104 ZJH P3a：工位属性的行不能开放
    if (!wsExposeRefusal(flowNow(), m_pRegistry, m_model.strNode, strKey, true).isEmpty()) return false;   // 20261104 ZJH 灰着（流程此刻现取）
    const QString strNode = m_model.strNode;   // 20261104 ZJH 发信号前拷出来（接收方写方案后会重给模型）
    const QString strRef = strKey;             // 20261104 ZJH 同上（调用方给的可能是行里的字段）
    emit exposeRequested(strNode, strRef, true);   // 20261104 ZJH 同菜单项
    return true;   // 20261104 ZJH 发了
}

// 20261104 ZJH P2 评审第 3 条：右键「选引用…」（口径见头文件）
bool SideParamPanel::pickRef(const QString& strKey) {
    const Row* p = rowOf(strKey);   // 20261104 ZJH 这一行
    if (!p || !m_model.bValid || p->tab.nRefFormat < 0 || !m_pRegistry) return false;   // 20261104 ZJH 行不在 / 不是引用格式 / 没注册表：不弹
    const WsParamTab t = p->tab;                  // 20261104 ZJH 拷一份（选择器的嵌套事件循环里这一行可能被重建）
    const QString strNodeAt = m_model.strNode;    // 20261104 ZJH 打开这一刻摆着的工具（回来时换了工具就作废）
    QString strNew;                               // 20261104 ZJH 选择器给回的新值
    // 20261104 ZJH 与工作区页签同一个选择器（候选：上游节点、按这个参数要什么收的上游字段）；流程此刻现取
    if (!wsPickRef(this, flowNow(), *m_pRegistry, strNodeAt, t, &strNew)) return true;   // 20261104 ZJH 取消 / 没改：不写（开过了）
    if (m_model.strNode != strNodeAt || !rowOf(strKey)) return true;                      // 20261104 ZJH 期间换了工具 / 行没了：作废
    commitParam(strKey, strNew);   // 20261104 ZJH 交值：paramEdited → 编辑器那同一条写入口（过引用闸、进撤销栈）
    return true;                   // 20261104 ZJH 开过、写了
}

// 20261104 ZJH 右键「取消开放」
bool SideParamPanel::unexposeRow(const QString& strKey) {
    const Row* p = rowOf(strKey);   // 20261104 ZJH 这一行
    if (!p || !m_model.bValid || p->tab.strExposed.isEmpty()) return false;   // 20261104 ZJH 行不在 / 没开放
    const QString strNode = m_model.strNode;   // 20261104 ZJH 发信号前拷出来（接收方写方案后会重给模型）
    const QString strRef = strKey;             // 20261104 ZJH 同上
    emit unexposeRequested(strNode, strRef, true);   // 20261104 ZJH 同菜单项
    return true;   // 20261104 ZJH 发了
}

QString SideParamPanel::hintText() const { return m_pHint->isHidden() ? QString() : m_strHintFull; }   // 20261104 ZJH 工具说明全文（不露 = 空）
QString SideParamPanel::noteText() const { return m_pNote->isHidden() ? QString() : m_pNote->text(); }   // 20261104 ZJH 说明位置那一句（不露 = 空）
bool SideParamPanel::emptyShown() const { return !m_pEmpty->isHidden(); }                               // 20261104 ZJH 「还没选工具」露着没有
bool SideParamPanel::calibHintShown() const { return !m_pCalib->isHidden(); }                           // 20261104 ZJH 提示露着没有
QString SideParamPanel::calibHintText() const { return calibHintShown() ? m_pCalib->text() : QString(); }   // 20261104 ZJH 提示那句话

// 20261104 ZJH 点「去标定」：不露时点不着
bool SideParamPanel::clickCalib() {
    if (!calibHintShown()) return false;   // 20261104 ZJH 没露
    emit calibRequested();                 // 20261104 ZJH 交宿主（编辑器转运行画面的标定入口）
    return true;                           // 20261104 ZJH 发了
}

}  // namespace quartz::ui
