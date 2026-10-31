// 20260913 ZJH H1 P1：瓦片金字塔纯逻辑的实现。见 TileGrid.h 的文件头注说明为什么这一层要单独存在。
#include "TileGrid.h"
#include <algorithm>   // std::clamp / std::stable_sort / std::max / std::min
#include <cmath>       // std::floor / std::log2 / std::ceil

namespace quartz::ui {

// 20260913 ZJH 层数：层 0 必定存在，随后逐级减半，直到「该层最短边不再大于下限」为止。
// 循环上界 32 是纯防御：哪怕传进来的图幅是某个荒谬的大数，也不会把循环跑飞
int pyramidLevels(int nImgW, int nImgH, int nMinSide) {
    if (nImgW <= 0 || nImgH <= 0) return 0;                      // 图幅非法：没有任何层
    const int nMin = std::max(1, nMinSide);                      // 下限至少 1，传 0 或负数不能让循环永不退出
    int nLevels = 1;                                             // 层 0 总是有的
    // 20261031 ZJH 逐层往上建，直到顶层够小或碰到防御上界
    while (nLevels < 32) {
        const QSize szTop = levelSize(nImgW, nImgH, nLevels - 1);  // 当前最顶层的尺寸
        if (std::min(szTop.width(), szTop.height()) <= nMin) break;  // 已经够小，不再往上建
        ++nLevels;                                               // 还大，再加一层（尺寸减半）
    }
    return nLevels;  // 20261031 ZJH 交回层数，含层 0
}

// 20260913 ZJH 层尺寸：ceil(原尺寸 / 2^nLevel)，每边至少 1 像素。
// 用 ceil 而不是整除：16384 这种整齐数看不出差别，但 1001 这类奇数宽在整除下会逐层丢掉右边那一列，
// 累积几层后总览图右侧缺一条，而缺的恰好是零件边缘
QSize levelSize(int nImgW, int nImgH, int nLevel) {
    if (nImgW <= 0 || nImgH <= 0) return QSize(0, 0);            // 非法图幅原样报空
    const int nLv = std::clamp(nLevel, 0, 31);                   // 夹住层号，避免移位溢出
    const int nDiv = 1 << nLv;                                   // 该层的缩小倍数 2^nLevel
    const int nW = std::max(1, (nImgW + nDiv - 1) / nDiv);        // 向上取整的整数写法
    const int nH = std::max(1, (nImgH + nDiv - 1) / nDiv);        // 20261031 ZJH 高度同样向上取整，至少 1
    return QSize(nW, nH);  // 20261031 ZJH 交回这一层的尺寸
}

// 20260913 ZJH 一个屏幕像素对应多少个原图像素：两轴各算一次取较小者（设计 D-2，宁可多传不欠采样）
double imagePixelsPerScreenPixel(const ViewRect& part, int nViewW, int nViewH) {
    if (nViewW <= 0 || nViewH <= 0) return 0.0;                  // 控件还没有尺寸（首次 show 之前）
    const double dW = part.width();                              // 可视矩形的列跨度（图像像素）
    const double dH = part.height();                             // 可视矩形的行跨度（图像像素）
    if (dW <= 0.0 || dH <= 0.0) return 0.0;                      // 空矩形：无从判断
    return std::min(dW / nViewW, dH / nViewH);                   // 取较小者 = 取更高的分辨率要求
}

// 20260913 ZJH 选层：见头文件注释里的三个例子
int chooseLevel(const ViewRect& part, int nViewW, int nViewH, int nImgW, int nImgH, int nMinSide) {
    const int nLevels = pyramidLevels(nImgW, nImgH, nMinSide);   // 20261031 ZJH 这张图一共有几层
    if (nLevels <= 0) return 0;                                  // 没有层可选，返回 0 交给调用方自己判 valid
    const double dRatio = imagePixelsPerScreenPixel(part, nViewW, nViewH);  // 20261031 ZJH 一个屏幕像素对应几个原图像素
    if (dRatio <= 1.0) return 0;                                 // 放大或恰好 1:1：必须用原图层，不许降级
    const int nLevel = static_cast<int>(std::floor(std::log2(dRatio)));  // 比值 4 → 2，比值 3 → 1
    return std::clamp(nLevel, 0, nLevels - 1);                   // 夹进实际存在的层范围
}

// 20260913 ZJH 单块瓦片在它那一层的像素范围，右/下边缘按层尺寸截断
TileRect tileBounds(const TileKey& key, int nImgW, int nImgH, int nTileSide) {
    TileRect rect;                                               // 缺省就是全 0 的空矩形
    if (nTileSide <= 0 || key.nRow < 0 || key.nCol < 0) return rect;   // 非法入参：返回空，调用方跳过
    // 20261031 ZJH 这一层的尺寸，用来截断边缘块
    const QSize szLevel = levelSize(nImgW, nImgH, key.nLevel);
    if (szLevel.isEmpty()) return rect;                          // 图幅非法
    rect.nRow0 = key.nRow * nTileSide;                            // 本块的起始行（该层坐标）
    rect.nCol0 = key.nCol * nTileSide;                            // 本块的起始列
    // 20261031 ZJH 起点越出该层图幅时
    if (rect.nRow0 >= szLevel.height() || rect.nCol0 >= szLevel.width()) {
        return TileRect();                                        // 起点已越出该层图幅：这块瓦片不存在
    }
    rect.nRow1 = std::min(rect.nRow0 + nTileSide, szLevel.height());   // 终止行（不含），边缘块会不足一整块
    rect.nCol1 = std::min(rect.nCol0 + nTileSide, szLevel.width());    // 终止列（不含）
    return rect;  // 20261031 ZJH 交回截断好的瓦片范围
}

// 20260913 ZJH 可见瓦片集 + 中心优先排序
QVector<TileKey> visibleTiles(const ViewRect& part, int nViewW, int nViewH,
                              int nImgW, int nImgH, int nLevel, int nTileSide) {
    QVector<TileKey> vecKeys;  // 20261031 ZJH 待填的可见瓦片键
    if (nTileSide <= 0 || nViewW <= 0 || nViewH <= 0) return vecKeys;  // 控件无尺寸时不画
    const QSize szLevel = levelSize(nImgW, nImgH, nLevel);             // 20261031 ZJH 这一层的尺寸
    if (szLevel.isEmpty()) return vecKeys;  // 20261031 ZJH 图幅非法：一块都没有

    // 20260913 ZJH 可视矩形是**原图坐标**，瓦片是**该层坐标**，先按层与原图的尺寸比换算。
    // 用尺寸比而不是 1/2^level：层尺寸是 ceil 出来的，奇数宽时两者差一点点，用尺寸比才与
    // ZoomImageSize 实际产生的那张图对齐（设计 D-3）
    const double dScaleX = static_cast<double>(szLevel.width()) / nImgW;
    const double dScaleY = static_cast<double>(szLevel.height()) / nImgH;  // 20261031 ZJH 行方向的层与原图尺寸比

    // 20260913 ZJH 与该层图幅求交：可视矩形允许越出图外（缩到比图还小时就是这种情形），越出的部分没有瓦片
    const double dRow0 = std::max(0.0, part.dRow1 * dScaleY);
    const double dCol0 = std::max(0.0, part.dCol1 * dScaleX);    // 20261031 ZJH 视野左边界换到层坐标，越出图外的部分夹到 0
    const double dRow1 = std::min(static_cast<double>(szLevel.height()), part.dRow2 * dScaleY);  // 20261031 ZJH 视野下边界换到层坐标，夹到层高
    const double dCol1 = std::min(static_cast<double>(szLevel.width()), part.dCol2 * dScaleX);   // 20261031 ZJH 视野右边界换到层坐标，夹到层宽
    if (dRow1 <= dRow0 || dCol1 <= dCol0) return vecKeys;        // 整个视野落在图外：一块都不画

    // 20260913 ZJH 触到的瓦片下标范围。终点减一个极小量：dRow1 恰好落在瓦片边界上时（例如正好 512.0），
    // 那一块下一行瓦片并没有任何像素进入视野，不减这一点就会白上传一整排
    const int nRowFirst = static_cast<int>(std::floor(dRow0 / nTileSide));
    const int nColFirst = static_cast<int>(std::floor(dCol0 / nTileSide));  // 20261031 ZJH 第一块瓦片列
    const int nRowLast  = static_cast<int>(std::floor((dRow1 - 1e-9) / nTileSide));  // 20261031 ZJH 最后一块瓦片行
    const int nColLast  = static_cast<int>(std::floor((dCol1 - 1e-9) / nTileSide));  // 20261031 ZJH 最后一块瓦片列

    // 20260913 ZJH 视野中心（该层坐标），用来给瓦片排序
    const double dCenterRow = (dRow0 + dRow1) * 0.5;
    const double dCenterCol = (dCol0 + dCol1) * 0.5;              // 20261031 ZJH 视野中心列

    vecKeys.reserve((nRowLast - nRowFirst + 1) * (nColLast - nColFirst + 1));  // 20261031 ZJH 按触到的行列数预留，免得反复扩容
    for (int nRow = nRowFirst; nRow <= nRowLast; ++nRow) {        // 逐瓦片行
        for (int nCol = nColFirst; nCol <= nColLast; ++nCol) {    // 逐瓦片列
            const TileKey key{nLevel, nRow, nCol};                // 20261031 ZJH 这一块的键
            if (tileBounds(key, nImgW, nImgH, nTileSide).isEmpty()) continue;  // 越界的块跳过
            vecKeys.push_back(key);  // 20261031 ZJH 在范围内的块收进来
        }
    }

    // 20260913 ZJH 中心优先：按瓦片中心到视野中心的距离平方升序。用 stable_sort 让同距离的块保持
    // 行列扫描顺序，使得同一个视图状态每次都给出**逐字相同**的瓦片序列（bench 的上传字节数才可复现）
    std::stable_sort(vecKeys.begin(), vecKeys.end(), [&](const TileKey& a, const TileKey& b) {
        const double dARow = (a.nRow + 0.5) * nTileSide - dCenterRow;   // a 块中心相对视野中心的行偏移
        const double dACol = (a.nCol + 0.5) * nTileSide - dCenterCol;   // 20261031 ZJH a 块中心的列偏移
        const double dBRow = (b.nRow + 0.5) * nTileSide - dCenterRow;   // 20261031 ZJH b 块中心的行偏移
        const double dBCol = (b.nCol + 0.5) * nTileSide - dCenterCol;   // 20261031 ZJH b 块中心的列偏移
        return (dARow * dARow + dACol * dACol) < (dBRow * dBRow + dBCol * dBCol);  // 20261031 ZJH 距离平方小的排前面
    });
    return vecKeys;  // 20261031 ZJH 交回按中心优先排好的瓦片键
}

}
