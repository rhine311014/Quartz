// 20261011 ZJH Q4-T3 平台换算（设计 docs/superpowers/specs/2026-10-11-quartz-q4-platform-kin-design.md §2.2）
#include "AsmStageMotion.h"
#include <QCoreApplication>   // QCoreApplication::translate
#include <QStringList>

namespace quartz::assembly {

namespace {

// 20261011 ZJH 构型名（20261012 ZJH Q9a 挪成公共函数 asmStageKindName，这里留一个短名转调）
QString kindName(const align::StageParam& stage) {
    return asmStageKindName(stage);
}

// 20261011 ZJH 一个数的显示（3 位小数，负号用数学减号）
QString num3(double d) {
    return QString::number(d, 'f', 3).replace(QLatin1Char('-'), QStringLiteral("−"));
}

// 20261012 ZJH Q4 评审 A-5：转角的显示（4 位小数）——贴着允许转角时 3 位会写成「10.000° 超出 ±10.000°」
QString deg4(double d) {
    return QString::number(d, 'f', 4).replace(QLatin1Char('-'), QStringLiteral("−"));
}

// 20261012 ZJH 允许转角的显示（现场填的数，按原样短写：10 → 「10」、2.5 → 「2.5」）
QString limitDeg(double d) {
    return QString::number(d, 'g', 6);
}

// 20261012 ZJH Q9a 评审 B-M12：工作范围（mm）的显示，同上短写（原来借用 limitDeg，名不副实）
QString limitMm(double d) {
    return QString::number(d, 'g', 6);
}

}   // namespace

QString asmStageKindName(const align::StageParam& stage) {
    // 20261011 ZJH 构型名：UVW / θXY / XYθ 不译；20261012 ZJH Q9a 机械手要译
    switch (stage.eKind) {
    case align::StageKind::Uvw: return QStringLiteral("UVW");
    case align::StageKind::Dxy: return QStringLiteral("θXY");
    case align::StageKind::Xyd: return QStringLiteral("XYθ");
    case align::StageKind::Robot: return QCoreApplication::translate("AsmStageMotion", "机械手");
    }
    return QStringLiteral("?");   // 20261011 ZJH 越界值（validate 已拦）
}

AsmStageMotion::AsmStageMotion(std::shared_ptr<IAsmAxisDrive> pDrive, const align::StageParam& stage) : m_pDrive(std::move(pDrive)), m_stage(stage) {}

bool AsmStageMotion::moveAbsolute(const align::Axis3& target, int nTimeoutMs, const std::atomic_bool* pStop, bool* pbTimeout, QString* pErr) {
    if (pbTimeout) *pbTimeout = false;   // 20261011 ZJH 先当没超时
    if (!m_pDrive) {
        if (pErr) *pErr = QCoreApplication::translate("AsmStageMotion", "平台换算没有接实轴驱动");
        return false;
    }
    // 20261011 ZJH 虚拟 XYD 轴位就是平台坐标里的位姿（逻辑轴向 +1，裁定 Q4-R2）→ 逆解成实轴
    const align::Pose pose{target.dX, target.dY, target.dD};   // 20261011 ZJH 目标位姿
    align::AxisVec axes;                                         // 20261011 ZJH 实轴目标
    const align::AlignStatus e = align::stageInverse(m_stage, pose, &axes);
    if (e != align::AlignStatus::Ok) {   // 20261011 ZJH 转不到：不动平台
        if (pErr) *pErr = asmStageInverseError(m_stage, pose, e);
        return false;
    }
    return m_pDrive->moveAxes(axes, nTimeoutMs, pStop, pbTimeout, pErr);   // 20261011 ZJH 下发实轴并等到位
}

bool AsmStageMotion::currentAxis(align::Axis3* pOut, QString* pErr) {
    if (!m_pDrive) {
        if (pErr) *pErr = QCoreApplication::translate("AsmStageMotion", "平台换算没有接实轴驱动");
        return false;
    }
    align::AxisVec axes;   // 20261011 ZJH 实轴读数
    if (!m_pDrive->readAxes(&axes, pErr)) return false;
    align::Pose pose;      // 20261011 ZJH 正解出的虚拟位姿
    align::StageForwardDiag diag;   // 20261012 ZJH Q4 评审 A-5：四轴矛盾时点名矛盾的那两根与差值
    const align::AlignStatus e = align::stageForward(m_stage, axes, &pose, &diag);
    if (e != align::AlignStatus::Ok) {   // 20261011 ZJH 读数与机构对不上：读轴失败（拍照随之失败）
        if (pErr) *pErr = asmStageForwardError(m_stage, axes, e, &diag);
        return false;
    }
    if (pOut) *pOut = align::Axis3{pose.dX, pose.dY, pose.dDeg};
    return true;
}

QString asmAxesText(const align::StageParam& stage, const align::AxisVec& axes) {
    QStringList lst;   // 20261011 ZJH 每根一段
    for (int i = 0; i < axes.nCount && i < align::kStageAxisMax; ++i) {
        const QString strName = QString::fromStdString(align::stageAxisName(stage, i));   // 20261011 ZJH 轴名（数据，不译）
        lst << QStringLiteral("%1=%2").arg(strName.isEmpty() ? QString::number(i + 1) : strName, num3(axes.arrV[static_cast<std::size_t>(i)]));
    }
    return lst.join(QLatin1Char(' '));
}

QString asmStageInverseError(const align::StageParam& stage, const align::Pose& pose, align::AlignStatus eStatus, bool bStartPose) {
    const QString strKind = kindName(stage);   // 20261011 ZJH 构型名
    switch (eStatus) {
    case align::AlignStatus::OutOfRange:
        // 20261012 ZJH Q9a 机械手：够不着（TCP 到基座的平面距离不在工作范围里）——点名距离与范围
        if (stage.eKind == align::StageKind::Robot) {
            return QCoreApplication::translate("AsmStageMotion", "机械手逆解：%1离基座 %2 mm，不在工作范围 %3–%4 mm 里（够不着）")
                .arg(bStartPose ? QCoreApplication::translate("AsmStageMotion", "拍照时的 TCP ") : QCoreApplication::translate("AsmStageMotion", "目标 TCP "),
                     num3(align::robotReachMm(stage.robot, pose)), limitMm(stage.robot.dRMin), limitMm(stage.robot.dRMax));
        }
        if (bStartPose) {   // 20261012 ZJH Q4 评审 A-5：起点（拍照时的位姿）转不到——算不出本次实轴增量，不是目标的事
            return QCoreApplication::translate("AsmStageMotion", "%1 逆解：拍照时的平台转角 %2° 超出允许的 ±%3°（算不出本次实轴增量）")
                .arg(strKind, deg4(pose.dDeg), limitDeg(stage.uvw.dMaxDeg));
        }
        return QCoreApplication::translate("AsmStageMotion", "%1 逆解：目标转角 %2° 超出允许的 ±%3°（平台转不到）")
            .arg(strKind, deg4(pose.dDeg), limitDeg(stage.uvw.dMaxDeg));
    case align::AlignStatus::InvalidArgument:
        return QCoreApplication::translate("AsmStageMotion", "%1 逆解：平台参数不合法或目标位姿不是有限数（%2, %3, %4°）")
            .arg(strKind, num3(pose.dX), num3(pose.dY), num3(pose.dDeg));
    default:
        break;   // 20261011 ZJH 其余（非有限等）落到笼统说法
    }
    return QCoreApplication::translate("AsmStageMotion", "%1 逆解失败（%2, %3, %4°）").arg(strKind, num3(pose.dX), num3(pose.dY), num3(pose.dDeg));
}

QString asmStageForwardError(const align::StageParam& stage, const align::AxisVec& axes, align::AlignStatus eStatus, const align::StageForwardDiag* pDiag) {
    const QString strKind = kindName(stage);           // 20261011 ZJH 构型名
    const QString strAxes = asmAxesText(stage, axes);  // 20261011 ZJH 读数
    int nFirst = -1, nSecond = -1;                     // 20261011 ZJH 定转角的那对轴
    align::stageThetaPair(stage, &nFirst, &nSecond);
    const QString strA = QString::fromStdString(align::stageAxisName(stage, nFirst));    // 20261011 ZJH 那对的第一根
    const QString strB = QString::fromStdString(align::stageAxisName(stage, nSecond));   // 20261011 ZJH 第二根
    switch (eStatus) {
    case align::AlignStatus::NoSolution:
        return QCoreApplication::translate("AsmStageMotion", "%1 正解无解：%2、%3 的读数之差超出机构几何（%4）").arg(strKind, strA, strB, strAxes);
    case align::AlignStatus::OutOfRange:
        return QCoreApplication::translate("AsmStageMotion", "%1 正解：平台转角超出允许的 ±%2°（%3）").arg(strKind, limitDeg(stage.uvw.dMaxDeg), strAxes);
    case align::AlignStatus::Inconsistent:
        if (pDiag && pDiag->nAxisA >= 0 && pDiag->nAxisB >= 0) {   // 20261012 ZJH Q4 评审 A-5：点名矛盾的那两根与差值（分得清是不是量化级别的差）
            return QCoreApplication::translate("AsmStageMotion", "%1 四轴读数互相矛盾：%2、%3 差 %4 mm，超过门限 %5 mm（%6）")
                .arg(strKind, QString::fromStdString(align::stageAxisName(stage, pDiag->nAxisA)), QString::fromStdString(align::stageAxisName(stage, pDiag->nAxisB)),
                     num3(pDiag->dSpreadMm), num3(stage.uvw.dAgreeMm), strAxes);
        }
        return QCoreApplication::translate("AsmStageMotion", "%1 四轴读数互相矛盾，超过 %2 mm（%3）").arg(strKind, num3(stage.uvw.dAgreeMm), strAxes);
    case align::AlignStatus::InvalidArgument:
        return QCoreApplication::translate("AsmStageMotion", "%1 正解：平台参数不合法、实轴个数不对或读数不是有限数（%2）").arg(strKind, strAxes);
    default:
        break;   // 20261011 ZJH 其余落到笼统说法
    }
    return QCoreApplication::translate("AsmStageMotion", "%1 正解失败（%2）").arg(strKind, strAxes);
}

}   // namespace quartz::assembly
