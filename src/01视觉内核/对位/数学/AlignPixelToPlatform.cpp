// 20261005 ZJH BetterVision 对位复刻 P1-1：像素 ↔ 平台换算、目标轴修正、错误码的实现（接口说明见 AlignPixelToPlatform.h）
#include "AlignPixelToPlatform.h"
#include "AlignAngle.h"       // 20261014 ZJH Q10b-T1 rotateDeg：眼在手上的相机转角
#include "AlignHomography.h"  // projectH / inverseProjectH
#include "AlignVirtual.h"     // 20261006 ZJH P2-3 positionVirtualAxisIndex：Case3 对象虚拟时的轴位下标
#include <cstddef>            // std::size_t

namespace quartz::align {

namespace {

// 20261005 ZJH 乘轴符号：BV 只认「eDirectNegative → 取负」，符号 <0 取负、其余原样
double applySign(double dValue, int nSign) {
    return (nSign < 0) ? -dValue : dValue;  // 20261005 ZJH 负号取反，其余不变
}

// 20261005 ZJH 积分路径的公共前置检查：P1 只接 XYD、相机固定、非全局二维码
AlignStatus checkConvertSupported(const PlatformParam& plat, CalibMarkPatternMode eMode) {
    // 20261005 ZJH 非 XYD 平台归 P6
    if (plat.eType != PlatformType::XYD) {
        return AlignStatus::NotSupported;  // 20261005 ZJH 平台不支持
    }
    // 20261005 ZJH 相机装在轴上（c + e 相机运动项）归 P6
    // 20261014 ZJH Q10b-T1：随动（随 XY）与眼在手上（随 XY 与转角）也认——相机与旋转中心一起走，不要 c + e 项（裁定 Q10b-R2）
    if (plat.eCam != CamPlatformType::SepFix && plat.eCam != CamPlatformType::ShareXY && plat.eCam != CamPlatformType::ShareXYD) {
        return AlignStatus::NotSupported;  // 20261005 ZJH 相机安装不支持
    }
    // 20261005 ZJH 全局二维码走 H2(H1(Δu))，归 P6
    if (eMode == CalibMarkPatternMode::WholeDmCodeBoard) {
        return AlignStatus::NotSupported;  // 20261005 ZJH 标定方式不支持
    }
    return AlignStatus::Ok;  // 20261005 ZJH 支持
}

// 20261014 ZJH Q10b-T1 相机跟着旋转中心走（随 XY / 眼在手上）
bool cameraFollows(const PlatformParam& plat) {
    return plat.eCam == CamPlatformType::ShareXY || plat.eCam == CamPlatformType::ShareXYD;  // 20261031 ZJH 随 XY 或眼在手上
}

// 20261014 ZJH Q10b-T1 相机这一拍相对标定那一刻转了多少：眼在手上 θc = s_D·(a_d − Q_d)；其余 0
double cameraTurnDeg(const PlatformParam& plat, const Axis3& axisCur, const Axis3& axisBench) {
    if (plat.eCam != CamPlatformType::ShareXYD) return 0.0;   // 20261014 ZJH 固定 / 随 XY：相机不转
    return applySign(axisCur.dD - axisBench.dD, plat.sign.nD);   // 20261014 ZJH 直接驱动的 D：读数差就是转角
}

// 20261005 ZJH B' = B − Z(s ⊙ (a − Q))：当前轴位下基准 Mark 相对当前旋转中心的平台坐标
Vec2 shiftedBench(const CalibInfo& calib, const PlatformParam& plat, CalibMarkPatternMode eMode, const Axis3& axisCur,
                  const Axis3& axisBench) {
    // 20261014 ZJH Q10b-T1：相机跟着旋转中心一起平移（随 XY / 眼在手上）——基准点相对中心不动，不减拍照平移
    if (cameraFollows(plat)) return calib.vBenchPlatform;
    // 20261005 ZJH ΔA = s ⊙ (a − Q)（只 XY；D 不移动中心）
    const Vec2 vShift = axisDeltaToPlatformXY(Vec2{axisCur.dX - axisBench.dX, axisCur.dY - axisBench.dY}, plat.sign);
    const Vec2 vZeroed = applyZeroRule(vShift, plat.eType, eMode);  // 20261005 ZJH 按平台类型清零
    return calib.vBenchPlatform - vZeroed;  // 20261005 ZJH 平台 XY 平移对基准 Mark 平台坐标的影响方向相反（BAT:38253-38255）
}

}  // namespace

// ---------------------------------------------------------------------------
// 20261005 ZJH 轴 ↔ 平台增量
// ---------------------------------------------------------------------------

Vec2 axisDeltaToPlatformXY(const Vec2& vAxisDelta, const AxisSign& sign) {
    return Vec2{applySign(vAxisDelta.dX, sign.nX), applySign(vAxisDelta.dY, sign.nY)};  // 20261005 ZJH s ⊙ Δ
}

// 20261031 ZJH 平台增量换成轴增量：逐轴乘符号，XDPY 类再翻 Y
Axis3 platformDeltaToAxis(const Pose& poseDelta, const AxisSign& sign, PlatformType eType) {
    Axis3 axisOut{applySign(poseDelta.dX, sign.nX), applySign(poseDelta.dY, sign.nY),
                  applySign(poseDelta.dDeg, sign.nD)};  // 20261005 ZJH × s
    // 20261005 ZJH XDPY / XDPY1：Y 运动在另一台 Y 平台上完成，输出 Y 再取反一次（02 §2.2.2）
    if (eType == PlatformType::XDPY || eType == PlatformType::XDPY1) {
        axisOut.dY = -axisOut.dY;  // 20261005 ZJH 翻 Y
    }
    return axisOut;  // 20261005 ZJH 返回轴增量
}

// ---------------------------------------------------------------------------
// 20261005 ZJH 清零规则
// ---------------------------------------------------------------------------

Vec2 applyZeroRule(const Vec2& vAxisShift, PlatformType eType, CalibMarkPatternMode eMode) {
    // 20261005 ZJH XDPY / XDPY1：Y 平台不带产品，只清 ΔY
    if (eType == PlatformType::XDPY || eType == PlatformType::XDPY1) {
        return Vec2{vAxisShift.dX, 0.0};  // 20261005 ZJH 保留 ΔX
    }
    // 20261005 ZJH XYPD / XY / X / Y：坐标系固定在世界（标定姿态），不随轴走
    if (eType == PlatformType::XYPD || eType == PlatformType::XY || eType == PlatformType::X || eType == PlatformType::Y) {
        return Vec2{};  // 20261005 ZJH 全清
    }
    // 20261005 ZJH 其它平台（default 分支）：手动二维码 / 棋盘格标定的位置坐标系固定在靶标上
    if (eMode == CalibMarkPatternMode::ManualDmCode || eMode == CalibMarkPatternMode::ManualBoard) {
        return Vec2{};  // 20261005 ZJH 全清
    }
    return vAxisShift;  // 20261005 ZJH XYD、UVW 等：原样
}

// ---------------------------------------------------------------------------
// 20261005 ZJH 像素 → 平台
// ---------------------------------------------------------------------------

AlignStatus imageToPlatform(const CalibInfo& calib, const PlatformParam& plat, CalibMarkPatternMode eMode, const CoordPos& img,
                            const Axis3& axisCur, CoordPos* pOut, const Axis3* pBenchOverride) {
    // 20261005 ZJH 输出指针校验
    if (pOut == nullptr) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 参数非法
    }
    const AlignStatus eSup = checkConvertSupported(plat, eMode);  // 20261005 ZJH P1 支持范围
    // 20261005 ZJH 超出 P1 范围
    if (eSup != AlignStatus::Ok) {
        return eSup;  // 20261005 ZJH 透传
    }
    const Axis3& axisBench = (pBenchOverride != nullptr) ? *pBenchOverride : calib.axisBench;  // 20261005 ZJH Q（可被替换）
    const Vec2 vBenchNow = shiftedBench(calib, plat, eMode, axisCur, axisBench);  // 20261005 ZJH B'
    const double dTurn = cameraTurnDeg(plat, axisCur, axisBench);   // 20261014 ZJH Q10b-T1 眼在手上的相机转角（其余 0）
    // 20261005 ZJH θ_P = θ_img + φ，不规范化（S-NUM-07）；20261014 ZJH Q10b-T1 眼在手上再加相机转角
    const double dAngle = img.dAngle + calib.dImageToPlatformDeg + dTurn;
    CoordPos posOut;  // 20261005 ZJH 结果（成功才写出）
    Vec2 vDelta;      // 20261005 ZJH H(u − m)
    // 20261005 ZJH 主点：Δp = H(u − m)，运行时不扣 H(0)（K-01）
    if (!projectH(calib.h, img.vPos - calib.vBenchImage, &vDelta)) {
        return AlignStatus::Singular;  // 20261005 ZJH 投影失败
    }
    posOut.vPos = rotateDeg(vBenchNow + vDelta, dTurn);  // 20261005 ZJH P = B' + Δp；20261014 ZJH Q10b-T1 眼在手上：P = R(θc)·(B + Δp)（θc = 0 时原样）
    posOut.dAngle = dAngle;            // 20261005 ZJH 主点角度
    // 20261005 ZJH 4 个辅助点逐个换算：入算角度取主点角度（BAT:37635），任一失败整体失败
    for (std::size_t k = 0; k < static_cast<std::size_t>(kAuxPointCount); ++k) {
        // 20261005 ZJH 辅助点投影
        if (!projectH(calib.h, img.arrAux[k] - calib.vBenchImage, &vDelta)) {
            return AlignStatus::Singular;  // 20261005 ZJH 辅助点投影失败
        }
        posOut.arrAux[k] = rotateDeg(vBenchNow + vDelta, dTurn);  // 20261005 ZJH 辅助点平台坐标（20261014 ZJH Q10b-T1 同主点一起转）
        posOut.arrAuxAngle[k] = dAngle;         // 20261005 ZJH 辅助点角度 = 主点角度 + φ
    }
    *pOut = posOut;          // 20261005 ZJH 写出
    return AlignStatus::Ok;  // 20261005 ZJH 成功
}

// 20261031 ZJH 由位置下标与扩展序号算标定槽号
int calibSlotIndex(int nPosIndex, int nMarkNum, int nExIndex) {
    return nPosIndex + nMarkNum * nExIndex;  // 20261005 ZJH c = i + N·e
}

// 20261031 ZJH 判断某个标定槽是否属于目标侧
bool isTargetSlot(int nSlot, int nMarkNum, bool bSeparate) {
    // 20261005 ZJH 不分离、或 N 非法、或槽号为负：没有目标槽
    if (!bSeparate || nMarkNum <= 0 || nSlot < 0) {
        return false;  // 20261005 ZJH 不是目标槽
    }
    return (nSlot % nMarkNum) >= nMarkNum / 2;  // 20261005 ZJH 余数落在后半
}

// 20261031 ZJH 按槽号把像素坐标换成平台坐标：先核槽号、标定参数与支持范围，再进单槽换算
AlignStatus imageToPlatformSlot(const std::vector<CalibInfo>& vecCalib, const std::vector<CalibParam>& vecParam,
                                const PlatformParam& plat, const SlotLayout& layout, int nSlot, const CoordPos& img,
                                const Axis3& axisCur, CoordPos* pOut) {
    // 20261005 ZJH 输出与位置数校验
    if (pOut == nullptr || layout.nMarkNum <= 0) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 参数非法
    }
    // 20261005 ZJH 槽上限：扩展开时 N·(Max+1)，否则 N（BAT:38122-38134）
    const int nSlotLimit = layout.bExtensionEnabled ? layout.nMarkNum * (layout.nExtensionMax + 1) : layout.nMarkNum;
    // 20261005 ZJH 槽号越界或超出标定容器
    if (nSlot < 0 || nSlot >= nSlotLimit || nSlot >= static_cast<int>(vecCalib.size())) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 越界
    }
    const int nRem = nSlot % layout.nMarkNum;  // 20261005 ZJH 位置余数 r（标定参数按 r 取）
    // 20261005 ZJH 标定参数缺失（BV m_vpCalibrateParam[r] 为空）
    if (nRem >= static_cast<int>(vecParam.size())) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 参数缺失
    }
    const CalibParam& param = vecParam[static_cast<std::size_t>(nRem)];  // 20261005 ZJH 本位置标定参数
    // 20261005 ZJH 该位置启用畸变校正：P1 不支持（S-CAL-13），不静默跳过
    if (param.nEnableDisCor != 0) {
        return AlignStatus::NotSupported;  // 20261005 ZJH 畸变不支持
    }
    const int nHalf = layout.nMarkNum / 2;  // 20261005 ZJH N/2
    const bool bXypd = (plat.eType == PlatformType::XYPD);  // 20261005 ZJH 是否 XYPD
    // 20261005 ZJH 分离 + 像素映射的映射分支（非 XYPD 的目标槽、XYPD 的对象槽）归 P6（BAT:37715-38119）
    if (layout.bSeparate && layout.bSeparatePixelMap && ((!bXypd && nRem >= nHalf) || (bXypd && nRem < nHalf))) {
        return AlignStatus::NotSupported;  // 20261005 ZJH 像素映射分支不支持
    }
    const CalibInfo& calib = vecCalib[static_cast<std::size_t>(nSlot)];  // 20261005 ZJH 本槽标定
    // 20261005 ZJH 不读目标平台坐标时要求 Valid（BAT:38150-38156）
    if (!layout.bReadTargetPlatformPos && !calib.bValid) {
        return AlignStatus::CalibInvalid;  // 20261005 ZJH 标定无效
    }
    const Axis3* pBenchOverride = nullptr;  // 20261005 ZJH Q 替换（缺省不替换）
    // 20261005 ZJH eAlignOnObject：分离 ∧ 读轴关联 ∧ 非 XYPD ∧ 目标槽 → 用对象槽 c − N/2 的 Q（BAT:38188-38192）
    if (layout.bSeparate && !layout.bSeparatePixelMap && !bXypd && nRem >= nHalf &&
        layout.eTarAutoCalib == TargetAutoCalibAlignMode::OnObject) {
        pBenchOverride = &vecCalib[static_cast<std::size_t>(nSlot - nHalf)].axisBench;  // 20261005 ZJH 对象槽 Q
    }
    // 20261005 ZJH 进入单槽换算
    return imageToPlatform(calib, plat, param.eMarkPattern, img, axisCur, pOut, pBenchOverride);
}

// 20261031 ZJH 对位时把对象各位置的像素结果逐个换成平台坐标，失败的位置保留旧值
AlignStatus objectPlatformPosForAlign(const std::vector<CalibInfo>& vecCalib, const std::vector<CalibParam>& vecParam,
                                      const PlatformParam& plat, const SlotLayout& layout, int nExIndex,
                                      const std::vector<CoordPos>& vecImg, const std::vector<Axis3>& vecAxis,
                                      std::vector<CoordPos>* pvecInOutPlat, std::vector<bool>* pvecOk,
                                      std::vector<AlignStatus>* pvecStatus) {
    // 20261005 ZJH 输出指针与位置数校验
    if (pvecInOutPlat == nullptr || pvecOk == nullptr || layout.nMarkNum <= 0) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 参数非法
    }
    // 20261005 ZJH XY / XYPD 的 Mark0 归一、相机装在轴上的换算重载都在 P6：整体拒绝，免得 K-11 拿旧值静默继续
    if (plat.eType != PlatformType::XYD || plat.eCam != CamPlatformType::SepFix) {
        return AlignStatus::NotSupported;  // 20261005 ZJH 平台 / 相机安装不支持
    }
    const std::size_t uCount = static_cast<std::size_t>(layout.nMarkNum);  // 20261005 ZJH 位置数 N（BV 循环上界 m_iMarkNum）
    // 20261005 ZJH 搜索结果、轴位、旧平台坐标都要有 N 个（BV .at() 越界抛异常，本库先校验）
    if (vecImg.size() < uCount || vecAxis.size() < uCount || pvecInOutPlat->size() < uCount) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 个数不足
    }
    std::vector<bool> vecOk(uCount, false);                         // 20261005 ZJH 逐位置 OK 标志
    std::vector<AlignStatus> vecStatus(uCount, AlignStatus::Ok);    // 20261005 ZJH 逐位置换算结果
    // 20261005 ZJH 逐位置换算（BAT:21445-21480）
    for (std::size_t i = 0; i < uCount; ++i) {
        const int nSlot = calibSlotIndex(static_cast<int>(i), layout.nMarkNum, nExIndex);  // 20261005 ZJH 槽 c = i + N·e
        CoordPos posPlat;  // 20261005 ZJH 本位置换算结果（成功才拷回）
        // 20261005 ZJH 单槽换算：失败时 posPlat 不被写，下面也不拷回
        vecStatus[i] = imageToPlatformSlot(vecCalib, vecParam, plat, layout, nSlot, vecImg[i], vecAxis[i], &posPlat);
        // 20261005 ZJH 换算成功才覆盖；失败保持调用方传入的旧值（BV 失败不写 m_ObjectMarkPlatformPos.m_vPos[i]）
        if (vecStatus[i] == AlignStatus::Ok) {
            (*pvecInOutPlat)[i] = posPlat;  // 20261005 ZJH 写回本位置平台坐标
        }
        vecOk[i] = true;  // 20261005 ZJH K-11：换算失败也置 OK（BAT:21478，照抄）
    }
    *pvecOk = vecOk;  // 20261005 ZJH 写出 OK 标志
    // 20261005 ZJH 调用方要逐位置状态时写出
    if (pvecStatus != nullptr) {
        *pvecStatus = vecStatus;  // 20261005 ZJH 写出换算状态
    }
    return AlignStatus::Ok;  // 20261005 ZJH BV 这一步恒「成功」
}

// ---------------------------------------------------------------------------
// 20261005 ZJH 平台 → 像素
// ---------------------------------------------------------------------------

AlignStatus platformToImage(const CalibInfo& calib, const PlatformParam& plat, CalibMarkPatternMode eMode, const Vec2& vPlat,
                            const Axis3& axisCur, Vec2* pImg, const Axis3* pBenchOverride) {
    // 20261005 ZJH 输出指针校验
    if (pImg == nullptr) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 参数非法
    }
    const AlignStatus eSup = checkConvertSupported(plat, eMode);  // 20261005 ZJH P1 支持范围
    // 20261005 ZJH 超出 P1 范围
    if (eSup != AlignStatus::Ok) {
        return eSup;  // 20261005 ZJH 透传
    }
    const Axis3& axisBench = (pBenchOverride != nullptr) ? *pBenchOverride : calib.axisBench;  // 20261005 ZJH Q
    const Vec2 vBenchNow = shiftedBench(calib, plat, eMode, axisCur, axisBench);  // 20261005 ZJH B'（与正向同一清零表）
    // 20261005 ZJH d = P − B'：图像偏差带来的平台距离；20261014 ZJH Q10b-T1 眼在手上先把 P 转回标定朝向（θc = 0 时原样）
    const Vec2 vDist = rotateDeg(vPlat, -cameraTurnDeg(plat, axisCur, axisBench)) - vBenchNow;
    Vec2 vImgOffset;                       // 20261005 ZJH δ = H⁻¹(d)
    // 20261005 ZJH H 不可逆或逆投影失败
    if (!inverseProjectH(calib.h, vDist, &vImgOffset)) {
        return AlignStatus::Singular;  // 20261005 ZJH 失败
    }
    *pImg = calib.vBenchImage + vImgOffset;  // 20261005 ZJH u = m + δ
    return AlignStatus::Ok;                  // 20261005 ZJH 成功
}

// ---------------------------------------------------------------------------
// 20261005 ZJH 目标轴修正
// ---------------------------------------------------------------------------

int objectAxisIndexForTarget(AlignCase eCase, TargetMoveType eMove, int nTargetIndex, int nMarkNum, int nObjAxisCount) {
    int nIndex = -1;  // 20261005 ZJH 结果下标
    const bool bByPlatform = (eMove == TargetMoveType::MoveByPlatform);  // 20261005 ZJH 目标是否随平台移动
    // 20261005 ZJH 按分派情形取对象轴位
    if (eCase == AlignCase::NotSeparate) {
        nIndex = bByPlatform ? nTargetIndex : nObjAxisCount - 1;  // 20261005 ZJH Case1：[i] 或 [K−1]
    } else if (eCase == AlignCase::SeparateVirtual) {             // 20261031 ZJH 分离且位置虚拟
        const int nHalf = nMarkNum / 2;  // 20261006 ZJH P2-3 Case3：N/2
        // 20261006 ZJH N/2 为 0 时取模无意义
        if (nHalf <= 0) {
            return -1;  // 20261006 ZJH 非法
        }
        nIndex = nTargetIndex % nHalf;  // 20261006 ZJH Case3：恒 [i mod N/2]，不看随平台（BAT:36024-36025）
    } else {            // 20261031 ZJH 分离、非虚拟
        const int nHalf = nMarkNum / 2;  // 20261005 ZJH N/2
        // 20261005 ZJH N/2 为 0 时取模无意义
        if (bByPlatform && nHalf <= 0) {
            return -1;  // 20261005 ZJH 非法
        }
        nIndex = bByPlatform ? (nTargetIndex % nHalf) : (nObjAxisCount / 2 - 1);  // 20261005 ZJH Case2：[i mod N/2] 或 [K/2−1]
    }
    // 20261005 ZJH 下标越界（BV 会越界访问，【修】为返回 −1）
    if (nIndex < 0 || nIndex >= nObjAxisCount) {
        return -1;  // 20261005 ZJH 越界
    }
    return nIndex;  // 20261005 ZJH 返回下标
}

// 20261031 ZJH 算目标侧的轴位修正量：对象拍照轴位与目标拍照轴位之差，再按平台类型套规则
AlignStatus targetAxisCorrection(const std::vector<Axis3>& vecObjAxis, const Axis3& axisTar, int nTargetIndex, int nMarkNum,
                                 const AxisSign& sign, const TargetAxisRule& rule, Vec2* pvDelta) {
    // 20261005 ZJH 输出指针与对象轴位校验
    if (pvDelta == nullptr || vecObjAxis.empty()) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 参数非法
    }
    const int nCount = static_cast<int>(vecObjAxis.size());  // 20261005 ZJH 对象轴位个数 K
    int nIdx = objectAxisIndexForTarget(rule.eCase, rule.eTargetMove, nTargetIndex, nMarkNum, nCount);  // 20261005 ZJH A_obj 下标
    // 20261006 ZJH P2-3 Case3 且对象虚拟：A_obj 取模式对应的轴位（0→[0]、1→[2]、2→[0]、3→[1]，BAT:36031-36066）
    if (rule.eCase == AlignCase::SeparateVirtual && rule.nObjectVirtualMode >= 0) {
        nIdx = positionVirtualAxisIndex(false, rule.nObjectVirtualMode);  // 20261006 ZJH 模式非法给 −1（下面按越界拒，BV default return FALSE）
        // 20261006 ZJH 越出对象轴位表
        if (nIdx >= nCount) {
            nIdx = -1;  // 20261006 ZJH 按越界
        }
    }
    // 20261005 ZJH 下标越界
    if (nIdx < 0) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 越界
    }
    const Axis3& axisObj = vecObjAxis[static_cast<std::size_t>(nIdx)];  // 20261005 ZJH A_obj
    // 20261005 ZJH Δ = s ⊙ (A_obj − A_tar,i)
    Vec2 vDelta = axisDeltaToPlatformXY(Vec2{axisObj.dX - axisTar.dX, axisObj.dY - axisTar.dY}, sign);
    const bool bCase1 = (rule.eCase == AlignCase::NotSeparate);  // 20261005 ZJH 是否 Case1
    // 20261005 ZJH 按平台类型套规则表（02 §2.5.3）
    if (rule.eType == PlatformType::XDPY || rule.eType == PlatformType::XDPY1) {
        vDelta.dY = 0.0;  // 20261005 ZJH Y 平台不带产品：Δy = 0
    } else if (rule.eType == PlatformType::XYPD || rule.eType == PlatformType::X || rule.eType == PlatformType::Y) {  // 20261031 ZJH XYPD、X、Y 平台
        vDelta = Vec2{};  // 20261005 ZJH 坐标系固定在世界：不修
    } else if (rule.eType == PlatformType::XY) {        // 20261031 ZJH XY 平台
        // 20261005 ZJH XY：Case1 单相机多 Mark 未焊接时用对象最后轴位且反号，其余情形 0
        if (bCase1 && rule.bXySingleCamMultiMarkNoWeld) {
            const Axis3& axisLast = vecObjAxis.back();  // 20261005 ZJH A_obj,last
            const Vec2 vLast = axisDeltaToPlatformXY(Vec2{axisLast.dX - axisTar.dX, axisLast.dY - axisTar.dY}, sign);  // 20261005 ZJH s⊙(A_last − A_tar)
            vDelta = -vLast;  // 20261005 ZJH 反号（BAT:33641-33642）
        } else {              // 20261031 ZJH 其余情形
            vDelta = Vec2{};  // 20261005 ZJH 不修
        }
    } else if (bCase1) {      // 20261031 ZJH Case1 的其它平台
        // 20261005 ZJH Case1 其它平台：手动标定的位置不修
        if (rule.bManualCalibMode) {
            vDelta = Vec2{};  // 20261005 ZJH 不修
        }
    } else {                  // 20261031 ZJH 非 Case1（分离）的其它平台
        // 20261005 ZJH Case2 其它平台：手动标定、或固定虚拟坐标 ∧ 像素映射，不修
        if (rule.bManualCalibMode || rule.bFixedVirtualPixelMap) {
            vDelta = Vec2{};  // 20261005 ZJH 不修
        }
    }
    // 20261005 ZJH Case2 目标固定补偿开启：再扣标定轴差 s⊙(Q_obj,0 − Q_tar,N/2)（BAT:34566-34581，平台规则之后执行）
    if (!bCase1 && rule.bEnableTargetFixOffset) {
        // 20261031 ZJH 对象首位与目标后半首位的标定轴位差，乘轴向符号
        const Vec2 vCalibShift = axisDeltaToPlatformXY(
            Vec2{rule.axisObjCalib0.dX - rule.axisTarCalibHalf.dX, rule.axisObjCalib0.dY - rule.axisTarCalibHalf.dY}, sign);  // 20261005 ZJH 标定轴差
        vDelta = vDelta - vCalibShift;  // 20261005 ZJH Δ −= s⊙ΔQ
    }
    *pvDelta = vDelta;       // 20261005 ZJH 写出
    return AlignStatus::Ok;  // 20261005 ZJH 成功
}

// 20261031 ZJH 把轴位修正量从目标点及其辅助点上减掉
CoordPos applyTargetAxisCorrection(const CoordPos& posTarget, const Vec2& vDelta) {
    CoordPos posOut = posTarget;  // 20261005 ZJH 复制（角度不动）
    posOut.vPos = posTarget.vPos - vDelta;  // 20261005 ZJH 主点 T' = T − Δ
    // 20261005 ZJH 辅助点同步平移（BAT:34587 CCoordPos::Offset 连辅助点一起）
    for (std::size_t k = 0; k < static_cast<std::size_t>(kAuxPointCount); ++k) {
        posOut.arrAux[k] = posTarget.arrAux[k] - vDelta;  // 20261005 ZJH 辅助点平移
    }
    return posOut;  // 20261005 ZJH 返回修正后的目标点
}

// ---------------------------------------------------------------------------
// 20261005 ZJH 错误码
// ---------------------------------------------------------------------------

int alignErrorUiCode(AlignError eErr) {
    const int nCode = static_cast<int>(eErr);  // 20261005 ZJH −1…−10
    // 20261005 ZJH 只有 −10…−1 有界面错误号
    if (nCode >= static_cast<int>(AlignError::PlatformOffsetCalcFailed) && nCode <= static_cast<int>(AlignError::CalibEmpty)) {
        return kAlignErrorUiBase + (-nCode - 1);  // 20261005 ZJH −1 → 7100，−10 → 7109
    }
    return 0;  // 20261005 ZJH None 等无界面号
}

// 20261031 ZJH 拼「Err:码 」前缀，接在状态栏与日志的错误说明前面
std::string alignErrorPrefix(AlignError eErr) {
    return "Err:" + std::to_string(static_cast<int>(eErr)) + " ";  // 20261005 ZJH "Err:%d "
}

// 20261031 ZJH 整数转对位错误码，只认 0 与负 1 到负 10
bool alignErrorFromInt(int nCode, AlignError* pErr) {
    // 20261005 ZJH 合法范围：0 与 −10…−1
    if (pErr == nullptr || nCode > 0 || nCode < static_cast<int>(AlignError::PlatformOffsetCalcFailed)) {
        return false;  // 20261005 ZJH 非法
    }
    *pErr = static_cast<AlignError>(nCode);  // 20261005 ZJH 写出
    return true;                             // 20261005 ZJH 成功
}

}  // namespace quartz::align
