// 20261019 ZJH Q14a：见 UiPropertyPanel.h 头注
#include "UiPropertyPanel.h"
#include "UiMetrics.h"   // 20261028 ZJH P3-i（审核 V10）：边距 / 间隔取刻度令牌
#include "UiCatalog.h"       // 20261019 ZJH 属性规格、显示名
#include "UiEditSession.h"   // 20261019 ZJH 编辑会话（判据、钳位、撤销）
#include "BoundLookup.h"     // 20261019 ZJH 按钮动作表（allActions / actionKey / actionTitle）
#include "WheelGuard.h"      // 20261019 ZJH 数值框、下拉没焦点不吃滚轮（滚属性表经过时不改值）
#include "DataVizModel.h"    // 20261019 ZJH Q14e：表格单元格属性、拷图
#include "Paths.h"           // 20261019 ZJH Q14e：recipes 根（图片拷进方案资产目录）
#include "UiI18n.h"          // 20261019 ZJH Q14g：可翻的键、译文
#include "I18n.h"            // 20261019 ZJH Q14g：语言代码与给人看的名字
#include "IconNames.h"       // 20261028 ZJH P3-b：小按钮的图标名（清除、上移、下移）
#include "Icons.h"           // 20261028 ZJH P3-b：themedIcon
#include "ThemedWidgets.h"   // 20261028 ZJH P3-h：多选说明收进 ⓘ（withInfoTip）

#include <QApplication>   // 20261019 ZJH focusWidget（交挂着的值）
#include <QCheckBox>
#include <QColorDialog>
#include <QDoubleSpinBox>   // 20261019 ZJH Q14e：小数编辑器
#include <QFileDialog>      // 20261019 ZJH Q14e：选图
#include <QFileInfo>        // 20261019 ZJH Q14e：图片文件名
#include <QFormLayout>      // 20261019 ZJH Q14e：单元格编辑器下面两行
#include <QTableWidget>     // 20261019 ZJH Q14e：单元格编辑器的小表
#include <QComboBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>   // 20261019 ZJH Q14d：视图清单编辑器
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>   // 20261019 ZJH std::max
#include <utility>     // 20261019 ZJH std::as_const
#include <functional>  // 20261019 ZJH Q14e：用例的选图钩子

namespace quartz::ui {

namespace {

// 20261019 ZJH 「（整个工位的判定）」：正常 / 异常灯的结果键下拉第一项（存成空键，同旧「添加控件」小窗）
QString wholeStationText() {
    return QCoreApplication::translate("quartz::ui::UiPropertyPanel", "（整个工位的判定）");   // 20261019 ZJH 下拉第一项的字
}

// 20261019 ZJH Q14c：开放项下拉的第一项「（不连）」（存成空名：标签显示静态文字、灯按工位 / 结果键、参数控件画「—」）
QString noExposeText() {
    return QCoreApplication::translate("quartz::ui::UiPropertyPanel", "（不连）");   // 20261019 ZJH 下拉第一项的字
}

// 20261019 ZJH 编辑器装滚轮守卫（先改焦点策略：缺省 WheelFocus 时 QApplication 在过滤器之前就把焦点给了它）
void guardWheel(QWidget* w) {
    w->setFocusPolicy(Qt::StrongFocus);   // 20261019 ZJH 先改焦点策略（缺省 WheelFocus 时守卫拦不住）
    w->installEventFilter(new WheelGuard(w));   // 20261019 ZJH 装守卫（随编辑器一起删）
}

}   // namespace

// 20261019 ZJH 建两列属性表
UiPropertyPanel::UiPropertyPanel(QWidget* pParent) : QWidget(pParent) {
    auto* pLayout = new QVBoxLayout(this);   // 20261019 ZJH 竖直布局（只放属性表）
    pLayout->setContentsMargins(0, 0, 0, 0);   // 20261019 ZJH 不留边
    m_pTree = new QTreeWidget(this);   // 20261019 ZJH 属性表
    m_pTree->setColumnCount(2);   // 20261019 ZJH 名称 / 值两列
    m_pTree->setHeaderLabels({tr("名称"), tr("值")});   // 20261019 ZJH 表头
    m_pTree->setIndentation(10);   // 20261019 ZJH 分组缩进
    m_pTree->setSelectionMode(QAbstractItemView::NoSelection);   // 20261019 ZJH 行不选中（编辑器自己收焦点）
    m_pTree->header()->setSectionResizeMode(0, QHeaderView::Interactive);   // 20261019 ZJH 不用 ResizeToContents（逐项改时整表重摆很慢，见记忆）
    m_pTree->header()->setStretchLastSection(true);   // 20261019 ZJH 值那一列吃满剩下的宽
    m_pTree->setColumnWidth(0, 96);   // 20261019 ZJH 名称列初始宽
    pLayout->addWidget(m_pTree);   // 20261019 ZJH 放进布局
}

// 20261019 ZJH 接上编辑会话（见头文件）
void UiPropertyPanel::setSession(UiEditSession* pSession) {
    m_pSession = pSession;   // 20261019 ZJH 记下（不持有）
    m_strBuiltKey.clear();   // 20261019 ZJH 换会话：一定重建
    rebuildNow();   // 20261019 ZJH 立刻按新会话建
}

// 20261019 ZJH 工位与结果键目录（见头文件）
void UiPropertyPanel::setCatalog(const QStringList& lstStations, const QHash<QString, QStringList>& mapSources,   // 20261019 ZJH 工位、结果键
                                 const QVector<UiExposeEntry>& vecExposes) {   // 20261019 ZJH 续行：Q14c 开放项目录
    m_lstStations = lstStations;   // 20261019 ZJH 工位下拉
    m_mapSources = mapSources;     // 20261019 ZJH 结果键下拉（按工位）
    m_vecExposes = vecExposes;     // 20261019 ZJH Q14c：开放项下拉
    m_strBuiltKey.clear();   // 20261019 ZJH 目录变了：下一次同步一定重建
}

// 20261019 ZJH 结构键：视图、尺寸、控件数、选中、种类、绑的工位、各视图名与访问权限
QString UiPropertyPanel::structureKey() const {
    if (!m_pSession) return QString();   // 20261019 ZJH 没会话：空键
    const UiView& v = m_pSession->currentView();   // 20261019 ZJH 当前视图
    QStringList lst;   // 20261019 ZJH 结构键的各段
    lst << QString::number(m_pSession->currentViewIndex()) << QString::number(v.sz.width()) << QString::number(v.sz.height())   // 20261019 ZJH 视图下标与工作区尺寸
        << QString::number(v.vecWidgets.size());   // 20261019 ZJH 视图、尺寸（数值框的范围）、控件数（Z 顺序的范围）
    lst << m_pSession->selection().join(QLatin1Char(','));   // 20261019 ZJH 选中（有序）
    for (const QString& strId : m_pSession->selection()) {   // 20261019 ZJH 种类与工位（结果键下拉的列表跟工位走）
        if (const UiWidget* w = v.find(strId)) lst << w->strKind << w->mapProps.value(QStringLiteral("station")).toString();   // 20261019 ZJH 每个选中的种类与工位
    }
    // 20261019 ZJH 视图表：没选中时运行视图下拉、选中时目标视图下拉 / 视图清单都列视图名（评审 A-M1：原来只在没选中时带，选着对话框按钮改名 / 删视图下拉不重建）
    for (const UiView& vw : m_pSession->doc().vecViews) {   // 20261019 ZJH 编号=名字:访问权限（Q14d：运行视图下拉按访问权限列，权限变了要重建）
        lst << vw.strId + QLatin1Char('=') + vw.strName + QLatin1Char(':') + uiAccessKey(vw.access(Role::Operator)) + uiAccessKey(vw.access(Role::Engineer))   // 20261019 ZJH 一段
                   + uiAccessKey(vw.access(Role::Admin));   // 20261019 ZJH 续行：管理员
    }
    return lst.join(QLatin1Char('|'));   // 20261019 ZJH 连成一串
}

// 20261019 ZJH 会话变了（见头文件）
void UiPropertyPanel::syncFromSession() {
    if (!m_pSession) return;   // 20261019 ZJH 没会话：不动
    if (structureKey() != m_strBuiltKey) { scheduleRebuild(); return; }   // 20261019 ZJH 结构变了：推迟一拍重建（不在编辑器自己的信号里删它）
    refreshValues();   // 20261019 ZJH 结构没变：原地刷值
}

// 20261019 ZJH 推迟一拍重建（见头文件）
void UiPropertyPanel::scheduleRebuild() {
    if (m_bRebuildQueued) return;   // 20261019 ZJH 已经排着：不重复排
    m_bRebuildQueued = true;   // 20261019 ZJH 记下：已排着
    QTimer::singleShot(0, this, [this] {   // 20261019 ZJH 下一轮事件循环再建（此刻可能正在某个编辑器自己的信号里）
        m_bRebuildQueued = false;   // 20261019 ZJH 这一拍到了
        rebuild();   // 20261019 ZJH 整棵重建
    });
}

// 20261019 ZJH 立刻重建（见头文件）
void UiPropertyPanel::rebuildNow() {
    m_bRebuildQueued = false;   // 20261019 ZJH 排着的那一拍到时会再判一次结构键（相同就只刷值），不必撤
    rebuild();   // 20261019 ZJH 整棵重建
}

// 20261019 ZJH 打了没交的字先交（见头文件）
void UiPropertyPanel::commitPending() {
    QWidget* pFocus = QApplication::focusWidget();   // 20261019 ZJH 此刻拿焦点的部件
    if (pFocus && m_pTree->isAncestorOf(pFocus)) pFocus->clearFocus();   // 20261019 ZJH 在属性表里：清焦点 = 失焦，数值框 / 文字框照常交值（交给此刻还没换的目标）
}

// 20261019 ZJH 加一个分组行
QTreeWidgetItem* UiPropertyPanel::addGroup(const QString& strTitle) {
    auto* pItem = new QTreeWidgetItem(m_pTree);   // 20261019 ZJH 分组行
    pItem->setText(0, strTitle);   // 20261019 ZJH 分组名
    QFont f = pItem->font(0);   // 20261019 ZJH 分组名用粗体
    f.setBold(true);   // 20261019 ZJH 加粗
    pItem->setFont(0, f);   // 20261019 ZJH 设回去
    pItem->setFirstColumnSpanned(true);   // 20261019 ZJH 分组行横跨两列
    pItem->setExpanded(true);   // 20261019 ZJH 缺省展开
    return pItem;   // 20261019 ZJH 返回分组行
}

// 20261019 ZJH 加一行：名称 + 编辑器
void UiPropertyPanel::addRow(QTreeWidgetItem* pGroup, const QString& strTitle, const QString& strKey, QWidget* pEditor) {
    auto* pItem = new QTreeWidgetItem(pGroup);   // 20261019 ZJH 一行：名称 + 编辑器
    pItem->setText(0, strTitle);   // 20261019 ZJH 名称
    pItem->setToolTip(0, strTitle);   // 20261019 ZJH 名称太长时悬停看全文
    m_pTree->setItemWidget(pItem, 1, pEditor);   // 20261019 ZJH 编辑器放进值那一列
    if (!strKey.isEmpty()) m_mapEditors.insert(strKey, pEditor);   // 20261019 ZJH 有键才记（只读的标签不记）
}

// 20261019 ZJH 按此刻的选中整棵重建（见头文件）
void UiPropertyPanel::rebuild() {
    // 20261019 ZJH 评审 A-I3：拆旧编辑器前先挡信号——clear() 释放编辑器时先 hide，拿着焦点的那个会失焦、把打了没交的字交出来，
    // 而此刻会话已经换了视图 / 选中，交上去就落到别的视图 / 控件上。迟到的交值一律丢弃（设计页换目标之前已经 commitPending 过）
    for (QWidget* pEd : std::as_const(m_mapEditors)) {   // 20261019 ZJH 每个编辑器
        pEd->blockSignals(true);   // 20261019 ZJH 自己
        for (QObject* pChild : pEd->findChildren<QObject*>()) pChild->blockSignals(true);   // 20261019 ZJH 里面的文字框（颜色编辑器、可手填的下拉）
    }
    m_mapEditors.clear();   // 20261019 ZJH 旧编辑器随表一起删，表也清掉
    m_mapKind.clear();   // 20261019 ZJH 种类表清掉
    m_pTree->clear();   // 20261019 ZJH 连同行上的编辑器一起删（此刻不在任何编辑器的信号里：重建是推迟一拍来的）
    m_strBuiltKey = structureKey();   // 20261019 ZJH 记下这次的结构键
    if (!m_pSession) return;   // 20261019 ZJH 没会话：空表
    const UiView& v = m_pSession->currentView();   // 20261019 ZJH 当前视图
    const QStringList& lstSel = m_pSession->selection();   // 20261019 ZJH 选中
    if (lstSel.isEmpty()) {   // 20261019 ZJH 没选中：工作区 + 运行视图
        // 20261019 ZJH 没选中：工作区 + 运行视图（MERLIC：点工作区空白处显示工作区自己的属性）
        QTreeWidgetItem* pWs = addGroup(tr("工作区"));
        auto* pName = new QLineEdit(m_pTree);   // 20261019 ZJH 视图名
        connect(pName, &QLineEdit::editingFinished, this, [this, pName] {   // 20261019 ZJH 打完名字回车 / 离开时交
            if (pName->text().trimmed() != currentValue(QStringLiteral("view:name")).toString()) apply(QStringLiteral("view:name"), pName->text());   // 20261019 ZJH 变了才交
        });
        addRow(pWs, tr("名称"), QStringLiteral("view:name"), pName);   // 20261019 ZJH 名称行
        for (const QString& strLang : i18n::languageCodes()) {   // 20261019 ZJH Q14g（R4）：视图名的译文（每种非源语言一行）
            if (strLang == uiSourceLanguage()) continue;   // 20261019 ZJH 源语言就是上面那一行
            const QString strKey = QStringLiteral("viewtr:") + strLang;   // 20261019 ZJH 编辑器键 viewtr:<语言>
            addRow(pWs, tr("名称（%1）").arg(i18n::languageName(strLang)), strKey, makeTrEditor(strKey));   // 20261019 ZJH 一行：名称（English）
        }
        addRow(pWs, tr("宽"), QStringLiteral("view:w"), makeIntEditor(QStringLiteral("view:w"), kUiViewMinW, kUiViewMaxW));   // 20261019 ZJH 工作区宽（200–7680）
        addRow(pWs, tr("高"), QStringLiteral("view:h"), makeIntEditor(QStringLiteral("view:h"), kUiViewMinH, kUiViewMaxH));   // 20261019 ZJH 工作区高（150–4320）
        addRow(pWs, tr("背景色"), QStringLiteral("view:bg"), makeColorEditor(QStringLiteral("view:bg")));   // 20261019 ZJH 背景色（空 = 跟主题）
        addRow(pWs, tr("背景图"), QStringLiteral("view:bgImage"), makeImageEditor(QStringLiteral("view:bgImage")));   // 20261019 ZJH Q14e（R7）：背景图
        addRow(pWs, tr("背景图 X"), QStringLiteral("view:bgX"), makeIntEditor(QStringLiteral("view:bgX"), -kUiViewMaxW, kUiViewMaxW));   // 20261019 ZJH Q14e：偏移 X（设计像素）
        addRow(pWs, tr("背景图 Y"), QStringLiteral("view:bgY"), makeIntEditor(QStringLiteral("view:bgY"), -kUiViewMaxH, kUiViewMaxH));   // 20261019 ZJH Q14e：偏移 Y
        QTreeWidgetItem* pRun = addGroup(tr("运行视图"));   // 20261019 ZJH 运行视图分组
        for (Role r : {Role::Operator, Role::Engineer, Role::Admin}) {   // 20261019 ZJH 三种角色各选一个视图（R3）
            auto* pCombo = new QComboBox(m_pTree);   // 20261019 ZJH 这个角色的运行视图下拉
            guardWheel(pCombo);   // 20261019 ZJH 没焦点不吃滚轮
            for (const UiView& vw : m_pSession->doc().vecViews) {   // 20261019 ZJH 列视图（显示名字，数据是编号）
                if (vw.access(r) != UiAccess::None) pCombo->addItem(vw.strName, vw.strId);   // 20261019 ZJH Q14d（R10）：只列这个角色能访问的
            }
            const QString strKey = QStringLiteral("run:") + roleKey(r);   // 20261019 ZJH 编辑器键 run:<角色键>
            connect(pCombo, &QComboBox::currentIndexChanged, this, [this, pCombo, strKey](int) { apply(strKey, pCombo->currentData()); });   // 20261019 ZJH 选了就交
            addRow(pRun, roleDisplayName(r), strKey, pCombo);   // 20261019 ZJH 一行：角色名 + 下拉
        }
        // 20261019 ZJH Q14d（设计 R1 / R10）：这个视图对三种角色的访问权限（照 MERLIC 用户管理里每个视图一行的三档）
        QTreeWidgetItem* pAccess = addGroup(tr("访问权限"));   // 20261019 ZJH 访问权限分组
        for (Role r : {Role::Operator, Role::Engineer, Role::Admin}) {   // 20261019 ZJH 三种角色各一行
            auto* pCombo = new QComboBox(m_pTree);   // 20261019 ZJH 三档下拉
            guardWheel(pCombo);   // 20261019 ZJH 没焦点不吃滚轮
            for (UiAccess a : {UiAccess::None, UiAccess::Read, UiAccess::Write}) pCombo->addItem(uiAccessTitle(a), uiAccessKey(a));   // 20261019 ZJH 不能访问 / 只读 / 读写
            const QString strKey = QStringLiteral("access:") + roleKey(r);   // 20261019 ZJH 编辑器键 access:<角色键>
            connect(pCombo, &QComboBox::currentIndexChanged, this, [this, pCombo, strKey](int) { apply(strKey, pCombo->currentData()); });   // 20261019 ZJH 选了就交
            addRow(pAccess, roleDisplayName(r), strKey, pCombo);   // 20261019 ZJH 一行：角色名 + 下拉
        }
    } else if (lstSel.size() > 1) {
        // 20261019 ZJH 多选：选了几个 + 一排对齐按钮（设计 R10；评审 A-1：原来只有一句话）
        QTreeWidgetItem* pG = addGroup(tr("选中"));
        // 20261028 ZJH P3-h（设计 §8，审核 V13）：格里只留「N 个控件」，括号里怎么对齐、怎么改层次的说明连同原句收进它后面的 ⓘ（原来整句折行常驻在窄栏里）
        auto* pLbl = new QLabel(tr("%1 个控件").arg(lstSel.size()), m_pTree);   // 20261019 ZJH 说选了几个
        // 20261028 ZJH 一行：数目 + ⓘ（原句原样）
        addRow(pG, tr("数目"), QString(), withInfoTip(pLbl, tr("%1 个控件（以最后选中的为准对齐；改层次用右键菜单）").arg(lstSel.size()), m_pTree));
        auto* pAlignBox = new QWidget(m_pTree);         // 20261019 ZJH 一排六颗对齐按钮
        auto* pAlignLay = new QHBoxLayout(pAlignBox);   // 20261019 ZJH 横排
        pAlignLay->setContentsMargins(0, 0, 0, 0);      // 20261019 ZJH 不留边
        pAlignLay->setSpacing(uiTokens().nSpace1);                       // 20261019 ZJH 间距 2（20261028 ZJH P3-i：取刻度令牌，原 setSpacing(2)）
        struct AlignBtn { QString strText; QString strTip; UiAlign eAlign; };   // 20261019 ZJH 一颗：字、悬停说明、对齐方式
        const QVector<AlignBtn> vecAlign = {{tr("左"), tr("左对齐"), UiAlign::Left}, {tr("横中"), tr("水平居中"), UiAlign::HCenter},   // 20261019 ZJH 横向三种
                                            {tr("右"), tr("右对齐"), UiAlign::Right}, {tr("顶"), tr("顶对齐"), UiAlign::Top},   // 20261019 ZJH 右 / 顶
                                            {tr("竖中"), tr("垂直居中"), UiAlign::VCenter}, {tr("底"), tr("底对齐"), UiAlign::Bottom}};   // 20261019 ZJH 竖向三种
        for (const AlignBtn& b : vecAlign) {   // 20261019 ZJH 逐颗建
            auto* pBtn = new QToolButton(pAlignBox);   // 20261019 ZJH 对齐按钮（QToolButton 没有 80 px 下限）
            pBtn->setText(b.strText);   // 20261019 ZJH 按钮字
            pBtn->setToolTip(b.strTip);   // 20261019 ZJH 悬停说明
            pBtn->setObjectName(QStringLiteral("align%1").arg(static_cast<int>(b.eAlign)));   // 20261019 ZJH 用例按它找（i18n: skip）
            const UiAlign e = b.eAlign;   // 20261019 ZJH 这一颗的对齐方式
            connect(pBtn, &QToolButton::clicked, this, [this, e] {   // 20261019 ZJH 点了就对齐（结构不变：设计页回调原地刷值）
                if (m_pSession && m_pSession->alignSelected(e)) emit changed();   // 20261019 ZJH 对齐成了：设计页全部跟上、排存盘
            });
            pAlignLay->addWidget(pBtn);   // 20261019 ZJH 放进这一排
        }
        pAlignLay->addStretch(1);   // 20261019 ZJH 靠左
        addRow(pG, tr("对齐"), QString(), pAlignBox);   // 20261019 ZJH 一行：对齐
    } else if (const UiWidget* w = v.find(lstSel.first())) {
        // 20261019 ZJH 选中一个：控件 + 位置 + 种类属性
        QTreeWidgetItem* pInfo = addGroup(tr("控件"));
        auto* pKindLbl = new QLabel(uiKindTitle(w->strKind), m_pTree);   // 20261019 ZJH 种类名（只读）
        addRow(pInfo, tr("种类"), QString(), pKindLbl);   // 20261019 ZJH 一行：种类
        auto* pIdLbl = new QLabel(w->strId, m_pTree);   // 20261019 ZJH 编号（只读）
        pIdLbl->setTextInteractionFlags(Qt::TextSelectableByMouse);   // 20261019 ZJH 编号可以选中复制
        addRow(pInfo, tr("编号"), QString(), pIdLbl);   // 20261019 ZJH 一行：编号
        QTreeWidgetItem* pGeom = addGroup(tr("位置"));   // 20261019 ZJH 位置分组
        addRow(pGeom, QStringLiteral("X"), QStringLiteral("geom:x"), makeIntEditor(QStringLiteral("geom:x"), 0, v.sz.width() - 1));   // 20261019 ZJH X（0 到工作区宽 − 1）
        addRow(pGeom, QStringLiteral("Y"), QStringLiteral("geom:y"), makeIntEditor(QStringLiteral("geom:y"), 0, v.sz.height() - 1));   // 20261019 ZJH Y（0 到工作区高 − 1）
        addRow(pGeom, tr("宽"), QStringLiteral("geom:w"), makeIntEditor(QStringLiteral("geom:w"), 1, v.sz.width()));   // 20261019 ZJH 宽（1 到工作区宽；会话再钳最小尺寸）
        addRow(pGeom, tr("高"), QStringLiteral("geom:h"), makeIntEditor(QStringLiteral("geom:h"), 1, v.sz.height()));   // 20261019 ZJH 高（1 到工作区高）
        addRow(pGeom, tr("Z 顺序"), QStringLiteral("geom:z"), makeIntEditor(QStringLiteral("geom:z"), 0, std::max(0, static_cast<int>(v.vecWidgets.size()) - 1)));   // 20261019 ZJH Z 顺序（0 到控件数 − 1）
        if (const UiKindSpec* pSpec = uiKindSpec(w->strKind)) {   // 20261019 ZJH 种类属性：按规格里的分组、按出现顺序
            QHash<QString, QTreeWidgetItem*> mapGroups;   // 20261019 ZJH 分组名 → 分组行
            for (const UiPropSpec& p : pSpec->vecProps) {   // 20261019 ZJH 种类的每个属性（按规格顺序）
                const QString strGroup = uiPropGroupTitle(p);   // 20261019 ZJH 它的分组名
                QTreeWidgetItem* pG = mapGroups.value(strGroup, nullptr);   // 20261019 ZJH 这个分组建过没有
                if (!pG) { pG = addGroup(strGroup); mapGroups.insert(strGroup, pG); }   // 20261019 ZJH 没建过：建
                const QString strKey = QStringLiteral("prop:") + QLatin1String(p.szKey);   // 20261019 ZJH 编辑器键 prop:<属性键>
                m_mapKind.insert(strKey, w->strKind);   // 20261019 ZJH 记下种类（取规格用）
                addRow(pG, uiPropTitle(p), strKey, makeEditor(strKey, &p, w->strKind));   // 20261019 ZJH 一行：属性名 + 编辑器
            }
        }
        QStringList lstTrKeys = uiTranslatableKeys(w->strKind, w->mapProps);   // 20261019 ZJH Q14g（R4）：此刻可翻的键
        // 20261019 ZJH 单元格的译文在单元格编辑器里（跟着选中的格子）；这里只列文字属性——它们跟种类走、不随编辑增减，结构不变
        lstTrKeys.erase(std::remove_if(lstTrKeys.begin(), lstTrKeys.end(), [](const QString& s) { return s.startsWith(QLatin1String("cells:")); }), lstTrKeys.end());
        if (!lstTrKeys.isEmpty()) {   // 20261019 ZJH 有可翻的：「翻译」组（每种非源语言 × 每个键一行）
            QTreeWidgetItem* pTr = addGroup(tr("翻译"));   // 20261019 ZJH 翻译分组
            for (const QString& strLang : i18n::languageCodes()) {   // 20261019 ZJH 每种非源语言
                if (strLang == uiSourceLanguage()) continue;   // 20261019 ZJH 源语言就是上面的属性
                for (const QString& strTrKey : lstTrKeys) {   // 20261019 ZJH 每个可翻的键
                    const QString strKey = QStringLiteral("tr:") + strLang + QLatin1Char(':') + strTrKey;   // 20261019 ZJH 编辑器键 tr:<语言>:<键>
                    addRow(pTr, trRowTitle(w->strKind, strTrKey, strLang), strKey, makeTrEditor(strKey));   // 20261019 ZJH 一行：「文字（English）」
                }
            }
        }
    }
    refreshValues();   // 20261019 ZJH 把值填进刚建的编辑器
}

// 20261019 ZJH 整数编辑器
QWidget* UiPropertyPanel::makeIntEditor(const QString& strKey, int nMin, int nMax) {
    auto* pSpin = new QSpinBox(m_pTree);   // 20261019 ZJH 数值框
    pSpin->setRange(nMin, std::max(nMin, nMax));   // 20261019 ZJH 范围（上限不小于下限）
    pSpin->setKeyboardTracking(false);   // 20261019 ZJH 打字时不逐位生效（回车 / 离开才交）——否则打「120」会先交 1、12
    guardWheel(pSpin);   // 20261019 ZJH 没焦点不吃滚轮
    connect(pSpin, &QSpinBox::valueChanged, this, [this, strKey](int n) { apply(strKey, n); });   // 20261019 ZJH 值一变就交
    return pSpin;   // 20261019 ZJH 返回数值框
}

// 20261019 ZJH 颜色编辑器
QWidget* UiPropertyPanel::makeColorEditor(const QString& strKey) {
    auto* pBox = new QWidget(m_pTree);   // 20261019 ZJH 颜色：文字框（#rrggbb，空 = 跟主题）+「…」取色 +「×」回到跟主题
    auto* pH = new QHBoxLayout(pBox);   // 20261019 ZJH 横排：文字框 + 两颗小按钮
    pH->setContentsMargins(0, 0, 0, 0);   // 20261019 ZJH 不留边
    pH->setSpacing(uiTokens().nSpace1);   // 20261019 ZJH 间距 2（20261028 ZJH P3-i：取刻度令牌，原 setSpacing(2)）
    auto* pEdit = new QLineEdit(pBox);   // 20261019 ZJH 颜色文字框
    pEdit->setObjectName(QStringLiteral("colorEdit"));   // 20261019 ZJH 对象名（刷新时按它找）
    pEdit->setPlaceholderText(tr("跟主题"));   // 20261019 ZJH 空着时显示「跟主题」
    auto* pPick = new QToolButton(pBox);   // 20261019 ZJH 取色按钮
    pPick->setText(QStringLiteral("…"));   // 20261019 ZJH 「…」
    pPick->setToolTip(tr("选颜色"));   // 20261019 ZJH 悬停说明
    auto* pClear = new QToolButton(pBox);   // 20261019 ZJH 清除按钮
    pClear->setIcon(themedIcon(QString::fromLatin1(icons::kClose)));   // 20261028 ZJH P3-b：清除图标（原「×」字）
    pClear->setIconSize(QSize(16, 16));                                 // 20261028 ZJH 16 逻辑像素
    pClear->setToolTip(tr("回到跟主题"));   // 20261019 ZJH 悬停说明
    pClear->setAccessibleName(pClear->toolTip());                       // 20261028 ZJH 只有图标：读屏说的与悬停同一句
    pH->addWidget(pEdit, 1);   // 20261019 ZJH 文字框吃满
    pH->addWidget(pPick);   // 20261019 ZJH 取色
    pH->addWidget(pClear);   // 20261019 ZJH 清除
    connect(pEdit, &QLineEdit::editingFinished, this, [this, pEdit, strKey] {   // 20261019 ZJH 打完回车 / 离开时交
        if (pEdit->text().trimmed().toLower() != currentValue(strKey).toString()) apply(strKey, pEdit->text().trimmed());   // 20261019 ZJH 变了才交
    });
    connect(pPick, &QToolButton::clicked, this, [this, pEdit, strKey] {   // 20261019 ZJH 点「…」取色
        const QColor c = QColorDialog::getColor(QColor(pEdit->text()), this, tr("选颜色"));   // 20261019 ZJH 模态取色（取消返回无效色）
        if (c.isValid()) apply(strKey, c.name());   // 20261019 ZJH 取消返回无效色：不改
    });
    connect(pClear, &QToolButton::clicked, this, [this, strKey] { apply(strKey, QString()); });   // 20261019 ZJH 点「×」：回到跟主题
    return pBox;   // 20261019 ZJH 返回颜色编辑器
}

// 20261019 ZJH 按属性类型建编辑器并接信号
QWidget* UiPropertyPanel::makeEditor(const QString& strKey, const UiPropSpec* pSpec, const QString& strKind) {
    switch (pSpec->eType) {   // 20261019 ZJH 按类型
    case UiPropType::Int:   // 20261019 ZJH 整数
        return makeIntEditor(strKey, pSpec->nMin, pSpec->nMax);   // 20261019 ZJH 数值框（规格的范围）
    case UiPropType::Color:   // 20261019 ZJH 颜色
        return makeColorEditor(strKey);   // 20261019 ZJH 颜色编辑器
    case UiPropType::Bool: {   // 20261019 ZJH 布尔
        auto* pCheck = new QCheckBox(m_pTree);   // 20261019 ZJH 勾选
        connect(pCheck, &QCheckBox::toggled, this, [this, strKey](bool b) { apply(strKey, b); });   // 20261019 ZJH 勾了就交
        return pCheck;   // 20261019 ZJH 交出去
    }
    case UiPropType::Enum: {   // 20261019 ZJH 枚举
        auto* pCombo = new QComboBox(m_pTree);   // 20261019 ZJH 固定下拉
        guardWheel(pCombo);   // 20261019 ZJH 没焦点不吃滚轮
        for (int i = 0; i < pSpec->lstEnumKeys.size(); ++i) pCombo->addItem(uiEnumTitle(*pSpec, i), pSpec->lstEnumKeys.at(i));   // 20261019 ZJH 显示名 + 存盘值
        connect(pCombo, &QComboBox::currentIndexChanged, this, [this, pCombo, strKey](int) { apply(strKey, pCombo->currentData()); });   // 20261019 ZJH 选了就交
        return pCombo;   // 20261019 ZJH 交出去
    }
    case UiPropType::Action: {   // 20261019 ZJH 按钮动作
        auto* pCombo = new QComboBox(m_pTree);   // 20261019 ZJH 动作下拉
        guardWheel(pCombo);   // 20261019 ZJH 没焦点不吃滚轮
        for (BoundAction a : allActions()) pCombo->addItem(actionTitle(a), actionKey(a));   // 20261019 ZJH 全部动作（Q14b 起四个：加了金标巡检）
        connect(pCombo, &QComboBox::currentIndexChanged, this, [this, pCombo, strKey](int) { apply(strKey, pCombo->currentData()); });   // 20261019 ZJH 选了就交
        return pCombo;   // 20261019 ZJH 交出去
    }
    case UiPropType::Station:   // 20261019 ZJH 工位
    case UiPropType::Source:   // 20261019 ZJH 结果键
    case UiPropType::Expose: {   // 20261019 ZJH Q14c：开放项（同一种可手填下拉）
        // 20261019 ZJH 工位 / 结果键：可手填的下拉（方案还没跑过时结果键列表是空的，现场照样能先填上）
        auto* pCombo = new QComboBox(m_pTree);
        pCombo->setEditable(true);   // 20261019 ZJH 可手填
        pCombo->setInsertPolicy(QComboBox::NoInsert);   // 20261019 ZJH 手填的不加进列表
        guardWheel(pCombo);   // 20261019 ZJH 没焦点不吃滚轮
        if (pSpec->eType == UiPropType::Station) {   // 20261019 ZJH 工位下拉
            for (const QString& s : m_lstStations) pCombo->addItem(s, s);   // 20261019 ZJH 本机工位
        } else if (pSpec->eType == UiPropType::Expose) {   // 20261019 ZJH Q14c：开放项下拉——只列这个种类能连的（设计 R1）
            // 20261019 ZJH 评审 A-11：不就地补全——开放项还没建时手填「Gain」，下拉里有「Gain2 — …」会被补成后者、回车就连错
            pCombo->setCompleter(nullptr);
            pCombo->addItem(noExposeText(), QString());   // 20261019 ZJH 第一项：不连
            for (const UiExposeEntry& e : m_vecExposes) {   // 20261019 ZJH 本机工位的开放项（工位顺序）
                if (exposeFitsKind(strKind, e)) pCombo->addItem(uiExposeEntryText(e), e.strName);   // 20261019 ZJH 合用的才列：显示「名字 — 工位 · 种类 类型」、存名字
            }
        } else {
            if (strKind == QLatin1String(PanelId::kIndicator)) pCombo->addItem(wholeStationText(), QString());   // 20261019 ZJH 灯：空键 = 整个工位
            const UiWidget* w = m_pSession->currentView().find(m_pSession->primary());   // 20261019 ZJH 选中的那个控件
            const QString strStation = w ? w->mapProps.value(QStringLiteral("station")).toString() : QString();   // 20261019 ZJH 它绑的工位
            for (const QString& s : m_mapSources.value(strStation)) pCombo->addItem(s, s);   // 20261019 ZJH 这个工位见过的结果键
        }
        // 20261019 ZJH 选了下拉里的一项：交它的数据（「整个工位的判定」→ 空键）；手填完回车 / 离开：交文字本身
        connect(pCombo, &QComboBox::activated, this, [this, pCombo, strKey](int nIdx) { apply(strKey, pCombo->itemData(nIdx)); });
        connect(pCombo->lineEdit(), &QLineEdit::editingFinished, this, [this, pCombo, strKey] {   // 20261019 ZJH 手填完回车 / 离开时交
            const QString strText = pCombo->currentText().trimmed();   // 20261019 ZJH 框里的字
            const int nIdx = pCombo->findText(strText);   // 20261019 ZJH 是不是下拉里的一项
            const QString strValue = nIdx >= 0 ? pCombo->itemData(nIdx).toString() : strText;   // 20261019 ZJH 是：交那一项的数据；不是：交字本身
            if (strValue != currentValue(strKey).toString()) apply(strKey, strValue);   // 20261019 ZJH 变了才交
        });
        return pCombo;   // 20261019 ZJH 交出去
    }
    case UiPropType::Text: {   // 20261019 ZJH 文字
        auto* pEdit = new QLineEdit(m_pTree);   // 20261019 ZJH 单行文字框
        connect(pEdit, &QLineEdit::editingFinished, this, [this, pEdit, strKey] {   // 20261019 ZJH 打完回车 / 离开时交
            if (pEdit->text() != currentValue(strKey).toString()) apply(strKey, pEdit->text());   // 20261019 ZJH 变了才交
        });
        return pEdit;   // 20261019 ZJH 交出去
    }
    case UiPropType::View: {   // 20261019 ZJH Q14d（设计 R5）：对话框按钮的目标视图
        auto* pCombo = new QComboBox(m_pTree);   // 20261019 ZJH 固定下拉
        guardWheel(pCombo);   // 20261019 ZJH 没焦点不吃滚轮
        pCombo->addItem(tr("（关闭本对话框）"), QString());   // 20261019 ZJH 第一项：目标空 = 关闭它所在的对话框
        const QString strHere = m_pSession->currentView().strId;   // 20261019 ZJH 按钮所在的视图（不列：自己弹自己没意义）
        for (const UiView& vw : m_pSession->doc().vecViews) {   // 20261019 ZJH 文档里的视图
            if (vw.strId != strHere) pCombo->addItem(vw.strName, vw.strId);   // 20261019 ZJH 显示名字、存编号
        }
        const QString strNow = currentValue(strKey).toString();   // 20261019 ZJH 此刻的目标
        if (!strNow.isEmpty() && pCombo->findData(strNow) < 0) {   // 20261019 ZJH 评审 A-M1 / B-10：目标不在列表里（删掉了 / 指着自己）——另列一项，不显示成「关闭」
            const UiView* pV = m_pSession->doc().view(strNow);   // 20261019 ZJH 还在（指着自己）就用名字
            pCombo->addItem(pV ? pV->strName : tr("（找不到「%1」）").arg(strNow), strNow);   // 20261019 ZJH 与视图清单同一个写法
        }
        connect(pCombo, &QComboBox::currentIndexChanged, this, [this, pCombo, strKey](int) { apply(strKey, pCombo->currentData()); });   // 20261019 ZJH 选了就交
        return pCombo;   // 20261019 ZJH 交出去
    }
    case UiPropType::ViewList:   // 20261019 ZJH Q14d（设计 R6）：选项卡视图的选定的视图
        return makeViewListEditor(strKey);   // 20261019 ZJH 勾选列表 + 上下移
    case UiPropType::Real:   // 20261019 ZJH Q14e：小数
        return makeRealEditor(strKey, *pSpec);   // 20261019 ZJH 数字框
    case UiPropType::Image:   // 20261019 ZJH Q14e：图片
        return makeImageEditor(strKey);   // 20261019 ZJH 文件名 + 选图 + 去掉
    case UiPropType::Cells:   // 20261019 ZJH Q14e：表格单元格
        return makeCellsEditor(strKey, strKind);   // 20261019 ZJH 小表 + 文字 + 开放项
    }
    return new QLabel(m_pTree);   // 20261019 ZJH 不会到这里（枚举已穷举）
}

// 20261019 ZJH Q14d：视图清单编辑器（见头文件）
QWidget* UiPropertyPanel::makeViewListEditor(const QString& strKey) {
    auto* pBox = new QWidget(m_pTree);   // 20261019 ZJH 列表 + 一列按钮
    auto* pLay = new QHBoxLayout(pBox);   // 20261019 ZJH 横排
    pLay->setContentsMargins(0, 0, 0, 0);   // 20261019 ZJH 不留边
    auto* pList = new QListWidget(pBox);   // 20261019 ZJH 勾选列表
    pList->setObjectName(QStringLiteral("viewList"));   // 20261019 ZJH writeBack 按名字认
    pList->setMaximumHeight(110);   // 20261019 ZJH 属性栏里不占太高（多了滚）
    pLay->addWidget(pList, 1);   // 20261019 ZJH 列表占满
    auto* pBtns = new QVBoxLayout();   // 20261019 ZJH 上移 / 下移
    auto* pUp = new QToolButton(pBox);   // 20261019 ZJH 上移
    pUp->setIcon(themedIcon(QString::fromLatin1(icons::kArrowUp)));   // 20261028 ZJH P3-b：上移图标（原 ↑ 字）
    pUp->setIconSize(QSize(16, 16));                                   // 20261028 ZJH 16 逻辑像素
    pUp->setToolTip(tr("上移（页签往前）"));   // 20261019 ZJH 悬停
    pUp->setAccessibleName(pUp->toolTip());                            // 20261028 ZJH 只有图标：读屏说的与悬停同一句
    pUp->setObjectName(QStringLiteral("viewListUp"));   // 20261019 ZJH 用例认
    auto* pDown = new QToolButton(pBox);   // 20261019 ZJH 下移
    pDown->setIcon(themedIcon(QString::fromLatin1(icons::kArrowDown)));   // 20261028 ZJH P3-b：下移图标（原 ↓ 字）
    pDown->setIconSize(QSize(16, 16));                                     // 20261028 ZJH 16 逻辑像素
    pDown->setToolTip(tr("下移（页签往后）"));   // 20261019 ZJH 悬停
    pDown->setAccessibleName(pDown->toolTip());                            // 20261028 ZJH 只有图标：读屏说的与悬停同一句
    pDown->setObjectName(QStringLiteral("viewListDown"));   // 20261019 ZJH 用例认
    pBtns->addWidget(pUp);   // 20261019 ZJH 上
    pBtns->addWidget(pDown);   // 20261019 ZJH 下
    pBtns->addStretch(1);   // 20261019 ZJH 顶上对齐
    pLay->addLayout(pBtns);   // 20261019 ZJH 放进横排
    // 20261019 ZJH 交此刻勾上的（按列表里的先后）
    const auto fnCommit = [this, pList, strKey] {
        QStringList lst;   // 20261019 ZJH 勾上的编号
        for (int i = 0; i < pList->count(); ++i) {   // 20261019 ZJH 按先后
            if (pList->item(i)->checkState() == Qt::Checked) lst << pList->item(i)->data(Qt::UserRole).toString();   // 20261019 ZJH 勾上的才收
        }
        if (lst != currentValue(strKey).toStringList()) apply(strKey, lst);   // 20261019 ZJH 变了才交
    };
    connect(pList, &QListWidget::itemChanged, this, [fnCommit](QListWidgetItem*) { fnCommit(); });   // 20261019 ZJH 勾了 / 去勾就交
    const auto fnMove = [pList, fnCommit](int nDelta) {   // 20261019 ZJH 把当前行挪一格再交
        const int nRow = pList->currentRow();   // 20261019 ZJH 当前行
        const int nTo = nRow + nDelta;   // 20261019 ZJH 目标行
        if (nRow < 0 || nTo < 0 || nTo >= pList->count()) return;   // 20261019 ZJH 挪不动
        const QSignalBlocker blk(pList);   // 20261019 ZJH 挪的时候不发勾选变了
        QListWidgetItem* pItem = pList->takeItem(nRow);   // 20261019 ZJH 摘下
        pList->insertItem(nTo, pItem);   // 20261019 ZJH 放到目标行
        pList->setCurrentRow(nTo);   // 20261019 ZJH 跟着选中
        fnCommit();   // 20261019 ZJH 交（只有勾上的先后算数）
    };
    connect(pUp, &QToolButton::clicked, this, [fnMove] { fnMove(-1); });   // 20261019 ZJH 上移
    connect(pDown, &QToolButton::clicked, this, [fnMove] { fnMove(1); });   // 20261019 ZJH 下移
    return pBox;   // 20261019 ZJH 交出去
}

// 20261019 ZJH Q14g：译文编辑器——单行文字框，占位字 = 源文字（空着就照源文字显示）；打完回车 / 离开时交
QWidget* UiPropertyPanel::makeTrEditor(const QString& strKey) {
    auto* pEdit = new QLineEdit(m_pTree);   // 20261019 ZJH 单行文字框
    pEdit->setPlaceholderText(trSourceText(strKey));   // 20261019 ZJH 占位字：源文字
    connect(pEdit, &QLineEdit::editingFinished, this, [this, pEdit, strKey] {   // 20261019 ZJH 打完回车 / 离开时交
        if (pEdit->text().trimmed() != currentValue(strKey).toString()) apply(strKey, pEdit->text());   // 20261019 ZJH 变了才交
    });
    return pEdit;   // 20261019 ZJH 交出去
}

// 20261019 ZJH Q14g：译文行的源文字（占位字用）
QString UiPropertyPanel::trSourceText(const QString& strKey) const {
    if (!m_pSession) return QString();   // 20261019 ZJH 没会话：空
    const UiView& v = m_pSession->currentView();   // 20261019 ZJH 当前视图
    if (strKey.startsWith(QLatin1String("viewtr:"))) return v.strName;   // 20261019 ZJH 视图名
    const UiWidget* w = v.find(m_pSession->primary());   // 20261019 ZJH 选中那一个
    if (!w || !strKey.startsWith(QLatin1String("tr:"))) return QString();   // 20261019 ZJH 不是译文行
    return w->mapProps.value(strKey.section(QLatin1Char(':'), 2)).toString();   // 20261019 ZJH 属性的文字（第二个冒号之后是属性键；单元格的译文在单元格编辑器里）
}

// 20261019 ZJH Q14g：译文行的名字——「<属性名>（English）」（单元格的译文在单元格编辑器里，不走这里）
QString UiPropertyPanel::trRowTitle(const QString& strKind, const QString& strTrKey, const QString& strLang) const {
    const QString strLangName = i18n::languageName(strLang);   // 20261019 ZJH 语言的名字（本族语写）
    const UiPropSpec* pSpec = uiPropSpec(strKind, strTrKey);   // 20261019 ZJH 属性规格
    return tr("%1（%2）").arg(pSpec ? uiPropTitle(*pSpec) : strTrKey, strLangName);   // 20261019 ZJH 属性名 + 语言
}

// 20261019 ZJH Q14e：用例的选图钩子（空 = 弹文件框）
static std::function<QString(QWidget*)>& imagePicker() {
    static std::function<QString(QWidget*)> s_fn;   // 20261019 ZJH 只有用例设
    return s_fn;   // 20261019 ZJH 交出去
}

// 20261019 ZJH Q14e：设选图钩子（见头文件）
void UiPropertyPanel::setImagePickerForTests(std::function<QString(QWidget*)> fn) {
    imagePicker() = std::move(fn);   // 20261019 ZJH 记下
}

// 20261019 ZJH Q14e：小数编辑器（见头文件）
QWidget* UiPropertyPanel::makeRealEditor(const QString& strKey, const UiPropSpec& spec) {
    auto* pSpin = new QDoubleSpinBox(m_pTree);   // 20261019 ZJH 数字框
    pSpin->setDecimals(std::clamp(spec.nDecimals, 0, 6));   // 20261019 ZJH 小数位（先设：setRange 按它取整）
    pSpin->setRange(spec.dMin, std::max(spec.dMin, spec.dMax));   // 20261019 ZJH 范围
    pSpin->setKeyboardTracking(false);   // 20261019 ZJH 打字时不逐位生效（回车 / 离开才交）
    guardWheel(pSpin);   // 20261019 ZJH 没焦点不吃滚轮
    connect(pSpin, &QDoubleSpinBox::valueChanged, this, [this, strKey](double d) { apply(strKey, d); });   // 20261019 ZJH 值一变就交
    return pSpin;   // 20261019 ZJH 交出去
}

// 20261019 ZJH Q14e：图片编辑器（见头文件）
QWidget* UiPropertyPanel::makeImageEditor(const QString& strKey) {
    auto* pBox = new QWidget(m_pTree);   // 20261019 ZJH 一行：文件名 + 两颗按钮
    auto* pLay = new QHBoxLayout(pBox);   // 20261019 ZJH 横排
    pLay->setContentsMargins(0, 0, 0, 0);   // 20261019 ZJH 不留边
    pLay->setSpacing(uiTokens().nSpace1);   // 20261019 ZJH 间距 2（20261028 ZJH P3-i：取刻度令牌，原 setSpacing(2)）
    auto* pName = new QLabel(pBox);   // 20261019 ZJH 文件名（悬停看相对路径）
    pName->setObjectName(QStringLiteral("imagePath"));   // 20261019 ZJH writeBack 按名字认
    pName->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);   // 20261019 ZJH 长文件名不把属性栏撑宽
    auto* pPick = new QToolButton(pBox);   // 20261019 ZJH 选图
    pPick->setText(tr("选图…"));   // 20261019 ZJH 按钮字
    pPick->setObjectName(QStringLiteral("imagePick"));   // 20261019 ZJH 用例认
    auto* pClear = new QToolButton(pBox);   // 20261019 ZJH 去掉
    pClear->setIcon(themedIcon(QString::fromLatin1(icons::kClose)));   // 20261028 ZJH P3-b：去掉图标（原 × 字）
    pClear->setIconSize(QSize(16, 16));                                 // 20261028 ZJH 16 逻辑像素
    pClear->setToolTip(tr("去掉图片"));   // 20261019 ZJH 悬停
    pClear->setAccessibleName(pClear->toolTip());                       // 20261028 ZJH 只有图标：读屏说的与悬停同一句
    pClear->setObjectName(QStringLiteral("imageClear"));   // 20261019 ZJH 用例认
    pLay->addWidget(pName, 1);   // 20261019 ZJH 文件名占满
    pLay->addWidget(pPick);   // 20261019 ZJH 选图
    pLay->addWidget(pClear);   // 20261019 ZJH 去掉
    connect(pPick, &QToolButton::clicked, this, [this, strKey, pBox] {   // 20261019 ZJH 选图：拷进方案资产目录、交相对路径
        const QString strSrc = imagePicker() ? imagePicker()(pBox)   // 20261019 ZJH 用例：钩子给路径
                                             : QFileDialog::getOpenFileName(this, tr("选图片"), QString(), tr("图片 (*.png *.bmp *.jpg *.jpeg)"));   // 20261019 ZJH 弹文件框（评审 A：父窗口用属性面板——文件框开着时编辑器可能被重建删掉，连带删掉栈上的文件框）
        if (strSrc.isEmpty()) return;   // 20261019 ZJH 取消了
        QString strWhy;   // 20261019 ZJH 拷不了的原因
        const QString strRel = uiImportImage(strSrc, m_strAssetPrefix, foundation::Paths::recipes(), &strWhy);   // 20261019 ZJH 按内容命名拷进去
        if (strRel.isEmpty()) { emit statusMessage(strWhy); return; }   // 20261019 ZJH 拷不了：状态行说
        apply(strKey, strRel);   // 20261019 ZJH 交相对路径
    });
    connect(pClear, &QToolButton::clicked, this, [this, strKey] { apply(strKey, QString()); });   // 20261019 ZJH 去掉（文件留在资产目录：别的控件可能也用）
    return pBox;   // 20261019 ZJH 交出去
}

// 20261019 ZJH Q14e：表格单元格编辑器（见头文件）
QWidget* UiPropertyPanel::makeCellsEditor(const QString& strKey, const QString& strKind) {
    auto* pBox = new QWidget(m_pTree);   // 20261019 ZJH 小表 + 两行
    auto* pLay = new QVBoxLayout(pBox);   // 20261019 ZJH 竖排
    pLay->setContentsMargins(0, 0, 0, 0);   // 20261019 ZJH 不留边
    pLay->setSpacing(uiTokens().nSpace1);   // 20261019 ZJH 间距 2（20261028 ZJH P3-i：取刻度令牌，原 setSpacing(2)）
    auto* pGrid = new QTableWidget(pBox);   // 20261019 ZJH 行 × 列的小表（只看、点选格子）
    pGrid->setObjectName(QStringLiteral("cellsGrid"));   // 20261019 ZJH writeBack 按名字认
    pGrid->setEditTriggers(QAbstractItemView::NoEditTriggers);   // 20261019 ZJH 不在格子里改（下面两行改）
    pGrid->setSelectionMode(QAbstractItemView::SingleSelection);   // 20261019 ZJH 一次一格
    pGrid->setMaximumHeight(150);   // 20261019 ZJH 属性栏里不占太高（多了滚）
    pGrid->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);   // 20261019 ZJH 不按内容量列宽（逐格量是 O(n²)）
    pGrid->horizontalHeader()->setDefaultSectionSize(56);   // 20261019 ZJH 列宽
    pGrid->verticalHeader()->setDefaultSectionSize(22);   // 20261019 ZJH 行高
    pLay->addWidget(pGrid);   // 20261019 ZJH 放进竖排
    auto* pForm = new QFormLayout();   // 20261019 ZJH 选中格的两行
    pForm->setContentsMargins(0, 0, 0, 0);   // 20261019 ZJH 不留边
    auto* pText = new QLineEdit(pBox);   // 20261019 ZJH 这一格的文字
    pText->setObjectName(QStringLiteral("cellText"));   // 20261019 ZJH 用例认
    auto* pExpose = new QComboBox(pBox);   // 20261019 ZJH 这一格连的开放项（可手填，同开放项编辑器）
    pExpose->setObjectName(QStringLiteral("cellExpose"));   // 20261019 ZJH 用例认
    pExpose->setEditable(true);   // 20261019 ZJH 可手填
    pExpose->setInsertPolicy(QComboBox::NoInsert);   // 20261019 ZJH 手填的不加进列表
    pExpose->setCompleter(nullptr);   // 20261019 ZJH 不就地补全（同 Q14c 评审 A-11）
    guardWheel(pExpose);   // 20261019 ZJH 没焦点不吃滚轮
    pExpose->addItem(noExposeText(), QString());   // 20261019 ZJH 第一项：不连
    for (const UiExposeEntry& e : m_vecExposes) {   // 20261019 ZJH 合用的开放项
        if (exposeFitsKind(strKind, e)) pExpose->addItem(uiExposeEntryText(e), e.strName);   // 20261019 ZJH 显示「名字 — 工位 · 种类 类型」、存名字
    }
    pForm->addRow(tr("文字"), pText);   // 20261019 ZJH 一行：文字
    pForm->addRow(tr("开放项"), pExpose);   // 20261019 ZJH 一行：开放项
    // 20261019 ZJH Q14g（R4）：选中格的固定文字的译文——每种非源语言一行「文字（English）」（格子没写文字时灰：没有可翻的）
    for (const QString& strLang : i18n::languageCodes()) {   // 20261019 ZJH 每种非源语言
        if (strLang == uiSourceLanguage()) continue;   // 20261019 ZJH 源语言就是上面那一行
        auto* pTr = new QLineEdit(pBox);   // 20261019 ZJH 译文框
        pTr->setObjectName(QStringLiteral("cellTr:") + strLang);   // 20261019 ZJH 用例认（fillCellsEditor 也按它找）
        pForm->addRow(tr("文字（%1）").arg(i18n::languageName(strLang)), pTr);   // 20261019 ZJH 一行
        connect(pTr, &QLineEdit::editingFinished, this, [this, pGrid, pTr, strLang] {   // 20261019 ZJH 回车 / 离开时交
            const int r = pGrid->currentRow();   // 20261019 ZJH 选中格
            const int c = pGrid->currentColumn();   // 20261019 ZJH 同上
            if (r < 0 || c < 0 || !pTr->isEnabled()) return;   // 20261019 ZJH 没选格 / 这格没文字
            const QString strKey = QStringLiteral("tr:%1:cells:%2,%3").arg(strLang).arg(r).arg(c);   // 20261019 ZJH 同翻译组的键
            if (pTr->text().trimmed() != currentValue(strKey).toString()) apply(strKey, pTr->text());   // 20261019 ZJH 变了才交
        });
    }
    pLay->addLayout(pForm);   // 20261019 ZJH 放进竖排
    // 20261019 ZJH 交选中那一格（改一格 = 整份单元格清单换掉一项；没变不交）
    const auto fnCommit = [this, strKey, pGrid, pText, pExpose] {
        const int r = pGrid->currentRow();   // 20261019 ZJH 选中格的行
        const int c = pGrid->currentColumn();   // 20261019 ZJH 列
        if (r < 0 || c < 0) return;   // 20261019 ZJH 没选格子
        const QString strText = pExpose->currentText().trimmed();   // 20261019 ZJH 开放项框里的字
        const int nIdx = pExpose->findText(strText);   // 20261019 ZJH 是不是下拉里的一项
        const QString strExpose = nIdx >= 0 ? pExpose->itemData(nIdx).toString() : strText;   // 20261019 ZJH 是：那一项的数据（「不连」= 空）；不是：字本身
        QVector<UiTableCell> vec = uiTableCellsFromProp(currentValue(strKey), 1000, 1000);   // 20261019 ZJH 此刻的单元格
        vec.erase(std::remove_if(vec.begin(), vec.end(), [r, c](const UiTableCell& x) { return x.nRow == r && x.nCol == c; }), vec.end());   // 20261019 ZJH 去掉这一格旧的
        vec << UiTableCell{r, c, pText->text(), strExpose};   // 20261019 ZJH 换上（两样都空的收拾时丢掉）
        const QVariantList lst = uiTableCellsToProp(uiTableCellsFromProp(uiTableCellsToProp(vec), 1000, 1000));   // 20261019 ZJH 收拾成存盘的样子（排序、丢空格）
        if (lst != currentValue(strKey).toList()) apply(strKey, lst);   // 20261019 ZJH 变了才交
    };
    connect(pText, &QLineEdit::editingFinished, this, fnCommit);   // 20261019 ZJH 文字：回车 / 离开时交
    connect(pExpose, &QComboBox::activated, this, [fnCommit](int) { fnCommit(); });   // 20261019 ZJH 开放项：选了就交
    connect(pExpose->lineEdit(), &QLineEdit::editingFinished, this, fnCommit);   // 20261019 ZJH 开放项：手填完回车 / 离开时交
    connect(pGrid, &QTableWidget::currentCellChanged, this, [this, pBox, strKey] { fillCellsEditor(pBox, strKey, true); });   // 20261019 ZJH 换格子：两行跟着换
    return pBox;   // 20261019 ZJH 交出去
}

// 20261019 ZJH Q14e：按此刻的行列与单元格重填（见头文件）
void UiPropertyPanel::fillCellsEditor(QWidget* pBox, const QString& strKey, bool bForce) {
    auto* pGrid = pBox->findChild<QTableWidget*>(QStringLiteral("cellsGrid"));   // 20261019 ZJH 小表
    auto* pText = pBox->findChild<QLineEdit*>(QStringLiteral("cellText"));   // 20261019 ZJH 文字框
    auto* pExpose = pBox->findChild<QComboBox*>(QStringLiteral("cellExpose"));   // 20261019 ZJH 开放项框
    const UiWidget* w = m_pSession ? m_pSession->currentView().find(m_pSession->primary()) : nullptr;   // 20261019 ZJH 选中的表格
    if (!pGrid || !pText || !pExpose || !w) return;   // 20261019 ZJH 防御
    const int nRows = w->mapProps.value(QStringLiteral("rows"), 1).toInt();   // 20261019 ZJH 行数
    const int nCols = w->mapProps.value(QStringLiteral("cols"), 1).toInt();   // 20261019 ZJH 列数
    const QVector<UiTableCell> vec = uiTableCellsFromProp(currentValue(strKey), nRows, nCols);   // 20261019 ZJH 单元格
    {
        const QSignalBlocker blk(pGrid);   // 20261019 ZJH 重填不当成换格子
        const int nCurR = std::clamp(pGrid->currentRow(), 0, nRows - 1);   // 20261019 ZJH 原来选中的格（夹进新行列；没选时 0）
        const int nCurC = std::clamp(pGrid->currentColumn(), 0, nCols - 1);   // 20261019 ZJH 同上
        if (pGrid->rowCount() != nRows) pGrid->setRowCount(nRows);   // 20261019 ZJH 行列跟着属性
        if (pGrid->columnCount() != nCols) pGrid->setColumnCount(nCols);   // 20261019 ZJH 同上
        for (int r = 0; r < nRows; ++r) {   // 20261019 ZJH 逐格
            for (int c = 0; c < nCols; ++c) {   // 20261019 ZJH 同上
                QString str;   // 20261019 ZJH 这一格显示的
                for (const UiTableCell& x : vec) if (x.nRow == r && x.nCol == c) str = x.strExpose.isEmpty() ? x.strText : QStringLiteral("〈%1〉").arg(x.strExpose);   // 20261019 ZJH 连了显示〈名字〉（符号，i18n: skip）
                QTableWidgetItem* pItem = pGrid->item(r, c);   // 20261019 ZJH 已有的格子项
                if (!pItem) { pItem = new QTableWidgetItem(); pGrid->setItem(r, c, pItem); }   // 20261019 ZJH 没有就建
                if (pItem->text() != str) pItem->setText(str);   // 20261019 ZJH 变了才设
            }
        }
        pGrid->setCurrentCell(nCurR, nCurC);   // 20261019 ZJH 留在原来那格
    }
    UiTableCell cur{pGrid->currentRow(), pGrid->currentColumn(), QString(), QString()};   // 20261019 ZJH 选中格此刻的设置
    for (const UiTableCell& x : vec) if (x.nRow == cur.nRow && x.nCol == cur.nCol) cur = x;   // 20261019 ZJH 找到就用它
    if (bForce || !pText->hasFocus()) {   // 20261019 ZJH 正在打字不冲掉
        const QSignalBlocker blk(pText);   // 20261019 ZJH 挡信号
        pText->setText(cur.strText);   // 20261019 ZJH 文字
    }
    if (bForce || !pExpose->lineEdit()->hasFocus()) {   // 20261019 ZJH 正在手填不冲掉
        const QSignalBlocker blk(pExpose);   // 20261019 ZJH 挡信号
        const int nIdx = pExpose->findData(cur.strExpose);   // 20261019 ZJH 是不是下拉里的一项
        if (nIdx >= 0) pExpose->setCurrentIndex(nIdx);   // 20261019 ZJH 是：选中它（空 =「不连」）
        else pExpose->setEditText(cur.strExpose);   // 20261019 ZJH 不是（手填的）：显示原字
    }
    // 20261019 ZJH Q14g（R4）：选中格的译文框——占位字是这格的文字，没文字时灰（没有可翻的）
    for (QLineEdit* pTr : pBox->findChildren<QLineEdit*>()) {   // 20261019 ZJH 各语言的译文框
        if (!pTr->objectName().startsWith(QLatin1String("cellTr:"))) continue;   // 20261019 ZJH 别的框（开放项下拉的手填框等）
        const QString strLang = pTr->objectName().mid(7);   // 20261019 ZJH 语言
        pTr->setPlaceholderText(cur.strText);   // 20261019 ZJH 源文字
        pTr->setEnabled(!cur.strText.isEmpty() && cur.strExpose.isEmpty());   // 20261019 ZJH 有文字才可翻；评审 B-D1：连了开放项的格运行时显示值，不可翻
        if (bForce || !pTr->hasFocus()) {   // 20261019 ZJH 正在打字不冲掉
            const QSignalBlocker blk(pTr);   // 20261019 ZJH 挡信号
            pTr->setText(uiTranslation(w->mapProps, strLang, QStringLiteral("cells:%1,%2").arg(cur.nRow).arg(cur.nCol)));   // 20261019 ZJH 这格的译文
        }
    }
}

// 20261019 ZJH Q14d：按选定的重填视图清单（见头文件）
void UiPropertyPanel::fillViewList(QListWidget* pList, const QStringList& lstSelected) {
    QStringList lstShown;   // 20261019 ZJH 列表此刻勾着的（按先后）
    for (int i = 0; i < pList->count(); ++i) {   // 20261019 ZJH 逐行
        if (pList->item(i)->checkState() == Qt::Checked) lstShown << pList->item(i)->data(Qt::UserRole).toString();   // 20261019 ZJH 勾着的才收
    }
    // 20261019 ZJH 评审 A-M3：列表已经是这个值（用户刚勾 / 挪完交上去的）——不重填：不在它自己的 itemChanged 里删正在发信号的那一项；去勾的行留在原处
    if (pList->count() > 0 && lstShown == lstSelected) return;
    const QSignalBlocker blk(pList);   // 20261019 ZJH 重填不当成用户改
    const QString strCurrent = pList->currentItem() ? pList->currentItem()->data(Qt::UserRole).toString() : QString();   // 20261019 ZJH 原来选中的那一行
    pList->clear();   // 20261019 ZJH 清空
    const UiDoc& doc = m_pSession->doc();   // 20261019 ZJH 文档（会话改动之后才调，引用不跨过会话改动）
    const QString strHere = m_pSession->currentView().strId;   // 20261019 ZJH 选项卡所在的视图（不列：不嵌套自己）
    const auto fnAdd = [pList, &strCurrent](const QString& strId, const QString& strName, bool bChecked) {   // 20261019 ZJH 加一行
        auto* pItem = new QListWidgetItem(strName, pList);   // 20261019 ZJH 显示名字
        pItem->setData(Qt::UserRole, strId);   // 20261019 ZJH 数据是编号
        pItem->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);   // 20261019 ZJH 可勾
        pItem->setCheckState(bChecked ? Qt::Checked : Qt::Unchecked);   // 20261019 ZJH 勾不勾
        if (strId == strCurrent) pList->setCurrentItem(pItem);   // 20261019 ZJH 选中留着（上下移连着点）
    };
    for (const QString& strId : lstSelected) {   // 20261019 ZJH 先：选定的（按先后、勾上）
        if (const UiView* pV = doc.view(strId)) fnAdd(strId, pV->strName, true);   // 20261019 ZJH 视图还在才列
        else fnAdd(strId, tr("（找不到「%1」）").arg(strId), true);   // 20261019 ZJH 删掉了：照样列出来（去勾就清掉）
    }
    for (const UiView& vw : doc.vecViews) {   // 20261019 ZJH 后：别的视图（不勾）
        if (vw.strId != strHere && !lstSelected.contains(vw.strId)) fnAdd(vw.strId, vw.strName, false);   // 20261019 ZJH 不是自己、没选
    }
}

// 20261019 ZJH 会话里此刻的值（按编辑器键）
QVariant UiPropertyPanel::currentValue(const QString& strKey) const {
    if (!m_pSession) return QVariant();   // 20261019 ZJH 没会话：无效值
    const UiView& v = m_pSession->currentView();   // 20261019 ZJH 当前视图
    if (strKey == QLatin1String("view:name")) return v.strName;   // 20261019 ZJH 视图名
    if (strKey == QLatin1String("view:w")) return v.sz.width();   // 20261019 ZJH 工作区宽
    if (strKey == QLatin1String("view:h")) return v.sz.height();   // 20261019 ZJH 工作区高
    if (strKey == QLatin1String("view:bg")) return v.strBg;   // 20261019 ZJH 背景色
    if (strKey == QLatin1String("view:bgImage")) return v.strBgImage;   // 20261019 ZJH Q14e：背景图
    if (strKey == QLatin1String("view:bgX")) return v.ptBgOffset.x();   // 20261019 ZJH Q14e：背景图偏移 X
    if (strKey == QLatin1String("view:bgY")) return v.ptBgOffset.y();   // 20261019 ZJH Q14e：背景图偏移 Y
    if (strKey.startsWith(QLatin1String("viewtr:"))) return v.mapNames.value(strKey.mid(7));   // 20261019 ZJH Q14g：视图名译文
    if (strKey.startsWith(QLatin1String("run:"))) {   // 20261019 ZJH 运行视图：按角色键
        Role r;   // 20261019 ZJH 角色
        if (roleFromKey(strKey.mid(4), &r)) return m_pSession->doc().runViewId(r);   // 20261019 ZJH 那个角色的运行视图编号
        return QVariant();   // 20261019 ZJH 认不出的角色键
    }
    if (strKey.startsWith(QLatin1String("access:"))) {   // 20261019 ZJH Q14d：当前视图的访问权限，按角色键
        Role r;   // 20261019 ZJH 角色
        if (roleFromKey(strKey.mid(7), &r)) return uiAccessKey(v.access(r));   // 20261019 ZJH 存盘键（下拉的数据）
        return QVariant();   // 20261019 ZJH 认不出的角色键
    }
    const UiWidget* w = v.find(m_pSession->primary());   // 20261019 ZJH 其余都是选中那一个的
    if (!w) return QVariant();   // 20261019 ZJH 没选中：无效值
    if (strKey == QLatin1String("geom:x")) return w->rc.x();   // 20261019 ZJH X
    if (strKey == QLatin1String("geom:y")) return w->rc.y();   // 20261019 ZJH Y
    if (strKey == QLatin1String("geom:w")) return w->rc.width();   // 20261019 ZJH 宽
    if (strKey == QLatin1String("geom:h")) return w->rc.height();   // 20261019 ZJH 高
    if (strKey == QLatin1String("geom:z")) return v.indexOf(w->strId);   // 20261019 ZJH Z 顺序 = 在视图里的下标
    if (strKey.startsWith(QLatin1String("prop:"))) return w->mapProps.value(strKey.mid(5));   // 20261019 ZJH 种类属性
    if (strKey.startsWith(QLatin1String("tr:"))) return uiTranslation(w->mapProps, strKey.section(QLatin1Char(':'), 1, 1), strKey.section(QLatin1Char(':'), 2));   // 20261019 ZJH Q14g：控件译文
    return QVariant();   // 20261019 ZJH 认不出的键
}

// 20261019 ZJH 结构不变：只把值写回编辑器（见头文件）
void UiPropertyPanel::refreshValues() {
    for (auto it = m_mapEditors.constBegin(); it != m_mapEditors.constEnd(); ++it) writeBack(it.key(), it.value(), false);   // 20261019 ZJH 每个编辑器（有焦点的不冲掉）
}

// 20261019 ZJH 会话里此刻的值写回一个编辑器（见头文件）
void UiPropertyPanel::writeBack(const QString& strKey, QWidget* pEd, bool bForce) {
    const QVariant v = currentValue(strKey);   // 20261019 ZJH 会话里此刻的值
    if (auto* pSpin = qobject_cast<QSpinBox*>(pEd)) {   // 20261019 ZJH 数值框
        const QSignalBlocker block(pSpin);   // 20261019 ZJH 写回值不当成用户改的
        pSpin->setValue(v.toInt());   // 20261019 ZJH 写回
    } else if (auto* pCheck = qobject_cast<QCheckBox*>(pEd)) {
        const QSignalBlocker block(pCheck);   // 20261019 ZJH 挡信号
        pCheck->setChecked(v.toBool());   // 20261019 ZJH 写回
    } else if (auto* pCombo = qobject_cast<QComboBox*>(pEd)) {
        const QSignalBlocker block(pCombo);   // 20261019 ZJH 挡信号
        if (pCombo->isEditable()) {   // 20261019 ZJH 可手填的（工位 / 结果键）
            if (!bForce && pCombo->lineEdit()->hasFocus()) return;   // 20261019 ZJH 正在手填：不冲掉
            const int nIdx = pCombo->findData(v.toString());   // 20261019 ZJH 是不是列表里的一项
            if (nIdx >= 0) pCombo->setCurrentIndex(nIdx);   // 20261019 ZJH 是：选中它
            else pCombo->setEditText(v.toString());   // 20261019 ZJH 不是：显示原字
        } else {
            const int nIdx = pCombo->findData(v);   // 20261019 ZJH 固定下拉：按数据找
            pCombo->setCurrentIndex(nIdx >= 0 ? nIdx : 0);   // 20261019 ZJH 找不到选第一项
        }
    } else if (auto* pEdit = qobject_cast<QLineEdit*>(pEd)) {
        if (strKey.startsWith(QLatin1String("tr:")) || strKey.startsWith(QLatin1String("viewtr:"))) pEdit->setPlaceholderText(trSourceText(strKey));   // 20261019 ZJH Q14g：源文字改了占位字跟着换
        if (!bForce && pEdit->hasFocus()) return;   // 20261019 ZJH 正在打字：不冲掉
        const QSignalBlocker block(pEdit);   // 20261019 ZJH 挡信号
        pEdit->setText(v.toString());   // 20261019 ZJH 写回
    } else if (auto* pDbl = qobject_cast<QDoubleSpinBox*>(pEd)) {   // 20261019 ZJH Q14e：小数
        if (!bForce && pDbl->hasFocus()) return;   // 20261019 ZJH 正在打字：不冲掉
        const QSignalBlocker block(pDbl);   // 20261019 ZJH 挡信号
        pDbl->setValue(v.toDouble());   // 20261019 ZJH 写回
    } else if (QLabel* pImg = pEd->findChild<QLabel*>(QStringLiteral("imagePath"))) {   // 20261019 ZJH Q14e：图片
        const QString strRel = v.toString();   // 20261019 ZJH 相对路径
        pImg->setText(strRel.isEmpty() ? tr("（没有）") : QFileInfo(strRel).fileName());   // 20261019 ZJH 只显示文件名
        pImg->setToolTip(strRel);   // 20261019 ZJH 悬停看相对路径
    } else if (pEd->findChild<QTableWidget*>(QStringLiteral("cellsGrid"))) {   // 20261019 ZJH Q14e：表格单元格
        fillCellsEditor(pEd, strKey, bForce);   // 20261019 ZJH 行列与格子跟着属性
    } else if (QListWidget* pList = pEd->findChild<QListWidget*>(QStringLiteral("viewList"))) {   // 20261019 ZJH Q14d：视图清单
        fillViewList(pList, v.toStringList());   // 20261019 ZJH 按此刻的值重填（挡着信号）
    } else if (QLineEdit* pColor = pEd->findChild<QLineEdit*>(QStringLiteral("colorEdit"))) {
        if (!bForce && pColor->hasFocus()) return;   // 20261019 ZJH 正在打字：不冲掉
        const QSignalBlocker block(pColor);   // 20261019 ZJH 挡信号
        pColor->setText(v.toString());   // 20261019 ZJH 空 = 跟主题（显示占位字）
    }
}

// 20261019 ZJH 交会话（见头文件）
void UiPropertyPanel::apply(const QString& strKey, const QVariant& v) {
    if (!m_pSession) return;   // 20261019 ZJH 没会话：不动
    bool bChanged = false;   // 20261019 ZJH 会话改成了没有
    QString strWhy;   // 20261019 ZJH 被拒原因
    // 20261019 ZJH 评审 A-I2 的规矩：vw / w 只在调会话之前读——会话改文档时会分离出新的一份视图表，没改成时旧的那份随快照释放，之后再读就是悬空引用
    const UiView& vw = m_pSession->currentView();   // 20261019 ZJH 当前视图
    const QString strId = m_pSession->primary();   // 20261019 ZJH 主控件编号
    const UiWidget* w = vw.find(strId);   // 20261019 ZJH 主控件（没选中为空）
    if (strKey == QLatin1String("view:name")) {   // 20261019 ZJH 视图名
        bChanged = m_pSession->renameView(m_pSession->currentViewIndex(), v.toString(), &strWhy);   // 20261019 ZJH 改名（空名 / 重名拒）
    } else if (strKey == QLatin1String("view:w")) {
        bChanged = m_pSession->setViewSize(QSize(v.toInt(), vw.sz.height()));   // 20261019 ZJH 只改宽
    } else if (strKey == QLatin1String("view:h")) {
        bChanged = m_pSession->setViewSize(QSize(vw.sz.width(), v.toInt()));   // 20261019 ZJH 只改高
    } else if (strKey == QLatin1String("view:bg")) {
        bChanged = m_pSession->setViewBackground(v.toString(), &strWhy);   // 20261019 ZJH 背景色：格式不对拒并说怎么写，没变不说（原来在这里拿改之前的 vw 比，评审 A-I2）
    } else if (strKey == QLatin1String("view:bgImage")) {   // 20261019 ZJH Q14e：背景图
        bChanged = m_pSession->setViewBackgroundImage(v.toString());   // 20261019 ZJH 相对路径（空 = 去掉）
    } else if (strKey == QLatin1String("view:bgX")) {   // 20261019 ZJH Q14e：偏移 X
        bChanged = m_pSession->setViewBackgroundOffset(QPoint(v.toInt(), vw.ptBgOffset.y()));   // 20261019 ZJH 只改 X
    } else if (strKey == QLatin1String("view:bgY")) {   // 20261019 ZJH Q14e：偏移 Y
        bChanged = m_pSession->setViewBackgroundOffset(QPoint(vw.ptBgOffset.x(), v.toInt()));   // 20261019 ZJH 只改 Y
    } else if (strKey.startsWith(QLatin1String("viewtr:"))) {   // 20261019 ZJH Q14g：视图名译文
        bChanged = m_pSession->setViewNameTranslation(strKey.mid(7), v.toString());   // 20261019 ZJH 空 = 去掉
    } else if (strKey.startsWith(QLatin1String("run:"))) {
        Role r;   // 20261019 ZJH 角色
        if (roleFromKey(strKey.mid(4), &r)) bChanged = m_pSession->setRunView(r, v.toString(), &strWhy);   // 20261019 ZJH 改那个角色的运行视图（Q14d：不能访问的拒）
    } else if (strKey.startsWith(QLatin1String("access:"))) {   // 20261019 ZJH Q14d：当前视图对某角色的访问权限
        Role r;   // 20261019 ZJH 角色
        UiAccess eAccess = UiAccess::Write;   // 20261019 ZJH 选的那一档
        if (roleFromKey(strKey.mid(7), &r) && uiAccessFromKey(v.toString(), &eAccess)) bChanged = m_pSession->setViewAccess(r, eAccess, &strWhy);   // 20261019 ZJH 运行视图不能设成不能访问（拒并说原因）
    } else if (w && strKey.startsWith(QLatin1String("geom:"))) {
        QRect rc = w->rc;   // 20261019 ZJH 改一条边：其余照旧
        if (strKey == QLatin1String("geom:x")) rc.moveLeft(v.toInt());   // 20261019 ZJH 改 X
        else if (strKey == QLatin1String("geom:y")) rc.moveTop(v.toInt());   // 20261019 ZJH 改 Y
        else if (strKey == QLatin1String("geom:w")) rc.setWidth(v.toInt());   // 20261019 ZJH 改宽
        else if (strKey == QLatin1String("geom:h")) rc.setHeight(v.toInt());   // 20261019 ZJH 改高
        if (strKey == QLatin1String("geom:z")) bChanged = m_pSession->setWidgetZ(strId, v.toInt());   // 20261019 ZJH Z 顺序单走
        else bChanged = m_pSession->setWidgetRect(strId, rc);   // 20261019 ZJH 会话钳最小尺寸、夹进工作区
    } else if (w && strKey.startsWith(QLatin1String("prop:"))) {
        bChanged = m_pSession->setProp(strId, strKey.mid(5), v, &strWhy);   // 20261019 ZJH 会话按规格收拾；颜色写错拒并说怎么写（评审 A-4）
    } else if (w && strKey.startsWith(QLatin1String("tr:"))) {   // 20261019 ZJH Q14g：控件译文
        bChanged = m_pSession->setTranslation(strId, strKey.section(QLatin1Char(':'), 2), strKey.section(QLatin1Char(':'), 1, 1), v.toString());   // 20261019 ZJH 键、语言、译文
    }
    if (bChanged) {   // 20261019 ZJH 改成了
        emit changed();   // 20261019 ZJH 设计页刷其余部分；本面板由设计页回调 syncFromSession（值被钳了也写回编辑器）
        return;   // 20261019 ZJH 值被钳了也由设计页回调写回编辑器
    }
    if (!strWhy.isEmpty()) emit statusMessage(strWhy);   // 20261019 ZJH 被拒：说原因
    if (QWidget* pEd = m_mapEditors.value(strKey, nullptr)) writeBack(strKey, pEd, true);   // 20261019 ZJH 交上来的这一个：有焦点也换回会话里的值（评审 A-M9）
    refreshValues();   // 20261019 ZJH 没改成：编辑器回到会话里的值（不留一个没生效的值在框里）
}

}
