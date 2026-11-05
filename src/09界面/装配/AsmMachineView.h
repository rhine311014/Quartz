#pragma once
// ============================================================================
// 20261012 ZJH Q8 机台示意视图（设计 docs/superpowers/specs/2026-10-12-quartz-q8-machine-schematic-design.md §0.6）。
//
// QPainter 自画机台系（X 右、Y 下，与屏幕同向，只等比缩放与平移）：机械手范围（最底层）、工件外形、UVW 台面框、相机视野、
// 基线、Mark、运控平台的轴、旋转中心；左上图例、右下刻度尺；悬停坐标交给宿主显示（没给宿主就画在左下）。
// 操作：滚轮以光标为中心缩放（适配倍数的 1/20–200 倍；20261012 ZJH Q8 评审 B 次要 6：已在范围外时不逼着跳回）、
// 左键拖过起拖距离才平移（20261012 ZJH Q8 评审 B 次要 1：单击 / 双击时手抖不算拖）、双击回适配。
// 换示意时没动过视口就重新适配，动过就留着（用户在看的地方不跳）。取色走主题，换主题重画。算术都在 AsmMachineRows（纯函数，有用例）。
// 20261012 ZJH Q8 评审 B 次要 5：点多的工件外形——屏幕点按视口缓存并按像素去重（相邻不到半像素的点不画）；适配视口也缓存
//（悬停每动一下都要换算坐标，不能每次都扫一遍 20 万点求包围盒），示意 / 尺寸 / 字体 / 语言变了才重算
// ============================================================================
#include "AsmMachineRows.h"   // 视口变换、图例、刻度尺

#include <QPointF>
#include <QPolygonF>
#include <QSize>
#include <QString>
#include <QVector>
#include <QWidget>
#include <functional>

namespace quartz::ui {

// 20261031 ZJH 机台示意视图：自画机台系，滚轮缩放、拖动平移、双击回适配
class AsmMachineView : public QWidget {
public:
    explicit AsmMachineView(QWidget* pParent = nullptr);  // 20261031 ZJH 构造：开鼠标跟踪（悬停坐标）、订阅换主题重画

    // 20261012 ZJH 换示意（没动过视口就重新适配）；与手上的逐字段相同就不重画（每秒取一次，多半没变）
    void setScene(const assembly::AsmMachineScene& scene);
    // 20261012 ZJH 悬停坐标交给宿主显示（给了就不在视图里画、悬停不重画视图——工件外形点多时每次移动都整幅重画太费）
    void setHoverFn(std::function<void(const QString&)> fn) { m_fnHover = std::move(fn); }
    // 20261012 ZJH 手上的示意
    const assembly::AsmMachineScene& scene() const { return m_scene; }

    // ---- 操作（双击、「适配」按钮与用例用）----
    void fitAll();                                        // 20261012 ZJH 回到适配
    void zoomAt(const QPointF& ptPx, double dFactor);     // 20261012 ZJH 以屏幕点 ptPx 为不动点缩放 dFactor 倍（夹在上下限里）
    void panBy(const QPointF& ptDelta);                   // 20261012 ZJH 平移（屏幕像素）
    AsmMachineViewport viewport() const;                  // 20261012 ZJH 当前视口（没动过 = 按当前大小适配）
    double fitScale() const;                              // 20261012 ZJH 适配倍数（缩放上下限按它算）
    bool userMoved() const { return m_bUserMoved; }       // 20261012 ZJH 动过视口
    QString hoverText() const { return m_strHover; }      // 20261012 ZJH 悬停坐标的字（空 = 鼠标不在上面）
    int outlinePointsDrawn() const;                       // 20261012 ZJH 工件外形最近一帧真画的点数（去重之后；用例核去重）

    QSize sizeHint() const override { return QSize(480, 320); }          // 20261031 ZJH 缺省大小（逻辑像素）
    QSize minimumSizeHint() const override { return QSize(160, 120); }   // 20261012 ZJH 小一点也能看，不撑窗口

protected:
    void paintEvent(QPaintEvent* pEvent) override;        // 20261031 ZJH 画全部图层、图例、刻度尺与悬停坐标
    void changeEvent(QEvent* pEvent) override;            // 20261012 ZJH 字体 / 语言变了：图例宽度变，适配视口重算
    void wheelEvent(QWheelEvent* pEvent) override;        // 20261031 ZJH 以光标为中心缩放
    void mousePressEvent(QMouseEvent* pEvent) override;   // 20261031 ZJH 左键按下：记起点，准备拖动
    void mouseMoveEvent(QMouseEvent* pEvent) override;    // 20261031 ZJH 拖过起拖距离才平移，同时更新悬停坐标
    void mouseReleaseEvent(QMouseEvent* pEvent) override;  // 20261031 ZJH 松开左键：结束拖动
    void mouseDoubleClickEvent(QMouseEvent* pEvent) override;  // 20261031 ZJH 双击回到适配
    void leaveEvent(QEvent* pEvent) override;                  // 20261031 ZJH 鼠标离开：清悬停坐标

private:
    QRectF legendRect() const;                 // 20261012 ZJH 左上图例占的地方（按字体量）
    QRectF fitArea() const;                    // 20261012 ZJH 适配用的画区：够宽时把图例那一条让出来
    AsmMachineViewport fitViewport() const;    // 20261012 ZJH 适配视口（缓存：示意 / 尺寸 / 字体 / 语言变了才重算）
    void rebuildOutlinePx(const AsmMachineViewport& vp);   // 20261012 ZJH 工件外形的屏幕点（按像素去重）

    assembly::AsmMachineScene m_scene;               // 20261012 ZJH 手上的示意
    AsmMachineViewport m_vp;                         // 20261012 ZJH 动过之后的视口（没动过时按适配视口）
    bool m_bUserMoved = false;                       // 20261012 ZJH 用户缩放 / 平移过
    bool m_bPressed = false;                         // 20261012 ZJH 左键按着
    bool m_bDragging = false;                        // 20261012 ZJH 已拖过起拖距离：平移中
    QPointF m_ptPress;                               // 20261012 ZJH 按下的点
    QPointF m_ptLast;                                // 20261012 ZJH 平移的上一点
    QString m_strHover;                              // 20261012 ZJH 悬停坐标的字
    std::function<void(const QString&)> m_fnHover;   // 20261012 ZJH 悬停坐标交给宿主（空 = 视图自己画）
    QVector<QPolygonF> m_vecOutlinePx;               // 20261012 ZJH 工件外形的屏幕点（按视口缓存）
    AsmMachineViewport m_vpOutlinePx;                // 20261012 ZJH 缓存时的视口
    bool m_bOutlineDirty = true;                     // 20261012 ZJH 示意换了：外形缓存作废
    mutable AsmMachineViewport m_vpFit;              // 20261012 ZJH 适配视口缓存
    mutable QSize m_szFit;                           // 20261012 ZJH 缓存时的控件尺寸（尺寸变了就重算：不靠 resize 事件，没上屏时也对）
    mutable bool m_bFitDirty = true;                 // 20261012 ZJH 示意 / 字体 / 语言变了：适配视口要重算
};

}  // namespace quartz::ui
