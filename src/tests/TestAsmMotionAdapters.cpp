// 20261014 ZJH Q11a 运动输出适配器的组合根用例（设计 docs/superpowers/specs/2026-10-14-quartz-q11a-motion-adapters-design.md §2–§4，裁定 Q11a-R2 / R3 / R8）：
// 从站通道的寄存器映像放不下映射区时装配期拒（PLC 运动、PLC 命令字、周期交换）；周期交换配到不读写字的通道拒；
// 周期交换经真 Modbus TCP（假 PLC 的写入钩子扮执行机构）下发、读回，XYθ 也经唯一装配口包一层恒等换算
#include <doctest/doctest.h>
#include "AsmCreate.h"         // 20261014 ZJH 评审 A-M6：再建一个装配工位（跨工位重叠）
#include "AsmCyclicMotion.h"   // 映射常量（假 PLC 扮执行机构用）
#include "AsmImageRig.h"       // 图像级装配场景（方案、注册表、组合根）
#include "AsmPlcCodec.h"       // 32 位浮点编解码（核写进去的字）
#include "AsmSceneRenderer.h"  // 20261014 ZJH 评审 A-M7：闭环用例里执行机构到位后重画场景
#include "AsmStageMotion.h"    // 被测：唯一装配口包了平台换算
#include "CommPool.h"          // 20261014 ZJH 评审 B-I3：从站通道（用例在映像上扮执行机构）
#include "ICommChannel.h"
#include "FakePlc.h"           // 假 PLC（Modbus TCP 服务端）
#include <QJsonArray>
#include <QJsonObject>
#include <QMutex>
#include <QThread>
#include <atomic>
#include <functional>
#include <thread>

using namespace quartz::assembly;
using quartz::test::AsmImageRig;
using quartz::test::FakePlc;
namespace cm = quartz::assembly::cyclicmap;

namespace {

// 20261014 ZJH 出作用域时跑一段收尾（REQUIRE 失败抛出时也跑）：停辅助线程、摘钩子——不让 std::thread 析构时 terminate、不让钩子摸已析构的局部量
struct ScopeExit {
    std::function<void()> fn;
    ~ScopeExit() {
        if (fn) fn();
    }
};

// 20261014 ZJH 四轴 UVW（固定滑块、BV 缺省几何）
quartz::align::StageParam uvw4() {
    quartz::align::StageParam p;
    p.eKind = quartz::align::StageKind::Uvw;
    p.uvw = quartz::align::uvwDefaultParam(quartz::align::UvwLayout::X1X2Y1Y2);
    return p;
}

// 20261014 ZJH 方案通信段加一条从站通道（Modbus TCP、OS 挑端口、映像 nWords 个字）
void addSlave(quartz::vision::Solution* pSol, const QString& strName, int nWords) {
    QJsonArray arr = pSol->comm.value(QStringLiteral("channels")).toArray();   // 20261014 ZJH 通道表
    arr.append(QJsonObject{{QStringLiteral("name"), strName}, {QStringLiteral("kind"), QStringLiteral("slave")},
                           {QStringLiteral("transport"), QJsonObject{{QStringLiteral("type"), QStringLiteral("tcpServer")}, {QStringLiteral("port"), 0}}},
                           {QStringLiteral("protocol"), QJsonObject{{QStringLiteral("type"), QStringLiteral("modbusTcp")}}},
                           {QStringLiteral("registerSize"), nWords}});
    pSol->comm.insert(QStringLiteral("channels"), arr);
}

// 20261014 ZJH 方案通信段加一条文本通道（机械手那种；连不上不要紧，装配只看通道种类）
void addText(quartz::vision::Solution* pSol, const QString& strName) {
    QJsonArray arr = pSol->comm.value(QStringLiteral("channels")).toArray();   // 20261014 ZJH 通道表
    arr.append(QJsonObject{{QStringLiteral("name"), strName}, {QStringLiteral("kind"), QStringLiteral("master")},
                           {QStringLiteral("transport"), QJsonObject{{QStringLiteral("type"), QStringLiteral("tcpClient")}, {QStringLiteral("host"), QStringLiteral("127.0.0.1")},
                                                                     {QStringLiteral("port"), 1}}},
                           {QStringLiteral("protocol"), QJsonObject{{QStringLiteral("type"), QStringLiteral("text")}, {QStringLiteral("terminator"), QStringLiteral("CRLF")}}}});
    pSol->comm.insert(QStringLiteral("channels"), arr);
}

// 20261014 ZJH 只装配不启动：成功返回空串，失败返回原因（照 Q9a 评审 A-M13 那几条的装配顺序）
QString assembleOnly(AsmImageRig& rig, const quartz::vision::Solution& sol) {
    quartz::app::SolutionAssembler sa(rig.registry);
    quartz::app::AssemblyAssembler asmAsm(rig.pDir);
    asmAsm.setDataRoot(rig.strRoot);
    QString strErr;
    REQUIRE_MESSAGE(asmAsm.prepare(sol, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(sa.build(sol, quartz::vision::SimCameraConfig(), &strErr), strErr.toStdString());
    const bool bOk = asmAsm.build(sol, sa, &strErr);   // 20261014 ZJH 被测
    if (bOk) asmAsm.beforeTeardown();                  // 20261014 ZJH 装上了：拆之前先收
    sa.stopAll();
    return bOk ? QString() : strErr;                   // 20261014 ZJH 失败交原因
}

}   // namespace

// 20261014 ZJH Q11a-T2（裁定 Q11a-R8）：从站通道的映像放不下映射区——PLC 运动（20..67）、PLC 命令字（30..77）、周期交换（输出块）都在装配期拒，
// 点名工位、通道、映像字数；映像够大照常装上（原来要到运行时写失败才知道）
TEST_CASE("Q11a-T2 a slave channel whose register image cannot hold the map fails assembly by name (PLC motion, PLC command word, cyclic output or input block); a big enough image passes") {
    AsmImageRig rig(1);
    for (int nCase = 0; nCase < 5; ++nCase) {
        INFO("case ", nCase);
        quartz::vision::Solution sol = rig.sol;
        addSlave(&sol, QStringLiteral("s1"), nCase == 3 ? 512 : 64);
        AssemblyDef d = rig.def;
        if (nCase == 1) {                                   // 20261014 ZJH PLC 命令字（运动输出仿真）
            d.plc.bEnabled = true;
            d.plc.strChannel = QStringLiteral("s1");
            d.plc.nBase = 30;
        } else if (nCase == 2) {                            // 20261014 ZJH 周期交换：输出块 60..67 放不下 64
            d.motion.eKind = AsmMotionKind::Cyclic;
            d.motion.strChannel = QStringLiteral("s1");
            d.motion.cyclic.nOutBase = 60;
            d.motion.cyclic.nInBase = 0;
        } else if (nCase == 4) {                            // 20261014 ZJH 评审 B-I3：输出块 0..7 放得下、输入块 60..68 放不下 64
            d.motion.eKind = AsmMotionKind::Cyclic;
            d.motion.strChannel = QStringLiteral("s1");
            d.motion.cyclic.nOutBase = 0;
            d.motion.cyclic.nInBase = 60;
        } else {                                            // 20261014 ZJH PLC 运动（0 / 3：映像 64 / 512）
            d.motion.eKind = AsmMotionKind::Plc;
            d.motion.strChannel = QStringLiteral("s1");
            d.motion.nBase = 20;
        }
        storeAssemblyDef(sol.station(QStringLiteral("装配1")), d);
        const QString strWhy = assembleOnly(rig, sol);
        INFO("原因：", strWhy.toStdString());
        if (nCase == 3) {
            CHECK(strWhy.isEmpty());                        // 20261014 ZJH 映像 512：放得下
            continue;
        }
        CHECK(strWhy.contains(QStringLiteral("装配1")));
        CHECK(strWhy.contains(QStringLiteral("s1")));
        CHECK(strWhy.contains(QStringLiteral("从站")));
        CHECK(strWhy.contains(QStringLiteral("64")));
        CHECK(strWhy.contains(nCase == 1 ? QStringLiteral("PLC 命令字") : QStringLiteral("运动输出")));
        if (nCase == 4) CHECK(strWhy.contains(QStringLiteral("地址 60 起")));   // 20261014 ZJH 点名的是输入块
    }
}

// 20261014 ZJH Q11a-T4：周期交换配到不读写字的文本通道——装配期拒、点名（不等运行时写失败）
TEST_CASE("Q11a-T4 a cyclic motion output on a text channel fails assembly, naming the station and the channel, worded like the PLC one (no word access)") {
    AsmImageRig rig(1);
    quartz::vision::Solution sol = rig.sol;
    addText(&sol, QStringLiteral("arm1"));
    AssemblyDef d = rig.def;
    d.motion.eKind = AsmMotionKind::Cyclic;
    d.motion.strChannel = QStringLiteral("arm1");
    storeAssemblyDef(sol.station(QStringLiteral("装配1")), d);
    const QString strWhy = assembleOnly(rig, sol);
    INFO("原因：", strWhy.toStdString());
    CHECK(strWhy.contains(QStringLiteral("装配1")));
    CHECK(strWhy.contains(QStringLiteral("arm1")));
    CHECK(strWhy.contains(QStringLiteral("周期交换")));
    CHECK(strWhy.contains(QStringLiteral("不读写字")));                 // 20261014 ZJH 评审 B-m5：与 PLC 那条同口径（原来说「一次最多读写 0 个字」）
}

// 20261014 ZJH Q11a-T4：周期交换经真 Modbus TCP 下发——假 PLC 的写入钩子照约定扮执行机构（看到新序号：目标原样搬进实际位置、回显 = 序号、置到位）；
// XYθ 平台也经唯一装配口包一层恒等换算（周期交换的驱动不是虚拟接口）；驱动自述是周期交换、停得住
TEST_CASE("Q11a-T4 cyclic motion end to end over Modbus TCP: the fake PLC acts as the actuator; the move arrives and reads back; the stage motion wraps it even on XYtheta") {
    FakePlc plc(FakePlc::Dialect::ModbusTcp);
    QString strErr;
    REQUIRE_MESSAGE(plc.listen(&strErr), strErr.toStdString());
    constexpr int kO = 300;   // 20261014 ZJH 输出块
    constexpr int kI = 320;   // 20261014 ZJH 输入块
    plc.poke(kI + cm::kStatus, {cm::kStReady | cm::kStInPos});            // 20261014 ZJH 上电：就绪、停在原地
    // 20261014 ZJH 执行机构（照 AsmCyclicMap.h 的约定，评审 A-I5）：写过输出块就扫一拍——停止位 0、序号 ≠ 0 且 ≠ 回显 → 走到（整个输入块一笔写出）
    plc.setWriteHook([&plc](int nAddr, const QVector<quint16>& words) {
        if (nAddr + words.size() <= kO || nAddr >= kO + cm::outWords(3)) return;   // 20261014 ZJH 不是输出块
        const QVector<quint16> o = plc.peek(kO, cm::outWords(3));                    // 20261014 ZJH 一次读完输出块
        const quint16 nSeq = o.value(cm::kSeq);                                       // 20261014 ZJH 此刻的序号
        if ((o.value(cm::kCtrl) & cm::kCtrlHalt) || nSeq == 0 || nSeq == plc.peek(kI + cm::kEcho, 1).value(0)) return;   // 20261014 ZJH 停住 / 序号 0 / 不是新指令
        QVector<quint16> in{static_cast<quint16>(cm::kStReady | cm::kStInPos), nSeq, 0};   // 20261014 ZJH 到位、回显 = 序号、无故障
        in += o.mid(cm::kTarget, 6);                                                  // 20261014 ZJH 实际位置 = 目标（原样搬字）
        plc.poke(kI, in);
    });
    AsmImageRig rig(1, true, plc.port());                                // 20261014 ZJH 方案里有一条连假 PLC 的主站通道 PLC1
    AssemblyDef d;
    REQUIRE(assemblyDefOf(*rig.sol.station(QStringLiteral("装配1")), &d, &strErr));
    d.motion.eKind = AsmMotionKind::Cyclic;
    d.motion.strChannel = QStringLiteral("PLC1");
    d.motion.cyclic.nOutBase = kO;
    d.motion.cyclic.nInBase = kI;
    d.motion.nPollMs = 2;
    storeAssemblyDef(rig.sol.station(QStringLiteral("装配1")), d);
    rig.start();
    const std::shared_ptr<AsmRuntime> pRt = rig.pAsm->runtime(QStringLiteral("装配1"));
    REQUIRE(pRt != nullptr);
    IAsmMotion* pMotion = pRt->motion();
    REQUIRE(pMotion != nullptr);
    CHECK(dynamic_cast<AsmStageMotion*>(pMotion) != nullptr);             // 20261014 ZJH XYθ 也包一层
    CHECK(pMotion->driveInfo().bStopHalts);
    CHECK(pMotion->driveInfo().strKind.contains(QStringLiteral("周期交换")));
    bool bTimeout = false;
    REQUIRE_MESSAGE(pMotion->moveAbsolute(quartz::align::Axis3{1.25, -2.5, 0.375}, 3000, nullptr, &bTimeout, &strErr), strErr.toStdString());
    double dX = 0.0;
    REQUIRE(getValue(plc.peek(kO + cm::kTarget, 2), 0, AsmWordFormat::F32, AsmWordOrder::LowFirst, &dX));   // 20261014 ZJH 写进去的是 32 位浮点、低字在前
    CHECK(dX == 1.25);
    CHECK(plc.peek(kO + cm::kSeq, 1).value(0) == 1);                     // 20261014 ZJH 回显 0 → 序号 1
    quartz::align::Axis3 cur;
    REQUIRE_MESSAGE(pMotion->currentAxis(&cur, &strErr), strErr.toStdString());
    CHECK(cur.dX == 1.25);
    CHECK(cur.dY == -2.5);
    CHECK(cur.dD == 0.375);
}

// 20261014 ZJH Q11a 评审 B-I3：四轴 UVW 的 PLC 运动占 54 个字（扩展字到 B+53）——150 字的从站映像放三轴（100..147）、放不下四轴（100..153）
TEST_CASE("Q11a review B-I3 a four-axis UVW PLC motion needs 54 words of slave image; the same image fits three axes") {
    for (const bool bFour : {false, true}) {
        INFO("four axes ", bFour);
        AsmImageRig rig(1, false, 0, 0, bFour ? uvw4() : quartz::align::StageParam{});
        quartz::vision::Solution sol = rig.sol;
        addSlave(&sol, QStringLiteral("s1"), 150);
        AssemblyDef d = rig.def;
        d.motion.eKind = AsmMotionKind::Plc;
        d.motion.strChannel = QStringLiteral("s1");
        d.motion.nBase = 100;
        storeAssemblyDef(sol.station(QStringLiteral("装配1")), d);
        const QString strWhy = assembleOnly(rig, sol);
        INFO("原因：", strWhy.toStdString());
        if (!bFour) {
            CHECK(strWhy.isEmpty());
            continue;
        }
        CHECK(strWhy.contains(QStringLiteral("54 个字")));
        CHECK(strWhy.contains(QStringLiteral("150")));
    }
}

// 20261014 ZJH Q11a 评审 A-M6：通道单笔上限不够一次读写——四轴 PLC 运动读当前轴位 46 个字、PLC 命令字回复 13 个字、周期交换输入块 9 个字；装配期拒、点名两个数
TEST_CASE("Q11a review A-M6 a channel whose single-request limit is below one read or write fails assembly naming both numbers: four-axis PLC motion 46, PLC command word 13, cyclic input block 9") {
    for (int nCase = 0; nCase < 3; ++nCase) {
        INFO("case ", nCase);
        AsmImageRig rig(1, false, 0, 0, nCase == 0 ? uvw4() : quartz::align::StageParam{});
        quartz::vision::Solution sol = rig.sol;
        const int nImage = nCase == 0 ? 40 : nCase == 1 ? 12 : 8;          // 20261014 ZJH 从站的单笔上限 = 映像字数
        addSlave(&sol, QStringLiteral("s1"), nImage);
        AssemblyDef d = rig.def;
        if (nCase == 0) {                                                  // 20261014 ZJH 四轴 PLC 运动
            d.motion.eKind = AsmMotionKind::Plc;
            d.motion.strChannel = QStringLiteral("s1");
            d.motion.nBase = 0;
        } else if (nCase == 1) {                                           // 20261014 ZJH PLC 命令字
            d.plc.bEnabled = true;
            d.plc.strChannel = QStringLiteral("s1");
            d.plc.nBase = 0;
        } else {                                                           // 20261014 ZJH 周期交换
            d.motion.eKind = AsmMotionKind::Cyclic;
            d.motion.strChannel = QStringLiteral("s1");
            d.motion.cyclic.nOutBase = 0;
            d.motion.cyclic.nInBase = 8;
        }
        storeAssemblyDef(sol.station(QStringLiteral("装配1")), d);
        const QString strWhy = assembleOnly(rig, sol);
        INFO("原因：", strWhy.toStdString());
        CHECK(strWhy.contains(QStringLiteral("一次最多读写 %1 个字").arg(nImage)));
        CHECK(strWhy.contains(QStringLiteral("%1 个字").arg(nCase == 0 ? 46 : nCase == 1 ? 13 : 9)));
        CHECK(strWhy.contains(QStringLiteral("装配1")));
    }
}

// 20261014 ZJH Q11a 评审 A-S1 / B-I3：周期交换走从站通道——装配时映像里预置 {停止, 序号 0}；执行机构（用例线程，在映像上照约定走）收下指令、走到；读回目标
TEST_CASE("Q11a review A-S1 / B-I3 cyclic on a slave channel: assembly primes the halt bit and sequence 0 in the image; an actuator working on the image completes a move and the read back") {
    AsmImageRig rig(1);
    addSlave(&rig.sol, QStringLiteral("s1"), 512);
    AssemblyDef d = rig.def;
    d.motion.eKind = AsmMotionKind::Cyclic;                                // 20261014 ZJH 缺省输出块 200、输入块 220
    d.motion.strChannel = QStringLiteral("s1");
    d.motion.nPollMs = 2;
    storeAssemblyDef(rig.sol.station(QStringLiteral("装配1")), d);
    rig.start();
    quartz::comm::ICommChannel* pCh = rig.pSa->commPool().channel(QStringLiteral("s1"));
    REQUIRE(pCh != nullptr);
    QVector<quint16> vecHead;
    QString strErr;
    REQUIRE(pCh->readWords(200, 2, &vecHead, &strErr));
    CHECK(vecHead == QVector<quint16>{cm::kCtrlHalt, 0});                  // 20261014 ZJH 预置了停止位、序号 0
    const std::shared_ptr<AsmRuntime> pRt = rig.pAsm->runtime(QStringLiteral("装配1"));
    REQUIRE(pRt != nullptr);
    IAsmMotion* pMotion = pRt->motion();
    REQUIRE(pMotion != nullptr);
    std::atomic<bool> bQuit{false};
    std::thread th([pCh, &bQuit] {   // 20261014 ZJH 执行机构：上电回显取当前序号（0）；停止位 0、序号 ≠ 0 且 ≠ 回显 → 立刻走到（输入块一笔写）
        quint16 nEcho = 0;
        QString strIo;
        QVector<quint16> vecIn{static_cast<quint16>(cm::kStReady | cm::kStInPos), 0, 0};
        vecIn += QVector<quint16>(6, 0);
        pCh->writeWords(220, vecIn, &strIo);
        while (!bQuit.load()) {
            QVector<quint16> o;
            if (pCh->readWords(200, cm::outWords(3), &o, &strIo) && o.size() == cm::outWords(3)) {
                const quint16 nSeq = o.at(cm::kSeq);
                if (!(o.at(cm::kCtrl) & cm::kCtrlHalt) && nSeq != 0 && nSeq != nEcho) {
                    nEcho = nSeq;
                    QVector<quint16> v{static_cast<quint16>(cm::kStReady | cm::kStInPos), nSeq, 0};
                    v += o.mid(cm::kTarget, 6);
                    pCh->writeWords(220, v, &strIo);
                }
            }
            QThread::msleep(1);
        }
    });
    ScopeExit guard{[&] {
        bQuit = true;
        if (th.joinable()) th.join();
    }};
    bool bTimeout = false;
    REQUIRE_MESSAGE(pMotion->moveAbsolute(quartz::align::Axis3{0.5, -0.25, 0.125}, 3000, nullptr, &bTimeout, &strErr), strErr.toStdString());
    quartz::align::Axis3 cur;
    REQUIRE_MESSAGE(pMotion->currentAxis(&cur, &strErr), strErr.toStdString());
    CHECK(cur.dX == 0.5);
    CHECK(cur.dY == -0.25);
    CHECK(cur.dD == 0.125);
    REQUIRE(pCh->readWords(200, 2, &vecHead, &strErr));
    CHECK(vecHead == QVector<quint16>{0, 1});                              // 20261014 ZJH 第一笔清了停止位、序号 1
}

// 20261014 ZJH Q11a 评审 B-I3：组合根把 motion.pollMs 交给 PLC 运动与周期交换（改回写死 10 ms 就红）——永不到位、300 ms 超时，数假 PLC 收到的请求
TEST_CASE("Q11a review B-I3 the composition root hands motion.pollMs to the PLC and cyclic drives: a 50 ms poll makes few requests while waiting") {
    for (const AsmMotionKind eKind : {AsmMotionKind::Plc, AsmMotionKind::Cyclic}) {
        INFO("kind ", static_cast<int>(eKind));
        FakePlc plc(FakePlc::Dialect::ModbusTcp);
        QString strErr;
        REQUIRE_MESSAGE(plc.listen(&strErr), strErr.toStdString());
        plc.poke(320, {static_cast<quint16>(cm::kStReady | cm::kStInPos), 0});   // 20261014 ZJH 周期交换：就绪、回显 0（没人回：永不到位）
        AsmImageRig rig(1, true, plc.port());
        AssemblyDef d;
        REQUIRE(assemblyDefOf(*rig.sol.station(QStringLiteral("装配1")), &d, &strErr));
        d.plc.bEnabled = false;                                            // 20261014 ZJH 不轮询命令字（请求只算运动的）
        d.motion.eKind = eKind;
        d.motion.strChannel = QStringLiteral("PLC1");
        d.motion.nBase = 100;
        d.motion.cyclic.nOutBase = 300;
        d.motion.cyclic.nInBase = 320;
        d.motion.nPollMs = 50;
        storeAssemblyDef(rig.sol.station(QStringLiteral("装配1")), d);
        rig.start();
        const std::shared_ptr<AsmRuntime> pRt = rig.pAsm->runtime(QStringLiteral("装配1"));
        REQUIRE(pRt != nullptr);
        IAsmMotion* pMotion = pRt->motion();
        REQUIRE(pMotion != nullptr);
        quartz::align::Axis3 a;
        REQUIRE(quartz::test::asmWaitFor([&] { QString s; return pMotion->currentAxis(&a, &s); }, 5000));   // 20261014 ZJH 连上了
        const int n0 = plc.requestCount();
        bool bTimeout = false;
        CHECK_FALSE(pMotion->moveAbsolute(quartz::align::Axis3{1.0, 2.0, 0.5}, 300, nullptr, &bTimeout, &strErr));
        CHECK(bTimeout);
        const int nReq = plc.requestCount() - n0;
        INFO("requests ", nReq);
        CHECK(nReq >= 4);                                                  // 20261014 ZJH 真的在等（握手的读写 + 几次轮询）
        CHECK(nReq <= 20);                                                 // 20261014 ZJH 50 ms 一读：300 ms 约 6 读；写死 10 ms 要 30 读以上
    }
}

// 20261014 ZJH Q11a 评审 B-I3：组合根把构型交给仿真平台——UVW 工位上仿真平台拒虚拟接口（改回缺省 XYθ 就会照收：实轴读数被当成位姿）
TEST_CASE("Q11a review B-I3 on a UVW station the composition root's sim stage knows its kind and refuses the virtual XYD interface") {
    AsmImageRig rig(1, false, 0, 0, uvw4());
    rig.start();
    const auto pSim = rig.pAsm->simStage(QStringLiteral("装配1"));
    REQUIRE(pSim != nullptr);
    CHECK(pSim->stageKind() == quartz::align::StageKind::Uvw);
    quartz::align::Axis3 a;
    QString strErr;
    CHECK_FALSE(pSim->currentAxis(&a, &strErr));
    CHECK(strErr.contains(QStringLiteral("平台换算")));
}

// 20261014 ZJH Q11a 评审 A-M6：跨工位——装配2 的周期交换输出块压住装配1 的 PLC 命令字映射（同一条通道 PLC1）：装配期拒、点名两个工位
TEST_CASE("Q11a review A-M6 a cyclic block of one station overlapping another station's PLC map on the same channel fails assembly naming both") {
    FakePlc plc(FakePlc::Dialect::ModbusTcp);
    QString strErr;
    REQUIRE_MESSAGE(plc.listen(&strErr), strErr.toStdString());
    AsmImageRig rig(1, true, plc.port());                                  // 20261014 ZJH 装配1：PLC 命令字在 PLC1、基址 100（100–147）
    REQUIRE_FALSE(rig.def.vecPositions.isEmpty());
    quartz::vision::Solution sol = rig.sol;
    AssemblyDef d2 = defaultAssemblyDef({rig.def.vecPositions.at(0).strCamera}, {});
    d2.motion.eKind = AsmMotionKind::Cyclic;
    d2.motion.strChannel = QStringLiteral("PLC1");
    d2.motion.cyclic.nOutBase = 140;                                       // 20261014 ZJH 140–147：压住装配1 的映射
    d2.motion.cyclic.nInBase = 220;
    AsmTableChange chg;
    REQUIRE_MESSAGE(createAssemblyStation(&sol, QStringLiteral("装配2"), d2, &chg, &strErr), strErr.toStdString());
    const QString strWhy = assembleOnly(rig, sol);
    INFO("原因：", strWhy.toStdString());
    CHECK(strWhy.contains(QStringLiteral("装配1 的命令字触发（PLC 通用映射）")));
    CHECK(strWhy.contains(QStringLiteral("装配2 的周期交换输出块")));
    CHECK(strWhy.contains(QStringLiteral("PLC1")));
}

// 20261014 ZJH Q11a 评审 A-M7 / B-m6：经周期交换跑通闭环对位（计划 T4 的「闭环一步」）——真 Modbus TCP，假 PLC 的执行机构收下指令后照新轴位重画虚拟场景、
// 再回「回显 + 到位」；全流程收敛、真实残差 < 0.005 mm。先按仿真起一次：画起始场景、按真几何写标定（周期交换工位不画场景、不写标定）
TEST_CASE("Q11a review A-M7 cyclic closed loop end to end over Modbus TCP: the full action converges; the fake PLC's actuator re-renders the virtual scene for each command") {
    FakePlc plc(FakePlc::Dialect::ModbusTcp);
    QString strErr;
    REQUIRE_MESSAGE(plc.listen(&strErr), strErr.toStdString());
    constexpr int kO = 300;                                                // 20261014 ZJH 输出块
    constexpr int kI = 320;                                                // 20261014 ZJH 输入块
    QMutex m;                                                              // 20261014 ZJH 保护下面两个（钩子线程写、执行机构线程取）
    quint16 nPending = 0;                                                  // 20261014 ZJH 收下还没走完的序号（0 = 没有）
    QVector<quint16> vecPending;                                           // 20261014 ZJH 它的目标（原样搬进实际位置）
    quint16 nEcho = 0;                                                     // 20261014 ZJH 执行机构收下的最后一笔（只在钩子线程上碰）
    AsmImageRig rig(2, true, plc.port());
    rig.start();                                                           // 20261014 ZJH 仿真起一次
    rig.pAsm->beforeTeardown();
    rig.pSa->stopAll();
    rig.pAsm.reset();
    rig.pSa.reset();
    AssemblyDef d;
    REQUIRE(assemblyDefOf(*rig.sol.station(QStringLiteral("装配1")), &d, &strErr));
    d.plc.bEnabled = false;                                                // 20261014 ZJH 手动触发
    d.motion.eKind = AsmMotionKind::Cyclic;
    d.motion.strChannel = QStringLiteral("PLC1");
    d.motion.cyclic.nOutBase = kO;
    d.motion.cyclic.nInBase = kI;
    d.motion.nPollMs = 2;
    storeAssemblyDef(rig.sol.station(QStringLiteral("装配1")), d);
    AsmSceneRenderer sc;                                                   // 20261014 ZJH 同一套场景文件：执行机构到位后照新轴位重画
    REQUIRE_MESSAGE(AsmSceneRenderer::fromJson(rig.def.motion.sim.scene, rig.strRoot, rig.def.platform.sign, &sc, &strErr), strErr.toStdString());
    plc.poke(kI, {static_cast<quint16>(cm::kStReady | cm::kStInPos), 0});  // 20261014 ZJH 上电：就绪、停在原地、回显 0
    // 20261014 ZJH 假 PLC 线程：写过输出块就看一眼，新指令只记下（重画要几十 ms，别卡住 Modbus 应答）
    plc.setWriteHook([&](int nAddr, const QVector<quint16>& words) {
        if (nAddr + words.size() <= kO || nAddr >= kO + cm::outWords(3)) return;
        const QVector<quint16> o = plc.peek(kO, cm::outWords(3));
        const quint16 nSeq = o.value(cm::kSeq);
        if ((o.value(cm::kCtrl) & cm::kCtrlHalt) || nSeq == 0 || nSeq == nEcho) return;
        nEcho = nSeq;
        QMutexLocker l(&m);
        nPending = nSeq;
        vecPending = o.mid(cm::kTarget, 6);
    });
    std::atomic<bool> bQuit{false};
    std::atomic<int> nMoves{0};                                            // 20261014 ZJH 走了几笔
    std::atomic<bool> bRenderFailed{false};                                // 20261014 ZJH 重画失败过
    quartz::align::Axis3 last;                                             // 20261014 ZJH 最后走到的位姿（join 之后读）
    std::thread th([&] {   // 20261014 ZJH 执行机构：重画场景、再一笔回「到位、回显 = 序号、实际位置 = 目标」
        while (!bQuit.load()) {
            quint16 nSeq = 0;
            QVector<quint16> vecT;
            {
                QMutexLocker l(&m);
                nSeq = nPending;
                vecT = vecPending;
                nPending = 0;
            }
            if (nSeq != 0) {
                double dX = 0.0, dY = 0.0, dD = 0.0;
                const bool bDec = getValue(vecT, 0, AsmWordFormat::F32, AsmWordOrder::LowFirst, &dX) &&
                                  getValue(vecT, 2, AsmWordFormat::F32, AsmWordOrder::LowFirst, &dY) &&
                                  getValue(vecT, 4, AsmWordFormat::F32, AsmWordOrder::LowFirst, &dD);
                QString strRender;
                if (!bDec || !sc.renderAt(quartz::align::Axis3{dX, dY, dD}, &strRender)) bRenderFailed = true;
                last = quartz::align::Axis3{dX, dY, dD};
                QVector<quint16> in{static_cast<quint16>(cm::kStReady | cm::kStInPos), nSeq, 0};
                in += vecT;
                plc.poke(kI, in);
                ++nMoves;
            }
            QThread::msleep(1);
        }
    });
    ScopeExit guard{[&] {
        bQuit = true;
        if (th.joinable()) th.join();
        plc.setWriteHook(nullptr);
    }};
    rig.start();
    const AsmCompletion c = rig.fire(AsmAction::Full);
    bQuit = true;
    th.join();
    INFO("错误：", c.strErr.toStdString(), " 码 ", static_cast<int>(c.eErr), " 走了 ", nMoves.load(), " 笔");
    CHECK(c.bOk);
    CHECK(nMoves.load() >= 1);
    CHECK_FALSE(bRenderFailed.load());
    double dDeg = 0.0;
    const double dMm = sc.residualMm(last, &dDeg);                         // 20261014 ZJH 最后走到的位姿上的真实残差
    MESSAGE("loops=", c.nLoops, " 真实残差 ", dMm, " mm / ", dDeg, "°");
    CHECK(dMm < 0.005);
    CHECK(dDeg < 0.005);
}
