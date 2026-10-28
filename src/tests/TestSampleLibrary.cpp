// 20261027 ZJH A3-a3a（设计 docs/superpowers/specs/2026-10-27-quartz-a3-sample-library-design.md 裁定 A3-1…A3-3）：样本库——
// 读写往返（OK/、NG/ + index.json）、与盘上对账（文件没了丢、人手拷进来的补）、来源查重、名字不撞、门槛三种 × 边界、样本目录拼法、图集能直接读
#include <doctest/doctest.h>
#include "BaseTransform.h"   // 20261027 ZJH A3：输入基准六元组
#include "ImageSet.h"
#include "ParamSet.h"        // 20261027 ZJH A3：取图参数从节点参数读
#include "SampleCrop.h"      // 20261027 ZJH A3：从试跑结果裁「送进模型的那张图」
#include "SampleLibrary.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <HalconCpp.h>

using namespace quartz::ui;

namespace {
// 20261027 ZJH 一张小图（byte）
HalconCpp::HImage smallImage(int nValue) {
    HalconCpp::HImage img;
    img.GenImageConst("byte", 64, 48);
    return img.ScaleImage(0.0, static_cast<double>(nValue));
}
}   // namespace

TEST_CASE("A3-a3a sample library: add OK and NG, index round trip, source lookup, unique names, reconcile with the disk, readable as an image set") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strDir = tmp.path() + QStringLiteral("/assets/工位1/samples/分类");
    SampleLibrary lib(strDir);
    QString strErr;
    CHECK(lib.load(&strErr));   // 20261027 ZJH 目录还没有：空库、不算错
    CHECK(lib.items().isEmpty());
    QString strP1, strP2, strP3;
    REQUIRE(lib.add(smallImage(10), true, QStringLiteral("D:/images/2026-10-27/工位1/OK/a.png"), &strP1, &strErr));
    REQUIRE(lib.add(smallImage(20), true, QString(), &strP2, &strErr));
    REQUIRE(lib.add(smallImage(30), false, QStringLiteral("D:/images/2026-10-27/工位1/NG/b.png"), &strP3, &strErr));
    CHECK(strP1 != strP2);   // 20261027 ZJH 同一毫秒里也不撞
    CHECK(QFileInfo(strP1).dir().dirName() == QStringLiteral("OK"));
    CHECK(QFileInfo(strP3).dir().dirName() == QStringLiteral("NG"));
    CHECK(strP1.endsWith(QStringLiteral(".png")));
    CHECK(QFileInfo::exists(strP1));
    CHECK(QFileInfo::exists(strP3));
    CHECK(lib.count(true) == 2);
    CHECK(lib.count(false) == 1);
    CHECK(lib.hasSource(QStringLiteral("D:/images/2026-10-27/工位1/OK/a.png")));
    CHECK(lib.hasSource(QStringLiteral("d:/images/2026-10-27/工位1/ok/a.png")));   // 20261027 ZJH Windows 路径不分大小写
    CHECK_FALSE(lib.hasSource(QString()));
    REQUIRE(lib.save(&strErr));
    // 20261027 ZJH 读回：同样的三条、来源还在
    SampleLibrary back(strDir);
    REQUIRE(back.load(&strErr));
    REQUIRE(back.items().size() == 3);
    CHECK(back.count(true) == 2);
    CHECK(back.hasSource(QStringLiteral("D:/images/2026-10-27/工位1/NG/b.png")));
    CHECK(back.items().at(0).nTsMs > 0);
    // 20261027 ZJH 图集能直接读（OK/、NG/ 子目录认原判定，index.json 同格式）
    ImageSet set;
    REQUIRE(scanImageSet(strDir, &set, &strErr));
    REQUIRE(applyIndexJson(&set, &strErr));
    CHECK(set.vecEntries.size() == 3);
    int nOkHint = 0;
    for (const ImageSetEntry& e : set.vecEntries) nOkHint += e.nHint == 1 ? 1 : 0;
    CHECK(nOkHint == 2);
    // 20261027 ZJH 与盘上对账：删掉一张、人手拷进一张 NG——读回认盘上的
    REQUIRE(QFile::remove(strP2));
    REQUIRE(QFile::copy(strP3, strDir + QStringLiteral("/NG/hand_copied.png")));
    SampleLibrary rec(strDir);
    REQUIRE(rec.load(&strErr));
    CHECK(rec.count(true) == 1);
    CHECK(rec.count(false) == 2);
    // 20261027 ZJH 索引读坏了：交回假、照样按盘上的图交回
    {
        QFile f(lib.indexPath());
        REQUIRE(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write("{ not json");
    }
    SampleLibrary bad(strDir);
    CHECK_FALSE(bad.load(&strErr));
    CHECK(bad.count(true) == 1);
    CHECK(bad.count(false) == 2);
}

TEST_CASE("A3-a3a sample library: 4-channel and real images go to TIFF, leftovers of a half-written image in .tmp are not samples and are cleaned on load") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strDir = tmp.path() + QStringLiteral("/s");
    SampleLibrary lib(strDir);
    QString strErr;
    REQUIRE(lib.load(&strErr));
    // 20261027 ZJH 4 通道 byte（HALCON 写 PNG 会抛）与 real 图：都存 TIFF、读回通道数 / 类型不变
    HalconCpp::HImage hoC1 = smallImage(40), hoRgba;
    hoRgba = hoC1.Compose4(smallImage(50), smallImage(60), smallImage(70));
    QString strP4, strPr;
    REQUIRE_MESSAGE(lib.add(hoRgba, true, QString(), &strP4, &strErr), strErr.toStdString());
    CHECK(strP4.endsWith(QStringLiteral(".tif")));
    HalconCpp::HImage hoBack;
    hoBack.ReadImage(strP4.toUtf8().constData());
    CHECK(hoBack.CountChannels().L() == 4);
    REQUIRE_MESSAGE(lib.add(smallImage(80).ConvertImageType("real"), false, QString(), &strPr, &strErr), strErr.toStdString());
    CHECK(strPr.endsWith(QStringLiteral(".tif")));
    // 20261027 ZJH RGB byte 照旧 PNG
    QString strP3;
    REQUIRE(lib.add(hoC1.Compose3(smallImage(1), smallImage(2)), true, QString(), &strP3, &strErr));
    CHECK(strP3.endsWith(QStringLiteral(".png")));
    // 20261027 ZJH 临时文件不在 OK/、NG/ 里（写完就没了）
    CHECK(QDir(strDir + QStringLiteral("/OK")).entryList(QDir::Files).size() == 2);
    CHECK(QDir(strDir + QStringLiteral("/.tmp")).entryList(QDir::Files).isEmpty());
    REQUIRE(lib.save(&strErr));
    // 20261027 ZJH 上次写到一半留下的（断电）：不算样本；加载只读不删，下一次加的时候清掉
    {
        QFile f(strDir + QStringLiteral("/.tmp/OK_20261027_000000_000.png"));
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write("half");
    }
    SampleLibrary back(strDir);
    REQUIRE(back.load(&strErr));
    CHECK(back.count(true) == 2);
    CHECK(back.count(false) == 1);
    CHECK(QDir(strDir + QStringLiteral("/.tmp")).entryList(QDir::Files).size() == 1);
    QString strP5;
    REQUIRE(back.add(smallImage(90), true, QString(), &strP5, &strErr));
    CHECK(QDir(strDir + QStringLiteral("/.tmp")).entryList(QDir::Files).isEmpty());
}

TEST_CASE("A3 sample crop: whole image is the input (own pixels), the box is cropped in reference coordinates following the input base, missing input and a box pushed out of the image are refused") {
    // 20261027 ZJH 输入图 200 × 100：像素 = (行 + 2 × 列) mod 256（每处值都不同，核位置）
    HalconCpp::HImage hoIn;
    hoIn.GenImageConst("byte", 200, 100);
    for (int r = 0; r < 100; ++r) {
        for (int c = 0; c < 200; ++c) hoIn.SetGrayval(r, c, (r + 2 * c) % 256);
    }
    const auto fnPix = [](const HalconCpp::HImage& img, int r, int c) { return static_cast<int>(img.GetGrayval(r, c).D()); };
    QHash<QString, HalconCpp::HImage> images;
    images.insert(QStringLiteral("图像源.image"), hoIn);
    // 20261027 ZJH 参数：没写的键按规格缺省（图像源.image、整图）
    quartz::abi::ParamSet params;
    SampleCropParams p = sampleCropParamsOf(params);
    CHECK(p.strImageFrom == QStringLiteral("图像源.image"));
    CHECK(p.bWhole);
    HalconCpp::HImage hoOut;
    QString strWhy;
    REQUIRE_MESSAGE(sampleCropOf(p, images, {}, &hoOut, &strWhy), strWhy.toStdString());
    CHECK(hoOut.Width().I() == 200);
    CHECK(fnPix(hoOut, 37, 81) == fnPix(hoIn, 37, 81));
    hoIn.SetGrayval(37, 81, 1);   // 20261027 ZJH 自有像素：改源不改样本
    CHECK(fnPix(hoOut, 37, 81) == (37 + 2 * 81) % 256);
    hoIn.SetGrayval(37, 81, (37 + 2 * 81) % 256);
    // 20261027 ZJH 矩形框（含两端）+ 基准平移 (行 5, 列 7)：裁剪图 (r, c) = 输入图 (r1 + 5 + r, c1 + 7 + c)
    params.set(QStringLiteral("region"), QStringLiteral("rect"));
    params.set(QStringLiteral("roi"), QVariantMap{{QStringLiteral("r1"), 10.0}, {QStringLiteral("c1"), 20.0}, {QStringLiteral("r2"), 39.0}, {QStringLiteral("c2"), 69.0}});
    params.set(QStringLiteral("imageFrom"), QStringLiteral("预处理.image"));
    p = sampleCropParamsOf(params);
    CHECK_FALSE(p.bWhole);
    CHECK(p.strImageFrom == QStringLiteral("预处理.image"));
    CHECK_FALSE(sampleCropOf(p, images, {}, &hoOut, &strWhy));   // 20261027 ZJH 这一轮没有它的输入图
    CHECK(strWhy.contains(QStringLiteral("预处理.image")));
    {
        // 20261027 ZJH 写了但为空：照原样（同插件 DlCommonParams::read——插件报没有输入图，这里也取不到），不退回缺省
        quartz::abi::ParamSet psEmpty;
        psEmpty.set(QStringLiteral("imageFrom"), QString());
        CHECK(sampleCropParamsOf(psEmpty).strImageFrom.isEmpty());
        CHECK_FALSE(sampleCropOf(sampleCropParamsOf(psEmpty), images, {}, &hoOut, &strWhy));
    }
    images.insert(QStringLiteral("预处理.image"), hoIn);
    HalconCpp::HHomMat2D hoShift;
    hoShift = hoShift.HomMat2dTranslate(5.0, 7.0);
    REQUIRE_MESSAGE(sampleCropOf(p, images, quartz::abi::homToTuple(hoShift), &hoOut, &strWhy), strWhy.toStdString());
    CHECK(hoOut.Width().I() == 50);
    CHECK(hoOut.Height().I() == 30);
    CHECK(fnPix(hoOut, 0, 0) == fnPix(hoIn, 15, 27));
    CHECK(fnPix(hoOut, 29, 49) == fnPix(hoIn, 44, 76));
    // 20261027 ZJH 没给基准 = 单位阵
    REQUIRE(sampleCropOf(p, images, {}, &hoOut, &strWhy));
    CHECK(fnPix(hoOut, 0, 0) == fnPix(hoIn, 10, 20));
    // 20261027 ZJH 基准把框的中心推出图外（零件缺失 / 偏位）：不收
    HalconCpp::HHomMat2D hoFar;
    hoFar = hoFar.HomMat2dTranslate(0.0, 300.0);
    CHECK_FALSE(sampleCropOf(p, images, quartz::abi::homToTuple(hoFar), &hoOut, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("图外")));
}

TEST_CASE("A3-a3a sample gate: anomaly needs 20 OK, classify 10 OK and 10 NG, segment 10 NG; the text says what is missing") {
    CHECK(sampleKindOf(QStringLiteral("DlAnomaly")) == SampleKind::Anomaly);
    CHECK(sampleKindOf(QStringLiteral("DlClassify")) == SampleKind::Classify);
    CHECK(sampleKindOf(QStringLiteral("DlSegment")) == SampleKind::Segment);
    CHECK(sampleKindOf(QStringLiteral("Ocr")) == SampleKind::None);
    SampleGate g = sampleGate(SampleKind::Anomaly, 19, 0);
    CHECK_FALSE(g.bReady);
    CHECK(g.nOkNeed == 20);
    CHECK(g.strText.contains(QStringLiteral("还差 1 张")));
    CHECK(sampleGate(SampleKind::Anomaly, 20, 0).bReady);
    g = sampleGate(SampleKind::Classify, 10, 9);
    CHECK_FALSE(g.bReady);
    CHECK(g.strText.contains(QStringLiteral("NG 1 张")));
    CHECK_FALSE(sampleGate(SampleKind::Classify, 9, 10).bReady);
    CHECK(sampleGate(SampleKind::Classify, 10, 10).bReady);
    CHECK_FALSE(sampleGate(SampleKind::Segment, 50, 9).bReady);
    CHECK(sampleGate(SampleKind::Segment, 0, 10).bReady);
    CHECK_FALSE(sampleGate(SampleKind::None, 100, 100).bReady);
    CHECK(sampleGate(SampleKind::Anomaly, 25, 0).strText.contains(QStringLiteral("够了")));
}

TEST_CASE("A3-a3a sample directory: recipes / asset prefix / station / samples / node; an empty prefix falls back to assets") {
    CHECK(sampleDirOf(QStringLiteral("C:/q/recipes"), QStringLiteral("assets/φ8"), QStringLiteral("工位1"), QStringLiteral("分类"))
          == QStringLiteral("C:/q/recipes/assets/φ8/工位1/samples/分类"));
    CHECK(sampleDirOf(QStringLiteral("C:/q/recipes"), QString(), QStringLiteral("工位1"), QStringLiteral("分类"))
          == QStringLiteral("C:/q/recipes/assets/工位1/samples/分类"));
    // 20261027 ZJH A3 评审二：节点名当一段目录名——非法字符换下划线、结尾点与空格去掉、.. 不许往上走
    CHECK(sampleNodeSegment(QStringLiteral("分类")) == QStringLiteral("分类"));
    CHECK(sampleNodeSegment(QStringLiteral("a/b:c*?")) == QStringLiteral("a_b_c__"));
    CHECK(sampleNodeSegment(QStringLiteral("x. ")) == QStringLiteral("x"));
    CHECK(sampleNodeSegment(QStringLiteral("..")) == QStringLiteral("_"));
    CHECK(sampleDirOf(QStringLiteral("C:/q/recipes"), QStringLiteral("assets"), QStringLiteral("工位1"), QStringLiteral("../../x"))
          == QStringLiteral("C:/q/recipes/assets/工位1/samples/.._.._x"));
}
