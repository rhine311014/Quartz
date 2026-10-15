// 20261011 ZJH Q2b-T5 工具工作区（见头文件）
#include "ToolWorkspace.h"
#include "EditorKeys.h"     // keys::undo / redo：撤销快捷键
#include "I18n.h"           // trTool / trToolField：插件给的显示串按界面语言
#include "NodeRefs.h"       // refsIn：断开菜单列出这个参数读的源
#include "SolutionInterface.h"   // 20261015 ZJH Q13c-T3：能不能开放（exposeTypesFor）
#include "Theme.h"          // 主题令牌
#include "ToolCatalog.h"    // 类型显示名、工具说明
#include "ToolConnect.h"    // 候选（参数侧 / 结果侧 / 触发）
#include "ToolRegistry.h"

#include <QAction>   // 20261015 ZJH Q13c-T3：菜单项灰掉并改字
#include <QApplication>
#include <QDrag>
#include <QDragEnterEvent>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QDoubleValidator>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMap>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScrollArea>
#include <QScrollBar>
#include <QShortcut>
#include <QStyle>
#include <QTimer>   // 20261012 ZJH Q5-T6：高亮到期
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>
#include <functional>

namespace quartz::ui {

namespace {

constexpr const char* kMimeResult = "application/x-quartz-result";   // 20261011 ZJH 结果页签拖出去的负载：「节点\n字段」
constexpr int kRowGap = 26;                                          // 20261011 ZJH 卡片行与面板之间的空隙（弧线画在这里）

// 20261011 ZJH 竖排名称签：文字转 90° 画（蓝底白字）
class WsVertLabel : public QWidget {
public:
    explicit WsVertLabel(QWidget* pParent) : QWidget(pParent) { setFixedWidth(26); }
    void setText(const QString& str) {
        m_str = str;
        setToolTip(str);
        update();
    }
    QString text() const { return m_str; }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        const ThemeTokens& t = Theme::instance().tokens();
        QPainterPath path;
        path.addRoundedRect(QRectF(rect()).adjusted(1, 4, -1, -4), 4.0, 4.0);
        p.fillPath(path, t.colorPrimary);
        p.setPen(t.colorOnAccent);
        p.translate(width() / 2.0, height() / 2.0);
        p.rotate(90.0);
        const QFontMetrics fm(font());
        const QString str = fm.elidedText(m_str, Qt::ElideRight, std::max(10, height() - 16));
        p.drawText(QRect(-(height() - 16) / 2, -fm.height() / 2, height() - 16, fm.height()), Qt::AlignCenter, str);
    }

private:
    QString m_str;   // 20261011 ZJH 文字
};

// 20261011 ZJH 结果页签的身体：按住拖出去 = 带着「节点.字段」去放置区
class WsDragFrame : public QFrame {
public:
    WsDragFrame(const QString& strNode, const QString& strField, QWidget* pParent) : QFrame(pParent), m_strNode(strNode), m_strField(strField) {}

protected:
    void mousePressEvent(QMouseEvent* pEvent) override {
        if (pEvent->button() == Qt::LeftButton) m_ptPress = pEvent->position().toPoint();
        QFrame::mousePressEvent(pEvent);
    }
    void mouseMoveEvent(QMouseEvent* pEvent) override {
        if (!(pEvent->buttons() & Qt::LeftButton)) return;
        if ((pEvent->position().toPoint() - m_ptPress).manhattanLength() < QApplication::startDragDistance()) return;
        auto* pMime = new QMimeData();
        pMime->setData(QLatin1String(kMimeResult), (m_strNode + QLatin1Char('\n') + m_strField).toUtf8());
        auto* pDrag = new QDrag(this);
        pDrag->setMimeData(pMime);
        pDrag->exec(Qt::LinkAction);
    }

private:
    QString m_strNode, m_strField;   // 20261011 ZJH 负载
    QPoint m_ptPress;                // 20261011 ZJH 按下点
};

// 20261011 ZJH 放置区：接结果页签拖来的负载
class WsDropZone : public QFrame {
public:
    std::function<void(const QString& strNode, const QString& strField, const QPoint& ptGlobal)> fnDropped;   // 20261011 ZJH 放下了
    explicit WsDropZone(QWidget* pParent) : QFrame(pParent) { setAcceptDrops(true); }

protected:
    void dragEnterEvent(QDragEnterEvent* pEvent) override {
        if (pEvent->mimeData()->hasFormat(QLatin1String(kMimeResult))) {
            pEvent->acceptProposedAction();
            setProperty("hot", true);   // 20261011 ZJH 拖进来：变蓝（样式表按属性）
            style()->unpolish(this);
            style()->polish(this);
        }
    }
    void dragLeaveEvent(QDragLeaveEvent*) override {
        setProperty("hot", false);
        style()->unpolish(this);
        style()->polish(this);
    }
    void dropEvent(QDropEvent* pEvent) override {
        setProperty("hot", false);
        style()->unpolish(this);
        style()->polish(this);
        const QStringList lst = QString::fromUtf8(pEvent->mimeData()->data(QLatin1String(kMimeResult))).split(QLatin1Char('\n'));
        if (lst.size() != 2 || !fnDropped) return;
        pEvent->acceptProposedAction();
        fnDropped(lst.at(0), lst.at(1), mapToGlobal(pEvent->position().toPoint()));
    }
};

// 20261011 ZJH 数值页签的值：双击 = 请工作区就地开输入框（不弹窗）
class WsValueLabel : public QLabel {
public:
    std::function<void()> fnEdit;   // 20261011 ZJH 双击
    using QLabel::QLabel;

protected:
    void mouseDoubleClickEvent(QMouseEvent*) override {
        if (fnEdit) fnEdit();
    }
};

// 20261011 ZJH 卡片：双击切到那个工具
class WsCardFrame : public QFrame {
public:
    std::function<void()> fnActivated;   // 20261011 ZJH 双击
    using QFrame::QFrame;

protected:
    void mouseDoubleClickEvent(QMouseEvent*) override {
        if (fnActivated) fnActivated();
    }
};

// 20261011 ZJH 画一条从 a 到 b 的竖向 S 形弧线，b 端画朝下的小箭头
void drawArc(QPainter& p, const QPointF& a, const QPointF& b, const QColor& c, bool bDashed) {
    QPen pen(c, 2.0);
    if (bDashed) pen.setStyle(Qt::DashLine);
    p.setPen(pen);
    p.setBrush(Qt::NoBrush);
    QPainterPath path(a);
    const double dMid = (a.y() + b.y()) / 2.0;   // 20261011 ZJH 中段高度
    path.cubicTo(QPointF(a.x(), dMid), QPointF(b.x(), dMid), b);
    p.drawPath(path);
    p.setPen(Qt::NoPen);
    p.setBrush(c);
    p.drawPolygon(QPolygonF{b, b + QPointF(-5.0, -8.0), b + QPointF(5.0, -8.0)});
}

// 20261011 ZJH Q2d-T11：按标识找页签（普通工具 = 键；群组 = 「成员.键」）
const WsParamTab* findParamTab(const WsModel& m, const QString& strId) {
    for (const WsParamTab& t : m.vecParams) {
        if (t.tabId() == strId) return &t;
    }
    return nullptr;
}
const WsResultTab* findResultTab(const WsModel& m, const QString& strId) {
    for (const WsResultTab& r : m.vecResults) {
        if (r.tabId() == strId) return &r;
    }
    return nullptr;
}
// 20261011 ZJH Q2d-T11：页签 / 卡片这一头是哪个工具（群组 = 成员；普通 = 本工具）
QString ownerOrSelf(const WsModel& m, const QString& strOwner) { return strOwner.isEmpty() ? m.strNode : strOwner; }
// 20261011 ZJH Q2d-T11：参数页签「连接自…」的候选（群组只给组外、且不在群组下游的）。标识不是页签时按「本工具的键」算（同原来）
QVector<FieldCand> sourcesOf(const WsModel& m, const vision::Flow& flow, const vision::ToolRegistry& registry, const QString& strId) {
    const WsParamTab* pTab = findParamTab(m, strId);
    const QString strOwner = pTab ? ownerOrSelf(m, pTab->strOwner) : m.strNode;
    const QString strKey = pTab ? pTab->strKey : strId;
    return m.bGroup ? groupParamSources(flow, registry, m.lstMembers, strOwner, strKey) : paramSources(flow, registry, strOwner, strKey);
}
// 20261011 ZJH Q2d-T11：结果页签「连接至…」的候选（群组只给组外、且不在群组上游的）
QVector<ResultTarget> targetsOf(const WsModel& m, const vision::Flow& flow, const vision::ToolRegistry& registry, const QString& strId) {
    const WsResultTab* pTab = findResultTab(m, strId);
    const QString strOwner = pTab ? ownerOrSelf(m, pTab->strOwner) : m.strNode;
    const QString strField = pTab ? pTab->strField : strId;
    return m.bGroup ? groupResultTargets(flow, registry, m.lstMembers, strOwner, strField) : resultTargets(flow, registry, strOwner, strField);
}

}  // namespace

ToolWorkspace::ToolWorkspace(QWidget* pParent) : QWidget(pParent) {
    auto* pV = new QVBoxLayout(this);
    pV->setContentsMargins(10, 8, 10, 6);
    pV->setSpacing(kRowGap);
    m_pEmptyHint = new QLabel(tr("在左边的工具流程里点一个工具：它的参数、结果与前后连接在这里"), this);
    m_pEmptyHint->setWordWrap(true);
    pV->addWidget(m_pEmptyHint);
    // 20261011 ZJH 上方卡片行：前序（左）、输入触发（右）
    m_pPredRow = new QWidget(this);
    auto* pPredRowL = new QHBoxLayout(m_pPredRow);
    pPredRowL->setContentsMargins(36, 0, 0, 0);   // 20261011 ZJH 让开名称签
    m_pPredL = new QHBoxLayout();
    m_pTrigInL = new QHBoxLayout();
    pPredRowL->addLayout(m_pPredL);
    pPredRowL->addStretch(1);
    pPredRowL->addLayout(m_pTrigInL);
    pV->addWidget(wrapHScroll(m_pPredRow));   // 20261011 ZJH Q2b 评审 C3：卡片多了横向滚，不撑最小宽度
    // 20261011 ZJH 面板
    m_pPanel = new QFrame(this);
    m_pPanel->setObjectName(QStringLiteral("wsPanel"));
    auto* pGrid = new QGridLayout(m_pPanel);
    pGrid->setContentsMargins(4, 4, 6, 4);
    pGrid->setHorizontalSpacing(6);
    pGrid->setVerticalSpacing(6);

    auto* pName = new WsVertLabel(m_pPanel);
    pName->setObjectName(QStringLiteral("wsName"));
    m_pNameTab = pName;   // 20261011 ZJH 名称签
    pGrid->addWidget(pName, 0, 0, 3, 1);
    // 20261011 ZJH 上沿：参数页签 + 「+」 + … + 「⚡ 触发器」 + ×
    auto* pTop = new QHBoxLayout();
    auto* pParamBox = new QWidget(m_pPanel);   // 20261011 ZJH Q2b 评审 C3：参数页签 + 「+」一起装进横向滚动区
    auto* pParamBoxL = new QHBoxLayout(pParamBox);
    pParamBoxL->setContentsMargins(0, 0, 0, 0);
    m_pParamL = new QHBoxLayout();
    m_pParamL->setSpacing(4);
    pParamBoxL->addLayout(m_pParamL);
    m_pBtnAddParam = new QToolButton(pParamBox);
    m_pBtnAddParam->setText(QStringLiteral("+"));   // i18n: skip（图标字）
    m_pBtnAddParam->setToolTip(tr("把其余数值参数加成页签"));
    pParamBoxL->addWidget(m_pBtnAddParam, 0, Qt::AlignTop);
    pParamBoxL->addStretch(1);
    pTop->addWidget(wrapHScroll(pParamBox), 1);
    auto* pTrigIn = new QFrame(m_pPanel);
    pTrigIn->setObjectName(QStringLiteral("wsTrigIn"));
    auto* pTrigInL = new QHBoxLayout(pTrigIn);
    pTrigInL->setContentsMargins(6, 2, 6, 2);
    auto* pTrigInLabel = new QLabel(tr("⚡ 触发器"), pTrigIn);
    pTrigInL->addWidget(pTrigInLabel);
    auto* pTrigInPlus = new QToolButton(pTrigIn);
    pTrigInPlus->setText(QStringLiteral("+"));   // i18n: skip（图标字）
    pTrigInPlus->setToolTip(tr("加一条触发连接：那个工具跑完才跑这个"));
    pTrigInL->addWidget(pTrigInPlus);
    pTrigIn->setContextMenuPolicy(Qt::CustomContextMenu);
    m_pTrigInTab = pTrigIn;
    pTop->addWidget(pTrigIn, 0, Qt::AlignTop);
    m_pBtnDelete = new QToolButton(m_pPanel);
    m_pBtnDelete->setText(QStringLiteral("×"));   // i18n: skip（图标字）
    m_pBtnDelete->setToolTip(tr("删除这个工具"));
    pTop->addWidget(m_pBtnDelete, 0, Qt::AlignTop);
    pGrid->addLayout(pTop, 0, 1);
    // 20261011 ZJH 中间：图像位 + 快速信息
    auto* pMid = new QHBoxLayout();
    m_pImageHost = new QWidget(m_pPanel);
    auto* pImageL = new QVBoxLayout(m_pImageHost);
    pImageL->setContentsMargins(0, 0, 0, 0);
    m_pImageHint = new QLabel(tr("（图像）"), m_pImageHost);
    m_pImageHint->setAlignment(Qt::AlignCenter);
    m_pImageHint->setMinimumHeight(120);
    pImageL->addWidget(m_pImageHint, 1);
    pMid->addWidget(m_pImageHost, 1);
    auto* pInfoCol = new QVBoxLayout();
    m_pBtnInfo = new QToolButton(m_pPanel);
    m_pBtnInfo->setText(QStringLiteral("›"));   // i18n: skip（图标字）
    m_pBtnInfo->setToolTip(tr("收起 / 展开快速信息"));
    m_pBtnInfo->setAutoRaise(true);
    pInfoCol->addWidget(m_pBtnInfo, 0, Qt::AlignLeft | Qt::AlignTop);
    m_pInfo = new QLabel(m_pPanel);
    m_pInfo->setWordWrap(true);
    m_pInfo->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    m_pInfo->setFixedWidth(170);
    m_pInfo->setTextInteractionFlags(Qt::TextSelectableByMouse);
    pInfoCol->addWidget(m_pInfo, 1);
    pMid->addLayout(pInfoCol);
    pGrid->addLayout(pMid, 1, 1);
    // 20261011 ZJH 下沿：结果页签 + 「+」 + … + 输出触发
    auto* pBottom = new QHBoxLayout();
    auto* pResultBox = new QWidget(m_pPanel);   // 20261011 ZJH Q2b 评审 C3：结果页签 + 「+」一起装进横向滚动区
    auto* pResultBoxL = new QHBoxLayout(pResultBox);
    pResultBoxL->setContentsMargins(0, 0, 0, 0);
    m_pResultL = new QHBoxLayout();
    m_pResultL->setSpacing(4);
    pResultBoxL->addLayout(m_pResultL);
    m_pBtnAddResult = new QToolButton(pResultBox);
    m_pBtnAddResult->setText(QStringLiteral("+"));   // i18n: skip（图标字）
    m_pBtnAddResult->setToolTip(tr("把其余结果加成页签"));
    pResultBoxL->addWidget(m_pBtnAddResult, 0, Qt::AlignBottom);
    pResultBoxL->addStretch(1);
    pBottom->addWidget(wrapHScroll(pResultBox), 1);
    auto* pTrigOut = new QFrame(m_pPanel);
    pTrigOut->setObjectName(QStringLiteral("wsTrigOut"));
    auto* pTrigOutL = new QHBoxLayout(pTrigOut);
    pTrigOutL->setContentsMargins(6, 2, 6, 2);
    pTrigOutL->addWidget(new QLabel(tr("默认 触发器 ⚡"), pTrigOut));
    pTrigOut->setContextMenuPolicy(Qt::CustomContextMenu);
    pTrigOut->setToolTip(tr("右键：让后面的某个工具等这个工具跑完再跑"));
    m_pTrigOutTab = pTrigOut;
    pBottom->addWidget(pTrigOut, 0, Qt::AlignBottom);
    // 20261011 ZJH Q2d：条件工具的「默认」分支页签（MERLIC：条件分支有「条件 / 默认」两个分支触发器）——条件不成立、没写条件或出错时跑
    auto* pElseOut = new QFrame(m_pPanel);
    pElseOut->setObjectName(QStringLiteral("wsElseOut"));
    auto* pElseOutL = new QHBoxLayout(pElseOut);
    pElseOutL->setContentsMargins(6, 2, 6, 2);
    pElseOutL->addWidget(new QLabel(tr("默认 ⚡"), pElseOut));
    pElseOut->setContextMenuPolicy(Qt::CustomContextMenu);
    pElseOut->setToolTip(tr("右键：条件不成立、没写条件或出错时跑哪个工具"));
    m_pElseOutTab = pElseOut;
    pBottom->addWidget(pElseOut, 0, Qt::AlignBottom);
    pGrid->addLayout(pBottom, 2, 1);
    pGrid->setRowStretch(1, 1);
    pGrid->setColumnStretch(1, 1);
    pV->addWidget(m_pPanel, 1);
    // 20261011 ZJH 下方卡片行：后续（左）、输出触发（右）
    auto* pSuccRow = new QWidget(this);
    pSuccRow->setObjectName(QStringLiteral("wsSuccRow"));
    auto* pSuccRowL = new QHBoxLayout(pSuccRow);
    pSuccRowL->setContentsMargins(36, 0, 0, 0);
    m_pSuccL = new QHBoxLayout();
    m_pTrigOutL = new QHBoxLayout();
    m_pElseOutL = new QHBoxLayout();   // 20261011 ZJH Q2d：默认支卡片
    pSuccRowL->addLayout(m_pSuccL);
    pSuccRowL->addStretch(1);
    pSuccRowL->addLayout(m_pTrigOutL);
    pSuccRowL->addLayout(m_pElseOutL);
    pV->addWidget(wrapHScroll(pSuccRow));   // 20261011 ZJH Q2b 评审 C3
    // 20261011 ZJH 最底下：放置区 + 状态栏
    auto* pFoot = new QHBoxLayout();
    pFoot->setSpacing(10);
    auto* pDrop = new WsDropZone(this);
    pDrop->setObjectName(QStringLiteral("wsDrop"));
    auto* pDropL = new QHBoxLayout(pDrop);
    pDropL->setContentsMargins(8, 4, 8, 4);
    auto* pDropLabel = new QLabel(tr("放在此处以创建连接（把结果页签上的 ▼ 拖进来）"), pDrop);
    pDropLabel->setAlignment(Qt::AlignCenter);
    pDropL->addWidget(pDropLabel);
    pDrop->fnDropped = [this](const QString& strNode, const QString& strField, const QPoint& ptGlobal) {
        if (strNode != m_model.strNode) return;   // 20261011 ZJH 只认本工具的结果
        showTargetMenu(strField, ptGlobal);       // 20261011 ZJH 放下 = 弹出候选（工具 ▸ 参数）
    };
    m_pDropZone = pDrop;
    pFoot->addWidget(pDrop, 1);
    m_pStatus = new QLabel(this);
    m_pStatus->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_pStatus->setMaximumWidth(260);   // 20261011 ZJH Q2b 评审 C3：长实例名不撑宽（文字在 refreshInfo 里省略）
    pFoot->addWidget(m_pStatus);
    pV->addLayout(pFoot);
    // 20261011 ZJH 主题样式：面板深蓝边框、放置区灰虚线（拖进来变蓝）、触发页签细边框、标黄页签
    auto fnStyle = [this] {
        const ThemeTokens& t = Theme::instance().tokens();
        setStyleSheet(QStringLiteral(
                          "QFrame#wsPanel{border:2px solid %1;border-radius:4px;background:%2;}"
                          "QFrame#wsDrop{border:1px dashed %3;border-radius:4px;color:%3;}"
                          "QFrame#wsDrop[hot=\"true\"]{border:1px dashed %1;background:%4;}"
                          "QFrame#wsTrigIn,QFrame#wsTrigOut,QFrame#wsElseOut,QFrame#wsTabBody{border:1px solid %3;border-radius:4px;background:%2;}"
                          "QFrame#wsTabBody[unset=\"true\"]{background:%5;}"
                          "QFrame#wsTabBody[tuned=\"true\"]{border:2px solid %7;}"   // 20261012 ZJH Q5-T6：调过的参数（强调色描边）
                          "QFrame#wsCardTop{background:%1;color:%6;border-top-left-radius:4px;border-top-right-radius:4px;}"
                          "QFrame#wsCardBottom{background:%2;border:1px solid %3;}")   // i18n: skip（样式表）
                          .arg(t.colorPrimary.name(), t.colorPanel.name(), t.colorTextDim.name(), t.colorSelected.name(), t.colorWarnFill.name(),
                               t.colorOnAccent.name(), t.colorAccent.name()));
    };
    fnStyle();
    connect(&Theme::instance(), &Theme::changed, this, fnStyle);
    // 20261011 ZJH 接线
    connect(m_pBtnAddParam, &QToolButton::clicked, this, [this] {
        QMenu menu(this);
        for (const QString& strKey : m_model.lstMoreParams) menu.addAction(strKey, this, [this, strKey] { addParamTab(strKey); });
        if (menu.isEmpty()) menu.addAction(tr("（没有别的数值参数）"))->setEnabled(false);
        menu.exec(m_pBtnAddParam->mapToGlobal(QPoint(0, m_pBtnAddParam->height())));
    });
    connect(m_pBtnAddResult, &QToolButton::clicked, this, [this] {
        QMenu menu(this);
        for (const QString& strField : m_model.lstMoreResults) menu.addAction(strField, this, [this, strField] { addResultTab(strField); });
        if (menu.isEmpty()) menu.addAction(tr("（没有别的结果）"))->setEnabled(false);
        menu.exec(m_pBtnAddResult->mapToGlobal(QPoint(0, m_pBtnAddResult->height())));
    });
    connect(pTrigInPlus, &QToolButton::clicked, this, [this, pTrigInPlus] { showTriggerInMenu(pTrigInPlus->mapToGlobal(QPoint(0, pTrigInPlus->height()))); });
    connect(pTrigIn, &QWidget::customContextMenuRequested, this, [this, pTrigIn](const QPoint& pt) { showTriggerInMenu(pTrigIn->mapToGlobal(pt)); });
    connect(pTrigOut, &QWidget::customContextMenuRequested, this, [this, pTrigOut](const QPoint& pt) { showTriggerOutMenu(pTrigOut->mapToGlobal(pt)); });
    connect(pElseOut, &QWidget::customContextMenuRequested, this, [this, pElseOut](const QPoint& pt) { showBranchMenu(true, pElseOut->mapToGlobal(pt)); });   // 20261011 ZJH Q2d
    connect(m_pBtnDelete, &QToolButton::clicked, this, [this] {
        if (m_model.bValid) emit deleteRequested(m_model.strNode);
    });
    connect(m_pBtnInfo, &QToolButton::clicked, this, [this] {
        m_bInfoOpen = !m_bInfoOpen;   // 20261011 ZJH 收起 / 展开（所有工具一起）
        m_pInfo->setVisible(m_bInfoOpen);
        m_pBtnInfo->setText(m_bInfoOpen ? QStringLiteral("›") : QStringLiteral("‹"));   // i18n: skip（图标字）
    });
    // 20261011 ZJH 撤销 / 重做：焦点在工作区里时也认
    auto fnShortcut = [this](const QKeySequence& seq, bool bUndo) {
        auto* pSc = new QShortcut(seq, this);
        pSc->setContext(Qt::WidgetWithChildrenShortcut);
        connect(pSc, &QShortcut::activated, this, [this, bUndo] { emit undoRedoRequested(bUndo); });
    };
    fnShortcut(keys::undo(), true);
    fnShortcut(keys::redo(), false);
    fnShortcut(keys::redoAlt(), false);
    rebuild();
}

void ToolWorkspace::setImageWidget(QWidget* pImage) {
    if (!pImage || m_pImage == pImage) return;
    m_pImage = pImage;
    m_pImageHint->hide();                                 // 20261011 ZJH 有图像了：提示不要
    m_pImageHost->layout()->addWidget(pImage);            // 20261011 ZJH 换父到图像位（启动时一次）
    pImage->show();
}

void ToolWorkspace::setModel(const WsModel& model, const vision::Flow& flowEff, const vision::ToolRegistry* pRegistry) {
    m_flow = flowEff;     // 20261011 ZJH 候选按它算（流程参数可能变了，模型没变也换）
    m_pRegistry = pRegistry;
    if (model == m_model && m_nRebuilds > 0) return;   // 20261011 ZJH Q2b 评审 C2：模型没变不重建（页签与正在用的控件都留着）
    m_model = model;      // 20261011 ZJH 显示模型
    if (numberEditing()) {
        m_bRebuildPending = true;   // 20261011 ZJH Q2b 评审 C2：正在行内输入——重建会把输入框连同页签删掉、半截提交；等输入收尾再重建
        return;
    }
    rebuild();
}

void ToolWorkspace::finishNumberEditing() {
    if (!m_bRebuildPending) return;
    m_bRebuildPending = false;
    rebuild();   // 20261011 ZJH 补做推迟的重建（按最新的模型）
}

void ToolWorkspace::setLastRun(const vision::NodeBrief* pBrief) {
    m_bHaveRun = pBrief != nullptr;
    if (pBrief) m_brief = *pBrief;
    refreshInfo();
}

QWidget* ToolWorkspace::wrapHScroll(QWidget* pContent) {
    auto* pScroll = new QScrollArea(this);
    pScroll->setWidget(pContent);
    pScroll->setWidgetResizable(true);
    pScroll->setFrameShape(QFrame::NoFrame);
    pScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    pScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    pScroll->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);   // 20261011 ZJH 横向不报最小宽（内容多了滚）；高度按内容定
    pScroll->viewport()->setAutoFillBackground(false);   // 20261011 ZJH 透明：本部件画在行间的弧线不被盖住
    pContent->setAutoFillBackground(false);
    pScroll->setProperty("wsHScroll", true);
    return pScroll;
}

void ToolWorkspace::clearRow(QHBoxLayout* pRow) {
    while (QLayoutItem* pItem = pRow->takeAt(0)) {
        if (QWidget* w = pItem->widget()) {
            w->hide();
            w->deleteLater();   // 20261011 ZJH 不当场删：可能正处在它自己的信号里（菜单项触发的重摆）
        }
        delete pItem;
    }
}

void ToolWorkspace::rebuild() {
    ++m_nRebuilds;   // 20261011 ZJH Q2b 评审：用例数重建次数
    m_mapTabBodies.clear();   // 20261012 ZJH Q5-T6：旧页签马上藏起来等删，高亮只贴这一轮新造的
    clearRow(m_pPredL);
    clearRow(m_pTrigInL);
    clearRow(m_pParamL);
    clearRow(m_pResultL);
    clearRow(m_pSuccL);
    clearRow(m_pTrigOutL);
    clearRow(m_pElseOutL);   // 20261011 ZJH Q2d
    const bool bValid = m_model.bValid;
    m_pEmptyHint->setVisible(!bValid);
    for (QWidget* w : {static_cast<QWidget*>(m_pBtnAddParam), static_cast<QWidget*>(m_pBtnAddResult), m_pTrigInTab, m_pTrigOutTab,
                       static_cast<QWidget*>(m_pBtnDelete), static_cast<QWidget*>(m_pDropZone)}) {
        w->setVisible(bValid);
    }
    m_pElseOutTab->setVisible(bValid && m_model.bCondition);   // 20261011 ZJH Q2d：只有条件工具有「默认」页签
    m_pBtnAddParam->setVisible(bValid && !m_model.bGroup);      // 20261011 ZJH Q2d-T11：群组不能加参数（MERLIC 同）
    m_pBtnAddResult->setVisible(bValid && !m_model.bGroup);
    // 20261011 ZJH Q2d 评审 B-M3：群组上的 × 删的是全部成员——提示说清（原来写「删除这个工具」）
    m_pBtnDelete->setToolTip(m_model.bGroup ? tr("删除群组「%1」和里面的 %2 个工具（Ctrl+Z 一步撤回）").arg(m_model.strNode).arg(m_model.lstMembers.size())
                                            : tr("删除这个工具"));
    auto* pName = static_cast<WsVertLabel*>(m_pNameTab);   // 20261011 ZJH 名称签（内部类没有 Q_OBJECT，不能 findChild）
    if (pName) {
        // 20261011 ZJH Q2d-T11：群组写「群组 · 名字」
        const QString strDisplay = !bValid ? QString() : (m_model.bGroup ? tr("群组") : trTool(ToolCatalog::info(m_model.strType).strDisplay));
        pName->setText(bValid ? (strDisplay == m_model.strNode ? strDisplay : strDisplay + QStringLiteral(" · ") + m_model.strNode) : QString());   // i18n: skip（拼名字）
        pName->setVisible(bValid);
    }
    if (bValid) {
        for (const WsParamTab& t : m_model.vecParams) m_pParamL->addWidget(makeParamTab(t), 0, Qt::AlignTop);
        for (const WsResultTab& r : m_model.vecResults) m_pResultL->addWidget(makeResultTab(r), 0, Qt::AlignBottom);
        for (const WsCard& c : m_model.vecPred) m_pPredL->addWidget(makeCard(c, true));
        for (const WsCard& c : m_model.vecTrigIn) m_pTrigInL->addWidget(makeCard(c, true));
        for (const WsCard& c : m_model.vecSucc) m_pSuccL->addWidget(makeCard(c, false));
        for (const WsCard& c : m_model.vecTrigOut) m_pTrigOutL->addWidget(makeCard(c, false));
        for (const WsCard& c : m_model.vecElseOut) m_pElseOutL->addWidget(makeCard(c, false));   // 20261011 ZJH Q2d：默认支的后续
        m_pBtnAddParam->setEnabled(!m_model.lstMoreParams.isEmpty());
        m_pBtnAddResult->setEnabled(!m_model.lstMoreResults.isEmpty());
        // 20261011 ZJH 输出触发页签：条件节点写「条件 ✓」（Q2d：与「默认 ⚡」并排，MERLIC 的两个分支触发器）
        if (auto* pLabel = m_pTrigOutTab->findChild<QLabel*>()) pLabel->setText(m_model.bCondition ? tr("条件 ✓") : tr("默认 触发器 ⚡"));
    }
    // 20261011 ZJH Q2d-T11：新页签与卡片当场露出来再量高度——加进已显示的父部件时 Qt 是排队显示的（_q_showIfNotHidden），
    // 量的那一刻它们还藏着、布局不算它们，各排高度量成一条滚动条那么矮（工作区露着时点工具，页签被裁掉；群组截图照出来的）
    for (QHBoxLayout* pRow : {m_pPredL, m_pTrigInL, m_pParamL, m_pResultL, m_pSuccL, m_pTrigOutL, m_pElseOutL}) {
        for (int i = 0; i < pRow->count(); ++i) {
            if (QWidget* w = pRow->itemAt(i)->widget()) w->show();
        }
    }
    refreshInfo();
    // 20261011 ZJH Q2b 评审 C3：横向滚动区的高度按内容（加一条横向滚动条的高）——它们横向不报最小宽，纵向要撑出内容
    for (QScrollArea* pScroll : findChildren<QScrollArea*>()) {
        if (!pScroll->property("wsHScroll").toBool() || !pScroll->widget()) continue;
        pScroll->setFixedHeight(pScroll->widget()->sizeHint().height() + pScroll->horizontalScrollBar()->sizeHint().height());
    }
    update();   // 20261011 ZJH 弧线重画（下一轮布局之后位置才对：再排一次）
    QMetaObject::invokeMethod(this, qOverload<>(&QWidget::update), Qt::QueuedConnection);
}

QWidget* ToolWorkspace::makeParamTab(const WsParamTab& t) {
    auto* pBox = new QWidget(m_pPanel);
    pBox->setObjectName(QStringLiteral("param:") + t.tabId());   // i18n: skip（对象名）；Q2d-T11：群组用「成员.键」
    auto* pV = new QVBoxLayout(pBox);
    pV->setContentsMargins(0, 0, 0, 0);
    pV->setSpacing(1);
    auto* pBody = new QFrame(pBox);
    pBody->setObjectName(QStringLiteral("wsTabBody"));
    pBody->setProperty("unset", t.bUnset);   // 20261011 ZJH 必填没连上：标黄
    pBody->setProperty("tuned", tunedNow(t));   // 20261012 ZJH Q5-T6：取样 / 一键调优刚写过（期内重建照亮）
    m_mapTabBodies.insert(t.tabId(), pBody);    // 20261012 ZJH Q5-T6：高亮到期 / 新来时按它找本体
    auto* pH = new QHBoxLayout(pBody);
    pH->setContentsMargins(6, 2, 6, 2);
    pH->setSpacing(3);
    const QString strKey = t.tabId();   // 20261011 ZJH 页签标识（回调都按它认页签）
    if (!t.strExposed.isEmpty()) {   // 20261015 ZJH Q13c-T3：开放了的页签前面一个主色小菱形（同 MERLIC 开放过的参数图标变绿），悬停说开放名
        auto* pMark = new QLabel(QStringLiteral("◆"), pBody);   // i18n: skip（图标字）
        pMark->setObjectName(QStringLiteral("wsExposeMark"));  // 20261015 ZJH 对象名：界面用例按它找标记
        pMark->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::instance().tokens().colorPrimary.name()));   // i18n: skip（样式）
        pMark->setToolTip(tr("配方参数「%1」（在「配方参数和结果」页改名、改位号）").arg(t.strExposed));  // 20261015 ZJH 悬停说开放名，并指明去哪改
        pH->addWidget(pMark);  // 20261015 ZJH 标记放在页签本体最左
    }
    if (t.eKind == WsTabKind::Image) {
        pH->addWidget(new QLabel(QStringLiteral("🖼"), pBody));   // i18n: skip（图标字）
        pBody->setToolTip(t.strValue.isEmpty() ? tr("输入图：没连") : tr("输入图：%1").arg(t.strValue));
    } else if (t.eKind == WsTabKind::Ref) {
        const QString strShown = t.strValue.isEmpty() ? tr("（没连）") : t.strValue;
        auto* pText = new QLabel(QStringLiteral("↳ ") + fontMetrics().elidedText(strShown, Qt::ElideMiddle, 150), pBody);   // i18n: skip（图标字 + 值）
        pText->setToolTip(strShown);
        pH->addWidget(pText);
    } else {
        // 20261011 ZJH 数值：「↳ ‹ 值 ›」——点 ‹ › 按步长加减，双击值直接输入
        pH->addWidget(new QLabel(QStringLiteral("↳"), pBody));   // i18n: skip（图标字）
        auto* pDec = new QToolButton(pBody);
        pDec->setText(QStringLiteral("‹"));   // i18n: skip（图标字）
        pDec->setAutoRaise(true);
        auto* pVal = new WsValueLabel(t.strValue, pBody);
        pVal->setMinimumWidth(36);
        pVal->setAlignment(Qt::AlignCenter);
        pVal->setToolTip(tr("双击输入"));
        pVal->fnEdit = [this, strKey, pVal] { beginNumberEdit(strKey, pVal->text()); };   // 20261011 ZJH 双击值就地输入（不弹窗）
        auto* pInc = new QToolButton(pBody);
        pInc->setText(QStringLiteral("›"));   // i18n: skip（图标字）
        pInc->setAutoRaise(true);
        pH->addWidget(pDec);
        pH->addWidget(pVal);
        pH->addWidget(pInc);
        connect(pDec, &QToolButton::clicked, this, [this, strKey] { stepNumber(strKey, -1); });
        connect(pInc, &QToolButton::clicked, this, [this, strKey] { stepNumber(strKey, 1); });
        pBody->setToolTip(tr("点 ‹ › 加减；双击值输入"));
    }
    pV->addWidget(pBody);
    // 20261011 ZJH 名字写在页签下面；Q2d-T11：群组写「工具名.参数名」（MERLIC），长了省略、悬停看全名
    const QString strName = t.strOwner.isEmpty() ? trTool(t.strLabel) : t.strOwner + QLatin1Char('.') + trTool(t.strLabel);
    auto* pLabel = new QLabel(fontMetrics().elidedText(strName, Qt::ElideMiddle, 160), pBox);
    pLabel->setToolTip(strName);
    pLabel->setAlignment(Qt::AlignHCenter);
    QFont f = pLabel->font();
    f.setPointSizeF(std::max(7.0, f.pointSizeF() * 0.9));
    pLabel->setFont(f);
    pV->addWidget(pLabel);
    if (t.eKind != WsTabKind::Number) {
        pBox->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(pBox, &QWidget::customContextMenuRequested, this, [this, pBox, strKey](const QPoint& pt) { showSourceMenu(strKey, pBox->mapToGlobal(pt)); });
        pBody->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(pBody, &QWidget::customContextMenuRequested, this, [this, pBody, strKey](const QPoint& pt) { showSourceMenu(strKey, pBody->mapToGlobal(pt)); });
    } else {   // 20261015 ZJH Q13c-T3：数值页签原来没有右键菜单；现在给开放 / 取消开放
        pBox->setContextMenuPolicy(Qt::CustomContextMenu);  // 20261015 ZJH 整个页签框（含名字）右键走自定义菜单
        connect(pBox, &QWidget::customContextMenuRequested, this, [this, pBox, strKey](const QPoint& pt) { showNumberMenu(strKey, pBox->mapToGlobal(pt)); });  // 20261015 ZJH 右键框：弹数值页签菜单（坐标转全局）
        pBody->setContextMenuPolicy(Qt::CustomContextMenu);  // 20261015 ZJH 本体是子控件，自己也要设，否则右键不冒泡到框
        connect(pBody, &QWidget::customContextMenuRequested, this, [this, pBody, strKey](const QPoint& pt) { showNumberMenu(strKey, pBody->mapToGlobal(pt)); });  // 20261015 ZJH 右键本体：同一个菜单
    }
    if (!t.strExposed.isEmpty()) pLabel->setToolTip(tr("%1\n配方参数「%2」").arg(strName, t.strExposed));   // 20261015 ZJH Q13c-T3：名字的悬停带上开放名
    return pBox;
}

QWidget* ToolWorkspace::makeResultTab(const WsResultTab& r) {
    auto* pBox = new QWidget(m_pPanel);
    pBox->setObjectName(QStringLiteral("result:") + r.tabId());   // i18n: skip（对象名）；Q2d-T11：群组用「成员.字段」
    auto* pV = new QVBoxLayout(pBox);
    pV->setContentsMargins(0, 0, 0, 0);
    pV->setSpacing(1);
    // 20261011 ZJH 名字写在页签上面；Q2d-T11：群组写「工具名.结果名」
    const QString strName = r.strOwner.isEmpty() ? trToolField(r.strLabel) : r.strOwner + QLatin1Char('.') + trToolField(r.strLabel);
    auto* pLabel = new QLabel(fontMetrics().elidedText(strName, Qt::ElideMiddle, 160), pBox);
    pLabel->setToolTip(strName);
    pLabel->setAlignment(Qt::AlignHCenter);
    QFont f = pLabel->font();
    f.setPointSizeF(std::max(7.0, f.pointSizeF() * 0.9));
    pLabel->setFont(f);
    pV->addWidget(pLabel);
    auto* pBody = new WsDragFrame(m_model.strNode, r.tabId(), pBox);   // 20261011 ZJH 负载带页签标识（放下时按它弹候选）
    pBody->setObjectName(QStringLiteral("wsTabBody"));
    auto* pH = new QHBoxLayout(pBody);
    pH->setContentsMargins(6, 2, 6, 2);
    if (!r.strExposed.isEmpty()) {   // 20261015 ZJH Q13c-T3：开放了的结果页签前面一个主色小菱形（同参数页签）
        auto* pMark = new QLabel(QStringLiteral("◆"), pBody);   // i18n: skip（图标字）
        pMark->setObjectName(QStringLiteral("wsExposeMark"));  // 20261015 ZJH 对象名：界面用例按它找标记
        pMark->setStyleSheet(QStringLiteral("color:%1;").arg(Theme::instance().tokens().colorPrimary.name()));   // i18n: skip（样式）
        pMark->setToolTip(tr("配方结果「%1」（在「配方参数和结果」页改名、改位号）").arg(r.strExposed));  // 20261015 ZJH 悬停说开放名，并指明去哪改
        pH->addWidget(pMark);  // 20261015 ZJH 标记放在结果值前面
        pLabel->setToolTip(tr("%1\n配方结果「%2」").arg(strName, r.strExposed));   // 20261015 ZJH 名字的悬停带上开放名
    }
    const QString strShown = r.bImage ? QStringLiteral("🖼") : QStringLiteral("↓ ") + (r.strValue.isEmpty() ? QStringLiteral("—") : r.strValue);   // i18n: skip（图标字 + 值）
    pH->addWidget(new QLabel(strShown, pBody));
    pBody->setToolTip(tr("按住拖到底下的放置区，或右键「连接至…」接到后面工具的参数上"));
    pV->addWidget(pBody);
    const QString strField = r.tabId();   // 20261011 ZJH 页签标识
    pBody->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(pBody, &QWidget::customContextMenuRequested, this, [this, pBody, strField](const QPoint& pt) { showTargetMenu(strField, pBody->mapToGlobal(pt)); });
    return pBox;
}

QWidget* ToolWorkspace::makeCard(const WsCard& c, bool bPred) {
    auto* pCard = new WsCardFrame(this);
    pCard->setObjectName((bPred ? QStringLiteral("pred:") : QStringLiteral("succ:")) + c.strNode + QLatin1Char(':') + c.strTabKey);   // i18n: skip（对象名）
    pCard->setProperty("wsTrigger", c.eKind != ToolEdgeKind::Data);
    auto* pV = new QVBoxLayout(pCard);
    pV->setContentsMargins(0, 0, 0, 0);
    pV->setSpacing(0);
    const QString strTool = trTool(ToolCatalog::info(c.strType).strDisplay);   // 20261011 ZJH 类型显示名
    const QString strToolLine = strTool == c.strNode ? c.strNode : c.strNode + QStringLiteral(" · ") + strTool;   // i18n: skip（拼名字）
    auto* pTop = new QFrame(pCard);
    auto* pBottom = new QFrame(pCard);
    // 20261011 ZJH 前序：上半蓝底写工具、下半白底写结果名；后续：上下颠倒
    QFrame* pToolPart = bPred ? pTop : pBottom;
    QFrame* pTextPart = bPred ? pBottom : pTop;
    pToolPart->setObjectName(QStringLiteral("wsCardTop"));
    pTextPart->setObjectName(QStringLiteral("wsCardBottom"));
    auto* pToolL = new QHBoxLayout(pToolPart);
    pToolL->setContentsMargins(8, 3, 8, 3);
    auto* pToolLabel = new QLabel(fontMetrics().elidedText(strToolLine, Qt::ElideRight, 150), pToolPart);
    pToolLabel->setStyleSheet(QStringLiteral("color:%1;font-weight:bold;").arg(Theme::instance().tokens().colorOnAccent.name()));   // i18n: skip（样式）
    pToolL->addWidget(pToolLabel);
    auto* pTextL = new QHBoxLayout(pTextPart);
    pTextL->setContentsMargins(8, 3, 8, 3);
    pTextL->addWidget(new QLabel(fontMetrics().elidedText(trToolField(c.strLabel), Qt::ElideRight, 150), pTextPart));
    pV->addWidget(pTop);
    pV->addWidget(pBottom);
    pCard->setToolTip(tr("双击切到「%1」").arg(c.strNode));
    const QString strNode = c.strNode;
    pCard->fnActivated = [this, strNode] { activateCard(strNode); };
    return pCard;
}

QWidget* ToolWorkspace::tabWidgetFor(const QString& strKey, bool bParam) const {
    // 20261011 ZJH Q2d-T11：重建时旧页签只是藏起来等 deleteLater（clearRow），删掉之前同名的新旧两个都在——取没藏起来的那个。
    // 原来 findChild 先碰上的常是旧的：弧线落到面板左角、行内输入框开在藏着的页签上（群组页签重建前后同名，截图照出来的）
    const QString strName = (bParam ? QStringLiteral("param:") : QStringLiteral("result:")) + strKey;   // i18n: skip（对象名）
    for (QWidget* w : m_pPanel->findChildren<QWidget*>(strName)) {
        if (!w->isHidden()) return w;   // 20261011 ZJH 没被 clearRow 藏起来的（工作区整个没显示时也算：看的是自己的藏起标志）
    }
    return nullptr;
}

void ToolWorkspace::paintEvent(QPaintEvent* pEvent) {
    QWidget::paintEvent(pEvent);
    if (!m_model.bValid) return;
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const ThemeTokens& t = Theme::instance().tokens();
    const QRect rcPanel = m_pPanel->geometry();   // 20261011 ZJH 面板（本部件坐标）
    auto colorOf = [&t](const WsCard& c) {   // 20261011 ZJH 条件的两支橙（Q2d：默认支同）、触发灰、数据蓝
        if (c.eKind == ToolEdgeKind::Gate || c.eKind == ToolEdgeKind::GateElse) return t.colorWarnText;
        return c.eKind == ToolEdgeKind::Trigger ? t.colorTextDim : t.colorPrimary;
    };
    // 20261011 ZJH 页签的横坐标（本部件坐标）；页签不在（基准 / 触发）落到名称签
    auto tabX = [&](const QString& strKey, bool bParam) -> double {
        QWidget* w = strKey.isEmpty() ? nullptr : tabWidgetFor(strKey, bParam);
        if (!w || !w->isVisible()) return rcPanel.left() + 14.0;
        return w->mapTo(this, QPoint(w->width() / 2, 0)).x();
    };
    for (QWidget* w : findChildren<QWidget*>()) {
        const QString strName = w->objectName();
        const bool bPred = strName.startsWith(QStringLiteral("pred:"));   // i18n: skip（对象名）
        const bool bSucc = strName.startsWith(QStringLiteral("succ:"));   // i18n: skip（对象名）
        if ((!bPred && !bSucc) || !w->isVisible()) continue;
        const QString strRest = strName.mid(5);                 // 20261011 ZJH 「节点:页签键」
        const qsizetype nColon = strRest.lastIndexOf(QLatin1Char(':'));
        const QString strNode = strRest.left(nColon);
        const QString strTab = strRest.mid(nColon + 1);
        // 20261011 ZJH 找对应的卡片数据（线型与颜色）
        const QVector<WsCard>* pVecs[2] = {bPred ? &m_model.vecPred : &m_model.vecSucc, bPred ? &m_model.vecTrigIn : &m_model.vecTrigOut};
        const WsCard* pCard = nullptr;
        for (const QVector<WsCard>* pv : pVecs) {
            for (const WsCard& c : *pv) {
                if (c.strNode == strNode && c.strTabKey == strTab) pCard = &c;
            }
        }
        bool bElseCard = false;   // 20261011 ZJH Q2d：默认支的后续卡片（连到「默认」页签）
        if (!bPred && !pCard) {
            for (const WsCard& c : m_model.vecElseOut) {
                if (c.strNode == strNode && c.strTabKey == strTab) { pCard = &c; bElseCard = true; }
            }
        }
        if (!pCard) continue;
        const bool bTrig = pCard->eKind != ToolEdgeKind::Data;
        const QRect rcCard(w->mapTo(this, QPoint(0, 0)), w->size());
        if (bPred) {
            const double dX = bTrig ? m_pTrigInTab->mapTo(this, QPoint(m_pTrigInTab->width() / 2, 0)).x() : tabX(strTab, true);
            drawArc(p, QPointF(rcCard.center().x(), rcCard.bottom() + 1.0), QPointF(dX, rcPanel.top() - 1.0), colorOf(*pCard), bTrig);
        } else {
            QWidget* pOutTab = bElseCard ? m_pElseOutTab : m_pTrigOutTab;   // 20261011 ZJH Q2d：默认支连到「默认」页签
            const double dX = bTrig ? pOutTab->mapTo(this, QPoint(pOutTab->width() / 2, 0)).x() : tabX(strTab, false);
            drawArc(p, QPointF(dX, rcPanel.bottom() + 1.0), QPointF(rcCard.center().x(), rcCard.top() - 1.0), colorOf(*pCard), bTrig);
        }
    }
}

void ToolWorkspace::showSourceMenu(const QString& strKey, const QPoint& ptGlobal) {
    if (!m_model.bValid || !m_pRegistry) return;
    QMenu menu(this);
    QMenu* pFrom = menu.addMenu(tr("连接自…"));
    QMap<QString, QMenu*> mapSub;   // 20261011 ZJH 源工具 → 子菜单
    QStringList lstOrder;           // 20261011 ZJH 源工具的出现顺序（候选已按拓扑序）
    for (const FieldCand& c : sourcesOf(m_model, m_flow, *m_pRegistry, strKey)) {   // 20261011 ZJH Q2d-T11：群组只给组外
        const QString strSrc = c.strNode, strField = c.strField;
        if (strField.isEmpty()) {
            pFrom->addAction(strSrc, this, [this, strKey, strSrc] { chooseSource(strKey, strSrc, QString()); });   // 20261011 ZJH 整节点引用：直接选工具
            continue;
        }
        if (!mapSub.contains(strSrc)) {
            mapSub.insert(strSrc, new QMenu(strSrc, pFrom));
            lstOrder << strSrc;
        }
        mapSub.value(strSrc)->addAction(trToolField(c.strDisplay.isEmpty() ? c.strField : c.strDisplay), this,
                                        [this, strKey, strSrc, strField] { chooseSource(strKey, strSrc, strField); });
    }
    for (const QString& s : lstOrder) pFrom->addMenu(mapSub.value(s));
    pFrom->setEnabled(!pFrom->isEmpty());
    // 20261011 ZJH 断开：这个参数此刻读的每个源一项（输入图不给断开）
    for (const WsParamTab& t : m_model.vecParams) {
        if (t.tabId() != strKey || t.eKind != WsTabKind::Ref || t.strValue.isEmpty()) continue;
        menu.addSeparator();
        for (const vision::NodeRefTarget& tg : vision::refsIn(t.format, t.strValue)) {
            const QString strSrc = tg.strNode;
            menu.addAction(tr("断开「%1」").arg(strSrc), this, [this, strKey, strSrc] { chooseDisconnect(strKey, strSrc); });
        }
    }
    menu.exec(ptGlobal);
}

void ToolWorkspace::showTargetMenu(const QString& strField, const QPoint& ptGlobal) {
    if (!m_model.bValid || !m_pRegistry) return;
    QMenu menu(this);
    QMenu* pTo = menu.addMenu(tr("连接至…"));
    QMap<QString, QMenu*> mapSub;   // 20261011 ZJH 目标工具 → 子菜单
    QStringList lstOrder;
    for (const ResultTarget& t : targetsOf(m_model, m_flow, *m_pRegistry, strField)) {   // 20261011 ZJH Q2d-T11：群组只给组外
        const QString strNode = t.strNode, strKey = t.strKey;
        if (!mapSub.contains(strNode)) {
            mapSub.insert(strNode, new QMenu(strNode, pTo));
            lstOrder << strNode;
        }
        mapSub.value(strNode)->addAction(trTool(t.strKeyLabel), this, [this, strField, strNode, strKey] { chooseTarget(strField, strNode, strKey); });
    }
    for (const QString& s : lstOrder) pTo->addMenu(mapSub.value(s));
    pTo->setEnabled(!pTo->isEmpty());
    // 20261011 ZJH 断开：后面读这个结果的每个参数一项
    bool bSep = false;
    for (const WsCard& c : m_model.vecSucc) {
        if (c.strTabKey != strField || c.strOtherKey.isEmpty()) continue;
        if (!bSep) { menu.addSeparator(); bSep = true; }
        const QString strNode = c.strNode, strKey = c.strOtherKey, strSelf = ownerOrSelf(m_model, c.strOwner);   // 20261011 ZJH Q2d-T11：群组 = 成员
        menu.addAction(tr("断开「%1」的「%2」").arg(strNode, trTool(c.strLabel)), this, [this, strNode, strKey, strSelf] { emit disconnectRequested(strNode, strKey, strSelf); });
    }
    addExposeActions(menu, strField, false);   // 20261015 ZJH Q13c-T3：「设为配方结果」/「取消开放」
    menu.exec(ptGlobal);  // 20261015 ZJH 在鼠标处模态弹出，选完或点空白才返回
}

// 20261015 ZJH Q13c-T3：数值页签的右键菜单——只有开放 / 取消开放（改值点 ‹ › 或双击）
void ToolWorkspace::showNumberMenu(const QString& strKey, const QPoint& ptGlobal) {
    if (!m_model.bValid || !m_pRegistry) return;   // 20261015 ZJH 没选工具 / 没注册表：不弹
    QMenu menu(this);  // 20261015 ZJH 栈上菜单：exec 返回即销毁
    addExposeActions(menu, strKey, true);  // 20261015 ZJH 按参数页签加「设为配方参数」/「取消开放」
    menu.exec(ptGlobal);  // 20261015 ZJH 在鼠标处模态弹出
}

// 20261015 ZJH Q13c-T3：往菜单里加开放项——已开放：「取消开放「名字」」；没开放：「设为配方参数 / 结果」（不能开放时灰着、原因写在菜单项上）
void ToolWorkspace::addExposeActions(QMenu& menu, const QString& strTabId, bool bParam) {
    QString strNode, strRef;   // 20261015 ZJH 页签对应的工具（群组 = 成员）与键
    if (!tabTarget(strTabId, bParam, &strNode, &strRef)) return;   // 20261015 ZJH 页签不在：不加
    if (!menu.isEmpty()) menu.addSeparator();   // 20261015 ZJH 与连接类的菜单项隔开
    const QString strExposed = tabExposedName(strTabId, bParam);   // 20261015 ZJH 此刻的开放名
    if (!strExposed.isEmpty()) {   // 20261015 ZJH 已开放：给取消
        menu.addAction(tr("取消开放「%1」").arg(strExposed), this, [this, strNode, strRef, bParam] { emit unexposeRequested(strNode, strRef, bParam); });  // 20261015 ZJH 点了发取消开放请求，由控制器入撤销栈
        return;  // 20261015 ZJH 已开放就只给取消这一项
    }
    const QString strWhy = exposeRefusal(strTabId, bParam);   // 20261015 ZJH 不能开放的原因
    QAction* pAct = menu.addAction(bParam ? tr("设为配方参数") : tr("设为配方结果"), this, [this, strNode, strRef, bParam] { emit exposeRequested(strNode, strRef, bParam); });  // 20261015 ZJH 按页签种类给开放项，点了发开放请求
    if (!strWhy.isEmpty()) {   // 20261015 ZJH 不能开放：灰着，原因写在悬停与状态提示里
        pAct->setEnabled(false);  // 20261015 ZJH 灰掉：看得见但点不了，让人知道有这功能
        pAct->setText(tr("%1（%2）").arg(pAct->text(), strWhy));  // 20261015 ZJH 原因直接拼在菜单项文字后面，不用再悬停找
    }
}

// 20261015 ZJH Q13c-T3：页签标识 → 它对应的工具名与键（参数键 / 结果字段名）；群组页签给成员名
// 返回: true = 找到页签并填好两个出参; false = 页签不在（出参不动）
bool ToolWorkspace::tabTarget(const QString& strTabId, bool bParam, QString* pNode, QString* pRef) const {
    if (!m_model.bValid) return false;   // 20261015 ZJH 没选工具
    if (bParam) {   // 20261015 ZJH 参数页签：按标识找
        for (const WsParamTab& t : m_model.vecParams) {  // 20261015 ZJH 逐个参数页签比标识
            if (t.tabId() != strTabId) continue;  // 20261015 ZJH 不是这一个：看下一个
            *pNode = t.strOwner.isEmpty() ? m_model.strNode : t.strOwner;   // 20261015 ZJH 群组里是成员
            *pRef = t.strKey;  // 20261015 ZJH 引用 = 参数键
            return true;  // 20261015 ZJH 找到了
        }
        return false;   // 20261015 ZJH 页签不在
    }
    for (const WsResultTab& r : m_model.vecResults) {   // 20261015 ZJH 结果页签
        if (r.tabId() != strTabId) continue;  // 20261015 ZJH 不是这一个：看下一个
        *pNode = r.strOwner.isEmpty() ? m_model.strNode : r.strOwner;  // 20261015 ZJH 群组里是成员，普通工具是自己
        *pRef = r.strField;  // 20261015 ZJH 引用 = 结果字段名
        return true;  // 20261015 ZJH 找到了
    }
    return false;   // 20261015 ZJH 页签不在
}

// 20261015 ZJH Q13c-T3：页签此刻的开放名（空 = 没开放或页签不在）
QString ToolWorkspace::tabExposedName(const QString& strTabId, bool bParam) const {
    if (bParam) {  // 20261015 ZJH 参数页签：在参数页签里找
        for (const WsParamTab& t : m_model.vecParams) {  // 20261015 ZJH 逐个比标识
            if (t.tabId() == strTabId) return t.strExposed;   // 20261015 ZJH 参数页签的开放名
        }
        return QString();   // 20261015 ZJH 页签不在
    }
    for (const WsResultTab& r : m_model.vecResults) {  // 20261015 ZJH 结果页签：在结果页签里找
        if (r.tabId() == strTabId) return r.strExposed;   // 20261015 ZJH 结果页签的开放名
    }
    return QString();   // 20261015 ZJH 页签不在
}

// 20261015 ZJH Q13c-T3：这个页签为什么不能开放（空 = 能开放，或已开放给的是取消）；菜单灰项与 exposeTab 共用这一个判定
QString ToolWorkspace::exposeRefusal(const QString& strTabId, bool bParam) const {
    QString strNode, strRef;   // 20261015 ZJH 页签对应的工具与键
    if (!m_pRegistry || !tabTarget(strTabId, bParam, &strNode, &strRef)) return tr("这个页签不在了");  // 20261015 ZJH 没注册表或页签已被重建掉
    const vision::FlowNode* pNode = m_flow.node(strNode);   // 20261015 ZJH 工具（有效流程）
    if (!pNode) return tr("工具「%1」不在流程里").arg(strNode);  // 20261015 ZJH 工具刚被删：说清是哪个
    if (bParam && pNode->paramLocked(strRef)) return tr("这个参数锁定，不能开放");   // 20261015 ZJH 装配主干锁着的（R6）
    QString strWhyNot;   // 20261015 ZJH 不能开放的原因（R4 对应表）
    // 20261015 ZJH 按工具类型与键查能开放成哪些 PLC 类型；一种都没有时 strWhyNot 带原因
    const QVector<vision::ExposeType> vecTypes = vision::exposeTypesFor(bParam ? vision::ExposeKind::Param : vision::ExposeKind::Result,
                                                                        pNode->strType, strRef, *m_pRegistry, &strWhyNot);  // 20261015 ZJH 续行：工具类型、键、登记表、原因出参
    return vecTypes.isEmpty() ? strWhyNot : QString();   // 20261015 ZJH 能开放成至少一种类型 = 没有原因
}

// 20261015 ZJH Q13c-T3：按页签开放（与右键菜单项同一条判定与信号；界面用例不弹菜单直接调它）
// 返回: true = 已发开放请求; false = 菜单里本来就没有可点的这一项
bool ToolWorkspace::exposeTab(const QString& strTabId, bool bParam) {
    QString strNode, strRef;   // 20261015 ZJH 页签对应的工具与键
    if (!tabTarget(strTabId, bParam, &strNode, &strRef)) return false;           // 20261015 ZJH 页签不在
    if (!tabExposedName(strTabId, bParam).isEmpty()) return false;               // 20261015 ZJH 已开放：菜单里没有这一项
    if (!exposeRefusal(strTabId, bParam).isEmpty()) return false;                // 20261015 ZJH 灰着：点不了
    emit exposeRequested(strNode, strRef, bParam);                               // 20261015 ZJH 与菜单项同一条路
    return true;  // 20261015 ZJH 请求已发出（成没成由控制器决定）
}

// 20261015 ZJH Q13c-T3：按页签取消开放（同 exposeTab，走取消那一项）
// 返回: true = 已发取消请求; false = 页签不在或本来没开放
bool ToolWorkspace::unexposeTab(const QString& strTabId, bool bParam) {
    QString strNode, strRef;   // 20261015 ZJH 页签对应的工具与键
    if (!tabTarget(strTabId, bParam, &strNode, &strRef)) return false;   // 20261015 ZJH 页签不在
    if (tabExposedName(strTabId, bParam).isEmpty()) return false;        // 20261015 ZJH 没开放：菜单里没有这一项
    emit unexposeRequested(strNode, strRef, bParam);                     // 20261015 ZJH 与菜单项同一条路
    return true;  // 20261015 ZJH 请求已发出
}

void ToolWorkspace::showTriggerInMenu(const QPoint& ptGlobal) {
    if (!m_model.bValid) return;
    QMenu menu(this);
    if (m_model.bGroup) {   // 20261011 ZJH Q2d-T11：群组不能加触发（MERLIC 同）
        menu.addAction(tr("群组不能加触发：要改先取消组合（Ctrl+U）"))->setEnabled(false);
        menu.exec(ptGlobal);
        return;
    }
    QMenu* pAdd = menu.addMenu(tr("加触发：等它跑完"));
    for (const QString& strSrc : triggerSources(m_flow, m_model.strNode)) pAdd->addAction(strSrc, this, [this, strSrc] { addTriggerFrom(strSrc); });
    pAdd->setEnabled(!pAdd->isEmpty());
    if (!m_model.vecTrigIn.isEmpty()) menu.addSeparator();
    for (const WsCard& c : m_model.vecTrigIn) {
        const QString strSrc = c.strNode;
        if (c.eKind == ToolEdgeKind::Gate || c.eKind == ToolEdgeKind::GateElse) {
            // 20261011 ZJH Q2b 评审 I4：条件门不是触发——拆它等于这个工具每件都跑；在条件工具上改（Q2d：默认支同）
            menu.addAction(tr("条件门「%1」：在条件工具上改").arg(strSrc))->setEnabled(false);
            continue;
        }
        menu.addAction(tr("断开触发「%1」").arg(strSrc), this, [this, strSrc] { removeTriggerFrom(strSrc); });
    }
    menu.exec(ptGlobal);
}

void ToolWorkspace::showTriggerOutMenu(const QPoint& ptGlobal) {
    if (!m_model.bValid) return;
    if (m_model.bGroup) {   // 20261011 ZJH Q2d-T11：群组不能加触发
        QMenu menu(this);
        menu.addAction(tr("群组不能加触发：要改先取消组合（Ctrl+U）"))->setEnabled(false);
        menu.exec(ptGlobal);
        return;
    }
    if (m_model.bCondition) {   // 20261011 ZJH Q2d：条件工具的这个页签是「条件」支
        showBranchMenu(false, ptGlobal);
        return;
    }
    QMenu menu(this);
    QMenu* pAdd = menu.addMenu(tr("触发：让它等这个跑完"));
    // 20261011 ZJH 候选 = 把本工具列为触发候选的那些工具（连上不成环、还没直接连着）
    for (const vision::FlowNode& n : m_flow.nodes) {
        if (n.strName == m_model.strNode || !triggerSources(m_flow, n.strName).contains(m_model.strNode)) continue;
        const QString strTarget = n.strName, strSelf = m_model.strNode;
        pAdd->addAction(strTarget, this, [this, strSelf, strTarget] { emit triggerAddRequested(strSelf, strTarget); });
    }
    pAdd->setEnabled(!pAdd->isEmpty());
    if (!m_model.vecTrigOut.isEmpty()) menu.addSeparator();
    for (const WsCard& c : m_model.vecTrigOut) {
        const QString strTarget = c.strNode, strSelf = m_model.strNode;
        menu.addAction(tr("断开触发「%1」").arg(strTarget), this, [this, strSelf, strTarget] { emit triggerRemoveRequested(strSelf, strTarget); });
    }
    menu.exec(ptGlobal);
}

void ToolWorkspace::showBranchMenu(bool bElse, const QPoint& ptGlobal) {
    if (!m_model.bValid || !m_model.bCondition) return;
    QMenu menu(this);
    const QString strSelf = m_model.strNode;   // 20261011 ZJH 条件工具
    QMenu* pAdd = menu.addMenu(bElse ? tr("不成立或出错时跑…") : tr("条件成立时跑…"));
    for (const QString& strTarget : gateTargets(m_flow, strSelf, bElse)) {
        pAdd->addAction(strTarget, this, [this, strSelf, strTarget, bElse] { emit branchAddRequested(strSelf, strTarget, bElse); });
    }
    pAdd->setEnabled(!pAdd->isEmpty());
    const QVector<WsCard>& vec = bElse ? m_model.vecElseOut : m_model.vecTrigOut;   // 20261011 ZJH 这一支现有的后续
    if (!vec.isEmpty()) menu.addSeparator();
    for (const WsCard& c : vec) {
        const QString strTarget = c.strNode;
        menu.addAction(tr("断开「%1」").arg(strTarget), this, [this, strSelf, strTarget] { emit branchRemoveRequested(strSelf, strTarget); });
    }
    menu.exec(ptGlobal);
}

bool ToolWorkspace::elseTabVisible() const { return m_pElseOutTab && m_pElseOutTab->isVisibleTo(this); }   // 20261011 ZJH 露着（父窗口显示时就看得见）

bool ToolWorkspace::addBranchTo(const QString& strTarget, bool bElse) {
    if (!m_model.bValid || !m_model.bCondition) return false;                          // 20261011 ZJH 不是条件：没有分支页签
    if (!gateTargets(m_flow, m_model.strNode, bElse).contains(strTarget)) return false;   // 20261011 ZJH 不在菜单的候选里
    emit branchAddRequested(m_model.strNode, strTarget, bElse);
    return true;
}

bool ToolWorkspace::removeBranchTo(const QString& strTarget) {
    if (!m_model.bValid || !m_model.bCondition) return false;
    for (const QVector<WsCard>* pVec : {&m_model.vecTrigOut, &m_model.vecElseOut}) {   // 20261011 ZJH 两个分支页签的「断开」
        for (const WsCard& c : *pVec) {
            if (c.strNode != strTarget) continue;
            emit branchRemoveRequested(m_model.strNode, strTarget);
            return true;
        }
    }
    return false;
}

void ToolWorkspace::refreshInfo() {
    const ThemeTokens& t = Theme::instance().tokens();
    if (!m_model.bValid) {
        m_pInfo->clear();
        m_pStatus->clear();
        return;
    }
    if (m_model.bGroup) {
        // 20261011 ZJH Q2d-T11：群组的快速信息说怎么用；状态栏只写名字（MERLIC：群组不提供处理时间）
        QStringList lstG;
        lstG << QStringLiteral("<b>%1</b>").arg(tr("快速信息").toHtmlEscaped());   // i18n: skip（富文本标签）
        lstG << tr("群组「%1」：%2 个工具（%3）").arg(m_model.strNode).arg(m_model.lstMembers.size()).arg(m_model.lstMembers.join(tr("、"))).toHtmlEscaped();
        lstG << tr("只露连到组外的参数与结果、各成员的常用数值，名字写「工具名.参数名」").toHtmlEscaped();
        lstG << tr("能改值、能断开 / 改接组外连接、能改名（F2）；不能加触发与参数——要改没露出来的，先取消组合（Ctrl+U）").toHtmlEscaped();
        m_pInfo->setText(lstG.join(QStringLiteral("<br>")));   // i18n: skip（富文本换行）
        m_pStatus->setText(m_pStatus->fontMetrics().elidedText(m_model.strNode, Qt::ElideMiddle, 250));
        return;
    }
    const ToolInfo info = ToolCatalog::info(m_model.strType);   // 20261011 ZJH 工具说明
    QStringList lst;
    lst << QStringLiteral("<b>%1</b>").arg(tr("快速信息").toHtmlEscaped());   // i18n: skip（富文本标签）
    if (!info.strHint.isEmpty()) lst << info.strHint.toHtmlEscaped();
    if (!m_model.bEnabled) lst << QStringLiteral("<span style='color:%1'>%2</span>").arg(t.colorWarnText.name(), tr("已停用：这一轮不跑").toHtmlEscaped());   // i18n: skip（富文本）
    if (m_bHaveRun) {
        const double dMs = m_brief.nUs / 1000.0;   // 20261011 ZJH 耗时（毫秒）
        const QString strState = m_brief.status == abi::ToolStatus::Skipped ? tr("跳过")
                                 : (m_brief.status == abi::ToolStatus::Ok ? (m_brief.bOk ? tr("通过") : tr("不通过")) : tr("出错"));
        lst << tr("上次：%1 · %2 毫秒").arg(strState, QString::number(dMs, 'f', 2)).toHtmlEscaped();
        if (!m_brief.strError.isEmpty()) lst << QStringLiteral("<span style='color:%1'>%2</span>").arg(t.colorNgText.name(), m_brief.strError.toHtmlEscaped());   // i18n: skip（富文本）
        m_pStatus->setText(m_pStatus->fontMetrics().elidedText(tr("%1：%2 毫秒").arg(m_model.strNode, QString::number(dMs, 'f', 2)), Qt::ElideMiddle, 250));
    } else {
        lst << tr("还没跑过：按顶栏「试跑」").toHtmlEscaped();
        m_pStatus->setText(m_pStatus->fontMetrics().elidedText(m_model.strNode, Qt::ElideMiddle, 250));
    }
    m_pInfo->setText(lst.join(QStringLiteral("<br>")));   // i18n: skip（富文本换行）
}

void ToolWorkspace::setTunedKeys(const QString& strNode, const QStringList& lstKeys, int nMs) {
    m_strTunedNode = strNode;                                          // 20261012 ZJH 高亮属于哪个工具
    m_setTunedKeys = QSet<QString>(lstKeys.cbegin(), lstKeys.cend());  // 20261012 ZJH 新的一批顶掉上一批
    m_tunedDeadline = QDeadlineTimer(std::max(0, nMs));                // 20261012 ZJH 到期
    if (!m_pTunedTimer) {                                              // 20261012 ZJH 懒建到期定时器
        m_pTunedTimer = new QTimer(this);
        m_pTunedTimer->setSingleShot(true);
        connect(m_pTunedTimer, &QTimer::timeout, this, [this] {
            m_setTunedKeys.clear();   // 20261012 ZJH 到期：表清空、描边摘掉
            applyTunedMarks();
        });
    }
    m_pTunedTimer->start(std::max(0, nMs));
    applyTunedMarks();   // 20261012 ZJH 此刻露着的页签当场亮
}

bool ToolWorkspace::tunedNow(const WsParamTab& t) const {
    if (m_setTunedKeys.isEmpty() || m_tunedDeadline.hasExpired()) return false;   // 20261012 ZJH 没有 / 过期
    const QString strOwner = t.strOwner.isEmpty() ? m_model.strNode : t.strOwner;   // 20261012 ZJH 群组里按成员认
    return strOwner == m_strTunedNode && m_setTunedKeys.contains(t.strKey);
}

void ToolWorkspace::applyTunedMarks() {
    for (const WsParamTab& t : m_model.vecParams) {
        QFrame* pBody = m_mapTabBodies.value(t.tabId());   // 20261012 ZJH 这一轮的本体（还没重建过 / 已删 = 空）
        if (!pBody) continue;
        const bool bOn = tunedNow(t);                       // 20261012 ZJH 该不该亮
        if (pBody->property("tuned").toBool() == bOn) continue;   // 20261012 ZJH 没变不重贴
        pBody->setProperty("tuned", bOn);
        pBody->style()->unpolish(pBody);   // 20261012 ZJH 属性选择器要重新套一遍样式才生效
        pBody->style()->polish(pBody);
        pBody->update();
    }
}

QStringList ToolWorkspace::tunedTabIds() const {
    QStringList lst;   // 20261012 ZJH 此刻描着边的页签
    for (const WsParamTab& t : m_model.vecParams) {
        const QFrame* pBody = m_mapTabBodies.value(t.tabId());
        if (pBody && pBody->property("tuned").toBool()) lst << t.tabId();
    }
    return lst;
}

QStringList ToolWorkspace::paramTabKeys() const {
    QStringList lst;
    for (const WsParamTab& t : m_model.vecParams) lst << t.tabId();   // 20261011 ZJH Q2d-T11：群组 = 「成员.键」
    return lst;
}

QStringList ToolWorkspace::resultTabFields() const {
    QStringList lst;
    for (const WsResultTab& r : m_model.vecResults) lst << r.tabId();   // 20261011 ZJH Q2d-T11：群组 = 「成员.字段」
    return lst;
}

QStringList ToolWorkspace::cardNodes(int nWhich) const {
    // 20261011 ZJH Q2d：4 = 默认支的后续卡片
    const QVector<WsCard>* pVec = nWhich == 0   ? &m_model.vecPred
                                  : nWhich == 1 ? &m_model.vecSucc
                                  : nWhich == 2 ? &m_model.vecTrigIn
                                  : nWhich == 4 ? &m_model.vecElseOut
                                                : &m_model.vecTrigOut;
    QStringList lst;
    for (const WsCard& c : *pVec) lst << c.strNode;
    return lst;
}

bool ToolWorkspace::tabUnset(const QString& strKey) const {
    for (const WsParamTab& t : m_model.vecParams) {
        if (t.tabId() == strKey) return t.bUnset;
    }
    return false;
}

QString ToolWorkspace::statusText() const { return m_pStatus->text(); }

bool ToolWorkspace::chooseSource(const QString& strKey, const QString& strSrc, const QString& strField) {
    if (!m_model.bValid || !m_pRegistry) return false;
    const WsParamTab* pTab = findParamTab(m_model, strKey);   // 20261011 ZJH Q2d-T11：标识 → 成员与键
    const QString strOwner = pTab ? ownerOrSelf(m_model, pTab->strOwner) : m_model.strNode;
    const QString strRawKey = pTab ? pTab->strKey : strKey;
    for (const FieldCand& c : sourcesOf(m_model, m_flow, *m_pRegistry, strKey)) {
        if (c.strNode == strSrc && c.strField == strField) {
            emit connectRequested(strOwner, strRawKey, strSrc, strField);   // 20261011 ZJH 在候选里：交给编辑器（群组：写到成员）
            return true;
        }
    }
    return false;   // 20261011 ZJH 不在候选里（菜单里本来就没有这一项）
}

bool ToolWorkspace::chooseTarget(const QString& strField, const QString& strNode, const QString& strKey) {
    if (!m_model.bValid || !m_pRegistry) return false;
    const WsResultTab* pTab = findResultTab(m_model, strField);   // 20261011 ZJH Q2d-T11：标识 → 成员与字段
    const QString strOwner = pTab ? ownerOrSelf(m_model, pTab->strOwner) : m_model.strNode;
    const QString strRawField = pTab ? pTab->strField : strField;
    for (const ResultTarget& t : targetsOf(m_model, m_flow, *m_pRegistry, strField)) {
        if (t.strNode == strNode && t.strKey == strKey) {
            emit connectRequested(strNode, strKey, strOwner, strRawField);   // 20261011 ZJH 后面那个工具的参数接到本工具（群组：成员）的结果
            return true;
        }
    }
    return false;
}

bool ToolWorkspace::dropResult(const QString& strField, const QString& strNode, const QString& strKey) {
    // 20261011 ZJH 放置区弹出的候选与「连接至…」是同一份：放下之后选一项走同一条路
    if (!resultTabFields().contains(strField)) return false;   // 20261011 ZJH 只有露着的结果页签拖得出来
    return chooseTarget(strField, strNode, strKey);
}

bool ToolWorkspace::chooseDisconnect(const QString& strKey, const QString& strSrc) {
    for (const WsParamTab& t : m_model.vecParams) {
        if (t.tabId() != strKey || t.eKind != WsTabKind::Ref) continue;
        for (const vision::NodeRefTarget& tg : vision::refsIn(t.format, t.strValue)) {
            if (tg.strNode == strSrc) {
                emit disconnectRequested(ownerOrSelf(m_model, t.strOwner), t.strKey, strSrc);   // 20261011 ZJH Q2d-T11：群组写到成员
                return true;
            }
        }
    }
    return false;   // 20261011 ZJH 没连着它 / 输入图（不给断开）
}

bool ToolWorkspace::stepNumber(const QString& strKey, int nDir) {
    for (const WsParamTab& t : m_model.vecParams) {
        if (t.tabId() != strKey || t.eKind != WsTabKind::Number) continue;
        double dNew = t.dValue + nDir * t.dStep;                    // 20261011 ZJH 按步长
        if (t.bHasRange) dNew = std::clamp(dNew, t.dMin, t.dMax);   // 20261011 ZJH 钳到规格范围
        if (t.bInt) dNew = std::round(dNew);
        emit valueEdited(ownerOrSelf(m_model, t.strOwner), t.strKey, dNew);   // 20261011 ZJH Q2d-T11：群组写到成员
        return true;
    }
    return false;
}

bool ToolWorkspace::editNumber(const QString& strKey, double dValue) {
    for (const WsParamTab& t : m_model.vecParams) {
        if (t.tabId() != strKey || t.eKind != WsTabKind::Number) continue;
        emit valueEdited(ownerOrSelf(m_model, t.strOwner), t.strKey, t.bInt ? std::round(dValue) : dValue);   // 20261011 ZJH 范围由方案钳；Q2d-T11：群组写到成员
        return true;
    }
    return false;
}

bool ToolWorkspace::addParamTab(const QString& strKey) {
    if (!m_model.lstMoreParams.contains(strKey)) return false;
    emit extraParamAdded(m_model.strNode, strKey);
    return true;
}

bool ToolWorkspace::addResultTab(const QString& strField) {
    if (!m_model.lstMoreResults.contains(strField)) return false;
    emit extraResultAdded(m_model.strNode, strField);
    return true;
}

bool ToolWorkspace::addTriggerFrom(const QString& strSrc) {
    if (!m_model.bValid || m_model.bGroup || !triggerSources(m_flow, m_model.strNode).contains(strSrc)) return false;   // 20261011 ZJH Q2d-T11：群组不能加触发
    emit triggerAddRequested(strSrc, m_model.strNode);
    return true;
}

bool ToolWorkspace::removeTriggerFrom(const QString& strSrc) {
    if (m_model.bGroup) return false;   // 20261011 ZJH Q2d-T11：群组不动触发（要改先取消组合）
    for (const WsCard& c : m_model.vecTrigIn) {
        if (c.strNode == strSrc && c.eKind != ToolEdgeKind::Gate && c.eKind != ToolEdgeKind::GateElse) {   // 20261011 ZJH Q2b 评审 I4：门不算触发（Q2d：默认支同）
            emit triggerRemoveRequested(strSrc, m_model.strNode);
            return true;
        }
    }
    return false;
}

bool ToolWorkspace::beginNumberEdit(const QString& strKey, const QString& strText) {
    QWidget* pTab = tabWidgetFor(strKey, true);   // 20261011 ZJH 那个数值页签
    if (!pTab) return false;
    bool bNumber = false;
    for (const WsParamTab& t : m_model.vecParams) bNumber = bNumber || (t.tabId() == strKey && t.eKind == WsTabKind::Number);
    if (!bNumber) return false;
    cancelNumberEdit();                           // 20261011 ZJH 同时只开一个
    auto* pEdit = new QLineEdit(strText, pTab);   // 20261011 ZJH 盖在页签身上
    pEdit->setGeometry(pTab->rect());
    pEdit->setValidator(new QDoubleValidator(pEdit));
    pEdit->selectAll();
    pEdit->show();
    pEdit->setFocus(Qt::OtherFocusReason);
    m_pNumberEdit = pEdit;
    connect(pEdit, &QLineEdit::editingFinished, this, [this, pEdit, strKey] {
        if (pEdit->property("done").toBool()) return;   // 20261011 ZJH 回车之后失焦还会再来一次
        pEdit->setProperty("done", true);
        bool bOk = false;
        const double dValue = QLocale::c().toDouble(pEdit->text().trimmed(), &bOk);
        pEdit->hide();
        pEdit->deleteLater();
        if (bOk) editNumber(strKey, dValue);
        finishNumberEditing();   // 20261011 ZJH Q2b 评审 C2：输入收尾，补做推迟的重建
    });
    return true;
}

bool ToolWorkspace::numberEditing() const { return !m_pNumberEdit.isNull() && m_pNumberEdit->isVisible(); }

void ToolWorkspace::cancelNumberEdit() {
    if (m_pNumberEdit.isNull()) return;
    m_pNumberEdit->setProperty("done", true);   // 20261011 ZJH 关掉时不提交
    m_pNumberEdit->hide();
    m_pNumberEdit->deleteLater();
    m_pNumberEdit.clear();
    finishNumberEditing();   // 20261011 ZJH Q2b 评审 C2：输入收尾，补做推迟的重建
}

QString ToolWorkspace::deleteButtonTip() const { return m_pBtnDelete->toolTip(); }   // 20261011 ZJH Q2d 评审 B-M3：用例口

bool ToolWorkspace::activateCard(const QString& strNode) {
    for (int i = 0; i < 5; ++i) {   // 20261011 ZJH Q2d 评审 B-I5：含 4 = 默认支那一列（原来漏了，双击没反应）
        if (cardNodes(i).contains(strNode)) {
            emit nodeActivated(strNode);
            return true;
        }
    }
    return false;
}

}  // namespace quartz::ui
