// 20261023 ZJH P2-a2 新建方案（设计 docs/superpowers/specs/2026-10-23-quartz-p2a-from-zero-design.md §1 a2、§2 P2a-6）。
//
// 为什么非测不可：
//   · 「从零」的第一步就是它——工位表搭错（对位行的拍照位置、相机分配）现场一上来就跑不通；
//   · 落盘绝不能覆盖已有的流程 / 配方（覆盖流程 = 改了所有用它的配方），写一半失败也不能留半套；
//   · 新方案只写两级文件，合成回来要与内存里搭的一致，配方号扫描时写死（ADR 0028）；
//   · 20261024 ZJH 评审 A-1…A-7：奇数拍照位置、试搭留审计、方案名当文件名、配方目录为空、共用相机与行序、悬空通道都要有用例钉住。
#include <doctest/doctest.h>
#include "AssemblyDef.h"     // assembly::assemblyDefOf / AsmRole
#include "AsmTrunk.h"        // 20261104 ZJH P5-5 assembly::positionStationOf：对位行的位置工位
#include "Audit.h"           // foundation::Audit / ScopedAuditMute
#include "Logger.h"          // 审计收进内存
#include "NewSolution.h"     // 被测
#include "PluginHost.h"
#include "RecipeDoc.h"       // loadSolutionFile / flowDirOf / RecipeDoc / recipeUnsetNodes
#include "RecipeManager.h"   // rescan：配方号写死
#include "Station.h"         // isAssemblyStation
#include "ToolRegistry.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QTemporaryDir>
#include <QUuid>

#include <algorithm>   // 20261026 ZJH P2-f2a std::count_if：数标定点
#include <memory>
#include <thread>    // 20261024 ZJH 暂停只管本线程：别的线程照常记
#include <utility>   // std::swap：换行序

using namespace quartz;
using namespace quartz::vision;
using namespace quartz::ui;

namespace {

// 20261023 ZJH 真实插件注册表（合成时按规格补缺省）
ToolRegistry& newSolReg() {
    static ToolRegistry s_reg;      // 20261023 ZJH 进程内一份
    static bool s_bLoaded = false;  // 20261023 ZJH 装过插件没有
    if (!s_bLoaded) {               // 20261023 ZJH 第一次用：装插件
        PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_reg);
        s_bLoaded = true;
    }
    return s_reg;   // 20261023 ZJH 交回
}

// 20261023 ZJH 一张两行的工位表：检测「工位1」（C1）+ 对位「对位1」（C2、C3，对治具上的固定 Mark 2 个 = 原来 4 个拍照位置）
NewSolutionSpec twoRows() {
    NewSolutionSpec spec;                       // 20261023 ZJH 结果
    spec.strSolution = QStringLiteral("外壳检测线");
    spec.strRecipe = QStringLiteral("φ8 小件");
    NewStationRow rowInsp;                      // 20261023 ZJH 第 1 行：检测
    rowInsp.strName = QStringLiteral("工位1");
    rowInsp.lstCameras = {QStringLiteral("C1")};
    NewStationRow rowAlign;                     // 20261023 ZJH 第 2 行：对位
    rowAlign.bAlign = true;
    rowAlign.strName = QStringLiteral("对位1");
    rowAlign.lstCameras = {QStringLiteral("C2"), QStringLiteral("C3")};
    rowAlign.eAlignMode = assembly::AsmAlignMode::Fixture;   // 20261107 ZJH S1 对治具上的固定 Mark
    rowAlign.nMarks = 2;                                     // 20261107 ZJH 2 个 Mark（两点目标 / 对象）
    spec.vecRows << rowInsp << rowAlign;
    return spec;   // 20261023 ZJH 交回
}

// 20261023 ZJH 相机目录：C1、C2 有品牌序列号，C9 哪一行都没用到（不该被抄进新方案）
QJsonObject catalog() {
    QJsonObject oCatalog;   // 20261023 ZJH 结果
    oCatalog.insert(QStringLiteral("C1"), QJsonObject{{QStringLiteral("brand"), QStringLiteral("Hik")}, {QStringLiteral("serial"), QStringLiteral("S1")}});
    oCatalog.insert(QStringLiteral("C2"), QJsonObject{{QStringLiteral("brand"), QStringLiteral("Hik")}, {QStringLiteral("serial"), QStringLiteral("S2")}});
    oCatalog.insert(QStringLiteral("C9"), QJsonObject{{QStringLiteral("brand"), QStringLiteral("Hik")}, {QStringLiteral("serial"), QStringLiteral("S9")}});
    return oCatalog;   // 20261023 ZJH 交回
}

// 20261024 ZJH 读一份 JSON 文件的顶层对象（读不了交回空对象）
QJsonObject readJson(const QString& strPath) {
    QFile f(strPath);                                       // 20261024 ZJH 文件
    if (!f.open(QIODevice::ReadOnly)) return QJsonObject();  // 20261024 ZJH 打不开：空
    return QJsonDocument::fromJson(f.readAll()).object();   // 20261024 ZJH 顶层对象
}

// 20261024 ZJH 评审 A-2：审计收进内存（同 TestAsmCreate 的做法；结束时复位日志单例并删目录）
struct NewSolAuditCapture {
    struct MemorySink : quartz::foundation::ILogSink {
        void write(const quartz::foundation::LogEntry&, const QString& strLine) override { QMutexLocker l(&mutex); lstLines.append(strLine); }
        QStringList snapshot() const { QMutexLocker l(&mutex); return lstLines; }
        mutable QMutex mutex;
        QStringList lstLines;
    };
    NewSolAuditCapture() : strDir(QDir::tempPath() + QStringLiteral("/quartz_newsol_log_") + QUuid::createUuid().toString(QUuid::WithoutBraces)) {
        QDir().mkpath(strDir);
        quartz::foundation::Logger::instance().resetForTests();
        pMem = std::make_shared<MemorySink>();
        quartz::foundation::Logger::instance().addSink(pMem);
        quartz::foundation::LoggerConfig c;
        c.strDir = strDir;
        REQUIRE(quartz::foundation::Logger::instance().start(c));
    }
    ~NewSolAuditCapture() {
        quartz::foundation::Logger::instance().resetForTests();
        QDir(strDir).removeRecursively();
    }
    // 20261024 ZJH 含 strKey 的审计条数
    int count(const QString& strKey) {
        REQUIRE(quartz::foundation::Logger::instance().flush());
        int n = 0;
        for (const QString& s : pMem->snapshot()) {
            if (s.contains(QStringLiteral("audit")) && s.contains(strKey)) ++n;
        }
        return n;
    }
    // 20261024 ZJH 最后一条含 strKey 的审计原文
    QString last(const QString& strKey) {
        REQUIRE(quartz::foundation::Logger::instance().flush());
        QString s;
        for (const QString& l : pMem->snapshot()) {
            if (l.contains(QStringLiteral("audit")) && l.contains(strKey)) s = l;
        }
        return s;
    }
    QString strDir;
    std::shared_ptr<MemorySink> pMem;
};

}   // namespace

// 20261107 ZJH S1（原 P2-a2 newAlignPositions 用例按新口径改写，同样逐行核）：对治具 N 个 Mark = 目标 / 对象挨着、两行一个点、相机按点轮流；单相机管全部点
TEST_CASE("S1 newAlignDef (was P2-a2 newAlignPositions): fixture Marks give target / object pairs, one point per Mark, cameras taken in turn per point; one camera takes every point") {
    const assembly::AssemblyDef def2 = newAlignDef(assembly::AsmAlignMode::Fixture, 2, {QStringLiteral("C2"), QStringLiteral("C3")});   // 20261023 ZJH 两台相机、两个点
    REQUIRE(def2.vecPositions.size() == 6);   // 20261107 ZJH 4 行生产位置 + 两台相机各一个标定点
    const QVector<assembly::AsmPosition>& vecPos4 = def2.vecPositions;
    CHECK(vecPos4[0].strName == QStringLiteral("目标1"));
    CHECK(vecPos4[0].eRole == assembly::AsmRole::Target);
    CHECK(vecPos4[0].nPoint == 1);
    CHECK_FALSE(vecPos4[0].bTargetEvery);                 // 20261107 ZJH 对治具：目标拍一次留着
    CHECK(vecPos4[0].strCamera == QStringLiteral("C2"));
    CHECK(vecPos4[1].strName == QStringLiteral("对象1"));
    CHECK(vecPos4[1].eRole == assembly::AsmRole::Object);
    CHECK(vecPos4[1].strCamera == QStringLiteral("C2"));
    CHECK(vecPos4[2].strName == QStringLiteral("目标2"));
    CHECK(vecPos4[2].nPoint == 2);
    CHECK(vecPos4[2].strCamera == QStringLiteral("C3"));
    CHECK(vecPos4[3].strName == QStringLiteral("对象2"));
    CHECK(vecPos4[4].eRole == assembly::AsmRole::Calib);
    const assembly::AssemblyDef def3 = newAlignDef(assembly::AsmAlignMode::Fixture, 3, {QStringLiteral("C1")});   // 20261023 ZJH 一台相机、三个点
    REQUIRE(def3.vecPositions.size() == 7);
    CHECK(def3.vecPositions[4].strName == QStringLiteral("目标3"));
    CHECK(def3.vecPositions[5].nPoint == 3);
    for (const assembly::AsmPosition& p : def3.vecPositions) CHECK(p.strCamera == QStringLiteral("C1"));   // 20261023 ZJH 一台相机管全部点
    CHECK(def3.sections.bLoop);                           // 20261107 ZJH 对治具：引导对位缺省两段都开
    CHECK(def3.sections.bRecheck);
}

// 20261107 ZJH S1（用户 11-07「单相机双位置时为什么是一个对象一个目标，我的产品上有两个 mark 这样都做不了」）：新建方案按对位方式 + Mark 数建对位行——
// 对基准 + 2 → 两行目标+对象点 1、2（开环、不复检）；对治具 + 2 → 目标1/2（拍一次）+ 对象1/2；对另一件 + 2 → 目标每次拍；单相机全挂它
TEST_CASE("S1 buildNewSolution by align mode: reference / fixture / other with 2 Marks on one camera build the matching position table") {
    const QString strT = QString::number(static_cast<int>(assembly::AsmRole::Target));      // 20261107 ZJH 用途的整数写法
    const QString strO = QString::number(static_cast<int>(assembly::AsmRole::Object));
    const QString strR = QString::number(static_cast<int>(assembly::AsmRole::TargetRef));
    const QVector<QPair<assembly::AsmAlignMode, QString>> vecCases = {
        {assembly::AsmAlignMode::Reference, QStringLiteral("上料1@C1/%1/1/0,上料2@C1/%1/2/0").arg(strR)},
        {assembly::AsmAlignMode::Fixture, QStringLiteral("目标1@C1/%1/1/0,对象1@C1/%2/1/0,目标2@C1/%1/2/0,对象2@C1/%2/2/0").arg(strT, strO)},
        {assembly::AsmAlignMode::Other, QStringLiteral("目标1@C1/%1/1/1,对象1@C1/%2/1/0,目标2@C1/%1/2/1,对象2@C1/%2/2/0").arg(strT, strO)},
    };
    for (const auto& c : vecCases) {
        INFO("mode " << static_cast<int>(c.first));
        NewSolutionSpec spec;                     // 20261107 ZJH 只有一行对位
        spec.strSolution = QStringLiteral("双 Mark");
        spec.strRecipe = QStringLiteral("配方1");
        NewStationRow row;
        row.bAlign = true;
        row.strName = QStringLiteral("对位1");
        row.lstCameras = {QStringLiteral("C1")};   // 20261107 ZJH 单相机
        row.eAlignMode = c.first;
        row.nMarks = 2;
        spec.vecRows << row;
        Solution sol;
        QString strErr;
        REQUIRE_MESSAGE(buildNewSolution(spec, catalog(), &sol, &strErr), strErr.toStdString());
        assembly::AssemblyDef def;
        REQUIRE(assembly::assemblyDefOf(*sol.station(QStringLiteral("对位1")), &def, &strErr));
        QStringList lstRows;   // 20261107 ZJH 生产行
        int nCalib = 0;        // 20261107 ZJH 标定点
        for (const assembly::AsmPosition& p : def.vecPositions) {
            if (p.eRole == assembly::AsmRole::Calib) {
                ++nCalib;
                continue;
            }
            lstRows << QStringLiteral("%1@%2/%3/%4/%5").arg(p.strName, p.strCamera).arg(static_cast<int>(p.eRole)).arg(p.nPoint).arg(p.bTargetEvery ? 1 : 0);
            CHECK(sol.station(p.strStation) != nullptr);   // 20261107 ZJH 每个位置各有自己的位置工位
        }
        CHECK(lstRows.join(QLatin1Char(',')).toStdString() == c.second.toStdString());
        CHECK(nCalib == 1);
        const bool bRef = c.first == assembly::AsmAlignMode::Reference;
        CHECK(def.sections.bLoop == !bRef);       // 20261107 ZJH 对基准 = 上料定位：开环
        CHECK(def.sections.bRecheck == !bRef);    // 20261107 ZJH 不复检
        CHECK(def.strTemplate == assembly::kAsmTemplateGuide);
    }
}

TEST_CASE("P2-a2 dialog defaults: nextFreeName skips taken names; alignment cameras take free catalog cameras first, then new names that clash with nothing") {
    CHECK(nextFreeName(QStringLiteral("工位"), {}) == QStringLiteral("工位1"));
    CHECK(nextFreeName(QStringLiteral("工位"), {QStringLiteral("工位1"), QStringLiteral("工位3")}) == QStringLiteral("工位2"));
    CHECK(nextFreeName(QStringLiteral("Recipe"), {QStringLiteral("recipe1")}) == QStringLiteral("Recipe2"));   // 20261024 ZJH 不分大小写（Windows 文件名不分）
    const QStringList lstKnown = {QStringLiteral("C1"), QStringLiteral("C2"), QStringLiteral("C3")};   // 20261024 ZJH 相机目录
    CHECK(autoAlignCameras(2, lstKnown, {QStringLiteral("C1")}, QStringLiteral("相机")) == QStringList{QStringLiteral("C2"), QStringLiteral("C3")});   // 20261024 ZJH C1 被检测行占了
    // 20261024 ZJH 目录不够：起新名字，避开目录里的与别的行占的
    CHECK(autoAlignCameras(3, lstKnown, {QStringLiteral("C1"), QStringLiteral("相机1")}, QStringLiteral("相机"))
          == QStringList{QStringLiteral("C2"), QStringLiteral("C3"), QStringLiteral("相机2")});
    CHECK(autoAlignCameras(2, {}, {}, QStringLiteral("相机")) == QStringList{QStringLiteral("相机1"), QStringLiteral("相机2")});   // 20261024 ZJH 空目录（开机没方案）
    CHECK(autoAlignCameras(0, lstKnown, {}, QStringLiteral("相机")).isEmpty());
    // 20261024 ZJH 目录里恰好有「相机1」：先分给点 1，新名字不能再起成「相机1」
    CHECK(autoAlignCameras(2, {QStringLiteral("相机1")}, {}, QStringLiteral("相机")) == QStringList{QStringLiteral("相机1"), QStringLiteral("相机2")});
}

// 20261103 ZJH 用户 11-03「我无法配置单工位 4 相机」：检测行按台数补相机
TEST_CASE("11-03 inspection cameras by count: the typed camera leads, free catalog cameras fill up, then new names; typing more than the count keeps them all; taken names are skipped") {
    const QStringList lstKnown = {QStringLiteral("C1"), QStringLiteral("C2"), QStringLiteral("C3")};   // 20261103 ZJH 相机目录
    CHECK(inspectionCamerasOf(QStringLiteral("C2"), 1, lstKnown, {}, QStringLiteral("相机")) == QStringList{QStringLiteral("C2")});   // 20261103 ZJH 一台 = 格里那台
    // 20261103 ZJH 四台：C2 打头，补目录里空着的 C1、C3（C2 不重复），不够起「相机1」
    CHECK(inspectionCamerasOf(QStringLiteral("C2"), 4, lstKnown, {}, QStringLiteral("相机"))
          == (QStringList{QStringLiteral("C2"), QStringLiteral("C1"), QStringLiteral("C3"), QStringLiteral("相机1")}));
    // 20261103 ZJH 别的行占了 C1、相机1：跳过
    CHECK(inspectionCamerasOf(QStringLiteral("C2"), 4, lstKnown, {QStringLiteral("C1"), QStringLiteral("相机1")}, QStringLiteral("相机"))
          == (QStringList{QStringLiteral("C2"), QStringLiteral("C3"), QStringLiteral("相机2"), QStringLiteral("相机3")}));
    // 20261103 ZJH 格里用顿号写了三台、台数 2：按格里的三台
    CHECK(inspectionCamerasOf(QStringLiteral("A、B、C"), 2, lstKnown, {}, QStringLiteral("相机")) == (QStringList{QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("C")}));
    // 20261103 ZJH 格是空的、两台：全补
    CHECK(inspectionCamerasOf(QString(), 2, {}, {}, QStringLiteral("相机")) == (QStringList{QStringLiteral("相机1"), QStringLiteral("相机2")}));
}

// 20261104 ZJH 调机界面重排 P4（设计 docs/superpowers/specs/2026-11-03-quartz-field-layout-design.md §4 P4，原型对照块 14）：检测行的相机小签 → 这一行的相机。
// 写了名字的原样；空着的（空串）起新名字——避开目录、别的行、本行其余的小签与本行先起的；结果与小签一一对应（台数 = 小签个数）
TEST_CASE("P4 slot cameras: named chips stay as they are, empty slots get new names that dodge the catalog, other rows and the row itself, one camera per chip") {
    const QStringList lstKnown = {QStringLiteral("C1"), QStringLiteral("C2"), QStringLiteral("相机1")};   // 20261104 ZJH 相机目录（恰好有一台叫「相机1」）
    // 20261104 ZJH 选了两台：原样两台（台数 = 两个小签）
    CHECK(slotCamerasOf({QStringLiteral("C1"), QStringLiteral(" C2 ")}, lstKnown, {}, QStringLiteral("相机")) == (QStringList{QStringLiteral("C1"), QStringLiteral("C2")}));
    // 20261104 ZJH 一台 + 两个空着：空着的不挑目录里的（那是「先空着」，不是「分一台」），起新名字，避开目录里的「相机1」
    CHECK(slotCamerasOf({QStringLiteral("C1"), QString(), QString()}, lstKnown, {}, QStringLiteral("相机"))
          == (QStringList{QStringLiteral("C1"), QStringLiteral("相机2"), QStringLiteral("相机3")}));
    // 20261104 ZJH 别的行占了「相机2」、本行后面明写了「相机3」：空着的跳过它们
    CHECK(slotCamerasOf({QString(), QStringLiteral("相机3")}, lstKnown, {QStringLiteral("相机2")}, QStringLiteral("相机"))
          == (QStringList{QStringLiteral("相机4"), QStringLiteral("相机3")}));
    // 20261104 ZJH 空目录、全空着：相机1、相机2（同原来空目录时的缺省）
    CHECK(slotCamerasOf({QString(), QString()}, {}, {}, QStringLiteral("相机")) == (QStringList{QStringLiteral("相机1"), QStringLiteral("相机2")}));
    // 20261104 ZJH 一个小签都没有：没有相机（「新建」时 buildNewSolution 拒「至少要一台」；框里最后一台的 × 灰着，走不到这里）
    CHECK(slotCamerasOf({}, lstKnown, {}, QStringLiteral("相机")).isEmpty());
    // 20261104 ZJH 写了名字的跟别的行同名照样原样（两个工位共用一台相机是允许的，触发冲突由 buildNewSolution 整表查）
    CHECK(slotCamerasOf({QStringLiteral("C1")}, lstKnown, {QStringLiteral("C1")}, QStringLiteral("相机")) == QStringList{QStringLiteral("C1")});
    // 20261104 ZJH 建出来同构：两个小签的检测行 = 两台相机、每台一个图像源、第二个读 C2（与原来按台数框建的同一条路）
    NewSolutionSpec spec;   // 20261104 ZJH 一行检测
    spec.strSolution = QStringLiteral("线P4");
    spec.strRecipe = QStringLiteral("配方P4");
    NewStationRow row;
    row.strName = QStringLiteral("工位1");
    row.lstCameras = slotCamerasOf({QStringLiteral("C1"), QStringLiteral("C2"), QString()}, lstKnown, {}, QStringLiteral("相机"));
    spec.vecRows << row;
    QJsonObject oCat;   // 20261104 ZJH 目录：C1 / C2 真相机
    oCat.insert(QStringLiteral("C1"), QJsonObject{{QStringLiteral("brand"), QStringLiteral("Hik")}});
    oCat.insert(QStringLiteral("C2"), QJsonObject{{QStringLiteral("brand"), QStringLiteral("Hik")}});
    Solution sol;
    QString strErr;
    REQUIRE_MESSAGE(buildNewSolution(spec, oCat, &sol, &strErr), strErr.toStdString());
    const StationDef* pSt = sol.station(QStringLiteral("工位1"));
    REQUIRE(pSt);
    CHECK(pSt->lstCameras == (QStringList{QStringLiteral("C1"), QStringLiteral("C2"), QStringLiteral("相机2")}));
    REQUIRE(pSt->flow.nodes.size() == 3);   // 20261104 ZJH 每台一个图像源
    CHECK(pSt->flow.nodes[1].params.value(QStringLiteral("camera")).toString() == QStringLiteral("C2"));
    CHECK(pSt->flow.nodes[2].params.value(QStringLiteral("camera")).toString() == QStringLiteral("相机2"));
    CHECK(sol.cameras.value(QStringLiteral("C2")).toObject().value(QStringLiteral("brand")).toString() == QStringLiteral("Hik"));   // 20261104 ZJH 选的目录相机照抄
    CHECK(sol.cameras.value(QStringLiteral("相机2")).toObject().value(QStringLiteral("brand")).toString() == QStringLiteral("Sim"));   // 20261104 ZJH 空着的先是模拟相机
}

TEST_CASE("P2-a2 buildNewSolution: inspection row + alignment row; used cameras copied from the catalog, unknown ones simulated, unused not copied; clean solution") {
    Solution sol;
    QString strErr;
    REQUIRE_MESSAGE(buildNewSolution(twoRows(), catalog(), &sol, &strErr), strErr.toStdString());
    CHECK(sol.strName == QStringLiteral("外壳检测线"));
    const StationDef* pInsp = sol.station(QStringLiteral("工位1"));
    REQUIRE(pInsp != nullptr);
    CHECK(pInsp->lstCameras == QStringList{QStringLiteral("C1")});
    CHECK_FALSE(isAssemblyStation(*pInsp));
    const StationDef* pAsm = sol.station(QStringLiteral("对位1"));
    REQUIRE(pAsm != nullptr);
    REQUIRE(isAssemblyStation(*pAsm));
    assembly::AssemblyDef def;
    REQUIRE(assembly::assemblyDefOf(*pAsm, &def, &strErr));
    REQUIRE(def.vecPositions.size() == 6);   // 20261026 ZJH P2-f2a：两点四个位置 + 每台相机一个标定点（标定不借产品 Mark）
    CHECK(def.vecPositions[3].strName == QStringLiteral("对象2"));
    CHECK(def.vecPositions[4].eRole == assembly::AsmRole::Calib);
    CHECK(def.vecPositions[5].eRole == assembly::AsmRole::Calib);
    CHECK(def.vecPositions[5].strCamera == QStringLiteral("C3"));
    CHECK(sol.station(def.vecPositions[5].strStation)->extra.value(QStringLiteral("solutionScoped")).toBool());   // 20261026 ZJH 方案级工位
    CHECK(def.vecPositions[3].strCamera == QStringLiteral("C3"));
    for (const assembly::AsmPosition& p : def.vecPositions) CHECK(sol.station(p.strStation) != nullptr);   // 20261023 ZJH 位置工位都建了
    CHECK(sol.cameras.contains(QStringLiteral("C1")));
    CHECK(sol.cameras.contains(QStringLiteral("C2")));
    REQUIRE(sol.cameras.contains(QStringLiteral("C3")));   // 20261023 ZJH 目录里没有：记成模拟相机
    CHECK(sol.cameras.value(QStringLiteral("C3")).toObject().value(QStringLiteral("brand")).toString() == QStringLiteral("Sim"));
    CHECK(sol.cameras.value(QStringLiteral("C1")).toObject().value(QStringLiteral("serial")).toString() == QStringLiteral("S1"));   // 20261023 ZJH 目录里有：原样抄
    CHECK_FALSE(sol.cameras.contains(QStringLiteral("C9")));   // 20261023 ZJH 哪一行都没用到：不抄
    CHECK(def.motion.eKind == assembly::AsmMotionKind::Sim);   // 20261024 ZJH 评审 A-6：运动输出是模拟（新方案没有通道可指）
    CHECK(def.motion.strChannel.isEmpty());
    CHECK_FALSE(sol.isDirty());
}

// 20261102 ZJH P4-2（用户 11-01 现场走查第 2 条）：新建方案框选「图片文件夹 / 单张图片」时，建好的检测工位图像源直接带上来源与路径（不用再进图像源里改）；
// 相机来源照旧（不写这两个键 = 算子缺省相机采集）；对位工位不碰——20261104 ZJH P5-5 改了：对位工位的位置工位也带上（见下一条用例）
TEST_CASE("P4-2 buildNewSolution: the image source choice lands on every inspection image source (source + imageFile); camera leaves the keys unset") {
    NewSolutionSpec spec = twoRows();                                    // 20261102 ZJH 一检测一对位
    spec.vecRows[0].lstCameras = {QStringLiteral("C1"), QStringLiteral("C9")};   // 20261102 ZJH 检测行两台相机：两个图像源
    spec.strImageSource = QStringLiteral("folder");                      // 20261102 ZJH 图片文件夹
    spec.strImageFile = QStringLiteral("D:/样图/外壳");                   // 20261102 ZJH 选好的目录
    Solution sol;   // 20261102 ZJH 搭出来的方案
    QString strErr;   // 20261102 ZJH 拒绝原因
    REQUIRE_MESSAGE(buildNewSolution(spec, catalog(), &sol, &strErr), strErr.toStdString());
    const StationDef* pInsp = sol.station(QStringLiteral("工位1"));   // 20261102 ZJH 检测工位
    REQUIRE(pInsp != nullptr);
    REQUIRE(pInsp->flow.nodes.size() == 2);
    for (const FlowNode& n : pInsp->flow.nodes) {   // 20261102 ZJH 两个图像源都带上
        CHECK(n.strType == QStringLiteral("ImageSource"));
        CHECK(n.params.value(QStringLiteral("source")).toString() == QStringLiteral("folder"));
        CHECK(n.params.value(QStringLiteral("imageFile")).toString() == QStringLiteral("D:/样图/外壳"));
    }
    CHECK(pInsp->flow.nodes[1].params.value(QStringLiteral("camera")).toString() == QStringLiteral("C9"));   // 20261102 ZJH 第二个图像源读哪台照旧
    spec.strImageSource = QStringLiteral("file");                        // 20261102 ZJH 单张图片
    spec.strImageFile = QStringLiteral("D:/样图/1.png");
    REQUIRE_MESSAGE(buildNewSolution(spec, catalog(), &sol, &strErr), strErr.toStdString());
    CHECK(sol.station(QStringLiteral("工位1"))->flow.nodes[0].params.value(QStringLiteral("source")).toString() == QStringLiteral("file"));
    CHECK(sol.station(QStringLiteral("工位1"))->flow.nodes[0].params.value(QStringLiteral("imageFile")).toString() == QStringLiteral("D:/样图/1.png"));
    spec.strImageSource = QStringLiteral("camera");                      // 20261102 ZJH 相机：不写这两个键
    spec.strImageFile = QStringLiteral("D:/样图/1.png");
    REQUIRE_MESSAGE(buildNewSolution(spec, catalog(), &sol, &strErr), strErr.toStdString());
    CHECK_FALSE(sol.station(QStringLiteral("工位1"))->flow.nodes[0].params.contains(QStringLiteral("source")));
    CHECK_FALSE(sol.station(QStringLiteral("工位1"))->flow.nodes[0].params.contains(QStringLiteral("imageFile")));
}

// 20261104 ZJH P5-5（用户 11-04「创建对位工位只能选你写死的文件，没办法像检测一样选自己的文件」）：新建方案框的图像来源对对位行也生效——
// 名下每个位置工位的图像源带上来源与路径；行上自己给了来源（加工位框那一路）用行上的；相机照旧不写
TEST_CASE("P5-5 buildNewSolution: the image source choice also lands on every position station of an align row; a row's own choice wins; camera writes nothing") {
    // 20261104 ZJH 对位1 的每个位置工位：第一个图像源的某个键
    auto fnPosKeys = [](const Solution& sol, const QString& strKey) {
        QStringList lst;
        assembly::AssemblyDef def;
        const StationDef* pAsm = sol.station(QStringLiteral("对位1"));
        if (!pAsm || !assembly::assemblyDefOf(*pAsm, &def, nullptr)) return lst;
        for (const assembly::AsmPosition& p : def.vecPositions) {
            const StationDef* pPos = sol.station(assembly::positionStationOf(QStringLiteral("对位1"), p));
            QString strVal = QStringLiteral("<no station>");
            if (pPos) {
                for (const FlowNode& n : pPos->flow.nodes) {
                    if (n.strType != QLatin1String("ImageSource")) continue;
                    strVal = n.params.contains(strKey) ? n.params.value(strKey).toString() : QStringLiteral("<unset>");
                    break;
                }
            }
            lst << strVal;
        }
        return lst;
    };
    NewSolutionSpec spec = twoRows();                       // 20261104 ZJH 一检测一对位（4 个位置）
    spec.strImageSource = QStringLiteral("folder");         // 20261104 ZJH 框里选图片文件夹
    spec.strImageFile = QStringLiteral("D:/样图/对位");
    Solution sol;
    QString strErr;
    REQUIRE_MESSAGE(buildNewSolution(spec, catalog(), &sol, &strErr), strErr.toStdString());
    const QStringList lstSrc = fnPosKeys(sol, QStringLiteral("source"));
    REQUIRE(lstSrc.size() >= 4);
    CHECK(lstSrc == QStringList(lstSrc.size(), QStringLiteral("folder")));   // 20261104 ZJH 每个位置都读文件夹
    CHECK(fnPosKeys(sol, QStringLiteral("imageFile")) == QStringList(lstSrc.size(), QStringLiteral("D:/样图/对位")));
    CHECK_FALSE(sol.isDirty());                             // 20261104 ZJH 新搭的：照旧不算没存的改动
    spec.vecRows[1].strImageSource = QStringLiteral("file");   // 20261104 ZJH 对位行自己选了单张图片
    spec.vecRows[1].strImageFile = QStringLiteral("D:/样图/1.png");
    REQUIRE_MESSAGE(buildNewSolution(spec, catalog(), &sol, &strErr), strErr.toStdString());
    CHECK(fnPosKeys(sol, QStringLiteral("source")) == QStringList(lstSrc.size(), QStringLiteral("file")));
    CHECK(fnPosKeys(sol, QStringLiteral("imageFile")) == QStringList(lstSrc.size(), QStringLiteral("D:/样图/1.png")));
    CHECK(sol.station(QStringLiteral("工位1"))->flow.nodes[0].params.value(QStringLiteral("source")).toString() == QStringLiteral("folder"));   // 20261104 ZJH 检测行照框里的
    spec.vecRows[1].strImageSource.clear();                 // 20261104 ZJH 行上不选
    spec.strImageSource = QStringLiteral("camera");         // 20261104 ZJH 框里选相机：不写
    REQUIRE_MESSAGE(buildNewSolution(spec, catalog(), &sol, &strErr), strErr.toStdString());
    CHECK(fnPosKeys(sol, QStringLiteral("source")) == QStringList(lstSrc.size(), QStringLiteral("<unset>")));
    spec.vecRows[1].strImageSource = QStringLiteral("films");   // 20261104 ZJH 对位行上不认得的来源：拒，点名第几行与那个值
    CHECK_FALSE(buildNewSolution(spec, catalog(), &sol, &strErr));
    CHECK(strErr.contains(QStringLiteral("films")));
    CHECK(strErr.contains(QStringLiteral("第 2 行")));   // 20261104 ZJH 评审 L9：点名第 2 行（rowWhy 的写法）
}

TEST_CASE("P2-c4 splitCameraNames: one cell takes several cameras separated by the Chinese / English comma, the enumeration comma or semicolon; trimmed, blanks and repeats dropped; a two-camera inspection row builds a station with an image source per camera") {
    CHECK(splitCameraNames(QStringLiteral("C1、C2")) == (QStringList{QStringLiteral("C1"), QStringLiteral("C2")}));
    CHECK(splitCameraNames(QStringLiteral(" C1 , C2，C3;C4；C1、")) == (QStringList{QStringLiteral("C1"), QStringLiteral("C2"), QStringLiteral("C3"), QStringLiteral("C4")}));
    CHECK(splitCameraNames(QStringLiteral("相机 1")) == QStringList{QStringLiteral("相机 1")});   // 20261026 ZJH 名字里的空格不算分隔
    CHECK(splitCameraNames(QString()).isEmpty());
    CHECK(splitCameraNames(QStringLiteral(" Cam,1 "), {QStringLiteral("Cam,1")}) == QStringList{QStringLiteral("Cam,1")});   // 20261026 ZJH 评审 I4：整格正好是目录名：不切
    CHECK(splitCameraNames(QStringLiteral("Cam,1"), {QStringLiteral("C1")}) == (QStringList{QStringLiteral("Cam"), QStringLiteral("1")}));   // 20261026 ZJH 不是目录名：照切
    NewSolutionSpec spec = twoRows();   // 20261026 ZJH 检测行填两台
    spec.vecRows[0].lstCameras = splitCameraNames(QStringLiteral("C1、C9"));
    Solution sol;
    QString strErr;
    REQUIRE_MESSAGE(buildNewSolution(spec, catalog(), &sol, &strErr), strErr.toStdString());
    const StationDef* pInsp = sol.station(QStringLiteral("工位1"));
    REQUIRE(pInsp != nullptr);
    CHECK(pInsp->lstCameras == (QStringList{QStringLiteral("C1"), QStringLiteral("C9")}));
    CHECK(pInsp->flow.nodes.size() == 2);   // 20261026 ZJH 每台一个图像源
    CHECK(sol.cameras.value(QStringLiteral("C9")).toObject().value(QStringLiteral("serial")).toString() == QStringLiteral("S9"));   // 20261026 ZJH 第二台照样从目录抄（不是模拟）
}

// 20261106 ZJH 现场简化 P5（AlignSim 实测：加工位选「拾取」、1 个位置建出来的是上料定位）：只拾取 1 个位置建成拾取工位；引导对位 1 个位置照旧上料定位
TEST_CASE("FieldSimplify P5 newAlignDef: pick with one position builds a pick station; guide with one position stays the feed preset") {
    // 20261107 ZJH S1：1 个位置 = 对基准 1 个 Mark；只拾取不论方式都照拾取建
    const assembly::AssemblyDef pick = newAlignDef(assembly::AsmAlignMode::Reference, 1, {QStringLiteral("相机1")}, QStringLiteral("pick"), QString());
    CHECK(pick.strTemplate == assembly::kAsmTemplatePick);
    bool bPart = false, bRef = false;
    for (const assembly::AsmPosition& p : pick.vecPositions) {
        bPart = bPart || p.eRole == assembly::AsmRole::Part;
        bRef = bRef || p.eRole == assembly::AsmRole::TargetRef;
    }
    CHECK(bPart);
    CHECK_FALSE(bRef);
    const assembly::AssemblyDef feed = newAlignDef(assembly::AsmAlignMode::Reference, 1, {QStringLiteral("相机1")}, QStringLiteral("guide"), QString());
    REQUIRE_FALSE(feed.vecPositions.isEmpty());
    CHECK(feed.vecPositions.first().eRole == assembly::AsmRole::TargetRef);
    // 20261107 ZJH S1：方式只对引导对位类生效——对基准配贴装照上料定位建（引导对位）；对治具配贴装是贴装；只拾取配对治具照拾取建
    const assembly::AssemblyDef refPlace = newAlignDef(assembly::AsmAlignMode::Reference, 2, {QStringLiteral("相机1")}, QStringLiteral("place"), QString());
    CHECK(refPlace.strTemplate == assembly::kAsmTemplateGuide);
    CHECK_FALSE(refPlace.sections.bLoop);
    const assembly::AssemblyDef fixPlace = newAlignDef(assembly::AsmAlignMode::Fixture, 2, {QStringLiteral("相机1")}, QStringLiteral("place"), QString());
    CHECK(fixPlace.strTemplate == assembly::kAsmTemplatePlace);
    const assembly::AssemblyDef fixPick = newAlignDef(assembly::AsmAlignMode::Fixture, 2, {QStringLiteral("相机1"), QStringLiteral("相机2")}, QStringLiteral("pick"), QString());
    CHECK(fixPick.strTemplate == assembly::kAsmTemplatePick);
    CHECK(std::none_of(fixPick.vecPositions.cbegin(), fixPick.vecPositions.cend(),
                       [](const assembly::AsmPosition& p) { return p.eRole == assembly::AsmRole::Target || p.eRole == assembly::AsmRole::Object; }));
    CHECK(newAlignDef(assembly::AsmAlignMode::Custom, 2, {QStringLiteral("相机1")}).vecPositions.isEmpty());   // 20261107 ZJH 自定义不生成（调用方先过行检查）
}

// 20261106 ZJH 现场简化 P5：一次建两个对位工位，第二个的基址错开第一个（命令字与运动输出同一个）
TEST_CASE("FieldSimplify P5 buildNewSolution: two align rows get bases that do not clash") {
    NewSolutionSpec spec;
    spec.strSolution = QStringLiteral("两工位");
    spec.strRecipe = QStringLiteral("配方1");
    for (int i = 0; i < 2; ++i) {
        NewStationRow row;
        row.bAlign = true;
        row.strName = QStringLiteral("对位%1").arg(i + 1);
        row.lstCameras = {QStringLiteral("C%1").arg(i + 1)};
        row.eAlignMode = assembly::AsmAlignMode::Fixture;   // 20261107 ZJH S1 对治具 1 个 Mark（= 原来 2 个位置）
        row.nMarks = 1;
        spec.vecRows << row;
    }
    Solution sol;
    QString strErr;
    REQUIRE_MESSAGE(buildNewSolution(spec, catalog(), &sol, &strErr), strErr.toStdString());
    assembly::AssemblyDef d1, d2;
    REQUIRE(assembly::assemblyDefOf(*sol.station(QStringLiteral("对位1")), &d1, &strErr));
    REQUIRE(assembly::assemblyDefOf(*sol.station(QStringLiteral("对位2")), &d2, &strErr));
    CHECK(d1.plc.nBase == 100);
    CHECK(d1.motion.nBase == 100);
    CHECK(d2.plc.nBase == 200);
    CHECK(d2.motion.nBase == 200);
}

TEST_CASE("P2-a2 buildNewSolution: camera names are trimmed, blanks and repeats dropped") {
    NewSolutionSpec spec = twoRows();
    spec.vecRows[0].lstCameras = {QStringLiteral("  C1 "), QString(), QStringLiteral("C1")};   // 20261024 ZJH 带空白、空名、重复
    Solution sol;
    QString strErr;
    REQUIRE_MESSAGE(buildNewSolution(spec, catalog(), &sol, &strErr), strErr.toStdString());
    CHECK(sol.station(QStringLiteral("工位1"))->lstCameras == QStringList{QStringLiteral("C1")});
    CHECK_FALSE(sol.cameras.contains(QStringLiteral("  C1 ")));
    CHECK_FALSE(sol.cameras.contains(QString()));
}

TEST_CASE("P2-a2 buildNewSolution: refusals name the row") {
    Solution sol;
    QString strErr;
    NewSolutionSpec spec = twoRows();
    SUBCASE("empty solution / recipe name, empty table") {
        spec.strSolution = QStringLiteral("  ");
        CHECK_FALSE(buildNewSolution(spec, catalog(), &sol, &strErr));
        CHECK(strErr.contains(QStringLiteral("方案名")));
        spec = twoRows();
        spec.strRecipe.clear();
        CHECK_FALSE(buildNewSolution(spec, catalog(), &sol, &strErr));
        CHECK(strErr.contains(QStringLiteral("配方名")));
        spec = twoRows();
        spec.vecRows.clear();
        CHECK_FALSE(buildNewSolution(spec, catalog(), &sol, &strErr));
        CHECK(strErr.contains(QStringLiteral("工位表")));
    }
    SUBCASE("solution name that cannot be a file name (review A-3)") {
        // 20261024 ZJH 斜杠能写出 flows 目录、冒号在 Windows 上是备用数据流、设备名打开的是设备
        const QStringList lstBad = {QStringLiteral("../逃出去"), QStringLiteral("a\\b"), QStringLiteral("a:b"), QStringLiteral("线*"), QStringLiteral("a\tb"),
                                    QStringLiteral("CON"), QStringLiteral("nul"), QStringLiteral("Com3.线"), QStringLiteral("LPT1")};
        for (const QString& strBad : lstBad) {   // 20261024 ZJH 逐个
            spec.strSolution = strBad;
            INFO(strBad.toStdString());
            CHECK_FALSE(buildNewSolution(spec, catalog(), &sol, &strErr));
            CHECK(strErr.contains(QStringLiteral("当不了文件名")));
        }
        spec.strSolution = QStringLiteral("CONSOLE 线.v2");   // 20261024 ZJH 只是以设备名开头、带点：可以
        CHECK_MESSAGE(buildNewSolution(spec, catalog(), &sol, &strErr), strErr.toStdString());
    }
    SUBCASE("duplicate station name in row 2") {
        spec.vecRows[1].strName = QStringLiteral("工位1");
        CHECK_FALSE(buildNewSolution(spec, catalog(), &sol, &strErr));
        CHECK(strErr.contains(QStringLiteral("第 2 行")));
    }
    // 20261107 ZJH S1（原评审 A-1「拍照位置数只收 1 或 2–16 的偶数」按新口径改写）：对位方式要选一种、Mark 数在 1–这种方式的上限；两头都收
    SUBCASE("alignment row: the Mark count must be 1 to the mode's maximum and custom is refused (was review A-1)") {
        for (const assembly::AsmAlignMode eMode : {assembly::AsmAlignMode::Reference, assembly::AsmAlignMode::Fixture, assembly::AsmAlignMode::Other}) {
            const int nMax = assembly::asmAlignMaxMarks(eMode);   // 20261107 ZJH 这种方式的上限
            spec.vecRows[1].eAlignMode = eMode;
            for (const int nBad : {-1, 0, nMax + 1}) {            // 20261107 ZJH 越界
                spec.vecRows[1].nMarks = nBad;
                INFO("mode " << static_cast<int>(eMode) << " bad " << nBad);
                CHECK_FALSE(buildNewSolution(spec, catalog(), &sol, &strErr));
                CHECK(strErr.contains(QStringLiteral("第 2 行")));
                CHECK(strErr.contains(QStringLiteral("Mark 数")));
                CHECK(strErr.contains(QString::number(nMax)));    // 20261107 ZJH 说上限
            }
            for (const int nGood : {1, 2, nMax}) {                // 20261107 ZJH 两头都收
                spec.vecRows[1].nMarks = nGood;
                INFO("mode " << static_cast<int>(eMode) << " good " << nGood);
                Solution solGood;
                REQUIRE_MESSAGE(buildNewSolution(spec, catalog(), &solGood, &strErr), strErr.toStdString());
                assembly::AssemblyDef def;
                REQUIRE(assembly::assemblyDefOf(*solGood.station(QStringLiteral("对位1")), &def, &strErr));
                // 20261026 ZJH P2-f2a：生产位置照方式与 Mark 数，另外用到的每台相机补一个标定点（表满 16 个不补；对位行两台相机按点轮流）
                const auto nCalib = std::count_if(def.vecPositions.cbegin(), def.vecPositions.cend(), [](const assembly::AsmPosition& p) { return p.eRole == assembly::AsmRole::Calib; });
                const int nProd = nGood * (eMode == assembly::AsmAlignMode::Reference ? 1 : 2);   // 20261107 ZJH 对基准一个 Mark 一行，另两种两行
                CHECK(def.vecPositions.size() - nCalib == nProd);
                CHECK(nCalib == (nProd >= 16 ? 0 : std::min(nGood, 2)));
                const assembly::AsmAlignLayout lay = assembly::asmAlignLayoutOf(def.vecPositions);   // 20261107 ZJH 认回同一种
                CHECK(lay.eMode == eMode);
                CHECK(lay.nMarks == nGood);
            }
        }
        spec.vecRows[1].eAlignMode = assembly::AsmAlignMode::Custom;   // 20261107 ZJH 自定义：拒、说要选一种
        spec.vecRows[1].nMarks = 2;
        CHECK_FALSE(buildNewSolution(spec, catalog(), &sol, &strErr));
        CHECK(strErr.contains(QStringLiteral("第 2 行")));
        CHECK(strErr.contains(QStringLiteral("对位方式")));
    }
    SUBCASE("every row needs a camera, blanks do not count (review A-5)") {
        spec.vecRows[1].lstCameras.clear();   // 20261024 ZJH 对位行没相机
        CHECK_FALSE(buildNewSolution(spec, catalog(), &sol, &strErr));
        CHECK(strErr.contains(QStringLiteral("第 2 行")));
        CHECK(strErr.contains(QStringLiteral("相机")));
        spec = twoRows();
        spec.vecRows[0].lstCameras.clear();   // 20261024 ZJH 检测行没相机
        CHECK_FALSE(buildNewSolution(spec, catalog(), &sol, &strErr));
        CHECK(strErr.contains(QStringLiteral("第 1 行")));
        spec = twoRows();
        spec.vecRows[0].lstCameras = {QStringLiteral("  ")};   // 20261024 ZJH 只有空白
        CHECK_FALSE(buildNewSolution(spec, catalog(), &sol, &strErr));
        CHECK(strErr.contains(QStringLiteral("第 1 行")));
    }
}

TEST_CASE("P2-a2 buildNewSolution: a camera shared by an inspection row and an alignment row is refused whatever the row order (review A-5)") {
    Solution sol;
    QString strErr;
    NewSolutionSpec spec = twoRows();
    spec.vecRows[0].lstCameras = {QStringLiteral("C2")};   // 20261024 ZJH 检测行（连续采集）也用 C2——对位的位置工位是软触发
    SUBCASE("inspection row first") {
        CHECK_FALSE(buildNewSolution(spec, catalog(), &sol, &strErr));
        CHECK(strErr.contains(QStringLiteral("C2")));
    }
    SUBCASE("alignment row first") {
        std::swap(spec.vecRows[0], spec.vecRows[1]);
        CHECK_FALSE(buildNewSolution(spec, catalog(), &sol, &strErr));
        CHECK(strErr.contains(QStringLiteral("C2")));
    }
}

TEST_CASE("P2-a2 audit: trial builds leave nothing; one entry once both files are on disk (review A-2)") {
    NewSolAuditCapture audit;
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    Solution sol;
    QString strErr;
    NewSolutionSpec specBad = twoRows();
    NewStationRow rowBad;                       // 20261024 ZJH 第 3 行重名：前两行已搭进副本才拒
    rowBad.strName = QStringLiteral("工位1");
    rowBad.lstCameras = {QStringLiteral("C1")};
    specBad.vecRows << rowBad;
    CHECK_FALSE(buildNewSolution(specBad, catalog(), &sol, &strErr));
    REQUIRE(buildNewSolution(twoRows(), catalog(), &sol, &strErr));
    CHECK(audit.count(QStringLiteral("新建工位/")) == 0);       // 20261024 ZJH addStation 的
    CHECK(audit.count(QStringLiteral("新建装配工位/")) == 0);   // 20261024 ZJH createAssemblyStation 的
    CHECK(audit.count(QStringLiteral("拍照位置表/")) == 0);     // 20261024 ZJH applyPositionTable 的
    CHECK(audit.count(QStringLiteral("新建方案/")) == 0);       // 20261024 ZJH 还没落盘
    QString strPath;
    REQUIRE_MESSAGE(writeNewSolution(sol, tmp.path(), QStringLiteral("φ8 小件"), &strPath, &strErr), strErr.toStdString());
    CHECK(audit.count(QStringLiteral("新建方案/外壳检测线")) == 1);
    const QString strLine = audit.last(QStringLiteral("新建方案/外壳检测线"));   // 20261024 ZJH 改后一栏：配方与顶层工位
    CHECK(strLine.contains(QStringLiteral("φ8 小件")));
    CHECK(strLine.contains(QStringLiteral("工位1（检测）")));
    CHECK(strLine.contains(QStringLiteral("对位1（对位）")));
    CHECK_FALSE(strLine.contains(QStringLiteral("目标1")));   // 20261024 ZJH 位置工位不列
    CHECK_FALSE(writeNewSolution(sol, tmp.path(), QStringLiteral("另一份"), &strPath, &strErr));   // 20261024 ZJH 重名拒：不再记
    CHECK(audit.count(QStringLiteral("新建方案/")) == 1);
}

TEST_CASE("P2-a2 ScopedAuditMute: mutes this thread only, nests, and lifts on scope exit") {
    NewSolAuditCapture audit;
    {
        foundation::ScopedAuditMute mute;   // 20261024 ZJH 外层
        foundation::Audit::record(QStringLiteral("P2A2MUTE/主线程"), QStringLiteral("a"), QStringLiteral("b"));
        foundation::Audit::recordAs(QStringLiteral("某人"), QStringLiteral("P2A2MUTE/主线程as"), QStringLiteral("a"), QStringLiteral("b"));
        std::thread t([] { foundation::Audit::record(QStringLiteral("P2A2MUTE/别的线程"), QStringLiteral("a"), QStringLiteral("b")); });   // 20261024 ZJH 别的线程同一时刻
        t.join();
        {
            foundation::ScopedAuditMute muteInner;   // 20261024 ZJH 嵌套：出内层仍暂停
        }
        foundation::Audit::record(QStringLiteral("P2A2MUTE/内层出来"), QStringLiteral("a"), QStringLiteral("b"));
    }
    foundation::Audit::record(QStringLiteral("P2A2MUTE/恢复"), QStringLiteral("a"), QStringLiteral("b"));
    CHECK(audit.count(QStringLiteral("P2A2MUTE/主线程")) == 0);
    CHECK(audit.count(QStringLiteral("P2A2MUTE/别的线程")) == 1);
    CHECK(audit.count(QStringLiteral("P2A2MUTE/内层出来")) == 0);
    CHECK(audit.count(QStringLiteral("P2A2MUTE/恢复")) == 1);
}

TEST_CASE("P2-a2 writeNewSolution: flow + recipe files only (two-level format); composes back to the same stations with every node set; rescan pins a recipe number in the file") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    Solution sol;
    QString strErr;
    REQUIRE(buildNewSolution(twoRows(), catalog(), &sol, &strErr));
    QString strRecipePath;
    REQUIRE_MESSAGE(writeNewSolution(sol, tmp.path(), QStringLiteral("φ8 小件"), &strRecipePath, &strErr), strErr.toStdString());
    const QString strFlowPath = flowDirOf(tmp.path()) + QLatin1Char('/') + RecipeDoc::flowFileName(QStringLiteral("外壳检测线"));
    REQUIRE(QFileInfo::exists(strFlowPath));
    CHECK(QFileInfo(strRecipePath).fileName() == QStringLiteral("φ8_小件.recipe.json"));
    CHECK(QFileInfo(strRecipePath).absolutePath() == QDir(tmp.path()).absolutePath());   // 20261023 ZJH 落在 recipes/ 顶层
    CHECK(QDir(tmp.path()).entryList(QDir::Files) == QStringList{QStringLiteral("φ8_小件.recipe.json")});   // 20261024 ZJH 顶层只有配方（没有老的单文件方案）
    const QJsonObject oFlow = readJson(strFlowPath);   // 20261024 ZJH 流程文件
    CHECK(oFlow.value(QStringLiteral("name")).toString() == QStringLiteral("外壳检测线"));
    CHECK_FALSE(oFlow.contains(QStringLiteral("flow")));       // 20261024 ZJH 流程不记挂在哪条流程上
    CHECK_FALSE(oFlow.contains(QStringLiteral("recipeNo")));   // 20261024 ZJH 型号是配方的
    CHECK(oFlow.value(QStringLiteral("version")).toInt() == kConnInFlowVersion);   // 20261024 ZJH P2-a5：流程至少写 3（走 flowDocOf），认到 2 的旧程序拒开
    const QJsonObject oRecipe = readJson(strRecipePath);   // 20261024 ZJH 配方文件
    CHECK(oRecipe.value(QStringLiteral("flow")).toString() == QStringLiteral("外壳检测线"));
    CHECK(oRecipe.value(QStringLiteral("assetDir")).toString() == QStringLiteral("assets/φ8_小件"));
    Solution back;
    REQUIRE_MESSAGE(loadSolutionFile(strRecipePath, flowDirOf(tmp.path()), newSolReg(), &back, &strErr), strErr.toStdString());
    QStringList lstA, lstB;   // 20261023 ZJH 工位名一致
    for (const StationDef& d : sol.stations) lstA << d.strName;
    for (const StationDef& d : back.stations) lstB << d.strName;
    CHECK(lstA == lstB);
    CHECK(back.strName == QStringLiteral("φ8 小件"));   // 20261023 ZJH 合成产物的名字是配方名
    CHECK(flowNameOf(back) == QStringLiteral("外壳检测线"));
    CHECK(recipeUnsetNodes(back).isEmpty());   // 20261024 ZJH 全部节点的参数都在配方里（没有「本配方尚未设定」）
    Solution dummy;
    RecipeManager mgr(dummy, QString());
    mgr.rescan(tmp.path());
    bool bFound = false;   // 20261023 ZJH 方案库里有这份、号写死了
    for (const RecipeInfo& r : mgr.recipes()) {
        if (QFileInfo(r.strPath) != QFileInfo(strRecipePath)) continue;   // 20261024 ZJH 别的配方
        bFound = true;
        CHECK(r.nRecipeNo > 0);
        CHECK(readJson(strRecipePath).value(QStringLiteral("recipeNo")).toInt() == r.nRecipeNo);   // 20261024 ZJH 号写进了文件
    }
    CHECK(bFound);
}

TEST_CASE("P2-a2 writeNewSolution: never overwrites an existing flow or recipe, and leaves no half pair behind") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    Solution sol;
    QString strErr, strPath;
    REQUIRE(buildNewSolution(twoRows(), catalog(), &sol, &strErr));
    const QString strFlowPath = flowDirOf(tmp.path()) + QLatin1Char('/') + RecipeDoc::flowFileName(QStringLiteral("外壳检测线"));
    SUBCASE("same solution name again: refused, the existing flow untouched") {
        REQUIRE(writeNewSolution(sol, tmp.path(), QStringLiteral("φ8 小件"), &strPath, &strErr));
        QFile f(strFlowPath);
        REQUIRE(f.open(QIODevice::ReadOnly));
        const QByteArray baBefore = f.readAll();
        f.close();
        CHECK_FALSE(writeNewSolution(sol, tmp.path(), QStringLiteral("别的配方"), &strPath, &strErr));
        CHECK(strErr.contains(QStringLiteral("外壳检测线")));
        REQUIRE(f.open(QIODevice::ReadOnly));
        CHECK(f.readAll() == baBefore);
        CHECK_FALSE(QFileInfo::exists(tmp.path() + QStringLiteral("/别的配方.recipe.json")));
    }
    SUBCASE("recipe name taken by another solution's recipe: refused before the flow is written") {
        QFile f(tmp.path() + QStringLiteral("/φ8_小件.recipe.json"));
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write("{}");
        f.close();
        CHECK_FALSE(writeNewSolution(sol, tmp.path(), QStringLiteral("φ8 小件"), &strPath, &strErr));
        CHECK(strErr.contains(QStringLiteral("φ8 小件")));
        CHECK_FALSE(QFileInfo::exists(strFlowPath));
    }
    SUBCASE("recipe write fails after the flow is written: the flow file is removed again (review A-7)") {
        NewSolAuditCapture audit;
        const RecipeSaveFn fnFail = [](const RecipeDoc&, const QString&, QString* pErr) {   // 20261024 ZJH 造「配方写不成」
            if (pErr) *pErr = QStringLiteral("磁盘满");
            return false;
        };
        CHECK_FALSE(writeNewSolutionWith(sol, tmp.path(), QStringLiteral("φ8 小件"), fnFail, &strPath, &strErr));
        CHECK(strErr.contains(QStringLiteral("磁盘满")));
        CHECK_FALSE(QFileInfo::exists(strFlowPath));                                          // 20261024 ZJH 流程删回去了
        CHECK_FALSE(QFileInfo::exists(tmp.path() + QStringLiteral("/φ8_小件.recipe.json")));   // 20261024 ZJH 配方也没有
        CHECK(audit.count(QStringLiteral("新建方案/")) == 0);                                  // 20261024 ZJH 没成：不记
        REQUIRE_MESSAGE(writeNewSolution(sol, tmp.path(), QStringLiteral("φ8 小件"), &strPath, &strErr), strErr.toStdString());   // 20261024 ZJH 回滚干净：再来一次能成
    }
    SUBCASE("recipe directory empty or missing: refused, nothing written (review A-4)") {
        CHECK_FALSE(writeNewSolution(sol, QString(), QStringLiteral("φ8 小件"), &strPath, &strErr));
        CHECK(strErr.contains(QStringLiteral("配方目录")));
        const QString strMissing = tmp.path() + QStringLiteral("/没有这个目录");
        CHECK_FALSE(writeNewSolution(sol, strMissing, QStringLiteral("φ8 小件"), &strPath, &strErr));
        CHECK(strErr.contains(QStringLiteral("配方目录")));
        CHECK_FALSE(QFileInfo::exists(strMissing));   // 20261024 ZJH 没替它建
    }
    SUBCASE("a composed solution (its identity in extra flow / recipeNo): the flow file is named by the flow and carries neither key") {
        sol.strName = QStringLiteral("某配方");                            // 20261024 ZJH 合成产物的 name 是配方名
        sol.extra.insert(QStringLiteral("flow"), QStringLiteral("另一条线"));   // 20261024 ZJH 身份在 extra 里
        sol.extra.insert(QStringLiteral("recipeNo"), 7);
        REQUIRE_MESSAGE(writeNewSolution(sol, tmp.path(), QStringLiteral("φ8 小件"), &strPath, &strErr), strErr.toStdString());
        const QJsonObject oFlow = readJson(flowDirOf(tmp.path()) + QLatin1Char('/') + RecipeDoc::flowFileName(QStringLiteral("另一条线")));
        CHECK(oFlow.value(QStringLiteral("name")).toString() == QStringLiteral("另一条线"));
        CHECK_FALSE(oFlow.contains(QStringLiteral("flow")));
        CHECK_FALSE(oFlow.contains(QStringLiteral("recipeNo")));
        CHECK(readJson(strPath).value(QStringLiteral("flow")).toString() == QStringLiteral("另一条线"));   // 20261024 ZJH 配方指着这条流程
    }
    SUBCASE("a solution whose name cannot be a file name is refused even if built elsewhere (review A-3)") {
        sol.strName = QStringLiteral("../逃出去");   // 20261024 ZJH 不经 buildNewSolution 的方案
        CHECK_FALSE(writeNewSolution(sol, tmp.path(), QStringLiteral("φ8 小件"), &strPath, &strErr));
        CHECK(strErr.contains(QStringLiteral("当不了文件名")));
        CHECK_FALSE(QFileInfo::exists(tmp.path() + QStringLiteral("/逃出去.flow.json")));
        CHECK_FALSE(QFileInfo::exists(tmp.path() + QStringLiteral("/φ8_小件.recipe.json")));
    }
}

// 20261026 ZJH P2-g4：对位行 1 个位置 = 上料定位——一行目标+对象（第一台相机、点 1）+ 那台相机的标定点，开环、不复检
TEST_CASE("P2-g4 newAlignDef: one position is the feed preset - one target+object row plus the camera's calibration point, loop and recheck off") {
    const assembly::AssemblyDef def = newAlignDef(assembly::AsmAlignMode::Reference, 1, {QStringLiteral("C1"), QStringLiteral("C2")});   // 20261107 ZJH S1 对基准 1 个 Mark = 原来 1 个位置
    REQUIRE(def.vecPositions.size() == 2);
    CHECK(def.vecPositions.at(0).eRole == assembly::AsmRole::TargetRef);
    CHECK(def.vecPositions.at(0).strName == QStringLiteral("上料1"));
    CHECK(def.vecPositions.at(0).strCamera == QStringLiteral("C1"));
    CHECK(def.vecPositions.at(1).eRole == assembly::AsmRole::Calib);
    CHECK_FALSE(def.sections.bLoop);
    CHECK_FALSE(def.sections.bRecheck);
    CHECK(def.bObjectOnce);
}
