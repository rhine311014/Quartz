// 20261011 ZJH Q4-T3 平台换算（设计 docs/superpowers/specs/2026-10-11-quartz-q4-platform-kin-design.md §2.2）
#include "AsmStageMotion.h"
#include <QCoreApplication>   // QCoreApplication::translate
#include <QStringList>

namespace quartz::assembly {

namespace {

// 20261011 ZJH 构型名（20261012 ZJH Q9a 挪成公共函数 asmStageKindName，这里留一个短名转调）
QString kindName(const align::StageParam& stage) {
    return asmStageKindName(stage);  // 20261031 ZJH 转调公共函数
}

// 20261011 ZJH 一个数的显示（3 位小数，负号用数学减号）
QString num3(double d) {
    return QString::number(d, 'f', 3).replace(QLatin1Char('-'), QStringLiteral("−"));  // 20261031 ZJH 3 位小数，ASCII 负号换成数学减号
}

// 20261012 ZJH Q4 评审 A-5：转角的显示（4 位小数）——贴着允许转角时 3 位会写成「10.000° 超出 ±10.000°」
QString deg4(double d) {
    return QString::number(d, 'f', 4).replace(QLatin1Char('-'), QStringLiteral("−"));  // 20261031 ZJH 4 位小数，ASCII 负号换成数学减号
}

// 20261012 ZJH 允许转角的显示（现场填的数，按原样短写：10 → 「10」、2.5 → 「2.5」）
QString limitDeg(double d) {
    return QString::number(d, 'g', 6);  // 20261031 ZJH 最多 6 位有效数字，去掉多余的零
}

// 20261012 ZJH Q9a 评审 B-M12：工作范围（mm）的显示，同上短写（原来借用 limitDeg，名不副实）
QString limitMm(double d) {
    return QString::number(d, 'g', 6);  // 20261031 ZJH 最多 6 位有效数字，去掉多余的零
}

}   // namespace

// 20261031 ZJH 构型名：按平台参数里的种类取
QString asmStageKindName(const align::StageParam& stage) {
    return asmStageKindNameOf(stage.eKind);   // 20261014 ZJH Q11a-T1 名字只看种类
}

// 20261014 ZJH Q11a-T1 构型名（只看种类）
QString asmStageKindNameOf(align::StageKind eKind) {
    // 20261011 ZJH 构型名：UVW / θXY / XYθ 不译；20261012 ZJH Q9a 机械手要译
    switch (eKind) {
    case align::StageKind::Uvw: return QStringLiteral("UVW");  // 20261031 ZJH UVW 平台
    case align::StageKind::Dxy: return QStringLiteral("θXY");  // 20261031 ZJH θXY 平台
    case align::StageKind::Xyd: return QStringLiteral("XYθ");  // 20261031 ZJH XYθ 平台
    case align::StageKind::Robot: return QCoreApplication::translate("AsmStageMotion", "机械手");  // 20261031 ZJH 机械手（要译）
    }
    return QStringLiteral("?");   // 20261011 ZJH 越界值（validate 已拦）
}

// 20261014 ZJH Q11a-T1 构造时核轴数
AsmStageMotion::AsmStageMotion(std::shared_ptr<IAsmAxisDrive> pDrive, const align::StageParam& stage) : m_pDrive(std::move(pDrive)), m_stage(stage) {
    // 20261014 ZJH Q11a-T1：驱动的实轴根数要等于构型的——不等时下发会被驱动按「轴数不对」拒，读轴会被正解拒，原因都绕；这里一次说清
    if (m_pDrive && m_pDrive->axisCount() != align::stageAxisCount(m_stage)) {
        const QString strKind = m_pDrive->driveInfo().strKind;   // 20261014 ZJH 驱动种类（报错点名）
        // 20261014 ZJH 轴数不符：之后每次调用都拒并点名（一次多参数替换）
        m_strBad = QCoreApplication::translate("AsmStageMotion", "%1有 %2 根实轴，%3 平台要 %4 根（轴数不对，运动输出接错了）")
                       .arg(strKind.isEmpty() ? QCoreApplication::translate("AsmStageMotion", "运动输出") : strKind,
                            QString::number(m_pDrive->axisCount()), asmStageKindName(m_stage), QString::number(align::stageAxisCount(m_stage)));
    }
}

// 20261014 ZJH Q11a-T1 转交驱动
AsmDriveInfo AsmStageMotion::driveInfo() const {
    return m_pDrive ? m_pDrive->driveInfo() : AsmDriveInfo{};   // 20261014 ZJH Q11a-T1 转交驱动（没接 = 不详、停不住）
}

// 20261031 ZJH 下发虚拟目标：先核驱动与轴数，再逆解成实轴，最后交驱动走到位
bool AsmStageMotion::moveAbsolute(const align::Axis3& target, int nTimeoutMs, const std::atomic_bool* pStop, bool* pbTimeout, QString* pErr) {
    if (pbTimeout) *pbTimeout = false;   // 20261011 ZJH 先当没超时
    if (!m_pDrive) {                     // 20261031 ZJH 没接实轴驱动：配置不完整
        if (pErr) *pErr = QCoreApplication::translate("AsmStageMotion", "平台换算没有接实轴驱动");  // 20261031 ZJH 说明原因
        return false;            // 20261031 ZJH 不下发
    }
    if (!m_strBad.isEmpty()) {   // 20261014 ZJH Q11a-T1 轴数不符：一笔都不下发
        if (pErr) *pErr = m_strBad;   // 20261014 ZJH 点名轴数不符
        return false;   // 20261014 ZJH 不下发
    }
    // 20261011 ZJH 虚拟 XYD 轴位就是平台坐标里的位姿（逻辑轴向 +1，裁定 Q4-R2）→ 逆解成实轴
    const align::Pose pose{target.dX, target.dY, target.dD};   // 20261011 ZJH 目标位姿
    align::AxisVec axes;                                         // 20261011 ZJH 实轴目标
    const align::AlignStatus e = align::stageInverse(m_stage, pose, &axes);  // 20261031 ZJH 逆解：虚拟位姿算出各实轴目标
    if (e != align::AlignStatus::Ok) {   // 20261011 ZJH 转不到：不动平台
        if (pErr) *pErr = asmStageInverseError(m_stage, pose, e);            // 20261031 ZJH 点名构型、目标与超限原因
        return false;                    // 20261031 ZJH 不动平台
    }
    return m_pDrive->moveAxes(axes, nTimeoutMs, pStop, pbTimeout, pErr);   // 20261011 ZJH 下发实轴并等到位
}

// 20261031 ZJH 读轴：读实轴读数，正解成虚拟 XYD 位姿
bool AsmStageMotion::currentAxis(align::Axis3* pOut, QString* pErr) {
    if (!m_pDrive) {  // 20261031 ZJH 没接实轴驱动
        if (pErr) *pErr = QCoreApplication::translate("AsmStageMotion", "平台换算没有接实轴驱动");  // 20261031 ZJH 说明原因
        return false;            // 20261031 ZJH 读轴失败
    }
    if (!m_strBad.isEmpty()) {   // 20261014 ZJH Q11a-T1 轴数不符：不读（读回来也正解不出）
        if (pErr) *pErr = m_strBad;   // 20261014 ZJH 点名轴数不符
        return false;   // 20261014 ZJH 不读
    }
    align::AxisVec axes;   // 20261011 ZJH 实轴读数
    if (!m_pDrive->readAxes(&axes, pErr)) return false;  // 20261031 ZJH 读不到实轴：原因由驱动给
    align::Pose pose;      // 20261011 ZJH 正解出的虚拟位姿
    align::StageForwardDiag diag;   // 20261012 ZJH Q4 评审 A-5：四轴矛盾时点名矛盾的那两根与差值
    const align::AlignStatus e = align::stageForward(m_stage, axes, &pose, &diag);  // 20261031 ZJH 正解：实轴读数算出虚拟位姿，顺带拿诊断
    if (e != align::AlignStatus::Ok) {   // 20261011 ZJH 读数与机构对不上：读轴失败（拍照随之失败）
        if (pErr) *pErr = asmStageForwardError(m_stage, axes, e, &diag);            // 20261031 ZJH 点名构型、读数与矛盾的轴
        return false;                    // 20261031 ZJH 读轴失败，不拿 0 当轴位
    }
    if (pOut) *pOut = align::Axis3{pose.dX, pose.dY, pose.dDeg};                    // 20261031 ZJH 虚拟轴位：X、Y、转角
    return true;  // 20261031 ZJH 读轴成功
}

// 20261014 ZJH Q11a-T1（裁定 Q11a-R2）唯一装配口
std::shared_ptr<IAsmMotion> asmMotionOf(std::shared_ptr<IAsmAxisDrive> pDrive, const align::StageParam& stage, QString* pErr) {
    if (!pDrive) {   // 20261014 ZJH 没有驱动
        // 20261014 ZJH 点名：没有驱动
        if (pErr) *pErr = QCoreApplication::translate("AsmStageMotion", "运动输出没有实轴驱动");
        return nullptr;   // 20261014 ZJH 接不成
    }
    const int nNeed = align::stageAxisCount(stage);   // 20261014 ZJH 构型要几根实轴
    if (pDrive->axisCount() != nNeed) {               // 20261014 ZJH 驱动的根数不对：装配期就拒（原来要到第一笔下发才报）
        const QString strKind = pDrive->driveInfo().strKind;   // 20261014 ZJH 驱动种类
        if (pErr) {   // 20261014 ZJH 调用方要原因才写
            // 20261014 ZJH 点名驱动、根数与构型（一次多参数替换）
            *pErr = QCoreApplication::translate("AsmStageMotion", "%1有 %2 根实轴，%3 平台要 %4 根（轴数不对，运动输出接错了）")
                        .arg(strKind.isEmpty() ? QCoreApplication::translate("AsmStageMotion", "运动输出") : strKind,
                             QString::number(pDrive->axisCount()), asmStageKindName(stage), QString::number(nNeed));
        }
        return nullptr;   // 20261014 ZJH 接不成
    }
    if (stage.eKind == align::StageKind::Xyd) {   // 20261014 ZJH XYθ：实轴就是虚拟轴
        // 20261014 ZJH 仿真 / PLC 驱动自己就是虚拟接口：直接交它（老路径逐字节不变，ADR 0011）；别的驱动（机械手、周期交换、运动插件）包一层恒等换算
        if (std::shared_ptr<IAsmMotion> pDirect = std::dynamic_pointer_cast<IAsmMotion>(pDrive)) return pDirect;
    }
    return std::make_shared<AsmStageMotion>(std::move(pDrive), stage);   // 20261014 ZJH 物理平台（或不是虚拟接口的驱动）：包平台换算
}

// 20261031 ZJH 实轴读数拼成一句「轴名=读数」，轴间空格隔开
QString asmAxesText(const align::StageParam& stage, const align::AxisVec& axes) {
    QStringList lst;   // 20261011 ZJH 每根一段
    // 20261031 ZJH 逐根实轴，最多到实轴上限
    for (int i = 0; i < axes.nCount && i < align::kStageAxisMax; ++i) {
        const QString strName = QString::fromStdString(align::stageAxisName(stage, i));   // 20261011 ZJH 轴名（数据，不译）
        lst << QStringLiteral("%1=%2").arg(strName.isEmpty() ? QString::number(i + 1) : strName, num3(axes.arrV[static_cast<std::size_t>(i)]));  // 20261031 ZJH 轴名空时用序号代替
    }
    return lst.join(QLatin1Char(' '));  // 20261031 ZJH 交回整句
}

// 20261031 ZJH 逆解失败的说明：按失败种类分别点名原因
QString asmStageInverseError(const align::StageParam& stage, const align::Pose& pose, align::AlignStatus eStatus, bool bStartPose) {
    const QString strKind = kindName(stage);   // 20261011 ZJH 构型名
    // 20261031 ZJH 按逆解的状态码分情况
    switch (eStatus) {
    case align::AlignStatus::OutOfRange:       // 20261031 ZJH 超出允许：机械手是够不着，其余是转角超限
        // 20261012 ZJH Q9a 机械手：够不着（TCP 到基座的平面距离不在工作范围里）——点名距离与范围
        if (stage.eKind == align::StageKind::Robot) {
            // 20261031 ZJH 机械手：点名到基座的距离与工作范围
            return QCoreApplication::translate("AsmStageMotion", "机械手逆解：%1离基座 %2 mm，不在工作范围 %3–%4 mm 里（够不着）")
                .arg(bStartPose ? QCoreApplication::translate("AsmStageMotion", "拍照时的 TCP ") : QCoreApplication::translate("AsmStageMotion", "目标 TCP "),
                     num3(align::robotReachMm(stage.robot, pose)), limitMm(stage.robot.dRMin), limitMm(stage.robot.dRMax));
        }
        if (bStartPose) {   // 20261012 ZJH Q4 评审 A-5：起点（拍照时的位姿）转不到——算不出本次实轴增量，不是目标的事
            // 20261031 ZJH 起点就转不到：算不出增量
            return QCoreApplication::translate("AsmStageMotion", "%1 逆解：拍照时的平台转角 %2° 超出允许的 ±%3°（算不出本次实轴增量）")
                .arg(strKind, deg4(pose.dDeg), limitDeg(stage.uvw.dMaxDeg));
        }
        // 20261031 ZJH 目标转角超出允许
        return QCoreApplication::translate("AsmStageMotion", "%1 逆解：目标转角 %2° 超出允许的 ±%3°（平台转不到）")
            .arg(strKind, deg4(pose.dDeg), limitDeg(stage.uvw.dMaxDeg));
    case align::AlignStatus::InvalidArgument:  // 20261031 ZJH 参数不合法或位姿不是有限数
        // 20261031 ZJH 点名构型与位姿三个分量
        return QCoreApplication::translate("AsmStageMotion", "%1 逆解：平台参数不合法或目标位姿不是有限数（%2, %3, %4°）")
            .arg(strKind, num3(pose.dX), num3(pose.dY), num3(pose.dDeg));
    default:     // 20261031 ZJH 其余状态
        break;   // 20261011 ZJH 其余（非有限等）落到笼统说法
    }
    // 20261031 ZJH 笼统说法：只给构型与位姿
    return QCoreApplication::translate("AsmStageMotion", "%1 逆解失败（%2, %3, %4°）").arg(strKind, num3(pose.dX), num3(pose.dY), num3(pose.dDeg));
}

// 20261031 ZJH 正解失败的说明：按失败种类点名读数与原因
QString asmStageForwardError(const align::StageParam& stage, const align::AxisVec& axes, align::AlignStatus eStatus, const align::StageForwardDiag* pDiag) {
    const QString strKind = kindName(stage);           // 20261011 ZJH 构型名
    const QString strAxes = asmAxesText(stage, axes);  // 20261011 ZJH 读数
    int nFirst = -1, nSecond = -1;                     // 20261011 ZJH 定转角的那对轴
    align::stageThetaPair(stage, &nFirst, &nSecond);   // 20261031 ZJH 取定转角的那对轴的下标
    const QString strA = QString::fromStdString(align::stageAxisName(stage, nFirst));    // 20261011 ZJH 那对的第一根
    const QString strB = QString::fromStdString(align::stageAxisName(stage, nSecond));   // 20261011 ZJH 第二根
    // 20261031 ZJH 按正解的状态码分情况
    switch (eStatus) {
    case align::AlignStatus::NoSolution:  // 20261031 ZJH 正解无解：那对轴的读数差超出机构几何
        // 20261031 ZJH 点名那对轴与全部读数
        return QCoreApplication::translate("AsmStageMotion", "%1 正解无解：%2、%3 的读数之差超出机构几何（%4）").arg(strKind, strA, strB, strAxes);
    case align::AlignStatus::OutOfRange:  // 20261031 ZJH 正解出的转角超出允许
        // 20261031 ZJH 点名允许转角与全部读数
        return QCoreApplication::translate("AsmStageMotion", "%1 正解：平台转角超出允许的 ±%2°（%3）").arg(strKind, limitDeg(stage.uvw.dMaxDeg), strAxes);
    case align::AlignStatus::Inconsistent:  // 20261031 ZJH 四轴平台读数互相矛盾
        if (pDiag && pDiag->nAxisA >= 0 && pDiag->nAxisB >= 0) {   // 20261012 ZJH Q4 评审 A-5：点名矛盾的那两根与差值（分得清是不是量化级别的差）
            // 20261031 ZJH 有诊断：点名矛盾的两根轴、差值与门限
            return QCoreApplication::translate("AsmStageMotion", "%1 四轴读数互相矛盾：%2、%3 差 %4 mm，超过门限 %5 mm（%6）")
                .arg(strKind, QString::fromStdString(align::stageAxisName(stage, pDiag->nAxisA)), QString::fromStdString(align::stageAxisName(stage, pDiag->nAxisB)),
                     num3(pDiag->dSpreadMm), num3(stage.uvw.dAgreeMm), strAxes);
        }
        // 20261031 ZJH 没诊断：只给门限与读数
        return QCoreApplication::translate("AsmStageMotion", "%1 四轴读数互相矛盾，超过 %2 mm（%3）").arg(strKind, num3(stage.uvw.dAgreeMm), strAxes);
    case align::AlignStatus::InvalidArgument:  // 20261031 ZJH 参数不合法、轴数不对或读数非有限
        // 20261031 ZJH 点名构型与读数
        return QCoreApplication::translate("AsmStageMotion", "%1 正解：平台参数不合法、实轴个数不对或读数不是有限数（%2）").arg(strKind, strAxes);
    default:     // 20261031 ZJH 其余状态
        break;   // 20261011 ZJH 其余落到笼统说法
    }
    // 20261031 ZJH 笼统说法：只给构型与读数
    return QCoreApplication::translate("AsmStageMotion", "%1 正解失败（%2）").arg(strKind, strAxes);
}

}   // namespace quartz::assembly
