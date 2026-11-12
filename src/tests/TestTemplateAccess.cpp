// 20261011 ZJH Q2c-T3：模板制作页条目读写的用例（设计 §4）。两种存法各钉它的不变式：
//   单份 = 节点键、一次一批；多模板只换第 i 份、平键属于第 i 份时同批跟上（否则不碰）。
// 20261102 ZJH U2 删 BV：BV 按品种经编辑器写那一槽的用例删了；装配位置工位里的 Mark（形状匹配）按单份写节点键。
#include <doctest/doctest.h>
#include "AsmTrunk.h"
#include "AssemblyDef.h"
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
// 20261102 ZJH 装配工位：两个位置工位里各一个 Mark（生成器出的形状匹配）
Solution accessAsmSolution() {
    Solution sol = Solution::makeEmpty(QStringLiteral("对位读写"));
    sol.cameras.insert(QStringLiteral("相机1"), QJsonObject());
    StationDef st;
    st.strName = QStringLiteral("装配1");
    AssemblyDef d;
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
    REQUIRE_MESSAGE(writeEntryModel(&sol, accessReg(), e,
                                    QVariantMap{{QStringLiteral("refImage"), QStringLiteral("assets/工位1/单份.v2-x.ref.png")},
                                                {QStringLiteral("modelRoi"), accessRoi(11, 21, 31, 41)}},
                                    QStringLiteral("模板生效 v2"), &strErr),
                    strErr.toStdString());
    CHECK(nBatches == 1);
    CHECK(sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("单份"))->params.value(QStringLiteral("refImage")).toString()
          == QStringLiteral("assets/工位1/单份.v2-x.ref.png"));
    CHECK(cap.auditLines(QStringLiteral("模板生效 v2")).size() == 1);
    // 20261011 ZJH 查找期键：改了就生效
    REQUIRE(writeEntryLive(&sol, accessReg(), e, QStringLiteral("scoreMin"), 0.9, &strErr));
    CHECK(passThreshold(sol, accessReg(), e) == doctest::Approx(0.9));
    // 20261011 ZJH 不认识的查找期键（不在能力表里）拒写
    CHECK_FALSE(writeEntryLive(&sol, accessReg(), e, QStringLiteral("contrast"), 40, &strErr));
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
    REQUIRE_MESSAGE(writeEntryModel(&sol, accessReg(), e2,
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
    REQUIRE(writeEntryModel(&sol, accessReg(), e1, QVariantMap{{QStringLiteral("refImage"), QStringLiteral("assets/工位1/多模板.模板.v2-z.ref.png")}},
                            QString(), &strErr));
    CHECK(parseTemplates(node()->params.value(keyTemplates()).toString())[0].strRefImage == QStringLiteral("assets/工位1/多模板.模板.v2-z.ref.png"));
    CHECK(node()->params.value(QStringLiteral("refImage")).toString() == QStringLiteral("assets/工位1/多模板.模板2.v3-y.ref.png"));
    // 20261011 ZJH 份号越界：拒
    CHECK_FALSE(writeEntryModel(&sol, accessReg(), accessEntry(QStringLiteral("多模板"), 5, QStringLiteral("没有")), QVariantMap{}, QString(), &strErr));
}

TEST_CASE("Q2c-T3 条目读写：装配位置工位里的 Mark（形状匹配）按单份写节点键") {
    Solution sol = accessAsmSolution();
    const TemplateEntryList lst = templateEntries(sol, accessReg());   // 20261102 ZJH 两个位置各一条
    REQUIRE(lst.vecEntries.size() == 2);
    const TemplateEntry eObj = lst.vecEntries[1];   // 20261102 ZJH 左对象
    const auto mark = [&sol](const QString& strStation) { return sol.station(strStation)->flow.node(QStringLiteral("Mark")); };
    QString strErr;
    // 20261102 ZJH 写建模键：落在位置工位里那个 Mark 节点上，读回一致
    REQUIRE_MESSAGE(writeEntryModel(&sol, accessReg(), eObj, QVariantMap{{QStringLiteral("refImage"), QStringLiteral("assets/对象.ref.png")}},
                                    QString(), &strErr),
                    strErr.toStdString());
    CHECK(mark(eObj.strStation)->params.value(QStringLiteral("refImage")).toString() == QStringLiteral("assets/对象.ref.png"));
    CHECK(readEntryModel(sol, accessReg(), eObj).value(QStringLiteral("refImage")).toString() == QStringLiteral("assets/对象.ref.png"));
    // 20261102 ZJH 另一个位置的 Mark 不动
    CHECK(mark(lst.vecEntries[0].strStation)->params.value(QStringLiteral("refImage")).toString() != QStringLiteral("assets/对象.ref.png"));
}

TEST_CASE("Q2c-T3 条目读写：节点不在——读空表、写拒绝") {
    Solution sol = accessSolution();
    const TemplateEntry e = accessEntry(QStringLiteral("没有这个节点"));
    CHECK(readEntryModel(sol, accessReg(), e).isEmpty());
    QString strErr;
    CHECK_FALSE(writeEntryModel(&sol, accessReg(), e, QVariantMap{{QStringLiteral("refImage"), QStringLiteral("a.png")}}, QString(), &strErr));
    CHECK_FALSE(strErr.isEmpty());
    CHECK(templateItemModelKeys().contains(QStringLiteral("origin")));
}

TEST_CASE("Q2c-T8 评估覆盖：单份放建模键并压门限；多模板只启用这一份；装配 Mark 同单份") {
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
    // 20261102 ZJH 装配位置工位里的 Mark（形状匹配）：同单份——建模键原样放、minScore 压到地板，没有品种 / 候补键
    Solution asmSol = accessAsmSolution();
    const TemplateEntryList lst = templateEntries(asmSol, accessReg());
    REQUIRE(lst.vecEntries.size() == 2);
    const QVariantMap flat = evalOverrides(asmSol, accessReg(), lst.vecEntries[1], QVariantMap{{QStringLiteral("refImage"), QStringLiteral("o.png")}}, 0.4);
    CHECK(flat.value(QStringLiteral("refImage")).toString() == QStringLiteral("o.png"));
    CHECK(flat.value(QStringLiteral("minScore")).toDouble() == doctest::Approx(0.4));
    CHECK_FALSE(flat.contains(QStringLiteral("product")));
    CHECK_FALSE(flat.contains(QStringLiteral("candStart")));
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
    REQUIRE(writeEntryModel(&sol, accessReg(), accessEntry(QStringLiteral("单份"), 1, vec[1].strName),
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

// 20261112 ZJH 用户走查现象 C：模板页「新增模板」得到的是停用、没参考图（没训练过）的一份；右栏「产线启用」原来能直接勾上，
// 之后整站装参数失败（「模板「X」训练失败：refImage 为空，无法训练」）。访问层拒绝「启用没训练过的一份」：方案不变、说原因；训过的份启停照旧；停用任何份都不拦
TEST_CASE("fix C setTemplateEnabled refuses to enable a template that was never trained (no reference image): solution unchanged, reason given; trained ones and disabling still work") {
    Solution sol = accessSolution();
    QString strErr;
    REQUIRE(addTemplateItem(&sol, accessReg(), QStringLiteral("工位1"), QStringLiteral("单份"), &strErr) == 1);   // 20261112 ZJH 新增一份停用的空模板（下标 1）
    const auto node = [&sol](const char* sz) { return sol.station(QStringLiteral("工位1"))->flow.node(QString::fromUtf8(sz)); };
    QVector<TemplateItem> vec = parseTemplates(node("单份")->params.value(keyTemplates()).toString());
    REQUIRE(vec.size() == 2);
    REQUIRE(vec[1].strRefImage.isEmpty());   // 20261112 ZJH 夹具自检：新增的这份没训练过
    REQUIRE_FALSE(vec[1].bOn);
    const TemplateEntry eNew = accessEntry(QStringLiteral("单份"), 1, vec[1].strName);   // 20261112 ZJH 没训练过的那一份
    const QByteArray baBefore = QJsonDocument(sol.toJson()).toJson(QJsonDocument::Compact);   // 20261112 ZJH 拒绝前的方案
    // ---- 启用没训练过的一份：拒，说原因，方案一个字不动 ----
    CHECK_FALSE(setTemplateEnabled(&sol, accessReg(), eNew, true, &strErr));
    CHECK(strErr.contains(QStringLiteral("还没训练")));
    const bool bSolutionSame = QJsonDocument(sol.toJson()).toJson(QJsonDocument::Compact) == baBefore;   // 20261112 ZJH 方案一个字没动（不把整份 JSON 打进失败输出）
    CHECK(bSolutionSame);
    // ---- 停用它（本来就停用）不拦；训过的一份（第一份）启停照旧 ----
    strErr.clear();
    CHECK(setTemplateEnabled(&sol, accessReg(), eNew, false, &strErr));
    CHECK(setTemplateEnabled(&sol, accessReg(), accessEntry(QStringLiteral("单份"), 0, vec[0].strName), false, &strErr));
    CHECK_FALSE(parseTemplates(node("单份")->params.value(keyTemplates()).toString())[0].bOn);
    CHECK(setTemplateEnabled(&sol, accessReg(), accessEntry(QStringLiteral("单份"), 0, vec[0].strName), true, &strErr));
    CHECK(parseTemplates(node("单份")->params.value(keyTemplates()).toString())[0].bOn);
    // ---- 训练通过（写了参考图）之后同一份就能启用了 ----
    REQUIRE(writeEntryModel(&sol, accessReg(), eNew, QVariantMap{{QStringLiteral("refImage"), QStringLiteral("assets/工位1/单份.模板2.v1-x.ref.png")}}, QString(), &strErr));
    CHECK(setTemplateEnabled(&sol, accessReg(), eNew, false, &strErr));
    CHECK(setTemplateEnabled(&sol, accessReg(), eNew, true, &strErr));
}
