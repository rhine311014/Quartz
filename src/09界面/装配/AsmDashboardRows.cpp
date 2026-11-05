// 20261011 ZJH Q3-T4 装配看板的显示文字（见头文件）
#include "AsmDashboardRows.h"

#include "AsmEwma.h"    // 20261012 ZJH Q7-T5 asmEwmaLearned / asmEwmaBiasText / asmEwmaBiasAsResidual
#include "AsmSlots.h"   // 20261011 ZJH Q3-T5 assembly::kRecordOwnerKey（记录工位的归属）
#include "AsmStageMotion.h"   // 20261011 ZJH Q4-T7 asmStageInverseError：转不到的说法
#include "AsmTrunk.h"   // assembly::actionAvailable（单次触发发哪个动作）、kPositionOwnerKey（位置工位的归属）
#include "Solution.h"   // 20261011 ZJH Q3-T5 看板跟随要查工位
#include "Station.h"    // 20261011 ZJH Q3-T5 vision::isAssemblyStation

#include <QCoreApplication>   // 界面文字翻译（lupdate 只认直接写在 translate 里的字面量）
#include <QDateTime>          // 20261012 ZJH Q7 评审：EWMA 的上次归零 / 最近更新时刻
#include <QStringList>
#include <algorithm>   // std::max
#include <cmath>       // std::abs / std::pow

namespace quartz::ui {

namespace {

// 20261011 ZJH 带单位的数：nDecimals 位小数；四舍五入后是 0 的规整成 0（免得出现「-0.0000」）；bSigned = 正数也带「+」（增量）
QString numText(double dValue, int nDecimals, const QString& strUnit, bool bSigned) {
    double d = dValue;                                          // 20261011 ZJH 要显示的值
    if (std::abs(d) < 0.5 * std::pow(10.0, -nDecimals)) d = 0.0;   // 20261011 ZJH 显示出来是 0：去掉负号
    QString s = QString::number(d, 'f', nDecimals);             // 20261011 ZJH 定点小数
    if (bSigned && d >= 0.0) s.prepend(QLatin1Char('+'));       // 20261011 ZJH 增量带正号，一眼分出方向
    return s + strUnit;                                         // 20261011 ZJH 接单位
}

// 20261011 ZJH Q4-T7 物理平台（UVW / θXY）的运动输出行：轴名 · 实轴目标 IK(A) · 本次增量 IK(A) − IK(当前)。
// 目标逆解不了（转角超出允许）：一行写原因；当前逆解不了：只写目标。
// 20261013 ZJH Q9c-T6 a = 虚拟目标（计算的 A / 只拾取时的抓取位姿）；bPickOnly 时不说「还没拍过照」（拾取本来就没有增量）
QVector<AsmMotionRow> stageMotionRows(const assembly::AssemblyDef& def, const AsmStatusView& v, const align::Axis3& a, bool bHasOut, bool bHasCur, bool bPickOnly,
                                      QString* pNote);

// 20261031 ZJH 没有数时显示的占位符
const QString& dashText() {
    static const QString s = QStringLiteral("—");   // 20261011 ZJH 没有数（i18n: skip：占位符）
    return s;  // 20261031 ZJH 交回同一份占位符
}

// 20261011 ZJH 运动输出脚注：按种类说清楚目标发到哪。20261012 ZJH Q4 评审 B-9：带上物理平台——UVW / θXY 的仿真平台存的是实轴；四轴 PLC 提第 4 根的扩展字
QString motionNote(const assembly::AssemblyDef& def) {
    const assembly::AsmMotionDef& motion = def.motion;                 // 20261012 ZJH 运动输出
    const bool bPhys = def.stage.eKind != align::StageKind::Xyd;       // 20261012 ZJH 物理平台（下发的是实轴）
    switch (motion.eKind) {               // 20261031 ZJH 按运动输出种类各说一句
    case assembly::AsmMotionKind::None:   // 20261011 ZJH 没有运动输出
        // 20261031 ZJH 不发：目标只算，PLC 自己读回复走位
        return QCoreApplication::translate("AsmDashboardRows", "没有运动输出：目标只算不发（PLC 读计算回复自己走位）");
    case assembly::AsmMotionKind::Sim:    // 20261011 ZJH 仿真平台
        // 20261031 ZJH 物理平台：先逆解成实轴再下发到仿真平台
        if (bPhys) return QCoreApplication::translate("AsmDashboardRows", "仿真平台：目标逆解成实轴，下发到内存里的仿真平台");
        // 20261031 ZJH XYθ 平台：目标直接下发到仿真轴位
        return QCoreApplication::translate("AsmDashboardRows", "仿真平台：目标下发到内存里的 XYθ 轴位");
    case assembly::AsmMotionKind::Plc: {  // 20261011 ZJH PLC 寄存器（通用映射）
        QString str = QCoreApplication::translate("AsmDashboardRows", "PLC 寄存器：通道 %1，基址 B = %2").arg(motion.strChannel, QString::number(motion.nBase));   // 20261014 ZJH 评审 B-m5：一次多参数替换
        if (align::stageAxisCount(def.stage) == 4) {   // 20261012 ZJH 四轴：第 4 根在扩展字（0..47 的老布局不动）
            // 20261031 ZJH 说明第 4 根实轴在扩展字里的地址
            str += QStringLiteral(" · ") + QCoreApplication::translate("AsmDashboardRows", "第 4 根实轴在扩展字：当前 B+48..49、目标 B+52..53");
        }
        return str;                       // 20261031 ZJH 交回 PLC 寄存器那一句
    }
    case assembly::AsmMotionKind::Robot:  // 20261012 ZJH Q9a 机械手文本协议
        // 20261031 ZJH 说明文本通道、坐标换算与到位方式
        return QCoreApplication::translate("AsmDashboardRows", "机械手：文本通道 %1，目标换成控制器 X / Y / Rz 下发（%2）")
            .arg(motion.strChannel, motion.robot.bWaitDone ? QCoreApplication::translate("AsmDashboardRows", "等到位行") : QCoreApplication::translate("AsmDashboardRows", "轮询到位"));
    case assembly::AsmMotionKind::Cyclic: {   // 20261014 ZJH Q11a 周期交换
        // 20261014 ZJH 通道、两块基址、格式、字序
        QString str = QCoreApplication::translate("AsmDashboardRows", "周期交换：通道 %1，输出块 %2 起、输入块 %3 起（%4，%5）")
                          .arg(motion.strChannel, QString::number(motion.cyclic.nOutBase), QString::number(motion.cyclic.nInBase),
                               assembly::asmWordFormatText(motion.cyclic.eFormat), assembly::asmWordOrderText(motion.cyclic.eOrder));   // 20261014 ZJH 评审 B-m5：一次多参数替换
        if (bPhys) str += QStringLiteral(" · ") + QCoreApplication::translate("AsmDashboardRows", "目标逆解成实轴下发");   // 20261014 ZJH 物理平台
        return str;   // 20261014 ZJH 交回
    }
    case assembly::AsmMotionKind::Plugin: {   // 20261014 ZJH Q11b 运动插件：设备与实际用的轴
        QStringList lstAxes;   // 20261014 ZJH 设备轴号
        for (const int n : assembly::asmPluginAxisMap(def)) lstAxes << QString::number(n);                        // 20261031 ZJH 设备轴号逐个转成文字
        QString str = QCoreApplication::translate("AsmDashboardRows", "运动插件：设备 %1（轴 %2）").arg(motion.strDevice, lstAxes.join(QStringLiteral(" / ")));   // 20261014 ZJH 一次多参数替换
        if (bPhys) str += QStringLiteral(" · ") + QCoreApplication::translate("AsmDashboardRows", "目标逆解成实轴下发");   // 20261014 ZJH 物理平台
        return str;   // 20261014 ZJH 交回
    }
    }
    return QString();   // 20261011 ZJH 越界值：不说
}

// 20261031 ZJH 物理平台（UVW / θXY）的运动输出行：目标 IK(A)、增量 IK(A) − IK(当前)
QVector<AsmMotionRow> stageMotionRows(const assembly::AssemblyDef& def, const AsmStatusView& v, const align::Axis3& a, bool bHasOut, bool bHasCur, bool bPickOnly,
                                      QString* pNote) {
    const align::StageParam& stage = def.stage;   // 20261011 ZJH 物理平台
    const int nAxes = align::stageAxisCount(stage);   // 20261011 ZJH 实轴根数
    const align::Axis3& c = v.vars.axisCurrent;   // 20261011 ZJH 虚拟当前
    align::AxisVec target;                        // 20261011 ZJH IK(A)
    if (bHasOut) {  // 20261031 ZJH 算过目标 A 才逆解目标
        const align::Pose poseA{a.dX, a.dY, a.dD};  // 20261031 ZJH 目标 A 换成位姿
        const align::AlignStatus e = align::stageInverse(stage, poseA, &target);  // 20261031 ZJH 逆解成各实轴的目标
        if (e != align::AlignStatus::Ok) {   // 20261011 ZJH 转不到：一行写原因（运动输出节点那时已判 NG、没下发）
            AsmMotionRow r;                  // 20261031 ZJH 转不到时只摆这一行
            r.strAxis = QCoreApplication::translate("AsmDashboardRows", "平台");    // 20261031 ZJH 轴名写「平台」
            r.strTarget = assembly::asmStageInverseError(stage, poseA, e);        // 20261031 ZJH 目标那一格写转不到的原因
            return {r};           // 20261031 ZJH 交回只有原因的一行
        }
    }
    align::AxisVec cur;           // 20261011 ZJH IK(当前)
    // 20261012 ZJH Q4 评审 A-3：当前位姿是正解读回来的（正解留了余量）——逆解带同样余量，平台停在允许转角边上时照算增量
    bool bCurOk = bHasOut && bHasCur && align::stageInverse(stage, align::Pose{c.dX, c.dY, c.dD}, &cur, align::kStageReadSlackDeg) == align::AlignStatus::Ok;
    const QString strMm = QStringLiteral(" mm");  // i18n: skip（单位）
    const QString strDeg = QStringLiteral("°");   // i18n: skip（单位）
    QVector<AsmMotionRow> vecRows;   // 20261011 ZJH 每根实轴一行
    for (int i = 0; i < nAxes; ++i) {             // 20261031 ZJH 逐根实轴各一行
        const std::size_t k = static_cast<std::size_t>(i);       // 20261031 ZJH 实轴数组的下标
        const bool bAngle = align::stageAxisIsAngle(stage, i);   // 20261011 ZJH θXY 的 θ 轴是度
        const int nDec = bAngle ? 3 : 4;          // 20261031 ZJH 角度 3 位小数、长度 4 位
        const QString& strUnit = bAngle ? strDeg : strMm;                     // 20261031 ZJH 角度用度、长度用 mm
        AsmMotionRow r;  // 20261031 ZJH 这一根的一行
        r.strAxis = QString::fromStdString(align::stageAxisName(stage, i));   // 20261011 ZJH 轴名（数据，不译）
        r.strTarget = bHasOut ? numText(target.arrV[k], nDec, strUnit, false) : dashText();              // 20261031 ZJH 算过目标才写目标，否则占位
        r.strDelta = bCurOk ? numText(target.arrV[k] - cur.arrV[k], nDec, strUnit, true) : dashText();   // 20261011 ZJH 增量 = IK(A) − IK(当前)
        vecRows.push_back(r);  // 20261031 ZJH 收进结果
    }
    if (pNote) {               // 20261031 ZJH 调用方要脚注才写
        // 20261031 ZJH 脚注补一句：求解在虚拟 XYθ 里做，这里列的是逆解后的实轴
        *pNote += QStringLiteral(" · ") + QCoreApplication::translate("AsmDashboardRows", "求解在虚拟 XYθ 里做，这里是逆解后的实轴");
        // 20261031 ZJH 有目标没当前（还没拍过照、又不是只拾取）时说只写目标
        if (bHasOut && !bHasCur && !bPickOnly) *pNote += QStringLiteral(" · ") + QCoreApplication::translate("AsmDashboardRows", "还没拍过照：没有当前轴位，只写目标");
    }
    return vecRows;  // 20261031 ZJH 交回各实轴的行
}

}   // namespace

// 20261031 ZJH 本节拍判定：大字 OK / NG、一行明细（动作、来源、请求号、闭环次数），NG 时加原因
AsmVerdictLines asmVerdictLines(const AsmStatusView& v) {
    AsmVerdictLines l;                            // 20261011 ZJH 结果
    const assembly::AsmCompletion& c = v.last;    // 20261011 ZJH 最近一次完成
    if (c.nReqId == 0) {                          // 20261011 ZJH 开机后还没有动作
        l.strHead = QCoreApplication::translate("AsmDashboardRows", "还没有触发");  // 20261031 ZJH 大字写「还没有触发」
        return l;  // 20261031 ZJH 交回只有大字的结果
    }
    l.bHasRun = true;  // 20261031 ZJH 开机后触发过
    l.bOk = c.bOk;     // 20261031 ZJH 最近一次的判定
    l.strHead = c.bOk ? QStringLiteral("OK") : QStringLiteral("NG");   // i18n: skip（判定字）
    // 20261031 ZJH 明细的前几段：动作、来源、请求号
    QStringList lstParts{assembly::actionText(c.req.eAction), assembly::sourceText(c.req.eSource),
                         QCoreApplication::translate("AsmDashboardRows", "请求 #%1").arg(c.nReqId)};
    if (c.nLoops > 0) lstParts << QCoreApplication::translate("AsmDashboardRows", "闭环 %1 次").arg(c.nLoops);   // 20261011 ZJH 闭环次数
    l.strDetail = lstParts.join(QStringLiteral(" · "));  // 20261031 ZJH 各段用「 · 」连成一行
    if (!c.bOk) {   // 20261011 ZJH NG 的原因：错误码的话 + 运行器给的原因（同阶段板「最近结果」的口径）
        l.strReason = assembly::errText(c.eErr);         // 20261031 ZJH 错误码对应的话
        if (!c.strErr.isEmpty()) l.strReason += QStringLiteral(" · ") + c.strErr;  // 20261031 ZJH 运行器给了原因就接在后面
    }
    return l;   // 20261011 ZJH 交回
}

// 20261031 ZJH 世界引导量三行：最近一次的产品偏差 P（只拾取时换成料偏差），没算过写占位
QVector<AsmValueRow> asmGuidanceRows(const assembly::AssemblyDef& def, const AsmStatusView& v) {
    // 20261013 ZJH Q9c-T6 只拾取：没有计算段，引导量是最近一次拾取的料偏差（料相对示教）
    const bool bPickOnly = !def.hasCore();
    const bool bHas = bPickOnly ? v.vars.pick.bHasLast : v.vars.bHasOutput;              // 20261011 ZJH 算过（A 与 P 同时写）
    const align::Pose& p = bPickOnly ? v.vars.pick.poseLastDev : v.vars.poseProduct;     // 20261011 ZJH 最近一次的产品偏差 P
    const QString strMm = QStringLiteral(" mm");      // i18n: skip（单位）
    const QString strDeg = QStringLiteral("°");       // i18n: skip（单位）
    // 20261031 ZJH 交回 ΔX、ΔY、Δθ 三行
    return {
        {QStringLiteral("ΔX"), bHas ? numText(p.dX, 4, strMm, false) : dashText()},  // 20261031 ZJH ΔX：4 位小数 mm
        {QStringLiteral("ΔY"), bHas ? numText(p.dY, 4, strMm, false) : dashText()},  // 20261031 ZJH ΔY：4 位小数 mm
        {QStringLiteral("Δθ"), bHas ? numText(p.dDeg, 3, strDeg, false) : dashText()},  // 20261031 ZJH Δθ：3 位小数度
    };
}

// 20261031 ZJH 运动输出各行：XYθ 平台三行（目标 A 与增量 A − 当前），物理平台按实轴列，并写脚注
QVector<AsmMotionRow> asmMotionRows(const assembly::AssemblyDef& def, const AsmStatusView& v, QString* pNote) {
    if (pNote) *pNote = motionNote(def);   // 20261011 ZJH 脚注：目标发到哪（20261012 ZJH 带物理平台）
    if (def.platform.eType != align::PlatformType::XYD) {   // 20261011 ZJH 逻辑平台不是 XYD（装配工位读入时恒为 XYD，防御）：不算数
        AsmMotionRow r;                    // 20261031 ZJH 只摆一行说明原因
        r.strAxis = QCoreApplication::translate("AsmDashboardRows", "平台");  // 20261031 ZJH 轴名写「平台」
        // 20261012 ZJH Q9a 评审 B-M8：机械手是运控平台的构型、不是逻辑平台（原来括号里说「机械手在 Q9 提供」已不成立）
        r.strTarget = QCoreApplication::translate("AsmDashboardRows", "逻辑平台不是 XYθ：不算运动输出（装配工位的逻辑平台恒为 XYθ，机械手等构型在运控平台里选）");
        return {r};  // 20261031 ZJH 交回只有原因的一行
    }
    // 20261013 ZJH Q9c-T6 只拾取：目标 = 最近一次的抓取位姿（只算不走），不算增量（拾取前机械手在哪与抓取无关）
    const bool bPickOnly = !def.hasCore();
    const bool bHasOut = bPickOnly ? v.vars.pick.bHasLast : v.vars.bHasOutput;   // 20261011 ZJH 算过目标 A
    // 20261011 ZJH 当前轴位只在拍照时写进引擎变量（没有单独的有效标志）：一个 Mark 都没有 = 没拍过照，当前轴位是缺省 0，不能拿来算增量
    const bool bHasCur = !bPickOnly && (!v.vars.mapTargets.isEmpty() || !v.vars.mapObjects.isEmpty());
    const align::Axis3& a = bPickOnly ? v.vars.pick.axisLast : v.vars.axisOutput;   // 20261011 ZJH 目标轴位 A
    // 20261031 ZJH 只拾取：脚注补一句目标是抓取位姿、不算增量
    if (bPickOnly && pNote) *pNote += QStringLiteral(" · ") + QCoreApplication::translate("AsmDashboardRows", "只拾取：目标 = 最近一次的抓取位姿（只算不走），不算增量");
    // 20261011 ZJH Q4-T7 物理平台（UVW / θXY）：按实轴列——目标 = IK(A)、增量 = IK(A) − IK(当前)（两次逆解相减）；引擎变量里是虚拟位姿
    if (def.stage.eKind != align::StageKind::Xyd) return stageMotionRows(def, v, a, bHasOut, bHasCur, bPickOnly, pNote);
    const bool bLineD = def.platform.eDDrive == align::DDriveType::Line;   // 20261011 ZJH 直线驱动：D 是推杆行程（mm）
    const align::Axis3& c = v.vars.axisCurrent;   // 20261011 ZJH 当前轴位
    const QString strMm = QStringLiteral(" mm");  // i18n: skip（单位）
    const QString strDeg = QStringLiteral("°");   // i18n: skip（单位）
    // 20261031 ZJH 每根轴一行要用的数据
    struct Axis {
        QString strName;   // 轴名
        double dA;         // 目标
        double dC;         // 当前
        int nDecimals;     // 小数位
        QString strUnit;   // 单位
    };
    // 20261031 ZJH X、Y 与第三轴（直线驱动为 D，否则为 θ）
    const Axis arrAxes[] = {
        {QStringLiteral("X"), a.dX, c.dX, 4, strMm},  // 20261031 ZJH X：4 位小数 mm
        {QStringLiteral("Y"), a.dY, c.dY, 4, strMm},  // 20261031 ZJH Y：4 位小数 mm
        {bLineD ? QStringLiteral("D") : QStringLiteral("θ"), a.dD, c.dD, bLineD ? 4 : 3, bLineD ? strMm : strDeg},
    };
    QVector<AsmMotionRow> vecRows;   // 20261011 ZJH 三行
    for (const Axis& x : arrAxes) {  // 20261031 ZJH 逐轴一行
        AsmMotionRow r;              // 20261031 ZJH 这一根的一行
        r.strAxis = x.strName;       // 20261031 ZJH 轴名
        // 20261031 ZJH 算过目标才写目标，否则占位
        r.strTarget = bHasOut ? numText(x.dA, x.nDecimals, x.strUnit, false) : dashText();
        r.strDelta = (bHasOut && bHasCur) ? numText(x.dA - x.dC, x.nDecimals, x.strUnit, true) : dashText();   // 20261011 ZJH 增量 = A − 当前
        vecRows.push_back(r);        // 20261031 ZJH 收进结果
    }
    if (pNote && bHasOut && !bHasCur && !bPickOnly) {   // 20261011 ZJH 只写了目标：说为什么没有增量（20261013 ZJH 只拾取另有一句）
        // 20261031 ZJH 脚注补一句：还没拍过照，没有当前轴位，只写目标
        *pNote += QStringLiteral(" · ") + QCoreApplication::translate("AsmDashboardRows", "还没拍过照：没有当前轴位，只写目标");
    }
    return vecRows;   // 20261011 ZJH 交回
}

// 20261031 ZJH 残差摘要：件数、门限外件数（等于门限不算）与最大 |Δ|（µm），写成一句话
AsmResidualSummary asmResidualSummary(const QVector<align::Pose>& vecResiduals, double dLimitMm) {
    AsmResidualSummary s;   // 20261011 ZJH 结果
    s.nCount = static_cast<int>(vecResiduals.size());  // 20261031 ZJH 件数
    for (const align::Pose& p : vecResiduals) {   // 20261011 ZJH 逐件：门限外计数、最大 |Δ|
        const double dAbsX = std::abs(p.dX);      // 20261031 ZJH |ΔX|
        const double dAbsY = std::abs(p.dY);                      // 20261031 ZJH |ΔY|
        if (dAbsX > dLimitMm || dAbsY > dLimitMm) ++s.nOutside;   // 20261011 ZJH 超门限（等于不算），同散点的方框
        s.dMaxUm = std::max(s.dMaxUm, std::max(dAbsX, dAbsY) * 1000.0);  // 20261031 ZJH 记下最大的 |Δ|，换成 µm
    }
    if (s.nCount == 0) {   // 20261011 ZJH 没有残差
        // 20261031 ZJH 一句话说还没有复检残差、什么时候会有
        s.strText = QCoreApplication::translate("AsmDashboardRows", "还没有复检残差（复检 / 全流程判定成功后逐件记下）");
    } else {               // 20261031 ZJH 有残差
        // 20261031 ZJH 「最近 n 件 · ±门限 µm 外 m 件 · 最大 |Δ| x µm」
        s.strText = QCoreApplication::translate("AsmDashboardRows", "最近 %1 件 · ±%2 µm 外 %3 件 · 最大 |Δ| %4 µm")
                        .arg(s.nCount)
                        .arg(dLimitMm * 1000.0, 0, 'f', 0)
                        .arg(s.nOutside)
                        .arg(s.dMaxUm, 0, 'f', 1);
    }
    return s;   // 20261011 ZJH 交回
}

// 20261031 ZJH 偏置（或 E）的写法：X / Y 换成 µm 带一位小数，角度用度
QString asmEwmaUmText(const align::Pose& pose) {
    // 20261012 ZJH X / Y 换成 µm（1 位小数、带正负号），角度照旧度（4 位小数）
    return QStringLiteral("(%1, %2) µm、%3°")   // i18n: skip（数值格式）
        .arg(pose.dX * 1000.0, 0, 'f', 1)
        .arg(pose.dY * 1000.0, 0, 'f', 1)
        .arg(pose.dDeg, 0, 'f', 4);   // 20261012 ZJH 返回 µm 写法
}

// 20261031 ZJH EWMA 偏置一行：按没装配上、没复检段、没开、还没学、学过分别说，学过时画十字、到限幅时警示
AsmEwmaLine asmEwmaLine(const assembly::AssemblyDef& def, const assembly::AsmEwmaState& ewma, const abi::ParamSet& psComp, bool bHasRuntime) {
    AsmEwmaLine l;   // 20261012 ZJH 结果
    if (!bHasRuntime) {   // 20261012 ZJH Q7 评审 B-M1：没装配上——不冒充「没开」
        // 20261031 ZJH 说看不到 EWMA 偏置的原因
        l.strText = QCoreApplication::translate("AsmDashboardRows", "装配工位没装配上：看不到 EWMA 偏置");
        return l;   // 20261012 ZJH 返回：没装配
    }
    if (!def.hasRecheck()) {   // 20261012 ZJH Q7 评审 B-M3：没生成复检段，开着也学不到（20261013 ZJH Q9c-T2 按模板问）
        // 20261031 ZJH 说这个工位学不了 EWMA 偏置
        l.strText = QCoreApplication::translate("AsmDashboardRows", "这个工位没生成复检段：EWMA 偏置学不了");
        return l;   // 20261012 ZJH 返回：没有复检段
    }
    const bool bOn = psComp.value(QStringLiteral("ewmaOn"), false).toBool();   // 20261012 ZJH 开关
    const bool bLearned = assembly::asmEwmaLearned(ewma);                         // 20261012 ZJH 学过
    const QString strB = asmEwmaUmText(ewma.poseBias);                            // 20261012 ZJH B 的 µm 写法
    // 20261012 ZJH Q7 评审 A-M7：上次归零（没学过时说一声：手动清零 / 重新标定 / 标定或拍照位置换了）
    QString strReset;  // 20261031 ZJH 上次归零的说明，没有时为空
    if (!bLearned && ewma.nResetKind != 0) {  // 20261031 ZJH 还没学且归零过才说
        // 20261031 ZJH 归零时刻「月-日 时:分」
        const QString strWhen = QDateTime::fromMSecsSinceEpoch(ewma.nResetMs).toString(QStringLiteral("MM-dd HH:mm"));   // i18n: skip（时刻格式）
        // 20261031 ZJH 手动清零
        if (ewma.nResetKind == static_cast<int>(assembly::AsmEwmaReset::Manual)) {
            // 20261031 ZJH 说手动清零的时刻
            strReset = QCoreApplication::translate("AsmDashboardRows", "上次归零：%1 手动清零").arg(strWhen);
        } else if (ewma.nResetKind == static_cast<int>(assembly::AsmEwmaReset::Recalibrated)) {  // 20261031 ZJH 重新标定
            // 20261031 ZJH 说重新标定的时刻
            strReset = QCoreApplication::translate("AsmDashboardRows", "上次归零：%1 重新标定").arg(strWhen);
        } else {  // 20261031 ZJH 其余原因：标定或拍照位置换了
            // 20261031 ZJH 说是标定或拍照位置换了
            strReset = QCoreApplication::translate("AsmDashboardRows", "上次归零：%1 标定或拍照位置换了").arg(strWhen);
        }
    }
    // 20261031 ZJH EWMA 偏置没开
    if (!bOn) {
        // 20261012 ZJH 没开：存着的 B 不扣（关着复检也不学）；学过的说一声还存着
        l.strText = bLearned ? QCoreApplication::translate("AsmDashboardRows", "EWMA 偏置没开：存着 B = %1（%2 件），开了才扣").arg(strB).arg(ewma.nUpdates)
                             : QCoreApplication::translate("AsmDashboardRows", "EWMA 偏置没开（补偿节点「EWMA 偏置」一组里开）");
        return l;   // 20261012 ZJH 没开：不画十字
    }
    // 20261031 ZJH 开着但还没学过
    if (!bLearned) {
        // 20261012 ZJH Q7 评审 B-M2：只记了最近一次 E（一件都没进）——说那一次的 E、原因去哪看
        l.strText = ewma.bHasLast ? QCoreApplication::translate("AsmDashboardRows", "EWMA 偏置开着，还没学：最近一次 E = %1 没进（原因见复检工步的「EWMA 偏置」子步）")
                                        .arg(asmEwmaUmText(ewma.poseLastE))
                                  : QCoreApplication::translate("AsmDashboardRows", "EWMA 偏置开着，还没学（贴合之后的复检逐件学）");
        // 20261031 ZJH 归零过就接在后面
        if (!strReset.isEmpty()) l.strText += QCoreApplication::translate("AsmDashboardRows", "；") + strReset;
        return l;   // 20261012 ZJH 还没学：不画十字
    }
    l.bMarker = true;                                                                    // 20261012 ZJH 开着且学过：画十字
    l.poseMarker = assembly::asmEwmaBiasAsResidual(ewma.poseBias, def.platform);         // 20261012 ZJH 换成残差口径（×轴向、XDPY 翻 Y）
    // 20261031 ZJH 说偏置 B 与学了几件
    l.strText = QCoreApplication::translate("AsmDashboardRows", "EWMA 偏置 B = %1 · %2 件").arg(strB).arg(ewma.nUpdates);
    // 20261012 ZJH Q7 评审 A-Q2：B 学了多久（关掉再开时沿用的是旧 B，看时刻就知道）
    if (ewma.nUpdatedMs > 0) {
        // 20261031 ZJH 有更新时刻就接上「最近更新」
        l.strText += QCoreApplication::translate("AsmDashboardRows", "，最近更新 %1")
                         .arg(QDateTime::fromMSecsSinceEpoch(ewma.nUpdatedMs).toString(QStringLiteral("MM-dd HH:mm")));   // i18n: skip（时刻格式）
    }
    // 20261012 ZJH Q7 评审 B-M7：B 顶到了总量限幅——扣不全了，残差会一直偏着
    const double dMaxMm = std::fabs(psComp.value(QStringLiteral("ewmaMaxMm"), 0.1).toDouble());     // 20261012 ZJH 总量限幅 XY
    const double dMaxDeg = std::fabs(psComp.value(QStringLiteral("ewmaMaxDeg"), 0.1).toDouble());   // 20261012 ZJH 总量限幅 D
    const double dTol = 1e-9;   // 20261012 ZJH 截到限幅时逐位等于限幅；留一点余量
    // 20261031 ZJH 任何一个分量到了总量限幅
    if (std::fabs(ewma.poseBias.dX) >= dMaxMm - dTol || std::fabs(ewma.poseBias.dY) >= dMaxMm - dTol || std::fabs(ewma.poseBias.dDeg) >= dMaxDeg - dTol) {
        l.bWarn = true;         // 20261031 ZJH 警示色
        // 20261031 ZJH 补一句已到限幅、扣不全
        l.strText += QCoreApplication::translate("AsmDashboardRows", "（已到总量限幅，扣不全）");
    }
    return l;   // 20261012 ZJH 交回
}

// 20261031 ZJH 残差散点的量程（只看门限与残差点）与十字的位置（量程外钉边）
AsmScatterRange asmScatterRange(const QVector<align::Pose>& vecPoints, double dLimitMm, bool bMarker, const align::Pose& poseMarker) {
    AsmScatterRange r;   // 20261012 ZJH 结果
    // 20261012 ZJH 量程：门限的 1.5 倍，点更远就放到最远点的 1.1 倍（框外的点也画得进来）——不含十字
    r.dRangeMm = dLimitMm * 1.5;
    // 20261031 ZJH 有更远的点就放到最远点的 1.1 倍
    for (const align::Pose& d : vecPoints) r.dRangeMm = std::max(r.dRangeMm, std::max(std::abs(d.dX), std::abs(d.dY)) * 1.1);
    r.poseMarkerShown = poseMarker;   // 20261012 ZJH 缺省原样画
    if (!bMarker) return r;           // 20261012 ZJH 没有十字
    const double dEdge = r.dRangeMm * 0.92;   // 20261012 ZJH 钉边的位置（留一点边距，十字整个画得出来）
    // 20261031 ZJH 十字有一个方向出了钉边位置
    if (std::abs(poseMarker.dX) > dEdge || std::abs(poseMarker.dY) > dEdge) {
        r.bMarkerPinned = true;   // 20261012 ZJH 出了量程：钉在边上
        r.poseMarkerShown.dX = std::clamp(poseMarker.dX, -dEdge, dEdge);  // 20261031 ZJH X 夹进钉边范围
        r.poseMarkerShown.dY = std::clamp(poseMarker.dY, -dEdge, dEdge);  // 20261031 ZJH Y 夹进钉边范围
    }
    return r;   // 20261012 ZJH 交回
}

// 20261031 ZJH 最近触发列表：从追踪环快照里取最新的至多 nMax 条，最新在前
QVector<AsmRecentTriggerRow> asmRecentTriggerRows(const QVector<assembly::AsmTraceEntry>& vecTrace, int nMax) {
    QVector<AsmRecentTriggerRow> vecRows;   // 20261011 ZJH 最新在前
    for (qsizetype i = vecTrace.size() - 1; i >= 0 && vecRows.size() < nMax; --i) {   // 20261011 ZJH 从最新那条往前取，至多 nMax 条
        AsmRecentTriggerRow r;                       // 20261031 ZJH 这一行
        r.nRunSeq = vecTrace.at(i).nRunSeq;          // 20261011 ZJH 轮次号（双击跳 B 面）
        r.row = asmTraceListRow(vecTrace.at(i));     // 20261011 ZJH 与 B 面追踪列表同一份文字
        vecRows.push_back(r);                        // 20261031 ZJH 收进结果
    }
    return vecRows;   // 20261011 ZJH 交回
}

// 20261031 ZJH 最近一次拍照的一行摘要：几个位置、最慢出帧、到帧偏差、没出帧的个数
QString asmShotSummary(const QVector<assembly::AsmTraceEntry>& vecTrace) {
    // 20261013 ZJH 从最新往回找：第一个拍照节点（拍目标 / 拍对象 / 拍料）
    // 20261014 ZJH Q10a 评审 B-I6：一条追踪里也从后往前（全流程先拍目标后拍对象：要最近的那一拍）；
    // 评审 B-I5：跑过的拍照节点没有子步也就是它（一个位置都没戳出去 / 文件来源）——不再跳过去显示上一拍的好数据。门没放行的（没跑）不算
    for (auto it = vecTrace.crbegin(); it != vecTrace.crend(); ++it) {
        // 20261031 ZJH 一条追踪里也从后往前看节点
        for (auto itN = it->vecNodes.crbegin(); itN != it->vecNodes.crend(); ++itN) {
            const assembly::AsmTraceNode& n = *itN;   // 20261014 ZJH 这个节点
            // 20261031 ZJH 是不是拍照节点（拍目标 / 拍对象 / 拍料）
            const bool bCapture = n.strNode == assembly::trunk::kCapTarget || n.strNode == assembly::trunk::kCapObject || n.strNode == assembly::trunk::kCapPart;
            if (!bCapture || n.nStartUs < 0) continue;   // 20261014 ZJH 不是拍照 / 没跑
            // 20261031 ZJH 跑过的拍照节点却没有子步
            if (n.vecSub.isEmpty()) {
                // 20261031 ZJH 说最近一拍没有戳出相机及可能的原因
                return QCoreApplication::translate("AsmDashboardRows", "拍照：最近一拍没有戳出相机（图像来源是文件，或相机没在取流 / 正在预览）");
            }
            qint64 nSlow = 0;       // 20261013 ZJH 最慢的出帧时延
            qint64 nFirst = 0;      // 20261013 ZJH 最早的帧到达偏移（0 = 还没有）
            qint64 nLast = 0;       // 20261013 ZJH 最晚的
            int nFrames = 0;        // 20261013 ZJH 拿到帧的位置数
            // 20261031 ZJH 逐个位置的子步统计
            for (const assembly::AsmTraceSub& s : n.vecSub) {
                if (!s.bOk) continue;  // 20261031 ZJH 没出帧的位置不算
                nSlow = std::max(nSlow, s.nUs);                  // 20261031 ZJH 记下最慢的出帧时延
                const qint64 nArrive = s.nStartUs + s.nUs + 1;   // 20261013 ZJH +1：偏移 0 也算拿到
                nFirst = nFrames == 0 ? nArrive : std::min(nFirst, nArrive);  // 20261031 ZJH 第一个到的作初值，后面取更早的
                nLast = std::max(nLast, nArrive);                // 20261031 ZJH 记下最晚到的
                ++nFrames;  // 20261031 ZJH 拿到帧的位置数加一
            }
            const int nLost = static_cast<int>(n.vecSub.size()) - nFrames;   // 20261013 ZJH 戳了没出帧
            // 20261014 ZJH Q10a 评审 B-I6：数的是位置（子步一个位置一条；一台相机可管几个位置）
            QString str = QCoreApplication::translate("AsmDashboardRows", "拍照 %1 个位置 · 最慢出帧 %2 · 偏差 %3")
                              .arg(n.vecSub.size())
                              .arg(nFrames > 0 ? asmUsText(nSlow) : QStringLiteral("—"), nFrames > 0 ? asmUsText(nLast - nFirst) : QStringLiteral("—"));
            // 20261031 ZJH 有没出帧的位置就补一句
            if (nLost > 0) str += QCoreApplication::translate("AsmDashboardRows", " · %1 个没出帧").arg(nLost);
            return str;  // 20261031 ZJH 交回最近一拍的摘要
        }
    }
    // 20261031 ZJH 追踪里找不到跑过的拍照节点
    return QCoreApplication::translate("AsmDashboardRows", "拍照：还没有（拍过一次才有节拍）");
}

// 20261031 ZJH 世界引导量那一段的标题：只拾取说料偏差，否则说产品偏差 P
QString asmGuidanceTitle(const assembly::AssemblyDef& def) {
    if (!def.hasCore()) return QCoreApplication::translate("AsmDashboardRows", "料偏差（料相对示教）");   // 20261013 ZJH 只拾取
    return QCoreApplication::translate("AsmDashboardRows", "世界引导量（产品偏差 P）");                     // 20261013 ZJH 引导对位 / 贴装
}

// 20261031 ZJH 「单次触发」发哪个动作：有闭环段发全流程，只拾取发拾取，其余发计算，并给悬停说明
assembly::AsmAction asmSingleTriggerAction(const assembly::AssemblyDef& def, QString* pWhy) {
    if (assembly::actionAvailable(def, assembly::AsmAction::Full, nullptr)) {   // 20261011 ZJH 有闭环段：全流程
        // 20261031 ZJH 悬停说明：全流程的步骤
        if (pWhy) *pWhy = QCoreApplication::translate("AsmDashboardRows", "单次触发 = 「全流程」：拍目标 → 闭环对位 → 复检（与 PLC 发 5 同一条路）");
        return assembly::AsmAction::Full;  // 20261031 ZJH 发全流程
    }
    // 20261013 ZJH Q9c-T6 只拾取：没有计算段，单次触发发「拾取」
    if (!def.hasCore()) {
        // 20261031 ZJH 悬停说明：拾取的步骤
        if (pWhy) *pWhy = QCoreApplication::translate("AsmDashboardRows", "单次触发 = 「拾取」：拍料 → 算抓取位姿（只算不走，与 PLC 发 8 同一条路；料的朝向没示教过回 NG）");
        return assembly::AsmAction::Pick;  // 20261031 ZJH 发拾取
    }
    // 20261011 ZJH 没有闭环段：PLC 自己走位，单次触发只重算
    if (pWhy) *pWhy = QCoreApplication::translate("AsmDashboardRows", "这个工位没生成闭环段：单次触发只发「计算」（用最近拍的目标 / 对象 Mark 重算输出，不拍照、不走位）");
    return assembly::AsmAction::Compute;  // 20261031 ZJH 发计算
}

// 20261031 ZJH 看板跟随的装配工位：选中的装配工位，或选中工位的归属装配工位，否则方案里第一个
QString asmDashboardStation(const vision::Solution& sol, const QString& strSelected) {
    // 20261011 ZJH 方案里这个名字是不是一个装配工位
    const auto isAsm = [&sol](const QString& strName) {
        const vision::StationDef* p = strName.isEmpty() ? nullptr : sol.station(strName);  // 20261031 ZJH 名字为空不查，否则找这个工位
        return p && vision::isAssemblyStation(*p);                    // 20261031 ZJH 工位存在且是装配工位
    };
    // 20261031 ZJH 选中了一个存在的工位
    if (const vision::StationDef* pSel = strSelected.isEmpty() ? nullptr : sol.station(strSelected)) {
        if (vision::isAssemblyStation(*pSel)) return pSel->strName;   // 20261011 ZJH 选中的就是装配工位
        // 20261011 ZJH 位置工位 / 记录工位：看它的装配工位（归属还在才认）
        const QString strOwner = pSel->extra.value(QLatin1String(assembly::kPositionOwnerKey)).toString();
        if (isAsm(strOwner)) return strOwner;  // 20261031 ZJH 归属是装配工位就看它
        // 20261031 ZJH 记录工位的归属装配工位
        const QString strRecOwner = pSel->extra.value(QLatin1String(assembly::kRecordOwnerKey)).toString();
        if (isAsm(strRecOwner)) return strRecOwner;       // 20261031 ZJH 归属是装配工位就看它
    }
    for (const vision::StationDef& st : sol.stations) {   // 20261011 ZJH 其余：方案里第一个装配工位
        if (vision::isAssemblyStation(st)) return st.strName;  // 20261031 ZJH 是装配工位就交回它的名字
    }
    return QString();   // 20261011 ZJH 方案里没有装配工位
}

// 20261031 ZJH 生产网格摆不摆这个工位：装配工位与记录工位不摆，其余都摆
bool asmGridShowsStation(const vision::StationDef& st) {
    if (vision::isAssemblyStation(st)) return false;   // 20261011 ZJH 装配工位：节拍帧、没有图
    return st.extra.value(QLatin1String(assembly::kRecordOwnerKey)).toString().isEmpty();   // 20261011 ZJH 记录工位：同相机的重复图，不摆
}

}  // namespace quartz::ui
