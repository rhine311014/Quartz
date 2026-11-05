// 20260907 ZJH 画布模型（设计 §9）：拖入去重命名与缺省参数；连线写边；成环拒绝且不写入并给出环上节点；删节点连带删边；坐标写回；自动布局 X 单调
#include <doctest/doctest.h>
#include "FlowCanvasModel.h"
#include "FlowCommands.h"   // 20260925 ZJH B2：改名命令的撤销
#include "NodeRefCheck.h"   // 20260927 ZJH ②：改名后体检不误报
#include "NodeRefs.h"       // 20261024 ZJH P2-a5：连线重置标记 kConnResetKey
#include "PluginHost.h"
#include "ToolRegistry.h"
#include <QCoreApplication>
#include <QJsonArray>   // 20260926 ZJH D1-P1：extra["outputs"]
using namespace quartz::ui;
using namespace quartz::vision;
namespace {
ToolRegistry& registry() {
    static ToolRegistry s_registry;
    static bool s_bLoaded = false;
    if (!s_bLoaded) { PluginHost host; host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_registry); s_bLoaded = true; }
    return s_registry;
}
}
TEST_CASE("FlowCanvasModel: 拖入节点名字去重、参数取规格缺省、坐标写回") {
    FlowCanvasModel m;
    m.load(Flow{}, registry());
    CHECK(m.addNode(QStringLiteral("ShapeMatch"), QStringLiteral("形状匹配"), 10, 20) == QStringLiteral("形状匹配"));
    CHECK(m.addNode(QStringLiteral("ShapeMatch"), QStringLiteral("形状匹配"), 30, 40) == QStringLiteral("形状匹配 2"));
    CHECK(m.addNode(QStringLiteral("ShapeMatch"), QStringLiteral("形状匹配"), 50, 60) == QStringLiteral("形状匹配 3"));
    const FlowNode* p = m.flow().node(QStringLiteral("形状匹配 2"));
    REQUIRE(p);
    CHECK(p->strType == QStringLiteral("ShapeMatch"));
    CHECK(p->dPosX == doctest::Approx(30)); CHECK(p->dPosY == doctest::Approx(40));
    CHECK(p->params.contains(QStringLiteral("minScore")));   // 规格缺省值已填入
    m.moveNode(QStringLiteral("形状匹配 2"), 100, 200);
    CHECK(m.flow().node(QStringLiteral("形状匹配 2"))->dPosX == doctest::Approx(100));
    CHECK(m.dirty());
    m.markApplied();
    CHECK_FALSE(m.dirty());
}
// 20261103 ZJH 用户 11-03「轮廓匹配杂点太多」：新建的轮廓匹配「模板提取」写自动（ToolCatalog::newNodeParams 覆盖规格缺省）；
// 规格缺省仍是从图像，所以老方案里缺这个键的节点读进来不补、照旧按从图像理解（不悄悄重训）
TEST_CASE("FlowCanvasModel 11-03: 新建轮廓匹配的模板提取写自动，老方案缺键不补") {
    FlowCanvasModel m;
    m.load(Flow{}, registry());
    const QString strName = m.addNode(QStringLiteral("ShapeMatch"), QStringLiteral("轮廓匹配"), 0, 0);
    REQUIRE(m.flow().node(strName));
    CHECK(m.flow().node(strName)->params.value(QStringLiteral("modelSource")).toString() == QStringLiteral("auto"));
    // 20261103 ZJH 别的类型不受影响：灰度匹配没有这个键
    const QString strNcc = m.addNode(QStringLiteral("NccMatch"), QStringLiteral("灰度匹配"), 0, 0);
    REQUIRE(m.flow().node(strNcc));
    CHECK_FALSE(m.flow().node(strNcc)->params.contains(QStringLiteral("modelSource")));
    // 20261103 ZJH 老方案：缺键的节点读进来不补
    Flow flowOld;
    FlowNode nodeOld;
    nodeOld.strName = QStringLiteral("旧匹配");
    nodeOld.strType = QStringLiteral("ShapeMatch");
    flowOld.nodes.push_back(nodeOld);
    m.load(flowOld, registry());
    REQUIRE(m.flow().node(QStringLiteral("旧匹配")));
    CHECK_FALSE(m.flow().node(QStringLiteral("旧匹配"))->params.contains(QStringLiteral("modelSource")));
}

// 20261103 ZJH 用户 11-03 卡尺「加自动档作新建缺省」：新建卡尺写自动找边 + 单边找位 + 离框中心最近；规格缺省仍是阈值档（老卡尺不变）
TEST_CASE("FlowCanvasModel 11-03: a new caliper finds edges automatically, single edge, nearest the box centre; the spec default stays threshold") {
    FlowCanvasModel m;
    m.load(Flow{}, registry());
    const QString strName = m.addNode(QStringLiteral("Caliper"), QStringLiteral("卡尺"), 0, 0);
    REQUIRE(m.flow().node(strName));
    const quartz::abi::ParamSet& ps = m.flow().node(strName)->params;
    CHECK(ps.value(QStringLiteral("method")).toString() == QStringLiteral("auto"));
    CHECK(ps.value(QStringLiteral("mode")).toString() == QStringLiteral("pos"));
    CHECK(ps.value(QStringLiteral("edgeSelect")).toString() == QStringLiteral("center"));
    bool bThresholdDefault = false;   // 20261103 ZJH 规格缺省
    for (const quartz::abi::ParamSpec& spec : registry().paramSpecs(QStringLiteral("Caliper"))) {
        if (spec.strKey == QStringLiteral("method")) bThresholdDefault = spec.varDefault.toString() == QStringLiteral("threshold");
    }
    CHECK(bThresholdDefault);
}

TEST_CASE("FlowCanvasModel: 连线写边、成环拒绝并给出环上节点、删节点连带删边") {
    FlowCanvasModel m;
    m.load(Flow{}, registry());
    const QString a = m.addNode(QStringLiteral("ImageSource"), QStringLiteral("图像源"), 0, 0);
    const QString b = m.addNode(QStringLiteral("ShapeMatch"), QStringLiteral("形状匹配"), 0, 0);
    const QString c = m.addNode(QStringLiteral("Judge"), QStringLiteral("判定"), 0, 0);
    QString strErr;
    REQUIRE(m.connect(a, b, &strErr));
    REQUIRE(m.connect(b, c, &strErr));
    CHECK(m.flow().edges.size() == 2);
    CHECK_FALSE(m.connect(b, b, &strErr));            // 自环
    CHECK_FALSE(m.connect(a, b, &strErr));            // 重复
    QStringList lstCycle;
    CHECK_FALSE(m.connect(c, a, &strErr, &lstCycle));  // 成环
    CHECK(m.flow().edges.size() == 2);                // 未写入
    CHECK(lstCycle.contains(a)); CHECK(lstCycle.contains(b)); CHECK(lstCycle.contains(c));
    REQUIRE(m.removeNode(b));
    CHECK(m.flow().edges.isEmpty());                  // 两条边都挂在 b 上
    CHECK(m.flow().nodes.size() == 2);
    CHECK(m.renameNode(a, c, &strErr) == false);      // 重名拒绝
    REQUIRE(m.connect(a, c, &strErr));
    REQUIRE(m.renameNode(a, QStringLiteral("相机"), &strErr));
    CHECK(m.flow().edges[0].strFrom == QStringLiteral("相机"));
}
TEST_CASE("FlowCanvasModel: 无坐标方案自动分层布局，X 随拓扑深度单调递增") {
    Flow f;
    for (const char* sz : {"A", "B", "C", "D"}) { FlowNode n; n.strName = QString::fromUtf8(sz); n.strType = QStringLiteral("Template"); f.nodes.push_back(n); }
    f.edges = {{QStringLiteral("A"), QStringLiteral("B")}, {QStringLiteral("B"), QStringLiteral("C")}, {QStringLiteral("A"), QStringLiteral("D")}};
    FlowCanvasModel m;
    m.load(f, registry());
    const Flow& g = m.flow();
    CHECK(g.node(QStringLiteral("A"))->dPosX < g.node(QStringLiteral("B"))->dPosX);
    CHECK(g.node(QStringLiteral("B"))->dPosX < g.node(QStringLiteral("C"))->dPosX);
    CHECK(g.node(QStringLiteral("A"))->dPosX < g.node(QStringLiteral("D"))->dPosX);
    CHECK(g.node(QStringLiteral("B"))->dPosY != g.node(QStringLiteral("D"))->dPosY);   // 同层纵向错开
    CHECK_FALSE(m.dirty());   // 自动布局写回坐标属于载入整理，不算用户改动
}
// 20260907 ZJH 修复轮 1（I3）：setNodeParams 是画布「粘贴参数」的唯一写入口，替掉原来 const_cast 掉 flow()
// 的 const 直接写模型那条旁路。钉住三件事：存在的节点逐键写入且草稿变脏；不存在的节点返回 false 且一个字节都不动；
// 逐键覆盖不抹掉目标节点原有的其它键（"粘到同类型但版本略不同的节点"时不能丢配置）
TEST_CASE("FlowCanvasModel: setNodeParams 逐键写入草稿，节点不存在则拒绝且不置脏") {
    Flow f;
    FlowCanvasModel m;
    m.load(f, registry());
    const QString strName = m.addNode(QStringLiteral("Template"), QStringLiteral("模板"), 10, 20);
    m.markApplied();                       // 把"刚拖进来的这个节点"设成基线，后面的脏只可能来自 setNodeParams
    REQUIRE_FALSE(m.dirty());
    // 20260907 ZJH 先塞一个只有本节点有的键，验证下面的逐键覆盖不会把它冲掉
    quartz::abi::ParamSet only;
    only.set(QStringLiteral("仅此节点"), 7);
    REQUIRE(m.setNodeParams(strName, only));
    m.markApplied();

    quartz::abi::ParamSet src;
    src.set(QStringLiteral("阈值"), 128);
    src.set(QStringLiteral("名字"), QStringLiteral("甲"));
    REQUIRE(m.setNodeParams(strName, src));
    const FlowNode* pNode = m.flow().node(strName);
    REQUIRE(pNode != nullptr);
    CHECK(pNode->params.value(QStringLiteral("阈值")).toInt() == 128);
    CHECK(pNode->params.value(QStringLiteral("名字")).toString() == QStringLiteral("甲"));
    CHECK(pNode->params.value(QStringLiteral("仅此节点")).toInt() == 7);   // 逐键覆盖，原有键保留
    CHECK(m.dirty());                      // 参数进了草稿，脏检查必须看得见

    m.markApplied();
    CHECK_FALSE(m.setNodeParams(QStringLiteral("根本没有这个节点"), src));
    CHECK_FALSE(m.dirty());                // 拒绝路径：草稿一字未改
}

// 20260907 ZJH 终审 I2：坐标不参与运行，仅位置不同的草稿不该触发一次停机重装。structureDirty() 比较的是
// "除坐标之外的一切"——FlowEditController::applyTopology 据此决定要不要调 fnApplyTopology。这条用例钉住
// dirty()/structureDirty() 在"只挪位置"与"真改结构"两种情形下的分歧
TEST_CASE("FlowCanvasModel: structureDirty 只看结构——移动节点不算，增删节点算") {
    FlowCanvasModel m;
    m.load(Flow{}, registry());
    const QString strA = m.addNode(QStringLiteral("Gray"), QStringLiteral("灰度"), 10, 20);
    m.markApplied();
    REQUIRE_FALSE(m.dirty());
    REQUIRE_FALSE(m.structureDirty());     // 刚记基线：两者都干净

    m.moveNode(strA, 300, 400);
    CHECK(m.dirty());                      // 坐标变了，整份 JSON 确实与基线不同
    CHECK_FALSE(m.structureDirty());       // 关键断言：只挪了位置，结构一字未改，不该触发停机重建
    CHECK(m.flow().node(strA)->dPosX == doctest::Approx(300));   // 新坐标确实进了草稿（后续会随 replaceFlow 落进方案）

    m.addNode(QStringLiteral("Judge"), QStringLiteral("判定"), 500, 600);
    CHECK(m.dirty());
    CHECK(m.structureDirty());             // 多了一个节点：结构变了，必须重建

    m.markApplied();                       // 把"移动 + 新增"一起设成新基线
    CHECK_FALSE(m.dirty());
    CHECK_FALSE(m.structureDirty());       // 基线两侧都过 stripPos，不会因为基线带坐标而恒不相等

    REQUIRE(m.removeNode(strA));
    CHECK(m.structureDirty());             // 删节点同样是结构变化
}

// 20260908 ZJH 用户实测 bug：属性面板改了图像源「来源/路径」（走 Solution::setParam，写方案那份并热更新），点「应用到运行」
// 后参数回退成相机采集。根因：草稿是 load() 时的值拷贝，之后没人把参数改动同步进草稿，applyTopology 又用
// replaceFlow(m_model.flow()) 把草稿整份（含过时参数）覆盖回方案。修法：应用前用 flowForApply(方案现行流程) 取一份
// "拓扑/坐标来自草稿、已有同名同类型节点的参数来自方案"的合并流程——草稿只拥有拓扑与坐标，已有节点的参数以方案为准
TEST_CASE("FlowCanvasModel: flowForApply 保留方案里已有节点的现行参数，草稿只贡献拓扑与坐标") {
    Flow flow;
    FlowNode src; src.strName = QStringLiteral("图像源"); src.strType = QStringLiteral("ImageSource");
    src.params.set(QStringLiteral("source"), QStringLiteral("camera"));
    flow.nodes.push_back(src);
    FlowCanvasModel m;
    m.load(flow, registry());
    // 模拟属性面板走 Solution::setParam 改了方案里那份（草稿 m 毫不知情）
    Flow live = flow;
    live.node(QStringLiteral("图像源"))->params.set(QStringLiteral("source"), QStringLiteral("folder"));
    live.node(QStringLiteral("图像源"))->params.set(QStringLiteral("imageFile"), QStringLiteral("D:/imgs"));
    // 草稿这边只动了拓扑：挪了坐标、新加了一个节点并连线
    m.moveNode(QStringLiteral("图像源"), 300, 40);
    const QString strJudge = m.addNode(QStringLiteral("Judge"), QStringLiteral("判定"), 500, 40);
    QString strErr;
    REQUIRE(m.connect(QStringLiteral("图像源"), strJudge, &strErr));
    // 直接 flow() 就是 bug 的形状：参数还是 load 时的旧值
    CHECK(m.flow().node(QStringLiteral("图像源"))->params.value(QStringLiteral("source")).toString() == QStringLiteral("camera"));
    const Flow merged = m.flowForApply(live);
    const FlowNode* pSrc = merged.node(QStringLiteral("图像源"));
    REQUIRE(pSrc);
    CHECK(pSrc->params.value(QStringLiteral("source")).toString() == QStringLiteral("folder"));   // 参数以方案现行为准
    CHECK(pSrc->params.value(QStringLiteral("imageFile")).toString() == QStringLiteral("D:/imgs"));
    CHECK(pSrc->dPosX == doctest::Approx(300));   // 坐标以草稿为准
    CHECK(merged.node(strJudge) != nullptr);        // 新节点来自草稿，参数是规格缺省
    CHECK(merged.edges.size() == 1);
    // 同名但类型不同（草稿里删掉重拖成别的算子）：不能把旧类型的参数硬套上去，保留草稿那份
    FlowCanvasModel m2;
    m2.load(flow, registry());
    REQUIRE(m2.removeNode(QStringLiteral("图像源")));
    Flow live2 = live;   // 方案里"图像源"仍是 ImageSource，参数已是 folder
    m2.addNode(QStringLiteral("Judge"), QStringLiteral("图像源"), 0, 0);   // 草稿重拖一个同名的判定节点
    const Flow merged2 = m2.flowForApply(live2);
    REQUIRE(merged2.node(QStringLiteral("图像源")));
    CHECK(merged2.node(QStringLiteral("图像源"))->strType == QStringLiteral("Judge"));
    CHECK_FALSE(merged2.node(QStringLiteral("图像源"))->params.contains(QStringLiteral("source")));
    // 草稿本身不被合并动作污染：flowForApply 是 const，dirty 语义不变
    CHECK(m.flow().node(QStringLiteral("图像源"))->params.value(QStringLiteral("source")).toString() == QStringLiteral("camera"));
}

// 20260926 ZJH D1-P1：已有节点的 extra 以方案为准。画布从不写已有节点的 extra（启用是单独的 bEnabled），
// 而方案这边有两个写入口绕过草稿：面板改参时 setParam 撤掉「本配方尚未设定」标记、节点设置窗口「输出」页的
// setNodeExtra(outputs)。原先 flowForApply 整份用草稿 extra，每次应用都把它们盖回装载时的样子——
// 标记复活后存配方时这个节点被跳过，调好的参数进不了配方文件
TEST_CASE("D1-P1: 已有节点的 extra 以方案为准——面板撤掉的「尚未设定」不复活，设置窗口写的输出保留") {
    Flow flow;
    FlowNode blob; blob.strName = QStringLiteral("斑点"); blob.strType = QStringLiteral("Blob");
    blob.extra.insert(QStringLiteral("recipeUnset"), true);   // 换型合成时打的标记，随装载进了草稿
    flow.nodes.push_back(blob);
    FlowCanvasModel m;
    m.load(flow, registry());
    Flow live = flow;
    live.node(QStringLiteral("斑点"))->extra.remove(QStringLiteral("recipeUnset"));   // 面板改参 → setParam 撤掉标记
    live.node(QStringLiteral("斑点"))->extra.insert(QStringLiteral("outputs"), QJsonArray{QStringLiteral("area")});   // 设置窗口「输出」页
    m.moveNode(QStringLiteral("斑点"), 120, 40);   // 画布只挪了坐标
    const Flow merged = m.flowForApply(live);
    const FlowNode* pBlob = merged.node(QStringLiteral("斑点"));
    REQUIRE(pBlob);
    CHECK_FALSE(pBlob->extra.contains(QStringLiteral("recipeUnset")));   // 标记不复活
    CHECK(pBlob->extra.value(QStringLiteral("outputs")).toArray().size() == 1);   // 输出勾选保留
    CHECK(pBlob->dPosX == doctest::Approx(120));   // 坐标照旧以草稿为准
    // 同名但类型不同（删掉重拖成别的算子）：方案那份 extra 属于旧类型，不套上去
    FlowCanvasModel m2;
    m2.load(flow, registry());
    REQUIRE(m2.removeNode(QStringLiteral("斑点")));
    m2.addNode(QStringLiteral("Judge"), QStringLiteral("斑点"), 0, 0);
    const Flow merged2 = m2.flowForApply(live);
    REQUIRE(merged2.node(QStringLiteral("斑点")));
    CHECK_FALSE(merged2.node(QStringLiteral("斑点"))->extra.contains(QStringLiteral("outputs")));
}

// 20260918 ZJH 用户 09-18（参考 XXVision 的节点勾选）：启用标志在画布模型这一层的三条规矩——
// 加出来的节点缺省启用、setNodeEnabled 幂等且认不存在的节点、**flowForApply 以草稿为准不从方案回读**。
// 第三条是最容易写错的：参数要从方案回读（属性面板改的是方案那份），而勾选框只长在画布上、只改草稿，
// 跟着参数一起从方案回读就会把用户刚勾掉的节点又变回启用
TEST_CASE("FlowCanvasModel 09-18: 节点启用标志——缺省启用、可改、不存在返回假、应用时以草稿为准") {
    FlowCanvasModel m;
    m.load(Flow{}, registry());
    const QString strA = m.addNode(QStringLiteral("ImageSource"), QStringLiteral("图像源"), 0, 0);
    REQUIRE(m.flow().node(strA));
    CHECK(m.flow().node(strA)->bEnabled);                    // 新加的节点缺省启用

    CHECK(m.setNodeEnabled(strA, false));
    CHECK_FALSE(m.flow().node(strA)->bEnabled);
    CHECK(m.setNodeEnabled(strA, false));                    // 幂等：值没变也算成功，调用方不必先查
    CHECK(m.setNodeEnabled(strA, true));
    CHECK(m.flow().node(strA)->bEnabled);
    CHECK_FALSE(m.setNodeEnabled(QStringLiteral("没有这个节点"), false));

    // flowForApply：参数从方案回读，启用标志**不**回读
    m.setNodeEnabled(strA, false);
    Flow live;
    FlowNode liveNode;
    liveNode.strName = strA;
    liveNode.strType = QStringLiteral("ImageSource");
    liveNode.params.set(QStringLiteral("imageFile"), QStringLiteral("盘上那份"));
    liveNode.bEnabled = true;                                // 方案里那份是"启用"（它压根不该管这件事）
    live.nodes.push_back(liveNode);
    const Flow merged = m.flowForApply(live);
    REQUIRE(merged.node(strA));
    CHECK(merged.node(strA)->params.value(QStringLiteral("imageFile")).toString() == QStringLiteral("盘上那份"));   // 参数取方案的
    CHECK_FALSE(merged.node(strA)->bEnabled);                // 启用标志取草稿的（用户刚勾掉）
}

// 20260922 ZJH **画布装载判据**（窗口收敛：RunWindow 调机态那块画布）。
// 这条用例钉的是判据本身——宿主 RunWindow 是 QWidget，测试进程只有 QCoreApplication，
// 建部件会当场中止，所以只能测纯函数；但判据钉住之后，两头的事故都被挡在门外。
//
// 为什么这条判据非有不可，两个方向都出过事：
// **漏装**（第①步真的漏了）：reloadFlowView 当初只接了 applyPanels 一个调用点，
//   左栏换工位之后画布仍显示上一个工位的流程。只读时是"看错"，接上编辑就是"把 A 的草稿写进 B"。
// **多装**：applyPanels 还被 applyRoleLayout 调（挂 PermGuard::userChanged，每次登录/注销都触发），
//   而 FlowCanvasModel::load() 会 m_undo.clear() 并重设脏基线——无条件重装 = 登录一下草稿就没了。
TEST_CASE("画布装载判据: 该装的要装，不该装的绝不能动用户的草稿") {
    const QString strA = QStringLiteral("工位1");
    const QString strB = QStringLiteral("工位2");

    SUBCASE("换工位要重装——不装就会对着别的工位的流程调参") {
        CHECK(shouldReloadFlow(strA, strB, false));
    }

    SUBCASE("**同一个工位、没强制：绝不重装**") {
        // 这一条护着用户没应用的草稿与整个撤销栈。applyPanels 会被登录/注销反复触发，
        // 每次都重装的话，用户在画布上改了半天、点一下登录就全没了，而且不声不响
        CHECK_FALSE(shouldReloadFlow(strA, strA, false));
    }

    SUBCASE("强制时同名也要重装——换方案后工位名往往一模一样") {
        // 同一条产线换个配方，工位名不变而流程整个换了。只比名字会判成"没变"、留着旧流程，
        // 那是最难发现的一种错：界面看着正常，内容是上一份配方的
        CHECK(shouldReloadFlow(strA, strA, true));
    }

    SUBCASE("首次装载：此刻显示的是空串，任何目标都要装") {
        CHECK(shouldReloadFlow(QString(), strA, false));
    }

    SUBCASE("目标为空（没有工位可显示）也要装——要把旧流程清掉") {
        // 空方案 / 从机工位 / 刚换方案还没选中。不装的话画布会留着上一个工位的节点，
        // 那是彻头彻尾的假信息
        CHECK(shouldReloadFlow(strA, QString(), false));
    }

    SUBCASE("两头都空：没什么可做") {
        CHECK_FALSE(shouldReloadFlow(QString(), QString(), false));
    }
}

// 20260925 ZJH P1 复查 R1（两名复查者独立确认）：**生产态换型时，强制重载要求被静默吞掉**。
// 路径：调机态改了「工位1」的画布没应用 → 切回生产 → 换型到 B（B 也有「工位1」）→ rebuildForNewSolution 要求强制重载，
// 生产态早退、什么都没记 → 回到调机态只做非强制同步，同名工位判"不用重载" → 画布与草稿仍是 A 的拓扑，
// 工程师一点「应用」就把 A 的拓扑写进 B 并停线重建。A2（注销强制退出调机态）让这条路变成了常见路径
TEST_CASE("编辑区同步 R1: 生产态收到的强制重载要记账，进调机态时兑现——同名工位也要重读") {
    const QString s1 = QStringLiteral("工位1");
    // ① 生产态换型：不动，但记账
    const FlowSyncDecision d1 = decideFlowSync(false, true, false, s1, QString());
    CHECK(d1.action == FlowSyncAction::None);
    CHECK(d1.bPendingAfter);
    // ② 生产态里又来一次非强制同步（例如登录换画面）：账不能被冲掉
    const FlowSyncDecision d2 = decideFlowSync(false, false, d1.bPendingAfter, s1, QString());
    CHECK(d2.bPendingAfter);
    // ③ 进调机态：非强制调用，但欠着账 → 强制重读（修复前这里判"同名工位不用重载"，就是事故那一步）
    const FlowSyncDecision d3 = decideFlowSync(true, false, d2.bPendingAfter, s1, s1);
    CHECK(d3.action == FlowSyncAction::ForceReload);
    CHECK_FALSE(d3.bPendingAfter);   // 兑现之后清账
    // ④ 之后再同步：不欠了，同名工位不动（护着之后的新草稿）
    const FlowSyncDecision d4 = decideFlowSync(true, false, d3.bPendingAfter, s1, s1);
    CHECK(d4.action == FlowSyncAction::None);
}

TEST_CASE("编辑区同步 R1: 调机态的既有行为不变") {
    const QString s1 = QStringLiteral("工位1"), s2 = QStringLiteral("工位2");
    CHECK(decideFlowSync(true, false, false, s1, s2).action == FlowSyncAction::Open);          // 换工位：普通打开
    CHECK(decideFlowSync(true, true, false, s1, s1).action == FlowSyncAction::ForceReload);    // 调机态换型：强制
    CHECK(decideFlowSync(true, false, false, s1, s1).action == FlowSyncAction::None);          // 同工位没变：不动
}

// ============================================================================
// 20260925 ZJH B2：改名同步引用
// ============================================================================

namespace {
// 20260925 ZJH 「图像源 → 卡尺 → 判定」，判定的 useNodes 与卡尺的输入图键都是真引用
Flow b2LiveFlow() {
    Flow f;
    FlowNode src;  src.strName = QStringLiteral("图像源"); src.strType = QStringLiteral("ImageSource");
    FlowNode cal;  cal.strName = QStringLiteral("卡尺");   cal.strType = QStringLiteral("Caliper");
    cal.params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));
    cal.params.set(QStringLiteral("threshold"), 20.0);
    FlowNode jud;  jud.strName = QStringLiteral("判定");   jud.strType = QStringLiteral("Judge");
    jud.params.set(QStringLiteral("useNodes"), QStringLiteral("卡尺"));
    f.nodes << src << cal << jud;
    f.edges << FlowEdge{QStringLiteral("图像源"), QStringLiteral("卡尺")} << FlowEdge{QStringLiteral("卡尺"), QStringLiteral("判定")};
    return f;
}
}

TEST_CASE("B2 改名: 应用时判定跟着改名，改过名的节点拿回方案里的现行参数") {
    const Flow live0 = b2LiveFlow();
    FlowCanvasModel m;
    m.load(live0, registry());
    // 装载之后在属性面板改了卡尺的阈值——写进的是方案，草稿不知道
    Flow live = live0;
    live.node(QStringLiteral("卡尺"))->params.set(QStringLiteral("threshold"), 55.0);

    QString strErr;
    REQUIRE(m.renameNode(QStringLiteral("卡尺"), QStringLiteral("左卡尺"), &strErr));
    // 草稿里判定的引用当场改了
    CHECK(m.flow().node(QStringLiteral("判定"))->params.value(QStringLiteral("useNodes")).toString() == QStringLiteral("左卡尺"));

    const Flow merged = m.flowForApply(live);
    // ① 判定从方案取回的参数写的是旧名——合并时换成新名（修复前：应用后判定读一个不存在的节点，不报错）
    CHECK(merged.node(QStringLiteral("判定"))->params.value(QStringLiteral("useNodes")).toString() == QStringLiteral("左卡尺"));
    // ② 改过名的节点按方案里的旧名找回现行参数（修复前：按新名字找不到，退回装载时的 20，55 丢了）
    CHECK(merged.node(QStringLiteral("左卡尺"))->params.value(QStringLiteral("threshold")).toDouble() == doctest::Approx(55.0));

    // 应用成功之后方案里就叫新名字了，映射清空
    m.markApplied();
    live = merged;
    CHECK(m.flowForApply(live).node(QStringLiteral("判定"))->params.value(QStringLiteral("useNodes")).toString() == QStringLiteral("左卡尺"));
}

TEST_CASE("B2 改名: 占了旧名的新节点不拿老节点的参数；连改两次、改回原名都对") {
    FlowCanvasModel m;
    m.load(b2LiveFlow(), registry());
    Flow live = b2LiveFlow();
    live.node(QStringLiteral("卡尺"))->params.set(QStringLiteral("threshold"), 55.0);
    QString strErr;
    REQUIRE(m.renameNode(QStringLiteral("卡尺"), QStringLiteral("甲"), &strErr));
    REQUIRE(m.renameNode(QStringLiteral("甲"), QStringLiteral("乙"), &strErr));   // 连改两次
    // 又拖进一个卡尺，名字正好是空出来的「卡尺」
    CHECK(m.addNode(QStringLiteral("Caliper"), QStringLiteral("卡尺"), 0, 0) == QStringLiteral("卡尺"));
    const Flow merged = m.flowForApply(live);
    CHECK(merged.node(QStringLiteral("乙"))->params.value(QStringLiteral("threshold")).toDouble() == doctest::Approx(55.0));
    // 新卡尺是新节点：规格缺省，不是老卡尺的 55
    CHECK(merged.node(QStringLiteral("卡尺"))->params.value(QStringLiteral("threshold")).toDouble() != doctest::Approx(55.0));
    CHECK(merged.node(QStringLiteral("判定"))->params.value(QStringLiteral("useNodes")).toString() == QStringLiteral("乙"));

    // 改回原名：不再算改过
    FlowCanvasModel m2;
    m2.load(b2LiveFlow(), registry());
    REQUIRE(m2.renameNode(QStringLiteral("卡尺"), QStringLiteral("甲"), &strErr));
    REQUIRE(m2.renameNode(QStringLiteral("甲"), QStringLiteral("卡尺"), &strErr));
    const Flow merged2 = m2.flowForApply(live);
    CHECK(merged2.node(QStringLiteral("卡尺"))->params.value(QStringLiteral("threshold")).toDouble() == doctest::Approx(55.0));
    CHECK(merged2.node(QStringLiteral("判定"))->params.value(QStringLiteral("useNodes")).toString() == QStringLiteral("卡尺"));
}

// 20260925 ZJH P3 复查 R7（high）：「拆成左右两个卡尺」——老卡尺改名「左卡尺」，再拖一个卡尺（拿到空出来的「卡尺」），
// 再把新的改名「右卡尺」。修复前第二次改名把映射 {卡尺→左卡尺} 覆盖成 {卡尺→右卡尺}：老卡尺的现行参数与判定引用
// 全落到新节点上，老卡尺退回装载时的草稿参数
TEST_CASE("P3 复查 R7: 新节点占了旧名再改名，不覆盖老节点的映射") {
    FlowCanvasModel m;
    m.load(b2LiveFlow(), registry());
    Flow live = b2LiveFlow();
    live.node(QStringLiteral("卡尺"))->params.set(QStringLiteral("threshold"), 55.0);   // 装载后在属性面板改的
    QString strErr;
    REQUIRE(m.renameNode(QStringLiteral("卡尺"), QStringLiteral("左卡尺"), &strErr));
    REQUIRE(m.addNode(QStringLiteral("Caliper"), QStringLiteral("卡尺"), 0, 0) == QStringLiteral("卡尺"));
    REQUIRE(m.renameNode(QStringLiteral("卡尺"), QStringLiteral("右卡尺"), &strErr));
    const Flow merged = m.flowForApply(live);
    CHECK(merged.node(QStringLiteral("左卡尺"))->params.value(QStringLiteral("threshold")).toDouble() == doctest::Approx(55.0));
    CHECK(merged.node(QStringLiteral("右卡尺"))->params.value(QStringLiteral("threshold")).toDouble() != doctest::Approx(55.0));
    CHECK(merged.node(QStringLiteral("判定"))->params.value(QStringLiteral("useNodes")).toString() == QStringLiteral("左卡尺"));
    // 撤销新节点的改名（改回「卡尺」）：它仍是新节点，不认成方案里的老卡尺
    REQUIRE(m.renameNode(QStringLiteral("右卡尺"), QStringLiteral("卡尺"), &strErr));
    const Flow merged2 = m.flowForApply(live);
    CHECK(merged2.node(QStringLiteral("卡尺"))->params.value(QStringLiteral("threshold")).toDouble() != doctest::Approx(55.0));
    CHECK(merged2.node(QStringLiteral("左卡尺"))->params.value(QStringLiteral("threshold")).toDouble() == doctest::Approx(55.0));
    CHECK(merged2.node(QStringLiteral("判定"))->params.value(QStringLiteral("useNodes")).toString() == QStringLiteral("左卡尺"));
    // 草稿名 → 方案名（面板要用它决定打开方案里的哪个节点）
    CHECK(m.liveNameOf(QStringLiteral("左卡尺")) == QStringLiteral("卡尺"));
    CHECK(m.liveNameOf(QStringLiteral("卡尺")).isEmpty());   // 新节点
    CHECK(m.liveNameOf(QStringLiteral("判定")) == QStringLiteral("判定"));
}

TEST_CASE("B2 改名撤销: 参数整份还原，悬空的同名引用不被反向改写") {
    FlowCanvasModel m;
    Flow f = b2LiveFlow();
    // 一个原本就悬空的引用：判定的 useNodes 里还列着一个不存在的「左卡尺」（旧配置遗留）
    f.node(QStringLiteral("判定"))->params.set(QStringLiteral("useNodes"), QStringLiteral("卡尺;左卡尺"));
    m.load(f, registry());
    // 与画布同一个做法：先拍快照、再改名、成功后记命令（先做后记）
    const auto snap = m.paramsSnapshot();
    QString strErr;
    REQUIRE(m.renameNode(QStringLiteral("卡尺"), QStringLiteral("左卡尺"), &strErr));   // 悬空引用不算占用，允许
    m.pushCommand(new RenameNodeCommand(m, QStringLiteral("卡尺"), QStringLiteral("左卡尺"), true, snap));
    CHECK(m.flow().node(QStringLiteral("判定"))->params.value(QStringLiteral("useNodes")).toString() == QStringLiteral("左卡尺;左卡尺"));
    m.undoStack()->undo();
    REQUIRE(m.flow().node(QStringLiteral("卡尺")));
    // 整份还原：悬空的那个「左卡尺」原样留着（反向改写会把它也改成「卡尺」，变成「卡尺;卡尺」）
    CHECK(m.flow().node(QStringLiteral("判定"))->params.value(QStringLiteral("useNodes")).toString() == QStringLiteral("卡尺;左卡尺"));
    m.undoStack()->redo();
    CHECK(m.flow().node(QStringLiteral("判定"))->params.value(QStringLiteral("useNodes")).toString() == QStringLiteral("左卡尺;左卡尺"));
}

// 20260926 ZJH P3 复查 R11（medium）：改名后删掉节点，映射条目不清——再把别的节点改成同一个名字就有两条同值映射，
// liveNameOf 按 QHash 顺序随机命中，应用时把方案里老卡尺的参数套到另一个节点上。删了要擦、撤销删除要放回
TEST_CASE("P3 复查 R11: 删掉改过名的节点擦掉映射，撤销删除放回；方案名换草稿名") {
    FlowCanvasModel m;
    Flow f = b2LiveFlow();
    FlowNode cal2; cal2.strName = QStringLiteral("卡尺2"); cal2.strType = QStringLiteral("Caliper");
    cal2.params.set(QStringLiteral("threshold"), 30.0);
    f.nodes << cal2;
    m.load(f, registry());
    Flow live = f;
    live.node(QStringLiteral("卡尺"))->params.set(QStringLiteral("threshold"), 55.0);
    live.node(QStringLiteral("卡尺2"))->params.set(QStringLiteral("threshold"), 66.0);
    QString strErr;
    REQUIRE(m.renameNode(QStringLiteral("卡尺"), QStringLiteral("左卡尺"), &strErr));
    CHECK(m.curNameOf(QStringLiteral("卡尺")) == QStringLiteral("左卡尺"));     // 方案名 → 草稿名
    CHECK(m.curNameOf(QStringLiteral("判定")) == QStringLiteral("判定"));       // 没改过：它自己

    RemoveNodeCommand cmd(m, QStringLiteral("左卡尺"));
    cmd.redo();                                                                  // 删掉改过名的节点
    CHECK(m.liveMappingsOf(QStringLiteral("左卡尺")).isEmpty());                 // 映射擦干净
    REQUIRE(m.renameNode(QStringLiteral("卡尺2"), QStringLiteral("左卡尺"), &strErr));   // 另一个节点占了这个名字
    CHECK(m.liveNameOf(QStringLiteral("左卡尺")) == QStringLiteral("卡尺2"));    // 修复前：可能随机答「卡尺」
    Flow merged = m.flowForApply(live);
    CHECK(merged.node(QStringLiteral("左卡尺"))->params.value(QStringLiteral("threshold")).toDouble() == doctest::Approx(66.0));

    // 撤销两步：改名撤回、删除撤回 → 老卡尺回来，它「在方案里叫卡尺」也要回来
    REQUIRE(m.renameNode(QStringLiteral("左卡尺"), QStringLiteral("卡尺2"), &strErr));
    cmd.undo();
    CHECK(m.liveNameOf(QStringLiteral("左卡尺")) == QStringLiteral("卡尺"));
    merged = m.flowForApply(live);
    CHECK(merged.node(QStringLiteral("左卡尺"))->params.value(QStringLiteral("threshold")).toDouble() == doctest::Approx(55.0));
    CHECK(merged.node(QStringLiteral("卡尺2"))->params.value(QStringLiteral("threshold")).toDouble() == doctest::Approx(66.0));
}

// 20260926 ZJH P3 复查 R13（medium）：改名 → 删 → 拖入同名新节点 → **应用** → 撤销两步。撤销删除放回拍照时的映射
// {卡尺→左卡尺}，可应用之后方案里的「卡尺」已经是那个新节点——恢复出来的老节点被绑到它上面。世代号不一致就不放回。
// 另：改名钩子在改名与撤销改名时各触发一次（宿主据此给试跑值表换前缀）
TEST_CASE("P3 复查 R13: 应用之后撤销删除不回放过期映射；改名钩子") {
    FlowCanvasModel m;
    m.load(b2LiveFlow(), registry());
    QStringList lstHook;
    m.setRenameHook([&lstHook](const QString& strOld, const QString& strNew) { lstHook << strOld + QLatin1Char('>') + strNew; });
    QString strErr;
    REQUIRE(m.renameNode(QStringLiteral("卡尺"), QStringLiteral("左卡尺"), &strErr));
    RemoveNodeCommand cmd(m, QStringLiteral("左卡尺"));
    cmd.redo();
    REQUIRE(m.addNode(QStringLiteral("Caliper"), QStringLiteral("卡尺"), 0, 0) == QStringLiteral("卡尺"));
    m.markApplied();                                   // 应用：方案里的「卡尺」从此是这个新节点
    Flow live = m.flow();
    live.node(QStringLiteral("卡尺"))->params.set(QStringLiteral("threshold"), 77.0);   // 应用后有人改了新卡尺
    REQUIRE(m.removeNode(QStringLiteral("卡尺")));    // 撤销「加节点」
    cmd.undo();                                        // 撤销「删除」：老节点回来，但「它在方案里叫卡尺」已经过期
    CHECK(m.liveNameOf(QStringLiteral("左卡尺")) == QStringLiteral("左卡尺"));   // 修复前：「卡尺」→ 绑到新节点
    const Flow merged = m.flowForApply(live);
    REQUIRE(merged.node(QStringLiteral("左卡尺")));
    CHECK(merged.node(QStringLiteral("左卡尺"))->params.value(QStringLiteral("threshold")).toDouble() == doctest::Approx(20.0));   // 快照参数，不是 77
    // 钩子：改名一次、撤销一次
    RenameNodeCommand rn(m, QStringLiteral("左卡尺"), QStringLiteral("甲"));
    rn.redo();
    rn.undo();
    CHECK(lstHook == QStringList{QStringLiteral("卡尺>左卡尺"), QStringLiteral("左卡尺>甲"), QStringLiteral("甲>左卡尺")});
}

// 20260926 ZJH D1-P2：草稿节点在方案里对应哪个节点——打开节点设置窗口、属性面板都靠它。按草稿名直接找，
// 改名之后新拖进来的同名节点会打开方案里的老节点（参数写错地方并热更新到产线）；同名换了类型会绑到旧类型上
TEST_CASE("D1-P2: liveTargetOf——改名、新节点占旧名、类型变了、全新节点") {
    const Flow live = b2LiveFlow();   // 图像源 → 卡尺 → 判定
    FlowCanvasModel m;
    m.load(live, registry());
    bool bTaken = true;
    CHECK(m.liveTargetOf(QStringLiteral("卡尺"), live, &bTaken) == QStringLiteral("卡尺"));   // 没动过：同名
    QString strErr;
    REQUIRE(m.renameNode(QStringLiteral("卡尺"), QStringLiteral("左卡尺"), &strErr));
    CHECK(m.liveTargetOf(QStringLiteral("左卡尺"), live, &bTaken) == QStringLiteral("卡尺"));   // 改过名：方案名
    const QString strNew = m.addNode(QStringLiteral("Caliper"), QStringLiteral("卡尺"), 0, 0);   // 新节点占了旧名
    REQUIRE(strNew == QStringLiteral("卡尺"));
    bTaken = false;
    CHECK(m.liveTargetOf(strNew, live, &bTaken).isEmpty());   // 它在方案里没有对应节点
    CHECK(bTaken);                                           // 而方案里叫这个名字的是另一个节点（左卡尺）
    const QString strFresh = m.addNode(QStringLiteral("Caliper"), QStringLiteral("右卡尺"), 0, 0);
    bTaken = true;
    CHECK(m.liveTargetOf(strFresh, live, &bTaken).isEmpty());   // 全新节点
    CHECK_FALSE(bTaken);                                        // 方案里没人叫这个名字
    // 同名换了类型：删掉判定、重拖一个同名的卡尺
    FlowCanvasModel m2;
    m2.load(live, registry());
    REQUIRE(m2.removeNode(QStringLiteral("判定")));
    m2.addNode(QStringLiteral("Caliper"), QStringLiteral("判定"), 0, 0);
    bTaken = false;
    CHECK(m2.liveTargetOf(QStringLiteral("判定"), live, &bTaken).isEmpty());
    CHECK(bTaken);
    CHECK(m2.liveTargetOf(QStringLiteral("没有这个节点"), live, nullptr).isEmpty());
}

// 20260926 ZJH D1-A1：画布连线给**方案里已有的节点**绑定输入图，原先只写草稿，flowForApply 整份取方案参数把它丢掉——
// 在「图像源 → 卡尺」中间插一个「预处理」再应用，卡尺仍读 图像源.image，预处理白跑、没人读它的输出，也不报错
TEST_CASE("D1-A1: 已有节点连线改输入图，应用与试跑用画布的绑定") {
    const Flow live = b2LiveFlow();   // 卡尺.imageFrom = 图像源.image
    FlowCanvasModel m;
    m.load(live, registry());
    const QString strPre = m.addNode(QStringLiteral("Preprocess"), QStringLiteral("预处理"), 0, 0);
    m.pushCommand(new SetImageInputCommand(m, QStringLiteral("卡尺"), QStringLiteral("预处理.image")));
    const Flow merged = m.flowForApply(live);
    REQUIRE(merged.node(QStringLiteral("卡尺")));
    CHECK(merged.node(QStringLiteral("卡尺"))->params.value(QStringLiteral("imageFrom")).toString() == QStringLiteral("预处理.image"));
    CHECK(merged.node(QStringLiteral("卡尺"))->params.value(QStringLiteral("threshold")).toDouble() == doctest::Approx(20.0));   // 别的键照旧取方案
    CHECK(merged.node(strPre) != nullptr);
}

namespace {
// 20260926 ZJH D1-A1：合并结果里某节点的输入图键
QString mergedImage(const FlowCanvasModel& m, const Flow& live, const QString& strNode) {
    const Flow merged = m.flowForApply(live);
    const FlowNode* p = merged.node(strNode);
    return p ? p->params.value(QStringLiteral("imageFrom")).toString() : QStringLiteral("<无节点>");
}
}

// 20260926 ZJH D1-A1：后写者胜——面板 / 设置窗口明确改了输入图键（dropImagePending）之后，方案值胜；撤销连线不把登记复活，
// 草稿与登记原样还原后 dirty 回到假（v1 评审：撤销重新快照会压过面板后写的值、dirty 永远为真）
TEST_CASE("D1-A1: 面板后写撤销登记；撤销连线不复活登记，dirty 回到假") {
    Flow live = b2LiveFlow();
    FlowCanvasModel m;
    m.load(live, registry());
    m.setLiveFlowProvider([&live] { return &live; });
    m.pushCommand(new SetImageInputCommand(m, QStringLiteral("卡尺"), QStringLiteral("预处理.image"), QStringLiteral("图像源.image")));
    CHECK(m.dirty());
    CHECK(m.pendingDiffersFromLive(live));
    CHECK(m.imageInputOf(QStringLiteral("卡尺")) == QStringLiteral("预处理.image"));   // 有效值：登记着就是画布的
    // 面板后写：方案里改成 滤波.image，控制器收到 paramCommitted(imageFrom) 撤掉登记
    live.node(QStringLiteral("卡尺"))->params.set(QStringLiteral("imageFrom"), QStringLiteral("滤波.image"));
    m.dropImagePending(QStringLiteral("卡尺"));
    CHECK(mergedImage(m, live, QStringLiteral("卡尺")) == QStringLiteral("滤波.image"));
    CHECK_FALSE(m.pendingDiffersFromLive(live));
    m.undoStack()->undo();   // 撤销连线
    CHECK_FALSE(m.imagePending(QStringLiteral("卡尺")));
    CHECK_FALSE(m.dirty());   // 草稿原样还原
    CHECK(mergedImage(m, live, QStringLiteral("卡尺")) == QStringLiteral("滤波.image"));   // 面板的值不被撤销拽回
}

// 20260926 ZJH D1-A1：同一节点连两次（A、B），面板后写，撤销 B：B 之前 A 是登记着的，但这期间被面板撤过——不复活（v2 评审）
TEST_CASE("D1-A1: 连 A、连 B、面板后写、撤销 B——A 的登记不复活；再撤 A、重做 A 各归其位") {
    Flow live = b2LiveFlow();
    FlowCanvasModel m;
    m.load(live, registry());
    m.setLiveFlowProvider([&live] { return &live; });
    m.pushCommand(new SetImageInputCommand(m, QStringLiteral("卡尺"), QStringLiteral("预处理.image"), QStringLiteral("图像源.image")));
    m.pushCommand(new SetImageInputCommand(m, QStringLiteral("卡尺"), QStringLiteral("滤波.image"), QStringLiteral("预处理.image")));
    m.dropImagePending(QStringLiteral("卡尺"));   // 面板后写（方案值仍是 图像源.image）
    m.undoStack()->undo();   // 撤销 B
    CHECK_FALSE(m.imagePending(QStringLiteral("卡尺")));
    CHECK(mergedImage(m, live, QStringLiteral("卡尺")) == QStringLiteral("图像源.image"));
    m.undoStack()->undo();   // 撤销 A
    CHECK_FALSE(m.imagePending(QStringLiteral("卡尺")));
    CHECK_FALSE(m.dirty());
    m.undoStack()->redo();   // 重做 A：用户明确再做一次，画布的绑定重新登记
    CHECK(mergedImage(m, live, QStringLiteral("卡尺")) == QStringLiteral("预处理.image"));
}

// 20260926 ZJH D1-A1：跨过一次应用的撤销——方案里已是本命令写的值，撤销要把旧有效值登记回去才生效；
// 应用之后面板又改过，撤销就不动（面板胜）
TEST_CASE("D1-A1: 应用之后撤销连线生效；应用后面板又改过则撤销不动") {
    for (const bool bPanelAfterApply : {false, true}) {
        CAPTURE(bPanelAfterApply);
        Flow cur = b2LiveFlow();
        FlowCanvasModel m;
        m.load(cur, registry());
        m.setLiveFlowProvider([&cur] { return &cur; });
        m.pushCommand(new SetImageInputCommand(m, QStringLiteral("卡尺"), QStringLiteral("预处理.image"), QStringLiteral("图像源.image")));
        cur = m.flowForApply(cur);   // 应用：方案 = 合并结果
        m.markApplied();
        REQUIRE(cur.node(QStringLiteral("卡尺"))->params.value(QStringLiteral("imageFrom")).toString() == QStringLiteral("预处理.image"));
        if (bPanelAfterApply) cur.node(QStringLiteral("卡尺"))->params.set(QStringLiteral("imageFrom"), QStringLiteral("滤波.image"));
        m.undoStack()->undo();
        CHECK(mergedImage(m, cur, QStringLiteral("卡尺")) == (bPanelAfterApply ? QStringLiteral("滤波.image") : QStringLiteral("图像源.image")));
    }
}

// 20260926 ZJH D1-A1：删中间节点的回绑宏——旧值在宏外按草稿名算好传进去。v1 在 redo 里现算，删除命令先把映射擦掉，
// 撤销后写进的是方案名「预处理.image」，草稿里根本没有这个节点
TEST_CASE("D1-A1: 改名后删中间节点（回绑）再撤销，下游读回改名后的上游") {
    Flow live;
    FlowNode src; src.strName = QStringLiteral("图像源"); src.strType = QStringLiteral("ImageSource");
    FlowNode pre; pre.strName = QStringLiteral("预处理"); pre.strType = QStringLiteral("Preprocess");
    pre.params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));
    FlowNode cal; cal.strName = QStringLiteral("卡尺"); cal.strType = QStringLiteral("Caliper");
    cal.params.set(QStringLiteral("imageFrom"), QStringLiteral("预处理.image"));
    live.nodes << src << pre << cal;
    live.edges << FlowEdge{QStringLiteral("图像源"), QStringLiteral("预处理")} << FlowEdge{QStringLiteral("预处理"), QStringLiteral("卡尺")};
    FlowCanvasModel m;
    m.load(live, registry());
    m.setLiveFlowProvider([&live] { return &live; });
    QString strErr;
    REQUIRE(m.renameNode(QStringLiteral("预处理"), QStringLiteral("前处理"), &strErr));
    const QString strOld = m.imageInputOf(QStringLiteral("卡尺"));   // 宏外取：草稿名空间
    REQUIRE(strOld == QStringLiteral("前处理.image"));
    m.undoStack()->beginMacro(QStringLiteral("删除「前处理」"));
    m.pushCommand(new RemoveNodeCommand(m, QStringLiteral("前处理")));
    m.pushCommand(new SetImageInputCommand(m, QStringLiteral("卡尺"), QStringLiteral("图像源.image"), strOld));
    m.undoStack()->endMacro();
    CHECK(mergedImage(m, live, QStringLiteral("卡尺")) == QStringLiteral("图像源.image"));
    m.undoStack()->undo();
    CHECK(mergedImage(m, live, QStringLiteral("卡尺")) == QStringLiteral("前处理.image"));   // 不是方案名「预处理.image」
}

// 20260926 ZJH D1-A1：有效值读取——没登记时取方案（面板后来改的），登记着取草稿；改名时登记跟着走，按方案名换草稿名撤销能命中
TEST_CASE("D1-A1: 有效值读取；改名时登记跟着走；按方案名撤销登记") {
    Flow live = b2LiveFlow();
    FlowCanvasModel m;
    m.load(live, registry());
    m.setLiveFlowProvider([&live] { return &live; });
    live.node(QStringLiteral("卡尺"))->params.set(QStringLiteral("threshold"), 55.0);   // 面板改过
    live.node(QStringLiteral("卡尺"))->params.set(QStringLiteral("imageFrom"), QStringLiteral("滤波.image"));
    CHECK(m.imageInputOf(QStringLiteral("卡尺")) == QStringLiteral("滤波.image"));   // 草稿里还是 图像源.image
    CHECK(m.effectiveParams(QStringLiteral("卡尺")).value(QStringLiteral("threshold")).toDouble() == doctest::Approx(55.0));
    CHECK_FALSE(m.effectiveParam(QStringLiteral("卡尺"), QStringLiteral("没有这个键")).isValid());
    m.pushCommand(new SetImageInputCommand(m, QStringLiteral("卡尺"), QStringLiteral("预处理.image"), QStringLiteral("滤波.image")));
    CHECK(m.imageInputOf(QStringLiteral("卡尺")) == QStringLiteral("预处理.image"));
    QString strErr;
    REQUIRE(m.renameNode(QStringLiteral("卡尺"), QStringLiteral("左卡尺"), &strErr));
    CHECK(m.imagePending(QStringLiteral("左卡尺")));
    CHECK_FALSE(m.imagePending(QStringLiteral("卡尺")));
    CHECK(mergedImage(m, live, QStringLiteral("左卡尺")) == QStringLiteral("预处理.image"));
    m.dropImagePending(m.curNameOf(QStringLiteral("卡尺")));   // 面板信号带的是方案名
    CHECK_FALSE(m.imagePending(QStringLiteral("左卡尺")));
    CHECK(mergedImage(m, live, QStringLiteral("左卡尺")) == QStringLiteral("滤波.image"));
}

// 20260926 ZJH D1-A1：删节点带走登记，撤销删除放回；删着的时候方案侧改过它的输入图键就不放回
TEST_CASE("D1-A1: 删节点再撤销放回登记；删着时被方案侧改过则不放回") {
    for (const bool bDroppedWhileDeleted : {false, true}) {
        CAPTURE(bDroppedWhileDeleted);
        Flow live = b2LiveFlow();
        FlowCanvasModel m;
        m.load(live, registry());
        m.setLiveFlowProvider([&live] { return &live; });
        m.pushCommand(new SetImageInputCommand(m, QStringLiteral("卡尺"), QStringLiteral("预处理.image"), QStringLiteral("图像源.image")));
        m.pushCommand(new RemoveNodeCommand(m, QStringLiteral("卡尺")));
        CHECK_FALSE(m.imagePending(QStringLiteral("卡尺")));
        if (bDroppedWhileDeleted) m.dropImagePending(QStringLiteral("卡尺"));   // 设置窗口开着方案里的卡尺改了输入图
        m.undoStack()->undo();
        CHECK(m.imagePending(QStringLiteral("卡尺")) == !bDroppedWhileDeleted);
        CHECK(mergedImage(m, live, QStringLiteral("卡尺")) == (bDroppedWhileDeleted ? QStringLiteral("图像源.image") : QStringLiteral("预处理.image")));
    }
}

// 20260926 ZJH D1-A1：原先没有输入图键的节点——撤销要删掉这个键而不是写一个空串（空串 = 节点从此没有输入图，v1 评审）；
// 20261024 ZJH P2-a5：登记生效时**不撤**「尚未设定」标记——绑定是连线，连线归方案（随流程文件存下），不等于审过这份配方的参数值
TEST_CASE("D1-A1: 原先没有输入图键时撤销删键；登记生效时尚未设定标记照方案（连线归方案）") {
    Flow live;
    FlowNode cal; cal.strName = QStringLiteral("卡尺"); cal.strType = QStringLiteral("Caliper");
    cal.params.set(QStringLiteral("threshold"), 20.0);   // 老方案：没有 imageFrom
    cal.extra.insert(QStringLiteral("recipeUnset"), true);
    cal.extra.insert(QLatin1String(quartz::vision::kConnResetKey), true);   // 20261024 ZJH P2-a5：流程里这份连线是重置出来的
    live.nodes << cal;
    FlowCanvasModel m;
    m.load(live, registry());
    m.setLiveFlowProvider([&live] { return &live; });
    REQUIRE_FALSE(m.draftParam(QStringLiteral("卡尺"), QStringLiteral("imageFrom")).isValid());
    m.pushCommand(new SetImageInputCommand(m, QStringLiteral("卡尺"), QStringLiteral("预处理.image"), QVariant()));
    {
        const Flow merged = m.flowForApply(live);
        REQUIRE(merged.node(QStringLiteral("卡尺")));
        CHECK(merged.node(QStringLiteral("卡尺"))->params.value(QStringLiteral("imageFrom")).toString() == QStringLiteral("预处理.image"));
        CHECK(merged.node(QStringLiteral("卡尺"))->extra.value(QStringLiteral("recipeUnset")).toBool());   // 20261024 ZJH P2-a5：接线不撤
        CHECK_FALSE(merged.node(QStringLiteral("卡尺"))->extra.contains(QLatin1String(quartz::vision::kConnResetKey)));   // 20261024 ZJH 接了线：重置标记撤
    }
    m.undoStack()->undo();
    CHECK_FALSE(m.draftParam(QStringLiteral("卡尺"), QStringLiteral("imageFrom")).isValid());   // 删掉了，不是空串
    CHECK_FALSE(m.dirty());
    const Flow merged = m.flowForApply(live);
    REQUIRE(merged.node(QStringLiteral("卡尺")));
    CHECK_FALSE(merged.node(QStringLiteral("卡尺"))->params.contains(QStringLiteral("imageFrom")));
    CHECK(merged.node(QStringLiteral("卡尺"))->extra.value(QStringLiteral("recipeUnset")).toBool());   // 没登记：标记照方案
    CHECK(merged.node(QStringLiteral("卡尺"))->extra.value(QLatin1String(quartz::vision::kConnResetKey)).toBool());   // 20261024 ZJH 没接线：重置标记照方案
}

// 20260926 ZJH D1-R1：撤销登记按**方案名**——面板信号带方案名；草稿里新节点占了改走的旧名时，方案侧写那个旧名不能误伤新节点
TEST_CASE("D1-R1: 按方案名撤销登记——命中改过名的节点，不误伤占了旧名的新节点") {
    Flow live = b2LiveFlow();
    FlowCanvasModel m;
    m.load(live, registry());
    m.setLiveFlowProvider([&live] { return &live; });
    QString strErr;
    REQUIRE(m.renameNode(QStringLiteral("卡尺"), QStringLiteral("左卡尺"), &strErr));
    const QString strNew = m.addNode(QStringLiteral("Caliper"), QStringLiteral("卡尺"), 0, 0);   // 新节点占了旧名
    REQUIRE(strNew == QStringLiteral("卡尺"));
    m.pushCommand(new SetImageInputCommand(m, QStringLiteral("左卡尺"), QStringLiteral("预处理.image"), QStringLiteral("图像源.image")));
    m.pushCommand(new SetImageInputCommand(m, strNew, QStringLiteral("预处理.image"), QStringLiteral("图像源.image")));
    m.dropImagePendingLive(QStringLiteral("卡尺"));   // 面板改了方案里的「卡尺」（= 草稿里的左卡尺）
    CHECK_FALSE(m.imagePending(QStringLiteral("左卡尺")));
    CHECK(m.imagePending(strNew));                   // 新卡尺不是方案里那个节点：不碰
    CHECK(m.imageDropSeq(QStringLiteral("左卡尺")) == 1);
    CHECK(m.imageDropSeq(strNew) == 0);              // 计数按方案名，不串到新节点上

    // 方案里的「卡尺」在草稿里被删了，另一个方案节点「卡尺2」改名占了「卡尺」：设置窗口改的是方案里的卡尺（草稿里已删），
    // 不能撤掉草稿里现在叫「卡尺」的那个（它是方案里的卡尺2）
    Flow live2 = b2LiveFlow();
    FlowNode cal2; cal2.strName = QStringLiteral("卡尺2"); cal2.strType = QStringLiteral("Caliper");
    cal2.params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));
    live2.nodes << cal2;
    FlowCanvasModel m2;
    m2.load(live2, registry());
    m2.setLiveFlowProvider([&live2] { return &live2; });
    REQUIRE(m2.removeNode(QStringLiteral("卡尺")));
    REQUIRE(m2.renameNode(QStringLiteral("卡尺2"), QStringLiteral("卡尺"), &strErr));
    m2.pushCommand(new SetImageInputCommand(m2, QStringLiteral("卡尺"), QStringLiteral("预处理.image"), QStringLiteral("图像源.image")));
    m2.dropImagePendingLive(QStringLiteral("卡尺"));
    CHECK(m2.imagePending(QStringLiteral("卡尺")));   // 它是方案里的卡尺2：登记保留
    CHECK(mergedImage(m2, live2, QStringLiteral("卡尺")) == QStringLiteral("预处理.image"));
}

// 20260926 ZJH D1-R1：跨过一次应用的撤销改名——整份快照是装载时的旧草稿值，不能冲掉跨世代撤销刚写回并登记的输入图键
TEST_CASE("D1-R1: 应用之后连撤连线与改名，卡尺回到面板设的输入图") {
    Flow cur = b2LiveFlow();
    FlowCanvasModel m;
    m.load(cur, registry());
    m.setLiveFlowProvider([&cur] { return &cur; });
    cur.node(QStringLiteral("卡尺"))->params.set(QStringLiteral("imageFrom"), QStringLiteral("滤波.image"));   // 面板改的（草稿仍是 图像源.image）
    m.pushCommand(new RenameNodeCommand(m, QStringLiteral("判定"), QStringLiteral("总判定"), false, m.paramsSnapshot()));
    m.pushCommand(new SetImageInputCommand(m, QStringLiteral("卡尺"), QStringLiteral("预处理.image"), m.effectiveParam(QStringLiteral("卡尺"), QStringLiteral("imageFrom"))));
    cur = m.flowForApply(cur);   // 应用
    m.markApplied();
    REQUIRE(cur.node(QStringLiteral("卡尺"))->params.value(QStringLiteral("imageFrom")).toString() == QStringLiteral("预处理.image"));
    m.undoStack()->undo();   // 撤连线（跨世代）：写回 滤波.image 并登记
    m.undoStack()->undo();   // 撤改名（跨世代）：快照里 卡尺 是装载时的 图像源.image，登记着的不能被冲掉
    CHECK(m.flow().node(QStringLiteral("判定")) != nullptr);
    CHECK(mergedImage(m, cur, QStringLiteral("卡尺")) == QStringLiteral("滤波.image"));
    // 20260926 ZJH D1-R2：在新世代重做改名、再同世代撤销——快照要按这次重做之前重拍，不能还原第一世代那份
    m.undoStack()->redo();
    CHECK(m.flow().node(QStringLiteral("总判定")) != nullptr);
    m.undoStack()->undo();
    CHECK(mergedImage(m, cur, QStringLiteral("卡尺")) == QStringLiteral("滤波.image"));
}

// 20260926 ZJH D1-R1：跨过一次应用再撤销「改名后删中间节点（回绑）」——这条路径要用宏外传入的旧有效值（草稿名 前处理.image）；
// 在 redo 里现算会拿到擦过映射后的方案名 预处理.image（同世代的用例走的是原样还原，钉不住这一点）
TEST_CASE("D1-R1: 应用之后撤销删中间节点，下游读回改名后的上游") {
    Flow cur;
    FlowNode src; src.strName = QStringLiteral("图像源"); src.strType = QStringLiteral("ImageSource");
    FlowNode pre; pre.strName = QStringLiteral("预处理"); pre.strType = QStringLiteral("Preprocess");
    pre.params.set(QStringLiteral("imageFrom"), QStringLiteral("图像源.image"));
    FlowNode cal; cal.strName = QStringLiteral("卡尺"); cal.strType = QStringLiteral("Caliper");
    cal.params.set(QStringLiteral("imageFrom"), QStringLiteral("预处理.image"));
    cur.nodes << src << pre << cal;
    cur.edges << FlowEdge{QStringLiteral("图像源"), QStringLiteral("预处理")} << FlowEdge{QStringLiteral("预处理"), QStringLiteral("卡尺")};
    FlowCanvasModel m;
    m.load(cur, registry());
    m.setLiveFlowProvider([&cur] { return &cur; });
    QString strErr;
    REQUIRE(m.renameNode(QStringLiteral("预处理"), QStringLiteral("前处理"), &strErr));
    const QString strOld = m.imageInputOf(QStringLiteral("卡尺"));
    REQUIRE(strOld == QStringLiteral("前处理.image"));
    m.undoStack()->beginMacro(QStringLiteral("删除「前处理」"));
    m.pushCommand(new RemoveNodeCommand(m, QStringLiteral("前处理")));
    m.pushCommand(new SetImageInputCommand(m, QStringLiteral("卡尺"), QStringLiteral("图像源.image"), strOld));
    m.undoStack()->endMacro();
    cur = m.flowForApply(cur);   // 应用：方案里没有前处理了，卡尺读 图像源.image
    m.markApplied();
    m.undoStack()->undo();
    REQUIRE(m.flow().node(QStringLiteral("前处理")) != nullptr);   // 节点作为新节点回来
    CHECK(mergedImage(m, cur, QStringLiteral("卡尺")) == QStringLiteral("前处理.image"));
}

// 20260927 ZJH ②（补 B2 缺口，评审 wf_ea9bf06e-390 高危）：随仓库发的配方里吃图节点都没写 imageFrom，靠缺省「图像源.image」在跑。
// 把「图像源」改名之后，改名同步原先一个都改不到——应用后全体悬空，体检也会（如实地）报一片错。现在按有效值改写
namespace {
// 方案：图像源 → 卡尺，卡尺**没写** imageFrom（稀疏）
Flow sparseLive() {
    Flow f;
    FlowNode src; src.strName = QStringLiteral("图像源"); src.strType = QStringLiteral("ImageSource");
    FlowNode cal; cal.strName = QStringLiteral("卡尺"); cal.strType = QStringLiteral("Caliper");
    f.nodes << src << cal;
    f.edges << FlowEdge{QStringLiteral("图像源"), QStringLiteral("卡尺")};
    return f;
}
}   // namespace

TEST_CASE("② 改名按有效值改写：稀疏节点写成显式新键，撤销回到稀疏；应用合并也换到新名；改名后体检零错误") {
    Flow live = sparseLive();
    FlowCanvasModel m;
    m.load(live, registry());
    m.setLiveFlowProvider([&live] { return &live; });
    // 与画布同一走法（FlowCanvas 改名）：先拍参数快照、先做后记——撤销按快照整份还原
    const auto snapBefore = m.paramsSnapshot();
    QString strErr;
    REQUIRE(m.renameNode(QStringLiteral("图像源"), QStringLiteral("相机A"), &strErr));
    m.pushCommand(new RenameNodeCommand(m, QStringLiteral("图像源"), QStringLiteral("相机A"), true, snapBefore));
    REQUIRE(m.flow().node(QStringLiteral("卡尺")));
    CHECK(m.flow().node(QStringLiteral("卡尺"))->params.value(QStringLiteral("imageFrom")).toString() == QStringLiteral("相机A.image"));
    // 应用合并：卡尺是已有节点、参数取方案（稀疏），要按改名映射换到新名
    const Flow merged = m.flowForApply(live);
    REQUIRE(merged.node(QStringLiteral("卡尺")));
    CHECK(merged.node(QStringLiteral("卡尺"))->params.value(QStringLiteral("imageFrom")).toString() == QStringLiteral("相机A.image"));
    // 画布名空间体检：改名后不误报
    int nErrors = 0;
    for (const RefIssue& i : checkNodeRefs(m.effectiveFlow(), registry())) nErrors += i.level == RefIssueLevel::Error ? 1 : 0;
    CHECK(nErrors == 0);
    m.undoStack()->undo();
    CHECK_FALSE(m.flow().node(QStringLiteral("卡尺"))->params.contains(QStringLiteral("imageFrom")));   // 回到稀疏
    CHECK_FALSE(m.dirty());
}

TEST_CASE("② 待应用比较按有效值：草稿写成与缺省相同的输入图，不算与方案不同") {
    Flow live = sparseLive();   // 方案里卡尺没写 imageFrom，按缺省读 图像源.image
    FlowCanvasModel m;
    m.load(live, registry());
    m.setLiveFlowProvider([&live] { return &live; });
    m.pushCommand(new SetImageInputCommand(m, QStringLiteral("卡尺"), QStringLiteral("图像源.image")));
    CHECK_FALSE(m.pendingDiffersFromLive(live));   // 有效值一样：不必为此重建运行
    m.pushCommand(new SetImageInputCommand(m, QStringLiteral("卡尺"), QStringLiteral("别的.image")));
    CHECK(m.pendingDiffersFromLive(live));
}

TEST_CASE("② 复查 R1（C3/C10）：改名再手工改回原名（不是撤销），稀疏节点留下显式缺省键，草稿不算脏、不算结构改动") {
    Flow live = sparseLive();   // 卡尺没写 imageFrom
    FlowCanvasModel m;
    m.load(live, registry());
    m.setLiveFlowProvider([&live] { return &live; });
    QString strErr;
    REQUIRE(m.renameNode(QStringLiteral("图像源"), QStringLiteral("相机A"), &strErr));   // 卡尺写成显式「相机A.image」
    CHECK(m.dirty());
    REQUIRE(m.renameNode(QStringLiteral("相机A"), QStringLiteral("图像源"), &strErr));   // 手工改回：显式「图像源.image」= 规格缺省
    REQUIRE(m.flow().node(QStringLiteral("卡尺")));
    CHECK(m.flow().node(QStringLiteral("卡尺"))->params.value(QStringLiteral("imageFrom")).toString() == QStringLiteral("图像源.image"));
    // 与基线里「没写」运行语义完全相同：不脏、不算结构改动（原先两者都为真，点应用白白停线重建一次）
    CHECK_FALSE(m.dirty());
    CHECK_FALSE(m.structureDirty());
    // 反例：显式写成**非缺省**值仍然算改动
    m.pushCommand(new SetImageInputCommand(m, QStringLiteral("卡尺"), QStringLiteral("图像源.image2")));
    CHECK(m.structureDirty());
}

// ============================================================================
// 20261004 ZJH 用户 10-04「拖到节点图后直接可以编辑，删除应用到运行按钮」：画布每次编辑之后自动同步进方案
// ============================================================================

// 同步之前先问「这次同步的是哪一种」：只挪位置不记审计、不重建；结构变了才整份替换、运行要跟上
TEST_CASE("10-04 自动同步: syncKind——没变 / 只挪位置 / 结构变了 / 输入图绑定与方案不同") {
    Flow live = b2LiveFlow();   // 图像源 → 卡尺 → 判定
    FlowCanvasModel m;
    m.load(live, registry());
    CHECK(m.syncKind() == FlowCanvasModel::SyncKind::None);   // 没注入方案流程：只看草稿自己的脏
    m.setLiveFlowProvider([&live] { return &live; });
    CHECK(m.syncKind() == FlowCanvasModel::SyncKind::None);   // 刚装载：没有要同步的

    const FlowNode* pCal = m.flow().node(QStringLiteral("卡尺"));
    REQUIRE(pCal);
    m.moveNode(QStringLiteral("卡尺"), pCal->dPosX + 50, pCal->dPosY + 20);
    CHECK(m.syncKind() == FlowCanvasModel::SyncKind::Layout);   // 只挪位置
    m.markApplied();
    CHECK(m.syncKind() == FlowCanvasModel::SyncKind::None);

    const QString strJudge2 = m.addNode(QStringLiteral("Judge"), QStringLiteral("判定"), 0, 0);   // 加节点
    CHECK(m.syncKind() == FlowCanvasModel::SyncKind::Structure);
    m.moveNode(strJudge2, 400, 40);   // 结构变了的同时又挪了位置：仍按结构同步
    CHECK(m.syncKind() == FlowCanvasModel::SyncKind::Structure);
    live = m.flowForApply(live);      // 同步：方案 = 合并结果
    m.markApplied();
    CHECK(m.syncKind() == FlowCanvasModel::SyncKind::None);

    // 草稿 JSON 没变、但登记的输入图绑定与方案此刻的值不同（面板后来把方案改成了别的）：也要按结构同步，
    // 否则画布上连好的线不生效（D1-A1 那条「应用按钮不亮、应用了也不重建」）
    live.node(QStringLiteral("卡尺"))->params.set(QStringLiteral("imageFrom"), QStringLiteral("滤波.image"));
    m.pushCommand(new SetImageInputCommand(m, QStringLiteral("卡尺"), QStringLiteral("图像源.image"), QStringLiteral("滤波.image")));
    REQUIRE_FALSE(m.dirty());                    // 前提：草稿里的值本来就是 图像源.image，JSON 没变
    REQUIRE(m.pendingDiffersFromLive(live));     // 前提：登记的绑定与方案不同
    CHECK(m.syncKind() == FlowCanvasModel::SyncKind::Structure);
}

// 删节点命令原来拍的是**草稿里**那份参数——草稿是装载时的旧值，属性面板后来改的写在方案里。改了就自动同步之后
// 「删 → 同步（方案里删掉了）→ 撤销 → 同步（按草稿参数加回方案）」是常见路径，撤销回来的节点会丢掉面板改过的参数。
// 改成拍**有效参数**（方案里有它就取方案那份）
TEST_CASE("10-04 自动同步: 删节点拍有效参数——删掉并同步之后撤销，面板改过的参数不丢") {
    Flow live = b2LiveFlow();   // 卡尺.threshold = 20
    FlowCanvasModel m;
    m.load(live, registry());
    m.setLiveFlowProvider([&live] { return &live; });
    live.node(QStringLiteral("卡尺"))->params.set(QStringLiteral("threshold"), 55.0);   // 装载之后在属性面板改的（写进方案）

    m.pushCommand(new RemoveNodeCommand(m, QStringLiteral("卡尺")));   // 删
    live = m.flowForApply(live);                                         // 同步：方案里也没有卡尺了
    m.markApplied();
    REQUIRE_FALSE(live.node(QStringLiteral("卡尺")));

    m.undoStack()->undo();   // 撤销删除：卡尺回到草稿
    REQUIRE(m.flow().node(QStringLiteral("卡尺")));
    // 方案里已经没有它，下一次同步按草稿参数把它加回去——草稿里必须是删掉那一刻的有效值 55，不是装载时的 20
    CHECK(m.flow().node(QStringLiteral("卡尺"))->params.value(QStringLiteral("threshold")).toDouble() == doctest::Approx(55.0));
    const Flow merged = m.flowForApply(live);
    REQUIRE(merged.node(QStringLiteral("卡尺")));
    CHECK(merged.node(QStringLiteral("卡尺"))->params.value(QStringLiteral("threshold")).toDouble() == doctest::Approx(55.0));
}
