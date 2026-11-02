// 20261010 ZJH Q1-2 主干生成与位置工位增删（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §4、裁定 Q1-b / Q1-d）的规格用例。
//
// 压舱的三条：
//   ① 主干的结构逐个钉住——节点名、类型、连线、门的三个参数（op / source / allowNone）。门的写法错一个字，
//      动作门控就整段失效（条件插件认不出 op 时报配置错、source 写错时整支「不适用」），而跑起来只看得到「这一段没跑」；
//   ② 主干与拍照位置表的个数无关（一个拍照工步拍同一用途的全部位置，Q1-d），改表只换位置工位、不动主干结构，同名节点的参数保留；
//   ③ 位置工位的增删只动本装配工位拥有的（extra.assemblyOwner），别的工位一个字节不碰；出错时方案原样不动。
#include <doctest/doctest.h>
#include "AsmTrunk.h"      // 被测：generateTrunk / trunkMatches / trunkSteps / applyPositionTable
#include "AsmRuntime.h"    // 20261010 ZJH 评审 C2：AsmRuntimeDirectory（注册内置工具要它）
#include "AsmToolRegistry.h"   // 20261010 ZJH 评审 C2：注册表要有主干工步的参数规格（setParam 按它校验）
#include "AssemblyDef.h"   // 装配定义
#include "PluginHost.h"    // 20261010 ZJH 评审 C2：条件插件（门的参数规格）
#include <QCoreApplication>
#include "Logger.h"        // 20261010 ZJH Q1-14：审计行收进内存（改拍照位置表要记审计）
#include "Solution.h"      // 方案（位置工位增删的作用对象）
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMutex>
#include <QSet>
#include <QUuid>
#include <memory>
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

// 20261010 ZJH Q1-14：把日志接到内存里收审计行（同 TestBvTemplateEdit 的 BvAuditCapture；结束时复位日志单例并删目录）
struct AsmAuditCapture {
    struct MemorySink : quartz::foundation::ILogSink {   // 20261010 ZJH 写线程送来的行收进列表
        void write(const quartz::foundation::LogEntry&, const QString& strLine) override { QMutexLocker l(&mutex); lines.append(strLine); }
        QStringList snapshot() const { QMutexLocker l(&mutex); return lines; }   // 20261010 ZJH 拷一份
        mutable QMutex mutex;   // 20261010 ZJH 护 lines
        QStringList lines;      // 20261010 ZJH 收到的行
    };
    AsmAuditCapture() : strDir(QDir::tempPath() + QStringLiteral("/quartz_asmtrunk_log_") + QUuid::createUuid().toString(QUuid::WithoutBraces)) {
        QDir().mkpath(strDir);                                        // 20261010 ZJH 日志目录
        quartz::foundation::Logger::instance().resetForTests();       // 20261010 ZJH 从干净的单例起
        pMem = std::make_shared<MemorySink>();                        // 20261010 ZJH 收集器
        quartz::foundation::Logger::instance().addSink(pMem);         // 20261010 ZJH 接上
        quartz::foundation::LoggerConfig c;                           // 20261010 ZJH 配置
        c.strDir = strDir;                                            // 20261010 ZJH 写临时目录（不碰真 audit.log）
        REQUIRE(quartz::foundation::Logger::instance().start(c));     // 20261010 ZJH 启动
    }
    ~AsmAuditCapture() {
        quartz::foundation::Logger::instance().resetForTests();       // 20261010 ZJH 复位
        QDir(strDir).removeRecursively();                             // 20261010 ZJH 删目录
    }
    // 20261010 ZJH 收到的审计行里含 strKey 的那些
    QStringList auditLines(const QString& strKey) {
        REQUIRE(quartz::foundation::Logger::instance().flush());      // 20261010 ZJH 等写线程排空
        QStringList lst;                                              // 20261010 ZJH 输出
        for (const QString& s : pMem->snapshot()) {
            if (s.contains(QStringLiteral("audit")) && s.contains(strKey)) lst << s;   // 20261010 ZJH 审计行且含关键字
        }
        return lst;                                                   // 20261010 ZJH 交回
    }
    QString strDir;                       // 20261010 ZJH 日志目录
    std::shared_ptr<MemorySink> pMem;     // 20261010 ZJH 收集器
};

}   // namespace

TEST_CASE("Q1-14 改拍照位置表记一条审计「拍照位置表」：改前、改后两份表都在（位置名、相机、用途、点号）；没改成不记") {
    AsmAuditCapture cap;
    Solution sol = baseSolution();
    QString strErr;
    REQUIRE_MESSAGE(applyPositionTable(&sol, QStringLiteral("装配1"), defOfPoints(1), nullptr, &strErr), strErr.toStdString());
    AssemblyDef d2 = defOfPoints(1);
    d2.vecPositions[1].strCamera = QStringLiteral("相机3");   // 20261010 ZJH 对象1 换到相机3
    REQUIRE_MESSAGE(applyPositionTable(&sol, QStringLiteral("装配1"), d2, nullptr, &strErr), strErr.toStdString());
    QStringList lst = cap.auditLines(QStringLiteral("拍照位置表"));
    REQUIRE(lst.size() == 2);   // 20261010 ZJH 改了两次，各一条
    const QString& strLast = lst.last();
    INFO(strLast.toStdString());
    CHECK(strLast.contains(QStringLiteral("装配1")));
    CHECK(strLast.contains(QStringLiteral("对象1")));
    CHECK(strLast.contains(QStringLiteral("相机1")));   // 20261010 ZJH 改前
    CHECK(strLast.contains(QStringLiteral("相机3")));   // 20261010 ZJH 改后
    CHECK(strLast.contains(QStringLiteral("目标")));
    // 20261010 ZJH 没改成（相机不在方案里）：不记
    AssemblyDef bad = defOfPoints(1);
    bad.vecPositions[0].strCamera = QStringLiteral("相机9");
    CHECK_FALSE(applyPositionTable(&sol, QStringLiteral("装配1"), bad, nullptr, &strErr));
    CHECK(cap.auditLines(QStringLiteral("拍照位置表")).size() == 2);
}

TEST_CASE("Q1-2 主干: 引导贴装 19 个节点按顺序、类型对（Q2a-T3 计算段五个工步、Q2a-T5 标定段三个），全部带主干标记与阶段号") {
    const Flow flow = generateTrunk(defOfPoints(2), nullptr);
    const QStringList lstNames = {trunk::kAction, trunk::kGateTarget, trunk::kCapTarget, trunk::kGateObject, trunk::kCapObject,
                                  trunk::kGateCompute, trunk::kPixelToWorld, trunk::kCompensate, trunk::kAlignSolve, trunk::kJudge, trunk::kMotionOut, trunk::kGateLoop, trunk::kLoop, trunk::kGateRecheck, trunk::kRecheck,
                                  trunk::kGateCalib, trunk::kCalibWalk, trunk::kCalibSolve, trunk::kCalibSave};   // 20261011 ZJH Q2a-T5 标定段
    const QStringList lstTypes = {kTypeAction, kTypeCondition, kTypeCapture, kTypeCondition, kTypeCapture,
                                  kTypeCondition, kTypePixelToWorld, kTypeCompensate, kTypeAlignSolve, kTypeJudge, kTypeMotionOut, kTypeCondition, kTypeLoop, kTypeCondition, kTypeRecheck,
                                  kTypeCondition, kTypeCalibWalk, kTypeCalibSolve, kTypeCalibSave};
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
    CHECK(flow.node(trunk::kCalibWalk)->extra.value(QStringLiteral("asmStage")).toInt() == 5);   // 20261011 ZJH Q2a-T5 标定列
    QString strErr;
    CHECK(Flow::topoOrder(flow, &strErr) == lstNames);   // 20261010 ZJH 拓扑序就是这个顺序（门的第二个前驱只为排顺序）
}

TEST_CASE("Q1-2 主干: 连线——每个门的前驱 = {动作, 上一段最后一个工步}，门后接本段工步") {
    const Flow flow = generateTrunk(defOfPoints(2), nullptr);
    const QSet<QString> setExpected = {
        QStringLiteral("动作→门·拍目标"), QStringLiteral("门·拍目标→拍照定位·目标"),
        QStringLiteral("动作→门·拍对象"), QStringLiteral("拍照定位·目标→门·拍对象"), QStringLiteral("门·拍对象→拍照定位·对象"),
        QStringLiteral("动作→门·计算"), QStringLiteral("拍照定位·对象→门·计算"),
        // 20261011 ZJH Q2a-T3 计算段五个工步串成一条链
        QStringLiteral("门·计算→像素转世界"), QStringLiteral("像素转世界→补偿"), QStringLiteral("补偿→对位求解"),
        QStringLiteral("对位求解→超限与精度判定"), QStringLiteral("超限与精度判定→运动输出"),
        QStringLiteral("动作→门·闭环"), QStringLiteral("运动输出→门·闭环"), QStringLiteral("门·闭环→闭环对位"),
        QStringLiteral("动作→门·复检"), QStringLiteral("闭环对位→门·复检"), QStringLiteral("门·复检→复检"),
        // 20261011 ZJH Q2a-T5 标定段：门接在复检之后（只排顺序），三个工步串成一条链
        QStringLiteral("动作→门·标定"), QStringLiteral("复检→门·标定"), QStringLiteral("门·标定→标定走位"),
        QStringLiteral("标定走位→标定求解"), QStringLiteral("标定求解→存标定")};
    CHECK(edgeSet(flow) == setExpected);
    CHECK(flow.edges.size() == setExpected.size());   // 20261010 ZJH 没有重复边
}

TEST_CASE("Q1-2 主干: 门的参数逐个钉住——isTrue、动作.doXxx、allowNone（同一条件源只有一个门，不能判落空）") {
    const Flow flow = generateTrunk(defOfPoints(2), nullptr);
    const QList<QPair<QString, QString>> lstGates = {{trunk::kGateTarget, QStringLiteral("动作.doTarget")},
                                                     {trunk::kGateObject, QStringLiteral("动作.doObject")},
                                                     {trunk::kGateCompute, QStringLiteral("动作.doCompute")},
                                                     {trunk::kGateLoop, QStringLiteral("动作.doLoop")},
                                                     {trunk::kGateRecheck, QStringLiteral("动作.doRecheck")},
                                                     {trunk::kGateCalib, QStringLiteral("动作.doCalib")}};   // 20261011 ZJH Q2a-T5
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

TEST_CASE("Q1-2 主干: 七段与动作的对应——拍目标段跑于拍目标 / 全流程，复检段跑于复检 / 全流程，标定段只跑于标定，拾取段只跑于拾取示教 / 拾取，动作 0 哪段都不跑") {
    using S = AsmSection;
    // 20261010 ZJH 期望表：行 = 动作 0..8，列 = 段 拍目标 / 拍对象 / 计算 / 闭环 / 复检 / 标定 / 拾取（20261011 ZJH Q2a-T5 加标定；20261013 ZJH Q9c-T3 加拾取）
    const bool arrExpect[9][7] = {{false, false, false, false, false, false, false},   // 无
                                  {true, false, false, false, false, false, false},    // 拍目标
                                  {false, true, false, false, false, false, false},    // 拍对象
                                  {false, false, true, false, false, false, false},    // 计算
                                  {false, false, false, false, true, false, false},    // 复检
                                  {true, false, false, true, true, false, false},      // 全流程
                                  {false, false, false, false, false, true, false},    // 标定
                                  {false, false, false, false, false, false, true},    // 拾取示教
                                  {false, false, false, false, false, false, true}};   // 拾取
    const S arrSec[7] = {S::Target, S::Object, S::Compute, S::Loop, S::Recheck, S::Calib, S::Pick};
    for (int a = 0; a <= kAsmMaxAction; ++a) {
        for (int s = 0; s < 7; ++s) {
            INFO("动作 ", a, " 段 ", s);
            CHECK(sectionRuns(arrSec[s], static_cast<AsmAction>(a)) == arrExpect[a][s]);
        }
    }
    // 20261010 ZJH 阶段板据此排卡片：动作是头（阶段 0）、引导工步在阶段 2、闭环在 3、复检在 4（20261011 ZJH Q2a-T3 计算段五个工步）
    const QVector<AsmTrunkStep> vecSteps = trunkSteps(defOfPoints(1));
    REQUIRE(vecSteps.size() == 19);
    CHECK(vecSteps.at(0).nStage == 0);
    CHECK(vecSteps.at(2).strNode == trunk::kCapTarget);
    CHECK(vecSteps.at(2).nStage == 2);
    CHECK_FALSE(vecSteps.at(2).bGate);
    CHECK(vecSteps.at(1).bGate);
    for (int i = 6; i <= 10; ++i) {   // 20261011 ZJH 计算段五个工步：阶段 2、只跑在「计算」
        CHECK(vecSteps.at(i).nStage == 2);
        CHECK(vecSteps.at(i).vecActions == QVector<AsmAction>{AsmAction::Compute});
    }
    CHECK(vecSteps.at(12).strNode == trunk::kLoop);
    CHECK(vecSteps.at(12).nStage == 3);
    CHECK(vecSteps.at(14).nStage == 4);
    CHECK(vecSteps.at(14).vecActions == QVector<AsmAction>{AsmAction::Recheck, AsmAction::Full});
    // 20261011 ZJH Q2a-T5 标定段：门 + 三个工步，阶段 5（阶段板的「标定」列）、只跑在「标定」
    CHECK(vecSteps.at(15).strNode == trunk::kGateCalib);
    CHECK(vecSteps.at(15).bGate);
    for (int i = 16; i <= 18; ++i) {
        CHECK(vecSteps.at(i).nStage == 5);
        CHECK(vecSteps.at(i).vecActions == QVector<AsmAction>{AsmAction::Calibrate});
    }
    CHECK(vecSteps.at(0).vecActions.size() == kAsmMaxAction);   // 20261011 ZJH 头节点跑在全部动作里（20261013 ZJH Q9c-T3 八个）
}

TEST_CASE("Q1-2 主干: 结构与点数无关——N = 1 / 2 / 4 生成同一套节点与连线") {
    const Flow f1 = generateTrunk(defOfPoints(1), nullptr);
    for (int n : {2, 4}) {
        const Flow fn = generateTrunk(defOfPoints(n), nullptr);
        CHECK(QJsonDocument(fn.toJson()).toJson() == QJsonDocument(f1.toJson()).toJson());
    }
}

TEST_CASE("Q1-2 主干: 重生成时同名节点的参数、位置都保留（启用状态不保留：主干工步一律启用，评审 C2），结构恢复成生成的样子") {
    Flow old = generateTrunk(defOfPoints(2), nullptr);
    old.node(trunk::kLoop)->params.set(QStringLiteral("maxTimes"), 9);   // 20261010 ZJH 现场改过的参数
    old.node(trunk::kRecheck)->dPosX = 777.0;                          // 20261010 ZJH 挪过的位置
    old.node(trunk::kRecheck)->bEnabled = false;                       // 20261010 ZJH 停用过
    old.edges.removeLast();                                            // 20261010 ZJH 结构被人改坏（删了一条边）
    const Flow regen = generateTrunk(defOfPoints(4), &old);
    CHECK(regen.node(trunk::kLoop)->params.value(QStringLiteral("maxTimes")).toInt() == 9);
    CHECK(regen.node(trunk::kRecheck)->dPosX == doctest::Approx(777.0));
    CHECK(regen.node(trunk::kRecheck)->bEnabled);   // 20261010 ZJH 评审 C2：停用的主干工步 = 该跑的不跑、中枢照回 OK，重生成一律启用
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
    f.nodes.removeAt(6);   // 20261010 ZJH 删掉计算段第一个工步（20261011 ZJH Q2a-T3：像素转世界）
    CHECK_FALSE(trunkMatches(f, d, &strWhy));
    CHECK(strWhy.contains(trunk::kPixelToWorld));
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
    CHECK(pP3->flow.nodes.at(1).strType == QStringLiteral("ShapeMatch"));   // 20261102 ZJH 第 3 刀：Mark 模板是形状匹配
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
    sol.station(QStringLiteral("装配1·对象1"))->flow.nodes[1].params.set(QStringLiteral("minScore"), 0.77);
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
    CHECK(pObj1->flow.nodes.at(1).params.value(QStringLiteral("minScore")).toDouble() == doctest::Approx(0.77));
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

TEST_CASE("Q1 评审 C2 主干的门整体、拍照的用途锁死：Solution::setParam / setParams 拒改并说锁定；拍照超时照改；存盘读回照样锁") {
    quartz::vision::ToolRegistry reg;   // 20261010 ZJH 条件插件 + 主干内置工具（setParam 按参数规格校验）
    quartz::vision::PluginHost host;
    host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), reg);
    QString strErr;
    REQUIRE(registerAssemblyTools(reg, std::make_shared<AsmRuntimeDirectory>(), &strErr));
    Solution sol = baseSolution();
    REQUIRE_MESSAGE(applyPositionTable(&sol, QStringLiteral("装配1"), defOfPoints(1), nullptr, &strErr), strErr.toStdString());
    CHECK_FALSE(sol.setParam(QStringLiteral("装配1"), trunk::kGateCompute, QStringLiteral("op"), QStringLiteral("isFalse"), reg, &strErr));
    CHECK(strErr.contains(QStringLiteral("锁定")));
    CHECK_FALSE(sol.setParams(QStringLiteral("装配1"), trunk::kGateLoop, QVariantMap{{QStringLiteral("op"), QStringLiteral("always")}}, reg, &strErr));
    CHECK(strErr.contains(QStringLiteral("锁定")));
    CHECK_FALSE(sol.setParam(QStringLiteral("装配1"), trunk::kCapTarget, QStringLiteral("role"), 1, reg, &strErr));
    CHECK(sol.setParam(QStringLiteral("装配1"), trunk::kCapTarget, QStringLiteral("timeoutMs"), 3000, reg, &strErr));
    // 20261010 ZJH 门的参数一个字没动
    CHECK(sol.station(QStringLiteral("装配1"))->flow.node(trunk::kGateCompute)->params.value(QStringLiteral("op")).toString() == QStringLiteral("isTrue"));
    // 20261010 ZJH 锁跟着方案存盘走：存一遍读回来照样锁
    Solution sol2;
    REQUIRE(sol2.fromJson(sol.toJson(), &strErr));
    CHECK_FALSE(sol2.setParam(QStringLiteral("装配1"), trunk::kGateCompute, QStringLiteral("op"), QStringLiteral("isFalse"), reg, &strErr));
}

TEST_CASE("Q1 评审 C2 主干节点被停用：trunkMatches 点名拒绝（头节点、工步）") {
    const AssemblyDef d = defOfPoints(1);
    QString strWhy;
    Flow f = generateTrunk(d, nullptr);
    f.node(trunk::kRecheck)->bEnabled = false;
    CHECK_FALSE(trunkMatches(f, d, &strWhy));
    CHECK(strWhy.contains(trunk::kRecheck));
    Flow f2 = generateTrunk(d, nullptr);
    f2.node(trunk::kAction)->bEnabled = false;
    CHECK_FALSE(trunkMatches(f2, d, &strWhy));
    CHECK(strWhy.contains(trunk::kAction));
}

TEST_CASE("Q1 评审 I2 只换位置行：品种、运动都取方案里现行那份（换过品种之后改表不把品种写回去）") {
    Solution sol = baseSolution();
    AssemblyDef d = defOfPoints(1);
    d.lstProducts = {QStringLiteral("A"), QStringLiteral("B")};
    d.nProduct = 1;                          // 20261010 ZJH 方案里当前是品种 B
    d.motion.eKind = AsmMotionKind::Sim;     // 20261010 ZJH 仿真平台
    QString strErr;
    REQUIRE_MESSAGE(applyPositionTable(&sol, QStringLiteral("装配1"), d, nullptr, &strErr), strErr.toStdString());
    // 20261010 ZJH 界面手上只交位置行（换了一台相机）
    QVector<AsmPosition> vecRows = defOfPoints(1).vecPositions;
    vecRows[1].strCamera = QStringLiteral("相机3");
    AsmTableChange chg;
    REQUIRE_MESSAGE(applyPositionRows(&sol, QStringLiteral("装配1"), vecRows, &chg, &strErr), strErr.toStdString());
    AssemblyDef got;
    REQUIRE(assemblyDefOf(*sol.station(QStringLiteral("装配1")), &got, &strErr));
    CHECK(got.nProduct == 1);
    CHECK(got.lstProducts == QStringList{QStringLiteral("A"), QStringLiteral("B")});
    CHECK(got.motion.eKind == AsmMotionKind::Sim);
    REQUIRE(got.vecPositions.size() == 2);
    CHECK(got.vecPositions[1].strCamera == QStringLiteral("相机3"));
    CHECK(chg.lstKept.size() == 2);
}

TEST_CASE("Q2a-T5 主干升级: 方案里装配工位的主干是旧结构（少了标定段）→ 按生成器重生成，现场调过的参数照留，点名、记审计、方案置脏；"
          "已是新结构的、定义读不出的装配工位与普通工位一个字节不动") {
    AsmAuditCapture cap;
    Solution sol = baseSolution();
    QString strErr;
    REQUIRE_MESSAGE(applyPositionTable(&sol, QStringLiteral("装配1"), defOfPoints(2), nullptr, &strErr), strErr.toStdString());
    // 20261011 ZJH 再加一个定义读不出的装配工位（空表：校验不过）——升级不碰它
    StationDef bad;
    bad.strName = QStringLiteral("装配坏");
    storeAssemblyDef(&bad, AssemblyDef());
    sol.stations.push_back(bad);
    // 20261011 ZJH 造一份「Q2a-T3 时代」的主干：去掉标定段四个节点与相连的边；现场把补偿组号调成 3
    StationDef* pAsm = sol.station(QStringLiteral("装配1"));
    REQUIRE(pAsm != nullptr);
    const QSet<QString> setCalib = {trunk::kGateCalib, trunk::kCalibWalk, trunk::kCalibSolve, trunk::kCalibSave};
    QVector<FlowNode> vecNodes;
    for (const FlowNode& n : pAsm->flow.nodes) {
        if (!setCalib.contains(n.strName)) vecNodes.push_back(n);
    }
    pAsm->flow.nodes = vecNodes;
    QVector<FlowEdge> vecEdges;
    for (const FlowEdge& e : pAsm->flow.edges) {
        if (!setCalib.contains(e.strFrom) && !setCalib.contains(e.strTo)) vecEdges.push_back(e);
    }
    pAsm->flow.edges = vecEdges;
    pAsm->flow.node(trunk::kCompensate)->params.set(QStringLiteral("group"), 3);
    AssemblyDef d;
    REQUIRE(assemblyDefOf(*pAsm, &d, &strErr));
    REQUIRE_FALSE(trunkMatches(pAsm->flow, d, &strErr));   // 20261011 ZJH 旧结构：装配器会拒装
    const QByteArray bytesOther = QJsonDocument(sol.station(QStringLiteral("检测A"))->toJson()).toJson(QJsonDocument::Compact);
    const QByteArray bytesBad = QJsonDocument(sol.station(QStringLiteral("装配坏"))->toJson()).toJson(QJsonDocument::Compact);
    sol.clearDirty();
    QStringList lstUpgraded;
    CHECK(upgradeAssemblyTrunks(&sol, &lstUpgraded) == 1);
    CHECK(lstUpgraded == QStringList{QStringLiteral("装配1")});
    pAsm = sol.station(QStringLiteral("装配1"));
    CHECK(trunkMatches(pAsm->flow, d, &strErr));
    CHECK(pAsm->flow.node(trunk::kCompensate)->params.value(QStringLiteral("group")).toInt() == 3);   // 20261011 ZJH 现场的值照留
    CHECK(sol.isDirty());
    CHECK(QJsonDocument(sol.station(QStringLiteral("检测A"))->toJson()).toJson(QJsonDocument::Compact) == bytesOther);
    CHECK(QJsonDocument(sol.station(QStringLiteral("装配坏"))->toJson()).toJson(QJsonDocument::Compact) == bytesBad);
    CHECK(cap.auditLines(QStringLiteral("主干升级")).size() == 1);
    // 20261011 ZJH 再升级一次：已是新结构，什么都不做、不置脏
    sol.clearDirty();
    lstUpgraded.clear();
    CHECK(upgradeAssemblyTrunks(&sol, &lstUpgraded) == 0);
    CHECK(lstUpgraded.isEmpty());
    CHECK_FALSE(sol.isDirty());
}

namespace {
// 20261011 ZJH Q2e-T1：主干里某个节点的前驱（按连线）
QStringList predsOf(const Flow& flow, const QString& strNode) {
    QStringList lst;
    for (const FlowEdge& e : flow.edges) {
        if (e.strTo == strNode) lst << e.strFrom;
    }
    lst.sort();
    return lst;
}
// 20261011 ZJH Q2e-T1：主干清单里的节点名
QStringList stepNames(const AssemblyDef& def) {
    QStringList lst;
    for (const AsmTrunkStep& st : trunkSteps(def)) lst << st.strNode;
    return lst;
}
}   // namespace

TEST_CASE("Q2e-T1 可选工段缺省都生成：主干与改前一样有闭环段、复检段；全部动作都能发") {
    const AssemblyDef d = defOfPoints(1);
    CHECK(d.sections.bLoop);
    CHECK(d.sections.bRecheck);
    const QStringList lst = stepNames(d);
    for (const QString& n : {trunk::kGateLoop, trunk::kLoop, trunk::kGateRecheck, trunk::kRecheck}) CHECK(lst.contains(n));
    CHECK(sectionPresent(d, AsmSection::Loop));
    CHECK(sectionPresent(d, AsmSection::Recheck));
    for (int a = static_cast<int>(AsmAction::Target); a <= static_cast<int>(AsmAction::Calibrate); ++a) {
        CHECK(actionAvailable(d, static_cast<AsmAction>(a), nullptr));
    }
}

TEST_CASE("Q2e-T1 关掉闭环段：没有门·闭环与闭环对位，复检门改接计算段最后一步；结构校验认它；全流程不能发（原因提「计算」），其余能发") {
    AssemblyDef d = defOfPoints(1);
    d.sections.bLoop = false;
    const Flow flow = generateTrunk(d, nullptr);
    CHECK(flow.node(trunk::kGateLoop) == nullptr);
    CHECK(flow.node(trunk::kLoop) == nullptr);
    CHECK(predsOf(flow, trunk::kGateRecheck) == QStringList{trunk::kAction, trunk::kMotionOut});
    QString strWhy;
    CHECK_MESSAGE(trunkMatches(flow, d, &strWhy), strWhy.toStdString());
    CHECK_FALSE(stepNames(d).contains(trunk::kLoop));
    CHECK_FALSE(sectionPresent(d, AsmSection::Loop));
    CHECK_FALSE(actionAvailable(d, AsmAction::Full, &strWhy));
    CHECK_MESSAGE(strWhy.contains(QStringLiteral("计算")), strWhy.toStdString());
    for (const AsmAction a : {AsmAction::Target, AsmAction::Object, AsmAction::Compute, AsmAction::Recheck, AsmAction::Calibrate}) {
        CHECK(actionAvailable(d, a, nullptr));
    }
}

TEST_CASE("Q2e-T1 关掉复检段：没有门·复检与复检，标定门改接闭环对位；复检不能发，全流程照样能发（复检段对全流程是有就跑）") {
    AssemblyDef d = defOfPoints(1);
    d.sections.bRecheck = false;
    const Flow flow = generateTrunk(d, nullptr);
    CHECK(flow.node(trunk::kGateRecheck) == nullptr);
    CHECK(flow.node(trunk::kRecheck) == nullptr);
    CHECK(predsOf(flow, trunk::kGateCalib) == QStringList{trunk::kAction, trunk::kLoop});
    QString strWhy;
    CHECK_MESSAGE(trunkMatches(flow, d, &strWhy), strWhy.toStdString());
    CHECK_FALSE(actionAvailable(d, AsmAction::Recheck, &strWhy));
    CHECK_FALSE(strWhy.isEmpty());
    CHECK(actionAvailable(d, AsmAction::Full, nullptr));
}

TEST_CASE("Q2e-T1 两段都关：标定门接计算段最后一步；结构校验分得出开关不同的主干（缺节点 / 多节点）") {
    AssemblyDef d = defOfPoints(1);
    d.sections.bLoop = false;
    d.sections.bRecheck = false;
    const Flow flow = generateTrunk(d, nullptr);
    CHECK(predsOf(flow, trunk::kGateCalib) == QStringList{trunk::kAction, trunk::kMotionOut});
    QString strWhy;
    CHECK(trunkMatches(flow, d, &strWhy));
    const AssemblyDef dFull = defOfPoints(1);
    CHECK_FALSE(trunkMatches(flow, dFull, &strWhy));                      // 20261011 ZJH 缺省定义要闭环段：缺节点
    CHECK_FALSE(trunkMatches(generateTrunk(dFull, nullptr), d, &strWhy));   // 20261011 ZJH 反过来：多出节点
}

TEST_CASE("Q2e-T1 主干升级不把关掉的段补回来") {
    Solution sol = baseSolution();
    AssemblyDef d = defOfPoints(1);
    d.sections.bLoop = false;
    AsmTableChange chg;
    QString strErr;
    REQUIRE_MESSAGE(applyPositionTable(&sol, QStringLiteral("装配1"), d, &chg, &strErr), strErr.toStdString());
    const QByteArray before = solBytes(sol);
    QStringList lstUp;
    CHECK(upgradeAssemblyTrunks(&sol, &lstUp) == 0);
    CHECK(solBytes(sol) == before);
    CHECK(sol.station(QStringLiteral("装配1"))->flow.node(trunk::kLoop) == nullptr);
}

// ============================================================================
// 20261013 ZJH Q9c-T2 模板决定生成哪几段（设计 docs/superpowers/specs/2026-10-13-quartz-q9c-pick-place-design.md §1、裁定 Q9c-R1）
// ============================================================================

TEST_CASE("Q9c-T2 place template: no loop section even with the loop switch on; Full is refused saying a placed part cannot be re-shot; the rest can be sent") {
    AssemblyDef d = defOfPoints(1);
    d.strTemplate = kAsmTemplatePlace;
    REQUIRE(d.sections.bLoop);   // 20261013 ZJH 开关开着也不生成
    const Flow flow = generateTrunk(d, nullptr);
    CHECK(flow.node(trunk::kGateLoop) == nullptr);
    CHECK(flow.node(trunk::kLoop) == nullptr);
    QString strWhy;
    CHECK_MESSAGE(trunkMatches(flow, d, &strWhy), strWhy.toStdString());
    CHECK_FALSE(sectionPresent(d, AsmSection::Loop));
    CHECK_FALSE(actionAvailable(d, AsmAction::Full, &strWhy));
    CHECK_MESSAGE(strWhy.contains(QStringLiteral("贴装")), strWhy.toStdString());
    CHECK_FALSE(strWhy.contains(QStringLiteral("加回闭环")));
    for (const AsmAction a : {AsmAction::Target, AsmAction::Object, AsmAction::Compute, AsmAction::Recheck, AsmAction::Calibrate}) {
        CHECK(actionAvailable(d, a, nullptr));
    }
}

TEST_CASE("Q9c-T2 pick-only template: no target / object / compute / loop / recheck sections; actions 1-5 are refused naming the action; calibrate stays") {
    AssemblyDef d = defOfPoints(1);
    d.strTemplate = kAsmTemplatePick;
    for (const AsmSection s : {AsmSection::Target, AsmSection::Object, AsmSection::Compute, AsmSection::Loop, AsmSection::Recheck}) {
        INFO("section " << static_cast<int>(s));
        CHECK_FALSE(sectionPresent(d, s));
    }
    CHECK(sectionPresent(d, AsmSection::Calib));
    const QStringList lst = stepNames(d);
    CHECK_FALSE(lst.contains(trunk::kCapTarget));
    CHECK_FALSE(lst.contains(trunk::kAlignSolve));
    CHECK(lst.contains(trunk::kCalibWalk));
    for (const AsmAction a : {AsmAction::Target, AsmAction::Object, AsmAction::Compute, AsmAction::Recheck, AsmAction::Full}) {
        QString strWhy;
        CHECK_FALSE(actionAvailable(d, a, &strWhy));
        CHECK(strWhy.contains(QStringLiteral("只拾取")));
        CHECK(strWhy.contains(actionText(a)));
    }
    CHECK(actionAvailable(d, AsmAction::Calibrate, nullptr));
}

// 20261026 ZJH P2-f2a（裁定 P2f2-2）：标定点的位置工位打方案级标记（solutionScoped，参数不随配方）；用途改走了摘掉
TEST_CASE("P2-f2a position table: the calibration point's position station is solution scoped; the mark goes when the row stops being a calibration point") {
    Solution sol = baseSolution();
    AssemblyDef d = defOfPoints(1);
    d.vecPositions.push_back(pos(QStringLiteral("标定点1"), QStringLiteral("相机1"), AsmRole::Calib, 0));
    QString strErr;
    REQUIRE_MESSAGE(applyPositionTable(&sol, QStringLiteral("装配1"), d, nullptr, &strErr), strErr.toStdString());
    const StationDef* pCal = sol.station(QStringLiteral("装配1·标定点1"));
    REQUIRE(pCal != nullptr);
    CHECK(pCal->extra.value(QStringLiteral("solutionScoped")).toBool());
    CHECK_FALSE(sol.station(QStringLiteral("装配1·对象1"))->extra.contains(QStringLiteral("solutionScoped")));
    // 20261026 ZJH 同一行改成对象（点 2，另配一个目标）：标记摘掉
    AssemblyDef d2 = defOfPoints(1);
    d2.vecPositions.push_back(pos(QStringLiteral("标定点1"), QStringLiteral("相机1"), AsmRole::Object, 2));
    d2.vecPositions.push_back(pos(QStringLiteral("目标2"), QStringLiteral("相机1"), AsmRole::Target, 2));
    REQUIRE_MESSAGE(applyPositionTable(&sol, QStringLiteral("装配1"), d2, nullptr, &strErr), strErr.toStdString());
    CHECK_FALSE(sol.station(QStringLiteral("装配1·标定点1"))->extra.contains(QStringLiteral("solutionScoped")));
}

// 20261026 ZJH P2-f2a 评审重要 2：已有的标定点位置工位节点带「本配方尚未设定」时先不打方案级（不然流程里存的是规格缺省、别的配方训好的被忽略）；撤了标记之后再改表就打
TEST_CASE("P2-f2a position table: an existing calibration station still marked unset for this recipe is not made solution scoped until it is set") {
    Solution sol = baseSolution();
    AssemblyDef d = defOfPoints(1);
    d.vecPositions.push_back(pos(QStringLiteral("标定点1"), QStringLiteral("相机1"), AsmRole::Object, 2));   // 20261026 ZJH 先当对象建出位置工位（老方案）
    d.vecPositions.push_back(pos(QStringLiteral("目标2"), QStringLiteral("相机1"), AsmRole::Target, 2));
    QString strErr;
    REQUIRE_MESSAGE(applyPositionTable(&sol, QStringLiteral("装配1"), d, nullptr, &strErr), strErr.toStdString());
    StationDef* pCal = sol.station(QStringLiteral("装配1·标定点1"));
    REQUIRE(pCal != nullptr);
    REQUIRE_FALSE(pCal->flow.nodes.isEmpty());
    pCal->flow.nodes.last().extra.insert(QStringLiteral("recipeUnset"), true);   // 20261026 ZJH 当前配方没训过它
    AssemblyDef d2 = defOfPoints(1);
    d2.vecPositions.push_back(pos(QStringLiteral("标定点1"), QStringLiteral("相机1"), AsmRole::Calib, 0));
    REQUIRE_MESSAGE(applyPositionTable(&sol, QStringLiteral("装配1"), d2, nullptr, &strErr), strErr.toStdString());
    CHECK_FALSE(sol.station(QStringLiteral("装配1·标定点1"))->extra.contains(QStringLiteral("solutionScoped")));
    sol.station(QStringLiteral("装配1·标定点1"))->flow.nodes.last().extra.remove(QStringLiteral("recipeUnset"));   // 20261026 ZJH 在这个配方里训过
    AssemblyDef d3 = d2;
    d3.vecPositions[0].strCamera = QStringLiteral("相机1");   // 20261026 ZJH 再改一次表（同一份也重走一遍）
    REQUIRE_MESSAGE(applyPositionTable(&sol, QStringLiteral("装配1"), d3, nullptr, &strErr), strErr.toStdString());
    CHECK(sol.station(QStringLiteral("装配1·标定点1"))->extra.value(QStringLiteral("solutionScoped")).toBool());
}

// 20261027 ZJH A2-a2b（设计 docs/superpowers/specs/2026-10-27-quartz-a2-ai-corner-design.md 裁定 A2-2 / A2-6）：定位方式找顶点的位置工位定位节点是 FindCorner（名字照叫 Mark）；
// 已有的位置改定位方式——节点换类型、参数回缺省，名字 / 连线不动；定义只在找顶点时写 locator
TEST_CASE("A2-a2b position table: a find-corner position gets a FindCorner locating node; switching the locator swaps the node type in place") {
    Solution sol = baseSolution();
    AssemblyDef d = defOfPoints(1);
    d.vecPositions[1].strLocator = QStringLiteral("corner");   // 20261027 ZJH 对象1 找顶点
    QString strErr;
    REQUIRE_MESSAGE(applyPositionTable(&sol, QStringLiteral("装配1"), d, nullptr, &strErr), strErr.toStdString());
    const StationDef* pObj = sol.station(QStringLiteral("装配1·对象1"));
    REQUIRE(pObj != nullptr);
    REQUIRE(pObj->flow.node(QStringLiteral("Mark")) != nullptr);
    CHECK(pObj->flow.node(QStringLiteral("Mark"))->strType == QStringLiteral("FindCorner"));
    CHECK(pObj->flow.node(QStringLiteral("Mark"))->params.value(QStringLiteral("emitBase")).toBool());   // 20261027 ZJH 评审严重 1：位置工位的找顶点发基准
    CHECK(sol.station(QStringLiteral("装配1·目标1"))->flow.node(QStringLiteral("Mark"))->strType == QStringLiteral("ShapeMatch"));
    AssemblyDef dBack;
    REQUIRE(assemblyDefOf(*sol.station(QStringLiteral("装配1")), &dBack, &strErr));
    CHECK(dBack.vecPositions.at(1).strLocator == QStringLiteral("corner"));
    CHECK_FALSE(QJsonDocument(dBack.toJson()).toJson(QJsonDocument::Compact).contains("\"locator\":\"mark\""));
    // 20261027 ZJH 目标1 改成找顶点（已有的位置工位）：定位节点换类型、参数清掉；名字与连线照旧
    StationDef* pTar = sol.station(QStringLiteral("装配1·目标1"));
    pTar->flow.node(QStringLiteral("Mark"))->params.set(QStringLiteral("minScore"), 0.9);
    pTar->flow.node(QStringLiteral("Mark"))->extra.insert(QStringLiteral("recipeUnset"), true);   // 20261027 ZJH 老的「本配方尚未设定」
    const int nEdges0 = static_cast<int>(pTar->flow.edges.size());
    AssemblyDef d2 = d;
    d2.vecPositions[0].strLocator = QStringLiteral("corner");
    REQUIRE_MESSAGE(applyPositionTable(&sol, QStringLiteral("装配1"), d2, nullptr, &strErr), strErr.toStdString());
    pTar = sol.station(QStringLiteral("装配1·目标1"));
    CHECK(pTar->flow.node(QStringLiteral("Mark"))->strType == QStringLiteral("FindCorner"));
    CHECK_FALSE(pTar->flow.node(QStringLiteral("Mark"))->params.contains(QStringLiteral("minScore")));
    CHECK_FALSE(pTar->flow.node(QStringLiteral("Mark"))->extra.contains(QStringLiteral("recipeUnset")));
    CHECK(pTar->flow.node(QStringLiteral("Mark"))->params.value(QStringLiteral("emitBase")).toBool());
    CHECK(static_cast<int>(pTar->flow.edges.size()) == nEdges0);
    // 20261027 ZJH 换回 Mark 模板
    REQUIRE_MESSAGE(applyPositionTable(&sol, QStringLiteral("装配1"), d, nullptr, &strErr), strErr.toStdString());
    CHECK(sol.station(QStringLiteral("装配1·目标1"))->flow.node(QStringLiteral("Mark"))->strType == QStringLiteral("ShapeMatch"));
    // 20261027 ZJH 评审次要 8：现场手工换成别的类型的定位节点不动（类型、参数照留）
    {
        StationDef* pObj2 = sol.station(QStringLiteral("装配1·对象1"));
        pObj2->flow.node(QStringLiteral("Mark"))->strType = QStringLiteral("NccMatch");   // 20261102 ZJH 第 3 刀：形状匹配成了缺省，手换的改用别的类型
        pObj2->flow.node(QStringLiteral("Mark"))->params.set(QStringLiteral("minScore"), 0.7);
        AssemblyDef d3 = d;
        d3.vecPositions[1].strLocator.clear();
        REQUIRE_MESSAGE(applyPositionTable(&sol, QStringLiteral("装配1"), d3, nullptr, &strErr), strErr.toStdString());
        const FlowNode* pHand = sol.station(QStringLiteral("装配1·对象1"))->flow.node(QStringLiteral("Mark"));
        REQUIRE(pHand != nullptr);
        CHECK(pHand->strType == QStringLiteral("NccMatch"));
        CHECK(pHand->params.value(QStringLiteral("minScore")).toDouble() == 0.7);
    }
    // 20261102 ZJH 第 3 刀：还留着 BV 粗定位的（没经装载换算的内存方案）也认得——改成找顶点照样换类型、清参数
    {
        StationDef* pObj3 = sol.station(QStringLiteral("装配1·对象1"));
        pObj3->flow.node(QStringLiteral("Mark"))->strType = QStringLiteral("BvRoughLocate");
        pObj3->flow.node(QStringLiteral("Mark"))->params.set(QStringLiteral("acceptScore"), 0.6);
        AssemblyDef d4 = d;   // 20261102 ZJH d 里对象1 是找顶点
        REQUIRE_MESSAGE(applyPositionTable(&sol, QStringLiteral("装配1"), d4, nullptr, &strErr), strErr.toStdString());
        const FlowNode* pOld = sol.station(QStringLiteral("装配1·对象1"))->flow.node(QStringLiteral("Mark"));
        REQUIRE(pOld != nullptr);
        CHECK(pOld->strType == QStringLiteral("FindCorner"));
        CHECK_FALSE(pOld->params.contains(QStringLiteral("acceptScore")));
    }
    // 20261027 ZJH 认得写法：mark 读成空、别的拒
    QJsonObject o = d.toJson();
    QJsonArray arr = o.value(QStringLiteral("positions")).toArray();
    QJsonObject r0 = arr.at(0).toObject();
    r0.insert(QStringLiteral("locator"), QStringLiteral("mark"));
    arr[0] = r0;
    o.insert(QStringLiteral("positions"), arr);
    AssemblyDef dMark;
    REQUIRE(AssemblyDef::fromJson(o, &dMark, &strErr));
    CHECK(dMark.vecPositions.at(0).strLocator.isEmpty());
    r0.insert(QStringLiteral("locator"), QStringLiteral("blob"));
    arr[0] = r0;
    o.insert(QStringLiteral("positions"), arr);
    CHECK_FALSE(AssemblyDef::fromJson(o, &dMark, &strErr));
    CHECK(strErr.contains(QStringLiteral("blob")));
}
