#pragma once
// 20260913 ZJH H1 P1：瓦片金字塔的**纯逻辑**层（设计 §2 D-1/D-2/D-3）。
// 这里一个 GL 调用、一个 HALCON 调用都没有，整文件只做「给定图幅 + 可视矩形 + 控件尺寸，该取哪一层的哪几块瓦片」
// 这一件算术。理由：这是整个渲染器里唯一会算错却**看不出来**的部分（错位半块瓦片在总览图上看不见，
// 放大后才暴露），必须能在单元用例里拿精确期望值钉住，而 GL 与 HALCON 都没法在单元用例里跑。
// 坐标约定：与项目其余部分一致——**行在前、列在后**，列 = x、行 = y；层 0 = 原图分辨率。
#include "ViewGeometry.h"   // 20260913 ZJH 只为 ViewRect（可视矩形，图像坐标）；该头文件刻意不含 HalconCpp.h
#include <QSize>
#include <QVector>
#include <QtGlobal>

namespace quartz::ui {

// 20260913 ZJH 瓦片边长（像素）。512 的理由（设计 D-1）：mono8 时一块 256 KB，一屏 2560×1600 最多覆盖
// 5×4=20 块；再小会让每帧的 glTexImage2D 调用数与状态切换变多，再大会让「只上传可见部分」的颗粒度变粗，
// 放大时为了屏幕上几百个像素搬运整块 4 MB
constexpr int kTileSide = 512;

// 20260913 ZJH 金字塔最顶层的最短边下限：顶层再小就没有意义（整幅图已经只占几十个屏幕像素）
constexpr int kMinLevelSide = 256;

// 20260913 ZJH 瓦片键：{层, 该层的瓦片行, 该层的瓦片列}。纹理缓存用它当 QHash 的键，故需 operator== 与 qHash
struct TileKey {
    int nLevel = 0;   // 0 = 原图分辨率，k = 边长缩到 1/2^k
    int nRow = 0;     // 瓦片行号（不是像素行）
    int nCol = 0;     // 瓦片列号（不是像素列）
    // 20261031 ZJH 三个分量都相等才是同一块瓦片
    bool operator==(const TileKey& other) const {
        return nLevel == other.nLevel && nRow == other.nRow && nCol == other.nCol;  // 20261031 ZJH 层、行、列逐一比较
    }
};

// 20260913 ZJH QHash 要的哈希函数。Qt 6 的签名是 size_t(const T&, size_t)，不是 Qt 5 的 uint——
// 写成 uint 版本会悄悄不被 QHash 选中（模板匹配失败时退回 qHash(T) 的通用实现并编译失败），故按 Qt 6 口径写
inline size_t qHash(const TileKey& key, size_t seed = 0) noexcept {
    // 20260913 ZJH 三个分量都是小整数，直接位移拼成一个数再交给 Qt 的整数哈希；层占高位、行列各占一段
    const quint64 nMixed = (static_cast<quint64>(static_cast<quint32>(key.nLevel)) << 48)
                         ^ (static_cast<quint64>(static_cast<quint32>(key.nRow)) << 24)
                         ^  static_cast<quint64>(static_cast<quint32>(key.nCol));
    return ::qHash(nMixed, seed);  // 20261031 ZJH 拼好的整数交给 Qt 的整数哈希
}

// 20260913 ZJH 瓦片在**它自己那一层**的像素范围：含起始、不含终止（左闭右开），与 C++ 迭代惯例一致。
// 之所以不用 HALCON 的「含两端」口径：这个矩形要直接当 memcpy 的行数/列数用，左闭右开少一处 +1，
// 而 +1 漏掉正是瓦片接缝处差一行/一列的经典来源
struct TileRect {
    int nRow0 = 0, nCol0 = 0, nRow1 = 0, nCol1 = 0;  // 20261031 ZJH 起始行列含、终止行列不含
    int height() const { return nRow1 - nRow0; }   // 行数
    int width() const { return nCol1 - nCol0; }    // 列数
    bool isEmpty() const { return nRow1 <= nRow0 || nCol1 <= nCol0; }  // 20261031 ZJH 行或列跨度为零即空
};

// 20260913 ZJH 金字塔层数（含层 0）。逐级减半，直到该层最短边不再大于 nMinSide 就停。
// 返回 0 表示图幅非法（宽或高 <= 0）——调用方据此判「没有可画的东西」
int pyramidLevels(int nImgW, int nImgH, int nMinSide = kMinLevelSide);

// 20260913 ZJH 第 nLevel 层的尺寸：ceil(原尺寸 / 2^nLevel)，每边至少 1。
// **这是层尺寸的唯一定义**（设计 D-3）：ImagePyramid 必须用 ZoomImageSize 打到这个精确尺寸，
// 两处对不上就会整体错位，所以两边都从这一个函数取数
QSize levelSize(int nImgW, int nImgH, int nLevel);

// 20260913 ZJH 当前视图下「一个屏幕像素对应多少个原图像素」。> 1 = 缩小（一屏塞进多个图像像素），
// < 1 = 放大（一个图像像素铺开到多个屏幕像素）。两轴分别算后取**较小者**（设计 D-2：宁可多传不欠采样）。
// 控件尺寸非法时返回 0.0，调用方当「无从判断」处理
double imagePixelsPerScreenPixel(const ViewRect& part, int nViewW, int nViewH);

// 20260913 ZJH 选层：floor(log2(每屏幕像素的图像像素数))，夹到 [0, 层数-1]。
// 例：比值 4.0 → 层 2（该层 1 个像素正好对 1 个屏幕像素）；比值 3.0 → 层 1（1.5 个像素对 1 个屏幕像素，
// 偏锐，由 GPU 的线性过滤收尾）；比值 <= 1（放大）→ 层 0
int chooseLevel(const ViewRect& part, int nViewW, int nViewH, int nImgW, int nImgH,
                int nMinSide = kMinLevelSide);

// 20260913 ZJH 某块瓦片在它那一层的像素范围（右/下边缘的瓦片会不足一整块，此处按层尺寸截断）。
// 越界的键返回空矩形（isEmpty() 为真），不返回负数尺寸——调用方可以无脑跳过
TileRect tileBounds(const TileKey& key, int nImgW, int nImgH, int nTileSide = kTileSide);

// 20260913 ZJH 可见瓦片集：与可视矩形相交的那些瓦片，**按瓦片中心到视野中心的距离升序**排好。
// 为什么要排序：上传预算有限时先到先得，应当先把视野正中间那几块传上去——操作员的注意力在中心，
// 边角晚一帧补上察觉不到，中心晚一帧就是"卡了"
QVector<TileKey> visibleTiles(const ViewRect& part, int nViewW, int nViewH,
                              int nImgW, int nImgH, int nLevel, int nTileSide = kTileSide);

}
