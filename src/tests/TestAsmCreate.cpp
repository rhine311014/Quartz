// 20261011 ZJH Q2e-T3 新建 / 删除装配工位（设计 docs/superpowers/specs/2026-10-11-quartz-q2e-asm-wizard-design.md §2）与向导的选项目录。
//
// 为什么非测不可：
//   · 新建是方案层事务：撞名、相机不在、定义不合法、挂卡槽失败时方案必须一个字节不动——否则向导里点一次「生成主干」失败，
//     方案里就留下半个装配工位（主干没有、位置工位缺），装配时才报出莫名其妙的错；
//   · 删除只删自己与自己拥有的位置工位 / 记录工位：误删别的装配工位的位置工位，现场做的模板就没了；
//   · 选项目录写明「哪一段提供」：灰掉的选项不说出处，用户以为是坏了。
#include <doctest/doctest.h>

#include "AsmCreate.h"     // 被测
#include "AsmSlots.h"      // kRecordOwnerKey：记录工位的归属
#include "AsmTrunk.h"      // trunkMatches / positionStationName
#include "AssemblyDef.h"
#include "Logger.h"        // 审计收进内存
#include "Solution.h"
#include "Station.h"       // isAssemblyStation
#include <QDir>
#include <QJsonDocument>
#include <QMutex>
#include <QUuid>
#include <algorithm>
#include <functional>   // 20261018 ZJH Q13e 评审：逐字段改动的用例表
#include <memory>
#include <vector>

using namespace quartz::assembly;
using quartz::vision::Solution;
using quartz::vision::StationDef;

namespace {

// 20261011 ZJH 两台相机、一个普通工位「检测A」的方案
Solution createSolution() {
    Solution sol = Solution::makeEmpty(QStringLiteral("新建用例"));
    for (int k = 1; k <= 2; ++k) sol.cameras.insert(QStringLiteral("相机%1").arg(k), QJsonObject());
    StationDef other;
    other.strName = QStringLiteral("检测A");
    other.lstCameras << QStringLiteral("相机1");
    sol.stations.push_back(other);
    return sol;
}

// 20261011 ZJH 方案存成紧凑字节（「失败时方案原样不动」的比对口径）
QByteArray solBytes(const Solution& sol) { return QJsonDocument(sol.toJson()).toJson(QJsonDocument::Compact); }

// 20261011 ZJH 一个目录里某个选项：没有就当场停这条用例（不能对空指针取值——Debug 下访问违例会弹框，整个测试进程挂住）
AsmChoice choiceOf(const QVector<AsmChoice>& vec, const QString& strId) {
    const auto it = std::find_if(vec.cbegin(), vec.cend(), [&strId](const AsmChoice& c) { return c.strId == strId; });
    REQUIRE_MESSAGE(it != vec.cend(), "目录里没有选项 " << strId.toStdString());
    return *it;   // 20261011 ZJH 找到的那个（按值交回）
}

// 20261011 ZJH 审计收进内存（同 TestAsmTrunk 的做法；结束时复位日志单例并删目录）
struct CreateAuditCapture {
    struct MemorySink : quartz::foundation::ILogSink {
        void write(const quartz::foundation::LogEntry&, const QString& strLine) override { QMutexLocker l(&mutex); lines.append(strLine); }
        QStringList snapshot() const { QMutexLocker l(&mutex); return lines; }
        mutable QMutex mutex;
        QStringList lines;
    };
    CreateAuditCapture() : strDir(QDir::tempPath() + QStringLiteral("/quartz_asmcreate_log_") + QUuid::createUuid().toString(QUuid::WithoutBraces)) {
        QDir().mkpath(strDir);
        quartz::foundation::Logger::instance().resetForTests();
        pMem = std::make_shared<MemorySink>();
        quartz::foundation::Logger::instance().addSink(pMem);
        quartz::foundation::LoggerConfig c;
        c.strDir = strDir;
        REQUIRE(quartz::foundation::Logger::instance().start(c));
    }
    ~CreateAuditCapture() {
        quartz::foundation::Logger::instance().resetForTests();
        QDir(strDir).removeRecursively();
    }
    int count(const QString& strKey) {
        REQUIRE(quartz::foundation::Logger::instance().flush());
        int n = 0;
        for (const QString& s : pMem->snapshot()) {
            if (s.contains(QStringLiteral("audit")) && s.contains(strKey)) ++n;
        }
        return n;
    }
    // 20261012 ZJH Q4 评审 B-4：最后一条含 strKey 的审计原文（看改前改后写了什么）
    QString last(const QString& strKey) {
        REQUIRE(quartz::foundation::Logger::instance().flush());
        QString s;
        for (const QString& l : pMem->snapshot()) {
            if (l.contains(QStringLiteral("audit")) && l.contains(strKey)) s = l;
        }
        return s;
    }
    QString strDir;
    std::shared_ptr<MemorySink> pMem;
};

}   // namespace

TEST_CASE("Q2e-T3 缺省工位名：「装配1」起、跳过方案里已有的任何工位名") {
    Solution sol = createSolution();
    CHECK(nextAssemblyName(sol) == QStringLiteral("装配1"));
    StationDef st;
    st.strName = QStringLiteral("装配1");
    sol.stations.push_back(st);
    CHECK(nextAssemblyName(sol) == QStringLiteral("装配2"));
    st.strName = QStringLiteral("装配2");
    sol.stations.push_back(st);
    CHECK(nextAssemblyName(sol) == QStringLiteral("装配3"));
    // 20261011 ZJH 方案里留着「装配3·目标1」这种名字的工位（别人删装配工位时手留的普通工位）：缺省名也跳过——否则缺省名一建就撞位置工位名
    st.strName = QStringLiteral("装配3·目标1");
    sol.stations.push_back(st);
    CHECK(nextAssemblyName(sol) == QStringLiteral("装配4"));
}

TEST_CASE("Q2e-T3 缺省定义：第一台相机两行（目标1、对象1，点 1）；有 PLC 通道运动走 PLC，否则仿真；没相机时位置表空") {
    const AssemblyDef d = defaultAssemblyDef({QStringLiteral("相机1"), QStringLiteral("相机2")}, {});
    REQUIRE(d.vecPositions.size() == 2);
    CHECK(d.vecPositions.at(0).strName == QStringLiteral("目标1"));
    CHECK(d.vecPositions.at(0).eRole == AsmRole::Target);
    CHECK(d.vecPositions.at(1).strName == QStringLiteral("对象1"));
    CHECK(d.vecPositions.at(1).eRole == AsmRole::Object);
    for (const AsmPosition& p : d.vecPositions) {
        CHECK(p.strCamera == QStringLiteral("相机1"));
        CHECK(p.nPoint == 1);
        CHECK(p.strStation.isEmpty());   // 20261011 ZJH 位置工位名留空：建工位时按工位名起（向导第 1 步还能改工位名）
    }
    CHECK(d.motion.eKind == AsmMotionKind::Sim);
    CHECK_FALSE(d.plc.bEnabled);   // 20261011 ZJH 触发缺省手动（阶段板）
    const AssemblyDef dPlc = defaultAssemblyDef({QStringLiteral("相机1")}, {QStringLiteral("PLC1")});
    CHECK(dPlc.motion.eKind == AsmMotionKind::Plc);
    CHECK(dPlc.motion.strChannel == QStringLiteral("PLC1"));
    CHECK(defaultAssemblyDef({}, {}).vecPositions.isEmpty());
}

TEST_CASE("Q2e-T3 新建：装配工位 + 位置工位 + 主干 + 卡槽都在；装配工位软触发、本机、不带相机；审计一条") {
    CreateAuditCapture audit;
    Solution sol = createSolution();
    AssemblyDef d = defaultAssemblyDef({QStringLiteral("相机1"), QStringLiteral("相机2")}, {});
    AsmSlot slot;   // 20261011 ZJH 一个只记录的卡槽（挂进记录工位）
    slot.strName = QStringLiteral("读码");
    slot.nStage = 1;
    slot.strPosition = QStringLiteral("对象1");
    slot.strToolType = QStringLiteral("DataCode");
    slot.eMode = AsmSlotMode::Record;
    d.vecSlots << slot;
    AsmTableChange chg;
    QString strErr;
    REQUIRE_MESSAGE(createAssemblyStation(&sol, QStringLiteral("装配1"), d, &chg, &strErr), strErr.toStdString());
    const StationDef* pAsm = sol.station(QStringLiteral("装配1"));
    REQUIRE(pAsm != nullptr);
    CHECK(quartz::vision::isAssemblyStation(*pAsm));
    CHECK(pAsm->trigger == quartz::vision::TriggerMode::Software);
    CHECK(pAsm->strExecutor == QStringLiteral("local"));
    CHECK(pAsm->lstCameras.isEmpty());
    AssemblyDef back;
    REQUIRE(assemblyDefOf(*pAsm, &back, &strErr));
    CHECK_MESSAGE(trunkMatches(pAsm->flow, back, &strErr), strErr.toStdString());
    CHECK(sol.station(positionStationName(QStringLiteral("装配1"), QStringLiteral("目标1"))) != nullptr);
    CHECK(sol.station(positionStationName(QStringLiteral("装配1"), QStringLiteral("对象1"))) != nullptr);
    CHECK(chg.lstAdded.size() == 2);
    bool bRecord = false;   // 20261011 ZJH 记录工位（只记录的卡槽挂在这里）
    for (const StationDef& st : sol.stations) bRecord = bRecord || st.extra.value(QLatin1String(kRecordOwnerKey)).toString() == QStringLiteral("装配1");
    CHECK(bRecord);
    CHECK(audit.count(QStringLiteral("新建装配工位/装配1")) == 1);
}

TEST_CASE("Q2e-T3 新建失败时方案逐字节不变：空名、撞名（普通工位 / 位置工位名）、相机不在、定义不合法") {
    Solution sol = createSolution();
    const AssemblyDef d = defaultAssemblyDef({QStringLiteral("相机1")}, {});
    REQUIRE(d.vecPositions.size() == 2);   // 20261011 ZJH 下面按下标改行：先判长度（Debug 下越界取值弹框挂住进程）
    const QByteArray before = solBytes(sol);
    AsmTableChange chg;
    QString strErr;
    CHECK_FALSE(createAssemblyStation(&sol, QStringLiteral("  "), d, &chg, &strErr));
    CHECK(solBytes(sol) == before);
    CHECK_FALSE(createAssemblyStation(&sol, QStringLiteral("检测A"), d, &chg, &strErr));
    CHECK(strErr.contains(QStringLiteral("检测A")));
    CHECK(solBytes(sol) == before);
    // 20261011 ZJH 位置工位名撞上方案里已有的普通工位：applyPositionTable 拒——刚放进去的装配工位要一起拿走
    StationDef clash;
    clash.strName = positionStationName(QStringLiteral("装配2"), QStringLiteral("目标1"));
    sol.stations.push_back(clash);
    const QByteArray before2 = solBytes(sol);
    CHECK_FALSE(createAssemblyStation(&sol, QStringLiteral("装配2"), d, &chg, &strErr));
    CHECK(solBytes(sol) == before2);
    AssemblyDef dBadCam = d;
    dBadCam.vecPositions[0].strCamera = QStringLiteral("相机9");
    CHECK_FALSE(createAssemblyStation(&sol, QStringLiteral("装配3"), dBadCam, &chg, &strErr));
    CHECK(strErr.contains(QStringLiteral("相机9")));
    CHECK(solBytes(sol) == before2);
    AssemblyDef dBadPair = d;
    dBadPair.vecPositions.removeLast();   // 20261011 ZJH 只剩目标：点号配不成对
    CHECK_FALSE(createAssemblyStation(&sol, QStringLiteral("装配3"), dBadPair, &chg, &strErr));
    CHECK(solBytes(sol) == before2);
}

TEST_CASE("Q2e-T3 删除：只删自己与自己拥有的位置 / 记录工位；别的装配工位、普通工位不碰；不是装配工位、不存在都拒；审计一条") {
    CreateAuditCapture audit;
    Solution sol = createSolution();
    AssemblyDef d = defaultAssemblyDef({QStringLiteral("相机1")}, {});
    AsmSlot slot;
    slot.strName = QStringLiteral("读码");
    slot.nStage = 1;
    slot.strPosition = QStringLiteral("目标1");
    slot.strToolType = QStringLiteral("DataCode");
    slot.eMode = AsmSlotMode::Record;
    d.vecSlots << slot;
    AsmTableChange chg;
    QString strErr;
    REQUIRE_MESSAGE(createAssemblyStation(&sol, QStringLiteral("装配1"), d, &chg, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(createAssemblyStation(&sol, QStringLiteral("装配2"), defaultAssemblyDef({QStringLiteral("相机2")}, {}), &chg, &strErr), strErr.toStdString());
    const int nBefore = static_cast<int>(sol.stations.size());
    QStringList lstRemoved;
    REQUIRE_MESSAGE(removeAssemblyStation(&sol, QStringLiteral("装配1"), &lstRemoved, &strErr), strErr.toStdString());
    CHECK(sol.station(QStringLiteral("装配1")) == nullptr);
    for (const StationDef& st : sol.stations) {
        CHECK_FALSE(st.strName.startsWith(QStringLiteral("装配1·")));   // 20261011 ZJH 它的位置工位、记录工位都没了
    }
    CHECK(lstRemoved.contains(QStringLiteral("装配1")));
    CHECK(lstRemoved.size() == nBefore - static_cast<int>(sol.stations.size()));
    CHECK(sol.station(QStringLiteral("装配2")) != nullptr);   // 20261011 ZJH 别的装配工位与它的位置工位都在
    CHECK(sol.station(positionStationName(QStringLiteral("装配2"), QStringLiteral("目标1"))) != nullptr);
    CHECK(sol.station(QStringLiteral("检测A")) != nullptr);
    CHECK(audit.count(QStringLiteral("删除装配工位/装配1")) == 1);
    const QByteArray before = solBytes(sol);
    CHECK_FALSE(removeAssemblyStation(&sol, QStringLiteral("检测A"), &lstRemoved, &strErr));
    CHECK_FALSE(removeAssemblyStation(&sol, QStringLiteral("没有这个"), &lstRemoved, &strErr));
    CHECK(solBytes(sol) == before);
}

TEST_CASE("Q2e-T3 选项目录：现在能用的可选；后续段才有的灰掉并写明哪一段提供") {
    const QVector<AsmChoice> tpl = asmTemplateChoices();
    CHECK(choiceOf(tpl, QStringLiteral("guide")).bAvailable);
    CHECK(choiceOf(tpl, QStringLiteral("recheck")).bAvailable);
    // 20261013 ZJH Q9c-T6 贴装、拾取能选了（组合规则由向导模型按草稿判，见 TestAsmWizardModel 的 Q9c-T6 用例）
    for (const char* sz : {"pick", "place"}) {
        const AsmChoice c = choiceOf(tpl, QString::fromLatin1(sz));
        CHECK(c.bAvailable);
        CHECK(c.strWhyNot.isEmpty());
    }
    const QVector<AsmChoice> plat = asmPlatformChoices();
    CHECK(choiceOf(plat, QStringLiteral("xyd")).bAvailable);
    CHECK(choiceOf(plat, QStringLiteral("uvw")).bAvailable);   // 20261011 ZJH Q4-T6：UVW 模组、θXY 模组能选了
    CHECK(choiceOf(plat, QStringLiteral("dxy")).bAvailable);
    CHECK(choiceOf(plat, QStringLiteral("robot")).bAvailable);   // 20261012 ZJH Q9a：机械手（平面）能选了
    const QVector<AsmChoice> mount = asmMountChoices();
    CHECK(choiceOf(mount, QStringLiteral("fixed")).bAvailable);
    // 20261014 ZJH Q10b-T6 翻锚点：随动、眼在手上能选了（显示名同安装下拉）
    CHECK(choiceOf(mount, QStringLiteral("follow")).bAvailable);
    CHECK(choiceOf(mount, QStringLiteral("followRot")).bAvailable);
    CHECK(choiceOf(mount, QStringLiteral("followRot")).strLabel == mountText(AsmMount::FollowRot));
    const QVector<AsmChoice> trigNo = asmTriggerChoices(false);
    CHECK(choiceOf(trigNo, QStringLiteral("manual")).bAvailable);
    CHECK_FALSE(choiceOf(trigNo, QStringLiteral("plc")).bAvailable);
    CHECK(choiceOf(trigNo, QStringLiteral("plc")).strWhyNot.contains(QStringLiteral("通道")));
    // 20261018 ZJH Q13e-T5 翻锚点：数字 I/O 接上了——方案里没有 IO 设备时灰、说去方案的 io 段配一台；有就能选
    CHECK_FALSE(choiceOf(trigNo, QStringLiteral("io")).bAvailable);
    CHECK(choiceOf(trigNo, QStringLiteral("io")).strWhyNot.contains(QStringLiteral("IO 设备")));
    CHECK_FALSE(choiceOf(trigNo, QStringLiteral("io")).strWhyNot.contains(QStringLiteral("Q13")));
    CHECK(choiceOf(asmTriggerChoices(false, false, true), QStringLiteral("io")).bAvailable);
    CHECK(choiceOf(trigNo, QStringLiteral("robot")).strWhyNot.contains(QStringLiteral("文本通道")));   // 20261012 ZJH Q9a-T4 接上了：没文本通道时说文本通道
    CHECK(choiceOf(trigNo, QStringLiteral("opcua")).strWhyNot.contains(QStringLiteral("Q15")));
    // 20261102 ZJH 第 3 刀 P3：「PLC · BV 兼容」随 BV 删了，目录里不再有这一项
    CHECK(std::none_of(trigNo.begin(), trigNo.end(), [](const AsmChoice& c) { return c.strId == QStringLiteral("bv"); }));
    CHECK(choiceOf(asmTriggerChoices(true), QStringLiteral("plc")).bAvailable);
    CHECK(choiceOf(asmMotionChoices(false), QStringLiteral("sim")).bAvailable);
    CHECK_FALSE(choiceOf(asmMotionChoices(false), QStringLiteral("plc")).bAvailable);
    CHECK(choiceOf(asmMotionChoices(true), QStringLiteral("plc")).bAvailable);
}

// ———————————————————————————————————————————————————————————————————————————
// 20261011 ZJH Q2e-T4 向导改设置（applyAssemblySettings）：向导建完工位后回第 1 步改，改动当场写进方案
// ———————————————————————————————————————————————————————————————————————————

namespace {

// 20261011 ZJH 建一个「装配1」（相机1 两行）并交回向导手上那份定义（建完从方案读回来的）
AssemblyDef createForSettings(Solution* pSol) {
    AsmTableChange chg;
    QString strErr;
    REQUIRE_MESSAGE(createAssemblyStation(pSol, QStringLiteral("装配1"), defaultAssemblyDef({QStringLiteral("相机1"), QStringLiteral("相机2")}, {}), &chg, &strErr),
                    strErr.toStdString());
    AssemblyDef wiz;
    REQUIRE_MESSAGE(assemblyDefOf(*pSol->station(QStringLiteral("装配1")), &wiz, &strErr), strErr.toStdString());
    REQUIRE(wiz.vecPositions.size() == 2);   // 20261011 ZJH 下面按下标改行
    return wiz;
}

}   // namespace

TEST_CASE("Q2e-T4 向导改设置：位置表、平台轴向、运动种类与通道、PLC 触发开关与通道、可选工段取向导的；品种、超限、基址、卡槽取方案现行那份；位置表变了走改表那条路；设置审计一条") {
    CreateAuditCapture audit;
    Solution sol = createSolution();
    AssemblyDef wiz = createForSettings(&sol);
    QString strErr;
    // 20261011 ZJH 向导开着的时候，方案里这个工位被别处改了：挂了卡槽、换了品种（不归向导管）、改了超限与基址（20261106 ZJH 现场简化 P5 起归向导管：取向导的）
    AsmSlot slot;
    slot.strName = QStringLiteral("读码");
    slot.nStage = 1;
    slot.strPosition = QStringLiteral("对象1");
    slot.strToolType = QStringLiteral("DataCode");
    slot.eMode = AsmSlotMode::Record;
    AsmSlotChange slotChg;
    REQUIRE_MESSAGE(applySlotTable(&sol, QStringLiteral("装配1"), {slot}, &slotChg, &strErr), strErr.toStdString());
    AssemblyDef cur;
    REQUIRE(assemblyDefOf(*sol.station(QStringLiteral("装配1")), &cur, &strErr));
    cur.lstProducts = {QStringLiteral("品种1"), QStringLiteral("品种2")};
    cur.nProduct = 1;
    cur.limits.dMaxX = 3.0;
    cur.motion.nBase = 200;
    storeAssemblyDef(sol.station(QStringLiteral("装配1")), cur);
    // 20261011 ZJH 向导改：加一对位置（点 2，相机2）、Y 轴向反过来、运动走 PLC、PLC 触发开、关掉闭环段
    AsmPosition t2;
    t2.strName = QStringLiteral("目标2");
    t2.strCamera = QStringLiteral("相机2");
    t2.eRole = AsmRole::Target;
    t2.nPoint = 2;
    AsmPosition o2 = t2;
    o2.strName = QStringLiteral("对象2");
    o2.eRole = AsmRole::Object;
    wiz.vecPositions << t2 << o2;
    wiz.platform.sign.nY = -wiz.platform.sign.nY;
    wiz.motion.eKind = AsmMotionKind::Plc;
    wiz.motion.strChannel = QStringLiteral("PLC1");
    wiz.plc.bEnabled = true;
    wiz.plc.strChannel = QStringLiteral("PLC1");
    wiz.sections.bLoop = false;
    wiz.limits.dMaxX = 7.0;   // 20261106 ZJH 现场简化 P5：④ 改的超限
    wiz.plc.nBase = 300;      // 20261106 ZJH 现场简化 P5：⑤ 改的两个基址
    wiz.motion.nBase = 300;
    AsmTableChange chg;
    REQUIRE_MESSAGE(applyAssemblySettings(&sol, QStringLiteral("装配1"), wiz, &chg, &strErr), strErr.toStdString());
    AssemblyDef got;
    REQUIRE(assemblyDefOf(*sol.station(QStringLiteral("装配1")), &got, &strErr));
    // 20261011 ZJH 归向导管的：取向导的
    CHECK(got.vecPositions.size() == 4);
    CHECK(got.platform.sign.nY == wiz.platform.sign.nY);
    CHECK(got.motion.eKind == AsmMotionKind::Plc);
    CHECK(got.motion.strChannel == QStringLiteral("PLC1"));
    CHECK(got.plc.bEnabled);
    CHECK(got.plc.strChannel == QStringLiteral("PLC1"));
    CHECK_FALSE(got.sections.bLoop);
    CHECK(got.limits.dMaxX == doctest::Approx(7.0));   // 20261106 ZJH 现场简化 P5：超限、基址归向导管了（方案里别处改的 3.0 / 200 让位）
    CHECK(got.plc.nBase == 300);
    CHECK(got.motion.nBase == 300);
    // 20261011 ZJH 不归向导管的：方案现行那份（向导手上那份是旧的：一个品种、没有卡槽）
    CHECK(got.lstProducts.size() == 2);
    CHECK(got.nProduct == 1);
    REQUIRE(got.vecSlots.size() == 1);
    CHECK(got.vecSlots.first().strName == QStringLiteral("读码"));
    // 20261011 ZJH 位置表变了走改表那条路：新位置工位建了、主干跟上（没有闭环段）
    CHECK(sol.station(positionStationName(QStringLiteral("装配1"), QStringLiteral("目标2"))) != nullptr);
    CHECK(chg.lstAdded.size() == 2);
    CHECK_MESSAGE(trunkMatches(sol.station(QStringLiteral("装配1"))->flow, got, &strErr), strErr.toStdString());
    CHECK(audit.count(QStringLiteral("装配工位设置/装配1")) == 1);
}

TEST_CASE("Q2e-T4 设置与位置表都没变（向导原样再交一次）：不记设置审计，也不记「拍照位置表」审计") {
    CreateAuditCapture audit;
    Solution sol = createSolution();
    const AssemblyDef wiz = createForSettings(&sol);
    const int nTable = audit.count(QStringLiteral("拍照位置表/装配1"));   // 20261011 ZJH 新建时那一条
    AsmTableChange chg;
    QString strErr;
    REQUIRE_MESSAGE(applyAssemblySettings(&sol, QStringLiteral("装配1"), wiz, &chg, &strErr), strErr.toStdString());
    CHECK(audit.count(QStringLiteral("拍照位置表/装配1")) == nTable);
    CHECK(audit.count(QStringLiteral("装配工位设置/装配1")) == 0);
}

TEST_CASE("Q2e-T4 改设置失败方案逐字节不变：不是装配工位、工位不在、PLC 触发开着没填通道、相机不在") {
    Solution sol = createSolution();
    const AssemblyDef wiz = createForSettings(&sol);
    const QByteArray before = solBytes(sol);
    AsmTableChange chg;
    QString strErr;
    CHECK_FALSE(applyAssemblySettings(&sol, QStringLiteral("检测A"), wiz, &chg, &strErr));
    CHECK_FALSE(applyAssemblySettings(&sol, QStringLiteral("没有这个"), wiz, &chg, &strErr));
    AssemblyDef bad = wiz;
    bad.plc.bEnabled = true;
    bad.plc.strChannel.clear();
    CHECK_FALSE(applyAssemblySettings(&sol, QStringLiteral("装配1"), bad, &chg, &strErr));
    AssemblyDef badCam = wiz;
    badCam.vecPositions[0].strCamera = QStringLiteral("相机9");
    CHECK_FALSE(applyAssemblySettings(&sol, QStringLiteral("装配1"), badCam, &chg, &strErr));
    CHECK(strErr.contains(QStringLiteral("相机9")));
    CHECK(solBytes(sol) == before);
}

TEST_CASE("Q2e 评审 I1 复检段没生成时不能挂贴后质检卡槽：定义校验拒并点名卡槽；向导关复检（已挂阶段 4 卡槽）拒、方案不动；阶段板挂阶段 4 卡槽拒") {
    AsmSlot s;   // 20261011 ZJH 一个贴后质检卡槽（阶段 4，挂对象位置）
    s.strName = QStringLiteral("缺陷");
    s.nStage = 4;
    s.strPosition = QStringLiteral("对象1");
    s.strToolType = QStringLiteral("Blob");
    s.eMode = AsmSlotMode::Record;
    // 20261011 ZJH ① 定义校验
    AssemblyDef d = defaultAssemblyDef({QStringLiteral("相机1")}, {});
    for (AsmPosition& p : d.vecPositions) p.strStation = positionStationName(QStringLiteral("装配1"), p.strName);
    d.vecSlots << s;
    QString strErr;
    CHECK_MESSAGE(d.validate(&strErr), strErr.toStdString());   // 20261011 ZJH 复检段在：合法
    d.sections.bRecheck = false;
    CHECK_FALSE(d.validate(&strErr));
    CHECK(strErr.contains(QStringLiteral("缺陷")));
    CHECK(strErr.contains(QStringLiteral("复检")));
    // 20261011 ZJH ② 向导关复检：已挂着阶段 4 卡槽 → 拒、方案不动
    Solution sol = createSolution();
    AssemblyDef dd = defaultAssemblyDef({QStringLiteral("相机1")}, {});
    dd.vecSlots << s;
    AsmTableChange chg;
    REQUIRE_MESSAGE(createAssemblyStation(&sol, QStringLiteral("装配1"), dd, &chg, &strErr), strErr.toStdString());
    AssemblyDef wiz;
    REQUIRE(assemblyDefOf(*sol.station(QStringLiteral("装配1")), &wiz, &strErr));
    wiz.sections.bRecheck = false;
    const QByteArray before = solBytes(sol);
    CHECK_FALSE(applyAssemblySettings(&sol, QStringLiteral("装配1"), wiz, &chg, &strErr));
    CHECK(strErr.contains(QStringLiteral("缺陷")));
    CHECK(solBytes(sol) == before);
    // 20261011 ZJH ③ 复检关着的工位：阶段板挂阶段 4 卡槽 → 拒、方案不动
    Solution sol2 = createSolution();
    AssemblyDef d3 = defaultAssemblyDef({QStringLiteral("相机1")}, {});
    d3.sections.bRecheck = false;
    REQUIRE_MESSAGE(createAssemblyStation(&sol2, QStringLiteral("装配1"), d3, &chg, &strErr), strErr.toStdString());
    const QByteArray before2 = solBytes(sol2);
    AsmSlotChange sc;
    CHECK_FALSE(applySlotTable(&sol2, QStringLiteral("装配1"), {s}, &sc, &strErr));
    CHECK(solBytes(sol2) == before2);
}

TEST_CASE("Q2e 评审 I3 新建时挂卡槽失败（记录工位名被外来普通工位占着）：方案逐字节不变、没有留下半个装配工位") {
    Solution sol = createSolution();
    StationDef squat;   // 20261011 ZJH 外来普通工位，名字正好是要建的记录工位名
    squat.strName = recordStationName(QStringLiteral("装配1"), QStringLiteral("对象1"));
    sol.stations.push_back(squat);
    AssemblyDef d = defaultAssemblyDef({QStringLiteral("相机1")}, {});
    AsmSlot s;   // 20261011 ZJH 只记录的卡槽：挂进记录工位
    s.strName = QStringLiteral("读码");
    s.nStage = 1;
    s.strPosition = QStringLiteral("对象1");
    s.strToolType = QStringLiteral("DataCode");
    s.eMode = AsmSlotMode::Record;
    d.vecSlots << s;
    const QByteArray before = solBytes(sol);
    AsmTableChange chg;
    QString strErr;
    CHECK_FALSE(createAssemblyStation(&sol, QStringLiteral("装配1"), d, &chg, &strErr));
    CHECK(strErr.contains(squat.strName));
    CHECK(solBytes(sol) == before);
    CHECK(sol.station(QStringLiteral("装配1")) == nullptr);
}

TEST_CASE("Q2e 评审 B-I2 向导管的设置一样就是一样：位置表、轴向、运动种类与通道、PLC 触发开关与通道、可选工段任一不同都算变了；向导不管的字段不同不算") {
    Solution sol = createSolution();
    const AssemblyDef a = createForSettings(&sol);
    AssemblyDef b = a;
    CHECK(sameAssemblySettings(a, b));
    b.lstProducts << QStringLiteral("品种9");   // 20261011 ZJH 向导不管：不算变（20261106 ZJH 超限、基址 P5 起归向导管，挪到下面「算变」）
    CHECK(sameAssemblySettings(a, b));
    auto changed = [&a](const std::function<void(AssemblyDef&)>& fn) {
        AssemblyDef c = a;
        fn(c);
        return !sameAssemblySettings(a, c);
    };
    CHECK(changed([](AssemblyDef& c) { c.vecPositions[0].strCamera = QStringLiteral("相机2"); }));
    CHECK(changed([](AssemblyDef& c) { c.vecPositions[1].strName = QStringLiteral("对象X"); }));
    CHECK(changed([](AssemblyDef& c) { c.vecPositions[1].nPoint = 2; }));
    CHECK(changed([](AssemblyDef& c) { c.vecPositions.removeLast(); }));
    CHECK(changed([](AssemblyDef& c) { c.platform.sign.nY = -c.platform.sign.nY; }));
    CHECK(changed([](AssemblyDef& c) { c.motion.eKind = AsmMotionKind::Plc; }));
    CHECK(changed([](AssemblyDef& c) { c.motion.strChannel = QStringLiteral("PLC1"); }));
    CHECK(changed([](AssemblyDef& c) { c.plc.bEnabled = !c.plc.bEnabled; }));
    CHECK(changed([](AssemblyDef& c) { c.plc.strChannel = QStringLiteral("PLC2"); }));
    CHECK(changed([](AssemblyDef& c) { c.sections.bLoop = false; }));
    CHECK(changed([](AssemblyDef& c) { c.sections.bRecheck = false; }));
    // 20261106 ZJH 现场简化 P4 / P5：倍率、超限、两个基址只改一项也算变（原来只改它们的提交被当成没改、不生效）
    CHECK(changed([](AssemblyDef& c) { c.plc.nIntExp = 2; }));
    CHECK(changed([](AssemblyDef& c) { c.limits.dMaxX = 9.0; }));
    CHECK(changed([](AssemblyDef& c) { c.limits.dMinD = -9.0; }));
    CHECK(changed([](AssemblyDef& c) { c.motion.nBase = 300; }));
    CHECK(changed([](AssemblyDef& c) { c.plc.nBase = 300; }));
}

// ============================================================================
// 20261011 ZJH Q4-T6 向导改设置带物理平台（设计 docs/superpowers/specs/2026-10-11-quartz-q4-platform-kin-design.md §3）
// ============================================================================

TEST_CASE("Q4-T6 向导改设置带物理平台：UVW 构型 / 滑块 / 连接点 / σ / 允许转角、θXY 轴向取向导的；比较认得出任一变化；审计一句话写平台构型") {
    CreateAuditCapture audit;
    Solution sol = createSolution();
    const AssemblyDef wiz = createForSettings(&sol);
    QString strErr;
    // 20261011 ZJH 改成 UVW XY1Y2 移动滑块，X 轴 σ 反向、允许转角 5°
    AssemblyDef u = wiz;
    u.stage.eKind = quartz::align::StageKind::Uvw;
    u.stage.uvw = quartz::align::uvwDefaultParam(quartz::align::UvwLayout::XY1Y2);
    u.stage.uvw.eSlider = quartz::align::UvwSlider::Moving;
    u.stage.uvw.arrAxis[0].nSigma = -1;
    u.stage.uvw.dMaxDeg = 5.0;
    u.platform.sign = quartz::align::AxisSign{1, 1, 1};
    CHECK_FALSE(sameAssemblySettings(wiz, u));
    AsmTableChange chg;
    REQUIRE_MESSAGE(applyAssemblySettings(&sol, QStringLiteral("装配1"), u, &chg, &strErr), strErr.toStdString());
    AssemblyDef got;
    REQUIRE(assemblyDefOf(*sol.station(QStringLiteral("装配1")), &got, &strErr));
    CHECK(got.stage.eKind == quartz::align::StageKind::Uvw);
    CHECK(got.stage.uvw.eLayout == quartz::align::UvwLayout::XY1Y2);
    CHECK(got.stage.uvw.eSlider == quartz::align::UvwSlider::Moving);
    CHECK(got.stage.uvw.arrAxis[0].nSigma == -1);
    CHECK(got.stage.uvw.dMaxDeg == 5.0);
    CHECK(got.platform.sign.nY == 1);
    CHECK(audit.count(QStringLiteral("UVW(XY1Y2")) == 1);   // 20261011 ZJH 审计写构型
    CHECK(sameAssemblySettings(got, u));
    // 20261011 ZJH 比较：物理平台任一字段变了都算变
    auto changed = [&got](const std::function<void(AssemblyDef&)>& fn) {
        AssemblyDef c = got;
        fn(c);
        return !sameAssemblySettings(got, c);
    };
    CHECK(changed([](AssemblyDef& c) { c.stage.eKind = quartz::align::StageKind::Dxy; }));
    CHECK(changed([](AssemblyDef& c) { c.stage.uvw.eLayout = quartz::align::UvwLayout::X1X2Y1Y2; }));
    CHECK(changed([](AssemblyDef& c) { c.stage.uvw.eSlider = quartz::align::UvwSlider::Fixed; }));
    CHECK(changed([](AssemblyDef& c) { c.stage.uvw.arrAxis[2].vLink.dY = 80.0; }));
    CHECK(changed([](AssemblyDef& c) { c.stage.uvw.arrAxis[1].nSigma = -1; }));
    CHECK(changed([](AssemblyDef& c) { c.stage.uvw.dMaxDeg = 7.0; }));
    CHECK(changed([](AssemblyDef& c) { c.stage.uvw.dAgreeMm = 0.07; }));
    // 20261011 ZJH 改成 θXY（物理轴向 θ 反向）
    AssemblyDef d = got;
    d.stage.eKind = quartz::align::StageKind::Dxy;
    d.stage.dxySign = quartz::align::AxisSign{1, -1, 1};
    REQUIRE_MESSAGE(applyAssemblySettings(&sol, QStringLiteral("装配1"), d, &chg, &strErr), strErr.toStdString());
    AssemblyDef got2;
    REQUIRE(assemblyDefOf(*sol.station(QStringLiteral("装配1")), &got2, &strErr));
    CHECK(got2.stage.eKind == quartz::align::StageKind::Dxy);
    CHECK(got2.stage.dxySign.nD == 1);
    CHECK(audit.count(QStringLiteral("θXY")) >= 1);
    AssemblyDef d2 = got2;
    d2.stage.dxySign.nX = -1;
    CHECK_FALSE(sameAssemblySettings(got2, d2));
}

// ============================================================================
// 20261012 ZJH Q4 整分支评审修正（B-4）
// ============================================================================

TEST_CASE("Q4R-B4 向导改设置：UVW 只改一根轴的方向 σ、只改一个连接点坐标、只改四轴门限——各记一条「装配工位设置」审计并写出各轴；新建 UVW 工位的审计带平台") {
    CreateAuditCapture audit;
    Solution sol = createSolution();
    const AssemblyDef wiz = createForSettings(&sol);
    QString strErr;
    AsmTableChange chg;
    AssemblyDef u = wiz;   // 20261012 ZJH 先改成四轴 UVW
    u.stage.eKind = quartz::align::StageKind::Uvw;
    u.stage.uvw = quartz::align::uvwDefaultParam(quartz::align::UvwLayout::X1X2Y1Y2);
    u.platform.sign = quartz::align::AxisSign{1, 1, 1};
    REQUIRE_MESSAGE(applyAssemblySettings(&sol, QStringLiteral("装配1"), u, &chg, &strErr), strErr.toStdString());
    const QString strKey = QStringLiteral("装配工位设置/装配1");
    const int n0 = audit.count(strKey);
    // 20261012 ZJH ① 只改 X1 的 σ：原来审计一句话只写构型 / 滑块 / 允许转角，改前改后相同就不记
    AssemblyDef s1 = u;
    s1.stage.uvw.arrAxis[0].nSigma = -1;
    REQUIRE_MESSAGE(applyAssemblySettings(&sol, QStringLiteral("装配1"), s1, &chg, &strErr), strErr.toStdString());
    CHECK(audit.count(strKey) == n0 + 1);
    INFO(audit.last(strKey).toStdString());
    CHECK(audit.last(strKey).contains(QStringLiteral("X1(")));
    // 20261012 ZJH ② 只改 Y1 连接点的 y（差 0.0001 mm 也要认得出）
    AssemblyDef s2 = s1;
    s2.stage.uvw.arrAxis[2].vLink.dY += 0.0001;
    REQUIRE_MESSAGE(applyAssemblySettings(&sol, QStringLiteral("装配1"), s2, &chg, &strErr), strErr.toStdString());
    CHECK(audit.count(strKey) == n0 + 2);
    // 20261012 ZJH ③ 只改四轴门限
    AssemblyDef s3 = s2;
    s3.stage.uvw.dAgreeMm = 0.07;
    REQUIRE_MESSAGE(applyAssemblySettings(&sol, QStringLiteral("装配1"), s3, &chg, &strErr), strErr.toStdString());
    CHECK(audit.count(strKey) == n0 + 3);
    CHECK(audit.last(strKey).contains(QStringLiteral("门限")));
    // 20261012 ZJH ④ 新建 UVW 工位：审计带平台（原来只写位置表）
    Solution sol2 = createSolution();
    AssemblyDef dn = defaultAssemblyDef({QStringLiteral("相机1"), QStringLiteral("相机2")}, {});
    dn.stage.eKind = quartz::align::StageKind::Uvw;
    dn.stage.uvw = quartz::align::uvwDefaultParam(quartz::align::UvwLayout::X1X2Y);
    dn.platform.sign = quartz::align::AxisSign{1, 1, 1};
    REQUIRE_MESSAGE(createAssemblyStation(&sol2, QStringLiteral("装配9"), dn, &chg, &strErr), strErr.toStdString());
    CHECK(audit.last(QStringLiteral("新建装配工位/装配9")).contains(QStringLiteral("UVW(")));
}

// ============================================================================
// 20261012 ZJH Q9a-T1 向导改设置带机械手平台（设计 docs/superpowers/specs/2026-10-12-quartz-q9a-robot-stage-design.md §1.3）
// ============================================================================

TEST_CASE("Q9a-T1 settings with a robot stage: signs, base and range come from the wizard; any change counts as changed; the audit line names the robot and its range") {
    CreateAuditCapture audit;
    Solution sol = createSolution();
    const AssemblyDef wiz = createForSettings(&sol);
    QString strErr;
    AsmTableChange chg;
    AssemblyDef r = wiz;   // 20261012 ZJH 改成机械手
    r.stage.eKind = quartz::align::StageKind::Robot;
    r.stage.robot.sign = quartz::align::AxisSign{1, 1, -1};
    r.stage.robot.vBase = quartz::align::Vec2{-300.0, 12.5};
    r.stage.robot.dRMin = 150.0;
    r.stage.robot.dRMax = 520.0;
    r.platform.sign = quartz::align::AxisSign{1, 1, 1};
    r.motion.eKind = AsmMotionKind::Sim;
    REQUIRE_MESSAGE(applyAssemblySettings(&sol, QStringLiteral("装配1"), r, &chg, &strErr), strErr.toStdString());
    AssemblyDef got;
    REQUIRE(assemblyDefOf(*sol.station(QStringLiteral("装配1")), &got, &strErr));
    CHECK(got.stage.eKind == quartz::align::StageKind::Robot);
    CHECK(got.stage.robot.sign.nY == 1);
    CHECK(got.stage.robot.vBase.dY == 12.5);
    CHECK(got.stage.robot.dRMax == 520.0);
    CHECK(audit.count(QStringLiteral("机械手 X+ Y+ Rz−")) == 1);   // 20261012 ZJH 审计写控制器方向
    CHECK(audit.count(QStringLiteral("范围 150–520 mm")) == 1);     // 20261012 ZJH 与工作范围
    CHECK(sameAssemblySettings(got, r));
    // 20261012 ZJH 比较：机械手任一字段变了都算变
    auto changed = [&got](const std::function<void(AssemblyDef&)>& fn) {
        AssemblyDef c = got;
        fn(c);
        return !sameAssemblySettings(got, c);
    };
    CHECK(changed([](AssemblyDef& c) { c.stage.robot.sign.nX = -1; }));
    CHECK(changed([](AssemblyDef& c) { c.stage.robot.sign.nD = 1; }));
    CHECK(changed([](AssemblyDef& c) { c.stage.robot.vBase.dX = -299.0; }));
    CHECK(changed([](AssemblyDef& c) { c.stage.robot.vBase.dY = 0.0; }));
    CHECK(changed([](AssemblyDef& c) { c.stage.robot.dRMin = 100.0; }));
    CHECK(changed([](AssemblyDef& c) { c.stage.robot.dRMax = 600.0; }));
}

TEST_CASE("Q9a-T2 settings with robot motion: the protocol comes from the wizard and any protocol change counts as changed; settings audit names the robot channel") {
    CreateAuditCapture audit;
    Solution sol = createSolution();
    const AssemblyDef wiz = createForSettings(&sol);
    QString strErr;
    AsmTableChange chg;
    AssemblyDef r = wiz;   // 20261012 ZJH 改成机械手平台 + 机械手运动输出
    r.stage.eKind = quartz::align::StageKind::Robot;
    r.platform.sign = quartz::align::AxisSign{1, 1, 1};
    r.motion.eKind = AsmMotionKind::Robot;
    r.motion.strChannel = QStringLiteral("arm1");
    r.motion.robot.strMove = QStringLiteral("P {x} {y} {rz}");
    r.motion.robot.bWaitDone = false;
    REQUIRE_MESSAGE(applyAssemblySettings(&sol, QStringLiteral("装配1"), r, &chg, &strErr), strErr.toStdString());
    AssemblyDef got;
    REQUIRE(assemblyDefOf(*sol.station(QStringLiteral("装配1")), &got, &strErr));
    CHECK(got.motion.eKind == AsmMotionKind::Robot);
    CHECK(got.motion.robot.strMove == QStringLiteral("P {x} {y} {rz}"));
    CHECK_FALSE(got.motion.robot.bWaitDone);
    CHECK(audit.count(QStringLiteral("机械手(arm1：模板「P {x} {y} {rz}」 轮询到位")) == 1);   // 20261012 ZJH Q9a 评审 B-I3：审计带协议摘要
    CHECK(sameAssemblySettings(got, r));
    AssemblyDef c = got;   // 20261012 ZJH 只改协议里向导管的一项也算变
    c.motion.robot.dZ = 12.0;
    CHECK_FALSE(sameAssemblySettings(got, c));
    // 20261012 ZJH 不走机械手时协议不算（老方案里残留的协议字段不让「没变」判成变了）
    AssemblyDef p = got;
    p.motion.eKind = AsmMotionKind::Sim;
    AssemblyDef q = p;
    q.motion.robot.dZ = 99.0;
    CHECK(sameAssemblySettings(p, q));
}

// 20261012 ZJH Q9a-T3 运动输出目录：机械手（文本协议）要机械手平台 + 文本通道，原因先说平台
TEST_CASE("Q9a-T3 motion choices: robot (text protocol) needs the robot platform and a text channel; the reason names the platform first, then the channel; PLC still looks only at word channels") {
    const AsmChoice none = choiceOf(asmMotionChoices(true, false, false), QStringLiteral("robot"));
    CHECK_FALSE(none.bAvailable);
    CHECK(none.strWhyNot.contains(QStringLiteral("运控平台")));
    const AsmChoice noCh = choiceOf(asmMotionChoices(true, false, true), QStringLiteral("robot"));
    CHECK_FALSE(noCh.bAvailable);
    CHECK(noCh.strWhyNot.contains(QStringLiteral("文本通道")));
    const AsmChoice noStage = choiceOf(asmMotionChoices(false, true, false), QStringLiteral("robot"));
    CHECK_FALSE(noStage.bAvailable);
    CHECK(noStage.strWhyNot.contains(QStringLiteral("运控平台")));
    CHECK(choiceOf(asmMotionChoices(false, true, true), QStringLiteral("robot")).bAvailable);
    CHECK_FALSE(choiceOf(asmMotionChoices(false, true, true), QStringLiteral("plc")).bAvailable);
    CHECK(choiceOf(asmMotionChoices(true, true, true), QStringLiteral("plc")).bAvailable);
}

// 20261012 ZJH Q9a-T4 触发目录与建工位设置：机器人请求要文本通道；设置带上通道与模板、改了算变、审计点名
TEST_CASE("Q9a-T4 trigger choices and settings: robot request needs a text channel; settings carry its channel and templates, the wizard-managed change counts while it is on, and the audit names it") {
    CHECK_FALSE(choiceOf(asmTriggerChoices(true, false), QStringLiteral("robot")).bAvailable);
    CHECK(choiceOf(asmTriggerChoices(true, false), QStringLiteral("robot")).strWhyNot.contains(QStringLiteral("文本通道")));
    CHECK(choiceOf(asmTriggerChoices(false, true), QStringLiteral("robot")).bAvailable);
    CHECK_FALSE(choiceOf(asmTriggerChoices(false, true), QStringLiteral("plc")).bAvailable);
    CreateAuditCapture audit;
    Solution sol = createSolution();
    const AssemblyDef wiz = createForSettings(&sol);
    QString strErr;
    AsmTableChange chg;
    AssemblyDef r = wiz;
    r.robotReq.bEnabled = true;
    r.robotReq.strChannel = QStringLiteral("arm2");
    r.robotReq.strOk = QStringLiteral("OK {cmd} {part}");
    REQUIRE_MESSAGE(applyAssemblySettings(&sol, QStringLiteral("装配1"), r, &chg, &strErr), strErr.toStdString());
    AssemblyDef got;
    REQUIRE(assemblyDefOf(*sol.station(QStringLiteral("装配1")), &got, &strErr));
    CHECK(got.robotReq == r.robotReq);
    CHECK(audit.count(QStringLiteral("机器人请求(arm2：关键字「REQ」 成功「OK {cmd} {part}」")) == 1);   // 20261012 ZJH Q9a 评审 B-I3：审计带模板
    CHECK(sameAssemblySettings(got, r));
    AssemblyDef c = got;   // 20261012 ZJH 开着时换通道算变
    c.robotReq.strChannel = QStringLiteral("arm3");
    CHECK_FALSE(sameAssemblySettings(got, c));
    c = got;               // 20261012 ZJH Q9a 评审 B-M3：模板不归向导管（只在方案里改），改了不算向导的改动
    c.robotReq.strNg = QStringLiteral("NG {cmd}");
    CHECK(sameAssemblySettings(got, c));
    AssemblyDef p = got;   // 20261012 ZJH 关着时其余字段不算（JSON 不存）
    p.robotReq.bEnabled = false;
    AssemblyDef q = p;
    q.robotReq.strOk = QStringLiteral("X {cmd}");
    CHECK(sameAssemblySettings(p, q));
    CHECK_FALSE(sameAssemblySettings(got, p));   // 20261012 ZJH 开关本身算变
    CHECK_FALSE(sameAssemblySettings(p, got));   // 20261012 ZJH 反过来也算变（关着的一方不能放过开着的一方）
}

// 20261012 ZJH Q9a 整分支评审修正（第 1 批）A-I2：文本通道一条只给一个用处——跨装配工位
TEST_CASE("Q9a review A-I2 text channel claims: across assembly stations every text channel has one use - motion / motion, motion / request and request / request clashes name both uses; distinct channels, closed requests, PLC motion and blank names do not claim") {
    AssemblyDef a;   // 20261012 ZJH 装配1：机械手运动输出 arm1
    a.motion.eKind = AsmMotionKind::Robot;
    a.motion.strChannel = QStringLiteral("arm1");
    AssemblyDef b;   // 20261012 ZJH 装配2：机械手运动输出 arm2
    b.motion.eKind = AsmMotionKind::Robot;
    b.motion.strChannel = QStringLiteral("arm2");
    QString strErr;   // 20261012 ZJH 原因
    CHECK(asmCheckTextChannelClaims({{QStringLiteral("装配1"), a}, {QStringLiteral("装配2"), b}}, &strErr));
    b.motion.strChannel = QStringLiteral(" arm1 ");   // 20261012 ZJH 首尾空白同一条
    CHECK_FALSE(asmCheckTextChannelClaims({{QStringLiteral("装配1"), a}, {QStringLiteral("装配2"), b}}, &strErr));
    CHECK(strErr.contains(QStringLiteral("arm1")));
    CHECK(strErr.contains(QStringLiteral("装配1 的机械手运动输出")));
    CHECK(strErr.contains(QStringLiteral("装配2 的机械手运动输出")));
    b.motion.eKind = AsmMotionKind::Sim;   // 20261012 ZJH 装配2 的机器人请求用 arm1
    b.robotReq.bEnabled = true;
    b.robotReq.strChannel = QStringLiteral("arm1");
    CHECK_FALSE(asmCheckTextChannelClaims({{QStringLiteral("装配1"), a}, {QStringLiteral("装配2"), b}}, &strErr));
    CHECK(strErr.contains(QStringLiteral("装配2 的机器人请求")));
    AssemblyDef c;   // 20261012 ZJH 两个工位的机器人请求同一条
    c.robotReq.bEnabled = true;
    c.robotReq.strChannel = QStringLiteral("arm3");
    AssemblyDef e = c;
    CHECK_FALSE(asmCheckTextChannelClaims({{QStringLiteral("装配3"), c}, {QStringLiteral("装配4"), e}}, &strErr));
    CHECK(strErr.contains(QStringLiteral("装配3 的机器人请求")));
    CHECK(strErr.contains(QStringLiteral("装配4 的机器人请求")));
    e.robotReq.bEnabled = false;   // 20261012 ZJH 关着的请求不占
    CHECK(asmCheckTextChannelClaims({{QStringLiteral("装配3"), c}, {QStringLiteral("装配4"), e}}, &strErr));
    AssemblyDef p;   // 20261012 ZJH PLC 运动输出不占文本通道（字读写另由组合根核）
    p.motion.eKind = AsmMotionKind::Plc;
    p.motion.strChannel = QStringLiteral("arm3");
    CHECK(asmCheckTextChannelClaims({{QStringLiteral("装配3"), c}, {QStringLiteral("装配5"), p}}, &strErr));
    AssemblyDef blank;   // 20261012 ZJH 空名不算（定义校验另管）
    blank.motion.eKind = AsmMotionKind::Robot;
    blank.motion.strChannel = QStringLiteral(" ");
    CHECK(asmCheckTextChannelClaims({{QStringLiteral("x"), blank}, {QStringLiteral("y"), blank}}, &strErr));
}

// 20261012 ZJH Q9a 整分支评审修正（第 2 批）B-I3 / B-M3：只改机械手协议也记审计；合并只取向导管的协议字段
TEST_CASE("Q9a review B-I3 / B-M3 settings with robot motion: a protocol-only change (Z, template, arrival mode) is audited with the new value; fields the wizard does not manage keep the solution's value") {
    CreateAuditCapture audit;
    Solution sol = createSolution();
    const AssemblyDef wiz = createForSettings(&sol);
    QString strErr;
    AsmTableChange chg;
    AssemblyDef r = wiz;   // 20261012 ZJH 机械手平台 + 机械手运动输出 + 机器人请求
    r.stage.eKind = quartz::align::StageKind::Robot;
    r.platform.sign = quartz::align::AxisSign{1, 1, 1};
    r.motion.eKind = AsmMotionKind::Robot;
    r.motion.strChannel = QStringLiteral("arm1");
    r.robotReq.bEnabled = true;
    r.robotReq.strChannel = QStringLiteral("arm2");
    REQUIRE_MESSAGE(applyAssemblySettings(&sol, QStringLiteral("装配1"), r, &chg, &strErr), strErr.toStdString());
    const QString strKey = QStringLiteral("装配工位设置/装配1");   // 20261012 ZJH 设置审计的键
    const int nAudit0 = audit.count(strKey);
    // 20261012 ZJH 只改 Z / 只改模板 / 只改到位方式：各记一条，写出新值
    AssemblyDef z = r;
    z.motion.robot.dZ = 12.5;
    REQUIRE_MESSAGE(applyAssemblySettings(&sol, QStringLiteral("装配1"), z, &chg, &strErr), strErr.toStdString());
    CHECK(audit.count(strKey) == nAudit0 + 1);
    CHECK(audit.count(QStringLiteral("Z 12.5")) == 1);
    AssemblyDef t = z;
    t.motion.robot.strMove = QStringLiteral("MOVEL {x},{y},{rz}");
    REQUIRE_MESSAGE(applyAssemblySettings(&sol, QStringLiteral("装配1"), t, &chg, &strErr), strErr.toStdString());
    CHECK(audit.count(strKey) == nAudit0 + 2);
    CHECK(audit.count(QStringLiteral("模板「MOVEL {x},{y},{rz}」")) == 1);
    AssemblyDef w = t;
    w.motion.robot.bWaitDone = false;
    REQUIRE_MESSAGE(applyAssemblySettings(&sol, QStringLiteral("装配1"), w, &chg, &strErr), strErr.toStdString());
    CHECK(audit.count(strKey) == nAudit0 + 3);
    CHECK(audit.count(QStringLiteral("」 轮询到位")) == 1);
    // 20261012 ZJH 方案里别处改了向导不管的字段（应答关键字、请求模板）；向导手上那份是旧的、只改了 Ry：合并后别处改的留着、Ry 用向导的
    AssemblyDef ext;
    REQUIRE(assemblyDefOf(*sol.station(QStringLiteral("装配1")), &ext, &strErr));
    ext.motion.robot.strAck = QStringLiteral("ACK");
    ext.robotReq.strOk = QStringLiteral("DONE {cmd} {x}");
    storeAssemblyDef(sol.station(QStringLiteral("装配1")), ext);
    AssemblyDef stale = w;   // 20261012 ZJH 向导手上那份（应答关键字还是 OK、请求模板还是缺省）
    stale.motion.robot.dRy = 1.5;
    CHECK_FALSE(sameAssemblySettings(ext, stale));   // 20261012 ZJH Ry 是向导管的：算变
    AssemblyDef un = ext;                            // 20261012 ZJH 只差向导不管的字段：不算向导的改动（不重装）
    un.motion.robot.strAck = QStringLiteral("XYZ");
    CHECK(sameAssemblySettings(ext, un));
    REQUIRE_MESSAGE(applyAssemblySettings(&sol, QStringLiteral("装配1"), stale, &chg, &strErr), strErr.toStdString());
    AssemblyDef got;
    REQUIRE(assemblyDefOf(*sol.station(QStringLiteral("装配1")), &got, &strErr));
    CHECK(got.motion.robot.dRy == 1.5);
    CHECK(got.motion.robot.strAck == QStringLiteral("ACK"));             // 20261012 ZJH 原来整段覆盖回 OK
    CHECK(got.robotReq.strOk == QStringLiteral("DONE {cmd} {x}"));       // 20261012 ZJH 原来整段覆盖回缺省
    // 20261012 ZJH 方案现行不走机械手时整段取向导的（向导记忆里留着上次的关键字，裁定 Q9a-R13）
    AssemblyDef sim = got;
    sim.motion.eKind = AsmMotionKind::Sim;
    sim.robotReq.bEnabled = false;
    REQUIRE_MESSAGE(applyAssemblySettings(&sol, QStringLiteral("装配1"), sim, &chg, &strErr), strErr.toStdString());
    AssemblyDef back = got;   // 20261012 ZJH 向导记忆里那份（带 ACK 与请求模板）切回来
    REQUIRE_MESSAGE(applyAssemblySettings(&sol, QStringLiteral("装配1"), back, &chg, &strErr), strErr.toStdString());
    REQUIRE(assemblyDefOf(*sol.station(QStringLiteral("装配1")), &got, &strErr));
    CHECK(got.motion.robot.strAck == QStringLiteral("ACK"));
    CHECK(got.robotReq.strOk == QStringLiteral("DONE {cmd} {x}"));
}

TEST_CASE("Q9b-T2 拍照位置表审计：标定点写「名(相机,标定点)」、不写点号；用途文字「标定点」") {
    CHECK(roleText(AsmRole::Calib) == QStringLiteral("标定点"));
    CreateAuditCapture audit;
    Solution sol = createSolution();
    AssemblyDef def = defaultAssemblyDef({QStringLiteral("相机1")}, {});
    AsmPosition c = def.vecPositions.at(1);   // 20261012 ZJH 相机1 的标定点
    c.strName = QStringLiteral("标定1");
    c.eRole = AsmRole::Calib;
    c.nPoint = 0;
    c.strStation.clear();                     // 20261012 ZJH 位置工位按名字起
    def.vecPositions.push_back(c);
    AsmTableChange chg;
    QString strErr;
    REQUIRE_MESSAGE(createAssemblyStation(&sol, QStringLiteral("装配1"), def, &chg, &strErr), strErr.toStdString());
    const QString strLine = audit.last(QStringLiteral("拍照位置表/装配1"));   // 20261012 ZJH 新建时那一条
    INFO(strLine.toStdString());
    CHECK(strLine.contains(QStringLiteral("标定1(相机1,标定点)")));
    CHECK_FALSE(strLine.contains(QStringLiteral("点0")));
}

TEST_CASE("Q9b-T3 向导设置比较：只改了标定基准位（设没设、数）也算改了——停手生效不会被当成「和方案里一样」跳过") {
    AssemblyDef a = defaultAssemblyDef({QStringLiteral("相机1")}, {});
    AssemblyDef b = a;
    CHECK(sameAssemblySettings(a, b));
    b.vecPositions[1].bCalibBase = true;   // 20261012 ZJH 对象位置设上基准位
    b.vecPositions[1].axisCalibBase = quartz::align::Axis3{1.0, 2.0, 0.5};
    CHECK_FALSE(sameAssemblySettings(a, b));
    a.vecPositions[1].bCalibBase = true;   // 20261012 ZJH 两边都设、数一样
    a.vecPositions[1].axisCalibBase = quartz::align::Axis3{1.0, 2.0, 0.5};
    CHECK(sameAssemblySettings(a, b));
    b.vecPositions[1].axisCalibBase.dD = 0.25;   // 20261012 ZJH 数不一样
    CHECK_FALSE(sameAssemblySettings(a, b));
    b.vecPositions[1].axisCalibBase.dD = 0.5;
    b.vecPositions[1].axisCalibBase.dY = 2.5;
    CHECK_FALSE(sameAssemblySettings(a, b));
    b.vecPositions[1].axisCalibBase.dY = 2.0;
    b.vecPositions[1].axisCalibBase.dX = 1.5;
    CHECK_FALSE(sameAssemblySettings(a, b));
    a.vecPositions[1].bCalibBase = false;   // 20261012 ZJH 都没设时数不看
    b.vecPositions[1].bCalibBase = false;
    CHECK(sameAssemblySettings(a, b));
}

TEST_CASE("Q9b 评审 B-I5 只改了标定基准位：「拍照位置表」审计记一条（改后那份写着基准）") {
    CreateAuditCapture audit;
    Solution sol = createSolution();
    AssemblyDef wiz = createForSettings(&sol);
    const int nTable = audit.count(QStringLiteral("拍照位置表/装配1"));   // 20261013 ZJH 新建时那一条
    bool bSet = false;   // 20261013 ZJH 给第一个对象位置设基准位
    for (AsmPosition& p : wiz.vecPositions) {
        if (p.eRole != AsmRole::Object) continue;
        p.bCalibBase = true;
        p.axisCalibBase = quartz::align::Axis3{1.5, -2.0, 0.5};
        bSet = true;
        break;
    }
    REQUIRE(bSet);
    AsmTableChange chg;
    QString strErr;
    REQUIRE_MESSAGE(applyAssemblySettings(&sol, QStringLiteral("装配1"), wiz, &chg, &strErr), strErr.toStdString());
    CHECK(audit.count(QStringLiteral("拍照位置表/装配1")) == nTable + 1);
    CHECK(audit.count(QStringLiteral("基准(1.500,-2.000,0.500)")) >= 1);
}

TEST_CASE("Q9b 评审 B-M2 改表时基准位跟着标定来源走：对象位置上设过基准位、同一台相机加了标定点——方案里基准位在标定点上") {
    Solution sol = createSolution();
    AssemblyDef wiz = createForSettings(&sol);
    AsmPosition* pObj = nullptr;   // 20261013 ZJH 第一个对象位置
    for (AsmPosition& p : wiz.vecPositions) {
        if (p.eRole == AsmRole::Object) {
            pObj = &p;
            break;
        }
    }
    REQUIRE(pObj != nullptr);
    pObj->bCalibBase = true;
    pObj->axisCalibBase = quartz::align::Axis3{3.0, 4.0, 0.25};
    AsmPosition c;   // 20261013 ZJH 同一台相机的标定点
    c.strName = QStringLiteral("标定1");
    c.strCamera = pObj->strCamera;
    c.eRole = AsmRole::Calib;
    c.nPoint = 0;
    const QString strObj = pObj->strName;   // 20261013 ZJH 对象位置名（下面 push_back 会让指针失效）
    wiz.vecPositions.push_back(c);
    AsmTableChange chg;
    QString strErr;
    REQUIRE_MESSAGE(applyAssemblySettings(&sol, QStringLiteral("装配1"), wiz, &chg, &strErr), strErr.toStdString());
    AssemblyDef got;
    REQUIRE(assemblyDefOf(*sol.station(QStringLiteral("装配1")), &got, nullptr));
    const AsmPosition* pCal = got.positionNamed(QStringLiteral("标定1"));
    const AsmPosition* pObjGot = got.positionNamed(strObj);
    REQUIRE(pCal != nullptr);
    REQUIRE(pObjGot != nullptr);
    CHECK(pCal->bCalibBase);
    CHECK(pCal->axisCalibBase.dX == 3.0);
    CHECK_FALSE(pObjGot->bCalibBase);
}

TEST_CASE("Q9b 评审 B-M4 换回目标 / 对象补缺伴的点号：缺伴的最小点；都配齐给最大点号 + 1（不超过 8）；表里没有点给 1；标定点给 0；正在换的那一行不算") {
    auto pos = [](const QString& strName, AsmRole eRole, int nPoint) {
        AsmPosition p;
        p.strName = strName;
        p.strCamera = QStringLiteral("相机1");
        p.eRole = eRole;
        p.nPoint = nPoint;
        return p;
    };
    AssemblyDef d;
    d.vecPositions = {pos(QStringLiteral("目标1"), AsmRole::Target, 1), pos(QStringLiteral("对象1"), AsmRole::Object, 1),
                      pos(QStringLiteral("目标2"), AsmRole::Target, 2), pos(QStringLiteral("标定1"), AsmRole::Calib, 0)};
    CHECK(asmPairPoint(d, 3, AsmRole::Object) == 2);   // 20261013 ZJH 点 2 有目标没对象
    CHECK(asmPairPoint(d, 3, AsmRole::Target) == 3);   // 20261013 ZJH 目标都配齐了：新的一点
    CHECK(asmPairPoint(d, 3, AsmRole::Calib) == 0);    // 20261013 ZJH 标定点不配对
    CHECK(asmPairPoint(d, 1, AsmRole::Object) == 1);   // 20261013 ZJH 正在换的就是对象1 那一行：它不算，点 1 缺对象
    AssemblyDef e;
    e.vecPositions = {pos(QStringLiteral("标定1"), AsmRole::Calib, 0)};
    CHECK(asmPairPoint(e, 0, AsmRole::Target) == 1);   // 20261013 ZJH 表里还没有点
    AssemblyDef f;   // 20261013 ZJH 8 点都配齐：不超过上限
    for (int n = 1; n <= kAsmMaxPoints; ++n) {
        f.vecPositions << pos(QStringLiteral("目标%1").arg(n), AsmRole::Target, n) << pos(QStringLiteral("对象%1").arg(n), AsmRole::Object, n);
    }
    CHECK(asmPairPoint(f, -1, AsmRole::Target) == kAsmMaxPoints);
}

// ============================================================================
// 20261013 ZJH Q9c-T2 料的点号伴与审计文字（设计 docs/superpowers/specs/2026-10-13-quartz-q9c-pick-place-design.md §2）
// ============================================================================

TEST_CASE("Q9c-T2 asmPairPoint for parts gives the first unused Mark number; part rows never count as target / object points") {
    auto pos = [](const QString& strName, AsmRole eRole, int nPoint) {
        AsmPosition p;
        p.strName = strName;
        p.strCamera = QStringLiteral("相机1");
        p.eRole = eRole;
        p.nPoint = nPoint;
        return p;
    };
    AssemblyDef d;   // 20261013 ZJH 点 1 配齐 + 料 2（序号 2）
    d.vecPositions = {pos(QStringLiteral("目标1"), AsmRole::Target, 1), pos(QStringLiteral("对象1"), AsmRole::Object, 1), pos(QStringLiteral("料2"), AsmRole::Part, 2)};
    CHECK(asmPairPoint(d, -1, AsmRole::Part) == 1);     // 20261013 ZJH 序号 1 没用
    CHECK(asmPairPoint(d, -1, AsmRole::Target) == 2);   // 20261013 ZJH 料的序号 2 不算点号：新的一点是 2（原来按最大点号算成 3）
    d.vecPositions << pos(QStringLiteral("料1"), AsmRole::Part, 1);
    CHECK(asmPairPoint(d, -1, AsmRole::Part) == 2);     // 20261013 ZJH 两个都用了：给 2（校验点名重了）
    CHECK(asmPairPoint(d, 2, AsmRole::Part) == 2);      // 20261013 ZJH 正在换的就是料 2 那一行：它不算
    AssemblyDef e;
    e.vecPositions = {pos(QStringLiteral("料1"), AsmRole::Part, 1)};
    CHECK(asmPairPoint(e, -1, AsmRole::Object) == 1);   // 20261013 ZJH 表里只有料：还没有点
}

TEST_CASE("Q9c-T2 the position-table audit writes a part row as name(camera,料,MarkN)") {
    CreateAuditCapture audit;
    Solution sol = createSolution();
    AssemblyDef wiz = createForSettings(&sol);
    wiz.sections.bPick = true;   // 20261013 ZJH 加拾取段与一个料
    AsmPosition part;
    part.strName = QStringLiteral("料1");
    part.strCamera = wiz.vecPositions.first().strCamera;
    part.eRole = AsmRole::Part;
    part.nPoint = 1;
    wiz.vecPositions << part;
    AsmTableChange chg;
    QString strErr;
    REQUIRE_MESSAGE(applyAssemblySettings(&sol, QStringLiteral("装配1"), wiz, &chg, &strErr), strErr.toStdString());
    CHECK(audit.count(QStringLiteral("料1(") + part.strCamera + QStringLiteral(",料,Mark1)")) >= 1);
}

// ============================================================================
// 20261013 ZJH Q9c-T6 模板芯片与改设置（设计 docs/superpowers/specs/2026-10-13-quartz-q9c-pick-place-design.md §1、§7）
// ============================================================================

TEST_CASE("Q9c-T6 template choices are all selectable; the template text names the core and what is stacked on it") {
    const QVector<AsmChoice> vec = asmTemplateChoices();
    REQUIRE(vec.size() == 5);   // 20261026 ZJH P2-g4 加「上料定位」预设
    for (const QString& strId : {QStringLiteral("guide"), QStringLiteral("place"), QStringLiteral("pick"), QStringLiteral("recheck"), QStringLiteral("feed")}) {
        INFO(strId.toStdString());
        CHECK(choiceOf(vec, strId).bAvailable);
    }
    AssemblyDef d;   // 20261013 ZJH 缺省：引导对位 + 复检
    CHECK(asmTemplateText(d) == QStringLiteral("引导对位 + 复检"));
    d.sections.bRecheck = false;
    CHECK(asmTemplateText(d) == QStringLiteral("引导对位"));
    d.strTemplate = kAsmTemplatePlace;
    d.sections.bPick = true;
    d.sections.bRecheck = true;
    CHECK(asmTemplateText(d) == QStringLiteral("贴装 + 拾取 + 复检"));
    d.strTemplate = kAsmTemplatePick;   // 20261013 ZJH 只拾取：复检开关不作数
    CHECK(asmTemplateText(d) == QStringLiteral("只拾取"));   // 20261013 ZJH Q9c 评审 B-M7：与设计、术语、芯片同一个叫法
}

TEST_CASE("Q9c-T6 settings from the wizard: the template and the pick section are merged (place drops the loop, pick adds the pick section); sameAssemblySettings sees both; the audit names the template") {
    CreateAuditCapture audit;
    Solution sol = createSolution();
    AssemblyDef wiz = createForSettings(&sol);
    CHECK(sameAssemblySettings(wiz, wiz));
    AssemblyDef place = wiz;   // 20261013 ZJH 只换模板
    place.strTemplate = kAsmTemplatePlace;
    CHECK_FALSE(sameAssemblySettings(wiz, place));
    AsmTableChange chg;
    QString strErr;
    REQUIRE_MESSAGE(applyAssemblySettings(&sol, QStringLiteral("装配1"), place, &chg, &strErr), strErr.toStdString());
    AssemblyDef got;
    REQUIRE(assemblyDefOf(*sol.station(QStringLiteral("装配1")), &got, nullptr));
    CHECK(got.strTemplate == kAsmTemplatePlace);
    CHECK(sol.station(QStringLiteral("装配1"))->flow.node(trunk::kLoop) == nullptr);   // 20261013 ZJH 贴装不生成闭环段
    const QStringList lstAudit = {audit.last(QStringLiteral("装配工位设置/装配1"))};
    CHECK(lstAudit.at(0).contains(QStringLiteral("模板 place")));
    CHECK(lstAudit.at(0).contains(QStringLiteral("闭环段 不生成")));
    AssemblyDef pick = got;   // 20261013 ZJH 只开拾取段（加一个料）
    pick.sections.bPick = true;
    AsmPosition part;
    part.strName = QStringLiteral("料1");
    part.strCamera = QStringLiteral("相机2");
    part.eRole = AsmRole::Part;
    part.nPoint = 1;
    pick.vecPositions << part;
    CHECK_FALSE(sameAssemblySettings(got, pick));
    AssemblyDef pickOnlySwitch = pick;   // 20261013 ZJH 拾取段开关单独一项也比得出
    pickOnlySwitch.vecPositions = got.vecPositions;
    CHECK_FALSE(sameAssemblySettings(got, pickOnlySwitch));
    REQUIRE_MESSAGE(applyAssemblySettings(&sol, QStringLiteral("装配1"), pick, &chg, &strErr), strErr.toStdString());
    CHECK(sol.station(QStringLiteral("装配1"))->flow.node(trunk::kPickSolve) != nullptr);
    CHECK(audit.last(QStringLiteral("装配工位设置/装配1")).contains(QStringLiteral("拾取段 生成")));
}

// 20261013 ZJH Q10a-T4（设计 §2、裁定 Q10a-R8）：向导改相机同步——开 IO 硬触发同步后位置工位与记录工位一律硬触发同步、带同一组同步线；
// 关掉回软触发、同步线的设置清掉；「设置相同」认得出同步的改动
TEST_CASE("Q10a-T4 wizard settings switch the camera sync: position and record stations follow (hardware sync with the line, then back to software)") {
    Solution sol = createSolution();
    AssemblyDef wiz = createForSettings(&sol);
    QString strErr;
    AsmSlot slot;   // 20261013 ZJH 挂一个只记录卡槽：有一个记录工位
    slot.strName = QStringLiteral("读码");
    slot.nStage = 1;
    slot.strPosition = QStringLiteral("对象1");
    slot.strToolType = QStringLiteral("DataCode");
    slot.eMode = AsmSlotMode::Record;
    AsmSlotChange slotChg;
    REQUIRE_MESSAGE(applySlotTable(&sol, QStringLiteral("装配1"), {slot}, &slotChg, &strErr), strErr.toStdString());
    REQUIRE(assemblyDefOf(*sol.station(QStringLiteral("装配1")), &wiz, &strErr));
    AssemblyDef on = wiz;
    on.sync.bIo = true;
    on.sync.strDevice = QStringLiteral("IO1");
    on.sync.nLine = 2;
    on.sync.nPulseMs = 9;
    CHECK_FALSE(sameAssemblySettings(wiz, on));
    // 20261014 ZJH Q10a 评审 B-I2：软触发时草稿留着的同步线不算改动（来回切一下不整份重装）
    AssemblyDef softResidue = wiz;
    softResidue.sync.strDevice = QStringLiteral("IO1");
    softResidue.sync.nLine = 3;
    CHECK(sameAssemblySettings(wiz, softResidue));
    CreateAuditCapture audit;   // 20261014 ZJH Q10a 评审 A-I5：只切相机同步也记审计
    AsmTableChange chg;
    REQUIRE_MESSAGE(applyAssemblySettings(&sol, QStringLiteral("装配1"), on, &chg, &strErr), strErr.toStdString());
    CHECK(audit.last(QStringLiteral("装配工位设置/装配1")).contains(QStringLiteral("相机同步 IO 硬触发同步(IO1 输出2 9ms)")));
    int nOwned = 0;   // 20261013 ZJH 装配1 名下的位置工位 + 记录工位
    for (const StationDef& st : sol.stations) {
        if (st.extra.value(QStringLiteral("assemblyOwner")).toString() != QStringLiteral("装配1")
            && st.extra.value(QStringLiteral("assemblyRecordOwner")).toString() != QStringLiteral("装配1")) continue;   // 20261013 ZJH 位置工位 / 记录工位
        ++nOwned;
        INFO(st.strName.toStdString());
        CHECK(st.trigger == quartz::vision::TriggerMode::HwSync);
        CHECK(st.strSyncDevice == QStringLiteral("IO1"));
        CHECK(st.nSyncLine == 2);
        CHECK(st.nSyncPulseMs == 9);
    }
    CHECK(nOwned == 3);   // 20261013 ZJH 两个位置工位 + 一个记录工位
    AssemblyDef off = on;
    off.sync = AsmSyncDef();
    REQUIRE_MESSAGE(applyAssemblySettings(&sol, QStringLiteral("装配1"), off, &chg, &strErr), strErr.toStdString());
    for (const StationDef& st : sol.stations) {
        if (st.extra.value(QStringLiteral("assemblyOwner")).toString() != QStringLiteral("装配1")
            && st.extra.value(QStringLiteral("assemblyRecordOwner")).toString() != QStringLiteral("装配1")) continue;   // 20261013 ZJH 位置工位 / 记录工位
        INFO(st.strName.toStdString());
        CHECK(st.trigger == quartz::vision::TriggerMode::Software);
        CHECK(st.strSyncDevice.isEmpty());
    }
}

// 20261014 ZJH Q10c 评审 B-S1：向导改采集序列——合并进方案、「设置相同」认得出、审计点名；同一次提交改回基本并切硬触发同步能过；
// 关掉的工段留下的序列不挡硬触发同步（只核现有阶段）
TEST_CASE("Q10c review B-S1 wizard settings carry the acquisition sequences: merged, compared, audited; back to basic with hardware sync passes; a closed section's sequence does not block") {
    CreateAuditCapture audit;
    Solution sol = createSolution();
    AssemblyDef wiz = createForSettings(&sol);
    AssemblyDef withSeq = wiz;                                               // 20261014 ZJH 拍目标、复检用序列
    withSeq.mapAcqSequences.insert(static_cast<int>(AsmShot::Target), QStringLiteral("双曝光"));
    withSeq.mapAcqSequences.insert(static_cast<int>(AsmShot::Recheck), QStringLiteral("复检光"));
    CHECK_FALSE(sameAssemblySettings(wiz, withSeq));                         // 20261014 ZJH 只改序列也算改了
    AsmTableChange chg;
    QString strErr;
    REQUIRE_MESSAGE(applyAssemblySettings(&sol, QStringLiteral("装配1"), withSeq, &chg, &strErr), strErr.toStdString());
    AssemblyDef got;
    REQUIRE(assemblyDefOf(*sol.station(QStringLiteral("装配1")), &got, nullptr));
    CHECK(got.acqSequenceOf(AsmShot::Target) == QStringLiteral("双曝光"));   // 20261014 ZJH 进了方案
    CHECK(got.acqSequenceOf(AsmShot::Recheck) == QStringLiteral("复检光"));
    CHECK(sameAssemblySettings(got, withSeq));
    CHECK(audit.last(QStringLiteral("装配工位设置/装配1")).contains(QStringLiteral("采集序列 target=双曝光 recheck=复检光")));

    AssemblyDef closed = got;                                                // 20261014 ZJH 关掉复检段：复检的序列留在定义里，但不算现有阶段
    closed.sections.bRecheck = false;
    closed.mapAcqSequences.remove(static_cast<int>(AsmShot::Target));        // 20261014 ZJH 拍目标改回基本
    closed.sync.bIo = true;                                                  // 20261014 ZJH 同一次提交切硬触发同步
    closed.sync.strDevice = QStringLiteral("IO1");
    CHECK(closed.liveAcqSequences().isEmpty());
    REQUIRE_MESSAGE(closed.validate(&strErr), strErr.toStdString());        // 20261014 ZJH 关掉的工段留下的那一项不挡
    REQUIRE_MESSAGE(applyAssemblySettings(&sol, QStringLiteral("装配1"), closed, &chg, &strErr), strErr.toStdString());
    REQUIRE(assemblyDefOf(*sol.station(QStringLiteral("装配1")), &got, nullptr));
    CHECK(got.sync.bIo);
    CHECK(got.acqSequenceOf(AsmShot::Target).isEmpty());
    CHECK(got.acqSequenceOf(AsmShot::Recheck) == QStringLiteral("复检光"));   // 20261014 ZJH 留着（复检段再开时还在）
    AssemblyDef reopened = got;                                              // 20261014 ZJH 再开复检段：那一项回到现有阶段，硬触发同步下拒
    reopened.sections.bRecheck = true;
    CHECK_FALSE(reopened.validate(&strErr));
    CHECK(strErr.contains(QStringLiteral("复检光")));
}

// 20261014 ZJH Q11a-T5（设计 §6）：运动输出目录有周期交换（要字读写通道）；改设置把周期交换的映射带进方案、只改映射也算改了、审计文字带映射
TEST_CASE("Q11a-T5 motion choices list cyclic exchange (needs a word channel); settings carry the cyclic map: merged, compared only for kind cyclic, audited") {
    QVector<AsmChoice> vec = asmMotionChoices(true, false, false);
    const AsmChoice* pCyc = nullptr;
    for (const AsmChoice& c : vec) {
        if (c.strId == QStringLiteral("cyclic")) pCyc = &c;
    }
    REQUIRE(pCyc != nullptr);
    CHECK(pCyc->bAvailable);
    vec = asmMotionChoices(false, true, true);                            // 20261014 ZJH 没有字读写通道：灰
    for (const AsmChoice& c : vec) {
        if (c.strId == QStringLiteral("cyclic")) CHECK_FALSE(c.bAvailable);
    }
    AssemblyDef a;
    a.motion.eKind = AsmMotionKind::Cyclic;
    a.motion.strChannel = QStringLiteral("gw");
    AssemblyDef b = a;
    CHECK(sameAssemblySettings(a, b));
    b.motion.cyclic.eOrder = AsmWordOrder::HighFirst;                     // 20261014 ZJH 只改映射
    CHECK_FALSE(sameAssemblySettings(a, b));
    a.motion.eKind = AsmMotionKind::Plc;                                  // 20261014 ZJH 不走周期交换时映射不算
    b.motion.eKind = AsmMotionKind::Plc;
    CHECK(sameAssemblySettings(a, b));
    // 20261014 ZJH 改设置：映射进方案、审计带映射
    CreateAuditCapture audit;
    Solution sol = createSolution();
    AssemblyDef wiz = createForSettings(&sol);
    AssemblyDef withCyc = wiz;
    withCyc.motion.eKind = AsmMotionKind::Cyclic;
    withCyc.motion.strChannel = QStringLiteral("gw");
    withCyc.motion.cyclic.nOutBase = 300;
    withCyc.motion.cyclic.nInBase = 320;
    withCyc.motion.cyclic.eFormat = AsmWordFormat::I32k;
    AsmTableChange chg;
    QString strErr;
    REQUIRE_MESSAGE(applyAssemblySettings(&sol, QStringLiteral("装配1"), withCyc, &chg, &strErr), strErr.toStdString());
    AssemblyDef got;
    REQUIRE(assemblyDefOf(*sol.station(QStringLiteral("装配1")), &got, nullptr));
    CHECK(got.motion.eKind == AsmMotionKind::Cyclic);
    CHECK(got.motion.cyclic == withCyc.motion.cyclic);                    // 20261014 ZJH 映射进了方案
    CHECK(sameAssemblySettings(got, withCyc));
    CHECK(audit.last(QStringLiteral("装配工位设置/装配1")).contains(QStringLiteral("周期交换(gw：输出 300 输入 320 i32k lowFirst)")));
}

// 20261014 ZJH Q11b-T4（设计 docs/superpowers/specs/2026-10-14-quartz-q11b-motion-plugins-design.md §5）：运动输出目录列「运动插件（厂商驱动）」——
// 方案里有运动设备才能选（灰着的原因点名 motion.devices）；改设置合并运动设备、只在走运动插件时比、审计带设备与实际用的轴
TEST_CASE("Q11b-T4 motion choices list the motion plugin (needs a motion device, the reason names motion.devices); settings carry the device: merged, compared only for kind plugin, audited with the axes") {
    QVector<AsmChoice> vec = asmMotionChoices(true, false, false, true);
    const AsmChoice* pPl = nullptr;
    for (const AsmChoice& c : vec) {
        if (c.strId == QStringLiteral("plugin")) pPl = &c;
    }
    REQUIRE(pPl != nullptr);
    CHECK(pPl->bAvailable);
    CHECK(pPl->strLabel.contains(QStringLiteral("运动插件")));
    vec = asmMotionChoices(true, true, true, false);                      // 20261014 ZJH 方案里没有运动设备：灰
    for (const AsmChoice& c : vec) {
        if (c.strId != QStringLiteral("plugin")) continue;
        CHECK_FALSE(c.bAvailable);
        CHECK(c.strWhyNot.contains(QStringLiteral("motion.devices")));
    }
    AssemblyDef a;
    a.motion.eKind = AsmMotionKind::Plugin;
    a.motion.strDevice = QStringLiteral("M1");
    AssemblyDef b = a;
    CHECK(sameAssemblySettings(a, b));
    b.motion.strDevice = QStringLiteral("M2");                            // 20261014 ZJH 只改设备
    CHECK_FALSE(sameAssemblySettings(a, b));
    a.motion.eKind = AsmMotionKind::Plc;                                  // 20261014 ZJH 不走运动插件时设备不算
    b.motion.eKind = AsmMotionKind::Plc;
    CHECK(sameAssemblySettings(a, b));
    CreateAuditCapture audit;
    Solution sol = createSolution();
    AssemblyDef wiz = createForSettings(&sol);
    AssemblyDef withPl = wiz;
    withPl.motion.eKind = AsmMotionKind::Plugin;
    withPl.motion.strDevice = QStringLiteral("M1");
    AsmTableChange chg;
    QString strErr;
    REQUIRE_MESSAGE(applyAssemblySettings(&sol, QStringLiteral("装配1"), withPl, &chg, &strErr), strErr.toStdString());
    AssemblyDef got;
    REQUIRE(assemblyDefOf(*sol.station(QStringLiteral("装配1")), &got, nullptr));
    CHECK(got.motion.eKind == AsmMotionKind::Plugin);
    CHECK(got.motion.strDevice == QStringLiteral("M1"));                  // 20261014 ZJH 设备进了方案
    CHECK(sameAssemblySettings(got, withPl));
    CHECK(audit.last(QStringLiteral("装配工位设置/装配1")).contains(QStringLiteral("运动插件(M1：轴 0,1,2)")));
}

// 20261014 ZJH Q11b 评审 A-S3 / B-I4：方案里配了轴映射 {3,0,1}（JSON 里改的，向导不管）——向导改设置不动它；切到仿真生效、再切回运动插件生效，
// 映射照样是 {3,0,1}（原来切一下就静默回到 0..n−1，改动错的轴）；审计带实际用的轴
TEST_CASE("Q11b review A-S3 / B-I4 wizard settings keep the solution's axis map: switching the motion output to sim and back to the plugin leaves motion.axisMap as configured; the audit names the axes") {
    CreateAuditCapture audit;
    Solution sol = createSolution();
    AssemblyDef wiz = createForSettings(&sol);
    {
        AssemblyDef cur;                                                  // 20261014 ZJH 方案里现行的定义：插件 + 轴映射 {3,0,1}
        REQUIRE(assemblyDefOf(*sol.station(QStringLiteral("装配1")), &cur, nullptr));
        cur.motion.eKind = AsmMotionKind::Plugin;
        cur.motion.strDevice = QStringLiteral("M1");
        cur.motion.vecAxisMap = {3, 0, 1};
        storeAssemblyDef(sol.station(QStringLiteral("装配1")), cur);
    }
    AsmTableChange chg;
    QString strErr;
    AssemblyDef toSim = wiz;                                               // 20261014 ZJH 向导：切到仿真（向导的草稿里没有轴映射）
    toSim.motion.eKind = AsmMotionKind::Sim;
    toSim.motion.vecAxisMap.clear();
    REQUIRE_MESSAGE(applyAssemblySettings(&sol, QStringLiteral("装配1"), toSim, &chg, &strErr), strErr.toStdString());
    AssemblyDef got;
    REQUIRE(assemblyDefOf(*sol.station(QStringLiteral("装配1")), &got, nullptr));
    CHECK(got.motion.eKind == AsmMotionKind::Sim);
    CHECK(got.motion.vecAxisMap == QVector<int>{3, 0, 1});                 // 20261014 ZJH 切走了也留着
    AssemblyDef back = wiz;                                                // 20261014 ZJH 再切回运动插件（草稿里照样没有映射）
    back.motion.eKind = AsmMotionKind::Plugin;
    back.motion.strDevice = QStringLiteral("M1");
    back.motion.vecAxisMap.clear();
    REQUIRE_MESSAGE(applyAssemblySettings(&sol, QStringLiteral("装配1"), back, &chg, &strErr), strErr.toStdString());
    REQUIRE(assemblyDefOf(*sol.station(QStringLiteral("装配1")), &got, nullptr));
    CHECK(got.motion.eKind == AsmMotionKind::Plugin);
    CHECK(got.motion.strDevice == QStringLiteral("M1"));
    CHECK(got.motion.vecAxisMap == QVector<int>{3, 0, 1});                 // 20261014 ZJH 没回到 0 / 1 / 2
    CHECK(audit.last(QStringLiteral("装配工位设置/装配1")).contains(QStringLiteral("运动插件(M1：轴 3,0,1)")));
}

// 20261018 ZJH Q13e-T5 向导合并清单与「设置相同」：数字 I/O 开着时向导只管开关、设备、第一根动作线、忙 / 完成 / OK / NG（轮询周期、出错线、别的动作线以方案为准）
TEST_CASE("Q13e-T5 settings merge: with digital I/O on in the solution the wizard takes only its fields; sameAssemblySettings sees the wizard's fields and ignores the rest") {
    AssemblyDef a = AssemblyDef();
    a.io.bEnabled = true;
    a.io.strDevice = QStringLiteral("IO1");
    a.io.nPollMs = 25;
    a.io.vecActions = {AsmIoAction{5, 0}, AsmIoAction{6, 7}};
    a.io.nBusy = 1;
    a.io.nDone = 2;
    a.io.nError = 6;
    AssemblyDef b = a;
    CHECK(sameAssemblySettings(a, b));
    b.io.nPollMs = 50;                       // 20261018 ZJH 向导不管的：不算改动
    b.io.nError = -1;
    b.io.vecActions[1].nLine = 8;
    CHECK(sameAssemblySettings(a, b));
    b.io.vecActions[0].nLine = 3;            // 20261018 ZJH 向导管的：算
    CHECK_FALSE(sameAssemblySettings(a, b));
    b = a;
    b.io.nDone = 4;
    CHECK_FALSE(sameAssemblySettings(a, b));
    b = a;
    b.io.strDevice = QStringLiteral("IO2");
    CHECK_FALSE(sameAssemblySettings(a, b));
    b = a;
    b.io.bEnabled = false;
    CHECK_FALSE(sameAssemblySettings(a, b));
    // 20261018 ZJH 两边都关：线号怎么不同都不算（草稿记忆里的不进比较）
    a.io.bEnabled = false;
    b = a;
    b.io.nBusy = 9;
    CHECK(sameAssemblySettings(a, b));
}

// 20261018 ZJH Q13e-T5 向导改设置带数字 I/O：线号进方案、记审计；方案里数字 I/O 已开着时，轮询周期、出错线、别的动作线以方案为准
TEST_CASE("Q13e-T5 settings with digital I/O: the wizard's lines go into the solution and are audited; with I/O already on, the period, error line and extra action lines keep the solution's value") {
    CreateAuditCapture audit;
    Solution sol = createSolution();
    const AssemblyDef wiz = createForSettings(&sol);
    QString strErr;
    AsmTableChange chg;
    AssemblyDef r = wiz;   // 20261018 ZJH 向导选了数字 I/O
    r.io.bEnabled = true;
    r.io.strDevice = QStringLiteral("IO1");
    r.io.vecActions = {AsmIoAction{5, 0}};
    r.io.nBusy = 1;
    r.io.nDone = 2;
    r.io.nOk = 3;
    r.io.nNg = 4;
    REQUIRE_MESSAGE(applyAssemblySettings(&sol, QStringLiteral("装配1"), r, &chg, &strErr), strErr.toStdString());
    CHECK(audit.count(QStringLiteral("数字 I/O(IO1：输入0→5 忙1 完成2 OK3 NG4 出错-1)")) == 1);   // 20261018 ZJH 审计写全
    AssemblyDef got;
    REQUIRE(assemblyDefOf(*sol.station(QStringLiteral("装配1")), &got, &strErr));
    CHECK(got.io == r.io);
    // 20261018 ZJH 方案里别处改了向导不管的字段；向导手上那份是旧的、只改了完成线：合并后别处改的留着、完成线用向导的
    AssemblyDef ext = got;
    ext.io.nPollMs = 33;
    ext.io.nError = 6;
    ext.io.vecActions.append(AsmIoAction{3, 5});
    storeAssemblyDef(sol.station(QStringLiteral("装配1")), ext);
    AssemblyDef stale = r;
    stale.io.nDone = 7;
    REQUIRE_MESSAGE(applyAssemblySettings(&sol, QStringLiteral("装配1"), stale, &chg, &strErr), strErr.toStdString());
    REQUIRE(assemblyDefOf(*sol.station(QStringLiteral("装配1")), &got, &strErr));
    CHECK(got.io.nDone == 7);
    CHECK(got.io.nPollMs == 33);
    CHECK(got.io.nError == 6);
    REQUIRE(got.io.vecActions.size() == 2);
    CHECK(got.io.vecActions[1].nAction == 3);
    CHECK(got.io.vecActions[1].nLine == 5);
    // 20261018 ZJH 关掉：方案里不留 io 段（再开时向导用自己记忆里的线号）
    AssemblyDef off = stale;
    off.io.bEnabled = false;
    REQUIRE_MESSAGE(applyAssemblySettings(&sol, QStringLiteral("装配1"), off, &chg, &strErr), strErr.toStdString());
    REQUIRE(assemblyDefOf(*sol.station(QStringLiteral("装配1")), &got, &strErr));
    CHECK_FALSE(got.io.bEnabled);
    CHECK_FALSE(got.toJson().contains(QStringLiteral("io")));
}

// 20261018 ZJH Q13e 评审 W1 / W2：向导管的每个数字 I/O 字段都算改动、合并时都取向导的
TEST_CASE("Q13e review settings: every wizard-managed digital I/O field counts as a change and is taken by the merge") {
    AssemblyDef a = AssemblyDef();
    a.io.bEnabled = true;
    a.io.strDevice = QStringLiteral("IO1");
    a.io.vecActions = {AsmIoAction{5, 0}};
    a.io.nBusy = 1;
    a.io.nDone = 2;
    a.io.nOk = 3;
    a.io.nNg = 4;
    const std::vector<std::function<void(AsmIoDef&)>> vecEdits = {
        [](AsmIoDef& io) { io.vecActions[0].nAction = 3; },
        [](AsmIoDef& io) { io.vecActions[0].nLine = 6; },
        [](AsmIoDef& io) { io.nBusy = 7; },
        [](AsmIoDef& io) { io.nOk = 8; },
        [](AsmIoDef& io) { io.nNg = 9; },
        [](AsmIoDef& io) { io.strDevice = QStringLiteral("IO2"); },
    };
    for (size_t i = 0; i < vecEdits.size(); ++i) {
        CAPTURE(i);
        AssemblyDef b = a;
        vecEdits[i](b.io);
        CHECK_FALSE(sameAssemblySettings(a, b));
        // 20261018 ZJH 合并：方案现行开着（a 写进方案），向导手上那份改了这一项 → 进方案
        CreateAuditCapture audit;
        Solution sol = createSolution();
        AssemblyDef wiz = createForSettings(&sol);
        wiz.io = a.io;
        AsmTableChange chg;
        QString strErr;
        REQUIRE_MESSAGE(applyAssemblySettings(&sol, QStringLiteral("装配1"), wiz, &chg, &strErr), strErr.toStdString());
        wiz.io = b.io;
        REQUIRE_MESSAGE(applyAssemblySettings(&sol, QStringLiteral("装配1"), wiz, &chg, &strErr), strErr.toStdString());
        AssemblyDef got;
        REQUIRE(assemblyDefOf(*sol.station(QStringLiteral("装配1")), &got, &strErr));
        CHECK(got.io == b.io);
    }
}

// 20261018 ZJH Q13e 评审 B-I4 / A-M4：同一台方案 IO 设备上，数字 I/O 的握手线不能与别的写者（另一个装配工位的握手线 / 相机同步线、塔灯、
// 普通工位的结果输出线）同一根；数字 I/O 的动作线不能与别的读者（另一个装配工位的动作线、普通工位的 IO 触发线）同一根。不涉及数字 I/O 的共用照旧不管
TEST_CASE("Q13e review io line claims: on one IO device a digital I/O output has one writer and an action input one reader; other devices and sharing without digital I/O are left alone") {
    Solution sol = createSolution();   // 20261018 ZJH 有一个普通工位「检测A」
    AssemblyDef a = AssemblyDef();
    a.io.bEnabled = true;
    a.io.strDevice = QStringLiteral("IO1");
    a.io.vecActions = {AsmIoAction{5, 0}};
    a.io.nBusy = 1;
    a.io.nDone = 2;
    a.io.nOk = 3;
    a.io.nNg = 4;
    QString strErr;
    CHECK(asmCheckIoLineClaims(sol, {{QStringLiteral("装配1"), a}}, &strErr));
    // 20261018 ZJH 两个装配工位都用缺省线号：撞，点名双方与设备
    AssemblyDef b = a;
    CHECK_FALSE(asmCheckIoLineClaims(sol, {{QStringLiteral("装配1"), a}, {QStringLiteral("装配2"), b}}, &strErr));
    CHECK(strErr.contains(QStringLiteral("装配1")));
    CHECK(strErr.contains(QStringLiteral("装配2")));
    CHECK(strErr.contains(QStringLiteral("IO1")));
    // 20261018 ZJH 换一台设备 / 同设备错开号：不撞
    b.io.strDevice = QStringLiteral("IO2");
    CHECK(asmCheckIoLineClaims(sol, {{QStringLiteral("装配1"), a}, {QStringLiteral("装配2"), b}}, &strErr));
    b.io.strDevice = QStringLiteral("IO1");
    b.io.vecActions = {AsmIoAction{5, 5}};
    b.io.nBusy = 6;
    b.io.nDone = 7;
    b.io.nOk = 8;
    b.io.nNg = 9;
    CHECK(asmCheckIoLineClaims(sol, {{QStringLiteral("装配1"), a}, {QStringLiteral("装配2"), b}}, &strErr));
    // 20261018 ZJH 另一个装配工位的相机同步线压在数字 I/O 的忙线上
    AssemblyDef c = AssemblyDef();
    c.sync.bIo = true;
    c.sync.strDevice = QStringLiteral("IO1");
    c.sync.nLine = 1;
    CHECK_FALSE(asmCheckIoLineClaims(sol, {{QStringLiteral("装配1"), a}, {QStringLiteral("装配3"), c}}, &strErr));
    CHECK(strErr.contains(QStringLiteral("输出线 1")));
    // 20261018 ZJH 塔灯压在 OK 线上
    sol.io.insert(QStringLiteral("tower"), QJsonObject{{QStringLiteral("device"), QStringLiteral("IO1")}, {QStringLiteral("green"), 3}});
    CHECK_FALSE(asmCheckIoLineClaims(sol, {{QStringLiteral("装配1"), a}}, &strErr));
    CHECK(strErr.contains(QStringLiteral("塔灯")));
    sol.io.remove(QStringLiteral("tower"));
    // 20261018 ZJH 普通工位的结果输出压在 NG 线上
    StationDef* pA = sol.station(QStringLiteral("检测A"));
    REQUIRE(pA != nullptr);
    pA->strOutputDevice = QStringLiteral("IO1");
    pA->nNgLine = 4;
    CHECK_FALSE(asmCheckIoLineClaims(sol, {{QStringLiteral("装配1"), a}}, &strErr));
    CHECK(strErr.contains(QStringLiteral("检测A")));
    pA->strOutputDevice.clear();
    pA->nNgLine = -1;
    // 20261018 ZJH 普通工位的 IO 触发也读动作线 0
    pA->trigger = quartz::vision::TriggerMode::Io;
    pA->strIoDevice = QStringLiteral("IO1");
    pA->nIoLine = 0;
    CHECK_FALSE(asmCheckIoLineClaims(sol, {{QStringLiteral("装配1"), a}}, &strErr));
    CHECK(strErr.contains(QStringLiteral("输入线 0")));
    // 20261018 ZJH 没有数字 I/O 时，普通工位之间、塔灯与结果线之间的共用照旧不管（不破坏老方案）
    StationDef other = *pA;
    other.strName = QStringLiteral("检测B");
    sol.stations.push_back(other);   // 20261018 ZJH 两个普通工位共用 IO 触发线 0
    sol.io.insert(QStringLiteral("tower"), QJsonObject{{QStringLiteral("device"), QStringLiteral("IO1")}, {QStringLiteral("green"), 3}});
    pA = sol.station(QStringLiteral("检测A"));
    REQUIRE(pA != nullptr);
    pA->strOutputDevice = QStringLiteral("IO1");
    pA->nOkLine = 3;                 // 20261018 ZJH 与塔灯同一根
    AssemblyDef none = AssemblyDef();
    CHECK(asmCheckIoLineClaims(sol, {{QStringLiteral("装配1"), none}}, &strErr));
}

// 20261026 ZJH P2-f2a（裁定 P2f2-1）：每台有生产位置的相机缺一个标定点就补——点号 0、名「标定点k」第一个空着的、安装方式跟这台相机；
// 已有标定点的相机不补、补过再补不加；表满不补；补完校验照过
TEST_CASE("P2-f2a calib points: one per camera with production rows, named calibration point k, point 0, the camera's mount; none twice; none when the table is full") {
    AssemblyDef d = defaultAssemblyDef({QStringLiteral("相机1"), QStringLiteral("相机2")}, {});
    AsmPosition t2;   // 20261026 ZJH 第二台相机的一对
    t2.strName = QStringLiteral("目标2");
    t2.strCamera = QStringLiteral("相机2");
    t2.eRole = AsmRole::Target;
    t2.nPoint = 2;
    AsmPosition o2 = t2;
    o2.strName = QStringLiteral("对象2");
    o2.eRole = AsmRole::Object;
    d.vecPositions << t2 << o2;
    AsmPosition c0;   // 20261026 ZJH 用户起过名的「标定点1」占着名字（相机2 的标定点要叫标定点2）
    c0.strName = QStringLiteral("标定点1");
    c0.strCamera = QStringLiteral("相机1");
    c0.eRole = AsmRole::Calib;
    c0.nPoint = 0;
    AssemblyDef dOne = d;
    dOne.vecPositions << c0;
    CHECK(addMissingCalibPoints(&dOne) == 1);   // 20261026 ZJH 相机1 已有：只补相机2
    REQUIRE(dOne.vecPositions.size() == 6);
    CHECK(dOne.vecPositions.last().strCamera == QStringLiteral("相机2"));
    CHECK(dOne.vecPositions.last().strName == QStringLiteral("标定点2"));
    CHECK(dOne.vecPositions.last().nPoint == 0);
    CHECK(addMissingCalibPoints(&dOne) == 0);   // 20261026 ZJH 再补不加
    CHECK(addMissingCalibPoints(&d) == 2);      // 20261026 ZJH 两台都缺：按位置表顺序
    REQUIRE(d.vecPositions.size() == 6);
    CHECK(d.vecPositions.at(4).strCamera == QStringLiteral("相机1"));
    CHECK(d.vecPositions.at(4).strName == QStringLiteral("标定点1"));
    CHECK(d.vecPositions.at(5).strName == QStringLiteral("标定点2"));
    CHECK(d.vecPositions.at(4).eRole == AsmRole::Calib);
    for (AsmPosition& p : d.vecPositions) p.strStation = positionStationName(QStringLiteral("装配1"), p.strName);   // 20261026 ZJH 校验要位置工位名
    QString strErr;
    CHECK_MESSAGE(d.validate(&strErr), strErr.toStdString());
    // 20261026 ZJH 随动相机：标定点安装方式跟着
    AssemblyDef dFollow = defaultAssemblyDef({QStringLiteral("相机1")}, {});
    for (AsmPosition& p : dFollow.vecPositions) p.eMount = AsmMount::FollowRot;
    CHECK(addMissingCalibPoints(&dFollow) == 1);
    CHECK(dFollow.vecPositions.last().eMount == AsmMount::FollowRot);
    // 20261026 ZJH 表满（16 行）：不补
    AssemblyDef dFull;
    for (int k = 1; k <= 8; ++k) {
        AsmPosition t;
        t.strName = QStringLiteral("目标%1").arg(k);
        t.strCamera = QStringLiteral("相机%1").arg(k);
        t.eRole = AsmRole::Target;
        t.nPoint = k;
        AsmPosition o = t;
        o.strName = QStringLiteral("对象%1").arg(k);
        o.eRole = AsmRole::Object;
        dFull.vecPositions << t << o;
    }
    CHECK(addMissingCalibPoints(&dFull) == 0);
    CHECK(dFull.vecPositions.size() == kAsmMaxPositions);
    CHECK(addMissingCalibPoints(nullptr) == 0);
}

// 20261026 ZJH P2-g3：向导比对认看哪个 Mark、目标从哪来（只改它们的提交不能当成没改）；P2-g4 芯片目录多「上料定位」
TEST_CASE("P2-g3 sameAssemblySettings sees look-at and target-from; the template chips include the feed preset") {
    AssemblyDef a = defaultAssemblyDef({QStringLiteral("相机1")}, {});
    AssemblyDef b = a;
    CHECK(sameAssemblySettings(a, b));
    b.vecPositions[0].strLookAt = QStringLiteral("左上角");
    CHECK_FALSE(sameAssemblySettings(a, b));
    b = a;
    b.vecPositions[0].bTargetEvery = true;
    CHECK_FALSE(sameAssemblySettings(a, b));
    CHECK(choiceOf(asmTemplateChoices(), QStringLiteral("feed")).bAvailable);
}

// ============================================================================
// 20261107 ZJH S1 对位方式（用户 11-07「单相机双位置时为什么是一个对象一个目标，我的产品上有两个 mark 这样都做不了」）：
// 按「对位方式 + Mark 数 + 相机表」生成位置表、反查、上限、① 页重排保留什么丢什么
// ============================================================================
namespace {

// 20261107 ZJH 位置表补上位置工位名（同 applyPositionTable 的补法）再校验：交回空 = 过校验，否则原因
QString validateAsCreated(AssemblyDef d, const QString& strAsm = QStringLiteral("装配1")) {
    for (AsmPosition& p : d.vecPositions) {
        if (p.strStation.trimmed().isEmpty()) p.strStation = positionStationName(strAsm, p.strName);   // 20261107 ZJH 没写的按「装配名·位置名」补
    }
    QString strErr;                                  // 20261107 ZJH 校验的原因
    return d.validate(&strErr) ? QString() : (strErr.isEmpty() ? QStringLiteral("?") : strErr);   // 20261107 ZJH 过 = 空
}

// 20261107 ZJH 一行的「名/用途/点/每次拍/相机」（逐行比对用）
QString rowSig(const AsmPosition& p) {
    return QStringLiteral("%1/%2/%3/%4/%5").arg(p.strName).arg(static_cast<int>(p.eRole)).arg(p.nPoint).arg(p.bTargetEvery ? 1 : 0).arg(p.strCamera);
}

// 20261107 ZJH 一张表全部行的签名（换行隔开）
QString tableSig(const QVector<AsmPosition>& vec) {
    QStringList lst;   // 20261107 ZJH 逐行
    for (const AsmPosition& p : vec) lst << rowSig(p);
    return lst.join(QLatin1Char('\n'));
}

// 20261107 ZJH 装作已建好的工位：位置表的每一行都写上位置工位名（读回方案的样子）
AssemblyDef createdDef(QVector<AsmPosition> vec, const QString& strAsm = QStringLiteral("装配1")) {
    AssemblyDef d = defaultAssemblyDef({QStringLiteral("相机1")}, {});   // 20261107 ZJH 其余字段取缺省（引导对位、仿真）
    for (AsmPosition& p : vec) {
        if (p.strStation.isEmpty()) p.strStation = positionStationName(strAsm, p.strName);   // 20261107 ZJH 位置工位名
    }
    d.vecPositions = vec;
    return d;
}

}   // namespace

TEST_CASE("S1 align positions: three modes x 1/2/3 Marks x one / two cameras give the right roles, points, target-from, cameras and names, and pass the definition check") {
    const QVector<QStringList> vecCams = {{QStringLiteral("相机1")}, {QStringLiteral("相机1"), QStringLiteral("相机2")}};   // 20261107 ZJH 单相机 / 双相机
    for (const AsmAlignMode eMode : {AsmAlignMode::Reference, AsmAlignMode::Fixture, AsmAlignMode::Other}) {
        for (int n = 1; n <= 3; ++n) {
            for (const QStringList& lstCams : vecCams) {
                INFO("mode " << static_cast<int>(eMode) << " marks " << n << " cams " << lstCams.size());
                QVector<AsmPosition> vec;   // 20261107 ZJH 生成的表
                QString strErr;
                REQUIRE_MESSAGE(asmAlignPositions(eMode, n, lstCams, &vec, &strErr), strErr.toStdString());
                QStringList lstWant;   // 20261107 ZJH 应有的逐行签名
                for (int k = 1; k <= n; ++k) {
                    const QString strCam = lstCams.at((k - 1) % lstCams.size());   // 20261107 ZJH 点按相机轮流分
                    if (eMode == AsmAlignMode::Reference) {
                        lstWant << QStringLiteral("上料%1/%2/%1/0/%3").arg(k).arg(static_cast<int>(AsmRole::TargetRef)).arg(strCam);
                    } else {
                        const int nEvery = eMode == AsmAlignMode::Other ? 1 : 0;   // 20261107 ZJH 对另一件：目标每次拍
                        lstWant << QStringLiteral("目标%1/%2/%1/%3/%4").arg(k).arg(static_cast<int>(AsmRole::Target)).arg(nEvery).arg(strCam);
                        lstWant << QStringLiteral("对象%1/%2/%1/0/%3").arg(k).arg(static_cast<int>(AsmRole::Object)).arg(strCam);
                    }
                }
                CHECK(tableSig(vec).toStdString() == lstWant.join(QLatin1Char('\n')).toStdString());
                for (const AsmPosition& p : vec) {
                    CHECK(p.eMount == AsmMount::Fixed);         // 20261107 ZJH 缺省固定（目标+对象只许固定）
                    CHECK(p.strStation.isEmpty());              // 20261107 ZJH 位置工位名留空：建工位时各起一个
                }
                AssemblyDef d = defaultAssemblyDef(lstCams, {});   // 20261107 ZJH 同新建：缺省定义换上这张表、补标定点
                d.vecPositions = vec;
                if (eMode == AsmAlignMode::Reference) {
                    d.sections.bLoop = false;      // 20261107 ZJH 同上料定位：开环、不复检
                    d.sections.bRecheck = false;
                }
                addMissingCalibPoints(&d);
                CHECK(validateAsCreated(d).toStdString() == std::string());
                const AsmAlignLayout lay = asmAlignLayoutOf(d.vecPositions);   // 20261107 ZJH 反查认回同一种（标定点不算）
                CHECK(lay.eMode == eMode);
                CHECK(lay.nMarks == n);
            }
        }
    }
}

TEST_CASE("S1 align layout lookup: generated tables (with calib and part rows) are recognised; mixed, unpaired, gapped, mixed target-from and empty tables are custom") {
    QVector<AsmPosition> vec;   // 20261107 ZJH 对治具 2 个 Mark、单相机
    REQUIRE(asmAlignPositions(AsmAlignMode::Fixture, 2, {QStringLiteral("相机1")}, &vec, nullptr));
    AsmPosition c;   // 20261107 ZJH 标定点
    c.strName = QStringLiteral("标定点1");
    c.strCamera = QStringLiteral("相机1");
    c.eRole = AsmRole::Calib;
    c.nPoint = 0;
    AsmPosition part;   // 20261107 ZJH 料（点号是 Mark 序号）
    part.strName = QStringLiteral("料1");
    part.strCamera = QStringLiteral("相机2");
    part.eRole = AsmRole::Part;
    part.nPoint = 1;
    const QVector<AsmPosition> vecFix2 = vec;
    vec << c << part;
    CHECK(asmAlignLayoutOf(vec).eMode == AsmAlignMode::Fixture);   // 20261107 ZJH 标定点、料不算
    CHECK(asmAlignLayoutOf(vec).nMarks == 2);
    QVector<AsmPosition> vecShuffled = {vecFix2[3], vecFix2[0], vecFix2[2], vecFix2[1]};   // 20261107 ZJH 行序乱了照认
    CHECK(asmAlignLayoutOf(vecShuffled).eMode == AsmAlignMode::Fixture);
    QVector<AsmPosition> vecOther = vecFix2;
    for (AsmPosition& p : vecOther) {
        if (p.eRole == AsmRole::Target) p.bTargetEvery = true;   // 20261107 ZJH 目标都每次拍
    }
    CHECK(asmAlignLayoutOf(vecOther).eMode == AsmAlignMode::Other);
    CHECK(asmAlignLayoutOf(vecOther).nMarks == 2);
    // 20261107 ZJH 认不出 = 自定义（Mark 数 0）
    const auto fnCustom = [](const QVector<AsmPosition>& v) {
        const AsmAlignLayout lay = asmAlignLayoutOf(v);
        return lay.eMode == AsmAlignMode::Custom && lay.nMarks == 0;
    };
    QVector<AsmPosition> vecMixEvery = vecFix2;   // 20261107 ZJH 一个目标拍一次、一个每次拍
    vecMixEvery[0].bTargetEvery = true;
    CHECK(fnCustom(vecMixEvery));
    QVector<AsmPosition> vecUnpaired = vecFix2;   // 20261107 ZJH 点 2 的对象改成目标：点 2 两个目标、没有对象
    vecUnpaired[3].eRole = AsmRole::Target;
    CHECK(fnCustom(vecUnpaired));
    QVector<AsmPosition> vecGap = vecFix2;        // 20261107 ZJH 点号跳号（1、3）
    vecGap[2].nPoint = 3;
    vecGap[3].nPoint = 3;
    CHECK(fnCustom(vecGap));
    QVector<AsmPosition> vecRef;                  // 20261107 ZJH 对基准 2 个 Mark
    REQUIRE(asmAlignPositions(AsmAlignMode::Reference, 2, {QStringLiteral("相机1")}, &vecRef, nullptr));
    CHECK(asmAlignLayoutOf(vecRef).eMode == AsmAlignMode::Reference);
    CHECK(asmAlignLayoutOf(vecRef).nMarks == 2);
    QVector<AsmPosition> vecRefGap = vecRef;      // 20261107 ZJH 目标+对象点号跳号
    vecRefGap[1].nPoint = 3;
    CHECK(fnCustom(vecRefGap));
    QVector<AsmPosition> vecRefDup = vecRef;      // 20261107 ZJH 两行目标+对象同一个点
    vecRefDup[1].nPoint = 1;
    CHECK(fnCustom(vecRefDup));
    QVector<AsmPosition> vecMixed = vecRef;       // 20261107 ZJH 目标+对象混着目标 / 对象
    vecMixed << vecFix2[2] << vecFix2[3];
    CHECK(fnCustom(vecMixed));
    CHECK(fnCustom({}));                          // 20261107 ZJH 空表
    CHECK(fnCustom({c}));                         // 20261107 ZJH 只有标定点
    CHECK(fnCustom({part}));                      // 20261107 ZJH 只有料（只拾取）
    QVector<AsmPosition> vecOneSided = {vecFix2[0], vecFix2[2]};   // 20261107 ZJH 只有目标
    CHECK(fnCustom(vecOneSided));
}

TEST_CASE("S1 align limits: max Marks per mode from the point and position caps; out of range, custom and no camera are refused with a reason and leave the output alone") {
    // 20261107 ZJH 上限：点数上限与「每个 Mark 占的行数 × N ≤ 位置上限」取小
    CHECK(asmAlignMaxMarks(AsmAlignMode::Reference) == std::min(kAsmMaxPoints, kAsmMaxPositions));
    CHECK(asmAlignMaxMarks(AsmAlignMode::Fixture) == std::min(kAsmMaxPoints, kAsmMaxPositions / 2));
    CHECK(asmAlignMaxMarks(AsmAlignMode::Other) == std::min(kAsmMaxPoints, kAsmMaxPositions / 2));
    CHECK(asmAlignMaxMarks(AsmAlignMode::Custom) == 0);
    const int nMax = asmAlignMaxMarks(AsmAlignMode::Fixture);   // 20261107 ZJH 对治具的上限
    CHECK(asmAlignMarksProblem(AsmAlignMode::Fixture, 1).isEmpty());
    CHECK(asmAlignMarksProblem(AsmAlignMode::Fixture, nMax).isEmpty());
    const QString strHigh = asmAlignMarksProblem(AsmAlignMode::Fixture, nMax + 1);   // 20261107 ZJH 超上限：说上限与现在的数
    CHECK(strHigh.contains(QString::number(nMax)));
    CHECK(strHigh.contains(QString::number(nMax + 1)));
    CHECK_FALSE(asmAlignMarksProblem(AsmAlignMode::Reference, 0).isEmpty());
    CHECK_FALSE(asmAlignMarksProblem(AsmAlignMode::Custom, 2).isEmpty());
    QVector<AsmPosition> vec = {AsmPosition()};   // 20261107 ZJH 拒了不动输出
    QString strErr;
    CHECK_FALSE(asmAlignPositions(AsmAlignMode::Fixture, nMax + 1, {QStringLiteral("相机1")}, &vec, &strErr));
    CHECK(strErr == strHigh);
    CHECK(vec.size() == 1);
    strErr.clear();
    CHECK_FALSE(asmAlignPositions(AsmAlignMode::Reference, 0, {QStringLiteral("相机1")}, &vec, &strErr));
    CHECK_FALSE(strErr.isEmpty());
    strErr.clear();
    CHECK_FALSE(asmAlignPositions(AsmAlignMode::Custom, 1, {QStringLiteral("相机1")}, &vec, &strErr));
    CHECK_FALSE(strErr.isEmpty());
    strErr.clear();
    CHECK_FALSE(asmAlignPositions(AsmAlignMode::Fixture, 1, {}, &vec, &strErr));   // 20261107 ZJH 没相机
    CHECK(strErr.contains(QStringLiteral("相机")));
    CHECK(vec.size() == 1);
    // 20261107 ZJH 上限那一档照样生成、过校验（对治具 8 个 Mark = 16 行，表满不补标定点）
    REQUIRE(asmAlignPositions(AsmAlignMode::Fixture, nMax, {QStringLiteral("相机1"), QStringLiteral("相机2")}, &vec, &strErr));
    CHECK(vec.size() == 2 * nMax);
    AssemblyDef d = defaultAssemblyDef({QStringLiteral("相机1")}, {});
    d.vecPositions = vec;
    addMissingCalibPoints(&d);
    CHECK(validateAsCreated(d).toStdString() == std::string());
}

TEST_CASE("S1 align mode catalogue: ref / fixture / other all selectable with labels and tips; keys round-trip; unknown keys are refused") {
    const QVector<AsmChoice> vec = asmAlignModeChoices();   // 20261107 ZJH 目录
    REQUIRE(vec.size() == 3);
    CHECK(vec[0].strId == QStringLiteral("ref"));
    CHECK(vec[1].strId == QStringLiteral("fixture"));
    CHECK(vec[2].strId == QStringLiteral("other"));
    for (const AsmChoice& c : vec) {
        CHECK(c.bAvailable);
        AsmAlignMode e = AsmAlignMode::Custom;
        REQUIRE(asmAlignModeFromKey(c.strId, &e));
        CHECK(asmAlignModeKey(e) == c.strId);             // 20261107 ZJH 键来回一致
        CHECK(c.strLabel == asmAlignModeText(e));         // 20261107 ZJH 目录的名字 = 显示名
        CHECK_FALSE(asmAlignModeTip(e).isEmpty());
    }
    CHECK(asmAlignModeText(AsmAlignMode::Custom) == QStringLiteral("自定义"));
    CHECK(asmAlignModeText(AsmAlignMode::Fixture) == QStringLiteral("对治具上的固定 Mark"));
    CHECK(asmAlignModeTip(AsmAlignMode::Fixture).contains(QStringLiteral("搜索区")));   // 20261107 ZJH 一张图里几个 Mark：每个框自己的搜索区
    AsmAlignMode e = AsmAlignMode::Fixture;
    CHECK(asmAlignModeFromKey(QStringLiteral("custom"), &e));
    CHECK(e == AsmAlignMode::Custom);
    e = AsmAlignMode::Fixture;
    CHECK_FALSE(asmAlignModeFromKey(QStringLiteral("feed"), &e));
    CHECK(e == AsmAlignMode::Fixture);
}

TEST_CASE("S1 relayout: same point and role keep the whole row; object and target+object swap in place keeping the position station; new rows take the point's camera") {
    // 20261107 ZJH ① 已建好的「目标1 + 对象1」（相机1）+ 相机1 的标定点 → 对基准 2 个 Mark：对象1 就地换成上料1（位置工位留着）、目标1 丢、上料2 挂相机1
    QVector<AsmPosition> vec1;
    REQUIRE(asmAlignPositions(AsmAlignMode::Fixture, 1, {QStringLiteral("相机1")}, &vec1, nullptr));
    AssemblyDef d1 = createdDef(vec1);
    addMissingCalibPoints(&d1);
    d1.vecPositions.last().strStation = positionStationName(QStringLiteral("装配1"), d1.vecPositions.last().strName);
    d1.vecPositions[1].strLocator = QLatin1String(kAsmLocatorNcc);   // 20261107 ZJH 对象1 换过定位方式：整行留着
    QVector<AsmPosition> out;
    QString strErr;
    REQUIRE_MESSAGE(asmRelayoutPositions(d1, QStringLiteral("装配1"), AsmAlignMode::Reference, 2, &out, &strErr), strErr.toStdString());
    REQUIRE(out.size() == 3);
    CHECK(rowSig(out[0]) == QStringLiteral("上料1/%1/1/0/相机1").arg(static_cast<int>(AsmRole::TargetRef)));
    CHECK(out[0].strStation == QStringLiteral("装配1·对象1"));    // 20261107 ZJH 位置工位（训好的产品 Mark）留着
    CHECK(out[0].strLocator == QLatin1String(kAsmLocatorNcc));
    CHECK(rowSig(out[1]) == QStringLiteral("上料2/%1/2/0/相机1").arg(static_cast<int>(AsmRole::TargetRef)));
    CHECK(out[1].strStation.isEmpty());                            // 20261107 ZJH 新行：建时起名
    CHECK(out[2].eRole == AsmRole::Calib);                         // 20261107 ZJH 标定点留着
    CHECK(out[2].strStation == d1.vecPositions.last().strStation);
    AssemblyDef dOut = d1;
    dOut.vecPositions = out;
    CHECK(validateAsCreated(dOut).toStdString() == std::string());
    CHECK(asmAlignLayoutOf(out).eMode == AsmAlignMode::Reference);
    CHECK(asmAlignLayoutOf(out).nMarks == 2);
    // 20261107 ZJH ② 再换回对治具 2 个 Mark：上料k 就地换回对象k（位置工位留着），目标k 新补、挂这个点的相机
    AssemblyDef d2 = createdDef(out);
    REQUIRE_MESSAGE(asmRelayoutPositions(d2, QStringLiteral("装配1"), AsmAlignMode::Fixture, 2, &out, &strErr), strErr.toStdString());
    QStringList lstSig;   // 20261107 ZJH 逐行签名
    for (const AsmPosition& p : out) lstSig << rowSig(p);
    CHECK(lstSig.mid(0, 4).join(QLatin1Char('|')) == QStringLiteral("目标1/0/1/0/相机1|对象1/1/1/0/相机1|目标2/0/2/0/相机1|对象2/1/2/0/相机1"));
    CHECK(out[1].strStation == QStringLiteral("装配1·对象1"));
    CHECK(out[3].strStation == QStringLiteral("装配1·上料2"));
    CHECK(out[0].strStation.isEmpty());
    // 20261107 ZJH ③ 对治具 ↔ 对另一件：只换「目标从哪来」，位置工位、相机一个不变
    QVector<AsmPosition> vecTwoCams;
    REQUIRE(asmAlignPositions(AsmAlignMode::Fixture, 2, {QStringLiteral("相机1"), QStringLiteral("相机2")}, &vecTwoCams, nullptr));
    AssemblyDef d3 = createdDef(vecTwoCams);
    REQUIRE(asmRelayoutPositions(d3, QStringLiteral("装配1"), AsmAlignMode::Other, 2, &out, &strErr));
    REQUIRE(out.size() == 4);
    for (int i = 0; i < 4; ++i) {
        CHECK(out[i].strStation == d3.vecPositions[i].strStation);
        CHECK(out[i].strCamera == d3.vecPositions[i].strCamera);
        CHECK(out[i].bTargetEvery == (out[i].eRole == AsmRole::Target));
    }
    CHECK(asmAlignLayoutOf(out).eMode == AsmAlignMode::Other);
}

TEST_CASE("S1 relayout: fewer Marks drop the extra points and the calib point of a camera left without production rows; more Marks put new points on the table's cameras (one camera = all on it)") {
    QVector<AsmPosition> vec3;   // 20261107 ZJH 3 个 Mark：点 1 相机1、点 2 相机2、点 3 相机1
    REQUIRE(asmAlignPositions(AsmAlignMode::Fixture, 3, {QStringLiteral("相机1"), QStringLiteral("相机2")}, &vec3, nullptr));
    AssemblyDef d = createdDef(vec3);
    addMissingCalibPoints(&d);   // 20261107 ZJH 两台相机各一个标定点
    REQUIRE(d.vecPositions.size() == 8);
    QVector<AsmPosition> out;
    QString strErr;
    REQUIRE_MESSAGE(asmRelayoutPositions(d, QStringLiteral("装配1"), AsmAlignMode::Fixture, 1, &out, &strErr), strErr.toStdString());
    QStringList lstNames;   // 20261107 ZJH 「名@相机」
    for (const AsmPosition& p : out) lstNames << p.strName + QLatin1Char('@') + p.strCamera;
    CHECK(lstNames.join(QLatin1Char(',')) == QStringLiteral("目标1@相机1,对象1@相机1,标定点1@相机1"));   // 20261107 ZJH 相机2 只剩标定点：跟着去掉
    // 20261107 ZJH 单相机的表加到 3 个 Mark：新点都挂相机1（方案里别的相机不碰）
    QVector<AsmPosition> vec1;
    REQUIRE(asmAlignPositions(AsmAlignMode::Fixture, 1, {QStringLiteral("相机1")}, &vec1, nullptr));
    AssemblyDef dOne = createdDef(vec1);
    REQUIRE(asmRelayoutPositions(dOne, QStringLiteral("装配1"), AsmAlignMode::Fixture, 3, &out, &strErr));
    REQUIRE(out.size() == 6);
    for (const AsmPosition& p : out) CHECK(p.strCamera == QStringLiteral("相机1"));
    CHECK(out[0].strStation == QStringLiteral("装配1·目标1"));   // 20261107 ZJH 原来的点 1 两行整行留着
    CHECK(out[1].strStation == QStringLiteral("装配1·对象1"));
    // 20261107 ZJH 两台相机的表加点：新点按表里用到的相机轮流（点 3 → 相机1，点 4 → 相机2）
    QVector<AsmPosition> vec2;
    REQUIRE(asmAlignPositions(AsmAlignMode::Fixture, 2, {QStringLiteral("相机1"), QStringLiteral("相机2")}, &vec2, nullptr));
    REQUIRE(asmRelayoutPositions(createdDef(vec2), QStringLiteral("装配1"), AsmAlignMode::Fixture, 4, &out, &strErr));
    REQUIRE(out.size() == 8);
    CHECK(out[4].strCamera == QStringLiteral("相机1"));
    CHECK(out[6].strCamera == QStringLiteral("相机2"));
    // 20261107 ZJH 点 1、2 在相机1、点 3 在相机2（手改过）：换对治具，补的目标挂各自点原来的相机（点 2 → 相机1，不按轮流给相机2）
    QVector<AsmPosition> vecRef3;
    REQUIRE(asmAlignPositions(AsmAlignMode::Reference, 3, {QStringLiteral("相机1")}, &vecRef3, nullptr));
    vecRef3[2].strCamera = QStringLiteral("相机2");
    REQUIRE(asmRelayoutPositions(createdDef(vecRef3), QStringLiteral("装配1"), AsmAlignMode::Fixture, 3, &out, &strErr));
    REQUIRE(out.size() == 6);
    CHECK(out[2].strName == QStringLiteral("目标2"));
    CHECK(out[2].strCamera == QStringLiteral("相机1"));
    CHECK(out[4].strCamera == QStringLiteral("相机2"));
    // 20261107 ZJH 点 1 的目标、对象在两台相机上（上看 / 下看）：换对基准，上料1 挂对象那台
    QVector<AsmPosition> vecUpDown = vec1;
    vecUpDown[0].strCamera = QStringLiteral("相机2");
    REQUIRE(asmRelayoutPositions(createdDef(vecUpDown), QStringLiteral("装配1"), AsmAlignMode::Reference, 1, &out, &strErr));
    REQUIRE(out.size() == 1);
    CHECK(out[0].strCamera == QStringLiteral("相机1"));
}

TEST_CASE("S1 relayout: custom names stay; target+object forces the camera to fixed mount; a new row's position station never clashes with a kept one; pick-only, bad Marks and an overfull table are refused") {
    QVector<AsmPosition> vec1;
    REQUIRE(asmAlignPositions(AsmAlignMode::Fixture, 1, {QStringLiteral("相机1")}, &vec1, nullptr));
    vec1[1].strName = QStringLiteral("左Mark");                  // 20261107 ZJH 用户起过名的对象
    for (AsmPosition& p : vec1) p.eMount = AsmMount::FollowRot;  // 20261107 ZJH 眼在手上
    AssemblyDef d = createdDef(vec1);
    AsmPosition c;   // 20261107 ZJH 同一台相机的标定点（跟着改固定）
    c.strName = QStringLiteral("标定点1");
    c.strCamera = QStringLiteral("相机1");
    c.eRole = AsmRole::Calib;
    c.nPoint = 0;
    c.eMount = AsmMount::FollowRot;
    c.strStation = QStringLiteral("装配1·标定点1");
    d.vecPositions << c;
    QVector<AsmPosition> out;
    QString strErr;
    REQUIRE_MESSAGE(asmRelayoutPositions(d, QStringLiteral("装配1"), AsmAlignMode::Reference, 1, &out, &strErr), strErr.toStdString());
    REQUIRE(out.size() == 2);
    CHECK(out[0].strName == QStringLiteral("左Mark"));          // 20261107 ZJH 起过的名字不动
    CHECK(out[0].eRole == AsmRole::TargetRef);
    for (const AsmPosition& p : out) CHECK(p.eMount == AsmMount::Fixed);   // 20261107 ZJH 整台相机改固定
    // 20261107 ZJH 留下的行占着「装配1·上料2」这个位置工位名（历史改过名）：新补的点 2 不能起成「上料2」撞它
    QVector<AsmPosition> vecClash = vec1;
    for (AsmPosition& p : vecClash) p.eMount = AsmMount::Fixed;
    vecClash[1].strName = QStringLiteral("对象1");
    vecClash[1].strStation = QStringLiteral("装配1·上料2");
    REQUIRE(asmRelayoutPositions(createdDef(vecClash), QStringLiteral("装配1"), AsmAlignMode::Reference, 2, &out, &strErr));
    REQUIRE(out.size() == 2);
    CHECK(out[0].strStation == QStringLiteral("装配1·上料2"));
    CHECK(out[1].strName != QStringLiteral("上料2"));
    AssemblyDef dClash = createdDef(vecClash);
    dClash.vecPositions = out;
    CHECK(validateAsCreated(dClash).toStdString() == std::string());
    // 20261107 ZJH 拒：只拾取（没有对位方式）、Mark 数越界、表放不下（16 行生产位置 + 标定点）
    AssemblyDef dPick = d;
    dPick.strTemplate = kAsmTemplatePick;
    strErr.clear();
    CHECK_FALSE(asmRelayoutPositions(dPick, QStringLiteral("装配1"), AsmAlignMode::Fixture, 1, &out, &strErr));
    CHECK(strErr.contains(QStringLiteral("拾取")));
    strErr.clear();
    CHECK_FALSE(asmRelayoutPositions(d, QStringLiteral("装配1"), AsmAlignMode::Fixture, 0, &out, &strErr));
    CHECK_FALSE(strErr.isEmpty());
    strErr.clear();
    CHECK_FALSE(asmRelayoutPositions(d, QStringLiteral("装配1"), AsmAlignMode::Custom, 1, &out, &strErr));
    CHECK_FALSE(strErr.isEmpty());
    strErr.clear();
    const QVector<AsmPosition> vecKeep = out;   // 20261107 ZJH 拒了不动输出
    CHECK_FALSE(asmRelayoutPositions(d, QStringLiteral("装配1"), AsmAlignMode::Fixture, asmAlignMaxMarks(AsmAlignMode::Fixture), &out, &strErr));
    CHECK(strErr.contains(QString::number(kAsmMaxPositions)));
    CHECK(tableSig(out) == tableSig(vecKeep));
}

namespace {

// 20261107 ZJH S2 造一行位置（一拍组用例）
AsmPosition shotRow(const QString& strName, const QString& strCam, AsmRole eRole, AsmMount eMount = AsmMount::Fixed) {
    AsmPosition p;           // 20261107 ZJH 一行
    p.strName = strName;     // 20261107 ZJH 位置名
    p.strCamera = strCam;    // 20261107 ZJH 相机
    p.eRole = eRole;         // 20261107 ZJH 用途
    p.eMount = eMount;       // 20261107 ZJH 安装
    return p;                // 20261107 ZJH 交回
}

// 20261107 ZJH S2 分组结果写成一串：组内「,」、组间「|」（失败时一眼看出哪里分错）
std::string groupSig(const QVector<QStringList>& vec) {
    QStringList lst;                                           // 20261107 ZJH 每组一段
    for (const QStringList& g : vec) lst << g.join(QLatin1Char(','));
    return lst.join(QLatin1Char('|')).toStdString();           // 20261107 ZJH 交回
}

}  // namespace

// 20261107 ZJH S2（用户 11-07「产品上是两个 mark，不是直接拍一次就搞定了吗」）：调机「拍」的一拍组
TEST_CASE("S2 shot groups: same camera and side share one shot; target+object rides with object; camera / side / mount / source split; no camera stands alone; table order kept") {
    // 20261107 ZJH 侧：目标 0、对象与目标+对象 1、料 2、标定点 3（同生产拍照阶段）
    CHECK(asmShotSide(AsmRole::Target) == 0);
    CHECK(asmShotSide(AsmRole::Object) == 1);
    CHECK(asmShotSide(AsmRole::TargetRef) == 1);
    CHECK(asmShotSide(AsmRole::Part) == 2);
    CHECK(asmShotSide(AsmRole::Calib) == 3);
    const QString c1 = QStringLiteral("相机1");   // 20261107 ZJH 两台相机
    const QString c2 = QStringLiteral("相机2");
    // 20261107 ZJH 单相机对治具 2 个 Mark + 标定点：目标一组、对象一组、标定点自己一组（组按第一次出现的顺序，组内按表序）
    const QVector<AsmPosition> vecFix = {shotRow(QStringLiteral("目标1"), c1, AsmRole::Target), shotRow(QStringLiteral("对象1"), c1, AsmRole::Object),
                                         shotRow(QStringLiteral("目标2"), c1, AsmRole::Target), shotRow(QStringLiteral("对象2"), c1, AsmRole::Object),
                                         shotRow(QStringLiteral("标定点1"), c1, AsmRole::Calib)};
    CHECK(groupSig(asmShotGroups(vecFix, {})) == std::string("目标1,目标2|对象1,对象2|标定点1"));
    // 20261107 ZJH 目标+对象与对象同一侧（拍对象那一拍一起拍）
    const QVector<AsmPosition> vecRef = {shotRow(QStringLiteral("上料1"), c1, AsmRole::TargetRef), shotRow(QStringLiteral("对象3"), c1, AsmRole::Object),
                                         shotRow(QStringLiteral("上料2"), c1, AsmRole::TargetRef)};
    CHECK(groupSig(asmShotGroups(vecRef, {})) == std::string("上料1,对象3,上料2"));
    // 20261107 ZJH 不同相机分开（同侧也分）
    const QVector<AsmPosition> vecTwoCam = {shotRow(QStringLiteral("对象1"), c1, AsmRole::Object), shotRow(QStringLiteral("对象2"), c2, AsmRole::Object),
                                            shotRow(QStringLiteral("对象3"), c1, AsmRole::Object)};
    CHECK(groupSig(asmShotGroups(vecTwoCam, {})) == std::string("对象1,对象3|对象2"));
    // 20261107 ZJH 不同侧分开：目标 / 对象 / 料 / 标定点各一侧
    const QVector<AsmPosition> vecSides = {shotRow(QStringLiteral("目标1"), c1, AsmRole::Target), shotRow(QStringLiteral("对象1"), c1, AsmRole::Object),
                                           shotRow(QStringLiteral("料1"), c1, AsmRole::Part), shotRow(QStringLiteral("标定点1"), c1, AsmRole::Calib),
                                           shotRow(QStringLiteral("料2"), c1, AsmRole::Part)};
    CHECK(groupSig(asmShotGroups(vecSides, {})) == std::string("目标1|对象1|料1,料2|标定点1"));
    // 20261107 ZJH 安装不同分开（防御：一台相机本该只有一种安装）
    const QVector<AsmPosition> vecMount = {shotRow(QStringLiteral("对象1"), c1, AsmRole::Object, AsmMount::Fixed),
                                           shotRow(QStringLiteral("对象2"), c1, AsmRole::Object, AsmMount::Follow),
                                           shotRow(QStringLiteral("对象3"), c1, AsmRole::Object, AsmMount::Fixed)};
    CHECK(groupSig(asmShotGroups(vecMount, {})) == std::string("对象1,对象3|对象2"));
    // 20261107 ZJH 取图来源不同分开：相机 vs 文件夹、两个不同的文件夹；同一个文件夹同一拍；写 camera 与没给一样
    const QVector<AsmPosition> vecSrc = {shotRow(QStringLiteral("对象1"), c1, AsmRole::Object), shotRow(QStringLiteral("对象2"), c1, AsmRole::Object),
                                         shotRow(QStringLiteral("对象3"), c1, AsmRole::Object), shotRow(QStringLiteral("对象4"), c1, AsmRole::Object),
                                         shotRow(QStringLiteral("对象5"), c1, AsmRole::Object)};
    const QHash<QString, QString> mapSrc{{QStringLiteral("对象2"), QStringLiteral("folder|D:/a")}, {QStringLiteral("对象3"), QStringLiteral("folder|D:/b")},
                                         {QStringLiteral("对象4"), QStringLiteral("folder|D:/a")}, {QStringLiteral("对象5"), QStringLiteral("camera")}};
    CHECK(groupSig(asmShotGroups(vecSrc, mapSrc)) == std::string("对象1,对象5|对象2,对象4|对象3"));
    // 20261107 ZJH 没配相机的各自一组（不与别的没配相机的并）
    const QVector<AsmPosition> vecNoCam = {shotRow(QStringLiteral("对象1"), QString(), AsmRole::Object), shotRow(QStringLiteral("对象2"), QString(), AsmRole::Object),
                                           shotRow(QStringLiteral("对象3"), c1, AsmRole::Object)};
    CHECK(groupSig(asmShotGroups(vecNoCam, {})) == std::string("对象1|对象2|对象3"));
    // 20261107 ZJH 空表 = 没有组
    CHECK(asmShotGroups({}, {}).isEmpty());
}
