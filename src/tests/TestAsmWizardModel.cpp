// 20261011 ZJH Q2e-T5 新建装配工位向导的模型（设计 docs/superpowers/specs/2026-10-11-quartz-q2e-asm-wizard-design.md §4）。
//
// 为什么非测不可：
//   · 每一步「能不能往下走」与原因是向导的骨架——没相机时还让点「生成主干」，用户会得到一个建不起来的工位和一句莫名其妙的报错；
//   · 位置数滑块增减时已填的行必须保留：用户填好相机再拉一下滑块，填的东西没了，比没有向导还糟；
//   · 标定行要说清哪些相机这样标不了（只拍目标的相机要标定板，Q9 / Q10）——否则用户以为「全部开始」坏了；
//   · 试跑汇总是向导交给用户的验收数字，算错了就是骗人。
#include <doctest/doctest.h>

#include "AsmWizardModel.h"   // 被测
#include "AsmTrunk.h"         // trunk 节点名、positionStationName
#include "AsmCalibCore.h"     // 20261026 ZJH P2-f2b asmCalibFingerprint：标定行按指纹核
#include <QDateTime>
#include <algorithm>
#include <string>

using namespace quartz::assembly;
using quartz::ui::AsmWizardCalibKey;
using quartz::ui::AsmWizardCalibRow;
using quartz::ui::AsmWizardModel;

namespace {

// 20261011 ZJH 一个目录里某个选项（没有就停这条用例：不能对空指针取值）
AsmChoice choiceIn(const QVector<AsmChoice>& vec, const QString& strId) {
    const auto it = std::find_if(vec.cbegin(), vec.cend(), [&strId](const AsmChoice& c) { return c.strId == strId; });
    REQUIRE_MESSAGE(it != vec.cend(), "目录里没有选项 " << strId.toStdString());
    return *it;
}

// 20261011 ZJH 预览里一共几项（门 + 卡片）
int previewItems(const AsmWizardModel& m) {
    int n = 0;
    for (const auto& col : m.previewColumns()) n += static_cast<int>(col.vecItems.size());
    return n;
}

// 20261011 ZJH 预览里有没有某个节点
bool previewHas(const AsmWizardModel& m, const QString& strNode) {
    for (const auto& col : m.previewColumns()) {
        for (const auto& it : col.vecItems) {
            if (it.strNode == strNode) return true;
        }
    }
    return false;
}

// 20261011 ZJH 一行标定（按标题找；没有就停）
AsmWizardCalibRow calibRowOf(const QVector<AsmWizardCalibRow>& vec, const QString& strTitle) {
    const auto it = std::find_if(vec.cbegin(), vec.cend(), [&strTitle](const AsmWizardCalibRow& r) { return r.strTitle == strTitle; });
    REQUIRE_MESSAGE(it != vec.cend(), "标定表里没有行 " << strTitle.toStdString());
    return *it;
}

// 20261011 ZJH 一个两台相机、没有通道、方案里已有「装配1」的空白新建
AsmWizardModel freshModel() {
    AsmWizardModel m;
    m.reset({QStringLiteral("检测A"), QStringLiteral("装配1")}, {QStringLiteral("相机1"), QStringLiteral("相机2")}, {});
    return m;
}

// 20261106 ZJH 现场简化 P5：表里只用一台相机时新行挂它——要「相机1 管点 1、相机2 管点 2」的用例加完行后用它把第 2 对（第 3、4 行）挂到相机2
//（原来靠按点号轮换上去）
void pairTwoOnCamera2(AsmWizardModel& m) {
    for (int i = 2; i < 4 && i < m.positionCount(); ++i) {
        AsmPosition p = m.def().vecPositions.at(i);
        p.strCamera = QStringLiteral("相机2");
        m.setPosition(i, p);
    }
}

}   // namespace

// 20261103 ZJH P5：步骤走法挪到 AsmSteps（六步随时能点，见 TestAsmSteps.cpp），这里不再核步号
TEST_CASE("Q2e-T5 新建空白：缺省名跳过已有工位、缺省定义第一台相机两行；没相机时草稿不合法且原因提「设备」") {
    AsmWizardModel m = freshModel();
    CHECK(m.name() == QStringLiteral("装配2"));
    CHECK_FALSE(m.created());
    REQUIRE(m.positionCount() == 2);
    CHECK(m.def().vecPositions.at(0).strName == QStringLiteral("目标1"));
    CHECK(m.def().vecPositions.at(1).strName == QStringLiteral("对象1"));
    CHECK(m.def().vecPositions.at(0).strCamera == QStringLiteral("相机1"));
    CHECK(m.triggerId() == QStringLiteral("manual"));
    CHECK(m.motionId() == QStringLiteral("sim"));
    QString strWhy;
    CHECK_MESSAGE(m.draftValid(&strWhy), strWhy.toStdString());
    AsmWizardModel none;
    none.reset({}, {}, {});
    CHECK_FALSE(none.draftValid(&strWhy));
    CHECK(strWhy.contains(QStringLiteral("设备")));
}

TEST_CASE("Q2e-T5 工位名：空名、撞名（已有工位 / 它的派生名）走不下去并说原因；建过之后不能改名") {
    AsmWizardModel m;
    m.reset({QStringLiteral("检测A"), QStringLiteral("装配5·目标1")}, {QStringLiteral("相机1")}, {});
    QString strWhy;
    m.setName(QStringLiteral("   "));
    CHECK_FALSE(m.draftValid(&strWhy));
    CHECK_FALSE(strWhy.isEmpty());
    m.setName(QStringLiteral("检测A"));
    CHECK_FALSE(m.draftValid(&strWhy));
    CHECK(strWhy.contains(QStringLiteral("检测A")));
    m.setName(QStringLiteral("装配5"));
    CHECK_FALSE(m.draftValid(&strWhy));   // 20261011 ZJH 「装配5·目标1」已在方案里：建起来位置工位名会撞
    m.setName(QStringLiteral("  贴片 ") );
    CHECK_MESSAGE(m.draftValid(&strWhy), strWhy.toStdString());
    CHECK(m.name() == QStringLiteral("贴片"));   // 20261011 ZJH 去掉首尾空白
    m.markCreated(QStringLiteral("贴片"));
    m.setName(QStringLiteral("别的名字"));
    CHECK(m.name() == QStringLiteral("贴片"));   // 20261011 ZJH 名字进了位置工位名与标定目录：建了就不改（Q2e-R8）
}

TEST_CASE("Q2e-T5 位置数夹在 1–16；加行按点号起名（目标2 / 对象2 …、相机按点轮换），减行从尾部减；已填的行保留") {
    AsmWizardModel m = freshModel();
    REQUIRE(m.positionCount() == 2);   // 20261011 ZJH 下面按下标取行：先判长度（Debug 下越界弹框挂住进程）
    AsmPosition p0 = m.def().vecPositions.at(0);
    p0.strCamera = QStringLiteral("相机2");   // 20261011 ZJH 用户改过第一行的相机
    m.setPosition(0, p0);
    m.setPositionCount(4);
    REQUIRE(m.positionCount() == 4);
    CHECK(m.def().vecPositions.at(0).strCamera == QStringLiteral("相机2"));   // 20261011 ZJH 已填的保留
    CHECK(m.def().vecPositions.at(2).strName == QStringLiteral("目标2"));
    CHECK(m.def().vecPositions.at(2).eRole == AsmRole::Target);
    CHECK(m.def().vecPositions.at(2).nPoint == 2);
    CHECK(m.def().vecPositions.at(3).strName == QStringLiteral("对象2"));
    CHECK(m.def().vecPositions.at(3).eRole == AsmRole::Object);
    CHECK(m.def().vecPositions.at(3).strCamera == QStringLiteral("相机2"));   // 20261011 ZJH 点 2 → 第二台相机
    QString strWhy;
    CHECK_MESSAGE(m.draftValid(&strWhy), strWhy.toStdString());
    m.setPositionCount(3);   // 20261011 ZJH 单数：点 2 缺对象位置
    CHECK(m.positionCount() == 3);
    CHECK_FALSE(m.draftValid(&strWhy));
    CHECK(strWhy.contains(QStringLiteral("点 2")));
    m.setPositionCount(99);
    CHECK(m.positionCount() == kAsmMaxPositions);
    m.setPositionCount(0);
    REQUIRE(m.positionCount() == 1);
    CHECK(m.def().vecPositions.at(0).strCamera == QStringLiteral("相机2"));   // 20261011 ZJH 一路增减，第一行还是用户填的
    // 20261011 ZJH 用户把一行改成了「目标2」：再加行时不撞名
    m.setPositionCount(2);
    REQUIRE(m.positionCount() == 2);
    AsmPosition p1 = m.def().vecPositions.at(1);
    p1.strName = QStringLiteral("目标2");
    m.setPosition(1, p1);
    m.setPositionCount(3);
    REQUIRE(m.positionCount() == 3);
    CHECK(m.def().vecPositions.at(2).strName != QStringLiteral("目标2"));
}

// 20261103 ZJH P5：原「步骤」用例——六步的走法与做没做完挪到 AsmSteps（TestAsmSteps.cpp）；模型这边只剩「对着哪个工位」（20261106 ZJH 试跑记录随试跑撤了）
TEST_CASE("Q2e-T5 对着工位：markCreated 之后对着它、名字锁住") {
    AsmWizardModel m = freshModel();
    CHECK_FALSE(m.created());
    CHECK(m.createdName().isEmpty());
    m.markCreated(m.name());
    CHECK(m.created());
    CHECK(m.createdName() == QStringLiteral("装配2"));
}

// 20261106 ZJH 现场简化 P5（AlignSim 实测：单相机做双目标，新加的位置挂到了方案里另一台相机上）：表里只用了一台相机，新行就挂它；
// 用了两台照旧按点号轮换
TEST_CASE("FieldSimplify P5 wizard model: new rows go on the only camera the table uses; with two cameras they rotate by point") {
    AsmWizardModel m;
    // 20261106 ZJH 方案里三台：按点号轮换时点 2 会落到「相机2」，与「挂唯一那台」分得开（变异 P5-9：两台时轮换碰巧也落在 Cam1）
    m.reset(QStringList(), {QStringLiteral("相机1"), QStringLiteral("相机2"), QStringLiteral("Cam1")}, QStringList());
    AssemblyDef d = m.def();
    for (AsmPosition& p : d.vecPositions) p.strCamera = QStringLiteral("Cam1");   // 20261106 ZJH 表里全在 Cam1
    m.setDef(d);
    m.setPositionCount(m.positionCount() + 2);   // 20261106 ZJH 加一对（点 2）
    const auto& vec = m.def().vecPositions;
    CHECK(vec.at(vec.size() - 1).strCamera == QStringLiteral("Cam1"));
    CHECK(vec.at(vec.size() - 2).strCamera == QStringLiteral("Cam1"));
    // 20261106 ZJH 两台都用着：照旧按点号轮换（点 3 → 方案里第三台），不挂表里第一台
    d = m.def();
    d.vecPositions[0].strCamera = QStringLiteral("相机1");
    m.setDef(d);
    m.setPositionCount(m.positionCount() + 1);
    CHECK(m.def().vecPositions.last().strCamera == QStringLiteral("Cam1"));
}

// 20261106 ZJH 现场简化 P4：PLC 整数倍率写进草稿的 plc.intExp，钳到 1–4
TEST_CASE("FieldSimplify P4 wizard model: the PLC integer exponent goes into the draft clamped to 1-4") {
    AsmWizardModel m = freshModel();
    CHECK(m.def().plc.nIntExp == 3);
    m.setPlcIntExp(2);
    CHECK(m.def().plc.nIntExp == 2);
    m.setPlcIntExp(0);
    CHECK(m.def().plc.nIntExp == 1);
    m.setPlcIntExp(9);
    CHECK(m.def().plc.nIntExp == 4);
}

TEST_CASE("Q2e-T5 工步预览：关闭环少两项、复检随第 1 步勾选；可选工段开关（闭环可点、复检只显示）") {
    AsmWizardModel m = freshModel();
    const int nAll = previewItems(m);
    CHECK(previewHas(m, trunk::kLoop));
    m.setLoop(false);
    CHECK(previewItems(m) == nAll - 2);
    CHECK_FALSE(previewHas(m, trunk::kLoop));
    CHECK_FALSE(previewHas(m, trunk::kGateLoop));
    CHECK_FALSE(m.def().sections.bLoop);
    m.setRecheck(false);
    CHECK(previewItems(m) == nAll - 4);
    CHECK_FALSE(previewHas(m, trunk::kRecheck));
    const auto vecSec = m.sections();
    REQUIRE(vecSec.size() == 2);
    CHECK(vecSec.at(0).eSection == AsmSection::Loop);
    CHECK_FALSE(vecSec.at(0).bOn);
    CHECK(vecSec.at(0).bEditable);
    CHECK(vecSec.at(1).eSection == AsmSection::Recheck);
    CHECK_FALSE(vecSec.at(1).bOn);
    CHECK(vecSec.at(1).bEditable);   // 20261103 ZJH P5：复检在 ④ 也能改（与 ① 的复检芯片同一处）
    m.setLoop(true);
    m.setRecheck(true);
    CHECK(previewItems(m) == nAll);
}

TEST_CASE("Q2e-T5 标定行：管对象的相机按标定库出已标定（残差 µm）/ 未做；同相机的目标随对象；只拍目标的相机标「要标定板（Q9 / Q10）」；旋转中心随平台标定；手眼标定灰（Q9）") {
    AsmWizardModel m = freshModel();
    m.setPositionCount(4);   // 20261011 ZJH 相机1：目标1、对象1；相机2：目标2、对象2
    REQUIRE(m.positionCount() == 4);
    // 20261106 ZJH 现场简化 P5：表里只用一台相机时新行挂它——目标2 自己挂到相机2（原来靠按点号轮换上去）
    AsmPosition p2 = m.def().vecPositions.at(2);
    p2.strCamera = QStringLiteral("相机2");
    m.setPosition(2, p2);
    AsmPosition p3 = m.def().vecPositions.at(3);
    p3.strCamera = QStringLiteral("相机1");   // 20261011 ZJH 对象2 也挂到相机1：相机2 只拍目标
    m.setPosition(3, p3);
    AsmWizardCalibKey k;
    k.strCamera = QStringLiteral("相机1");
    k.eRole = AsmRole::Object;
    k.dMaxResidualMm = 0.0032;
    k.nTsMs = QDateTime(QDate(2026, 10, 11), QTime(16, 40)).toMSecsSinceEpoch();
    const QVector<AsmWizardCalibRow> rows = m.calibRows({k});
    const AsmWizardCalibRow obj1 = calibRowOf(rows, QStringLiteral("相机1 · 对象"));
    CHECK(obj1.bDone);
    CHECK(obj1.bCanCalib);
    CHECK(obj1.strStatus.contains(QStringLiteral("3.2")));
    CHECK(obj1.strStatus.contains(QStringLiteral("µm")));
    const AsmWizardCalibRow tgt1 = calibRowOf(rows, QStringLiteral("相机1 · 目标"));
    CHECK_FALSE(tgt1.bDone);
    CHECK(tgt1.bCanCalib);   // 20261011 ZJH 同一台相机管对象：目标随对象一起标
    const AsmWizardCalibRow tgt2 = calibRowOf(rows, QStringLiteral("相机2 · 目标"));
    CHECK_FALSE(tgt2.bCanCalib);
    CHECK(tgt2.strStatus.contains(QStringLiteral("标定点")));      // 20261012 ZJH Q9b-T3：只拍目标的相机加一个标定点就能标
    CHECK(tgt2.strStatus.contains(QStringLiteral("① 拍照位置")));   // 20261103 ZJH P5：指去六步的「① 拍照位置」加标定点
    CHECK_FALSE(tgt2.strStatus.contains(QStringLiteral("标定板")));
    const AsmWizardCalibRow rot = calibRowOf(rows, QStringLiteral("旋转中心"));
    CHECK(rot.bDone);   // 20261011 ZJH 管对象的相机都标过了：随平台标定一起出
    const AsmWizardCalibRow he = calibRowOf(rows, QStringLiteral("手眼标定"));
    CHECK_FALSE(he.bCanCalib);
    CHECK(he.strStatus.contains(QStringLiteral("眼在手外")));           // 20261012 ZJH Q9b-T3：眼在手外就是上面的标定
    CHECK_FALSE(he.strStatus.contains(QStringLiteral("机械手平台才有")));   // 20261012 ZJH 平台可以就是机械手了：不再这么说
    // 20261011 ZJH 什么都没标：对象行未做、旋转中心未做
    const QVector<AsmWizardCalibRow> none = m.calibRows({});
    CHECK_FALSE(calibRowOf(none, QStringLiteral("相机1 · 对象")).bDone);
    CHECK_FALSE(calibRowOf(none, QStringLiteral("旋转中心")).bDone);
}

TEST_CASE("Q2e-T5 选项：机械手 / UVW / 随动 / 眼在手上可用（Q4、Q9a、Q10b 起；一键调优 Q5 起可用，见 Q5-T7）；PLC 触发与运动没通道时不可用、有通道可选并写进草稿；选不可用的拒") {
    AsmWizardModel m = freshModel();
    CHECK(choiceIn(m.platformChoices(), QStringLiteral("robot")).bAvailable);   // 20261012 ZJH Q9a：机械手能选了
    CHECK(choiceIn(m.platformChoices(), QStringLiteral("uvw")).bAvailable);   // 20261011 ZJH Q4-T6：UVW 模组能选了
    // 20261014 ZJH Q10b-T6 翻锚点：随动、眼在手上都能选了（挂在每个拍照位置上，按相机联动）
    CHECK(choiceIn(m.mountChoices(), QStringLiteral("follow")).bAvailable);
    CHECK(choiceIn(m.mountChoices(), QStringLiteral("followRot")).bAvailable);
    // 20261012 ZJH Q5-T7 翻锚点：一键调优不再写「Q5 提供」——还没建时灰、说先生成主干
    const AsmChoice tune = m.autoTuneChoice({}, true);
    CHECK_FALSE(tune.bAvailable);
    CHECK(tune.strWhyNot.contains(QStringLiteral("主干")));
    CHECK_FALSE(tune.strWhyNot.contains(QStringLiteral("Q5")));
    CHECK_FALSE(choiceIn(m.triggerChoices(), QStringLiteral("plc")).bAvailable);
    QString strWhy;
    CHECK_FALSE(m.setTrigger(QStringLiteral("plc"), QStringLiteral("PLC1"), &strWhy));   // 20261011 ZJH 方案里没有通道
    CHECK(strWhy.contains(QStringLiteral("通道")));
    CHECK_FALSE(m.setTrigger(QStringLiteral("io"), QString(), &strWhy));   // 20261018 ZJH Q13e-T5 翻锚点：方案里没有 IO 设备（不再写「Q13 提供」）
    CHECK(strWhy.contains(QStringLiteral("IO 设备")));
    CHECK(m.triggerId() == QStringLiteral("manual"));
    // 20261011 ZJH 有通道的方案：PLC 触发与运动都能选，写进草稿；换回手动 / 仿真关掉
    AsmWizardModel p;
    p.reset({}, {QStringLiteral("相机1")}, {QStringLiteral("PLC1")});
    CHECK(p.motionId() == QStringLiteral("plc"));   // 20261011 ZJH 有通道时缺省运动走 PLC
    CHECK(choiceIn(p.triggerChoices(), QStringLiteral("plc")).bAvailable);
    REQUIRE(p.setTrigger(QStringLiteral("plc"), QStringLiteral("PLC1"), &strWhy));
    CHECK(p.def().plc.bEnabled);
    CHECK(p.def().plc.strChannel == QStringLiteral("PLC1"));
    CHECK(p.triggerId() == QStringLiteral("plc"));
    REQUIRE(p.setTrigger(QStringLiteral("manual"), QString(), &strWhy));
    CHECK_FALSE(p.def().plc.bEnabled);
    REQUIRE(p.setMotion(QStringLiteral("sim"), QString(), &strWhy));
    CHECK(p.def().motion.eKind == AsmMotionKind::Sim);
    CHECK_FALSE(p.setMotion(QStringLiteral("plc"), QStringLiteral("没有这个通道"), &strWhy));   // 20261011 ZJH 通道不在方案里
    CHECK(p.def().motion.eKind == AsmMotionKind::Sim);
    REQUIRE(p.setMotion(QStringLiteral("plc"), QStringLiteral("PLC1"), &strWhy));
    CHECK(p.def().motion.eKind == AsmMotionKind::Plc);
    CHECK(p.def().motion.strChannel == QStringLiteral("PLC1"));
}

TEST_CASE("Q2e-T5 宿主读回方案里那份定义（带位置工位名）：草稿换成它，名字不动") {
    AsmWizardModel m = freshModel();
    REQUIRE(m.positionCount() == 2);
    m.markCreated(m.name());
    AssemblyDef d = m.def();
    for (AsmPosition& p : d.vecPositions) p.strStation = positionStationName(m.name(), p.strName);
    d.sections.bLoop = false;
    m.setDef(d);
    CHECK(m.def().vecPositions.at(0).strStation == positionStationName(QStringLiteral("装配2"), QStringLiteral("目标1")));
    CHECK_FALSE(m.def().sections.bLoop);
    CHECK(m.name() == QStringLiteral("装配2"));
}

TEST_CASE("Q2e-T6 换上下文（方案重铺之后）：草稿、名字不动；相机、通道、工位名换新") {
    AsmWizardModel m = freshModel();
    REQUIRE(m.positionCount() == 2);
    m.setPositionCount(4);
    m.setContext({QStringLiteral("检测A"), QStringLiteral("装配1"), QStringLiteral("装配9")},
                 {QStringLiteral("相机1"), QStringLiteral("相机2"), QStringLiteral("相机3")}, {QStringLiteral("PLC1")});
    CHECK(m.positionCount() == 4);   // 20261011 ZJH 草稿不动
    CHECK(m.name() == QStringLiteral("装配2"));
    CHECK(m.cameras().size() == 3);
    CHECK(m.channels() == QStringList{QStringLiteral("PLC1")});
    CHECK(choiceIn(m.triggerChoices(), QStringLiteral("plc")).bAvailable);   // 20261011 ZJH 有通道了
    m.setName(QStringLiteral("装配9"));
    QString strWhy;
    CHECK_FALSE(m.draftValid(&strWhy));   // 20261011 ZJH 新上下文里有「装配9」
    m.setName(QStringLiteral("装配3"));
    m.markCreated(QStringLiteral("装配3"));
    m.setContext({QStringLiteral("检测A")}, {QStringLiteral("相机1")}, {});
    CHECK(m.created());
    CHECK(m.name() == QStringLiteral("装配3"));
}

// ============================================================================
// 20261011 ZJH Q4-T6 向导第 1 步选运控平台（设计 docs/superpowers/specs/2026-10-11-quartz-q4-platform-kin-design.md §3）
// ============================================================================

TEST_CASE("Q4-T6 向导选平台：UVW 写进草稿（逻辑轴向 +1、BV 缺省连接点）、换构型连接点回缺省、改滑块 / 连接点 / σ / 允许转角；θXY 轴向按钮改物理轴向；换回 XYθ 恢复原来的轴向；机械手拒") {
    AsmWizardModel m = freshModel();
    CHECK(m.platformId() == QStringLiteral("xyd"));
    m.setSign(1, 1);   // 20261011 ZJH XYθ 的 Y 轴向改成 +1（换回来时要恢复）
    QString strWhy;
    REQUIRE(m.setPlatform(QStringLiteral("uvw"), &strWhy));
    CHECK(m.platformId() == QStringLiteral("uvw"));
    CHECK(m.def().stage.eKind == quartz::align::StageKind::Uvw);
    CHECK(m.def().platform.sign.nX == 1);   // 20261011 ZJH 逻辑轴向 +1（物理方向在 σ）
    CHECK(m.def().platform.sign.nY == 1);
    CHECK(m.def().platform.sign.nD == 1);
    CHECK(m.def().stage.uvw.eLayout == quartz::align::UvwLayout::X1X2Y);
    CHECK(m.def().stage.uvw.arrAxis[2].vLink.dX == -57.0);   // 20261011 ZJH X1X2Y 的 BV 缺省连接点
    CHECK(m.draftValid(&strWhy));
    // 20261011 ZJH 换构型：连接点回那个构型的缺省；滑块与允许转角保留
    m.setUvwSlider(quartz::align::UvwSlider::Moving);
    m.setUvwMaxDeg(6.0);
    m.setUvwLayout(quartz::align::UvwLayout::XY1Y2);
    CHECK(m.def().stage.uvw.eLayout == quartz::align::UvwLayout::XY1Y2);
    CHECK(m.def().stage.uvw.arrAxis[0].vLink.dX == 70.0);
    CHECK(m.def().stage.uvw.eSlider == quartz::align::UvwSlider::Moving);
    CHECK(m.def().stage.uvw.dMaxDeg == 6.0);
    m.setUvwAxis(1, -80.0, 79.0, -1);   // 20261011 ZJH Y1 连接点与方向
    CHECK(m.def().stage.uvw.arrAxis[1].vLink.dX == -80.0);
    CHECK(m.def().stage.uvw.arrAxis[1].nSigma == -1);
    CHECK(m.draftValid(&strWhy));
    // 20261011 ZJH 连接点几何让正解在允许转角内不唯一：第 1 步走不下去，原因点名
    m.setUvwLayout(quartz::align::UvwLayout::X1X2Y);
    m.setUvwAxis(0, 8.0, 61.0, 1);
    m.setUvwAxis(1, 51.0, 58.0, 1);
    m.setUvwMaxDeg(10.0);
    CHECK_FALSE(m.draftValid(&strWhy));
    CHECK(strWhy.contains(QStringLiteral("不唯一")));
    // 20261011 ZJH θXY：轴向按钮改的是物理轴向，逻辑轴向保持 +1
    REQUIRE(m.setPlatform(QStringLiteral("dxy"), &strWhy));
    CHECK(m.def().stage.eKind == quartz::align::StageKind::Dxy);
    m.setSign(2, 1);
    CHECK(m.def().stage.dxySign.nD == 1);
    CHECK(m.def().platform.sign.nD == 1);
    m.setSign(2, -1);
    CHECK(m.def().stage.dxySign.nD == -1);
    CHECK(m.def().platform.sign.nD == 1);
    CHECK(m.draftValid(&strWhy));
    // 20261011 ZJH 换回 XYθ：恢复刚才的 XYθ 轴向（Y +1）
    REQUIRE(m.setPlatform(QStringLiteral("xyd"), &strWhy));
    CHECK(m.def().stage.eKind == quartz::align::StageKind::Xyd);
    CHECK(m.def().platform.sign.nY == 1);
    CHECK(m.def().platform.sign.nD == -1);
    // 20261011 ZJH 机械手：Q9 → 20261012 ZJH Q9a 起能选（细节见 Q9a-T1 用例）
    REQUIRE(m.setPlatform(QStringLiteral("robot"), &strWhy));
    CHECK(m.platformId() == QStringLiteral("robot"));
    // 20261011 ZJH 宿主读回一份 UVW 定义（建过之后回第 1 步）：平台 id 跟着变
    AsmWizardModel n = freshModel();
    AssemblyDef d = n.def();
    d.stage.eKind = quartz::align::StageKind::Uvw;
    d.stage.uvw = quartz::align::uvwDefaultParam(quartz::align::UvwLayout::X1X2Y1Y2);
    d.platform.sign = quartz::align::AxisSign{1, 1, 1};
    n.setDef(d);
    CHECK(n.platformId() == QStringLiteral("uvw"));
    REQUIRE(n.setPlatform(QStringLiteral("xyd"), &strWhy));
    CHECK(n.def().platform.sign.nY == -1);   // 20261011 ZJH 读回的是 UVW、没记过 XYθ 轴向：回 XYθ 出厂口径
}

// ============================================================================
// 20261012 ZJH Q4 整分支评审修正（B-5 / B-6 / A-10）
// ============================================================================

TEST_CASE("Q4R-B5 向导：建过之后换平台、停手生效读回同一工位、再换回——XYθ 轴向、UVW 参数、θXY 物理轴向都还记得；开新工位才回出厂") {
    AsmWizardModel m = freshModel();
    m.markCreated(QStringLiteral("装配2"));   // 20261012 ZJH 已建（读回的是同一工位）
    m.setSign(1, 1);                          // 20261012 ZJH 现场 Y 轴向朝上：X+ Y+ D−
    QString strWhy;
    REQUIRE(m.setPlatform(QStringLiteral("uvw"), &strWhy));
    m.setUvwAxis(0, 60.2, -51.7, -1);         // 20261012 ZJH 现场量的连接点与方向
    m.setDef(m.def());                        // 20261012 ZJH 停手生效后宿主读回：方案里现在是 UVW
    REQUIRE(m.setPlatform(QStringLiteral("xyd"), &strWhy));
    CHECK(m.def().platform.sign.nY == 1);     // 20261012 ZJH 原来读回把记忆清成出厂 (+1, −1, −1)
    REQUIRE(m.setPlatform(QStringLiteral("uvw"), &strWhy));   // 20261012 ZJH UVW 参数的记忆：连接点还是现场量的
    CHECK(m.def().stage.uvw.arrAxis[0].vLink.dX == 60.2);
    CHECK(m.def().stage.uvw.arrAxis[0].nSigma == -1);
    REQUIRE(m.setPlatform(QStringLiteral("dxy"), &strWhy));   // 20261012 ZJH θXY 物理轴向的记忆
    m.setSign(0, -1);
    REQUIRE(m.setPlatform(QStringLiteral("uvw"), &strWhy));
    CHECK(m.def().stage.uvw.arrAxis[0].vLink.dX == 60.2);
    REQUIRE(m.setPlatform(QStringLiteral("dxy"), &strWhy));
    CHECK(m.def().stage.dxySign.nX == -1);
    // 20261012 ZJH 开新工位：都回出厂
    m.reset({QStringLiteral("检测A")}, {QStringLiteral("相机1")}, {});
    REQUIRE(m.setPlatform(QStringLiteral("uvw"), &strWhy));
    CHECK(m.def().stage.uvw.arrAxis[0].vLink.dX == 67.5);
    REQUIRE(m.setPlatform(QStringLiteral("xyd"), &strWhy));
    CHECK(m.def().platform.sign.nY == -1);
}

TEST_CASE("Q4R-A10 向导：老工位运动输出是「无」（向导下拉里显示仿真）时换成 UVW / θXY——运动输出跟着换成仿真（UVW / θXY 要有运动输出）") {
    AsmWizardModel m = freshModel();
    AssemblyDef d = m.def();
    d.motion.eKind = AsmMotionKind::None;   // 20261012 ZJH 方案里的老工位：没有运动输出
    m.setDef(d);
    QString strWhy;
    REQUIRE(m.setPlatform(QStringLiteral("uvw"), &strWhy));
    CHECK(m.def().motion.eKind == AsmMotionKind::Sim);
    m.setDef(d);
    REQUIRE(m.setPlatform(QStringLiteral("dxy"), &strWhy));
    CHECK(m.def().motion.eKind == AsmMotionKind::Sim);
}

TEST_CASE("Q5-T7 一键调优选项：没接钩子 / 没建 / 没有可调的工具时灰并说原因；有就亮、提示点名前三个") {
    AsmWizardModel m = freshModel();
    CHECK_FALSE(m.autoTuneChoice({QStringLiteral("装配1·目标1 · 卡尺1")}, false).bAvailable);   // 20261012 ZJH 没接钩子
    CHECK(m.autoTuneChoice({}, false).strWhyNot.contains(QStringLiteral("没接上")));
    CHECK_FALSE(m.autoTuneChoice({QStringLiteral("装配1·目标1 · 卡尺1")}, true).bAvailable);    // 20261012 ZJH 没建
    m.markCreated(QStringLiteral("装配1"));
    const AsmChoice none = m.autoTuneChoice({}, true);   // 20261012 ZJH 建了、没有可调的
    CHECK_FALSE(none.bAvailable);
    CHECK(none.strWhyNot.contains(QStringLiteral("卡尺")));
    const QStringList lst{QStringLiteral("装配1·目标1 · 卡尺1"), QStringLiteral("装配1·目标1 · 找圆1"), QStringLiteral("装配1·对象1 · 卡尺2"),
                          QStringLiteral("装配1·对象1 · 拟合直线1")};
    const AsmChoice some = m.autoTuneChoice(lst, true);
    CHECK(some.bAvailable);
    CHECK(some.strWhyNot.contains(QStringLiteral("4")));
    CHECK(some.strWhyNot.contains(QStringLiteral("卡尺1")));
    CHECK_FALSE(some.strWhyNot.contains(QStringLiteral("拟合直线1")));   // 20261012 ZJH 只点名前三个
    CHECK(some.strWhyNot.contains(QStringLiteral("…")));
}

// ============================================================================
// 20261012 ZJH Q9a-T1 向导选机械手（设计 docs/superpowers/specs/2026-10-12-quartz-q9a-robot-stage-design.md §1.3）
// ============================================================================

TEST_CASE("Q9a-T1 wizard: robot platform — logical sign +1, motion none becomes sim; sign buttons change the controller directions; base and range in the draft, a bad range blocks step 1; remembered across platform switches, reset on a new station") {
    AsmWizardModel m = freshModel();
    QString strWhy;
    REQUIRE(m.setPlatform(QStringLiteral("robot"), &strWhy));
    CHECK(m.platformId() == QStringLiteral("robot"));
    CHECK(m.def().stage.eKind == quartz::align::StageKind::Robot);
    CHECK(m.def().platform.sign.nX == 1);   // 20261012 ZJH 逻辑轴向 +1（物理方向在机械手参数里）
    CHECK(m.def().platform.sign.nY == 1);
    CHECK(m.def().platform.sign.nD == 1);
    CHECK(m.def().motion.eKind == AsmMotionKind::Sim);   // 20261012 ZJH 机械手平台要有运动输出
    CHECK(m.shownSign().nY == -1);          // 20261012 ZJH 轴向按钮显示控制器方向：缺省 (+1, −1, −1)
    m.setSign(1, 1);                        // 20261012 ZJH 现场控制器 Y 与平台 y 同向
    CHECK(m.def().stage.robot.sign.nY == 1);
    CHECK(m.def().platform.sign.nY == 1);   // 20261012 ZJH 逻辑轴向不动
    CHECK(m.shownSign().nY == 1);
    m.setRobotBase(-300.0, 12.5);
    m.setRobotRange(150.0, 520.0);
    CHECK(m.def().stage.robot.vBase.dX == -300.0);
    CHECK(m.def().stage.robot.vBase.dY == 12.5);
    CHECK(m.def().stage.robot.dRMin == 150.0);
    CHECK(m.def().stage.robot.dRMax == 520.0);
    CHECK(m.draftValid(&strWhy));
    m.setRobotRange(600.0, 520.0);          // 20261012 ZJH 内半径比外半径大：第 1 步走不下去并说原因
    CHECK_FALSE(m.draftValid(&strWhy));
    CHECK(strWhy.contains(QStringLiteral("工作范围")));
    m.setRobotRange(150.0, 520.0);
    // 20261012 ZJH 换到 XYθ 再换回来：机械手参数还在；XYθ 的轴向按钮显示逻辑轴向（出厂）
    REQUIRE(m.setPlatform(QStringLiteral("xyd"), &strWhy));
    CHECK(m.shownSign().nY == -1);
    m.setRobotBase(1.0, 2.0);               // 20261012 ZJH 不是机械手：不理
    REQUIRE(m.setPlatform(QStringLiteral("robot"), &strWhy));
    CHECK(m.def().stage.robot.sign.nY == 1);
    CHECK(m.def().stage.robot.vBase.dX == -300.0);
    CHECK(m.def().stage.robot.dRMax == 520.0);
    // 20261012 ZJH 开新工位：回缺省
    m.reset({QStringLiteral("检测A")}, {QStringLiteral("相机1")}, {});
    REQUIRE(m.setPlatform(QStringLiteral("robot"), &strWhy));
    CHECK(m.def().stage.robot.vBase.dX == 0.0);
    CHECK(m.def().stage.robot.sign.nY == -1);
    CHECK(m.def().stage.robot.dRMax == 600.0);
}

TEST_CASE("Q9a-T1 wizard: robot params survive a read-back of a non-robot definition (other platforms keep no robot params in JSON) — switching back restores them from memory") {
    AsmWizardModel m = freshModel();
    m.markCreated(QStringLiteral("装配2"));   // 20261012 ZJH 已建（读回的是同一工位）
    QString strWhy;
    REQUIRE(m.setPlatform(QStringLiteral("robot"), &strWhy));
    m.setRobotBase(-300.0, 12.5);             // 20261012 ZJH 现场量的基座与范围
    m.setRobotRange(150.0, 520.0);
    REQUIRE(m.setPlatform(QStringLiteral("uvw"), &strWhy));
    // 20261012 ZJH 停手生效后宿主读回：方案里现在是 UVW，JSON 不存机械手参数，读回来是缺省
    AssemblyDef dBack;
    REQUIRE(AssemblyDef::fromJson(m.def().toJson(), &dBack, &strWhy));
    CHECK(dBack.stage.robot.vBase.dX == 0.0);
    m.setDef(dBack);
    REQUIRE(m.setPlatform(QStringLiteral("robot"), &strWhy));
    CHECK(m.def().stage.robot.vBase.dX == -300.0);   // 20261012 ZJH 从记忆里找回
    CHECK(m.def().stage.robot.dRMin == 150.0);
    CHECK(m.def().stage.robot.dRMax == 520.0);
}

// 20261012 ZJH Q9a-T3 向导的机械手运动输出：要机械手平台与文本通道；协议改动进草稿；切走再切回、读回、换平台都记得住；离开机械手平台回仿真
TEST_CASE("Q9a-T3 wizard: robot motion needs the robot platform and a text channel; protocol edits go into the draft; they are remembered across output switches, read-backs and platform switches; leaving the robot platform turns the output back to sim") {
    AsmWizardModel m = freshModel();
    m.setTextChannels({QStringLiteral("arm1")});
    QString strWhy;
    CHECK_FALSE(m.setMotion(QStringLiteral("robot"), QStringLiteral("arm1"), &strWhy));   // 20261012 ZJH XYθ 平台：灰着
    CHECK(strWhy.contains(QStringLiteral("运控平台")));
    REQUIRE(m.setPlatform(QStringLiteral("robot"), &strWhy));
    CHECK_FALSE(m.setMotion(QStringLiteral("robot"), QStringLiteral("PLC1"), &strWhy));   // 20261012 ZJH 不是文本通道
    CHECK(strWhy.contains(QStringLiteral("PLC1")));
    REQUIRE_MESSAGE(m.setMotion(QStringLiteral("robot"), QStringLiteral("arm1"), &strWhy), strWhy.toStdString());
    CHECK(m.motionId() == QStringLiteral("robot"));
    CHECK(m.def().motion.eKind == AsmMotionKind::Robot);
    CHECK(m.def().motion.strChannel == QStringLiteral("arm1"));
    m.setRobotMove(QStringLiteral("  MOVEL {x};{y};{rz}  "));
    CHECK(m.def().motion.robot.strMove == QStringLiteral("MOVEL {x};{y};{rz}"));
    m.setRobotWaitDone(false);
    m.setRobotConst(12.0, 179.5, 0.5);
    CHECK_FALSE(m.def().motion.robot.bWaitDone);
    CHECK(m.def().motion.robot.dZ == 12.0);
    CHECK(m.def().motion.robot.dRx == 179.5);
    CHECK(m.def().motion.robot.dRy == 0.5);
    CHECK_MESSAGE(m.draftValid(&strWhy), strWhy.toStdString());
    m.setRobotMove(QStringLiteral("MOVE {x} {y}"));   // 20261012 ZJH 少了 {rz}：第 1 步走不下去并点名
    CHECK_FALSE(m.draftValid(&strWhy));
    CHECK(strWhy.contains(QStringLiteral("{rz}")));
    m.setRobotMove(QStringLiteral("MOVEL {x};{y};{rz}"));
    // 20261012 ZJH 切到仿真、停手生效读回（JSON 只在走机械手时存协议）、再选机械手：协议从记忆里找回
    REQUIRE(m.setMotion(QStringLiteral("sim"), QString(), &strWhy));
    AssemblyDef dBack;
    REQUIRE(AssemblyDef::fromJson(m.def().toJson(), &dBack, &strWhy));
    CHECK(dBack.motion.robot.strMove == AsmRobotMotionDef().strMove);
    m.setDef(dBack);
    REQUIRE(m.setMotion(QStringLiteral("robot"), QStringLiteral("arm1"), &strWhy));
    CHECK(m.def().motion.robot.strMove == QStringLiteral("MOVEL {x};{y};{rz}"));
    CHECK_FALSE(m.def().motion.robot.bWaitDone);
    // 20261012 ZJH 离开机械手平台：运动输出回仿真；换回机械手平台不自己切回机械手输出，再选上协议还在（离开前刚改的也在）
    m.setRobotConst(15.0, 179.5, 0.5);
    REQUIRE(m.setPlatform(QStringLiteral("uvw"), &strWhy));
    CHECK(m.motionId() == QStringLiteral("sim"));
    REQUIRE(m.setPlatform(QStringLiteral("robot"), &strWhy));
    REQUIRE(m.setMotion(QStringLiteral("robot"), QStringLiteral("arm1"), &strWhy));   // 20261012 ZJH 再走机械手输出，XYθ 那条路才走得到
    REQUIRE(m.setPlatform(QStringLiteral("xyd"), &strWhy));
    CHECK(m.def().motion.eKind == AsmMotionKind::Sim);
    REQUIRE(m.setPlatform(QStringLiteral("robot"), &strWhy));
    CHECK(m.motionId() == QStringLiteral("sim"));
    REQUIRE(m.setMotion(QStringLiteral("robot"), QStringLiteral("arm1"), &strWhy));
    CHECK(m.def().motion.robot.dZ == 15.0);
    // 20261012 ZJH 读回的机械手协议记下（读回的是走机械手的方案：别的地方改过协议）
    AssemblyDef dRobot = m.def();
    dRobot.motion.robot.strMove = QStringLiteral("GO {x} {y} {rz}");
    m.setDef(dRobot);
    AssemblyDef dSim = dRobot;   // 20261012 ZJH 再读回一次：别处把运动输出改成了仿真（JSON 不存协议）
    dSim.motion.eKind = AsmMotionKind::Sim;
    dSim.motion.robot = AsmRobotMotionDef();
    m.setDef(dSim);
    REQUIRE(m.setMotion(QStringLiteral("robot"), QStringLiteral("arm1"), &strWhy));
    CHECK(m.def().motion.robot.strMove == QStringLiteral("GO {x} {y} {rz}"));
    // 20261012 ZJH 开新工位：记忆回缺省
    m.reset({QStringLiteral("装配1")}, {QStringLiteral("相机1")}, {});
    REQUIRE(m.setPlatform(QStringLiteral("robot"), &strWhy));
    REQUIRE(m.setMotion(QStringLiteral("robot"), QStringLiteral("arm1"), &strWhy));
    CHECK(m.def().motion.robot.strMove == AsmRobotMotionDef().strMove);
}

// 20261012 ZJH Q9a-T4 向导的触发「机器人请求」
TEST_CASE("Q9a-T4 wizard: the robot request trigger needs a text channel; PLC and robot request exclude each other; its settings are remembered across switches and read-backs; sharing the robot motion channel blocks step 1") {
    AsmWizardModel m = freshModel();
    QString strWhy;
    CHECK_FALSE(choiceIn(m.triggerChoices(), QStringLiteral("robot")).bAvailable);   // 20261012 ZJH 没有文本通道：目录里灰着
    CHECK_FALSE(m.setTrigger(QStringLiteral("robot"), QStringLiteral("arm2"), &strWhy));
    CHECK(strWhy.contains(QStringLiteral("文本通道")));
    m.setTextChannels({QStringLiteral("arm1"), QStringLiteral("arm2")});
    CHECK(choiceIn(m.triggerChoices(), QStringLiteral("robot")).bAvailable);         // 20261012 ZJH 有了就能选
    CHECK_FALSE(m.setTrigger(QStringLiteral("robot"), QStringLiteral("PLC1"), &strWhy));
    REQUIRE_MESSAGE(m.setTrigger(QStringLiteral("robot"), QStringLiteral("arm2"), &strWhy), strWhy.toStdString());
    CHECK(m.triggerId() == QStringLiteral("robot"));
    CHECK(m.def().robotReq.bEnabled);
    CHECK(m.def().robotReq.strChannel == QStringLiteral("arm2"));
    CHECK_FALSE(m.def().plc.bEnabled);
    CHECK_MESSAGE(m.draftValid(&strWhy), strWhy.toStdString());
    // 20261012 ZJH 读回改过模板的方案 → 记下；换手动、读回（JSON 不存）、再换回来：模板还在
    AssemblyDef d = m.def();
    d.robotReq.strOk = QStringLiteral("OK {cmd} {part}");
    m.setDef(d);
    REQUIRE(m.setTrigger(QStringLiteral("manual"), QString(), &strWhy));
    CHECK(m.triggerId() == QStringLiteral("manual"));
    CHECK_FALSE(m.def().robotReq.bEnabled);
    AssemblyDef back;
    REQUIRE(AssemblyDef::fromJson(m.def().toJson(), &back, &strWhy));
    m.setDef(back);
    REQUIRE(m.setTrigger(QStringLiteral("robot"), QStringLiteral("arm2"), &strWhy));
    CHECK(m.def().robotReq.strOk == QStringLiteral("OK {cmd} {part}"));
    // 20261012 ZJH PLC 与机器人请求互斥（向导里单选）；经 PLC 绕一圈模板也还在
    m.setContext({QStringLiteral("检测A"), QStringLiteral("装配1")}, {QStringLiteral("相机1"), QStringLiteral("相机2")}, {QStringLiteral("PLC1")});
    REQUIRE(m.setTrigger(QStringLiteral("plc"), QStringLiteral("PLC1"), &strWhy));
    CHECK(m.triggerId() == QStringLiteral("plc"));
    CHECK_FALSE(m.def().robotReq.bEnabled);
    REQUIRE(m.setTrigger(QStringLiteral("robot"), QStringLiteral("arm2"), &strWhy));
    CHECK_FALSE(m.def().plc.bEnabled);
    CHECK(m.def().robotReq.strOk == QStringLiteral("OK {cmd} {part}"));
    // 20261012 ZJH 与机械手运动输出同一条：第 1 步走不下去并点名；换一条就过
    REQUIRE(m.setPlatform(QStringLiteral("robot"), &strWhy));
    REQUIRE(m.setMotion(QStringLiteral("robot"), QStringLiteral("arm2"), &strWhy));
    CHECK_FALSE(m.draftValid(&strWhy));
    CHECK(strWhy.contains(QStringLiteral("arm2")));
    REQUIRE(m.setMotion(QStringLiteral("robot"), QStringLiteral("arm1"), &strWhy));
    CHECK_MESSAGE(m.draftValid(&strWhy), strWhy.toStdString());
    // 20261012 ZJH 开新工位：记忆回缺省
    m.reset({QStringLiteral("装配1")}, {QStringLiteral("相机1")}, {});
    REQUIRE(m.setTrigger(QStringLiteral("robot"), QStringLiteral("arm2"), &strWhy));
    CHECK(m.def().robotReq.strOk == AsmRobotReqDef().strOk);
}

// ============================================================================
// 20261012 ZJH Q9a 整分支评审修正（第 2 批）：运动通道按种类记、第 1 步核通道在不在、只有一条文本通道
// ============================================================================

TEST_CASE("Q9a review B-M1 wizard model: PLC and robot motion each remember their own channel - going robot arm3 -> PLC -> robot comes back to arm3") {
    AsmWizardModel m;
    m.setTextChannels({QStringLiteral("arm1"), QStringLiteral("arm2"), QStringLiteral("arm3")});
    m.reset({}, {QStringLiteral("相机1"), QStringLiteral("相机2")}, {QStringLiteral("PLC1"), QStringLiteral("PLC2")});
    QString strWhy;   // 20261012 ZJH 拒绝原因
    REQUIRE(m.setPlatform(QStringLiteral("robot"), &strWhy));
    REQUIRE_MESSAGE(m.setMotion(QStringLiteral("robot"), QStringLiteral("arm3"), &strWhy), strWhy.toStdString());
    REQUIRE_MESSAGE(m.setMotion(QStringLiteral("plc"), QStringLiteral("PLC2"), &strWhy), strWhy.toStdString());
    CHECK(m.motionChannelMemo(QStringLiteral("robot")) == QStringLiteral("arm3"));   // 20261012 ZJH 原来共用一个字段：这里已经是 PLC2
    CHECK(m.motionChannelMemo(QStringLiteral("plc")) == QStringLiteral("PLC2"));     // 20261012 ZJH 就是现在这种：草稿里的
    REQUIRE_MESSAGE(m.setMotion(QStringLiteral("robot"), m.motionChannelMemo(QStringLiteral("robot")), &strWhy), strWhy.toStdString());
    CHECK(m.def().motion.strChannel == QStringLiteral("arm3"));
    CHECK(m.motionChannelMemo(QStringLiteral("plc")) == QStringLiteral("PLC2"));     // 20261012 ZJH 反过来也记着
    m.reset({}, {QStringLiteral("相机1")}, {QStringLiteral("PLC1")});               // 20261012 ZJH 开新工位：记忆清掉
    CHECK(m.motionChannelMemo(QStringLiteral("robot")).isEmpty());
}

TEST_CASE("Q9a review B-M14 wizard model: step 1 names a motion / trigger channel that is no longer in the solution") {
    AsmWizardModel m;
    m.setTextChannels({QStringLiteral("arm1"), QStringLiteral("arm2")});
    m.reset({}, {QStringLiteral("相机1"), QStringLiteral("相机2")}, {QStringLiteral("PLC1")});
    QString strWhy;   // 20261012 ZJH 原因
    REQUIRE(m.setPlatform(QStringLiteral("robot"), &strWhy));
    REQUIRE(m.setMotion(QStringLiteral("robot"), QStringLiteral("arm1"), &strWhy));
    REQUIRE(m.setTrigger(QStringLiteral("robot"), QStringLiteral("arm2"), &strWhy));
    REQUIRE_MESSAGE(m.draftValid(&strWhy), strWhy.toStdString());
    m.setTextChannels({QStringLiteral("arm1")});   // 20261012 ZJH arm2 从方案通信段删了
    CHECK_FALSE(m.draftValid(&strWhy));
    CHECK(strWhy.contains(QStringLiteral("机器人请求")));
    CHECK(strWhy.contains(QStringLiteral("arm2")));
    CHECK(strWhy.contains(QStringLiteral("不在方案里")));
    m.setTextChannels({QStringLiteral("arm2")});   // 20261012 ZJH 这回是运动那条没了
    CHECK_FALSE(m.draftValid(&strWhy));
    CHECK(strWhy.contains(QStringLiteral("机械手运动输出")));
    CHECK(strWhy.contains(QStringLiteral("arm1")));
    AsmWizardModel p;   // 20261012 ZJH PLC 运动输出与 PLC 命令字同理
    p.reset({}, {QStringLiteral("相机1"), QStringLiteral("相机2")}, {QStringLiteral("PLC1"), QStringLiteral("PLC2")});
    REQUIRE(p.setMotion(QStringLiteral("plc"), QStringLiteral("PLC2"), &strWhy));
    REQUIRE(p.setTrigger(QStringLiteral("plc"), QStringLiteral("PLC1"), &strWhy));
    REQUIRE_MESSAGE(p.draftValid(&strWhy), strWhy.toStdString());
    p.setContext({}, {QStringLiteral("相机1"), QStringLiteral("相机2")}, {QStringLiteral("PLC1")});
    CHECK_FALSE(p.draftValid(&strWhy));
    CHECK(strWhy.contains(QStringLiteral("运动输出")));
    CHECK(strWhy.contains(QStringLiteral("PLC2")));
    p.setContext({}, {QStringLiteral("相机1"), QStringLiteral("相机2")}, {QStringLiteral("PLC2")});
    CHECK_FALSE(p.draftValid(&strWhy));
    CHECK(strWhy.contains(QStringLiteral("PLC 命令字")));
    CHECK(strWhy.contains(QStringLiteral("PLC1")));
}

TEST_CASE("Q9a review B-T6 wizard model: with one text channel the robot request and the robot motion both land on it - step 1 says it is the same channel and how to fix it") {
    AsmWizardModel m;
    m.setTextChannels({QStringLiteral("arm1")});
    m.reset({}, {QStringLiteral("相机1"), QStringLiteral("相机2")}, {});
    QString strWhy;   // 20261012 ZJH 原因
    REQUIRE(m.setTrigger(QStringLiteral("robot"), QStringLiteral("arm1"), &strWhy));
    REQUIRE(m.setPlatform(QStringLiteral("robot"), &strWhy));
    REQUIRE(m.setMotion(QStringLiteral("robot"), QStringLiteral("arm1"), &strWhy));   // 20261012 ZJH 模型照收（原因行点名）
    CHECK_FALSE(m.draftValid(&strWhy));
    CHECK(strWhy.contains(QStringLiteral("同一条")));
    CHECK(strWhy.contains(QStringLiteral("再配一条文本通道")));
}

TEST_CASE("Q9b-T3 标定行：只拍目标的相机有标定点就能标（基准位挂在标定点上）、没有标定点说第 1 步加；旋转中心按能标的相机；设 / 清基准位带进行里；手眼行说眼在手外就是上面的标定") {
    AsmWizardModel m = freshModel();
    m.setPositionCount(4);   // 20261012 ZJH 相机1：目标1、对象1；相机2：目标2、对象2
    REQUIRE(m.positionCount() == 4);
    pairTwoOnCamera2(m);     // 20261106 ZJH 现场简化 P5：第 2 对自己挂到相机2
    AsmPosition p3 = m.def().vecPositions.at(3);
    p3.strCamera = QStringLiteral("相机1");   // 20261012 ZJH 对象2 也挂到相机1：相机2 只拍目标
    m.setPosition(3, p3);
    m.setPositionCount(5);
    AsmPosition c = m.def().vecPositions.at(4);   // 20261012 ZJH 第 5 行改成相机2 的标定点
    c.strName = QStringLiteral("标定2");
    c.strCamera = QStringLiteral("相机2");
    c.eRole = AsmRole::Calib;
    c.nPoint = 0;
    m.setPosition(4, c);
    AsmWizardCalibKey kObj;   // 20261012 ZJH 相机1 的对象那份标过
    kObj.strCamera = QStringLiteral("相机1");
    kObj.eRole = AsmRole::Object;
    QVector<AsmWizardCalibRow> rows = m.calibRows({kObj});
    AsmWizardCalibRow tgt2 = calibRowOf(rows, QStringLiteral("相机2 · 目标"));
    CHECK(tgt2.bCanCalib);
    CHECK_FALSE(tgt2.bDone);
    CHECK(tgt2.strStatus.contains(QStringLiteral("标定点")));
    CHECK(tgt2.strCamera == QStringLiteral("相机2"));
    CHECK(tgt2.strBasePosition == QStringLiteral("标定2"));   // 20261012 ZJH 基准位挂在标定点上
    CHECK_FALSE(tgt2.bBase);
    const AsmWizardCalibRow obj1 = calibRowOf(rows, QStringLiteral("相机1 · 对象"));
    CHECK(obj1.strBasePosition == QStringLiteral("对象1"));    // 20261012 ZJH 点号最小的对象位置
    CHECK(calibRowOf(rows, QStringLiteral("相机1 · 目标")).strBasePosition.isEmpty());   // 20261012 ZJH 随对象标的目标行不管基准位
    CHECK_FALSE(calibRowOf(rows, QStringLiteral("旋转中心")).bDone);   // 20261012 ZJH 相机2 还没标
    // 20261012 ZJH 相机2 的目标那份也标过了：旋转中心出了
    AsmWizardCalibKey kTar;
    kTar.strCamera = QStringLiteral("相机2");
    kTar.eRole = AsmRole::Target;
    rows = m.calibRows({kObj, kTar});
    CHECK(calibRowOf(rows, QStringLiteral("相机2 · 目标")).bDone);
    CHECK(calibRowOf(rows, QStringLiteral("旋转中心")).bDone);
    // 20261012 ZJH 设基准位：行里带出来；清掉回到共用当前位姿；没有这个位置不改
    CHECK(m.setCalibBase(QStringLiteral("标定2"), quartz::align::Axis3{50.0, -3.0, 1.5}));
    tgt2 = calibRowOf(m.calibRows({}), QStringLiteral("相机2 · 目标"));
    CHECK(tgt2.bBase);
    CHECK(tgt2.axisBase.dX == 50.0);
    CHECK(tgt2.axisBase.dY == -3.0);
    CHECK(tgt2.axisBase.dD == 1.5);
    CHECK(m.def().positionNamed(QStringLiteral("标定2"))->bCalibBase);
    CHECK(m.clearCalibBase(QStringLiteral("标定2")));
    CHECK_FALSE(calibRowOf(m.calibRows({}), QStringLiteral("相机2 · 目标")).bBase);
    CHECK_FALSE(m.setCalibBase(QStringLiteral("没这个位置"), quartz::align::Axis3{}));
    CHECK_FALSE(m.clearCalibBase(QStringLiteral("没这个位置")));
    const AsmWizardCalibRow he = calibRowOf(rows, QStringLiteral("手眼标定"));
    CHECK_FALSE(he.bCanCalib);
    CHECK(he.strStatus.contains(QStringLiteral("眼在手外")));
    CHECK(he.strStatus.contains(QStringLiteral("眼在手上")));
    CHECK_FALSE(he.strStatus.contains(QStringLiteral("Q10")));   // 20261013 ZJH Q9b 评审 B-M6：给现场看的字不写路线代号
    // 20261012 ZJH 去掉标定点：相机2 不能标，说第 1 步加标定点，不管基准位
    m.setPositionCount(4);
    tgt2 = calibRowOf(m.calibRows({}), QStringLiteral("相机2 · 目标"));
    CHECK_FALSE(tgt2.bCanCalib);
    CHECK(tgt2.strStatus.contains(QStringLiteral("① 拍照位置")));   // 20261103 ZJH P5：指去六步的「① 拍照位置」加标定点
    CHECK(tgt2.strStatus.contains(QStringLiteral("标定点")));
    CHECK(tgt2.strBasePosition.isEmpty());
}

TEST_CASE("Q9b-T3 新行按目标 / 对象行推算：表里有标定点时照样「目标、对象」成对补、点号接着排") {
    AsmWizardModel m = freshModel();
    m.setPositionCount(3);   // 20261012 ZJH 目标1、对象1、（第 3 行先按规则补）
    AsmPosition c = m.def().vecPositions.at(2);   // 20261012 ZJH 第 3 行改成标定点
    c.strName = QStringLiteral("标定1");
    c.eRole = AsmRole::Calib;
    c.nPoint = 0;
    m.setPosition(2, c);
    m.setPositionCount(5);   // 20261012 ZJH 再加两行：补的是 目标2、对象2（不按行号单双数错成 对象2、目标3）
    REQUIRE(m.positionCount() == 5);
    CHECK(m.def().vecPositions.at(3).eRole == AsmRole::Target);
    CHECK(m.def().vecPositions.at(3).nPoint == 2);
    CHECK(m.def().vecPositions.at(4).eRole == AsmRole::Object);
    CHECK(m.def().vecPositions.at(4).nPoint == 2);
}

TEST_CASE("Q9b-T3 标定行：只有一台只拍目标、带标定点的相机时，它标过了旋转中心就算出了（没标过就没出）") {
    AsmWizardModel m = freshModel();
    m.setPositionCount(2);
    AsmPosition t = m.def().vecPositions.at(0);   // 20261012 ZJH 目标1 挂相机2
    t.strCamera = QStringLiteral("相机2");
    m.setPosition(0, t);
    AsmPosition c = m.def().vecPositions.at(1);   // 20261012 ZJH 第 2 行改成相机2 的标定点（这一份定义没有对象位置）
    c.strName = QStringLiteral("标定2");
    c.strCamera = QStringLiteral("相机2");
    c.eRole = AsmRole::Calib;
    c.nPoint = 0;
    m.setPosition(1, c);
    AsmWizardCalibKey k;   // 20261012 ZJH 相机2 的目标那份标过
    k.strCamera = QStringLiteral("相机2");
    k.eRole = AsmRole::Target;
    CHECK(calibRowOf(m.calibRows({k}), QStringLiteral("旋转中心")).bDone);
    CHECK_FALSE(calibRowOf(m.calibRows({}), QStringLiteral("旋转中心")).bDone);
}

TEST_CASE("Q9b 评审 B-I4 换用途时缺省名字跟着换：目标3 → 标定点1（标定点k 第一个空着的）→ 对象3；用户起过的名字不动；没变交回空") {
    AsmWizardModel m = freshModel();
    m.setPositionCount(5);   // 20261013 ZJH 目标1 对象1 目标2 对象2 目标3
    REQUIRE(m.def().vecPositions.at(4).strName == QStringLiteral("目标3"));
    CHECK(m.defaultNameAfterRole(4, AsmRole::Calib, 0) == QStringLiteral("标定点1"));
    AsmPosition c = m.def().vecPositions.at(4);
    c.strName = QStringLiteral("标定点1");
    c.eRole = AsmRole::Calib;
    c.nPoint = 0;
    m.setPosition(4, c);
    CHECK(m.defaultNameAfterRole(4, AsmRole::Object, 3) == QStringLiteral("对象3"));
    CHECK(m.defaultNameAfterRole(4, AsmRole::Calib, 0).isEmpty());                     // 20261013 ZJH 没变
    CHECK(m.defaultNameAfterRole(3, AsmRole::Calib, 0) == QStringLiteral("标定点2"));  // 20261013 ZJH 标定点1 被占：下一个
    CHECK(m.defaultNameAfterRole(3, AsmRole::Target, 1) == QStringLiteral("位置1"));   // 20261013 ZJH 目标1 被占：位置k
    AsmPosition q = m.def().vecPositions.at(0);   // 20261013 ZJH 用户起过的名字不动
    q.strName = QStringLiteral("左边");
    m.setPosition(0, q);
    CHECK(m.defaultNameAfterRole(0, AsmRole::Calib, 0).isEmpty());
    CHECK(m.defaultNameAfterRole(-1, AsmRole::Calib, 0).isEmpty());   // 20261013 ZJH 越界
}

TEST_CASE("Q9b 评审 B-I3 同一台相机既有对象位置又有标定点：对象行写明用标定点标，基准位挂在标定点上") {
    AsmWizardModel m = freshModel();
    m.setPositionCount(5);
    pairTwoOnCamera2(m);     // 20261106 ZJH 现场简化 P5：第 2 对自己挂到相机2
    AsmPosition c = m.def().vecPositions.at(4);   // 20261013 ZJH 第 5 行改成相机1 的标定点
    c.strName = QStringLiteral("标定1");
    c.strCamera = QStringLiteral("相机1");
    c.eRole = AsmRole::Calib;
    c.nPoint = 0;
    m.setPosition(4, c);
    const AsmWizardCalibRow obj1 = calibRowOf(m.calibRows({}), QStringLiteral("相机1 · 对象"));
    CHECK(obj1.strStatus.contains(QStringLiteral("用标定点「标定1」标")));
    CHECK(obj1.strBasePosition == QStringLiteral("标定1"));
    const AsmWizardCalibRow obj2 = calibRowOf(m.calibRows({}), QStringLiteral("相机2 · 对象"));
    CHECK_FALSE(obj2.strStatus.contains(QStringLiteral("用标定点")));   // 20261013 ZJH 没有标定点的相机照旧
    // 20261026 ZJH P2-f2a（裁定 P2f2-1）：没有标定点 = 借用产品 Mark 标——写明并指去第 1 步加标定点
    CHECK(obj2.strStatus.contains(QStringLiteral("借用产品 Mark")));
    CHECK(obj2.strStatus.contains(QStringLiteral("加一个标定点")));
    CHECK_FALSE(obj1.strStatus.contains(QStringLiteral("借用产品 Mark")));
}

// ============================================================================
// 20261013 ZJH Q9c-T6 向导模型的模板与拾取（设计 docs/superpowers/specs/2026-10-13-quartz-q9c-pick-place-design.md §1、§7）
// ============================================================================

namespace qa = quartz::assembly;
using quartz::ui::AsmWizardSection;

namespace {

// 20261013 ZJH 位置表里某个用途的行名（表的顺序）
QStringList namesOf(const AsmWizardModel& m, qa::AsmRole eRole) {
    QStringList lst;
    for (const qa::AsmPosition& p : m.def().vecPositions) {
        if (p.eRole == eRole) lst << p.strName;
    }
    return lst;
}

}   // namespace

TEST_CASE("Q9c-T6 wizard template: guide / place / pick switch the core; pick-only parks the target / object rows and gives them back; the pick chip adds 料1 and parks part rows when switched off") {
    AsmWizardModel m;
    m.reset({}, {QStringLiteral("相机1"), QStringLiteral("相机2")}, {});
    CHECK(m.templateId() == QStringLiteral("guide"));
    QString strWhy;
    CHECK_FALSE(m.setTemplate(QStringLiteral("glue"), &strWhy));
    CHECK(strWhy.contains(QStringLiteral("glue")));
    REQUIRE(m.setTemplate(QStringLiteral("place"), &strWhy));
    CHECK(m.templateId() == QStringLiteral("place"));
    CHECK(m.def().strTemplate == qa::kAsmTemplatePlace);
    // 20261013 ZJH 拾取：加一行料（相机挑一台没被用的：相机2）
    m.setPick(true);
    CHECK(m.def().sections.bPick);
    REQUIRE(namesOf(m, qa::AsmRole::Part) == QStringList{QStringLiteral("料1")});
    const qa::AsmPosition* pPart = m.def().positionNamed(QStringLiteral("料1"));
    REQUIRE(pPart != nullptr);
    CHECK(pPart->strCamera == QStringLiteral("相机2"));
    CHECK(pPart->nPoint == 1);
    // 20261013 ZJH 改一下目标1 的名字（看记忆还回来的是不是用户那份）
    qa::AsmPosition t = m.def().vecPositions.at(0);
    t.strName = QStringLiteral("治具");
    m.setPosition(0, t);
    // 20261013 ZJH 只拾取：目标 / 对象行收起来
    REQUIRE(m.setTemplate(QStringLiteral("pick"), &strWhy));
    CHECK(namesOf(m, qa::AsmRole::Target).isEmpty());
    CHECK(namesOf(m, qa::AsmRole::Object).isEmpty());
    CHECK(namesOf(m, qa::AsmRole::Part) == QStringList{QStringLiteral("料1")});
    m.setPick(false);   // 20261013 ZJH 只拾取时关不掉
    CHECK(m.def().hasPick());
    CHECK_MESSAGE(m.draftValid(&strWhy), strWhy.toStdString());   // 20261013 ZJH 向导自己的口径（草稿还没起位置工位名）
    // 20261013 ZJH 换回引导：收起来的那两行原样还回来（含改过的名字）
    REQUIRE(m.setTemplate(QStringLiteral("guide"), &strWhy));
    CHECK(namesOf(m, qa::AsmRole::Target) == QStringList{QStringLiteral("治具")});
    CHECK(namesOf(m, qa::AsmRole::Object) == QStringList{QStringLiteral("对象1")});
    CHECK(m.def().hasPick());   // 20261013 ZJH 拾取还按着
    // 20261013 ZJH 关掉拾取：料行收起来；再开：还回来（不再加新的料1）——先改个名，看还回来的是不是用户那份
    const int nPartRow = static_cast<int>(m.def().vecPositions.size()) - 1;   // 20261013 ZJH 料行在表尾
    qa::AsmPosition pt = m.def().vecPositions.at(nPartRow);
    REQUIRE(pt.eRole == qa::AsmRole::Part);
    pt.strName = QStringLiteral("料盘A");
    m.setPosition(nPartRow, pt);
    m.setPick(false);
    CHECK(namesOf(m, qa::AsmRole::Part).isEmpty());
    CHECK_MESSAGE(m.draftValid(&strWhy), strWhy.toStdString());   // 20261013 ZJH 向导自己的口径（草稿还没起位置工位名）
    m.setPick(true);
    CHECK(namesOf(m, qa::AsmRole::Part) == QStringList{QStringLiteral("料盘A")});
    // 20261013 ZJH 新建一张：记忆清空
    m.reset({}, {QStringLiteral("相机1")}, {});
    CHECK_FALSE(m.def().sections.bPick);
    REQUIRE(m.setTemplate(QStringLiteral("pick"), &strWhy));   // 20261013 ZJH 直接进只拾取（没按过拾取）：开关也记成开
    REQUIRE(m.setTemplate(QStringLiteral("guide"), &strWhy));
    CHECK(namesOf(m, qa::AsmRole::Target) == QStringList{QStringLiteral("目标1")});   // 20261013 ZJH 缺省那一对
    CHECK(m.def().hasPick());                                                          // 20261013 ZJH 换回引导：拾取还按着、料行还在
    CHECK(namesOf(m, qa::AsmRole::Part) == QStringList{QStringLiteral("料1")});
}

TEST_CASE("Q9c-T6 wizard choices and step-2 sections follow the template: recheck is not selectable for pick-only; the loop is editable only for guide and says why otherwise") {
    AsmWizardModel m;
    m.reset({}, {QStringLiteral("相机1"), QStringLiteral("相机2")}, {});
    auto choice = [&m](const QString& strId) {
        for (const qa::AsmChoice& c : m.templateChoices()) {
            if (c.strId == strId) return c;
        }
        return qa::AsmChoice{};
    };
    CHECK(choice(QStringLiteral("recheck")).bAvailable);
    QVector<AsmWizardSection> sec = m.sections();
    REQUIRE(sec.size() == 2);
    CHECK(sec.at(0).bEditable);
    CHECK(sec.at(0).bOn);
    QString strWhy;
    REQUIRE(m.setTemplate(QStringLiteral("place"), &strWhy));
    sec = m.sections();
    CHECK_FALSE(sec.at(0).bEditable);
    CHECK_FALSE(sec.at(0).bOn);   // 20261013 ZJH 开关开着也不生成
    CHECK(sec.at(0).strNote.contains(QStringLiteral("贴装")));
    REQUIRE(m.setTemplate(QStringLiteral("pick"), &strWhy));
    CHECK_FALSE(choice(QStringLiteral("recheck")).bAvailable);
    CHECK(choice(QStringLiteral("recheck")).strWhyNot.contains(QStringLiteral("只拾取")));
    sec = m.sections();
    CHECK_FALSE(sec.at(0).bOn);
    CHECK_FALSE(sec.at(1).bOn);
    CHECK(sec.at(1).strNote.contains(QStringLiteral("只拾取")));
}

TEST_CASE("Q9c-T6 wizard calib rows: a camera that only shoots parts gets a 料 row calibrated through its calib point; without one it cannot be calibrated and says to add one") {
    qa::AssemblyDef d;
    d.strTemplate = qa::kAsmTemplatePick;
    qa::AsmPosition p;
    p.strName = QStringLiteral("料1");
    p.strCamera = QStringLiteral("料盘");
    p.eRole = qa::AsmRole::Part;
    p.nPoint = 1;
    d.vecPositions << p;
    QVector<AsmWizardCalibRow> rows = AsmWizardModel::calibRowsOf(d, {});
    auto rowOf = [&rows](const QString& strTitle) -> const AsmWizardCalibRow* {
        for (const AsmWizardCalibRow& r : rows) {
            if (r.strTitle == strTitle) return &r;
        }
        return nullptr;
    };
    const AsmWizardCalibRow* pRow = rowOf(QStringLiteral("料盘 · 料"));
    REQUIRE(pRow != nullptr);
    CHECK_FALSE(pRow->bCanCalib);
    CHECK(pRow->strStatus.contains(QStringLiteral("标定点")));
    qa::AsmPosition c = p;   // 20261013 ZJH 加标定点
    c.strName = QStringLiteral("标定点1");
    c.eRole = qa::AsmRole::Calib;
    c.nPoint = 0;
    d.vecPositions << c;
    rows = AsmWizardModel::calibRowsOf(d, {});
    pRow = rowOf(QStringLiteral("料盘 · 料"));
    REQUIRE(pRow != nullptr);
    CHECK(pRow->bCanCalib);
    CHECK_FALSE(pRow->bDone);
    CHECK(pRow->strBasePosition == QStringLiteral("标定点1"));
    AsmWizardCalibKey k;   // 20261013 ZJH 标过了：料读目标那份
    k.strCamera = QStringLiteral("料盘");
    k.eRole = qa::AsmRole::Target;
    rows = AsmWizardModel::calibRowsOf(d, {k});
    pRow = rowOf(QStringLiteral("料盘 · 料"));
    REQUIRE(pRow != nullptr);
    CHECK(pRow->bDone);
    const AsmWizardCalibRow* pRot = rowOf(QStringLiteral("旋转中心"));
    REQUIRE(pRot != nullptr);
    CHECK(pRot->bDone);   // 20261013 ZJH 能标的都标了
}

TEST_CASE("Q9c-T6 wizard names and new rows: a role change to part names it 料k; pick-only adds parts then a calib point on the tray camera; part rows never count as paired points") {
    AsmWizardModel m;
    m.reset({}, {QStringLiteral("相机1"), QStringLiteral("相机2")}, {});
    m.setPositionCount(3);   // 20261013 ZJH 目标1 对象1 目标2
    CHECK(m.defaultNameAfterRole(2, qa::AsmRole::Part, 1) == QStringLiteral("料1"));
    m.setPick(true);         // 20261013 ZJH 加了料1（第 4 行）
    REQUIRE(m.positionCount() == 4);
    m.setPositionCount(5);   // 20261013 ZJH 新行：点 2 的对象（料不算点号：原来会算成第三点的目标）
    const qa::AsmPosition& p5 = m.def().vecPositions.at(4);
    CHECK(p5.eRole == qa::AsmRole::Object);
    CHECK(p5.nPoint == 2);
    QString strWhy;
    AsmWizardModel k;   // 20261013 ZJH 只拾取：加的是料 2，再加是料盘相机上的标定点
    k.reset({}, {QStringLiteral("相机1"), QStringLiteral("相机2")}, {});
    REQUIRE(k.setTemplate(QStringLiteral("pick"), &strWhy));
    REQUIRE(k.positionCount() == 1);
    k.setPositionCount(2);
    CHECK(k.def().vecPositions.at(1).eRole == qa::AsmRole::Part);
    CHECK(k.def().vecPositions.at(1).nPoint == 2);
    CHECK(k.def().vecPositions.at(1).strName == QStringLiteral("料2"));
    CHECK(k.def().vecPositions.at(1).strCamera == k.def().vecPositions.at(0).strCamera);   // 20261013 ZJH Q9c 评审 B-M8：料2 跟料1 同一台
    k.setPositionCount(3);
    CHECK(k.def().vecPositions.at(2).eRole == qa::AsmRole::Calib);
    CHECK(k.def().vecPositions.at(2).strCamera == k.def().vecPositions.at(0).strCamera);
    CHECK_MESSAGE(k.draftValid(&strWhy), strWhy.toStdString());
    for (const AsmWizardCalibRow& r : k.calibRows({})) {   // 20261013 ZJH 料盘相机一台、靠标定点标：没有「不能这样标」
        INFO(r.strTitle.toStdString());
        CHECK_FALSE(r.strStatus.contains(QStringLiteral("不能这样标")));
    }
}

// 20261013 ZJH Q9c 评审 B-M8：料2 跟料1 同一台相机（原来挑没用过的相机：只拾取 + 滑块 1→3 时料2 落到相机2，第 3 步那台标不了）；
// 滑块调小不删料（料在表尾，原来先被删、调回去补的是目标 / 对象）；表里已有目标 / 对象时行记忆作废（原来留着，下次收起再还时叠成两份）
TEST_CASE("Q9cR-B wizard part rows: a second part follows the first part's camera; the slider never drops a part; the core memory is dropped once core rows exist") {
    QString strWhy;
    AsmWizardModel m;   // 20261013 ZJH 引导 + 拾取：目标1 对象1 料1（料1 在相机2）
    m.reset({}, {QStringLiteral("相机1"), QStringLiteral("相机2")}, {});
    m.setPick(true);
    REQUIRE(m.positionCount() == 3);
    REQUIRE(m.def().vecPositions.at(2).eRole == qa::AsmRole::Part);
    const QString strPartCam = m.def().vecPositions.at(2).strCamera;
    m.setPositionCount(2);   // 20261013 ZJH 调小：减对象1，料留着
    CHECK(namesOf(m, qa::AsmRole::Part) == QStringList{QStringLiteral("料1")});
    CHECK(namesOf(m, qa::AsmRole::Target) == QStringList{QStringLiteral("目标1")});
    CHECK(namesOf(m, qa::AsmRole::Object).isEmpty());
    qa::AsmPosition o = m.def().vecPositions.at(0);   // 20261013 ZJH 把目标1 改成料：第二个料跟第一个料的相机
    o.eRole = qa::AsmRole::Part;
    o.nPoint = 2;
    o.strName = QStringLiteral("料2");
    m.setPosition(0, o);
    m.setPositionCount(1);   // 20261013 ZJH 全是料：减最后一行
    CHECK(m.positionCount() == 1);
    // 20261013 ZJH 记忆：只拾取收起目标1 / 对象1；用户在表里又改出一行目标（只拾取时不合规，草稿照收）——换回引导不还、记忆作废；
    // 再收再还只有那一行（原来连旧记忆一起还：目标1、对象1 又回来）
    AsmWizardModel n;
    n.reset({}, {QStringLiteral("相机1"), QStringLiteral("相机2")}, {});
    REQUIRE(n.setTemplate(QStringLiteral("pick"), &strWhy));
    REQUIRE(n.positionCount() == 1);
    qa::AsmPosition t = n.def().vecPositions.at(0);
    t.eRole = qa::AsmRole::Target;
    t.nPoint = 1;
    t.strName = QStringLiteral("治具");
    n.setPosition(0, t);
    REQUIRE(n.setTemplate(QStringLiteral("guide"), &strWhy));
    CHECK(namesOf(n, qa::AsmRole::Target) == QStringList{QStringLiteral("治具")});
    REQUIRE(n.setTemplate(QStringLiteral("pick"), &strWhy));
    REQUIRE(n.setTemplate(QStringLiteral("guide"), &strWhy));
    CHECK(namesOf(n, qa::AsmRole::Target) == QStringList{QStringLiteral("治具")});
    CHECK(namesOf(n, qa::AsmRole::Object).isEmpty());
    (void)strPartCam;
}

// 20261013 ZJH Q10a-T6（设计 docs/superpowers/specs/2026-10-13-quartz-q10a-sync-capture-design.md §5、裁定 Q10a-R8）：相机同步——
// 软触发并行总能选；IO 硬触发同步要方案里有 IO 设备（没有就灰、说去设备窗口 IO 页加）；设备不在方案里、线号负、脉宽越界都拒；切回软触发设备等留着
TEST_CASE("Q10a-T6 wizard camera sync: soft always, io needs an IO device; bad device / line / pulse refused; back to soft keeps the line settings") {
    AsmWizardModel m;
    m.reset({}, {QStringLiteral("相机1")}, {});
    CHECK(m.syncId() == QStringLiteral("soft"));
    QString strWhy;
    CHECK_FALSE(m.setSync(QStringLiteral("io"), QStringLiteral("IO1"), 1, 5, &strWhy));   // 20261013 ZJH 方案里没有 IO 设备
    CHECK(strWhy.contains(QStringLiteral("io 段")));   // 20261014 ZJH Q10a 评审 B-I1：IO 设备在方案 io 段里配
    m.setIoDevices({QStringLiteral("IO1")});
    CHECK_FALSE(m.setSync(QStringLiteral("io"), QStringLiteral("IO9"), 1, 5, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("IO9")));
    CHECK_FALSE(m.setSync(QStringLiteral("io"), QStringLiteral("IO1"), -1, 5, &strWhy));
    CHECK_FALSE(m.setSync(QStringLiteral("io"), QStringLiteral("IO1"), 1, 0, &strWhy));
    CHECK_FALSE(m.setSync(QStringLiteral("io"), QStringLiteral("IO1"), 1, 1001, &strWhy));
    CHECK_FALSE(m.setSync(QStringLiteral("bus"), QStringLiteral("IO1"), 1, 5, &strWhy));
    REQUIRE_MESSAGE(m.setSync(QStringLiteral("io"), QStringLiteral("IO1"), 3, 7, &strWhy), strWhy.toStdString());
    CHECK(m.syncId() == QStringLiteral("io"));
    CHECK(m.def().sync.bIo);
    CHECK(m.def().sync.strDevice == QStringLiteral("IO1"));
    CHECK(m.def().sync.nLine == 3);
    CHECK(m.def().sync.nPulseMs == 7);
    REQUIRE(m.setSync(QStringLiteral("soft"), QString(), 0, 0, &strWhy));
    CHECK_FALSE(m.def().sync.bIo);
    CHECK(m.def().sync.nLine == 3);   // 20261013 ZJH 换回来还在
    bool bIoAvail = false;
    for (const qa::AsmChoice& c : m.syncChoices()) {
        if (c.strId == QStringLiteral("io")) bIoAvail = c.bAvailable;
    }
    CHECK(bIoAvail);
}

// 20261014 ZJH Q10a 评审 B-S1：知道 IO 卡的输出路数时，线号超出当场拒；第 1 步原因行核同步设备在方案里、线号在路数内（停手生效时装配才不失败）
TEST_CASE("Q10a review wizard sync line count: a line beyond the IO device's outputs is refused; step 1 checks the device and the line") {
    AsmWizardModel m;
    m.setIoDevices({QStringLiteral("IO1")});
    m.setIoOutputCounts({{QStringLiteral("IO1"), 4}});
    m.reset({}, {QStringLiteral("相机1")}, {});
    QString strWhy;
    CHECK_FALSE(m.setSync(QStringLiteral("io"), QStringLiteral("IO1"), 4, 5, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("输出路数 4")));
    REQUIRE_MESSAGE(m.setSync(QStringLiteral("io"), QStringLiteral("IO1"), 3, 5, &strWhy), strWhy.toStdString());
    CHECK(m.draftValid(&strWhy));
    m.setIoOutputCounts({{QStringLiteral("IO1"), 2}});   // 20261014 ZJH 卡换小了：草稿里的 3 号线越界
    CHECK_FALSE(m.draftValid(&strWhy));
    CHECK(strWhy.contains(QStringLiteral("输出线 3")));
    m.setIoOutputCounts({});   // 20261014 ZJH 不知道路数：不核线号
    CHECK(m.draftValid(&strWhy));
    m.setIoDevices({QStringLiteral("IO2")});   // 20261014 ZJH 设备从方案里没了
    CHECK_FALSE(m.draftValid(&strWhy));
    CHECK(strWhy.contains(QStringLiteral("IO1")));
}

// 20261014 ZJH Q10a 评审 B-I3：同步线跟着记忆走——生效读回软触发（方案里不存同步线）后三格仍是上次那组，再切回硬触发同步不会回缺省
TEST_CASE("Q10a review wizard sync memo: io then applied soft read back keeps the last line settings for the next switch back") {
    AsmWizardModel m;
    m.setIoDevices({QStringLiteral("IO1"), QStringLiteral("IO2")});
    m.reset({}, {QStringLiteral("相机1")}, {});
    QString strWhy;
    REQUIRE(m.setSync(QStringLiteral("io"), QStringLiteral("IO2"), 5, 12, &strWhy));
    qa::AssemblyDef dIo = m.def();      // 20261014 ZJH 停手生效读回：硬触发同步
    m.setDef(dIo);
    REQUIRE(m.setSync(QStringLiteral("soft"), QString(), 0, 0, &strWhy));
    qa::AssemblyDef dSoft = m.def();    // 20261014 ZJH 停手生效读回：软触发——方案里不存同步线
    dSoft.sync = qa::AsmSyncDef();
    m.setDef(dSoft);
    CHECK_FALSE(m.def().sync.bIo);
    CHECK(m.def().sync.strDevice == QStringLiteral("IO2"));   // 20261014 ZJH 三格按记忆还原
    CHECK(m.def().sync.nLine == 5);
    CHECK(m.def().sync.nPulseMs == 12);
    m.reset({}, {QStringLiteral("相机1")}, {});   // 20261014 ZJH 开新工位：记忆清掉
    dSoft.sync = qa::AsmSyncDef();
    m.setDef(dSoft);
    CHECK(m.def().sync.strDevice.isEmpty());
}

// 20261014 ZJH Q10b-T6（设计 docs/superpowers/specs/2026-10-14-quartz-q10b-follow-mount-design.md §5、裁定 Q10b-R11）：安装方式挂在每一行、按相机联动
TEST_CASE("Q10b-T6 wizard model: mount follows the camera; a row moved to another camera takes that camera's mount; new rows take theirs; calib rows of follow cameras name their sources") {
    AsmWizardModel m = freshModel();
    m.setPositionCount(4);   // 20261014 ZJH 目标1 对象1（相机1）、目标2 对象2（相机2）
    REQUIRE(m.positionCount() == 4);
    pairTwoOnCamera2(m);     // 20261106 ZJH 现场简化 P5：第 2 对自己挂到相机2
    REQUIRE(m.def().vecPositions.at(2).strCamera == QStringLiteral("相机2"));
    CHECK(m.setCameraMount(0, AsmMount::FollowRot) == 2);   // 20261014 ZJH 相机1 两行都换
    CHECK(m.def().vecPositions.at(1).eMount == AsmMount::FollowRot);
    CHECK(m.def().vecPositions.at(2).eMount == AsmMount::Fixed);
    CHECK(m.setCameraMount(0, AsmMount::FollowRot) == 0);   // 20261014 ZJH 已经是：不改
    CHECK(m.setCameraMount(9, AsmMount::Follow) == 0);      // 20261014 ZJH 越界
    CHECK(m.setCameraMount(2, AsmMount::Follow) == 2);      // 20261014 ZJH 相机2 随 XY
    AsmPosition p3 = m.def().vecPositions.at(3);            // 20261014 ZJH 对象2 挪到相机1：跟眼在手上
    p3.strCamera = QStringLiteral("相机1");
    m.setPosition(3, p3);
    CHECK(m.def().vecPositions.at(3).eMount == AsmMount::FollowRot);
    m.setPositionCount(5);                                  // 20261014 ZJH 加一行：跟它那台相机
    const AsmPosition& p4 = m.def().vecPositions.at(4);
    CHECK(p4.eMount == (p4.strCamera == QStringLiteral("相机1") ? AsmMount::FollowRot : AsmMount::Follow));
    // 20261014 ZJH 标定行：随 XY 的相机1（目标1 + 对象1）九宫格用目标1、D± 用对象1
    AsmWizardModel m2 = freshModel();
    REQUIRE(m2.positionCount() == 2);
    m2.setCameraMount(0, AsmMount::Follow);
    AsmWizardCalibRow r = calibRowOf(m2.calibRows({}), QStringLiteral("相机1 · 目标"));
    CHECK(r.bCanCalib);
    CHECK(r.strStatus.contains(QStringLiteral("目标1")));
    CHECK(r.strStatus.contains(QStringLiteral("对象1")));
    CHECK(r.strBasePosition == QStringLiteral("目标1"));
    CHECK(calibRowOf(m2.calibRows({}), QStringLiteral("相机1 · 对象")).bCanCalib);
    // 20261014 ZJH 只剩目标：随 XY 标不了 D±（说对象位置）；眼在手上能标（用目标1）
    m2.setPositionCount(1);
    r = calibRowOf(m2.calibRows({}), QStringLiteral("相机1 · 目标"));
    CHECK_FALSE(r.bCanCalib);
    CHECK(r.strStatus.contains(QStringLiteral("对象位置")));
    m2.setCameraMount(0, AsmMount::FollowRot);
    const QVector<AsmWizardCalibRow> rows = m2.calibRows({});
    r = calibRowOf(rows, QStringLiteral("相机1 · 目标"));
    CHECK(r.bCanCalib);
    CHECK(r.strStatus.contains(QStringLiteral("目标1")));
    CHECK_FALSE(calibRowOf(rows, QStringLiteral("旋转中心")).bDone);   // 20261014 ZJH 还没标
    AsmWizardCalibKey kTar;   // 20261014 ZJH 标过目标那份（眼在手上标的）：旋转中心出了、手眼标定算做了
    kTar.strCamera = QStringLiteral("相机1");
    kTar.eRole = AsmRole::Target;
    kTar.eMount = AsmMount::FollowRot;
    const QVector<AsmWizardCalibRow> rowsDone = m2.calibRows({kTar});
    CHECK(calibRowOf(rowsDone, QStringLiteral("相机1 · 目标")).bDone);
    CHECK(calibRowOf(rowsDone, QStringLiteral("旋转中心")).bDone);
    CHECK(calibRowOf(rowsDone, QStringLiteral("手眼标定")).bDone);
    // 20261014 ZJH Q10b 评审 B-M3：有眼在手上的相机时点名它（不再叫人去选），不是旧的「以后提供」
    const QString strHe = calibRowOf(rows, QStringLiteral("手眼标定")).strStatus;
    CHECK(strHe.contains(QStringLiteral("眼在手上（相机1）")));
    CHECK_FALSE(strHe.contains(QStringLiteral("以后提供")));
    CHECK_FALSE(calibRowOf(rows, QStringLiteral("手眼标定")).bDone);
    // 20261014 ZJH Q10b 评审 B-S1 / A-I2：现有那份是按固定标的（安装方式改了）——当没标、说要重标，旋转中心没出
    AsmWizardCalibKey kOld = kTar;
    kOld.eMount = AsmMount::Fixed;
    const QVector<AsmWizardCalibRow> rowsOld = m2.calibRows({kOld});
    const AsmWizardCalibRow rOld = calibRowOf(rowsOld, QStringLiteral("相机1 · 目标"));
    CHECK_FALSE(rOld.bDone);
    CHECK(rOld.strStatus.contains(QStringLiteral("要重标")));
    CHECK(rOld.strStatus.contains(QStringLiteral("固定")));
    CHECK_FALSE(calibRowOf(rowsOld, QStringLiteral("旋转中心")).bDone);
}

// 20261014 ZJH Q10b 评审 B-I1：换模板、开关「拾取」时加回来的行跟相机的安装方式——向导不自己造出「一台相机两种安装」
TEST_CASE("Q10b review B-I1 wizard model: switching pick on and the template back and forth keeps each camera's mount (new part rows and returned rows follow it)") {
    // 20261014 ZJH 复现 A：两台相机都用了，开拾取段——新料行挂到相机1（眼在手上），跟它
    AsmWizardModel m = freshModel();
    m.setPositionCount(4);
    REQUIRE(m.positionCount() == 4);
    m.setCameraMount(0, AsmMount::FollowRot);
    m.setPick(true);
    QString strWhy;
    CHECK_MESSAGE(m.draftValid(&strWhy), strWhy.toStdString());
    for (const AsmPosition& p : m.def().vecPositions) {
        INFO(p.strName.toStdString());
        if (p.strCamera == QStringLiteral("相机1")) CHECK(p.eMount == AsmMount::FollowRot);
    }
    // 20261014 ZJH 复现 B：只拾取（目标 / 对象收起来）→ 新料行跟收起的相机1 的行；换回引导对位，还回来的行与料行一致
    AsmWizardModel m2 = freshModel();
    m2.setCameraMount(0, AsmMount::FollowRot);
    REQUIRE(m2.setTemplate(QStringLiteral("pick"), &strWhy));
    for (const AsmPosition& p : m2.def().vecPositions) {
        INFO(p.strName.toStdString());
        if (p.strCamera == QStringLiteral("相机1")) CHECK(p.eMount == AsmMount::FollowRot);
    }
    REQUIRE(m2.setTemplate(QStringLiteral("guide"), &strWhy));
    CHECK_MESSAGE(m2.draftValid(&strWhy), strWhy.toStdString());
    // 20261014 ZJH 只拾取时在表上把相机1 改回固定：还回来的目标 / 对象也是固定
    REQUIRE(m2.setTemplate(QStringLiteral("pick"), &strWhy));
    int nRow = -1;   // 20261014 ZJH 相机1 的那一行
    for (int i = 0; i < m2.positionCount(); ++i) {
        if (m2.def().vecPositions.at(i).strCamera == QStringLiteral("相机1")) nRow = i;
    }
    REQUIRE(nRow >= 0);
    m2.setCameraMount(nRow, AsmMount::Fixed);
    REQUIRE(m2.setTemplate(QStringLiteral("guide"), &strWhy));
    for (const AsmPosition& p : m2.def().vecPositions) {
        INFO(p.strName.toStdString());
        if (p.strCamera == QStringLiteral("相机1")) CHECK(p.eMount == AsmMount::Fixed);
    }
    // 20261014 ZJH 方案读回一个只拾取的工位（料1 在相机1、眼在手上；收起的目标 / 对象是空的）→ 换引导对位：缺省那一对跟相机1 的安装方式
    AsmWizardModel m3 = freshModel();
    AssemblyDef dPick = m3.def();
    dPick.strTemplate = kAsmTemplatePick;
    dPick.sections.bPick = true;
    AsmPosition part;
    part.strName = QStringLiteral("料1");
    part.strCamera = QStringLiteral("相机1");
    part.eRole = AsmRole::Part;
    part.nPoint = 1;
    part.eMount = AsmMount::FollowRot;
    dPick.vecPositions = {part};
    m3.setDef(dPick);
    REQUIRE(m3.setTemplate(QStringLiteral("guide"), &strWhy));
    int nCam1 = 0;   // 20261014 ZJH 相机1 的行数
    for (const AsmPosition& p : m3.def().vecPositions) {
        INFO(p.strName.toStdString());
        if (p.strCamera != QStringLiteral("相机1")) continue;
        ++nCam1;
        CHECK(p.eMount == AsmMount::FollowRot);
    }
    CHECK(nCam1 >= 2);   // 20261014 ZJH 料1 + 缺省那一对里至少一行在相机1
}

// 20261014 ZJH Q11a-T5（设计 §6）：向导模型选周期交换——要字读写通道；映射进草稿、换走再换回还在、停手生效读回别的输出时映射用记忆还原；
// 第 1 步：通道不在方案里点名、两块重叠点名
TEST_CASE("Q11a-T5 wizard model: cyclic exchange needs a word channel; the map goes into the draft and survives switching and a readback; step 1 names a missing channel and an overlap") {
    AsmWizardModel m;
    m.reset({}, {QStringLiteral("相机1")}, {QStringLiteral("PLC1")});
    QString strWhy;
    CHECK_FALSE(m.setMotion(QStringLiteral("cyclic"), QStringLiteral("没有"), &strWhy));
    CHECK(strWhy.contains(QStringLiteral("没有")));
    REQUIRE_MESSAGE(m.setMotion(QStringLiteral("cyclic"), QStringLiteral("PLC1"), &strWhy), strWhy.toStdString());
    CHECK(m.motionId() == QStringLiteral("cyclic"));
    CHECK(m.def().motion.eKind == AsmMotionKind::Cyclic);
    m.setCyclic(300, 320, AsmWordFormat::I32k, AsmWordOrder::HighFirst);
    CHECK(m.def().motion.cyclic.nOutBase == 300);
    REQUIRE_MESSAGE(m.draftValid(&strWhy), strWhy.toStdString());
    m.setCyclic(300, 303, AsmWordFormat::I32k, AsmWordOrder::HighFirst);  // 20261014 ZJH 重叠
    CHECK_FALSE(m.draftValid(&strWhy));
    CHECK(strWhy.contains(QStringLiteral("重叠")));
    m.setCyclic(300, 320, AsmWordFormat::I32k, AsmWordOrder::HighFirst);
    REQUIRE(m.setMotion(QStringLiteral("sim"), QString(), &strWhy));     // 20261014 ZJH 换走
    REQUIRE(m.setMotion(QStringLiteral("cyclic"), QStringLiteral("PLC1"), &strWhy));   // 20261014 ZJH 换回：映射还在
    CHECK(m.def().motion.cyclic.nInBase == 320);
    CHECK(m.def().motion.cyclic.eOrder == AsmWordOrder::HighFirst);
    AssemblyDef readBack = m.def();                                        // 20261014 ZJH 停手生效读回：别的输出（方案里不存映射）
    readBack.motion.eKind = AsmMotionKind::Plc;
    readBack.motion.cyclic = AsmCyclicDef{};
    m.setDef(readBack);
    CHECK(m.def().motion.cyclic.nOutBase == 300);                          // 20261014 ZJH 用记忆还原
    m.setContext({}, {QStringLiteral("相机1")}, {});                     // 20261014 ZJH 通道从方案里没了
    REQUIRE(m.setMotion(QStringLiteral("sim"), QString(), &strWhy));
    readBack.motion.eKind = AsmMotionKind::Cyclic;                         // 20261014 ZJH 读回的是周期交换、通道 PLC1
    readBack.motion.strChannel = QStringLiteral("PLC1");
    m.setDef(readBack);
    CHECK_FALSE(m.draftValid(&strWhy));
    CHECK(strWhy.contains(QStringLiteral("PLC1")));
}

// 20261014 ZJH Q11a 评审 B-m2：PLC 与周期交换共用字读写通道的记忆——PLC2 换到周期交换还是 PLC2、换回 PLC 也是；机械手的文本通道另记
TEST_CASE("Q11a review B-m2 wizard model: PLC and cyclic share one word-channel memory; the robot keeps its own") {
    AsmWizardModel m;
    m.setTextChannels({QStringLiteral("arm1"), QStringLiteral("arm2")});
    m.reset({}, {QStringLiteral("相机1"), QStringLiteral("相机2")}, {QStringLiteral("PLC1"), QStringLiteral("PLC2")});
    QString strWhy;   // 20261014 ZJH 拒绝原因
    REQUIRE_MESSAGE(m.setMotion(QStringLiteral("plc"), QStringLiteral("PLC2"), &strWhy), strWhy.toStdString());
    CHECK(m.motionChannelMemo(QStringLiteral("cyclic")) == QStringLiteral("PLC2"));   // 20261014 ZJH 原来各记各的：落回第一条 PLC1
    REQUIRE_MESSAGE(m.setMotion(QStringLiteral("cyclic"), m.motionChannelMemo(QStringLiteral("cyclic")), &strWhy), strWhy.toStdString());
    CHECK(m.def().motion.strChannel == QStringLiteral("PLC2"));
    REQUIRE_MESSAGE(m.setMotion(QStringLiteral("cyclic"), QStringLiteral("PLC1"), &strWhy), strWhy.toStdString());   // 20261014 ZJH 周期交换改到 PLC1
    REQUIRE_MESSAGE(m.setMotion(QStringLiteral("sim"), QString(), &strWhy), strWhy.toStdString());
    CHECK(m.motionChannelMemo(QStringLiteral("plc")) == QStringLiteral("PLC1"));       // 20261014 ZJH 换回 PLC 也是 PLC1
    CHECK(m.motionChannelMemo(QStringLiteral("cyclic")) == QStringLiteral("PLC1"));
    CHECK(m.motionChannelMemo(QStringLiteral("robot")).isEmpty());                     // 20261014 ZJH 机械手另记（没记过）
    REQUIRE(m.setPlatform(QStringLiteral("robot"), &strWhy));
    REQUIRE_MESSAGE(m.setMotion(QStringLiteral("robot"), QStringLiteral("arm2"), &strWhy), strWhy.toStdString());
    CHECK(m.motionChannelMemo(QStringLiteral("cyclic")) == QStringLiteral("PLC1"));    // 20261014 ZJH 机械手不动字读写通道的记忆
    CHECK(m.motionChannelMemo(QStringLiteral("robot")) == QStringLiteral("arm2"));
}

// 20261014 ZJH Q11b-T4：向导里的运动插件——要方案里的运动设备（没有时灰着、原因点名 motion.devices）；设备另记一份记忆；第 1 步点名离开方案的设备
TEST_CASE("Q11b-T4 wizard model: the motion plugin needs a motion device of the solution; it keeps its own device memory; step 1 names a device that left the solution") {
    AsmWizardModel m;
    m.reset({}, {QStringLiteral("相机1")}, {QStringLiteral("PLC1")});
    QString strWhy;   // 20261014 ZJH 拒绝原因
    CHECK_FALSE(m.setMotion(QStringLiteral("plugin"), QStringLiteral("M1"), &strWhy));   // 20261014 ZJH 方案里没有运动设备
    CHECK(strWhy.contains(QStringLiteral("motion.devices")));
    m.setMotionDevices({QStringLiteral("M1"), QStringLiteral("M2")});
    CHECK_FALSE(m.setMotion(QStringLiteral("plugin"), QStringLiteral("M9"), &strWhy));
    CHECK(strWhy.contains(QStringLiteral("M9")));
    REQUIRE_MESSAGE(m.setMotion(QStringLiteral("plugin"), QStringLiteral("M2"), &strWhy), strWhy.toStdString());
    CHECK(m.motionId() == QStringLiteral("plugin"));
    CHECK(m.def().motion.eKind == AsmMotionKind::Plugin);
    CHECK(m.def().motion.strDevice == QStringLiteral("M2"));
    CHECK(m.motionChannelMemo(QStringLiteral("plugin")) == QStringLiteral("M2"));
    REQUIRE_MESSAGE(m.draftValid(&strWhy), strWhy.toStdString());
    REQUIRE_MESSAGE(m.setMotion(QStringLiteral("plc"), QStringLiteral("PLC1"), &strWhy), strWhy.toStdString());
    CHECK(m.motionChannelMemo(QStringLiteral("plugin")) == QStringLiteral("M2"));   // 20261014 ZJH 运动设备另记
    CHECK(m.motionChannelMemo(QStringLiteral("cyclic")) == QStringLiteral("PLC1"));
    REQUIRE_MESSAGE(m.setMotion(QStringLiteral("plugin"), m.motionChannelMemo(QStringLiteral("plugin")), &strWhy), strWhy.toStdString());
    CHECK(m.def().motion.strDevice == QStringLiteral("M2"));
    m.setMotionDevices({QStringLiteral("M1")});                            // 20261014 ZJH M2 从方案里没了
    CHECK_FALSE(m.draftValid(&strWhy));
    CHECK(strWhy.contains(QStringLiteral("M2")));
}

// =====================================================================================
// 20261018 ZJH Q13e-T5 向导的数字 I/O（设计 docs/superpowers/specs/2026-10-18-quartz-q13e-io-control-design.md R11）
// =====================================================================================
TEST_CASE("Q13e-T5 wizard model: digital I/O needs an IO device; picking it fills the default lines and action; the line row is checked; switching away keeps the lines in memory") {
    AsmWizardModel m = freshModel();
    m.setIoDevices({QStringLiteral("IO1")});
    CHECK(choiceIn(m.triggerChoices(), QStringLiteral("io")).bAvailable);
    QString strWhy;
    CHECK_FALSE(m.setTrigger(QStringLiteral("io"), QStringLiteral("IO9"), &strWhy));   // 20261018 ZJH 方案里没有这台
    CHECK(strWhy.contains(QStringLiteral("IO9")));
    REQUIRE(m.setTrigger(QStringLiteral("io"), QStringLiteral("IO1"), &strWhy));
    CHECK(m.triggerId() == QStringLiteral("io"));
    {
        const AsmIoDef& io = m.def().io;
        CHECK(io.bEnabled);
        CHECK(io.strDevice == QStringLiteral("IO1"));
        REQUIRE(io.vecActions.size() == 1);
        CHECK(io.vecActions[0].nAction == static_cast<int>(AsmAction::Full));   // 20261018 ZJH 引导对位有闭环段：全流程
        CHECK(io.vecActions[0].nLine == 0);
        CHECK(io.nBusy == 1);   // 20261018 ZJH 缺省输出 1 / 2 / 3 / 4 = 忙 / 完成 / OK / NG（输入输出不同号）
        CHECK(io.nDone == 2);
        CHECK(io.nOk == 3);
        CHECK(io.nNg == 4);
        CHECK(io.nError == -1);
        CHECK_FALSE(m.def().plc.bEnabled);
        CHECK_FALSE(m.def().robotReq.bEnabled);
    }
    // 20261018 ZJH 一行线号：计算在输入 6，忙 7、完成 8、OK 不接、NG 9
    REQUIRE(m.setIoLines(6, static_cast<int>(AsmAction::Compute), 7, 8, -1, 9, &strWhy));
    CHECK(m.def().io.vecActions[0].nLine == 6);
    CHECK(m.def().io.vecActions[0].nAction == static_cast<int>(AsmAction::Compute));
    CHECK(m.def().io.nBusy == 7);
    CHECK(m.def().io.nOk == -1);
    // 20261018 ZJH 被拒的各条
    CHECK_FALSE(m.setIoLines(-1, 3, 7, 8, -1, 9, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("输入线")));
    CHECK_FALSE(m.setIoLines(6, kAsmCmdRecordGrip, 7, 8, -1, 9, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("动作码 9")));
    CHECK_FALSE(m.setIoLines(6, 3, 7, 7, -1, 9, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("输出线 7")));
    CHECK_FALSE(m.setIoLines(6, 3, -1, -1, 1, 9, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("至少要接一根")));
    CHECK_FALSE(m.setIoLines(6, 3, -2, 8, -1, 9, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("-2")));
    CHECK(m.def().io.vecActions[0].nLine == 6);   // 20261018 ZJH 拒了草稿不动
    // 20261018 ZJH 知道这台卡 8 路输出：NG 9 超出
    m.setIoOutputCounts({{QStringLiteral("IO1"), 8}});
    CHECK_FALSE(m.setIoLines(6, 3, 7, 8, -1, 9, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("路数 8")));
    REQUIRE(m.setIoLines(6, 3, 7, 5, -1, 4, &strWhy));
    // 20261018 ZJH 换走：数字 I/O 关；换回来线号还在
    REQUIRE(m.setTrigger(QStringLiteral("manual"), QString(), &strWhy));
    CHECK_FALSE(m.def().io.bEnabled);
    CHECK(m.triggerId() == QStringLiteral("manual"));
    REQUIRE(m.setTrigger(QStringLiteral("io"), QStringLiteral("IO1"), &strWhy));
    CHECK(m.def().io.vecActions[0].nLine == 6);
    CHECK(m.def().io.nDone == 5);
    // 20261018 ZJH 触发来源不是数字 I/O 时一行拒
    REQUIRE(m.setTrigger(QStringLiteral("manual"), QString(), &strWhy));
    CHECK_FALSE(m.setIoLines(6, 3, 7, 5, -1, 4, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("数字 I/O")));
}

TEST_CASE("Q13e-T5 wizard model: the I/O action follows the template and sections; an action still available is kept; the catalog greys what the sections lack") {
    AsmWizardModel m = freshModel();
    m.setIoDevices({QStringLiteral("IO1")});
    QString strWhy;
    REQUIRE(m.setTrigger(QStringLiteral("io"), QStringLiteral("IO1"), &strWhy));
    REQUIRE(m.def().io.vecActions[0].nAction == static_cast<int>(AsmAction::Full));
    // 20261018 ZJH 关了闭环：全流程发不了 → 计算
    m.setLoop(false);
    CHECK(m.def().io.vecActions[0].nAction == static_cast<int>(AsmAction::Compute));
    CHECK_FALSE(choiceIn(m.ioActionChoices(), QStringLiteral("5")).bAvailable);
    CHECK_FALSE(choiceIn(m.ioActionChoices(), QStringLiteral("5")).strWhyNot.isEmpty());
    CHECK_FALSE(m.setIoLines(0, static_cast<int>(AsmAction::Full), 1, 2, 3, 4, &strWhy));   // 20261018 ZJH 选不了
    CHECK_FALSE(strWhy.isEmpty());
    // 20261018 ZJH 加回闭环：计算仍能发，留着（不自作主张换回全流程）
    m.setLoop(true);
    CHECK(m.def().io.vecActions[0].nAction == static_cast<int>(AsmAction::Compute));
    // 20261018 ZJH 只拾取：计算发不了 → 拾取
    REQUIRE(m.setTemplate(QStringLiteral("pick"), &strWhy));
    CHECK(m.def().io.vecActions[0].nAction == static_cast<int>(AsmAction::Pick));
    CHECK(choiceIn(m.ioActionChoices(), QStringLiteral("8")).bAvailable);
    CHECK_FALSE(choiceIn(m.ioActionChoices(), QStringLiteral("3")).bAvailable);
    // 20261018 ZJH 换到 PLC 命令字：数字 I/O 关（一个来源）
    AsmWizardModel p;
    p.reset({}, {QStringLiteral("相机1")}, {QStringLiteral("PLC1")});
    p.setIoDevices({QStringLiteral("IO1")});
    REQUIRE(p.setTrigger(QStringLiteral("io"), QStringLiteral("IO1"), &strWhy));
    REQUIRE(p.setTrigger(QStringLiteral("plc"), QStringLiteral("PLC1"), &strWhy));
    CHECK_FALSE(p.def().io.bEnabled);
    CHECK(p.def().plc.bEnabled);
    CHECK(p.triggerId() == QStringLiteral("plc"));
}

// 20261018 ZJH Q13e 评审修正（review-a / review-b）：缺省线号按已知路数、第 1 步核设备与路数、输入路数、与别的动作线撞号、选机器人请求关数字 I/O、工段跟着动作
TEST_CASE("Q13e review wizard model: defaults fit a small device, step 1 checks the device and line counts, input counts are checked, extra action lines and the robot request interact") {
    AsmWizardModel m = freshModel();
    m.setIoDevices({QStringLiteral("IO1")});
    m.setIoOutputCounts({{QStringLiteral("IO1"), 4}});   // 20261018 ZJH 4 路输出：0–3
    m.setIoInputCounts({{QStringLiteral("IO1"), 4}});    // 20261018 ZJH 4 路输入：0–3
    QString strWhy;
    REQUIRE(m.setTrigger(QStringLiteral("io"), QStringLiteral("IO1"), &strWhy));
    CHECK(m.def().io.nNg == -1);                         // 20261018 ZJH A-I6：缺省 4 超出路数：不接
    CHECK(m.def().io.nOk == 3);
    CHECK(m.draftValid(&strWhy));
    // 20261018 ZJH B-M9 / M3：输入线、输出线正好等于路数被拒
    CHECK_FALSE(m.setIoLines(4, 5, 1, 2, 3, -1, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("路数 4")));
    CHECK_FALSE(m.setIoLines(0, 5, 1, 2, 4, -1, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("路数 4")));
    // 20261018 ZJH A-I6：方案里读回的草稿越界（别处改过）、设备不在了——第 1 步走不下去并点名
    qa::AssemblyDef d = m.def();
    d.io.nNg = 7;
    m.setDef(d);
    CHECK_FALSE(m.draftValid(&strWhy));
    CHECK(strWhy.contains(QStringLiteral("7")));
    d.io.nNg = -1;
    d.io.strDevice = QStringLiteral("IO9");
    m.setDef(d);
    CHECK_FALSE(m.draftValid(&strWhy));
    CHECK(strWhy.contains(QStringLiteral("IO9")));
    // 20261018 ZJH M2：方案里第二根动作线在 2，第一根改到 2 被拒
    d.io.strDevice = QStringLiteral("IO1");
    d.io.vecActions = {qa::AsmIoAction{5, 0}, qa::AsmIoAction{6, 2}};
    m.setDef(d);
    CHECK_FALSE(m.setIoLines(2, 5, 1, -1, 3, -1, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("io.actions")));
    // 20261018 ZJH M1：选机器人请求关数字 I/O
    AsmWizardModel p;
    p.reset({}, {QStringLiteral("相机1")}, {});
    p.setTextChannels({QStringLiteral("arm1")});
    p.setIoDevices({QStringLiteral("IO1")});
    REQUIRE(p.setTrigger(QStringLiteral("io"), QStringLiteral("IO1"), &strWhy));
    REQUIRE(p.setTrigger(QStringLiteral("robot"), QStringLiteral("arm1"), &strWhy));
    CHECK_FALSE(p.def().io.bEnabled);
    CHECK(p.triggerId() == QStringLiteral("robot"));
}

TEST_CASE("Q13e review wizard model: an action chosen for the recheck or the pick section moves to the default when that section is turned off (M5)") {
    AsmWizardModel m = freshModel();
    m.setIoDevices({QStringLiteral("IO1")});
    QString strWhy;
    REQUIRE(m.setTrigger(QStringLiteral("io"), QStringLiteral("IO1"), &strWhy));
    REQUIRE(m.setIoLines(0, static_cast<int>(AsmAction::Recheck), 1, 2, 3, 4, &strWhy));
    m.setRecheck(false);
    CHECK(m.def().io.vecActions[0].nAction == static_cast<int>(AsmAction::Full));
    m.setPick(true);
    REQUIRE(m.setIoLines(0, static_cast<int>(AsmAction::Pick), 1, 2, 3, 4, &strWhy));
    m.setPick(false);
    CHECK(m.def().io.vecActions[0].nAction == static_cast<int>(AsmAction::Full));
}

// 20261018 ZJH Q13e 变异 M6b / M7b / M7d：只有 1 路输出的卡上缺省「完成」放在输出 0；第 1 步核方案里多的动作线超输入路数、握手线正好等于输出路数
TEST_CASE("Q13e review wizard model: on a one-output device the default done goes to output 0; step 1 refuses an extra action line beyond the inputs and an output equal to the count") {
    AsmWizardModel m = freshModel();
    m.setIoDevices({QStringLiteral("IO1")});
    m.setIoOutputCounts({{QStringLiteral("IO1"), 1}});   // 20261018 ZJH 只有输出 0
    m.setIoInputCounts({{QStringLiteral("IO1"), 4}});    // 20261018 ZJH 输入 0–3
    QString strWhy;
    REQUIRE(m.setTrigger(QStringLiteral("io"), QStringLiteral("IO1"), &strWhy));
    CHECK(m.def().io.nBusy == -1);
    CHECK(m.def().io.nDone == 0);   // 20261018 ZJH 忙、OK、NG 都超出路数不接：完成放在 0（PLC 总得知道做完了）
    CHECK(m.def().io.nOk == -1);
    CHECK(m.def().io.nNg == -1);
    CHECK_MESSAGE(m.draftValid(&strWhy), strWhy.toStdString());
    // 20261018 ZJH 换成 4 路输出：方案里读回的 NG 正好在 4（= 路数）——第 1 步拒并点名
    m.setIoOutputCounts({{QStringLiteral("IO1"), 4}});
    qa::AssemblyDef d = m.def();
    d.io.nBusy = 1;
    d.io.nDone = 2;
    d.io.nNg = 4;
    m.setDef(d);
    CHECK_FALSE(m.draftValid(&strWhy));
    CHECK(strWhy.contains(QStringLiteral("输出线 4")));
    // 20261018 ZJH 方案里多的那根动作线在输入 4（= 路数）——第 1 步拒并点名
    d.io.nNg = -1;
    d.io.vecActions = {qa::AsmIoAction{5, 0}, qa::AsmIoAction{6, 4}};
    m.setDef(d);
    CHECK_FALSE(m.draftValid(&strWhy));
    CHECK(strWhy.contains(QStringLiteral("输入线 4")));
}

// 20261026 ZJH P2-f2b（裁定 P2f2-5）：第 ③ 步标定行按指纹核——记了指纹且对不上 = 要重标（说平台 / 方式改过）；对得上、没记（老标定）照算标过
TEST_CASE("P2-f2b wizard calib rows: a stored fingerprint that differs means recalibrate; a matching or missing one counts as done") {
    AsmWizardModel m = freshModel();
    AsmWizardCalibKey k;
    k.strCamera = QStringLiteral("相机1");
    k.eRole = AsmRole::Object;
    k.eMount = AsmMount::Fixed;
    CHECK(calibRowOf(m.calibRows({k}), QStringLiteral("相机1 · 对象")).bDone);   // 20261026 ZJH 没记指纹：老标定照认
    k.strFp = asmCalibFingerprint(m.def(), QStringLiteral("相机1"));
    CHECK(calibRowOf(m.calibRows({k}), QStringLiteral("相机1 · 对象")).bDone);   // 20261026 ZJH 对得上
    k.strFp = QStringLiteral("0000000000000000");
    const AsmWizardCalibRow r = calibRowOf(m.calibRows({k}), QStringLiteral("相机1 · 对象"));
    CHECK_FALSE(r.bDone);
    CHECK(r.strStatus.contains(QStringLiteral("要重标")));
    CHECK(r.strStatus.contains(QStringLiteral("运控平台或标定方式改过")));
}

// 20261026 ZJH P2-f2a：切到只拾取时，生产行都收起了的相机的标定点一起收（只剩标定点的相机校验不过）；料那台相机的标定点留着；换回引导一起还回来
TEST_CASE("P2-f2a wizard pick-only: a calib point whose camera keeps no production row is parked with the core rows and comes back") {
    AsmWizardModel m = freshModel();
    m.setPick(true);
    REQUIRE(m.positionCount() == 3);   // 20261026 ZJH 目标1、对象1、料1
    AsmPosition part = m.def().vecPositions.at(2);
    part.strCamera = QStringLiteral("相机2");   // 20261026 ZJH 料盘是另一台相机
    m.setPosition(2, part);
    m.setPositionCount(5);
    AsmPosition c1 = m.def().vecPositions.at(3);
    c1.strName = QStringLiteral("标定点1");
    c1.strCamera = QStringLiteral("相机1");
    c1.eRole = AsmRole::Calib;
    c1.nPoint = 0;
    m.setPosition(3, c1);
    AsmPosition c2 = c1;
    c2.strName = QStringLiteral("标定点2");
    c2.strCamera = QStringLiteral("相机2");
    m.setPosition(4, c2);
    REQUIRE(m.setTemplate(QStringLiteral("pick"), nullptr));
    QStringList lstNames;   // 20261026 ZJH 只拾取时表上的行
    for (const AsmPosition& p : m.def().vecPositions) lstNames << p.strName;
    CHECK(lstNames == QStringList{QStringLiteral("料1"), QStringLiteral("标定点2")});
    QString strWhy;
    AssemblyDef d = m.def();
    for (AsmPosition& p : d.vecPositions) p.strStation = positionStationName(QStringLiteral("装配2"), p.strName);
    CHECK_MESSAGE(d.validate(&strWhy), strWhy.toStdString());
    REQUIRE(m.setTemplate(QStringLiteral("guide"), nullptr));
    lstNames.clear();
    for (const AsmPosition& p : m.def().vecPositions) lstNames << p.strName;
    CHECK(lstNames.contains(QStringLiteral("目标1")));
    CHECK(lstNames.contains(QStringLiteral("标定点1")));
    CHECK(lstNames.size() == 5);
}

// 20261026 ZJH P2-f2a 评审重要 3（裁定 P2f2-1「换相机跟着」）：生产行换到别的相机、原相机只剩标定点——新相机没有标定点就把它带过去，有了就删掉；
// 换的是标定点自己照用户的
TEST_CASE("P2-f2a wizard model: when production rows leave a camera its calibration point follows to the new camera or goes if that camera has one") {
    AsmWizardModel m = freshModel();   // 20261026 ZJH 目标1、对象1（相机1）
    m.setPositionCount(3);
    AsmPosition c = m.def().vecPositions.at(2);
    c.strName = QStringLiteral("标定点1");
    c.strCamera = QStringLiteral("相机1");
    c.eRole = AsmRole::Calib;
    c.nPoint = 0;
    m.setPosition(2, c);
    REQUIRE(m.positionCount() == 3);
    AsmPosition t = m.def().vecPositions.at(0);
    t.strCamera = QStringLiteral("相机2");
    m.setPosition(0, t);
    CHECK(m.def().vecPositions.at(2).strCamera == QStringLiteral("相机1"));   // 20261026 ZJH 相机1 还有对象1：不动
    AsmPosition o = m.def().vecPositions.at(1);
    o.strCamera = QStringLiteral("相机2");
    m.setPosition(1, o);
    REQUIRE(m.positionCount() == 3);
    CHECK(m.def().vecPositions.at(2).strCamera == QStringLiteral("相机2"));   // 20261026 ZJH 相机1 空了：标定点跟到相机2
    CHECK(m.def().vecPositions.at(2).eRole == AsmRole::Calib);
    // 20261026 ZJH 再加一台相机1 的标定点、把对象1 换回相机1 又换走：相机1 只剩它，相机2 已有标定点 → 删掉
    o.strCamera = QStringLiteral("相机1");
    m.setPosition(1, o);
    m.setPositionCount(4);
    AsmPosition c1 = c;
    c1.strName = QStringLiteral("标定点9");
    m.setPosition(3, c1);
    REQUIRE(m.positionCount() == 4);
    o.strCamera = QStringLiteral("相机2");
    m.setPosition(1, o);
    CHECK(m.positionCount() == 3);
    CHECK(m.def().positionNamed(QStringLiteral("标定点9")) == nullptr);
    // 20261026 ZJH 换的是标定点自己：照用户的（不跟、不删）
    AsmPosition cSelf = m.def().vecPositions.at(2);
    cSelf.strCamera = QStringLiteral("相机1");
    m.setPosition(2, cSelf);
    CHECK(m.positionCount() == 3);
    CHECK(m.def().vecPositions.at(2).strCamera == QStringLiteral("相机1"));
}

// 20261026 ZJH P2-f2a 评审重要 3 / 次要 7：关「拾取」时料盘相机的标定点随料行收起（只剩它校验不过），再开拾取一起还回来
TEST_CASE("P2-f2a wizard model: turning pick off parks the tray camera's calibration point with the part rows and brings it back") {
    AsmWizardModel m = freshModel();
    m.setPick(true);
    REQUIRE(m.positionCount() == 3);
    AsmPosition part = m.def().vecPositions.at(2);
    part.strCamera = QStringLiteral("相机2");
    m.setPosition(2, part);
    m.setPositionCount(4);
    AsmPosition c2 = m.def().vecPositions.at(3);
    c2.strName = QStringLiteral("标定点2");
    c2.strCamera = QStringLiteral("相机2");
    c2.eRole = AsmRole::Calib;
    c2.nPoint = 0;
    m.setPosition(3, c2);
    m.setPick(false);
    QStringList lstNames;
    for (const AsmPosition& p : m.def().vecPositions) lstNames << p.strName;
    CHECK(lstNames == QStringList{QStringLiteral("目标1"), QStringLiteral("对象1")});
    m.setPick(true);
    lstNames.clear();
    for (const AsmPosition& p : m.def().vecPositions) lstNames << p.strName;
    CHECK(lstNames.contains(QStringLiteral("料1")));
    CHECK(lstNames.contains(QStringLiteral("标定点2")));
    CHECK(lstNames.size() == 4);
}

// 20261026 ZJH P2-g4（裁定 P2g-9）：上料定位预设——1 行目标+对象（相机跟原来第一行、只许固定）、关闭环 / 复检 / 拾取；加行加的也是目标+对象；关掉换回目标 / 对象
// 20261026 ZJH P2-g3：改用途成目标+对象缺省名「上料k」；标定行按对象标
TEST_CASE("P2-g4 wizard model: the feed preset gives one fixed target+object row with loop and recheck off, adds more such rows, and switches back; P2-g3 naming and calib rows") {
    AsmWizardModel m = freshModel();
    AsmPosition o = m.def().vecPositions.at(0);
    o.strCamera = QStringLiteral("相机2");
    m.setPosition(0, o);
    m.setPosition(1, [&] { AsmPosition q = m.def().vecPositions.at(1); q.strCamera = QStringLiteral("相机2"); return q; }());
    CHECK_FALSE(m.isFeed());
    m.setFeed(true);
    REQUIRE(m.isFeed());
    REQUIRE(m.positionCount() == 1);
    const AsmPosition r = m.def().vecPositions.at(0);
    CHECK(r.eRole == AsmRole::TargetRef);
    CHECK(r.strName == QStringLiteral("上料1"));
    CHECK(r.strCamera == QStringLiteral("相机2"));
    CHECK(r.eMount == AsmMount::Fixed);
    CHECK_FALSE(m.def().sections.bLoop);
    CHECK_FALSE(m.def().sections.bRecheck);
    CHECK(m.def().strTemplate == kAsmTemplateGuide);
    QString strWhy;
    CHECK_MESSAGE(m.draftValid(&strWhy), strWhy.toStdString());
    m.setPositionCount(2);
    REQUIRE(m.positionCount() == 2);
    CHECK(m.def().vecPositions.at(1).eRole == AsmRole::TargetRef);
    CHECK(m.def().vecPositions.at(1).nPoint == 2);
    CHECK(m.def().vecPositions.at(1).strName == QStringLiteral("上料2"));
    CHECK(calibRowOf(m.calibRows({}), QStringLiteral("相机2 · 对象")).bCanCalib);   // 20261026 ZJH 目标+对象按对象标
    m.setFeed(false);
    CHECK_FALSE(m.isFeed());
    QStringList lstNames;
    for (const AsmPosition& p : m.def().vecPositions) lstNames << p.strName;
    CHECK(lstNames == QStringList{QStringLiteral("目标1"), QStringLiteral("对象1")});
    CHECK(m.def().sections.bLoop);
    CHECK(m.def().sections.bRecheck);
    // 20261026 ZJH 改用途成目标+对象：缺省名跟着换
    CHECK(m.defaultNameAfterRole(1, AsmRole::TargetRef, 2) == QStringLiteral("上料2"));
}

// 20261027 ZJH P2-g 评审重要 2：上料定位开着拾取 / 多相机 / 从只拾取按进来都给出合法草稿；关掉时收起的行回来
TEST_CASE("P2-g4 wizard model: the feed preset stays valid with pick on, with several cameras and from pick-only, and gives the rows back") {
    auto valid = [](const AsmWizardModel& m) {
        AssemblyDef d = m.def();
        for (AsmPosition& p : d.vecPositions) p.strStation = positionStationName(QStringLiteral("装配2"), p.strName);
        QString strWhy;
        const bool bOk = d.validate(&strWhy);
        INFO(strWhy.toStdString());
        return bOk;
    };
    // 20261027 ZJH 开着拾取：料行收起、拾取关
    {
        AsmWizardModel m = freshModel();
        m.setPick(true);
        m.setFeed(true);
        CHECK(m.isFeed());
        CHECK_FALSE(m.def().hasPick());
        CHECK(valid(m));
        m.setFeed(false);
        CHECK(m.def().positionNamed(QStringLiteral("目标1")) != nullptr);
    }
    // 20261027 ZJH 两台相机各有标定点：另一台的标定点随核心行收起、关掉时回来
    {
        AsmWizardModel m = freshModel();
        m.setPositionCount(4);   // 20261027 ZJH 目标2 / 对象2 在相机2
        pairTwoOnCamera2(m);     // 20261106 ZJH 现场简化 P5：第 2 对自己挂到相机2
        for (const QString& strCam : {QStringLiteral("相机1"), QStringLiteral("相机2")}) {
            m.setPositionCount(m.positionCount() + 1);
            AsmPosition c = m.def().vecPositions.last();
            c.strName = QStringLiteral("标定") + strCam;
            c.strCamera = strCam;
            c.eRole = AsmRole::Calib;
            c.nPoint = 0;
            m.setPosition(m.positionCount() - 1, c);
        }
        REQUIRE(m.positionCount() == 6);
        m.setFeed(true);
        CHECK(valid(m));
        CHECK(m.def().positionNamed(QStringLiteral("标定相机2")) == nullptr);
        m.setFeed(false);
        CHECK(m.def().positionNamed(QStringLiteral("标定相机2")) != nullptr);
        CHECK(m.def().positionNamed(QStringLiteral("目标2")) != nullptr);
        CHECK(valid(m));
    }
    // 20261027 ZJH 从只拾取按进来：记忆里的目标 / 对象留着，上料那行跟它们的相机
    {
        AsmWizardModel m = freshModel();
        for (int i = 0; i < 2; ++i) {   // 20261027 ZJH 目标 / 对象挪到相机2、对象改个名（缺省一对认不出来）
            AsmPosition q = m.def().vecPositions.at(i);
            q.strCamera = QStringLiteral("相机2");
            if (q.eRole == AsmRole::Object) q.strName = QStringLiteral("对象X");
            m.setPosition(i, q);
        }
        m.setPick(true);
        REQUIRE(m.setTemplate(QStringLiteral("pick"), nullptr));
        m.setFeed(true);
        CHECK(m.isFeed());
        CHECK(m.def().vecPositions.at(0).strCamera == QStringLiteral("相机2"));   // 20261027 ZJH 跟记忆里的目标 / 对象的相机
        CHECK(valid(m));
        m.setFeed(false);
        CHECK(m.def().positionNamed(QStringLiteral("对象X")) != nullptr);   // 20261027 ZJH 记忆里的那一对回来（不是缺省一对）
    }
}

// 20261107 ZJH S1 ① 页「对位方式 + Mark 数」的模型：认出的方式；改成对基准 = 上料定位那一套（引导对位、闭环 / 复检关、贴装换回引导对位）；
// 从上料定位换出来闭环 / 复检开回来；单相机新点挂它；只拾取 / 越界拒、草稿一个字段不动
TEST_CASE("S1 wizard model: the align layout reads the draft; reference is the feed preset; leaving it turns loop and recheck back on; pick-only and bad Marks are refused untouched") {
    AsmWizardModel m = freshModel();   // 20261107 ZJH 缺省「目标1 + 对象1」（相机1）
    CHECK(m.alignLayout().eMode == AsmAlignMode::Fixture);
    CHECK(m.alignLayout().nMarks == 1);
    QString strWhy;
    REQUIRE_MESSAGE(m.setAlignLayout(AsmAlignMode::Fixture, 2, &strWhy), strWhy.toStdString());
    REQUIRE(m.positionCount() == 4);
    for (const AsmPosition& p : m.def().vecPositions) CHECK(p.strCamera == QStringLiteral("相机1"));   // 20261107 ZJH 表里只用一台：新点挂它（方案里的相机2 不碰）
    CHECK(m.def().sections.bLoop);
    REQUIRE_MESSAGE(m.setTemplate(QStringLiteral("place"), &strWhy), strWhy.toStdString());   // 20261107 ZJH 贴装
    REQUIRE_MESSAGE(m.setAlignLayout(AsmAlignMode::Reference, 2, &strWhy), strWhy.toStdString());
    CHECK(m.isFeed());                                   // 20261107 ZJH 对基准 = 上料定位（引导对位 + 只有目标+对象）
    CHECK(m.def().strTemplate == kAsmTemplateGuide);     // 20261107 ZJH 贴装换回引导对位（同上料定位芯片）
    CHECK_FALSE(m.def().sections.bLoop);
    CHECK_FALSE(m.def().sections.bRecheck);
    CHECK(m.alignLayout().eMode == AsmAlignMode::Reference);
    CHECK(m.alignLayout().nMarks == 2);
    CHECK_MESSAGE(m.draftValid(&strWhy), strWhy.toStdString());
    REQUIRE_MESSAGE(m.setAlignLayout(AsmAlignMode::Other, 2, &strWhy), strWhy.toStdString());   // 20261107 ZJH 从上料定位换出来
    CHECK(m.def().sections.bLoop);                       // 20261107 ZJH 闭环 / 复检开回来（同上料定位芯片弹起）
    CHECK(m.def().sections.bRecheck);
    CHECK(m.alignLayout().eMode == AsmAlignMode::Other);
    CHECK_MESSAGE(m.draftValid(&strWhy), strWhy.toStdString());
    m.setLoop(false);                                    // 20261107 ZJH 用户关了闭环
    REQUIRE(m.setAlignLayout(AsmAlignMode::Fixture, 3, &strWhy));   // 20261107 ZJH 不是从上料定位换出来：工段不动
    CHECK_FALSE(m.def().sections.bLoop);
    // 20261107 ZJH 拒：越界、自定义、只拾取——草稿一个字段不动
    const AssemblyDef dBefore = m.def();
    strWhy.clear();
    CHECK_FALSE(m.setAlignLayout(AsmAlignMode::Fixture, asmAlignMaxMarks(AsmAlignMode::Fixture) + 1, &strWhy));
    CHECK_FALSE(strWhy.isEmpty());
    CHECK_FALSE(m.setAlignLayout(AsmAlignMode::Custom, 2, &strWhy));
    CHECK(sameAssemblySettings(m.def(), dBefore));
    REQUIRE(m.setTemplate(QStringLiteral("pick"), &strWhy));   // 20261107 ZJH 只拾取
    strWhy.clear();
    CHECK_FALSE(m.setAlignLayout(AsmAlignMode::Fixture, 1, &strWhy));
    CHECK(strWhy.contains(QStringLiteral("拾取")));
    CHECK(m.alignLayout().eMode == AsmAlignMode::Custom);   // 20261107 ZJH 只拾取没有对位的点：认不出
}
