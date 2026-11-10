// 20261024 ZJH P2-a3 调机态左栏增删工位的组合根那一跳（设计 docs/superpowers/specs/2026-10-23-quartz-p2a-from-zero-design.md §1 a3、§2 P2a-4）。
//
// 为什么非测不可：
//   · 受 PLC 控制且没接管时改工位表 = 方案与运行对不上（重装被产线运行时记成欠装）——要在改方案之前拦、方案一个字节不动；
//   · 加了 / 删了要整份重装、重铺，重装没成要说（工位照样在 / 不在方案里）；
//   · 删工位时同一流程的其它配方文件里这个工位的参数键要清——同名再建时旧键会被新工位的同名节点（「图像源」）捡回去，换到那份配方新工位突然变成读文件。
#include <doctest/doctest.h>
#include "AsmCreate.h"       // assembly::defaultAssemblyDef
#include "Audit.h"
#include "Logger.h"          // 审计收进内存
#include "NewSolution.h"     // NewStationRow：加工位那一行（20261107 ZJH S1 对位方式 + Mark 数）
#include "RecipeDoc.h"       // RecipeDoc：配方文件
#include "Station.h"         // isAssemblyStation / assemblyOwnerOf
#include "StationEdit.h"     // 被测
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QTemporaryDir>
#include <QUuid>

#include <memory>

using namespace quartz;
using namespace quartz::vision;

namespace {

// 20261024 ZJH 审计收进内存（同 TestAsmCreate 的做法）
struct EditAuditCapture {
    struct MemorySink : foundation::ILogSink {
        void write(const foundation::LogEntry&, const QString& strLine) override { QMutexLocker l(&mutex); lstLines.append(strLine); }
        QStringList snapshot() const { QMutexLocker l(&mutex); return lstLines; }
        mutable QMutex mutex;
        QStringList lstLines;
    };
    EditAuditCapture() : strDir(QDir::tempPath() + QStringLiteral("/quartz_stedit_log_") + QUuid::createUuid().toString(QUuid::WithoutBraces)) {
        QDir().mkpath(strDir);
        foundation::Logger::instance().resetForTests();
        pMem = std::make_shared<MemorySink>();
        foundation::Logger::instance().addSink(pMem);
        foundation::LoggerConfig c;
        c.strDir = strDir;
        REQUIRE(foundation::Logger::instance().start(c));
    }
    ~EditAuditCapture() {
        foundation::Logger::instance().resetForTests();
        QDir(strDir).removeRecursively();
    }
    int count(const QString& strKey) {
        REQUIRE(foundation::Logger::instance().flush());
        int n = 0;
        for (const QString& s : pMem->snapshot()) {
            if (s.contains(QStringLiteral("audit")) && s.contains(strKey)) ++n;
        }
        return n;
    }
    QString strDir;
    std::shared_ptr<MemorySink> pMem;
};

// 20261024 ZJH 两个检测工位 S1（C1）、S2（C2）的方案，流程名「线A」
Solution twoStations() {
    Solution sol = Solution::makeEmpty(QStringLiteral("线A"));
    sol.cameras.insert(QStringLiteral("C1"), QJsonObject{{QStringLiteral("brand"), QStringLiteral("Sim")}});
    sol.cameras.insert(QStringLiteral("C2"), QJsonObject{{QStringLiteral("brand"), QStringLiteral("Sim")}});
    sol.cameras.insert(QStringLiteral("C3"), QJsonObject{{QStringLiteral("brand"), QStringLiteral("Sim")}});
    REQUIRE(sol.addStation(Solution::makeInspectionStation(QStringLiteral("S1"), {QStringLiteral("C1")}), -1, nullptr));
    REQUIRE(sol.addStation(Solution::makeInspectionStation(QStringLiteral("S2"), {QStringLiteral("C2")}), -1, nullptr));
    sol.clearDirty();
    return sol;
}

// 20261024 ZJH 钩子的调用记录
struct HookLog {
    int nGate = 0;            // 产线闸问了几次
    int nReassemble = 0;      // 重装了几次
    int nAfter = 0;           // 收尾了几次
    bool bGateOk = true;      // 产线闸放不放行
    bool bReassembleOk = true;   // 重装成不成
};

app::StationEditHooks hooksOf(const std::shared_ptr<HookLog>& pLog) {
    app::StationEditHooks h;
    h.fnLineGate = [pLog](QString* pWhy) {
        ++pLog->nGate;
        if (!pLog->bGateOk && pWhy) *pWhy = QStringLiteral("产线由 PLC 控制");
        return pLog->bGateOk;
    };
    h.fnReassemble = [pLog](QString* pErr) {
        ++pLog->nReassemble;
        if (!pLog->bReassembleOk && pErr) *pErr = QStringLiteral("相机开不了");
        return pLog->bReassembleOk;
    };
    h.fnAfter = [pLog] { ++pLog->nAfter; };
    return h;
}

// 20261024 ZJH 写一份配方文件：流程 strFlow、这些键（参数随便一个值）
void writeRecipe(const QString& strPath, const QString& strFlow, const QStringList& lstKeys) {
    QJsonObject oParams;   // 20261024 ZJH 参数段
    for (const QString& strKey : lstKeys) oParams.insert(strKey, QJsonObject{{QStringLiteral("x"), 1}});
    const QJsonObject o{{QStringLiteral("version"), 1}, {QStringLiteral("name"), QFileInfo(strPath).completeBaseName()},
                        {QStringLiteral("flow"), strFlow}, {QStringLiteral("params"), oParams}};
    QFile f(strPath);
    REQUIRE(f.open(QIODevice::WriteOnly));
    f.write(QJsonDocument(o).toJson());
}

// 20261024 ZJH 读回配方文件参数段的键
QStringList keysOf(const QString& strPath) {
    QFile f(strPath);
    if (!f.open(QIODevice::ReadOnly)) return {QStringLiteral("<unreadable>")};
    return QJsonDocument::fromJson(f.readAll()).object().value(QStringLiteral("params")).toObject().keys();
}

}   // namespace

TEST_CASE("P2-a3 add inspection station: the line gate refuses before anything changes; otherwise added, reassembled once, redrawn") {
    Solution sol = twoStations();
    const QByteArray baBefore = QJsonDocument(sol.toJson()).toJson();   // 20261024 ZJH 改前逐字节
    auto pLog = std::make_shared<HookLog>();
    QString strErr;
    pLog->bGateOk = false;   // 20261024 ZJH 受 PLC 控制、没接管
    CHECK_FALSE(app::addInspectionStation(&sol, Solution::makeInspectionStation(QStringLiteral("S3"), {QStringLiteral("C3")}), nullptr, hooksOf(pLog), &strErr));
    CHECK(strErr.contains(QStringLiteral("PLC")));
    CHECK(QJsonDocument(sol.toJson()).toJson() == baBefore);   // 20261024 ZJH 方案一个字节不动
    CHECK(pLog->nReassemble == 0);
    CHECK(pLog->nAfter == 0);
    pLog->bGateOk = true;
    REQUIRE_MESSAGE(app::addInspectionStation(&sol, Solution::makeInspectionStation(QStringLiteral("S3"), {QStringLiteral("C3")}), nullptr, hooksOf(pLog), &strErr), strErr.toStdString());
    CHECK(strErr.isEmpty());   // 20261024 ZJH 没有告警
    CHECK(sol.station(QStringLiteral("S3")) != nullptr);
    CHECK(sol.isDirty());
    CHECK(pLog->nReassemble == 1);
    CHECK(pLog->nAfter == 1);
}

// 20261104 ZJH P5-5（用户 11-04「创建对位工位只能选你写死的文件，没办法像检测一样选自己的文件」）：加工位框这一行的图像来源——
// 对位行：建好之后、重装之前名下每个位置工位都读它（重装那一刻看得到）；检测行：写进它的图像源；相机：什么都不写
TEST_CASE("P5-5 addStationRow: an align row's image source reaches every position station before the reassembly; an inspection row's reaches its image source; camera writes nothing") {
    Solution sol = twoStations();
    auto pLog = std::make_shared<HookLog>();
    app::StationEditHooks h = hooksOf(pLog);
    QStringList lstSeen;   // 20261104 ZJH 重装那一刻各位置工位第一个图像源的「来源|路径」
    h.fnReassemble = [&sol, &lstSeen, pLog](QString*) {
        ++pLog->nReassemble;
        lstSeen.clear();
        for (const StationDef& st : sol.stations) {
            if (vision::assemblyOwnerOf(st) != QStringLiteral("对位1")) continue;   // 20261104 ZJH 只看新对位工位名下的
            for (const FlowNode& n : st.flow.nodes) {
                if (n.strType != QLatin1String("ImageSource")) continue;
                lstSeen << n.params.value(QStringLiteral("source")).toString() + QLatin1Char('|') + n.params.value(QStringLiteral("imageFile")).toString();
                break;
            }
        }
        return true;
    };
    ui::NewStationRow row;   // 20261104 ZJH 对位行、2 个位置、读图片文件夹
    row.bAlign = true;
    row.strName = QStringLiteral("对位1");
    row.lstCameras = {QStringLiteral("C1")};
    row.eAlignMode = assembly::AsmAlignMode::Fixture;   // 20261107 ZJH S1 对治具 1 个 Mark（= 原来 2 个位置）
    row.nMarks = 1;
    row.strImageSource = QStringLiteral("folder");
    row.strImageFile = QStringLiteral("D:/样图/对位");
    QString strErr;
    REQUIRE_MESSAGE(app::addStationRow(&sol, row, nullptr, h, &strErr), strErr.toStdString());
    REQUIRE(pLog->nReassemble == 1);
    CHECK(lstSeen.size() >= 2);
    CHECK(lstSeen == QStringList(lstSeen.size(), QStringLiteral("folder|D:/样图/对位")));   // 20261104 ZJH 重装那一刻已经带上
    ui::NewStationRow rowInsp;   // 20261104 ZJH 检测行、单张图片
    rowInsp.strName = QStringLiteral("S3");
    rowInsp.lstCameras = {QStringLiteral("C3")};
    rowInsp.strImageSource = QStringLiteral("file");
    rowInsp.strImageFile = QStringLiteral("D:/样图/1.png");
    REQUIRE_MESSAGE(app::addStationRow(&sol, rowInsp, nullptr, h, &strErr), strErr.toStdString());
    const StationDef* pS3 = sol.station(QStringLiteral("S3"));
    REQUIRE(pS3 != nullptr);
    CHECK(pS3->flow.nodes[0].params.value(QStringLiteral("source")).toString() == QStringLiteral("file"));
    CHECK(pS3->flow.nodes[0].params.value(QStringLiteral("imageFile")).toString() == QStringLiteral("D:/样图/1.png"));
    ui::NewStationRow rowCam;    // 20261104 ZJH 对位行、相机：位置工位不写来源
    rowCam.bAlign = true;
    rowCam.strName = QStringLiteral("对位2");
    rowCam.lstCameras = {QStringLiteral("C2")};
    rowCam.eAlignMode = assembly::AsmAlignMode::Fixture;   // 20261107 ZJH S1 对治具 1 个 Mark
    rowCam.nMarks = 1;
    rowCam.strImageSource = QStringLiteral("camera");
    rowCam.strImageFile = QStringLiteral("D:/样图/对位");
    REQUIRE_MESSAGE(app::addStationRow(&sol, rowCam, nullptr, hooksOf(pLog), &strErr), strErr.toStdString());
    int nCamSources = 0;   // 20261104 ZJH 评审 L9：真看到了对位2 名下的图像源（不是一个都没遍历到）
    for (const StationDef& st : sol.stations) {
        if (vision::assemblyOwnerOf(st) != QStringLiteral("对位2")) continue;
        for (const FlowNode& n : st.flow.nodes) {
            if (n.strType != QLatin1String("ImageSource")) continue;
            ++nCamSources;
            CHECK_FALSE(n.params.contains(QStringLiteral("imageFile")));
        }
    }
    CHECK(nCamSources >= 2);
}

// 20261107 ZJH S1（用户 11-07「单相机双位置时为什么是一个对象一个目标，我的产品上有两个 mark 这样都做不了」）：加工位框那一路按对位方式 + Mark 数建——
// 对基准 + 2 + 单相机 → 两行目标+对象点 1、2 都挂它；对另一件 + 2 → 目标每次拍
TEST_CASE("S1 addStationRow by align mode: reference with 2 Marks on one camera builds two target+object rows; other makes the targets shot every time") {
    Solution sol = twoStations();
    auto pLog = std::make_shared<HookLog>();
    QString strErr;
    ui::NewStationRow row;   // 20261107 ZJH 对基准、2 个 Mark、单相机
    row.bAlign = true;
    row.strName = QStringLiteral("对位1");
    row.lstCameras = {QStringLiteral("CA1")};
    row.eAlignMode = assembly::AsmAlignMode::Reference;
    row.nMarks = 2;
    REQUIRE_MESSAGE(app::addStationRow(&sol, row, nullptr, hooksOf(pLog), &strErr), strErr.toStdString());
    assembly::AssemblyDef d1;
    REQUIRE(assembly::assemblyDefOf(*sol.station(QStringLiteral("对位1")), &d1, &strErr));
    QStringList lstRows;   // 20261107 ZJH 生产行「名@相机/用途/点/每次拍」
    for (const assembly::AsmPosition& p : d1.vecPositions) {
        if (p.eRole != assembly::AsmRole::Calib) lstRows << QStringLiteral("%1@%2/%3/%4/%5").arg(p.strName, p.strCamera).arg(static_cast<int>(p.eRole)).arg(p.nPoint).arg(p.bTargetEvery ? 1 : 0);
    }
    const QString strR = QString::number(static_cast<int>(assembly::AsmRole::TargetRef));
    CHECK(lstRows.join(QLatin1Char(',')).toStdString() == QStringLiteral("上料1@CA1/%1/1/0,上料2@CA1/%1/2/0").arg(strR).toStdString());
    CHECK_FALSE(d1.sections.bLoop);   // 20261107 ZJH 对基准 = 上料定位：开环
    row.strName = QStringLiteral("对位2");   // 20261107 ZJH 对另一件、2 个 Mark
    row.lstCameras = {QStringLiteral("CA2")};
    row.eAlignMode = assembly::AsmAlignMode::Other;
    REQUIRE_MESSAGE(app::addStationRow(&sol, row, nullptr, hooksOf(pLog), &strErr), strErr.toStdString());
    assembly::AssemblyDef d2;
    REQUIRE(assembly::assemblyDefOf(*sol.station(QStringLiteral("对位2")), &d2, &strErr));
    int nTargets = 0;   // 20261107 ZJH 目标行（都要每次拍）
    for (const assembly::AsmPosition& p : d2.vecPositions) {
        if (p.eRole != assembly::AsmRole::Target) continue;
        ++nTargets;
        CHECK(p.bTargetEvery);
        CHECK(p.strCamera == QStringLiteral("CA2"));
    }
    CHECK(nTargets == 2);
    CHECK(assembly::asmAlignLayoutOf(d2.vecPositions).eMode == assembly::AsmAlignMode::Other);
}

// 20261106 ZJH 现场简化 P5（AlignSim 实测：两个工位的基址缺省都是 100）：加第二个对位工位时基址挑一个不跟第一个撞的
TEST_CASE("FieldSimplify P5 addStationRow: a second align station picks a base that does not clash with the first") {
    Solution sol = twoStations();
    auto pLog = std::make_shared<HookLog>();
    QString strErr;
    for (int i = 0; i < 2; ++i) {
        ui::NewStationRow row;
        row.bAlign = true;
        row.strName = QStringLiteral("对位%1").arg(i + 1);
        row.lstCameras = {QStringLiteral("CA%1").arg(i + 1)};
        row.eAlignMode = assembly::AsmAlignMode::Fixture;   // 20261107 ZJH S1 对治具 1 个 Mark
        row.nMarks = 1;
        REQUIRE_MESSAGE(app::addStationRow(&sol, row, nullptr, hooksOf(pLog), &strErr), strErr.toStdString());
    }
    assembly::AssemblyDef d1, d2;
    REQUIRE(assembly::assemblyDefOf(*sol.station(QStringLiteral("对位1")), &d1, &strErr));
    REQUIRE(assembly::assemblyDefOf(*sol.station(QStringLiteral("对位2")), &d2, &strErr));
    CHECK(d1.plc.nBase != d2.plc.nBase);
    CHECK(d2.motion.nBase == d2.plc.nBase);
    CHECK(assembly::asmPlcMapClashes(d2, {{QStringLiteral("对位1"), d1}}).isEmpty());
    CHECK(qAbs(d2.plc.nBase - d1.plc.nBase) >= 48);   // 20261106 ZJH 区间不交叠
}

TEST_CASE("P2-a3 addStationRow: row checks like the new-solution dialog, unknown cameras become simulated, a refusal backs them out byte for byte") {
    Solution sol = twoStations();
    const QByteArray baBefore = QJsonDocument(sol.toJson()).toJson();   // 20261024 ZJH 改前逐字节
    auto pLog = std::make_shared<HookLog>();
    QString strErr;
    ui::NewStationRow row;   // 20261024 ZJH 重名的检测行、带一台新相机
    row.strName = QStringLiteral("S1");
    row.lstCameras = {QStringLiteral(" 新相机 ")};
    CHECK_FALSE(app::addStationRow(&sol, row, nullptr, hooksOf(pLog), &strErr));
    CHECK(QJsonDocument(sol.toJson()).toJson() == baBefore);   // 20261024 ZJH 新相机也退掉了
    row.strName = QStringLiteral("A/B");   // 20261024 ZJH 评审 A-2：名字带「/」（配方键用它分隔工位与节点）
    CHECK_FALSE(app::addStationRow(&sol, row, nullptr, hooksOf(pLog), &strErr));
    CHECK(strErr.contains(QStringLiteral("/")));
    row.strName = QStringLiteral("对位1");   // 20261024 ZJH 对位行、Mark 数越界（20261107 ZJH S1：原来是奇数位置）
    row.bAlign = true;
    row.eAlignMode = assembly::AsmAlignMode::Fixture;
    row.nMarks = 0;
    CHECK_FALSE(app::addStationRow(&sol, row, nullptr, hooksOf(pLog), &strErr));
    CHECK(strErr.contains(QStringLiteral("Mark 数")));
    row.lstCameras = {QStringLiteral("  ")};   // 20261024 ZJH 只有空白
    row.nMarks = 1;
    CHECK_FALSE(app::addStationRow(&sol, row, nullptr, hooksOf(pLog), &strErr));
    CHECK(strErr.contains(QStringLiteral("相机")));
    CHECK(QJsonDocument(sol.toJson()).toJson() == baBefore);
    CHECK(pLog->nReassemble == 0);
    pLog->bGateOk = false;   // 20261024 ZJH 闸拒：相机段也不动
    row.lstCameras = {QStringLiteral("新相机")};
    CHECK_FALSE(app::addStationRow(&sol, row, nullptr, hooksOf(pLog), &strErr));
    CHECK(QJsonDocument(sol.toJson()).toJson() == baBefore);
    pLog->bGateOk = true;
    REQUIRE_MESSAGE(app::addStationRow(&sol, row, nullptr, hooksOf(pLog), &strErr), strErr.toStdString());   // 20261024 ZJH 对位、2 个位置、新相机
    CHECK(sol.cameras.value(QStringLiteral("新相机")).toObject().value(QStringLiteral("brand")).toString() == QStringLiteral("Sim"));
    const StationDef* pAsm = sol.station(QStringLiteral("对位1"));
    REQUIRE(pAsm != nullptr);
    CHECK(isAssemblyStation(*pAsm));
    CHECK(pLog->nReassemble == 1);
    ui::NewStationRow rowInsp;   // 20261024 ZJH 检测行、用已有的 C3
    rowInsp.strName = QStringLiteral("S3");
    rowInsp.lstCameras = {QStringLiteral("C3")};
    REQUIRE_MESSAGE(app::addStationRow(&sol, rowInsp, nullptr, hooksOf(pLog), &strErr), strErr.toStdString());
    REQUIRE(sol.station(QStringLiteral("S3")) != nullptr);
    CHECK(sol.station(QStringLiteral("S3"))->lstCameras == QStringList{QStringLiteral("C3")});
    CHECK(pLog->nGate == 7);   // 20261024 ZJH 每次一问（闸过了之后不再问第二次）
}

TEST_CASE("P2-a3 add inspection station: a refusal from the solution leaves no reassembly; a failed reassembly keeps the station and says so") {
    Solution sol = twoStations();
    auto pLog = std::make_shared<HookLog>();
    QString strErr;
    CHECK_FALSE(app::addInspectionStation(&sol, Solution::makeInspectionStation(QStringLiteral("S1"), {QStringLiteral("C3")}), nullptr, hooksOf(pLog), &strErr));   // 20261024 ZJH 重名
    CHECK(strErr.contains(QStringLiteral("S1")));
    CHECK(pLog->nReassemble == 0);
    CHECK(pLog->nAfter == 0);
    pLog->bReassembleOk = false;
    CHECK(app::addInspectionStation(&sol, Solution::makeInspectionStation(QStringLiteral("S3"), {QStringLiteral("C3")}), nullptr, hooksOf(pLog), &strErr));
    CHECK(sol.station(QStringLiteral("S3")) != nullptr);   // 20261024 ZJH 方案里有了
    CHECK(strErr.contains(QStringLiteral("相机开不了")));   // 20261024 ZJH 告警交出来
    CHECK(pLog->nAfter == 1);                              // 20261024 ZJH 照样重铺
}

TEST_CASE("P2-a3 remove inspection station: gate first; removed, sibling recipes of the same flow lose its keys (other flows and the current recipe untouched), audited once") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strCur = tmp.path() + QStringLiteral("/当前.recipe.json");
    const QString strSib = tmp.path() + QStringLiteral("/同线.recipe.json");
    const QString strOther = tmp.path() + QStringLiteral("/别的线.recipe.json");
    writeRecipe(strCur, QStringLiteral("线A"), {QStringLiteral("S1/图像源"), QStringLiteral("S2/图像源")});
    writeRecipe(strSib, QStringLiteral("线A"), {QStringLiteral("S1/图像源"), QStringLiteral("S2/图像源"), QStringLiteral("S2/定位")});
    writeRecipe(strOther, QStringLiteral("线B"), {QStringLiteral("S2/图像源")});
    const app::SiblingRecipes sib{{strCur, strSib, strOther}, QStringLiteral("线A"), QDir::toNativeSeparators(strCur)};   // 20261024 ZJH 当前那份给成反斜杠：按文件比也认得
    Solution sol = twoStations();
    auto pLog = std::make_shared<HookLog>();
    QString strErr;
    pLog->bGateOk = false;
    CHECK_FALSE(app::removeStationFromLine(&sol, QStringLiteral("S2"), nullptr, sib, hooksOf(pLog), &strErr));
    CHECK(sol.station(QStringLiteral("S2")) != nullptr);              // 20261024 ZJH 没删
    CHECK(keysOf(strSib).contains(QStringLiteral("S2/图像源")));     // 20261024 ZJH 盘上没动
    CHECK(pLog->nReassemble == 0);
    pLog->bGateOk = true;
    EditAuditCapture audit;
    REQUIRE_MESSAGE(app::removeStationFromLine(&sol, QStringLiteral("S2"), nullptr, sib, hooksOf(pLog), &strErr), strErr.toStdString());
    CHECK(sol.station(QStringLiteral("S2")) == nullptr);
    CHECK(keysOf(strSib) == QStringList{QStringLiteral("S1/图像源")});                                  // 20261024 ZJH 同线的那份：S2 的两个键都清了
    CHECK(keysOf(strOther) == QStringList{QStringLiteral("S2/图像源")});                                // 20261024 ZJH 别的流程：不碰
    CHECK(keysOf(strCur) == (QStringList{QStringLiteral("S1/图像源"), QStringLiteral("S2/图像源")}));   // 20261024 ZJH 当前那份：不碰（存盘时按新工位表写）
    CHECK(pLog->nReassemble == 1);
    CHECK(pLog->nAfter == 1);
    CHECK(audit.count(QStringLiteral("清掉删除工位的配方参数/S2")) == 1);
    CHECK(audit.count(QStringLiteral("同线.recipe.json")) == 1);
}

TEST_CASE("P2-a3 purgeStationKeys: prefix match is per station (S1 does not take S10), unreadable files are reported and the rest still cleaned, nothing to clean writes nothing") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strA = tmp.path() + QStringLiteral("/a.recipe.json");
    const QString strB = tmp.path() + QStringLiteral("/b.recipe.json");
    const QString strBad = tmp.path() + QStringLiteral("/坏.recipe.json");
    const QString strClean = tmp.path() + QStringLiteral("/干净.recipe.json");
    writeRecipe(strA, QStringLiteral("线A"), {QStringLiteral("S1/图像源"), QStringLiteral("S10/图像源")});
    writeRecipe(strB, QStringLiteral("线A"), {QStringLiteral("S1/定位")});
    writeRecipe(strClean, QStringLiteral("线A"), {QStringLiteral("S10/图像源")});
    {
        QFile f(strBad);
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write("{ 这不是 JSON");
    }
    const QDateTime dtClean = QFileInfo(strClean).lastModified();   // 20261024 ZJH 没东西可清的那份：不该被重写
    QString strErr;
    const QStringList lstChanged = app::purgeStationKeys({QStringLiteral("S1")}, app::SiblingRecipes{{strA, strB, strBad, strClean}, QStringLiteral("线A"), QString()}, &strErr);
    CHECK(lstChanged.size() == 2);
    CHECK(lstChanged.contains(QStringLiteral("a.recipe.json")));
    CHECK(lstChanged.contains(QStringLiteral("b.recipe.json")));
    CHECK(keysOf(strA) == QStringList{QStringLiteral("S10/图像源")});   // 20261024 ZJH S10 留着
    CHECK(keysOf(strB).isEmpty());
    CHECK(strErr.contains(QStringLiteral("坏.recipe.json")));            // 20261024 ZJH 读不了的点名
    CHECK(QFileInfo(strClean).lastModified() == dtClean);
    CHECK_FALSE(QFileInfo::exists(strClean + QStringLiteral(".bak")));   // 20261024 ZJH 评审：没重写（原子写重写已有文件会留 .bak）
    CHECK(QFileInfo::exists(strA + QStringLiteral(".bak")));             // 20261024 ZJH 重写过的才有
    // 20261024 ZJH 评审 A-2：工位按「最后一个 / 之前」认——删 A 不碰 A/B 的键，删 A/B 清得掉
    const QString strSlash = tmp.path() + QStringLiteral("/斜杠.recipe.json");
    writeRecipe(strSlash, QStringLiteral("线A"), {QStringLiteral("A/图像源"), QStringLiteral("A/B/图像源")});
    app::purgeStationKeys({QStringLiteral("A")}, app::SiblingRecipes{{strSlash}, QStringLiteral("线A"), QString()}, &strErr);
    CHECK(keysOf(strSlash) == QStringList{QStringLiteral("A/B/图像源")});
    app::purgeStationKeys({QStringLiteral("A/B")}, app::SiblingRecipes{{strSlash}, QStringLiteral("线A"), QString()}, &strErr);
    CHECK(keysOf(strSlash).isEmpty());
    CHECK(app::purgeStationKeys({QStringLiteral("S1")}, app::SiblingRecipes{{}, QStringLiteral("线A"), QString()}, &strErr).isEmpty());   // 20261024 ZJH 没给配方：不清
}

TEST_CASE("P2-a3 alignment station: added through createAssembly behind the gate; removing it takes its position stations and cleans their keys too") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    Solution sol = twoStations();
    auto pLog = std::make_shared<HookLog>();
    QString strErr;
    assembly::AssemblyDef def = assembly::defaultAssemblyDef({QStringLiteral("C3")}, QStringList());   // 20261024 ZJH 同新建方案的对位行
    REQUIRE(assembly::asmAlignPositions(assembly::AsmAlignMode::Fixture, 1, {QStringLiteral("C3")}, &def.vecPositions, nullptr));   // 20261107 ZJH S1 对治具 1 个 Mark（= 原来 2 个位置）
    pLog->bGateOk = false;
    CHECK_FALSE(app::addAlignStation(&sol, QStringLiteral("对位1"), def, nullptr, hooksOf(pLog), &strErr));
    CHECK(sol.station(QStringLiteral("对位1")) == nullptr);
    pLog->bGateOk = true;
    REQUIRE_MESSAGE(app::addAlignStation(&sol, QStringLiteral("对位1"), def, nullptr, hooksOf(pLog), &strErr), strErr.toStdString());
    const StationDef* pAsm = sol.station(QStringLiteral("对位1"));
    REQUIRE(pAsm != nullptr);
    CHECK(isAssemblyStation(*pAsm));
    QStringList lstOwned;   // 20261024 ZJH 它的位置工位
    for (const StationDef& st : sol.stations) {
        if (assemblyOwnerOf(st) == QStringLiteral("对位1")) lstOwned << st.strName;
    }
    REQUIRE_FALSE(lstOwned.isEmpty());
    CHECK(pLog->nReassemble == 1);
    const QString strSib = tmp.path() + QStringLiteral("/同线.recipe.json");   // 20261024 ZJH 同线的一份配方里有装配工位与位置工位的键
    writeRecipe(strSib, QStringLiteral("线A"), {QStringLiteral("对位1/主干"), lstOwned.first() + QStringLiteral("/图像源"), QStringLiteral("S1/图像源")});
    REQUIRE_MESSAGE(app::removeStationFromLine(&sol, QStringLiteral("对位1"), nullptr, app::SiblingRecipes{{strSib}, QStringLiteral("线A"), QString()}, hooksOf(pLog), &strErr),
                    strErr.toStdString());
    CHECK(sol.station(QStringLiteral("对位1")) == nullptr);
    for (const QString& strOwned : lstOwned) CHECK(sol.station(strOwned) == nullptr);   // 20261024 ZJH 位置工位一起没了
    CHECK(keysOf(strSib) == QStringList{QStringLiteral("S1/图像源")});                  // 20261024 ZJH 装配工位与位置工位的键都清了
    CHECK(pLog->nReassemble == 2);
    // 20261024 ZJH 位置工位不能单独删（removeStation 拒、点名去哪删）
    REQUIRE(app::addAlignStation(&sol, QStringLiteral("对位2"), def, nullptr, hooksOf(pLog), &strErr));
    QString strPos;   // 20261024 ZJH 对位2 的一个位置工位
    for (const StationDef& st : sol.stations) {
        if (assemblyOwnerOf(st) == QStringLiteral("对位2")) { strPos = st.strName; break; }
    }
    REQUIRE_FALSE(strPos.isEmpty());
    // 20261024 ZJH 评审：被拒的删除不清盘上的键（清理在方案真删了之后）
    const QString strSib2 = tmp.path() + QStringLiteral("/同线2.recipe.json");
    writeRecipe(strSib2, QStringLiteral("线A"), {strPos + QStringLiteral("/图像源")});
    CHECK_FALSE(app::removeStationFromLine(&sol, strPos, nullptr, app::SiblingRecipes{{strSib2}, QStringLiteral("线A"), QString()}, hooksOf(pLog), &strErr));
    CHECK(sol.station(strPos) != nullptr);
    CHECK(keysOf(strSib2) == QStringList{strPos + QStringLiteral("/图像源")});
}

// 20261103 ZJH 用户 11-03「我无法配置单工位 4 相机，你这个只能单工位单相机」：图像源页加 / 移除相机、图像源接新相机的组合根那一跳
TEST_CASE("11-03 station cameras on line: the gate refuses before anything changes; a new name becomes a simulated camera and the station lists it; reassembled once") {
    Solution sol = twoStations();
    const QByteArray baBefore = QJsonDocument(sol.toJson()).toJson();   // 20261103 ZJH 改前逐字节
    auto pLog = std::make_shared<HookLog>();
    QString strErr;
    app::StationCameraEdit edit;   // 20261103 ZJH S1 加一台方案里没有的「相机9」
    edit.strStation = QStringLiteral("S1");
    edit.lstCameras = {QStringLiteral("C1"), QStringLiteral(" 相机9 ")};
    pLog->bGateOk = false;   // 20261103 ZJH 受 PLC 控制、没接管
    CHECK_FALSE(app::setStationCamerasOnLine(&sol, edit, nullptr, hooksOf(pLog), &strErr));
    CHECK(strErr.contains(QStringLiteral("工位的相机")));   // 20261103 ZJH 说法是「改工位的相机」，不借增删工位那一句
    CHECK(strErr.contains(QStringLiteral("PLC")));
    CHECK(QJsonDocument(sol.toJson()).toJson() == baBefore);   // 20261103 ZJH 一个字节不动（相机段也没记）
    CHECK(pLog->nReassemble == 0);
    pLog->bGateOk = true;
    REQUIRE_MESSAGE(app::setStationCamerasOnLine(&sol, edit, nullptr, hooksOf(pLog), &strErr), strErr.toStdString());
    CHECK(strErr.isEmpty());
    CHECK(sol.station(QStringLiteral("S1"))->lstCameras == (QStringList{QStringLiteral("C1"), QStringLiteral("相机9")}));   // 20261103 ZJH 去了空白
    CHECK(sol.cameras.value(QStringLiteral("相机9")).toObject().value(QStringLiteral("brand")).toString() == QStringLiteral("Sim"));   // 20261103 ZJH 记成模拟相机
    CHECK(sol.isDirty());
    CHECK(pLog->nReassemble == 1);
    CHECK(pLog->nAfter == 1);
    // 20261103 ZJH 顺带改读：S1 的图像源改读 C3（方案里有、工位还没用）——C3 进表、节点参数写上
    edit.lstCameras = {QStringLiteral("C1"), QStringLiteral("相机9"), QStringLiteral("C3")};
    edit.strSourceNode = QStringLiteral("图像源");
    edit.strSourceCamera = QStringLiteral("C3");
    REQUIRE_MESSAGE(app::setStationCamerasOnLine(&sol, edit, nullptr, hooksOf(pLog), &strErr), strErr.toStdString());
    CHECK(sol.station(QStringLiteral("S1"))->lstCameras.size() == 3);
    CHECK(sol.station(QStringLiteral("S1"))->flow.node(QStringLiteral("图像源"))->params.value(QStringLiteral("camera")).toString() == QStringLiteral("C3"));
    CHECK(pLog->nReassemble == 2);
}

TEST_CASE("11-03 station cameras on line: removing a camera an image source reads is refused by name; switching that source in the same step lets it go; a source on the first-camera default does not hold anything") {
    Solution sol = twoStations();
    StationDef* pS1 = sol.station(QStringLiteral("S1"));
    REQUIRE(pS1 != nullptr);
    pS1->lstCameras = {QStringLiteral("C1"), QStringLiteral("C3"), QStringLiteral("相机9")};   // 20261103 ZJH 三台
    FlowNode src2;   // 20261103 ZJH 第二个图像源读 C3
    src2.strName = QStringLiteral("图像源 2");
    src2.strType = QStringLiteral("ImageSource");
    src2.params.set(QStringLiteral("camera"), QStringLiteral("C3"));
    pS1->flow.nodes.push_back(src2);
    sol.clearDirty();
    const QByteArray baBefore = QJsonDocument(sol.toJson()).toJson();
    auto pLog = std::make_shared<HookLog>();
    QString strErr;
    app::StationCameraEdit edit;
    edit.strStation = QStringLiteral("S1");
    edit.lstCameras = {QStringLiteral("C1"), QStringLiteral("相机9")};   // 20261103 ZJH 拿掉 C3（图像源 2 在读）
    CHECK_FALSE(app::setStationCamerasOnLine(&sol, edit, nullptr, hooksOf(pLog), &strErr));
    CHECK(strErr.contains(QStringLiteral("图像源 2")));   // 20261103 ZJH 点名
    CHECK(strErr.contains(QStringLiteral("C3")));
    CHECK(QJsonDocument(sol.toJson()).toJson() == baBefore);
    CHECK(pLog->nReassemble == 0);
    edit.strSourceNode = QStringLiteral("图像源 2");   // 20261103 ZJH 同一步里把图像源 2 改读相机9：放行
    edit.strSourceCamera = QStringLiteral("相机9");
    REQUIRE_MESSAGE(app::setStationCamerasOnLine(&sol, edit, nullptr, hooksOf(pLog), &strErr), strErr.toStdString());
    CHECK(sol.station(QStringLiteral("S1"))->lstCameras == (QStringList{QStringLiteral("C1"), QStringLiteral("相机9")}));
    CHECK(sol.station(QStringLiteral("S1"))->flow.node(QStringLiteral("图像源 2"))->params.value(QStringLiteral("camera")).toString() == QStringLiteral("相机9"));
    edit.strSourceCamera = QStringLiteral("C2");   // 20261103 ZJH 改读的相机不在改后的表里：拒
    CHECK_FALSE(app::setStationCamerasOnLine(&sol, edit, nullptr, hooksOf(pLog), &strErr));
    CHECK(strErr.contains(QStringLiteral("C2")));
    edit.strSourceCamera = QString();   // 20261103 ZJH 改回读第一台，同时只留 C1：参数空的图像源不挡
    edit.lstCameras = {QStringLiteral("C1")};
    REQUIRE_MESSAGE(app::setStationCamerasOnLine(&sol, edit, nullptr, hooksOf(pLog), &strErr), strErr.toStdString());
    CHECK(sol.station(QStringLiteral("S1"))->lstCameras == QStringList{QStringLiteral("C1")});
    CHECK(sol.station(QStringLiteral("S1"))->flow.node(QStringLiteral("图像源 2"))->params.value(QStringLiteral("camera")).toString().isEmpty());
    edit.strSourceNode.clear();   // 20261103 ZJH 一台都不剩：拒
    edit.lstCameras = {QStringLiteral("  ")};
    CHECK_FALSE(app::setStationCamerasOnLine(&sol, edit, nullptr, hooksOf(pLog), &strErr));
    CHECK(strErr.contains(QStringLiteral("相机")));
    edit.lstCameras = {QStringLiteral("C1")};   // 20261103 ZJH 顺带改的不是图像源：拒
    edit.strSourceNode = QStringLiteral("没有这个");
    CHECK_FALSE(app::setStationCamerasOnLine(&sol, edit, nullptr, hooksOf(pLog), &strErr));
    CHECK(strErr.contains(QStringLiteral("没有这个")));
}

TEST_CASE("11-03 station cameras on line: unknown, slave, file-source, multi-step capture and alignment stations are refused with where to change it") {
    Solution sol = twoStations();
    auto pLog = std::make_shared<HookLog>();
    QString strErr;
    app::StationCameraEdit edit;
    edit.lstCameras = {QStringLiteral("C1"), QStringLiteral("相机9")};
    edit.strStation = QStringLiteral("没有");   // 20261103 ZJH 不在
    CHECK_FALSE(app::setStationCamerasOnLine(&sol, edit, nullptr, hooksOf(pLog), &strErr));
    CHECK(strErr.contains(QStringLiteral("没有")));
    edit.strStation = QStringLiteral("S1");
    StationDef* pS1 = sol.station(QStringLiteral("S1"));
    REQUIRE(pS1 != nullptr);
    pS1->strExecutor = QStringLiteral("slave:B");   // 20261103 ZJH 从机工位
    CHECK_FALSE(app::setStationCamerasOnLine(&sol, edit, nullptr, hooksOf(pLog), &strErr));
    CHECK(strErr.contains(QStringLiteral("主机")));
    pS1->strExecutor = QStringLiteral("local");
    pS1->flow.node(QStringLiteral("图像源"))->params.set(QStringLiteral("source"), QStringLiteral("folder"));   // 20261103 ZJH 读文件夹
    CHECK_FALSE(app::setStationCamerasOnLine(&sol, edit, nullptr, hooksOf(pLog), &strErr));
    CHECK(strErr.contains(QStringLiteral("图片文件")));
    pS1->flow.node(QStringLiteral("图像源"))->params.set(QStringLiteral("source"), QStringLiteral("camera"));
    pS1->vecCaptureSteps.push_back(CaptureStep());   // 20261103 ZJH 多帧采集
    CHECK_FALSE(app::setStationCamerasOnLine(&sol, edit, nullptr, hooksOf(pLog), &strErr));
    CHECK(strErr.contains(QStringLiteral("多帧采集")));
    pS1->vecCaptureSteps.clear();
    pS1->extra.insert(QStringLiteral("assemblyOwner"), QStringLiteral("对位1"));   // 20261103 ZJH 对位工位的位置工位
    CHECK_FALSE(app::setStationCamerasOnLine(&sol, edit, nullptr, hooksOf(pLog), &strErr));
    CHECK(strErr.contains(QStringLiteral("拍照位置表")));
    CHECK(pLog->nReassemble == 0);
    CHECK(sol.station(QStringLiteral("S1"))->lstCameras == QStringList{QStringLiteral("C1")});   // 20261103 ZJH 一直没动
}

TEST_CASE("11-03 review: adding a camera another station shares with a different trigger is refused before anything changes; a sibling recipe reading the removed camera is named; a file-reading source or a stray name does not block") {
    Solution sol = twoStations();
    REQUIRE(sol.setStationTrigger(QStringLiteral("S1"), TriggerMode::Software, 500, QStringLiteral("RisingEdge"), 0, nullptr));   // 20261103 ZJH S1 软触发，S2 连续
    sol.clearDirty();
    const QByteArray baBefore = QJsonDocument(sol.toJson()).toJson();
    auto pLog = std::make_shared<HookLog>();
    QString strErr;
    app::StationCameraEdit edit;
    edit.strStation = QStringLiteral("S1");
    edit.lstCameras = {QStringLiteral("C1"), QStringLiteral("C2")};   // 20261103 ZJH 把 S2 的 C2 加进 S1：触发方式不同，共用不了
    CHECK_FALSE(app::setStationCamerasOnLine(&sol, edit, nullptr, hooksOf(pLog), &strErr));
    CHECK(strErr.contains(QStringLiteral("相机不能这样接")));
    CHECK(QJsonDocument(sol.toJson()).toJson() == baBefore);   // 20261103 ZJH 一个字节不动
    CHECK(pLog->nReassemble == 0);
    // 20261103 ZJH 同一流程另一份配方里「图像源 2」读 C3：从 S2 移除 C3 被拒、点名那份配方
    StationDef* pS2 = sol.station(QStringLiteral("S2"));
    REQUIRE(pS2 != nullptr);
    pS2->lstCameras = {QStringLiteral("C2"), QStringLiteral("C3")};
    FlowNode src2;
    src2.strName = QStringLiteral("图像源 2");
    src2.strType = QStringLiteral("ImageSource");
    pS2->flow.nodes.push_back(src2);   // 20261103 ZJH 当前配方里读第一台
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strOther = tmp.path() + QStringLiteral("/配方B.recipe.json");
    {
        const QJsonObject oParams{{QStringLiteral("S2/图像源 2"), QJsonObject{{QStringLiteral("camera"), QStringLiteral("C3")}}}};
        const QJsonObject o{{QStringLiteral("version"), 1}, {QStringLiteral("name"), QStringLiteral("配方B")}, {QStringLiteral("flow"), QStringLiteral("线A")}, {QStringLiteral("params"), oParams}};
        QFile fOut(strOther);
        REQUIRE(fOut.open(QIODevice::WriteOnly));
        fOut.write(QJsonDocument(o).toJson());
    }
    app::StationCameraEdit rm;
    rm.strStation = QStringLiteral("S2");
    rm.lstCameras = {QStringLiteral("C2")};
    rm.sib.strFlow = QStringLiteral("线A");
    rm.sib.lstRecipePaths = {strOther};
    CHECK_FALSE(app::setStationCamerasOnLine(&sol, rm, nullptr, hooksOf(pLog), &strErr));
    CHECK(strErr.contains(QStringLiteral("配方B")));
    CHECK(strErr.contains(QStringLiteral("图像源 2")));
    CHECK(sol.station(QStringLiteral("S2"))->lstCameras.size() == 2);
    rm.sib = app::SiblingRecipes();   // 20261103 ZJH 不给配方表：只看当前配方（读第一台）——放行
    REQUIRE_MESSAGE(app::setStationCamerasOnLine(&sol, rm, nullptr, hooksOf(pLog), &strErr), strErr.toStdString());
    CHECK(sol.station(QStringLiteral("S2"))->lstCameras == QStringList{QStringLiteral("C2")});
    // 20261103 ZJH 读文件的图像源写着 C3、读着不存在名字的写着「Ghost」：都不挡加 / 移除
    pS2 = sol.station(QStringLiteral("S2"));
    pS2->lstCameras = {QStringLiteral("C2"), QStringLiteral("C3")};
    pS2->flow.node(QStringLiteral("图像源 2"))->params.set(QStringLiteral("source"), QStringLiteral("folder"));
    pS2->flow.node(QStringLiteral("图像源 2"))->params.set(QStringLiteral("camera"), QStringLiteral("C3"));
    FlowNode src3;
    src3.strName = QStringLiteral("图像源 3");
    src3.strType = QStringLiteral("ImageSource");
    src3.params.set(QStringLiteral("camera"), QStringLiteral("Ghost"));
    pS2->flow.nodes.push_back(src3);
    REQUIRE_MESSAGE(app::setStationCamerasOnLine(&sol, rm, nullptr, hooksOf(pLog), &strErr), strErr.toStdString());   // 20261103 ZJH 移除 C3
    CHECK(sol.station(QStringLiteral("S2"))->lstCameras == QStringList{QStringLiteral("C2")});
}

// 20261103 ZJH U5（11-02 裁定「图像源页签能换相机、改触发，与设备页写同一处、进栈」）：图像源页改工位触发的组合根那一跳
TEST_CASE("U5 station trigger on line: the gate refuses before anything changes; a simple mode is written like the device page (timeout / edge / delay kept) and reassembled once; the same mode does nothing") {
    Solution sol = twoStations();
    REQUIRE(sol.setStationTrigger(QStringLiteral("S1"), TriggerMode::Continuous, 1234, QStringLiteral("FallingEdge"), 7, nullptr));   // 20261103 ZJH 超时 / 边沿 / 延时都不是缺省
    sol.clearDirty();
    const QByteArray baBefore = QJsonDocument(sol.toJson()).toJson();   // 20261103 ZJH 改前逐字节
    auto pLog = std::make_shared<HookLog>();
    QString strErr;
    pLog->bGateOk = false;   // 20261103 ZJH 受 PLC 控制、没接管
    CHECK_FALSE(app::setStationTriggerOnLine(&sol, QStringLiteral("S1"), TriggerMode::Hardware, nullptr, hooksOf(pLog), &strErr));
    CHECK(strErr.contains(QStringLiteral("工位的触发")));
    CHECK(QJsonDocument(sol.toJson()).toJson() == baBefore);   // 20261103 ZJH 一个字节不动
    CHECK(pLog->nReassemble == 0);
    pLog->bGateOk = true;
    REQUIRE_MESSAGE(app::setStationTriggerOnLine(&sol, QStringLiteral("S1"), TriggerMode::Hardware, nullptr, hooksOf(pLog), &strErr), strErr.toStdString());
    const StationDef* pS1 = sol.station(QStringLiteral("S1"));
    REQUIRE(pS1 != nullptr);
    CHECK(pS1->trigger == TriggerMode::Hardware);
    CHECK(pS1->nTriggerTimeoutMs == 1234);                                    // 20261103 ZJH 照旧
    CHECK(pS1->strTriggerActivation == QStringLiteral("FallingEdge"));        // 20261103 ZJH 照旧
    CHECK(pS1->nTriggerDelayUs == 7);                                         // 20261103 ZJH 照旧
    CHECK(sol.isDirty());
    CHECK(pLog->nReassemble == 1);
    CHECK(pLog->nAfter == 1);
    // 20261103 ZJH 同一种：什么都不做、不重装；评审 5：闸关着也交回真（没变就不问闸）
    pLog->bGateOk = false;
    CHECK(app::setStationTriggerOnLine(&sol, QStringLiteral("S1"), TriggerMode::Hardware, nullptr, hooksOf(pLog), &strErr));
    CHECK(pLog->nReassemble == 1);
}

TEST_CASE("U5 station trigger on line: IO and comm are not offered as targets (each says why), an IO station can switch away, hardware sync stays with the wizard, a camera shared with another station refuses a different trigger, unknown and slave stations say where") {
    Solution sol = twoStations();
    auto pLog = std::make_shared<HookLog>();
    QString strErr;
    CHECK_FALSE(app::setStationTriggerOnLine(&sol, QStringLiteral("S1"), TriggerMode::Io, nullptr, hooksOf(pLog), &strErr));   // 20261103 ZJH 改成 IO：要设备与线号
    CHECK(strErr.contains(QStringLiteral("设备")));
    CHECK_FALSE(app::setStationTriggerOnLine(&sol, QStringLiteral("S1"), TriggerMode::Comm, nullptr, hooksOf(pLog), &strErr));   // 20261103 ZJH 评审 2：改成通信：还没接上
    CHECK(strErr.startsWith(QStringLiteral("通信触发还没接上")));   // 20261103 ZJH 是这一条说的（不是绑定预检那句）
    CHECK(pLog->nReassemble == 0);
    REQUIRE(sol.setStationTrigger(QStringLiteral("S1"), TriggerMode::Io, 500, QStringLiteral("RisingEdge"), 0, nullptr));   // 20261103 ZJH 此刻是 IO：能改走（同设备页）
    REQUIRE_MESSAGE(app::setStationTriggerOnLine(&sol, QStringLiteral("S1"), TriggerMode::Software, nullptr, hooksOf(pLog), &strErr), strErr.toStdString());
    CHECK(sol.station(QStringLiteral("S1"))->trigger == TriggerMode::Software);
    REQUIRE(sol.setStationTrigger(QStringLiteral("S1"), TriggerMode::HwSync, 500, QStringLiteral("RisingEdge"), 0, nullptr));   // 20261103 ZJH 此刻是硬同步
    CHECK_FALSE(app::setStationTriggerOnLine(&sol, QStringLiteral("S1"), TriggerMode::Continuous, nullptr, hooksOf(pLog), &strErr));   // 20261103 ZJH 改走：去装配向导
    CHECK(strErr.contains(QStringLiteral("装配向导")));   // 20261103 ZJH 评审 4：说对地方（设备页改不了硬同步）
    CHECK(sol.station(QStringLiteral("S1"))->trigger == TriggerMode::HwSync);
    REQUIRE(sol.setStationTrigger(QStringLiteral("S1"), TriggerMode::Continuous, 500, QStringLiteral("RisingEdge"), 0, nullptr));
    // 20261103 ZJH S2 共用 S1 的 C1（都是连续，没问题）：S1 改硬触发会让 C1 被触发方式不同的两个工位共用——拒、方案不动
    sol.station(QStringLiteral("S2"))->lstCameras = {QStringLiteral("C1")};
    REQUIRE(sol.setStationTrigger(QStringLiteral("S2"), TriggerMode::Continuous, 500, QStringLiteral("RisingEdge"), 0, nullptr));
    REQUIRE(sol.bindingProblems().isEmpty());
    sol.clearDirty();
    const QByteArray baBefore = QJsonDocument(sol.toJson()).toJson();
    const int nReBefore = pLog->nReassemble;   // 20261103 ZJH 上面 IO 改走那一下重装过一次
    CHECK_FALSE(app::setStationTriggerOnLine(&sol, QStringLiteral("S1"), TriggerMode::Hardware, nullptr, hooksOf(pLog), &strErr));
    CHECK(strErr.contains(QStringLiteral("触发不能这样改")));
    CHECK(QJsonDocument(sol.toJson()).toJson() == baBefore);
    CHECK(pLog->nReassemble == nReBefore);   // 20261103 ZJH 拒了不重装
    // 20261103 ZJH 不在 / 从机
    CHECK_FALSE(app::setStationTriggerOnLine(&sol, QStringLiteral("没有"), TriggerMode::Hardware, nullptr, hooksOf(pLog), &strErr));
    CHECK(strErr.contains(QStringLiteral("没有工位")));
    sol.station(QStringLiteral("S2"))->strExecutor = QStringLiteral("slave1");
    CHECK_FALSE(app::setStationTriggerOnLine(&sol, QStringLiteral("S2"), TriggerMode::Software, nullptr, hooksOf(pLog), &strErr));
    CHECK(strErr.contains(QStringLiteral("从机")));
}

// 20261104 ZJH P3a（设计 2026-11-03-quartz-field-layout-design §4 P3「等帧超时进右栏」）：图像源工具页右栏改等帧超时的组合根那一跳
TEST_CASE("P3a station timeout on line: the same value does nothing, out of range and the line gate refuse before anything changes; a value is written like the device page (mode / edge / delay kept) and reassembled once; slave and unknown stations say where") {
    Solution sol = twoStations();
    REQUIRE(sol.setStationTrigger(QStringLiteral("S1"), TriggerMode::Software, 500, QStringLiteral("FallingEdge"), 7, nullptr));   // 20261104 ZJH 触发 / 边沿 / 延时都不是缺省
    sol.clearDirty();
    const QByteArray baBefore = QJsonDocument(sol.toJson()).toJson();   // 20261104 ZJH 改前逐字节
    auto pLog = std::make_shared<HookLog>();
    QString strErr;
    // 20261104 ZJH 没变：真、不问闸、不重装
    CHECK(app::setStationTimeoutOnLine(&sol, QStringLiteral("S1"), 500, nullptr, hooksOf(pLog), &strErr));
    CHECK(pLog->nGate == 0);
    CHECK(pLog->nReassemble == 0);
    // 20261104 ZJH 越界：0 与上限以上都拒、方案不动
    CHECK_FALSE(app::setStationTimeoutOnLine(&sol, QStringLiteral("S1"), 0, nullptr, hooksOf(pLog), &strErr));
    CHECK(strErr.contains(QStringLiteral("1 –")));
    CHECK_FALSE(app::setStationTimeoutOnLine(&sol, QStringLiteral("S1"), app::kStationTimeoutMaxMs + 1, nullptr, hooksOf(pLog), &strErr));
    CHECK(QJsonDocument(sol.toJson()).toJson() == baBefore);
    // 20261104 ZJH 产线闸关着：拒、一个字节不动
    pLog->bGateOk = false;
    CHECK_FALSE(app::setStationTimeoutOnLine(&sol, QStringLiteral("S1"), 1500, nullptr, hooksOf(pLog), &strErr));
    CHECK(strErr.contains(QStringLiteral("等帧超时")));
    CHECK(QJsonDocument(sol.toJson()).toJson() == baBefore);
    CHECK(pLog->nReassemble == 0);
    // 20261104 ZJH 放行：写进方案（触发、边沿、延时照旧）、置脏、重装一次、收尾一次
    pLog->bGateOk = true;
    REQUIRE_MESSAGE(app::setStationTimeoutOnLine(&sol, QStringLiteral("S1"), 1500, nullptr, hooksOf(pLog), &strErr), strErr.toStdString());
    const StationDef* pS1 = sol.station(QStringLiteral("S1"));
    REQUIRE(pS1 != nullptr);
    CHECK(pS1->nTriggerTimeoutMs == 1500);
    CHECK(pS1->trigger == TriggerMode::Software);                       // 20261104 ZJH 照旧
    CHECK(pS1->strTriggerActivation == QStringLiteral("FallingEdge"));  // 20261104 ZJH 照旧
    CHECK(pS1->nTriggerDelayUs == 7);                                   // 20261104 ZJH 照旧
    CHECK(sol.isDirty());
    CHECK(pLog->nReassemble == 1);
    CHECK(pLog->nAfter == 1);
    // 20261104 ZJH 不在 / 从机：说去哪
    CHECK_FALSE(app::setStationTimeoutOnLine(&sol, QStringLiteral("没有"), 800, nullptr, hooksOf(pLog), &strErr));
    CHECK(strErr.contains(QStringLiteral("没有工位")));
    sol.station(QStringLiteral("S2"))->strExecutor = QStringLiteral("slave1");
    CHECK_FALSE(app::setStationTimeoutOnLine(&sol, QStringLiteral("S2"), 800, nullptr, hooksOf(pLog), &strErr));
    CHECK(strErr.contains(QStringLiteral("从机")));
    CHECK(pLog->nReassemble == 1);   // 20261104 ZJH 拒了不重装
}
