#include "ViewGeometry.h"
#include "ModelBox.h"   // 20261109 ZJH R1：rect2 规格配老四键值（匹配模型框的老配方）时换成同一个框、转角 0
#include "Theme.h"   // 20260907 ZJH U1-a Task 4：overlayColorName 改按令牌返回颜色串，见该函数注释
#include <HalconCpp.h>   // 20260907 ZJH 修复轮 1 Important 3：ViewGeometry.h 只前置声明 HTuple，完整定义
                         // （Append/Length/operator[]/.D() 这些成员）只有本 .cpp 真正用到，包含范围收在这里
#include <algorithm>
#include <cmath>   // 20260907 ZJH SM Task 6：regularPolygonRoi 用 std::cos/std::sin 算正多边形顶点
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {
namespace {
// 20260904 ZJH 可视矩形的尺寸上下限：小于 1 像素就只剩噪点且鼠标再也退不出来；大于 8 倍图幅纯属浪费
constexpr double kMinExtent = 1.0;
constexpr double kMaxScale = 8.0;  // 20261031 ZJH 可视矩形最多是图幅的 8 倍
}

// 20261031 ZJH 适配：整幅图放进视图并居中，保持像素不变形
ViewRect fitRect(int nImgW, int nImgH, int nViewW, int nViewH) {
    ViewRect part;  // 20261031 ZJH 缺省全 0，入参非法时原样交回
    if (nImgW <= 0 || nImgH <= 0 || nViewW <= 0 || nViewH <= 0) return part;  // 20261031 ZJH 图或视图尺寸非法：不算
    const double dImgW = nImgW - 1.0, dImgH = nImgH - 1.0;                    // 20261031 ZJH 含端点坐标：最后一个像素的行列号
    const double dViewAspect = static_cast<double>(nViewW) / static_cast<double>(nViewH);  // 20261031 ZJH 视图宽高比
    const double dImgAspect = (dImgW + 1.0) / (dImgH + 1.0);                  // 20261031 ZJH 图像宽高比（按像素个数算）
    if (dImgAspect > dViewAspect) {  // 20261031 ZJH 图更宽：列方向贴满，行方向补足
        // 20260904 ZJH 图比视图宽：以宽为准，行方向按视图宽高比补足并居中
        part.dCol1 = 0.0; part.dCol2 = dImgW;
        const double dH = dImgW / dViewAspect;  // 20261031 ZJH 按视图宽高比算出要显示的行跨度
        const double dCenter = dImgH / 2.0;     // 20261031 ZJH 图像行方向的中心
        part.dRow1 = dCenter - dH / 2.0; part.dRow2 = dCenter + dH / 2.0;  // 20261031 ZJH 行方向以图像中心为中心张开
    } else {  // 20261031 ZJH 图更高（或一样）：行方向贴满，列方向补足
        part.dRow1 = 0.0; part.dRow2 = dImgH;   // 20261031 ZJH 行方向贴满整幅图
        const double dW = dImgH * dViewAspect;  // 20261031 ZJH 按视图宽高比算出要显示的列跨度
        const double dCenter = dImgW / 2.0;     // 20261031 ZJH 图像列方向的中心
        part.dCol1 = dCenter - dW / 2.0; part.dCol2 = dCenter + dW / 2.0;  // 20261031 ZJH 列方向以图像中心为中心张开
    }
    return part;  // 20261031 ZJH 交回适配后的可视矩形
}

// 20261031 ZJH 控件尺寸变化时按新宽高比重算可视矩形，保住缩放级别与中心
ViewRect resizeRect(const ViewRect& part, int nOldW, int nOldH, int nNewW, int nNewH) {
    // 20260908 ZJH 用户实测：编辑器预览拉高后图像成椭圆——旧矩形原样喂给 set_part，HALCON 按窗口把它硬拉满。
    // 这里取旧矩形的缩放级别（横向 width/oldW；fit/zoom/pan 产出的矩形两向等比，取一向即可）与中心，按新尺寸
    // 重新张开矩形：新矩形宽高比 == 新控件宽高比，图不变形；缩放级别与中心都不变，用户放大看的细节不会被偷偷复位
    if (nOldW <= 0 || nOldH <= 0 || nNewW <= 0 || nNewH <= 0) return part;
    const double dScale = part.width() / nOldW;  // 20261031 ZJH 每个控件像素对应多少图像像素
    const double dCenterRow = (part.dRow1 + part.dRow2) / 2.0;  // 20261031 ZJH 旧矩形的行中心
    const double dCenterCol = (part.dCol1 + part.dCol2) / 2.0;  // 20261031 ZJH 旧矩形的列中心
    const double dHalfH = nNewH * dScale / 2.0;                 // 20261031 ZJH 新尺寸下的行半跨度
    const double dHalfW = nNewW * dScale / 2.0;                 // 20261031 ZJH 新尺寸下的列半跨度
    ViewRect r;  // 20261031 ZJH 新的可视矩形
    r.dRow1 = dCenterRow - dHalfH; r.dRow2 = dCenterRow + dHalfH;  // 20261031 ZJH 行方向围绕原中心张开
    r.dCol1 = dCenterCol - dHalfW; r.dCol2 = dCenterCol + dHalfW;  // 20261031 ZJH 列方向围绕原中心张开
    return r;    // 20261031 ZJH 交回新矩形
}

// 20261031 ZJH 以图像点为锚缩放：系数小于 1 放大，锚点在矩形里的相对位置不变
ViewRect zoomRect(const ViewRect& part, double dFactor, double dAnchorRow, double dAnchorCol, int nImgW, int nImgH) {
    const double dH = part.height(), dW = part.width();  // 20261031 ZJH 当前可视矩形的高、宽
    if (dH <= 0.0 || dW <= 0.0 || dFactor <= 0.0) return part;  // 20261031 ZJH 矩形退化或系数非法：不缩放
    double dNewH = dH * dFactor, dNewW = dW * dFactor;          // 20261031 ZJH 按系数缩放后的高、宽
    const double dMaxH = std::max(1.0, nImgH * kMaxScale), dMaxW = std::max(1.0, nImgW * kMaxScale);  // 20261031 ZJH 高宽上限：图幅的 8 倍，至少 1 像素
    // 20260904 ZJH 两个方向同比例夹紧，避免夹了一边把宽高比弄歪
    const double dClamp = std::min({1.0, dMaxH / dNewH, dMaxW / dNewW});
    dNewH *= dClamp; dNewW *= dClamp;  // 20261031 ZJH 夹到上限以内
    const double dGrow = std::max({1.0, kMinExtent / dNewH, kMinExtent / dNewW});  // 20261031 ZJH 不足 1 像素时等比放大的倍数
    dNewH *= dGrow; dNewW *= dGrow;    // 20261031 ZJH 夹到下限以上
    // 20260904 ZJH 锚点相对位置守恒：新矩形的起点 = 锚点 - 锚点原来的相对位置 × 新尺寸
    const double dFracRow = (dAnchorRow - part.dRow1) / dH;
    const double dFracCol = (dAnchorCol - part.dCol1) / dW;  // 20261031 ZJH 锚点在列方向的相对位置
    ViewRect out;  // 20261031 ZJH 缩放后的可视矩形
    out.dRow1 = dAnchorRow - dFracRow * dNewH;               // 20261031 ZJH 行起点：锚点减去相对位置乘新高
    out.dCol1 = dAnchorCol - dFracCol * dNewW;               // 20261031 ZJH 列起点：锚点减去相对位置乘新宽
    out.dRow2 = out.dRow1 + dNewH;  // 20261031 ZJH 行终点
    out.dCol2 = out.dCol1 + dNewW;  // 20261031 ZJH 列终点
    return out;                     // 20261031 ZJH 交回缩放后的矩形
}

// 20261031 ZJH 平移：整体挪动，再把中心夹回图像范围内
ViewRect panRect(const ViewRect& part, double dDeltaRow, double dDeltaCol, int nImgW, int nImgH) {
    ViewRect out{part.dRow1 + dDeltaRow, part.dCol1 + dDeltaCol, part.dRow2 + dDeltaRow, part.dCol2 + dDeltaCol};  // 20261031 ZJH 四个角同时平移
    // 20260904 ZJH 兜底：把可视矩形的中心夹在图像范围 [0,nImgW]x[0,nImgH] 内——中心落在图像内部时，
    // 矩形自身宽/高至少有一半仍与图像重叠（中心到图像最近边的距离 <= 图像半跨度，而矩形半跨度盖住这段距离），
    // 免得一甩就把图甩没了找不回来。原先夹的是「中心不超出图像外一整幅」，边界太松：矩形可以整个飘到图像外面
    const double dCenterRow = (out.dRow1 + out.dRow2) / 2.0, dCenterCol = (out.dCol1 + out.dCol2) / 2.0;
    const double dFixRow = std::clamp(dCenterRow, 0.0, static_cast<double>(nImgH)) - dCenterRow;  // 20261031 ZJH 行中心夹进图像后要补的偏移
    const double dFixCol = std::clamp(dCenterCol, 0.0, static_cast<double>(nImgW)) - dCenterCol;  // 20261031 ZJH 列中心夹进图像后要补的偏移
    out.dRow1 += dFixRow; out.dRow2 += dFixRow;  // 20261031 ZJH 行方向整体补回
    out.dCol1 += dFixCol; out.dCol2 += dFixCol;  // 20261031 ZJH 列方向整体补回
    return out;  // 20261031 ZJH 交回平移后的矩形
}

// 20261031 ZJH 控件像素坐标换算成图像坐标，两向各自线性映射
void widgetToImage(const ViewRect& part, int nViewW, int nViewH, int nX, int nY, double* pRow, double* pCol) {
    if (pRow) *pRow = nViewH > 0 ? part.dRow1 + part.height() * (static_cast<double>(nY) / static_cast<double>(nViewH)) : part.dRow1;  // 20261031 ZJH 行：按纵向比例落进可视矩形，控件高非法时取起点
    if (pCol) *pCol = nViewW > 0 ? part.dCol1 + part.width() * (static_cast<double>(nX) / static_cast<double>(nViewW)) : part.dCol1;   // 20261031 ZJH 列：按横向比例落进可视矩形，控件宽非法时取起点
}

// 20260913 ZJH H1 P2：widgetToImage 的**精确逆变换**。叠加层要把算子给的图像坐标画到屏幕上，走的就是这条。
// 为什么非要成对写在一起：两个方向各自推一遍公式，是"画出来的框比实际位置偏半个像素"这类问题的经典来源
// （一边用 dCol1 + w·x/W、另一边写成 (x−dCol1)·W/(w−1) 之类），放在一起并有往返用例钉住，谁也改不歪。
// 出参是 double 而不是 int：叠加图元本来就是亚像素坐标，取整要留给最后画的那一刻（QPainter 收 double）
void imageToWidget(const ViewRect& part, int nViewW, int nViewH, double dRow, double dCol, double* pX, double* pY) {
    if (pX) *pX = part.width() > 0.0 ? (dCol - part.dCol1) / part.width() * static_cast<double>(nViewW) : 0.0;  // 20261031 ZJH 列换成控件横坐标，矩形退化时取 0
    if (pY) *pY = part.height() > 0.0 ? (dRow - part.dRow1) / part.height() * static_cast<double>(nViewH) : 0.0;  // 20261031 ZJH 行换成控件纵坐标，矩形退化时取 0
}

// ---------------------------------------------------------------------------
// 20260921 ZJH 整数倍缩放吸附（设计理由见头文件那段注释）
namespace {
// 20260921 ZJH 放大封顶 32 倍：再往上一个图像像素占满大半个屏幕，已无实用意义。
// 缩小封底 1/64：本项目最大是 150 MP 级的图，1/64 足够把它放进任何一个预览窗
constexpr double kMaxZoom   = 32.0;
constexpr double kMaxShrink = 64.0;  // 20261031 ZJH 缩小最多到 1/64
// 20260921 ZJH 取整前的容差：2.9999999997 这种浮点误差不该被 floor 砍成 2
constexpr double kZoomEps = 1e-9;

// 20260921 ZJH 把范围起点对齐到 1/倍率 的格子。
// 为什么非对齐不可：倍率就算是精确的 2，若起点落在半个图像像素上，像素边界就落在半个屏幕像素上，
// 取整后相邻块一个 2 宽一个 3 宽——倍率对了、块仍然不匀。对齐之后边界落在整数屏幕像素上
double alignStart(double dStart, double dZoom) {
    if (!(dZoom > 0.0)) return dStart;                 // 20261031 ZJH 倍率非法：不对齐
    return std::floor(dStart * dZoom + 0.5) / dZoom;   // 四舍五入到最近的格
}
}

// 20261031 ZJH 当前倍率：每个图像像素占几个屏幕像素（按宽算）
double zoomOf(const ViewRect& part, int nViewW) {
    const double dSpan = part.width() + 1.0;   // 含端点 → 像素数 = 跨度 + 1
    if (nViewW <= 0 || !(dSpan > 0.0)) return 1.0;  // 20261031 ZJH 视图宽或跨度非法：按 1 比 1
    return static_cast<double>(nViewW) / dSpan;     // 20261031 ZJH 控件宽除以图像像素数
}

// 20261031 ZJH 把任意倍率吸附到整数倍（放大）或 1/n（缩小）
double snapZoom(double dZoom) {
    if (!(dZoom > 0.0)) return 1.0;   // 0 / 负数 / NaN 一律回 1:1（!(x>0) 连 NaN 一起拦住）
    if (dZoom >= 1.0) return std::min(kMaxZoom, std::floor(dZoom + kZoomEps));  // 20261031 ZJH 大于等于 1：向下取整，封顶 32 倍
    // < 1：取 1/n，n = ceil(1/z)，即"每 n 个图像像素取 1 个"里仍放得下的最小 n
    const double dN = std::min(kMaxShrink, std::ceil(1.0 / dZoom - kZoomEps));
    return 1.0 / std::max(1.0, dN);  // 20261031 ZJH 交回 1/n，n 至少为 1
}

// 20261031 ZJH 按一档放大或缩小：放大档 1、2、3… 缩小档 1/2、1/3…
double stepZoom(double dZoom, bool bIn) {
    const double dCur = snapZoom(dZoom);   // 先吸附再走档
    if (dCur >= 1.0) {                     // 20261031 ZJH 当前是整数倍
        if (bIn) return std::min(kMaxZoom, dCur + 1.0);  // 20261031 ZJH 放大：加一档，封顶 32 倍
        return dCur > 1.0 ? dCur - 1.0 : 0.5;   // 1 再缩就是 1/2
    }
    const double dN = std::round(1.0 / dCur);   // 当前是 1/n
    if (bIn) return dN <= 2.0 ? 1.0 : 1.0 / (dN - 1.0);  // 20261031 ZJH 放大：1/2 回到 1，否则 1/(n-1)
    return 1.0 / std::min(kMaxShrink, dN + 1.0);         // 20261031 ZJH 缩小：1/(n+1)，封底 1/64
}

// 20261031 ZJH 按指定倍率与中心张开可视矩形，起点对齐到像素格
ViewRect rectAtZoom(double dZoom, double dCenterRow, double dCenterCol, int nViewW, int nViewH) {
    ViewRect part;  // 20261031 ZJH 缺省全 0，入参非法时原样交回
    if (nViewW <= 0 || nViewH <= 0 || !(dZoom > 0.0)) return part;  // 20261031 ZJH 视图尺寸或倍率非法：不算
    const double dW = nViewW / dZoom, dH = nViewH / dZoom;          // 视野尺寸（图像像素）
    // 20260921 ZJH 对齐的必须是**像素边界**，不是范围起点。
    // 第一版我对齐了范围起点（= 首像素的中心减 0.5），结果奇数倍率下出岔子：
    // 像素 k 的左边界在屏幕上落在 (k - 0.5 - 起点)·倍率，倍率为 3 时这是个半整数，
    // 取整时两边摇摆，块又变成 2/3/3/2 这样不匀。
    // 改成对齐 dCol1（首像素中心）本身：于是边界 = (k - dCol1)·倍率，
    // dCol1·倍率 是整数、k·倍率 也是整数（整数倍率时），边界就落在整数屏幕像素上。
    // 缩小档（1/n）同理：把 dCol1 对齐到 n 个图像像素的格子，每个屏幕像素就正好吃满 n 个图像像素
    const double dStartCol = alignStart(dCenterCol + 1.0 - dW / 2.0, dZoom) - 0.5;
    const double dStartRow = alignStart(dCenterRow + 1.0 - dH / 2.0, dZoom) - 0.5;  // 20261031 ZJH 行方向同样对齐
    // 连续范围 [start, start+dW) 换成含端点的像素坐标：首像素中心 = start + 0.5、末像素中心 = start + dW - 0.5，
    // 于是 col2 - col1 + 1 == dW，交给 set_part 之后 HALCON 算出的倍率 == dZoom，是精确整数倍
    part.dCol1 = dStartCol + 0.5;  part.dCol2 = dStartCol + dW - 0.5;
    part.dRow1 = dStartRow + 0.5;  part.dRow2 = dStartRow + dH - 0.5;  // 20261031 ZJH 行方向同理
    return part;  // 20261031 ZJH 交回可视矩形
}

// 20261031 ZJH 把可视矩形吸附到最近的整数倍档位，中心不变
ViewRect snapRect(const ViewRect& part, int nViewW, int nViewH) {
    if (nViewW <= 0 || nViewH <= 0) return part;  // 20261031 ZJH 视图尺寸非法：原样交回
    const double dZoom = snapZoom(zoomOf(part, nViewW));  // 20261031 ZJH 读出当前倍率并吸附到档位
    const double dCenterRow = (part.dRow1 + part.dRow2) / 2.0;  // 20261031 ZJH 原矩形的行中心
    const double dCenterCol = (part.dCol1 + part.dCol2) / 2.0;  // 20261031 ZJH 原矩形的列中心
    return rectAtZoom(dZoom, dCenterRow, dCenterCol, nViewW, nViewH);  // 20261031 ZJH 按档位重新张开
}

// 20260930 ZJH 见头文件。
// 旧算法（原先写在 HalconView::resizeEvent）是 resizeRect 按**逻辑**像素张开、再 snapRect 按**物理**像素重新定档，两处口径对不上：
// resizeRect 拿跨度 width() 当像素数（没 +1），zoomOf 用 width()+1；再叠上 150% 下 qRound(逻辑 × 1.5) 的半像素取整。
// 结果倍率被算成 n + 百万分之几，而 snapZoom 的 ceil 容差只有 1e-9——宽度一变窄就进位成 1/(n+1)，变宽又进不回去。
// 调机态运行时顶栏提示忽长忽短，中央列宽度来回变，图就一档一档往下缩（用户 09-30 实测 1/9 → 1/18）。
// 新算法不再「重新定档」：倍率直接从旧物理宽读回来——part 本来就是按那个物理宽由 rectAtZoom 摆出来的，读回来就是精确档位。
// 位置也不再「按中心重新对齐」：rectAtZoom 每次把起点四舍五入到格子（还带半个图像像素的偏置），宽度来回拉 24 次中心就漂出去 6–9 个屏幕像素。
// 改成以「视图正中那一列 / 一行屏幕像素」对应的图像位置为锚点：它在格子上、跨 resize 不变，新起点 = 锚点 − 新尺寸一半（取整到屏幕像素）× 每屏幕像素的图像像素数。
// 于是起点永远在格子上（像素块均匀），宽度回到原值时矩形精确回到原样，误差不累积
ViewRect resizeSnapped(const ViewRect& part, int nOldW, int nOldH, int nNewW, int nNewH, double dDpr) {
    const int nNewDevW = qRound(nNewW * dDpr);   // 新的物理宽（同 HalconView::deviceExtent 的取整）
    const int nNewDevH = qRound(nNewH * dDpr);   // 新的物理高
    if (nNewDevW <= 0 || nNewDevH <= 0) return part;   // 新尺寸非法：什么都不动，等下一次有效尺寸
    // 旧尺寸非法（首次 resize 的 oldSize 为 -1）：无从读回旧倍率，按新尺寸就地吸附一次（与旧算法在这一支的结果相同）
    if (nOldW <= 0 || nOldH <= 0) return snapRect(part, nNewDevW, nNewDevH);
    const int nOldDevW = qRound(nOldW * dDpr);                    // 这个矩形当初是按这个物理宽摆的
    const int nOldDevH = qRound(nOldH * dDpr);                    // 与物理高
    const double dZoom = snapZoom(zoomOf(part, nOldDevW));        // 读回档位（精确值，snapZoom 只是兜住历史状态里的非档位倍率）
    const double dStep = 1.0 / dZoom;                             // 每个屏幕像素对应的图像像素数
    // 锚点：旧视图第 floor(宽/2) 列、第 floor(高/2) 行屏幕像素的首像素中心（起点在格子上 + 整数个格 → 仍在格子上）
    const double dAnchorCol = part.dCol1 + dStep * std::floor(nOldDevW / 2.0);
    const double dAnchorRow = part.dRow1 + dStep * std::floor(nOldDevH / 2.0);  // 20261031 ZJH 行方向锚点
    ViewRect r;  // 20261031 ZJH 新的可视矩形
    r.dCol1 = dAnchorCol - dStep * std::floor(nNewDevW / 2.0);    // 新视图的同一列屏幕像素仍对着锚点
    r.dRow1 = dAnchorRow - dStep * std::floor(nNewDevH / 2.0);    // 20261031 ZJH 行方向同理
    r.dCol2 = r.dCol1 + nNewDevW * dStep - 1.0;                   // 含端点：width() + 1 == 物理宽 × 步长 → zoomOf 读出的正是 dZoom
    r.dRow2 = r.dRow1 + nNewDevH * dStep - 1.0;                   // 20261031 ZJH 行方向同理
    return r;  // 20261031 ZJH 交回新矩形
}
// ---------------------------------------------------------------------------

// 20260913 ZJH H1 P2：语义色 → QColor。与上面 overlayColorName 同一份令牌、同一套语义，只是给 QPainter 用
// （那条给 HALCON 的 SetColor 用，只能收字符串）。两者都从 Theme::instance().tokens() 取，不会分叉
QColor overlayQColor(abi::OverlayColor color) {
    const ThemeTokens& t = Theme::instance().tokens();       // 20261031 ZJH 颜色取主题令牌
    switch (color) {  // 20261031 ZJH 按语义色挑令牌
    // 20261028 ZJH P3-f（审核 V3）：改取叠加专用令牌——原来用判定块的填充色（暗绿 #0F7A3A / 暗红），压在中灰零件上只有 1.38 / 1.94
    case abi::OverlayColor::Ok: return t.colorOverlayOk;     // 20261028 ZJH 合格：亮绿
    case abi::OverlayColor::Ng: return t.colorOverlayNg;     // 20261028 ZJH 不合格：亮红
    case abi::OverlayColor::Info: break;                     // 20261028 ZJH 参考信息：亮青
    }
    return t.colorOverlayInfo;   // 20261028 ZJH 参考信息（及兜底）：叠加亮青
}

QColor overlayHaloColor() { return Theme::instance().tokens().colorOverlayHalo; }   // 20261028 ZJH P3-f：衬边
QColor overlayEditColor() { return Theme::instance().tokens().colorOverlayEdit; }   // 20261028 ZJH P3-f：编辑图形

// 20261028 ZJH 本色线宽（规则见头文件）
double overlayLineWidth(abi::OverlayColor color) {
    return color == abi::OverlayColor::Ng ? 3.0 : 2.0;   // 20261028 ZJH P3-f：NG 粗一档
}

// 20261028 ZJH 逻辑像素换物理像素（规则见头文件）；缩放比非法按 1 倍
int overlayLinePx(double dLogical, double dDpr) {
    return std::max(1, static_cast<int>(std::lround(dLogical * (dDpr > 0.0 ? dDpr : 1.0))));   // 20261028 ZJH 150% 屏上 2 → 3 物理像素
}

// 20261028 ZJH 叠加文字字号（规则见头文件）；至少 8 物理像素
int overlayFontPx(double dDpr) {
    return std::max(8, static_cast<int>(std::lround(13.0 * (dDpr > 0.0 ? dDpr : 1.0))));   // 20261028 ZJH 13 逻辑像素（正文略大）
}

// 20261028 ZJH HALCON set_font 串（规则见头文件）
QString overlayHalconFont(double dDpr) {
    return QStringLiteral("Microsoft YaHei UI-Normal-%1").arg(overlayFontPx(dDpr));   // 20261028 ZJH 中英都能显示
}

QColor overlayLabelBacking() {  // 20261031 ZJH 叠加文字底衬色，GL 与 HALCON 两个引擎共用
    // 20261004 ZJH 230/255 ≈ 90% 黑：压在浅色留白带（#DAE0E6）上合成约 #151617，判定色字回到 3.3:1 以上；
    // 仍留一点透明，底下的零件隐约看得见（原来 170 是为了这个，但浅底上读不出字）
    // 20261028 ZJH P3-z 复核设计 §6「底框 78% 黑」：试算过 alpha 199——压在白图上合成约 #383838，NG 叠加字 #FF3B3B 只剩 3.3:1
    //（浅色留白带上 3.7:1），TestThemeContrast「GL 标签 NG 字压底衬 ≥ 4.5」会红；留 230（白图上 5.0:1），没有照设计改，交主会话裁定
    return QColor(0, 0, 0, 230);  // 20261031 ZJH 九成不透明的黑
}

// 20261028 ZJH HALCON disp_text 底框色（规则见头文件）
QByteArray overlayHalconBoxColor() {
    // 20261028 ZJH P3-z：'#rrggbb' + 两位小写十六进制 alpha（HALCON 的 box_color 认这种写法），与 GL 引擎同一个底衬
    const QColor colorBacking = overlayLabelBacking();   // 20261028 ZJH 两个引擎共用的底衬
    return (colorBacking.name() + QStringLiteral("%1").arg(colorBacking.alpha(), 2, 16, QLatin1Char('0'))).toLatin1();   // 20261028 ZJH 交回 '#000000e6' 这种串
}

const char* overlayColorName(abi::OverlayColor color) {  // 20261031 ZJH 语义色换成 HALCON 认的颜色串，指针在下次同色调用前有效
    // 20260907 ZJH U1-a Task 4 主题接线：语义色不再写死 HALCON 颜色名（green/red/cyan），改按当前令牌算——
    // 令牌是 QColor，HALCON SetColor 认的是字符串；签名必须保持 const char*（调用点 HalconView::drawOverlays
    // 直接把返回值转给 HWindow::SetColor 的 const char* 重载，且这是 doctest 用例已经钉住的公开签名，改了要
    // 同步改调用点与用例——不改签名是本任务的既定约束）。这就要求返回的指针在函数返回后仍然有效：用
    // 函数局部 static QByteArray 当缓冲区，每次调用原地覆盖再返回 constData()。本类/本函数只在主线程用
    // （HalconView 类头注释：整个界面线程之外不碰这些类型），不存在多线程同时改写这个 static 缓冲区的风险；
    // 唯一要注意的是调用方必须"拿到就立刻用掉"，不能存指针留到下一次调用之后再读——HalconView::drawOverlays
    // 的用法（SetColor(overlayColorName(...)) 单条语句内用完）正好满足这一点
    // 20260907 ZJH 评审修复轮 1 M5：原实现三个枚举值共用同一个 static QByteArray，靠"调用方拿到就立刻用掉、
    // 不跨调用存指针"这条纪律维持正确——核对过现有调用点（HalconView::drawOverlays 四处 SetColor(overlayColorName(...))、
    // TestViewGeometry.cpp 三条 CHECK 各自单条语句内用完返回值）确实都遵守了这条纪律，此刻没有触发可见 bug，
    // 但这是一个只靠"调用方自律"而不是"结构本身"保证正确性的脆弱写法：以后任何人写出
    // SetColor(overlayColorName(a))/…/SetColor(overlayColorName(b)) 之间插入别的取色逻辑，或者哪天要在同一
    // 表达式里同时取两种颜色（参数求值顺序 C++ 未规定先后），后一次调用都会原地覆盖同一块缓冲区，让前一次
    // 拿到的指针在真正被读之前就已经指向另一个颜色的字节。枚举值只有三个，改成一个枚举值配一个独立的
    // static QByteArray，从结构上彻底消除这类"共享单缓冲区"的隐患，不再依赖调用方多加小心；constData() 的
    // 生命周期约定（函数返回后仍有效，直到下一次调用同一枚举值）不变，签名也不变
    static QByteArray s_bufOk, s_bufNg, s_bufInfo;
    const ThemeTokens& t = Theme::instance().tokens();  // 20261031 ZJH 颜色取主题令牌
    switch (color) {  // 20261031 ZJH 按语义色挑令牌
    // 20261028 ZJH P3-f：叠加专用令牌（同 overlayQColor）
    case abi::OverlayColor::Ok:   s_bufOk = t.colorOverlayOk.name().toUtf8();     return s_bufOk.constData();   // 20261028 ZJH 合格：叠加亮绿（转成 HALCON 认的颜色串）
    case abi::OverlayColor::Ng:   s_bufNg = t.colorOverlayNg.name().toUtf8();     return s_bufNg.constData();   // 20261028 ZJH 不合格：叠加亮红
    case abi::OverlayColor::Info: s_bufInfo = t.colorOverlayInfo.name().toUtf8(); return s_bufInfo.constData();   // 20261028 ZJH 参考信息：叠加亮青
    }
    // 20260904 ZJH 三个 case 已覆盖全部枚举值，这一支纯粹堵 /W4 C4715（不用 switch 里的 default，保留"新增枚举值
    // 忘记加 case 时编译器照样警告"这条既有安全网——同原实现的既定写法，不因为本次改动而放弃这项检查）
    s_bufInfo = t.colorOverlayInfo.name().toUtf8();   // 20261028 ZJH 兜底同参考信息
    return s_bufInfo.constData();                     // 20261031 ZJH 返回参考信息色的颜色串
}

// 20261031 ZJH 叠加图元的数是否能画：只查这种图元会读到的字段
bool overlayDrawable(const abi::OverlayItem& item) {
    // 20260914 ZJH M0-T5（叠加防护）：判据只覆盖**本种图元真正会读到的字段**，理由见 ViewGeometry.h 的声明注释
    // （OverlayItem 是几种图元共用的一个结构，未参与的字段留着垃圾值很正常，一律要求全字段有限会误伤好图元）
    auto finite = [](double d) { return std::isfinite(d); };            // NaN 与 ±Inf 都返回假
    auto ptFinite = [&](const QPointF& pt) { return finite(pt.x()) && finite(pt.y()); };  // 20261031 ZJH 一个点的两个坐标都有限
    switch (item.kind) {  // 20261031 ZJH 按图元种类判
    case abi::OverlayKind::Polyline:  // 20261031 ZJH 折线
    case abi::OverlayKind::Rect:      // 20261031 ZJH 矩形
        // 20260914 ZJH 这两种都是拿 pts 当顶点画的：**任何一个**顶点坏掉整条就不画。不是只跳过坏点——
        // 少一个顶点的折线/矩形形状是错的，画出来会让操作员对着一条不存在的轮廓判断，比不画更糟
        for (const QPointF& pt : item.pts) {
            if (!ptFinite(pt)) return false;  // 20261031 ZJH 任一顶点坏掉：整条不画
        }
        return true;  // 20261031 ZJH 顶点全部有限：能画
    case abi::OverlayKind::Circle:            // 20261031 ZJH 圆
        // 20260914 ZJH 负半径与 NaN 同源（都是拟合失败算出来的垃圾数）；零半径保留，那是有意义的退化圆
        return finite(item.dRow) && finite(item.dCol) && finite(item.dRadius) && item.dRadius >= 0.0;
    case abi::OverlayKind::Text:              // 20261031 ZJH 文字
        // 20260914 ZJH 锚点两种来源：pts 非空取 pts[0]，否则取 dRow/dCol（两种写法算子侧都出现过，
        // GlImageView::paintOverlays 明文兼容）。判据跟着分岔，否则用字段写锚点的算子会因 pts 为空被误判
        return item.pts.isEmpty() ? (finite(item.dRow) && finite(item.dCol))
                                  : ptFinite(item.pts.first());
    }
    // 20260914 ZJH 四个 case 已覆盖全部枚举值，这一支堵 /W4 C4715（不用 default，保留"新增枚举值忘了加 case
    // 时编译器照样警告"这条安全网，同本文件 overlayColorName 的既定写法）。真走到这里说明是个本函数还不认识
    // 的新图元：返回真而不是假——本函数的职责是拦下**已知会出事**的数，不是给未知图元当准入审批
    return true;
}

// 20261031 ZJH ROI 参数规格里的形状名，没写就按轴平行矩形
QString roiShapeOf(const abi::ParamSpec& spec) {
    return spec.lstEnumText.isEmpty() ? QStringLiteral("rect1") : spec.lstEnumText.first();  // 20261031 ZJH 规格枚举表第一项就是形状名，空表按轴平行矩形
}

// 20261031 ZJH 按形状把 ROI 表换成 drawing object 的参数数组，缺键时报全部缺的键
bool roiToDrawingParams(const QString& strShape, const QVariantMap& roiIn, QVector<double>* pOut, QString* pErr) {
    // 20261109 ZJH R1：三种匹配的模型框规格改成 rect2，老配方的值还是 r1/c1/r2/c2——按 rect2 挂手柄时换成同一个框、转角 0
    //（ModelBox.h 的口径；只读不写：用户不动手柄就不会写回，老配方原样留着）。本来就是五键 / 别的形状原样
    const QVariantMap roi = (strShape == QStringLiteral("rect2")) ? abi::modelBoxAsRect2(roiIn) : roiIn;
    static const QVector<QPair<QString, QStringList>> s_vecShapes = {  // 20261031 ZJH 各形状的键名与顺序
        {QStringLiteral("rect1"),  {QStringLiteral("r1"), QStringLiteral("c1"), QStringLiteral("r2"), QStringLiteral("c2")}},  // 20261031 ZJH 轴平行矩形：左上行列、右下行列
        {QStringLiteral("rect2"),  {QStringLiteral("row"), QStringLiteral("col"), QStringLiteral("phi"), QStringLiteral("len1"), QStringLiteral("len2")}},
        {QStringLiteral("circle"), {QStringLiteral("row"), QStringLiteral("col"), QStringLiteral("radius")}},
        // 20260914 ZJH M1-T6：两种新形状。键序与 HALCON 的 drawing object / GenEllipse 参数序一致：
        //   ellipse → row, col, phi, ra, rb（长半轴沿 phi）；annulus → row, col, rIn, rOut（内径在前）。
        // 环没有对应的 drawing object，在图编辑用两个同心圆对象（HalconView），这张表只管键名与顺序
        {QStringLiteral("ellipse"), {QStringLiteral("row"), QStringLiteral("col"), QStringLiteral("phi"), QStringLiteral("ra"), QStringLiteral("rb")}},
        {QStringLiteral("annulus"), {QStringLiteral("row"), QStringLiteral("col"), QStringLiteral("rIn"), QStringLiteral("rOut")}},
    };
    for (const auto& [strName, lstKeys] : s_vecShapes) {  // 20261031 ZJH 逐个形状找
        if (strName != strShape) continue;                // 20261031 ZJH 不是这个形状：看下一个
        // 20260904 ZJH 先扫一遍收集所有缺的键再一起报，不要看到第一个缺的就退出——手写 ROI 一次性可能缺好几个键，
        // 只报第一个的话，改一个、重跑、又报下一个，来回好几轮才能改完；一次报全，一步到位
        QStringList lstMissing;
        for (const QString& strKey : lstKeys) { if (!roi.contains(strKey)) lstMissing.push_back(strKey); }  // 20261031 ZJH 逐个键查有没有
        if (!lstMissing.isEmpty()) {  // 20261031 ZJH 有缺键：报错
            if (pErr) *pErr = QCoreApplication::translate("quartz::ui::ViewGeometry", "ROI 缺键 %1（形状 %2）").arg(lstMissing.join(QStringLiteral(", ")), strShape);  // 20261031 ZJH 列出全部缺的键与形状
            return false;             // 20261031 ZJH 缺键：不换
        }
        QVector<double> vec;          // 20261031 ZJH 按键序取出的参数
        for (const QString& strKey : lstKeys) vec.push_back(roi.value(strKey).toDouble());  // 20261031 ZJH 按键序逐个取值
        if (pOut) *pOut = vec;        // 20261031 ZJH 写回调用方
        return true;                  // 20261031 ZJH 换成功
    }
    if (pErr) *pErr = QCoreApplication::translate("quartz::ui::ViewGeometry", "未知 ROI 形状：%1").arg(strShape);  // 20261031 ZJH 形状不认识：报错
    return false;                     // 20261031 ZJH 未知形状：不换
}

// 20261031 ZJH drawing object 的参数数组按形状换回 ROI 表，参数不够时交回空表
QVariantMap drawingParamsToRoi(const QString& strShape, const QVector<double>& params) {
    QVariantMap out;  // 20261031 ZJH 换出来的 ROI 表
    if (strShape == QStringLiteral("rect1") && params.size() >= 4) {  // 20261031 ZJH 轴平行矩形：要 4 个数
        out.insert(QStringLiteral("r1"), params[0]); out.insert(QStringLiteral("c1"), params[1]);  // 20261031 ZJH 左上角行列
        out.insert(QStringLiteral("r2"), params[2]); out.insert(QStringLiteral("c2"), params[3]);  // 20261031 ZJH 右下角行列
    } else if (strShape == QStringLiteral("rect2") && params.size() >= 5) {                        // 20261031 ZJH 旋转矩形：要 5 个数
        out.insert(QStringLiteral("row"), params[0]); out.insert(QStringLiteral("col"), params[1]);  // 20261031 ZJH 中心行列
        out.insert(QStringLiteral("phi"), params[2]); out.insert(QStringLiteral("len1"), params[3]); out.insert(QStringLiteral("len2"), params[4]);  // 20261031 ZJH 角度与两个半长
    } else if (strShape == QStringLiteral("circle") && params.size() >= 3) {  // 20261031 ZJH 圆：要 3 个数
        out.insert(QStringLiteral("row"), params[0]); out.insert(QStringLiteral("col"), params[1]); out.insert(QStringLiteral("radius"), params[2]);  // 20261031 ZJH 圆心行列与半径
    } else if (strShape == QStringLiteral("ellipse") && params.size() >= 5) {  // 20261031 ZJH 椭圆：要 5 个数
        out.insert(QStringLiteral("row"), params[0]); out.insert(QStringLiteral("col"), params[1]); out.insert(QStringLiteral("phi"), params[2]);     // 20261031 ZJH 中心行列与角度
        out.insert(QStringLiteral("ra"), params[3]); out.insert(QStringLiteral("rb"), params[4]);  // 20261031 ZJH 长短半轴
    } else if (strShape == QStringLiteral("annulus") && params.size() >= 4) {                      // 20261031 ZJH 圆环：要 4 个数
        // 20260914 ZJH 环：内径必须小于外径。两圆各自可拖，用户完全可能把内圆拖得比外圆还大——
        // 那不是一个环，返回空表让调用方按"取消"处理（HalconView 对空表的既定口径），而不是写进方案
        if (!(params[2] < params[3])) return out;
        out.insert(QStringLiteral("row"), params[0]); out.insert(QStringLiteral("col"), params[1]);  // 20261031 ZJH 中心行列
        out.insert(QStringLiteral("rIn"), params[2]); out.insert(QStringLiteral("rOut"), params[3]);  // 20261031 ZJH 内外半径
    }
    return out;   // 20260904 ZJH 形状不认识或参数不够：空表，调用方保留原值
}

namespace {
constexpr double kMinDragPx = 2.0;                      // 20260930 ZJH 拖出来的框小于这个（图像像素）算手滑，不算画成
constexpr double kRadToDeg = 180.0 / 3.14159265358979323846;   // 弧度 → 度（数值框里角度按度给人看）
QString fieldLabel(const char* pszText) { return QCoreApplication::translate("quartz::ui::ViewGeometry", pszText); }  // 20261031 ZJH 按「ViewGeometry」上下文翻译数值框的短名
}   // namespace

// 20260930 ZJH 方案 G：见头文件
QVariantMap roiFromDrag(const QString& strShape, double dRow0, double dCol0, double dRow1, double dCol1) {
    // 20261031 ZJH 按下点与松手点换成 ROI 表，框太小算手滑，交回空表
    QVariantMap out;
    // 鼠标换算来的坐标带一长串小数（342.4900632339657），写进配方与审计既难看又没有意义——
    // 屏幕上一个像素本来就对应好几个图像像素，取到 0.01 像素足够（下面的换算都用取整后的两点）
    const auto round2 = [](double d) { return std::round(d * 100.0) / 100.0; };
    dRow0 = round2(dRow0); dCol0 = round2(dCol0); dRow1 = round2(dRow1); dCol1 = round2(dCol1);  // 20261031 ZJH 四个坐标都取到 0.01 像素
    const double dTop = std::min(dRow0, dRow1), dBottom = std::max(dRow0, dRow1);   // 两点围成的框：方向随意
    const double dLeft = std::min(dCol0, dCol1), dRight = std::max(dCol0, dCol1);  // 20261031 ZJH 框的左右边
    const double dW = dRight - dLeft, dH = dBottom - dTop;                         // 框的宽、高（图像像素）
    const double dDist = round2(std::hypot(dRow1 - dRow0, dCol1 - dCol0));         // 按下点到松手点的距离（圆的半径），同样取到 0.01
    if (strShape == QStringLiteral("rect1")) {                // 20261031 ZJH 轴平行矩形
        if (dW < kMinDragPx || dH < kMinDragPx) return out;   // 太扁 / 太小：没画成
        out.insert(QStringLiteral("r1"), dTop);  out.insert(QStringLiteral("c1"), dLeft);  // 20261031 ZJH 左上角
        out.insert(QStringLiteral("r2"), dBottom); out.insert(QStringLiteral("c2"), dRight);  // 20261031 ZJH 右下角
    } else if (strShape == QStringLiteral("rect2")) {         // 20261031 ZJH 旋转矩形：同一个框、角度 0
        if (dW < kMinDragPx || dH < kMinDragPx) return out;  // 20261031 ZJH 太扁 / 太小：没画成
        // 同一个框、角度 0：len1 沿列方向（phi=0 时 HALCON 的长轴沿列）、len2 沿行方向，都是半长
        out.insert(QStringLiteral("row"), round2((dTop + dBottom) / 2.0)); out.insert(QStringLiteral("col"), round2((dLeft + dRight) / 2.0));
        out.insert(QStringLiteral("phi"), 0.0);              // 20261031 ZJH 角度 0
        out.insert(QStringLiteral("len1"), round2(dW / 2.0)); out.insert(QStringLiteral("len2"), round2(dH / 2.0));   // 两点差再除 2 会冒浮点尾巴（96.89999999999999），再取一次
    } else if (strShape == QStringLiteral("circle")) {       // 20261031 ZJH 圆：按下点是圆心，拖出的距离是半径
        if (dDist < kMinDragPx) return out;                  // 20261031 ZJH 半径太小：没画成
        out.insert(QStringLiteral("row"), dRow0); out.insert(QStringLiteral("col"), dCol0);   // 按下点是圆心
        out.insert(QStringLiteral("radius"), dDist);         // 20261031 ZJH 半径
    } else if (strShape == QStringLiteral("ellipse")) {      // 20261031 ZJH 椭圆：按下点是中心
        const double dRa = std::abs(dCol1 - dCol0), dRb = std::abs(dRow1 - dRow0);   // 两个方向的偏移 = 两个半轴
        if (dRa < kMinDragPx || dRb < kMinDragPx) return out;                        // 20261031 ZJH 任一半轴太小：没画成
        out.insert(QStringLiteral("row"), dRow0); out.insert(QStringLiteral("col"), dCol0);  // 20261031 ZJH 中心行列
        // 20261104 ZJH P5-6 评审 6：ra 是长半轴（HALCON 的 Radius1 约定）——竖着拖得长的，长轴转到竖直方向（角度 π/2）
        const bool bTall = dRb > dRa;
        out.insert(QStringLiteral("phi"), bTall ? 1.5707963267948966 : 0.0);     // 20261031 ZJH 角度 0（20261104 ZJH 竖长 π/2）
        out.insert(QStringLiteral("ra"), round2(bTall ? dRb : dRa)); out.insert(QStringLiteral("rb"), round2(bTall ? dRa : dRb));  // 20261031 ZJH 两个半轴取到 0.01 像素
    } else if (strShape == QStringLiteral("annulus")) {  // 20261031 ZJH 圆环：按下点是圆心，拖出的距离是外径
        if (dDist < 2.0 * kMinDragPx) return out;   // 内径取一半，外径至少 4 像素内径才有 2 像素
        out.insert(QStringLiteral("row"), dRow0); out.insert(QStringLiteral("col"), dCol0);            // 20261031 ZJH 圆心行列
        out.insert(QStringLiteral("rIn"), round2(dDist / 2.0)); out.insert(QStringLiteral("rOut"), dDist);  // 20261031 ZJH 内径取外径一半
    }
    return out;   // polygon 等：不支持拖画，空表
}

// 20261031 ZJH 按形状把 ROI 拆成数值框的几个数（短名、值、小数位）
QVector<RoiField> roiFields(const QString& strShape, const QVariantMap& roiIn) {
    // 20261109 ZJH R1：同 roiToDrawingParams——rect2 规格配老四键值时按同一个框、转角 0 填数值框
    const QVariantMap roi = (strShape == QStringLiteral("rect2")) ? abi::modelBoxAsRect2(roiIn) : roiIn;
    QVector<RoiField> vec;  // 20261031 ZJH 数值框各项
    const auto v = [&roi](const char* pszKey) { return roi.value(QString::fromLatin1(pszKey)).toDouble(); };  // 20261031 ZJH 按键取值，没有的键按 0
    // X 是列、Y 是行：与像素读数「x 列 y 行」同一口径，给人看的顺序是 X 在前
    if (strShape == QStringLiteral("rect1")) {
        vec.push_back({fieldLabel(QT_TRANSLATE_NOOP("quartz::ui::ViewGeometry", "X")), v("c1")});             // 20261031 ZJH X：左上角列
        vec.push_back({fieldLabel(QT_TRANSLATE_NOOP("quartz::ui::ViewGeometry", "Y")), v("r1")});             // 20261031 ZJH Y：左上角行
        vec.push_back({fieldLabel(QT_TRANSLATE_NOOP("quartz::ui::ViewGeometry", "宽")), v("c2") - v("c1")});   // 20261031 ZJH 宽：右减左
        vec.push_back({fieldLabel(QT_TRANSLATE_NOOP("quartz::ui::ViewGeometry", "高")), v("r2") - v("r1")});   // 20261031 ZJH 高：下减上
    } else if (strShape == QStringLiteral("rect2")) {  // 20261031 ZJH 旋转矩形
        vec.push_back({fieldLabel(QT_TRANSLATE_NOOP("quartz::ui::ViewGeometry", "X")), v("col")});            // 20261031 ZJH X：中心列
        vec.push_back({fieldLabel(QT_TRANSLATE_NOOP("quartz::ui::ViewGeometry", "Y")), v("row")});            // 20261031 ZJH Y：中心行
        vec.push_back({fieldLabel(QT_TRANSLATE_NOOP("quartz::ui::ViewGeometry", "角度")), v("phi") * kRadToDeg, 2});  // 20261031 ZJH 角度：弧度换度，两位小数
        vec.push_back({fieldLabel(QT_TRANSLATE_NOOP("quartz::ui::ViewGeometry", "长")), v("len1") * 2.0});   // 给人看整长，内部存半长
        vec.push_back({fieldLabel(QT_TRANSLATE_NOOP("quartz::ui::ViewGeometry", "宽")), v("len2") * 2.0});   // 20261031 ZJH 宽：半长乘 2
    } else if (strShape == QStringLiteral("circle")) {  // 20261031 ZJH 圆
        vec.push_back({fieldLabel(QT_TRANSLATE_NOOP("quartz::ui::ViewGeometry", "X")), v("col")});          // 20261031 ZJH X：圆心列
        vec.push_back({fieldLabel(QT_TRANSLATE_NOOP("quartz::ui::ViewGeometry", "Y")), v("row")});          // 20261031 ZJH Y：圆心行
        vec.push_back({fieldLabel(QT_TRANSLATE_NOOP("quartz::ui::ViewGeometry", "半径")), v("radius")});      // 20261031 ZJH 半径
    } else if (strShape == QStringLiteral("ellipse")) {  // 20261031 ZJH 椭圆
        vec.push_back({fieldLabel(QT_TRANSLATE_NOOP("quartz::ui::ViewGeometry", "X")), v("col")});          // 20261031 ZJH X：中心列
        vec.push_back({fieldLabel(QT_TRANSLATE_NOOP("quartz::ui::ViewGeometry", "Y")), v("row")});          // 20261031 ZJH Y：中心行
        vec.push_back({fieldLabel(QT_TRANSLATE_NOOP("quartz::ui::ViewGeometry", "角度")), v("phi") * kRadToDeg, 2});  // 20261031 ZJH 角度：弧度换度，两位小数
        vec.push_back({fieldLabel(QT_TRANSLATE_NOOP("quartz::ui::ViewGeometry", "长半轴")), v("ra")});                 // 20261031 ZJH 长半轴
        vec.push_back({fieldLabel(QT_TRANSLATE_NOOP("quartz::ui::ViewGeometry", "短半轴")), v("rb")});                 // 20261031 ZJH 短半轴
    } else if (strShape == QStringLiteral("annulus")) {  // 20261031 ZJH 圆环
        vec.push_back({fieldLabel(QT_TRANSLATE_NOOP("quartz::ui::ViewGeometry", "X")), v("col")});                  // 20261031 ZJH X：圆心列
        vec.push_back({fieldLabel(QT_TRANSLATE_NOOP("quartz::ui::ViewGeometry", "Y")), v("row")});                  // 20261031 ZJH Y：圆心行
        vec.push_back({fieldLabel(QT_TRANSLATE_NOOP("quartz::ui::ViewGeometry", "内半径")), v("rIn")});                // 20261031 ZJH 内半径
        vec.push_back({fieldLabel(QT_TRANSLATE_NOOP("quartz::ui::ViewGeometry", "外半径")), v("rOut")});               // 20261031 ZJH 外半径
    }
    return vec;   // polygon 等：没有数值框
}

// 20261031 ZJH 按数值框的顺序把几个数换回 ROI 表，不合法交回空表
QVariantMap roiFromFields(const QString& strShape, const QVector<double>& vecValues) {
    QVariantMap out;                   // 20261031 ZJH 换出来的 ROI 表
    const auto n = vecValues.size();   // 个数必须与 roiFields 给出的一致
    if (strShape == QStringLiteral("rect1") && n == 4) {                  // 20261031 ZJH 轴平行矩形：X、Y、宽、高
        if (!(vecValues[2] > 0.0) || !(vecValues[3] > 0.0)) return out;   // 宽高不为正：不是框
        out.insert(QStringLiteral("r1"), vecValues[1]); out.insert(QStringLiteral("c1"), vecValues[0]);  // 20261031 ZJH 左上角行列
        out.insert(QStringLiteral("r2"), vecValues[1] + vecValues[3]); out.insert(QStringLiteral("c2"), vecValues[0] + vecValues[2]);  // 20261031 ZJH 右下角 = 左上角加宽高
    } else if (strShape == QStringLiteral("rect2") && n == 5) {           // 20261031 ZJH 旋转矩形：X、Y、角度、长、宽
        if (!(vecValues[3] > 0.0) || !(vecValues[4] > 0.0)) return out;  // 20261031 ZJH 长或宽不为正：不是框
        out.insert(QStringLiteral("row"), vecValues[1]); out.insert(QStringLiteral("col"), vecValues[0]);  // 20261031 ZJH 中心行列
        out.insert(QStringLiteral("phi"), vecValues[2] / kRadToDeg);     // 20261031 ZJH 角度：度换回弧度
        out.insert(QStringLiteral("len1"), vecValues[3] / 2.0); out.insert(QStringLiteral("len2"), vecValues[4] / 2.0);  // 20261031 ZJH 长宽换回半长
    } else if (strShape == QStringLiteral("circle") && n == 3) {         // 20261031 ZJH 圆：X、Y、半径
        if (!(vecValues[2] > 0.0)) return out;  // 20261031 ZJH 半径不为正：不是圆
        out.insert(QStringLiteral("row"), vecValues[1]); out.insert(QStringLiteral("col"), vecValues[0]);                // 20261031 ZJH 圆心行列
        out.insert(QStringLiteral("radius"), vecValues[2]);  // 20261031 ZJH 半径
    } else if (strShape == QStringLiteral("ellipse") && n == 5) {  // 20261031 ZJH 椭圆：X、Y、角度、长半轴、短半轴
        if (!(vecValues[3] > 0.0) || !(vecValues[4] > 0.0)) return out;  // 20261031 ZJH 半轴不为正：不是椭圆
        out.insert(QStringLiteral("row"), vecValues[1]); out.insert(QStringLiteral("col"), vecValues[0]);  // 20261031 ZJH 中心行列
        out.insert(QStringLiteral("phi"), vecValues[2] / kRadToDeg);     // 20261031 ZJH 角度：度换回弧度
        out.insert(QStringLiteral("ra"), vecValues[3]); out.insert(QStringLiteral("rb"), vecValues[4]);    // 20261031 ZJH 两个半轴
    } else if (strShape == QStringLiteral("annulus") && n == 4) {                  // 20261031 ZJH 圆环：X、Y、内半径、外半径
        if (!(vecValues[2] > 0.0) || !(vecValues[2] < vecValues[3])) return out;   // 内径为正且小于外径
        out.insert(QStringLiteral("row"), vecValues[1]); out.insert(QStringLiteral("col"), vecValues[0]);  // 20261031 ZJH 圆心行列
        out.insert(QStringLiteral("rIn"), vecValues[2]); out.insert(QStringLiteral("rOut"), vecValues[3]);  // 20261031 ZJH 内外半径
    }
    return out;  // 20261031 ZJH 交回 ROI 表（不合法时为空）
}

// 20261031 ZJH ROI 的一行摘要文字，按形状列出各键的值
QString roiSummaryText(const QString& strShape, const QVariantMap& roiIn) {
    // 20261109 ZJH R1：同 roiToDrawingParams——rect2 规格配老四键值时按同一个框、转角 0 出摘要（原来五个数全空）
    const QVariantMap roi = (strShape == QStringLiteral("rect2")) ? abi::modelBoxAsRect2(roiIn) : roiIn;
    auto field = [&roi](const QString& strFieldKey) { return roi.value(strFieldKey).toString(); };  // 20261031 ZJH 按键取值的文字
    if (strShape == QStringLiteral("rect1")) {  // 20261031 ZJH 轴平行矩形
        // 20261031 ZJH 列出左上与右下的行列
        return QStringLiteral("r1,c1,r2,c2 = %1,%2,%3,%4")
            .arg(field(QStringLiteral("r1")), field(QStringLiteral("c1")), field(QStringLiteral("r2")), field(QStringLiteral("c2")));
    }
    if (strShape == QStringLiteral("rect2")) {  // 20261031 ZJH 旋转矩形
        // 20261031 ZJH 列出中心、角度、两个半长
        return QStringLiteral("row,col,phi,len1,len2 = %1,%2,%3,%4,%5")
            .arg(field(QStringLiteral("row")), field(QStringLiteral("col")), field(QStringLiteral("phi")))
            .arg(field(QStringLiteral("len1")), field(QStringLiteral("len2")));
    }
    if (strShape == QStringLiteral("circle")) {  // 20261031 ZJH 圆
        // 20261031 ZJH 列出圆心与半径
        return QStringLiteral("row,col,radius = %1,%2,%3")
            .arg(field(QStringLiteral("row")), field(QStringLiteral("col")), field(QStringLiteral("radius")));
    }
    if (strShape == QStringLiteral("ellipse")) {  // 20261031 ZJH 椭圆
        // 20261031 ZJH 列出中心、角度、两个半轴
        return QStringLiteral("row,col,phi,ra,rb = %1,%2,%3,%4,%5")
            .arg(field(QStringLiteral("row")), field(QStringLiteral("col")), field(QStringLiteral("phi")))
            .arg(field(QStringLiteral("ra")), field(QStringLiteral("rb")));
    }
    if (strShape == QStringLiteral("annulus")) {  // 20261031 ZJH 圆环
        // 20261031 ZJH 列出圆心与内外半径
        return QStringLiteral("row,col,rIn,rOut = %1,%2,%3,%4")
            .arg(field(QStringLiteral("row")), field(QStringLiteral("col")), field(QStringLiteral("rIn")), field(QStringLiteral("rOut")));
    }
    if (strShape == QStringLiteral("polygon")) {  // 20261031 ZJH 多边形
        // 20260914 ZJH 多边形顶点可能几十个，摘要只报个数；具体坐标在图上看
        return QCoreApplication::translate("quartz::ui::ViewGeometry", "%1 个顶点").arg(roi.value(QStringLiteral("rows")).toList().size());
    }
    return QString();   // 未知形状：空串（调用方原样显示空，不猜）
}

// 20261031 ZJH 多边形 ROI 的顶点表换成 HALCON 行列元组，至少 3 个顶点且行列个数一致
bool polygonRoiToTuples(const QVariantMap& roi, HalconCpp::HTuple* pRows, HalconCpp::HTuple* pCols, QString* pErr) {
    const QVariantList rows = roi.value(QStringLiteral("rows")).toList(), cols = roi.value(QStringLiteral("cols")).toList();  // 20261031 ZJH 顶点的行表与列表
    // 20260907 ZJH 至少 3 个顶点才围得成一个多边形——2 点是线段，1 点/0 点没有意义；数量写进错误消息，
    // 用例靠 strErr.contains("3") 断言这条分支真的触发了（不是碰巧因为别的原因返回 false）
    if (rows.size() < 3) { if (pErr) *pErr = QCoreApplication::translate("quartz::ui::ViewGeometry", "多边形至少 3 个顶点，收到 %1 个").arg(rows.size()); return false; }
    // 20260907 ZJH rows/cols 必须一一对应：数量不一致说明手写/回填的 roi 本身就是坏的，不能硬凑（比如截断到
    // 较短的那个），会悄悄丢用户画的顶点
    if (rows.size() != cols.size()) { if (pErr) *pErr = QCoreApplication::translate("quartz::ui::ViewGeometry", "多边形 rows/cols 数量不一致（%1/%2）").arg(rows.size()).arg(cols.size()); return false; }
    HalconCpp::HTuple htR, htC;  // 20261031 ZJH 要交出的行列元组
    // 20260907 ZJH HTuple::Append(const HTuple&) 返回 HTuple&（HTuple.h:144 确认），这里只用它的副作用
    // （逐个追加），不链式使用返回值——链式写法在多个追加之间不会有可观察差异，保持逐条 Append 更直白
    for (int i = 0; i < rows.size(); ++i) { htR.Append(HalconCpp::HTuple(rows[i].toDouble())); htC.Append(HalconCpp::HTuple(cols[i].toDouble())); }
    *pRows = htR; *pCols = htC;  // 20261031 ZJH 写回调用方
    return true;                 // 20261031 ZJH 换成功
}

// 20261031 ZJH HALCON 行列元组换回多边形 ROI 表
QVariantMap tuplesToPolygonRoi(const HalconCpp::HTuple& htRows, const HalconCpp::HTuple& htCols) {
    QVariantList rows, cols;  // 20261031 ZJH 顶点的行表与列表
    // 20260907 ZJH 两个 HTuple 理论上长度相等（都来自同一个 drawing object 的顶点数组），但防御式取较短的一个，
    // 不越界读取另一侧多出来的垃圾元素
    const Hlong n = std::min(htRows.Length(), htCols.Length());
    for (Hlong i = 0; i < n; ++i) { rows << htRows[i].D(); cols << htCols[i].D(); }  // 20261031 ZJH 逐个顶点取行列
    return QVariantMap{{QStringLiteral("rows"), rows}, {QStringLiteral("cols"), cols}};  // 20261031 ZJH 交回多边形 ROI 表
}

// 20261031 ZJH 以给定中心与半径生成正多边形 ROI，顶点数至少 3
QVariantMap regularPolygonRoi(int nVertices, double dCenterRow, double dCenterCol, double dRadius) {
    QVariantList rows, cols;  // 20261031 ZJH 顶点的行表与列表
    // 20260907 ZJH 顶点数下限钉在 3——调用方传 <3 也能拿到一个能用的多边形，不必额外校验入参
    const int n = std::max(3, nVertices);
    for (int k = 0; k < n; ++k) {  // 20261031 ZJH 逐个顶点
        // 20260907 ZJH 从正上方顺时针分布 n 个顶点：row 用 −cos，col 用 +sin（HALCON 行列坐标系行向下、列向右，
        // 这样 k=0 落在圆心正上方，k 递增顺时针转）
        const double dTheta = 2.0 * 3.14159265358979323846 * k / n;
        rows << dCenterRow - dRadius * std::cos(dTheta);  // 20261031 ZJH 顶点行坐标
        cols << dCenterCol + dRadius * std::sin(dTheta);  // 20261031 ZJH 顶点列坐标
    }
    return QVariantMap{{QStringLiteral("rows"), rows}, {QStringLiteral("cols"), cols}};  // 20261031 ZJH 交回多边形 ROI 表
}

// 20261111 ZJH 按下点相对 ROI 外接框（外扩 dMargin）在里面 / 外面 / 说不清（见头文件）
RoiHit roiHitAt(const QString& strShape, const QVariantMap& roi, double dRow, double dCol, double dMargin) {
    // 20261111 ZJH 按下点或余量不是有限值、余量为负：说不清
    if (!std::isfinite(dRow) || !std::isfinite(dCol) || !std::isfinite(dMargin) || dMargin < 0.0) return RoiHit::Unknown;
    // 20261111 ZJH 按键取一个有限的数：缺键、转不成数、非有限值都交回假（不按 0 兜底——0 会把框算到左上角去，误判成「外面」）
    const auto fnNum = [&roi](const char* pszKey, double* pdOut) {
        const QString strKey = QString::fromLatin1(pszKey);   // 20261111 ZJH 键名
        if (!roi.contains(strKey)) return false;               // 20261111 ZJH 缺键
        bool bOk = false;                                      // 20261111 ZJH 转数成没成
        const double dVal = roi.value(strKey).toDouble(&bOk);  // 20261111 ZJH 转成数
        if (!bOk || !std::isfinite(dVal)) return false;        // 20261111 ZJH 转不成 / 非有限
        *pdOut = dVal;                                         // 20261111 ZJH 交出
        return true;                                           // 20261111 ZJH 取到了
    };
    double dR1 = 0.0, dC1 = 0.0, dR2 = 0.0, dC2 = 0.0;   // 20261111 ZJH 外接框（上、左、下、右）
    if (strShape == QStringLiteral("rect1")) {           // 20261111 ZJH 轴向矩形：两角（两角顺序不保证，取小 / 大）
        double dKr1 = 0.0, dKc1 = 0.0, dKr2 = 0.0, dKc2 = 0.0;   // 20261111 ZJH 键 r1、c1、r2、c2 的值
        if (!fnNum("r1", &dKr1) || !fnNum("c1", &dKc1) || !fnNum("r2", &dKr2) || !fnNum("c2", &dKc2)) return RoiHit::Unknown;   // 20261111 ZJH 缺键：说不清
        dR1 = std::min(dKr1, dKr2); dR2 = std::max(dKr1, dKr2);   // 20261111 ZJH 上下
        dC1 = std::min(dKc1, dKc2); dC2 = std::max(dKc1, dKc2);   // 20261111 ZJH 左右
    } else if (strShape == QStringLiteral("rect2") || strShape == QStringLiteral("circle") || strShape == QStringLiteral("ellipse")
               || strShape == QStringLiteral("annulus")) {   // 20261111 ZJH 有中心的几种：旋转矩形按自己的方向判，其余中心 ± 外接半高 / 半宽
        double dRowC = 0.0, dColC = 0.0;                 // 20261111 ZJH 中心
        if (!fnNum("row", &dRowC) || !fnNum("col", &dColC)) return RoiHit::Unknown;   // 20261111 ZJH 没中心：说不清
        double dHalfRow = 0.0, dHalfCol = 0.0;           // 20261111 ZJH 外接框的半高（行方向）、半宽（列方向）（盖住整个图形与它的手柄）
        if (strShape == QStringLiteral("rect2")) {       // 20261111 ZJH 旋转矩形：评审 M1——点转到框自己的方向上逐轴判（原来用半对角线外接圆，框 300×200 时上下各约 80 像素的空白被判成里面）
            double dL1 = 0.0, dL2 = 0.0, dPhi = 0.0;     // 20261111 ZJH 两个半长、转角（弧度）
            if (!fnNum("len1", &dL1) || !fnNum("len2", &dL2) || !fnNum("phi", &dPhi)) return RoiHit::Unknown;   // 20261111 ZJH 缺键 / 非有限：说不清
            const double dDr = dRow - dRowC, dDc = dCol - dColC;   // 20261111 ZJH 按下点相对中心的偏移（行、列）
            // 20261111 ZJH 约定同 HALCON gen_rectangle2：phi 是 len1 轴相对水平轴逆时针的弧度，图像行向下 →
            // len1 方向的单位向量 (行, 列) = (−sinφ, cosφ)，len2 方向 = (−cosφ, −sinφ)（取反向无所谓：下面按绝对值比）
            const double dAlong1 = -dDr * std::sin(dPhi) + dDc * std::cos(dPhi);   // 20261111 ZJH 偏移沿 len1 轴的分量
            const double dAlong2 = -dDr * std::cos(dPhi) - dDc * std::sin(dPhi);   // 20261111 ZJH 偏移沿 len2 轴的分量
            // 20261111 ZJH 两轴都在「半长 + 手柄余量」之内才算里面（含边上）；半长按绝对值（负数不当真）
            const bool bInBox = std::abs(dAlong1) <= std::abs(dL1) + dMargin && std::abs(dAlong2) <= std::abs(dL2) + dMargin;
            return bInBox ? RoiHit::Inside : RoiHit::Outside;   // 20261111 ZJH 交回落点
        } else if (strShape == QStringLiteral("circle")) {   // 20261111 ZJH 圆：半径
            double dRadius = 0.0;                        // 20261111 ZJH 半径
            if (!fnNum("radius", &dRadius)) return RoiHit::Unknown;
            dHalfRow = dHalfCol = std::abs(dRadius);     // 20261111 ZJH 圆的外接框：半高 = 半宽 = 半径（负数不当真）
        } else if (strShape == QStringLiteral("ellipse")) {  // 20261111 ZJH 椭圆：评审 M1——转过之后的外接框（原来用长半轴的正方形，长条椭圆两侧的空白被判成里面）
            double dRa = 0.0, dRb = 0.0, dPhi = 0.0;     // 20261111 ZJH 两个半轴、转角（弧度）
            if (!fnNum("ra", &dRa) || !fnNum("rb", &dRb) || !fnNum("phi", &dPhi)) return RoiHit::Unknown;   // 20261111 ZJH 缺键：说不清
            const double dSin = std::sin(dPhi), dCos = std::cos(dPhi);   // 20261111 ZJH 转角的正余弦（ra 轴方向 (行, 列) = (−sinφ, cosφ)，同 gen_ellipse）
            dHalfRow = std::hypot(dRa * dSin, dRb * dCos);   // 20261111 ZJH 半高 = √((ra·sinφ)² + (rb·cosφ)²)（hypot 取绝对值，不假定 ra ≥ rb）
            dHalfCol = std::hypot(dRa * dCos, dRb * dSin);   // 20261111 ZJH 半宽 = √((ra·cosφ)² + (rb·sinφ)²)
        } else {                                         // 20261111 ZJH 圆环：外圆为准；内圆被拖得比外圆大时取大的那个
            double dIn = 0.0, dOut = 0.0;                // 20261111 ZJH 内径、外径
            if (!fnNum("rIn", &dIn) || !fnNum("rOut", &dOut)) return RoiHit::Unknown;
            dHalfRow = dHalfCol = std::max(std::abs(dIn), std::abs(dOut));   // 20261111 ZJH 大的那个（半径按绝对值）
        }
        dR1 = dRowC - dHalfRow; dR2 = dRowC + dHalfRow;  // 20261111 ZJH 上下
        dC1 = dColC - dHalfCol; dC2 = dColC + dHalfCol;  // 20261111 ZJH 左右
    } else if (strShape == QStringLiteral("polygon")) {  // 20261111 ZJH 多边形：顶点外接框
        const QVariantList lstR = roi.value(QStringLiteral("rows")).toList();   // 20261111 ZJH 顶点行
        const QVariantList lstC = roi.value(QStringLiteral("cols")).toList();   // 20261111 ZJH 顶点列
        if (lstR.isEmpty() || lstR.size() != lstC.size()) return RoiHit::Unknown;   // 20261111 ZJH 没顶点 / 行列对不上：说不清
        for (qsizetype i = 0; i < lstR.size(); ++i) {    // 20261111 ZJH 逐个顶点撑开外接框
            bool bOkR = false, bOkC = false;             // 20261111 ZJH 行、列转数成没成
            const double dR = lstR.at(i).toDouble(&bOkR), dC = lstC.at(i).toDouble(&bOkC);   // 20261111 ZJH 这一个顶点
            if (!bOkR || !bOkC || !std::isfinite(dR) || !std::isfinite(dC)) return RoiHit::Unknown;   // 20261111 ZJH 坏顶点：说不清
            if (i == 0) { dR1 = dR2 = dR; dC1 = dC2 = dC; continue; }   // 20261111 ZJH 第一个顶点起头
            dR1 = std::min(dR1, dR); dR2 = std::max(dR2, dR);   // 20261111 ZJH 上下撑开
            dC1 = std::min(dC1, dC); dC2 = std::max(dC2, dC);   // 20261111 ZJH 左右撑开
        }
    } else {
        return RoiHit::Unknown;                          // 20261111 ZJH 别的形状（画笔、全图等）：说不清
    }
    // 20261111 ZJH 外扩之后的外接框里（含边上）= 图形 / 手柄上；之外才是空白
    const bool bIn = dRow >= dR1 - dMargin && dRow <= dR2 + dMargin && dCol >= dC1 - dMargin && dCol <= dC2 + dMargin;
    return bIn ? RoiHit::Inside : RoiHit::Outside;       // 20261111 ZJH 交回落点
}

}
