// 20260903 ZJH 流程模型：JSON 往返与未知键、结构校验、稳定拓扑序、前驱查询
#include <doctest/doctest.h>
#include "Flow.h"
#include "ToolRegistry.h"
#include <QJsonArray>
#include <QJsonDocument>

using namespace quartz::vision;

static QJsonObject parse(const char* szJson) { return QJsonDocument::fromJson(QByteArray(szJson)).object(); }

static Flow chainFlow() {
    Flow f;
    REQUIRE(f.fromJson(parse(R"({
        "nodes": [
            {"name": "图像源", "type": "A", "params": {}},
            {"name": "形状匹配", "type": "A", "params": {"minScore": 0.7}},
            {"name": "卡尺", "type": "A", "params": {"threshold": 30}},
            {"name": "判定", "type": "A", "params": {}}
        ],
        "edges": [
            {"from": "图像源", "to": "形状匹配"},
            {"from": "形状匹配", "to": "卡尺"},
            {"from": "卡尺", "to": "判定"}
        ]
    })"), nullptr));
    return f;
}

TEST_CASE("Flow: JSON 往返恒等且未知键保留") {
    const QJsonObject o = parse(R"({
        "canvas": {"zoom": 1.5},
        "nodes": [{"name": "n1", "type": "A", "params": {"k": 1}, "pos": {"x": 10, "y": 20}, "note": "keep"}],
        "edges": []
    })");
    Flow f;
    QString strErr;
    REQUIRE(f.fromJson(o, &strErr));
    CHECK(f.extra.value("canvas").toObject().value("zoom").toDouble() == doctest::Approx(1.5));
    REQUIRE(f.nodes.size() == 1);
    CHECK(f.nodes[0].extra.value("note").toString() == "keep");
    CHECK(f.nodes[0].dPosX == doctest::Approx(10.0));
    CHECK(f.nodes[0].params.value("k").toInt() == 1);
    const QJsonObject back = f.toJson();
    Flow f2;
    REQUIRE(f2.fromJson(back, &strErr));
    CHECK(f2.toJson() == back);                                          // 20260903 ZJH load(save()) 恒等
    CHECK(back.value("canvas").toObject().value("zoom").toDouble() == doctest::Approx(1.5));
    CHECK(back.value("nodes").toArray().at(0).toObject().value("note").toString() == "keep");
    Flow bad;
    CHECK_FALSE(bad.fromJson(parse(R"({"nodes":[{"name":"x"}]})"), &strErr));   // 缺 type
    CHECK(strErr.contains("type"));
    CHECK_FALSE(bad.fromJson(parse(R"({"nodes":[],"edges":[{"from":"a"}]})"), &strErr));   // 缺 to
}

TEST_CASE("Flow: validate 拒绝重名、悬空边、自环、成环与未登记类型") {
    ToolRegistry registry;
    QString strErr;
    REQUIRE(registry.registerTool("A", [] { return std::unique_ptr<quartz::abi::ITool>(); }, &strErr));
    Flow f = chainFlow();
    CHECK(Flow::validate(f, &registry, &strErr));
    CHECK(Flow::validate(f, nullptr, &strErr));                           // 不查类型也过
    Flow dup = chainFlow();
    dup.nodes[1].strName = "图像源";
    CHECK_FALSE(Flow::validate(dup, nullptr, &strErr));
    CHECK(strErr.contains("重复"));
    Flow dangling = chainFlow();
    dangling.edges.push_back({"卡尺", "不存在"});
    CHECK_FALSE(Flow::validate(dangling, nullptr, &strErr));
    CHECK(strErr.contains("不存在"));
    Flow self = chainFlow();
    self.edges.push_back({"卡尺", "卡尺"});
    CHECK_FALSE(Flow::validate(self, nullptr, &strErr));
    CHECK(strErr.contains("自环"));
    Flow cyc = chainFlow();
    cyc.edges.push_back({"判定", "图像源"});
    CHECK_FALSE(Flow::validate(cyc, nullptr, &strErr));
    CHECK(strErr.contains("成环"));
    Flow unknown = chainFlow();
    unknown.nodes[0].strType = "Nope";
    CHECK_FALSE(Flow::validate(unknown, &registry, &strErr));
    CHECK(strErr.contains("未登记"));
    Flow empty;
    CHECK(Flow::validate(empty, &registry, &strErr));                     // 20260903 ZJH 空流程合法：无头跑空方案靠它
}

TEST_CASE("Flow: topoOrder 稳定且同层按名字打破平局") {
    const Flow chain = chainFlow();
    QString strErr;
    CHECK(Flow::topoOrder(chain, &strErr) == QStringList{"图像源", "形状匹配", "卡尺", "判定"});
    Flow diamond;
    REQUIRE(diamond.fromJson(parse(R"({
        "nodes": [{"name":"汇","type":"A"},{"name":"b","type":"A"},{"name":"源","type":"A"},{"name":"a","type":"A"}],
        "edges": [{"from":"源","to":"a"},{"from":"源","to":"b"},{"from":"a","to":"汇"},{"from":"b","to":"汇"}]
    })"), &strErr));
    CHECK(Flow::topoOrder(diamond, &strErr) == QStringList{"源", "a", "b", "汇"});   // 书写顺序被打乱也一样
    Flow cyc = chainFlow();
    cyc.edges.push_back({"判定", "形状匹配"});
    CHECK(Flow::topoOrder(cyc, &strErr).isEmpty());
    CHECK(strErr.contains("形状匹配"));
    CHECK(Flow::topoOrder(Flow(), &strErr).isEmpty());                     // 空流程
}

TEST_CASE("Flow: predecessors 与 node 查找") {
    Flow f = chainFlow();
    CHECK(f.predecessors("卡尺") == QStringList{"形状匹配"});
    CHECK(f.predecessors("图像源").isEmpty());
    REQUIRE(f.node("卡尺") != nullptr);
    CHECK(f.node("卡尺")->params.value("threshold").toInt() == 30);
    CHECK(f.node("没有") == nullptr);
    f.node("卡尺")->params.set("threshold", 40);
    CHECK(f.node("卡尺")->params.value("threshold").toInt() == 40);
}

// 20260918 ZJH 用户 09-18（参考 XXVision 的节点勾选）：FlowNode::bEnabled 的 JSON 口径。三条都要钉死——
// 老方案缺键必须读成"启用"（读错方向的话所有老方案一打开就整条停摆），启用不写键（方案文件是要人肉 diff 的），
// 停用写 false 且能往返
TEST_CASE("Flow 09-18: 节点启用标志——缺键即启用、启用不写键、停用往返、未知键不受影响") {
    Flow f;
    QString strErr;
    // ① 老方案（没有 enabled 键）：读回来全部启用
    REQUIRE(f.fromJson(parse(R"({
        "nodes": [{"name": "a", "type": "A", "params": {}}],
        "edges": []
    })"), &strErr));
    REQUIRE(f.nodes.size() == 1);
    CHECK(f.nodes[0].bEnabled);
    // ② 启用状态不写键：老方案存一遍仍然没有这个键（否则每份老方案第一次保存都多出一堆噪声）
    CHECK_FALSE(f.toJson().value("nodes").toArray().at(0).toObject().contains("enabled"));
    // ③ 停用：写 false，往返后仍是停用
    f.nodes[0].bEnabled = false;
    const QJsonObject off = f.toJson();
    CHECK(off.value("nodes").toArray().at(0).toObject().value("enabled").toBool() == false);
    Flow f2;
    REQUIRE(f2.fromJson(off, &strErr));
    CHECK_FALSE(f2.nodes[0].bEnabled);
    CHECK(f2.toJson() == off);   // 往返恒等
    // ④ 停用改回启用：上一次写进去的 false 要被清掉，不能靠 extra 留着它
    f2.nodes[0].bEnabled = true;
    CHECK_FALSE(f2.toJson().value("nodes").toArray().at(0).toObject().contains("enabled"));
    // ⑤ enabled 不落进 extra（它是已知键）：显式写了 false 的方案里，extra 不该再存一份
    Flow f3;
    REQUIRE(f3.fromJson(parse(R"({
        "nodes": [{"name": "a", "type": "A", "params": {}, "enabled": false, "note": "keep"}],
        "edges": []
    })"), &strErr));
    CHECK_FALSE(f3.nodes[0].bEnabled);
    CHECK_FALSE(f3.nodes[0].extra.contains("enabled"));
    CHECK(f3.nodes[0].extra.value("note").toString() == "keep");   // 真正的未知键照旧保留
}

// 20260929 ZJH ③ 修复（TRIAL-LIVE-02）：「运行到此」真发范围 = 目标的上游 ∪ 目标——上游按连线算（有路径到它的都算），不按拓扑序前缀
TEST_CASE("Flow ③ 修复: ancestorsOf——有路径到它的节点都算，不含自己；并行支路不算；认不出的名字给空") {
    Flow f;
    for (const char* sz : {"源", "定位", "卡尺", "判定", "别支", "孤"}) {
        FlowNode n;
        n.strName = QString::fromUtf8(sz);
        n.strType = "ImageSource";
        f.nodes << n;
    }
    const auto edge = [&f](const char* a, const char* b) {
        FlowEdge e;
        e.strFrom = QString::fromUtf8(a);
        e.strTo = QString::fromUtf8(b);
        f.edges << e;
    };
    edge("源", "定位"); edge("定位", "卡尺"); edge("卡尺", "判定"); edge("源", "别支"); edge("别支", "判定");
    CHECK(f.ancestorsOf("卡尺") == QSet<QString>{"源", "定位"});
    CHECK(f.ancestorsOf("判定") == QSet<QString>{"源", "定位", "卡尺", "别支"});   // 汇合：两支都是上游
    CHECK(f.ancestorsOf("别支") == QSet<QString>{"源"});                          // 并行支路互不为上游
    CHECK(f.ancestorsOf("源").isEmpty());
    CHECK(f.ancestorsOf("孤").isEmpty());
    CHECK(f.ancestorsOf("没有").isEmpty());
}
