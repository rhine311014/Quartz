// 20260922 ZJH **配方层**（用户 09-22 的概念纠正：流程是流程、配方是配方）。
//
// 为什么这一层非测不可：合成（流程骨架 + 配方 → 可跑的 Solution）是**装载期**的事，
// 一旦装错，错的参数会一路跑到产线上，而现场看到的现象只是"这个型号的结果不对"——
// 离真正的原因隔着整条链路。而且最危险的三条规则都是"不失败"的路径
// （节点增了、节点删了、配方装错流程），不写用例根本不会有人手工走到。
//
// 本文件只依赖 QtCore + vision，测试进程只有 QCoreApplication 也能跑。
#include <doctest/doctest.h>

#include "RecipeDoc.h"
#include "SolutionLock.h"   // 20261011 ZJH Q2c-T11：保护段随流程文件走
#include "FileFormat.h"   // 20260927 ZJH ②-V1：文件格式版本
#include <QFile>
#include "PluginHost.h"
#include <QCoreApplication>
#include <QJsonDocument>
#include <QDir>
#include <QFileInfo>       // 20261029 ZJH 全仓审核 A2-7 / A2-13：查流程文件在不在
#include <QTemporaryDir>
#include <QCryptographicHash>   // 20261029 ZJH 全仓审核 A2-8：逐字拼老指纹
#include <QVariantMap>          // 20261029 ZJH 全仓审核 A2-8：模型区域的值
#include "InstanceRegions.h"    // 20261029 ZJH 全仓审核 A2-8：cavityModelFingerprint

using namespace quartz::vision;
using namespace quartz::abi;

namespace {

ToolRegistry& docRegistry() {
    static ToolRegistry s_registry;
    static bool s_bLoaded = false;
    if (!s_bLoaded) {
        PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_registry);
        s_bLoaded = true;
    }
    return s_registry;
}

// 20260922 ZJH 一份最小流程骨架：一个工位、两个节点。节点类型取真实算子，
// 这样"按规格缺省补齐"那条路才是真的走了注册表，不是拿空表糊弄过去
Solution makeFlowDoc() {
    Solution sol;
    sol.strName = QStringLiteral("AA区圆角");   // 流程名 = Solution::strName
    StationDef st;
    st.strName = QStringLiteral("工位1");
    FlowNode src;
    src.strName = QStringLiteral("图像源");
    src.strType = QStringLiteral("ImageSource");
    FlowNode match;
    match.strName = QStringLiteral("轮廓匹配");
    match.strType = QStringLiteral("ShapeMatch");
    match.params.set(QStringLiteral("minScore"), 0.5);   // 流程里的基准值
    st.flow.nodes << src << match;
    sol.stations << st;
    return sol;
}

RecipeDoc makeRecipe(double dMinScore) {
    RecipeDoc doc;
    doc.strName = QStringLiteral("φ8 小件");
    doc.strFlow = QStringLiteral("AA区圆角");
    ParamSet ps;
    ps.set(QStringLiteral("minScore"), dMinScore);
    doc.mapParams.insert(RecipeDoc::paramKey(QStringLiteral("工位1"), QStringLiteral("轮廓匹配")), ps);
    ParamSet psSrc;
    psSrc.set(QStringLiteral("delayMs"), 1);
    doc.mapParams.insert(RecipeDoc::paramKey(QStringLiteral("工位1"), QStringLiteral("图像源")), psSrc);
    return doc;
}

const FlowNode* findNode(const Solution& sol, const QString& strNode) {
    for (const StationDef& st : sol.stations) {
        for (const FlowNode& n : st.flow.nodes) {
            if (n.strName == strNode) return &n;
        }
    }
    return nullptr;
}

}   // namespace

TEST_CASE("配方文档: JSON 往返，未知键不丢，字节可复现") {
    RecipeDoc doc = makeRecipe(0.62);
    doc.nRecipeNo = 3;
    doc.strAssetDir = QStringLiteral("assets/φ8小件");
    doc.extra.insert(QStringLiteral("将来某个线加的字段"), QStringLiteral("别吃掉我"));

    RecipeDoc back;
    QString strErr;
    REQUIRE(back.fromJson(doc.toJson(), &strErr));
    CHECK(strErr.isEmpty());
    CHECK(back.strName == doc.strName);
    CHECK(back.strFlow == doc.strFlow);
    CHECK(back.nRecipeNo == 3);
    CHECK(back.strAssetDir == doc.strAssetDir);
    CHECK(back.mapParams.size() == 2);
    CHECK(back.mapParams.value(QStringLiteral("工位1/轮廓匹配")).value(QStringLiteral("minScore")).toDouble()
          == doctest::Approx(0.62));
    // 未知键要原样回来——别的线往配方里加字段时不能被我们悄悄吃掉
    CHECK(back.extra.value(QStringLiteral("将来某个线加的字段")).toString() == QStringLiteral("别吃掉我"));

    SUBCASE("没写 flow 的配方直接拒绝装载") {
        // 不知道挂哪条流程的配方是个空壳，与其装出来让人在现场纳闷，不如当场说清楚
        QJsonObject o = doc.toJson();
        o.remove(QStringLiteral("flow"));
        RecipeDoc bad;
        QString strWhy;
        CHECK_FALSE(bad.fromJson(o, &strWhy));
        CHECK(strWhy.contains(QStringLiteral("flow")));
    }

    SUBCASE("没固化过的编号不写进文件") {
        // 每份配方都凭空多一行 "recipeNo": 0 既没含义，又会让人以为 0 是个真型号
        RecipeDoc noNo = makeRecipe(0.5);
        CHECK(noNo.nRecipeNo == 0);
        CHECK_FALSE(noNo.toJson().contains(QStringLiteral("recipeNo")));
    }
}

// 20261105 ZJH P6 评审 3：定位方式在方案里、参数在配方里——配方存的是换类型之前那种的参数（认主 ShapeMatch，节点已是找圆）：
// 合成后那份进暂存、按找圆回缺省，认主改成找圆；认主对得上的照常覆盖
TEST_CASE("P6 review compose: a recipe holding another locator type's params gets them stashed by their owner") {
    Solution flow = makeFlowDoc();
    for (FlowNode& n : flow.stations[0].flow.nodes) {
        if (n.strName == QStringLiteral("轮廓匹配")) n.strType = QStringLiteral("FindCircle");   // 20261105 ZJH 方案里已换成找圆
    }
    RecipeDoc recipe = makeRecipe(0.62);
    ParamSet ps = recipe.mapParams.value(RecipeDoc::paramKey(QStringLiteral("工位1"), QStringLiteral("轮廓匹配")));
    ps.set(QStringLiteral("locatorOf"), QStringLiteral("ShapeMatch"));   // 20261105 ZJH 这份参数属于形状匹配
    recipe.mapParams.insert(RecipeDoc::paramKey(QStringLiteral("工位1"), QStringLiteral("轮廓匹配")), ps);
    Solution out;
    QString strErr;
    REQUIRE(composeSolution(flow, recipe, docRegistry(), &out, &strErr));
    const FlowNode* pNode = findNode(out, QStringLiteral("轮廓匹配"));
    REQUIRE(pNode != nullptr);
    CHECK(pNode->params.value(QStringLiteral("locatorOf")).toString() == QStringLiteral("FindCircle"));
    CHECK_FALSE(pNode->params.contains(QStringLiteral("minScore")));
    CHECK(pNode->params.value(QStringLiteral("locatorStash")).toMap().value(QStringLiteral("ShapeMatch")).toMap().value(QStringLiteral("minScore")).toDouble()
          == doctest::Approx(0.62));
    // 20261105 ZJH 没认主的老配方：照常整份覆盖
    Solution out2;
    REQUIRE(composeSolution(makeFlowDoc(), makeRecipe(0.62), docRegistry(), &out2, &strErr));
    CHECK(findNode(out2, QStringLiteral("轮廓匹配"))->params.value(QStringLiteral("minScore")).toDouble() == doctest::Approx(0.62));
}

TEST_CASE("配方合成: 配方的参数覆盖流程的基准值") {
    const Solution flow = makeFlowDoc();
    const RecipeDoc recipe = makeRecipe(0.62);   // 流程基准是 0.5，配方要 0.62

    Solution out;
    QString strErr;
    QStringList lstWarn;
    REQUIRE(composeSolution(flow, recipe, docRegistry(), &out, &strErr, &lstWarn));
    CHECK(strErr.isEmpty());

    const FlowNode* pNode = findNode(out, QStringLiteral("轮廓匹配"));
    REQUIRE(pNode != nullptr);
    CHECK(pNode->params.value(QStringLiteral("minScore")).toDouble() == doctest::Approx(0.62));   // 配方赢
    CHECK(out.strName == QStringLiteral("φ8 小件"));   // 界面上显示的是配方名，不是流程名
    CHECK(lstWarn.isEmpty());                          // 节点一一对上，没有可告警的

    SUBCASE("工位、相机、link 这些跟着流程走，配方不碰") {
        REQUIRE(out.stations.size() == 1);
        CHECK(out.stations.at(0).strName == QStringLiteral("工位1"));
        CHECK(out.stations.at(0).flow.nodes.size() == 2);
    }
}

TEST_CASE("配方合成: 流程后来加的节点——按缺省补齐并标出来，不是失败") {
    // 这是最要紧的一条"不失败"路径。流程加节点是正常演进，若为此让所有旧配方当场作废，
    // 用户那句「切换成旧配方也能生产旧型号」就直接废了
    Solution flow = makeFlowDoc();
    FlowNode added;
    added.strName = QStringLiteral("新加的卡尺");
    added.strType = QStringLiteral("Caliper");
    flow.stations[0].flow.nodes << added;

    const RecipeDoc recipe = makeRecipe(0.62);   // 这份老配方里没有「新加的卡尺」

    Solution out;
    QString strErr;
    QStringList lstWarn;
    REQUIRE(composeSolution(flow, recipe, docRegistry(), &out, &strErr, &lstWarn));   // ① 必须成功

    const FlowNode* pAdded = findNode(out, QStringLiteral("新加的卡尺"));
    REQUIRE(pAdded != nullptr);
    // ② 参数要按**规格缺省**真的填上，不能是空集——空集会让算子 applyParams 拿不到必填键
    CHECK(pAdded->params.keys().size() > 0);
    // ③ 要标出来，界面据此提示「本配方尚未设定这个节点」。不标的话用户永远不知道这里是缺省值
    CHECK(pAdded->extra.value(QStringLiteral("recipeUnset")).toBool());
    // ④ 告警里要点名是哪个节点，不能只说"有节点没设"
    CHECK(lstWarn.size() == 1);
    CHECK(lstWarn.at(0).contains(QStringLiteral("新加的卡尺")));
    // ⑤ 配方里**有**的那个节点不能被误标
    const FlowNode* pMatch = findNode(out, QStringLiteral("轮廓匹配"));
    REQUIRE(pMatch != nullptr);
    CHECK_FALSE(pMatch->extra.contains(QStringLiteral("recipeUnset")));
}

TEST_CASE("配方合成: 反复合成时，上一次的「尚未设定」要清掉") {
    // 同一个 Solution 对象会被反复合成（换配方就是再合成一次）。上一次留下的 recipeUnset
    // 不清的话会一直挂着，界面上那句「本配方尚未设定」就永远消不掉——用户补完参数也消不掉
    Solution flow = makeFlowDoc();
    FlowNode added;
    added.strName = QStringLiteral("新加的卡尺");
    added.strType = QStringLiteral("Caliper");
    flow.stations[0].flow.nodes << added;

    Solution out;
    QString strErr;
    // 第一次：用没有该节点的老配方合成 → 标上 recipeUnset
    REQUIRE(composeSolution(flow, makeRecipe(0.62), docRegistry(), &out, &strErr));
    REQUIRE(findNode(out, QStringLiteral("新加的卡尺"))->extra.value(QStringLiteral("recipeUnset")).toBool());

    // 第二次：换一份**补齐了**该节点的配方。注意底稿仍然是 flow（干净的），
    // 但真实场景里底稿可能就是上一次的产物，所以清标记这件事必须由 compose 自己负责
    RecipeDoc full = makeRecipe(0.7);
    ParamSet ps;
    ps.set(QStringLiteral("threshold"), 30.0);
    full.mapParams.insert(RecipeDoc::paramKey(QStringLiteral("工位1"), QStringLiteral("新加的卡尺")), ps);

    Solution out2 = out;   // 拿**带着标记的那份**当底稿，这才是会咬人的那条路
    REQUIRE(composeSolution(out2, full, docRegistry(), &out2, &strErr));
    CHECK_FALSE(findNode(out2, QStringLiteral("新加的卡尺"))->extra.contains(QStringLiteral("recipeUnset")));
}

TEST_CASE("配方合成: 合成产物要保住流程身份，不能因为名字换成配方名就丢了") {
    // 这条是被上面那条用例逼出来的：合成时 name 要换成配方名（界面上用户认的是配方），
    // 于是合成产物就说不出"这份跑的是哪条流程"了。而「另存为新配方」要知道往哪条流程上挂、
    // 下发给从机也要报流程身份——丢了这两件都做不成。第一版实现真的丢了，用例当场红
    const Solution flow = makeFlowDoc();
    Solution out;
    QString strErr;
    REQUIRE(composeSolution(flow, makeRecipe(0.62), docRegistry(), &out, &strErr));

    CHECK(out.strName == QStringLiteral("φ8 小件"));              // 显示名 = 配方名
    CHECK(flowNameOf(out) == QStringLiteral("AA区圆角"));         // 但身份还是那条流程
    CHECK(flowNameOf(flow) == QStringLiteral("AA区圆角"));        // 流程文档本身的身份就是它的 name

    SUBCASE("合成产物能再次当底稿——换配方走的就是这条路") {
        Solution again;
        REQUIRE(composeSolution(out, makeRecipe(0.8), docRegistry(), &again, &strErr));
        CHECK(findNode(again, QStringLiteral("轮廓匹配"))->params.value(QStringLiteral("minScore")).toDouble()
              == doctest::Approx(0.8));
        CHECK(flowNameOf(again) == QStringLiteral("AA区圆角"));   // 反复合成也不丢身份
    }

    SUBCASE("身份对不上照旧拒绝——保住身份不等于放宽校验") {
        RecipeDoc wrong = makeRecipe(0.5);
        wrong.strFlow = QStringLiteral("别的流程");
        Solution bad;
        CHECK_FALSE(composeSolution(out, wrong, docRegistry(), &bad, &strErr));
    }
}

TEST_CASE("配方合成: 流程后来删的节点——丢弃并告知，也不是失败") {
    // 旧配方里留着已删节点的参数是无害的历史包袱。为它拒绝装载会让老配方切不回去，
    // 而"切回旧配方也能生产旧型号"正是用户提这件事的初衷
    const Solution flow = makeFlowDoc();
    RecipeDoc recipe = makeRecipe(0.62);
    ParamSet ps;
    ps.set(QStringLiteral("threshold"), 12.5);
    recipe.mapParams.insert(RecipeDoc::paramKey(QStringLiteral("工位1"), QStringLiteral("早就删了的节点")), ps);

    Solution out;
    QString strErr;
    QStringList lstWarn;
    REQUIRE(composeSolution(flow, recipe, docRegistry(), &out, &strErr, &lstWarn));   // 成功
    CHECK(lstWarn.size() == 1);
    CHECK(lstWarn.at(0).contains(QStringLiteral("早就删了的节点")));
    CHECK(out.stations.at(0).flow.nodes.size() == 2);   // 没有凭空多出一个节点
}

TEST_CASE("配方合成: 配方引用的流程对不上——这一条必须失败") {
    // 唯一一条"宁可装不上也不能凑合"的路：名字对不上说明调用方拿错了文件。
    // 凑合装的话，参数会落到**同名但语义完全不同**的节点上（两条流程都有「工位1/轮廓匹配」
    // 是完全可能的），跑出来的结果看着正常、实则全错——比装载失败危险得多
    Solution flow = makeFlowDoc();
    flow.strName = QStringLiteral("别的流程");

    Solution out;
    QString strErr;
    CHECK_FALSE(composeSolution(flow, makeRecipe(0.62), docRegistry(), &out, &strErr));
    CHECK(strErr.contains(QStringLiteral("AA区圆角")));    // 点名配方要的是哪条
    CHECK(strErr.contains(QStringLiteral("别的流程")));    // 也点名实际给的是哪条
}

TEST_CASE("配方抽取: 从跑着的方案抽出全量参数，能原样合成回去") {
    const Solution flow = makeFlowDoc();
    Solution running;
    QString strErr;
    REQUIRE(composeSolution(flow, makeRecipe(0.62), docRegistry(), &running, &strErr));

    // 「另存为新配方」走的就是这条路
    const RecipeDoc saved = extractRecipe(running, QStringLiteral("AA区圆角"), QStringLiteral("φ12 大件"));
    CHECK(saved.strFlow == QStringLiteral("AA区圆角"));
    CHECK(saved.strName == QStringLiteral("φ12 大件"));
    CHECK(saved.mapParams.size() == 2);   // 两个节点全收，不做"跟缺省一样就省略"的优化

    // 抽出来再装回去，参数要一模一样——不然「另存为」就是个会悄悄改值的按钮
    Solution back;
    REQUIRE(composeSolution(flow, saved, docRegistry(), &back, &strErr));
    CHECK(findNode(back, QStringLiteral("轮廓匹配"))->params.value(QStringLiteral("minScore")).toDouble()
          == doctest::Approx(0.62));
}

TEST_CASE("配方文档: 存盘用原子写，半截文件不会顶掉好文件") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strPath = dir.path() + QStringLiteral("/φ8小件.recipe.json");

    RecipeDoc doc = makeRecipe(0.62);
    QString strErr;
    REQUIRE(doc.save(strPath, &strErr));

    RecipeDoc back;
    REQUIRE(back.load(strPath, &strErr));
    CHECK(back.strName == QStringLiteral("φ8 小件"));
    CHECK(back.mapParams.value(QStringLiteral("工位1/轮廓匹配")).value(QStringLiteral("minScore")).toDouble()
          == doctest::Approx(0.62));

    SUBCASE("名字没写时用文件名兜底") {
        // 现场手工拷一份文件改个名当新配方是很自然的操作，不该因为忘了改里面的 name
        // 就在下拉里显示成空白
        const QString strNoName = dir.path() + QStringLiteral("/手工拷的.recipe.json");
        RecipeDoc anon = makeRecipe(0.5);
        anon.strName.clear();
        REQUIRE(anon.save(strNoName, &strErr));
        RecipeDoc loaded;
        REQUIRE(loaded.load(strNoName, &strErr));
        CHECK(loaded.strName == QStringLiteral("手工拷的"));
    }

    SUBCASE("坏文件给出说得清的原因，不是静默失败") {
        const QString strBad = dir.path() + QStringLiteral("/坏的.recipe.json");
        QFile f(strBad);
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write("{ 这不是 JSON");
        f.close();
        RecipeDoc bad;
        QString strWhy;
        CHECK_FALSE(bad.load(strBad, &strWhy));
        CHECK_FALSE(strWhy.isEmpty());
    }
}

// 20260922 ZJH **装载入口**：换型真正走的那条路。两种格式都要认，而且老格式一个字都不用改——
// 用户现场那份、仓库里那 10 份方案的命都系在这条分支上
TEST_CASE("配方装载: 两种格式都认，老的整份方案原路不动") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strFlowDir = flowDirOf(dir.path());
    REQUIRE(QDir().mkpath(strFlowDir));

    // 一份流程 + 一份挂在它上面的配方
    Solution flow = makeFlowDoc();
    QString strErr;
    REQUIRE(flow.save(strFlowDir + QStringLiteral("/AA区圆角.flow.json"), &strErr));
    RecipeDoc recipe = makeRecipe(0.62);
    const QString strRecipePath = dir.path() + QStringLiteral("/φ8小件.recipe.json");
    REQUIRE(recipe.save(strRecipePath, &strErr));

    SUBCASE("装配方：读配方 → 找流程 → 合成，出来就是一份能跑的方案") {
        Solution out;
        QStringList lstWarn;
        REQUIRE(loadSolutionFile(strRecipePath, strFlowDir, docRegistry(), &out, &strErr, &lstWarn));
        CHECK(out.stations.size() == 1);                            // 工位来自流程
        CHECK(out.strName == QStringLiteral("φ8 小件"));            // 显示名来自配方
        CHECK(flowNameOf(out) == QStringLiteral("AA区圆角"));       // 身份还在
        CHECK(findNode(out, QStringLiteral("轮廓匹配"))->params.value(QStringLiteral("minScore")).toDouble()
              == doctest::Approx(0.62));                            // 参数来自配方
    }

    SUBCASE("装老的整份方案：原路走 Solution::load，一个字都不用改") {
        // 这一条护着用户现场那份和仓库里那 10 份。判据故意用"有工位、名字是方案自己的名字"，
        // 而不是"没报错"——没报错也可能装出一个空壳
        const QString strOld = dir.path() + QStringLiteral("/老方案.json");
        Solution legacy = makeFlowDoc();
        legacy.strName = QStringLiteral("老方案");
        REQUIRE(legacy.save(strOld, &strErr));

        Solution out;
        REQUIRE(loadSolutionFile(strOld, strFlowDir, docRegistry(), &out, &strErr));
        CHECK(out.strName == QStringLiteral("老方案"));
        CHECK(out.stations.size() == 1);
        CHECK(out.stations.at(0).flow.nodes.size() == 2);
    }

    SUBCASE("认配方靠的是文件内容不是文件名——现场改名改不掉它的本质") {
        // 把同一份配方存成一个完全不像配方的文件名，照样要认出来
        const QString strOddName = dir.path() + QStringLiteral("/随手起的名字.json");
        REQUIRE(recipe.save(strOddName, &strErr));
        Solution out;
        REQUIRE(loadSolutionFile(strOddName, strFlowDir, docRegistry(), &out, &strErr));
        CHECK(out.stations.size() == 1);   // 真的合成了，不是当老方案装出一个空壳
    }

    SUBCASE("配方拷来了、流程没拷——报错要指着流程说，别让人去翻配方") {
        // 现场最容易撞上的一条。只说"装载失败"的话，人会去翻配方文件，而问题根本不在那儿
        RecipeDoc orphan = makeRecipe(0.5);
        orphan.strFlow = QStringLiteral("根本没拷过来的流程");
        const QString strOrphanPath = dir.path() + QStringLiteral("/孤儿.recipe.json");
        REQUIRE(orphan.save(strOrphanPath, &strErr));

        Solution out;
        QString strWhy;
        CHECK_FALSE(loadSolutionFile(strOrphanPath, strFlowDir, docRegistry(), &out, &strWhy));
        CHECK(strWhy.contains(QStringLiteral("根本没拷过来的流程")));   // 点名缺的是哪条流程
        CHECK(strWhy.contains(QStringLiteral(".flow.json")));           // 也说出去哪儿找的
    }
}

// 20260922 ZJH **资产分层**（配方层 P2）。用户 09-22：「保留旧配方增加新配方…切换成旧配方也能生产
// 旧型号」。在此之前所有配方**共用同一批模型文件**（路径写死 `assets/<工位>/<节点>`），
// 于是在 φ12 上重训一次模板，φ8 那份当场被覆盖，切回去也生产不了了——那句话直接废掉。
TEST_CASE("资产分层: 前缀跟着当前配方走，老方案逐字不变") {
    SUBCASE("老的整份方案：退回 assets，与今天逐字相同——现场那些方案一个字都不用改") {
        Solution legacy = makeFlowDoc();
        CHECK(assetPrefixOf(legacy) == QStringLiteral("assets"));
    }

    SUBCASE("配方声明了自己的资产目录：跟着它走") {
        const Solution flow = makeFlowDoc();
        RecipeDoc recipe = makeRecipe(0.62);
        recipe.strAssetDir = QStringLiteral("assets/φ12_大件");
        Solution out;
        QString strErr;
        REQUIRE(composeSolution(flow, recipe, docRegistry(), &out, &strErr));
        CHECK(assetPrefixOf(out) == QStringLiteral("assets/φ12_大件"));
    }

    SUBCASE("**从有资产目录的配方切到没有的，旧前缀必须清掉**") {
        // 这是最容易漏的一条：同一个 Solution 对象会被反复合成（换配方就是再合成一次）。
        // 残留的前缀会让训练写进**上一份配方**的目录里——用户以为自己在改 B，实际把 A 的模板覆盖了，
        // 而且两边都不会报任何错
        const Solution flow = makeFlowDoc();
        RecipeDoc withDir = makeRecipe(0.62);
        withDir.strAssetDir = QStringLiteral("assets/φ12_大件");
        Solution out;
        QString strErr;
        REQUIRE(composeSolution(flow, withDir, docRegistry(), &out, &strErr));
        REQUIRE(assetPrefixOf(out) == QStringLiteral("assets/φ12_大件"));

        // 拿**带着前缀的那份**当底稿再合成一次，换成一份没声明资产目录的配方
        RecipeDoc noDir = makeRecipe(0.5);
        CHECK(noDir.strAssetDir.isEmpty());
        REQUIRE(composeSolution(out, noDir, docRegistry(), &out, &strErr));
        CHECK(assetPrefixOf(out) == QStringLiteral("assets"));
    }

    SUBCASE("资产目录要能原样往返，别在存盘时被吃掉") {
        RecipeDoc doc = makeRecipe(0.62);
        doc.strAssetDir = QStringLiteral("assets/φ12_大件");
        RecipeDoc back;
        QString strErr;
        REQUIRE(back.fromJson(doc.toJson(), &strErr));
        CHECK(back.strAssetDir == doc.strAssetDir);
    }
}

// 20260922 ZJH **存盘也要认配方**（复审查出来的真缺陷，后果是丢掉整份配方的参数）。
//
// 机理：合成出来的 Solution 的 extra 里带着 "flow"，而 Solution::toJson 的第一句是
// `QJsonObject o = extra;`——"flow" 被摊成**顶层键**，写出去的文件有 flow 却**没有 params**。
// 下次装载时 loadSolutionFile 的探针看见顶层 flow 就当配方读，params 取不到 ⇒
// 每个节点按规格缺省重填并标 recipeUnset：调了几天的分数阈值、ROI、模板路径全部归零，
// 而且界面上不拦不提示。触发它只需要「换型到某配方 → 点保存」或者关窗自动存。
//
// 这是 P0（存盘目标写错文件）的同一类故障从另一扇门又进来一次，所以把**存**这一侧也收口，
// 与**装**那一侧配成一对。判据要钉的是**往返之后参数还在**，不是"文件写出来了"
TEST_CASE("配方存盘: 存回去再装回来，参数一个都不能丢") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strFlowDir = flowDirOf(dir.path());
    REQUIRE(QDir().mkpath(strFlowDir));

    Solution flow = makeFlowDoc();
    QString strErr;
    REQUIRE(flow.save(strFlowDir + QStringLiteral("/AA区圆角.flow.json"), &strErr));

    RecipeDoc recipe = makeRecipe(0.62);
    recipe.nRecipeNo = 7;
    recipe.strAssetDir = QStringLiteral("assets/φ8小件");
    const QString strPath = dir.path() + QStringLiteral("/φ8小件.recipe.json");
    REQUIRE(recipe.save(strPath, &strErr));

    // 装出来 → 改一个参数（模拟用户在界面上调参）→ 存回去
    Solution running;
    REQUIRE(loadSolutionFile(strPath, strFlowDir, docRegistry(), &running, &strErr));
    REQUIRE(running.stations.size() == 1);
    running.stations[0].flow.nodes[1].params.set(QStringLiteral("minScore"), 0.77);

    REQUIRE_MESSAGE(saveSolutionFile(running, strPath, strFlowDir, &strErr), strErr.toStdString());

    // **再装回来**：这是唯一有意义的判据。修复前这里会拿到一份参数全是缺省的方案
    Solution back;
    QStringList lstWarn;
    REQUIRE(loadSolutionFile(strPath, strFlowDir, docRegistry(), &back, &strErr, &lstWarn));
    REQUIRE(back.stations.size() == 1);
    const FlowNode* pNode = findNode(back, QStringLiteral("轮廓匹配"));
    REQUIRE(pNode != nullptr);

    CHECK(pNode->params.value(QStringLiteral("minScore")).toDouble() == doctest::Approx(0.77));   // 改的那个值在
    CHECK_FALSE(pNode->extra.contains(QStringLiteral("recipeUnset")));   // 没有被当成"没设过"
    CHECK(lstWarn.isEmpty());                                            // 也没有"按缺省填入"的告警

    SUBCASE("型号与资产目录要保住——它们是原文件的属性，不该被存盘抹掉") {
        // recipeNo 没了等于这份配方的型号号被删了，PLC 那边当场对不上；
        // assetDir 没了会让下次装载退回共享的 assets/，把别的配方的模板当成自己的
        RecipeDoc reloaded;
        REQUIRE(reloaded.load(strPath, &strErr));
        CHECK(reloaded.nRecipeNo == 7);
        CHECK(reloaded.strAssetDir == QStringLiteral("assets/φ8小件"));
    }

    SUBCASE("拓扑改动写回流程文件——流程改一处，所有配方跟着走") {
        FlowNode added;
        added.strName = QStringLiteral("后加的卡尺");
        added.strType = QStringLiteral("Caliper");
        running.stations[0].flow.nodes << added;
        REQUIRE(saveSolutionFile(running, strPath, strFlowDir, &strErr));

        Solution flowBack;
        REQUIRE(flowBack.load(strFlowDir + QStringLiteral("/AA区圆角.flow.json"), &strErr));
        CHECK(flowBack.stations.at(0).flow.nodes.size() == 3);
        // 流程文件里不该留下配方独有的键
        CHECK_FALSE(flowBack.extra.contains(QStringLiteral("flow")));
        CHECK_FALSE(flowBack.extra.contains(QStringLiteral("assetDir")));
    }
}

TEST_CASE("配方存盘: 老的整份方案原路不动") {
    // 这一条护着现场那些还没拆成配方的方案：走的必须还是 Solution::save，行为逐字相同
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strPath = dir.path() + QStringLiteral("/老方案.json");
    Solution legacy = makeFlowDoc();
    legacy.strName = QStringLiteral("老方案");

    QString strErr;
    REQUIRE(saveSolutionFile(legacy, strPath, flowDirOf(dir.path()), &strErr));

    Solution back;
    REQUIRE(back.load(strPath, &strErr));
    CHECK(back.strName == QStringLiteral("老方案"));
    CHECK(back.stations.size() == 1);
    CHECK(findNode(back, QStringLiteral("轮廓匹配"))->params.value(QStringLiteral("minScore")).toDouble()
          == doctest::Approx(0.5));
    // 没有凭空生出一个 flows/ 目录——老方案不该被卷进配方那一套
    CHECK_FALSE(QFileInfo::exists(flowDirOf(dir.path())));
}

// 20260925 ZJH A3c（阿丘对照时挖出）：「本配方尚未设定」这个标记原先**活不过第一次存盘**——
// extractRecipe 把补上的规格缺省当成"这份配方的设定"全量写回文件，下次装载它就成了正常节点，
// 从此谁也看不出这个节点在这份配方里其实从没人调过。而且标记本身只写进日志，界面上根本看不见
namespace {
Solution flowWithAddedNode() {
    Solution flow = makeFlowDoc();
    FlowNode added;
    added.strName = QStringLiteral("新加的卡尺");
    added.strType = QStringLiteral("Caliper");
    flow.stations[0].flow.nodes << added;
    return flow;
}
}   // namespace

TEST_CASE("A3c 配方: 仍带「尚未设定」的节点不写回配方——标记要活过一次存盘") {
    Solution out;
    QString strErr;
    REQUIRE(composeSolution(flowWithAddedNode(), makeRecipe(0.62), docRegistry(), &out, &strErr));
    REQUIRE(findNode(out, QStringLiteral("新加的卡尺"))->extra.value(QStringLiteral("recipeUnset")).toBool());

    const RecipeDoc doc = extractRecipe(out, QStringLiteral("AA区圆角"), QStringLiteral("老配方"));
    CHECK_FALSE(doc.mapParams.contains(RecipeDoc::paramKey(QStringLiteral("工位1"), QStringLiteral("新加的卡尺"))));
    CHECK(doc.mapParams.contains(RecipeDoc::paramKey(QStringLiteral("工位1"), QStringLiteral("轮廓匹配"))));   // 设定过的照写

    // 拿这份抽出来的配方再合成一次：标记还在（修复前，缺省值已被写进配方，这里会变成"设定过了"）
    Solution again;
    REQUIRE(composeSolution(flowWithAddedNode(), doc, docRegistry(), &again, &strErr));
    CHECK(findNode(again, QStringLiteral("新加的卡尺"))->extra.value(QStringLiteral("recipeUnset")).toBool());
}

TEST_CASE("A3c 配方: 改过这个节点的任一参数 = 确认过，标记撤掉，之后照常写回") {
    Solution out;
    QString strErr;
    REQUIRE(composeSolution(flowWithAddedNode(), makeRecipe(0.62), docRegistry(), &out, &strErr));
    CHECK(recipeUnsetNodes(out) == QStringList{QStringLiteral("工位1 · 新加的卡尺")});   // 界面据此点名

    // 选一个 Caliper 真有的键来改
    QString strKey;
    for (const ParamSpec& s : docRegistry().paramSpecs(QStringLiteral("Caliper"))) {
        if (s.type == ParamType::Double) { strKey = s.strKey; break; }
    }
    REQUIRE_FALSE(strKey.isEmpty());
    QStringList lstFixes;
    const double dNow = findNode(out, QStringLiteral("新加的卡尺"))->params.value(strKey).toDouble();
    REQUIRE_MESSAGE(out.setParam(QStringLiteral("工位1"), QStringLiteral("新加的卡尺"), strKey, dNow,
                                 docRegistry(), &strErr, &lstFixes), strErr.toStdString());
    CHECK_FALSE(findNode(out, QStringLiteral("新加的卡尺"))->extra.contains(QStringLiteral("recipeUnset")));
    CHECK(recipeUnsetNodes(out).isEmpty());
    // 确认之后，存盘时它就照常进配方了
    const RecipeDoc doc = extractRecipe(out, QStringLiteral("AA区圆角"), QStringLiteral("老配方"));
    CHECK(doc.mapParams.contains(RecipeDoc::paramKey(QStringLiteral("工位1"), QStringLiteral("新加的卡尺"))));
}

TEST_CASE("R2 配方存盘: 存成功要清脏——否则换型确认窗谎称「有未存改动」，还要多存一遍") {
    // 20260925 ZJH P1 复查 R2：配方分支原先只调 doc.save（flow.save 作用在副本上），sol 的脏标记从不清。
    // 一次本不必要的重存一旦失败，换型就被拒，而实际上没有任何改动会丢
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    Solution out;
    QString strErr;
    REQUIRE(composeSolution(makeFlowDoc(), makeRecipe(0.62), docRegistry(), &out, &strErr));
    REQUIRE(out.setStationCalibration(QStringLiteral("工位1"), QStringLiteral("c.json"), &strErr));
    REQUIRE(out.isDirty());
    const QString strPath = dir.path() + QStringLiteral("/φ8.recipe.json");
    REQUIRE_MESSAGE(saveSolutionFile(out, strPath, dir.path() + QStringLiteral("/flows"), &strErr), strErr.toStdString());
    CHECK_FALSE(out.isDirty());
}

// 20260927 ZJH ②-V1（对照猫头鹰「工程文件比程序新就拒绝」）：更新版本的程序存的文件不打开、不覆盖。
// 不认识的新语义会被塞进 extra 静默丢掉照跑，主从指纹又不算 extra——这里宁可响亮地拒绝
namespace {
// 把盘上一个 JSON 文件的 version 改成 nVersion（模拟「更新版本的 Quartz 存的」）
void setFileVersion(const QString& strPath, int nVersion) {
    QFile file(strPath);
    REQUIRE(file.open(QIODevice::ReadOnly));
    QJsonObject o = QJsonDocument::fromJson(file.readAll()).object();
    file.close();
    o.insert(QStringLiteral("version"), nVersion);
    REQUIRE(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    file.write(QJsonDocument(o).toJson());
}
QByteArray bytesOf(const QString& strPath) {
    QFile file(strPath);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}
}   // namespace

TEST_CASE("②-V1: 格式版本比本程序新就拒绝；缺键、同版、更旧照常；写出写内容要的最低版本（Q2d：没有默认支写 1）") {
    QJsonObject o = makeFlowDoc().toJson();
    CHECK(o.value(QStringLiteral("version")).toInt() == 1);   // 20261011 ZJH Q2d：没有默认支，写 1（旧程序照旧能开）
    Solution sol;
    QString strErr;
    o.insert(QStringLiteral("version"), kFileFormatVersion + 1);
    CHECK_FALSE(sol.fromJson(o, &strErr));
    CHECK(strErr.contains(QStringLiteral("格式版本")));
    CHECK(strErr.contains(QStringLiteral("升级")));
    o.insert(QStringLiteral("version"), kFileFormatVersion);
    CHECK(sol.fromJson(o, &strErr));
    o.insert(QStringLiteral("version"), 0);   // 更旧：照常打开（不照搬 CalibTable 的 != 1）
    CHECK(sol.fromJson(o, &strErr));
    CHECK(sol.toJson().value(QStringLiteral("version")).toInt() == 1);   // 20261011 ZJH Q2d：写内容要的最低版本
    o.remove(QStringLiteral("version"));      // 有版本号之前的文件
    CHECK(sol.fromJson(o, &strErr));

    QJsonObject r = makeRecipe(0.6).toJson();
    RecipeDoc doc;
    r.insert(QStringLiteral("version"), kFileFormatVersion + 1);
    CHECK_FALSE(doc.fromJson(r, &strErr));
    CHECK(strErr.contains(QStringLiteral("配方文件")));
    r.insert(QStringLiteral("version"), 0);
    CHECK(doc.fromJson(r, &strErr));
    // 20261024 ZJH P2-a5 评审第二轮重要 3：读进来的老配方写回保留它的版本（0 按 1）——带着老连线的不能被当成新格式；新建的写本程序的格式
    CHECK(doc.toJson().value(QStringLiteral("version")).toInt() == 1);   // 20261011 ZJH Q2d：配方一律 1
    CHECK(RecipeDoc().toJson().value(QStringLiteral("version")).toInt() == kRecipeFormatVersion);
}

TEST_CASE("②-V1: 配方或它要的流程是更新版本存的——装不上，报格式版本") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strFlowDir = flowDirOf(dir.path());
    REQUIRE(QDir().mkpath(strFlowDir));
    const QString strFlowPath = strFlowDir + QStringLiteral("/AA区圆角.flow.json");
    const QString strPath = dir.path() + QStringLiteral("/φ8小件.recipe.json");
    QString strErr;
    REQUIRE(makeFlowDoc().save(strFlowPath, &strErr));
    REQUIRE(makeRecipe(0.6).save(strPath, &strErr));
    Solution out;
    REQUIRE_MESSAGE(loadSolutionFile(strPath, strFlowDir, docRegistry(), &out, &strErr), strErr.toStdString());   // 夹具前提
    setFileVersion(strFlowPath, kFileFormatVersion + 1);
    CHECK_FALSE(loadSolutionFile(strPath, strFlowDir, docRegistry(), &out, &strErr));
    CHECK(strErr.contains(QStringLiteral("格式版本")));
    setFileVersion(strFlowPath, kFileFormatVersion);
    setFileVersion(strPath, kFileFormatVersion + 1);
    CHECK_FALSE(loadSolutionFile(strPath, strFlowDir, docRegistry(), &out, &strErr));
    CHECK(strErr.contains(QStringLiteral("配方文件")));
}

TEST_CASE("②-V1: 存盘不覆盖更新版本存的文件——流程、配方、老整份方案三处都拦，一个字节都不写") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strFlowDir = flowDirOf(dir.path());
    REQUIRE(QDir().mkpath(strFlowDir));
    const QString strFlowPath = strFlowDir + QStringLiteral("/AA区圆角.flow.json");
    const QString strPath = dir.path() + QStringLiteral("/φ8小件.recipe.json");
    QString strErr;
    REQUIRE(makeFlowDoc().save(strFlowPath, &strErr));
    REQUIRE(makeRecipe(0.6).save(strPath, &strErr));
    Solution running;
    REQUIRE(loadSolutionFile(strPath, strFlowDir, docRegistry(), &running, &strErr));
    running.stations[0].flow.nodes[1].params.set(QStringLiteral("minScore"), 0.77);

    // 打开之后配方被更新版本的程序改写过：拒绝，流程文件也没被先写掉（先查全部目标再写）
    setFileVersion(strPath, kFileFormatVersion + 1);
    const QByteArray baFlow = bytesOf(strFlowPath);
    const QByteArray baRecipe = bytesOf(strPath);
    CHECK_FALSE(saveSolutionFile(running, strPath, strFlowDir, &strErr));
    CHECK(strErr.contains(QStringLiteral("更新版本")));
    CHECK(bytesOf(strFlowPath) == baFlow);
    CHECK(bytesOf(strPath) == baRecipe);

    // 流程文件是更新版本存的：同样拒绝，配方不动
    setFileVersion(strPath, kFileFormatVersion);
    setFileVersion(strFlowPath, kFileFormatVersion + 1);
    const QByteArray baFlow2 = bytesOf(strFlowPath);
    const QByteArray baRecipe2 = bytesOf(strPath);
    CHECK_FALSE(saveSolutionFile(running, strPath, strFlowDir, &strErr));
    CHECK(bytesOf(strFlowPath) == baFlow2);
    CHECK(bytesOf(strPath) == baRecipe2);

    // 两处都回到本程序的版本：照常存下
    setFileVersion(strFlowPath, kFileFormatVersion);
    CHECK_MESSAGE(saveSolutionFile(running, strPath, strFlowDir, &strErr), strErr.toStdString());

    // 老的整份方案：目标文件是更新版本存的，拒绝
    const QString strLegacy = dir.path() + QStringLiteral("/老方案.json");
    Solution legacy = makeFlowDoc();
    legacy.strName = QStringLiteral("老方案");
    REQUIRE(saveSolutionFile(legacy, strLegacy, strFlowDir, &strErr));
    setFileVersion(strLegacy, kFileFormatVersion + 1);
    const QByteArray baLegacy = bytesOf(strLegacy);
    CHECK_FALSE(saveSolutionFile(legacy, strLegacy, strFlowDir, &strErr));
    CHECK(bytesOf(strLegacy) == baLegacy);
}

// 20261011 ZJH Q2c-T11（ADR 0009）：配方格式下方案保护段随流程文件走——加了保护存盘再装回来还在；同一流程的另一份配方也锁着（同一把锁）
TEST_CASE("Q2c-T11 配方格式：保护段写进流程文件，存盘再装回来还在，同一流程的另一份配方同一把锁") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strFlowDir = flowDirOf(dir.path());
    REQUIRE(QDir().mkpath(strFlowDir));
    Solution flow = makeFlowDoc();
    QString strErr;
    REQUIRE(flow.save(strFlowDir + QStringLiteral("/AA区圆角.flow.json"), &strErr));
    const QString strPathA = dir.path() + QStringLiteral("/A.recipe.json");
    const QString strPathB = dir.path() + QStringLiteral("/B.recipe.json");
    RecipeDoc recipeA = makeRecipe(0.62);
    recipeA.nRecipeNo = 1;
    REQUIRE(recipeA.save(strPathA, &strErr));
    RecipeDoc recipeB = makeRecipe(0.70);
    recipeB.nRecipeNo = 2;
    REQUIRE(recipeB.save(strPathB, &strErr));
    // 20261011 ZJH 装 A → 上锁 → 存回去
    Solution running;
    REQUIRE(loadSolutionFile(strPathA, strFlowDir, docRegistry(), &running, &strErr));
    REQUIRE(quartz::ui::setProtection(&running, QStringLiteral("abcd"), &strErr));
    REQUIRE_MESSAGE(saveSolutionFile(running, strPathA, strFlowDir, &strErr), strErr.toStdString());
    // 20261011 ZJH 再装 A：还锁着、口令认
    Solution backA;
    REQUIRE(loadSolutionFile(strPathA, strFlowDir, docRegistry(), &backA, &strErr));
    CHECK(quartz::ui::isProtected(backA));
    CHECK(quartz::ui::verifyProtection(backA.extra.value(quartz::ui::keyProtection()).toObject(), QStringLiteral("abcd")));
    // 20261011 ZJH 装同一流程的 B：同一把锁（锁号相同）
    Solution backB;
    REQUIRE(loadSolutionFile(strPathB, strFlowDir, docRegistry(), &backB, &strErr));
    CHECK(quartz::ui::isProtected(backB));
    CHECK(quartz::ui::protectionId(backB) == quartz::ui::protectionId(backA));
    // 20261011 ZJH 保护段不在配方文件里（锁在流程上）
    RecipeDoc docA;
    REQUIRE(docA.load(strPathA, &strErr));
    CHECK_FALSE(docA.extra.contains(quartz::ui::keyProtection()));
}

// 20261026 ZJH P2-f2a（裁定 P2f2-2）：方案级工位（装配标定点）的节点参数不进配方、合成时取流程里的——不打「尚未设定」、
// 老配方里存过的同名键静默不用（不报「流程里已经不存在」）；换到全缺省的新配方它也是训练过的那份
TEST_CASE("P2-f2a recipe layer: a solution scoped station keeps the flow's params on compose, is not extracted, and is never marked unset") {
    Solution flow = makeFlowDoc();
    StationDef cal;   // 20261026 ZJH 方案级工位：一个轮廓匹配，流程里训过的那份参数
    cal.strName = QStringLiteral("装配1·标定点1");
    cal.extra.insert(QLatin1String(kSolutionScopedKey), true);
    FlowNode mk;
    mk.strName = QStringLiteral("Mark");
    mk.strType = QStringLiteral("ShapeMatch");
    mk.params.set(QStringLiteral("minScore"), 0.77);
    mk.extra.insert(QStringLiteral("recipeUnset"), true);   // 20261026 ZJH 底稿是上一次合成的产物（带着标记）：合成要把它清掉
    cal.flow.nodes << mk;
    flow.stations << cal;
    RecipeDoc recipe = makeRecipe(0.62);
    ParamSet psOld;   // 20261026 ZJH 老配方里存过这个节点（升级前随配方存的）
    psOld.set(QStringLiteral("minScore"), 0.11);
    recipe.mapParams.insert(RecipeDoc::paramKey(cal.strName, QStringLiteral("Mark")), psOld);
    Solution out;
    QString strErr;
    QStringList lstWarn;
    REQUIRE(composeSolution(flow, recipe, docRegistry(), &out, &strErr, &lstWarn));
    const StationDef* pCal = out.station(cal.strName);
    REQUIRE(pCal != nullptr);
    CHECK(pCal->flow.nodes.at(0).params.value(QStringLiteral("minScore")).toDouble() == doctest::Approx(0.77));   // 20261026 ZJH 流程那份
    CHECK_FALSE(pCal->flow.nodes.at(0).extra.contains(QStringLiteral("recipeUnset")));
    CHECK(lstWarn.isEmpty());   // 20261026 ZJH 老配方的同名键不报
    // 20261026 ZJH 全缺省的新配方（一个键都没有）：照样是流程那份、不打标记
    RecipeDoc blank;
    blank.strName = QStringLiteral("新品");
    blank.strFlow = flow.strName;
    Solution out2;
    REQUIRE(composeSolution(flow, blank, docRegistry(), &out2, &strErr));
    CHECK(out2.station(cal.strName)->flow.nodes.at(0).params.value(QStringLiteral("minScore")).toDouble() == doctest::Approx(0.77));
    CHECK_FALSE(out2.station(cal.strName)->flow.nodes.at(0).extra.contains(QStringLiteral("recipeUnset")));
    CHECK(out2.station(QStringLiteral("工位1"))->flow.nodes.at(1).extra.value(QStringLiteral("recipeUnset")).toBool());   // 20261026 ZJH 对照：普通工位照打
    // 20261026 ZJH 抽取不收方案级工位
    const RecipeDoc saved = extractRecipe(out, flow.strName, QStringLiteral("φ12"));
    CHECK_FALSE(saved.mapParams.contains(RecipeDoc::paramKey(cal.strName, QStringLiteral("Mark"))));
    CHECK(saved.mapParams.contains(RecipeDoc::paramKey(QStringLiteral("工位1"), QStringLiteral("轮廓匹配"))));
    CHECK(isSolutionScopedStation(cal));
    CHECK_FALSE(isSolutionScopedStation(flow.stations.at(0)));
}

namespace {   // 20261029 ZJH 本文件内的小工具
// 20261029 ZJH 全仓审核 A2-13 / A2-7：读一个文件的全部字节（不在 = 空）
QByteArray docFileBytes(const QString& strPath) {
    QFile f(strPath);                                  // 20261029 ZJH 要读的文件
    if (!f.open(QIODevice::ReadOnly)) return {};       // 20261029 ZJH 打不开：当空
    return f.readAll();                                // 20261029 ZJH 全部字节
}
}   // namespace

// 20261029 ZJH 全仓审核 A2-13：配方分支先写流程、再写配方——配方写不进时，刚写的流程要退回原样（原来留着新流程：
// 改了节点名的流程配上旧键的配方，崩溃 / 断电后旧键被当孤儿丢掉，节点按缺省跑）。流程原来不在的，退回 = 删掉刚写的
TEST_CASE("A2-13 recipe save: when the recipe file cannot be written the flow file written just before it is put back (old bytes, or removed when it was new)") {
    QTemporaryDir dir;                                              // 20261029 ZJH 临时目录
    REQUIRE(dir.isValid());   // 20261029 ZJH 临时目录建成了（前提）
    const QString strFlowDir = dir.path() + QStringLiteral("/flows");   // 20261029 ZJH 流程目录
    Solution sol;                                                   // 20261029 ZJH 合成产物（extra 里有流程名）
    sol.strName = QStringLiteral("配方甲");   // 20261029 ZJH 配方名（合成产物的 name 是配方名）
    sol.extra.insert(QStringLiteral("flow"), QStringLiteral("F"));   // 20261029 ZJH 合成产物：引用流程 F
    StationDef st;                                                  // 20261029 ZJH 一个工位、一个节点
    st.strName = QStringLiteral("工位1");   // 20261029 ZJH 工位名
    FlowNode node;   // 20261029 ZJH 一个节点
    node.strName = QStringLiteral("旧名");   // 20261029 ZJH 改名前的节点名
    node.strType = QStringLiteral("Caliper");   // 20261029 ZJH 类型：卡尺
    st.flow.nodes << node;   // 20261029 ZJH 节点进工位
    sol.stations << st;   // 20261029 ZJH 工位进方案
    QString strErr;                                                 // 20261029 ZJH 原因
    const QString strFlowPath = strFlowDir + QStringLiteral("/F.flow.json");   // 20261029 ZJH 盘上已有的流程
    REQUIRE(flowDocOf(sol, QStringLiteral("F")).save(strFlowPath, &strErr));   // 20261029 ZJH 先写出流程 F（节点叫「旧名」）
    const QByteArray baBefore = docFileBytes(strFlowPath);          // 20261029 ZJH 写之前的原字节
    REQUIRE_FALSE(baBefore.isEmpty());   // 20261029 ZJH 前提：读到了原字节
    sol.stations[0].flow.nodes[0].strName = QStringLiteral("新名");   // 20261029 ZJH 改了节点名（流程层改动）
    const QString strRecipe = dir.path() + QStringLiteral("/r.recipe.json");   // 20261029 ZJH 配方路径是个目录：配方一定写不进
    REQUIRE(QDir().mkpath(strRecipe));   // 20261029 ZJH 配方路径上建个同名目录
    CHECK_FALSE(saveSolutionFile(sol, strRecipe, strFlowDir, &strErr));   // 20261029 ZJH 配方写不进：整体失败
    CHECK(docFileBytes(strFlowPath) == baBefore);                   // 20261029 ZJH 流程退回原样（修复前是「新名」那份）
    // 20261029 ZJH 流程原来不在：退回 = 删掉刚写的，不留「有流程没配方」的半套
    sol.extra.insert(QStringLiteral("flow"), QStringLiteral("G"));   // 20261029 ZJH 换成一条盘上还没有的流程
    CHECK_FALSE(saveSolutionFile(sol, strRecipe, strFlowDir, &strErr));   // 20261029 ZJH 配方写不进：整体失败
    CHECK_FALSE(QFileInfo::exists(strFlowDir + QStringLiteral("/G.flow.json")));   // 20261029 ZJH 刚写的流程删掉了
}

// 20261029 ZJH 全仓审核 A2-7：存盘写流程之前过一遍流程名——带「/」的名字会在 flows 下开出子目录（t1_demo.json 的名字里有 6 个），
// 带「:」会写成 NTFS 备用数据流。只拦写出新文件：盘上已经在的流程（升级前写出来的嵌套那份）照样能存
TEST_CASE("A2-7 recipe save: a flow name that cannot be a file name is refused before a new flow file is written; a flow already on disk under such a name still saves") {
    QTemporaryDir dir;                                              // 20261029 ZJH 临时目录
    REQUIRE(dir.isValid());   // 20261029 ZJH 临时目录建成了（前提）
    const QString strFlowDir = dir.path() + QStringLiteral("/flows");   // 20261029 ZJH 流程目录
    Solution sol;                                                   // 20261029 ZJH 老的整份方案，名字带斜杠
    sol.strName = QStringLiteral("T1 示例/浓度/OCR");   // 20261029 ZJH 名字带两个「/」（同 t1_demo.json）
    StationDef st;   // 20261029 ZJH 一个工位
    st.strName = QStringLiteral("工位1");   // 20261029 ZJH 工位名
    sol.stations << st;   // 20261029 ZJH 工位进方案
    QString strErr;                                                 // 20261029 ZJH 原因
    // 20261029 ZJH 存到配方文件名上 → 走配方分支 → 流程名就是方案名
    CHECK_FALSE(saveSolutionFile(sol, dir.path() + QStringLiteral("/x.recipe.json"), strFlowDir, &strErr));   // 20261029 ZJH 拒存
    CHECK(strErr.contains(QStringLiteral("当不了文件名")));   // 20261029 ZJH 原因点名名字当不了文件名
    CHECK_FALSE(QFileInfo::exists(strFlowDir + QStringLiteral("/T1 示例")));          // 20261029 ZJH 没开出子目录
    CHECK_FALSE(QFileInfo::exists(dir.path() + QStringLiteral("/x.recipe.json")));    // 20261029 ZJH 配方也没写
    // 20261029 ZJH 合成产物引用的流程已经在盘上（升级前写出来的嵌套那份）：照样能存，不让现场的配方存不了盘
    Solution comp = sol;                                            // 20261029 ZJH 合成产物
    comp.strName = QStringLiteral("配方甲");   // 20261029 ZJH 配方名
    comp.extra.insert(QStringLiteral("flow"), QStringLiteral("旧/嵌套"));   // 20261029 ZJH 引用升级前写出的嵌套流程
    REQUIRE(flowDocOf(comp, QStringLiteral("旧/嵌套")).save(strFlowDir + QStringLiteral("/旧/嵌套.flow.json"), &strErr));   // 20261029 ZJH 造出升级前写出的嵌套流程
    CHECK_MESSAGE(saveSolutionFile(comp, dir.path() + QStringLiteral("/甲.recipe.json"), strFlowDir, &strErr), strErr.toStdString());   // 20261029 ZJH 照样存得下
}

// 20261029 ZJH 全仓审核相邻问题（与 A2-6 同类，saveSolutionFile 一侧）：老的整份方案存到 .recipe.json 路径上会走配方分支，
// 原来盘上已有同名流程就直接覆盖——那份流程可能是这份方案以前的拓扑，也可能是另一份同名方案的，挂在它上面的配方全被换成这份的拓扑。
// 现在同 RecipeManager 另存为配方：拓扑（工位、节点名与类型、连线、群组）一致才写，不一致或读不出都拒绝并说明，一个字节都不写
TEST_CASE("A2-6 recipe save: a whole old-format solution saved to a .recipe.json path refuses to overwrite a same-name flow with a different topology (or an unreadable one); same topology still saves") {
    QTemporaryDir dir;                                              // 20261029 ZJH 临时目录
    REQUIRE(dir.isValid());   // 20261029 ZJH 临时目录建成了（前提）
    const QString strFlowDir = dir.path() + QStringLiteral("/flows");   // 20261029 ZJH 流程目录
    const QString strFlowPath = strFlowDir + QStringLiteral("/AA区圆角.flow.json");   // 20261029 ZJH 同名流程文件
    QString strErr;                                                 // 20261029 ZJH 原因
    // 20261029 ZJH 盘上已有同名流程：另一份同名方案写的，多一个节点（拓扑不同）
    Solution other = makeFlowDoc();                                 // 20261029 ZJH 别的方案（同名）
    FlowNode extra;   // 20261029 ZJH 多出来的节点
    extra.strName = QStringLiteral("卡尺");
    extra.strType = QStringLiteral("Caliper");
    other.stations[0].flow.nodes << extra;
    REQUIRE(other.save(strFlowPath, &strErr));                      // 20261029 ZJH 写出盘上那份
    const QByteArray baBefore = docFileBytes(strFlowPath);          // 20261029 ZJH 原字节
    Solution legacy = makeFlowDoc();                                // 20261029 ZJH 老的整份方案（不是合成产物），名字 = 流程名
    const QString strRecipe = dir.path() + QStringLiteral("/甲.recipe.json");   // 20261029 ZJH 存到配方文件名上
    CHECK_FALSE(saveSolutionFile(legacy, strRecipe, strFlowDir, &strErr));   // 20261029 ZJH 拓扑不同：拒绝（修前直接覆盖）
    CHECK(strErr.contains(QStringLiteral("AA区圆角")));            // 20261029 ZJH 点名哪条流程
    CHECK(docFileBytes(strFlowPath) == baBefore);                   // 20261029 ZJH 盘上流程一个字节没动
    CHECK_FALSE(QFileInfo::exists(strRecipe));                      // 20261029 ZJH 配方也没写
    // 20261029 ZJH 盘上那份读不出（坏了）：没法确认是不是自己的，同样拒绝
    {
        QFile fBad(strFlowPath);                                    // 20261029 ZJH 改坏它
        REQUIRE(fBad.open(QIODevice::WriteOnly | QIODevice::Truncate));
        fBad.write("{ 坏了");
    }
    const QByteArray baBad = docFileBytes(strFlowPath);             // 20261029 ZJH 坏文件的原字节
    CHECK_FALSE(saveSolutionFile(legacy, strRecipe, strFlowDir, &strErr));   // 20261029 ZJH 读不出：拒绝
    CHECK(docFileBytes(strFlowPath) == baBad);                      // 20261029 ZJH 坏文件原样留着给人查
    CHECK_FALSE(QFileInfo::exists(strRecipe));                      // 20261029 ZJH 配方没写
    // 20261029 ZJH 对照：盘上那份就是这份方案的拓扑（只差参数）——照常写回（脏了的流程层设置要带过去）
    Solution same = makeFlowDoc();                                  // 20261029 ZJH 同拓扑
    same.stations[0].flow.nodes[1].params.set(QStringLiteral("minScore"), 0.9);   // 20261029 ZJH 参数不同不算
    REQUIRE(same.save(strFlowPath, &strErr));                       // 20261029 ZJH 盘上换成同拓扑那份
    CHECK_MESSAGE(saveSolutionFile(legacy, strRecipe, strFlowDir, &strErr), strErr.toStdString());   // 20261029 ZJH 照常存下
    CHECK(QFileInfo::exists(strRecipe));                            // 20261029 ZJH 配方写出来了
    // 20261029 ZJH 目标配方已经挂在这条流程上（上一次存盘写成的，内存里的方案仍是老格式）：改了拓扑再存，比的是自己上次写的流程——照常存下，不误拦
    FlowNode added;   // 20261029 ZJH 加一个节点（拓扑变了）
    added.strName = QStringLiteral("卡尺2");
    added.strType = QStringLiteral("Caliper");
    legacy.stations[0].flow.nodes << added;
    CHECK_MESSAGE(saveSolutionFile(legacy, strRecipe, strFlowDir, &strErr), strErr.toStdString());   // 20261029 ZJH 照常存下
    // 20261029 ZJH 换一个还不存在的配方文件名、拓扑又与盘上不同：照样拒绝（放行只认「目标就挂在这条流程上」）
    Solution changed = makeFlowDoc();   // 20261029 ZJH 盘上那份已有「卡尺2」，这份没有
    CHECK_FALSE(saveSolutionFile(changed, dir.path() + QStringLiteral("/乙.recipe.json"), strFlowDir, &strErr));   // 20261029 ZJH 拒绝
    CHECK_FALSE(QFileInfo::exists(dir.path() + QStringLiteral("/乙.recipe.json")));   // 20261029 ZJH 没写
}

// 20261029 ZJH 全仓审核 A2-8 兼容：10-29 之前示教存下的穴位指纹（模型区域那一段是空串）装载时换成新算法的——
// 换了才查得出之后拖模型区域；只是同一份判定换个写法，不置脏（不弹「有未存改动」）
TEST_CASE("A2-8 load: a cavity fingerprint stored by the old algorithm is upgraded on load without marking the solution dirty") {
    QTemporaryDir dir;                                              // 20261029 ZJH 临时目录
    REQUIRE(dir.isValid());   // 20261029 ZJH 前提
    Solution sol = makeFlowDoc();                                   // 20261029 ZJH 老的整份方案：图像源 → 轮廓匹配
    FlowNode& node = sol.stations[0].flow.nodes[1];                 // 20261029 ZJH 轮廓匹配（ShapeMatch）
    // 20261029 ZJH 指纹用到的键全部写明（不靠规格缺省，老算法的原文好逐字拼）
    node.params.set(QStringLiteral("refImage"), QStringLiteral("a.png"));
    node.params.set(QStringLiteral("modelFile"), QString());
    node.params.set(QStringLiteral("modelRoi"), QVariantMap{{QStringLiteral("r1"), 10.0}, {QStringLiteral("c1"), 20.0},
                                                            {QStringLiteral("r2"), 110.0}, {QStringLiteral("c2"), 120.0}});
    node.params.set(QStringLiteral("trainRequest"), 1);
    node.params.set(QStringLiteral("templates"), QString());
    node.params.set(QStringLiteral("originRow"), 0.0);
    node.params.set(QStringLiteral("originCol"), 0.0);
    node.params.set(QStringLiteral("cavities"), QStringLiteral(R"js([{"r":1,"c":2}])js"));   // 20261029 ZJH 示教了一个穴
    // 20261029 ZJH 老算法：模型区域那一段是空串
    const QString strLegacy = QString::fromLatin1(QCryptographicHash::hash(
        QStringLiteral("refImage=a.png\x1f" "modelFile=\x1f" "modelRoi=\x1f" "trainRequest=1\x1f" "templates=\x1f" "originRow=0\x1f" "originCol=0").toUtf8(),
        QCryptographicHash::Md5).toHex().left(16));
    node.params.set(QStringLiteral("cavityFp"), strLegacy);          // 20261029 ZJH 盘上存的是老指纹
    const QString strPath = dir.path() + QStringLiteral("/老方案.json");   // 20261029 ZJH 方案文件
    QString strErr;                                                 // 20261029 ZJH 原因
    REQUIRE(sol.save(strPath, &strErr));                            // 20261029 ZJH 写盘
    Solution back;                                                  // 20261029 ZJH 装回来
    REQUIRE_MESSAGE(loadSolutionFile(strPath, flowDirOf(dir.path()), docRegistry(), &back, &strErr), strErr.toStdString());
    const FlowNode* pBack = findNode(back, QStringLiteral("轮廓匹配"));   // 20261029 ZJH 那个节点
    REQUIRE(pBack != nullptr);
    const QString strNow = pBack->params.value(QStringLiteral("cavityFp")).toString();   // 20261029 ZJH 装载后的指纹
    CHECK(strNow != strLegacy);                                     // 20261029 ZJH 换掉了
    CHECK(strNow == cavityModelFingerprint(QStringLiteral("ShapeMatch"), pBack->params, &docRegistry()));   // 20261029 ZJH 换成新算法的
    CHECK_FALSE(back.isDirty());                                    // 20261029 ZJH 不置脏
}
