// 20261012 ZJH Q9a-T2 机械手实轴驱动（设计 docs/superpowers/specs/2026-10-12-quartz-q9a-robot-stage-design.md §1.4、裁定 Q9a-R4 / R6），
// 用内存版「一行一问一答」（AsmMemoryLineIo）当对端：
//   · 等 DONE 与轮询到位两条路都走得通、读当前解析对；
//   · 应答超时 / 拒了 / 看不懂 / 只回 OK 不回 DONE / 运动中途报错 / 停止旗——各报对原因，**一律不重发**（数 MOVE 行数）；
//   · 停止旗只停「等」：原因里说「停不了机械手」；
//   · 机械手平台的标定与全流程（步进夹具）经这个驱动走：收敛、真实残差 < 0.005 mm。
// 用例名一律 ASCII 前缀（过滤用 -sf=*TestAsmRobotDrive*）
#include <doctest/doctest.h>
#include "AsmMemoryLineIo.h"   // 内存版对端
#include "AsmRobotDrive.h"     // 被测
#include "AsmStageMotion.h"    // 平台换算（全链用例）
#include "AsmTestSupport.h"    // 步进夹具
#include "AsmTrunk.h"          // trunk 节点名

#include <QElapsedTimer>
#include <QMutex>               // 20261012 ZJH Q9a 评审：按时间走的假机械手
#include <QMutexLocker>
#include <QRegularExpression>
#include <atomic>
#include <cmath>
#include <memory>
#include <thread>

using namespace quartz::assembly;
using quartz::test::AsmMemoryLineIo;
using quartz::test::AsmScriptLine;
namespace qal = quartz::align;

namespace {

// 20261012 ZJH 三根实轴 X / Y / Rz
qal::AxisVec axes3(double dX, double dY, double dRz) {
    qal::AxisVec v;               // 20261012 ZJH 实轴
    v.nCount = 3;
    v.arrV = {dX, dY, dRz, 0.0};
    return v;                     // 20261012 ZJH 交回
}

// 20261012 ZJH 一行里的数（逗号 / 空白分隔），按顺序
QVector<double> numbersOf(const QByteArray& line) {
    QVector<double> vec;   // 20261012 ZJH 结果
    static const QRegularExpression s_re(QStringLiteral("-?\\d+(\\.\\d+)?"));
    for (auto it = s_re.globalMatch(QString::fromUtf8(line)); it.hasNext();) vec << it.next().captured(0).toDouble();
    return vec;            // 20261012 ZJH 交回
}

// 20261012 ZJH 一台缺省口径的假机械手：MOVE 记下目标、回 OK，nDoneMs 之后回 DONE（< 0 不回）；GETPOS 回此刻位姿
struct FakeArm {
    double dX = 0.0, dY = 0.0, dRz = 0.0;   // 20261012 ZJH 此刻位姿（控制器 X / Y / Rz）
    int    nDoneMs = 5;                      // 20261012 ZJH 到位行的延迟
    bool   bMoveInstantly = true;            // 20261012 ZJH 真 = 收到 MOVE 立刻到目标；假 = 每被 GETPOS 一次走一半
    bool   bDelta = false;                   // 20261012 ZJH Q9b-T6 真 = MOVE 的 x / y / rz 是增量（按偏置走的机器人程序）
    double dTX = 0.0, dTY = 0.0, dTRz = 0.0;  // 20261012 ZJH 目标
    QVector<AsmScriptLine> respond(const QByteArray& sent) {
        if (sent.startsWith("MOVE")) {
            const QVector<double> v = numbersOf(sent);   // 20261012 ZJH x y z rx ry rz
            if (v.size() == 6) {
                dTX = bDelta ? dX + v[0] : v[0];   // 20261012 ZJH Q9b-T6 增量时从此刻位姿起算
                dTY = bDelta ? dY + v[1] : v[1];
                dTRz = bDelta ? dRz + v[5] : v[5];
                if (bMoveInstantly) {
                    dX = dTX;
                    dY = dTY;
                    dRz = dTRz;
                }
            }
            QVector<AsmScriptLine> out{{0, "OK"}};
            if (nDoneMs >= 0) out.push_back({nDoneMs, "DONE"});
            return out;
        }
        if (sent == "GETPOS") {
            if (!bMoveInstantly) {   // 20261012 ZJH 每问一次走一半
                dX += (dTX - dX) / 2.0;
                dY += (dTY - dY) / 2.0;
                dRz += (dTRz - dRz) / 2.0;
            }
            return {{0, QStringLiteral("POS %1,%2,0,180,0,%3").arg(dX, 0, 'f', 6).arg(dY, 0, 'f', 6).arg(dRz, 0, 'f', 6).toUtf8()}};
        }
        return {{0, "ERR unknown"}};
    }
};

}   // namespace

TEST_CASE("Q9a-T2 robot drive: wait-for-DONE path sends one MOVE, waits for DONE; reading back parses POS; wrong axis count or a raised stop flag sends nothing") {
    AsmMemoryLineIo io;
    FakeArm arm;
    io.fnRespond = [&arm](const QByteArray& s) { return arm.respond(s); };
    AsmRobotDrive drive(&io, AsmRobotMotionDef{});
    CHECK(drive.axisCount() == 3);
    bool bTimeout = true;
    QString strErr;
    REQUIRE_MESSAGE(drive.moveAxes(axes3(10.0, -5.0, 1.5), 2000, nullptr, &bTimeout, &strErr), strErr.toStdString());
    CHECK_FALSE(bTimeout);
    CHECK(io.countSent("MOVE") == 1);
    CHECK(io.sent().value(0) == QByteArray("MOVE 10.000,-5.000,0.000,180.000,0.000,1.500"));
    qal::AxisVec cur;
    REQUIRE_MESSAGE(drive.readAxes(&cur, &strErr), strErr.toStdString());
    CHECK(cur.arrV[0] == 10.0);
    CHECK(cur.arrV[1] == -5.0);
    CHECK(cur.arrV[2] == 1.5);
    // 20261012 ZJH 轴数不对、已经在停：一行都不发
    const int nSent = static_cast<int>(io.sent().size());
    qal::AxisVec two = axes3(1.0, 2.0, 3.0);
    two.nCount = 2;
    CHECK_FALSE(drive.moveAxes(two, 1000, nullptr, &bTimeout, &strErr));
    CHECK(strErr.contains(QStringLiteral("3 根")));
    std::atomic_bool bStop{true};
    CHECK_FALSE(drive.moveAxes(axes3(1.0, 2.0, 3.0), 1000, &bStop, &bTimeout, &strErr));
    CHECK(strErr.contains(QStringLiteral("中止")));
    CHECK(static_cast<int>(io.sent().size()) == nSent);
}

TEST_CASE("Q9a-T2 robot drive: polling path asks GETPOS until X / Y / Rz are within the in-position band (one MOVE only); a robot that never arrives times out naming the last reading") {
    AsmMemoryLineIo io;
    FakeArm arm;
    arm.bMoveInstantly = false;   // 20261012 ZJH 每问一次走一半
    io.fnRespond = [&arm](const QByteArray& s) { return arm.respond(s); };
    AsmRobotMotionDef def;
    def.bWaitDone = false;
    def.nPollMs = 10;
    AsmRobotDrive drive(&io, def);
    bool bTimeout = true;
    QString strErr;
    REQUIRE_MESSAGE(drive.moveAxes(axes3(8.0, 4.0, 2.0), 3000, nullptr, &bTimeout, &strErr), strErr.toStdString());
    CHECK_FALSE(bTimeout);
    CHECK(io.countSent("MOVE") == 1);
    CHECK(io.countSent("GETPOS") >= 3);   // 20261012 ZJH 走一半一半：要问好几次
    CHECK(std::fabs(arm.dX - 8.0) <= def.dInPosMm);
    // 20261012 ZJH 机械手不动：轮询到总时限，报超时与最后读数
    AsmMemoryLineIo io2;
    FakeArm still;
    io2.fnRespond = [&still](const QByteArray& s) {
        if (s.startsWith("MOVE")) return QVector<AsmScriptLine>{{0, "OK"}};   // 20261012 ZJH 接了但不走
        return still.respond(s);
    };
    AsmRobotDrive drive2(&io2, def);
    CHECK_FALSE(drive2.moveAxes(axes3(8.0, 4.0, 2.0), 150, nullptr, &bTimeout, &strErr));
    CHECK(bTimeout);
    CHECK(strErr.contains(QStringLiteral("没走到目标")));
    CHECK(strErr.contains(QStringLiteral("X 0.000")));
    CHECK(io2.countSent("MOVE") == 1);
}

TEST_CASE("Q9a-T2 robot drive: failures are named and never resent — no answer (timeout), ERR, garbage, OK without DONE (timeout), an error line while waiting") {
    AsmRobotMotionDef def;   // 20261012 ZJH 缺省：等 DONE
    def.nAckTimeoutMs = 100;
    bool bTimeout = false;
    QString strErr;
    {   // 20261012 ZJH ① 不应答
        AsmMemoryLineIo io;
        io.fnRespond = [](const QByteArray&) { return QVector<AsmScriptLine>{}; };
        AsmRobotDrive drive(&io, def);
        CHECK_FALSE(drive.moveAxes(axes3(1.0, 2.0, 3.0), 2000, nullptr, &bTimeout, &strErr));
        CHECK(bTimeout);
        CHECK(strErr.contains(QStringLiteral("没应答")));
        CHECK(strErr.count(QStringLiteral("不重发")) == 1);   // 20261012 ZJH Q9a 评审 B-M6：只说一次
        CHECK(io.countSent("MOVE") == 1);
    }
    {   // 20261012 ZJH ② 拒了
        AsmMemoryLineIo io;
        io.fnRespond = [](const QByteArray&) { return QVector<AsmScriptLine>{{0, "ERR out of reach"}}; };
        AsmRobotDrive drive(&io, def);
        CHECK_FALSE(drive.moveAxes(axes3(1.0, 2.0, 3.0), 2000, nullptr, &bTimeout, &strErr));
        CHECK_FALSE(bTimeout);
        CHECK(strErr.contains(QStringLiteral("拒绝运动")));
        CHECK(strErr.contains(QStringLiteral("out of reach")));
        CHECK(io.countSent("MOVE") == 1);
    }
    {   // 20261012 ZJH ③ 看不懂
        AsmMemoryLineIo io;
        io.fnRespond = [](const QByteArray&) { return QVector<AsmScriptLine>{{0, "HELLO"}}; };
        AsmRobotDrive drive(&io, def);
        CHECK_FALSE(drive.moveAxes(axes3(1.0, 2.0, 3.0), 2000, nullptr, &bTimeout, &strErr));
        CHECK(strErr.contains(QStringLiteral("看不懂")));
        CHECK(strErr.contains(QStringLiteral("HELLO")));
        CHECK(io.countSent("MOVE") == 1);   // 20261012 ZJH Q9a 评审 B-T4：看不懂也不重发
    }
    {   // 20261012 ZJH ④ 只回 OK 不回 DONE：等满总时限
        AsmMemoryLineIo io;
        io.fnRespond = [](const QByteArray&) { return QVector<AsmScriptLine>{{0, "OK"}}; };
        AsmRobotDrive drive(&io, def);
        QElapsedTimer t;
        t.start();
        CHECK_FALSE(drive.moveAxes(axes3(1.0, 2.0, 3.0), 200, nullptr, &bTimeout, &strErr));
        CHECK(bTimeout);
        CHECK(t.elapsed() >= 190);
        CHECK(strErr.contains(QStringLiteral("没报到位")));
        CHECK(io.countSent("MOVE") == 1);
    }
    {   // 20261012 ZJH ⑤ 等的时候来了出错行（心跳行不当回事）
        AsmMemoryLineIo io;
        io.fnRespond = [](const QByteArray&) { return QVector<AsmScriptLine>{{0, "OK"}, {10, "HEARTBEAT"}, {30, "ERR collision"}}; };
        AsmRobotDrive drive(&io, def);
        CHECK_FALSE(drive.moveAxes(axes3(1.0, 2.0, 3.0), 2000, nullptr, &bTimeout, &strErr));
        CHECK_FALSE(bTimeout);
        CHECK(strErr.contains(QStringLiteral("运动出错")));
        CHECK(strErr.contains(QStringLiteral("collision")));
        CHECK(io.countSent("MOVE") == 1);   // 20261012 ZJH Q9a 评审 B-T4：运动中途出错也不重发
    }
    {   // 20261012 ZJH ⑦ Q9a 评审 B-M6 / B-T4：链路断着——没发成（不是超时）、对端一行都没收到、「不重发」只说一次
        AsmMemoryLineIo io;
        io.setLinkUp(false);
        AsmRobotDrive drive(&io, def);
        CHECK_FALSE(drive.moveAxes(axes3(1.0, 2.0, 3.0), 2000, nullptr, &bTimeout, &strErr));
        CHECK_FALSE(bTimeout);
        CHECK(strErr.contains(QStringLiteral("没发成")));
        CHECK(strErr.count(QStringLiteral("不重发")) == 1);
        CHECK(io.sent().isEmpty());
    }
    {   // 20261012 ZJH ⑥ 读位姿：拒了、看不懂
        AsmMemoryLineIo io;
        io.fnRespond = [](const QByteArray&) { return QVector<AsmScriptLine>{{0, "ERR busy"}}; };
        AsmRobotDrive drive(&io, def);
        qal::AxisVec cur;
        CHECK_FALSE(drive.readAxes(&cur, &strErr));
        CHECK(strErr.contains(QStringLiteral("拒绝读位姿")));
        io.fnRespond = [](const QByteArray&) { return QVector<AsmScriptLine>{{0, "POS 1,2"}}; };
        CHECK_FALSE(drive.readAxes(&cur, &strErr));
        CHECK(strErr.contains(QStringLiteral("2 个")));
    }
}

TEST_CASE("Q9a-T2 robot drive: the stop flag only stops the waiting — the reason says the robot may still be moving; it returns within a slice, long before the motion timeout") {
    AsmMemoryLineIo io;
    io.fnRespond = [](const QByteArray&) { return QVector<AsmScriptLine>{{0, "OK"}}; };   // 20261012 ZJH 接了、一直不到位
    AsmRobotDrive drive(&io, AsmRobotMotionDef{});
    std::atomic_bool bStop{false};
    std::thread th([&bStop] {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        bStop = true;   // 20261012 ZJH 100 ms 后叫停
    });
    QElapsedTimer t;
    t.start();
    bool bTimeout = true;
    QString strErr;
    const bool bOk = drive.moveAxes(axes3(1.0, 2.0, 3.0), 10000, &bStop, &bTimeout, &strErr);
    const qint64 nMs = t.elapsed();
    th.join();
    CHECK_FALSE(bOk);
    CHECK_FALSE(bTimeout);
    CHECK(nMs < 1000);   // 20261012 ZJH 50 ms 一片看停止旗
    CHECK(strErr.contains(QStringLiteral("停不了机械手")));
    CHECK(io.countSent("MOVE") == 1);
}

TEST_CASE("Q9a-T2 robot drive in the step rig: calibration walk and full flow of a robot stage driven through the text protocol (fake arm moves the simulated stage) converge, true residual < 0.005 mm / 0.005 deg") {
    qal::StageParam stage;   // 20261012 ZJH 机械手：基座 (−300, 0)、工作范围 150–500
    stage.eKind = qal::StageKind::Robot;
    stage.robot.vBase = qal::Vec2{-300.0, 0.0};
    stage.robot.dRMin = 150.0;
    stage.robot.dRMax = 500.0;
    quartz::test::AsmStepRig rig(2, 0.3, -0.2, 0.8, true, stage);
    // 20261012 ZJH 运动输出换成「文本协议驱动 → 内存对端」：对端收到 MOVE 把仿真平台走到目标、回 OK 与 DONE；GETPOS 回仿真平台的读数
    auto pIo = std::make_shared<AsmMemoryLineIo>();
    std::shared_ptr<AsmSimStage> pSim = rig.pStage;
    pIo->fnRespond = [pSim](const QByteArray& sent) -> QVector<AsmScriptLine> {
        if (sent.startsWith("MOVE")) {
            const QVector<double> v = numbersOf(sent);   // 20261012 ZJH x y z rx ry rz
            if (v.size() != 6) return {{0, "ERR bad move"}};
            bool bT = false;
            QString strE;
            if (!pSim->moveAxes(axes3(v[0], v[1], v[5]), 1000, nullptr, &bT, &strE)) return {{0, "ERR sim"}};
            return {{0, "OK"}, {0, "DONE"}};
        }
        if (sent == "GETPOS") {
            const qal::AxisVec a = pSim->axes();
            return {{0, QStringLiteral("POS %1,%2,0,180,0,%3").arg(a.arrV[0], 0, 'f', 6).arg(a.arrV[1], 0, 'f', 6).arg(a.arrV[2], 0, 'f', 6).toUtf8()}};
        }
        return {{0, "ERR unknown"}};
    };
    auto pDrive = std::make_shared<AsmRobotDrive>(pIo.get(), AsmRobotMotionDef{});
    rig.pRt->setMotion(std::make_shared<AsmStageMotion>(pDrive, stage));
    rig.setParams(trunk::kCalibWalk, {{QStringLiteral("settleMs"), 0}});   // 20261012 ZJH 用例不等平台稳定
    quartz::abi::ResultTable t;
    const quartz::vision::RunReport rep = rig.run(AsmAction::Calibrate, &t);
    for (const QString& strNode : {trunk::kCalibWalk, trunk::kCalibSolve, trunk::kCalibSave}) {
        const auto* pNode = quartz::test::asmNodeOf(rep, strNode);
        REQUIRE_MESSAGE(pNode != nullptr, strNode.toStdString());
        INFO(strNode.toStdString(), "：", pNode->strErr.toStdString());
        CHECK(pNode->status == quartz::abi::ToolStatus::Ok);
    }
    CHECK(pIo->countSent("MOVE") >= 12);   // 20261012 ZJH 标定走位一步一行 MOVE（九点 + ±θ + 回基准）
    quartz::abi::ResultTable tf;
    rig.run(AsmAction::Full, &tf);
    INFO("闭环：", tf.scalar(QStringLiteral("闭环对位.err")).value(0).toInt());
    CHECK(tf.scalar(QStringLiteral("闭环对位.converged")).value(0).toBool());
    CHECK(tf.scalar(QStringLiteral("复检.ok")).value(0).toBool());
    double dMm = 0.0, dDeg = 0.0;
    rig.scene.residual(rig.virtualPose(), &dMm, &dDeg);
    CHECK(dMm < 0.005);
    CHECK(dDeg < 0.005);
}

// ============================================================================
// 20261012 ZJH Q9a 整分支评审修正（第 1 批）：迟到行、取整、读位姿没回音、取行立刻失败
// ============================================================================

namespace {

// 20261012 ZJH 取行立刻返回假的对端（通道停了 / 解绑了）：应答照回「接了」，数取行被叫了几次
class DeadTakeIo : public IAsmLineIo {
public:
    std::atomic<int> nTakes{0};   // 20261012 ZJH 取行次数
    bool request(const QByteArray&, QByteArray* pReply, int, bool* pbTimeout, QString*) override {
        if (pbTimeout) *pbTimeout = false;
        if (pReply) *pReply = "OK";   // 20261012 ZJH 接了
        return true;
    }
    bool sendLine(const QByteArray&, QString*) override { return true; }
    bool takeLine(QByteArray*, int) override {
        ++nTakes;       // 20261012 ZJH 记一次
        return false;   // 20261012 ZJH 立刻返回没有
    }
    bool linkUp() const override { return true; }
};

}   // namespace

TEST_CASE("Q9a review A-I1 robot drive: a late OK / DONE of a timed-out MOVE arriving after the next MOVE was written is not taken as its arrival - DONE is confirmed with GETPOS") {
    AsmRobotMotionDef def;   // 20261012 ZJH 等 DONE
    def.nAckTimeoutMs = 100;
    def.nPollMs = 10;
    AsmMemoryLineIo io;
    QElapsedTimer clock;      // 20261012 ZJH 对端的钟
    clock.start();
    QMutex mtx;               // 20261012 ZJH 护下面两项
    qint64 nArriveB = -1;     // 20261012 ZJH 机械手走到第二个目标的时刻（clock 毫秒；-1 = 还没发第二笔）
    int nMoves = 0;           // 20261012 ZJH 收到几个 MOVE
    io.fnRespond = [&](const QByteArray& s) -> QVector<AsmScriptLine> {
        QMutexLocker lk(&mtx);
        if (s.startsWith("MOVE")) {
            ++nMoves;
            if (nMoves == 1) return {{150, "OK"}, {160, "DONE"}};   // 20261012 ZJH 第一笔：应答迟到（超过 100 ms 时限），随后到位行
            nArriveB = clock.elapsed() + 400;                       // 20261012 ZJH 第二笔：400 ms 后才走到
            return {{100, "OK"}, {400, "DONE"}};
        }
        if (s == "GETPOS") {
            const bool bAtB = nArriveB >= 0 && clock.elapsed() >= nArriveB;   // 20261012 ZJH 此刻到没到第二个目标
            return {{0, bAtB ? QByteArrayLiteral("POS 20.000,0,0,180,0,0") : QByteArrayLiteral("POS 10.000,0,0,180,0,0")}};
        }
        return {{0, "ERR unknown"}};
    };
    AsmRobotDrive drive(&io, def);
    bool bTimeout = false;
    QString strErr;
    CHECK_FALSE(drive.moveAxes(axes3(10.0, 0.0, 0.0), 2000, nullptr, &bTimeout, &strErr));   // 20261012 ZJH 第一笔：应答超时（不重发）
    CHECK(bTimeout);
    REQUIRE_MESSAGE(drive.moveAxes(axes3(20.0, 0.0, 0.0), 3000, nullptr, &bTimeout, &strErr), strErr.toStdString());
    {
        QMutexLocker lk(&mtx);
        INFO("返回时刻 ", clock.elapsed(), " ms，到第二个目标的时刻 ", nArriveB, " ms");
        CHECK(clock.elapsed() >= nArriveB);   // 20261012 ZJH 返回时机械手真到了（原来拿迟到的 DONE 当到位，约 160 ms 就返回、机械手还在第一个目标）
    }
    CHECK(io.countSent("MOVE") == 2);
    CHECK(io.countSent("GETPOS") >= 2);
}

TEST_CASE("Q9a review A-I5 robot drive: in-position is judged against the target as sent (rounded to the protocol decimals) - with 1 decimal a robot on 123.5 is in position for 123.4567, polling and DONE alike") {
    for (const bool bWaitDone : {false, true}) {
        INFO("bWaitDone=", bWaitDone);
        AsmMemoryLineIo io;
        FakeArm arm;   // 20261012 ZJH 收到 MOVE 立刻到 MOVE 里写的数
        io.fnRespond = [&arm](const QByteArray& s) { return arm.respond(s); };
        AsmRobotMotionDef def;
        def.bWaitDone = bWaitDone;
        def.nDecimals = 1;
        def.nPollMs = 10;
        AsmRobotDrive drive(&io, def);
        bool bTimeout = true;
        QString strErr;
        REQUIRE_MESSAGE(drive.moveAxes(axes3(123.4567, -45.6789, 12.345), 500, nullptr, &bTimeout, &strErr), strErr.toStdString());
        CHECK(io.sent().value(0) == QByteArray("MOVE 123.5,-45.7,0.0,180.0,0.0,12.3"));
        CHECK(io.countSent("MOVE") == 1);
    }
}

TEST_CASE("Q9a review B-A4 robot drive: polling keeps asking when a GETPOS goes unanswered and still sends one MOVE; never answered = motion timeout naming the last read; ERR to GETPOS fails at once") {
    AsmRobotMotionDef def;
    def.bWaitDone = false;
    def.nAckTimeoutMs = 50;
    def.nPollMs = 10;
    {   // 20261012 ZJH 前 3 问不回（走动时不回读位姿的控制器），之后照回：到位
        AsmMemoryLineIo io;
        FakeArm arm;
        int nAsk = 0;   // 20261012 ZJH 问了几次 GETPOS
        io.fnRespond = [&](const QByteArray& s) -> QVector<AsmScriptLine> {
            if (s == "GETPOS" && ++nAsk <= 3) return {};
            return arm.respond(s);
        };
        AsmRobotDrive drive(&io, def);
        bool bTimeout = true;
        QString strErr;
        REQUIRE_MESSAGE(drive.moveAxes(axes3(5.0, 6.0, 7.0), 2000, nullptr, &bTimeout, &strErr), strErr.toStdString());
        CHECK_FALSE(bTimeout);
        CHECK(io.countSent("MOVE") == 1);
        CHECK(io.countSent("GETPOS") == 4);
    }
    {   // 20261012 ZJH 一直不回：到总时限报运动超时，带上最后一次读位姿的原因
        AsmMemoryLineIo io;
        io.fnRespond = [](const QByteArray& s) { return s.startsWith("MOVE") ? QVector<AsmScriptLine>{{0, "OK"}} : QVector<AsmScriptLine>{}; };
        AsmRobotDrive drive(&io, def);
        bool bTimeout = false;
        QString strErr;
        CHECK_FALSE(drive.moveAxes(axes3(5.0, 6.0, 7.0), 300, nullptr, &bTimeout, &strErr));
        CHECK(bTimeout);
        CHECK(strErr.contains(QStringLiteral("最后一次读位姿")));
        CHECK(strErr.contains(QStringLiteral("没应答")));
        CHECK(io.countSent("MOVE") == 1);
        CHECK(io.countSent("GETPOS") >= 2);
    }
    {   // 20261012 ZJH GETPOS 回 ERR：机械手明说不回，立刻失败（不是超时）
        AsmMemoryLineIo io;
        io.fnRespond = [](const QByteArray& s) { return s.startsWith("MOVE") ? QVector<AsmScriptLine>{{0, "OK"}} : QVector<AsmScriptLine>{{0, "ERR no pos"}}; };
        AsmRobotDrive drive(&io, def);
        bool bTimeout = true;
        QString strErr;
        QElapsedTimer t;
        t.start();
        CHECK_FALSE(drive.moveAxes(axes3(5.0, 6.0, 7.0), 2000, nullptr, &bTimeout, &strErr));
        CHECK_FALSE(bTimeout);
        CHECK(t.elapsed() < 1000);
        CHECK(strErr.contains(QStringLiteral("拒绝读位姿")));
        CHECK(io.countSent("GETPOS") == 1);
    }
}

TEST_CASE("Q9a review A-I1 robot drive: a late OK landing in the GETPOS reply window is not taken as a position - reading asks once more") {
    AsmRobotMotionDef def;
    def.nAckTimeoutMs = 100;
    AsmMemoryLineIo io;
    io.fnRespond = [](const QByteArray& s) -> QVector<AsmScriptLine> {
        if (s.startsWith("MOVE")) return {{150, "OK"}};                       // 20261012 ZJH 应答迟到（超时之后才到）
        if (s == "GETPOS") return {{80, "POS 1.000,2.000,0,180,0,3.000"}};   // 20261012 ZJH 位姿回得慢一点：迟到的 OK 先到
        return {{0, "ERR unknown"}};
    };
    AsmRobotDrive drive(&io, def);
    bool bTimeout = false;
    QString strErr;
    CHECK_FALSE(drive.moveAxes(axes3(1.0, 2.0, 3.0), 2000, nullptr, &bTimeout, &strErr));   // 20261012 ZJH 应答超时
    CHECK(bTimeout);
    qal::AxisVec cur;
    REQUIRE_MESSAGE(drive.readAxes(&cur, &strErr), strErr.toStdString());   // 20261012 ZJH 第一问拿到迟到的 OK → 再问一次
    CHECK(cur.arrV[0] == 1.0);
    CHECK(cur.arrV[2] == 3.0);
    CHECK(io.countSent("GETPOS") == 2);
    CHECK(io.countSent("MOVE") == 1);
}

TEST_CASE("Q9a review A-M7 robot drive: waiting for DONE does not spin when taking a line fails at once (channel stopped / unbound) - it sleeps out each slice") {
    DeadTakeIo io;
    AsmRobotDrive drive(&io, AsmRobotMotionDef{});
    bool bTimeout = false;
    QString strErr;
    CHECK_FALSE(drive.moveAxes(axes3(1.0, 2.0, 3.0), 300, nullptr, &bTimeout, &strErr));
    CHECK(bTimeout);
    INFO("取行次数 ", io.nTakes.load());
    CHECK(io.nTakes.load() <= 12);   // 20261012 ZJH 50 ms 一片：300 ms 约 6 片（原来空转上万次）
}

namespace {

// 20261012 ZJH 步进夹具的运动输出换成「文本协议驱动 → 内存对端」：MOVE 把仿真平台走到目标、回 OK，nDoneMs 后回 DONE；GETPOS 回仿真平台读数
std::shared_ptr<AsmMemoryLineIo> wireRobotDrive(quartz::test::AsmStepRig& rig, const qal::StageParam& stage, int nDoneMs) {
    auto pIo = std::make_shared<AsmMemoryLineIo>();   // 20261012 ZJH 内存对端
    std::shared_ptr<AsmSimStage> pSim = rig.pStage;   // 20261012 ZJH 仿真平台（控制器 X / Y / Rz）
    pIo->fnRespond = [pSim, nDoneMs](const QByteArray& sent) -> QVector<AsmScriptLine> {
        if (sent.startsWith("MOVE")) {
            const QVector<double> v = numbersOf(sent);   // 20261012 ZJH x y z rx ry rz
            if (v.size() != 6) return {{0, "ERR bad move"}};
            bool bT = false;
            QString strE;
            if (!pSim->moveAxes(axes3(v[0], v[1], v[5]), 1000, nullptr, &bT, &strE)) return {{0, "ERR sim"}};
            return {{0, "OK"}, {nDoneMs, "DONE"}};
        }
        if (sent == "GETPOS") {
            const qal::AxisVec a = pSim->axes();
            return {{0, QStringLiteral("POS %1,%2,0,180,0,%3").arg(a.arrV[0], 0, 'f', 6).arg(a.arrV[1], 0, 'f', 6).arg(a.arrV[2], 0, 'f', 6).toUtf8()}};
        }
        return {{0, "ERR unknown"}};
    };
    rig.pRt->setMotion(std::make_shared<AsmStageMotion>(std::make_shared<AsmRobotDrive>(pIo.get(), AsmRobotMotionDef{}), stage));
    rig.setParams(trunk::kCalibWalk, {{QStringLiteral("settleMs"), 0}});   // 20261012 ZJH 用例不等平台稳定
    return pIo;   // 20261012 ZJH 交回（用例数行、对端要活得比运行时的驱动久）
}

// 20261012 ZJH 机械手：基座 (−300, 0)、工作范围 150–dRMax
qal::StageParam robotAt300(double dRMax) {
    qal::StageParam stage;
    stage.eKind = qal::StageKind::Robot;
    stage.robot.vBase = qal::Vec2{-300.0, 0.0};
    stage.robot.dRMin = 150.0;
    stage.robot.dRMax = dRMax;
    return stage;   // 20261012 ZJH 交回
}

}   // namespace

TEST_CASE("Q9a review B-T5 robot drive in the step rig: a calibration walk point the robot cannot reach is refused before any MOVE, in robot words") {
    const qal::StageParam stage = robotAt300(300.2);   // 20261012 ZJH 基准位姿离基座 300 mm：沿 X 走一步就出了外半径
    quartz::test::AsmStepRig rig(2, 0.3, -0.2, 0.8, true, stage);
    std::shared_ptr<AsmMemoryLineIo> pIo = wireRobotDrive(rig, stage, 0);
    quartz::abi::ResultTable t;
    const quartz::vision::RunReport rep = rig.run(AsmAction::Calibrate, &t);
    const auto* pNode = quartz::test::asmNodeOf(rep, trunk::kCalibWalk);
    REQUIRE(pNode != nullptr);
    INFO("原因：", pNode->strErr.toStdString());
    CHECK(pNode->status != quartz::abi::ToolStatus::Ok);
    CHECK(pNode->strErr.contains(QStringLiteral("机械手够不着")));
    CHECK(pNode->strErr.contains(QStringLiteral("机械手没动")));
    CHECK_FALSE(pNode->strErr.contains(QStringLiteral("转角")));   // 20261012 ZJH 不是 UVW 的说法
    CHECK(pIo->countSent("MOVE") == 0);                           // 20261012 ZJH 一步都没走
}

TEST_CASE("Q9a review A-I6 robot drive in the step rig: a calibration walk stopped while the robot moves keeps the robot's own reason (it may still be moving), not 'the platform stopped at step N'") {
    const qal::StageParam stage = robotAt300(500.0);
    quartz::test::AsmStepRig rig(2, 0.3, -0.2, 0.8, true, stage);
    std::shared_ptr<AsmMemoryLineIo> pIo = wireRobotDrive(rig, stage, 400);   // 20261012 ZJH 每步 400 ms 才报到位
    std::thread th([&rig] {
        std::this_thread::sleep_for(std::chrono::milliseconds(150));
        rig.bStop = true;   // 20261012 ZJH 第一步走着的时候叫停
    });
    quartz::abi::ResultTable t;
    const quartz::vision::RunReport rep = rig.run(AsmAction::Calibrate, &t);
    th.join();
    const auto* pNode = quartz::test::asmNodeOf(rep, trunk::kCalibWalk);
    REQUIRE(pNode != nullptr);
    INFO("原因：", pNode->strErr.toStdString());
    CHECK(pNode->status != quartz::abi::ToolStatus::Ok);
    CHECK(pNode->strErr.contains(QStringLiteral("第 1 步")));
    CHECK(pNode->strErr.contains(QStringLiteral("机械手可能还在走")));
    CHECK_FALSE(pNode->strErr.contains(QStringLiteral("平台停在")));
    CHECK(pIo->countSent("MOVE") == 1);
}

TEST_CASE("Q9b-T6 robot drive with an increment template: reads the current pose before each MOVE (GETPOS then MOVE), sends the increment, checks arrival on current + increment; an unreadable current pose sends no MOVE; an absolute template does not ask first") {
    AsmMemoryLineIo io;
    FakeArm arm;
    arm.bDelta = true;   // 20261012 ZJH 这台假机械手把 MOVE 的数当增量
    arm.dX = 10.0;
    arm.dY = -2.0;
    arm.dRz = 1.0;
    io.fnRespond = [&arm](const QByteArray& s) { return arm.respond(s); };
    AsmRobotMotionDef def;
    def.strMove = QStringLiteral("MOVE {dx},{dy},0,180,0,{drz}");
    AsmRobotDrive drive(&io, def);
    bool bTimeout = true;
    QString strErr;
    REQUIRE_MESSAGE(drive.moveAxes(axes3(10.5, -2.25, 3.0), 2000, nullptr, &bTimeout, &strErr), strErr.toStdString());
    REQUIRE(io.sent().size() >= 2);
    CHECK(io.sent().value(0) == QByteArray("GETPOS"));                          // 20261012 ZJH 先读当前
    CHECK(io.sent().value(1) == QByteArray("MOVE 0.500,-0.250,0,180,0,2.000"));  // 20261012 ZJH 再发增量
    CHECK(io.countSent("MOVE") == 1);
    CHECK(arm.dX == 10.5);   // 20261012 ZJH 走到了目标（到位核对按当前 + 增量）
    CHECK(arm.dRz == 3.0);
    // 20261012 ZJH 读不到当前位姿：一行 MOVE 都不发，说清楚
    const int nMovesBefore = io.countSent("MOVE");   // 20261012 ZJH 之前发过的 MOVE
    io.fnRespond = [&arm](const QByteArray& s) -> QVector<AsmScriptLine> {
        if (s == "GETPOS") return {{0, "BLAH"}};
        return arm.respond(s);
    };
    CHECK_FALSE(drive.moveAxes(axes3(11.0, -2.0, 3.0), 2000, nullptr, &bTimeout, &strErr));
    CHECK(strErr.contains(QStringLiteral("读不到机械手当前位姿")));
    CHECK(io.countSent("MOVE") == nMovesBefore);
    // 20261012 ZJH 绝对模板：第一行就是 MOVE，不先问
    AsmMemoryLineIo io2;
    FakeArm arm2;
    io2.fnRespond = [&arm2](const QByteArray& s) { return arm2.respond(s); };
    AsmRobotDrive drive2(&io2, AsmRobotMotionDef{});
    REQUIRE_MESSAGE(drive2.moveAxes(axes3(1.0, 2.0, 3.0), 2000, nullptr, &bTimeout, &strErr), strErr.toStdString());
    CHECK(io2.sent().value(0).startsWith("MOVE"));
    // 20261012 ZJH 核到位拿机械手真正收到的目标：小数位 0、当前 X 10.4 → 目标 12 发增量「2」，机械手走到 12.4 就算到位（拿 12 比永远差 0.4）
    AsmMemoryLineIo io3;
    FakeArm arm3;
    arm3.bDelta = true;
    arm3.dX = 10.4;
    io3.fnRespond = [&arm3](const QByteArray& s) { return arm3.respond(s); };
    AsmRobotMotionDef def3;
    def3.strMove = QStringLiteral("MOVE {dx},{dy},0,180,0,{drz}");
    def3.nDecimals = 0;
    AsmRobotDrive drive3(&io3, def3);
    REQUIRE_MESSAGE(drive3.moveAxes(axes3(12.0, 0.0, 0.0), 2000, nullptr, &bTimeout, &strErr), strErr.toStdString());
    CHECK(io3.sent().value(1) == QByteArray("MOVE 2,0,0,180,0,0"));
    CHECK(arm3.dX == doctest::Approx(12.4));
}

TEST_CASE("Q9b 评审 A-M3 / A-M6 增量模板下发前读位姿：读的时候被停不发；读用掉大半时限不发并按超时报；读超时报超时；拿到迟到的到位行再问一次照发") {
    AsmRobotMotionDef def;
    def.strMove = QStringLiteral("MOVE {dx},{dy},0,180,0,{drz}");
    def.nAckTimeoutMs = 1000;
    bool bTimeout = false;
    QString strErr;
    // 20261013 ZJH ① 读的时候被停：一行 MOVE 都不发
    {
        AsmMemoryLineIo io;
        FakeArm arm;
        arm.bDelta = true;
        std::atomic_bool bStop{false};
        io.fnRespond = [&arm, &bStop](const QByteArray& s) {
            if (s == "GETPOS") bStop.store(true);   // 20261013 ZJH 操作员在读位姿时按了停止
            return arm.respond(s);
        };
        AsmRobotDrive drive(&io, def);
        CHECK_FALSE(drive.moveAxes(axes3(1.0, 0.0, 0.0), 2000, &bStop, &bTimeout, &strErr));
        CHECK(strErr.contains(QStringLiteral("中止")));
        CHECK(io.countSent("MOVE") == 0);
    }
    // 20261013 ZJH ② 读位姿 900 ms 才回、总时限 1200 ms：剩下的不到一半应答时限——不发、按超时报
    {
        AsmMemoryLineIo io;
        FakeArm arm;
        arm.bDelta = true;
        io.fnRespond = [&arm](const QByteArray& s) -> QVector<AsmScriptLine> {
            if (s == "GETPOS") {
                QVector<AsmScriptLine> v = arm.respond(s);
                for (AsmScriptLine& l : v) l.nDelayMs = 900;
                return v;
            }
            return arm.respond(s);
        };
        AsmRobotDrive drive(&io, def);
        bTimeout = false;
        CHECK_FALSE(drive.moveAxes(axes3(1.0, 0.0, 0.0), 1200, nullptr, &bTimeout, &strErr));
        CHECK(bTimeout);
        CHECK(strErr.contains(QStringLiteral("时限")));
        CHECK(io.countSent("MOVE") == 0);
    }
    // 20261013 ZJH ③ 读位姿没回音：按超时报（不是配置错），不发
    {
        AsmMemoryLineIo io;
        FakeArm arm;
        io.fnRespond = [&arm](const QByteArray& s) -> QVector<AsmScriptLine> {
            if (s == "GETPOS") return {};
            return arm.respond(s);
        };
        AsmRobotDrive drive(&io, def);
        bTimeout = false;
        CHECK_FALSE(drive.moveAxes(axes3(1.0, 0.0, 0.0), 1500, nullptr, &bTimeout, &strErr));
        CHECK(bTimeout);
        CHECK(io.countSent("MOVE") == 0);
    }
    // 20261013 ZJH ④ 第一问拿到上一笔迟到的到位行：再问一次，按第二问的当前位姿发增量
    {
        AsmMemoryLineIo io;
        FakeArm arm;
        arm.bDelta = true;
        arm.dX = 2.0;
        int nGet = 0;
        io.fnRespond = [&arm, &nGet](const QByteArray& s) -> QVector<AsmScriptLine> {
            if (s == "GETPOS" && ++nGet == 1) return {{0, "DONE"}};
            return arm.respond(s);
        };
        AsmRobotDrive drive(&io, def);
        REQUIRE_MESSAGE(drive.moveAxes(axes3(3.0, 0.0, 0.0), 2000, nullptr, &bTimeout, &strErr), strErr.toStdString());
        REQUIRE(io.sent().size() >= 3);
        CHECK(io.sent().value(0) == QByteArray("GETPOS"));
        CHECK(io.sent().value(1) == QByteArray("GETPOS"));
        CHECK(io.sent().value(2) == QByteArray("MOVE 1.000,0.000,0,180,0,0.000"));
        CHECK(arm.dX == 3.0);
    }
}

// 20261014 ZJH Q11a-T1（裁定 Q11a-R1）：机械手文本协议的驱动自述——停止旗只停「等」、停不了机械手
TEST_CASE("Q11a-T1 robot drive info: named, and the stop flag does not halt the robot") {
    AsmMemoryLineIo io;
    AsmRobotDrive drive(&io, AsmRobotMotionDef{});
    CHECK_FALSE(drive.driveInfo().bStopHalts);
    CHECK(drive.driveInfo().strKind.contains(QStringLiteral("机械手")));
}
