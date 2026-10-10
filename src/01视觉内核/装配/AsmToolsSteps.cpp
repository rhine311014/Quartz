// 20261010 ZJH Q1-9 主干的四个工步（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §4、§5.2–5.4）
#include "AsmToolsSteps.h"
#include "AlignIterate.h"     // align::isAlignPrecisionFinished：闭环精度判定（与对位库同一口径）
#include "AsmStepCore.h"      // captureRole / computeFromVars
#include "AsmTrunk.h"         // 类型名
#include "CheckItem.h"        // abi::kFieldOk
#include "Clock.h"            // foundation::nowUs：子步时刻
#include "ToolContext.h"      // abi::ToolContext
#include <QCoreApplication>   // QCoreApplication::translate
#include <QMetaType>
#include <cmath>              // std::fabs

namespace quartz::assembly {

namespace {

// 20261010 ZJH 一个标量输出字段
abi::FieldDesc field(const char* szName, const QString& strDisplay, int nType, const QString& strUnit = QString()) {
    abi::FieldDesc f;                    // 20261010 ZJH 新字段
    f.strName = QLatin1String(szName);   // 20261010 ZJH 字段名
    f.strDisplay = strDisplay;           // 20261010 ZJH 显示名
    f.nType = nType;                     // 20261010 ZJH 类型
    f.strUnit = strUnit;                 // 20261010 ZJH 单位
    return f;
}

// 20261010 ZJH 一个逐位置的列表字段（同一工步里轴名都是 position：同一下标是同一个位置）
abi::FieldDesc listField(const char* szName, const QString& strDisplay, int nElemType, const QString& strUnit = QString()) {
    abi::FieldDesc f = field(szName, strDisplay, QMetaType::QVariantList, strUnit);
    f.bMultiRow = true;                        // 20261010 ZJH 多行
    f.nElemType = nElemType;                   // 20261010 ZJH 元素类型
    f.strAxis = QStringLiteral("position");    // 20261010 ZJH 平行列表的轴名
    return f;
}

// 20261010 ZJH 整数参数
abi::ParamSpec intSpec(const char* szKey, const QString& strLabel, const QString& strGroup, int nDef, int nMin, int nMax, const QString& strSuffix,
                       const QString& strTip) {
    abi::ParamSpec s;
    s.strKey = QLatin1String(szKey);
    s.strLabel = strLabel;
    s.tier = abi::ParamTier::Field;
    s.strGroup = strGroup;
    s.type = abi::ParamType::Int;
    s.varDefault = nDef;
    s.varMin = nMin;
    s.varMax = nMax;
    s.strSuffix = strSuffix;
    s.strTip = strTip;
    return s;
}

// 20261010 ZJH 浮点参数
abi::ParamSpec dblSpec(const char* szKey, const QString& strLabel, const QString& strGroup, double dDef, double dMin, double dMax, int nDecimals,
                       const QString& strSuffix, const QString& strTip) {
    abi::ParamSpec s;
    s.strKey = QLatin1String(szKey);
    s.strLabel = strLabel;
    s.tier = abi::ParamTier::Field;
    s.strGroup = strGroup;
    s.type = abi::ParamType::Double;
    s.varDefault = dDef;
    s.varMin = dMin;
    s.varMax = dMax;
    s.nDecimals = nDecimals;
    s.strSuffix = strSuffix;
    s.strTip = strTip;
    return s;
}

// 20261010 ZJH 三元组写进结果表（x / y / d 三个键）
void putTriple(abi::ToolContext& ctx, const char* szX, const char* szY, const char* szD, double dX, double dY, double dD) {
    ctx.table().setScalar(ctx.strNode, QLatin1String(szX), {dX});
    ctx.table().setScalar(ctx.strNode, QLatin1String(szY), {dY});
    ctx.table().setScalar(ctx.strNode, QLatin1String(szD), {dD});
}

// 20261010 ZJH 位姿 → 简短文字（子步备注、原因里用；单位 mm / 度，4 位小数）
QString poseText(const align::Pose& p) {
    return QStringLiteral("(%1, %2, %3°)").arg(p.dX, 0, 'f', 4).arg(p.dY, 0, 'f', 4).arg(p.dDeg, 0, 'f', 4);   // i18n: skip（数字格式）
}

// 20261010 ZJH 拍照结果写进结果表（逐位置多行 + 拍照轴位）
void putCapture(abi::ToolContext& ctx, const AsmCaptureResult& r) {
    QVariantList lstPoint, lstPos, lstX, lstY, lstAngle, lstScore, lstFound;   // 20261010 ZJH 平行列表
    for (int i = 0; i < r.vecMarks.size(); ++i) {
        const AsmMark& m = r.vecMarks.at(i);
        lstPoint << r.vecPoints.value(i);
        lstPos << r.lstPositions.value(i);
        lstX << m.dX;
        lstY << m.dY;
        lstAngle << m.dAngle;
        lstScore << m.dScore;
        lstFound << m.bValid;
    }
    abi::ResultTable& t = ctx.table();
    t.setScalar(ctx.strNode, QStringLiteral("point"), lstPoint);
    t.setScalar(ctx.strNode, QStringLiteral("position"), lstPos);
    t.setScalar(ctx.strNode, QStringLiteral("x"), lstX);
    t.setScalar(ctx.strNode, QStringLiteral("y"), lstY);
    t.setScalar(ctx.strNode, QStringLiteral("angle"), lstAngle);
    t.setScalar(ctx.strNode, QStringLiteral("score"), lstScore);
    t.setScalar(ctx.strNode, QStringLiteral("found"), lstFound);
    putTriple(ctx, "axisX", "axisY", "axisD", r.axis.dX, r.axis.dY, r.axis.dD);
}

}   // namespace

// ============================ 共同底子 ============================

QString AsmStepTool::category() const { return QStringLiteral("装配"); }   // 20261010 ZJH 类别

void AsmStepTool::save(QJsonObject& o) const {
    const QVariantMap map = m_params.toMap();   // 20261010 ZJH 生效的参数
    for (auto it = map.cbegin(); it != map.cend(); ++it) o.insert(it.key(), QJsonValue::fromVariant(it.value()));
}

void AsmStepTool::load(const QJsonObject& o) {
    abi::ParamSet ps;   // 20261010 ZJH 读回的参数（校验在 applyParams）
    for (auto it = o.constBegin(); it != o.constEnd(); ++it) ps.set(it.key(), it.value().toVariant());
    QString strErr;
    applyParams(ps, &strErr);   // 20261010 ZJH 读坏的值由校验钳 / 拒，这里不另报
}

std::shared_ptr<AsmRuntime> AsmStepTool::runtimeOf(abi::ToolContext& ctx) const {
    std::shared_ptr<AsmRuntime> p = m_pDir ? m_pDir->runtime(ctx.pRun->strStation) : nullptr;   // 20261010 ZJH 按工位名取
    if (!p) {
        ctx.strError = QCoreApplication::translate("AsmToolsSteps", "装配工位「%1」没有运行时（没有经装配器装配）").arg(ctx.pRun->strStation);
        return nullptr;   // 20261010 ZJH 没经装配器装配
    }
    // 20261010 ZJH 评审 C1：只认装配工位运行器跑的这一轮（「节点开始」钩子在本线程登记过本轮本节点）；
    // 编辑区试跑 / 单跑 / 跑到这里 / 节点设置窗口都不挂钩子——不拍照、不下发、不写引擎变量，报配置错误
    if (!p->isProductionCall(ctx.pRun->nRunSeq, ctx.strNode)) {
        ctx.strError = QCoreApplication::translate("AsmToolsSteps", "装配工步只在装配工位的运行器里跑（编辑区试跑 / 单跑不执行）：用阶段板上的动作按钮");
        return nullptr;   // 20261010 ZJH 不是生产轮次
    }
    return p;   // 20261010 ZJH 本工位的服务
}

abi::ToolStatus AsmStepTool::fail(abi::ToolContext& ctx, AsmErr eErr, const QString& strWhy) {
    ctx.table().setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});              // 20261010 ZJH 不通过
    ctx.table().setScalar(ctx.strNode, QStringLiteral("err"), {static_cast<int>(eErr)});   // 20261010 ZJH 错误码
    ctx.strError = strWhy;                                                                   // 20261010 ZJH 原因
    return eErr == AsmErr::Aborted ? abi::ToolStatus::Aborted : abi::ToolStatus::Failed;     // 20261010 ZJH 中止让整轮协作收尾
}

abi::ToolStatus AsmStepTool::done(abi::ToolContext& ctx, AsmErr eErr, const QString& strWhy) {
    ctx.table().setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {eErr == AsmErr::None});   // 20261010 ZJH 判定
    ctx.table().setScalar(ctx.strNode, QStringLiteral("err"), {static_cast<int>(eErr)});       // 20261010 ZJH 错误码
    if (!strWhy.isEmpty()) ctx.strError = strWhy;                                               // 20261010 ZJH 说明
    return abi::ToolStatus::Ok;   // 20261010 ZJH 干成了（判不判 NG 看 ok）
}

const std::atomic_bool& AsmStepTool::stopFlag(const abi::ToolContext& ctx) {
    static const std::atomic_bool s_bNever{false};   // 20261010 ZJH 运行上下文没给停止旗时用它
    return (ctx.pRun && ctx.pRun->pStop) ? *ctx.pRun->pStop : s_bNever;
}

// ============================ 拍照定位 ============================

QString AsmCaptureTool::typeName() const { return QLatin1String(kTypeCapture); }
QString AsmCaptureTool::displayName() const { return QStringLiteral("拍照定位"); }

const QVector<abi::ParamSpec>& AsmCaptureTool::paramSpecs() const {
    static const QVector<abi::ParamSpec> s_vec = [] {
        abi::ParamSpec role;   // 20261010 ZJH 用途：结构参数（主干生成器写死），界面不显示
        role.strKey = QStringLiteral("role");
        role.strLabel = QStringLiteral("用途");
        role.tier = abi::ParamTier::Hidden;
        role.strGroup = QStringLiteral("拍照");
        role.type = abi::ParamType::Enum;
        role.varDefault = 0;
        role.lstEnumText = {QStringLiteral("目标"), QStringLiteral("对象")};
        role.lstEnumValue = {0, 1};
        return QVector<abi::ParamSpec>{
            role, intSpec("timeoutMs", QStringLiteral("等图超时"), QStringLiteral("拍照"), 3000, 100, 60000, QStringLiteral(" ms"),
                          QStringLiteral("全部位置一起拍，等最慢的那个；超过就判拍照失败"))};
    }();
    return s_vec;
}

QVector<abi::FieldDesc> AsmCaptureTool::outputFields() const {
    return {listField("point", QStringLiteral("点号"), QMetaType::Int), listField("position", QStringLiteral("位置"), QMetaType::QString),
            listField("x", QStringLiteral("x"), QMetaType::Double, QStringLiteral("px")), listField("y", QStringLiteral("y"), QMetaType::Double, QStringLiteral("px")),
            listField("angle", QStringLiteral("角度"), QMetaType::Double, QStringLiteral("°")), listField("score", QStringLiteral("分数"), QMetaType::Double),
            listField("found", QStringLiteral("找到"), QMetaType::Bool), field("axisX", QStringLiteral("拍照轴位 X"), QMetaType::Double, QStringLiteral("mm")),
            field("axisY", QStringLiteral("拍照轴位 Y"), QMetaType::Double, QStringLiteral("mm")), field("axisD", QStringLiteral("拍照轴位 D"), QMetaType::Double, QStringLiteral("°")),
            field(abi::kFieldOk, QStringLiteral("通过"), QMetaType::Bool), field("err", QStringLiteral("错误码"), QMetaType::Int)};
}

bool AsmCaptureTool::applyParams(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet checked = params;   // 20261010 ZJH 副本上校验（钳位、填缺省）
    if (!abi::ParamSet::validate(paramSpecs(), checked, pErr)) return false;
    m_params = checked;               // 20261010 ZJH 生效
    return true;
}

abi::ToolStatus AsmCaptureTool::run(abi::ToolContext& ctx) {
    const std::shared_ptr<AsmRuntime> pRt = runtimeOf(ctx);   // 20261010 ZJH 本工位的服务
    if (!pRt) return abi::ToolStatus::ConfigError;
    const AsmRole eRole = m_params.value(QStringLiteral("role")).toInt() == 1 ? AsmRole::Object : AsmRole::Target;   // 20261010 ZJH 用途
    AsmCaptureResult r;   // 20261010 ZJH 结果
    const bool bOk = captureRole(*pRt, eRole, m_params.value(QStringLiteral("timeoutMs")).toInt(), stopFlag(ctx), &r);
    putCapture(ctx, r);   // 20261010 ZJH 逐位置多行（失败也写：界面看得见是哪一个没找到）
    if (!bOk) return fail(ctx, r.eErr, r.strErr);
    return done(ctx, AsmErr::None, QString());
}

// ============================ 对位计算 ============================

QString AsmSolveTool::typeName() const { return QLatin1String(kTypeSolve); }
QString AsmSolveTool::displayName() const { return QStringLiteral("对位计算"); }

const QVector<abi::ParamSpec>& AsmSolveTool::paramSpecs() const {
    static const QVector<abi::ParamSpec> s_vec;   // 20261010 ZJH 没有参数：补偿偏置在引擎变量（随品种），超限在工位定义
    return s_vec;
}

QVector<abi::FieldDesc> AsmSolveTool::outputFields() const {
    return {field("dX", QStringLiteral("产品偏差 X"), QMetaType::Double, QStringLiteral("mm")), field("dY", QStringLiteral("产品偏差 Y"), QMetaType::Double, QStringLiteral("mm")),
            field("dD", QStringLiteral("产品偏差 D"), QMetaType::Double, QStringLiteral("°")), field("cX", QStringLiteral("平台偏差 X"), QMetaType::Double, QStringLiteral("mm")),
            field("cY", QStringLiteral("平台偏差 Y"), QMetaType::Double, QStringLiteral("mm")), field("cD", QStringLiteral("平台偏差 D"), QMetaType::Double, QStringLiteral("°")),
            field("moveX", QStringLiteral("运动量 X"), QMetaType::Double, QStringLiteral("mm")), field("moveY", QStringLiteral("运动量 Y"), QMetaType::Double, QStringLiteral("mm")),
            field("moveD", QStringLiteral("运动量 D"), QMetaType::Double, QStringLiteral("°")), field("axisX", QStringLiteral("目标轴位 X"), QMetaType::Double, QStringLiteral("mm")),
            field("axisY", QStringLiteral("目标轴位 Y"), QMetaType::Double, QStringLiteral("mm")), field("axisD", QStringLiteral("目标轴位 D"), QMetaType::Double, QStringLiteral("°")),
            field("overrun", QStringLiteral("超限"), QMetaType::Bool), field(abi::kFieldOk, QStringLiteral("通过"), QMetaType::Bool),
            field("err", QStringLiteral("错误码"), QMetaType::Int)};
}

bool AsmSolveTool::applyParams(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet checked = params;   // 20261010 ZJH 没有参数：校验只为一致
    if (!abi::ParamSet::validate(paramSpecs(), checked, pErr)) return false;
    m_params = checked;
    return true;
}

abi::ToolStatus AsmSolveTool::run(abi::ToolContext& ctx) {
    const std::shared_ptr<AsmRuntime> pRt = runtimeOf(ctx);   // 20261010 ZJH 本工位的服务
    if (!pRt) return abi::ToolStatus::ConfigError;
    AsmComputeOut out;   // 20261010 ZJH 结果
    QString strWhy;      // 20261010 ZJH 原因
    const AsmErr e = computeFromVars(*pRt, &out, &strWhy);
    if (e != AsmErr::None) return fail(ctx, e, strWhy);
    const align::AlignOutputs& o = out.out;   // 20261010 ZJH P / C / O / A
    putTriple(ctx, "dX", "dY", "dD", o.poseProduct.dX, o.poseProduct.dY, o.poseProduct.dDeg);
    putTriple(ctx, "cX", "cY", "cD", o.posePlatformDisplay.dX, o.posePlatformDisplay.dY, o.posePlatformDisplay.dDeg);
    putTriple(ctx, "moveX", "moveY", "moveD", o.posePlatformMotion.dX, o.posePlatformMotion.dY, o.posePlatformMotion.dDeg);
    putTriple(ctx, "axisX", "axisY", "axisD", o.axisAbsolute.dX, o.axisAbsolute.dY, o.axisAbsolute.dD);
    ctx.table().setScalar(ctx.strNode, QStringLiteral("overrun"), {out.bOverrun});
    // 20261010 ZJH 超限：算得出来，但不该下发——判 NG
    if (out.bOverrun) {
        return done(ctx, AsmErr::OverRun, QCoreApplication::translate("AsmToolsSteps", "平台偏差 %1 超出限位，不下发").arg(poseText(o.posePlatformDisplay)));
    }
    return done(ctx, AsmErr::None, QString());
}

// ============================ 闭环对位（复合节点） ============================

QString AsmClosedLoopTool::typeName() const { return QLatin1String(kTypeLoop); }
QString AsmClosedLoopTool::displayName() const { return QStringLiteral("闭环对位"); }

const QVector<abi::ParamSpec>& AsmClosedLoopTool::paramSpecs() const {
    static const QVector<abi::ParamSpec> s_vec = {
        intSpec("maxTimes", QStringLiteral("最多下发次数"), QStringLiteral("闭环"), 5, 1, 20, QString(),
                QStringLiteral("第一轮必动；之后每轮拍对象、算偏差，达标即收尾；下发到这个次数还没达标判没收敛")),
        dblSpec("precX", QStringLiteral("精度 X"), QStringLiteral("闭环"), 0.005, 0.0001, 1.0, 4, QStringLiteral(" mm"), QStringLiteral("产品偏差 X 的绝对值不超过它算达标")),
        dblSpec("precY", QStringLiteral("精度 Y"), QStringLiteral("闭环"), 0.005, 0.0001, 1.0, 4, QStringLiteral(" mm"), QStringLiteral("产品偏差 Y 的绝对值不超过它算达标")),
        dblSpec("precD", QStringLiteral("精度 D"), QStringLiteral("闭环"), 0.005, 0.0001, 1.0, 4, QStringLiteral(" °"), QStringLiteral("产品偏差角的绝对值不超过它算达标")),
        intSpec("captureTimeoutMs", QStringLiteral("拍照超时"), QStringLiteral("闭环"), 3000, 100, 60000, QStringLiteral(" ms"), QStringLiteral("每轮拍对象的等图超时")),
        intSpec("moveTimeoutMs", QStringLiteral("到位超时"), QStringLiteral("闭环"), 10000, 100, 120000, QStringLiteral(" ms"), QStringLiteral("每轮下发后等到位的超时")),
    };
    return s_vec;
}

QVector<abi::FieldDesc> AsmClosedLoopTool::outputFields() const {
    return {field("loops", QStringLiteral("下发次数"), QMetaType::Int), field("converged", QStringLiteral("收敛"), QMetaType::Bool),
            field("dX", QStringLiteral("最后偏差 X"), QMetaType::Double, QStringLiteral("mm")), field("dY", QStringLiteral("最后偏差 Y"), QMetaType::Double, QStringLiteral("mm")),
            field("dD", QStringLiteral("最后偏差 D"), QMetaType::Double, QStringLiteral("°")), field("axisX", QStringLiteral("目标轴位 X"), QMetaType::Double, QStringLiteral("mm")),
            field("axisY", QStringLiteral("目标轴位 Y"), QMetaType::Double, QStringLiteral("mm")), field("axisD", QStringLiteral("目标轴位 D"), QMetaType::Double, QStringLiteral("°")),
            field(abi::kFieldOk, QStringLiteral("通过"), QMetaType::Bool), field("err", QStringLiteral("错误码"), QMetaType::Int)};
}

bool AsmClosedLoopTool::applyParams(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet checked = params;   // 20261010 ZJH 副本上校验（钳位、填缺省）
    if (!abi::ParamSet::validate(paramSpecs(), checked, pErr)) return false;
    m_params = checked;
    return true;
}

abi::ToolStatus AsmClosedLoopTool::run(abi::ToolContext& ctx) {
    const std::shared_ptr<AsmRuntime> pRt = runtimeOf(ctx);   // 20261010 ZJH 本工位的服务
    if (!pRt) return abi::ToolStatus::ConfigError;
    IAsmMotion* pMotion = pRt->motion();                      // 20261010 ZJH 运动输出
    if (!pMotion) return fail(ctx, AsmErr::Config, QCoreApplication::translate("AsmToolsSteps", "装配工位没有运动输出，闭环对位动不了平台"));
    const int nMaxTimes = m_params.value(QStringLiteral("maxTimes")).toInt();               // 20261010 ZJH 最多下发次数
    align::AlignPrecision prec;                                                             // 20261010 ZJH 精度（判产品偏差）
    prec.dX = m_params.value(QStringLiteral("precX")).toDouble();
    prec.dY = m_params.value(QStringLiteral("precY")).toDouble();
    prec.dD = m_params.value(QStringLiteral("precD")).toDouble();
    prec.nMaxTimes = nMaxTimes;
    const int nCapMs = m_params.value(QStringLiteral("captureTimeoutMs")).toInt();          // 20261010 ZJH 拍照超时
    const int nMoveMs = m_params.value(QStringLiteral("moveTimeoutMs")).toInt();            // 20261010 ZJH 到位超时
    const std::atomic_bool& bStop = stopFlag(ctx);                                          // 20261010 ZJH 停止旗
    const quint64 nSeq = ctx.pRun->nRunSeq;                                                 // 20261010 ZJH 轮次号（子步挂到这一轮的追踪上）
    AsmComputeOut last;           // 20261010 ZJH 最后一次计算
    bool bHaveLast = false;       // 20261010 ZJH 算过
    int nMoves = 0;               // 20261010 ZJH 下发次数
    bool bConverged = false;      // 20261010 ZJH 收敛
    bool bFailed = false;         // 20261010 ZJH 干不成（区别于不合格）
    AsmErr eResult = AsmErr::None;   // 20261010 ZJH 结论
    QString strWhy;               // 20261010 ZJH 原因
    // 20261010 ZJH 记一个子步（开始为绝对时刻，运行时成条时换算成偏移）
    auto note = [&](int nRound, const QString& strStep, qint64 nT0, bool bOk, const QString& strNote) {
        pRt->noteSub(nSeq, ctx.strNode, AsmTraceSub{nRound, strStep, nT0, foundation::nowUs() - nT0, bOk, strNote});
    };
    for (int k = 0;; ++k) {
        const int nRound = k + 1;   // 20261010 ZJH 第几轮（从 1 起）
        if (bStop.load()) {
            bFailed = true;
            eResult = AsmErr::Aborted;
            strWhy = QCoreApplication::translate("AsmToolsSteps", "闭环对位被中止");
            break;
        }
        // 20261010 ZJH ① 拍对象
        qint64 nT0 = foundation::nowUs();
        AsmCaptureResult cap;
        const bool bCap = captureRole(*pRt, AsmRole::Object, nCapMs, bStop, &cap);
        note(nRound, QCoreApplication::translate("AsmToolsSteps", "拍对象"), nT0, bCap, cap.strErr);
        if (!bCap) {
            bFailed = true;
            eResult = cap.eErr;
            strWhy = cap.strErr;
            break;
        }
        // 20261010 ZJH ② 计算
        nT0 = foundation::nowUs();
        AsmComputeOut out;
        QString strCalc;
        const AsmErr eCalc = computeFromVars(*pRt, &out, &strCalc);
        note(nRound, QCoreApplication::translate("AsmToolsSteps", "计算"), nT0, eCalc == AsmErr::None,
             eCalc == AsmErr::None ? poseText(out.out.poseProduct) : strCalc);
        if (eCalc != AsmErr::None) {
            bFailed = true;
            eResult = eCalc;
            strWhy = strCalc;
            break;
        }
        last = out;
        bHaveLast = true;
        // 20261010 ZJH ③ 第一轮必动（BV 口径）；之后达标即收尾
        if (k >= 1 && align::isAlignPrecisionFinished(out.out.poseProduct, out.out.posePlatformDisplay, prec)) {
            bConverged = true;
            break;
        }
        // 20261010 ZJH ④ 次数用完：没收敛（不合格，不是干不成）
        if (k >= nMaxTimes) {
            eResult = AsmErr::NotConverged;
            strWhy = QCoreApplication::translate("AsmToolsSteps", "下发 %1 次仍没达标（偏差 %2）").arg(nMoves).arg(poseText(out.out.poseProduct));
            break;
        }
        // 20261010 ZJH ⑤ 超限：不下发
        if (out.bOverrun) {
            eResult = AsmErr::OverRun;
            strWhy = QCoreApplication::translate("AsmToolsSteps", "平台偏差 %1 超出限位，不下发").arg(poseText(out.out.posePlatformDisplay));
            break;
        }
        // 20261010 ZJH ⑥ 下发并等到位
        nT0 = foundation::nowUs();
        bool bTimeout = false;
        QString strMove;
        const bool bMoved = pMotion->moveAbsolute(out.out.axisAbsolute, nMoveMs, &bStop, &bTimeout, &strMove);
        note(nRound, QCoreApplication::translate("AsmToolsSteps", "下发并等到位"), nT0, bMoved, bMoved ? QString() : strMove);
        if (!bMoved) {
            bFailed = true;
            eResult = bStop.load() ? AsmErr::Aborted : (bTimeout ? AsmErr::MotionTimeout : AsmErr::Config);
            strWhy = strMove;
            break;
        }
        ++nMoves;
    }
    // 20261010 ZJH 输出（干不成时也写：界面看得见走了几次、最后偏差多少）
    ctx.table().setScalar(ctx.strNode, QStringLiteral("loops"), {nMoves});
    ctx.table().setScalar(ctx.strNode, QStringLiteral("converged"), {bConverged});
    if (bHaveLast) {
        const align::AlignOutputs& o = last.out;
        putTriple(ctx, "dX", "dY", "dD", o.poseProduct.dX, o.poseProduct.dY, o.poseProduct.dDeg);
        putTriple(ctx, "axisX", "axisY", "axisD", o.axisAbsolute.dX, o.axisAbsolute.dY, o.axisAbsolute.dD);
    }
    if (bFailed) return fail(ctx, eResult, strWhy);
    return done(ctx, eResult, strWhy);
}

// ============================ 复检 ============================

QString AsmRecheckTool::typeName() const { return QLatin1String(kTypeRecheck); }
QString AsmRecheckTool::displayName() const { return QStringLiteral("复检"); }

const QVector<abi::ParamSpec>& AsmRecheckTool::paramSpecs() const {
    static const QVector<abi::ParamSpec> s_vec = {
        dblSpec("tolX", QStringLiteral("容差 X"), QStringLiteral("复检"), 0.005, 0.0001, 5.0, 4, QStringLiteral(" mm"), QStringLiteral("残差 X 的绝对值不超过它算合格")),
        dblSpec("tolY", QStringLiteral("容差 Y"), QStringLiteral("复检"), 0.005, 0.0001, 5.0, 4, QStringLiteral(" mm"), QStringLiteral("残差 Y 的绝对值不超过它算合格")),
        dblSpec("tolD", QStringLiteral("容差 D"), QStringLiteral("复检"), 0.005, 0.0001, 5.0, 4, QStringLiteral(" °"), QStringLiteral("残差角的绝对值不超过它算合格")),
        intSpec("timeoutMs", QStringLiteral("拍照超时"), QStringLiteral("复检"), 3000, 100, 60000, QStringLiteral(" ms"), QStringLiteral("复检拍对象的等图超时")),
    };
    return s_vec;
}

QVector<abi::FieldDesc> AsmRecheckTool::outputFields() const {
    return {field("dX", QStringLiteral("残差 X"), QMetaType::Double, QStringLiteral("mm")), field("dY", QStringLiteral("残差 Y"), QMetaType::Double, QStringLiteral("mm")),
            field("dD", QStringLiteral("残差 D"), QMetaType::Double, QStringLiteral("°")), field(abi::kFieldOk, QStringLiteral("通过"), QMetaType::Bool),
            field("err", QStringLiteral("错误码"), QMetaType::Int)};
}

bool AsmRecheckTool::applyParams(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet checked = params;   // 20261010 ZJH 副本上校验
    if (!abi::ParamSet::validate(paramSpecs(), checked, pErr)) return false;
    m_params = checked;
    return true;
}

abi::ToolStatus AsmRecheckTool::run(abi::ToolContext& ctx) {
    const std::shared_ptr<AsmRuntime> pRt = runtimeOf(ctx);   // 20261010 ZJH 本工位的服务
    if (!pRt) return abi::ToolStatus::ConfigError;
    // 20261010 ZJH ① 拍对象
    AsmCaptureResult cap;
    if (!captureRole(*pRt, AsmRole::Object, m_params.value(QStringLiteral("timeoutMs")).toInt(), stopFlag(ctx), &cap)) return fail(ctx, cap.eErr, cap.strErr);
    // 20261010 ZJH ② 计算：产品偏差即残差（对象相对目标还差多少）
    AsmComputeOut out;
    QString strWhy;
    const AsmErr e = computeFromVars(*pRt, &out, &strWhy);
    if (e != AsmErr::None) return fail(ctx, e, strWhy);
    const align::Pose res = out.out.poseProduct;   // 20261010 ZJH 残差
    putTriple(ctx, "dX", "dY", "dD", res.dX, res.dY, res.dDeg);
    pRt->vars().update([&res](AsmVarsData& d) {
        d.bHasResidual = true;   // 20261010 ZJH 复检过
        d.poseResidual = res;    // 20261010 ZJH 残差（落盘在一轮结束时）
    });
    // 20261010 ZJH ③ 容差
    const bool bInTol = std::fabs(res.dX) <= m_params.value(QStringLiteral("tolX")).toDouble()
                        && std::fabs(res.dY) <= m_params.value(QStringLiteral("tolY")).toDouble()
                        && std::fabs(res.dDeg) <= m_params.value(QStringLiteral("tolD")).toDouble();
    if (!bInTol) return done(ctx, AsmErr::RecheckOutOfTol, QCoreApplication::translate("AsmToolsSteps", "残差 %1 超出容差").arg(poseText(res)));
    return done(ctx, AsmErr::None, QString());
}

}   // namespace quartz::assembly
