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

// ============================================================================
// 20261110 ZJH S1–S3 设计页易用性（用户 11-10「界面没有对齐，纯拖动不方便」；设计 docs/superpowers/specs/2026-11-10-quartz-ui-designer-snap-design.md）
// ============================================================================

// 20261110 ZJH 相邻两块控件之间的标准缝（设计像素）。出处：旧 12 × 8 格布局换算成像素视图时相邻两块各缩 2 px（UiDoc.cpp 的 kLegacyInset，
// 那里有 static_assert 钉住两者相等），出厂布局里就是 198 → 202、598 → 602 这样的 4 px；贴工作区四边的不留缝
inline constexpr int kUiPanelGap = 4;
// 20261110 ZJH 贴边阈值的两个下限：至少这么多设计像素；工作区缩小显示时换算到屏幕上也不少于这么多屏幕像素（缩到 50% 时 8 设计像素只剩 4 屏幕像素，手抖一下就脱开）
inline constexpr int kUiSnapDesignPx = 8;
inline constexpr int kUiSnapScreenPx = 6;   // 20261110 ZJH 屏幕像素下限
// 20261110 ZJH 此刻的贴边阈值（设计像素）= max(8, ⌈6 / 缩放⌉)；缩放非法（≤ 0）按 8
int uiSnapThreshold(double dScale);

// 20261110 ZJH 一条贴边参考线（设计坐标）：竖线 x = nPos、从 y = nFrom 到 nTo；横线 y = nPos、从 x = nFrom 到 nTo。贯穿被挪的那块与被参照的那块
struct UiSnapGuide {
    bool bVertical = true;   // 20261110 ZJH 真 = 竖线（左右边贴上了），假 = 横线
    int  nPos = 0;           // 20261110 ZJH 线的位置（竖线是 x，横线是 y）
    int  nFrom = 0;          // 20261110 ZJH 线的起点（竖线是 y，横线是 x）
    int  nTo = 0;            // 20261110 ZJH 线的终点
    bool operator==(const UiSnapGuide& o) const { return bVertical == o.bVertical && nPos == o.nPos && nFrom == o.nFrom && nTo == o.nTo; }   // 20261110 ZJH 逐字段相等（用例比）
};

// 20261110 ZJH S1 整群挪 + 贴边。先照 uiMoveGroup 挪（不出工作区），再看被挪的边离别的控件的边 / 工作区四边够不够近（≤ nThreshold）：
//   - 拿来比的边：抓着的那个（nPrimary）的四条边 + 整群外接框的四条边（单个时两者相同）；群内控件不当参照物（vecOthers 只给没在挪的）；
//   - 吸到哪：工作区四边（平齐不留缝）；别的控件的同向边（左对左、右对右、上对上、下对下）；与它在另一个方向上有重叠（真的挨着）时吸成标准缝
//     （我的左边 = 它的右边 + nGap，我的右边 = 它的左边 − nGap）；没有重叠时也认「左对右平齐」（我的左边 = 它的右边那条线）；
//   - 横竖各算各的，同一方向取挪得最少的那个；一样近时先后：工作区边 > 标准缝 > 同向对齐 > 平齐；贴上之后整群仍要在工作区里，否则这个候选作废；
//   - 贴边优先于网格：贴上了的那个方向不再吸网格，没贴上的方向照 nGrid 吸（同 uiMoveGroup）。
// nThreshold ≤ 0 = 不贴边（按住 Alt），结果与 uiMoveGroup 完全相同。pGuides 非空时写出这一次贴上的参考线（没贴上是空表）
QVector<QRect> uiMoveGroupSnapped(const QVector<QRect>& vecStart, int nPrimary, const QPoint& ptDelta, const QSize& szView, int nGrid,
                                  const QVector<QRect>& vecOthers, int nThreshold, int nGap, QVector<UiSnapGuide>* pGuides = nullptr);

// 20261110 ZJH S1 拖手柄改大小 + 贴边：手柄管的那几条边照上面同一套规则吸（只挪那条边，对边不动）；吸上之后不出工作区、宽高不小于 szMin，否则候选作废；
// 没贴上的方向照 uiResizeRect 吸网格。nThreshold ≤ 0 结果与 uiResizeRect 完全相同
QRect uiResizeRectSnapped(const QRect& rcStart, UiHandle eHandle, const QPoint& ptDelta, const QSize& szMin, const QSize& szView, int nGrid,
                          const QVector<QRect>& vecOthers, int nThreshold, int nGap, QVector<UiSnapGuide>* pGuides = nullptr);

// 20261110 ZJH S2 对齐菜单补的四项。等宽 / 等高：以 nPrimary（最后选中的）为准，其余的左上角不动只改宽 / 高（至少两个）；
// 横向 / 纵向等距：按中心先后排，两端的不动，中间的大小不变、挪到相邻两块之间的间隔都相等（至少三个；间隔除不尽时逐个四舍五入，不累积误差）。
// 个数不够 / nPrimary 越界原样返回。结果可能出工作区、可能小于最小尺寸，调用方（会话）再收
enum class UiArrange { SameWidth, SameHeight, HSpace, VSpace };
QVector<QRect> uiArrangeRects(const QVector<QRect>& vecRects, int nPrimary, UiArrange eArrange);

// 20261110 ZJH S3 一键整理（确定性、幂等：整理两次 == 整理一次）。横竖各做一遍、做到不再变为止，每个方向三步：
//   ① 贴边：左 / 上边离工作区左 / 上缘 ≤ nThreshold 的贴上去，右 / 下边离右 / 下缘 ≤ nThreshold 的贴上去；
//   ② 拉齐：同向的边（全部左边一组、全部右边一组……）里相差 ≤ nThreshold 的归成一条线——取已经贴着工作区边的那个值，
//      其次取已经与对面的边成标准缝的，再次取占的边最多的，还一样时左 / 上边取小的、右 / 下边取大的；
//   ③ 收缝：一条右（下）边线与一条左（上）边线上有真的挨着的两块（另一个方向有重叠）、两线相距在「标准缝 ± nThreshold」之内而不等于标准缝
//      （小缝、大一点的缝、小重叠）——把左（上）边那条线整条挪到「右（下）边线 + nGap」。
// 每一步只挪边、不挪整块，所以谁在谁左边 / 上面不变；挪了之后有哪一块会小于它的下限（vecMin 对应项与它原来的尺寸里小的那个）就整条线不动。
// vecMin 比 vecRects 短的按 1 × 1 补。没有可整理的原样返回
QVector<QRect> uiTidyRects(const QVector<QRect>& vecRects, const QVector<QSize>& vecMin, const QSize& szView, int nThreshold, int nGap);


}
