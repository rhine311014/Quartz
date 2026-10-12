// 20261011 ZJH Q2a-T5 装配标定的纯函数（见头文件；设计 docs/superpowers/specs/2026-10-11-quartz-q2a-align-node-library-design.md §4）
#include "AsmCalibCore.h"
#include "AlignHomography.h"   // align::homographyMaxError：逐点残差
#include <QCoreApplication>    // QCoreApplication::translate
#include <QStringList>
#include <algorithm>           // std::min
#include <cmath>               // std::atan2 / std::isfinite / std::hypot

namespace quartz::assembly {

namespace {

constexpr double kPi = 3.14159265358979323846;   // 20261011 ZJH π
// 20261011 ZJH 九宫格 9 个点的步长符号：与对位库 calibrateNinePoint 的拟合点对同序（基、(+,+)、(+,0)、(+,−)、(0,−)、(−,−)、(−,0)、(−,+)、(0,+)）
constexpr int kGrid[align::kCalibFitPointCount][2] = {{0, 0}, {1, 1}, {1, 0}, {1, -1}, {0, -1}, {-1, -1}, {-1, 0}, {-1, 1}, {0, 1}};

// 20261011 ZJH 报错：写原因、返回错误码
AsmErr fail(QString* pWhy, AsmErr eErr, const QString& strWhy) {
    if (pWhy) *pWhy = strWhy;   // 20261011 ZJH 写出原因
    return eErr;                // 20261011 ZJH 交回错误码
}

// 20261011 ZJH 对位库状态 → 一句话（标定口径）
QString statusWord(align::AlignStatus e) {
    // 20261011 ZJH 枚举 switch 不写 default（漏枚举值由 /w44062 报出来）
    switch (e) {
    case align::AlignStatus::Ok: return QCoreApplication::translate("AsmCalibCore", "成功");
    case align::AlignStatus::NotSupported: return QCoreApplication::translate("AsmCalibCore", "平台或相机安装方式不支持");
    case align::AlignStatus::InvalidArgument: return QCoreApplication::translate("AsmCalibCore", "参数不合法");
    case align::AlignStatus::NotEnoughPoints: return QCoreApplication::translate("AsmCalibCore", "像点不够");
    case align::AlignStatus::Singular: return QCoreApplication::translate("AsmCalibCore", "求不出（像点重合或平台没动？）");
    case align::AlignStatus::CalibInvalid: return QCoreApplication::translate("AsmCalibCore", "标定无效");
    case align::AlignStatus::NonFinite: return QCoreApplication::translate("AsmCalibCore", "出现非有限数");
    case align::AlignStatus::OutOfRange: return QCoreApplication::translate("AsmCalibCore", "数值越界");
    case align::AlignStatus::NoSolution: return QCoreApplication::translate("AsmCalibCore", "平台正解无解（轴读数与机构参数对不上）");   // 20261011 ZJH Q4
    case align::AlignStatus::Inconsistent: return QCoreApplication::translate("AsmCalibCore", "四轴读数互相矛盾");                   // 20261011 ZJH Q4
    }
    return QString::number(static_cast<int>(e));   // 20261011 ZJH 越界整数：原样给数字
}

// 20261011 ZJH H 左上 2×2 的行列式
double det2(const align::Homography& h) {
    return h.arrH[0] * h.arrH[4] - h.arrH[1] * h.arrH[3];   // 20261011 ZJH a·d − b·c
}

}   // namespace

bool asmPhiFromH(const align::Homography& h, AsmPhi* pOut) {
    const double a = h.arrH[0], b = h.arrH[1], c = h.arrH[3], d = h.arrH[4];   // 20261011 ZJH 左上 2×2
    // 20261011 ZJH 非有限：报不出
    if (!std::isfinite(a) || !std::isfinite(b) || !std::isfinite(c) || !std::isfinite(d)) return false;
    const double dNorm2 = a * a + b * b + c * c + d * d;   // 20261011 ZJH 尺度（判退化用相对阈值）
    const double dDet = a * d - b * c;                     // 20261011 ZJH 行列式
    // 20261011 ZJH 全零或秩 1：没有旋转可言
    if (!(dNorm2 > 0.0) || std::fabs(dDet) <= 1e-12 * dNorm2) return false;
    AsmPhi phi;                        // 20261011 ZJH 结果
    phi.bMirror = dDet < 0.0;          // 20261011 ZJH 行列式为负 = 带镜像
    // 20261011 ZJH 极分解 A = R·S（S 对称正定）：不镜像时 R 是旋转，角 = atan2(c − b, a + d)；镜像时 R 是反射，反射角 = atan2(b + c, a − d)
    const double dRad = phi.bMirror ? std::atan2(b + c, a - d) : std::atan2(c - b, a + d);
    phi.dDeg = dRad * 180.0 / kPi;     // 20261011 ZJH 弧度 → 度
    if (pOut) *pOut = phi;             // 20261011 ZJH 写出
    return true;                       // 20261011 ZJH 成功
}

bool asmCalibMirrored(const align::CalibInfo& info) {
    return det2(info.h) < 0.0;   // 20261011 ZJH 行列式为负 = 带镜像
}

align::CalibParam asmCalibParamOf(const AsmCalibWalkSettings& s) {
    align::CalibParam p;                                         // 20261011 ZJH 其余字段取对位库缺省（模板标定、不做畸变）
    p.poseStep = align::Pose{s.dStepX, s.dStepY, s.dStepD};     // 20261011 ZJH 步长
    p.dRefineMoveDeg = s.dRefineDeg;                             // 20261011 ZJH 求精角
    p.nRefineTimes = s.nRefineTimes;                             // 20261011 ZJH 求精次数
    p.nSearchDelayMs = s.nSettleMs;                              // 20261011 ZJH 到位后等多久
    return p;                                                    // 20261011 ZJH 返回
}

AsmErr asmCalibTargets(const AssemblyDef& def, QVector<AsmCalibTarget>* pOut, QString* pWhy) {
    if (def.vecPositions.isEmpty()) return fail(pWhy, AsmErr::Config, QCoreApplication::translate("AsmCalibCore", "拍照位置表是空的，没有相机可标"));
    QStringList lstCams;   // 20261011 ZJH 相机（按在表里第一次出现的顺序）
    for (const AsmPosition& p : def.vecPositions) {
        if (!lstCams.contains(p.strCamera)) lstCams << p.strCamera;
    }
    QVector<AsmCalibTarget> vec;   // 20261011 ZJH 结果
    for (const QString& strCam : lstCams) {
        const AsmPosition* pBest = nullptr;   // 20261011 ZJH 这台相机点号最小的对象位置
        for (const AsmPosition& p : def.vecPositions) {
            if (p.strCamera != strCam || p.eRole != AsmRole::Object) continue;   // 20261011 ZJH 别的相机、目标位置
            if (!pBest || p.nPoint < pBest->nPoint) pBest = &p;
        }
        // 20261011 ZJH 只看目标的相机：平台带着走的是对象 Mark，它的视野里没有会动的东西（裁定 Q2a-4）
        if (!pBest) {
            return fail(pWhy, AsmErr::Config, QCoreApplication::translate("AsmCalibCore", "相机「%1」没有对象用途的位置，平台走位标不了它").arg(strCam));
        }
        vec.push_back(AsmCalibTarget{strCam, *pBest});
    }
    if (pOut) *pOut = vec;   // 20261011 ZJH 写出
    return AsmErr::None;     // 20261011 ZJH 成功
}

AsmErr asmCalibWalkPlan(const align::Axis3& axisBase, const AsmCalibWalkSettings& s, const align::PlatformParam& plat,
                        std::vector<align::Axis3>* pOut, QString* pWhy) {
    // 20261011 ZJH 步长为 0 时九点拟合与求旋转中心都求不出：走之前就拦
    if (!(s.dStepX > 0.0) || !(s.dStepY > 0.0) || !(s.dStepD > 0.0)) {
        return fail(pWhy, AsmErr::Config, QCoreApplication::translate("AsmCalibCore", "标定步长要大于 0（X %1 mm、Y %2 mm、D %3°）").arg(s.dStepX).arg(s.dStepY).arg(s.dStepD));
    }
    std::vector<align::Axis3> vec;   // 20261011 ZJH 12 个走位
    const align::AlignStatus e = align::generateCalibMovePositions(axisBase, asmCalibParamOf(s), plat, align::CalibMoveOption(), &vec);
    if (e != align::AlignStatus::Ok) {
        return fail(pWhy, AsmErr::Config, QCoreApplication::translate("AsmCalibCore", "生成标定走位失败（%1）").arg(statusWord(e)));
    }
    if (pOut) *pOut = vec;   // 20261011 ZJH 写出
    return AsmErr::None;     // 20261011 ZJH 成功
}

AsmErr asmCalibRefinePlan(const align::Axis3& axisBase, const align::Vec2& vBench, const AsmCalibWalkSettings& s,
                          const align::PlatformParam& plat, std::vector<align::Axis3>* pOut, QString* pWhy) {
    std::vector<align::Axis3> vec;   // 20261011 ZJH 3 个求精轴位
    const align::AlignStatus e = align::generateRefineMovePositions(axisBase, vBench, s.dRefineDeg, plat, align::CalibMoveOption(), &vec);
    // 20261011 ZJH 求精角 0 / ≥ 180° / 贴近 180° 的整数倍：分母 |sin| 为零，平台白走三步也求不出——走之前就拦
    if (e == align::AlignStatus::InvalidArgument) {
        return fail(pWhy, AsmErr::Config, QCoreApplication::translate("AsmCalibCore", "求精角 %1° 不能用（要在 0–180° 之间，且别贴近两端）").arg(s.dRefineDeg));
    }
    if (e != align::AlignStatus::Ok) {
        return fail(pWhy, AsmErr::Config, QCoreApplication::translate("AsmCalibCore", "生成求精走位失败（%1）").arg(statusWord(e)));
    }
    if (pOut) *pOut = vec;   // 20261011 ZJH 写出
    return AsmErr::None;     // 20261011 ZJH 成功
}

AsmErr asmSolveCalibCam(const AsmCalibCamWalk& walk, const align::Axis3& axisBase, const AsmCalibWalkSettings& s, align::HomographyDof eDof,
                        qint64 nTsMs, AsmCalibCamResult* pOut, QString* pWhy, int nRefineUsed) {
    const QString& strCam = walk.strCamera;   // 20261011 ZJH 相机名（报错点名）
    if (walk.vecImg.size() < static_cast<std::size_t>(align::kCalibMovePointCount)) {
        return fail(pWhy, AsmErr::CalibFailed, QCoreApplication::translate("AsmCalibCore", "相机「%1」的走位像点只有 %2 个（要 %3 个）")
                                                   .arg(strCam).arg(walk.vecImg.size()).arg(align::kCalibMovePointCount));
    }
    const align::CalibParam param = asmCalibParamOf(s);   // 20261011 ZJH 步长与求精角
    // 20261011 ZJH ① 九点：H、B、m、Q（对位库，BV 口径）
    align::CalibInfo info;
    align::AlignStatus e = align::calibrateNinePoint(walk.vecImg, param, axisBase, eDof, &info);
    if (e != align::AlignStatus::Ok) {
        return fail(pWhy, AsmErr::CalibFailed, QCoreApplication::translate("AsmCalibCore", "相机「%1」九点标定失败（%2）").arg(strCam, statusWord(e)));
    }
    // 20261011 ZJH ② φ：BV 九点标定恒 0，装配的单点求解要它（裁定 Q2a-5）
    AsmPhi phi;
    if (!asmPhiFromH(info.h, &phi)) {
        return fail(pWhy, AsmErr::CalibFailed, QCoreApplication::translate("AsmCalibCore", "相机「%1」的 H 退化，求不出图像与平台的夹角").arg(strCam));
    }
    info.dImageToPlatformDeg = phi.dDeg;
    // 20261011 ZJH ③ 求精：逐次更新 B（只用前 nRefineUsed 次；-1 = 全部）
    const int nAll = static_cast<int>(walk.vecRefine.size());                      // 20261011 ZJH 走了几次求精
    const int nUse = nRefineUsed < 0 ? nAll : std::min(nRefineUsed, nAll);         // 20261011 ZJH 用几次
    for (int k = 0; k < nUse; ++k) {
        e = align::executeRefine(walk.vecRefine.at(static_cast<std::size_t>(k)), s.dRefineDeg, &info);
        if (e != align::AlignStatus::Ok) {
            return fail(pWhy, AsmErr::CalibFailed, QCoreApplication::translate("AsmCalibCore", "相机「%1」第 %2 次求精失败（%3）").arg(strCam).arg(k + 1).arg(statusWord(e)));
        }
    }
    // 20261011 ZJH ④ 评价表（只提示，不拦；给了图幅才算视野）
    align::CalibEvaluation eval;
    const align::Vec2 vSize{static_cast<double>(walk.nImageW), static_cast<double>(walk.nImageH)};   // 20261011 ZJH 图幅
    e = align::evaluateCalibXyd(info, param.poseStep, (walk.nImageW > 0 && walk.nImageH > 0) ? &vSize : nullptr, &eval);
    if (e != align::AlignStatus::Ok) {
        return fail(pWhy, AsmErr::CalibFailed, QCoreApplication::translate("AsmCalibCore", "相机「%1」的标定评价算不出（%2）").arg(strCam, statusWord(e)));
    }
    // 20261011 ZJH ⑤ 逐点残差：九宫格 9 个点上 ‖H(Δu_k) − 步长_k‖
    std::vector<align::Vec2> vecSrc, vecDst;   // 20261011 ZJH 像素偏移 / 平台步长
    for (int k = 0; k < align::kCalibFitPointCount; ++k) {
        vecSrc.push_back(walk.vecImg.at(static_cast<std::size_t>(k)) - walk.vecImg.at(0));
        vecDst.push_back(align::Vec2{kGrid[k][0] * s.dStepX, kGrid[k][1] * s.dStepY});
    }
    double dMax = 0.0;                     // 20261011 ZJH 最大残差
    std::vector<align::Vec2> vecOffset;    // 20261011 ZJH 逐点偏差
    e = align::homographyMaxError(vecSrc, vecDst, info.h, &dMax, &vecOffset);
    if (e != align::AlignStatus::Ok) {
        return fail(pWhy, AsmErr::CalibFailed, QCoreApplication::translate("AsmCalibCore", "相机「%1」的拟合残差算不出（%2）").arg(strCam, statusWord(e)));
    }
    AsmCalibCamResult r;      // 20261011 ZJH 结果
    r.strCamera = strCam;
    r.info = info;
    r.eval = eval;
    r.bEvalOk = align::calibEvaluationAllOk(eval);
    r.bMirror = phi.bMirror;
    r.extra.vecAxes = QVector<align::Axis3>(walk.vecAxes.begin(), walk.vecAxes.end());   // 20261011 ZJH 走位轴位
    for (const align::Vec2& v : vecOffset) r.extra.vecResidual.push_back(std::hypot(v.dX, v.dY));   // 20261011 ZJH 逐点残差
    r.extra.dMaxResidual = dMax;
    r.extra.nTsMs = nTsMs;
    r.extra.strPosition = walk.strPosition;
    // 20261012 ZJH Q8 图幅随结果存进附带信息（机台示意画视野四角用）：宽高都知道才记，缺一个当不知道
    if (walk.nImageW > 0 && walk.nImageH > 0) {
        r.extra.nImageW = walk.nImageW;
        r.extra.nImageH = walk.nImageH;
    }
    if (pOut) *pOut = r;   // 20261011 ZJH 写出
    return AsmErr::None;   // 20261011 ZJH 成功
}

}   // namespace quartz::assembly
