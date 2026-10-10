// 20261010 ZJH Q1-2 主干生成与位置工位增删（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §4、裁定 Q1-b / Q1-d）的规格用例。
//
// 压舱的三条：
//   ① 主干的结构逐个钉住——节点名、类型、连线、门的三个参数（op / source / allowNone）。门的写法错一个字，
//      动作门控就整段失效（条件插件认不出 op 时报配置错、source 写错时整支「不适用」），而跑起来只看得到「这一段没跑」；
//   ② 主干与拍照位置表的个数无关（一个拍照工步拍同一用途的全部位置，Q1-d），改表只换位置工位、不动主干结构，同名节点的参数保留；
//   ③ 位置工位的增删只动本装配工位拥有的（extra.assemblyOwner），别的工位一个字节不碰；出错时方案原样不动。
#include <doctest/doctest.h>
#include "AsmTrunk.h"      // 被测：generateTrunk / trunkMatches / trunkSteps / applyPositionTable
#include "AssemblyDef.h"   // 装配定义
#include "Solution.h"      // 方案（位置工位增删的作用对象）
#include <QJsonArray>
#include <QJsonDocument>
#include <QSet>
#include <string>

using namespace quartz::assembly;
using quartz::vision::Flow;
using quartz::vision::FlowEdge;
using quartz::vision::FlowNode;
using quartz::vision::Solution;
using quartz::vision::StationDef;

namespace {

// 20261010 ZJH 造一个拍照位置（位置工位名留空：applyPositionTable 按规则补）
AsmPosition pos(const QString& strName, const QString& strCam, AsmRole eRole, int nPoint) {
    AsmPosition p;         // 20261010 ZJH 新位置
    p.strName = strName;   // 20261010 ZJH 位置名
    p.strCamera = strCam;  // 20261010 ZJH 相机
    p.eRole = eRole;       // 20261010 ZJH 用途
    p.nPoint = nPoint;     // 20261010 ZJH 点号
    return p;              // 20261010 ZJH 返回
}

// 20261010 ZJH N 点、每点一台相机管目标与对象两个位置（N = 1 / 2 / 4 参数化用）
AssemblyDef defOfPoints(int nPoints) {
    AssemblyDef d;   // 20261010 ZJH 缺省其余字段
    for (int k = 1; k <= nPoints; ++k) {
        d.vecPositions.push_back(pos(QStringLiteral("目标%1").arg(k), QStringLiteral("相机%1").arg(k), AsmRole::Target, k));
        d.vecPositions.push_back(pos(QStringLiteral("对象%1").arg(k), QStringLiteral("相机%1").arg(k), AsmRole::Object, k));
    }
    return d;   // 20261010 ZJH 返回
}

// 20261010 ZJH 一个只有装配工位「装配1」与四台相机、外加一个不相干工位「检测A」的方案
Solution baseSolution() {
    Solution sol = Solution::makeEmpty(QStringLiteral("装配用例"));   // 20261010 ZJH 空方案
    for (int k = 1; k <= 4; ++k) sol.cameras.insert(QStringLiteral("相机%1").arg(k), QJsonObject());   // 20261010 ZJH 相机 1–4
    StationDef st;                                        // 20261010 ZJH 装配工位
    st.strName = QStringLiteral("装配1");
    st.trigger = quartz::vision::TriggerMode::Software;
    AssemblyDef d;                                        // 20261010 ZJH 空表的装配定义（个数 0：校验不过，但工位能先存在）
    storeAssemblyDef(&st, d);
    sol.stations.push_back(st);
    StationDef other;                                     // 20261010 ZJH 不相干的检测工位
    other.strName = QStringLiteral("检测A");
    other.lstCameras << QStringLiteral("相机1");
    sol.stations.push_back(other);
    return sol;   // 20261010 ZJH 返回
}

// 20261010 ZJH 连线集合「from→to」（比对用：顺序无关）
QSet<QString> edgeSet(const Flow& flow) {
    QSet<QString> set;   // 20261010 ZJH 结果
    for (const FlowEdge& e : flow.edges) set.insert(e.strFrom + QStringLiteral("→") + e.strTo);   // 20261010 ZJH 逐条
    return set;          // 20261010 ZJH 返回
}

// 20261010 ZJH 方案存成紧凑字节（「出错时方案原样不动」的比对口径）
QByteArray solBytes(const Solution& sol) {
    return QJsonDocument(sol.toJson()).toJson(QJsonDocument::Compact);   // 20261010 ZJH 紧凑
}

}   // namespace

TEST_CASE("Q1-2 主干: 引导贴装 11 个节点按顺序、类型对，全部带主干标记与阶段号") {
    const Flow flow = generateTrunk(defOfPoints(2), nullptr);
    const QStringList lstNames = {trunk::kAction, trunk::kGateTarget, trunk::kCapTarget, trunk::kGateObject, trunk::kCapObject,
                                  trunk::kGateCompute, trunk::kSolve, trunk::kGateLoop, trunk::kLoop, trunk::kGateRecheck, trunk::kRecheck};
    const QStringList lstTypes = {kTypeAction, kTypeCondition, kTypeCapture, kTypeCondition, kTypeCapture,
                                  kTypeCondition, kTypeSolve, kTypeCondition, kTypeLoop, kTypeCondition, kTypeRecheck};
    REQUIRE(flow.nodes.size() == lstNames.size());
    for (int i = 0; i < lstNames.size(); ++i) {
        INFO("第 ", i, " 个节点：", flow.nodes.at(i).strName.toStdString());
        CHECK(flow.nodes.at(i).strName == lstNames.at(i));
        CHECK(flow.nodes.at(i).strType == lstTypes.at(i));
        CHECK(flow.nodes.at(i).extra.value(QStringLiteral("asmTrunk")).toBool());
        CHECK(flow.nodes.at(i).extra.contains(QStringLiteral("asmStage")));
    }
    CHECK(flow.node(trunk::kCapTarget)->extra.value(QStringLiteral("asmStage")).toInt() == 2);
    CHECK(flow.node(trunk::kLoop)->extra.value(QStringLiteral("asmStage")).toInt() == 3);
    CHECK(flow.node(trunk::kRecheck)->extra.value(QStringLiteral("asmStage")).toInt() == 4);
    QString strErr;
    CHECK(Flow::topoOrder(flow, &strErr) == lstNames);   // 20261010 ZJH 拓扑序就是这个顺序（门的第二个前驱只为排顺序）
}

TEST_CASE("Q1-2 主干: 连线——每个门的前驱 = {动作, 上一段最后一个工步}，门后接本段工步") {
    const Flow flow = generateTrunk(defOfPoints(2), nullptr);
    const QSet<QString> setExpected = {
        QStringLiteral("动作→门·拍目标"), QStringLiteral("门·拍目标→拍照定位·目标"),
        QStringLiteral("动作→门·拍对象"), QStringLiteral("拍照定位·目标→门·拍对象"), QStringLiteral("门·拍对象→拍照定位·对象"),
        QStringLiteral("动作→门·计算"), QStringLiteral("拍照定位·对象→门·计算"), QStringLiteral("门·计算→对位计算"),
        QStringLiteral("动作→门·闭环"), QStringLiteral("对位计算→门·闭环"), QStringLiteral("门·闭环→闭环对位"),
        QStringLiteral("动作→门·复检"), QStringLiteral("闭环对位→门·复检"), QStringLiteral("门·复检→复检")};
    CHECK(edgeSet(flow) == setExpected);
    CHECK(flow.edges.size() == setExpected.size());   // 20261010 ZJH 没有重复边
}

TEST_CASE("Q1-2 主干: 门的参数逐个钉住——isTrue、动作.doXxx、allowNone（同一条件源只有一个门，不能判落空）") {
    const Flow flow = generateTrunk(defOfPoints(2), nullptr);
    const QList<QPair<QString, QString>> lstGates = {{trunk::kGateTarget, QStringLiteral("动作.doTarget")},
                                                     {trunk::kGateObject, QStringLiteral("动作.doObject")},
                                                     {trunk::kGateCompute, QStringLiteral("动作.doCompute")},
                                                     {trunk::kGateLoop, QStringLiteral("动作.doLoop")},
                                                     {trunk::kGateRecheck, QStringLiteral("动作.doRecheck")}};
    for (const auto& g : lstGates) {
        const FlowNode* pNode = flow.node(g.first);
        REQUIRE(pNode != nullptr);
        INFO(g.first.toStdString());
        CHECK(pNode->params.value(QStringLiteral("op")).toString() == QStringLiteral("isTrue"));
        CHECK(pNode->params.value(QStringLiteral("source")).toString() == g.second);
        CHECK(pNode->params.value(QStringLiteral("allowNone")).toBool());
    }
    // 20261010 ZJH 两个拍照工步的用途写死在参数里
    CHECK(flow.node(trunk::kCapTarget)->params.value(QStringLiteral("role")).toInt() == static_cast<int>(AsmRole::Target));
    CHECK(flow.node(trunk::kCapObject)->params.value(QStringLiteral("role")).toInt() == static_cast<int>(AsmRole::Object));
}

TEST_CASE("Q1-2 主干: 五段与动作的对应——拍目标段跑于拍目标 / 全流程，复检段跑于复检 / 全流程，动作 0 哪段都不跑") {
    using S = AsmSection;
    // 20261010 ZJH 期望表：行 = 动作 0..5，列 = 段 拍目标 / 拍对象 / 计算 / 闭环 / 复检
    const bool arrExpect[6][5] = {{false, false, false, false, false},   // 无
                                  {true, false, false, false, false},    // 拍目标
                                  {false, true, false, false, false},    // 拍对象
                                  {false, false, true, false, false},    // 计算
                                  {false, false, false, false, true},    // 复检
                                  {true, false, false, true, true}};     // 全流程
    const S arrSec[5] = {S::Target, S::Object, S::Compute, S::Loop, S::Recheck};
    for (int a = 0; a <= 5; ++a) {
        for (int s = 0; s < 5; ++s) {
            INFO("动作 ", a, " 段 ", s);
            CHECK(sectionRuns(arrSec[s], static_cast<AsmAction>(a)) == arrExpect[a][s]);
        }
    }
    // 20261010 ZJH 阶段板据此排卡片：动作是头（阶段 0）、三个引导工步在阶段 2、闭环在 3、复检在 4
    const QVector<AsmTrunkStep> vecSteps = trunkSteps(defOfPoints(1));
    REQUIRE(vecSteps.size() == 11);
    CHECK(vecSteps.at(0).nStage == 0);
    CHECK(vecSteps.at(2).strNode == trunk::kCapTarget);
    CHECK(vecSteps.at(2).nStage == 2);
    CHECK_FALSE(vecSteps.at(2).bGate);
    CHECK(vecSteps.at(1).bGate);
    CHECK(vecSteps.at(8).strNode == trunk::kLoop);
    CHECK(vecSteps.at(8).nStage == 3);
    CHECK(vecSteps.at(10).nStage == 4);
    CHECK(vecSteps.at(10).vecActions == QVector<AsmAction>{AsmAction::Recheck, AsmAction::Full});
}

TEST_CASE("Q1-2 主干: 结构与点数无关——N = 1 / 2 / 4 生成同一套节点与连线") {
    const Flow f1 = generateTrunk(defOfPoints(1), nullptr);
    for (int n : {2, 4}) {
        const Flow fn = generateTrunk(defOfPoints(n), nullptr);
        CHECK(QJsonDocument(fn.toJson()).toJson() == QJsonDocument(f1.toJson()).toJson());
    }
}

TEST_CASE("Q1-2 主干: 重生成时同名节点的参数、位置、启用状态都保留，结构恢复成生成的样子") {
    Flow old = generateTrunk(defOfPoints(2), nullptr);
    old.node(trunk::kLoop)->params.set(QStringLiteral("maxTimes"), 9);   // 20261010 ZJH 现场改过的参数
    old.node(trunk::kRecheck)->dPosX = 777.0;                          // 20261010 ZJH 挪过的位置
    old.node(trunk::kRecheck)->bEnabled = false;                       // 20261010 ZJH 停用过
    old.edges.removeLast();                                            // 20261010 ZJH 结构被人改坏（删了一条边）
    const Flow regen = generateTrunk(defOfPoints(4), &old);
    CHECK(regen.node(trunk::kLoop)->params.value(QStringLiteral("maxTimes")).toInt() == 9);
    CHECK(regen.node(trunk::kRecheck)->dPosX == doctest::Approx(777.0));
    CHECK_FALSE(regen.node(trunk::kRecheck)->bEnabled);
    CHECK(edgeSet(regen) == edgeSet(generateTrunk(defOfPoints(4), nullptr)));   // 20261010 ZJH 边恢复
    // 20261010 ZJH 门的参数永远按生成的写（不保留旧值：那是门控的命根子）
    Flow oldGate = generateTrunk(defOfPoints(2), nullptr);
    oldGate.node(trunk::kGateTarget)->params.set(QStringLiteral("source"), QStringLiteral("动作.action"));
    const Flow regen2 = generateTrunk(defOfPoints(2), &oldGate);
    CHECK(regen2.node(trunk::kGateTarget)->params.value(QStringLiteral("source")).toString() == QStringLiteral("动作.doTarget"));
}

TEST_CASE("Q1-2 主干: 结构校验——生成的通过；少节点、多节点、改类型、多连线、门参数被改都点名") {
    const AssemblyDef d = defOfPoints(2);
    QString strWhy;
    CHECK(trunkMatches(generateTrunk(d, nullptr), d, &strWhy));
    Flow f = generateTrunk(d, nullptr);
    f.nodes.removeAt(6);   // 20261010 ZJH 删掉对位计算
    CHECK_FALSE(trunkMatches(f, d, &strWhy));
    CHECK(strWhy.contains(trunk::kSolve));
    f = generateTrunk(d, nullptr);
    FlowNode extraNode;   // 20261010 ZJH 多出一个节点
    extraNode.strName = QStringLiteral("多出来的");
    extraNode.strType = QStringLiteral("Judge");
    f.nodes.push_back(extraNode);
    CHECK_FALSE(trunkMatches(f, d, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("多出来的")));
    f = generateTrunk(d, nullptr);
    f.node(trunk::kRecheck)->strType = QStringLiteral("Judge");
    CHECK_FALSE(trunkMatches(f, d, &strWhy));
    CHECK(strWhy.contains(trunk::kRecheck));
    f = generateTrunk(d, nullptr);
    f.edges.push_back(FlowEdge{trunk::kAction, trunk::kRecheck});
    CHECK_FALSE(trunkMatches(f, d, &strWhy));
    f = generateTrunk(d, nullptr);
    f.node(trunk::kGateLoop)->params.set(QStringLiteral("allowNone"), false);
    CHECK_FALSE(trunkMatches(f, d, &strWhy));
    CHECK(strWhy.contains(trunk::kGateLoop));
    // 20261010 ZJH 参数值改了（非门、非用途）不算结构不一致：那是现场调的
    f = generateTrunk(d, nullptr);
    f.node(trunk::kLoop)->params.set(QStringLiteral("maxTimes"), 3);
    CHECK(trunkMatches(f, d, &strWhy));
}

TEST_CASE("Q1-2 位置工位: 空表 → 两点四位置（一台相机管两个位置）——补出四个位置工位，软触发、相机对、流程是图像源 → Mark") {
    Solution sol = baseSolution();
    AssemblyDef d;
    d.vecPositions = {pos(QStringLiteral("位置1"), QStringLiteral("相机1"), AsmRole::Target, 1),
                      pos(QStringLiteral("位置2"), QStringLiteral("相机2"), AsmRole::Target, 2),
                      pos(QStringLiteral("位置3"), QStringLiteral("相机1"), AsmRole::Object, 1),
                      pos(QStringLiteral("位置4"), QStringLiteral("相机2"), AsmRole::Object, 2)};
    AsmTableChange chg;
    QString strErr;
    REQUIRE_MESSAGE(applyPositionTable(&sol, QStringLiteral("装配1"), d, &chg, &strErr), strErr.toStdString());
    CHECK(chg.lstAdded.size() == 4);
    CHECK(chg.lstRemoved.isEmpty());
    CHECK(sol.isDirty());
    const StationDef* pP3 = sol.station(QStringLiteral("装配1·位置3"));
    REQUIRE(pP3 != nullptr);
    CHECK(pP3->trigger == quartz::vision::TriggerMode::Software);
    CHECK(pP3->lstCameras == QStringList{QStringLiteral("相机1")});
    CHECK(pP3->extra.value(QStringLiteral("assemblyOwner")).toString() == QStringLiteral("装配1"));
    REQUIRE(pP3->flow.nodes.size() == 2);
    CHECK(pP3->flow.nodes.at(0).strType == QStringLiteral("ImageSource"));
    CHECK(pP3->flow.nodes.at(1).strName == QStringLiteral("Mark"));
    CHECK(pP3->flow.nodes.at(1).strType == QStringLiteral("BvRoughLocate"));
    REQUIRE(pP3->flow.edges.size() == 1);
    // 20261010 ZJH 装配工位：定义写回（位置工位名已补）、主干生成
    const StationDef* pAsm = sol.station(QStringLiteral("装配1"));
    REQUIRE(pAsm != nullptr);
    AssemblyDef dBack;
    REQUIRE(assemblyDefOf(*pAsm, &dBack, &strErr));
    REQUIRE(dBack.vecPositions.size() == 4);
    CHECK(dBack.vecPositions.at(2).strStation == QStringLiteral("装配1·位置3"));
    CHECK(trunkMatches(pAsm->flow, dBack, &strErr));
    CHECK(pAsm->lstCameras.isEmpty());   // 20261010 ZJH 装配工位自己不带相机
}

TEST_CASE("Q1-2 位置工位: 4 → 2 个位置只删本装配工位拥有的，保留的位置工位流程参数不动、换相机跟着改，别的工位一字不碰") {
    Solution sol = baseSolution();
    AssemblyDef d = defOfPoints(2);   // 20261010 ZJH 目标1 / 对象1（相机1）、目标2 / 对象2（相机2）
    QString strErr;
    REQUIRE(applyPositionTable(&sol, QStringLiteral("装配1"), d, nullptr, &strErr));
    // 20261010 ZJH 现场在「对象1」的位置工位里调过 Mark 参数
    sol.station(QStringLiteral("装配1·对象1"))->flow.nodes[1].params.set(QStringLiteral("acceptScore"), 0.77);
    const QByteArray otherBefore = QJsonDocument(sol.station(QStringLiteral("检测A"))->toJson()).toJson();
    AssemblyDef d2 = defOfPoints(1);
    d2.vecPositions[1].strCamera = QStringLiteral("相机3");   // 20261010 ZJH 对象1 换到相机3
    AsmTableChange chg;
    REQUIRE_MESSAGE(applyPositionTable(&sol, QStringLiteral("装配1"), d2, &chg, &strErr), strErr.toStdString());
    CHECK(chg.lstRemoved.size() == 2);
    CHECK(chg.lstKept.size() == 2);
    CHECK(sol.station(QStringLiteral("装配1·目标2")) == nullptr);
    CHECK(sol.station(QStringLiteral("装配1·对象2")) == nullptr);
    const StationDef* pObj1 = sol.station(QStringLiteral("装配1·对象1"));
    REQUIRE(pObj1 != nullptr);
    CHECK(pObj1->flow.nodes.at(1).params.value(QStringLiteral("acceptScore")).toDouble() == doctest::Approx(0.77));
    CHECK(pObj1->lstCameras == QStringList{QStringLiteral("相机3")});
    CHECK(QJsonDocument(sol.station(QStringLiteral("检测A"))->toJson()).toJson() == otherBefore);
}

TEST_CASE("Q1-2 位置工位: 出错时方案原样不动——相机不在方案里、定义不合法、位置工位名撞别的工位、不是装配工位") {
    Solution sol = baseSolution();
    const QByteArray before = solBytes(sol);
    QString strErr;
    AssemblyDef d = defOfPoints(1);
    d.vecPositions[0].strCamera = QStringLiteral("相机9");
    CHECK_FALSE(applyPositionTable(&sol, QStringLiteral("装配1"), d, nullptr, &strErr));
    CHECK(strErr.contains(QStringLiteral("相机9")));
    CHECK(solBytes(sol) == before);
    d = defOfPoints(1);
    d.vecPositions[1].nPoint = 2;   // 20261010 ZJH 点 1 缺对象、点 2 缺目标
    CHECK_FALSE(applyPositionTable(&sol, QStringLiteral("装配1"), d, nullptr, &strErr));
    CHECK(solBytes(sol) == before);
    d = defOfPoints(1);
    d.vecPositions[0].strStation = QStringLiteral("检测A");   // 20261010 ZJH 指到一个不属于本装配工位的已有工位
    CHECK_FALSE(applyPositionTable(&sol, QStringLiteral("装配1"), d, nullptr, &strErr));
    CHECK(strErr.contains(QStringLiteral("检测A")));
    CHECK(solBytes(sol) == before);
    CHECK_FALSE(applyPositionTable(&sol, QStringLiteral("检测A"), defOfPoints(1), nullptr, &strErr));
    CHECK_FALSE(applyPositionTable(&sol, QStringLiteral("没有这个"), defOfPoints(1), nullptr, &strErr));
    CHECK(solBytes(sol) == before);
}
