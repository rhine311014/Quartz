// 20261026 ZJH P2-t1（设计 docs/superpowers/specs/2026-10-26-quartz-p2t-template-params-design.md 裁定 P2t-1 / P2t-2）：模板页建模参数行表——
// 「0 = 自动」的键配上读回的实际值与依据；勾上写 0、取消勾写读回值（没训练过写规格缺省 / 保底）；草稿优先；别的工具没有自动勾。
// 规格用 build 下真实插件的（同 TestTrainKinds）：表里的键与插件规格对不上这里会红
#include <doctest/doctest.h>
#include "PluginHost.h"
#include "TemplateParamRows.h"
#include "ToolRegistry.h"
#include "TrainKinds.h"

#include <QCoreApplication>
#include <QJsonObject>
#include <string>

using namespace quartz;
using namespace quartz::vision;
using namespace quartz::ui;

namespace {

// 20261026 ZJH 真实插件注册表（进程内装一次）
ToolRegistry& rowsReg() {
    static ToolRegistry s;
    static bool bLoaded = false;
    if (!bLoaded) {
        PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s);
        bLoaded = true;
    }
    return s;
}

// 20261026 ZJH 行表里找一行（没有交回空指针）
const TplParamRow* rowOf(const QVector<TplParamRow>& rows, const char* szKey) {
    for (const TplParamRow& r : rows) {
        if (r.strKey == QLatin1String(szKey)) return &r;
    }
    return nullptr;
}

// 20261026 ZJH 形状匹配的建模键（模板页右栏会列的那些：同 TemplatePageController::modelSummaryKeys 的跳过规则）
QStringList shapeRowKeys() {
    const TrainKeys k = trainKeysOf(QStringLiteral("ShapeMatch"), rowsReg().paramSpecs(QStringLiteral("ShapeMatch")));
    QStringList lst;
    for (const QString& s : k.lstModel) {
        if (s == k.strRefKey || s == k.strModelFileKey || s == k.strRoiKey || s == k.strMaskKey || s == k.strClutterKey || s == QLatin1String("originRow")
            || s == QLatin1String("originCol"))
            continue;   // 20261026 ZJH 文件 / 框 / 原点另有地方说
        lst << s;
    }
    return lst;
}

}   // namespace

TEST_CASE("P2-t1 template param rows: a 0 = auto key shows what training actually used and why; unticking writes that value, ticking writes 0") {
    const QVector<abi::ParamSpec> specs = rowsReg().paramSpecs(QStringLiteral("ShapeMatch"));
    REQUIRE_FALSE(specs.isEmpty());
    // 20261026 ZJH 评审 S1：线上是自动（0）时摘要里的值才是「自动成了多少」——夹具线上全自动、从轮廓建模（不然轮廓那几行不起作用、不列）
    const QVariantMap online{{QStringLiteral("numLevels"), 0}, {QStringLiteral("contrast"), 0}, {QStringLiteral("contrastLow"), 0},
                             {QStringLiteral("minContrast"), 0}, {QStringLiteral("templateSmooth"), 0}, {QStringLiteral("minSize"), 0},
                             {QStringLiteral("polarity"), QStringLiteral("use_polarity")}, {QStringLiteral("modelSource"), QStringLiteral("contour")},
                             {QStringLiteral("minContourLen"), 0}, {QStringLiteral("minContourMag"), 0}};
    const QJsonObject json{{QStringLiteral("numLevels"), 5}, {QStringLiteral("contrastHigh"), 34.0}, {QStringLiteral("contrastLow"), 17.0},
                           {QStringLiteral("minContrast"), 6.0}, {QStringLiteral("smoothApplied"), 0}, {QStringLiteral("minSizeApplied"), 8.0},
                           {QStringLiteral("minContourLenApplied"), 120.0}, {QStringLiteral("minContourMagApplied"), 30.0}, {QStringLiteral("minContourMagAuto"), true},
                           {QStringLiteral("textureMode"), false}};
    const QVector<TplParamRow> rows = templateParamRows(QStringLiteral("ShapeMatch"), specs, shapeRowKeys(), online, QVariantMap(), json);
    // 20261026 ZJH 金字塔：自动、读回 5 层、取消勾写 5、勾上写 0
    const TplParamRow* pLv = rowOf(rows, "numLevels");
    REQUIRE(pLv != nullptr);
    CHECK(pLv->bAutoCapable);
    CHECK(pLv->bAuto);
    CHECK(pLv->strAutoValue == QStringLiteral("5"));
    CHECK_FALSE(pLv->strBasis.isEmpty());
    CHECK(autoToggleValue(*pLv, false) == QVariant(5));
    CHECK(autoToggleValue(*pLv, true) == QVariant(0));
    CHECK_FALSE(pLv->bAdvanced);   // 20261026 ZJH 现场档
    // 20261026 ZJH 对比度：自动、自动值是 HALCON 估的高阈 34；高级档；取消勾钉住 34
    const TplParamRow* pCt = rowOf(rows, "contrast");
    REQUIRE(pCt != nullptr);
    CHECK(pCt->bAutoCapable);
    CHECK(pCt->bAuto);
    CHECK(pCt->strAutoValue == QStringLiteral("34"));
    CHECK(pCt->bAdvanced);
    CHECK(autoToggleValue(*pCt, false) == QVariant(34));
    CHECK(autoToggleValue(*pCt, true).typeId() == QMetaType::Int);   // 20261026 ZJH 整数键写整数 0
    // 20261026 ZJH 低阈 / 最小对比度 / 最小段长读回
    CHECK(rowOf(rows, "contrastLow")->strAutoValue == QStringLiteral("17"));
    CHECK(rowOf(rows, "minContrast")->strAutoValue == QStringLiteral("6"));
    CHECK(rowOf(rows, "minSize")->strAutoValue == QStringLiteral("8"));
    // 20261026 ZJH 最短轮廓：读回 120；小数键写小数 0
    REQUIRE(rowOf(rows, "minContourLen") != nullptr);
    CHECK(rowOf(rows, "minContourLen")->strAutoValue == QStringLiteral("120"));
    CHECK(autoToggleValue(*rowOf(rows, "minContourLen"), true).typeId() == QMetaType::Double);
    // 20261026 ZJH 幅值和：自动档是每点门槛（只给人看）；两档单位不同，取消勾写保底 500（评审 I3）
    const TplParamRow* pMag = rowOf(rows, "minContourMag");
    REQUIRE(pMag != nullptr);
    CHECK(pMag->strAutoValue.contains(QStringLiteral("30")));
    CHECK(autoToggleValue(*pMag, false).toDouble() == doctest::Approx(500.0));
    // 20261026 ZJH 评审 I1：干净件读回平滑 0——取消勾写 0 等于没取消，用保底 3
    REQUIRE(rowOf(rows, "templateSmooth") != nullptr);
    CHECK(autoToggleValue(*rowOf(rows, "templateSmooth"), false).toInt() == 3);
    // 20261026 ZJH 明暗不是自动键：只有值
    const TplParamRow* pPol = rowOf(rows, "polarity");
    REQUIRE(pPol != nullptr);
    CHECK_FALSE(pPol->bAutoCapable);
    CHECK(pPol->varValue.toString() == QStringLiteral("use_polarity"));
}

TEST_CASE("P2-t1 template param rows: never trained means no auto value and unticking writes the spec default (or a floor when the default is auto); drafts win over online; other tools get no auto ticks; scene text") {
    const QVector<abi::ParamSpec> specs = rowsReg().paramSpecs(QStringLiteral("ShapeMatch"));
    const QVariantMap online{{QStringLiteral("numLevels"), 0}, {QStringLiteral("contrast"), 20}, {QStringLiteral("modelSource"), QStringLiteral("contour")},
                             {QStringLiteral("minContourLen"), 0}};
    const QVector<TplParamRow> rows = templateParamRows(QStringLiteral("ShapeMatch"), specs, shapeRowKeys(), online, QVariantMap{{QStringLiteral("numLevels"), 6}}, QJsonObject());
    const TplParamRow* pLv = rowOf(rows, "numLevels");
    REQUIRE(pLv != nullptr);
    CHECK(pLv->bDrafted);                  // 20261026 ZJH 草稿里改成 6
    CHECK(pLv->varValue.toInt() == 6);
    CHECK_FALSE(pLv->bAuto);
    CHECK(pLv->strAutoValue.isEmpty());    // 20261026 ZJH 没训练过：没有读回
    CHECK(autoToggleValue(*pLv, false).toInt() == 4);   // 20261026 ZJH 缺省 0 = 自动 → 保底 4 层
    const TplParamRow* pCt = rowOf(rows, "contrast");
    REQUIRE(pCt != nullptr);
    CHECK(autoToggleValue(*pCt, false).toInt() == 20);   // 20261026 ZJH 规格缺省 20
    const TplParamRow* pLen = rowOf(rows, "minContourLen");
    REQUIRE(pLen != nullptr);
    CHECK(pLen->bAuto);
    CHECK(autoToggleValue(*pLen, false).toDouble() == doctest::Approx(64.0));   // 20261026 ZJH 规格缺省 64
    // 20261026 ZJH 灰度匹配：没有自动勾
    const QVector<abi::ParamSpec> ncc = rowsReg().paramSpecs(QStringLiteral("NccMatch"));
    const QVector<TplParamRow> rowsNcc = templateParamRows(QStringLiteral("NccMatch"), ncc, {QStringLiteral("numLevels"), QStringLiteral("angleStart")},
                                                           QVariantMap{{QStringLiteral("numLevels"), 0}}, QVariantMap(), QJsonObject());
    REQUIRE(rowsNcc.size() == 2);
    CHECK_FALSE(rowsNcc.at(0).bAutoCapable);
    CHECK_FALSE(rowsNcc.at(1).bAutoCapable);
    // 20261026 ZJH 规格里没有的键不列
    CHECK(templateParamRows(QStringLiteral("ShapeMatch"), specs, {QStringLiteral("noSuchKey")}, QVariantMap(), QVariantMap(), QJsonObject()).isEmpty());
    // 20261026 ZJH 场景
    CHECK(templateSceneText(QVariantMap(), QJsonObject()).isEmpty());
    CHECK(templateSceneText(QVariantMap{{QStringLiteral("modelSource"), QStringLiteral("contour")}}, QJsonObject{{QStringLiteral("textureMode"), true}}).contains(QStringLiteral("从轮廓")));
    CHECK(templateSceneText(QVariantMap(), QJsonObject{{QStringLiteral("textureMode"), true}}).contains(QStringLiteral("纹理")));
    CHECK(templateSceneText(QVariantMap(), QJsonObject{{QStringLiteral("textureMode"), false}}) == QStringLiteral("常规"));
    // 20261103 ZJH 用户 11-03：「自动」档要说这次实际走了哪条——碎点多改从轮廓说「从轮廓」，图干净说常规；两句都带「自动」
    const QVariantMap mapAuto{{QStringLiteral("modelSource"), QStringLiteral("auto")}};
    const QString strAutoContour = templateSceneText(mapAuto, QJsonObject{{QStringLiteral("modelSourceApplied"), QStringLiteral("contour")}});
    CHECK(strAutoContour.contains(QStringLiteral("自动")));
    CHECK(strAutoContour.contains(QStringLiteral("从轮廓")));
    const QString strAutoImage = templateSceneText(mapAuto, QJsonObject{{QStringLiteral("modelSourceApplied"), QStringLiteral("image")}});
    CHECK(strAutoImage.contains(QStringLiteral("自动")));
    CHECK(strAutoImage.contains(QStringLiteral("常规")));
    CHECK_FALSE(strAutoImage.contains(QStringLiteral("从轮廓")));
}

// 20261026 ZJH P2-t1 评审 S1 / I2 / 钳位：手填训出来的值不是自动值；此刻不起作用的依赖键不列；读回越界钳进规格、整数四舍五入
TEST_CASE("P2-t1 template param rows: a hand-set value trained is not an auto value; keys that do not apply in this mode are not listed; read-backs are clamped and rounded") {
    const QVector<abi::ParamSpec> specs = rowsReg().paramSpecs(QStringLiteral("ShapeMatch"));
    // 20261026 ZJH 手填对比度 20 训出来摘要也是 20：不给自动值、勾上写 0、取消勾回到 20
    const QJsonObject json20{{QStringLiteral("contrastHigh"), 20.0}};
    const QVector<TplParamRow> rowsManual = templateParamRows(QStringLiteral("ShapeMatch"), specs, shapeRowKeys(), QVariantMap{{QStringLiteral("contrast"), 20}}, QVariantMap(), json20);
    const TplParamRow* pCt = rowOf(rowsManual, "contrast");
    REQUIRE(pCt != nullptr);
    CHECK_FALSE(pCt->bAuto);
    CHECK(pCt->strAutoValue.isEmpty());
    CHECK(autoToggleValue(*pCt, false).toInt() == 20);
    // 20261026 ZJH 手填层数 7（不是缺省）：取消勾回到 7、没有自动值
    const QVector<TplParamRow> rowsLv7 = templateParamRows(QStringLiteral("ShapeMatch"), specs, shapeRowKeys(), QVariantMap{{QStringLiteral("numLevels"), 7}}, QVariantMap(),
                                                           QJsonObject{{QStringLiteral("numLevels"), 7}});
    REQUIRE(rowOf(rowsLv7, "numLevels") != nullptr);
    CHECK(rowOf(rowsLv7, "numLevels")->strAutoValue.isEmpty());
    CHECK(autoToggleValue(*rowOf(rowsLv7, "numLevels"), false).toInt() == 7);
    // 20261026 ZJH 从图建模（缺省）：从轮廓的几项不列；草稿改成从轮廓就列出来
    CHECK(rowOf(rowsManual, "minContourLen") == nullptr);
    CHECK(rowOf(rowsManual, "edgeAlpha") == nullptr);
    const QVector<TplParamRow> rowsContour = templateParamRows(QStringLiteral("ShapeMatch"), specs, shapeRowKeys(), QVariantMap(),
                                                               QVariantMap{{QStringLiteral("modelSource"), QStringLiteral("contour")}}, QJsonObject());
    CHECK(rowOf(rowsContour, "minContourLen") != nullptr);
    // 20261026 ZJH 不缩放（缺省）：缩放范围不列；各向同性时列 iso 两项
    CHECK(rowOf(rowsManual, "isoScaleMin") == nullptr);
    const QVector<TplParamRow> rowsIso = templateParamRows(QStringLiteral("ShapeMatch"), specs, shapeRowKeys(), QVariantMap{{QStringLiteral("scaleMode"), QStringLiteral("iso")}}, QVariantMap(), QJsonObject());
    CHECK(rowOf(rowsIso, "isoScaleMin") != nullptr);
    CHECK(rowOf(rowsIso, "scaleRowMin") == nullptr);
    // 20261026 ZJH 负区域两项：没有负区域文件不列
    CHECK(rowOf(rowsManual, "clutterContrast") == nullptr);
    const QVector<TplParamRow> rowsClutter = templateParamRows(QStringLiteral("ShapeMatch"), specs, shapeRowKeys(),
                                                               QVariantMap{{QStringLiteral("clutterFile"), QStringLiteral("assets/a.clutter.hobj")}}, QVariantMap(), QJsonObject());
    CHECK(rowOf(rowsClutter, "clutterContrast") != nullptr);
    // 20261026 ZJH 钳位与取整：最小段长读回 2000 → 上限 1000；层数 12 → 上限 10；高阈 33.6 → 34
    const QJsonObject jsonBig{{QStringLiteral("minSizeApplied"), 2000.0}, {QStringLiteral("numLevels"), 12}, {QStringLiteral("contrastHigh"), 33.6}};
    const QVector<TplParamRow> rowsBig = templateParamRows(QStringLiteral("ShapeMatch"), specs, shapeRowKeys(),
                                                           QVariantMap{{QStringLiteral("minSize"), 0}, {QStringLiteral("numLevels"), 0}, {QStringLiteral("contrast"), 0}}, QVariantMap(), jsonBig);
    CHECK(autoToggleValue(*rowOf(rowsBig, "minSize"), false).toInt() == 1000);
    CHECK(autoToggleValue(*rowOf(rowsBig, "numLevels"), false).toInt() == 10);
    CHECK(autoToggleValue(*rowOf(rowsBig, "contrast"), false).toInt() == 34);
    CHECK(rowOf(rowsBig, "contrast")->strAutoValue == QStringLiteral("34"));
}

// 20261026 ZJH P2-t5（裁定 P2t-8）：产品 Mark（BV 粗定位）同一张行表——键照规格、没有自动勾（BV 键没有 0 = 自动）
TEST_CASE("P2-t5 template param rows: BV Mark rows follow its spec and carry no auto ticks") {
    const QVector<abi::ParamSpec> bv = rowsReg().paramSpecs(QStringLiteral("BvRoughLocate"));
    REQUIRE_FALSE(bv.isEmpty());
    const QStringList lstKeys{QStringLiteral("coarseScale"), QStringLiteral("noiseThre"), QStringLiteral("lengthThre"), QStringLiteral("grau")};
    // 20261026 ZJH 区域方式：只列区域那一项（几何的三项此刻不起作用）
    const QVector<TplParamRow> rows = templateParamRows(QStringLiteral("BvRoughLocate"), bv, lstKeys,
                                                        QVariantMap{{QStringLiteral("mode"), QStringLiteral("region")}, {QStringLiteral("coarseScale"), 5}}, QVariantMap(), QJsonObject());
    REQUIRE(rows.size() == 1);
    CHECK(rowOf(rows, "coarseScale")->varValue.toInt() == 5);
    // 20261026 ZJH 几何方式：几何的三项
    const QVector<TplParamRow> rowsGeo = templateParamRows(QStringLiteral("BvRoughLocate"), bv, lstKeys,
                                                           QVariantMap{{QStringLiteral("mode"), QStringLiteral("geometry")}}, QVariantMap(), QJsonObject());
    REQUIRE(rowsGeo.size() == 3);
    for (const TplParamRow& r : rows + rowsGeo) CHECK_FALSE(r.bAutoCapable);
}
