// 20260930 ZJH P7b（设计 docs/superpowers/specs/2026-09-30-quartz-p7-dl-inference-design.md）：深度学习分类节点。
// 真插件走真目录（exe 旁的 plugins/tools）；模型用 HALCON 自带的预训练分类器现场拼的包跑 CPU（裁定 P7-i），没装就跳过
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
#include <atomic>
#include <cmath>

using namespace quartz::vision;
using namespace quartz::abi;

namespace {
std::unique_ptr<ITool> loadDlClassify(ToolRegistry& registry) {
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    return registry.create(QStringLiteral("DlClassify"));
}
// 20260930 ZJH 跑一次：图放进结果表（图像源.image），节点名「分类」
struct Run {
    ResultTable table;
    RunContext rc;
    ToolContext ctx{rc};
    explicit Run(const HalconCpp::HImage* pImg) {
        if (pImg) table.setImage(QStringLiteral("图像源"), QStringLiteral("image"), *pImg);
        rc.pTable = &table;
        ctx.strNode = QStringLiteral("分类");
    }
    QVariant v(const char* szField) const { const QVariantList l = table.scalar(QStringLiteral("分类.") + QLatin1String(szField)); return l.isEmpty() ? QVariant() : l.first(); }
    QVector<CheckItem> items() const { return checkItemsFromList(table.scalar(QStringLiteral("分类.items"))); }
    QVector<OverlayItem> overlays() const { return overlaysFromList(table.scalar(QStringLiteral("分类.overlay"))); }
};
QVariantMap rect1(double r1, double c1, double r2, double c2) {
    return QVariantMap{{QStringLiteral("r1"), r1}, {QStringLiteral("c1"), c1}, {QStringLiteral("r2"), r2}, {QStringLiteral("c2"), c2}};
}
}   // namespace

TEST_CASE("P7b 深度学习分类: 插件加载、参数与输出字段自描述、load(save()) 恒等") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadDlClassify(registry);
    REQUIRE(pTool);
    CHECK(pTool->displayName() == QStringLiteral("AI 分类"));   // 20261027 ZJH A1
    CHECK(pTool->category() == QStringLiteral("AI"));
    QStringList lstKeys;
    for (const ParamSpec& s : pTool->paramSpecs()) lstKeys << s.strKey;
    CHECK(lstKeys == QStringList{"modelDir", "device", "region", "roi", "imageFrom", "prevModelDir", "okClasses", "confidenceMin"});   // 20261027 ZJH A4：多了上一版模型
    const auto specOf = [&](const char* szKey) {
        for (const ParamSpec& s : pTool->paramSpecs()) if (s.strKey == QLatin1String(szKey)) return s;
        return ParamSpec();
    };
    CHECK(specOf("modelDir").type == ParamType::Folder);
    CHECK(specOf("device").lstEnumValue == QVariantList{QStringLiteral("auto"), QStringLiteral("cpu"), QStringLiteral("gpu")});
    CHECK(specOf("roi").lstShowWhen == QVariantList{QStringLiteral("rect")});   // 全图时框藏起来
    CHECK(specOf("okClasses").tier == ParamTier::Judge);
    CHECK(specOf("confidenceMin").tier == ParamTier::Judge);
    QStringList lstFields;
    for (const FieldDesc& f : pTool->outputFields()) lstFields << f.strName;
    CHECK(lstFields == QStringList{"className", "classId", "confidence", "device", "ok", "items", "overlay"});
    // 判定页 / 运行画面「改限」按「检查项来源字段 + Min/Max」找判定档参数：「置信度」的来源是 confidence，下限得落在置信度下限上
    CHECK(quartz::ui::limitKeysFor(pTool->paramSpecs(), QStringLiteral("confidence")).strMinKey == QStringLiteral("confidenceMin"));
    // 越界钳位、load(save()) 恒等
    ParamSet ps;
    ps.set("okClasses", QStringLiteral("良品、合格"));
    ps.set("confidenceMin", 2.0);
    ps.set("region", QStringLiteral("rect"));
    ps.set("roi", rect1(10, 20, 110, 220));
    ps.set("device", QStringLiteral("cpu"));
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    QJsonObject o;
    pTool->save(o);
    CHECK(o.value("confidenceMin").toDouble() == 1.0);
    CHECK(o.value("okClasses").toString() == QStringLiteral("良品、合格"));
    CHECK(o.value("region").toString() == QStringLiteral("rect"));
    CHECK(o.value("device").toString() == QStringLiteral("cpu"));
    std::unique_ptr<ITool> pOther = registry.create(QStringLiteral("DlClassify"));
    REQUIRE(pOther);
    pOther->load(o);
    QJsonObject o2;
    pOther->save(o2);
    CHECK(o2 == o);
}

TEST_CASE("P7b 深度学习分类: 没输入图 = 输入错误；没选包 / 包不在 / 种类不符 = 配置错误并说清") {
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadDlClassify(registry);
    REQUIRE(pTool);
    QString strErr;
    REQUIRE(pTool->applyParams(ParamSet(), &strErr));
    {
        Run r(nullptr);
        CHECK(pTool->run(r.ctx) == ToolStatus::BadInput);
        CHECK(r.ctx.strError.contains(QStringLiteral("图像源.image")));
    }
    const HalconCpp::HImage img = dltest::halfImage(64, 48, 255);
    {
        Run r(&img);
        CHECK(pTool->run(r.ctx) == ToolStatus::ConfigError);
        CHECK(r.ctx.strError.contains(QStringLiteral("还没选")));
        CHECK(r.v("ok").toBool() == false);
    }
    ParamSet ps;
    ps.set("modelDir", QStringLiteral("E:/没有这个目录/包"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    {
        Run r(&img);
        CHECK(pTool->run(r.ctx) == ToolStatus::ConfigError);
        CHECK(r.ctx.strError.contains(QStringLiteral("清单")));
    }
    // 异常检测包拖进分类节点
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    QFile fModel(tmp.path() + QStringLiteral("/model.hdl"));
    REQUIRE(fModel.open(QIODevice::WriteOnly));
    fModel.write("x");
    fModel.close();
    const QJsonObject o{{"qdl_version", "1"}, {"kind", "anomaly"}, {"weight_file", "model.hdl"}, {"format", "hdl"},
                        {"class_names", QJsonArray{"缺陷"}}, {"input_width", 256}, {"input_height", 256}, {"input_channels", 3},
                        {"range_min", -127}, {"range_max", 128}};
    REQUIRE(dltest::writeManifest(tmp.path(), o));
    ps.set("modelDir", tmp.path());
    REQUIRE(pTool->applyParams(ps, &strErr));
    {
        Run r(&img);
        CHECK(pTool->run(r.ctx) == ToolStatus::ConfigError);
        CHECK(r.ctx.strError.contains(QStringLiteral("异常检测")));
        CHECK(r.ctx.strError.contains(QStringLiteral("分类")));
    }
}

TEST_CASE("P7b 深度学习分类: 自带分类器拼的包在 CPU 上跑——结论在合格类别里才合格、置信度下限起作用、合格类别写错点名") {
    const QString strHdl = dltest::halconModel("pretrained_dl_classifier_compact.hdl");
    if (strHdl.isEmpty()) { MESSAGE("跳过：没有 HALCON 自带的分类器"); return; }
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    REQUIRE_FALSE(dltest::makePackage(tmp.path(), strHdl, "classify").isEmpty());   // 10 类：类0 … 类9
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadDlClassify(registry);
    REQUIRE(pTool);
    ParamSet ps;
    ps.set("modelDir", tmp.path());
    ps.set("device", QStringLiteral("cpu"));
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    const HalconCpp::HImage img = dltest::halfImage(300, 200, 255);
    QString strPred;       // 这张图判出来的类别
    double dConf = 0.0;    // 它的置信度
    {
        Run r(&img);
        REQUIRE_MESSAGE(pTool->run(r.ctx) == ToolStatus::Ok, r.ctx.strError.toStdString());
        strPred = r.v("className").toString();
        dConf = r.v("confidence").toDouble();
        CHECK(strPred.startsWith(QStringLiteral("类")));
        CHECK(dConf >= 0.1);   // 十类里最高的那个：至少 1/10（取的是排第一的，不是随便哪个）
        CHECK(dConf <= 1.0);
        CHECK(r.v("device").toString().startsWith(QStringLiteral("CPU")));
        CHECK(QStringLiteral("类%1").arg(r.v("classId").toInt()) == strPred);   // 号与名对得上
        // 合格类别留空 = 包里的第一个类别（类0）
        CHECK(r.v("ok").toBool() == (strPred == QStringLiteral("类0")));
        const QVector<CheckItem> items = r.items();
        REQUIRE(items.size() == 2);
        CHECK(items[0].strName == QStringLiteral("类别"));
        CHECK(items[0].strNote.contains(strPred));
        CHECK(items[0].strNote.contains(QStringLiteral("合格：类0")));   // 合格类别留空 = 第一个类别
        CHECK(items[1].strName == QStringLiteral("置信度"));
        CHECK(items[1].dValue == doctest::Approx(dConf));
        bool bText = false;
        for (const OverlayItem& it : r.overlays()) bText = bText || (it.kind == OverlayKind::Text && it.strText.startsWith(strPred));
        CHECK(bText);
    }
    // 合格类别写成判出来的那一类：合格
    ps.set("okClasses", strPred + QStringLiteral("，类9"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    {
        Run r(&img);
        REQUIRE(pTool->run(r.ctx) == ToolStatus::Ok);
        CHECK(r.v("ok").toBool());
        CHECK(r.items()[0].dValue == 1.0);
    }
    // 合格类别写成别的类：不合格，「类别」一项记 0
    ps.set("okClasses", strPred == QStringLiteral("类9") ? QStringLiteral("类8") : QStringLiteral("类9"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    {
        Run r(&img);
        REQUIRE(pTool->run(r.ctx) == ToolStatus::Ok);
        CHECK_FALSE(r.v("ok").toBool());
        CHECK(r.items()[0].dValue == 0.0);
        CHECK_FALSE(r.items()[0].bOk);
    }
    ps.set("okClasses", strPred + QStringLiteral("，类9"));
    // 置信度下限抬过它：类别对也不合格
    if (dConf < 0.999) {
        ps.set("confidenceMin", dConf + 0.001);
        REQUIRE(pTool->applyParams(ps, &strErr));
        Run r(&img);
        REQUIRE(pTool->run(r.ctx) == ToolStatus::Ok);
        CHECK_FALSE(r.v("ok").toBool());
        CHECK(r.items()[0].bOk);
        CHECK_FALSE(r.items()[1].bOk);
    }
    // 合格类别写了包里没有的名字：配置错误，点名包里有哪些
    ps.set("confidenceMin", 0.0);
    ps.set("okClasses", QStringLiteral("没有这类"));
    REQUIRE(pTool->applyParams(ps, &strErr));
    {
        Run r(&img);
        CHECK(pTool->run(r.ctx) == ToolStatus::ConfigError);
        CHECK(r.ctx.strError.contains(QStringLiteral("没有这类")));
        CHECK(r.ctx.strError.contains(QStringLiteral("类0")));
    }
}

TEST_CASE("P7b 深度学习分类: 检测框跟着基准——矩形模式画框、框被推出图外判 NG 不推理") {
    const QString strHdl = dltest::halconModel("pretrained_dl_classifier_compact.hdl");
    if (strHdl.isEmpty()) { MESSAGE("跳过：没有 HALCON 自带的分类器"); return; }
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    REQUIRE_FALSE(dltest::makePackage(tmp.path(), strHdl, "classify").isEmpty());
    ToolRegistry registry;
    std::unique_ptr<ITool> pTool = loadDlClassify(registry);
    REQUIRE(pTool);
    ParamSet ps;
    ps.set("modelDir", tmp.path());
    ps.set("device", QStringLiteral("cpu"));
    ps.set("region", QStringLiteral("rect"));
    ps.set("roi", rect1(20, 30, 120, 180));
    QString strErr;
    REQUIRE(pTool->applyParams(ps, &strErr));
    const HalconCpp::HImage img = dltest::halfImage(300, 200, 255);
    {
        Run r(&img);
        REQUIRE_MESSAGE(pTool->run(r.ctx) == ToolStatus::Ok, r.ctx.strError.toStdString());
        CHECK_FALSE(r.v("className").toString().isEmpty());
        const QVector<OverlayItem> ov = r.overlays();
        REQUIRE_FALSE(ov.isEmpty());
        CHECK(ov[0].kind == OverlayKind::Rect);
        CHECK(ov[0].pts[0].x() == doctest::Approx(30.0));   // 单位基准：框就在画的位置
        CHECK(ov[0].pts[0].y() == doctest::Approx(20.0));
    }
    {
        Run r(&img);
        r.ctx.hoBase.HomMat2dIdentity();
        r.ctx.hoBase = r.ctx.hoBase.HomMat2dTranslate(HalconCpp::HTuple(5000.0), HalconCpp::HTuple(5000.0));   // 零件缺失 / 定位到别处
        REQUIRE(pTool->run(r.ctx) == ToolStatus::Ok);   // 业务 NG，不是设备故障
        CHECK_FALSE(r.v("ok").toBool());
        CHECK(r.v("className").toString().isEmpty());
        const QVector<CheckItem> items = r.items();
        REQUIRE(items.size() == 2);
        CHECK(std::isnan(items[0].dValue));
        CHECK(items[0].strNote.contains(QStringLiteral("图外")));
        CHECK(std::isnan(items[1].dValue));
        CHECK_FALSE(r.overlays().isEmpty());   // 框照画：看得出它被推到哪去了
    }
    // 推理不能中途放弃（裁定 P7-a）：开跑前查一次停止与截止
    {
        Run r(&img);
        std::atomic_bool bStop{true};
        r.rc.pStop = &bStop;
        CHECK(pTool->run(r.ctx) == ToolStatus::Aborted);
    }
    {
        Run r(&img);
        r.rc.nDeadlineUs = 1;   // 早就过了
        CHECK(pTool->run(r.ctx) == ToolStatus::Timeout);
    }
}

// 20261029 ZJH 全仓审核 A5「违反模块规定」第 2 条（README 新增算子清单第 8 条，先红后绿）：参数三处要同时改——specs / fromSet / toJson。
// prevModelDir（「上一版模型」，部署时自动记下）进了三个 DL 节点共用的 specs（DlNode.h），可 read() 不读、toJson() 不写：
// 走 ITool::save / load 的存盘一存再打开就退回空。遍历 paramSpecs() 钉住「每个声明过的键都活着回来」，三个 DL 节点逐个跑
TEST_CASE("A5-规定2 三个深度学习节点: 规格里每个键都进 save()、load(save()) 恒等——含「上一版模型」prevModelDir") {
    ToolRegistry registry;                                                     // 20261029 ZJH 本用例独占的注册表
    std::unique_ptr<ITool> pFirst = loadDlClassify(registry);                  // 20261029 ZJH 顺带把全部插件装进注册表
    REQUIRE(pFirst);
    // 20261029 ZJH 三个 DL 节点共用 DlCommonParams，逐个照
    for (const char* szType : {"DlClassify", "DlAnomaly", "DlSegment"}) {
        const std::string strType(szType);                                     // 20261029 ZJH doctest 把 const char* 打成地址，转 string 再报
        CAPTURE(strType);
        std::unique_ptr<ITool> pTool = registry.create(QString::fromLatin1(szType));   // 20261029 ZJH 被测实例
        REQUIRE(pTool);
        // 20261029 ZJH 共用参数全给非缺省值：与缺省相同的话，即使 toJson 漏写，读回来也会被填缺省「碰巧相等」
        ParamSet ps;                                                           // 20261029 ZJH 参数
        ps.set("modelDir", QStringLiteral("models/v2"));                       // 20261029 ZJH 当前交付包
        ps.set("prevModelDir", QStringLiteral("models/v1"));                   // 20261029 ZJH 上一版（本条要钉的键）
        ps.set("device", QStringLiteral("cpu"));
        ps.set("region", QStringLiteral("rect"));
        ps.set("roi", rect1(10, 20, 110, 220));
        ps.set("imageFrom", QStringLiteral("甲.image"));
        QString strErr;                                                        // 20261029 ZJH applyParams 的拒绝原因
        REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
        QJsonObject oSaved;                                                    // 20261029 ZJH 第一次存
        pTool->save(oSaved);
        // 20261029 ZJH 关键判据 1：上一版模型存下来了，值不变
        CHECK(oSaved.value(QStringLiteral("prevModelDir")).toString() == QStringLiteral("models/v1"));
        // 20261029 ZJH 存 → 新实例读 → 再存：逐键一致
        std::unique_ptr<ITool> pBack = registry.create(QString::fromLatin1(szType));   // 20261029 ZJH 新实例
        REQUIRE(pBack);
        pBack->load(oSaved);
        QJsonObject oAgain;                                                    // 20261029 ZJH 第二次存
        pBack->save(oAgain);
        CHECK(oAgain == oSaved);
        // 20261029 ZJH 关键判据 2：规格里每个键都进了存盘（新加参数漏了 toJson 这里就红）
        for (const ParamSpec& s : pTool->paramSpecs()) {
            if (s.type == ParamType::Button) continue;                         // 20261029 ZJH 按钮不是值，不落盘
            CHECK_MESSAGE(oSaved.contains(s.strKey), s.strKey.toStdString());
        }
    }
}
