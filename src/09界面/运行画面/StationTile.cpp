#include "StationTile.h"
#include "HalconView.h"
#include "Theme.h"
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QVBoxLayout>

namespace quartz::ui {

StationTile::StationTile(const QString& strStation, QWidget* pParent)
    : QWidget(pParent), m_strStation(strStation) {
    // 20260907 ZJH 垂直布局 0 间距（简报 Step 1 硬指标）：顶部条与 HalconView 之间不留缝，缝隙感由顶部条
    // 自己的高度与下方留边（下面 setContentsMargins）给出，不靠布局间距凑
    auto* pOuter = new QVBoxLayout(this);
    pOuter->setSpacing(0);
    // 20260907 ZJH 左/右/下各留 2px、顶部留 0——这一圈空隙就是 paintEvent 画选中外框的地方，HalconView 的
    // 原生窗口只占布局分给它的矩形，物理上够不到这圈空隙，外框才不会被原生窗口的置顶合成盖住；顶部留 0 是
    // 因为顶部条本身贴着整格的上边缘，不需要额外空隙（顶部条自己就是一块不透明内容，外框在顶部这一段
    // 画不画都会被它盖住，见 paintEvent 注释）
    pOuter->setContentsMargins(2, 0, 2, 2);

    // ---- 顶部条：22px，工位名·触发模式 / 弹簧 / 件号 / 迷你判定块 ----
    auto* pHeader = new QWidget(this);
    pHeader->setFixedHeight(22);
    auto* pHeaderLay = new QHBoxLayout(pHeader);
    pHeaderLay->setContentsMargins(6, 0, 6, 0);
    pHeaderLay->setSpacing(6);

    m_pLblTitle = new QLabel(m_strStation, pHeader);
    // 20260907 ZJH 强制 PlainText：站名/触发模式文本来自配方 JSON（不完全可控），同 TopBar 三处 chip 已踩过
    // 并修过的同一类坑（TopBar.cpp 构造函数注释）——恰好含 '<'/'>' 时不能被当成没写全的 HTML 标签
    m_pLblTitle->setTextFormat(Qt::PlainText);
    pHeaderLay->addWidget(m_pLblTitle, 0, Qt::AlignVCenter);
    pHeaderLay->addStretch(1);   // 20260907 ZJH 简报 Step 1：标题与件号/判定块之间唯一一处弹簧，标题贴左，其余两项贴右

    m_pLblPartNo = new QLabel(QStringLiteral("—"), pHeader);
    m_pLblPartNo->setTextFormat(Qt::PlainText);
    pHeaderLay->addWidget(m_pLblPartNo, 0, Qt::AlignVCenter);

    m_pLblVerdict = new QLabel(pHeader);
    m_pLblVerdict->setFixedSize(40, 22);   // 20260907 ZJH 简报硬指标：40×22，正好吃满顶部条整个高度
    m_pLblVerdict->setAlignment(Qt::AlignCenter);
    pHeaderLay->addWidget(m_pLblVerdict, 0, Qt::AlignVCenter);

    pOuter->addWidget(pHeader);

    // ---- HalconView：吃掉剩余全部空间 ----
    m_pView = new HalconView(this);
    pOuter->addWidget(m_pView, 1);
    // 20260907 ZJH 简报 Step 1：HalconView 会吃掉自己矩形内的鼠标事件（原生窗口，不走 Qt 的事件转发链），
    // 装 eventFilter 补一份点击/双击转发；eventFilter() 里恒 return false，不拦截它自己的拖拽/缩放/双击适配
    m_pView->installEventFilter(this);

    // 20260907 ZJH 顶部条文字色与迷你判定块配色都是本类代码里读 tokens() 现算的（同 VerdictBlock 的既有
    // 设计），不会因为主题切换自动刷新，必须显式订阅 Theme::changed
    connect(&Theme::instance(), &Theme::changed, this, [this] { refreshHeaderColors(); });

    // 20260907 ZJH 构造完立刻按当前令牌与缺省状态（m_verdict=None）上一遍色，不等第一次 setXxx/主题切换——
    // 否则格子刚建出来时判定块是没上色的默认 QLabel 底，直到第一条记录到达才补上
    refreshHeaderColors();
}

void StationTile::setHeader(const QString& strTriggerText) {
    m_pLblTitle->setText(QStringLiteral("%1 · %2").arg(m_strStation, strTriggerText));
}

void StationTile::setPartNo(quint64 nPartNo) {
    // 20260907 ZJH 0 = 未知（Frame.h 对 nPartNo 的既有约定，VerdictBlock.cpp 同款处理），显示「—」而不是「0」，
    // 避免被误读成"第 0 件"这个具体编号
    m_pLblPartNo->setText(nPartNo == 0 ? QStringLiteral("—") : QString::number(nPartNo));
}

void StationTile::setVerdict(VerdictBlock::Verdict verdict) {
    m_verdict = verdict;
    refreshVerdictStyle();
}

void StationTile::setSelected(bool bSelected) {
    if (m_bSelected == bSelected) return;   // 20260907 ZJH 值没变不重复触发重绘
    m_bSelected = bSelected;
    update();
}

void StationTile::paintEvent(QPaintEvent*) {
    const ThemeTokens& t = Theme::instance().tokens();
    QPainter painter(this);
    // 20260907 ZJH 先铺满面板底色：顶部条本身不画背景（普通 QWidget，没设 WA_StyledBackground），靠这一层
    // 透出来；HalconView 四周的 2px 留边（构造函数 setContentsMargins）也要看到这层颜色，不能是默认透明/
    // 父窗口背景
    painter.fillRect(rect(), t.colorPanel);

    // 20260907 ZJH 外框贴着整格边缘画：HalconView 因为顶部(0)+侧/下(2px) 的内缩，物理上不会占到这一圈像素，
    // 原生窗口再怎么置顶合成也盖不到这里；顶部这一小段与顶部条重叠，会被顶部条的不透明内容盖住，视觉上
    // 无影响（顶部条本身就贴着上边缘，边框在那一小段画不画都被盖住，只有侧/下三边真正可见）
    const qreal dPenW = m_bSelected ? 2.0 : 1.0;
    painter.setPen(QPen(m_bSelected ? t.colorSelected : t.colorBorder, dPenW));
    painter.setBrush(Qt::NoBrush);
    const qreal dHalf = dPenW / 2.0;
    painter.drawRect(QRectF(rect()).adjusted(dHalf, dHalf, -dHalf, -dHalf));
}

void StationTile::mousePressEvent(QMouseEvent* pEvent) {
    // 20260907 ZJH 顶部条/留边区域的点击：QLabel 默认不接受鼠标事件，未处理的鼠标事件会沿父子链一路冒泡到
    // 这里；HalconView 矩形内的点击走 eventFilter，两条路径合起来覆盖整格
    emit clicked(m_strStation);
    QWidget::mousePressEvent(pEvent);
}

void StationTile::mouseDoubleClickEvent(QMouseEvent* pEvent) {
    emit doubleClicked(m_strStation);
    QWidget::mouseDoubleClickEvent(pEvent);
}

bool StationTile::eventFilter(QObject* pObj, QEvent* pEvent) {
    if (pObj == m_pView) {
        if (pEvent->type() == QEvent::MouseButtonPress) emit clicked(m_strStation);
        else if (pEvent->type() == QEvent::MouseButtonDblClick) emit doubleClicked(m_strStation);
    }
    // 20260907 ZJH 恒返回 false：只是"偷看"一眼转发信号，不消费事件——HalconView 自己的 mousePressEvent/
    // mouseDoubleClickEvent（拖拽平移、双击适配窗口）必须照常跑到，返回 true 会让这些既有交互全部失灵
    return false;
}

void StationTile::refreshHeaderColors() {
    const ThemeTokens& t = Theme::instance().tokens();
    // 20260907 ZJH 顶部条文字：主标题 colorText，件号是次要信息用 colorTextDim（简报原话"文字 colorText/次要 colorTextDim"）
    m_pLblTitle->setStyleSheet(QStringLiteral("color: %1;").arg(t.colorText.name()));
    m_pLblPartNo->setStyleSheet(QStringLiteral("color: %1;").arg(t.colorTextDim.name()));
    refreshVerdictStyle();   // 判定块配色同样依赖令牌，主题切换要跟着重算
    update();                // 整格底色 + 外框颜色（colorPanel/colorSelected/colorBorder）也随令牌变，一并重绘
}

void StationTile::refreshVerdictStyle() {
    // 20260907 ZJH 简报之外的核实结论（VerdictBlock.h:14 的实际枚举是 Verdict{None,Ok,Ng}，没有 Idle 值）：
    // None 显示「--」灰底 colorTextDim，Ok 绿 colorOk，Ng 红 colorNg，字统一 colorOnAccent——colorTextDim 在
    // 这里被当成一块视觉上够"沉"的中性底色用，不是它平时"次要文字色"的常规用途，但 ThemeTokens 里没有专门
    // 给这种小色块留的中性背景令牌，colorPanel 会跟顶部条底色融成一片、反而看不出这是一块独立徽标
    const ThemeTokens& t = Theme::instance().tokens();
    QColor colorBg;
    QString strText;
    switch (m_verdict) {
    case VerdictBlock::Verdict::Ok:   colorBg = t.colorOk;      strText = QStringLiteral("OK"); break;
    case VerdictBlock::Verdict::Ng:   colorBg = t.colorNg;      strText = QStringLiteral("NG"); break;
    case VerdictBlock::Verdict::None:
    default:                          colorBg = t.colorTextDim; strText = QStringLiteral("--"); break;
    }
    m_pLblVerdict->setText(strText);
    m_pLblVerdict->setStyleSheet(
        QStringLiteral("background-color: %1; color: %2; border-radius: 3px;")
            .arg(colorBg.name(), t.colorOnAccent.name()));
}

}
