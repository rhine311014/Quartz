// 20261024 ZJH P2-a4 顶栏「方案 ▾ / 配方 ▾」与「新建配方」（设计 docs/superpowers/specs/2026-10-23-quartz-p2a-from-zero-design.md §1 a4）。
//
// 为什么非测不可：
//   · 配方下拉改成只列开着的方案的配方——下标对错了就换错型（停线换成别的尺寸）；没打开方案时还得能从全部里挑；
//   · 「全部用缺省」新建的配方，各工具要标「本配方尚未设定」（不标的话现场以为已经调过）；「照抄当前」的一个都不该标。
#include <doctest/doctest.h>
#include "LineControlService.h"   // recipeSwitchHowText：PLC 怎么按号换到它
#include "NewSolution.h"     // 搭一份真方案落盘
#include "PluginHost.h"
#include "RecipeDoc.h"       // loadSolutionFile / recipeUnsetNodes
#include "RecipeManager.h"   // saveAsRecipe（照抄 / 全缺省）
#include "RecipeMenus.h"     // 被测
#include "ToolRegistry.h"
#include <QCoreApplication>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

using namespace quartz;
using namespace quartz::vision;

namespace {

// 20261024 ZJH 一份配方条目
RecipeInfo info(int nNo, const QString& strFlow) {
    RecipeInfo r;   // 20261024 ZJH 结果
    r.nRecipeNo = nNo;
    r.strFlow = strFlow;
    r.strName = QStringLiteral("r%1").arg(nNo);
    r.strPath = QStringLiteral("C:/x/r%1.json").arg(nNo);
    return r;
}

// 20261024 ZJH 真实插件注册表（合成时按规格补缺省）
ToolRegistry& menusReg() {
    static ToolRegistry s_reg;      // 20261024 ZJH 进程内一份
    static bool s_bLoaded = false;  // 20261024 ZJH 装过没有
    if (!s_bLoaded) {
        PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_reg);
        s_bLoaded = true;
    }
    return s_reg;
}

}   // namespace

TEST_CASE("P2-a4 recipe menus: solutions in library order (old single-file solutions as one group), recipes of the open solution only, all of them when none is open") {
    // 20261024 ZJH 方案库按号排：1 线A、2 线B、3 线A、4 老格式、5 老格式
    const QVector<RecipeInfo> vec = {info(1, QStringLiteral("线A")), info(2, QStringLiteral("线B")), info(3, QStringLiteral("线A")), info(4, QString()), info(5, QString())};
    ui::RecipeMenus m = ui::buildRecipeMenus(vec, 3);   // 20261024 ZJH 开着 3 号
    CHECK(m.lstSolutionKeys == (QStringList{QStringLiteral("线A"), QStringLiteral("线B"), QString()}));
    CHECK(m.nCurrentSolution == 0);
    REQUIRE(m.vecShownRecipes.size() == 2);   // 20261024 ZJH 只列线A 的
    CHECK(m.vecShownRecipes[0].nRecipeNo == 1);
    CHECK(m.vecShownRecipes[1].nRecipeNo == 3);
    CHECK(m.nCurrentRecipe == 1);
    m = ui::buildRecipeMenus(vec, 0);   // 20261024 ZJH 没打开方案（临时空方案）
    CHECK(m.nCurrentSolution == -1);
    CHECK(m.vecShownRecipes.size() == 5);   // 20261024 ZJH 全列（照旧，选一份就切过去）
    CHECK(m.nCurrentRecipe == -1);
    m = ui::buildRecipeMenus(vec, 9);   // 20261024 ZJH 开着的不在库里（库外文件）
    CHECK(m.nCurrentSolution == -1);
    CHECK(m.vecShownRecipes.size() == 5);
    m = ui::buildRecipeMenus(vec, 5);   // 20261024 ZJH 开着老格式的：老格式一组照旧全列
    CHECK(m.nCurrentSolution == 2);
    REQUIRE(m.vecShownRecipes.size() == 2);
    CHECK(m.vecShownRecipes[0].nRecipeNo == 4);
    CHECK(m.nCurrentRecipe == 1);
    // 20261024 ZJH 选了方案：换到它号最小的那份（库里不按号排也认）
    const QVector<RecipeInfo> vecUnsorted = {info(7, QStringLiteral("线B")), info(2, QStringLiteral("线B")), info(1, QStringLiteral("线A"))};
    CHECK(ui::firstRecipeOfGroup(vecUnsorted, QStringLiteral("线B")) == 1);
    CHECK(ui::firstRecipeOfGroup(vecUnsorted, QStringLiteral("线A")) == 2);
    CHECK(ui::firstRecipeOfGroup(vecUnsorted, QStringLiteral("没有")) == -1);
}

// 20261102 ZJH P4-1（用户 11-01 现场走查第 1 条）：方案下拉里老格式单文件方案那一组原来写「（老格式方案）」，现场看不懂是哪份——改写文件名加「（单文件方案）」
TEST_CASE("P4-1 solution menu labels: flow solutions show their flow name; the old single-file group shows its file names with （单文件方案）, the first two and a count when more") {
    // 20261102 ZJH 一份老格式：写它的文件名（不带 .json）
    QVector<RecipeInfo> vec = {info(1, QStringLiteral("线A")), info(2, QString())};   // 20261102 ZJH 线A + 一份老格式（文件 r2.json）
    vec[1].strPath = QStringLiteral("C:/x/default.json");                             // 20261102 ZJH 老格式那份的文件
    ui::RecipeMenus m = ui::buildRecipeMenus(vec, 1);                                   // 20261102 ZJH 开着线A
    QStringList lst = ui::solutionMenuLabels(m, vec);                                   // 20261102 ZJH 被测
    CHECK(lst == (QStringList{QStringLiteral("线A"), QStringLiteral("default（单文件方案）")}));
    CHECK_FALSE(lst.join(QLatin1Char('|')).contains(QStringLiteral("老格式")));         // 20261102 ZJH 不再写「老格式」
    // 20261102 ZJH 两份老格式：两个名字都写；三份：前两个加「等 3 个」
    vec << info(3, QString());                                                          // 20261102 ZJH 第二份老格式（r3.json）
    m = ui::buildRecipeMenus(vec, 1);   // 20261102 ZJH 重算两个下拉
    CHECK(ui::solutionMenuLabels(m, vec).value(1) == QStringLiteral("default、r3（单文件方案）"));
    vec << info(4, QString());                                                          // 20261102 ZJH 第三份老格式（r4.json）
    m = ui::buildRecipeMenus(vec, 1);   // 20261102 ZJH 重算两个下拉
    CHECK(ui::solutionMenuLabels(m, vec).value(1) == QStringLiteral("default、r3 等 3 个（单文件方案）"));
}

TEST_CASE("P2-a4 recipeSwitchHowText: running block names the word addresses from the base and says the line must be stopped; configured-but-down and not-enabled say so") {
    const QString strOn = app::recipeSwitchHowText(true, true, 100, QStringLiteral("cfg.json"), QString());   // 20261024 ZJH 基址 100
    CHECK(strOn.contains(QStringLiteral("102–103")));   // 20261024 ZJH 配方号 B+2..3
    CHECK(strOn.contains(QStringLiteral("（101）")));   // 20261024 ZJH 配方号有效 B+1
    CHECK(strOn.contains(QStringLiteral("（100）")));   // 20261024 ZJH 命令码 B+0
    CHECK(strOn.contains(QStringLiteral("写 2")));      // 20261024 ZJH 准备配方 = 2
    CHECK(strOn.contains(QStringLiteral("停着")));      // 20261024 ZJH 运行中会被拒
    const QString strDown = app::recipeSwitchHowText(true, false, 100, QStringLiteral("cfg.json"), QStringLiteral("连不上 PLC"));
    CHECK(strDown.contains(QStringLiteral("没起来")));
    CHECK(strDown.contains(QStringLiteral("连不上 PLC")));
    const QString strOff = app::recipeSwitchHowText(false, false, 100, QStringLiteral("cfg.json"), QString());
    CHECK(strOff.contains(QStringLiteral("没启用")));
    CHECK(strOff.contains(QStringLiteral("cfg.json")));
}

TEST_CASE("P2-a4 new recipe: all defaults writes no parameters and every tool composes as recipe-unset; copy-current keeps them all set; the path comes back") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    ui::NewSolutionSpec spec;   // 20261024 ZJH 一条线、两个检测工位
    spec.strSolution = QStringLiteral("线A");
    spec.strRecipe = QStringLiteral("小件");
    for (const char* sz : {"工位1", "工位2"}) {
        ui::NewStationRow row;
        row.strName = QString::fromUtf8(sz);
        row.lstCameras = {QStringLiteral("C") + row.strName.right(1)};
        spec.vecRows << row;
    }
    Solution built;
    QString strErr, strFirst;
    REQUIRE_MESSAGE(ui::buildNewSolution(spec, QJsonObject(), &built, &strErr), strErr.toStdString());
    {   // 20261024 ZJH P2-a5：工位1 里加一个吃图的斑点、连到图像源（连线归方案：全缺省新建的配方也要保住它）
        FlowNode blob;
        blob.strName = QStringLiteral("斑点");
        blob.strType = QStringLiteral("Blob");
        blob.params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));
        built.stations[0].flow.nodes << blob;
    }
    REQUIRE_MESSAGE(ui::writeNewSolution(built, tmp.path(), spec.strRecipe, &strFirst, &strErr), strErr.toStdString());
    Solution sol;   // 20261024 ZJH 开着第一份（合成产物）
    REQUIRE_MESSAGE(loadSolutionFile(strFirst, flowDirOf(tmp.path()), menusReg(), &sol, &strErr), strErr.toStdString());
    RecipeManager mgr(sol, strFirst);
    mgr.rescan(tmp.path());
    QString strPath;   // 20261024 ZJH 新配方文件
    REQUIRE_MESSAGE(mgr.saveAsRecipe(QStringLiteral("全缺省"), &strErr, RecipeManager::RecipeStart::AllDefaults, &strPath), strErr.toStdString());
    REQUIRE(QFileInfo::exists(strPath));
    QFile f(strPath);
    REQUIRE(f.open(QIODevice::ReadOnly));
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    CHECK(o.value(QStringLiteral("params")).toObject().isEmpty());          // 20261024 ZJH 一个参数都没写
    CHECK(o.value(QStringLiteral("flow")).toString() == QStringLiteral("线A"));
    Solution backDefaults;
    REQUIRE_MESSAGE(loadSolutionFile(strPath, flowDirOf(tmp.path()), menusReg(), &backDefaults, &strErr), strErr.toStdString());
    const QStringList lstUnset = recipeUnsetNodes(backDefaults);
    CHECK(lstUnset.size() == 3);   // 20261024 ZJH 两个工位的图像源、工位1 的斑点都标了
    CHECK(lstUnset.contains(QStringLiteral("工位1 · 图像源")));
    CHECK(lstUnset.contains(QStringLiteral("工位2 · 图像源")));
    CHECK(lstUnset.contains(QStringLiteral("工位1 · 斑点")));
    // 20261024 ZJH P2-a5 用户选 A：连线归方案——全缺省只重置值，斑点照样连着图像源（原来清成缺省：没连上、标黄）
    const FlowNode* pBlob = backDefaults.station(QStringLiteral("工位1"))->flow.node(QStringLiteral("斑点"));
    REQUIRE(pBlob != nullptr);
    CHECK(pBlob->params.value(QStringLiteral("imageFrom")).toString() == QStringLiteral("图像源.image"));
    QString strCopy;
    REQUIRE_MESSAGE(mgr.saveAsRecipe(QStringLiteral("照抄"), &strErr, RecipeManager::RecipeStart::CopyCurrent, &strCopy), strErr.toStdString());
    Solution backCopy;
    REQUIRE_MESSAGE(loadSolutionFile(strCopy, flowDirOf(tmp.path()), menusReg(), &backCopy, &strErr), strErr.toStdString());
    CHECK(recipeUnsetNodes(backCopy).isEmpty());   // 20261024 ZJH 照抄：全都设过
    CHECK_FALSE(mgr.saveAsRecipe(QStringLiteral("照抄"), &strErr, RecipeManager::RecipeStart::CopyCurrent, &strCopy));   // 20261024 ZJH 重名：不覆盖
}
