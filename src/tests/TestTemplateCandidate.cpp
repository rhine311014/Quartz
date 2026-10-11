// 20261011 ZJH Q2c-T5：模板候选的用例（设计 §6.1）。新名不覆盖、没改的沿用、清空置空、源 png 直接拷、
// 原点换算、多模板写 origin、BV 按内容命名、灰度匹配模型文件带标签、丢弃删干净不碰别的。
#include <doctest/doctest.h>
#include "PluginHost.h"
#include "TemplateCandidate.h"
#include "ToolRegistry.h"
#include "TrainKinds.h"

#include <HalconCpp.h>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QRegularExpression>
#include <QUuid>

using namespace quartz;
using namespace quartz::vision;
using namespace quartz::ui;
using namespace HalconCpp;

namespace {
ToolRegistry& candReg() {
    static ToolRegistry s;
    static bool bLoaded = false;
    if (!bLoaded) {
        PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s);
        bLoaded = true;
    }
    return s;
}
// 20261011 ZJH 临时 recipes 目录
struct CandDir {
    QString strDir = QDir::tempPath() + QStringLiteral("/quartz_tplcand_") + QUuid::createUuid().toString(QUuid::WithoutBraces);
    CandDir() { QDir().mkpath(strDir); }
    ~CandDir() { QDir(strDir).removeRecursively(); }
    QString abs(const QString& strRel) const { return strDir + QLatin1Char('/') + strRel; }
};
QVariantMap candRoi(double r1, double c1, double r2, double c2) { return {{"r1", r1}, {"c1", c1}, {"r2", r2}, {"c2", c2}}; }
HImage candImage() {
    HImage img;
    img.GenImageConst("byte", 100, 120);
    return img.ScaleImage(0.0, 40.0);
}
TemplateEntry candEntry(const QString& strNode, const QString& strType, TrainKind eKind) {
    TemplateEntry e;
    e.eKind = eKind;
    e.strStation = QStringLiteral("工位1");
    e.strNode = strNode;
    e.strToolType = strType;
    return e;
}
TrainKeys keysOf(const QString& strType) { return trainKeysOf(strType, candReg().paramSpecs(strType)); }
const QDateTime kNow(QDate(2026, 10, 11), QTime(8, 15, 0));
QByteArray readAll(const QString& strPath) {
    QFile f(strPath);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
}   // namespace

TEST_CASE("Q2c-T5 候选：形状匹配单份——参考图带标签新写、模型文件置空、没改的掩模沿用；同名已在报错不覆盖") {
    CandDir d;
    const TemplateEntry e = candEntry(QStringLiteral("形状匹配"), QStringLiteral("ShapeMatch"), TrainKind::Template);
    const QVariantMap online{{QStringLiteral("refImage"), QStringLiteral("assets/工位1/形状匹配.ref.png")},
                             {QStringLiteral("modelFile"), QStringLiteral("assets/工位1/old.gshm")},
                             {QStringLiteral("modelRoi"), candRoi(1, 2, 30, 40)},
                             {QStringLiteral("maskFile"), QStringLiteral("assets/工位1/形状匹配.mask.hobj")}};
    TemplateDraft draft;
    draft.bRoi = true;
    draft.roi = candRoi(5, 6, 50, 60);
    CandidateImage img{candImage(), QString(), QStringLiteral("当前帧")};
    CandidateBuild b;
    QString strErr;
    REQUIRE_MESSAGE(buildCandidate(e, keysOf(QStringLiteral("ShapeMatch")), online, draft, img, d.strDir, QStringLiteral("assets"), 2, kNow, &b, &strErr),
                    strErr.toStdString());
    CHECK(b.strTag == QStringLiteral("v2-20261011T081500"));
    CHECK(b.model.value(QStringLiteral("refImage")).toString() == QStringLiteral("assets/工位1/形状匹配.v2-20261011T081500.ref.png"));
    CHECK(QFile::exists(d.abs(b.model.value(QStringLiteral("refImage")).toString())));
    CHECK(b.model.value(QStringLiteral("modelFile")).toString().isEmpty());   // 20261011 ZJH 模型随参考图主干名
    CHECK(b.model.value(QStringLiteral("maskFile")).toString() == QStringLiteral("assets/工位1/形状匹配.mask.hobj"));   // 20261011 ZJH 没改：沿用
    CHECK(b.model.value(QStringLiteral("modelRoi")).toMap().value(QStringLiteral("c2")).toDouble() == 60.0);
    CHECK(b.lstWritten.contains(b.model.value(QStringLiteral("refImage")).toString()));
    // 20261011 ZJH 同一个标签再来一次：文件已在 → 报错，原文件字节不动
    const QByteArray baBefore = readAll(d.abs(b.strRefRel));
    CandidateBuild b2;
    CHECK_FALSE(buildCandidate(e, keysOf(QStringLiteral("ShapeMatch")), online, draft, img, d.strDir, QStringLiteral("assets"), 2, kNow, &b2, &strErr));
    CHECK_FALSE(strErr.isEmpty());
    CHECK(readAll(d.abs(b.strRefRel)) == baBefore);
}

TEST_CASE("Q2c-T5 候选：掩模改了写新名、清空置空；源文件是 png 直接拷（字节相同），不是 png 写 png") {
    CandDir d;
    const TemplateEntry e = candEntry(QStringLiteral("形状匹配"), QStringLiteral("ShapeMatch"), TrainKind::Template);
    const QVariantMap online{{QStringLiteral("refImage"), QStringLiteral("assets/工位1/形状匹配.ref.png")},
                             {QStringLiteral("modelRoi"), candRoi(1, 2, 30, 40)},
                             {QStringLiteral("maskFile"), QStringLiteral("assets/工位1/形状匹配.mask.hobj")}};
    TemplateDraft draft;
    draft.bMask = true;
    draft.hoMask.GenRectangle1(10.0, 10.0, 20.0, 20.0);
    // 20261011 ZJH 源文件是 png：直接拷
    const QString strSrc = d.abs(QStringLiteral("src/frame.png"));
    QDir().mkpath(QFileInfo(strSrc).absolutePath());
    candImage().WriteImage("png", 0, strSrc.toStdString().c_str());
    CandidateImage img{candImage(), strSrc, QStringLiteral("训练图")};
    CandidateBuild b;
    QString strErr;
    REQUIRE_MESSAGE(buildCandidate(e, keysOf(QStringLiteral("ShapeMatch")), online, draft, img, d.strDir, QStringLiteral("assets"), 3, kNow, &b, &strErr),
                    strErr.toStdString());
    CHECK(readAll(d.abs(b.strRefRel)) == readAll(strSrc));
    const QString strMask = b.model.value(QStringLiteral("maskFile")).toString();
    CHECK(strMask == QStringLiteral("assets/工位1/形状匹配.v3-20261011T081500.mask.hobj"));
    HRegion back;
    back.ReadRegion(d.abs(strMask).toStdString().c_str());
    double dR = 0, dC = 0;
    CHECK(back.AreaCenter(&dR, &dC) == 121);   // 20261011 ZJH 11×11 的掩模原样落盘
    // 20261011 ZJH 清空掩模 → 置空；源文件是 bmp → 写 png（文件头是 PNG）
    TemplateDraft draft2;
    draft2.bMaskCleared = true;
    const QString strBmp = d.abs(QStringLiteral("src/frame.bmp"));
    candImage().WriteImage("bmp", 0, strBmp.toStdString().c_str());
    CandidateImage img2{candImage(), strBmp, QStringLiteral("最近一张 NG 图")};
    CandidateBuild b2;
    REQUIRE(buildCandidate(e, keysOf(QStringLiteral("ShapeMatch")), online, draft2, img2, d.strDir, QStringLiteral("assets"), 4, kNow, &b2, &strErr));
    CHECK(b2.model.value(QStringLiteral("maskFile")).toString().isEmpty());
    CHECK(readAll(d.abs(b2.strRefRel)).startsWith(QByteArray("\x89PNG")));
}

TEST_CASE("Q2c-T5 候选：单模板原点是相对训练域重心的偏移；多模板写 origin；灰度匹配模型文件带标签") {
    // 20261011 ZJH HALCON 的 clip_region（缺省开）把区域裁到进程迄今见过的最大图幅（见 TestShapeMatchMask）：生产里模型框总画在参考图内，
    // 用例先建一张够大的图，免得框被裁掉一截、重心算偏
    HImage big;
    big.GenImageConst("byte", 512, 512);
    // 20261011 ZJH 训练域 = 模型框 (0,0)-(99,199)，重心 (49.5, 99.5)
    double dRo = 0, dCo = 0;
    REQUIRE(originOffset(candRoi(0, 0, 99, 199), nullptr, 60.0, 120.0, &dRo, &dCo));
    CHECK(dRo == doctest::Approx(10.5));
    CHECK(dCo == doctest::Approx(20.5));
    // 20261011 ZJH 掩模挡掉右半边：重心左移
    HRegion mask;
    mask.GenRectangle1(0.0, 100.0, 99.0, 199.0);
    REQUIRE(originOffset(candRoi(0, 0, 99, 199), &mask, 60.0, 120.0, &dRo, &dCo));
    CHECK(dCo == doctest::Approx(70.5));
    // 20261011 ZJH 训练域全被挡掉：给不出
    HRegion all;
    all.GenRectangle1(0.0, 0.0, 99.0, 199.0);
    CHECK_FALSE(originOffset(candRoi(0, 0, 99, 199), &all, 60.0, 120.0, &dRo, &dCo));
    CandDir d;
    QString strErr;
    // 20261011 ZJH 单模板：原点进 originRow / originCol（按候选的新模型框算）
    TemplateDraft draftO;
    draftO.bOrigin = true;
    draftO.dOriginRow = 60.0;
    draftO.dOriginCol = 120.0;
    const QVariantMap online{{QStringLiteral("refImage"), QStringLiteral("a.png")}, {QStringLiteral("modelRoi"), candRoi(0, 0, 99, 199)}};
    CandidateBuild b;
    REQUIRE(buildCandidate(candEntry(QStringLiteral("形状匹配"), QStringLiteral("ShapeMatch"), TrainKind::Template), keysOf(QStringLiteral("ShapeMatch")),
                           online, draftO, CandidateImage{candImage(), QString(), QString()}, d.strDir, QStringLiteral("assets"), 2, kNow, &b, &strErr));
    CHECK(b.model.value(QStringLiteral("originRow")).toDouble() == doctest::Approx(10.5));
    CHECK(b.model.value(QStringLiteral("originCol")).toDouble() == doctest::Approx(20.5));
    // 20261011 ZJH 多模板：写那一份的 origin（参考图坐标原样）
    TemplateEntry eMulti = candEntry(QStringLiteral("形状匹配"), QStringLiteral("ShapeMatch"), TrainKind::Template);
    eMulti.nTemplate = 1;
    eMulti.strTemplate = QStringLiteral("模板2");
    CandidateBuild bm;
    REQUIRE(buildCandidate(eMulti, keysOf(QStringLiteral("ShapeMatch")), online, draftO, CandidateImage{candImage(), QString(), QString()}, d.strDir,
                           QStringLiteral("assets"), 3, kNow, &bm, &strErr));
    CHECK(bm.model.value(QStringLiteral("origin")).toMap().value(QStringLiteral("row")).toDouble() == 60.0);
    CHECK_FALSE(bm.model.contains(QStringLiteral("originRow")));
    CHECK(bm.strRefRel == QStringLiteral("assets/工位1/形状匹配.模板2.v3-20261011T081500.ref.png"));
    CHECK_FALSE(bm.model.contains(QStringLiteral("modelFile")));   // 20261011 ZJH 多模板那一份没有 modelFile 键
    // 20261011 ZJH 灰度匹配：modelFile 给带标签的新名（离线训出的模型落在候选主干下）
    CandidateBuild bn;
    REQUIRE(buildCandidate(candEntry(QStringLiteral("灰度"), QStringLiteral("NccMatch"), TrainKind::Template), keysOf(QStringLiteral("NccMatch")), online,
                           TemplateDraft(), CandidateImage{candImage(), QString(), QString()}, d.strDir, QStringLiteral("assets"), 2, kNow, &bn, &strErr));
    CHECK(bn.model.value(QStringLiteral("modelFile")).toString() == QStringLiteral("assets/工位1/灰度.v2-20261011T081500.ncm"));
}

TEST_CASE("Q2c-T5 候选：BV 按内容命名，同一张图同一个文件、已在就沿用不算新写") {
    CandDir d;
    TemplateEntry e = candEntry(QStringLiteral("Mark"), QStringLiteral("BvRoughLocate"), TrainKind::BvSlot);
    e.strStation = QStringLiteral("装配1·左目标");
    e.nProduct = 1;
    e.nSlot = 0;
    const QVariantMap online{{QStringLiteral("refImage"), QString()}, {QStringLiteral("modelRoi"), candRoi(1, 1, 40, 40)}};
    QString strErr;
    CandidateBuild b1;
    REQUIRE_MESSAGE(buildCandidate(e, keysOf(QStringLiteral("BvRoughLocate")), online, TemplateDraft(), CandidateImage{candImage(), QString(), QString()},
                                   d.strDir, QStringLiteral("assets"), 1, kNow, &b1, &strErr),
                    strErr.toStdString());
    CHECK(QRegularExpression(QStringLiteral("^assets/装配1·左目标/Mark\\.p1c0_[0-9a-f]{12}\\.ref\\.png$")).match(b1.strRefRel).hasMatch());
    CHECK(b1.lstWritten.contains(b1.strRefRel));
    CHECK(b1.strTag.isEmpty());
    CandidateBuild b2;
    REQUIRE(buildCandidate(e, keysOf(QStringLiteral("BvRoughLocate")), online, TemplateDraft(), CandidateImage{candImage(), QString(), QString()}, d.strDir,
                           QStringLiteral("assets"), 2, kNow.addSecs(60), &b2, &strErr));
    CHECK(b2.strRefRel == b1.strRefRel);              // 20261011 ZJH 同内容同名
    CHECK_FALSE(b2.lstWritten.contains(b2.strRefRel));   // 20261011 ZJH 已在：不算这次写的（丢弃时不能删——别的品种可能也在用）
}

TEST_CASE("Q2c-T5 候选：丢弃删掉这次写的文件与候选主干下派生的模型文件，不碰别的") {
    CandDir d;
    const TemplateEntry e = candEntry(QStringLiteral("形状匹配"), QStringLiteral("ShapeMatch"), TrainKind::Template);
    TemplateDraft draft;
    draft.bMask = true;
    draft.hoMask.GenRectangle1(1.0, 1.0, 5.0, 5.0);
    CandidateBuild b;
    QString strErr;
    REQUIRE(buildCandidate(e, keysOf(QStringLiteral("ShapeMatch")),
                           QVariantMap{{QStringLiteral("refImage"), QStringLiteral("assets/工位1/形状匹配.ref.png")}, {QStringLiteral("modelRoi"), candRoi(1, 1, 9, 9)}},
                           draft, CandidateImage{candImage(), QString(), QString()}, d.strDir, QStringLiteral("assets"), 2, kNow, &b, &strErr));
    // 20261011 ZJH 离线实例在候选主干下训出来的模型（形状匹配：<参考图去扩展名>.gshm / .contours.hobj / .model.json）
    const QString strStem = d.abs(QStringLiteral("assets/工位1/形状匹配.v2-20261011T081500.ref"));
    for (const char* sz : {".gshm", ".contours.hobj", ".model.json"}) {
        QFile f(strStem + QLatin1String(sz));
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write("x");
    }
    // 20261011 ZJH 产线那份与别的版本的文件
    const QString strLine = d.abs(QStringLiteral("assets/工位1/形状匹配.ref.gshm"));
    const QString strOther = d.abs(QStringLiteral("assets/工位1/形状匹配.v1-20261010T090000.ref.png"));
    for (const QString& s : {strLine, strOther}) {
        QFile f(s);
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write("keep");
    }
    discardCandidate(b, d.strDir);
    CHECK_FALSE(QFile::exists(d.abs(b.strRefRel)));
    CHECK_FALSE(QFile::exists(d.abs(b.model.value(QStringLiteral("maskFile")).toString())));
    CHECK_FALSE(QFile::exists(strStem + QStringLiteral(".gshm")));
    CHECK_FALSE(QFile::exists(strStem + QStringLiteral(".model.json")));
    CHECK(QFile::exists(strLine));
    CHECK(QFile::exists(strOther));
}

TEST_CASE("Q2c-T10 候选：负区域没改沿用、画了新的写带标签新名（算新写）、清空置空；多模板写那一份的 clutterFile") {
    CandDir d;
    (void)candImage();   // 20261011 ZJH 先过一张图（clip_region 按见过的最大图幅裁区域）
    const TemplateEntry e = candEntry(QStringLiteral("形状匹配"), QStringLiteral("ShapeMatch"), TrainKind::Template);
    const QVariantMap online{{QStringLiteral("refImage"), QStringLiteral("assets/工位1/形状匹配.ref.png")},
                             {QStringLiteral("modelRoi"), candRoi(1, 2, 30, 40)},
                             {QStringLiteral("clutterFile"), QStringLiteral("assets/工位1/形状匹配.clutter.hobj")}};
    const CandidateImage img{candImage(), QString(), QStringLiteral("训练图")};
    QString strErr;
    // 20261011 ZJH 没改：沿用线上那份
    {
        TemplateDraft draft;
        draft.bRoi = true;
        draft.roi = candRoi(5, 6, 50, 60);
        CandidateBuild b;
        REQUIRE_MESSAGE(buildCandidate(e, keysOf(QStringLiteral("ShapeMatch")), online, draft, img, d.strDir, QStringLiteral("assets"), 2, kNow, &b, &strErr),
                        strErr.toStdString());
        CHECK(b.model.value(QStringLiteral("clutterFile")).toString() == QStringLiteral("assets/工位1/形状匹配.clutter.hobj"));
    }
    // 20261011 ZJH 画了新的：带标签新名、内容原样、记在新写清单里（训练不过时丢弃会删它）
    {
        TemplateDraft draft;
        draft.bClutter = true;
        draft.hoClutter.GenRectangle1(30.0, 30.0, 40.0, 40.0);
        CHECK(draft.dirty());
        CandidateBuild b;
        REQUIRE_MESSAGE(buildCandidate(e, keysOf(QStringLiteral("ShapeMatch")), online, draft, img, d.strDir, QStringLiteral("assets"), 3, kNow, &b, &strErr),
                        strErr.toStdString());
        const QString strC = b.model.value(QStringLiteral("clutterFile")).toString();
        CHECK(strC == QStringLiteral("assets/工位1/形状匹配.v3-20261011T081500.clutter.hobj"));
        CHECK(b.lstWritten.contains(strC));
        REQUIRE(QFile::exists(d.abs(strC)));
        HRegion back;
        back.ReadRegion(d.abs(strC).toStdString().c_str());
        double dR = 0, dC = 0;
        CHECK(back.AreaCenter(&dR, &dC) == 121);   // 20261011 ZJH 11×11 原样落盘
    }
    // 20261011 ZJH 清空：置空
    {
        TemplateDraft draft;
        draft.bClutterCleared = true;
        CHECK(draft.dirty());
        CandidateBuild b;
        REQUIRE(buildCandidate(e, keysOf(QStringLiteral("ShapeMatch")), online, draft, img, d.strDir, QStringLiteral("assets"), 4, kNow, &b, &strErr));
        CHECK(b.model.contains(QStringLiteral("clutterFile")));
        CHECK(b.model.value(QStringLiteral("clutterFile")).toString().isEmpty());
    }
    // 20261011 ZJH 多模板那一份：写它自己的 clutterFile（文件名带模板名）
    {
        TemplateEntry em = e;
        em.nTemplate = 1;
        em.strTemplate = QStringLiteral("模板2");
        const QVariantMap onlineItem{{QStringLiteral("refImage"), QStringLiteral("assets/工位1/形状匹配.模板2.ref.png")},
                                     {QStringLiteral("modelRoi"), candRoi(1, 2, 30, 40)},
                                     {QStringLiteral("clutterFile"), QString()}};
        TemplateDraft draft;
        draft.bClutter = true;
        draft.hoClutter.GenRectangle1(30.0, 30.0, 40.0, 40.0);
        CandidateBuild b;
        REQUIRE(buildCandidate(em, keysOf(QStringLiteral("ShapeMatch")), onlineItem, draft, img, d.strDir, QStringLiteral("assets"), 5, kNow, &b, &strErr));
        CHECK(b.model.value(QStringLiteral("clutterFile")).toString() == QStringLiteral("assets/工位1/形状匹配.模板2.v5-20261011T081500.clutter.hobj"));
    }
}
