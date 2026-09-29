#include "LayoutEditor.h"
#include "PanelConfigDialog.h"   // 20260915 ZJH M8-T3 第三刀

#include "Theme.h"

#include <QComboBox>   // 20260915 ZJH M8-T3
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>   // 20260914 ZJH 右下角那个改大小的小三角用 QPainterPath 填充
#include <QPushButton>
#include <QVBoxLayout>

namespace quartz::ui {

namespace {
constexpr int kHandlePx = 14;   // 20260914 ZJH 右下角改大小的小三角边长。14 是"手指够得着又不挡文字"的折中
}

// ============================================================================ LayoutCanvas

LayoutCanvas::LayoutCanvas(QWidget* pParent) : QWidget(pParent) {
    setMinimumSize(480, 320);
    setMouseTracking(true);   // 20260914 ZJH 为了在改大小的小三角上换光标，没按下也要收 move
    m_layout = ScreenLayout::defaultLayout();
}

void LayoutCanvas::setLayout(const ScreenLayout& layout) {
    m_layout = layout;
    update();
}

double LayoutCanvas::cellW() const { return static_cast<double>(width()) / kLayoutCols; }
double LayoutCanvas::cellH() const { return static_cast<double>(height()) / kLayoutRows; }

QRectF LayoutCanvas::rectOf(const PanelPlacement& p) const {
    return QRectF(p.nCol * cellW(), p.nRow * cellH(), p.nColSpan * cellW(), p.nRowSpan * cellH());
}

const PanelPlacement* LayoutCanvas::panelAt(const QPoint& pt) const {
    // 20260914 ZJH 从后往前：后画的在上层，点击也该先命中它（与 paintEvent 的绘制顺序成对）
    const auto& vec = m_layout.panels();
    for (qsizetype i = vec.size() - 1; i >= 0; --i) {   // 20260929 ZJH 从最后一个往前；下标与容器同型
        if (!vec[i].bVisible) continue;   // 隐藏的不在画布上，点不中
        if (rectOf(vec[i]).contains(pt)) return &vec[i];
    }
    return nullptr;
}

bool LayoutCanvas::onResizeHandle(const PanelPlacement& p, const QPoint& pt) const {
    const QRectF r = rectOf(p);
    return QRectF(r.right() - kHandlePx, r.bottom() - kHandlePx, kHandlePx, kHandlePx).contains(pt);
}

void LayoutCanvas::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const ThemeTokens& t = Theme::instance().tokens();

    painter.fillRect(rect(), t.colorBg);

    // 20260914 ZJH 先画格线：用户要看得见"落点是格子"这件事，否则吸附会显得像软件在跟他较劲。
    // 20260914 ZJH 截图复核改的：原来直接用 colorBorder，在 colorBg 上几乎看不见——等于这句注释里
    // 说的意图根本没兑现。改成在底色与文字色之间插值取一个中间灰，再用虚线：既看得清是"格"，
    // 又不会喧宾夺主压过上面的面板方块
    QColor colorGrid = t.colorTextDim;
    colorGrid.setAlpha(110);
    QPen penGrid(colorGrid);
    penGrid.setWidthF(1.0);
    penGrid.setStyle(Qt::DotLine);
    painter.setPen(penGrid);
    for (int c = 1; c < kLayoutCols; ++c) painter.drawLine(QPointF(c * cellW(), 0), QPointF(c * cellW(), height()));
    for (int r = 1; r < kLayoutRows; ++r) painter.drawLine(QPointF(0, r * cellH()), QPointF(width(), r * cellH()));

    QFont font(t.strFontFamily, t.nFontPt);
    painter.setFont(font);
    for (const PanelPlacement& p : m_layout.panels()) {
        if (!p.bVisible) continue;
        const QRectF r = rectOf(p).adjusted(2, 2, -2, -2);
        // 20260914 ZJH 正在拖的那块用主色，其余用面板色：拖动时得一眼看出自己抓的是谁
        const bool bDragging = (p.strId == m_strDragId);
        painter.setBrush(bDragging ? t.colorPrimary : t.colorPanel);
        painter.setPen(QPen(bDragging ? t.colorAccent : t.colorBorder, bDragging ? 2.0 : 1.0));
        painter.drawRoundedRect(r, t.nRadiusPx, t.nRadiusPx);

        painter.setPen(bDragging ? t.colorOnAccent : t.colorText);
        painter.drawText(r, Qt::AlignCenter, panelTitleOf(p));   // 20260915 ZJH M8-T3 第三刀：实例显示「种类 · 绑定」

        // 20260914 ZJH 右下角的改大小把手，画成一个小三角。不画的话用户无从知道这块能改大小——
        // "拖边缘能改大小"是个得先被告知才会去试的约定
        QPainterPath tri;
        tri.moveTo(r.right(), r.bottom() - kHandlePx);
        tri.lineTo(r.right(), r.bottom());
        tri.lineTo(r.right() - kHandlePx, r.bottom());
        tri.closeSubpath();
        painter.fillPath(tri, bDragging ? t.colorOnAccent : t.colorAccent);
    }
}

void LayoutCanvas::mousePressEvent(QMouseEvent* pEvent) {
    if (pEvent->button() != Qt::LeftButton) return;
    const QPoint pt = pEvent->position().toPoint();   // 20260914 ZJH Qt6：pos() 已弃用
    const PanelPlacement* pPanel = panelAt(pt);
    if (!pPanel) return;
    m_strDragId = pPanel->strId;
    m_bResizing = onResizeHandle(*pPanel, pt);
    const QRectF r = rectOf(*pPanel);
    // 20260914 ZJH 记下按下点相对块左上角的偏移：移动时保持它，块才不会"跳到鼠标下面"——
    // 那种跳动会让用户以为自己抓错了东西
    m_ptGrabOffset = pt - r.topLeft().toPoint();
    update();
}

void LayoutCanvas::mouseMoveEvent(QMouseEvent* pEvent) {
    const QPoint pt = pEvent->position().toPoint();
    if (m_strDragId.isEmpty()) {
        // 20260914 ZJH 没在拖：只管把光标换成对应的形状，提示这里能做什么
        const PanelPlacement* pHover = panelAt(pt);
        if (pHover && onResizeHandle(*pHover, pt)) setCursor(Qt::SizeFDiagCursor);
        else if (pHover) setCursor(Qt::OpenHandCursor);
        else unsetCursor();
        return;
    }
    const PanelPlacement* pPanel = m_layout.find(m_strDragId);
    if (!pPanel) return;
    int nCol = 0, nRow = 0;
    QString strWhy;
    if (m_bResizing) {
        // 20260914 ZJH 改大小：把**右下角**吸到格子，再反算跨度。+1 是因为格号是"左上角所在格"，
        // 右下角落在第 N 格意味着跨度到 N 含它自己
        ScreenLayout::snapToCell(pt.x(), pt.y(), width(), height(), &nCol, &nRow);
        const int nColSpan = nCol - pPanel->nCol + 1;
        const int nRowSpan = nRow - pPanel->nRow + 1;
        if (!m_layout.place(m_strDragId, pPanel->nCol, pPanel->nRow, nColSpan, nRowSpan, &strWhy)) {
            emit placementRejected(strWhy);   // 20260914 ZJH 拒了就不改，块留在原大小（弹回）
            return;
        }
    } else {
        // 20260914 ZJH 移动：把**左上角**（鼠标位置减去按下时的偏移）吸到格子
        const QPoint ptTopLeft = pt - m_ptGrabOffset;
        ScreenLayout::snapToCell(ptTopLeft.x(), ptTopLeft.y(), width(), height(), &nCol, &nRow);
        if (nCol == pPanel->nCol && nRow == pPanel->nRow) return;   // 没跨格，不必重算
        if (!m_layout.place(m_strDragId, nCol, nRow, pPanel->nColSpan, pPanel->nRowSpan, &strWhy)) {
            emit placementRejected(strWhy);
            return;
        }
    }
    update();
    emit layoutChanged();
}

void LayoutCanvas::mouseReleaseEvent(QMouseEvent*) {
    if (m_strDragId.isEmpty()) return;
    m_strDragId.clear();
    m_bResizing = false;
    update();
}

// ============================================================================ LayoutEditor

LayoutEditor::LayoutEditor(const LayoutSet& current, Screen initial, QWidget* pParent)
    : QDialog(pParent), m_set(current), m_screen(initial) {
    setWindowTitle(QStringLiteral("界面编辑"));
    resize(980, 660);

    auto* pRoot = new QVBoxLayout(this);
    // 20260915 ZJH M8-T3：顶部一行——正在编辑哪一套画面 + 「从另一套复制」。两套画面各自独立，
    // 复制是给"工程师屏想从操作员屏起步、只多勾几块"这种最常见的起手式省事
    auto* pHead = new QHBoxLayout();
    pHead->addWidget(new QLabel(QStringLiteral("正在编辑"), this));
    m_pScreen = new QComboBox(this);
    m_pScreen->addItem(screenTitle(Screen::Operator), static_cast<int>(Screen::Operator));
    m_pScreen->addItem(screenTitle(Screen::Engineer), static_cast<int>(Screen::Engineer));
    m_pScreen->setCurrentIndex(m_screen == Screen::Operator ? 0 : 1);
    m_pScreen->setToolTip(QStringLiteral("操作员画面：没人登录时的屏；工程师画面：工程师/管理员登入后自动换成这一套"));
    pHead->addWidget(m_pScreen);
    auto* pBtnCopy = new QPushButton(QStringLiteral("从另一套复制"), this);
    pBtnCopy->setToolTip(QStringLiteral("把另一套画面的摆法整份复制到当前这套（当前这套原来的摆法被覆盖）"));
    pHead->addWidget(pBtnCopy);
    pHead->addStretch(1);
    pRoot->addLayout(pHead);
    auto* pTop = new QHBoxLayout();

    m_pCanvas = new LayoutCanvas(this);
    m_pCanvas->setLayout(m_set.layoutFor(m_screen));
    pTop->addWidget(m_pCanvas, 1);
    connect(m_pScreen, &QComboBox::currentIndexChanged, this, [this](int nIdx) {
        switchScreen(nIdx == 0 ? Screen::Operator : Screen::Engineer);
    });
    connect(pBtnCopy, &QPushButton::clicked, this, [this] {
        const Screen other = (m_screen == Screen::Operator) ? Screen::Engineer : Screen::Operator;
        m_pCanvas->setLayout(m_set.layoutFor(other));
        rebuildPanelList();
        m_pHint->setText(QStringLiteral("已把「%1」的摆法复制到「%2」").arg(screenTitle(other), screenTitle(m_screen)));
    });

    // 20260914 ZJH 右侧显隐勾选。与画布同一份数据两种操作方式：拖是摆位置，勾是决定上不上屏。
    // 分开是因为"把一块面板从屏上拿掉"不该靠"把它拖到看不见的地方"——那样它就真找不回来了
    auto* pSide = new QVBoxLayout();
    pSide->addWidget(new QLabel(QStringLiteral("显示哪些面板"), this));
    m_pList = new QListWidget(this);
    m_pList->setMaximumWidth(200);
    pSide->addWidget(m_pList, 1);
    auto* pBtnReset = new QPushButton(QStringLiteral("恢复出厂布局"), this);
    // 20260914 ZJH 这个按钮是整个编辑器的安全网：现场把屏幕拖成一团乱麻时，得有一条回得去的路，
    // 否则唯一的办法是找工程师删配置文件
    connect(pBtnReset, &QPushButton::clicked, this, [this] {
        m_pCanvas->setLayout(ScreenLayout::defaultLayout());
        rebuildPanelList();
        m_pHint->setText(QStringLiteral("已恢复出厂布局"));
    });
    // 20260915 ZJH M8-T3 第三刀（U-01 控件库）：添加 / 删除控件实例。删除只对实例开放——内建面板只能隐藏
    auto* pBtnAdd = new QPushButton(QStringLiteral("添加控件…"), this);
    m_pBtnRemove = new QPushButton(QStringLiteral("删除控件"), this);
    m_pBtnRemove->setEnabled(false);
    connect(pBtnAdd, &QPushButton::clicked, this, [this] {
        PanelConfigDialog dlg(m_catalog, this);
        if (dlg.exec() != QDialog::Accepted) return;
        ScreenLayout layout = m_pCanvas->layout();
        QString strWhy;
        const QString strId = layout.addPanel(dlg.kind(), dlg.config(), 3, 2, &strWhy);
        if (strId.isEmpty()) { m_pHint->setText(QStringLiteral("加不进去：%1").arg(strWhy)); return; }
        m_pCanvas->setLayout(layout);
        rebuildPanelList();
        m_pHint->setText(QStringLiteral("已添加「%1」，拖它调整位置与大小").arg(panelTitleOf(*layout.find(strId))));
    });
    connect(m_pBtnRemove, &QPushButton::clicked, this, [this] {
        QListWidgetItem* pItem = m_pList->currentItem();
        if (!pItem) return;
        ScreenLayout layout = m_pCanvas->layout();
        QString strWhy;
        const QString strId = pItem->data(Qt::UserRole).toString();
        if (!layout.removePanel(strId, &strWhy)) { m_pHint->setText(strWhy); return; }
        m_pCanvas->setLayout(layout);
        rebuildPanelList();
        m_pHint->setText(QStringLiteral("已删除控件"));
    });
    connect(m_pList, &QListWidget::currentItemChanged, this, [this](QListWidgetItem* pCur, QListWidgetItem*) {
        m_pBtnRemove->setEnabled(pCur && isInstanceId(pCur->data(Qt::UserRole).toString()));
    });
    pSide->addWidget(pBtnAdd);
    pSide->addWidget(m_pBtnRemove);
    pSide->addWidget(pBtnReset);
    pTop->addLayout(pSide);
    pRoot->addLayout(pTop, 1);

    m_pHint = new QLabel(QStringLiteral("拖动方块摆位置，拖右下角改大小；落点会吸到格子上"), this);
    m_pHint->setWordWrap(true);
    m_pHint->setTextFormat(Qt::PlainText);
    pRoot->addWidget(m_pHint);

    auto* pButtons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    // 20260914 ZJH 截图复核改的：QDialogButtonBox 的缺省按钮文字是英文（进程没装中文翻译），
    // 而整个界面都是中文，两个英文按钮摆在最显眼的确认位置上格外扎眼。显式给中文
    pButtons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("确定"));
    pButtons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    connect(pButtons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(pButtons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    pRoot->addWidget(pButtons);

    connect(m_pCanvas, &LayoutCanvas::layoutChanged, this, [this] { rebuildPanelList(); });
    connect(m_pCanvas, &LayoutCanvas::placementRejected, this, [this](const QString& strWhy) {
        // 20260914 ZJH 把被拒的原因说出来。只让块弹回去而不说为什么，用户会反复试同一个位置
        m_pHint->setText(QStringLiteral("放不下：%1").arg(strWhy));
    });
    connect(m_pList, &QListWidget::itemChanged, this, [this](QListWidgetItem* pItem) {
        if (!pItem) return;
        ScreenLayout layout = m_pCanvas->layout();
        const QString strId = pItem->data(Qt::UserRole).toString();
        const bool bWant = (pItem->checkState() == Qt::Checked);
        if (bWant) {
            // 20260914 ZJH 勾回来之前先看它那块地方还空着没有——隐藏期间别人可能已经占过去了。
            // 直接置可见会造出一份重叠的布局，而重叠正是本设计最要防的那件事。
            // 20260915 ZJH 真机实测修正：原来的做法是拒绝并让用户"先拖到空处"——可它还没上屏根本拖不了，这块面板就
            // 永远勾不出来。改成 showAnywhere：原位空着就原位，不然找空地（必要时缩小），整屏没空地才拒绝
            QString strWhy;
            bool bMoved = false;
            if (!layout.showAnywhere(strId, &strWhy, &bMoved)) {
                m_pHint->setText(QStringLiteral("「%1」勾不出来：%2").arg(panelTitle(strId), strWhy));
                const QSignalBlocker block(m_pList);
                pItem->setCheckState(Qt::Unchecked);   // 勾不回来就把勾去掉，别让列表说谎
                return;
            }
            if (bMoved) m_pHint->setText(QStringLiteral("「%1」原来的位置被占了，已摆到空处——拖它调整大小与位置").arg(panelTitle(strId)));
        } else {
            layout.setVisible(strId, false);
        }
        m_pCanvas->setLayout(layout);
    });

    rebuildPanelList();
}

void LayoutEditor::rebuildPanelList() {
    // 20260914 ZJH 整表重建时挡住 itemChanged：setCheckState 会触发它，那会在重建过程中反过来改布局
    const QSignalBlocker block(m_pList);
    m_pList->clear();
    for (const PanelPlacement& p : m_pCanvas->layout().panels()) {
        auto* pItem = new QListWidgetItem(panelTitleOf(p), m_pList);   // 20260915 ZJH M8-T3 第三刀
        pItem->setFlags(pItem->flags() | Qt::ItemIsUserCheckable);
        pItem->setCheckState(p.bVisible ? Qt::Checked : Qt::Unchecked);
        pItem->setData(Qt::UserRole, p.strId);
    }
}

void LayoutEditor::storeCanvas() {
    m_set.setLayout(m_screen, m_pCanvas->layout());
}

void LayoutEditor::switchScreen(Screen s) {
    if (s == m_screen) return;
    storeCanvas();   // 20260915 ZJH 先把画布上改到一半的存回去，换套不丢改动
    m_screen = s;
    m_pCanvas->setLayout(m_set.layoutFor(m_screen));
    rebuildPanelList();
    m_pHint->setText(QStringLiteral("正在编辑「%1」").arg(screenTitle(m_screen)));
}

LayoutSet LayoutEditor::result() const {
    // 20260915 ZJH const 方法里不能 storeCanvas：拿副本、把画布那份摆进去再交出去
    LayoutSet set = m_set;
    set.setLayout(m_screen, m_pCanvas->layout());
    return set;
}

}
