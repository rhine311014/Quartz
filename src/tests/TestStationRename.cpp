// 20261024 ZJH P2-a5 工位改名的盘上那一层与组合根那一跳（设计 docs/superpowers/specs/2026-10-23-quartz-p2a-from-zero-design.md §2 P2a-13；
// 摸底 docs/superpowers/specs/2026-10-24-quartz-station-rename-survey.md）。
//
// 为什么非测不可：
//   · 工位名是全局身份键：同流程别的配方的参数键、参数里的资产路径（模板、金样）、模板版本库目录与清单、界面布局里绑的工位都按它找——漏一处，
//     切到那份配方时工具按缺省跑、版本历史断、显示控件空着，而且都不报错；
//   · 盘上一改就是好几样：一处失败要整体退回，不然方案与盘上对不上（方案里叫新名、一半资产还在旧目录）；
//   · 资产路径的前缀可能套着前缀（配方「工位1」的前缀 assets/工位1 下面还有别的工位），换路径必须按最长前缀认，不能误伤别的工位。
#include <doctest/doctest.h>
#include "AtomicFile.h"          // foundation::backupPathOf
#include "Logger.h"              // 审计收进内存
#include "RecipeDoc.h"
#include "Solution.h"
#include "StationEdit.h"         // 被测：renameStationOnLine
#include "CalibHost.h"            // 20261111 ZJH P4 评审 T8：复制标定的审计
#include "StationRename.h"       // 被测：改写、计划、执行
#include "TemplateVersions.h"    // versionStoreSegment：版本库目录名
#include "AsmCreate.h"           // 评审 7：装配新建同一套名字规则
#include "AssemblyDef.h"
#include "TriggerStationTool.h"  // kTriggerStationType
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QProcess>   // 20261029 ZJH 审核 A6-2：mklink /J 建联接点
#include <QTemporaryDir>
#include <QUuid>

#include <memory>

using namespace quartz;
using namespace quartz::app;
using namespace quartz::vision;

namespace {

// 20261024 ZJH 审计收进内存
struct RenameDiskAudit {
    struct MemorySink : foundation::ILogSink {
        void write(const foundation::LogEntry&, const QString& strLine) override { QMutexLocker l(&mutex); lstLines.append(strLine); }
        QStringList snapshot() const { QMutexLocker l(&mutex); return lstLines; }
        mutable QMutex mutex;
        QStringList lstLines;
    };
    RenameDiskAudit() : strDir(QDir::tempPath() + QStringLiteral("/quartz_rename_disk_log_") + QUuid::createUuid().toString(QUuid::WithoutBraces)) {
        QDir().mkpath(strDir);
        foundation::Logger::instance().resetForTests();
        pMem = std::make_shared<MemorySink>();
        foundation::Logger::instance().addSink(pMem);
        foundation::LoggerConfig c;
        c.strDir = strDir;
        REQUIRE(foundation::Logger::instance().start(c));
    }
    ~RenameDiskAudit() {
        foundation::Logger::instance().resetForTests();
        QDir(strDir).removeRecursively();
    }
    int count(const QString& strKey) {
        REQUIRE(foundation::Logger::instance().flush());
        int n = 0;
        for (const QString& s : pMem->snapshot()) n += (s.contains(QStringLiteral("audit")) && s.contains(strKey)) ? 1 : 0;
        return n;
    }
    QString strDir;
    std::shared_ptr<MemorySink> pMem;
};

// 20261024 ZJH 写一个文件（建好目录）
void writeText(const QString& strPath, const QByteArray& ba) {
    QDir().mkpath(QFileInfo(strPath).absolutePath());
    QFile f(strPath);
    REQUIRE(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    f.write(ba);
}
QByteArray readBytes(const QString& strPath) {
    QFile f(strPath);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
QJsonObject readObj(const QString& strPath) { return QJsonDocument::fromJson(readBytes(strPath)).object(); }

// 20261024 ZJH 名字：「工位 2」→「终检 2」（带空格：资产目录按原名、版本库目录按净化名「工位_2」，两套）；前缀 assets 与配方自己的 assets/小件
StationRenameNames demoNames() { return makeRenameNames(QStringLiteral("工位 2"), QStringLiteral("终检 2"), {QStringLiteral("assets"), QStringLiteral("assets/小件/")}); }

// 20261024 ZJH 方案：工位1（触发工位节点触发「工位 2」）、「工位 2」（软触发，一个模板节点参数指着资产）
Solution demoSolution() {
    Solution s = Solution::makeEmpty(QStringLiteral("线A"));
    s.stations << Solution::makeInspectionStation(QStringLiteral("工位1"), {QStringLiteral("C1")})
               << Solution::makeInspectionStation(QStringLiteral("工位 2"), {QStringLiteral("C2")});
    s.stations[1].trigger = TriggerMode::Software;
    FlowNode trig;
    trig.strName = QStringLiteral("触发");
    trig.strType = QString::fromLatin1(kTriggerStationType);
    trig.params.set(QStringLiteral("target"), QStringLiteral("工位 2"));
    s.stations[0].flow.nodes << trig;
    FlowNode tpl;
    tpl.strName = QStringLiteral("定位");
    tpl.strType = QStringLiteral("ShapeMatch");
    tpl.params.set(QStringLiteral("modelFile"), QStringLiteral("assets/小件/工位 2/定位.shm"));
    s.stations[1].flow.nodes << tpl;
    s.extra.insert(QStringLiteral("flow"), QStringLiteral("线A"));
    s.extra.insert(QStringLiteral("assetDir"), QStringLiteral("assets/小件"));
    s.clearDirty();
    return s;
}

}  // namespace

TEST_CASE("P2-a5 renamedAssetPath: only the whole segment right after the owning (longest) prefix; the version-store name is renamed to its sanitized counterpart") {
    const StationRenameNames n = demoNames();
    CHECK(n.strOldSafe == QStringLiteral("工位_2"));
    CHECK(n.strNewSafe == QStringLiteral("终检_2"));
    CHECK(n.lstPrefixes == QStringList{QStringLiteral("assets/小件"), QStringLiteral("assets")});   // 20261024 ZJH 去结尾斜杠、长的在前
    CHECK(renamedAssetPath(QStringLiteral("assets/工位 2/定位.shm"), n) == QStringLiteral("assets/终检 2/定位.shm"));
    CHECK(renamedAssetPath(QStringLiteral("assets/小件/工位 2/定位.shm"), n) == QStringLiteral("assets/小件/终检 2/定位.shm"));
    CHECK(renamedAssetPath(QStringLiteral("assets/小件/工位_2/versions/定位.v3.shm"), n) == QStringLiteral("assets/小件/终检_2/versions/定位.v3.shm"));
    CHECK(renamedAssetPath(QStringLiteral("assets/工位 2"), n) == QStringLiteral("assets/终检 2"));   // 20261024 ZJH 目录本身
    CHECK(renamedAssetPath(QStringLiteral("assets/工位 20/x.shm"), n) == QStringLiteral("assets/工位 20/x.shm"));   // 20261024 ZJH 整段比：不吃「工位 20」
    CHECK(renamedAssetPath(QStringLiteral("other/工位 2/x.shm"), n) == QStringLiteral("other/工位 2/x.shm"));       // 20261024 ZJH 不在前缀下
    CHECK(renamedAssetPath(QStringLiteral("工位 2"), n) == QStringLiteral("工位 2"));                              // 20261024 ZJH 普通文字
    // 20261024 ZJH 配方「工位1」的前缀 assets/工位1 下面「工位1」以外的工位：按最长前缀认，不当成工位1 的
    const StationRenameNames n1 = makeRenameNames(QStringLiteral("工位1"), QStringLiteral("新1"), {QStringLiteral("assets"), QStringLiteral("assets/工位1")});
    CHECK(renamedAssetPath(QStringLiteral("assets/工位1/工位2/x.shm"), n1) == QStringLiteral("assets/工位1/工位2/x.shm"));
    CHECK(renamedAssetPath(QStringLiteral("assets/工位1/工位1/x.shm"), n1) == QStringLiteral("assets/工位1/新1/x.shm"));
    CHECK(renamedAssetPath(QStringLiteral("assets/工位1/x.shm"), n1) == QStringLiteral("assets/工位1/x.shm"));   // 20261024 ZJH 前缀 assets/工位1 下的文件（不是工位目录）
}

TEST_CASE("P2-a5 renameAssetPathsIn: whole-value paths, structured values and JSON text (multi-template lists) are renamed; numbers and other stations' paths are not") {
    const StationRenameNames n = demoNames();
    abi::ParamSet ps;
    ps.set(QStringLiteral("modelFile"), QStringLiteral("assets/小件/工位 2/定位.shm"));
    ps.set(QStringLiteral("templates"), QStringLiteral(R"([{"name":"A","refImage":"assets/小件/工位 2/定位.A.ref.png"},{"name":"B","refImage":"assets/小件/工位1/B.png"}])"));
    ps.set(QStringLiteral("roi"), QVariantMap{{QStringLiteral("maskFile"), QStringLiteral("assets/工位 2/m.png")}, {QStringLiteral("x"), 10}});
    ps.set(QStringLiteral("minScore"), 0.5);
    ps.set(QStringLiteral("other"), QStringLiteral("assets/小件/工位1/x.shm"));
    CHECK(renameAssetPathsIn(ps, n));
    CHECK(ps.value(QStringLiteral("modelFile")).toString() == QStringLiteral("assets/小件/终检 2/定位.shm"));
    const QString strTpl = ps.value(QStringLiteral("templates")).toString();
    CHECK(strTpl.contains(QStringLiteral("assets/小件/终检 2/定位.A.ref.png")));
    CHECK(strTpl.contains(QStringLiteral("assets/小件/工位1/B.png")));
    CHECK_FALSE(strTpl.contains(QStringLiteral("\n")));   // 20261024 ZJH 紧凑写回
    CHECK(ps.value(QStringLiteral("roi")).toMap().value(QStringLiteral("maskFile")).toString() == QStringLiteral("assets/终检 2/m.png"));
    CHECK(ps.value(QStringLiteral("roi")).toMap().value(QStringLiteral("x")).toInt() == 10);
    CHECK(ps.value(QStringLiteral("minScore")).toDouble() == doctest::Approx(0.5));
    CHECK(ps.value(QStringLiteral("other")).toString() == QStringLiteral("assets/小件/工位1/x.shm"));
    abi::ParamSet psNone;
    psNone.set(QStringLiteral("other"), QStringLiteral("assets/小件/工位1/x.shm"));
    CHECK_FALSE(renameAssetPathsIn(psNone, n));
}

TEST_CASE("P2-a5 renameStationInRecipe / Layout / Manifest: keys, trigger targets by the renamed solution's node types, paths; layout station props at any depth; manifest entry and file paths") {
    const StationRenameNames n = demoNames();
    Solution after = demoSolution();
    QString strErr;
    REQUIRE_MESSAGE(after.renameStation(QStringLiteral("工位 2"), QStringLiteral("终检 2"), &strErr), strErr.toStdString());
    RecipeDoc doc;
    doc.strName = QStringLiteral("乙");
    doc.strFlow = QStringLiteral("线A");
    abi::ParamSet psTpl;
    psTpl.set(QStringLiteral("modelFile"), QStringLiteral("assets/工位 2/定位.shm"));
    doc.mapParams.insert(QStringLiteral("工位 2/定位"), psTpl);
    abi::ParamSet psTrig;
    psTrig.set(QStringLiteral("target"), QStringLiteral("工位 2"));
    doc.mapParams.insert(QStringLiteral("工位1/触发"), psTrig);
    abi::ParamSet psOther;   // 20261024 ZJH 别的工位、不是触发工位的「target」不动
    psOther.set(QStringLiteral("target"), QStringLiteral("工位 2"));
    doc.mapParams.insert(QStringLiteral("工位1/图像源"), psOther);
    CHECK(renameStationInRecipe(doc, after, n));
    CHECK_FALSE(doc.mapParams.contains(QStringLiteral("工位 2/定位")));
    REQUIRE(doc.mapParams.contains(QStringLiteral("终检 2/定位")));
    CHECK(doc.mapParams.value(QStringLiteral("终检 2/定位")).value(QStringLiteral("modelFile")).toString() == QStringLiteral("assets/终检 2/定位.shm"));
    CHECK(doc.mapParams.value(QStringLiteral("工位1/触发")).value(QStringLiteral("target")).toString() == QStringLiteral("终检 2"));
    CHECK(doc.mapParams.value(QStringLiteral("工位1/图像源")).value(QStringLiteral("target")).toString() == QStringLiteral("工位 2"));
    CHECK_FALSE(renameStationInRecipe(doc, after, n));   // 20261024 ZJH 再来一遍：没东西可改
    // 20261024 ZJH 布局：控件 mapProps.station、旧格式 config.station，任意深度
    QJsonObject oLayout{{QStringLiteral("version"), 2},
                        {QStringLiteral("screens"), QJsonArray{QJsonObject{{QStringLiteral("widgets"),
                            QJsonArray{QJsonObject{{QStringLiteral("mapProps"), QJsonObject{{QStringLiteral("station"), QStringLiteral("工位 2")}}}},
                                       QJsonObject{{QStringLiteral("mapProps"), QJsonObject{{QStringLiteral("station"), QStringLiteral("工位1")}}}},
                                       QJsonObject{{QStringLiteral("config"), QJsonObject{{QStringLiteral("station"), QStringLiteral("工位 2")}}}}}}}}}};
    CHECK(renameStationInLayout(oLayout, n));
    const QString strLayout = QString::fromUtf8(QJsonDocument(oLayout).toJson(QJsonDocument::Compact));
    CHECK(strLayout.count(QStringLiteral("终检 2")) == 2);
    CHECK(strLayout.contains(QStringLiteral("工位1")));
    CHECK_FALSE(strLayout.contains(QStringLiteral("工位 2")));
    CHECK_FALSE(renameStationInLayout(oLayout, n));
    // 20261024 ZJH 版本清单
    QJsonObject oMan{{QStringLiteral("entry"), QStringLiteral("工位 2/定位#A")},
                     {QStringLiteral("versions"), QJsonArray{QJsonObject{{QStringLiteral("v"), 1},
                         {QStringLiteral("files"), QJsonArray{QJsonObject{{QStringLiteral("path"), QStringLiteral("assets/小件/工位_2/versions/定位.v1.shm")}}}},
                         {QStringLiteral("params"), QJsonObject{{QStringLiteral("modelFile"), QStringLiteral("assets/小件/工位 2/定位.shm")}}}}}}};
    CHECK(renameStationInManifest(oMan, n));
    CHECK(oMan.value(QStringLiteral("entry")).toString() == QStringLiteral("终检 2/定位#A"));
    const QString strMan = QString::fromUtf8(QJsonDocument(oMan).toJson(QJsonDocument::Compact));
    CHECK(strMan.contains(QStringLiteral("assets/小件/终检_2/versions/定位.v1.shm")));
    CHECK(strMan.contains(QStringLiteral("assets/小件/终检 2/定位.shm")));
    QJsonObject oOther{{QStringLiteral("entry"), QStringLiteral("工位 20/定位")}};   // 20261024 ZJH 别的工位
    CHECK_FALSE(renameStationInManifest(oOther, n));
    // 20261024 ZJH 快照参数里的多模板清单是一串 JSON 文本：解开换路径、紧凑写回
    QJsonObject oText{{QStringLiteral("entry"), QStringLiteral("工位1/定位")},
                      {QStringLiteral("params"), QJsonObject{{QStringLiteral("templates"), QStringLiteral(R"([{"refImage":"assets/小件/工位 2/A.png"}])")}}}};
    CHECK(renameStationInManifest(oText, n));
    CHECK(oText.value(QStringLiteral("params")).toObject().value(QStringLiteral("templates")).toString() == QStringLiteral(R"([{"refImage":"assets/小件/终检 2/A.png"}])"));
}

TEST_CASE("P2-a5 name rules: a trailing dot and Windows device names are refused; assembly creation uses the same rules and a clash ignoring case") {
    CHECK(Solution::stationNameProblem(QStringLiteral("A.")).contains(QStringLiteral("结尾")));
    CHECK(Solution::stationNameProblem(QStringLiteral("NUL")).contains(QStringLiteral("保留名")));
    CHECK(Solution::stationNameProblem(QStringLiteral("com1.txt")).contains(QStringLiteral("保留名")));
    CHECK(Solution::stationNameProblem(QStringLiteral("CONSOLE")).isEmpty());   // 20261024 ZJH 只是开头像：不算
    Solution s = demoSolution();
    QString strErr;
    CHECK_FALSE(assembly::createAssemblyStation(&s, QStringLiteral("工位1"), assembly::defaultAssemblyDef({QStringLiteral("C9")}, QStringList()), nullptr, &strErr));
    CHECK(strErr.contains(QStringLiteral("工位1")));
    s.stations[0].strName = QStringLiteral("Line1");
    CHECK_FALSE(assembly::createAssemblyStation(&s, QStringLiteral("line1"), assembly::defaultAssemblyDef({QStringLiteral("C9")}, QStringList()), nullptr, &strErr));
    CHECK(strErr.contains(QStringLiteral("Line1")));
    CHECK_FALSE(assembly::createAssemblyStation(&s, QStringLiteral("a:b"), assembly::defaultAssemblyDef({QStringLiteral("C9")}, QStringList()), nullptr, &strErr));
    CHECK(strErr.contains(QStringLiteral("不能含")));
}

TEST_CASE("P2-a5 newStationRowProblem: the new-solution / add-station row uses the same name rules as the kernel") {
    ui::NewStationRow row;
    row.lstCameras = {QStringLiteral("C1")};
    row.strName = QStringLiteral("a:b");
    CHECK(ui::newStationRowProblem(row).contains(QStringLiteral("不能含")));
    row.strName = QStringLiteral("a/b");
    CHECK(ui::newStationRowProblem(row).contains(QStringLiteral("不能含")));
    row.strName = QStringLiteral(" 工位 1 ");
    CHECK(ui::newStationRowProblem(row).isEmpty());
    row.strName = QString();   // 20261024 ZJH 空名照旧由 addStation 报
    CHECK(ui::newStationRowProblem(row).isEmpty());
}

TEST_CASE("P2-a5 otherFlowsHaveStation: other flow files only; an unreadable one counts as using it") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strFlows = tmp.path() + QStringLiteral("/flows");
    writeText(strFlows + QStringLiteral("/线A.flow.json"), R"({"name":"线A","stations":[{"name":"工位 2"}]})");
    CHECK_FALSE(otherFlowsHaveStation(strFlows, QStringLiteral("线A"), QStringLiteral("工位 2")));   // 20261024 ZJH 只有自己
    writeText(strFlows + QStringLiteral("/线B.flow.json"), R"({"name":"线B","stations":[{"name":"工位1"}]})");
    CHECK_FALSE(otherFlowsHaveStation(strFlows, QStringLiteral("线A"), QStringLiteral("工位 2")));
    writeText(strFlows + QStringLiteral("/线C.flow.json"), R"({"name":"线C","stations":[{"name":"工位 2"}]})");
    CHECK(otherFlowsHaveStation(strFlows, QStringLiteral("线A"), QStringLiteral("工位 2")));
    QFile::remove(strFlows + QStringLiteral("/线C.flow.json"));
    writeText(strFlows + QStringLiteral("/坏.flow.json"), "{ not json");
    CHECK(otherFlowsHaveStation(strFlows, QStringLiteral("线A"), QStringLiteral("工位 2")));
}

namespace {

// 20261024 ZJH 盘上现场：<recipes>/甲.recipe.json（当前）、乙.recipe.json（同流程）、丙.recipe.json（别的流程）、各自的布局文件、
// assets/小件/工位 2/定位.shm、assets/小件/工位_2/versions/定位.json、assets/工位 2/老.shm
struct DiskRig {
    QTemporaryDir tmp;
    QString strRoot;
    QString pathOf(const QString& strRel) const { return strRoot + QLatin1Char('/') + strRel; }
    DiskRig() {
        REQUIRE(tmp.isValid());
        strRoot = tmp.path();
        auto fnRecipe = [this](const QString& strFile, const QString& strName, const QString& strFlow, const QString& strAssetDir) {
            RecipeDoc d;
            d.strName = strName;
            d.strFlow = strFlow;
            d.strAssetDir = strAssetDir;
            abi::ParamSet ps;
            ps.set(QStringLiteral("modelFile"), (strAssetDir.isEmpty() ? QStringLiteral("assets") : strAssetDir) + QStringLiteral("/工位 2/定位.shm"));
            d.mapParams.insert(QStringLiteral("工位 2/定位"), ps);
            QString strErr;
            REQUIRE_MESSAGE(d.save(pathOf(strFile), &strErr), strErr.toStdString());
            writeText(pathOf(QString(strFile).replace(QStringLiteral(".json"), QStringLiteral(".layout.json"))),
                      R"({"version":2,"w":[{"mapProps":{"station":"工位 2"}}]})");
        };
        fnRecipe(QStringLiteral("甲.recipe.json"), QStringLiteral("甲"), QStringLiteral("线A"), QStringLiteral("assets/小件"));
        fnRecipe(QStringLiteral("乙.recipe.json"), QStringLiteral("乙"), QStringLiteral("线A"), QString());
        fnRecipe(QStringLiteral("丙.recipe.json"), QStringLiteral("丙"), QStringLiteral("线B"), QString());
        writeText(pathOf(QStringLiteral("assets/小件/工位 2/定位.shm")), "model");
        writeText(pathOf(QStringLiteral("assets/小件/工位_2/versions/定位.json")),
                  R"({"entry":"工位 2/定位","versions":[{"v":1,"files":[{"path":"assets/小件/工位_2/versions/定位.v1.shm","md5":""}]}]})");
        writeText(pathOf(QStringLiteral("assets/小件/工位_2/versions/定位.v1.shm")), "v1");
        writeText(pathOf(QStringLiteral("assets/工位 2/老.shm")), "old");
        writeText(pathOf(QStringLiteral("flows/线A.flow.json")), R"({"name":"线A","stations":[{"name":"工位1"},{"name":"工位 2"}]})");
    }
    RenamePlanInput input() const {
        RenamePlanInput in;
        in.lstRecipePaths = {pathOf(QStringLiteral("甲.recipe.json")), pathOf(QStringLiteral("乙.recipe.json")), pathOf(QStringLiteral("丙.recipe.json"))};
        in.strFlow = QStringLiteral("线A");
        in.strCurrentRecipePath = pathOf(QStringLiteral("甲.recipe.json"));
        in.strRecipeDir = strRoot;
        in.lstPrefixes = {QStringLiteral("assets/小件")};
        return in;
    }
};

// 20261024 ZJH 改名后的方案（触发工位节点的类型要靠它认）
Solution renamedDemo() {
    Solution s = demoSolution();
    QString strErr;
    REQUIRE(s.renameStation(QStringLiteral("工位 2"), QStringLiteral("终检 2"), &strErr));
    return s;
}

}  // namespace

TEST_CASE("P2-a5 planStationRename + apply: sibling recipe rewritten (current and other-flow ones untouched), every layout, both asset dirs moved, the manifest rewritten where it lands; undo puts everything back") {
    DiskRig rig;
    const QByteArray baCurrent = readBytes(rig.pathOf(QStringLiteral("甲.recipe.json")));
    const QByteArray baOtherFlow = readBytes(rig.pathOf(QStringLiteral("丙.recipe.json")));
    const QByteArray baSibling = readBytes(rig.pathOf(QStringLiteral("乙.recipe.json")));
    RenameDiskPlan plan;
    StationRenameNames names;
    QString strErr;
    REQUIRE_MESSAGE(planStationRename(rig.input(), renamedDemo(), QStringLiteral("工位 2"), QStringLiteral("终检 2"), &plan, &names, &strErr), strErr.toStdString());
    CHECK(QFileInfo::exists(rig.pathOf(QStringLiteral("assets/小件/工位 2"))));   // 20261024 ZJH 定计划不动盘
    CHECK(plan.vecDirs.size() == 3);   // 20261024 ZJH assets/小件/工位 2、assets/小件/工位_2、assets/工位 2
    std::function<void()> fnUndo;
    REQUIRE_MESSAGE(applyStationRenamePlan(plan, &strErr, &fnUndo), strErr.toStdString());
    // 20261024 ZJH 同流程的乙：键换名、路径换名
    const QJsonObject oB = readObj(rig.pathOf(QStringLiteral("乙.recipe.json")));
    CHECK(oB.value(QStringLiteral("params")).toObject().contains(QStringLiteral("终检 2/定位")));
    CHECK(oB.value(QStringLiteral("params")).toObject().value(QStringLiteral("终检 2/定位")).toObject().value(QStringLiteral("modelFile")).toString() == QStringLiteral("assets/终检 2/定位.shm"));
    CHECK(QFileInfo::exists(foundation::backupPathOf(rig.pathOf(QStringLiteral("乙.recipe.json")))));   // 20261024 ZJH 留了 .bak
    CHECK(readBytes(rig.pathOf(QStringLiteral("甲.recipe.json"))) == baCurrent);     // 20261024 ZJH 当前那份：参数随存盘写
    CHECK(readBytes(rig.pathOf(QStringLiteral("丙.recipe.json"))) == baOtherFlow);   // 20261024 ZJH 别的流程：不碰
    // 20261024 ZJH 布局：同流程两份（含当前那份）改了；别的流程那份的布局不在计划里
    CHECK(readBytes(rig.pathOf(QStringLiteral("甲.recipe.layout.json"))).contains("终检 2"));
    CHECK(readBytes(rig.pathOf(QStringLiteral("乙.recipe.layout.json"))).contains("终检 2"));
    CHECK(readBytes(rig.pathOf(QStringLiteral("丙.recipe.layout.json"))).contains("工位 2"));
    // 20261024 ZJH 资产目录与版本库目录搬了，清单在新位置、内容改了
    CHECK_FALSE(QFileInfo::exists(rig.pathOf(QStringLiteral("assets/小件/工位 2"))));
    CHECK(readBytes(rig.pathOf(QStringLiteral("assets/小件/终检 2/定位.shm"))) == "model");
    CHECK(readBytes(rig.pathOf(QStringLiteral("assets/终检 2/老.shm"))) == "old");
    const QJsonObject oMan = readObj(rig.pathOf(QStringLiteral("assets/小件/终检_2/versions/定位.json")));
    CHECK(oMan.value(QStringLiteral("entry")).toString() == QStringLiteral("终检 2/定位"));
    CHECK(QString::fromUtf8(QJsonDocument(oMan).toJson()).contains(QStringLiteral("assets/小件/终检_2/versions/定位.v1.shm")));
    CHECK(plan.lstTouched.size() >= 5);
    // 20261024 ZJH 整体退回：文件内容、目录全回原样
    REQUIRE(fnUndo);
    fnUndo();
    CHECK(readBytes(rig.pathOf(QStringLiteral("乙.recipe.json"))) == baSibling);
    CHECK(readBytes(rig.pathOf(QStringLiteral("甲.recipe.layout.json"))).contains("工位 2"));
    CHECK(readBytes(rig.pathOf(QStringLiteral("assets/小件/工位 2/定位.shm"))) == "model");
    CHECK(readObj(rig.pathOf(QStringLiteral("assets/小件/工位_2/versions/定位.json"))).value(QStringLiteral("entry")).toString() == QStringLiteral("工位 2/定位"));
    CHECK_FALSE(QFileInfo::exists(rig.pathOf(QStringLiteral("assets/小件/终检 2"))));
    CHECK_FALSE(QFileInfo::exists(rig.pathOf(QStringLiteral("assets/小件/终检_2"))));
}

TEST_CASE("P2-a5 planStationRename refusals touch nothing: a destination directory already there, an unreadable sibling recipe, an unreadable layout") {
    QString strErr;
    SUBCASE("destination already there") {
        DiskRig rig;
        writeText(rig.pathOf(QStringLiteral("assets/小件/终检 2/别的.shm")), "x");
        CHECK_FALSE(planStationRename(rig.input(), renamedDemo(), QStringLiteral("工位 2"), QStringLiteral("终检 2"), nullptr, nullptr, &strErr));
        CHECK(strErr.contains(QStringLiteral("终检 2")));
        CHECK(QFileInfo::exists(rig.pathOf(QStringLiteral("assets/小件/工位 2/定位.shm"))));
    }
    SUBCASE("unreadable sibling recipe") {
        DiskRig rig;
        writeText(rig.pathOf(QStringLiteral("乙.recipe.json")), "{ not json");
        CHECK_FALSE(planStationRename(rig.input(), renamedDemo(), QStringLiteral("工位 2"), QStringLiteral("终检 2"), nullptr, nullptr, &strErr));
        CHECK(strErr.contains(QStringLiteral("乙.recipe.json")));
    }
    SUBCASE("unreadable layout") {
        DiskRig rig;
        writeText(rig.pathOf(QStringLiteral("乙.recipe.layout.json")), "{ not json");
        CHECK_FALSE(planStationRename(rig.input(), renamedDemo(), QStringLiteral("工位 2"), QStringLiteral("终检 2"), nullptr, nullptr, &strErr));
        CHECK(strErr.contains(QStringLiteral("乙.recipe.layout.json")));
    }
}

TEST_CASE("P2-a5 applyStationRenamePlan: a step that fails rolls back the ones already done; copy mode leaves the original directory and writes the copy only; case-only renames go through") {
    QString strErr;
    SUBCASE("a failing write rolls back the moves and the writes before it") {
        DiskRig rig;
        RenameDiskPlan plan;
        plan.vecDirs.push_back({rig.pathOf(QStringLiteral("assets/工位 2")), rig.pathOf(QStringLiteral("assets/终检 2")), false});
        plan.vecFiles.push_back({rig.pathOf(QStringLiteral("乙.recipe.json")), QByteArray("{\"changed\":true}")});
        QDir().mkpath(rig.pathOf(QStringLiteral("是个目录.json")));   // 20261024 ZJH 往目录上写：必失败
        plan.vecFiles.push_back({rig.pathOf(QStringLiteral("是个目录.json")), QByteArray("{}")});
        const QByteArray baB = readBytes(rig.pathOf(QStringLiteral("乙.recipe.json")));
        CHECK_FALSE(applyStationRenamePlan(plan, &strErr, nullptr));
        CHECK(strErr.contains(QStringLiteral("退回")));
        CHECK(readBytes(rig.pathOf(QStringLiteral("乙.recipe.json"))) == baB);
        CHECK(readBytes(rig.pathOf(QStringLiteral("assets/工位 2/老.shm"))) == "old");
        CHECK_FALSE(QFileInfo::exists(rig.pathOf(QStringLiteral("assets/终检 2"))));
    }
    SUBCASE("copy mode: shared prefixes (assets, other flows' asset dirs) are copied, this flow's private prefixes still moved") {
        DiskRig rig;
        writeText(rig.pathOf(QStringLiteral("assets/工位_2/versions/老.json")), R"({"entry":"工位 2/老","versions":[]})");   // 20261024 ZJH 共享前缀下的版本库
        RenamePlanInput in = rig.input();
        in.bCopyDirs = true;
        RenameDiskPlan plan;
        REQUIRE(planStationRename(in, renamedDemo(), QStringLiteral("工位 2"), QStringLiteral("终检 2"), &plan, nullptr, &strErr));
        std::function<void()> fnUndo;
        REQUIRE_MESSAGE(applyStationRenamePlan(plan, &strErr, &fnUndo), strErr.toStdString());
        CHECK(readBytes(rig.pathOf(QStringLiteral("assets/工位 2/老.shm"))) == "old");   // 20261024 ZJH 共享前缀：原目录还在
        CHECK(readBytes(rig.pathOf(QStringLiteral("assets/终检 2/老.shm"))) == "old");   // 20261024 ZJH 拷了一份
        CHECK(readObj(rig.pathOf(QStringLiteral("assets/工位_2/versions/老.json"))).value(QStringLiteral("entry")).toString() == QStringLiteral("工位 2/老"));   // 20261024 ZJH 原清单不动
        CHECK(readObj(rig.pathOf(QStringLiteral("assets/终检_2/versions/老.json"))).value(QStringLiteral("entry")).toString() == QStringLiteral("终检 2/老"));   // 20261024 ZJH 拷出来的那份改了
        CHECK_FALSE(QFileInfo::exists(rig.pathOf(QStringLiteral("assets/小件/工位 2"))));   // 20261024 ZJH 本流程配方私有的前缀：照样搬
        CHECK(readBytes(rig.pathOf(QStringLiteral("assets/小件/终检 2/定位.shm"))) == "model");
        fnUndo();
        CHECK_FALSE(QFileInfo::exists(rig.pathOf(QStringLiteral("assets/终检 2"))));    // 20261024 ZJH 退回 = 删掉拷出来的
        CHECK_FALSE(QFileInfo::exists(rig.pathOf(QStringLiteral("assets/终检_2"))));
        CHECK(QFileInfo::exists(rig.pathOf(QStringLiteral("assets/工位 2/老.shm"))));
        CHECK(QFileInfo::exists(rig.pathOf(QStringLiteral("assets/小件/工位 2/定位.shm"))));
        CHECK_FALSE(QFileInfo::exists(rig.pathOf(QStringLiteral("assets/小件/终检_2"))));   // 20261024 ZJH 为版本库新建的上级目录也删了
    }
    SUBCASE("case-only") {
        DiskRig rig;
        writeText(rig.pathOf(QStringLiteral("assets/Line1/a.shm")), "a");
        RenameDiskPlan plan;
        plan.vecDirs.push_back({rig.pathOf(QStringLiteral("assets/Line1")), rig.pathOf(QStringLiteral("assets/LINE1")), false});
        std::function<void()> fnUndo;
        REQUIRE_MESSAGE(applyStationRenamePlan(plan, &strErr, &fnUndo), strErr.toStdString());
        CHECK(QDir(rig.pathOf(QStringLiteral("assets"))).entryList(QDir::Dirs | QDir::NoDotAndDotDot).contains(QStringLiteral("LINE1")));
        fnUndo();
        CHECK(QDir(rig.pathOf(QStringLiteral("assets"))).entryList(QDir::Dirs | QDir::NoDotAndDotDot).contains(QStringLiteral("Line1")));
    }
}

namespace {

// 20261024 ZJH 组合根那一跳的钩子记录
struct HookLog {
    int nReassemble = 0;      // 重装次数
    int nAfter = 0;           // 收尾次数
    int nSaves = 0;           // 存盘次数
    bool bSaveOk = true;      // 存盘成不成
    QStringList lstStorage;   // 存图覆盖：「旧|新|留不留」
};

StationEditHooks hooksFor(HookLog* p) {
    StationEditHooks h;
    h.fnReassemble = [p](QString*) { ++p->nReassemble; return true; };
    h.fnAfter = [p] { ++p->nAfter; };
    return h;
}

StationRenameDisk diskFor(const DiskRig& rig, HookLog* p) {
    StationRenameDisk d;
    const RenamePlanInput in = rig.input();
    d.sib.lstRecipePaths = in.lstRecipePaths;
    d.sib.strFlow = in.strFlow;
    d.sib.strCurrentRecipePath = in.strCurrentRecipePath;
    d.strRecipeDir = rig.strRoot;
    d.strFlowDir = rig.pathOf(QStringLiteral("flows"));
    d.fnSaveCurrent = [p](QString* pErr) {
        ++p->nSaves;
        if (!p->bSaveOk && pErr) *pErr = QStringLiteral("磁盘满");
        return p->bSaveOk;
    };
    d.fnStorageOverride = [p](const QString& a, const QString& b, bool bKeep, QString*) {
        p->lstStorage << a + QLatin1Char('|') + b + QLatin1Char('|') + (bKeep ? QStringLiteral("keep") : QStringLiteral("move"));
        return true;
    };
    return d;
}

}  // namespace

TEST_CASE("P2-a5 renameStationOnLine: renames in the solution (with asset paths in node params), moves the disk, saves, moves the storage override, audits, reassembles; another flow using the old name keeps it") {
    RenameDiskAudit audit;
    DiskRig rig;
    HookLog log;
    Solution sol = demoSolution();
    sol.stations[1].strCalibration = QStringLiteral("工位 2.calib.json");   // 20261024 ZJH 评审 8：标定向导起的标定文件
    writeText(rig.pathOf(QStringLiteral("工位 2.calib.json")), "{}");
    QString strErr;
    REQUIRE_MESSAGE(renameStationOnLine(&sol, QStringLiteral("工位 2"), QStringLiteral(" 终检 2 "), nullptr, diskFor(rig, &log), hooksFor(&log), &strErr), strErr.toStdString());
    CHECK(strErr.isEmpty());
    CHECK(sol.station(QStringLiteral("终检 2"))->strCalibration == QStringLiteral("终检 2.calib.json"));   // 20261024 ZJH 标定路径跟着换
    CHECK(QFileInfo::exists(rig.pathOf(QStringLiteral("终检 2.calib.json"))));
    REQUIRE(sol.station(QStringLiteral("终检 2")) != nullptr);
    CHECK(sol.station(QStringLiteral("终检 2"))->flow.node(QStringLiteral("定位"))->params.value(QStringLiteral("modelFile")).toString() == QStringLiteral("assets/小件/终检 2/定位.shm"));
    CHECK(sol.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("触发"))->params.value(QStringLiteral("target")).toString() == QStringLiteral("终检 2"));
    CHECK(sol.isDirty());
    CHECK(log.nSaves == 1);
    CHECK(log.nReassemble == 1);
    CHECK(log.nAfter == 1);
    CHECK(log.lstStorage == QStringList{QStringLiteral("工位 2|终检 2|move")});   // 20261024 ZJH 别的流程没有「工位 2」：搬
    CHECK(QFileInfo::exists(rig.pathOf(QStringLiteral("assets/小件/终检 2/定位.shm"))));
    CHECK(readObj(rig.pathOf(QStringLiteral("乙.recipe.json"))).value(QStringLiteral("params")).toObject().contains(QStringLiteral("终检 2/定位")));
    CHECK(audit.count(QStringLiteral("工位改名/工位 2")) == 1);
    CHECK(audit.count(QStringLiteral("工位改名的盘上迁移/工位 2")) == 1);
    // 20261024 ZJH 别的流程也有叫「工位1」的工位：资产拷而不搬、存图覆盖留旧键
    writeText(rig.pathOf(QStringLiteral("flows/线B.flow.json")), R"({"name":"线B","stations":[{"name":"工位1"}]})");
    writeText(rig.pathOf(QStringLiteral("assets/工位1/a.shm")), "a");      // 20261024 ZJH 共享前缀：拷
    writeText(rig.pathOf(QStringLiteral("assets/小件/工位1/b.shm")), "b");   // 20261024 ZJH 本流程私有前缀：搬
    REQUIRE_MESSAGE(renameStationOnLine(&sol, QStringLiteral("工位1"), QStringLiteral("首检"), nullptr, diskFor(rig, &log), hooksFor(&log), &strErr), strErr.toStdString());
    CHECK(log.lstStorage.last() == QStringLiteral("工位1|首检|keep"));
    CHECK(QFileInfo::exists(rig.pathOf(QStringLiteral("assets/工位1/a.shm"))));
    CHECK(QFileInfo::exists(rig.pathOf(QStringLiteral("assets/首检/a.shm"))));
    CHECK_FALSE(QFileInfo::exists(rig.pathOf(QStringLiteral("assets/小件/工位1"))));
    CHECK(QFileInfo::exists(rig.pathOf(QStringLiteral("assets/小件/首检/b.shm"))));
}

// 20261111 ZJH P4（多路检测工位每台相机各自一份标定）：改名时每台相机的标定文件各自跟着搬、方案里每台相机的路径各自换成新名
TEST_CASE("P4 renameStationOnLine: every camera's calibration file follows the rename (primary and the others), the solution's per-camera paths are replaced, a hand-picked path is left alone") {
    DiskRig rig;
    HookLog log;
    Solution sol = demoSolution();
    vision::StationDef& st = sol.stations[1];   // 20261111 ZJH「工位 2」
    st.lstCameras = {QStringLiteral("CamA"), QStringLiteral("CamB"), QStringLiteral("CamC")};
    st.strCalibration = QStringLiteral("工位 2.calib.json");
    st.mapCameraCalibrations.insert(QStringLiteral("CamB"), QStringLiteral("工位 2.CamB.calib.json"));
    st.mapCameraCalibrations.insert(QStringLiteral("CamC"), QStringLiteral("手工/c.calib.json"));   // 手工指定的：不动
    writeText(rig.pathOf(QStringLiteral("工位 2.calib.json")), "{\"m\":1}");
    writeText(rig.pathOf(QStringLiteral("工位 2.CamB.calib.json")), "{\"b\":1}");
    writeText(rig.pathOf(QStringLiteral("手工/c.calib.json")), "{\"c\":1}");
    QString strErr;
    REQUIRE_MESSAGE(renameStationOnLine(&sol, QStringLiteral("工位 2"), QStringLiteral("终检 2"), nullptr, diskFor(rig, &log), hooksFor(&log), &strErr), strErr.toStdString());
    const vision::StationDef* pNew = sol.station(QStringLiteral("终检 2"));
    REQUIRE(pNew != nullptr);
    CHECK(pNew->strCalibration == QStringLiteral("终检 2.calib.json"));
    CHECK(pNew->calibrationOf(QStringLiteral("CamB")) == QStringLiteral("终检 2.CamB.calib.json"));
    CHECK(pNew->calibrationOf(QStringLiteral("CamC")) == QStringLiteral("手工/c.calib.json"));
    CHECK(QFileInfo::exists(rig.pathOf(QStringLiteral("终检 2.calib.json"))));
    CHECK(QFileInfo::exists(rig.pathOf(QStringLiteral("终检 2.CamB.calib.json"))));
    CHECK_FALSE(QFileInfo::exists(rig.pathOf(QStringLiteral("工位 2.CamB.calib.json"))));
    CHECK(QFileInfo::exists(rig.pathOf(QStringLiteral("手工/c.calib.json"))));
    // 20261111 ZJH 内容原样搬过去（不是新建空文件）
    CHECK(readBytes(rig.pathOf(QStringLiteral("终检 2.CamB.calib.json"))) == QByteArray("{\"b\":1}"));
}

TEST_CASE("P2-b2 renaming back after a copy-mode rename (undo): the copies under the new name are taken back while they still match, the old name's originals untouched; a changed copy refuses") {
    DiskRig rig;
    HookLog log;
    // 20261025 ZJH 别的流程也有「工位1」：正向改名在共享前缀下拷、旧的留着（标定文件同理）
    writeText(rig.pathOf(QStringLiteral("flows/线B.flow.json")), R"({"name":"线B","stations":[{"name":"工位1"}]})");
    writeText(rig.pathOf(QStringLiteral("assets/工位1/a.shm")), "a");
    writeText(rig.pathOf(QStringLiteral("assets/工位1/versions/a.json")),
              R"({"entry":"工位1/a","versions":[{"v":1,"files":[{"path":"assets/工位1/versions/a.v1.shm","md5":""}]}]})");
    writeText(rig.pathOf(QStringLiteral("assets/工位1/versions/a.v1.shm")), "v1");
    writeText(rig.pathOf(QStringLiteral("工位1.calib.json")), "{\"h\":1}");
    const QByteArray baManifest = readBytes(rig.pathOf(QStringLiteral("assets/工位1/versions/a.json")));
    QString strErr;
    SUBCASE("the copies match: taken back") {
        Solution sol = demoSolution();
        sol.stations[0].strCalibration = QStringLiteral("工位1.calib.json");
        REQUIRE_MESSAGE(renameStationOnLine(&sol, QStringLiteral("工位1"), QStringLiteral("首检"), nullptr, diskFor(rig, &log), hooksFor(&log), &strErr), strErr.toStdString());
        REQUIRE(QFileInfo::exists(rig.pathOf(QStringLiteral("assets/首检/a.shm"))));
        REQUIRE(QFileInfo::exists(rig.pathOf(QStringLiteral("首检.calib.json"))));
        REQUIRE(QFileInfo::exists(rig.pathOf(QStringLiteral("assets/工位1/a.shm"))));   // 20261025 ZJH 原样留着
        // 20261025 ZJH 撤销 = 改回去：目标（旧名）已在、新名下的正是当初拷来的——收回，不被「盘上已经有」拒
        REQUIRE_MESSAGE(renameStationOnLine(&sol, QStringLiteral("首检"), QStringLiteral("工位1"), nullptr, diskFor(rig, &log), hooksFor(&log), &strErr), strErr.toStdString());
        CHECK(sol.station(QStringLiteral("工位1")) != nullptr);
        CHECK(sol.station(QStringLiteral("工位1"))->strCalibration == QStringLiteral("工位1.calib.json"));
        CHECK_FALSE(QFileInfo::exists(rig.pathOf(QStringLiteral("assets/首检"))));
        CHECK_FALSE(QFileInfo::exists(rig.pathOf(QStringLiteral("首检.calib.json"))));
        CHECK(readBytes(rig.pathOf(QStringLiteral("assets/工位1/a.shm"))) == "a");
        CHECK(readBytes(rig.pathOf(QStringLiteral("assets/工位1/versions/a.json"))) == baManifest);   // 20261025 ZJH 旧名那份清单一个字节不动
        CHECK(readBytes(rig.pathOf(QStringLiteral("工位1.calib.json"))) == "{\"h\":1}");
    }
    SUBCASE("a copy changed since (a template trained under the new name): refused, nothing touched") {
        Solution sol = demoSolution();
        REQUIRE_MESSAGE(renameStationOnLine(&sol, QStringLiteral("工位1"), QStringLiteral("首检"), nullptr, diskFor(rig, &log), hooksFor(&log), &strErr), strErr.toStdString());
        writeText(rig.pathOf(QStringLiteral("assets/首检/新训练.shm")), "new");
        CHECK_FALSE(renameStationOnLine(&sol, QStringLiteral("首检"), QStringLiteral("工位1"), nullptr, diskFor(rig, &log), hooksFor(&log), &strErr));
        CHECK(strErr.contains(QStringLiteral("工位1")));
        CHECK(QFileInfo::exists(rig.pathOf(QStringLiteral("assets/首检/新训练.shm"))));
        CHECK(sol.station(QStringLiteral("首检")) != nullptr);
    }
    SUBCASE("the calibration copy changed since (calibrated again under the new name): refused") {
        Solution sol = demoSolution();
        sol.stations[0].strCalibration = QStringLiteral("工位1.calib.json");
        REQUIRE_MESSAGE(renameStationOnLine(&sol, QStringLiteral("工位1"), QStringLiteral("首检"), nullptr, diskFor(rig, &log), hooksFor(&log), &strErr), strErr.toStdString());
        writeText(rig.pathOf(QStringLiteral("首检.calib.json")), "{\"h\":2}");
        CHECK_FALSE(renameStationOnLine(&sol, QStringLiteral("首检"), QStringLiteral("工位1"), nullptr, diskFor(rig, &log), hooksFor(&log), &strErr));
        CHECK(strErr.contains(QStringLiteral("工位1.calib.json")));
        CHECK(readBytes(rig.pathOf(QStringLiteral("首检.calib.json"))) == "{\"h\":2}");
    }
}

TEST_CASE("P2-b2 applyStationRenamePlan: a take-back step deletes the source, and a later failure in the same plan copies it back from the target") {
    DiskRig rig;
    QString strErr;
    writeText(rig.pathOf(QStringLiteral("assets/首检/a.shm")), "a");    // 20261025 ZJH 源（拷来的那份）
    writeText(rig.pathOf(QStringLiteral("assets/工位1/a.shm")), "a");   // 20261025 ZJH 目标（原样）
    RenameDiskPlan plan;
    RenameDiskPlan::DirStep d;
    d.strFrom = rig.pathOf(QStringLiteral("assets/首检"));
    d.strTo = rig.pathOf(QStringLiteral("assets/工位1"));
    d.bDrop = true;
    plan.vecDirs.push_back(d);
    QDir().mkpath(rig.pathOf(QStringLiteral("是个目录.json")));   // 20261025 ZJH 往目录上写：必失败
    plan.vecFiles.push_back({rig.pathOf(QStringLiteral("是个目录.json")), QByteArray("{}")});
    CHECK_FALSE(applyStationRenamePlan(plan, &strErr, nullptr));
    CHECK(readBytes(rig.pathOf(QStringLiteral("assets/首检/a.shm"))) == "a");   // 20261025 ZJH 退回：从目标拷回来
    CHECK(readBytes(rig.pathOf(QStringLiteral("assets/工位1/a.shm"))) == "a");
    plan.vecFiles.clear();
    std::function<void()> fnUndo;
    REQUIRE_MESSAGE(applyStationRenamePlan(plan, &strErr, &fnUndo), strErr.toStdString());
    CHECK_FALSE(QFileInfo::exists(rig.pathOf(QStringLiteral("assets/首检"))));
    fnUndo();
    CHECK(readBytes(rig.pathOf(QStringLiteral("assets/首检/a.shm"))) == "a");
}

namespace {
// 20261029 ZJH 审核 A6-2：建一个目录联接点 strLink → strTarget（mklink /J，同 TestBvConfigImporter / TestDiskJanitor 的建法）；建不出来交回假
bool makeJunction(const QString& strLink, const QString& strTarget) {
    const int nMk = QProcess::execute(QStringLiteral("cmd"), {QStringLiteral("/c"), QStringLiteral("mklink"), QStringLiteral("/J"),
                                                              QDir::toNativeSeparators(strLink), QDir::toNativeSeparators(strTarget)});   // 20261029 ZJH 建
    return nMk == 0 && QFileInfo(strLink).isJunction();   // 20261029 ZJH 真建出来了才算
}
}  // namespace

// 20261029 ZJH 审核 A6-2：收回源那一步原来用 QDir::removeRecursively——Windows 上它钻进联接点，把链接指向的地方（现场挪到别的盘上的模板图、金样）删掉。
// 20261029 ZJH 现在只删链接本身，链接指向的文件一个不动
TEST_CASE("Audit A6-2 applyStationRenamePlan: a take-back step whose source holds a junction deletes the link only, never the files it points at") {
    QTemporaryDir outside;          // 20261029 ZJH 链接指向的地方（模拟别的盘）；先于场景建、后于场景拆
    REQUIRE(outside.isValid());
    DiskRig rig;                    // 20261029 ZJH 盘上现场
    QString strErr;                 // 20261029 ZJH 失败原因
    writeText(outside.path() + QStringLiteral("/big/金样.bmp"), "golden");   // 20261029 ZJH 别的盘上的真文件
    writeText(rig.pathOf(QStringLiteral("assets/首检/a.shm")), "a");          // 20261029 ZJH 源（拷来的那份）
    writeText(rig.pathOf(QStringLiteral("assets/工位1/a.shm")), "a");         // 20261029 ZJH 目标（原样）
    const QString strLink = rig.pathOf(QStringLiteral("assets/首检/big"));    // 20261029 ZJH 源里的联接点
    if (!makeJunction(strLink, outside.path() + QStringLiteral("/big"))) {   // 20261029 ZJH 本机建不出联接点：这一条跳过
        MESSAGE("本机建不出联接点（mklink /J 失败），跳过");   // i18n: skip
        return;
    }
    RenameDiskPlan plan;            // 20261029 ZJH 只有一步：收回源
    RenameDiskPlan::DirStep d;
    d.strFrom = rig.pathOf(QStringLiteral("assets/首检"));
    d.strTo = rig.pathOf(QStringLiteral("assets/工位1"));
    d.bDrop = true;
    plan.vecDirs.push_back(d);
    // 20261029 ZJH 这段测：收回成了、源没了，联接点指向的那份文件还在（原来被一起删了）
    REQUIRE_MESSAGE(applyStationRenamePlan(plan, &strErr, nullptr), strErr.toStdString());
    CHECK_FALSE(QFileInfo::exists(rig.pathOf(QStringLiteral("assets/首检"))));   // 20261029 ZJH 源收回了
    CHECK(readBytes(outside.path() + QStringLiteral("/big/金样.bmp")) == "golden");   // 20261029 ZJH 链接指向的文件没被删
    CHECK(readBytes(rig.pathOf(QStringLiteral("assets/工位1/a.shm"))) == "a");        // 20261029 ZJH 目标原样
    if (QFileInfo(strLink).isJunction()) QDir().rmdir(strLink);   // 20261029 ZJH 收尾：链接还在就先删链接，免得 QTemporaryDir 析构钻进去
}

// 20261029 ZJH 审核 A6-2：拷目录、比对目录原来用 QDirIterator(Subdirectories) 递归，同样钻进联接点——撤销「拷出去的改名」时按链接里的内容比对得上，
// 20261029 ZJH 随后就去删；拷出去的改名则把链接里的内容拷成一份普通目录。现在两处遇到链接 / 联接点都整步拒绝并说明，链接与它指向的文件都不动
TEST_CASE("Audit A6-2 renameStationOnLine: a copy-mode rename whose source holds a junction, and the take-back of a copy that holds one, are refused naming the link; nothing it points at is touched") {
    QTemporaryDir outside;          // 20261029 ZJH 链接指向的地方（模拟别的盘）；先于场景建、后于场景拆
    REQUIRE(outside.isValid());
    DiskRig rig;                    // 20261029 ZJH 盘上现场
    HookLog log;                    // 20261029 ZJH 组合根钩子记录
    QString strErr;                 // 20261029 ZJH 失败原因
    // 20261029 ZJH 别的流程也有「工位1」：改名在共享前缀 assets 下拷、旧的留着
    writeText(rig.pathOf(QStringLiteral("flows/线B.flow.json")), R"({"name":"线B","stations":[{"name":"工位1"}]})");
    writeText(rig.pathOf(QStringLiteral("assets/工位1/a.shm")), "a");
    writeText(outside.path() + QStringLiteral("/big/金样.bmp"), "golden");   // 20261029 ZJH 别的盘上的真文件
    SUBCASE("take-back of a copy holding a junction: refused") {
        writeText(rig.pathOf(QStringLiteral("assets/工位1/big/金样.bmp")), "golden");   // 20261029 ZJH 原名下的大子目录（改名时拷一份到新名下）
        Solution sol = demoSolution();
        REQUIRE_MESSAGE(renameStationOnLine(&sol, QStringLiteral("工位1"), QStringLiteral("首检"), nullptr, diskFor(rig, &log), hooksFor(&log), &strErr), strErr.toStdString());
        REQUIRE(readBytes(rig.pathOf(QStringLiteral("assets/首检/big/金样.bmp"))) == "golden");   // 20261029 ZJH 拷出去了
        // 20261029 ZJH 现场把新名下的大子目录挪到别的盘、再用联接点链回来
        REQUIRE(QDir(rig.pathOf(QStringLiteral("assets/首检/big"))).removeRecursively());   // 20261029 ZJH 普通目录（此刻还不是联接点）
        const QString strLink = rig.pathOf(QStringLiteral("assets/首检/big"));            // 20261029 ZJH 联接点
        if (!makeJunction(strLink, outside.path() + QStringLiteral("/big"))) {             // 20261029 ZJH 本机建不出联接点：这一条跳过
            MESSAGE("本机建不出联接点（mklink /J 失败），跳过");   // i18n: skip
            return;
        }
        // 20261029 ZJH 这段测：撤销（改回旧名）被拒、点名链接；链接与它指向的文件都在，方案里还叫新名
        CHECK_FALSE(renameStationOnLine(&sol, QStringLiteral("首检"), QStringLiteral("工位1"), nullptr, diskFor(rig, &log), hooksFor(&log), &strErr));
        INFO("refusal: " << strErr.toStdString());
        CHECK(strErr.contains(QStringLiteral("联接点")));   // 20261029 ZJH 说清是链接的事
        CHECK(QFileInfo(strLink).isJunction());              // 20261029 ZJH 链接还在
        CHECK(readBytes(outside.path() + QStringLiteral("/big/金样.bmp")) == "golden");   // 20261029 ZJH 链接指向的文件没被删
        CHECK(sol.station(QStringLiteral("首检")) != nullptr);   // 20261029 ZJH 方案没动
        if (QFileInfo(strLink).isJunction()) QDir().rmdir(strLink);   // 20261029 ZJH 收尾：先删链接
    }
    SUBCASE("copy-mode rename of a source holding a junction: refused") {
        const QString strLink = rig.pathOf(QStringLiteral("assets/工位1/big"));   // 20261029 ZJH 原名下的联接点
        if (!makeJunction(strLink, outside.path() + QStringLiteral("/big"))) {    // 20261029 ZJH 本机建不出联接点：这一条跳过
            MESSAGE("本机建不出联接点（mklink /J 失败），跳过");   // i18n: skip
            return;
        }
        Solution sol = demoSolution();
        // 20261029 ZJH 这段测：拷出去的改名被拒、点名链接；新名下什么都没留，方案里还叫旧名，链接指向的文件原样
        CHECK_FALSE(renameStationOnLine(&sol, QStringLiteral("工位1"), QStringLiteral("首检"), nullptr, diskFor(rig, &log), hooksFor(&log), &strErr));
        INFO("refusal: " << strErr.toStdString());
        CHECK(strErr.contains(QStringLiteral("联接点")));                         // 20261029 ZJH 说清是链接的事
        CHECK_FALSE(QFileInfo::exists(rig.pathOf(QStringLiteral("assets/首检"))));   // 20261029 ZJH 没拷出一份
        CHECK(sol.station(QStringLiteral("工位1")) != nullptr);                    // 20261029 ZJH 方案没动
        CHECK(QFileInfo(strLink).isJunction());                                    // 20261029 ZJH 链接还在
        CHECK(readBytes(outside.path() + QStringLiteral("/big/金样.bmp")) == "golden");   // 20261029 ZJH 链接指向的文件原样
        if (QFileInfo(strLink).isJunction()) QDir().rmdir(strLink);   // 20261029 ZJH 收尾：先删链接
    }
}

TEST_CASE("P2-a5 asset and version dirs by role: the four combinations of old / new names with and without file-name characters land where the version store looks") {
    // 20261024 ZJH 每种组合：(原名, 新名)
    const QVector<QPair<QString, QString>> vecCombos = {
        {QStringLiteral("工位1"), QStringLiteral("首检")},      // 20261024 ZJH 两头都干净：一个目录
        {QStringLiteral("工位1"), QStringLiteral("终检 2")},    // 20261024 ZJH 原名干净、新名带空格：版本库要拆到 终检_2
        {QStringLiteral("工位 2"), QStringLiteral("终检")},     // 20261024 ZJH 原名带空格、新名干净：两处并到 终检
        {QStringLiteral("工位 2"), QStringLiteral("终检 2")},   // 20261024 ZJH 两头都带空格：两处各搬各的
    };
    for (const auto& [strOld, strNew] : vecCombos) {
        CAPTURE(strOld.toStdString());
        CAPTURE(strNew.toStdString());
        QTemporaryDir tmp;
        REQUIRE(tmp.isValid());
        const QString strRoot = tmp.path();
        const QString strOldSafe = vision::versionStoreSegment(strOld);
        const QString strNewSafe = vision::versionStoreSegment(strNew);
        writeText(strRoot + QStringLiteral("/assets/小件/") + strOld + QStringLiteral("/定位.shm"), "model");
        writeText(strRoot + QStringLiteral("/assets/小件/") + strOldSafe + QStringLiteral("/versions/定位.json"),
                  QStringLiteral(R"({"entry":"%1/定位","versions":[{"v":1,"files":[{"path":"assets/小件/%2/versions/定位.v1.shm"}]}]})").arg(strOld, strOldSafe).toUtf8());
        writeText(strRoot + QStringLiteral("/assets/小件/") + strOldSafe + QStringLiteral("/versions/定位.v1.shm"), "v1");
        RenamePlanInput in;
        in.strFlow = QStringLiteral("线A");
        in.strRecipeDir = strRoot;
        in.lstPrefixes = {QStringLiteral("assets/小件")};
        RenameDiskPlan plan;
        QString strErr;
        REQUIRE_MESSAGE(planStationRename(in, Solution(), strOld, strNew, &plan, nullptr, &strErr), strErr.toStdString());
        std::function<void()> fnUndo;
        REQUIRE_MESSAGE(applyStationRenamePlan(plan, &strErr, &fnUndo), strErr.toStdString());
        CHECK(readBytes(strRoot + QStringLiteral("/assets/小件/") + strNew + QStringLiteral("/定位.shm")) == "model");   // 20261024 ZJH 资产在新原名下
        const QString strMan = strRoot + QStringLiteral("/assets/小件/") + strNewSafe + QStringLiteral("/versions/定位.json");   // 20261024 ZJH 版本库在新净化名下（TemplateVersionStore 找的地方）
        CHECK(readObj(strMan).value(QStringLiteral("entry")).toString() == strNew + QStringLiteral("/定位"));
        CHECK(QString::fromUtf8(readBytes(strMan)).contains(QStringLiteral("assets/小件/") + strNewSafe + QStringLiteral("/versions/定位.v1.shm")));
        CHECK(readBytes(strRoot + QStringLiteral("/assets/小件/") + strNewSafe + QStringLiteral("/versions/定位.v1.shm")) == "v1");
        if (strNew != strNewSafe) CHECK_FALSE(QFileInfo::exists(strRoot + QStringLiteral("/assets/小件/") + strNew + QStringLiteral("/versions")));   // 20261024 ZJH 没留在原名目录里
        fnUndo();   // 20261024 ZJH 退回：回到原样
        CHECK(readBytes(strRoot + QStringLiteral("/assets/小件/") + strOld + QStringLiteral("/定位.shm")) == "model");
        CHECK(readObj(strRoot + QStringLiteral("/assets/小件/") + strOldSafe + QStringLiteral("/versions/定位.json")).value(QStringLiteral("entry")).toString() == strOld + QStringLiteral("/定位"));
        CHECK_FALSE(QFileInfo::exists(strRoot + QStringLiteral("/assets/小件/") + strNew));
    }
    // 20261024 ZJH 原名带空格、两处（原名目录、净化名目录）各有一份版本库，新名干净时合不到一起：拒、盘上不动
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    writeText(tmp.path() + QStringLiteral("/assets/工位 2/versions/a.json"), R"({"entry":"工位 2/a"})");
    writeText(tmp.path() + QStringLiteral("/assets/工位_2/versions/b.json"), R"({"entry":"工位 2/b"})");
    RenamePlanInput in;
    in.strRecipeDir = tmp.path();
    QString strErr;
    CHECK_FALSE(planStationRename(in, Solution(), QStringLiteral("工位 2"), QStringLiteral("终检"), nullptr, nullptr, &strErr));
    CHECK(strErr.contains(QStringLiteral("合不到一起")));
    // 20261024 ZJH 新净化名目录已经被别人占着（不是这次搬出来的）：拒
    QTemporaryDir tmp2;
    REQUIRE(tmp2.isValid());
    writeText(tmp2.path() + QStringLiteral("/assets/工位1/versions/a.json"), R"({"entry":"工位1/a"})");
    writeText(tmp2.path() + QStringLiteral("/assets/终检_2/别人的.txt"), "x");
    in.strRecipeDir = tmp2.path();
    CHECK_FALSE(planStationRename(in, Solution(), QStringLiteral("工位1"), QStringLiteral("终检 2"), nullptr, nullptr, &strErr));
    CHECK(strErr.contains(QStringLiteral("终检_2")));
}

TEST_CASE("P2-a5 protected asset roots: a station named like a recipe's private asset dir does not move or rewrite that recipe's whole tree") {
    DiskRig rig;
    RecipeDoc d;   // 20261024 ZJH 同一流程的配方「甲甲」，资产目录 assets/工位 2（正好与工位同名）
    d.strName = QStringLiteral("甲甲");
    d.strFlow = QStringLiteral("线A");
    d.strAssetDir = QStringLiteral("assets/工位 2");
    abi::ParamSet ps;
    ps.set(QStringLiteral("modelFile"), QStringLiteral("assets/工位 2/工位1/定位.shm"));   // 20261024 ZJH 它里面别的工位的路径
    d.mapParams.insert(QStringLiteral("工位1/定位"), ps);
    QString strErr;
    REQUIRE(d.save(rig.pathOf(QStringLiteral("甲甲.recipe.json")), &strErr));
    RenamePlanInput in = rig.input();
    in.lstRecipePaths << rig.pathOf(QStringLiteral("甲甲.recipe.json"));
    RenameDiskPlan plan;
    StationRenameNames names;
    REQUIRE_MESSAGE(planStationRename(in, renamedDemo(), QStringLiteral("工位 2"), QStringLiteral("终检 2"), &plan, &names, &strErr), strErr.toStdString());
    CHECK(isProtectedAssetDir(QStringLiteral("assets/工位 2"), names));
    for (const RenameDiskPlan::DirStep& s : plan.vecDirs) CHECK_FALSE(s.strFrom == rig.pathOf(QStringLiteral("assets/工位 2")));   // 20261024 ZJH 那棵树不搬
    CHECK(renamedAssetPath(QStringLiteral("assets/工位 2/工位1/定位.shm"), names) == QStringLiteral("assets/工位 2/工位1/定位.shm"));
    CHECK(renamedAssetPath(QStringLiteral("assets/工位 2/工位 2/定位.shm"), names) == QStringLiteral("assets/工位 2/终检 2/定位.shm"));   // 20261024 ZJH 它下面这个工位的目录照常换
    // 20261024 ZJH 别的流程的配方「乙乙」的资产目录也叫 assets/工位 2：它不是本流程的前缀，按「assets 下的工位目录」看会被当成这个工位的——受保护，不搬、不改
    DiskRig rig2;
    RecipeDoc d2;
    d2.strName = QStringLiteral("乙乙");
    d2.strFlow = QStringLiteral("线B");
    d2.strAssetDir = QStringLiteral("assets/工位 2");
    REQUIRE(d2.save(rig2.pathOf(QStringLiteral("乙乙.recipe.json")), &strErr));
    RenamePlanInput in2 = rig2.input();
    in2.lstRecipePaths << rig2.pathOf(QStringLiteral("乙乙.recipe.json"));
    StationRenameNames names2;
    REQUIRE_MESSAGE(planStationRename(in2, renamedDemo(), QStringLiteral("工位 2"), QStringLiteral("终检 2"), &plan, &names2, &strErr), strErr.toStdString());
    CHECK(renamedAssetPath(QStringLiteral("assets/工位 2/老.shm"), names2) == QStringLiteral("assets/工位 2/老.shm"));
    for (const RenameDiskPlan::DirStep& s : plan.vecDirs) CHECK_FALSE(s.strFrom == rig2.pathOf(QStringLiteral("assets/工位 2")));
    // 20261024 ZJH 版本库目录（净化名）下 versions 以外的东西不搬，路径也不改
    CHECK(renamedAssetPath(QStringLiteral("assets/小件/工位_2/别的.txt"), names2) == QStringLiteral("assets/小件/工位_2/别的.txt"));
}

TEST_CASE("P2-a5 calibration file follows the rename when it is the wizard's <name>.calib.json; a hand-picked path is left alone; case-only renames plan fine; otherFlowsHaveStation ignores case") {
    DiskRig rig;
    writeText(rig.pathOf(QStringLiteral("工位 2.calib.json")), "{}");
    RenamePlanInput in = rig.input();
    in.strCalibration = QStringLiteral("工位 2.calib.json");
    RenameDiskPlan plan;
    QString strErr;
    REQUIRE_MESSAGE(planStationRename(in, renamedDemo(), QStringLiteral("工位 2"), QStringLiteral("终检 2"), &plan, nullptr, &strErr), strErr.toStdString());
    CHECK(plan.strNewCalibration == QStringLiteral("终检 2.calib.json"));
    std::function<void()> fnUndo;
    REQUIRE_MESSAGE(applyStationRenamePlan(plan, &strErr, &fnUndo), strErr.toStdString());
    CHECK(QFileInfo::exists(rig.pathOf(QStringLiteral("终检 2.calib.json"))));
    CHECK_FALSE(QFileInfo::exists(rig.pathOf(QStringLiteral("工位 2.calib.json"))));
    fnUndo();
    CHECK(QFileInfo::exists(rig.pathOf(QStringLiteral("工位 2.calib.json"))));
    in.strCalibration = QStringLiteral("标定/手工.calib.json");   // 20261024 ZJH 手工指定的：不动
    REQUIRE(planStationRename(in, renamedDemo(), QStringLiteral("工位 2"), QStringLiteral("终检 2"), &plan, nullptr, &strErr));
    CHECK(plan.strNewCalibration.isEmpty());
    // 20261024 ZJH 只改大小写：经计划也过（不当成「盘上已经有」）
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    writeText(tmp.path() + QStringLiteral("/assets/Line1/a.shm"), "a");
    RenamePlanInput inCase;
    inCase.strRecipeDir = tmp.path();
    REQUIRE_MESSAGE(planStationRename(inCase, Solution(), QStringLiteral("Line1"), QStringLiteral("LINE1"), &plan, nullptr, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(applyStationRenamePlan(plan, &strErr, nullptr), strErr.toStdString());
    CHECK(QDir(tmp.path() + QStringLiteral("/assets")).entryList(QDir::Dirs | QDir::NoDotAndDotDot).contains(QStringLiteral("LINE1")));
    // 20261024 ZJH 别的流程的「line1」与本流程的「Line1」在 Windows 上落同一个目录：算有
    writeText(rig.pathOf(QStringLiteral("flows/线B.flow.json")), R"({"name":"线B","stations":[{"name":"line1"}]})");
    CHECK(otherFlowsHaveStation(rig.pathOf(QStringLiteral("flows")), QStringLiteral("线A"), QStringLiteral("Line1")));
}

TEST_CASE("P2-a5 recipe key clash: a stale new-name key loses to the renamed one whatever the hash order") {
    const StationRenameNames n = makeRenameNames(QStringLiteral("工位 2"), QStringLiteral("终检 2"), {QStringLiteral("assets")});
    // 20261024 ZJH 参数表是 QHash（遍历序随散列走）：一份里放 24 对撞名的键，按遍历序定赢家时全对的机会只有 2^-24
    RecipeDoc doc;
    doc.strFlow = QStringLiteral("线A");
    abi::ParamSet psStale;
    psStale.set(QStringLiteral("minScore"), 0.1);   // 20261024 ZJH 删工位时没清干净的旧键
    abi::ParamSet psLive;
    psLive.set(QStringLiteral("minScore"), 0.9);
    for (int i = 0; i < 24; ++i) {
        doc.mapParams.insert(QStringLiteral("终检 2/定位%1").arg(i), psStale);
        doc.mapParams.insert(QStringLiteral("工位 2/定位%1").arg(i), psLive);
    }
    REQUIRE(renameStationInRecipe(doc, Solution(), n));
    CHECK(doc.mapParams.size() == 24);
    int nLive = 0;   // 20261024 ZJH 改名那份胜出的个数
    for (int i = 0; i < 24; ++i) nLive += doc.mapParams.value(QStringLiteral("终检 2/定位%1").arg(i)).value(QStringLiteral("minScore")).toDouble() > 0.5 ? 1 : 0;
    CHECK(nLive == 24);
}

TEST_CASE("P2-a5 renameStationOnLine: a save that wrote the flow file and then failed has the flow file and the current recipe written back") {
    DiskRig rig;
    HookLog log;
    Solution sol = demoSolution();
    const QString strFlow = rig.pathOf(QStringLiteral("flows/线A.flow.json"));
    const QByteArray baFlow = readBytes(strFlow);
    const QByteArray baCurrent = readBytes(rig.pathOf(QStringLiteral("甲.recipe.json")));
    StationRenameDisk disk = diskFor(rig, &log);
    disk.fnSaveCurrent = [strFlow, &rig](QString* pErr) {   // 20261024 ZJH 同 saveSolutionFile：先写流程，再写配方时失败
        writeText(strFlow, R"({"name":"线A","stations":[{"name":"终检 2"}]})");
        writeText(rig.pathOf(QStringLiteral("甲.recipe.json")), "half");
        if (pErr) *pErr = QStringLiteral("配方写不进去");
        return false;
    };
    QString strErr;
    CHECK_FALSE(renameStationOnLine(&sol, QStringLiteral("工位 2"), QStringLiteral("终检 2"), nullptr, disk, hooksFor(&log), &strErr));
    CHECK(readBytes(strFlow) == baFlow);
    CHECK(readBytes(rig.pathOf(QStringLiteral("甲.recipe.json"))) == baCurrent);
    CHECK(sol.station(QStringLiteral("工位 2")) != nullptr);
}

TEST_CASE("P2-a5 renameStationOnLine refusals and rollback: line gate, the solution's own rules (nothing touched); a failed save puts the disk and the solution back") {
    QString strErr;
    SUBCASE("line gate") {
        DiskRig rig;
        HookLog log;
        Solution sol = demoSolution();
        StationEditHooks h = hooksFor(&log);
        h.fnLineGate = [](QString* pWhy) { *pWhy = QStringLiteral("受 PLC 控制"); return false; };
        CHECK_FALSE(renameStationOnLine(&sol, QStringLiteral("工位 2"), QStringLiteral("终检 2"), nullptr, diskFor(rig, &log), h, &strErr));
        CHECK(strErr.contains(QStringLiteral("改工位名")));
        CHECK(sol.station(QStringLiteral("工位 2")) != nullptr);
        CHECK(log.nSaves == 0);
    }
    SUBCASE("the solution refuses (a slave station): disk untouched") {
        DiskRig rig;
        HookLog log;
        Solution sol = demoSolution();
        sol.stations[1].strExecutor = QStringLiteral("从机A");
        CHECK_FALSE(renameStationOnLine(&sol, QStringLiteral("工位 2"), QStringLiteral("终检 2"), nullptr, diskFor(rig, &log), hooksFor(&log), &strErr));
        CHECK(strErr.contains(QStringLiteral("从机")));
        CHECK(QFileInfo::exists(rig.pathOf(QStringLiteral("assets/小件/工位 2/定位.shm"))));
        CHECK(log.nSaves == 0);
        CHECK(log.nReassemble == 0);
    }
    SUBCASE("a failed save rolls everything back") {
        RenameDiskAudit audit;
        DiskRig rig;
        HookLog log;
        log.bSaveOk = false;
        Solution sol = demoSolution();
        const QByteArray baSolution = QJsonDocument(sol.toJson()).toJson();
        const QByteArray baB = readBytes(rig.pathOf(QStringLiteral("乙.recipe.json")));
        CHECK_FALSE(renameStationOnLine(&sol, QStringLiteral("工位 2"), QStringLiteral("终检 2"), nullptr, diskFor(rig, &log), hooksFor(&log), &strErr));
        CHECK(strErr.contains(QStringLiteral("磁盘满")));
        CHECK(QJsonDocument(sol.toJson()).toJson() == baSolution);
        CHECK(readBytes(rig.pathOf(QStringLiteral("乙.recipe.json"))) == baB);
        CHECK(QFileInfo::exists(rig.pathOf(QStringLiteral("assets/小件/工位 2/定位.shm"))));
        CHECK_FALSE(QFileInfo::exists(rig.pathOf(QStringLiteral("assets/小件/终检 2"))));
        CHECK(log.lstStorage.isEmpty());   // 20261024 ZJH 没存成：存图覆盖不动
        CHECK(log.nReassemble == 0);
        CHECK(audit.count(QStringLiteral("工位改名/")) == 0);
    }
    SUBCASE("same name: nothing happens") {
        DiskRig rig;
        HookLog log;
        Solution sol = demoSolution();
        REQUIRE(renameStationOnLine(&sol, QStringLiteral("工位 2"), QStringLiteral("工位 2"), nullptr, diskFor(rig, &log), hooksFor(&log), &strErr));
        CHECK(log.nSaves == 0);
        CHECK(log.nReassemble == 0);
        CHECK_FALSE(sol.isDirty());
    }
}

// 20261111 ZJH P4 评审 T8：从其它相机复制标定——宿主记一条审计（谁的标定复制给了谁），只记一条
TEST_CASE("P4 评审 T8: 复制标定记审计——类别「标定/从其它相机复制」、对象「工位 / 目标相机」、内容「复制自 来源相机」，各一条") {
    RenameDiskAudit audit;
    quartz::app::recordCalibCopyAudit(QStringLiteral("检测1"), QStringLiteral("cam2"), QStringLiteral("cam1"));
    CHECK(audit.count(QStringLiteral("标定/从其它相机复制")) == 1);
    CHECK(audit.count(QStringLiteral("检测1 / cam2")) == 1);
    CHECK(audit.count(QStringLiteral("复制自 cam1")) == 1);
}
