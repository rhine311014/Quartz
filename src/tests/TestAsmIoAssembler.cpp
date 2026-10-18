// 20261018 ZJH Q13e-T4 装配工位数字 I/O 触发的组合根（设计 docs/superpowers/specs/2026-10-18-quartz-q13e-io-control-design.md R8、R10）。
// 图像级场景照 AsmImageRig；IO 设备是方案 io.devices 里的假 IO（8 入 8 出、输出 k 回环到输入 k）。
// ① 装配期：设备不在 io.devices、动作输入线 / 握手输出线超出路数，点名拒；装配工位自己的工位触发设成 IO 拒（那条路绕过中枢）。
// ② 端到端：经设备的回环把动作输入线置 1 → 中枢收到来源 IO 的动作 → 完成线置 1；撤掉 → 完成线回 0
#include <doctest/doctest.h>
#include "AsmImageRig.h"     // 图像级场景夹具
#include "IoPluginHost.h"    // 假 IO 插件

#include <QJsonObject>
#include <QThread>

using namespace quartz::assembly;
using quartz::test::AsmImageRig;
using quartz::test::asmWaitFor;

namespace {

// 20261018 ZJH IO 插件宿主（进程内只装一次：插件 DLL 不卸载）
quartz::vision::IoPluginHost& ioTrigHost() {
    static quartz::vision::IoPluginHost s_host;
    static bool s_bLoaded = false;
    if (!s_bLoaded) {
        s_host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/io"));
        s_bLoaded = true;
    }
    return s_host;
}

// 20261018 ZJH 改方案里装配工位的定义（只改触发段：位置表不动，主干不用重生成）
void useIo(AsmImageRig& rig, const AsmIoDef& io) {
    quartz::vision::StationDef* pSt = rig.sol.station(QStringLiteral("装配1"));
    REQUIRE(pSt != nullptr);
    AssemblyDef d;
    QString strErr;
    REQUIRE(assemblyDefOf(*pSt, &d, &strErr));
    d.io = io;
    storeAssemblyDef(pSt, d);
    rig.def = d;
}

// 20261018 ZJH 一份合法的数字 I/O 触发：输入 0 = 拍目标，输出 1 忙、2 完成、3 OK、4 NG
AsmIoDef ioOf() {
    AsmIoDef io;
    io.bEnabled = true;
    io.strDevice = QStringLiteral("IO1");
    io.nPollMs = 2;
    io.vecActions = {AsmIoAction{static_cast<int>(AsmAction::Target), 0}};
    io.nBusy = 1;
    io.nDone = 2;
    io.nOk = 3;
    io.nNg = 4;
    return io;
}

// 20261018 ZJH Q13e 评审 B-M13：置动作输入直到中枢收到来源 IO 的这一单——监听线程的第一拍要是晚于置输入，会当成上次遗留回出错 + 完成，
// 那就像 PLC 一样撤回 0、等完成清掉再置一次（不靠 msleep 赶第一拍）
void raiseUntilAccepted(quartz::vision::IoDevice* pDev, const std::function<bool(int)>& outOf, AsmTriggerHub* pHub) {
    QString strErr;   // 20261018 ZJH 写不进的原因
    for (int nTry = 0; nTry < 3; ++nTry) {
        REQUIRE(pDev->writeOutput(0, true, &strErr));   // 20261018 ZJH 假 IO 输出 0 回环到输入 0
        REQUIRE(asmWaitFor([&] { return outOf(1) || outOf(2); }, 60000));   // 20261018 ZJH 忙（受理了）或完成（遗留回的、或已做完）
        if (outOf(1)) return;                                     // 20261018 ZJH 受理了、还在做
        if (pHub->last().req.eSource == AsmSource::Io) return;   // 20261018 ZJH 受理了、已经做完（中枢收到过来源 IO 的这一单）
        REQUIRE(pDev->writeOutput(0, false, &strErr));   // 20261018 ZJH 遗留：撤回 0、等完成清掉，再来
        REQUIRE(asmWaitFor([&] { return !outOf(2); }, 5000));
    }
    FAIL("io action never accepted");
}

// 20261018 ZJH 装一遍（不跑）：返回组合根装没装上，*pErr 写原因
bool buildOnce(AsmImageRig& rig, QString* pErr) {
    if (rig.pAsm) rig.pAsm->beforeTeardown();
    rig.pAsm.reset();
    rig.pSa.reset();
    rig.pSa = std::make_unique<quartz::app::SolutionAssembler>(rig.registry);
    rig.pSa->setIoHost(&ioTrigHost());
    rig.pAsm = std::make_unique<quartz::app::AssemblyAssembler>(rig.pDir);
    rig.pAsm->setDataRoot(rig.strRoot);
    REQUIRE_MESSAGE(rig.pAsm->prepare(rig.sol, pErr), pErr->toStdString());
    REQUIRE_MESSAGE(rig.pSa->build(rig.sol, quartz::vision::SimCameraConfig(), pErr), pErr->toStdString());
    pErr->clear();
    return rig.pAsm->build(rig.sol, *rig.pSa, pErr);
}

}   // namespace

TEST_CASE("Q13e-T4 io assembler: a device missing from io.devices or lines beyond the device fail assembly by name; an assembly station whose own trigger is IO is refused") {
    AsmImageRig rig(1);
    QString strErr;
    // 20261018 ZJH 方案里没有 IO1
    useIo(rig, ioOf());
    CHECK_FALSE(buildOnce(rig, &strErr));
    CHECK(strErr.contains(QStringLiteral("IO1")));
    CHECK(strErr.contains(QStringLiteral("io.devices")));
    // 20261018 ZJH 有了；动作输入线 9 超出 8 路输入
    rig.sol.io.insert(QStringLiteral("devices"), QJsonObject{{QStringLiteral("IO1"), QJsonObject{{QStringLiteral("brand"), QStringLiteral("Fake")}, {QStringLiteral("device"), QStringLiteral("sim")}}}});
    AsmIoDef io = ioOf();
    io.vecActions[0].nLine = 9;
    useIo(rig, io);
    CHECK_FALSE(buildOnce(rig, &strErr));
    CHECK(strErr.contains(QStringLiteral("输入线 9")));
    // 20261018 ZJH 握手输出线 8 超出 8 路输出
    io = ioOf();
    io.nNg = 8;
    useIo(rig, io);
    CHECK_FALSE(buildOnce(rig, &strErr));
    CHECK(strErr.contains(QStringLiteral("输出线 8")));
    // 20261018 ZJH 合法：装得上
    useIo(rig, ioOf());
    CHECK_MESSAGE(buildOnce(rig, &strErr), strErr.toStdString());
    // 20261018 ZJH 装配工位自己的工位触发设成 IO：拒并给出路（设计 R10）
    useIo(rig, AsmIoDef{});
    quartz::vision::StationDef* pSt = rig.sol.station(QStringLiteral("装配1"));
    REQUIRE(pSt != nullptr);
    pSt->trigger = quartz::vision::TriggerMode::Io;
    pSt->strIoDevice = QStringLiteral("IO1");
    pSt->nIoLine = 0;
    CHECK_FALSE(buildOnce(rig, &strErr));
    CHECK(strErr.contains(QStringLiteral("工位触发设成了 IO")));
    CHECK(strErr.contains(QStringLiteral("数字 I/O")));
}

TEST_CASE("Q13e-T4 io assembler: an action line raised over the fake IO loopback reaches the hub with source IO and the handshake completes") {
    AsmImageRig rig(1);
    rig.sol.io.insert(QStringLiteral("devices"), QJsonObject{{QStringLiteral("IO1"), QJsonObject{{QStringLiteral("brand"), QStringLiteral("Fake")}, {QStringLiteral("device"), QStringLiteral("sim")}}}});
    useIo(rig, ioOf());
    rig.pIoHost = &ioTrigHost();
    rig.start();
    AsmTriggerHub* pHub = rig.pAsm->hub(QStringLiteral("装配1"));
    REQUIRE(pHub != nullptr);
    quartz::vision::IoDevice* pDev = rig.pSa->ioDevice(QStringLiteral("IO1"));
    REQUIRE(pDev != nullptr);
    const auto outOf = [pDev](int nLine) {   // 20261018 ZJH 读一根输出
        bool bOn = false;
        QString strErr;
        pDev->readOutput(nLine, &bOn, &strErr);
        return bOn;
    };
    // 20261018 ZJH Q13e 评审 B-M13：置输入直到受理（第一拍撞上就当遗留，撤回再置）；假 IO 输出 0 回环到输入 0（拍目标那根）
    QString strErr;
    raiseUntilAccepted(pDev, outOf, pHub);
    REQUIRE(asmWaitFor([&] { return outOf(2); }, 60000));   // 20261018 ZJH 完成
    CHECK(pHub->last().req.eSource == AsmSource::Io);
    CHECK(pHub->last().req.eAction == AsmAction::Target);
    CHECK_FALSE(outOf(1));   // 20261018 ZJH 忙已落
    CHECK(outOf(3) == pHub->last().bOk);   // 20261018 ZJH OK 线跟着这一单的判定
    REQUIRE(pDev->writeOutput(0, false, &strErr));
    REQUIRE(asmWaitFor([&] { return !outOf(2); }, 5000));   // 20261018 ZJH 撤了：完成回 0
}

// 20261018 ZJH Q13e 评审修正：输入线正好等于路数（A3）、同一台设备的线占用（B-I4 / A-M4）、拆工位时在跑的那一单收尾且之后不再动作（A6）
TEST_CASE("Q13e review io assembler: an input line equal to the input count fails; a line claimed twice on one device fails by name; an io output on the tower or a station result line fails") {
    AsmImageRig rig(1);
    QString strErr;
    rig.sol.io.insert(QStringLiteral("devices"), QJsonObject{{QStringLiteral("IO1"), QJsonObject{{QStringLiteral("brand"), QStringLiteral("Fake")}, {QStringLiteral("device"), QStringLiteral("sim")}}}});
    AsmIoDef io = ioOf();
    io.vecActions[0].nLine = 8;   // 20261018 ZJH 8 路输入：0–7
    useIo(rig, io);
    CHECK_FALSE(buildOnce(rig, &strErr));
    CHECK(strErr.contains(QStringLiteral("输入线 8")));
    // 20261018 ZJH 塔灯占着输出 3（数字 I/O 的 OK）
    useIo(rig, ioOf());
    rig.sol.io.insert(QStringLiteral("tower"), QJsonObject{{QStringLiteral("device"), QStringLiteral("IO1")}, {QStringLiteral("green"), 3}});
    CHECK_FALSE(buildOnce(rig, &strErr));
    CHECK(strErr.contains(QStringLiteral("IO1")));
    CHECK(strErr.contains(QStringLiteral("输出线 3")));
    CHECK(strErr.contains(QStringLiteral("塔灯")));
    rig.sol.io.remove(QStringLiteral("tower"));
    quartz::vision::StationDef* pPos = rig.sol.station(rig.def.vecPositions.first().strStation);
    REQUIRE(pPos != nullptr);
    pPos->strOutputDevice = QStringLiteral("IO1");   // 20261018 ZJH 位置工位的结果输出占输出 4（数字 I/O 的 NG）
    pPos->nOkLine = 4;
    CHECK_FALSE(buildOnce(rig, &strErr));
    CHECK(strErr.contains(QStringLiteral("输出线 4")));
    pPos->strOutputDevice.clear();
    pPos->nOkLine = -1;
    CHECK_MESSAGE(buildOnce(rig, &strErr), strErr.toStdString());
}

TEST_CASE("Q13e review io assembler: a teardown while an IO job may still be running ends with done and no busy, and afterwards a raised input starts nothing (A6)") {
    AsmImageRig rig(1);
    rig.sol.io.insert(QStringLiteral("devices"), QJsonObject{{QStringLiteral("IO1"), QJsonObject{{QStringLiteral("brand"), QStringLiteral("Fake")}, {QStringLiteral("device"), QStringLiteral("sim")}}}});
    useIo(rig, ioOf());
    rig.pIoHost = &ioTrigHost();
    rig.start();
    quartz::vision::IoDevice* pDev = rig.pSa->ioDevice(QStringLiteral("IO1"));
    REQUIRE(pDev != nullptr);
    const auto outOf = [pDev](int nLine) {
        bool bOn = false;
        QString strErr;
        pDev->readOutput(nLine, &bOn, &strErr);
        return bOn;
    };
    QString strErr;
    AsmTriggerHub* pHub = rig.pAsm->hub(QStringLiteral("装配1"));
    REQUIRE(pHub != nullptr);
    raiseUntilAccepted(pDev, outOf, pHub);   // 20261018 ZJH 第一拍撞上就当遗留：撤回 0 再置一次
    rig.pAsm->beforeTeardown();         // 20261018 ZJH 拆工位（重装 / 停机都走它）
    CHECK(outOf(2));                    // 20261018 ZJH 完成（做完回的，或被中止回的出错 + 完成）
    CHECK_FALSE(outOf(1));              // 20261018 ZJH 忙已落
    REQUIRE(pDev->writeOutput(0, false, &strErr));
    QThread::msleep(100);
    CHECK(outOf(2));                    // 20261018 ZJH Q13e 变异 A6b：拆了以后没人动线——撤了输入「完成」照旧挂着（下一代第一拍才清）
    REQUIRE(pDev->writeOutput(0, true, &strErr));
    QThread::msleep(200);
    CHECK_FALSE(outOf(1));              // 20261018 ZJH 拆了以后没人接
}
