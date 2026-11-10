// 20261019 ZJH Q14a：见 UiGeometry.h 头注
#include "UiGeometry.h"
#include "GridShape.h"      // 20261109 ZJH G1：工位画面骨架的行列照生产网格
#include "StationPager.h"   // 20261109 ZJH G1：一页几格照生产网格（只画第一页）

#include <QtGlobal>   // 20261019 ZJH qRound

#include <algorithm>   // 20261019 ZJH std::min / std::max / std::clamp / std::sort / std::unique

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

}
