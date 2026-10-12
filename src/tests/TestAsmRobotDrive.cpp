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
    double dTX = 0.0, dTY = 0.0, dTRz = 0.0; // 20261012 ZJH 目标
    QVector<AsmScriptLine> respond(const QByteArray& sent) {
        if (sent.startsWith("MOVE")) {
            const QVector<double> v = numbersOf(sent);   // 20261012 ZJH x y z rx ry rz
            if (v.size() == 6) {
                dTX = v[0];
                dTY = v[1];
                dTRz = v[5];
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
        CHECK(strErr.contains(QStringLiteral("不重发")));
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
