// 20261011 ZJH Q2c-T3：模板制作页条目读写的用例（设计 §4）。三种存法各钉它的不变式：
//   单份 = 节点键、一次一批；多模板只换第 i 份、平键属于第 i 份时同批跟上（否则不碰）；BV 不分品种写顶层、按品种经编辑器写那一槽。
#include <doctest/doctest.h>
#include "AsmTrunk.h"
#include "AssemblyDef.h"
#include "BvTemplateEdit.h"
#include "BvTemplateWiring.h"   // app::makeBvTemplateHooks（组合根那套钩子）
#include "Logger.h"
#include "PluginHost.h"
#include "Solution.h"
#include "TemplateAccess.h"
#include "TemplateEntries.h"
#include "TemplateList.h"
#include "ToolRegistry.h"

#include <QCoreApplication>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QUuid>
#include <memory>

using namespace quartz;
using namespace quartz::vision;
using namespace quartz::ui;
using namespace quartz::assembly;

namespace {
// 20261011 ZJH 真实插件注册表
ToolRegistry& accessReg() {
    static ToolRegistry s;
    static bool bLoaded = false;
    if (!bLoaded) {
        PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s);
        bLoaded = true;
    }
    return s;
}
QVariantMap accessRoi(double r1, double c1, double r2, double c2) { return {{"r1", r1}, {"c1", c1}, {"r2", r2}, {"c2", c2}}; }
// 20261011 ZJH 把日志接到内存里收审计行（同 TestAsmTrunk 的写法，结束复位单例、删目录）
struct AccessAuditCapture {
    struct MemorySink : foundation::ILogSink {
        void write(const foundation::LogEntry&, const QString& strLine) override { QMutexLocker l(&mutex); lines.append(strLine); }
        QStringList snapshot() const { QMutexLocker l(&mutex); return lines; }
        mutable QMutex mutex;
        QStringList lines;
    };
    AccessAuditCapture() : strDir(QDir::tempPath() + QStringLiteral("/quartz_tplaccess_log_") + QUuid::createUuid().toString(QUuid::WithoutBraces)) {
        QDir().mkpath(strDir);
        foundation::Logger::instance().resetForTests();
        pMem = std::make_shared<MemorySink>();
        foundation::Logger::instance().addSink(pMem);
        foundation::LoggerConfig c;
        c.strDir = strDir;   // 20261011 ZJH 写临时目录（不碰真 audit.log）
        REQUIRE(foundation::Logger::instance().start(c));
    }
    ~AccessAuditCapture() {
        foundation::Logger::instance().resetForTests();
        QDir(strDir).removeRecursively();
    }
    QStringList auditLines(const QString& strKey) {
        REQUIRE(foundation::Logger::instance().flush());
        QStringList lst;
        for (const QString& s : pMem->snapshot()) {
            if (s.contains(QStringLiteral("audit")) && s.contains(strKey)) lst << s;
        }
        return lst;
    }
    QString strDir;
    std::shared_ptr<MemorySink> pMem;
};
// 20261011 ZJH 检测工位：单份形状匹配、多模板形状匹配（平键属于第 2 份）、灰度匹配
Solution accessSolution() {
    Solution sol = Solution::makeEmpty(QStringLiteral("读写"));
    StationDef st;
    st.strName = QStringLiteral("工位1");
    FlowNode one;
    one.strName = QStringLiteral("单份");
    one.strType = QStringLiteral("ShapeMatch");
    one.params.set(QStringLiteral("refImage"), QStringLiteral("assets/工位1/单份.ref.png"));
    one.params.set(QStringLiteral("modelRoi"), accessRoi(10, 20, 30, 40));
    one.params.set(QStringLiteral("minScore"), 0.6);
    one.params.set(QStringLiteral("scoreMin"), 0.8);
    FlowNode multi;
    multi.strName = QStringLiteral("多模板");
    multi.strType = QStringLiteral("ShapeMatch");
    TemplateItem a;
    a.strName = QStringLiteral("模板");
    a.strRefImage = QStringLiteral("assets/工位1/多模板.模板.ref.png");
    a.roiModel = accessRoi(1, 2, 3, 4);
    TemplateItem b;
    b.strName = QStringLiteral("模板2");
    b.strRefImage = QStringLiteral("assets/工位1/多模板.模板2.ref.png");
    b.roiModel = accessRoi(5, 6, 70, 80);
    multi.params.set(keyTemplates(), serializeTemplates({a, b}));
    multi.params.set(QStringLiteral("refImage"), b.strRefImage);   // 20261011 ZJH 平键 = 第 2 份（编辑缓冲属于它）
    multi.params.set(QStringLiteral("modelRoi"), b.roiModel);
    FlowNode ncc;
    ncc.strName = QStringLiteral("灰度");
    ncc.strType = QStringLiteral("NccMatch");
    st.flow.nodes << one << multi << ncc;
    sol.stations.push_back(st);
    return sol;
}
// 20261011 ZJH 装配工位：两个位置工位里各一个 Mark（生成器出的，不分品种）
Solution accessAsmSolution() {
    Solution sol = Solution::makeEmpty(QStringLiteral("对位读写"));
    sol.cameras.insert(QStringLiteral("相机1"), QJsonObject());
    StationDef st;
    st.strName = QStringLiteral("装配1");
    AssemblyDef d;
    d.lstProducts = QStringList{QStringLiteral("A"), QStringLiteral("B")};
    storeAssemblyDef(&st, d);
    sol.stations.push_back(st);
    for (bool bTarget : {true, false}) {
        AsmPosition pos;
        pos.strName = bTarget ? QStringLiteral("左目标") : QStringLiteral("左对象");
        pos.strCamera = QStringLiteral("相机1");
        pos.eRole = bTarget ? AsmRole::Target : AsmRole::Object;
        pos.nPoint = 1;
        d.vecPositions.push_back(pos);
    }
    AsmTableChange chg;
    QString strErr;
    REQUIRE_MESSAGE(applyPositionTable(&sol, QStringLiteral("装配1"), d, &chg, &strErr), strErr.toStdString());
    return sol;
}
// 20261011 ZJH 一条检测工位条目
TemplateEntry accessEntry(const QString& strNode, int nTemplate = -1, const QString& strTemplate = QString()) {
    TemplateEntry e;
    e.eKind = TrainKind::Template;
    e.strStation = QStringLiteral("工位1");
    e.strNode = strNode;
    e.strToolType = QStringLiteral("ShapeMatch");
    e.nTemplate = nTemplate;
    e.strTemplate = strTemplate;
    return e;
}
// 20261011 ZJH 两张 ROI 按数值相同
bool sameRoiMap(const QVariant& a, const QVariantMap& b) {
    const QVariantMap m = a.toMap();
    for (const char* sz : {"r1", "c1", "r2", "c2"}) {
        if (m.value(QLatin1String(sz)).toDouble() != b.value(QLatin1String(sz)).toDouble()) return false;
    }
    return true;
}
}   // namespace

TEST_CASE("Q2c-T3 条目读写：单份读有效值；写建模键一批入队、审计合成一条；查找期键改了就生效、门限取大者") {
    AccessAuditCapture cap;
    Solution sol = accessSolution();
    int nBatches = 0;   // 20261011 ZJH 批量回调次数（工位入队几份参数）
    sol.setParamsChanged([&nBatches](const QString&, const QString&, const QVariantMap&) { ++nBatches; });
    const TemplateEntry e = accessEntry(QStringLiteral("单份"));
    const QVariantMap model = readEntryModel(sol, accessReg(), e);
    CHECK(model.value(QStringLiteral("refImage")).toString() == QStringLiteral("assets/工位1/单份.ref.png"));
    CHECK(sameRoiMap(model.value(QStringLiteral("modelRoi")), accessRoi(10, 20, 30, 40)));
    CHECK(model.contains(QStringLiteral("maskFile")));      // 20261011 ZJH 没写过的键按规格缺省给出（快照比较不能把缺键当另一个值）
    CHECK(model.contains(QStringLiteral("contrast")));
    CHECK_FALSE(model.contains(QStringLiteral("minScore")));   // 20261011 ZJH 查找期键不进建模快照
    CHECK(passThreshold(sol, accessReg(), e) == doctest::Approx(0.8));   // 20261011 ZJH max(0.6, 0.8)
    const QVariantMap live = readEntryLive(sol, accessReg(), e);
    CHECK(live.value(QStringLiteral("minScore")).toDouble() == doctest::Approx(0.6));
    // 20261011 ZJH 写建模键：一批、审计一条
    QString strErr;
    REQUIRE_MESSAGE(writeEntryModel(&sol, accessReg(), nullptr, e,
                                    QVariantMap{{QStringLiteral("refImage"), QStringLiteral("assets/工位1/单份.v2-x.ref.png")},
                                                {QStringLiteral("modelRoi"), accessRoi(11, 21, 31, 41)}},
                                    QStringLiteral("模板生效 v2"), &strErr),
                    strErr.toStdString());
    CHECK(nBatches == 1);
    CHECK(sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("单份"))->params.value(QStringLiteral("refImage")).toString()
          == QStringLiteral("assets/工位1/单份.v2-x.ref.png"));
    CHECK(cap.auditLines(QStringLiteral("模板生效 v2")).size() == 1);
    // 20261011 ZJH 查找期键：改了就生效
    REQUIRE(writeEntryLive(&sol, accessReg(), nullptr, e, QStringLiteral("scoreMin"), 0.9, &strErr));
    CHECK(passThreshold(sol, accessReg(), e) == doctest::Approx(0.9));
    // 20261011 ZJH 不认识的查找期键（不在能力表里）拒写
    CHECK_FALSE(writeEntryLive(&sol, accessReg(), nullptr, e, QStringLiteral("contrast"), 40, &strErr));
}

TEST_CASE("Q2c-T3 条目读写：多模板只换第 i 份；平键属于第 i 份时同批跟上，不属于时不碰") {
    Solution sol = accessSolution();
    int nBatches = 0;
    sol.setParamsChanged([&nBatches](const QString&, const QString&, const QVariantMap&) { ++nBatches; });
    const auto node = [&sol]() { return sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("多模板")); };
    const QString strBefore = node()->params.value(keyTemplates()).toString();
    const QVector<TemplateItem> vecBefore = parseTemplates(strBefore);
    REQUIRE(vecBefore.size() == 2);
    // 20261011 ZJH 读第 2 份：只有那一份的字段
    const TemplateEntry e2 = accessEntry(QStringLiteral("多模板"), 1, QStringLiteral("模板2"));
    const QVariantMap m2 = readEntryModel(sol, accessReg(), e2);
    CHECK(m2.value(QStringLiteral("refImage")).toString() == QStringLiteral("assets/工位1/多模板.模板2.ref.png"));
    CHECK(sameRoiMap(m2.value(QStringLiteral("modelRoi")), accessRoi(5, 6, 70, 80)));
    CHECK_FALSE(m2.contains(QStringLiteral("contrast")));   // 20261011 ZJH 节点级建模键归整个节点，不进单份快照
    // 20261011 ZJH 写第 2 份（平键属于它）：清单第 1 份逐字不变、第 2 份换了（带原点）、平键同批跟上
    QString strErr;
    REQUIRE_MESSAGE(writeEntryModel(&sol, accessReg(), nullptr, e2,
                                    QVariantMap{{QStringLiteral("refImage"), QStringLiteral("assets/工位1/多模板.模板2.v3-y.ref.png")},
                                                {QStringLiteral("modelRoi"), accessRoi(6, 7, 71, 81)},
                                                {QStringLiteral("origin"), QVariantMap{{QStringLiteral("row"), 30.0}, {QStringLiteral("col"), 40.0}}}},
                                    QString(), &strErr),
                    strErr.toStdString());
    CHECK(nBatches == 1);
    const QVector<TemplateItem> vecAfter = parseTemplates(node()->params.value(keyTemplates()).toString());
    REQUIRE(vecAfter.size() == 2);
    CHECK(serializeTemplates({vecAfter[0]}) == serializeTemplates({vecBefore[0]}));
    CHECK(vecAfter[1].strName == QStringLiteral("模板2"));   // 20261011 ZJH 名字归清单自己管
    CHECK(vecAfter[1].strRefImage == QStringLiteral("assets/工位1/多模板.模板2.v3-y.ref.png"));
    CHECK(vecAfter[1].bHasOrigin);
    CHECK(vecAfter[1].dOriginRow == 30.0);
    CHECK(node()->params.value(QStringLiteral("refImage")).toString() == QStringLiteral("assets/工位1/多模板.模板2.v3-y.ref.png"));
    CHECK(sameRoiMap(node()->params.value(QStringLiteral("modelRoi")), accessRoi(6, 7, 71, 81)));
    // 20261011 ZJH 写第 1 份（平键不属于它）：平键一个字不碰
    const TemplateEntry e1 = accessEntry(QStringLiteral("多模板"), 0, QStringLiteral("模板"));
    REQUIRE(writeEntryModel(&sol, accessReg(), nullptr, e1, QVariantMap{{QStringLiteral("refImage"), QStringLiteral("assets/工位1/多模板.模板.v2-z.ref.png")}},
                            QString(), &strErr));
    CHECK(parseTemplates(node()->params.value(keyTemplates()).toString())[0].strRefImage == QStringLiteral("assets/工位1/多模板.模板.v2-z.ref.png"));
    CHECK(node()->params.value(QStringLiteral("refImage")).toString() == QStringLiteral("assets/工位1/多模板.模板2.v3-y.ref.png"));
    // 20261011 ZJH 份号越界：拒
    CHECK_FALSE(writeEntryModel(&sol, accessReg(), nullptr, accessEntry(QStringLiteral("多模板"), 5, QStringLiteral("没有")), QVariantMap{}, QString(), &strErr));
}

TEST_CASE("Q2c-T3 条目读写：BV 不分品种写顶层；按品种经编辑器写那一槽、editSlot 记账、缓冲与那一槽相等") {
    Solution sol = accessAsmSolution();
    const TemplateEntryList lst = templateEntries(sol, accessReg(), -1);
    REQUIRE(lst.vecEntries.size() == 2);
    const TemplateEntry eFlat = lst.vecEntries[1];   // 20261011 ZJH 左对象：不分品种
    const auto mark = [&sol](const QString& strStation) { return sol.station(strStation)->flow.node(QStringLiteral("Mark")); };
    QString strErr;
    // 20261011 ZJH 不分品种：写顶层键
    REQUIRE_MESSAGE(writeEntryModel(&sol, accessReg(), nullptr, eFlat, QVariantMap{{QStringLiteral("refImage"), QStringLiteral("assets/对象.ref.png")}},
                                    QString(), &strErr),
                    strErr.toStdString());
    CHECK(mark(eFlat.strStation)->params.value(QStringLiteral("refImage")).toString() == QStringLiteral("assets/对象.ref.png"));
    CHECK(readEntryModel(sol, accessReg(), eFlat).value(QStringLiteral("refImage")).toString() == QStringLiteral("assets/对象.ref.png"));
    // 20261011 ZJH 左目标改成按品种（A、B 各一份模板 0，B 另有候补 1）
    const QString strTarget = lst.vecEntries[0].strStation;
    BvTemplateEditor ed(sol, accessReg());
    ed.setHooks(app::makeBvTemplateHooks(nullptr));
    BvProductSets sets;
    const QVariantMap flatTpl = ed.flatTemplate(strTarget, QStringLiteral("Mark"));   // 20261011 ZJH 一份完整的模板级键（缺省已填）
    const QJsonObject tpl = QJsonObject::fromVariantMap(flatTpl);
    REQUIRE(bvSetSlotTemplate(&sets, BvSlotRef{0, 0}, tpl, &strErr));
    REQUIRE(bvSetSlotTemplate(&sets, BvSlotRef{1, 0}, tpl, &strErr));
    REQUIRE(bvSetSlotTemplate(&sets, BvSlotRef{1, 1}, tpl, &strErr));
    REQUIRE(sol.setParam(strTarget, QStringLiteral("Mark"), bvKeyProducts(), bvProductsText(sets), accessReg(), &strErr));
    TemplateEntry eSlot = lst.vecEntries[0];
    eSlot.nProduct = 1;
    eSlot.nSlot = 1;
    // 20261011 ZJH 没给编辑器：做不了，方案不动
    CHECK_FALSE(writeEntryModel(&sol, accessReg(), nullptr, eSlot, QVariantMap{{QStringLiteral("refImage"), QStringLiteral("x.png")}}, QString(), &strErr));
    CHECK_FALSE(strErr.isEmpty());
    // 20261011 ZJH 经编辑器写品种 B 的候补 1
    REQUIRE_MESSAGE(writeEntryModel(&sol, accessReg(), &ed, eSlot, QVariantMap{{QStringLiteral("refImage"), QStringLiteral("assets/目标.p1c1.ref.png")}},
                                    QStringLiteral("模板生效 v1"), &strErr),
                    strErr.toStdString());
    const BvProductSets after = ed.productSets(strTarget, QStringLiteral("Mark"));
    CHECK(bvSlotTemplate(after, BvSlotRef{1, 1}).value(QStringLiteral("refImage")).toString() == QStringLiteral("assets/目标.p1c1.ref.png"));
    CHECK(bvSlotTemplate(after, BvSlotRef{1, 0}).value(QStringLiteral("refImage")).toString() != QStringLiteral("assets/目标.p1c1.ref.png"));
    CHECK(ed.recordedTarget(strTarget, QStringLiteral("Mark")) == BvSlotRef{1, 1});                                         // 20261011 ZJH editSlot 记了账
    CHECK(mark(strTarget)->params.value(QStringLiteral("refImage")).toString() == QStringLiteral("assets/目标.p1c1.ref.png"));   // 20261011 ZJH 缓冲 = 那一槽
    CHECK(readEntryModel(sol, accessReg(), eSlot).value(QStringLiteral("refImage")).toString() == QStringLiteral("assets/目标.p1c1.ref.png"));
    // 20261011 ZJH 查找期键写进那一槽（品种 B 的模板 0），门限跟着变；别的槽不动
    TemplateEntry eSlot0 = eSlot;
    eSlot0.nSlot = 0;
    REQUIRE_MESSAGE(writeEntryLive(&sol, accessReg(), &ed, eSlot0, QStringLiteral("acceptScore"), 0.66, &strErr), strErr.toStdString());
    const BvProductSets after2 = ed.productSets(strTarget, QStringLiteral("Mark"));
    CHECK(bvSlotTemplate(after2, BvSlotRef{1, 0}).value(QStringLiteral("acceptScore")).toDouble() == doctest::Approx(0.66));
    CHECK(bvSlotTemplate(after2, BvSlotRef{1, 1}).value(QStringLiteral("acceptScore")).toDouble() != doctest::Approx(0.66));
    CHECK(passThreshold(sol, accessReg(), eSlot0) == doctest::Approx(0.66));
}

TEST_CASE("Q2c-T3 条目读写：节点不在——读空表、写拒绝") {
    Solution sol = accessSolution();
    const TemplateEntry e = accessEntry(QStringLiteral("没有这个节点"));
    CHECK(readEntryModel(sol, accessReg(), e).isEmpty());
    QString strErr;
    CHECK_FALSE(writeEntryModel(&sol, accessReg(), nullptr, e, QVariantMap{{QStringLiteral("refImage"), QStringLiteral("a.png")}}, QString(), &strErr));
    CHECK_FALSE(strErr.isEmpty());
    CHECK(templateItemModelKeys().contains(QStringLiteral("origin")));
}

TEST_CASE("Q2c-T8 评估覆盖：单份放建模键并压门限；多模板只启用这一份；BV 不分品种 / 按品种限定品种与槽") {
    Solution sol = accessSolution();
    // 20261011 ZJH 单份：建模键原样放、minScore 压到地板
    const QVariantMap one = evalOverrides(sol, accessReg(), accessEntry(QStringLiteral("单份")),
                                          QVariantMap{{QStringLiteral("refImage"), QStringLiteral("c.png")}}, 0.3);
    CHECK(one.value(QStringLiteral("refImage")).toString() == QStringLiteral("c.png"));
    CHECK(one.value(QStringLiteral("minScore")).toDouble() == doctest::Approx(0.3));
    // 20261011 ZJH 多模板：第 2 份换上 model 并启用，第 1 份停用；平键不在覆盖里
    const QVariantMap multi = evalOverrides(sol, accessReg(), accessEntry(QStringLiteral("多模板"), 1, QStringLiteral("模板2")),
                                            QVariantMap{{QStringLiteral("refImage"), QStringLiteral("cand.png")}, {QStringLiteral("modelRoi"), accessRoi(1, 1, 50, 50)}},
                                            0.25);
    const QVector<TemplateItem> vec = parseTemplates(multi.value(keyTemplates()).toString());
    REQUIRE(vec.size() == 2);
    CHECK_FALSE(vec[0].bOn);
    CHECK(vec[1].bOn);
    CHECK(vec[1].strRefImage == QStringLiteral("cand.png"));
    CHECK_FALSE(multi.contains(QStringLiteral("refImage")));
    CHECK(multi.value(QStringLiteral("minScore")).toDouble() == doctest::Approx(0.25));
    // 20261011 ZJH BV 不分品种：顶层键 + acceptScore 地板 + 品种 −1、只试模板 0
    Solution asmSol = accessAsmSolution();
    const TemplateEntryList lst = templateEntries(asmSol, accessReg(), -1);
    REQUIRE(lst.vecEntries.size() == 2);
    const QVariantMap flat = evalOverrides(asmSol, accessReg(), lst.vecEntries[1], QVariantMap{{QStringLiteral("refImage"), QStringLiteral("o.png")}}, 0.4);
    CHECK(flat.value(QStringLiteral("refImage")).toString() == QStringLiteral("o.png"));
    CHECK(flat.value(QStringLiteral("acceptScore")).toDouble() == doctest::Approx(0.4));
    CHECK(flat.value(QStringLiteral("product")).toInt() == -1);
    // 20261011 ZJH BV 按品种：products 里那一槽换上 model（门限压在槽里），限定品种与槽
    BvTemplateEditor ed(asmSol, accessReg());
    ed.setHooks(app::makeBvTemplateHooks(nullptr));
    const QString strTarget = lst.vecEntries[0].strStation;
    const QJsonObject tpl = QJsonObject::fromVariantMap(ed.flatTemplate(strTarget, QStringLiteral("Mark")));
    BvProductSets sets;
    QString strErr;
    REQUIRE(bvSetSlotTemplate(&sets, BvSlotRef{0, 0}, tpl, &strErr));
    REQUIRE(bvSetSlotTemplate(&sets, BvSlotRef{1, 0}, tpl, &strErr));
    REQUIRE(bvSetSlotTemplate(&sets, BvSlotRef{1, 1}, tpl, &strErr));
    REQUIRE(asmSol.setParam(strTarget, QStringLiteral("Mark"), bvKeyProducts(), bvProductsText(sets), accessReg(), &strErr));
    TemplateEntry eSlot = lst.vecEntries[0];
    eSlot.nProduct = 1;
    eSlot.nSlot = 1;
    const QVariantMap per = evalOverrides(asmSol, accessReg(), eSlot, QVariantMap{{QStringLiteral("refImage"), QStringLiteral("p1c1.png")}}, 0.35);
    CHECK(per.value(QStringLiteral("product")).toInt() == 1);
    CHECK(per.value(QStringLiteral("candStart")).toInt() == 1);
    CHECK(per.value(QStringLiteral("candEnd")).toInt() == 1);
    BvProductSets got;
    REQUIRE(bvParseProducts(per.value(bvKeyProducts()).toString(), &got, &strErr));
    CHECK(bvSlotTemplate(got, BvSlotRef{1, 1}).value(QStringLiteral("refImage")).toString() == QStringLiteral("p1c1.png"));
    CHECK(bvSlotTemplate(got, BvSlotRef{1, 1}).value(QStringLiteral("acceptScore")).toDouble() == doctest::Approx(0.35));
    CHECK(bvSlotTemplate(got, BvSlotRef{1, 0}).value(QStringLiteral("refImage")).toString() != QStringLiteral("p1c1.png"));   // 20261011 ZJH 别的槽不动
}

TEST_CASE("Q2c-T8 多模板增删：新增一份停用的空模板（单份先收编现有那份）；训练通过连启用一起写；删到只剩一份拒绝；删掉平键那份改认第一份") {
    Solution sol = accessSolution();
    QString strErr;
    // 20261011 ZJH 单份节点新增：清单 = [现有那份（启用）, 新的（停用、没参考图）]，交回下标 1
    const int nNew = addTemplateItem(&sol, accessReg(), QStringLiteral("工位1"), QStringLiteral("单份"), &strErr);
    REQUIRE_MESSAGE(nNew == 1, strErr.toStdString());
    const auto node = [&sol](const char* sz) { return sol.station(QStringLiteral("工位1"))->flow.node(QString::fromUtf8(sz)); };
    QVector<TemplateItem> vec = parseTemplates(node("单份")->params.value(keyTemplates()).toString());
    REQUIRE(vec.size() == 2);
    CHECK(vec[0].bOn);
    CHECK(vec[0].strRefImage == QStringLiteral("assets/工位1/单份.ref.png"));
    CHECK_FALSE(vec[1].bOn);   // 20261011 ZJH 停用：产线不训它
    CHECK(vec[1].strRefImage.isEmpty());
    // 20261011 ZJH 训练通过时连「启用」一起写（writeEntryModel 的多模板分支认 on）
    REQUIRE(writeEntryModel(&sol, accessReg(), nullptr, accessEntry(QStringLiteral("单份"), 1, vec[1].strName),
                            QVariantMap{{QStringLiteral("refImage"), QStringLiteral("assets/工位1/单份.模板2.v1-x.ref.png")}, {QStringLiteral("on"), true}},
                            QString(), &strErr));
    vec = parseTemplates(node("单份")->params.value(keyTemplates()).toString());
    REQUIRE(vec.size() == 2);
    CHECK(vec[1].bOn);
    // 20261011 ZJH 删平键那份（多模板节点的第 2 份）：平键改认第一份
    REQUIRE(removeTemplateItem(&sol, accessReg(), accessEntry(QStringLiteral("多模板"), 1, QStringLiteral("模板2")), &strErr));
    vec = parseTemplates(node("多模板")->params.value(keyTemplates()).toString());
    REQUIRE(vec.size() == 1);
    CHECK(node("多模板")->params.value(QStringLiteral("refImage")).toString() == vec[0].strRefImage);
    // 20261011 ZJH 只剩一份：拒绝
    CHECK_FALSE(removeTemplateItem(&sol, accessReg(), accessEntry(QStringLiteral("多模板"), 0, QStringLiteral("模板")), &strErr));
    CHECK_FALSE(strErr.isEmpty());
}
