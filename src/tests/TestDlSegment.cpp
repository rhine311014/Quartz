// 20260930 ZJH P7d（设计 docs/superpowers/specs/2026-09-30-quartz-p7-dl-inference-design.md）：深度学习分割节点。
// 真插件走真目录；模型用 HALCON 自带的分割模型（500×500×3、3 类）现场拼的包跑 CPU（裁定 P7-i），没装就跳过。
// 这个模型对用例图整张判成第 1 类（09-30 实测），面积因此可以精确手算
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
#include <QJsonArray>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QVariantMap>
#include <cmath>

using namespace quartz::vision;
using namespace quartz::abi;

namespace {
std::unique_ptr<ITool> loadDlSegment(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("DlSegment"));
}
// 20260930 ZJH 跑一次：图放进结果表（图像源.image），节点名「分割」
struct Run {
    ResultTable table;
    RunContext rc;
    ToolContext ctx{rc};
    explicit Run(const HalconCpp::HImage& img) {
        table.setImage(QStringLiteral("图像源"), QStringLiteral("image"), img);
        rc.pTable = &table;
        ctx.strNode = QStringLiteral("分割");
    }
    QVariantList list(const char* szField) const { return table.scalar(QStringLiteral("分割.") + QLatin1String(szField)); }
    QVariant v(const char* szField) const { const QVariantList l = list(szField); return l.isEmpty() ? QVariant() : l.first(); }
    QVector<CheckItem> items() const { return checkItemsFromList(list("items")); }
};
}   // namespace

TEST_CASE("P7d 深度学习分割: 插件加载、参数与输出字段自描述（类名与面积是同轴列表）、load(save()) 恒等") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadDlSegment(registry);
    REQUIRE(pTool);
    CHECK(pTool->displayName() == QStringLiteral("AI 缺陷分割"));   // 20261027 ZJH A1
    CHECK(pTool->category() == QStringLiteral("AI"));
    QStringList lstKeys;
    for (const ParamSpec& s : pTool->paramSpecs()) lstKeys << s.strKey;
    CHECK(lstKeys == QStringList{"modelDir", "device", "region", "roi", "imageFrom", "prevModelDir", "minRegion", "classAreasMax"});   // 20261027 ZJH A4：多了上一版模型
    QStringList lstFields;
    for (const FieldDesc& f : pTool->outputFields()) {
        lstFields << f.strName;
        if (f.strName == QLatin1String("classNames") || f.strName == QLatin1String("classAreas")) CHECK(f.strAxis == QStringLiteral("class"));
    }
    CHECK(lstFields == QStringList{"classNames", "classAreas", "defectArea", "defectCount", "device", "ok", "items", "overlay"});
    // 「改限」按「检查项来源字段 + Max」找判定档参数：各类面积的来源是 classAreas，改哪一类都落在这一个上限上
    CHECK(quartz::ui::limitKeysFor(pTool->paramSpecs(), QStringLiteral("classAreas")).strMaxKey == QStringLiteral("classAreasMax"));
    ParamSet ps;
    ps.set("classAreasMax", 250.0);
    ps.set("minRegion", 12.0);
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    QJsonObject o;
    pTool->save(o);
    CHECK(o.value("classAreasMax").toDouble() == 250.0);
    std::unique_ptr<ITool> pOther = registry.create(QStringLiteral("DlSegment"));
    REQUIRE(pOther);
    pOther->load(o);
    QJsonObject o2;
    pOther->save(o2);
    CHECK(o2 == o);
}

TEST_CASE("P7d 深度学习分割: 每个缺陷类一条「<类名>面积」、背景不计；面积按原图像素、上限与最小区域起作用；矩形框只量框里；类别数不配套报错") {
    const QString strHdl = dltest::halconModel("pretrained_dl_segmentation_compact.hdl");
    if (strHdl.isEmpty()) { MESSAGE("跳过：没有 HALCON 自带的分割模型"); return; }
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    QJsonObject manifest = dltest::makePackage(tmp.path(), strHdl, "segment",
                                               QJsonArray{QStringLiteral("背景"), QStringLiteral("划伤"), QStringLiteral("亮点")});
    REQUIRE_FALSE(manifest.isEmpty());
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadDlSegment(registry);
    REQUIRE(pTool);
    ParamSet ps;
    ps.set("modelDir", tmp.path());
    ps.set("device", QStringLiteral("cpu"));
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    const HalconCpp::HImage img = dltest::halfImage(300, 200, 255);
    // 缺省上限 0：整张判成「划伤」→ 不合格；面积是原图的 300×200，不是模型的 500×500
    {
        Run r(img);
        REQUIRE_MESSAGE(pTool->run(r.ctx) == ToolStatus::Ok, r.ctx.strError.toStdString());
        CHECK_FALSE(r.v("ok").toBool());
        CHECK(r.list("classNames") == QVariantList{QStringLiteral("划伤"), QStringLiteral("亮点")});   // 背景不在里面
        const QVariantList lstAreas = r.list("classAreas");
        REQUIRE(lstAreas.size() == 2);
        CHECK(lstAreas[0].toDouble() == 60000.0);
        CHECK(lstAreas[1].toDouble() == 0.0);
        CHECK(r.v("defectArea").toDouble() == 60000.0);
        CHECK(r.v("defectCount").toDouble() == 1.0);   // 一整块
        const QVector<CheckItem> items = r.items();
        REQUIRE(items.size() == 2);
        CHECK(items[0].strName == QStringLiteral("划伤面积"));
        CHECK_FALSE(items[0].bOk);
        CHECK(items[1].strName == QStringLiteral("亮点面积"));
        CHECK(items[1].bOk);   // 0 ≤ 0
        CHECK(r.v("device").toString().startsWith(QStringLiteral("CPU")));
    }
    // 上限放宽：合格
    ps.set("classAreasMax", 1e8);
    REQUIRE(pTool->applyParams(ps, &strErr));
    {
        Run r(img);
        REQUIRE(pTool->run(r.ctx) == ToolStatus::Ok);
        CHECK(r.v("ok").toBool());
    }
    // 上限回 0、最小区域比整块还大：那一块不计，合格
    ps.set("classAreasMax", 0.0);
    ps.set("minRegion", 1e8);
    REQUIRE(pTool->applyParams(ps, &strErr));
    {
        Run r(img);
        REQUIRE(pTool->run(r.ctx) == ToolStatus::Ok);
        CHECK(r.v("ok").toBool());
        CHECK(r.v("defectCount").toDouble() == 0.0);
        CHECK(r.list("classAreas")[0].toDouble() == 0.0);
    }
    // 矩形框：只量框里（100 行 × 150 列）
    ps.set("minRegion", 0.0);
    ps.set("region", QStringLiteral("rect"));
    ps.set("roi", QVariantMap{{"r1", 50.0}, {"c1", 20.0}, {"r2", 149.0}, {"c2", 169.0}});
    REQUIRE(pTool->applyParams(ps, &strErr));
    {
        Run r(img);
        REQUIRE(pTool->run(r.ctx) == ToolStatus::Ok);
        CHECK(r.list("classAreas")[0].toDouble() == 15000.0);
    }
    // 基准把框推出图外：不推理、判 NG，各类面积是 NaN（没量），说明写原因
    {
        Run r(img);
        r.ctx.hoBase = r.ctx.hoBase.HomMat2dTranslate(HalconCpp::HTuple(5000.0), HalconCpp::HTuple(5000.0));
        REQUIRE(pTool->run(r.ctx) == ToolStatus::Ok);
        CHECK_FALSE(r.v("ok").toBool());
        const QVariantList lstAreas = r.list("classAreas");
        REQUIRE(lstAreas.size() == 2);
        CHECK(std::isnan(lstAreas[0].toDouble()));
        CHECK(r.items()[0].strNote.contains(QStringLiteral("图外")));
    }
    // 清单只写两个名字，模型有三类：包不配套
    manifest.insert(QStringLiteral("class_names"), QJsonArray{QStringLiteral("背景"), QStringLiteral("划伤")});
    REQUIRE(dltest::writeManifest(tmp.path(), manifest, 1));
    {
        Run r(img);
        CHECK(pTool->run(r.ctx) == ToolStatus::ConfigError);
        CHECK(r.ctx.strError.contains(QStringLiteral("不配套")));
    }
}
