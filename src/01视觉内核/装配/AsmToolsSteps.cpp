// 20261010 ZJH Q1-9 主干的四个工步（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §4、§5.2–5.4）
#include "AsmToolsSteps.h"
#include "AsmReplay.h"        // 20261011 ZJH Q2a-T7 胶囊作用域
#include "AsmStepCore.h"      // captureRole / computeFromVars
#include "AsmToolHelpers.h"   // 20261011 ZJH Q2a-T3：共用的字段 / 参数造法
#include "AsmTrunk.h"         // 类型名
#include "CheckItem.h"        // abi::kFieldOk
#include "Clock.h"            // foundation::nowUs：子步时刻
#include "AsmEwma.h"          // 20261012 ZJH Q7：EWMA 偏置的更新
#include "ResultTable.h"      // 20261012 ZJH Q7：读这一轮闭环的结论
#include <QDateTime>          // 20261012 ZJH Q7：更新时刻
#include "ToolContext.h"      // abi::ToolContext
#include <QCoreApplication>   // QCoreApplication::translate
#include <QMetaType>
#include <cmath>              // std::fabs

namespace quartz::assembly {

using namespace toolhelp;   // 20261011 ZJH Q2a-T3：字段 / 参数 / 三元组的造法搬到 AsmToolHelpers.h（计算段工步共用）

namespace {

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
    // 20261013 ZJH Q10a-T3 节拍（毫秒；−1 = 没拿到帧 / 一帧都没拿到）
    QVariantList lstLatency;   // 20261013 ZJH 逐位置出帧时延
    for (qint64 n : r.vecLatencyUs) lstLatency << (n < 0 ? -1.0 : static_cast<double>(n) / 1000.0);
    t.setScalar(ctx.strNode, QStringLiteral("latencyMs"), lstLatency);
    t.setScalar(ctx.strNode, QStringLiteral("skewMs"), {r.nSkewUs < 0 ? -1.0 : static_cast<double>(r.nSkewUs) / 1000.0});
    t.setScalar(ctx.strNode, QStringLiteral("shotMs"), {static_cast<double>(r.nShotUs) / 1000.0});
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
        role.lstEnumText = {QStringLiteral("目标"), QStringLiteral("对象"), QStringLiteral("料")};   // 20261013 ZJH Q9c-T3 拾取段拍料（标定点不经这里拍）
        role.lstEnumValue = {0, 1, 3};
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
            // 20261013 ZJH Q10a-T3 节拍（运行期统计）
            listField("latencyMs", QStringLiteral("出帧时延"), QMetaType::Double, QStringLiteral("ms")),
            field("skewMs", QStringLiteral("拍照偏差"), QMetaType::Double, QStringLiteral("ms")), field("shotMs", QStringLiteral("整拍耗时"), QMetaType::Double, QStringLiteral("ms")),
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
    // 20261011 ZJH Q2a-T7 收尾时交胶囊（各位置结果与拍照轴位照结果表抄）；要拍照，不能离线重算
    AsmCapsuleScope capScope(*pRt, ctx, typeName(), m_params, outputFields(), QCoreApplication::translate("AsmToolsSteps", "要拍照"));
    // 20261010 ZJH 用途；20261013 ZJH Q9c-T3 加料（3）——原来「不是 1 就是目标」，料会被当目标拍、写进目标表
    const int nRole = m_params.value(QStringLiteral("role")).toInt();
    const AsmRole eRole = nRole == 1 ? AsmRole::Object : nRole == 3 ? AsmRole::Part : AsmRole::Target;
    AsmCaptureResult r;   // 20261010 ZJH 结果
    // 20261011 ZJH Q2a-T9 拍照阶段跟着用途；20261013 ZJH Q9c-T3 料 → 拾取（开来料预检门）
    const AsmShot eShot = eRole == AsmRole::Object ? AsmShot::Object : eRole == AsmRole::Part ? AsmShot::Pick : AsmShot::Target;
    const bool bOk = captureRole(*pRt, eRole, eShot, m_params.value(QStringLiteral("timeoutMs")).toInt(), stopFlag(ctx), &r);
    putCapture(ctx, r);   // 20261010 ZJH 逐位置多行（失败也写：界面看得见是哪一个没找到）
    // 20261013 ZJH Q10a-T3：逐位置记一条追踪子步——起点 = 相机被戳的时刻、时长 = 出帧时延；时间轴上一拍里各相机的散布一眼看得出（没戳的不记）
    if (ctx.pRun) {
        for (int i = 0; i < r.lstPositions.size(); ++i) {
            const qint64 nTrig = r.vecTrigUs.value(i);            // 20261013 ZJH 被戳的时刻
            const qint64 nLat = r.vecLatencyUs.value(i, -1);      // 20261013 ZJH 出帧时延
            if (nTrig <= 0) continue;
            pRt->noteSub(ctx.pRun->nRunSeq, ctx.strNode,
                         AsmTraceSub{0, r.lstPositions.at(i), nTrig, nLat < 0 ? 0 : nLat, nLat >= 0,
                                     nLat < 0 ? QCoreApplication::translate("AsmToolsSteps", "没出帧") : QString()});
        }
    }
    // 20261011 ZJH Q2a 评审 I4：卡槽判 NG 是「干成了、判不合格」（同超限、复检超差：状态 Ok + ok 假），不是失败
    if (!bOk) return r.eErr == AsmErr::SlotNg ? done(ctx, r.eErr, r.strErr) : fail(ctx, r.eErr, r.strErr);
    return done(ctx, AsmErr::None, QString());
}

// ============================ 闭环对位（复合节点） ============================

QString AsmClosedLoopTool::typeName() const { return QLatin1String(kTypeLoop); }
QString AsmClosedLoopTool::displayName() const { return QStringLiteral("闭环对位"); }

const QVector<abi::ParamSpec>& AsmClosedLoopTool::paramSpecs() const {
    static const QVector<abi::ParamSpec> s_vec = {
        intSpec("maxTimes", QStringLiteral("最多下发次数"), QStringLiteral("闭环"), 5, 1, 20, QString(),
                QStringLiteral("第一轮必动；之后每轮拍对象、算偏差，达标（精度在「超限与精度判定」）即收尾；下发到这个次数还没达标判没收敛")),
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
            // 20261011 ZJH Q4-T4 最后一次的实轴目标（UVW 的 X1 / X2 / Y …；XYθ 时就是 X / Y / D）——PLC「全流程」回复写它
            field("stageAxisCount", QStringLiteral("实轴根数"), QMetaType::Int), field("stageAxes", QStringLiteral("实轴名"), QMetaType::QString),
            field("stageAxis1", QStringLiteral("实轴 1 目标"), QMetaType::Double), field("stageAxis2", QStringLiteral("实轴 2 目标"), QMetaType::Double),
            field("stageAxis3", QStringLiteral("实轴 3 目标"), QMetaType::Double), field("stageAxis4", QStringLiteral("实轴 4 目标"), QMetaType::Double),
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
    // 20261011 ZJH Q2a-T7 收尾时交胶囊（次数、收敛、最后偏差与轴位；每轮摘要在工步追踪的子步里）；要动平台、拍照，不能重放
    AsmCapsuleScope capScope(*pRt, ctx, typeName(), m_params, outputFields(), QCoreApplication::translate("AsmToolsSteps", "要动平台、拍照"));
    IAsmMotion* pMotion = pRt->motion();                      // 20261010 ZJH 运动输出
    if (!pMotion) return fail(ctx, AsmErr::Config, QCoreApplication::translate("AsmToolsSteps", "装配工位没有运动输出，闭环对位动不了平台"));
    const int nMaxTimes = m_params.value(QStringLiteral("maxTimes")).toInt();               // 20261010 ZJH 最多下发次数
    // 20261011 ZJH Q2a-T3：精度、超限、补偿、求解方法都取自计算段节点的参数镜像（computeFromVars 里取），与「单独按计算」同一组
    const int nCapMs = m_params.value(QStringLiteral("captureTimeoutMs")).toInt();          // 20261010 ZJH 拍照超时
    const int nMoveMs = m_params.value(QStringLiteral("moveTimeoutMs")).toInt();            // 20261010 ZJH 到位超时
    const std::atomic_bool& bStop = stopFlag(ctx);                                          // 20261010 ZJH 停止旗
    const quint64 nSeq = ctx.pRun->nRunSeq;                                                 // 20261010 ZJH 轮次号（子步挂到这一轮的追踪上）
    const AssemblyDef def = pRt->def();                                                     // 20261011 ZJH Q4-T4 物理平台（实轴换算）
    AsmComputeOut last;           // 20261010 ZJH 最后一次计算
    bool bHaveLast = false;       // 20261010 ZJH 算过
    int nMoves = 0;               // 20261010 ZJH 下发次数
    bool bConverged = false;      // 20261010 ZJH 收敛
    align::Axis3 axisSent;        // 20261012 ZJH Q4 评审 B-11：最后一次下发的目标（收敛在允许转角边上时回复退回它）
    bool bSent = false;           // 20261012 ZJH 下发过没有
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
        const bool bCap = captureRole(*pRt, AsmRole::Object, AsmShot::Object, nCapMs, bStop, &cap);   // 20261011 ZJH Q2a-T9 闭环里每轮重拍也是「拍对象」
        note(nRound, QCoreApplication::translate("AsmToolsSteps", "拍对象"), nT0, bCap, cap.strErr);
        if (!bCap) {
            bFailed = cap.eErr != AsmErr::SlotNg;   // 20261011 ZJH Q2a 评审 I4：卡槽判 NG 是工件不合格（判 NG），不是干不成
            eResult = cap.eErr;
            strWhy = cap.strErr;
            break;
        }
        // 20261010 ZJH ② 计算
        nT0 = foundation::nowUs();
        AsmComputeOut out;
        AsmJudged judged;   // 20261011 ZJH 判定（精度内 / 超限）
        QString strCalc;
        const AsmErr eCalc = computeFromVars(*pRt, &out, &strCalc, &judged);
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
        if (k >= 1 && judged.bPrecOk) {   // 20261011 ZJH 精度内（判定节点的精度，同 isAlignPrecisionFinished 口径）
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
        // 20261011 ZJH Q4-T4 ⑤b 平台转不到（UVW 目标转角超出允许）：不下发，判 NG（同超限，裁定 Q4-R5）
        {
            AsmStageOut st;   // 20261011 ZJH 只为核逆解
            QString strStage;
            const AsmErr eSt = asmStageOut(def.stage, out.out.axisAbsolute, out.out.axisAbsolute, &st, &strStage);
            if (eSt != AsmErr::None) {
                eResult = eSt;                          // 20261012 ZJH Q4 评审 A-5：照 asmStageOut 的码（转不到 = 超限判 NG；算不成 = 干不成）
                bFailed = eSt != AsmErr::OverRun;
                strWhy = strStage;
                break;
            }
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
        axisSent = out.out.axisAbsolute;   // 20261012 ZJH Q4 评审 B-11：记下这次下发的目标
        bSent = true;
    }
    // 20261012 ZJH Q7 评审 A-I1：收敛了 = 一次瞄准（平台停在「理想 − B」）：开着 EWMA 时记下令牌，贴合之后的复检用一次
    if (bConverged && bHaveLast) noteEwmaAim(*pRt, last.poseBiasUsed);
    // 20261026 ZJH P2-g2：下发过 / 收敛了 = 对过位——对象作废（开了 objectOnce）、没有复检段时「每次拍」的目标作废
    if (bSent || bConverged) asmSpendMarks(*pRt, true, false);
    // 20261010 ZJH 输出（干不成时也写：界面看得见走了几次、最后偏差多少）
    ctx.table().setScalar(ctx.strNode, QStringLiteral("loops"), {nMoves});
    ctx.table().setScalar(ctx.strNode, QStringLiteral("converged"), {bConverged});
    if (bHaveLast) {
        const align::AlignOutputs& o = last.out;
        putTriple(ctx, "dX", "dY", "dD", o.poseProduct.dX, o.poseProduct.dY, o.poseProduct.dDeg);
        // 20261011 ZJH Q4-T4 最后一次的实轴目标（转不到时不写：没有可下发的实轴）。20261012 ZJH Q4 评审 B-11：收敛在允许转角边上时
        // 退回最后一次下发的目标（虚拟与实轴成对）
        const AsmLoopReplyAxes rep = asmLoopReplyAxes(def.stage, o.axisAbsolute, bConverged, bSent, axisSent);
        putTriple(ctx, "axisX", "axisY", "axisD", rep.axis.dX, rep.axis.dY, rep.axis.dD);
        if (rep.bHasStage) asmPutFields(ctx, asmStageFields(rep.stage, false));
    }
    if (bFailed) return fail(ctx, eResult, strWhy);
    return done(ctx, eResult, strWhy);
}

// ============================ 复检 ============================

namespace {

// 20261012 ZJH Q7：复检这一件进不进 EWMA 滤波、更新 B、写输出与追踪子步。没开时一个字都不写进引擎变量
//（关着的工位引擎变量文件逐字节不变，裁定 Q7-R4），输出的 B 是零（关着不扣，Q7 评审 A-M1）、「没进」。
// 20261012 ZJH Q7 评审 A-I1：只有「贴合之后、对应着一次成功瞄准」的复检进——单独的复检动作（或开了「全流程的复检也学」的全流程），
// 且瞄准令牌还在；量了（进没进）就用掉令牌，同一件再复检不重复进（否则 λ 翻倍、全流程 + 单独复检收敛到 d / 2）
void noteEwma(AsmRuntime& rt, abi::ToolContext& ctx, const align::Pose& poseProductRaw) {
    const qint64 nT0 = foundation::nowUs();          // 20261012 ZJH 子步开始
    const AsmVarsData v = rt.vars().snapshot();       // 20261012 ZJH 当前品种的引擎变量
    AsmPipelineSettings set;                          // 20261012 ZJH 计算段设置（含 EWMA 那一组）
    QString strWhy;
    const bool bSettings = pipelineSettingsOf(rt, v, &set, &strWhy) == AsmErr::None;   // 20261012 ZJH 读不出设置当没开（计算那一步已经报过）
    bool bUsed = false;                               // 20261012 ZJH 这一件进了滤波
    align::Pose poseBias;                             // 20261012 ZJH 输出的 B：关着是零（不扣，Q7 评审 A-M1）；开着是更新后的
    if (bSettings && set.ewma.bOn) {
        const align::Pose poseE = asmEwmaEOfRaw(poseProductRaw);   // 20261012 ZJH E = 实际 − 理想
        const bool bFull = rt.actionOf(ctx.pRun->nRunSeq) == AsmAction::Full;   // 20261012 ZJH 全流程里的复检（紧跟着闭环）
        // 20261012 ZJH 这一轮跑了闭环、闭环没成：放的不是瞄准点
        const QVariantList lstLoopOk = ctx.table().scalar(abi::ResultTable::keyOf(trunk::kLoop, QLatin1String(abi::kFieldOk)));
        const bool bLoopFailed = !lstLoopOk.isEmpty() && !lstLoopOk.first().toBool();   // 20261012 ZJH 闭环跑了且没成
        const QString strKey = rt.calibFingerprint();                // 20261012 ZJH B 跟着这份标定（锁外取：不在引擎变量的锁里碰标定库）
        const qint64 nNowMs = QDateTime::currentMSecsSinceEpoch();   // 20261012 ZJH 更新时刻
        AsmEwmaStep step;                                            // 20261012 ZJH 这一次的结论
        align::Pose poseBefore;                                      // 20261012 ZJH 更新前的 B（子步备注）
        // 20261012 ZJH 读改写在引擎变量的同一把锁里：界面线程这时点了「清零」，令牌跟着没了，这一件不会把旧 B 写回来
        rt.vars().update([&](AsmVarsData& d) {
            poseBefore = d.ewma.poseBias;   // 20261012 ZJH 缺省：存着的 B
            QString strSkip;                 // 20261012 ZJH 不进的原因（空 = 进）
            if (bFull && !set.ewma.bFullRecheck) {
                strSkip = QCoreApplication::translate(
                    "AsmToolsSteps", "全流程里的复检紧跟着闭环（贴合之前），量的是闭环停点，不进 EWMA 滤波；贴合之后单独发「复检」才学");
            } else if (bLoopFailed) {
                strSkip = QCoreApplication::translate("AsmToolsSteps", "这一轮闭环没成，这一件不进 EWMA 滤波");
            } else if (!d.ewma.bAimValid) {
                strSkip = QCoreApplication::translate(
                    "AsmToolsSteps", "没有对应的对位（最近一次计算 / 全流程没成、这一件已经复检过，或清零、重新标定之后），这一件不进 EWMA 滤波");
            }
            if (!strSkip.isEmpty()) {
                step = asmEwmaUpdate(d.ewma, poseE, AsmEwmaSettings(), 0);   // 20261012 ZJH 借「没开」那条路只记最近一次 E（令牌不动）
                step.strWhy = strSkip;                                       // 20261012 ZJH 原因
            } else {
                AsmEwmaState base = d.ewma;                 // 20261012 ZJH 从这一件瞄准时扣的 B 起学（限幅改小后扣的是截过的 B，A-I2）
                base.poseBias = d.ewma.poseAimBias;
                poseBefore = base.poseBias;                 // 20261012 ZJH 子步备注的「前」= 这一件扣的 B
                step = asmEwmaUpdate(base, poseE, set.ewma, nNowMs);
                step.state.bAimValid = false;               // 20261012 ZJH 用掉令牌（同一件再复检不重复进）
                step.state.poseAimBias = align::Pose();     // 20261012 ZJH 那一次扣的 B 也清掉
                if (step.bUsed) step.state.strCalibKey = strKey;   // 20261012 ZJH 读入品种时比它判失效（Q7 评审 A-I3）
            }
            d.ewma = step.state;                                // 20261012 ZJH 落盘在一轮结束时
        });
        bUsed = step.bUsed;
        poseBias = step.state.poseBias;
        // 20261012 ZJH 追踪子步：进了写 E 与 B 的前后（截了也说），没进写原因
        QString strNote = step.bUsed ? QCoreApplication::translate("AsmToolsSteps", "E = %1，B %2 → %3").arg(poseText(poseE), poseText(poseBefore), poseText(poseBias))
                                     : step.strWhy;
        if (step.bUsed && !step.strWhy.isEmpty()) strNote += QCoreApplication::translate("AsmToolsSteps", "；") + step.strWhy;
        rt.noteSub(ctx.pRun->nRunSeq, ctx.strNode,
                   AsmTraceSub{1, QCoreApplication::translate("AsmToolsSteps", "EWMA 偏置"), nT0, foundation::nowUs() - nT0, step.bUsed, strNote});
    }
    putTriple(ctx, "biasX", "biasY", "biasD", poseBias.dX, poseBias.dY, poseBias.dDeg);   // 20261012 ZJH 更新后的 B
    ctx.table().setScalar(ctx.strNode, QStringLiteral("ewma"), {bUsed});                 // 20261012 ZJH 进没进
}

}   // namespace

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
            field("err", QStringLiteral("错误码"), QMetaType::Int),
            // 20261012 ZJH Q7：EWMA 偏置（更新后的 B，实际 − 理想的口径）与这一件进没进滤波
            // 20261012 ZJH Q7 评审 B-M10：与补偿工步的「扣掉的 B」分开叫；关着时是零
            field("biasX", QStringLiteral("更新后的 EWMA 偏置 X"), QMetaType::Double, QStringLiteral("mm")),
            field("biasY", QStringLiteral("更新后的 EWMA 偏置 Y"), QMetaType::Double, QStringLiteral("mm")),
            field("biasD", QStringLiteral("更新后的 EWMA 偏置 D"), QMetaType::Double, QStringLiteral("°")), field("ewma", QStringLiteral("进了 EWMA"), QMetaType::Bool)};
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
    // 20261011 ZJH Q2a-T7 收尾时交胶囊（残差与判定）；要拍照，不能重放
    AsmCapsuleScope capScope(*pRt, ctx, typeName(), m_params, outputFields(), QCoreApplication::translate("AsmToolsSteps", "要拍照"));
    // 20261010 ZJH ① 拍对象
    AsmCaptureResult cap;
    // 20261011 ZJH Q2a-T9 复检这一拍的阶段是「复检」：贴后质检的卡槽只在这里跑；20261011 ZJH 评审 I4：卡槽判 NG 回判 NG（不是失败）
    if (!captureRole(*pRt, AsmRole::Object, AsmShot::Recheck, m_params.value(QStringLiteral("timeoutMs")).toInt(), stopFlag(ctx), &cap)) {
        return cap.eErr == AsmErr::SlotNg ? done(ctx, cap.eErr, cap.strErr) : fail(ctx, cap.eErr, cap.strErr);
    }
    // 20261010 ZJH ② 计算：产品偏差即残差（对象相对目标还差多少）。
    // 20261012 ZJH Q7：在「理想」位置上算——剔掉 EWMA 偏置（只剔 B，其余补偿照加；裁定 Q7-R1）：E 才是真偏差、B 才收敛到 d
    AsmComputeOut out;
    QString strWhy;
    const AsmErr e = computeFromVars(*pRt, &out, &strWhy, nullptr, false);
    if (e != AsmErr::None) return fail(ctx, e, strWhy);
    const align::Pose res = out.out.poseProduct;   // 20261010 ZJH 残差
    putTriple(ctx, "dX", "dY", "dD", res.dX, res.dY, res.dDeg);
    pRt->vars().update([&res](AsmVarsData& d) {
        d.bHasResidual = true;   // 20261010 ZJH 复检过
        d.poseResidual = res;    // 20261010 ZJH 残差（落盘在一轮结束时）
    });
    asmSpendMarks(*pRt, false, true);   // 20261026 ZJH P2-g2：这一件做完——「每次拍」的目标作废
    // 20261010 ZJH ③ 容差
    const bool bInTol = std::fabs(res.dX) <= m_params.value(QStringLiteral("tolX")).toDouble()
                        && std::fabs(res.dY) <= m_params.value(QStringLiteral("tolY")).toDouble()
                        && std::fabs(res.dDeg) <= m_params.value(QStringLiteral("tolD")).toDouble();
    // 20261012 ZJH Q7 ④ EWMA：判完容差之后更新偏置（超出容差但在合理范围内的照进，裁定 Q7-R3）
    noteEwma(*pRt, ctx, out.poseProductRaw);
    if (!bInTol) return done(ctx, AsmErr::RecheckOutOfTol, QCoreApplication::translate("AsmToolsSteps", "残差 %1 超出容差").arg(poseText(res)));
    return done(ctx, AsmErr::None, QString());
}

}   // namespace quartz::assembly
