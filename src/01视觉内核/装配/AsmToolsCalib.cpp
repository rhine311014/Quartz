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
#include <algorithm>          // std::min

namespace quartz::assembly {

using namespace toolhelp;   // 20261011 ZJH 字段 / 参数 / 三元组的造法

namespace {

// 20261011 ZJH 上游没成：报标定失败并点名上游工步（中枢按执行顺序取第一个 NG，PLC 收到的是上游自己的原因）
QString upstreamMissing(const QString& strUpstream) {
    return QCoreApplication::translate("AsmToolsCalib", "上游「%1」没成，这一步做不了").arg(strUpstream);
}

// 20261011 ZJH 停止旗可打断的等待（每 10 ms 看一次）；被停返回 false
bool waitSettle(int nMs, const std::atomic_bool& bStop) {
    QElapsedTimer t;   // 20261011 ZJH 计时
    t.start();
    while (t.elapsed() < nMs) {
        if (bStop.load()) return false;   // 20261011 ZJH 被停
        QThread::msleep(static_cast<unsigned long>(std::min<qint64>(10, nMs - t.elapsed())));
    }
    return !bStop.load();   // 20261011 ZJH 等完了再看一眼
}

// 20261011 ZJH 轴位文字（子步备注）
QString axisText(const align::Axis3& a) {
    return QStringLiteral("(%1, %2, %3)").arg(a.dX, 0, 'f', 4).arg(a.dY, 0, 'f', 4).arg(a.dD, 0, 'f', 4);   // i18n: skip（数字格式）
}

// 20261011 ZJH 一台相机求解结果的一句话（子步备注、阶段板卡片）
QString calibSummary(const AsmCalibCamResult& r) {
    QString str = QCoreApplication::translate("AsmToolsCalib", "分辨率 %1 mm/px · φ %2° · 最大残差 %3 mm · 评价 %4")
                      .arg(r.eval.dResolution, 0, 'f', 5)
                      .arg(r.info.dImageToPlatformDeg, 0, 'f', 3)
                      .arg(r.extra.dMaxResidual, 0, 'f', 4)
                      .arg(r.bEvalOk ? QStringLiteral("OK") : QStringLiteral("NG"));
    if (r.bMirror) str += QCoreApplication::translate("AsmToolsCalib", " · H 带镜像");   // 20261011 ZJH 镜像要人留意
    if (r.eFit == AsmCalibFit::Measured) str += QCoreApplication::translate("AsmToolsCalib", " · 读回轴位拟合");   // 20261012 ZJH Q9b-T1 口径
    return str;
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
QString AsmCalibWalkTool::displayName() const { return QStringLiteral("标定走位"); }

const QVector<abi::ParamSpec>& AsmCalibWalkTool::paramSpecs() const {
    static const QVector<abi::ParamSpec> s_vec = {
        dblSpec("stepX", QStringLiteral("X 步长"), QStringLiteral("标定走位"), 0.2, 0.001, 50.0, 4, QStringLiteral(" mm"),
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
    return s_vec;
}

QVector<abi::FieldDesc> AsmCalibWalkTool::outputFields() const {
    return {listField("camera", QStringLiteral("相机"), QMetaType::QString, QString(), QStringLiteral("camera")),
            listField("position", QStringLiteral("用的位置"), QMetaType::QString, QString(), QStringLiteral("camera")),
            field("points", QStringLiteral("走位点数"), QMetaType::Int), field("refines", QStringLiteral("求精次数"), QMetaType::Int),
            field("baseX", QStringLiteral("基准轴位 X"), QMetaType::Double, QStringLiteral("mm")),
            field("baseY", QStringLiteral("基准轴位 Y"), QMetaType::Double, QStringLiteral("mm")),
            field("baseD", QStringLiteral("基准轴位 D"), QMetaType::Double, QStringLiteral("°")),
            field(abi::kFieldOk, QStringLiteral("通过"), QMetaType::Bool), field("err", QStringLiteral("错误码"), QMetaType::Int)};
}

bool AsmCalibWalkTool::applyParams(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet checked = params;   // 20261011 ZJH 副本上校验（钳位、填缺省）
    if (!abi::ParamSet::validate(paramSpecs(), checked, pErr)) return false;
    m_params = checked;               // 20261011 ZJH 生效
    return true;
}

abi::ToolStatus AsmCalibWalkTool::run(abi::ToolContext& ctx) {
    const std::shared_ptr<AsmRuntime> pRt = runtimeOf(ctx);   // 20261011 ZJH 本工位的服务（只认生产轮次）
    if (!pRt) return abi::ToolStatus::ConfigError;
    // 20261011 ZJH Q2a-T7 收尾时交胶囊（相机、位置、基准轴位照结果表抄；每步在工步追踪的子步里）；要动平台、拍照，不能重放
    AsmCapsuleScope capScope(*pRt, ctx, typeName(), m_params, outputFields(), QCoreApplication::translate("AsmToolsCalib", "要动平台、拍照"));
    const quint64 nSeq = ctx.pRun->nRunSeq;                   // 20261011 ZJH 轮次号（子步挂到这一轮的追踪上）
    pRt->updateRound(nSeq, [](AsmRound& r) { r = AsmRound(); });   // 20261011 ZJH 本轮从头算：清掉同轮次号的残留
    IAsmMotion* pMotion = pRt->motion();                      // 20261011 ZJH 运动输出
    if (!pMotion) return fail(ctx, AsmErr::Config, QCoreApplication::translate("AsmToolsCalib", "装配工位没有运动输出，标定走位动不了平台"));
    const AssemblyDef def = pRt->def();                       // 20261011 ZJH 定义（拷贝）
    // 20261011 ZJH ① 分组：每台相机一个对象位置（只看目标的相机标不了，点名）
    QVector<AsmCalibTarget> vecTargets;
    QString strWhy;
    AsmErr e = asmCalibTargets(def, &vecTargets, &strWhy);
    if (e != AsmErr::None) return fail(ctx, e, strWhy);
    // 20261011 ZJH ② 设置与基准轴位（当前轴位）→ 12 个走位；开求精时先验一下求精角（别走完 12 步才发现求精角不能用）
    AsmCalibWalkSettings s;
    s.dStepX = m_params.value(QStringLiteral("stepX")).toDouble();
    s.dStepY = m_params.value(QStringLiteral("stepY")).toDouble();
    s.dStepD = m_params.value(QStringLiteral("stepD")).toDouble();
    s.nRefineTimes = m_params.value(QStringLiteral("refineTimes")).toInt();
    s.dRefineDeg = m_params.value(QStringLiteral("refineDeg")).toDouble();
    s.nSettleMs = m_params.value(QStringLiteral("settleMs")).toInt();
    s.nCaptureMs = m_params.value(QStringLiteral("captureTimeoutMs")).toInt();
    s.nMoveMs = m_params.value(QStringLiteral("moveTimeoutMs")).toInt();
    align::Axis3 base;   // 20261011 ZJH 基准轴位 Q
    if (!pMotion->currentAxis(&base, &strWhy)) {
        // 20261012 ZJH Q4 评审 A-2：读基准轴位失败报拍照失败（与拍照路径同口径）——UVW 的正解失败（读数与机构对不上）不是运动超时
        return fail(ctx, AsmErr::CaptureFailed, QCoreApplication::translate("AsmToolsCalib", "读当前轴位失败：%1").arg(strWhy));
    }
    // 20261012 ZJH Q4 评审 A-2：物理平台（UVW）先把走位点逐个逆解核一遍——转不到的点在动平台之前点名
    // （原来走了几步才在下发时发现，平台停在半路、不回基准）。XYθ / θXY 没有允许转角，恒过
    auto checkReach = [&def](const std::vector<align::Axis3>& vec, const QString& strWhat, QString* pWhy) -> bool {
        for (std::size_t i = 0; i < vec.size(); ++i) {
            const align::Pose pose{vec[i].dX, vec[i].dY, vec[i].dD};   // 20261012 ZJH 走位点（虚拟位姿）
            align::AxisVec ax;                                         // 20261012 ZJH 只为核逆解
            const align::AlignStatus e = align::stageInverse(def.stage, pose, &ax);
            if (e == align::AlignStatus::Ok) continue;
            // 20261012 ZJH Q9a 评审 B-2：机械手是「够不着」，建议也换成机械手的说法（UVW 才是转角）
            if (def.stage.eKind == align::StageKind::Robot) {
                *pWhy = QCoreApplication::translate("AsmToolsCalib", "标定%1第 %2 点机械手够不着：%3（机械手没动；把走位步长收小、换个基准位置，或把工作范围放宽）")
                            .arg(strWhat).arg(static_cast<int>(i) + 1).arg(asmStageInverseError(def.stage, pose, e));
                return false;
            }
            *pWhy = QCoreApplication::translate("AsmToolsCalib", "标定%1第 %2 点平台转不到：%3（平台没动；把转角步长收小或把允许转角调大）")
                        .arg(strWhat).arg(static_cast<int>(i) + 1).arg(asmStageInverseError(def.stage, pose, e));
            return false;
        }
        return true;
    };
    std::vector<align::Axis3> vecPlan;   // 20261011 ZJH 12 个走位
    e = asmCalibWalkPlan(base, s, def.platform, &vecPlan, &strWhy);
    if (e != AsmErr::None) return fail(ctx, e, strWhy);
    if (!checkReach(vecPlan, QCoreApplication::translate("AsmToolsCalib", "走位"), &strWhy)) return fail(ctx, AsmErr::Config, strWhy);   // 20261012 ZJH A-2
    if (s.nRefineTimes > 0) {
        std::vector<align::Axis3> vecProbe;   // 20261011 ZJH 只为验求精角
        e = asmCalibRefinePlan(base, align::Vec2{}, s, def.platform, &vecProbe, &strWhy);
        if (e != AsmErr::None) return fail(ctx, e, strWhy);
        // 20261012 ZJH A-2：求精的转角与这一组相同（平移随 B 估计变，不影响转得到转不到）——走位之前一并核
        if (!checkReach(vecProbe, QCoreApplication::translate("AsmToolsCalib", "求精"), &strWhy)) return fail(ctx, AsmErr::Config, strWhy);
    }
    // 20261011 ZJH 求精的 B 估计用「标定求解」节点的 H 自由度（经参数镜像），与求解那一步同一个模型
    const auto eDof = static_cast<align::HomographyDof>(pRt->nodeParams(trunk::kCalibSolve).value(QStringLiteral("dof"), 0).toInt());
    // 20261012 ZJH Q9b-T1 求精的 B 估计也用「标定求解」节点的拟合口径（经参数镜像），与求解那一步同一个口径
    AsmCalibFitOpt fitOpt;
    fitOpt.eFit = asmCalibFitResolve(pRt->nodeParams(trunk::kCalibSolve).value(QStringLiteral("fitAxes"), 0).toInt(), def.stage);
    fitOpt.plat = def.platform;
    const std::atomic_bool& bStop = stopFlag(ctx);   // 20261011 ZJH 停止旗
    AsmCalibWalk walk;                               // 20261011 ZJH 走位记录
    walk.axisBase = base;
    walk.settings = s;
    QVector<AsmPosition> vecShootAll;                // 20261011 ZJH 每步要拍的位置（每台相机一个）
    QVariantList lstCam, lstPos;                     // 20261011 ZJH 输出：相机、用的位置
    for (const AsmCalibTarget& t : vecTargets) {
        AsmCalibCamWalk cw;                          // 20261011 ZJH 这台相机
        cw.strCamera = t.strCamera;
        cw.strPosition = t.pos.strName;
        cw.axisBase = base;   // 20261012 ZJH Q9b-T1 这台相机那一组的基准（走位前读的当前位姿）
        // 20261011 ZJH 图幅（评价第 16 行算视野用；取不到就不算）
        if (align::IPositionPort* pPort = pRt->positionPort()) {
            int nW = 0, nH = 0;
            QString strSizeErr;
            if (pPort->imageSize(t.pos.strStation, &nW, &nH, bStop, &strSizeErr)) {
                cw.nImageW = nW;
                cw.nImageH = nH;
            }
        }
        walk.vecCams.push_back(cw);
        vecShootAll.push_back(t.pos);
        lstCam << t.strCamera;
        lstPos << t.pos.strName;
    }
    ctx.table().setScalar(ctx.strNode, QStringLiteral("camera"), lstCam);
    ctx.table().setScalar(ctx.strNode, QStringLiteral("position"), lstPos);
    ctx.table().setScalar(ctx.strNode, QStringLiteral("points"), {static_cast<int>(vecPlan.size())});
    ctx.table().setScalar(ctx.strNode, QStringLiteral("refines"), {s.nRefineTimes});
    putTriple(ctx, "baseX", "baseY", "baseD", base.dX, base.dY, base.dD);
    // 20261011 ZJH 一步：（停了就不走）下发并等到位 → 等平台稳定 → 一次并行拍；每步一个子步（同闭环对位）
    int nRound = 0;   // 20261011 ZJH 子步序号（从 1 起）
    auto step = [&](const align::Axis3& target, const QVector<AsmPosition>& vecShoot, const QString& strStep, AsmCaptureResult* pCap, AsmErr* peErr,
                    QString* pstrErr) -> bool {
        const qint64 nT0 = foundation::nowUs();   // 20261011 ZJH 子步开始
        const int nThis = ++nRound;               // 20261011 ZJH 本步序号
        auto noteStep = [&](bool bOk, const QString& strNote) {
            pRt->noteSub(nSeq, ctx.strNode, AsmTraceSub{nThis, strStep, nT0, foundation::nowUs() - nT0, bOk, strNote});
        };
        const QString strAborted = QCoreApplication::translate("AsmToolsCalib", "标定走位被中止（平台停在第 %1 步）").arg(nThis);
        if (bStop.load()) {
            *peErr = AsmErr::Aborted;
            *pstrErr = strAborted;
            noteStep(false, *pstrErr);
            return false;
        }
        bool bTimeout = false;   // 20261011 ZJH 到位超时
        QString strMove;         // 20261011 ZJH 下发失败的原因
        if (!pMotion->moveAbsolute(target, s.nMoveMs, &bStop, &bTimeout, &strMove)) {
            *peErr = bStop.load() ? AsmErr::Aborted : (bTimeout ? AsmErr::MotionTimeout : AsmErr::Config);
            // 20261012 ZJH Q9a 评审 A-I6：机械手被停的是「等」，它可能还在走——保留运动输出的原话，不说「平台停在第 N 步」
            if (bStop.load() && def.stage.eKind == align::StageKind::Robot) {
                *pstrErr = QCoreApplication::translate("AsmToolsCalib", "标定走位在第 %1 步被中止：%2").arg(nThis).arg(strMove);
            } else {
                *pstrErr = bStop.load() ? strAborted : strMove;
            }
            noteStep(false, *pstrErr);
            return false;
        }
        if (!waitSettle(s.nSettleMs, bStop)) {   // 20261011 ZJH 等平台稳定时被停
            *peErr = AsmErr::Aborted;
            *pstrErr = strAborted;
            noteStep(false, *pstrErr);
            return false;
        }
        if (!capturePositions(*pRt, vecShoot, AsmShot::Calib, s.nCaptureMs, bStop, pCap)) {   // 20261011 ZJH Q2a-T9 标定走位：卡槽一个都不跑
            *peErr = pCap->eErr;
            *pstrErr = pCap->strErr;
            noteStep(false, *pstrErr);
            return false;
        }
        noteStep(true, axisText(pCap->axis));   // 20261011 ZJH 备注拍照时的轴位
        return true;
    };
    AsmErr eStep = AsmErr::None;   // 20261011 ZJH 一步失败的错误码
    QString strStep;               // 20261011 ZJH 一步失败的原因
    // 20261011 ZJH ③ 12 个走位：每步一次并行拍全部相机
    for (const align::Axis3& a : vecPlan) {
        AsmCaptureResult cap;   // 20261011 ZJH 这一步的拍照结果（与 vecShootAll 同序）
        if (!step(a, vecShootAll, QCoreApplication::translate("AsmToolsCalib", "走位"), &cap, &eStep, &strStep)) return fail(ctx, eStep, strStep);
        for (int c = 0; c < walk.vecCams.size(); ++c) {
            walk.vecCams[c].vecImg.push_back(align::Vec2{cap.vecMarks.at(c).dX, cap.vecMarks.at(c).dY});
            walk.vecCams[c].vecAxes.push_back(cap.axis);
        }
    }
    // 20261012 ZJH Q8 评审 A-M3：走位前没取到图幅的（端口还没缓存帧、相机报不出宽高），走完 12 步再取一次——这时端口已缓存了帧尺寸、不阻塞
    if (align::IPositionPort* pPort = pRt->positionPort()) {
        for (int c = 0; c < walk.vecCams.size(); ++c) {
            AsmCalibCamWalk& cw = walk.vecCams[c];   // 20261012 ZJH 这台相机（与 vecTargets 同序）
            if (cw.nImageW > 0 && cw.nImageH > 0) continue;   // 20261012 ZJH 已有
            int nW = 0, nH = 0;   // 20261012 ZJH 宽、高
            QString strSizeErr;   // 20261012 ZJH 取不到的原因（不拦标定）
            if (pPort->imageSize(vecTargets.at(c).pos.strStation, &nW, &nH, bStop, &strSizeErr)) {
                cw.nImageW = nW;
                cw.nImageH = nH;
            }
        }
    }
    // 20261011 ZJH ④ 求精：逐台相机，按到目前为止的 B 估计走 3 步（每台相机的旋转中心估计不同，不能一起走）
    for (int c = 0; c < walk.vecCams.size(); ++c) {
        for (int r = 0; r < s.nRefineTimes; ++r) {
            AsmCalibCamResult cur;   // 20261011 ZJH 用前 r 次求精的解
            e = asmSolveCalibCam(walk.vecCams.at(c), s, eDof, 0, &cur, &strWhy, r, fitOpt);
            if (e != AsmErr::None) return fail(ctx, e, strWhy);
            std::vector<align::Axis3> vecRef;   // 20261011 ZJH 3 个求精轴位
            e = asmCalibRefinePlan(walk.vecCams.at(c).axisBase, cur.info.vBenchPlatform, s, def.platform, &vecRef, &strWhy);
            if (e != AsmErr::None) return fail(ctx, e, strWhy);
            // 20261012 ZJH A-2：这一轮的求精点动平台之前再核一遍（防御：转角同上面那组）
            if (!checkReach(vecRef, QCoreApplication::translate("AsmToolsCalib", "求精"), &strWhy)) return fail(ctx, AsmErr::Config, strWhy);
            std::vector<align::Vec2> vecImg;    // 20261011 ZJH 3 个像点
            std::vector<align::Axis3> vecAx;    // 20261012 ZJH Q9b-T1 3 步拍照时读回的轴位（读回口径的求精用）
            const QString strRefine = QCoreApplication::translate("AsmToolsCalib", "求精 %1").arg(walk.vecCams.at(c).strCamera);
            for (const align::Axis3& a : vecRef) {
                AsmCaptureResult cap;
                if (!step(a, QVector<AsmPosition>{vecTargets.at(c).pos}, strRefine, &cap, &eStep, &strStep)) return fail(ctx, eStep, strStep);
                vecImg.push_back(align::Vec2{cap.vecMarks.at(0).dX, cap.vecMarks.at(0).dY});
                vecAx.push_back(cap.axis);
            }
            walk.vecCams[c].vecRefine.push_back(vecImg);
            walk.vecCams[c].vecRefineAxes.push_back(vecAx);
        }
    }
    // 20261011 ZJH ⑤ 交给「标定求解」（本轮上下文）
    pRt->updateRound(nSeq, [&walk](AsmRound& rr) {
        rr.bCalibWalked = true;
        rr.calibWalk = walk;
    });
    return done(ctx, AsmErr::None, QString());
}

// ============================ 标定求解 ============================

QString AsmCalibSolveTool::typeName() const { return QLatin1String(kTypeCalibSolve); }
QString AsmCalibSolveTool::displayName() const { return QStringLiteral("标定求解"); }

const QVector<abi::ParamSpec>& AsmCalibSolveTool::paramSpecs() const {
    static const QVector<abi::ParamSpec> s_vec = {
        enumSpec("dof", QStringLiteral("H 自由度"), QStringLiteral("标定求解"), 0,
                 {QStringLiteral("自动"), QStringLiteral("相似（4）"), QStringLiteral("仿射（6）"), QStringLiteral("射影（8）")},
                 QStringLiteral("九点拟合 H 用的模型；自动 = 点数够就用射影（与 BV 同）"), abi::ParamTier::Expert),
        // 20261012 ZJH Q9b-T1 拟合口径（裁定 Q9b-R6）
        enumSpec("fitAxes", QStringLiteral("拟合用的轴位"), QStringLiteral("标定求解"), 0,
                 {QStringLiteral("自动"), QStringLiteral("命令步长"), QStringLiteral("读回轴位")},
                 QStringLiteral("自动 = 机械手平台用每步拍照前读回的轴位（重复性 ±10–20 µm 不混进 H），别的用命令步长；D 轴直线驱动不能用读回"),
                 abi::ParamTier::Expert),
    };
    return s_vec;
}

QVector<abi::FieldDesc> AsmCalibSolveTool::outputFields() const {
    return {listField("camera", QStringLiteral("相机"), QMetaType::QString, QString(), QStringLiteral("camera")),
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

bool AsmCalibSolveTool::applyParams(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet checked = params;   // 20261011 ZJH 副本上校验
    if (!abi::ParamSet::validate(paramSpecs(), checked, pErr)) return false;
    m_params = checked;
    return true;
}

abi::ToolStatus AsmCalibSolveTool::run(abi::ToolContext& ctx) {
    const std::shared_ptr<AsmRuntime> pRt = runtimeOf(ctx);   // 20261011 ZJH 本工位的服务
    if (!pRt) return abi::ToolStatus::ConfigError;
    const quint64 nSeq = ctx.pRun->nRunSeq;                   // 20261011 ZJH 轮次号
    AsmCapsuleScope capScope(*pRt, ctx, typeName(), m_params, outputFields());   // 20261011 ZJH Q2a-T7 收尾时交胶囊（算成了能重放）
    const AsmRound r = pRt->round(nSeq);                      // 20261011 ZJH 本轮上下文
    if (!r.bCalibWalked) return fail(ctx, AsmErr::CalibFailed, upstreamMissing(trunk::kCalibWalk));
    capScope.setInputs(asmCalibWalkFields(r.calibWalk));           // 20261011 ZJH 输入：各相机走了几点、求精几次、基准轴位
    const auto eDof = static_cast<align::HomographyDof>(m_params.value(QStringLiteral("dof")).toInt());   // 20261011 ZJH H 自由度
    // 20261012 ZJH Q9b-T1 拟合口径：自动按工位定义的平台构型定（机械手读回）
    const AssemblyDef defNow = pRt->def();   // 20261012 ZJH 定义（拷贝：平台构型与逻辑平台）
    AsmCalibFitOpt fitOpt;
    fitOpt.eFit = asmCalibFitResolve(m_params.value(QStringLiteral("fitAxes"), 0).toInt(), defNow.stage);
    fitOpt.plat = defNow.platform;
    const qint64 nNowMs = QDateTime::currentMSecsSinceEpoch();   // 20261011 ZJH 标定时刻（同一次标定各相机同一刻）
    QVector<AsmCalibCamResult> vec;                              // 20261011 ZJH 各相机的解
    int nRound = 0;   // 20261011 ZJH 子步序号（一台相机一个）
    for (const AsmCalibCamWalk& cw : r.calibWalk.vecCams) {
        const qint64 nT0 = foundation::nowUs();   // 20261011 ZJH 子步开始
        AsmCalibCamResult res;                    // 20261011 ZJH 这台相机的解
        QString strWhy;
        const AsmErr e = asmSolveCalibCam(cw, r.calibWalk.settings, eDof, nNowMs, &res, &strWhy, -1, fitOpt);
        // 20261011 ZJH 子步：相机名 + 一句话（阶段板卡片逐行显示它）
        pRt->noteSub(nSeq, ctx.strNode, AsmTraceSub{++nRound, cw.strCamera, nT0, foundation::nowUs() - nT0, e == AsmErr::None, e == AsmErr::None ? calibSummary(res) : strWhy});
        if (e != AsmErr::None) {
            asmPutFields(ctx, asmCalibSolveFields(vec));   // 20261011 ZJH 已算出的几台照样给
            return fail(ctx, e, strWhy);
        }
        vec.push_back(res);
    }
    asmPutFields(ctx, asmCalibSolveFields(vec));   // 20261011 ZJH 输出（与胶囊、重放同一套字段）
    capScope.setReplay(r);                               // 20261011 ZJH 重放从走位记录起算
    // 20261011 ZJH 交给「存标定」（评价 NG 只提示不拦：BV 同样不拦 PLC 回复）
    pRt->updateRound(nSeq, [&vec](AsmRound& rr) {
        rr.bCalibSolved = true;
        rr.vecCalib = vec;
    });
    return done(ctx, AsmErr::None, QString());
}

// ============================ 存标定 ============================

QString AsmCalibSaveTool::typeName() const { return QLatin1String(kTypeCalibSave); }
QString AsmCalibSaveTool::displayName() const { return QStringLiteral("存标定"); }

const QVector<abi::ParamSpec>& AsmCalibSaveTool::paramSpecs() const {
    static const QVector<abi::ParamSpec> s_vec = {
        boolSpec("targetFollowsObject", QStringLiteral("目标沿用对象标定"), QStringLiteral("存标定"), true,
                 QStringLiteral("同一台相机的目标标定照抄对象标定（目标与对象的 Mark 在同一高度时开着；不在同一高度要另标目标）")),
    };
    return s_vec;
}

QVector<abi::FieldDesc> AsmCalibSaveTool::outputFields() const {
    return {listField("key", QStringLiteral("已存"), QMetaType::QString, QString(), QStringLiteral("key")),
            field("invalidated", QStringLiteral("作废的目标 Mark"), QMetaType::Int),
            field(abi::kFieldOk, QStringLiteral("通过"), QMetaType::Bool), field("err", QStringLiteral("错误码"), QMetaType::Int)};
}

bool AsmCalibSaveTool::applyParams(const abi::ParamSet& params, QString* pErr) {
    abi::ParamSet checked = params;   // 20261011 ZJH 副本上校验
    if (!abi::ParamSet::validate(paramSpecs(), checked, pErr)) return false;
    m_params = checked;
    return true;
}

abi::ToolStatus AsmCalibSaveTool::run(abi::ToolContext& ctx) {
    const std::shared_ptr<AsmRuntime> pRt = runtimeOf(ctx);   // 20261011 ZJH 本工位的服务
    if (!pRt) return abi::ToolStatus::ConfigError;
    const quint64 nSeq = ctx.pRun->nRunSeq;                   // 20261011 ZJH 轮次号
    // 20261011 ZJH Q2a-T7 收尾时交胶囊（存了哪些键、作废了几个目标 Mark）；会改标定库，不能重放
    AsmCapsuleScope capScope(*pRt, ctx, typeName(), m_params, outputFields(), QCoreApplication::translate("AsmToolsCalib", "会改标定库"));
    const AsmRound r = pRt->round(nSeq);                      // 20261011 ZJH 本轮上下文
    if (!r.bCalibSolved) return fail(ctx, AsmErr::CalibFailed, upstreamMissing(trunk::kCalibSolve));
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
        const QString strKey = AsmCalibStore::keyOf(c.strCamera, eRole);
        align::CalibInfo old;                                 // 20261011 ZJH 改前那份
        const bool bHave = pRt->calib().calibFor(c.strCamera, eRole, &old);
        lstBefore << auditText(strKey, bHave, old);
        pRt->calib().setCalibFor(c.strCamera, eRole, c.info, c.extra);
        lstAfter << auditText(strKey, true, c.info);
        lstKeys << strKey;
        pRt->noteSub(nSeq, ctx.strNode, AsmTraceSub{++nRound, strKey, nT0, foundation::nowUs() - nT0, true, QCoreApplication::translate("AsmToolsCalib", "已存")});
    };
    for (const AsmCalibCamResult& c : r.vecCalib) {
        put(c, AsmRole::Object);   // 20261011 ZJH 对象：标的就是它
        // 20261011 ZJH 目标沿用对象：只给管着目标位置的相机写（BV FCCI 的做法）
        const bool bHasTarget = std::any_of(def.vecPositions.cbegin(), def.vecPositions.cend(),
                                            [&c](const AsmPosition& p) { return p.strCamera == c.strCamera && p.eRole == AsmRole::Target; });
        if (bFollow && bHasTarget) {
            put(c, AsmRole::Target);
            setTargetCams.insert(c.strCamera);
        }
    }
    // 20261011 ZJH 作废这些相机上目标位置的已存 Mark（标定换了，旧像点换出来的世界坐标不再可信——同 BV FCLB）
    QSet<int> setPoints;   // 20261011 ZJH 要作废的目标点号
    for (const AsmPosition& p : def.vecPositions) {
        if (p.eRole == AsmRole::Target && setTargetCams.contains(p.strCamera)) setPoints.insert(p.nPoint);
    }
    int nInvalidated = 0;   // 20261011 ZJH 作废了几个
    if (!setPoints.isEmpty()) {
        pRt->vars().update([&](AsmVarsData& d) {
            for (int n : setPoints) {
                auto it = d.mapTargets.find(n);
                if (it == d.mapTargets.end() || !it->bValid) continue;   // 20261011 ZJH 没拍过 / 已无效
                it->bValid = false;
                ++nInvalidated;
            }
        });
    }
    // 20261012 ZJH Q7-T4（设计 §6）：标定换了，当前品种的 EWMA 偏置是在旧标定下学的——归零、记审计、记子步。
    // 别的品种在读入时按标定时刻判（裁定 Q7-R6）。内存里的标定已经换上，落盘失败也一样归零
    AsmEwmaState ewmaOld;   // 20261012 ZJH 归零前（锁里取：与界面「清零」并发时只有一边记）
    const AsmEwmaState ewmaNow = pRt->vars().snapshot().ewma;   // 20261012 ZJH 先看一眼：没学过、也没有令牌的不碰（关着的工位文件不动）
    if (asmEwmaLearned(ewmaNow) || ewmaNow.bAimValid) {
        const qint64 nNowMs = QDateTime::currentMSecsSinceEpoch();    // 20261012 ZJH 归零时刻
        pRt->vars().update([&ewmaOld, nNowMs](AsmVarsData& d) {
            ewmaOld = d.ewma;
            if (asmEwmaLearned(d.ewma)) {
                d.ewma = asmEwmaResetState(AsmEwmaReset::Recalibrated, nNowMs);   // 20261012 ZJH 学过的整段归零、留「重新标定」的说明（落盘在一轮结束时）
            } else {
                // 20261012 ZJH Q7 评审 A-M2：没学过（B 还是零）——只作废旧标定下的瞄准令牌，最近一次 E 与上次的归零说明留着，不记审计
                d.ewma.bAimValid = false;
                d.ewma.poseAimBias = align::Pose();
            }
        });
    }
    if (asmEwmaLearned(ewmaOld)) {
        const qint64 nT0 = foundation::nowUs();   // 20261012 ZJH 子步开始
        // 20261012 ZJH Q7 评审 B-Q2：标定换了引起的归零是系统做的，审计记在「系统（重新标定）」头上
        asmEwmaAuditReset(pRt->station(), pRt->vars().product(), ewmaOld, QStringLiteral("清零（重新标定）"), QStringLiteral("系统（重新标定）"));   // i18n: skip（审计）
        pRt->noteSub(nSeq, ctx.strNode,
                     AsmTraceSub{++nRound, QCoreApplication::translate("AsmToolsCalib", "EWMA 偏置"), nT0, foundation::nowUs() - nT0, true,
                                 QCoreApplication::translate("AsmToolsCalib", "标定换了，归零（B = %1，%2 件）")
                                     .arg(asmEwmaBiasText(ewmaOld.poseBias))
                                     .arg(ewmaOld.nUpdates)});
    }
    ctx.table().setScalar(ctx.strNode, QStringLiteral("key"), lstKeys);
    ctx.table().setScalar(ctx.strNode, QStringLiteral("invalidated"), {nInvalidated});
    // 20261011 ZJH 落盘（内存里已换上：这一次开机照样用新的；落盘失败说清楚重启会丢）
    QString strErr;
    if (!pRt->calib().save(&strErr)) {
        return fail(ctx, AsmErr::Config, QCoreApplication::translate("AsmToolsCalib", "标定已换上，但落盘失败（%1）：重启之后会丢，要重标").arg(strErr));
    }
    foundation::Audit::record(QStringLiteral("装配标定/%1").arg(pRt->station()), lstBefore.join(QStringLiteral("；")), lstAfter.join(QStringLiteral("；")));   // i18n: skip（审计照旧中文）
    return done(ctx, AsmErr::None, QString());
}

}   // namespace quartz::assembly
