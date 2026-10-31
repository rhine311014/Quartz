// 20261006 ZJH BetterVision 对位复刻 P2-2b：引擎侧的 P2 指令扩展规格用例。
// 夹具同 TestAlignEngineP2：AlignEngineRig（双字分体、B=100、T=200、指数 3/3/3）+ VirtualXydPlatform（真值标定、不加噪声，结果精确），
// 个别用例换成假端口固定像点。
// 覆盖：R-066（对位工具状态跨启停 / 切品种保留）、跨 PC 目标（S-CMD-16：FGTW / FGTP 写临时区、FACO 等读临时区）、
//       FGAP / FGTC（S-SNP-11、03-AC-18）、FTGG / FOBG、FWLD / FWDR / FGOW、FSPE、FCPI（S-CMD-17）、FPEP / FPCP / FPRN、
//       尺寸复核（S-IN-04、S-SNP-12、03-AC-19）、手动选点的引擎侧（S-HSK-12、04 §4.6、QU-10）。
// 期望值抄 03 §1.7 / §2.10–§2.44 / §6，05 §4.1 / §7.7 / §10.1，04 §4.6 / §8.3，10 章 S-* 条目与差异登记表 P2-2b 一节。
#include <doctest/doctest.h>
#include "AlignEngineSimSupport.h"
#include <QElapsedTimer>  // 20261006 ZJH FCPI 等待与手动选点超时的计时
#include <QThread>        // 20261006 ZJH 等待
#include <QJsonObject>    // 20261006 ZJH P2-2b 评审 m10：平台表原值（拾取 / 点胶开关）
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <vector>

using namespace quartz::align;
using quartz::test::AlignEngineRig;
using quartz::test::BvMemoryIo;
using quartz::test::FakePositionPort;
using quartz::test::PlcReply;
using quartz::test::VirtualXydPlatform;

namespace {

constexpr int kB = AlignEngineRig::kB;   // 20261006 ZJH 基址 100
constexpr int kT = 200;                  // 20261006 ZJH 临时区 T（BvAbsoluteAreas 缺省 200）

// 20261006 ZJH 物理量 → PLC 整数（指数 3，四舍五入远离零，与 BvLink 同口径）
std::int32_t ints(double v) {
    return static_cast<std::int32_t>(std::lround(v * 1000.0));
}

// 20261006 ZJH 起引擎（失败把原因打出来）
void startB(AlignEngineRig& rig) {
    QString strErr;
    const bool bOk = rig.start(&strErr);
    INFO("start: ", strErr.toStdString());
    REQUIRE(bOk);
}

// 20261006 ZJH 真值标定写进品种 nProduct（基准轴位 0）：全部结果槽（含多标定扩展的槽 c = i + N·e）都按位置 c mod N 的真值
void seedCalibB(AlignEngineRig& rig, VirtualXydPlatform& sim, int nProduct = 0) {
    REQUIRE(rig.prepareStore());
    AlignCalibRecord rec = AlignCalibRecord::makeDefault(rig.ws.storeShape());
    const int nN = rig.ws.nPositionNum;
    for (int c = 0; c < static_cast<int>(rec.vecSlots.size()); ++c) {
        rec.vecSlots[c].info = sim.trueCalib(c % nN, Axis3());
    }
    QString e;
    REQUIRE(rig.store->saveCalib(nProduct, rec, &e));
}

// 20261006 ZJH 搭世界：真值标定、挂脚本 PLC 与计算端口、写当前轴位、起引擎
void worldB(AlignEngineRig& rig, VirtualXydPlatform& sim) {
    seedCalibB(rig, sim);
    sim.attach(rig.io, rig.port);
    sim.publishAxes(rig.io);
    startB(rig);
}

// 20261006 ZJH 改品种 0 某位置的标定参数「畸变校正」开关（开 = 这个位置的像素→平台换算报不支持，对象侧按 K-11 沿用旧值）
void setDistortionB(AlignEngineRig& rig, int nPos, int nValue) {
    const std::shared_ptr<const AlignCalibRecord> pRec = rig.store->calib(0);
    REQUIRE(pRec);
    AlignCalibRecord rec = *pRec;
    REQUIRE(nPos < rec.vecPositions.size());
    rec.vecPositions[nPos].param.nEnableDisCor = nValue;
    QString e;
    REQUIRE(rig.store->saveCalib(0, rec, &e));
}

// 20261006 ZJH 分离 4 位的布景（同 TestAlignEngineP2）：位置 0/1 是对象相机（取料位 y≈0），2/3 是目标相机（装配位 y≈300）
void setupSeparateB(VirtualXydPlatform& sim, double dDx, double dDy, double dDeg) {
    sim.vecTarget = {Vec2{0.0, 0.0}, Vec2{0.0, 0.0}, Vec2{-50.0, 300.0}, Vec2{50.0, 300.0}};
    sim.vecObject0 = {VirtualXydPlatform::rotate(Vec2{-50.0, 0.0}, dDeg) + Vec2{dDx, dDy},
                      VirtualXydPlatform::rotate(Vec2{50.0, 0.0}, dDeg) + Vec2{dDx, dDy}, Vec2{-49.6, 300.3}, Vec2{50.4, 299.8}};
    sim.vRotCenter0 = Vec2{3.0, -4.0};
    const double arrCx[4] = {-50.0, 50.0, -50.0, 50.0};          // 20261006 ZJH 相机中心 X
    const double arrCy[4] = {0.0, 0.0, 300.0, 300.0};            // 20261006 ZJH 相机中心 Y
    const double arrRot[4] = {0.5, -0.7, 0.2, -0.3};             // 20261006 ZJH 相机转角
    const double arrScale[4] = {0.01, 0.0105, 0.0098, 0.0102};   // 20261006 ZJH 像素当量
    sim.vecCam.clear();
    for (int k = 0; k < 4; ++k) {
        VirtualXydPlatform::Camera c;
        c.vCenterWorld = Vec2{arrCx[k], arrCy[k]};
        c.dRotDeg = arrRot[k];
        c.dScale = arrScale[k];
        sim.vecCam.push_back(c);
    }
    sim.dNoisePx = 0.0;
}

// 20261006 ZJH 读 T 区 n 个双字
std::vector<std::int32_t> peekTB(AlignEngineRig& rig, int n) {
    return rig.io.with([&](BvMemoryIo& m) { return m.peekDwords(kT, n); });
}

// 20261006 ZJH 往 T 区写一串双字（跨 PC 用例扮另一台工控机写好的临时区）
void pokeTB(AlignEngineRig& rig, const std::vector<std::int32_t>& vec) {
    rig.io.with([&](BvMemoryIo& m) {
        m.pokeDwords(kT, vec);
        return 0;
    });
}

// 20261006 ZJH 这条指令期间写某地址（起址精确相等）的全部写操作，按先后
std::vector<BvMemoryIo::Op> writesAtB(const PlcReply& r, int nAddr) {
    std::vector<BvMemoryIo::Op> vec;
    for (const BvMemoryIo::Op& op : r.vecOps) {
        if (op.bWrite && op.nAddr == nAddr) vec.push_back(op);
    }
    return vec;
}

// 20261006 ZJH 一个双字操作数（低字在前）
std::int32_t dwordOf(const BvMemoryIo::Op& op) {
    REQUIRE(op.vecWords.size() >= 2);
    return static_cast<std::int32_t>(static_cast<std::uint32_t>(op.vecWords[0]) | (static_cast<std::uint32_t>(op.vecWords[1]) << 16));
}

// 20261006 ZJH 假端口某工位的模板 0 结果（找到、指定像点）
void stationMark(AlignEngineRig& rig, int k, double dX, double dY, int nW = 2448, int nH = 2048) {
    FakePositionPort::Station st;
    st.nWidth = nW;
    st.nHeight = nH;
    for (FakePositionPort::Mark& mk : st.arrCand) {
        mk.dX = dX;
        mk.dY = dY;
    }
    rig.port.setStation(QStringLiteral("S%1").arg(k), st);
}

// 20261006 ZJH 只建运行数据、不写标定的引擎（假端口固定像点的用例）
void startPlain(AlignEngineRig& rig) {
    REQUIRE(rig.prepareStore());
    startB(rig);
}

// 20261006 ZJH 手动选点替身端口：按脚本应答（点在哪、隔几次查询才点、取消、永不应答）
class FakeManualPickPort final : public IManualPickPort {
public:
    enum class Mode { Pick, Cancel, Never };   // 20261006 ZJH 应答方式
    void setMode(Mode e) { std::lock_guard<std::mutex> l(m_mutex); m_eMode = e; }
    void setPoint(double dX, double dY) { std::lock_guard<std::mutex> l(m_mutex); m_dX = dX; m_dY = dY; }
    void setPollsBeforeAnswer(int n) { std::lock_guard<std::mutex> l(m_mutex); m_nPollsBefore = n; }
    void setUnavailable(bool b) { std::lock_guard<std::mutex> l(m_mutex); m_bUnavailable = b; }
    // 20261006 ZJH P2-2b 评审 m8：对话框给出的辅助点 k（不设 = 0，同「对话框没给」）
    void setAux(int k, double dX, double dY) { std::lock_guard<std::mutex> l(m_mutex); m_arrAux[static_cast<std::size_t>(k)] = PosAux{dX, dY, 0.0}; }
    std::vector<ManualPickRequest> requests() { std::lock_guard<std::mutex> l(m_mutex); return m_vecReq; }
    std::vector<quint64> cancels() { std::lock_guard<std::mutex> l(m_mutex); return m_vecCancel; }

    bool beginPick(const ManualPickRequest& req, QString* pErr) override {
        std::lock_guard<std::mutex> l(m_mutex);
        if (m_bUnavailable) {
            if (pErr != nullptr) *pErr = QStringLiteral("no ui");
            return false;
        }
        m_vecReq.push_back(req);
        m_nPolls = 0;
        return true;
    }
    ManualPickState pollPick(quint64, ManualPickResult* pOut) override {
        std::lock_guard<std::mutex> l(m_mutex);
        ++m_nPolls;
        if (m_eMode == Mode::Never || m_nPolls <= m_nPollsBefore) return ManualPickState::Pending;
        if (m_eMode == Mode::Cancel) return ManualPickState::Cancelled;
        pOut->dX = m_dX;
        pOut->dY = m_dY;
        pOut->dAngleDeg = 0.0;
        pOut->arrAux = m_arrAux;   // 20261006 ZJH P2-2b 评审 m8：整个 CCoordPos（含辅助点）
        return ManualPickState::Picked;
    }
    void cancelPick(quint64 nRequestId) override {
        std::lock_guard<std::mutex> l(m_mutex);
        m_vecCancel.push_back(nRequestId);
    }

private:
    std::mutex m_mutex;
    Mode m_eMode = Mode::Pick;
    double m_dX = 0.0;
    double m_dY = 0.0;
    int m_nPollsBefore = 0;
    int m_nPolls = 0;
    bool m_bUnavailable = false;
    std::array<PosAux, 4> m_arrAux{};   // 20261006 ZJH P2-2b 评审 m8：对话框给出的辅助点
    std::vector<ManualPickRequest> m_vecReq;
    std::vector<quint64> m_vecCancel;
};

}  // namespace

// ============================================================================
// 20261006 ZJH R-066（主会话裁定：照 BV）——对位工具不因切品种 / 挂起恢复而重建：最近输出、残留偏差、K-11 旧值表跨启停与 FSPC 保留
// ============================================================================

TEST_CASE("R-066 FGPO 回的最近一次产品偏差跨停 / 起与 FSPC 保留（BV 对位工具只在为空时新建，VA:30607-30609；修前 loadRuntime 清零）") {
    VirtualXydPlatform sim;
    sim.setupDefault(0.6, -0.4, 0.9, 0.0);
    AlignEngineRig rig;
    worldB(rig, sim);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);   // 20261006 ZJH FTGT
    REQUIRE(rig.runCommand(25, {5}).nR == 0);   // 20261006 ZJH FOBJ
    REQUIRE(rig.runCommand(30, {1}).nR == 0);   // 20261006 ZJH FACO：算出产品偏差 P
    const Pose p = rig.status().lastOutputs.poseProduct;   // 20261006 ZJH 最近一次的 P
    REQUIRE(std::fabs(p.dX) + std::fabs(p.dY) > 0.1);        // 20261006 ZJH 非零（否则清零与保留分不出来）
    const std::vector<std::int32_t> vecP{ints(p.dX), ints(p.dY), ints(p.dDeg)};   // 20261006 ZJH 期望的 BK 区
    PlcReply r = rig.runCommand(67);            // 20261006 ZJH FGPO
    REQUIRE(r.nR == 0);
    CHECK(r.vecBackup == vecP);
    rig.engine->stop();                         // 20261006 ZJH 停 / 起（= BV 挂起 / 恢复）
    startB(rig);
    CHECK(rig.status().bHasOutputs);            // 20261006 ZJH 修前启动即清零
    r = rig.runCommand(67);
    REQUIRE(r.nR == 0);
    CHECK(r.vecBackup == vecP);                 // 20261006 ZJH 修前 (0,0,0)
    REQUIRE(rig.runCommand(5, {2}).nR == 0);    // 20261006 ZJH FSPC 切到品种 2
    r = rig.runCommand(67);
    REQUIRE(r.nR == 0);
    CHECK(r.vecBackup == vecP);                 // 20261006 ZJH 修前 (0,0,0)
}

TEST_CASE("R-066 S-HSK-10 FALG 失败回复的 A = a0 + 残留平台偏差：停 / 起与 FSPC 后残留偏差仍在（P1-4 评审 F4「切品种后为 0」订正）") {
    VirtualXydPlatform sim;
    sim.setupDefault(0.6, -0.4, 0.9, 0.0);   // 20261006 ZJH 平台在 0：a0 = (0,0,0)，A 就是残留偏差的那一份
    AlignEngineRig rig;
    worldB(rig, sim);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);   // 20261006 ZJH FTGT
    REQUIRE(rig.runCommand(25, {5}).nR == 0);   // 20261006 ZJH FOBJ
    REQUIRE(rig.runCommand(30, {1}).nR == 0);   // 20261006 ZJH FACO（对象随之被消耗）
    const PlcReply r0 = rig.runCommand(31, {1});   // 20261006 ZJH FALG：对象没拍，失败，带入口现算的 A
    REQUIRE(r0.bDone);
    REQUIRE(r0.nR == -1);
    REQUIRE(r0.vecMovePos != std::vector<std::int32_t>{0, 0, 0});   // 20261006 ZJH 残留偏差非零
    rig.engine->stop();
    startB(rig);
    PlcReply r = rig.runCommand(31, {1});
    REQUIRE(r.bDone);
    CHECK(r.nR == -1);
    CHECK(r.vecMovePos == r0.vecMovePos);       // 20261006 ZJH 修前残留偏差清零：带 a0 = (0,0,0)
    REQUIRE(rig.runCommand(5, {2}).nR == 0);    // 20261006 ZJH FSPC 切到品种 2（没有 SearchData：a0 = 0）
    r = rig.runCommand(31, {1});
    REQUIRE(r.bDone);
    CHECK(r.nR == -1);
    CHECK(r.vecMovePos == r0.vecMovePos);       // 20261006 ZJH 修前 (0,0,0)
}

TEST_CASE("R-066 S-HSK-10 拍完即对位失败带的轴位跨停 / 起保留（D-046 订正：没对过才是 0）") {
    VirtualXydPlatform sim;
    sim.setupDefault(0.6, -0.4, 0.9, 0.0);
    AlignEngineRig rig;
    rig.ws.options.bAlignAfterSearch = true;   // 20261006 ZJH 开拍完即对位
    worldB(rig, sim);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);   // 20261006 ZJH FTGT（P4 = 0 不对位）
    REQUIRE(rig.runCommand(25, {5}).nR == 0);   // 20261006 ZJH FOBJ
    REQUIRE(rig.runCommand(30, {1}).nR == 0);   // 20261006 ZJH FACO：对象被消耗、留下最近输出
    const Axis3 a = rig.status().lastOutputs.axisAbsolute;   // 20261006 ZJH 最近一次的绝对位
    const std::vector<std::int32_t> vecA{ints(a.dX), ints(a.dY), ints(a.dD)};
    REQUIRE(vecA != std::vector<std::int32_t>{0, 0, 0});
    rig.engine->stop();
    startB(rig);
    const PlcReply r = rig.runCommand(20, {5, 0, 0, 5});   // 20261006 ZJH FTGT + 拍完即对位（绝对）：对象没拍好，对位失败
    REQUIRE(r.bDone);
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::ObjectSearchErr);
    CHECK(r.vecMovePos == vecA);                // 20261006 ZJH 修前没有输出：带 (0,0,0)
}

TEST_CASE("R-066 K-11 对象单点换算失败沿用的旧值跨停 / 起保留（分离 4 位）：停 / 起后同一次拍照、对象位置 2 换算失败，偏差与停之前逐值相同") {
    VirtualXydPlatform sim;
    setupSeparateB(sim, 1.2, -0.7, 0.8);
    AlignEngineRig rig(4, true);
    worldB(rig, sim);
    REQUIRE(rig.runCommand(20, {12}).nR == 0);  // 20261006 ZJH FTGT 后半
    REQUIRE(rig.runCommand(25, {12}).nR == 0);  // 20261006 ZJH FOBJ 前半
    // 20261006 ZJH FACO：旧值表里留下这一次的对象点。对象在取料位、目标在装配位（跨 300 mm）必超限——超限照样回「O + 原始补偿」，
    // 偏差逐值可比（S-CMD-02），比的是对位计算本身
    const PlcReply rRef = rig.runCommand(30, {1});
    REQUIRE(rRef.bDone);
    REQUIRE(rig.status().eLastError == AlignErrCode::PlatformMoveOverFlow);
    rig.engine->stop();
    startB(rig);
    REQUIRE(rig.runCommand(25, {12}).nR == 0);  // 20261006 ZJH 同一处再拍对象（超限的 FACO 不消耗拍照状态）
    setDistortionB(rig, 1, 1);                  // 20261006 ZJH 对象位置 2 换算报不支持 → K-11 沿用旧值
    const PlcReply r = rig.runCommand(30, {1});
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    CHECK(rig.status().eLastError == AlignErrCode::PlatformMoveOverFlow);   // 20261006 ZJH 同样算成、同样超限
    CHECK(r.nR == rRef.nR);
    CHECK(r.vecMovePos == rRef.vecMovePos);     // 20261006 ZJH 修前旧值表被清成 0，位置 2 按 (0,0) 算出无意义偏差
}

// ============================================================================
// 20261006 ZJH FGAP / FGTC（S-SNP-11、03-AC-18）
// ============================================================================

TEST_CASE("S-SNP-11 03-AC-18 FGAP：dX = x − ⌊W/2⌋、dY = y − ⌊H/2⌋、dD = 0 写 B+64（像素也乘长度倍率），回 [24, 0]；不读轴位，成功落盘") {
    AlignEngineRig rig;
    stationMark(rig, 0, 1300.5, 1000.25, 2449, 2047);   // 20261006 ZJH 奇数宽高：⌊W/2⌋ = 1224、⌊H/2⌋ = 1023（LONG 整除）
    startPlain(rig);
    const PlcReply r = rig.runCommand(24, {1, 1});      // 20261006 ZJH FGAP 位置 1、模板 1（候补关只允许 1）
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    CHECK(r.bTriggered);
    CHECK(r.nCode == 24);
    CHECK(r.nR == 0);
    CHECK(r.vecMovePos == std::vector<std::int32_t>{ints(76.5), ints(-22.75), 0});
    CHECK(r.readsAt(kB + 14) == 0);                     // 20261006 ZJH 不读轴位
    const AlignEngineStatus s = rig.status();
    REQUIRE(s.vecObject.size() == 2);
    CHECK(s.vecObject[0].bValid);
    CHECK(s.vecObject[0].dX == 1300.5);
    const std::shared_ptr<const AlignSearchData> pSd = rig.store->searchData(0);
    REQUIRE(pSd);
    REQUIRE(pSd->vecObject.size() == 2);
    CHECK(pSd->vecObject[0].bValid);                    // 20261006 ZJH SaveAlignPos（缺省开）且非自动对位：落盘
}

TEST_CASE("S-SNP-11 FGAP 偏差超出图像（|dX| > 2⌊W/2⌋）：回 [24, −1]、记 2028，B+64 照写算出的偏差") {
    AlignEngineRig rig;
    stationMark(rig, 0, 3700.0, 1000.0, 2449, 2047);
    startPlain(rig);
    const PlcReply r = rig.runCommand(24, {1, 1});
    REQUIRE(r.bDone);
    CHECK(r.nCode == 24);
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::ObjectImageSizeWarn);
    CHECK(r.vecMovePos == std::vector<std::int32_t>{ints(2476.0), ints(-23.0), 0});
}

TEST_CASE("03 §1.5 FGAP 候补：产品候补关时 P2 只能是 1，否则参数错（5000）回失败；候补开时 P2 = 3 只搜模板 2、P2 = 7 只搜模板 0") {
    AlignEngineRig rig;
    startPlain(rig);
    PlcReply r = rig.runCommand(24, {1, 2});            // 20261006 ZJH 候补关、P2 = 2
    REQUIRE(r.bDone);
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::CmdParamIsError);
    rig.engine->stop();
    REQUIRE(rig.editProduct(0, [](AlignProduct& p) {
        p.object.bCandidateEnable = true;
        p.object.arrCandidateValid[2] = true;           // 20261006 ZJH 候补 2 启用（未启用的候补线程层跳过，04 §4.3）
    }));
    startB(rig);
    rig.port.clearRecords();
    r = rig.runCommand(24, {1, 3});
    REQUIRE(r.bDone);
    CHECK(r.nR == 0);
    QVector<FakePositionPort::Call> vecCalls = rig.port.calls();
    REQUIRE(vecCalls.size() == 1);
    REQUIRE(vecCalls[0].vecReq.size() == 1);
    CHECK(vecCalls[0].vecReq[0].nCandStart == 2);
    CHECK(vecCalls[0].vecReq[0].nCandEnd == 2);
    rig.port.clearRecords();
    REQUIRE(rig.runCommand(24, {1, 7}).nR == 0);
    vecCalls = rig.port.calls();
    REQUIRE(vecCalls.size() == 1);
    CHECK(vecCalls[0].vecReq[0].nCandStart == 0);
    CHECK(vecCalls[0].vecReq[0].nCandEnd == 0);
}

TEST_CASE("S-SNP-11 03-AC-18 FGTC：目标相对图像中心的偏差写 B+64、回 [63, 0]；不读轴位、写目标结果槽") {
    AlignEngineRig rig;
    stationMark(rig, 1, 2000.0, 100.0);                 // 20261006 ZJH 2448 × 2048：中心 (1224, 1024)
    startPlain(rig);
    const PlcReply r = rig.runCommand(63, {2, 1});      // 20261006 ZJH FGTC 位置 2
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    CHECK(r.nCode == 63);
    CHECK(r.nR == 0);
    CHECK(r.vecMovePos == std::vector<std::int32_t>{ints(776.0), ints(-924.0), 0});
    CHECK(r.readsAt(kB + 14) == 0);
    const AlignEngineStatus s = rig.status();
    REQUIRE(s.vecTarget.size() == 2);
    CHECK(s.vecTarget[1].bValid);
    CHECK(s.vecTarget[1].dX == 2000.0);
}

TEST_CASE("S-SNP-11 FGTC 偏差超出图像：回 [63, −1]、记 2030") {
    AlignEngineRig rig;
    stationMark(rig, 0, -2500.0, 100.0);
    startPlain(rig);
    const PlcReply r = rig.runCommand(63, {1, 1});
    REQUIRE(r.bDone);
    CHECK(r.nCode == 63);
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::ImageCenterSizeWarn);
    CHECK(r.vecMovePos == std::vector<std::int32_t>{ints(-3724.0), ints(-924.0), 0});
}

// ============================================================================
// 20261006 ZJH FTGG / FOBG（03 §2.10 / §2.14；X-22【修】回到收到指令的口、字段不错位）
// ============================================================================

TEST_CASE("X-22 03 §2.10 FTGG：不拍照，回读目标位置 P1 的像点，B+64 写 [x, y]（D 不写、不排 YXD），回 [23, 0]") {
    AlignEngineRig rig;
    rig.ws.comm.bOrderYxd = true;                       // 20261006 ZJH YXD 也不交换（K-19）
    stationMark(rig, 0, 100.25, 200.5);
    startPlain(rig);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);           // 20261006 ZJH FTGT 两个位置
    const qsizetype nCallsBefore = rig.port.calls().size();
    const PlcReply r = rig.runCommand(23, {1}, {}, 5000, [](BvMemoryIo& m) { m.pokeDwords(kB + 68, {777}); });   // 20261006 ZJH B+68 放哨兵
    REQUIRE(r.bDone);
    CHECK(r.nCode == 23);
    CHECK(r.nR == 0);
    CHECK(r.vecMovePos == std::vector<std::int32_t>{ints(100.25), ints(200.5), 777});
    CHECK(rig.port.calls().size() == nCallsBefore);     // 20261006 ZJH 不拍照
}

TEST_CASE("03 §2.10 FTGG 位置越界 / 像点超出图像：回 [23, −1]，B+64 写 [0, 0]") {
    AlignEngineRig rig;
    stationMark(rig, 0, 3000.0, 200.0);                 // 20261006 ZJH x = 3000 > W = 2448
    startPlain(rig);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);
    PlcReply r = rig.runCommand(23, {3});               // 20261006 ZJH 位置 3（N = 2）
    REQUIRE(r.bDone);
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::CmdParamIsError);
    CHECK(r.vecMovePos[0] == 0);
    CHECK(r.vecMovePos[1] == 0);
    r = rig.runCommand(23, {1});                        // 20261006 ZJH 位置 1 的 x 超出图像
    REQUIRE(r.bDone);
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::TargetImageSizeWarn);
    CHECK(r.vecMovePos[0] == 0);
}

TEST_CASE("X-22 03 §2.14 FOBG：回读对象位置 P1 的像点 [x, y]，回 [28, 0]") {
    AlignEngineRig rig;
    stationMark(rig, 1, 310.5, 420.75);
    startPlain(rig);
    REQUIRE(rig.runCommand(25, {5}).nR == 0);           // 20261006 ZJH FOBJ 两个位置
    const PlcReply r = rig.runCommand(28, {2});
    REQUIRE(r.bDone);
    CHECK(r.nCode == 28);
    CHECK(r.nR == 0);
    CHECK(r.vecMovePos[0] == ints(310.5));
    CHECK(r.vecMovePos[1] == ints(420.75));
}

// ============================================================================
// 20261006 ZJH FWLD / FWDR / FGOW（03 §2.24 / §2.28 / §2.29）
// ============================================================================

TEST_CASE("X-22 03 §2.24 FWLD：目标 / 对象位置的平台坐标 [X, Y] 写 B+64（D 不写），回 [53, 0]；不看该位置的 OK") {
    VirtualXydPlatform sim;
    sim.setupDefault(0.6, -0.4, 0.0, 0.0);              // 20261006 ZJH 旋转中心 (3, −4)；目标 (±50, 0)；对象 = 目标 + (0.6, −0.4)
    AlignEngineRig rig;
    worldB(rig, sim);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);           // 20261006 ZJH FTGT
    PlcReply r = rig.runCommand(53, {0, 1}, {}, 5000, [](BvMemoryIo& m) { m.pokeDwords(kB + 68, {777}); });   // 20261006 ZJH 目标位置 1
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    CHECK(r.nCode == 53);
    CHECK(r.nR == 0);
    CHECK(std::abs(r.vecMovePos[0] - ints(-53.0)) <= 1);   // 20261006 ZJH (−50, 0) − (3, −4)
    CHECK(std::abs(r.vecMovePos[1] - ints(4.0)) <= 1);
    CHECK(r.vecMovePos[2] == 777);                         // 20261006 ZJH D 不写
    REQUIRE(rig.runCommand(25, {5}).nR == 0);              // 20261006 ZJH FOBJ
    r = rig.runCommand(53, {1, 2});                        // 20261006 ZJH 对象位置 2
    REQUIRE(r.bDone);
    CHECK(r.nR == 0);
    CHECK(std::abs(r.vecMovePos[0] - ints(47.6)) <= 1);    // 20261006 ZJH (50.6, −0.4) − (3, −4)
    CHECK(std::abs(r.vecMovePos[1] - ints(3.6)) <= 1);
}

TEST_CASE("X-22 03 §2.28 FWDR：Mark 到旋转中心的半径 r = √(X² + Y²) 写 B+64 一个值（BV 成功回复漏传口、半径根本没写出），回 [61, 0]") {
    VirtualXydPlatform sim;
    sim.setupDefault(0.6, -0.4, 0.0, 0.0);
    AlignEngineRig rig;
    worldB(rig, sim);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);
    const PlcReply r = rig.runCommand(61, {0, 1}, {}, 5000, [](BvMemoryIo& m) { m.pokeDwords(kB + 66, {777, 777}); });
    REQUIRE(r.bDone);
    CHECK(r.nCode == 61);
    CHECK(r.nR == 0);
    CHECK(std::abs(r.vecMovePos[0] - ints(std::hypot(53.0, 4.0))) <= 1);
    CHECK(r.vecMovePos[1] == 777);                         // 20261006 ZJH 只写一个值
}

TEST_CASE("03 §2.24 FWLD / FWDR 类型不是 0 / 1、位置越界：回失败（5000），B+64 写 0") {
    AlignEngineRig rig;
    startPlain(rig);
    PlcReply r = rig.runCommand(53, {2, 1});
    REQUIRE(r.bDone);
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::CmdParamIsError);
    r = rig.runCommand(53, {0, 3});
    REQUIRE(r.bDone);
    CHECK(r.nR == -1);
    CHECK(r.vecMovePos[0] == 0);
    r = rig.runCommand(61, {1, 0});                        // 20261006 ZJH 位置 0 → −1
    REQUIRE(r.bDone);
    CHECK(r.nCode == 61);
    CHECK(r.nR == -1);
}

TEST_CASE("X-22 X-31 03 §2.29 FGOW：拍对象、取该位置平台坐标、按输出反向开关取反写 [X, Y]，回 [62, 0]；成功不把其它位置的对象 OK 置真（【修】）") {
    VirtualXydPlatform sim;
    sim.setupDefault(0.6, -0.4, 0.0, 0.0);
    AlignEngineRig rig;
    REQUIRE(rig.editProduct(0, [](AlignProduct& p) { p.outputReverse.bReverseX = true; }));
    worldB(rig, sim);
    const PlcReply r = rig.runCommand(62, {1, 1}, {}, 5000, [](BvMemoryIo& m) { m.pokeDwords(kB + 68, {777}); });
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    CHECK(r.nCode == 62);
    CHECK(r.nR == 0);
    CHECK(std::abs(r.vecMovePos[0] - ints(52.4)) <= 1);    // 20261006 ZJH (−49.4, −0.4) − (3, −4) = (−52.4, 3.6)，X 取反
    CHECK(std::abs(r.vecMovePos[1] - ints(3.6)) <= 1);
    CHECK(r.vecMovePos[2] == 777);
    const AlignEngineStatus s = rig.status();
    REQUIRE(s.vecObject.size() == 2);
    CHECK(s.vecObject[0].bValid);
    CHECK_FALSE(s.vecObject[1].bValid);                    // 20261006 ZJH BV 把其它位置置真（X-31），Quartz 不动
}

TEST_CASE("X-55 03 §2.29 FGOW 位置越界：按 BV 不回复；候补关时 P2 ≠ 1 回失败（5000）") {
    AlignEngineRig rig;
    startPlain(rig);
    PlcReply r = rig.runCommand(62, {3, 1});
    REQUIRE(r.bDone);
    CHECK_FALSE(r.bTriggered);
    CHECK(r.writesAfterClear() == 0);
    r = rig.runCommand(62, {1, 2});
    REQUIRE(r.bDone);
    CHECK(r.nCode == 62);
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::CmdParamIsError);
}

// ============================================================================
// 20261006 ZJH 跨 PC 目标：FGTW / FGTP 写临时区、FACO 等读临时区（S-CMD-16、03 §1.7 / §2.41 / §2.43、05 §10.1）
// ============================================================================

TEST_CASE("S-CMD-16 05-AC-28 03 §2.41 FGTW（分离 4 位、P1 = 12 后半）：T 写 8n+1 = [2, (2,X,Y,D), (3,X,Y,D), (2,轴X,轴Y,轴D), (3,…)]，"
          "位置号 0 起原样（03 §5 裁定 8）、不排 YXD；回 [91, 0]、目标已拍好") {
    VirtualXydPlatform sim;
    setupSeparateB(sim, 1.2, -0.7, 0.8);
    AlignEngineRig rig(4, true);
    rig.ws.comm.bOrderYxd = true;                       // 20261006 ZJH 数据帧不受 YXD 影响（K-19）
    seedCalibB(rig, sim);
    sim.attach(rig.io, rig.port);
    sim.setAxes(Axis3{1.5, -2.0, 0.3});                 // 20261006 ZJH 平台当前位：目标拍照轴位
    sim.publishAxes(rig.io);
    rig.io.with([](BvMemoryIo& m) {                     // 20261006 ZJH YXD：PLC 的当前轴位区按 [Y, X, D] 放（替身按 XYD 写，这里改排）
        m.pokeDwords(kB + 14, {ints(-2.0), ints(1.5), ints(0.3)});
        return 0;
    });
    startB(rig);
    const PlcReply r = rig.runCommand(91, {12});        // 20261006 ZJH FGTW 码 11 = 后半
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    CHECK(r.nCode == 91);
    CHECK(r.nR == 0);
    CHECK(rig.status().bTargetSucceed);
    const std::vector<std::int32_t> vecT = peekTB(rig, 17);
    CHECK(vecT[0] == 2);
    CHECK(vecT[1] == 2);                                // 20261006 ZJH 位置号 0 起
    CHECK(vecT[5] == 3);
    // 20261006 ZJH 平台坐标 = 目标世界点 − 当前旋转中心 C(a) = C0 + (s_x·a_x, s_y·a_y) = (3 + 1.5, −4 + 2) = (4.5, −2)
    CHECK(std::abs(vecT[2] - ints(-50.0 - 4.5)) <= 1);
    CHECK(std::abs(vecT[3] - ints(300.0 + 2.0)) <= 1);
    CHECK(std::abs(vecT[6] - ints(50.0 - 4.5)) <= 1);
    CHECK(std::abs(vecT[7] - ints(300.0 + 2.0)) <= 1);
    CHECK(vecT[9] == 2);                                // 20261006 ZJH 轴位块：(2, 轴X, 轴Y, 轴D)
    CHECK(vecT[10] == ints(1.5));
    CHECK(vecT[11] == ints(-2.0));
    CHECK(vecT[12] == ints(0.3));
    CHECK(vecT[13] == 3);
    CHECK(vecT[14] == ints(1.5));
}

TEST_CASE("03 §2.41 FGTW 定位失败只回 [91, −1]（T 不写，BV 只在成功时写数据块）；位置码不在 {0–3, 4, 11, 14–17} 回失败") {
    AlignEngineRig rig(4, true);
    startPlain(rig);
    pokeTB(rig, std::vector<std::int32_t>(17, 777));    // 20261006 ZJH T 放哨兵
    rig.port.setFailSearches(10);                       // 20261006 ZJH 接下来全部找不到
    PlcReply r = rig.runCommand(91, {12});
    REQUIRE(r.bDone);
    CHECK(r.nCode == 91);
    CHECK(r.nR == -1);
    CHECK(peekTB(rig, 1)[0] == 777);                    // 20261006 ZJH T 没写
    CHECK_FALSE(rig.status().bTargetSucceed);
    rig.port.setFailSearches(0);
    r = rig.runCommand(91, {13});                       // 20261006 ZJH 码 12：FGTW 不认
    REQUIRE(r.bDone);
    CHECK(r.nCode == 91);
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::CmdParamIsError);
}

TEST_CASE("S-CMD-16 05-AC-28 03 §2.43 FGTP（P1 = 12 后半）：T 写 10n+1 = [2, (2,x,y,辅0x,辅0y,辅1x,辅1y), (3,…), (2,轴X,轴Y), (3,…)]，"
          "像素乘 X / Y 倍率；位置码 0–3 回失败（AC-11）") {
    AlignEngineRig rig(4, true);
    FakePositionPort::Station st;                       // 20261006 ZJH 目标相机：主点与两个辅助点
    for (FakePositionPort::Mark& mk : st.arrCand) {
        mk.dX = 1000.5;
        mk.dY = 900.25;
        mk.arrAux[0] = PosAux{1010.0, 900.0, 0.0};
        mk.arrAux[1] = PosAux{1000.0, 950.0, 0.0};
    }
    rig.port.setStation(QStringLiteral("S2"), st);
    rig.port.setStation(QStringLiteral("S3"), st);
    startPlain(rig);
    rig.plcCurrentAxis(2.5, -1.5, 0.7);                 // 20261006 ZJH FGTP 读 PLC 轴位（寄存器协议不用指令轴位）
    PlcReply r = rig.runCommand(93, {12});
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    CHECK(r.nCode == 93);
    CHECK(r.nR == 0);
    const std::vector<std::int32_t> vecT = peekTB(rig, 21);
    CHECK(vecT[0] == 2);
    CHECK(vecT == std::vector<std::int32_t>{2,
                                            2, ints(1000.5), ints(900.25), ints(1010.0), ints(900.0), ints(1000.0), ints(950.0),
                                            3, ints(1000.5), ints(900.25), ints(1010.0), ints(900.0), ints(1000.0), ints(950.0),
                                            2, ints(2.5), ints(-1.5),
                                            3, ints(2.5), ints(-1.5)});
    r = rig.runCommand(93, {1});                        // 20261006 ZJH 码 0：FGTP 不认 0–3
    REQUIRE(r.bDone);
    CHECK(r.nR == -1);
}

TEST_CASE("S-CMD-16 跨 PC 模式 2：FACO 从 T 读 41 个双字（目标图像坐标 + 轴位）当目标——与本机拍目标逐值一致；本机目标没拍也不报 7000") {
    // 20261006 ZJH 参照：本机模式 0，FGTP 拍目标（顺便得到另一台工控机会写的那一块 T）、FOBJ、FACO
    VirtualXydPlatform simR;
    setupSeparateB(simR, 1.2, -0.7, 0.8);
    AlignEngineRig rigR(4, true);
    worldB(rigR, simR);
    REQUIRE(rigR.runCommand(93, {12}).nR == 0);         // 20261006 ZJH FGTP 后半
    const std::vector<std::int32_t> vecBlock = peekTB(rigR, 41);
    // 20261006 ZJH P2-2b 评审 m3：FGTP 不做分离时的目标缺省填充（目标数组前半不 OK，BV 同），本机参照的 FACO 改由 FTGT 拍目标（同一处、同一轴位）
    REQUIRE(rigR.runCommand(20, {12}).nR == 0);
    REQUIRE(rigR.runCommand(25, {12}).nR == 0);         // 20261006 ZJH FOBJ 前半
    const PlcReply rRef = rigR.runCommand(30, {1});     // 20261006 ZJH FACO（跨 300 mm 必超限，偏差照写，S-CMD-02）
    REQUIRE(rRef.bDone);
    REQUIRE(rigR.status().eLastError == AlignErrCode::PlatformMoveOverFlow);
    // 20261006 ZJH 跨 PC 模式 2：本机不拍目标，T 由「另一台工控机」写好
    VirtualXydPlatform sim;
    setupSeparateB(sim, 1.2, -0.7, 0.8);
    AlignEngineRig rig(4, true);
    rig.ws.options.nTarInfoCommModeInDiffPc = 2;
    worldB(rig, sim);
    pokeTB(rig, vecBlock);
    REQUIRE(rig.runCommand(25, {12}).nR == 0);          // 20261006 ZJH FOBJ 前半
    const PlcReply r = rig.runCommand(30, {1});
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    CHECK(rig.status().eLastError == AlignErrCode::PlatformMoveOverFlow);   // 20261006 ZJH 算成了（不是 7000「请先保证目标搜索成功」）
    CHECK(r.readsAt(kT) == 1);                          // 20261006 ZJH 读了一次临时区
    REQUIRE(r.vecMovePos.size() == 3);
    for (std::size_t i = 0; i < 3; ++i) {
        CHECK(std::abs(r.vecMovePos[i] - rRef.vecMovePos[i]) <= 2);   // 20261006 ZJH 像素经 0.001 px 整数化，差最后一位
    }
    const AlignEngineStatus s = rig.status();
    REQUIRE(s.vecTarget.size() == 4);
    CHECK(s.vecTarget[2].bValid);                       // 20261006 ZJH 读回的目标写进工作槽
}

TEST_CASE("S-CMD-16 跨 PC 模式 1：FACO 从 T 读 33 个双字（目标平台坐标 + 轴位），不换算、不查目标标定与「已拍好」——与本机算出的偏差一致") {
    VirtualXydPlatform simR;
    setupSeparateB(simR, 1.2, -0.7, 0.8);
    AlignEngineRig rigR(4, true);
    worldB(rigR, simR);
    REQUIRE(rigR.runCommand(91, {12}).nR == 0);         // 20261006 ZJH FGTW 后半：T = 平台坐标块
    const std::vector<std::int32_t> vecBlock = peekTB(rigR, 33);
    REQUIRE(rigR.runCommand(20, {12}).nR == 0);         // 20261006 ZJH P2-2b 评审 m3：本机参照的目标改由 FTGT 拍（FGTW 不做目标缺省填充）
    REQUIRE(rigR.runCommand(25, {12}).nR == 0);
    const PlcReply rRef = rigR.runCommand(30, {1});
    REQUIRE(rRef.bDone);
    REQUIRE(rigR.status().eLastError == AlignErrCode::PlatformMoveOverFlow);
    VirtualXydPlatform sim;
    setupSeparateB(sim, 1.2, -0.7, 0.8);
    AlignEngineRig rig(4, true);
    rig.ws.options.nTarInfoCommModeInDiffPc = 1;
    seedCalibB(rig, sim);
    {
        // 20261006 ZJH 目标两个标定槽作废：模式 1 直接用读回的平台坐标，不查目标标定（BAT:34102 只在不读平台坐标时查）
        AlignCalibRecord rec = *rig.store->calib(0);
        rec.vecSlots[2].info.bValid = false;
        rec.vecSlots[3].info.bValid = false;
        QString e;
        REQUIRE(rig.store->saveCalib(0, rec, &e));
    }
    sim.attach(rig.io, rig.port);
    sim.publishAxes(rig.io);
    startB(rig);
    pokeTB(rig, vecBlock);
    REQUIRE(rig.runCommand(25, {12}).nR == 0);
    const PlcReply r = rig.runCommand(30, {1});
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    CHECK(rig.status().eLastError == AlignErrCode::PlatformMoveOverFlow);
    for (std::size_t i = 0; i < 3; ++i) {
        CHECK(std::abs(r.vecMovePos[i] - rRef.vecMovePos[i]) <= 2);
    }
}

TEST_CASE("S-CMD-16 跨 PC：读回的位置号不在 [N/2, N) → FACO 回失败（5000），FALG 记 4021；读到的个数超出临时区（> 4）回失败（【修】，BV 越界读）") {
    AlignEngineRig rig(4, true);
    rig.ws.options.nTarInfoCommModeInDiffPc = 1;
    startPlain(rig);
    pokeTB(rig, {1, 1, 0, 0, 0, 1, 0, 0, 0});           // 20261006 ZJH 位置号 1：对象那一半
    PlcReply r = rig.runCommand(30, {1});
    REQUIRE(r.bDone);
    CHECK(r.nCode == 30);
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::CmdParamIsError);
    r = rig.runCommand(31, {1});
    REQUIRE(r.bDone);
    CHECK(r.nCode == 31);
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::GetTargetMarkPlatformPosIndexErr);
    pokeTB(rig, {5});                                   // 20261006 ZJH 个数 5：33 个双字只放得下 4 组
    r = rig.runCommand(30, {1});
    REQUIRE(r.bDone);
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::CommProRegAnalysizeReadDataErr);
}

TEST_CASE("X-57 S-CMD-16 FAAL 跨 PC 模式 2 位置号越界：BV 不回复（57842-57857），Quartz 回 [32, −1]（【修】）") {
    AlignEngineRig rig(4, true);
    rig.ws.options.nTarInfoCommModeInDiffPc = 2;
    startPlain(rig);
    pokeTB(rig, {1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0});     // 20261006 ZJH 位置号 0
    const PlcReply r = rig.runCommand(32, {1});
    REQUIRE(r.bDone);
    CHECK(r.bTriggered);
    CHECK(r.nCode == 32);
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::GetTargetMarkPlatformPosIndexErr);
}

// ============================================================================
// 20261006 ZJH FSPE（03 §2.34）、FCPI（S-CMD-17、03 §2.35）
// ============================================================================

TEST_CASE("03 §2.34 FSPE（P1 = 0 目标、P2 = 5 全部、P3 = 3 候补 2）：按（位置, 候补 2）的目标模板曝光切每个位置（不看 EnableSearchShutter），回 [68, 0]") {
    AlignEngineRig rig;
    REQUIRE(rig.editProduct(0, [](AlignProduct& p) {
        for (auto& arr : p.target.vecShutters) {
            arr[2].bShutterEnable = true;   // 20261006 ZJH 候补 2：曝光 5.5 ms、增益 3
            arr[2].dShutterMs = 5.5;
            arr[2].bGainEnable = true;
            arr[2].dGain = 3.0;
        }
    }));
    startPlain(rig);
    rig.port.clearRecords();
    const PlcReply r = rig.runCommand(68, {0, 5, 3});
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    CHECK(r.nCode == 68);
    CHECK(r.nR == 0);
    const QVector<PosExposure> vecExp = rig.port.exposures();
    REQUIRE(vecExp.size() == 2);
    for (const PosExposure& e : vecExp) {
        CHECK(e.bShutter);
        CHECK(e.dShutterMs == 5.5);
        CHECK(e.bGain);
        CHECK(e.dGain == 3.0);
    }
    CHECK(vecExp[0].nPosition == 0);
    CHECK(vecExp[1].nPosition == 1);
}

TEST_CASE("03 §2.34 FSPE 码 19：类型 0 取后半、类型 1 取前半；类型 2 + 码 19 与码 5–18 按 BV 不回复（X-55）；类型非法 / 候补越界回失败") {
    AlignEngineRig rig(4, true);
    startPlain(rig);
    rig.port.clearRecords();
    REQUIRE(rig.runCommand(68, {0, 20, 1}).nR == 0);    // 20261006 ZJH 类型 0（目标）、码 19 → 后半 {2, 3}
    QVector<PosExposure> vecExp = rig.port.exposures();
    REQUIRE(vecExp.size() == 2);
    CHECK(vecExp[0].nPosition == 2);
    CHECK(vecExp[1].nPosition == 3);
    rig.port.clearRecords();
    REQUIRE(rig.runCommand(68, {1, 20, 1}).nR == 0);    // 20261006 ZJH 类型 1（对象）、码 19 → 前半 {0, 1}
    vecExp = rig.port.exposures();
    REQUIRE(vecExp.size() == 2);
    CHECK(vecExp[0].nPosition == 0);
    PlcReply r = rig.runCommand(68, {2, 20, 1});        // 20261006 ZJH 类型 2 + 码 19：BV 什么都不做、不回复
    REQUIRE(r.bDone);
    CHECK(r.writesAfterClear() == 0);
    r = rig.runCommand(68, {0, 8, 1});                  // 20261006 ZJH 码 7：不支持，不回复
    REQUIRE(r.bDone);
    CHECK(r.writesAfterClear() == 0);
    r = rig.runCommand(68, {2, 1, 1});                  // 20261006 ZJH 类型 2、单位置：参数错回失败
    REQUIRE(r.bDone);
    CHECK(r.nCode == 68);
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::CmdParamIsError);
    r = rig.runCommand(68, {0, 1, 6});                  // 20261006 ZJH 候补 5：越界
    REQUIRE(r.bDone);
    CHECK(r.nR == -1);
}

TEST_CASE("04 §3.3 FSPE 的软件 Gamma 跨指令保持：之后（EnableSearchShutter 关）FTGT 的取图请求带这一 Gamma；Gamma 关的候补把它撤回到位置工位自己的") {
    AlignEngineRig rig;
    REQUIRE(rig.editProduct(0, [](AlignProduct& p) {
        for (auto& arr : p.target.vecShutters) {
            arr[0].bGammaEnable = true;     // 20261006 ZJH 候补 0：Gamma 2.2
            arr[0].dGamma = 2.2;
        }
    }));
    startPlain(rig);
    REQUIRE(rig.runCommand(68, {0, 1, 1}).nR == 0);     // 20261006 ZJH FSPE 目标、位置 1、候补 0
    rig.port.clearRecords();
    REQUIRE(rig.runCommand(20, {1}).nR == 0);           // 20261006 ZJH FTGT 位置 1
    QVector<FakePositionPort::Call> vecCalls = rig.port.calls();
    REQUIRE(vecCalls.size() == 1);
    REQUIRE(vecCalls[0].vecReq.size() == 1);
    REQUIRE(vecCalls[0].vecReq[0].optGamma.has_value());
    CHECK(*vecCalls[0].vecReq[0].optGamma == 2.2);
    REQUIRE(rig.runCommand(68, {0, 1, 2}).nR == 0);     // 20261006 ZJH 候补 1：Gamma 关 → 回到位置工位自己的
    rig.port.clearRecords();
    REQUIRE(rig.runCommand(20, {1}).nR == 0);
    vecCalls = rig.port.calls();
    REQUIRE(vecCalls.size() == 1);
    CHECK_FALSE(vecCalls[0].vecReq[0].optGamma.has_value());
}

TEST_CASE("S-CMD-17 08-UI-14 FCPI P1 = 2：发「切显示工位 2」事件，约 500 ms 后才回 [81, 0]（「成功」只表示已投递并等过）") {
    AlignEngineRig rig;
    rig.opts.nFcpiSettleMs = 300;                       // 20261006 ZJH 用例调短（生产 500）
    rig.opts.nSystemPlatformNum = 3;                    // 20261006 ZJH 系统里 3 个对位工位
    startPlain(rig);
    std::mutex mtx;
    std::vector<int> vecIdx;                            // 20261006 ZJH 收到的工位号
    rig.engine->setDisplaySwitchListener([&](int n) { std::lock_guard<std::mutex> l(mtx); vecIdx.push_back(n); });
    QElapsedTimer t;
    t.start();
    const PlcReply r = rig.runCommand(81, {2});
    const qint64 nMs = t.elapsed();
    REQUIRE(r.bDone);
    CHECK(r.nCode == 81);
    CHECK(r.nR == 0);
    CHECK(nMs >= 300);
    std::lock_guard<std::mutex> l(mtx);
    CHECK(vecIdx == std::vector<int>{2});
}

TEST_CASE("QZ-20 S-CMD-17 FCPI 工位号上限按实际工位数（BV 只认 0..4）：超出回失败（5000）、不发事件；6 个工位时 P1 = 5 也能切（【修】）") {
    AlignEngineRig rig;
    rig.opts.nFcpiSettleMs = 0;
    rig.opts.nSystemPlatformNum = 3;
    startPlain(rig);
    std::atomic<int> nEvents{0};
    rig.engine->setDisplaySwitchListener([&](int) { ++nEvents; });
    PlcReply r = rig.runCommand(81, {4});               // 20261006 ZJH 4 > 3
    REQUIRE(r.bDone);
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::CmdParamIsError);
    CHECK(nEvents.load() == 0);
    rig.engine->stop();
    rig.engine.reset();
    rig.opts.nSystemPlatformNum = 6;
    startB(rig);
    rig.engine->setDisplaySwitchListener([&](int) { ++nEvents; });
    r = rig.runCommand(81, {5});
    REQUIRE(r.bDone);
    CHECK(r.nR == 0);
    CHECK(nEvents.load() == 1);
}

// ============================================================================
// 20261006 ZJH FPEP / FPCP / FPRN（03 §2.39、05 §6.7「产品名」）
// ============================================================================

TEST_CASE("03 §2.39 FPEP（单层，P1 = 2）：清空品种 2——参数回缺省、名字 \"------\"、标定与 SearchData 清掉，发模板清空事件，回 [87, 0]") {
    AlignEngineRig rig;
    REQUIRE(rig.editProduct(1, [](AlignProduct& p) {
        p.strName = QStringLiteral("AAA");
        p.arrOffset[0] = OffsetEntry{0.1, 0.2, 0.3};
    }));
    {
        AlignCalibRecord rec = AlignCalibRecord::makeDefault(rig.ws.storeShape());
        rec.vecSlots[0].info.bValid = true;
        QString e;
        REQUIRE(rig.store->saveCalib(1, rec, &e));
    }
    startPlain(rig);
    std::mutex mtx;
    std::vector<AlignProductOpEvent> vecOps;
    // 20261007 ZJH P2 收口 M2：监听处理完要在回执上 complete（不交引擎等满上限回失败）
    rig.engine->setProductOpListener([&](const AlignProductOpEvent& ev) { std::lock_guard<std::mutex> l(mtx); vecOps.push_back(ev); if (ev.pReceipt) ev.pReceipt->complete(true, QString()); });
    const PlcReply r = rig.runCommand(87, {2, 0});
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    CHECK(r.nCode == 87);
    CHECK(r.nR == 0);
    const AlignProduct* pP = rig.store->products()->product(1);
    REQUIRE(pP != nullptr);
    CHECK(pP->strName == alignDefaultProductName());
    CHECK(pP->arrOffset[0].dX == 0.0);
    const std::shared_ptr<const AlignCalibRecord> pRec = rig.store->calib(1);
    REQUIRE(pRec);
    CHECK_FALSE(pRec->vecSlots[0].info.bValid);
    std::lock_guard<std::mutex> l(mtx);
    REQUIRE(vecOps.size() == 1);
    CHECK(vecOps[0].eOp == AlignProductOp::Cleared);
    CHECK(vecOps[0].nDst == 1);
}

TEST_CASE("X-56 03 §2.39 FPEP 品种号越界：大品种越界回失败（2016）；小品种越界 BV 测试旗门控不回复，Quartz 回失败（2017，【修】）") {
    AlignEngineRig rig;
    startPlain(rig);
    PlcReply r = rig.runCommand(87, {9, 0});            // 20261006 ZJH 只有 3 个品种
    REQUIRE(r.bDone);
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::ProductIndexFaOutOfRange);
    r = rig.runCommand(87, {1, 2});                     // 20261006 ZJH 单层：小品种只有 1 个
    REQUIRE(r.bDone);
    CHECK(r.bTriggered);
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::ProductIndexChdOutOfRange);
}

TEST_CASE("03 §2.39 FPCP（单层，1 → 3）：参数（含名字）、标定、SearchData 复制，发复制事件，回 [88, 0]；源与目的相同直接成功；只有一边是整族回失败") {
    AlignEngineRig rig;
    REQUIRE(rig.editProduct(0, [](AlignProduct& p) {
        p.strName = QStringLiteral("SRC");
        p.arrOffset[3] = OffsetEntry{1.0, 2.0, 3.0};
    }));
    {
        AlignCalibRecord rec = AlignCalibRecord::makeDefault(rig.ws.storeShape());
        rec.vecSlots[1].info.bValid = true;
        QString e;
        REQUIRE(rig.store->saveCalib(0, rec, &e));
    }
    startPlain(rig);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);           // 20261006 ZJH 品种 1 的 SearchData 有目标
    std::mutex mtx;
    std::vector<AlignProductOpEvent> vecOps;
    // 20261007 ZJH P2 收口 M2：监听处理完要在回执上 complete（不交引擎等满上限回失败）
    rig.engine->setProductOpListener([&](const AlignProductOpEvent& ev) { std::lock_guard<std::mutex> l(mtx); vecOps.push_back(ev); if (ev.pReceipt) ev.pReceipt->complete(true, QString()); });
    PlcReply r = rig.runCommand(88, {1, 1, 3, 1});
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    CHECK(r.nCode == 88);
    CHECK(r.nR == 0);
    const AlignProduct* pP = rig.store->products()->product(2);
    REQUIRE(pP != nullptr);
    CHECK(pP->strName == QStringLiteral("SRC"));
    CHECK(pP->arrOffset[3].dY == 2.0);
    REQUIRE(rig.store->calib(2));
    CHECK(rig.store->calib(2)->vecSlots[1].info.bValid);
    REQUIRE(rig.store->searchData(2));
    CHECK(rig.store->searchData(2)->vecTarget[0].bValid);
    CHECK(rig.store->currentIndex() == 0);              // 20261006 ZJH 当前品种不变
    {
        std::lock_guard<std::mutex> l(mtx);
        REQUIRE(vecOps.size() == 1);
        CHECK(vecOps[0].eOp == AlignProductOp::Copied);
        CHECK(vecOps[0].nSrc == 0);
        CHECK(vecOps[0].nDst == 2);
    }
    r = rig.runCommand(88, {2, 1, 2, 1});               // 20261006 ZJH 源与目的相同
    REQUIRE(r.bDone);
    CHECK(r.nR == 0);
    r = rig.runCommand(88, {1, 0, 3, 1});               // 20261006 ZJH 源是整族、目的是单个
    REQUIRE(r.bDone);
    CHECK(r.nR == -1);
}

TEST_CASE("05 §6.7 03 §2.39 FPRN（P1 = 2，P3 = 5）：从 T 按单字读 3 个字，每字高字节是第 1 个字符，32..127 以外记 ?，改品种 2 的名字，回 [89, 0]") {
    AlignEngineRig rig;
    startPlain(rig);
    rig.io.with([](BvMemoryIo& m) {
        m.pokeWords(kT, {0x4142, 0x4307, 0x4500});        // 20261006 ZJH "AB" "C\x07" "E?"：第 4 个字符不可打印、第 6 个不读（奇数长度）
        return 0;
    });
    const PlcReply r = rig.runCommand(89, {2, 0, 5});
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    CHECK(r.nCode == 89);
    CHECK(r.nR == 0);
    CHECK(r.readsAt(kT) == 1);
    const AlignProduct* pP = rig.store->products()->product(1);
    REQUIRE(pP != nullptr);
    CHECK(pP->strName == QStringLiteral("ABC?E"));
}

TEST_CASE("03 §2.39 FPRN 名字长度 P3 越出 0..20：回失败（2023）；P3 = 0 按 20 个字符读 10 个字") {
    AlignEngineRig rig;
    startPlain(rig);
    PlcReply r = rig.runCommand(89, {1, 0, 21});
    REQUIRE(r.bDone);
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::ProductNameLengthOutOfRange);
    rig.io.with([](BvMemoryIo& m) {
        QVector<quint16> vec(10, 0x5A5A);               // 20261006 ZJH "ZZ" × 10
        m.pokeWords(kT, vec);
        return 0;
    });
    r = rig.runCommand(89, {1, 0, 0});
    REQUIRE(r.bDone);
    CHECK(r.nR == 0);
    CHECK(rig.store->products()->product(0)->strName == QString(20, QLatin1Char('Z')));
}

// ============================================================================
// 20261006 ZJH 尺寸复核 CheckMode（S-IN-04、S-SNP-12、03-AC-19、04 §8.3、K-24、X-47）
// ============================================================================

namespace {

// 20261006 ZJH 品种 0 的检查组 0：距离检查开（目标 / 对象各自开关），模式 nMode，阈值 0.01，标准 d0
void setDistanceCheck(AlignEngineRig& rig, bool bTarget, bool bObject, int nMode, double dStd0) {
    REQUIRE(rig.editProduct(0, [&](AlignProduct& p) {
        REQUIRE_FALSE(p.vecChecks.isEmpty());
        AlignCheckInfo& c = p.vecChecks[0];
        c.bCheckDistanceValid = true;   // 20261006 ZJH 搜索距离有效（总开关）
        c.nCheckMode = nMode;           // 20261006 ZJH 0 输入 / 1 检查
        c.bCheckTargetDis = bTarget;
        c.bCheckObjectDis = bObject;
        c.dTargetDisThreshold = 0.01;
        c.dObjectDisThreshold = 0.01;
        c.arrTargetDis[0] = dStd0;
        c.arrObjectDis[0] = dStd0;
    }));
}

// 20261006 ZJH 当前盘上品种 0 检查组 0
AlignCheckInfo checkInfo0(AlignEngineRig& rig) {
    const AlignProduct* p = rig.store->products()->product(0);
    REQUIRE(p != nullptr);
    REQUIRE_FALSE(p->vecChecks.isEmpty());
    return p->vecChecks[0];
}

}  // namespace

TEST_CASE("S-IN-04 04 §8.3 检查模式（不分离 N = 2）：FTGT 目标两 Mark 距离 100 mm 与标准 99 mm 差超阈值 → 回 [20, −1]、记 2025、"
          "「目标已拍好」为假；最近实测 NewTargetDis0 = 100 落盘（每次检查都写）；标准改成 100 后同样的 FTGT 成功") {
    VirtualXydPlatform sim;
    sim.setupDefault(0.6, -0.4, 0.9, 0.0);              // 20261006 ZJH 目标 (±50, 0)：两 Mark 距离 100
    AlignEngineRig rig;
    setDistanceCheck(rig, true, false, 1, 99.0);
    worldB(rig, sim);
    PlcReply r = rig.runCommand(20, {5});
    REQUIRE(r.bDone);
    CHECK(r.nCode == 20);
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::TargetProductSizeWarn);
    CHECK_FALSE(rig.status().bTargetSucceed);
    AlignCheckInfo c = checkInfo0(rig);
    CHECK(c.arrNewTargetDis[0] == doctest::Approx(100.0));
    CHECK(c.arrNewTargetDis[1] == 0.0);                 // 20261006 ZJH 多余项写 0
    CHECK(c.arrTargetDis[0] == 99.0);                   // 20261006 ZJH 检查模式不改标准
    rig.engine->stop();
    setDistanceCheck(rig, true, false, 1, 100.0);
    startB(rig);
    r = rig.runCommand(20, {5});
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    CHECK(r.nR == 0);
}

TEST_CASE("S-IN-04 04 §8.3 输入模式（CheckMode = 0）：FTGT 把实测写成标准（TargetDis0 = NewTargetDis0 = 100）并落盘，恒成功") {
    VirtualXydPlatform sim;
    sim.setupDefault(0.6, -0.4, 0.9, 0.0);
    AlignEngineRig rig;
    setDistanceCheck(rig, true, false, 0, 5.0);
    worldB(rig, sim);
    const PlcReply r = rig.runCommand(20, {5});
    REQUIRE(r.bDone);
    CHECK(r.nR == 0);
    const AlignCheckInfo c = checkInfo0(rig);
    CHECK(c.arrTargetDis[0] == doctest::Approx(100.0));
    CHECK(c.arrNewTargetDis[0] == doctest::Approx(100.0));
}

TEST_CASE("S-SNP-12 03-AC-19 ExeTargetCheckModeWhenAlign 开：FTGT 跳过尺寸复核照常成功，复核留到 FACO——FACO 回 [30, −1]、记 2025") {
    VirtualXydPlatform sim;
    sim.setupDefault(0.6, -0.4, 0.9, 0.0);
    AlignEngineRig rig;
    rig.ws.options.bExeTargetCheckWhenAlign = true;
    setDistanceCheck(rig, true, false, 1, 99.0);
    worldB(rig, sim);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);
    REQUIRE(rig.runCommand(25, {5}).nR == 0);
    const PlcReply r = rig.runCommand(30, {1});
    REQUIRE(r.bDone);
    CHECK(r.nCode == 30);
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::TargetProductSizeWarn);
    CHECK(r.vecMovePos == std::vector<std::int32_t>{0, 0, 0});
}

TEST_CASE("K-24 S-IN-04 点未到齐视为通过：FTGT 只拍位置 1（位置 2 从没拍过），标准错得离谱也不复核、回成功") {
    VirtualXydPlatform sim;
    sim.setupDefault(0.6, -0.4, 0.9, 0.0);
    AlignEngineRig rig;
    setDistanceCheck(rig, true, false, 1, 1.0);
    worldB(rig, sim);
    const PlcReply r = rig.runCommand(20, {1});
    REQUIRE(r.bDone);
    CHECK(r.nR == 0);
    CHECK(checkInfo0(rig).arrNewTargetDis[0] == 0.01);   // 20261006 ZJH 没复核：实测没写（新品种缺省 0.01）
}

TEST_CASE("C-10 S-CFG-07 CheckModeOnly（导入时键在即真）：品种的检查开关全关也按检查模式查目标 / 对象距离（缺省标准 0.01 → 首件必 NG）") {
    VirtualXydPlatform sim;
    sim.setupDefault(0.6, -0.4, 0.9, 0.0);
    AlignEngineRig rig;
    rig.sys.bCheckModeOnly = true;
    worldB(rig, sim);
    const PlcReply r = rig.runCommand(20, {5});
    REQUIRE(r.bDone);
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::TargetProductSizeWarn);
}

TEST_CASE("S-IN-04 对象尺寸复核：FOBJ 两 Mark 距离 100 与标准 1 不符 → 回 [25, −1]、记 2024；开 ExeObjectCheckModeWhenAlign 后 FOBJ 成功、FALG 复核失败") {
    VirtualXydPlatform sim;
    sim.setupDefault(0.6, -0.4, 0.9, 0.0);
    AlignEngineRig rig;
    setDistanceCheck(rig, false, true, 1, 1.0);
    worldB(rig, sim);
    PlcReply r = rig.runCommand(25, {5});
    REQUIRE(r.bDone);
    CHECK(r.nCode == 25);
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::ObjectProductSizeWarn);
    rig.engine->stop();
    rig.engine.reset();
    rig.ws.options.bExeObjectCheckWhenAlign = true;
    startB(rig);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);
    REQUIRE(rig.runCommand(25, {5}).nR == 0);
    r = rig.runCommand(31, {1});                        // 20261006 ZJH FALG：对象距离复核
    REQUIRE(r.bDone);
    CHECK(r.nCode == 31);
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::ObjectProductSizeWarn);
}

TEST_CASE("X-47 S-IN-04 角度检查缺省禁用（BV 首行 return TRUE）：两位置角度标准错 30° 也通过；开修正开关 sizeCheckAngleEnable 后 FTGT 回失败、记 2027") {
    VirtualXydPlatform sim;
    sim.setupDefault(0.6, -0.4, 0.9, 0.0);              // 20261006 ZJH 目标连线水平：∠ = 0°
    AlignEngineRig rig;
    REQUIRE(rig.editProduct(0, [](AlignProduct& p) {
        AlignCheckInfo& c = p.vecChecks[0];
        c.bCheckDistanceValid = true;
        c.nCheckMode = 1;
        c.bCheckTargetAngle = true;
        c.dTargetAngleThreshold = 0.01;
        c.arrTargetAngle[0] = 30.0;
    }));
    worldB(rig, sim);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);           // 20261006 ZJH 缺省：角度不查
    rig.engine->stop();
    rig.engine.reset();
    rig.ws.options.bSizeCheckAngleEnable = true;
    startB(rig);
    const PlcReply r = rig.runCommand(20, {5});
    REQUIRE(r.bDone);
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::TargetProductAngleWarn);
}

// ============================================================================
// 20261006 ZJH 手动选点的引擎侧（S-HSK-12、04 §4.6、05 §7.7、QU-10、S-RT-02）
// ============================================================================

namespace {

// 20261006 ZJH 建引擎并接上手动选点替身端口，再启动
void startWithPick(AlignEngineRig& rig, IManualPickPort* pPick) {
    REQUIRE(rig.prepareStore());
    rig.engine = std::make_unique<AlignEngine>(rig.ws, rig.sys, &rig.io, &rig.port, rig.store.get(), rig.opts);
    rig.engine->setManualPickPort(pPick);
    startB(rig);
}

// 20261006 ZJH 某地址第一次被写的操作下标（没有返回 −1）
int firstWriteIndex(const PlcReply& r, int nAddr, std::int32_t nValue) {
    for (std::size_t i = 0; i < r.vecOps.size(); ++i) {
        const BvMemoryIo::Op& op = r.vecOps[i];
        if (op.bWrite && op.nAddr == nAddr && op.vecWords.size() >= 2 && dwordOf(op) == nValue) return static_cast<int>(i);
    }
    return -1;
}

}  // namespace

TEST_CASE("S-HSK-12 04 §4.6 05 §7.7 FTGT 全部找不到、开手动选点与通知 PLC：重拍之后对失败的位置逐个请界面选点（带工位、节点、帧尺寸、超时），"
          "选成按成功回 [20, 0]、点写进结果槽；弹框前写 B+56 = 1、结束写 0，都在回复之前") {
    FakeManualPickPort pick;                            // 20261006 ZJH 先建后毁（rig 先析构、先停引擎）
    pick.setPoint(321.5, 654.25);
    AlignEngineRig rig;
    rig.ws.options.bManualAfTarSearchFail = true;
    rig.ws.options.bSetVisionManualSearchToPlc = true;
    startWithPick(rig, &pick);
    rig.port.setFailSearches(10);
    const PlcReply r = rig.runCommand(20, {5});
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    CHECK(r.nCode == 20);
    CHECK(r.nR == 0);
    const std::vector<ManualPickRequest> vecReq = pick.requests();
    REQUIRE(vecReq.size() == 2);
    CHECK(vecReq[0].nMarkType == 0);
    CHECK(vecReq[0].nPosition == 0);
    CHECK(vecReq[0].strStation == QStringLiteral("S0"));
    CHECK(vecReq[0].strMarkNode == QStringLiteral("T"));
    CHECK(vecReq[0].nImageWidth == 2448);
    CHECK(vecReq[0].nTimeoutMs == 60000);              // 20261006 ZJH 缺省上限 60 s（QU-10）
    CHECK(vecReq[1].nPosition == 1);
    CHECK(vecReq[1].nRequestId != vecReq[0].nRequestId);
    const AlignEngineStatus s = rig.status();
    REQUIRE(s.vecTarget.size() == 2);
    CHECK(s.vecTarget[0].bValid);
    CHECK(s.vecTarget[0].dX == 321.5);
    CHECK(s.vecTarget[1].dY == 654.25);
    CHECK(s.bTargetSucceed);
    const int nOn = firstWriteIndex(r, kB + 56, 1);     // 20261006 ZJH 弹框前写 1
    const int nOff = firstWriteIndex(r, kB + 56, 0);    // 20261006 ZJH 结束写 0
    const int nReply = firstWriteIndex(r, kB + 52, 20);  // 20261006 ZJH 回复 [20, 0]
    CHECK(nOn >= 0);
    CHECK(nOff > nOn);
    CHECK(nReply > nOff);
}

TEST_CASE("04 §4.6 手动选点取消 → 整体失败回 [20, −1]（记 9102）；没开通知 PLC 时不写 B+56") {
    FakeManualPickPort pick;
    pick.setMode(FakeManualPickPort::Mode::Cancel);
    AlignEngineRig rig;
    rig.ws.options.bManualAfTarSearchFail = true;
    startWithPick(rig, &pick);
    rig.port.setFailSearches(10);
    const PlcReply r = rig.runCommand(20, {5});
    REQUIRE(r.bDone);
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::ManualPickFailed);
    CHECK(pick.requests().size() == 1);                // 20261006 ZJH 第一个就取消：后面的不再问（BV return FALSE）
    CHECK(writesAtB(r, kB + 56).empty());
}

TEST_CASE("QU-10 手动选点超时（配置 1 s）：到点按失败回复、撤销界面上的请求") {
    FakeManualPickPort pick;
    pick.setMode(FakeManualPickPort::Mode::Never);
    AlignEngineRig rig;
    rig.ws.options.bManualAfObjSearchFail = true;
    rig.ws.options.nManualPickTimeoutMs = 1000;
    startWithPick(rig, &pick);
    rig.port.setFailSearches(10);
    QElapsedTimer t;
    t.start();
    const PlcReply r = rig.runCommand(25, {1});         // 20261006 ZJH FOBJ 位置 1
    const qint64 nMs = t.elapsed();
    REQUIRE(r.bDone);
    CHECK(r.nCode == 25);
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::ManualPickFailed);
    CHECK(nMs >= 1000);
    const std::vector<ManualPickRequest> vecReq = pick.requests();
    REQUIRE(vecReq.size() == 1);
    CHECK(vecReq[0].nMarkType == 1);                    // 20261006 ZJH 对象
    CHECK(vecReq[0].nTimeoutMs == 1000);
    const std::vector<quint64> vecCancel = pick.cancels();
    REQUIRE(vecCancel.size() == 1);
    CHECK(vecCancel[0] == vecReq[0].nRequestId);
}

TEST_CASE("S-RT-02 停止运行打断手动选点的等待：界面一直不点，stop() 很快返回并撤销请求、不回复 PLC") {
    FakeManualPickPort pick;
    pick.setMode(FakeManualPickPort::Mode::Never);
    AlignEngineRig rig;
    rig.ws.options.bManualAfTarSearchFail = true;
    startWithPick(rig, &pick);
    rig.port.setFailSearches(10);
    rig.io.with([](BvMemoryIo& m) {
        m.clearOps();
        m.pokeDwords(kB, {1, 20, 5, 0, 0, 0, 0});        // 20261006 ZJH PLC 发 FTGT（不等回复）
        return 0;
    });
    REQUIRE(AlignEngineRig::waitUntil([&] { return !pick.requests().empty(); }));
    QElapsedTimer t;
    t.start();
    rig.engine->stop();
    CHECK(t.elapsed() < 2000);
    CHECK(pick.cancels().size() == 1);
    const std::vector<std::int32_t> vecRes = rig.io.with([](BvMemoryIo& m) { return m.peekDwords(kB + 50, 1); });
    CHECK(vecRes[0] == 0);                              // 20261006 ZJH 停机中不回复（没写视觉触发）
}

TEST_CASE("04 §4.6 开了手动选点但没接界面端口：按「没选成」失败（9102），指令照定位失败回复") {
    AlignEngineRig rig;
    rig.ws.options.bManualAfTarSearchFail = true;
    startPlain(rig);
    rig.port.setFailSearches(10);
    const PlcReply r = rig.runCommand(20, {5});
    REQUIRE(r.bDone);
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::ManualPickFailed);
}

// 20261029 ZJH 全仓审核 A1-1（S5）：成对同步的起始候补越过全部已启用模板时，同步循环把每个模板号都跳过、一次没搜（结果表空）。
// 修前：开着手动选点时 manualPickFailed 遍历空表、当成「全部选成」回 OK（槽里是上一次的像点，闭环里旧像点配新轴位驱动 MMVA）；
// 没开手动选点时只回失败、全程不记错误码（指令开头已清成 Ok，现场看不出原因）
TEST_CASE("A1-1 审核 S5 FTGC 成对同步、起始候补越过全部已启用模板（启用 0..2、P2 = 4 即起点 3）：一次没搜——不弹手动选点、回失败、记 2032 点名起点与启用表") {
    // 20261029 ZJH 两种开关各跑一遍：开着手动选点（修前回 OK）与没开（修前不记错误码）
    for (const bool bManual : {true, false}) {
        INFO("开着手动选点 = ", bManual);
        FakeManualPickPort pick;                              // 20261029 ZJH 先建后毁（rig 先析构、先停引擎）
        pick.setPoint(321.5, 654.25);                         // 20261029 ZJH 要是被问到，会「选成」——修前正是这样把空表当成全部选成
        AlignEngineRig rig;                                   // 20261029 ZJH 缺省 2 个位置、目标节点 T
        rig.ws.options.bManualAfTarSearchFail = bManual;      // 20261029 ZJH 目标定位失败弹手动选点（按本轮开关）
        // 20261029 ZJH 品种 0 的目标侧：开候补与成对同步，只启用模板 0..2（模板 0 恒参与）
        REQUIRE(rig.editProduct(0, [](AlignProduct& p) {
            p.target.bCandidateEnable = true;                 // 20261029 ZJH 产品开关（FTGC 只看它）
            p.target.bCandidateSync = true;                   // 20261029 ZJH 成对同步
            p.target.arrCandidateValid[1] = true;             // 20261029 ZJH 候补 1 启用
            p.target.arrCandidateValid[2] = true;             // 20261029 ZJH 候补 2 启用；3、4 不启用
        }));
        startWithPick(rig, &pick);                            // 20261029 ZJH 建引擎、接上手动选点替身、启动
        const PlcReply r = rig.runCommand(21, {5, 4});        // 20261029 ZJH FTGC：位置码 5（全部位置）、P2 = 4（起始候补 3）
        REQUIRE(r.bDone);                                     // 20261029 ZJH 引擎处理完
        const AlignEngineStatus s = rig.status();             // 20261029 ZJH 处理完的快照
        INFO(s.strLastError.toStdString());                   // 20261029 ZJH 失败时把引擎记下的原因打出来
        CHECK(r.nCode == 21);                                 // 20261029 ZJH 回显 FTGC
        CHECK(r.nR == -1);                                    // 20261029 ZJH 一次没搜：回失败（修前开着手动选点时回 0）
        CHECK(pick.requests().empty());                       // 20261029 ZJH 没有失败的帧可选：不弹手动选点
        CHECK(rig.port.calls().isEmpty());                    // 20261029 ZJH 确实一次没采图（前提成立）
        CHECK_FALSE(s.bTargetSucceed);                        // 20261029 ZJH 「已拍好」= 假
        CHECK(s.eLastError == AlignErrCode::SearchToolSearchFailed);    // 20261029 ZJH 记 2032（修前没开手动选点时是 Ok）
        CHECK(s.strLastError.contains(QStringLiteral("起始候补 4")));  // 20261029 ZJH 点名起点（1 起，同 PLC 的 P2）
    }
}

// 20261029 ZJH 审核 P3b2（P1c 报的相邻问题）：成对同步一次没搜（bSearched 假）时，开着重试的话重试段照样跑满 n 轮——
// 每轮又是一次没搜（一帧不采）、又记一遍 2032；FGTC 每轮重拍前还要再等一遍目标延时，白等 n 轮。
// 重试只对「搜了没找到」有意义：一次没搜就不进重试
TEST_CASE("P3b2 审核 成对同步一次没搜：不进重试——2032 只记一次、一帧不采；FGTC 开着重拍前的目标延时也不白等") {
    struct CmdCase {
        int nCode;                  // 20261029 ZJH 指令码
        std::array<int, 5> anP;     // 20261029 ZJH P1..P5
        const char* szName;         // 20261029 ZJH 指令名（INFO 用）
    };
    // 20261029 ZJH FTGC：位置码 5（全部位置）、P2 = 4（起始候补 3）；FGTC：位置 1、P2 = 4（同一起点，重拍前等目标延时）
    for (const CmdCase& c : {CmdCase{21, {5, 4, 0, 0, 0}, "FTGC"}, CmdCase{63, {1, 4, 0, 0, 0}, "FGTC"}}) {
        INFO("指令 ", std::string(c.szName));                // 20261029 ZJH 转 std::string（doctest 把 const char* 变量打成地址）
        AlignEngineRig rig;                                   // 20261029 ZJH 缺省 2 个位置、目标节点 T
        rig.ws.options.bSearchRetry = true;                   // 20261029 ZJH 开重试（BV SearchTimes）
        rig.ws.options.nSearchTimes = 3;                     // 20261029 ZJH 失败后最多再试 3 次
        // 20261029 ZJH 品种 0 的目标侧：开候补与成对同步，只启用模板 0..2；目标延时 300 ms
        REQUIRE(rig.editProduct(0, [](AlignProduct& p) {
            p.target.bCandidateEnable = true;                 // 20261029 ZJH 产品开关
            p.target.bCandidateSync = true;                   // 20261029 ZJH 成对同步
            p.target.arrCandidateValid[1] = true;             // 20261029 ZJH 候补 1 启用
            p.target.arrCandidateValid[2] = true;             // 20261029 ZJH 候补 2 启用；3、4 不启用
            p.nTargetSearchDelayMs = 300;                     // 20261029 ZJH 目标拍照延时（FGTC 每次重拍前还会再等一遍）
        }));
        startPlain(rig);                                      // 20261029 ZJH 建引擎、启动
        QElapsedTimer timer;                                  // 20261029 ZJH 量这条指令用了多久
        timer.start();
        const PlcReply r = rig.runCommand(c.nCode, c.anP);    // 20261029 ZJH 发指令、等回复
        const qint64 nMs = timer.elapsed();                   // 20261029 ZJH 耗时（毫秒）
        REQUIRE(r.bDone);                                     // 20261029 ZJH 引擎处理完
        const AlignEngineStatus s = rig.status();             // 20261029 ZJH 处理完的快照
        int nNoSearch = 0;                                    // 20261029 ZJH 「一次也没搜」记了几遍（= 进了几次搜索）
        // 20261029 ZJH 数最近日志里的 2032「一次也没搜」
        for (const QString& strLine : s.lstRecentLog) {
            if (strLine.contains(QStringLiteral("一次也没搜"))) ++nNoSearch;   // 20261029 ZJH 每进一次搜索记一遍
        }
        INFO(s.strLastError.toStdString(), "；记了 ", nNoSearch, " 遍；耗时 ", nMs, " ms");
        CHECK(r.nR == -1);                                    // 20261029 ZJH 一次没搜：回失败
        CHECK(rig.port.calls().isEmpty());                    // 20261029 ZJH 一帧不采（前提）
        CHECK(s.eLastError == AlignErrCode::SearchToolSearchFailed);   // 20261029 ZJH 记 2032
        CHECK(nNoSearch == 1);                                // 20261029 ZJH 只搜了首次那一遍（修前 1 + 3 遍重试）
        CHECK(nMs < 1100);                                    // 20261029 ZJH 只等首次的 300 ms（修前 FGTC 再白等 3 × 300 ms）
    }
}

// ============================================================================
// 20261006 ZJH P2-2b 评审修正（差异登记表「P2-2b 评审修正」：D-145 起、R-083 起）
// ============================================================================

namespace {

// 20261006 ZJH 跨 PC 模式 1 平台坐标块的一组：位置号（0 起原样）、平台坐标 X / Y / D、拍照轴位 X / Y / D（mm / 度）
struct PlatItem {
    int nPos = 0;       // 20261006 ZJH 位置号
    double dX = 0.0;    // 20261006 ZJH 平台 X
    double dY = 0.0;    // 20261006 ZJH 平台 Y
    double dD = 0.0;    // 20261006 ZJH 平台 D
    double dAx = 0.0;   // 20261006 ZJH 轴 X
    double dAy = 0.0;   // 20261006 ZJH 轴 Y
    double dAd = 0.0;   // 20261006 ZJH 轴 D
};

// 20261006 ZJH 跨 PC 模式 1 的临时区块（33 个双字，05 §10.1）：[n, (位置, X, Y, D)×n, (位置, 轴X, 轴Y, 轴D)×n]，其余补 0
std::vector<std::int32_t> platformBlock(const std::vector<PlatItem>& vecItems) {
    std::vector<std::int32_t> vec{static_cast<std::int32_t>(vecItems.size())};   // 20261006 ZJH 组数
    for (const PlatItem& it : vecItems) {
        vec.push_back(it.nPos);
        vec.push_back(ints(it.dX));
        vec.push_back(ints(it.dY));
        vec.push_back(ints(it.dD));
    }
    for (const PlatItem& it : vecItems) {
        vec.push_back(it.nPos);
        vec.push_back(ints(it.dAx));
        vec.push_back(ints(it.dAy));
        vec.push_back(ints(it.dAd));
    }
    vec.resize(33, 0);   // 20261006 ZJH 定长 33
    return vec;
}

// 20261006 ZJH 防撞限位放到 ±1000（分离布景对象在取料位、目标在装配位，偏差三百来 mm）
void wideMoveLimit(AlignEngineRig& rig) {
    rig.ws.options.moveLimit.dMaxX = 1000.0;
    rig.ws.options.moveLimit.dMaxY = 1000.0;
    rig.ws.options.moveLimit.dMaxD = 1000.0;
    rig.ws.options.moveLimit.dMinX = -1000.0;
    rig.ws.options.moveLimit.dMinY = -1000.0;
    rig.ws.options.moveLimit.dMinD = -1000.0;
}

// 20261006 ZJH 任意位置数的布景：位置 k 的目标 Mark 在 vecWorld[k]，对象 Mark 在它旁边 (+0.3, −0.2)，相机 k 对准 vecWorld[k]（不转、0.01 mm/px）
void setupGridSim(VirtualXydPlatform& sim, const std::vector<Vec2>& vecWorld) {
    sim.vecTarget = vecWorld;
    sim.vecObject0.clear();
    sim.vecCam.clear();
    for (const Vec2& w : vecWorld) {
        sim.vecObject0.push_back(w + Vec2{0.3, -0.2});
        VirtualXydPlatform::Camera c;
        c.vCenterWorld = w;
        sim.vecCam.push_back(c);
    }
    sim.vRotCenter0 = Vec2{3.0, -4.0};
    sim.dNoisePx = 0.0;
}

// 20261006 ZJH 品种 0 检查组 0 的目标距离：检查模式、阈值 0.01、标准 [100, 50, 50, 50]（4 边矩形只有上边对）
void setTargetRectCheck(AlignEngineRig& rig) {
    REQUIRE(rig.editProduct(0, [](AlignProduct& p) {
        REQUIRE_FALSE(p.vecChecks.isEmpty());
        AlignCheckInfo& c = p.vecChecks[0];
        c.bCheckDistanceValid = true;
        c.nCheckMode = 1;
        c.bCheckTargetDis = true;
        c.dTargetDisThreshold = 0.01;
        c.arrTargetDis[0] = 100.0;
        c.arrTargetDis[1] = 50.0;
        c.arrTargetDis[2] = 50.0;
        c.arrTargetDis[3] = 50.0;
    }));
}

}  // namespace

TEST_CASE("评审 M1 R-083 FXYA 不读跨 PC 目标（VA:58887-60049 不调 CommuciateGetTarget*）：开着模式 2、本机没拍目标 → 入口无条件查「目标已拍好」"
          "（VA:59159），回 [37, −1]、记 7000，临时区一次都不读") {
    AlignEngineRig rig(4, true);
    rig.ws.options.nTarInfoCommModeInDiffPc = 2;
    startPlain(rig);
    pokeTB(rig, {1, 2, ints(100.0), ints(200.0), 0, 0, 0, 0, 2, 0, 0});   // 20261006 ZJH 一块合法的图像坐标块（位置 2）
    const PlcReply r = rig.runCommand(37, {1, 1});
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    CHECK(r.nCode == 37);
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::TargetSearchErr);
    CHECK(r.readsAt(kT) == 0);   // 20261006 ZJH 修前 FXYA 读临时区（按 FAAL 口径推断，R-068）
}

TEST_CASE("评审 M1 R-083 读平台坐标旗粘滞：FACO 开模式 1 读回目标平台坐标后，FXYA 不读也不重置——Case2 沿用上一次读回的坐标"
          "（临时区随后被改写也不看），算出的绝对位与 FACO 逐值相同") {
    VirtualXydPlatform sim;
    setupSeparateB(sim, 1.2, -0.7, 0.8);
    AlignEngineRig rig(4, true);
    rig.ws.options.nTarInfoCommModeInDiffPc = 1;
    wideMoveLimit(rig);
    seedCalibB(rig, sim);
    REQUIRE(rig.editProduct(0, [](AlignProduct& p) { p.precision.nMaxTimes = 0; }));   // 20261006 ZJH M = 0：动一次即回（X-49）
    sim.attach(rig.io, rig.port);
    sim.publishAxes(rig.io);
    startB(rig);
    REQUIRE(rig.runCommand(20, {12}).nR == 0);   // 20261006 ZJH FTGT 后半：本机目标（「目标已拍好」）
    pokeTB(rig, platformBlock({{2, -47.0, 303.0, 0.0}, {3, 53.0, 302.5, 0.0}}));   // 20261006 ZJH 另一台工控机给的目标平台坐标（轴位 0）
    REQUIRE(rig.runCommand(25, {12}).nR == 0);   // 20261006 ZJH FOBJ 前半
    const PlcReply rFaco = rig.runCommand(30, {1});
    REQUIRE(rFaco.bDone);
    INFO(rig.status().strLastError.toStdString());
    REQUIRE(rFaco.nR == 0);
    REQUIRE(rFaco.readsAt(kT) == 1);             // 20261006 ZJH FACO 读了临时区（SetIsReadTargetPlatformPos(TRUE)）
    const Axis3 a1 = rig.status().lastOutputs.axisAbsolute;   // 20261006 ZJH 用读回坐标算出的 A
    // 20261006 ZJH 临时区改写：FXYA 若读临时区，算出来就不同
    pokeTB(rig, platformBlock({{2, -40.0, 290.0, 0.0}, {3, 60.0, 291.0, 0.0}}));
    const PlcReply r = rig.runCommand(37, {1, 1}, {}, 10000);
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    CHECK(r.nCode == 37);
    CHECK(r.nR == 0);
    CHECK(r.readsAt(kT) == 0);
    const Axis3 a2 = rig.status().lastOutputs.axisAbsolute;   // 20261006 ZJH FXYA 第 0 轮的 A
    CHECK(a2.dX == doctest::Approx(a1.dX).epsilon(1e-12));
    CHECK(a2.dY == doctest::Approx(a1.dY).epsilon(1e-12));
    CHECK(a2.dD == doctest::Approx(a1.dD).epsilon(1e-12));
}

TEST_CASE("评审 M2 R-075 订正 尺寸复核不看 Exe*CheckModeWhenAlign 的三处（VA:33287-33328、19158 / 19194、19843 / 19879、29368）：FGTW、FCNO 全部 / 集合版、"
          "FCNT 集合版开着「对位时检查」照样复核，超差回失败") {
    SUBCASE("FGTW（分离 4 位，目标两 Mark 距离 100、标准 99）") {
        VirtualXydPlatform sim;
        setupSeparateB(sim, 1.2, -0.7, 0.8);
        AlignEngineRig rig(4, true);
        rig.ws.options.bExeTargetCheckWhenAlign = true;
        setDistanceCheck(rig, true, false, 1, 99.0);
        worldB(rig, sim);
        const PlcReply r = rig.runCommand(91, {12});
        REQUIRE(r.bDone);
        CHECK(r.nCode == 91);
        CHECK(r.nR == -1);
        CHECK(rig.status().eLastError == AlignErrCode::TargetProductSizeWarn);
    }
    SUBCASE("FCNO 全部（码 4）与集合版（掩码 259 → 位置 0、1）") {
        VirtualXydPlatform sim;
        sim.setupDefault(0.6, -0.4, 0.9, 0.0);
        AlignEngineRig rig;
        rig.ws.options.bExeTargetCheckWhenAlign = true;
        setDistanceCheck(rig, true, false, 1, 99.0);
        worldB(rig, sim);
        PlcReply r = rig.runCommand(83, {5});
        REQUIRE(r.bDone);
        CHECK(r.nCode == 83);
        CHECK(r.nR == -1);
        CHECK(rig.status().eLastError == AlignErrCode::TargetProductSizeWarn);
        r = rig.runCommand(83, {259});
        REQUIRE(r.bDone);
        CHECK(r.nR == -1);
        CHECK(rig.status().eLastError == AlignErrCode::TargetProductSizeWarn);
    }
    SUBCASE("FCNT 集合版（掩码 259 → 位置 0、1；对象两 Mark 距离 100、标准 1）") {
        VirtualXydPlatform sim;
        sim.setupDefault(0.6, -0.4, 0.9, 0.0);
        AlignEngineRig rig;
        rig.ws.options.bExeObjectCheckWhenAlign = true;
        setDistanceCheck(rig, false, true, 1, 1.0);
        worldB(rig, sim);
        const PlcReply r = rig.runCommand(51, {259});
        REQUIRE(r.bDone);
        CHECK(r.nCode == 51);
        CHECK(r.nR == -1);
        CHECK(rig.status().eLastError == AlignErrCode::ObjectProductSizeWarn);
    }
}

TEST_CASE("评审 M3 R-085 FAFO 计算步模式 1：读回的目标点先加回 s⊙(A[N−1] − A_i)（BAT:25835-25863）再退回目标标定轴位——"
          "同一组平台坐标、位置 2 的读回轴位不同，求出的目标固定补偿相同") {
    VirtualXydPlatform sim;
    setupSeparateB(sim, 1.2, -0.7, 0.8);
    AlignEngineRig rig(4, true);
    rig.ws.options.nTarInfoCommModeInDiffPc = 1;
    REQUIRE(rig.editProduct(0, [](AlignProduct& p) { p.bTargetFixOffsetEnable = true; }));
    worldB(rig, sim);
    REQUIRE(rig.runCommand(25, {12}).nR == 0);   // 20261006 ZJH FOBJ 前半
    pokeTB(rig, platformBlock({{2, -47.0, 303.0, 0.0}, {3, 53.0, 302.5, 0.0}}));
    PlcReply r = rig.runCommand(92, {2, 12, 1});   // 20261006 ZJH FAFO 计算步 → 组 1
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    REQUIRE(r.nR == 0);
    pokeTB(rig, platformBlock({{2, -47.0, 303.0, 0.0, 1.0, 0.5, 0.0}, {3, 53.0, 302.5, 0.0}}));   // 20261006 ZJH 位置 2 的轴位 (1, 0.5)
    r = rig.runCommand(92, {2, 12, 2});            // 20261006 ZJH → 组 2
    REQUIRE(r.bDone);
    REQUIRE(r.nR == 0);
    const AlignProduct* pP = rig.store->products()->product(0);
    REQUIRE(pP != nullptr);
    const OffsetEntry f1 = pP->arrTargetFixOffset[0];
    const OffsetEntry f2 = pP->arrTargetFixOffset[1];
    CHECK(f2.dX == doctest::Approx(f1.dX).epsilon(1e-9));   // 20261006 ZJH 修前位置 2 多平移 s⊙(1, 0.5)：组 2 的 X / Y 偏开
    CHECK(f2.dY == doctest::Approx(f1.dY).epsilon(1e-9));
    CHECK(f2.dD == doctest::Approx(f1.dD).epsilon(1e-9));
}

TEST_CASE("评审 M4 R-072 订正 D-145 FSPE 切曝光失败回失败（BV CameraExposureSetting 返回假回 FALSE，VA:50737-50744）：位置 2 的相机不收曝光 → "
          "两个位置都下发过，回 [68, −1]、记 3010（相机在采集）") {
    AlignEngineRig rig;
    FakePositionPort::Station st;   // 20261006 ZJH 位置 2 的工位：曝光写不进去
    st.bExposureOk = false;
    rig.port.setStation(QStringLiteral("S1"), st);
    startPlain(rig);
    rig.port.clearRecords();
    const PlcReply r = rig.runCommand(68, {0, 5, 1});
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    CHECK(r.nCode == 68);
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::CameraExposureSetParamErr);
    CHECK(rig.port.exposures().size() == 2);   // 20261006 ZJH BV 各位置并行切，失败的不挡别的
}

TEST_CASE("评审 M5 R-069 订正 FGTW / FGTP 的扩展号照分发器（VA:4855-4875、4924-4952、5100-5130）：开着多标定扩展时一定设——"
          "开 TargetSearchExProduct 且号合法用 nP4−1、越界设 0 不回失败；没开 TargetSearchExProduct 设 0") {
    AlignEngineRig rig(4, true);
    rig.ws.nCalibExtensionNum = 1;
    rig.ws.options.bTargetSearchExProduct = true;
    startPlain(rig);
    PlcReply r = rig.runCommand(93, {12, 1, 0, 2});   // 20261006 ZJH nP4 = 2 → 扩展号 1
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    CHECK(r.nR == 0);
    CHECK(rig.status().nExProductIndex == 1);
    r = rig.runCommand(93, {12, 1, 0, 5});            // 20261006 ZJH nP4 = 5 → 4 > 扩展数 + 1：设 0、照常拍（修前回 5000）
    REQUIRE(r.bDone);
    CHECK(r.nR == 0);
    CHECK(rig.status().nExProductIndex == 0);
    rig.engine->stop();
    rig.engine.reset();
    rig.ws.options.bTargetSearchExProduct = false;
    rig.ws.options.bObjectSearchExProduct = true;
    startB(rig);
    REQUIRE(rig.runCommand(25, {12, 0, 2}).nR == 0);   // 20261006 ZJH FOBJ nP3 = 2 → 扩展号 1
    REQUIRE(rig.status().nExProductIndex == 1);
    r = rig.runCommand(93, {12, 1, 0, 2});
    REQUIRE(r.bDone);
    CHECK(r.nR == 0);
    CHECK(rig.status().nExProductIndex == 0);          // 20261006 ZJH 没开 TargetSearchExProduct：分发器设 0（修前粘滞为 1）
}

TEST_CASE("评审 M6 R-087 居中基准 + 跨 PC 模式 1（主会话裁定照 BV）：居中那一次目标仍取读回的平台坐标、目标轴位换成十字的 0"
          "（BAT:34436-34439、34935-34941）——读回轴位为 0 且补偿全 0 时 Bench 区（居中 O）与 MOVE_POS（主对位 O）逐值相同") {
    VirtualXydPlatform sim;
    setupSeparateB(sim, 1.2, -0.7, 0.8);
    AlignEngineRig rig(4, true);
    rig.ws.options.nTarInfoCommModeInDiffPc = 1;
    rig.ws.options.bEnableAlignBenchCenter = true;
    wideMoveLimit(rig);
    worldB(rig, sim);
    pokeTB(rig, platformBlock({{2, -47.0, 303.0, 0.0}, {3, 53.0, 302.5, 0.0}}));
    REQUIRE(rig.runCommand(25, {12}).nR == 0);   // 20261006 ZJH FOBJ 前半（目标位置从没取过图：十字像点无效）
    const PlcReply r = rig.runCommand(30, {1});
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    CHECK(r.nR == 0);   // 20261006 ZJH 修前居中那一次换成十字像点：目标位置没取过图 → −4（7103）
    REQUIRE(r.vecBackup.size() == 3);
    REQUIRE(r.vecMovePos.size() == 3);
    CHECK(r.vecBackup == r.vecMovePos);
}

TEST_CASE("评审 M8 R-070 订正 FGAP 切曝光的候补号 = P2−1 原值（VA:26312）：P2 = 3 按候补 2 的对象曝光切；P2 = 0（−1）BV 参数错整次不切") {
    AlignEngineRig rig;
    rig.ws.options.bSearchShutter = true;
    REQUIRE(rig.editProduct(0, [](AlignProduct& p) {
        p.object.bCandidateEnable = true;
        p.object.arrCandidateValid[2] = true;
        for (auto& arr : p.object.vecShutters) {
            arr[2].bShutterEnable = true;   // 20261006 ZJH 候补 2：曝光 7.5 ms
            arr[2].dShutterMs = 7.5;
        }
    }));
    startPlain(rig);
    rig.port.clearRecords();
    REQUIRE(rig.runCommand(24, {1, 3}).nR == 0);
    QVector<PosExposure> vecExp = rig.port.exposures();
    REQUIRE(vecExp.size() == 1);
    CHECK(vecExp[0].bShutter);                  // 20261006 ZJH 修前按候补 0 切（曝光开关关）
    CHECK(vecExp[0].dShutterMs == 7.5);
    rig.port.clearRecords();
    REQUIRE(rig.runCommand(24, {1, 0}).nR == 0);   // 20261006 ZJH 候补开、P2 = 0：搜模板 0，曝光不切
    CHECK(rig.port.exposures().isEmpty());
}

TEST_CASE("评审 m1 R-090 FWDR 位置号 4（P2 = 5）在 N ≥ 5 时取全部 N 个位置的均值再算半径（VA:64301-64314，03 §2.28）") {
    VirtualXydPlatform sim;
    setupGridSim(sim, {Vec2{-100.0, 0.0}, Vec2{0.0, 0.0}, Vec2{100.0, 0.0}, Vec2{-100.0, 50.0}, Vec2{100.0, 60.0}});
    AlignEngineRig rig(5, false);
    worldB(rig, sim);
    REQUIRE(rig.runCommand(20, {5}).nR == 0);   // 20261006 ZJH FTGT 全部 5 个位置
    const PlcReply r = rig.runCommand(61, {0, 5});
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    CHECK(r.nR == 0);
    // 20261006 ZJH 均值 = (0, 22) − C0 (3, −4) = (−3, 26)；修前只取位置 4：(100 − 3, 60 + 4)
    CHECK(std::abs(r.vecMovePos[0] - ints(std::hypot(3.0, 26.0))) <= 1);
}

TEST_CASE("评审 m2 / m3 R-086 FGTP 不查目标工具（VA:35207-35227）、FGTW / FGTP 入口不做分离时的目标缺省填充（只有 FTGT / FTGC / FCNO / FTOC / FCNT / FXYA 做）") {
    AlignEngineRig rig(4, true);
    rig.ws.vecPositions[2].target.strNode.clear();   // 20261006 ZJH 位置 3 没映射目标节点
    startPlain(rig);
    PlcReply r = rig.runCommand(93, {12});
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    CHECK(r.nR == 0);                                // 20261006 ZJH 修前预检报 2011
    const AlignEngineStatus s = rig.status();
    REQUIRE(s.vecTarget.size() == 4);
    CHECK_FALSE(s.vecTarget[0].bValid);              // 20261006 ZJH 修前入口把 [0, 2) 填成 (0,0,0) + OK
    CHECK_FALSE(s.vecTarget[1].bValid);
    r = rig.runCommand(91, {12});                    // 20261006 ZJH FGTW 照查目标工具
    REQUIRE(r.bDone);
    CHECK(r.nR == -1);
    CHECK(rig.status().eLastError == AlignErrCode::TargetSearchToolInvalid);
}

TEST_CASE("评审 m4 R-089 FGOW 不切曝光（VA:64505-65220 没有 CameraExposureSetting）；只在成功且 SaveAlignPos、非自动或第 1 轮时落盘（VA:65083-65089）") {
    SUBCASE("不切曝光；定位失败不落盘") {
        AlignEngineRig rig;
        rig.ws.options.bSearchShutter = true;
        startPlain(rig);
        REQUIRE(rig.runCommand(25, {5}).nR == 0);   // 20261006 ZJH FOBJ 两个位置：成功并落盘
        REQUIRE(rig.store->searchData(0)->vecObject[0].bValid);
        rig.port.clearRecords();
        rig.port.setFailSearches(10);
        const PlcReply r = rig.runCommand(62, {1, 1});
        REQUIRE(r.bDone);
        CHECK(r.nR == -1);
        CHECK(rig.port.exposures().isEmpty());       // 20261006 ZJH 修前按候补切了一次
        CHECK_FALSE(rig.status().vecObject[0].bValid);
        CHECK(rig.store->searchData(0)->vecObject[0].bValid);   // 20261006 ZJH 修前失败结果也落盘
    }
    SUBCASE("SaveAlignPos 关：成功也不落盘") {
        VirtualXydPlatform sim;
        sim.setupDefault(0.6, -0.4, 0.0, 0.0);
        AlignEngineRig rig;
        rig.ws.options.bSaveAlignPos = false;
        worldB(rig, sim);
        const PlcReply r = rig.runCommand(62, {1, 1});
        REQUIRE(r.bDone);
        INFO(rig.status().strLastError.toStdString());
        CHECK(r.nR == 0);
        CHECK(rig.status().vecObject[0].bValid);
        CHECK_FALSE(rig.store->searchData(0)->vecObject[0].bValid);
    }
}

TEST_CASE("评审 m5 R-091 D-146 预检补齐：FOBG 查目标工具（VA:25967-25997）、FTGG 查相机（及目标工具，VA:17815-17880）、FCPI 查对象工具（VA:50762-50785）") {
    SUBCASE("FOBG：目标工具无效 → 2011") {
        AlignEngineRig rig;
        rig.ws.vecPositions[0].target.strNode.clear();
        startPlain(rig);
        const PlcReply r = rig.runCommand(28, {2});
        REQUIRE(r.bDone);
        CHECK(r.nCode == 28);
        CHECK(r.nR == -1);
        CHECK(rig.status().eLastError == AlignErrCode::TargetSearchToolInvalid);
    }
    SUBCASE("FTGG：相机没在采集 → 3000（BV 预检失败回「成功 + 像点」，X-22，【修】回失败）") {
        AlignEngineRig rig;
        FakePositionPort::Station st;
        st.bReady = false;
        rig.port.setStation(QStringLiteral("S1"), st);
        startPlain(rig);
        const PlcReply r = rig.runCommand(23, {1});
        REQUIRE(r.bDone);
        CHECK(r.nCode == 23);
        CHECK(r.nR == -1);
        CHECK(rig.status().eLastError == AlignErrCode::CameraNotGrab);
    }
    SUBCASE("FTGG：目标工具无效 → 2011") {
        AlignEngineRig rig;
        rig.ws.vecPositions[1].target.strNode.clear();
        startPlain(rig);
        const PlcReply r = rig.runCommand(23, {1});
        REQUIRE(r.bDone);
        CHECK(r.nR == -1);
        CHECK(rig.status().eLastError == AlignErrCode::TargetSearchToolInvalid);
    }
    SUBCASE("FCPI：对象工具无效 → 2010、不发事件") {
        AlignEngineRig rig;
        rig.opts.nFcpiSettleMs = 0;
        rig.ws.vecPositions[0].object.strNode.clear();
        startPlain(rig);
        std::atomic<int> nEvents{0};
        rig.engine->setDisplaySwitchListener([&](int) { ++nEvents; });
        const PlcReply r = rig.runCommand(81, {1});
        REQUIRE(r.bDone);
        CHECK(r.nCode == 81);
        CHECK(r.nR == -1);
        CHECK(rig.status().eLastError == AlignErrCode::ObjectSearchToolInvalid);
        CHECK(nEvents.load() == 0);
    }
}

TEST_CASE("评审 m6 R-092 跨 PC 位置号越界的错误码照 BV（PLC 只见 −1）：FAAC 模式 2 记 1004（VA:5947）、模式 1 不设码（VA:6003）；FAFO 计算步记 5000（VA:48380）") {
    SUBCASE("FAAC 模式 2") {
        AlignEngineRig rig(4, true);
        rig.ws.options.nTarInfoCommModeInDiffPc = 2;
        startPlain(rig);
        pokeTB(rig, {1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0});   // 20261006 ZJH 位置号 0：对象那一半
        const PlcReply r = rig.runCommand(33, {1, 1});
        REQUIRE(r.bDone);
        CHECK(r.nCode == 33);
        CHECK(r.nR == -1);
        CHECK(rig.status().eLastError == AlignErrCode::PlatformPosNumError);
    }
    SUBCASE("FAAC 模式 1") {
        AlignEngineRig rig(4, true);
        rig.ws.options.nTarInfoCommModeInDiffPc = 1;
        startPlain(rig);
        pokeTB(rig, {1, 1, 0, 0, 0, 1, 0, 0, 0});          // 20261006 ZJH 位置号 1
        const PlcReply r = rig.runCommand(33, {1, 1});
        REQUIRE(r.bDone);
        CHECK(r.nR == -1);
        CHECK(rig.status().eLastError == AlignErrCode::Ok);
    }
    SUBCASE("FAFO 计算步（模式 1）") {
        AlignEngineRig rig(4, true);
        rig.ws.options.nTarInfoCommModeInDiffPc = 1;
        REQUIRE(rig.editProduct(0, [](AlignProduct& p) { p.bTargetFixOffsetEnable = true; }));
        startPlain(rig);
        pokeTB(rig, {1, 1, 0, 0, 0, 1, 0, 0, 0});
        const PlcReply r = rig.runCommand(92, {2, 12, 1});
        REQUIRE(r.bDone);
        CHECK(r.nCode == 92);
        CHECK(r.nR == -1);
        CHECK(rig.status().eLastError == AlignErrCode::CmdParamIsError);
    }
}

TEST_CASE("评审 m7 R-093 码 19 / 20 的局部尺寸复核照 BV：FTGC 不置距离索引（VA:16030、16203-16224）→ 四条边全判；分离 N = 8 的 FTGT 只判上边") {
    VirtualXydPlatform sim;
    setupGridSim(sim, {Vec2{0.0, 0.0}, Vec2{100.0, 0.0}, Vec2{0.0, 100.0}, Vec2{100.0, 100.0},
                       Vec2{0.0, 300.0}, Vec2{100.0, 300.0}, Vec2{0.0, 400.0}, Vec2{100.0, 400.0}});
    AlignEngineRig rig(8, true);
    setTargetRectCheck(rig);
    worldB(rig, sim);
    REQUIRE(rig.runCommand(21, {12, 1}).nR == -1);   // 20261006 ZJH FTGC 后半全部：下 / 左 / 右边不符，失败（结果槽照写）
    PlcReply r = rig.runCommand(21, {20, 1});        // 20261006 ZJH FTGC 码 19（位置 4、5）
    REQUIRE(r.bDone);
    CHECK(r.nR == -1);                               // 20261006 ZJH 修前置了索引 19、只判上边 → 成功
    CHECK(rig.status().eLastError == AlignErrCode::TargetProductSizeWarn);
    r = rig.runCommand(20, {20});                    // 20261006 ZJH FTGT 码 19：BV 置索引、分离 N = 8 有局部检查
    REQUIRE(r.bDone);
    CHECK(r.nR == 0);
}

TEST_CASE("评审 m7 R-093 分离 N = 10 没有局部尺寸复核（VAC 局部检查只在不分离 4 / 5、分离 8）：FTGT 码 19 照样四条边全判") {
    VirtualXydPlatform sim;
    setupGridSim(sim, {Vec2{50.0, 50.0}, Vec2{0.0, 0.0}, Vec2{100.0, 0.0}, Vec2{0.0, 100.0}, Vec2{100.0, 100.0},
                       Vec2{50.0, 350.0}, Vec2{0.0, 300.0}, Vec2{100.0, 300.0}, Vec2{0.0, 400.0}, Vec2{100.0, 400.0}});
    AlignEngineRig rig(10, true);
    setTargetRectCheck(rig);
    worldB(rig, sim);
    REQUIRE(rig.runCommand(20, {12}).nR == -1);   // 20261006 ZJH FTGT 后半全部：失败（结果槽照写）
    const PlcReply r = rig.runCommand(20, {20});  // 20261006 ZJH FTGT 码 19（位置 5、6）
    REQUIRE(r.bDone);
    CHECK(r.nR == -1);                            // 20261006 ZJH 修前按 4 边局部检查只判上边 → 成功
    CHECK(rig.status().eLastError == AlignErrCode::TargetProductSizeWarn);
}

TEST_CASE("评审 m8 R-094 手动选点把对话框给的整个点（含辅助点）写进结果槽（B:53729-53730 / 53771-53772）；对话框没给的辅助点清零，不带失败那一拍的辅助点") {
    FakeManualPickPort pick;
    pick.setPoint(321.5, 654.25);
    pick.setAux(0, 330.0, 660.0);
    AlignEngineRig rig;
    rig.ws.options.bManualAfTarSearchFail = true;
    FakePositionPort::Station st;   // 20261006 ZJH 定位结果带辅助点（失败也带，S-SNP-06）
    for (FakePositionPort::Mark& mk : st.arrCand) {
        mk.arrAux[0] = PosAux{5.0, 6.0, 0.0};
        mk.arrAux[1] = PosAux{7.0, 8.0, 0.0};
    }
    rig.port.setStation(QStringLiteral("S0"), st);
    rig.port.setStation(QStringLiteral("S1"), st);
    startWithPick(rig, &pick);
    rig.port.setFailSearches(10);
    const PlcReply r = rig.runCommand(20, {5});
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    REQUIRE(r.nR == 0);
    const std::shared_ptr<const AlignSearchData> pSd = rig.store->searchData(0);
    REQUIRE(pSd);
    REQUIRE(pSd->vecTarget.size() == 2);
    CHECK(pSd->vecTarget[0].coord.vPos.dX == 321.5);
    CHECK(pSd->vecTarget[0].coord.arrAux[0].dX == 330.0);   // 20261006 ZJH 修前保留失败那一拍的 (5, 6)
    CHECK(pSd->vecTarget[0].coord.arrAux[0].dY == 660.0);
    CHECK(pSd->vecTarget[0].coord.arrAux[1].dX == 0.0);     // 20261006 ZJH 修前 (7, 8)
    CHECK(pSd->vecTarget[0].coord.arrAux[1].dY == 0.0);
}

TEST_CASE("评审 m9 R-095 对位工具里的产品 / 平台偏差：FAFO 计算步用它的求解结果覆盖（BAT:26230-26304）——之后 FGPO 回的不再是上一次 FACO 的产品偏差") {
    VirtualXydPlatform sim;
    setupSeparateB(sim, 1.2, -0.7, 0.8);
    AlignEngineRig rig(4, true);
    REQUIRE(rig.editProduct(0, [](AlignProduct& p) { p.bTargetFixOffsetEnable = true; }));
    worldB(rig, sim);
    REQUIRE(rig.runCommand(20, {12}).nR == 0);            // 20261006 ZJH FTGT 后半（轴位 0）
    sim.moveRelative(rig.io, Axis3{1.0, 0.5, 0.0});       // 20261006 ZJH 平台走开：对象在另一个轴位拍
    REQUIRE(rig.runCommand(25, {12}).nR == 0);            // 20261006 ZJH FOBJ 前半
    const PlcReply rFaco = rig.runCommand(30, {1});       // 20261006 ZJH 超限（跨 300 mm），偏差照算、不消耗拍照状态
    REQUIRE(rFaco.bDone);
    REQUIRE(rig.status().eLastError == AlignErrCode::PlatformMoveOverFlow);
    PlcReply r = rig.runCommand(67);
    REQUIRE(r.nR == 0);
    const std::vector<std::int32_t> vecFaco = r.vecBackup;   // 20261006 ZJH FACO 的产品偏差
    r = rig.runCommand(92, {2, 12, 1});                    // 20261006 ZJH FAFO 计算步
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    REQUIRE(r.nR == 0);
    r = rig.runCommand(67);
    REQUIRE(r.nR == 0);
    CHECK(r.vecBackup != vecFaco);                         // 20261006 ZJH 修前 FGPO 仍回 FACO 那一次的
}

TEST_CASE("评审 m10 R-096 两位置角度复核不在拾取 / 点胶工位上做（VAC:6335-6342）：平台表 PlatformPick = 1 时标准错 30° 也通过") {
    VirtualXydPlatform sim;
    sim.setupDefault(0.6, -0.4, 0.9, 0.0);
    AlignEngineRig rig;
    rig.ws.options.bSizeCheckAngleEnable = true;
    QJsonObject oRaw;   // 20261006 ZJH 导入写下的平台表原值（叶子都是文本）
    oRaw.insert(QStringLiteral("PlatformPick"), QStringLiteral("1"));
    rig.ws.extra.insert(QStringLiteral("bvPlatformTable"), oRaw);
    REQUIRE(rig.editProduct(0, [](AlignProduct& p) {
        AlignCheckInfo& c = p.vecChecks[0];
        c.bCheckDistanceValid = true;
        c.nCheckMode = 1;
        c.bCheckTargetAngle = true;
        c.dTargetAngleThreshold = 0.01;
        c.arrTargetAngle[0] = 30.0;
    }));
    worldB(rig, sim);
    const PlcReply r = rig.runCommand(20, {5});
    REQUIRE(r.bDone);
    INFO(rig.status().strLastError.toStdString());
    CHECK(r.nR == 0);   // 20261006 ZJH 修前与上料工位同样查、回 2027
}
