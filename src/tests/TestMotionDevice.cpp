// 20261014 ZJH Q11b-T1 / T2 运动控制器插件（设计 docs/superpowers/specs/2026-10-14-quartz-q11b-motion-plugins-design.md §1–§3，裁定 Q11b-R1–R3）：
// 宿主加载假运动插件与三个核验变体；设备包装类经假插件下发、读位置、合并状态、中止、故障与复位；方案 motion 段往返；装配器按方案开设备
#include "MotionDevice.h"
#include "MotionPluginHost.h"
#include "Solution.h"
#include "SolutionAssembler.h"
#include "ToolRegistry.h"
#include "SimCamera.h"
#include <doctest/doctest.h>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QThread>
#include <cmath>
#include <functional>

using namespace quartz::vision;

namespace {

// 20261014 ZJH 全文件共用一个宿主：同一目录只加载一次（宿主约束）
MotionPluginHost& motionHost() {
    static MotionPluginHost s_host;    // 20261014 ZJH 宿主
    static bool s_bLoaded = false;     // 20261014 ZJH 加载过没有
    if (!s_bLoaded) {
        s_host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/motion"));            // 20261102 ZJH 程序目录：演示用的假运动（合格的那个先登记）
        s_host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/testroot/plugins/motion"));   // 20261102 ZJH P4-7：只给用例用的核验变体（不进程序目录）
        s_bLoaded = true;
    }
    return s_host;
}
const QuartzMotionVTable* fakeMotion() { return motionHost().vtableOf(QStringLiteral("Fake")); }   // 20261014 ZJH 假插件的函数表

// 20261014 ZJH 等条件成立（最多 nMs 毫秒，2 ms 一看）
bool waitFor(const std::function<bool()>& fn, int nMs) {
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < nMs) {
        if (fn()) return true;
        QThread::msleep(2);
    }
    return fn();
}

// 20261014 ZJH 这几根轴的状态位（读失败 = 0）
unsigned int flagsOf(const MotionDevice& dev, const QVector<int>& vecAxes, int* pFault = nullptr) {
    unsigned int nFlags = 0;   // 20261014 ZJH 状态位
    dev.status(vecAxes, &nFlags, pFault, nullptr);
    return nFlags;
}

// 20261014 ZJH 一根轴的位置（读失败 = NaN）
double posOf(const MotionDevice& dev, int nAxis) {
    QVector<double> vec;   // 20261014 ZJH 读到的
    if (!dev.readPos({nAxis}, &vec, nullptr) || vec.size() != 1) return std::nan("");
    return vec.at(0);
}

}  // namespace

TEST_CASE("Q11b-T1 motion plugin host: loads the fake plugin by brand at version 1.0; the variants are refused with reasons (a plugin without halt too) or loaded (without reset); table size rule; a missing dir loads 0") {
    REQUIRE(motionHost().brands().contains(QStringLiteral("Fake")));
    const QuartzMotionVTable* pVt = fakeMotion();
    REQUIRE(pVt != nullptr);
    CHECK(pVt->nStructSize == sizeof(QuartzMotionVTable));
    CHECK(MotionPluginHost::vtableSizeOk(static_cast<unsigned int>(QUARTZ_MOTION_VTABLE_SIZE_V10)));
    CHECK_FALSE(MotionPluginHost::vtableSizeOk(static_cast<unsigned int>(QUARTZ_MOTION_VTABLE_SIZE_V10) - 1));
    CHECK_FALSE(MotionPluginHost::vtableSizeOk(static_cast<unsigned int>(sizeof(QuartzMotionVTable)) + 8));
    bool bLoaded = false, bMajor = false, bMinor = false, bDup = false;   // 20261014 ZJH 四个结论各见到没有
    bool bNoHalt = false, bNoReset = false;   // 20261014 ZJH Q11b 评审 A-I4：没有中止的拒、没有复位故障的收
    bool bShort = false;                      // 20261014 ZJH Q11b 变异 H03：表太短的拒
    for (const MotionPluginRecord& r : motionHost().records()) {
        const QString strFile = QFileInfo(r.strFile).fileName();   // 20261014 ZJH 文件名
        if (strFile == QStringLiteral("quartz_motion_fake.dll")) {
            bLoaded = r.bLoaded && r.strVersion == QStringLiteral("1.0") && r.strReason.isEmpty();
        } else if (strFile == QStringLiteral("quartz_motion_fake_major2.dll")) {
            bMajor = !r.bLoaded && r.strReason.contains(QStringLiteral("主版本 2"));
        } else if (strFile == QStringLiteral("quartz_motion_fake_minor9.dll")) {
            bMinor = !r.bLoaded && r.strReason.contains(QStringLiteral("次版本 9"));
        } else if (strFile == QStringLiteral("quartz_motion_fake_dup.dll")) {
            bDup = !r.bLoaded && r.strReason.contains(QStringLiteral("quartz_motion_fake.dll"));   // 20261014 ZJH 点名谁先登记了
        } else if (strFile == QStringLiteral("quartz_motion_fake_nohalt.dll")) {
            bNoHalt = !r.bLoaded && r.strReason.contains(QStringLiteral("halt"));   // 20261014 ZJH 点名缺哪个函数
        } else if (strFile == QStringLiteral("quartz_motion_fake_short.dll")) {
            bShort = !r.bLoaded && r.strReason.contains(QStringLiteral("大小"));   // 20261014 ZJH 拒的是表大小（不是同品牌）
        } else if (strFile == QStringLiteral("quartz_motion_fake_noreset.dll")) {
            bNoReset = r.bLoaded && r.strBrand == QStringLiteral("FakeNoReset");    // 20261014 ZJH 复位可空：照收
        }
    }
    CHECK(bLoaded);
    CHECK(bMajor);
    CHECK(bMinor);
    CHECK(bDup);
    CHECK(bNoHalt);
    CHECK(bNoReset);
    CHECK(bShort);
    const QuartzMotionVTable* pNoReset = motionHost().vtableOf(QStringLiteral("FakeNoReset"));
    REQUIRE(pNoReset != nullptr);
    CHECK(pNoReset->resetFault == nullptr);
    CHECK(pNoReset->halt != nullptr);
    CHECK(motionHost().vtableOf(QStringLiteral("NoSuchBrand")) == nullptr);
    MotionPluginHost other;
    CHECK(other.loadAll(QDir::tempPath() + QStringLiteral("/quartz_no_such_motion_dir_q11b")) == 0);
    CHECK(other.brands().isEmpty());
}

TEST_CASE("Q11b-T1 fake motion: enumerates sim, sim8 and the test device broken; a wrong device name is refused and leaves it closed; sim has 4 axes X / Y / Z / R, sim8 has 8") {
    MotionDevice dev(fakeMotion(), QStringLiteral("M1"));
    CHECK(dev.name() == QStringLiteral("M1"));
    CHECK(dev.brand() == QStringLiteral("Fake"));
    CHECK(dev.enumerate() == QStringList{QStringLiteral("sim"), QStringLiteral("sim8"), QStringLiteral("broken")});   // 20261014 ZJH Q11b 评审 B-I5 多一台用例设备
    QString strErr;
    CHECK_FALSE(dev.open(QStringLiteral("nosuch"), &strErr));
    CHECK(strErr.contains(QStringLiteral("nosuch")));
    CHECK(strErr.contains(QStringLiteral("M1")));
    CHECK_FALSE(dev.isOpen());
    CHECK(dev.axisCount() == 0);                                           // 20261014 ZJH 没打开：轴数 0
    REQUIRE_MESSAGE(dev.open(QStringLiteral("sim"), &strErr), strErr.toStdString());
    CHECK(dev.isConnected());
    REQUIRE(dev.axisCount() == 4);
    CHECK(dev.axisName(0) == QStringLiteral("X"));
    CHECK(dev.axisName(3) == QStringLiteral("R"));
    CHECK(dev.axisName(4).isEmpty());                                      // 20261014 ZJH 越界：空
    CHECK(dev.canHalt());
    CHECK(dev.canResetFault());
    CHECK((flagsOf(dev, {0, 1, 2, 3}) & (QUARTZ_MOTION_ST_READY | QUARTZ_MOTION_ST_INPOS)) == (QUARTZ_MOTION_ST_READY | QUARTZ_MOTION_ST_INPOS));   // 20261014 ZJH 上电就绪、停在原地
    MotionDevice dev8(fakeMotion(), QStringLiteral("M8"));
    REQUIRE_MESSAGE(dev8.open(QStringLiteral("sim8"), &strErr), strErr.toStdString());
    CHECK(dev8.axisCount() == 8);
    CHECK(dev8.axisName(7) == QStringLiteral("A7"));
    dev.close();
    CHECK_FALSE(dev.isOpen());
    CHECK_FALSE(dev.isConnected());
}

TEST_CASE("Q11b-T1 fake motion: moveAbs does not block and clears in-position at once; it arrives later at the target; re-targeting mid-move goes to the new target") {
    MotionDevice dev(fakeMotion(), QStringLiteral("M1"));
    QString strErr;
    REQUIRE_MESSAGE(dev.open(QStringLiteral("sim"), &strErr), strErr.toStdString());
    QElapsedTimer t;
    t.start();
    REQUIRE_MESSAGE(dev.moveAbs({0, 1}, {10.0, -5.0}, &strErr), strErr.toStdString());   // 20261014 ZJH 走 10 mm 要 50 ms
    CHECK(t.elapsed() < 40);                                               // 20261014 ZJH 不阻塞
    CHECK((flagsOf(dev, {0, 1}) & QUARTZ_MOTION_ST_INPOS) == 0u);          // 20261014 ZJH 返回时到位已清
    CHECK((flagsOf(dev, {0, 1}) & QUARTZ_MOTION_ST_MOVING) != 0u);
    REQUIRE(waitFor([&] { return (flagsOf(dev, {0, 1}) & QUARTZ_MOTION_ST_INPOS) != 0u; }, 2000));
    CHECK(posOf(dev, 0) == 10.0);
    CHECK(posOf(dev, 1) == -5.0);
    REQUIRE(dev.moveAbs({0}, {500.0}, &strErr));                           // 20261014 ZJH 走 490 mm（约 2.5 s）
    QThread::msleep(30);
    REQUIRE(dev.moveAbs({0}, {20.0}, &strErr));                            // 20261014 ZJH 途中改目标
    REQUIRE(waitFor([&] { return (flagsOf(dev, {0}) & QUARTZ_MOTION_ST_INPOS) != 0u; }, 2000));
    CHECK(posOf(dev, 0) == 20.0);                                          // 20261014 ZJH 按新目标走到
}

TEST_CASE("Q11b-T1 fake motion: halt mid-move stops part way with in-position off and does not resume; a new move is accepted afterwards") {
    MotionDevice dev(fakeMotion(), QStringLiteral("M1"));
    QString strErr;
    REQUIRE_MESSAGE(dev.open(QStringLiteral("sim"), &strErr), strErr.toStdString());
    REQUIRE(dev.moveAbs({0}, {1000.0}, &strErr));                          // 20261014 ZJH 要走 5 s
    QThread::msleep(50);
    REQUIRE_MESSAGE(dev.halt({0}, &strErr), strErr.toStdString());
    const double dStop = posOf(dev, 0);                                    // 20261014 ZJH 停在哪
    CHECK(dStop > 0.0);
    CHECK(dStop < 500.0);
    const unsigned int nFlags = flagsOf(dev, {0});                         // 20261014 ZJH 停下之后
    CHECK((nFlags & QUARTZ_MOTION_ST_INPOS) == 0u);                        // 20261014 ZJH 没走到：到位保持 0
    CHECK((nFlags & QUARTZ_MOTION_ST_MOVING) == 0u);
    CHECK((nFlags & QUARTZ_MOTION_ST_READY) != 0u);
    QThread::msleep(80);
    CHECK(posOf(dev, 0) == dStop);                                         // 20261014 ZJH 不续走
    REQUIRE(dev.moveAbs({0}, {dStop + 1.0}, &strErr));                     // 20261014 ZJH 之后照收新指令
    REQUIRE(waitFor([&] { return (flagsOf(dev, {0}) & QUARTZ_MOTION_ST_INPOS) != 0u; }, 2000));
}

TEST_CASE("Q11b-T1 fake motion: a target past the soft limit faults the axis with code 42 and stops it; moves are refused while faulted; reset fault clears it") {
    MotionDevice dev(fakeMotion(), QStringLiteral("M1"));
    QString strErr;
    REQUIRE_MESSAGE(dev.open(QStringLiteral("sim"), &strErr), strErr.toStdString());
    REQUIRE(dev.moveAbs({2}, {6000.0}, &strErr));                          // 20261014 ZJH 超软限位 ±5000
    int nFault = 0;                                                        // 20261014 ZJH 故障码
    REQUIRE(waitFor([&] { return (flagsOf(dev, {2}, &nFault) & QUARTZ_MOTION_ST_FAULT) != 0u; }, 2000));
    CHECK(nFault == 42);
    CHECK((flagsOf(dev, {2}) & (QUARTZ_MOTION_ST_READY | QUARTZ_MOTION_ST_MOVING)) == 0u);   // 20261014 ZJH 故障：不就绪、不动
    CHECK((flagsOf(dev, {0, 2}) & QUARTZ_MOTION_ST_FAULT) != 0u);          // 20261014 ZJH 合起来：任一故障
    CHECK((flagsOf(dev, {0, 1}) & QUARTZ_MOTION_ST_FAULT) == 0u);          // 20261014 ZJH 不含故障轴：没故障
    CHECK_FALSE(dev.moveAbs({2}, {1.0}, &strErr));
    CHECK(strErr.contains(QStringLiteral("faulted")));
    CHECK(strErr.contains(QStringLiteral("M1")));
    REQUIRE_MESSAGE(dev.resetFault({2}, &strErr), strErr.toStdString());
    CHECK((flagsOf(dev, {2}) & QUARTZ_MOTION_ST_FAULT) == 0u);
    REQUIRE_MESSAGE(dev.moveAbs({2}, {1.0}, &strErr), strErr.toStdString());   // 20261014 ZJH 复位后照收
    REQUIRE(waitFor([&] { return (flagsOf(dev, {2}) & QUARTZ_MOTION_ST_INPOS) != 0u; }, 2000));
}

TEST_CASE("Q11b-T1 fake motion: status combines only the given axes; one axis moving leaves another axis in position") {
    MotionDevice dev(fakeMotion(), QStringLiteral("M1"));
    QString strErr;
    REQUIRE_MESSAGE(dev.open(QStringLiteral("sim"), &strErr), strErr.toStdString());
    REQUIRE(dev.moveAbs({0}, {1000.0}, &strErr));                          // 20261014 ZJH X 走 5 s
    CHECK((flagsOf(dev, {1}) & QUARTZ_MOTION_ST_INPOS) != 0u);             // 20261014 ZJH Y 没动：到位
    CHECK((flagsOf(dev, {1}) & QUARTZ_MOTION_ST_MOVING) == 0u);
    const unsigned int nBoth = flagsOf(dev, {0, 1});                       // 20261014 ZJH X、Y 合起来
    CHECK((nBoth & QUARTZ_MOTION_ST_INPOS) == 0u);                         // 20261014 ZJH 都到才算
    CHECK((nBoth & QUARTZ_MOTION_ST_MOVING) != 0u);                        // 20261014 ZJH 任一在动
    REQUIRE(dev.halt({0}, &strErr));
}

TEST_CASE("Q11b-T1 motion device: a closed device, a missing plugin function, a bad axis or a count mismatch are refused by name; a null table does not crash") {
    const QuartzMotionVTable* pFake = fakeMotion();
    REQUIRE(pFake != nullptr);
    QuartzMotionVTable vtNoReset = *pFake;                                 // 20261014 ZJH 没有复位故障的插件
    vtNoReset.resetFault = nullptr;
    MotionDevice dev(&vtNoReset, QStringLiteral("M1"));
    QString strErr;
    CHECK_FALSE(dev.moveAbs({0}, {1.0}, &strErr));                         // 20261014 ZJH 没打开
    CHECK(strErr.contains(QStringLiteral("没打开")));
    REQUIRE_MESSAGE(dev.open(QStringLiteral("sim"), &strErr), strErr.toStdString());
    CHECK_FALSE(dev.canResetFault());
    CHECK_FALSE(dev.resetFault({0}, &strErr));
    CHECK(strErr.contains(QStringLiteral("不支持")));
    CHECK_FALSE(dev.moveAbs({4}, {1.0}, &strErr));                         // 20261014 ZJH 轴号越界：包装层先拒
    CHECK(strErr.contains(QStringLiteral("没有轴 4")));
    CHECK_FALSE(dev.moveAbs({0, 1}, {1.0}, &strErr));                      // 20261014 ZJH 个数对不上
    CHECK(strErr.contains(QStringLiteral("2 个轴号对 1 个目标")));        // 20261014 ZJH Q11b 评审 B 变异 #13：说法本身，不只核设备名
    CHECK_FALSE(dev.readPos({-1}, nullptr, &strErr));                      // 20261014 ZJH Q11b 评审 B 变异 #12：负轴号包装层先拒（不靠插件的英文原话）
    CHECK(strErr.contains(QStringLiteral("没有轴 -1")));
    CHECK_FALSE(dev.readPos({}, nullptr, &strErr));                        // 20261014 ZJH 没给轴号
    CHECK(strErr.contains(QStringLiteral("没给轴号")));
    MotionDevice bare(nullptr, QStringLiteral("M0"));                      // 20261014 ZJH 空函数表
    CHECK_FALSE(bare.open(QStringLiteral("sim"), &strErr));
    CHECK(strErr.contains(QStringLiteral("M0")));
    CHECK(bare.axisCount() == 0);
    CHECK(bare.axisName(0).isEmpty());
    CHECK(bare.brand().isEmpty());
    CHECK(bare.enumerate().isEmpty());
}

// ============================================================================
// 20261014 ZJH Q11b-T2 方案 motion 段与装配器开设备（设计 §3，裁定 Q11b-R3）
// ============================================================================

TEST_CASE("Q11b-T2 solution motion section: round trip; absent means not written so old plans stay byte-identical; device names listed") {
    Solution sol = Solution::makeEmpty(QStringLiteral("运动"));
    CHECK_FALSE(sol.toJson().contains(QStringLiteral("motion")));            // 20261014 ZJH 没有段：不写
    sol.motion = QJsonObject{{QStringLiteral("devices"), QJsonObject{{QStringLiteral("M2"), QJsonObject{{QStringLiteral("brand"), QStringLiteral("Fake")},
                                                                                                       {QStringLiteral("device"), QStringLiteral("sim8")}}},
                                                                     {QStringLiteral("M1"), QJsonObject{{QStringLiteral("brand"), QStringLiteral("Fake")},
                                                                                                       {QStringLiteral("device"), QStringLiteral("sim")}}}}}};
    CHECK(sol.motionDeviceNames() == QStringList{QStringLiteral("M1"), QStringLiteral("M2")});   // 20261014 ZJH 键有序
    Solution back;
    QString strErr;
    REQUIRE_MESSAGE(back.fromJson(sol.toJson(), &strErr), strErr.toStdString());
    CHECK(back.motion == sol.motion);
    CHECK(back.extra.isEmpty());                                           // 20261014 ZJH 认得：不进 extra
}

TEST_CASE("Q11b-T2 solution assembler opens the motion devices of the solution; a missing brand names the loaded ones; a bad device name fails by name; no host fails by name") {
    quartz::vision::ToolRegistry registry;
    Solution sol = Solution::makeEmpty(QStringLiteral("运动"));
    sol.motion = QJsonObject{{QStringLiteral("devices"), QJsonObject{{QStringLiteral("M1"), QJsonObject{{QStringLiteral("brand"), QStringLiteral("Fake")},
                                                                                                       {QStringLiteral("device"), QStringLiteral("sim")}}}}}};
    QString strErr;
    {
        quartz::app::SolutionAssembler sa(registry);                       // 20261014 ZJH 没注入宿主
        CHECK_FALSE(sa.build(sol, SimCameraConfig(), &strErr));
        CHECK(strErr.contains(QStringLiteral("M1")));
        CHECK(strErr.contains(QStringLiteral("运动插件")));
    }
    quartz::app::SolutionAssembler sa(registry);
    sa.setMotionHost(&motionHost());
    REQUIRE_MESSAGE(sa.build(sol, SimCameraConfig(), &strErr), strErr.toStdString());
    MotionDevice* pDev = sa.motionDevice(QStringLiteral("M1"));
    REQUIRE(pDev != nullptr);
    CHECK(pDev->isConnected());
    CHECK(pDev->axisCount() == 4);
    CHECK(sa.motionDevice(QStringLiteral("M9")) == nullptr);
    Solution bad = sol;                                                    // 20261014 ZJH 没有这个品牌
    bad.motion = QJsonObject{{QStringLiteral("devices"), QJsonObject{{QStringLiteral("M1"), QJsonObject{{QStringLiteral("brand"), QStringLiteral("Acs")},
                                                                                                       {QStringLiteral("device"), QStringLiteral("sim")}}}}}};
    CHECK_FALSE(sa.build(bad, SimCameraConfig(), &strErr));
    CHECK(strErr.contains(QStringLiteral("Acs")));
    CHECK(strErr.contains(QStringLiteral("Fake")));                       // 20261014 ZJH 列出已加载的品牌
    CHECK(sa.motionDevice(QStringLiteral("M1")) == nullptr);               // 20261014 ZJH 失败回滚：容器清空
    Solution wrongDev = sol;                                               // 20261014 ZJH 插件里没有这台设备
    wrongDev.motion = QJsonObject{{QStringLiteral("devices"), QJsonObject{{QStringLiteral("M1"), QJsonObject{{QStringLiteral("brand"), QStringLiteral("Fake")},
                                                                                                            {QStringLiteral("device"), QStringLiteral("nosuch")}}}}}};
    CHECK_FALSE(sa.build(wrongDev, SimCameraConfig(), &strErr));
    CHECK(strErr.contains(QStringLiteral("nosuch")));
    CHECK(strErr.contains(QStringLiteral("M1")));
}

// 20261014 ZJH Q11b 评审 A-I2 / A-M1 / A-S2：同一台控制器配两项拒（点名两项）；设备名首尾带空白拒；手动停止锁存跨重装、锁着时下发拒、解除后能动
TEST_CASE("Q11b review A-I2 / A-M1 / A-S2 solution assembler: one controller configured twice is refused naming both; a device name with surrounding blanks is refused; a manual-stop hold survives a rebuild and refuses moves until released") {
    quartz::vision::ToolRegistry registry;
    Solution sol = Solution::makeEmpty(QStringLiteral("运动"));
    // 20261014 ZJH 一台假插件设备的设置
    auto fnDev = [](const QString& strDevice) {
        return QJsonObject{{QStringLiteral("brand"), QStringLiteral("Fake")}, {QStringLiteral("device"), strDevice}};
    };
    QString strErr;
    quartz::app::SolutionAssembler sa(registry);
    sa.setMotionHost(&motionHost());
    sol.motion = QJsonObject{{QStringLiteral("devices"), QJsonObject{{QStringLiteral("L"), fnDev(QStringLiteral("sim"))}, {QStringLiteral("R"), fnDev(QStringLiteral(" sim "))}}}};
    CHECK_FALSE(sa.build(sol, SimCameraConfig(), &strErr));                // 20261014 ZJH 同一台（去空白后同名）配两项
    CHECK(strErr.contains(QStringLiteral("「L」")));
    CHECK(strErr.contains(QStringLiteral("「R」")));
    CHECK(strErr.contains(QStringLiteral("同一台控制器")));
    sol.motion = QJsonObject{{QStringLiteral("devices"), QJsonObject{{QStringLiteral(" M1"), fnDev(QStringLiteral("sim"))}}}};
    CHECK_FALSE(sa.build(sol, SimCameraConfig(), &strErr));                // 20261014 ZJH 名字带空白
    CHECK(strErr.contains(QStringLiteral("首尾带空白")));
    sol.motion = QJsonObject{{QStringLiteral("devices"), QJsonObject{{QStringLiteral("M1"), fnDev(QStringLiteral("sim"))}, {QStringLiteral("M2"), fnDev(QStringLiteral("sim8"))}}}};
    REQUIRE_MESSAGE(sa.build(sol, SimCameraConfig(), &strErr), strErr.toStdString());   // 20261014 ZJH 两台不同的设备：照过
    sa.setMotionHeld(QStringLiteral("M1"), true);
    CHECK(sa.isMotionHeld(QStringLiteral("M1")));
    MotionDevice* pDev = sa.motionDevice(QStringLiteral("M1"));
    REQUIRE(pDev != nullptr);
    CHECK(pDev->isHeld());
    CHECK_FALSE(pDev->moveAbs({0}, {1.0}, &strErr));
    CHECK(strErr.contains(QStringLiteral("解除停止")));
    REQUIRE(sa.motionDevice(QStringLiteral("M2")) != nullptr);
    CHECK_FALSE(sa.motionDevice(QStringLiteral("M2"))->isHeld());          // 20261014 ZJH 别的设备不受影响
    REQUIRE_MESSAGE(sa.build(sol, SimCameraConfig(), &strErr), strErr.toStdString());   // 20261014 ZJH 重装
    pDev = sa.motionDevice(QStringLiteral("M1"));
    REQUIRE(pDev != nullptr);
    CHECK(pDev->isHeld());                                                 // 20261014 ZJH 重装后照样锁着
    sa.setMotionHeld(QStringLiteral("M1"), false);
    CHECK_FALSE(pDev->isHeld());
    CHECK_FALSE(sa.isMotionHeld(QStringLiteral("M1")));
    REQUIRE_MESSAGE(pDev->moveAbs({0}, {1.0}, &strErr), strErr.toStdString());   // 20261014 ZJH 解除后能动
}

// 20261102 ZJH P4-7（用户 11-01 现场走查第 15 条）：只给用例用的运动插件变体落 testroot/plugins/motion，程序目录只留演示用的假运动
TEST_CASE("P4-7 test-only motion plugin variants live under testroot, not in the program's plugins/motion; the demo fake stays") {
    const QString strApp = QCoreApplication::applicationDirPath();   // 20261102 ZJH exe 目录
    for (const char* szName : {"quartz_motion_fake_major2.dll", "quartz_motion_fake_minor9.dll", "quartz_motion_fake_dup.dll",
                               "quartz_motion_fake_nohalt.dll", "quartz_motion_fake_noreset.dll", "quartz_motion_fake_short.dll"}) {   // 20261102 ZJH 六个核验变体
        INFO(std::string(szName));   // 20261102 ZJH 失败时点名哪个文件（const char* 会打成地址）
        CHECK_FALSE(QFileInfo::exists(strApp + QStringLiteral("/plugins/motion/") + QString::fromLatin1(szName)));   // 20261102 ZJH 程序目录里没有
        CHECK(QFileInfo::exists(strApp + QStringLiteral("/testroot/plugins/motion/") + QString::fromLatin1(szName)));   // 20261102 ZJH 在用例目录
    }
    CHECK(QFileInfo::exists(strApp + QStringLiteral("/plugins/motion/quartz_motion_fake.dll")));   // 20261102 ZJH 演示用的照旧在程序目录
}
