// 20261011 ZJH Q2a-T9 阶段卡槽（设计 docs/superpowers/specs/2026-10-11-quartz-q2a-align-node-library-design.md §6、裁定 Q2a-6 / Q2a-7）的规格用例。
//
// 压舱的四条：
//   ① 挂载结构：图像源 → Mark → 阶段门 → 卡槽——卡槽唯一的入边是门（流程引擎按「或」汇合，门不在唯一入边上就管不住），
//      门的首前驱是 Mark（卡槽经门继承 Mark 的基准 = 跟随定位位姿）；门看拍照阶段节点、允许落空、整体锁定；
//   ② 摘除后位置工位与挂之前逐字相同；重挂同一份逐字不变；卡槽上现场调的参数照留；
//   ③ 影响回复：卡槽判 NG → 拍照定位失败、动作回「卡槽判 NG」并点名位置与卡槽、该位置记无效；判 OK 不影响；
//   ④ 拍照阶段：拍目标 0 / 拍对象 1 / 复检 2 / 标定 3 随请求下发；阶段 1 卡槽只在拍目标 / 拍对象时跑，阶段 4 只在复检时跑。
#include <doctest/doctest.h>
#include "AsmImageRig.h"      // 图像级装配场景（真位置工位、真端口）
#include "AsmSlots.h"         // 被测：挂载、对齐、改卡槽表
#include "AsmTestSupport.h"   // 工步夹具（场景端口）
#include "AsmToolsSlot.h"     // 被测：拍照阶段节点
#include "CheckItem.h"        // abi::kFieldOk
#include "ResultTable.h"
#include "Solution.h"
#include "Station.h"
#include "ToolContext.h"
#include <QJsonDocument>
#include <QMutex>
#include <cmath>
#include <string>

using namespace quartz::assembly;
using quartz::abi::ResultTable;
using quartz::abi::ToolStatus;
using quartz::test::AsmImageRig;
using quartz::test::AsmStepRig;
using quartz::test::asmNodeOf;
using quartz::vision::Flow;
using quartz::vision::FlowEdge;
using quartz::vision::FlowNode;
using quartz::vision::Solution;
using quartz::vision::StationDef;

namespace {

// 20261011 ZJH 造一个卡槽
AsmSlot slot(const QString& strName, int nStage, const QString& strPosition, const QString& strToolType, AsmSlotMode eMode) {
    AsmSlot s;
    s.strName = strName;
    s.nStage = nStage;
    s.strPosition = strPosition;
    s.strToolType = strToolType;
    s.eMode = eMode;
    return s;
}

// 20261011 ZJH 对象 → 紧凑字节（逐字比对用）
QByteArray bytesOf(const QJsonObject& o) { return QJsonDocument(o).toJson(QJsonDocument::Compact); }

// 20261011 ZJH 新的位置工位（生成器出的：图像源 → Mark）
StationDef freshPosition() { return makePositionStation(QStringLiteral("装配1·对象1"), QStringLiteral("相机1"), QStringLiteral("装配1")); }

// 20261011 ZJH 节点名清单（按流程里的顺序）
QStringList namesOf(const Flow& flow) {
    QStringList lst;
    for (const FlowNode& n : flow.nodes) lst << n.strName;
    return lst;
}

// 20261011 ZJH 两点四位置的方案：装配工位 + 生成器出的四个位置工位
Solution twoPointSolution() {
    Solution sol = Solution::makeEmpty(QStringLiteral("卡槽"));
    sol.cameras.insert(QStringLiteral("相机1"), QJsonObject());
    sol.cameras.insert(QStringLiteral("相机2"), QJsonObject());
    StationDef st;
    st.strName = QStringLiteral("装配1");
    storeAssemblyDef(&st, AssemblyDef());
    sol.stations.push_back(st);
    AssemblyDef d;
    for (int p = 1; p <= 2; ++p) {
        for (bool bTarget : {true, false}) {
            AsmPosition pos;
            pos.strName = (bTarget ? QStringLiteral("目标%1") : QStringLiteral("对象%1")).arg(p);
            pos.strCamera = QStringLiteral("相机%1").arg(p);
            pos.eRole = bTarget ? AsmRole::Target : AsmRole::Object;
            pos.nPoint = p;
            d.vecPositions.push_back(pos);
        }
    }
    AsmTableChange chg;
    QString strErr;
    REQUIRE_MESSAGE(applyPositionTable(&sol, QStringLiteral("装配1"), d, &chg, &strErr), strErr.toStdString());
    sol.clearDirty();
    return sol;
}

// 20261011 ZJH 卡槽探针：顶替一个检测工具挂进位置工位。参数 pass 定判 OK / NG；每跑一次记下（工位、节点、看到的拍照阶段、基准平移、有没有输入图）
class AsmSlotProbe : public quartz::abi::ITool {
public:
    struct Hit {
        QString strStation;      // 哪个工位
        QString strNode;         // 哪个节点
        int     nPhase = -1;     // 看到的拍照阶段（没有 = −1）
        double  dRow = 0.0;      // 基准的行平移
        double  dCol = 0.0;      // 基准的列平移
        bool    bImage = false;  // 输入图在不在
    };
    static QMutex& mutex() { static QMutex s_m; return s_m; }
    static QVector<Hit>& hits() { static QVector<Hit> s_vec; return s_vec; }
    static QVector<Hit> hitsOf(const QString& strNode) {
        QMutexLocker l(&mutex());
        QVector<Hit> vec;
        for (const Hit& h : hits()) if (h.strNode == strNode) vec << h;
        return vec;
    }
    static void clear() { QMutexLocker l(&mutex()); hits().clear(); }

    QString typeName() const override { return QStringLiteral("AsmSlotProbe"); }
    QString displayName() const override { return QStringLiteral("卡槽探针"); }
    QString category() const override { return QStringLiteral("检测"); }
    const QVector<quartz::abi::ParamSpec>& paramSpecs() const override {
        static const QVector<quartz::abi::ParamSpec> s_vec = [] {
            quartz::abi::ParamSpec img;
            img.strKey = QStringLiteral("imageFrom");
            img.strLabel = QStringLiteral("输入图");
            img.type = quartz::abi::ParamType::Text;
            img.varDefault = QStringLiteral("图像源.image");
            quartz::abi::ParamSpec pass;
            pass.strKey = QStringLiteral("pass");
            pass.strLabel = QStringLiteral("判 OK");
            pass.type = quartz::abi::ParamType::Bool;
            pass.varDefault = true;
            return QVector<quartz::abi::ParamSpec>{img, pass};
        }();
        return s_vec;
    }
    QVector<quartz::abi::FieldDesc> outputFields() const override {
        quartz::abi::FieldDesc f;
        f.strName = QLatin1String(quartz::abi::kFieldOk);
        f.strDisplay = QStringLiteral("通过");
        f.nType = QMetaType::Bool;
        return {f};
    }
    bool applyParams(const quartz::abi::ParamSet& params, QString* pErr) override {
        quartz::abi::ParamSet checked = params;
        if (!quartz::abi::ParamSet::validate(paramSpecs(), checked, pErr)) return false;
        m_strImage = checked.value(QStringLiteral("imageFrom")).toString();
        m_bPass = checked.value(QStringLiteral("pass")).toBool();
        return true;
    }
    ToolStatus run(quartz::abi::ToolContext& ctx) override {
        ResultTable& t = ctx.table();
        Hit h;
        h.strStation = ctx.pRun->strStation;
        h.strNode = ctx.strNode;
        const QVariantList lstPhase = t.scalar(ResultTable::keyOf(slotnode::kShotPhase, QStringLiteral("phase")));
        h.nPhase = lstPhase.isEmpty() ? -1 : lstPhase.first().toInt();
        const HalconCpp::HTuple tm = ctx.hoBase.ConvertToTuple();
        h.dRow = tm[2].D();
        h.dCol = tm[5].D();
        h.bImage = t.hasImage(m_strImage);
        {
            QMutexLocker l(&mutex());
            hits() << h;
        }
        t.setScalar(ctx.strNode, QLatin1String(quartz::abi::kFieldOk), {m_bPass});
        if (!m_bPass) ctx.strError = QStringLiteral("探针判 NG");
        return ToolStatus::Ok;
    }
    void save(QJsonObject&) const override {}
    void load(const QJsonObject&) override {}

private:
    QString m_strImage;
    bool m_bPass = true;
};

// 20261011 ZJH 图像级场景里挂卡槽：注册探针 → 改卡槽表（挂进位置工位）→ 按需把某个探针改成判 NG
void mountProbes(AsmImageRig& rig, const QVector<AsmSlot>& vecSlots, const QString& strNgNode = QString()) {
    QString strErr;
    if (!rig.registry.has(QStringLiteral("AsmSlotProbe"))) {
        REQUIRE(rig.registry.registerTool(QStringLiteral("AsmSlotProbe"), [] { return std::unique_ptr<quartz::abi::ITool>(new AsmSlotProbe); }, &strErr));
    }
    AsmSlotChange chg;
    REQUIRE_MESSAGE(applySlotTable(&rig.sol, QStringLiteral("装配1"), vecSlots, &chg, &strErr), strErr.toStdString());
    REQUIRE(assemblyDefOf(*rig.sol.station(QStringLiteral("装配1")), &rig.def, &strErr));
    if (strNgNode.isEmpty()) return;
    for (const AsmSlot& s : vecSlots) {
        if (s.strName != strNgNode) continue;
        StationDef* pSt = rig.sol.station(positionStationName(QStringLiteral("装配1"), s.strPosition));
        REQUIRE(pSt != nullptr);
        FlowNode* pNode = pSt->flow.node(s.strName);
        REQUIRE(pNode != nullptr);
        pNode->params.set(QStringLiteral("pass"), false);   // 20261011 ZJH 这个卡槽判 NG
    }
}

}   // namespace

// ============================================================================
// 拍照阶段节点
// ============================================================================

TEST_CASE("Q2a-T9 拍照阶段节点：phase 0–3 出 target / object / recheck / calib 与 incoming（拍目标或拍对象）布尔；不判 NG；越界值参数层拒") {
    AsmShotPhaseTool tool;
    CHECK(tool.typeName() == QLatin1String(kTypeShotPhase));
    struct Want { int nPhase; bool bTarget; bool bObject; bool bRecheck; bool bCalib; bool bIncoming; };
    const Want arr[] = {{0, true, false, false, false, true}, {1, false, true, false, false, true},
                        {2, false, false, true, false, false}, {3, false, false, false, true, false}};
    for (const Want& w : arr) {
        INFO("phase = ", w.nPhase);
        quartz::abi::ParamSet ps;
        ps.set(QStringLiteral("phase"), w.nPhase);
        QString strErr;
        REQUIRE(tool.applyParams(ps, &strErr));
        ResultTable t;
        quartz::abi::RunContext rc;
        rc.pTable = &t;
        quartz::abi::ToolContext ctx(rc);
        ctx.strNode = slotnode::kShotPhase;
        CHECK(tool.run(ctx) == ToolStatus::Ok);
        const auto f = [&t](const char* sz) { return t.scalar(ResultTable::keyOf(slotnode::kShotPhase, QLatin1String(sz))); };
        CHECK(f("phase").value(0).toInt() == w.nPhase);
        CHECK(f("target").value(0).toBool() == w.bTarget);
        CHECK(f("object").value(0).toBool() == w.bObject);
        CHECK(f("recheck").value(0).toBool() == w.bRecheck);
        CHECK(f("calib").value(0).toBool() == w.bCalib);
        CHECK(f("incoming").value(0).toBool() == w.bIncoming);
        CHECK(f("phaseName").value(0).toString() == shotText(static_cast<AsmShot>(w.nPhase)));
        CHECK(f(quartz::abi::kFieldOk).isEmpty());   // 20261011 ZJH 不判 NG：不写 ok
    }
    quartz::abi::ParamSet bad;
    bad.set(QStringLiteral("phase"), 7);
    QString strErr;
    CHECK_FALSE(tool.applyParams(bad, &strErr));
}

// ============================================================================
// 挂载与摘除（纯流程）
// ============================================================================

TEST_CASE("Q2a-T9 挂卡槽：位置工位多出拍照阶段、用到的阶段门、卡槽——门接 Mark 与拍照阶段、卡槽唯一入边是门；门看拍照阶段、允许落空、整体锁定；都带卡槽区标记") {
    StationDef st = freshPosition();
    QString strErr;
    REQUIRE_MESSAGE(mountSlots(&st.flow, QStringLiteral("Mark"),
                               {slot(QStringLiteral("读码"), 1, QStringLiteral("对象1"), QStringLiteral("DataCode"), AsmSlotMode::Affect),
                                slot(QStringLiteral("缺陷"), 4, QStringLiteral("对象1"), QStringLiteral("Blob"), AsmSlotMode::Affect)},
                               &strErr),
                    strErr.toStdString());
    CHECK(namesOf(st.flow) == QStringList{QStringLiteral("图像源"), QStringLiteral("Mark"), slotnode::kShotPhase, slotnode::kGateIncoming,
                                          slotnode::kGateRecheck, QStringLiteral("读码"), QStringLiteral("缺陷")});
    REQUIRE(st.flow.node(slotnode::kShotPhase) != nullptr);
    CHECK(st.flow.node(slotnode::kShotPhase)->strType == QLatin1String(kTypeShotPhase));
    CHECK(st.flow.node(slotnode::kGateIncoming)->strType == QStringLiteral("Condition"));
    CHECK(st.flow.node(QStringLiteral("读码"))->strType == QStringLiteral("DataCode"));
    CHECK(st.flow.node(QStringLiteral("缺陷"))->strType == QStringLiteral("Blob"));
    // 20261011 ZJH 入边（顺序有意义：首前驱定基准）
    CHECK(st.flow.predecessors(QStringLiteral("Mark")) == QStringList{QStringLiteral("图像源")});
    CHECK(st.flow.predecessors(slotnode::kShotPhase).isEmpty());
    CHECK(st.flow.predecessors(slotnode::kGateIncoming) == QStringList{QStringLiteral("Mark"), slotnode::kShotPhase});
    CHECK(st.flow.predecessors(slotnode::kGateRecheck) == QStringList{QStringLiteral("Mark"), slotnode::kShotPhase});
    CHECK(st.flow.predecessors(QStringLiteral("读码")) == QStringList{slotnode::kGateIncoming});
    CHECK(st.flow.predecessors(QStringLiteral("缺陷")) == QStringList{slotnode::kGateRecheck});
    // 20261011 ZJH 门：条件源是拍照阶段，允许落空（关着不判 NG），参数整体锁定；拍照阶段的 phase 也锁（端口临时下发）
    const FlowNode* pG1 = st.flow.node(slotnode::kGateIncoming);
    CHECK(pG1->params.value(QStringLiteral("op")).toString() == QStringLiteral("isTrue"));
    CHECK(pG1->params.value(QStringLiteral("source")).toString() == slotnode::kShotPhase + QStringLiteral(".incoming"));
    CHECK(pG1->params.value(QStringLiteral("allowNone")).toBool());
    CHECK(pG1->paramLocked(QStringLiteral("op")));
    CHECK(st.flow.node(slotnode::kGateRecheck)->params.value(QStringLiteral("source")).toString() == slotnode::kShotPhase + QStringLiteral(".recheck"));
    CHECK(st.flow.node(slotnode::kShotPhase)->paramLocked(QStringLiteral("phase")));
    // 20261011 ZJH 标记：固定节点 "*"、卡槽 = 自己的名字；图像源 / Mark 不是卡槽区的
    CHECK(st.flow.node(slotnode::kShotPhase)->extra.value(QLatin1String(kSlotTagKey)).toString() == QStringLiteral("*"));
    CHECK(st.flow.node(slotnode::kGateRecheck)->extra.value(QLatin1String(kSlotTagKey)).toString() == QStringLiteral("*"));
    CHECK(st.flow.node(QStringLiteral("读码"))->extra.value(QLatin1String(kSlotTagKey)).toString() == QStringLiteral("读码"));
    CHECK(isSlotAreaNode(*st.flow.node(QStringLiteral("缺陷"))));
    CHECK_FALSE(isSlotAreaNode(*st.flow.node(QStringLiteral("Mark"))));
    CHECK(Flow::validate(st.flow, nullptr, &strErr));
    // 20261011 ZJH 只有阶段 1 的卡槽：不挂贴后质检门
    StationDef st2 = freshPosition();
    REQUIRE(mountSlots(&st2.flow, QStringLiteral("Mark"), {slot(QStringLiteral("读码"), 1, QStringLiteral("对象1"), QStringLiteral("DataCode"), AsmSlotMode::Affect)}, &strErr));
    CHECK(st2.flow.node(slotnode::kGateRecheck) == nullptr);
    CHECK(st2.flow.node(slotnode::kGateIncoming) != nullptr);
}

TEST_CASE("Q2a-T9 摘卡槽与重挂：全摘后与挂之前逐字相同；重挂同一份逐字不变；卡槽参数与启用照留；改阶段重接门、没人用的门摘掉；换工具类型换新节点") {
    const StationDef st0 = freshPosition();
    StationDef st = st0;
    const QVector<AsmSlot> vec = {slot(QStringLiteral("读码"), 1, QStringLiteral("对象1"), QStringLiteral("DataCode"), AsmSlotMode::Affect),
                                  slot(QStringLiteral("缺陷"), 4, QStringLiteral("对象1"), QStringLiteral("Blob"), AsmSlotMode::Affect)};
    QString strErr;
    REQUIRE(mountSlots(&st.flow, QStringLiteral("Mark"), vec, &strErr));
    // 20261011 ZJH 现场在卡槽上调了参数、停用了一个
    st.flow.node(QStringLiteral("读码"))->params.set(QStringLiteral("codeType"), QStringLiteral("QR Code"));
    st.flow.node(QStringLiteral("缺陷"))->bEnabled = false;
    const QByteArray bytesMounted = bytesOf(st.flow.toJson());
    REQUIRE(mountSlots(&st.flow, QStringLiteral("Mark"), vec, &strErr));   // 20261011 ZJH 重挂同一份
    CHECK(bytesOf(st.flow.toJson()) == bytesMounted);
    // 20261011 ZJH 改阶段：读码挪到阶段 4 → 入边换成贴后质检门；来料预检门没人用了就摘；参数照留
    QVector<AsmSlot> vec2 = vec;
    vec2[0].nStage = 4;
    REQUIRE(mountSlots(&st.flow, QStringLiteral("Mark"), vec2, &strErr));
    CHECK(st.flow.predecessors(QStringLiteral("读码")) == QStringList{slotnode::kGateRecheck});
    CHECK(st.flow.node(slotnode::kGateIncoming) == nullptr);
    CHECK(st.flow.node(QStringLiteral("读码"))->params.value(QStringLiteral("codeType")).toString() == QStringLiteral("QR Code"));
    CHECK_FALSE(st.flow.node(QStringLiteral("缺陷"))->bEnabled);
    CHECK(Flow::validate(st.flow, nullptr, &strErr));
    // 20261011 ZJH 换类型：读码改成斑点 → 换新节点（旧参数不带过去）
    QVector<AsmSlot> vec3 = vec2;
    vec3[0].strToolType = QStringLiteral("Blob");
    REQUIRE(mountSlots(&st.flow, QStringLiteral("Mark"), vec3, &strErr));
    CHECK(st.flow.node(QStringLiteral("读码"))->strType == QStringLiteral("Blob"));
    CHECK_FALSE(st.flow.node(QStringLiteral("读码"))->params.contains(QStringLiteral("codeType")));
    // 20261011 ZJH 全摘：与挂之前逐字相同
    REQUIRE(mountSlots(&st.flow, QStringLiteral("Mark"), {}, &strErr));
    CHECK(bytesOf(st.flow.toJson()) == bytesOf(st0.flow.toJson()));
}

TEST_CASE("Q2a-T9 现场接在卡槽后面的节点与连线：重挂不动；卡槽摘掉时连它的线一起去掉、现场节点留着") {
    StationDef st = freshPosition();
    QString strErr;
    const QVector<AsmSlot> vec = {slot(QStringLiteral("读码"), 1, QStringLiteral("对象1"), QStringLiteral("DataCode"), AsmSlotMode::Affect)};
    REQUIRE(mountSlots(&st.flow, QStringLiteral("Mark"), vec, &strErr));
    FlowNode mine;   // 20261011 ZJH 现场自己加的判定，接在读码后面
    mine.strName = QStringLiteral("我的判定");
    mine.strType = QStringLiteral("Judge");
    st.flow.nodes.push_back(mine);
    st.flow.edges.push_back(FlowEdge{QStringLiteral("读码"), QStringLiteral("我的判定")});
    const QByteArray b1 = bytesOf(st.flow.toJson());
    REQUIRE(mountSlots(&st.flow, QStringLiteral("Mark"), vec, &strErr));
    CHECK(bytesOf(st.flow.toJson()) == b1);
    REQUIRE(mountSlots(&st.flow, QStringLiteral("Mark"), {}, &strErr));
    CHECK(st.flow.node(QStringLiteral("我的判定")) != nullptr);
    CHECK(st.flow.node(QStringLiteral("读码")) == nullptr);
    CHECK(st.flow.predecessors(QStringLiteral("我的判定")).isEmpty());
    CHECK(Flow::validate(st.flow, nullptr, &strErr));
}

TEST_CASE("Q2a-T9 挂卡槽拒绝：流程里有现场自己加的同名节点（没有卡槽区标记）、或没有定位节点——点名，流程一个字节不动") {
    StationDef st = freshPosition();
    FlowNode mine;
    mine.strName = QStringLiteral("读码");
    mine.strType = QStringLiteral("Blob");
    st.flow.nodes.push_back(mine);
    st.flow.edges.push_back(FlowEdge{QStringLiteral("Mark"), QStringLiteral("读码")});
    const QByteArray b0 = bytesOf(st.flow.toJson());
    QString strErr;
    CHECK_FALSE(mountSlots(&st.flow, QStringLiteral("Mark"), {slot(QStringLiteral("读码"), 1, QStringLiteral("对象1"), QStringLiteral("DataCode"), AsmSlotMode::Affect)}, &strErr));
    CHECK(strErr.contains(QStringLiteral("读码")));
    CHECK(bytesOf(st.flow.toJson()) == b0);
    StationDef st2 = freshPosition();
    const QByteArray b2 = bytesOf(st2.flow.toJson());
    CHECK_FALSE(mountSlots(&st2.flow, QStringLiteral("定位"), {slot(QStringLiteral("读码"), 1, QStringLiteral("对象1"), QStringLiteral("DataCode"), AsmSlotMode::Affect)}, &strErr));
    CHECK(strErr.contains(QStringLiteral("定位")));
    CHECK(bytesOf(st2.flow.toJson()) == b2);
}

// ============================================================================
// 方案层：改卡槽表、改拍照位置表
// ============================================================================

TEST_CASE("Q2a-T9 改卡槽表：写进装配定义、影响回复的挂进所在位置工位、别的位置工位不动、置脏；不合法拒绝且方案一个字节不动；清空后位置工位回到原样") {
    Solution sol = twoPointSolution();
    const QByteArray bTarget1 = bytesOf(sol.station(QStringLiteral("装配1·目标1"))->toJson());
    const QByteArray bObject1 = bytesOf(sol.station(QStringLiteral("装配1·对象1"))->toJson());
    AsmSlotChange chg;
    QString strErr;
    REQUIRE_MESSAGE(applySlotTable(&sol, QStringLiteral("装配1"), {slot(QStringLiteral("读码"), 1, QStringLiteral("对象1"), QStringLiteral("DataCode"), AsmSlotMode::Affect)}, &chg, &strErr),
                    strErr.toStdString());
    AssemblyDef d;
    REQUIRE(assemblyDefOf(*sol.station(QStringLiteral("装配1")), &d, &strErr));
    REQUIRE(d.vecSlots.size() == 1);
    CHECK(d.vecSlots.at(0).strName == QStringLiteral("读码"));
    CHECK(sol.station(QStringLiteral("装配1·对象1"))->flow.node(QStringLiteral("读码")) != nullptr);
    CHECK(bytesOf(sol.station(QStringLiteral("装配1·目标1"))->toJson()) == bTarget1);
    CHECK(chg.lstMounted == QStringList{QStringLiteral("装配1·对象1")});
    CHECK(sol.isDirty());
    // 20261011 ZJH 不合法（位置不在表里）：拒绝、方案不动、不置脏
    sol.clearDirty();
    const QByteArray bAll = bytesOf(sol.toJson());
    CHECK_FALSE(applySlotTable(&sol, QStringLiteral("装配1"), {slot(QStringLiteral("读码"), 1, QStringLiteral("对象9"), QStringLiteral("DataCode"), AsmSlotMode::Affect)}, &chg, &strErr));
    CHECK(strErr.contains(QStringLiteral("对象9")));
    CHECK(bytesOf(sol.toJson()) == bAll);
    CHECK_FALSE(sol.isDirty());
    // 20261011 ZJH 清空：位置工位回到挂之前的样子
    REQUIRE(applySlotTable(&sol, QStringLiteral("装配1"), {}, &chg, &strErr));
    CHECK(bytesOf(sol.station(QStringLiteral("装配1·对象1"))->toJson()) == bObject1);
    CHECK(chg.lstMounted == QStringList{QStringLiteral("装配1·对象1")});
}

TEST_CASE("Q2a-T9 改拍照位置表：删掉的位置上的卡槽跟着去掉（记在改动里）；保留的位置工位卡槽照留") {
    Solution sol = twoPointSolution();
    AsmSlotChange sc;
    QString strErr;
    REQUIRE(applySlotTable(&sol, QStringLiteral("装配1"),
                           {slot(QStringLiteral("读码"), 1, QStringLiteral("对象1"), QStringLiteral("DataCode"), AsmSlotMode::Affect),
                            slot(QStringLiteral("缺陷"), 4, QStringLiteral("对象2"), QStringLiteral("Blob"), AsmSlotMode::Affect)},
                           &sc, &strErr));
    AssemblyDef d;
    REQUIRE(assemblyDefOf(*sol.station(QStringLiteral("装配1")), &d, &strErr));
    QVector<AsmPosition> vecRows;   // 20261011 ZJH 只留第 1 点
    for (const AsmPosition& p : d.vecPositions) {
        if (p.nPoint == 1) vecRows << p;
    }
    AsmTableChange chg;
    REQUIRE_MESSAGE(applyPositionRows(&sol, QStringLiteral("装配1"), vecRows, &chg, &strErr), strErr.toStdString());
    CHECK(chg.lstSlotsDropped == QStringList{QStringLiteral("缺陷")});
    REQUIRE(assemblyDefOf(*sol.station(QStringLiteral("装配1")), &d, &strErr));
    REQUIRE(d.vecSlots.size() == 1);
    CHECK(d.vecSlots.at(0).strName == QStringLiteral("读码"));
    CHECK(sol.station(QStringLiteral("装配1·对象2")) == nullptr);
    REQUIRE(sol.station(QStringLiteral("装配1·对象1")) != nullptr);
    CHECK(sol.station(QStringLiteral("装配1·对象1"))->flow.node(QStringLiteral("读码")) != nullptr);
}

// ============================================================================
// 拍照请求与卡槽判 NG（场景端口）
// ============================================================================

TEST_CASE("Q2a-T9 拍照请求带拍照阶段与要核的卡槽：拍目标 0、拍对象 1、复检 2、标定 3；只有挂了影响回复卡槽的位置才带（只记录的不进位置工位）") {
    AsmStepRig rig(1);
    AssemblyDef d = rig.pRt->def();
    d.vecSlots = {slot(QStringLiteral("读码"), 1, QStringLiteral("对象1"), QStringLiteral("DataCode"), AsmSlotMode::Affect),
                  slot(QStringLiteral("缺陷"), 4, QStringLiteral("对象1"), QStringLiteral("Blob"), AsmSlotMode::Affect),
                  slot(QStringLiteral("记录"), 1, QStringLiteral("目标1"), QStringLiteral("Blob"), AsmSlotMode::Record)};
    rig.pRt->setDef(d);
    // 20261011 ZJH 某一次请求里某个位置工位的拍照阶段（没带 = −1）
    const auto phaseOf = [](const quartz::align::PosRequest& q) {
        for (const quartz::align::PosOverride& ov : q.vecOverrides) {
            if (ov.strNode == slotnode::kShotPhase && ov.strKey == QStringLiteral("phase")) return ov.value.toInt();
        }
        return -1;
    };
    REQUIRE(rig.run(AsmAction::Target).bOk);
    QVector<quartz::align::PosRequest> vecReq = rig.pPort->lastRequests();
    REQUIRE(vecReq.size() == 1);
    CHECK(vecReq.at(0).strStation == QStringLiteral("装配1·目标1"));
    CHECK(phaseOf(vecReq.at(0)) == -1);              // 20261011 ZJH 目标1 只有只记录的卡槽：位置工位里没有拍照阶段节点
    CHECK(vecReq.at(0).lstVerdictNodes.isEmpty());
    REQUIRE(rig.run(AsmAction::Object).bOk);
    vecReq = rig.pPort->lastRequests();
    REQUIRE(vecReq.size() == 1);
    CHECK(phaseOf(vecReq.at(0)) == static_cast<int>(AsmShot::Object));
    CHECK(vecReq.at(0).lstVerdictNodes == QStringList{QStringLiteral("读码"), QStringLiteral("缺陷")});
    rig.run(AsmAction::Recheck);   // 20261011 ZJH 平台没动过：复检判超差无所谓，只看这一拍的请求
    vecReq = rig.pPort->lastRequests();
    REQUIRE(vecReq.size() == 1);
    CHECK(phaseOf(vecReq.at(0)) == static_cast<int>(AsmShot::Recheck));
    rig.setParams(trunk::kCalibWalk, {{QStringLiteral("settleMs"), 0}});
    REQUIRE(rig.run(AsmAction::Calibrate).bOk);
    vecReq = rig.pPort->lastRequests();
    REQUIRE(vecReq.size() == 1);
    CHECK(phaseOf(vecReq.at(0)) == static_cast<int>(AsmShot::Calib));
}

TEST_CASE("Q2a-T9 卡槽判 NG：拍对象工步 Failed、错误码「卡槽判 NG」、原因点名位置与卡槽、该位置记无效；同一拍还有位置没定位上时报拍照失败、两样都点名") {
    AsmStepRig rig(2);
    AssemblyDef d = rig.pRt->def();
    d.vecSlots = {slot(QStringLiteral("读码"), 1, QStringLiteral("对象1"), QStringLiteral("DataCode"), AsmSlotMode::Affect)};
    rig.pRt->setDef(d);
    rig.pPort->setSlotNg(QStringLiteral("装配1·对象1"), QStringLiteral("读码"));
    ResultTable t;
    const auto rep = rig.run(AsmAction::Object, &t);
    const auto* pNr = asmNodeOf(rep, trunk::kCapObject);
    REQUIRE(pNr != nullptr);
    CHECK(pNr->status == ToolStatus::Failed);
    CHECK(t.scalar(QStringLiteral("拍照定位·对象.err")).value(0).toInt() == static_cast<int>(AsmErr::SlotNg));
    INFO("原因：", pNr->strErr.toStdString());
    CHECK(pNr->strErr.contains(QStringLiteral("对象1")));
    CHECK(pNr->strErr.contains(QStringLiteral("读码")));
    const AsmVarsData v = rig.pRt->vars().snapshot();
    CHECK_FALSE(v.mapObjects.value(1).bValid);   // 20261011 ZJH 卡槽判 NG 的位置记无效（不拿它去算）
    CHECK(v.mapObjects.value(2).bValid);
    // 20261011 ZJH 同一拍对象2 也没定位上：拍照失败优先（算不了），卡槽 NG 也写进原因
    rig.pPort->setLost(QStringLiteral("装配1·对象2"), true);
    ResultTable t2;
    const auto rep2 = rig.run(AsmAction::Object, &t2);
    const auto* pNr2 = asmNodeOf(rep2, trunk::kCapObject);
    REQUIRE(pNr2 != nullptr);
    CHECK(t2.scalar(QStringLiteral("拍照定位·对象.err")).value(0).toInt() == static_cast<int>(AsmErr::CaptureFailed));
    INFO("原因：", pNr2->strErr.toStdString());
    CHECK(pNr2->strErr.contains(QStringLiteral("对象2")));
    CHECK(pNr2->strErr.contains(QStringLiteral("读码")));
}

// ============================================================================
// 图像级（真位置工位、真端口）
// ============================================================================

TEST_CASE("Q2a-T9 图像级：阶段 1 影响回复卡槽判 NG → 拍对象动作回 NG（卡槽判 NG，点名位置与卡槽）；判 OK 照常 OK，卡槽跟着 Mark 的位姿、拿到输入图") {
    AsmSlotProbe::clear();
    {
        AsmImageRig rig(1);
        mountProbes(rig, {slot(QStringLiteral("探针"), 1, QStringLiteral("对象1"), QStringLiteral("AsmSlotProbe"), AsmSlotMode::Affect)}, QStringLiteral("探针"));
        rig.start();
        const AsmCompletion c = rig.fire(AsmAction::Object);
        INFO("错误：", c.strErr.toStdString(), " 码 ", static_cast<int>(c.eErr));
        CHECK_FALSE(c.bOk);
        CHECK(c.eErr == AsmErr::SlotNg);
        CHECK(c.strErr.contains(QStringLiteral("对象1")));
        CHECK(c.strErr.contains(QStringLiteral("探针")));
    }
    AsmSlotProbe::clear();
    {
        AsmImageRig rig(1);
        mountProbes(rig, {slot(QStringLiteral("探针"), 1, QStringLiteral("对象1"), QStringLiteral("AsmSlotProbe"), AsmSlotMode::Affect)});
        rig.start();
        const AsmCompletion c = rig.fire(AsmAction::Object);
        INFO("错误：", c.strErr.toStdString());
        CHECK(c.bOk);
        const QVector<AsmSlotProbe::Hit> vec = AsmSlotProbe::hitsOf(QStringLiteral("探针"));
        REQUIRE(vec.size() == 1);
        CHECK(vec.at(0).strStation == QStringLiteral("装配1·对象1"));
        CHECK(vec.at(0).nPhase == static_cast<int>(AsmShot::Object));
        CHECK(vec.at(0).bImage);
        // 20261011 ZJH 工件放偏 (0.2, −0.15) mm、0.02 mm/px：Mark 的基准平移有几个像素（跟随位姿，不是单位阵）
        MESSAGE("探针看到的基准平移 (", vec.at(0).dRow, ", ", vec.at(0).dCol, ")");
        CHECK(std::hypot(vec.at(0).dRow, vec.at(0).dCol) > 1.0);
    }
}

TEST_CASE("Q2a-T9 图像级：全流程里阶段 1 卡槽只在拍对象（闭环每轮）时跑、阶段 4 卡槽只在复检时跑一次；门关着的那一拍卡槽跳过、不判 NG") {
    AsmSlotProbe::clear();
    AsmImageRig rig(1);
    mountProbes(rig, {slot(QStringLiteral("来料"), 1, QStringLiteral("对象1"), QStringLiteral("AsmSlotProbe"), AsmSlotMode::Affect),
                      slot(QStringLiteral("质检"), 4, QStringLiteral("对象1"), QStringLiteral("AsmSlotProbe"), AsmSlotMode::Affect)});
    rig.start();
    rig.pAsm->runtime(QStringLiteral("装配1"))->setNodeParam(trunk::kJudge, QStringLiteral("precD"), 0.1);   // 20261011 ZJH 单点小 Mark 定角：同 Q1-11 用例
    rig.pSa->runner(QStringLiteral("装配1"))->setParams(trunk::kRecheck, {{QStringLiteral("tolD"), 0.1}}, nullptr);
    QThread::msleep(50);
    const AsmCompletion c = rig.fire(AsmAction::Full);
    INFO("错误：", c.strErr.toStdString(), " 码 ", static_cast<int>(c.eErr));
    CHECK(c.bOk);
    const QVector<AsmSlotProbe::Hit> vecIn = AsmSlotProbe::hitsOf(QStringLiteral("来料"));
    const QVector<AsmSlotProbe::Hit> vecQc = AsmSlotProbe::hitsOf(QStringLiteral("质检"));
    REQUIRE_FALSE(vecIn.isEmpty());
    for (const AsmSlotProbe::Hit& h : vecIn) CHECK(h.nPhase == static_cast<int>(AsmShot::Object));
    REQUIRE(vecQc.size() == 1);
    CHECK(vecQc.at(0).nPhase == static_cast<int>(AsmShot::Recheck));
    MESSAGE("来料跑了 ", vecIn.size(), " 次（闭环每轮拍对象一次）");
}
