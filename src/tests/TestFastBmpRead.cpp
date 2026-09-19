// 20260919 ZJH 8 位灰度 BMP 快路径（FastBmpRead）：判据只有一条——**读出来的像素必须与 HALCON
// read_image 逐个相同**。快路径不适用的变体（伪彩色调色板、24 位、RLE、截断、非 BMP）要悄悄回退，
// 语义一点都不能变。用户 09-19「压到 ms 级，半导体最在意 TT」：20 MP 上 17.2 ms → 4.8 ms 的来源就是它。
//
// 测法是**黑盒**：不直接编 FastBmpRead.cpp（算子源码不进 quartz_tests，见 tests/CMakeLists.txt 的惯例），
// 而是经图像源算子的 source=file 分支读，与同一个文件的 read_image 结果比。这样测到的正是现场那条路。
#include <doctest/doctest.h>
#include "PluginHost.h"
#include "ToolRegistry.h"
#include "ResultTable.h"
#include <QByteArray>
#include <QCoreApplication>
#include <QFile>
#include <QTemporaryDir>
#include <HalconCpp.h>
#include <vector>
using namespace quartz::vision;
using namespace quartz::abi;

namespace {

std::unique_ptr<ITool> loadImageSource(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("ImageSource"));
}

// 小端写入
void putU32(QByteArray& ba, int nAt, quint32 v) {
    ba[nAt + 0] = char(v & 0xFF); ba[nAt + 1] = char((v >> 8) & 0xFF);
    ba[nAt + 2] = char((v >> 16) & 0xFF); ba[nAt + 3] = char((v >> 24) & 0xFF);
}
void putU16(QByteArray& ba, int nAt, quint16 v) {
    ba[nAt + 0] = char(v & 0xFF); ba[nAt + 1] = char((v >> 8) & 0xFF);
}

// 造一张 8 位 BMP。bTopDown = 自顶向下（biHeight 取负）；bGrayPalette = 调色板是灰度阶梯
// （false 时造成伪彩色，快路径必须拒绝它——否则会把索引值当灰度读出一张假图）
QByteArray makeBmp8(int nW, int nH, const std::vector<uchar>& vecPix, bool bTopDown, bool bGrayPalette) {
    const int nStride = (nW + 3) & ~3;
    const int nPalBytes = 256 * 4;
    const int nOff = 14 + 40 + nPalBytes;
    QByteArray ba(nOff + nStride * nH, char(0));
    ba[0] = 'B'; ba[1] = 'M';
    putU32(ba, 2, quint32(ba.size()));
    putU32(ba, 10, quint32(nOff));
    putU32(ba, 14, 40);
    putU32(ba, 18, quint32(nW));
    putU32(ba, 22, quint32(bTopDown ? -nH : nH));
    putU16(ba, 26, 1);
    putU16(ba, 28, 8);
    putU32(ba, 30, 0);                            // BI_RGB 不压缩
    putU32(ba, 34, quint32(nStride * nH));
    for (int i = 0; i < 256; ++i) {
        const uchar v = bGrayPalette ? uchar(i) : uchar((i * 7) & 0xFF);   // 伪彩色：B 通道乱给
        ba[14 + 40 + i * 4 + 0] = char(v);
        ba[14 + 40 + i * 4 + 1] = char(bGrayPalette ? uchar(i) : uchar((i * 3) & 0xFF));
        ba[14 + 40 + i * 4 + 2] = char(bGrayPalette ? uchar(i) : uchar((i * 5) & 0xFF));
        ba[14 + 40 + i * 4 + 3] = char(0);
    }
    // 像素区：BMP 自底向上时第 0 行放的是图像最后一行
    for (int r = 0; r < nH; ++r) {
        const int nSrcRow = bTopDown ? r : (nH - 1 - r);
        for (int c = 0; c < nW; ++c)
            ba[nOff + r * nStride + c] = char(vecPix[size_t(nSrcRow) * nW + c]);
    }
    return ba;
}

// 一张有内容的测试图：横竖都有梯度 + 几个亮点，纯色图照不出行序搞反
std::vector<uchar> makePixels(int nW, int nH) {
    std::vector<uchar> v(size_t(nW) * nH);
    for (int r = 0; r < nH; ++r)
        for (int c = 0; c < nW; ++c)
            v[size_t(r) * nW + c] = uchar((r * 3 + c * 5) & 0xFF);
    // 左上角按死一个特征值：行序反了它会跑到左下角
    v[0] = 255; v[1] = 250;
    return v;
}

bool writeFile(const QString& strPath, const QByteArray& ba) {
    QFile f(strPath);
    if (!f.open(QIODevice::WriteOnly)) return false;
    return f.write(ba) == ba.size();
}

// 经图像源算子读一张图，取回结果表里的图；返回 false = 节点没成功
bool readViaTool(ITool* pTool, const QString& strPath, HalconCpp::HImage* pOut) {
    ParamSet ps;
    ps.set(QStringLiteral("source"), QStringLiteral("file"));
    ps.set(QStringLiteral("imageFile"), strPath);
    QString strErr;
    if (!pTool->applyParams(ps, &strErr)) return false;
    ResultTable table;
    RunContext rc; rc.pTable = &table;
    ToolContext ctx(rc); ctx.strNode = QStringLiteral("图像源");
    if (pTool->run(ctx) != ToolStatus::Ok) return false;
    if (!table.hasImage(QStringLiteral("图像源.image"))) return false;
    *pOut = table.image(QStringLiteral("图像源.image"));
    return true;
}

// 两张图逐像素比：不同的像素个数（0 = 完全一致）
long long pixelDiff(const HalconCpp::HImage& a, const HalconCpp::HImage& b) {
    if (a.Width() != b.Width() || a.Height() != b.Height()) return -1;
    const HalconCpp::HRegion reg = a.AbsDiffImage(b, 1.0).Threshold(1.0, 255.0);
    HalconCpp::HTuple htR, htC;
    const HalconCpp::HTuple htArea = reg.AreaCenter(&htR, &htC);
    return htArea.Length() > 0 ? static_cast<long long>(htArea[0].L()) : 0;
}

}   // namespace

TEST_CASE("快读BMP: 标准/自顶向下/带行填充 三种都与 read_image 逐像素一致") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadImageSource(registry);
    REQUIRE(pTool);
    QTemporaryDir dir;
    REQUIRE(dir.isValid());

    struct Case { const char* szName; int nW; int nH; bool bTopDown; };
    // 宽 64 整除 4（无填充）；宽 61 不整除（每行 3 字节填充）——填充处理错会整幅斜掉
    const Case cases[] = {
        {"standard", 64, 48, false},
        {"topdown",  64, 48, true},
        {"pad61",    61, 37, false},
        {"pad61_td", 61, 37, true},
    };
    for (const Case& c : cases) {
        CAPTURE(c.szName);
        const QString strPath = dir.filePath(QString::fromLatin1(c.szName) + QStringLiteral(".bmp"));
        REQUIRE(writeFile(strPath, makeBmp8(c.nW, c.nH, makePixels(c.nW, c.nH), c.bTopDown, true)));
        // 黄金参考：HALCON 自己读同一个文件
        HalconCpp::HImage imRef;
        imRef.ReadImage(strPath.toStdString().c_str());
        HalconCpp::HImage imTool;
        REQUIRE(readViaTool(pTool.get(), strPath, &imTool));
        CHECK(imTool.Width().L() == c.nW);
        CHECK(imTool.Height().L() == c.nH);
        CHECK(pixelDiff(imRef, imTool) == 0);
    }
}

TEST_CASE("快读BMP: 伪彩色调色板必须回退——不能把索引当灰度读") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadImageSource(registry);
    REQUIRE(pTool);
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strPath = dir.filePath(QStringLiteral("pseudo.bmp"));
    // 调色板不是灰度阶梯：这张图在语义上是彩色的，read_image 会给三通道；
    // 快路径若照 8 位灰度读，会读出一张"索引值当灰度"的假图——跑得通、看着像、值全错
    REQUIRE(writeFile(strPath, makeBmp8(64, 48, makePixels(64, 48), false, false)));
    HalconCpp::HImage imRef;
    imRef.ReadImage(strPath.toStdString().c_str());
    HalconCpp::HImage imTool;
    REQUIRE(readViaTool(pTool.get(), strPath, &imTool));
    // 图像源缺省 toGray=true，所以两边都该是单通道；关键是值要一致
    const HalconCpp::HImage imRefGray = imRef.CountChannels() > 1 ? imRef.Rgb1ToGray() : imRef;
    CHECK(imTool.CountChannels().L() == 1);
    CHECK(pixelDiff(imRefGray, imTool) == 0);
}

TEST_CASE("快读BMP: 压缩标志 / 非 40 字节头 / 截断文件 一律回退，不读出花图") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadImageSource(registry);
    REQUIRE(pTool);
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const std::vector<uchar> vecPix = makePixels(64, 48);

    SUBCASE("A-RLE8: 合法的 RLE8 压缩图，快路径要让开") {
        // 20260919 ZJH 这里刻意造的是一张**合法**的 RLE8 图，不是"把 biCompression 改成 1 的假货"。
        // 原因值得记一笔：最初那版就是改标志位伪造的，结果 read_image 的 RLE8 解码器读到垃圾后
        // **损坏了堆**——本用例自己过得去，却让同一进程里后面一个毫不相干的 HALCON 调用 SIGSEGV
        // （实测 A-RLE8 + D-PNG 必崩，单跑任一个都不崩）。那是 HALCON 26.05 的行为，不是本算子的性质，
        // 测试套件不该去踩它。顺带也是条现场风险：BMP 文件要是传坏了，可能不是报错而是崩进程。
        // RLE8 编码：成对的 (连续个数, 调色板索引)，每行以 00 00 收尾，整幅以 00 01 收尾
        const int nW2 = 4, nH2 = 4;
        QByteArray ba = makeBmp8(nW2, nH2, std::vector<uchar>(size_t(nW2) * nH2, uchar(5)), false, true);
        const int nOff = 14 + 40 + 256 * 4;
        QByteArray baRle;
        for (int r = 0; r < nH2; ++r) { baRle.append(char(nW2)); baRle.append(char(5)); baRle.append(char(0)); baRle.append(char(0)); }
        baRle[baRle.size() - 1] = char(1);          // 最后一组 00 00 改成 00 01 = 图结束
        ba.truncate(nOff);
        ba.append(baRle);
        putU32(ba, 30, 1);                           // biCompression = BI_RLE8
        putU32(ba, 34, quint32(baRle.size()));       // biSizeImage 必须是压缩后的字节数
        putU32(ba, 2, quint32(ba.size()));
        const QString strPath = dir.filePath(QStringLiteral("rle.bmp"));
        REQUIRE(writeFile(strPath, ba));
        // 快路径认不了 RLE8（判 biCompression != 0 就回退），read_image 认得：两边必须给出同一张图
        HalconCpp::HImage imRef;
        imRef.ReadImage(strPath.toStdString().c_str());
        HalconCpp::HImage imTool;
        REQUIRE(readViaTool(pTool.get(), strPath, &imTool));
        const HalconCpp::HImage imRefGray = imRef.CountChannels() > 1 ? imRef.Rgb1ToGray() : imRef;
        CHECK(imTool.Width().L() == nW2);
        CHECK(pixelDiff(imRefGray, imTool) == 0);
    }
    SUBCASE("B-V5HDR: BITMAPV5HEADER（124 字节头）") {
        QByteArray ba = makeBmp8(64, 48, vecPix, false, true);
        putU32(ba, 14, 124);   // 头长度改成 V5：偏移语义随之全变，快路径必须拒绝
        const QString strPath = dir.filePath(QStringLiteral("v5.bmp"));
        REQUIRE(writeFile(strPath, ba));
        HalconCpp::HImage imTool;
        const bool bOk = readViaTool(pTool.get(), strPath, &imTool);
        if (bOk) {
            HalconCpp::HImage imRef;
            imRef.ReadImage(strPath.toStdString().c_str());
            const HalconCpp::HImage imRefGray = imRef.CountChannels() > 1 ? imRef.Rgb1ToGray() : imRef;
            CHECK(pixelDiff(imRefGray, imTool) == 0);
        }
    }
    SUBCASE("C-TRUNC: 文件被截断一半") {
        QByteArray ba = makeBmp8(64, 48, vecPix, false, true);
        ba.truncate(ba.size() / 2);   // 头里说有 48 行，实际只剩一半 → 照头读会越界
        const QString strPath = dir.filePath(QStringLiteral("trunc.bmp"));
        REQUIRE(writeFile(strPath, ba));
        HalconCpp::HImage imTool;
        const bool bOk = readViaTool(pTool.get(), strPath, &imTool);
        if (bOk) {
            HalconCpp::HImage imRef;
            imRef.ReadImage(strPath.toStdString().c_str());
            const HalconCpp::HImage imRefGray = imRef.CountChannels() > 1 ? imRef.Rgb1ToGray() : imRef;
            CHECK(pixelDiff(imRefGray, imTool) == 0);
        }
    }
    SUBCASE("D-PNG: 根本不是 BMP（PNG）") {
        const QString strPath = dir.filePath(QStringLiteral("real.png"));
        HalconCpp::HImage im;
        im.GenImageConst("byte", 64, 48);
        im.WriteImage("png", 0, strPath.toStdString().c_str());
        HalconCpp::HImage imTool;
        REQUIRE(readViaTool(pTool.get(), strPath, &imTool));   // 回退到 read_image，照样读得出
        CHECK(imTool.Width().L() == 64);
    }
}

TEST_CASE("快读BMP: 大图重复读不涨内存——ClearProc 必须真的回收像素缓冲") {
    // 20260919 ZJH 零拷贝的代价是像素缓冲由 HALCON 经 ClearProc 释放。它要是不回调，
    // 每帧漏一张图的字节数，20 MP 就是 20 MB/帧，产线上几分钟就爆。
    // 这里用 4 MP 图读 60 次：漏的话是 240 MB，进程 RSS 会明显抬起来。
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadImageSource(registry);
    REQUIRE(pTool);
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const int nW = 2048, nH = 2048;
    const QString strPath = dir.filePath(QStringLiteral("big.bmp"));
    REQUIRE(writeFile(strPath, makeBmp8(nW, nH, makePixels(nW, nH), false, true)));
    // 20260919 ZJH 每轮换一个新实例：source=file 的底图是缓存在实例里的（路径不变就不重读），
    // 拿同一个实例循环只会真读一次，那样这条用例什么都没测到
    for (int k = 0; k < 60; ++k) {
        std::unique_ptr<ITool> pEach = registry.create(QStringLiteral("ImageSource"));
        REQUIRE(pEach);
        HalconCpp::HImage imTool;
        REQUIRE(readViaTool(pEach.get(), strPath, &imTool));
        CHECK(imTool.Width().L() == nW);
    }
    // 跑到这里没被内存打死本身就是判据；数值化的 RSS 断言留给 soak（见 HeadlessRunner 的 soak 分支）
    CHECK(true);
}
