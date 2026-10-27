// 20260930 ZJH P7c（设计 docs/superpowers/specs/2026-09-30-quartz-p7-dl-inference-design.md）：深度学习异常检测节点。
// 真插件走真目录；模型用 HALCON 自带的 GC 异常检测模型（没训练也能推理，09-30 实测）现场拼的包跑 CPU（裁定 P7-i），没装就跳过
#include <doctest/doctest.h>
#include "CheckItem.h"
#include "DlTestSupport.h"
#include "JudgeMath.h"
#include "Overlay.h"
#include "PluginHost.h"
#include "ResultTable.h"
#include "ToolRegistry.h"
#include <HalconCpp.h>
#include <QCoreApplication>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QVariantMap>
#include <cmath>

using namespace quartz::vision;
using namespace quartz::abi;

namespace {
std::unique_ptr<ITool> loadDlAnomaly(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("DlAnomaly"));
}
// 20260930 ZJH 跑一次：图放进结果表（图像源.image），节点名「异常」
struct Run {
    ResultTable table;
    RunContext rc;
    ToolContext ctx{rc};
    explicit Run(const HalconCpp::HImage& img) {
        table.setImage(QStringLiteral("图像源"), QStringLiteral("image"), img);
        rc.pTable = &table;
        ctx.strNode = QStringLiteral("异常");
    }
    QVariant v(const char* szField) const { const QVariantList l = table.scalar(QStringLiteral("异常.") + QLatin1String(szField)); return l.isEmpty() ? QVariant() : l.first(); }
    QVector<CheckItem> items() const { return checkItemsFromList(table.scalar(QStringLiteral("异常.items"))); }
    QVector<OverlayItem> overlays() const { return overlaysFromList(table.scalar(QStringLiteral("异常.overlay"))); }
};
}   // namespace

TEST_CASE("P7c 深度学习异常检测: 插件加载、参数与输出字段自描述、load(save()) 恒等") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadDlAnomaly(registry);
    REQUIRE(pTool);
    CHECK(pTool->displayName() == QStringLiteral("AI 缺陷检测"));   // 20261027 ZJH A1
    CHECK(pTool->category() == QStringLiteral("AI"));
    QStringList lstKeys;
    for (const ParamSpec& s : pTool->paramSpecs()) lstKeys << s.strKey;
    CHECK(lstKeys == QStringList{"modelDir", "device", "region", "roi", "imageFrom", "prevModelDir", "scoreMax"});   // 20261027 ZJH A4：多了上一版模型
    QStringList lstFields;
    for (const FieldDesc& f : pTool->outputFields()) lstFields << f.strName;
    CHECK(lstFields == QStringList{"score", "threshold", "area", "device", "ok", "items", "overlay"});
    // 判定页 / 运行画面「改限」按「检查项来源字段 + Max」找判定档参数：「异常分数」的来源是 score，上限得落在异常阈值上
    CHECK(quartz::ui::limitKeysFor(pTool->paramSpecs(), QStringLiteral("score")).strMaxKey == QStringLiteral("scoreMax"));
    ParamSet ps;
    ps.set("scoreMax", 0.4833);
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    QJsonObject o;
    pTool->save(o);
    CHECK(o.value("scoreMax").toDouble() == doctest::Approx(0.4833));
    std::unique_ptr<ITool> pOther = registry.create(QStringLiteral("DlAnomaly"));
    REQUIRE(pOther);
    pOther->load(o);
    QJsonObject o2;
    pOther->save(o2);
    CHECK(o2 == o);
}

TEST_CASE("P7c 深度学习异常检测: 判定线——节点上填的优先、否则用包里的、都没有报错不跑；分数 ≤ 线合格（相等算合格）；超线区域映回原图") {
    const QString strHdl = dltest::halconModel("pretrained_dl_anomaly_global_context.hdl");
    if (strHdl.isEmpty()) { MESSAGE("跳过：没有 HALCON 自带的 GC 异常检测模型"); return; }
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    QJsonObject manifest = dltest::makePackage(tmp.path(), strHdl, "anomaly");   // 清单里没有 anomaly_threshold
    REQUIRE_FALSE(manifest.isEmpty());
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadDlAnomaly(registry);
    REQUIRE(pTool);
    ParamSet ps;
    ps.set("modelDir", tmp.path());
    ps.set("device", QStringLiteral("cpu"));
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    const HalconCpp::HImage img = dltest::halfImage(320, 240, 255);
    // 包里没有阈值、节点上也没填：报错不跑，不瞎定一条线
    {
        Run r(img);
        CHECK(pTool->run(r.ctx) == ToolStatus::ConfigError);
        CHECK(r.ctx.strError.contains(QStringLiteral("异常阈值")));
    }
    // 节点上填一条很高的线：合格，超线区域为空
    ps.set("scoreMax", 1e6);
    REQUIRE(pTool->applyParams(ps, &strErr));
    double dScore = 0.0;   // 这张图的异常分数
    {
        Run r(img);
        REQUIRE_MESSAGE(pTool->run(r.ctx) == ToolStatus::Ok, r.ctx.strError.toStdString());
        dScore = r.v("score").toDouble();
        CHECK(std::isfinite(dScore));
        CHECK(dScore > 0.0);
        CHECK(r.v("ok").toBool());
        CHECK(r.v("threshold").toDouble() == 1e6);
        CHECK(r.v("area").toDouble() == 0.0);
        CHECK(r.v("device").toString().startsWith(QStringLiteral("CPU")));
        const QVector<CheckItem> items = r.items();
        REQUIRE(items.size() == 1);
        CHECK(items[0].strName == QStringLiteral("异常分数"));
        CHECK(items[0].dMax == 1e6);
        CHECK(items[0].strNote.contains(QStringLiteral("节点上填的")));
    }
    // 节点上填 0、包里写一条比分数低的线：用包里的，不合格，超线区域有面积、画成 NG 轮廓
    manifest.insert(QStringLiteral("anomaly_threshold"), dScore - 0.05);
    REQUIRE(dltest::writeManifest(tmp.path(), manifest, 1));
    ps.set("scoreMax", 0.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    {
        Run r(img);
        REQUIRE_MESSAGE(pTool->run(r.ctx) == ToolStatus::Ok, r.ctx.strError.toStdString());
        CHECK_FALSE(r.v("ok").toBool());
        CHECK(r.v("threshold").toDouble() == doctest::Approx(dScore - 0.05));
        CHECK(r.v("score").toDouble() == doctest::Approx(dScore));   // 同一张图：同一个分数
        const double dArea = r.v("area").toDouble();
        CHECK(dArea > 0.0);
        CHECK(dArea <= 320.0 * 240.0);   // 映回的是原图（320×240），不是模型输入（256×256）
        CHECK(r.items()[0].strNote.contains(QStringLiteral("交付包里的")));
        bool bNgContour = false;
        for (const OverlayItem& it : r.overlays()) bNgContour = bNgContour || (it.kind == OverlayKind::Polyline && it.color == OverlayColor::Ng);
        CHECK(bNgContour);
    }
    // 包里有线、节点上也填了：以节点的为准
    ps.set("scoreMax", 1e6);
    REQUIRE(pTool->applyParams(ps, &strErr));
    {
        Run r(img);
        REQUIRE(pTool->run(r.ctx) == ToolStatus::Ok);
        CHECK(r.v("ok").toBool());
        CHECK(r.v("threshold").toDouble() == 1e6);
        CHECK(r.items()[0].strNote.contains(QStringLiteral("节点上填的")));
    }
    ps.set("scoreMax", 0.0);
    REQUIRE(pTool->applyParams(ps, &strErr));
    // 包里的线正好等于分数：相等算合格
    manifest.insert(QStringLiteral("anomaly_threshold"), dScore);
    REQUIRE(dltest::writeManifest(tmp.path(), manifest, 2));
    {
        Run r(img);
        REQUIRE(pTool->run(r.ctx) == ToolStatus::Ok);
        CHECK(r.v("threshold").toDouble() == dScore);
        CHECK(r.v("ok").toBool());
    }
}

TEST_CASE("P7c 深度学习异常检测: 矩形检测框——超线区域落在框里（按原图坐标）") {
    const QString strHdl = dltest::halconModel("pretrained_dl_anomaly_global_context.hdl");
    if (strHdl.isEmpty()) { MESSAGE("跳过：没有 HALCON 自带的 GC 异常检测模型"); return; }
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    REQUIRE_FALSE(dltest::makePackage(tmp.path(), strHdl, "anomaly").isEmpty());
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadDlAnomaly(registry);
    REQUIRE(pTool);
    ParamSet ps;
    ps.set("modelDir", tmp.path());
    ps.set("device", QStringLiteral("cpu"));
    ps.set("scoreMax", 1e-6);   // 线压到几乎 0：整个框都超线
    ps.set("region", QStringLiteral("rect"));
    ps.set("roi", QVariantMap{{"r1", 40.0}, {"c1", 60.0}, {"r2", 139.0}, {"c2", 209.0}});   // 100 行 × 150 列
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    const HalconCpp::HImage img = dltest::halfImage(320, 240, 255);
    Run r(img);
    REQUIRE_MESSAGE(pTool->run(r.ctx) == ToolStatus::Ok, r.ctx.strError.toStdString());
    CHECK_FALSE(r.v("ok").toBool());
    CHECK(r.v("area").toDouble() == doctest::Approx(100.0 * 150.0).epsilon(0.02));   // 整个框（原图像素），不是 256×256
    // 超线轮廓都在框里（±1 px）
    for (const OverlayItem& it : r.overlays()) {
        if (it.kind != OverlayKind::Polyline) continue;
        for (const QPointF& p : it.pts) {
            CHECK(p.y() >= 39.0);
            CHECK(p.y() <= 140.0);
            CHECK(p.x() >= 59.0);
            CHECK(p.x() <= 210.0);
        }
    }
    // 基准平移 (20, 30)：框跟着件走，超线区域整体跟着挪（矩形模式读基准）
    Run r2(img);
    r2.ctx.hoBase = r2.ctx.hoBase.HomMat2dTranslate(HalconCpp::HTuple(20.0), HalconCpp::HTuple(30.0));
    REQUIRE(pTool->run(r2.ctx) == ToolStatus::Ok);
    CHECK(r2.v("area").toDouble() == doctest::Approx(100.0 * 150.0).epsilon(0.02));
    bool bSawContour = false;
    for (const OverlayItem& it : r2.overlays()) {
        if (it.kind != OverlayKind::Polyline) continue;
        bSawContour = true;
        for (const QPointF& p : it.pts) {
            CHECK(p.y() >= 59.0);
            CHECK(p.y() <= 160.0);
            CHECK(p.x() >= 89.0);
            CHECK(p.x() <= 240.0);
        }
    }
    CHECK(bSawContour);
}
