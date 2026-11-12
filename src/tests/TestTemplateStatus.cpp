// 20261011 ZJH Q3-T2 模板状态（A 面「模板状态」面板与装配看板「当前品种的模板」共用；设计 docs/superpowers/specs/2026-10-11-quartz-q3-a-face-design.md §1.2）。
//
// 为什么非测不可：
//   · 操作员只看得到这一处模板状态——版本号说错（把未登记说成 v1、把读坏的版本库当空表）会让人以为模板是好的；
//   · 连续定位失败只数模板节点：把判定 / 测量节点的 NG 也算进来，整列都是红的，等于没有提示。
#include <doctest/doctest.h>

#include "DisplayPack.h"       // vision::NodeBrief
#include "PluginHost.h"
#include "RecipeDoc.h"         // vision::assetPrefixOf
#include "Solution.h"
#include "TemplateAccess.h"    // readEntryModel
#include "TemplateList.h"      // 20261112 ZJH 遗留修 2：parseTemplates（核对存回去的清单）
#include "TemplateEntries.h"
#include "TemplateStatus.h"    // 被测
#include "TemplateVersions.h"
#include "ToolRegistry.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <algorithm>

using namespace quartz;
using namespace quartz::vision;
using namespace quartz::ui;

namespace {

// 20261011 ZJH 真实插件注册表（规格决定哪些节点要训练）
ToolRegistry& statusReg() {
    static ToolRegistry s;
    static bool bLoaded = false;
    if (!bLoaded) {
        PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s);
        bLoaded = true;
    }
    return s;
}

FlowNode statusNode(const QString& strName, const QString& strType) {
    FlowNode n;
    n.strName = strName;
    n.strType = strType;
    return n;
}

// 20261011 ZJH 检测工位「工位1」：图像源 → A（训过）/ B（没训）/ C（训过、版本库坏）/ D（训过、没登记）/ E（训过、回测被停止）/ 斑点（不要训练）
Solution statusSolution() {
    Solution sol = Solution::makeEmpty(QStringLiteral("模板状态"));
    StationDef st;
    st.strName = QStringLiteral("工位1");
    auto trained = [](const QString& strName) {
        FlowNode n = statusNode(strName, QStringLiteral("ShapeMatch"));
        n.params.set(QStringLiteral("refImage"), QStringLiteral("assets/工位1/%1.ref.png").arg(strName));
        return n;
    };
    st.flow.nodes << statusNode(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << trained(QStringLiteral("A"))
                  << statusNode(QStringLiteral("B"), QStringLiteral("ShapeMatch")) << trained(QStringLiteral("C")) << trained(QStringLiteral("D"))
                  << trained(QStringLiteral("E")) << statusNode(QStringLiteral("斑点"), QStringLiteral("Blob"));
    for (const char* sz : {"A", "B", "C", "D", "E", "斑点"}) st.flow.edges << FlowEdge{QStringLiteral("图像源"), QString::fromUtf8(sz)};
    sol.stations.push_back(st);
    return sol;
}

// 20261011 ZJH 按节点找一条清单条目 / 一行状态（没有就停：不能对空取值）
TemplateEntry entryOf(const Solution& sol, const QString& strNode) {
    const TemplateEntryList lst = templateEntries(sol, statusReg());
    const auto it = std::find_if(lst.vecEntries.cbegin(), lst.vecEntries.cend(), [&](const TemplateEntry& e) { return e.strNode == strNode; });
    REQUIRE_MESSAGE(it != lst.vecEntries.cend(), "清单里没有 " << strNode.toStdString());
    return *it;
}
TemplateStatusRow rowOf(const QVector<TemplateStatusRow>& vec, const QString& strNode) {
    const auto it = std::find_if(vec.cbegin(), vec.cend(), [&](const TemplateStatusRow& r) { return r.strNode == strNode; });
    REQUIRE_MESSAGE(it != vec.cend(), "状态行里没有 " << strNode.toStdString());
    return *it;
}

NodeBrief brief(const QString& strNode, bool bOk, abi::ToolStatus eStatus = abi::ToolStatus::Ok) {
    NodeBrief b;
    b.strNode = strNode;
    b.bOk = bOk;
    b.status = eStatus;
    return b;
}

}   // namespace

TEST_CASE("Q3-T2 模板状态行：线上版本 vN / 没登记 / 没训练 / 版本库读坏写明；最近回测没过记下并标出；不要训练的节点不列") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const Solution sol = statusSolution();
    TemplateVersionStore store(tmp.path(), assetPrefixOf(sol));
    QString strErr;
    // 20261011 ZJH A：登记一版（快照 = 方案此刻的建模键）→ 线上 v1；最近一次回测没过
    const TemplateEntry eA = entryOf(sol, QStringLiteral("A"));
    TemplateVersion v;
    v.params = readEntryModel(sol, statusReg(), eA);
    v.strKind = QStringLiteral("train");
    v.nTimeMs = QDateTime::currentMSecsSinceEpoch();
    REQUIRE_MESSAGE(store.append(eA.strStation, eA.fileKey(), eA.key(), &v, &strErr), strErr.toStdString());
    QJsonObject last{{QStringLiteral("pass"), false}, {QStringLiteral("summary"), QStringLiteral("两张退步")},
                     {QStringLiteral("t"), static_cast<double>(QDateTime(QDate(2026, 10, 11), QTime(16, 40)).toMSecsSinceEpoch())}};
    REQUIRE_MESSAGE(store.setLastBacktest(eA.strStation, eA.fileKey(), eA.key(), last, &strErr), strErr.toStdString());
    // 20261011 ZJH C：版本库文件坏了
    const TemplateEntry eC = entryOf(sol, QStringLiteral("C"));
    const QString strBad = store.manifestPath(eC.strStation, eC.fileKey());
    QDir().mkpath(QFileInfo(strBad).absolutePath());
    QFile f(strBad);
    REQUIRE(f.open(QIODevice::WriteOnly));
    f.write("{not json");
    f.close();
    // 20261011 ZJH E：最近一次回测是人点了停止（同模板制作页 F23：停止不算没过）
    const TemplateEntry eE = entryOf(sol, QStringLiteral("E"));
    QJsonObject stopped{{QStringLiteral("pass"), false}, {QStringLiteral("stopped"), true}, {QStringLiteral("summary"), QString()},
                        {QStringLiteral("t"), static_cast<double>(QDateTime(QDate(2026, 10, 11), QTime(9, 5)).toMSecsSinceEpoch())}};
    REQUIRE_MESSAGE(store.setLastBacktest(eE.strStation, eE.fileKey(), eE.key(), stopped, &strErr), strErr.toStdString());
    const QVector<TemplateStatusRow> rows = templateStatusRows(sol, statusReg(), tmp.path());
    CHECK(rows.size() == 5);   // 20261011 ZJH A / B / C / D / E；图像源、斑点不要训练
    const TemplateStatusRow a = rowOf(rows, QStringLiteral("A"));
    CHECK(a.nOnline == 1);
    CHECK(a.strVersion == QStringLiteral("v1"));
    CHECK(a.bBacktestFailed);
    CHECK(a.strBacktest.contains(QStringLiteral("两张退步")));
    CHECK(a.strBacktest.contains(QStringLiteral("10-11 16:40")));
    CHECK_FALSE(a.bProblem);
    const TemplateStatusRow b = rowOf(rows, QStringLiteral("B"));
    CHECK(b.strVersion.contains(QStringLiteral("未训练")));
    CHECK(b.bProblem);
    const TemplateStatusRow c = rowOf(rows, QStringLiteral("C"));
    CHECK(c.strVersion.contains(QStringLiteral("读不出")));
    CHECK(c.bProblem);
    const TemplateStatusRow d = rowOf(rows, QStringLiteral("D"));
    CHECK(d.nOnline == 0);
    CHECK(d.strVersion == QStringLiteral("未登记"));
    CHECK(d.strBacktest.isEmpty());
    CHECK_FALSE(d.bProblem);
    const TemplateStatusRow e = rowOf(rows, QStringLiteral("E"));
    CHECK_FALSE(e.bBacktestFailed);
    CHECK(e.strBacktest.contains(QStringLiteral("停止")));
    CHECK(e.strBacktest.contains(QStringLiteral("10-11 09:05")));
    for (const TemplateStatusRow& r : rows) CHECK(r.strStation == QStringLiteral("工位1"));
}

// 20261029 ZJH 全仓审核相邻问题（A1-6 的状态页一侧）：同一工位的「形状匹配 2」与「形状匹配_2」净化后落到同一份清单。
// 模板制作页读清单已带条目键（不把别人的版本当自己的），状态页原来不带——「形状匹配_2」读到「形状匹配 2」的清单，
// 两者建模键相同时就把别人的 v1 当成自己的线上版本。带条目键后写明「版本库读不出」（要人看一眼），不冒认别人的版本
TEST_CASE("A1-6 审核 模板状态：清单文件名撞名时不把别的条目的版本当自己的（不带缓存与带缓存两条路）") {
    QTemporaryDir tmp;   // 20261029 ZJH 临时 recipes 目录
    REQUIRE(tmp.isValid());
    Solution sol = Solution::makeEmpty(QStringLiteral("撞名"));   // 20261029 ZJH 一个工位、两个净化后撞名的匹配
    StationDef st;
    st.strName = QStringLiteral("工位1");
    // 20261029 ZJH 两个节点用同一张参考图：建模键相同（撞名的清单最容易被冒认成线上版本）
    for (const char* sz : {"形状匹配 2", "形状匹配_2"}) {
        FlowNode n = statusNode(QString::fromUtf8(sz), QStringLiteral("ShapeMatch"));    // 20261029 ZJH 匹配节点
        n.params.set(QStringLiteral("refImage"), QStringLiteral("assets/工位1/同一张.ref.png"));   // 20261029 ZJH 训过
        st.flow.nodes << n;
    }
    st.flow.nodes.prepend(statusNode(QStringLiteral("图像源"), QStringLiteral("ImageSource")));   // 20261029 ZJH 图像源在最前
    for (const char* sz : {"形状匹配 2", "形状匹配_2"}) st.flow.edges << FlowEdge{QStringLiteral("图像源"), QString::fromUtf8(sz)};
    sol.stations.push_back(st);
    const TemplateEntry eA = entryOf(sol, QStringLiteral("形状匹配 2"));   // 20261029 ZJH 条目 A
    const TemplateEntry eB = entryOf(sol, QStringLiteral("形状匹配_2"));   // 20261029 ZJH 条目 B
    REQUIRE(eA.fileKey() == eB.fileKey());   // 20261029 ZJH 前提：清单文件名撞了
    TemplateVersionStore store(tmp.path(), assetPrefixOf(sol));   // 20261029 ZJH 版本库
    TemplateVersion v;   // 20261029 ZJH A 登记一版
    v.params = readEntryModel(sol, statusReg(), eA);
    v.strKind = QStringLiteral("train");
    v.nTimeMs = QDateTime::currentMSecsSinceEpoch();
    QString strErr;   // 20261029 ZJH 原因
    REQUIRE_MESSAGE(store.append(eA.strStation, eA.fileKey(), eA.key(), &v, &strErr), strErr.toStdString());
    // 20261029 ZJH 不带缓存
    const QVector<TemplateStatusRow> rows = templateStatusRows(sol, statusReg(), tmp.path());
    CHECK(rowOf(rows, QStringLiteral("形状匹配 2")).strVersion == QStringLiteral("v1"));   // 20261029 ZJH A 照常 v1
    const TemplateStatusRow b = rowOf(rows, QStringLiteral("形状匹配_2"));                 // 20261029 ZJH B 那一行
    CHECK(b.nOnline == 0);                                     // 20261029 ZJH 不冒认 A 的 v1（修前 1）
    CHECK(b.strVersion.contains(QStringLiteral("读不出")));     // 20261029 ZJH 写明清单不是自己的
    CHECK(b.strVersion.contains(eA.key()));                    // 20261029 ZJH 点名清单真正属于的条目
    CHECK(b.bProblem);                                         // 20261029 ZJH 要人看一眼
    // 20261029 ZJH 带缓存（后台服务走的那条路）：清单放老（命中路径才走得到），两轮都不冒认——两个条目共用一个清单路径，命中不能跨条目
    {
        QFile fAge(store.manifestPath(eA.strStation, eA.fileKey()));   // 20261029 ZJH 只开不写：内容不变
        REQUIRE(fAge.open(QIODevice::ReadWrite));
        REQUIRE(fAge.setFileTime(QDateTime::currentDateTimeUtc().addSecs(-120), QFileDevice::FileModificationTime));   // 20261029 ZJH 两分钟前：缓存信得过
    }
    TemplateManifestCache cache;   // 20261029 ZJH 清单缓存
    const TemplateStatusSnapshot snap = templateStatusSnapshot(sol, statusReg(), tmp.path());   // 20261029 ZJH 快照
    // 20261029 ZJH 读两轮：第一轮 A 读进缓存后 B 紧接着读同一路径（修前命中 A 的结果），第二轮全走命中
    for (int nRound = 0; nRound < 2; ++nRound) {
        INFO("第 ", nRound + 1, " 轮");   // 20261029 ZJH 失败时点名哪一轮
        const QVector<TemplateStatusRow> rowsCached = templateStatusRead(snap, &cache);   // 20261029 ZJH 带缓存读
        CHECK(rowOf(rowsCached, QStringLiteral("形状匹配 2")).strVersion == QStringLiteral("v1"));   // 20261029 ZJH A 照常 v1
        CHECK(rowOf(rowsCached, QStringLiteral("形状匹配_2")).nOnline == 0);                       // 20261029 ZJH B 不冒认（修前 1）
        CHECK(rowOf(rowsCached, QStringLiteral("形状匹配_2")).bProblem);                           // 20261029 ZJH 要人看一眼
    }
}

// 20261023 ZJH P2-f1 向导第 3 步问的「这个节点训过没有」：与模板状态同一判法；不是要训练的节点、找不到的节点不拦
TEST_CASE("P2-f1 isNodeTrained: trained / untrained like the template page; a node that needs no training or is not found never blocks") {
    const Solution sol = statusSolution();
    CHECK(isNodeTrained(sol, statusReg(), QStringLiteral("工位1"), QStringLiteral("A"), QString()));         // 20261023 ZJH 有参考图
    CHECK_FALSE(isNodeTrained(sol, statusReg(), QStringLiteral("工位1"), QStringLiteral("B"), QString()));   // 20261023 ZJH 没训
    CHECK(isNodeTrained(sol, statusReg(), QStringLiteral("工位1"), QStringLiteral("斑点"), QString()));      // 20261023 ZJH 不要训练的节点
    CHECK(isNodeTrained(sol, statusReg(), QStringLiteral("别的工位"), QStringLiteral("B"), QString()));      // 20261023 ZJH 工位不在：不拦
}

// 20261106 ZJH 现场简化 P4：一次算全方案的「工位|节点 → 训过没有」（PLC 发标定前核 Mark 的缓存从它来）——列着的节点各一条、与 isNodeTrained 逐条一致；
// 不要训练的节点不在里面（查不到 = 不拦）
TEST_CASE("FieldSimplify P4 trainedNodeMap: one pass over the solution agrees with isNodeTrained; nodes that need no training are absent") {
    const Solution sol = statusSolution();
    const QHash<QString, bool> map = trainedNodeMap(sol, statusReg(), QString());
    CHECK(map.value(trainedNodeKey(QStringLiteral("工位1"), QStringLiteral("A")), false));       // 20261106 ZJH 有参考图
    REQUIRE(map.contains(trainedNodeKey(QStringLiteral("工位1"), QStringLiteral("B"))));
    CHECK_FALSE(map.value(trainedNodeKey(QStringLiteral("工位1"), QStringLiteral("B"))));        // 20261106 ZJH 没训
    CHECK_FALSE(map.contains(trainedNodeKey(QStringLiteral("工位1"), QStringLiteral("斑点"))));  // 20261106 ZJH 不要训练：不列
    for (auto it = map.constBegin(); it != map.constEnd(); ++it) {   // 20261106 ZJH 逐条与单问一致
        const qsizetype nBar = it.key().indexOf(QLatin1Char('|'));
        INFO(it.key().toStdString());
        CHECK(isNodeTrained(sol, statusReg(), it.key().left(nBar), it.key().mid(nBar + 1), QString()) == it.value());
    }
}

// 20261102 ZJH P4-6（用户 11-01 现场走查第 7 条「轮廓匹配没训练就点启动，一开就连续 NG」）：开线前要报的「还没训练的模板类工具」——
// 与模板制作页同一判法；不要训练的节点不报、停用的不报（引擎跳过它，不会判 NG）、同一节点只报一次
TEST_CASE("P4-6 untrainedTemplateNodes: names untrained template tools as station/node in list order; trained, no-training and disabled nodes are not named") {
    Solution sol = statusSolution();   // 20261102 ZJH A/C/D/E 训过、B 没训、斑点不要训练
    CHECK(untrainedTemplateNodes(sol, statusReg(), QString()) == QStringList{QStringLiteral("工位1/B")});
    FlowNode extra = statusNode(QStringLiteral("轮廓匹配"), QStringLiteral("ShapeMatch"));   // 20261102 ZJH 第二个没训的
    sol.stations[0].flow.nodes << extra;   // 20261102 ZJH 挂进工位1
    sol.stations[0].flow.edges << FlowEdge{QStringLiteral("图像源"), QStringLiteral("轮廓匹配")};
    CHECK(untrainedTemplateNodes(sol, statusReg(), QString()) == (QStringList{QStringLiteral("工位1/B"), QStringLiteral("工位1/轮廓匹配")}));
    for (FlowNode& n : sol.stations[0].flow.nodes) {   // 20261102 ZJH 停掉 B
        if (n.strName == QStringLiteral("B")) n.bEnabled = false;   // 20261102 ZJH 停用
    }
    CHECK(untrainedTemplateNodes(sol, statusReg(), QString()) == QStringList{QStringLiteral("工位1/轮廓匹配")});
    const Solution solEmpty = Solution::makeEmpty(QStringLiteral("空"));   // 20261102 ZJH 没有工位：什么都不报
    CHECK(untrainedTemplateNodes(solEmpty, statusReg(), QString()).isEmpty());
}

// 20261112 ZJH 遗留修 2：换型被「启用着没训练」拦住后的出路——按路径在目标配方里把这几份停用并存回；训过的那份照旧启用；再查一遍就不拦了
TEST_CASE("leftover2 disableEnabledUntrainedTemplatesInRecipe disables only the enabled-but-untrained templates in the file and saves it; a second pass finds nothing; an unreadable file fails with a reason") {
    Solution sol = statusSolution();
    FlowNode multi = statusNode(QStringLiteral("多"), QStringLiteral("ShapeMatch"));
    multi.params.set(QStringLiteral("templates"), QStringLiteral("[{\"name\":\"正\",\"refImage\":\"assets/工位1/多.正.ref.png\",\"modelRoi\":{\"r1\":1,\"c1\":2,\"r2\":30,\"c2\":40},\"on\":true},"
                                                                 "{\"name\":\"新\",\"modelRoi\":{\"r1\":1,\"c1\":2,\"r2\":30,\"c2\":40}}]"));
    sol.stations[0].flow.nodes << multi;
    sol.stations[0].flow.edges << FlowEdge{QStringLiteral("图像源"), QStringLiteral("多")};
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strPath = tmp.path() + QStringLiteral("/目标.json");
    {
        QFile f(strPath);
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write(QJsonDocument(sol.toJson()).toJson());
    }
    QString strErr;
    REQUIRE(enabledUntrainedTemplatesInRecipe(strPath, statusReg(), QString(), &strErr).size() == 1);   // 夹具自检：改前会被拦
    CHECK_MESSAGE(disableEnabledUntrainedTemplatesInRecipe(strPath, statusReg(), QString(), &strErr) == 1, strErr.toStdString());   // 停用了 1 份
    CHECK(enabledUntrainedTemplatesInRecipe(strPath, statusReg(), QString(), &strErr).isEmpty());        // 存回去了：再查不拦
    Solution solAfter;
    REQUIRE_MESSAGE(loadSolutionFile(strPath, QString(), statusReg(), &solAfter, &strErr, nullptr, nullptr, nullptr), strErr.toStdString());
    const QVector<TemplateItem> vec = parseTemplates(solAfter.stations[0].flow.node(QStringLiteral("多"))->params.value(QStringLiteral("templates")).toString());
    REQUIRE(vec.size() == 2);
    CHECK(vec.at(0).bOn);          // 训过的那份照旧启用
    CHECK_FALSE(vec.at(1).bOn);    // 没训练的那份停用了
    CHECK(disableEnabledUntrainedTemplatesInRecipe(strPath, statusReg(), QString(), &strErr) == 0);      // 第二遍：没有要停用的
    CHECK(disableEnabledUntrainedTemplatesInRecipe(tmp.path() + QStringLiteral("/没有这份.json"), statusReg(), QString(), &strErr) == -1);
    CHECK_FALSE(strErr.isEmpty());
}

// 20261112 ZJH P1b I4 / P1c S1（评审：现象 C 只拦了页面入口）：老方案 / 导入 / 手改清单里「启用着却没有参考图」的那一份，产线装参数时整个节点失败
//（「模板「X」训练失败：refImage 为空」）——这一类开不了线，和「没训练会一直判 NG」是两类。enabledUntrainedTemplates 单独列它：哪个工位、哪个节点、哪份模板；
// 即使同一节点另一份训过也要报；缺 on 键按启用；停用的份不报。untrainedTemplateNodes（会一直判 NG 那一类）不含它
TEST_CASE("P1c S1 enabledUntrainedTemplates names a multi-template node's enabled template without a reference image, even when another template of it is trained (missing on key counts as enabled; disabled ones are not named); untrainedTemplateNodes does not include this class") {
    Solution sol = statusSolution();   // 20261112 ZJH 只有 B 没训
    FlowNode multi = statusNode(QStringLiteral("多"), QStringLiteral("ShapeMatch"));
    // 20261112 ZJH 第一份训过；第二份「新」没有参考图、缺 on 键（= 启用）
    multi.params.set(QStringLiteral("templates"), QStringLiteral("[{\"name\":\"正\",\"refImage\":\"assets/工位1/多.正.ref.png\",\"modelRoi\":{\"r1\":1,\"c1\":2,\"r2\":30,\"c2\":40},\"on\":true},"
                                                                 "{\"name\":\"新\",\"modelRoi\":{\"r1\":1,\"c1\":2,\"r2\":30,\"c2\":40}}]"));
    sol.stations[0].flow.nodes << multi;
    sol.stations[0].flow.edges << FlowEdge{QStringLiteral("图像源"), QStringLiteral("多")};
    const QStringList lst = enabledUntrainedTemplates(sol, statusReg());
    REQUIRE(lst.size() == 1);
    CHECK(lst.at(0).startsWith(QStringLiteral("工位1/多")));   // 20261112 ZJH 点名工位与节点
    CHECK(lst.at(0).contains(QStringLiteral("新")));          // 20261112 ZJH 点名是哪份模板
    CHECK(untrainedTemplateNodes(sol, statusReg(), QString()) == QStringList{QStringLiteral("工位1/B")});   // 20261112 ZJH 「会一直判 NG」那一类不含它
    // 20261112 ZJH 「新」停用了：不报（引擎不训它）
    multi.params.set(QStringLiteral("templates"), QStringLiteral("[{\"name\":\"正\",\"refImage\":\"assets/工位1/多.正.ref.png\",\"modelRoi\":{\"r1\":1,\"c1\":2,\"r2\":30,\"c2\":40},\"on\":true},"
                                                                 "{\"name\":\"新\",\"on\":false,\"modelRoi\":{\"r1\":1,\"c1\":2,\"r2\":30,\"c2\":40}}]"));
    sol.stations[0].flow.nodes.last() = multi;
    CHECK(enabledUntrainedTemplates(sol, statusReg()).isEmpty());
    // 20261112 ZJH 按路径读一份配方（换型确认窗用，不切过去）：同一判法；读不进交回空表并说原因
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    multi.params.set(QStringLiteral("templates"), QStringLiteral("[{\"name\":\"新\",\"modelRoi\":{\"r1\":1,\"c1\":2,\"r2\":30,\"c2\":40}}]"));   // 20261112 ZJH 唯一一份：启用着、没训练
    sol.stations[0].flow.nodes.last() = multi;
    const QString strPath = tmp.path() + QStringLiteral("/目标.json");
    QFile f(strPath);
    REQUIRE(f.open(QIODevice::WriteOnly));
    f.write(QJsonDocument(sol.toJson()).toJson());
    f.close();
    QString strErr;
    const QStringList lstRecipe = enabledUntrainedTemplatesInRecipe(strPath, statusReg(), QString(), &strErr);
    REQUIRE(lstRecipe.size() == 1);
    CHECK(lstRecipe.at(0).startsWith(QStringLiteral("工位1/多")));
    CHECK(enabledUntrainedTemplatesInRecipe(tmp.path() + QStringLiteral("/没有这份.json"), statusReg(), QString(), &strErr).isEmpty());
    CHECK_FALSE(strErr.isEmpty());
}

// 20261102 ZJH 第 1 刀 A10：换型确认窗之前按路径读目标配方（不切过去）查没训练的模板工具——与开线前同一判法；读不进交回空表并说原因
TEST_CASE("Cut 1 A10 untrainedTemplateNodesInRecipe: reads a recipe file without switching to it and names its untrained template tools") {
    QTemporaryDir tmp;
    REQUIRE(tmp.isValid());
    const QString strPath = tmp.path() + QStringLiteral("/目标.json");   // 20261102 ZJH 老的整份格式（loadSolutionFile 两种都认）
    const Solution sol = statusSolution();                                // 20261102 ZJH B 没训
    QFile f(strPath);
    REQUIRE(f.open(QIODevice::WriteOnly));
    f.write(QJsonDocument(sol.toJson()).toJson());
    f.close();
    QString strErr;
    CHECK(untrainedTemplateNodesInRecipe(strPath, statusReg(), QString(), &strErr) == QStringList{QStringLiteral("工位1/B")});
    CHECK(strErr.isEmpty());
    CHECK(untrainedTemplateNodesInRecipe(tmp.path() + QStringLiteral("/没有这份.json"), statusReg(), QString(), &strErr).isEmpty());
    CHECK_FALSE(strErr.isEmpty());   // 20261102 ZJH 读不进：说原因
}

TEST_CASE("Q3-T2 连续定位失败：只数关注的模板节点，3 件到门限，成功清零，跳过不动，换关注集丢掉不再关注的，clear 全清") {
    TemplateFailTracker t;
    t.setWatched({TemplateFailTracker::keyOf(QStringLiteral("工位1"), QStringLiteral("A"))});
    for (int i = 0; i < 3; ++i) t.onNodes(QStringLiteral("工位1"), {brief(QStringLiteral("A"), false), brief(QStringLiteral("斑点"), false)});
    CHECK(t.streak(QStringLiteral("工位1"), QStringLiteral("A")) == TemplateFailTracker::kAlarmStreak);
    CHECK(t.streak(QStringLiteral("工位1"), QStringLiteral("斑点")) == 0);   // 20261011 ZJH 不是模板节点：不数
    CHECK(t.streak(QStringLiteral("工位2"), QStringLiteral("A")) == 0);      // 20261011 ZJH 别的工位同名节点：不数
    t.onNodes(QStringLiteral("工位1"), {brief(QStringLiteral("A"), false, abi::ToolStatus::Skipped)});   // 20261011 ZJH 跳过：不算失败也不算成功
    CHECK(t.streak(QStringLiteral("工位1"), QStringLiteral("A")) == 3);
    t.onNodes(QStringLiteral("工位1"), {brief(QStringLiteral("A"), false, abi::ToolStatus::Aborted)});   // 20261011 ZJH 本轮被停止：同跳过
    CHECK(t.streak(QStringLiteral("工位1"), QStringLiteral("A")) == 3);
    CHECK(t.onNodes(QStringLiteral("工位1"), {brief(QStringLiteral("A"), true)}));   // 20261011 ZJH 3 → 0：变了（面板要重涂）
    CHECK(t.streak(QStringLiteral("工位1"), QStringLiteral("A")) == 0);   // 20261011 ZJH 成功清零
    CHECK_FALSE(t.onNodes(QStringLiteral("工位1"), {brief(QStringLiteral("A"), true)}));   // 20261011 ZJH 0 → 0：没变（产线一直好时面板不被每件叫醒）
    CHECK_FALSE(t.onNodes(QStringLiteral("工位1"), {brief(QStringLiteral("斑点"), false)}));   // 20261011 ZJH 不关注的节点：没变
    t.onNodes(QStringLiteral("工位1"), {brief(QStringLiteral("A"), false)});
    CHECK(t.streak(QStringLiteral("工位1"), QStringLiteral("A")) == 1);
    t.setWatched({TemplateFailTracker::keyOf(QStringLiteral("工位1"), QStringLiteral("B"))});   // 20261011 ZJH A 不再关注：计数丢掉
    CHECK(t.streak(QStringLiteral("工位1"), QStringLiteral("A")) == 0);
    t.onNodes(QStringLiteral("工位1"), {brief(QStringLiteral("B"), false)});
    CHECK(t.streak(QStringLiteral("工位1"), QStringLiteral("B")) == 1);
    t.clear();
    CHECK(t.streak(QStringLiteral("工位1"), QStringLiteral("B")) == 0);
}
