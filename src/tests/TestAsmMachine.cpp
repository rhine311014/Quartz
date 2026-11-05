// 20261012 ZJH Q8 机台示意（设计 docs/superpowers/specs/2026-10-12-quartz-q8-machine-schematic-design.md）：
// 机台系几何（视野、Mark、基线、旋转中心）、图幅入标定；后续任务追加运控平台、机械手、机台设置、DXF、组合根接线。
// 真值来自 AsmVirtualScene：机台系 = 世界 − 零位旋转中心 vRc0（用例取非零 vRc0 核原点）。
// 用例名一律 ASCII 前缀 Q8-Tn（Windows 上 -tc=中文 一例不跑；过滤用 -sf=*TestAsmMachine*）
#include <doctest/doctest.h>
#include "AsmCalibStore.h"    // 被测：图幅入标定
#include "AsmDxf.h"           // 20261012 ZJH T3 被测：DXF 读入、缓存、摆放
#include "AsmMachine.h"       // 被测：机台示意
#include "AsmMachineWiring.h"  // 20261012 ZJH T4 被测：组合根接线
#include "AsmRuntime.h"       // 20261012 ZJH T4 装配上了的那条取数路
#include "Logger.h"           // 20261012 ZJH T4 收审计行
#include "AsmTestSupport.h"   // 虚拟场景、工步夹具
#include "AsmTrunk.h"         // trunk::kCalibWalk：标定走位节点名
#include "AsmVars.h"          // AsmVarsData：引擎变量
#include "AssemblyDef.h"      // 装配定义、机台设置
#include "Solution.h"         // 20261012 ZJH T2 setAssemblyMachine 写回方案
#include "Station.h"          // 20261012 ZJH T2 isAssemblyStation

#include <HalconCpp.h>        // 20261012 ZJH T3 写测试用的 DXF
#include <QCryptographicHash>   // 20261012 ZJH Q8 评审 A-I2：核按内容命名的文件名
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QMutexLocker>
#include <QUuid>
#include <QTemporaryDir>
#include <algorithm>
#include <cmath>
#include <functional>
#include <initializer_list>
#include <limits>
#include <vector>

using namespace quartz::assembly;
namespace qal = quartz::align;
using quartz::test::AsmVirtualScene;

namespace {

// 20261012 ZJH 相机 k 的名字（与 AsmStepRig 同）
QString cam(int k) { return QStringLiteral("相机%1").arg(k); }

// 20261012 ZJH N 个点的装配定义：每点目标 / 对象各一个位置（目标在前），点 p 用相机 p（同 AsmStepRig）
AssemblyDef machineDef(int nPoints) {
    AssemblyDef def;   // 20261012 ZJH 缺省平台（XYθ，轴向 (+1, −1, −1)）
    for (int p = 1; p <= nPoints; ++p) {
        for (bool bTarget : {true, false}) {
            AsmPosition pos;
            pos.strName = (bTarget ? QStringLiteral("目标%1") : QStringLiteral("对象%1")).arg(p);
            pos.strCamera = cam(p);
            pos.eRole = bTarget ? AsmRole::Target : AsmRole::Object;
            pos.nPoint = p;
            pos.strStation = QStringLiteral("装配1·") + pos.strName;
            def.vecPositions.push_back(pos);
        }
    }
    return def;   // 20261012 ZJH 交回
}

// 20261012 ZJH 场景的真标定写进标定库：目标、对象同一份（目标沿用对象），在轴位 q 标；bSize = 附带图幅
void fillCalib(const AsmVirtualScene& scene, const AssemblyDef& def, AsmCalibStore* pStore, const qal::Axis3& q, bool bSize) {
    for (const AsmPosition& pos : def.vecPositions) {
        AsmCalibExtra ex;   // 20261012 ZJH 附带信息
        if (bSize) {
            ex.nImageW = scene.vecCam.at(static_cast<std::size_t>(pos.nPoint - 1)).nWidth;    // 20261012 ZJH 图宽
            ex.nImageH = scene.vecCam.at(static_cast<std::size_t>(pos.nPoint - 1)).nHeight;   // 20261012 ZJH 图高
        }
        pStore->setCalibFor(pos.strCamera, pos.eRole, scene.trueCalib(pos.nPoint, q), ex);
    }
}

// 20261012 ZJH 在轴位 a 拍点 p 的目标 / 对象 Mark（像素与角度由场景给，相机 = 点号）
AsmMark markAt(AsmVirtualScene& scene, int nPoint, bool bTarget, const qal::Axis3& a) {
    AsmMark m;   // 20261012 ZJH 结果
    scene.markPixel(nPoint, nPoint, bTarget, a, &m.dX, &m.dY, &m.dAngle);
    m.bValid = true;
    m.axis = a;   // 20261012 ZJH 拍照轴位
    m.strPosition = (bTarget ? QStringLiteral("目标%1") : QStringLiteral("对象%1")).arg(nPoint);
    return m;   // 20261012 ZJH 交回
}

// 20261012 ZJH 两点距离（mm）
double dist(const qal::Vec2& a, const qal::Vec2& b) { return std::hypot(a.dX - b.dX, a.dY - b.dY); }

// 20261012 ZJH 相机 k 上像素 (px, py) 的真机台位置 = 世界 − vRc0（worldToPixel 的逆）
qal::Vec2 trueMachineOfPixel(const AsmVirtualScene& scene, int nCam, double dPx, double dPy) {
    const quartz::test::AsmSimCamera& c = scene.vecCam.at(static_cast<std::size_t>(nCam - 1));
    const qal::Vec2 d{(dPx - c.nWidth / 2.0) * c.dScale, (dPy - c.nHeight / 2.0) * c.dScale};   // 20261012 ZJH 相机系偏移（mm）
    return c.vCenterWorld + qal::rotateDeg(d, c.dRotDeg) - scene.vRc0;                          // 20261012 ZJH 转到世界、减零位旋转中心
}

// 20261012 ZJH 找某用途某点号的 Mark（没有返回 nullptr）
const AsmMachineMark* findMark(const AsmMachineScene& s, AsmRole eRole, int nPoint) {
    for (const AsmMachineMark& m : s.vecMarks) {
        if (m.eRole == eRole && m.nPoint == nPoint) return &m;
    }
    return nullptr;
}

// 20261012 ZJH 找某相机某一份的视野（没有返回 nullptr）
const AsmMachineFov* findFov(const AsmMachineScene& s, const QString& strCam, AsmRole eRole) {
    for (const AsmMachineFov& f : s.vecFov) {
        if (f.strCamera == strCam && f.eRole == eRole) return &f;
    }
    return nullptr;
}

// 20261012 ZJH 说明里有没有一条同时含这几个词
bool hasNote(const AsmMachineScene& s, std::initializer_list<QString> lstWords) {
    for (const QString& strNote : s.lstNotes) {
        bool bAll = true;   // 20261012 ZJH 这一条全含
        for (const QString& w : lstWords) bAll = bAll && strNote.contains(w);
        if (bAll) return true;
    }
    return false;
}

// 20261012 ZJH 一份手写标定：H = diag(dSx, dSy)、m、B、Q = 0、φ
qal::CalibInfo handCalib(double dSx, double dSy, const qal::Vec2& vM, const qal::Vec2& vB, double dPhi) {
    qal::CalibInfo info;   // 20261012 ZJH 结果
    info.h.arrH = {dSx, 0.0, 0.0, 0.0, dSy, 0.0, 0.0, 0.0, 1.0};
    info.vBenchImage = vM;
    info.vBenchPlatform = vB;
    info.dImageToPlatformDeg = dPhi;
    info.bValid = true;
    return info;   // 20261012 ZJH 交回
}

// 20261012 ZJH 读 JSON 文件（用例里改盘上内容用）
QJsonObject readJson(const QString& strPath) {
    QFile f(strPath);
    REQUIRE(f.open(QIODevice::ReadOnly));
    return QJsonDocument::fromJson(f.readAll()).object();
}

// 20261012 ZJH 写 JSON 文件
void writeJson(const QString& strPath, const QJsonObject& o) {
    QFile f(strPath);
    REQUIRE(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    f.write(QJsonDocument(o).toJson());
}

}   // namespace

// ============================================================================
// 20261012 ZJH T1 机台系几何核心 + 图幅入标定
// ============================================================================

TEST_CASE("Q8-T1 fov: corners equal true field of view (world - zero rotation center) for N = 1 / 2 / 4; order TL TR BR BL; bench = true position of m") {
    for (int nPoints : {1, 2, 4}) {
        INFO("N = ", nPoints);
        AsmVirtualScene scene;
        scene.vRc0 = qal::Vec2{5.5, -3.25};   // 20261012 ZJH 零位旋转中心不在世界原点：机台系原点要落在它上面
        scene.setupPoints(nPoints, 0.3, -0.2, 0.8);
        const AssemblyDef def = machineDef(nPoints);
        QTemporaryDir dir;
        AsmCalibStore store(dir.path() + QStringLiteral("/calib.json"));
        fillCalib(scene, def, &store, qal::Axis3{1.2, -0.7, 0.4}, true);   // 20261012 ZJH 在非零轴位标（B 与 Q 都参与）
        AsmMachineInput in;
        in.pDef = &def;
        in.pCalib = &store;
        const AsmMachineScene s = asmMachineScene(in);
        REQUIRE(s.vecFov.size() == nPoints);   // 20261012 ZJH 目标沿用对象：每台相机一个视野
        for (int k = 1; k <= nPoints; ++k) {
            INFO("相机", k);
            const AsmMachineFov* pF = findFov(s, cam(k), AsmRole::Object);
            REQUIRE(pF != nullptr);
            CHECK(pF->bHasSize);
            const quartz::test::AsmSimCamera& c = scene.vecCam.at(static_cast<std::size_t>(k - 1));
            const double arrPx[4][2] = {{-0.5, -0.5}, {c.nWidth - 0.5, -0.5}, {c.nWidth - 0.5, c.nHeight - 0.5}, {-0.5, c.nHeight - 0.5}};
            qal::Vec2 vSum;   // 20261012 ZJH 四角之和（核中心）
            for (int i = 0; i < 4; ++i) {
                INFO("角", i);
                CHECK(dist(pF->arrCorner[static_cast<std::size_t>(i)], trueMachineOfPixel(scene, k, arrPx[i][0], arrPx[i][1])) < 1e-9);
                vSum = vSum + pF->arrCorner[static_cast<std::size_t>(i)];
            }
            CHECK(dist(pF->vCenter, qal::Vec2{vSum.dX / 4.0, vSum.dY / 4.0}) < 1e-12);
            CHECK(dist(pF->vBench, c.vCenterWorld - scene.vRc0) < 1e-9);   // 20261012 ZJH m = 图心 → 视野中心那个世界点
            CHECK(pF->lstPositions == QStringList{QStringLiteral("目标%1").arg(k), QStringLiteral("对象%1").arg(k)});
        }
    }
}

TEST_CASE("Q8-T1 mark: same target mark shot at two different axes lands on the same machine point; object mark lands where it was at shot time; angle in platform terms") {
    AsmVirtualScene scene;
    scene.vRc0 = qal::Vec2{5.5, -3.25};
    scene.setupPoints(2, 0.3, -0.2, 0.8);
    const AssemblyDef def = machineDef(2);
    QTemporaryDir dir;
    AsmCalibStore store(dir.path() + QStringLiteral("/calib.json"));
    fillCalib(scene, def, &store, qal::Axis3{1.2, -0.7, 0.4}, true);
    for (const qal::Axis3& a : {qal::Axis3{0.0, 0.0, 0.0}, qal::Axis3{2.5, -1.5, 0.7}}) {
        INFO("轴位 ", a.dX, " ", a.dY, " ", a.dD);
        AsmVarsData v;
        for (int p = 1; p <= 2; ++p) {
            v.mapTargets.insert(p, markAt(scene, p, true, a));
            v.mapObjects.insert(p, markAt(scene, p, false, a));
        }
        AsmMachineInput in;
        in.pDef = &def;
        in.pCalib = &store;
        in.pVars = &v;
        const AsmMachineScene s = asmMachineScene(in);
        REQUIRE(s.vecMarks.size() == 4);
        // 20261012 ZJH 顺序：目标在前、对象在后，各按点号升序
        CHECK(s.vecMarks[0].eRole == AsmRole::Target);
        CHECK(s.vecMarks[0].nPoint == 1);
        CHECK(s.vecMarks[1].nPoint == 2);
        CHECK(s.vecMarks[2].eRole == AsmRole::Object);
        CHECK(s.vecMarks[2].nPoint == 1);
        for (int p = 1; p <= 2; ++p) {
            INFO("点", p);
            const AsmMachineMark* pT = findMark(s, AsmRole::Target, p);
            const AsmMachineMark* pO = findMark(s, AsmRole::Object, p);
            REQUIRE(pT != nullptr);
            REQUIRE(pO != nullptr);
            CHECK(dist(pT->vPos, scene.vecTarget.at(static_cast<std::size_t>(p - 1)) - scene.vRc0) < 1e-9);
            CHECK(std::fabs(pT->dDeg - scene.vecTargetDeg.at(static_cast<std::size_t>(p - 1))) < 1e-9);
            CHECK(dist(pO->vPos, scene.objectWorld(p, a) - scene.vRc0) < 1e-9);
            CHECK(std::fabs(pO->dDeg - scene.objectDeg(p, a)) < 1e-9);
            CHECK(pT->strPosition == QStringLiteral("目标%1").arg(p));
            CHECK(pO->strPosition == QStringLiteral("对象%1").arg(p));
        }
    }
}

TEST_CASE("Q8-T1 mark: mirrored calibration (det H < 0) negates the image angle first, same as the pipeline; plain one keeps it") {
    const AssemblyDef def = machineDef(1);
    for (bool bMirror : {false, true}) {
        INFO("镜像 ", bMirror);
        QTemporaryDir dir;
        AsmCalibStore store(dir.path() + QStringLiteral("/calib.json"));
        const qal::CalibInfo info = handCalib(0.01, bMirror ? -0.01 : 0.01, qal::Vec2{100.0, 100.0}, qal::Vec2{1.0, 2.0}, 10.0);
        store.setCalibFor(cam(1), AsmRole::Target, info);
        store.setCalibFor(cam(1), AsmRole::Object, info);
        AsmVarsData v;
        AsmMark m;
        m.bValid = true;
        m.dX = 100.0;
        m.dY = 100.0;
        m.dAngle = 30.0;
        v.mapTargets.insert(1, m);
        AsmMachineInput in;
        in.pDef = &def;
        in.pCalib = &store;
        in.pVars = &v;
        const AsmMachineScene s = asmMachineScene(in);
        const AsmMachineMark* pT = findMark(s, AsmRole::Target, 1);
        REQUIRE(pT != nullptr);
        CHECK(dist(pT->vPos, qal::Vec2{1.0, 2.0}) < 1e-12);   // 20261012 ZJH u = m：落在 B（Q = 0）
        CHECK(pT->dDeg == (bMirror ? -20.0 : 40.0));          // 20261012 ZJH 镜像 φ − θ_img；不镜像 θ_img + φ
    }
}

TEST_CASE("Q8-T1 baseline: same-role marks joined by ascending point number; 2 points one line, 3 or more closed; missing point skipped; length in mm") {
    AsmVirtualScene scene;
    scene.setupPoints(4, 0.3, -0.2, 0.8);   // 20261012 ZJH 目标在 60 × 40 矩形四角：(−30,−20) (30,−20) (30,20) (−30,20)
    const AssemblyDef def4 = machineDef(4);
    QTemporaryDir dir;
    AsmCalibStore store(dir.path() + QStringLiteral("/calib.json"));
    fillCalib(scene, def4, &store, qal::Axis3{}, true);
    AsmVarsData v;
    for (int p = 1; p <= 4; ++p) {
        v.mapTargets.insert(p, markAt(scene, p, true, qal::Axis3{}));
        v.mapObjects.insert(p, markAt(scene, p, false, qal::Axis3{}));
    }
    AsmMachineInput in;
    in.pDef = &def4;
    in.pCalib = &store;
    in.pVars = &v;
    {
        const AsmMachineScene s = asmMachineScene(in);
        REQUIRE(s.vecBaselines.size() == 8);   // 20261012 ZJH 目标四条 + 对象四条（首尾相连）
        const int arrPair[4][2] = {{1, 2}, {2, 3}, {3, 4}, {4, 1}};
        const double arrLen[4] = {60.0, 40.0, 60.0, 40.0};
        for (int i = 0; i < 8; ++i) {
            INFO("基线", i);
            const AsmMachineBaseline& b = s.vecBaselines[i];
            CHECK(b.eRole == (i < 4 ? AsmRole::Target : AsmRole::Object));   // 20261012 ZJH 目标在前
            CHECK(b.nFrom == arrPair[i % 4][0]);
            CHECK(b.nTo == arrPair[i % 4][1]);
            CHECK(std::fabs(b.dLengthMm - arrLen[i % 4]) < 1e-9);            // 20261012 ZJH 对象是刚体位移：长度不变
            CHECK(std::fabs(b.dLengthMm - dist(b.vA, b.vB)) < 1e-12);
            CHECK(dist(b.vA, findMark(s, b.eRole, b.nFrom)->vPos) == 0.0);
            CHECK(dist(b.vB, findMark(s, b.eRole, b.nTo)->vPos) == 0.0);
        }
    }
    {
        AsmVarsData v3 = v;   // 20261012 ZJH 目标 3 没拍到：1–2、2–4、4–1
        v3.mapTargets[3].bValid = false;
        v3.mapObjects.clear();
        in.pVars = &v3;
        const AsmMachineScene s = asmMachineScene(in);
        REQUIRE(s.vecBaselines.size() == 3);
        CHECK(s.vecBaselines[1].nFrom == 2);
        CHECK(s.vecBaselines[1].nTo == 4);
        CHECK(std::fabs(s.vecBaselines[1].dLengthMm - std::hypot(60.0, 40.0)) < 1e-9);
        CHECK(s.vecBaselines[2].nFrom == 4);
        CHECK(s.vecBaselines[2].nTo == 1);
    }
    {
        AsmVarsData v2;   // 20261012 ZJH 两点：只一条（不首尾重复）
        v2.mapTargets.insert(1, v.mapTargets.value(1));
        v2.mapTargets.insert(2, v.mapTargets.value(2));
        in.pVars = &v2;
        const AsmMachineScene s = asmMachineScene(in);
        REQUIRE(s.vecBaselines.size() == 1);
        CHECK(std::fabs(s.vecBaselines[0].dLengthMm - 60.0) < 1e-9);
    }
}

TEST_CASE("Q8-T1 rotation center: zero position is the origin; last shot axis a (XY not zero) gives s*a; only D moved or a = 0 gives none") {
    const AssemblyDef def = machineDef(1);   // 20261012 ZJH 缺省轴向 (+1, −1, −1)
    AsmVarsData v;
    AsmMachineInput in;
    in.pDef = &def;
    in.pVars = &v;
    v.axisCurrent = qal::Axis3{2.0, 3.0, 0.5};
    AsmMachineScene s = asmMachineScene(in);
    CHECK(s.bHasRotNow);
    CHECK(dist(s.vRotNow, qal::Vec2{2.0, -3.0}) == 0.0);   // 20261012 ZJH s⊙a：Y 轴向 −1
    AssemblyDef defUvw = def;                              // 20261012 ZJH UVW / θXY 的逻辑轴向恒 +1
    defUvw.platform.sign = qal::AxisSign{1, 1, 1};
    in.pDef = &defUvw;
    s = asmMachineScene(in);
    CHECK(dist(s.vRotNow, qal::Vec2{2.0, 3.0}) == 0.0);
    in.pDef = &def;
    v.axisCurrent = qal::Axis3{2.0, 0.0, 0.0};   // 20261012 ZJH 只动了 X（评审 T-3）
    s = asmMachineScene(in);
    CHECK(s.bHasRotNow);
    CHECK(dist(s.vRotNow, qal::Vec2{2.0, 0.0}) == 0.0);
    v.axisCurrent = qal::Axis3{0.0, 3.0, 0.0};   // 20261012 ZJH 只动了 Y
    s = asmMachineScene(in);
    CHECK(s.bHasRotNow);
    CHECK(dist(s.vRotNow, qal::Vec2{0.0, -3.0}) == 0.0);
    {
        AssemblyDef defDxy = def;   // 20261012 ZJH θXY：转台中心固定在机座（原点），不画随轴走的虚拟中心（评审 A-M5）
        defDxy.stage.eKind = qal::StageKind::Dxy;
        defDxy.platform.sign = qal::AxisSign{1, 1, 1};
        in.pDef = &defDxy;
        v.axisCurrent = qal::Axis3{2.0, 3.0, 0.5};
        s = asmMachineScene(in);
        CHECK_FALSE(s.bHasRotNow);
        in.pDef = &def;
    }
    v.axisCurrent = qal::Axis3{0.0, 0.0, 0.5};   // 20261012 ZJH 只转了 D：旋转中心没动
    s = asmMachineScene(in);
    CHECK_FALSE(s.bHasRotNow);
    v.axisCurrent = qal::Axis3{};
    s = asmMachineScene(in);
    CHECK_FALSE(s.bHasRotNow);
}

TEST_CASE("Q8-T1 fov: target sharing the object calibration draws one box; a different target calibration draws a second; target-only camera draws the target one") {
    AsmVirtualScene scene;
    scene.setupPoints(3, 0.3, -0.2, 0.8);
    const AssemblyDef def = machineDef(3);
    QTemporaryDir dir;
    AsmCalibStore store(dir.path() + QStringLiteral("/calib.json"));
    AsmCalibExtra ex;
    ex.nImageW = 2448;
    ex.nImageH = 2048;
    // 20261012 ZJH 相机1：目标沿用对象（逐数相同）
    store.setCalibFor(cam(1), AsmRole::Object, scene.trueCalib(1, qal::Axis3{}), ex);
    store.setCalibFor(cam(1), AsmRole::Target, scene.trueCalib(1, qal::Axis3{}), ex);
    // 20261012 ZJH 相机2：目标另标（B 差 0.1 mm）
    qal::CalibInfo tar2 = scene.trueCalib(2, qal::Axis3{});
    tar2.vBenchPlatform.dX += 0.1;
    store.setCalibFor(cam(2), AsmRole::Object, scene.trueCalib(2, qal::Axis3{}), ex);
    store.setCalibFor(cam(2), AsmRole::Target, tar2, ex);
    // 20261012 ZJH 相机3：只有目标那份
    store.setCalibFor(cam(3), AsmRole::Target, scene.trueCalib(3, qal::Axis3{}), ex);
    AsmMachineInput in;
    in.pDef = &def;
    in.pCalib = &store;
    const AsmMachineScene s = asmMachineScene(in);
    REQUIRE(s.vecFov.size() == 4);
    CHECK(s.vecFov[0].strCamera == cam(1));
    CHECK(s.vecFov[0].eRole == AsmRole::Object);
    CHECK(s.vecFov[0].lstPositions == QStringList{QStringLiteral("目标1"), QStringLiteral("对象1")});
    CHECK(s.vecFov[1].strCamera == cam(2));
    CHECK(s.vecFov[1].eRole == AsmRole::Object);
    CHECK(s.vecFov[1].lstPositions == QStringList{QStringLiteral("对象2")});
    CHECK(s.vecFov[2].strCamera == cam(2));
    CHECK(s.vecFov[2].eRole == AsmRole::Target);
    CHECK(s.vecFov[2].lstPositions == QStringList{QStringLiteral("目标2")});
    CHECK(std::fabs(s.vecFov[2].vBench.dX - s.vecFov[1].vBench.dX - 0.1) < 1e-9);   // 20261012 ZJH 目标框是按目标那份算的
    CHECK(s.vecFov[3].strCamera == cam(3));
    CHECK(s.vecFov[3].eRole == AsmRole::Target);
    CHECK(s.vecFov[3].lstPositions == QStringList{QStringLiteral("目标3")});
    CHECK(hasNote(s, {cam(3), QStringLiteral("对象")}));   // 20261012 ZJH 相机3 缺对象那份：点名
}

TEST_CASE("Q8-T1 notes: camera without calibration named; calibration without image size gives bench point only; mark whose calibration is missing not drawn and named; no marks yet said") {
    AsmVirtualScene scene;
    scene.vRc0 = qal::Vec2{5.5, -3.25};
    scene.setupPoints(2, 0.3, -0.2, 0.8);
    const AssemblyDef def = machineDef(2);
    QTemporaryDir dir;
    AsmCalibStore store(dir.path() + QStringLiteral("/calib.json"));
    store.setCalibFor(cam(1), AsmRole::Object, scene.trueCalib(1, qal::Axis3{}));   // 20261012 ZJH 相机1：老标定没有图幅
    store.setCalibFor(cam(1), AsmRole::Target, scene.trueCalib(1, qal::Axis3{}));
    AsmMachineInput in;
    in.pDef = &def;
    in.pCalib = &store;
    {
        const AsmMachineScene s = asmMachineScene(in);   // 20261012 ZJH 没给引擎变量
        REQUIRE(s.vecFov.size() == 1);
        const AsmMachineFov& f = s.vecFov[0];
        CHECK_FALSE(f.bHasSize);
        CHECK(dist(f.vBench, scene.vecCam[0].vCenterWorld - scene.vRc0) < 1e-9);
        CHECK(dist(f.vCenter, f.vBench) == 0.0);   // 20261012 ZJH 没图幅：中心取基准点
        CHECK(hasNote(s, {cam(1), QStringLiteral("图幅")}));
        CHECK(hasNote(s, {cam(2), QStringLiteral("没有标定")}));
        CHECK(hasNote(s, {QStringLiteral("还没有拍到 Mark")}));
    }
    {
        AsmVarsData v;
        v.mapTargets.insert(1, markAt(scene, 1, true, qal::Axis3{}));
        v.mapTargets.insert(2, markAt(scene, 2, true, qal::Axis3{}));
        in.pVars = &v;
        const AsmMachineScene s = asmMachineScene(in);
        REQUIRE(s.vecMarks.size() == 1);   // 20261012 ZJH 目标 2 的相机没标定：不画
        CHECK(s.vecMarks[0].nPoint == 1);
        CHECK(hasNote(s, {QStringLiteral("点 2"), QStringLiteral("目标"), QStringLiteral("Mark")}));
        CHECK_FALSE(hasNote(s, {QStringLiteral("还没有拍到 Mark")}));
    }
    {
        AsmMachineInput none;   // 20261012 ZJH 没给定义：只出一条说明
        const AsmMachineScene s = asmMachineScene(none);
        CHECK(s.vecFov.isEmpty());
        CHECK(s.lstNotes.size() == 1);
    }
}

TEST_CASE("Q8-T1 calib image size: optional key size round-trips; unknown size writes no key and reads 0; bad values make the file bad") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strFile = dir.path() + QStringLiteral("/装配1/calib.json");
    const qal::CalibInfo info = handCalib(0.01, 0.01, qal::Vec2{1224.0, 1024.0}, qal::Vec2{3.0, -4.0}, 0.5);
    {
        AsmCalibStore store(strFile);
        QString strWarn, strErr;
        REQUIRE(store.load(&strWarn));
        AsmCalibExtra ex;
        ex.nImageW = 2448;
        ex.nImageH = 2048;
        store.setCalibFor(cam(1), AsmRole::Object, info, ex);
        store.setCalibFor(cam(2), AsmRole::Object, info);   // 20261012 ZJH 没有图幅
        REQUIRE_MESSAGE(store.save(&strErr), strErr.toStdString());
    }
    const QJsonObject oFile = readJson(strFile);
    const QJsonObject oCalibs = oFile.value(QStringLiteral("calibs")).toObject();
    const QJsonArray arrSize = oCalibs.value(cam(1) + QStringLiteral("/object")).toObject().value(QStringLiteral("size")).toArray();
    REQUIRE(arrSize.size() == 2);
    CHECK(arrSize.at(0).toDouble() == 2448.0);
    CHECK(arrSize.at(1).toDouble() == 2048.0);
    CHECK_FALSE(oCalibs.value(cam(2) + QStringLiteral("/object")).toObject().contains(QStringLiteral("size")));
    {
        AsmCalibStore again(strFile);
        QString strWarn;
        REQUIRE(again.load(&strWarn));
        CHECK(strWarn.isEmpty());
        AsmCalibExtra got;
        REQUIRE(again.extraFor(cam(1), AsmRole::Object, &got));
        CHECK(got.nImageW == 2448);
        CHECK(got.nImageH == 2048);
        REQUIRE(again.extraFor(cam(2), AsmRole::Object, &got));
        CHECK(got.nImageW == 0);
        CHECK(got.nImageH == 0);
    }
    {
        AsmCalibStore wide(dir.path() + QStringLiteral("/wide/calib.json"));   // 20261012 ZJH 范围外的图幅（线扫拼图）不写：读回来就是不知道
        AsmCalibExtra exWide;
        exWide.nImageW = 16384;
        exWide.nImageH = 1200000;
        wide.setCalibFor(cam(1), AsmRole::Object, info, exWide);
        QString strErrWide;
        REQUIRE_MESSAGE(wide.save(&strErrWide), strErrWide.toStdString());
        const QJsonObject oWide = readJson(dir.path() + QStringLiteral("/wide/calib.json"));
        CHECK_FALSE(oWide.value(QStringLiteral("calibs")).toObject().value(cam(1) + QStringLiteral("/object")).toObject().contains(QStringLiteral("size")));
    }
    // 20261012 ZJH 坏值：0、负、非整数、过大、长度不对、不是数组 → 只当「不知道」（0），这份标定与别的相机照常读进来（评审 A-M2）
    const QJsonValue arrBad[] = {QJsonArray{0, 2048}, QJsonArray{2448, -1}, QJsonArray{2448.5, 2048}, QJsonArray{2448, 2000000},
                                 QJsonArray{2448}, QJsonValue(QStringLiteral("2448x2048"))};
    for (const QJsonValue& vBad : arrBad) {
        INFO(QString::fromUtf8(QJsonDocument(QJsonObject{{QStringLiteral("v"), vBad}}).toJson(QJsonDocument::Compact)).toStdString());
        QJsonObject oBadCalibs = oCalibs;
        QJsonObject oEntry = oBadCalibs.value(cam(1) + QStringLiteral("/object")).toObject();
        oEntry.insert(QStringLiteral("size"), vBad);
        oBadCalibs.insert(cam(1) + QStringLiteral("/object"), oEntry);
        QJsonObject oBadFile = oFile;
        oBadFile.insert(QStringLiteral("calibs"), oBadCalibs);
        const QString strBad = dir.path() + QStringLiteral("/bad/calib.json");
        QDir().mkpath(dir.path() + QStringLiteral("/bad"));
        writeJson(strBad, oBadFile);
        AsmCalibStore bad(strBad);
        QString strWarn;
        REQUIRE(bad.load(&strWarn));
        CHECK(strWarn.isEmpty());
        CHECK(bad.keys().size() == 2);
        AsmCalibExtra gotBad;
        REQUIRE(bad.extraFor(cam(1), AsmRole::Object, &gotBad));
        CHECK(gotBad.nImageW == 0);
        CHECK(gotBad.nImageH == 0);
        QFile::remove(strBad);
        QFile::remove(strBad + QStringLiteral(".bad"));
    }
}

TEST_CASE("Q8-T1 calibrate action: image size taken during the walk is kept in the extra of both roles and survives save / reload") {
    quartz::test::AsmStepRig rig(2);
    rig.setParams(trunk::kCalibWalk, {{QStringLiteral("settleMs"), 0}});   // 20261012 ZJH 用例不等平台稳定
    for (const AsmPosition& p : rig.def.vecPositions) rig.pRt->calib().setCalibFor(p.strCamera, p.eRole, qal::CalibInfo());   // 20261012 ZJH 从没标定起
    const quartz::vision::RunReport rep = rig.run(AsmAction::Calibrate);
    REQUIRE(rep.bOk);
    AsmCalibStore again(rig.pRt->calib().filePath());
    QString strWarn;
    REQUIRE(again.load(&strWarn));
    for (int p = 1; p <= 2; ++p) {
        for (AsmRole eRole : {AsmRole::Object, AsmRole::Target}) {
            INFO("相机", p, " 用途 ", static_cast<int>(eRole));
            AsmCalibExtra ex;
            REQUIRE(rig.pRt->calib().extraFor(cam(p), eRole, &ex));
            CHECK(ex.nImageW == 2448);
            CHECK(ex.nImageH == 2048);
            REQUIRE(again.extraFor(cam(p), eRole, &ex));
            CHECK(ex.nImageW == 2448);
            CHECK(ex.nImageH == 2048);
        }
    }
}

TEST_CASE("Q8-T1 live: marks the trunk wrote into the engine variables (shoot target, shoot object) land on their true machine positions") {
    quartz::test::AsmStepRig rig(2);
    REQUIRE(rig.run(AsmAction::Target).bOk);
    REQUIRE(rig.run(AsmAction::Object).bOk);
    const AsmVarsData v = rig.pRt->vars().snapshot();
    AsmMachineInput in;
    in.pDef = &rig.def;
    in.pCalib = &rig.pRt->calib();
    in.pVars = &v;
    const AsmMachineScene s = asmMachineScene(in);
    REQUIRE(s.vecMarks.size() == 4);
    for (int p = 1; p <= 2; ++p) {
        INFO("点", p);
        CHECK(dist(findMark(s, AsmRole::Target, p)->vPos, rig.scene.vecTarget.at(static_cast<std::size_t>(p - 1)) - rig.scene.vRc0) < 1e-6);
        CHECK(dist(findMark(s, AsmRole::Object, p)->vPos, rig.scene.objectWorld(p, v.mapObjects.value(p).axis) - rig.scene.vRc0) < 1e-6);
    }
}

TEST_CASE("Q8-T1 bounds: field of view corners, marks and the origin are inside; a scene with nothing but the origin returns false") {
    AsmMachineScene s;
    qal::Vec2 vMin, vMax;
    CHECK_FALSE(asmMachineBounds(s, &vMin, &vMax));
    AsmMachineFov f;   // 20261012 ZJH 一个 10 × 8 的视野
    f.bHasSize = true;
    f.arrCorner = {qal::Vec2{0.0, 0.0}, qal::Vec2{10.0, 0.0}, qal::Vec2{10.0, 8.0}, qal::Vec2{0.0, 8.0}};
    s.vecFov.push_back(f);
    AsmMachineMark m;   // 20261012 ZJH 视野外的一个 Mark
    m.vPos = qal::Vec2{-5.0, 12.0};
    s.vecMarks.push_back(m);
    REQUIRE(asmMachineBounds(s, &vMin, &vMax));
    CHECK(vMin.dX == -5.0);
    CHECK(vMin.dY == 0.0);
    CHECK(vMax.dX == 10.0);
    CHECK(vMax.dY == 12.0);
    AsmMachineScene s2;   // 20261012 ZJH 没图幅的视野只算基准点
    AsmMachineFov f2;
    f2.vBench = qal::Vec2{3.0, 4.0};
    f2.vCenter = f2.vBench;
    s2.vecFov.push_back(f2);
    REQUIRE(asmMachineBounds(s2, &vMin, &vMax));
    CHECK(vMin.dX == 0.0);   // 20261012 ZJH 原点（零位旋转中心）恒画、恒在包围盒里
    CHECK(vMin.dY == 0.0);
    CHECK(vMax.dX == 3.0);
    CHECK(vMax.dY == 4.0);
}

// ============================================================================
// 20261012 ZJH T2 运控平台、机械手与机台设置
// ============================================================================

namespace {

// 20261012 ZJH 找某名字的轴（没有返回 nullptr）
const AsmMachineAxis* findAxis(const AsmMachineScene& s, const QString& strName) {
    for (const AsmMachineAxis& a : s.vecAxes) {
        if (a.strName == strName) return &a;
    }
    return nullptr;
}

// 20261012 ZJH 两个向量逐分量相等
bool sameVec(const qal::Vec2& a, const qal::Vec2& b) { return a.dX == b.dX && a.dY == b.dY; }

}   // namespace

TEST_CASE("Q8-T2 machine def json: default writes no machine key; dxf-only / robot-only write only their part; round-trip equal; wrong types named with full path") {
    AssemblyDef d;
    CHECK(d.machine.isDefault());
    CHECK_FALSE(d.toJson().contains(QStringLiteral("machine")));   // 20261012 ZJH 缺省不写：老方案存一次不多一个键
    AssemblyDef d1;   // 20261012 ZJH 只有工件外形
    d1.machine.strDxfFile = QStringLiteral("workpiece.dxf");
    d1.machine.strDxfSource = QStringLiteral("中框.dxf");
    d1.machine.bDxfFollow = false;
    d1.machine.dDxfX = 12.5;
    d1.machine.dDxfY = -3.25;
    d1.machine.dDxfDeg = 90.0;
    CHECK_FALSE(d1.machine.isDefault());
    const QJsonObject o1 = d1.toJson().value(QStringLiteral("machine")).toObject();
    CHECK(o1.contains(QStringLiteral("dxf")));
    CHECK_FALSE(o1.contains(QStringLiteral("robot")));
    AssemblyDef r1;
    QString strErr;
    REQUIRE_MESSAGE(AssemblyDef::fromJson(d1.toJson(), &r1, &strErr), strErr.toStdString());
    CHECK(r1.machine == d1.machine);
    CHECK_FALSE(r1.extra.contains(QStringLiteral("machine")));   // 20261012 ZJH 认识的键不进 extra
    AssemblyDef d2;   // 20261012 ZJH 只有机械手范围
    d2.machine.bRobot = true;
    d2.machine.dRobotX = 400.0;
    d2.machine.dRobotY = -50.0;
    d2.machine.dRobotRMin = 120.0;
    d2.machine.dRobotRMax = 650.0;
    const QJsonObject o2 = d2.toJson().value(QStringLiteral("machine")).toObject();
    CHECK(o2.contains(QStringLiteral("robot")));
    CHECK_FALSE(o2.contains(QStringLiteral("dxf")));
    AssemblyDef r2;
    REQUIRE_MESSAGE(AssemblyDef::fromJson(d2.toJson(), &r2, &strErr), strErr.toStdString());
    CHECK(r2.machine == d2.machine);
    // 20261012 ZJH 写法不对：点名到完整路径
    struct Bad {
        const char* pJson;
        const char* pKey;
    };
    const Bad arrBad[] = {
        {R"js({"machine": 5})js", "machine"},
        {R"js({"machine": {"dxf": 1}})js", "machine.dxf"},
        {R"js({"machine": {"dxf": {"x": "a"}}})js", "machine.dxf.x"},
        {R"js({"machine": {"dxf": {"follow": 1}}})js", "machine.dxf.follow"},
        {R"js({"machine": {"dxf": {"file": 3}}})js", "machine.dxf.file"},
        {R"js({"machine": {"robot": []}})js", "machine.robot"},
        {R"js({"machine": {"robot": {"on": 1}}})js", "machine.robot.on"},
        {R"js({"machine": {"robot": {"rMax": true}}})js", "machine.robot.rMax"},
    };
    // 20261012 ZJH Q8 评审 A-I3：只管显示的段写错了不能让工位装不上——定义照样读成、machine 取缺省、原因点名、原值原样往返
    for (const Bad& b : arrBad) {
        INFO(b.pJson);
        const QJsonObject oIn = QJsonDocument::fromJson(QByteArray(b.pJson)).object();
        AssemblyDef got;
        QString strBadErr;
        REQUIRE_MESSAGE(AssemblyDef::fromJson(oIn, &got, &strBadErr), strBadErr.toStdString());
        CHECK(got.machine.isDefault());
        CHECK(got.strMachineErr.contains(QString::fromLatin1(b.pKey)));
        CHECK(got.toJson().value(QStringLiteral("machine")) == oIn.value(QStringLiteral("machine")));   // 20261012 ZJH 原值原样写回
    }
    AssemblyDef okDef;   // 20261012 ZJH 读得好的没有原因
    REQUIRE(AssemblyDef::fromJson(d2.toJson(), &okDef, &strErr));
    CHECK(okDef.strMachineErr.isEmpty());
}

TEST_CASE("Q8-T2 machine def validate: finite numbers, 0 <= rMin < rMax <= 5000, |x| |y| <= 100000, |deg| <= 360, bare file name") {
    AsmMachineDef ok;   // 20261012 ZJH 合法的一份（含边界值）
    ok.strDxfFile = QStringLiteral("workpiece.dxf");
    ok.bRobot = true;
    ok.dRobotRMin = 0.0;
    ok.dRobotRMax = 5000.0;
    ok.dRobotX = -100000.0;
    ok.dDxfX = 100000.0;
    ok.dDxfDeg = -360.0;
    QString strErr;
    CHECK_MESSAGE(ok.validate(&strErr), strErr.toStdString());
    CHECK(AsmMachineDef().validate(&strErr));
    struct Case {
        const char* pName;
        std::function<void(AsmMachineDef&)> fn;
    };
    const Case arrCase[] = {
        {"rMax NaN", [](AsmMachineDef& m) { m.dRobotRMax = std::nan(""); }},
        {"rMin < 0", [](AsmMachineDef& m) { m.dRobotRMin = -0.5; }},
        {"rMin = rMax", [](AsmMachineDef& m) { m.dRobotRMin = 5000.0; }},
        {"rMax > 5000", [](AsmMachineDef& m) { m.dRobotRMax = 5000.5; }},
        {"robot x inf", [](AsmMachineDef& m) { m.dRobotX = std::numeric_limits<double>::infinity(); }},
        {"robot y too far", [](AsmMachineDef& m) { m.dRobotY = 100000.5; }},
        {"dxf x too far", [](AsmMachineDef& m) { m.dDxfX = 100000.5; }},
        {"dxf y NaN", [](AsmMachineDef& m) { m.dDxfY = std::nan(""); }},
        {"dxf deg > 360", [](AsmMachineDef& m) { m.dDxfDeg = 360.5; }},
        {"file with slash", [](AsmMachineDef& m) { m.strDxfFile = QStringLiteral("a/b.dxf"); }},
        {"file with backslash", [](AsmMachineDef& m) { m.strDxfFile = QStringLiteral("a\\b.dxf"); }},
        {"file dotdot", [](AsmMachineDef& m) { m.strDxfFile = QStringLiteral(".."); }},
        {"file colon", [](AsmMachineDef& m) { m.strDxfFile = QStringLiteral("C:x.dxf"); }},
        {"file dot", [](AsmMachineDef& m) { m.strDxfFile = QStringLiteral("."); }},
    };
    for (const Case& c : arrCase) {
        INFO(c.pName);
        AsmMachineDef m = ok;
        c.fn(m);
        strErr.clear();
        CHECK_FALSE(m.validate(&strErr));
        CHECK_FALSE(strErr.isEmpty());
    }
}

TEST_CASE("Q8-T2 setAssemblyMachine: stored and dirty; same settings not dirty; missing / plain station or invalid settings rejected and solution untouched") {
    quartz::vision::Solution sol = quartz::vision::Solution::makeEmpty(QStringLiteral("机台设置"));
    quartz::vision::StationDef st;   // 20261012 ZJH 装配工位
    st.strName = QStringLiteral("装配1");
    storeAssemblyDef(&st, AssemblyDef());
    sol.stations.push_back(st);
    quartz::vision::StationDef plain;   // 20261012 ZJH 普通工位
    plain.strName = QStringLiteral("检测A");
    sol.stations.push_back(plain);
    sol.clearDirty();
    AsmMachineDef m;
    m.bRobot = true;
    m.dRobotRMax = 700.0;
    QString strErr;
    REQUIRE_MESSAGE(setAssemblyMachine(&sol, QStringLiteral("装配1"), m, &strErr), strErr.toStdString());
    AssemblyDef got;
    REQUIRE(assemblyDefOf(*sol.station(QStringLiteral("装配1")), &got, &strErr));
    CHECK(got.machine == m);
    CHECK(sol.isDirty());
    sol.clearDirty();
    CHECK(setAssemblyMachine(&sol, QStringLiteral("装配1"), m, &strErr));   // 20261012 ZJH 没变：成功但不置脏
    CHECK_FALSE(sol.isDirty());
    AsmMachineDef bad = m;   // 20261012 ZJH 内径比外径大
    bad.dRobotRMin = 800.0;
    strErr.clear();
    CHECK_FALSE(setAssemblyMachine(&sol, QStringLiteral("装配1"), bad, &strErr));
    CHECK_FALSE(strErr.isEmpty());
    CHECK_FALSE(setAssemblyMachine(&sol, QStringLiteral("检测A"), m, &strErr));     // 20261012 ZJH 不是装配工位
    CHECK_FALSE(setAssemblyMachine(&sol, QStringLiteral("没有这个"), m, &strErr));   // 20261012 ZJH 工位不在
    CHECK_FALSE(setAssemblyMachine(nullptr, QStringLiteral("装配1"), m, &strErr));  // 20261012 ZJH 没给方案
    CHECK_FALSE(sol.isDirty());
    REQUIRE(assemblyDefOf(*sol.station(QStringLiteral("装配1")), &got, &strErr));
    CHECK(got.machine == m);
    CHECK_FALSE(quartz::vision::isAssemblyStation(*sol.station(QStringLiteral("检测A"))));   // 20261012 ZJH 普通工位没被写成装配工位
}

TEST_CASE("Q8-T2 stage XYtheta / thetaXY: X and Y arrows at the origin along the axis signs; the angle axis carries its turn sign; no table") {
    AssemblyDef d;   // 20261012 ZJH XYθ，逻辑轴向缺省 (+1, −1, −1)
    AsmMachineInput in;
    in.pDef = &d;
    AsmMachineScene s = asmMachineScene(in);
    CHECK(s.eStage == qal::StageKind::Xyd);
    REQUIRE(s.vecAxes.size() == 3);
    const AsmMachineAxis* pX = findAxis(s, QStringLiteral("X"));
    const AsmMachineAxis* pY = findAxis(s, QStringLiteral("Y"));
    const AsmMachineAxis* pD = findAxis(s, QStringLiteral("D"));
    REQUIRE(pX != nullptr);
    REQUIRE(pY != nullptr);
    REQUIRE(pD != nullptr);
    CHECK(sameVec(pX->vAt, qal::Vec2{}));
    CHECK(sameVec(pX->vDir, qal::Vec2{1.0, 0.0}));
    CHECK_FALSE(pX->bAngle);
    CHECK(sameVec(pY->vDir, qal::Vec2{0.0, -1.0}));   // 20261012 ZJH Y 轴向 −1
    CHECK(pD->bAngle);
    CHECK(pD->nSign == -1);                            // 20261012 ZJH D 轴向 −1：正向逆时针
    CHECK(sameVec(pD->vDir, qal::Vec2{}));
    CHECK(s.vecTable.isEmpty());
    {
        AssemblyDef dRev = d;   // 20261012 ZJH 评审 T-1：XYθ 轴向反过来（与 dxySign 缺省不同），箭头跟着 platform.sign 反
        dRev.platform.sign = qal::AxisSign{-1, 1, 1};
        in.pDef = &dRev;
        const AsmMachineScene sRev = asmMachineScene(in);
        REQUIRE(findAxis(sRev, QStringLiteral("X")) != nullptr);
        CHECK(sameVec(findAxis(sRev, QStringLiteral("X"))->vDir, qal::Vec2{-1.0, 0.0}));
        CHECK(sameVec(findAxis(sRev, QStringLiteral("Y"))->vDir, qal::Vec2{0.0, 1.0}));
        CHECK(findAxis(sRev, QStringLiteral("D"))->nSign == 1);
        in.pDef = &d;
    }
    AssemblyDef dd;   // 20261012 ZJH θXY：物理轴向在 dxySign
    dd.stage.eKind = qal::StageKind::Dxy;
    dd.stage.dxySign = qal::AxisSign{-1, 1, 1};
    dd.platform.sign = qal::AxisSign{1, 1, 1};
    in.pDef = &dd;
    s = asmMachineScene(in);
    CHECK(s.eStage == qal::StageKind::Dxy);
    REQUIRE(s.vecAxes.size() == 3);
    REQUIRE(findAxis(s, QStringLiteral("X")) != nullptr);
    REQUIRE(findAxis(s, QStringLiteral("Y")) != nullptr);
    REQUIRE(findAxis(s, QStringLiteral("θ")) != nullptr);
    CHECK(sameVec(findAxis(s, QStringLiteral("X"))->vDir, qal::Vec2{-1.0, 0.0}));
    CHECK(sameVec(findAxis(s, QStringLiteral("Y"))->vDir, qal::Vec2{0.0, 1.0}));
    CHECK(findAxis(s, QStringLiteral("θ"))->bAngle);
    CHECK(findAxis(s, QStringLiteral("θ"))->nSign == 1);
}

TEST_CASE("Q8-T2 stage UVW: link points y flipped into platform terms, names in axis order, X-class (sigma, 0) and Y-class (0, -sigma), table = link bounding box; three layouts") {
    struct Layout {
        qal::UvwLayout eLayout;
        std::vector<bool> vecAlongX;   // 20261012 ZJH 各轴是不是 X 类（轴序）
    };
    const Layout arrLayout[] = {
        {qal::UvwLayout::X1X2Y, {true, true, false}},
        {qal::UvwLayout::XY1Y2, {true, false, false}},
        {qal::UvwLayout::X1X2Y1Y2, {true, true, false, false}},
    };
    for (const Layout& L : arrLayout) {
        INFO("构型 ", static_cast<int>(L.eLayout));
        AssemblyDef d;
        d.stage.eKind = qal::StageKind::Uvw;
        d.stage.uvw = qal::uvwDefaultParam(L.eLayout);
        d.stage.uvw.arrAxis[1].nSigma = -1;   // 20261012 ZJH 第二根轴反向
        d.platform.sign = qal::AxisSign{1, 1, 1};
        AsmMachineInput in;
        in.pDef = &d;
        const AsmMachineScene s = asmMachineScene(in);
        CHECK(s.eStage == qal::StageKind::Uvw);
        REQUIRE(s.vecAxes.size() == static_cast<int>(L.vecAlongX.size()));
        double dMinX = 1e300, dMinY = 1e300, dMaxX = -1e300, dMaxY = -1e300;   // 20261012 ZJH 连接点包围盒（平台坐标）
        for (int i = 0; i < s.vecAxes.size(); ++i) {
            INFO("轴", i);
            const AsmMachineAxis& a = s.vecAxes[i];
            const qal::UvwAxis& ax = d.stage.uvw.arrAxis[static_cast<std::size_t>(i)];
            CHECK(a.strName == QString::fromStdString(qal::stageAxisName(d.stage, i)));
            CHECK(sameVec(a.vAt, qal::Vec2{ax.vLink.dX, -ax.vLink.dY}));   // 20261012 ZJH 算法方向 Y 向上 → 平台坐标 Y 向下
            CHECK_FALSE(a.bAngle);
            const double dSigma = static_cast<double>(ax.nSigma);
            CHECK(sameVec(a.vDir, L.vecAlongX[static_cast<std::size_t>(i)] ? qal::Vec2{dSigma, 0.0} : qal::Vec2{0.0, -dSigma}));
            dMinX = std::min(dMinX, a.vAt.dX);
            dMinY = std::min(dMinY, a.vAt.dY);
            dMaxX = std::max(dMaxX, a.vAt.dX);
            dMaxY = std::max(dMaxY, a.vAt.dY);
        }
        REQUIRE(s.vecTable.size() == 4);
        CHECK(sameVec(s.vecTable[0], qal::Vec2{dMinX, dMinY}));
        CHECK(sameVec(s.vecTable[1], qal::Vec2{dMaxX, dMinY}));
        CHECK(sameVec(s.vecTable[2], qal::Vec2{dMaxX, dMaxY}));
        CHECK(sameVec(s.vecTable[3], qal::Vec2{dMinX, dMaxY}));
        qal::Vec2 vMin, vMax;   // 20261012 ZJH 包围盒收台面框
        REQUIRE(asmMachineBounds(s, &vMin, &vMax));
        CHECK(vMin.dX == std::min(0.0, dMinX));
        CHECK(vMax.dY == std::max(0.0, dMaxY));
    }
}

TEST_CASE("Q8-T2 robot range: annulus from the settings when on; off draws none; invalid settings named and not drawn; bounds cover the outer circle") {
    AssemblyDef d;
    d.machine.bRobot = true;
    d.machine.dRobotX = 400.0;
    d.machine.dRobotY = -50.0;
    d.machine.dRobotRMin = 120.0;
    d.machine.dRobotRMax = 650.0;
    AsmMachineInput in;
    in.pDef = &d;
    AsmMachineScene s = asmMachineScene(in);
    CHECK(s.bRobot);
    CHECK(sameVec(s.vRobot, qal::Vec2{400.0, -50.0}));
    CHECK(s.dRobotRMin == 120.0);
    CHECK(s.dRobotRMax == 650.0);
    CHECK(s.machine == d.machine);   // 20261012 ZJH T5 示意带回机台设置
    qal::Vec2 vMin, vMax;
    REQUIRE(asmMachineBounds(s, &vMin, &vMax));
    CHECK(vMin.dX == -250.0);   // 20261012 ZJH 400 − 650
    CHECK(vMax.dX == 1050.0);
    CHECK(vMin.dY == -700.0);
    CHECK(vMax.dY == 600.0);
    d.machine.bRobot = false;   // 20261012 ZJH 关着不画
    s = asmMachineScene(in);
    CHECK_FALSE(s.bRobot);
    d.machine.bRobot = true;    // 20261012 ZJH 内径比外径大：说明、不画
    d.machine.dRobotRMin = 700.0;
    s = asmMachineScene(in);
    CHECK_FALSE(s.bRobot);
    CHECK(hasNote(s, {QStringLiteral("机台设置")}));
}

// ============================================================================
// 20261012 ZJH T3 工件外形（DXF）
// ============================================================================

namespace {

// 20261012 ZJH 用 HALCON 写一份 DXF：矩形（x 0–40、y 10–30，按 DXF 原坐标）和 / 或圆（圆心 (60, 20)、半径 5）
void writeTestDxf(const QString& strPath, bool bRect, bool bCircle) {
    QDir().mkpath(QFileInfo(strPath).absolutePath());
    HalconCpp::HXLDCont rect;   // 20261012 ZJH 矩形：HALCON 的行 = DXF 的 y、列 = DXF 的 x
    HalconCpp::HTuple htRow, htCol;
    const double arrY[5] = {10.0, 10.0, 30.0, 30.0, 10.0};
    const double arrX[5] = {0.0, 40.0, 40.0, 0.0, 0.0};
    for (int i = 0; i < 5; ++i) {
        htRow[i] = arrY[i];
        htCol[i] = arrX[i];
    }
    rect.GenContourPolygonXld(htRow, htCol);
    HalconCpp::HXLDCont circle;   // 20261012 ZJH 圆
    circle.GenCircleContourXld(20.0, 60.0, 5.0, 0.0, 6.283185307179586, "positive", 1.0);
    const QByteArray baPath = QDir::toNativeSeparators(strPath).toUtf8();
    if (bRect && bCircle) rect.ConcatObj(circle).WriteContourXldDxf(baPath.constData());
    else if (bRect) rect.WriteContourXldDxf(baPath.constData());
    else circle.WriteContourXldDxf(baPath.constData());
}

// 20261012 ZJH 写一个文本文件（坏 DXF 用）
void writeText(const QString& strPath, const QByteArray& ba) {
    QDir().mkpath(QFileInfo(strPath).absolutePath());
    QFile f(strPath);
    REQUIRE(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    f.write(ba);
}

// 20261012 ZJH 一条折线的包围盒
void lineBox(const QVector<qal::Vec2>& line, qal::Vec2* pMin, qal::Vec2* pMax) {
    *pMin = line.front();
    *pMax = line.front();
    for (const qal::Vec2& v : line) {
        pMin->dX = std::min(pMin->dX, v.dX);
        pMin->dY = std::min(pMin->dY, v.dY);
        pMax->dX = std::max(pMax->dX, v.dX);
        pMax->dY = std::max(pMax->dY, v.dY);
    }
}

}   // namespace

TEST_CASE("Q8-T3 dxf read: rectangle + circle written by HALCON read back in drawing terms (x = column, y as written); works in a Chinese directory") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strPath = dir.path() + QStringLiteral("/装配1/外形.dxf");   // 20261012 ZJH 中文目录与文件名
    writeTestDxf(strPath, true, true);
    AsmDxfShape shape;
    QString strErr;
    REQUIRE_MESSAGE(asmReadDxf(strPath, &shape, &strErr), strErr.toStdString());
    REQUIRE(shape.vecPolylines.size() == 2);
    int nSum = 0;   // 20261012 ZJH 点数之和
    bool bRect = false, bCircle = false;
    for (const QVector<qal::Vec2>& line : shape.vecPolylines) {
        nSum += static_cast<int>(line.size());
        qal::Vec2 vMin, vMax;
        lineBox(line, &vMin, &vMax);
        if (vMax.dX - vMin.dX > 30.0) {   // 20261012 ZJH 矩形那条：四角都在
            bRect = true;
            CHECK(std::fabs(vMin.dX - 0.0) < 1e-6);
            CHECK(std::fabs(vMax.dX - 40.0) < 1e-6);
            CHECK(std::fabs(vMin.dY - 10.0) < 1e-6);   // 20261012 ZJH y 原样（DXF 原坐标，摆放时才取反）
            CHECK(std::fabs(vMax.dY - 30.0) < 1e-6);
        } else {                          // 20261012 ZJH 圆那条：点都在半径 5 上
            bCircle = true;
            for (const qal::Vec2& v : line) CHECK(std::fabs(std::hypot(v.dX - 60.0, v.dY - 20.0) - 5.0) < 0.3);
        }
    }
    CHECK(bRect);
    CHECK(bCircle);
    CHECK(shape.nPoints == nSum);
}

TEST_CASE("Q8-T3 dxf read errors: missing file, garbage and a DXF without entities are refused with a reason naming the file") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    AsmDxfShape shape;
    shape.nPoints = 7;   // 20261012 ZJH 失败不写输出
    QString strErr;
    CHECK_FALSE(asmReadDxf(dir.path() + QStringLiteral("/没有.dxf"), &shape, &strErr));
    CHECK(strErr.contains(QStringLiteral("没有.dxf")));
    const QString strGarbage = dir.path() + QStringLiteral("/乱码.dxf");
    writeText(strGarbage, QByteArray("this is not a dxf\n"));
    strErr.clear();
    CHECK_FALSE(asmReadDxf(strGarbage, &shape, &strErr));
    CHECK(strErr.contains(QStringLiteral("乱码.dxf")));
    const QString strEmpty = dir.path() + QStringLiteral("/空的.dxf");   // 20261012 ZJH 合法的 R12 骨架，没有实体
    writeText(strEmpty, QByteArray("0\nSECTION\n2\nENTITIES\n0\nENDSEC\n0\nEOF\n"));
    strErr.clear();
    CHECK_FALSE(asmReadDxf(strEmpty, &shape, &strErr));
    CHECK(strErr.contains(QStringLiteral("空的.dxf")));
    CHECK(shape.nPoints == 7);
}

TEST_CASE("Q8-T3 dxf cache: unchanged file served without reading HALCON; size or time change re-reads; unreadable file cached with its reason until it changes") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strPath = dir.path() + QStringLiteral("/workpiece.dxf");
    writeTestDxf(strPath, true, true);
    const int n0 = asmDxfReadCount();   // 20261012 ZJH 起点（别的用例也读过）
    AsmDxfShape s1, s2, s3;
    QString strErr;
    REQUIRE_MESSAGE(asmDxfCached(strPath, &s1, &strErr), strErr.toStdString());
    CHECK(asmDxfReadCount() == n0 + 1);
    REQUIRE(asmDxfCached(strPath, &s2, &strErr));
    CHECK(asmDxfReadCount() == n0 + 1);   // 20261012 ZJH 没变：不重读
    CHECK(s2.nPoints == s1.nPoints);
    writeTestDxf(strPath, false, true);    // 20261012 ZJH 换成只有圆（大小变了）
    REQUIRE(asmDxfCached(strPath, &s3, &strErr));
    CHECK(asmDxfReadCount() == n0 + 2);
    CHECK(s3.vecPolylines.size() == 1);
    {
        QFile f(strPath);   // 20261012 ZJH 只改修改时刻
        REQUIRE(f.open(QIODevice::ReadWrite));
        REQUIRE(f.setFileTime(QDateTime::currentDateTime().addSecs(120), QFileDevice::FileModificationTime));
    }
    REQUIRE(asmDxfCached(strPath, &s3, &strErr));
    CHECK(asmDxfReadCount() == n0 + 3);
    const QString strBad = dir.path() + QStringLiteral("/bad.dxf");   // 20261012 ZJH 读不出的也缓存原因
    writeText(strBad, QByteArray("garbage\n"));
    QString strErr1, strErr2;
    CHECK_FALSE(asmDxfCached(strBad, &s3, &strErr1));
    const int n1 = asmDxfReadCount();
    CHECK_FALSE(asmDxfCached(strBad, &s3, &strErr2));
    CHECK(asmDxfReadCount() == n1);
    CHECK_FALSE(strErr1.isEmpty());
    CHECK(strErr2 == strErr1);
}

TEST_CASE("Q8-T3 dxf placement: y flipped, turned about the DXF origin clockwise-positive, then moved to the anchor") {
    AsmDxfShape shape;
    shape.vecPolylines = {QVector<qal::Vec2>{qal::Vec2{0.0, 0.0}, qal::Vec2{10.0, 0.0}, qal::Vec2{10.0, 5.0}}};
    shape.nPoints = 3;
    const QVector<QVector<qal::Vec2>> vec0 = asmPlaceDxf(shape, qal::Vec2{100.0, 50.0}, 0.0);   // 20261012 ZJH 不转：只取反 y、平移
    REQUIRE(vec0.size() == 1);
    REQUIRE(vec0[0].size() == 3);
    CHECK(dist(vec0[0][2], qal::Vec2{110.0, 45.0}) < 1e-12);
    const QVector<QVector<qal::Vec2>> vec90 = asmPlaceDxf(shape, qal::Vec2{100.0, 50.0}, 90.0);   // 20261012 ZJH 转 90°（顺时针）
    REQUIRE(vec90.size() == 1);
    CHECK(dist(vec90[0][0], qal::Vec2{100.0, 50.0}) < 1e-9);
    CHECK(dist(vec90[0][1], qal::Vec2{100.0, 60.0}) < 1e-9);   // 20261012 ZJH (10, 0) 向右 → 转到向下
    CHECK(dist(vec90[0][2], qal::Vec2{105.0, 60.0}) < 1e-9);   // 20261012 ZJH (10, 5)：y 取反 (10, −5) → 转 (5, 10)
}

TEST_CASE("Q8-T3 scene outline: follows the target mark centroid; manual placement and turn; no target mark falls back to the origin with a note; read error noted; invalid settings not drawn; bounds cover it") {
    AsmVirtualScene scene;
    scene.setupPoints(2, 0.3, -0.2, 0.8);   // 20261012 ZJH 目标 (−30, −20)、(30, −20)；vRc0 = 0
    AssemblyDef def = machineDef(2);
    QTemporaryDir dir;
    AsmCalibStore store(dir.path() + QStringLiteral("/calib.json"));
    fillCalib(scene, def, &store, qal::Axis3{}, true);
    AsmVarsData v;
    for (int p = 1; p <= 2; ++p) v.mapTargets.insert(p, markAt(scene, p, true, qal::Axis3{}));
    AsmDxfShape shape;   // 20261012 ZJH 一条 10 mm 的横线
    shape.vecPolylines = {QVector<qal::Vec2>{qal::Vec2{0.0, 0.0}, qal::Vec2{10.0, 0.0}}};
    shape.nPoints = 2;
    AsmMachineInput in;
    in.pDef = &def;
    in.pCalib = &store;
    in.pVars = &v;
    in.pDxf = &shape;
    {
        const AsmMachineScene s = asmMachineScene(in);   // 20261012 ZJH 缺省跟随目标质心 (0, −20)
        REQUIRE(s.vecOutline.size() == 1);
        REQUIRE(s.vecOutline[0].size() == 2);
        CHECK(dist(s.vecOutline[0][0], qal::Vec2{0.0, -20.0}) < 1e-9);
        CHECK(dist(s.vecOutline[0][1], qal::Vec2{10.0, -20.0}) < 1e-9);
    }
    {
        def.machine.bDxfFollow = false;   // 20261012 ZJH 手动：放到 (500, 6)、转 90°
        def.machine.dDxfX = 500.0;
        def.machine.dDxfY = 6.0;
        def.machine.dDxfDeg = 90.0;
        const AsmMachineScene s = asmMachineScene(in);
        REQUIRE(s.vecOutline.size() == 1);
        CHECK(dist(s.vecOutline[0][0], qal::Vec2{500.0, 6.0}) < 1e-9);
        CHECK(dist(s.vecOutline[0][1], qal::Vec2{500.0, 16.0}) < 1e-9);
        qal::Vec2 vMin, vMax;
        REQUIRE(asmMachineBounds(s, &vMin, &vMax));
        CHECK(vMax.dX == 500.0);    // 20261012 ZJH 包围盒收工件外形
        CHECK(vMax.dY >= 16.0 - 1e-9);
    }
    {
        def.machine = AsmMachineDef();   // 20261012 ZJH 跟随，但还没拍目标：落原点并说明
        in.pVars = nullptr;
        const AsmMachineScene s = asmMachineScene(in);
        REQUIRE(s.vecOutline.size() == 1);
        CHECK(dist(s.vecOutline[0][0], qal::Vec2{0.0, 0.0}) < 1e-12);
        CHECK(hasNote(s, {QStringLiteral("目标 Mark"), QStringLiteral("原点")}));
        in.pVars = &v;
    }
    {
        in.pDxf = nullptr;   // 20261012 ZJH 读不出：说原因、不画
        in.strDxfErr = QStringLiteral("模拟读不出");
        const AsmMachineScene s = asmMachineScene(in);
        CHECK(s.vecOutline.isEmpty());
        CHECK(hasNote(s, {QStringLiteral("工件外形"), QStringLiteral("模拟读不出")}));
        in.pDxf = &shape;
        in.strDxfErr.clear();
    }
    {
        def.machine.dRobotRMin = 900.0;   // 20261012 ZJH 机台设置坏了（内径 > 外径）：工件外形也不画
        const AsmMachineScene s = asmMachineScene(in);
        CHECK(s.vecOutline.isEmpty());
    }
}

// ============================================================================
// 20261012 ZJH T4 组合根接线（取示意的两条路、导入 DXF、改机台设置）
// ============================================================================

namespace {

// 20261012 ZJH 把日志接到内存里收审计行（同 TestAlignImport 的 AuditCapture；结束时复位日志单例并删目录）
struct MachineAuditCapture {
    struct MemorySink : quartz::foundation::ILogSink {   // 20261012 ZJH 写线程送来的行收进列表
        void write(const quartz::foundation::LogEntry&, const QString& strLine) override {
            QMutexLocker l(&mutex);
            lines.append(strLine);
        }
        QStringList snapshot() const {
            QMutexLocker l(&mutex);
            return lines;
        }
        mutable QMutex mutex;   // 20261012 ZJH 护 lines
        QStringList lines;      // 20261012 ZJH 收到的行
    };
    MachineAuditCapture() : strDir(QDir::tempPath() + QStringLiteral("/quartz_asmmachine_log_") + QUuid::createUuid().toString(QUuid::WithoutBraces)) {
        QDir().mkpath(strDir);
        quartz::foundation::Logger::instance().resetForTests();   // 20261012 ZJH 从干净的单例起
        pMem = std::make_shared<MemorySink>();
        quartz::foundation::Logger::instance().addSink(pMem);
        quartz::foundation::LoggerConfig c;
        c.strDir = strDir;   // 20261012 ZJH 写临时目录（不碰真 audit.log）
        REQUIRE(quartz::foundation::Logger::instance().start(c));
    }
    ~MachineAuditCapture() {
        quartz::foundation::Logger::instance().resetForTests();
        QDir(strDir).removeRecursively();
    }
    // 20261012 ZJH 审计行里提到 strWhat 的条数
    int auditLinesAbout(const QString& strWhat) {
        REQUIRE(quartz::foundation::Logger::instance().flush());   // 20261012 ZJH 等写线程排空
        int n = 0;
        for (const QString& s : pMem->snapshot()) n += (s.contains(QStringLiteral("audit")) && s.contains(strWhat)) ? 1 : 0;
        return n;
    }
    QString strDir;                       // 20261012 ZJH 日志目录
    std::shared_ptr<MemorySink> pMem;     // 20261012 ZJH 收集器
};

// 20261012 ZJH 方案：装配工位「装配1」（给定定义）+ 普通工位「检测A」，清了脏
quartz::vision::Solution machineSolution(const AssemblyDef& def) {
    quartz::vision::Solution sol = quartz::vision::Solution::makeEmpty(QStringLiteral("机台示意"));
    quartz::vision::StationDef st;
    st.strName = QStringLiteral("装配1");
    storeAssemblyDef(&st, def);
    sol.stations.push_back(st);
    quartz::vision::StationDef plain;
    plain.strName = QStringLiteral("检测A");
    sol.stations.push_back(plain);
    sol.clearDirty();
    return sol;
}

// 20261012 ZJH 文件全部字节
QByteArray fileBytes(const QString& strPath) {
    QFile f(strPath);
    if (!f.open(QIODevice::ReadOnly)) return QByteArray();
    return f.readAll();
}

}   // namespace

TEST_CASE("Q8-T4 wiring scene: assembled (runtime) and not assembled (disk) give the same schematic; plain or missing station gives one note") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strRoot = dir.path() + QStringLiteral("/recipes");
    AsmVirtualScene scene;
    scene.vRc0 = qal::Vec2{5.5, -3.25};
    scene.setupPoints(2, 0.3, -0.2, 0.8);
    const AssemblyDef def = machineDef(2);
    const quartz::vision::Solution sol = machineSolution(def);
    const QString strDataDir = quartz::app::assemblyDataDir(strRoot, QStringLiteral("装配1"));
    CHECK(strDataDir == strRoot + QStringLiteral("/assembly/装配1"));
    CHECK(quartz::app::assemblyDataDir(strRoot, QStringLiteral("A:B")) == strRoot + QStringLiteral("/assembly/A：B"));   // 20261012 ZJH 非法字符换全角
    // 20261102 ZJH 第 2 刀 P2：引擎变量按配方的资产前缀存（老整份方案 = assets），与装配器、读盘那条路同一个文件
    auto pRt = std::make_shared<AsmRuntime>(QStringLiteral("装配1"), def, strDataDir, asmRecipeVarsFile(strRoot, QStringLiteral("assets"), QStringLiteral("装配1")),
                                            QStringLiteral("assets"));
    QStringList lstWarn;
    pRt->open(&lstWarn);
    fillCalib(scene, def, &pRt->calib(), qal::Axis3{0.4, -0.2, 0.1}, true);
    QString strErr;
    REQUIRE_MESSAGE(pRt->calib().save(&strErr), strErr.toStdString());
    const qal::Axis3 a{1.5, -0.5, 0.3};   // 20261012 ZJH 拍照轴位
    pRt->vars().update([&](AsmVarsData& d) {
        for (int p = 1; p <= 2; ++p) {
            d.mapTargets.insert(p, markAt(scene, p, true, a));
            d.mapObjects.insert(p, markAt(scene, p, false, a));
        }
        d.axisCurrent = a;
    });
    REQUIRE_MESSAGE(pRt->vars().save(&strErr), strErr.toStdString());
    const AsmMachineScene sA = quartz::app::assemblyMachineScene(sol, QStringLiteral("装配1"), strRoot, pRt);
    const AsmMachineScene sB = quartz::app::assemblyMachineScene(sol, QStringLiteral("装配1"), strRoot, nullptr);
    REQUIRE(sA.vecFov.size() == 2);
    REQUIRE(sB.vecFov.size() == 2);
    for (int i = 0; i < 2; ++i) {
        CHECK(sA.vecFov[i].bHasSize);
        CHECK(sB.vecFov[i].bHasSize);
        for (std::size_t k = 0; k < 4; ++k) CHECK(dist(sA.vecFov[i].arrCorner[k], sB.vecFov[i].arrCorner[k]) < 1e-12);
    }
    REQUIRE(sA.vecMarks.size() == 4);
    REQUIRE(sB.vecMarks.size() == 4);
    for (int i = 0; i < 4; ++i) CHECK(dist(sA.vecMarks[i].vPos, sB.vecMarks[i].vPos) < 1e-12);
    CHECK(dist(findMark(sA, AsmRole::Object, 2)->vPos, scene.objectWorld(2, a) - scene.vRc0) < 1e-9);   // 20261012 ZJH 真位置
    CHECK(sA.bHasRotNow);
    CHECK(sB.bHasRotNow);
    // 20261012 ZJH 运行时手里还没落盘的新 Mark：装配上那条路看得到，读盘那条路还是旧的
    pRt->vars().update([&](AsmVarsData& d) { d.mapTargets[1].dX += 100.0; });
    const AsmMachineScene sA2 = quartz::app::assemblyMachineScene(sol, QStringLiteral("装配1"), strRoot, pRt);
    const AsmMachineScene sB2 = quartz::app::assemblyMachineScene(sol, QStringLiteral("装配1"), strRoot, nullptr);
    CHECK(dist(findMark(sA2, AsmRole::Target, 1)->vPos, findMark(sA, AsmRole::Target, 1)->vPos) > 0.5);   // 20261012 ZJH 100 px × 0.01 mm
    CHECK(dist(findMark(sB2, AsmRole::Target, 1)->vPos, findMark(sB, AsmRole::Target, 1)->vPos) == 0.0);
    // 20261012 ZJH 机台设置坏了（文件名带上级目录）：不去读 DXF，只说设置有误
    {
        AssemblyDef defBad = def;
        defBad.machine.strDxfFile = QStringLiteral("../evil.dxf");
        const quartz::vision::Solution solBad = machineSolution(defBad);
        const AsmMachineScene sBad = quartz::app::assemblyMachineScene(solBad, QStringLiteral("装配1"), strRoot, nullptr);
        CHECK(hasNote(sBad, {QStringLiteral("机台设置有误")}));
        CHECK_FALSE(hasNote(sBad, {QStringLiteral("工件外形读不出")}));
    }
    // 20261012 ZJH 读盘那条路按文件戳缓存：坏的引擎变量文件只在变了之后另存一次 .bad（示意每秒取一次，不能每秒拷一次）
    {
        const QString strVars = asmRecipeVarsFile(strRoot, QStringLiteral("assets"), QStringLiteral("装配1"));   // 20261102 ZJH 第 2 刀：按配方的资产前缀
        CHECK(strVars == pRt->vars().filePath());   // 20261012 ZJH 与运行时同一个文件
        writeText(strVars, QByteArray("{ broken"));
        QFile::remove(strVars + QStringLiteral(".bad"));
        const AsmMachineScene sBad1 = quartz::app::assemblyMachineScene(sol, QStringLiteral("装配1"), strRoot, nullptr);
        CHECK(QFileInfo::exists(strVars + QStringLiteral(".bad")));   // 20261012 ZJH 第一次读：留证据
        CHECK(sBad1.vecMarks.isEmpty());                              // 20261012 ZJH 坏了按空
        QFile::remove(strVars + QStringLiteral(".bad"));
        quartz::app::assemblyMachineScene(sol, QStringLiteral("装配1"), strRoot, nullptr);
        CHECK_FALSE(QFileInfo::exists(strVars + QStringLiteral(".bad")));   // 20261012 ZJH 文件没变：不重读、不再拷
    }
    const AsmMachineScene sPlain = quartz::app::assemblyMachineScene(sol, QStringLiteral("检测A"), strRoot, nullptr);
    CHECK(sPlain.vecFov.isEmpty());
    REQUIRE(sPlain.lstNotes.size() == 1);
    CHECK(sPlain.lstNotes[0].contains(QStringLiteral("检测A")));
    const AsmMachineScene sMissing = quartz::app::assemblyMachineScene(sol, QStringLiteral("没有这个"), strRoot, nullptr);
    REQUIRE(sMissing.lstNotes.size() == 1);
    CHECK(sMissing.lstNotes[0].contains(QStringLiteral("没有这个")));
}

TEST_CASE("Q8-T4 wiring import: readable DXF copied as workpiece-<content hash>.dxf into the station data dir; solution keeps the placement and records the source name; one audit line; the scene draws it") {
    MachineAuditCapture audit;
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strRoot = dir.path() + QStringLiteral("/recipes");
    AssemblyDef def = machineDef(2);
    def.machine.bDxfFollow = false;   // 20261012 ZJH 已调好的手动摆放：导入不该丢
    def.machine.dDxfX = 7.0;
    quartz::vision::Solution sol = machineSolution(def);
    const QString strSrc = dir.path() + QStringLiteral("/图纸/中框.dxf");
    writeTestDxf(strSrc, true, true);
    QString strErr;
    REQUIRE_MESSAGE(quartz::app::importAssemblyDxf(&sol, QStringLiteral("装配1"), strRoot, strSrc, &strErr), strErr.toStdString());
    const QString strName = QStringLiteral("workpiece-%1.dxf")   // 20261012 ZJH 评审 A-I2：按内容命名
                                .arg(QString::fromLatin1(QCryptographicHash::hash(fileBytes(strSrc), QCryptographicHash::Sha1).toHex().left(12)));
    const QString strDst = quartz::app::assemblyDataDir(strRoot, QStringLiteral("装配1")) + QLatin1Char('/') + strName;
    REQUIRE(QFileInfo::exists(strDst));
    CHECK(fileBytes(strDst) == fileBytes(strSrc));   // 20261012 ZJH 原样拷进来
    AssemblyDef got;
    REQUIRE(assemblyDefOf(*sol.station(QStringLiteral("装配1")), &got, &strErr));
    CHECK(got.machine.strDxfFile == strName);
    CHECK(got.machine.strDxfSource == QStringLiteral("中框.dxf"));
    CHECK_FALSE(got.machine.bDxfFollow);   // 20261012 ZJH 摆放保持
    CHECK(got.machine.dDxfX == 7.0);
    CHECK(sol.isDirty());
    CHECK(audit.auditLinesAbout(QStringLiteral("中框.dxf")) == 1);
    const AsmMachineScene s = quartz::app::assemblyMachineScene(sol, QStringLiteral("装配1"), strRoot, nullptr);
    CHECK(s.vecOutline.size() == 2);   // 20261012 ZJH 矩形 + 圆
    // 20261012 ZJH 从数据目录里再导一次自己：照样成、文件不变
    const QByteArray baBefore = fileBytes(strDst);
    REQUIRE_MESSAGE(quartz::app::importAssemblyDxf(&sol, QStringLiteral("装配1"), strRoot, strDst, &strErr), strErr.toStdString());
    CHECK(fileBytes(strDst) == baBefore);
}

TEST_CASE("Q8-T4 wiring import refused: unreadable, missing, too large file or plain station; nothing copied and the solution untouched") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strRoot = dir.path() + QStringLiteral("/recipes");
    quartz::vision::Solution sol = machineSolution(machineDef(2));
    const QString strDataDir = quartz::app::assemblyDataDir(strRoot, QStringLiteral("装配1"));
    auto noDxf = [&strDataDir] { return QDir(strDataDir).entryList({QStringLiteral("*.dxf")}, QDir::Files).isEmpty(); };   // 20261012 ZJH 一份都没拷
    const QString strGarbage = dir.path() + QStringLiteral("/乱码.dxf");
    writeText(strGarbage, QByteArray("not a dxf\n"));
    const QString strBig = dir.path() + QStringLiteral("/太大.dxf");   // 20261012 ZJH 21 MB（稀疏文件，不真写满）
    {
        QFile f(strBig);
        REQUIRE(f.open(QIODevice::WriteOnly));
        REQUIRE(f.resize(21LL * 1024 * 1024));
    }
    const QString strGood = dir.path() + QStringLiteral("/好的.dxf");
    writeTestDxf(strGood, true, false);
    struct Case {
        const char* pName;
        QString strStation;
        QString strSrc;
        QString strWord;   // 20261012 ZJH 原因里应有的词
    };
    const Case arrCase[] = {
        {"garbage", QStringLiteral("装配1"), strGarbage, QStringLiteral("乱码.dxf")},
        {"missing", QStringLiteral("装配1"), dir.path() + QStringLiteral("/没有.dxf"), QStringLiteral("没有.dxf")},
        {"too large", QStringLiteral("装配1"), strBig, QStringLiteral("20 MB")},
        {"plain station", QStringLiteral("检测A"), strGood, QStringLiteral("检测A")},
        {"missing station", QStringLiteral("没有这个"), strGood, QStringLiteral("没有这个")},
    };
    for (const Case& c : arrCase) {
        INFO(c.pName);
        QString strErr;
        CHECK_FALSE(quartz::app::importAssemblyDxf(&sol, c.strStation, strRoot, c.strSrc, &strErr));
        CHECK(strErr.contains(c.strWord));
        CHECK(noDxf());   // 20261012 ZJH 没拷
        CHECK_FALSE(sol.isDirty());                // 20261012 ZJH 方案不动
    }
    QString strErr;
    CHECK_FALSE(quartz::app::importAssemblyDxf(nullptr, QStringLiteral("装配1"), strRoot, strGood, &strErr));
    AssemblyDef got;
    REQUIRE(assemblyDefOf(*sol.station(QStringLiteral("装配1")), &got, &strErr));
    CHECK(got.machine.isDefault());
    // 20261012 ZJH 现有机台设置是坏的（手改方案）：拒导、不拷
    {
        AssemblyDef defBad = machineDef(2);
        defBad.machine.dRobotRMin = 900.0;   // 20261012 ZJH 内径 > 外径
        quartz::vision::Solution solBad = machineSolution(defBad);
        strErr.clear();
        CHECK_FALSE(quartz::app::importAssemblyDxf(&solBad, QStringLiteral("装配1"), strRoot, strGood, &strErr));
        CHECK(strErr.contains(QStringLiteral("机械手")));
        CHECK(noDxf());
        CHECK_FALSE(solBad.isDirty());
    }
}

TEST_CASE("Q8-T4 wiring settings: a change is written to the solution with one audit line; unchanged writes no audit; invalid refused without audit") {
    MachineAuditCapture audit;
    quartz::vision::Solution sol = machineSolution(machineDef(2));
    AsmMachineDef m;
    m.bRobot = true;
    m.dRobotX = 300.0;
    m.dRobotRMax = 800.0;
    QString strErr;
    REQUIRE_MESSAGE(quartz::app::setAssemblyMachineSettings(&sol, QStringLiteral("装配1"), m, &strErr), strErr.toStdString());
    CHECK(sol.isDirty());
    CHECK(audit.auditLinesAbout(QStringLiteral("机台设置/装配1")) == 1);
    REQUIRE(quartz::app::setAssemblyMachineSettings(&sol, QStringLiteral("装配1"), m, &strErr));   // 20261012 ZJH 没变：不记
    CHECK(audit.auditLinesAbout(QStringLiteral("机台设置/装配1")) == 1);
    AsmMachineDef bad = m;
    bad.dRobotRMin = 900.0;
    CHECK_FALSE(quartz::app::setAssemblyMachineSettings(&sol, QStringLiteral("装配1"), bad, &strErr));
    CHECK_FALSE(quartz::app::setAssemblyMachineSettings(&sol, QStringLiteral("检测A"), m, &strErr));
    CHECK_FALSE(quartz::app::setAssemblyMachineSettings(nullptr, QStringLiteral("装配1"), m, &strErr));
    CHECK(audit.auditLinesAbout(QStringLiteral("机台设置/装配1")) == 1);
    AssemblyDef got;
    REQUIRE(assemblyDefOf(*sol.station(QStringLiteral("装配1")), &got, &strErr));
    CHECK(got.machine == m);
}

// ============================================================================
// 20261012 ZJH 整分支评审修正第 1 批（A 线）：回归用例与评审列的用例缺口
// ============================================================================

namespace {

// 20261012 ZJH R12 骨架：一条 LINE，加上 extra 里的实体（DXF 组码一行一个）
QByteArray r12With(const QByteArray& baExtra) {
    return QByteArray("0\nSECTION\n2\nHEADER\n9\n$ACADVER\n1\nAC1009\n0\nENDSEC\n0\nSECTION\n2\nENTITIES\n"
                      "0\nLINE\n8\n0\n10\n0.0\n20\n0.0\n30\n0.0\n11\n10.0\n21\n0.0\n31\n0.0\n")
           + baExtra + QByteArray("0\nENDSEC\n0\nEOF\n");
}

}   // namespace

TEST_CASE("Q8R-A sameCalib: any one of H, m, Q, phi or image size differing between target and object draws a second box") {
    AsmVirtualScene scene;
    scene.setupPoints(1, 0.3, -0.2, 0.8);
    const AssemblyDef def = machineDef(1);
    struct Case {
        const char* pName;
        std::function<void(qal::CalibInfo&, AsmCalibExtra&)> fn;
    };
    const Case arrCase[] = {
        {"H", [](qal::CalibInfo& c, AsmCalibExtra&) { c.h.arrH[1] += 1e-6; }},
        {"m", [](qal::CalibInfo& c, AsmCalibExtra&) { c.vBenchImage.dY += 0.5; }},
        {"Q", [](qal::CalibInfo& c, AsmCalibExtra&) { c.axisBench.dD += 0.01; }},
        {"phi", [](qal::CalibInfo& c, AsmCalibExtra&) { c.dImageToPlatformDeg += 0.01; }},
        {"size", [](qal::CalibInfo&, AsmCalibExtra& e) { e.nImageH -= 2; }},
    };
    for (const Case& c : arrCase) {
        INFO(c.pName);
        QTemporaryDir dir;
        AsmCalibStore store(dir.path() + QStringLiteral("/calib.json"));
        AsmCalibExtra ex;
        ex.nImageW = 2448;
        ex.nImageH = 2048;
        const qal::CalibInfo info = scene.trueCalib(1, qal::Axis3{});
        store.setCalibFor(cam(1), AsmRole::Object, info, ex);
        qal::CalibInfo infoT = info;   // 20261012 ZJH 目标那份只差这一项
        AsmCalibExtra exT = ex;
        c.fn(infoT, exT);
        store.setCalibFor(cam(1), AsmRole::Target, infoT, exT);
        AsmMachineInput in;
        in.pDef = &def;
        in.pCalib = &store;
        CHECK(asmMachineScene(in).vecFov.size() == 2);
    }
}

TEST_CASE("Q8R-A singular calibration (valid but H all zero): field of view and marks not drawn, both named in the notes") {
    const AssemblyDef def = machineDef(1);
    QTemporaryDir dir;
    AsmCalibStore store(dir.path() + QStringLiteral("/calib.json"));
    qal::CalibInfo info;   // 20261012 ZJH 有效但 H 全零：投影奇异
    info.h.arrH = {0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0};
    info.bValid = true;
    AsmCalibExtra ex;
    ex.nImageW = 100;
    ex.nImageH = 80;
    store.setCalibFor(cam(1), AsmRole::Object, info, ex);
    store.setCalibFor(cam(1), AsmRole::Target, info, ex);
    AsmVarsData v;
    AsmMark m;
    m.bValid = true;
    m.dX = 10.0;
    m.dY = 10.0;
    v.mapTargets.insert(1, m);
    AsmMachineInput in;
    in.pDef = &def;
    in.pCalib = &store;
    in.pVars = &v;
    const AsmMachineScene s = asmMachineScene(in);
    CHECK(s.vecFov.isEmpty());
    CHECK(s.vecMarks.isEmpty());
    CHECK(hasNote(s, {cam(1), QStringLiteral("奇异")}));
    CHECK(hasNote(s, {QStringLiteral("点 1"), QStringLiteral("奇异")}));
}

TEST_CASE("Q8R-A bounds: an XYtheta scene with only its axes at the origin has nothing to fit") {
    AssemblyDef def;   // 20261012 ZJH 没有位置、没有标定：只有原点上的三根轴
    AsmMachineInput in;
    in.pDef = &def;
    const AsmMachineScene s = asmMachineScene(in);
    REQUIRE(s.vecAxes.size() == 3);
    qal::Vec2 vMin, vMax;
    CHECK_FALSE(asmMachineBounds(s, &vMin, &vMax));
}

TEST_CASE("Q8R-A machine section unreadable: the scene draws defaults and names the reason; setAssemblyMachine replaces the kept raw value") {
    QJsonObject o = machineDef(2).toJson();   // 20261012 ZJH machine 段类型写错
    o.insert(QStringLiteral("machine"), QJsonObject{{QStringLiteral("dxf"), QJsonObject{{QStringLiteral("x"), QStringLiteral("10")}}}});
    AssemblyDef d;
    QString strErr;
    REQUIRE_MESSAGE(AssemblyDef::fromJson(o, &d, &strErr), strErr.toStdString());
    AsmMachineInput in;
    in.pDef = &d;
    CHECK(hasNote(asmMachineScene(in), {QStringLiteral("机台设置读不进来"), QStringLiteral("machine.dxf.x")}));
    quartz::vision::Solution sol = quartz::vision::Solution::makeEmpty(QStringLiteral("坏机台设置"));
    quartz::vision::StationDef st;
    st.strName = QStringLiteral("装配1");
    st.extra.insert(QLatin1String(quartz::vision::kAssemblyKey), o);
    sol.stations.push_back(st);
    sol.clearDirty();
    REQUIRE_MESSAGE(setAssemblyMachine(&sol, QStringLiteral("装配1"), AsmMachineDef(), &strErr), strErr.toStdString());   // 20261012 ZJH 缺省值也覆盖坏原值
    CHECK(sol.isDirty());
    AssemblyDef got;
    REQUIRE(assemblyDefOf(*sol.station(QStringLiteral("装配1")), &got, &strErr));
    CHECK(got.strMachineErr.isEmpty());
    CHECK_FALSE(got.toJson().contains(QStringLiteral("machine")));
}

TEST_CASE("Q8R-A dxf: entities HALCON skips (TEXT) import with a warning that reaches the scene notes; point-only DXF has nothing to draw") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strText = dir.path() + QStringLiteral("/带字.dxf");
    writeText(strText, r12With(QByteArray("0\nTEXT\n8\n0\n10\n1.0\n20\n1.0\n30\n0.0\n40\n2.5\n1\nHELLO\n")));
    AsmDxfShape shape;
    QString strErr;
    REQUIRE_MESSAGE(asmReadDxf(strText, &shape, &strErr), strErr.toStdString());
    CHECK(shape.vecPolylines.size() == 1);   // 20261012 ZJH LINE 读进来了
    REQUIRE(shape.lstWarnings.size() == 1);
    CHECK(shape.lstWarnings[0].contains(QStringLiteral("TEXT")));
    AssemblyDef def = machineDef(1);
    AsmMachineInput in;
    in.pDef = &def;
    in.pDxf = &shape;
    CHECK(hasNote(asmMachineScene(in), {QStringLiteral("没读进来"), QStringLiteral("TEXT")}));
    const QString strClean = dir.path() + QStringLiteral("/干净.dxf");   // 20261012 ZJH HALCON 自己写的：没有警告
    writeTestDxf(strClean, true, false);
    AsmDxfShape shapeClean;
    REQUIRE(asmReadDxf(strClean, &shapeClean, &strErr));
    CHECK(shapeClean.lstWarnings.isEmpty());
    const QString strPoint = dir.path() + QStringLiteral("/只有点.dxf");   // 20261012 ZJH 评审 T-7：只有 POINT（单点不是线）
    writeText(strPoint, QByteArray("0\nSECTION\n2\nENTITIES\n0\nPOINT\n8\n0\n10\n5.0\n20\n5.0\n30\n0.0\n0\nENDSEC\n0\nEOF\n"));
    strErr.clear();
    CHECK_FALSE(asmReadDxf(strPoint, &shape, &strErr));
    CHECK(strErr.contains(QStringLiteral("没有可画的轮廓")));
}

TEST_CASE("Q8R-A dxf limits: the point limit is inclusive (exactly N accepted, N - 1 refused); files over 20 MB refused before HALCON") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strRect = dir.path() + QStringLiteral("/rect.dxf");
    writeTestDxf(strRect, true, false);
    AsmDxfShape shape;
    QString strErr;
    REQUIRE(asmReadDxf(strRect, &shape, &strErr));
    const int nPoints = shape.nPoints;   // 20261012 ZJH 这份的点数
    CHECK(asmReadDxf(strRect, &shape, &strErr, nPoints));   // 20261012 ZJH 正好 N：收
    strErr.clear();
    CHECK_FALSE(asmReadDxf(strRect, &shape, &strErr, nPoints - 1));   // 20261012 ZJH 超过上限：拒
    CHECK(strErr.contains(QStringLiteral("点太多")));
    const QString strBig = dir.path() + QStringLiteral("/big.dxf");   // 20261012 ZJH 21 MB（稀疏）
    {
        QFile f(strBig);
        REQUIRE(f.open(QIODevice::WriteOnly));
        REQUIRE(f.resize(21LL * 1024 * 1024));
    }
    strErr.clear();
    CHECK_FALSE(asmReadDxf(strBig, &shape, &strErr));
    CHECK(strErr.contains(QStringLiteral("20 MB")));
}

TEST_CASE("Q8R-A dxf cache: a size change with the old time restored is re-read; the least recently used of five files is evicted") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strPath = dir.path() + QStringLiteral("/a.dxf");
    writeTestDxf(strPath, true, true);
    AsmDxfShape shape;
    QString strErr;
    REQUIRE(asmDxfCached(strPath, &shape, &strErr));
    const int n0 = asmDxfReadCount();
    const QDateTime t0 = QFileInfo(strPath).lastModified();   // 20261012 ZJH 原来的修改时刻
    writeTestDxf(strPath, true, false);                        // 20261012 ZJH 只剩矩形（大小变了）
    {
        QFile f(strPath);   // 20261012 ZJH 时刻改回原值：只有大小能照出变化
        REQUIRE(f.open(QIODevice::ReadWrite));
        REQUIRE(f.setFileTime(t0, QFileDevice::FileModificationTime));
    }
    REQUIRE(asmDxfCached(strPath, &shape, &strErr));
    CHECK(asmDxfReadCount() == n0 + 1);
    CHECK(shape.vecPolylines.size() == 1);
    QStringList lstFiles;   // 20261012 ZJH 五份不同的文件（缓存只留四份）
    for (int i = 0; i < 5; ++i) {
        const QString strFile = dir.path() + QStringLiteral("/f%1.dxf").arg(i);
        writeTestDxf(strFile, true, i % 2 == 0);
        lstFiles << strFile;
    }
    for (const QString& strFile : lstFiles) REQUIRE(asmDxfCached(strFile, &shape, &strErr));
    const int n1 = asmDxfReadCount();
    REQUIRE(asmDxfCached(lstFiles[4], &shape, &strErr));   // 20261012 ZJH 最近用的还在
    CHECK(asmDxfReadCount() == n1);
    REQUIRE(asmDxfCached(lstFiles[0], &shape, &strErr));   // 20261012 ZJH 最久没用的被淘汰：重读
    CHECK(asmDxfReadCount() == n1 + 1);
}

TEST_CASE("Q8R-A import primes the cache: the scene right after an import does not read the DXF a second time") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strRoot = dir.path() + QStringLiteral("/recipes");
    quartz::vision::Solution sol = machineSolution(machineDef(2));
    const QString strSrc = dir.path() + QStringLiteral("/外形.dxf");
    writeTestDxf(strSrc, true, true);
    QString strErr;
    REQUIRE_MESSAGE(quartz::app::importAssemblyDxf(&sol, QStringLiteral("装配1"), strRoot, strSrc, &strErr), strErr.toStdString());
    const int n0 = asmDxfReadCount();
    const AsmMachineScene s = quartz::app::assemblyMachineScene(sol, QStringLiteral("装配1"), strRoot, nullptr);
    CHECK(s.vecOutline.size() == 2);
    CHECK(asmDxfReadCount() == n0);   // 20261012 ZJH 导入时读过的那份直接用
}

TEST_CASE("Q8R-A import naming: two recipes with the same station name keep their own outlines (content-named files; the old file is kept)") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strRoot = dir.path() + QStringLiteral("/recipes");   // 20261012 ZJH 两份方案共用一个配方根（换型）
    quartz::vision::Solution solA = machineSolution(machineDef(2));
    quartz::vision::Solution solB = machineSolution(machineDef(2));
    const QString strSrcA = dir.path() + QStringLiteral("/A中框.dxf");
    const QString strSrcB = dir.path() + QStringLiteral("/B中框.dxf");
    writeTestDxf(strSrcA, true, true);    // 20261012 ZJH 矩形 + 圆
    writeTestDxf(strSrcB, false, true);   // 20261012 ZJH 只有圆
    QString strErr;
    REQUIRE_MESSAGE(quartz::app::importAssemblyDxf(&solA, QStringLiteral("装配1"), strRoot, strSrcA, &strErr), strErr.toStdString());
    REQUIRE_MESSAGE(quartz::app::importAssemblyDxf(&solB, QStringLiteral("装配1"), strRoot, strSrcB, &strErr), strErr.toStdString());
    CHECK(quartz::app::assemblyMachineScene(solA, QStringLiteral("装配1"), strRoot, nullptr).vecOutline.size() == 2);   // 20261012 ZJH A 还是 A 的
    CHECK(quartz::app::assemblyMachineScene(solB, QStringLiteral("装配1"), strRoot, nullptr).vecOutline.size() == 1);
    const QString strDataDir = quartz::app::assemblyDataDir(strRoot, QStringLiteral("装配1"));
    CHECK(QDir(strDataDir).entryList({QStringLiteral("workpiece-*.dxf")}, QDir::Files).size() == 2);
}

TEST_CASE("Q8R-A disk path migrates a Q1 v1 calibration in memory: the not-assembled scene draws the field of view, the file stays v1") {
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString strRoot = dir.path() + QStringLiteral("/recipes");
    AsmVirtualScene scene;
    scene.setupPoints(1, 0.3, -0.2, 0.8);
    const AssemblyDef def = machineDef(1);   // 20261012 ZJH 目标1 / 对象1 都在相机1
    const qal::CalibInfo info = scene.trueCalib(1, qal::Axis3{});
    QJsonArray arrH;
    for (double d : info.h.arrH) arrH.append(d);
    const QJsonObject oEntry{{QStringLiteral("h"), arrH},
                             {QStringLiteral("B"), QJsonArray{info.vBenchPlatform.dX, info.vBenchPlatform.dY}},
                             {QStringLiteral("m"), QJsonArray{info.vBenchImage.dX, info.vBenchImage.dY}},
                             {QStringLiteral("Q"), QJsonArray{info.axisBench.dX, info.axisBench.dY, info.axisBench.dD}},
                             {QStringLiteral("phi"), info.dImageToPlatformDeg},
                             {QStringLiteral("valid"), info.bValid}};
    const QString strCalib = quartz::app::assemblyDataDir(strRoot, QStringLiteral("装配1")) + QStringLiteral("/calib.json");
    QDir().mkpath(QFileInfo(strCalib).absolutePath());
    writeJson(strCalib, QJsonObject{{QStringLiteral("version"), 1},
                                    {QStringLiteral("positions"), QJsonObject{{QStringLiteral("目标1"), oEntry}, {QStringLiteral("对象1"), oEntry}}}});
    const quartz::vision::Solution sol = machineSolution(def);
    const AsmMachineScene s = quartz::app::assemblyMachineScene(sol, QStringLiteral("装配1"), strRoot, nullptr);
    CHECK(s.vecFov.size() == 1);
    CHECK_FALSE(hasNote(s, {QStringLiteral("没有标定")}));
    CHECK(readJson(strCalib).value(QStringLiteral("version")).toInt() == 1);   // 20261012 ZJH 只在内存里迁，不落盘
}

TEST_CASE("Q8R-A calibrate action: an image size the port cannot give before the walk is taken again after the 12 steps") {
    quartz::test::AsmStepRig rig(2);
    rig.pPort->setImageSizeNeedsSnap(true);   // 20261012 ZJH 没拍过就取不到图幅（生产端口没缓存帧、相机又报不出宽高）
    rig.setParams(trunk::kCalibWalk, {{QStringLiteral("settleMs"), 0}});
    for (const AsmPosition& p : rig.def.vecPositions) rig.pRt->calib().setCalibFor(p.strCamera, p.eRole, qal::CalibInfo());
    REQUIRE(rig.run(AsmAction::Calibrate).bOk);
    for (int p = 1; p <= 2; ++p) {
        INFO("相机", p);
        AsmCalibExtra ex;
        REQUIRE(rig.pRt->calib().extraFor(cam(p), AsmRole::Object, &ex));
        CHECK(ex.nImageW == 2448);
        CHECK(ex.nImageH == 2048);
    }
}

// 20261012 ZJH Q8 评审 B 次要 3 / 次要 9：示意的逐字段相等（编译器生成：任一字段不同就不相等，「没变不重画」不漏字段）；
// 目标质心只数目标 Mark，没有目标返回 false 且不写输出
TEST_CASE("Q8R-B scene equality: any single field changed makes two scenes differ; target centroid counts target marks only") {
    AsmMachineScene s0;   // 20261012 ZJH 每类各放一个、字段都不是缺省
    AsmMachineFov f;
    f.strCamera = QStringLiteral("相机1");
    f.eRole = AsmRole::Object;
    f.bHasSize = true;
    f.arrCorner = {qal::Vec2{0.0, 0.0}, qal::Vec2{10.0, 0.0}, qal::Vec2{10.0, 8.0}, qal::Vec2{0.0, 8.0}};
    f.vCenter = qal::Vec2{5.0, 4.0};
    f.vBench = qal::Vec2{5.1, 4.1};
    f.lstPositions = {QStringLiteral("对象1")};
    s0.vecFov.push_back(f);
    AsmMachineMark mkT;
    mkT.eRole = AsmRole::Target;
    mkT.nPoint = 1;
    mkT.vPos = qal::Vec2{2.0, 3.0};
    mkT.dDeg = 0.5;
    mkT.strPosition = QStringLiteral("目标1");
    AsmMachineMark mkT2 = mkT;
    mkT2.nPoint = 2;
    mkT2.vPos = qal::Vec2{6.0, 7.0};
    AsmMachineMark mkO = mkT;
    mkO.eRole = AsmRole::Object;
    mkO.vPos = qal::Vec2{100.0, 100.0};
    s0.vecMarks = {mkT, mkT2, mkO};
    AsmMachineBaseline b;
    b.eRole = AsmRole::Target;
    b.nFrom = 1;
    b.nTo = 2;
    b.vA = qal::Vec2{2.0, 3.0};
    b.vB = qal::Vec2{6.0, 7.0};
    b.dLengthMm = 5.657;
    s0.vecBaselines.push_back(b);
    s0.bHasRotNow = true;
    s0.vRotNow = qal::Vec2{1.0, -1.0};
    s0.eStage = qal::StageKind::Uvw;
    AsmMachineAxis a;
    a.strName = QStringLiteral("U");
    a.vAt = qal::Vec2{1.0, 2.0};
    a.vDir = qal::Vec2{1.0, 0.0};
    a.bAngle = false;
    a.nSign = 1;
    s0.vecAxes.push_back(a);
    s0.vecTable = {qal::Vec2{-1.0, -1.0}, qal::Vec2{1.0, -1.0}, qal::Vec2{1.0, 1.0}, qal::Vec2{-1.0, 1.0}};
    s0.bRobot = true;
    s0.vRobot = qal::Vec2{0.0, 150.0};
    s0.dRobotRMin = 50.0;
    s0.dRobotRMax = 200.0;
    s0.vecOutline = {QVector<qal::Vec2>{qal::Vec2{0.0, 0.0}, qal::Vec2{1.0, 0.0}}};
    s0.lstNotes = {QStringLiteral("说明一条")};
    s0.machine.dDxfDeg = 3.0;
    CHECK(s0 == s0);
    // 20261012 ZJH 逐个字段扰动：每一项单独改都要不相等
    const std::vector<std::function<void(AsmMachineScene&)>> vecPerturb = {
        [](AsmMachineScene& s) { s.vecFov[0].strCamera = QStringLiteral("相机2"); },
        [](AsmMachineScene& s) { s.vecFov[0].eRole = AsmRole::Target; },
        [](AsmMachineScene& s) { s.vecFov[0].bHasSize = false; },
        [](AsmMachineScene& s) { s.vecFov[0].arrCorner[2].dY = 8.5; },
        [](AsmMachineScene& s) { s.vecFov[0].vCenter.dX = 5.5; },
        [](AsmMachineScene& s) { s.vecFov[0].vBench.dY = 4.2; },
        [](AsmMachineScene& s) { s.vecFov[0].lstPositions << QStringLiteral("目标1"); },
        [](AsmMachineScene& s) { s.vecMarks[0].eRole = AsmRole::Object; },
        [](AsmMachineScene& s) { s.vecMarks[0].nPoint = 3; },
        [](AsmMachineScene& s) { s.vecMarks[0].vPos.dX = 2.5; },
        [](AsmMachineScene& s) { s.vecMarks[0].dDeg = 0.6; },
        [](AsmMachineScene& s) { s.vecMarks[0].strPosition = QStringLiteral("目标9"); },
        [](AsmMachineScene& s) { s.vecBaselines[0].eRole = AsmRole::Object; },
        [](AsmMachineScene& s) { s.vecBaselines[0].nFrom = 2; },
        [](AsmMachineScene& s) { s.vecBaselines[0].nTo = 3; },
        [](AsmMachineScene& s) { s.vecBaselines[0].vA.dY = 3.5; },
        [](AsmMachineScene& s) { s.vecBaselines[0].vB.dX = 6.5; },
        [](AsmMachineScene& s) { s.vecBaselines[0].dLengthMm = 5.0; },
        [](AsmMachineScene& s) { s.bHasRotNow = false; },
        [](AsmMachineScene& s) { s.vRotNow.dY = -2.0; },
        [](AsmMachineScene& s) { s.eStage = qal::StageKind::Xyd; },
        [](AsmMachineScene& s) { s.vecAxes[0].strName = QStringLiteral("V"); },
        [](AsmMachineScene& s) { s.vecAxes[0].vAt.dX = 1.5; },
        [](AsmMachineScene& s) { s.vecAxes[0].vDir.dY = 1.0; },
        [](AsmMachineScene& s) { s.vecAxes[0].bAngle = true; },
        [](AsmMachineScene& s) { s.vecAxes[0].nSign = -1; },
        [](AsmMachineScene& s) { s.vecTable[1].dX = 2.0; },
        [](AsmMachineScene& s) { s.bRobot = false; },
        [](AsmMachineScene& s) { s.vRobot.dY = 151.0; },
        [](AsmMachineScene& s) { s.dRobotRMin = 51.0; },
        [](AsmMachineScene& s) { s.dRobotRMax = 201.0; },
        [](AsmMachineScene& s) { s.vecOutline[0][1].dY = 0.001; },
        [](AsmMachineScene& s) { s.lstNotes << QStringLiteral("又一条"); },
        [](AsmMachineScene& s) { s.machine.dDxfDeg = 3.5; },
    };
    for (std::size_t i = 0; i < vecPerturb.size(); ++i) {
        AsmMachineScene s1 = s0;   // 20261012 ZJH 拷一份改一项
        vecPerturb[i](s1);
        INFO("perturbation #" << i);
        CHECK_FALSE(s1 == s0);
    }
    // 20261012 ZJH 目标质心：只数两个目标 Mark（对象那个在 (100, 100) 不算）
    qal::Vec2 vCentroid{-9.0, -9.0};
    REQUIRE(asmMachineTargetCentroid(s0, &vCentroid));
    CHECK(vCentroid.dX == 4.0);
    CHECK(vCentroid.dY == 5.0);
    AsmMachineScene sNoTarget;   // 20261012 ZJH 只有对象 Mark：返回 false、不写输出
    sNoTarget.vecMarks = {mkO};
    qal::Vec2 vKeep{-9.0, -9.0};
    CHECK_FALSE(asmMachineTargetCentroid(sNoTarget, &vKeep));
    CHECK(vKeep.dX == -9.0);
    CHECK(vKeep.dY == -9.0);
}

// ============================================================================
// 20261012 ZJH Q9a-T1 机台示意：机械手平台（设计 docs/superpowers/specs/2026-10-12-quartz-q9a-robot-stage-design.md §1.3、裁定 Q9a-R7）
// ============================================================================

TEST_CASE("Q9a-T1 machine scene robot stage: X / Y / Rz arrows at the origin along the controller directions; the working range ring comes from the stage (base converted into the machine frame); the machine-settings ring is not drawn and a note says so") {
    AssemblyDef d;   // 20261012 ZJH 机械手：控制器方向 (−1, +1, −1)、基座 (−300, 20)、工作范围 150–500
    d.stage.eKind = qal::StageKind::Robot;
    d.stage.robot.sign = qal::AxisSign{-1, 1, -1};
    d.stage.robot.vBase = qal::Vec2{-300.0, 20.0};
    d.stage.robot.dRMin = 150.0;
    d.stage.robot.dRMax = 500.0;
    d.platform.sign = qal::AxisSign{1, 1, 1};
    AsmMachineInput in;
    in.pDef = &d;
    AsmMachineScene s = asmMachineScene(in);
    CHECK(s.eStage == qal::StageKind::Robot);
    REQUIRE(s.vecAxes.size() == 3);
    const AsmMachineAxis* pX = findAxis(s, QStringLiteral("X"));
    const AsmMachineAxis* pY = findAxis(s, QStringLiteral("Y"));
    const AsmMachineAxis* pRz = findAxis(s, QStringLiteral("Rz"));
    REQUIRE(pX != nullptr);
    REQUIRE(pY != nullptr);
    REQUIRE(pRz != nullptr);
    CHECK(sameVec(pX->vAt, qal::Vec2{}));
    CHECK(sameVec(pX->vDir, qal::Vec2{-1.0, 0.0}));   // 20261012 ZJH 控制器 +X = 平台 −x
    CHECK(sameVec(pY->vDir, qal::Vec2{0.0, 1.0}));    // 20261012 ZJH 控制器 +Y = 平台 +y
    CHECK(pRz->bAngle);
    CHECK(pRz->nSign == -1);                           // 20261012 ZJH Rz 正向 = 平台逆时针
    CHECK(s.vecTable.isEmpty());
    // 20261012 ZJH 工作范围：基座换到机台系 = sign ⊙ 基座 = (300, 20)
    CHECK(s.bRobot);
    CHECK(sameVec(s.vRobot, qal::Vec2{300.0, 20.0}));
    CHECK(s.dRobotRMin == 150.0);
    CHECK(s.dRobotRMax == 500.0);
    CHECK_FALSE(s.lstNotes.join(QLatin1Char('|')).contains(QStringLiteral("平台参数")));   // 20261012 ZJH 机台设置没开机械手范围：不说
    // 20261012 ZJH 机台设置里另开了一个机械手范围：机械手平台不画它、说明点一句
    d.machine.bRobot = true;
    d.machine.dRobotX = 1.0;
    d.machine.dRobotRMax = 50.0;
    s = asmMachineScene(in);
    CHECK(sameVec(s.vRobot, qal::Vec2{300.0, 20.0}));
    CHECK(s.dRobotRMax == 500.0);
    CHECK(s.lstNotes.join(QLatin1Char('|')).contains(QStringLiteral("平台参数")));
    // 20261012 ZJH 不是机械手平台：照旧画机台设置里的那一个
    AssemblyDef x = d;
    x.stage.eKind = qal::StageKind::Xyd;
    x.platform.sign = qal::AxisSign{};
    in.pDef = &x;
    s = asmMachineScene(in);
    CHECK(s.bRobot);
    CHECK(sameVec(s.vRobot, qal::Vec2{1.0, 0.0}));
    CHECK(s.dRobotRMax == 50.0);
}

TEST_CASE("Q9b-T2 机台示意：标定点不算目标位置——相机1 管对象 + 标定点、只有对象那份标定时，不报「没有目标那份标定」") {
    AsmVirtualScene scene;
    scene.setupPoints(1, 0.3, -0.2, 0.8);
    AssemblyDef def = machineDef(1);
    def.vecPositions[0].strCamera = QStringLiteral("相机9");   // 20261012 ZJH 目标1 挪到别的相机：相机1 只管对象
    AsmPosition c = def.vecPositions[1];                       // 20261012 ZJH 相机1 的标定点
    c.strName = QStringLiteral("标定1");
    c.eRole = AsmRole::Calib;
    c.nPoint = 0;
    c.strStation = QStringLiteral("装配1·标定1");
    def.vecPositions.push_back(c);
    QTemporaryDir dir;
    AsmCalibStore store(dir.path() + QStringLiteral("/calib.json"));
    AsmCalibExtra ex;   // 20261012 ZJH 附带图幅
    ex.nImageW = scene.vecCam.at(0).nWidth;
    ex.nImageH = scene.vecCam.at(0).nHeight;
    store.setCalibFor(cam(1), AsmRole::Object, scene.trueCalib(1, qal::Axis3{}), ex);
    AsmVarsData v;
    AsmMachineInput in;
    in.pDef = &def;
    in.pCalib = &store;
    in.pVars = &v;
    const AsmMachineScene s = asmMachineScene(in);
    for (const QString& strNote : s.lstNotes) {
        INFO(strNote.toStdString());
        CHECK_FALSE((strNote.contains(cam(1)) && strNote.contains(QStringLiteral("目标那份"))));
    }
}

// 20261013 ZJH Q9c-T6 裁定 Q9c-R16：料盘相机（只拍料）的视野照画、用目标那份标定、列出料位置；对象相机上的料列在对象那份视野里；料的 Mark 不画
TEST_CASE("Q9c-T6 机台示意：料相机的视野照画并列出料位置（按料读的那份标定），料的 Mark 不画") {
    AsmVirtualScene scene;
    scene.setupPoints(2, 0.3, -0.2, 0.8);
    AssemblyDef def = machineDef(1);   // 20261013 ZJH 目标1 / 对象1 在相机1
    def.sections.bPick = true;
    AsmPosition part;                  // 20261013 ZJH 料盘相机（相机2）上的料
    part.strName = QStringLiteral("料1");
    part.strCamera = cam(2);
    part.eRole = AsmRole::Part;
    part.nPoint = 1;
    part.strStation = QStringLiteral("装配1·料1");
    def.vecPositions.push_back(part);
    AsmPosition part2 = part;          // 20261013 ZJH 对象相机（相机1）上也有一颗料：读对象那份
    part2.strName = QStringLiteral("料2");
    part2.strCamera = cam(1);
    part2.nPoint = 2;
    part2.strStation = QStringLiteral("装配1·料2");
    def.vecPositions.push_back(part2);
    QTemporaryDir dir;
    AsmCalibStore store(dir.path() + QStringLiteral("/calib.json"));
    for (int k = 1; k <= 2; ++k) {
        AsmCalibExtra ex;   // 20261013 ZJH 附带图幅
        ex.nImageW = scene.vecCam.at(static_cast<std::size_t>(k - 1)).nWidth;
        ex.nImageH = scene.vecCam.at(static_cast<std::size_t>(k - 1)).nHeight;
        if (k == 1) store.setCalibFor(cam(1), AsmRole::Object, scene.trueCalib(1, qal::Axis3{}), ex);
        // 20261013 ZJH 相机1 的目标那份在别的轴位标（与对象那份不同、两份视野分开画）：料2 只该在对象那份里
        store.setCalibFor(cam(k), AsmRole::Target, scene.trueCalib(k, k == 1 ? qal::Axis3{0.5, 0.0, 0.0} : qal::Axis3{}), ex);
    }
    AsmVarsData v;
    AsmMark m;   // 20261013 ZJH 引擎变量里有料 Mark：不画
    m.bValid = true;
    m.dX = 320.0;
    m.dY = 240.0;
    m.strPosition = QStringLiteral("料1");
    v.mapParts.insert(1, m);
    AsmMachineInput in;
    in.pDef = &def;
    in.pCalib = &store;
    in.pVars = &v;
    const AsmMachineScene s = asmMachineScene(in);
    const AsmMachineFov* pTray = nullptr;   // 20261013 ZJH 料盘相机的视野
    const AsmMachineFov* pObj = nullptr;    // 20261013 ZJH 相机1 对象那份视野
    const AsmMachineFov* pTar1 = nullptr;   // 20261013 ZJH 相机1 目标那份视野
    for (const AsmMachineFov& f : s.vecFov) {
        if (f.strCamera == cam(2)) pTray = &f;
        if (f.strCamera == cam(1) && f.eRole == AsmRole::Object) pObj = &f;
        if (f.strCamera == cam(1) && f.eRole == AsmRole::Target) pTar1 = &f;
    }
    REQUIRE(pTar1 != nullptr);   // 20261013 ZJH 两份标定不同：分开画
    CHECK(pTar1->lstPositions == QStringList{QStringLiteral("目标1")});   // 20261013 ZJH 料2 不在目标那份里
    REQUIRE(pTray != nullptr);
    CHECK(pTray->eRole == AsmRole::Target);
    CHECK(pTray->bHasSize);
    CHECK(pTray->lstPositions == QStringList{QStringLiteral("料1")});
    REQUIRE(pObj != nullptr);
    CHECK(pObj->lstPositions.contains(QStringLiteral("料2")));   // 20261013 ZJH 对象相机上的料读对象那份
    for (const AsmMachineMark& mk : s.vecMarks) CHECK_FALSE(mk.strPosition.startsWith(QStringLiteral("料")));
    for (const QString& strNote : s.lstNotes) {
        INFO(strNote.toStdString());
        CHECK_FALSE(strNote.contains(cam(2)));   // 20261013 ZJH 料盘相机不报缺标定
    }
}
