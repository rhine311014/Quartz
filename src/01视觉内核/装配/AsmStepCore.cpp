// 20261010 ZJH Q1-9 工步共用的拍照与按引擎变量计算（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §5.2、裁定 Q1-d）
#include "AsmStepCore.h"
#include "AsmSlots.h"         // 20261011 ZJH Q2a-T9：位置上的影响回复卡槽
#include "AsmTrunk.h"         // 20261011 ZJH Q2a-T3：计算段节点名（参数镜像的键）
#include "AlignPixelToPlatform.h"   // 20261013 ZJH Q9c-T3 料 Mark 像素 → 平台
#include "IPositionPort.h"    // align::IPositionPort / PosRequest / PosResult
#include "Clock.h"            // 20261013 ZJH Q10a-T3 foundation::nowUs：整拍耗时
#include "Logger.h"           // QZ_LOGW：落盘失败只记日志
#include <QCoreApplication>   // QCoreApplication::translate
#include <QDateTime>          // 拍照时刻
#include <algorithm>          // std::stable_sort

namespace quartz::assembly {

bool captureRole(AsmRuntime& rt, AsmRole eRole, AsmShot eShot, int nTimeoutMs, const std::atomic_bool& bStop, AsmCaptureResult* pOut) {
    // 20261012 ZJH Q9b-T2 标定点只在标定走位时拍；按它拍会把点 0 写进引擎变量（读盘时点号 < 1 整份拒）——防御：直接拒
    if (eRole == AsmRole::Calib) {
        AsmCaptureResult r;   // 20261012 ZJH 配置错
        r.eErr = AsmErr::Config;
        r.strErr = QCoreApplication::translate("AsmStepCore", "标定点只在标定走位时拍（生产拍照按目标 / 对象）");
        if (pOut) *pOut = r;
        return false;
    }
    const AssemblyDef def = rt.def();     // 20261010 ZJH 定义（拷贝：拍的过程中界面改表也不影响这一轮）
    // 20261010 ZJH 这个用途的位置，按点号升序（与计算的点序一致）
    QVector<AsmPosition> vecPos;
    for (const AsmPosition& p : def.vecPositions) {
        // 20261026 ZJH P2-g1（裁定 P2g-4）：目标+对象在拍对象那一拍一起拍（它拍的就是对象，进对象表）
        if (p.eRole == eRole || (eRole == AsmRole::Object && p.eRole == AsmRole::TargetRef)) vecPos.push_back(p);
    }
    std::stable_sort(vecPos.begin(), vecPos.end(), [](const AsmPosition& a, const AsmPosition& b) { return a.nPoint < b.nPoint; });
    // 20261026 ZJH P2-g1：表里只有目标+对象、没有目标位置时拍目标什么都不做（目标是基准，不用拍）——全流程、试跑照常往下走
    if (vecPos.isEmpty() && eRole == AsmRole::Target
        && std::any_of(def.vecPositions.cbegin(), def.vecPositions.cend(), [](const AsmPosition& p) { return p.eRole == AsmRole::TargetRef; })) {
        AsmCaptureResult r;   // 20261026 ZJH 空：一个都不用拍
        r.bAllOk = true;
        if (pOut) *pOut = r;
        return true;
    }
    if (vecPos.isEmpty()) {
        AsmCaptureResult r;   // 20261010 ZJH 没有位置：配置错
        r.eErr = AsmErr::Config;
        r.strErr = QCoreApplication::translate("AsmStepCore", "拍照位置表里没有%1位置").arg(roleText(eRole));
        if (pOut) *pOut = r;
        return false;
    }
    // 20261011 ZJH Q2a-T5 拍照本身挪进 capturePositions（标定走位也用它，但不写引擎变量）
    AsmCaptureResult r;   // 20261010 ZJH 结果
    const bool bOk = capturePositions(rt, vecPos, eShot, nTimeoutMs, bStop, &r);
    // 20261010 ZJH 进引擎变量：失败的点记为无效（旧的有效值留着会被下一次计算误用）；当前轴位也记下。端口 / 轴位都没拿到（一个都没拍）时不写
    if (!r.vecMarks.isEmpty()) {
        rt.vars().update([&](AsmVarsData& d) {
            // 20261013 ZJH Q9c-T3 料进 mapParts（原来「不是目标就是对象」：料的 Mark 会写进对象表，污染下一次计算）
            QMap<int, AsmMark>& map = eRole == AsmRole::Target ? d.mapTargets : eRole == AsmRole::Part ? d.mapParts : d.mapObjects;
            for (int i = 0; i < r.vecMarks.size(); ++i) map.insert(r.vecPoints.at(i), r.vecMarks.at(i));
            d.axisCurrent = r.axis;
        });
    } else if (!bOk) {
        // 20261013 ZJH Q9c 评审 A-S1：一个都没拍成（端口 / 轴位提前失败）——这个用途已有的 Mark 一律记无效（同上「失败的点记为无效」）。
        // 流程引擎对失败的前驱照跑后继：留着上一拍的有效值，同一轮的拾取求解会拿旧料示教、闭环对位会拿旧目标真走平台
        rt.vars().update([&](AsmVarsData& d) {
            QMap<int, AsmMark>& map = eRole == AsmRole::Target ? d.mapTargets : eRole == AsmRole::Part ? d.mapParts : d.mapObjects;
            for (const AsmPosition& p : vecPos) {
                const auto it = map.find(p.nPoint);   // 20261013 ZJH 这个位置上一拍的 Mark
                if (it != map.end()) it->bValid = false;
            }
        });
    }
    // 20261010 ZJH 不在这里落盘：一轮结束时运行时统一落一次（裁定 Q1-h；闭环里每轮拍照不各写一次盘）
    if (pOut) *pOut = r;   // 20261010 ZJH 交回
    return bOk;
}

bool capturePositions(AsmRuntime& rt, const QVector<AsmPosition>& vecPos, AsmShot eShot, int nTimeoutMs, const std::atomic_bool& bStop, AsmCaptureResult* pOut) {
    AsmCaptureResult r;   // 20261010 ZJH 结果
    // 20261010 ZJH 统一的失败出口
    auto finish = [&](AsmErr eErr, const QString& strErr) {
        r.eErr = eErr;
        r.strErr = strErr;
        if (pOut) *pOut = r;
        return false;
    };
    if (vecPos.isEmpty()) return finish(AsmErr::Config, QCoreApplication::translate("AsmStepCore", "没有要拍的位置"));
    align::IPositionPort* pPort = rt.positionPort();   // 20261010 ZJH 位置端口（组合根接的）
    if (!pPort) return finish(AsmErr::Config, QCoreApplication::translate("AsmStepCore", "装配工位没有接位置端口（没有经装配器装配）"));
    // 20261010 ZJH 拍照时的轴位：像素 → 平台要用（没有运动输出 = 平台不动，轴位按 0）
    align::Axis3 axis;
    if (IAsmMotion* pMotion = rt.motion()) {
        QString strAxisErr;
        if (!pMotion->currentAxis(&axis, &strAxisErr)) {
            return finish(AsmErr::CaptureFailed, QCoreApplication::translate("AsmStepCore", "读当前轴位失败：%1").arg(strAxisErr));
        }
    }
    r.axis = axis;
    // 20261010 ZJH 一次请求全部位置：端口按工位上膛、每台相机只触发一次，各位置工位并行定位
    const AssemblyDef def = rt.def();   // 20261011 ZJH Q2a-T9 卡槽表（拷贝：拍的过程中改表不影响这一拍）
    QVector<align::PosRequest> vecReq;
    for (int i = 0; i < vecPos.size(); ++i) {
        align::PosRequest q;
        q.nPosition = i;                                  // 20261010 ZJH 请求里的序号（结果同序）
        q.strStation = vecPos.at(i).strStation;           // 20261010 ZJH 位置工位
        q.strMarkNode = vecPos.at(i).strMarkNode;         // 20261010 ZJH 定位节点
        // 20261027 ZJH A2-a2b 找顶点：角度取它的朝向 dir（它的 angle 是两边夹角）
        if (vecPos.at(i).strLocator == QLatin1String(kAsmLocatorCorner)) q.strAngleKey = QStringLiteral("dir");
        // 20261011 ZJH Q2c-T9：带装配定义里的当前品种（同 BV 对位引擎 AlignEngineSnap 的口径）。端口只给声明了 product 参数的定位节点下发；
        // 节点没有按品种的模板时用顶层那份（BvRoughLocateTool 只在 hasProductSets 时按品种取）——不分品种的 Mark 收到品种号也无妨
        q.nProduct = def.nProduct;
        // 20261014 ZJH Q10c-T3 这个拍照阶段的采集序列（空 = 基本）与这个位置取的图（图像名 = 位置名，裁定 Q10c-R6）
        q.strAcqSequence = def.acqSequenceOf(eShot);
        q.strImage = vecPos.at(i).strName;
        // 20261011 ZJH Q2a-T9 挂了影响回复卡槽的位置（位置工位里才有拍照阶段节点）：临时下发这一拍的阶段，并要端口核这些卡槽的判定
        const QVector<AsmSlot> vecAffect = slotsAt(def, vecPos.at(i).strName, AsmSlotMode::Affect);
        if (!vecAffect.isEmpty()) {
            q.vecOverrides.push_back(align::PosOverride{slotnode::kShotPhase, QStringLiteral("phase"), static_cast<int>(eShot)});
            for (const AsmSlot& s : vecAffect) q.lstVerdictNodes << s.strName;
        }
        // 20261011 ZJH Q2a-T10 有只记录卡槽的位置：顺带上膛它的记录工位（同一帧、不等结果）。标定走位不记录（不是生产，十几拍全是噪声）。
        // 20261011 ZJH 评审 I6：只在这一拍真有卡槽要跑时上膛——阶段 1 跟拍目标 / 拍对象、阶段 4 跟复检；否则记录工位只空跑一遍定位、记一条什么都没检的 OK
        bool bRecordRuns = false;   // 20261011 ZJH 这一拍有没有只记录卡槽要跑
        for (const AsmSlot& s : slotsAt(def, vecPos.at(i).strName, AsmSlotMode::Record)) {
            // 20261013 ZJH Q9c-T3 拍料也是来料（阶段 1 卡槽照跑，裁定 Q9c-R12）
            const bool bStageRuns = s.nStage == 4 ? eShot == AsmShot::Recheck : (eShot == AsmShot::Target || eShot == AsmShot::Object || eShot == AsmShot::Pick);
            if (bStageRuns) bRecordRuns = true;
        }
        if (bRecordRuns) {
            align::PosSideRun side;
            side.strStation = recordStationName(rt.station(), vecPos.at(i).strName);   // 20261011 ZJH 记录工位名
            side.vecOverrides.push_back(align::PosOverride{slotnode::kShotPhase, QStringLiteral("phase"), static_cast<int>(eShot)});   // 20261011 ZJH 它的阶段门同样按这一拍放行
            q.vecSideRuns.push_back(side);
        }
        vecReq.push_back(q);
    }
    QVector<align::PosResult> vecRes;   // 20261010 ZJH 结果（同序）
    QString strPortErr;                 // 20261010 ZJH 端口的原因
    const qint64 nShotT0 = foundation::nowUs();   // 20261013 ZJH Q10a-T3 整拍起点
    const bool bAllSnapped = pPort->snapAndSearch(vecReq, &vecRes, bStop, nTimeoutMs, &strPortErr);
    r.nShotUs = foundation::nowUs() - nShotT0;    // 20261013 ZJH 整拍耗时
    qint64 nFrameMin = 0;   // 20261013 ZJH Q10a-T3 拿到帧的位置里最早的帧时刻（0 = 还没有）
    qint64 nFrameMax = 0;   // 20261013 ZJH 最晚的
    const qint64 nNowMs = QDateTime::currentMSecsSinceEpoch();   // 20261010 ZJH 拍照时刻
    for (int i = 0; i < vecPos.size(); ++i) {
        const align::PosResult* pRes = i < vecRes.size() ? &vecRes.at(i) : nullptr;   // 20261010 ZJH 这个位置的结果（端口没给就当失败）
        AsmMark m;
        m.bValid = pRes && pRes->bOk;
        if (pRes) {
            m.dX = pRes->dX;
            m.dY = pRes->dY;
            m.dAngle = pRes->dAngleDeg;
            m.dScore = pRes->dScore;
        }
        m.axis = axis;
        m.nTsMs = nNowMs;
        m.strPosition = vecPos.at(i).strName;
        m.strLocator = vecPos.at(i).strLocator;   // 20261027 ZJH A2 评审重要 7：记下这一拍的定位方式（换了定位方式，读进来时作废）
        r.vecMarks.push_back(m);
        // 20261013 ZJH Q10a-T3 节拍：被戳时刻、出帧时延（帧时刻 − 被戳；没帧或没戳 = −1），帧时刻的最早 / 最晚
        const qint64 nTrig = pRes ? pRes->nTrigUs : 0;       // 20261013 ZJH 被戳的时刻
        const qint64 nFrame = pRes ? pRes->nFrameTsUs : 0;   // 20261013 ZJH 帧到达主机的时刻
        r.vecTrigUs.push_back(nTrig);
        // 20261014 ZJH Q10a 评审 A-I3：帧早于被戳（同步线上别的触发源、或这根线上一拍的旧帧）记 0，不记成负数（−1 专指没拿到帧）
        r.vecLatencyUs.push_back(nTrig > 0 && nFrame > 0 ? std::max<qint64>(0, nFrame - nTrig) : -1);
        if (nFrame > 0) {
            nFrameMin = nFrameMin == 0 ? nFrame : std::min(nFrameMin, nFrame);
            nFrameMax = std::max(nFrameMax, nFrame);
        }
        r.vecPoints.push_back(vecPos.at(i).nPoint);
        r.lstPositions << vecPos.at(i).strName;
        if (!m.bValid) r.lstFailed << vecPos.at(i).strName;
        // 20261011 ZJH Q2a-T9 定位成了、卡槽判 NG：这个位置照样记无效（工件不合格，不拿它去算），说明里点名位置与卡槽
        if (pRes && !pRes->bOk && !pRes->strNgNode.isEmpty()) {
            const QString strDetail = pRes->strErr.isEmpty()
                                          ? QCoreApplication::translate("AsmStepCore", "卡槽「%1」判 NG").arg(pRes->strNgNode)
                                          : pRes->strErr;   // 20261011 ZJH 端口给的「卡槽「Y」判 NG：节点自己的原因」
            r.lstSlotNg << QCoreApplication::translate("AsmStepCore", "位置「%1」的%2").arg(vecPos.at(i).strName, strDetail);
        }
    }
    if (nFrameMin > 0) r.nSkewUs = nFrameMax - nFrameMin;   // 20261013 ZJH Q10a-T3 一拍偏差（只拿到一帧 = 0）
    r.bAllOk = bAllSnapped && r.lstFailed.isEmpty();
    if (!r.bAllOk) {
        const QString strSep = QCoreApplication::translate("AsmStepCore", "、");   // 20261011 ZJH 列举分隔
        // 20261010 ZJH 被停止打断记中止
        if (bStop.load()) {
            QString strWhy = QCoreApplication::translate("AsmStepCore", "%1没有定位成功").arg(r.lstFailed.join(strSep));
            if (!strPortErr.isEmpty()) strWhy += QStringLiteral("（") + strPortErr + QStringLiteral("）");   // i18n: skip（拼接端口原文）
            return finish(AsmErr::Aborted, strWhy);
        }
        // 20261011 ZJH Q2a-T9 定位没成的（卡槽判 NG 的那几个定位是成了的，不算在内）
        QStringList lstLost;
        for (int i = 0; i < r.lstPositions.size(); ++i) {
            const align::PosResult* pRes = i < vecRes.size() ? &vecRes.at(i) : nullptr;   // 20261011 ZJH 这个位置的结果
            const bool bSlotNg = pRes && !pRes->bOk && !pRes->strNgNode.isEmpty();         // 20261011 ZJH 是卡槽判 NG
            if (!r.vecMarks.at(i).bValid && !bSlotNg) lstLost << r.lstPositions.at(i);
        }
        // 20261011 ZJH 全是卡槽判 NG（帧都拿到了、定位都成了）：工件不合格——错误码「卡槽判 NG」，点名位置与卡槽
        if (lstLost.isEmpty() && bAllSnapped && !r.lstSlotNg.isEmpty()) {
            return finish(AsmErr::SlotNg, r.lstSlotNg.join(QCoreApplication::translate("AsmStepCore", "；")));
        }
        // 20261010 ZJH 拍照失败（点名没成的位置，端口的原因附后）；20261011 ZJH Q2a-T9 同一拍的卡槽 NG 也写进去（算不了，原因都给）
        QString strWhy = QCoreApplication::translate("AsmStepCore", "%1没有定位成功").arg((lstLost.isEmpty() ? r.lstFailed : lstLost).join(strSep));
        if (!strPortErr.isEmpty()) strWhy += QStringLiteral("（") + strPortErr + QStringLiteral("）");   // i18n: skip（拼接端口原文）
        if (!r.lstSlotNg.isEmpty()) strWhy += QCoreApplication::translate("AsmStepCore", "；") + r.lstSlotNg.join(QCoreApplication::translate("AsmStepCore", "；"));
        return finish(AsmErr::CaptureFailed, strWhy);
    }
    if (pOut) *pOut = r;   // 20261010 ZJH 全成
    return true;
}

AsmErr pipelineSettingsOf(AsmRuntime& rt, const AsmVarsData& v, AsmPipelineSettings* pOut, QString* pDetail) {
    const abi::ParamSet psComp = rt.nodeParams(trunk::kCompensate);    // 20261011 ZJH 补偿节点的参数（镜像）
    const abi::ParamSet psSolve = rt.nodeParams(trunk::kAlignSolve);   // 20261011 ZJH 求解节点的参数
    const abi::ParamSet psJudge = rt.nodeParams(trunk::kJudge);        // 20261011 ZJH 判定节点的参数
    AsmPipelineSettings s;   // 20261011 ZJH 结果
    // 20261011 ZJH ① 补偿：组号选补偿表里的一组（越界报配置错），其余开关照节点参数
    s.nGroup = psComp.value(QStringLiteral("group"), 0).toInt();
    if (s.nGroup < 0 || s.nGroup >= kAsmOffsetGroups) {
        if (pDetail) *pDetail = QCoreApplication::translate("AsmStepCore", "补偿组号 %1 越界（0–%2）").arg(s.nGroup).arg(kAsmOffsetGroups - 1);
        return AsmErr::Config;
    }
    s.comp.cur = v.offsetGroup(s.nGroup);                                                           // 20261011 ZJH 当前组的量
    s.comp.base = v.baseOffset;                                                                     // 20261011 ZJH 基础补偿
    s.comp.eCoord = static_cast<align::OffsetCoordType>(psComp.value(QStringLiteral("coord"), 0).toInt());   // 20261011 ZJH 坐标系
    s.comp.flags.bReverseX = psComp.value(QStringLiteral("revX"), false).toBool();                 // 20261011 ZJH 方向开关
    s.comp.flags.bReverseY = psComp.value(QStringLiteral("revY"), false).toBool();
    s.comp.flags.bReverseD = psComp.value(QStringLiteral("revD"), false).toBool();
    s.comp.flags.bSwapXY = psComp.value(QStringLiteral("swapXY"), false).toBool();
    s.comp.bTargetComp = psComp.value(QStringLiteral("targetComp"), false).toBool();               // 20261011 ZJH 目标补偿开关
    s.comp.vTarget = align::Vec2{v.targetOffset.dX, v.targetOffset.dY};                            // 20261011 ZJH 目标补偿量（引擎变量）
    s.comp.eight.bEnable = psComp.value(QStringLiteral("eightOn"), false).toBool();                // 20261011 ZJH 八字
    s.comp.eight.nMode = psComp.value(QStringLiteral("eightMode"), 0).toInt();
    s.comp.eight.dAngleDeg = psComp.value(QStringLiteral("eightDeg"), 0.0).toDouble();
    s.comp.nPositionMode = psComp.value(QStringLiteral("posMode"), 0).toInt();                     // 20261011 ZJH 对角模式
    s.comp.size.dObjectL1 = psComp.value(QStringLiteral("objL"), 0.0).toDouble();                  // 20261011 ZJH 对角补偿的产品尺寸
    s.comp.size.dObjectW1 = psComp.value(QStringLiteral("objW"), 0.0).toDouble();
    s.comp.size.dTargetL2 = psComp.value(QStringLiteral("tarL"), 0.0).toDouble();
    s.comp.size.dTargetW2 = psComp.value(QStringLiteral("tarW"), 0.0).toDouble();
    s.comp.size.dF1 = psComp.value(QStringLiteral("marginX"), 0.0).toDouble();
    s.comp.size.dF2 = psComp.value(QStringLiteral("marginY"), 0.0).toDouble();
    s.comp.size.bOffsetXYEnable = psComp.value(QStringLiteral("sizeXY"), false).toBool();
    // 20261012 ZJH Q7 ⑥ EWMA 偏置：设置取补偿节点「EWMA 偏置」一组，B 取引擎变量（按工位 × 品种存）；开关开才加
    s.ewma.bOn = psComp.value(QStringLiteral("ewmaOn"), false).toBool();
    s.ewma.dLambda = psComp.value(QStringLiteral("ewmaLambda"), 0.2).toDouble();
    s.ewma.dRangeMm = psComp.value(QStringLiteral("ewmaRangeMm"), 0.5).toDouble();
    s.ewma.dRangeDeg = psComp.value(QStringLiteral("ewmaRangeDeg"), 0.5).toDouble();
    s.ewma.dStepMm = psComp.value(QStringLiteral("ewmaStepMm"), 0.02).toDouble();
    s.ewma.dStepDeg = psComp.value(QStringLiteral("ewmaStepDeg"), 0.02).toDouble();
    s.ewma.dMaxMm = psComp.value(QStringLiteral("ewmaMaxMm"), 0.1).toDouble();
    s.ewma.dMaxDeg = psComp.value(QStringLiteral("ewmaMaxDeg"), 0.1).toDouble();
    s.ewma.bFullRecheck = psComp.value(QStringLiteral("ewmaFullRecheck"), false).toBool();   // 20261012 ZJH Q7 评审 A-I1：全流程的复检也学
    // 20261012 ZJH Q7 评审 A-I2：开着且设置合法才加（设置坏了「更新」当没开，施加也当没开，同一口径）；
    // B 逐轴截到当前的总量限幅——限幅改小当场生效，读盘读来的超大 B 也截住（复检经 computeFromVars 关掉）
    s.comp.bBias = s.ewma.bOn && asmEwmaSettingsValid(s.ewma, nullptr);
    s.comp.poseBias = asmEwmaClampBias(v.ewma.poseBias, s.ewma);
    // 20261011 ZJH ② 求解方法
    s.solve.nMethod = psSolve.value(QStringLiteral("method"), 0).toInt();
    // 20261011 ZJH ③ 判定：精度在判定节点，超限在工位定义
    s.judge.limit = rt.def().limits;
    s.judge.prec.dX = psJudge.value(QStringLiteral("precX"), 0.005).toDouble();
    s.judge.prec.dY = psJudge.value(QStringLiteral("precY"), 0.005).toDouble();
    s.judge.prec.dD = psJudge.value(QStringLiteral("precD"), 0.005).toDouble();
    if (pOut) *pOut = s;   // 20261011 ZJH 写出
    return AsmErr::None;   // 20261011 ZJH 成功
}

void noteComputeOutput(AsmRuntime& rt, const align::AlignOutputs& out) {
    rt.vars().update([&out](AsmVarsData& d) {
        d.bHasOutput = true;                 // 20261011 ZJH 算过
        d.axisOutput = out.axisAbsolute;     // 20261011 ZJH 最近一次 A（PLC 计算回复、界面都取它）
        d.poseProduct = out.poseProduct;     // 20261011 ZJH 最近一次 P
    });
}

AsmErr computeFromVars(AsmRuntime& rt, AsmComputeOut* pOut, QString* pDetail, AsmJudged* pJudged, bool bApplyBias) {
    const AsmVarsData v = rt.vars().snapshot();   // 20261011 ZJH 引擎变量（Mark、补偿表）
    AsmPipelineSettings set;                      // 20261011 ZJH 计算段参数（镜像）
    AsmErr e = pipelineSettingsOf(rt, v, &set, pDetail);
    if (e != AsmErr::None) return e;
    if (!bApplyBias) set.comp.bBias = false;      // 20261012 ZJH Q7：复检在「理想」位置上算残差（只剔 B，其余补偿照加）
    AsmComputeIn in;                              // 20261011 ZJH 像素→世界的输入
    e = computeInputOf(rt, v, &in, pDetail);
    if (e != AsmErr::None) return e;
    // 20261011 ZJH 五步（与计算段五个工步同一套函数、同一组参数）
    AsmWorldPoints world;
    e = asmPixelToWorld(in, &world, pDetail);
    if (e != AsmErr::None) return e;
    AsmCompensated comp;
    e = asmCompensate(world, set.comp, &comp, pDetail);
    if (e != AsmErr::None) return e;
    AsmSolved solved;
    e = asmSolve(world, comp, set.solve, &solved, pDetail);
    if (e != AsmErr::None) return e;
    AsmJudged judged;
    e = asmJudge(world, solved, set.judge, &judged, pDetail);
    if (e != AsmErr::None) return e;
    noteComputeOutput(rt, judged.out);   // 20261011 ZJH 写回引擎变量（落盘在一轮结束时）
    AsmComputeOut out;                   // 20261011 ZJH 交回
    out.out = judged.out;
    out.bOverrun = judged.bOverrun;
    out.nBranch = solved.nBranch;
    out.nPoints = solved.nPoints;
    out.poseProductRaw = solved.poseProduct;   // 20261012 ZJH Q7：原始产品偏差（复检的 E = −它）
    out.poseBiasUsed = comp.poseBiasUsed;      // 20261012 ZJH Q7 评审 A-I1：这一次扣掉的 B（闭环收敛时记进瞄准令牌）
    if (pOut) *pOut = out;
    if (pJudged) *pJudged = judged;
    return AsmErr::None;   // 20261011 ZJH 成功
}

void noteEwmaAim(AsmRuntime& rt, const align::Pose& poseBiasUsed) {
    const AsmVarsData v = rt.vars().snapshot();   // 20261012 ZJH 引擎变量（读开关要它）
    AsmPipelineSettings set;                      // 20261012 ZJH 计算段设置（含 EWMA 那一组）
    QString strWhy;                               // 20261012 ZJH 读不出设置：当没开（计算那一步已经报过）
    if (pipelineSettingsOf(rt, v, &set, &strWhy) != AsmErr::None || !set.ewma.bOn) return;   // 20261012 ZJH 没开：不碰引擎变量
    rt.vars().update([&poseBiasUsed](AsmVarsData& d) {
        d.ewma.bAimValid = true;              // 20261012 ZJH 记下令牌
        d.ewma.poseAimBias = poseBiasUsed;    // 20261012 ZJH 这一次扣的 B（复检从它起学）
    });
}

AsmErr asmPartFrameOf(AsmRuntime& rt, const AssemblyDef& def, const AsmVarsData& v, AsmPickFrame* pFrame, QVector<align::CoordPos>* pAbs, align::Axis3* pAxisShot,
                      QString* pDetail) {
    // 20261013 ZJH 料位置按 Mark 序号升序（与校验口径一致：1 个用 1，2 个用 1、2）
    QVector<AsmPosition> vecParts;
    for (const AsmPosition& p : def.vecPositions) {
        if (p.eRole == AsmRole::Part) vecParts.push_back(p);
    }
    std::stable_sort(vecParts.begin(), vecParts.end(), [](const AsmPosition& a, const AsmPosition& b) { return a.nPoint < b.nPoint; });
    if (vecParts.isEmpty()) {
        if (pDetail) *pDetail = QCoreApplication::translate("AsmStepCore", "拍照位置表里没有料位置");
        return AsmErr::Config;
    }
    QVector<align::CoordPos> vecAbs;   // 20261013 ZJH 各料 Mark 的绝对坐标
    align::Axis3 axisShot;             // 20261013 ZJH 拍料时的轴位（一次拍全部料，取最后一个）
    for (const AsmPosition& p : vecParts) {
        const auto it = v.mapParts.constFind(p.nPoint);   // 20261013 ZJH 这一拍的料 Mark
        if (it == v.mapParts.cend() || !it.value().bValid) {
            if (pDetail) *pDetail = QCoreApplication::translate("AsmStepCore", "料位置「%1」（Mark%2）没有定位成功的 Mark").arg(p.strName).arg(p.nPoint);
            return AsmErr::MissingMarks;
        }
        const AsmMark& m = it.value();
        align::CalibInfo calib;   // 20261013 ZJH 这个位置那份标定（料按相机的生产用途取，裁定 Q9c-R19）
        // 20261014 ZJH Q10b-T3 按这个位置的安装方式取（标定记录的安装方式对不上 = 没标）
        if (!rt.calib().calibFor(p.strCamera, asmCalibRoleOf(def, p), &calib, p.eMount) || !calib.bValid) {
            if (pDetail) {
                *pDetail = QCoreApplication::translate("AsmStepCore", "料位置「%1」没有有效标定（相机「%2」；只拍料的相机用标定点标）").arg(p.strName, p.strCamera);
            }
            return AsmErr::NoCalib;
        }
        align::CoordPos img;   // 20261013 ZJH 像点；标定带镜像时图里的角度先取反（同像素转世界的口径）
        img.vPos = align::Vec2{m.dX, m.dY};
        img.dAngle = asmCalibMirrored(calib) ? -m.dAngle : m.dAngle;
        align::CoordPos pos;   // 20261013 ZJH 平台坐标（相对此刻旋转中心）
        // 20261014 ZJH Q10b-T3 按这个位置的相机安装换算（眼在手上的转角项由换算补上；绝对坐标照旧 + s⊙a）
        const align::AlignStatus e = align::imageToPlatform(calib, asmPlatformFor(def, p), align::CalibMarkPatternMode::Traditional, img, m.axis, &pos);
        if (e != align::AlignStatus::Ok) {
            if (pDetail) *pDetail = QCoreApplication::translate("AsmStepCore", "料位置「%1」像素换平台失败").arg(p.strName);
            return AsmErr::ComputeFailed;
        }
        vecAbs.push_back(asmPartAbs(pos, m.axis, def.platform.sign));   // 20261013 ZJH 绝对坐标（与拍照轴位无关）
        axisShot = m.axis;
    }
    AsmPickFrame f;   // 20261013 ZJH 料坐标系
    const AsmErr eF = asmPickFrame(vecAbs, &f, pDetail);
    if (eF != AsmErr::None) return eF;
    if (pFrame) *pFrame = f;
    if (pAbs) *pAbs = vecAbs;
    if (pAxisShot) *pAxisShot = axisShot;
    return AsmErr::None;   // 20261013 ZJH 成功
}

AsmErr computeInputOf(AsmRuntime& rt, const AsmVarsData& v, AsmComputeIn* pIn, QString* pDetail) {
    const AssemblyDef def = rt.def();                 // 20261010 ZJH 定义
    AsmComputeIn in;                                  // 20261010 ZJH 计算输入
    in.plat = def.platform;
    in.limit = def.limits;
    // 20261010 ZJH 按点号升序拼两侧（一点一对，缺的位置 / 没拍过的点交给计算核心点名）
    for (int nPoint : def.points()) {
        // 20261026 ZJH P2-g1（裁定 P2g-4）：目标+对象自己成的点——对象那侧是它拍的 Mark（对象那份标定），目标那侧是基准
        //（同一台相机、同一份标定、取对象那一拍的轴位：固定相机下基准就是世界里的一个定点，偏差 = 对象 − 基准）
        if (const AsmPosition* pRef = def.position(AsmRole::TargetRef, nPoint)) {
            AsmRefPose ref;   // 20261026 ZJH 这个品种下的基准（20261027 ZJH 评审重要 1：按位置工位名、核相机）
            if (!asmRefOf(*pRef, v, &ref)) {
                if (pDetail) *pDetail = QCoreApplication::translate("AsmStepCore", "位置「%1」还没设基准：在向导第 4 步（产品 Mark）设为基准").arg(pRef->strName);
                return AsmErr::NoReference;
            }
            AsmPointIn obj;   // 20261026 ZJH 对象那侧
            obj.nPoint = nPoint;
            obj.strPosition = pRef->strName;
            const auto it = v.mapObjects.constFind(nPoint);
            if (it != v.mapObjects.cend() && it.value().bSpent) {   // 20261026 ZJH P2-g2 上一件对位用过了
                if (pDetail) *pDetail = QCoreApplication::translate("AsmStepCore", "位置「%1」的 Mark 上一件对位已经用过（每件要重拍）：先拍对象").arg(pRef->strName);
                return AsmErr::MissingMarks;
            }
            if (it != v.mapObjects.cend()) {
                obj.bValid = it.value().bValid;
                obj.img.vPos = align::Vec2{it.value().dX, it.value().dY};
                obj.img.dAngle = it.value().dAngle;
                obj.axis = it.value().axis;
            }
            if (!rt.calib().calibFor(pRef->strCamera, AsmRole::Object, &obj.calib, pRef->eMount)) obj.calib.bValid = false;
            obj.eCam = asmCamTypeOf(pRef->eMount);
            AsmPointIn tar = obj;   // 20261026 ZJH 目标那侧：同一台相机、同一份标定、同一拍的轴位
            tar.bValid = true;      // 20261026 ZJH 基准总是有的（上面判过）
            tar.img.vPos = align::Vec2{ref.dX, ref.dY};
            tar.img.dAngle = ref.dDeg;
            in.vecTargets.push_back(tar);
            in.vecObjects.push_back(obj);
            continue;
        }
        for (AsmRole eRole : {AsmRole::Target, AsmRole::Object}) {
            const AsmPosition* pPos = def.position(eRole, nPoint);   // 20261010 ZJH 这一侧的位置
            if (!pPos) {
                if (pDetail) *pDetail = QCoreApplication::translate("AsmStepCore", "点 %1 缺%2位置").arg(nPoint).arg(roleText(eRole));
                return AsmErr::Config;
            }
            AsmPointIn pt;
            pt.nPoint = nPoint;
            pt.strPosition = pPos->strName;
            const QMap<int, AsmMark>& map = (eRole == AsmRole::Target) ? v.mapTargets : v.mapObjects;   // 20261010 ZJH 这一侧的 Mark
            const auto it = map.constFind(nPoint);
            if (it != map.cend() && it.value().bSpent) {   // 20261026 ZJH P2-g2 用过了：点名、说先拍哪个（不当成「没定位成功」）
                if (pDetail) {
                    *pDetail = eRole == AsmRole::Target
                                   ? QCoreApplication::translate("AsmStepCore", "位置「%1」的 Mark 上一件已经用过（目标每次拍）：先拍目标").arg(pPos->strName)
                                   : QCoreApplication::translate("AsmStepCore", "位置「%1」的 Mark 上一件对位已经用过（每件要重拍）：先拍对象").arg(pPos->strName);
                }
                return AsmErr::MissingMarks;
            }
            if (it != map.cend()) {
                pt.bValid = it.value().bValid;
                pt.img.vPos = align::Vec2{it.value().dX, it.value().dY};
                pt.img.dAngle = it.value().dAngle;
                pt.axis = it.value().axis;
            }
            // 20261010 ZJH 没标定：计算核心报「没有有效标定」；20261011 ZJH Q2a-T4 按这个位置的相机与用途取（位置改名 / 互换名字不丢不串）
            // 20261014 ZJH Q10b-T3 按这个位置的安装方式取标定（对不上 = 没标），换算按它的相机安装
            if (!rt.calib().calibFor(pPos->strCamera, pPos->eRole, &pt.calib, pPos->eMount)) pt.calib.bValid = false;
            pt.eCam = asmCamTypeOf(pPos->eMount);
            (eRole == AsmRole::Target ? in.vecTargets : in.vecObjects).push_back(pt);
        }
    }
    if (pIn) *pIn = in;    // 20261011 ZJH 写出
    return AsmErr::None;   // 20261011 ZJH 成功
}

void asmSpendMarks(AsmRuntime& rt, bool bAligned, bool bRechecked) {
    const AssemblyDef def = rt.def();   // 20261026 ZJH 定义（拷贝）
    QVector<int> vecTargetPoints;       // 20261026 ZJH 这一回要作废的「每次拍」目标点
    if (bRechecked || (bAligned && !def.hasRecheck())) {
        for (const AsmPosition& p : def.vecPositions) {
            if (p.eRole == AsmRole::Target && p.bTargetEvery) vecTargetPoints << p.nPoint;
        }
    }
    const bool bObjects = (bAligned || bRechecked) && def.bObjectOnce;   // 20261026 ZJH 对象：对位之后、复检之后（这一件做完：复检重拍的那一份也作废）
    if (!bObjects && vecTargetPoints.isEmpty()) return;  // 20261026 ZJH 没有要作废的：不碰引擎变量（老方案逐字节不变）
    rt.vars().update([&](AsmVarsData& d) {
        if (bObjects) {
            for (AsmMark& m : d.mapObjects) m.bSpent = true;   // 20261026 ZJH 全部对象（含目标+对象）
        }
        for (int nPoint : vecTargetPoints) {
            const auto it = d.mapTargets.find(nPoint);
            if (it != d.mapTargets.end()) it->bSpent = true;
        }
    });
}

bool asmReferenceFromLastShot(const AssemblyDef& def, const AsmVarsData& v, const QString& strPosition, align::Pose* pOut, QString* pWhy) {
    const AsmPosition* pPos = def.positionNamed(strPosition);   // 20261026 ZJH 这个位置
    if (!pPos || pPos->eRole != AsmRole::TargetRef) {
        if (pWhy) *pWhy = QCoreApplication::translate("AsmStepCore", "「%1」不是目标+对象位置").arg(strPosition);
        return false;
    }
    const auto it = v.mapObjects.constFind(pPos->nPoint);   // 20261026 ZJH 它最近一拍（进对象表）
    if (it == v.mapObjects.cend() || !it.value().bValid) {
        if (pWhy) *pWhy = QCoreApplication::translate("AsmStepCore", "位置「%1」还没拍到定位成功的 Mark：先把件放好、拍一次对象").arg(strPosition);
        return false;
    }
    if (pOut) *pOut = align::Pose{it.value().dX, it.value().dY, it.value().dAngle};   // 20261026 ZJH 像素、度
    return true;
}

bool asmRefOf(const AsmPosition& pos, const AsmVarsData& v, AsmRefPose* pOut) {
    const auto it = v.mapRefs.constFind(pos.strStation);   // 20261027 ZJH 按位置工位名（改名不变）
    // 20261027 ZJH 没设 / 换了相机 / 换了定位方式（A2-a2b：Mark 位姿与顶点位姿不是一个口径）
    if (it == v.mapRefs.cend() || it.value().strCamera != pos.strCamera || it.value().strLocator != pos.strLocator) return false;
    if (pOut) *pOut = it.value();
    return true;
}

QString asmMissingReference(const AssemblyDef& def, const AsmVarsData& v) {
    for (const AsmPosition& p : def.vecPositions) {
        if (p.eRole == AsmRole::TargetRef && !asmRefOf(p, v, nullptr)) return p.strName;   // 20261026 ZJH 位置表顺序第一个
    }
    return QString();   // 20261026 ZJH 都设了
}

}   // namespace quartz::assembly
