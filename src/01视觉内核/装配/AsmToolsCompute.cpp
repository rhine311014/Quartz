// 20261011 ZJH Q2a-T3 计算段五个工步（设计 docs/superpowers/specs/2026-10-11-quartz-q2a-align-node-library-design.md §3.3）
#include "AsmToolsCompute.h"
#include "AsmReplay.h"        // 20261011 ZJH Q2a-T7 字段函数与胶囊作用域（在线、胶囊、重放同一套字段）
#include "AsmStepCore.h"      // pipelineSettingsOf / computeInputOf / noteComputeOutput
#include "AsmToolHelpers.h"   // 字段 / 参数造法、三元组、位姿文字
#include "AsmTrunk.h"         // 类型名
#include "CheckItem.h"        // abi::kFieldOk
#include "ToolContext.h"      // abi::ToolContext
#include <QCoreApplication>   // QCoreApplication::translate

namespace quartz::assembly {

using namespace toolhelp;

namespace {

// 20261011 ZJH 校验参数并生效（五个工步同一个写法）
bool applyChecked(const QVector<abi::ParamSpec>& vecSpecs, const abi::ParamSet& params, abi::ParamSet* pOut, QString* pErr) {
    abi::ParamSet checked = params;   // 20261011 ZJH 副本上校验（钳位、填缺省）
    if (!abi::ParamSet::validate(vecSpecs, checked, pErr)) return false;
    *pOut = checked;                  // 20261011 ZJH 生效（只用于校验与存盘；取值走运行时镜像）
    return true;
}

// 20261011 ZJH 两个公共结尾字段
QVector<abi::FieldDesc> withOkErr(QVector<abi::FieldDesc> vec) {
    vec << field(abi::kFieldOk, QStringLiteral("通过"), QMetaType::Bool) << field("err", QStringLiteral("错误码"), QMetaType::Int);
    return vec;
}

// 20261011 ZJH 上游没算成：报计算失败并点名上游工步（中枢按执行顺序取第一个 NG，报出来的是上游自己的原因）
QString upstreamMissing(const QString& strUpstream) {
    return QCoreApplication::translate("AsmToolsCompute", "上游「%1」没算成，这一步算不了").arg(strUpstream);
}

// 20261011 ZJH 取计算段参数（镜像）；失败时写原因
bool settingsOf(AsmRuntime& rt, AsmPipelineSettings* pOut, QString* pWhy) {
    return pipelineSettingsOf(rt, rt.vars().snapshot(), pOut, pWhy) == AsmErr::None;
}

}   // namespace

// ============================ 像素转世界 ============================

QString AsmPixelToWorldTool::typeName() const { return QLatin1String(kTypePixelToWorld); }
QString AsmPixelToWorldTool::displayName() const { return QStringLiteral("像素→世界"); }

const QVector<abi::ParamSpec>& AsmPixelToWorldTool::paramSpecs() const {
    static const QVector<abi::ParamSpec> s_vec;   // 20261011 ZJH 没有参数：标定按相机 × 用途取，平台在工位定义
    return s_vec;
}

QVector<abi::FieldDesc> AsmPixelToWorldTool::outputFields() const {
    const QString strAxis = QStringLiteral("point");   // 20261011 ZJH 逐点的平行列表
    return withOkErr({listField("point", QStringLiteral("点号"), QMetaType::Int, QString(), strAxis),
                      listField("objX", QStringLiteral("对象 X"), QMetaType::Double, QStringLiteral("mm"), strAxis),
                      listField("objY", QStringLiteral("对象 Y"), QMetaType::Double, QStringLiteral("mm"), strAxis),
                      listField("objD", QStringLiteral("对象角"), QMetaType::Double, QStringLiteral("°"), strAxis),
                      listField("tarX", QStringLiteral("目标 X"), QMetaType::Double, QStringLiteral("mm"), strAxis),
                      listField("tarY", QStringLiteral("目标 Y"), QMetaType::Double, QStringLiteral("mm"), strAxis),
                      listField("tarD", QStringLiteral("目标角"), QMetaType::Double, QStringLiteral("°"), strAxis),
                      field("a0X", QStringLiteral("基准轴位 X"), QMetaType::Double, QStringLiteral("mm")),
                      field("a0Y", QStringLiteral("基准轴位 Y"), QMetaType::Double, QStringLiteral("mm")),
                      field("a0D", QStringLiteral("基准轴位 D"), QMetaType::Double, QStringLiteral("°"))});
}

bool AsmPixelToWorldTool::applyParams(const abi::ParamSet& params, QString* pErr) { return applyChecked(paramSpecs(), params, &m_params, pErr); }

abi::ToolStatus AsmPixelToWorldTool::run(abi::ToolContext& ctx) {
    const std::shared_ptr<AsmRuntime> pRt = runtimeOf(ctx);   // 20261011 ZJH 本工位的服务（只认生产轮次）
    if (!pRt) return abi::ToolStatus::ConfigError;
    AsmCapsuleScope capScope(*pRt, ctx, typeName(), m_params, outputFields());   // 20261011 ZJH Q2a-T7 收尾时交胶囊（各出口都交）
    AsmComputeIn in;   // 20261011 ZJH 引擎变量里的 Mark + 标定
    QString strWhy;
    AsmErr e = computeInputOf(*pRt, pRt->vars().snapshot(), &in, &strWhy);
    if (e != AsmErr::None) return fail(ctx, e, strWhy);
    capScope.setInputs(asmComputeInFields(in));   // 20261011 ZJH 给人看的输入：逐点像素、角度、拍照轴位
    AsmWorldPoints w;   // 20261011 ZJH 世界点
    e = asmPixelToWorld(in, &w, &strWhy);
    if (e != AsmErr::None) return fail(ctx, e, strWhy);
    asmPutFields(ctx, asmWorldFields(w));   // 20261011 ZJH 输出（与胶囊、重放同一套字段）
    capScope.setReplay(AsmRound(), &in);         // 20261011 ZJH 重放从 Mark 与标定起算
    pRt->updateRound(ctx.pRun->nRunSeq, [&w](AsmRound& r) {
        r = AsmRound();   // 20261011 ZJH 本轮从头算：清掉同轮次号的残留
        r.bWorld = true;
        r.world = w;
    });
    return done(ctx, AsmErr::None, QString());
}

// ============================ 补偿 ============================

QString AsmCompensateTool::typeName() const { return QLatin1String(kTypeCompensate); }
QString AsmCompensateTool::displayName() const { return QStringLiteral("补偿"); }

const QVector<abi::ParamSpec>& AsmCompensateTool::paramSpecs() const {
    static const QVector<abi::ParamSpec> s_vec = [] {
        const QString strG = QStringLiteral("补偿");   // 20261011 ZJH 分组
        const QString strE = QStringLiteral("EWMA 偏置");   // 20261012 ZJH Q7 分组
        return QVector<abi::ParamSpec>{
            intSpec("group", QStringLiteral("补偿组"), strG, 0, 0, 24, QString(),
                    QStringLiteral("用引擎变量补偿表里的第几组（0–24）；补偿量本身随品种存，在检查器里改")),
            enumSpec("coord", QStringLiteral("坐标系"), strG, 0,
                     {QStringLiteral("Mark 坐标系"), QStringLiteral("平台坐标系"), QStringLiteral("混合"), QStringLiteral("对角"), QStringLiteral("对角 2")},
                     QStringLiteral("Mark：绕产品中心转、沿产品角平移；平台：绕旋转中心转、直接平移；混合：转同 Mark、平移同平台；对角只收 2 个点")),
            boolSpec("targetComp", QStringLiteral("目标补偿"), strG, false, QStringLiteral("开着时求解前把目标整体平移引擎变量里的目标补偿量（对象最后落在目标 + 补偿量）")),
            boolSpec("revX", QStringLiteral("X 取反"), strG, false, QStringLiteral("补偿量 X 取反（先取反、后对调，同 BV）"), abi::ParamTier::Expert),
            boolSpec("revY", QStringLiteral("Y 取反"), strG, false, QStringLiteral("补偿量 Y 取反"), abi::ParamTier::Expert),
            boolSpec("revD", QStringLiteral("D 取反"), strG, false, QStringLiteral("补偿量角度取反"), abi::ParamTier::Expert),
            boolSpec("swapXY", QStringLiteral("XY 对调"), strG, false, QStringLiteral("补偿量 X、Y 对调"), abi::ParamTier::Expert),
            boolSpec("eightOn", QStringLiteral("八字补偿"), strG, false, QStringLiteral("只收 2 个点：按两侧 Mark 距离差沿产品角平移（BV 八字）"), abi::ParamTier::Expert),
            enumSpec("eightMode", QStringLiteral("八字方向"), strG, 0, {QStringLiteral("顺八字"), QStringLiteral("逆八字")}, QStringLiteral("BV 八字模式"),
                     abi::ParamTier::Expert),
            dblSpec("eightDeg", QStringLiteral("八字角"), strG, 0.0, 0.0, 89.0, 3, QStringLiteral(" °"), QStringLiteral("0 = 不补"), abi::ParamTier::Expert),
            enumSpec("posMode", QStringLiteral("对角模式"), strG, 0, {QStringLiteral("(−L/2,−W/2)→(L/2,W/2)"), QStringLiteral("(L/2,−W/2)→(−L/2,W/2)")},
                     QStringLiteral("对角补偿的对角线取法"), abi::ParamTier::Expert),
            dblSpec("objL", QStringLiteral("对象长"), strG, 0.0, 0.0, 10000.0, 3, QStringLiteral(" mm"), QStringLiteral("对角补偿用"), abi::ParamTier::Expert),
            dblSpec("objW", QStringLiteral("对象宽"), strG, 0.0, 0.0, 10000.0, 3, QStringLiteral(" mm"), QStringLiteral("对角补偿用"), abi::ParamTier::Expert),
            dblSpec("tarL", QStringLiteral("目标长"), strG, 0.0, 0.0, 10000.0, 3, QStringLiteral(" mm"), QStringLiteral("对角补偿用"), abi::ParamTier::Expert),
            dblSpec("tarW", QStringLiteral("目标宽"), strG, 0.0, 0.0, 10000.0, 3, QStringLiteral(" mm"), QStringLiteral("对角补偿用"), abi::ParamTier::Expert),
            dblSpec("marginX", QStringLiteral("X 边距"), strG, 0.0, 0.0, 10000.0, 3, QStringLiteral(" mm"), QStringLiteral("对角补偿叠尺寸差时用"), abi::ParamTier::Expert),
            dblSpec("marginY", QStringLiteral("Y 边距"), strG, 0.0, 0.0, 10000.0, 3, QStringLiteral(" mm"), QStringLiteral("对角补偿叠尺寸差时用"), abi::ParamTier::Expert),
            boolSpec("sizeXY", QStringLiteral("叠尺寸差"), strG, false, QStringLiteral("对角补偿叠加尺寸差平移"), abi::ParamTier::Expert),
            // 20261012 ZJH Q7 EWMA 偏置（设计 docs/superpowers/specs/2026-10-12-quartz-q7-recheck-ewma-design.md）：复检学到的系统偏差 B 在求解前从目标上扣掉；缺省关
            boolSpec("ewmaOn", QStringLiteral("EWMA 偏置"), strE, false,
                     QStringLiteral("开着时：每件复检的残差（实际 − 理想）按 B ← B + λ·E 学系统偏差，求解前目标整体扣掉 B；B 随品种存，在检查器里看与清零")),
            dblSpec("ewmaLambda", QStringLiteral("λ"), strE, 0.2, 0.01, 1.0, 2, QString(), QStringLiteral("每件学多少（推荐 0.15–0.25；越大越快、越抖）")),
            dblSpec("ewmaRangeMm", QStringLiteral("合理范围 XY"), strE, 0.5, 0.001, 10.0, 3, QStringLiteral(" mm"),
                    QStringLiteral("复检残差 X / Y 超过它这一件不进滤波（没放好 / 认错了，不是系统偏差）"), abi::ParamTier::Expert),
            dblSpec("ewmaRangeDeg", QStringLiteral("合理范围 D"), strE, 0.5, 0.001, 10.0, 3, QStringLiteral(" °"), QStringLiteral("复检残差角度超过它这一件不进滤波"),
                    abi::ParamTier::Expert),
            dblSpec("ewmaStepMm", QStringLiteral("单次限幅 XY"), strE, 0.02, 0.0001, 1.0, 4, QStringLiteral(" mm"), QStringLiteral("B 一次最多变多少"),
                    abi::ParamTier::Expert),
            dblSpec("ewmaStepDeg", QStringLiteral("单次限幅 D"), strE, 0.02, 0.0001, 1.0, 4, QStringLiteral(" °"), QStringLiteral("B 的角度一次最多变多少"),
                    abi::ParamTier::Expert),
            dblSpec("ewmaMaxMm", QStringLiteral("总量限幅 XY"), strE, 0.1, 0.001, 5.0, 3, QStringLiteral(" mm"), QStringLiteral("|B| 的 X / Y 最多多少"), abi::ParamTier::Expert),
            dblSpec("ewmaMaxDeg", QStringLiteral("总量限幅 D"), strE, 0.1, 0.001, 5.0, 3, QStringLiteral(" °"), QStringLiteral("|B| 的角度最多多少"), abi::ParamTier::Expert),
            // 20261012 ZJH Q7 评审 A-I1：全流程里的复检紧跟着闭环（贴合之前），量的是闭环停点——缺省不进滤波
            boolSpec("ewmaFullRecheck", QStringLiteral("全流程的复检也学"), strE, false,
                     QStringLiteral("缺省关：全流程里的复检紧跟着闭环、在贴合之前，量的是闭环停点，不进滤波；贴合之后单独发「复检」才学。只有全流程里已经贴合的机型才开"),
                     abi::ParamTier::Expert)};
    }();
    return s_vec;
}

QVector<abi::FieldDesc> AsmCompensateTool::outputFields() const {
    const QString strAxis = QStringLiteral("point");
    return withOkErr({listField("point", QStringLiteral("点号"), QMetaType::Int, QString(), strAxis),
                      listField("objX", QStringLiteral("补偿后对象 X"), QMetaType::Double, QStringLiteral("mm"), strAxis),
                      listField("objY", QStringLiteral("补偿后对象 Y"), QMetaType::Double, QStringLiteral("mm"), strAxis),
                      listField("objD", QStringLiteral("补偿后对象角"), QMetaType::Double, QStringLiteral("°"), strAxis),
                      field("offX", QStringLiteral("补偿量 X"), QMetaType::Double, QStringLiteral("mm")),
                      field("offY", QStringLiteral("补偿量 Y"), QMetaType::Double, QStringLiteral("mm")),
                      field("offD", QStringLiteral("补偿量 D"), QMetaType::Double, QStringLiteral("°")),
                      // 20261012 ZJH Q7：这一次扣掉的 B（Q7 评审 B-M10：与复检输出的「更新后的 B」分开叫）
                      field("biasX", QStringLiteral("扣掉的 EWMA 偏置 X"), QMetaType::Double, QStringLiteral("mm")),
                      field("biasY", QStringLiteral("扣掉的 EWMA 偏置 Y"), QMetaType::Double, QStringLiteral("mm")),
                      field("biasD", QStringLiteral("扣掉的 EWMA 偏置 D"), QMetaType::Double, QStringLiteral("°")),
                      field("group", QStringLiteral("补偿组"), QMetaType::Int)});
}

bool AsmCompensateTool::applyParams(const abi::ParamSet& params, QString* pErr) { return applyChecked(paramSpecs(), params, &m_params, pErr); }

abi::ToolStatus AsmCompensateTool::run(abi::ToolContext& ctx) {
    const std::shared_ptr<AsmRuntime> pRt = runtimeOf(ctx);   // 20261011 ZJH 本工位的服务
    if (!pRt) return abi::ToolStatus::ConfigError;
    AsmCapsuleScope capScope(*pRt, ctx, typeName(), m_params, outputFields());   // 20261011 ZJH Q2a-T7 收尾时交胶囊
    const AsmRound r = pRt->round(ctx.pRun->nRunSeq);         // 20261011 ZJH 本轮上下文
    if (!r.bWorld) return fail(ctx, AsmErr::ComputeFailed, upstreamMissing(trunk::kPixelToWorld));
    capScope.setInputs(asmWorldFields(r.world));   // 20261011 ZJH 输入：补偿前的世界点
    AsmPipelineSettings set;   // 20261011 ZJH 参数（镜像）
    QString strWhy;
    if (!settingsOf(*pRt, &set, &strWhy)) return fail(ctx, AsmErr::Config, strWhy);
    AsmCompensated c;   // 20261011 ZJH 补偿后的点
    const AsmErr e = asmCompensate(r.world, set.comp, &c, &strWhy);
    if (e != AsmErr::None) return fail(ctx, e, strWhy);
    asmPutFields(ctx, asmCompFields(r.world, c, set.nGroup));   // 20261011 ZJH 输出
    capScope.setReplay(r);                                            // 20261011 ZJH 重放从世界点起算
    pRt->updateRound(ctx.pRun->nRunSeq, [&c](AsmRound& rr) {
        rr.bComp = true;
        rr.comp = c;
    });
    return done(ctx, AsmErr::None, QString());
}

// ============================ 对位求解 ============================

QString AsmAlignSolveTool::typeName() const { return QLatin1String(kTypeAlignSolve); }
QString AsmAlignSolveTool::displayName() const { return QStringLiteral("对位求解"); }

const QVector<abi::ParamSpec>& AsmAlignSolveTool::paramSpecs() const {
    static const QVector<abi::ParamSpec> s_vec = {
        enumSpec("method", QStringLiteral("求解方法"), QStringLiteral("求解"), 0, {QStringLiteral("自动（按点数）"), QStringLiteral("刚体最小二乘")},
                 QStringLiteral("自动：1 点用单点 + 角度，2–5 点照 BV，6–8 点刚体；刚体：2 点起都用刚体最小二乘"))};
    return s_vec;
}

QVector<abi::FieldDesc> AsmAlignSolveTool::outputFields() const {
    return withOkErr({field("rawX", QStringLiteral("产品偏差 X（原始）"), QMetaType::Double, QStringLiteral("mm")),
                      field("rawY", QStringLiteral("产品偏差 Y（原始）"), QMetaType::Double, QStringLiteral("mm")),
                      field("rawD", QStringLiteral("产品偏差 D（原始）"), QMetaType::Double, QStringLiteral("°")),
                      field("platX", QStringLiteral("平台偏差 X（原始）"), QMetaType::Double, QStringLiteral("mm")),
                      field("platY", QStringLiteral("平台偏差 Y（原始）"), QMetaType::Double, QStringLiteral("mm")),
                      field("platD", QStringLiteral("平台偏差 D（原始）"), QMetaType::Double, QStringLiteral("°")),
                      field("branch", QStringLiteral("求解分支"), QMetaType::Int), field("n", QStringLiteral("点数"), QMetaType::Int)});
}

bool AsmAlignSolveTool::applyParams(const abi::ParamSet& params, QString* pErr) { return applyChecked(paramSpecs(), params, &m_params, pErr); }

abi::ToolStatus AsmAlignSolveTool::run(abi::ToolContext& ctx) {
    const std::shared_ptr<AsmRuntime> pRt = runtimeOf(ctx);   // 20261011 ZJH 本工位的服务
    if (!pRt) return abi::ToolStatus::ConfigError;
    AsmCapsuleScope capScope(*pRt, ctx, typeName(), m_params, outputFields());   // 20261011 ZJH Q2a-T7 收尾时交胶囊
    const AsmRound r = pRt->round(ctx.pRun->nRunSeq);         // 20261011 ZJH 本轮上下文
    if (!r.bComp) return fail(ctx, AsmErr::ComputeFailed, upstreamMissing(trunk::kCompensate));
    capScope.setInputs(asmCompInFields(r.world, r.comp));   // 20261011 ZJH 输入：补偿后的对象点与目标点
    AsmPipelineSettings set;   // 20261011 ZJH 参数（镜像）
    QString strWhy;
    if (!settingsOf(*pRt, &set, &strWhy)) return fail(ctx, AsmErr::Config, strWhy);
    AsmSolved sv;   // 20261011 ZJH 求解结果
    const AsmErr e = asmSolve(r.world, r.comp, set.solve, &sv, &strWhy);
    if (e != AsmErr::None) return fail(ctx, e, strWhy);
    asmPutFields(ctx, asmSolveFields(sv));   // 20261011 ZJH 输出
    capScope.setReplay(r);                         // 20261011 ZJH 重放从补偿后的点起算
    pRt->updateRound(ctx.pRun->nRunSeq, [&sv](AsmRound& rr) {
        rr.bSolved = true;
        rr.solved = sv;
    });
    return done(ctx, AsmErr::None, QString());
}

// ============================ 超限与精度判定 ============================

QString AsmJudgeTool::typeName() const { return QLatin1String(kTypeJudge); }
QString AsmJudgeTool::displayName() const { return QStringLiteral("超限与精度判定"); }

const QVector<abi::ParamSpec>& AsmJudgeTool::paramSpecs() const {
    static const QVector<abi::ParamSpec> s_vec = {
        dblSpec("precX", QStringLiteral("精度 X"), QStringLiteral("判定"), 0.005, 0.0001, 1.0, 4, QStringLiteral(" mm"),
                QStringLiteral("产品偏差 X 的绝对值不超过它算到位（闭环据此收尾）；超限值在工位定义里")),
        dblSpec("precY", QStringLiteral("精度 Y"), QStringLiteral("判定"), 0.005, 0.0001, 1.0, 4, QStringLiteral(" mm"), QStringLiteral("产品偏差 Y 的绝对值不超过它算到位")),
        dblSpec("precD", QStringLiteral("精度 D"), QStringLiteral("判定"), 0.005, 0.0001, 1.0, 4, QStringLiteral(" °"), QStringLiteral("产品偏差角的绝对值不超过它算到位"))};
    return s_vec;
}

QVector<abi::FieldDesc> AsmJudgeTool::outputFields() const {
    return withOkErr({field("dX", QStringLiteral("产品偏差 X"), QMetaType::Double, QStringLiteral("mm")), field("dY", QStringLiteral("产品偏差 Y"), QMetaType::Double, QStringLiteral("mm")),
                      field("dD", QStringLiteral("产品偏差 D"), QMetaType::Double, QStringLiteral("°")), field("cX", QStringLiteral("平台偏差 X"), QMetaType::Double, QStringLiteral("mm")),
                      field("cY", QStringLiteral("平台偏差 Y"), QMetaType::Double, QStringLiteral("mm")), field("cD", QStringLiteral("平台偏差 D"), QMetaType::Double, QStringLiteral("°")),
                      field("overrun", QStringLiteral("超限"), QMetaType::Bool), field("precOk", QStringLiteral("精度内"), QMetaType::Bool)});
}

bool AsmJudgeTool::applyParams(const abi::ParamSet& params, QString* pErr) { return applyChecked(paramSpecs(), params, &m_params, pErr); }

abi::ToolStatus AsmJudgeTool::run(abi::ToolContext& ctx) {
    const std::shared_ptr<AsmRuntime> pRt = runtimeOf(ctx);   // 20261011 ZJH 本工位的服务
    if (!pRt) return abi::ToolStatus::ConfigError;
    AsmCapsuleScope capScope(*pRt, ctx, typeName(), m_params, outputFields());   // 20261011 ZJH Q2a-T7 收尾时交胶囊
    const AsmRound r = pRt->round(ctx.pRun->nRunSeq);         // 20261011 ZJH 本轮上下文
    if (!r.bSolved) return fail(ctx, AsmErr::ComputeFailed, upstreamMissing(trunk::kAlignSolve));
    capScope.setInputs(asmSolveFields(r.solved));   // 20261011 ZJH 输入：求解的原始量
    AsmPipelineSettings set;   // 20261011 ZJH 参数（镜像）
    QString strWhy;
    if (!settingsOf(*pRt, &set, &strWhy)) return fail(ctx, AsmErr::Config, strWhy);
    AsmJudged j;   // 20261011 ZJH 判定
    const AsmErr e = asmJudge(r.world, r.solved, set.judge, &j, &strWhy);
    if (e != AsmErr::None) return fail(ctx, e, strWhy);
    const align::AlignOutputs& o = j.out;   // 20261011 ZJH P / C
    asmPutFields(ctx, asmJudgeFields(j));   // 20261011 ZJH 输出
    capScope.setReplay(r);                        // 20261011 ZJH 重放从求解结果起算（超限也算成：只是不该下发）
    pRt->updateRound(ctx.pRun->nRunSeq, [&j](AsmRound& rr) {
        rr.bJudged = true;
        rr.judged = j;
    });
    // 20261011 ZJH 超限：算得出来，但不该下发——判 NG（运动输出照样算 A，PLC 看状态 3 就不走）
    if (j.bOverrun) {
        return done(ctx, AsmErr::OverRun, QCoreApplication::translate("AsmToolsCompute", "平台偏差 %1 超出限位，不下发").arg(poseText(o.posePlatformDisplay)));
    }
    return done(ctx, AsmErr::None, QString());
}

// ============================ 运动输出 ============================

QString AsmMotionOutTool::typeName() const { return QLatin1String(kTypeMotionOut); }
QString AsmMotionOutTool::displayName() const { return QStringLiteral("运动输出"); }

const QVector<abi::ParamSpec>& AsmMotionOutTool::paramSpecs() const {
    static const QVector<abi::ParamSpec> s_vec;   // 20261011 ZJH 没有参数：平台构型与轴向在工位定义
    return s_vec;
}

QVector<abi::FieldDesc> AsmMotionOutTool::outputFields() const {
    return withOkErr({field("axisX", QStringLiteral("目标轴位 X"), QMetaType::Double, QStringLiteral("mm")),
                      field("axisY", QStringLiteral("目标轴位 Y"), QMetaType::Double, QStringLiteral("mm")),
                      field("axisD", QStringLiteral("目标轴位 D"), QMetaType::Double, QStringLiteral("°")),
                      field("moveX", QStringLiteral("运动量 X"), QMetaType::Double, QStringLiteral("mm")),
                      field("moveY", QStringLiteral("运动量 Y"), QMetaType::Double, QStringLiteral("mm")),
                      field("moveD", QStringLiteral("运动量 D"), QMetaType::Double, QStringLiteral("°")),
                      field("incX", QStringLiteral("增量 X"), QMetaType::Double, QStringLiteral("mm")),
                      field("incY", QStringLiteral("增量 Y"), QMetaType::Double, QStringLiteral("mm")),
                      field("incD", QStringLiteral("增量 D"), QMetaType::Double, QStringLiteral("°")),
                      field("unitD", QStringLiteral("D 轴单位"), QMetaType::QString),
                      // 20261011 ZJH Q4-T4 实轴（UVW 的 X1 / X2 / Y …；XYθ 时就是 X / Y / D）：目标 = IK(A)、增量 = IK(A) − IK(a0)
                      field("stageAxisCount", QStringLiteral("实轴根数"), QMetaType::Int),
                      field("stageAxes", QStringLiteral("实轴名"), QMetaType::QString),
                      field("stageAxis1", QStringLiteral("实轴 1 目标"), QMetaType::Double),
                      field("stageAxis2", QStringLiteral("实轴 2 目标"), QMetaType::Double),
                      field("stageAxis3", QStringLiteral("实轴 3 目标"), QMetaType::Double),
                      field("stageAxis4", QStringLiteral("实轴 4 目标"), QMetaType::Double),
                      field("stageInc1", QStringLiteral("实轴 1 增量"), QMetaType::Double),
                      field("stageInc2", QStringLiteral("实轴 2 增量"), QMetaType::Double),
                      field("stageInc3", QStringLiteral("实轴 3 增量"), QMetaType::Double),
                      field("stageInc4", QStringLiteral("实轴 4 增量"), QMetaType::Double)});
}

bool AsmMotionOutTool::applyParams(const abi::ParamSet& params, QString* pErr) { return applyChecked(paramSpecs(), params, &m_params, pErr); }

abi::ToolStatus AsmMotionOutTool::run(abi::ToolContext& ctx) {
    const std::shared_ptr<AsmRuntime> pRt = runtimeOf(ctx);   // 20261011 ZJH 本工位的服务
    if (!pRt) return abi::ToolStatus::ConfigError;
    AsmCapsuleScope capScope(*pRt, ctx, typeName(), m_params, outputFields());   // 20261011 ZJH Q2a-T7 收尾时交胶囊
    const AsmRound r = pRt->round(ctx.pRun->nRunSeq);         // 20261011 ZJH 本轮上下文
    if (!r.bSolved) return fail(ctx, AsmErr::ComputeFailed, upstreamMissing(trunk::kAlignSolve));
    AsmFields inputs = asmSolveFields(r.solved);   // 20261011 ZJH 输入：求解的原始量 + 基准轴位
    inputs.insert(QStringLiteral("a0X"), QVariantList{r.world.a0.dX});
    inputs.insert(QStringLiteral("a0Y"), QVariantList{r.world.a0.dY});
    inputs.insert(QStringLiteral("a0D"), QVariantList{r.world.a0.dD});
    capScope.setInputs(inputs);
    align::AlignOutputs o;   // 20261011 ZJH P / C / O / A
    QString strWhy;
    const AsmErr e = asmMotionOut(r.world, r.solved, &o, &strWhy);
    if (e != AsmErr::None) return fail(ctx, e, strWhy);
    // 20261011 ZJH Q4-T4 实轴：IK(A) 与 IK(A) − IK(a0)。转不到（UVW 转角超出允许）判 NG（同超限，裁定 Q4-R5）：虚拟 A 照样写出（看得见要走到哪），
    // 实轴字段不写——PLC 看状态 3 就不走（中枢对 UVW / θXY 的结果块写零，评审 B-3）。
    // 20261012 ZJH Q4 评审 X-1（A-1 / B-2）：照样写回引擎变量的「最近一次输出」——与闭环、与 XYθ 判定超限 NG 同口径；
    // 不写的话看板、阶段板列的还是上一单的 A 与两单混算的增量，「转不到」那一行出不来
    AsmStageOut st;
    const AsmErr eStage = asmStageOut(pRt->def().stage, o.axisAbsolute, r.world.a0, &st, &strWhy);
    if (eStage != AsmErr::None) {
        asmPutFields(ctx, asmMotionFieldsVirtual(r.world, o));   // 20261011 ZJH 只要虚拟那几个字段（20261012 ZJH 与重放同一套，评审 A-8）
        capScope.setReplay(r);
        noteComputeOutput(*pRt, o);   // 20261012 ZJH Q4 评审 X-1：照样写回引擎变量（界面据此出「转不到」一行）
        return eStage == AsmErr::OverRun ? done(ctx, eStage, strWhy) : fail(ctx, eStage, strWhy);
    }
    asmPutFields(ctx, asmMotionFields(r.world, o, st));   // 20261011 ZJH 输出（D 轴单位按驱动方式；实轴目标与增量）
    capScope.setReplay(r);                                  // 20261011 ZJH 重放从求解结果起算
    noteComputeOutput(*pRt, o);   // 20261011 ZJH 写回引擎变量的最近一次输出（界面与落盘取它；PLC 回复取本节点的字段）
    // 20261012 ZJH Q7 评审 A-I1：「计算」成了（判定没超限、实轴算得出）= 一次瞄准：开着 EWMA 时记下令牌，贴合之后的复检用一次
    if (r.bJudged && !r.judged.bOverrun) noteEwmaAim(*pRt, r.comp.poseBiasUsed);
    // 20261026 ZJH P2-g2：对位下发了——对象作废（开了 objectOnce）、没有复检段时「每次拍」的目标作废。
    // 20261027 ZJH 评审次要 6a：判超限（NG、PLC 不走）不算对过位（同 EWMA 令牌的口径）
    if (!(r.bJudged && r.judged.bOverrun)) asmSpendMarks(*pRt, true, false);
    return done(ctx, AsmErr::None, QString());
}

}   // namespace quartz::assembly
