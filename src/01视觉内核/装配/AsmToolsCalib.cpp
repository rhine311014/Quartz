// 20261011 ZJH Q2a-T5 主干标定段的三个工步（见头文件；设计 docs/superpowers/specs/2026-10-11-quartz-q2a-align-node-library-design.md §4.2）
#include "AsmToolsCalib.h"
#include "AsmCalibCore.h"     // 走位序列、九点求解、按相机分组
#include "AsmEwma.h"          // 20261012 ZJH Q7-T4：标定换了，当前品种的 EWMA 偏置归零
#include "AsmReplay.h"        // 20261011 ZJH Q2a-T7 胶囊作用域、标定求解的字段
#include "AsmStageMotion.h"   // 20261012 ZJH Q4 评审 A-2：走位点转不到的说法（asmStageInverseError）
#include "AsmStepCore.h"      // capturePositions：一次并行拍指定的位置
#include "AsmToolHelpers.h"   // 字段 / 参数造法
#include "AsmTrunk.h"         // 类型名、节点名
#include "Audit.h"            // foundation::Audit：存标定记审计
#include "CheckItem.h"        // abi::kFieldOk
#include "Clock.h"            // foundation::nowUs：子步时刻
#include "IPositionPort.h"    // align::IPositionPort::imageSize：评价算视野
#include "ToolContext.h"      // abi::ToolContext
#include <QCoreApplication>   // QCoreApplication::translate
#include <QDateTime>          // 标定时刻
#include <QElapsedTimer>      // 到位后等待
#include <QMetaType>
#include <QSet>
#include <QThread>            // QThread::msleep
#include "Watchdog.h"        // 20261106 ZJH 现场简化 P4：长等待里喂本线程的看门狗
#include <algorithm>          // std::min

namespace quartz::assembly {

using namespace toolhelp;   // 20261011 ZJH 字段 / 参数 / 三元组的造法

namespace {

// 20261011 ZJH 上游没成：报标定失败并点名上游工步（中枢按执行顺序取第一个 NG，PLC 收到的是上游自己的原因）
QString upstreamMissing(const QString& strUpstream) {
    return QCoreApplication::translate("AsmToolsCalib", "上游「%1」没成，这一步做不了").arg(strUpstream);  // 20261031 ZJH 点名上游工步
}

// 20261011 ZJH 停止旗可打断的等待（每 10 ms 看一次）；被停返回 false
bool waitSettle(int nMs, const std::atomic_bool& bStop) {
    QElapsedTimer t;   // 20261011 ZJH 计时
    t.start();         // 20261031 ZJH 开始计时
    while (t.elapsed() < nMs) {           // 20261031 ZJH 没等够就继续等
        if (bStop.load()) return false;   // 20261011 ZJH 被停
        QThread::msleep(static_cast<unsigned long>(std::min<qint64>(10, nMs - t.elapsed())));  // 20261031 ZJH 每次最多睡 10 毫秒，不超过剩余时长
        foundation::Watchdog::instance().beatCurrentThread();   // 20261106 ZJH 现场简化 P4：等稳定也喂一下看门狗
    }
    return !bStop.load();   // 20261011 ZJH 等完了再看一眼
}

// 20261011 ZJH 轴位文字（子步备注）
QString axisText(const align::Axis3& a) {
    return QStringLiteral("(%1, %2, %3)").arg(a.dX, 0, 'f', 4).arg(a.dY, 0, 'f', 4).arg(a.dD, 0, 'f', 4);   // i18n: skip（数字格式）
}

// 20261011 ZJH 一台相机求解结果的一句话（子步备注、阶段板卡片）
QString calibSummary(const AsmCalibCamResult& r) {
    // 20261031 ZJH 分辨率、图像到平台夹角、最大残差与评价结论
    QString str = QCoreApplication::translate("AsmToolsCalib", "分辨率 %1 mm/px · φ %2° · 最大残差 %3 mm · 评价 %4")
                      .arg(r.eval.dResolution, 0, 'f', 5)
                      .arg(r.info.dImageToPlatformDeg, 0, 'f', 3)
                      .arg(r.extra.dMaxResidual, 0, 'f', 4)
                      .arg(r.bEvalOk ? QStringLiteral("OK") : QStringLiteral("NG"));
    if (r.bMirror) str += QCoreApplication::translate("AsmToolsCalib", " · H 带镜像");   // 20261011 ZJH 镜像要人留意
    if (r.eFit == AsmCalibFit::Measured) str += QCoreApplication::translate("AsmToolsCalib", " · 读回轴位拟合");   // 20261012 ZJH Q9b-T1 口径
    return str;  // 20261031 ZJH 交回整句
}

// 20261011 ZJH 一份标定的审计文字（照旧中文：裁定 P6-g）
QString auditText(const QString& strKey, bool bHave, const align::CalibInfo& c) {
    if (!bHave) return QStringLiteral("%1(无)").arg(strKey);   // i18n: skip（审计照旧中文）
    return QStringLiteral("%1(B=(%2,%3),φ=%4,%5)")                // i18n: skip（审计照旧中文）
        .arg(strKey)
        .arg(c.vBenchPlatform.dX, 0, 'f', 4)
        .arg(c.vBenchPlatform.dY, 0, 'f', 4)
        .arg(c.dImageToPlatformDeg, 0, 'f', 3)
        .arg(c.bValid ? QStringLiteral("有效") : QStringLiteral("无效"));   // i18n: skip（审计照旧中文）
}

}   // namespace

// ============================ 标定走位 ============================

QString AsmCalibWalkTool::typeName() const { return QLatin1String(kTypeCalibWalk); }
QString AsmCalibWalkTool::displayName() const { return QStringLiteral("标定走位"); }  // 20261031 ZJH 显示名（界面按 Tools 上下文译）

// 20261031 ZJH 标定走位的参数：三向步长、求精、到位后等待与两种超时
const QVector<abi::ParamSpec>& AsmCalibWalkTool::paramSpecs() const {
    static const QVector<abi::ParamSpec> s_vec = {  // 20261031 ZJH 函数内静态：只初始化一次
        dblSpec("stepX", QStringLiteral("X 步长"), QStringLiteral("标定走位"), 0.2, 0.001, 50.0, 4, QStringLiteral(" mm"),  // 20261031 ZJH X 步长
                QStringLiteral("九宫格每步沿 X 走多远（太小时 H 的角度误差会经旋转中心放大）")),
        dblSpec("stepY", QStringLiteral("Y 步长"), QStringLiteral("标定走位"), 0.2, 0.001, 50.0, 4, QStringLiteral(" mm"),
                QStringLiteral("九宫格每步沿 Y 走多远")),
        dblSpec("stepD", QStringLiteral("D 步长"), QStringLiteral("标定走位"), 0.5, 0.01, 30.0, 3, QStringLiteral(" °"),
                QStringLiteral("正反转各转多少度（求旋转中心：转得越大越准，但 Mark 不能转出视野）")),
        intSpec("refineTimes", QStringLiteral("求精次数"), QStringLiteral("标定走位"), 0, 0, 10, QString(),
                QStringLiteral("0 = 不求精；每次按当前旋转中心估计让 Mark 绕中心转 ± 求精角，再走 3 步")),
        dblSpec("refineDeg", QStringLiteral("求精角"), QStringLiteral("标定走位"), 0.5, 0.01, 90.0, 3, QStringLiteral(" °"),
                QStringLiteral("求精时正反转的角度")),
        intSpec("settleMs", QStringLiteral("到位后等待"), QStringLiteral("标定走位"), 100, 0, 10000, QStringLiteral(" ms"),
                QStringLiteral("每步到位后等多久再拍（让平台振动停下来）")),
        intSpec("captureTimeoutMs", QStringLiteral("拍照超时"), QStringLiteral("标定走位"), 3000, 100, 60000, QStringLiteral(" ms"),
                QStringLiteral("每步拍照的等图超时")),
        intSpec("moveTimeoutMs", QStringLiteral("到位超时"), QStringLiteral("标定走位"), 10000, 100, 120000, QStringLiteral(" ms"),
                QStringLiteral("每步下发后等到位的超时")),
    };
    return s_vec;  // 20261031 ZJH 交回声明表
}

// 20261031 ZJH 输出：每台相机与用的位置、走位点数、求精次数、基准轴位与各相机基准
QVector<abi::FieldDesc> AsmCalibWalkTool::outputFields() const {
    return {listField("camera", QStringLiteral("相机"), QMetaType::QString, QString(), QStringLiteral("camera")),  // 20261031 ZJH 依次列出全部输出字段
            listField("position", QStringLiteral("用的位置"), QMetaType::QString, QString(), QStringLiteral("camera")),
            field("points", QStringLiteral("走位点数"), QMetaType::Int), field("refines", QStringLiteral("求精次数"), QMetaType::Int),
            field("baseX", QStringLiteral("基准轴位 X"), QMetaType::Double, QStringLiteral("mm")),
            field("baseY", QStringLiteral("基准轴位 Y"), QMetaType::Double, QStringLiteral("mm")),
            field("baseD", QStringLiteral("基准轴位 D"), QMetaType::Double, QStringLiteral("°")),
            // 20261012 ZJH Q9b-T4 每台相机那一组的基准（共用组 = 走位前的当前位姿；单独基准位的组 = 它的基准位）
            listField("camBaseX", QStringLiteral("相机基准 X"), QMetaType::Double, QStringLiteral("mm"), QStringLiteral("camera")),
            listField("camBaseY", QStringLiteral("相机基准 Y"), QMetaType::Double, QStringLiteral("mm"), QStringLiteral("camera")),
            listField("camBaseD", QStringLiteral("相机基准 D"), QMetaType::Double, QStringLiteral("°"), QStringLiteral("camera")),
            field(abi::kFieldOk, QStringLiteral("通过"), QMetaType::Bool), field("err", QStringLiteral("错误码"), QMetaType::Int)};
}

// 20261031 ZJH 校验参数后整份生效
bool AsmCalibWalkTool::applyParams(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet checked = params;   // 20261011 ZJH 副本上校验（钳位、填缺省）
    if (!abi::ParamSet::validate(paramSpecs(), checked, pErr)) return false;  // 20261031 ZJH 校验不过原样返回假，pErr 说原因
    m_params = checked;               // 20261011 ZJH 生效
    return true;                      // 20261031 ZJH 参数已生效
}

// 20261031 ZJH 标定走位：按相机分组，每组走九宫格加转角共 12 步并逐步拍照，按需求精，最后把走位记录交给标定求解
abi::ToolStatus AsmCalibWalkTool::run(abi::ToolContext& ctx) {
    const std::shared_ptr<AsmRuntime> pRt = runtimeOf(ctx);   // 20261011 ZJH 本工位的服务（只认生产轮次）
    if (!pRt) return abi::ToolStatus::ConfigError;            // 20261031 ZJH 取不到运行时：配置错（原因已写）
    // 20261011 ZJH Q2a-T7 收尾时交胶囊（相机、位置、基准轴位照结果表抄；每步在工步追踪的子步里）；要动平台、拍照，不能重放
    AsmCapsuleScope capScope(*pRt, ctx, typeName(), m_params, outputFields(), QCoreApplication::translate("AsmToolsCalib", "要动平台、拍照"));
    const quint64 nSeq = ctx.pRun->nRunSeq;                   // 20261011 ZJH 轮次号（子步挂到这一轮的追踪上）
    pRt->updateRound(nSeq, [](AsmRound& r) { r = AsmRound(); });   // 20261011 ZJH 本轮从头算：清掉同轮次号的残留
    IAsmMotion* pMotion = pRt->motion();                      // 20261011 ZJH 运动输出
    if (!pMotion) return fail(ctx, AsmErr::Config, QCoreApplication::translate("AsmToolsCalib", "装配工位没有运动输出，标定走位动不了平台"));  // 20261031 ZJH 没有运动输出：动不了平台
    const AssemblyDef def = pRt->def();                       // 20261011 ZJH 定义（拷贝）
    // 20261011 ZJH ① 分组：每台相机一个对象位置（只看目标的相机标不了，点名）
    // 20261012 ZJH Q9b-T4 按标定基准位分组（设计 §1.2）：共用组在前（原地走，基准 = 走位前的当前位姿），设了单独基准位的一组一组走
    QVector<AsmCalibGroup> vecGroups;  // 20261031 ZJH 各组（共用组在前）
    QString strWhy;                    // 20261031 ZJH 分组失败的原因
    AsmErr e = asmCalibGroups(def, &vecGroups, &strWhy);  // 20261031 ZJH 按相机与基准位分组
    if (e != AsmErr::None) return fail(ctx, e, strWhy);   // 20261031 ZJH 分不了组：原样报
    // 20261011 ZJH ② 设置与基准轴位（当前轴位）→ 12 个走位；开求精时先验一下求精角（别走完 12 步才发现求精角不能用）
    AsmCalibWalkSettings s;  // 20261031 ZJH 走位设置
    s.dStepX = m_params.value(QStringLiteral("stepX")).toDouble();  // 20261031 ZJH X 步长
    s.dStepY = m_params.value(QStringLiteral("stepY")).toDouble();  // 20261031 ZJH Y 步长
    s.dStepD = m_params.value(QStringLiteral("stepD")).toDouble();  // 20261031 ZJH 转角步长
    s.nRefineTimes = m_params.value(QStringLiteral("refineTimes")).toInt();  // 20261031 ZJH 求精次数
    s.dRefineDeg = m_params.value(QStringLiteral("refineDeg")).toDouble();   // 20261031 ZJH 求精角
    s.nSettleMs = m_params.value(QStringLiteral("settleMs")).toInt();        // 20261031 ZJH 到位后等待
    s.nCaptureMs = m_params.value(QStringLiteral("captureTimeoutMs")).toInt();  // 20261031 ZJH 拍照超时
    s.nMoveMs = m_params.value(QStringLiteral("moveTimeoutMs")).toInt();        // 20261031 ZJH 到位超时
    align::Axis3 base;   // 20261011 ZJH 基准轴位 Q（20261012 ZJH Q9b-T4 = 走位前的当前位姿：共用组的基准，走完回到这里）
    if (!pMotion->currentAxis(&base, &strWhy)) {  // 20261031 ZJH 读当前轴位当基准
        // 20261012 ZJH Q4 评审 A-2：读基准轴位失败报拍照失败（与拍照路径同口径）——UVW 的正解失败（读数与机构对不上）不是运动超时
        return fail(ctx, AsmErr::CaptureFailed, QCoreApplication::translate("AsmToolsCalib", "读当前轴位失败：%1").arg(strWhy));
    }
    // 20261012 ZJH Q4 评审 A-2：物理平台（UVW）先把走位点逐个逆解核一遍——转不到的点在动平台之前点名
    // （原来走了几步才在下发时发现，平台停在半路、不回基准）。XYθ / θXY 没有允许转角，恒过
    auto checkReach = [&def](const std::vector<align::Axis3>& vec, const QString& strWhat, QString* pWhy) -> bool {  // 20261031 ZJH 核一串走位点：每点逆解一次，第一个不通的点名
        for (std::size_t i = 0; i < vec.size(); ++i) {                 // 20261031 ZJH 逐个走位点
            const align::Pose pose{vec[i].dX, vec[i].dY, vec[i].dD};   // 20261012 ZJH 走位点（虚拟位姿）
            align::AxisVec ax;                                         // 20261012 ZJH 只为核逆解
            const align::AlignStatus e = align::stageInverse(def.stage, pose, &ax);  // 20261031 ZJH 试逆解
            if (e == align::AlignStatus::Ok) continue;                 // 20261031 ZJH 通：看下一点
            // 20261012 ZJH Q9a 评审 B-2：机械手是「够不着」，建议也换成机械手的说法（UVW 才是转角）
            if (def.stage.eKind == align::StageKind::Robot) {
                *pWhy = QCoreApplication::translate("AsmToolsCalib", "标定%1第 %2 点机械手够不着：%3（机械手没动；把走位步长收小、换个基准位置，或把工作范围放宽）")  // 20261031 ZJH 机械手够不着：点名第几点并给建议
                            .arg(strWhat).arg(static_cast<int>(i) + 1).arg(asmStageInverseError(def.stage, pose, e));
                return false;  // 20261031 ZJH 不通
            }
            *pWhy = QCoreApplication::translate("AsmToolsCalib", "标定%1第 %2 点平台转不到：%3（平台没动；把转角步长收小或把允许转角调大）")  // 20261031 ZJH 平台转不到：点名第几点并给建议
                        .arg(strWhat).arg(static_cast<int>(i) + 1).arg(asmStageInverseError(def.stage, pose, e));
            return false;  // 20261031 ZJH 不通
        }
        return true;       // 20261031 ZJH 全部走得到
    };
    // 20261012 ZJH Q9b-T4 一组的相机名（报错与子步点名用）
    auto camerasOf = [](const AsmCalibGroup& g) {  // 20261031 ZJH 一组相机名用顿号连起来
        QStringList lst;  // 20261031 ZJH 收集相机名
        for (const AsmCalibTarget& t : g.vecTargets) lst << t.strCamera;  // 20261031 ZJH 逐台相机
        return lst.join(QCoreApplication::translate("AsmToolsCalib", "、"));  // 20261031 ZJH 交回连起来的名字
    };
    const bool bMulti = vecGroups.size() > 1;   // 20261012 ZJH Q9b-T4 不止一组：说法里点名组（只有一组时与原来一字不差）
    // 20261012 ZJH Q9b-T4 每组的基准与 12 个走位：动平台之前全部核一遍——基准位够不着、转不到的组在动之前点名。
    // 组与组之间的移动就是下一组的第 1 步（走到它的基准位），只核够得着、不受单次超限约束（那是对位修正量的限位，裁定 Q9b-R10）
    QVector<align::Axis3> vecGroupBase;                // 20261012 ZJH 每组的基准（共用组 = 当前位姿）
    QVector<std::vector<align::Axis3>> vecGroupPlan;   // 20261012 ZJH 每组的 12 个走位
    // 20261031 ZJH 逐组算基准与走位，并在动平台之前核一遍
    for (int g = 0; g < vecGroups.size(); ++g) {
        const align::Axis3 axisG = vecGroups.at(g).bOwnBase ? vecGroups.at(g).axisBase : base;   // 20261012 ZJH 这一组的基准
        std::vector<align::Axis3> vecPlan;   // 20261011 ZJH 12 个走位
        e = asmCalibWalkPlan(axisG, s, def.platform, &vecPlan, &strWhy);  // 20261031 ZJH 由基准与设置生成 12 个走位
        if (e != AsmErr::None) return fail(ctx, e, strWhy);               // 20261031 ZJH 生成不了：原样报
        const QString strWhat = bMulti ? QCoreApplication::translate("AsmToolsCalib", "走位（第 %1 组：%2）").arg(g + 1).arg(camerasOf(vecGroups.at(g)))  // 20261031 ZJH 说法：几组时点名第几组与相机
                                       : QCoreApplication::translate("AsmToolsCalib", "走位");
        if (!checkReach(vecPlan, strWhat, &strWhy)) return fail(ctx, AsmErr::Config, strWhy);   // 20261012 ZJH A-2
        // 20261014 ZJH Q10b 评审 A-M5：这一组全是随动相机——不求精（R6），也就不预检求精角与求精点（原来照样预检，可能把整次标定白白拦下）
        const bool bGroupRefines = std::any_of(vecGroups.at(g).vecTargets.cbegin(), vecGroups.at(g).vecTargets.cend(),
                                               [](const AsmCalibTarget& t) { return t.pos.eMount == AsmMount::Fixed; });
        if (s.nRefineTimes > 0 && bGroupRefines) {  // 20261031 ZJH 开了求精且这组有固定相机
            std::vector<align::Axis3> vecProbe;   // 20261011 ZJH 只为验求精角
            e = asmCalibRefinePlan(axisG, align::Vec2{}, s, def.platform, &vecProbe, &strWhy);  // 20261031 ZJH 生成一份求精走位只为核角度
            if (e != AsmErr::None) return fail(ctx, e, strWhy);  // 20261031 ZJH 求精设置不合法：原样报
            // 20261012 ZJH A-2：求精的转角与这一组相同（平移随 B 估计变，不影响转得到转不到）——走位之前一并核
            const QString strRef = bMulti ? QCoreApplication::translate("AsmToolsCalib", "求精（第 %1 组）").arg(g + 1)
                                          : QCoreApplication::translate("AsmToolsCalib", "求精");
            if (!checkReach(vecProbe, strRef, &strWhy)) return fail(ctx, AsmErr::Config, strWhy);  // 20261031 ZJH 求精点也核一遍
        }
        vecGroupBase.push_back(axisG);  // 20261031 ZJH 记下这组基准
        vecGroupPlan.push_back(vecPlan);  // 20261031 ZJH 记下这组走位
    }
    // 20261013 ZJH Q9b 评审 A-I1：只设了单独基准位（没有共用组）时，走完要回的起始位姿也在动之前核——机械手停在基座边、工作范围外是常态
    //（读数正解不核范围），原来走完各组才在回起点被拒、整次标定作废；有共用组时起点就是它的第 1 / 12 步，上面已核过
    const bool bOwnAny = std::any_of(vecGroups.cbegin(), vecGroups.cend(), [](const AsmCalibGroup& g) { return g.bOwnBase; });   // 20261012 ZJH 走过单独基准位
    const bool bSharedAny = std::any_of(vecGroups.cbegin(), vecGroups.cend(), [](const AsmCalibGroup& g) { return !g.bOwnBase; });   // 20261013 ZJH 有共用组
    if (bOwnAny && !bSharedAny) {  // 20261031 ZJH 只有单独基准位、没有共用组
        const align::Pose poseBack{base.dX, base.dY, base.dD};   // 20261013 ZJH 起始位姿
        align::AxisVec axBack;                                   // 20261013 ZJH 只为核逆解
        const align::AlignStatus eBack = align::stageInverse(def.stage, poseBack, &axBack);  // 20261031 ZJH 试逆解起始位姿
        if (eBack != align::AlignStatus::Ok) {                   // 20261031 ZJH 起始位姿走不回
            return fail(ctx, AsmErr::Config, QCoreApplication::translate("AsmToolsCalib", "走完回不到起始位姿：%1（还没动；先把平台 / 机械手挪进工作范围再标定）")  // 20261031 ZJH 拒绝并提示先挪进工作范围
                                                 .arg(asmStageInverseError(def.stage, poseBack, eBack)));
        }
    }
    // 20261011 ZJH 求精的 B 估计用「标定求解」节点的 H 自由度（经参数镜像），与求解那一步同一个模型
    const auto eDof = static_cast<align::HomographyDof>(pRt->nodeParams(trunk::kCalibSolve).value(QStringLiteral("dof"), 0).toInt());
    // 20261012 ZJH Q9b-T1 求精的 B 估计也用「标定求解」节点的拟合口径（经参数镜像），与求解那一步同一个口径
    AsmCalibFitOpt fitOpt;
    fitOpt.eFit = asmCalibFitResolve(pRt->nodeParams(trunk::kCalibSolve).value(QStringLiteral("fitAxes"), 0).toInt(), def.stage);  // 20261031 ZJH 拟合口径：节点参数与平台构型共同决定
    fitOpt.plat = def.platform;  // 20261031 ZJH 逻辑平台参数
    // 20261013 ZJH Q9b 评审 A-M2：读回口径要 D 轴直接驱动——动平台之前就拒（原来走完 12 步才在求精 / 求解里报）
    if (fitOpt.eFit == AsmCalibFit::Measured && def.platform.eDDrive != align::DDriveType::Direct) {  // 20261031 ZJH 读回口径但 D 轴不是直接驱动
        return fail(ctx, AsmErr::Config, QCoreApplication::translate("AsmToolsCalib", "读回轴位拟合只支持 D 轴直接驱动（直线驱动的 D 读数是行程、不是角度）——「标定求解」的拟合口径改成命令步长（平台没动）"));  // 20261031 ZJH 拒绝：平台还没动
    }
    const std::atomic_bool& bStop = stopFlag(ctx);   // 20261011 ZJH 停止旗
    AsmCalibWalk walk;                               // 20261011 ZJH 走位记录
    walk.axisBase = base;  // 20261031 ZJH 走位前读回的基准
    walk.settings = s;     // 20261031 ZJH 走位设置
    QVector<QVector<int>> vecGroupCams;              // 20261012 ZJH Q9b-T4 每组的相机在 walk.vecCams 里的下标
    QVector<AsmPosition> vecPosOf;                   // 20261012 ZJH 每台相机拍的位置（与 walk.vecCams 同序）
    QVector<AsmCalibTarget> vecTgtOf;                // 20261014 ZJH Q10b-T4 每台相机的来源（随 XY 的 D± 另一个位置；与 walk.vecCams 同序）
    QVariantList lstCam, lstPos;                     // 20261011 ZJH 输出：相机、用的位置
    QVariantList lstCamBaseX, lstCamBaseY, lstCamBaseD;   // 20261012 ZJH Q9b-T4 输出：每台相机那一组的基准
    // 20261031 ZJH 逐组逐台相机准备走位记录与输出列表
    for (int g = 0; g < vecGroups.size(); ++g) {
        QVector<int> vecIdx;   // 20261012 ZJH 这一组的相机下标
        for (const AsmCalibTarget& t : vecGroups.at(g).vecTargets) {  // 20261031 ZJH 这一组的每台相机
            AsmCalibCamWalk cw;                          // 20261011 ZJH 这台相机
            cw.strCamera = t.strCamera;                  // 20261031 ZJH 相机名
            cw.strPosition = t.pos.strName;              // 20261031 ZJH 用的位置
            cw.axisBase = vecGroupBase.at(g);            // 20261012 ZJH Q9b-T1 / T4 这台相机那一组的基准
            cw.eMount = t.pos.eMount;                    // 20261014 ZJH Q10b-T4 安装方式（来源位置与这台相机同一种，validate 保证）
            // 20261011 ZJH 图幅（评价第 16 行算视野用；取不到就不算）
            if (align::IPositionPort* pPort = pRt->positionPort()) {  // 20261031 ZJH 有位置端口才取图幅
                int nW = 0, nH = 0;                      // 20261031 ZJH 图宽、图高
                QString strSizeErr;                      // 20261031 ZJH 取不到的原因（不拦标定）
                if (pPort->imageSize(t.pos.strStation, &nW, &nH, bStop, &strSizeErr)) {  // 20261031 ZJH 问端口这台相机的图幅
                    cw.nImageW = nW;                     // 20261031 ZJH 图宽
                    cw.nImageH = nH;                     // 20261031 ZJH 图高
                }
            }
            vecIdx.push_back(static_cast<int>(walk.vecCams.size()));  // 20261031 ZJH 这台相机在走位记录里的下标
            walk.vecCams.push_back(cw);  // 20261031 ZJH 加进走位记录
            vecPosOf.push_back(t.pos);   // 20261031 ZJH 拍的位置
            vecTgtOf.push_back(t);       // 20261031 ZJH 来源
            lstCam << t.strCamera;       // 20261031 ZJH 输出：相机
            lstPos << t.pos.strName;     // 20261031 ZJH 输出：位置
            lstCamBaseX << vecGroupBase.at(g).dX;  // 20261031 ZJH 输出：基准 X
            lstCamBaseY << vecGroupBase.at(g).dY;  // 20261031 ZJH 输出：基准 Y
            lstCamBaseD << vecGroupBase.at(g).dD;  // 20261031 ZJH 输出：基准 D
        }
        vecGroupCams.push_back(vecIdx);            // 20261031 ZJH 这一组的相机下标
    }
    int nPoints = 0;   // 20261012 ZJH Q9b-T4 走位点数（各组 12 个加起来）
    for (const std::vector<align::Axis3>& v : vecGroupPlan) nPoints += static_cast<int>(v.size());  // 20261031 ZJH 累加各组走位点数
    ctx.table().setScalar(ctx.strNode, QStringLiteral("camera"), lstCam);  // 20261031 ZJH 写相机列表
    ctx.table().setScalar(ctx.strNode, QStringLiteral("position"), lstPos);  // 20261031 ZJH 写位置列表
    ctx.table().setScalar(ctx.strNode, QStringLiteral("points"), {nPoints});                        // 20261031 ZJH 写走位点数
    ctx.table().setScalar(ctx.strNode, QStringLiteral("refines"), {s.nRefineTimes});                // 20261031 ZJH 写求精次数
    putTriple(ctx, "baseX", "baseY", "baseD", base.dX, base.dY, base.dD);    // 20261031 ZJH 写走位前的基准轴位
    ctx.table().setScalar(ctx.strNode, QStringLiteral("camBaseX"), lstCamBaseX);                    // 20261031 ZJH 写各相机基准 X
    ctx.table().setScalar(ctx.strNode, QStringLiteral("camBaseY"), lstCamBaseY);                    // 20261031 ZJH 写各相机基准 Y
    ctx.table().setScalar(ctx.strNode, QStringLiteral("camBaseD"), lstCamBaseD);                    // 20261031 ZJH 写各相机基准 D
    // 20261106 ZJH 现场简化 P4：主走位一共几步（各组之和）——每步之前把走到第几步写进运行时，调机页 ② 状态行看它
    int nPlanned = 0;
    for (const std::vector<align::Axis3>& vecPlan : vecGroupPlan) nPlanned += static_cast<int>(vecPlan.size());
    pRt->setCalibProgress(0, nPlanned);   // 20261106 ZJH 还没走
    // 20261011 ZJH 一步：（停了就不走）下发并等到位 → 等平台稳定 → 一次并行拍；每步一个子步（同闭环对位）
    int nRound = 0;        // 20261011 ZJH 子步序号（从 1 起）
    int nGroupNo = 0;      // 20261012 ZJH Q9b-T4 正在走第几组（1 起）
    int nGroupStep = 0;    // 20261012 ZJH Q9b-T4 这一组里第几步（1 起）
    QString strGroupCams;  // 20261012 ZJH Q9b-T4 这一组的相机
    // 20261012 ZJH Q9b-T4 被中止的说法：只有一组时与原来一字不差，几组时点名第几组（哪几台相机）第几步
    auto abortedText = [&](int nThis) {
        // 20261012 ZJH 回起始位姿那一步（不属于哪一组；只有一组单独基准位时也有这一步）
        if (nGroupNo == 0) {
            return QCoreApplication::translate("AsmToolsCalib", "标定走位在回起始位姿时被中止（平台停在最后一组的走位附近，没回到起始位姿）");  // 20261031 ZJH 回起始位姿时被中止
        }
        if (bMulti) {  // 20261031 ZJH 几组：点名组、相机与步号
            return QCoreApplication::translate("AsmToolsCalib", "标定走位在第 %1 组（%2）第 %3 步被中止").arg(nGroupNo).arg(strGroupCams).arg(nGroupStep);  // 20261031 ZJH 第几组哪几台相机第几步
        }
        return QCoreApplication::translate("AsmToolsCalib", "标定走位被中止（平台停在第 %1 步）").arg(nThis);  // 20261031 ZJH 一组：只说第几步
    };
    // 20261012 ZJH Q9b-T4 下发并等到位（拍不拍由调用方定）：停了 / 下发失败交回假、填错误码与原因
    auto moveTo = [&](const align::Axis3& target, int nThis, AsmErr* peErr, QString* pstrErr) -> bool {
        const QString strAborted = abortedText(nThis);  // 20261031 ZJH 先备好被中止的说法
        if (bStop.load()) {  // 20261031 ZJH 已被叫停：不下发
            *peErr = AsmErr::Aborted;                   // 20261031 ZJH 中止
            *pstrErr = strAborted;                      // 20261031 ZJH 被中止的说法
            return false;        // 20261031 ZJH 不下发
        }
        bool bTimeout = false;   // 20261011 ZJH 到位超时
        QString strMove;         // 20261011 ZJH 下发失败的原因
        if (!pMotion->moveAbsolute(target, s.nMoveMs, &bStop, &bTimeout, &strMove)) {  // 20261031 ZJH 下发并等到位
            *peErr = bStop.load() ? AsmErr::Aborted : (bTimeout ? AsmErr::MotionTimeout : AsmErr::Config);  // 20261031 ZJH 被停、超时或配置问题
            // 20261012 ZJH Q9a 评审 A-I6：机械手被停的是「等」，它可能还在走——保留运动输出的原话，不说「平台停在第 N 步」。
            // 20261014 ZJH Q11a-T2（裁定 Q11a-R6）：按运动输出停得住吗判，不按机械手构型——PLC 被停只撤运动请求，同样可能还在走
            if (bStop.load() && !pMotion->driveInfo().bStopHalts) {
                if (nGroupNo == 0) {   // 20261012 ZJH Q9b-T4 回起始位姿那一步
                    *pstrErr = QCoreApplication::translate("AsmToolsCalib", "标定走位在回起始位姿时被中止：%1").arg(strMove);  // 20261031 ZJH 带上运动输出的原话
                } else {               // 20261031 ZJH 走位中途被停
                    // 20261014 ZJH Q11a 评审 B-m5：一次多参数替换（相机名、运动输出的原话里带 %N 时链式替换会串改）
                    *pstrErr = bMulti ? QCoreApplication::translate("AsmToolsCalib", "标定走位在第 %1 组（%2）第 %3 步被中止：%4")
                                            .arg(QString::number(nGroupNo), strGroupCams, QString::number(nGroupStep), strMove)
                                      : QCoreApplication::translate("AsmToolsCalib", "标定走位在第 %1 步被中止：%2").arg(QString::number(nThis), strMove);
                }
            } else {  // 20261031 ZJH 停得住或没被停
                *pstrErr = bStop.load() ? strAborted : strMove;  // 20261031 ZJH 被停说停在哪，否则给运动输出的原因
            }
            return false;  // 20261031 ZJH 没走到
        }
        return true;       // 20261031 ZJH 到位
    };
    // 20261031 ZJH 走一步：下发等到位、等稳定、并行拍，每步记一条子步
    auto step = [&](const align::Axis3& target, const QVector<AsmPosition>& vecShoot, const QString& strStep, AsmCaptureResult* pCap, AsmErr* peErr,
                    QString* pstrErr) -> bool {
        const qint64 nT0 = foundation::nowUs();   // 20261011 ZJH 子步开始
        const int nThis = ++nRound;               // 20261011 ZJH 本步序号
        ++nGroupStep;                             // 20261012 ZJH Q9b-T4 这一组里的步号
        pRt->setCalibProgress(nThis, nPlanned);   // 20261106 ZJH 现场简化 P4：走到第几步（界面状态行）
        auto noteStep = [&](bool bOk, const QString& strNote) {  // 20261031 ZJH 记本步子步
            pRt->noteSub(nSeq, ctx.strNode, AsmTraceSub{nThis, strStep, nT0, foundation::nowUs() - nT0, bOk, strNote});  // 20261031 ZJH 子步挂到本轮本节点
        };
        if (!moveTo(target, nThis, peErr, pstrErr)) {            // 20261031 ZJH 没走到位
            noteStep(false, *pstrErr);           // 20261031 ZJH 记失败子步
            return false;                        // 20261031 ZJH 这一步失败
        }
        if (!waitSettle(s.nSettleMs, bStop)) {   // 20261011 ZJH 等平台稳定时被停
            *peErr = AsmErr::Aborted;            // 20261031 ZJH 中止
            *pstrErr = abortedText(nThis);       // 20261031 ZJH 被中止的说法
            noteStep(false, *pstrErr);           // 20261031 ZJH 记失败子步
            return false;                        // 20261031 ZJH 这一步失败
        }
        if (!capturePositions(*pRt, vecShoot, AsmShot::Calib, s.nCaptureMs, bStop, pCap)) {   // 20261011 ZJH Q2a-T9 标定走位：卡槽一个都不跑
            *peErr = pCap->eErr;                 // 20261031 ZJH 错误码照拍照的
            *pstrErr = pCap->strErr;             // 20261031 ZJH 原因照拍照的
            noteStep(false, *pstrErr);           // 20261031 ZJH 记失败子步
            return false;                        // 20261031 ZJH 这一步失败
        }
        noteStep(true, axisText(pCap->axis));   // 20261011 ZJH 备注拍照时的轴位
        return true;               // 20261031 ZJH 这一步成了
    };
    AsmErr eStep = AsmErr::None;   // 20261011 ZJH 一步失败的错误码
    QString strStep;               // 20261011 ZJH 一步失败的原因
    // 20261031 ZJH 逐组走
    for (int g = 0; g < vecGroups.size(); ++g) {
        nGroupNo = g + 1;                         // 20261012 ZJH Q9b-T4 第几组
        nGroupStep = 0;            // 20261031 ZJH 组内步号从头数
        strGroupCams = camerasOf(vecGroups.at(g));         // 20261031 ZJH 这一组的相机名
        const QVector<int>& vecIdx = vecGroupCams.at(g);   // 20261012 ZJH 这一组的相机下标
        const QString strWalkStep = bMulti ? QCoreApplication::translate("AsmToolsCalib", "走位 · %1").arg(strGroupCams)  // 20261031 ZJH 子步名：几组时带相机名
                                           : QCoreApplication::translate("AsmToolsCalib", "走位");
        // 20261011 ZJH ③ 12 个走位：每步一次并行拍这一组的相机（第 1 步就是走到这一组的基准位）
        const std::vector<align::Axis3>& vecPlan = vecGroupPlan.at(g);   // 20261014 ZJH 这一组的 12 个走位
        // 20261031 ZJH 这一组的 12 个走位
        for (std::size_t k = 0; k < vecPlan.size(); ++k) {
            // 20261014 ZJH Q10b-T4 这一步要拍的位置：每台相机一个；随 XY 的相机 D± 两步拍随平台走的 Mark，
            // 第 0 步（基准位）另拍它一次——D± 的起点（裁定 Q10b-R4）
            const bool bDStep = k == static_cast<std::size_t>(align::kCalibFitPointCount) || k == static_cast<std::size_t>(align::kCalibFitPointCount) + 1;
            QVector<AsmPosition> vecShoot;   // 20261011 ZJH 每步要拍的位置
            QVector<int> vecCamOf;           // 20261014 ZJH 每个位置是哪台相机的（walk.vecCams 下标）
            QVector<bool> vecIsStart;        // 20261014 ZJH 是不是「D± 起点」那一拍
            // 20261031 ZJH 每台相机这一步要拍的位置
            for (int c : vecIdx) {
                const AsmCalibTarget& t = vecTgtOf.at(c);   // 20261014 ZJH 这台相机的来源
                vecShoot.push_back(t.bHasD && bDStep ? t.posD : t.pos);  // 20261031 ZJH 随 XY 的相机 D± 两步拍另一个位置
                vecCamOf.push_back(c);     // 20261031 ZJH 是哪台相机的
                vecIsStart.push_back(false);                // 20261031 ZJH 不是起点那一拍
                if (t.bHasD && k == 0) {   // 20261014 ZJH 随 XY：基准位多拍一个
                    vecShoot.push_back(t.posD);             // 20261031 ZJH 基准位多拍随平台走的 Mark
                    vecCamOf.push_back(c);                  // 20261031 ZJH 是哪台相机的
                    vecIsStart.push_back(true);             // 20261031 ZJH 是起点那一拍
                }
            }
            AsmCaptureResult cap;   // 20261011 ZJH 这一步的拍照结果（与 vecShoot 同序）
            if (!step(vecPlan[k], vecShoot, strWalkStep, &cap, &eStep, &strStep)) return fail(ctx, eStep, strStep);  // 20261031 ZJH 走这一步，失败就带它的错误码结束本工步
            // 20261031 ZJH 拍到的像点按相机记进走位记录
            for (int j = 0; j < vecShoot.size(); ++j) {
                AsmCalibCamWalk& cw = walk.vecCams[vecCamOf.at(j)];                     // 20261031 ZJH 这个位置所属相机的走位记录
                const align::Vec2 vImg{cap.vecMarks.at(j).dX, cap.vecMarks.at(j).dY};   // 20261014 ZJH 这个位置的像点
                if (vecIsStart.at(j)) {   // 20261014 ZJH D± 起点：单独记，不进 12 个走位像点
                    cw.bStartD = true;    // 20261031 ZJH 有 D± 起点
                    cw.vStartImgD = vImg;  // 20261031 ZJH 起点像点
                    continue;
                }
                cw.vecImg.push_back(vImg);  // 20261031 ZJH 走位像点
                cw.vecAxes.push_back(cap.axis);  // 20261031 ZJH 拍照时读回的轴位
            }
        }
        // 20261013 ZJH Q9b 评审 A-M1：单独基准位的组，Q 取第 0 步拍照时读回的轴位——m0 / B 是在实际到位处拍的（伺服到位带几 µm、机械手到位门限），
        // 拿下发的基准位当 Q，这台相机的像素换平台整体偏这一截；共用组的 Q 本来就是走位前读回的当前位姿（老方案逐位不变）
        if (vecGroups.at(g).bOwnBase) {
            for (int c : vecIdx) {                       // 20261031 ZJH 这一组每台相机
                AsmCalibCamWalk& cw = walk.vecCams[c];   // 20261013 ZJH 这台相机
                if (!cw.vecAxes.empty()) cw.axisBase = cw.vecAxes.front();  // 20261031 ZJH 基准换成第 0 步读回的轴位
            }
        }
        // 20261012 ZJH Q8 评审 A-M3：走位前没取到图幅的（端口还没缓存帧、相机报不出宽高），走完 12 步再取一次——这时端口已缓存了帧尺寸、不阻塞
        if (align::IPositionPort* pPort = pRt->positionPort()) {
            for (int c : vecIdx) {                       // 20261031 ZJH 这一组每台相机
                AsmCalibCamWalk& cw = walk.vecCams[c];   // 20261012 ZJH 这台相机
                if (cw.nImageW > 0 && cw.nImageH > 0) continue;   // 20261012 ZJH 已有
                int nW = 0, nH = 0;   // 20261012 ZJH 宽、高
                QString strSizeErr;   // 20261012 ZJH 取不到的原因（不拦标定）
                if (pPort->imageSize(vecPosOf.at(c).strStation, &nW, &nH, bStop, &strSizeErr)) {  // 20261031 ZJH 再问一次图幅
                    cw.nImageW = nW;  // 20261031 ZJH 图宽
                    cw.nImageH = nH;  // 20261031 ZJH 图高
                }
            }
        }
        // 20261011 ZJH ④ 求精：逐台相机，按到目前为止的 B 估计走 3 步（每台相机的旋转中心估计不同，不能一起走）
        for (int c : vecIdx) {
            // 20261014 ZJH Q10b-T4 随动相机不求精（裁定 Q10b-R6）：求精按「Mark 绕旋转中心转、留在视野里」走，随动时会把世界里固定的 Mark 带出视野
            if (walk.vecCams.at(c).eMount != AsmMount::Fixed) continue;
            // 20261031 ZJH 求精若干轮
            for (int r = 0; r < s.nRefineTimes; ++r) {
                AsmCalibCamResult cur;   // 20261011 ZJH 用前 r 次求精的解
                e = asmSolveCalibCam(walk.vecCams.at(c), s, eDof, 0, &cur, &strWhy, r, fitOpt);  // 20261031 ZJH 用目前的数据求一次解
                if (e != AsmErr::None) return fail(ctx, e, strWhy);  // 20261031 ZJH 求不出：原样报
                std::vector<align::Axis3> vecRef;   // 20261011 ZJH 3 个求精轴位
                e = asmCalibRefinePlan(walk.vecCams.at(c).axisBase, cur.info.vBenchPlatform, s, def.platform, &vecRef, &strWhy);  // 20261031 ZJH 按当前旋转中心估计生成 3 个求精走位
                if (e != AsmErr::None) return fail(ctx, e, strWhy);  // 20261031 ZJH 生成不了：原样报
                // 20261012 ZJH A-2：这一轮的求精点动平台之前再核一遍（防御：转角同上面那组）
                if (!checkReach(vecRef, QCoreApplication::translate("AsmToolsCalib", "求精"), &strWhy)) return fail(ctx, AsmErr::Config, strWhy);
                std::vector<align::Vec2> vecImg;    // 20261011 ZJH 3 个像点
                std::vector<align::Axis3> vecAx;    // 20261012 ZJH Q9b-T1 3 步拍照时读回的轴位（读回口径的求精用）
                const QString strRefine = QCoreApplication::translate("AsmToolsCalib", "求精 %1").arg(walk.vecCams.at(c).strCamera);  // 20261031 ZJH 子步名：求精加相机名
                for (const align::Axis3& a : vecRef) {  // 20261031 ZJH 逐个求精走位
                    AsmCaptureResult cap;               // 20261031 ZJH 这一步的拍照结果
                    if (!step(a, QVector<AsmPosition>{vecPosOf.at(c)}, strRefine, &cap, &eStep, &strStep)) return fail(ctx, eStep, strStep);  // 20261031 ZJH 只拍这台相机的位置
                    vecImg.push_back(align::Vec2{cap.vecMarks.at(0).dX, cap.vecMarks.at(0).dY});  // 20261031 ZJH 记像点
                    vecAx.push_back(cap.axis);          // 20261031 ZJH 记读回轴位
                }
                walk.vecCams[c].vecRefine.push_back(vecImg);  // 20261031 ZJH 这一轮的求精像点
                walk.vecCams[c].vecRefineAxes.push_back(vecAx);  // 20261031 ZJH 这一轮的求精轴位
            }
        }
    }
    // 20261013 ZJH Q9b 评审 A-M1：每台相机的基准按实际用的 Q 再写一遍（单独基准位的组换成了第 0 步读回）
    {
        QVariantList lstBx, lstBy, lstBd;   // 20261013 ZJH 与 camera 同序
        for (const AsmCalibCamWalk& cw : walk.vecCams) {  // 20261031 ZJH 逐台相机
            lstBx << cw.axisBase.dX;                      // 20261031 ZJH 基准 X
            lstBy << cw.axisBase.dY;                      // 20261031 ZJH 基准 Y
            lstBd << cw.axisBase.dD;                      // 20261031 ZJH 基准 D
        }
        ctx.table().setScalar(ctx.strNode, QStringLiteral("camBaseX"), lstBx);  // 20261031 ZJH 重写各相机基准 X
        ctx.table().setScalar(ctx.strNode, QStringLiteral("camBaseY"), lstBy);  // 20261031 ZJH 重写各相机基准 Y
        ctx.table().setScalar(ctx.strNode, QStringLiteral("camBaseD"), lstBd);  // 20261031 ZJH 重写各相机基准 D
    }
    // 20261012 ZJH Q9b-T4 走过单独基准位的组：回起始位姿（共用组的 12 步本来就回基准；失败照常报，平台停在最后那一组附近）
    if (bOwnAny) {
        const qint64 nT0 = foundation::nowUs();   // 20261012 ZJH 子步开始
        const int nThis = ++nRound;               // 20261012 ZJH 本步序号
        nGroupNo = 0;                             // 20261012 ZJH 回起点不算哪一组
        nGroupStep = 0;  // 20261031 ZJH 组内步号清零
        const QString strBack = QCoreApplication::translate("AsmToolsCalib", "回起始位姿");  // 20261031 ZJH 子步名
        const bool bBack = moveTo(base, nThis, &eStep, &strStep);                       // 20261031 ZJH 回起始位姿
        pRt->noteSub(nSeq, ctx.strNode, AsmTraceSub{nThis, strBack, nT0, foundation::nowUs() - nT0, bBack, bBack ? axisText(base) : strStep});  // 20261031 ZJH 记子步：成了写轴位，没成写原因
        if (!bBack) return fail(ctx, eStep, strStep);  // 20261031 ZJH 回不去：原样报
    }
    // 20261011 ZJH ⑤ 交给「标定求解」（本轮上下文）
    pRt->updateRound(nSeq, [&walk](AsmRound& rr) {
        rr.bCalibWalked = true;  // 20261031 ZJH 走过位了
        rr.calibWalk = walk;     // 20261031 ZJH 本轮走位记录
    });
    return done(ctx, AsmErr::None, QString());  // 20261031 ZJH 本工步成功
}

// ============================ 标定求解 ============================

QString AsmCalibSolveTool::typeName() const { return QLatin1String(kTypeCalibSolve); }
QString AsmCalibSolveTool::displayName() const { return QStringLiteral("标定求解"); }  // 20261031 ZJH 显示名（界面按 Tools 上下文译）

// 20261031 ZJH 标定求解的参数：H 自由度与拟合口径
const QVector<abi::ParamSpec>& AsmCalibSolveTool::paramSpecs() const {
    static const QVector<abi::ParamSpec> s_vec = {  // 20261031 ZJH 函数内静态：只初始化一次
        enumSpec("dof", QStringLiteral("H 自由度"), QStringLiteral("标定求解"), 0,  // 20261031 ZJH H 自由度，缺省自动
                 {QStringLiteral("自动"), QStringLiteral("相似（4）"), QStringLiteral("仿射（6）"), QStringLiteral("射影（8）")},
                 QStringLiteral("九点拟合 H 用的模型；自动 = 点数够就用射影（与 BV 同）"), abi::ParamTier::Expert),
        // 20261012 ZJH Q9b-T1 拟合口径（裁定 Q9b-R6）
        enumSpec("fitAxes", QStringLiteral("拟合用的轴位"), QStringLiteral("标定求解"), 0,
                 {QStringLiteral("自动"), QStringLiteral("命令步长"), QStringLiteral("读回轴位")},
                 QStringLiteral("自动 = 机械手平台用每步拍照前读回的轴位（重复性 ±10–20 µm 不混进 H），别的用命令步长；D 轴直线驱动不能用读回"),
                 abi::ParamTier::Expert),
    };
    return s_vec;  // 20261031 ZJH 交回声明表
}

// 20261031 ZJH 输出：每台相机的分辨率、夹角、残差、B、评价、镜像与拟合口径
QVector<abi::FieldDesc> AsmCalibSolveTool::outputFields() const {
    return {listField("camera", QStringLiteral("相机"), QMetaType::QString, QString(), QStringLiteral("camera")),  // 20261031 ZJH 依次列出全部输出字段
            listField("resolution", QStringLiteral("分辨率"), QMetaType::Double, QStringLiteral("mm/px"), QStringLiteral("camera")),
            listField("phi", QStringLiteral("φ"), QMetaType::Double, QStringLiteral("°"), QStringLiteral("camera")),
            listField("maxResidual", QStringLiteral("最大残差"), QMetaType::Double, QStringLiteral("mm"), QStringLiteral("camera")),
            listField("benchX", QStringLiteral("B X"), QMetaType::Double, QStringLiteral("mm"), QStringLiteral("camera")),
            listField("benchY", QStringLiteral("B Y"), QMetaType::Double, QStringLiteral("mm"), QStringLiteral("camera")),
            listField("evalOk", QStringLiteral("评价"), QMetaType::Bool, QString(), QStringLiteral("camera")),
            listField("mirror", QStringLiteral("镜像"), QMetaType::Bool, QString(), QStringLiteral("camera")),
            listField("fit", QStringLiteral("拟合口径"), QMetaType::QString, QString(), QStringLiteral("camera")),   // 20261012 ZJH Q9b-T1
            field(abi::kFieldOk, QStringLiteral("通过"), QMetaType::Bool), field("err", QStringLiteral("错误码"), QMetaType::Int)};
}

// 20261031 ZJH 校验参数后整份生效
bool AsmCalibSolveTool::applyParams(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet checked = params;   // 20261011 ZJH 副本上校验
    if (!abi::ParamSet::validate(paramSpecs(), checked, pErr)) return false;  // 20261031 ZJH 校验不过原样返回假，pErr 说原因
    m_params = checked;               // 20261031 ZJH 生效
    return true;                      // 20261031 ZJH 参数已生效
}

// 20261031 ZJH 标定求解：逐台相机按走位记录求标定，结果交给存标定
abi::ToolStatus AsmCalibSolveTool::run(abi::ToolContext& ctx) {
    const std::shared_ptr<AsmRuntime> pRt = runtimeOf(ctx);   // 20261011 ZJH 本工位的服务
    if (!pRt) return abi::ToolStatus::ConfigError;            // 20261031 ZJH 取不到运行时：配置错（原因已写）
    const quint64 nSeq = ctx.pRun->nRunSeq;                   // 20261011 ZJH 轮次号
    AsmCapsuleScope capScope(*pRt, ctx, typeName(), m_params, outputFields());   // 20261011 ZJH Q2a-T7 收尾时交胶囊（算成了能重放）
    const AsmRound r = pRt->round(nSeq);                      // 20261011 ZJH 本轮上下文
    if (!r.bCalibWalked) return fail(ctx, AsmErr::CalibFailed, upstreamMissing(trunk::kCalibWalk));       // 20261031 ZJH 上游走位没成
    capScope.setInputs(asmCalibWalkFields(r.calibWalk));           // 20261011 ZJH 输入：各相机走了几点、求精几次、基准轴位
    const auto eDof = static_cast<align::HomographyDof>(m_params.value(QStringLiteral("dof")).toInt());   // 20261011 ZJH H 自由度
    // 20261012 ZJH Q9b-T1 拟合口径：自动按工位定义的平台构型定（机械手读回）
    const AssemblyDef defNow = pRt->def();   // 20261012 ZJH 定义（拷贝：平台构型与逻辑平台）
    AsmCalibFitOpt fitOpt;                   // 20261031 ZJH 拟合口径
    fitOpt.eFit = asmCalibFitResolve(m_params.value(QStringLiteral("fitAxes"), 0).toInt(), defNow.stage);  // 20261031 ZJH 节点参数与平台构型共同决定
    fitOpt.plat = defNow.platform;           // 20261031 ZJH 逻辑平台参数
    const qint64 nNowMs = QDateTime::currentMSecsSinceEpoch();   // 20261011 ZJH 标定时刻（同一次标定各相机同一刻）
    QVector<AsmCalibCamResult> vec;                              // 20261011 ZJH 各相机的解
    int nRound = 0;   // 20261011 ZJH 子步序号（一台相机一个）
    // 20261031 ZJH 逐台相机求解
    for (const AsmCalibCamWalk& cw : r.calibWalk.vecCams) {
        const qint64 nT0 = foundation::nowUs();   // 20261011 ZJH 子步开始
        AsmCalibCamResult res;                    // 20261011 ZJH 这台相机的解
        QString strWhy;  // 20261031 ZJH 求不出的原因
        const AsmErr e = asmSolveCalibCam(cw, r.calibWalk.settings, eDof, nNowMs, &res, &strWhy, -1, fitOpt);  // 20261031 ZJH 这台相机求标定，求精轮次传 -1 表示走过的求精全用上
        // 20261011 ZJH 子步：相机名 + 一句话（阶段板卡片逐行显示它）
        pRt->noteSub(nSeq, ctx.strNode, AsmTraceSub{++nRound, cw.strCamera, nT0, foundation::nowUs() - nT0, e == AsmErr::None, e == AsmErr::None ? calibSummary(res) : strWhy});
        if (e != AsmErr::None) {  // 20261031 ZJH 这台求不出
            asmPutFields(ctx, asmCalibSolveFields(vec));   // 20261011 ZJH 已算出的几台照样给
            return fail(ctx, e, strWhy);                   // 20261031 ZJH 标定失败：原样报
        }
        vec.push_back(res);                        // 20261031 ZJH 收下这台的解
    }
    asmPutFields(ctx, asmCalibSolveFields(vec));   // 20261011 ZJH 输出（与胶囊、重放同一套字段）
    capScope.setReplay(r);                               // 20261011 ZJH 重放从走位记录起算
    // 20261011 ZJH 交给「存标定」（评价 NG 只提示不拦：BV 同样不拦 PLC 回复）
    pRt->updateRound(nSeq, [&vec](AsmRound& rr) {
        rr.bCalibSolved = true;  // 20261031 ZJH 求解成了
        rr.vecCalib = vec;       // 20261031 ZJH 本轮各相机的解
    });
    return done(ctx, AsmErr::None, QString());  // 20261031 ZJH 本工步成功
}

// ============================ 存标定 ============================

QString AsmCalibSaveTool::typeName() const { return QLatin1String(kTypeCalibSave); }
QString AsmCalibSaveTool::displayName() const { return QStringLiteral("存标定"); }  // 20261031 ZJH 显示名（界面按 Tools 上下文译）

// 20261031 ZJH 存标定的参数：目标沿用对象标定
const QVector<abi::ParamSpec>& AsmCalibSaveTool::paramSpecs() const {
    static const QVector<abi::ParamSpec> s_vec = {  // 20261031 ZJH 函数内静态：只初始化一次
        boolSpec("targetFollowsObject", QStringLiteral("目标沿用对象标定"), QStringLiteral("存标定"), true,  // 20261031 ZJH 缺省开
                 QStringLiteral("同一台相机的目标标定照抄对象标定（目标与对象的 Mark 在同一高度时开着；不在同一高度要另标目标）")),
    };
    return s_vec;  // 20261031 ZJH 交回声明表
}

// 20261031 ZJH 输出：存了哪些键、作废了几个目标 Mark
QVector<abi::FieldDesc> AsmCalibSaveTool::outputFields() const {
    return {listField("key", QStringLiteral("已存"), QMetaType::QString, QString(), QStringLiteral("key")),  // 20261031 ZJH 依次列出全部输出字段
            field("invalidated", QStringLiteral("作废的目标 Mark"), QMetaType::Int),
            field(abi::kFieldOk, QStringLiteral("通过"), QMetaType::Bool), field("err", QStringLiteral("错误码"), QMetaType::Int)};
}

// 20261031 ZJH 校验参数后整份生效
bool AsmCalibSaveTool::applyParams(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet checked = params;   // 20261011 ZJH 副本上校验
    if (!abi::ParamSet::validate(paramSpecs(), checked, pErr)) return false;  // 20261031 ZJH 校验不过原样返回假，pErr 说原因
    m_params = checked;               // 20261031 ZJH 生效
    return true;                      // 20261031 ZJH 参数已生效
}

// 20261031 ZJH 存标定：按用途写进标定库、作废旧目标 Mark、按需把 EWMA 偏置归零、落盘并记审计
abi::ToolStatus AsmCalibSaveTool::run(abi::ToolContext& ctx) {
    const std::shared_ptr<AsmRuntime> pRt = runtimeOf(ctx);   // 20261011 ZJH 本工位的服务
    if (!pRt) return abi::ToolStatus::ConfigError;            // 20261031 ZJH 取不到运行时：配置错（原因已写）
    const quint64 nSeq = ctx.pRun->nRunSeq;                   // 20261011 ZJH 轮次号
    // 20261011 ZJH Q2a-T7 收尾时交胶囊（存了哪些键、作废了几个目标 Mark）；会改标定库，不能重放
    AsmCapsuleScope capScope(*pRt, ctx, typeName(), m_params, outputFields(), QCoreApplication::translate("AsmToolsCalib", "会改标定库"));
    const AsmRound r = pRt->round(nSeq);                      // 20261011 ZJH 本轮上下文
    if (!r.bCalibSolved) return fail(ctx, AsmErr::CalibFailed, upstreamMissing(trunk::kCalibSolve));  // 20261031 ZJH 上游求解没成
    capScope.setInputs(asmCalibSolveFields(r.vecCalib));           // 20261011 ZJH 输入：各相机的解
    const bool bFollow = m_params.value(QStringLiteral("targetFollowsObject"), true).toBool();   // 20261011 ZJH 目标沿用对象
    const AssemblyDef def = pRt->def();                       // 20261011 ZJH 定义（哪台相机管目标位置）
    QStringList lstBefore, lstAfter;                          // 20261011 ZJH 审计：改前、改后
    QVariantList lstKeys;                                     // 20261011 ZJH 输出：存了哪些键
    QSet<QString> setTargetCams;                              // 20261011 ZJH 目标标定被换掉的相机
    int nRound = 0;                                           // 20261011 ZJH 子步序号
    // 20261011 ZJH 写一份并记审计与子步
    auto put = [&](const AsmCalibCamResult& c, AsmRole eRole) {
        const qint64 nT0 = foundation::nowUs();               // 20261011 ZJH 子步开始
        const QString strKey = AsmCalibStore::keyOf(c.strCamera, eRole);  // 20261031 ZJH 标定库里的键：相机与用途
        align::CalibInfo old;                                 // 20261011 ZJH 改前那份
        // 20261014 ZJH Q10b 评审 B-M5：改前那份不按安装方式过滤（正在被覆盖的就是它），随动标的带上安装方式
        AsmCalibExtra exOld;                                  // 20261014 ZJH 改前那份的附带（安装方式）
        pRt->calib().extraFor(c.strCamera, eRole, &exOld);    // 20261031 ZJH 改前那份的附带信息
        const bool bHave = pRt->calib().calibFor(c.strCamera, eRole, &old, exOld.eMount);  // 20261031 ZJH 改前那份标定
        lstBefore << auditText(exOld.eMount == AsmMount::Fixed ? strKey : strKey + QStringLiteral("·") + asmMountKey(exOld.eMount), bHave, old);   // i18n: skip（审计）
        AsmCalibExtra exNew = c.extra;                               // 20261026 ZJH P2-f2b：记下标定时的指纹（平台 / 方式改了就对不上）
        exNew.strFp = asmCalibFingerprint(def, c.strCamera);         // 20261031 ZJH 记下标定时的指纹
        pRt->calib().setCalibFor(c.strCamera, eRole, c.info, exNew);  // 20261031 ZJH 写进标定库（内存）
        lstAfter << auditText(strKey, true, c.info);                  // 20261031 ZJH 审计：改后
        lstKeys << strKey;  // 20261031 ZJH 输出：存了的键
        pRt->noteSub(nSeq, ctx.strNode, AsmTraceSub{++nRound, strKey, nT0, foundation::nowUs() - nT0, true, QCoreApplication::translate("AsmToolsCalib", "已存")});  // 20261031 ZJH 记子步
    };
    // 20261031 ZJH 逐台相机按用途写
    for (const AsmCalibCamResult& c : r.vecCalib) {
        // 20261011 ZJH 对象：标的就是它；目标沿用对象：只给管着目标位置的相机写（BV FCCI 的做法）。
        // 20261012 ZJH Q9b-T2 按这台相机的生产用途写（标定点不单独存）：只拍目标的相机（用标定点标的）直接写目标那份，不看开关
        for (const AsmRole eRole : asmCalibSaveRoles(def, c.strCamera, bFollow)) {
            put(c, eRole);  // 20261031 ZJH 写一份
            if (eRole == AsmRole::Target) setTargetCams.insert(c.strCamera);  // 20261031 ZJH 目标标定被换的相机
        }
    }
    // 20261011 ZJH 作废这些相机上目标位置的已存 Mark（标定换了，旧像点换出来的世界坐标不再可信——同 BV FCLB）
    QSet<int> setPoints;   // 20261011 ZJH 要作废的目标点号
    // 20261031 ZJH 找这些相机上的目标点
    for (const AsmPosition& p : def.vecPositions) {
        if (p.eRole == AsmRole::Target && setTargetCams.contains(p.strCamera)) setPoints.insert(p.nPoint);  // 20261031 ZJH 是目标且相机的目标标定换了
    }
    int nInvalidated = 0;   // 20261011 ZJH 作废了几个
    if (!setPoints.isEmpty()) {  // 20261031 ZJH 有要作废的才动引擎变量
        pRt->vars().update([&](AsmVarsData& d) {  // 20261031 ZJH 在引擎变量的锁里改
            for (int n : setPoints) {             // 20261031 ZJH 逐个点号
                auto it = d.mapTargets.find(n);   // 20261031 ZJH 找这个点的 Mark
                if (it == d.mapTargets.end() || !it->bValid) continue;   // 20261011 ZJH 没拍过 / 已无效
                it->bValid = false;               // 20261031 ZJH 记为无效
                ++nInvalidated;                   // 20261031 ZJH 计数
            }
        });
    }
    // 20261012 ZJH Q7-T4（设计 §6）：标定换了，当前品种的 EWMA 偏置是在旧标定下学的——归零、记审计、记子步。
    // 别的品种在读入时按标定时刻判（裁定 Q7-R6）。内存里的标定已经换上，落盘失败也一样归零
    AsmEwmaState ewmaOld;   // 20261012 ZJH 归零前（锁里取：与界面「清零」并发时只有一边记）
    const AsmEwmaState ewmaNow = pRt->vars().snapshot().ewma;   // 20261012 ZJH 先看一眼：没学过、也没有令牌的不碰（关着的工位文件不动）
    if (asmEwmaLearned(ewmaNow) || ewmaNow.bAimValid) {               // 20261031 ZJH 学过或有令牌才处理
        const qint64 nNowMs = QDateTime::currentMSecsSinceEpoch();    // 20261012 ZJH 归零时刻
        pRt->vars().update([&ewmaOld, nNowMs](AsmVarsData& d) {       // 20261031 ZJH 在引擎变量的锁里改
            ewmaOld = d.ewma;  // 20261031 ZJH 记下归零前
            if (asmEwmaLearned(d.ewma)) {  // 20261031 ZJH 学过
                d.ewma = asmEwmaResetState(AsmEwmaReset::Recalibrated, nNowMs);   // 20261012 ZJH 学过的整段归零、留「重新标定」的说明（落盘在一轮结束时）
            } else {                       // 20261031 ZJH 没学过
                // 20261012 ZJH Q7 评审 A-M2：没学过（B 还是零）——只作废旧标定下的瞄准令牌，最近一次 E 与上次的归零说明留着，不记审计
                d.ewma.bAimValid = false;
                d.ewma.poseAimBias = align::Pose();  // 20261031 ZJH 清掉那次扣的 B
            }
        });
    }
    if (asmEwmaLearned(ewmaOld)) {                // 20261031 ZJH 归零前学过：记审计与子步
        const qint64 nT0 = foundation::nowUs();   // 20261012 ZJH 子步开始
        // 20261012 ZJH Q7 评审 B-Q2：标定换了引起的归零是系统做的，审计记在「系统（重新标定）」头上
        asmEwmaAuditReset(pRt->station(), pRt->vars().owner(), ewmaOld, QStringLiteral("清零（重新标定）"), QStringLiteral("系统（重新标定）"));   // i18n: skip（审计）
        pRt->noteSub(nSeq, ctx.strNode,           // 20261031 ZJH 记 EWMA 归零子步
                     AsmTraceSub{++nRound, QCoreApplication::translate("AsmToolsCalib", "EWMA 偏置"), nT0, foundation::nowUs() - nT0, true,
                                 QCoreApplication::translate("AsmToolsCalib", "标定换了，归零（B = %1，%2 件）")
                                     .arg(asmEwmaBiasText(ewmaOld.poseBias))
                                     .arg(ewmaOld.nUpdates)});
    }
    ctx.table().setScalar(ctx.strNode, QStringLiteral("key"), lstKeys);  // 20261031 ZJH 写存了的键
    ctx.table().setScalar(ctx.strNode, QStringLiteral("invalidated"), {nInvalidated});  // 20261031 ZJH 写作废个数
    // 20261011 ZJH 落盘（内存里已换上：这一次开机照样用新的；落盘失败说清楚重启会丢）
    QString strErr;
    if (!pRt->calib().save(&strErr)) {  // 20261031 ZJH 标定库落盘
        return fail(ctx, AsmErr::Config, QCoreApplication::translate("AsmToolsCalib", "标定已换上，但落盘失败（%1）：重启之后会丢，要重标").arg(strErr));                        // 20261031 ZJH 落盘失败：提示重启会丢
    }
    foundation::Audit::record(QStringLiteral("装配标定/%1").arg(pRt->station()), lstBefore.join(QStringLiteral("；")), lstAfter.join(QStringLiteral("；")));   // i18n: skip（审计照旧中文）
    return done(ctx, AsmErr::None, QString());  // 20261031 ZJH 本工步成功
}

}   // namespace quartz::assembly
