// 20261014 ZJH Q11b-T5 设备窗口「运动」页的钩子（设计 docs/superpowers/specs/2026-10-14-quartz-q11b-motion-plugins-design.md §5，裁定 Q11b-R7 / R9 / R10）：
// 接真装配器（装配工位的运动输出走运动插件，缺省用设备 M1 的轴 0 / 1 / 2）与假运动插件（sim：X / Y / Z / R；broken：读必失败；FakeNoReset：没有复位）测——
// 快照（轴名按需取、各轴各报状态、读不出如实说）；点动异步（评审 A-S1：起一笔就返回、借着中枢走、界面线程推进收尾、一次只一笔）、
// 借不到拒并点名且不放掉别人的借用；点动超时 / 故障中止这根轴并说明；停止锁住设备（评审 A-S2：之后工位、点动的下发都拒，解除才放开）、
// 停下在走的轴（评审 B-I2）、收掉在途点动、中止在跑的动作；拆工位收掉在途点动；复位只复位报故障的轴；审计条数与内容（只写中文）
#include <doctest/doctest.h>
#include "AsmImageRig.h"         // 图像级装配场景（方案、注册表、组合根）
#include "AsmTriggerHub.h"       // 借用 / 发动作
#include "DeviceMotionHooks.h"   // 被测
#include "Logger.h"              // 审计收进内存
#include "MotionAbi.h"           // 状态位
#include "MotionDevice.h"
#include "MotionPluginHost.h"
#include <QDir>
#include <QJsonObject>
#include <QUuid>
#include <cmath>
#include <limits>

using namespace quartz::assembly;
using quartz::test::AsmImageRig;
using quartz::test::asmWaitFor;

namespace {

// 20261014 ZJH 全文件共用一个运动插件宿主（加载一次）
const quartz::vision::MotionPluginHost& motionHost() {
    static quartz::vision::MotionPluginHost s_host;   // 20261014 ZJH 宿主
    static bool s_bLoaded = false;                    // 20261014 ZJH 加载过没有
    if (!s_bLoaded) {
        s_host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/motion"));            // 20261102 ZJH 程序目录：演示用的假运动（Fake）
        s_host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/testroot/plugins/motion"));   // 20261102 ZJH P4-7：FakeNoReset 只给用例用，落用例目录
        s_bLoaded = true;
    }
    return s_host;
}

// 20261014 ZJH 审计收进内存（同 TestAsmCreate 的 CreateAuditCapture）；要先于场景建、后于场景拆
struct MotionAuditCapture {
    struct MemorySink : quartz::foundation::ILogSink {
        void write(const quartz::foundation::LogEntry&, const QString& strLine) override { QMutexLocker l(&mutex); lines.append(strLine); }
        QStringList snapshot() const { QMutexLocker l(&mutex); return lines; }
        mutable QMutex mutex;
        QStringList lines;
    };
    MotionAuditCapture() : strDir(QDir::tempPath() + QStringLiteral("/quartz_motionhooks_log_") + QUuid::createUuid().toString(QUuid::WithoutBraces)) {
        QDir().mkpath(strDir);
        quartz::foundation::Logger::instance().resetForTests();
        pMem = std::make_shared<MemorySink>();
        quartz::foundation::Logger::instance().addSink(pMem);
        quartz::foundation::LoggerConfig c;
        c.strDir = strDir;
        REQUIRE(quartz::foundation::Logger::instance().start(c));
    }
    ~MotionAuditCapture() {
        quartz::foundation::Logger::instance().resetForTests();
        QDir(strDir).removeRecursively();
    }
    // 20261014 ZJH 含 strKey 的审计条数
    int count(const QString& strKey) {
        REQUIRE(quartz::foundation::Logger::instance().flush());
        int n = 0;
        for (const QString& s : pMem->snapshot()) {
            if (s.contains(QStringLiteral("audit")) && s.contains(strKey)) ++n;
        }
        return n;
    }
    // 20261014 ZJH 最后一条含 strKey 的审计原文（格式「用户 | 动作 | 旧 -> 新」）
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

// 20261014 ZJH 推事件循环直到条件成立（点动驱动在界面线程上靠定时器推进）
bool pumpUntil(const std::function<bool()>& fn, int nMaxMs) {
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < nMaxMs) {
        if (fn()) return true;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
        QThread::msleep(2);
    }
    return fn();
}

// 20261014 ZJH 一个装配工位走运动插件（设备 M1 = 假插件 sim），另有 MB（broken：读必失败）与 MN（FakeNoReset：没有复位）两台；
// 装好跑起来，钩子接真装配器；fnEdit 可再改装配定义（轴映射、标定基准位）
struct MotionRig {
    AsmImageRig rig{1};
    quartz::ui::DeviceHooks hooks;
    // 20261029 ZJH 审核 A6-5：dFreeJogMax = 没有工位定限位的轴点动单步上限（缺省同生产；要在这种轴上走得久的用例给大的）
    explicit MotionRig(int nJogWaitMs = quartz::app::kMotionJogWaitMs, const std::function<void(AssemblyDef*)>& fnEdit = {},
                       double dFreeJogMax = quartz::app::kMotionFreeJogMaxStep) {
        // 20261014 ZJH 一台的设置
        auto fnDev = [](const QString& strBrand, const QString& strDevice) {
            return QJsonObject{{QStringLiteral("brand"), strBrand}, {QStringLiteral("device"), strDevice}};
        };
        QJsonObject devs;   // 20261014 ZJH 方案 motion.devices
        devs.insert(QStringLiteral("M1"), fnDev(QStringLiteral("Fake"), QStringLiteral("sim")));
        devs.insert(QStringLiteral("MB"), fnDev(QStringLiteral("Fake"), QStringLiteral("broken")));
        devs.insert(QStringLiteral("MN"), fnDev(QStringLiteral("FakeNoReset"), QStringLiteral("sim")));
        rig.sol.motion.insert(QStringLiteral("devices"), devs);
        AssemblyDef d;
        QString strErr;
        REQUIRE(assemblyDefOf(*rig.sol.station(QStringLiteral("装配1")), &d, &strErr));
        d.motion.eKind = AsmMotionKind::Plugin;
        d.motion.strDevice = QStringLiteral("M1");
        d.motion.nPollMs = 2;
        // 20261029 ZJH 审核 A6-5：点动要核工位的单次移动限位了——这里的老用例要在工位的轴上走得久（1000 单位 = 5 s），限位放宽；
        // 20261029 ZJH 核限位本身的用例经 fnEdit 换回缺省 ±5
        d.limits.dMaxX = 5000.0;
        d.limits.dMaxY = 5000.0;
        d.limits.dMaxD = 5000.0;
        d.limits.dMinX = -5000.0;
        d.limits.dMinY = -5000.0;
        d.limits.dMinD = -5000.0;
        if (fnEdit) fnEdit(&d);
        storeAssemblyDef(rig.sol.station(QStringLiteral("装配1")), d);
        rig.pMotionHost = &motionHost();
        rig.start();
        quartz::app::installMotionHooks(&hooks, rig.pSa.get(), rig.pAsm.get(), nJogWaitMs, dFreeJogMax);   // 20261014 ZJH 被测
    }
    quartz::vision::MotionDevice* dev(const QString& strName = QStringLiteral("M1")) {
        quartz::vision::MotionDevice* p = rig.pSa->motionDevice(strName);
        REQUIRE(p != nullptr);
        return p;
    }
    AsmTriggerHub* hub() {
        AsmTriggerHub* p = rig.pAsm->hub(QStringLiteral("装配1"));
        REQUIRE(p != nullptr);
        return p;
    }
    // 20261014 ZJH 设备上某根轴此刻的位置
    double pos(int nAxis) {
        QVector<double> vec;
        QString strErr;
        REQUIRE_MESSAGE(dev()->readPos({nAxis}, &vec, &strErr), strErr.toStdString());
        REQUIRE(vec.size() == 1);
        return vec.at(0);
    }
    // 20261014 ZJH 设备上某根轴此刻的状态位
    unsigned int flags(int nAxis) {
        unsigned int nFlags = 0;
        int nCode = 0;
        QString strErr;
        REQUIRE_MESSAGE(dev()->status({nAxis}, &nFlags, &nCode, &strErr), strErr.toStdString());
        return nFlags;
    }
    quartz::ui::MotionJogState jog() { return hooks.fnMotionJogState(); }   // 20261014 ZJH 点动进度
    // 20261014 ZJH 点动一笔并等它收尾：起不了返回假（*pErr 是原因）；收尾了返回到没到位（*pErr 是结论）
    bool jogAndWait(const QString& strDev, int nAxis, double dStep, QString* pErr, int nMaxMs = 8000) {
        const quint64 nSeq0 = jog().nSeq;   // 20261014 ZJH 起之前收尾过几笔
        if (!hooks.fnMotionJog(strDev, nAxis, dStep, pErr)) return false;
        REQUIRE(pumpUntil([&] { return jog().nSeq > nSeq0 && !jog().bActive; }, nMaxMs));
        *pErr = jog().strLast;
        return jog().bLastOk;
    }
};

}   // namespace

TEST_CASE("Q11b-T5 motion hooks snapshot: brand, connection, names on demand, positions and per-axis status; it follows a move; an unreadable device says so instead of not ready; an unknown device is refused by name in every hook") {
    MotionRig r;
    quartz::ui::MotionSnapshot snap;
    QString strErr;
    REQUIRE_MESSAGE(r.hooks.fnMotionSnapshot(QStringLiteral("M1"), true, &snap, &strErr), strErr.toStdString());
    CHECK(snap.strBrand == QStringLiteral("Fake"));
    CHECK(snap.bConnected);
    CHECK(snap.bCanReset);
    CHECK_FALSE(snap.bHeld);
    CHECK(snap.nAxisCount == 4);
    CHECK(snap.lstAxisNames == QStringList{QStringLiteral("X"), QStringLiteral("Y"), QStringLiteral("Z"), QStringLiteral("R")});
    CHECK(snap.vecPos == QVector<double>{0.0, 0.0, 0.0, 0.0});
    REQUIRE(snap.vecAxisFlags.size() == 4);
    for (const unsigned int n : snap.vecAxisFlags) CHECK((n & QUARTZ_MOTION_ST_INPOS) != 0u);   // 20261014 ZJH 评审 A-M3 各轴各报
    CHECK((snap.nFlags & QUARTZ_MOTION_ST_READY) != 0u);
    CHECK((snap.nFlags & QUARTZ_MOTION_ST_INPOS) != 0u);
    CHECK((snap.nFlags & QUARTZ_MOTION_ST_FAULT) == 0u);
    CHECK(snap.strReadErr.isEmpty());
    REQUIRE_MESSAGE(r.hooks.fnMotionSnapshot(QStringLiteral("M1"), false, &snap, &strErr), strErr.toStdString());
    CHECK(snap.lstAxisNames.isEmpty());                                    // 20261014 ZJH 评审 A-M4 平时不取轴名
    CHECK(snap.nAxisCount == 4);
    REQUIRE_MESSAGE(r.dev()->moveAbs({2}, {500.0}, &strErr), strErr.toStdString());   // 20261014 ZJH 外部走一笔（2.5 s）：轴 2 在走、别的到位
    REQUIRE_MESSAGE(r.hooks.fnMotionSnapshot(QStringLiteral("M1"), false, &snap, &strErr), strErr.toStdString());
    CHECK((snap.vecAxisFlags.value(2) & QUARTZ_MOTION_ST_MOVING) != 0u);
    CHECK((snap.vecAxisFlags.value(0) & QUARTZ_MOTION_ST_INPOS) != 0u);
    CHECK((snap.nFlags & QUARTZ_MOTION_ST_INPOS) == 0u);                   // 20261014 ZJH 合起来：有一根没到
    REQUIRE(r.dev()->halt({2}, &strErr));
    // 20261014 ZJH 评审 B-I5：读必失败的设备——照样交回、位置 NaN、状态位 0、带原因
    REQUIRE_MESSAGE(r.hooks.fnMotionSnapshot(QStringLiteral("MB"), true, &snap, &strErr), strErr.toStdString());
    CHECK_FALSE(snap.strReadErr.isEmpty());
    CHECK(snap.strReadErr.contains(QStringLiteral("broken")));
    REQUIRE(snap.vecPos.size() == 2);
    CHECK(std::isnan(snap.vecPos.at(0)));
    CHECK(std::isnan(snap.vecPos.at(1)));
    CHECK(snap.nFlags == 0u);
    // 20261014 ZJH 没装配的设备：每个钩子都拒并点名（停止照样锁上这个名字）
    CHECK_FALSE(r.hooks.fnMotionSnapshot(QStringLiteral("M9"), false, &snap, &strErr));
    CHECK(strErr.contains(QStringLiteral("M9")));
    strErr.clear();
    CHECK_FALSE(r.hooks.fnMotionJog(QStringLiteral("M9"), 0, 0.1, &strErr));
    CHECK(strErr.contains(QStringLiteral("M9")));
    strErr.clear();
    CHECK_FALSE(r.hooks.fnMotionHalt(QStringLiteral("M9"), &strErr));
    CHECK(strErr.contains(QStringLiteral("M9")));
    strErr.clear();
    CHECK_FALSE(r.hooks.fnMotionReset(QStringLiteral("M9"), &strErr));
    CHECK(strErr.contains(QStringLiteral("M9")));
    CHECK(r.rig.pSa->isMotionHeld(QStringLiteral("M9")));                  // 20261014 ZJH 停止先锁名字：装上后照样锁着
    REQUIRE_MESSAGE(r.hooks.fnMotionRelease(QStringLiteral("M9"), &strErr), strErr.toStdString());
    CHECK_FALSE(r.hooks.fnMotionRelease(QStringLiteral("M9"), &strErr));   // 20261014 ZJH 没锁着：不用解除
    CHECK(strErr.contains(QStringLiteral("没被")));
}

TEST_CASE("Q11b review A-S1 motion hooks jog is asynchronous: it returns at once while the station's hub stays lent to the device window until arrival; one jog at a time; audited old to new; bad steps, axes and held devices refused without audit") {
    MotionAuditCapture aud;
    MotionRig r;
    AsmTriggerHub* pHub = r.hub();
    QString strErr;
    QElapsedTimer t;
    t.start();
    REQUIRE_MESSAGE(r.hooks.fnMotionJog(QStringLiteral("M1"), 0, 20.0, &strErr), strErr.toStdString());   // 20261014 ZJH 要走 100 ms
    CHECK(t.elapsed() < 50);                                               // 20261014 ZJH 起了就返回（不等到位）
    CHECK(r.jog().bActive);
    CHECK(pHub->borrower() == QStringLiteral("设备窗口点动"));               // 20261014 ZJH 借着中枢走
    CHECK_FALSE(r.hooks.fnMotionJog(QStringLiteral("M1"), 3, 1.0, &strErr));   // 20261014 ZJH 一次只一笔
    CHECK(strErr.contains(QStringLiteral("还没走完")));
    REQUIRE(pumpUntil([&] { return !r.jog().bActive; }, 3000));
    CHECK(r.jog().bLastOk);
    CHECK(r.jog().strLast.contains(QStringLiteral("点动了")));
    CHECK(r.pos(0) == 20.0);
    CHECK_FALSE(pHub->busy());                                             // 20261014 ZJH 收尾还了
    CHECK(pHub->borrower().isEmpty());
    CHECK(aud.count(QStringLiteral("运动设备点动 M1 轴 0")) == 1);
    CHECK(aud.last(QStringLiteral("运动设备点动 M1 轴 0")).contains(QStringLiteral("| 0.0000 -> 20.0000")));   // 20261014 ZJH 评审 B-I3 旧值、新值各在其位
    REQUIRE_MESSAGE(r.hooks.fnMotionJog(QStringLiteral("M1"), 3, -1.25, &strErr), strErr.toStdString());   // 20261014 ZJH 工位没用的轴：不借
    CHECK(pHub->borrower().isEmpty());
    REQUIRE(pumpUntil([&] { return !r.jog().bActive; }, 3000));
    CHECK(r.pos(3) == -1.25);
    CHECK(aud.count(QStringLiteral("运动设备点动 M1 轴 3")) == 1);
    // 20261014 ZJH 步长不对、轴号越界：拒、不动、不记审计
    CHECK_FALSE(r.hooks.fnMotionJog(QStringLiteral("M1"), 1, 0.0, &strErr));
    CHECK(strErr.contains(QStringLiteral("步长")));
    CHECK_FALSE(r.hooks.fnMotionJog(QStringLiteral("M1"), 1, std::numeric_limits<double>::quiet_NaN(), &strErr));
    CHECK(strErr.contains(QStringLiteral("步长")));
    CHECK_FALSE(r.hooks.fnMotionJog(QStringLiteral("M1"), 1, std::numeric_limits<double>::infinity(), &strErr));
    CHECK(strErr.contains(QStringLiteral("步长")));
    CHECK_FALSE(r.hooks.fnMotionJog(QStringLiteral("M1"), 9, 0.1, &strErr));
    CHECK(strErr.contains(QStringLiteral("轴 9")));
    CHECK_FALSE(pHub->busy());                                             // 20261014 ZJH 失败时借了的也还了
    // 20261014 ZJH 评审 A-S2：锁着的设备点动拒（先解除），不记审计
    r.rig.pSa->setMotionHeld(QStringLiteral("M1"), true);
    CHECK_FALSE(r.hooks.fnMotionJog(QStringLiteral("M1"), 1, 0.5, &strErr));
    CHECK(strErr.contains(QStringLiteral("解除停止")));
    r.rig.pSa->setMotionHeld(QStringLiteral("M1"), false);
    CHECK(r.pos(1) == 0.0);
    CHECK(aud.count(QStringLiteral("运动设备点动 M1")) == 2);
}

TEST_CASE("Q11b-T5 motion hooks jog is refused while the station's hub is lent to someone else, naming the station and the borrower who keeps the loan; axes outside the station's axis map still jog") {
    MotionAuditCapture aud;
    {
        MotionRig r;   // 20261014 ZJH 缺省映射 0 / 1 / 2
        AsmTriggerHub* pHub = r.hub();
        QString strWhy;
        REQUIRE(pHub->borrow(QStringLiteral("精度体检"), &strWhy));
        QString strErr;
        CHECK_FALSE(r.hooks.fnMotionJog(QStringLiteral("M1"), 1, 0.5, &strErr));
        CHECK(strErr.contains(QStringLiteral("装配1")));
        CHECK(strErr.contains(QStringLiteral("精度体检")));
        CHECK(pHub->borrower() == QStringLiteral("精度体检"));            // 20261014 ZJH 没放掉别人的借用
        CHECK(r.pos(1) == 0.0);
        CHECK(aud.count(QStringLiteral("运动设备点动 M1 轴 1")) == 0);
        REQUIRE_MESSAGE(r.jogAndWait(QStringLiteral("M1"), 3, 0.5, &strErr), strErr.toStdString());   // 20261014 ZJH 工位没用的轴照点
        CHECK(r.pos(3) == 0.5);
        CHECK(pHub->borrower() == QStringLiteral("精度体检"));
        REQUIRE_MESSAGE(r.jogAndWait(QStringLiteral("MN"), 1, 0.5, &strErr), strErr.toStdString());   // 20261014 ZJH 别的设备的同号轴：不借装配1 的中枢
        CHECK(pHub->borrower() == QStringLiteral("精度体检"));
        pHub->giveBack(QStringLiteral("精度体检"));
        REQUIRE_MESSAGE(r.jogAndWait(QStringLiteral("M1"), 1, 0.5, &strErr), strErr.toStdString());   // 20261014 ZJH 还了就能点
        CHECK(r.pos(1) == 0.5);
    }
    {
        MotionRig r(quartz::app::kMotionJogWaitMs, [](AssemblyDef* pDef) { pDef->motion.vecAxisMap = {3, 0, 1}; });   // 20261014 ZJH 工位用 3 / 0 / 1
        AsmTriggerHub* pHub = r.hub();
        QString strWhy;
        REQUIRE(pHub->borrow(QStringLiteral("精度体检"), &strWhy));
        QString strErr;
        REQUIRE_MESSAGE(r.jogAndWait(QStringLiteral("M1"), 2, 0.5, &strErr), strErr.toStdString());   // 20261014 ZJH 映射里没有轴 2
        CHECK(r.pos(2) == 0.5);
        CHECK_FALSE(r.hooks.fnMotionJog(QStringLiteral("M1"), 3, 0.5, &strErr));                      // 20261014 ZJH 轴 3 是工位的 X
        CHECK(strErr.contains(QStringLiteral("精度体检")));
        CHECK(r.pos(3) == 0.0);
        pHub->giveBack(QStringLiteral("精度体检"));
    }
}

TEST_CASE("Q11b-T5 motion hooks jog that times out or faults halts that axis and says why; the audit says where it stopped in Chinese; reset clears only the faulted axes and is audited with their codes; a plugin without reset is refused") {
    MotionAuditCapture aud;
    MotionRig r(300, {}, 10000.0);   // 20261014 ZJH 点动只等 300 ms（20261029 ZJH 审核 A6-5：轴 3 不归工位、要点到假插件的软限位外，放宽单步上限）
    AsmTriggerHub* pHub = r.hub();
    QString strErr;
    REQUIRE_MESSAGE(r.hooks.fnMotionJog(QStringLiteral("M1"), 0, 1000.0, &strErr), strErr.toStdString());   // 20261014 ZJH 要走 5 s
    CHECK(pHub->borrower() == QStringLiteral("设备窗口点动"));
    REQUIRE(pumpUntil([&] { return !r.jog().bActive; }, 3000));
    CHECK_FALSE(r.jog().bLastOk);
    INFO("结论：", r.jog().strLast.toStdString());
    CHECK(r.jog().strLast.contains(QStringLiteral("超时")));
    CHECK(r.jog().strLast.contains(QStringLiteral("已中止这根轴")));
    const double dStop = r.pos(0);   // 20261014 ZJH 停在半路
    CHECK(dStop > 1.0);
    CHECK(dStop < 1000.0);
    QThread::msleep(50);
    CHECK(r.pos(0) == dStop);                                             // 20261014 ZJH 中止了：不再走
    CHECK((r.flags(0) & QUARTZ_MOTION_ST_MOVING) == 0u);
    CHECK_FALSE(pHub->busy());                                            // 20261014 ZJH 失败也还
    CHECK(aud.count(QStringLiteral("运动设备点动 M1 轴 0")) == 1);
    CHECK(aud.last(QStringLiteral("运动设备点动 M1 轴 0")).contains(QStringLiteral("超时 300 ms，已中止这根轴")));
    // 20261014 ZJH 故障：轴 3 超软限位，20 ms 后报故障码 42
    CHECK_FALSE(r.jogAndWait(QStringLiteral("M1"), 3, 6000.0, &strErr));
    CHECK(strErr.contains(QStringLiteral("故障码 42")));
    CHECK(strErr.contains(QStringLiteral("已中止这根轴")));
    CHECK(aud.last(QStringLiteral("运动设备点动 M1 轴 3")).contains(QStringLiteral("故障码 42，已中止这根轴")));
    CHECK_FALSE(r.hooks.fnMotionJog(QStringLiteral("M1"), 3, 0.1, &strErr));   // 20261014 ZJH 故障中：设备拒（补发中止），记一条「没下发」
    CHECK(aud.last(QStringLiteral("运动设备点动 M1 轴 3")).contains(QStringLiteral("没下发")));
    quartz::ui::MotionSnapshot snap;
    REQUIRE_MESSAGE(r.hooks.fnMotionSnapshot(QStringLiteral("M1"), false, &snap, &strErr), strErr.toStdString());
    CHECK((snap.nFlags & QUARTZ_MOTION_ST_FAULT) != 0u);
    CHECK(snap.nFaultCode == 42);
    CHECK((snap.vecAxisFlags.value(3) & QUARTZ_MOTION_ST_FAULT) != 0u);   // 20261014 ZJH 各轴里点名的是轴 3
    CHECK((snap.vecAxisFlags.value(0) & QUARTZ_MOTION_ST_FAULT) == 0u);
    // 20261014 ZJH 复位：只复位报故障的轴，审计写复位前的故障码
    REQUIRE_MESSAGE(r.hooks.fnMotionReset(QStringLiteral("M1"), &strErr), strErr.toStdString());
    CHECK(aud.count(QStringLiteral("运动设备复位故障 M1")) == 1);
    CHECK(aud.last(QStringLiteral("运动设备复位故障 M1")).contains(QStringLiteral("轴 3 故障码 42 -> 已复位")));
    REQUIRE_MESSAGE(r.hooks.fnMotionSnapshot(QStringLiteral("M1"), false, &snap, &strErr), strErr.toStdString());
    CHECK((snap.nFlags & QUARTZ_MOTION_ST_FAULT) == 0u);
    REQUIRE_MESSAGE(r.jogAndWait(QStringLiteral("M1"), 3, 0.1, &strErr), strErr.toStdString());   // 20261014 ZJH 复位后能点
    // 20261014 ZJH 没故障时复位：照样复位，审计写「没故障」
    REQUIRE_MESSAGE(r.hooks.fnMotionReset(QStringLiteral("M1"), &strErr), strErr.toStdString());
    CHECK(aud.count(QStringLiteral("运动设备复位故障 M1")) == 2);
    CHECK(aud.last(QStringLiteral("运动设备复位故障 M1")).contains(QStringLiteral("没故障 -> 已复位")));
    // 20261014 ZJH 插件没有复位故障：快照说不能复位、复位拒（不记审计）
    REQUIRE_MESSAGE(r.hooks.fnMotionSnapshot(QStringLiteral("MN"), false, &snap, &strErr), strErr.toStdString());
    CHECK_FALSE(snap.bCanReset);
    CHECK_FALSE(r.hooks.fnMotionReset(QStringLiteral("MN"), &strErr));
    CHECK(strErr.contains(QStringLiteral("不支持")));
    CHECK(aud.count(QStringLiteral("运动设备复位故障 MN")) == 0);
}

TEST_CASE("Q11b review A-S2 / B-I2 motion hooks halt: a moving axis no station uses is stopped by the device halt itself; the in-flight jog is closed as stopped; the device stays held so jogs and station moves are refused until released; every halt and release is audited") {
    MotionAuditCapture aud;
    MotionRig r(quartz::app::kMotionJogWaitMs, {}, 2000.0);   // 20261029 ZJH 审核 A6-5：轴 3 不归工位、要走得久——放宽没定限位的轴的单步上限
    QString strErr;
    REQUIRE_MESSAGE(r.hooks.fnMotionJog(QStringLiteral("M1"), 3, 1000.0, &strErr), strErr.toStdString());   // 20261014 ZJH 轴 3 不归工位：只有设备停止能停它
    REQUIRE(asmWaitFor([&] { return (r.flags(3) & QUARTZ_MOTION_ST_MOVING) != 0u; }, 2000));
    REQUIRE_MESSAGE(r.hooks.fnMotionHalt(QStringLiteral("M1"), &strErr), strErr.toStdString());
    CHECK((r.flags(3) & QUARTZ_MOTION_ST_MOVING) == 0u);                   // 20261014 ZJH 当场停了（不靠点动收尾）
    const double dStop = r.pos(3);
    CHECK(dStop < 1000.0);
    QThread::msleep(50);
    CHECK(r.pos(3) == dStop);
    CHECK_FALSE(r.jog().bActive);                                          // 20261014 ZJH 在途点动当场收掉
    CHECK_FALSE(r.jog().bLastOk);
    CHECK(r.jog().strLast.contains(QStringLiteral("被停止")));
    CHECK(aud.last(QStringLiteral("运动设备点动 M1 轴 3")).contains(QStringLiteral("被停止")));
    CHECK(aud.count(QStringLiteral("运动设备手动停止 M1")) == 1);
    CHECK(aud.last(QStringLiteral("运动设备手动停止 M1")).contains(QStringLiteral("已中止全部轴并锁住")));
    // 20261014 ZJH 锁着：点动、工位的下发都拒
    CHECK(r.rig.pSa->isMotionHeld(QStringLiteral("M1")));
    quartz::ui::MotionSnapshot snap;
    REQUIRE_MESSAGE(r.hooks.fnMotionSnapshot(QStringLiteral("M1"), false, &snap, &strErr), strErr.toStdString());
    CHECK(snap.bHeld);
    CHECK_FALSE(r.hooks.fnMotionJog(QStringLiteral("M1"), 3, 0.1, &strErr));
    CHECK(strErr.contains(QStringLiteral("解除停止")));
    const std::shared_ptr<AsmRuntime> pRt = r.rig.pAsm->runtime(QStringLiteral("装配1"));
    REQUIRE(pRt != nullptr);
    bool bTimeout = false;
    CHECK_FALSE(pRt->motion()->moveAbsolute(quartz::align::Axis3{0.1, 0.0, 0.0}, 2000, nullptr, &bTimeout, &strErr));
    CHECK(strErr.contains(QStringLiteral("锁住了")));
    // 20261014 ZJH 解除：记审计，之后能动
    REQUIRE_MESSAGE(r.hooks.fnMotionRelease(QStringLiteral("M1"), &strErr), strErr.toStdString());
    CHECK(aud.count(QStringLiteral("运动设备解除停止 M1")) == 1);
    CHECK_FALSE(r.rig.pSa->isMotionHeld(QStringLiteral("M1")));
    REQUIRE_MESSAGE(r.jogAndWait(QStringLiteral("M1"), 3, 0.25, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(pRt->motion()->moveAbsolute(quartz::align::Axis3{0.1, 0.0, 0.0}, 2000, nullptr, &bTimeout, &strErr), strErr.toStdString());
    // 20261014 ZJH 评审 B-M9：停一台读不到状态的设备也记审计
    CHECK(r.hooks.fnMotionHalt(QStringLiteral("MB"), &strErr));            // 20261014 ZJH broken 能中止（只是读不出）
    CHECK(aud.count(QStringLiteral("运动设备手动停止 MB")) == 1);
}

TEST_CASE("Q11b-T5 motion hooks during a station action: a jog on the station's axis is refused naming the running action, an unused axis still jogs; halt stops the device and aborts the action at once (aborted, not a move timeout)") {
    MotionAuditCapture aud;
    // 20261014 ZJH 标定走位先去基准位 X 2000（要走 10 s，到位超时也是 10 s）：停止不中止动作的话要等满 10 s
    MotionRig r(quartz::app::kMotionJogWaitMs, [](AssemblyDef* pDef) {
        for (AsmPosition& pos : pDef->vecPositions) {
            pos.bCalibBase = true;
            pos.axisCalibBase = quartz::align::Axis3{2000.0, 0.0, 0.0};
        }
    });
    AsmTriggerHub* pHub = r.hub();
    QMutex m;
    bool bDone = false;
    AsmCompletion got;
    const int nId = pHub->addListener([&](const AsmCompletion& c) { QMutexLocker l(&m); got = c; bDone = true; });
    quint64 nReq = 0;
    AsmErr eErr = AsmErr::None;
    QString strMsg;
    REQUIRE_MESSAGE(pHub->fire(AsmRequest{AsmAction::Calibrate, AsmSource::Manual, -1, 7}, &nReq, &eErr, &strMsg), strMsg.toStdString());
    const bool bMoving = asmWaitFor([&] { return (r.flags(0) & QUARTZ_MOTION_ST_MOVING) != 0u; }, 10000);   // 20261014 ZJH 动作在走
    if (!bMoving) {
        QMutexLocker l(&m);
        INFO("动作结局：", got.strErr.toStdString());
        REQUIRE(bMoving);
    }
    QString strErr;
    CHECK_FALSE(r.hooks.fnMotionJog(QStringLiteral("M1"), 0, 0.1, &strErr));
    CHECK(strErr.contains(QStringLiteral("装配1")));
    CHECK(strErr.contains(QStringLiteral("有动作在跑")));
    REQUIRE_MESSAGE(r.jogAndWait(QStringLiteral("M1"), 3, 0.25, &strErr), strErr.toStdString());   // 20261014 ZJH 工位没用的轴照点
    CHECK(r.pos(3) == 0.25);
    QElapsedTimer t;
    t.start();
    REQUIRE_MESSAGE(r.hooks.fnMotionHalt(QStringLiteral("M1"), &strErr), strErr.toStdString());
    const bool bDoneSoon = asmWaitFor([&] { QMutexLocker l(&m); return bDone; }, 3000);   // 20261014 ZJH 当场回（不等 10 s 的到位超时）
    const qint64 nMs = t.elapsed();
    if (!bDoneSoon) REQUIRE(asmWaitFor([&] { QMutexLocker l(&m); return bDone; }, 15000));   // 20261014 ZJH 没当场回：等它超时收尾再报
    pHub->removeListener(nId);
    CHECK(bDoneSoon);
    INFO("停止到回复：", nMs, " ms");
    CHECK(nMs < 3000);
    {
        QMutexLocker l(&m);
        INFO("动作结局：", got.strErr.toStdString());
        CHECK_FALSE(got.bOk);
        CHECK(got.eErr == AsmErr::Aborted);
    }
    const double dStop = r.pos(0);   // 20261014 ZJH 停在半路
    CHECK(dStop < 2000.0);
    QThread::msleep(50);
    CHECK(r.pos(0) == dStop);
    CHECK(aud.count(QStringLiteral("运动设备手动停止 M1")) == 1);
    REQUIRE_MESSAGE(r.hooks.fnMotionRelease(QStringLiteral("M1"), &strErr), strErr.toStdString());   // 20261014 ZJH 收尾放开（场景析构不受锁影响）
}

TEST_CASE("Q11b review A-S1 motion hooks: a teardown (stop or rebuild) closes an in-flight jog first: the axis is halted, the hub given back, the jog audited") {
    MotionAuditCapture aud;
    MotionRig r;
    AsmTriggerHub* pHub = r.hub();
    QString strErr;
    REQUIRE_MESSAGE(r.hooks.fnMotionJog(QStringLiteral("M1"), 0, 1000.0, &strErr), strErr.toStdString());   // 20261014 ZJH 工位的轴，借着中枢
    CHECK(pHub->borrower() == QStringLiteral("设备窗口点动"));
    REQUIRE(asmWaitFor([&] { return (r.flags(0) & QUARTZ_MOTION_ST_MOVING) != 0u; }, 2000));
    r.rig.pSa->stopAll();                                                  // 20261014 ZJH 停机：拆工位钩子先收掉点动
    CHECK_FALSE(r.jog().bActive);
    CHECK_FALSE(r.jog().bLastOk);
    CHECK(r.jog().strLast.contains(QStringLiteral("重建或停机")));
    CHECK((r.flags(0) & QUARTZ_MOTION_ST_MOVING) == 0u);                   // 20261014 ZJH 这根轴中止了
    CHECK(aud.last(QStringLiteral("运动设备点动 M1 轴 0")).contains(QStringLiteral("装配重建或停机，已中止这根轴")));
}

// 20261029 ZJH 审核 A6-5：设备窗口点动原来只核「步长是非零有限数」，步长框最大 100——一下就能走 100 mm / 100°，没有一层软件核过目标。
// 20261029 ZJH 现在：用到这根轴的装配工位按它定义的单次移动限位核（正反两个方向都核），越界拒并点名工位与哪条限位；
// 20261029 ZJH 没有工位给这根轴定限位（轴不归任何装配工位）时单步最多 kMotionFreeJogMaxStep。拒的时候不动、不借中枢、不记审计
TEST_CASE("Audit A6-5 motion hooks jog: a step past the single-move limit of the assembly station using the axis is refused naming the station and the limit; an axis no station limits is capped; refusals move nothing and are not audited") {
    MotionAuditCapture aud;   // 20261029 ZJH 审计收进内存
    {
        // 20261029 ZJH 工位用缺省限位 ±5 mm / ±5°（XYθ 平台、缺省映射：轴 0 = X、轴 1 = Y、轴 2 = 转角）
        MotionRig r(quartz::app::kMotionJogWaitMs, [](AssemblyDef* pDef) { pDef->limits = quartz::align::AxisMoveLimit{}; });
        QString strErr;   // 20261029 ZJH 拒的原因
        // 20261029 ZJH 这段测：X 轴 6 mm 超 +5、−6 mm 超 −5，都拒并点名工位与 X 限位
        CHECK_FALSE(r.hooks.fnMotionJog(QStringLiteral("M1"), 0, 6.0, &strErr));
        INFO("refusal: " << strErr.toStdString());
        CHECK(strErr.contains(QStringLiteral("装配1")));   // 20261029 ZJH 点名工位
        CHECK(strErr.contains(QStringLiteral("X")));       // 20261029 ZJH 点名哪条限位
        CHECK_FALSE(r.hooks.fnMotionJog(QStringLiteral("M1"), 0, -6.0, &strErr));   // 20261029 ZJH 负方向同样核
        // 20261029 ZJH 这段测：转角轴 6° 超 5°，拒并点名转角限位
        CHECK_FALSE(r.hooks.fnMotionJog(QStringLiteral("M1"), 2, 6.0, &strErr));
        CHECK(strErr.contains(QStringLiteral("转角")));
        CHECK(r.pos(0) == 0.0);              // 20261029 ZJH 没动
        CHECK(r.pos(2) == 0.0);
        CHECK_FALSE(r.hub()->busy());        // 20261029 ZJH 没借中枢
        CHECK(aud.count(QStringLiteral("运动设备点动 M1")) == 0);   // 20261029 ZJH 拒的不记审计（没碰设备）
        // 20261029 ZJH 这段测：限位内照走
        REQUIRE_MESSAGE(r.jogAndWait(QStringLiteral("M1"), 1, 4.5, &strErr), strErr.toStdString());
        CHECK(r.pos(1) == 4.5);
        // 20261029 ZJH 这段测：轴 3 不归任何工位——单步上限 kMotionFreeJogMaxStep，超了拒并说出上限；之内照走
        CHECK_FALSE(r.hooks.fnMotionJog(QStringLiteral("M1"), 3, quartz::app::kMotionFreeJogMaxStep + 1.0, &strErr));
        CHECK(strErr.contains(QString::number(quartz::app::kMotionFreeJogMaxStep)));   // 20261029 ZJH 说出上限
        CHECK(r.pos(3) == 0.0);
        REQUIRE_MESSAGE(r.jogAndWait(QStringLiteral("M1"), 3, 9.0, &strErr), strErr.toStdString());
        CHECK(r.pos(3) == 9.0);
    }
}
