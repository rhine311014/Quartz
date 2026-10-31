// 20261006 ZJH BetterVision 对位复刻 P2-3：虚拟对象 Mark 与位置虚拟的引擎用例。
// 夹具：AlignEngineRig（B=100、指数 3/3/3）+ FakePositionPort / VirtualXydPlatform（真值标定、不加噪声；虚拟对象节点 "V" 看产品上的另一组特征）。
// 覆盖：
//   ① FVAS（03 §2.26、S-REG-05：P1 原值不减 1，≠0 开）改品种并立即落盘，回 [58, R]，合帧下仍分体写（03 §1.2.4「总是」）；
//   ② FVPC（03 §2.45、S-REG-05：模式越出 0..4 归 0）系统开时改两侧模式、任一开着读 B+22 两组 XY 当产品尺寸；系统关只读尺寸；
//      读尺寸失败回 FVPC 自己的失败（X-26【修】）；
//   ③ 位置码 11 的虚拟子集（03 §1.4 表码 11、§1.7）只在 FTGT / FTGC / FOBJ / FOBC 生效；FACO 判「已拍好」按实拍子集；
//      闭环拍对象按虚拟子集，X-33【修】系统开、品种没开时拍前半；
//   ④ L3：位置虚拟 8 相机（Case3，补角点 → 4v4）FAAL 收敛、四个对象角（含没拍的两角）对准四个目标角；FACO 走一步即对准；
//      FAFO（目标固定补偿求取）在位置虚拟下与 FACO 自洽（偏差 0）；
//   ⑤ L3：虚拟对象 Mark（2v2 不分离）示教（拍对象 / 拍虚拟对象 / 求偏移 / 存偏移）→ FAAL 收敛，虚拟 Mark 对准目标；FVAS 关掉后对的是实 Mark；
//   ⑥ 分派与拒绝：不分离开位置虚拟总开关、分离非 8 位开位置虚拟、分离 8 位开虚拟对象 Mark——对位回失败并记码；
//   ⑦ 标定后的虚拟位置拷贝（02 §2.3.12）：FCLB 对象位置 1 标定后槽 2 = 槽 0；系统开虚拟模式时不做自动拷贝；
//   ⑧ D-149：FVAS 的使能与 FVPC 读入的尺寸照 BV 只落盘、对位工具重载（启动 / 切品种）才换；修正开关 bApplyVirtualParamsNow 打开立即生效；
//   ⑨ 20261007 ZJH 评审修正：M1 品种页改参即重载对位工具（下一条 FACO 用新值）；m1 存偏移的扩展号越界一项不写、回失败；
//      m5 位置虚拟只在 8 位生效（分离 4 位不做标定虚拟拷贝、闭环与码 11 按普通口径拍对象）。
#include <doctest/doctest.h>
#include "AlignEngineSimSupport.h"
#include "AlignConfig.h"          // 20261007 ZJH 评审 M1：品种页用的方案 align 段
#include "AlignPageModel.h"       // 20261007 ZJH 评审 M1：运行中经品种页改参
#include "AlignSpecialOffset.h"   // computeTargetFixOffset：FAFO 期望值
#include "AlignVirtual.h"         // 期望值：求偏移 / 补角点
#include "PermGuard.h"            // 20261007 ZJH 评审 M1：品种页要「对位设置」权限
#include "Solution.h"             // 20261007 ZJH 评审 M1：内存版方案
#include <QJsonValue>             // 20261007 ZJH 评审 M1：品种页写的值
#include <QThread>
#include <array>
#include <cmath>
#include <cstdint>
#include <set>
#include <vector>

using namespace quartz::align;
using quartz::test::AlignEngineRig;
using quartz::test::BvMemoryIo;
using quartz::test::FakePositionPort;
using quartz::test::PlcReply;
using quartz::test::VirtualXydPlatform;

namespace {

constexpr int kB = AlignEngineRig::kB;   // 20261006 ZJH 基址 100

// 20261006 ZJH 物理量 → PLC 整数（指数 3）
std::int32_t ints(double v) {
    return static_cast<std::int32_t>(std::lround(v * 1000.0));
}

// 20261006 ZJH 起引擎（失败把原因打出来）
void startV(AlignEngineRig& rig) {
    QString strErr;   // 20261006 ZJH 原因
    const bool bOk = rig.start(&strErr);
    INFO("start: ", strErr.toStdString());
    REQUIRE(bOk);
}

// 20261006 ZJH 真值标定写进品种 0：全部结果槽按位置 c mod N 的真值（基准轴位 0）
void seedCalibV(AlignEngineRig& rig, VirtualXydPlatform& sim) {
    REQUIRE(rig.prepareStore());
    AlignCalibRecord rec = AlignCalibRecord::makeDefault(rig.ws.storeShape());   // 20261006 ZJH 缺省标定记录
    const int nN = rig.ws.nPositionNum;                                          // 20261006 ZJH 位置数
    for (int c = 0; c < static_cast<int>(rec.vecSlots.size()); ++c) {
        rec.vecSlots[c].info = sim.trueCalib(c % nN, Axis3());
    }
    QString e;   // 20261006 ZJH 报错
    REQUIRE(rig.store->saveCalib(0, rec, &e));
}

// 20261006 ZJH 搭世界：真值标定、挂脚本 PLC 与计算端口、写当前轴位、起引擎
void worldV(AlignEngineRig& rig, VirtualXydPlatform& sim) {
    rig.opts.nCalibMoveSettleMs = 0;     // 20261006 ZJH 不等
    rig.opts.nCalibRefineSettleMs = 0;   // 20261006 ZJH 不等
    rig.opts.nMmvaTimeoutMs = 3000;      // 20261006 ZJH 出错别卡 30 s
    seedCalibV(rig, sim);
    sim.attach(rig.io, rig.port);
    sim.publishAxes(rig.io);
    startV(rig);
}

// 20261006 ZJH 防撞限位放宽到 ±50（缺省 ±5 mm / 度挡住「实 Mark 搬去虚拟目标」这类约 8 mm 的偏差）
void wideLimitV(AlignEngineRig& rig) {
    rig.ws.options.moveLimit.dMaxX = 50.0;    // 20261006 ZJH X 上限
    rig.ws.options.moveLimit.dMaxY = 50.0;    // 20261006 ZJH Y 上限
    rig.ws.options.moveLimit.dMaxD = 50.0;    // 20261006 ZJH D 上限
    rig.ws.options.moveLimit.dMinX = -50.0;   // 20261006 ZJH X 下限
    rig.ws.options.moveLimit.dMinY = -50.0;   // 20261006 ZJH Y 下限
    rig.ws.options.moveLimit.dMinD = -50.0;   // 20261006 ZJH D 下限
}

// 20261006 ZJH 品种 0 的精度与最多次数
void setPrecisionV(AlignEngineRig& rig, double dEps, int nMaxTimes) {
    REQUIRE(rig.editProduct(0, [&](AlignProduct& p) {
        p.precision.dX = dEps;
        p.precision.dY = dEps;
        p.precision.dD = dEps;
        p.precision.nMaxTimes = nMaxTimes;
    }));
}

// 20261006 ZJH 分离 8 位的布景：对象相机 0..3 与目标相机 4..7 成对装在矩形的四个角上（布局 0 1 / 2 3，Y 向下）；
// 产品 L = 120（x 向）、W = 80（y 向）。对象角 = 目标角绕矩形中心转 dDeg 再平移 (dDx, dDy)；dTargetDy：目标整体再下移（FAFO 用 300）
void setupVirtual8(VirtualXydPlatform& sim, double dDx, double dDy, double dDeg, double dTargetDy = 0.0) {
    const Vec2 arrCorner[4] = {Vec2{-60.0, -40.0}, Vec2{60.0, -40.0}, Vec2{-60.0, 40.0}, Vec2{60.0, 40.0}};   // 20261006 ZJH TL TR BL BR
    const double arrRot[8] = {0.5, -0.7, 0.2, -0.3, 0.4, -0.2, 0.6, -0.5};                                    // 20261006 ZJH 相机转角
    const double arrScale[8] = {0.01, 0.0105, 0.0098, 0.0102, 0.0101, 0.0099, 0.0103, 0.0097};                // 20261006 ZJH 像素当量
    sim.vecObject0.clear();
    sim.vecTarget.clear();
    sim.vecCam.clear();
    // 20261006 ZJH 对象 Mark 0..3（产品角）；位置 4..7 的「对象 Mark」只给真值标定用（目标相机下标定时的那颗）：取目标角
    for (int k = 0; k < 4; ++k) {
        sim.vecObject0.push_back(VirtualXydPlatform::rotate(arrCorner[k], dDeg) + Vec2{dDx, dDy});
    }
    for (int k = 0; k < 4; ++k) {
        sim.vecObject0.push_back(arrCorner[k] + Vec2{0.0, dTargetDy});
    }
    // 20261006 ZJH 目标 Mark：位置 0..3 不用；4..7 = 目标矩形的角
    for (int k = 0; k < 4; ++k) sim.vecTarget.push_back(Vec2{});
    for (int k = 0; k < 4; ++k) sim.vecTarget.push_back(arrCorner[k] + Vec2{0.0, dTargetDy});
    // 20261006 ZJH 相机：0..3 看对象角、4..7 看目标角
    for (int k = 0; k < 8; ++k) {
        VirtualXydPlatform::Camera c;
        c.vCenterWorld = (k < 4) ? arrCorner[k] : arrCorner[k - 4] + Vec2{0.0, dTargetDy};
        c.dRotDeg = arrRot[k];
        c.dScale = arrScale[k];
        sim.vecCam.push_back(c);
    }
    sim.vRotCenter0 = Vec2{3.0, -4.0};   // 20261006 ZJH 旋转中心不在产品中心
    sim.dNoisePx = 0.0;                  // 20261006 ZJH 无噪声
}

// 20261006 ZJH 分离 8 位工位 + 位置虚拟：系统总开关、品种两侧开关与模式、产品尺寸（L 120 / W 80）
void configVirtual8(AlignEngineRig& rig, bool bObject, int nObjMode, bool bTarget, int nTarMode) {
    rig.ws.options.bPositionVirtualMode = true;   // 20261006 ZJH 系统总开关
    REQUIRE(rig.prepareStore());
    REQUIRE(rig.editProduct(0, [&](AlignProduct& p) {
        p.positionVirtual.bObjectEnable = bObject;   // 20261006 ZJH 对象侧
        p.positionVirtual.nObjectMode = nObjMode;
        p.positionVirtual.bTargetEnable = bTarget;   // 20261006 ZJH 目标侧
        p.positionVirtual.nTargetMode = nTarMode;
        p.size.dObjectL1 = 120.0;                    // 20261006 ZJH 产品尺寸
        p.size.dObjectW1 = 80.0;
        p.size.dTargetL2 = 120.0;
        p.size.dTargetW2 = 80.0;
        p.solve.e4v4 = Align4v4Mode::MainPosOptimize;   // 20261006 ZJH 4v4 方式 0（主点最优化）
    }));
}

// 20261006 ZJH 位置虚拟世界的真值残差：四个对象角（含没拍的）到四个目标角的最大距离
double cornerResidual(VirtualXydPlatform& sim) {
    const Axis3 a = sim.axes();   // 20261006 ZJH 当前轴位
    double dMax = 0.0;            // 20261006 ZJH 最大距离
    for (int k = 0; k < 4; ++k) {
        const Vec2 d = sim.objectWorld(k, a) - sim.vecTarget[static_cast<std::size_t>(4 + k)];   // 20261006 ZJH 差
        dMax = std::max(dMax, std::sqrt(d.dX * d.dX + d.dY * d.dY));
    }
    return dMax;   // 20261006 ZJH 返回
}

// 20261006 ZJH 最近一次 snapAndSearch 请求的位置（排序后）
std::vector<int> lastRequestedPositions(AlignEngineRig& rig) {
    const QVector<FakePositionPort::Call> calls = rig.port.calls();   // 20261006 ZJH 全部调用
    std::vector<int> vec;                                              // 20261006 ZJH 结果
    if (calls.isEmpty()) return vec;
    for (const PosRequest& r : calls.back().vecReq) vec.push_back(r.nPosition);
    std::sort(vec.begin(), vec.end());
    return vec;
}

// 20261006 ZJH 本条指令期间全部 snapAndSearch 请求过的位置（去重）
std::set<int> requestedPositions(AlignEngineRig& rig) {
    std::set<int> set;   // 20261006 ZJH 结果
    for (const FakePositionPort::Call& c : rig.port.calls()) {
        for (const PosRequest& r : c.vecReq) set.insert(r.nPosition);
    }
    return set;
}

// 20261006 ZJH 投一步虚拟对象示教并等它做完；返回这一步成没成。
// 20261007 ZJH P2-5b 评审 m3：投递交回请求号（从 1 起逐步加 1），做完状态快照回显它——按号等，同时核步数恰好涨 1
bool teach(AlignEngineRig& rig, const AlignVirtualTeachRequest& req) {
    const AlignVirtualTeachState before = rig.status().virtualTeach;   // 20261006 ZJH 投之前的状态
    QString strErr;                                            // 20261006 ZJH 投递失败原因
    quint64 nId = 0;                                           // 20261007 ZJH 引擎分配的请求号
    const bool bPosted = rig.engine->postVirtualTeach(req, &strErr, &nId);
    INFO("post: ", strErr.toStdString());
    REQUIRE(bPosted);
    CHECK(nId == before.nLastRequestId + 1);                   // 20261007 ZJH 逐步加 1（本台架每步都等做完才投下一步）
    REQUIRE(AlignEngineRig::waitUntil([&] { return rig.status().virtualTeach.nLastRequestId == nId; }, 8000));
    CHECK(rig.status().virtualTeach.nSeq == before.nSeq + 1);   // 20261007 ZJH 回显与步数同一次发布
    return rig.status().virtualTeach.bLastOk;
}

// 20261006 ZJH 示教请求
AlignVirtualTeachRequest teachReq(AlignVirtualTeachOp eOp, int nPos = 0, int nEx = 0) {
    AlignVirtualTeachRequest r;   // 20261006 ZJH 请求
    r.eOp = eOp;
    r.nPos = nPos;
    r.nEx = nEx;
    return r;
}

// 20261006 ZJH 虚拟对象世界（不分离 2 位）：缺省布景 + 虚拟对象 Mark（产品坐标系里离实 Mark (8.47, −8.31) / (−8.20, −8.32)，WS0 样例量级）；
// 目标 = 虚拟 Mark 该去的地方。对象相对目标的初始错位 (dDx, dDy, dDeg)
void setupVirtualObject(VirtualXydPlatform& sim, double dDx, double dDy, double dDeg) {
    sim.setupDefault(dDx, dDy, dDeg, 0.0);
    const Vec2 arrOff[2] = {Vec2{8.47, -8.31}, Vec2{-8.20, -8.32}};   // 20261006 ZJH 产品坐标系里的偏移
    sim.vecVirtual0.clear();
    for (int i = 0; i < 2; ++i) {
        sim.vecVirtual0.push_back(sim.vecObject0[static_cast<std::size_t>(i)] + VirtualXydPlatform::rotate(arrOff[i], dDeg));   // 20261006 ZJH 随产品转
    }
    // 20261006 ZJH 目标：让「对准」= 虚拟 Mark 落到原来实 Mark 的目标点再偏同样的量（产品无转角时的虚拟点）
    sim.vecTarget = {Vec2{-50.0, 0.0} + arrOff[0], Vec2{50.0, 0.0} + arrOff[1]};
}

// 20261006 ZJH 虚拟对象世界的真值残差：两颗虚拟 Mark 到目标的最大距离
double virtualResidual(VirtualXydPlatform& sim) {
    const Axis3 a = sim.axes();   // 20261006 ZJH 当前轴位
    double dMax = 0.0;            // 20261006 ZJH 最大距离
    for (int i = 0; i < 2; ++i) {
        const Vec2 d = sim.virtualWorld(i, a) - sim.vecTarget[static_cast<std::size_t>(i)];
        dMax = std::max(dMax, std::sqrt(d.dX * d.dX + d.dY * d.dY));
    }
    return dMax;   // 20261006 ZJH 返回
}

}  // namespace

// ============================================================================
// 20261006 ZJH ① FVAS
// ============================================================================

TEST_CASE("P2-3 03 §2.26 S-REG-05 FVAS：P1 原值不减 1、≠0 开 / 0 关，改当前品种的虚拟对象使能并立即落盘，回 [58, 0]；合帧下仍是 B+52 [58, R] 再补触发") {
    for (bool bCombined : {false, true}) {
        INFO("combined=", bCombined);
        AlignEngineRig rig;
        rig.ws.comm.bCombined = bCombined;
        startV(rig);
        PlcReply r = rig.runCommand(58, {1});   // 20261006 ZJH 开
        REQUIRE(r.bDone);
        CHECK(r.nCode == 58);
        CHECK(r.nR == 0);
        CHECK(r.bTriggered);
        REQUIRE(rig.store->products()->product(0) != nullptr);
        CHECK(rig.store->products()->product(0)->bVirtualObjectEnable);   // 20261006 ZJH 已落盘（AlignDataStore 快照 = 盘上）
        // 20261006 ZJH 写序：B+52 [58, 0] → B+50 [1]（「总是」一栏：没有合帧分支）
        std::vector<BvMemoryIo::Op> vecW;
        bool bCleared = false;
        for (const BvMemoryIo::Op& op : r.vecOps) {
            if (!op.bWrite) continue;
            if (!bCleared) { bCleared = true; continue; }
            vecW.push_back(op);
        }
        REQUIRE(vecW.size() == 2);
        CHECK(vecW[0].nAddr == kB + 52);
        CHECK(vecW[1].nAddr == kB + 50);
        r = rig.runCommand(58, {0});   // 20261006 ZJH 关
        REQUIRE(r.bDone);
        CHECK(r.nR == 0);
        CHECK_FALSE(rig.store->products()->product(0)->bVirtualObjectEnable);
        r = rig.runCommand(58, {7});   // 20261006 ZJH ≠0 都是开
        REQUIRE(r.bDone);
        CHECK(r.nR == 0);
        CHECK(rig.store->products()->product(0)->bVirtualObjectEnable);
    }
}

// ============================================================================
// 20261006 ZJH ② FVPC
// ============================================================================

TEST_CASE("P2-3 03 §2.45 S-REG-05 FVPC 系统开：P1 / P2 = 0 关、k = 模式 k−1、越出 0..4 归 0；任一侧开着就读 B+22 起 6 个双字当尺寸"
          "（对象 L1 = v0、W1 = v1，目标 L2 = v3、W2 = v4，÷10^e），落盘、回 [95, 0]；两侧都关不读尺寸、尺寸不动") {
    AlignEngineRig rig(8, true);
    rig.ws.options.bPositionVirtualMode = true;   // 20261006 ZJH 系统总开关
    startV(rig);
    // 20261006 ZJH PLC 在 B+22 放两组尺寸（第 3、6 个值不用）
    rig.io.with([](BvMemoryIo& m) {
        m.pokeDwords(kB + 22, {ints(120.5), ints(80.25), 999, ints(121.0), ints(81.0), 999});
        return 0;
    });
    PlcReply r = rig.runCommand(95, {1, 3});   // 20261006 ZJH 对象模式 0、目标模式 2
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    CHECK(r.nCode == 95);
    CHECK(r.nR == 0);
    CHECK(r.bTriggered);
    CHECK(r.readsAt(kB + 22) == 1);
    const AlignProduct* p = rig.store->products()->product(0);
    REQUIRE(p != nullptr);
    CHECK(p->positionVirtual.bObjectEnable);
    CHECK(p->positionVirtual.nObjectMode == 0);
    CHECK(p->positionVirtual.bTargetEnable);
    CHECK(p->positionVirtual.nTargetMode == 2);
    CHECK(p->size.dObjectL1 == 120.5);
    CHECK(p->size.dObjectW1 == 80.25);
    CHECK(p->size.dTargetL2 == 121.0);
    CHECK(p->size.dTargetW2 == 81.0);
    // 20261006 ZJH P1 = 9、P2 = −3：越出 0..4 归 0 = 两侧关；两侧都关：不读尺寸，尺寸不动（BV 新建的位置虚拟信息模式回 0）
    rig.io.with([](BvMemoryIo& m) {
        m.pokeDwords(kB + 22, {ints(1.0), ints(2.0), 0, ints(3.0), ints(4.0), 0});
        return 0;
    });
    r = rig.runCommand(95, {9, -3});
    REQUIRE(r.bDone);
    CHECK(r.nR == 0);
    CHECK(r.readsAt(kB + 22) == 0);
    p = rig.store->products()->product(0);
    CHECK_FALSE(p->positionVirtual.bObjectEnable);
    CHECK_FALSE(p->positionVirtual.bTargetEnable);
    CHECK(p->positionVirtual.nTargetMode == 0);
    CHECK(p->size.dObjectL1 == 120.5);
    // 20261006 ZJH P1 = 4 → 对象模式 3；P2 = 0 → 目标关
    r = rig.runCommand(95, {4, 0});
    REQUIRE(r.bDone);
    CHECK(r.nR == 0);
    p = rig.store->products()->product(0);
    CHECK(p->positionVirtual.bObjectEnable);
    CHECK(p->positionVirtual.nObjectMode == 3);
    CHECK_FALSE(p->positionVirtual.bTargetEnable);
    CHECK(p->size.dObjectL1 == 1.0);   // 20261006 ZJH 读了新尺寸
    CHECK(p->size.dTargetW2 == 4.0);
}

TEST_CASE("P2-3 03 §2.45 FVPC 系统关：模式不动、只读尺寸；X-26【修】读尺寸失败回 FVPC 自己的失败 [95, −1]（BV 调 FCPR 的回复），品种不改") {
    AlignEngineRig rig(8, true);
    REQUIRE(rig.prepareStore());
    REQUIRE(rig.editProduct(0, [](AlignProduct& p) {
        p.positionVirtual.bTargetEnable = true;   // 20261006 ZJH 原值：目标开、模式 1
        p.positionVirtual.nTargetMode = 1;
    }));
    startV(rig);
    rig.io.with([](BvMemoryIo& m) {
        m.pokeDwords(kB + 22, {ints(50.0), ints(40.0), 0, ints(51.0), ints(41.0), 0});
        return 0;
    });
    PlcReply r = rig.runCommand(95, {2, 2});
    REQUIRE(r.bDone);
    CHECK(r.nR == 0);
    const AlignProduct* p = rig.store->products()->product(0);
    REQUIRE(p != nullptr);
    CHECK_FALSE(p->positionVirtual.bObjectEnable);   // 20261006 ZJH 系统关：模式不改
    CHECK(p->positionVirtual.bTargetEnable);
    CHECK(p->positionVirtual.nTargetMode == 1);
    CHECK(p->size.dObjectL1 == 50.0);                // 20261006 ZJH 尺寸照读
    CHECK(p->size.dTargetW2 == 41.0);
    // 20261006 ZJH 读尺寸失败（指令处理期间的第 3 笔操作 = 读 B+22）：回 [95, −1]，品种不改
    r = rig.runCommand(95, {2, 2}, {}, 5000, [](BvMemoryIo& m) { m.failOp(2, BvIoError::Timeout); });
    REQUIRE(r.bDone);
    CHECK(r.nCode == 95);
    CHECK(r.nR == -1);
    CHECK(r.bTriggered);
    CHECK(rig.store->products()->product(0)->size.dObjectL1 == 50.0);
}

// ============================================================================
// 20261006 ZJH ③ 拍照子集、「已拍好」、闭环拍对象
// ============================================================================

TEST_CASE("P2-3 03 §1.4 码 11 / §1.7：系统开 + 品种目标虚拟模式 1 → FTGT 拍 {6,7}、FTGC 同；对象虚拟模式 2 → FOBJ 拍 {0,2}、FOBC 同；"
          "FGTW 码 11 不看虚拟模式（拍后半）；系统关时 FTGT 拍后半、FOBJ 拍前半") {
    AlignEngineRig rig(8, true);
    configVirtual8(rig, true, 2, true, 1);
    startV(rig);
    REQUIRE(rig.runCommand(20, {12}).bDone);   // 20261006 ZJH FTGT 码 11
    CHECK(lastRequestedPositions(rig) == std::vector<int>{6, 7});
    REQUIRE(rig.runCommand(21, {12, 1}).bDone);   // 20261006 ZJH FTGC 码 11
    CHECK(lastRequestedPositions(rig) == std::vector<int>{6, 7});
    REQUIRE(rig.runCommand(25, {12}).bDone);   // 20261006 ZJH FOBJ 码 11
    CHECK(lastRequestedPositions(rig) == std::vector<int>{0, 2});
    REQUIRE(rig.runCommand(26, {12, 1}).bDone);   // 20261006 ZJH FOBC 码 11
    CHECK(lastRequestedPositions(rig) == std::vector<int>{0, 2});
    REQUIRE(rig.runCommand(91, {12, 1}).bDone);   // 20261006 ZJH FGTW 码 11：后半
    CHECK(lastRequestedPositions(rig) == std::vector<int>{4, 5, 6, 7});
    // 20261006 ZJH 系统关
    AlignEngineRig rig2(8, true);
    configVirtual8(rig2, true, 2, true, 1);
    rig2.ws.options.bPositionVirtualMode = false;
    startV(rig2);
    REQUIRE(rig2.runCommand(20, {12}).bDone);
    CHECK(lastRequestedPositions(rig2) == std::vector<int>{4, 5, 6, 7});
    REQUIRE(rig2.runCommand(25, {12}).bDone);
    CHECK(lastRequestedPositions(rig2) == std::vector<int>{0, 1, 2, 3});
}

// ============================================================================
// 20261006 ZJH ④ L3：位置虚拟 8 相机
// ============================================================================

TEST_CASE("P2-3 S-PIX-09 L3 位置虚拟 8 相机（对象模式 0、目标模式 0）：FTGT 码 11 只拍 {4,5}、FAAL 每轮只拍 {0,1}，按产品尺寸补出另两角后 4v4 自驱收敛，"
          "四个对象角（含没拍的 2、3）对准四个目标角 <0.002 mm") {
    VirtualXydPlatform sim;
    setupVirtual8(sim, 0.9, -0.6, 0.7);
    AlignEngineRig rig(8, true);
    configVirtual8(rig, true, 0, true, 0);
    setPrecisionV(rig, 0.001, 6);
    worldV(rig, sim);
    PlcReply r = rig.runCommand(20, {12});   // 20261006 ZJH FTGT 码 11
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    REQUIRE(r.nR == 0);
    CHECK(requestedPositions(rig) == std::set<int>{4, 5});
    rig.port.clearRecords();
    r = rig.runCommand(32, {1}, {}, 20000);   // 20261006 ZJH FAAL 补偿号 0
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    CHECK(r.nR == 0);
    CHECK(requestedPositions(rig) == std::set<int>{0, 1});   // 20261006 ZJH 闭环只拍实拍的两个对象位置
    const double dRes = cornerResidual(sim);
    MESSAGE("位置虚拟 FAAL 残差 ", dRes, " mm，MMVA ", sim.mmvaCount(), " 次");
    CHECK(dRes < 0.002);
}

TEST_CASE("P2-3 S-PIX-09 L3 位置虚拟（对象模式 2 拍左边 {0,2}、目标模式 3 拍右边 {5,7}）：FACO 一步给出的 O 照走即对准（四角 <0.002 mm），"
          "两侧虚拟位置从没拍过也算「已拍好」（03 §1.7 按实拍子集判）") {
    VirtualXydPlatform sim;
    setupVirtual8(sim, -0.8, 0.5, -0.9);
    AlignEngineRig rig(8, true);
    configVirtual8(rig, true, 2, true, 3);
    worldV(rig, sim);
    REQUIRE(rig.runCommand(20, {12}).nR == 0);   // 20261006 ZJH FTGT 码 11 → {5,7}
    REQUIRE(rig.runCommand(25, {12}).nR == 0);   // 20261006 ZJH FOBJ 码 11 → {0,2}
    const PlcReply r = rig.runCommand(30, {1});  // 20261006 ZJH FACO
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    REQUIRE(r.nR == 0);
    REQUIRE(r.vecMovePos.size() == 3);
    sim.moveRelative(rig.io, Axis3{r.vecMovePos[0] / 1000.0, r.vecMovePos[1] / 1000.0, r.vecMovePos[2] / 1000.0});   // 20261006 ZJH 照 O 走
    const double dRes = cornerResidual(sim);
    MESSAGE("位置虚拟 FACO 一步后残差 ", dRes, " mm");
    CHECK(dRes < 0.002);
}

TEST_CASE("P2-3 R-044 S-OFS-08 位置虚拟下 FAFO 计算步与 FACO 自洽：对象 / 目标都按尺寸补角点后求目标固定补偿，随后 FACO 用这一组偏差为 0") {
    VirtualXydPlatform sim;
    setupVirtual8(sim, 1.1, -0.4, 0.6, 300.0);   // 20261006 ZJH 目标在 300 mm 外（目标坐标系 → 对象坐标系的搬运）
    AlignEngineRig rig(8, true);
    configVirtual8(rig, true, 1, true, 0);
    REQUIRE(rig.editProduct(0, [](AlignProduct& p) { p.bTargetFixOffsetEnable = true; }));
    worldV(rig, sim);
    REQUIRE(rig.runCommand(20, {12}).nR == 0);   // 20261006 ZJH FTGT → {4,5}
    REQUIRE(rig.runCommand(25, {12}).nR == 0);   // 20261006 ZJH FOBJ → {2,3}
    PlcReply r = rig.runCommand(92, {2, 0, 2});  // 20261006 ZJH FAFO 计算步，第 2 组
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    REQUIRE(r.nR == 0);
    r = rig.runCommand(30, {1, 1, 2});           // 20261006 ZJH FACO 用目标固定补偿第 2 组
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    CHECK(r.nR == 0);
    REQUIRE(r.vecMovePos.size() == 3);
    CHECK(std::abs(r.vecMovePos[0]) <= 2);
    CHECK(std::abs(r.vecMovePos[1]) <= 2);
    CHECK(std::abs(r.vecMovePos[2]) <= 2);
}

TEST_CASE("P2-3 X-33【修】03 §2.17 系统开虚拟模式、品种对象虚拟没开：FAAL 拍对象前半 {0,1,2,3}（BV 拍后半），走 Case2 照常收敛") {
    VirtualXydPlatform sim;
    setupVirtual8(sim, 0.4, 0.3, 0.5);
    AlignEngineRig rig(8, true);
    configVirtual8(rig, false, 0, false, 0);   // 20261006 ZJH 系统开、品种两侧都关
    setPrecisionV(rig, 0.001, 6);
    worldV(rig, sim);
    REQUIRE(rig.runCommand(20, {12}).nR == 0);   // 20261006 ZJH FTGT 后半
    rig.port.clearRecords();
    const PlcReply r = rig.runCommand(32, {1}, {}, 20000);
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    CHECK(r.nR == 0);
    CHECK(requestedPositions(rig) == std::set<int>{0, 1, 2, 3});
    CHECK(cornerResidual(sim) < 0.002);
}

// ============================================================================
// 20261006 ZJH ⑤ L3：虚拟对象 Mark
// ============================================================================

TEST_CASE("P2-3 S-PIX-09 02 §2.5.6 D-149 L3 虚拟对象 Mark（不分离 2 位）：FVAS 开 → 示教（拍对象 1、2，拍虚拟对象 1、2，求偏移 ≈ 产品坐标系里的真值，存）"
          "→ 照 BV 对位工具要重载才换：重载前 FACO 对的仍是实 Mark；停起引擎后 FTGT → FAAL 收敛，两颗虚拟 Mark 对准目标 <0.002 mm；"
          "FVAS 关后重载前仍按虚拟 Mark（偏差 ≈ 0），重载后 FACO 对的是实 Mark（偏差 ≈ 虚拟偏移量级）") {
    VirtualXydPlatform sim;
    setupVirtualObject(sim, 0.6, -0.4, 0.8);
    AlignEngineRig rig;
    for (AlignPositionConfig& pos : rig.ws.vecPositions) pos.virtualObject.strNode = QStringLiteral("V");   // 20261006 ZJH 虚拟对象节点
    wideLimitV(rig);   // 20261006 ZJH 实 Mark 到目标约 8 mm：放宽限位
    setPrecisionV(rig, 0.001, 6);
    worldV(rig, sim);
    REQUIRE(rig.runCommand(58, {1}).nR == 0);   // 20261006 ZJH FVAS 开
    // 20261006 ZJH 示教：同一轴位拍对象与虚拟对象
    CHECK(teach(rig, teachReq(AlignVirtualTeachOp::SnapObject, 0)));
    CHECK(teach(rig, teachReq(AlignVirtualTeachOp::SnapObject, 1)));
    CHECK(teach(rig, teachReq(AlignVirtualTeachOp::SnapVirtual, 0)));
    CHECK(teach(rig, teachReq(AlignVirtualTeachOp::SnapVirtual, 1)));
    REQUIRE(teach(rig, teachReq(AlignVirtualTeachOp::Compute, 0, 0)));
    const QVector<Vec2> vecOff = rig.status().virtualTeach.vecOffsets;   // 20261006 ZJH 算出的偏移
    REQUIRE(vecOff.size() == 2);
    MESSAGE("虚拟偏移 (", vecOff[0].dX, ", ", vecOff[0].dY, ") (", vecOff[1].dX, ", ", vecOff[1].dY, ")");
    CHECK(vecOff[0].dX == doctest::Approx(8.47).epsilon(1e-6));
    CHECK(vecOff[0].dY == doctest::Approx(-8.31).epsilon(1e-6));
    CHECK(vecOff[1].dX == doctest::Approx(-8.20).epsilon(1e-6));
    CHECK(vecOff[1].dY == doctest::Approx(-8.32).epsilon(1e-6));
    AlignVirtualTeachRequest save = teachReq(AlignVirtualTeachOp::Save, 0, 0);   // 20261006 ZJH 存
    save.vecOffsets = vecOff;
    REQUIRE(teach(rig, save));
    const AlignProduct* p = rig.store->products()->product(0);
    REQUIRE(p != nullptr);
    REQUIRE(p->vecVirtualObjectOffset.size() >= 2);
    CHECK(p->vecVirtualObjectOffset[0].dX == doctest::Approx(8.47).epsilon(1e-6));
    // 20261006 ZJH D-149：BV FVAS 只改品种、不改对位工具——重载之前对位仍用实 Mark：实 Mark 离目标约 8 mm，FACO 的 Y 偏差 > 5 mm
    REQUIRE(rig.runCommand(20, {5}).nR == 0);   // 20261006 ZJH FTGT 全部
    REQUIRE(rig.runCommand(25, {5}).nR == 0);   // 20261006 ZJH FOBJ 全部
    PlcReply r = rig.runCommand(30, {1});       // 20261006 ZJH FACO
    REQUIRE(r.bDone);
    CHECK(r.nR == 0);
    REQUIRE(r.vecMovePos.size() == 3);
    CHECK(std::fabs(r.vecMovePos[1] / 1000.0) > 5.0);
    // 20261006 ZJH 重载对位工具：停起引擎（启动时锁存品种参数，同 BV InitAlignTool）
    rig.engine->stop();
    startV(rig);
    // 20261006 ZJH 对位：目标 → 闭环
    REQUIRE(rig.runCommand(20, {5}).nR == 0);
    r = rig.runCommand(32, {1}, {}, 20000);
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    CHECK(r.nR == 0);
    const double dRes = virtualResidual(sim);
    MESSAGE("虚拟对象 FAAL 残差 ", dRes, " mm");
    CHECK(dRes < 0.002);
    // 20261006 ZJH FVAS 关：重载之前仍按虚拟 Mark——刚对准，FACO 的偏差 ≤ 0.002 mm
    REQUIRE(rig.runCommand(58, {0}).nR == 0);
    REQUIRE(rig.runCommand(25, {5}).nR == 0);   // 20261006 ZJH 重拍对象（FAAL 成功后对象 OK 已清）
    r = rig.runCommand(30, {1});
    REQUIRE(r.bDone);
    CHECK(r.nR == 0);
    REQUIRE(r.vecMovePos.size() == 3);
    CHECK(std::abs(r.vecMovePos[0]) <= 2);
    CHECK(std::abs(r.vecMovePos[1]) <= 2);
    // 20261006 ZJH 重载后对的是实 Mark——实 Mark 离目标约 8 mm，偏差量级 ≈ 8 mm
    rig.engine->stop();
    startV(rig);
    REQUIRE(rig.runCommand(25, {5}).nR == 0);   // 20261006 ZJH 重拍对象
    r = rig.runCommand(30, {1});
    REQUIRE(r.bDone);
    CHECK(r.nR == 0);
    REQUIRE(r.vecMovePos.size() == 3);
    CHECK(std::fabs(r.vecMovePos[1] / 1000.0) > 5.0);   // 20261006 ZJH 要把实 Mark 搬去目标：Y 向约 8 mm
}

TEST_CASE("P2-3 D-149 修正开关 bApplyVirtualParamsNow：偏移表预先写在品种里，FVAS 开后下一条 FAAL 就对准虚拟 Mark（<0.002 mm）；"
          "缺省照 BV 同样的流程对的是实 Mark（虚拟 Mark 离目标 > 5 mm）") {
    for (bool bNow : {false, true}) {
        INFO("bApplyVirtualParamsNow=", bNow);
        VirtualXydPlatform sim;
        setupVirtualObject(sim, 0.6, -0.4, 0.8);
        AlignEngineRig rig;
        for (AlignPositionConfig& pos : rig.ws.vecPositions) pos.virtualObject.strNode = QStringLiteral("V");   // 20261006 ZJH 虚拟对象节点
        rig.opts.bApplyVirtualParamsNow = bNow;   // 20261006 ZJH 修正开关
        wideLimitV(rig);                          // 20261006 ZJH 照 BV 时对的是实 Mark，要走约 8 mm
        REQUIRE(rig.prepareStore());
        REQUIRE(rig.editProduct(0, [](AlignProduct& p) {
            p.vecVirtualObjectOffset = {OffsetEntry{8.47, -8.31, 0.0}, OffsetEntry{-8.20, -8.32, 0.0}};   // 20261006 ZJH Mark 坐标系里的真值
        }));
        setPrecisionV(rig, 0.001, 6);
        worldV(rig, sim);
        REQUIRE(rig.runCommand(58, {1}).nR == 0);   // 20261006 ZJH FVAS 开（启动时锁存的是「没开」）
        REQUIRE(rig.runCommand(20, {5}).nR == 0);   // 20261006 ZJH FTGT
        const PlcReply r = rig.runCommand(32, {1}, {}, 20000);   // 20261006 ZJH FAAL
        REQUIRE(r.bDone);
        INFO(rig.status().strLastError.toStdString());
        CHECK(r.nR == 0);
        const double dRes = virtualResidual(sim);   // 20261006 ZJH 虚拟 Mark 到目标
        MESSAGE("bNow=", bNow, " 虚拟 Mark 残差 ", dRes, " mm");
        if (bNow) {
            CHECK(dRes < 0.002);   // 20261006 ZJH 立即生效：对的是虚拟 Mark
        } else {
            CHECK(dRes > 5.0);     // 20261006 ZJH 照 BV：对的是实 Mark，虚拟 Mark 差一个偏移量
        }
    }
}

TEST_CASE("P2-3 D-149 FVPC 读入的产品尺寸照 BV 只落盘：Case3 补角点仍用启动时锁存的尺寸（FACO 照走即对准 <0.002 mm）；"
          "修正开关打开时立即用新尺寸（对象 W1 写错成 40，补出的角错位，对不准 > 0.5 mm）") {
    for (bool bNow : {false, true}) {
        INFO("bApplyVirtualParamsNow=", bNow);
        VirtualXydPlatform sim;
        setupVirtual8(sim, 0.9, -0.6, 0.7);
        AlignEngineRig rig(8, true);
        configVirtual8(rig, true, 0, true, 0);   // 20261006 ZJH 两侧模式 0，尺寸 120 × 80
        rig.opts.bApplyVirtualParamsNow = bNow;  // 20261006 ZJH 修正开关
        wideLimitV(rig);                         // 20261006 ZJH 用错尺寸时偏差约 20 mm
        worldV(rig, sim);
        // 20261006 ZJH PLC 在 B+22 放新尺寸：对象 L1 120、W1 40（写错）；目标 L2 120、W2 80
        rig.io.with([](BvMemoryIo& m) {
            m.pokeDwords(kB + 22, {ints(120.0), ints(40.0), 0, ints(120.0), ints(80.0), 0});
            return 0;
        });
        REQUIRE(rig.runCommand(95, {1, 1}).nR == 0);   // 20261006 ZJH FVPC：两侧模式 0、读尺寸、落盘
        CHECK(rig.store->products()->product(0)->size.dObjectW1 == 40.0);
        REQUIRE(rig.runCommand(20, {12}).nR == 0);   // 20261006 ZJH FTGT 码 11 → {4,5}
        REQUIRE(rig.runCommand(25, {12}).nR == 0);   // 20261006 ZJH FOBJ 码 11 → {0,1}
        const PlcReply r = rig.runCommand(30, {1});  // 20261006 ZJH FACO
        REQUIRE(r.bDone);
        INFO(rig.status().strLastError.toStdString());
        REQUIRE(r.nR == 0);
        REQUIRE(r.vecMovePos.size() == 3);
        sim.moveRelative(rig.io, Axis3{r.vecMovePos[0] / 1000.0, r.vecMovePos[1] / 1000.0, r.vecMovePos[2] / 1000.0});   // 20261006 ZJH 照 O 走
        const double dRes = cornerResidual(sim);
        MESSAGE("bNow=", bNow, " 四角残差 ", dRes, " mm");
        if (bNow) {
            CHECK(dRes > 0.5);     // 20261006 ZJH 用了写错的尺寸
        } else {
            CHECK(dRes < 0.002);   // 20261006 ZJH 照 BV：仍用锁存的 120 × 80
        }
    }
}

TEST_CASE("P2-3 02 §2.5.6 08 §4.4.2 虚拟对象示教的拒绝：品种没开虚拟对象时拍虚拟对象失败、存偏移什么都不改（BV 返回成功）；"
          "虚拟对象与对象拍照时 D 轴不同（差 > 1e−6）求偏移失败 2036；手输偏移只收不分离 2 位") {
    VirtualXydPlatform sim;
    setupVirtualObject(sim, 0.0, 0.0, 0.0);
    AlignEngineRig rig;
    for (AlignPositionConfig& pos : rig.ws.vecPositions) pos.virtualObject.strNode = QStringLiteral("V");
    worldV(rig, sim);
    // 20261006 ZJH 没开虚拟对象：拍虚拟对象失败；存偏移成功但不改
    CHECK_FALSE(teach(rig, teachReq(AlignVirtualTeachOp::SnapVirtual, 0)));
    AlignVirtualTeachRequest save = teachReq(AlignVirtualTeachOp::Save, 0, 0);
    save.vecOffsets = {Vec2{1.0, 2.0}, Vec2{3.0, 4.0}};
    CHECK(teach(rig, save));
    CHECK(rig.store->products()->product(0)->vecVirtualObjectOffset.isEmpty());
    // 20261006 ZJH 开虚拟对象；对象在 D = 0 拍、虚拟对象在 D = 0.5 拍 → 求偏移失败
    REQUIRE(rig.runCommand(58, {1}).nR == 0);
    CHECK(teach(rig, teachReq(AlignVirtualTeachOp::SnapObject, 0)));
    CHECK(teach(rig, teachReq(AlignVirtualTeachOp::SnapObject, 1)));
    sim.setAxes(Axis3{0.0, 0.0, 0.5});
    sim.publishAxes(rig.io);
    CHECK(teach(rig, teachReq(AlignVirtualTeachOp::SnapVirtual, 0)));
    CHECK(teach(rig, teachReq(AlignVirtualTeachOp::SnapVirtual, 1)));
    CHECK_FALSE(teach(rig, teachReq(AlignVirtualTeachOp::Compute, 0, 0)));
    CHECK(rig.status().eLastError == AlignErrCode::SetVirtualAlnFail);
    // 20261006 ZJH 手输偏移：不分离 2 位照收（原样）
    AlignVirtualTeachRequest manual = teachReq(AlignVirtualTeachOp::ComputeManual, 0, 0);
    manual.vecManual = {Vec2{1.5, -2.5}, Vec2{-3.0, 4.0}};
    REQUIRE(teach(rig, manual));
    REQUIRE(rig.status().virtualTeach.vecOffsets.size() == 2);
    CHECK(rig.status().virtualTeach.vecOffsets[1].dY == 4.0);
}

// ============================================================================
// 20261006 ZJH ⑥ 分派与拒绝
// ============================================================================

TEST_CASE("P2-3 02 §2.5.1 分派：不分离工位开位置虚拟总开关——BV 没有对应情形，FACO 回失败（7109）；分离 4 位开位置虚拟（只支持 8 位）同样回失败；"
          "分离 8 位开虚拟对象 Mark（BV 回放只认分离 4 位）FACO 回失败（7106）") {
    {
        VirtualXydPlatform sim;
        sim.setupDefault(0.3, 0.2, 0.4, 0.0);
        AlignEngineRig rig;
        rig.ws.options.bPositionVirtualMode = true;   // 20261006 ZJH 不分离 + 总开关
        worldV(rig, sim);
        REQUIRE(rig.runCommand(20, {5}).nR == 0);
        REQUIRE(rig.runCommand(25, {5}).nR == 0);
        const PlcReply r = rig.runCommand(30, {1});
        REQUIRE(r.bDone);
        CHECK(r.nR == -1);
        CHECK(rig.status().eLastError == AlignErrCode::AlignDeviationFailed);
    }
    {
        VirtualXydPlatform sim;
        setupVirtual8(sim, 0.5, 0.2, 0.3);
        AlignEngineRig rig(8, true);
        configVirtual8(rig, false, 0, false, 0);
        REQUIRE(rig.editProduct(0, [](AlignProduct& p) { p.bVirtualObjectEnable = true; }));   // 20261006 ZJH 分离 8 位开虚拟对象
        worldV(rig, sim);
        REQUIRE(rig.runCommand(20, {12}).nR == 0);
        REQUIRE(rig.runCommand(25, {12}).nR == 0);
        const PlcReply r = rig.runCommand(30, {1});
        REQUIRE(r.bDone);
        CHECK(r.nR == -1);
        CHECK(rig.status().eLastError == AlignErrCode::AlignObjectOffsetFailed);
    }
    {
        AlignEngineRig rig(4, true);   // 20261006 ZJH 分离 4 位 + 位置虚拟（目标侧开）
        rig.ws.options.bPositionVirtualMode = true;
        REQUIRE(rig.prepareStore());
        REQUIRE(rig.editProduct(0, [](AlignProduct& p) {
            p.positionVirtual.bTargetEnable = true;
            p.size.dTargetL2 = 100.0;
            p.size.dTargetW2 = 50.0;
        }));
        VirtualXydPlatform sim;
        sim.vecTarget = {Vec2{0.0, 0.0}, Vec2{0.0, 0.0}, Vec2{-50.0, 300.0}, Vec2{50.0, 300.0}};
        sim.vecObject0 = {Vec2{-50.0, 0.0}, Vec2{50.0, 0.0}, Vec2{-50.0, 300.0}, Vec2{50.0, 300.0}};
        for (int k = 0; k < 4; ++k) {
            VirtualXydPlatform::Camera c;
            c.vCenterWorld = sim.vecObject0[static_cast<std::size_t>(k)];
            sim.vecCam.push_back(c);
        }
        worldV(rig, sim);
        REQUIRE(rig.runCommand(20, {12}).bDone);
        REQUIRE(rig.runCommand(25, {12}).nR == 0);
        const PlcReply r = rig.runCommand(30, {1});
        REQUIRE(r.bDone);
        CHECK(r.nR == -1);
        CHECK(rig.status().eLastError == AlignErrCode::AlignDeviationFailed);
    }
}

// ============================================================================
// 20261006 ZJH ⑦ 标定后的虚拟位置拷贝
// ============================================================================

TEST_CASE("P2-3 02 §2.3.12 S-CAL-10 FCLB 后处理：系统开位置虚拟、品种对象虚拟模式 0——标定对象位置 1（槽 0）后槽 2 = 槽 0；"
          "开着自动拷贝也不拷（系统开虚拟模式时 BV 跳过自动拷贝）") {
    VirtualXydPlatform sim;
    setupVirtual8(sim, 0.0, 0.0, 0.0);
    AlignEngineRig rig(8, true);
    configVirtual8(rig, true, 0, false, 0);
    rig.ws.options.bAutoCopyCalibData = true;   // 20261006 ZJH 自动拷贝开着
    seedCalibV(rig, sim);
    {
        AlignCalibRecord rec = *rig.store->calib(0);   // 20261006 ZJH 标定参数：步长 1、不求精、不等延时
        for (AlignCalibPosition& pos : rec.vecPositions) {
            pos.param.poseStep = Pose{1.0, 1.0, 1.0};
            pos.param.nRefineTimes = 0;
            pos.param.nSearchDelayMs = 0;
        }
        rec.vecSlots[3].info.vBenchPlatform = Vec2{123.0, 456.0};   // 20261006 ZJH 槽 3 做个记号：自动拷贝不该动它
        QString e;
        REQUIRE(rig.store->saveCalib(0, rec, &e));
    }
    rig.opts.nCalibMoveSettleMs = 0;
    rig.opts.nCalibRefineSettleMs = 0;
    rig.opts.nMmvaTimeoutMs = 3000;
    sim.attach(rig.io, rig.port);
    sim.publishAxes(rig.io);
    startV(rig);
    const PlcReply r = rig.runCommand(10, {1, 1}, {}, 20000);   // 20261006 ZJH FCLB 标定号 1（位置 0）
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    REQUIRE(r.nR == 0);
    const std::shared_ptr<const AlignCalibRecord> pRec = rig.store->calib(0);
    REQUIRE(pRec);
    REQUIRE(pRec->vecSlots.size() >= 4);
    const CalibInfo& c0 = pRec->vecSlots[0].info;   // 20261006 ZJH 刚标定的
    const CalibInfo& c2 = pRec->vecSlots[2].info;   // 20261006 ZJH 虚拟拷贝的
    CHECK(c2.bValid);
    CHECK(c2.vBenchPlatform.dX == c0.vBenchPlatform.dX);
    CHECK(c2.vBenchPlatform.dY == c0.vBenchPlatform.dY);
    CHECK(c2.vBenchImage.dX == c0.vBenchImage.dX);
    CHECK(c2.h.arrH[0] == c0.h.arrH[0]);
    CHECK(pRec->vecSlots[3].info.vBenchPlatform.dX == 123.0);   // 20261006 ZJH 自动拷贝没做
}

// ============================================================================
// 20261007 ZJH ⑨ P2-3 评审修正（M1 / m1 / m5）
// ============================================================================

namespace {

// 20261007 ZJH 一个对位品种页（AlignPageModel）接到台架上：方案里只有台架这一个工位、运行数据就是台架的、引擎「在跑」；
// 审计换成空写法（不往真 audit.log 写）。用例期间登录成工程师（有「对位设置」权限），析构时注销
struct PageOnRig {
    quartz::vision::Solution sol;                         // 20261007 ZJH 内存版方案（align 段 = 台架工位）
    std::unique_ptr<quartz::ui::AlignPageModel> pModel;   // 20261007 ZJH 被测的品种页逻辑层
    explicit PageOnRig(AlignEngineRig& rig) {
        quartz::ui::PermGuard::instance().login(QStringLiteral("test-eng"), quartz::ui::Role::Engineer);   // 20261007 ZJH 工程师
        AlignConfig cfg;                                  // 20261007 ZJH align 段
        cfg.system = rig.sys;                             // 20261007 ZJH 系统级（品种数）
        cfg.vecWorkstations.push_back(rig.ws);            // 20261007 ZJH 台架工位
        sol.align = cfg.toJson();                         // 20261007 ZJH 写进方案
        quartz::ui::AlignHooks h;                         // 20261007 ZJH 钩子：方案、运行数据、在跑
        h.fnSolution = [this] { return &sol; };           // 20261007 ZJH 内存版方案
        h.fnStore = [&rig](const QString& strWs) -> AlignDataStore* {   // 20261007 ZJH 工位名 → 台架运行数据
            return strWs == rig.ws.strName ? rig.store.get() : nullptr;   // 20261007 ZJH 只认台架这一个工位
        };
        h.fnRunning = [] { return true; };                // 20261007 ZJH 引擎在跑
        h.fnReloadToolParams = [&rig](const QString& strWs) {   // 20261007 ZJH 对位工具重载：同组合根（AlignWiring::reloadToolParams）的做法
            // 20261007 ZJH 台架工位且引擎已建：转给引擎（只置旗）
            if (strWs == rig.ws.strName && rig.engine) {
                rig.engine->reloadToolParams();
            }
        };
        pModel = std::make_unique<quartz::ui::AlignPageModel>(h);
        pModel->setAuditFn([](const QString&, const QString&, const QString&) {});   // 20261007 ZJH 不写真审计
        pModel->reload();                                 // 20261007 ZJH 读方案
    }
    ~PageOnRig() { quartz::ui::PermGuard::instance().logout(); }   // 20261007 ZJH 注销
};

// 20261007 ZJH 拍对象 + FACO，返回平台偏差显示版 C（失败 REQUIRE 掉）
Pose facoDisplay(AlignEngineRig& rig) {
    REQUIRE(rig.runCommand(25, {5}).nR == 0);   // 20261007 ZJH FOBJ（缺省 BenchObject = 0：每次 FACO 后要重拍对象）
    const PlcReply r = rig.runCommand(30, {1});  // 20261007 ZJH FACO
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    REQUIRE(r.nR == 0);
    return rig.status().lastOutputs.posePlatformDisplay;   // 20261007 ZJH C
}

// 20261007 ZJH 两个位姿逐项差的绝对值之和
double poseGap(const Pose& a, const Pose& b) {
    return std::fabs(a.dX - b.dX) + std::fabs(a.dY - b.dY) + std::fabs(a.dDeg - b.dDeg);
}

// 20261007 ZJH 分离 4 位的布景：对象相机 0、1 看对象 Mark（−50,0）/（50,0），目标相机 2、3 看 300 mm 外的目标 Mark
void setupSep4(VirtualXydPlatform& sim) {
    sim.vecTarget = {Vec2{0.0, 0.0}, Vec2{0.0, 0.0}, Vec2{-50.0, 300.0}, Vec2{50.0, 300.0}};    // 20261007 ZJH 目标（只用 2、3）
    sim.vecObject0 = {Vec2{-50.0, 0.0}, Vec2{50.0, 0.0}, Vec2{-50.0, 300.0}, Vec2{50.0, 300.0}};   // 20261007 ZJH 对象（2、3 只给真值标定用）
    sim.vecCam.clear();   // 20261007 ZJH 重摆相机
    // 20261007 ZJH 相机 k 看位置 k 的 Mark
    for (int k = 0; k < 4; ++k) {
        VirtualXydPlatform::Camera c;                                    // 20261007 ZJH 缺省当量 0.01、不转
        c.vCenterWorld = sim.vecObject0[static_cast<std::size_t>(k)];    // 20261007 ZJH 图像中心对准这颗 Mark
        sim.vecCam.push_back(c);                                         // 20261007 ZJH 收进
    }
    sim.dNoisePx = 0.0;   // 20261007 ZJH 无噪声
}

// 20261007 ZJH 分离 4 位工位 + 位置虚拟总开关 + 品种对象侧位置虚拟（模式 nObjMode）、尺寸为正
void configSep4ObjectVirtual(AlignEngineRig& rig, int nObjMode) {
    rig.ws.options.bPositionVirtualMode = true;   // 20261007 ZJH 系统总开关
    REQUIRE(rig.prepareStore());
    REQUIRE(rig.editProduct(0, [nObjMode](AlignProduct& p) {
        p.positionVirtual.bObjectEnable = true;   // 20261007 ZJH 对象侧开
        p.positionVirtual.nObjectMode = nObjMode;  // 20261007 ZJH 模式
        p.size.dObjectL1 = 100.0;                 // 20261007 ZJH 尺寸为正（Case3 参数校验不先拦）
        p.size.dObjectW1 = 50.0;                  // 20261007 ZJH 对象宽
        p.size.dTargetL2 = 100.0;                 // 20261007 ZJH 目标长
        p.size.dTargetW2 = 50.0;                  // 20261007 ZJH 目标宽
    }));
}

}  // namespace

TEST_CASE("P2-3 评审 M1 D-149：运行中经对位品种页（AlignPageModel）改产品尺寸 F1（对角补偿叠加尺寸差）→ 对位工具重载 → 下一条 FACO 就用新值，"
          "与停起之后算的逐值相同；不经界面、只改运行数据（同 FVPC 只落盘）不重载，仍用旧值") {
    VirtualXydPlatform sim;                    // 20261007 ZJH 虚拟平台
    sim.setupDefault(0.5, -0.4, 0.8, 0.0);    // 20261007 ZJH 不分离 2 位、对象相对目标错位、无噪声
    AlignEngineRig rig;                        // 20261007 ZJH 台架（不分离 2 位）
    wideLimitV(rig);   // 20261007 ZJH F1 改 2 mm 后平移约 2 mm
    REQUIRE(rig.editProduct(0, [](AlignProduct& p) {
        p.eOffsetCoord = OffsetCoordType::MarkCoordDiagonal;   // 20261007 ZJH 对角补偿：叠加尺寸差平移读 F1 / F2（P2-2a 起现取）
        p.arrOffset[0] = OffsetEntry{0.2, 0.1, 0.05};          // 20261007 ZJH 基础补偿非零（全零时 BV 不调补偿总控，F1 不起作用）
        p.size.dObjectL1 = 100.0;                              // 20261007 ZJH 产品尺寸（对角补偿要全部 > 0）
        p.size.dObjectW1 = 20.0;                               // 20261007 ZJH 对象宽
        p.size.dTargetL2 = 100.0;                              // 20261007 ZJH 目标长
        p.size.dTargetW2 = 20.0;                               // 20261007 ZJH 目标宽
        p.size.bOffsetXYEnable = true;                         // 20261007 ZJH 叠加尺寸差平移
        p.size.dF1 = 0.0;                                      // 20261007 ZJH 左边距 0：平移 0
        p.nPositionMode = 0;                                   // 20261007 ZJH 对角线取左上—右下
    }));
    worldV(rig, sim);                                          // 20261007 ZJH 真值标定、挂脚本 PLC、起引擎（启动时锁存 F1 = 0）
    PageOnRig page(rig);                                       // 20261007 ZJH 品种页接到台架
    REQUIRE(page.pModel->workstationName(0) == rig.ws.strName);   // 20261007 ZJH 品种页认得台架工位
    REQUIRE(rig.runCommand(20, {5}).nR == 0);   // 20261007 ZJH FTGT
    const Pose c1 = facoDisplay(rig);           // 20261007 ZJH F1 = 0
    QString strErr;                              // 20261007 ZJH 品种页拒写的原因
    const bool bSet = page.pModel->setProductValue(0, 0, QStringLiteral("productSize.f1"), QJsonValue(2.0), &strErr);   // 20261007 ZJH 品种页改 F1
    INFO("setProductValue: ", strErr.toStdString());
    REQUIRE(bSet);
    const Pose c2 = facoDisplay(rig);           // 20261007 ZJH 品种页改完的下一条 FACO
    rig.engine->stop();                          // 20261007 ZJH 停起 = 对位工具按品种重载
    startV(rig);                                 // 20261007 ZJH 重新起
    const Pose c3 = facoDisplay(rig);           // 20261007 ZJH 停起之后
    MESSAGE("C1 ", c1.dX, " ", c1.dY, " / C2 ", c2.dX, " ", c2.dY, " / C3 ", c3.dX, " ", c3.dY);
    CHECK(poseGap(c3, c1) > 0.5);               // 20261007 ZJH F1 起作用（约 2 mm）
    CHECK(poseGap(c2, c3) < 1e-9);              // 20261007 ZJH 品种页改后下一条指令就用新值（修前 = C1：锁存到停起才换）
    // 20261007 ZJH 不经界面、只改运行数据（PLC 的 FVPC 同此：只落盘）：对位工具不重载，仍用 F1 = 2
    REQUIRE(rig.editProduct(0, [](AlignProduct& p) { p.size.dF1 = 0.0; }));
    const Pose c4 = facoDisplay(rig);           // 20261007 ZJH 只改了运行数据之后
    CHECK(poseGap(c4, c3) < 1e-9);              // 20261007 ZJH 仍是 F1 = 2 的结果
}

TEST_CASE("P2-3 评审 m1 D-154 ④ 存虚拟对象偏移的扩展号越出 [0, 扩展数]（扩展数 + 1、−1）：一项都不写、这一步失败并点名扩展号"
          "（BV SetVirtualObjectMarkOffset 越界返回 FALSE 不写）；扩展号 0 照存；求偏移 / 手输的扩展号越界照 BV SetAlignExProductIndex 归 0") {
    VirtualXydPlatform sim;                    // 20261007 ZJH 虚拟平台
    setupVirtualObject(sim, 0.0, 0.0, 0.0);    // 20261007 ZJH 虚拟对象世界、不错位
    AlignEngineRig rig;   // 20261007 ZJH 不分离 2 位、扩展数 0
    for (AlignPositionConfig& pos : rig.ws.vecPositions) pos.virtualObject.strNode = QStringLiteral("V");   // 20261007 ZJH 虚拟对象节点
    REQUIRE(rig.prepareStore());               // 20261007 ZJH 运行数据
    REQUIRE(rig.editProduct(0, [](AlignProduct& p) {
        p.bVirtualObjectEnable = true;                                                          // 20261007 ZJH 开着虚拟对象（没开时 Save 什么都不改）
        p.vecVirtualObjectOffset = {OffsetEntry{1.0, 2.0, 0.0}, OffsetEntry{3.0, 4.0, 0.0}};    // 20261007 ZJH 已有的偏移
    }));
    worldV(rig, sim);                          // 20261007 ZJH 起引擎
    // 20261007 ZJH 扩展数 + 1 与 −1 两种越界
    for (int nEx : {1, -1}) {
        INFO("nEx=", nEx);
        AlignVirtualTeachRequest save = teachReq(AlignVirtualTeachOp::Save, 0, nEx);   // 20261007 ZJH 存偏移，扩展号越界
        save.vecOffsets = {Vec2{9.0, 9.0}, Vec2{9.0, 9.0}};                             // 20261007 ZJH 要存的值（不该进表）
        CHECK_FALSE(teach(rig, save));                                                // 20261007 ZJH 修前按 0 写进第 0 块、回成功
        CHECK(rig.status().virtualTeach.strLastError.contains(QStringLiteral("扩展号")));   // 20261007 ZJH 点名扩展号
        const AlignProduct* p = rig.store->products()->product(0);                    // 20261007 ZJH 品种 0（盘上那份的快照）
        REQUIRE(p != nullptr);
        REQUIRE(p->vecVirtualObjectOffset.size() == 2);                               // 20261007 ZJH 表长没变
        CHECK(p->vecVirtualObjectOffset[0].dX == 1.0);   // 20261007 ZJH 逐项不变
        CHECK(p->vecVirtualObjectOffset[0].dY == 2.0);
        CHECK(p->vecVirtualObjectOffset[1].dX == 3.0);
        CHECK(p->vecVirtualObjectOffset[1].dY == 4.0);
    }
    AlignVirtualTeachRequest save0 = teachReq(AlignVirtualTeachOp::Save, 0, 0);   // 20261007 ZJH 扩展号 0：照存
    save0.vecOffsets = {Vec2{9.0, 8.0}, Vec2{7.0, 6.0}};                           // 20261007 ZJH 新偏移
    CHECK(teach(rig, save0));                                                     // 20261007 ZJH 成功
    CHECK(rig.store->products()->product(0)->vecVirtualObjectOffset[1].dY == 6.0);   // 20261007 ZJH 写进去了
    // 20261007 ZJH 手输偏移的扩展号越界：照 BV 归 0、照常算（对位工具的扩展号随之为 0）
    REQUIRE(teach(rig, teachReq(AlignVirtualTeachOp::SnapObject, 0)));   // 20261007 ZJH 手输要求对象两位置都拍好
    REQUIRE(teach(rig, teachReq(AlignVirtualTeachOp::SnapObject, 1)));
    AlignVirtualTeachRequest manual = teachReq(AlignVirtualTeachOp::ComputeManual, 0, 5);   // 20261007 ZJH 扩展号 5（越界）
    manual.vecManual = {Vec2{1.5, -2.5}, Vec2{-3.0, 4.0}};                                  // 20261007 ZJH 手输偏移
    CHECK(teach(rig, manual));                                                              // 20261007 ZJH 照常成功
    CHECK(rig.status().nExProductIndex == 0);                                               // 20261007 ZJH 归 0
}

TEST_CASE("P2-3 评审 m5 D-152 R-103 位置虚拟只在分离 8 位生效、否则两侧都按没开：分离 4 位 + 对象模式 0——FCLB 标定对象位置 1 后不做虚拟拷贝"
          "（标定槽 2 不变；修前把对象槽 0 盖到目标标定槽 2）；对象模式 1——FOBJ 码 11 与 FAAL 闭环拍对象按普通口径 {0,1}"
          "（修前用对象模板拍目标相机 {2,3}），对位仍按 D-152 回失败") {
    {
        VirtualXydPlatform sim;            // 20261007 ZJH 虚拟平台
        setupSep4(sim);                    // 20261007 ZJH 分离 4 位布景
        AlignEngineRig rig(4, true);       // 20261007 ZJH 分离 4 位台架
        configSep4ObjectVirtual(rig, 0);   // 20261007 ZJH 对象模式 0（BV 拷 0→2、1→3）
        seedCalibV(rig, sim);              // 20261007 ZJH 真值标定
        {
            AlignCalibRecord rec = *rig.store->calib(0);   // 20261007 ZJH 标定参数：步长 1、不求精、不等延时
            // 20261007 ZJH 逐位置改标定参数
            for (AlignCalibPosition& pos : rec.vecPositions) {
                pos.param.poseStep = Pose{1.0, 1.0, 1.0};   // 20261007 ZJH 走位步长
                pos.param.nRefineTimes = 0;                 // 20261007 ZJH 不求精
                pos.param.nSearchDelayMs = 0;               // 20261007 ZJH 不等
            }
            rec.vecSlots[2].info.vBenchPlatform = Vec2{123.0, 456.0};   // 20261007 ZJH 目标标定槽 2 做个记号：不该被盖
            QString e;                                                  // 20261007 ZJH 落盘失败原因
            REQUIRE(rig.store->saveCalib(0, rec, &e));
        }
        rig.opts.nCalibMoveSettleMs = 0;      // 20261007 ZJH 走位后不等
        rig.opts.nCalibRefineSettleMs = 0;    // 20261007 ZJH 求精后不等
        rig.opts.nMmvaTimeoutMs = 3000;       // 20261007 ZJH 出错别卡 30 s
        sim.attach(rig.io, rig.port);         // 20261007 ZJH 挂脚本 PLC 与计算端口
        sim.publishAxes(rig.io);              // 20261007 ZJH 写当前轴位
        startV(rig);                          // 20261007 ZJH 起引擎
        const PlcReply r = rig.runCommand(10, {1, 1}, {}, 20000);   // 20261007 ZJH FCLB 标定号 1（位置 0）
        REQUIRE(r.bDone);
        INFO(rig.status().strLastError.toStdString());
        REQUIRE(r.nR == 0);                                         // 20261007 ZJH 标定成功
        const std::shared_ptr<const AlignCalibRecord> pRec = rig.store->calib(0);   // 20261007 ZJH 标定后的记录
        REQUIRE(pRec);
        REQUIRE(pRec->vecSlots.size() >= 3);
        CHECK(pRec->vecSlots[2].info.vBenchPlatform.dX == 123.0);   // 20261007 ZJH 没拷
        CHECK(pRec->vecSlots[2].info.vBenchPlatform.dY == 456.0);
    }
    {
        VirtualXydPlatform sim;            // 20261007 ZJH 虚拟平台
        setupSep4(sim);                    // 20261007 ZJH 分离 4 位布景
        AlignEngineRig rig(4, true);       // 20261007 ZJH 分离 4 位台架
        configSep4ObjectVirtual(rig, 1);   // 20261007 ZJH 对象模式 1（BV 实拍 {2,3}）
        worldV(rig, sim);                  // 20261007 ZJH 真值标定、起引擎
        REQUIRE(rig.runCommand(20, {12}).nR == 0);   // 20261007 ZJH FTGT 码 11：目标侧没开，拍后半 {2,3}
        CHECK(lastRequestedPositions(rig) == std::vector<int>{2, 3});
        rig.port.clearRecords();
        const PlcReply r = rig.runCommand(32, {1}, {}, 20000);   // 20261007 ZJH FAAL
        REQUIRE(r.bDone);
        CHECK(requestedPositions(rig) == std::set<int>{0, 1});   // 20261007 ZJH 闭环拍对象：普通口径前半
        CHECK(r.nR == -1);                                        // 20261007 ZJH 对位分派仍按 D-152 回 −10
        CHECK(rig.status().eLastError == AlignErrCode::AlignDeviationFailed);
        REQUIRE(rig.runCommand(25, {12}).bDone);   // 20261007 ZJH FOBJ 码 11：普通口径前半
        CHECK(lastRequestedPositions(rig) == std::vector<int>{0, 1});
    }
}
