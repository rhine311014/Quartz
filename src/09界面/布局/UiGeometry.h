#pragma once
// 20261019 ZJH Q14a 操作员界面设计器（设计 R1 / R2 / R9）的几何纯函数：吸网格、夹进工作区、映射到中央区、群组对齐、手柄改大小、
// 一群控件一起挪、遮挡比例、工作区缩放、手柄命中。设计页与运行画面只把鼠标位置 / 部件尺寸递进来，判据全在这里（用例 TestUiGeometry.cpp）。
//
// 矩形一律按「左上角 + 宽高」理解，右边、下边用「左 + 宽」「上 + 高」（不包含）——QRect::right() 是「左 + 宽 − 1」，
// 两种口径混用会让相邻控件差一像素地叠上或者裂开。
#include <QPoint>
#include <QRect>
#include <QRectF>        // 20261109 ZJH G1：工位画面骨架每一格的矩形（浮点：等分不丢像素）
#include <QSize>
#include <QString>       // 20261109 ZJH G1：每一格的标题
#include <QStringList>   // 20261109 ZJH G1：标题表
#include <QVector>

namespace quartz::ui {

// 20261019 ZJH 吸到最近的网格线（四舍五入到 nGrid 的整数倍）。nGrid ≤ 1 原样返回（不吸）
int uiSnap(int nValue, int nGrid);

// 20261019 ZJH 夹进工作区：比工作区还大的先缩到工作区那么大，再把左上角挪到让整块落在工作区里的最近位置。宽高不到 1 的原样（调用方先补尺寸）
QRect uiClampInto(const QRect& rc, const QSize& szView);

// 20261019 ZJH 设计矩形映射到中央区（R1：横竖各按各的比例，不出滚动条）。按**边**映射再相减：相邻两块在设计里严丝合缝，映射之后也严丝合缝
// （各自四舍五入宽高会差一像素地叠上或裂开）；映射出来不到 1 像素的取 1。设计尺寸非法原样返回
QRect uiMapRect(const QRect& rcDesign, const QSize& szDesign, const QSize& szHost);

// 20261019 ZJH 设计页工作区的缩放：等比缩到能整块放进可用区域，最大 1 : 1（不放大——放大了预览里的字比运行时显得小，误导）。尺寸非法返回 1
double uiFitScale(const QSize& szDesign, const QSize& szArea);

// 20261019 ZJH 群组对齐六种（R9，MERLIC「群组对齐」）：以 nPrimary（最后选中的那个）为准，其余的只挪不改大小；nPrimary 越界原样返回
enum class UiAlign { Left, HCenter, Right, Top, VCenter, Bottom };
QVector<QRect> uiAlignRects(const QVector<QRect>& vecRects, int nPrimary, UiAlign eAlign);   // 20261019 ZJH 对齐后的矩形（可能出工作区，调用方再夹）

// 20261019 ZJH 选中框上的 8 个手柄（四角 + 四边中点）
enum class UiHandle { None, TopLeft, Top, TopRight, Right, BottomRight, Bottom, BottomLeft, Left };
// 20261019 ZJH 手柄在屏幕上的小方块（以角 / 边中点为中心、边长 nHandlePx）
QRect uiHandleRect(const QRect& rcScreen, UiHandle eHandle, int nHandlePx);
// 20261019 ZJH 点在哪个手柄上（四角先于四边：角上的方块与边上的挨着时角优先）；都不在返回 None
UiHandle uiHandleAt(const QRect& rcScreen, const QPoint& pt, int nHandlePx);

// 20261019 ZJH 拖手柄改大小：手柄管的那几条边挪 ptDelta（设计像素），挪过的边吸网格（nGrid ≤ 1 不吸），不出工作区，宽高不小于 szMin
// （小于下限时动的那条边让步；动的边已顶到工作区边上还不够，就推另一条边——旧文件里可能有比下限还小的控件贴着边）
QRect uiResizeRect(const QRect& rcStart, UiHandle eHandle, const QPoint& ptDelta, const QSize& szMin, const QSize& szView, int nGrid);

// 20261019 ZJH 一群选中的控件一起挪（R9）：nPrimary 那一个的左上角挪 ptDelta 再吸网格，其余跟着挪同样的量（相对位置不变）——画布拖动时传的是鼠标抓着的那个，
// 方向键传主控件（最后选中的）且不吸（评审 C-18 更正原「主控件吸网格」）；
// 整群的外接框不出工作区（顶到边就整群停下）。nGrid ≤ 1 不吸（方向键按像素挪）。nPrimary 越界原样返回
QVector<QRect> uiMoveGroup(const QVector<QRect>& vecStart, int nPrimary, const QPoint& ptDelta, const QSize& szView, int nGrid);

// 20261019 ZJH 遮挡比例（R2）：第 nIdx 个控件被排在它后面（即画在它上面）的那些控件合起来盖住的面积占它自己面积的比例（0..1）。越界或零面积返回 0
double uiCoveredFraction(const QVector<QRect>& vecRects, int nIdx);

// 20261109 ZJH G1（用户 11-09「界面这个和生产主界面显示不一致」）：设计页工位画面骨架里的一格——矩形（骨架部件坐标）+ 标题条上写的那句
struct UiGridCell {
    QRectF  rc;         // 20261109 ZJH 这一格在骨架里的矩形
    QString strTitle;   // 20261109 ZJH 标题条上那句（空 = 没有，调用方写种类名）
};
// 20261109 ZJH G1：工位画面骨架怎么分格——lstTitles 是生产网格每一格的标题（网格顺序、跨页全部，见 RunWindow::gridTileTitles）。
// 格数、行列都照生产 StationGrid 的第一页：一页最多 kStationsPerPage（9）格、只画第一页那几格，行列 = gridShape(格数)，按行先后铺满 rc 等分；
// 标题表空 = 画一格空标题（没有工位时也认得出这块是工位画面）
QVector<UiGridCell> uiStationGridCells(const QStringList& lstTitles, const QRectF& rc);

}
