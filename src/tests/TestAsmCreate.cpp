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
#include <memory>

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
    for (const char* sz : {"pick", "place"}) {
        const AsmChoice c = choiceOf(tpl, QString::fromLatin1(sz));
        CHECK_FALSE(c.bAvailable);
        CHECK(c.strWhyNot.contains(QStringLiteral("Q9")));
    }
    const QVector<AsmChoice> plat = asmPlatformChoices();
    CHECK(choiceOf(plat, QStringLiteral("xyd")).bAvailable);
    CHECK(choiceOf(plat, QStringLiteral("uvw")).strWhyNot.contains(QStringLiteral("Q4")));
    CHECK(choiceOf(plat, QStringLiteral("robot")).strWhyNot.contains(QStringLiteral("Q9")));
    const QVector<AsmChoice> mount = asmMountChoices();
    CHECK(choiceOf(mount, QStringLiteral("fixed")).bAvailable);
    CHECK(choiceOf(mount, QStringLiteral("follow")).strWhyNot.contains(QStringLiteral("Q10")));
    const QVector<AsmChoice> trigNo = asmTriggerChoices(false);
    CHECK(choiceOf(trigNo, QStringLiteral("manual")).bAvailable);
    CHECK_FALSE(choiceOf(trigNo, QStringLiteral("plc")).bAvailable);
    CHECK(choiceOf(trigNo, QStringLiteral("plc")).strWhyNot.contains(QStringLiteral("通道")));
    CHECK(choiceOf(trigNo, QStringLiteral("io")).strWhyNot.contains(QStringLiteral("Q13")));
    CHECK(choiceOf(trigNo, QStringLiteral("robot")).strWhyNot.contains(QStringLiteral("Q9")));
    CHECK(choiceOf(trigNo, QStringLiteral("opcua")).strWhyNot.contains(QStringLiteral("Q15")));
    CHECK_FALSE(choiceOf(trigNo, QStringLiteral("bv")).bAvailable);
    CHECK(choiceOf(asmTriggerChoices(true), QStringLiteral("plc")).bAvailable);
    CHECK(choiceOf(asmMotionChoices(false), QStringLiteral("sim")).bAvailable);
    CHECK_FALSE(choiceOf(asmMotionChoices(false), QStringLiteral("plc")).bAvailable);
    CHECK(choiceOf(asmMotionChoices(true), QStringLiteral("plc")).bAvailable);
}
