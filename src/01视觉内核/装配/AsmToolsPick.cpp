// 20261013 ZJH Q9c-T3 拾取求解工步（设计 docs/superpowers/specs/2026-10-13-quartz-q9c-pick-place-design.md §3–§4）
#include "AsmToolsPick.h"
#include "AsmMotion.h"        // IAsmMotion：示教读当前位姿
#include "AsmPipeline.h"      // asmStageOut：实轴目标与增量（与运动输出同一条）
#include "AsmStepCore.h"      // asmPartFrameOf：料坐标系
#include "AsmToolHelpers.h"   // 字段 / 参数的造法
#include "AsmTrunk.h"         // kTypePick
#include "Audit.h"            // 20261013 ZJH Q9c-T4 示教记审计（改了生产要用的数据）
#include "ToolContext.h"      // abi::ToolContext
#include <QCoreApplication>   // QCoreApplication::translate
#include <QDateTime>          // 示教时刻
#include <QMetaType>

namespace quartz::assembly {

using namespace toolhelp;   // 20261013 ZJH 字段 / 参数的造法

namespace {

// 20261013 ZJH 参数键（方案格式：改名 = 改格式）
const QString kKeySlots = QStringLiteral("slots");             // 按朝向分槽
const QString kKeyGripSource = QStringLiteral("gripSource");   // 抓取位来源：0 当前位姿 / 1 记下的抓取位
const QString kKeyMaxShift = QStringLiteral("maxShiftMm");     // 最大偏移
const QString kKeyMaxTurn = QStringLiteral("maxTurnDeg");      // 最大转角
const QString kKeySpanTol = QStringLiteral("spanTolMm");       // 间距容差

// 20261013 ZJH 抓取位来源的取值
constexpr int kGripCurrent = 0;   // 示教那一刻读运动输出
constexpr int kGripRecorded = 1;  // 先「记抓取位」再示教（缺省）

// 20261013 ZJH 料坐标系与槽写进结果表（示教、拾取都写：界面看得见这一拍认成了什么）
void putFrame(abi::ToolContext& ctx, const AsmPickFrame& f, int nSlot) {
    abi::ResultTable& t = ctx.table();
    t.setScalar(ctx.strNode, QStringLiteral("originX"), {f.vOrigin.dX});
    t.setScalar(ctx.strNode, QStringLiteral("originY"), {f.vOrigin.dY});
    t.setScalar(ctx.strNode, QStringLiteral("originDeg"), {f.dDeg});
    t.setScalar(ctx.strNode, QStringLiteral("span"), {f.dSpanMm});
    t.setScalar(ctx.strNode, QStringLiteral("marks"), {f.nMarks});
    t.setScalar(ctx.strNode, QStringLiteral("slot"), {nSlot});
}

}   // namespace

AsmPickLimits asmPickLimitsOf(const abi::ParamSet& ps) {
    AsmPickLimits lim;   // 20261013 ZJH 缺省起（与参数缺省一致）
    lim.dMaxShiftMm = ps.value(kKeyMaxShift, lim.dMaxShiftMm).toDouble();
    lim.dMaxTurnDeg = ps.value(kKeyMaxTurn, lim.dMaxTurnDeg).toDouble();
    lim.dSpanTolMm = ps.value(kKeySpanTol, lim.dSpanTolMm).toDouble();
    return lim;   // 20261013 ZJH 交回
}

QString asmPickSlotText(int nSlot, bool bSlots) {
    if (!bSlots) return QString();   // 20261013 ZJH 不分槽：不提槽
    return QCoreApplication::translate("AsmToolsPick", "朝向约 %1°（槽 %2）").arg(nSlot * 90).arg(nSlot);
}

QString AsmPickTool::typeName() const { return QLatin1String(kTypePick); }
QString AsmPickTool::displayName() const { return QStringLiteral("拾取求解"); }   // 20261013 ZJH 显示名（界面按 Tools 上下文译）

const QVector<abi::ParamSpec>& AsmPickTool::paramSpecs() const {
    static const QVector<abi::ParamSpec> s_vec = {
        boolSpec("slots", QStringLiteral("按朝向分槽"), QStringLiteral("拾取"), false,
                 QStringLiteral("开：料的朝向按约 0 / 90 / 180 / 270° 分 4 槽，各槽各自示教（夹爪转不了那么多、或料正反摆放要换抓法时用）；"
                                "关：一槽，料转多少夹爪跟着转多少")),
        enumSpec("gripSource", QStringLiteral("抓取位来源"), QStringLiteral("拾取"), kGripRecorded, {QStringLiteral("当前位姿"), QStringLiteral("记下的抓取位")},
                 QStringLiteral("示教用的抓取位：当前位姿 = 示教那一刻机械手 / 平台停在抓取位（相机要拍得到料）；"
                                "记下的抓取位 = 先开到抓取位点「记抓取位」、移开，再示教（夹爪挡住料时用；示教用掉就清）")),
        dblSpec("maxShiftMm", QStringLiteral("最大偏移"), QStringLiteral("判定"), 0.0, 0.0, 10000.0, 3, QStringLiteral(" mm"),
                QStringLiteral("抓取位姿离示教的抓取位超过它判 NG（0 = 不查）")),
        dblSpec("maxTurnDeg", QStringLiteral("最大转角"), QStringLiteral("判定"), 0.0, 0.0, 180.0, 3, QStringLiteral(" °"),
                QStringLiteral("料相对示教转得超过它判 NG（0 = 不查）")),
        dblSpec("spanTolMm", QStringLiteral("间距容差"), QStringLiteral("判定"), 0.5, 0.0, 100.0, 3, QStringLiteral(" mm"),
                QStringLiteral("两个料 Mark 的间距与示教时差得超过它判 NG：认错 Mark、拍错料时间距会变（0 = 不查；一个 Mark 时不查）")),
    };
    return s_vec;   // 20261013 ZJH 返回
}

QVector<abi::FieldDesc> AsmPickTool::outputFields() const {
    return {field("slot", QStringLiteral("槽"), QMetaType::Int),
            field("taught", QStringLiteral("本拍示教"), QMetaType::Bool),
            field("originX", QStringLiteral("料原点 X"), QMetaType::Double, QStringLiteral("mm")),
            field("originY", QStringLiteral("料原点 Y"), QMetaType::Double, QStringLiteral("mm")),
            field("originDeg", QStringLiteral("料朝向"), QMetaType::Double, QStringLiteral("°")),
            field("span", QStringLiteral("Mark 间距"), QMetaType::Double, QStringLiteral("mm")),
            field("marks", QStringLiteral("Mark 个数"), QMetaType::Int),
            field("axisX", QStringLiteral("抓取位姿 X"), QMetaType::Double, QStringLiteral("mm")),
            field("axisY", QStringLiteral("抓取位姿 Y"), QMetaType::Double, QStringLiteral("mm")),
            field("axisD", QStringLiteral("抓取位姿 D"), QMetaType::Double, QStringLiteral("°")),
            field("devX", QStringLiteral("料偏移 X"), QMetaType::Double, QStringLiteral("mm")),
            field("devY", QStringLiteral("料偏移 Y"), QMetaType::Double, QStringLiteral("mm")),
            field("devD", QStringLiteral("料转角"), QMetaType::Double, QStringLiteral("°")),
            field("shiftMm", QStringLiteral("离示教抓取位"), QMetaType::Double, QStringLiteral("mm")),
            field("limitNg", QStringLiteral("判定超了"), QMetaType::Bool),
            // 20261013 ZJH 实轴（UVW 的 X1 / X2 / Y …；XYθ 时就是 X / Y / D）：目标 = IK(抓取位姿)、增量 = IK(抓取位姿) − IK(拍料时的轴位)
            field("stageAxisCount", QStringLiteral("实轴根数"), QMetaType::Int),
            field("stageAxes", QStringLiteral("实轴名"), QMetaType::QString),
            field("stageAxis1", QStringLiteral("实轴 1 目标"), QMetaType::Double),
            field("stageAxis2", QStringLiteral("实轴 2 目标"), QMetaType::Double),
            field("stageAxis3", QStringLiteral("实轴 3 目标"), QMetaType::Double),
            field("stageAxis4", QStringLiteral("实轴 4 目标"), QMetaType::Double),
            field("stageInc1", QStringLiteral("实轴 1 增量"), QMetaType::Double),
            field("stageInc2", QStringLiteral("实轴 2 增量"), QMetaType::Double),
            field("stageInc3", QStringLiteral("实轴 3 增量"), QMetaType::Double),
            field("stageInc4", QStringLiteral("实轴 4 增量"), QMetaType::Double),
            field(abi::kFieldOk, QStringLiteral("通过"), QMetaType::Bool),
            field("err", QStringLiteral("错误码"), QMetaType::Int)};
}

bool AsmPickTool::applyParams(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet checked = params;   // 20261013 ZJH 副本上校验（钳位、填缺省）
    if (!abi::ParamSet::validate(paramSpecs(), checked, pErr)) return false;
    m_params = checked;               // 20261013 ZJH 生效
    return true;
}

abi::ToolStatus AsmPickTool::run(abi::ToolContext& ctx) {
    const std::shared_ptr<AsmRuntime> pRt = runtimeOf(ctx);   // 20261013 ZJH 本工位的服务（只认生产轮）
    if (!pRt) return abi::ToolStatus::ConfigError;
    const AsmAction eAct = pRt->actionOf(ctx.pRun->nRunSeq);   // 20261013 ZJH 本轮动作（头节点记的）
    const bool bTeach = eAct == AsmAction::PickTeach;          // 20261013 ZJH 示教那一支
    // 20261013 ZJH 胶囊：示教会改示教槽，不重放；拾取从料坐标系与那一槽示教起算，能重放
    AsmCapsuleScope capScope(*pRt, ctx, typeName(), m_params, outputFields(),
                             bTeach ? QCoreApplication::translate("AsmToolsPick", "示教会改示教槽，不重放") : QString());
    if (eAct != AsmAction::PickTeach && eAct != AsmAction::Pick) {
        return fail(ctx, AsmErr::Config, QCoreApplication::translate("AsmToolsPick", "本轮动作「%1」不是拾取示教 / 拾取（拾取求解只在这两个动作里跑）").arg(actionText(eAct)));
    }
    const AssemblyDef def = pRt->def();               // 20261013 ZJH 定义（拷贝）
    const AsmVarsData v = pRt->vars().snapshot();     // 20261013 ZJH 引擎变量（拍料那一步刚写进的料 Mark）
    AsmPickFrame frame;                               // 20261013 ZJH 料坐标系
    align::Axis3 axisShot;                            // 20261013 ZJH 拍料时的轴位
    QString strWhy;                                   // 20261013 ZJH 原因
    AsmErr e = asmPartFrameOf(*pRt, def, v, &frame, nullptr, &axisShot, &strWhy);
    if (e != AsmErr::None) return fail(ctx, e, strWhy);
    const bool bSlots = m_params.value(kKeySlots).toBool();   // 20261013 ZJH 分不分槽
    const int nSlot = asmPickSlot(frame.dDeg, bSlots);        // 20261013 ZJH 当前朝向那一槽
    putFrame(ctx, frame, nSlot);
    AsmFields inputs;   // 20261013 ZJH 给人看的输入：料坐标系、拍料轴位、槽
    inputs.insert(QStringLiteral("originX"), {frame.vOrigin.dX});
    inputs.insert(QStringLiteral("originY"), {frame.vOrigin.dY});
    inputs.insert(QStringLiteral("originDeg"), {frame.dDeg});
    inputs.insert(QStringLiteral("span"), {frame.dSpanMm});
    inputs.insert(QStringLiteral("shotX"), {axisShot.dX});
    inputs.insert(QStringLiteral("shotY"), {axisShot.dY});
    inputs.insert(QStringLiteral("shotD"), {axisShot.dD});
    inputs.insert(QStringLiteral("slot"), {nSlot});
    capScope.setInputs(inputs);
    if (bTeach) {
        // 20261013 ZJH 示教：抓取位按参数取
        align::Axis3 axisGrip;   // 20261013 ZJH 抓取位（虚拟 XYD）
        const int nSource = m_params.value(kKeyGripSource).toInt();
        if (nSource == kGripCurrent) {
            IAsmMotion* pMotion = pRt->motion();   // 20261013 ZJH 运动输出
            if (!pMotion) {
                return fail(ctx, AsmErr::Config, QCoreApplication::translate("AsmToolsPick", "没有运动输出：读不到当前位姿（抓取位来源改成「记下的抓取位」，或接上运动输出）"));
            }
            QString strAxisErr;
            if (!pMotion->currentAxis(&axisGrip, &strAxisErr)) {
                return fail(ctx, AsmErr::CaptureFailed, QCoreApplication::translate("AsmToolsPick", "读当前位姿失败：%1").arg(strAxisErr));   // 20261013 ZJH 同拍照读轴失败的口径
            }
        } else {
            if (!v.pick.bHasGrip) {
                return fail(ctx, AsmErr::Config, QCoreApplication::translate("AsmToolsPick", "先记抓取位：把机械手 / 平台开到抓取位点「记抓取位」，移开后再示教"));
            }
            axisGrip = v.pick.axisGrip;
        }
        AsmPickTeach t;   // 20261013 ZJH 这一槽的示教
        t.bValid = true;
        t.frame = frame;
        t.axisGrip = axisGrip;
        t.nTsMs = QDateTime::currentMSecsSinceEpoch();
        pRt->vars().update([&](AsmVarsData& d) {
            d.pick.vecSlots[nSlot] = t;   // 20261013 ZJH 写进当前朝向那一槽（不分槽时恒 0 槽）
            if (nSource == kGripRecorded) {   // 20261013 ZJH 记下的抓取位用掉就清（裁定 Q9c-R5：不同槽各记各的）
                d.pick.bHasGrip = false;
                d.pick.axisGrip = align::Axis3{};
                d.pick.nGripMs = 0;
            }
        });
        ctx.table().setScalar(ctx.strNode, QStringLiteral("taught"), {true});
        putTriple(ctx, "axisX", "axisY", "axisD", axisGrip.dX, axisGrip.dY, axisGrip.dD);   // 20261013 ZJH 示教的抓取位
        // 20261013 ZJH Q9c-T4 记审计（照旧中文）：哪一槽、改前（有没有示教过）→ 改后（料坐标系 + 抓取位）
        const AsmPickTeach& old = v.pick.vecSlots.value(nSlot);
        auto teachText = [](const AsmPickTeach& x) {
            if (!x.bValid) return QStringLiteral("无");   // i18n: skip（审计）
            return QStringLiteral("料(%1,%2,%3°) 抓取位(%4,%5,%6)")   // i18n: skip（审计）
                .arg(x.frame.vOrigin.dX, 0, 'f', 3).arg(x.frame.vOrigin.dY, 0, 'f', 3).arg(x.frame.dDeg, 0, 'f', 3)
                .arg(x.axisGrip.dX, 0, 'f', 3).arg(x.axisGrip.dY, 0, 'f', 3).arg(x.axisGrip.dD, 0, 'f', 3);
        };
        foundation::Audit::record(QStringLiteral("拾取示教/%1/%2/槽%3").arg(pRt->station(), pRt->vars().product()).arg(nSlot), teachText(old), teachText(t));   // i18n: skip（审计照旧中文）
        const QString strSlot = asmPickSlotText(nSlot, bSlots);
        return done(ctx, AsmErr::None,
                    strSlot.isEmpty() ? QCoreApplication::translate("AsmToolsPick", "示教好了")
                                      : QCoreApplication::translate("AsmToolsPick", "%1 示教好了").arg(strSlot));
    }
    // 20261013 ZJH 拾取：取当前朝向那一槽（没示教报 NG 点名槽，不回落 0 槽）
    ctx.table().setScalar(ctx.strNode, QStringLiteral("taught"), {false});   // 20261013 ZJH 没示教的出口也写（求出来之后 asmPickFields 照写一遍同值）
    const AsmPickTeach teach = v.pick.vecSlots.value(nSlot);
    if (!teach.bValid) {
        const QString strSlot = asmPickSlotText(nSlot, bSlots);
        return fail(ctx, AsmErr::PickNotTaught,
                    strSlot.isEmpty() ? QCoreApplication::translate("AsmToolsPick", "还没示教：先发「拾取示教」")
                                      : QCoreApplication::translate("AsmToolsPick", "%1 还没示教：料这样摆要先在这个朝向示教一次").arg(strSlot));
    }
    AsmPickSolved solved;   // 20261013 ZJH 求解结果
    e = asmPickSolve(teach, frame, def.platform.sign, asmPickLimitsOf(m_params), &solved, &strWhy);
    if (e != AsmErr::None && e != AsmErr::OverRun) return fail(ctx, e, strWhy);
    // 20261013 ZJH 实轴：与运动输出同一条（UVW / θXY 逆解；转不到判 NG 只写虚拟位姿）
    AsmStageOut st;
    QString strStageWhy;
    const AsmErr eStage = asmStageOut(def.stage, solved.axisPick, axisShot, &st, &strStageWhy);
    if (eStage != AsmErr::None && eStage != AsmErr::OverRun) return fail(ctx, eStage, strStageWhy);
    asmPutFields(ctx, asmPickFields(frame, nSlot, solved, st, eStage == AsmErr::None, e == AsmErr::OverRun));   // 20261013 ZJH 与重放同一套键
    // 20261013 ZJH 本轮上下文：重放从料坐标系与那一槽示教起算
    pRt->updateRound(ctx.pRun->nRunSeq, [&](AsmRound& r) {
        r.bPicked = true;
        r.pickFrame = frame;
        r.pickTeach = teach;
        r.pickAxisShot = axisShot;
        r.nPickSlot = nSlot;
    });
    capScope.setReplay(pRt->round(ctx.pRun->nRunSeq));
    // 20261013 ZJH 引擎变量的最近一次拾取（判 NG 也写：界面要显示差多少，同运动输出的「转不到」）
    pRt->vars().update([&](AsmVarsData& d) {
        d.pick.bHasLast = true;
        d.pick.axisLast = solved.axisPick;
        d.pick.poseLastDev = solved.poseDev;
        d.pick.nLastSlot = nSlot;
        d.pick.nLastMs = QDateTime::currentMSecsSinceEpoch();
    });
    if (e == AsmErr::OverRun) return done(ctx, e, strWhy);                  // 20261013 ZJH 判定超了：干成了、判 NG
    if (eStage == AsmErr::OverRun) return done(ctx, eStage, strStageWhy);   // 20261013 ZJH 实轴转不到：判 NG（同运动输出）
    return done(ctx, AsmErr::None, QString());
}

}   // namespace quartz::assembly
