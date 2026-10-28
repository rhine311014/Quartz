// 20261011 ZJH Q2d-T1：条件的「默认」支——边上的 branch 标记与文件格式版本。
//
// 为什么非测不可：默认支是「条件不成立才走」的边，一旦某处读写把 branch 弄丢，它就静默变成普通门边（条件成立才走），
// 语义正好反过来，而流程照样能装、能跑。老方案（没有默认支）的字节必须一个不变——方案文件进版本库、要人肉 diff；
// 含默认支的文件要写格式版本 2，老程序才会拒开而不是反着跑（FileFormat.h 的规矩）。
#include <doctest/doctest.h>

#include "FileFormat.h"
#include "Flow.h"
#include "RecipeDoc.h"
#include "Solution.h"
#include <QJsonArray>
#include <QJsonObject>

using namespace quartz::vision;

namespace {

// 20261011 ZJH 一个节点（只要名字与类型；不走注册表）
FlowNode makeNode(const QString& strName, const QString& strType) {
    FlowNode n;           // 新节点
    n.strName = strName;  // 名字
    n.strType = strType;  // 算子类型名
    return n;             // 交回
}

// 20261011 ZJH 条件分叉：图像源 → 条件 →（条件支）测量A；条件 →（默认支）测量B
Flow makeIfElseFlow() {
    Flow f;   // 流程
    f.nodes << makeNode(QStringLiteral("图像源"), QStringLiteral("ImageSource")) << makeNode(QStringLiteral("条件"), QStringLiteral("Condition"))
            << makeNode(QStringLiteral("测量A"), QStringLiteral("Caliper")) << makeNode(QStringLiteral("测量B"), QStringLiteral("Caliper"));
    f.edges << FlowEdge{QStringLiteral("图像源"), QStringLiteral("条件")} << FlowEdge{QStringLiteral("条件"), QStringLiteral("测量A")}
            << FlowEdge{QStringLiteral("条件"), QStringLiteral("测量B"), QString::fromLatin1(kBranchElse)};
    return f;   // 交回
}

// 20261011 ZJH 一份方案：一个工位，流程给定
Solution makeSolution(const Flow& flow) {
    Solution sol;                        // 方案
    sol.strName = QStringLiteral("分支方案");
    StationDef st;                       // 工位
    st.strName = QStringLiteral("工位1");
    st.flow = flow;
    sol.stations.push_back(st);
    return sol;                          // 交回
}

}   // namespace

TEST_CASE("Q2d-T1 默认支：branch 往返；普通边不写 branch 键") {
    const Flow f = makeIfElseFlow();
    const QJsonObject o = f.toJson();
    const QJsonArray arr = o.value(QStringLiteral("edges")).toArray();
    REQUIRE(arr.size() == 3);
    CHECK_FALSE(arr.at(1).toObject().contains(QStringLiteral("branch")));   // 20261011 ZJH 条件支 = 普通边：不写键
    CHECK(arr.at(2).toObject().value(QStringLiteral("branch")).toString() == QStringLiteral("else"));
    Flow g;
    QString strErr;
    REQUIRE(g.fromJson(o, &strErr));
    REQUIRE(g.edges.size() == 3);
    CHECK_FALSE(g.edges.at(1).isElse());
    CHECK(g.edges.at(2).isElse());
    CHECK(g.edges.at(2).strBranch == QStringLiteral("else"));
    CHECK(g.toJson() == o);   // 20261011 ZJH 读回再写逐键相同
}

TEST_CASE("Q2d-T1 老方案的边：读回再写，边对象只有 from / to 两个键") {
    QJsonObject o;
    QJsonArray arrNodes;
    for (const char* sz : {"图像源", "卡尺"}) {
        QJsonObject n;
        n.insert(QStringLiteral("name"), QString::fromUtf8(sz));
        n.insert(QStringLiteral("type"), QStringLiteral("Caliper"));
        arrNodes.push_back(n);
    }
    QJsonObject e;
    e.insert(QStringLiteral("from"), QStringLiteral("图像源"));
    e.insert(QStringLiteral("to"), QStringLiteral("卡尺"));
    o.insert(QStringLiteral("nodes"), arrNodes);
    o.insert(QStringLiteral("edges"), QJsonArray{e});
    Flow f;
    QString strErr;
    REQUIRE(f.fromJson(o, &strErr));
    REQUIRE(f.edges.size() == 1);
    CHECK(f.edges.at(0).strBranch.isEmpty());
    const QJsonObject oe = f.toJson().value(QStringLiteral("edges")).toArray().at(0).toObject();
    CHECK(oe.keys() == QStringList{QStringLiteral("from"), QStringLiteral("to")});
}

TEST_CASE("Q2d-T1 validate：默认支只能从条件节点连出；不认的分支名拒；同一对节点既是条件支又是默认支拒") {
    QString strErr;
    CHECK(Flow::validate(makeIfElseFlow(), nullptr, &strErr));
    {
        Flow f = makeIfElseFlow();
        f.edges[0].strBranch = QString::fromLatin1(kBranchElse);   // 20261011 ZJH 图像源（不是条件）连出默认支
        CHECK_FALSE(Flow::validate(f, nullptr, &strErr));
        CHECK(strErr.contains(QStringLiteral("默认支")));
        CHECK(strErr.contains(QStringLiteral("图像源")));
    }
    {
        Flow f = makeIfElseFlow();
        f.edges[2].strBranch = QStringLiteral("elsewhere");   // 20261011 ZJH 认不出的分支名（手改坏的文件）
        CHECK_FALSE(Flow::validate(f, nullptr, &strErr));
        CHECK(strErr.contains(QStringLiteral("elsewhere")));
    }
    {
        Flow f = makeIfElseFlow();
        f.edges << FlowEdge{QStringLiteral("条件"), QStringLiteral("测量B")};   // 20261011 ZJH 测量B 又挂上条件支：两支都走 = 白设条件
        CHECK_FALSE(Flow::validate(f, nullptr, &strErr));
        CHECK(strErr.contains(QStringLiteral("测量B")));
    }
}

// 20261024 ZJH P2-a5：本程序认到 3（配方不再带连线），配方一律写 3；方案 / 流程的写法不变
TEST_CASE("Q2d-T1 格式版本：含默认支的方案写 2、没有的写 1；配方文件一律写 3") {
    CHECK(kFileFormatVersion == 3);
    CHECK(requiredFormatVersion(makeIfElseFlow()) == 2);
    Flow plain = makeIfElseFlow();
    plain.edges[2].strBranch.clear();
    CHECK(requiredFormatVersion(plain) == 1);
    CHECK(makeSolution(makeIfElseFlow()).toJson().value(QStringLiteral("version")).toInt() == 2);
    CHECK(makeSolution(plain).toJson().value(QStringLiteral("version")).toInt() == 1);   // 20261011 ZJH 老程序照旧能开
    RecipeDoc doc;
    doc.strName = QStringLiteral("配方");
    doc.strFlow = QStringLiteral("分支方案");
    CHECK(doc.toJson().value(QStringLiteral("version")).toInt() == 3);   // 20261011 ZJH 配方文件不含边（20261024 ZJH P2-a5：不带连线，写 3——认到 2 的旧程序拒开）
}

TEST_CASE("Q2d-T1 读：格式版本 2 照常打开（默认支读进来），比本程序新的拒绝") {
    QJsonObject o = makeSolution(makeIfElseFlow()).toJson();
    Solution sol;
    QString strErr;
    REQUIRE(sol.fromJson(o, &strErr));
    REQUIRE(sol.stations.size() == 1);
    REQUIRE(sol.stations.at(0).flow.edges.size() == 3);
    CHECK(sol.stations.at(0).flow.edges.at(2).isElse());
    o.insert(QStringLiteral("version"), kFileFormatVersion + 1);   // 20261024 ZJH P2-a5：本程序认到 3，拿更新的来拒
    CHECK_FALSE(sol.fromJson(o, &strErr));
    CHECK(strErr.contains(QStringLiteral("格式版本")));
}
