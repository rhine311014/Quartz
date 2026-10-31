#pragma once
// 20260907 ZJH U1-b Task 3（设计 §9）：节点之间的连线图元。一条 WireItem 对应 Flow 里的一条 FlowEdge，
// 画成从上游右端口到下游左端口的三次贝塞尔曲线（水平出、水平入，所以两个控制点只在 x 方向偏移）。
// 拖拽过程中那条"还没连上"的临时线也复用本类——只是终点跟着鼠标走、画成虚线，省得再写一个几乎一样的图元
#include <QGraphicsPathItem>
#include <QPointF>
#include <QString>

namespace quartz::ui {

class PortItem;  // 20261031 ZJH 端口图元，这里只用指针，前置声明即可

// 20261031 ZJH 节点之间的连线图元：三次贝塞尔曲线，下游 NG 变红、悬停加粗、可选中删除
class WireItem : public QGraphicsPathItem {
public:
    enum { Type = UserType + 3 };  // 20261031 ZJH 自定义图元类型号，场景里据此认出连线

    // 20260907 ZJH 正式连线传齐四个参数；临时连线传空名字与 pToPort=nullptr，终点改由 setLooseEnd() 每次鼠标移动给
    WireItem(const QString& strFrom, const QString& strTo, PortItem* pFromPort, PortItem* pToPort,
             QGraphicsItem* pParent = nullptr);

    int     type() const override { return Type; }   // 20261031 ZJH 让「qgraphicsitem_cast」能把图元认成连线
    QString fromNode() const { return m_strFrom; }   // 上游节点名（= FlowEdge::strFrom），删除/断开时要回传给模型
    QString toNode() const { return m_strTo; }       // 下游节点名（= FlowEdge::strTo）
    void    renameEndpoint(const QString& strOld, const QString& strNew);   // 节点改名后同步两端字符串
    void    setDownstreamNg(bool bNg);               // 下游节点这一轮判 NG：整条线改红，让不合格的传播路径一眼可见
    void    setDashed(bool bDashed);                 // 虚线（临时连线专用；正式连线永远是实线）
    // 20260927 ZJH ④ 条件跳过：下游节点这一件「不适用」（条件没放行）——画成次要色点线，一眼看出哪一支没走
    void    setNotTaken(bool bNotTaken);
    void    setLooseEnd(const QPointF& ptScene);     // 终点跟随鼠标（仅临时连线用；场景坐标）
    void    updatePath();                            // 按两端端口的当前位置重算曲线；节点被拖动后必须调

    QRectF       boundingRect() const override;      // 20261031 ZJH 包围盒：按曲线控制点框外扩，盖住描边与命中带
    QPainterPath shape() const override;             // 20261031 ZJH 命中区：把细线描粗成一条带，方便点选

protected:
    void paint(QPainter* pPainter, const QStyleOptionGraphicsItem* pOption, QWidget* pWidget) override;  // 20261031 ZJH 按主题令牌现取颜色画线
    void hoverEnterEvent(QGraphicsSceneHoverEvent* pEvent) override;  // 20261031 ZJH 悬停时加粗
    void hoverLeaveEvent(QGraphicsSceneHoverEvent* pEvent) override;  // 20261031 ZJH 离开时恢复常态笔宽

private:
    QString   m_strFrom;                  // 两端节点名。图元不查模型，删除时把这两个字符串原样交回 FlowCanvas 即可
    QString   m_strTo;                    // 20261031 ZJH 下游节点名
    PortItem* m_pFromPort = nullptr;      // 起点端口（上游节点的输出）。不持有：端口是节点的子图元，随节点一起析构
    PortItem* m_pToPort = nullptr;        // 终点端口（下游节点的输入）；临时连线期间为空，此时用 m_ptLooseEnd
    QPointF   m_ptLooseEnd;               // 临时连线的终点（鼠标当前位置，场景坐标）
    bool      m_bDownstreamNg = false;    // 下游 NG → 红线
    bool      m_bDashed = false;          // 虚线（临时连线）
    bool      m_bNotTaken = false;        // 20260927 ZJH ④：下游这一件不适用 → 次要色点线
    bool      m_bHover = false;           // 鼠标悬停 → 加粗到 3px，提示"这条线可以点中/删除"
};

}
