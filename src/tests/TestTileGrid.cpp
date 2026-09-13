// 20260913 ZJH H1 P1：瓦片金字塔的纯逻辑 + HALCON 取像素。
// 这一组用例照的是「会算错却看不出来」的那部分（设计 §2 D-2/D-3/D-5）：
//   ① 层尺寸必须是 ceil 而不是整除（奇数宽整除会逐层丢右边一列，总览图右侧缺一条零件边缘）；
//   ② 选层取两轴比值的**较小**者（取较大者会欠采样，在量测界面上等于把一行缺陷抹掉）；
//   ③ 可视矩形正好落在瓦片边界上时不许多取一排瓦片（白传一整排）；
//   ④ 取瓦片像素必须按 HALCON 给的真实行间距与起始偏移来，像素级比对是唯一照得出偏移错的判据。
// GL 那一半（纹理上传、绘制、LRU）不在这里：单元用例进程没有 GL 上下文，那部分由一次性 bench 程序 + GUI 冒烟覆盖。
#include <doctest/doctest.h>
#include "ImagePyramid.h"
#include "ImageViewPorts.h"   // 20260913 ZJH H1 P3：引擎名解析（纯函数，不需要 GL 上下文）
#include "TileGrid.h"
#include <QByteArray>
#include <QPoint>
#include <QSize>
#include <QString>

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

TEST_CASE("ImagePyramid: 像素逐字节对得上，层懒建，非 8 位明确拒绝") {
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

    // 20260913 ZJH 非 8 位必须在 setImage 就拒绝（设计 §7 第四条：不支持就报错，绝不默默画错——
    // 16 位图按 1 字节步长读会画出"半张噪声"，现场会以为是相机坏了）
    HalconCpp::HImage hoU2;
    hoU2.GenImageConst("uint2", 64, 64);
    ImagePyramid pyr16;
    CHECK_FALSE(pyr16.setImage(hoU2, &strErr));
    CHECK_FALSE(strErr.isEmpty());
    CHECK_FALSE(pyr16.valid());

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

    quint8 arrPixel[3] = {0, 0, 0};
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
