// 20261006 ZJH BetterVision 对位复刻 P1-4（D 阶段）：组合根的对位接线（AlignAssembler + AssemblerPositionPort + BvChannelWordIo）。
// 夹具：真 SolutionAssembler + 模拟相机 + 位置工位（流程里两个「计算」节点按常数给出目标 / 对象 Mark 的像素坐标与角度）
//       + FakePlc（基恩士上位链路 BV 方言 .H、真 TCP），用例线程扮 PLC：写指令块、等视觉触发、读结果区。
// 期望值：同一组 Mark 坐标交给「引擎直连假端口」（AlignEngineRig）跑一遍，端到端的回复必须逐值相同；照 FACO 的 O 走过去，虚拟平台真值残差 <0.002。
// 用例名以规格编号开头（S-RT / S-CMD / S-HSK / S-MV），过滤用 -sf="*TestAlignAssembler*"。
#include <doctest/doctest.h>
#include "AlignAssembler.h"
#include "AlignBridge.h"        // 20261006 ZJH P1-6b：引擎状态桥（AlignWiring 的状态来源）
#include "AlignWiring.h"        // 20261006 ZJH P1-6b：对位界面钩子的组合根实现
#include "AlignEngineSimSupport.h"   // VirtualXydPlatform / AlignEngineRig / LockedBvIo / FakePositionPort
#include "AlignImport.h"        // 20261006 ZJH 评审 m1：导入停对位的收尾
#include "AlignProductOps.h"    // 20261007 ZJH P2 收口 M2：品种动作同步（定位模板跟着清 / 拷）
#include "AssemblerPositionPort.h"
#include "BvImageTransferModel.h"   // 20261007 ZJH P2 收口 M4：取图变换键
#include "BvTemplateEdit.h"     // 20261007 ZJH P2 收口 M2：按品种模板的编辑器（品种动作经它改节点参数）
#include "BvTemplateWiring.h"   // 20261007 ZJH P2 收口 M2：组合根钩子
#include "BvRoughModel.h"       // 20261007 ZJH P2-4a：BV 粗定位模板与精定位配置（生成 103 / 101 节点参数）
#include "FakePlc.h"
#include "HalconEngine.h"
#include "MasterChannel.h"
#include "PluginHost.h"
#include "ResultTable.h"        // 20261007 ZJH P2-4a：直接跑一次节点取参考值
#include "SimCamera.h"
#include "Solution.h"
#include "SolutionAssembler.h"
#include "StationRunner.h"
#include "TcpClientTransport.h"
#include "协议/KeyencePcLinkBv.h"
#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>         // 20261006 ZJH 评审 m1：拷 BV 导入夹具
#include <QElapsedTimer>
#include <QHash>    // 20261012 ZJH Q6-T3：按工位数发布条数
#include <QMutex>   // 20261012 ZJH Q6-T3：发布回调在工位线程上
#include <QFile>
#include <QFileInfo>            // 20261006 ZJH 评审 m1：找夹具目录
#include <QProcess>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>               // 20261007 ZJH P2 收口 M2：主线程晚一会儿才处理品种动作
#include <HalconCpp.h>          // 20261007 ZJH P2-4a：生成场景图
#include <mutex>                // 20261007 ZJH 事件表的锁
#include <thread>               // 20261007 ZJH P2 收口 M2：扮引擎线程投递
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

using namespace quartz::align;
using quartz::app::AlignAssembler;
using quartz::app::AlignPortOptions;
using quartz::app::AssemblerPositionPort;
using quartz::app::BvChannelWordIo;
using quartz::app::SolutionAssembler;
using quartz::test::AlignEngineRig;
using quartz::test::FakePlc;
using quartz::test::LockedBvIo;
using quartz::test::VirtualXydPlatform;
using quartz::vision::Solution;
using quartz::vision::StationDef;

namespace {

constexpr int kB = 100;                       // 20261006 ZJH 基址
std::atomic<bool> g_bNoStop{false};           // 20261006 ZJH 评审 F1：端口接口带停止标志，用例线程扮引擎时传一个永不置位的
const char* const kWs = "WS0";                // 20261006 ZJH BV 工位名
const char* const kChannel = "bv_plc";        // 20261006 ZJH PLC 通道名

// 20261006 ZJH 插件注册表（Template / Calc 等真插件，进程内只加载一次）
quartz::vision::ToolRegistry& asmRegistry() {
    static quartz::vision::ToolRegistry s_registry;   // 20261006 ZJH 注册表
    static bool s_bLoaded = false;                    // 20261006 ZJH 加载过没有
    if (!s_bLoaded) {
        quartz::vision::PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_registry);
        s_bLoaded = true;
    }
    return s_registry;
}

// 20261006 ZJH 等条件成立（最多 nMaxMs）
bool waitFor(const std::function<bool()>& fn, int nMaxMs) {
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < nMaxMs) {
        if (fn()) return true;
        QThread::msleep(5);
    }
    return fn();
}

// 20261006 ZJH 一个 Mark：像素与角度。两边（端到端的计算节点、引擎直连的假端口）用的是同一份已经过文本往返的值
struct MarkPx {
    double dX = 0.0;
    double dY = 0.0;
    double dAngle = 0.0;
};

// 20261006 ZJH 数值 → 计算节点能读的表达式文本（12 位小数；负数写成 0 − |v|，不依赖一元负号）
QString exprOf(double v) {
    const QString s = QString::number(std::fabs(v), 'f', 12);
    return v < 0.0 ? QStringLiteral("(0 - %1)").arg(s) : s;
}
// 20261006 ZJH 文本往返后的值（与计算节点算出来的一字不差）
double roundTrip(double v) {
    return QString::number(v, 'f', 12).toDouble();
}

// 20261006 ZJH 位置 k 的目标 / 对象 Mark（虚拟平台轴位 0、无噪声）
MarkPx markOf(const VirtualXydPlatform& sim, int k, bool bTarget) {
    const Vec2 w = bTarget ? sim.vecTarget[static_cast<std::size_t>(k)] : sim.objectWorld(k, Axis3());
    const Vec2 px = sim.worldToPixel(k, w);
    const double dAngle = -sim.vecCam[static_cast<std::size_t>(k)].dRotDeg;   // 20261006 ZJH 轴位 0：sign_d·0 − rot（同 VirtualXydPlatform::compute）
    return MarkPx{roundTrip(px.dX), roundTrip(px.dY), roundTrip(dAngle)};
}

// 20261006 ZJH 一个计算节点：value1 = x、value2 = y、value3 = 角度
QJsonObject calcNode(const QString& strName, const MarkPx& m) {
    const QString strRules = QStringLiteral(R"js([{"name": "x", "expr": "%1"}, {"name": "y", "expr": "%2"}, {"name": "a", "expr": "%3"}])js")
                                 .arg(exprOf(m.dX), exprOf(m.dY), exprOf(m.dAngle));
    QJsonObject params;
    params.insert(QStringLiteral("rules"), strRules);
    QJsonObject node;
    node.insert(QStringLiteral("name"), strName);
    node.insert(QStringLiteral("type"), QStringLiteral("Calc"));
    node.insert(QStringLiteral("params"), params);
    return node;
}

// 20261006 ZJH 一个模板节点（模拟耗时）
QJsonObject slowNode(const QString& strName, int nDelayMs) {
    QJsonObject params;
    params.insert(QStringLiteral("delayMs"), nDelayMs);
    QJsonObject node;
    node.insert(QStringLiteral("name"), strName);
    node.insert(QStringLiteral("type"), QStringLiteral("Template"));
    node.insert(QStringLiteral("params"), params);
    return node;
}

// 20261006 ZJH 一个位置工位（软触发、等帧 1000 ms）
// 20261007 ZJH P2-4a 加 edges（缺省空：原有用例的计算节点不需要连线）
StationDef posStation(const QString& strName, const QString& strCamera, const QJsonArray& nodes, const char* szMode = "Software",
                      const QJsonArray& edges = QJsonArray()) {
    QJsonObject flow;
    flow.insert(QStringLiteral("nodes"), nodes);
    flow.insert(QStringLiteral("edges"), edges);
    QJsonObject trig;
    trig.insert(QStringLiteral("mode"), QString::fromLatin1(szMode));
    trig.insert(QStringLiteral("timeoutMs"), 1000);
    QJsonObject queue;
    queue.insert(QStringLiteral("capacity"), 4);
    queue.insert(QStringLiteral("policy"), QStringLiteral("DropOldest"));
    queue.insert(QStringLiteral("maxAgeMs"), 500);
    QJsonObject o;
    o.insert(QStringLiteral("name"), strName);
    o.insert(QStringLiteral("cameras"), QJsonArray{strCamera});
    o.insert(QStringLiteral("trigger"), trig);
    o.insert(QStringLiteral("queue"), queue);
    o.insert(QStringLiteral("flow"), flow);
    StationDef def;
    QString strErr;
    REQUIRE_MESSAGE(def.fromJson(o, &strErr), strErr.toStdString());
    return def;
}

// 20261006 ZJH 方案 comm 段：一条接 FakePlc 的基恩士 BV 方言主站（协议 65、DM 区、超时不断链）
QJsonObject commOf(quint16 nPort, int nMaxWords = 200) {
    QJsonObject transport;
    transport.insert(QStringLiteral("type"), QStringLiteral("tcpClient"));
    transport.insert(QStringLiteral("host"), QStringLiteral("127.0.0.1"));
    transport.insert(QStringLiteral("port"), static_cast<int>(nPort));
    transport.insert(QStringLiteral("connectTimeoutMs"), 1000);
    QJsonObject protocol;
    protocol.insert(QStringLiteral("type"), QStringLiteral("pcLinkBv"));
    protocol.insert(QStringLiteral("terminator"), QStringLiteral("CR"));
    protocol.insert(QStringLiteral("maxWords"), nMaxWords);
    QJsonObject ch;
    ch.insert(QStringLiteral("name"), QString::fromLatin1(kChannel));
    ch.insert(QStringLiteral("kind"), QStringLiteral("master"));
    ch.insert(QStringLiteral("transport"), transport);
    ch.insert(QStringLiteral("protocol"), protocol);
    ch.insert(QStringLiteral("requestTimeoutMs"), 800);
    ch.insert(QStringLiteral("addrPrefix"), QStringLiteral("DM"));
    ch.insert(QStringLiteral("reconnectIntervalMs"), 200);
    ch.insert(QStringLiteral("keepLinkOnTimeout"), true);
    QJsonObject comm;
    comm.insert(QStringLiteral("channels"), QJsonArray{ch});
    return comm;
}

// 20261006 ZJH 对位结构配置：WS0、N=2 不分离、位置 0/1 → 工位「位置1」/「位置2」、目标节点「目标」、对象节点「对象」、双字分体、B=100、指数 3/3
AlignConfig alignConfigOf(bool bOnlineStatus) {
    AlignConfig cfg;
    cfg.system.unitExp.nXY = 3;
    cfg.system.unitExp.nD = 3;
    cfg.system.nMaxFaJobNums = 3;
    AlignWorkstationConfig ws;
    ws.strName = QString::fromLatin1(kWs);
    ws.nPositionNum = 2;
    ws.nCameraNum = 2;
    for (int k = 0; k < 2; ++k) {
        AlignPositionConfig pos;
        pos.nIndex = k;
        pos.strStation = (k == 0) ? QStringLiteral("位置1") : QStringLiteral("位置2");
        pos.nCamIndex = k;
        pos.target.strNode = QStringLiteral("目标");
        pos.object.strNode = QStringLiteral("对象");
        ws.vecPositions.push_back(pos);
    }
    ws.comm.strChannel = QString::fromLatin1(kChannel);
    ws.comm.nProtocol = 65;
    ws.comm.nRegAddress = kB;
    ws.comm.bVisionOnlineStatus = bOnlineStatus;
    cfg.vecWorkstations.push_back(ws);
    return cfg;
}

// 20261006 ZJH PLC 一侧：双字（低字在前）读写
void pokeDwords(FakePlc& plc, int nAddr, const std::vector<std::int32_t>& vec) {
    QVector<quint16> w;
    for (std::int32_t v : vec) {
        const auto u = static_cast<std::uint32_t>(v);
        w << static_cast<quint16>(u & 0xFFFFu) << static_cast<quint16>(u >> 16);
    }
    plc.poke(nAddr, w);
}
std::vector<std::int32_t> peekDwords(const FakePlc& plc, int nAddr, int nCount) {
    const QVector<quint16> w = plc.peek(nAddr, nCount * 2);
    REQUIRE(w.size() == nCount * 2);
    std::vector<std::int32_t> vec;
    for (int i = 0; i < nCount; ++i) {
        vec.push_back(static_cast<std::int32_t>(static_cast<std::uint32_t>(w[2 * i]) | (static_cast<std::uint32_t>(w[2 * i + 1]) << 16)));
    }
    return vec;
}

// 20261006 ZJH PLC 看到的一次回复
struct PlcSeen {
    bool bReplied = false;               // 20261006 ZJH 等到了视觉触发
    std::int32_t nCode = 0;              // 20261006 ZJH B+52
    std::int32_t nR = 0;                 // 20261006 ZJH B+54
    std::vector<std::int32_t> vecMove;   // 20261006 ZJH B+64（3 个双字）
};

// 20261006 ZJH PLC 发指令（不等）：清视觉触发与结果区 → 写 [1, 码, P1..P5]
void plcSend(FakePlc& plc, int nCode, std::array<int, 5> anP) {
    pokeDwords(plc, kB + 50, {0, 0, 0, 0, 0});
    pokeDwords(plc, kB, {1, nCode, anP[0], anP[1], anP[2], anP[3], anP[4]});
}
// 20261006 ZJH 等视觉触发并读回结果区
PlcSeen plcWait(const FakePlc& plc, int nMaxMs) {
    PlcSeen s;
    s.bReplied = waitFor([&] { return peekDwords(plc, kB + 50, 1)[0] == 1; }, nMaxMs);
    const std::vector<std::int32_t> res = peekDwords(plc, kB + 52, 2);
    s.nCode = res[0];
    s.nR = res[1];
    s.vecMove = peekDwords(plc, kB + 64, 3);
    return s;
}
// 20261006 ZJH 发一条并等回复
PlcSeen plcCommand(FakePlc& plc, int nCode, std::array<int, 5> anP, int nMaxMs = 8000) {
    plcSend(plc, nCode, anP);
    return plcWait(plc, nMaxMs);
}

// 20261006 ZJH 端到端夹具。成员声明顺序即析构逆序：对位接线先死（摘钩子、停引擎）→ 装配器（停工位、通道）→ PLC
struct E2E {
    QTemporaryDir dir;                                   // 20261006 ZJH 运行数据根（临时，不碰 build/Debug 下的 recipes）
    FakePlc plc{FakePlc::Dialect::PcLink, 1024};         // 20261006 ZJH PLC
    VirtualXydPlatform sim;                              // 20261006 ZJH 只用来算 Mark 像素与真值残差
    std::array<MarkPx, 2> arrTarget{};                   // 20261006 ZJH 位置 k 的目标 Mark
    std::array<MarkPx, 2> arrObject{};                   // 20261006 ZJH 位置 k 的对象 Mark
    Solution solution = Solution::makeEmpty(QStringLiteral("P1-4D"));   // 20261006 ZJH 方案
    quartz::vision::SimCameraConfig camTemplate;         // 20261006 ZJH 模拟相机模板
    SolutionAssembler assembler{asmRegistry()};          // 20261006 ZJH 装配器
    AlignAssembler alignAsm;                             // 20261006 ZJH 被测

    E2E() {
        REQUIRE(quartz::vision::HalconEngine::init(nullptr));
        QString strErr;
        REQUIRE_MESSAGE(plc.listen(&strErr), strErr.toStdString());
        sim.setupDefault(0.8, -0.6, 1.2, 0.0);
        for (int k = 0; k < 2; ++k) {
            arrTarget[static_cast<std::size_t>(k)] = markOf(sim, k, true);
            arrObject[static_cast<std::size_t>(k)] = markOf(sim, k, false);
        }
        camTemplate.nWidth = 64;
        camTemplate.nHeight = 48;
        camTemplate.dFps = 50.0;
        camTemplate.nPoolBlocks = 16;
        AlignEngineOptions opts;   // 20261006 ZJH 节拍调短（生产不改）
        opts.nStartupDelayMs = 0;
        opts.nPollIdleMs = 5;
        opts.nAfterCommandMs = 1;
        opts.nSnapTimeoutMs = 1000;
        opts.nWatchdogPeriodMs = 0;
        opts.nMmvaTimeoutMs = 2000;
        alignAsm.setEngineOptions(opts);
        alignAsm.setDataRoot(dir.path());
        AlignPortOptions po;   // 20261006 ZJH 计算节点的输出键：value1/2/3
        po.keys.strX = QStringLiteral("value1");
        po.keys.strY = QStringLiteral("value2");
        po.keys.strAngle = QStringLiteral("value3");
        po.keys.strScore.clear();
        po.keys.strAux0X.clear();
        po.keys.strAux0Y.clear();
        po.keys.strCandidate.clear();
        po.keys.strErr.clear();
        alignAsm.setPortOptions(po);
    }
    ~E2E() {
        plc.stop();   // 20261006 ZJH 先断 PLC：之后的析构（停引擎写挂起状态）不会卡在网络上
    }

    // 20261006 ZJH 方案：两个位置工位（相机 CamA / CamB，或共用 CamS），流程 = [慢节点…] + 目标 + 对象
    void makeSolution(bool bShareCamera, int nSlowNodes, bool bOnlineStatus) {
        solution = Solution::makeEmpty(QStringLiteral("P1-4D"));
        for (int k = 0; k < 2; ++k) {
            QJsonArray nodes;
            // 20261006 ZJH 位置 1 前面串几个慢节点（每个 1000 ms，停止请求一来就退）
            if (k == 0) {
                for (int i = 0; i < nSlowNodes; ++i) nodes << slowNode(QStringLiteral("慢%1").arg(i + 1), 1000);
            }
            nodes << calcNode(QStringLiteral("目标"), arrTarget[static_cast<std::size_t>(k)]);
            nodes << calcNode(QStringLiteral("对象"), arrObject[static_cast<std::size_t>(k)]);
            const QString strCam = bShareCamera ? QStringLiteral("CamS") : (k == 0 ? QStringLiteral("CamA") : QStringLiteral("CamB"));
            solution.stations.push_back(posStation(k == 0 ? QStringLiteral("位置1") : QStringLiteral("位置2"), strCam, nodes));
        }
        solution.comm = commOf(plc.port());
        solution.align = alignConfigOf(bOnlineStatus).toJson();
    }
    // 20261006 ZJH 运行数据：3 个品种、品种 0 写真值标定（在接线装配之前写完并析构：一个目录只该有一个读写方）
    void seedStore() {
        const AlignConfig cfg = alignConfigOf(false);
        const AlignWorkstationConfig& ws = cfg.vecWorkstations.front();
        AlignDataStore store(AlignDataStore::dirFor(dir.path(), ws.strName), ws.storeShape());
        QString strErr;
        REQUIRE_MESSAGE(store.load(&strErr), strErr.toStdString());
        REQUIRE_MESSAGE(store.ensureProductCount(ws.productCount(cfg.system), &strErr), strErr.toStdString());
        AlignCalibRecord rec = AlignCalibRecord::makeDefault(ws.storeShape());
        for (int k = 0; k < 2; ++k) rec.vecSlots[k].info = sim.trueCalib(k, Axis3());
        REQUIRE_MESSAGE(store.saveCalib(0, rec, &strErr), strErr.toStdString());
    }
    // 20261006 ZJH 装配 + 起（与 main 的 assembleAndStart 同序：装配器 → 对位接线 → startAll → 对位引擎）
    void assembleAndStart() {
        QString strErr;
        REQUIRE_MESSAGE(assembler.build(solution, camTemplate, &strErr), strErr.toStdString());
        REQUIRE_MESSAGE(alignAsm.build(solution, assembler, &strErr), strErr.toStdString());
        REQUIRE_MESSAGE(assembler.startAll(&strErr), strErr.toStdString());
        REQUIRE_MESSAGE(alignAsm.start(&strErr), strErr.toStdString());
    }
};

// 20261006 ZJH 引擎直连假端口的参考跑法：同一组 Mark、同一份真值标定 → FTGT / FOBJ / FACO 的回复
struct RefRun {
    std::int32_t nTgtR = 99;
    std::int32_t nObjR = 99;
    std::int32_t nFacoR = 99;
    std::vector<std::int32_t> vecMove;
};
RefRun referenceRun(VirtualXydPlatform& sim, const std::array<MarkPx, 2>& arrTarget, const std::array<MarkPx, 2>& arrObject) {
    AlignEngineRig rig;   // 20261006 ZJH 缺省就是 WS0、N=2、B=100、指数 3/3、3 个品种
    REQUIRE(rig.prepareStore());
    AlignCalibRecord rec = AlignCalibRecord::makeDefault(rig.ws.storeShape());
    for (int k = 0; k < 2; ++k) rec.vecSlots[k].info = sim.trueCalib(k, Axis3());
    QString e;
    REQUIRE(rig.store->saveCalib(0, rec, &e));
    // 20261006 ZJH 假端口按（位置, 侧别）给固定 Mark（节点 "T" 是目标）
    rig.port.setComputeFn([arrTarget, arrObject](const PosRequest& req) {
        PosResult r;
        const MarkPx& m = (req.strMarkNode == QStringLiteral("T")) ? arrTarget[static_cast<std::size_t>(req.nPosition)]
                                                                   : arrObject[static_cast<std::size_t>(req.nPosition)];
        r.bOk = true;
        r.dX = m.dX;
        r.dY = m.dY;
        r.dAngleDeg = m.dAngle;
        r.nCandidate = req.nCandStart;
        return r;
    });
    QString strErr;
    REQUIRE_MESSAGE(rig.start(&strErr), strErr.toStdString());
    RefRun ref;
    ref.nTgtR = rig.runCommand(20, {5}).nR;
    ref.nObjR = rig.runCommand(25, {5}).nR;
    const quartz::test::PlcReply r = rig.runCommand(30, {1});
    ref.nFacoR = r.nR;
    ref.vecMove = r.vecMovePos;
    rig.engine->stop(true);
    return ref;
}

}  // namespace

// ============================================================================
// 20261006 ZJH 端到端
// ============================================================================

TEST_CASE("S-CMD-01 S-RT-03 P1-4D 端到端：FTGT → FOBJ → FACO 经真装配器、位置工位、PcLinkBv 通道一轮走通，回复与引擎直连逐值相同，照 O 走就对准") {
    E2E w;
    const RefRun ref = referenceRun(w.sim, w.arrTarget, w.arrObject);   // 20261006 ZJH 参考值
    REQUIRE(ref.nTgtR == 0);
    REQUIRE(ref.nObjR == 0);
    REQUIRE(ref.nFacoR == 0);
    REQUIRE(ref.vecMove.size() == 3);
    w.makeSolution(false, 0, false);
    w.seedStore();
    w.assembleAndStart();
    REQUIRE(w.alignAsm.isActive());
    CHECK(w.alignAsm.isRunning());
    CHECK(w.alignAsm.usesStation(QStringLiteral("位置1")));
    CHECK(w.alignAsm.usesStation(QStringLiteral("位置2")));
    CHECK_FALSE(w.alignAsm.usesStation(QStringLiteral("别的工位")));
    const quint64 nRunsBefore = w.assembler.runner(QStringLiteral("位置1"))->stats().nRuns;   // 20261006 ZJH 位置1 跑过几轮
    // 20261006 ZJH ① FTGT（全部位置）
    const PlcSeen tgt = plcCommand(w.plc, 20, {5});
    REQUIRE(tgt.bReplied);
    INFO("FTGT err: ", w.alignAsm.engine(QString::fromLatin1(kWs))->status().strLastError.toStdString());
    CHECK(tgt.nCode == 20);
    CHECK(tgt.nR == ref.nTgtR);
    // 20261006 ZJH ② FOBJ
    const PlcSeen obj = plcCommand(w.plc, 25, {5});
    REQUIRE(obj.bReplied);
    CHECK(obj.nCode == 25);
    CHECK(obj.nR == ref.nObjR);
    // 20261006 ZJH ③ FACO（补偿号 1）：MOVE_POS 与引擎直连逐值相同
    const PlcSeen faco = plcCommand(w.plc, 30, {1});
    REQUIRE(faco.bReplied);
    CHECK(faco.nCode == 30);
    CHECK(faco.nR == ref.nFacoR);
    CHECK(faco.vecMove == ref.vecMove);
    // 20261006 ZJH 照 O 走过去：真值残差 <0.002 mm / 0.002°（证明回给 PLC 的量本身是对的，不只是两边一样）
    REQUIRE(faco.vecMove.size() == 3);
    LockedBvIo ioDummy;   // 20261006 ZJH 虚拟平台走位只是改它自己的轴位，寄存器写进一个没人看的内存 PLC
    w.sim.moveRelative(ioDummy, Axis3{faco.vecMove[0] / 1000.0, faco.vecMove[1] / 1000.0, faco.vecMove[2] / 1000.0});
    const Pose res = w.sim.trueResidual();
    CHECK(std::fabs(res.dX) < 0.002);
    CHECK(std::fabs(res.dY) < 0.002);
    CHECK(std::fabs(res.dDeg) < 0.002);
    // 20261006 ZJH 帧确实是按请求拍的：每条拍照指令位置1 跑一轮（FTGT、FOBJ 各一轮），记录照常发布（运行画面 / 统计不少）
    CHECK(w.assembler.runner(QStringLiteral("位置1"))->stats().nRuns >= nRunsBefore + 2);
    CHECK(w.alignAsm.port().requestCount() >= 4);   // 20261006 ZJH 两条拍照指令 × 两个位置工位
    const AlignEngineStatus st = w.alignAsm.engine(QString::fromLatin1(kWs))->status();
    CHECK(st.bTargetSucceed);
    REQUIRE(st.vecTarget.size() == 2);
    CHECK(st.vecTarget[0].dX == doctest::Approx(w.arrTarget[0].dX).epsilon(1e-12));   // 20261006 ZJH 结果槽 = 计算节点给的像素
    CHECK(st.vecTarget[1].dY == doctest::Approx(w.arrTarget[1].dY).epsilon(1e-12));
    w.alignAsm.stop();
    w.assembler.stopAll();
}

TEST_CASE("P2-2c S-REG-12 端到端（单字 RegiterType=0）：FTGT → FOBJ → FACO 经真装配器、位置工位、PcLinkBv 通道走通——读块 `.H 0006`、清触发 `.H 0001`、"
          "回复码 6 / 7 / 13、R = 1，MOVE_POS 在 B+26 且与双字直连逐值相同") {
    E2E w;
    const RefRun ref = referenceRun(w.sim, w.arrTarget, w.arrObject);   // 20261006 ZJH 双字直连的参考值（数据区两种模式同为 32 位）
    REQUIRE(ref.nFacoR == 0);
    REQUIRE(ref.vecMove.size() == 3);
    w.makeSolution(false, 0, false);
    AlignConfig cfg = alignConfigOf(false);                              // 20261006 ZJH 同一份结构配置，改成单字
    cfg.vecWorkstations[0].comm.eRegMode = BvRegMode::SingleWord;
    w.solution.align = cfg.toJson();
    w.seedStore();
    w.assembleAndStart();
    REQUIRE(w.alignAsm.isActive());
    // 20261006 ZJH PLC 一侧按单字表：清 B+20..B+24 → 写 [1, 码, P1..P4]；等 B+20 = 1，读 B+21 码、B+22 R、B+26 三个 32 位
    const auto fnCommand = [&](int nCode, std::array<int, 4> anP) {
        w.plc.poke(kB + 20, {0, 0, 0, 0, 0});                                                  // 20261006 ZJH 清视觉触发与结果
        w.plc.poke(kB, {1, static_cast<quint16>(nCode), static_cast<quint16>(anP[0]), static_cast<quint16>(anP[1]),
                        static_cast<quint16>(anP[2]), static_cast<quint16>(anP[3])});         // 20261006 ZJH 指令块 6 个字
        PlcSeen s;                                                                             // 20261006 ZJH 看到的回复
        s.bReplied = waitFor([&] { return w.plc.peek(kB + 20, 1).value(0) == 1; }, 8000);      // 20261006 ZJH 等视觉触发
        const QVector<quint16> res = w.plc.peek(kB + 21, 2);                                   // 20261006 ZJH 码、R（各 1 个字）
        s.nCode = static_cast<std::int16_t>(res.value(0));
        s.nR = static_cast<std::int16_t>(res.value(1));
        s.vecMove = peekDwords(w.plc, kB + 26, 3);                                            // 20261006 ZJH MOVE_POS（32 位）
        return s;
    };
    const PlcSeen tgt = fnCommand(6, {5, 0, 0, 0});                      // 20261006 ZJH FTGT 单字码 6
    REQUIRE(tgt.bReplied);
    INFO("err: ", w.alignAsm.engine(QString::fromLatin1(kWs))->status().strLastError.toStdString());
    CHECK(tgt.nCode == 6);
    CHECK(tgt.nR == 1);
    const PlcSeen obj = fnCommand(7, {5, 0, 0, 0});                      // 20261006 ZJH FOBJ 单字码 7
    REQUIRE(obj.bReplied);
    CHECK(obj.nCode == 7);
    CHECK(obj.nR == 1);
    const PlcSeen faco = fnCommand(13, {1, 0, 0, 0});                    // 20261006 ZJH FACO 单字码 13
    REQUIRE(faco.bReplied);
    CHECK(faco.nCode == 13);
    CHECK(faco.nR == 1);
    CHECK(faco.vecMove == ref.vecMove);                                  // 20261006 ZJH 与双字直连逐值相同
    // 20261006 ZJH 线上帧：读块 6 个字、清触发 1 个字、读轴 B+6、偏差 B+26 六个字、结果 B+21 两个字、触发 B+20 一个字
    const QList<QByteArray> vecReq = w.plc.requestLog();
    const auto fnHas = [&](const char* szFrame) { return vecReq.contains(QByteArray(szFrame)); };
    CHECK(fnHas("RDS DM00100.H 0006\r"));
    CHECK(fnHas("WRS DM00100.H 0001 0000\r"));
    CHECK(fnHas("RDS DM00106.H 0006\r"));
    CHECK(fnHas("WRS DM00121.H 0002 000D 0001\r"));
    CHECK(fnHas("WRS DM00120.H 0001 0001\r"));
    bool bMove = false;   // 20261006 ZJH 有没有 B+26 六个字的偏差帧
    for (const QByteArray& r : vecReq) {
        if (r.startsWith("WRS DM00126.H 0006 ")) bMove = true;
        CHECK_FALSE(r.startsWith("WRS DM00150"));                       // 20261006 ZJH 双字地址一帧都不写
        CHECK_FALSE(r.startsWith("RDS DM00100.H 0014"));
    }
    CHECK(bMove);
    w.alignAsm.stop();
    w.assembler.stopAll();
}

TEST_CASE("S-RT-09 S-RT-03 P1-4D 位置端口：两个位置工位共用一台相机，戳一次、两站拿同一帧；坐标、图像尺寸、帧时刻都对") {
    E2E w;
    w.makeSolution(true, 0, false);
    w.seedStore();
    QString strErr;
    REQUIRE_MESSAGE(w.assembler.build(w.solution, w.camTemplate, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(w.alignAsm.build(w.solution, w.assembler, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(w.assembler.startAll(&strErr), strErr.toStdString());
    // 20261006 ZJH 引擎不起：直接拿端口当引擎用（端口只认接口方法，用例线程扮引擎线程）
    auto* pSim = dynamic_cast<quartz::vision::SimCamera*>(w.assembler.camera(QStringLiteral("CamS")));
    REQUIRE(pSim);
    AssemblerPositionPort& port = w.alignAsm.port();
    CHECK(port.isOpen());
    CHECK(port.isReady(QStringLiteral("位置1"), g_bNoStop, &strErr));
    for (int nRound = 0; nRound < 3; ++nRound) {
        QVector<PosRequest> vecReq;
        for (int k = 0; k < 2; ++k) {
            PosRequest req;
            req.nPosition = k;
            req.strStation = (k == 0) ? QStringLiteral("位置1") : QStringLiteral("位置2");
            req.strMarkNode = (nRound % 2 == 0) ? QStringLiteral("目标") : QStringLiteral("对象");
            vecReq << req;
        }
        const quint64 nProduced = pSim->framesProduced();   // 20261006 ZJH 触发前相机出过的帧数
        const qint64 nBeforeUs = quartz::foundation::nowUs();
        QVector<PosResult> vecRes;
        const std::atomic<bool> bStop{false};
        REQUIRE_MESSAGE(port.snapAndSearch(vecReq, &vecRes, bStop, 1000, &strErr), strErr.toStdString());
        REQUIRE(vecRes.size() == 2);
        for (int k = 0; k < 2; ++k) {
            const PosResult& r = vecRes[k];
            const MarkPx& m = (nRound % 2 == 0) ? w.arrTarget[static_cast<std::size_t>(k)] : w.arrObject[static_cast<std::size_t>(k)];
            CHECK(r.nPosition == k);
            CHECK(r.eSnap == PosSnapStatus::Ok);
            CHECK(r.bOk);
            CHECK(r.dX == doctest::Approx(m.dX).epsilon(1e-12));
            CHECK(r.dY == doctest::Approx(m.dY).epsilon(1e-12));
            CHECK(r.dAngleDeg == doctest::Approx(m.dAngle).epsilon(1e-12));
            CHECK(r.nImageWidth == 64);    // 20261006 ZJH 从回复里留着的帧上读的
            CHECK(r.nImageHeight == 48);
            CHECK(r.nFrameTsUs >= nBeforeUs);   // 20261006 ZJH 请求之后到达的帧（S-RT-03）
            CHECK(r.nCandidate == 0);
        }
        CHECK(vecRes[0].nFrameTsUs == vecRes[1].nFrameTsUs);   // 20261006 ZJH 同一帧（S-RT-09）
        CHECK(pSim->framesProduced() == nProduced + 1);         // 20261006 ZJH 相机只出了一帧
    }
    int nW = 0;
    int nH = 0;
    CHECK(port.imageSize(QStringLiteral("位置2"), &nW, &nH, g_bNoStop, &strErr));   // 20261006 ZJH 最近一帧的尺寸（FCNT 的图像中心用）
    CHECK(nW == 64);
    CHECK(nH == 48);
    w.assembler.stopAll();
    CHECK_FALSE(port.isOpen());   // 20261006 ZJH stopAll 的拆工位钩子关了门
    // 20261006 ZJH 评审 F8：重装改了相机宽高（结构参数，相机整批重建）——图像尺寸缓存必须作废，不能再报旧的 64×48
    w.camTemplate.nWidth = 80;    // 20261006 ZJH 新宽
    w.camTemplate.nHeight = 60;   // 20261006 ZJH 新高
    REQUIRE_MESSAGE(w.assembler.build(w.solution, w.camTemplate, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(w.alignAsm.build(w.solution, w.assembler, &strErr), strErr.toStdString());
    nW = 0;
    nH = 0;
    const bool bSize = port.imageSize(QStringLiteral("位置2"), &nW, &nH, g_bNoStop, &strErr);   // 20261006 ZJH 还没拍过：只能问相机（模拟相机可能答不出）
    CHECK_FALSE((nW == 64 && nH == 48));   // 20261006 ZJH 绝不能是旧尺寸
    // 20261006 ZJH 答得出就必须是新尺寸
    if (bSize) {
        CHECK(nW == 80);
        CHECK(nH == 60);
    }
}

TEST_CASE("S-RT-02 P1-4D 重装期间请求被中止并回失败：FTGT 在途时重装工位，PLC 收到失败回复、远早于慢流程跑完；结构配置没变则沿用原引擎，重装后照常成功") {
    E2E w;
    w.makeSolution(false, 3, false);   // 20261006 ZJH 位置1 前面三个 1000 ms 的慢节点：自然跑完要 3 s
    w.seedStore();
    w.assembleAndStart();
    AlignEngine* pEngineBefore = w.alignAsm.engine(QString::fromLatin1(kWs));
    REQUIRE(pEngineBefore);
    const quint64 nReqBefore = w.alignAsm.port().requestCount();
    plcSend(w.plc, 20, {5});   // 20261006 ZJH FTGT（不等）
    // 20261006 ZJH 等两个位置都上了膛，再给慢流程一点时间跑起来
    REQUIRE(waitFor([&] { return w.alignAsm.port().requestCount() >= nReqBefore + 2; }, 3000));
    QThread::msleep(200);
    CHECK_FALSE(peekDwords(w.plc, kB + 50, 1)[0] == 1);   // 20261006 ZJH 还没回复（慢流程还在跑）
    QElapsedTimer t;
    t.start();
    w.assembler.stopAll();   // 20261006 ZJH 编辑器自动重装的第一步（钩子：关端口 → 等引擎回完失败 → 停引擎）
    const qint64 nStopMs = t.elapsed();
    // 20261006 ZJH PLC 已经收到回复：FTGT、失败（双字 −1）
    const PlcSeen seen = plcWait(w.plc, 100);
    REQUIRE(seen.bReplied);
    CHECK(seen.nCode == 20);
    CHECK(seen.nR == -1);
    CHECK(nStopMs < 2000);   // 20261006 ZJH 中止生效：不用等 3 s 的慢流程
    CHECK(w.alignAsm.port().abortedCount() >= 1);
    CHECK_FALSE(w.alignAsm.isRunning());
    CHECK_FALSE(w.alignAsm.port().isOpen());
    const AlignEngineStatus st = pEngineBefore->status();
    CHECK(st.eLastError == AlignErrCode::CameraGrabFailed);   // 20261006 ZJH 3003：拍照被中止（不是停机 9100）
    // 20261006 ZJH 重装：流程改了（去掉慢节点），对位结构配置没变 → 同一个引擎对象
    w.makeSolution(false, 0, false);
    w.assembleAndStart();
    CHECK(w.alignAsm.engine(QString::fromLatin1(kWs)) == pEngineBefore);
    const PlcSeen again = plcCommand(w.plc, 20, {5});
    REQUIRE(again.bReplied);
    CHECK(again.nCode == 20);
    CHECK(again.nR == 0);
    w.alignAsm.stop();
    w.assembler.stopAll();
}

TEST_CASE("S-HSK-08 S-RT-02 P1-4D 停止顺序：引擎先停、通道后停——「停止」与「重装」两条路都把挂起状态 2 写进 PLC，「退出」写 3") {
    E2E w;
    w.makeSolution(false, 0, true);   // 20261006 ZJH 视觉在线状态选项开：心跳写 B+48=1、挂起 2、退出 3
    w.seedStore();
    w.assembleAndStart();
    REQUIRE(waitFor([&] { return peekDwords(w.plc, kB + 48, 1)[0] == 1; }, 5000));   // 20261006 ZJH 心跳到了
    // 20261006 ZJH ① 运行控制的「停止」：alignAsm.stop() → stopAll
    pokeDwords(w.plc, kB + 48, {0});
    w.alignAsm.stop();
    w.assembler.stopAll();
    CHECK(peekDwords(w.plc, kB + 48, 1)[0] == 2);   // 20261006 ZJH 挂起写出去了：那一刻通道还在
    // 20261006 ZJH 运行控制的「启动」不重装：startAll → alignAsm.start 重新开位置端口，拍照照常
    QString strErr;
    REQUIRE_MESSAGE(w.assembler.startAll(&strErr), strErr.toStdString());
    REQUIRE_MESSAGE(w.alignAsm.start(&strErr), strErr.toStdString());
    CHECK(w.alignAsm.port().isOpen());
    const PlcSeen tgt = plcCommand(w.plc, 20, {5});
    REQUIRE(tgt.bReplied);
    CHECK(tgt.nR == 0);
    // 20261006 ZJH ② 重装路径只调 stopAll：钩子停引擎，同样先于通道
    REQUIRE(waitFor([&] { return peekDwords(w.plc, kB + 48, 1)[0] == 1; }, 5000));
    pokeDwords(w.plc, kB + 48, {0});
    w.assembler.stopAll();
    CHECK_FALSE(w.alignAsm.isRunning());
    CHECK(peekDwords(w.plc, kB + 48, 1)[0] == 2);
    const QList<QByteArray> lstReq = w.plc.requestLog();   // 20261006 ZJH 最后一笔请求就是写挂起状态（之后通道停了，再没有报文）
    REQUIRE_FALSE(lstReq.isEmpty());
    CHECK(lstReq.last().startsWith("WRS DM00148.H 0002 0002 0000"));
    // 20261006 ZJH ③ 退出：stop(true) 写 3
    w.assembleAndStart();
    REQUIRE(waitFor([&] { return peekDwords(w.plc, kB + 48, 1)[0] == 1; }, 5000));
    pokeDwords(w.plc, kB + 48, {0});
    w.alignAsm.stop(true);
    w.assembler.stopAll();
    CHECK(peekDwords(w.plc, kB + 48, 1)[0] == 3);
}

// ============================================================================
// 20261006 ZJH 位置端口的闸门、停止、预览、切曝光
// ============================================================================

TEST_CASE("S-RT-02 P1-4D 位置端口：门关着立即中止；停止标志 ≤50 ms 一片地打断慢流程；预览占着相机报没在采集；临时参数节点不支持时拒") {
    E2E w;
    w.makeSolution(false, 3, false);
    w.seedStore();
    QString strErr;
    REQUIRE_MESSAGE(w.assembler.build(w.solution, w.camTemplate, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(w.alignAsm.build(w.solution, w.assembler, &strErr), strErr.toStdString());
    AssemblerPositionPort& port = w.alignAsm.port();
    PosRequest req1;   // 20261006 ZJH 位置1（慢）
    req1.nPosition = 0;
    req1.strStation = QStringLiteral("位置1");
    req1.strMarkNode = QStringLiteral("目标");
    QVector<PosResult> vecRes;
    std::atomic<bool> bStop{false};
    // 20261006 ZJH 工位没起：没在采集（3000）
    CHECK_FALSE(port.isReady(QStringLiteral("位置1"), g_bNoStop, &strErr));
    CHECK_FALSE(port.snapAndSearch({req1}, &vecRes, bStop, 1000, &strErr));
    REQUIRE(vecRes.size() == 1);
    CHECK(vecRes[0].eSnap == PosSnapStatus::NotReady);
    REQUIRE_MESSAGE(w.assembler.startAll(&strErr), strErr.toStdString());
    // 20261006 ZJH ① 停止标志：另一条线程 300 ms 后置位，慢流程（3 s）应在 ≤50 ms 一片里被打断。
    // 20261006 ZJH 评审 F6（满载偶发）：量「置停时刻 → snapAndSearch 返回」这一段（置停线程自己记下置位时刻），不量含线程起步与
    // msleep 超睡的总墙钟；总时长只宽松地证明没等满慢流程的 3 s
    {
        std::atomic<qint64> nStopAtUs{0};   // 20261006 ZJH 置停那一刻（单调时钟）
        std::unique_ptr<QThread> pStopper(QThread::create([&bStop, &nStopAtUs] {
            QThread::msleep(300);                          // 20261006 ZJH 让慢流程先跑起来
            nStopAtUs.store(quartz::foundation::nowUs());  // 20261006 ZJH 先记时刻再置位：量出来的只会偏大，不会偏小
            bStop.store(true);                             // 20261006 ZJH 置停
        }));
        pStopper->start();
        QElapsedTimer t;
        t.start();
        CHECK_FALSE(port.snapAndSearch({req1}, &vecRes, bStop, 1000, &strErr));
        const qint64 nReturnUs = quartz::foundation::nowUs();   // 20261006 ZJH 返回时刻
        const qint64 nTotalMs = t.elapsed();                    // 20261006 ZJH 总墙钟
        REQUIRE(pStopper->wait(5000));
        REQUIRE(vecRes.size() == 1);
        CHECK(vecRes[0].eSnap == PosSnapStatus::Aborted);
        REQUIRE(nStopAtUs.load() > 0);
        CHECK((nReturnUs - nStopAtUs.load()) / 1000 < 250);   // 20261006 ZJH 一片 50 ms 加满载余量
        CHECK(nTotalMs < 3000);                                // 20261006 ZJH 没等满慢流程
        bStop.store(false);
    }
    // 20261006 ZJH 被打断的那一轮在工位上收尾后，同一个工位能再上膛（不卡在等帧位上）
    PosRequest req2 = req1;   // 20261006 ZJH 位置2（快）
    req2.nPosition = 1;
    req2.strStation = QStringLiteral("位置2");
    REQUIRE(waitFor([&] { QVector<PosResult> v; return port.snapAndSearch({req2}, &v, bStop, 1000, nullptr); }, 3000));
    // 20261006 ZJH ② 要走候补模板而计算节点没有 candStart / candEnd：端口拒（不静默只用模板 0）
    PosRequest reqCand = req2;
    reqCand.nCandStart = 0;
    reqCand.nCandEnd = 2;
    CHECK_FALSE(port.snapAndSearch({reqCand}, &vecRes, bStop, 1000, &strErr));
    REQUIRE(vecRes.size() == 1);
    CHECK(vecRes[0].eSnap == PosSnapStatus::Rejected);
    CHECK(vecRes[0].strErr.contains(QStringLiteral("candStart")));
    // 20261006 ZJH ③ 预览占着位置2 的相机：isReady 与采图都报没在采集
    REQUIRE_MESSAGE(w.assembler.beginPreview(QStringLiteral("CamB"), [](const quartz::abi::FramePtr&) {}, &strErr), strErr.toStdString());
    CHECK_FALSE(port.isReady(QStringLiteral("位置2"), g_bNoStop, &strErr));
    CHECK(strErr.contains(QStringLiteral("预览")));
    CHECK_FALSE(port.snapAndSearch({req2}, &vecRes, bStop, 1000, &strErr));
    REQUIRE(vecRes.size() == 1);
    CHECK(vecRes[0].eSnap == PosSnapStatus::NotReady);
    REQUIRE_MESSAGE(w.assembler.endPreview(QStringLiteral("CamB"), &strErr), strErr.toStdString());
    // 20261006 ZJH ④ 拆工位门：另一条线程正在等慢流程时 stopAll，读者 ≤ 一片看到「正在关」、自己收场，stopAll 不等 3 s
    {
        std::atomic<bool> bDone{false};
        QVector<PosResult> vecBg;
        const quint64 nReqBg = port.requestCount();   // 20261006 ZJH 读者上膛之前的请求数
        std::unique_ptr<QThread> pReader(QThread::create([&] {
            const std::atomic<bool> bNever{false};
            port.snapAndSearch({req1}, &vecBg, bNever, 1000, nullptr);
            bDone.store(true);
        }));
        pReader->start();
        REQUIRE(waitFor([&] { return port.requestCount() > nReqBg; }, 2000));   // 20261006 ZJH 读者已上膛（慢流程跑起来了）
        QThread::msleep(300);
        QElapsedTimer t;
        t.start();
        w.assembler.stopAll();
        CHECK(t.elapsed() < 2000);
        REQUIRE(pReader->wait(5000));
        CHECK(bDone.load());
        REQUIRE(vecBg.size() == 1);
        CHECK(vecBg[0].eSnap == PosSnapStatus::Aborted);
    }
    // 20261006 ZJH ⑤ 门关着：立即中止，不碰工位
    CHECK_FALSE(port.isOpen());
    QElapsedTimer t;
    t.start();
    CHECK_FALSE(port.snapAndSearch({req2}, &vecRes, bStop, 1000, &strErr));
    CHECK(t.elapsed() < 200);
    REQUIRE(vecRes.size() == 1);
    CHECK(vecRes[0].eSnap == PosSnapStatus::Aborted);
}

TEST_CASE("S-RT-05 P1-4D 切曝光：只写相机不进重连副本；第一次临时改记下基准，回到基准写回它；设备窗口在线改了基准跟着换；品种级参数换基准") {
    E2E w;
    w.makeSolution(false, 0, false);
    w.seedStore();
    QString strErr;
    REQUIRE_MESSAGE(w.assembler.build(w.solution, w.camTemplate, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(w.alignAsm.build(w.solution, w.assembler, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(w.assembler.startAll(&strErr), strErr.toStdString());
    REQUIRE_MESSAGE(w.assembler.setCameraFeature(QStringLiteral("CamA"), QStringLiteral("ExposureTime"), QStringLiteral("5000"), &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(w.assembler.setCameraFeature(QStringLiteral("CamA"), QStringLiteral("Gain"), QStringLiteral("1"), &strErr), strErr.toStdString());
    const auto fnFeat = [&](const char* szKey) {
        QVariant v;
        QString e;
        REQUIRE_MESSAGE(w.assembler.cameraFeature(QStringLiteral("CamA"), QString::fromLatin1(szKey), &v, &e), e.toStdString());
        return v.toDouble();
    };
    AssemblerPositionPort& port = w.alignAsm.port();
    PosExposure exp;
    exp.nPosition = 0;
    exp.strStation = QStringLiteral("位置1");
    exp.bShutter = true;
    exp.dShutterMs = 2.5;   // 20261006 ZJH BV 毫秒 → 相机 2500 µs
    exp.bGain = true;
    exp.dGain = 4.0;
    REQUIRE_MESSAGE(port.setExposure(exp, g_bNoStop, &strErr), strErr.toStdString());
    CHECK(fnFeat("ExposureTime") == doctest::Approx(2500.0));
    CHECK(fnFeat("Gain") == doctest::Approx(4.0));
    exp.bShutter = false;   // 20261006 ZJH 回到基准
    exp.bGain = false;
    REQUIRE_MESSAGE(port.setExposure(exp, g_bNoStop, &strErr), strErr.toStdString());
    CHECK(fnFeat("ExposureTime") == doctest::Approx(5000.0));
    CHECK(fnFeat("Gain") == doctest::Approx(1.0));
    // 20261006 ZJH 设备窗口在线改曝光（main 的 fnApplyLive 同时告诉对位接线）：之后「回到基准」回到 6000
    REQUIRE_MESSAGE(w.assembler.setCameraFeature(QStringLiteral("CamA"), QStringLiteral("ExposureTime"), QStringLiteral("6000"), &strErr), strErr.toStdString());
    w.alignAsm.noteCameraFeature(QStringLiteral("CamA"), QStringLiteral("ExposureTime"), QStringLiteral("6000"));
    exp.bShutter = true;
    exp.dShutterMs = 1.0;
    REQUIRE_MESSAGE(port.setExposure(exp, g_bNoStop, &strErr), strErr.toStdString());
    CHECK(fnFeat("ExposureTime") == doctest::Approx(1000.0));
    exp.bShutter = false;
    REQUIRE_MESSAGE(port.setExposure(exp, g_bNoStop, &strErr), strErr.toStdString());
    CHECK(fnFeat("ExposureTime") == doctest::Approx(6000.0));
    // 20261006 ZJH 品种级相机参数（S-CFG-13）：它就是新基准
    exp.bShutter = true;
    exp.dShutterMs = 3.0;
    exp.bBaseline = true;
    REQUIRE_MESSAGE(port.setExposure(exp, g_bNoStop, &strErr), strErr.toStdString());
    exp.bBaseline = false;
    exp.dShutterMs = 0.5;
    REQUIRE_MESSAGE(port.setExposure(exp, g_bNoStop, &strErr), strErr.toStdString());
    CHECK(fnFeat("ExposureTime") == doctest::Approx(500.0));
    exp.bShutter = false;
    REQUIRE_MESSAGE(port.setExposure(exp, g_bNoStop, &strErr), strErr.toStdString());
    CHECK(fnFeat("ExposureTime") == doctest::Approx(3000.0));
    // 20261006 ZJH 「只写相机、不进重连回放副本」由 TestSolutionAssemblerAlign 的 S-RT-05 用例在假插件相机上钉住
    //（模拟相机重连不重放参数，在这里验不出来）
    // 20261006 ZJH 相机读不出当前曝光（模拟相机从没设过曝光）：不切、如实返回假并说明，引擎只报警（3010）——读不到基准就切过去，之后回不来
    PosExposure expBad;
    expBad.nPosition = 1;
    expBad.strStation = QStringLiteral("位置2");   // 20261006 ZJH CamB 从没设过曝光：读不到基准
    expBad.bShutter = true;
    expBad.dShutterMs = 2.0;
    strErr.clear();
    CHECK_FALSE(port.setExposure(expBad, g_bNoStop, &strErr));
    CHECK_FALSE(strErr.isEmpty());
    w.assembler.stopAll();
}

// ============================================================================
// 20261006 ZJH 装配期点名报错与 PLC 适配器
// ============================================================================

TEST_CASE("S-CFG-17 R-019 D-056 R-018 对位装配：没有 align 段什么都不建；引用对不上、位置工位不是软触发、通道帧太小、引擎选项写错、"
          "位置工位的相机喂给非位置工位、运行数据读坏都在装配期点名失败；尺寸复核由引擎执行、不再告警（P2-2b）") {
    E2E w;
    QString strErr;
    // 20261006 ZJH ① 没有 align 段：成功、不活跃
    w.makeSolution(false, 0, false);
    Solution plain = w.solution;
    plain.align = QJsonObject();
    REQUIRE_MESSAGE(w.assembler.build(plain, w.camTemplate, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(w.alignAsm.build(plain, w.assembler, &strErr), strErr.toStdString());
    CHECK_FALSE(w.alignAsm.isActive());
    CHECK(w.alignAsm.start(&strErr));   // 20261006 ZJH 没有引擎：起也成功
    w.seedStore();
    // 20261006 ZJH ② 位置工位不存在（改名）
    {
        AlignConfig cfg = alignConfigOf(false);
        cfg.vecWorkstations[0].vecPositions[1].strStation = QStringLiteral("没有这个工位");
        Solution s = w.solution;
        s.align = cfg.toJson();
        REQUIRE_MESSAGE(w.assembler.build(s, w.camTemplate, &strErr), strErr.toStdString());
        strErr.clear();
        CHECK_FALSE(w.alignAsm.build(s, w.assembler, &strErr));
        CHECK(strErr.contains(QStringLiteral("没有这个工位")));
        CHECK_FALSE(w.alignAsm.isActive());
    }
    // 20261006 ZJH ③ 通道不在 comm 段
    {
        AlignConfig cfg = alignConfigOf(false);
        cfg.vecWorkstations[0].comm.strChannel = QStringLiteral("别的通道");
        Solution s = w.solution;
        s.align = cfg.toJson();
        REQUIRE_MESSAGE(w.assembler.build(s, w.camTemplate, &strErr), strErr.toStdString());
        strErr.clear();
        CHECK_FALSE(w.alignAsm.build(s, w.assembler, &strErr));
        CHECK(strErr.contains(QStringLiteral("别的通道")));
    }
    // 20261006 ZJH ④ 位置工位是连续触发
    {
        Solution s = w.solution;
        QJsonArray nodes;
        nodes << calcNode(QStringLiteral("目标"), w.arrTarget[1]) << calcNode(QStringLiteral("对象"), w.arrObject[1]);
        s.stations[1] = posStation(QStringLiteral("位置2"), QStringLiteral("CamB"), nodes, "Continuous");
        REQUIRE_MESSAGE(w.assembler.build(s, w.camTemplate, &strErr), strErr.toStdString());
        strErr.clear();
        CHECK_FALSE(w.alignAsm.build(s, w.assembler, &strErr));
        CHECK(strErr.contains(QStringLiteral("Continuous")));
        CHECK(strErr.contains(QStringLiteral("位置2")));
    }
    // 20261006 ZJH ⑤ 通道单帧上限装不下指令块（双字分体 7 个双字 = 14 字）
    {
        Solution s = w.solution;
        s.comm = commOf(w.plc.port(), 12);
        REQUIRE_MESSAGE(w.assembler.build(s, w.camTemplate, &strErr), strErr.toStdString());
        const quartz::comm::ICommChannel* pCh = w.assembler.commPool().channel(QString::fromLatin1(kChannel));   // 20261006 ZJH 这次装出来的通道
        REQUIRE(pCh != nullptr);
        REQUIRE(pCh->maxWordsPerRequest() == 12);
        strErr.clear();
        CHECK_FALSE(w.alignAsm.build(s, w.assembler, &strErr));
        CHECK(strErr.contains(QStringLiteral("12")));
        CHECK(strErr.contains(QStringLiteral("14")));
        // 20261006 ZJH 刚好装得下（14 字）：过，单包写上限钳到 14（BvLink 按它把长回复分包）
        s.comm = commOf(w.plc.port(), 14);
        REQUIRE_MESSAGE(w.assembler.build(s, w.camTemplate, &strErr), strErr.toStdString());
        CHECK_MESSAGE(w.alignAsm.build(s, w.assembler, &strErr), strErr.toStdString());
        CHECK(w.alignAsm.isActive());
    }
    // 20261006 ZJH ⑥ 引擎选项写错
    {
        AlignConfig cfg = alignConfigOf(false);
        QJsonObject eo;
        eo.insert(QStringLiteral("offsetIndexRule"), QStringLiteral("随便"));
        cfg.vecWorkstations[0].extra.insert(QStringLiteral("engineOptions"), eo);
        Solution s = w.solution;
        s.align = cfg.toJson();
        REQUIRE_MESSAGE(w.assembler.build(s, w.camTemplate, &strErr), strErr.toStdString());
        strErr.clear();
        CHECK_FALSE(w.alignAsm.build(s, w.assembler, &strErr));
        CHECK(strErr.contains(QStringLiteral("offsetIndexRule")));
        // 20261006 ZJH 写对了就过
        eo.insert(QStringLiteral("offsetIndexRule"), QStringLiteral("acceptAsZeroGroup"));
        eo.insert(QStringLiteral("alignAfterSearchUseOffsetIndex"), true);
        cfg.vecWorkstations[0].extra.insert(QStringLiteral("engineOptions"), eo);
        s.align = cfg.toJson();
        REQUIRE_MESSAGE(w.assembler.build(s, w.camTemplate, &strErr), strErr.toStdString());
        CHECK_MESSAGE(w.alignAsm.build(s, w.assembler, &strErr), strErr.toStdString());
        CHECK(w.alignAsm.isActive());
    }
    // 20261006 ZJH ⑧ 评审 F5（R-019 补）：位置工位「位置1」的相机 CamA 又喂给一个普通检测工位——它会被无头循环 / 件号源另外软触发，
    // 帧还会被引擎的请求当成定位图收下：装配期点名两个工位与相机
    {
        Solution s = w.solution;
        s.stations.push_back(posStation(QStringLiteral("检测"), QStringLiteral("CamA"), QJsonArray{slowNode(QStringLiteral("模板"), 0)}));
        REQUIRE_MESSAGE(w.assembler.build(s, w.camTemplate, &strErr), strErr.toStdString());
        strErr.clear();
        CHECK_FALSE(w.alignAsm.build(s, w.assembler, &strErr));
        CHECK(strErr.contains(QStringLiteral("检测")));
        CHECK(strErr.contains(QStringLiteral("CamA")));
        CHECK(strErr.contains(QStringLiteral("位置1")));
        CHECK_FALSE(w.alignAsm.isActive());
        // 20261006 ZJH 另一个位置工位共用相机（S-RT-09 一帧多站）照样允许
        Solution s2 = w.solution;
        QJsonArray nodes;
        nodes << calcNode(QStringLiteral("目标"), w.arrTarget[1]) << calcNode(QStringLiteral("对象"), w.arrObject[1]);
        s2.stations[1] = posStation(QStringLiteral("位置2"), QStringLiteral("CamA"), nodes);
        REQUIRE_MESSAGE(w.assembler.build(s2, w.camTemplate, &strErr), strErr.toStdString());
        CHECK_MESSAGE(w.alignAsm.build(s2, w.assembler, &strErr), strErr.toStdString());
    }
    // 20261006 ZJH ⑨ 评审 F5：CheckModeOnly（BV 装载品种时强制尺寸复核）。20261006 ZJH P2-2b：引擎已执行尺寸复核（S-IN-04），
    // 装配成功且不再告警「不执行」（原 P1 口径作废）
    {
        AlignConfig cfg = alignConfigOf(false);
        cfg.system.bCheckModeOnly = true;   // 20261006 ZJH 导入时键在即真（C-10）
        Solution s = w.solution;
        s.align = cfg.toJson();
        REQUIRE_MESSAGE(w.assembler.build(s, w.camTemplate, &strErr), strErr.toStdString());
        REQUIRE_MESSAGE(w.alignAsm.build(s, w.assembler, &strErr), strErr.toStdString());
        bool bWarned = false;   // 20261006 ZJH 告警里有没有点名尺寸复核
        for (const QString& strWarn : w.alignAsm.warnings()) {
            if (strWarn.contains(QStringLiteral("尺寸复核")) && strWarn.contains(QString::fromLatin1(kWs))) bWarned = true;
        }
        CHECK_FALSE(bWarned);   // 20261006 ZJH P2-2b：引擎执行复核，不再告警
        // 20261006 ZJH 没开同样不告警
        REQUIRE_MESSAGE(w.assembler.build(w.solution, w.camTemplate, &strErr), strErr.toStdString());
        REQUIRE_MESSAGE(w.alignAsm.build(w.solution, w.assembler, &strErr), strErr.toStdString());
        for (const QString& strWarn : w.alignAsm.warnings()) {
            CHECK_FALSE(strWarn.contains(QStringLiteral("尺寸复核")));
        }
    }
    // 20261006 ZJH ⑦ 运行数据读坏（S-CFG-17：不静默重建，原文件保留）
    {
        // 20261006 ZJH 先作废这一次装配（评审 F2 的 discard）：旧的一套全拆掉，下面的 build 不复用、按盘上文件重新加载
        w.alignAsm.discard();
        CHECK_FALSE(w.alignAsm.isActive());
        CHECK_FALSE(w.alignAsm.port().isOpen());
        const QString strProducts = AlignDataStore::dirFor(w.dir.path(), QString::fromLatin1(kWs)) + QStringLiteral("/products.json");
        {
            QFile f(strProducts);
            REQUIRE(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
            f.write("{ broken");
        }
        REQUIRE_MESSAGE(w.assembler.build(w.solution, w.camTemplate, &strErr), strErr.toStdString());
        strErr.clear();
        CHECK_FALSE(w.alignAsm.build(w.solution, w.assembler, &strErr));
        CHECK(strErr.contains(QString::fromLatin1(kWs)));
        QFile f(strProducts);
        REQUIRE(f.open(QIODevice::ReadOnly));
        CHECK(f.readAll() == QByteArray("{ broken"));   // 20261006 ZJH 原文件一字不动
    }
}

TEST_CASE("S-HSK-08 P1-4D 无头模式同样接线：对位工位起引擎、不替位置工位软触发、退出时引擎先停（写软件退出 3）、运行数据落在 --root 下") {
    REQUIRE(quartz::vision::HalconEngine::init(nullptr));
    const QString strExe = QCoreApplication::applicationDirPath() + QStringLiteral("/quartz.exe");
    REQUIRE(QFile::exists(strExe));
    QTemporaryDir root;   // 20261006 ZJH 子进程的 --root：临时目录，不碰 build/Debug 下的 recipes 与 logs
    REQUIRE(root.isValid());
    // 20261006 ZJH 只拷要用的两个算子插件
    REQUIRE(QDir().mkpath(root.path() + QStringLiteral("/plugins/tools")));
    for (const char* szDll : {"quartz_tool_template.dll", "quartz_tool_calc.dll"}) {
        REQUIRE(QFile::copy(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools/") + QLatin1String(szDll),
                            root.path() + QStringLiteral("/plugins/tools/") + QLatin1String(szDll)));
    }
    FakePlc plc(FakePlc::Dialect::PcLink, 1024);
    QString strErr;
    REQUIRE_MESSAGE(plc.listen(&strErr), strErr.toStdString());
    // 20261006 ZJH 方案：两个位置工位 + 一个普通检测工位（无头按帧率替它软触发、凑记录数）；视觉在线状态开
    Solution s = Solution::makeEmpty(QStringLiteral("对位无头"));
    for (int k = 0; k < 2; ++k) {
        QJsonArray nodes;
        nodes << calcNode(QStringLiteral("目标"), MarkPx{100.0, 200.0, 0.0}) << calcNode(QStringLiteral("对象"), MarkPx{110.0, 205.0, 0.5});
        s.stations.push_back(posStation(k == 0 ? QStringLiteral("位置1") : QStringLiteral("位置2"), k == 0 ? QStringLiteral("CamA") : QStringLiteral("CamB"), nodes));
    }
    s.stations.push_back(posStation(QStringLiteral("检测"), QStringLiteral("CamC"), QJsonArray{slowNode(QStringLiteral("模板"), 0)}));
    s.comm = commOf(plc.port());
    s.align = alignConfigOf(true).toJson();
    REQUIRE_MESSAGE(s.save(root.path() + QStringLiteral("/recipes/default.json"), &strErr), strErr.toStdString());
    QProcess proc;
    proc.setProgram(strExe);
    proc.setArguments({"--headless", "--frames", "20", "--fps", "20", "--width", "64", "--height", "48", "--root", root.path()});
    proc.start();
    REQUIRE(proc.waitForStarted(5000));
    REQUIRE(proc.waitForFinished(60000));
    const QString strOut = QString::fromUtf8(proc.readAllStandardOutput());
    INFO(strOut.toStdString());
    CHECK(proc.exitCode() == 0);
    CHECK(strOut.contains(QStringLiteral("align: workstations=WS0")));
    CHECK(strOut.contains(QStringLiteral("records=20 target=20")));
    CHECK(strOut.contains(QStringLiteral("station 位置1 runs=0 ")));   // 20261006 ZJH 位置工位只由对位引擎驱动：无头没替它触发
    CHECK(strOut.contains(QStringLiteral("station 位置2 runs=0 ")));
    CHECK(peekDwords(plc, kB + 48, 1)[0] == 3);   // 20261006 ZJH 退出时引擎先停、写「软件退出」：那一刻通道还在
    CHECK(QFile::exists(root.path() + QStringLiteral("/recipes/align/WS0/products.json")));   // 20261006 ZJH 引擎启动按品种数补齐、落在 --root 下
    plc.stop();
}

TEST_CASE("S-FRM-05 P1-4D PLC 适配器：没绑通道按链路不通、超过单帧上限不发记编码失败、真通道往返、PLC 拒绝记 PlcNak、超时记 Timeout") {
    REQUIRE(quartz::vision::HalconEngine::init(nullptr));
    FakePlc plc(FakePlc::Dialect::PcLink, 1024);
    QString strErr;
    REQUIRE_MESSAGE(plc.listen(&strErr), strErr.toStdString());
    BvChannelWordIo io(QStringLiteral("bv_test"));
    BvIoError eErr = BvIoError::None;
    QString strMsg;
    QVector<quint16> vecOut;
    // 20261006 ZJH ① 没绑：链路不通，原文点名通道
    CHECK_FALSE(io.readWords(100, 4, &vecOut, &eErr, &strMsg));
    CHECK(eErr == BvIoError::LinkDown);
    CHECK(strMsg.contains(QStringLiteral("bv_test")));
    CHECK(io.maxWords() == 0);
    // 20261006 ZJH ② 绑一条单帧 16 字的 BV 方言主站
    quartz::comm::MasterChannelOptions o;
    o.nRequestTimeoutMs = 300;
    o.strAddrPrefix = QStringLiteral("DM");
    o.bKeepLinkOnTimeout = true;
    quartz::comm::KeyencePcLinkBvOptions bvOpts;
    bvOpts.nMaxWordsPerRequest = 16;
    quartz::comm::MasterChannel ch(QStringLiteral("bv_test"),
                                   std::make_unique<quartz::comm::TcpClientTransport>(QStringLiteral("127.0.0.1"), plc.port(), 1000),
                                   std::make_unique<quartz::comm::KeyencePcLinkBv>(bvOpts), o);
    REQUIRE_MESSAGE(ch.start(&strErr), strErr.toStdString());
    io.bind(&ch);
    CHECK(io.maxWords() == 16);
    // 20261006 ZJH 往返：写进去读回来（FakePlc 自己维护寄存器，不是回声）
    REQUIRE(waitFor([&] { return io.writeWords(200, {1, 2, 3, 0xFFFF}, &eErr, &strMsg); }, 3000));
    CHECK(eErr == BvIoError::None);
    REQUIRE(io.readWords(200, 4, &vecOut, &eErr, &strMsg));
    CHECK(vecOut == QVector<quint16>{1, 2, 3, 0xFFFF});
    CHECK(plc.peek(200, 4) == QVector<quint16>{1, 2, 3, 0xFFFF});
    // 20261006 ZJH ③ 超过单帧上限：不发、编码失败
    const int nReqBefore = plc.requestCount();
    CHECK_FALSE(io.writeWords(200, QVector<quint16>(17, 7), &eErr, &strMsg));
    CHECK(eErr == BvIoError::Encode);
    CHECK_FALSE(io.readWords(200, 17, &vecOut, &eErr, &strMsg));
    CHECK(eErr == BvIoError::Encode);
    CHECK(plc.requestCount() == nReqBefore);   // 20261006 ZJH 一笔都没发
    // 20261006 ZJH ④ PLC 拒绝：下一笔回 E0
    plc.failNth(plc.requestCount() + 1, FakePlc::FailKind::Nak);
    CHECK_FALSE(io.readWords(200, 4, &vecOut, &eErr, &strMsg));
    CHECK(eErr == BvIoError::PlcNak);
    // 20261006 ZJH ⑤ 收下不回：超时（超时不断链，下一笔照常）
    plc.failNth(plc.requestCount() + 1, FakePlc::FailKind::Silent);
    CHECK_FALSE(io.readWordsOpenLinkOnReject(200, 4, &vecOut, &eErr, &strMsg));
    CHECK(eErr == BvIoError::Timeout);
    REQUIRE(waitFor([&] { return io.readWords(200, 4, &vecOut, &eErr, &strMsg); }, 3000));
    CHECK(eErr == BvIoError::None);
    io.reopenIfFaulted();   // 20261006 ZJH 只投递，不阻塞
    io.bind(nullptr);       // 20261006 ZJH 解绑：之后按链路不通
    CHECK_FALSE(io.writeWords(200, {1}, &eErr, &strMsg));
    CHECK(eErr == BvIoError::LinkDown);
    ch.stop();
    plc.stop();
}

// ============================================================================
// 20261006 ZJH P1-4 评审修正：辅助点、装配代次、停止与重装的时限
// ============================================================================

namespace {

// 20261006 ZJH 一个带辅助点的计算节点：value1..3 = x / y / 角度，value4..7 = aux0x / aux0y / aux1x / aux1y
QJsonObject calcNodeAux(const QString& strName, const MarkPx& m, const Vec2& vAux0, const Vec2& vAux1) {
    const QString strRules = QStringLiteral(R"js([{"name": "x", "expr": "%1"}, {"name": "y", "expr": "%2"}, {"name": "a", "expr": "%3"}, )js"
                                            R"js({"name": "a0x", "expr": "%4"}, {"name": "a0y", "expr": "%5"}, {"name": "a1x", "expr": "%6"}, {"name": "a1y", "expr": "%7"}])js")
                                 .arg(exprOf(m.dX), exprOf(m.dY), exprOf(m.dAngle), exprOf(vAux0.dX), exprOf(vAux0.dY), exprOf(vAux1.dX), exprOf(vAux1.dY));   // 20261006 ZJH 七条规则
    QJsonObject params;                                  // 20261006 ZJH 节点参数
    params.insert(QStringLiteral("rules"), strRules);    // 20261006 ZJH 规则表
    QJsonObject node;                                    // 20261006 ZJH 节点
    node.insert(QStringLiteral("name"), strName);        // 20261006 ZJH 名字
    node.insert(QStringLiteral("type"), QStringLiteral("Calc"));   // 20261006 ZJH 计算节点
    node.insert(QStringLiteral("params"), params);       // 20261006 ZJH 参数
    return node;                                         // 20261006 ZJH 返回
}

// 20261006 ZJH 主点 + 像素偏移（文本往返后，与计算节点算出的一字不差）
Vec2 auxOf(const MarkPx& m, double dDx, double dDy) {
    return Vec2{roundTrip(m.dX + dDx), roundTrip(m.dY + dDy)};   // 20261006 ZJH 返回辅助点
}

// 20261006 ZJH 2v2 方式 7 的辅助点布局（同 TestAlignEngineAlign 的 R-002 用例）：对象 aux0 / aux1 在主点正下方 20 / 40 px，目标在正上方 30 / 60 px
struct AuxSet {
    std::array<Vec2, 2> arrTar0{};   // 20261006 ZJH 目标 aux0（位置 0 / 1）
    std::array<Vec2, 2> arrTar1{};   // 20261006 ZJH 目标 aux1
    std::array<Vec2, 2> arrObj0{};   // 20261006 ZJH 对象 aux0
    std::array<Vec2, 2> arrObj1{};   // 20261006 ZJH 对象 aux1
};
AuxSet auxSetOf(const std::array<MarkPx, 2>& arrTarget, const std::array<MarkPx, 2>& arrObject) {
    AuxSet a;   // 20261006 ZJH 结果
    for (std::size_t k = 0; k < 2; ++k) {
        a.arrTar0[k] = auxOf(arrTarget[k], 0.0, -30.0);   // 20261006 ZJH 目标公共边点
        a.arrTar1[k] = auxOf(arrTarget[k], 0.0, -60.0);   // 20261006 ZJH 目标侧边点
        a.arrObj0[k] = auxOf(arrObject[k], 0.0, 20.0);    // 20261006 ZJH 对象公共边点
        a.arrObj1[k] = auxOf(arrObject[k], 0.0, 40.0);    // 20261006 ZJH 对象侧边点
    }
    return a;   // 20261006 ZJH 返回
}

// 20261006 ZJH 引擎直连假端口的参考跑法（带辅助点、指定 2v2 方式）：FACO 的 MOVE_POS
std::vector<std::int32_t> referenceRunAux(VirtualXydPlatform& sim, const std::array<MarkPx, 2>& arrTarget, const std::array<MarkPx, 2>& arrObject,
                                          const AuxSet& aux, Align2v2Mode eMode) {
    AlignEngineRig rig;   // 20261006 ZJH WS0、N=2、B=100、指数 3/3、3 个品种
    REQUIRE(rig.prepareStore());
    AlignCalibRecord rec = AlignCalibRecord::makeDefault(rig.ws.storeShape());   // 20261006 ZJH 真值标定
    for (int k = 0; k < 2; ++k) rec.vecSlots[k].info = sim.trueCalib(k, Axis3());
    QString e;
    REQUIRE(rig.store->saveCalib(0, rec, &e));
    REQUIRE(rig.editProduct(0, [eMode](AlignProduct& p) { p.solve.e2v2 = eMode; }));   // 20261006 ZJH 2v2 方式
    // 20261006 ZJH 假端口按（位置, 侧别）给固定 Mark 与辅助点（节点 "T" 是目标）
    rig.port.setComputeFn([arrTarget, arrObject, aux](const PosRequest& req) {
        PosResult r;
        const std::size_t k = static_cast<std::size_t>(req.nPosition);   // 20261006 ZJH 位置
        const bool bTarget = (req.strMarkNode == QStringLiteral("T"));   // 20261006 ZJH 侧别
        const MarkPx& m = bTarget ? arrTarget[k] : arrObject[k];          // 20261006 ZJH 主点
        const Vec2 a0 = bTarget ? aux.arrTar0[k] : aux.arrObj0[k];        // 20261006 ZJH aux0
        const Vec2 a1 = bTarget ? aux.arrTar1[k] : aux.arrObj1[k];        // 20261006 ZJH aux1
        r.bOk = true;
        r.dX = m.dX;
        r.dY = m.dY;
        r.dAngleDeg = m.dAngle;
        r.arrAux[0] = PosAux{a0.dX, a0.dY, 0.0};
        r.arrAux[1] = PosAux{a1.dX, a1.dY, 0.0};
        r.nCandidate = req.nCandStart;
        return r;
    });
    QString strErr;
    REQUIRE_MESSAGE(rig.start(&strErr), strErr.toStdString());
    REQUIRE(rig.runCommand(20, {5}).nR == 0);            // 20261006 ZJH FTGT
    REQUIRE(rig.runCommand(25, {5}).nR == 0);            // 20261006 ZJH FOBJ
    const quartz::test::PlcReply r = rig.runCommand(30, {1});   // 20261006 ZJH FACO
    INFO(rig.status().strLastError.toStdString());
    REQUIRE(r.nR == 0);
    rig.engine->stop(true);
    return r.vecMovePos;   // 20261006 ZJH 返回 MOVE_POS
}

// 20261006 ZJH 改运行数据里品种 0 的 2v2 方式（接线装配之前调：一个目录只该有一个读写方）
void setProductMode(const QString& strRoot, Align2v2Mode eMode) {
    const AlignConfig cfg = alignConfigOf(false);                  // 20261006 ZJH 形状
    const AlignWorkstationConfig& ws = cfg.vecWorkstations.front();
    AlignDataStore store(AlignDataStore::dirFor(strRoot, ws.strName), ws.storeShape());
    QString strErr;
    REQUIRE_MESSAGE(store.load(&strErr), strErr.toStdString());
    REQUIRE_MESSAGE(store.editProducts([eMode](AlignProductTable* pT, QString*) {
        pT->vecProducts[0].solve.e2v2 = eMode;   // 20261006 ZJH 改方式
        return true;
    }, &strErr), strErr.toStdString());
}

// 20261006 ZJH PLC 一侧（任意基址）：发指令不等
void plcSendAt(FakePlc& plc, int nBase, int nCode, std::array<int, 5> anP) {
    pokeDwords(plc, nBase + 50, {0, 0, 0, 0, 0});                                      // 20261006 ZJH 清视觉触发与结果
    pokeDwords(plc, nBase, {1, nCode, anP[0], anP[1], anP[2], anP[3], anP[4]});        // 20261006 ZJH 指令块
}
// 20261006 ZJH 等视觉触发、读回 R
bool plcWaitAt(const FakePlc& plc, int nBase, int nMaxMs, std::int32_t* pnR) {
    const bool bOk = waitFor([&] { return peekDwords(plc, nBase + 50, 1)[0] == 1; }, nMaxMs);   // 20261006 ZJH 等触发
    *pnR = peekDwords(plc, nBase + 54, 1)[0];                                                   // 20261006 ZJH R
    return bOk;
}

}  // namespace

TEST_CASE("R-002 S-SOL-01 评审 F1 端到端 2v2 方式 7：位置端口映射 aux0 / aux1，经真装配器的 FACO 与引擎直连逐值相同；"
          "定位节点不出 aux1 时装配期点名失败，运行期端口按 nAuxMask 拒") {
    E2E w;
    const AuxSet aux = auxSetOf(w.arrTarget, w.arrObject);   // 20261006 ZJH 辅助点
    const std::vector<std::int32_t> vecRef7 = referenceRunAux(w.sim, w.arrTarget, w.arrObject, aux, Align2v2Mode::AuxPosCenter);   // 20261006 ZJH 方式 7 参考值
    const std::vector<std::int32_t> vecRef0 = referenceRunAux(w.sim, w.arrTarget, w.arrObject, aux, Align2v2Mode::MainPosCenter);         // 20261006 ZJH 方式 0 参考值
    REQUIRE(vecRef7.size() == 3);
    REQUIRE(vecRef0.size() == 3);
    CHECK(vecRef7 != vecRef0);   // 20261006 ZJH 重构确实改变了偏差（否则下面的逐值相同证明不了什么）
    // 20261006 ZJH 方案：两个位置工位，目标 / 对象节点都出 aux0 / aux1（value4..7）
    w.solution = Solution::makeEmpty(QStringLiteral("P1-4 F1"));
    for (int k = 0; k < 2; ++k) {
        const std::size_t uk = static_cast<std::size_t>(k);   // 20261006 ZJH 下标
        QJsonArray nodes;                                     // 20261006 ZJH 流程节点
        nodes << calcNodeAux(QStringLiteral("目标"), w.arrTarget[uk], aux.arrTar0[uk], aux.arrTar1[uk]);
        nodes << calcNodeAux(QStringLiteral("对象"), w.arrObject[uk], aux.arrObj0[uk], aux.arrObj1[uk]);
        w.solution.stations.push_back(posStation(k == 0 ? QStringLiteral("位置1") : QStringLiteral("位置2"), k == 0 ? QStringLiteral("CamA") : QStringLiteral("CamB"), nodes));
    }
    w.solution.comm = commOf(w.plc.port());
    w.solution.align = alignConfigOf(false).toJson();
    w.seedStore();
    setProductMode(w.dir.path(), Align2v2Mode::AuxPosCenter);   // 20261006 ZJH 品种 0 用方式 7
    AlignPortOptions po = w.alignAsm.port().options();          // 20261006 ZJH 在 E2E 的键名（value1/2/3）上补辅助点
    po.keys.strAux0X = QStringLiteral("value4");
    po.keys.strAux0Y = QStringLiteral("value5");
    po.keys.strAux1X = QStringLiteral("value6");
    po.keys.strAux1Y = QStringLiteral("value7");
    w.alignAsm.setPortOptions(po);
    w.assembleAndStart();
    REQUIRE(plcCommand(w.plc, 20, {5}).nR == 0);   // 20261006 ZJH FTGT
    REQUIRE(plcCommand(w.plc, 25, {5}).nR == 0);   // 20261006 ZJH FOBJ
    const PlcSeen faco = plcCommand(w.plc, 30, {1});   // 20261006 ZJH FACO
    REQUIRE(faco.bReplied);
    INFO("FACO err: ", w.alignAsm.engine(QString::fromLatin1(kWs))->status().strLastError.toStdString());
    CHECK(faco.nR == 0);
    CHECK(faco.vecMove == vecRef7);   // 20261006 ZJH 生产端口带回了 aux1：重构与引擎直连逐值相同（原来 aux1 恒 (0,0)，不同）
    w.alignAsm.stop();
    w.assembler.stopAll();
    // 20261006 ZJH ② 装配期：节点不出 aux1（键名对不上节点类型的输出声明）——点名失败，不留到运行期静默算错。
    // 20261007 ZJH P2 收口 M3（D-058 订正）：只拒这个 BV 工位（build 照常返回真、别的工位不连坐），原因进告警
    QString strErr;
    po.keys.strAux1X = QStringLiteral("nope1x");
    w.alignAsm.setPortOptions(po);
    REQUIRE_MESSAGE(w.assembler.build(w.solution, w.camTemplate, &strErr), strErr.toStdString());
    strErr.clear();
    CHECK(w.alignAsm.build(w.solution, w.assembler, &strErr));
    strErr = w.alignAsm.rejectionOf(QString::fromLatin1(kWs));   // 20261007 ZJH 被拒的原因
    CHECK(strErr.contains(QStringLiteral("nope1x")));
    CHECK(strErr.contains(QStringLiteral("aux0..aux1")));   // 20261006 ZJH P2-2a 文案点名要哪些辅助点（评审 m3 起按位置的掩码 alignAuxMaskText）
    CHECK_FALSE(w.alignAsm.isActive());
    // 20261006 ZJH P2-2a 评审 m3（主会话裁定）：2v2 方式 3 的位姿直接读位置 2 的 aux0 / aux1（辅助边角）——节点不出 aux1 同样装配期点名拒绝，
    // 且只点位置 2（位置 1 的辅助点用不到，不要求）；原来不在口径里，按 (0,0) 像素静默算出无意义的角
    setProductMode(w.dir.path(), Align2v2Mode::MainPosP1AuxL2);
    REQUIRE_MESSAGE(w.assembler.build(w.solution, w.camTemplate, &strErr), strErr.toStdString());
    strErr.clear();
    CHECK(w.alignAsm.build(w.solution, w.assembler, &strErr));   // 20261007 ZJH P2 收口 M3：只拒这个工位
    strErr = w.alignAsm.rejectionOf(QString::fromLatin1(kWs));
    CHECK(strErr.contains(QStringLiteral("nope1x")));
    CHECK(strErr.contains(QStringLiteral("位置 2")));
    CHECK_FALSE(w.alignAsm.isActive());
    // 20261006 ZJH ③ 运行期：品种不用重构（装配过得去），但这一拍要辅助点（nAuxMask = aux0|aux1）而节点不出——端口拒（3003），不发请求
    setProductMode(w.dir.path(), Align2v2Mode::MainPosCenter);
    REQUIRE_MESSAGE(w.assembler.build(w.solution, w.camTemplate, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(w.alignAsm.build(w.solution, w.assembler, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(w.assembler.startAll(&strErr), strErr.toStdString());
    PosRequest req;   // 20261006 ZJH 一个要辅助点的请求
    req.nPosition = 0;
    req.strStation = QStringLiteral("位置1");
    req.strMarkNode = QStringLiteral("对象");
    req.nAuxMask = kAlignAuxMask0 | kAlignAuxMask1;   // 20261006 ZJH P2-2a 评审 m3：个数改掩码
    const quint64 nReqBefore = w.alignAsm.port().requestCount();   // 20261006 ZJH 发出过的请求数
    QVector<PosResult> vecRes;
    CHECK_FALSE(w.alignAsm.port().snapAndSearch({req}, &vecRes, g_bNoStop, 1000, &strErr));
    REQUIRE(vecRes.size() == 1);
    CHECK(vecRes[0].eSnap == PosSnapStatus::Rejected);
    CHECK(vecRes[0].strErr.contains(QStringLiteral("nope1x")));
    CHECK(w.alignAsm.port().requestCount() == nReqBefore);   // 20261006 ZJH 没发请求
    // 20261006 ZJH 不要辅助点的同一个请求照常
    req.nAuxMask = 0;
    CHECK_MESSAGE(w.alignAsm.port().snapAndSearch({req}, &vecRes, g_bNoStop, 1000, &strErr), strErr.toStdString());
    w.assembler.stopAll();
}

// ============================================================================
// 20261007 ZJH P2-4a：卡尺精定位工具（103 角定位）当位置工位的定位节点——辅助点 aux0 / aux1 真由节点给出
// ============================================================================

namespace {

// 20261007 ZJH 平滑纹理（格点伪随机值、6 像素一格、smoothstep 双线性插值），[−1, 1]
double fineTexture(double u, double v, quint32 nSeed) {
    const auto fnHash = [nSeed](int nX, int nY) {
        quint32 h = static_cast<quint32>(nX) * 73856093u ^ static_cast<quint32>(nY) * 19349663u ^ nSeed * 83492791u;   // 20261007 ZJH 混合
        h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;                                                                    // 20261007 ZJH 打散
        return static_cast<double>(h & 0xFFFFu) / 32767.5 - 1.0;                                                         // 20261007 ZJH 归一
    };
    const double gx = u / 6.0, gy = v / 6.0;                                                    // 20261007 ZJH 格坐标
    const int ix = static_cast<int>(std::floor(gx)), iy = static_cast<int>(std::floor(gy));     // 20261007 ZJH 左上格点
    double tx = gx - ix, ty = gy - iy;                                                          // 20261007 ZJH 格内位置
    tx = tx * tx * (3.0 - 2.0 * tx); ty = ty * ty * (3.0 - 2.0 * ty);                          // 20261007 ZJH smoothstep
    return (fnHash(ix, iy) * (1.0 - tx) + fnHash(ix + 1, iy) * tx) * (1.0 - ty) + (fnHash(ix, iy + 1) * (1.0 - tx) + fnHash(ix + 1, iy + 1) * tx) * ty;
}

// 20261007 ZJH 一件产品：亮矩形 [x0, x0+w) × [y0, y0+h)（像素对齐），内部离边 16 px 起是平滑纹理
struct FineProduct {
    int nX0, nY0, nW, nH;   // 20261007 ZJH 外框
    quint32 nSeed;          // 20261007 ZJH 纹理种子（目标、对象各用各的，模板互不认）
};

// 20261007 ZJH 640×480 的场景：背景 40、产品 200、纹理 150±80；写成 PNG（文件夹相机回放它）
QString writeFineScene(const QString& strDir, const std::vector<FineProduct>& vec) {
    constexpr int kW = 640, kH = 480;                                                           // 20261007 ZJH 图幅
    std::vector<unsigned char> buf(static_cast<std::size_t>(kW) * kH, 40);                     // 20261007 ZJH 背景
    for (const FineProduct& p : vec) {
        for (int y = p.nY0; y < p.nY0 + p.nH; ++y) {
            for (int x = p.nX0; x < p.nX0 + p.nW; ++x) {
                const bool bTex = x >= p.nX0 + 16 && x < p.nX0 + p.nW - 16 && y >= p.nY0 + 16 && y < p.nY0 + p.nH - 16;   // 20261007 ZJH 纹理区
                const double v = bTex ? 150.0 + 80.0 * fineTexture(x - p.nX0, y - p.nY0, p.nSeed) : 200.0;           // 20261007 ZJH 灰度
                buf[static_cast<std::size_t>(y) * kW + static_cast<std::size_t>(x)] = static_cast<unsigned char>(std::clamp(std::lround(v), 0L, 255L));
            }
        }
    }
    HalconCpp::HImage img;                                                                      // 20261007 ZJH 图
    img.GenImage1("byte", kW, kH, buf.data());                                                  // 20261007 ZJH 拷贝缓冲
    QDir().mkpath(strDir);                                                                      // 20261007 ZJH 回放目录
    const QString strPath = strDir + QStringLiteral("/frame.png");                              // 20261007 ZJH 唯一一张图
    img.WriteImage("png", 0, strPath.toUtf8().constData());                                     // 20261007 ZJH 写盘
    return strPath;                                                                             // 20261007 ZJH 交回
}

// 20261007 ZJH 一个 BV 粗定位节点：区域粗定位（训练框 = 产品外扩 4 px、参考点 = 左上角、只在 rcSearch 里搜）+ 工具类型 nToolType；
// 103 时两条找线 = 上边（左→右）与左边（下→上），由外向内暗→亮——角点 = 左上角，aux0 = 上边中点、aux1 = 左边中点
QJsonObject fineNode(const QString& strName, int nToolType, const QString& strRef, const FineProduct& p, const quartz::tools::bv::BvRect& rcSearch) {
    namespace bv = quartz::tools::bv;
    bv::BvRoughTemplate t;                                                                      // 20261007 ZJH 模板
    t.mode = bv::BvRoughMode::Region;                                                           // 20261007 ZJH 区域
    t.strRefImage = strRef;                                                                     // 20261007 ZJH 训练图 = 回放的那张
    t.patternRect = bv::BvRect{p.nX0 - 4.0, p.nY0 - 4.0, p.nW + 8.0, p.nH + 8.0};             // 20261007 ZJH 训练框
    t.bModelPointCustom = true;                                                                 // 20261007 ZJH 指定参考点
    t.dModelX = p.nX0; t.dModelY = p.nY0;                                                       // 20261007 ZJH 左上角
    t.dTrainAngleLow = -5.0; t.dTrainAngleHigh = 5.0;                                           // 20261007 ZJH 训练角
    t.bSearchFull = false; t.searchRect = rcSearch;                                             // 20261007 ZJH 只在自己那半边搜
    t.dAcceptScore = 0.6;                                                                       // 20261007 ZJH 相似度
    t.nToolType = nToolType;                                                                    // 20261007 ZJH 工具类型
    if (bv::isFineToolType(nToolType)) {
        bv::BvFineConfig f = bv::defaultFine(nToolType);                                        // 20261007 ZJH 缺省起
        // 20261007 ZJH 一条找线：起止、搜索 20、投影 5、对比度 20、不剔点、暗→亮
        auto fnLine = [](double x1, double y1, double x2, double y2) {
            bv::BvLineTool l;
            l.dStartX = x1; l.dStartY = y1; l.dEndX = x2; l.dEndY = y2;
            l.dSearchLen = 20.0; l.dProjectLen = 5.0; l.dContrast = 20.0; l.nOutPointNum = 0;
            l.polarity = bv::BvEdgePolarity::DarkToLight;
            return l;
        };
        f.vecLines[0] = fnLine(p.nX0 + 15.0, p.nY0, p.nX0 + p.nW - 15.0, p.nY0);              // 20261007 ZJH 上边
        f.vecLines[1] = fnLine(p.nX0, p.nY0 + p.nH - 15.0, p.nX0, p.nY0 + 15.0);              // 20261007 ZJH 左边
        bv::setFine(&t, f);                                                                     // 20261007 ZJH 写进模板
    }
    QJsonObject node;                                                                           // 20261007 ZJH 节点
    node.insert(QStringLiteral("name"), strName);
    node.insert(QStringLiteral("type"), QStringLiteral("BvRoughLocate"));
    node.insert(QStringLiteral("params"), QJsonObject::fromVariantMap(bv::templateToParams(t)));
    return node;                                                                                // 20261007 ZJH 交回
}

// 20261007 ZJH 图像源节点（不转灰；BV 粗定位缺省 imageFrom = 图像源.image）
QJsonObject imageSourceNode() {
    QJsonObject params;
    params.insert(QStringLiteral("toGray"), false);
    QJsonObject node;
    node.insert(QStringLiteral("name"), QStringLiteral("图像源"));
    node.insert(QStringLiteral("type"), QStringLiteral("ImageSource"));
    node.insert(QStringLiteral("params"), params);
    return node;
}

// 20261007 ZJH 直接跑一次节点（与位置工位里那次同参数、同图）：主点、角度、aux0、aux1、auxMask
struct FineOut {
    MarkPx m;          // 20261007 ZJH 主点与角度
    Vec2 a0, a1;       // 20261007 ZJH 辅助点 0 / 1
    int nAuxMask = 0;  // 20261007 ZJH 实际写了哪几个辅助点
};
FineOut runFineNode(const QJsonObject& node, const QString& strImage) {
    std::unique_ptr<quartz::abi::ITool> pTool = asmRegistry().create(QStringLiteral("BvRoughLocate"));   // 20261007 ZJH 节点
    REQUIRE(pTool);
    quartz::abi::ParamSet ps;                                                                   // 20261007 ZJH 参数
    const QJsonObject params = node.value(QStringLiteral("params")).toObject();
    for (auto it = params.begin(); it != params.end(); ++it) ps.set(it.key(), it.value().toVariant());
    QString strErr;
    REQUIRE_MESSAGE(pTool->applyParams(ps, &strErr), strErr.toStdString());
    HalconCpp::HImage img;                                                                      // 20261007 ZJH 同一张图
    img.ReadImage(strImage.toUtf8().constData());
    quartz::abi::ResultTable table;                                                             // 20261007 ZJH 结果表
    table.setImage(QStringLiteral("图像源"), QStringLiteral("image"), img);
    std::atomic_bool bStop{false};                                                              // 20261007 ZJH 急停旗
    quartz::abi::RunContext rc;                                                                 // 20261007 ZJH 运行上下文
    auto pFrame = std::make_shared<quartz::abi::Frame>();                                       // 20261007 ZJH 帧
    pFrame->hoImage = img;
    rc.frame = pFrame;
    rc.pTable = &table; rc.pStop = &bStop;
    quartz::abi::ToolContext ctx(rc);                                                           // 20261007 ZJH 节点上下文
    ctx.strNode = node.value(QStringLiteral("name")).toString();
    REQUIRE_MESSAGE(pTool->run(ctx) == quartz::abi::ToolStatus::Ok, ctx.strError.toStdString());
    const auto fnD = [&](const char* sz) {                                                      // 20261007 ZJH 取一个标量
        const QVariantList l = table.scalar(ctx.strNode + QLatin1Char('.') + QLatin1String(sz));
        REQUIRE(!l.isEmpty());
        return l.first().toDouble();
    };
    REQUIRE(fnD("found") != 0.0);
    FineOut o;                                                                                  // 20261007 ZJH 结果
    o.m = MarkPx{fnD("x"), fnD("y"), fnD("angle")};
    o.a0 = Vec2{fnD("aux0x"), fnD("aux0y")};
    o.a1 = Vec2{fnD("aux1x"), fnD("aux1y")};
    o.nAuxMask = static_cast<int>(fnD("auxMask"));
    return o;                                                                                   // 20261007 ZJH 交回
}

// 20261007 ZJH 两个位置工位（相机 CamA / CamB 各回放一张图）：流程 = 图像源 → 目标 / 对象（BV 粗定位，工具类型 nToolType）
// 20261007 ZJH P2 收口 M1：bVirtual 真时每个位置工位再加一个没训练的 BV 粗定位节点「虚拟」，映射成该位置的虚拟对象 Mark 节点
void makeFineSolution(E2E& w, int nToolType, const std::array<QString, 2>& arrImage, const std::array<FineProduct, 2>& arrTgt,
                      const std::array<FineProduct, 2>& arrObj, bool bVirtual = false) {
    w.solution = Solution::makeEmpty(QStringLiteral("P2-4a"));
    for (int k = 0; k < 2; ++k) {
        const std::size_t uk = static_cast<std::size_t>(k);                                     // 20261007 ZJH 下标
        QJsonArray nodes;                                                                       // 20261007 ZJH 流程节点
        nodes << imageSourceNode();
        nodes << fineNode(QStringLiteral("目标"), nToolType, arrImage[uk], arrTgt[uk], quartz::tools::bv::BvRect{0.0, 0.0, 300.0, 480.0});
        nodes << fineNode(QStringLiteral("对象"), nToolType, arrImage[uk], arrObj[uk], quartz::tools::bv::BvRect{300.0, 0.0, 340.0, 480.0});
        QJsonArray edges;                                                                       // 20261007 ZJH 图像源 → 两个定位节点
        for (const char* sz : {"目标", "对象"}) edges << QJsonObject{{QStringLiteral("from"), QStringLiteral("图像源")}, {QStringLiteral("to"), QString::fromUtf8(sz)}};
        // 20261007 ZJH P2 收口 M1：虚拟对象 Mark 节点（BV 新建缺省模板、没有训练图——真跑一次就报未训练）
        if (bVirtual) {
            QJsonObject nodeV;                                                                  // 20261007 ZJH 节点
            nodeV.insert(QStringLiteral("name"), QStringLiteral("虚拟"));
            nodeV.insert(QStringLiteral("type"), QStringLiteral("BvRoughLocate"));
            nodeV.insert(QStringLiteral("params"), QJsonObject::fromVariantMap(quartz::tools::bv::templateToParams(quartz::tools::bv::BvRoughTemplate())));
            nodes << nodeV;                                                                     // 20261007 ZJH 收进流程
            edges << QJsonObject{{QStringLiteral("from"), QStringLiteral("图像源")}, {QStringLiteral("to"), QStringLiteral("虚拟")}};   // 20261007 ZJH 图像源 → 虚拟
        }
        const QString strCam = k == 0 ? QStringLiteral("CamA") : QStringLiteral("CamB");       // 20261007 ZJH 相机
        w.solution.stations.push_back(posStation(k == 0 ? QStringLiteral("位置1") : QStringLiteral("位置2"), strCam, nodes, "Software", edges));
        w.solution.cameras.insert(strCam, QJsonObject{{QStringLiteral("folder"), QFileInfo(arrImage[uk]).absolutePath()}});   // 20261007 ZJH 文件夹回放
    }
    w.solution.comm = commOf(w.plc.port());
    AlignConfig cfg = alignConfigOf(false);                                                     // 20261007 ZJH 对位结构配置
    // 20261007 ZJH P2 收口 M1：两个位置的虚拟对象 Mark 都映射到「虚拟」
    if (bVirtual) {
        for (AlignPositionConfig& pos : cfg.vecWorkstations[0].vecPositions) pos.virtualObject.strNode = QStringLiteral("虚拟");
    }
    w.solution.align = cfg.toJson();
}

}  // namespace

TEST_CASE("P2-4a R-002 D-058 端到端 2v2 方式 7：位置工位的定位节点是 BV 粗定位 103 角定位——aux0 / aux1 由节点真给出，FACO 与引擎直连逐值相同；"
          "同一方案换成 101 装配期点名拒绝；品种模板里没有这个品种不拦、有且是 101 拒；运行期节点实际没出要的辅助点（auxMask）端口拒") {
    E2E w;
    // ---- 20261007 ZJH 场景：两个位置各一张图，目标在左半、对象在右半（对象在两个位置上下错开 → 有转角）----
    const std::array<FineProduct, 2> arrTgt{FineProduct{60, 120, 150, 130, 101u}, FineProduct{60, 120, 150, 130, 101u}};
    const std::array<FineProduct, 2> arrObj{FineProduct{360, 132, 150, 130, 202u}, FineProduct{360, 112, 150, 130, 202u}};
    std::array<QString, 2> arrImage;                                                           // 20261007 ZJH 两张图
    for (std::size_t k = 0; k < 2; ++k) arrImage[k] = writeFineScene(w.dir.path() + QStringLiteral("/cam%1").arg(k), {arrTgt[k], arrObj[k]});
    // ---- 20261007 ZJH 参考值：直接跑节点得到主点 / aux0 / aux1，喂引擎直连假端口 ----
    std::array<MarkPx, 2> arrT{}, arrO{};                                                      // 20261007 ZJH 主点
    AuxSet aux;                                                                                // 20261007 ZJH 辅助点
    for (std::size_t k = 0; k < 2; ++k) {
        const FineOut t = runFineNode(fineNode(QStringLiteral("目标"), 103, arrImage[k], arrTgt[k], quartz::tools::bv::BvRect{0.0, 0.0, 300.0, 480.0}), arrImage[k]);
        const FineOut o = runFineNode(fineNode(QStringLiteral("对象"), 103, arrImage[k], arrObj[k], quartz::tools::bv::BvRect{300.0, 0.0, 340.0, 480.0}), arrImage[k]);
        CHECK(t.nAuxMask == 0x3);                                                               // 20261007 ZJH 103 出 aux0 | aux1
        // 20261007 ZJH 角点 = 产品左上角（亮像素从 x0 起：像素中心口径边在 x0 − 0.5）
        CHECK(std::abs(t.m.dX - (arrTgt[k].nX0 - 0.5)) < 0.05);
        CHECK(std::abs(t.m.dY - (arrTgt[k].nY0 - 0.5)) < 0.05);
        CHECK(std::abs(t.a1.dY - (arrTgt[k].nY0 + arrTgt[k].nH * 0.5)) < 0.5);                  // 20261007 ZJH aux1 = 左边中点（首末参与点的中点）
        arrT[k] = t.m; arrO[k] = o.m;
        aux.arrTar0[k] = t.a0; aux.arrTar1[k] = t.a1; aux.arrObj0[k] = o.a0; aux.arrObj1[k] = o.a1;
    }
    const std::vector<std::int32_t> vecRef7 = referenceRunAux(w.sim, arrT, arrO, aux, Align2v2Mode::AuxPosCenter);    // 20261007 ZJH 方式 7
    const std::vector<std::int32_t> vecRef0 = referenceRunAux(w.sim, arrT, arrO, aux, Align2v2Mode::MainPosCenter);   // 20261007 ZJH 方式 0
    REQUIRE(vecRef7.size() == 3);
    CHECK(vecRef7 != vecRef0);                                                                 // 20261007 ZJH 辅助点真的参与了重构
    // ---- 20261007 ZJH ① 方式 7 的品种 + 103 节点：装配过、FACO 与参考逐值相同 ----
    makeFineSolution(w, 103, arrImage, arrTgt, arrObj);
    w.seedStore();
    setProductMode(w.dir.path(), Align2v2Mode::AuxPosCenter);
    w.alignAsm.setPortOptions(AlignPortOptions());                                             // 20261007 ZJH 键名用缺省（= BV 粗定位节点的输出名）
    w.assembleAndStart();
    REQUIRE(plcCommand(w.plc, 20, {5}).nR == 0);                                               // 20261007 ZJH FTGT
    REQUIRE(plcCommand(w.plc, 25, {5}).nR == 0);                                               // 20261007 ZJH FOBJ
    const PlcSeen faco = plcCommand(w.plc, 30, {1});                                           // 20261007 ZJH FACO
    REQUIRE(faco.bReplied);
    INFO("FACO err: ", w.alignAsm.engine(QString::fromLatin1(kWs))->status().strLastError.toStdString());
    CHECK(faco.nR == 0);
    CHECK(faco.vecMove == vecRef7);                                                            // 20261007 ZJH 节点给的 aux 经端口原样进重构
    w.alignAsm.stop();
    w.assembler.stopAll();
    // ---- 20261007 ZJH ② 同一方案换成 101（只出 aux0）：装配期点名（D-058 保留）。20261007 ZJH P2 收口 M3：BV 粗定位节点不足降级为告警，装配照常 ----
    QString strErr;
    makeFineSolution(w, 101, arrImage, arrTgt, arrObj);
    REQUIRE_MESSAGE(w.assembler.build(w.solution, w.camTemplate, &strErr), strErr.toStdString());
    strErr.clear();
    CHECK(w.alignAsm.build(w.solution, w.assembler, &strErr));
    strErr = w.alignAsm.warningsOf(QString::fromLatin1(kWs)).join(QLatin1Char('\n'));   // 20261007 ZJH 告警
    CHECK(strErr.contains(QStringLiteral("aux0..aux1")));
    CHECK(strErr.contains(QStringLiteral("101")));
    CHECK(strErr.contains(QStringLiteral("对象")));
    CHECK(strErr.contains(QStringLiteral("3003")));
    CHECK(w.alignAsm.isActive());
    w.alignAsm.discard();                                                                      // 20261007 ZJH 放开运行数据目录
    // ---- 20261007 ZJH ③ 品种模板：顶层 101，但「品种模板」里只有品种 2（下标 1）的 103——品种 1（方式 7）在这个位置没有模板：不拦（拍照时节点报未训练）----
    const auto fnProducts = [&](const QString& strKey, int nType) {
        for (StationDef& st : w.solution.stations) {
            for (quartz::vision::FlowNode& n : st.flow.nodes) {
                if (n.strType != QStringLiteral("BvRoughLocate")) continue;
                QJsonObject oTpl = QJsonObject::fromVariantMap(n.params.toMap());               // 20261007 ZJH 顶层模板参数
                oTpl.insert(QStringLiteral("toolType"), QString::number(nType));                // 20261007 ZJH 这个品种的工具类型
                // 20261007 ZJH 101 没有精定位段；其余换成该类型的缺省找线（这里只看能力，不跑）
                oTpl.insert(QStringLiteral("fine"), nType == 101 ? QString() : quartz::tools::bv::fineToText(quartz::tools::bv::defaultFine(nType), nType));
                QJsonObject oProducts{{strKey, oTpl}};                                          // 20261007 ZJH 只有这一个品种
                n.params.set(QStringLiteral("products"), QString::fromUtf8(QJsonDocument(oProducts).toJson(QJsonDocument::Compact)));
            }
        }
    };
    fnProducts(QStringLiteral("1"), 103);
    REQUIRE_MESSAGE(w.assembler.build(w.solution, w.camTemplate, &strErr), strErr.toStdString());
    strErr.clear();
    CHECK_MESSAGE(w.alignAsm.build(w.solution, w.assembler, &strErr), strErr.toStdString());   // 20261007 ZJH 不知道 = 不拦
    w.alignAsm.discard();                                                                      // 20261007 ZJH 作废这次装配（放开运行数据目录）
    // 20261007 ZJH 品种 1（下标 0）有模板且是 101：点名品种（P2 收口 M3：告警、装配照常）
    makeFineSolution(w, 103, arrImage, arrTgt, arrObj);                                        // 20261007 ZJH 顶层 103（能出）
    fnProducts(QStringLiteral("0"), 101);                                                      // 20261007 ZJH 品种 1 用 101（不能出）
    REQUIRE_MESSAGE(w.assembler.build(w.solution, w.camTemplate, &strErr), strErr.toStdString());
    strErr.clear();
    CHECK(w.alignAsm.build(w.solution, w.assembler, &strErr));
    strErr = w.alignAsm.warningsOf(QString::fromLatin1(kWs)).join(QLatin1Char('\n'));
    CHECK(strErr.contains(QStringLiteral("aux0..aux1")));
    CHECK(strErr.contains(QStringLiteral("品种 1")));
    w.alignAsm.discard();                                                                      // 20261007 ZJH 放开运行数据目录
    // ---- 20261007 ZJH ④ 运行期：品种不用重构（装配过得去），这一拍却要 aux0 | aux1，而 101 节点实际只出 aux0（auxMask = 1）——端口拒（3003）----
    makeFineSolution(w, 101, arrImage, arrTgt, arrObj);
    setProductMode(w.dir.path(), Align2v2Mode::MainPosCenter);
    REQUIRE_MESSAGE(w.assembler.build(w.solution, w.camTemplate, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(w.alignAsm.build(w.solution, w.assembler, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(w.assembler.startAll(&strErr), strErr.toStdString());
    PosRequest req;                                                                            // 20261007 ZJH 要辅助点的请求
    req.nPosition = 0;
    req.strStation = QStringLiteral("位置1");
    req.strMarkNode = QStringLiteral("对象");
    req.nAuxMask = kAlignAuxMask0 | kAlignAuxMask1;
    QVector<PosResult> vecRes;
    CHECK_FALSE(w.alignAsm.port().snapAndSearch({req}, &vecRes, g_bNoStop, 2000, &strErr));
    REQUIRE(vecRes.size() == 1);
    CHECK(vecRes[0].eSnap == PosSnapStatus::Rejected);
    CHECK_FALSE(vecRes[0].bOk);
    CHECK(vecRes[0].strErr.contains(QStringLiteral("aux0..aux1")));
    CHECK(vecRes[0].strErr.contains(QStringLiteral("对象")));
    // 20261007 ZJH P2-4a 评审 m5（R-111）：101 的第二参考点开关关着，这一拍没写 aux0（auxMask = 0）——只要 aux0 的请求同样拒
    //（修前 101 恒报 auxMask = 1，端口放行、拿没写的 (0,0) 去用）
    req.nAuxMask = kAlignAuxMask0;
    CHECK_FALSE(w.alignAsm.port().snapAndSearch({req}, &vecRes, g_bNoStop, 2000, &strErr));
    REQUIRE(vecRes.size() == 1);
    CHECK(vecRes[0].eSnap == PosSnapStatus::Rejected);
    CHECK(vecRes[0].strErr.contains(QStringLiteral("（无）")));                               // 20261007 ZJH 点名这一拍一个辅助点都没出
    // 20261007 ZJH 不要辅助点的同一个请求照常
    req.nAuxMask = 0;
    CHECK_MESSAGE(w.alignAsm.port().snapAndSearch({req}, &vecRes, g_bNoStop, 2000, &strErr), strErr.toStdString());
    REQUIRE(vecRes.size() == 1);
    CHECK(vecRes[0].bOk);
    w.assembler.stopAll();
}

namespace {

// 20261007 ZJH P2-4a 评审 M1：改运行数据里品种 0 两侧（目标、对象）的候补开关，候补 1 恒有效（接线装配之前调）
void setProductCandidates(const QString& strRoot, bool bEnable) {
    const AlignConfig cfg = alignConfigOf(false);                                              // 20261007 ZJH 形状
    const AlignWorkstationConfig& ws = cfg.vecWorkstations.front();
    AlignDataStore store(AlignDataStore::dirFor(strRoot, ws.strName), ws.storeShape());
    QString strErr;
    REQUIRE_MESSAGE(store.load(&strErr), strErr.toStdString());
    REQUIRE_MESSAGE(store.editProducts([bEnable](AlignProductTable* pT, QString*) {
        // 20261007 ZJH 两侧同改
        for (AlignTemplateSet* pTs : {&pT->vecProducts[0].target, &pT->vecProducts[0].object}) {
            pTs->bCandidateEnable = bEnable;                                                   // 20261007 ZJH 品种候补开关
            pTs->arrCandidateValid[1] = true;                                                  // 20261007 ZJH 候补 1 有效
        }
        return true;
    }, &strErr), strErr.toStdString());
}

// 20261007 ZJH P2-4a 评审 M1：方案里每个 BV 粗定位节点的模板 0 与候补 1 换掉——模板 0 = nType0 的同几何模板（bPlaceholder0：换成导入补的
// 占位——缺省 101、训练图为空）；候补 1 = nType1 的同几何模板
void setFineTemplates(E2E& w, const std::array<QString, 2>& arrImage, const std::array<FineProduct, 2>& arrTgt, const std::array<FineProduct, 2>& arrObj,
                      int nType0, bool bPlaceholder0, int nType1) {
    namespace bv = quartz::tools::bv;
    for (StationDef& st : w.solution.stations) {
        const std::size_t uk = st.strName == QStringLiteral("位置1") ? 0 : 1;                  // 20261007 ZJH 第几个位置
        for (quartz::vision::FlowNode& n : st.flow.nodes) {
            if (n.strType != QStringLiteral("BvRoughLocate")) continue;                         // 20261007 ZJH 只改定位节点
            const bool bTgt = n.strName == QStringLiteral("目标");                              // 20261007 ZJH 目标节点
            const FineProduct& p = bTgt ? arrTgt[uk] : arrObj[uk];                              // 20261007 ZJH 它找的产品
            const bv::BvRect rc = bTgt ? bv::BvRect{0.0, 0.0, 300.0, 480.0} : bv::BvRect{300.0, 0.0, 340.0, 480.0};   // 20261007 ZJH 搜索框
            const QJsonObject o0 = bPlaceholder0 ? QJsonObject::fromVariantMap(bv::templateToParams(bv::BvRoughTemplate()))
                                                 : fineNode(n.strName, nType0, arrImage[uk], p, rc).value(QStringLiteral("params")).toObject();   // 20261007 ZJH 模板 0
            const QJsonObject o1 = fineNode(n.strName, nType1, arrImage[uk], p, rc).value(QStringLiteral("params")).toObject();   // 20261007 ZJH 候补 1
            for (auto it = o0.begin(); it != o0.end(); ++it) n.params.set(it.key(), it.value().toVariant());   // 20261007 ZJH 模板 0 铺顶层
            n.params.set(QStringLiteral("candidates"), QString::fromUtf8(QJsonDocument(QJsonArray{o1}).toJson(QJsonDocument::Compact)));   // 20261007 ZJH 候补 1
        }
    }
}

}  // namespace

TEST_CASE("P2-4a 评审 M1 R-110 订正：装配期辅助点能力只算引擎可能试到的模板（非占位的模板 0 + 品种开了候补且有效的候补）——"
          "2v2 方式 7、M0 = 103、M1 = 101：品种候补关着放行、开着（候补 1 有效）点名拒绝；M0 是导入补的占位（101、无训练图）、M1 = 103、候补开着放行；"
          "评审 m4：BV 粗定位节点同样核端口键名（aux 键 / auxMask 键配错装配期点名）") {
    E2E w;
    const std::array<FineProduct, 2> arrTgt{FineProduct{60, 120, 150, 130, 101u}, FineProduct{60, 120, 150, 130, 101u}};    // 20261007 ZJH 目标（左半）
    const std::array<FineProduct, 2> arrObj{FineProduct{360, 132, 150, 130, 202u}, FineProduct{360, 112, 150, 130, 202u}};   // 20261007 ZJH 对象（右半）
    std::array<QString, 2> arrImage;                                                           // 20261007 ZJH 两张图
    for (std::size_t k = 0; k < 2; ++k) arrImage[k] = writeFineScene(w.dir.path() + QStringLiteral("/cam%1").arg(k), {arrTgt[k], arrObj[k]});
    makeFineSolution(w, 103, arrImage, arrTgt, arrObj);
    setFineTemplates(w, arrImage, arrTgt, arrObj, 103, false, 101);                            // 20261007 ZJH M0 = 103、M1 = 101
    w.seedStore();
    setProductMode(w.dir.path(), Align2v2Mode::AuxPosCenter);                                  // 20261007 ZJH 品种 0 用方式 7（两侧都要 aux0 | aux1）
    w.alignAsm.setPortOptions(AlignPortOptions());                                             // 20261007 ZJH 键名用缺省
    QString strErr;
    // ---- 20261007 ZJH ① 品种候补关着：引擎每个位置只用模板 0（103，出 aux0 | aux1）——放行（修前把候补 1 的 101 也算进交集，误拒）----
    setProductCandidates(w.dir.path(), false);
    REQUIRE_MESSAGE(w.assembler.build(w.solution, w.camTemplate, &strErr), strErr.toStdString());
    strErr.clear();
    CHECK_MESSAGE(w.alignAsm.build(w.solution, w.assembler, &strErr), strErr.toStdString());
    CHECK(w.alignAsm.warningsOf(QString::fromLatin1(kWs)).isEmpty());                          // 20261007 ZJH P2 收口 M3：不缺 = 不告警
    w.alignAsm.discard();                                                                      // 20261007 ZJH 放开运行数据目录
    // ---- 20261007 ZJH ② 品种候补开着、候补 1 有效：101 可能是成功的那个——点名 101（P2 收口 M3：告警、装配照常）----
    setProductCandidates(w.dir.path(), true);
    REQUIRE_MESSAGE(w.assembler.build(w.solution, w.camTemplate, &strErr), strErr.toStdString());
    strErr.clear();
    CHECK(w.alignAsm.build(w.solution, w.assembler, &strErr));
    strErr = w.alignAsm.warningsOf(QString::fromLatin1(kWs)).join(QLatin1Char('\n'));
    CHECK(strErr.contains(QStringLiteral("aux0..aux1")));
    CHECK(strErr.contains(QStringLiteral("101")));
    CHECK(w.alignAsm.isActive());
    w.alignAsm.discard();                                                                      // 20261007 ZJH 放开运行数据目录
    // ---- 20261007 ZJH ③ 候补开着，模板 0 是导入补的占位（101、训练图为空，永远不会成功）、候补 1 = 103——放行（修前占位把能力拉成 aux0、误拒）----
    makeFineSolution(w, 103, arrImage, arrTgt, arrObj);
    setFineTemplates(w, arrImage, arrTgt, arrObj, 101, true, 103);
    REQUIRE_MESSAGE(w.assembler.build(w.solution, w.camTemplate, &strErr), strErr.toStdString());
    strErr.clear();
    CHECK_MESSAGE(w.alignAsm.build(w.solution, w.assembler, &strErr), strErr.toStdString());
    w.alignAsm.discard();
    // ---- 20261007 ZJH ④ 评审 m4：端口的 aux1 x 键名配错——BV 粗定位节点同样在装配期点名（修前 BV 分支只核能力、拖到运行期）----
    makeFineSolution(w, 103, arrImage, arrTgt, arrObj);                                        // 20261007 ZJH 只有模板 0 = 103（能出 aux0 | aux1）
    AlignPortOptions po;                                                                       // 20261007 ZJH 缺省键名
    po.keys.strAux1X = QStringLiteral("nope1x");                                               // 20261007 ZJH 配错
    w.alignAsm.setPortOptions(po);
    REQUIRE_MESSAGE(w.assembler.build(w.solution, w.camTemplate, &strErr), strErr.toStdString());
    strErr.clear();
    CHECK(w.alignAsm.build(w.solution, w.assembler, &strErr));                                 // 20261007 ZJH P2 收口 M3：只拒这个工位
    CHECK_FALSE(w.alignAsm.isActive());
    strErr = w.alignAsm.rejectionOf(QString::fromLatin1(kWs));
    CHECK(strErr.contains(QStringLiteral("nope1x")));
    CHECK(strErr.contains(QStringLiteral("BvRoughLocate")));
    // 20261007 ZJH auxMask 键配错：运行期兜底会静默失效，同样装配期点名
    po = AlignPortOptions();
    po.keys.strAuxMask = QStringLiteral("nopeMask");
    w.alignAsm.setPortOptions(po);
    REQUIRE_MESSAGE(w.assembler.build(w.solution, w.camTemplate, &strErr), strErr.toStdString());
    strErr.clear();
    CHECK(w.alignAsm.build(w.solution, w.assembler, &strErr));                                 // 20261007 ZJH P2 收口 M3：只拒这个工位
    CHECK_FALSE(w.alignAsm.isActive());
    strErr = w.alignAsm.rejectionOf(QString::fromLatin1(kWs));
    CHECK(strErr.contains(QStringLiteral("nopeMask")));
    // 20261007 ZJH auxMask 键留空 = 不用这一项（AlignPortKeys 约定）：放行
    po.keys.strAuxMask.clear();
    w.alignAsm.setPortOptions(po);
    REQUIRE_MESSAGE(w.assembler.build(w.solution, w.camTemplate, &strErr), strErr.toStdString());
    strErr.clear();
    CHECK_MESSAGE(w.alignAsm.build(w.solution, w.assembler, &strErr), strErr.toStdString());
    w.alignAsm.discard();
}

// 20261007 ZJH P2-4b：没拍过时图像尺寸问相机（原图宽高），位置的取图变换转了 90 / 270 度要互换——看登记的定位节点的 rotation 参数
TEST_CASE("P2-4b S-RT-03 位置端口：没拍过时按相机宽高、登记的定位节点转 90 / 270 度则宽高互换；0 / 180、没写、键名关掉、节点不在都不换") {
    StationDef def;                                                     // 20261007 ZJH 位置工位（只用流程）
    quartz::vision::FlowNode nT;                                        // 20261007 ZJH 目标节点
    nT.strName = QStringLiteral("目标Mark");   // i18n: skip
    nT.strType = QStringLiteral("BvRoughLocate");
    nT.params.set(QStringLiteral("rotation"), QStringLiteral("90"));
    def.flow.nodes.push_back(nT);
    const QStringList lst{QStringLiteral("目标Mark")};                   // i18n: skip
    CHECK(AssemblerPositionPort::quarterTurned(def, lst, QStringLiteral("rotation")));
    def.flow.nodes[0].params.set(QStringLiteral("rotation"), QStringLiteral("270"));
    CHECK(AssemblerPositionPort::quarterTurned(def, lst, QStringLiteral("rotation")));
    def.flow.nodes[0].params.set(QStringLiteral("rotation"), QStringLiteral("180"));
    CHECK_FALSE(AssemblerPositionPort::quarterTurned(def, lst, QStringLiteral("rotation")));
    def.flow.nodes[0].params.set(QStringLiteral("rotation"), QStringLiteral("0"));
    CHECK_FALSE(AssemblerPositionPort::quarterTurned(def, lst, QStringLiteral("rotation")));
    def.flow.nodes[0].params = quartz::abi::ParamSet();                  // 20261007 ZJH 没写（稀疏参数 = 缺省 0°）
    CHECK_FALSE(AssemblerPositionPort::quarterTurned(def, lst, QStringLiteral("rotation")));
    def.flow.nodes[0].params.set(QStringLiteral("rotation"), QStringLiteral("90"));
    CHECK_FALSE(AssemblerPositionPort::quarterTurned(def, lst, QString()));   // 20261007 ZJH 键名关掉：不看
    CHECK_FALSE(AssemblerPositionPort::quarterTurned(def, QStringList{QStringLiteral("别的")}, QStringLiteral("rotation")));   // 20261007 ZJH 节点不在  // i18n: skip
    CHECK(AlignPortOptions().keys.strImageWidth == QStringLiteral("imageWidth"));    // 20261007 ZJH 缺省键名 = BV 粗定位节点的输出名
    CHECK(AlignPortOptions().keys.strImageHeight == QStringLiteral("imageHeight"));
    CHECK(AlignPortOptions().keys.strParamRotation == QStringLiteral("rotation"));
}

TEST_CASE("R-017 D-052 评审 F2 装配器换了一代、对位接线没跟着重建：启动被拒（不碰已析构的通道）；按当前一代重建后照常；作废后不留已装好的对位") {
    E2E w;
    w.makeSolution(false, 0, false);
    w.seedStore();
    w.assembleAndStart();
    REQUIRE(plcCommand(w.plc, 20, {5}).nR == 0);   // 20261006 ZJH 第一代照常
    // 20261006 ZJH 运行控制停 → 重装：装配器 build 成功，但「后面的步骤失败」——对位接线没有重建（模拟 linkAsm.build 失败）
    w.alignAsm.stop();
    w.assembler.stopAll();
    QString strErr;
    REQUIRE_MESSAGE(w.assembler.build(w.solution, w.camTemplate, &strErr), strErr.toStdString());   // 20261006 ZJH 通道池整批换掉
    REQUIRE_MESSAGE(w.assembler.startAll(&strErr), strErr.toStdString());
    strErr.clear();
    CHECK_FALSE(w.alignAsm.start(&strErr));   // 20261006 ZJH 手里的通道指针已悬空：拒绝启动
    CHECK(strErr.contains(QStringLiteral("重建")));
    CHECK_FALSE(w.alignAsm.isRunning());
    CHECK_FALSE(w.alignAsm.port().isOpen());
    // 20261006 ZJH 按当前一代重建：照常
    w.assembler.stopAll();
    w.assembleAndStart();
    REQUIRE(plcCommand(w.plc, 20, {5}).nR == 0);
    // 20261006 ZJH 作废（组合根在对位接线之后的检查失败时调）：引擎停、端口关、不再活跃
    w.alignAsm.stop();
    w.assembler.stopAll();
    REQUIRE_MESSAGE(w.assembler.build(w.solution, w.camTemplate, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(w.alignAsm.build(w.solution, w.assembler, &strErr), strErr.toStdString());
    CHECK(w.alignAsm.port().isOpen());
    w.alignAsm.discard();
    CHECK_FALSE(w.alignAsm.isActive());
    CHECK_FALSE(w.alignAsm.port().isOpen());
    CHECK(w.alignAsm.engine(QString::fromLatin1(kWs)) == nullptr);
}

TEST_CASE("R-012 S-RT-02 S-MV-06 评审 F1 运行控制「停止」：在途拍照被打断，2 s 内停完、不回复、不强杀，之后照常启动") {
    E2E w;
    w.makeSolution(false, 3, false);   // 20261006 ZJH 位置1 前面三个 1000 ms 的慢节点
    w.seedStore();
    w.assembleAndStart();
    const quint64 nReqBefore = w.alignAsm.port().requestCount();   // 20261006 ZJH 上膛前的请求数
    plcSend(w.plc, 20, {5});                                        // 20261006 ZJH FTGT（不等）
    REQUIRE(waitFor([&] { return w.alignAsm.port().requestCount() >= nReqBefore + 2; }, 3000));   // 20261006 ZJH 两个位置都上膛了
    QThread::msleep(200);   // 20261006 ZJH 让慢流程跑起来
    QElapsedTimer t;
    t.start();
    w.alignAsm.stop();      // 20261006 ZJH 先置停止标志、端口立「正在关」旗、再收线程（评审 F1 / F7）
    const qint64 nStopMs = t.elapsed();   // 20261006 ZJH 停完用了多久
    CHECK(nStopMs < 2000);
    CHECK_FALSE(w.alignAsm.isRunning());
    CHECK_FALSE(w.alignAsm.port().isOpen());
    CHECK_FALSE(peekDwords(w.plc, kB + 50, 1)[0] == 1);   // 20261006 ZJH 停机中不回复（BV 挂起先停接收）
    const AlignEngineStatus st = w.alignAsm.engine(QString::fromLatin1(kWs))->status();   // 20261006 ZJH 引擎快照
    CHECK(st.eLastError == AlignErrCode::EngineStopped);
    w.assembler.stopAll();
    // 20261006 ZJH 没被强杀：能再起
    QString strErr;
    REQUIRE_MESSAGE(w.assembler.startAll(&strErr), strErr.toStdString());
    CHECK_MESSAGE(w.alignAsm.start(&strErr), strErr.toStdString());
    CHECK(w.alignAsm.isRunning());
    w.alignAsm.stop();
    w.assembler.stopAll();
}

TEST_CASE("D-052 评审 F7 重装前等在途指令是一个共同截止：两个 BV 工位都在等 MMVA 到位时，stopAll 的钩子总阻塞 ≈ 一个截止，而不是逐个相加") {
    E2E w;
    // 20261006 ZJH 方案：四个位置工位（WS0 用 位置1/2，WS1 用 位置3/4，各自的相机），两个 BV 工位共用一条 PLC 通道（基址 100 / 300）
    w.solution = Solution::makeEmpty(QStringLiteral("P1-4 F7"));
    for (int k = 0; k < 4; ++k) {
        const std::size_t uk = static_cast<std::size_t>(k % 2);   // 20261006 ZJH 同一组 Mark
        QJsonArray nodes;
        nodes << calcNode(QStringLiteral("目标"), w.arrTarget[uk]) << calcNode(QStringLiteral("对象"), w.arrObject[uk]);
        w.solution.stations.push_back(posStation(QStringLiteral("位置%1").arg(k + 1), QStringLiteral("Cam%1").arg(k + 1), nodes));
    }
    w.solution.comm = commOf(w.plc.port());
    AlignConfig cfg = alignConfigOf(false);                         // 20261006 ZJH WS0
    AlignWorkstationConfig ws1 = cfg.vecWorkstations.front();       // 20261006 ZJH WS1 = WS0 换名、换位置工位、换基址
    ws1.strName = QStringLiteral("WS1");
    ws1.nBvIndex = 1;   // 20261006 ZJH BV 工位序号不能重复
    ws1.vecPositions[0].strStation = QStringLiteral("位置3");
    ws1.vecPositions[1].strStation = QStringLiteral("位置4");
    ws1.comm.nRegAddress = 300;
    cfg.vecWorkstations.push_back(ws1);
    w.solution.align = cfg.toJson();
    // 20261006 ZJH 两个工位的运行数据都写真值标定
    for (const AlignWorkstationConfig& ws : cfg.vecWorkstations) {
        AlignDataStore store(AlignDataStore::dirFor(w.dir.path(), ws.strName), ws.storeShape());
        QString strErr;
        REQUIRE_MESSAGE(store.load(&strErr), strErr.toStdString());
        REQUIRE_MESSAGE(store.ensureProductCount(ws.productCount(cfg.system), &strErr), strErr.toStdString());
        AlignCalibRecord rec = AlignCalibRecord::makeDefault(ws.storeShape());
        for (int k = 0; k < 2; ++k) rec.vecSlots[k].info = w.sim.trueCalib(k, Axis3());
        REQUIRE_MESSAGE(store.saveCalib(0, rec, &strErr), strErr.toStdString());
    }
    AlignEngineOptions opts;          // 20261006 ZJH 节拍调短；MMVA 等到位上限 6 s（FakePlc 不回到位）
    opts.nStartupDelayMs = 0;
    opts.nPollIdleMs = 5;
    opts.nAfterCommandMs = 1;
    opts.nSnapTimeoutMs = 1000;
    opts.nWatchdogPeriodMs = 0;
    opts.nMmvaTimeoutMs = 6000;
    w.alignAsm.setEngineOptions(opts);
    w.alignAsm.setTeardownSettleMs(2000);   // 20261006 ZJH 重装前等在途指令的上限
    w.assembleAndStart();
    REQUIRE(w.alignAsm.workstationNames().size() == 2);
    // 20261006 ZJH 两个工位先拍目标
    for (int nBase : {100, 300}) {
        plcSendAt(w.plc, nBase, 20, {5});
        std::int32_t nR = 99;
        REQUIRE(plcWaitAt(w.plc, nBase, 8000, &nR));
        REQUIRE(nR == 0);
    }
    // 20261006 ZJH 两个工位同时 FAAL：拍对象 → 算 → 首轮必动 → 下发 MMVA 后等到位（FakePlc 永远不回，最长 6 s）
    for (int nBase : {100, 300}) {
        plcSendAt(w.plc, nBase, 32, {1});
    }
    REQUIRE(waitFor([&] { return peekDwords(w.plc, 100 + 52, 1)[0] == 3 && peekDwords(w.plc, 300 + 52, 1)[0] == 3; }, 8000));   // 20261006 ZJH 两边都发了 MMVA
    REQUIRE(w.alignAsm.engine(QStringLiteral("WS0"))->inCommand());
    REQUIRE(w.alignAsm.engine(QStringLiteral("WS1"))->inCommand());
    QElapsedTimer t;
    t.start();
    w.assembler.stopAll();   // 20261006 ZJH 重装第一步：钩子暂停接收 → 关端口 → 共同截止 2 s → 一起停
    const qint64 nMs = t.elapsed();   // 20261006 ZJH 总阻塞
    MESSAGE("teardown ms = ", nMs);
    CHECK(nMs >= 1900);      // 20261006 ZJH 确实等了截止（在途指令在等 MMVA，2 s 内做不完）
    CHECK(nMs < 3300);       // 20261006 ZJH 逐个等会是 2 × 2 s 以上
    CHECK_FALSE(w.alignAsm.isRunning());
}

// ============================================================================
// 20261006 ZJH P1-6b：对位界面钩子的组合根实现（AlignWiring）——只重装对位、起停跟产线走、状态取桥的主线程缓存
// ============================================================================

namespace {

// 20261006 ZJH 推进事件循环直到条件成立（桥的 drain 在主线程事件循环里执行；waitFor 只睡不处理事件）
bool pumpUntil(const std::function<bool()>& fn, int nMaxMs) {
    QElapsedTimer t;   // 20261006 ZJH 计时
    t.start();         // 20261006 ZJH 开始
    while (!fn() && t.elapsed() < nMaxMs) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);   // 20261006 ZJH 处理投递来的事件
        QThread::msleep(2);                                           // 20261006 ZJH 让一下
    }
    return fn();   // 20261006 ZJH 最终结果
}

}  // namespace

TEST_CASE("P1-6b fnRebuild 停起顺序：在途指令先回失败再停（不是急停不回复）→ 只重装对位（结构没变沿用原引擎、产线不停）→ 原来在跑才起；"
          "品种数改了停着也补齐；产线停着不起、起被拒；引用对不上失败点名、状态表说没有装配") {
    quartz::ui::AlignBridge bridge;   // 20261006 ZJH 声明在夹具之前：引擎的状态监听裸持它，夹具里的对位接线析构时还会报一次
    E2E w;
    w.makeSolution(false, 3, true);   // 20261006 ZJH 位置1 前面三个 1000 ms 的慢节点；视觉在线状态开（挂起 2 / 心跳 1 看得见）
    w.seedStore();
    quartz::app::AlignWiring wiring(w.solution, asmRegistry(), w.assembler, w.alignAsm, bridge);   // 20261006 ZJH 被测
    wiring.attachStatusListener();
    w.assembleAndStart();
    AlignEngine* pEngine = w.alignAsm.engine(QString::fromLatin1(kWs));   // 20261006 ZJH 重装前的引擎
    REQUIRE(pEngine);
    REQUIRE(waitFor([&] { return peekDwords(w.plc, kB + 48, 1)[0] == 1; }, 5000));   // 20261006 ZJH 心跳到了
    // ---- 20261006 ZJH ① FTGT 在途时重装（结构没变）：PLC 先收到失败回复，再停、再装、再起；同一个引擎；产线一直在跑 ----
    const quint64 nReqBefore = w.alignAsm.port().requestCount();
    plcSend(w.plc, 20, {5});
    REQUIRE(waitFor([&] { return w.alignAsm.port().requestCount() >= nReqBefore + 2; }, 3000));   // 20261006 ZJH 两个位置都上膛了
    QThread::msleep(200);
    CHECK_FALSE(peekDwords(w.plc, kB + 50, 1)[0] == 1);   // 20261006 ZJH 还没回复（慢流程还在跑）
    QElapsedTimer t;
    t.start();
    QString strErr;
    REQUIRE_MESSAGE(wiring.rebuild(true, &strErr), strErr.toStdString());
    const qint64 nRebuildMs = t.elapsed();
    const PlcSeen seen = plcWait(w.plc, 100);
    REQUIRE(seen.bReplied);         // 20261006 ZJH 停之前把失败回给了 PLC（急停 stop() 会走「停机中不回复」）
    CHECK(seen.nCode == 20);
    CHECK(seen.nR == -1);
    CHECK(nRebuildMs < 2500);       // 20261006 ZJH 中止生效：不等 3 s 的慢流程
    CHECK(w.alignAsm.engine(QString::fromLatin1(kWs)) == pEngine);   // 20261006 ZJH 结构没变：同一个引擎（FCHK 握手、粘滞号都在）
    CHECK(wiring.running());        // 20261006 ZJH 原来在跑：起回来了
    CHECK(w.assembler.started());   // 20261006 ZJH 产线没停
    pokeDwords(w.plc, kB + 48, {0});
    CHECK(waitFor([&] { return peekDwords(w.plc, kB + 48, 1)[0] == 1; }, 5000));   // 20261006 ZJH 心跳恢复
    // ---- 20261006 ZJH ② 停对位（写挂起 2）→ 品种数 3 → 5 → 重装（原来停着）：不起，运行数据已补齐到 5 个 ----
    REQUIRE(wiring.startStop(false, &strErr));
    CHECK_FALSE(wiring.running());
    CHECK(peekDwords(w.plc, kB + 48, 1)[0] == 2);
    AlignConfig cfg = alignConfigOf(true);
    cfg.system.nMaxFaJobNums = 5;
    w.solution.align = cfg.toJson();
    REQUIRE_MESSAGE(wiring.rebuild(false, &strErr), strErr.toStdString());
    CHECK_FALSE(wiring.running());
    AlignDataStore* pStore = wiring.store(QString::fromLatin1(kWs));
    REQUIRE(pStore != nullptr);
    CHECK(pStore->productCount() == 5);   // 20261006 ZJH 停着也补齐（界面立刻看得到新品种）
    // ---- 20261006 ZJH ③ 产线停着：重装要求起也不起；起被拒并说明 ----
    w.assembler.stopAll();
    REQUIRE_MESSAGE(wiring.rebuild(true, &strErr), strErr.toStdString());
    CHECK_FALSE(wiring.running());
    strErr.clear();
    CHECK_FALSE(wiring.startStop(true, &strErr));
    CHECK(strErr.contains(QStringLiteral("产线没有在运行")));
    // ---- 20261006 ZJH ④ 产线起来：起成功 ----
    REQUIRE_MESSAGE(w.assembler.startAll(&strErr), strErr.toStdString());
    REQUIRE_MESSAGE(wiring.startStop(true, &strErr), strErr.toStdString());
    CHECK(wiring.running());
    // ---- 20261006 ZJH ⑤ 引用对不上：重装失败点名，对位什么都没装，产线不受影响；状态表仍列出工位并说没有装配 ----
    cfg.vecWorkstations[0].vecPositions[0].strStation = QStringLiteral("不存在的工位");
    w.solution.align = cfg.toJson();
    strErr.clear();
    CHECK_FALSE(wiring.rebuild(true, &strErr));
    INFO("重装失败原因：", strErr.toStdString());
    CHECK(strErr.contains(QStringLiteral("不存在的工位")));
    CHECK_FALSE(w.alignAsm.isActive());
    CHECK_FALSE(wiring.running());
    CHECK(w.assembler.started());
    const QVector<quartz::ui::AlignStationStatus> vec = wiring.status();
    REQUIRE(vec.size() == 1);
    CHECK(vec[0].strWorkstation == QString::fromLatin1(kWs));
    CHECK_FALSE(vec[0].bEngineRunning);
    CHECK(vec[0].strError.contains(QStringLiteral("没有装配")));
    w.alignAsm.stop();
    w.assembler.stopAll();
}

TEST_CASE("P1-6b fnStatus 便宜：只读桥的主线程缓存（注入一份假快照原样反映，引擎快照不变）、一万次远小于 1.5 s；"
          "端到端 FTGT → FOBJ → FACO 之后状态行与引擎快照逐项一致") {
    quartz::ui::AlignBridge bridge;   // 20261006 ZJH 声明在夹具之前（同上）
    E2E w;
    w.makeSolution(false, 0, false);
    w.seedStore();
    quartz::app::AlignWiring wiring(w.solution, asmRegistry(), w.assembler, w.alignAsm, bridge);   // 20261006 ZJH 被测
    wiring.attachStatusListener();    // 20261006 ZJH 装配之前挂：装配时新建的引擎自动带上
    w.assembleAndStart();
    REQUIRE(plcCommand(w.plc, 20, {5}).nR == 0);   // 20261006 ZJH FTGT
    REQUIRE(plcCommand(w.plc, 25, {5}).nR == 0);   // 20261006 ZJH FOBJ
    REQUIRE(plcCommand(w.plc, 30, {1}).nR == 0);   // 20261006 ZJH FACO
    // 20261006 ZJH 引擎先写回复、指令做完才发布快照：PLC 看到回复时快照可能还是上一条，等它发布完
    REQUIRE(waitFor([&] { return w.alignAsm.engine(QString::fromLatin1(kWs))->status().strLastCmd == QStringLiteral("FACO"); }, 3000));
    const AlignEngineStatus es = w.alignAsm.engine(QString::fromLatin1(kWs))->status();   // 20261006 ZJH 引擎快照（对照）
    REQUIRE(es.bHasOutputs);
    // 20261006 ZJH 桥把最后一份投回主线程
    REQUIRE(pumpUntil([&] {
        const quartz::ui::AlignBridgeEntry* p = bridge.find(QString::fromLatin1(kWs));
        return p != nullptr && p->status.nCommandCount == es.nCommandCount;
    }, 3000));
    QVector<quartz::ui::AlignStationStatus> vec = wiring.status();
    REQUIRE(vec.size() == 1);
    const quartz::ui::AlignStationStatus& r = vec[0];
    CHECK(r.strWorkstation == QString::fromLatin1(kWs));
    CHECK(r.bEngineRunning);
    CHECK(r.eLink == quartz::ui::AlignLinkState::Online);
    CHECK(r.strLinkText == QString::fromLatin1(kChannel));
    CHECK(r.nProduct == 0);
    CHECK(r.strLastCommand == QStringLiteral("FACO"));
    CHECK(r.dtLastCommand.isValid());
    CHECK(r.dElapsedMs >= 0.0);
    CHECK(r.bHasResult);
    CHECK(r.bResultOk);
    CHECK(r.nResultCode == 0);
    CHECK(r.strError.isEmpty());
    CHECK(r.bHasOutputs);
    CHECK(r.platformMotion.dX == es.lastOutputs.posePlatformMotion.dX);
    CHECK(r.platformMotion.dY == es.lastOutputs.posePlatformMotion.dY);
    CHECK(r.platformMotion.dD == es.lastOutputs.posePlatformMotion.dDeg);
    CHECK(r.product.dX == es.lastOutputs.poseProduct.dX);
    CHECK(r.axisAbsolute.dD == es.lastOutputs.axisAbsolute.dD);
    CHECK(r.nRound == es.nLastReportTimes);
    // ---- 20261006 ZJH 假快照：桥里换成 FXXX，状态行跟着变而引擎快照还是 FACO——fnStatus 读的是桥缓存，不现取引擎快照（不碰它的状态锁）----
    AlignEngineStatus fake = es;
    fake.strLastCmd = QStringLiteral("FXXX");
    fake.nCommandCount = es.nCommandCount + 100;
    bridge.postStatus(fake);
    REQUIRE(pumpUntil([&] { return bridge.find(QString::fromLatin1(kWs))->status.strLastCmd == QStringLiteral("FXXX"); }, 2000));
    CHECK(wiring.status()[0].strLastCommand == QStringLiteral("FXXX"));
    CHECK(w.alignAsm.engine(QString::fromLatin1(kWs))->status().strLastCmd == QStringLiteral("FACO"));
    // ---- 20261006 ZJH 开销：一万次（界面 500 ms 取一次，相当于一个多小时的量）----
    QElapsedTimer t;
    t.start();
    qsizetype nRows = 0;
    for (int i = 0; i < 10000; ++i) nRows += wiring.status().size();
    const qint64 nMs = t.elapsed();
    MESSAGE("fnStatus x10000 ms = ", nMs);
    CHECK(nRows == 10000);
    CHECK(nMs < 1500);
    w.alignAsm.stop();
    w.assembler.stopAll();
}

TEST_CASE("P1-5b 评审 m1 BV 导入停对位走拆工位同款收尾：在途指令先把失败回给 PLC 再停（不是急停不回复）；导入失败后对位按原样起回来") {
    E2E w;
    w.makeSolution(false, 3, true);   // 20261006 ZJH 位置1 前面三个 1000 ms 的慢节点：FTGT 会在途好几秒
    w.seedStore();
    w.assembleAndStart();
    REQUIRE(waitFor([&] { return peekDwords(w.plc, kB + 48, 1)[0] == 1; }, 5000));   // 20261006 ZJH 心跳到了：引擎在跑
    // 20261006 ZJH BV 目录：手写夹具去掉全部模板目录（没有模板的位置照建工位、只告警——不训练，导入能一路走到「停引擎 → 落盘」）
    QTemporaryDir tmpBv;
    REQUIRE(tmpBv.isValid());
    QString strSrc;   // 20261006 ZJH 夹具目录（从可执行文件目录往上找）
    QDir dirUp(QCoreApplication::applicationDirPath());
    for (int i = 0; i < 8 && strSrc.isEmpty(); ++i) {
        const QString strTry = dirUp.absoluteFilePath(QStringLiteral("tests_data/bv_import/ok"));
        if (QFileInfo::exists(strTry + QStringLiteral("/Config.xml"))) strSrc = strTry;
        else if (!dirUp.cdUp()) break;
    }
    REQUIRE_MESSAGE(!strSrc.isEmpty(), "找不到 tests_data/bv_import/ok");
    const QString strBv = tmpBv.path() + QStringLiteral("/VSConfig");
    QDirIterator itCopy(strSrc, QDir::Files, QDirIterator::Subdirectories);
    while (itCopy.hasNext()) {
        const QString strFile = itCopy.next();
        const QString strTo = strBv + QLatin1Char('/') + QDir(strSrc).relativeFilePath(strFile);
        QDir().mkpath(QFileInfo(strTo).absolutePath());
        REQUIRE(QFile::copy(strFile, strTo));
        QFile::setPermissions(strTo, QFile::ReadOwner | QFile::WriteOwner);
    }
    for (const char* sz : {"WS0/Jobs/001/TargetModels", "WS0/Jobs/001/ObjectModels", "WS0/JobCalibs/001/CalibModels"}) {
        QDir(strBv + QLatin1Char('/') + QString::fromLatin1(sz)).removeRecursively();
    }
    // 20261006 ZJH 运行数据根里 align 是个文件：落盘必失败（导入整批退回，停过的引擎按原样起回来）
    QTemporaryDir tmpRecipes;
    REQUIRE(tmpRecipes.isValid());
    {
        QFile f(tmpRecipes.path() + QStringLiteral("/align"));
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write("not a dir");
    }
    quartz::app::AlignImportOptions opt;
    opt.strRecipesDir = tmpRecipes.path();
    opt.mapCameras.insert(QStringLiteral("WS0#0"), QStringLiteral("SimNew"));   // 20261006 ZJH 生成的位置工位用一台新相机（不与现有工位共用）
    // ---- 20261006 ZJH FTGT 在途时导入 ----
    const quint64 nReqBefore = w.alignAsm.port().requestCount();
    plcSend(w.plc, 20, {5});
    REQUIRE(waitFor([&] { return w.alignAsm.port().requestCount() >= nReqBefore + 2; }, 3000));   // 20261006 ZJH 两个位置都上膛了
    QThread::msleep(200);
    REQUIRE_FALSE(peekDwords(w.plc, kB + 50, 1)[0] == 1);   // 20261006 ZJH 还没回复（慢流程还在跑）
    quartz::ui::AlignImportOutcome out;
    QElapsedTimer t;
    t.start();
    CHECK_FALSE(quartz::app::importBvAlign(strBv, opt, asmRegistry(), &w.solution, &w.alignAsm, &out));
    const qint64 nImportMs = t.elapsed();
    INFO("导入失败原因：", out.strError.toStdString());
    CHECK(out.strError.contains(QStringLiteral("运行数据落盘失败")));
    const PlcSeen seen = plcWait(w.plc, 100);
    REQUIRE(seen.bReplied);         // 20261006 ZJH 停之前把失败回给了 PLC（原来 stop(false) 是急停：停机中不回复，PLC 干等自己的超时）
    CHECK(seen.nCode == 20);
    CHECK(seen.nR == -1);
    CHECK(nImportMs < 2500);        // 20261006 ZJH 中止生效：不等 3 s 的慢流程
    CHECK(w.alignAsm.isRunning());  // 20261006 ZJH 导入失败：停过的引擎按原样起回来
    CHECK(w.assembler.started());   // 20261006 ZJH 产线一直在跑
    pokeDwords(w.plc, kB + 48, {0});
    CHECK(waitFor([&] { return peekDwords(w.plc, kB + 48, 1)[0] == 1; }, 5000));   // 20261006 ZJH 心跳恢复
    w.alignAsm.stop();
    w.assembler.stopAll();
}

// 20261007 ZJH P2-5b：对位接线把手动选点端口、FCPI / 品种动作监听接到每个引擎，D-149 修正开关从对位配置项进引擎选项
namespace {
// 20261007 ZJH 什么都不做的手动选点端口（只核接线）
class NullPickPort final : public IManualPickPort {
public:
    bool beginPick(const ManualPickRequest&, QString*) override { return false; }
    ManualPickState pollPick(quint64, ManualPickResult*) override { return ManualPickState::Cancelled; }
    void cancelPick(quint64) override {}
};
}  // namespace

TEST_CASE("P2-5b D-149 S-HSK-12 UI-14 对位接线：applyVirtualParamsNow（对位配置项，缺省假）进引擎选项；手动选点端口按工位名接到引擎；"
          "PLC 的 FCPI / FPCP 经监听带着工位名交出（P1 原值、源 / 目的品种）") {
    E2E w;
    w.makeSolution(false, 0, false);
    w.seedStore();
    NullPickPort pick;                                   // 20261007 ZJH 端口（活得比接线久：先建）
    QStringList lstAsked;                                // 20261007 ZJH 端口来源被问过的工位名
    std::mutex mtx;                                      // 20261007 ZJH 护事件表（引擎线程上写）
    std::vector<QString> vecEvents;                      // 20261007 ZJH 收到的事件
    w.alignAsm.setManualPickPortProvider([&](const QString& strWs) -> IManualPickPort* { lstAsked << strWs; return &pick; });
    w.alignAsm.setDisplaySwitchListener([&](const QString& strWs, int n) {
        std::lock_guard<std::mutex> l(mtx);
        vecEvents.push_back(QStringLiteral("D %1 %2").arg(strWs).arg(n));
    });
    w.alignAsm.setProductOpListener([&](const QString& strWs, const AlignProductOpEvent& ev) {
        std::lock_guard<std::mutex> l(mtx);
        vecEvents.push_back(QStringLiteral("P %1 %2 %3 %4").arg(strWs).arg(static_cast<int>(ev.eOp)).arg(ev.nSrc).arg(ev.nDst));
        if (ev.pReceipt) ev.pReceipt->complete(true, QString());   // 20261007 ZJH P2 收口 M2：回执（不交引擎等满上限回失败）
    });
    // 20261007 ZJH 缺省：修正开关关
    w.assembleAndStart();
    AlignEngine* pEngine = w.alignAsm.engine(QStringLiteral("WS0"));
    REQUIRE(pEngine != nullptr);
    CHECK_FALSE(pEngine->options().bApplyVirtualParamsNow);
    CHECK(pEngine->manualPickPort() == &pick);
    CHECK(lstAsked.contains(QStringLiteral("WS0")));
    // 20261007 ZJH FCPI P1 = 1（系统里 1 个对位工位）、FPCP 品种 1 → 2
    const PlcSeen r81 = plcCommand(w.plc, 81, {1, 0, 0, 0, 0});
    CHECK(r81.nCode == 81);
    CHECK(r81.nR == 0);
    const PlcSeen r88 = plcCommand(w.plc, 88, {1, 1, 2, 1, 0});
    CHECK(r88.nCode == 88);
    CHECK(r88.nR == 0);
    {
        std::lock_guard<std::mutex> l(mtx);
        REQUIRE(vecEvents.size() == 2);
        CHECK(vecEvents[0] == QStringLiteral("D WS0 1"));
        CHECK(vecEvents[1] == QStringLiteral("P WS0 1 0 1"));   // 20261007 ZJH Copied（1）、源 0、目的 1（0 起）
    }
    w.alignAsm.stop();
    w.assembler.stopAll();
    // 20261007 ZJH 打开修正开关：结构配置变了 → 新引擎带着它，端口照样接上
    AlignConfig cfg = alignConfigOf(false);
    cfg.vecWorkstations[0].options.bApplyVirtualParamsNow = true;
    w.solution.align = cfg.toJson();
    w.assembleAndStart();
    pEngine = w.alignAsm.engine(QStringLiteral("WS0"));
    REQUIRE(pEngine != nullptr);
    CHECK(pEngine->options().bApplyVirtualParamsNow);
    CHECK(pEngine->manualPickPort() == &pick);
    w.alignAsm.stop();
    w.assembler.stopAll();
}

// ============================================================================
// 20261007 ZJH P2 收口评审（M1 / M2 / M3 / M4）
// ============================================================================

namespace {

// 20261007 ZJH 装配告警拼成一段（用例按片段核）
QString warnText(const AlignAssembler& a) { return a.warnings().join(QLatin1Char('\n')); }

// 20261007 ZJH 等 WS0 引擎状态快照里的最近错误码变成 eCode——快照在回复 PLC 之后才发布，PLC 一看到回复就读有竞态（全量第二遍实测一次读到 0）
bool lastErrorBecomes(AlignAssembler& a, AlignErrCode eCode, int nMaxMs = 3000) {
    return waitFor([&] {
        AlignEngine* p = a.engine(QString::fromLatin1(kWs));   // 20261007 ZJH 引擎（没装配为空）
        return p != nullptr && p->status().eLastError == eCode;   // 20261007 ZJH 到了没有
    }, nMaxMs);
}

// 20261007 ZJH 两个位置的场景图（目标在左半、对象在右半；对象在两个位置上下错开）——P2-4a 用例同一套
struct FineScene {
    std::array<FineProduct, 2> arrTgt{FineProduct{60, 120, 150, 130, 101u}, FineProduct{60, 120, 150, 130, 101u}};    // 20261007 ZJH 目标
    std::array<FineProduct, 2> arrObj{FineProduct{360, 132, 150, 130, 202u}, FineProduct{360, 112, 150, 130, 202u}};   // 20261007 ZJH 对象
    std::array<QString, 2> arrImage;                                                                                     // 20261007 ZJH 两张图
    explicit FineScene(const QString& strDir) {
        for (std::size_t k = 0; k < 2; ++k) arrImage[k] = writeFineScene(strDir + QStringLiteral("/cam%1").arg(k), {arrTgt[k], arrObj[k]});
    }
};

// 20261007 ZJH 运行数据里品种 0..2 都写真值标定（切品种后拍照不因缺标定失败）
void seedAllCalib(E2E& w) {
    const AlignConfig cfg = alignConfigOf(false);                                              // 20261007 ZJH 形状
    const AlignWorkstationConfig& ws = cfg.vecWorkstations.front();
    AlignDataStore store(AlignDataStore::dirFor(w.dir.path(), ws.strName), ws.storeShape());
    QString strErr;
    REQUIRE_MESSAGE(store.load(&strErr), strErr.toStdString());
    REQUIRE_MESSAGE(store.ensureProductCount(ws.productCount(cfg.system), &strErr), strErr.toStdString());
    AlignCalibRecord rec = AlignCalibRecord::makeDefault(ws.storeShape());
    for (int k = 0; k < 2; ++k) rec.vecSlots[k].info = w.sim.trueCalib(k, Axis3());
    for (int p = 0; p < 3; ++p) REQUIRE_MESSAGE(store.saveCalib(p, rec, &strErr), strErr.toStdString());
}

// 20261007 ZJH 目标节点分品种：品种 0 = 认得目标的模板，品种 1 = 认不出目标的模板（训练在对象纹理上、只在左半边搜）
void setTargetProducts(E2E& w, const FineScene& sc) {
    namespace bv = quartz::tools::bv;
    for (StationDef& st : w.solution.stations) {
        const std::size_t uk = st.strName == QStringLiteral("位置1") ? 0 : 1;                  // 20261007 ZJH 第几个位置
        for (quartz::vision::FlowNode& n : st.flow.nodes) {
            if (n.strName != QStringLiteral("目标")) continue;                                  // 20261007 ZJH 只改目标节点
            const bv::BvRect rcLeft{0.0, 0.0, 300.0, 480.0};                                    // 20261007 ZJH 左半边
            const QJsonObject oGood = fineNode(n.strName, 101, sc.arrImage[uk], sc.arrTgt[uk], rcLeft).value(QStringLiteral("params")).toObject();   // 20261007 ZJH 认得
            // 20261007 ZJH 认不出：训练框只框对象内部的纹理（不带亮边——亮边两边一样，框进去就认得目标），只在左半边搜
            const FineProduct pInner{sc.arrObj[uk].nX0 + 24, sc.arrObj[uk].nY0 + 24, 100, 80, 0u};   // 20261007 ZJH 对象纹理区里的一块
            const QJsonObject oBad = fineNode(n.strName, 101, sc.arrImage[uk], pInner, rcLeft).value(QStringLiteral("params")).toObject();
            QMap<int, QJsonObject> mapSets;                                                     // 20261007 ZJH 品种模板
            mapSets.insert(0, oGood);
            mapSets.insert(1, oBad);
            n.params.set(QStringLiteral("products"), bv::productsToParamText(mapSets));
        }
    }
}

// 20261007 ZJH 发一条、推着主线程事件循环等回复（界面路径的品种动作要主线程处理）
PlcSeen plcCommandPumped(FakePlc& plc, int nCode, std::array<int, 5> anP, int nMaxMs = 10000) {
    plcSend(plc, nCode, anP);
    PlcSeen s;
    s.bReplied = pumpUntil([&] { return peekDwords(plc, kB + 50, 1)[0] == 1; }, nMaxMs);
    s.nR = peekDwords(plc, kB + 54, 1)[0];
    return s;
}

}  // namespace

TEST_CASE("P2 收口 M1 虚拟对象 Mark 节点登记待命：拍目标时没训练的虚拟对象节点收到待命——工位引擎口径失败轮次不涨、不训练；示教拍它时照常请求（报未训练）") {
    E2E w;
    const FineScene sc(w.dir.path());
    makeFineSolution(w, 101, sc.arrImage, sc.arrTgt, sc.arrObj, true);                         // 20261007 ZJH 带「虚拟」节点
    w.seedStore();
    w.alignAsm.setPortOptions(AlignPortOptions());                                             // 20261007 ZJH 键名用缺省（BV 粗定位节点的输出名）
    QString strErr;
    REQUIRE_MESSAGE(w.assembler.build(w.solution, w.camTemplate, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(w.alignAsm.build(w.solution, w.assembler, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(w.assembler.startAll(&strErr), strErr.toStdString());
    // 20261007 ZJH 端口登记了虚拟对象节点（待命名单）
    CHECK(w.alignAsm.port().stationMarkNodes().value(QStringLiteral("位置1")).contains(QStringLiteral("虚拟")));
    quartz::vision::StationRunner* pRun = w.assembler.runner(QStringLiteral("位置1"));
    REQUIRE(pRun != nullptr);
    const quint64 nNotOkBefore = pRun->stats().nNotOk;                                         // 20261007 ZJH 引擎口径的失败轮次
    PosRequest req;                                                                            // 20261007 ZJH 拍目标
    req.nPosition = 0;
    req.strStation = QStringLiteral("位置1");
    req.strMarkNode = QStringLiteral("目标");
    QVector<PosResult> vecRes;
    for (int i = 0; i < 3; ++i) {                                                              // 20261007 ZJH 拍三次
        REQUIRE_MESSAGE(w.alignAsm.port().snapAndSearch({req}, &vecRes, g_bNoStop, 3000, &strErr), strErr.toStdString());
        REQUIRE(vecRes.size() == 1);
        CHECK(vecRes[0].bOk);
    }
    CHECK(pRun->stats().nNotOk == nNotOkBefore);                                               // 20261007 ZJH 修前虚拟节点每拍都跑、报未训练，这里涨 3
    // 20261007 ZJH 示教拍虚拟对象：照常请求它（不待命）——没训练就如实报未训练
    req.strMarkNode = QStringLiteral("虚拟");
    w.alignAsm.port().snapAndSearch({req}, &vecRes, g_bNoStop, 3000, &strErr);
    REQUIRE(vecRes.size() == 1);
    CHECK(vecRes[0].eSnap == PosSnapStatus::Ok);
    CHECK_FALSE(vecRes[0].bOk);
    CHECK(vecRes[0].strErr.contains(QStringLiteral("Err:")));
    w.assembler.stopAll();
}

TEST_CASE("P2 收口 M3 D-058 订正：方式 7 的品种、BV 粗定位节点是 101（只出 aux0）——装配成功并告警点名（工位 / 品种 / 位置 / 节点 / 缺的键 / 3003）；"
          "运行期该位置拍照按端口拒绝记 3003 回失败") {
    E2E w;
    const FineScene sc(w.dir.path());
    makeFineSolution(w, 101, sc.arrImage, sc.arrTgt, sc.arrObj);
    w.seedStore();
    setProductMode(w.dir.path(), Align2v2Mode::AuxPosCenter);                                  // 20261007 ZJH 品种 0 方式 7（两侧都要 aux0 | aux1）
    w.alignAsm.setPortOptions(AlignPortOptions());
    QString strErr;
    REQUIRE_MESSAGE(w.assembler.build(w.solution, w.camTemplate, &strErr), strErr.toStdString());
    strErr.clear();
    CHECK_MESSAGE(w.alignAsm.build(w.solution, w.assembler, &strErr), strErr.toStdString());   // 20261007 ZJH 修前整份拒装
    CHECK(w.alignAsm.isActive());
    const QString strWarn = warnText(w.alignAsm);                                              // 20261007 ZJH 告警
    INFO("告警：", strWarn.toStdString());
    CHECK(strWarn.contains(QStringLiteral("WS0")));
    CHECK(strWarn.contains(QStringLiteral("品种 1")));
    CHECK(strWarn.contains(QStringLiteral("位置 1")));
    CHECK(strWarn.contains(QStringLiteral("对象")));
    CHECK(strWarn.contains(QStringLiteral("101")));
    CHECK(strWarn.contains(QStringLiteral("aux1x")));                                          // 20261007 ZJH 缺的键
    CHECK(strWarn.contains(QStringLiteral("3003")));                                           // 20261007 ZJH 如实后果
    if (!w.alignAsm.isActive()) return;                                                        // 20261007 ZJH 修前到这里为止
    REQUIRE_MESSAGE(w.assembler.startAll(&strErr), strErr.toStdString());
    REQUIRE_MESSAGE(w.alignAsm.start(&strErr), strErr.toStdString());
    const PlcSeen ftgt = plcCommand(w.plc, 20, {5});                                           // 20261007 ZJH FTGT：要 aux0 | aux1，101 不出 aux1
    REQUIRE(ftgt.bReplied);
    CHECK(ftgt.nR != 0);
    CHECK(lastErrorBecomes(w.alignAsm, AlignErrCode::CameraGrabFailed));                     // 20261007 ZJH 3003
    w.alignAsm.stop();
    w.assembler.stopAll();
}

TEST_CASE("P2 收口 M3 D-058 不出辅助点的别的节点类型仍硬拒，但只拒该 BV 工位：WS0（计算节点、方式 7）不装配并点名，WS1（方式 0）照常装配、FTGT 照回") {
    E2E w;
    w.makeSolution(false, 0, false);                                                           // 20261007 ZJH 位置1 / 位置2（WS0）
    // 20261007 ZJH 再加两个位置工位给 WS1（同一组 Mark）
    for (int k = 0; k < 2; ++k) {
        QJsonArray nodes;
        nodes << calcNode(QStringLiteral("目标"), w.arrTarget[static_cast<std::size_t>(k)]);
        nodes << calcNode(QStringLiteral("对象"), w.arrObject[static_cast<std::size_t>(k)]);
        w.solution.stations.push_back(posStation(k == 0 ? QStringLiteral("位置3") : QStringLiteral("位置4"), k == 0 ? QStringLiteral("CamC") : QStringLiteral("CamD"), nodes));
    }
    AlignConfig cfg = alignConfigOf(false);                                                    // 20261007 ZJH WS0
    AlignWorkstationConfig ws1 = cfg.vecWorkstations.front();                                  // 20261007 ZJH WS1：同形、基址 300、位置 3 / 4
    ws1.strName = QStringLiteral("WS1");
    ws1.nBvIndex = 1;                                                                          // 20261007 ZJH BV 全局平台序号不能重
    ws1.comm.nRegAddress = 300;
    ws1.vecPositions[0].strStation = QStringLiteral("位置3");
    ws1.vecPositions[1].strStation = QStringLiteral("位置4");
    cfg.vecWorkstations.push_back(ws1);
    w.solution.align = cfg.toJson();
    w.seedStore();
    setProductMode(w.dir.path(), Align2v2Mode::AuxPosCenter);                                  // 20261007 ZJH WS0 品种 0 方式 7
    {
        AlignDataStore store(AlignDataStore::dirFor(w.dir.path(), QStringLiteral("WS1")), ws1.storeShape());   // 20261007 ZJH WS1 的运行数据
        QString e;
        REQUIRE_MESSAGE(store.load(&e), e.toStdString());
        REQUIRE_MESSAGE(store.ensureProductCount(ws1.productCount(cfg.system), &e), e.toStdString());
        AlignCalibRecord rec = AlignCalibRecord::makeDefault(ws1.storeShape());
        for (int k = 0; k < 2; ++k) rec.vecSlots[k].info = w.sim.trueCalib(k, Axis3());
        REQUIRE_MESSAGE(store.saveCalib(0, rec, &e), e.toStdString());
    }
    QString strErr;
    REQUIRE_MESSAGE(w.assembler.build(w.solution, w.camTemplate, &strErr), strErr.toStdString());
    strErr.clear();
    CHECK_MESSAGE(w.alignAsm.build(w.solution, w.assembler, &strErr), strErr.toStdString());   // 20261007 ZJH 修前 WS0 一拒、整份清空
    CHECK(w.alignAsm.engine(QStringLiteral("WS0")) == nullptr);                                // 20261007 ZJH WS0 没装
    CHECK(w.alignAsm.engine(QStringLiteral("WS1")) != nullptr);                                // 20261007 ZJH WS1 照装
    const QString strWarn = warnText(w.alignAsm);
    INFO("告警：", strWarn.toStdString());
    CHECK(strWarn.contains(QStringLiteral("WS0")));
    CHECK(strWarn.contains(QStringLiteral("aux0..aux1")));
    if (w.alignAsm.engine(QStringLiteral("WS1")) == nullptr) return;                           // 20261007 ZJH 修前到这里为止
    REQUIRE_MESSAGE(w.assembler.startAll(&strErr), strErr.toStdString());
    REQUIRE_MESSAGE(w.alignAsm.start(&strErr), strErr.toStdString());
    plcSendAt(w.plc, 300, 20, {5, 0, 0, 0, 0});                                                // 20261007 ZJH WS1 的 FTGT
    std::int32_t nR = -99;
    REQUIRE(plcWaitAt(w.plc, 300, 8000, &nR));
    CHECK(nR == 0);
    w.alignAsm.stop();
    w.assembler.stopAll();
}

TEST_CASE("P2 收口 M4 取图变换是位置级的：同一位置工位里各定位节点的变换不一致——装配点名拒绝该 BV 工位（配置错误）；一致时照装") {
    E2E w;
    const FineScene sc(w.dir.path());
    makeFineSolution(w, 101, sc.arrImage, sc.arrTgt, sc.arrObj);
    w.seedStore();
    w.alignAsm.setPortOptions(AlignPortOptions());
    // 20261007 ZJH 手改 JSON：位置1 的目标节点转 90°、对象节点没转
    const auto fnRotate = [&](const QString& strNode) {
        for (StationDef& st : w.solution.stations) {
            if (st.strName != QStringLiteral("位置1")) continue;                                // 20261007 ZJH 只改位置1
            for (quartz::vision::FlowNode& n : st.flow.nodes) {
                if (n.strName == strNode) n.params.set(QStringLiteral("rotation"), QStringLiteral("90"));
            }
        }
    };
    fnRotate(QStringLiteral("目标"));
    QString strErr;
    REQUIRE_MESSAGE(w.assembler.build(w.solution, w.camTemplate, &strErr), strErr.toStdString());
    strErr.clear();
    w.alignAsm.build(w.solution, w.assembler, &strErr);
    CHECK(w.alignAsm.engine(QString::fromLatin1(kWs)) == nullptr);                             // 20261007 ZJH 修前照装
    const QString strWarn = warnText(w.alignAsm) + strErr;
    INFO("告警：", strWarn.toStdString());
    CHECK(strWarn.contains(QStringLiteral("位置1")));
    CHECK(strWarn.contains(QStringLiteral("rotation")));
    CHECK(strWarn.contains(QStringLiteral("目标")));
    CHECK(strWarn.contains(QStringLiteral("对象")));
    w.alignAsm.discard();
    // 20261007 ZJH 对象节点也转 90°：一致，照装
    fnRotate(QStringLiteral("对象"));
    REQUIRE_MESSAGE(w.assembler.build(w.solution, w.camTemplate, &strErr), strErr.toStdString());
    strErr.clear();
    CHECK_MESSAGE(w.alignAsm.build(w.solution, w.assembler, &strErr), strErr.toStdString());
    CHECK(w.alignAsm.engine(QString::fromLatin1(kWs)) != nullptr);
    w.alignAsm.discard();
}

TEST_CASE("P2 收口 M2 FPCP / FPEP 等定位模板同步（界面路径：主线程晚 200 ms 才处理品种动作）——FPCP 品种 1 → 2 后紧接 FSPC 2 + FTGT 用的是新模板；"
          "FPEP 清当前品种后紧接 FTGT 报未训练（2011）") {
    E2E w;
    const FineScene sc(w.dir.path());
    makeFineSolution(w, 101, sc.arrImage, sc.arrTgt, sc.arrObj);
    setTargetProducts(w, sc);                                                                  // 20261007 ZJH 目标节点分品种：0 认得、1 认不出
    seedAllCalib(w);
    w.alignAsm.setPortOptions(AlignPortOptions());
    QObject ctx;                                                                               // 20261007 ZJH 主线程上下文（投递目标）
    std::atomic<int> nApplied{0};                                                              // 20261007 ZJH 主线程处理完几次
    // 20261007 ZJH 同步器（主线程上用：改节点参数 → 热更新到工位 → 回执带应用探针）
    quartz::app::AlignProductOpSyncer syncer(w.solution, asmRegistry(), w.assembler, [&w](const QString& s) { return w.alignAsm.store(s); });
    // 20261007 ZJH 组合根同款：监听只投递到主线程；主线程忙 200 ms 才处理（品种动作 → 编辑器改节点参数 → 热更新到工位 → 回执）
    w.alignAsm.setProductOpListener([&](const QString& strWs, const AlignProductOpEvent& ev) {
        QMetaObject::invokeMethod(&ctx, [&, strWs, ev] {
            QTimer::singleShot(200, &ctx, [&, strWs, ev] {
                syncer.apply(strWs, ev);                                                       // 20261007 ZJH 同步 + 回执
                ++nApplied;
            });
        }, Qt::QueuedConnection);
    });
    w.assembleAndStart();
    w.assembler.bindSolution(w.solution);                                                      // 20261007 ZJH 方案改参热更新到工位（组合根同款）
    REQUIRE(plcCommandPumped(w.plc, 20, {5, 0, 0, 0, 0}).nR == 0);                             // 20261007 ZJH 品种 1（下标 0）认得
    REQUIRE(plcCommandPumped(w.plc, 5, {2, 0, 0, 0, 0}).nR == 0);                              // 20261007 ZJH FSPC 品种 2
    CHECK(plcCommandPumped(w.plc, 20, {5, 0, 0, 0, 0}).nR != 0);                               // 20261007 ZJH 品种 2 认不出（场景确实分得开）
    REQUIRE(plcCommandPumped(w.plc, 5, {1, 0, 0, 0, 0}).nR == 0);                              // 20261007 ZJH 回品种 1
    // ---- 20261007 ZJH ① FPCP 品种 1 → 2，紧接 FSPC 2 + FTGT ----
    const PlcSeen fpcp = plcCommandPumped(w.plc, 88, {1, 0, 2, 0, 0});
    REQUIRE(fpcp.bReplied);
    CHECK(fpcp.nR == 0);
    REQUIRE(plcCommandPumped(w.plc, 5, {2, 0, 0, 0, 0}).nR == 0);
    const PlcSeen ftgt2 = plcCommandPumped(w.plc, 20, {5, 0, 0, 0, 0});
    INFO("FTGT err: ", w.alignAsm.engine(QString::fromLatin1(kWs))->status().strLastError.toStdString());
    CHECK(ftgt2.nR == 0);                                                                      // 20261007 ZJH 修前模板还没拷过来
    // ---- 20261007 ZJH ② 回品种 1，FPEP 清品种 1（当前）后紧接 FTGT：报未训练 ----
    REQUIRE(plcCommandPumped(w.plc, 5, {1, 0, 0, 0, 0}).nR == 0);
    REQUIRE(plcCommandPumped(w.plc, 87, {1, 0, 0, 0, 0}).bReplied);
    const PlcSeen ftgt1 = plcCommandPumped(w.plc, 20, {5, 0, 0, 0, 0});
    CHECK(ftgt1.nR != 0);
    CHECK(lastErrorBecomes(w.alignAsm, AlignErrCode::TargetSearchToolInvalid));              // 20261007 ZJH 2011
    pumpUntil([&] { return nApplied.load() >= 2; }, 3000);                                     // 20261007 ZJH 收尾：等挂着的处理跑完
    w.alignAsm.stop();
    w.assembler.stopAll();
}

TEST_CASE("P2 收口 M2 FPCP 等回执超时 / 同步失败：监听收了不处理——超过上限按失败回 PLC、记 2022；监听说同步失败同样回失败并点名；"
          "状态桥带回执投递、主线程按票号取") {
    E2E w;
    w.makeSolution(false, 0, false);
    w.seedStore();
    AlignEngineOptions eo;                                                                     // 20261007 ZJH 节拍调短 + 回执上限 300 ms
    eo.nStartupDelayMs = 0;
    eo.nPollIdleMs = 5;
    eo.nAfterCommandMs = 1;
    eo.nWatchdogPeriodMs = 0;
    eo.nProductOpAckTimeoutMs = 300;
    w.alignAsm.setEngineOptions(eo);
    std::atomic<int> nMode{0};                                                                 // 20261007 ZJH 0 = 收了不处理；1 = 说同步失败
    w.alignAsm.setProductOpListener([&](const QString&, const AlignProductOpEvent& ev) {
        if (nMode.load() == 1 && ev.pReceipt) ev.pReceipt->complete(false, QStringLiteral("nodeX broken"));   // 20261007 ZJH 同步失败
    });
    w.assembleAndStart();
    QElapsedTimer t;
    t.start();
    const PlcSeen r1 = plcCommand(w.plc, 88, {1, 0, 2, 0, 0});                                // 20261007 ZJH FPCP 品种 1 → 2
    REQUIRE(r1.bReplied);
    CHECK(r1.nR != 0);                                                                         // 20261007 ZJH 修前恒回成功
    CHECK(t.elapsed() >= 300);                                                                 // 20261007 ZJH 等满上限才回
    CHECK(lastErrorBecomes(w.alignAsm, AlignErrCode::ProductCopyFailed));                    // 20261007 ZJH 2022
    CHECK(w.alignAsm.engine(QString::fromLatin1(kWs))->status().strLastError.contains(QStringLiteral("300")));
    nMode = 1;
    const PlcSeen r2 = plcCommand(w.plc, 87, {2, 0, 0, 0, 0});                                // 20261007 ZJH FPEP 品种 2
    REQUIRE(r2.bReplied);
    CHECK(r2.nR != 0);
    CHECK(lastErrorBecomes(w.alignAsm, AlignErrCode::ProductEmptyFailed));                   // 20261007 ZJH 2020
    CHECK(w.alignAsm.engine(QString::fromLatin1(kWs))->status().strLastError.contains(QStringLiteral("nodeX broken")));
    w.alignAsm.stop();
    w.assembler.stopAll();
    // 20261007 ZJH 状态桥：带回执的投递按票号存、信号带票号，主线程取一次（再取为空）
    quartz::ui::AlignBridge bridge;
    quint64 nTicketSeen = 0;                                                                   // 20261007 ZJH 主线程收到的票号
    QObject::connect(&bridge, &quartz::ui::AlignBridge::productOpRequested, [&](const QString&, int, int, int, quint64 n) { nTicketSeen = n; });
    AlignProductOpEvent ev;
    ev.eOp = AlignProductOp::Copied;
    ev.nSrc = 0;
    ev.nDst = 1;
    ev.pReceipt = std::make_shared<AlignProductOpReceipt>();
    std::thread th([&] { bridge.postProductOp(QStringLiteral("WS0"), ev); });                 // 20261007 ZJH 扮引擎线程
    th.join();
    REQUIRE(pumpUntil([&] { return nTicketSeen != 0; }, 2000));
    const auto pGot = bridge.takeProductOpReceipt(nTicketSeen);                                // 20261007 ZJH 取
    CHECK(pGot == ev.pReceipt);
    CHECK(bridge.takeProductOpReceipt(nTicketSeen) == nullptr);                                // 20261007 ZJH 取过了
}

TEST_CASE("P2 收口 M2 无头模式同步品种动作（D-213，订正 D-142）：监听在引擎线程上直接改节点参数并交回执——FPCP 品种 1 → 2 后紧接 FSPC 2 + FTGT 用新模板；"
          "没接监听（修前无头）模板不跟着拷") {
    E2E w;
    const FineScene sc(w.dir.path());
    makeFineSolution(w, 101, sc.arrImage, sc.arrTgt, sc.arrObj);
    setTargetProducts(w, sc);                                                                  // 20261007 ZJH 目标节点分品种：0 认得、1 认不出
    seedAllCalib(w);
    w.alignAsm.setPortOptions(AlignPortOptions());
    w.assembleAndStart();
    w.assembler.bindSolution(w.solution);                                                      // 20261007 ZJH 方案改参热更新到工位（无头同款）
    // ---- 20261007 ZJH ① 没接监听：FPCP 回成功，但品种 2 的模板没拷过来（修前无头的样子）----
    REQUIRE(plcCommand(w.plc, 88, {1, 0, 2, 0, 0}).nR == 0);
    REQUIRE(plcCommand(w.plc, 5, {2, 0, 0, 0, 0}).nR == 0);
    CHECK(plcCommand(w.plc, 20, {5, 0, 0, 0, 0}).nR != 0);                                    // 20261007 ZJH 还是认不出的那份
    REQUIRE(plcCommand(w.plc, 5, {1, 0, 0, 0, 0}).nR == 0);
    w.alignAsm.stop();
    w.assembler.stopAll();
    // ---- 20261007 ZJH ② 无头接法：同步器直接挂在监听上（引擎线程上改方案、回执带应用探针）----
    quartz::app::AlignProductOpSyncer syncer(w.solution, asmRegistry(), w.assembler, [&w](const QString& s) { return w.alignAsm.store(s); });
    w.alignAsm.setProductOpListener([&syncer](const QString& strWs, const AlignProductOpEvent& ev) { syncer.apply(strWs, ev); });
    w.assembleAndStart();
    w.assembler.bindSolution(w.solution);
    REQUIRE(plcCommand(w.plc, 88, {1, 0, 2, 0, 0}).nR == 0);                                  // 20261007 ZJH FPCP 品种 1 → 2
    REQUIRE(plcCommand(w.plc, 5, {2, 0, 0, 0, 0}).nR == 0);                                   // 20261007 ZJH FSPC 2
    const PlcSeen ftgt = plcCommand(w.plc, 20, {5, 0, 0, 0, 0});                               // 20261007 ZJH FTGT
    INFO("FTGT err: ", w.alignAsm.engine(QString::fromLatin1(kWs))->status().strLastError.toStdString());
    CHECK(ftgt.nR == 0);                                                                       // 20261007 ZJH 用的是拷过来的模板
    w.alignAsm.stop();
    w.assembler.stopAll();
}

TEST_CASE("P2 收口 m4「品种模板」外层三处实现统一到 abi：界面写出 / 导入写出逐字相同、空表写空串、空白当空表、上限一处定义") {
    QMap<int, QJsonObject> mapSets;                                                            // 20261007 ZJH 两个品种（下标 10 与 2：键按字符串序写出）
    mapSets.insert(10, QJsonObject{{QStringLiteral("mode"), QStringLiteral("region")}});
    mapSets.insert(2, QJsonObject{{QStringLiteral("mode"), QStringLiteral("shape")}});
    const QString strUi = quartz::ui::bvProductsText(mapSets);                                 // 20261007 ZJH 界面写出
    const QString strImport = quartz::tools::bv::productsToParamText(mapSets);                 // 20261007 ZJH 导入写出
    CHECK(strUi == strImport);                                                                 // 20261007 ZJH 逐字相同（插件按原文判「没变」）
    quartz::ui::BvProductSets back;                                                            // 20261007 ZJH 读回
    QString strErr;
    REQUIRE(quartz::ui::bvParseProducts(strUi, &back, &strErr));
    CHECK(back == mapSets);                                                                    // 20261007 ZJH 往返不变
    CHECK(quartz::ui::bvProductsText({}).isEmpty());                                           // 20261007 ZJH 空表 = 空串
    CHECK(quartz::tools::bv::productsToParamText({}).isEmpty());                               // 20261007 ZJH 导入同口径（修前写 "{}"）
    REQUIRE(quartz::ui::bvParseProducts(QStringLiteral("  "), &back, &strErr));                // 20261007 ZJH 空白 = 空表
    CHECK(back.isEmpty());
    CHECK_FALSE(quartz::ui::bvParseProducts(QStringLiteral("{\"01\":{}}"), &back, &strErr));   // 20261007 ZJH 不规范的键拒
    CHECK_FALSE(quartz::ui::bvParseProducts(QStringLiteral("{\"9999\":{}}"), &back, &strErr));  // 20261007 ZJH 越上限拒
    CHECK(quartz::tools::bv::kBvMaxProductIndex == quartz::abi::bvproducts::kMaxProductIndex);  // 20261007 ZJH 一处定义
    CHECK(quartz::abi::bvproducts::kMaxProductIndex == 9998);
}

TEST_CASE("Q6-T3 位置端口诊断拍照：两个位置照常拿到坐标，但位置工位一条记录都不发布；随后的普通拍照照旧发布") {
    E2E w;
    w.makeSolution(true, 0, false);
    w.seedStore();
    QMutex mutexPub;
    QHash<QString, int> mapPublished;   // 20261012 ZJH 工位 → 发布了几条
    QString strErr;
    REQUIRE_MESSAGE(w.assembler.build(w.solution, w.camTemplate, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(w.alignAsm.build(w.solution, w.assembler, &strErr), strErr.toStdString());
    // 20261012 ZJH 发布回调挂在 build 之后：setPublisher 只接到已经建好的工位运行器上
    w.assembler.setPublisher([&](const quartz::vision::RunRecord& r) {
        QMutexLocker l(&mutexPub);
        mapPublished[r.strStation] += 1;
    });
    REQUIRE_MESSAGE(w.assembler.startAll(&strErr), strErr.toStdString());
    AssemblerPositionPort& port = w.alignAsm.port();
    auto fnSnap = [&](bool bDiag) {
        QVector<PosRequest> vecReq;
        for (int k = 0; k < 2; ++k) {
            PosRequest req;
            req.nPosition = k;
            req.strStation = (k == 0) ? QStringLiteral("位置1") : QStringLiteral("位置2");
            req.strMarkNode = QStringLiteral("目标");
            req.bDiagnostic = bDiag;
            vecReq << req;
        }
        QVector<PosResult> vecRes;
        const std::atomic<bool> bStop{false};
        REQUIRE_MESSAGE(port.snapAndSearch(vecReq, &vecRes, bStop, 1000, &strErr), strErr.toStdString());
        REQUIRE(vecRes.size() == 2);
        for (int k = 0; k < 2; ++k) {
            CHECK(vecRes[k].eSnap == PosSnapStatus::Ok);
            CHECK(vecRes[k].bOk);
            CHECK(vecRes[k].dX == doctest::Approx(w.arrTarget[static_cast<std::size_t>(k)].dX).epsilon(1e-12));
        }
    };
    fnSnap(true);
    QThread::msleep(300);   // 20261012 ZJH 给发布一点时间（不该有）
    {
        QMutexLocker l(&mutexPub);
        CHECK(mapPublished.value(QStringLiteral("位置1")) == 0);
        CHECK(mapPublished.value(QStringLiteral("位置2")) == 0);
    }
    fnSnap(false);   // 20261012 ZJH 对照：普通拍照照旧发布
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < 3000) {
        {
            QMutexLocker l(&mutexPub);
            if (mapPublished.value(QStringLiteral("位置1")) >= 1 && mapPublished.value(QStringLiteral("位置2")) >= 1) break;
        }
        QThread::msleep(10);
    }
    {
        QMutexLocker l(&mutexPub);
        CHECK(mapPublished.value(QStringLiteral("位置1")) == 1);
        CHECK(mapPublished.value(QStringLiteral("位置2")) == 1);
    }
    w.assembler.stopAll();
}

// 20261027 ZJH A2-a2b：端口取角度的键——请求给了用请求的（找顶点 = dir），没给用端口缺省 angle
TEST_CASE("A2-a2b port angle key: the request's key wins, otherwise the port default") {
    quartz::align::PosRequest rq;
    quartz::app::AlignPortKeys keys;
    CHECK(quartz::app::alignAngleKeyFor(rq, keys) == QStringLiteral("angle"));
    rq.strAngleKey = QStringLiteral("dir");
    CHECK(quartz::app::alignAngleKeyFor(rq, keys) == QStringLiteral("dir"));
    // 20261027 ZJH 端到端：真端口按请求的键取角度（这里借 x 的键 value1：角度读回 = x）；不带键照旧取 value3
    E2E w;
    w.makeSolution(true, 0, false);
    w.seedStore();
    QString strErr;
    REQUIRE_MESSAGE(w.assembler.build(w.solution, w.camTemplate, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(w.alignAsm.build(w.solution, w.assembler, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(w.assembler.startAll(&strErr), strErr.toStdString());
    AssemblerPositionPort& port = w.alignAsm.port();
    for (int nKey = 0; nKey < 2; ++nKey) {
        PosRequest req;
        req.nPosition = 0;
        req.strStation = QStringLiteral("位置1");
        req.strMarkNode = QStringLiteral("目标");
        if (nKey == 1) req.strAngleKey = QStringLiteral("value1");
        QVector<PosResult> vecRes;
        const std::atomic<bool> bStop{false};
        REQUIRE_MESSAGE(port.snapAndSearch({req}, &vecRes, bStop, 1000, &strErr), strErr.toStdString());
        REQUIRE(vecRes.size() == 1);
        REQUIRE(vecRes[0].bOk);
        const MarkPx& m = w.arrTarget[0];
        CHECK(vecRes[0].dAngleDeg == doctest::Approx(nKey == 1 ? m.dX : m.dAngle).epsilon(1e-12));
    }
    w.assembler.stopAll();
}
