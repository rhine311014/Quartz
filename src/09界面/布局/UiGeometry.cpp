// 20261019 ZJH Q14a：见 UiGeometry.h 头注
#include "UiGeometry.h"
#include "GridShape.h"      // 20261109 ZJH G1：工位画面骨架的行列照生产网格
#include "StationPager.h"   // 20261109 ZJH G1：一页几格照生产网格（只画第一页）

#include <QtGlobal>   // 20261019 ZJH qRound

#include <algorithm>   // 20261019 ZJH std::min / std::max / std::clamp / std::sort / std::unique
#include <cmath>       // 20261110 ZJH S1–S3：std::ceil（贴边阈值）、std::lround（等距）
#include <cstdlib>     // 20261110 ZJH S1–S3：std::abs
#include <functional>  // 20261110 ZJH S1：贴边候选的「作废没有」判据

namespace quartz::ui {

// 20261019 ZJH 吸到最近的网格线（见头文件）
int uiSnap(int nValue, int nGrid) {
    if (nGrid <= 1) return nValue;   // 20261019 ZJH 网格 ≤ 1：不吸
    // 20261019 ZJH 四舍五入到 nGrid 的整数倍；负数按绝对值对称处理（拖出工作区左上方时也吸到最近的线，再由夹边收回来）
    if (nValue >= 0) return ((nValue + nGrid / 2) / nGrid) * nGrid;   // 20261019 ZJH 非负：加半格再整除
    return -(((-nValue) + nGrid / 2) / nGrid) * nGrid;   // 20261019 ZJH 返回吸好的负值
}

// 20261019 ZJH 夹进工作区（见头文件）
QRect uiClampInto(const QRect& rc, const QSize& szView) {
    if (rc.width() < 1 || rc.height() < 1) return rc;   // 20261019 ZJH 宽高不到 1：原样（调用方先补尺寸）
    const int nViewW = std::max(1, szView.width());     // 20261019 ZJH 工作区宽（非法时当 1，不除零不出负）
    const int nViewH = std::max(1, szView.height());    // 20261019 ZJH 工作区高
    const int nW = std::min(rc.width(), nViewW);        // 20261019 ZJH 比工作区还宽的缩到工作区宽
    const int nH = std::min(rc.height(), nViewH);       // 20261019 ZJH 比工作区还高的缩到工作区高
    const int nX = std::clamp(rc.x(), 0, nViewW - nW);  // 20261019 ZJH 左上角挪到让整块落在工作区里的最近位置
    const int nY = std::clamp(rc.y(), 0, nViewH - nH);  // 20261019 ZJH 纵向同理
    return QRect(nX, nY, nW, nH);   // 20261019 ZJH 返回夹好的矩形
}

// 20261019 ZJH 设计矩形映射到中央区（见头文件，R1）
QRect uiMapRect(const QRect& rcDesign, const QSize& szDesign, const QSize& szHost) {
    if (szDesign.width() < 1 || szDesign.height() < 1) return rcDesign;   // 20261019 ZJH 设计尺寸非法：原样
    const double dSx = static_cast<double>(szHost.width()) / szDesign.width();     // 20261019 ZJH 横向比例
    const double dSy = static_cast<double>(szHost.height()) / szDesign.height();   // 20261019 ZJH 纵向比例（与横向各算各的，R1）
    // 20261019 ZJH 按边映射：左边、右边（左 + 宽）各自四舍五入再相减——相邻两块共用的那条边映射到同一个像素
    const int nX0 = qRound(rcDesign.x() * dSx);                          // 20261019 ZJH 左边
    const int nX1 = qRound((rcDesign.x() + rcDesign.width()) * dSx);     // 20261019 ZJH 右边（不包含口径）
    const int nY0 = qRound(rcDesign.y() * dSy);                          // 20261019 ZJH 上边
    const int nY1 = qRound((rcDesign.y() + rcDesign.height()) * dSy);    // 20261019 ZJH 下边
    return QRect(nX0, nY0, std::max(1, nX1 - nX0), std::max(1, nY1 - nY0));   // 20261019 ZJH 不到 1 像素的取 1（宽高 0 的部件 Qt 不画）
}

// 20261019 ZJH 设计页工作区的缩放（见头文件）
double uiFitScale(const QSize& szDesign, const QSize& szArea) {
    if (szDesign.width() < 1 || szDesign.height() < 1) return 1.0;   // 20261019 ZJH 设计尺寸非法：不缩
    if (szArea.width() < 1 || szArea.height() < 1) return 1.0;       // 20261019 ZJH 可用区域还没尺寸（部件没 show）：先按 1 : 1，改尺寸时会重算
    const double dScale = std::min(static_cast<double>(szArea.width()) / szDesign.width(),          // 20261019 ZJH 横向能放下的比例
                                   static_cast<double>(szArea.height()) / szDesign.height());   // 20261019 ZJH 等比：取两向里小的那个
    return std::min(1.0, dScale);   // 20261019 ZJH 不放大（最大 1 : 1）
}

// 20261019 ZJH 群组对齐六种（见头文件，R9）
QVector<QRect> uiAlignRects(const QVector<QRect>& vecRects, int nPrimary, UiAlign eAlign) {
    if (nPrimary < 0 || nPrimary >= vecRects.size()) return vecRects;   // 20261019 ZJH 主控件越界：原样
    const QRect rcP = vecRects.at(nPrimary);   // 20261019 ZJH 以它为准
    QVector<QRect> vecOut = vecRects;           // 20261019 ZJH 其余的只挪不改大小
    for (int i = 0; i < vecOut.size(); ++i) {   // 20261019 ZJH 逐个挪（主控件自己算出来也是原位）
        QRect& rc = vecOut[i];                  // 20261019 ZJH 这一个（引用：就地挪）
        switch (eAlign) {   // 20261019 ZJH 六种对齐
        case UiAlign::Left:    rc.moveLeft(rcP.x()); break;                                         // 20261019 ZJH 左边对齐
        case UiAlign::HCenter: rc.moveLeft(rcP.x() + (rcP.width() - rc.width()) / 2); break;       // 20261019 ZJH 水平居中
        case UiAlign::Right:   rc.moveLeft(rcP.x() + rcP.width() - rc.width()); break;             // 20261019 ZJH 右边对齐（右边 = 左 + 宽）
        case UiAlign::Top:     rc.moveTop(rcP.y()); break;                                          // 20261019 ZJH 顶边对齐
        case UiAlign::VCenter: rc.moveTop(rcP.y() + (rcP.height() - rc.height()) / 2); break;      // 20261019 ZJH 垂直居中
        case UiAlign::Bottom:  rc.moveTop(rcP.y() + rcP.height() - rc.height()); break;            // 20261019 ZJH 底边对齐（下边 = 上 + 高）
        }
    }
    return vecOut;   // 20261019 ZJH 返回对齐后的矩形（可能出工作区，调用方再夹）
}

// 20261019 ZJH 手柄的小方块（见头文件）
QRect uiHandleRect(const QRect& rcScreen, UiHandle eHandle, int nHandlePx) {
    const int nL = rcScreen.x();                           // 20261019 ZJH 左边
    const int nR = rcScreen.x() + rcScreen.width();        // 20261019 ZJH 右边（不包含口径）
    const int nT = rcScreen.y();                           // 20261019 ZJH 上边
    const int nB = rcScreen.y() + rcScreen.height();       // 20261019 ZJH 下边
    const int nCx = rcScreen.x() + rcScreen.width() / 2;   // 20261019 ZJH 横向中点
    const int nCy = rcScreen.y() + rcScreen.height() / 2;  // 20261019 ZJH 纵向中点
    QPoint pt;                                             // 20261019 ZJH 手柄中心
    switch (eHandle) {   // 20261019 ZJH 8 个手柄的中心
    case UiHandle::TopLeft:     pt = QPoint(nL, nT); break;     // 20261019 ZJH 左上角
    case UiHandle::Top:         pt = QPoint(nCx, nT); break;    // 20261019 ZJH 上边中点
    case UiHandle::TopRight:    pt = QPoint(nR, nT); break;     // 20261019 ZJH 右上角
    case UiHandle::Right:       pt = QPoint(nR, nCy); break;    // 20261019 ZJH 右边中点
    case UiHandle::BottomRight: pt = QPoint(nR, nB); break;     // 20261019 ZJH 右下角
    case UiHandle::Bottom:      pt = QPoint(nCx, nB); break;    // 20261019 ZJH 下边中点
    case UiHandle::BottomLeft:  pt = QPoint(nL, nB); break;     // 20261019 ZJH 左下角
    case UiHandle::Left:        pt = QPoint(nL, nCy); break;    // 20261019 ZJH 左边中点
    case UiHandle::None:        return QRect();   // 20261019 ZJH 没有手柄
    }
    return QRect(pt.x() - nHandlePx / 2, pt.y() - nHandlePx / 2, nHandlePx, nHandlePx);   // 20261019 ZJH 以中心为心的小方块
}

// 20261019 ZJH 点在哪个手柄上（见头文件）
UiHandle uiHandleAt(const QRect& rcScreen, const QPoint& pt, int nHandlePx) {
    // 20261019 ZJH 四角先于四边（小控件上角与边的方块挨着时，抓角是更常见的意图）
    for (UiHandle h : {UiHandle::TopLeft, UiHandle::TopRight, UiHandle::BottomRight, UiHandle::BottomLeft,
                       UiHandle::Top, UiHandle::Right, UiHandle::Bottom, UiHandle::Left}) {   // 20261019 ZJH 先四角、后四边
        if (uiHandleRect(rcScreen, h, nHandlePx).contains(pt)) return h;   // 20261019 ZJH 点在这个手柄上
    }
    return UiHandle::None;   // 20261019 ZJH 都不在
}

// 20261019 ZJH 拖手柄改大小（见头文件）
QRect uiResizeRect(const QRect& rcStart, UiHandle eHandle, const QPoint& ptDelta, const QSize& szMin, const QSize& szView, int nGrid) {
    if (eHandle == UiHandle::None) return rcStart;   // 20261019 ZJH 没抓手柄：不改
    int nL = rcStart.x();                          // 20261019 ZJH 四条边（右、下按不包含口径）：左
    int nT = rcStart.y();                          // 20261019 ZJH 上
    int nR = rcStart.x() + rcStart.width();        // 20261019 ZJH 右
    int nB = rcStart.y() + rcStart.height();       // 20261019 ZJH 下
    // 20261019 ZJH 这个手柄管哪几条边
    const bool bL = (eHandle == UiHandle::TopLeft || eHandle == UiHandle::Left || eHandle == UiHandle::BottomLeft);       // 20261019 ZJH 左边
    const bool bR = (eHandle == UiHandle::TopRight || eHandle == UiHandle::Right || eHandle == UiHandle::BottomRight);    // 20261019 ZJH 右边
    const bool bT = (eHandle == UiHandle::TopLeft || eHandle == UiHandle::Top || eHandle == UiHandle::TopRight);          // 20261019 ZJH 上边
    const bool bB = (eHandle == UiHandle::BottomLeft || eHandle == UiHandle::Bottom || eHandle == UiHandle::BottomRight);  // 20261019 ZJH 下边
    const int nMinW = std::max(1, szMin.width());    // 20261019 ZJH 宽下限（至少 1）
    const int nMinH = std::max(1, szMin.height());   // 20261019 ZJH 高下限
    // 20261019 ZJH 挪过的边：先挪、再吸网格、再夹进工作区、最后让最小尺寸（不够时这条边让步）
    if (bL) {   // 20261019 ZJH 动左边
        nL = std::max(0, uiSnap(nL + ptDelta.x(), nGrid));   // 20261019 ZJH 左边不出工作区左缘
        if (nR - nL < nMinW) nL = nR - nMinW;                 // 20261019 ZJH 不够宽：左边退回去（可能退成负数，下面整体夹回时推右边）
    }
    if (bR) {   // 20261019 ZJH 动右边
        nR = std::min(szView.width(), uiSnap(nR + ptDelta.x(), nGrid));   // 20261019 ZJH 右边不出工作区右缘
        if (nR - nL < nMinW) nR = nL + nMinW;                              // 20261019 ZJH 不够宽：右边退回去
    }
    if (bT) {   // 20261019 ZJH 动上边
        nT = std::max(0, uiSnap(nT + ptDelta.y(), nGrid));   // 20261019 ZJH 上边不出工作区上缘
        if (nB - nT < nMinH) nT = nB - nMinH;                 // 20261019 ZJH 不够高：上边退回去
    }
    if (bB) {   // 20261019 ZJH 动下边
        nB = std::min(szView.height(), uiSnap(nB + ptDelta.y(), nGrid));   // 20261019 ZJH 下边不出工作区下缘
        if (nB - nT < nMinH) nB = nT + nMinH;                               // 20261019 ZJH 不够高：下边退回去
    }
    // 20261019 ZJH 让步之后若出了工作区（贴边的小控件），整块平移回来——等于推另一条边
    return uiClampInto(QRect(nL, nT, nR - nL, nB - nT), szView);
}

// 20261019 ZJH 一群一起挪（见头文件，R9）
QVector<QRect> uiMoveGroup(const QVector<QRect>& vecStart, int nPrimary, const QPoint& ptDelta, const QSize& szView, int nGrid) {
    if (nPrimary < 0 || nPrimary >= vecStart.size()) return vecStart;   // 20261019 ZJH 主控件越界：原样
    const QRect rcP = vecStart.at(nPrimary);   // 20261019 ZJH 主控件起点
    QPoint ptTl = rcP.topLeft() + ptDelta;      // 20261019 ZJH 主控件左上角想去的位置
    if (nGrid > 1) ptTl = QPoint(uiSnap(ptTl.x(), nGrid), uiSnap(ptTl.y(), nGrid));   // 20261019 ZJH 吸网格（只吸主控件，其余保持相对位置）
    QPoint ptD = ptTl - rcP.topLeft();          // 20261019 ZJH 整群实际要挪的量
    QRect rcBox = vecStart.at(0);                // 20261019 ZJH 整群的外接框
    for (const QRect& rc : vecStart) rcBox = rcBox.united(rc);   // 20261019 ZJH 并进每一个
    // 20261019 ZJH 外接框不出工作区：先收右 / 下，再收左 / 上（比工作区还大的一群贴左上，左上优先）
    if (rcBox.x() + rcBox.width() + ptD.x() > szView.width()) ptD.rx() -= rcBox.x() + rcBox.width() + ptD.x() - szView.width();     // 20261019 ZJH 右缘出界：往回收
    if (rcBox.x() + ptD.x() < 0) ptD.rx() -= rcBox.x() + ptD.x();                                                                   // 20261019 ZJH 左缘出界：往回收（左优先）
    if (rcBox.y() + rcBox.height() + ptD.y() > szView.height()) ptD.ry() -= rcBox.y() + rcBox.height() + ptD.y() - szView.height();  // 20261019 ZJH 下缘出界：往回收
    if (rcBox.y() + ptD.y() < 0) ptD.ry() -= rcBox.y() + ptD.y();                                                                   // 20261019 ZJH 上缘出界：往回收（上优先）
    QVector<QRect> vecOut;               // 20261019 ZJH 挪好的一群
    vecOut.reserve(vecStart.size());     // 20261019 ZJH 一次分配够
    for (const QRect& rc : vecStart) vecOut << rc.translated(ptD);   // 20261019 ZJH 每个挪同样的量
    return vecOut;   // 20261019 ZJH 返回挪好的矩形
}

// 20261019 ZJH 遮挡比例（见头文件，R2）
double uiCoveredFraction(const QVector<QRect>& vecRects, int nIdx) {
    if (nIdx < 0 || nIdx >= vecRects.size()) return 0.0;   // 20261019 ZJH 越界：没被盖
    const QRect rcT = vecRects.at(nIdx);                     // 20261019 ZJH 被看的那个
    const long long nArea = static_cast<long long>(rcT.width()) * rcT.height();   // 20261019 ZJH 它的面积
    if (nArea <= 0) return 0.0;                              // 20261019 ZJH 零面积：没意义
    QVector<QRect> vecClips;                                 // 20261019 ZJH 上面每个控件与它相交的那一块
    for (int j = nIdx + 1; j < vecRects.size(); ++j) {       // 20261019 ZJH 只看排在后面的（画在它上面的）
        const QRect rcC = rcT.intersected(vecRects.at(j));   // 20261019 ZJH 与它相交的部分（边挨着为空）
        if (!rcC.isEmpty()) vecClips << rcC;                 // 20261019 ZJH 有交叠才算
    }
    if (vecClips.isEmpty()) return 0.0;                      // 20261019 ZJH 上面谁也没压着它
    // 20261019 ZJH 并集面积：坐标压缩成小格子，每格看有没有被任一块盖住（控件不过几十个，格子数量很小）
    QVector<int> vecX{rcT.x(), rcT.x() + rcT.width()};      // 20261019 ZJH 横向切线
    QVector<int> vecY{rcT.y(), rcT.y() + rcT.height()};     // 20261019 ZJH 纵向切线
    for (const QRect& rc : vecClips) {                       // 20261019 ZJH 每块交叠贡献两条横线、两条竖线
        vecX << rc.x() << rc.x() + rc.width();               // 20261019 ZJH 左右边
        vecY << rc.y() << rc.y() + rc.height();              // 20261019 ZJH 上下边
    }
    std::sort(vecX.begin(), vecX.end());                                 // 20261019 ZJH 横向切线排序
    vecX.erase(std::unique(vecX.begin(), vecX.end()), vecX.end());   // 20261019 ZJH 去重
    std::sort(vecY.begin(), vecY.end());                                 // 20261019 ZJH 纵向切线排序
    vecY.erase(std::unique(vecY.begin(), vecY.end()), vecY.end());   // 20261019 ZJH 去重
    long long nCovered = 0;   // 20261019 ZJH 被盖住的面积
    for (int i = 0; i + 1 < vecX.size(); ++i) {       // 20261019 ZJH 每一列小格
        for (int k = 0; k + 1 < vecY.size(); ++k) {   // 20261019 ZJH 每一行小格
            for (const QRect& rc : vecClips) {         // 20261019 ZJH 这一格被哪一块整个盖住（格子是按所有边切的，要么整格在里面、要么整格在外面）
                if (rc.x() <= vecX[i] && vecX[i + 1] <= rc.x() + rc.width() && rc.y() <= vecY[k] && vecY[k + 1] <= rc.y() + rc.height()) {   // 20261019 ZJH 整格在这块里
                    nCovered += static_cast<long long>(vecX[i + 1] - vecX[i]) * (vecY[k + 1] - vecY[k]);   // 20261019 ZJH 记上这一格
                    break;   // 20261019 ZJH 一格只记一次（并集）
                }
            }
        }
    }
    return static_cast<double>(nCovered) / static_cast<double>(nArea);   // 20261019 ZJH 返回盖住的比例
}

// 20261109 ZJH G1 工位画面骨架分格（见头文件）：每一步都照 StationGrid::layoutPage 摆第一页的做法，不另定一套
QVector<UiGridCell> uiStationGridCells(const QStringList& lstTitles, const QRectF& rc) {
    QStringList lstPage = stationsOnPage(lstTitles, 0);   // 20261109 ZJH 生产网格第一页那几格（9 格一页，第 10 格起在第二页、骨架不画）
    if (lstPage.isEmpty()) lstPage << QString();          // 20261109 ZJH 一格都没有：画一格空标题（认得出这块是工位画面）
    const int nShown = static_cast<int>(lstPage.size());  // 20261109 ZJH 画几格
    const GridShape shape = gridShape(nShown);            // 20261109 ZJH 行列照生产（StationGrid 也按这一页的格数算；行列恒 ≥ 1，下面不会除零）
    const double dW = rc.width() / shape.nCols;           // 20261109 ZJH 每格宽：等分
    const double dH = rc.height() / shape.nRows;          // 20261109 ZJH 每格高：等分
    QVector<UiGridCell> vecCells;                         // 20261109 ZJH 交出去的格子
    vecCells.reserve(nShown);                             // 20261109 ZJH 格数已知
    // 20261109 ZJH 按行先后铺：第 i 格在第 i / 列数 行、第 i % 列数 列（同 StationGrid::layoutPage 的 nSlot）
    for (int i = 0; i < nShown; ++i) {
        const QRectF rcCell(rc.x() + (i % shape.nCols) * dW, rc.y() + (i / shape.nCols) * dH, dW, dH);   // 20261109 ZJH 这一格的矩形
        vecCells.push_back(UiGridCell{rcCell, lstPage.at(i)});   // 20261109 ZJH 标题逐格照标题表
    }
    return vecCells;   // 20261109 ZJH 交回（网格顺序）
}

// ============================================================================
// 20261110 ZJH S1–S3 设计页易用性：贴边 + 参考线、等宽 / 等高 / 等距、一键整理（见头文件）
// ============================================================================

// 20261110 ZJH 此刻的贴边阈值（见头文件）
int uiSnapThreshold(double dScale) {
    if (!(dScale > 0.0)) return kUiSnapDesignPx;   // 20261110 ZJH 缩放非法（0、负数、NaN）：按设计像素下限
    const int nFromScreen = static_cast<int>(std::ceil(kUiSnapScreenPx / dScale));   // 20261110 ZJH 屏幕像素下限换算成设计像素（向上取整：宁大勿小）
    return std::max(kUiSnapDesignPx, nFromScreen);   // 20261110 ZJH 两个下限里大的那个
}

namespace {

// 20261110 ZJH 一块矩形在某个方向上的样子：沿这个方向的两条边（nLo = 左 / 上，nHi = 右 / 下，不包含口径）+ 另一个方向的范围（判「挨不挨着」、画参考线用）
struct AxisRect {
    int nLo = 0;    // 20261110 ZJH 左（上）边
    int nHi = 0;    // 20261110 ZJH 右（下）边
    int nPLo = 0;   // 20261110 ZJH 另一个方向的起点
    int nPHi = 0;   // 20261110 ZJH 另一个方向的终点
};

// 20261110 ZJH 取矩形在横向（bX 真）或纵向上的样子
AxisRect axisOf(const QRect& rc, bool bX) {
    if (bX) return AxisRect{rc.x(), rc.x() + rc.width(), rc.y(), rc.y() + rc.height()};   // 20261110 ZJH 横向：左右边 + 上下范围
    return AxisRect{rc.y(), rc.y() + rc.height(), rc.x(), rc.x() + rc.width()};            // 20261110 ZJH 纵向：上下边 + 左右范围
}

// 20261110 ZJH 一个贴边候选：被挪的边再挪 nDelta 就落在 nLine 上
struct SnapHit {
    int  nDelta = 0;      // 20261110 ZJH 还要挪多少（带符号）
    int  nRank = 0;       // 20261110 ZJH 一样近时的先后：0 工作区边、1 标准缝、2 同向对齐、3 平齐
    int  nMoving = 0;     // 20261110 ZJH 是哪一块被挪的矩形的边（0 = 抓着的那个，1 = 整群外接框）
    int  nLine = 0;       // 20261110 ZJH 贴上之后这条边的位置（参考线画在这）
    bool bHasRef = false; // 20261110 ZJH 有没有被参照的控件（工作区边没有）
    int  nRefPLo = 0;     // 20261110 ZJH 被参照的那块在另一个方向的范围（参考线贯穿它）
    int  nRefPHi = 0;     // 20261110 ZJH 同上，终点
};

// 20261110 ZJH 一条被挪的边（nEdge；bLow 真 = 左 / 上边）对工作区与其余控件的全部候选，够近（≤ nThreshold）的收进 pOut
void collectHits(int nEdge, bool bLow, const AxisRect& mv, int nMoving, const QVector<AxisRect>& vecOthers, int nViewLen, int nThreshold, int nGap,
                 QVector<SnapHit>* pOut) {
    const auto fnAdd = [&](int nTarget, int nRank, const AxisRect* pRef) {   // 20261110 ZJH 这条线够近就收
        const int nDelta = nTarget - nEdge;   // 20261110 ZJH 还差多少
        if (std::abs(nDelta) > nThreshold) return;   // 20261110 ZJH 太远：不吸
        SnapHit hit;   // 20261110 ZJH 一个候选
        hit.nDelta = nDelta;     // 20261110 ZJH 还要挪的量
        hit.nRank = nRank;       // 20261110 ZJH 先后
        hit.nMoving = nMoving;   // 20261110 ZJH 哪一块的边
        hit.nLine = nTarget;     // 20261110 ZJH 贴上之后边在哪
        hit.bHasRef = pRef != nullptr;   // 20261110 ZJH 有没有被参照的控件
        if (pRef) {   // 20261110 ZJH 有：记它在另一个方向的范围
            hit.nRefPLo = pRef->nPLo;   // 20261110 ZJH 起点
            hit.nRefPHi = pRef->nPHi;   // 20261110 ZJH 终点
        }
        *pOut << hit;   // 20261110 ZJH 收下
    };
    fnAdd(bLow ? 0 : nViewLen, 0, nullptr);   // 20261110 ZJH 工作区边：左 / 上边贴 0，右 / 下边贴工作区的宽 / 高（平齐不留缝）
    for (const AxisRect& o : vecOthers) {     // 20261110 ZJH 每个没在挪的控件
        fnAdd(bLow ? o.nLo : o.nHi, 2, &o);   // 20261110 ZJH 同向对齐：左对左 / 右对右（上对上 / 下对下）
        const bool bBeside = mv.nPLo < o.nPHi && o.nPLo < mv.nPHi;   // 20261110 ZJH 另一个方向上有重叠 = 真的挨着（并排 / 上下摞着）
        if (bBeside) fnAdd(bLow ? o.nHi + nGap : o.nLo - nGap, 1, &o);   // 20261110 ZJH 挨着的：吸成标准缝（不给「贴死」的候选，免得吸出 0 缝）
        else fnAdd(bLow ? o.nHi : o.nLo, 3, &o);                         // 20261110 ZJH 不挨着的：左对右平齐（只是对一条线）
    }
}

// 20261110 ZJH 候选里挑最好的一个：fnValid 说作废的不要；挪得最少的优先，一样近时按先后（nRank）、再按哪一块（抓着的那个先）。没有返回 -1
int bestHit(const QVector<SnapHit>& vecHits, const std::function<bool(const SnapHit&)>& fnValid) {
    int nBest = -1;   // 20261110 ZJH 最好的下标
    for (int i = 0; i < vecHits.size(); ++i) {   // 20261110 ZJH 逐个看
        const SnapHit& h = vecHits.at(i);   // 20261110 ZJH 这一个
        if (!fnValid(h)) continue;   // 20261110 ZJH 贴上之后出界 / 太小：作废
        if (nBest < 0) {   // 20261110 ZJH 第一个有效的
            nBest = i;     // 20261110 ZJH 先记它
            continue;      // 20261110 ZJH 看下一个
        }
        const SnapHit& b = vecHits.at(nBest);   // 20261110 ZJH 目前最好的
        const int nA = std::abs(h.nDelta), nB = std::abs(b.nDelta);   // 20261110 ZJH 各自要挪多少
        // 20261110 ZJH 更近的赢；一样近：先后小的赢；还一样：抓着的那个的边赢；再一样：往左 / 上挪的赢（确定性）
        const bool bBetter = nA != nB ? nA < nB : (h.nRank != b.nRank ? h.nRank < b.nRank : (h.nMoving != b.nMoving ? h.nMoving < b.nMoving : h.nDelta < b.nDelta));
        if (bBetter) nBest = i;   // 20261110 ZJH 换成它
    }
    return nBest;   // 20261110 ZJH 交回下标
}

// 20261110 ZJH 把「挪的量正好等于 nDelta」的有效候选画成参考线：线贯穿被挪的那块（按它最后的位置）与被参照的那块；同一条线的并成一条
void addGuides(const QVector<SnapHit>& vecHits, int nDelta, const std::function<bool(const SnapHit&)>& fnValid, const QVector<AxisRect>& vecMovingFinal,
               bool bVertical, QVector<UiSnapGuide>* pGuides) {
    if (!pGuides) return;   // 20261110 ZJH 调用方不要参考线
    for (const SnapHit& h : vecHits) {   // 20261110 ZJH 逐个候选
        if (h.nDelta != nDelta || !fnValid(h)) continue;   // 20261110 ZJH 这次没贴到它那条线上 / 作废的：不画
        if (h.nMoving < 0 || h.nMoving >= vecMovingFinal.size()) continue;   // 20261110 ZJH 防越界（不该发生）
        const AxisRect& mv = vecMovingFinal.at(h.nMoving);   // 20261110 ZJH 被挪的那块最后的样子
        int nFrom = mv.nPLo, nTo = mv.nPHi;   // 20261110 ZJH 线先贯穿被挪的那块
        if (h.bHasRef) {   // 20261110 ZJH 有被参照的控件：延到它那头
            nFrom = std::min(nFrom, h.nRefPLo);   // 20261110 ZJH 起点取靠前的
            nTo = std::max(nTo, h.nRefPHi);       // 20261110 ZJH 终点取靠后的
        }
        bool bMerged = false;   // 20261110 ZJH 有没有并进已有的线
        for (UiSnapGuide& g : *pGuides) {   // 20261110 ZJH 同方向同位置的并成一条
            if (g.bVertical != bVertical || g.nPos != h.nLine) continue;   // 20261110 ZJH 不是同一条线
            g.nFrom = std::min(g.nFrom, nFrom);   // 20261110 ZJH 延长起点
            g.nTo = std::max(g.nTo, nTo);         // 20261110 ZJH 延长终点
            bMerged = true;   // 20261110 ZJH 并了
            break;            // 20261110 ZJH 一条线只并一次
        }
        if (!bMerged) *pGuides << UiSnapGuide{bVertical, h.nLine, nFrom, nTo};   // 20261110 ZJH 新的一条
    }
}

}   // namespace

// 20261110 ZJH S1 整群挪 + 贴边（见头文件）
QVector<QRect> uiMoveGroupSnapped(const QVector<QRect>& vecStart, int nPrimary, const QPoint& ptDelta, const QSize& szView, int nGrid,
                                  const QVector<QRect>& vecOthers, int nThreshold, int nGap, QVector<UiSnapGuide>* pGuides) {
    if (pGuides) pGuides->clear();   // 20261110 ZJH 先清：没贴上就是空表
    const QVector<QRect> vecGrid = uiMoveGroup(vecStart, nPrimary, ptDelta, szView, nGrid);   // 20261110 ZJH 不贴边时的结果（吸网格、不出界）
    if (nThreshold <= 0 || nPrimary < 0 || nPrimary >= vecStart.size()) return vecGrid;   // 20261110 ZJH 不贴边（Alt）/ 越界：同 uiMoveGroup
    const QVector<QRect> vecRaw = uiMoveGroup(vecStart, nPrimary, ptDelta, szView, 0);   // 20261110 ZJH 不吸网格、只夹边的位置（贴边从这里量）
    QRect rcBox = vecRaw.at(0);   // 20261110 ZJH 整群外接框
    for (const QRect& rc : vecRaw) rcBox = rcBox.united(rc);   // 20261110 ZJH 并进每一个
    QVector<QRect> vecMoving{vecRaw.at(nPrimary)};   // 20261110 ZJH 拿来比的矩形：先是抓着的那个
    if (rcBox != vecRaw.at(nPrimary)) vecMoving << rcBox;   // 20261110 ZJH 多选时再加整群外接框（单个时两者相同，不重复）
    const QPoint ptRaw = vecRaw.at(0).topLeft() - vecStart.at(0).topLeft();     // 20261110 ZJH 不吸网格时整群挪了多少
    const QPoint ptGrid = vecGrid.at(0).topLeft() - vecStart.at(0).topLeft();   // 20261110 ZJH 吸网格时整群挪了多少
    QPoint ptFinal = ptGrid;   // 20261110 ZJH 最后挪多少：先按吸网格的，贴上的方向再换
    QVector<SnapHit> arrHits[2];   // 20261110 ZJH 横、竖两个方向的候选
    int arrDelta[2] = {0, 0};      // 20261110 ZJH 两个方向各再挪多少
    bool arrSnapped[2] = {false, false};   // 20261110 ZJH 两个方向各贴上没有
    std::function<bool(const SnapHit&)> arrValid[2];   // 20261110 ZJH 两个方向各自的「作废没有」
    for (int a = 0; a < 2; ++a) {   // 20261110 ZJH a = 0 横向（左右边），a = 1 纵向（上下边）
        const bool bX = (a == 0);   // 20261110 ZJH 是不是横向
        const int nViewLen = bX ? szView.width() : szView.height();   // 20261110 ZJH 工作区在这个方向的长度
        QVector<AxisRect> vecO;   // 20261110 ZJH 没在挪的控件在这个方向上的样子
        for (const QRect& rc : vecOthers) vecO << axisOf(rc, bX);   // 20261110 ZJH 逐个取
        for (int m = 0; m < vecMoving.size(); ++m) {   // 20261110 ZJH 每块拿来比的矩形
            const AxisRect mv = axisOf(vecMoving.at(m), bX);   // 20261110 ZJH 它在这个方向上的样子
            collectHits(mv.nLo, true, mv, m, vecO, nViewLen, nThreshold, nGap, &arrHits[a]);    // 20261110 ZJH 左（上）边的候选
            collectHits(mv.nHi, false, mv, m, vecO, nViewLen, nThreshold, nGap, &arrHits[a]);   // 20261110 ZJH 右（下）边的候选
        }
        const AxisRect box = axisOf(rcBox, bX);   // 20261110 ZJH 整群外接框在这个方向上的样子
        arrValid[a] = [box, nViewLen](const SnapHit& h) { return box.nLo + h.nDelta >= 0 && box.nHi + h.nDelta <= nViewLen; };   // 20261110 ZJH 贴上之后整群还在工作区里才算
        const int nBest = bestHit(arrHits[a], arrValid[a]);   // 20261110 ZJH 这个方向最好的候选
        if (nBest < 0) continue;   // 20261110 ZJH 没有：这个方向照吸网格
        arrSnapped[a] = true;   // 20261110 ZJH 贴上了
        arrDelta[a] = arrHits[a].at(nBest).nDelta;   // 20261110 ZJH 再挪这么多
        if (bX) ptFinal.setX(ptRaw.x() + arrDelta[a]);   // 20261110 ZJH 横向：不吸网格的位置 + 贴边的量（贴边优先于网格）
        else ptFinal.setY(ptRaw.y() + arrDelta[a]);      // 20261110 ZJH 纵向同理
    }
    QVector<QRect> vecOut;   // 20261110 ZJH 挪好的一群
    vecOut.reserve(vecStart.size());   // 20261110 ZJH 一次分配够
    for (const QRect& rc : vecStart) vecOut << rc.translated(ptFinal);   // 20261110 ZJH 每个挪同样的量（相对位置不变）
    if (pGuides) {   // 20261110 ZJH 要参考线：按最后的位置画
        const QPoint ptExtra = ptFinal - ptRaw;   // 20261110 ZJH 拿来比的矩形从「不吸网格的位置」又挪了多少
        for (int a = 0; a < 2; ++a) {   // 20261110 ZJH 两个方向
            if (!arrSnapped[a]) continue;   // 20261110 ZJH 这个方向没贴上：没有线
            const bool bX = (a == 0);   // 20261110 ZJH 是不是横向
            QVector<AxisRect> vecFinal;   // 20261110 ZJH 拿来比的矩形最后的样子
            for (const QRect& rc : vecMoving) vecFinal << axisOf(rc.translated(ptExtra), bX);   // 20261110 ZJH 逐个取
            addGuides(arrHits[a], arrDelta[a], arrValid[a], vecFinal, bX, pGuides);   // 20261110 ZJH 横向贴上画的是竖线（bVertical = bX）
        }
    }
    return vecOut;   // 20261110 ZJH 返回挪好的矩形
}

// 20261110 ZJH S1 拖手柄改大小 + 贴边（见头文件）
QRect uiResizeRectSnapped(const QRect& rcStart, UiHandle eHandle, const QPoint& ptDelta, const QSize& szMin, const QSize& szView, int nGrid,
                          const QVector<QRect>& vecOthers, int nThreshold, int nGap, QVector<UiSnapGuide>* pGuides) {
    if (pGuides) pGuides->clear();   // 20261110 ZJH 先清：没贴上就是空表
    const QRect rcGrid = uiResizeRect(rcStart, eHandle, ptDelta, szMin, szView, nGrid);   // 20261110 ZJH 不贴边时的结果（吸网格、最小尺寸、不出界）
    if (nThreshold <= 0 || eHandle == UiHandle::None) return rcGrid;   // 20261110 ZJH 不贴边（Alt）/ 没抓手柄：同 uiResizeRect
    const QRect rcRaw = uiResizeRect(rcStart, eHandle, ptDelta, szMin, szView, 0);   // 20261110 ZJH 不吸网格的结果（贴边从这里量）
    // 20261110 ZJH 这个手柄管哪几条边（同 uiResizeRect）
    const bool bL = (eHandle == UiHandle::TopLeft || eHandle == UiHandle::Left || eHandle == UiHandle::BottomLeft);       // 20261110 ZJH 左边
    const bool bR = (eHandle == UiHandle::TopRight || eHandle == UiHandle::Right || eHandle == UiHandle::BottomRight);    // 20261110 ZJH 右边
    const bool bT = (eHandle == UiHandle::TopLeft || eHandle == UiHandle::Top || eHandle == UiHandle::TopRight);          // 20261110 ZJH 上边
    const bool bB = (eHandle == UiHandle::BottomLeft || eHandle == UiHandle::Bottom || eHandle == UiHandle::BottomRight);  // 20261110 ZJH 下边
    int arrLo[2] = {rcGrid.x(), rcGrid.y()};   // 20261110 ZJH 结果的左、上边：先按吸网格的
    int arrHi[2] = {rcGrid.x() + rcGrid.width(), rcGrid.y() + rcGrid.height()};   // 20261110 ZJH 结果的右、下边
    QVector<SnapHit> arrHits[2];   // 20261110 ZJH 两个方向的候选
    int arrDelta[2] = {0, 0};      // 20261110 ZJH 两个方向各再挪多少
    bool arrSnapped[2] = {false, false};   // 20261110 ZJH 两个方向各贴上没有
    std::function<bool(const SnapHit&)> arrValid[2];   // 20261110 ZJH 两个方向各自的「作废没有」
    for (int a = 0; a < 2; ++a) {   // 20261110 ZJH a = 0 横向，a = 1 纵向
        const bool bX = (a == 0);   // 20261110 ZJH 是不是横向
        const bool bLow = bX ? bL : bT;    // 20261110 ZJH 动的是不是左（上）边
        const bool bHigh = bX ? bR : bB;   // 20261110 ZJH 动的是不是右（下）边
        if (!bLow && !bHigh) continue;     // 20261110 ZJH 这个方向的边没动（比如只拖右边中点时的纵向）
        const int nViewLen = bX ? szView.width() : szView.height();   // 20261110 ZJH 工作区在这个方向的长度
        const int nMinLen = std::max(1, bX ? szMin.width() : szMin.height());   // 20261110 ZJH 这个方向的尺寸下限
        QVector<AxisRect> vecO;   // 20261110 ZJH 别的控件在这个方向上的样子
        for (const QRect& rc : vecOthers) vecO << axisOf(rc, bX);   // 20261110 ZJH 逐个取
        const AxisRect mv = axisOf(rcRaw, bX);   // 20261110 ZJH 正在改大小的那块（不吸网格的结果）
        collectHits(bLow ? mv.nLo : mv.nHi, bLow, mv, 0, vecO, nViewLen, nThreshold, nGap, &arrHits[a]);   // 20261110 ZJH 动的那条边的候选
        // 20261110 ZJH 贴上之后：动的边不出工作区、对边不动时宽（高）不小于下限
        arrValid[a] = [mv, bLow, nViewLen, nMinLen](const SnapHit& h) {
            if (bLow) return mv.nLo + h.nDelta >= 0 && mv.nHi - (mv.nLo + h.nDelta) >= nMinLen;   // 20261110 ZJH 左（上）边
            return mv.nHi + h.nDelta <= nViewLen && (mv.nHi + h.nDelta) - mv.nLo >= nMinLen;      // 20261110 ZJH 右（下）边
        };
        const int nBest = bestHit(arrHits[a], arrValid[a]);   // 20261110 ZJH 最好的候选
        if (nBest < 0) continue;   // 20261110 ZJH 没有：照吸网格
        arrSnapped[a] = true;   // 20261110 ZJH 贴上了
        arrDelta[a] = arrHits[a].at(nBest).nDelta;   // 20261110 ZJH 再挪这么多
        arrLo[a] = bLow ? mv.nLo + arrDelta[a] : mv.nLo;    // 20261110 ZJH 这个方向换成「不吸网格 + 贴边」的两条边
        arrHi[a] = bLow ? mv.nHi : mv.nHi + arrDelta[a];    // 20261110 ZJH 对边不动
    }
    const QRect rcOut(arrLo[0], arrLo[1], arrHi[0] - arrLo[0], arrHi[1] - arrLo[1]);   // 20261110 ZJH 拼回矩形
    if (pGuides) {   // 20261110 ZJH 要参考线
        for (int a = 0; a < 2; ++a) {   // 20261110 ZJH 两个方向
            if (!arrSnapped[a]) continue;   // 20261110 ZJH 没贴上：没有线
            addGuides(arrHits[a], arrDelta[a], arrValid[a], {axisOf(rcOut, a == 0)}, a == 0, pGuides);   // 20261110 ZJH 线贯穿改完的这块与被参照的那块
        }
    }
    return rcOut;   // 20261110 ZJH 返回改好的矩形
}

// 20261110 ZJH S2 等宽 / 等高 / 等距（见头文件）
QVector<QRect> uiArrangeRects(const QVector<QRect>& vecRects, int nPrimary, UiArrange eArrange) {
    QVector<QRect> vecOut = vecRects;   // 20261110 ZJH 先原样拷一份
    if (eArrange == UiArrange::SameWidth || eArrange == UiArrange::SameHeight) {   // 20261110 ZJH 等宽 / 等高：以主控件为准
        if (vecRects.size() < 2 || nPrimary < 0 || nPrimary >= vecRects.size()) return vecOut;   // 20261110 ZJH 不到两个 / 主控件越界：原样
        const QRect rcP = vecRects.at(nPrimary);   // 20261110 ZJH 主控件
        for (QRect& rc : vecOut) {   // 20261110 ZJH 逐个改（主控件自己改完还是原样）
            if (eArrange == UiArrange::SameWidth) rc.setWidth(rcP.width());   // 20261110 ZJH 等宽：左上角不动
            else rc.setHeight(rcP.height());                                   // 20261110 ZJH 等高
        }
        return vecOut;   // 20261110 ZJH 交回
    }
    const int nCount = static_cast<int>(vecRects.size());   // 20261110 ZJH 个数
    if (nCount < 3) return vecOut;   // 20261110 ZJH 等距至少三个（两个没有「中间的」）
    const bool bX = (eArrange == UiArrange::HSpace);   // 20261110 ZJH 横向等距还是纵向
    QVector<int> vecOrder(nCount);   // 20261110 ZJH 按中心先后排的下标
    for (int i = 0; i < nCount; ++i) vecOrder[i] = i;   // 20261110 ZJH 先按原顺序
    std::stable_sort(vecOrder.begin(), vecOrder.end(), [&](int a, int b) {   // 20261110 ZJH 稳定排序：中心一样的按左（上）边、再按原顺序
        const AxisRect ra = axisOf(vecRects.at(a), bX), rb = axisOf(vecRects.at(b), bX);   // 20261110 ZJH 两块在这个方向上的样子
        if (ra.nLo + ra.nHi != rb.nLo + rb.nHi) return ra.nLo + ra.nHi < rb.nLo + rb.nHi;   // 20261110 ZJH 比两倍中心（不用除法）
        return ra.nLo < rb.nLo;   // 20261110 ZJH 中心一样：左（上）边靠前的在先
    });
    const AxisRect first = axisOf(vecRects.at(vecOrder.first()), bX);   // 20261110 ZJH 最前面那块（不动）
    const AxisRect last = axisOf(vecRects.at(vecOrder.last()), bX);     // 20261110 ZJH 最后面那块（不动）
    long long nMidLen = 0;   // 20261110 ZJH 中间各块的长度之和
    for (int k = 1; k + 1 < nCount; ++k) {   // 20261110 ZJH 中间的每一块
        const AxisRect r = axisOf(vecRects.at(vecOrder.at(k)), bX);   // 20261110 ZJH 它的样子
        nMidLen += r.nHi - r.nLo;   // 20261110 ZJH 累加长度
    }
    const double dFree = static_cast<double>(last.nLo) - first.nHi - static_cast<double>(nMidLen);   // 20261110 ZJH 可以分给各个间隔的总量（放不下时为负：均匀地叠）
    long long nUsed = 0;   // 20261110 ZJH 前面中间块已经占掉的长度
    for (int k = 1; k + 1 < nCount; ++k) {   // 20261110 ZJH 从前往后摆中间的每一块
        const int nIdx = vecOrder.at(k);   // 20261110 ZJH 它在输入里的下标
        const AxisRect r = axisOf(vecRects.at(nIdx), bX);   // 20261110 ZJH 它的样子
        // 20261110 ZJH 第 k 个间隔的终点 = 首块右边 + 前面中间块的长度 + k 份间隔；每块各自四舍五入，不把误差累到后面
        const int nLo = first.nHi + static_cast<int>(nUsed) + static_cast<int>(std::lround(dFree * k / (nCount - 1)));
        if (bX) vecOut[nIdx].moveLeft(nLo);   // 20261110 ZJH 横向：挪左边
        else vecOut[nIdx].moveTop(nLo);       // 20261110 ZJH 纵向：挪上边
        nUsed += r.nHi - r.nLo;   // 20261110 ZJH 记上它占的长度
    }
    return vecOut;   // 20261110 ZJH 交回（两端原样）
}

namespace {

// 20261110 ZJH S3 整理时一个方向上的全部边：下标 = 控件下标
struct TidyAxis {
    QVector<int> vecLo;    // 20261110 ZJH 各块的左（上）边
    QVector<int> vecHi;    // 20261110 ZJH 各块的右（下）边
    QVector<int> vecPLo;   // 20261110 ZJH 各块在另一个方向的起点（判挨不挨着）
    QVector<int> vecPHi;   // 20261110 ZJH 各块在另一个方向的终点
    QVector<int> vecMin;   // 20261110 ZJH 各块在这个方向的长度下限
    int nViewLen = 0;      // 20261110 ZJH 工作区在这个方向的长度
};

// 20261110 ZJH 把「左（上）边 == nFrom」（bLow 真）或「右（下）边 == nFrom」的那条线整条挪到 nTo。有哪一块会小于下限就整条不动、返回假
bool moveLine(TidyAxis& ax, bool bLow, int nFrom, int nTo) {
    if (nFrom == nTo) return false;   // 20261110 ZJH 没挪
    QVector<int>& vecEdge = bLow ? ax.vecLo : ax.vecHi;   // 20261110 ZJH 要挪的那一组边
    for (int i = 0; i < vecEdge.size(); ++i) {   // 20261110 ZJH 先整条核一遍
        if (vecEdge.at(i) != nFrom) continue;   // 20261110 ZJH 不在这条线上
        const int nLen = bLow ? ax.vecHi.at(i) - nTo : nTo - ax.vecLo.at(i);   // 20261110 ZJH 挪了之后这一块多长
        if (nLen < ax.vecMin.at(i)) return false;   // 20261110 ZJH 小于下限：整条线不动
    }
    for (int& nEdge : vecEdge) if (nEdge == nFrom) nEdge = nTo;   // 20261110 ZJH 核过了：整条挪
    return true;   // 20261110 ZJH 挪了
}

// 20261110 ZJH ① 贴边：左（上）边离 0、右（下）边离工作区长度 ≤ nThreshold 的贴上去。返回有没有变
bool tidyAnchor(TidyAxis& ax, int nThreshold) {
    bool bChanged = false;   // 20261110 ZJH 有没有变
    QVector<int> vecVals = ax.vecLo;   // 20261110 ZJH 左（上）边的值（拷一份：下面边挪边看）
    std::sort(vecVals.begin(), vecVals.end());   // 20261110 ZJH 排序（确定性的先后）
    vecVals.erase(std::unique(vecVals.begin(), vecVals.end()), vecVals.end());   // 20261110 ZJH 去重：一条线只看一次
    for (int nVal : vecVals) {   // 20261110 ZJH 每条左（上）边线
        if (nVal != 0 && std::abs(nVal) <= nThreshold) bChanged = moveLine(ax, true, nVal, 0) || bChanged;   // 20261110 ZJH 离左（上）缘够近：贴上
    }
    vecVals = ax.vecHi;   // 20261110 ZJH 右（下）边的值
    std::sort(vecVals.begin(), vecVals.end());   // 20261110 ZJH 排序
    vecVals.erase(std::unique(vecVals.begin(), vecVals.end()), vecVals.end());   // 20261110 ZJH 去重
    for (int nVal : vecVals) {   // 20261110 ZJH 每条右（下）边线
        if (nVal != ax.nViewLen && std::abs(nVal - ax.nViewLen) <= nThreshold) bChanged = moveLine(ax, false, nVal, ax.nViewLen) || bChanged;   // 20261110 ZJH 离右（下）缘够近：贴上
    }
    return bChanged;   // 20261110 ZJH 交回
}

// 20261110 ZJH ② 拉齐：同一组边（bLow 真 = 全部左（上）边）里相差 ≤ nThreshold 的归成一条线。返回有没有变
bool tidyCluster(TidyAxis& ax, bool bLow, int nThreshold, int nGap) {
    const QVector<int>& vecEdge = bLow ? ax.vecLo : ax.vecHi;       // 20261110 ZJH 这一组边
    const QVector<int>& vecOpposite = bLow ? ax.vecHi : ax.vecLo;   // 20261110 ZJH 对面那一组边（看有没有已经成标准缝的）
    QVector<int> vecVals = vecEdge;   // 20261110 ZJH 这一组的值
    std::sort(vecVals.begin(), vecVals.end());   // 20261110 ZJH 从小到大
    vecVals.erase(std::unique(vecVals.begin(), vecVals.end()), vecVals.end());   // 20261110 ZJH 去重：每条线一个值
    bool bChanged = false;   // 20261110 ZJH 有没有变
    int i = 0;   // 20261110 ZJH 这一簇从第几条线起
    while (i < vecVals.size()) {   // 20261110 ZJH 一簇一簇看
        int j = i;   // 20261110 ZJH 这一簇到第几条线止
        while (j + 1 < vecVals.size() && vecVals.at(j + 1) - vecVals.at(i) <= nThreshold) ++j;   // 20261110 ZJH 离簇头不超过阈值的都算进来
        if (j > i) {   // 20261110 ZJH 簇里不止一条线：挑一条当目标
            int nTarget = vecVals.at(i);   // 20261110 ZJH 目标线（先取第一条）
            int arrBest[3] = {-1, -1, -1};   // 20261110 ZJH 目标的得分：贴着工作区边、已成标准缝、占的边数
            for (int k = i; k <= j; ++k) {   // 20261110 ZJH 簇里每条线打分
                const int nVal = vecVals.at(k);   // 20261110 ZJH 这条线
                const int nAnchored = (nVal == (bLow ? 0 : ax.nViewLen)) ? 1 : 0;   // 20261110 ZJH 已经贴着工作区边
                const int nPartner = vecOpposite.contains(bLow ? nVal - nGap : nVal + nGap) ? 1 : 0;   // 20261110 ZJH 对面有一条边与它正好隔一条标准缝
                const int nCount = static_cast<int>(vecEdge.count(nVal));   // 20261110 ZJH 这条线上有几条边
                const int arrScore[3] = {nAnchored, nPartner, nCount};   // 20261110 ZJH 这条线的得分
                bool bBetter = false;   // 20261110 ZJH 比目前的目标好不好
                bool bEqual = true;     // 20261110 ZJH 是不是完全一样
                for (int s = 0; s < 3; ++s) {   // 20261110 ZJH 三项依次比
                    if (arrScore[s] == arrBest[s]) continue;   // 20261110 ZJH 这一项一样：看下一项
                    bBetter = arrScore[s] > arrBest[s];   // 20261110 ZJH 这一项分出高低
                    bEqual = false;   // 20261110 ZJH 不一样
                    break;            // 20261110 ZJH 分出来了
                }
                // 20261110 ZJH 完全一样时：左（上）边取小的（先遇到的留着），右（下）边取大的（后遇到的换上）——往外撑、不往里缩
                if (bBetter || (bEqual && !bLow)) {
                    nTarget = nVal;   // 20261110 ZJH 换目标
                    for (int s = 0; s < 3; ++s) arrBest[s] = arrScore[s];   // 20261110 ZJH 记下它的得分
                }
            }
            for (int k = i; k <= j; ++k) bChanged = moveLine(ax, bLow, vecVals.at(k), nTarget) || bChanged;   // 20261110 ZJH 簇里每条线挪到目标（会小于下限的那条不动）
        }
        i = j + 1;   // 20261110 ZJH 下一簇
    }
    return bChanged;   // 20261110 ZJH 交回
}

// 20261110 ZJH ③ 收缝：挨着的两块之间的缝在「标准缝 ± nThreshold」之内而不等于标准缝——左（上）边那条线整条挪到「右（下）边线 + nGap」。返回有没有变
bool tidyGaps(TidyAxis& ax, int nThreshold, int nGap) {
    QVector<int> vecLows = ax.vecLo;   // 20261110 ZJH 左（上）边线的值
    std::sort(vecLows.begin(), vecLows.end());   // 20261110 ZJH 从小到大（确定性的先后）
    vecLows.erase(std::unique(vecLows.begin(), vecLows.end()), vecLows.end());   // 20261110 ZJH 去重
    bool bChanged = false;   // 20261110 ZJH 有没有变
    const int nCount = static_cast<int>(ax.vecLo.size());   // 20261110 ZJH 控件个数
    for (int nLow : vecLows) {   // 20261110 ZJH 每条左（上）边线（按进来时的值，一条线一轮里只挪一次）
        if (nLow == 0) continue;   // 20261110 ZJH 贴着工作区边的不挪
        bool bFound = false;   // 20261110 ZJH 找到要收的缝没有
        bool bSettled = false; // 20261110 ZJH 这条线是不是已经对着某个邻居摆成标准缝了（是就不动它）
        int nBestHigh = 0;     // 20261110 ZJH 挨着的那条右（下）边线
        for (int j = 0; j < nCount && !bSettled; ++j) {   // 20261110 ZJH 这条线上的每一块 j
            if (ax.vecLo.at(j) != nLow) continue;   // 20261110 ZJH 不在这条线上
            for (int i = 0; i < nCount && !bSettled; ++i) {   // 20261110 ZJH 它前面（左 / 上）的每一块 i
                if (i == j) continue;   // 20261110 ZJH 自己不算
                if (!(ax.vecPLo.at(i) < ax.vecPHi.at(j) && ax.vecPLo.at(j) < ax.vecPHi.at(i))) continue;   // 20261110 ZJH 另一个方向没重叠：不是挨着的
                const int nHigh = ax.vecHi.at(i);   // 20261110 ZJH i 的右（下）边
                const int nDist = nLow - nHigh;     // 20261110 ZJH 两条线之间的缝（负 = 叠上了）
                if (nDist == nGap) {   // 20261110 ZJH 已经是标准缝：这条线不用动（它已经对着一个邻居摆好了）
                    bSettled = true;   // 20261110 ZJH 两层循环都到此为止
                    continue;          // 20261110 ZJH 循环条件里的 !bSettled 收尾
                }
                if (std::abs(nDist - nGap) > nThreshold) continue;   // 20261110 ZJH 离标准缝太远：不是小缝 / 小重叠，不管
                // 20261110 ZJH 候选：取离标准缝最近的那条右（下）边线；一样近取靠前的
                if (!bFound || std::abs(nLow - nHigh - nGap) < std::abs(nLow - nBestHigh - nGap)
                    || (std::abs(nLow - nHigh - nGap) == std::abs(nLow - nBestHigh - nGap) && nHigh < nBestHigh)) {
                    bFound = true;       // 20261110 ZJH 找到了
                    nBestHigh = nHigh;   // 20261110 ZJH 记下它
                }
            }
        }
        if (bFound && !bSettled) bChanged = moveLine(ax, true, nLow, nBestHigh + nGap) || bChanged;   // 20261110 ZJH 整条线挪成标准缝（会小于下限就不动）
    }
    return bChanged;   // 20261110 ZJH 交回
}

// 20261110 ZJH 一个方向整理到不再变（最多 16 轮：每轮要么并掉一条线、要么收好一条缝，线数有限）。返回有没有变
bool tidyAxis(TidyAxis& ax, int nThreshold, int nGap) {
    bool bAny = false;   // 20261110 ZJH 有没有变过
    for (int nPass = 0; nPass < 16; ++nPass) {   // 20261110 ZJH 做到不再变
        bool bChanged = tidyAnchor(ax, nThreshold);   // 20261110 ZJH ① 贴边
        bChanged = tidyCluster(ax, true, nThreshold, nGap) || bChanged;    // 20261110 ZJH ② 左（上）边拉齐
        bChanged = tidyCluster(ax, false, nThreshold, nGap) || bChanged;   // 20261110 ZJH ② 右（下）边拉齐
        if (!bChanged) bChanged = tidyGaps(ax, nThreshold, nGap);   // 20261110 ZJH ③ 线都齐了才收缝（没齐完先接着齐：收缝的前提是同向的线两两相距都大于阈值）
        if (!bChanged) break;   // 20261110 ZJH 这一轮什么都没动：到头了
        bAny = true;   // 20261110 ZJH 变过
    }
    return bAny;   // 20261110 ZJH 交回
}

}   // namespace

// 20261110 ZJH S3 一键整理（见头文件）
QVector<QRect> uiTidyRects(const QVector<QRect>& vecRects, const QVector<QSize>& vecMin, const QSize& szView, int nThreshold, int nGap) {
    if (vecRects.isEmpty() || nThreshold <= 0) return vecRects;   // 20261110 ZJH 没有控件 / 阈值非法：原样
    QVector<QRect> vecOut = vecRects;   // 20261110 ZJH 边整理边改的一份
    QVector<QSize> vecFloor;   // 20261110 ZJH 每块的下限：种类最小尺寸与它原来的尺寸里小的那个（比下限还小的旧控件不被卡住，也不许再缩）
    for (int i = 0; i < vecRects.size(); ++i) {   // 20261110 ZJH 逐个算
        const QSize szMin = i < vecMin.size() ? vecMin.at(i) : QSize(1, 1);   // 20261110 ZJH 没给的按 1 × 1
        vecFloor << QSize(std::max(1, std::min(szMin.width(), vecRects.at(i).width())), std::max(1, std::min(szMin.height(), vecRects.at(i).height())));   // 20261110 ZJH 至少 1
    }
    for (int nRound = 0; nRound < 8; ++nRound) {   // 20261110 ZJH 横竖轮流做到都不再变（一个方向动了会改变另一个方向「挨不挨着」）
        bool bChanged = false;   // 20261110 ZJH 这一轮有没有变
        for (int a = 0; a < 2; ++a) {   // 20261110 ZJH a = 0 横向，a = 1 纵向
            const bool bX = (a == 0);   // 20261110 ZJH 是不是横向
            TidyAxis ax;   // 20261110 ZJH 这个方向上的全部边
            ax.nViewLen = bX ? szView.width() : szView.height();   // 20261110 ZJH 工作区长度
            for (int i = 0; i < vecOut.size(); ++i) {   // 20261110 ZJH 逐块取
                const AxisRect r = axisOf(vecOut.at(i), bX);   // 20261110 ZJH 它在这个方向上的样子
                ax.vecLo << r.nLo;     // 20261110 ZJH 左（上）边
                ax.vecHi << r.nHi;     // 20261110 ZJH 右（下）边
                ax.vecPLo << r.nPLo;   // 20261110 ZJH 另一个方向的起点
                ax.vecPHi << r.nPHi;   // 20261110 ZJH 另一个方向的终点
                ax.vecMin << (bX ? vecFloor.at(i).width() : vecFloor.at(i).height());   // 20261110 ZJH 这个方向的下限
            }
            if (!tidyAxis(ax, nThreshold, nGap)) continue;   // 20261110 ZJH 这个方向没变
            bChanged = true;   // 20261110 ZJH 变了
            for (int i = 0; i < vecOut.size(); ++i) {   // 20261110 ZJH 写回矩形
                QRect& rc = vecOut[i];   // 20261110 ZJH 这一块
                if (bX) rc = QRect(ax.vecLo.at(i), rc.y(), ax.vecHi.at(i) - ax.vecLo.at(i), rc.height());   // 20261110 ZJH 横向：换左右边
                else rc = QRect(rc.x(), ax.vecLo.at(i), rc.width(), ax.vecHi.at(i) - ax.vecLo.at(i));       // 20261110 ZJH 纵向：换上下边
            }
        }
        if (!bChanged) break;   // 20261110 ZJH 横竖都没变：整理完了
    }
    return vecOut;   // 20261110 ZJH 交回整理好的矩形
}


}
