// 20261010 ZJH Q1-1 装配工位定义（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §3.1）的规格用例。
//
// 压舱的三条：
//   ① JSON 往返：手写方案省掉的键取缺省、存一次逐字不变、顶层不认识的键原样带回（与 StationDef / AlignConfig 同一规矩）；
//   ② 校验点名：拍照位置表的每一条规则（1–16 个、点号配对、名字与位置工位唯一、相机非空、随动 Q10 才做……）违反时
//     （20261014 ZJH Q10b 更正：随动已解封，安装方式的规则在 TestAsmFollowMount.cpp）
//      错误文字里要有那个位置名或点号——现场看到一句「定义不合法」是查不出哪一行的；
//   ③ 装配工位的识别只认工位 extra 里的 assembly 段，普通工位不受影响。
#include <doctest/doctest.h>
#include "AssemblyDef.h"   // 被测：AssemblyDef、AsmPosition、assemblyDefOf / storeAssemblyDef
#include "AsmPlcCodec.h"   // 20261011 ZJH Q2a-T6：plcmap::kSpan（基址上界）
#include "AsmTypes.h"      // 被测：动作 / 来源 / 错误码文字
#include "Station.h"       // isAssemblyStation、kAssemblyKey
#include "Solution.h"      // 20261010 ZJH 评审 I2：setAssemblyProduct 写回方案
#include <QJsonArray>      // 构造用例 JSON
#include <QJsonDocument>   // 字面量 JSON 解析、字节级比对
#include <limits>          // 20261012 ZJH Q9b-T2 NaN（基准位非有限）
#include <string>          // INFO 里打印 QString（doctest 把 const char* 打成地址）

using namespace quartz::assembly;

namespace {

// 20261010 ZJH 字面量 JSON → 对象（用例里的 JSON 都是手写的合法 JSON）
QJsonObject obj(const char* szJson) {
    return QJsonDocument::fromJson(QByteArray(szJson)).object();   // 20261010 ZJH 返回解析结果
}

// 20261010 ZJH 对象 → 紧凑字节（QJsonObject 键有序：同内容同字节，用来比「存一次逐字不变」）
QByteArray bytesOf(const QJsonObject& o) {
    return QJsonDocument(o).toJson(QJsonDocument::Compact);   // 20261010 ZJH 紧凑格式
}

// 20261010 ZJH 造一个拍照位置（用例里大量用到，省得每处写七个字段）
AsmPosition pos(const QString& strName, const QString& strCam, AsmRole eRole, int nPoint) {
    AsmPosition p;                                   // 20261010 ZJH 新位置
    p.strName = strName;                             // 20261010 ZJH 位置名
    p.strCamera = strCam;                            // 20261010 ZJH 相机
    p.eRole = eRole;                                 // 20261010 ZJH 用途
    p.nPoint = nPoint;                               // 20261010 ZJH 点号
    p.strStation = QStringLiteral("装配1·") + strName;   // 20261010 ZJH 位置工位名（按生成规则）
    return p;                                        // 20261010 ZJH 返回
}

// 20261010 ZJH 两点、两台相机、每台相机管一对目标 / 对象（演示方案同款）的合法定义
AssemblyDef twoPointDef() {
    AssemblyDef d;                                                              // 20261010 ZJH 缺省其余字段
    d.lstProducts = {QStringLiteral("品种1"), QStringLiteral("品种2")};        // 20261010 ZJH 两个品种
    d.vecPositions = {pos(QStringLiteral("位置1"), QStringLiteral("相机1"), AsmRole::Target, 1),
                      pos(QStringLiteral("位置2"), QStringLiteral("相机2"), AsmRole::Target, 2),
                      pos(QStringLiteral("位置3"), QStringLiteral("相机1"), AsmRole::Object, 1),
                      pos(QStringLiteral("位置4"), QStringLiteral("相机2"), AsmRole::Object, 2)};
    return d;                                                                   // 20261010 ZJH 返回
}

// 20261010 ZJH 校验并取错误文字（合法时返回空串）
QString why(const AssemblyDef& d) {
    QString strErr;                         // 20261010 ZJH 错误文字
    const bool bOk = d.validate(&strErr);   // 20261010 ZJH 校验
    return bOk ? QString() : strErr;        // 20261010 ZJH 合法 → 空串
}

// 20261011 ZJH Q2a-T9 造一个卡槽（五个字段一次给齐）
AsmSlot slot(const QString& strName, int nStage, const QString& strPosition, const QString& strToolType, AsmSlotMode eMode) {
    AsmSlot s;                         // 20261011 ZJH 新卡槽
    s.strName = strName;               // 20261011 ZJH 卡槽名（= 挂载处的节点名）
    s.nStage = nStage;                 // 20261011 ZJH 阶段 1 / 4
    s.strPosition = strPosition;       // 20261011 ZJH 挂在哪个拍照位置
    s.strToolType = strToolType;       // 20261011 ZJH 工具类型
    s.eMode = eMode;                   // 20261011 ZJH 挂法
    return s;                          // 20261011 ZJH 返回
}

// 20261011 ZJH Q2a-T9 两点四位置 + 两个卡槽（对象位置 3 挂一个影响回复的读码、对象位置 4 挂一个只记录的缺陷检测）
AssemblyDef slottedDef() {
    AssemblyDef d = twoPointDef();   // 20261011 ZJH 合法的位置表
    d.vecSlots = {slot(QStringLiteral("读码"), 1, QStringLiteral("位置3"), QStringLiteral("DataCode"), AsmSlotMode::Affect),
                  slot(QStringLiteral("缺陷"), 4, QStringLiteral("位置4"), QStringLiteral("Blob"), AsmSlotMode::Record)};
    return d;                        // 20261011 ZJH 返回
}

}   // namespace

TEST_CASE("Q1-1 装配定义: 缺键取缺省——模板引导贴装、一个品种、平台 XYD 轴向 (1,−1,−1)、超限 ±5、运动无、PLC 关") {
    AssemblyDef d;   // 20261010 ZJH 从空对象读
    QString strErr;
    REQUIRE(AssemblyDef::fromJson(QJsonObject(), &d, &strErr));
    CHECK(d.nVersion == 1);
    CHECK(d.strTemplate == QStringLiteral("guidePlace"));
    REQUIRE(d.lstProducts.size() == 1);   // 20261010 ZJH 先判长度再取值（Debug 越界弹框会挂住进程）
    CHECK(d.lstProducts.at(0) == QStringLiteral("品种1"));
    CHECK(d.nProduct == 0);
    CHECK(d.vecPositions.isEmpty());
    CHECK(d.platform.eType == quartz::align::PlatformType::XYD);
    CHECK(d.platform.sign.nX == 1);
    CHECK(d.platform.sign.nY == -1);
    CHECK(d.platform.sign.nD == -1);
    CHECK(d.limits.dMaxX == doctest::Approx(5.0));
    CHECK(d.limits.dMinD == doctest::Approx(-5.0));
    CHECK(d.motion.eKind == AsmMotionKind::None);
    CHECK(d.motion.nBase == 100);
    CHECK(d.motion.nTimeoutMs == 10000);
    CHECK(d.motion.sim.dGain == doctest::Approx(1.0));
    CHECK_FALSE(d.plc.bEnabled);
    CHECK(d.plc.nBase == 100);
    CHECK(d.plc.nPollMs == 20);
}

TEST_CASE("Q1-1 装配定义: 完整 JSON 往返逐字不变，顶层未知键原样带回") {
    const QJsonObject o = obj(R"({
        "version": 1, "template": "guidePlace", "products": ["A", "B"], "product": 1,
        "positions": [
          {"name": "左目标", "camera": "相机1", "role": "target", "point": 1, "mount": "fixed", "station": "装配1·左目标", "markNode": "Mark"},
          {"name": "左对象", "camera": "相机1", "role": "object", "point": 1, "mount": "fixed", "station": "装配1·左对象", "markNode": "Mark"}
        ],
        "platform": {"type": "XYD", "signX": -1, "signY": 1, "signD": 1},
        "limits": {"maxX": 3, "maxY": 4, "maxD": 2, "minX": -3, "minY": -4, "minD": -2},
        "motion": {"kind": "sim", "channel": "", "base": 200, "timeoutMs": 5000,
                   "sim": {"gain": 0.9, "delayMs": 30, "start": {"x": 0.3, "y": -0.2, "d": 0.8}, "scene": {"cameras": []}}},
        "plc": {"enabled": true, "channel": "PLC1", "base": 300, "pollMs": 10},
        "future": {"keep": true}
    })");
    AssemblyDef d;
    QString strErr;
    REQUIRE(AssemblyDef::fromJson(o, &d, &strErr));
    INFO("错误：", strErr.toStdString());
    REQUIRE(d.vecPositions.size() == 2);
    CHECK(d.vecPositions.at(0).strName == QStringLiteral("左目标"));
    CHECK(d.vecPositions.at(0).eRole == AsmRole::Target);
    CHECK(d.vecPositions.at(1).eRole == AsmRole::Object);
    CHECK(d.vecPositions.at(1).nPoint == 1);
    CHECK(d.platform.sign.nX == -1);
    CHECK(d.limits.dMaxY == doctest::Approx(4.0));
    CHECK(d.motion.eKind == AsmMotionKind::Sim);
    CHECK(d.motion.sim.dGain == doctest::Approx(0.9));
    CHECK(d.motion.sim.nDelayMs == 30);
    CHECK(d.motion.sim.axisStart.dD == doctest::Approx(0.8));
    CHECK(d.motion.sim.scene.contains(QStringLiteral("cameras")));
    CHECK(d.plc.bEnabled);
    CHECK(d.plc.strChannel == QStringLiteral("PLC1"));
    CHECK(d.nProduct == 1);
    CHECK(d.productName() == QStringLiteral("B"));
    CHECK(d.extra.contains(QStringLiteral("future")));
    // 20261010 ZJH 存回去再读一遍、再存：两次存出的字节相同（老方案存一次逐字不变）
    const QJsonObject o2 = d.toJson();
    AssemblyDef d2;
    REQUIRE(AssemblyDef::fromJson(o2, &d2, &strErr));
    CHECK(bytesOf(d2.toJson()) == bytesOf(o2));
    CHECK(o2.value(QStringLiteral("future")).toObject().value(QStringLiteral("keep")).toBool());
}

TEST_CASE("Q1-1 装配定义: 读入时类型不对点名报错——位置不是数组、用途 / 安装 / 运动方式 / 平台类型认不出") {
    AssemblyDef d;
    QString strErr;
    CHECK_FALSE(AssemblyDef::fromJson(obj(R"({"positions": {}})"), &d, &strErr));
    CHECK(strErr.contains(QStringLiteral("positions")));
    CHECK_FALSE(AssemblyDef::fromJson(obj(R"({"positions": [{"name": "P", "camera": "C", "role": "side"}]})"), &d, &strErr));
    CHECK(strErr.contains(QStringLiteral("side")));
    CHECK_FALSE(AssemblyDef::fromJson(obj(R"({"positions": [{"name": "P", "camera": "C", "role": "target", "mount": "flying"}]})"), &d, &strErr));
    CHECK(strErr.contains(QStringLiteral("flying")));
    // 20261012 ZJH Q9a-T2：robot 收下了（机械手文本协议）；认不出的照旧拒，并点名认得的（含 robot）
    CHECK_FALSE(AssemblyDef::fromJson(obj(R"({"motion": {"kind": "fieldbus"}})"), &d, &strErr));
    CHECK(strErr.contains(QStringLiteral("fieldbus")));
    CHECK(strErr.contains(QStringLiteral("robot")));
    CHECK(strErr.contains(QStringLiteral("cyclic")));   // 20261014 ZJH Q11a-T4 认得的种类表带上周期交换
    // 20261011 ZJH Q4-T2：UVW / θXY 收下了；缺轴平台（XY 等）照旧拒，并点名认得的三种
    CHECK_FALSE(AssemblyDef::fromJson(obj(R"({"platform": {"type": "XY"}})"), &d, &strErr));
    CHECK(strErr.contains(QStringLiteral("XY")));
    CHECK(strErr.contains(QStringLiteral("UVW")));
}

TEST_CASE("Q1-1 装配定义: 合法的两点四位置（一台相机管两个位置）通过校验，点号升序、按用途与点号取位置") {
    const AssemblyDef d = twoPointDef();
    CHECK(why(d).isEmpty());
    const QVector<int> vecPts = d.points();
    REQUIRE(vecPts.size() == 2);
    CHECK(vecPts.at(0) == 1);
    CHECK(vecPts.at(1) == 2);
    const AsmPosition* pObj2 = d.position(AsmRole::Object, 2);
    REQUIRE(pObj2 != nullptr);
    CHECK(pObj2->strName == QStringLiteral("位置4"));
    CHECK(d.position(AsmRole::Target, 3) == nullptr);
}

TEST_CASE("Q1-1 装配定义: 拍照位置 1–16 个——0 个与 17 个都拒绝") {
    AssemblyDef d;
    CHECK(why(d).contains(QStringLiteral("1–16")));
    // 20261010 ZJH 17 个：8 对 + 多一个目标（点号也会超，但先报个数）
    for (int k = 0; k < 17; ++k) {
        d.vecPositions.push_back(pos(QStringLiteral("P%1").arg(k + 1), QStringLiteral("C"), (k % 2) ? AsmRole::Object : AsmRole::Target, k / 2 + 1));
    }
    CHECK(why(d).contains(QStringLiteral("1–16")));
}

TEST_CASE("Q1-1 装配定义: 点号配对——缺对象、缺目标、同一点两个目标都点名点号") {
    AssemblyDef d = twoPointDef();
    d.vecPositions.removeLast();   // 20261010 ZJH 去掉点 2 的对象
    QString strWhy = why(d);
    INFO(strWhy.toStdString());
    CHECK(strWhy.contains(QStringLiteral("点 2")));
    CHECK(strWhy.contains(QStringLiteral("对象")));
    d = twoPointDef();
    d.vecPositions.removeAt(1);   // 20261010 ZJH 去掉点 2 的目标
    strWhy = why(d);
    CHECK(strWhy.contains(QStringLiteral("点 2")));
    CHECK(strWhy.contains(QStringLiteral("目标")));
    d = twoPointDef();
    d.vecPositions[1].nPoint = 1;   // 20261010 ZJH 位置2 改成点 1 的目标：点 1 两个目标、点 2 缺目标
    strWhy = why(d);
    CHECK(strWhy.contains(QStringLiteral("点 1")));
}

TEST_CASE("Q1-1 装配定义: 点号 1–8——0 与 9 都拒绝并点名位置") {
    AssemblyDef d = twoPointDef();
    d.vecPositions[0].nPoint = 0;
    CHECK(why(d).contains(QStringLiteral("位置1")));
    d = twoPointDef();
    d.vecPositions[3].nPoint = 9;
    CHECK(why(d).contains(QStringLiteral("位置4")));
}

TEST_CASE("Q1-1 装配定义: 位置名重复、位置工位重复、相机空、定位节点空——各自点名") {
    AssemblyDef d = twoPointDef();
    d.vecPositions[1].strName = QStringLiteral("位置1");
    CHECK(why(d).contains(QStringLiteral("位置1")));
    d = twoPointDef();
    d.vecPositions[2].strStation = d.vecPositions[0].strStation;
    CHECK(why(d).contains(d.vecPositions[0].strStation));
    d = twoPointDef();
    d.vecPositions[2].strCamera.clear();
    CHECK(why(d).contains(QStringLiteral("位置3")));
    d = twoPointDef();
    d.vecPositions[3].strMarkNode.clear();
    CHECK(why(d).contains(QStringLiteral("位置4")));
}

// 20261014 ZJH Q10b-T3 翻锚点：随动解封——一台相机的位置安装方式一致即合法（混装、直线驱动的 D 等规则见 TestAsmFollowMount.cpp）
TEST_CASE("Q1-1 装配定义: 随动安装 Q10b 起解封——相机1 的两个位置都随动即合法") {
    AssemblyDef d = twoPointDef();
    d.vecPositions[0].eMount = AsmMount::Follow;
    d.vecPositions[2].eMount = AsmMount::Follow;
    CHECK(why(d).isEmpty());
}

TEST_CASE("Q1-1 装配定义: 品种表空、品种名重复、当前品种越界都拒绝") {
    AssemblyDef d = twoPointDef();
    d.lstProducts.clear();
    CHECK_FALSE(why(d).isEmpty());
    d = twoPointDef();
    d.lstProducts = {QStringLiteral("A"), QStringLiteral("A")};
    CHECK(why(d).contains(QStringLiteral("A")));
    d = twoPointDef();
    d.nProduct = 2;
    CHECK_FALSE(why(d).isEmpty());
}

TEST_CASE("Q1-1 装配定义: 超限下限大于上限、PLC 开着没填通道、运动走 PLC 没填通道都拒绝") {
    AssemblyDef d = twoPointDef();
    d.limits.dMinX = 6.0;
    CHECK_FALSE(why(d).isEmpty());
    d = twoPointDef();
    d.plc.bEnabled = true;
    CHECK_FALSE(why(d).isEmpty());
    d = twoPointDef();
    d.motion.eKind = AsmMotionKind::Plc;
    CHECK_FALSE(why(d).isEmpty());
    d.motion.strChannel = QStringLiteral("PLC1");
    CHECK(why(d).isEmpty());
}

TEST_CASE("Q2a-T6 装配定义（Q1 M11）：PLC 基址上界——映射占的最后一个字（基址 + 47）不能超过 65535，运动输出、PLC 命令字两处各自点名") {
    AssemblyDef d = twoPointDef();
    d.motion.nBase = 65535 - (plcmap::kSpan - 1);   // 20261011 ZJH 最后一个字正好落在 65535：合法
    CHECK(why(d).isEmpty());
    d.motion.nBase += 1;                            // 20261011 ZJH 多一个字就越界
    CHECK(why(d).contains(QStringLiteral("运动输出")));
    d = twoPointDef();
    d.plc.nBase = 65535 - (plcmap::kSpan - 1);
    CHECK(why(d).isEmpty());
    d.plc.nBase += 1;
    CHECK(why(d).contains(QStringLiteral("PLC 命令字")));
    // 20261011 ZJH Q4-T3：四轴 UVW 多占扩展字（共 54 个字）——上界按 54 算，三轴 UVW 仍按 48
    AssemblyDef u = twoPointDef();
    u.stage.eKind = quartz::align::StageKind::Uvw;
    u.stage.uvw = quartz::align::uvwDefaultParam(quartz::align::UvwLayout::X1X2Y1Y2);
    u.platform.sign = quartz::align::AxisSign{1, 1, 1};
    u.motion.eKind = AsmMotionKind::Sim;            // 20261012 ZJH Q4 评审 A-10：UVW 要有运动输出（基址上界照样核）
    u.motion.nBase = 65535 - (plcmap::kSpan4 - 1);   // 20261011 ZJH 最后一个扩展字正好落在 65535：合法
    CHECK(why(u).isEmpty());
    u.motion.nBase += 1;
    CHECK(why(u).contains(QStringLiteral("54")));
    u.motion.nBase = 100;
    u.plc.nBase = 65535 - (plcmap::kSpan4 - 1) + 1;
    CHECK(why(u).contains(QStringLiteral("PLC 命令字")));
    u.stage.uvw = quartz::align::uvwDefaultParam(quartz::align::UvwLayout::X1X2Y);   // 20261011 ZJH 三轴：按 48
    u.plc.nBase = 65535 - (plcmap::kSpan - 1);
    CHECK(why(u).isEmpty());
}

TEST_CASE("Q2a-T9 装配定义：卡槽表往返——名字、阶段、位置、工具类型、挂法逐字带回；没有卡槽时不写 slots 键（老方案存一次不多一个键）") {
    AssemblyDef d0;   // 20261011 ZJH 空对象读：没有卡槽
    QString strErr;
    REQUIRE(AssemblyDef::fromJson(QJsonObject(), &d0, &strErr));
    CHECK(d0.vecSlots.isEmpty());
    CHECK_FALSE(d0.toJson().contains(QStringLiteral("slots")));
    const QJsonObject o = obj(R"({"slots": [
        {"name": "读码", "stage": 1, "position": "位置3", "toolType": "DataCode", "mode": "affect"},
        {"name": "缺陷", "stage": 4, "position": "位置4", "toolType": "Blob", "mode": "record"}]})");
    AssemblyDef d;
    REQUIRE_MESSAGE(AssemblyDef::fromJson(o, &d, &strErr), strErr.toStdString());
    REQUIRE(d.vecSlots.size() == 2);   // 20261011 ZJH 先判长度再取值
    CHECK(d.vecSlots.at(0).strName == QStringLiteral("读码"));
    CHECK(d.vecSlots.at(0).nStage == 1);
    CHECK(d.vecSlots.at(0).strPosition == QStringLiteral("位置3"));
    CHECK(d.vecSlots.at(0).strToolType == QStringLiteral("DataCode"));
    CHECK(d.vecSlots.at(0).eMode == AsmSlotMode::Affect);
    CHECK(d.vecSlots.at(1).nStage == 4);
    CHECK(d.vecSlots.at(1).eMode == AsmSlotMode::Record);
    // 20261011 ZJH 缺「挂法」「阶段」时取缺省：只记录、阶段 1（只记录不改回复，缺省走不影响生产的那一边）
    AssemblyDef d1;
    REQUIRE(AssemblyDef::fromJson(obj(R"({"slots": [{"name": "A", "position": "位置3", "toolType": "Blob"}]})"), &d1, &strErr));
    REQUIRE(d1.vecSlots.size() == 1);
    CHECK(d1.vecSlots.at(0).nStage == 1);
    CHECK(d1.vecSlots.at(0).eMode == AsmSlotMode::Record);
    // 20261011 ZJH 存回去再读再存：两次字节相同
    const QJsonObject o2 = d.toJson();
    CHECK(o2.value(QStringLiteral("slots")).toArray().size() == 2);
    AssemblyDef d2;
    REQUIRE(AssemblyDef::fromJson(o2, &d2, &strErr));
    CHECK(bytesOf(d2.toJson()) == bytesOf(o2));
}

TEST_CASE("Q2a-T9 装配定义：读入时卡槽写法不对点名——slots 不是数组、某一项不是对象、挂法认不出、阶段不是整数") {
    AssemblyDef d;
    QString strErr;
    CHECK_FALSE(AssemblyDef::fromJson(obj(R"({"slots": {}})"), &d, &strErr));
    CHECK(strErr.contains(QStringLiteral("slots")));
    CHECK_FALSE(AssemblyDef::fromJson(obj(R"({"slots": [3]})"), &d, &strErr));
    CHECK(strErr.contains(QStringLiteral("slots[0]")));
    CHECK_FALSE(AssemblyDef::fromJson(obj(R"({"slots": [{"name": "A", "mode": "maybe"}]})"), &d, &strErr));
    CHECK(strErr.contains(QStringLiteral("maybe")));
    CHECK_FALSE(AssemblyDef::fromJson(obj(R"({"slots": [{"name": "A", "stage": "一"}]})"), &d, &strErr));
    CHECK(strErr.contains(QStringLiteral("slots[0].stage")));
}

TEST_CASE("Q2a-T9 装配定义：卡槽校验点名——阶段只收 1 / 4、位置要在表里、要选工具、名字非空不重复、不能与位置工位里的固定节点重名") {
    CHECK(why(slottedDef()).isEmpty());   // 20261011 ZJH 合法
    AssemblyDef d = slottedDef();
    d.vecSlots[0].nStage = 2;             // 20261011 ZJH 阶段 2 是主干的核心装配引导，不能挂卡槽
    CHECK(why(d).contains(QStringLiteral("读码")));
    d = slottedDef();
    d.vecSlots[1].strPosition = QStringLiteral("位置9");   // 20261011 ZJH 位置表里没有
    CHECK(why(d).contains(QStringLiteral("位置9")));
    CHECK(why(d).contains(QStringLiteral("缺陷")));
    d = slottedDef();
    d.vecSlots[0].strToolType.clear();    // 20261011 ZJH 没选工具
    CHECK(why(d).contains(QStringLiteral("读码")));
    d = slottedDef();
    d.vecSlots[1].strName = QStringLiteral("读码");   // 20261011 ZJH 重名
    CHECK(why(d).contains(QStringLiteral("读码")));
    d = slottedDef();
    d.vecSlots[0].strName = QStringLiteral("  ");     // 20261011 ZJH 空名
    CHECK_FALSE(why(d).isEmpty());
    // 20261011 ZJH 评审 I5：贴后质检（阶段 4）只在复检时跑，复检只拍对象位置——挂在目标位置上永远不跑，校验就拒并点名
    d = slottedDef();
    d.vecSlots[1].strPosition = QStringLiteral("位置2");   // 20261011 ZJH 位置2 是目标
    CHECK(why(d).contains(QStringLiteral("缺陷")));
    CHECK(why(d).contains(QStringLiteral("位置2")));
    d = slottedDef();
    d.vecSlots[0].strPosition = QStringLiteral("位置1");   // 20261011 ZJH 阶段 1 挂目标位置可以（拍目标时跑）
    CHECK(why(d).isEmpty());
    // 20261011 ZJH 卡槽名就是挂载处的节点名：与位置工位的固定节点（图像源、定位节点、拍照阶段、两个阶段门）重名会顶掉它们
    for (const QString& strReserved : {QStringLiteral("Mark"), slotnode::kImage, slotnode::kShotPhase, slotnode::kGateIncoming, slotnode::kGateRecheck}) {
        INFO("保留名：", strReserved.toStdString());
        d = slottedDef();
        d.vecSlots[0].strName = strReserved;
        CHECK(why(d).contains(strReserved));
    }
}

TEST_CASE("Q1-1 装配定义: 工位 extra 里有 assembly 段才是装配工位；存进去再取出来逐字相同") {
    quartz::vision::StationDef st;   // 20261010 ZJH 普通工位
    st.strName = QStringLiteral("装配1");
    CHECK_FALSE(quartz::vision::isAssemblyStation(st));
    AssemblyDef dOut;
    QString strErr;
    CHECK_FALSE(assemblyDefOf(st, &dOut, &strErr));   // 20261010 ZJH 没有段：取不出
    const AssemblyDef d = twoPointDef();
    storeAssemblyDef(&st, d);
    CHECK(quartz::vision::isAssemblyStation(st));
    REQUIRE(assemblyDefOf(st, &dOut, &strErr));
    CHECK(bytesOf(dOut.toJson()) == bytesOf(d.toJson()));
    // 20261010 ZJH 工位整体往返：assembly 段躺在 extra 里原样回来
    quartz::vision::StationDef st2;
    REQUIRE(st2.fromJson(st.toJson(), &strErr));
    CHECK(quartz::vision::isAssemblyStation(st2));
}

TEST_CASE("Q1-1 装配定义: 动作整数只认 1–8（20261011 ZJH Q2a-T5 加 6 标定；20261013 ZJH Q9c-T3 加 7 拾取示教、8 拾取），文字齐全") {
    AsmAction e = AsmAction::None;
    CHECK(actionFromInt(5, &e));
    CHECK(e == AsmAction::Full);
    CHECK(actionFromInt(6, &e));
    CHECK(e == AsmAction::Calibrate);
    CHECK(actionFromInt(8, &e));
    CHECK(e == AsmAction::Pick);
    CHECK_FALSE(actionFromInt(0, &e));
    CHECK_FALSE(actionFromInt(9, &e));   // 20261013 ZJH Q9c-T3 9 才越界
    for (int n = 1; n <= kAsmMaxAction; ++n) {
        REQUIRE(actionFromInt(n, &e));
        CHECK_FALSE(actionText(e).isEmpty());
    }
    CHECK_FALSE(errText(AsmErr::Busy).isEmpty());
    CHECK(errText(AsmErr::CalibFailed) != QString::number(14));   // 20261011 ZJH 错误码 14 有文字
    CHECK_FALSE(sourceText(AsmSource::Plc).isEmpty());
}

TEST_CASE("Q2e-T1 装配定义：可选工段缺省不写 sections（老方案往返逐字节）；关掉时只写关掉的键、读回一致；写法不对点名") {
    AssemblyDef d;
    CHECK_FALSE(d.toJson().contains(QStringLiteral("sections")));   // 20261011 ZJH 缺省：不写
    d.sections.bLoop = false;
    const QJsonObject o = d.toJson();
    REQUIRE(o.value(QStringLiteral("sections")).isObject());
    const QJsonObject oSec = o.value(QStringLiteral("sections")).toObject();
    CHECK(oSec.keys() == QStringList{QStringLiteral("loop")});      // 20261011 ZJH 只写关掉的
    CHECK(oSec.value(QStringLiteral("loop")).toBool(true) == false);
    AssemblyDef back;
    QString strErr;
    REQUIRE_MESSAGE(AssemblyDef::fromJson(o, &back, &strErr), strErr.toStdString());
    CHECK_FALSE(back.sections.bLoop);
    CHECK(back.sections.bRecheck);
    CHECK(back.toJson() == o);                                      // 20261011 ZJH 往返一致
    CHECK_FALSE(back.extra.contains(QStringLiteral("sections")));   // 20261011 ZJH 认识的键不进 extra
    QJsonObject bad = o;
    bad.insert(QStringLiteral("sections"), 5);
    CHECK_FALSE(AssemblyDef::fromJson(bad, &back, &strErr));
    CHECK(strErr.contains(QStringLiteral("sections")));
    QJsonObject bad2 = o;
    bad2.insert(QStringLiteral("sections"), QJsonObject{{QStringLiteral("recheck"), QStringLiteral("否")}});
    CHECK_FALSE(AssemblyDef::fromJson(bad2, &back, &strErr));
    CHECK(strErr.contains(QStringLiteral("sections.recheck")));
}

// ============================================================================
// 20261011 ZJH Q4-T2 运控平台构型：工位定义收 UVW / θXY（设计 docs/superpowers/specs/2026-10-11-quartz-q4-platform-kin-design.md §2.1）
// ============================================================================

TEST_CASE("Q4-T2 装配定义：UVW 往返——构型、滑块、各轴连接点与 σ、允许转角、四轴门限逐字带回；读入后逻辑平台 XYD、轴向 +1、直接驱动") {
    const QJsonObject o = obj(R"({"platform": {"type": "UVW", "layout": "X1X2Y1Y2", "slider": "moving",
        "axes": [{"x": 60.5, "y": -50, "sigma": 1}, {"x": -60.5, "y": 50, "sigma": -1}, {"x": 50, "y": 60.5, "sigma": 1}, {"x": -50, "y": -60.5, "sigma": 1}],
        "maxDeg": 5, "agreeMm": 0.02}})");
    AssemblyDef d;
    QString strErr;
    REQUIRE(AssemblyDef::fromJson(o, &d, &strErr));
    CHECK(d.stage.eKind == quartz::align::StageKind::Uvw);
    CHECK(d.stage.uvw.eLayout == quartz::align::UvwLayout::X1X2Y1Y2);
    CHECK(d.stage.uvw.eSlider == quartz::align::UvwSlider::Moving);
    CHECK(d.stage.uvw.arrAxis[0].vLink.dX == 60.5);
    CHECK(d.stage.uvw.arrAxis[1].nSigma == -1);
    CHECK(d.stage.uvw.arrAxis[3].vLink.dY == -60.5);
    CHECK(d.stage.uvw.dMaxDeg == 5.0);
    CHECK(d.stage.uvw.dAgreeMm == 0.02);
    // 20261011 ZJH 逻辑平台：XYD、轴向全 +1、直接驱动（物理方向全在 σ 里，裁定 Q4-R2）
    CHECK(d.platform.eType == quartz::align::PlatformType::XYD);
    CHECK(d.platform.sign.nX == 1);
    CHECK(d.platform.sign.nY == 1);
    CHECK(d.platform.sign.nD == 1);
    CHECK(d.platform.eDDrive == quartz::align::DDriveType::Direct);
    // 20261011 ZJH 存回去：平台段只有 UVW 的键（不写 signX/Y/D），再读再存逐字节相同
    const QJsonObject o2 = d.toJson();
    const QJsonObject oPlat = o2.value(QStringLiteral("platform")).toObject();
    CHECK(oPlat.value(QStringLiteral("type")).toString() == QStringLiteral("UVW"));
    CHECK(oPlat.value(QStringLiteral("layout")).toString() == QStringLiteral("X1X2Y1Y2"));
    CHECK(oPlat.value(QStringLiteral("slider")).toString() == QStringLiteral("moving"));
    CHECK_FALSE(oPlat.contains(QStringLiteral("signX")));
    REQUIRE(oPlat.value(QStringLiteral("axes")).toArray().size() == 4);
    AssemblyDef d2;
    REQUIRE(AssemblyDef::fromJson(o2, &d2, &strErr));
    CHECK(bytesOf(d2.toJson()) == bytesOf(o2));
    // 20261011 ZJH 缺省：只写 type 时取 X1X2Y 固定滑块、BV 缺省连接点、允许转角 10°、四轴门限 0.05
    AssemblyDef d3;
    REQUIRE(AssemblyDef::fromJson(obj(R"({"platform": {"type": "UVW"}})"), &d3, &strErr));
    CHECK(d3.stage.uvw.eLayout == quartz::align::UvwLayout::X1X2Y);
    CHECK(d3.stage.uvw.eSlider == quartz::align::UvwSlider::Fixed);
    CHECK(d3.stage.uvw.arrAxis[2].vLink.dX == -57.0);
    CHECK(d3.stage.uvw.dMaxDeg == 10.0);
    // 20261011 ZJH 构型给了、连接点没给：取那个构型的 BV 缺省连接点
    AssemblyDef d5;
    REQUIRE(AssemblyDef::fromJson(obj(R"({"platform": {"type": "UVW", "layout": "XY1Y2"}})"), &d5, &strErr));
    CHECK(d5.stage.uvw.arrAxis[0].vLink.dX == 70.0);
    CHECK(d5.stage.uvw.arrAxis[1].vLink.dX == -78.5);
    // 20261011 ZJH 合法的两点四位置 + UVW：校验通过
    AssemblyDef d4 = twoPointDef();
    d4.stage = d.stage;
    d4.platform = d.platform;
    d4.motion.eKind = AsmMotionKind::Sim;   // 20261012 ZJH Q4 评审 A-10：UVW 要有运动输出
    CHECK(why(d4).isEmpty());
}

TEST_CASE("Q4-T2 装配定义：θXY 往返——物理轴向读进 stage、逻辑轴向 +1；XYθ 平台段写回只有 type 与三个轴向（老文件逐字节）") {
    AssemblyDef d;
    QString strErr;
    REQUIRE(AssemblyDef::fromJson(obj(R"({"platform": {"type": "DXY", "signX": 1, "signY": -1, "signD": 1}})"), &d, &strErr));
    CHECK(d.stage.eKind == quartz::align::StageKind::Dxy);
    CHECK(d.stage.dxySign.nX == 1);
    CHECK(d.stage.dxySign.nY == -1);
    CHECK(d.stage.dxySign.nD == 1);
    CHECK(d.platform.sign.nY == 1);   // 20261011 ZJH 逻辑轴向 +1
    CHECK(d.platform.sign.nD == 1);
    const QJsonObject oPlat = d.toJson().value(QStringLiteral("platform")).toObject();
    CHECK(oPlat.value(QStringLiteral("type")).toString() == QStringLiteral("DXY"));
    CHECK(oPlat.value(QStringLiteral("signY")).toInt() == -1);
    CHECK(oPlat.value(QStringLiteral("signD")).toInt() == 1);
    CHECK(oPlat.size() == 4);
    // 20261011 ZJH XYθ：stage 是 XYθ，平台段照旧四个键
    AssemblyDef x;
    REQUIRE(AssemblyDef::fromJson(obj(R"({"platform": {"type": "XYD", "signX": -1, "signY": -1, "signD": 1}})"), &x, &strErr));
    CHECK(x.stage.eKind == quartz::align::StageKind::Xyd);
    CHECK(x.platform.sign.nX == -1);
    const QJsonObject oX = x.toJson().value(QStringLiteral("platform")).toObject();
    CHECK(oX.size() == 4);
    CHECK(bytesOf(oX) == bytesOf(obj(R"({"type": "XYD", "signX": -1, "signY": -1, "signD": 1})")));
}

TEST_CASE("Q4-T2 装配定义：UVW 写法不对点名——构型 / 滑块认不出、axes 不是数组、个数与构型不符、某项不是对象、sigma 不是整数") {
    AssemblyDef d;
    QString strErr;
    CHECK_FALSE(AssemblyDef::fromJson(obj(R"({"platform": {"type": "UVW", "layout": "XXYY"}})"), &d, &strErr));
    CHECK(strErr.contains(QStringLiteral("XXYY")));
    CHECK_FALSE(AssemblyDef::fromJson(obj(R"({"platform": {"type": "UVW", "slider": "rolling"}})"), &d, &strErr));
    CHECK(strErr.contains(QStringLiteral("rolling")));
    CHECK_FALSE(AssemblyDef::fromJson(obj(R"({"platform": {"type": "UVW", "axes": {}}})"), &d, &strErr));
    CHECK(strErr.contains(QStringLiteral("platform.axes")));
    CHECK_FALSE(AssemblyDef::fromJson(obj(R"({"platform": {"type": "UVW", "axes": [{"x": 1, "y": 2}, {"x": 3, "y": 4}]}})"), &d, &strErr));
    CHECK(strErr.contains(QStringLiteral("platform.axes")));
    CHECK(strErr.contains(QStringLiteral("3")));
    CHECK_FALSE(AssemblyDef::fromJson(obj(R"({"platform": {"type": "UVW", "axes": [1, 2, 3]}})"), &d, &strErr));
    CHECK(strErr.contains(QStringLiteral("platform.axes")));
    CHECK_FALSE(AssemblyDef::fromJson(obj(R"({"platform": {"type": "UVW", "axes": [{"x": 1, "y": 2, "sigma": "neg"}, {"x": 3, "y": 4}, {"x": 5, "y": 6}]}})"), &d, &strErr));
    CHECK(strErr.contains(QStringLiteral("sigma")));
}

TEST_CASE("Q4-T2 装配定义：UVW / θXY 校验点名——σ 非 ±1 点名轴、允许转角越界、正解不唯一点名轴、逻辑轴向不是 +1、直线驱动、θXY 轴向") {
    AssemblyDef d = twoPointDef();   // 20261011 ZJH 合法位置表
    d.stage.eKind = quartz::align::StageKind::Uvw;
    d.stage.uvw = quartz::align::uvwDefaultParam(quartz::align::UvwLayout::X1X2Y);
    d.platform.sign = quartz::align::AxisSign{1, 1, 1};
    d.motion.eKind = AsmMotionKind::Sim;   // 20261012 ZJH Q4 评审 A-10：UVW 要有运动输出
    REQUIRE(why(d).isEmpty());
    AssemblyDef e = d;
    e.stage.uvw.arrAxis[1].nSigma = 0;   // 20261011 ZJH X2 的 σ
    CHECK(why(e).contains(QStringLiteral("X2")));
    e = d;
    e.stage.uvw.dMaxDeg = 50.0;          // 20261011 ZJH 允许转角 (0, 45]
    CHECK(why(e).contains(QStringLiteral("允许转角")));
    e = d;
    e.stage.uvw.arrAxis[0].vLink = quartz::align::Vec2{8.0, 61.0};   // 20261011 ZJH 转折点落进 ±10° 的几何（同 TestAlignStage）
    e.stage.uvw.arrAxis[1].vLink = quartz::align::Vec2{51.0, 58.0};
    CHECK(why(e).contains(QStringLiteral("X2")));
    CHECK(why(e).contains(QStringLiteral("不唯一")));
    e = d;
    e.platform.sign = quartz::align::AxisSign{};   // 20261011 ZJH 逻辑轴向 (1,−1,−1)：两层符号会叠错
    CHECK(why(e).contains(QStringLiteral("+1")));
    e = d;
    e.platform.eDDrive = quartz::align::DDriveType::Line;   // 20261011 ZJH 直线驱动只对 XYθ 有意义
    CHECK(why(e).contains(QStringLiteral("直线驱动")));
    AssemblyDef t = twoPointDef();
    t.stage.eKind = quartz::align::StageKind::Dxy;
    t.platform.sign = quartz::align::AxisSign{1, 1, 1};
    t.motion.eKind = AsmMotionKind::Sim;   // 20261012 ZJH Q4 评审 A-10：θXY 要有运动输出
    REQUIRE(why(t).isEmpty());
    t.stage.dxySign.nY = 0;              // 20261011 ZJH θXY 轴向只收 ±1
    CHECK(why(t).contains(QStringLiteral("Y 轴")));
}

// ============================================================================
// 20261012 ZJH Q4 整分支评审修正（A-10）
// ============================================================================

TEST_CASE("Q4R-A10 装配定义：UVW / θXY 工位要有运动输出（仿真或 PLC）——没有运动输出时拍照轴位按 0 算，非线性平台的实轴目标只在虚拟零位拍照时才对；XYθ 照旧可以没有") {
    AssemblyDef d = twoPointDef();   // 20261012 ZJH 合法位置表
    d.stage.eKind = quartz::align::StageKind::Uvw;
    d.stage.uvw = quartz::align::uvwDefaultParam(quartz::align::UvwLayout::X1X2Y);
    d.platform.sign = quartz::align::AxisSign{1, 1, 1};
    d.motion.eKind = AsmMotionKind::Sim;
    REQUIRE(why(d).isEmpty());
    d.motion.eKind = AsmMotionKind::None;
    CHECK(why(d).contains(QStringLiteral("运动输出")));
    d.stage.eKind = quartz::align::StageKind::Dxy;
    d.stage.dxySign = quartz::align::AxisSign{1, 1, 1};
    CHECK(why(d).contains(QStringLiteral("运动输出")));
    d.stage.eKind = quartz::align::StageKind::Xyd;
    CHECK(why(d).isEmpty());
}

// ============================================================================
// 20261012 ZJH Q9a-T1 机械手平台（设计 docs/superpowers/specs/2026-10-12-quartz-q9a-robot-stage-design.md §1.2）
// ============================================================================

TEST_CASE("Q9a-T1 assembly def: ROBOT platform round trip; signs, base and range go into stage.robot, the logical sign is +1; missing keys take defaults; wrong types and unknown types are named") {
    AssemblyDef d;
    QString strErr;
    REQUIRE(AssemblyDef::fromJson(obj(R"({"platform": {"type": "ROBOT", "signX": -1, "signY": 1, "signD": -1, "baseX": 12.5, "baseY": -40, "rMin": 150, "rMax": 750}})"), &d, &strErr));
    CHECK(d.stage.eKind == quartz::align::StageKind::Robot);
    CHECK(d.stage.robot.sign.nX == -1);
    CHECK(d.stage.robot.sign.nY == 1);
    CHECK(d.stage.robot.sign.nD == -1);
    CHECK(d.stage.robot.vBase.dX == 12.5);
    CHECK(d.stage.robot.vBase.dY == -40.0);
    CHECK(d.stage.robot.dRMin == 150.0);
    CHECK(d.stage.robot.dRMax == 750.0);
    CHECK(d.platform.sign.nX == 1);   // 20261012 ZJH 逻辑轴向 +1（物理方向在机械手参数里）
    CHECK(d.platform.sign.nY == 1);
    CHECK(d.platform.sign.nD == 1);
    const QJsonObject oPlat = d.toJson().value(QStringLiteral("platform")).toObject();
    CHECK(bytesOf(oPlat) == bytesOf(obj(R"({"type": "ROBOT", "signX": -1, "signY": 1, "signD": -1, "baseX": 12.5, "baseY": -40, "rMin": 150, "rMax": 750})")));
    // 20261012 ZJH 缺键取缺省：轴向 (+1, −1, −1)、基座在控制器原点、工作范围 0–600 mm
    AssemblyDef e;
    REQUIRE(AssemblyDef::fromJson(obj(R"({"platform": {"type": "ROBOT"}})"), &e, &strErr));
    CHECK(e.stage.robot.sign.nX == 1);
    CHECK(e.stage.robot.sign.nY == -1);
    CHECK(e.stage.robot.sign.nD == -1);
    CHECK(e.stage.robot.vBase.dX == 0.0);
    CHECK(e.stage.robot.dRMin == 0.0);
    CHECK(e.stage.robot.dRMax == 600.0);
    CHECK(e.platform.sign.nY == 1);
    // 20261012 ZJH 写法不对点名完整路径；平台类型认不出时列出认得的
    CHECK_FALSE(AssemblyDef::fromJson(obj(R"({"platform": {"type": "ROBOT", "rMax": "big"}})"), &e, &strErr));
    CHECK(strErr.contains(QStringLiteral("platform.rMax")));
    CHECK_FALSE(AssemblyDef::fromJson(obj(R"({"platform": {"type": "ROBOT", "signY": 0.5}})"), &e, &strErr));
    CHECK(strErr.contains(QStringLiteral("platform.signY")));
    CHECK_FALSE(AssemblyDef::fromJson(obj(R"({"platform": {"type": "SCARA"}})"), &e, &strErr));
    CHECK(strErr.contains(QStringLiteral("ROBOT")));
}

TEST_CASE("Q9a-T1 assembly def: robot platform validation — needs a motion output, logical sign must be +1, direct drive only; signs, base and range named") {
    AssemblyDef d = twoPointDef();   // 20261012 ZJH 合法位置表
    d.stage.eKind = quartz::align::StageKind::Robot;
    d.platform.sign = quartz::align::AxisSign{1, 1, 1};
    d.motion.eKind = AsmMotionKind::Sim;
    REQUIRE(why(d).isEmpty());
    AssemblyDef e = d;
    e.motion.eKind = AsmMotionKind::None;   // 20261012 ZJH 没有运动输出
    CHECK(why(e).contains(QStringLiteral("运动输出")));
    CHECK(why(e).contains(QStringLiteral("机械手")));
    e = d;
    e.platform.sign = quartz::align::AxisSign{};   // 20261012 ZJH 逻辑轴向 (1,−1,−1)：两层符号会叠错
    CHECK(why(e).contains(QStringLiteral("+1")));
    e = d;
    e.platform.eDDrive = quartz::align::DDriveType::Line;   // 20261012 ZJH 直线驱动只对 XYθ 有意义
    CHECK(why(e).contains(QStringLiteral("直线驱动")));
    e = d;
    e.stage.robot.sign.nY = 0;   // 20261012 ZJH 控制器 Y 的方向
    CHECK(why(e).contains(QStringLiteral("机械手 Y 轴")));
    e = d;
    e.stage.robot.sign.nD = 3;   // 20261012 ZJH 控制器 Rz 的方向
    CHECK(why(e).contains(QStringLiteral("Rz")));
    e = d;
    e.stage.robot.dRMin = 700.0;   // 20261012 ZJH 内半径大于外半径
    CHECK(why(e).contains(QStringLiteral("工作范围")));
    CHECK(why(e).contains(QStringLiteral("700")));
    e = d;
    e.stage.robot.vBase.dX = 1e6;   // 20261012 ZJH 基座超出
    CHECK(why(e).contains(QStringLiteral("基座")));
}

// ============================================================================
// 20261012 ZJH Q9a-T2 机械手运动输出（设计 docs/superpowers/specs/2026-10-12-quartz-q9a-robot-stage-design.md §1.2、§1.4）
// ============================================================================

TEST_CASE("Q9a-T2 assembly def: robot motion round trip — kind robot, text channel, every protocol key; other kinds write no robot key; wrong types named with the full path") {
    AssemblyDef d;
    QString strErr;
    REQUIRE(AssemblyDef::fromJson(obj(R"({"platform": {"type": "ROBOT"},
        "motion": {"kind": "robot", "channel": "arm", "timeoutMs": 15000,
                   "robot": {"move": "P {x} {y} {z} {rz}", "ack": "ACK", "error": "NG", "done": "FIN", "getPos": "WHERE", "pos": "AT",
                             "posFields": "x,y,z,rz", "waitDone": false, "z": 35, "rx": 0, "ry": 0, "decimals": 2,
                             "inPosMm": 0.02, "inPosDeg": 0.05, "ackTimeoutMs": 800, "pollMs": 40}}})"), &d, &strErr));
    CHECK(d.motion.eKind == AsmMotionKind::Robot);
    CHECK(d.motion.strChannel == QStringLiteral("arm"));
    CHECK(d.motion.robot.strMove == QStringLiteral("P {x} {y} {z} {rz}"));
    CHECK(d.motion.robot.strDone == QStringLiteral("FIN"));
    CHECK(d.motion.robot.strPosFields == QStringLiteral("x,y,z,rz"));
    CHECK_FALSE(d.motion.robot.bWaitDone);
    CHECK(d.motion.robot.dZ == 35.0);
    CHECK(d.motion.robot.nDecimals == 2);
    CHECK(d.motion.robot.nAckTimeoutMs == 800);
    CHECK(d.motion.robot.nPollMs == 40);
    const QJsonObject oMotion = d.toJson().value(QStringLiteral("motion")).toObject();
    CHECK(oMotion.value(QStringLiteral("kind")).toString() == QStringLiteral("robot"));
    const QJsonObject oRobot = oMotion.value(QStringLiteral("robot")).toObject();
    CHECK(oRobot.size() == 16);   // 20261012 ZJH 全写，现场照着改
    CHECK(oRobot.value(QStringLiteral("getPos")).toString() == QStringLiteral("WHERE"));
    CHECK(oRobot.value(QStringLiteral("inPosDeg")).toDouble() == 0.05);
    AssemblyDef back;   // 20261012 ZJH 读回来逐字段一样
    REQUIRE(AssemblyDef::fromJson(d.toJson(), &back, &strErr));
    CHECK(back.motion.robot == d.motion.robot);
    // 20261012 ZJH 别的种类不写 robot 键（老方案存一次逐字节不变）
    AssemblyDef s;
    REQUIRE(AssemblyDef::fromJson(obj(R"({"motion": {"kind": "sim"}})"), &s, &strErr));
    CHECK_FALSE(s.toJson().value(QStringLiteral("motion")).toObject().contains(QStringLiteral("robot")));
    // 20261012 ZJH 写法不对点名完整路径；种类认不出时列出认得的
    CHECK_FALSE(AssemblyDef::fromJson(obj(R"({"motion": {"kind": "robot", "robot": {"waitDone": "yes"}}})"), &s, &strErr));
    CHECK(strErr.contains(QStringLiteral("motion.robot.waitDone")));
    CHECK_FALSE(AssemblyDef::fromJson(obj(R"({"motion": {"kind": "arm"}})"), &s, &strErr));
    CHECK(strErr.contains(QStringLiteral("robot")));
}

TEST_CASE("Q9a-T2 assembly def: robot motion validation — needs a text channel, a robot stage and a valid protocol; the protocol problem is named") {
    AssemblyDef d = twoPointDef();   // 20261012 ZJH 合法位置表
    d.stage.eKind = quartz::align::StageKind::Robot;
    d.platform.sign = quartz::align::AxisSign{1, 1, 1};
    d.motion.eKind = AsmMotionKind::Robot;
    d.motion.strChannel = QStringLiteral("arm");
    REQUIRE(why(d).isEmpty());
    AssemblyDef e = d;
    e.motion.strChannel = QStringLiteral(" ");   // 20261012 ZJH 没填通道
    CHECK(why(e).contains(QStringLiteral("文本通道")));
    e = d;
    e.stage.eKind = quartz::align::StageKind::Xyd;   // 20261012 ZJH XYθ 平台配机械手运动输出
    e.platform.sign = quartz::align::AxisSign{};
    CHECK(why(e).contains(QStringLiteral("运控平台要是机械手")));
    CHECK(why(e).contains(QStringLiteral("XYθ")));
    e = d;
    e.motion.robot.strMove = QStringLiteral("MOVE {x},{y}");   // 20261012 ZJH 协议坏了
    CHECK(why(e).contains(QStringLiteral("{rz}")));
    // 20261012 ZJH 机械手平台没有运动输出：说法里列出三种（20261014 ZJH Q11a-T4 加周期交换，四种；Q11b-T3 加运动插件，五种）
    e = d;
    e.motion.eKind = AsmMotionKind::None;
    CHECK(why(e).contains(QStringLiteral("仿真、PLC、机械手、周期交换或运动插件")));   // 20261014 ZJH Q11b 评审 B 变异 #11：整句核，删掉一项照得出
}

// 20261012 ZJH Q9a-T4 机器人请求（方案 robotReq 段）
TEST_CASE("Q9a-T4 assembly def: robotReq is written only when enabled and round-trips; it needs a text channel, may not share the robot motion channel, and its templates are checked; wrong types are named") {
    AssemblyDef d = twoPointDef();   // 20261012 ZJH 合法位置表
    CHECK_FALSE(d.toJson().contains(QStringLiteral("robotReq")));   // 20261012 ZJH 关着不写
    d.robotReq.bEnabled = true;
    d.robotReq.strChannel = QStringLiteral("arm2");
    d.robotReq.strRequest = QStringLiteral("ASK");
    d.robotReq.strOk = QStringLiteral("OK {cmd} {part}");
    d.robotReq.nDecimals = 2;
    REQUIRE(why(d).isEmpty());
    const QJsonObject o = d.toJson();
    REQUIRE(o.contains(QStringLiteral("robotReq")));
    CHECK(o.value(QStringLiteral("robotReq")).toObject().size() == 6);   // 20261012 ZJH 开着就全写
    {
        AssemblyDef r;   // 20261012 ZJH 读回开着的 → 关掉 → 存：robotReq 键不能从别处（extra）原样写回，否则下次读又开了
        QString strReadErr;
        REQUIRE(AssemblyDef::fromJson(o, &r, &strReadErr));
        CHECK_FALSE(r.extra.contains(QStringLiteral("robotReq")));
        r.robotReq.bEnabled = false;
        CHECK_FALSE(r.toJson().contains(QStringLiteral("robotReq")));
    }
    AssemblyDef back;
    QString strErr;
    REQUIRE(AssemblyDef::fromJson(o, &back, &strErr));
    CHECK(back.robotReq == d.robotReq);
    AssemblyDef e = d;   // 20261012 ZJH 没选通道
    e.robotReq.strChannel = QStringLiteral(" ");
    CHECK(why(e).contains(QStringLiteral("文本通道")));
    AssemblyDef s = d;   // 20261012 ZJH 与机械手运动输出同一条（裁定 Q9a-R5）
    s.stage.eKind = quartz::align::StageKind::Robot;
    s.platform.sign = quartz::align::AxisSign{1, 1, 1};
    s.motion.eKind = AsmMotionKind::Robot;
    s.motion.strChannel = QStringLiteral("arm2");
    CHECK(why(s).contains(QStringLiteral("arm2")));
    CHECK(why(s).contains(QStringLiteral("同一条")));
    s.motion.strChannel = QStringLiteral("arm1");
    CHECK(why(s).isEmpty());
    AssemblyDef t = d;   // 20261012 ZJH 模板占位
    t.robotReq.strNg = QStringLiteral("NG {x}");
    CHECK(why(t).contains(QStringLiteral("{x}")));
    QJsonObject bad = o;   // 20261012 ZJH 类型不对点名完整路径
    bad.insert(QStringLiteral("robotReq"), QJsonObject{{QStringLiteral("enabled"), QStringLiteral("yes")}});
    CHECK_FALSE(AssemblyDef::fromJson(bad, &back, &strErr));
    CHECK(strErr.contains(QStringLiteral("robotReq.enabled")));
    bad.insert(QStringLiteral("robotReq"), 5);
    CHECK_FALSE(AssemblyDef::fromJson(bad, &back, &strErr));
    CHECK(strErr.contains(QStringLiteral("robotReq")));
}

// 20261012 ZJH Q9a 整分支评审修正（第 1 批）：机械手等到位时限、两种外部触发不能同时开、同一条通道的说法、「运控平台（构型）」句式
TEST_CASE("Q9a review assembly def: a robot motion's arrival timeout must exceed the ack timeout by 500 ms; PLC command word and robot request may not both be on; the same-channel text says how to fix it") {
    AssemblyDef d = twoPointDef();   // 20261012 ZJH 合法位置表
    d.stage.eKind = quartz::align::StageKind::Robot;
    d.platform.sign = quartz::align::AxisSign{1, 1, 1};
    d.motion.eKind = AsmMotionKind::Robot;
    d.motion.strChannel = QStringLiteral("arm1");
    d.motion.robot.nAckTimeoutMs = 1000;
    d.motion.nTimeoutMs = 1500;
    CHECK(why(d).isEmpty());   // 20261012 ZJH 正好多 500 ms：合法（A-M8）
    d.motion.nTimeoutMs = 1499;
    CHECK(why(d).contains(QStringLiteral("1499")));
    CHECK(why(d).contains(QStringLiteral("1000")));
    CHECK(why(d).contains(QStringLiteral("应答之后")));
    d.motion.nTimeoutMs = 10000;
    AssemblyDef p = d;   // 20261012 ZJH 运动输出不走机械手时不核（PLC 照旧只要 > 0）
    p.motion.eKind = AsmMotionKind::Plc;
    p.motion.strChannel = QStringLiteral("PLC1");
    p.motion.nTimeoutMs = 200;
    CHECK(why(p).isEmpty());
    // 20261012 ZJH B-M2：两种外部触发不能同时开
    AssemblyDef t = d;
    t.robotReq.bEnabled = true;
    t.robotReq.strChannel = QStringLiteral("arm2");
    REQUIRE(why(t).isEmpty());
    t.plc.bEnabled = true;
    t.plc.strChannel = QStringLiteral("PLC1");
    CHECK(why(t).contains(QStringLiteral("不能同时开")));
    t.robotReq.bEnabled = false;   // 20261012 ZJH 只开 PLC：合法
    CHECK(why(t).isEmpty());
    // 20261012 ZJH B-M7：同一条通道说清机理与改法
    AssemblyDef s = d;
    s.robotReq.bEnabled = true;
    s.robotReq.strChannel = QStringLiteral("arm1");
    CHECK(why(s).contains(QStringLiteral("再配一条文本通道")));
    CHECK(why(s).contains(QStringLiteral("请求监听取走")));
    // 20261012 ZJH B-M9：「运控平台（机械手）」句式
    AssemblyDef w = d;
    w.platform.sign = quartz::align::AxisSign{-1, 1, 1};
    CHECK(why(w).contains(QStringLiteral("运控平台（机械手）")));
}

// ============================================================================
// 20261012 ZJH Q9b-T2 标定点用途与标定基准位（设计 docs/superpowers/specs/2026-10-12-quartz-q9b-handeye-design.md §1.1、§1.2，计划 T2）
// ============================================================================

namespace {

// 20261012 ZJH 机械手装配常见的两台相机：上看拍夹爪上的零件（对象）、下看拍治具上的目标（只拍目标）+ 标定点（机械手带 Mark 进下看视野）
AssemblyDef upDownDef() {
    AssemblyDef d;   // 20261012 ZJH 缺省其余字段
    d.vecPositions = {pos(QStringLiteral("目标1"), QStringLiteral("下看"), AsmRole::Target, 1),
                      pos(QStringLiteral("对象1"), QStringLiteral("上看"), AsmRole::Object, 1),
                      pos(QStringLiteral("标定1"), QStringLiteral("下看"), AsmRole::Calib, 0)};
    return d;        // 20261012 ZJH 返回
}

}   // namespace

TEST_CASE("Q9b-T2 assembly def: calib role round trip — role calib, point defaults to 0, calibBase (x / y / d) written only when set and read back; unknown role names all three") {
    AssemblyDef d = upDownDef();
    d.vecPositions[2].bCalibBase = true;                                   // 20261012 ZJH 标定点设了基准位
    d.vecPositions[2].axisCalibBase = quartz::align::Axis3{12.5, -3.25, 1.5};
    CHECK(why(d).isEmpty());
    const QJsonObject o = d.toJson();
    const QJsonArray arr = o.value(QStringLiteral("positions")).toArray();
    REQUIRE(arr.size() == 3);
    const QJsonObject oCalib = arr.at(2).toObject();
    CHECK(oCalib.value(QStringLiteral("role")).toString() == QStringLiteral("calib"));
    CHECK(oCalib.value(QStringLiteral("point")).toInt() == 0);
    const QJsonObject oBase = oCalib.value(QStringLiteral("calibBase")).toObject();
    CHECK(oBase.value(QStringLiteral("x")).toDouble() == 12.5);
    CHECK(oBase.value(QStringLiteral("y")).toDouble() == -3.25);
    CHECK(oBase.value(QStringLiteral("d")).toDouble() == 1.5);
    CHECK_FALSE(arr.at(0).toObject().contains(QStringLiteral("calibBase")));   // 20261012 ZJH 没设不写（老方案往返逐字节）
    CHECK_FALSE(arr.at(1).toObject().contains(QStringLiteral("calibBase")));
    AssemblyDef back;
    QString strErr;
    REQUIRE(AssemblyDef::fromJson(o, &back, &strErr));
    REQUIRE(back.vecPositions.size() == 3);
    const AsmPosition& b = back.vecPositions.at(2);
    CHECK(b.eRole == AsmRole::Calib);
    CHECK(b.nPoint == 0);
    CHECK(b.bCalibBase);
    CHECK(b.axisCalibBase.dX == 12.5);
    CHECK(b.axisCalibBase.dY == -3.25);
    CHECK(b.axisCalibBase.dD == 1.5);
    CHECK_FALSE(back.vecPositions.at(0).bCalibBase);
    CHECK(bytesOf(back.toJson()) == bytesOf(o));   // 20261012 ZJH 存一次逐字不变
    // 20261012 ZJH 点号缺省：标定点没写 point 读成 0；目标 / 对象照旧 1
    AssemblyDef noPoint;
    REQUIRE(AssemblyDef::fromJson(obj(R"({"positions": [{"name": "C", "camera": "c", "role": "calib"}, {"name": "T", "camera": "c", "role": "target"}]})"), &noPoint, &strErr));
    CHECK(noPoint.vecPositions.at(0).nPoint == 0);
    CHECK(noPoint.vecPositions.at(1).nPoint == 1);
    // 20261012 ZJH 认不出的用途：报错里列出认得的三种
    AssemblyDef bad;
    CHECK_FALSE(AssemblyDef::fromJson(obj(R"({"positions": [{"name": "P", "camera": "C", "role": "side"}]})"), &bad, &strErr));
    CHECK(strErr.contains(QStringLiteral("side")));
    CHECK(strErr.contains(QStringLiteral("calib")));
    // 20261012 ZJH 基准位写法不对：点名键
    CHECK_FALSE(AssemblyDef::fromJson(obj(R"({"positions": [{"name": "C", "camera": "c", "role": "calib", "calibBase": [1, 2, 3]}]})"), &bad, &strErr));
    CHECK(strErr.contains(QStringLiteral("calibBase")));
    CHECK_FALSE(AssemblyDef::fromJson(obj(R"({"positions": [{"name": "C", "camera": "c", "role": "calib", "calibBase": {"x": "a"}}]})"), &bad, &strErr));
    CHECK(strErr.contains(QStringLiteral("calibBase.x")));
}

TEST_CASE("Q9b-T2 assembly def: calib role validation — point must be 0 (others 1-8), pairing skips it, at most one per camera, a calib-only camera is refused, slots may not hang on it, base must be finite") {
    CHECK(why(upDownDef()).isEmpty());   // 20261012 ZJH 上看对象、下看目标 + 标定点：合法
    CHECK(upDownDef().points() == QVector<int>{1});   // 20261012 ZJH 点号只收目标 / 对象
    // 20261012 ZJH 标定点点号不是 0：点名位置、说要填 0
    AssemblyDef d = upDownDef();
    d.vecPositions[2].nPoint = 1;
    QString strWhy = why(d);
    CHECK(strWhy.contains(QStringLiteral("标定1")));
    CHECK(strWhy.contains(QStringLiteral("0")));
    // 20261012 ZJH 目标 / 对象点号 0 照旧拒
    d = upDownDef();
    d.vecPositions[0].nPoint = 0;
    CHECK(why(d).contains(QStringLiteral("目标1")));
    // 20261012 ZJH 一台相机两个标定点：点名相机
    d = upDownDef();
    d.vecPositions.push_back(pos(QStringLiteral("标定2"), QStringLiteral("下看"), AsmRole::Calib, 0));
    strWhy = why(d);
    CHECK(strWhy.contains(QStringLiteral("下看")));
    CHECK(strWhy.contains(QStringLiteral("2")));
    // 20261012 ZJH 两台相机各一个标定点：可以
    d = upDownDef();
    d.vecPositions.push_back(pos(QStringLiteral("标定2"), QStringLiteral("上看"), AsmRole::Calib, 0));
    CHECK(why(d).isEmpty());
    // 20261012 ZJH 只有标定点的相机：点名相机
    d = upDownDef();
    d.vecPositions.push_back(pos(QStringLiteral("标定3"), QStringLiteral("侧看"), AsmRole::Calib, 0));
    strWhy = why(d);
    CHECK(strWhy.contains(QStringLiteral("侧看")));
    CHECK(strWhy.contains(QStringLiteral("标定点")));
    // 20261012 ZJH 卡槽挂在标定点上：点名卡槽与位置
    d = upDownDef();
    d.vecSlots = {slot(QStringLiteral("读码"), 1, QStringLiteral("标定1"), QStringLiteral("DataCode"), AsmSlotMode::Affect)};
    strWhy = why(d);
    CHECK(strWhy.contains(QStringLiteral("读码")));
    CHECK(strWhy.contains(QStringLiteral("标定1")));
    // 20261012 ZJH 基准位不是有限数：点名位置
    d = upDownDef();
    d.vecPositions[2].bCalibBase = true;
    d.vecPositions[2].axisCalibBase.dY = std::numeric_limits<double>::quiet_NaN();
    CHECK(why(d).contains(QStringLiteral("标定1")));
    d.vecPositions[2].bCalibBase = false;   // 20261012 ZJH 没设基准位时数值不看
    CHECK(why(d).isEmpty());
}

// ============================================================================
// 20261013 ZJH Q9c-T2 用途「料」、三种模板、拾取段开关（设计 docs/superpowers/specs/2026-10-13-quartz-q9c-pick-place-design.md §1–§2、裁定 Q9c-R1 / R2 / R13）
// ============================================================================

namespace {

// 20261013 ZJH 引导对位 + 拾取段：两点四位置 + 两个料 Mark（料的 Mark 序号 1 / 2 与目标 / 对象的点号 1 / 2 撞号也不相干）
AssemblyDef pickDef() {
    AssemblyDef d = twoPointDef();
    d.sections.bPick = true;
    d.vecPositions << pos(QStringLiteral("料1"), QStringLiteral("相机3"), AsmRole::Part, 1) << pos(QStringLiteral("料2"), QStringLiteral("相机3"), AsmRole::Part, 2);
    return d;
}

}   // namespace

TEST_CASE("Q9c-T2 part role: reads and writes \"part\", the point defaults to 1, an unknown role lists part among the four") {
    AssemblyDef d;
    QString strErr;
    const QJsonObject o = obj(R"({"positions": [{"name": "L", "camera": "c", "role": "part"}]})");
    REQUIRE(AssemblyDef::fromJson(o, &d, &strErr));
    REQUIRE(d.vecPositions.size() == 1);
    CHECK(d.vecPositions.at(0).eRole == AsmRole::Part);
    CHECK(d.vecPositions.at(0).nPoint == 1);
    const QJsonArray arr = d.toJson().value(QStringLiteral("positions")).toArray();
    REQUIRE(arr.size() == 1);
    CHECK(arr.at(0).toObject().value(QStringLiteral("role")).toString() == QStringLiteral("part"));
    AssemblyDef bad;
    CHECK_FALSE(AssemblyDef::fromJson(obj(R"({"positions": [{"name": "P", "camera": "C", "role": "tray"}]})"), &bad, &strErr));
    CHECK(strErr.contains(QStringLiteral("part")));
    CHECK(roleText(AsmRole::Part) == QStringLiteral("料"));
}

TEST_CASE("Q9c-T2 templates: guidePlace / place / pick validate, anything else is refused naming the three; which sections each one has") {
    AssemblyDef g = twoPointDef();   // 20261013 ZJH 引导对位
    CHECK(why(g).isEmpty());
    CHECK(g.hasCore());
    CHECK(g.hasLoop());
    CHECK(g.hasRecheck());
    CHECK_FALSE(g.hasPick());
    g.sections.bLoop = false;
    g.sections.bRecheck = false;
    CHECK_FALSE(g.hasLoop());
    CHECK_FALSE(g.hasRecheck());
    AssemblyDef pl = twoPointDef();   // 20261013 ZJH 贴装：闭环开着也不生成
    pl.strTemplate = kAsmTemplatePlace;
    CHECK(why(pl).isEmpty());
    CHECK(pl.hasCore());
    CHECK_FALSE(pl.hasLoop());
    CHECK(pl.hasRecheck());
    CHECK_FALSE(pl.hasPick());
    pl.sections.bPick = true;   // 20261013 ZJH 贴装 + 拾取
    CHECK(pl.hasPick());
    AssemblyDef pk;   // 20261013 ZJH 只拾取：拾取段恒在，没有核心 / 闭环 / 复检（sections 的开关不看）
    pk.strTemplate = kAsmTemplatePick;
    pk.vecPositions = {pos(QStringLiteral("料1"), QStringLiteral("相机1"), AsmRole::Part, 1)};
    CHECK(why(pk).isEmpty());
    CHECK_FALSE(pk.hasCore());
    CHECK_FALSE(pk.hasLoop());
    CHECK_FALSE(pk.hasRecheck());
    CHECK(pk.hasPick());
    AssemblyDef x = twoPointDef();
    x.strTemplate = QStringLiteral("glue");
    const QString strWhy = why(x);
    CHECK(strWhy.contains(QStringLiteral("glue")));
    CHECK(strWhy.contains(QStringLiteral("guidePlace")));
    CHECK(strWhy.contains(QStringLiteral("place")));
    CHECK(strWhy.contains(QStringLiteral("pick")));
}

TEST_CASE("Q9c-T2 sections.pick: written only when on, read back; an old plan without it stays byte-identical") {
    AssemblyDef d = pickDef();
    const QJsonObject o = d.toJson();
    CHECK(o.value(QStringLiteral("sections")).toObject().value(QStringLiteral("pick")).toBool());
    AssemblyDef back;
    QString strErr;
    REQUIRE(AssemblyDef::fromJson(o, &back, &strErr));
    CHECK(back.sections.bPick);
    CHECK(bytesOf(back.toJson()) == bytesOf(o));
    const QJsonObject oOld = twoPointDef().toJson();   // 20261013 ZJH 没开拾取：不写 sections
    CHECK_FALSE(oOld.contains(QStringLiteral("sections")));
    AssemblyDef badType;
    CHECK_FALSE(AssemblyDef::fromJson(obj(R"({"sections": {"pick": 1}})"), &badType, &strErr));
    CHECK(strErr.contains(QStringLiteral("sections.pick")));
}

TEST_CASE("Q9c-T2 part rules: parts need a pick section and the other way round; at most two; Mark numbers 1 then 2; pick-only has no target / object; guide / place need them") {
    CHECK(why(pickDef()).isEmpty());   // 20261013 ZJH 料的序号 1 / 2 与目标 / 对象的点 1 / 2 不相干
    AssemblyDef noSec = pickDef();     // 20261013 ZJH 有料没拾取段
    noSec.sections.bPick = false;
    QString strWhy = why(noSec);
    CHECK(strWhy.contains(QStringLiteral("料1")));
    CHECK(strWhy.contains(QStringLiteral("拾取")));
    AssemblyDef noPart = twoPointDef();   // 20261013 ZJH 有拾取段没料
    noPart.sections.bPick = true;
    CHECK(why(noPart).contains(QStringLiteral("料位置")));
    AssemblyDef three = pickDef();   // 20261013 ZJH 三个料
    three.vecPositions << pos(QStringLiteral("料3"), QStringLiteral("相机3"), AsmRole::Part, 2);
    CHECK(why(three).contains(QStringLiteral("至多 2 个")));
    AssemblyDef dup = pickDef();   // 20261013 ZJH 两个都是 1
    dup.vecPositions.last().nPoint = 1;
    strWhy = why(dup);
    CHECK(strWhy.contains(QStringLiteral("料1")));
    CHECK(strWhy.contains(QStringLiteral("料2")));
    AssemblyDef one2 = pickDef();   // 20261013 ZJH 只一个料、序号是 2
    one2.vecPositions.removeAt(4);
    strWhy = why(one2);
    CHECK(strWhy.contains(QStringLiteral("料2")));
    CHECK(strWhy.contains(QStringLiteral("序号要是 1")));
    AssemblyDef big = pickDef();   // 20261013 ZJH 序号越界
    big.vecPositions.last().nPoint = 3;
    CHECK(why(big).contains(QStringLiteral("只能 1 或 2")));
    AssemblyDef zero = pickDef();
    zero.vecPositions.last().nPoint = 0;
    CHECK(why(zero).contains(QStringLiteral("只能 1 或 2")));
    AssemblyDef pk;   // 20261013 ZJH 只拾取却有目标
    pk.strTemplate = kAsmTemplatePick;
    pk.vecPositions = {pos(QStringLiteral("料1"), QStringLiteral("相机1"), AsmRole::Part, 1), pos(QStringLiteral("目标1"), QStringLiteral("相机2"), AsmRole::Target, 1)};
    strWhy = why(pk);
    CHECK(strWhy.contains(QStringLiteral("目标1")));
    CHECK(strWhy.contains(QStringLiteral("只拾取")));
    AssemblyDef pkNo;   // 20261013 ZJH 只拾取却没料、只有一个标定点：照样拒（先撞上「只有标定点的相机」那条）
    pkNo.strTemplate = kAsmTemplatePick;
    pkNo.vecPositions = {pos(QStringLiteral("标定1"), QStringLiteral("相机1"), AsmRole::Calib, 0)};
    CHECK_FALSE(why(pkNo).isEmpty());
    AssemblyDef gNoCore;   // 20261013 ZJH 引导对位 + 拾取，却只有料
    gNoCore.sections.bPick = true;
    gNoCore.vecPositions = {pos(QStringLiteral("料1"), QStringLiteral("相机1"), AsmRole::Part, 1)};
    CHECK(why(gNoCore).contains(QStringLiteral("目标与对象")));
    AssemblyDef calibPart;   // 20261013 ZJH 只拍料的相机加标定点：料算生产用途，合法
    calibPart.strTemplate = kAsmTemplatePick;
    calibPart.vecPositions = {pos(QStringLiteral("料1"), QStringLiteral("相机1"), AsmRole::Part, 1), pos(QStringLiteral("标定1"), QStringLiteral("相机1"), AsmRole::Calib, 0)};
    CHECK(why(calibPart).isEmpty());
}

TEST_CASE("Q9c-T2 points() and pairing ignore parts; a part slot is fine at stage 1, refused at stage 4; pick-only refuses any stage-4 slot") {
    const AssemblyDef d = pickDef();
    CHECK(d.points() == QVector<int>{1, 2});   // 20261013 ZJH 不含料的序号（这里撞号，去重之后看不出——下面换一个只有点 1 的）
    AssemblyDef one = d;
    one.vecPositions.removeAt(3);   // 20261013 ZJH 去掉点 2 的对象与目标
    one.vecPositions.removeAt(1);
    CHECK(one.points() == QVector<int>{1});   // 20261013 ZJH 料 2 不算点 2
    CHECK(why(one).isEmpty());                // 20261013 ZJH 点 2 不会被当成缺目标 / 对象
    AssemblyDef s1 = pickDef();
    s1.vecSlots = {slot(QStringLiteral("来料读码"), 1, QStringLiteral("料1"), QStringLiteral("DataCode"), AsmSlotMode::Affect)};
    CHECK(why(s1).isEmpty());
    AssemblyDef s4 = pickDef();
    s4.vecSlots = {slot(QStringLiteral("质检"), 4, QStringLiteral("料1"), QStringLiteral("Blob"), AsmSlotMode::Record)};
    const QString strWhy = why(s4);
    CHECK(strWhy.contains(QStringLiteral("料1")));
    CHECK(strWhy.contains(QStringLiteral("来料预检")));
    AssemblyDef pk;   // 20261013 ZJH 只拾取没有复检段：阶段 4 一律拒（复检开关是 true 也一样）
    pk.strTemplate = kAsmTemplatePick;
    pk.vecPositions = {pos(QStringLiteral("料1"), QStringLiteral("相机1"), AsmRole::Part, 1)};
    pk.vecSlots = {slot(QStringLiteral("质检"), 4, QStringLiteral("料1"), QStringLiteral("Blob"), AsmSlotMode::Record)};
    CHECK(pk.sections.bRecheck);
    CHECK(why(pk).contains(QStringLiteral("复检段")));
}

// 20261013 ZJH Q10a-T4（设计 §2、裁定 Q10a-R8）：相机同步段——缺省不写（软触发并行，老方案逐字节不变）；开着往返逐字段；
// mode 只认 io；设备空、线号负、脉宽越界都拒
TEST_CASE("Q10a-T4 assembly sync section: absent by default, round trip when on, only mode io, bad values rejected") {
    AssemblyDef d = twoPointDef();
    CHECK_FALSE(d.toJson().contains(QStringLiteral("sync")));
    d.sync.bIo = true;
    d.sync.strDevice = QStringLiteral("IO1");
    d.sync.nLine = 3;
    d.sync.nPulseMs = 7;
    const QJsonObject o = d.toJson();
    REQUIRE(o.contains(QStringLiteral("sync")));
    AssemblyDef back;
    QString strErr;
    REQUIRE_MESSAGE(AssemblyDef::fromJson(o, &back, &strErr), strErr.toStdString());
    CHECK(back.sync == d.sync);
    CHECK(back.validate(&strErr));
    QJsonObject bad = o;
    QJsonObject oSync = bad.value(QStringLiteral("sync")).toObject();
    oSync.insert(QStringLiteral("mode"), QStringLiteral("bus"));
    bad.insert(QStringLiteral("sync"), oSync);
    CHECK_FALSE(AssemblyDef::fromJson(bad, &back, &strErr));
    CHECK(strErr.contains(QStringLiteral("sync.mode")));
    // 20261014 ZJH Q10a 评审 A-M6：显式写 soft = 并行软触发（同不写），照收；写回去不带 sync 段
    QJsonObject soft = o;
    QJsonObject oSoft;
    oSoft.insert(QStringLiteral("mode"), QStringLiteral("soft"));
    soft.insert(QStringLiteral("sync"), oSoft);
    REQUIRE_MESSAGE(AssemblyDef::fromJson(soft, &back, &strErr), strErr.toStdString());
    CHECK_FALSE(back.sync.bIo);
    CHECK_FALSE(back.toJson().contains(QStringLiteral("sync")));
    for (int nCase = 0; nCase < 4; ++nCase) {
        INFO("case " << nCase);
        AssemblyDef e = d;
        if (nCase == 0) e.sync.strDevice.clear();
        if (nCase == 1) e.sync.nLine = -1;
        if (nCase == 2) e.sync.nPulseMs = 0;
        if (nCase == 3) e.sync.nPulseMs = 1001;
        CHECK_FALSE(e.validate(&strErr));
    }
}

// 20261106 ZJH 现场简化 P5（用户 11-06「PLC 基址可以改，和别的工位撞了当场提示」）：同一条通道上命令字 / 运动输出的地址区间交叠才算撞——
// 点名自己的用处、对方工位与地址；不同通道、没开、区间挨着不算；同一工位命令字与运动输出同址共用一份不算
TEST_CASE("FieldSimplify P5 assembly def: PLC map clashes across stations are named only on the same channel with overlapping words") {
    AssemblyDef self;
    self.plc.bEnabled = true;
    self.plc.strChannel = QStringLiteral("PLC1");
    self.plc.nBase = 100;
    self.motion.eKind = AsmMotionKind::Plc;
    self.motion.strChannel = QStringLiteral("PLC1");
    self.motion.nBase = 100;   // 20261106 ZJH 自己同址共用一份
    AssemblyDef other = self;
    other.plc.nBase = 120;     // 20261106 ZJH 120–167 与 100–147 交叠
    other.motion.nBase = 120;
    QStringList lst = asmPlcMapClashes(self, {{QStringLiteral("装配2"), other}});
    REQUIRE(lst.size() == 1);
    CHECK(lst.first().contains(QStringLiteral("装配2")));
    CHECK(lst.first().contains(QStringLiteral("PLC1")));
    CHECK(lst.first().contains(QStringLiteral("100–147")));
    CHECK(lst.first().contains(QStringLiteral("120–167")));
    other.plc.nBase = 148;   // 20261106 ZJH 挨着：不撞
    other.motion.nBase = 148;
    CHECK(asmPlcMapClashes(self, {{QStringLiteral("装配2"), other}}).isEmpty());
    other.plc.nBase = 100;   // 20261106 ZJH 同址但另一条通道：不撞
    other.motion.nBase = 100;
    other.plc.strChannel = QStringLiteral("PLC2");
    other.motion.strChannel = QStringLiteral("PLC2");
    CHECK(asmPlcMapClashes(self, {{QStringLiteral("装配2"), other}}).isEmpty());
    other.plc.strChannel = QStringLiteral("PLC1");   // 20261106 ZJH 同通道同址、但对方没开 PLC：不撞
    other.motion.strChannel = QStringLiteral("PLC1");
    other.plc.bEnabled = false;
    other.motion.eKind = AsmMotionKind::Sim;
    CHECK(asmPlcMapClashes(self, {{QStringLiteral("装配2"), other}}).isEmpty());
    other.motion.eKind = AsmMotionKind::Plc;   // 20261106 ZJH 对方运动输出走 PLC1 同址：撞（点名运动输出）
    lst = asmPlcMapClashes(self, {{QStringLiteral("装配2"), other}});
    REQUIRE(lst.size() == 1);
    CHECK(lst.first().contains(QStringLiteral("运动输出")));
}

// 20261106 ZJH 现场简化 P5：新建工位挑基址——从 100 起每次 100，跳过别的工位（不论开没开、不论通道）占着的区间；四轴占 54 个字
TEST_CASE("FieldSimplify P5 assembly def: a new station's base skips every range other stations hold") {
    AssemblyDef self;
    CHECK(asmFreePlcBase(self, {}) == 100);
    AssemblyDef a;   // 20261106 ZJH 缺省 100（没开 PLC 也占着）
    CHECK(asmFreePlcBase(self, {a}) == 200);
    AssemblyDef b;
    b.plc.nBase = 200;
    b.motion.nBase = 330;   // 20261106 ZJH 330–377 占了 300 那一档
    CHECK(asmFreePlcBase(self, {a, b}) == 400);
    AssemblyDef c;
    c.plc.nBase = 152;      // 20261106 ZJH 152–199：100 那一档的尾巴不碰它，但 a 还占着 100
    c.motion.nBase = 152;
    CHECK(asmFreePlcBase(self, {c}) == 100);
}

// 20261106 ZJH 现场简化 P4：plc.intExp 缺省 3、只在改过时写（老方案存一次逐字节不变）；1–4 才合法，越界的报错说清口径
TEST_CASE("FieldSimplify P4 assembly def: plc intExp defaults to 3 and is written only when changed; 1-4 validated") {
    AssemblyDef d;
    QString strErr;
    REQUIRE_MESSAGE(AssemblyDef::fromJson(obj(R"({"plc": {"enabled": false}})"), &d, &strErr), strErr.toStdString());
    CHECK(d.plc.nIntExp == 3);
    CHECK_FALSE(d.toJson().value(QStringLiteral("plc")).toObject().contains(QStringLiteral("intExp")));
    REQUIRE_MESSAGE(AssemblyDef::fromJson(obj(R"({"plc": {"enabled": false, "intExp": 2}})"), &d, &strErr), strErr.toStdString());
    CHECK(d.plc.nIntExp == 2);
    CHECK(d.toJson().value(QStringLiteral("plc")).toObject().value(QStringLiteral("intExp")).toInt() == 2);
    CHECK_FALSE(AssemblyDef::fromJson(obj(R"({"plc": {"intExp": "x"}})"), &d, &strErr));   // 20261106 ZJH 类型不对点名
    CHECK(strErr.contains(QStringLiteral("intExp")));
    AssemblyDef v = twoPointDef();
    for (const int n : {0, 5, -1}) {
        v.plc.nIntExp = n;
        INFO(n);
        CHECK(why(v).contains(QStringLiteral("整数倍率")));
        CHECK(why(v).contains(QStringLiteral("1–4")));
    }
    for (const int n : {1, 4}) {
        v.plc.nIntExp = n;
        INFO(n);
        CHECK(why(v).isEmpty());
    }
}

// 20261014 ZJH Q11a-T2（裁定 Q11a-R8）：motion.pollMs 缺省 10、只在改过时写（老方案存一次逐字节不变）；1–1000 才合法
TEST_CASE("Q11a-T2 assembly def: motion pollMs defaults to 10 and is written only when changed; 1-1000 validated") {
    AssemblyDef d;
    QString strErr;
    REQUIRE_MESSAGE(AssemblyDef::fromJson(obj(R"({"motion": {"kind": "sim"}})"), &d, &strErr), strErr.toStdString());
    CHECK(d.motion.nPollMs == 10);
    CHECK_FALSE(d.toJson().value(QStringLiteral("motion")).toObject().contains(QStringLiteral("pollMs")));
    REQUIRE_MESSAGE(AssemblyDef::fromJson(obj(R"({"motion": {"kind": "plc", "channel": "p", "pollMs": 25}})"), &d, &strErr), strErr.toStdString());
    CHECK(d.motion.nPollMs == 25);
    CHECK(d.toJson().value(QStringLiteral("motion")).toObject().value(QStringLiteral("pollMs")).toInt() == 25);
    CHECK_FALSE(AssemblyDef::fromJson(obj(R"({"motion": {"kind": "plc", "pollMs": "fast"}})"), &d, &strErr));   // 20261014 ZJH 类型不对点名
    CHECK(strErr.contains(QStringLiteral("pollMs")));
    AssemblyDef v = twoPointDef();
    for (const int n : {0, 1001, -5}) {
        v.motion.nPollMs = n;
        INFO(n);
        CHECK(why(v).contains(QStringLiteral("轮询周期")));
    }
    for (const int n : {1, 1000}) {
        v.motion.nPollMs = n;
        INFO(n);
        CHECK(why(v).isEmpty());
    }
}

// 20261014 ZJH Q11a-T4（设计 docs/superpowers/specs/2026-10-14-quartz-q11a-motion-adapters-design.md §3、§7）：周期交换段只在种类为 cyclic 时写；
// 读写往返逐项不变；缺键取缺省（输出 200、输入 220、32 位浮点、低字在前）；格式 / 字序认不得点名并列出认得的
TEST_CASE("Q11a-T4 assembly def: cyclic motion round trip, written only for kind cyclic; defaults when keys are missing; an unknown format or word order is named") {
    AssemblyDef d;
    QString strErr;
    REQUIRE_MESSAGE(AssemblyDef::fromJson(obj(R"({"motion": {"kind": "cyclic", "channel": "gw",
        "cyclic": {"out": 300, "in": 320, "format": "i32k", "wordOrder": "highFirst"}}})"), &d, &strErr), strErr.toStdString());
    CHECK(d.motion.eKind == AsmMotionKind::Cyclic);
    CHECK(d.motion.cyclic.nOutBase == 300);
    CHECK(d.motion.cyclic.nInBase == 320);
    CHECK(d.motion.cyclic.eFormat == AsmWordFormat::I32k);
    CHECK(d.motion.cyclic.eOrder == AsmWordOrder::HighFirst);
    const QJsonObject oMotion = d.toJson().value(QStringLiteral("motion")).toObject();
    CHECK(oMotion.value(QStringLiteral("kind")).toString() == QStringLiteral("cyclic"));
    const QJsonObject oCyc = oMotion.value(QStringLiteral("cyclic")).toObject();
    CHECK(oCyc.value(QStringLiteral("out")).toInt() == 300);
    CHECK(oCyc.value(QStringLiteral("in")).toInt() == 320);
    CHECK(oCyc.value(QStringLiteral("format")).toString() == QStringLiteral("i32k"));
    CHECK(oCyc.value(QStringLiteral("wordOrder")).toString() == QStringLiteral("highFirst"));
    AssemblyDef d2;
    REQUIRE(AssemblyDef::fromJson(d.toJson(), &d2, &strErr));
    CHECK(d2.motion.cyclic == d.motion.cyclic);
    CHECK(bytesOf(d2.toJson()) == bytesOf(d.toJson()));                   // 20261014 ZJH 存一次逐字不变
    REQUIRE(AssemblyDef::fromJson(obj(R"({"motion": {"kind": "cyclic", "channel": "gw"}})"), &d, &strErr));
    CHECK(d.motion.cyclic == AsmCyclicDef{});                             // 20261014 ZJH 缺省
    CHECK(d.motion.cyclic.nOutBase == 200);
    CHECK(d.motion.cyclic.eFormat == AsmWordFormat::F32);
    REQUIRE(AssemblyDef::fromJson(obj(R"({"motion": {"kind": "plc", "channel": "p", "cyclic": {"out": 5}}})"), &d, &strErr));
    CHECK_FALSE(d.toJson().value(QStringLiteral("motion")).toObject().contains(QStringLiteral("cyclic")));   // 20261014 ZJH 别的种类不写
    CHECK_FALSE(AssemblyDef::fromJson(obj(R"({"motion": {"kind": "cyclic", "cyclic": {"format": "real"}}})"), &d, &strErr));
    CHECK(strErr.contains(QStringLiteral("real")));
    CHECK(strErr.contains(QStringLiteral("f32")));
    CHECK_FALSE(AssemblyDef::fromJson(obj(R"({"motion": {"kind": "cyclic", "cyclic": {"wordOrder": "big"}}})"), &d, &strErr));
    CHECK(strErr.contains(QStringLiteral("big")));
    CHECK(strErr.contains(QStringLiteral("highFirst")));
    CHECK_FALSE(AssemblyDef::fromJson(obj(R"({"motion": {"kind": "cyclic", "cyclic": {"out": "x"}}})"), &d, &strErr));
    CHECK(strErr.contains(QStringLiteral("motion.cyclic.out")));
}

// 20261014 ZJH Q11a-T4：周期交换要通道名；两块不重叠；四轴 UVW 的块更长（三轴时紧挨着的两块到四轴就重叠）；任何平台都能配
TEST_CASE("Q11a-T4 assembly def: cyclic motion validation — needs a channel, the blocks may not overlap, a four-axis UVW needs the longer blocks, any platform may use it") {
    AssemblyDef v = twoPointDef();
    v.motion.eKind = AsmMotionKind::Cyclic;
    CHECK(why(v).contains(QStringLiteral("通道名")));
    v.motion.strChannel = QStringLiteral("gw");
    CHECK(why(v).isEmpty());
    v.motion.cyclic.nInBase = v.motion.cyclic.nOutBase + 3;               // 20261014 ZJH 压住输出块
    CHECK(why(v).contains(QStringLiteral("重叠")));
    v.motion.cyclic.nInBase = v.motion.cyclic.nOutBase + 8;               // 20261014 ZJH 三轴输出块 8 个字：紧挨着
    CHECK(why(v).isEmpty());
    v.stage.eKind = quartz::align::StageKind::Uvw;                       // 20261014 ZJH 四轴 UVW：输出块 10 个字
    v.stage.uvw = quartz::align::uvwDefaultParam(quartz::align::UvwLayout::X1X2Y1Y2);
    v.platform.sign = quartz::align::AxisSign{1, 1, 1};                  // 20261014 ZJH 物理平台逻辑轴向 +1
    CHECK(why(v).contains(QStringLiteral("重叠")));
    v.motion.cyclic.nInBase = v.motion.cyclic.nOutBase + 10;
    CHECK(why(v).isEmpty());                                             // 20261014 ZJH UVW 也能配（物理平台由组合根包换算）
    v.motion.cyclic.nOutBase = 65530;                                    // 20261014 ZJH 输出块放不下
    CHECK(why(v).contains(QStringLiteral("输出块")));
}

// 20261014 ZJH Q11a 评审 B-m4：周期交换的两块不压同一条通道上 PLC 命令字的映射区（[plc.base, +48 / 54)）；不同通道、紧挨着照过
TEST_CASE("Q11a review B-m4 assembly def: the cyclic blocks may not overlap the PLC command word map on the same channel; another channel or touching is fine") {
    AssemblyDef v = twoPointDef();
    v.motion.eKind = AsmMotionKind::Cyclic;
    v.motion.strChannel = QStringLiteral("PLC1");
    v.plc.bEnabled = true;
    v.plc.strChannel = QStringLiteral("PLC1");
    v.plc.nBase = 100;                                                     // 20261014 ZJH 命令字映射 100–147
    v.motion.cyclic.nOutBase = 140;                                        // 20261014 ZJH 输出块 140–147：压住
    v.motion.cyclic.nInBase = 220;
    const QString s = why(v);
    CHECK(s.contains(QStringLiteral("重叠")));
    CHECK(s.contains(QStringLiteral("周期交换输出块")));
    CHECK(s.contains(QStringLiteral("命令字触发（PLC 通用映射）")));
    CHECK(s.contains(QStringLiteral("PLC1")));
    CHECK(s.contains(QStringLiteral("140")));
    v.motion.cyclic.nOutBase = 148;                                        // 20261014 ZJH 紧挨着：照过
    CHECK(why(v).isEmpty());
    v.motion.cyclic.nInBase = 95;                                          // 20261014 ZJH 输入块 95–103：压住
    CHECK(why(v).contains(QStringLiteral("周期交换输入块")));
    v.plc.strChannel = QStringLiteral("PLC2");                             // 20261014 ZJH 不同通道：照过
    CHECK(why(v).isEmpty());
}

// 20261014 ZJH Q11a 评审 A-M6：跨工位——周期交换的块与同一条通道上别的工位的块、PLC 通用映射不能叠，点名两个工位；PLC 通用映射之间不比
TEST_CASE("Q11a review A-M6 word range claims across stations: cyclic blocks against another station's blocks or PLC map on the same channel are named; PLC maps are not compared with each other") {
    AssemblyDef a = twoPointDef();
    a.motion.eKind = AsmMotionKind::Cyclic;
    a.motion.strChannel = QStringLiteral("PLC1");                          // 20261014 ZJH 输出 200–207、输入 220–228
    AssemblyDef b = twoPointDef();
    b.motion.eKind = AsmMotionKind::Cyclic;
    b.motion.strChannel = QStringLiteral("PLC1");
    b.motion.cyclic.nOutBase = 228;                                        // 20261014 ZJH 压住 a 的输入块最后一个字
    b.motion.cyclic.nInBase = 300;
    QString strErr;
    CHECK_FALSE(asmCheckWordRangeClaims({{QStringLiteral("装配1"), a}, {QStringLiteral("装配2"), b}}, &strErr));
    CHECK(strErr.contains(QStringLiteral("装配1 的周期交换输入块")));
    CHECK(strErr.contains(QStringLiteral("装配2 的周期交换输出块")));
    CHECK(strErr.contains(QStringLiteral("228")));
    b.motion.cyclic.nOutBase = 229;                                        // 20261014 ZJH 紧挨着
    CHECK(asmCheckWordRangeClaims({{QStringLiteral("装配1"), a}, {QStringLiteral("装配2"), b}}, &strErr));
    b.motion.strChannel = QStringLiteral("PLC2");                          // 20261014 ZJH 不同通道：同址也行
    b.motion.cyclic.nOutBase = 228;
    CHECK(asmCheckWordRangeClaims({{QStringLiteral("装配1"), a}, {QStringLiteral("装配2"), b}}, &strErr));
    // 20261014 ZJH 别的工位的 PLC 通用映射（运动输出与命令字同一通道同一基址：算一份）
    AssemblyDef p = twoPointDef();
    p.motion.eKind = AsmMotionKind::Plc;
    p.motion.strChannel = QStringLiteral(" PLC1 ");                        // 20261014 ZJH 通道名去首尾空白再比
    p.motion.nBase = 180;                                                  // 20261014 ZJH 180–227：压住 a 的输出块
    p.plc.bEnabled = true;
    p.plc.strChannel = QStringLiteral("PLC1");
    p.plc.nBase = 180;
    CHECK_FALSE(asmCheckWordRangeClaims({{QStringLiteral("装配1"), a}, {QStringLiteral("装配3"), p}}, &strErr));
    CHECK(strErr.contains(QStringLiteral("装配3 的运动输出与命令字触发（共用 PLC 通用映射）")));
    // 20261014 ZJH PLC 通用映射之间不比（同一工位共用一份；跨工位同址是 Q11a 之前就有的口子，另议）
    const AssemblyDef q = p;
    CHECK(asmCheckWordRangeClaims({{QStringLiteral("装配3"), p}, {QStringLiteral("装配4"), q}}, &strErr));
}

// 20261014 ZJH Q11b-T3（设计 docs/superpowers/specs/2026-10-14-quartz-q11b-motion-plugins-design.md §4）：运动插件——种类 plugin、motion.device / motion.axisMap
// 往返；只在 plugin 时写、轴映射非空才写；写法不对点名完整路径；认不得的种类列出认得的（含 plugin）
TEST_CASE("Q11b-T3 assembly def: plugin motion round trip; device and axisMap written when non-empty whatever the kind (review A-S3); wrong types are named") {
    AssemblyDef d = twoPointDef();
    d.motion.eKind = AsmMotionKind::Plugin;
    d.motion.strDevice = QStringLiteral("M1");
    QJsonObject om = d.toJson().value(QStringLiteral("motion")).toObject();
    CHECK(om.value(QStringLiteral("kind")).toString() == QStringLiteral("plugin"));
    CHECK(om.value(QStringLiteral("device")).toString() == QStringLiteral("M1"));
    CHECK_FALSE(om.contains(QStringLiteral("axisMap")));                   // 20261014 ZJH 空映射：不写
    d.motion.vecAxisMap = {2, 0, 1};
    AssemblyDef back;
    QString strErr;
    REQUIRE_MESSAGE(AssemblyDef::fromJson(d.toJson(), &back, &strErr), strErr.toStdString());
    CHECK(back.motion.eKind == AsmMotionKind::Plugin);
    CHECK(back.motion.strDevice == QStringLiteral("M1"));
    CHECK(back.motion.vecAxisMap == QVector<int>{2, 0, 1});
    d.motion.eKind = AsmMotionKind::Sim;                                   // 20261014 ZJH 评审 A-S3：别的种类也写（切回运动插件时不丢）
    om = d.toJson().value(QStringLiteral("motion")).toObject();
    CHECK(om.value(QStringLiteral("device")).toString() == QStringLiteral("M1"));
    CHECK(om.value(QStringLiteral("axisMap")).toArray().size() == 3);
    REQUIRE_MESSAGE(AssemblyDef::fromJson(d.toJson(), &back, &strErr), strErr.toStdString());
    CHECK(back.motion.eKind == AsmMotionKind::Sim);
    CHECK(back.motion.vecAxisMap == QVector<int>{2, 0, 1});                // 20261014 ZJH 读回来还在
    d.motion.strDevice.clear();                                            // 20261014 ZJH 空的不写（老方案存盘不变）
    d.motion.vecAxisMap.clear();
    om = d.toJson().value(QStringLiteral("motion")).toObject();
    CHECK_FALSE(om.contains(QStringLiteral("device")));
    CHECK_FALSE(om.contains(QStringLiteral("axisMap")));
    CHECK_FALSE(AssemblyDef::fromJson(obj(R"({"motion": {"kind": "plugin", "device": "M1", "axisMap": [0, 1.5, 2]}})"), &back, &strErr));
    CHECK(strErr.contains(QStringLiteral("motion.axisMap")));
    CHECK_FALSE(AssemblyDef::fromJson(obj(R"({"motion": {"kind": "plugin", "device": "M1", "axisMap": "0,1,2"}})"), &back, &strErr));
    CHECK(strErr.contains(QStringLiteral("motion.axisMap")));
    CHECK_FALSE(AssemblyDef::fromJson(obj(R"({"motion": {"kind": "plugin", "device": "M1", "axisMap": [0, 3000000000, 2]}})"), &back, &strErr));   // 20261014 ZJH 超出 int
    CHECK(strErr.contains(QStringLiteral("motion.axisMap")));
    CHECK_FALSE(AssemblyDef::fromJson(obj(R"({"motion": {"kind": "plugin", "device": 7}})"), &back, &strErr));   // 20261014 ZJH 设备名不是字符串
    CHECK(strErr.contains(QStringLiteral("motion.device")));
    CHECK_FALSE(AssemblyDef::fromJson(obj(R"({"motion": {"kind": "servo"}})"), &back, &strErr));
    CHECK(strErr.contains(QStringLiteral("plugin")));                      // 20261014 ZJH 认不得：列出认得的
}

// 20261014 ZJH Q11b-T3：运动插件的校验——要设备名；轴映射要么空、要么一根实轴一项、轴号 ≥ 0 且不重复；任何平台都能配；缺省映射 0..n−1
TEST_CASE("Q11b-T3 assembly def: plugin motion validation — needs a device; an axis map has one entry per stage axis, non-negative and no repeats; the default map is 0..n-1") {
    AssemblyDef v = twoPointDef();
    v.motion.eKind = AsmMotionKind::Plugin;
    CHECK(why(v).contains(QStringLiteral("运动设备")));
    v.motion.strDevice = QStringLiteral("M1");
    CHECK(why(v).isEmpty());
    CHECK(asmPluginAxisMap(v) == QVector<int>{0, 1, 2});                   // 20261014 ZJH XYθ 缺省 0 / 1 / 2
    v.motion.vecAxisMap = {0, 1};                                          // 20261014 ZJH 项数不对
    CHECK(why(v).contains(QStringLiteral("2 项")));
    CHECK(why(v).contains(QStringLiteral("3 根")));
    v.motion.vecAxisMap = {0, -1, 2};                                      // 20261014 ZJH 负数
    CHECK(why(v).contains(QStringLiteral("-1")));
    v.motion.vecAxisMap = {4, 1, 4};                                       // 20261014 ZJH 重复
    CHECK(why(v).contains(QStringLiteral("用了两次")));
    v.motion.vecAxisMap = {5, 1, 2};
    CHECK(why(v).isEmpty());
    CHECK(asmPluginAxisMap(v) == QVector<int>{5, 1, 2});                   // 20261014 ZJH 给了就用它
    v.stage.eKind = quartz::align::StageKind::Uvw;                         // 20261014 ZJH 四轴 UVW：四项
    v.stage.uvw = quartz::align::uvwDefaultParam(quartz::align::UvwLayout::X1X2Y1Y2);
    v.platform.sign = quartz::align::AxisSign{1, 1, 1};
    CHECK(why(v).contains(QStringLiteral("4 根")));
    v.motion.vecAxisMap.clear();
    CHECK(why(v).isEmpty());                                               // 20261014 ZJH 物理平台也能配
    CHECK(asmPluginAxisMap(v) == QVector<int>{0, 1, 2, 3});
}

// 20261014 ZJH Q11b-T3（裁定 Q11b-R6）：跨工位——同一台设备的同一根轴只给一个工位（点名设备、轴、两个工位）；分开的轴、别的设备、不走运动插件的照过
TEST_CASE("Q11b-T3 motion axis claims across stations: the same device axis in two stations is named; other axes, other devices and non-plugin stations pass") {
    AssemblyDef a = twoPointDef();
    a.motion.eKind = AsmMotionKind::Plugin;
    a.motion.strDevice = QStringLiteral("M8");                             // 20261014 ZJH 缺省用 0 / 1 / 2
    AssemblyDef b = a;
    b.motion.vecAxisMap = {3, 4, 2};                                       // 20261014 ZJH 轴 2 撞了
    QString strErr;
    CHECK_FALSE(asmCheckMotionAxisClaims({{QStringLiteral("装配1"), a}, {QStringLiteral("装配2"), b}}, &strErr));
    CHECK(strErr.contains(QStringLiteral("M8")));
    CHECK(strErr.contains(QStringLiteral("轴 2")));
    CHECK(strErr.contains(QStringLiteral("装配1")));
    CHECK(strErr.contains(QStringLiteral("装配2")));
    b.motion.vecAxisMap = {3, 4, 5};                                       // 20261014 ZJH 分开的轴
    CHECK(asmCheckMotionAxisClaims({{QStringLiteral("装配1"), a}, {QStringLiteral("装配2"), b}}, &strErr));
    b.motion.vecAxisMap.clear();
    b.motion.strDevice = QStringLiteral(" M9 ");                           // 20261014 ZJH 别的设备
    CHECK(asmCheckMotionAxisClaims({{QStringLiteral("装配1"), a}, {QStringLiteral("装配2"), b}}, &strErr));
    b.motion.eKind = AsmMotionKind::Sim;                                   // 20261014 ZJH 不走运动插件
    b.motion.strDevice = QStringLiteral("M8");
    CHECK(asmCheckMotionAxisClaims({{QStringLiteral("装配1"), a}, {QStringLiteral("装配2"), b}}, &strErr));
}

// 20261018 ZJH Q13e-T4 数字 I/O 触发（方案 io 段；设计 docs/superpowers/specs/2026-10-18-quartz-q13e-io-control-design.md R8、R10）
TEST_CASE("Q13e-T4 assembly def: io is written only when enabled and round-trips; one external trigger per station; device, period, action codes, lines and outputs are checked; wrong types are named") {
    AssemblyDef d = twoPointDef();   // 20261018 ZJH 合法位置表
    CHECK_FALSE(d.toJson().contains(QStringLiteral("io")));   // 20261018 ZJH 关着不写（老方案存一次不多一个键）
    d.io.bEnabled = true;
    d.io.strDevice = QStringLiteral("IO1");
    d.io.nPollMs = 7;
    d.io.vecActions = {AsmIoAction{5, 0}, AsmIoAction{3, 4}};
    d.io.nBusy = 1;
    d.io.nDone = 2;
    d.io.nOk = 3;
    d.io.nNg = 4;
    REQUIRE(why(d).isEmpty());
    const QJsonObject o = d.toJson();
    REQUIRE(o.contains(QStringLiteral("io")));
    const QJsonObject oIo = o.value(QStringLiteral("io")).toObject();
    CHECK(oIo.size() == 5);   // 20261018 ZJH 开着就全写：enabled / device / pollMs / actions / outputs
    CHECK(oIo.value(QStringLiteral("outputs")).toObject().size() == 5);
    CHECK(oIo.value(QStringLiteral("outputs")).toObject().value(QStringLiteral("error")).toInt() == -1);   // 20261018 ZJH 不接的也写（现场照着接线）
    {
        AssemblyDef r;   // 20261018 ZJH 读回开着的 → 关掉 → 存：io 键不能从 extra 原样写回，否则下次读又开了
        QString strReadErr;
        REQUIRE(AssemblyDef::fromJson(o, &r, &strReadErr));
        CHECK_FALSE(r.extra.contains(QStringLiteral("io")));
        r.io.bEnabled = false;
        CHECK_FALSE(r.toJson().contains(QStringLiteral("io")));
    }
    AssemblyDef back;
    QString strErr;
    REQUIRE(AssemblyDef::fromJson(o, &back, &strErr));
    CHECK(back.io == d.io);
    // 20261018 ZJH 三种外部触发只能开一种（设计 R10）
    AssemblyDef e = d;
    e.plc.bEnabled = true;
    e.plc.strChannel = QStringLiteral("PLC1");
    CHECK(why(e).contains(QStringLiteral("三种外部触发只能开一种")));
    e = d;
    e.robotReq.bEnabled = true;
    e.robotReq.strChannel = QStringLiteral("arm2");
    CHECK(why(e).contains(QStringLiteral("三种外部触发只能开一种")));
    // 20261018 ZJH 设备、周期、动作表
    e = d;
    e.io.strDevice = QStringLiteral(" ");
    CHECK(why(e).contains(QStringLiteral("IO 设备")));
    e = d;
    e.io.nPollMs = 0;
    CHECK(why(e).contains(QStringLiteral("轮询周期 0")));
    e.io.nPollMs = 1001;
    CHECK(why(e).contains(QStringLiteral("轮询周期 1001")));
    e = d;
    e.io.vecActions.clear();
    CHECK(why(e).contains(QStringLiteral("一个动作都没接")));
    e = d;
    e.io.vecActions[1].nAction = kAsmCmdRecordGrip;   // 20261018 ZJH 9 = 记抓取位：不是主干动作
    CHECK(why(e).contains(QStringLiteral("动作码 9")));
    e.io.vecActions[1].nAction = 0;   // 20261018 ZJH 0 = 无
    CHECK(why(e).contains(QStringLiteral("动作码 0")));
    e = d;
    e.io.vecActions[1].nLine = -1;
    CHECK(why(e).contains(QStringLiteral("输入线 -1")));
    e.io.vecActions[1].nLine = 0;   // 20261018 ZJH 与第一条同一根
    CHECK(why(e).contains(QStringLiteral("输入线 0 接了两个动作")));
    // 20261018 ZJH 握手输出：不小于 -1、不重、忙与完成至少一根
    e = d;
    e.io.nOk = -2;
    CHECK(why(e).contains(QStringLiteral("-2")));
    e = d;
    e.io.nNg = 3;   // 20261018 ZJH 与 OK 同一根
    CHECK(why(e).contains(QStringLiteral("输出线 3")));
    e = d;
    e.io.nBusy = -1;
    e.io.nDone = -1;
    CHECK(why(e).contains(QStringLiteral("至少要接一根")));
    e.io.nDone = 2;   // 20261018 ZJH 只接完成也行
    CHECK(why(e).isEmpty());
    // 20261018 ZJH 类型不对点名完整路径
    QJsonObject bad = o;
    bad.insert(QStringLiteral("io"), QJsonObject{{QStringLiteral("enabled"), QStringLiteral("yes")}});
    CHECK_FALSE(AssemblyDef::fromJson(bad, &back, &strErr));
    CHECK(strErr.contains(QStringLiteral("io.enabled")));
    bad.insert(QStringLiteral("io"), QJsonObject{{QStringLiteral("actions"), 5}});
    CHECK_FALSE(AssemblyDef::fromJson(bad, &back, &strErr));
    CHECK(strErr.contains(QStringLiteral("io.actions")));
    bad.insert(QStringLiteral("io"), QJsonObject{{QStringLiteral("actions"), QJsonArray{QJsonObject{{QStringLiteral("action"), 5}}, 7}}});
    CHECK_FALSE(AssemblyDef::fromJson(bad, &back, &strErr));
    CHECK(strErr.contains(QStringLiteral("io.actions[1]")));
    bad.insert(QStringLiteral("io"), QJsonObject{{QStringLiteral("actions"), QJsonArray{QJsonObject{{QStringLiteral("line"), 1.5}}}}});
    CHECK_FALSE(AssemblyDef::fromJson(bad, &back, &strErr));
    CHECK(strErr.contains(QStringLiteral("io.actions[0].line")));
    bad.insert(QStringLiteral("io"), QJsonObject{{QStringLiteral("outputs"), QJsonObject{{QStringLiteral("busy"), QStringLiteral("x")}}}});
    CHECK_FALSE(AssemblyDef::fromJson(bad, &back, &strErr));
    CHECK(strErr.contains(QStringLiteral("io.outputs.busy")));
    bad.insert(QStringLiteral("io"), 5);
    CHECK_FALSE(AssemblyDef::fromJson(bad, &back, &strErr));
    CHECK(strErr.contains(QStringLiteral("io")));
}

// 20261018 ZJH Q13e 评审修正：io 周期的边（D3）、各键名的报错路径（D5）、同一份定义里 io 握手线与相机同步线撞线（A-M4）
TEST_CASE("Q13e review assembly def: io pollMs edges, wrong-type paths for every io key, and an io output on the camera sync line is refused") {
    AssemblyDef d = twoPointDef();
    d.io.bEnabled = true;
    d.io.strDevice = QStringLiteral("IO1");
    d.io.vecActions = {AsmIoAction{5, 0}};
    d.io.nBusy = 1;
    d.io.nDone = 2;
    for (const int n : {1, 1000}) {
        d.io.nPollMs = n;
        CHECK(why(d).isEmpty());
    }
    d.io.nPollMs = 10;
    const QJsonObject o = d.toJson();
    AssemblyDef back;
    QString strErr;
    const auto badIo = [&](const QJsonObject& oIo) {
        QJsonObject bad = o;
        bad.insert(QStringLiteral("io"), oIo);
        return !AssemblyDef::fromJson(bad, &back, &strErr);
    };
    CHECK(badIo(QJsonObject{{QStringLiteral("device"), 3}}));
    CHECK(strErr.contains(QStringLiteral("io.device")));
    CHECK(badIo(QJsonObject{{QStringLiteral("pollMs"), 2.5}}));
    CHECK(strErr.contains(QStringLiteral("io.pollMs")));
    CHECK(badIo(QJsonObject{{QStringLiteral("actions"), QJsonArray{QJsonObject{{QStringLiteral("action"), QStringLiteral("x")}}}}}));
    CHECK(strErr.contains(QStringLiteral("io.actions[0].action")));
    for (const char* sz : {"done", "ok", "ng", "error"}) {
        CAPTURE(sz);
        CHECK(badIo(QJsonObject{{QStringLiteral("outputs"), QJsonObject{{QString::fromLatin1(sz), QStringLiteral("x")}}}}));
        CHECK(strErr.contains(QStringLiteral("io.outputs.%1").arg(QString::fromLatin1(sz))));
    }
    // 20261018 ZJH 同一台设备上：相机同步线不能也是数字 I/O 的握手线
    AssemblyDef s = d;
    s.sync.bIo = true;
    s.sync.strDevice = QStringLiteral("IO1");
    s.sync.nLine = 2;
    CHECK(why(s).contains(QStringLiteral("输出线 2")));
    s.sync.nLine = 6;
    CHECK(why(s).isEmpty());
    s.sync.strDevice = QStringLiteral("IO2");   // 20261018 ZJH 别的设备上同号：不撞
    s.sync.nLine = 2;
    CHECK(why(s).isEmpty());
}

// 20261026 ZJH P2-f2b（裁定 P2f2-7）：标定方式缺省模板、不写键（老方案存一次逐字节不变）；读到模板照认；别的方式这个版本拒并点名
TEST_CASE("P2-f2b calib method: template by default and not written; template reads back; any other method is refused by name") {
    AssemblyDef d;
    CHECK(d.strCalibMethod == QStringLiteral("template"));
    CHECK_FALSE(d.toJson().contains(QStringLiteral("calibMethod")));
    QJsonObject o = d.toJson();
    o.insert(QStringLiteral("calibMethod"), QStringLiteral("template"));
    AssemblyDef back;
    QString strErr;
    REQUIRE_MESSAGE(AssemblyDef::fromJson(o, &back, &strErr), strErr.toStdString());
    CHECK(back.strCalibMethod == QStringLiteral("template"));
    o.insert(QStringLiteral("calibMethod"), QStringLiteral("chessboard"));
    CHECK_FALSE(AssemblyDef::fromJson(o, &back, &strErr));
    CHECK(strErr.contains(QStringLiteral("chessboard")));
    AssemblyDef dQr;
    dQr.strCalibMethod = QStringLiteral("qrAuto");
    CHECK(dQr.toJson().value(QStringLiteral("calibMethod")).toString() == QStringLiteral("qrAuto"));
}
