// 20261109 ZJH 对位 Mark 工具链条（见头文件）
#include "AsmMarkChainBar.h"

#include "AsmMarkChain.h"   // assembly::asmMarkChainKinds / asmChainOutputs：菜单与每种工具出什么
#include "IconNames.h"      // icons::kClose：删芯片用 Lucide 的 x（界面文字里不放符号图标，P3-b）
#include "Icons.h"          // themedIcon
#include "ToolCatalog.h"    // 工具类型的显示名
#include "UiMetrics.h"      // 边距 / 间隔刻度令牌
#include "WheelGuard.h"     // 没焦点的下拉不吃滚轮

#include <QAction>
#include <QComboBox>
#include <QCoreApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
#include <QSignalBlocker>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>   // std::min

namespace quartz::ui {

namespace {

// 20261109 ZJH 「加工具」菜单各项的显示名（键见 assembly::asmMarkChainKinds；文字直接写在 translate 里，i18n 抽得到）
QString kindText(const QString& strKey) {
    if (strKey == QLatin1String("findLine")) return QCoreApplication::translate("AsmMarkChainBar", "找线（拟合直线）");
    if (strKey == QLatin1String("intersect")) return QCoreApplication::translate("AsmMarkChainBar", "交点 / 中点（几何运算）");
    if (strKey == QLatin1String("circle")) return QCoreApplication::translate("AsmMarkChainBar", "找圆");
    if (strKey == QLatin1String("rect")) return QCoreApplication::translate("AsmMarkChainBar", "找矩形");
    if (strKey == QLatin1String("corner")) return QCoreApplication::translate("AsmMarkChainBar", "找顶点");
    if (strKey == QLatin1String("blob")) return QCoreApplication::translate("AsmMarkChainBar", "Blob（斑点）");
    if (strKey == QLatin1String("fineShape")) return QCoreApplication::translate("AsmMarkChainBar", "二次匹配 · 形状");
    if (strKey == QLatin1String("fineNcc")) return QCoreApplication::translate("AsmMarkChainBar", "二次匹配 · 灰度");
    if (strKey == QLatin1String("fineDeform")) return QCoreApplication::translate("AsmMarkChainBar", "二次匹配 · 形变");
    if (strKey == QLatin1String("caliper")) return QCoreApplication::translate("AsmMarkChainBar", "卡尺（边对中点）");
    return strKey;   // 20261109 ZJH 认不得：原样
}

// 20261109 ZJH 一种工具当点时叫什么
QString pointText(const QString& strType) {
    if (strType == QLatin1String("ShapeMatch") || strType == QLatin1String("NccMatch") || strType == QLatin1String("DeformableMatch")) {
        return QCoreApplication::translate("AsmMarkChainBar", "匹配中心");
    }
    if (strType == QLatin1String("FindCircle")) return QCoreApplication::translate("AsmMarkChainBar", "圆心");
    if (strType == QLatin1String("FindRect")) return QCoreApplication::translate("AsmMarkChainBar", "矩形中心");
    if (strType == QLatin1String("FindCorner")) return QCoreApplication::translate("AsmMarkChainBar", "顶点");
    if (strType == QLatin1String("Blob")) return QCoreApplication::translate("AsmMarkChainBar", "最大斑中心");
    if (strType == QLatin1String("GeoCalc")) return QCoreApplication::translate("AsmMarkChainBar", "交点 / 中点");
    if (strType == QLatin1String("FitLine")) return QCoreApplication::translate("AsmMarkChainBar", "线段中点");
    if (strType == QLatin1String("Caliper")) return QCoreApplication::translate("AsmMarkChainBar", "边对中点");
    return QCoreApplication::translate("AsmMarkChainBar", "点");
}

// 20261109 ZJH 一个角度字段叫什么
QString angleText(const QString& strType, const QString& strField) {
    if (strField == QLatin1String("phi")) return QCoreApplication::translate("AsmMarkChainBar", "直线方向");
    if (strField == QLatin1String("dir")) return QCoreApplication::translate("AsmMarkChainBar", "顶点朝向");
    if (strType == QLatin1String("FindRect")) return QCoreApplication::translate("AsmMarkChainBar", "矩形角度");
    return QCoreApplication::translate("AsmMarkChainBar", "匹配角度");
}

// 20261109 ZJH 一个坐标字段叫什么
QString coordText(const QString& strField) {
    if (strField == QLatin1String("col")) return QCoreApplication::translate("AsmMarkChainBar", "列（X）");
    if (strField == QLatin1String("row")) return QCoreApplication::translate("AsmMarkChainBar", "行（Y）");
    if (strField == QLatin1String("col1")) return QCoreApplication::translate("AsmMarkChainBar", "起点列");
    if (strField == QLatin1String("row1")) return QCoreApplication::translate("AsmMarkChainBar", "起点行");
    if (strField == QLatin1String("col2")) return QCoreApplication::translate("AsmMarkChainBar", "终点列");
    if (strField == QLatin1String("row2")) return QCoreApplication::translate("AsmMarkChainBar", "终点行");
    if (strField == QLatin1String("edge1Col")) return QCoreApplication::translate("AsmMarkChainBar", "边 1 列");
    if (strField == QLatin1String("edge1Row")) return QCoreApplication::translate("AsmMarkChainBar", "边 1 行");
    if (strField == QLatin1String("edge2Col")) return QCoreApplication::translate("AsmMarkChainBar", "边 2 列");
    if (strField == QLatin1String("edge2Row")) return QCoreApplication::translate("AsmMarkChainBar", "边 2 行");
    return strField;
}

// 20261109 ZJH 下拉对到某个数据（没有 = 第一项）；交回对上没有
bool selectData(QComboBox* p, const QString& strData) {
    const int n = p->findData(strData);
    p->setCurrentIndex(n >= 0 ? n : 0);
    return n >= 0;
}

// 20261109 ZJH 下拉各项的数据
QStringList dataOf(const QComboBox* p) {
    QStringList lst;
    for (int i = 0; i < p->count(); ++i) lst << p->itemData(i).toString();
    return lst;
}

// 20261109 ZJH 下拉：有焦点才吃滚轮（横着滚页面时指针扫过不改取数）
QComboBox* makeCombo(QWidget* pParent, const char* szName) {
    auto* p = new QComboBox(pParent);
    p->setObjectName(QLatin1String(szName));            // 20261109 ZJH 用例 / 截图按名字找
    p->setFocusPolicy(Qt::StrongFocus);                 // 20261109 ZJH 滚轮不给焦点
    p->installEventFilter(new WheelGuard(p));           // 20261109 ZJH 没焦点不吃滚轮
    p->setSizeAdjustPolicy(QComboBox::AdjustToContents);   // 20261109 ZJH 按内容宽
    return p;
}

}   // namespace

AsmMarkChainBar::AsmMarkChainBar(QWidget* pParent) : QWidget(pParent) {
    setObjectName(QStringLiteral("asmMarkChainBar"));   // 20261109 ZJH 用例按名字找
    auto* pV = new QVBoxLayout(this);                   // 20261109 ZJH 三行竖排
    pV->setContentsMargins(0, 0, 0, 0);
    pV->setSpacing(uiTokens().nSpace1);
    // ---- 第一行：标题 + 芯片 + 加工具 ----
    auto* pTop = new QHBoxLayout();
    pTop->setSpacing(uiTokens().nSpace1);
    m_pTitle = new QLabel(this);                        // 20261109 ZJH 「对象1 的 Mark 工具」
    m_pTitle->setObjectName(QStringLiteral("asmChainTitle"));
    pTop->addWidget(m_pTitle);
    m_pChipHost = new QWidget(this);                    // 20261109 ZJH 芯片容器
    m_pChipRow = new QHBoxLayout(m_pChipHost);
    m_pChipRow->setContentsMargins(0, 0, 0, 0);
    m_pChipRow->setSpacing(uiTokens().nSpace1);
    pTop->addWidget(m_pChipHost);
    m_pAdd = new QToolButton(this);                     // 20261109 ZJH 「+ 加工具 ▾」
    m_pAdd->setObjectName(QStringLiteral("asmChainAdd"));
    m_pAdd->setText(tr("+ 加工具"));
    m_pAdd->setPopupMode(QToolButton::InstantPopup);    // 20261109 ZJH 一点就弹菜单
    auto* pMenu = new QMenu(m_pAdd);                    // 20261109 ZJH 菜单：按 asmMarkChainKinds 的顺序
    for (const assembly::AsmChainKind& k : assembly::asmMarkChainKinds()) {
        QAction* pAct = pMenu->addAction(kindText(k.strKey));   // 20261109 ZJH 显示名
        pAct->setData(k.strKey);                                 // 20261109 ZJH 键
        connect(pAct, &QAction::triggered, this, [this, strKey = k.strKey] { emit addRequested(strKey); });   // 20261109 ZJH 请页面加
    }
    m_pAdd->setMenu(pMenu);
    pTop->addWidget(m_pAdd);
    pTop->addStretch(1);
    pV->addLayout(pTop);
    // ---- 第二行：取数 ----
    m_pPickRow = new QWidget(this);
    m_pPickRow->setObjectName(QStringLiteral("asmChainPickRow"));
    auto* pPick = new QHBoxLayout(m_pPickRow);
    pPick->setContentsMargins(0, 0, 0, 0);
    pPick->setSpacing(uiTokens().nSpace1);
    auto* pPickLabel = new QLabel(tr("Mark 取数"), m_pPickRow);   // 20261109 ZJH 行标签
    pPickLabel->setToolTip(tr("对位用的 Mark 点与角度从链上哪个工具来（同海康对位的「订阅」）：点可以按点取一个工具，也可以按坐标 X、Y 各取一个输出；角度可以不要、取某个工具的角度，或按两个点的连线定。改了就生效，每一步都能撤销"));
    pPick->addWidget(pPickLabel);
    pPick->addWidget(new QLabel(tr("点"), m_pPickRow));
    m_pPoint = makeCombo(m_pPickRow, "asmChainPoint");
    pPick->addWidget(m_pPoint);
    m_pX = makeCombo(m_pPickRow, "asmChainX");
    pPick->addWidget(m_pX);
    m_pY = makeCombo(m_pPickRow, "asmChainY");
    pPick->addWidget(m_pY);
    pPick->addSpacing(uiTokens().nSpace2);
    pPick->addWidget(new QLabel(tr("角度"), m_pPickRow));
    m_pAngle = makeCombo(m_pPickRow, "asmChainAngle");
    pPick->addWidget(m_pAngle);
    m_pLineA = makeCombo(m_pPickRow, "asmChainLineA");
    pPick->addWidget(m_pLineA);
    m_pLineB = makeCombo(m_pPickRow, "asmChainLineB");
    pPick->addWidget(m_pLineB);
    pPick->addStretch(1);
    for (QComboBox* p : {m_pPoint, m_pX, m_pY, m_pAngle, m_pLineA, m_pLineB}) {   // 20261109 ZJH 用户选了一项才发（程序化选不发）
        connect(p, qOverload<int>(&QComboBox::activated), this, [this] {
            if (!m_bSyncing) emitPick();
        });
    }
    pV->addWidget(m_pPickRow);
    // ---- 第三行：几何运算 ----
    m_pGeoRow = new QWidget(this);
    m_pGeoRow->setObjectName(QStringLiteral("asmChainGeoRow"));
    auto* pGeo = new QHBoxLayout(m_pGeoRow);
    pGeo->setContentsMargins(0, 0, 0, 0);
    pGeo->setSpacing(uiTokens().nSpace1);
    m_pGeoName = new QLabel(m_pGeoRow);                 // 20261109 ZJH 「交点1：」
    pGeo->addWidget(m_pGeoName);
    m_pGeoA = makeCombo(m_pGeoRow, "asmChainGeoA");
    pGeo->addWidget(m_pGeoA);
    pGeo->addWidget(new QLabel(tr("与"), m_pGeoRow));
    m_pGeoB = makeCombo(m_pGeoRow, "asmChainGeoB");
    pGeo->addWidget(m_pGeoB);
    pGeo->addWidget(new QLabel(tr("的"), m_pGeoRow));
    m_pGeoMeasure = makeCombo(m_pGeoRow, "asmChainGeoMeasure");
    m_pGeoMeasure->addItem(tr("交点（两条线）"), QStringLiteral("intersect"));
    m_pGeoMeasure->addItem(tr("中点（两个点）"), QStringLiteral("midpoint"));
    pGeo->addWidget(m_pGeoMeasure);
    pGeo->addStretch(1);
    for (QComboBox* p : {m_pGeoA, m_pGeoB, m_pGeoMeasure}) {   // 20261109 ZJH 用户选了一项才发
        connect(p, qOverload<int>(&QComboBox::activated), this, [this] {
            if (!m_bSyncing) emitGeo();
        });
    }
    pV->addWidget(m_pGeoRow);
    setView(AsmChainView{});   // 20261109 ZJH 空着的样子
}

// 20261109 ZJH 见头文件
void AsmMarkChainBar::setView(const AsmChainView& view) {
    m_view = view;                                           // 20261109 ZJH 记下
    m_pTitle->setText(view.strPosition.isEmpty() ? tr("Mark 工具") : tr("「%1」的 Mark 工具").arg(view.strPosition));
    QStringList lstNodes;                                    // 20261109 ZJH 这一回该有的芯片
    for (const AsmChainTool& t : view.vecTools) lstNodes << t.strName;
    if (view.bPick) lstNodes << assembly::kMarkPickNode;
    if (lstNodes != m_lstChipNodes) rebuildChips();          // 20261109 ZJH 工具变了：整排重建
    syncChips();                                             // 20261109 ZJH 按下 / 字
    m_pAdd->setEnabled(view.bCanAdd && !view.strMark.isEmpty());
    m_pAdd->setToolTip(view.bCanAdd ? tr("在链尾加一个工具：它跟着 Mark 的位置走（件偏了、转了，框跟着偏、跟着转）") : view.strCantAdd);
    syncPickRow();
    syncGeoRow();
}

// 20261109 ZJH 工具变了：芯片整排重建
void AsmMarkChainBar::rebuildChips() {
    while (QLayoutItem* pItem = m_pChipRow->takeAt(0)) {    // 20261109 ZJH 旧的全删
        if (QWidget* w = pItem->widget()) {
            // 20261109 ZJH 先摘掉父对象再晚删：点 × 的那颗正在自己的 clicked 里（不能当场删），又不能让 findChildren 再找到它（旧芯片取序号越界）
            w->hide();
            w->setParent(nullptr);
            w->deleteLater();
        }
        delete pItem;
    }
    m_lstChipNodes.clear();
    const auto addChip = [this](const QString& strNode, bool bRemovable) {
        if (!m_lstChipNodes.isEmpty()) m_pChipRow->addWidget(new QLabel(QStringLiteral("→"), m_pChipHost));   // 20261109 ZJH 箭头（不译）
        auto* pChip = new QPushButton(m_pChipHost);          // 20261109 ZJH 芯片
        pChip->setObjectName(QStringLiteral("asmChainChip"));
        pChip->setProperty("chainNode", strNode);            // 20261109 ZJH 它对着哪个节点
        pChip->setCheckable(true);
        connect(pChip, &QPushButton::clicked, this, [this, strNode] {   // 20261109 ZJH 请模板页调它
            emit toolSelected(strNode);
            syncChips();   // 20261109 ZJH 评审次要 13：按下态以宿主刷回来的选中为准（宿主没接住时不留个假按下）
        });
        m_pChipRow->addWidget(pChip);
        if (bRemovable) {                                    // 20261109 ZJH 链上的工具才能删
            auto* pDel = new QToolButton(m_pChipHost);
            pDel->setObjectName(QStringLiteral("asmChainRemove"));
            pDel->setProperty("chainNode", strNode);
            pDel->setIcon(themedIcon(QString::fromLatin1(icons::kClose)));   // 20261109 ZJH Lucide 的 x（P3-b：不在文字里放符号图标）
            pDel->setToolTip(tr("从链上删掉「%1」（前后接上；取数里用到它的退回 Mark）").arg(strNode));
            pDel->setAutoRaise(true);
            connect(pDel, &QToolButton::clicked, this, [this, strNode] { emit removeRequested(strNode); });
            m_pChipRow->addWidget(pDel);
        }
        m_lstChipNodes << strNode;
    };
    for (int i = 0; i < m_view.vecTools.size(); ++i) addChip(m_view.vecTools.at(i).strName, i > 0);   // 20261109 ZJH Mark 不能删
    if (m_view.bPick) addChip(assembly::kMarkPickNode, false);   // 20261109 ZJH 取数随链，不单删
}

// 20261109 ZJH 芯片只改字与按下
void AsmMarkChainBar::syncChips() {
    for (QPushButton* p : m_pChipHost->findChildren<QPushButton*>(QStringLiteral("asmChainChip"))) {
        const QString strNode = p->property("chainNode").toString();   // 20261109 ZJH 它对着的节点
        const int nAt = static_cast<int>(m_lstChipNodes.indexOf(strNode));   // 20261109 ZJH 第几颗
        if (nAt < 0) continue;                                                // 20261109 ZJH 防御：不是这一排的
        const QString strType = typeOf(strNode);
        QString strText;   // 20261109 ZJH 芯片上的字
        if (strNode == assembly::kMarkPickNode) {
            strText = tr("Mark 取数");
        } else if (nAt == 0) {   // 20261109 ZJH 链头写定位方式
            strText = tr("① %1 · %2").arg(strNode, ToolCatalog::info(strType).strDisplay);
        } else {
            static const QString s_strNo = QStringLiteral("①②③④⑤⑥⑦⑧⑨⑩");   // 20261109 ZJH 序号（数据，不译）
            strText = (nAt < s_strNo.size() ? QString(s_strNo.at(nAt)) : QString::number(nAt + 1)) + QLatin1Char(' ') + strNode;
        }
        p->setText(strText);
        p->setToolTip(strNode == assembly::kMarkPickNode ? tr("看最终的 Mark：图上画十字与方向，提示行说位置与角度") : tr("在下面的图上调「%1」").arg(strNode));
        p->setChecked(strNode == m_view.strSelected);        // 20261109 ZJH 模板页此刻对着它
    }
}

// 20261109 ZJH 链上节点的类型
QString AsmMarkChainBar::typeOf(const QString& strNode) const {
    for (const AsmChainTool& t : m_view.vecTools) {
        if (t.strName == strNode) return t.strType;
    }
    return QString();
}

// 20261109 ZJH 取数一行按 m_view 摆
void AsmMarkChainBar::syncPickRow() {
    m_pPickRow->setVisible(m_view.bPick);                    // 20261109 ZJH 有链才露
    if (!m_view.bPick) return;
    m_bSyncing = true;                                       // 20261109 ZJH 程序化摆不发
    const QSignalBlocker b1(m_pPoint), b2(m_pX), b3(m_pY), b4(m_pAngle), b5(m_pLineA), b6(m_pLineB);
    for (QComboBox* p : {m_pPoint, m_pX, m_pY, m_pAngle, m_pLineA, m_pLineB}) p->clear();
    m_pAngle->addItem(tr("不要角度"), QString());            // 20261109 ZJH 不出角度（0°）
    for (const AsmChainTool& t : m_view.vecTools) {          // 20261109 ZJH 逐个工具列它能出的
        const assembly::AsmChainOutputs o = assembly::asmChainOutputs(t.strType);
        if (o.bPoint) {
            m_pPoint->addItem(tr("%1 · %2").arg(t.strName, pointText(t.strType)), QStringLiteral("p:") + t.strName);
            m_pLineA->addItem(t.strName, t.strName);
            m_pLineB->addItem(t.strName, t.strName);
        }
        for (const QString& f : o.lstCoords) {
            m_pX->addItem(tr("X = %1 · %2").arg(t.strName, coordText(f)), t.strName + QLatin1Char('.') + f);
            m_pY->addItem(tr("Y = %1 · %2").arg(t.strName, coordText(f)), t.strName + QLatin1Char('.') + f);
        }
        if (!o.strAngle.isEmpty()) m_pAngle->addItem(tr("%1 · %2").arg(t.strName, angleText(t.strType, o.strAngle)), QStringLiteral("a:") + t.strName + QLatin1Char('.') + o.strAngle);
    }
    m_pPoint->addItem(tr("按坐标：X、Y 分开取…"), QStringLiteral("xy"));
    m_pAngle->addItem(tr("两点连线…"), QStringLiteral("line"));
    const auto val = [this](const char* szKey) { return m_view.psPick.value(QLatin1String(szKey)).toString(); };
    const bool bXY = !val("xFrom").isEmpty();                // 20261109 ZJH 按坐标
    selectData(m_pPoint, bXY ? QStringLiteral("xy") : QStringLiteral("p:") + val("pointFrom"));
    selectData(m_pX, val("xFrom"));
    selectData(m_pY, val("yFrom"));
    m_pX->setVisible(bXY);
    m_pY->setVisible(bXY);
    const QStringList lstLine = val("lineFrom").split(QLatin1Char(';'), Qt::SkipEmptyParts);   // 20261109 ZJH 两点连线
    const bool bLine = lstLine.size() == 2;
    selectData(m_pAngle, bLine ? QStringLiteral("line") : (val("angleFrom").isEmpty() ? QString() : QStringLiteral("a:") + val("angleFrom")));
    if (bLine) {
        selectData(m_pLineA, lstLine.at(0));
        selectData(m_pLineB, lstLine.at(1));
    }
    m_pLineA->setVisible(bLine);
    m_pLineB->setVisible(bLine);
    m_bSyncing = false;
}

// 20261109 ZJH 按此刻几个下拉拼出取数、发出去
void AsmMarkChainBar::emitPick() {
    abi::ParamSet ps;   // 20261109 ZJH 五个键整份
    for (const char* szKey : {"pointFrom", "xFrom", "yFrom", "angleFrom", "lineFrom"}) ps.set(QLatin1String(szKey), QString());
    const QString strPoint = m_pPoint->currentData().toString();   // 20261109 ZJH p:工具 / xy
    if (strPoint == QLatin1String("xy")) {                          // 20261109 ZJH 按坐标：X / Y 没选过就取第一项与第二项（列、行）
        if (m_pX->count() == 0) {   // 20261109 ZJH 链上没有出坐标的工具：下拉退回方案里那份
            syncPickRow();
            return;
        }
        const bool bFirst = m_pX->isHidden();                        // 20261109 ZJH 刚切过来（X / Y 还藏着）
        const QString strX = bFirst ? m_pX->itemData(0).toString() : m_pX->currentData().toString();
        const QString strY = bFirst ? m_pY->itemData(std::min(1, m_pY->count() - 1)).toString() : m_pY->currentData().toString();
        ps.set(QStringLiteral("xFrom"), strX);
        ps.set(QStringLiteral("yFrom"), strY);
    } else {
        ps.set(QStringLiteral("pointFrom"), strPoint.mid(2));       // 20261109 ZJH 去掉「p:」
    }
    const QString strAngle = m_pAngle->currentData().toString();   // 20261109 ZJH "" / a:工具.字段 / line
    if (strAngle == QLatin1String("line")) {                        // 20261109 ZJH 两点连线：没选过就取前两个出点的工具
        if (m_pLineA->count() < 2) {   // 20261109 ZJH 出点的工具不到两个：连不了线，下拉退回方案里那份
            syncPickRow();
            return;
        }
        const bool bFirst = m_pLineA->isHidden();                    // 20261109 ZJH 刚切过来（A / B 还藏着）
        const QString strA = bFirst ? m_pLineA->itemData(0).toString() : m_pLineA->currentData().toString();
        const QString strB = bFirst ? m_pLineB->itemData(1).toString() : m_pLineB->currentData().toString();
        ps.set(QStringLiteral("lineFrom"), strA + QLatin1Char(';') + strB);
    } else if (strAngle.startsWith(QLatin1String("a:"))) {
        ps.set(QStringLiteral("angleFrom"), strAngle.mid(2));       // 20261109 ZJH 去掉「a:」
    }
    emit pickChanged(ps);   // 20261109 ZJH 交给页面写（写不成页面按方案刷回来）
}

// 20261109 ZJH 几何运算一行按选中的摆
void AsmMarkChainBar::syncGeoRow() {
    const bool bGeo = typeOf(m_view.strSelected) == QLatin1String("GeoCalc");   // 20261109 ZJH 选中的是几何运算
    m_pGeoRow->setVisible(bGeo);
    if (!bGeo) return;
    m_bSyncing = true;
    const QSignalBlocker b1(m_pGeoA), b2(m_pGeoB), b3(m_pGeoMeasure);
    m_pGeoName->setText(tr("%1：").arg(m_view.strSelected));
    m_pGeoA->clear();
    m_pGeoB->clear();
    m_pGeoA->addItem(tr("（选元素 A）"), QString());
    m_pGeoB->addItem(tr("（选元素 B）"), QString());
    for (const AsmChainTool& t : m_view.vecTools) {          // 20261109 ZJH 只列排在它前面的
        if (t.strName == m_view.strSelected) break;
        if (!assembly::asmChainGeoElementOk(t.strType)) continue;   // 20261109 ZJH 评审重要 3：卡尺不出 row / col，不能当元素
        m_pGeoA->addItem(t.strName, t.strName);
        m_pGeoB->addItem(t.strName, t.strName);
    }
    const QStringList lst = m_view.mapGeo.value(m_view.strSelected);   // 20261109 ZJH {A, B, 算法}
    selectData(m_pGeoA, lst.value(0));
    selectData(m_pGeoB, lst.value(1));
    selectData(m_pGeoMeasure, lst.value(2));
    m_bSyncing = false;
}

// 20261109 ZJH 按几何运算三个下拉发出去（两个元素都选了才发）
void AsmMarkChainBar::emitGeo() {
    const QString strA = m_pGeoA->currentData().toString();
    const QString strB = m_pGeoB->currentData().toString();
    if (strA.isEmpty() || strB.isEmpty()) return;   // 20261109 ZJH 还差一个：先不写
    emit geoChanged(m_view.strSelected, strA, strB, m_pGeoMeasure->currentData().toString());
}

// ---- 20261109 ZJH 用例口子 ----

QStringList AsmMarkChainBar::chips() const { return m_lstChipNodes; }

QString AsmMarkChainBar::chipText(const QString& strNode) const {
    for (QPushButton* p : m_pChipHost->findChildren<QPushButton*>(QStringLiteral("asmChainChip"))) {
        if (p->property("chainNode").toString() == strNode) return p->text();
    }
    return QString();
}

bool AsmMarkChainBar::pressChip(const QString& strNode) {
    for (QPushButton* p : m_pChipHost->findChildren<QPushButton*>(QStringLiteral("asmChainChip"))) {
        if (p->property("chainNode").toString() != strNode || !p->isEnabled()) continue;
        p->click();
        return true;
    }
    return false;
}

bool AsmMarkChainBar::pressRemove(const QString& strNode) {
    for (QToolButton* p : m_pChipHost->findChildren<QToolButton*>(QStringLiteral("asmChainRemove"))) {
        if (p->property("chainNode").toString() != strNode || !p->isEnabled()) continue;
        p->click();
        return true;
    }
    return false;
}

QStringList AsmMarkChainBar::addChoices() const {
    QStringList lst;
    for (QAction* a : m_pAdd->menu()->actions()) lst << a->data().toString();
    return lst;
}

bool AsmMarkChainBar::pickAdd(const QString& strKey) {
    if (!m_pAdd->isEnabled()) return false;
    for (QAction* a : m_pAdd->menu()->actions()) {
        if (a->data().toString() != strKey || !a->isEnabled()) continue;
        a->trigger();
        return true;
    }
    return false;
}

bool AsmMarkChainBar::addEnabled() const { return m_pAdd->isEnabled(); }
bool AsmMarkChainBar::pickRowVisible() const { return m_pPickRow->isVisibleTo(this); }
QStringList AsmMarkChainBar::pointChoices() const { return dataOf(m_pPoint); }
QStringList AsmMarkChainBar::coordChoices() const { return dataOf(m_pX); }
QStringList AsmMarkChainBar::angleChoices() const { return dataOf(m_pAngle); }
bool AsmMarkChainBar::geoRowVisible() const { return m_pGeoRow->isVisibleTo(this); }

bool AsmMarkChainBar::choosePoint(const QString& strData) {
    const int n = m_pPoint->findData(strData);
    if (n < 0 || !pickRowVisible()) return false;
    m_pPoint->setCurrentIndex(n);
    emit m_pPoint->activated(n);   // 20261109 ZJH 与用户选同一条路
    return true;
}

bool AsmMarkChainBar::chooseXY(const QString& strX, const QString& strY) {
    const int nX = m_pX->findData(strX), nY = m_pY->findData(strY);
    if (nX < 0 || nY < 0 || !pickRowVisible()) return false;
    m_pPoint->setCurrentIndex(m_pPoint->findData(QStringLiteral("xy")));
    m_pX->setVisible(true);   // 20261109 ZJH 已在按坐标（emitPick 读此刻的 X / Y）
    m_pY->setVisible(true);
    m_pX->setCurrentIndex(nX);
    m_pY->setCurrentIndex(nY);
    emit m_pY->activated(nY);
    return true;
}

bool AsmMarkChainBar::chooseAngle(const QString& strData) {
    const int n = m_pAngle->findData(strData);
    if (n < 0 || !pickRowVisible()) return false;
    m_pAngle->setCurrentIndex(n);
    emit m_pAngle->activated(n);
    return true;
}

bool AsmMarkChainBar::chooseLine(const QString& strA, const QString& strB) {
    const int nA = m_pLineA->findData(strA), nB = m_pLineB->findData(strB);
    if (nA < 0 || nB < 0 || !pickRowVisible()) return false;
    m_pAngle->setCurrentIndex(m_pAngle->findData(QStringLiteral("line")));
    m_pLineA->setVisible(true);
    m_pLineB->setVisible(true);
    m_pLineA->setCurrentIndex(nA);
    m_pLineB->setCurrentIndex(nB);
    emit m_pLineB->activated(nB);
    return true;
}

bool AsmMarkChainBar::chooseGeo(const QString& strA, const QString& strB, const QString& strMeasure) {
    const int nA = m_pGeoA->findData(strA), nB = m_pGeoB->findData(strB), nM = m_pGeoMeasure->findData(strMeasure);
    if (nA < 0 || nB < 0 || nM < 0 || !geoRowVisible()) return false;
    m_pGeoA->setCurrentIndex(nA);
    m_pGeoB->setCurrentIndex(nB);
    m_pGeoMeasure->setCurrentIndex(nM);
    emit m_pGeoMeasure->activated(nM);
    return true;
}

}  // namespace quartz::ui
