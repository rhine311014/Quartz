// 20260913 ZJH H1 P1：瓦片金字塔的纯逻辑 + HALCON 取像素。
// 这一组用例照的是「会算错却看不出来」的那部分（设计 §2 D-2/D-3/D-5）：
//   ① 层尺寸必须是 ceil 而不是整除（奇数宽整除会逐层丢右边一列，总览图右侧缺一条零件边缘）；
//   ② 选层取两轴比值的**较小**者（取较大者会欠采样，在量测界面上等于把一行缺陷抹掉）；
//   ③ 可视矩形正好落在瓦片边界上时不许多取一排瓦片（白传一整排）；
//   ④ 取瓦片像素必须按 HALCON 给的真实行间距与起始偏移来，像素级比对是唯一照得出偏移错的判据。
// GL 那一半（纹理上传、绘制、LRU）不在这里：单元用例进程没有 GL 上下文，那部分由一次性 bench 程序 + GUI 冒烟覆盖。
// 20260929 ZJH 16 位显示：⑤ 非 byte 图（uint2 等）按「最小..最大拉到 0..255」进显示层、读数仍读原图真值、
//   显示层不引用源图像素（寿命契约），各有一条用例；GL 引擎原来对 16 位帧只剩底色
#include <doctest/doctest.h>
#include "ImagePyramid.h"
#include "ImageViewPorts.h"   // 20260913 ZJH H1 P3：引擎名解析（纯函数，不需要 GL 上下文）
#include "TileGrid.h"
#include <QByteArray>
#include <QPoint>
#include <QSize>
#include <QString>
#include <algorithm>   // 20260929 ZJH std::fill：改写「池块」缓冲
#include <cmath>       // 20260929 ZJH std::nan：读数文字对 NaN 坐标的判据
#include <cstddef>     // 20260929 ZJH size_t
#include <string>      // 20260929 ZJH INFO 里把类型名包成 std::string
#include <vector>     // 20260929 ZJH 非 byte 像素缓冲（std::vector 无隐式共享，data() 不会在改写时偷偷换一块内存）

using namespace quartz::ui;

namespace {

// 20260913 ZJH 合成一张图案已知的 8 位单通道图：像素值 = (行×7 + 列×13) & 0xFF。
// 用带行、列两个方向斜率的图案（而不是常数或单方向渐变）：行或列偏移一个像素都会让比对失败，
// 这正是要照的那类错（常数图案照不出任何偏移，单方向渐变照不出另一个方向的偏移）
quint8 patternAt(int nRow, int nCol) {
    return static_cast<quint8>((nRow * 7 + nCol * 13) & 0xFF);
}

HalconCpp::HImage makePatternImage(int nW, int nH) {
    QByteArray arr(static_cast<qsizetype>(nW) * nH, 0);
    for (int nY = 0; nY < nH; ++nY) {
        for (int nX = 0; nX < nW; ++nX) {
            arr[static_cast<qsizetype>(nY) * nW + nX] = static_cast<char>(patternAt(nY, nX));
        }
    }
    HalconCpp::HImage hoImg;
    // 20260913 ZJH gen_image1 会**拷贝**像素（不是 gen_image1_extern 的借用），所以出函数后 arr 析构无妨
    hoImg.GenImage1("byte", nW, nH, const_cast<char*>(arr.constData()));
    return hoImg;
}

// 20260913 ZJH 造一个覆盖指定图像范围的可视矩形。ViewRect 是 HALCON SetPart 口径（含两端），
// 这里直接给两端坐标，避免在用例里重复同一段换算
ViewRect rectOf(double dRow1, double dCol1, double dRow2, double dCol2) {
    ViewRect r;
    r.dRow1 = dRow1; r.dCol1 = dCol1; r.dRow2 = dRow2; r.dCol2 = dCol2;
    return r;
}

// 20260929 ZJH 16 位显示：同一张图案编进 uint2——像素值 = nBase + 4 × patternAt(行, 列)。
// 图案两端都在图里（(0,0) = 0、(0,59) = 255），值域恰为 nBase..nBase+1020，「最小..最大拉到 0..255」的倍率
// 255 / 1020 = 0.25 在二进制下精确，拉伸后每个像素**恰好**回到 patternAt——瓦片照旧能逐字节比对。
// 刻意不用别的值域：2026-09-29 实测 scale_image_max 的取整既不是四舍五入也不是截断，值域不整除时有 ±1 的出入，
// 那样的用例只能写成「差不多」，照不出行列偏移。nBase 给 40000（> 32767）：有人把 uint2 当 int2 读就会读成负数
HalconCpp::HImage makePatternImageU2(int nW, int nH, int nBase) {
    std::vector<quint16> vecPix(static_cast<size_t>(nW) * static_cast<size_t>(nH), 0);   // 行优先的像素缓冲
    for (int nY = 0; nY < nH; ++nY) {           // 逐行
        for (int nX = 0; nX < nW; ++nX) {       // 逐列
            vecPix[static_cast<size_t>(nY) * static_cast<size_t>(nW) + static_cast<size_t>(nX)] =
                static_cast<quint16>(nBase + 4 * patternAt(nY, nX));
        }
    }
    HalconCpp::HImage hoImg;
    hoImg.GenImage1("uint2", nW, nH, vecPix.data());   // gen_image1 拷贝像素，出函数后 vecPix 析构无妨
    return hoImg;                                      // 与 makePatternImage 同图案的 16 位版本
}

// 20260929 ZJH 16 位显示：64×4 的「斜坡」图，第 k 个像素（行优先，k = 0..255）的值 = dBase + dStep × k，像素类型 pType。
// 各类型挑的 dBase / dStep 让值域恰为 255 × dStep、dStep 只取 1 或 4——拉伸倍率 1 或 0.25 都精确，k 原样映回 k；
// k 同时编码了行与列，于是一张小图同时照「每个值都映对」与「行列没错位」
constexpr int kRampW = 64;   // 斜坡图宽
constexpr int kRampH = 4;    // 斜坡图高：64 × 4 = 256 个像素，k = 0..255 各一个
template <typename T>
HalconCpp::HImage makeRampImage(const char* pType, double dBase, double dStep) {
    std::vector<T> vecPix(static_cast<size_t>(kRampW) * kRampH);   // T 与 pType 的位宽一致（int1 → qint8、real → float …）
    for (size_t k = 0; k < vecPix.size(); ++k) {                    // 逐像素填斜坡
        vecPix[k] = static_cast<T>(dBase + dStep * static_cast<double>(k));
    }
    HalconCpp::HImage hoImg;
    hoImg.GenImage1(pType, kRampW, kRampH, vecPix.data());         // 拷贝像素
    return hoImg;                                                  // 调用方按 k 比对显示层、按原值比对读数
}

// 20260929 ZJH 取斜坡图（整张落在瓦片 {0,0,0} 里）的显示层，数有多少个像素不等于它的下标 k。
// pFirst 回填第一个不对的像素（失败信息里要能看出是哪一个）；取瓦片失败或尺寸不对返回 -1
int countRampMismatches(ImagePyramid& pyramid, QString* pFirst) {
    QByteArray arrTile;   // 瓦片像素（显示层恒 8 位：每像素 1 字节）
    QSize szTile;         // 瓦片尺寸
    if (!pyramid.tilePixels(TileKey{0, 0, 0}, &arrTile, &szTile, nullptr)) return -1;   // 取不到：当作全错
    if (szTile != QSize(kRampW, kRampH) || arrTile.size() != kRampW * kRampH) return -1;  // 尺寸或字节数不对（比如按 2 字节交出）
    int nBad = 0;                                                   // 对不上的像素个数
    for (int k = 0; k < kRampW * kRampH; ++k) {                     // 逐像素比
        const int nShown = static_cast<quint8>(arrTile.at(k));      // 显示值
        if (nShown != k) {                                          // 应恰好映回 k
            if (nBad == 0 && pFirst) *pFirst = QStringLiteral("第 %1 个像素显示 %2").arg(k).arg(nShown);
            ++nBad;
        }
    }
    return nBad;                                                    // 0 = 全对
}

}   // namespace

TEST_CASE("TileGrid: 层数与层尺寸按 ceil 算，奇数边不丢最后一列") {
    // 20260913 ZJH 16384² + 下限 256：逐级减半 16384→8192→4096→2048→1024→512→256，到 256 时不再大于下限，共 7 层
    CHECK(pyramidLevels(16384, 16384) == 7);
    CHECK(levelSize(16384, 16384, 0) == QSize(16384, 16384));
    CHECK(levelSize(16384, 16384, 6) == QSize(256, 256));

    // 20260913 ZJH 奇数宽是本条的要害：1001/2 按整除是 500，按 ceil 是 501。
    // 取整除的话层 1 会比真实缩放结果窄一列，瓦片坐标随之整体偏移——这种错在总览图上看不见，放大后才暴露
    CHECK(levelSize(1001, 600, 1) == QSize(501, 300));
    CHECK(levelSize(1001, 600, 2) == QSize(251, 150));
    CHECK(pyramidLevels(1001, 600) == 3);   // 600 > 256 → 再减一级；层 2 的 150 ≤ 256 → 停

    // 20260913 ZJH 边界：非法图幅给 0 层（调用方据此判"没有可画的"）；层号再大也不许缩到 0 像素
    CHECK(pyramidLevels(0, 0) == 0);
    CHECK(pyramidLevels(-5, 100) == 0);
    CHECK(levelSize(16384, 16384, 20) == QSize(1, 1));
}

TEST_CASE("TileGrid: 选层取两轴比值的较小者，放大时恒用原图层") {
    const int nImgW = 16384, nImgH = 16384;

    // 20260913 ZJH 4096 个图像像素铺到 1024 个屏幕像素 = 每屏幕像素 4 个图像像素 → 层 2（该层 1:1）
    CHECK(chooseLevel(rectOf(0, 0, 4096, 4096), 1024, 1024, nImgW, nImgH) == 2);
    // 20260913 ZJH 比值 3：floor(log2 3) = 1，层 1 给出 1.5 个像素对 1 个屏幕像素（偏锐，由 GPU 线性过滤收尾）
    CHECK(chooseLevel(rectOf(0, 0, 3072, 3072), 1024, 1024, nImgW, nImgH) == 1);
    // 20260913 ZJH 恰好 1:1 与放大：必须用原图层，不许降级（降级就是欠采样）
    CHECK(chooseLevel(rectOf(0, 0, 1024, 1024), 1024, 1024, nImgW, nImgH) == 0);
    CHECK(chooseLevel(rectOf(0, 0, 512, 512), 1024, 1024, nImgW, nImgH) == 0);
    // 20260913 ZJH 缩到比整幅图还小：夹到顶层，不越界
    CHECK(chooseLevel(rectOf(0, 0, 1e6, 1e6), 1024, 1024, nImgW, nImgH) == pyramidLevels(nImgW, nImgH) - 1);

    // 20260913 ZJH **本条是 D-2 的判据**：视图 1024×512 时，列向比值 4、行向比值 8。
    // 取较小者 → 层 2；若改成取较大者会得到层 3（行向 1:1 但列向只有半分辨率 = 欠采样）。
    // 这一行在把 min 改成 max 时必定失败，是防止那次"优化"的唯一防线
    CHECK(chooseLevel(rectOf(0, 0, 4096, 4096), 1024, 512, nImgW, nImgH) == 2);
    CHECK(imagePixelsPerScreenPixel(rectOf(0, 0, 4096, 4096), 1024, 512) == doctest::Approx(4.0));

    // 20260913 ZJH 控件还没有尺寸（首次 show 之前）：比值无从判断，不许崩、不许给负层
    CHECK(imagePixelsPerScreenPixel(rectOf(0, 0, 4096, 4096), 0, 0) == doctest::Approx(0.0));
    CHECK(chooseLevel(rectOf(0, 0, 4096, 4096), 0, 0, nImgW, nImgH) == 0);
}

TEST_CASE("TileGrid: 可见瓦片集——中心优先、边界不多取、越界返回空") {
    const int nImgW = 2048, nImgH = 2048;   // 层 0 正好 4×4 = 16 块 512 瓦片

    // 20260913 ZJH 整幅可见：16 块全在内，且第一块是靠视野中心的那块。
    // 中心在 (1024,1024)，四块等距（中心分别是 768 和 1280），stable_sort 保持行列扫描序 → 第一块是 {0,1,1}
    const QVector<TileKey> vecAll = visibleTiles(rectOf(0, 0, 2048, 2048), 2048, 2048, nImgW, nImgH, 0);
    REQUIRE(vecAll.size() == 16);           // 20260913 ZJH 先 REQUIRE 再按下标取：列表为空时 CHECK 不中断，
                                            // 后面的 first() 会撞 Qt 的 Q_ASSERT，而 Windows Debug 把它显示成
                                            // 模态对话框，测试进程就此静默挂死（本机 memory 已记此坑）
    CHECK(vecAll.first() == TileKey{0, 1, 1});

    // 20260913 ZJH 只看左上一小块：行列各触到 0、1 两排 → 4 块
    CHECK(visibleTiles(rectOf(0, 0, 600, 600), 600, 600, nImgW, nImgH, 0).size() == 4);

    // 20260913 ZJH **边界判据**：可视矩形正好到 512 时，第 1 排瓦片没有任何像素进入视野，不许取它。
    // 实现里用的是 (上界 - 1e-9) 再取整；去掉那个极小量这里就会变成 4 块（白传一整排）
    const QVector<TileKey> vecEdge = visibleTiles(rectOf(0, 0, 512, 512), 512, 512, nImgW, nImgH, 0);
    REQUIRE(vecEdge.size() == 1);
    CHECK(vecEdge.first() == TileKey{0, 0, 0});

    // 20260913 ZJH 视野整个落在图外（往右下甩出去）：一块都不给，不许返回负数范围
    CHECK(visibleTiles(rectOf(5000, 5000, 6000, 6000), 500, 500, nImgW, nImgH, 0).isEmpty());

    // 20260913 ZJH 边缘瓦片不足一整块：600×600 的图，{行 0, 列 1} 这一块**只有列方向**被截断
    // （列 512..599 共 88 列），行方向仍是完整的 512 行。
    // 自查记录：本行期望最初写成 height()==88，跑出 RED（实得 512）——错的是期望不是实现。
    // 两个方向的截断是各自独立的，用一块只截一边的瓦片恰好能照出"把两个方向混成一个"的实现错
    const TileRect rectEdge = tileBounds(TileKey{0, 0, 1}, 600, 600);
    CHECK(rectEdge.nCol0 == 512);
    CHECK(rectEdge.width() == 88);
    CHECK(rectEdge.height() == 512);
    // 20260913 ZJH 右下角那块两个方向都截断：88×88
    const TileRect rectCorner = tileBounds(TileKey{0, 1, 1}, 600, 600);
    CHECK(rectCorner.width() == 88);
    CHECK(rectCorner.height() == 88);
    // 20260913 ZJH 起点已越出图幅的瓦片：空矩形（调用方无脑跳过），不是负尺寸
    CHECK(tileBounds(TileKey{0, 0, 2}, 600, 600).isEmpty());
}

// 20260929 ZJH 用例名原为「…，非 8 位明确拒绝」：16 位显示之后非 byte 图改为拉伸显示，拒绝那一段挪进下面的专门用例
TEST_CASE("ImagePyramid: 像素逐字节对得上，层懒建，未初始化图明确拒绝") {
    // 20260913 ZJH 用 1001×600 这种带奇数边的图幅：层尺寸的 ceil 与取像素的偏移一起照
    const int nImgW = 1001, nImgH = 600;
    const HalconCpp::HImage hoImg = makePatternImage(nImgW, nImgH);

    ImagePyramid pyramid;
    QString strErr;
    REQUIRE(pyramid.setImage(hoImg, &strErr));
    CHECK(strErr.isEmpty());
    CHECK(pyramid.width() == nImgW);
    CHECK(pyramid.height() == nImgH);
    CHECK(pyramid.channels() == 1);
    CHECK(pyramid.levels() == pyramidLevels(nImgW, nImgH));
    // 20260913 ZJH 刚 setImage 完只有层 0 在手：各层是**懒建**的（缩小看全图时才会建上面的层）
    CHECK(pyramid.builtLevelCount() == 1);

    // 20260913 ZJH 层 0 的内部瓦片 {1,1}：起点 (512,512)，尺寸 512×(600-512=88)
    QByteArray arrTile;
    QSize szTile;
    REQUIRE(pyramid.tilePixels(TileKey{0, 1, 1}, &arrTile, &szTile, &strErr));
    CHECK(szTile == QSize(489, 88));        // 列：1001-512=489；行：600-512=88（右下角那块两边都不足一整块）
    REQUIRE(arrTile.size() == static_cast<qsizetype>(szTile.width()) * szTile.height());
    // 20260913 ZJH **像素级判据**（设计 D-5）：行间距或起始偏移算错，这四点里必有一点对不上。
    // 取四角而不是只取一个点：只取左上角照不出行间距错（第 0 行总是对的）
    CHECK(static_cast<quint8>(arrTile.at(0)) == patternAt(512, 512));
    CHECK(static_cast<quint8>(arrTile.at(szTile.width() - 1)) == patternAt(512, 512 + szTile.width() - 1));
    CHECK(static_cast<quint8>(arrTile.at(static_cast<qsizetype>(szTile.height() - 1) * szTile.width()))
          == patternAt(512 + szTile.height() - 1, 512));
    CHECK(static_cast<quint8>(arrTile.at(arrTile.size() - 1))
          == patternAt(512 + szTile.height() - 1, 512 + szTile.width() - 1));

    // 20260913 ZJH 取层 1 的瓦片会连带把层 1 建出来（层 1 尺寸 501×300，整张落在一块瓦片里）
    REQUIRE(pyramid.tilePixels(TileKey{1, 0, 0}, &arrTile, &szTile, &strErr));
    CHECK(szTile == QSize(levelSize(nImgW, nImgH, 1).width(), levelSize(nImgW, nImgH, 1).height()));
    CHECK(pyramid.builtLevelCount() == 2);
    CHECK(pyramid.builtBytes() > static_cast<quint64>(nImgW) * nImgH);   // 层 0 之外确实多出了字节

    // 20260913 ZJH 越界瓦片：明确失败并给出错误串，不返回半块数据
    CHECK_FALSE(pyramid.tilePixels(TileKey{0, 99, 99}, &arrTile, &szTile, &strErr));
    CHECK_FALSE(strErr.isEmpty());

    // 20260913 ZJH 原有一段「非 8 位必须在 setImage 就拒绝」（设计 §7 第四条：不支持就报错，绝不默默画错——
    // 16 位图按 1 字节步长读会画出"半张噪声"）。
    // 20260929 ZJH 16 位显示：非 byte 图改为先转 8 位显示层（不是按 1 字节步长硬读，那条「绝不画错」的原则照旧成立），
    // 原来那段断言的「全 0 的 uint2 必被拒」已不成立，挪到下面「常数 uint2 显示 128」的用例里按新规格断言；
    // 仍被拒绝的语义类型（direction / cyclic / complex）见「其它数值类型同样拉伸」那条

    // 20260913 ZJH 未初始化的图（上游读图失败时会出现）：拒绝而不是崩
    ImagePyramid pyrEmpty;
    CHECK_FALSE(pyrEmpty.setImage(HalconCpp::HImage(), &strErr));
}

TEST_CASE("H1 P2: imageToWidget 与 widgetToImage 精确互逆") {
    // 20260913 ZJH 叠加层把图像坐标画到屏幕、鼠标把屏幕坐标读成图像坐标，两条路必须是同一条线的正反向。
    // 各推一遍公式是"画出来的框比实际位置偏半像素"的经典来源，所以成对写、成对测。
    // 用一个**非对称**的可视矩形（两轴比例不同、起点不为零）：对称矩形会让写反了的公式也碰巧通过
    ViewRect part = rectOf(120.5, 30.25, 620.5, 830.25);   // 行跨 500，列跨 800
    const int nViewW = 1600, nViewH = 500;                  // 两轴缩放比不同（列 2:1，行 1:1）

    // 20260913 ZJH 正向→反向：任取几个控件坐标，换成图像坐标再换回来，必须回到原处
    for (const QPoint& pt : {QPoint(0, 0), QPoint(1599, 499), QPoint(400, 125), QPoint(37, 461)}) {
        double dRow = 0.0, dCol = 0.0;
        widgetToImage(part, nViewW, nViewH, pt.x(), pt.y(), &dRow, &dCol);
        double dX = 0.0, dY = 0.0;
        imageToWidget(part, nViewW, nViewH, dRow, dCol, &dX, &dY);
        CHECK(dX == doctest::Approx(pt.x()));
        CHECK(dY == doctest::Approx(pt.y()));
    }

    // 20260913 ZJH 反向→正向：图像上的已知点必须落在算得出的控件位置。
    // 可视矩形左上角 (120.5, 30.25) 必落在控件 (0,0)；右下角落在控件右下角
    double dX = 0.0, dY = 0.0;
    imageToWidget(part, nViewW, nViewH, part.dRow1, part.dCol1, &dX, &dY);
    CHECK(dX == doctest::Approx(0.0));
    CHECK(dY == doctest::Approx(0.0));
    imageToWidget(part, nViewW, nViewH, part.dRow2, part.dCol2, &dX, &dY);
    CHECK(dX == doctest::Approx(nViewW));
    CHECK(dY == doctest::Approx(nViewH));
    // 20260913 ZJH 中点落中点——这一条会照出"把行当成列"的错（两轴跨度不同，交换必失败）
    imageToWidget(part, nViewW, nViewH, (part.dRow1 + part.dRow2) / 2.0, (part.dCol1 + part.dCol2) / 2.0, &dX, &dY);
    CHECK(dX == doctest::Approx(nViewW / 2.0));
    CHECK(dY == doctest::Approx(nViewH / 2.0));

    // 20260913 ZJH 视野外的图像点也要给出（负的/超出的）控件坐标，不能夹到边界——
    // 夹住的话叠加图元只要有一个端点出界，整条线就会被拉到边上变成一条假线
    imageToWidget(part, nViewW, nViewH, part.dRow1 - 100.0, part.dCol1 - 100.0, &dX, &dY);
    CHECK(dX < 0.0);
    CHECK(dY < 0.0);
}

TEST_CASE("H1 P2: pixelAt 读层 0 原始值，越界返回假") {
    // 20260913 ZJH 读数必须来自层 0 而不是当前显示层：缩小时显示的是降采样结果，把那个值报给量测人员
    // 等于报了一个被平均过的数。这条用例钉的就是"读的是层 0"——取的点用的是原图公式的期望值
    const int nImgW = 1001, nImgH = 600;
    const HalconCpp::HImage hoImg = makePatternImage(nImgW, nImgH);
    ImagePyramid pyramid;
    REQUIRE(pyramid.setImage(hoImg, nullptr));

    double arrPixel[3] = {0.0, 0.0, 0.0};   // 20260929 ZJH 随 pixelAt 出参改 double（为 16 位 / 浮点原值读数）
    int nChannels = 0;
    // 20260913 ZJH 取一个既不在边上也不对称的点
    REQUIRE(pyramid.pixelAt(137, 251, arrPixel, &nChannels));
    CHECK(nChannels == 1);
    CHECK(arrPixel[0] == patternAt(137, 251));
    // 20260913 ZJH 四角各取一个，照"行列写反"（1001×600 是长方形，写反必然越界或取错值）
    REQUIRE(pyramid.pixelAt(0, 0, arrPixel, &nChannels));
    CHECK(arrPixel[0] == patternAt(0, 0));
    REQUIRE(pyramid.pixelAt(nImgH - 1, nImgW - 1, arrPixel, &nChannels));
    CHECK(arrPixel[0] == patternAt(nImgH - 1, nImgW - 1));

    // 20260913 ZJH 越界：返回假即可，**不写错误串**——鼠标划出图外是每秒都在发生的正常事件
    CHECK_FALSE(pyramid.pixelAt(-1, 10, arrPixel, &nChannels));
    CHECK_FALSE(pyramid.pixelAt(10, -1, arrPixel, &nChannels));
    CHECK_FALSE(pyramid.pixelAt(nImgH, 10, arrPixel, &nChannels));      // 行越界（正好等于高度）
    CHECK_FALSE(pyramid.pixelAt(10, nImgW, arrPixel, &nChannels));      // 列越界
    // 20260913 ZJH 无图时也不许崩
    ImagePyramid empty;
    CHECK_FALSE(empty.pixelAt(0, 0, arrPixel, &nChannels));
}

TEST_CASE("ImagePyramid: 三通道按 R/G/B 交织，每个通道各自对得上") {
    // 20260913 ZJH 三个通道给三种不同图案，交织错位（比如把 G 写到 B 的位置）就会被照出来。
    // 单通道路径是整行 memcpy，三通道路径是逐像素散写，两条代码完全不同，必须各有判据
    const int nW = 300, nH = 200;
    QByteArray arrR(static_cast<qsizetype>(nW) * nH, 0);
    QByteArray arrG(static_cast<qsizetype>(nW) * nH, 0);
    QByteArray arrB(static_cast<qsizetype>(nW) * nH, 0);
    for (int nY = 0; nY < nH; ++nY) {
        for (int nX = 0; nX < nW; ++nX) {
            const qsizetype nIdx = static_cast<qsizetype>(nY) * nW + nX;
            arrR[nIdx] = static_cast<char>(nX & 0xFF);        // R 只随列变
            arrG[nIdx] = static_cast<char>(nY & 0xFF);        // G 只随行变
            arrB[nIdx] = static_cast<char>(0x55);             // B 恒定
        }
    }
    HalconCpp::HImage hoR, hoG, hoB;
    hoR.GenImage1("byte", nW, nH, const_cast<char*>(arrR.constData()));
    hoG.GenImage1("byte", nW, nH, const_cast<char*>(arrG.constData()));
    hoB.GenImage1("byte", nW, nH, const_cast<char*>(arrB.constData()));
    const HalconCpp::HImage hoRgb = hoR.Compose3(hoG, hoB);

    ImagePyramid pyramid;
    QString strErr;
    REQUIRE(pyramid.setImage(hoRgb, &strErr));
    CHECK(pyramid.channels() == 3);

    QByteArray arrTile;
    QSize szTile;
    REQUIRE(pyramid.tilePixels(TileKey{0, 0, 0}, &arrTile, &szTile, &strErr));
    CHECK(szTile == QSize(300, 200));                                      // 整张图不足一块瓦片
    REQUIRE(arrTile.size() == static_cast<qsizetype>(nW) * nH * 3);        // 每像素 3 字节
    // 20260913 ZJH 取 (行 7, 列 11) 这个既不在边上也不对称的点：R=11、G=7、B=0x55
    const qsizetype nAt = (static_cast<qsizetype>(7) * nW + 11) * 3;
    CHECK(static_cast<quint8>(arrTile.at(nAt + 0)) == 11);
    CHECK(static_cast<quint8>(arrTile.at(nAt + 1)) == 7);
    CHECK(static_cast<quint8>(arrTile.at(nAt + 2)) == 0x55);
}

// ---------------- 20260929 ZJH 16 位显示 ----------------
// 背景：原来非 8 位一律在 setImage 拒绝，工位格在 GL 引擎下对 12 / 16 位相机、HALCON 例图 smd_capacitors_* 只剩底色
//（showRecord 记一条「底图无法显示」）。现在显示层 = scale_image_max 出的 8 位副本。2026-09-29 用 buffer 窗口
// dump_window_image 实测：HALCON 自己的 disp_obj（HalconView 走的就是它）画 uint2 图与 scale_image_max **逐像素相同**，
// 三通道都逐通道拉、常数图都画 128——两个引擎因此画出同一张图

TEST_CASE("ImagePyramid: uint2 图按最小..最大拉到 0..255 显示，与 HalconView 画面同一映射") {
    // 20260929 ZJH 用与 8 位用例同一套图案与四角判据：换了像素类型，行间距 / 起始偏移照样要对
    const int nImgW = 1001, nImgH = 600;                                   // 带奇数边的图幅
    const HalconCpp::HImage hoImg = makePatternImageU2(nImgW, nImgH, 40000);

    ImagePyramid pyramid;
    QString strErr;                                                        // 失败时带出原因，便于从报告里直接看出卡在哪
    REQUIRE_MESSAGE(pyramid.setImage(hoImg, &strErr), strErr.toStdString());
    CHECK(pyramid.width() == nImgW);
    CHECK(pyramid.height() == nImgH);
    CHECK(pyramid.channels() == 1);
    CHECK(pyramid.levels() == pyramidLevels(nImgW, nImgH));
    CHECK(pyramid.builtLevelCount() == 1);                                 // 仍是懒建：转换只做层 0，上面各层用到才建

    QByteArray arrTile;
    QSize szTile;
    REQUIRE(pyramid.tilePixels(TileKey{0, 1, 1}, &arrTile, &szTile, &strErr));
    CHECK(szTile == QSize(489, 88));
    // 20260929 ZJH 显示层是 8 位：每像素 1 字节（不是 uint2 的 2 字节）——GL 按 GL_R8 上传，字节数必须对得上
    REQUIRE(arrTile.size() == static_cast<qsizetype>(szTile.width()) * szTile.height());
    // 20260929 ZJH 四角恰好映回图案（值域 40000..41020 → 0..255，倍率 0.25 精确）
    CHECK(static_cast<quint8>(arrTile.at(0)) == patternAt(512, 512));
    CHECK(static_cast<quint8>(arrTile.at(szTile.width() - 1)) == patternAt(512, 512 + szTile.width() - 1));
    CHECK(static_cast<quint8>(arrTile.at(static_cast<qsizetype>(szTile.height() - 1) * szTile.width()))
          == patternAt(512 + szTile.height() - 1, 512));
    CHECK(static_cast<quint8>(arrTile.at(arrTile.size() - 1))
          == patternAt(512 + szTile.height() - 1, 512 + szTile.width() - 1));

    // 20260929 ZJH 上面各层从 8 位显示层降采样（取瓦片只认 8 位，若从 uint2 原图降采样这里会取不出来）
    REQUIRE(pyramid.tilePixels(TileKey{1, 0, 0}, &arrTile, &szTile, &strErr));
    CHECK(szTile == QSize(levelSize(nImgW, nImgH, 1).width(), levelSize(nImgW, nImgH, 1).height()));
    CHECK(pyramid.builtLevelCount() == 2);
}

TEST_CASE("ImagePyramid: 其它数值类型（int1 / int2 / int4 / int8 / real）同样拉伸；方向 / 循环 / 复数图明确拒绝并点名类型") {
    // 20260929 ZJH 各类型的值域含负数、超出 16 位或带小数：拉错符号、按错位宽读都会让某个 k 映歪。
    // int1：scale_image_max 不收（#9001），实现里先无损转 int2 再拉——int1 这一行照的就是那一步
    struct RampCase {
        const char* pType;           // HALCON 像素类型名
        HalconCpp::HImage hoImg;     // 该类型的斜坡图
    };
    const RampCase arrCases[] = {
        {"int1", makeRampImage<qint8>("int1", -128.0, 1.0)},        // -128..127，倍率 1
        {"int2", makeRampImage<qint16>("int2", -2000.0, 4.0)},      // -2000..-980：全是负数
        {"uint2", makeRampImage<quint16>("uint2", 40000.0, 4.0)},   // 40000..41020：> 32767
        {"int4", makeRampImage<qint32>("int4", -100000.0, 4.0)},    // 超出 16 位
        {"int8", makeRampImage<qint64>("int8", -1000.0, 4.0)},      // 8 字节整数
        {"real", makeRampImage<float>("real", 0.5, 4.0)},           // 带小数（0.5 与 4k 在 float 下都精确）
    };
    for (const RampCase& oneCase : arrCases) {                      // 逐类型：接受、单通道、每个像素映回 k
        INFO("像素类型 " << std::string(oneCase.pType));            // 20260929 ZJH 包成 std::string：doctest 把裸 const char* 打成指针地址
        ImagePyramid pyramid;
        QString strErr;
        const bool bOk = pyramid.setImage(oneCase.hoImg, &strErr);  // 先存成 bool：失败时带着原因继续看下一个类型
        CHECK_MESSAGE(bOk, strErr.toStdString());
        if (!bOk) continue;                                         // 建失败就没有瓦片可比
        CHECK(pyramid.channels() == 1);
        QString strFirst;                                           // 第一个映歪的像素
        CHECK_MESSAGE(countRampMismatches(pyramid, &strFirst) == 0, strFirst.toStdString());
    }

    // 20260929 ZJH 语义类型：direction（边缘方向码）、cyclic（相位 / 角度）、complex（频域）不是亮度，拉伸没有意义，
    // 也不会是相机帧——明确拒绝，错误串点名类型（原来它们在 GetImagePointer1Rect 抛 #9001，只报一句「HALCON 异常」，现场看不懂）
    for (const char* pType : {"direction", "cyclic", "complex"}) {
        INFO("像素类型 " << std::string(pType));                    // 同上：裸 const char* 会被打成地址
        HalconCpp::HImage hoImg;
        hoImg.GenImageConst(pType, 8, 8);
        ImagePyramid pyramid;
        QString strErr;
        CHECK_FALSE(pyramid.setImage(hoImg, &strErr));
        CHECK_MESSAGE(strErr.contains(QLatin1String(pType)), strErr.toStdString());
        CHECK_FALSE(pyramid.valid());                               // 拒绝后对象必须是「无图」，不能是半套
    }
}

TEST_CASE("ImagePyramid: 非 byte 图的读数是原图真值（与 HalconView 的 GetGrayval 同一取法），不是拉伸后的显示值") {
    // 20260929 ZJH 设计 D-12：读数是给量测人员看的真值。非 byte 图的层 0 是拉伸出来的 8 位副本，读它等于报了个
    // 被重映射过的数；HalconView 读的是原图（GetGrayval，16 位图报 16 位的数），两个引擎的读数也必须一致
    double arrPixel[3] = {0.0, 0.0, 0.0};   // 读数出参
    int nChannels = 0;                      // 读数通道数

    // 20260929 ZJH ① uint2：读回 40000 + 4 × 图案，而不是图案本身（那是显示值）
    const int nImgW = 1001, nImgH = 600;
    ImagePyramid pyrU2;
    REQUIRE(pyrU2.setImage(makePatternImageU2(nImgW, nImgH, 40000), nullptr));
    REQUIRE(pyrU2.pixelAt(137, 251, arrPixel, &nChannels));
    CHECK(nChannels == 1);
    CHECK(arrPixel[0] == 40000.0 + 4.0 * patternAt(137, 251));
    REQUIRE(pyrU2.pixelAt(nImgH - 1, nImgW - 1, arrPixel, &nChannels));   // 右下角：长方形图上照行列写反
    CHECK(arrPixel[0] == 40000.0 + 4.0 * patternAt(nImgH - 1, nImgW - 1));
    CHECK_FALSE(pyrU2.pixelAt(nImgH, 0, arrPixel, &nChannels));           // 越界照旧只返回假

    // 20260929 ZJH ② int2 读数原样带负号
    ImagePyramid pyrI2;
    REQUIRE(pyrI2.setImage(makeRampImage<qint16>("int2", -2000.0, 4.0), nullptr));
    REQUIRE(pyrI2.pixelAt(0, 0, arrPixel, &nChannels));
    CHECK(arrPixel[0] == -2000.0);
    REQUIRE(pyrI2.pixelAt(kRampH - 1, kRampW - 1, arrPixel, &nChannels));   // k = 255
    CHECK(arrPixel[0] == -980.0);

    // 20260929 ZJH ③ real 读数原样带小数
    ImagePyramid pyrReal;
    REQUIRE(pyrReal.setImage(makeRampImage<float>("real", 0.5, 4.0), nullptr));
    REQUIRE(pyrReal.pixelAt(1, 2, arrPixel, &nChannels));                   // k = 1 × 64 + 2 = 66
    CHECK(arrPixel[0] == doctest::Approx(0.5 + 4.0 * 66));
}

TEST_CASE("ImagePyramid: 三通道 uint2 逐通道拉伸（HalconView 同样逐通道），读数给三个原值") {
    // 20260929 ZJH 2026-09-29 实测 disp_obj 画三通道 uint2 也是每个通道各按自己的最小..最大拉（scale_image_max 同），
    // 色彩平衡因此会变——那是 HALCON 的口径，两个引擎一致。三个通道三种图案（R 双向斜率、G 只随列、B 随行加列），
    // 交织错位或把通道拉错都会被照出来；每个通道的值域都恰为 1020，拉伸精确
    const int nW = 256, nH = 200;
    const size_t nCount = static_cast<size_t>(nW) * static_cast<size_t>(nH);
    std::vector<quint16> vecR(nCount), vecG(nCount), vecB(nCount);   // 三个平面
    for (int nY = 0; nY < nH; ++nY) {                                  // 逐行
        for (int nX = 0; nX < nW; ++nX) {                              // 逐列
            const size_t nIdx = static_cast<size_t>(nY) * static_cast<size_t>(nW) + static_cast<size_t>(nX);
            vecR[nIdx] = static_cast<quint16>(40000 + 4 * patternAt(nY, nX));      // 显示 = patternAt
            vecG[nIdx] = static_cast<quint16>(3000 + 4 * nX);                       // 列 0..255 → 显示 = 列
            vecB[nIdx] = static_cast<quint16>(500 + 4 * ((nX + nY) & 0xFF));        // 显示 = (行 + 列) & 0xFF
        }
    }
    HalconCpp::HImage hoR, hoG, hoB;
    hoR.GenImage1("uint2", nW, nH, vecR.data());
    hoG.GenImage1("uint2", nW, nH, vecG.data());
    hoB.GenImage1("uint2", nW, nH, vecB.data());
    const HalconCpp::HImage hoRgb = hoR.Compose3(hoG, hoB);

    ImagePyramid pyramid;
    QString strErr;
    REQUIRE_MESSAGE(pyramid.setImage(hoRgb, &strErr), strErr.toStdString());
    CHECK(pyramid.channels() == 3);

    QByteArray arrTile;
    QSize szTile;
    REQUIRE(pyramid.tilePixels(TileKey{0, 0, 0}, &arrTile, &szTile, &strErr));
    CHECK(szTile == QSize(nW, nH));                                     // 整张图不足一块瓦片
    REQUIRE(arrTile.size() == static_cast<qsizetype>(nW) * nH * 3);     // 8 位交织：每像素 3 字节
    const qsizetype nAt = (static_cast<qsizetype>(7) * nW + 11) * 3;    // (行 7, 列 11)
    CHECK(static_cast<quint8>(arrTile.at(nAt + 0)) == patternAt(7, 11));
    CHECK(static_cast<quint8>(arrTile.at(nAt + 1)) == 11);
    CHECK(static_cast<quint8>(arrTile.at(nAt + 2)) == 18);

    double arrPixel[3] = {0.0, 0.0, 0.0};
    int nChannels = 0;
    REQUIRE(pyramid.pixelAt(7, 11, arrPixel, &nChannels));
    CHECK(nChannels == 3);
    CHECK(arrPixel[0] == 40000.0 + 4.0 * patternAt(7, 11));             // 读数三个原值，不是显示值
    CHECK(arrPixel[1] == 3000.0 + 4.0 * 11);
    CHECK(arrPixel[2] == 500.0 + 4.0 * 18);
}

TEST_CASE("ImagePyramid: 非 byte 图的显示层是独立副本、读数仍读源图；byte 图照旧零拷贝（D-10 寿命契约）") {
    // 20260929 ZJH GenImage1Extern 借用外部缓冲、不拷贝——正是相机帧池块的样子（abi::Frame::hoImage 引用池内存）。
    // 建完金字塔后改写缓冲，模拟「池块被回收、写进了别的帧」：
    //   uint2：显示层是 scale_image_max 新出的 byte 图，瓦片**不许**跟着变——转换结果不引用池块；
    //          读数读源图，**会**跟着变——所以调用方仍须持住 FramePtr（GlImageView::setFrame 持 m_pFrame），D-10 契约不变。
    //          若将来改成连源图也深拷贝，这一条要跟着改：那是拿每帧一次整图拷贝换掉持帧义务，得有意为之
    //   byte：层 0 与源图共享像素（零拷贝；D-10：深拷贝 256 MB/帧不可接受），瓦片跟着变——有人给 byte 路径加了拷贝，这里会变红
    // 缓冲声明在图与金字塔之前：局部变量逆序析构，缓冲比借用它的 HALCON 图后死
    std::vector<quint16> vecU2(static_cast<size_t>(kRampW) * kRampH);             // 充当「池块」
    for (size_t k = 0; k < vecU2.size(); ++k) vecU2[k] = static_cast<quint16>(40000 + 4 * k);
    HalconCpp::HImage hoU2;
    hoU2.GenImage1Extern("uint2", kRampW, kRampH, vecU2.data(), nullptr);         // 不给释放函数：缓冲归本用例管
    ImagePyramid pyrU2;
    REQUIRE(pyrU2.setImage(hoU2, nullptr));
    std::fill(vecU2.begin(), vecU2.end(), static_cast<quint16>(12345));            // 「池块被回收、写进了别的帧」

    QString strFirst;
    CHECK_MESSAGE(countRampMismatches(pyrU2, &strFirst) == 0, strFirst.toStdString());   // 显示层没跟着变
    double arrPixel[3] = {0.0, 0.0, 0.0};
    int nChannels = 0;
    REQUIRE(pyrU2.pixelAt(1, 36, arrPixel, &nChannels));                          // k = 1 × 64 + 36 = 100
    CHECK(arrPixel[0] == 12345.0);                                                 // 读数跟着源图变：金字塔仍引用源图

    std::vector<quint8> vecB(static_cast<size_t>(kRampW) * kRampH);
    for (size_t k = 0; k < vecB.size(); ++k) vecB[k] = static_cast<quint8>(k);
    HalconCpp::HImage hoB;
    hoB.GenImage1Extern("byte", kRampW, kRampH, vecB.data(), nullptr);
    ImagePyramid pyrB;
    REQUIRE(pyrB.setImage(hoB, nullptr));
    std::fill(vecB.begin(), vecB.end(), static_cast<quint8>(77));
    QByteArray arrTile;
    QSize szTile;
    REQUIRE(pyrB.tilePixels(TileKey{0, 0, 0}, &arrTile, &szTile, nullptr));
    REQUIRE(arrTile.size() == kRampW * kRampH);
    CHECK(static_cast<quint8>(arrTile.at(100)) == 77);                             // 共享像素：零拷贝没被破坏
}

TEST_CASE("ImagePyramid: byte 图不拉伸（显示即真值）；常数 uint2 图显示 128，与 HalconView 一致") {
    // 20260929 ZJH ① 只有非 byte 才转：byte 图若也送去 scale_image_max，窄量程的图会被拉满 0..255——量测界面上看到的
    // 灰度就不再是像素真值（设计 D-8），还白花每帧一次整图重写。100..150 的窄量程图照的就是这件事
    std::vector<quint8> vecB(static_cast<size_t>(kRampW) * kRampH);
    for (size_t k = 0; k < vecB.size(); ++k) vecB[k] = static_cast<quint8>(100 + k % 51);   // 100..150
    HalconCpp::HImage hoB;
    hoB.GenImage1("byte", kRampW, kRampH, vecB.data());
    ImagePyramid pyrB;
    REQUIRE(pyrB.setImage(hoB, nullptr));
    QByteArray arrTile;
    QSize szTile;
    REQUIRE(pyrB.tilePixels(TileKey{0, 0, 0}, &arrTile, &szTile, nullptr));
    REQUIRE(arrTile.size() == kRampW * kRampH);
    int nBad = 0;                                                      // 与原值不同的像素个数
    for (size_t k = 0; k < vecB.size(); ++k) {
        if (static_cast<quint8>(arrTile.at(static_cast<qsizetype>(k))) != vecB[k]) ++nBad;
    }
    CHECK(nBad == 0);

    // 20260929 ZJH ② 常数 uint2（全 0；旧用例里「非 8 位必须拒绝」用的就是一张全 0 的 uint2）：现在接受。
    // 最小 = 最大时 scale_image_max 给 128 中灰——2026-09-29 实测 HalconView（disp_obj）画常数 uint2 也是 128，
    // 所以全黑的 16 位帧两个引擎都显示中灰，是 HALCON 的口径而不是本类的缺陷；读数照旧是原值 0
    std::vector<quint16> vecZero(64 * 64, 0);
    HalconCpp::HImage hoU2;
    hoU2.GenImage1("uint2", 64, 64, vecZero.data());
    ImagePyramid pyr16;
    QString strErr;
    REQUIRE_MESSAGE(pyr16.setImage(hoU2, &strErr), strErr.toStdString());
    REQUIRE(pyr16.tilePixels(TileKey{0, 0, 0}, &arrTile, &szTile, nullptr));
    REQUIRE(arrTile.size() == 64 * 64);
    CHECK(static_cast<quint8>(arrTile.at(0)) == 128);
    CHECK(static_cast<quint8>(arrTile.at(arrTile.size() - 1)) == 128);
    double arrPixel[3] = {-1.0, -1.0, -1.0};
    int nChannels = 0;
    REQUIRE(pyr16.pixelAt(10, 20, arrPixel, &nChannels));
    CHECK(arrPixel[0] == 0.0);
}

// ---------------- 20260929 ZJH 工位格读数 ----------------
TEST_CASE("ImagePyramid: 读数文字——与 HalconView 同一写法；16 位报原值、floor 取整、图外只报尺寸、无图为空") {
    // 20260929 ZJH 运行画面工位格状态条上的读数由它出字。写法必须与 HalconView / 编辑器预览条完全一样（同一个 pixelReadoutText），
    // 换引擎不换读数的样子；值是原图真值（16 位报 16 位的数），不是画面上拉伸后的灰度
    ImagePyramid pyrU2;
    REQUIRE(pyrU2.setImage(makePatternImageU2(1001, 600, 40000), nullptr));
    const QString strAt = QStringLiteral("底图 1001×600 · x 251 y 137 · 灰度 %1").arg(40000 + 4 * patternAt(137, 251));
    CHECK(pyrU2.readoutText(137.0, 251.0, true) == strAt);
    // 20260929 ZJH floor：同一格里任何亚像素位置都读这一格；跨到下一行就是下一格（照「四舍五入」这种取法：137.99 会读成 138）
    CHECK(pyrU2.readoutText(137.99, 251.99, true) == strAt);
    CHECK(pyrU2.readoutText(138.0, 251.0, true)
          == QStringLiteral("底图 1001×600 · x 251 y 138 · 灰度 %1").arg(40000 + 4 * patternAt(138, 251)));
    // 20260929 ZJH 鼠标在控件里、却落在图外（留白带），或坐标是 NaN：只报尺寸，不报一个图外的坐标
    const QString strSize = QStringLiteral("底图 1001×600");
    CHECK(pyrU2.readoutText(-0.5, 10.0, true) == strSize);
    CHECK(pyrU2.readoutText(10.0, 1001.0, true) == strSize);   // 列恰好等于宽：已出界
    CHECK(pyrU2.readoutText(600.0, 10.0, true) == strSize);    // 行恰好等于高：已出界
    CHECK(pyrU2.readoutText(std::nan(""), 10.0, true) == strSize);
    // 20260929 ZJH 鼠标离开控件：只报尺寸（不挂着最后一个像素的值；HalconView 离开时同样只留尺寸）
    CHECK(pyrU2.readoutText(137.0, 251.0, false) == strSize);
    CHECK(pyrU2.readoutText(137.0, 251.0, false, QStringLiteral("输出")) == QStringLiteral("输出 1001×600"));   // 前缀可换

    // 20260929 ZJH int2 负数、real 小数：数值写法与 HalconView 的读数相同（pixelValueText）
    ImagePyramid pyrI2;
    REQUIRE(pyrI2.setImage(makeRampImage<qint16>("int2", -2000.0, 4.0), nullptr));
    CHECK(pyrI2.readoutText(0.2, 0.7, true) == QStringLiteral("底图 64×4 · x 0 y 0 · 灰度 -2000"));
    ImagePyramid pyrReal;
    REQUIRE(pyrReal.setImage(makeRampImage<float>("real", 0.5, 4.0), nullptr));
    CHECK(pyrReal.readoutText(1.0, 2.0, true) == QStringLiteral("底图 64×4 · x 2 y 1 · 灰度 264.5"));   // k = 1 × 64 + 2 = 66

    // 20260929 ZJH 三通道 uint2：「RGB a,b,c」三个原值（k = 66）
    const HalconCpp::HImage hoRgb = makeRampImage<quint16>("uint2", 40000.0, 4.0)
                                        .Compose3(makeRampImage<quint16>("uint2", 3000.0, 4.0),
                                                  makeRampImage<quint16>("uint2", 500.0, 4.0));
    ImagePyramid pyrRgb;
    REQUIRE(pyrRgb.setImage(hoRgb, nullptr));
    CHECK(pyrRgb.readoutText(1.0, 2.0, true) == QStringLiteral("底图 64×4 · x 2 y 1 · RGB 40264,3264,764"));

    // 20260929 ZJH 无图：空串（调用方据此清空标签），不许崩
    const ImagePyramid empty;
    CHECK(empty.readoutText(0.0, 0.0, true).isEmpty());
    CHECK(empty.readoutText(0.0, 0.0, false).isEmpty());
}

// 20260913 ZJH H1 P3：引擎选择的纯逻辑。GL 视图本身要 GL 上下文、进不了单元用例，
// 但「按什么规则选引擎」是纯函数，而且它承载着一条产品保证——**认不出的取值一律回落 halcon**，
// 让现场任何时候都能退回那条久经验证的路径。这条保证只有用例守得住
TEST_CASE("H1 P3: 引擎名解析——只有 gl 走新引擎，其余一律回落 halcon") {
    CHECK(viewEngineFromName(QStringLiteral("gl")) == ViewEngine::Gl);
    CHECK(viewEngineFromName(QStringLiteral("GL")) == ViewEngine::Gl);        // 大小写不敏感：现场手改配置不该因为大写失效
    CHECK(viewEngineFromName(QStringLiteral("halcon")) == ViewEngine::Halcon);
    // 20260913 ZJH 下面四条是回落保证：空串（缺键）、拼错、别的引擎名、带空格的值，全部回落 halcon
    CHECK(viewEngineFromName(QString()) == ViewEngine::Halcon);
    CHECK(viewEngineFromName(QStringLiteral("opengl")) == ViewEngine::Halcon);
    CHECK(viewEngineFromName(QStringLiteral("d3d")) == ViewEngine::Halcon);
    CHECK(viewEngineFromName(QStringLiteral(" gl ")) == ViewEngine::Halcon);
    // 20260913 ZJH 名字与枚举往返：写进配置的字符串必须能原样读回来，否则就是"改了设置不生效"
    CHECK(viewEngineFromName(QString::fromLatin1(viewEngineName(ViewEngine::Gl))) == ViewEngine::Gl);
    CHECK(viewEngineFromName(QString::fromLatin1(viewEngineName(ViewEngine::Halcon))) == ViewEngine::Halcon);
}
