#include "WireItem.h"

#include "NodeItem.h"
#include "Theme.h"

#include <QGraphicsSceneHoverEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPainterPathStroker>
#include <QPen>
#include <cmath>

namespace quartz::ui {

namespace {

constexpr double kMinCtrlDx = 60.0;   // 20260907 ZJH 控制点最小水平伸出量：两个节点几乎上下对齐（dx≈0）时若不给下限，
                                      // 贝塞尔会退化成一条直上直下的折线，看不出"从右边出、从左边进"的走向
constexpr double kPenNormal = 2.0;
constexpr double kPenHover = 3.0;     // 20261031 ZJH 悬停时的笔宽，加粗提示这条线可以点中
constexpr double kHitWidth = 10.0;    // shape() 的加宽命中带：2px 细线按原样几乎点不中，加宽到 10 才是可用的点选手感
constexpr double kBoundPad = 6.0;     // boundingRect 相对曲线控制点框的外扩：要同时盖住最粗 3px 描边（±1.5）与 10px 命中带（±5）

}   // namespace

// 20261031 ZJH 构造：记下两端节点名与端口，并按端口位置算出初始曲线
WireItem::WireItem(const QString& strFrom, const QString& strTo, PortItem* pFromPort, PortItem* pToPort,
                   QGraphicsItem* pParent)
    : QGraphicsPathItem(pParent), m_strFrom(strFrom), m_strTo(strTo),
      m_pFromPort(pFromPort), m_pToPort(pToPort) {
    // 20260907 ZJH 连线是场景顶层项且永远停在原点：这样 path 里的坐标就直接是场景坐标，端口位置拿来即用，
    // 不必在 updatePath() 里做 mapFromScene。任何地方都不要给 WireItem setPos，否则整条线会整体平移
    setZValue(0.0);               // 压在节点（z=1）之下：线从卡片背后穿过，视觉上才像"接在端口上"而不是"画在卡片上"
    setFlag(ItemIsSelectable, true);  // 20261031 ZJH 可选中，选中后按删除键能删掉这条线
    setAcceptHoverEvents(true);       // 20261031 ZJH 接收悬停事件，用于悬停加粗
    setToolTip(QStringLiteral("%1 → %2").arg(strFrom, strTo));  // 20261031 ZJH 悬停提示「上游 → 下游」
    updatePath();                     // 20261031 ZJH 按两端端口当前位置算出曲线
}

// 20261031 ZJH 节点改名后同步两端名字与悬停提示
void WireItem::renameEndpoint(const QString& strOld, const QString& strNew) {
    // 20260907 ZJH 一条边的两端可能都不是被改名的那个节点，所以两个字段各判各的，不写 else——
    // 自环边在模型层已被拒绝，理论上不会出现 from==to==strOld，但这样写即使出现也仍然正确
    if (m_strFrom == strOld) m_strFrom = strNew;
    if (m_strTo == strOld) m_strTo = strNew;  // 20261031 ZJH 下游端是被改名的节点就换成新名
    setToolTip(QStringLiteral("%1 → %2").arg(m_strFrom, m_strTo));  // 20261031 ZJH 提示文字跟着换成新名
}

// 20261031 ZJH 下游这一轮判 NG 时整条线改红
void WireItem::setDownstreamNg(bool bNg) {
    if (m_bDownstreamNg == bNg) return;   // 值没变就不重绘：applyBriefs 每帧都会把全部连线过一遍，这里是热路径
    m_bDownstreamNg = bNg;                // 20261031 ZJH 记下新状态，下次重绘时用
    update();  // 20261031 ZJH 请求重绘
}

// 20261031 ZJH 切换虚线，只有拖拽中的临时连线用
void WireItem::setDashed(bool bDashed) {
    if (m_bDashed == bDashed) return;  // 20261031 ZJH 值没变就不重绘
    m_bDashed = bDashed;               // 20261031 ZJH 记下新状态
    update();  // 20261031 ZJH 请求重绘
}

// 20261031 ZJH 下游这一件没走（条件没放行）时画成次要色点线
void WireItem::setNotTaken(bool bNotTaken) {
    if (m_bNotTaken == bNotTaken) return;   // 20260927 ZJH ④：同 setDownstreamNg，applyBriefs 的热路径上值没变不重绘
    m_bNotTaken = bNotTaken;                // 20261031 ZJH 记下新状态
    update();  // 20261031 ZJH 请求重绘
}

// 20261031 ZJH 临时连线的终点跟着鼠标走
void WireItem::setLooseEnd(const QPointF& ptScene) {
    m_ptLooseEnd = ptScene;  // 20261031 ZJH 记下鼠标当前位置（场景坐标）
    updatePath();   // 终点变了必须重算曲线；setPath 内部会 prepareGeometryChange，拖动时不会留残影
}

// 20261031 ZJH 按两端位置重算贝塞尔曲线，节点被拖动后都要调
void WireItem::updatePath() {
    // 20260907 ZJH 起点永远取上游输出端口的圆心；终点分两种：正式连线取下游输入端口圆心，
    // 临时连线（m_pToPort 为空）取鼠标当前位置。端口指针为空时退回 (0,0) 只是防御，正常路径下起点端口一定存在
    const QPointF pt0 = m_pFromPort ? m_pFromPort->centerScenePos() : QPointF(0.0, 0.0);
    const QPointF pt1 = m_pToPort ? m_pToPort->centerScenePos() : m_ptLooseEnd;  // 20261031 ZJH 终点：正式连线取下游输入端口圆心，临时连线取鼠标位置
    // 20260907 ZJH 控制点水平伸出量 = 两端水平距离与 60 取大者：距离远时伸出量跟着变大，曲线的"S"形保持匀称；
    // 距离近（甚至下游在上游左边，dx 为负）时靠 60 的下限撑出一个可辨认的弯，不会缩成一团
    const double dDx = std::max(kMinCtrlDx, std::abs(pt1.x() - pt0.x()));
    QPainterPath path(pt0);  // 20261031 ZJH 曲线从起点出发
    // 两个控制点都与各自端点同高（y 不变）：保证曲线在两端都是水平的，接进端口时不会歪着插进去
    path.cubicTo(QPointF(pt0.x() + dDx * 0.5, pt0.y()), QPointF(pt1.x() - dDx * 0.5, pt1.y()), pt1);
    setPath(path);           // 20261031 ZJH 换上新曲线，基类会处理几何变化与重绘
}

// 20261031 ZJH 包围盒：曲线控制点框统一外扩，盖住最粗描边与命中带
QRectF WireItem::boundingRect() const {
    // 20260907 ZJH 不用基类实现：基类按 pen().widthF() 外扩，而本类的画笔是 paint() 里现造的局部对象、
    // 从不写回成员，基类拿到的永远是默认笔宽。改为按曲线控制点框统一外扩 kBoundPad，一次盖住
    // 最粗 3px 描边与 shape() 的 10px 命中带（shape 必须落在 boundingRect 内，否则命中测试会被裁掉边缘）
    return path().controlPointRect().adjusted(-kBoundPad, -kBoundPad, kBoundPad, kBoundPad);
}

// 20261031 ZJH 命中区：把曲线描成 10 像素宽的带，随手一点就能点中
QPainterPath WireItem::shape() const {
    // 20260907 ZJH 把细曲线"描粗"成一个面积区域当命中区：QGraphicsPathItem 默认的 shape 只有笔宽那么细，
    // 用户得像素级对准才点得中一条 2px 的线。10px 宽是"随手一点就中、又不会误吃到相邻连线"的折中
    QPainterPathStroker stroker;
    stroker.setWidth(kHitWidth);  // 20261031 ZJH 命中带宽度
    return stroker.createStroke(path());  // 20261031 ZJH 返回描粗后的轮廓作为命中区
}

// 20261031 ZJH 画线：颜色按选中、下游 NG、没走、常态的优先级取，笔宽看是否悬停
void WireItem::paint(QPainter* pPainter, const QStyleOptionGraphicsItem*, QWidget*) {
    // 20260907 ZJH 与两个 Item 同理：颜色每次从令牌现取、不缓存，主题切换只要 update() 一遍就全对
    const ThemeTokens& t = Theme::instance().tokens();
    // 20260907 ZJH 三档配色的优先级：选中 > 下游 NG > 常态。选中是"用户此刻正在操作这一条"的即时反馈，
    // 必须压过 NG 这种常驻状态色，否则用户点中一条红线后完全看不出自己有没有点中
    QColor colorLine = t.colorAccent;
    if (m_bNotTaken) colorLine = t.colorTextDim;       // 20260927 ZJH ④：这一件没走的线——次要色（低于下游 NG：不适用的节点不会判 NG）
    if (m_bDownstreamNg) colorLine = t.colorNgText;    // 20261031 ZJH 下游 NG 用 NG 文字色，压过「没走」
    if (isSelected()) colorLine = t.colorSelected;     // 20261031 ZJH 选中色优先级最高，压过 NG

    QPen pen(colorLine, m_bHover ? kPenHover : kPenNormal);  // 20261031 ZJH 悬停时笔宽加粗，否则常态笔宽
    pen.setCapStyle(Qt::RoundCap);                     // 圆头：线端贴到端口圆点上时接缝更自然
    if (m_bDashed) pen.setStyle(Qt::DashLine);         // 虚线只用在临时连线上，表示"还没成立"
    if (m_bNotTaken) pen.setStyle(Qt::DotLine);        // 20260927 ZJH ④：「没走」用点线，与临时连线的虚线分开
    pPainter->setRenderHint(QPainter::Antialiasing, true);  // 20261031 ZJH 开抗锯齿，曲线边缘不出锯齿
    pPainter->setPen(pen);  // 20261031 ZJH 用上面配好的画笔
    pPainter->setBrush(Qt::NoBrush);                   // 只描边不填充：贝塞尔路径若被填充会糊成一片色块
    pPainter->drawPath(path());                        // 20261031 ZJH 画出整条曲线
}

// 20261031 ZJH 鼠标进入：标记悬停并重绘成加粗
void WireItem::hoverEnterEvent(QGraphicsSceneHoverEvent* pEvent) {
    m_bHover = true;  // 20261031 ZJH 进入悬停态
    update();         // 20261031 ZJH 请求重绘
    QGraphicsPathItem::hoverEnterEvent(pEvent);  // 20261031 ZJH 交给基类做默认处理
}

// 20261031 ZJH 鼠标离开：恢复常态笔宽
void WireItem::hoverLeaveEvent(QGraphicsSceneHoverEvent* pEvent) {
    m_bHover = false;  // 20261031 ZJH 退出悬停态
    update();          // 20261031 ZJH 请求重绘
    QGraphicsPathItem::hoverLeaveEvent(pEvent);  // 20261031 ZJH 交给基类做默认处理
}

}
