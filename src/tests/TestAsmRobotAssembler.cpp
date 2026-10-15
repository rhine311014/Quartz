// 20261012 ZJH Q9a-T3 装配器 + 文本通道 + 假机械手的端到端（设计 docs/superpowers/specs/2026-10-12-quartz-q9a-robot-stage-design.md §4）。
// 图像级场景照 AsmImageRig（两台相机、两点）；运动输出换成机械手文本协议，走方案 comm 段里的一条文本通道（真 TCP）。
// 假机械手的「机器人程序」：收到 MOVE 记下控制器 X / Y / Rz → 按正解（轴向 ⊙ 实轴）重画虚拟场景 → 回 OK → 20 ms 后回 DONE；
// GETPOS 回当前位姿。场景与标定由用例自己备（组合根只给仿真平台画场景、补真标定）。
// 判据：全流程收敛、真实残差 < 0.005 mm；运动输出是平台换算包着机械手驱动；每个 MOVE 对端只收到一次；
// 故障注入（拒绝、装哑）点名原因、装哑那一步不重发
#include <doctest/doctest.h>
#include "AsmCalibStore.h"        // 写真标定
#include "AsmCreate.h"            // 20261012 ZJH Q9a 评审 A-I2：建第二个装配工位
#include "AsmImageRig.h"          // 图像级场景夹具
#include "AsmSceneRenderer.h"     // 虚拟场景（用例自己画）
#include "AsmStageMotion.h"       // 运动输出是不是平台换算
#include "AsmVars.h"              // asmSafeDirName：标定目录
#include "FakeRobot.h"            // 假机械手（真 TCP）
#include <QJsonArray>
#include <QMutex>
#include <QMutexLocker>
#include <QThread>
#include <array>
#include <cmath>
#include <memory>

using namespace quartz::assembly;
using quartz::test::AsmImageRig;
using quartz::test::AsmScriptLine;
using quartz::test::FakeRobot;
namespace qal = quartz::align;

namespace {

// 20261012 ZJH 机械手平台（缺省：控制器轴向 (+1, −1, −1)、基座在原点、工作范围 0–600 mm）
qal::StageParam robotStage() {
    qal::StageParam s;
    s.eKind = qal::StageKind::Robot;
    return s;
}

// 20261012 ZJH 假机械手控制器里跑的「机器人程序」（在夹具线程上被调）
class RobotProgram {
public:
    enum class Mode { Ok, RejectMove, SilentMove };   // 20261012 ZJH 正常 / MOVE 回 ERR / MOVE 不回
    RobotProgram(const qal::StageParam& stage, const AsmSceneRenderer* pScene) : m_stage(stage), m_pScene(pScene) {}

    void setMode(Mode e) {
        QMutexLocker lk(&m_mutex);
        m_eMode = e;
    }
    void setDoneDelayMs(int n) {   // 20261012 ZJH Q9a-T4 走得慢一点（造「动作在跑」）
        QMutexLocker lk(&m_mutex);
        m_nDoneDelayMs = n;
    }
    std::array<double, 3> axes() const {   // 20261012 ZJH Q9a-T4 控制器 X / Y / Rz 现在在哪
        QMutexLocker lk(&m_mutex);
        return m_arrAxis;
    }
    int moves() const {   // 20261012 ZJH 收到几个 MOVE
        QMutexLocker lk(&m_mutex);
        return m_nMoves;
    }
    QStringList renderErrors() const {
        QMutexLocker lk(&m_mutex);
        return m_lstRenderErr;
    }
    // 20261012 ZJH 当前虚拟位姿（控制器轴按正解换回平台位姿）
    qal::Axis3 pose() const {
        QMutexLocker lk(&m_mutex);
        return poseOf(m_arrAxis);
    }

    // 20261012 ZJH 收尾闸门：回完 OK 之后在夹具线程上重画（到位之后相机才拍；DONE 从这里做完起算）
    void afterReply(const QByteArray& line) {
        QMutexLocker lk(&m_mutex);
        if (!line.startsWith("MOVE ") || m_eMode != Mode::Ok) return;   // 20261012 ZJH 只有接了的 MOVE 要重画
        QString strErr;   // 20261012 ZJH 重画失败的原因
        if (!m_pScene->renderAt(poseOf(m_arrAxis), &strErr)) m_lstRenderErr << strErr;
    }

    QVector<AsmScriptLine> respond(const QByteArray& line) {
        QMutexLocker lk(&m_mutex);
        if (line.startsWith("MOVE ")) {
            ++m_nMoves;
            if (m_eMode == Mode::RejectMove) return {{0, QByteArrayLiteral("ERR 7 joint limit")}};
            if (m_eMode == Mode::SilentMove) return {};
            const QList<QByteArray> lst = line.mid(5).split(',');   // 20261012 ZJH 缺省模板 x,y,z,rx,ry,rz
            if (lst.size() != 6) return {{0, QByteArrayLiteral("ERR 2 bad move")}};
            m_arrAxis = {lst[0].toDouble(), lst[1].toDouble(), lst[5].toDouble()};
            // 20261012 ZJH 收尾闸门：先回 OK（真控制器接了就回），走到的重画在回完之后做（afterReply），DONE 从重画完起算——
            // 原来先重画再回 OK，盘或 CPU 一卡应答就超时（全量偶发）
            return {{0, QByteArrayLiteral("OK")}, {m_nDoneDelayMs, QByteArrayLiteral("DONE")}};
        }
        if (line == "GETPOS") {
            return {{0, QStringLiteral("POS %1,%2,0,180,0,%3").arg(m_arrAxis[0], 0, 'f', 4).arg(m_arrAxis[1], 0, 'f', 4).arg(m_arrAxis[2], 0, 'f', 4).toUtf8()}};
        }
        return {{0, QByteArrayLiteral("ERR 1 unknown")}};
    }

private:
    qal::Axis3 poseOf(const std::array<double, 3>& a) const {
        qal::AxisVec v;   // 20261012 ZJH 控制器 X / Y / Rz
        v.nCount = 3;
        v.arrV = {a[0], a[1], a[2], 0.0};
        qal::Pose p;
        qal::stageForward(m_stage, v, &p);   // 20261012 ZJH 轴向 ⊙ 实轴
        return qal::Axis3{p.dX, p.dY, p.dDeg};
    }

    mutable QMutex m_mutex;
    qal::StageParam m_stage;
    const AsmSceneRenderer* m_pScene;
    Mode m_eMode = Mode::Ok;
    int m_nMoves = 0;
    int m_nDoneDelayMs = 20;   // 20261012 ZJH Q9a-T4 OK 之后多久回 DONE
    std::array<double, 3> m_arrAxis{0.0, 0.0, 0.0};   // 20261012 ZJH 控制器 X / Y / Rz（起始 = 原点）
    QStringList m_lstRenderErr;
};

// 20261012 ZJH 一套：假机械手 + 图像级场景（运动输出走机械手文本协议）。成员顺序要紧：组合根最先拆（不再发 MOVE），假机械手最后
struct RobotRig {
    FakeRobot robot;
    FakeRobot reqRobot;   // 20261012 ZJH Q9a-T4 机械手发请求的那一条（机器人程序开的第二个 socket，裁定 Q9a-R5）
    bool bRequests = false;
    AsmSceneRenderer scene;
    std::unique_ptr<RobotProgram> pProg;
    std::unique_ptr<AsmImageRig> pRig;

    explicit RobotRig(bool bWriteCalib = true, bool bWithRequests = false) : bRequests(bWithRequests) {
        QString strErr;
        REQUIRE_MESSAGE(robot.listen(&strErr), strErr.toStdString());
        if (bRequests) REQUIRE_MESSAGE(reqRobot.listen(&strErr), strErr.toStdString());
        pRig = std::make_unique<AsmImageRig>(2, false, 0, 0, robotStage());
        AsmImageRig& rig = *pRig;
        // 20261012 ZJH ① 场景（参考图、起始帧）：用例自己画
        REQUIRE_MESSAGE(AsmSceneRenderer::fromJson(rig.def.motion.sim.scene, rig.strRoot, rig.def.platform.sign, &scene, &strErr), strErr.toStdString());
        REQUIRE_MESSAGE(scene.writeReferences(&strErr), strErr.toStdString());
        REQUIRE_MESSAGE(scene.renderAt(qal::Axis3{}, &strErr), strErr.toStdString());
        // 20261012 ZJH ② 真标定（与组合根给仿真场景补的同一份）
        if (bWriteCalib) {
            AsmCalibStore calib(rig.strRoot + QStringLiteral("/assembly/") + asmSafeDirName(QStringLiteral("装配1")) + QStringLiteral("/calib.json"));
            QString strWarn;
            calib.load(&strWarn);
            for (const AsmPosition& p : rig.def.vecPositions) {
                qal::CalibInfo info;
                REQUIRE(scene.trueCalib(p.strCamera, qal::Axis3{}, &info));
                calib.setCalibFor(p.strCamera, p.eRole, info);
            }
            REQUIRE_MESSAGE(calib.save(&strErr), strErr.toStdString());
        }
        // 20261012 ZJH ③ 运动输出换成机械手文本协议；comm 段一条文本通道连假机械手
        AssemblyDef d = rig.def;
        d.motion.eKind = AsmMotionKind::Robot;
        d.motion.strChannel = QStringLiteral("arm1");
        if (bRequests) {   // 20261012 ZJH Q9a-T4 机器人请求走第二条文本通道
            d.robotReq.bEnabled = true;
            d.robotReq.strChannel = QStringLiteral("arm2");
        }
        quartz::vision::StationDef* pSt = rig.sol.station(QStringLiteral("装配1"));
        REQUIRE(pSt != nullptr);
        storeAssemblyDef(pSt, d);
        rig.def = d;
        rig.sol.comm = QJsonObject{{QStringLiteral("channels"), QJsonArray{QJsonObject{
            {QStringLiteral("name"), QStringLiteral("arm1")},
            {QStringLiteral("transport"), QJsonObject{{QStringLiteral("type"), QStringLiteral("tcpClient")}, {QStringLiteral("host"), QStringLiteral("127.0.0.1")},
                                                      {QStringLiteral("port"), static_cast<int>(robot.port())}, {QStringLiteral("connectTimeoutMs"), 1000}}},
            {QStringLiteral("protocol"), QJsonObject{{QStringLiteral("type"), QStringLiteral("text")}}},
            {QStringLiteral("reconnectIntervalMs"), 200}}}}};
        if (bRequests) {   // 20261012 ZJH Q9a-T4 第二条文本通道连发请求的那个 socket
            QJsonArray arr = rig.sol.comm.value(QStringLiteral("channels")).toArray();
            arr.append(QJsonObject{{QStringLiteral("name"), QStringLiteral("arm2")},
                                   {QStringLiteral("transport"), QJsonObject{{QStringLiteral("type"), QStringLiteral("tcpClient")}, {QStringLiteral("host"), QStringLiteral("127.0.0.1")},
                                                                             {QStringLiteral("port"), static_cast<int>(reqRobot.port())}, {QStringLiteral("connectTimeoutMs"), 1000}}},
                                   {QStringLiteral("protocol"), QJsonObject{{QStringLiteral("type"), QStringLiteral("text")}}},
                                   {QStringLiteral("reconnectIntervalMs"), 200}});
            rig.sol.comm.insert(QStringLiteral("channels"), arr);
        }
        pProg = std::make_unique<RobotProgram>(d.stage, &scene);
        RobotProgram* pP = pProg.get();
        robot.setResponder([pP](const QByteArray& line) { return pP->respond(line); });
        robot.setAfterReply([pP](const QByteArray& line) { pP->afterReply(line); });   // 20261012 ZJH 收尾闸门：先回 OK 再重画
    }

    // 20261012 ZJH 装起来、跑起来，等文本通道连上
    void start() {
        pRig->start();
        REQUIRE(quartz::test::asmWaitFor([this] { return robot.connected(); }, 5000));
        if (bRequests) REQUIRE(quartz::test::asmWaitFor([this] { return reqRobot.connected(); }, 5000));
    }

    // 20261012 ZJH 组合根先拆（不再发 MOVE）；20261012 ZJH 收尾闸门：再停假机械手（等夹具线程手上的那一行做完）——
    // 原来直接放机器人程序与场景，失败路径上夹具线程还在给超时的那一步重画，访问已释放的场景（SIGSEGV）
    ~RobotRig() {
        pRig.reset();
        robot.stop();
        reqRobot.stop();
    }
};

}   // namespace

TEST_CASE("Q9a-T3 robot assembler: the motion output is the platform conversion over the robot drive on the text channel; a full flow converges at image level and every MOVE reaches the robot once") {
    RobotRig r;
    r.start();
    std::shared_ptr<AsmRuntime> pRt = r.pRig->pAsm->runtime(QStringLiteral("装配1"));
    REQUIRE(pRt != nullptr);
    CHECK(dynamic_cast<AsmStageMotion*>(pRt->motion()) != nullptr);
    const AsmCompletion c = r.pRig->fire(AsmAction::Full);
    INFO("错误：", c.strErr.toStdString(), " 码 ", static_cast<int>(c.eErr));
    CHECK(c.outcome == quartz::vision::RunOutcome::Done);
    CHECK(c.bOk);
    CHECK(c.nLoops >= 1);
    CHECK(std::fabs(c.poseDev.dX) < 0.005);
    CHECK(std::fabs(c.poseDev.dY) < 0.005);
    double dDeg = 0.0;
    const double dMm = r.scene.residualMm(r.pProg->pose(), &dDeg);   // 20261012 ZJH 机械手真走到的位姿的真实残差
    MESSAGE("loops=", c.nLoops, " MOVE=", r.pProg->moves(), " 真实残差 ", dMm, " mm / ", dDeg, "°");
    CHECK(dMm < 0.005);
    CHECK(dDeg < 0.005);
    CHECK(r.pProg->moves() >= 1);
    CHECK(r.robot.countReceived(QByteArrayLiteral("MOVE")) == r.pProg->moves());   // 20261012 ZJH 没有重发
    CHECK(r.robot.countReceived(QByteArrayLiteral("GETPOS")) >= 1);                  // 20261012 ZJH 读过当前位姿
    CHECK(r.pProg->renderErrors().isEmpty());
}

TEST_CASE("Q9a-T3 robot assembler: the calibration walk drives the robot over the text channel and the walked calibration then converges a full flow") {
    RobotRig r(false);   // 20261012 ZJH 不预写标定：靠标定走位
    r.start();
    r.pRig->pSa->runner(QStringLiteral("装配1"))->setParams(trunk::kCalibWalk, {{QStringLiteral("settleMs"), 0}}, nullptr);
    QThread::msleep(50);
    const AsmCompletion cal = r.pRig->fire(AsmAction::Calibrate);
    INFO("标定：", cal.strErr.toStdString(), " 码 ", static_cast<int>(cal.eErr));
    REQUIRE(cal.bOk);
    CHECK(r.pProg->moves() >= 12);   // 20261012 ZJH 九宫格 + 正反转
    const AsmCompletion c = r.pRig->fire(AsmAction::Full);
    INFO("全流程：", c.strErr.toStdString(), " 码 ", static_cast<int>(c.eErr));
    CHECK(c.bOk);
    double dDeg = 0.0;
    const double dMm = r.scene.residualMm(r.pProg->pose(), &dDeg);
    MESSAGE("走位标定后：真实残差 ", dMm, " mm / ", dDeg, "°");
    CHECK(dMm < 0.005);
    CHECK(dDeg < 0.005);
}

TEST_CASE("Q9a-T3 robot assembler faults: a robot that rejects MOVE fails the flow naming the robot's reason; a robot that never answers fails it as not answered, and that MOVE is not resent") {
    RobotRig r;
    r.start();
    r.pProg->setMode(RobotProgram::Mode::RejectMove);
    const AsmCompletion cRej = r.pRig->fire(AsmAction::Full);
    INFO("拒绝：", cRej.strErr.toStdString());
    CHECK_FALSE(cRej.bOk);
    CHECK(cRej.strErr.contains(QStringLiteral("拒绝运动")));
    CHECK(cRej.strErr.contains(QStringLiteral("joint limit")));
    CHECK(cRej.eErr == AsmErr::Config);          // 20261012 ZJH 不是超时（运动输出的非超时失败同 PLC 口径）
    r.pProg->setMode(RobotProgram::Mode::SilentMove);
    const int nBefore = r.robot.countReceived(QByteArrayLiteral("MOVE"));   // 20261012 ZJH 装哑之前收到的
    const AsmCompletion cSil = r.pRig->fire(AsmAction::Full);
    INFO("装哑：", cSil.strErr.toStdString());
    CHECK_FALSE(cSil.bOk);
    CHECK(cSil.strErr.contains(QStringLiteral("没应答")));
    CHECK(cSil.strErr.count(QStringLiteral("不重发")) == 1);   // 20261012 ZJH Q9a 评审 B-M6：通道与驱动不再各说一遍
    CHECK(cSil.eErr == AsmErr::MotionTimeout);   // 20261012 ZJH 应答超时一路交到错误码
    CHECK(r.robot.countReceived(QByteArrayLiteral("MOVE")) == nBefore + 1);   // 20261012 ZJH 那一步只发了一次
    CHECK(r.robot.connections() == 1);                                         // 20261012 ZJH 超时不断链
}

TEST_CASE("Q9a-T3 robot assembler: a robot motion output whose channel is missing or is not a text channel fails assembly, naming the station and the channel") {
    RobotRig r;
    AsmImageRig& rig = *r.pRig;
    for (const char* szProto : {"modbusTcp", ""}) {
        INFO("通道协议：", szProto);
        quartz::vision::Solution sol = rig.sol;
        if (*szProto) {   // 20261012 ZJH 同名通道是 Modbus 主站
            QJsonArray arr = sol.comm.value(QStringLiteral("channels")).toArray();   // 20261012 ZJH 通道表
            QJsonObject objCh = arr.at(0).toObject();                                 // 20261012 ZJH arm1 那一条
            objCh.insert(QStringLiteral("protocol"), QJsonObject{{QStringLiteral("type"), QString::fromLatin1(szProto)}});
            arr.replace(0, objCh);
            sol.comm.insert(QStringLiteral("channels"), arr);
        } else {          // 20261012 ZJH 方案里没有这条通道
            sol.comm = QJsonObject();
        }
        quartz::app::SolutionAssembler sa(rig.registry);
        quartz::app::AssemblyAssembler asmAsm(rig.pDir);
        asmAsm.setDataRoot(rig.strRoot);
        QString strErr;
        REQUIRE_MESSAGE(asmAsm.prepare(sol, &strErr), strErr.toStdString());
        REQUIRE_MESSAGE(sa.build(sol, quartz::vision::SimCameraConfig(), &strErr), strErr.toStdString());
        CHECK_FALSE(asmAsm.build(sol, sa, &strErr));
        INFO("原因：", strErr.toStdString());
        CHECK(strErr.contains(QStringLiteral("装配1")));
        CHECK(strErr.contains(QStringLiteral("arm1")));
        CHECK(strErr.contains(*szProto ? QStringLiteral("不是文本通道") : QStringLiteral("不存在")));
        CHECK_FALSE(asmAsm.isActive());
        sa.stopAll();
    }
}

// 20261012 ZJH Q9a-T4 假机械手收到的最后一行以 prefix 开头的（没有为空）
QByteArray lastReceived(const FakeRobot& robot, const QByteArray& prefix) {
    const QList<QByteArray> lst = robot.received();
    for (qsizetype i = lst.size() - 1; i >= 0; --i) {
        if (lst.at(i).startsWith(prefix)) return lst.at(i);
    }
    return QByteArray();
}

TEST_CASE("Q9a-T4 robot assembler: the robot asks for a full flow on its own text channel and gets OK with its controller target, residual and loops; a request while busy gets NG busy; the board text names both links and the last request") {
    RobotRig r(true, true);
    r.start();
    r.reqRobot.push(0, "REQ 5 0 7");
    REQUIRE(quartz::test::asmWaitFor([&] { return r.reqRobot.countReceived("OK 5") + r.reqRobot.countReceived("NG 5") >= 1; }, 60000));
    const QByteArray ok = lastReceived(r.reqRobot, "OK 5");
    INFO("回复：", lastReceived(r.reqRobot, "NG").toStdString(), " / ", ok.toStdString());
    REQUIRE(ok.startsWith("OK 5 "));
    const QList<QByteArray> lstFields = ok.mid(5).split(',');   // 20261012 ZJH x,y,rz,dx,dy,dd,loops
    REQUIRE(lstFields.size() == 7);
    const std::array<double, 3> arrAxes = r.pProg->axes();     // 20261012 ZJH 机械手最后走到的控制器坐标
    CHECK(std::fabs(lstFields[0].toDouble() - arrAxes[0]) < 0.0011);
    CHECK(std::fabs(lstFields[1].toDouble() - arrAxes[1]) < 0.0011);
    CHECK(std::fabs(lstFields[2].toDouble() - arrAxes[2]) < 0.0011);
    CHECK(std::fabs(lstFields[3].toDouble()) < 0.005);         // 20261012 ZJH 残差
    CHECK(std::fabs(lstFields[4].toDouble()) < 0.005);
    CHECK(lstFields[6].toInt() >= 1);                          // 20261012 ZJH 闭环次数
    bool bHas = false;
    const QString strBoard = r.pRig->pAsm->robotStatusText(QStringLiteral("装配1"), &bHas);
    INFO("阶段板：", strBoard.toStdString());
    CHECK(bHas);
    CHECK(strBoard.contains(QStringLiteral("arm1")));
    CHECK(strBoard.contains(QStringLiteral("arm2")));
    CHECK(strBoard.contains(QStringLiteral("REQ 5 0 7")));
    // 20261012 ZJH 忙：标定走位 12 步、机械手每步慢一点；在走的时候再来一个请求当场回 NG 忙
    r.pRig->pSa->runner(QStringLiteral("装配1"))->setParams(trunk::kCalibWalk, {{QStringLiteral("settleMs"), 0}}, nullptr);
    r.pProg->setDoneDelayMs(300);
    const int nMoves = r.pProg->moves();
    r.reqRobot.push(0, "REQ 6");
    REQUIRE(quartz::test::asmWaitFor([&] { return r.pProg->moves() > nMoves; }, 30000));
    r.reqRobot.push(0, "REQ 3");
    // 20261012 ZJH Q9a 评审 B-T3：整行相等（前缀匹配会把「NG 3 12」被中止、「NG 3 13」配置错也算成忙）
    REQUIRE(quartz::test::asmWaitFor([&] { return r.reqRobot.received().count(QByteArrayLiteral("NG 3 1")) == 1; }, 5000));
    REQUIRE(quartz::test::asmWaitFor([&] { return r.reqRobot.countReceived("OK 6") + r.reqRobot.countReceived("NG 6") >= 1; }, 60000));
    CHECK(r.reqRobot.countReceived("OK 6") == 1);
}

TEST_CASE("Q9a-T4 robot assembler: a robot request on a channel that is not a text channel fails assembly, naming the request and the channel") {
    RobotRig r(true, true);
    AsmImageRig& rig = *r.pRig;
    quartz::vision::Solution sol = rig.sol;
    QJsonArray arr = sol.comm.value(QStringLiteral("channels")).toArray();   // 20261012 ZJH 通道表
    QJsonObject objCh = arr.at(1).toObject();   // 20261012 ZJH arm2（请求那条）换成 Modbus 主站
    objCh.insert(QStringLiteral("protocol"), QJsonObject{{QStringLiteral("type"), QStringLiteral("modbusTcp")}});
    arr.replace(1, objCh);
    sol.comm.insert(QStringLiteral("channels"), arr);
    quartz::app::SolutionAssembler sa(rig.registry);
    quartz::app::AssemblyAssembler asmAsm(rig.pDir);
    asmAsm.setDataRoot(rig.strRoot);
    QString strErr;
    REQUIRE_MESSAGE(asmAsm.prepare(sol, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(sa.build(sol, quartz::vision::SimCameraConfig(), &strErr), strErr.toStdString());
    CHECK_FALSE(asmAsm.build(sol, sa, &strErr));
    INFO("原因：", strErr.toStdString());
    CHECK(strErr.contains(QStringLiteral("机器人请求")));
    CHECK(strErr.contains(QStringLiteral("arm2")));
    CHECK(strErr.contains(QStringLiteral("不是文本通道")));
    sa.stopAll();
}

// ============================================================================
// 20261012 ZJH Q9a 整分支评审修正（第 1 批）：组合根那一跳
// ============================================================================

TEST_CASE("Q9a review A-I4 robot assembler: a compute request on the robot stage replies the product deviation in controller axes like x / y / rz (default sign +1 -1 -1)") {
    auto pMtx = std::make_shared<QMutex>();                     // 20261012 ZJH 护下面一项（中枢回调在工位线程上）
    auto pDone = std::make_shared<QVector<AsmCompletion>>();    // 20261012 ZJH 中枢的每一次完成
    RobotRig r(true, true);
    r.start();
    AsmTriggerHub* pHub = r.pRig->pAsm->hub(QStringLiteral("装配1"));
    REQUIRE(pHub != nullptr);
    const int nId = pHub->addListener([pMtx, pDone](const AsmCompletion& c) {
        QMutexLocker lk(pMtx.get());
        pDone->append(c);
    });
    // 20261012 ZJH 拍目标 → 拍对象 → 计算（计算用前两步的定位）
    for (const char* sz : {"1", "2", "3"}) {
        const QByteArray cmd(sz);   // 20261012 ZJH 动作号
        r.reqRobot.push(0, QByteArrayLiteral("REQ ") + cmd);
        REQUIRE(quartz::test::asmWaitFor([&] { return r.reqRobot.countReceived("OK " + cmd) + r.reqRobot.countReceived("NG " + cmd) >= 1; }, 60000));
    }
    pHub->removeListener(nId);
    const QByteArray ok = lastReceived(r.reqRobot, "OK 3");
    INFO("回复：", lastReceived(r.reqRobot, "NG").toStdString(), " / ", ok.toStdString());
    REQUIRE(ok.startsWith("OK 3 "));
    const QList<QByteArray> lst = ok.mid(5).split(',');   // 20261012 ZJH x,y,rz,dx,dy,dd,loops
    REQUIRE(lst.size() == 7);
    AsmCompletion c;   // 20261012 ZJH 计算那一单
    {
        QMutexLocker lk(pMtx.get());
        for (const AsmCompletion& x : *pDone) {
            if (x.req.eAction == AsmAction::Compute) c = x;
        }
    }
    REQUIRE(c.bHasDev);
    INFO("平台口径偏差 ", c.poseDev.dX, ", ", c.poseDev.dY, ", ", c.poseDev.dDeg);
    REQUIRE(std::fabs(c.poseDev.dY) > 0.05);     // 20261012 ZJH 场景里产品偏了（分得出符号）
    REQUIRE(std::fabs(c.poseDev.dDeg) > 0.05);
    CHECK(std::fabs(lst[3].toDouble() - c.poseDev.dX) < 0.0011);      // 20261012 ZJH X 轴向 +1
    CHECK(std::fabs(lst[4].toDouble() + c.poseDev.dY) < 0.0011);      // 20261012 ZJH Y 轴向 −1：与 y 同口径（原来照抄平台口径，反号）
    CHECK(std::fabs(lst[5].toDouble() + c.poseDev.dDeg) < 0.0011);    // 20261012 ZJH Rz 轴向 −1
}

TEST_CASE("Q9a review A-I2 robot assembler: two assembly stations using the same text channel fail assembly, naming the channel and both stations") {
    RobotRig r;
    AsmImageRig& rig = *r.pRig;
    quartz::vision::Solution sol = rig.sol;
    AsmTableChange chg;   // 20261012 ZJH 第二个装配工位的位置工位
    QString strErr;
    AssemblyDef d2 = rig.def;   // 20261012 ZJH 同一份定义：运动输出也是 arm1
    for (AsmPosition& p : d2.vecPositions) p.strStation.clear();   // 20261012 ZJH 位置工位由生成器另起名（不能抢装配1 的）
    REQUIRE_MESSAGE(createAssemblyStation(&sol, QStringLiteral("装配2"), d2, &chg, &strErr), strErr.toStdString());
    quartz::app::SolutionAssembler sa(rig.registry);
    quartz::app::AssemblyAssembler asmAsm(rig.pDir);
    asmAsm.setDataRoot(rig.strRoot);
    REQUIRE_MESSAGE(asmAsm.prepare(sol, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(sa.build(sol, quartz::vision::SimCameraConfig(), &strErr), strErr.toStdString());
    CHECK_FALSE(asmAsm.build(sol, sa, &strErr));
    INFO("原因：", strErr.toStdString());
    CHECK(strErr.contains(QStringLiteral("arm1")));
    CHECK(strErr.contains(QStringLiteral("装配1")));
    CHECK(strErr.contains(QStringLiteral("装配2")));
    CHECK_FALSE(asmAsm.isActive());
    sa.stopAll();
}

TEST_CASE("Q9a review A-M13 robot assembler: a PLC motion output or PLC command word on a text channel fails assembly, naming the station and the channel") {
    RobotRig r;
    AsmImageRig& rig = *r.pRig;
    for (int nCase = 0; nCase < 2; ++nCase) {
        INFO("情形 ", nCase);
        quartz::vision::Solution sol = rig.sol;
        AssemblyDef d = rig.def;
        if (nCase == 0) {   // 20261012 ZJH PLC 运动输出配到文本通道上
            d.motion.eKind = AsmMotionKind::Plc;
            d.motion.strChannel = QStringLiteral("arm1");
        } else {            // 20261012 ZJH PLC 命令字配到文本通道上（运动输出仿真）
            d.motion.eKind = AsmMotionKind::Sim;
            d.plc.bEnabled = true;
            d.plc.strChannel = QStringLiteral("arm1");
        }
        storeAssemblyDef(sol.station(QStringLiteral("装配1")), d);
        quartz::app::SolutionAssembler sa(rig.registry);
        quartz::app::AssemblyAssembler asmAsm(rig.pDir);
        asmAsm.setDataRoot(rig.strRoot);
        QString strErr;
        REQUIRE_MESSAGE(asmAsm.prepare(sol, &strErr), strErr.toStdString());
        REQUIRE_MESSAGE(sa.build(sol, quartz::vision::SimCameraConfig(), &strErr), strErr.toStdString());
        CHECK_FALSE(asmAsm.build(sol, sa, &strErr));
        INFO("原因：", strErr.toStdString());
        CHECK(strErr.contains(QStringLiteral("装配1")));
        CHECK(strErr.contains(QStringLiteral("arm1")));
        CHECK(strErr.contains(QStringLiteral("不读写字")));
        CHECK(strErr.contains(nCase == 0 ? QStringLiteral("运动输出") : QStringLiteral("PLC 命令字")));
        CHECK_FALSE(asmAsm.isActive());
        sa.stopAll();
    }
}

TEST_CASE("Q9a review A-I8 robot assembler: after stop (the teardown hook retires the wiring) rewireForStart rebuilds it on the same runners and channels and the robot's requests are answered again; while wired it changes nothing") {
    RobotRig r(true, true);
    r.start();
    AsmImageRig& rig = *r.pRig;
    const std::shared_ptr<AsmRuntime> pRt0 = rig.pAsm->runtime(QStringLiteral("装配1"));   // 20261012 ZJH 这一代的运行时
    REQUIRE(pRt0 != nullptr);
    QString strErr;
    REQUIRE_MESSAGE(rig.pAsm->rewireForStart(rig.sol, *rig.pSa, &strErr), strErr.toStdString());   // 20261012 ZJH 接线还在：不动
    CHECK(rig.pAsm->runtime(QStringLiteral("装配1")) == pRt0);
    r.reqRobot.push(0, "REQ 1");
    REQUIRE(quartz::test::asmWaitFor([&] { return r.reqRobot.countReceived("OK 1") + r.reqRobot.countReceived("NG 1") >= 1; }, 60000));
    CHECK(r.reqRobot.countReceived("OK 1") == 1);
    rig.pSa->stopAll();   // 20261012 ZJH 顶栏「停止」：拆工位钩子把接线退役
    CHECK_FALSE(rig.pAsm->isActive());
    REQUIRE_MESSAGE(rig.pAsm->rewireForStart(rig.sol, *rig.pSa, &strErr), strErr.toStdString());   // 20261012 ZJH 顶栏「启动」（不重装）
    CHECK(rig.pAsm->isActive());
    REQUIRE_MESSAGE(rig.pSa->startAll(&strErr), strErr.toStdString());
    REQUIRE_MESSAGE(rig.pAsm->start(&strErr), strErr.toStdString());
    REQUIRE(quartz::test::asmWaitFor([&] { return r.reqRobot.connections() >= 2 && r.reqRobot.connected(); }, 5000));
    r.reqRobot.push(0, "REQ 1");
    REQUIRE(quartz::test::asmWaitFor([&] { return r.reqRobot.countReceived("OK 1") + r.reqRobot.countReceived("NG 1") >= 2; }, 60000));
    CHECK(r.reqRobot.countReceived("OK 1") == 2);   // 20261012 ZJH 原来：监听器没再起来，请求进了队列没人取
}

TEST_CASE("Q9a review A-M12 robot assembler: a robot stage with simulated motion whose start pose lies inside the inner radius (robot parked at its base) still assembles - the start pose is a reading, not a target") {
    qal::StageParam st = robotStage();
    st.robot.dRMin = 100.0;   // 20261012 ZJH 内半径 100 mm、基座在原点：起点 (0, 0) 离基座 0 mm
    AsmImageRig rig(2, false, 0, 0, st);
    rig.start();              // 20261012 ZJH 原来装配失败：「机械手逆解：目标 TCP 离基座 0.000 mm…」
    CHECK(rig.pAsm->isActive());
    CHECK(rig.pAsm->simStage(QStringLiteral("装配1")) != nullptr);
}

// 20261012 ZJH Q9a 整分支评审修正（第 2 批）B-5：阶段板的链路一句话分清「已连」「重连中」
TEST_CASE("Q9a review B-5 robot assembler: the board link text says reconnecting while the client text channel backs off, not just 'not connected'") {
    RobotRig r;
    r.start();
    bool bHas = false;   // 20261012 ZJH 有没有机械手链路
    CHECK(r.pRig->pAsm->robotStatusText(QStringLiteral("装配1"), &bHas).contains(QStringLiteral("已连")));
    CHECK(bHas);
    r.robot.stop();      // 20261012 ZJH 机械手控制器关了：客户端文本通道按退避重连
    REQUIRE(quartz::test::asmWaitFor([&] { return r.pRig->pAsm->robotStatusText(QStringLiteral("装配1"), &bHas).contains(QStringLiteral("重连中")); }, 5000));
}
