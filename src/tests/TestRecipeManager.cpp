// 20260914 ZJH M1-T2（D4）：换型的编排与**回滚**。
//
// 为什么这一层非测不可：回滚只在出错时才走，靠手工操作几乎撞不到（要恰好准备一份装配得起来却启动不了的
// 方案）。而它出错的后果是最坏的那一档——产线停着、方案半旧不新、界面上却只有一句"换型失败"。
// 把装配器那三件事做成注入的回调之后，这些局面在测试里三行就能造出来。
//
// 本文件只依赖 QtCore + vision，测试进程只有 QCoreApplication 也能跑。
#include <doctest/doctest.h>

#include "RecipeManager.h"

#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>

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

TEST_CASE("RecipeManager: 坏 JSON——不换、回滚、忙态照样收尾") {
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
    CHECK(strErr.contains(QStringLiteral("没有 2 号方案")));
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
    CHECK(fake.nStop == 1);        // 这次确实停了机
    CHECK(fake.nBuild == 1);       // 回滚重新装配了一次
    CHECK(fake.nStart == 1);       // 并重新启动——**产线没有被留在停止状态**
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
// 根因是 RunWindow / EditorWindow 各抄了一份 m_strSolutionPath，只在构造时赋值，换型不更新。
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
