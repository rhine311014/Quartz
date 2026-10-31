// 20261012 ZJH Q8 机台示意的几何（见 AsmMachine.h；设计 docs/superpowers/specs/2026-10-12-quartz-q8-machine-schematic-design.md §0.1）
#include "AsmMachine.h"
#include "AlignPixelToPlatform.h"   // align::imageToPlatform / axisDeltaToPlatformXY：像点 → 平台、轴位 → 旋转中心位移
#include "AsmCalibCore.h"           // asmCalibMirrored：镜像标定的角度取反
#include "AsmCalibStore.h"          // 标定库与附带信息（图幅）
#include "AsmDxf.h"                 // 20261012 ZJH T3 asmPlaceDxf：工件外形摆进机台系
#include "AsmVars.h"                // AsmVarsData：引擎变量里的 Mark 与最近拍照轴位
#include "AssemblyDef.h"            // 装配定义：位置表、逻辑平台

#include <QCoreApplication>   // QCoreApplication::translate：说明文字
#include <algorithm>          // 20261012 ZJH Q8 评审 A-M10：std::min / std::max
#include <cmath>              // std::hypot / std::isfinite

namespace quartz::assembly {

namespace {

// 20261012 ZJH 两份标定逐数相同（像素 → 平台用到的几项 + 图幅）：「目标沿用对象」时就是这样
bool sameCalib(const align::CalibInfo& infoA, const AsmCalibExtra& exA, const align::CalibInfo& infoB, const AsmCalibExtra& exB) {
    return infoA.h.arrH == infoB.h.arrH                                                                                  // 20261012 ZJH 单应矩阵
           && infoA.vBenchPlatform.dX == infoB.vBenchPlatform.dX && infoA.vBenchPlatform.dY == infoB.vBenchPlatform.dY   // 20261012 ZJH B
           && infoA.vBenchImage.dX == infoB.vBenchImage.dX && infoA.vBenchImage.dY == infoB.vBenchImage.dY               // 20261012 ZJH m
           && infoA.axisBench.dX == infoB.axisBench.dX && infoA.axisBench.dY == infoB.axisBench.dY
           && infoA.axisBench.dD == infoB.axisBench.dD                                                                   // 20261012 ZJH Q
           && infoA.dImageToPlatformDeg == infoB.dImageToPlatformDeg                                                     // 20261012 ZJH φ
           && exA.nImageW == exB.nImageW && exA.nImageH == exB.nImageH;                                                  // 20261012 ZJH 图幅
}

// 20261012 ZJH 像点 → 机台系：按 axisCur = 0 调 imageToPlatform（与拍照轴位无关，推导见 AsmMachine.h 文件头）。
// 镜像标定（H 行列式 < 0）图里的角度先取反（与流水线同口径）。换算失败（H 奇异）返回 false、不写输出
// 20261014 ZJH Q10b-T6（裁定 Q10b-R9）：随动相机（plat.eCam 不是固定）与拍照轴位有关——按拍照轴位 axis 换出相对此刻旋转中心的平台坐标，
// 再加此刻旋转中心在机台系里的位置 s⊙a；固定相机照旧按 a = 0（逐位不变）
bool pixelToMachine(const align::CalibInfo& info, const align::PlatformParam& plat, const align::Axis3& axis, double dU, double dV, double dImgDeg,
                    align::Vec2* pPos, double* pDeg) {
    align::CoordPos img;                                              // 20261012 ZJH 像点
    img.vPos = align::Vec2{dU, dV};  // 20261031 ZJH 像素坐标
    img.dAngle = asmCalibMirrored(info) ? -dImgDeg : dImgDeg;         // 20261012 ZJH 镜像：图里转向与平台相反
    align::CoordPos out;                                              // 20261012 ZJH 平台坐标
    const bool bFollow = plat.eCam != align::CamPlatformType::SepFix;   // 20261014 ZJH 随动相机
    // 20261031 ZJH 像素换平台：固定相机按零轴位，随动相机按拍照轴位
    if (align::imageToPlatform(info, plat, align::CalibMarkPatternMode::Traditional, img, bFollow ? axis : align::Axis3{}, &out) != align::AlignStatus::Ok) {
        return false;   // 20261012 ZJH 换算失败
    }
    if (bFollow) out.vPos = out.vPos + align::axisDeltaToPlatformXY(align::Vec2{axis.dX, axis.dY}, plat.sign);   // 20261014 ZJH 加此刻旋转中心
    if (!std::isfinite(out.vPos.dX) || !std::isfinite(out.vPos.dY)) return false;   // 20261012 ZJH 透视发散到无穷远：不画
    *pPos = out.vPos;                // 20261012 ZJH 写出位置
    if (pDeg) *pDeg = out.dAngle;    // 20261012 ZJH 写出角度
    return true;                     // 20261012 ZJH 成功
}

// 20261012 ZJH 算一份视野：基准点必算；有图幅再算四角（像素外沿，HALCON 口径整数落在像素中心）。算不出写说明、不收
// 20261014 ZJH Q10b-T6 axisNow = 随动相机按哪个轴位画视野（最近一次拍照时的轴位；固定相机不看）
void addFov(const AssemblyDef& def, const QString& strCam, AsmRole eRole, const align::CalibInfo& info, const AsmCalibExtra& ex,
            const QStringList& lstPositions, const align::Axis3& axisNow, AsmMachineScene* pScene) {
    // 20261014 ZJH Q10b-T6 这台相机换算用的平台（安装方式按相机，validate 保证一台相机一种）
    align::PlatformParam plat = def.platform;
    plat.eCam = asmCamTypeOf(asmCameraMount(def, strCam));  // 20261031 ZJH 按这台相机的安装方式定相机类型
    AsmMachineFov f;   // 20261012 ZJH 这一份视野
    f.strCamera = strCam;                      // 20261031 ZJH 相机名
    f.eRole = eRole;   // 20261031 ZJH 用途（目标或对象）
    f.lstPositions = lstPositions;             // 20261031 ZJH 用这份标定的位置名
    const QString strRole = roleText(eRole);   // 20261012 ZJH 「目标」/「对象」
    // 20261012 ZJH 基准点：标定的 m 点
    if (!pixelToMachine(info, plat, axisNow, info.vBenchImage.dX, info.vBenchImage.dY, 0.0, &f.vBench, nullptr)) {
        // 20261031 ZJH 原因：基准点就换算不出
        pScene->lstNotes << QCoreApplication::translate("AsmMachine", "相机「%1」的%2标定换算不出（单应矩阵奇异）：视野没画").arg(strCam, strRole);
        return;   // 20261012 ZJH 这份不画
    }
    f.vCenter = f.vBench;   // 20261012 ZJH 没图幅时中心取基准点
    // 20261012 ZJH 图幅不知道：只画基准点，说明怎么补
    if (ex.nImageW <= 0 || ex.nImageH <= 0) {
        // 20261031 ZJH 说明：缺图幅，只画基准点
        pScene->lstNotes << QCoreApplication::translate("AsmMachine", "相机「%1」的%2标定里没有图幅（重标一次后显示视野框）").arg(strCam, strRole);
        pScene->vecFov.push_back(f);                     // 20261031 ZJH 收下只有基准点的这一份
        return;  // 20261031 ZJH 不算四角
    }
    const double dW = static_cast<double>(ex.nImageW);   // 20261012 ZJH 图宽
    const double dH = static_cast<double>(ex.nImageH);   // 20261012 ZJH 图高
    const double arrPx[4][2] = {{-0.5, -0.5}, {dW - 0.5, -0.5}, {dW - 0.5, dH - 0.5}, {-0.5, dH - 0.5}};   // 20261012 ZJH 左上 → 右上 → 右下 → 左下
    align::Vec2 vSum;   // 20261012 ZJH 四角之和
    for (std::size_t i = 0; i < 4; ++i) {  // 20261031 ZJH 逐个角换到机台系
        // 20261031 ZJH 有一个角换算不出
        if (!pixelToMachine(info, plat, axisNow, arrPx[i][0], arrPx[i][1], 0.0, &f.arrCorner[i], nullptr)) {
            // 20261031 ZJH 说明：四角换算不出，只画基准点
            pScene->lstNotes << QCoreApplication::translate("AsmMachine", "相机「%1」的%2标定换算不出视野四角：只画基准点").arg(strCam, strRole);
            pScene->vecFov.push_back(f);   // 20261012 ZJH 基准点还在
            return;                        // 20261031 ZJH 不再算其余角
        }
        vSum = vSum + f.arrCorner[i];                        // 20261031 ZJH 累加，后面求中心
    }
    f.bHasSize = true;                                       // 20261012 ZJH 四角齐了
    f.vCenter = align::Vec2{vSum.dX / 4.0, vSum.dY / 4.0};   // 20261012 ZJH 中心 = 四角平均
    pScene->vecFov.push_back(f);  // 20261031 ZJH 收下这份视野
}

// 20261014 ZJH Q10b 评审 A-M1 / B-I7：这台相机最近一次拍照时的轴位——引擎变量里这台相机各位置的有效 Mark（目标 / 对象 / 料）中拍照时刻最晚那个的轴位；
// 一个都没有返回 false（原来取工位最后一拍的 axisCurrent：混装时眼在手上的视野画到上看相机那边，框不住自己拍的 Mark）
bool lastShotAxisOf(const AssemblyDef& def, const AsmVarsData* pVars, const QString& strCam, align::Axis3* pOut) {
    if (!pVars) return false;   // 20261014 ZJH 没有引擎变量
    bool bAny = false;          // 20261014 ZJH 找到过
    qint64 nBestMs = 0;         // 20261014 ZJH 最晚的拍照时刻
    // 20261014 ZJH 扫一种用途的 Mark 表
    auto take = [&](const QMap<int, AsmMark>& map, AsmRole eRole) {
        for (auto it = map.cbegin(); it != map.cend(); ++it) {        // 20261031 ZJH 逐个 Mark 看
            const AsmMark& m = it.value();  // 20261031 ZJH 这个点的 Mark
            if (!m.bValid) continue;                                  // 20261014 ZJH 没拍到 / 作废
            const AsmPosition* pPos = def.position(eRole, it.key());  // 20261014 ZJH 这个点这个用途的位置
            if (!pPos || pPos->strCamera != strCam) continue;         // 20261014 ZJH 别的相机
            if (bAny && m.nTsMs < nBestMs) continue;                  // 20261014 ZJH 更早的
            *pOut = m.axis;  // 20261031 ZJH 记下它拍照时的轴位
            nBestMs = m.nTsMs;  // 20261031 ZJH 记下拍照时刻
            bAny = true;        // 20261031 ZJH 找到过
        }
    };
    take(pVars->mapTargets, AsmRole::Target);  // 20261031 ZJH 目标 Mark
    take(pVars->mapObjects, AsmRole::Object);  // 20261031 ZJH 对象 Mark
    take(pVars->mapParts, AsmRole::Part);      // 20261031 ZJH 料 Mark
    return bAny;   // 20261014 ZJH 交回
}

// 20261012 ZJH 相机视野：按位置表里相机第一次出现的顺序；每台相机对象那份（只有目标那份就用目标的），目标那份不同时另画
void buildFovs(const AsmMachineInput& in, AsmMachineScene* pScene) {
    const AssemblyDef& def = *in.pDef;  // 20261031 ZJH 装配定义（调用方保证非空）
    QStringList lstCams;   // 20261012 ZJH 相机（位置表顺序、去重）
    for (const AsmPosition& p : def.vecPositions) {  // 20261031 ZJH 按位置表顺序收集相机
        if (!lstCams.contains(p.strCamera)) lstCams << p.strCamera;  // 20261031 ZJH 没收过才收
    }
    for (const QString& strCam : lstCams) {                    // 20261031 ZJH 逐台相机画视野
        const AsmMount eMount = asmCameraMount(def, strCam);   // 20261014 ZJH Q10b-T6 这台相机的安装方式
        // 20261014 ZJH Q10b-T6 随动相机的视野按这台相机最近一次拍照时的轴位画（还没拍过 = 零位，说明里点一句；20261014 ZJH 评审 A-M1 / B-I7 / B-I8）
        align::Axis3 axisNow;                                                                    // 20261014 ZJH 画视野用的轴位
        const bool bShot = eMount != AsmMount::Fixed && lastShotAxisOf(def, in.pVars, strCam, &axisNow);   // 20261014 ZJH 拍过
        align::CalibInfo infoObj, infoTar;   // 20261012 ZJH 两份标定
        AsmCalibExtra exObj, exTar;          // 20261012 ZJH 两份附带
        // 20261014 ZJH Q10b-T6 按安装方式取（对不上 = 没有）
        const bool bObj = in.pCalib && in.pCalib->calibFor(strCam, AsmRole::Object, &infoObj, eMount) && infoObj.bValid;   // 20261012 ZJH 有效的对象那份
        const bool bTar = in.pCalib && in.pCalib->calibFor(strCam, AsmRole::Target, &infoTar, eMount) && infoTar.bValid;   // 20261012 ZJH 有效的目标那份
        if (bObj) in.pCalib->extraFor(strCam, AsmRole::Object, &exObj);  // 20261031 ZJH 有对象那份就取它的附带信息（图幅）
        if (bTar) in.pCalib->extraFor(strCam, AsmRole::Target, &exTar);  // 20261031 ZJH 有目标那份就取它的附带信息
        bool bHasObjPos = false;   // 20261012 ZJH 这台相机管对象位置
        bool bHasTarPos = false;   // 20261012 ZJH 这台相机管目标位置
        for (const AsmPosition& p : def.vecPositions) {      // 20261031 ZJH 看这台相机管哪些位置
            if (p.strCamera != strCam) continue;             // 20261031 ZJH 别的相机的位置
            if (asmObjectSide(p.eRole)) bHasObjPos = true;   // 20261026 ZJH P2-g1 目标+对象拍的是对象
            else if (p.eRole == AsmRole::Target) bHasTarPos = true;   // 20261012 ZJH Q9b-T2 标定点不算目标位置
        }
        // 20261012 ZJH 两份都没有：整台相机说一条
        if (!bObj && !bTar) {
            pScene->lstNotes << QCoreApplication::translate("AsmMachine", "相机「%1」没有标定：视野画不出").arg(strCam);  // 20261031 ZJH 说明：这台相机没有标定
            continue;
        }
        const bool bShared = bObj && bTar && sameCalib(infoObj, exObj, infoTar, exTar);   // 20261012 ZJH 目标沿用对象
        // 20261012 ZJH 用某一份标定的位置名（位置表顺序）：对象那份管对象位置（共用时也管目标位置）
        // 20261013 ZJH Q9c-T6 裁定 Q9c-R16：料按它读的那份标定列（asmCalibRoleOf：这台相机有对象位置读对象那份，否则目标那份）——料盘相机的视野写得出料位置；
        // 标定点照旧不列（只在标定走位时拍）
        auto positionsOf = [&def, &strCam](bool bObjects, bool bTargets) {
            QStringList lst;  // 20261031 ZJH 位置名（位置表顺序）
            for (const AsmPosition& p : def.vecPositions) {  // 20261031 ZJH 逐个位置看
                if (p.strCamera != strCam) continue;         // 20261031 ZJH 别的相机的位置
                // 20261013 ZJH 料按读的那份；20261026 ZJH P2-g1 目标+对象同理（对象那份）
                const AsmRole eUse = (p.eRole == AsmRole::Part || p.eRole == AsmRole::TargetRef) ? asmCalibRoleOf(def, p) : p.eRole;
                // 20261031 ZJH 用途对上要列的那种才收
                if ((eUse == AsmRole::Object && bObjects) || (eUse == AsmRole::Target && bTargets)) lst << p.strName;
            }
            return lst;  // 20261031 ZJH 交回位置名
        };
        // 20261031 ZJH 有对象那份：画对象视野（共用时也列目标位置）
        if (bObj) addFov(def, strCam, AsmRole::Object, infoObj, exObj, positionsOf(true, bShared), axisNow, pScene);
        // 20261031 ZJH 有目标那份且不同于对象那份：另画目标视野
        if (bTar && !bShared) addFov(def, strCam, AsmRole::Target, infoTar, exTar, positionsOf(false, true), axisNow, pScene);
        // 20261014 ZJH Q10b-T6 随动相机还没拍过：视野是零位那一刻的
        if ((bObj || bTar) && eMount != AsmMount::Fixed && !bShot) {
            // 20261031 ZJH 说明：视野按零位画
            pScene->lstNotes << QCoreApplication::translate("AsmMachine", "相机「%1」是%2安装、还没拍过：视野按零位画（拍过之后按最近一次拍照时的轴位画）").arg(strCam, mountText(eMount));
        }
        // 20261012 ZJH 缺的那一份点名（这台相机管那种位置时才说）
        if (!bObj && bHasObjPos) pScene->lstNotes << QCoreApplication::translate("AsmMachine", "相机「%1」没有对象那份标定：对象 Mark 画不出").arg(strCam);
        // 20261031 ZJH 管目标位置却没有目标那份标定：点名
        if (!bTar && bHasTarPos) pScene->lstNotes << QCoreApplication::translate("AsmMachine", "相机「%1」没有目标那份标定：目标 Mark 画不出").arg(strCam);
    }
}

// 20261012 ZJH Mark：引擎变量里每个有效的目标 / 对象 Mark，用它那个位置的那份标定换到机台系（目标在前，各按点号升序）
void buildMarks(const AsmMachineInput& in, AsmMachineScene* pScene) {
    const AssemblyDef& def = *in.pDef;  // 20261031 ZJH 装配定义（调用方保证非空）
    int nValid = 0;   // 20261012 ZJH 有效的 Mark 数（含画不出的）
    if (in.pVars) {   // 20261031 ZJH 有引擎变量才有 Mark 可画
        for (AsmRole eRole : {AsmRole::Target, AsmRole::Object}) {  // 20261031 ZJH 先目标后对象
            const QMap<int, AsmMark>& map = eRole == AsmRole::Target ? in.pVars->mapTargets : in.pVars->mapObjects;   // 20261012 ZJH 点号升序
            for (auto it = map.cbegin(); it != map.cend(); ++it) {  // 20261031 ZJH 点号升序逐个看
                const AsmMark& m = it.value();                      // 20261031 ZJH 这个点的 Mark
                if (!m.bValid) continue;   // 20261012 ZJH 没拍到 / 已作废
                ++nValid;                  // 20261031 ZJH 数一个有效的
                const int nPoint = it.key();                        // 20261031 ZJH 点号
                const AsmPosition* pPos = def.position(eRole, nPoint);   // 20261012 ZJH 这个点这个用途的位置
                if (!pPos) {               // 20261031 ZJH 位置表里没有这个点
                    // 20261031 ZJH 说明：位置表里没有这个点
                    pScene->lstNotes << QCoreApplication::translate("AsmMachine", "点 %1 的%2 Mark 没画：位置表里没有这个点").arg(nPoint).arg(roleText(eRole));
                    continue;
                }
                align::CalibInfo info;   // 20261012 ZJH 它那份标定
                // 20261014 ZJH Q10b-T6 按这个位置的安装方式取（对不上 = 没有）
                if (!(in.pCalib && in.pCalib->calibFor(pPos->strCamera, eRole, &info, pPos->eMount) && info.bValid)) {
                    // 20261031 ZJH 说明：相机没有这一用途的标定
                    pScene->lstNotes << QCoreApplication::translate("AsmMachine", "点 %1 的%2 Mark 没画：相机「%3」没有%2那份标定").arg(nPoint).arg(roleText(eRole), pPos->strCamera);
                    continue;
                }
                AsmMachineMark mk;   // 20261012 ZJH 这个 Mark
                mk.eRole = eRole;    // 20261031 ZJH 用途
                mk.nPoint = nPoint;  // 20261031 ZJH 点号
                mk.strPosition = m.strPosition.isEmpty() ? pPos->strName : m.strPosition;   // 20261012 ZJH 老变量没记位置名：取位置表的
                // 20261014 ZJH Q10b-T6 按这个位置的相机安装与拍照轴位换（随动相机与轴位有关）
                if (!pixelToMachine(info, asmPlatformFor(def, *pPos), m.axis, m.dX, m.dY, m.dAngle, &mk.vPos, &mk.dDeg)) {
                    // 20261031 ZJH 说明：换算不出
                    pScene->lstNotes << QCoreApplication::translate("AsmMachine", "点 %1 的%2 Mark 没画：换算不出（单应矩阵奇异）").arg(nPoint).arg(roleText(eRole));
                    continue;
                }
                pScene->vecMarks.push_back(mk);  // 20261031 ZJH 收下这个 Mark
            }
        }
    }
    // 20261031 ZJH 一个有效 Mark 都没有：说明怎么才有
    if (nValid == 0) pScene->lstNotes << QCoreApplication::translate("AsmMachine", "还没有拍到 Mark（拍目标 / 拍对象之后显示）");
}

// 20261012 ZJH 基线：同用途的 Mark 按点号升序相邻相连；两点一条，三点及以上首尾再连一条
void buildBaselines(AsmMachineScene* pScene) {
    for (AsmRole eRole : {AsmRole::Target, AsmRole::Object}) {  // 20261031 ZJH 先目标后对象，各自连
        QVector<const AsmMachineMark*> vec;   // 20261012 ZJH 这一用途的 Mark（已按点号升序）
        for (const AsmMachineMark& m : pScene->vecMarks) {      // 20261031 ZJH 挑出这一用途的 Mark
            if (m.eRole == eRole) vec.push_back(&m);            // 20261031 ZJH 用途对上就收
        }
        const int n = static_cast<int>(vec.size());   // 20261012 ZJH 个数
        if (n < 2) continue;                          // 20261012 ZJH 一个点连不成线
        const int nEdges = n == 2 ? 1 : n;            // 20261012 ZJH 两点一条；多点首尾相连
        for (int i = 0; i < nEdges; ++i) {            // 20261031 ZJH 逐条连
            const AsmMachineMark* pA = vec[i];        // 20261031 ZJH 起点
            const AsmMachineMark* pB = vec[(i + 1) % n];  // 20261031 ZJH 终点（最后一条回到第一个）
            AsmMachineBaseline b;   // 20261012 ZJH 这一条
            b.eRole = eRole;        // 20261031 ZJH 用途
            b.nFrom = pA->nPoint;   // 20261031 ZJH 起点点号
            b.nTo = pB->nPoint;     // 20261031 ZJH 终点点号
            b.vA = pA->vPos;        // 20261031 ZJH 起点位置
            b.vB = pB->vPos;        // 20261031 ZJH 终点位置
            b.dLengthMm = std::hypot(b.vB.dX - b.vA.dX, b.vB.dY - b.vA.dY);  // 20261031 ZJH 长度（mm）
            pScene->vecBaselines.push_back(b);  // 20261031 ZJH 收下这一条
        }
    }
}

// 20261012 ZJH 运控平台（零位）：XYθ / θXY 在原点画 X、Y 正向与角度轴转向；UVW 画各连接点、轴名、正向与台面框
void buildStage(const AssemblyDef& def, AsmMachineScene* pScene) {
    const align::StageParam& st = def.stage;    // 20261012 ZJH 物理平台
    const int nAxes = align::stageAxisCount(st);   // 20261012 ZJH 实轴根数
    // 20261012 ZJH 轴向：XYθ 的实轴就是逻辑轴（在 platform.sign）；θXY 的物理轴向在 dxySign；Q9a 机械手是控制器 X / Y / Rz 的方向
    const align::AxisSign sign = st.eKind == align::StageKind::Dxy     ? st.dxySign
                                 : st.eKind == align::StageKind::Robot ? st.robot.sign
                                                                       : def.platform.sign;
    for (int i = 0; i < nAxes; ++i) {  // 20261031 ZJH 逐根实轴画
        AsmMachineAxis a;   // 20261012 ZJH 这根轴
        a.strName = QString::fromStdString(align::stageAxisName(st, i));   // 20261012 ZJH 轴名（数据，不译）
        if (st.eKind == align::StageKind::Uvw) {  // 20261031 ZJH UVW：在连接点画、方向按 σ
            const align::UvwAxis& ax = st.uvw.arrAxis[static_cast<std::size_t>(i)];   // 20261012 ZJH 连接点与 σ
            a.vAt = align::Vec2{ax.vLink.dX, -ax.vLink.dY};                              // 20261012 ZJH 算法方向 Y 向上 → 平台坐标 Y 向下
            const double dSigma = ax.nSigma < 0 ? -1.0 : 1.0;                            // 20261012 ZJH σ
            // 20261012 ZJH X 类实轴正向 = 平台 +X·σ；Y 类 = 算法 +Y·σ = 平台 −Y·σ
            a.vDir = align::stageAxisAlongX(st, i) ? align::Vec2{dSigma, 0.0} : align::Vec2{0.0, -dSigma};
        } else if (align::stageAxisIsAngle(st, i)) {  // 20261031 ZJH 角度轴：画转向
            a.bAngle = true;                       // 20261012 ZJH 角度轴：画转向弧
            a.nSign = sign.nD < 0 ? -1 : 1;        // 20261012 ZJH +1 = 正向顺时针
        } else {  // 20261031 ZJH 直线轴：在原点画正向
            // 20261012 ZJH 直线轴：平台量 = s ⊙ 轴量
            a.vDir = align::stageAxisAlongX(st, i) ? align::Vec2{sign.nX < 0 ? -1.0 : 1.0, 0.0} : align::Vec2{0.0, sign.nY < 0 ? -1.0 : 1.0};
        }
        pScene->vecAxes.push_back(a);  // 20261031 ZJH 收下这根轴
    }
    // 20261012 ZJH UVW 台面框：连接点的包围盒（左上 → 右上 → 右下 → 左下）
    if (st.eKind == align::StageKind::Uvw && !pScene->vecAxes.isEmpty()) {
        align::Vec2 vMin = pScene->vecAxes.front().vAt;   // 20261012 ZJH 包围盒
        align::Vec2 vMax = vMin;  // 20261031 ZJH 包围盒右下起点同左上
        for (const AsmMachineAxis& a : pScene->vecAxes) {  // 20261031 ZJH 扩到包住全部连接点
            vMin.dX = std::min(vMin.dX, a.vAt.dX);         // 20261031 ZJH 左边界
            vMin.dY = std::min(vMin.dY, a.vAt.dY);         // 20261031 ZJH 上边界
            vMax.dX = std::max(vMax.dX, a.vAt.dX);         // 20261031 ZJH 右边界
            vMax.dY = std::max(vMax.dY, a.vAt.dY);         // 20261031 ZJH 下边界
        }
        // 20261031 ZJH 台面框四角：左上、右上、右下、左下
        pScene->vecTable = {vMin, align::Vec2{vMax.dX, vMin.dY}, vMax, align::Vec2{vMin.dX, vMax.dY}};
    }
}

}   // namespace

// 20261031 ZJH 按装配定义、标定、引擎变量与工件外形拼出机台示意场景
AsmMachineScene asmMachineScene(const AsmMachineInput& in) {
    AsmMachineScene s;   // 20261012 ZJH 结果
    // 20261012 ZJH 没给定义：只出一条说明
    if (!in.pDef) {
        s.lstNotes << QCoreApplication::translate("AsmMachine", "没有装配定义：示意画不出");  // 20261031 ZJH 说明：没有装配定义
        return s;                      // 20261031 ZJH 交回只有说明的场景
    }
    s.eStage = in.pDef->stage.eKind;   // 20261012 ZJH 运控平台构型
    s.machine = in.pDef->machine;      // 20261012 ZJH T5 带回机台设置（设置栏回填）
    // 20261012 ZJH Q8 评审 A-I3：机台设置读不进来（类型写错）：工位照常装配，这里按缺省画并说明
    if (!in.pDef->strMachineErr.isEmpty()) {
        // 20261031 ZJH 说明：机台设置读不进来，按缺省画
        s.lstNotes << QCoreApplication::translate("AsmMachine", "机台设置读不进来（%1）：按缺省画；在机台页改一次设置会用新值覆盖")
                          .arg(in.pDef->strMachineErr);
    }
    buildFovs(in, &s);                 // 20261012 ZJH ① 相机视野
    buildMarks(in, &s);                // 20261012 ZJH ② Mark
    buildBaselines(&s);                // 20261012 ZJH ③ 基线
    buildStage(*in.pDef, &s);          // 20261012 ZJH ⑤ 运控平台
    // 20261012 ZJH ⑥ 机台设置：坏的说明而不画（裁定 Q8-R7）；好的才画机械手范围
    const AsmMachineDef& m = in.pDef->machine;
    QString strMachineErr;   // 20261012 ZJH 设置哪里不对
    const bool bMachineOk = m.validate(&strMachineErr);  // 20261031 ZJH 机台设置合不合法
    if (!bMachineOk) {       // 20261031 ZJH 不合法：机械手范围与工件外形不画
        // 20261031 ZJH 说明：点名哪里不对
        s.lstNotes << QCoreApplication::translate("AsmMachine", "机台设置有误（%1）：机械手范围与工件外形不画").arg(strMachineErr);
    }
    // 20261012 ZJH Q9a 机械手平台：工作范围按平台参数画（裁定 Q9a-R7）——基座从控制器坐标换到机台系（= sign ⊙ 基座）；
    // 机台设置里另开的机械手范围不画（两样东西语义不同，说明里点一句）
    if (in.pDef->stage.eKind == align::StageKind::Robot) {
        const align::RobotParam& r = in.pDef->stage.robot;   // 20261012 ZJH 机械手参数
        s.bRobot = true;  // 20261031 ZJH 画机械手范围
        s.vRobot = align::Vec2{r.vBase.dX * r.sign.nX, r.vBase.dY * r.sign.nY};  // 20261031 ZJH 基座换到机台系
        s.dRobotRMin = r.dRMin;  // 20261031 ZJH 内半径
        s.dRobotRMax = r.dRMax;  // 20261031 ZJH 外半径
        if (bMachineOk && m.bRobot) {  // 20261031 ZJH 机台设置里也开了机械手范围
            // 20261031 ZJH 说明：机台设置里的那个不画
            s.lstNotes << QCoreApplication::translate("AsmMachine", "机械手平台按平台参数画工作范围：机台设置里的机械手范围不画");
        }
    } else if (bMachineOk && m.bRobot) {                   // 20261031 ZJH 不是机械手平台、机台设置开了机械手范围
        s.bRobot = true;                                   // 20261012 ZJH 机械手工作范围（圆环，机台设置里另开的：旁边另有一台机械手）
        s.vRobot = align::Vec2{m.dRobotX, m.dRobotY};      // 20261031 ZJH 圆心取机台设置
        s.dRobotRMin = m.dRobotRMin;                       // 20261031 ZJH 内半径
        s.dRobotRMax = m.dRobotRMax;                       // 20261031 ZJH 外半径
    }
    // 20261012 ZJH ⑦ 工件外形：读不出说原因；设置坏了不画（上面已说明）；跟随时锚点 = 目标 Mark 质心（还没有就放原点并说明）
    if (!in.strDxfErr.isEmpty()) {
        s.lstNotes << QCoreApplication::translate("AsmMachine", "工件外形读不出：%1").arg(in.strDxfErr);  // 20261031 ZJH 说明：带上读不出的原因
    } else if (in.pDxf && bMachineOk) {  // 20261031 ZJH 有工件外形且设置合法：摆进机台系
        // 20261012 ZJH Q8 评审 A-M1：HALCON 跳过了不支持的实体（TEXT、HATCH…）：画读进来的那部分，说明里点名
        if (!in.pDxf->lstWarnings.isEmpty()) {
            s.lstNotes << QCoreApplication::translate("AsmMachine", "工件外形有部分没读进来（HALCON：%1）").arg(in.pDxf->lstWarnings.join(QCoreApplication::translate("AsmMachine", "；")));   // 20261012 ZJH 分隔符也译（同 AsmStepCore）
        }
        align::Vec2 vAnchor{m.dDxfX, m.dDxfY};   // 20261012 ZJH 手动摆放的位置
        // 20261012 ZJH 跟随：锚点 = 目标 Mark 质心（与机台页取消跟随时预填的是同一个函数）
        if (m.bDxfFollow && !asmMachineTargetCentroid(s, &vAnchor)) {
            vAnchor = align::Vec2{};   // 20261012 ZJH 还没拍目标：先放原点
            // 20261031 ZJH 说明：工件外形先放原点
            s.lstNotes << QCoreApplication::translate("AsmMachine", "还没有目标 Mark：工件外形先放在原点（拍目标之后跟到目标质心）");
        }
        // 20261031 ZJH 把工件外形摆到锚点、按设置转角
        s.vecOutline = asmPlaceDxf(*in.pDxf, vAnchor, m.dDxfDeg);
    }
    // 20261012 ZJH ④ 最近一次拍照时的旋转中心：s⊙a（只 XY；D 不移动旋转中心），不在零位才另画。
    // 20261012 ZJH Q8 评审 A-M5：θXY 的转台中心固定在机座上（就是原点），虚拟旋转中心随轴走不代表机构，不画
    if (in.pVars && in.pDef->stage.eKind != align::StageKind::Dxy) {
        const align::Axis3& a = in.pVars->axisCurrent;  // 20261031 ZJH 最近一次拍照时的轴位
        // 20261031 ZJH 轴位换成旋转中心在机台系里的位移
        const align::Vec2 v = align::axisDeltaToPlatformXY(align::Vec2{a.dX, a.dY}, in.pDef->platform.sign);
        if (v.dX != 0.0 || v.dY != 0.0) {               // 20261031 ZJH 不在零位才另画
            s.bHasRotNow = true;                        // 20261031 ZJH 有旋转中心要画
            s.vRotNow = v;  // 20261031 ZJH 记下位置
        }
    }
    return s;   // 20261012 ZJH 交回
}

// 20261031 ZJH 场景的包围盒：原点恒在里面，只有原点时返回假
bool asmMachineBounds(const AsmMachineScene& scene, align::Vec2* pMin, align::Vec2* pMax) {
    bool bAny = false;   // 20261012 ZJH 收到过零位旋转中心以外的东西
    align::Vec2 vMin;    // 20261012 ZJH 零位旋转中心（原点）恒在里面
    align::Vec2 vMax;    // 20261031 ZJH 包围盒右下（起点同原点）
    // 20261012 ZJH 收一个点（非有限数不收）
    auto add = [&](const align::Vec2& v) {
        if (!std::isfinite(v.dX) || !std::isfinite(v.dY)) return;  // 20261031 ZJH 非有限数不收
        vMin.dX = std::min(vMin.dX, v.dX);  // 20261031 ZJH 左边界
        vMin.dY = std::min(vMin.dY, v.dY);  // 20261031 ZJH 上边界
        vMax.dX = std::max(vMax.dX, v.dX);  // 20261031 ZJH 右边界
        vMax.dY = std::max(vMax.dY, v.dY);             // 20261031 ZJH 下边界
        if (v.dX != 0.0 || v.dY != 0.0) bAny = true;   // 20261012 ZJH Q8 评审 A-M9：落在原点的（XYθ / θXY 的轴）不算「有东西」
    };
    for (const AsmMachineFov& f : scene.vecFov) {      // 20261031 ZJH 视野
        add(f.vBench);   // 20261012 ZJH 基准点总画
        if (f.bHasSize) {  // 20261031 ZJH 有图幅才有四角
            for (const align::Vec2& v : f.arrCorner) add(v);   // 20261012 ZJH 视野四角
        }
    }
    for (const AsmMachineMark& m : scene.vecMarks) add(m.vPos);   // 20261012 ZJH Mark
    if (scene.bHasRotNow) add(scene.vRotNow);                      // 20261012 ZJH 最近拍照时的旋转中心
    for (const AsmMachineAxis& a : scene.vecAxes) add(a.vAt);      // 20261012 ZJH 运控平台的轴（XYθ 在原点、UVW 在连接点）
    for (const align::Vec2& v : scene.vecTable) add(v);            // 20261012 ZJH UVW 台面框
    // 20261012 ZJH 机械手外圆的外接正方形
    if (scene.bRobot) {
        add(align::Vec2{scene.vRobot.dX - scene.dRobotRMax, scene.vRobot.dY - scene.dRobotRMax});  // 20261031 ZJH 外接正方形左上
        add(align::Vec2{scene.vRobot.dX + scene.dRobotRMax, scene.vRobot.dY + scene.dRobotRMax});  // 20261031 ZJH 外接正方形右下
    }
    for (const QVector<align::Vec2>& line : scene.vecOutline) {    // 20261031 ZJH 工件外形的每一条
        for (const align::Vec2& v : line) add(v);                  // 20261012 ZJH 工件外形
    }
    if (!bAny) return false;   // 20261012 ZJH 只有原点：交给调用方用缺省范围
    if (pMin) *pMin = vMin;    // 20261012 ZJH 写出
    if (pMax) *pMax = vMax;    // 20261031 ZJH 写出右下
    return true;   // 20261012 ZJH 成功
}

// 20261031 ZJH 目标 Mark 的质心（工件外形跟随时的锚点）
bool asmMachineTargetCentroid(const AsmMachineScene& scene, align::Vec2* pOut) {
    align::Vec2 vSum;   // 20261012 ZJH 目标 Mark 之和
    int nTargets = 0;   // 20261012 ZJH 目标 Mark 个数
    // 20261012 ZJH 只数目标（对象 Mark 不算）
    for (const AsmMachineMark& mk : scene.vecMarks) {
        if (mk.eRole != AsmRole::Target) continue;  // 20261031 ZJH 对象 Mark 跳过
        vSum = vSum + mk.vPos;                      // 20261031 ZJH 累加目标 Mark 位置，后面求质心
        ++nTargets;                    // 20261031 ZJH 目标 Mark 个数加一（质心的除数）
    }
    if (nTargets == 0) return false;   // 20261012 ZJH 还没有目标 Mark：不写输出
    if (pOut) *pOut = align::Vec2{vSum.dX / nTargets, vSum.dY / nTargets};   // 20261012 ZJH 质心
    return true;   // 20261012 ZJH 成功
}

}   // namespace quartz::assembly
