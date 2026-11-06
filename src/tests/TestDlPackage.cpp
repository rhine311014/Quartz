// 20260930 ZJH P7a（设计 docs/superpowers/specs/2026-09-30-quartz-p7-dl-inference-design.md）：深度学习交付包底座。
// 清单校验（能读的读全、不能用的说清原因）；预处理逐步照抄姊妹项目（尺寸、通道、值域映射，16 位图不先压 8 位）；
// 模型缓存（CPU 上载 HALCON 自带的预训练分类器现场拼的包：没变不重载、推理可重复）；TensorRT 包不许上 CPU；结果区域映回原图坐标。
// 不依赖 GPU 与姊妹项目的目录（裁定 P7-i）；HALCON 自带模型不在就跳过（同 HALCON 例图的口径）
#include <doctest/doctest.h>
#include "DlPackage.h"

#include <HalconCpp.h>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QDateTime>
#include <QTemporaryDir>
#include <cmath>

using namespace quartz::tools::dl;

namespace {
// 20260930 ZJH 写一份清单（缺省是一个能用的 3 通道分类包；用例按需改字段）
QJsonObject baseManifest() {
    return QJsonObject{{QStringLiteral("qdl_version"), QStringLiteral("1")}, {QStringLiteral("name"), QStringLiteral("测试包")},
                       {QStringLiteral("kind"), QStringLiteral("classify")}, {QStringLiteral("weight_file"), QStringLiteral("model.hdl")},
                       {QStringLiteral("format"), QStringLiteral("hdl")}, {QStringLiteral("precision"), QStringLiteral("float32")},
                       {QStringLiteral("class_names"), QJsonArray{QStringLiteral("良品"), QStringLiteral("次品")}},
                       {QStringLiteral("input_width"), 64}, {QStringLiteral("input_height"), 48}, {QStringLiteral("input_channels"), 3},
                       {QStringLiteral("range_min"), -127}, {QStringLiteral("range_max"), 128}, {QStringLiteral("preprocess"), QString()},
                       {QStringLiteral("build_environment"), QJsonObject{{QStringLiteral("device_name"), QString()}, {QStringLiteral("tensorrt_version"), QString()}}}};
}
void writeJson(const QString& strPath, const QJsonObject& o) {
    QFile f(strPath);
    REQUIRE(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    f.write(QJsonDocument(o).toJson());
}
void touch(const QString& strPath) {
    QFile f(strPath);
    REQUIRE(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    f.write("x");
}
// 20260930 ZJH 一张灰度图：左半 0、右半 255（byte）或给定的 16 位值（uint2）
HalconCpp::HObject halfImage(const char* szType, int nW, int nH, int nRight) {
    using namespace HalconCpp;
    HObject hoImg, hoRect;
    GenImageConst(&hoImg, szType, nW, nH);                       // 全 0
    GenRectangle1(&hoRect, 0, nW / 2, nH - 1, nW - 1);            // 右半
    HObject hoPainted;
    PaintRegion(hoRect, hoImg, &hoPainted, nRight, "fill");       // 右半涂成 nRight
    return hoPainted;
}
}   // namespace

TEST_CASE("P7a 交付包清单: 能用的包读全字段；种类、格式、版本、权重、尺寸、值域、类别、预处理不对都说清原因") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strDir = tmp.path();
    touch(strDir + QStringLiteral("/model.hdl"));
    QJsonObject o = baseManifest();
    o.insert(QStringLiteral("anomaly_threshold"), 0.4833);
    o.insert(QStringLiteral("vram_infer_mib"), 512);
    writeJson(strDir + QStringLiteral("/manifest.json"), o);
    DlManifest m;
    QString strErr;
    REQUIRE_MESSAGE(readManifest(strDir, &m, &strErr), strErr.toStdString());
    CHECK(m.kind == DlKind::Classify);
    CHECK(m.lstClassNames == QStringList{QStringLiteral("良品"), QStringLiteral("次品")});
    CHECK(m.nWidth == 64);
    CHECK(m.nHeight == 48);
    CHECK(m.nChannels == 3);
    CHECK(m.dRangeMin == -127.0);
    CHECK(m.dRangeMax == 128.0);
    CHECK(m.bHasAnomalyThreshold);
    CHECK(m.dAnomalyThreshold == doctest::Approx(0.4833));
    CHECK(m.nVramInferMib == 512);
    CHECK_FALSE(m.needsGpu());   // fp32、没经 TensorRT：CPU 也能跑
    CHECK(m.weightPath().endsWith(QStringLiteral("/model.hdl")));
    // 没写异常阈值的包：标记为没有（异常节点据此报「包里没有阈值又没填」）
    writeJson(strDir + QStringLiteral("/manifest.json"), baseManifest());
    DlManifest mNoThr;
    REQUIRE(readManifest(strDir, &mNoThr, &strErr));
    CHECK_FALSE(mNoThr.bHasAnomalyThreshold);

    // 不能用的：每种一句原因（关键词核对，句子随界面语言）
    const auto failsWith = [&](const QJsonObject& bad, const char* szKey) {
        writeJson(strDir + QStringLiteral("/manifest.json"), bad);
        QString strWhy;
        DlManifest mm;
        CHECK_FALSE(readManifest(strDir, &mm, &strWhy));
        CAPTURE(strWhy.toStdString());
        CHECK(strWhy.contains(QString::fromUtf8(szKey)));
    };
    QJsonObject b = baseManifest(); b.insert(QStringLiteral("qdl_version"), QStringLiteral("2")); failsWith(b, "格式版本");
    b = baseManifest(); b.insert(QStringLiteral("kind"), QStringLiteral("ocr")); failsWith(b, "模型种类");
    b = baseManifest(); b.insert(QStringLiteral("format"), QStringLiteral("onnx")); failsWith(b, "ONNX");
    b = baseManifest(); b.insert(QStringLiteral("weight_file"), QStringLiteral("没有这个.hdl")); failsWith(b, "权重文件");
    b = baseManifest(); b.insert(QStringLiteral("input_width"), 0); failsWith(b, "输入尺寸");
    b = baseManifest(); b.insert(QStringLiteral("input_channels"), 4); failsWith(b, "通道数");
    b = baseManifest(); b.insert(QStringLiteral("range_max"), -127); failsWith(b, "值域");
    b = baseManifest(); b.insert(QStringLiteral("class_names"), QJsonArray{}); failsWith(b, "类别名");
    b = baseManifest(); b.insert(QStringLiteral("preprocess"), QStringLiteral("letterbox 114")); failsWith(b, "预处理");
    // 目录里没有清单
    QTemporaryDir empty;
    QString strWhy;
    DlManifest mm;
    CHECK_FALSE(readManifest(empty.path(), &mm, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("清单")));
    // TensorRT 包：精度 fp16 / int8 或 build_environment 带 TensorRT 版本
    DlManifest t;
    t.strPrecision = QStringLiteral("float16");
    CHECK(t.needsGpu());
    t.strPrecision = QStringLiteral("float32");
    t.strTensorRtVersion = QStringLiteral("10.12.0.36-12.9");
    CHECK(t.needsGpu());
}

TEST_CASE("P7a 预处理: 照抄姊妹项目——拉伸到输入尺寸、灰度复制成三通道、按值域线性映射；16 位图不先压 8 位；三通道喂单通道转灰度") {
    using namespace HalconCpp;
    DlManifest m;
    m.nWidth = 64; m.nHeight = 48; m.nChannels = 3; m.dRangeMin = -127.0; m.dRangeMax = 128.0;
    HObject hoOut;
    QString strErr;
    REQUIRE_MESSAGE(preprocess(halfImage("byte", 128, 96, 255), m, &hoOut, &strErr), strErr.toStdString());
    HTuple htW, htH, htCh, htType;
    GetImageSize(hoOut, &htW, &htH);
    CountChannels(hoOut, &htCh);
    GetImageType(hoOut, &htType);
    CHECK(htW.I() == 64);
    CHECK(htH.I() == 48);
    CHECK(htCh.I() == 3);
    CHECK(QString::fromUtf8(htType.S().Text()) == QStringLiteral("real"));
    HTuple htVal;
    GetGrayval(hoOut, 10, 5, &htVal);   // 左半：0 → min
    CHECK(htVal[0].D() == doctest::Approx(-127.0));
    GetGrayval(hoOut, 10, 60, &htVal);  // 右半：255 → max
    CHECK(htVal[0].D() == doctest::Approx(128.0));
    // 16 位：同一公式（系数 (max−min)/255 = 1，加 min）——510 → 383，超出值域也照喂（训练就是这么喂的）
    REQUIRE(preprocess(halfImage("uint2", 128, 96, 510), m, &hoOut, &strErr));
    GetGrayval(hoOut, 10, 60, &htVal);
    CHECK(htVal[0].D() == doctest::Approx(383.0));
    // 三通道喂单通道模型：先转灰度
    HObject hoGray = halfImage("byte", 128, 96, 255);
    HObject hoRgb;
    Compose3(hoGray, hoGray, hoGray, &hoRgb);
    m.nChannels = 1;
    REQUIRE(preprocess(hoRgb, m, &hoOut, &strErr));
    CountChannels(hoOut, &htCh);
    CHECK(htCh.I() == 1);
    // 通道对不上又不是 1↔3：说清楚
    HObject hoTwo;
    Compose2(hoGray, hoGray, &hoTwo);
    CHECK_FALSE(preprocess(hoTwo, m, &hoOut, &strErr));
    CHECK(strErr.contains(QStringLiteral("通道")));
}

TEST_CASE("P7a 模型缓存: HALCON 自带预训练分类器拼成包，CPU 上载入一次、没变不重载、推理结果可重复；TensorRT 包不许上 CPU") {
    using namespace HalconCpp;
    // 没载就推理：说清楚，不把空句柄交给 HALCON
    {
        DlModelCache cold;
        HTuple hvNone;
        QString strWhy;
        CHECK_FALSE(cold.apply(halfImage("byte", 8, 8, 255), &hvNone, &strWhy));
        CHECK(strWhy.contains(QStringLiteral("还没载入")));
    }
    const QString strHdl = qEnvironmentVariable("HALCONROOT") + QStringLiteral("/dl/pretrained_dl_classifier_compact.hdl");
    if (!QFile::exists(strHdl)) {   // 没装 HALCON 自带的深度学习模型：跳过（同 HALCON 例图的口径）
        MESSAGE("跳过：没有 " << strHdl.toStdString());
        return;
    }
    // 读模型自己的输入参数，照它写清单（姊妹项目导出时也是这么取的）
    HTuple hvModel, htW, htH, htC, htMin, htMax, htIds;
    ReadDlModel(HTuple(strHdl.toUtf8().constData()), &hvModel);
    GetDlModelParam(hvModel, "image_width", &htW);
    GetDlModelParam(hvModel, "image_height", &htH);
    GetDlModelParam(hvModel, "image_num_channels", &htC);
    GetDlModelParam(hvModel, "image_range_min", &htMin);
    GetDlModelParam(hvModel, "image_range_max", &htMax);
    GetDlModelParam(hvModel, "class_ids", &htIds);
    QJsonArray arrNames;
    for (Hlong i = 0; i < htIds.Length(); ++i) arrNames.append(QStringLiteral("类%1").arg(i));
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    REQUIRE(QFile::copy(strHdl, tmp.path() + QStringLiteral("/model.hdl")));
    QJsonObject o = baseManifest();
    o.insert(QStringLiteral("input_width"), static_cast<int>(htW.I()));
    o.insert(QStringLiteral("input_height"), static_cast<int>(htH.I()));
    o.insert(QStringLiteral("input_channels"), static_cast<int>(htC.I()));
    o.insert(QStringLiteral("range_min"), htMin.D());
    o.insert(QStringLiteral("range_max"), htMax.D());
    o.insert(QStringLiteral("class_names"), arrNames);
    writeJson(tmp.path() + QStringLiteral("/manifest.json"), o);
    DlManifest m;
    QString strErr;
    REQUIRE_MESSAGE(readManifest(tmp.path(), &m, &strErr), strErr.toStdString());

    DlModelCache cache;
    REQUIRE_MESSAGE(cache.ensure(m, DlDevice::Cpu, &strErr), strErr.toStdString());
    CHECK(cache.loadCount() == 1);
    CHECK(cache.deviceText().startsWith(QStringLiteral("CPU")));
    REQUIRE(cache.ensure(m, DlDevice::Cpu, &strErr));
    CHECK(cache.loadCount() == 1);   // 没变：不重载

    HObject hoPre;
    REQUIRE(preprocess(halfImage("byte", 200, 150, 255), m, &hoPre, &strErr));
    HTuple hvRes1, hvRes2, htIds1, htConf1, htIds2, htConf2;
    REQUIRE_MESSAGE(cache.apply(hoPre, &hvRes1, &strErr), strErr.toStdString());
    GetDictTuple(hvRes1, "classification_class_ids", &htIds1);
    GetDictTuple(hvRes1, "classification_confidences", &htConf1);
    REQUIRE(htIds1.Length() == htIds.Length());   // 每个类一个置信度
    double dSum = 0.0;
    for (Hlong i = 0; i < htConf1.Length(); ++i) dSum += htConf1[i].D();
    CHECK(dSum == doctest::Approx(1.0).epsilon(0.01));   // softmax：加起来是 1
    CHECK(htConf1[0].D() >= htConf1[htConf1.Length() - 1].D());   // 按置信度从高到低排
    REQUIRE(cache.apply(hoPre, &hvRes2, &strErr));
    GetDictTuple(hvRes2, "classification_class_ids", &htIds2);
    GetDictTuple(hvRes2, "classification_confidences", &htConf2);
    CHECK(htIds2[0].L() == htIds1[0].L());                     // 同一张图：同一个结论
    CHECK(htConf2[0].D() == doctest::Approx(htConf1[0].D()));

    // TensorRT 包（精度 fp16）选 CPU：拒绝并说清
    DlManifest mTrt = m;
    mTrt.strPrecision = QStringLiteral("float16");
    DlModelCache cacheTrt;
    CHECK_FALSE(cacheTrt.ensure(mTrt, DlDevice::Cpu, &strErr));
    CHECK(strErr.contains(QStringLiteral("TensorRT")));
    CHECK_FALSE(cacheTrt.loaded());
}

TEST_CASE("P7a 区域映回原图: 模型输入尺寸坐标的区域按拉伸比缩回裁剪图大小、再过裁剪矩阵回原图；整图只缩放") {
    using namespace HalconCpp;
    DlManifest m;
    m.nWidth = 64; m.nHeight = 48;
    // 先有一张原图：HALCON 的 clip_region（缺省开）把区域裁到进程迄今见过的最大图幅（见 TestShapeMatchMask），
    // 生产里原图总是先进来的，映回的区域落在原图里不会被裁；用例只跑本文件时最大图幅只有模型输入那么大，不先建原图会裁空
    // 20261106 ZJH 订正：裁剪范围按线程算（本线程第一次碰 HALCON 时抄全局值、之后只随本线程建的图长），不是全进程见过的最大图——这里先建图管用，是因为用例与算子在同一条线程上（见 TestRegionClipThread.cpp）
    HObject hoOriginal;
    GenImageConst(&hoOriginal, "byte", 400, 300);
    HObject hoRect;
    GenRectangle1(&hoRect, 10, 20, 19, 29);   // 输入坐标里 10×10 的方块
    // 单位基准下的框 (100, 200) ~ (243, 327)：裁剪图 128×144（列放大 2 倍、行放大 3 倍：宽高各自的比），左上角 (100, 200)
    HHomMat2D hoIdent;
    hoIdent.HomMat2dIdentity();
    DlCrop crop;
    QString strErr;
    REQUIRE_MESSAGE(cropRect1(hoOriginal, 100, 200, 243, 327, hoIdent, &crop, &strErr), strErr.toStdString());
    REQUIRE(crop.nWidth == 128);
    REQUIRE(crop.nHeight == 144);
    const HObject hoBack = regionToImage(hoRect, m, crop);
    HTuple htArea, htRow, htCol, htR1, htC1, htR2, htC2;
    AreaCenter(hoBack, &htArea, &htRow, &htCol);
    SmallestRectangle1(hoBack, &htR1, &htC1, &htR2, &htC2);
    CHECK(htArea.I() == 600);           // 面积 ×6（20 列 × 30 行）
    CHECK(htR1.I() == 100 + 30);        // 行：10×3 + 100
    CHECK(htC1.I() == 200 + 40);        // 列：20×2 + 200
    CHECK(htR2.I() == 100 + 59);        // 行：20×3 − 1 + 100
    CHECK(htC2.I() == 200 + 59);        // 列：30×2 − 1 + 200
    // 整图：只缩放、不平移（裁剪图坐标就是原图坐标）
    REQUIRE(wholeImage(hoOriginal, &crop, &strErr));
    const HObject hoWhole = regionToImage(hoRect, m, crop);   // 400×300 ← 64×48：列 ×6.25、行 ×6.25
    AreaCenter(hoWhole, &htArea, &htRow, &htCol);
    SmallestRectangle1(hoWhole, &htR1, &htC1, &htR2, &htC2);
    CHECK(htR1.I() == 63);              // 10 × 6.25 = 62.5：zoom_region 按像素格缩放，半格进位
    CHECK(htC1.I() == 125);             // 20 × 6.25
    CHECK(htR2.I() < 130);              // 没被平移到 (100, 200) 去
}

TEST_CASE("P7a 检测框裁剪: 单位基准逐像素拷贝；框伸出图外补 0、定义域补满；整图不裁") {
    using namespace HalconCpp;
    HObject hoImg, hoSq, hoPainted;
    GenImageConst(&hoImg, "byte", 64, 48);
    GenRectangle1(&hoSq, 10, 20, 12, 22);                 // 3×3 的亮块
    PaintRegion(hoSq, hoImg, &hoPainted, 200, "fill");
    HHomMat2D hoIdent;
    hoIdent.HomMat2dIdentity();
    DlCrop crop;
    QString strErr;
    REQUIRE_MESSAGE(cropRect1(hoPainted, 8, 18, 15, 25, hoIdent, &crop, &strErr), strErr.toStdString());
    CHECK_FALSE(crop.bWhole);
    CHECK(crop.nWidth == 8);    // 含两端：18 … 25
    CHECK(crop.nHeight == 8);
    HTuple htVal;
    GetGrayval(crop.hoImage, 2, 2, &htVal);   // 裁剪图 (2, 2) = 原图 (10, 20)
    CHECK(htVal[0].D() == doctest::Approx(200.0));
    GetGrayval(crop.hoImage, 4, 4, &htVal);   // 原图 (12, 22)：亮块的最后一格
    CHECK(htVal[0].D() == doctest::Approx(200.0));
    GetGrayval(crop.hoImage, 5, 5, &htVal);   // 原图 (13, 23)：亮块外
    CHECK(htVal[0].D() == doctest::Approx(0.0));
    GetGrayval(crop.hoImage, 1, 1, &htVal);
    CHECK(htVal[0].D() == doctest::Approx(0.0));
    // 框伸出图外：补 0，定义域是整张裁剪图（模型要整张图）
    REQUIRE(cropRect1(hoPainted, -5, -5, 10, 10, hoIdent, &crop, &strErr));
    CHECK(crop.nWidth == 16);
    CHECK(crop.nHeight == 16);
    HObject hoDom;
    GetDomain(crop.hoImage, &hoDom);
    HTuple htArea, htR, htC;
    AreaCenter(hoDom, &htArea, &htR, &htC);
    CHECK(htArea.I() == 256);
    GetGrayval(crop.hoImage, 0, 0, &htVal);   // 原图 (−5, −5)：图外
    CHECK(htVal[0].D() == doctest::Approx(0.0));
    // 框的两个角写反了也一样
    REQUIRE(cropRect1(hoPainted, 15, 25, 8, 18, hoIdent, &crop, &strErr));
    CHECK(crop.nWidth == 8);
    GetGrayval(crop.hoImage, 2, 2, &htVal);
    CHECK(htVal[0].D() == doctest::Approx(200.0));
    // 整图：不裁不转，尺寸就是原图
    REQUIRE(wholeImage(hoPainted, &crop, &strErr));
    CHECK(crop.bWhole);
    CHECK(crop.nWidth == 64);
    CHECK(crop.nHeight == 48);
}

TEST_CASE("P7a 检测框裁剪: 基准带旋转与平移时按基准摆正——裁出来的零件与画框时同一姿态，结果区域映回原图落在零件上") {
    using namespace HalconCpp;
    // 标准件坐标里一块 4×6 的不对称标记（行 20~23、列 30~35），框 (10, 20) ~ (40, 50)
    HObject hoMarkStd;
    GenRectangle1(&hoMarkStd, 20, 30, 23, 35);
    // 基准：绕 (50, 50) 转 30°，再平移 (10, −5)
    HHomMat2D hoBase;
    hoBase.HomMat2dIdentity();
    hoBase = hoBase.HomMat2dRotate(HTuple(0.5235987755982988), HTuple(50.0), HTuple(50.0)).HomMat2dTranslate(HTuple(10.0), HTuple(-5.0));
    // 当前图：把标记按基准变过去涂亮（像素口径，与 affine_trans_image 一致）
    HObject hoImg, hoMarkCur, hoPainted;
    GenImageConst(&hoImg, "byte", 120, 120);
    AffineTransRegion(hoMarkStd, &hoMarkCur, hoBase.ConvertToTuple(), "nearest_neighbor");
    PaintRegion(hoMarkCur, hoImg, &hoPainted, 255, "fill");
    DlCrop crop;
    QString strErr;
    REQUIRE_MESSAGE(cropRect1(hoPainted, 10, 20, 40, 50, hoBase, &crop, &strErr), strErr.toStdString());
    CHECK(crop.nWidth == 31);
    CHECK(crop.nHeight == 31);
    // 裁出来的标记应在裁剪图的 (10 … 13, 10 … 15)：与画框时同一姿态（转回来了）
    HObject hoFound;
    Threshold(crop.hoImage, &hoFound, 128, 255);
    HTuple htArea, htRow, htCol, htR1, htC1, htR2, htC2;
    AreaCenter(hoFound, &htArea, &htRow, &htCol);
    CHECK(htArea.I() >= 16);
    CHECK(htArea.I() <= 32);
    CHECK(std::abs(htRow.D() - 11.5) < 1.0);   // 中心 (11.5, 12.5)，允许 1 px 上下
    CHECK(std::abs(htCol.D() - 12.5) < 1.0);
    SmallestRectangle1(hoFound, &htR1, &htC1, &htR2, &htC2);
    CHECK((htC2.I() - htC1.I()) > (htR2.I() - htR1.I()));    // 仍是「宽大于高」：没转歪
    // 映回原图：裁剪图里找到的区域（假装模型输入 = 裁剪图大小）→ 原图，落在涂亮的标记上
    DlManifest m;
    m.nWidth = crop.nWidth;
    m.nHeight = crop.nHeight;
    const HObject hoBack = regionToImage(hoFound, m, crop);
    HTuple htAreaB, htRowB, htColB, htAreaM, htRowM, htColM;
    AreaCenter(hoBack, &htAreaB, &htRowB, &htColB);
    AreaCenter(hoMarkCur, &htAreaM, &htRowM, &htColM);
    CHECK(std::abs(htRowB.D() - htRowM.D()) < 1.0);
    CHECK(std::abs(htColB.D() - htColM.D()) < 1.0);
    HObject hoCommon;
    Intersection(hoBack, hoMarkCur, &hoCommon);
    HTuple htAreaC, htRowC, htColC;
    AreaCenter(hoCommon, &htAreaC, &htRowC, &htColC);
    CHECK(htAreaC.D() >= 0.6 * htAreaM.D());   // 大部分重合（旋转 + 最近邻各丢一圈边）
}

TEST_CASE("P7a 推理会话: 没选目录 / 种类不符 / 类别数不配套都在准备时说清；清单改了重读、模型没变不重载；类别号按模型的 class_ids 取名") {
    using namespace HalconCpp;
    DlSession s;
    QString strErr;
    CHECK_FALSE(s.prepare(QString(), DlKind::Classify, DlDevice::Cpu, &strErr));
    CHECK(strErr.contains(QStringLiteral("还没选")));
    // 种类不符：分类包拖进异常检测节点——读完清单就拒，不载模型
    QTemporaryDir fake;
    REQUIRE(fake.isValid());
    touch(fake.path() + QStringLiteral("/model.hdl"));
    writeJson(fake.path() + QStringLiteral("/manifest.json"), baseManifest());
    CHECK_FALSE(s.prepare(fake.path(), DlKind::Anomaly, DlDevice::Cpu, &strErr));
    CHECK(strErr.contains(QStringLiteral("分类")));
    CHECK(strErr.contains(QStringLiteral("异常检测")));
    CHECK(s.loadCount() == 0);

    const QString strHdl = qEnvironmentVariable("HALCONROOT") + QStringLiteral("/dl/pretrained_dl_classifier_compact.hdl");
    if (!QFile::exists(strHdl)) {
        MESSAGE("跳过：没有 " << strHdl.toStdString());
        return;
    }
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    REQUIRE(QFile::copy(strHdl, tmp.path() + QStringLiteral("/model.hdl")));
    const QString strManifest = tmp.path() + QStringLiteral("/manifest.json");
    // 清单改写后把修改时间往后拨，确保「清单改了」认得出（不靠两次写之间碰巧隔了一毫秒）
    int nBump = 0;
    const auto writeNames = [&](const QJsonArray& arr) {
        QJsonObject o = baseManifest();
        o.insert(QStringLiteral("input_width"), 224);
        o.insert(QStringLiteral("input_height"), 224);
        o.insert(QStringLiteral("class_names"), arr);
        writeJson(strManifest, o);
        QFile f(strManifest);
        REQUIRE(f.open(QIODevice::ReadWrite));
        REQUIRE(f.setFileTime(QDateTime::currentDateTime().addSecs(++nBump), QFileDevice::FileModificationTime));
    };
    // 模型 10 类、清单只写 2 个名字：包不配套
    writeNames(QJsonArray{QStringLiteral("良品"), QStringLiteral("次品")});
    CHECK_FALSE(s.prepare(tmp.path(), DlKind::Classify, DlDevice::Cpu, &strErr));
    CHECK(strErr.contains(QStringLiteral("不配套")));
    // 补齐 10 个名字：清单重读、模型不重载
    QJsonArray arrNames;
    for (int i = 0; i < 10; ++i) arrNames.append(QStringLiteral("类%1").arg(i));
    writeNames(arrNames);
    REQUIRE_MESSAGE(s.prepare(tmp.path(), DlKind::Classify, DlDevice::Cpu, &strErr), strErr.toStdString());
    CHECK(s.loadCount() == 1);
    CHECK(s.className(3) == QStringLiteral("类3"));
    CHECK(s.classIndex(3) == 3);
    CHECK(s.className(99) == QStringLiteral("99"));   // 模型里没有这个号：照号写，不张冠李戴
    CHECK(s.classIndex(99) == -1);
    // 换名字：再准备一次就用新名字；权重没动，不重载
    arrNames[0] = QStringLiteral("合格");
    writeNames(arrNames);
    REQUIRE(s.prepare(tmp.path(), DlKind::Classify, DlDevice::Cpu, &strErr));
    CHECK(s.className(0) == QStringLiteral("合格"));
    CHECK(s.loadCount() == 1);
    // 推理：预处理 + 推理一步到位
    HTuple hvRes, htIds;
    REQUIRE_MESSAGE(s.infer(halfImage("byte", 300, 200, 255), &hvRes, &strErr), strErr.toStdString());
    GetDictTuple(hvRes, "classification_class_ids", &htIds);
    CHECK(htIds.Length() == 10);

    // 类别号不是 0 … N−1 的模型：号按模型 class_ids 的位置对到清单名字，不拿号当下标。
    // 分类 / 检测模型的 class_ids 是只读派生值（写了报 #1302，姊妹项目 HalconTrainBackend.cpp:397），只有分割模型可写，拿它造
    const QString strSeg = qEnvironmentVariable("HALCONROOT") + QStringLiteral("/dl/pretrained_dl_segmentation_compact.hdl");
    if (!QFile::exists(strSeg)) {
        MESSAGE("跳过：没有 " << strSeg.toStdString());
        return;
    }
    QTemporaryDir tmp2;
    REQUIRE(tmp2.isValid());
    {
        HTuple hvModel, htNewIds, htNames;
        ReadDlModel(HTuple(strSeg.toUtf8().constData()), &hvModel);
        htNewIds.Append(0); htNewIds.Append(5); htNewIds.Append(9);
        htNames.Append("bg"); htNames.Append("a"); htNames.Append("b");
        SetDlModelParam(hvModel, "class_ids", htNewIds);   // 分割：先设号（定输出头），再设同样长度的名字
        SetDlModelParam(hvModel, "class_names", htNames);
        WriteDlModel(hvModel, HTuple((tmp2.path() + QStringLiteral("/model.hdl")).toUtf8().constData()));
    }
    QJsonObject o2 = baseManifest();
    o2.insert(QStringLiteral("kind"), QStringLiteral("segment"));
    o2.insert(QStringLiteral("input_width"), 500);
    o2.insert(QStringLiteral("input_height"), 500);
    o2.insert(QStringLiteral("class_names"), QJsonArray{QStringLiteral("背景"), QStringLiteral("划伤"), QStringLiteral("亮点")});
    writeJson(tmp2.path() + QStringLiteral("/manifest.json"), o2);
    DlSession s2;
    REQUIRE_MESSAGE(s2.prepare(tmp2.path(), DlKind::Segment, DlDevice::Cpu, &strErr), strErr.toStdString());
    CHECK(s2.classIdAt(1) == 5);
    CHECK(s2.classIdAt(2) == 9);
    CHECK(s2.classIndex(9) == 2);
    CHECK(s2.className(5) == QStringLiteral("划伤"));
    CHECK(s2.classIndex(1) == -1);   // 1 不是这个模型的号
    REQUIRE(s2.infer(halfImage("byte", 300, 200, 255), &hvRes, &strErr));
    HObject hoSeg;
    GetDictObject(&hoSeg, hvRes, "segmentation_image");
    HTuple htMin, htMax, htRange;
    MinMaxGray(hoSeg, hoSeg, 0, &htMin, &htMax, &htRange);
    const QList<double> lstIds{0.0, 5.0, 9.0};
    CHECK(lstIds.contains(htMin.D()));   // 类别图里只有这个模型的号
    CHECK(lstIds.contains(htMax.D()));
}
