// 20260914 ZJH M1-T2（D4）：换型的编排与**回滚**。
//
// 为什么这一层非测不可：回滚只在出错时才走，靠手工操作几乎撞不到（要恰好准备一份装配得起来却启动不了的
// 方案）。而它出错的后果是最坏的那一档——产线停着、方案半旧不新、界面上却只有一句"换型失败"。
// 把装配器那三件事做成注入的回调之后，这些局面在测试里三行就能造出来。
//
// 本文件只依赖 QtCore + vision，测试进程只有 QCoreApplication 也能跑（20261028 ZJH P3-b2：另引 RecipeManagerPage.h 只为配方行图标名那个纯函数，不建控件）。
#include <doctest/doctest.h>
#include "IconNames.h"         // 20261028 ZJH P3-b2 评审
#include "RecipeManagerPage.h"  // 20261028 ZJH P3-b2 评审：recipeRowIconName

#include "RecipeManager.h"
#include <QCoreApplication>
#include "ToolRegistry.h"
#include "PluginHost.h"
#include <QDir>
#include "RecipeDoc.h"
#include "RetiredTools.h"   // 20261103 ZJH 现场副本里的位置修正先摘掉再比
#include "FileFormat.h"   // 20260927 ZJH ②-V1
#include <QFileInfo>
#include <QJsonObject>
#include <QJsonDocument>

#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QMutex>
#include <QUuid>
#include "Logger.h"   // 20261015 ZJH Q13b：把审计接到内存里核
#include "ToolRegistry.h"   // 20261025 ZJH P2-b2b：replaceFlow 要一份注册表（空的就行：空流程）
#include "FlowGroups.h"     // 20261029 ZJH 全仓审核 A2-6：群组不同也算拓扑不同

#include <memory>

#ifdef _WIN32
#include <windows.h>   // 20261029 ZJH 审核 P3c：不共享地独占打开一份资产（造「源在、拷不了」）；NOMINMAX / WIN32_LEAN_AND_MEAN 由顶层 CMake 全局定义
#include <aclapi.h>    // 20261031 ZJH 审核 P3e：给方案目录加「不许建文件」的拒绝项（造「配方文件写不下」）
#include <string>      // 20261031 ZJH 审核 P3e：目录的本机路径（宽字符）
#endif

using namespace quartz::vision;

namespace {

// 20260914 ZJH 写一份**能装得起来**的最小方案：一个工位、一个模板节点。用 Solution::makeDefault()
// 改名再存，而不是手拼 JSON——手拼的一旦与 Solution 的结构要求对不上，测到的就变成"我 JSON 写错了"
void writeSolution(const QString& strPath, const QString& strName, int nRecipeNo) {
    Solution sol = Solution::makeDefault();
    sol.strName = strName;
    QJsonObject obj = sol.toJson();
    if (nRecipeNo > 0) obj.insert(QStringLiteral("recipeNo"), nRecipeNo);
    QFile f(strPath);
    REQUIRE(f.open(QIODevice::WriteOnly));
    f.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
    f.close();
}

// 20260914 ZJH 假装配器：记录被调了几次、按开关决定成败。三件事各有各的开关，
// 因为"停不下来""装不起来""起不来"三种失败要走的路完全不同
struct FakeAssembler {
    int nStop = 0, nBuild = 0, nStart = 0;
    bool bStopOk = true, bBuildOk = true, bStartOk = true;
    // 20260914 ZJH 让**第 N 次**（1 起）build/start 失败，其余放行。换型路径上 build 会被调两次
    // （一次给新方案、一次给回滚），要能单独让其中一次失败才测得出"回滚本身是成功的"。
    // 最初写成"第 N 次**之后**都失败"，结果两次一起失败，测到的变成了"回滚也失败"那一档——
    // 用例当场红给我看了，这里记一笔：这种开关的语义要精确到"哪一次"，不能是"从哪次起"
    int nBuildFailOnCall = -1, nStartFailOnCall = -1;

    void install(RecipeManager& mgr) {
        mgr.setAssembler(
            [this](QString* pErr) {
                ++nStop;
                if (!bStopOk) { if (pErr) *pErr = QStringLiteral("工位卡住"); return false; }
                return true;
            },
            [this](QString* pErr) {
                ++nBuild;
                const bool bFail = !bBuildOk || (nBuild == nBuildFailOnCall);
                if (bFail) { if (pErr) *pErr = QStringLiteral("装配器拒绝"); return false; }
                return true;
            },
            [this](QString* pErr) {
                ++nStart;
                const bool bFail = !bStartOk || (nStart == nStartFailOnCall);
                if (bFail) { if (pErr) *pErr = QStringLiteral("相机打不开"); return false; }
                return true;
            });
    }
};

}   // namespace

TEST_CASE("RecipeManager: 正常换型——停机、装配、启动各一次，发出 recipeChanged") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    writeSolution(dir.path() + QStringLiteral("/a.json"), QStringLiteral("甲方案"), 1);
    writeSolution(dir.path() + QStringLiteral("/b.json"), QStringLiteral("乙方案"), 2);

    Solution live = Solution::makeDefault();
    live.strName = QStringLiteral("甲方案");
    RecipeManager mgr(live, dir.path() + QStringLiteral("/a.json"));
    FakeAssembler fake;
    fake.install(mgr);
    mgr.rescan(dir.path());
    REQUIRE(mgr.recipes().size() == 2);
    CHECK(mgr.currentRecipeNo() == 1);

    QSignalSpy spyChanged(&mgr, &RecipeManager::recipeChanged);
    QSignalSpy spyBusy(&mgr, &RecipeManager::switching);

    QString strErr;
    REQUIRE(mgr.switchTo(2, &strErr));
    CHECK(strErr.isEmpty());
    CHECK(live.strName == QStringLiteral("乙方案"));   // 活的那份真的被换了
    CHECK(mgr.currentRecipeNo() == 2);
    CHECK(fake.nStop == 1);
    CHECK(fake.nBuild == 1);     // 20260914 ZJH 只装配一次——成功路径不该有回滚那一次
    CHECK(fake.nStart == 1);
    REQUIRE(spyChanged.count() == 1);
    // 20260914 ZJH 忙态必须**成对**：进一次出一次。少了出的那一次，界面会永远灰着
    REQUIRE(spyBusy.count() == 2);
    CHECK(spyBusy.at(0).at(0).toBool());
    CHECK_FALSE(spyBusy.at(1).at(0).toBool());
}

// 20261025 ZJH P2-b2b：换型（含失败回滚）换的是方案的内容，回调留着——原来整对象 move 赋值把回调换成空的，
// 组合根只在开机挂过一次的「流程变了」从第一次换型起就没了（编辑器改流程，运行画面与节点设置窗不再收到）
TEST_CASE("P2-b2b RecipeManager: switching and rolling back keep the solution's callbacks (flow changed, parameters)") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    writeSolution(dir.path() + QStringLiteral("/a.json"), QStringLiteral("甲方案"), 1);
    writeSolution(dir.path() + QStringLiteral("/b.json"), QStringLiteral("乙方案"), 2);
    Solution live = Solution::makeDefault();
    live.strName = QStringLiteral("甲方案");
    int nFlow = 0;     // 20261025 ZJH 「流程变了」收到几次
    int nParams = 0;   // 20261025 ZJH 批量参数回调收到几次
    live.setFlowChanged([&nFlow](const QString&) { ++nFlow; });
    live.setParamsChanged([&nParams](const QString&, const QString&, const QVariantMap&) { ++nParams; });
    RecipeManager mgr(live, dir.path() + QStringLiteral("/a.json"));
    FakeAssembler fake;
    fake.install(mgr);
    mgr.rescan(dir.path());
    // 20261025 ZJH 两个回调都还在吗：套一步只差参数的快照（批量参数）、给最后一个工位换一份空流程（流程变了）
    int nPoke = 0;
    const auto fnPoke = [&live, &nPoke] {
        REQUIRE_FALSE(live.stations.isEmpty());
        REQUIRE_FALSE(live.stations[0].flow.nodes.isEmpty());
        Solution to = live;
        to.stations[0].flow.nodes[0].params.set(QStringLiteral("undoPoke"), ++nPoke);
        bool bStructural = true;
        QString strErr;
        REQUIRE(live.applySnapshotStep(live.toJson(), to.toJson(), &bStructural, &strErr));
        CHECK_FALSE(bStructural);
        ToolRegistry reg;
        REQUIRE_MESSAGE(live.replaceFlow(live.stations.last().strName, Flow{}, reg, &strErr), strErr.toStdString());
    };
    QString strErr;
    // 20261025 ZJH ① 装配失败、回滚到内存里那份：回调照样在
    fake.nBuildFailOnCall = 1;
    CHECK_FALSE(mgr.switchTo(2, &strErr));
    CHECK(live.strName == QStringLiteral("甲方案"));
    fnPoke();
    CHECK(nParams == 1);
    CHECK(nFlow == 1);
    // 20261025 ZJH ② 换成了（从盘上读进来的那份）：回调照样在
    REQUIRE(mgr.switchTo(2, &strErr));
    CHECK(live.strName == QStringLiteral("乙方案"));
    fnPoke();
    CHECK(nParams == 2);
    CHECK(nFlow == 2);
}

TEST_CASE("P2-b2b RecipeManager: the per-key parameter callback survives a switch too (when no batch callback is set)") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    writeSolution(dir.path() + QStringLiteral("/a.json"), QStringLiteral("甲方案"), 1);
    writeSolution(dir.path() + QStringLiteral("/b.json"), QStringLiteral("乙方案"), 2);
    Solution live = Solution::makeDefault();
    live.strName = QStringLiteral("甲方案");
    int nParam = 0;   // 20261025 ZJH 逐键回调收到几次
    live.setParamChanged([&nParam](const QString&, const QString&, const QString&, const QVariant&) { ++nParam; });
    RecipeManager mgr(live, dir.path() + QStringLiteral("/a.json"));
    FakeAssembler fake;
    fake.install(mgr);
    mgr.rescan(dir.path());
    QString strErr;
    REQUIRE(mgr.switchTo(2, &strErr));
    REQUIRE_FALSE(live.stations.isEmpty());
    REQUIRE_FALSE(live.stations[0].flow.nodes.isEmpty());
    Solution to = live;
    to.stations[0].flow.nodes[0].params.set(QStringLiteral("undoPoke"), 1);
    bool bStructural = true;
    REQUIRE(live.applySnapshotStep(live.toJson(), to.toJson(), &bStructural, &strErr));
    CHECK(nParam == 1);
}

TEST_CASE("RecipeManager: 坏 JSON——不换、不停线（先读后停）、忙态照样收尾") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    writeSolution(dir.path() + QStringLiteral("/a.json"), QStringLiteral("甲方案"), 1);
    {
        QFile f(dir.path() + QStringLiteral("/b.json"));
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write(R"({"name":"坏方案","recipeNo":2,})");   // 多一个逗号
        f.close();
    }

    Solution live = Solution::makeDefault();
    live.strName = QStringLiteral("甲方案");
    RecipeManager mgr(live, dir.path() + QStringLiteral("/a.json"));
    FakeAssembler fake;
    fake.install(mgr);
    mgr.rescan(dir.path());
    // 20260914 ZJH 坏方案根本进不了方案库（RecipeCatalog 那层就把它挡在外面并报了原因），
    // 所以这里只有一条；换型请求会在"没有这个号"就地失败，**一个字都不动**
    REQUIRE(mgr.recipes().size() == 1);
    CHECK(mgr.scanErrors().size() == 1);

    QSignalSpy spyBusy(&mgr, &RecipeManager::switching);
    QString strErr;
    CHECK_FALSE(mgr.switchTo(2, &strErr));
    CHECK(strErr.contains(QStringLiteral("没有 2 号配方")));   // 20261102 ZJH 第 1 刀 P1d：换的是配方
    CHECK(live.strName == QStringLiteral("甲方案"));   // 活的那份没被碰
    // 20260914 ZJH 这条路径**连停机都不该发生**：号都不存在，没有任何理由去动产线。
    // 这是给 PLC 送来一个不存在的型号留的——机器绝不能"猜一个最接近的"或退到第一份配方开跑
    CHECK(fake.nStop == 0);
    CHECK(spyBusy.count() == 0);   // 忙态也不该闪一下

    // 20260914 ZJH 直接按路径打开那份坏方案：这条才走到"读不了"那一支
    QString strErr2;
    CHECK_FALSE(mgr.openPath(dir.path() + QStringLiteral("/b.json"), &strErr2));
    CHECK(strErr2.contains(QStringLiteral("读不了")));
    CHECK(live.strName == QStringLiteral("甲方案"));   // 半成品没有落到活的那份上
    // 20261015 ZJH Q13b-T2（先读后停）：读不进就**根本不停线**——原来先停、读不进再回滚起来（白停一次）
    CHECK(fake.nStop == 0);
    CHECK(fake.nBuild == 0);
    CHECK(fake.nStart == 0);
    CHECK(strErr2.contains(QStringLiteral("产线没停")));
    CHECK(mgr.lastSwitchFailure() == RecipeManager::SwitchFailure::Load);
}

TEST_CASE("RecipeManager: 停不下来就中止，绝不往下换") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    writeSolution(dir.path() + QStringLiteral("/a.json"), QStringLiteral("甲方案"), 1);
    writeSolution(dir.path() + QStringLiteral("/b.json"), QStringLiteral("乙方案"), 2);

    Solution live = Solution::makeDefault();
    live.strName = QStringLiteral("甲方案");
    RecipeManager mgr(live, dir.path() + QStringLiteral("/a.json"));
    FakeAssembler fake;
    fake.bStopOk = false;
    fake.install(mgr);
    mgr.rescan(dir.path());

    QString strErr;
    CHECK_FALSE(mgr.switchTo(2, &strErr));
    CHECK(strErr.contains(QStringLiteral("停机失败")));
    // 20260914 ZJH 旧流程还在跑，新方案的参数灌进去就是两不像：界面显示新方案，实际在测旧的。
    // 所以停不下来时一个字都不能改，也不需要回滚（什么都没动过）
    CHECK(live.strName == QStringLiteral("甲方案"));
    CHECK(fake.nBuild == 0);
    CHECK(fake.nStart == 0);
}

TEST_CASE("RecipeManager: 新方案装配不了——回滚到旧方案并重新启动") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    writeSolution(dir.path() + QStringLiteral("/a.json"), QStringLiteral("甲方案"), 1);
    writeSolution(dir.path() + QStringLiteral("/b.json"), QStringLiteral("乙方案"), 2);

    Solution live = Solution::makeDefault();
    live.strName = QStringLiteral("甲方案");
    RecipeManager mgr(live, dir.path() + QStringLiteral("/a.json"));
    FakeAssembler fake;
    fake.nBuildFailOnCall = 1;   // 20260914 ZJH 只让第 1 次 build（给新方案那次）失败，回滚那次放行
    fake.install(mgr);
    mgr.rescan(dir.path());

    QString strErr;
    CHECK_FALSE(mgr.switchTo(2, &strErr));
    CHECK(strErr.contains(QStringLiteral("装配不了")));
    CHECK_FALSE(strErr.contains(QStringLiteral("回滚失败")));   // 回滚本身成功了
    // 20260914 ZJH 回到换型前的样子：方案内容、当前路径、产线都在跑
    CHECK(live.strName == QStringLiteral("甲方案"));
    CHECK(mgr.currentRecipeNo() == 1);
    CHECK(fake.nBuild == 2);     // 一次给新方案（失败），一次回滚
    CHECK(fake.nStart == 1);     // 回滚那次启动
}

TEST_CASE("RecipeManager: 新方案起不来——同样回滚，且产线被重新拉起来") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    writeSolution(dir.path() + QStringLiteral("/a.json"), QStringLiteral("甲方案"), 1);
    writeSolution(dir.path() + QStringLiteral("/b.json"), QStringLiteral("乙方案"), 2);

    Solution live = Solution::makeDefault();
    live.strName = QStringLiteral("甲方案");
    RecipeManager mgr(live, dir.path() + QStringLiteral("/a.json"));
    FakeAssembler fake;
    fake.nStartFailOnCall = 1;   // 只让第 1 次 start（新方案）失败，回滚那次放行
    fake.install(mgr);
    mgr.rescan(dir.path());

    QString strErr;
    CHECK_FALSE(mgr.switchTo(2, &strErr));
    CHECK(strErr.contains(QStringLiteral("启动不了")));
    CHECK(live.strName == QStringLiteral("甲方案"));
    CHECK(fake.nStart == 2);     // 一次新方案（失败），一次回滚
}

TEST_CASE("RecipeManager: 回滚也失败时，错误里必须同时点明这一点") {
    // 20260914 ZJH 这是最坏的一档：产线停着、方案半旧不新，需要人到现场。它绝不能长得像一次普通的
    // "换型失败"——那样操作员会以为再点一次就好了，而实际上机器已经不在任何一个可用状态上
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    writeSolution(dir.path() + QStringLiteral("/a.json"), QStringLiteral("甲方案"), 1);
    writeSolution(dir.path() + QStringLiteral("/b.json"), QStringLiteral("乙方案"), 2);

    Solution live = Solution::makeDefault();
    live.strName = QStringLiteral("甲方案");
    RecipeManager mgr(live, dir.path() + QStringLiteral("/a.json"));
    FakeAssembler fake;
    fake.bBuildOk = false;   // 两次 build 都失败：新方案装不起来，回滚也装不回去
    fake.install(mgr);
    mgr.rescan(dir.path());

    QString strErr;
    CHECK_FALSE(mgr.switchTo(2, &strErr));
    CHECK(strErr.contains(QStringLiteral("装配不了")));
    CHECK(strErr.contains(QStringLiteral("回滚失败")));   // 核心断言：两件事都说了
}

TEST_CASE("RecipeManager: 快照取自内存，未存盘的改动不会因为换型失败而丢掉") {
    // 20260914 ZJH 回滚若是"重新读原文件"，用户在界面上改过还没存的参数会一起没掉——换型失败的代价
    // 就从"没换成"变成了"没换成，还把我刚调的参数弄没了"。这里把内存里那份改成与盘上不同，
    // 再让换型失败，断言回滚之后内存里仍是**改过的那份**
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    writeSolution(dir.path() + QStringLiteral("/a.json"), QStringLiteral("甲方案"), 1);
    writeSolution(dir.path() + QStringLiteral("/b.json"), QStringLiteral("乙方案"), 2);

    Solution live = Solution::makeDefault();
    live.strName = QStringLiteral("甲方案·现场改过还没存");
    RecipeManager mgr(live, dir.path() + QStringLiteral("/a.json"));
    FakeAssembler fake;
    fake.nBuildFailOnCall = 1;
    fake.install(mgr);
    mgr.rescan(dir.path());

    QString strErr;
    CHECK_FALSE(mgr.switchTo(2, &strErr));
    CHECK(live.strName == QStringLiteral("甲方案·现场改过还没存"));   // 盘上那份写的是「甲方案」
}

TEST_CASE("RecipeManager: 装配器没注入就不许换型") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    writeSolution(dir.path() + QStringLiteral("/a.json"), QStringLiteral("甲方案"), 1);
    writeSolution(dir.path() + QStringLiteral("/b.json"), QStringLiteral("乙方案"), 2);

    Solution live = Solution::makeDefault();
    RecipeManager mgr(live, dir.path() + QStringLiteral("/a.json"));
    mgr.rescan(dir.path());   // 不调 setAssembler

    QString strErr;
    CHECK_FALSE(mgr.switchTo(2, &strErr));
    CHECK(strErr.contains(QStringLiteral("尚未就绪")));
    // 20260914 ZJH 少任何一件都会让换型半途而废（比如停得下来却装配不了），那种半成品状态比干脆不换危险
    CHECK(live.strName != QStringLiteral("乙方案"));
}

// 20260922 ZJH 用户 09-22 做配方层时挖出来的真缺陷：换型到 B、点「保存」，B 的内容写进 A 的文件。
// 根因是 RunWindow / FlowEditController 各抄了一份 m_strSolutionPath，只在构造时赋值，换型不更新。
// 这条用例钉的是**判据本身**：存盘目标要以「现在跑的是哪一份」为准，而不是「启动时是哪一份」。
// 窗口是 QWidget、测试进程只有 QCoreApplication，建部件会当场中止——所以只能钉判据；
// 但判据钉住之后，两个窗口都改成调它，陈旧状态就不存在了（没有第二份可抄）
TEST_CASE("存盘目标: 换型之后要存回**现在这一份**，不是启动时那一份") {
    const QString strA = QStringLiteral("D:/recipes/产线A.json");
    const QString strB = QStringLiteral("D:/recipes/产线B.json");

    SUBCASE("换过型：以当前那份为准——这一条就是那个 bug") {
        // 启动时读的是 A，换型换到了 B。存盘必须落到 B。
        // 修复前这里返回 A，于是 B 的内容盖掉 A 的文件、A 的改动同时丢失，一次操作两处损坏
        CHECK(solutionSavePath(strB, strA) == strB);
    }

    SUBCASE("没换过型：当前路径就等于启动路径，两者一致") {
        CHECK(solutionSavePath(strA, strA) == strA);
    }

    SUBCASE("没有换型能力（当前路径为空）：退回启动路径，不能把好好的路径抹成空") {
        CHECK(solutionSavePath(QString(), strA) == strA);
    }

    SUBCASE("内建缺省方案：两个都空，返回空串交给调用方落到 defaultPath()") {
        CHECK(solutionSavePath(QString(), QString()).isEmpty());
    }

    SUBCASE("启动自内建缺省、之后换到具名方案：存到具名那份，别再写 default.json") {
        // 常见的一条路：双击 exe 起来（启动路径为空 = 内建缺省），再从下拉换到产线B。
        // 修复前返回空串 → 调用方落到 default.json → 产线B 的内容把 default.json 整个换掉
        CHECK(solutionSavePath(strB, QString()) == strB);
    }
}

// 20260922 ZJH **删除配方**（用户 09-22：「主界面加载的流程没办法删除」；编号策略他裁定为「固化编号」）。
// 三道闸，每一道挡的都是一个会在现场咬人的局面，而且**都是删除成功路径上的事**——
// 不写用例根本不会有人手工去走「删掉中间一份再看别人的号变没变」
namespace {
// 20260922 ZJH 造一个方案目录：n 份最小可读的方案文件，文件名按序号排（编号按文件名补）
QStringList makeRecipeDir(const QString& strDir, int n) {
    QStringList lst;
    for (int i = 1; i <= n; ++i) {
        const QString strPath = QStringLiteral("%1/%2号.json").arg(strDir).arg(i, 2, 10, QLatin1Char('0'));
        QFile f(strPath);
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write(QStringLiteral(R"({"name":"方案%1","stations":[]})").arg(i).toUtf8());
        f.close();
        lst << strPath;
    }
    return lst;
}
int noOf(const QString& strPath) {
    QFile f(strPath);
    REQUIRE(f.open(QIODevice::ReadOnly));
    return QJsonDocument::fromJson(f.readAll()).object().value(QStringLiteral("recipeNo")).toInt(0);
}
}   // namespace

TEST_CASE("删除配方: 固化编号——删掉中间一份，其余的号一个都不许动") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QStringList lst = makeRecipeDir(dir.path(), 4);

    Solution sol;
    RecipeManager mgr(sol, lst.at(0));   // 当前跑的是第 1 份
    mgr.setAssembler([](QString*) { return true; }, [](QString*) { return true; }, [](QString*) { return true; });
    mgr.rescan(dir.path());
    REQUIRE(mgr.recipes().size() == 4);
    // 20261015 ZJH Q13b-T1：扫描时就把自动分到的号写死进各自文件（原来要等删除才固化）——1/2/3/4
    for (int i = 0; i < lst.size(); ++i) CHECK(noOf(lst.at(i)) == i + 1);

    QString strErr;
    REQUIRE(mgr.removeRecipe(lst.at(1), &strErr));   // 删掉**中间**那份（2 号）

    // ① 剩下三份的号被固化进各自文件，且**保持删除前的值**：1 / 3 / 4。
    //    不固化的话它们会变成 1 / 2 / 3——PLC 那张型号表当场对不上，而且毫无报错
    CHECK(noOf(lst.at(0)) == 1);
    CHECK(noOf(lst.at(2)) == 3);
    CHECK(noOf(lst.at(3)) == 4);
    CHECK_FALSE(QFileInfo::exists(lst.at(1)));   // 被删的那份真的没了

    // ② 删完自动重扫（既有毛病：新增/删除的文件不重启看不见）
    CHECK(mgr.recipes().size() == 3);
    // ③ 重扫之后号仍然是 1/3/4，不是 1/2/3——固化真的生效了，不只是写进文件而已
    CHECK(mgr.recipes().at(0).nRecipeNo == 1);
    CHECK(mgr.recipes().at(1).nRecipeNo == 3);
    CHECK(mgr.recipes().at(2).nRecipeNo == 4);
}

TEST_CASE("删除配方: 正在跑的那份不给删") {
    // 删了之后关窗会把内存里那份原样写回去，用户看到的是「删了又自己长回来」；
    // 而且删除到重启之间产线还在按它跑，语义上也说不通
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QStringList lst = makeRecipeDir(dir.path(), 3);

    Solution sol;
    RecipeManager mgr(sol, lst.at(1));   // 当前跑的是第 2 份
    mgr.setAssembler([](QString*) { return true; }, [](QString*) { return true; }, [](QString*) { return true; });
    mgr.rescan(dir.path());

    QString strErr;
    CHECK_FALSE(mgr.removeRecipe(lst.at(1), &strErr));
    CHECK(strErr.contains(QStringLiteral("不能删")));
    CHECK(QFileInfo::exists(lst.at(1)));         // 文件还在
    CHECK(mgr.recipes().size() == 3);            // 列表也没变

    SUBCASE("拒绝时不许有副作用——各文件的号仍是扫描时写死的那个") {
        // 20261015 ZJH Q13b-T1：号在扫描时就写死了（1/2/3）；被拒的删除不再改动任何文件
        for (int i = 0; i < lst.size(); ++i) CHECK(noOf(lst.at(i)) == i + 1);
    }

    SUBCASE("换个写法指同一个文件，照样拦得住") {
        // 同一个文件可以有好几种路径写法（相对/绝对、正反斜杠、大小写）。
        // 只比字符串的话这里会漏过去，然后把正在跑的配方删掉
        const QString strOdd = dir.path() + QStringLiteral("/./") + QFileInfo(lst.at(1)).fileName();
        CHECK_FALSE(mgr.removeRecipe(strOdd, &strErr));
        CHECK(QFileInfo::exists(lst.at(1)));
    }
}

TEST_CASE("删除配方: 已经有显式号的文件不被重写") {
    // 它本来就不漂移，重写一遍只会平白改动一个好好的文件（还会把排版打乱）
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strPinned = dir.path() + QStringLiteral("/01固定.json");
    {
        QFile f(strPinned);
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write(R"({"name":"固定","recipeNo":7,"stations":[],"我是自定义字段":"别动我"})");
    }
    const QString strLoose = dir.path() + QStringLiteral("/02活的.json");
    {
        QFile f(strLoose);
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write(R"({"name":"活的","stations":[]})");
    }
    const QString strVictim = dir.path() + QStringLiteral("/03要删的.json");
    {
        QFile f(strVictim);
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write(R"({"name":"要删的","stations":[]})");
    }

    Solution sol;
    RecipeManager mgr(sol, strLoose);
    mgr.setAssembler([](QString*) { return true; }, [](QString*) { return true; }, [](QString*) { return true; });
    mgr.rescan(dir.path());

    QString strErr;
    REQUIRE(mgr.removeRecipe(strVictim, &strErr));

    QFile f(strPinned);
    REQUIRE(f.open(QIODevice::ReadOnly));
    const QJsonObject obj = QJsonDocument::fromJson(f.readAll()).object();
    CHECK(obj.value(QStringLiteral("recipeNo")).toInt() == 7);                             // 号没被改
    CHECK(obj.value(QStringLiteral("我是自定义字段")).toString() == QStringLiteral("别动我"));   // 别的字段也没被吃掉
}

TEST_CASE("配方改名: 只改显示名，不动编号也不动文件名") {
    // 改文件名会让编号重排（编号按文件名排序补），等于一次重命名顺带动了 PLC 型号表——
    // 用户要的只是换个显示名而已
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QStringList lst = makeRecipeDir(dir.path(), 2);

    Solution sol;
    RecipeManager mgr(sol, lst.at(0));
    mgr.setAssembler([](QString*) { return true; }, [](QString*) { return true; }, [](QString*) { return true; });
    mgr.rescan(dir.path());
    const int nBefore = mgr.recipes().at(1).nRecipeNo;

    QString strErr;
    REQUIRE(mgr.renameRecipe(lst.at(1), QStringLiteral("φ12 大件"), &strErr));
    CHECK(QFileInfo::exists(lst.at(1)));                              // 文件名没变
    CHECK(mgr.recipes().at(1).strName == QStringLiteral("φ12 大件"));  // 显示名变了
    CHECK(mgr.recipes().at(1).nRecipeNo == nBefore);                  // 号没变

    SUBCASE("空名字拒绝——下拉里出现一条没有字的项，用户根本选不了") {
        CHECK_FALSE(mgr.renameRecipe(lst.at(1), QStringLiteral("   "), &strErr));
        CHECK(mgr.recipes().at(1).strName == QStringLiteral("φ12 大件"));
    }
}

// 20260922 ZJH **另存为新配方**（用户 09-22：「保留旧配方增加新配方才是正确的」）。
// 这是"增加"那一半——在此之前只有"切过去"，增只能到文件夹里手工拷文件。
TEST_CASE("另存为配方: 抽出当前全量参数，流程落盘，资产各存各的") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());

    // 造一个跑着的方案：一个工位、一个节点，节点参数里带一个 assets/ 路径（就是模板/参考图那种）
    Solution sol;
    sol.strName = QStringLiteral("AA区圆角");
    StationDef st;
    st.strName = QStringLiteral("工位1");
    FlowNode node;
    node.strName = QStringLiteral("轮廓匹配");
    node.strType = QStringLiteral("ShapeMatch");
    node.params.set(QStringLiteral("minScore"), 0.62);
    node.params.set(QStringLiteral("refImage"), QStringLiteral("assets/工位1/轮廓匹配.ref.png"));
    st.flow.nodes << node;
    sol.stations << st;

    // 真造出那个资产文件，才测得到"有没有拷过去"
    REQUIRE(QDir().mkpath(dir.path() + QStringLiteral("/assets/工位1")));
    {
        QFile f(dir.path() + QStringLiteral("/assets/工位1/轮廓匹配.ref.png"));
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write("我是旧配方的参考图");
    }

    RecipeManager mgr(sol, QString());
    mgr.setAssembler([](QString*) { return true; }, [](QString*) { return true; }, [](QString*) { return true; });
    mgr.rescan(dir.path());

    QString strErr;
    REQUIRE(mgr.saveAsRecipe(QStringLiteral("φ12 大件"), &strErr));

    SUBCASE("① 流程被写进 flows/，配方文件写在 recipes/ 根上") {
        CHECK(QFileInfo::exists(dir.path() + QStringLiteral("/flows/AA区圆角.flow.json")));
        CHECK(QFileInfo::exists(dir.path() + QStringLiteral("/φ12_大件.recipe.json")));   // 名字被安全化过
    }

    SUBCASE("② 参数是全量抽出来的，值原样") {
        RecipeDoc doc;
        REQUIRE(doc.load(dir.path() + QStringLiteral("/φ12_大件.recipe.json"), &strErr));
        CHECK(doc.strFlow == QStringLiteral("AA区圆角"));
        CHECK(doc.strName == QStringLiteral("φ12 大件"));
        const quartz::abi::ParamSet ps = doc.mapParams.value(QStringLiteral("工位1/轮廓匹配"));
        CHECK(ps.value(QStringLiteral("minScore")).toDouble() == doctest::Approx(0.62));
    }

    SUBCASE("③ **资产真的拷了一份，而且路径真的改写了**——这一条是整件事的关键") {
        // 不拷的话新旧两份配方指着同一批模型文件，在新配方上重训模板会把旧配方弄坏，
        // 而「切回旧配方也能生产旧型号」正是用户提这件事的初衷
        RecipeDoc doc;
        REQUIRE(doc.load(dir.path() + QStringLiteral("/φ12_大件.recipe.json"), &strErr));
        const QString strNewRef = doc.mapParams.value(QStringLiteral("工位1/轮廓匹配"))
                                      .value(QStringLiteral("refImage")).toString();
        CHECK(strNewRef == QStringLiteral("assets/φ12_大件/工位1/轮廓匹配.ref.png"));   // 路径改了
        CHECK(QFileInfo::exists(dir.path() + QLatin1Char('/') + strNewRef));            // 文件真在
        // 旧的那份一个字没动——这才叫"各存各的"
        CHECK(QFileInfo::exists(dir.path() + QStringLiteral("/assets/工位1/轮廓匹配.ref.png")));
    }

    SUBCASE("④ 重名不许覆盖——另存为把别人覆盖掉是最坏的一种「顺手」") {
        QString strWhy;
        CHECK_FALSE(mgr.saveAsRecipe(QStringLiteral("φ12 大件"), &strWhy));
        CHECK(strWhy.contains(QStringLiteral("已经有一份")));
    }

    SUBCASE("⑤ 空名字拒绝") {
        QString strWhy;
        CHECK_FALSE(mgr.saveAsRecipe(QStringLiteral("  "), &strWhy));
    }

    SUBCASE("⑥ 已有同名流程时不覆盖它——那份流程可能已经被别的配方依赖着") {
        const QString strFlowPath = dir.path() + QStringLiteral("/flows/AA区圆角.flow.json");
        {
            // 20261029 ZJH 全仓审核 A2-6：盘上那份与当前方案**拓扑相同**（结构不同的改为拒绝另存，见 A2-6 用例），外加一个别人写的键
            QJsonObject o = sol.toJson();   // 20261029 ZJH 同一份拓扑
            o.insert(QStringLiteral("我是别人写的"), QStringLiteral("别动我"));   // 20261029 ZJH 盘上才有的键：沿用时不许被盖掉
            QFile f(strFlowPath);
            REQUIRE(f.open(QIODevice::WriteOnly));
            f.write(QJsonDocument(o).toJson());   // 20261029 ZJH 写成盘上那份流程
        }
        QString strWhy;
        REQUIRE(mgr.saveAsRecipe(QStringLiteral("第三份"), &strWhy));
        QFile f(strFlowPath);
        REQUIRE(f.open(QIODevice::ReadOnly));
        CHECK(QJsonDocument::fromJson(f.readAll()).object()
                  .value(QStringLiteral("我是别人写的")).toString() == QStringLiteral("别动我"));
    }
}

// 20260922 ZJH **迁移**（计划里的 P5）：把一份**老的整份方案**拆成「流程 + 配方」。
// 这件事不需要单独做一个按钮——「另存为新配方」走的就是这条路：流程不存在时它会把当前方案
// 写进 flows/。本用例钉的是这条路对**真实的生产方案文件**成立，不是只对合成数据成立。
//
// 为什么非用真文件不可：合成的方案只有两个节点、没有 ROI、没有资产路径、没有 extra，
// 而用户现场那些方案有 8 个节点、带 modelRoi/searchRoi 这类 JSON 对象参数、带资产路径。
// 前面那些用例只能证明"机制通"，这一条才证明"对你手上的文件通"
namespace {
// 20260922 ZJH 迁移用例要合成方案 ⇒ 要注册表。别的测试文件里那个在各自的匿名命名空间里，拿不到，
// 所以这里自建一个（与 TestRecipeDoc.cpp 里的 docRegistry 同一套写法）
ToolRegistry& mgrRegistry() {
    static ToolRegistry s_registry;
    static bool s_bLoaded = false;
    if (!s_bLoaded) {
        PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_registry);
        s_bLoaded = true;
    }
    return s_registry;
}
}   // namespace

TEST_CASE("配方迁移: 仓库里的真实方案能拆成流程 + 配方，再装回来一模一样") {
    // aa_corner.json 是仓库里跑得最多的那份（无头验收用的就是它），8 个节点、带 ROI 与资产路径
    // 20260922 ZJH 用 **exe 旁那份部署副本**而不是仓库里的源文件：那才是真正出货的那一份，
    // 而且不依赖测试进程的工作目录在仓库的哪一层
    const QString strSrc = QCoreApplication::applicationDirPath() + QStringLiteral("/recipes/aa_corner.json");
    if (!QFileInfo::exists(strSrc)) return;   // 仓库布局变了就跳过，不因为找不到文件把别人的闸门弄红

    Solution orig;
    QString strErr;
    REQUIRE_MESSAGE(orig.load(strSrc, &strErr), strErr.toStdString());
    // 20261103 ZJH exe 旁那份是「只补缺失、不覆盖」的现场副本，可能还带着已退役的位置修正（仓库里那份 11-03 已迁移）；
    // 统一装载器 loadSolutionFile 装成后会把它摘掉，比之前原方案也走同一步——比的是「拆成流程 + 配方再装回来不变」，不是迁移本身
    retireToolNodes(&orig, &mgrRegistry());
    REQUIRE(orig.stations.size() >= 1);
    const qsizetype nNodesBefore = orig.stations.at(0).flow.nodes.size();   // 20260929 ZJH 原方案第一个工位的节点数
    REQUIRE(nNodesBefore >= 5);   // 确认真的是那份复杂方案，不是个空壳

    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    RecipeManager mgr(orig, strSrc);
    mgr.setAssembler([](QString*) { return true; }, [](QString*) { return true; }, [](QString*) { return true; });
    mgr.rescan(dir.path());

    REQUIRE_MESSAGE(mgr.saveAsRecipe(QStringLiteral("迁移出来的配方"), &strErr), strErr.toStdString());

    // 拆出来的两份文件都要在
    const QString strFlowPath = flowDirOf(dir.path()) + QLatin1Char('/')
                              + RecipeDoc::flowFileName(flowNameOf(orig));
    REQUIRE(QFileInfo::exists(strFlowPath));
    const QString strRecipePath = dir.path() + QStringLiteral("/迁移出来的配方.recipe.json");
    REQUIRE(QFileInfo::exists(strRecipePath));

    // **装回来要与原方案逐项一致**——这是迁移唯一有意义的判据。
    // 只检查"文件生成了"是不够的：生成一个空壳也能让那个断言通过
    Solution back;
    QStringList lstWarn;
    REQUIRE_MESSAGE(loadSolutionFile(strRecipePath, flowDirOf(dir.path()), mgrRegistry(),
                                     &back, &strErr, &lstWarn), strErr.toStdString());
    CHECK(lstWarn.isEmpty());   // 节点一一对上，没有"按缺省补了谁"
    REQUIRE(back.stations.size() == orig.stations.size());
    REQUIRE(back.stations.at(0).flow.nodes.size() == nNodesBefore);

    // 逐节点比参数：键集合与每个值都要一模一样。迁移把某个参数悄悄改了值，
    // 现场的表现是"换了个配方结果就不对了"，而没人会想到是迁移干的
    for (int i = 0; i < nNodesBefore; ++i) {
        const FlowNode& a = orig.stations.at(0).flow.nodes.at(i);
        const FlowNode& b = back.stations.at(0).flow.nodes.at(i);
        CHECK(a.strName == b.strName);
        CHECK(a.strType == b.strType);
        QStringList ka = a.params.keys(); ka.sort();
        QStringList kb = b.params.keys(); kb.sort();
        CHECK_MESSAGE(ka == kb, ("节点 " + a.strName + " 的参数键集合变了").toStdString());
        for (const QString& strKey : ka) {
            CHECK_MESSAGE(a.params.value(strKey) == b.params.value(strKey),
                          ("节点 " + a.strName + " 的参数 " + strKey + " 值变了").toStdString());
        }
    }
}

// 20260922 ZJH **多模板的资产也要跟着另存**（复审查出来的真缺陷）。
// `templates` 参数的值是一串 **JSON 数组**，以 '[' 开头，所以 startsWith("assets/") 一判就是假，
// 整串被跳过——新配方的模板清单仍指着旧配方的文件。
// 最阴的地方：平键 refImage **会**被正确改写，于是属性表上看路径是新的、像是拷好了，
// 实际跑的清单全指着老目录。**用户唯一能察觉的线索反而在骗他。**
// 后果就是在旧配方上重训一次模板，新配方跟着一起变，「切回旧配方也能生产旧型号」当场失效
// 20261105 ZJH P6 评审：定位暂存（locatorStash）里形状匹配那份的多模板清单（值是一串 JSON）——路径也要改写、文件也要拷
TEST_CASE("P6 review save as: asset paths inside a JSON string nested in the locator stash are rewritten too") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    Solution sol;
    sol.strName = QStringLiteral("对位");
    StationDef st;
    st.strName = QStringLiteral("工位1");
    FlowNode node;
    node.strName = QStringLiteral("Mark");
    node.strType = QStringLiteral("FindCircle");
    QVariantMap stashSm;   // 20261105 ZJH 换走之前的形状匹配那份
    stashSm.insert(QStringLiteral("templates"), QStringLiteral(R"([{"name":"A","on":true,"refImage":"assets/工位1/Mark.A.ref.png"}])"));
    QVariantMap stash;
    stash.insert(QStringLiteral("ShapeMatch"), stashSm);
    node.params.set(QStringLiteral("locatorStash"), stash);
    node.params.set(QStringLiteral("locatorOf"), QStringLiteral("FindCircle"));
    st.flow.nodes << node;
    sol.stations << st;
    REQUIRE(QDir().mkpath(dir.path() + QStringLiteral("/assets/工位1")));
    {
        QFile f(dir.path() + QStringLiteral("/assets/工位1/Mark.A.ref.png"));
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write("旧配方的资产");
    }
    RecipeManager mgr(sol, QString());
    mgr.setAssembler([](QString*) { return true; }, [](QString*) { return true; }, [](QString*) { return true; });
    mgr.rescan(dir.path());
    QString strErr;
    REQUIRE_MESSAGE(mgr.saveAsRecipe(QStringLiteral("φ20"), &strErr), strErr.toStdString());
    RecipeDoc doc;
    REQUIRE(doc.load(dir.path() + QStringLiteral("/φ20.recipe.json"), &strErr));
    const quartz::abi::ParamSet ps = doc.mapParams.value(QStringLiteral("工位1/Mark"));
    const QString strTpl = ps.value(QStringLiteral("locatorStash")).toMap().value(QStringLiteral("ShapeMatch")).toMap().value(QStringLiteral("templates")).toString();
    CHECK(strTpl.contains(QStringLiteral("assets/φ20/工位1/Mark.A.ref.png")));
    CHECK_FALSE(strTpl.contains(QStringLiteral("\"assets/工位1/")));
    CHECK(QFileInfo::exists(dir.path() + QStringLiteral("/assets/φ20/工位1/Mark.A.ref.png")));
}

TEST_CASE("另存为配方: 多模板清单里的资产路径也要拷过去并改写") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());

    Solution sol;
    sol.strName = QStringLiteral("AA区圆角");
    StationDef st;
    st.strName = QStringLiteral("工位1");
    FlowNode node;
    node.strName = QStringLiteral("轮廓匹配");
    node.strType = QStringLiteral("ShapeMatch");
    // 平键（单模板那条路）
    node.params.set(QStringLiteral("refImage"), QStringLiteral("assets/工位1/轮廓匹配.ref.png"));
    // 多模板清单：两份模板，各自带参考图与掩模——这一串就是 serializeTemplates 的产物形状
    node.params.set(QStringLiteral("templates"), QStringLiteral(
        R"([{"name":"A","on":true,"refImage":"assets/工位1/轮廓匹配.A.ref.png","maskFile":"assets/工位1/轮廓匹配.A.mask.hobj"},)"
        R"({"name":"B","on":true,"refImage":"assets/工位1/轮廓匹配.B.ref.png"}])"));
    st.flow.nodes << node;
    sol.stations << st;

    // 真造出这几个文件，才测得到"有没有拷过去"
    REQUIRE(QDir().mkpath(dir.path() + QStringLiteral("/assets/工位1")));
    for (const char* sz : {"轮廓匹配.ref.png", "轮廓匹配.A.ref.png", "轮廓匹配.A.mask.hobj", "轮廓匹配.B.ref.png"}) {
        QFile f(dir.path() + QStringLiteral("/assets/工位1/") + QString::fromUtf8(sz));
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write("旧配方的资产");
    }

    RecipeManager mgr(sol, QString());
    mgr.setAssembler([](QString*) { return true; }, [](QString*) { return true; }, [](QString*) { return true; });
    mgr.rescan(dir.path());

    QString strErr;
    REQUIRE_MESSAGE(mgr.saveAsRecipe(QStringLiteral("φ12 大件"), &strErr), strErr.toStdString());

    RecipeDoc doc;
    REQUIRE(doc.load(dir.path() + QStringLiteral("/φ12_大件.recipe.json"), &strErr));
    const quartz::abi::ParamSet ps = doc.mapParams.value(QStringLiteral("工位1/轮廓匹配"));

    SUBCASE("平键照旧改写（这一半本来就是对的）") {
        CHECK(ps.value(QStringLiteral("refImage")).toString()
              == QStringLiteral("assets/φ12_大件/工位1/轮廓匹配.ref.png"));
    }

    SUBCASE("**清单里的路径也要改写**——这一条就是那个缺陷") {
        const QString strTpl = ps.value(QStringLiteral("templates")).toString();
        CHECK(strTpl.contains(QStringLiteral("assets/φ12_大件/工位1/轮廓匹配.A.ref.png")));
        CHECK(strTpl.contains(QStringLiteral("assets/φ12_大件/工位1/轮廓匹配.A.mask.hobj")));
        CHECK(strTpl.contains(QStringLiteral("assets/φ12_大件/工位1/轮廓匹配.B.ref.png")));
        // 一条老路径都不许剩下：剩一条就意味着那份模板仍与旧配方共用文件
        CHECK_FALSE(strTpl.contains(QStringLiteral("\"assets/工位1/")));
    }

    SUBCASE("清单里的文件真的被拷过去了，不只是改了字符串") {
        for (const char* sz : {"轮廓匹配.A.ref.png", "轮廓匹配.A.mask.hobj", "轮廓匹配.B.ref.png"}) {
            const QString strDst = dir.path() + QStringLiteral("/assets/φ12_大件/工位1/") + QString::fromUtf8(sz);
            CHECK_MESSAGE(QFileInfo::exists(strDst), (QStringLiteral("没拷过去：") + QString::fromUtf8(sz)).toStdString());
        }
        // 旧的一份都没动——这才叫"各存各的"
        CHECK(QFileInfo::exists(dir.path() + QStringLiteral("/assets/工位1/轮廓匹配.A.ref.png")));
    }

    SUBCASE("清单里除路径以外的字段原样保留，别在重新序列化时丢掉") {
        const QString strTpl = ps.value(QStringLiteral("templates")).toString();
        CHECK(strTpl.contains(QStringLiteral("\"name\"")));
        CHECK(strTpl.contains(QStringLiteral("A")));
        CHECK(strTpl.contains(QStringLiteral("B")));
    }

    SUBCASE("不是 JSON 的普通文本参数不许被动过") {
        // 判据是「以 [ 或 { 开头且解得出 JSON」，普通文本要原样留着
        Solution s2 = sol;
        s2.stations[0].flow.nodes[0].params.set(QStringLiteral("模板名"), QStringLiteral("[这不是JSON"));
        RecipeManager m2(s2, QString());
        m2.setAssembler([](QString*) { return true; }, [](QString*) { return true; }, [](QString*) { return true; });
        m2.rescan(dir.path());
        QString e2;
        REQUIRE(m2.saveAsRecipe(QStringLiteral("第三份"), &e2));
        RecipeDoc d2;
        REQUIRE(d2.load(dir.path() + QStringLiteral("/第三份.recipe.json"), &e2));
        CHECK(d2.mapParams.value(QStringLiteral("工位1/轮廓匹配")).value(QStringLiteral("模板名")).toString()
              == QStringLiteral("[这不是JSON"));
    }
}

// ============================================================================
// 20260925 ZJH A1：换型前先存未存改动（阿丘 AQVision 对照时挖出的真缺陷）。
// 症状：生产态双击检查项「写入」的上下限、调机态点过「应用到运行」的改动，都只在内存里，
// 要到关窗才落盘；而换型直接 m_solution = loaded + clearDirty()——**换一次型号这些改动就静默没了**，
// 切回原配方时已经不在。修法是「脏则存」，与关窗同一口径，放在 RecipeManager 里而不是界面层：
// 以后 PLC 按编号远程换型走的也是这一处，不会漏。
// ============================================================================

namespace {
// 20260925 ZJH 假存盘器：记下被调了几次、调的时候停机器已经被调了几次（钉住"先存后停"的顺序）
struct FakeSaver {
    int nCalls = 0;
    int nStopsSeenAtSave = -1;   // 存盘那一刻，停机已被调过几次（应为 0）
    bool bOk = true;
    void install(RecipeManager& mgr, const FakeAssembler& fake) {
        mgr.setSaver([this, &fake](QString* pErr) {
            ++nCalls;
            nStopsSeenAtSave = fake.nStop;
            if (!bOk) { if (pErr) *pErr = QStringLiteral("磁盘满"); return false; }
            return true;
        });
    }
};

// 20260925 ZJH 造一份"有未存改动"的方案。用 setStationCalibration 置脏：它是 Solution 上
// 最不依赖算子注册表的一个写入口（setParam 要查规格，测试里没必要拉起插件）
void makeDirty(Solution& sol) {
    QString strErr;
    REQUIRE(sol.setStationCalibration(QStringLiteral("工位1"), QStringLiteral("calib.json"), &strErr));
    REQUIRE(sol.isDirty());
}
}   // namespace

TEST_CASE("A1 换型前存盘: 有未存改动时先存，而且**在停机之前**存") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    writeSolution(dir.path() + QStringLiteral("/a.json"), QStringLiteral("甲方案"), 1);
    writeSolution(dir.path() + QStringLiteral("/b.json"), QStringLiteral("乙方案"), 2);
    Solution live = Solution::makeDefault();
    live.strName = QStringLiteral("甲方案");
    makeDirty(live);
    RecipeManager mgr(live, dir.path() + QStringLiteral("/a.json"));
    FakeAssembler fake;
    fake.install(mgr);
    FakeSaver saver;
    saver.install(mgr, fake);
    mgr.rescan(dir.path());

    QString strErr;
    REQUIRE_MESSAGE(mgr.switchTo(2, &strErr), strErr.toStdString());
    CHECK(saver.nCalls == 1);
    // 20260925 ZJH 先存后停：存盘失败时还没停机，什么都不用回滚——顺序反过来就得"停了又起"
    CHECK(saver.nStopsSeenAtSave == 0);
    CHECK(live.strName == QStringLiteral("乙方案"));
}

TEST_CASE("A1 换型前存盘: 存不下来就**一步都不走**——不停机、不换、原样留着") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    writeSolution(dir.path() + QStringLiteral("/a.json"), QStringLiteral("甲方案"), 1);
    writeSolution(dir.path() + QStringLiteral("/b.json"), QStringLiteral("乙方案"), 2);
    Solution live = Solution::makeDefault();
    live.strName = QStringLiteral("甲方案·有改动");
    makeDirty(live);
    RecipeManager mgr(live, dir.path() + QStringLiteral("/a.json"));
    FakeAssembler fake;
    fake.install(mgr);
    FakeSaver saver;
    saver.bOk = false;
    saver.install(mgr, fake);
    mgr.rescan(dir.path());
    QSignalSpy spyBusy(&mgr, &RecipeManager::switching);

    QString strErr;
    CHECK_FALSE(mgr.switchTo(2, &strErr));
    CHECK(fake.nStop == 0);                                  // 产线一刻都没停
    CHECK(live.strName == QStringLiteral("甲方案·有改动"));  // 改动还在内存里，没丢
    CHECK(live.isDirty());                                   // 仍是脏的：关窗时还会再试一次
    CHECK(strErr.contains(QStringLiteral("磁盘满")));         // 原因原样带出来
    CHECK(strErr.contains(QStringLiteral("保存")));
    // 忙态照样成对收尾，界面不会永远灰着
    REQUIRE(spyBusy.count() == 2);
    CHECK_FALSE(spyBusy.at(1).at(0).toBool());
}

TEST_CASE("A1 换型前存盘: 没有未存改动时不调存盘器") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    writeSolution(dir.path() + QStringLiteral("/a.json"), QStringLiteral("甲方案"), 1);
    writeSolution(dir.path() + QStringLiteral("/b.json"), QStringLiteral("乙方案"), 2);
    Solution live = Solution::makeDefault();
    REQUIRE_FALSE(live.isDirty());
    RecipeManager mgr(live, dir.path() + QStringLiteral("/a.json"));
    FakeAssembler fake;
    fake.install(mgr);
    FakeSaver saver;
    saver.install(mgr, fake);
    mgr.rescan(dir.path());

    QString strErr;
    REQUIRE(mgr.switchTo(2, &strErr));
    CHECK(saver.nCalls == 0);   // 白存一次会重写文件、刷一条审计，毫无信息量
}

TEST_CASE("A1 换型前存盘: 「另存为后切过去」不许把改动写回旧配方") {
    // 20260925 ZJH 另存为已经把内存里这份写进了新配方；此时再"脏则存"会把同一份改动
    // **写回旧配方的文件**——旧配方被悄悄改掉，违背「保留旧配方、切回去能生产旧型号」
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    writeSolution(dir.path() + QStringLiteral("/a.json"), QStringLiteral("甲方案"), 1);
    writeSolution(dir.path() + QStringLiteral("/b.json"), QStringLiteral("乙方案"), 2);
    Solution live = Solution::makeDefault();
    makeDirty(live);
    RecipeManager mgr(live, dir.path() + QStringLiteral("/a.json"));
    FakeAssembler fake;
    fake.install(mgr);
    FakeSaver saver;
    saver.install(mgr, fake);
    mgr.rescan(dir.path());

    QString strErr;
    REQUIRE(mgr.switchTo(2, &strErr, RecipeManager::UnsavedPolicy::AlreadyForked));
    CHECK(saver.nCalls == 0);
}

TEST_CASE("A1 换型前存盘: 没注入存盘器时保持原行为（直接换，不存）") {
    // 20260925 ZJH 既有十几条用例与无头路径都不注入存盘器，行为必须与今天一致
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    writeSolution(dir.path() + QStringLiteral("/a.json"), QStringLiteral("甲方案"), 1);
    writeSolution(dir.path() + QStringLiteral("/b.json"), QStringLiteral("乙方案"), 2);
    Solution live = Solution::makeDefault();
    makeDirty(live);
    RecipeManager mgr(live, dir.path() + QStringLiteral("/a.json"));
    FakeAssembler fake;
    fake.install(mgr);
    mgr.rescan(dir.path());
    QString strErr;
    CHECK(mgr.switchTo(2, &strErr));
}

TEST_CASE("A1 换型确认窗: 正文写清从哪到哪、停线、以及会不会先存") {
    const QString strFrom = QStringLiteral("3 · φ8 小件");
    const QString strTo = QStringLiteral("5 · φ12 大件");

    const QString strClean = recipeSwitchPrompt(strFrom, strTo, QStringLiteral("AA区圆角"), false);
    CHECK(strClean.contains(strFrom));
    CHECK(strClean.contains(strTo));
    CHECK(strClean.contains(QStringLiteral("AA区圆角")));   // 目标配方用的哪条流程
    CHECK(strClean.contains(QStringLiteral("停线")));       // 这是一个会停产线的动作，必须说
    CHECK_FALSE(strClean.contains(QStringLiteral("先保存")));

    const QString strDirty = recipeSwitchPrompt(strFrom, strTo, QStringLiteral("AA区圆角"), true);
    CHECK(strDirty.contains(QStringLiteral("先保存")));
    CHECK(strDirty.contains(strFrom));                       // 存进的是**当前**这份，要点名

    // 流程名为空（老的整份方案没有流程这一层）：不写一个空的「流程「」」
    const QString strNoFlow = recipeSwitchPrompt(strFrom, strTo, QString(), false);
    CHECK_FALSE(strNoFlow.contains(QStringLiteral("流程「」")));

    // 20261015 ZJH Q13a-T3：换型保持原运行态——在跑说「切完自动重新启动」，停着说「切完仍停着」，不能对停着的线说会重新启动
    CHECK(strClean.contains(QStringLiteral("自动重新启动")));
    const QString strStopped = recipeSwitchPrompt(strFrom, strTo, QStringLiteral("AA区圆角"), false, false);
    CHECK(strStopped.contains(QStringLiteral("仍停着")));
    CHECK_FALSE(strStopped.contains(QStringLiteral("自动重新启动")));
}

// 20261102 ZJH 第 1 刀 A10（docs/界面与原型操作对照-2026-11-02.md）：目标配方里有没训练的模板工具——确认窗点名它们；
// 在跑时说「切完会自动重新启动、一直判 NG」，停着时说「启动前先训练」；多于 6 个只点前 6 个加「等 N 个」；没有就一个字不多
TEST_CASE("Cut 1 A10 recipe switch prompt names untrained template tools in the target recipe") {
    const QString strFrom = QStringLiteral("3 · φ8 小件");
    const QString strTo = QStringLiteral("5 · φ12 大件");
    const QStringList lstOne{QStringLiteral("检测1/轮廓匹配")};
    const QString strRun = recipeSwitchPrompt(strFrom, strTo, QStringLiteral("AA区圆角"), false, true, lstOne);
    CHECK(strRun.contains(QStringLiteral("检测1/轮廓匹配")));
    CHECK(strRun.contains(QStringLiteral("还没训练")));
    CHECK(strRun.contains(QStringLiteral("一直判 NG")));
    CHECK(strRun.contains(QStringLiteral("自动重新启动")));
    const QString strStop = recipeSwitchPrompt(strFrom, strTo, QStringLiteral("AA区圆角"), false, false, lstOne);
    CHECK(strStop.contains(QStringLiteral("检测1/轮廓匹配")));
    CHECK(strStop.contains(QStringLiteral("启动前")));
    CHECK_FALSE(strStop.contains(QStringLiteral("自动重新启动")));
    QStringList lstMany;   // 20261102 ZJH 8 个：只点前 6 个
    for (int i = 1; i <= 8; ++i) lstMany << QStringLiteral("检测%1/匹配").arg(i);
    const QString strMany = recipeSwitchPrompt(strFrom, strTo, QString(), false, true, lstMany);
    CHECK(strMany.contains(QStringLiteral("检测6/匹配")));
    CHECK_FALSE(strMany.contains(QStringLiteral("检测7/匹配")));
    CHECK(strMany.contains(QStringLiteral("等 8 个")));
    const QString strNone = recipeSwitchPrompt(strFrom, strTo, QString(), false, true, QStringList());
    CHECK_FALSE(strNone.contains(QStringLiteral("还没训练")));
}

// ============================================================================
// 20260925 ZJH P1 复查 R2（两名复查者独立确认）：另存为 + 切过去、以及换型失败回滚，都会丢东西
// ============================================================================

TEST_CASE("R2 另存为: 方案有未存改动时，已存在的流程文件也要写回——拓扑/标定这些流程层改动不能丢") {
    // 20260925 ZJH 原先流程文件在就不写：「应用到运行」过的拓扑、标定路径、节点输出配置这些流程层改动，
    // 另存为后既不在新配方里（它只收参数）、也不在流程文件里；接着「切过去」又刻意跳过存盘（AlreadyForked）——
    // 三处都没有，静默丢失
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    Solution sol;
    sol.strName = QStringLiteral("AA区圆角");
    StationDef st;
    st.strName = QStringLiteral("工位1");
    FlowNode node;
    node.strName = QStringLiteral("卡尺");
    node.strType = QStringLiteral("Caliper");
    st.flow.nodes << node;
    sol.stations << st;
    // 流程文件已经在（上一次另存为写出来的）
    REQUIRE(QDir().mkpath(dir.path() + QStringLiteral("/flows")));
    REQUIRE(sol.save(dir.path() + QStringLiteral("/flows/AA区圆角.flow.json"), nullptr));
    // 现在做一个**流程层**改动：标定路径（setStationCalibration 置脏）
    QString strErr;
    REQUIRE(sol.setStationCalibration(QStringLiteral("工位1"), QStringLiteral("calib/cal.json"), &strErr));
    REQUIRE(sol.isDirty());

    RecipeManager mgr(sol, QString());
    mgr.setAssembler([](QString*) { return true; }, [](QString*) { return true; }, [](QString*) { return true; });
    mgr.rescan(dir.path());
    REQUIRE_MESSAGE(mgr.saveAsRecipe(QStringLiteral("新配方"), &strErr), strErr.toStdString());

    Solution flowOnDisk;
    REQUIRE(flowOnDisk.load(dir.path() + QStringLiteral("/flows/AA区圆角.flow.json"), &strErr));
    REQUIRE(flowOnDisk.station(QStringLiteral("工位1")));
    CHECK(flowOnDisk.station(QStringLiteral("工位1"))->strCalibration == QStringLiteral("calib/cal.json"));   // 修复前是空的
}

TEST_CASE("② 复查 R1（C15）: 另存为配方不把更新版本存的流程文件盖成旧格式；Solution::save / RecipeDoc::save 本身就拒") {
    // 20260927 ZJH 原先「不覆盖更新版本」只守在 saveSolutionFile；另存为配方自己调 Solution::save 写流程文件（方案脏时），
    // 把新版本的流程整份盖成本程序的格式——而 saveSolutionFile 的拒绝提示恰好说「或另存为别的文件」，把人引到这条路上
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    Solution sol;
    sol.strName = QStringLiteral("AA区圆角");
    StationDef st;
    st.strName = QStringLiteral("工位1");
    sol.stations << st;
    REQUIRE(QDir().mkpath(dir.path() + QStringLiteral("/flows")));
    const QString strFlowPath = dir.path() + QStringLiteral("/flows/AA区圆角.flow.json");
    {
        // 盘上的流程文件是更新版本的程序存的
        QJsonObject o = sol.toJson();
        o.insert(QStringLiteral("version"), kFileFormatVersion + 1);
        QFile f(strFlowPath);
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write(QJsonDocument(o).toJson());
    }
    QString strErr;
    REQUIRE(sol.setStationCalibration(QStringLiteral("工位1"), QStringLiteral("calib/cal.json"), &strErr));   // 方案脏：另存为会写流程文件
    RecipeManager mgr(sol, QString());
    mgr.setAssembler([](QString*) { return true; }, [](QString*) { return true; }, [](QString*) { return true; });
    mgr.rescan(dir.path());
    CHECK_FALSE(mgr.saveAsRecipe(QStringLiteral("新配方"), &strErr));
    CHECK(strErr.contains(QStringLiteral("更新版本")));
    CHECK(fileFormatVersionOf(strFlowPath) == kFileFormatVersion + 1);   // 文件原样还在，没被盖成旧格式
    // 两个底层存盘函数自己就拒（所有写方案 / 流程 / 配方的出口一次守住）
    QString strSaveErr;
    CHECK_FALSE(sol.save(strFlowPath, &strSaveErr));
    CHECK(strSaveErr.contains(QStringLiteral("请升级程序后再保存")));
    RecipeDoc doc;
    CHECK_FALSE(doc.save(strFlowPath, &strSaveErr));
    CHECK(fileFormatVersionOf(strFlowPath) == kFileFormatVersion + 1);
    // 20260927 ZJH ② 复查 R2（K10）：用户实际碰到的那条路（顶栏保存 / 关窗存盘 = saveSolutionFile）也拒，
    // 而且文案不再把人引向「另存为」——另存为新配方写的仍是同一个流程文件
    Solution solOld;   // 老的整份方案（不是合成产物），目标名也不是 .recipe.json：走 saveSolutionFile 的「老方案原路」分支
    solOld.strName = QStringLiteral("老方案");
    QString strFileErr;
    CHECK_FALSE(saveSolutionFile(solOld, strFlowPath, QString(), &strFileErr));
    CHECK(strFileErr.contains(QStringLiteral("请升级程序后再保存")));
    CHECK_FALSE(strFileErr.contains(QStringLiteral("另存为")));
    CHECK(fileFormatVersionOf(strFlowPath) == kFileFormatVersion + 1);
}

TEST_CASE("R2 回滚: 换型失败时，换型前的未存改动仍算脏——否则关窗不存、进程一退就丢") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    writeSolution(dir.path() + QStringLiteral("/a.json"), QStringLiteral("甲方案"), 1);
    writeSolution(dir.path() + QStringLiteral("/b.json"), QStringLiteral("乙方案"), 2);
    Solution live = Solution::makeDefault();
    live.strName = QStringLiteral("甲方案·有改动");
    makeDirty(live);
    RecipeManager mgr(live, dir.path() + QStringLiteral("/a.json"));
    FakeAssembler fake;
    fake.nBuildFailOnCall = 1;   // 新方案装配失败 → 回滚
    fake.install(mgr);
    mgr.rescan(dir.path());

    QString strErr;
    // AlreadyForked：不先存（这正是改动还留在内存里的那条路）
    CHECK_FALSE(mgr.switchTo(2, &strErr, RecipeManager::UnsavedPolicy::AlreadyForked));
    CHECK(live.strName == QStringLiteral("甲方案·有改动"));   // 回到了换型前的内容
    CHECK(live.isDirty());                                    // 修复前：fromJson 把它清成了"干净"
}

// 20261112 ZJH 遗留修 1：谁和当前这份共用同一份模板版本清单——同流程、同资产目录、那边这个节点还是单模板写法（没存参数也算单模板）
TEST_CASE("leftover1 otherRecipesSharingTemplateHistory: same flow + same asset dir + still single-template there; own asset dir, multi-template and other flows are not listed") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    auto writeRecipe = [&](const QString& strFile, const QString& strName, const QString& strFlow, const QString& strAssetDir, const QString& strTemplates, bool bStore, int nNo) {
        RecipeDoc doc;
        doc.strName = strName;
        doc.strFlow = strFlow;
        doc.nRecipeNo = nNo;
        doc.strAssetDir = strAssetDir;
        if (bStore) {
            quartz::abi::ParamSet ps;
            ps.set(QStringLiteral("templates"), strTemplates);
            doc.mapParams.insert(RecipeDoc::paramKey(QStringLiteral("工位1"), QStringLiteral("匹配")), ps);
        }
        QString strErr;
        REQUIRE_MESSAGE(doc.save(dir.path() + QLatin1Char('/') + strFile, &strErr), strErr.toStdString());
    };
    const QString strMulti = QStringLiteral("[{\"name\":\"正\"},{\"name\":\"反\"}]");
    writeRecipe(QStringLiteral("cur.recipe.json"), QStringLiteral("当前"), QStringLiteral("流程甲"), QString(), QString(), true, 1);
    writeRecipe(QStringLiteral("a.recipe.json"), QStringLiteral("甲"), QStringLiteral("流程甲"), QString(), QString(), true, 2);                 // 共用 assets、单模板：该列
    writeRecipe(QStringLiteral("b.recipe.json"), QStringLiteral("乙"), QStringLiteral("流程甲"), QString(), QString(), false, 3);                // 共用 assets、没存参数（缺省单模板）：该列
    writeRecipe(QStringLiteral("c.recipe.json"), QStringLiteral("丙"), QStringLiteral("流程甲"), QStringLiteral("assets/丙"), QString(), true, 4);   // 自己的资产目录：不列
    writeRecipe(QStringLiteral("d.recipe.json"), QStringLiteral("丁"), QStringLiteral("流程甲"), QString(), strMulti, true, 5);                  // 已经多模板：不列
    writeRecipe(QStringLiteral("e.recipe.json"), QStringLiteral("戊"), QStringLiteral("流程乙"), QString(), QString(), true, 6);                 // 别的流程：不列
    Solution live;
    live.strName = QStringLiteral("当前");
    live.extra.insert(QStringLiteral("flow"), QStringLiteral("流程甲"));
    RecipeManager mgr(live, dir.path() + QStringLiteral("/cur.recipe.json"));
    mgr.rescan(dir.path());
    QStringList lst = mgr.otherRecipesSharingTemplateHistory(QStringLiteral("工位1"), QStringLiteral("匹配"));
    lst.sort();
    QStringList lstWant{QStringLiteral("甲"), QStringLiteral("乙")};
    lstWant.sort();
    CHECK(lst == lstWant);
    // 当前这份用自己的资产目录：没人共用
    live.extra.insert(QStringLiteral("assetDir"), QStringLiteral("assets/当前"));
    CHECK(mgr.otherRecipesSharingTemplateHistory(QStringLiteral("工位1"), QStringLiteral("匹配")).isEmpty());
}

// 20260925 ZJH B2（Ruling B2）：改节点名之前点名——同一流程的其它配方里，谁存着这个节点的参数
TEST_CASE("B2 改名点名: 只列同一流程、非当前、真存着这个节点参数的配方") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    auto writeRecipe = [&](const QString& strFile, const QString& strName, const QString& strFlow, bool bHasCaliper, int nNo) {
        RecipeDoc doc;
        doc.strName = strName;
        doc.strFlow = strFlow;
        doc.nRecipeNo = nNo;
        if (bHasCaliper) {
            quartz::abi::ParamSet ps;
            ps.set(QStringLiteral("threshold"), 33.0);
            doc.mapParams.insert(RecipeDoc::paramKey(QStringLiteral("工位1"), QStringLiteral("卡尺")), ps);
        }
        QString strErr;
        REQUIRE_MESSAGE(doc.save(dir.path() + QLatin1Char('/') + strFile, &strErr), strErr.toStdString());
    };
    writeRecipe(QStringLiteral("cur.recipe.json"), QStringLiteral("当前"), QStringLiteral("AA区圆角"), true, 1);
    writeRecipe(QStringLiteral("a.recipe.json"), QStringLiteral("甲"), QStringLiteral("AA区圆角"), true, 2);    // 该列
    writeRecipe(QStringLiteral("b.recipe.json"), QStringLiteral("乙"), QStringLiteral("AA区圆角"), false, 3);   // 没存这个节点
    writeRecipe(QStringLiteral("c.recipe.json"), QStringLiteral("丙"), QStringLiteral("别的流程"), true, 4);    // 别的流程

    Solution live;
    live.strName = QStringLiteral("当前");
    live.extra.insert(QStringLiteral("flow"), QStringLiteral("AA区圆角"));   // 合成产物的流程名在 extra 里
    RecipeManager mgr(live, dir.path() + QStringLiteral("/cur.recipe.json"));
    mgr.rescan(dir.path());
    const QStringList lst = mgr.otherRecipesHoldingNode(QStringLiteral("工位1"), QStringLiteral("卡尺"));
    CHECK(lst == QStringList{QStringLiteral("甲")});
    CHECK(mgr.otherRecipesHoldingNode(QStringLiteral("工位1"), QStringLiteral("没有这个节点")).isEmpty());
}

// 20260925 ZJH P3 复查 R7：改名守卫只查「存着这个节点参数」的配方，漏了「别的节点引用它」的——
// 配方乙没存卡尺的参数，但乙的判定写着 useNodes=卡尺：改名之后切到乙，判定找不到「卡尺.ok」，每件 NG，却一句提示都没有
// 20261024 ZJH P2-a5：判定的 useNodes 是连线，连线归方案（改名时方案里一起改好）——引用改用配方里的发送模板（非连线，仍按名对号）
TEST_CASE("P3 复查 R7: 改名点名也列出别的节点引用了它的配方（发送模板；连线不算）") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    auto writeRecipe = [&](const QString& strFile, const QString& strName, const QString& strTemplate, int nNo) {
        RecipeDoc doc;
        doc.strName = strName;
        doc.strFlow = QStringLiteral("AA区圆角");
        doc.nRecipeNo = nNo;
        quartz::abi::ParamSet ps;
        ps.set(QStringLiteral("template"), strTemplate);
        doc.mapParams.insert(RecipeDoc::paramKey(QStringLiteral("工位1"), QStringLiteral("发送")), ps);
        quartz::abi::ParamSet psJudge;   // 20261024 ZJH 判定的 useNodes 是连线：配方里写着也不算（老配方才会有）
        psJudge.set(QStringLiteral("useNodes"), QStringLiteral("卡尺"));
        doc.mapParams.insert(RecipeDoc::paramKey(QStringLiteral("工位1"), QStringLiteral("判定")), psJudge);
        QString strErr;
        REQUIRE_MESSAGE(doc.save(dir.path() + QLatin1Char('/') + strFile, &strErr), strErr.toStdString());
    };
    writeRecipe(QStringLiteral("cur.recipe.json"), QStringLiteral("当前"), QStringLiteral("{卡尺.width}"), 1);
    writeRecipe(QStringLiteral("a.recipe.json"), QStringLiteral("甲"), QStringLiteral("W={卡尺.width};X={件定位.x}"), 2);   // 引用了：该列
    writeRecipe(QStringLiteral("b.recipe.json"), QStringLiteral("乙"), QStringLiteral("X={件定位.x}"), 3);                  // 没引用（判定的连线不算）
    writeRecipe(QStringLiteral("c.recipe.json"), QStringLiteral("丙"), QStringLiteral("{卡尺尺.width}"), 4);                // 名字只是前缀相同，不算

    Solution live;
    live.strName = QStringLiteral("当前");
    live.extra.insert(QStringLiteral("flow"), QStringLiteral("AA区圆角"));
    StationDef st;
    st.strName = QStringLiteral("工位1");
    FlowNode cal; cal.strName = QStringLiteral("卡尺"); cal.strType = QStringLiteral("Caliper");
    FlowNode jud; jud.strName = QStringLiteral("判定"); jud.strType = QStringLiteral("Judge");   // 节点类型从当前方案的流程取
    FlowNode snd; snd.strName = QStringLiteral("发送"); snd.strType = QStringLiteral("SendResult");   // 20261024 ZJH 发送模板（非连线）
    st.flow.nodes << cal << jud << snd;
    live.stations << st;
    RecipeManager mgr(live, dir.path() + QStringLiteral("/cur.recipe.json"));
    mgr.rescan(dir.path());
    CHECK(mgr.otherRecipesHoldingNode(QStringLiteral("工位1"), QStringLiteral("卡尺")) == QStringList{QStringLiteral("甲")});
}

// 20260927 ZJH ②-V1：更新版本的程序存的配方读不了，原先在改名点名里被静默跳过——它很可能存着这个节点。
// 列出来并说明没法检查；真正的坏文件照旧跳过，不为它拦住改名
TEST_CASE("②-V1: 改名点名列出更新版本存的配方，坏文件照旧跳过") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    auto writeRecipe = [&](const QString& strFile, const QString& strName, int nNo) {
        RecipeDoc doc;
        doc.strName = strName;
        doc.strFlow = QStringLiteral("AA区圆角");
        doc.nRecipeNo = nNo;
        quartz::abi::ParamSet ps;
        ps.set(QStringLiteral("threshold"), 30);
        doc.mapParams.insert(RecipeDoc::paramKey(QStringLiteral("工位1"), QStringLiteral("卡尺")), ps);
        QString strErr;
        REQUIRE_MESSAGE(doc.save(dir.path() + QLatin1Char('/') + strFile, &strErr), strErr.toStdString());
    };
    writeRecipe(QStringLiteral("cur.recipe.json"), QStringLiteral("当前"), 1);
    writeRecipe(QStringLiteral("new.recipe.json"), QStringLiteral("新版"), 2);
    {
        QFile file(dir.path() + QStringLiteral("/new.recipe.json"));
        REQUIRE(file.open(QIODevice::ReadOnly));
        QJsonObject o = QJsonDocument::fromJson(file.readAll()).object();
        file.close();
        o.insert(QStringLiteral("version"), kFileFormatVersion + 1);
        REQUIRE(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        file.write(QJsonDocument(o).toJson());
    }
    {
        QFile file(dir.path() + QStringLiteral("/bad.recipe.json"));   // 坏文件：不是 JSON
        REQUIRE(file.open(QIODevice::WriteOnly));
        file.write("{ not json");
    }
    Solution live;
    live.strName = QStringLiteral("当前");
    live.extra.insert(QStringLiteral("flow"), QStringLiteral("AA区圆角"));
    RecipeManager mgr(live, dir.path() + QStringLiteral("/cur.recipe.json"));
    mgr.rescan(dir.path());
    const QStringList lst = mgr.otherRecipesHoldingNode(QStringLiteral("工位1"), QStringLiteral("卡尺"));
    REQUIRE(lst.size() == 1);
    CHECK(lst.first().startsWith(QStringLiteral("新版")));
    CHECK(lst.first().contains(QStringLiteral("未能检查")));
}

// 20260927 ZJH ②：改名点名按有效值探引用——别的配方里卡尺没写 imageFrom（靠缺省读「图像源.image」），
// 把「图像源」改名后切到那份配方，卡尺读不到图；带注册表时要把它列出来
// 20261024 ZJH P2-a5（评审次要 1）：反过来了——imageFrom 是连线，连线归方案（改名时方案里一起改写成显式键、所有配方共用），
// 配方里没写它不再是悬空的理由；带注册表按缺省补出来当引用就是误报（改「图像源」名会把每份配方都点一遍）
TEST_CASE("② 改名点名：配方里靠缺省的连线（imageFrom）不算引用——连线归方案") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    auto writeRecipe = [&](const QString& strFile, const QString& strName, int nNo) {
        RecipeDoc doc;
        doc.strName = strName;
        doc.strFlow = QStringLiteral("AA区圆角");
        doc.nRecipeNo = nNo;
        quartz::abi::ParamSet ps;
        ps.set(QStringLiteral("threshold"), 30);   // 卡尺只存了阈值，没写 imageFrom
        doc.mapParams.insert(RecipeDoc::paramKey(QStringLiteral("工位1"), QStringLiteral("卡尺")), ps);
        QString strErr;
        REQUIRE_MESSAGE(doc.save(dir.path() + QLatin1Char('/') + strFile, &strErr), strErr.toStdString());
    };
    writeRecipe(QStringLiteral("cur.recipe.json"), QStringLiteral("当前"), 1);
    writeRecipe(QStringLiteral("b.recipe.json"), QStringLiteral("乙"), 2);
    Solution live;
    live.strName = QStringLiteral("当前");
    live.extra.insert(QStringLiteral("flow"), QStringLiteral("AA区圆角"));
    StationDef st;
    st.strName = QStringLiteral("工位1");
    FlowNode src; src.strName = QStringLiteral("图像源"); src.strType = QStringLiteral("ImageSource");
    FlowNode cal; cal.strName = QStringLiteral("卡尺"); cal.strType = QStringLiteral("Caliper");
    st.flow.nodes << src << cal;
    live.stations << st;
    RecipeManager mgr(live, dir.path() + QStringLiteral("/cur.recipe.json"));
    mgr.rescan(dir.path());
    CHECK(mgr.otherRecipesHoldingNode(QStringLiteral("工位1"), QStringLiteral("图像源")).isEmpty());   // 不带注册表：看不见
    ToolRegistry reg;
    PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), reg);
    CHECK(mgr.otherRecipesHoldingNode(QStringLiteral("工位1"), QStringLiteral("图像源"), &reg).isEmpty());   // 20261024 ZJH P2-a5：带注册表也不算
}

namespace {
// 20261015 ZJH Q13b：把日志接到内存里收审计行（同 TestAlignImport 的做法；结束时复位日志单例并删目录）
struct RecipeAuditCapture {
    struct MemorySink : quartz::foundation::ILogSink {
        void write(const quartz::foundation::LogEntry&, const QString& strLine) override { QMutexLocker l(&mutex); lines.append(strLine); }
        QStringList snapshot() const { QMutexLocker l(&mutex); return lines; }
        mutable QMutex mutex;   // 20261015 ZJH 护 lines
        QStringList lines;      // 20261015 ZJH 收到的行
    };
    RecipeAuditCapture() : strDir(QDir::tempPath() + QStringLiteral("/quartz_recipe_audit_") + QUuid::createUuid().toString(QUuid::WithoutBraces)) {
        QDir().mkpath(strDir);
        quartz::foundation::Logger::instance().resetForTests();
        pMem = std::make_shared<MemorySink>();
        quartz::foundation::Logger::instance().addSink(pMem);
        quartz::foundation::LoggerConfig c;
        c.strDir = strDir;   // 20261015 ZJH 写临时目录（不碰真 audit.log）
        REQUIRE(quartz::foundation::Logger::instance().start(c));
    }
    ~RecipeAuditCapture() {
        quartz::foundation::Logger::instance().resetForTests();
        QDir(strDir).removeRecursively();
    }
    // 20261015 ZJH 审计行（按到达顺序）里带 strWhat 的那些
    QStringList auditLines(const QString& strWhat) {
        REQUIRE(quartz::foundation::Logger::instance().flush());
        QStringList lst;
        for (const QString& line : pMem->snapshot()) {
            if (line.contains(QStringLiteral("audit")) && line.contains(strWhat)) lst << line;
        }
        return lst;
    }
    QString strDir;
    std::shared_ptr<MemorySink> pMem;
};
}   // namespace

TEST_CASE("Q13b switch audit: switched is recorded only after success; a failed build records the rollback; a load failure records nothing") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    writeSolution(dir.path() + QStringLiteral("/a.json"), QStringLiteral("甲方案"), 1);
    writeSolution(dir.path() + QStringLiteral("/b.json"), QStringLiteral("乙方案"), 2);
    {
        QFile f(dir.path() + QStringLiteral("/c.json"));
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write(R"({"name":"坏方案","recipeNo":3,"stations":[]})");   // 20261015 ZJH 进得了方案库，装载器读它时失败
    }
    RecipeAuditCapture cap;
    Solution live = Solution::makeDefault();
    RecipeManager mgr(live, dir.path() + QStringLiteral("/a.json"));
    FakeAssembler fake;
    fake.install(mgr);
    mgr.setLoader([](const QString& strPath, Solution* pOut, QString* pErr) {
        if (strPath.endsWith(QStringLiteral("c.json"))) {
            if (pErr) *pErr = QStringLiteral("broken");
            return false;
        }
        return pOut->load(strPath, pErr);
    });
    mgr.setStartupStore(dir.path() + QStringLiteral("/config/recipes.json"));
    mgr.rescan(dir.path());
    QString strErr;
    // 20261015 ZJH ① 装配失败、回滚成了：没有「切换方案」，有一条「换型失败（已回滚到 a.json）」
    fake.nBuildFailOnCall = 1;
    CHECK_FALSE(mgr.switchTo(2, &strErr));
    CHECK(mgr.lastSwitchFailure() == RecipeManager::SwitchFailure::Build);
    CHECK(mgr.lastRollbackOk());
    CHECK(cap.auditLines(QStringLiteral("切换方案")).isEmpty());
    const QStringList lstFail = cap.auditLines(QStringLiteral("换型失败"));
    REQUIRE(lstFail.size() == 1);
    CHECK(lstFail.first().contains(QStringLiteral("已回滚到 a.json")));
    {
        RecipeStartup stFail;   // 20261015 ZJH 失败的换型不记「上次」
        REQUIRE(readRecipeStartup(dir.path() + QStringLiteral("/config/recipes.json"), &stFail, &strErr));
        CHECK(stFail.strLastFile.isEmpty());
    }
    // 20261015 ZJH ② 读不进：不停线，什么都不记
    CHECK_FALSE(mgr.switchTo(3, &strErr));
    CHECK(mgr.lastSwitchFailure() == RecipeManager::SwitchFailure::Load);
    CHECK(cap.auditLines(QStringLiteral("换型失败")).size() == 1);
    // 20261015 ZJH ③ 成了：记一条「切换方案」，「上次配方」记下 b.json
    fake.nBuildFailOnCall = -1;
    REQUIRE(mgr.switchTo(2, &strErr));
    CHECK(cap.auditLines(QStringLiteral("切换方案")).size() == 1);
    RecipeStartup st;
    REQUIRE(readRecipeStartup(dir.path() + QStringLiteral("/config/recipes.json"), &st, &strErr));
    CHECK(st.strLastFile == QStringLiteral("b.json"));
    // 20261015 ZJH ④ 设缺省 / 取消缺省（记审计「设缺省配方」）
    REQUIRE(mgr.setDefaultRecipe(dir.path() + QStringLiteral("/a.json"), &strErr));
    CHECK(mgr.defaultRecipeFile() == QStringLiteral("a.json"));
    REQUIRE(mgr.setDefaultRecipe(QString(), &strErr));
    CHECK(mgr.defaultRecipeFile().isEmpty());
    CHECK(cap.auditLines(QStringLiteral("设缺省配方")).size() == 2);
    REQUIRE(readRecipeStartup(dir.path() + QStringLiteral("/config/recipes.json"), &st, &strErr));
    CHECK(st.strLastFile == QStringLiteral("b.json"));   // 20261015 ZJH 设缺省不动「上次」
}

TEST_CASE("Q13b catalog in the manager: a rescan pins numbers into the files and drops the ones it cannot pin") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    writeSolution(dir.path() + QStringLiteral("/a.json"), QStringLiteral("甲方案"), 0);
    writeSolution(dir.path() + QStringLiteral("/b.json"), QStringLiteral("乙方案"), 0);
    {
        QFile f(dir.path() + QStringLiteral("/a.layout.json"));   // 20261015 ZJH 旁挂文件：不进方案库
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write(R"({"screens":[]})");
    }
    RecipeAuditCapture cap;
    Solution live = Solution::makeDefault();
    RecipeManager mgr(live, dir.path() + QStringLiteral("/a.json"));
    QSignalSpy spy(&mgr, &RecipeManager::catalogChanged);
    mgr.rescan(dir.path());
    CHECK(spy.count() == 1);
    REQUIRE(mgr.recipeCount() == 2);
    CHECK(mgr.recipes().at(0).bExplicitNo);
    CHECK(cap.auditLines(QStringLiteral("配方编号固化")).size() == 1);
    mgr.rescan(dir.path());   // 20261015 ZJH 再扫：都写死了，不再写、不再记
    CHECK(cap.auditLines(QStringLiteral("配方编号固化")).size() == 1);
    CHECK(mgr.currentRecipeNo() == 1);
}

TEST_CASE("Q13b a pinned number survives saving the whole-file solution that was loaded before the scan pinned it") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strA = dir.path() + QStringLiteral("/a.json");                // 20261015 ZJH 开机装的那一份
    writeSolution(strA, QStringLiteral("甲方案"), 0);                              // 20261015 ZJH 老式整份方案、没写号（升级后第一次开机）
    writeSolution(dir.path() + QStringLiteral("/b.json"), QStringLiteral("乙方案"), 0);
    Solution live;                                                                // 20261015 ZJH 开机：先读进内存（此刻文件里还没有号）
    QString strErr;
    REQUIRE(live.load(strA, &strErr));
    RecipeManager mgr(live, strA);
    mgr.rescan(dir.path());                                                       // 20261015 ZJH 再扫方案库：号写进文件
    REQUIRE(mgr.currentRecipeNo() == 1);
    CHECK_FALSE(live.isDirty());                                                  // 20261015 ZJH 补号不算改动（盘上已经是这个号）
    // 20261015 ZJH 关窗「脏则存」与换型前存盘走的同一个出口：老式整份方案整份重写
    REQUIRE(saveSolutionFile(live, strA, dir.path() + QStringLiteral("/flows"), &strErr));
    RecipeInfo info;
    REQUIRE(readRecipeInfo(strA, &info, &strErr));
    CHECK(info.nRecipeNo == 1);                                                   // 20261015 ZJH 号还在（原来被内存里那份没号的方案整份盖掉）
}

TEST_CASE("Q13b review B-I3: a recipe whose number cannot be written stays out of the library, is named in the scan errors, and the pin audit lists the rest under 系统") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    writeSolution(dir.path() + QStringLiteral("/a.json"), QStringLiteral("甲方案"), 0);
    writeSolution(dir.path() + QStringLiteral("/b.json"), QStringLiteral("乙方案"), 0);
    const QString strB = dir.path() + QStringLiteral("/b.json");   // 20261015 ZJH 只读：号写不进
    REQUIRE(QFile::setPermissions(strB, QFileDevice::ReadOwner | QFileDevice::ReadUser));
    RecipeAuditCapture cap;
    Solution live = Solution::makeDefault();
    RecipeManager mgr(live, dir.path() + QStringLiteral("/a.json"));
    mgr.rescan(dir.path());
    QFile::setPermissions(strB, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ReadUser | QFileDevice::WriteUser);   // 20261015 ZJH 先还原（失败也要删得掉临时目录）
    CHECK(mgr.recipeCount() == 1);                           // 20261015 ZJH 只剩 a
    REQUIRE(mgr.recipes().size() == 1);
    CHECK(mgr.recipes().first().strPath.endsWith(QStringLiteral("/a.json")));
    bool bNamed = false;                                     // 20261015 ZJH 扫描错误里点名乙方案
    for (const QString& strE : mgr.scanErrors()) bNamed = bNamed || strE.contains(QStringLiteral("乙方案"));
    CHECK(bNamed);
    const QStringList lstPin = cap.auditLines(QStringLiteral("配方编号固化"));
    REQUIRE(lstPin.size() == 1);
    CHECK(lstPin.first().contains(QStringLiteral("a.json")));
    CHECK_FALSE(lstPin.first().contains(QStringLiteral("b.json")));
    CHECK(lstPin.first().contains(QStringLiteral("系统")));  // 20261015 ZJH A-M10：记在「系统」头上
}

TEST_CASE("Q13b review A-C1: with the owner record in the startup store an Explorer copy never takes the original's number, nothing is rewritten, and renumbering the copy resolves it") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strA = dir.path() + QStringLiteral("/a.json");   // 20261015 ZJH 原件
    writeSolution(strA, QStringLiteral("甲方案"), 0);
    writeSolution(dir.path() + QStringLiteral("/b.json"), QStringLiteral("乙方案"), 0);
    const QString strStore = dir.path() + QStringLiteral("/config/recipes.json");
    RecipeAuditCapture cap;
    Solution live = Solution::makeDefault();
    RecipeManager mgr(live, strA);
    mgr.setStartupStore(strStore);
    mgr.rescan(dir.path());                                        // 20261015 ZJH a = 1、b = 2 写死，归属记录写进配置
    REQUIRE(mgr.currentRecipeNo() == 1);
    RecipeStartup st;
    QString strErr;
    REQUIRE(readRecipeStartup(strStore, &st, &strErr));
    CHECK(st.mapOwners.value(1) == QStringLiteral("a.json"));
    // 20261015 ZJH 资源管理器里拷一份原件：「a - 副本.json」排在原件前面、也写着 1 号
    const QString strCopy = dir.path() + QStringLiteral("/a - 副本.json");
    REQUIRE(QFile::copy(strA, strCopy));
    QFile fCopy(strCopy);
    REQUIRE(fCopy.open(QIODevice::ReadOnly));
    const QByteArray bytesCopy = fCopy.readAll();                  // 20261015 ZJH 拷贝的原文
    fCopy.close();
    QFile fA(strA);
    REQUIRE(fA.open(QIODevice::ReadOnly));
    const QByteArray bytesA = fA.readAll();                        // 20261015 ZJH 原件的原文
    fA.close();
    mgr.rescan(dir.path());
    CHECK(mgr.currentRecipeNo() == 1);                             // 20261015 ZJH 原件留住 1 号
    CHECK(mgr.currentPlcRecipeNo() == 1);
    CHECK(mgr.recipeCount() == 2);                                 // 20261015 ZJH 拷贝不算（临时号）
    int nTemp = 0;                                                 // 20261015 ZJH 拷贝的临时号
    for (const RecipeInfo& info : mgr.recipes()) {
        if (info.strPath.endsWith(QStringLiteral("a - 副本.json"))) {
            CHECK(info.bNoConflict);
            nTemp = info.nRecipeNo;
        }
    }
    CHECK(nTemp == 3);                                             // 20261015 ZJH 1、2 被占：临时号 3
    CHECK_FALSE(mgr.plcRecipeNoUsable(nTemp));
    CHECK_FALSE(mgr.scanErrors().isEmpty());                       // 20261015 ZJH 每次扫描都报
    REQUIRE(fCopy.open(QIODevice::ReadOnly));
    CHECK(fCopy.readAll() == bytesCopy);                           // 20261015 ZJH 拷贝没被改写
    fCopy.close();
    REQUIRE(fA.open(QIODevice::ReadOnly));
    CHECK(fA.readAll() == bytesA);                                 // 20261015 ZJH 原件也没被改写
    fA.close();
    mgr.rescan(dir.path());                                        // 20261015 ZJH 再扫：仍报（直到有人处理）
    CHECK_FALSE(mgr.scanErrors().isEmpty());
    // 20261015 ZJH 「重新分号」只给撞号的；给拷贝分一个新号写死
    CHECK_FALSE(mgr.renumberRecipe(strA, &strErr));                // 20261015 ZJH 原件不给改号
    REQUIRE(mgr.renumberRecipe(strCopy, &strErr));
    CHECK(mgr.scanErrors().isEmpty());
    CHECK(mgr.recipeCount() == 3);
    int nCopyNo = 0;                                               // 20261015 ZJH 拷贝的新号
    for (const RecipeInfo& info : mgr.recipes()) {
        if (info.strPath.endsWith(QStringLiteral("a - 副本.json"))) {
            CHECK_FALSE(info.bNoConflict);
            nCopyNo = info.nRecipeNo;
        }
    }
    CHECK(nCopyNo == 3);
    CHECK(mgr.plcRecipeNoUsable(3));
    CHECK(cap.auditLines(QStringLiteral("配方重新分号")).size() == 1);
}

TEST_CASE("Q13b review B-I4: a failing precheck neither stops the line nor touches the running solution, and sees the target") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    writeSolution(dir.path() + QStringLiteral("/a.json"), QStringLiteral("甲方案"), 1);
    writeSolution(dir.path() + QStringLiteral("/b.json"), QStringLiteral("乙方案"), 2);
    Solution live = Solution::makeDefault();
    live.strName = QStringLiteral("甲方案");
    RecipeManager mgr(live, dir.path() + QStringLiteral("/a.json"));
    FakeAssembler fake;
    fake.install(mgr);
    QString strSeen;   // 20261015 ZJH 预检看到的方案名
    mgr.setPrecheck([&strSeen](const Solution& next, QString* pErr) {
        strSeen = next.strName;
        if (pErr) *pErr = QStringLiteral("通道冲突");
        return false;
    });
    mgr.rescan(dir.path());
    QString strErr;
    CHECK_FALSE(mgr.switchTo(2, &strErr));
    CHECK(mgr.lastSwitchFailure() == RecipeManager::SwitchFailure::Precheck);
    CHECK(fake.nStop == 0);                                  // 20261015 ZJH 没停线
    CHECK(fake.nBuild == 0);
    CHECK(live.strName == QStringLiteral("甲方案"));          // 20261015 ZJH 活的方案没动
    CHECK(strSeen == QStringLiteral("乙方案"));               // 20261015 ZJH 预检拿到的是目标
    CHECK(strErr.contains(QStringLiteral("产线没停")));
    CHECK(strErr.contains(QStringLiteral("通道冲突")));
}

TEST_CASE("Q13b review A-M4: an unreadable recipes.json is never rewritten - not by a switch, not by setting the default, not by a rescan") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    writeSolution(dir.path() + QStringLiteral("/a.json"), QStringLiteral("甲方案"), 1);
    writeSolution(dir.path() + QStringLiteral("/b.json"), QStringLiteral("乙方案"), 2);
    const QString strStore = dir.path() + QStringLiteral("/config/recipes.json");
    QDir().mkpath(dir.path() + QStringLiteral("/config"));
    const QByteArray bytesBroken = "{ \"default\": \"a.json\", broken";   // 20261015 ZJH 坏了的配置（缺省还在里面）
    {
        QFile f(strStore);
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write(bytesBroken);
    }
    Solution live = Solution::makeDefault();
    RecipeManager mgr(live, dir.path() + QStringLiteral("/a.json"));
    FakeAssembler fake;
    fake.install(mgr);
    mgr.setStartupStore(strStore);
    mgr.rescan(dir.path());
    QString strErr;
    REQUIRE(mgr.switchTo(2, &strErr));                       // 20261015 ZJH 换型照样成（只是「上次」记不下）
    CHECK_FALSE(mgr.setDefaultRecipe(dir.path() + QStringLiteral("/b.json"), &strErr));   // 20261015 ZJH 设缺省拒绝
    CHECK_FALSE(strErr.isEmpty());
    QFile f(strStore);
    REQUIRE(f.open(QIODevice::ReadOnly));
    CHECK(f.readAll() == bytesBroken);                       // 20261015 ZJH 一个字节都没被重写
}

TEST_CASE("Q13b review A-C2: the boot fallback placeholder is never saved over recipes/default.json and cannot be saved as a recipe") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strDefault = dir.path() + QStringLiteral("/default.json");   // 20261015 ZJH 一份好配方
    writeSolution(strDefault, QStringLiteral("好配方"), 1);
    QFile fD(strDefault);
    REQUIRE(fD.open(QIODevice::ReadOnly));
    const QByteArray bytesDefault = fD.readAll();
    fD.close();
    Solution placeholder = Solution::makeEmpty(QStringLiteral("（开机配方装不上）"));
    markBootFallback(placeholder);
    placeholder.markDirty();                                 // 20261015 ZJH 有人在上面改过
    QString strErr;
    CHECK_FALSE(saveSolutionFile(placeholder, strDefault, dir.path() + QStringLiteral("/flows"), &strErr));
    CHECK_FALSE(strErr.isEmpty());
    REQUIRE(fD.open(QIODevice::ReadOnly));
    CHECK(fD.readAll() == bytesDefault);                     // 20261015 ZJH 好配方一个字节都没变
    fD.close();
    // 20261015 ZJH 往返（换型失败回滚走 toJson / fromJson）之后标记还在
    Solution back;
    REQUIRE(back.fromJson(placeholder.toJson(), &strErr));
    CHECK(isBootFallback(back));
    // 20261015 ZJH 另存为配方也拒绝
    RecipeManager mgr(placeholder, QString());
    mgr.rescan(dir.path());
    CHECK_FALSE(mgr.saveAsRecipe(QStringLiteral("新配方"), &strErr));
    CHECK_FALSE(QFileInfo::exists(dir.path() + QStringLiteral("/新配方.recipe.json")));
}

TEST_CASE("Q13b review A-M8: peeking a solution file for its link section reads a whole-file solution's own and a recipe's flow's; a broken file gives nothing") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strFlowDir = dir.path() + QStringLiteral("/flows");   // 20261015 ZJH 流程目录
    QDir().mkpath(strFlowDir);
    const auto writeText = [](const QString& strPath, const QByteArray& bytes) {   // 20261015 ZJH 写一份文件
        QFile f(strPath);
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write(bytes);
    };
    writeText(dir.path() + QStringLiteral("/whole.json"), R"({"name":"整份","stations":[],"link":{"role":"slave","listenPort":7001}})");
    writeText(dir.path() + QStringLiteral("/r.recipe.json"), R"({"name":"配方","flow":"线体"})");
    writeText(strFlowDir + QLatin1Char('/') + RecipeDoc::flowFileName(QStringLiteral("线体")), R"({"name":"线体","stations":[],"link":{"role":"slave","listenPort":7002}})");
    writeText(dir.path() + QStringLiteral("/bad.json"), "{ broken");
    CHECK(peekSolutionLink(dir.path() + QStringLiteral("/whole.json"), strFlowDir).value(QStringLiteral("listenPort")).toInt() == 7001);
    CHECK(peekSolutionLink(dir.path() + QStringLiteral("/r.recipe.json"), strFlowDir).value(QStringLiteral("listenPort")).toInt() == 7002);   // 20261015 ZJH 配方：看它引用的流程
    CHECK(peekSolutionLink(dir.path() + QStringLiteral("/bad.json"), strFlowDir).isEmpty());
}

TEST_CASE("Q13b review A-C1: when the running recipe loses a number conflict its temporary number is not written into the solution in memory") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strA = dir.path() + QStringLiteral("/a.json");          // 20261015 ZJH 正在跑的那份（1 号）
    writeSolution(strA, QStringLiteral("甲方案"), 1);
    writeSolution(dir.path() + QStringLiteral("/0.json"), QStringLiteral("拷贝"), 1);   // 20261015 ZJH 也写着 1 号、排在前面；没有归属记录：谁都不留
    Solution live;
    QString strErr;
    REQUIRE(live.load(strA, &strErr));
    RecipeManager mgr(live, strA);
    mgr.rescan(dir.path());
    CHECK(mgr.currentPlcRecipeNo() == 0);                                  // 20261015 ZJH 临时号不报给 PLC
    CHECK(mgr.currentRecipeNo() != 1);                                     // 20261015 ZJH 界面用的是临时号
    CHECK(live.extra.value(QStringLiteral("recipeNo")).toInt() == 1);      // 20261015 ZJH 内存里还是文件里的 1（临时号不写进去，存盘不会把它写进文件）
}

// 20261027 ZJH A3（计划 §3 Q8、设计 2026-10-27-quartz-a3-sample-library-design.md 裁定 A3-7）：照抄新配方时 AI 工具的交付包目录不照抄（新配方「还没有模型」）、区域与阈值照抄
TEST_CASE("A3 new recipe copy: the AI tool's model directory is not copied, its region and threshold are") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    Solution sol;
    sol.strName = QStringLiteral("AI 方案");
    StationDef st;
    st.strName = QStringLiteral("工位1");
    FlowNode node;
    node.strName = QStringLiteral("分类");
    node.strType = QStringLiteral("DlClassify");
    node.params.set(QStringLiteral("modelDir"), QStringLiteral("D:/packages/cls_v3"));
    node.params.set(QStringLiteral("prevModelDir"), QStringLiteral("D:/packages/cls_v2"));   // 20261027 ZJH A4-5：上一版也不照抄
    node.params.set(QStringLiteral("region"), QStringLiteral("rect"));
    node.params.set(QStringLiteral("roi"), QVariantMap{{QStringLiteral("r1"), 10.0}, {QStringLiteral("c1"), 20.0}, {QStringLiteral("r2"), 110.0}, {QStringLiteral("c2"), 220.0}});
    node.params.set(QStringLiteral("confidenceMin"), 0.75);
    st.flow.nodes << node;
    sol.stations << st;
    RecipeManager mgr(sol, QString());
    mgr.setAssembler([](QString*) { return true; }, [](QString*) { return true; }, [](QString*) { return true; });
    mgr.rescan(dir.path());
    QString strErr;
    QString strNewPath;
    REQUIRE_MESSAGE(mgr.saveAsRecipe(QStringLiteral("φ8"), &strErr, RecipeManager::RecipeStart::CopyCurrent, &strNewPath), strErr.toStdString());
    RecipeDoc doc;
    REQUIRE(doc.load(strNewPath, &strErr));
    const quartz::abi::ParamSet ps = doc.mapParams.value(QStringLiteral("工位1/分类"));
    CHECK(ps.value(QStringLiteral("modelDir")).toString().isEmpty());
    CHECK(ps.value(QStringLiteral("prevModelDir")).toString().isEmpty());
    CHECK(ps.value(QStringLiteral("region")).toString() == QStringLiteral("rect"));
    CHECK(ps.value(QStringLiteral("roi")).toMap().value(QStringLiteral("c2")).toDouble() == doctest::Approx(220.0));
    CHECK(ps.value(QStringLiteral("confidenceMin")).toDouble() == doctest::Approx(0.75));
    // 20261027 ZJH 当前方案（旧配方那份）不动
    CHECK(sol.stations.value(0).flow.nodes.value(0).params.value(QStringLiteral("modelDir")).toString() == QStringLiteral("D:/packages/cls_v3"));
}

// 20261028 ZJH P3-b2 评审：配方列表行首状态图标——撞号 > 正在跑 > 缺省 > 普通
TEST_CASE("P3-b2 recipe row icon: conflict beats running beats default beats plain") {
    using namespace quartz::ui;
    CHECK(QString::fromLatin1(recipeRowIconName(true, true, true)) == QString::fromLatin1(icons::kAlarm));
    CHECK(QString::fromLatin1(recipeRowIconName(false, true, true)) == QString::fromLatin1(icons::kPlay));
    CHECK(QString::fromLatin1(recipeRowIconName(false, false, true)) == QString::fromLatin1(icons::kStar));
    CHECK(QString::fromLatin1(recipeRowIconName(false, false, false)) == QString::fromLatin1(icons::kRecipe));
}

namespace {   // 20261029 ZJH 本文件内的小工具
// 20261029 ZJH 全仓审核 A2-6 / A2-14：读一个文件的全部字节（不在 = 空）
QByteArray mgrFileBytes(const QString& strPath) {
    QFile f(strPath);                                  // 20261029 ZJH 要读的文件
    if (!f.open(QIODevice::ReadOnly)) return {};       // 20261029 ZJH 打不开：当空
    return f.readAll();                                // 20261029 ZJH 全部字节
}
// 20261029 ZJH 全仓审核 A2-6：写一个文件（建不了就让用例当场失败）
void mgrWriteFile(const QString& strPath, const QByteArray& baContent) {
    QFile f(strPath);                                  // 20261029 ZJH 要写的文件
    REQUIRE(f.open(QIODevice::WriteOnly));             // 20261029 ZJH 打不开：用例前提不成立
    f.write(baContent);                                // 20261029 ZJH 写内容
}
// 20261029 ZJH 全仓审核 A2-6：一份老的整份方案——工位1：图像源 → 卡尺
Solution topoSolution(const QString& strName) {
    Solution sol;                                      // 20261029 ZJH 老的整份方案（不是合成产物）
    sol.strName = strName;                             // 20261029 ZJH 名字 = 另存为时的流程名
    StationDef st;                                     // 20261029 ZJH 一个工位
    st.strName = QStringLiteral("工位1");   // 20261029 ZJH 工位名
    FlowNode src;                                      // 20261029 ZJH 图像源
    src.strName = QStringLiteral("图像源");   // 20261029 ZJH 节点名
    src.strType = QStringLiteral("ImageSource");   // 20261029 ZJH 类型：图像源
    FlowNode cal;                                      // 20261029 ZJH 卡尺
    cal.strName = QStringLiteral("卡尺");   // 20261029 ZJH 节点名
    cal.strType = QStringLiteral("Caliper");   // 20261029 ZJH 类型：卡尺
    st.flow.nodes << src << cal;   // 20261029 ZJH 两个节点进工位
    st.flow.edges << FlowEdge{QStringLiteral("图像源"), QStringLiteral("卡尺"), QString()};   // 20261029 ZJH 一条边
    sol.stations << st;   // 20261029 ZJH 工位进方案
    return sol;                                        // 20261029 ZJH 交回
}
// 20261029 ZJH 全仓审核 A2-6：装配器三件事都放行（另存为 / 删除 / 改名用不到它们，但 rescan 之外的入口要求注入过）
void installNoopAssembler(RecipeManager& mgr) {
    mgr.setAssembler([](QString*) { return true; }, [](QString*) { return true; }, [](QString*) { return true; });   // 20261029 ZJH 停 / 装 / 起都放行
}
}   // namespace

// 20261029 ZJH 全仓审核 A2-6（重要）：老的整份方案另存为配方时，盘上已有同名流程原来不问来历就沿用（不脏）或覆盖（脏）——
// 那份可能是这份方案以前的拓扑（新加的节点在合成时被当成「流程里已不存在」丢掉，新配方少一步检测），
// 也可能是另一份同名方案的（覆盖了，挂在它上面的配方全换成这份的拓扑）。现在先比两边的拓扑，不一致就拒绝并请用户改名
TEST_CASE("A2-6 save as recipe: an old whole-file solution neither reuses nor overwrites a same-name flow whose topology differs; a matching one is reused") {
    QTemporaryDir dir;                                                // 20261029 ZJH 临时方案目录
    REQUIRE(dir.isValid());   // 20261029 ZJH 临时目录建成了（前提）
    Solution sol = topoSolution(QStringLiteral("S"));                 // 20261029 ZJH 当前跑的老方案 S
    RecipeManager mgr(sol, QString());   // 20261029 ZJH 管理器：当前方案没有文件路径（另存为用不到）
    installNoopAssembler(mgr);   // 20261029 ZJH 装配器三件事放行
    mgr.rescan(dir.path());   // 20261029 ZJH 扫方案目录（另存为 / 删除 / 改名按它拼路径）
    QString strErr;                                                   // 20261029 ZJH 原因
    REQUIRE_MESSAGE(mgr.saveAsRecipe(QStringLiteral("R1"), &strErr), strErr.toStdString());   // 20261029 ZJH 第一次：流程还不在，写出
    const QString strFlowPath = dir.path() + QStringLiteral("/flows/S.flow.json");            // 20261029 ZJH S 的流程
    const QByteArray baFlow = mgrFileBytes(strFlowPath);              // 20261029 ZJH 盘上流程的原字节
    REQUIRE_FALSE(baFlow.isEmpty());   // 20261029 ZJH 前提：流程写出来了

    SUBCASE("情形一：S 上加了节点 N 并存过盘（不脏）再另存为——拒绝并请改名，不沿用旧流程") {
        FlowNode n;                                                   // 20261029 ZJH 新加的检测节点
        n.strName = QStringLiteral("N");   // 20261029 ZJH 节点名
        n.strType = QStringLiteral("Caliper");   // 20261029 ZJH 类型：卡尺
        sol.stations[0].flow.nodes << n;   // 20261029 ZJH 加进工位
        sol.clearDirty();                                             // 20261029 ZJH 存过 S.json：不脏
        CHECK_FALSE(mgr.saveAsRecipe(QStringLiteral("R2"), &strErr));   // 20261029 ZJH 拒绝另存
        CHECK(strErr.contains(QStringLiteral("结构")));   // 20261029 ZJH 原因说的是结构不同
        CHECK(strErr.contains(QStringLiteral("改个名")));   // 20261029 ZJH 给出路：改名
        CHECK_FALSE(QFileInfo::exists(dir.path() + QStringLiteral("/R2.recipe.json")));   // 20261029 ZJH 新配方没写
        CHECK(mgrFileBytes(strFlowPath) == baFlow);                   // 20261029 ZJH 流程一个字节没动
    }
    SUBCASE("情形二：另一份同名方案（拓扑不同）脏着另存为——不覆盖别人的流程") {
        Solution other = topoSolution(QStringLiteral("S"));           // 20261029 ZJH 资源管理器里拷出来改过的那份
        other.stations[0].strName = QStringLiteral("工位甲");   // 20261029 ZJH 工位名不同 = 拓扑不同
        other.markDirty();                                            // 20261029 ZJH 脏着：原来会整份覆盖流程
        RecipeManager mgr2(other, QString());   // 20261029 ZJH 另一份方案的管理器
        installNoopAssembler(mgr2);   // 20261029 ZJH 装配器三件事放行
        mgr2.rescan(dir.path());   // 20261029 ZJH 扫方案目录
        CHECK_FALSE(mgr2.saveAsRecipe(QStringLiteral("R3"), &strErr));   // 20261029 ZJH 拒绝另存
        CHECK(strErr.contains(QStringLiteral("结构")));   // 20261029 ZJH 原因说的是结构不同
        CHECK_FALSE(QFileInfo::exists(dir.path() + QStringLiteral("/R3.recipe.json")));   // 20261029 ZJH 配方也没写
        CHECK(mgrFileBytes(strFlowPath) == baFlow);                   // 20261029 ZJH 别人的流程没被盖
    }
    SUBCASE("连线不同也算结构不同") {
        sol.stations[0].flow.edges.clear();                           // 20261029 ZJH 拆掉唯一的边
        CHECK_FALSE(mgr.saveAsRecipe(QStringLiteral("R4"), &strErr));   // 20261029 ZJH 拒绝另存
        CHECK(mgrFileBytes(strFlowPath) == baFlow);   // 20261029 ZJH 流程一个字节没动
    }
    SUBCASE("群组不同也算结构不同") {
        setFlowGroups(sol.stations[0].flow, {FlowGroup{QStringLiteral("组合"), {QStringLiteral("图像源"), QStringLiteral("卡尺")}}});   // 20261029 ZJH 当前多一个群组
        CHECK_FALSE(mgr.saveAsRecipe(QStringLiteral("R5"), &strErr));   // 20261029 ZJH 拒绝另存
        CHECK(mgrFileBytes(strFlowPath) == baFlow);   // 20261029 ZJH 流程一个字节没动
    }
    SUBCASE("节点类型不同也算结构不同") {
        sol.stations[0].flow.nodes[1].strType = QStringLiteral("Blob");   // 20261029 ZJH 同名节点换了工具
        CHECK_FALSE(mgr.saveAsRecipe(QStringLiteral("R6"), &strErr));   // 20261029 ZJH 拒绝另存
    }
    SUBCASE("拓扑相同、只改了参数与位置：沿用盘上的流程，不脏就一个字节都不碰") {
        sol.stations[0].flow.nodes[1].params.set(QStringLiteral("threshold"), 33);   // 20261029 ZJH 参数：配方层的事
        sol.stations[0].flow.nodes[1].dPosX = 120.0;                                  // 20261029 ZJH 位置：不算拓扑
        REQUIRE_MESSAGE(mgr.saveAsRecipe(QStringLiteral("R7"), &strErr), strErr.toStdString());   // 20261029 ZJH 拓扑相同：另存成功
        CHECK(mgrFileBytes(strFlowPath) == baFlow);   // 20261029 ZJH 流程一个字节没动
    }
}

// 20261029 ZJH 全仓审核 A2-7（重要）：另存为配方写流程前过一遍流程名——自带的 t1_demo.json 名字里有 6 个「/」，原来 mkpath 在 flows 下
// 开出嵌套子目录（改工位名时 otherFlowsHaveStation 看不见它）；名字带「:」在 Windows 上写成 NTFS 备用数据流
TEST_CASE("A2-7 save as recipe: a flow name that cannot be a file name is refused before anything is written") {
    QTemporaryDir dir;                                                // 20261029 ZJH 临时方案目录
    REQUIRE(dir.isValid());   // 20261029 ZJH 临时目录建成了（前提）
    Solution sol = topoSolution(QStringLiteral("T1 示例（浓度/直径/OCR）"));   // 20261029 ZJH 名字带斜杠（同 t1_demo.json）
    RecipeManager mgr(sol, QString());   // 20261029 ZJH 管理器：当前方案没有文件路径（另存为用不到）
    installNoopAssembler(mgr);   // 20261029 ZJH 装配器三件事放行
    mgr.rescan(dir.path());   // 20261029 ZJH 扫方案目录（另存为 / 删除 / 改名按它拼路径）
    QString strErr;                                                   // 20261029 ZJH 原因
    CHECK_FALSE(mgr.saveAsRecipe(QStringLiteral("R1"), &strErr));   // 20261029 ZJH 拒绝另存
    CHECK(strErr.contains(QStringLiteral("当不了文件名")));   // 20261029 ZJH 原因点名名字当不了文件名
    CHECK_FALSE(QFileInfo::exists(dir.path() + QStringLiteral("/flows/T1 示例（浓度")));   // 20261029 ZJH 没开出子目录
    CHECK_FALSE(QFileInfo::exists(dir.path() + QStringLiteral("/R1.recipe.json")));      // 20261029 ZJH 配方也没写
    sol.strName = QStringLiteral("A:B");                              // 20261029 ZJH 带冒号
    CHECK_FALSE(mgr.saveAsRecipe(QStringLiteral("R2"), &strErr));   // 20261029 ZJH 拒绝另存
    CHECK(strErr.contains(QStringLiteral("当不了文件名")));   // 20261029 ZJH 原因点名名字当不了文件名
    CHECK_FALSE(QFileInfo::exists(dir.path() + QStringLiteral("/flows/A")));             // 20261029 ZJH 没写成备用数据流的宿主文件
    CHECK_FALSE(QFileInfo::exists(dir.path() + QStringLiteral("/R2.recipe.json")));   // 20261029 ZJH 配方也没写
}

// 20261029 ZJH 全仓审核 A2-12（次要）：给正在跑的老格式方案改名，原来只改文件里的 name，内存里还是旧名——下次存盘整份写出，名字又回去了
TEST_CASE("A2-12 rename recipe: renaming the running whole-file solution renames it in memory too, so the next save keeps the new name") {
    QTemporaryDir dir;                                                // 20261029 ZJH 临时方案目录
    REQUIRE(dir.isValid());   // 20261029 ZJH 临时目录建成了（前提）
    const QStringList lst = makeRecipeDir(dir.path(), 2);             // 20261029 ZJH 两份老格式方案
    Solution live;                                                    // 20261029 ZJH 正在跑的就是第 1 份
    QString strErr;                                                   // 20261029 ZJH 原因
    REQUIRE_MESSAGE(live.load(lst.at(0), &strErr), strErr.toStdString());   // 20261029 ZJH 读进第 1 份
    RecipeManager mgr(live, lst.at(0));   // 20261029 ZJH 管理器：正在跑第 1 份
    installNoopAssembler(mgr);   // 20261029 ZJH 装配器三件事放行
    mgr.rescan(dir.path());   // 20261029 ZJH 扫方案目录（另存为 / 删除 / 改名按它拼路径）
    REQUIRE(mgr.renameRecipe(lst.at(0), QStringLiteral("新名字"), &strErr));   // 20261029 ZJH 改正在跑的那一份
    CHECK(live.strName == QStringLiteral("新名字"));                  // 20261029 ZJH 内存里跟着改
    REQUIRE_MESSAGE(saveSolutionFile(live, lst.at(0), flowDirOf(dir.path()), &strErr), strErr.toStdString());   // 20261029 ZJH 下一次存盘
    CHECK(QJsonDocument::fromJson(mgrFileBytes(lst.at(0))).object().value(QStringLiteral("name")).toString() == QStringLiteral("新名字"));   // 20261029 ZJH 没被改回
    REQUIRE(mgr.renameRecipe(lst.at(1), QStringLiteral("别的名字"), &strErr));   // 20261029 ZJH 改的不是当前那份
    CHECK(live.strName == QStringLiteral("新名字"));                  // 20261029 ZJH 内存不动
}

// 20261029 ZJH 全仓审核 A2-14（次要）：删配方原来留下 .bak——之后同名另存为的新文件第一次写盘不刷新 .bak，这期间主文件一坏就退到被删配方的备份
TEST_CASE("A2-14 delete recipe takes its .bak along") {
    QTemporaryDir dir;                                                // 20261029 ZJH 临时方案目录
    REQUIRE(dir.isValid());   // 20261029 ZJH 临时目录建成了（前提）
    const QStringList lst = makeRecipeDir(dir.path(), 2);             // 20261029 ZJH 两份
    mgrWriteFile(lst.at(1) + QStringLiteral(".bak"), QByteArrayLiteral(R"({"name":"上一版","stations":[]})"));   // 20261029 ZJH 第 2 份的备份
    Solution live;                                                    // 20261029 ZJH 当前跑第 1 份
    RecipeManager mgr(live, lst.at(0));   // 20261029 ZJH 管理器：正在跑第 1 份
    installNoopAssembler(mgr);   // 20261029 ZJH 装配器三件事放行
    mgr.rescan(dir.path());   // 20261029 ZJH 扫方案目录（另存为 / 删除 / 改名按它拼路径）
    QString strErr;                                                   // 20261029 ZJH 原因
    REQUIRE(mgr.removeRecipe(lst.at(1), &strErr));   // 20261029 ZJH 删第 2 份
    CHECK_FALSE(QFileInfo::exists(lst.at(1)));   // 20261029 ZJH 主文件删了
    CHECK_FALSE(QFileInfo::exists(lst.at(1) + QStringLiteral(".bak")));   // 20261029 ZJH 备份一起删
}

// 20261029 ZJH 全仓审核 A2-14（次要，主控复核改法）：删掉的配方 B 留下 assets/B，之后另存一份叫 B 的——原来 relocate 遇「源不在、目标已在」直接返回 assets/B/…，
// 新配方静默用上旧 B 的模型。先扫别的配方（含老格式方案、流程文件）：还有谁引用 assets/B 或其下的文件就拒绝另存为、一个文件都不动；
// 没人引用也不删：整个挪成 assets/B.残留-<时间>，记日志与审计
namespace {
// 20261029 ZJH 全仓审核 A2-14：当前老方案——一个节点两条资产路径，源都还没训练出来（文件不在）
Solution staleAssetSolution() {
    Solution sol;                                                     // 20261029 ZJH 老的整份方案
    sol.strName = QStringLiteral("AA");                               // 20261029 ZJH 方案名
    StationDef st;                                                    // 20261029 ZJH 一个工位
    st.strName = QStringLiteral("St1");                               // 20261029 ZJH 工位名
    FlowNode node;                                                    // 20261029 ZJH 一个节点
    node.strName = QStringLiteral("Match");                           // 20261029 ZJH 节点名
    node.strType = QStringLiteral("ShapeMatch");                      // 20261029 ZJH 类型：轮廓匹配
    node.params.set(QStringLiteral("refImage"), QStringLiteral("assets/St1/Match.ref.png"));   // 20261029 ZJH 文件（源不在）
    node.params.set(QStringLiteral("maskDir"), QStringLiteral("assets/St1/mask"));             // 20261029 ZJH 目录（源不在）
    st.flow.nodes << node;                                            // 20261029 ZJH 节点进工位
    sol.stations << st;                                               // 20261029 ZJH 工位进方案
    return sol;                                                       // 20261029 ZJH 交回
}
// 20261029 ZJH 全仓审核 A2-14：在 strRoot 下造出删掉的配方 B 留下的 assets/B（一个模板文件 + 一个目录）
void makeStaleAssetsB(const QString& strRoot) {
    REQUIRE(QDir().mkpath(strRoot + QStringLiteral("/assets/B/St1/mask")));   // 20261029 ZJH 建出残留目录
    mgrWriteFile(strRoot + QStringLiteral("/assets/B/St1/Match.ref.png"), QByteArrayLiteral("old B model"));   // 20261029 ZJH 旧 B 的模板文件
    mgrWriteFile(strRoot + QStringLiteral("/assets/B/St1/mask/a.txt"), QByteArrayLiteral("old B mask"));       // 20261029 ZJH 旧 B 目录里的文件
}
// 20261029 ZJH 全仓审核 A2-14：assets 下挪出来的残留目录（名字以 B.残留- 开头）
QStringList movedStaleDirs(const QString& strRoot) {
    return QDir(strRoot + QStringLiteral("/assets")).entryList({QStringLiteral("B.残留-*")}, QDir::Dirs | QDir::NoDotAndDotDot);   // 20261029 ZJH 按名字找
}
}   // namespace

TEST_CASE("A2-14 save as: when another recipe (an Explorer copy) still refers to assets/<name> the save is refused and every file stays") {
    QTemporaryDir dir;                                                // 20261029 ZJH 临时方案目录
    REQUIRE(dir.isValid());                                           // 20261029 ZJH 临时目录建成了（前提）
    makeStaleAssetsB(dir.path());                                     // 20261029 ZJH assets/B 里有旧文件
    const QString strCopy = dir.path() + QStringLiteral("/B - 副本.recipe.json");   // 20261029 ZJH 资源管理器里拷出来的那份（资产目录仍是 assets/B）
    SUBCASE("参数里直接写着 assets/B 下的路径") {
        mgrWriteFile(strCopy, QByteArrayLiteral(R"({"name":"B 副本","flow":"X","assetDir":"assets/B","params":{"St1/Match":{"refImage":"assets/B/St1/Match.ref.png"}}})"));   // 20261029 ZJH 直接引用
    }
    SUBCASE("只在多模板清单（参数值是一串 JSON）里引用") {
        mgrWriteFile(strCopy, QByteArrayLiteral(R"({"name":"B 副本","flow":"X","params":{"St1/Match":{"templates":"[{\"name\":\"A\",\"refImage\":\"assets/B/St1/T.ref.png\"}]"}}})"));   // 20261029 ZJH 藏在清单串里
    }
    Solution sol = staleAssetSolution();                              // 20261029 ZJH 当前老方案
    RecipeManager mgr(sol, QString());                                // 20261029 ZJH 管理器：当前方案没有文件路径
    installNoopAssembler(mgr);                                        // 20261029 ZJH 装配器三件事放行
    mgr.rescan(dir.path());                                           // 20261029 ZJH 扫方案目录
    QString strErr;                                                   // 20261029 ZJH 原因
    CHECK_FALSE(mgr.saveAsRecipe(QStringLiteral("B"), &strErr));     // 20261029 ZJH 拒绝另存
    CHECK(strErr.contains(QStringLiteral("B - 副本.recipe.json")));   // 20261029 ZJH 点名谁在用
    CHECK(strErr.contains(QStringLiteral("换个配方名")));             // 20261029 ZJH 给出路
    CHECK(mgrFileBytes(dir.path() + QStringLiteral("/assets/B/St1/Match.ref.png")) == QByteArrayLiteral("old B model"));   // 20261029 ZJH 文件原地、原样
    CHECK(QFileInfo::exists(dir.path() + QStringLiteral("/assets/B/St1/mask/a.txt")));   // 20261029 ZJH 目录里的也在
    CHECK(movedStaleDirs(dir.path()).isEmpty());                      // 20261029 ZJH 没挪
    CHECK_FALSE(QFileInfo::exists(dir.path() + QStringLiteral("/B.recipe.json")));   // 20261029 ZJH 新配方没写
}

TEST_CASE("A2-14 save as: an unreferenced leftover assets/<name> is moved aside, not deleted - the old files sit in assets/<name>.残留-<time>, the new recipe does not point at the old model, and the move is audited") {
    QTemporaryDir dir;                                                // 20261029 ZJH 临时方案目录
    REQUIRE(dir.isValid());                                           // 20261029 ZJH 临时目录建成了（前提）
    makeStaleAssetsB(dir.path());                                     // 20261029 ZJH assets/B 里有旧文件，没有配方引用它
    mgrWriteFile(dir.path() + QStringLiteral("/B.recipe.json.bak"), QByteArrayLiteral(R"({"name":"B","flow":"X","params":{}})"));   // 20261029 ZJH B 的备份（删配方前的版本留下的）
    RecipeAuditCapture cap;                                           // 20261029 ZJH 收审计行
    Solution sol = staleAssetSolution();                              // 20261029 ZJH 当前老方案
    RecipeManager mgr(sol, QString());                                // 20261029 ZJH 管理器：当前方案没有文件路径
    installNoopAssembler(mgr);                                        // 20261029 ZJH 装配器三件事放行
    mgr.rescan(dir.path());                                           // 20261029 ZJH 扫方案目录
    QString strErr;                                                   // 20261029 ZJH 原因
    REQUIRE_MESSAGE(mgr.saveAsRecipe(QStringLiteral("B"), &strErr), strErr.toStdString());   // 20261029 ZJH 另存一份叫 B 的
    const QStringList lstMoved = movedStaleDirs(dir.path());         // 20261029 ZJH 挪出来的残留目录
    REQUIRE(lstMoved.size() == 1);                                    // 20261029 ZJH 正好一个（不是删了）
    const QString strMoved = dir.path() + QStringLiteral("/assets/") + lstMoved.first();   // 20261029 ZJH 它的完整路径
    CHECK(mgrFileBytes(strMoved + QStringLiteral("/St1/Match.ref.png")) == QByteArrayLiteral("old B model"));   // 20261029 ZJH 旧模板原样在挪后的目录里
    CHECK(QFileInfo::exists(strMoved + QStringLiteral("/St1/mask/a.txt")));   // 20261029 ZJH 旧目录里的文件也在
    CHECK_FALSE(QFileInfo::exists(dir.path() + QStringLiteral("/assets/B/St1/Match.ref.png")));   // 20261029 ZJH 新配方的路径上没有旧模型
    RecipeDoc doc;                                                    // 20261029 ZJH 新配方
    REQUIRE(doc.load(dir.path() + QStringLiteral("/B.recipe.json"), &strErr));   // 20261029 ZJH 读回新配方
    CHECK(doc.mapParams.value(QStringLiteral("St1/Match")).value(QStringLiteral("refImage")).toString() == QStringLiteral("assets/B/St1/Match.ref.png"));   // 20261029 ZJH 指着自己的（空）路径
    CHECK_FALSE(QFileInfo::exists(dir.path() + QStringLiteral("/B.recipe.json.bak")));   // 20261029 ZJH 旧 B 的备份清掉了（新文件第一次写盘不刷新 .bak）
    const QStringList lstAudit = cap.auditLines(QStringLiteral("挪走残留资产"));   // 20261029 ZJH 审计
    REQUIRE(lstAudit.size() == 1);                                    // 20261029 ZJH 记了一条
    CHECK(lstAudit.first().contains(lstMoved.first()));               // 20261029 ZJH 写明挪到哪了
}

// 20261029 ZJH 审核 P3c（P2a2 报）：另存为的资产「源在、目标已在」——A2-14 挪开残留之后照样走得到：同一份资产被引用两次（多模板节点的平键 refImage / maskFile
// 20261029 ZJH 就是它所属那份模板的镜像，清单串里还有一份；两个节点共用一张掩模也是）。参数键按名字排，平键先搬、拷了过去；清单里那份再拷，QFile::copy 见目标已在失败，
// 20261029 ZJH 照旧指着旧配方的文件、只给一句「没拷过去」——在旧配方上重训模板，新配方跟着变。现在同一个源只搬一次，再遇到给同一个新路径
TEST_CASE("Audit P3c save as: an asset referenced twice (a multi-template node's flat keys mirror its template) is copied once and every reference points at the new copy") {
    QTemporaryDir dir;                                                // 20261029 ZJH 临时方案目录
    REQUIRE(dir.isValid());                                           // 20261029 ZJH 临时目录建成了（前提）
    Solution sol;                                                     // 20261029 ZJH 老的整份方案
    sol.strName = QStringLiteral("AA区圆角");                          // 20261029 ZJH 方案名 = 流程名
    StationDef st;                                                    // 20261029 ZJH 一个工位
    st.strName = QStringLiteral("工位1");                              // 20261029 ZJH 工位名
    FlowNode node;                                                    // 20261029 ZJH 一个多模板的轮廓匹配节点
    node.strName = QStringLiteral("轮廓匹配");                         // 20261029 ZJH 节点名
    node.strType = QStringLiteral("ShapeMatch");                      // 20261029 ZJH 类型
    // 20261029 ZJH 平键属于模板 A（TemplateAccess 写模板 A 时连平键一起写：路径与清单里 A 的一模一样）
    node.params.set(QStringLiteral("refImage"), QStringLiteral("assets/工位1/轮廓匹配.A.ref.png"));
    node.params.set(QStringLiteral("maskFile"), QStringLiteral("assets/工位1/轮廓匹配.A.mask.hobj"));
    node.params.set(QStringLiteral("templates"), QStringLiteral(   // 20261029 ZJH 清单：A（与平键同一批文件）+ B
        R"([{"name":"A","on":true,"refImage":"assets/工位1/轮廓匹配.A.ref.png","maskFile":"assets/工位1/轮廓匹配.A.mask.hobj"},)"
        R"({"name":"B","on":true,"refImage":"assets/工位1/轮廓匹配.B.ref.png"}])"));
    st.flow.nodes << node;                                            // 20261029 ZJH 节点进工位
    sol.stations << st;                                               // 20261029 ZJH 工位进方案
    REQUIRE(QDir().mkpath(dir.path() + QStringLiteral("/assets/工位1")));   // 20261029 ZJH 旧配方的资产目录
    // 20261029 ZJH 真造出这三个文件，才测得到拷没拷过去
    for (const char* sz : {"轮廓匹配.A.ref.png", "轮廓匹配.A.mask.hobj", "轮廓匹配.B.ref.png"}) {
        mgrWriteFile(dir.path() + QStringLiteral("/assets/工位1/") + QString::fromUtf8(sz), QByteArrayLiteral("old asset"));   // 20261029 ZJH 旧配方的资产
    }
    RecipeManager mgr(sol, QString());                                // 20261029 ZJH 管理器：当前方案没有文件路径
    installNoopAssembler(mgr);                                        // 20261029 ZJH 装配器三件事放行
    mgr.rescan(dir.path());                                           // 20261029 ZJH 扫方案目录
    QString strErr;                                                   // 20261029 ZJH 原因 / 告警
    REQUIRE_MESSAGE(mgr.saveAsRecipe(QStringLiteral("φ12 大件"), &strErr), strErr.toStdString());   // 20261029 ZJH 另存为
    CHECK_MESSAGE(strErr.isEmpty(), strErr.toStdString());           // 20261029 ZJH 没有「没拷过去」的告警（修复前：A 的两份文件都报没拷过去）
    RecipeDoc doc;                                                    // 20261029 ZJH 新配方
    REQUIRE(doc.load(dir.path() + QStringLiteral("/φ12_大件.recipe.json"), &strErr));   // 20261029 ZJH 读回新配方
    const quartz::abi::ParamSet ps = doc.mapParams.value(QStringLiteral("工位1/轮廓匹配"));   // 20261029 ZJH 节点参数
    CHECK(ps.value(QStringLiteral("refImage")).toString() == QStringLiteral("assets/φ12_大件/工位1/轮廓匹配.A.ref.png"));   // 20261029 ZJH 平键指着新拷的
    CHECK(ps.value(QStringLiteral("maskFile")).toString() == QStringLiteral("assets/φ12_大件/工位1/轮廓匹配.A.mask.hobj"));
    const QString strTpl = ps.value(QStringLiteral("templates")).toString();   // 20261029 ZJH 清单原文
    INFO(strTpl.toStdString());                                       // 20261029 ZJH 失败时看清单
    CHECK(strTpl.contains(QStringLiteral("assets/φ12_大件/工位1/轮廓匹配.A.ref.png")));   // 20261029 ZJH 清单里的 A 也指着新拷的
    CHECK(strTpl.contains(QStringLiteral("assets/φ12_大件/工位1/轮廓匹配.A.mask.hobj")));
    CHECK(strTpl.contains(QStringLiteral("assets/φ12_大件/工位1/轮廓匹配.B.ref.png")));
    CHECK_FALSE(strTpl.contains(QStringLiteral("\"assets/工位1/")));   // 20261029 ZJH 一条旧路径都不剩（修复前：清单里 A 的两条指回旧配方）
    // 20261029 ZJH 文件真拷过去了，旧的原样在
    for (const char* sz : {"轮廓匹配.A.ref.png", "轮廓匹配.A.mask.hobj", "轮廓匹配.B.ref.png"}) {
        CHECK(mgrFileBytes(dir.path() + QStringLiteral("/assets/φ12_大件/工位1/") + QString::fromUtf8(sz)) == QByteArrayLiteral("old asset"));   // 20261029 ZJH 新的一份
        CHECK(QFileInfo::exists(dir.path() + QStringLiteral("/assets/工位1/") + QString::fromUtf8(sz)));   // 20261029 ZJH 旧的一份
    }
}

// 20261029 ZJH 审核 P3c（P2a2 报）：资产真拷不成（源被别的程序独占、磁盘满）时原来照旧存配方、那几处指着旧文件、只给提醒——新配方与旧配方共用文件。
// 20261029 ZJH 现在整次另存为失败并退回：这次拷出来的文件与建出来的目录删掉、这次新写的流程文件删掉、配方文件不写（不留半个新配方），原因点名
TEST_CASE("Audit P3c save as: an asset that really cannot be copied fails the whole save and leaves no half recipe behind") {
    QTemporaryDir dir;                                                // 20261029 ZJH 临时方案目录
    REQUIRE(dir.isValid());                                           // 20261029 ZJH 临时目录建成了（前提）
    Solution sol;                                                     // 20261029 ZJH 老的整份方案（盘上还没有它的流程文件）
    sol.strName = QStringLiteral("AA区圆角");                          // 20261029 ZJH 方案名 = 流程名
    StationDef st;                                                    // 20261029 ZJH 一个工位
    st.strName = QStringLiteral("工位1");                              // 20261029 ZJH 工位名
    FlowNode node;                                                    // 20261029 ZJH 一个节点两份资产
    node.strName = QStringLiteral("轮廓匹配");                         // 20261029 ZJH 节点名
    node.strType = QStringLiteral("ShapeMatch");                      // 20261029 ZJH 类型
    node.params.set(QStringLiteral("maskFile"), QStringLiteral("assets/工位1/a.mask.hobj"));   // 20261029 ZJH 拷得动的（键名排在前面：先拷过去，退回时要删掉）
    node.params.set(QStringLiteral("refImage"), QStringLiteral("assets/工位1/a.ref.png"));     // 20261029 ZJH 被独占、拷不动的
    st.flow.nodes << node;                                            // 20261029 ZJH 节点进工位
    sol.stations << st;                                               // 20261029 ZJH 工位进方案
    REQUIRE(QDir().mkpath(dir.path() + QStringLiteral("/assets/工位1")));   // 20261029 ZJH 旧配方的资产目录
    mgrWriteFile(dir.path() + QStringLiteral("/assets/工位1/a.mask.hobj"), QByteArrayLiteral("old mask"));   // 20261029 ZJH 旧掩模
    const QString strLocked = dir.path() + QStringLiteral("/assets/工位1/a.ref.png");   // 20261029 ZJH 要被独占的那份
    mgrWriteFile(strLocked, QByteArrayLiteral("old model"));          // 20261029 ZJH 旧模板图
    // 20261029 ZJH 别的程序（杀毒 / 备份 / 看图软件）不共享地独占着它：属性照样取得到（「源在」），读不了（拷不动）
    struct LockGuard {
        HANDLE h = INVALID_HANDLE_VALUE;                              // 20261029 ZJH 独占的句柄
        ~LockGuard() { if (h != INVALID_HANDLE_VALUE) CloseHandle(h); }   // 20261029 ZJH 不论怎么出去都放开（QTemporaryDir 才删得掉）
    } lock;
    lock.h = CreateFileW(reinterpret_cast<LPCWSTR>(strLocked.utf16()), GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);   // 20261029 ZJH 不共享
    REQUIRE(lock.h != INVALID_HANDLE_VALUE);                          // 20261029 ZJH 前提：独占上了
    RecipeManager mgr(sol, QString());                                // 20261029 ZJH 管理器：当前方案没有文件路径
    installNoopAssembler(mgr);                                        // 20261029 ZJH 装配器三件事放行
    mgr.rescan(dir.path());                                           // 20261029 ZJH 扫方案目录
    QString strErr;                                                   // 20261029 ZJH 原因
    CHECK_FALSE(mgr.saveAsRecipe(QStringLiteral("φ12 大件"), &strErr));   // 20261029 ZJH 整次另存为失败（修复前：存成了、只带一句提醒）
    CHECK_MESSAGE(strErr.contains(QStringLiteral("a.ref.png")), strErr.toStdString());   // 20261029 ZJH 原因点名拷不动的那份
    CHECK_FALSE(QFileInfo::exists(dir.path() + QStringLiteral("/φ12_大件.recipe.json")));   // 20261029 ZJH 配方文件没写
    CHECK_FALSE(QFileInfo::exists(dir.path() + QStringLiteral("/assets/φ12_大件")));        // 20261029 ZJH 新配方的资产目录（连同先拷过去的掩模）删掉了
    CHECK_FALSE(QFileInfo::exists(dir.path() + QStringLiteral("/flows/AA区圆角.flow.json")));  // 20261029 ZJH 这次新写的流程文件删掉了
    CHECK(mgrFileBytes(dir.path() + QStringLiteral("/assets/工位1/a.mask.hobj")) == QByteArrayLiteral("old mask"));   // 20261029 ZJH 旧配方的资产原样
    CHECK(QFileInfo::exists(strLocked));                              // 20261029 ZJH 被独占的那份也原样在
}

#ifdef _WIN32  // 20261031 ZJH 只在 Windows 上编：要动目录的访问控制表
namespace {   // 20261031 ZJH 本文件内的小工具
// 20261031 ZJH 审核 P3e：给一个目录**本身**加一条「当前用户不许在里面建文件」的拒绝项（FILE_ADD_FILE，不继承：子目录照建、子目录里照写），
// 20261031 ZJH 析构时把原来那份 DACL 换回去。造的是「方案目录没有建文件的权限」——配方文件连同 QSaveFile 的临时文件都写不下，流程目录、资产目录照常
struct DenyAddFileGuard {
    std::wstring strPath;                    // 20261031 ZJH 目录的本机路径（宽字符，接口要可写的缓冲）
    PSECURITY_DESCRIPTOR pSd = nullptr;      // 20261031 ZJH 原来的安全描述符（系统分配，析构时 LocalFree）
    PACL pOldDacl = nullptr;                 // 20261031 ZJH 原来的 DACL（指在 pSd 里面，不单独释放）
    bool bApplied = false;                   // 20261031 ZJH 拒绝项加上了没有（加上了析构才换回）
    // 20261031 ZJH 构造即加拒绝项（strDir = 要拒绝建文件的目录）
    explicit DenyAddFileGuard(const QString& strDir) : strPath(QDir::toNativeSeparators(strDir).toStdWString()) {
        // 20261031 ZJH 先取原来的 DACL：取不到就不加（bApplied 留假，用例的 REQUIRE 会当场失败）
        if (GetNamedSecurityInfoW(strPath.c_str(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, nullptr, nullptr, &pOldDacl, nullptr, &pSd) != ERROR_SUCCESS) return;
        wchar_t szTrustee[] = L"CURRENT_USER";   // 20261031 ZJH 受托人：当前用户（接口要可写的缓冲）
        EXPLICIT_ACCESSW ea{};                   // 20261031 ZJH 要加的那一条
        BuildExplicitAccessWithNameW(&ea, szTrustee, FILE_ADD_FILE, DENY_ACCESS, NO_INHERITANCE);   // 20261031 ZJH 拒绝「建文件」，只管目录本身
        PACL pNewDacl = nullptr;                 // 20261031 ZJH 原来的 + 这一条（系统分配，用完 LocalFree）
        // 20261031 ZJH 合成新 DACL：合不成就不加
        if (SetEntriesInAclW(1, &ea, pOldDacl, &pNewDacl) != ERROR_SUCCESS) return;
        // 20261031 ZJH 写到目录上，写成了才算加上
        bApplied = SetNamedSecurityInfoW(strPath.data(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, nullptr, nullptr, pNewDacl, nullptr) == ERROR_SUCCESS;
        LocalFree(pNewDacl);                     // 20261031 ZJH 新 DACL 已写进目录，本地这份释放
    }
    // 20261031 ZJH 析构即换回原来的 DACL（用例 REQUIRE 失败跳出也走这里）
    ~DenyAddFileGuard() {
        // 20261031 ZJH 加上过：原来那份换回去（临时目录才删得掉、别的用例不受影响）
        if (bApplied) SetNamedSecurityInfoW(strPath.data(), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION, nullptr, nullptr, pOldDacl, nullptr);
        if (pSd) LocalFree(pSd);                 // 20261031 ZJH 原来的安全描述符释放
    }
};
}   // namespace

// 20261031 ZJH 审核 P3e（P3c 报）：资产都拷过去了、配方文件本身却写不下（方案目录没有建文件的权限、磁盘满）——P3c 只在资产拷不成时退回，
// 20261031 ZJH 这一条原来照旧返回「配方存不下来」、拷过去的资产与这次新写的流程文件全留在盘上：assets/<名> 被半个新配方占着，下次同名另存为还得当残留挪开。
// 20261031 ZJH 现在与资产拷不成走同一套退回：这次拷出来的文件与建出来的目录删掉、这次新写的流程文件删掉
TEST_CASE("Audit P3e save as: when the recipe file itself cannot be written the copied assets and the new flow file are rolled back as well") {
    QTemporaryDir dir;                                                // 20261031 ZJH 临时方案目录
    REQUIRE(dir.isValid());                                           // 20261031 ZJH 临时目录建成了（前提）
    Solution sol;                                                     // 20261031 ZJH 老的整份方案（盘上还没有它的流程文件）
    sol.strName = QStringLiteral("AA区圆角");                          // 20261031 ZJH 方案名 = 流程名
    StationDef st;                                                    // 20261031 ZJH 一个工位
    st.strName = QStringLiteral("工位1");                              // 20261031 ZJH 工位名
    FlowNode node;                                                    // 20261031 ZJH 一个节点两份资产
    node.strName = QStringLiteral("轮廓匹配");                         // 20261031 ZJH 节点名
    node.strType = QStringLiteral("ShapeMatch");                      // 20261031 ZJH 类型
    node.params.set(QStringLiteral("maskFile"), QStringLiteral("assets/工位1/a.mask.hobj"));   // 20261031 ZJH 拷得动的
    node.params.set(QStringLiteral("refImage"), QStringLiteral("assets/工位1/a.ref.png"));     // 20261031 ZJH 也拷得动的（两份都拷过去，退回时都要删）
    st.flow.nodes << node;                                            // 20261031 ZJH 节点进工位
    sol.stations << st;                                               // 20261031 ZJH 工位进方案
    REQUIRE(QDir().mkpath(dir.path() + QStringLiteral("/assets/工位1")));   // 20261031 ZJH 旧配方的资产目录
    mgrWriteFile(dir.path() + QStringLiteral("/assets/工位1/a.mask.hobj"), QByteArrayLiteral("old mask"));   // 20261031 ZJH 旧掩模
    mgrWriteFile(dir.path() + QStringLiteral("/assets/工位1/a.ref.png"), QByteArrayLiteral("old model"));    // 20261031 ZJH 旧模板图
    RecipeManager mgr(sol, QString());                                // 20261031 ZJH 管理器：当前方案没有文件路径
    installNoopAssembler(mgr);                                        // 20261031 ZJH 装配器三件事放行
    mgr.rescan(dir.path());                                           // 20261031 ZJH 扫方案目录（扫描可能写号：在加拒绝项之前扫）
    DenyAddFileGuard deny(dir.path());                                // 20261031 ZJH 方案目录本身不许建文件：配方文件写不下，flows/ 与 assets/ 下照写
    REQUIRE(deny.bApplied);                                           // 20261031 ZJH 前提：拒绝项加上了
    QString strErr;                                                   // 20261031 ZJH 原因
    CHECK_FALSE(mgr.saveAsRecipe(QStringLiteral("φ12 大件"), &strErr));   // 20261031 ZJH 整次另存为失败
    CHECK_MESSAGE(strErr.contains(QStringLiteral("配方存不下来")), strErr.toStdString());   // 20261031 ZJH 原因是配方文件写不下（不是资产拷不成）
    CHECK_FALSE(QFileInfo::exists(dir.path() + QStringLiteral("/φ12_大件.recipe.json")));   // 20261031 ZJH 配方文件没写出来
    CHECK_FALSE(QFileInfo::exists(dir.path() + QStringLiteral("/assets/φ12_大件")));        // 20261031 ZJH 拷过去的资产连同目录删掉了（修复前：两份都留着）
    CHECK_FALSE(QFileInfo::exists(dir.path() + QStringLiteral("/flows/AA区圆角.flow.json")));  // 20261031 ZJH 这次新写的流程文件删掉了（修复前：留着）
    CHECK(mgrFileBytes(dir.path() + QStringLiteral("/assets/工位1/a.mask.hobj")) == QByteArrayLiteral("old mask"));   // 20261031 ZJH 旧配方的资产原样
    CHECK(mgrFileBytes(dir.path() + QStringLiteral("/assets/工位1/a.ref.png")) == QByteArrayLiteral("old model"));    // 20261031 ZJH 旧模板图原样
}
#endif  // 20261031 ZJH _WIN32

// 20261102 ZJH 第 2 刀 P3（U1 / D2）：另存为新配方——资产目录里本类不认识的那部分（装配引擎变量）交给注入的分叉钩子：
// 当前配方的资产前缀 → 新配方的（assets/<名>）、起点照传；配方文件写成之后才调；钩子交回的说明接在结尾提醒里（另存为照样算成）
TEST_CASE("k2-P3 save as recipe hands the asset prefixes and start to the injected forker after the recipe file is written; its warnings reach the caller") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    Solution sol;
    sol.strName = QStringLiteral("对位线");
    StationDef st;
    st.strName = QStringLiteral("工位1");
    FlowNode node;
    node.strName = QStringLiteral("轮廓匹配");
    node.strType = QStringLiteral("ShapeMatch");
    node.params.set(QStringLiteral("minScore"), 0.62);
    st.flow.nodes << node;
    sol.stations << st;
    RecipeManager mgr(sol, QString());
    mgr.setAssembler([](QString*) { return true; }, [](QString*) { return true; }, [](QString*) { return true; });
    mgr.rescan(dir.path());
    struct Call {
        QString strFrom;
        QString strTo;
        RecipeManager::RecipeStart eStart;
        bool bRecipeWritten;
    };
    QVector<Call> vecCalls;   // 20261102 ZJH 钩子被调的记录
    const QString strDir = dir.path();
    mgr.setAssetForker([&vecCalls, strDir](const QString& strFrom, const QString& strTo, RecipeManager::RecipeStart eStart, QStringList* pWarn) {
        vecCalls.push_back(Call{strFrom, strTo, eStart, !QDir(strDir).entryList({QStringLiteral("*.recipe.json")}, QDir::Files).isEmpty()});
        if (pWarn && strTo.endsWith(QStringLiteral("乙"))) *pWarn << QStringLiteral("装配工位「装配1」的基准、补偿没带过去");   // 20261102 ZJH 第二次装作带不过去
    });
    QString strErr;
    REQUIRE_MESSAGE(mgr.saveAsRecipe(QStringLiteral("甲"), &strErr), strErr.toStdString());
    REQUIRE(vecCalls.size() == 1);
    CHECK(vecCalls[0].strFrom == QStringLiteral("assets"));   // 20261102 ZJH 老整份方案：共享资产前缀
    CHECK(vecCalls[0].strTo == QStringLiteral("assets/甲"));
    CHECK(vecCalls[0].eStart == RecipeManager::RecipeStart::CopyCurrent);
    CHECK(vecCalls[0].bRecipeWritten);                        // 20261102 ZJH 配方文件写成之后才调
    CHECK(strErr.isEmpty());
    strErr.clear();
    REQUIRE_MESSAGE(mgr.saveAsRecipe(QStringLiteral("乙"), &strErr, RecipeManager::RecipeStart::AllDefaults), strErr.toStdString());
    REQUIRE(vecCalls.size() == 2);
    CHECK(vecCalls[1].eStart == RecipeManager::RecipeStart::AllDefaults);   // 20261102 ZJH 起点照传（全缺省由钩子决定不带）
    CHECK(strErr.contains(QStringLiteral("基准、补偿没带过去")));           // 20261102 ZJH 钩子的说明接在结尾提醒里
    // 20261102 ZJH 另存为失败（重名）：钩子不调
    strErr.clear();
    CHECK_FALSE(mgr.saveAsRecipe(QStringLiteral("甲"), &strErr));
    CHECK(vecCalls.size() == 2);
}
