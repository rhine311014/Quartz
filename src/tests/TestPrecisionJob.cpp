// 20261012 ZJH Q6-T6 精度体检作业：假钩子 + 假平台跑各步。
// 假平台按运行换算的口径出平台坐标（P = Mark 世界坐标 − 标定认为的旋转中心 − 命令平移），真值全部已知：
// 真旋转中心与标定中心差多少（第 7 步应量出它）、轴当量误差与反向间隙（第 8 步）、到位那一张多出的抖动（第 4 步）。
// 另核：走位步借不到中枢不走、中途失败 / 中止也回起点并还中枢；不适用的步一个钩子都不碰；中止在两拍之间生效；作业线程的回调顺序
#include <doctest/doctest.h>
#include "CalibSolver.h"
#include "GoldenSample.h"
#include "PathExpand.h"
#include "PrecisionCheckJob.h"
#include "PrecisionPageController.h"

#include <HalconCpp.h>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QMutex>
#include <QPointF>
#include <QTemporaryDir>
#include <QThread>
#include <array>
#include <chrono>
#include <cmath>
#include <functional>
#include <thread>

using namespace quartz::ui;
using namespace quartz::vision::precision;
using quartz::align::Axis3;
using quartz::vision::CalibPlateData;

namespace {

constexpr double kPi = 3.14159265358979323846;   // π（MSVC 缺省不给 M_PI）

// 20261012 ZJH 假平台：Mark 固定在平台上，平台平移（带当量误差与间隙）、绕真中心转；拍照按运行换算口径给平台坐标
struct FakeStage {
    QPointF ptCenterTrue{10.0, 5.0};   // 真旋转中心（世界，mm）
    QPointF ptCalibErr{0.0, 0.0};      // 标定的旋转中心 − 真中心（mm）：第 7 步该量出的偏心就是它
    QPointF ptMark0{12.0, 6.0};        // Mark 在起点时的世界坐标（mm）
    double dScaleErr = 0.0;            // 轴当量误差：实走 = 命令 × (1 + 它)
    double dBacklashMm = 0.0;          // 反向间隙（mm，两根轴一样）
    double dBacklashYMm = 0.0;         // 只加在 Y 轴上的间隙（mm；核 Y 轴真测了）
    bool bNoCalib = false;             // 这个位置没标定（拍照给不出平台坐标）
    QString strPlatWhy;                // 20261012 ZJH 给不出平台坐标时钩子说的原因（空 = 不说）
    double dRotBiasMm = 0.0;           // 转过之后每张多出来的定位偏差（x 方向，mm；与转向无关——正反两次解出的中心因此分开）
    double dSettleDriftMm = 0.0;       // 走位后第一张多出来的抖动（x 方向，mm）
    double dNoiseMm = 0.0;             // 每张的噪声幅度（确定性伪随机，mm）
    int nFailMoveAt = -1;              // 第几次走位失败（0 起；-1 = 不失败）
    int nAbortAfterMoves = -1;         // 走了这么多次之后置中止（-1 = 不置）
    std::atomic_bool* pAbort = nullptr;   // 置中止用
    // 状态
    double dCmdX = 0.0, dCmdY = 0.0, dCmdD = 0.0;   // 命令（相对起点、平台系）
    int nDirX = 0, nDirY = 0;          // 最近一次运动方向（间隙模型）
    bool bJustMoved = false;           // 走位后还没拍过
    int nShots = 0;                    // 拍了几张
    int nMoves = 0;                    // 走了几次（含失败那次）
    QVector<std::array<double, 3>> vecMoves;   // 成功的命令序列

    // 20261012 ZJH 实际平移：当量误差 + 间隙（沿最近一次运动方向少走半个间隙；换向时差一整个间隙）
    double actual(double dCmd, int nDir, double dExtraBacklash = 0.0) const {
        return dCmd * (1.0 + dScaleErr) - nDir * (dBacklashMm + dExtraBacklash) / 2.0;
    }
    bool move(double dx, double dy, double dd, QString* pErr) {
        const int nIdx = nMoves++;
        if (nAbortAfterMoves >= 0 && nMoves > nAbortAfterMoves && pAbort) pAbort->store(true);
        if (nIdx == nFailMoveAt) { *pErr = QStringLiteral("fake stage: move %1 failed").arg(nIdx); return false; }
        if (dx != dCmdX) nDirX = dx > dCmdX ? 1 : -1;
        if (dy != dCmdY) nDirY = dy > dCmdY ? 1 : -1;
        dCmdX = dx; dCmdY = dy; dCmdD = dd;
        bJustMoved = true;
        vecMoves.push_back({dx, dy, dd});
        return true;
    }
    PrecisionMarkShot shot() {
        const double dAx = actual(dCmdX, nDirX), dAy = actual(dCmdY, nDirY, dBacklashYMm);   // 实走平移
        const double dRad = dCmdD * kPi / 180.0;                                // 转角（x→y 为正）
        const double c = std::cos(dRad), s = std::sin(dRad);
        const double dRx = ptMark0.x() - ptCenterTrue.x(), dRy = ptMark0.y() - ptCenterTrue.y();
        const double dWx = ptCenterTrue.x() + dAx + c * dRx - s * dRy;           // Mark 世界坐标
        const double dWy = ptCenterTrue.y() + dAy + s * dRx + c * dRy;
        // 运行换算：相对标定认为的旋转中心（起点时的世界位置 + 命令平移）
        double dPx = dWx - (ptCenterTrue.x() + ptCalibErr.x() + dCmdX);
        double dPy = dWy - (ptCenterTrue.y() + ptCalibErr.y() + dCmdY);
        if (bJustMoved) dPx += dSettleDriftMm;
        if (dCmdD != 0.0) dPx += dRotBiasMm;
        bJustMoved = false;
        const int k = nShots++;
        dPx += dNoiseMm * std::sin(k * 1.7 + 0.3);
        dPy += dNoiseMm * std::cos(k * 2.3 + 0.1);
        PrecisionMarkShot out;
        out.bPlat = !bNoCalib; out.dPlatX = dPx; out.dPlatY = dPy;
        if (bNoCalib) out.strPlatWhy = strPlatWhy;
        out.dPxX = 100.0 + dPx * 100.0; out.dPxY = 200.0 + dPy * 100.0;   // 0.01 mm/px
        return out;
    }
};

// 20261012 ZJH 装配钩子 + 计数
struct AsmRig {
    FakeStage stage;
    int nBorrow = 0, nGiveBack = 0, nSleepMs = 0;
    bool bBorrowFails = false;
    double dLimitMm = 1e9, dLimitDeg = 1e9;   // 20261012 ZJH 评审 B-S2：假限位（预检按它拒）
    QVector<std::array<double, 3>> vecChecked;   // 20261012 ZJH 预检过的每一处
    PrecisionHooks hooks() {
        PrecisionHooks h;
        h.fnContext = [](const PrecisionTarget&) {
            PrecisionContext c; c.eKind = PrecisionStationKind::Assembly; c.bHasMotion = true; c.bHasCalib = true; return c;
        };
        h.fnSnapMark = [this](const PrecisionTarget&, PrecisionMarkShot* p, QString*) { *p = stage.shot(); return true; };
        h.fnBorrow = [this](const QString&, QString* pErr) {
            if (bBorrowFails) { *pErr = QStringLiteral("busy: auto-run"); return false; }
            ++nBorrow; return true;
        };
        h.fnGiveBack = [this](const QString&) { ++nGiveBack; };
        h.fnCurrentAxis = [](const QString&, Axis3* p, QString*) { *p = Axis3{100.0, 50.0, 0.0}; return true; };
        h.fnMovePlatform = [this](const QString&, const Axis3& a0, double dx, double dy, double dd, QString* pErr) {
            CHECK(a0.dX == doctest::Approx(100.0));   // 始终相对起始轴位
            return stage.move(dx, dy, dd, pErr);
        };
        h.fnSleep = [this](int nMs, const std::atomic_bool&) { nSleepMs += nMs; };
        h.fnCheckMove = [this](const QString&, const Axis3&, double dx, double dy, double dd, QString* pErr) {
            vecChecked.push_back({dx, dy, dd});
            if (std::fabs(dx) > dLimitMm || std::fabs(dy) > dLimitMm || std::fabs(dd) > dLimitDeg) {
                *pErr = QStringLiteral("fake limit");
                return false;
            }
            return true;
        };
        return h;
    }
};

PrecisionTarget asmTarget() {
    PrecisionTarget t;
    t.strStation = QStringLiteral("Asm1"); t.nPosition = 0; t.strPosStation = QStringLiteral("Pos0");
    t.strLabel = QStringLiteral("Asm1 / P0");
    return t;
}

PrecisionTarget inspTarget() {
    PrecisionTarget t; t.strStation = QStringLiteral("Insp1"); t.strLabel = QStringLiteral("Insp1");
    return t;
}

// 20261012 ZJH 一张有边的图（金样用）：底 40，中间一块 200
HalconCpp::HImage edgyImage() {
    HalconCpp::HImage img; img.GenImageConst("byte", 200, 200);
    img = img.ScaleImage(0.0, 40.0);
    HalconCpp::HRegion rect; rect.GenRectangle1(60.0, 60.0, 140.0, 140.0);
    return img.PaintRegion(rect, 200.0, "fill");
}

// 20261012 ZJH 最后一次成功的走位是不是回到了起点
bool endsAtStart(const FakeStage& s) {
    if (s.vecMoves.isEmpty()) return false;
    const std::array<double, 3>& m = s.vecMoves.last();
    return m[0] == 0.0 && m[1] == 0.0 && m[2] == 0.0;
}

}   // namespace

TEST_CASE("Q6-T6 step 4 settle: jump = settle drift, back to start, hub borrowed and returned once") {
    AsmRig rig;
    rig.stage.dSettleDriftMm = 0.002;   // 2 µm
    std::atomic_bool bAbort{false};
    PrecisionRunner runner(rig.hooks(), PrecisionThresholds());
    PrecisionResult r = runner.run(PrecisionStep::MotionSettle, asmTarget(), PrecisionParams(), bAbort);
    INFO(r.strDetail.toStdString());
    CHECK(r.eStatus == PrecisionStatus::Pass);
    CHECK(r.dValue == doctest::Approx(2.0).epsilon(0.001));
    CHECK(r.strUnit == QStringLiteral("µm"));
    CHECK(r.dLimit == doctest::Approx(3.0));
    REQUIRE(rig.stage.vecMoves.size() >= 2);
    CHECK(rig.stage.vecMoves[0][0] == doctest::Approx(1.0));   // 先沿 X 走开 1 mm
    CHECK(endsAtStart(rig.stage));
    CHECK(rig.nBorrow == 1);
    CHECK(rig.nGiveBack == 1);
    CHECK(rig.nSleepMs == 500);                                 // 停稳等 500 ms
    // 抖动 4 µm 超 3 µm
    AsmRig rig2;
    rig2.stage.dSettleDriftMm = 0.004;
    PrecisionRunner runner2(rig2.hooks(), PrecisionThresholds());
    r = runner2.run(PrecisionStep::MotionSettle, asmTarget(), PrecisionParams(), bAbort);
    CHECK(r.eStatus == PrecisionStatus::Fail);
    CHECK(r.dValue == doctest::Approx(4.0).epsilon(0.001));
}

TEST_CASE("Q6-T6 step 7 rotation center: eccentricity = calib center error, follow keeps Mark in place, back to start") {
    AsmRig rig;
    rig.stage.ptCalibErr = QPointF(0.004, -0.002);   // |e| = 4.472 µm
    std::atomic_bool bAbort{false};
    PrecisionRunner runner(rig.hooks(), PrecisionThresholds());
    PrecisionResult r = runner.run(PrecisionStep::RotationCenter, asmTarget(), PrecisionParams(), bAbort);
    INFO(r.strDetail.toStdString());
    CHECK(r.eStatus == PrecisionStatus::Pass);
    CHECK(r.dValue == doctest::Approx(std::hypot(4.0, 2.0)).epsilon(0.001));
    CHECK(r.strUnit == QStringLiteral("µm"));
    // 转了 +3° 与 −3°，且带 XY 跟随（不跟随 Mark 会转出 2 mm 外）
    bool bPlus = false, bMinus = false;
    for (const std::array<double, 3>& m : rig.stage.vecMoves) {
        if (m[2] == doctest::Approx(3.0)) {
            bPlus = true;
            // 20261012 ZJH 评审 A-M11：跟随 Δ = (I − R)·P0，P0 ≈ (1.996, 1.002) mm、+3° 时 Δ ≈ (+0.055, −0.103) mm——方向也要对
            CHECK(m[0] == doctest::Approx(0.0552).epsilon(0.02));
            CHECK(m[1] == doctest::Approx(-0.1031).epsilon(0.02));
        }
        if (m[2] == doctest::Approx(-3.0)) bMinus = true;
    }
    CHECK(bPlus);
    CHECK(bMinus);
    CHECK(endsAtStart(rig.stage));
    CHECK(rig.nGiveBack == 1);
    // 偏 6.7 µm 超 5 µm
    AsmRig rig2;
    rig2.stage.ptCalibErr = QPointF(0.006, 0.003);
    PrecisionRunner runner2(rig2.hooks(), PrecisionThresholds());
    r = runner2.run(PrecisionStep::RotationCenter, asmTarget(), PrecisionParams(), bAbort);
    CHECK(r.eStatus == PrecisionStatus::Fail);
    CHECK(r.dValue == doctest::Approx(std::hypot(6.0, 3.0)).epsilon(0.001));
    // 转过之后定位偏 0.5 µm：±3° 两次解出的中心差约 19 µm、不确定度约 9.5 µm，比阈值 5 µm 大 → 测不准（没测成），照样回起点
    AsmRig rig3;
    rig3.stage.dRotBiasMm = 0.0005;
    PrecisionRunner runner3(rig3.hooks(), PrecisionThresholds());
    r = runner3.run(PrecisionStep::RotationCenter, asmTarget(), PrecisionParams(), bAbort);
    INFO(r.strDetail.toStdString());
    CHECK(r.eStatus == PrecisionStatus::Error);
    CHECK(r.strDetail.contains(QStringLiteral("测不准")));
    CHECK_FALSE(r.lstData.isEmpty());   // 算出来的数照样留在原始数据里
    CHECK(endsAtStart(rig3.stage));
    CHECK(rig3.nGiveBack == 1);
}

TEST_CASE("Q6-T6 step 8 linearity: scale error shows as linearity, backlash as dead zone; pre-load then back to start") {
    AsmRig rig;
    rig.stage.dScaleErr = 0.01;   // 当量差 1%
    std::atomic_bool bAbort{false};
    PrecisionRunner runner(rig.hooks(), PrecisionThresholds());
    PrecisionResult r = runner.run(PrecisionStep::StepLinearity, asmTarget(), PrecisionParams(), bAbort);
    INFO(r.strDetail.toStdString());
    CHECK(r.eStatus == PrecisionStatus::Pass);
    CHECK(r.dValue == doctest::Approx(1.0).epsilon(0.01));   // 线性误差 1%
    CHECK(r.strUnit == QStringLiteral("%"));
    REQUIRE(rig.stage.vecMoves.size() >= 2);
    CHECK(rig.stage.vecMoves[0][0] == doctest::Approx(-0.02));   // 先往负方向退一步（从去程方向逼近起点）
    CHECK(endsAtStart(rig.stage));
    // 间隙 2 µm：死区超 1 µm
    AsmRig rig2;
    rig2.stage.dBacklashMm = 0.002;
    PrecisionRunner runner2(rig2.hooks(), PrecisionThresholds());
    r = runner2.run(PrecisionStep::StepLinearity, asmTarget(), PrecisionParams(), bAbort);
    INFO(r.strDetail.toStdString());
    CHECK(r.eStatus == PrecisionStatus::Fail);
    // 20261012 ZJH 评审 A-M4：只有死区超差 → 主测值报死区（µm），表格的测值 / 阈值 / 结论对得上
    CHECK(r.dValue == doctest::Approx(2.0).epsilon(0.01));
    CHECK(r.strUnit == QStringLiteral("µm"));
    CHECK(r.dLimit == doctest::Approx(1.0));
    CHECK(r.strDetail.contains(QStringLiteral("2.0")));     // 说明里写出死区约 2.0 µm
    bool bHasDead = false;
    for (const QString& s : r.lstData) if (s.contains(QStringLiteral("2.0"))) bHasDead = true;
    CHECK(bHasDead);
    // 只有 Y 轴有间隙：Y 轴也真走、真算了
    AsmRig rig3;
    rig3.stage.dBacklashYMm = 0.002;
    PrecisionRunner runner3(rig3.hooks(), PrecisionThresholds());
    r = runner3.run(PrecisionStep::StepLinearity, asmTarget(), PrecisionParams(), bAbort);
    INFO(r.strDetail.toStdString());
    CHECK(r.eStatus == PrecisionStatus::Fail);
    CHECK(r.strDetail.contains(QStringLiteral("Y 2.00")));
}

TEST_CASE("Q6-T6 motion steps: borrow refused -> no move; mid-way failure / abort still returns to start and gives back") {
    std::atomic_bool bAbort{false};
    {
        AsmRig rig;
        rig.bBorrowFails = true;
        PrecisionRunner runner(rig.hooks(), PrecisionThresholds());
        PrecisionResult r = runner.run(PrecisionStep::StepLinearity, asmTarget(), PrecisionParams(), bAbort);
        CHECK(r.eStatus == PrecisionStatus::Error);
        CHECK(r.strDetail.contains(QStringLiteral("busy: auto-run")));
        CHECK(rig.stage.nMoves == 0);
        CHECK(rig.nGiveBack == 0);
    }
    {
        AsmRig rig;
        rig.stage.nFailMoveAt = 2;   // 第 3 次走位失败
        PrecisionRunner runner(rig.hooks(), PrecisionThresholds());
        PrecisionResult r = runner.run(PrecisionStep::StepLinearity, asmTarget(), PrecisionParams(), bAbort);
        CHECK(r.eStatus == PrecisionStatus::Error);
        CHECK(r.strDetail.contains(QStringLiteral("move 2 failed")));
        CHECK(endsAtStart(rig.stage));   // 仍回起点
        CHECK(rig.nGiveBack == 1);
    }
    {
        AsmRig rig;
        std::atomic_bool bStop{false};
        rig.stage.pAbort = &bStop;
        rig.stage.nAbortAfterMoves = 4;   // 走了 4 次之后置中止
        PrecisionRunner runner(rig.hooks(), PrecisionThresholds());
        PrecisionResult r = runner.run(PrecisionStep::StepLinearity, asmTarget(), PrecisionParams(), bStop);
        CHECK(r.eStatus == PrecisionStatus::Error);
        CHECK(r.strDetail.contains(QStringLiteral("中止")));
        CHECK(rig.stage.nMoves <= 6);    // 中止后最多再走一次回起点
        CHECK(endsAtStart(rig.stage));
        CHECK(rig.nGiveBack == 1);
    }
}

TEST_CASE("Q6-T6 not applicable touches no hook; missing hooks are named") {
    std::atomic_bool bAbort{false};
    AsmRig rig;
    PrecisionHooks h = rig.hooks();
    h.fnContext = [](const PrecisionTarget&) {
        PrecisionContext c; c.eKind = PrecisionStationKind::Assembly; c.bHasMotion = false; c.bHasCalib = true; return c;
    };
    PrecisionRunner runner(h, PrecisionThresholds());
    PrecisionResult r = runner.run(PrecisionStep::MotionSettle, asmTarget(), PrecisionParams(), bAbort);
    CHECK(r.eStatus == PrecisionStatus::NotApplicable);
    CHECK_FALSE(r.strDetail.isEmpty());
    CHECK(rig.nBorrow == 0);
    CHECK(rig.stage.nMoves == 0);
    // 缺拍 Mark 的钩子：说缺什么
    PrecisionHooks h2 = rig.hooks();
    h2.fnSnapMark = nullptr;
    PrecisionRunner runner2(h2, PrecisionThresholds());
    r = runner2.run(PrecisionStep::StaticRepeat, asmTarget(), PrecisionParams(), bAbort);
    CHECK(r.eStatus == PrecisionStatus::Error);
    CHECK(r.strDetail.contains(QStringLiteral("fnSnapMark")));
    // 位置没标定：走位步说清楚，照样回起点、还中枢
    AsmRig rigNoCalib;
    rigNoCalib.stage.bNoCalib = true;
    PrecisionRunner runner3(rigNoCalib.hooks(), PrecisionThresholds());
    r = runner3.run(PrecisionStep::MotionSettle, asmTarget(), PrecisionParams(), bAbort);
    CHECK(r.eStatus == PrecisionStatus::Error);
    CHECK(r.strDetail.contains(QStringLiteral("没有标定")));
    CHECK(endsAtStart(rigNoCalib.stage));
    CHECK(rigNoCalib.nGiveBack == 1);
    // 第 9 步：作业不测，留给手工录入
    r = runner2.run(PrecisionStep::Placement, asmTarget(), PrecisionParams(), bAbort);
    CHECK(r.eStatus == PrecisionStatus::Manual);
}

TEST_CASE("Q6-T6 step 2 repeatability: assembly via Mark pixels, inspection via feature node; abort between shots") {
    std::atomic_bool bAbort{false};
    {
        AsmRig rig;
        rig.stage.dNoiseMm = 0.0001;   // ±0.01 px → 3σ ≈ 0.02 px
        PrecisionRunner runner(rig.hooks(), PrecisionThresholds());
        PrecisionResult r = runner.run(PrecisionStep::StaticRepeat, asmTarget(), PrecisionParams(), bAbort);
        INFO(r.strDetail.toStdString());
        CHECK(r.eStatus == PrecisionStatus::Pass);
        CHECK(r.dValue > 0.005);
        CHECK(r.dValue < 0.05);
        CHECK(r.strUnit == QStringLiteral("px"));
        CHECK(rig.stage.nShots == 50);
        CHECK(rig.nBorrow == 1);   // 装配对象上要拍照的步也借中枢（裁定 Q6-R10），借一次、还一次
        CHECK(rig.nGiveBack == 1);
        CHECK(rig.stage.nMoves == 0);   // 不走位
    }
    {
        AsmRig rig;
        rig.bBorrowFails = true;   // 借不到：一张都不拍
        PrecisionRunner runner(rig.hooks(), PrecisionThresholds());
        PrecisionResult r = runner.run(PrecisionStep::StaticRepeat, asmTarget(), PrecisionParams(), bAbort);
        CHECK(r.eStatus == PrecisionStatus::Error);
        CHECK(r.strDetail.contains(QStringLiteral("busy: auto-run")));
        CHECK(rig.stage.nShots == 0);
        CHECK(rig.nGiveBack == 0);
    }
    {
        AsmRig rig;
        rig.stage.dNoiseMm = 0.0003;   // 3σ ≈ 0.064 px
        PrecisionRunner runner(rig.hooks(), PrecisionThresholds());
        PrecisionResult r = runner.run(PrecisionStep::StaticRepeat, asmTarget(), PrecisionParams(), bAbort);
        CHECK(r.eStatus == PrecisionStatus::Fail);
    }
    // 检测工位：按选的特征节点取 x / y；第 5 次之后置中止
    PrecisionHooks h;
    int nRuns = 0;
    std::atomic_bool bStop{false};
    QStringList lstAsked;
    h.fnDiagRun = [&](const QString& strSt, const QStringList& lstNodes, QVariantMap* pScalars, QString*) {
        CHECK(strSt == QStringLiteral("Insp1"));
        lstAsked = lstNodes;
        const int k = nRuns++;
        pScalars->insert(QStringLiteral("Mark.x"), 50.0 + 0.003 * std::sin(k * 1.3));
        pScalars->insert(QStringLiteral("Mark.y"), 60.0 + 0.003 * std::cos(k * 0.7));
        if (nRuns == 5) bStop.store(true);
        return true;
    };
    PrecisionParams p; p.strFeatureNode = QStringLiteral("Mark");
    PrecisionRunner runner(h, PrecisionThresholds());
    PrecisionResult r = runner.run(PrecisionStep::StaticRepeat, inspTarget(), p, bStop);
    CHECK(r.eStatus == PrecisionStatus::Error);
    CHECK(r.strDetail.contains(QStringLiteral("中止")));
    CHECK(nRuns == 5);
    CHECK(lstAsked == QStringList{QStringLiteral("Mark")});
    bStop.store(false); nRuns = 0;
    h.fnDiagRun = [&](const QString&, const QStringList&, QVariantMap* pScalars, QString*) {
        const int k = nRuns++;
        pScalars->insert(QStringLiteral("Mark.x"), 50.0 + 0.003 * std::sin(k * 1.3));
        pScalars->insert(QStringLiteral("Mark.y"), 60.0 + 0.003 * std::cos(k * 0.7));
        return true;
    };
    PrecisionRunner runner2(h, PrecisionThresholds());
    r = runner2.run(PrecisionStep::StaticRepeat, inspTarget(), p, bStop);
    CHECK(r.eStatus == PrecisionStatus::Pass);
    CHECK(nRuns == 50);
    // 只有 y 方向抖（±0.03 px → 3σ ≈ 0.064）：两个方向都要算
    nRuns = 0;
    h.fnDiagRun = [&](const QString&, const QStringList&, QVariantMap* pScalars, QString*) {
        const int k = nRuns++;
        pScalars->insert(QStringLiteral("Mark.x"), 50.0);
        pScalars->insert(QStringLiteral("Mark.y"), 60.0 + 0.03 * std::cos(k * 0.7));
        return true;
    };
    PrecisionRunner runner3(h, PrecisionThresholds());
    r = runner3.run(PrecisionStep::StaticRepeat, inspTarget(), p, bStop);
    CHECK(r.eStatus == PrecisionStatus::Fail);
    // 没选特征节点
    r = runner2.run(PrecisionStep::StaticRepeat, inspTarget(), PrecisionParams(), bStop);
    CHECK(r.eStatus == PrecisionStatus::Error);
    CHECK(r.strDetail.contains(QStringLiteral("特征节点")));
}

TEST_CASE("Q6-T6 step 3 feature fit: max of rms / stdDev keys; none -> not applicable") {
    std::atomic_bool bAbort{false};
    PrecisionHooks h;
    QStringList lstAsked;
    h.fnResidualKeys = [](const QString&) {
        return QStringList{QStringLiteral("Line.rms"), QStringLiteral("Circle.rms"), QStringLiteral("Calipers.stdDev")};
    };
    double dCircle = 0.12;
    h.fnDiagRun = [&](const QString&, const QStringList& lstNodes, QVariantMap* pScalars, QString*) {
        lstAsked = lstNodes;
        pScalars->insert(QStringLiteral("Line.rms"), 0.03);
        pScalars->insert(QStringLiteral("Circle.rms"), dCircle);
        pScalars->insert(QStringLiteral("Calipers.stdDev"), 0.05);
        return true;
    };
    PrecisionRunner runner(h, PrecisionThresholds());
    PrecisionResult r = runner.run(PrecisionStep::FeatureFit, inspTarget(), PrecisionParams(), bAbort);
    CHECK(r.eStatus == PrecisionStatus::Fail);
    CHECK(r.dValue == doctest::Approx(0.12));
    CHECK(r.strDetail.contains(QStringLiteral("Circle.rms")));
    CHECK(lstAsked.size() == 3);
    dCircle = std::numeric_limits<double>::quiet_NaN();   // 这一帧没拟合出来：跳过、其余照算
    r = runner.run(PrecisionStep::FeatureFit, inspTarget(), PrecisionParams(), bAbort);
    CHECK(r.eStatus == PrecisionStatus::Pass);
    CHECK(r.dValue == doctest::Approx(0.05));
    h.fnResidualKeys = [](const QString&) { return QStringList(); };
    PrecisionRunner runner2(h, PrecisionThresholds());
    r = runner2.run(PrecisionStep::FeatureFit, inspTarget(), PrecisionParams(), bAbort);
    CHECK(r.eStatus == PrecisionStatus::NotApplicable);
}

TEST_CASE("Q6-T6 step 1 ODS against golden; step 6 calib residual; step 9 manual") {
    std::atomic_bool bAbort{false};
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const HalconCpp::HImage hoGold = edgyImage();
    GoldenRecord rec;
    QString strErr;
    REQUIRE(measureGolden(hoGold, rec.roi, &rec.metrics, &strErr));
    HalconCpp::HImage hoNow = hoGold;
    PrecisionHooks h;
    QString strGoldenDir;   // 先没有金样
    h.fnGoldenDir = [&](const QString&) { return strGoldenDir; };
    h.fnGrab = [&](const QString&, HalconCpp::HImage* p, QString*) { *p = hoNow; return true; };
    PrecisionRunner runner(h, PrecisionThresholds());
    PrecisionResult r = runner.run(PrecisionStep::Ods, inspTarget(), PrecisionParams(), bAbort);
    CHECK(r.eStatus == PrecisionStatus::Error);
    strGoldenDir = dir.path();
    r = runner.run(PrecisionStep::Ods, inspTarget(), PrecisionParams(), bAbort);
    CHECK(r.eStatus == PrecisionStatus::Error);
    CHECK(r.strDetail.contains(QStringLiteral("金样")));
    REQUIRE(saveGolden(dir.path(), rec, hoGold, &strErr));
    r = runner.run(PrecisionStep::Ods, inspTarget(), PrecisionParams(), bAbort);
    CHECK(r.eStatus == PrecisionStatus::Pass);
    CHECK(r.dValue == doctest::Approx(0.0).scale(1.0));
    CHECK(r.strUnit == QStringLiteral("%"));
    hoNow = hoGold.MeanImage(7, 7);   // 散焦
    r = runner.run(PrecisionStep::Ods, inspTarget(), PrecisionParams(), bAbort);
    CHECK(r.eStatus == PrecisionStatus::Fail);
    CHECK(r.dValue > 2.0);
    CHECK_FALSE(r.lstData.isEmpty());

    // 第 6 步
    PrecisionCalibResidual res;
    res.dMaxUm = 8.0; res.nPoints = 9; res.strSource = QStringLiteral("nine-point");
    bool bHasCalib = true;
    h.fnCalibResidual = [&](const PrecisionTarget&, PrecisionCalibResidual* p, QString* pErr) {
        if (!bHasCalib) { *pErr = QStringLiteral("no calib yet"); return false; }
        *p = res; return true;
    };
    PrecisionRunner runner6(h, PrecisionThresholds());
    r = runner6.run(PrecisionStep::HandEye, asmTarget(), PrecisionParams(), bAbort);
    CHECK(r.eStatus == PrecisionStatus::Pass);
    CHECK(r.dValue == doctest::Approx(8.0));
    CHECK(r.strUnit == QStringLiteral("µm"));
    res.dMaxUm = 12.0;
    r = runner6.run(PrecisionStep::HandEye, asmTarget(), PrecisionParams(), bAbort);
    CHECK(r.eStatus == PrecisionStatus::Fail);
    bHasCalib = false;
    r = runner6.run(PrecisionStep::HandEye, asmTarget(), PrecisionParams(), bAbort);
    CHECK(r.eStatus == PrecisionStatus::Error);
    CHECK(r.strDetail.contains(QStringLiteral("no calib yet")));

    // 第 9 步手工录入
    r = precisionManualResult(asmTarget(), 6.0, QStringLiteral("dial gauge"), PrecisionThresholds());
    CHECK(r.eStatus == PrecisionStatus::Pass);
    CHECK(r.eStep == PrecisionStep::Placement);
    CHECK(r.strDetail.contains(QStringLiteral("dial gauge")));
    r = precisionManualResult(asmTarget(), 9.0, QString(), PrecisionThresholds());
    CHECK(r.eStatus == PrecisionStatus::Fail);
}

TEST_CASE("Q6-T6 step 5 intrinsics: plate calib + one plate image; descr guessed from the recorded file name") {
    // 板描述文件的猜法
    CalibPlateData plate;
    plate.strPlateDescr = QStringLiteral("caltab_100mm.descr");
    CHECK(guessPlateDescr(plate) == QStringLiteral("${APPDIR}/calib/caltab_100mm.descr"));   // 20261108 ZJH T3：内置的 22 个走软件自带的 calib/（不靠 HALCON 安装目录）
    plate.strPlateDescr = QStringLiteral("my_own_plate.descr");
    CHECK(guessPlateDescr(plate) == QStringLiteral("${HALCONROOT}/calib/my_own_plate.descr"));   // 20261108 ZJH 不是内置名：老规矩
    plate.strPlateDescr = QStringLiteral("DataMatrix coded board 2 mm");
    CHECK(guessPlateDescr(plate).isEmpty());

    // 用 HALCON 自带图：多项式型号前 12 张标定，第 15 张当新拍的板图
    QVector<HalconCpp::HImage> vecImages;
    const QString strDir = quartz::abi::expandEnv(QStringLiteral("${HALCONEXAMPLES}/images/calib"));
    for (int i = 1; i <= 15; ++i) {
        const QString strPath = strDir + QStringLiteral("/calib_distorted_%1.png").arg(i, 2, 10, QLatin1Char('0'));
        REQUIRE_MESSAGE(QFileInfo::exists(strPath), strPath.toStdString());
        HalconCpp::HImage img; img.ReadImage(strPath.toUtf8().constData());
        vecImages.push_back(img);
    }
    quartz::vision::CalibPlateInput in;
    in.strPlateDescr = QStringLiteral("${HALCONROOT}/calib/caltab_100mm.descr");
    in.vecImages = vecImages.mid(0, 12);
    in.setup.strCameraType = QStringLiteral("area_scan_polynomial");
    in.setup.dFocusMm = 5.0; in.setup.dPixelSizeUm = 9.3;
    quartz::vision::CalibTable calib;
    const quartz::vision::CalibSolveReport rep = quartz::vision::CalibSolver::solvePlate(in, &calib);
    REQUIRE_MESSAGE(rep.bOk, rep.strError.toStdString());
    CalibPlateData good = calib.plate();
    PrecisionHooks h;
    h.fnPlateCalib = [&](const QString&, CalibPlateData* p, QString*) { *p = good; return true; };
    h.fnGrab = [&](const QString&, HalconCpp::HImage* p, QString*) { *p = vecImages[14]; return true; };
    std::atomic_bool bAbort{false};
    PrecisionRunner runner(h, PrecisionThresholds());
    PrecisionResult r = runner.run(PrecisionStep::Intrinsics, inspTarget(), PrecisionParams(), bAbort);   // 板描述按记下的文件名猜
    INFO(r.strDetail.toStdString());
    CHECK(r.eStatus == PrecisionStatus::Pass);
    CHECK(r.dValue < 0.05);
    CHECK(r.strUnit == QStringLiteral("px"));
    for (int i = 1; i <= 5; ++i) good.vecCamPar[i] = 0.0;   // 畸变清零 → 0.15 px 超 0.08
    r = runner.run(PrecisionStep::Intrinsics, inspTarget(), PrecisionParams(), bAbort);
    CHECK(r.eStatus == PrecisionStatus::Fail);
    // 编码棋盘格记的是描述：要现场选板描述文件
    good.strPlateDescr = QStringLiteral("DataMatrix coded board 2 mm");
    r = runner.run(PrecisionStep::Intrinsics, inspTarget(), PrecisionParams(), bAbort);
    CHECK(r.eStatus == PrecisionStatus::Error);
    CHECK(r.strDetail.contains(QStringLiteral("板描述文件")));
}

TEST_CASE("Q6-T6 job thread: results come back on the UI thread in order; abort marks the rest not run") {
    PrecisionHooks h;
    h.fnCalibResidual = [](const PrecisionTarget& t, PrecisionCalibResidual* p, QString*) {
        p->dMaxUm = t.strLabel == QStringLiteral("B") ? 20.0 : 5.0; return true;
    };
    QVector<PrecisionTask> vecTasks;
    for (const char* sz : {"A", "B", "C"}) {
        PrecisionTask task; task.eStep = PrecisionStep::HandEye;
        task.target.strStation = QString::fromLatin1(sz); task.target.strLabel = QString::fromLatin1(sz);
        vecTasks.push_back(task);
    }
    PrecisionCheckJob job;
    QVector<int> vecProgress, vecIndex;
    QVector<PrecisionStatus> vecStatus;
    int nDone = 0;
    bool bAborted = true;
    QString strErr;
    REQUIRE(job.start(h, PrecisionThresholds(), vecTasks,
                      [&](int i, const PrecisionResult& r) { vecIndex.push_back(i); vecStatus.push_back(r.eStatus); },
                      [&](int i) { vecProgress.push_back(i); },
                      [&](bool b) { ++nDone; bAborted = b; }, &strErr));
    CHECK(job.busy());
    CHECK_FALSE(job.start(h, PrecisionThresholds(), vecTasks, nullptr, nullptr, nullptr, &strErr));   // 在跑：拒
    CHECK_FALSE(strErr.isEmpty());
    QElapsedTimer t; t.start();
    while (nDone == 0 && t.elapsed() < 10000) QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    REQUIRE(nDone == 1);
    CHECK_FALSE(bAborted);
    CHECK(vecIndex == QVector<int>{0, 1, 2});
    CHECK(vecProgress == QVector<int>{0, 1, 2});
    REQUIRE(vecStatus.size() == 3);
    CHECK(vecStatus[0] == PrecisionStatus::Pass);
    CHECK(vecStatus[1] == PrecisionStatus::Fail);
    CHECK_FALSE(job.busy());

    // 中止：第一条一开始就中止，后面两条记「没测（已中止）」
    std::atomic_bool bGate{false};
    h.fnCalibResidual = [&](const PrecisionTarget&, PrecisionCalibResidual* p, QString*) {
        QElapsedTimer w; w.start();
        while (!bGate.load() && w.elapsed() < 5000) std::this_thread::sleep_for(std::chrono::milliseconds(5));
        p->dMaxUm = 1.0; return true;
    };
    vecIndex.clear(); vecStatus.clear(); vecProgress.clear(); nDone = 0;
    REQUIRE(job.start(h, PrecisionThresholds(), vecTasks,
                      [&](int i, const PrecisionResult& r) { vecIndex.push_back(i); vecStatus.push_back(r.eStatus); },
                      [&](int i) { vecProgress.push_back(i); if (i == 0) { job.abort(); bGate.store(true); } },
                      [&](bool b) { ++nDone; bAborted = b; }, &strErr));
    t.restart();
    while (nDone == 0 && t.elapsed() < 10000) QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    REQUIRE(nDone == 1);
    CHECK(bAborted);
    REQUIRE(vecStatus.size() == 3);
    CHECK(vecStatus[1] == PrecisionStatus::NotRun);
    CHECK(vecStatus[2] == PrecisionStatus::NotRun);
}

// 20261012 ZJH Q6-T7 页面控制器（不起界面）：阈值与参数按工位存 <资产目录>/precision.json、切工位重读、新控制器读回；
// 手工录入进结果、导出 Markdown + CSV 两份并记审计；没结果时不导出、说原因
TEST_CASE("Q6-T7 page controller: per-station thresholds and params persist, manual entry, export and audit") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    QStringList lstAudit;
    PrecisionPageHooks h;
    h.fnStations = [] {
        QVector<PrecisionStationEntry> vec;
        for (const char* sz : {"A", "B"}) {
            PrecisionStationEntry e;
            e.strName = QString::fromLatin1(sz);
            PrecisionTarget t;
            t.strStation = e.strName;
            t.strLabel = e.strName;
            e.vecTargets << t;
            vec << e;
        }
        return vec;
    };
    h.fnAssetsDir = [&dir](const QString& s) { return dir.path() + QStringLiteral("/assets/") + s; };
    h.fnReportsDir = [&dir] { return dir.path() + QStringLiteral("/reports"); };
    h.fnOperator = [] { return QStringLiteral("tester"); };
    h.fnAudit = [&lstAudit](const QString& strWhat, const QString&, const QString&) { lstAudit << strWhat; };
    int nPrepared = 0;   // 开跑前拍快照的次数（组合根的运行器 / 中枢指针只在界面线程查）
    h.fnBeforeRun = [&nPrepared] { ++nPrepared; };
    h.job.fnCalibResidual = [](const PrecisionTarget&, PrecisionCalibResidual* p, QString*) { p->dMaxUm = 4.0; return true; };
    PrecisionPageController ctl;
    ctl.setHooks(h);
    ctl.refreshStations();
    REQUIRE(ctl.currentStation() == QStringLiteral("A"));
    QString strErr;
    PrecisionThresholds t = ctl.thresholds();
    t.dFitRmsPx = 0.2;
    REQUIRE_MESSAGE(ctl.setThresholds(t, &strErr), strErr.toStdString());
    {   // 只改了阈值：新控制器就能从盘上读回（不能靠后面改参数那次顺带存——变异实测会被掩盖）
        PrecisionPageController ctlProbe;
        ctlProbe.setHooks(h);
        ctlProbe.refreshStations();
        CHECK(ctlProbe.thresholds().dFitRmsPx == doctest::Approx(0.2));
    }
    PrecisionParams p = ctl.params();
    p.nRepeat = 20;
    p.strFeatureNode = QStringLiteral("Mark");
    p.dHandEyeStepMm = 1.5;   // 20261012 ZJH Q9b-T5 第 6 步的两个参数
    p.nHandEyeShots = 4;
    REQUIRE_MESSAGE(ctl.setParams(p, &strErr), strErr.toStdString());
    CHECK(QFileInfo::exists(dir.path() + QStringLiteral("/assets/A/precision.json")));
    // 切到 B：B 没存过 → 缺省；切回 A → 读回
    REQUIRE(ctl.selectStation(QStringLiteral("B")));
    CHECK(ctl.thresholds().dFitRmsPx == doctest::Approx(0.1));
    CHECK(ctl.params().nRepeat == 50);
    REQUIRE(ctl.selectStation(QStringLiteral("A")));
    CHECK(ctl.thresholds().dFitRmsPx == doctest::Approx(0.2));
    CHECK(ctl.params().nRepeat == 20);
    CHECK(ctl.params().strFeatureNode == QStringLiteral("Mark"));
    // 新的控制器读同一个文件
    PrecisionPageController ctl2;
    ctl2.setHooks(h);
    ctl2.refreshStations();
    CHECK(ctl2.thresholds().dFitRmsPx == doctest::Approx(0.2));
    CHECK(ctl2.params().nRepeat == 20);
    CHECK(ctl2.params().dHandEyeStepMm == doctest::Approx(1.5));   // 20261012 ZJH Q9b-T5
    CHECK(ctl2.params().nHandEyeShots == 4);
    // 手工录入 → 结果；导出两份；审计
    ctl.enterManual(6.0, QStringLiteral("dial gauge"));
    const PrecisionResult* pR = ctl.resultOf(PrecisionStep::Placement);
    REQUIRE(pR != nullptr);
    CHECK(pR->eStatus == PrecisionStatus::Pass);
    QStringList lstFiles;
    REQUIRE_MESSAGE(ctl.exportReport(ctl.defaultReportDir(), &lstFiles, &strErr), strErr.toStdString());
    REQUIRE(lstFiles.size() == 2);
    QFile fMd(lstFiles.at(0));
    REQUIRE(fMd.open(QIODevice::ReadOnly));
    const QString strMd = QString::fromUtf8(fMd.readAll());
    CHECK(strMd.contains(QStringLiteral("dial gauge")));
    CHECK(strMd.contains(QStringLiteral("tester")));
    CHECK(lstAudit.contains(QStringLiteral("精度体检/改阈值")));
    CHECK(lstAudit.contains(QStringLiteral("精度体检/手工录入")));
    CHECK(lstAudit.contains(QStringLiteral("精度体检/导出报告")));
    // 跑一步：开跑前拍了一次快照，结果回到结果表
    REQUIRE_MESSAGE(ctl.runStep(PrecisionStep::HandEye, &strErr), strErr.toStdString());
    QElapsedTimer tw;
    tw.start();
    while (ctl.busy() && tw.elapsed() < 10000) QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    CHECK_FALSE(ctl.busy());
    CHECK(nPrepared == 1);
    REQUIRE(ctl.resultOf(PrecisionStep::HandEye) != nullptr);
    CHECK(ctl.resultOf(PrecisionStep::HandEye)->eStatus == PrecisionStatus::Pass);
    // B 一步都没测：不导出
    REQUIRE(ctl.selectStation(QStringLiteral("B")));
    CHECK_FALSE(ctl.exportReport(ctl.defaultReportDir(), &lstFiles, &strErr));
    CHECK(strErr.contains(QStringLiteral("还没测过")));
}

// 20261012 ZJH Q6 评审 A-I1：钩子抛异常——记成「没测成」、说明里有异常原文；走位步照样回起点、还中枢；作业线程里抛的也兜住、完成回调照来
TEST_CASE("Q6R-A exceptions: hook throws -> error, stage back at start, hub returned; job thread survives") {
    std::atomic_bool bAbort{false};
    AsmRig rig;
    PrecisionHooks h = rig.hooks();
    int nShot = 0;
    auto fnSnap = h.fnSnapMark;
    h.fnSnapMark = [&nShot, fnSnap](const PrecisionTarget& t, PrecisionMarkShot* p, QString* pErr) {
        if (++nShot == 4) throw std::runtime_error("simulated HALCON out of memory");   // 第 4 张（起点拍 3 张取平均，转过 +θ 之后第一张）抛
        return fnSnap(t, p, pErr);
    };
    PrecisionRunner runner(h, PrecisionThresholds());
    const PrecisionResult r = runner.run(PrecisionStep::RotationCenter, asmTarget(), PrecisionParams(), bAbort);
    INFO(r.strDetail.toStdString());
    CHECK(r.eStatus == PrecisionStatus::Error);
    CHECK(r.strDetail.contains(QStringLiteral("simulated HALCON out of memory")));
    CHECK(endsAtStart(rig.stage));
    CHECK(rig.nGiveBack == 1);
    // 作业线程里抛：结果记没测成，完成回调照来，进程不退
    PrecisionHooks h2;
    h2.fnCalibResidual = [](const PrecisionTarget&, PrecisionCalibResidual*, QString*) -> bool { throw std::runtime_error("boom"); };
    PrecisionTask task;
    task.eStep = PrecisionStep::HandEye;
    task.target = inspTarget();
    PrecisionCheckJob job;
    PrecisionStatus eGot = PrecisionStatus::NotRun;
    QString strGot;
    bool bDone = false;
    QString strErr;
    REQUIRE(job.start(h2, PrecisionThresholds(), {task}, [&](int, const PrecisionResult& rr) { eGot = rr.eStatus; strGot = rr.strDetail; }, nullptr,
                      [&](bool) { bDone = true; }, &strErr));
    QElapsedTimer t;
    t.start();
    while (!bDone && t.elapsed() < 5000) QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    REQUIRE(bDone);
    CHECK(eGot == PrecisionStatus::Error);
    CHECK(strGot.contains(QStringLiteral("boom")));
}

// 20261012 ZJH Q6 评审 A-M11：回起点那一下失败——没测成、说明里点明平台停在半路；中枢照样还
TEST_CASE("Q6R-A return-to-start failure is reported and the hub is still given back") {
    std::atomic_bool bAbort{false};
    AsmRig rig;
    rig.stage.nFailMoveAt = 2;   // 第 4 步：0 走开、1 走回、2 回起点（失败）
    PrecisionRunner runner(rig.hooks(), PrecisionThresholds());
    const PrecisionResult r = runner.run(PrecisionStep::MotionSettle, asmTarget(), PrecisionParams(), bAbort);
    INFO(r.strDetail.toStdString());
    CHECK(r.eStatus == PrecisionStatus::Error);
    CHECK(r.strDetail.contains(QStringLiteral("回起始轴位")));
    CHECK(rig.nGiveBack == 1);
}

// 20261012 ZJH Q6 评审 A-M11：装配对象上第 1 / 3 步也借中枢（Q6-R10），借一次还一次；借不到不拍
TEST_CASE("Q6R-A assembly camera steps 1 and 3 borrow the hub") {
    std::atomic_bool bAbort{false};
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const HalconCpp::HImage hoGold = edgyImage();
    GoldenRecord rec;
    QString strErr;
    REQUIRE(measureGolden(hoGold, rec.roi, &rec.metrics, &strErr));
    REQUIRE(saveGolden(dir.path(), rec, hoGold, &strErr));
    for (PrecisionStep e : {PrecisionStep::Ods, PrecisionStep::FeatureFit}) {
        AsmRig rig;
        PrecisionHooks h = rig.hooks();
        int nGrab = 0;
        h.fnGoldenDir = [&dir](const QString&) { return dir.path(); };
        h.fnGrab = [&nGrab, hoGold](const QString&, HalconCpp::HImage* p, QString*) { ++nGrab; *p = hoGold; return true; };
        h.fnResidualKeys = [](const QString&) { return QStringList{QStringLiteral("Line.rms")}; };
        // 20261012 ZJH 评审 A-I3：装配对象的第 3 步必须走位置端口（fnSnapDiagRun）；走直接诊断运行就报错
        h.fnDiagRun = [](const QString&, const QStringList&, QVariantMap*, QString* pErr) {
            *pErr = QStringLiteral("assembly targets must snap through the position port");
            return false;
        };
        h.fnSnapDiagRun = [&nGrab](const PrecisionTarget&, const QStringList&, QVariantMap* p, QString*) {
            ++nGrab;
            p->insert(QStringLiteral("Line.rms"), 0.02);
            return true;
        };
        PrecisionRunner runner(h, PrecisionThresholds());
        const PrecisionResult r = runner.run(e, asmTarget(), PrecisionParams(), bAbort);
        INFO(static_cast<int>(e) << " " << r.strDetail.toStdString());
        CHECK(r.eStatus == PrecisionStatus::Pass);
        CHECK(rig.nBorrow == 1);
        CHECK(rig.nGiveBack == 1);
        CHECK(nGrab == 1);
        AsmRig rigBusy;
        rigBusy.bBorrowFails = true;
        PrecisionHooks h2 = rigBusy.hooks();
        h2.fnGoldenDir = h.fnGoldenDir;
        h2.fnGrab = h.fnGrab;
        h2.fnResidualKeys = h.fnResidualKeys;
        h2.fnDiagRun = h.fnDiagRun;
        h2.fnSnapDiagRun = h.fnSnapDiagRun;
        nGrab = 0;
        PrecisionRunner runner2(h2, PrecisionThresholds());
        const PrecisionResult r2 = runner2.run(e, asmTarget(), PrecisionParams(), bAbort);
        CHECK(r2.eStatus == PrecisionStatus::Error);
        CHECK(nGrab == 0);   // 借不到：一张都不拍
        CHECK(rigBusy.nGiveBack == 0);
    }
}

// 20261012 ZJH Q6 评审 A-M4：第 1 步只有灰度衰减超差（整体暗 5 DN、梯度不变）——主测值报灰度（DN），不是梯度峰值
TEST_CASE("Q6R-A step 1 reports gray drop when only the gray criterion fails") {
    std::atomic_bool bAbort{false};
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const HalconCpp::HImage hoGold = edgyImage();
    GoldenRecord rec;
    QString strErr;
    REQUIRE(measureGolden(hoGold, rec.roi, &rec.metrics, &strErr));
    REQUIRE(saveGolden(dir.path(), rec, hoGold, &strErr));
    const HalconCpp::HImage hoDark = hoGold.ScaleImage(1.0, -5.0);   // 整体暗 5 DN（底 40 → 35，块 200 → 195）
    PrecisionHooks h;
    h.fnGoldenDir = [&dir](const QString&) { return dir.path(); };
    h.fnGrab = [hoDark](const QString&, HalconCpp::HImage* p, QString*) { *p = hoDark; return true; };
    PrecisionRunner runner(h, PrecisionThresholds());
    const PrecisionResult r = runner.run(PrecisionStep::Ods, inspTarget(), PrecisionParams(), bAbort);
    INFO(r.strDetail.toStdString());
    CHECK(r.eStatus == PrecisionStatus::Fail);
    CHECK(r.strUnit == QStringLiteral("DN"));
    CHECK(r.dValue == doctest::Approx(5.0).epsilon(0.1));
    CHECK(r.dLimit == doctest::Approx(3.0));
    // 图幅变了：没测成，不是超差
    const HalconCpp::HImage hoSmall = hoGold.CropPart(0, 0, 100, 100);
    h.fnGrab = [hoSmall](const QString&, HalconCpp::HImage* p, QString*) { *p = hoSmall; return true; };
    PrecisionRunner runner2(h, PrecisionThresholds());
    const PrecisionResult r2 = runner2.run(PrecisionStep::Ods, inspTarget(), PrecisionParams(), bAbort);
    CHECK(r2.eStatus == PrecisionStatus::Error);
    CHECK(r2.strDetail.contains(QStringLiteral("图幅")));
}

// 20261012 ZJH Q6 评审 A-I1：拍照步（装配对象借了中枢）里钩子抛异常——run() 自己兜住记「没测成」、中枢照还；
// 不靠作业线程外层那一道（变异「run 只兜 bad_alloc」首轮被外层兜底盖住、存活）
TEST_CASE("Q6R-A exceptions in camera steps: run() itself catches and gives the hub back") {
    std::atomic_bool bAbort{false};
    AsmRig rig;
    PrecisionHooks h = rig.hooks();
    h.fnSnapMark = [](const PrecisionTarget&, PrecisionMarkShot*, QString*) -> bool { throw std::runtime_error("snap exploded"); };
    PrecisionRunner runner(h, PrecisionThresholds());
    const PrecisionResult r = runner.run(PrecisionStep::StaticRepeat, asmTarget(), PrecisionParams(), bAbort);
    INFO(r.strDetail.toStdString());
    CHECK(r.eStatus == PrecisionStatus::Error);
    CHECK(r.strDetail.contains(QStringLiteral("snap exploded")));
    CHECK(rig.nBorrow == 1);
    CHECK(rig.nGiveBack == 1);
    // 检测工位、不借中枢的步里抛：同样兜住
    PrecisionHooks h2;
    h2.fnCalibResidual = [](const PrecisionTarget&, PrecisionCalibResidual*, QString*) -> bool { throw std::runtime_error("calib exploded"); };
    PrecisionRunner runner2(h2, PrecisionThresholds());
    const PrecisionResult r2 = runner2.run(PrecisionStep::HandEye, inspTarget(), PrecisionParams(), bAbort);
    CHECK(r2.eStatus == PrecisionStatus::Error);
    CHECK(r2.strDetail.contains(QStringLiteral("calib exploded")));
}

// 20261012 ZJH Q6 评审 B-S2 / A-M13：走位三步动第一下之前把要去的几处都核一遍——一处走不了一下都不走、也不用回起点，中枢照还；
// 原因点到该调哪个参数。能走时核的正是那几处（第 4 步走开那一下、第 7 步 ±θ 带跟随、第 8 步两根轴最远两处）
TEST_CASE("Q6R-B motion pre-check: one planned move refused -> nothing moves, no return trip, hub given back") {
    std::atomic_bool bAbort{false};
    {   // 第 4 步：走开 1 mm，限位 0.5 mm
        AsmRig rig;
        rig.dLimitMm = 0.5;
        PrecisionRunner runner(rig.hooks(), PrecisionThresholds());
        const PrecisionResult r = runner.run(PrecisionStep::MotionSettle, asmTarget(), PrecisionParams(), bAbort);
        INFO(r.strDetail.toStdString());
        CHECK(r.eStatus == PrecisionStatus::Error);
        CHECK(r.strDetail.contains(QStringLiteral("先走开")));
        CHECK(r.strDetail.contains(QStringLiteral("fake limit")));
        CHECK(rig.stage.nMoves == 0);   // 一下都没走，也没有回起点那一下
        CHECK(rig.nBorrow == 1);
        CHECK(rig.nGiveBack == 1);
    }
    {   // 第 7 步：转 3°，限 2°
        AsmRig rig;
        rig.dLimitDeg = 2.0;
        PrecisionRunner runner(rig.hooks(), PrecisionThresholds());
        const PrecisionResult r = runner.run(PrecisionStep::RotationCenter, asmTarget(), PrecisionParams(), bAbort);
        INFO(r.strDetail.toStdString());
        CHECK(r.eStatus == PrecisionStatus::Error);
        CHECK(r.strDetail.contains(QStringLiteral("转角调小")));
        CHECK(rig.stage.nMoves == 0);
        CHECK(rig.nGiveBack == 1);
    }
    {   // 第 8 步：5 × 20 µm = 0.1 mm，限位 0.05 mm
        AsmRig rig;
        rig.dLimitMm = 0.05;
        PrecisionRunner runner(rig.hooks(), PrecisionThresholds());
        const PrecisionResult r = runner.run(PrecisionStep::StepLinearity, asmTarget(), PrecisionParams(), bAbort);
        INFO(r.strDetail.toStdString());
        CHECK(r.eStatus == PrecisionStatus::Error);
        CHECK(r.strDetail.contains(QStringLiteral("步长或步数")));
        CHECK(rig.stage.nMoves == 0);
        CHECK(rig.nGiveBack == 1);
    }
    {   // 能走：核的是那几处
        AsmRig rig;
        PrecisionRunner runner(rig.hooks(), PrecisionThresholds());
        CHECK(runner.run(PrecisionStep::MotionSettle, asmTarget(), PrecisionParams(), bAbort).eStatus == PrecisionStatus::Pass);
        REQUIRE(rig.vecChecked.size() == 1);
        CHECK(rig.vecChecked[0][0] == doctest::Approx(1.0));
        rig.vecChecked.clear();
        runner.run(PrecisionStep::RotationCenter, asmTarget(), PrecisionParams(), bAbort);
        REQUIRE(rig.vecChecked.size() == 2);
        CHECK(rig.vecChecked[0][2] == doctest::Approx(3.0));
        CHECK(rig.vecChecked[1][2] == doctest::Approx(-3.0));
        CHECK(rig.vecChecked[0][0] == doctest::Approx(0.0552).epsilon(0.02));   // 跟随量也在预检里
        rig.vecChecked.clear();
        runner.run(PrecisionStep::StepLinearity, asmTarget(), PrecisionParams(), bAbort);
        REQUIRE(rig.vecChecked.size() == 4);
        CHECK(rig.vecChecked[0][0] == doctest::Approx(-0.02));
        CHECK(rig.vecChecked[1][0] == doctest::Approx(0.1));
        CHECK(rig.vecChecked[2][1] == doctest::Approx(-0.02));
        CHECK(rig.vecChecked[3][1] == doctest::Approx(0.1));
    }
}

// 20261012 ZJH Q6 评审（A 线范围外）：拍 Mark 时给不出平台坐标（读轴位失败……）——第 2 步只要像素照样测成；走位步报出钩子说的原因
TEST_CASE("Q6R-A no platform coordinates: step 2 still measures pixels, motion steps name the hook's reason") {
    std::atomic_bool bAbort{false};
    AsmRig rig;
    rig.stage.bNoCalib = true;
    rig.stage.strPlatWhy = QStringLiteral("read axis failed: PLC timeout");
    PrecisionRunner runner(rig.hooks(), PrecisionThresholds());
    PrecisionParams p;
    p.nRepeat = 5;
    const PrecisionResult r2 = runner.run(PrecisionStep::StaticRepeat, asmTarget(), p, bAbort);
    INFO(r2.strDetail.toStdString());
    CHECK(r2.eStatus == PrecisionStatus::Pass);
    const PrecisionResult r4 = runner.run(PrecisionStep::MotionSettle, asmTarget(), PrecisionParams(), bAbort);
    INFO(r4.strDetail.toStdString());
    CHECK(r4.eStatus == PrecisionStatus::Error);
    CHECK(r4.strDetail.contains(QStringLiteral("PLC timeout")));
    CHECK(endsAtStart(rig.stage));
}

// 20261012 ZJH Q6 评审 B-M13 / B-T3：读方案的三个钩子只在界面线程调——控制器开跑前算好、换成查表交给作业；
// 作业钩子里就算塞了它们也被换掉（作业线程不碰方案）
TEST_CASE("Q6R-B controller calls the solution-reading hooks on the UI thread only") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    QMutex mutex;
    QVector<QThread*> vecThreads;   // 读方案的钩子在哪条线程上被调
    const auto fnNote = [&mutex, &vecThreads] { QMutexLocker l(&mutex); vecThreads << QThread::currentThread(); };
    PrecisionPageHooks h;
    h.fnStations = [] {
        PrecisionStationEntry e;
        e.strName = QStringLiteral("Insp1");
        e.vecTargets << inspTarget();
        return QVector<PrecisionStationEntry>{e};
    };
    h.fnAssetsDir = [&dir](const QString& s) { return dir.path() + QLatin1Char('/') + s; };
    h.fnContext = [fnNote](const PrecisionTarget&) {
        fnNote();
        PrecisionContext c; c.eKind = PrecisionStationKind::Inspection; c.bHasCalib = true; c.bRequestable = true; return c;
    };
    h.fnResidualKeys = [fnNote](const QString&) { fnNote(); return QStringList{QStringLiteral("Line.rms")}; };
    h.fnGoldenDir = [fnNote, &dir](const QString&) { fnNote(); return dir.path(); };
    int nJobThreadCalls = 0;   // 作业钩子里塞的读方案钩子被调的次数（应为 0）
    h.job.fnContext = [&nJobThreadCalls](const PrecisionTarget&) { ++nJobThreadCalls; return PrecisionContext(); };
    h.job.fnResidualKeys = [&nJobThreadCalls](const QString&) { ++nJobThreadCalls; return QStringList(); };
    h.job.fnDiagRun = [](const QString&, const QStringList& lstNodes, QVariantMap* p, QString*) {
        if (lstNodes.contains(QStringLiteral("Line"))) p->insert(QStringLiteral("Line.rms"), 0.03);
        return true;
    };
    PrecisionPageController ctl;
    ctl.setHooks(h);
    ctl.refreshStations();
    QString strErr;
    REQUIRE_MESSAGE(ctl.runStep(PrecisionStep::FeatureFit, &strErr), strErr.toStdString());
    QElapsedTimer tw;
    tw.start();
    while (ctl.busy() && tw.elapsed() < 10000) QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    REQUIRE_FALSE(ctl.busy());
    const PrecisionResult* pR = ctl.resultOf(PrecisionStep::FeatureFit);
    REQUIRE(pR != nullptr);
    INFO(pR->strDetail.toStdString());
    CHECK(pR->eStatus == PrecisionStatus::Pass);   // 查表交到了作业手里
    CHECK(nJobThreadCalls == 0);
    {
        QMutexLocker l(&mutex);
        REQUIRE_FALSE(vecThreads.isEmpty());
        for (QThread* p : vecThreads) CHECK(p == QThread::currentThread());
    }
    // 20261012 ZJH 页面钩子没给残差键、作业钩子里却塞了一个：作业也不许调它（这一步报缺钩子），作业线程不碰方案
    PrecisionPageHooks h2 = h;
    h2.fnResidualKeys = nullptr;
    PrecisionPageController ctl2;
    ctl2.setHooks(h2);
    ctl2.refreshStations();
    REQUIRE_MESSAGE(ctl2.runStep(PrecisionStep::FeatureFit, &strErr), strErr.toStdString());
    tw.restart();
    while (ctl2.busy() && tw.elapsed() < 10000) QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    REQUIRE_FALSE(ctl2.busy());
    const PrecisionResult* pR2 = ctl2.resultOf(PrecisionStep::FeatureFit);
    REQUIRE(pR2 != nullptr);
    CHECK(pR2->eStatus == PrecisionStatus::Error);
    CHECK(pR2->strDetail.contains(QStringLiteral("fnResidualKeys")));
    CHECK(nJobThreadCalls == 0);
}

namespace {

// 20261012 ZJH 第 2 批 b 段用例的两工位表：检测工位 Insp（页面先选中它）、装配工位 Asm 两个位置（位置工位名 Asm·P0 / Asm·P1）
QVector<PrecisionStationEntry> twoStationTable() {
    PrecisionStationEntry eI;
    eI.strName = QStringLiteral("Insp");
    PrecisionTarget ti;
    ti.strStation = QStringLiteral("Insp");
    ti.strLabel = QStringLiteral("Insp");
    eI.vecTargets << ti;
    PrecisionStationEntry eA;
    eA.strName = QStringLiteral("Asm");
    eA.eKind = PrecisionStationKind::Assembly;
    for (int i = 0; i < 2; ++i) {
        PrecisionTarget t;
        t.strStation = QStringLiteral("Asm");
        t.nPosition = i;
        t.strPosStation = QStringLiteral("Asm·P%1").arg(i);
        t.strLabel = QStringLiteral("P%1").arg(i);
        eA.vecTargets << t;
    }
    return {eI, eA};
}

// 20261012 ZJH 转事件循环直到条件成立（最多 nMs）
bool pumpFor(const std::function<bool()>& fn, int nMs) {
    QElapsedTimer t;
    t.start();
    while (!fn() && t.elapsed() < nMs) QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    return fn();
}

}   // namespace

// 20261012 ZJH Q6 评审 B-I1 / B-I3 / B-M9：巡检用被巡检工位自己的阈值、不动页面选中的工位与阈值；每个位置借一次还一次；
// 巡检能中止（「页面的中止」停不了它）、结论带工位名；页面发起的反过来也只被「页面的中止」停
TEST_CASE("Q6R-B patrol uses the patrolled station's thresholds, leaves the page alone and is abortable; page runs abort separately") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    QString strErr;
    QStringList lstAudit;   // 「键|改前|改后」
    PrecisionPageHooks h;
    h.fnStations = [] { return twoStationTable(); };
    h.fnAssetsDir = [&dir](const QString& s) { return dir.path() + QStringLiteral("/assets/") + s; };
    h.fnGoldenDir = [&dir](const QString& s) { return dir.path() + QStringLiteral("/golden/") + s; };
    h.fnOperator = [] { return QStringLiteral("tester"); };
    h.fnAudit = [&lstAudit](const QString& w, const QString& b, const QString& a) { lstAudit << w + QLatin1Char('|') + b + QLatin1Char('|') + a; };
    // 两个位置的金样；现拍的图整体暗 10%（峰值掉约 10%、灰度掉约 6.6 DN：缺省阈值判超差，放宽到 50 判通过）
    const HalconCpp::HImage hoGold = edgyImage();
    for (int i = 0; i < 2; ++i) {
        GoldenRecord rec;
        REQUIRE(measureGolden(hoGold, rec.roi, &rec.metrics, &strErr));
        REQUIRE(saveGolden(dir.path() + QStringLiteral("/golden/Asm·P%1").arg(i), rec, hoGold, &strErr));
    }
    PrecisionThresholds thrAsm;
    thrAsm.dOdsPeakChangePct = 50.0;
    thrAsm.dOdsGrayDropDn = 50.0;
    REQUIRE(QDir().mkpath(dir.path() + QStringLiteral("/assets/Asm")));
    REQUIRE(savePrecisionThresholds(dir.path() + QStringLiteral("/assets/Asm/precision.json"), thrAsm, &strErr));
    const HalconCpp::HImage hoDim = hoGold.ScaleImage(0.9, 0.0);
    std::atomic_int nBorrow{0}, nGiveBack{0};
    std::atomic_bool bHold{false}, bInside{false};
    h.job.fnGrab = [&](const QString&, HalconCpp::HImage* p, QString*) {
        bInside = true;
        while (bHold.load()) QThread::msleep(5);
        *p = hoDim;
        return true;
    };
    h.job.fnSnapMark = [&](const PrecisionTarget&, PrecisionMarkShot* p, QString*) {
        bInside = true;
        while (bHold.load()) QThread::msleep(5);
        p->dPxX = 100.0;
        p->dPxY = 200.0;
        return true;
    };
    std::atomic_bool bRefuseBorrow{false};
    h.job.fnBorrow = [&nBorrow, &bRefuseBorrow](const QString&, QString* pErr) {
        if (bRefuseBorrow.load()) { *pErr = QStringLiteral("busy: auto-run"); return false; }
        ++nBorrow;
        return true;
    };
    h.job.fnGiveBack = [&nGiveBack](const QString&) { ++nGiveBack; };
    PrecisionPageController ctl;
    ctl.setHooks(h);
    ctl.refreshStations();
    REQUIRE(ctl.currentStation() == QStringLiteral("Insp"));
    QString strSummary;
    bool bPass = false, bDone = false;
    const auto fnDone = [&](const QString& s, bool b) { strSummary = s; bPass = b; bDone = true; };
    // ---- 巡检 Asm：按 Asm 的阈值通过；页面还选着 Insp、阈值还是 Insp 的缺省 ----
    REQUIRE_MESSAGE(ctl.runGoldenPatrol(QStringLiteral("Asm"), fnDone, &strErr), strErr.toStdString());
    REQUIRE(pumpFor([&] { return bDone; }, 10000));
    INFO(strSummary.toStdString());
    CHECK(bPass);
    CHECK(strSummary.contains(QStringLiteral("Asm")));
    CHECK(ctl.currentStation() == QStringLiteral("Insp"));
    CHECK(ctl.thresholds().dOdsPeakChangePct == doctest::Approx(2.0));
    CHECK(nBorrow.load() == 2);
    CHECK(nGiveBack.load() == 2);
    REQUIRE_FALSE(lstAudit.isEmpty());
    CHECK(lstAudit.last().startsWith(QStringLiteral("精度体检/金标巡检||")));
    CHECK(lstAudit.last().contains(QStringLiteral("Asm")));
    const PrecisionResult* pRP = ctl.resultFor(twoStationTable()[1].vecTargets[0], PrecisionStep::Ods);   // 20261012 ZJH 评审 B-M3：结果带测量人
    REQUIRE(pRP != nullptr);
    CHECK(pRP->strOperator == QStringLiteral("tester"));
    // ---- 页面的中止停不了巡检：巡检照样跑完、通过 ----
    bHold = true;
    bInside = false;
    bDone = false;
    REQUIRE(ctl.runGoldenPatrol(QStringLiteral("Asm"), fnDone, &strErr));
    CHECK(ctl.patrolRunning());
    CHECK_FALSE(ctl.runningFromPage());
    REQUIRE(pumpFor([&] { return bInside.load(); }, 5000));
    ctl.abortPageRuns(QStringLiteral("left setup"));
    bHold = false;
    REQUIRE(pumpFor([&] { return bDone; }, 10000));
    CHECK(bPass);
    // ---- 巡检自己的中止停得了 ----
    bHold = true;
    bInside = false;
    bDone = false;
    REQUIRE(ctl.runGoldenPatrol(QStringLiteral("Asm"), fnDone, &strErr));
    REQUIRE(pumpFor([&] { return bInside.load(); }, 5000));
    ctl.abortPatrol();
    bHold = false;
    REQUIRE(pumpFor([&] { return bDone; }, 10000));
    CHECK(strSummary.contains(QStringLiteral("已中止")));
    CHECK_FALSE(bPass);
    // ---- 页面发起的：巡检的中止停不了它（照样测完），页面的停得了（并说原因）----
    QString strMsg;
    QObject::connect(&ctl, &PrecisionPageController::message, &ctl, [&strMsg](const QString& s, int) { strMsg = s; });
    REQUIRE(ctl.selectStation(QStringLiteral("Asm")));
    bHold = true;
    bInside = false;
    REQUIRE(ctl.runStep(PrecisionStep::StaticRepeat, &strErr));
    CHECK(ctl.runningFromPage());
    CHECK_FALSE(ctl.patrolRunning());
    REQUIRE(pumpFor([&] { return bInside.load(); }, 5000));
    ctl.abortPatrol();
    bHold = false;
    REQUIRE(pumpFor([&] { return !ctl.busy(); }, 10000));
    const PrecisionResult* pR0 = ctl.resultOf(PrecisionStep::StaticRepeat);
    REQUIRE(pR0 != nullptr);
    CHECK(pR0->eStatus == PrecisionStatus::Pass);   // 没被停
    bHold = true;
    bInside = false;
    REQUIRE(ctl.runStep(PrecisionStep::StaticRepeat, &strErr));
    REQUIRE(pumpFor([&] { return bInside.load(); }, 5000));
    ctl.abortPageRuns(QStringLiteral("left setup"));
    CHECK(strMsg == QStringLiteral("left setup"));
    bHold = false;
    REQUIRE(pumpFor([&] { return !ctl.busy(); }, 10000));
    const PrecisionResult* pR = ctl.resultOf(PrecisionStep::StaticRepeat);
    REQUIRE(pR != nullptr);
    CHECK(pR->eStatus == PrecisionStatus::Error);
    CHECK(pR->strDetail.contains(QStringLiteral("中止")));
    // ---- 体检页从没打开过（控制器的工位表空）：巡检现取一份找，不动页面的选择 ----
    {
        PrecisionPageController ctlFresh;
        ctlFresh.setHooks(h);
        // 20261019 ZJH Q14b 评审 B-D1：工位表空的控制器也说得出生产中第一个能巡的工位（现取），且不动页面的表
        QString strWhyFresh;
        CHECK(ctlFresh.productionPatrolEntry(QString(), &strWhyFresh).strName == QStringLiteral("Insp"));   // 20261019 ZJH 没有停线提醒的检测工位：能巡
        CHECK(strWhyFresh.isEmpty());
        CHECK(ctlFresh.stations().isEmpty());
        bDone = false;
        REQUIRE(ctlFresh.runGoldenPatrol(QStringLiteral("Asm"), fnDone, &strErr));
        REQUIRE(pumpFor([&] { return bDone; }, 10000));
        CHECK(bPass);
        CHECK(ctlFresh.currentStation().isEmpty());
    }
    // 20261019 ZJH Q14b 评审 B-D1 / A-S1：生产中巡哪个——没有对象的工位跳过；带停线提醒的检测工位跳过（指名它就说那句提醒）；
    // 装配工位照巡；指名找不到的说找不到；没接钩子、表也空 = 一个都巡不了
    {
        PrecisionPageController ctlSkip;
        PrecisionPageHooks hSkip = h;
        hSkip.fnStations = [] {
            PrecisionStationEntry eEmpty;   // 20261019 ZJH 一个没有对象的工位排在最前
            eEmpty.strName = QStringLiteral("Empty");
            PrecisionStationEntry eIo;      // 20261019 ZJH 一个带停线提醒的检测工位（IO 触发）排第二
            eIo.strName = QStringLiteral("IoInsp");
            PrecisionTarget tIo;
            tIo.strStation = QStringLiteral("IoInsp");
            tIo.strLabel = QStringLiteral("IoInsp");
            eIo.vecTargets << tIo;
            eIo.strNote = QStringLiteral("IO 触发的工位：先停线再测");
            QVector<PrecisionStationEntry> vec{eEmpty, eIo};
            vec += twoStationTable();   // 20261019 ZJH 再后面：Insp（检测、没有提醒）、Asm（装配）
            return vec;
        };
        ctlSkip.setHooks(hSkip);
        QString strWhy;
        CHECK(ctlSkip.productionPatrolEntry(QString(), &strWhy).strName == QStringLiteral("Insp"));   // 20261019 ZJH 跳过空的与带提醒的
        CHECK(strWhy.isEmpty());
        strWhy.clear();
        CHECK(ctlSkip.productionPatrolEntry(QStringLiteral("IoInsp"), &strWhy).strName.isEmpty());   // 20261019 ZJH 指名带提醒的：巡不了
        CHECK(strWhy.contains(QStringLiteral("IoInsp")));
        CHECK(strWhy.contains(QStringLiteral("先停线再测")));   // 20261019 ZJH 原因里带那句提醒
        strWhy.clear();
        CHECK(ctlSkip.productionPatrolEntry(QStringLiteral("Empty"), &strWhy).strName.isEmpty());    // 20261019 ZJH 没有对象
        CHECK(strWhy.contains(QStringLiteral("没有可巡检的对象")));
        strWhy.clear();
        const PrecisionStationEntry eAsm = ctlSkip.productionPatrolEntry(QStringLiteral("Asm"), &strWhy);   // 20261019 ZJH 装配工位：照巡
        CHECK(eAsm.strName == QStringLiteral("Asm"));
        CHECK(eAsm.vecTargets.size() == 2);
        CHECK(strWhy.isEmpty());
        CHECK(ctlSkip.productionPatrolEntry(QStringLiteral("Nope"), &strWhy).strName.isEmpty());   // 20261019 ZJH 找不到
        CHECK(strWhy.contains(QStringLiteral("没有工位")));
        PrecisionPageController ctlNone;
        strWhy.clear();
        CHECK(ctlNone.productionPatrolEntry(QString(), &strWhy).strName.isEmpty());   // 20261019 ZJH 一个都没有
        CHECK(strWhy.contains(QStringLiteral("没有能在生产中巡检的工位")));
    }
    // 20261019 ZJH Q14b 评审 A-M1：巡检先现取工位表——页面的表是旧方案的（刷过一次之后钩子换了），同名工位用钩子此刻给的对象
    {
        PrecisionPageController ctlStale;
        PrecisionPageHooks hOld = h;
        hOld.fnStations = [] {   // 20261019 ZJH 旧方案：Insp 的对象标签叫 OldLabel
            PrecisionStationEntry e;
            e.strName = QStringLiteral("Insp");
            PrecisionTarget t;
            t.strStation = QStringLiteral("Insp");
            t.strLabel = QStringLiteral("OldLabel");
            e.vecTargets << t;
            return QVector<PrecisionStationEntry>{e};
        };
        ctlStale.setHooks(hOld);
        ctlStale.refreshStations();   // 20261019 ZJH 页面的表 = 旧方案
        PrecisionPageHooks hNew = h;   // 20261019 ZJH 换型后钩子给新方案（twoStationTable：Insp 的对象标签叫 Insp）
        ctlStale.setHooks(hNew);
        bDone = false;
        REQUIRE(ctlStale.runGoldenPatrol(QStringLiteral("Insp"), fnDone, &strErr));
        REQUIRE(pumpFor([&] { return bDone; }, 10000));
        INFO(strSummary.toStdString());
        CHECK(strSummary.contains(QStringLiteral("没测成")));             // 20261019 ZJH Insp 没设金样：逐个点名没测成（点名用的是对象标签）
        CHECK_FALSE(strSummary.contains(QStringLiteral("OldLabel")));   // 20261019 ZJH 没拿旧方案的对象
    }
    // ---- 借不到中枢：巡检逐个点名没测成、带中枢的原因 ----
    bRefuseBorrow = true;
    bDone = false;
    REQUIRE(ctl.runGoldenPatrol(QStringLiteral("Asm"), fnDone, &strErr));
    REQUIRE(pumpFor([&] { return bDone; }, 10000));
    INFO(strSummary.toStdString());
    CHECK_FALSE(bPass);
    CHECK(strSummary.contains(QStringLiteral("没测成")));
    CHECK(strSummary.contains(QStringLiteral("busy: auto-run")));
    bRefuseBorrow = false;
    // ---- abortAndWait（拆工位钩子用）：等作业线程收尾才返回，回调随后排到界面线程 ----
    bHold = true;
    bInside = false;
    REQUIRE(ctl.runStep(PrecisionStep::StaticRepeat, &strErr));
    REQUIRE(pumpFor([&] { return bInside.load(); }, 5000));
    std::thread release([&bHold] {   // 作业线程卡在钩子里：另一条线程过一会儿放开（界面线程正阻塞在 abortAndWait 里）
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        bHold = false;
    });
    ctl.abortAndWait();
    release.join();
    REQUIRE(pumpFor([&] { return !ctl.busy(); }, 5000));
    const PrecisionResult* pR2 = ctl.resultOf(PrecisionStep::StaticRepeat);
    REQUIRE(pR2 != nullptr);
    CHECK(pR2->eStatus == PrecisionStatus::Error);
    CHECK(pR2->strDetail.contains(QStringLiteral("中止")));
}

// 20261012 ZJH Q6 评审 B-I2 / A-I4：装配位置上「设为金样」借中枢（借一次还一次）；借不到一帧都不取、说原因
TEST_CASE("Q6R-B set golden on an assembly position borrows the hub; a refused borrow grabs nothing") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    QString strErr;
    PrecisionPageHooks h;
    h.fnStations = [] { return twoStationTable(); };
    h.fnAssetsDir = [&dir](const QString& s) { return dir.path() + QStringLiteral("/assets/") + s; };
    h.fnGoldenDir = [&dir](const QString& s) { return dir.path() + QStringLiteral("/golden/") + s; };
    const HalconCpp::HImage hoGold = edgyImage();
    std::atomic_int nBorrow{0}, nGiveBack{0}, nGrab{0};
    std::atomic_bool bRefuse{false};
    h.job.fnGrab = [&](const QString&, HalconCpp::HImage* p, QString*) { ++nGrab; *p = hoGold; return true; };
    h.job.fnBorrow = [&](const QString&, QString* pErr) {
        if (bRefuse.load()) { *pErr = QStringLiteral("busy: auto-run"); return false; }
        ++nBorrow;
        return true;
    };
    h.job.fnGiveBack = [&nGiveBack](const QString&) { ++nGiveBack; };
    PrecisionPageController ctl;
    ctl.setHooks(h);
    ctl.refreshStations();
    REQUIRE(ctl.selectStation(QStringLiteral("Asm")));
    REQUIRE(ctl.selectTarget(1));
    QString strMsg;
    QObject::connect(&ctl, &PrecisionPageController::message, &ctl, [&strMsg](const QString& s, int) { strMsg = s; });
    REQUIRE_MESSAGE(ctl.setGolden(GoldenRoi(), &strErr), strErr.toStdString());
    CHECK(ctl.runningFromPage());
    REQUIRE(pumpFor([&] { return !ctl.busy(); }, 10000));
    CHECK(ctl.hasGolden());
    CHECK(nBorrow.load() == 1);
    CHECK(nGiveBack.load() == 1);
    CHECK(nGrab.load() == 1);
    bRefuse = true;
    REQUIRE(ctl.setGolden(GoldenRoi(), &strErr));
    REQUIRE(pumpFor([&] { return !ctl.busy(); }, 10000));
    INFO(strMsg.toStdString());
    CHECK(strMsg.contains(QStringLiteral("借不到")));
    CHECK(nGrab.load() == 1);       // 一帧都没取
    CHECK(nGiveBack.load() == 1);   // 没借到不用还
}

// 20261012 ZJH Q6 评审 B-I5 / B-M6：阈值与参数没变不存不记；变了审计写改前 / 改后（只列变了的键）；阈值不许 ≤ 0（不生效、说原因）
TEST_CASE("Q6R-B thresholds and params: unchanged edits are not saved or audited; audits carry before/after; non-positive rejected") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    QString strErr;
    QStringList lstAudit;
    PrecisionPageHooks h;
    h.fnStations = [] { return twoStationTable(); };
    h.fnAssetsDir = [&dir](const QString& s) { return dir.path() + QStringLiteral("/assets/") + s; };
    h.fnAudit = [&lstAudit](const QString& w, const QString& b, const QString& a) { lstAudit << w + QLatin1Char('|') + b + QLatin1Char('|') + a; };
    PrecisionPageController ctl;
    ctl.setHooks(h);
    ctl.refreshStations();
    PrecisionThresholds t = ctl.thresholds();
    REQUIRE(ctl.setThresholds(t, &strErr));
    CHECK(lstAudit.isEmpty());   // 没变：不记
    CHECK_FALSE(QFileInfo::exists(dir.path() + QStringLiteral("/assets/Insp/precision.json")));   // 也不存
    t.dFitRmsPx = 0.2;
    REQUIRE(ctl.setThresholds(t, &strErr));
    REQUIRE(lstAudit.size() == 1);
    INFO(lstAudit.first().toStdString());
    CHECK(lstAudit.first() == QStringLiteral("精度体检/改阈值|Insp · fitRmsPx=0.1|Insp · fitRmsPx=0.2"));
    t.dFitRmsPx = 0.0;
    CHECK_FALSE(ctl.setThresholds(t, &strErr));
    CHECK(strErr.contains(QStringLiteral("大于 0")));
    CHECK(ctl.thresholds().dFitRmsPx == doctest::Approx(0.2));
    CHECK(lstAudit.size() == 1);
    PrecisionParams p = ctl.params();
    REQUIRE(ctl.setParams(p, &strErr));
    CHECK(lstAudit.size() == 1);   // 没变：不记
    p.dTurnDeg = 1.5;
    REQUIRE(ctl.setParams(p, &strErr));
    REQUIRE(lstAudit.size() == 2);
    INFO(lstAudit.last().toStdString());
    CHECK(lstAudit.last() == QStringLiteral("精度体检/改参数|Insp · turnDeg=3|Insp · turnDeg=1.5"));
}

// 20261012 ZJH Q6 评审 B-M2 / B-M3：结果按位置工位名记——位置换序跟着走；位置删了、资产目录变了（换方案）清掉；结果带测量人
TEST_CASE("Q6R-B results follow the position station name; dropped when it leaves the table or the solution changes") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    QVector<PrecisionStationEntry> vecTable = twoStationTable();
    QString strAssets = dir.path() + QStringLiteral("/assetsA");
    PrecisionPageHooks h;
    h.fnStations = [&vecTable] { return vecTable; };
    h.fnAssetsDir = [&strAssets](const QString& s) { return strAssets + QLatin1Char('/') + s; };
    h.fnOperator = [] { return QStringLiteral("tester"); };
    PrecisionPageController ctl;
    ctl.setHooks(h);
    ctl.refreshStations();
    REQUIRE(ctl.selectStation(QStringLiteral("Asm")));
    REQUIRE(ctl.selectTarget(1));   // Asm·P1
    ctl.enterManual(2.0, QStringLiteral("gauge"));
    REQUIRE(ctl.resultOf(PrecisionStep::Placement) != nullptr);
    CHECK(ctl.resultOf(PrecisionStep::Placement)->strOperator == QStringLiteral("tester"));
    // ---- 换序：Asm·P1 排到第一个——结果跟着位置工位名走 ----
    std::swap(vecTable[1].vecTargets[0], vecTable[1].vecTargets[1]);
    vecTable[1].vecTargets[0].nPosition = 0;
    vecTable[1].vecTargets[1].nPosition = 1;
    ctl.refreshStations();
    REQUIRE(ctl.selectTarget(0));
    REQUIRE(ctl.currentTarget()->strPosStation == QStringLiteral("Asm·P1"));
    CHECK(ctl.resultOf(PrecisionStep::Placement) != nullptr);
    REQUIRE(ctl.selectTarget(1));
    CHECK(ctl.resultOf(PrecisionStep::Placement) == nullptr);
    // ---- 位置删了：它的结果清掉 ----
    vecTable[1].vecTargets.removeFirst();   // 删 Asm·P1
    ctl.refreshStations();
    CHECK(ctl.session().vecResults.isEmpty());
    // ---- 资产目录变了（换了方案 / 换型）：这个工位的结果清掉 ----
    REQUIRE(ctl.selectTarget(0));   // Asm·P0
    ctl.enterManual(1.0, QStringLiteral("gauge"));
    REQUIRE(ctl.resultOf(PrecisionStep::Placement) != nullptr);
    ctl.refreshStations();          // 目录没变：留着
    CHECK(ctl.resultOf(PrecisionStep::Placement) != nullptr);
    strAssets = dir.path() + QStringLiteral("/assetsB");
    ctl.refreshStations();
    CHECK(ctl.resultOf(PrecisionStep::Placement) == nullptr);
}

// ============================================================================
// 20261012 ZJH Q9b-T5 第 6 步手眼反向验证（设计 docs/superpowers/specs/2026-10-12-quartz-q9b-handeye-design.md §1.4、裁定 Q9b-R7 / R11）
// ============================================================================

TEST_CASE("Q9b-T5 step 6 hand-eye walk: 8 grid points, Mark should stay put in platform coordinates; 0.5% axis scale error over a 2 mm grid reads 14.1 um and fails (with the repeatability hint); exact stage passes; pre-checks all 8, ends at start, hub borrowed once") {
    std::atomic_bool bAbort{false};
    AsmRig rig;
    rig.stage.dScaleErr = 0.005;   // 20261012 ZJH 当量误差 0.5%：H 的比例错同一种读数
    PrecisionRunner runner(rig.hooks(), PrecisionThresholds());
    PrecisionParams p;
    p.dHandEyeStepMm = 2.0;
    p.nHandEyeShots = 1;
    PrecisionResult r = runner.run(PrecisionStep::HandEye, asmTarget(), p, bAbort);
    INFO(r.strDetail.toStdString());
    CHECK(r.eStatus == PrecisionStatus::Fail);
    CHECK(r.dValue == doctest::Approx(0.005 * 2.0 * std::sqrt(2.0) * 1000.0).epsilon(1e-6));   // 20261012 ZJH 斜对角那一点：14.14 µm
    CHECK(r.dLimit == 10.0);
    CHECK(r.strUnit == QStringLiteral("µm"));
    CHECK(r.strDetail.contains(QStringLiteral("重复性")));   // 20261012 ZJH 超差说先查重复性
    CHECK(r.strDetail.contains(QStringLiteral("估不出")));   // 20261013 ZJH Q9b 评审 A-M4：每点 1 张不写「约 0.00 µm」
    CHECK(r.lstData.size() >= 8);                             // 20261012 ZJH 每点一行
    REQUIRE(rig.vecChecked.size() == 8u);                     // 20261012 ZJH 动之前 8 点全核
    double dMaxAbs = 0.0;
    for (const auto& c : rig.vecChecked) dMaxAbs = std::max({dMaxAbs, std::fabs(c[0]), std::fabs(c[1])});
    CHECK(dMaxAbs == 2.0);
    CHECK(rig.stage.vecMoves.size() == 9);                    // 20261012 ZJH 8 点 + 回起点
    CHECK(endsAtStart(rig.stage));
    CHECK(rig.nBorrow == 1);
    CHECK(rig.nGiveBack == 1);
    // 20261012 ZJH 平台准：通过、读数 0；上次标定的拟合残差附在后面作参考（不参与判定）
    AsmRig rig2;
    PrecisionHooks h2 = rig2.hooks();
    h2.fnCalibResidual = [](const PrecisionTarget&, PrecisionCalibResidual* pRes, QString*) {
        pRes->dMaxUm = 30.0;   // 20261012 ZJH 比阈值大：参考值不该让这一步超差
        pRes->strSource = QStringLiteral("nine-point");
        return true;
    };
    PrecisionRunner runner2(h2, PrecisionThresholds());
    r = runner2.run(PrecisionStep::HandEye, asmTarget(), p, bAbort);
    CHECK(r.eStatus == PrecisionStatus::Pass);
    CHECK(r.dValue < 1e-9);
    CHECK(r.lstData.join(QLatin1Char('\n')).contains(QStringLiteral("上次标定的拟合残差")));
    // 20261012 ZJH 参数步长钳到 50 mm（方案里存的值可能越过界面上限）
    AsmRig rig3;
    PrecisionRunner runner3(rig3.hooks(), PrecisionThresholds());
    PrecisionParams pBig = p;
    pBig.dHandEyeStepMm = 80.0;
    runner3.run(PrecisionStep::HandEye, asmTarget(), pBig, bAbort);
    REQUIRE(rig3.vecChecked.size() == 8u);
    CHECK(rig3.vecChecked[0][0] == 50.0);
}

TEST_CASE("Q9b-T5 step 6 auto step: a quarter of the field's short side, shrunk so the diagonal point stays inside with a 10% margin, capped at 3 x the calib walk step; no field of view falls back to the calib walk step x 3; neither names the parameter; a Mark at the image edge refuses before moving") {
    std::atomic_bool bAbort{false};
    PrecisionParams p;   // 20261012 ZJH 步长 0 = 自动
    p.nHandEyeShots = 1;
    // 20261012 ZJH ① 视野 6 × 6 mm（600 px × 0.01）、Mark 在像素 (300, 300) 正中：取短边 1/4 = 1.5 mm
    {
        AsmRig rig;
        PrecisionHooks h = rig.hooks();
        h.fnFieldOfView = [](const PrecisionTarget&, PrecisionFov* pFov, QString*) {
            pFov->nImageW = 600; pFov->nImageH = 600; pFov->dMmPerPx = 0.01; return true;
        };
        PrecisionRunner runner(h, PrecisionThresholds());
        const PrecisionResult r = runner.run(PrecisionStep::HandEye, asmTarget(), p, bAbort);
        INFO(r.strDetail.toStdString());
        CHECK(r.eStatus == PrecisionStatus::Pass);
        REQUIRE(rig.vecChecked.size() == 8u);
        CHECK(std::fabs(rig.vecChecked[0][0] - 1.5) < 1e-9);
        CHECK(r.strDetail.contains(QStringLiteral("自动")));
    }
    // 20261012 ZJH ② 视野 20 × 16 mm、Mark 在 (300, 300)：离左 / 上边 3 mm、留 1.6 mm → 余量 1.4 mm，斜对角放得下要 ÷√2
    {
        AsmRig rig;
        PrecisionHooks h = rig.hooks();
        h.fnFieldOfView = [](const PrecisionTarget&, PrecisionFov* pFov, QString*) {
            pFov->nImageW = 2000; pFov->nImageH = 1600; pFov->dMmPerPx = 0.01; return true;
        };
        PrecisionRunner runner(h, PrecisionThresholds());
        const PrecisionResult r = runner.run(PrecisionStep::HandEye, asmTarget(), p, bAbort);
        REQUIRE(rig.vecChecked.size() == 8u);
        CHECK(std::fabs(rig.vecChecked[0][0] - 1.4 / std::sqrt(2.0)) < 1e-9);
        CHECK(r.eStatus == PrecisionStatus::Pass);
    }
    // 20261012 ZJH ③ 视野取不到：标定走位步长 × 3（取 X / Y 小的那个；20261013 ZJH Q9b-R13）
    {
        AsmRig rig;
        PrecisionHooks h = rig.hooks();
        h.fnFieldOfView = [](const PrecisionTarget&, PrecisionFov*, QString* pErr) { *pErr = QStringLiteral("no size"); return false; };
        h.fnCalibStep = [](const QString&, double* pX, double* pY) { *pX = 0.3; *pY = 0.2; return true; };
        PrecisionRunner runner(h, PrecisionThresholds());
        const PrecisionResult r = runner.run(PrecisionStep::HandEye, asmTarget(), p, bAbort);
        INFO(r.strDetail.toStdString());
        REQUIRE(rig.vecChecked.size() == 8u);
        CHECK(std::fabs(rig.vecChecked[0][0] - 0.6) < 1e-9);
        CHECK(r.strDetail.contains(QStringLiteral("标定走位步长")));
    }
    // 20261013 ZJH ⑥ Q9b-R13 封顶：视野 6 × 6 mm 按视野取 1.5 mm；标定走位步长 0.25 / 0.4 → × 3 = 0.75 封顶；步长 0.6 / 0.8 → 1.8 没到顶，照 1.5
    for (const auto& c : {std::array<double, 3>{0.25, 0.4, 0.75}, std::array<double, 3>{0.6, 0.8, 1.5}}) {
        AsmRig rig;
        PrecisionHooks h = rig.hooks();
        h.fnFieldOfView = [](const PrecisionTarget&, PrecisionFov* pFov, QString*) {
            pFov->nImageW = 600; pFov->nImageH = 600; pFov->dMmPerPx = 0.01; return true;
        };
        const double dSx = c[0], dSy = c[1];
        h.fnCalibStep = [dSx, dSy](const QString&, double* pX, double* pY) { *pX = dSx; *pY = dSy; return true; };
        PrecisionRunner runner(h, PrecisionThresholds());
        const PrecisionResult r = runner.run(PrecisionStep::HandEye, asmTarget(), p, bAbort);
        INFO(r.strDetail.toStdString());
        REQUIRE(rig.vecChecked.size() == 8u);
        CHECK(std::fabs(rig.vecChecked[0][0] - c[2]) < 1e-9);
        CHECK(r.strDetail.contains(QStringLiteral("封顶")) == (c[2] < 1.5));
    }
    // 20261012 ZJH ④ 两样都没有：没测成，说在参数里填步长，一步没走
    {
        AsmRig rig;
        PrecisionRunner runner(rig.hooks(), PrecisionThresholds());
        const PrecisionResult r = runner.run(PrecisionStep::HandEye, asmTarget(), p, bAbort);
        CHECK(r.eStatus == PrecisionStatus::Error);
        CHECK(r.strDetail.contains(QStringLiteral("走位步长")));
        CHECK(rig.stage.vecMoves.isEmpty());
    }
    // 20261012 ZJH ⑤ Mark 离图边太近（视野 3.2 mm、离右 / 下边 0.2 mm）：没测成、一步没走
    {
        AsmRig rig;
        PrecisionHooks h = rig.hooks();
        h.fnFieldOfView = [](const PrecisionTarget&, PrecisionFov* pFov, QString*) {
            pFov->nImageW = 320; pFov->nImageH = 320; pFov->dMmPerPx = 0.01; return true;
        };
        PrecisionRunner runner(h, PrecisionThresholds());
        const PrecisionResult r = runner.run(PrecisionStep::HandEye, asmTarget(), p, bAbort);
        INFO(r.strDetail.toStdString());
        CHECK(r.eStatus == PrecisionStatus::Error);
        CHECK(r.strDetail.contains(QStringLiteral("太近")));
        CHECK(rig.stage.vecMoves.isEmpty());
    }
}

TEST_CASE("Q9b-T5 step 6 hand-eye walk: noisy shots are reported as unmeasurable; a pre-check refusal moves nothing; abort mid-walk returns to start; a Mark that does not ride the platform falls back to the calib residual") {
    std::atomic_bool bAbort{false};
    PrecisionParams p;
    p.dHandEyeStepMm = 2.0;
    // 20261012 ZJH ① 拍照噪声 50 µm、每点 3 张：不确定度比阈值大 → 测不准（没测成），照样回起点
    {
        AsmRig rig;
        rig.stage.dNoiseMm = 0.05;
        p.nHandEyeShots = 3;
        PrecisionRunner runner(rig.hooks(), PrecisionThresholds());
        const PrecisionResult r = runner.run(PrecisionStep::HandEye, asmTarget(), p, bAbort);
        INFO(r.strDetail.toStdString());
        CHECK(r.eStatus == PrecisionStatus::Error);
        CHECK(r.strDetail.contains(QStringLiteral("测不准")));
        CHECK(endsAtStart(rig.stage));
    }
    p.nHandEyeShots = 1;
    // 20261012 ZJH ② 预检拒（假限位 1 mm）：一步没走
    {
        AsmRig rig;
        rig.dLimitMm = 1.0;
        PrecisionRunner runner(rig.hooks(), PrecisionThresholds());
        const PrecisionResult r = runner.run(PrecisionStep::HandEye, asmTarget(), p, bAbort);
        CHECK(r.eStatus == PrecisionStatus::Error);
        CHECK(r.strDetail.contains(QStringLiteral("走不了")));
        CHECK(rig.stage.vecMoves.isEmpty());
        CHECK(rig.nGiveBack == 1);
    }
    // 20261012 ZJH ③ 走了 3 下置中止：没测成、回起点、还中枢
    {
        AsmRig rig;
        std::atomic_bool bStop{false};
        rig.stage.nAbortAfterMoves = 3;
        rig.stage.pAbort = &bStop;
        PrecisionRunner runner(rig.hooks(), PrecisionThresholds());
        const PrecisionResult r = runner.run(PrecisionStep::HandEye, asmTarget(), p, bStop);
        CHECK(r.eStatus == PrecisionStatus::Error);
        CHECK(endsAtStart(rig.stage));
        CHECK(rig.nGiveBack == 1);
    }
    // 20261013 ZJH ⑤ 走开之后拍不到 Mark（第 2 点起）：没测成，说可能走出了找得到的范围、把步长调小，带上原话；回起点
    {
        AsmRig rig;
        PrecisionHooks h = rig.hooks();
        const auto fnSnap = h.fnSnapMark;
        FakeStage* pStage = &rig.stage;
        h.fnSnapMark = [pStage, fnSnap](const PrecisionTarget& t, PrecisionMarkShot* pShot, QString* pErr) {
            if (pStage->nMoves >= 2) {   // 20261013 ZJH 走了两下之后找不到
                *pErr = QStringLiteral("Mark not found");
                return false;
            }
            return fnSnap(t, pShot, pErr);
        };
        PrecisionRunner runner(h, PrecisionThresholds());
        const PrecisionResult r = runner.run(PrecisionStep::HandEye, asmTarget(), p, bAbort);
        INFO(r.strDetail.toStdString());
        CHECK(r.eStatus == PrecisionStatus::Error);
        CHECK(r.strDetail.contains(QStringLiteral("走出了")));
        CHECK(r.strDetail.contains(QStringLiteral("Mark not found")));
        CHECK(endsAtStart(rig.stage));
    }
    // 20261012 ZJH ④ Mark 不随平台走（目标位置）：退回读上次标定的残差，不动平台
    {
        AsmRig rig;
        PrecisionHooks h = rig.hooks();
        h.fnContext = [](const PrecisionTarget&) {
            PrecisionContext c;
            c.eKind = PrecisionStationKind::Assembly;
            c.bHasMotion = true;
            c.bHasCalib = true;
            c.bMarkMoves = false;
            return c;
        };
        h.fnCalibResidual = [](const PrecisionTarget&, PrecisionCalibResidual* pRes, QString*) {
            pRes->dMaxUm = 6.0;
            pRes->strSource = QStringLiteral("nine-point");
            return true;
        };
        PrecisionRunner runner(h, PrecisionThresholds());
        const PrecisionResult r = runner.run(PrecisionStep::HandEye, asmTarget(), p, bAbort);
        CHECK(r.eStatus == PrecisionStatus::Pass);
        CHECK(r.dValue == doctest::Approx(6.0));
        CHECK(rig.stage.vecMoves.isEmpty());
        CHECK(rig.nBorrow == 0);
    }
}
