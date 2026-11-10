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

// 20261031 ZJH 按用途拍：选出这个用途的位置并行拍，结果写进引擎变量对应的 Mark 表
bool captureRole(AsmRuntime& rt, AsmRole eRole, AsmShot eShot, int nTimeoutMs, const std::atomic_bool& bStop, AsmCaptureResult* pOut) {
    // 20261012 ZJH Q9b-T2 标定点只在标定走位时拍；按它拍会把点 0 写进引擎变量（读盘时点号 < 1 整份拒）——防御：直接拒
    if (eRole == AsmRole::Calib) {
        AsmCaptureResult r;   // 20261012 ZJH 配置错
        r.eErr = AsmErr::Config;  // 20261031 ZJH 配置错
        r.strErr = QCoreApplication::translate("AsmStepCore", "标定点只在标定走位时拍（生产拍照按目标 / 对象）");  // 20261031 ZJH 说明标定点不走生产拍照
        if (pOut) *pOut = r;      // 20261031 ZJH 交回结果
        return false;             // 20261031 ZJH 拍不了
    }
    const AssemblyDef def = rt.def();     // 20261010 ZJH 定义（拷贝：拍的过程中界面改表也不影响这一轮）
    // 20261010 ZJH 这个用途的位置，按点号升序（与计算的点序一致）
    QVector<AsmPosition> vecPos;
    // 20261031 ZJH 挑出这个用途的位置
    for (const AsmPosition& p : def.vecPositions) {
        // 20261026 ZJH P2-g1（裁定 P2g-4）：目标+对象在拍对象那一拍一起拍（它拍的就是对象，进对象表）
        if (p.eRole == eRole || (eRole == AsmRole::Object && p.eRole == AsmRole::TargetRef)) vecPos.push_back(p);
    }
    // 20261031 ZJH 按点号升序，稳定排序保持表内原序
    std::stable_sort(vecPos.begin(), vecPos.end(), [](const AsmPosition& a, const AsmPosition& b) { return a.nPoint < b.nPoint; });
    // 20261026 ZJH P2-g1：表里只有目标+对象、没有目标位置时拍目标什么都不做（目标是基准，不用拍）——全流程、试跑照常往下走
    if (vecPos.isEmpty() && eRole == AsmRole::Target
        && std::any_of(def.vecPositions.cbegin(), def.vecPositions.cend(), [](const AsmPosition& p) { return p.eRole == AsmRole::TargetRef; })) {
        AsmCaptureResult r;   // 20261026 ZJH 空：一个都不用拍
        r.bAllOk = true;      // 20261031 ZJH 当作全成
        if (pOut) *pOut = r;  // 20261031 ZJH 交回空结果
        return true;          // 20261031 ZJH 不用拍也算成
    }
    if (vecPos.isEmpty()) {   // 20261031 ZJH 这个用途一个位置都没有
        AsmCaptureResult r;   // 20261010 ZJH 没有位置：配置错
        r.eErr = AsmErr::Config;  // 20261031 ZJH 配置错
        r.strErr = QCoreApplication::translate("AsmStepCore", "拍照位置表里没有%1位置").arg(roleText(eRole));  // 20261031 ZJH 点名用途
        if (pOut) *pOut = r;      // 20261031 ZJH 交回结果
        return false;             // 20261031 ZJH 拍不了
    }
    // 20261011 ZJH Q2a-T5 拍照本身挪进 capturePositions（标定走位也用它，但不写引擎变量）
    AsmCaptureResult r;   // 20261010 ZJH 结果
    const bool bOk = capturePositions(rt, vecPos, eShot, nTimeoutMs, bStop, &r);  // 20261031 ZJH 并行拍这些位置
    // 20261010 ZJH 进引擎变量：失败的点记为无效（旧的有效值留着会被下一次计算误用）；当前轴位也记下。端口 / 轴位都没拿到（一个都没拍）时不写
    if (!r.vecMarks.isEmpty()) {
        rt.vars().update([&](AsmVarsData& d) {  // 20261031 ZJH 有结果就写进引擎变量（锁内）
            // 20261013 ZJH Q9c-T3 料进 mapParts（原来「不是目标就是对象」：料的 Mark 会写进对象表，污染下一次计算）
            QMap<int, AsmMark>& map = eRole == AsmRole::Target ? d.mapTargets : eRole == AsmRole::Part ? d.mapParts : d.mapObjects;
            for (int i = 0; i < r.vecMarks.size(); ++i) map.insert(r.vecPoints.at(i), r.vecMarks.at(i));  // 20261031 ZJH 逐点写进 Mark 表，失败的点也写（记为无效）
            d.axisCurrent = r.axis;  // 20261031 ZJH 记下拍照时的轴位
        });
    } else if (!bOk) {               // 20261031 ZJH 一个都没拍成且失败
        // 20261013 ZJH Q9c 评审 A-S1：一个都没拍成（端口 / 轴位提前失败）——这个用途已有的 Mark 一律记无效（同上「失败的点记为无效」）。
        // 流程引擎对失败的前驱照跑后继：留着上一拍的有效值，同一轮的拾取求解会拿旧料示教、闭环对位会拿旧目标真走平台
        rt.vars().update([&](AsmVarsData& d) {
            QMap<int, AsmMark>& map = eRole == AsmRole::Target ? d.mapTargets : eRole == AsmRole::Part ? d.mapParts : d.mapObjects;  // 20261031 ZJH 按用途选 Mark 表
            for (const AsmPosition& p : vecPos) {     // 20261031 ZJH 逐个位置作废上一拍的 Mark
                const auto it = map.find(p.nPoint);   // 20261013 ZJH 这个位置上一拍的 Mark
                if (it != map.end()) it->bValid = false;  // 20261031 ZJH 有就记为无效
            }
        });
    }
    // 20261010 ZJH 不在这里落盘：一轮结束时运行时统一落一次（裁定 Q1-h；闭环里每轮拍照不各写一次盘）
    if (pOut) *pOut = r;   // 20261010 ZJH 交回
    return bOk;            // 20261031 ZJH 交回全成与否
}

// 20261031 ZJH 拍一组位置：读轴位、组请求交位置端口一次拍完，逐位置整理 Mark、节拍与卡槽判定
bool capturePositions(AsmRuntime& rt, const QVector<AsmPosition>& vecPos, AsmShot eShot, int nTimeoutMs, const std::atomic_bool& bStop, AsmCaptureResult* pOut) {
    AsmCaptureResult r;   // 20261010 ZJH 结果
    // 20261010 ZJH 统一的失败出口
    auto finish = [&](AsmErr eErr, const QString& strErr) {
        r.eErr = eErr;    // 20261031 ZJH 错误码
        r.strErr = strErr;  // 20261031 ZJH 原因
        if (pOut) *pOut = r;  // 20261031 ZJH 交回部分结果
        return false;         // 20261031 ZJH 拍不成
    };
    if (vecPos.isEmpty()) return finish(AsmErr::Config, QCoreApplication::translate("AsmStepCore", "没有要拍的位置"));  // 20261031 ZJH 没有位置
    align::IPositionPort* pPort = rt.positionPort();   // 20261010 ZJH 位置端口（组合根接的）
    if (!pPort) return finish(AsmErr::Config, QCoreApplication::translate("AsmStepCore", "装配工位没有接位置端口（没有经装配器装配）"));  // 20261031 ZJH 没有位置端口
    // 20261010 ZJH 拍照时的轴位：像素 → 平台要用（没有运动输出 = 平台不动，轴位按 0）
    align::Axis3 axis;
    if (IAsmMotion* pMotion = rt.motion()) {  // 20261031 ZJH 有运动输出才读轴位
        QString strAxisErr;                   // 20261031 ZJH 读轴失败的原因
        if (!pMotion->currentAxis(&axis, &strAxisErr)) {  // 20261031 ZJH 读当前轴位
            return finish(AsmErr::CaptureFailed, QCoreApplication::translate("AsmStepCore", "读当前轴位失败：%1").arg(strAxisErr));  // 20261031 ZJH 读不到：拍照失败
        }
    }
    r.axis = axis;                      // 20261031 ZJH 记下拍照时的轴位
    // 20261010 ZJH 一次请求全部位置：端口按工位上膛、每台相机只触发一次，各位置工位并行定位
    const AssemblyDef def = rt.def();   // 20261011 ZJH Q2a-T9 卡槽表（拷贝：拍的过程中改表不影响这一拍）
    QVector<align::PosRequest> vecReq;  // 20261031 ZJH 发给端口的请求
    // 20261031 ZJH 每个位置一条请求，序号与位置同序
    for (int i = 0; i < vecPos.size(); ++i) {
        align::PosRequest q;            // 20261031 ZJH 一个位置的请求
        q.nPosition = i;                                  // 20261010 ZJH 请求里的序号（结果同序）
        q.strStation = vecPos.at(i).strStation;           // 20261010 ZJH 位置工位
        q.strMarkNode = vecPos.at(i).strMarkNode;         // 20261010 ZJH 定位节点
        // 20261027 ZJH A2-a2b 找顶点：角度取它的朝向 dir（它的 angle 是两边夹角）
        if (vecPos.at(i).strLocator == QLatin1String(kAsmLocatorCorner)) q.strAngleKey = QStringLiteral("dir");
        // 20261014 ZJH Q10c-T3 这个拍照阶段的采集序列（空 = 基本）与这个位置取的图（图像名 = 位置名，裁定 Q10c-R6）
        q.strAcqSequence = def.acqSequenceOf(eShot);
        q.strImage = vecPos.at(i).strName;  // 20261031 ZJH 取图名 = 位置名
        // 20261011 ZJH Q2a-T9 挂了影响回复卡槽的位置（位置工位里才有拍照阶段节点）：临时下发这一拍的阶段，并要端口核这些卡槽的判定
        const QVector<AsmSlot> vecAffect = slotsAt(def, vecPos.at(i).strName, AsmSlotMode::Affect);
        if (!vecAffect.isEmpty()) {         // 20261031 ZJH 这个位置挂了影响回复的卡槽
            q.vecOverrides.push_back(align::PosOverride{slotnode::kShotPhase, QStringLiteral("phase"), static_cast<int>(eShot)});  // 20261031 ZJH 临时下发这一拍的阶段
            for (const AsmSlot& s : vecAffect) q.lstVerdictNodes << s.strName;  // 20261031 ZJH 要端口核这些卡槽节点的判定
        }
        // 20261011 ZJH Q2a-T10 有只记录卡槽的位置：顺带上膛它的记录工位（同一帧、不等结果）。标定走位不记录（不是生产，十几拍全是噪声）。
        // 20261011 ZJH 评审 I6：只在这一拍真有卡槽要跑时上膛——阶段 1 跟拍目标 / 拍对象、阶段 4 跟复检；否则记录工位只空跑一遍定位、记一条什么都没检的 OK
        bool bRecordRuns = false;   // 20261011 ZJH 这一拍有没有只记录卡槽要跑
        // 20261031 ZJH 看只记录卡槽里有没有这一拍要跑的
        for (const AsmSlot& s : slotsAt(def, vecPos.at(i).strName, AsmSlotMode::Record)) {
            // 20261013 ZJH Q9c-T3 拍料也是来料（阶段 1 卡槽照跑，裁定 Q9c-R12）
            const bool bStageRuns = s.nStage == 4 ? eShot == AsmShot::Recheck : (eShot == AsmShot::Target || eShot == AsmShot::Object || eShot == AsmShot::Pick);
            if (bStageRuns) bRecordRuns = true;  // 20261031 ZJH 有要跑的
        }
        if (bRecordRuns) {                       // 20261031 ZJH 这一拍记录工位要跑
            align::PosSideRun side;              // 20261031 ZJH 顺带上膛的记录工位
            side.strStation = recordStationName(rt.station(), vecPos.at(i).strName);   // 20261011 ZJH 记录工位名
            side.vecOverrides.push_back(align::PosOverride{slotnode::kShotPhase, QStringLiteral("phase"), static_cast<int>(eShot)});   // 20261011 ZJH 它的阶段门同样按这一拍放行
            q.vecSideRuns.push_back(side);       // 20261031 ZJH 挂到这条请求上
        }
        vecReq.push_back(q);            // 20261031 ZJH 收下这条请求
    }
    QVector<align::PosResult> vecRes;   // 20261010 ZJH 结果（同序）
    QString strPortErr;                 // 20261010 ZJH 端口的原因
    const qint64 nShotT0 = foundation::nowUs();   // 20261013 ZJH Q10a-T3 整拍起点
    const bool bAllSnapped = pPort->snapAndSearch(vecReq, &vecRes, bStop, nTimeoutMs, &strPortErr);  // 20261031 ZJH 一次上膛、触发、并行定位，等最慢的
    r.nShotUs = foundation::nowUs() - nShotT0;    // 20261013 ZJH 整拍耗时
    qint64 nFrameMin = 0;   // 20261013 ZJH Q10a-T3 拿到帧的位置里最早的帧时刻（0 = 还没有）
    qint64 nFrameMax = 0;   // 20261013 ZJH 最晚的
    const qint64 nNowMs = QDateTime::currentMSecsSinceEpoch();   // 20261010 ZJH 拍照时刻
    // 20261031 ZJH 逐个位置整理结果
    for (int i = 0; i < vecPos.size(); ++i) {
        const align::PosResult* pRes = i < vecRes.size() ? &vecRes.at(i) : nullptr;   // 20261010 ZJH 这个位置的结果（端口没给就当失败）
        AsmMark m;  // 20261031 ZJH 这个位置的 Mark
        m.bValid = pRes && pRes->bOk;  // 20261031 ZJH 端口给了结果且定位成了
        if (pRes) {                    // 20261031 ZJH 有结果才取数
            m.dX = pRes->dX;           // 20261031 ZJH 像素 x
            m.dY = pRes->dY;           // 20261031 ZJH 像素 y
            m.dAngle = pRes->dAngleDeg;  // 20261031 ZJH 角度
            m.dScore = pRes->dScore;     // 20261031 ZJH 匹配分数
        }
        m.axis = axis;                   // 20261031 ZJH 拍照时的轴位
        m.nTsMs = nNowMs;                // 20261031 ZJH 拍照时刻（毫秒）
        m.strPosition = vecPos.at(i).strName;     // 20261031 ZJH 位置名
        m.strLocator = vecPos.at(i).strLocator;   // 20261027 ZJH A2 评审重要 7：记下这一拍的定位方式（换了定位方式，读进来时作废）
        r.vecMarks.push_back(m);                  // 20261031 ZJH 收下这个 Mark
        // 20261013 ZJH Q10a-T3 节拍：被戳时刻、出帧时延（帧时刻 − 被戳；没帧或没戳 = −1），帧时刻的最早 / 最晚
        const qint64 nTrig = pRes ? pRes->nTrigUs : 0;       // 20261013 ZJH 被戳的时刻
        const qint64 nFrame = pRes ? pRes->nFrameTsUs : 0;   // 20261013 ZJH 帧到达主机的时刻
        r.vecTrigUs.push_back(nTrig);                        // 20261031 ZJH 被戳时刻
        // 20261014 ZJH Q10a 评审 A-I3：帧早于被戳（同步线上别的触发源、或这根线上一拍的旧帧）记 0，不记成负数（−1 专指没拿到帧）
        r.vecLatencyUs.push_back(nTrig > 0 && nFrame > 0 ? std::max<qint64>(0, nFrame - nTrig) : -1);
        if (nFrame > 0) {  // 20261031 ZJH 拿到帧才计入帧时刻范围
            nFrameMin = nFrameMin == 0 ? nFrame : std::min(nFrameMin, nFrame);  // 20261031 ZJH 最早帧时刻
            nFrameMax = std::max(nFrameMax, nFrame);  // 20261031 ZJH 最晚帧时刻
        }
        r.vecPoints.push_back(vecPos.at(i).nPoint);   // 20261031 ZJH 点号
        r.lstPositions << vecPos.at(i).strName;       // 20261031 ZJH 位置名
        if (!m.bValid) r.lstFailed << vecPos.at(i).strName;  // 20261031 ZJH 没成的位置
        // 20261011 ZJH Q2a-T9 定位成了、卡槽判 NG：这个位置照样记无效（工件不合格，不拿它去算），说明里点名位置与卡槽
        if (pRes && !pRes->bOk && !pRes->strNgNode.isEmpty()) {
            const QString strDetail = pRes->strErr.isEmpty()  // 20261031 ZJH 卡槽判 NG 的说明：端口没给就自己拼
                                          ? QCoreApplication::translate("AsmStepCore", "卡槽「%1」判 NG").arg(pRes->strNgNode)
                                          : pRes->strErr;   // 20261011 ZJH 端口给的「卡槽「Y」判 NG：节点自己的原因」
            r.lstSlotNg << QCoreApplication::translate("AsmStepCore", "位置「%1」的%2").arg(vecPos.at(i).strName, strDetail);  // 20261031 ZJH 记下位置与卡槽判 NG
        }
    }
    if (nFrameMin > 0) r.nSkewUs = nFrameMax - nFrameMin;   // 20261013 ZJH Q10a-T3 一拍偏差（只拿到一帧 = 0）
    r.bAllOk = bAllSnapped && r.lstFailed.isEmpty();        // 20261031 ZJH 帧全拿到且每个位置都成才算全成
    if (!r.bAllOk) {  // 20261031 ZJH 有没成的
        const QString strSep = QCoreApplication::translate("AsmStepCore", "、");   // 20261011 ZJH 列举分隔
        // 20261010 ZJH 被停止打断记中止
        if (bStop.load()) {
            QString strWhy = QCoreApplication::translate("AsmStepCore", "%1没有定位成功").arg(r.lstFailed.join(strSep));  // 20261031 ZJH 点名没成的位置
            if (!strPortErr.isEmpty()) strWhy += QStringLiteral("（") + strPortErr + QStringLiteral("）");   // i18n: skip（拼接端口原文）
            return finish(AsmErr::Aborted, strWhy);  // 20261031 ZJH 被叫停：中止
        }
        // 20261011 ZJH Q2a-T9 定位没成的（卡槽判 NG 的那几个定位是成了的，不算在内）
        QStringList lstLost;  // 20261031 ZJH 真正定位没成的位置
        for (int i = 0; i < r.lstPositions.size(); ++i) {  // 20261031 ZJH 逐个位置筛
            const align::PosResult* pRes = i < vecRes.size() ? &vecRes.at(i) : nullptr;   // 20261011 ZJH 这个位置的结果
            const bool bSlotNg = pRes && !pRes->bOk && !pRes->strNgNode.isEmpty();         // 20261011 ZJH 是卡槽判 NG
            if (!r.vecMarks.at(i).bValid && !bSlotNg) lstLost << r.lstPositions.at(i);     // 20261031 ZJH 无效且不是卡槽判 NG
        }
        // 20261011 ZJH 全是卡槽判 NG（帧都拿到了、定位都成了）：工件不合格——错误码「卡槽判 NG」，点名位置与卡槽
        if (lstLost.isEmpty() && bAllSnapped && !r.lstSlotNg.isEmpty()) {
            return finish(AsmErr::SlotNg, r.lstSlotNg.join(QCoreApplication::translate("AsmStepCore", "；")));  // 20261031 ZJH 卡槽判 NG：点名位置与卡槽
        }
        // 20261010 ZJH 拍照失败（点名没成的位置，端口的原因附后）；20261011 ZJH Q2a-T9 同一拍的卡槽 NG 也写进去（算不了，原因都给）
        QString strWhy = QCoreApplication::translate("AsmStepCore", "%1没有定位成功").arg((lstLost.isEmpty() ? r.lstFailed : lstLost).join(strSep));
        if (!strPortErr.isEmpty()) strWhy += QStringLiteral("（") + strPortErr + QStringLiteral("）");   // i18n: skip（拼接端口原文）
        // 20261109 ZJH 对位 Mark 工具链（设计 §5「失败要追到链上那个工具」）：帧拿到了、定位没成的位置，把端口给的原因带上
        //（原来只写「目标1没有定位成功」：Mark 没找到 / 链上哪个工具没成都看不到，现场只能逐个点开查）
        QStringList lstReason;   // 20261109 ZJH 「位置：原因」
        for (int i = 0; i < vecPos.size() && i < vecRes.size(); ++i) {
            const align::PosResult& res = vecRes.at(i);   // 20261109 ZJH 这个位置的结果
            if (res.eSnap != align::PosSnapStatus::Ok || res.bOk || !res.strNgNode.isEmpty() || res.strErr.isEmpty()) continue;   // 20261109 ZJH 只要「拿到帧、没定位成」的
            lstReason << QCoreApplication::translate("AsmStepCore", "%1：%2").arg(vecPos.at(i).strName, res.strErr);
        }
        if (!lstReason.isEmpty()) strWhy += QStringLiteral("（") + lstReason.join(QCoreApplication::translate("AsmStepCore", "；")) + QStringLiteral("）");   // i18n: skip（括号拼接）
        if (!r.lstSlotNg.isEmpty()) strWhy += QCoreApplication::translate("AsmStepCore", "；") + r.lstSlotNg.join(QCoreApplication::translate("AsmStepCore", "；"));  // 20261031 ZJH 附上卡槽判 NG 的说明
        return finish(AsmErr::CaptureFailed, strWhy);  // 20261031 ZJH 拍照失败
    }
    if (pOut) *pOut = r;   // 20261010 ZJH 全成
    return true;           // 20261031 ZJH 全成
}

// 20261031 ZJH 取计算段参数：补偿、求解、判定都从节点参数镜像读，补偿量与偏置从引擎变量读
AsmErr pipelineSettingsOf(AsmRuntime& rt, const AsmVarsData& v, AsmPipelineSettings* pOut, QString* pDetail) {
    const abi::ParamSet psComp = rt.nodeParams(trunk::kCompensate);    // 20261011 ZJH 补偿节点的参数（镜像）
    const abi::ParamSet psSolve = rt.nodeParams(trunk::kAlignSolve);   // 20261011 ZJH 求解节点的参数
    const abi::ParamSet psJudge = rt.nodeParams(trunk::kJudge);        // 20261011 ZJH 判定节点的参数
    AsmPipelineSettings s;   // 20261011 ZJH 结果
    // 20261011 ZJH ① 补偿：组号选补偿表里的一组（越界报配置错），其余开关照节点参数
    s.nGroup = psComp.value(QStringLiteral("group"), 0).toInt();
    if (s.nGroup < 0 || s.nGroup >= kAsmOffsetGroups) {  // 20261031 ZJH 组号越界
        if (pDetail) *pDetail = QCoreApplication::translate("AsmStepCore", "补偿组号 %1 越界（0–%2）").arg(s.nGroup).arg(kAsmOffsetGroups - 1);  // 20261031 ZJH 点名组号与范围
        return AsmErr::Config;  // 20261031 ZJH 配置错
    }
    s.comp.cur = v.offsetGroup(s.nGroup);                                                           // 20261011 ZJH 当前组的量
    s.comp.base = v.baseOffset;                                                                     // 20261011 ZJH 基础补偿
    s.comp.eCoord = static_cast<align::OffsetCoordType>(psComp.value(QStringLiteral("coord"), 0).toInt());   // 20261011 ZJH 坐标系
    s.comp.flags.bReverseX = psComp.value(QStringLiteral("revX"), false).toBool();                 // 20261011 ZJH 方向开关
    s.comp.flags.bReverseY = psComp.value(QStringLiteral("revY"), false).toBool();                 // 20261031 ZJH Y 取反
    s.comp.flags.bReverseD = psComp.value(QStringLiteral("revD"), false).toBool();                 // 20261031 ZJH 角度取反
    s.comp.flags.bSwapXY = psComp.value(QStringLiteral("swapXY"), false).toBool();                 // 20261031 ZJH X、Y 对调
    s.comp.bTargetComp = psComp.value(QStringLiteral("targetComp"), false).toBool();               // 20261011 ZJH 目标补偿开关
    s.comp.vTarget = align::Vec2{v.targetOffset.dX, v.targetOffset.dY};                            // 20261011 ZJH 目标补偿量（引擎变量）
    s.comp.eight.bEnable = psComp.value(QStringLiteral("eightOn"), false).toBool();                // 20261011 ZJH 八字
    s.comp.eight.nMode = psComp.value(QStringLiteral("eightMode"), 0).toInt();                     // 20261031 ZJH 八字方式：0 顺八字，其余逆八字
    s.comp.eight.dAngleDeg = psComp.value(QStringLiteral("eightDeg"), 0.0).toDouble();             // 20261031 ZJH 八字角
    s.comp.nPositionMode = psComp.value(QStringLiteral("posMode"), 0).toInt();                     // 20261011 ZJH 对角模式
    s.comp.size.dObjectL1 = psComp.value(QStringLiteral("objL"), 0.0).toDouble();                  // 20261011 ZJH 对角补偿的产品尺寸
    s.comp.size.dObjectW1 = psComp.value(QStringLiteral("objW"), 0.0).toDouble();                  // 20261031 ZJH 对象宽
    s.comp.size.dTargetL2 = psComp.value(QStringLiteral("tarL"), 0.0).toDouble();                  // 20261031 ZJH 目标长
    s.comp.size.dTargetW2 = psComp.value(QStringLiteral("tarW"), 0.0).toDouble();                  // 20261031 ZJH 目标宽
    s.comp.size.dF1 = psComp.value(QStringLiteral("marginX"), 0.0).toDouble();                     // 20261031 ZJH X 边距
    s.comp.size.dF2 = psComp.value(QStringLiteral("marginY"), 0.0).toDouble();                     // 20261031 ZJH Y 边距
    s.comp.size.bOffsetXYEnable = psComp.value(QStringLiteral("sizeXY"), false).toBool();          // 20261031 ZJH 叠尺寸差开关
    // 20261012 ZJH Q7 ⑥ EWMA 偏置：设置取补偿节点「EWMA 偏置」一组，B 取引擎变量（按工位 × 品种存）；开关开才加
    s.ewma.bOn = psComp.value(QStringLiteral("ewmaOn"), false).toBool();
    s.ewma.dLambda = psComp.value(QStringLiteral("ewmaLambda"), 0.2).toDouble();                   // 20261031 ZJH 学习率
    s.ewma.dRangeMm = psComp.value(QStringLiteral("ewmaRangeMm"), 0.5).toDouble();                 // 20261031 ZJH 合理范围 XY
    s.ewma.dRangeDeg = psComp.value(QStringLiteral("ewmaRangeDeg"), 0.5).toDouble();               // 20261031 ZJH 合理范围 D
    s.ewma.dStepMm = psComp.value(QStringLiteral("ewmaStepMm"), 0.02).toDouble();                  // 20261031 ZJH 单次限幅 XY
    s.ewma.dStepDeg = psComp.value(QStringLiteral("ewmaStepDeg"), 0.02).toDouble();                // 20261031 ZJH 单次限幅 D
    s.ewma.dMaxMm = psComp.value(QStringLiteral("ewmaMaxMm"), 0.1).toDouble();                     // 20261031 ZJH 总量限幅 XY
    s.ewma.dMaxDeg = psComp.value(QStringLiteral("ewmaMaxDeg"), 0.1).toDouble();             // 20261031 ZJH 总量限幅 D
    s.ewma.bFullRecheck = psComp.value(QStringLiteral("ewmaFullRecheck"), false).toBool();   // 20261012 ZJH Q7 评审 A-I1：全流程的复检也学
    // 20261012 ZJH Q7 评审 A-I2：开着且设置合法才加（设置坏了「更新」当没开，施加也当没开，同一口径）；
    // B 逐轴截到当前的总量限幅——限幅改小当场生效，读盘读来的超大 B 也截住（复检经 computeFromVars 关掉）
    s.comp.bBias = s.ewma.bOn && asmEwmaSettingsValid(s.ewma, nullptr);
    s.comp.poseBias = asmEwmaClampBias(v.ewma.poseBias, s.ewma);  // 20261031 ZJH B 截到当前总量限幅
    // 20261011 ZJH ② 求解方法
    s.solve.nMethod = psSolve.value(QStringLiteral("method"), 0).toInt();
    // 20261011 ZJH ③ 判定：精度在判定节点，超限在工位定义
    s.judge.limit = rt.def().limits;
    s.judge.prec.dX = psJudge.value(QStringLiteral("precX"), 0.005).toDouble();  // 20261031 ZJH 精度 X
    s.judge.prec.dY = psJudge.value(QStringLiteral("precY"), 0.005).toDouble();  // 20261031 ZJH 精度 Y
    s.judge.prec.dD = psJudge.value(QStringLiteral("precD"), 0.005).toDouble();  // 20261031 ZJH 精度 D
    if (pOut) *pOut = s;   // 20261011 ZJH 写出
    return AsmErr::None;   // 20261011 ZJH 成功
}

// 20261031 ZJH 把最近一次计算的轴位与产品偏差写回引擎变量
void noteComputeOutput(AsmRuntime& rt, const align::AlignOutputs& out) {
    rt.vars().update([&out](AsmVarsData& d) {  // 20261031 ZJH 在引擎变量的锁里写
        d.bHasOutput = true;                 // 20261011 ZJH 算过
        d.axisOutput = out.axisAbsolute;     // 20261011 ZJH 最近一次 A（PLC 计算回复、界面都取它）
        d.poseProduct = out.poseProduct;     // 20261011 ZJH 最近一次 P
    });
}

// 20261031 ZJH 按引擎变量算一次完整对位：取参数与输入，依次像素转世界、补偿、求解、判定
AsmErr computeFromVars(AsmRuntime& rt, AsmComputeOut* pOut, QString* pDetail, AsmJudged* pJudged, bool bApplyBias) {
    const AsmVarsData v = rt.vars().snapshot();   // 20261011 ZJH 引擎变量（Mark、补偿表）
    AsmPipelineSettings set;                      // 20261011 ZJH 计算段参数（镜像）
    AsmErr e = pipelineSettingsOf(rt, v, &set, pDetail);  // 20261031 ZJH 取计算段参数
    if (e != AsmErr::None) return e;              // 20261031 ZJH 取不到：原样报
    if (!bApplyBias) set.comp.bBias = false;      // 20261012 ZJH Q7：复检在「理想」位置上算残差（只剔 B，其余补偿照加）
    AsmComputeIn in;                              // 20261011 ZJH 像素→世界的输入
    e = computeInputOf(rt, v, &in, pDetail);      // 20261031 ZJH 取 Mark 与标定
    if (e != AsmErr::None) return e;              // 20261031 ZJH 取不全：原样报
    // 20261011 ZJH 五步（与计算段五个工步同一套函数、同一组参数）
    AsmWorldPoints world;  // 20261031 ZJH 世界点
    e = asmPixelToWorld(in, &world, pDetail);     // 20261031 ZJH 像素转世界
    if (e != AsmErr::None) return e;              // 20261031 ZJH 失败：原样报
    AsmCompensated comp;   // 20261031 ZJH 补偿后的点
    e = asmCompensate(world, set.comp, &comp, pDetail);  // 20261031 ZJH 补偿
    if (e != AsmErr::None) return e;                     // 20261031 ZJH 失败：原样报
    AsmSolved solved;      // 20261031 ZJH 求解结果
    e = asmSolve(world, comp, set.solve, &solved, pDetail);  // 20261031 ZJH 求解
    if (e != AsmErr::None) return e;                     // 20261031 ZJH 失败：原样报
    AsmJudged judged;                    // 20261031 ZJH 判定结果
    e = asmJudge(world, solved, set.judge, &judged, pDetail);  // 20261031 ZJH 判定
    if (e != AsmErr::None) return e;     // 20261031 ZJH 失败：原样报
    noteComputeOutput(rt, judged.out);   // 20261011 ZJH 写回引擎变量（落盘在一轮结束时）
    AsmComputeOut out;                   // 20261011 ZJH 交回
    out.out = judged.out;                // 20261031 ZJH 对位输出
    out.bOverrun = judged.bOverrun;      // 20261031 ZJH 是否超限
    out.nBranch = solved.nBranch;        // 20261031 ZJH 求解分支
    out.nPoints = solved.nPoints;              // 20261031 ZJH 点数
    out.poseProductRaw = solved.poseProduct;   // 20261012 ZJH Q7：原始产品偏差（复检的 E = −它）
    out.poseBiasUsed = comp.poseBiasUsed;      // 20261012 ZJH Q7 评审 A-I1：这一次扣掉的 B（闭环收敛时记进瞄准令牌）
    if (pOut) *pOut = out;                     // 20261031 ZJH 交回计算结果
    if (pJudged) *pJudged = judged;            // 20261031 ZJH 交回判定
    return AsmErr::None;   // 20261011 ZJH 成功
}

// 20261031 ZJH 记瞄准令牌：开着 EWMA 时记下这次扣的偏置，供贴合后的复检用一次
void noteEwmaAim(AsmRuntime& rt, const align::Pose& poseBiasUsed) {
    const AsmVarsData v = rt.vars().snapshot();   // 20261012 ZJH 引擎变量（读开关要它）
    AsmPipelineSettings set;                      // 20261012 ZJH 计算段设置（含 EWMA 那一组）
    QString strWhy;                               // 20261012 ZJH 读不出设置：当没开（计算那一步已经报过）
    if (pipelineSettingsOf(rt, v, &set, &strWhy) != AsmErr::None || !set.ewma.bOn) return;   // 20261012 ZJH 没开：不碰引擎变量
    rt.vars().update([&poseBiasUsed](AsmVarsData& d) {  // 20261031 ZJH 锁内写令牌
        d.ewma.bAimValid = true;              // 20261012 ZJH 记下令牌
        d.ewma.poseAimBias = poseBiasUsed;    // 20261012 ZJH 这一次扣的 B（复检从它起学）
    });
}

// 20261031 ZJH 由料 Mark 求料坐标系：逐个料位置换成绝对坐标，再拼出原点与朝向
AsmErr asmPartFrameOf(AsmRuntime& rt, const AssemblyDef& def, const AsmVarsData& v, AsmPickFrame* pFrame, QVector<align::CoordPos>* pAbs, align::Axis3* pAxisShot,
                      QString* pDetail) {
    // 20261013 ZJH 料位置按 Mark 序号升序（与校验口径一致：1 个用 1，2 个用 1、2）
    QVector<AsmPosition> vecParts;
    // 20261031 ZJH 挑出料位置
    for (const AsmPosition& p : def.vecPositions) {
        if (p.eRole == AsmRole::Part) vecParts.push_back(p);  // 20261031 ZJH 用途是料
    }
    std::stable_sort(vecParts.begin(), vecParts.end(), [](const AsmPosition& a, const AsmPosition& b) { return a.nPoint < b.nPoint; });  // 20261031 ZJH 按 Mark 序号升序
    if (vecParts.isEmpty()) {  // 20261031 ZJH 一个料位置都没有
        if (pDetail) *pDetail = QCoreApplication::translate("AsmStepCore", "拍照位置表里没有料位置");  // 20261031 ZJH 说明原因
        return AsmErr::Config;         // 20261031 ZJH 配置错
    }
    QVector<align::CoordPos> vecAbs;   // 20261013 ZJH 各料 Mark 的绝对坐标
    align::Axis3 axisShot;             // 20261013 ZJH 拍料时的轴位（一次拍全部料，取最后一个）
    // 20261031 ZJH 逐个料位置换算
    for (const AsmPosition& p : vecParts) {
        const auto it = v.mapParts.constFind(p.nPoint);   // 20261013 ZJH 这一拍的料 Mark
        if (it == v.mapParts.cend() || !it.value().bValid) {  // 20261031 ZJH 没拍到或没定位成
            if (pDetail) *pDetail = QCoreApplication::translate("AsmStepCore", "料位置「%1」（Mark%2）没有定位成功的 Mark").arg(p.strName).arg(p.nPoint);  // 20261031 ZJH 点名位置与 Mark 序号
            return AsmErr::MissingMarks;                      // 20261031 ZJH 缺 Mark
        }
        const AsmMark& m = it.value();                        // 20261031 ZJH 这一拍的料 Mark
        align::CalibInfo calib;   // 20261013 ZJH 这个位置那份标定（料按相机的生产用途取，裁定 Q9c-R19）
        // 20261014 ZJH Q10b-T3 按这个位置的安装方式取（标定记录的安装方式对不上 = 没标）
        if (!rt.calib().calibFor(p.strCamera, asmCalibRoleOf(def, p), &calib, p.eMount) || !calib.bValid) {
            if (pDetail) {        // 20261031 ZJH 调用方要原因才写
                *pDetail = QCoreApplication::translate("AsmStepCore", "料位置「%1」没有有效标定（相机「%2」；只拍料的相机用标定点标）").arg(p.strName, p.strCamera);  // 20261031 ZJH 点名位置与相机
            }
            return AsmErr::NoCalib;  // 20261031 ZJH 没有标定
        }
        align::CoordPos img;   // 20261013 ZJH 像点；标定带镜像时图里的角度先取反（同像素转世界的口径）
        img.vPos = align::Vec2{m.dX, m.dY};  // 20261031 ZJH 像素位置
        img.dAngle = asmCalibMirrored(calib) ? -m.dAngle : m.dAngle;  // 20261031 ZJH 镜像标定时角度取反
        align::CoordPos pos;   // 20261013 ZJH 平台坐标（相对此刻旋转中心）
        // 20261014 ZJH Q10b-T3 按这个位置的相机安装换算（眼在手上的转角项由换算补上；绝对坐标照旧 + s⊙a）
        const align::AlignStatus e = align::imageToPlatform(calib, asmPlatformFor(def, p), align::CalibMarkPatternMode::Traditional, img, m.axis, &pos);
        if (e != align::AlignStatus::Ok) {  // 20261031 ZJH 换不成
            if (pDetail) *pDetail = QCoreApplication::translate("AsmStepCore", "料位置「%1」像素换平台失败").arg(p.strName);  // 20261031 ZJH 点名位置
            return AsmErr::ComputeFailed;   // 20261031 ZJH 计算失败
        }
        vecAbs.push_back(asmPartAbs(pos, m.axis, def.platform.sign));   // 20261013 ZJH 绝对坐标（与拍照轴位无关）
        axisShot = m.axis;                  // 20261031 ZJH 记下拍料时的轴位
    }
    AsmPickFrame f;   // 20261013 ZJH 料坐标系
    const AsmErr eF = asmPickFrame(vecAbs, &f, pDetail);  // 20261031 ZJH 由各绝对坐标拼料坐标系
    if (eF != AsmErr::None) return eF;                    // 20261031 ZJH 拼不成：原样报
    if (pFrame) *pFrame = f;  // 20261031 ZJH 交回料坐标系
    if (pAbs) *pAbs = vecAbs;  // 20261031 ZJH 交回各绝对坐标
    if (pAxisShot) *pAxisShot = axisShot;                 // 20261031 ZJH 交回拍料时的轴位
    return AsmErr::None;   // 20261013 ZJH 成功
}

// 20261031 ZJH 组计算输入：按点号拼目标与对象两侧的 Mark、标定与轴位
AsmErr computeInputOf(AsmRuntime& rt, const AsmVarsData& v, AsmComputeIn* pIn, QString* pDetail) {
    const AssemblyDef def = rt.def();                 // 20261010 ZJH 定义
    AsmComputeIn in;                                  // 20261010 ZJH 计算输入
    in.plat = def.platform;  // 20261031 ZJH 平台参数
    in.limit = def.limits;   // 20261031 ZJH 超限门限（mm、度，工位定义里的）
    // 20261010 ZJH 按点号升序拼两侧（一点一对，缺的位置 / 没拍过的点交给计算核心点名）
    // 20261031 ZJH 逐个点号
    for (int nPoint : def.points()) {
        // 20261026 ZJH P2-g1（裁定 P2g-4）：目标+对象自己成的点——对象那侧是它拍的 Mark（对象那份标定），目标那侧是基准
        //（同一台相机、同一份标定、取对象那一拍的轴位：固定相机下基准就是世界里的一个定点，偏差 = 对象 − 基准）
        if (const AsmPosition* pRef = def.position(AsmRole::TargetRef, nPoint)) {
            AsmRefPose ref;   // 20261026 ZJH 这个品种下的基准（20261027 ZJH 评审重要 1：按位置工位名、核相机）
            if (!asmRefOf(*pRef, v, &ref)) {  // 20261031 ZJH 这个品种没设基准
                if (pDetail) *pDetail = QCoreApplication::translate("AsmStepCore", "位置「%1」还没设基准：调机态点阶段板「拍照定位·对象」卡片，在检查器「基准」里设").arg(pRef->strName);  // 20261031 ZJH 点名位置
                return AsmErr::NoReference;   // 20261031 ZJH 没设基准
            }
            AsmPointIn obj;   // 20261026 ZJH 对象那侧
            obj.nPoint = nPoint;              // 20261031 ZJH 点号
            obj.strPosition = pRef->strName;  // 20261031 ZJH 位置名
            const auto it = v.mapObjects.constFind(nPoint);         // 20261031 ZJH 对象表里这个点的 Mark
            if (it != v.mapObjects.cend() && it.value().bSpent) {   // 20261026 ZJH P2-g2 上一件对位用过了
                if (pDetail) *pDetail = QCoreApplication::translate("AsmStepCore", "位置「%1」的 Mark 上一件对位已经用过（每件要重拍）：先拍对象").arg(pRef->strName);  // 20261031 ZJH 点名位置，提示先拍对象
                return AsmErr::MissingMarks;                        // 20261031 ZJH 缺 Mark
            }
            if (it != v.mapObjects.cend()) {                        // 20261031 ZJH 有这个点的 Mark 就取数
                obj.bValid = it.value().bValid;                     // 20261031 ZJH 有效与否
                obj.img.vPos = align::Vec2{it.value().dX, it.value().dY};  // 20261031 ZJH 像素位置
                obj.img.dAngle = it.value().dAngle;                        // 20261031 ZJH 角度
                obj.axis = it.value().axis;  // 20261031 ZJH 拍照时的轴位
            }
            if (!rt.calib().calibFor(pRef->strCamera, AsmRole::Object, &obj.calib, pRef->eMount)) obj.calib.bValid = false;  // 20261031 ZJH 取对象那份标定，取不到记为无效
            obj.eCam = asmCamTypeOf(pRef->eMount);  // 20261031 ZJH 相机安装方式
            AsmPointIn tar = obj;   // 20261026 ZJH 目标那侧：同一台相机、同一份标定、同一拍的轴位
            tar.bValid = true;      // 20261026 ZJH 基准总是有的（上面判过）
            tar.img.vPos = align::Vec2{ref.dX, ref.dY};  // 20261031 ZJH 基准像素位置
            tar.img.dAngle = ref.dDeg;                   // 20261031 ZJH 基准角度
            in.vecTargets.push_back(tar);                // 20261031 ZJH 目标侧收下
            in.vecObjects.push_back(obj);                // 20261031 ZJH 对象侧收下
            continue;
        }
        // 20261031 ZJH 普通点：目标、对象两侧各取一次
        for (AsmRole eRole : {AsmRole::Target, AsmRole::Object}) {
            const AsmPosition* pPos = def.position(eRole, nPoint);   // 20261010 ZJH 这一侧的位置
            if (!pPos) {  // 20261031 ZJH 这一侧没有位置
                if (pDetail) *pDetail = QCoreApplication::translate("AsmStepCore", "点 %1 缺%2位置").arg(nPoint).arg(roleText(eRole));  // 20261031 ZJH 点名点号与用途
                return AsmErr::Config;  // 20261031 ZJH 配置错
            }
            AsmPointIn pt;              // 20261031 ZJH 这一侧的输入
            pt.nPoint = nPoint;         // 20261031 ZJH 点号
            pt.strPosition = pPos->strName;                // 20261031 ZJH 位置名
            const QMap<int, AsmMark>& map = (eRole == AsmRole::Target) ? v.mapTargets : v.mapObjects;   // 20261010 ZJH 这一侧的 Mark
            const auto it = map.constFind(nPoint);         // 20261031 ZJH 这个点的 Mark
            if (it != map.cend() && it.value().bSpent) {   // 20261026 ZJH P2-g2 用过了：点名、说先拍哪个（不当成「没定位成功」）
                if (pDetail) {  // 20261031 ZJH 调用方要原因才写
                    *pDetail = eRole == AsmRole::Target    // 20261031 ZJH 按用途给提示
                                   ? QCoreApplication::translate("AsmStepCore", "位置「%1」的 Mark 上一件已经用过（目标每次拍）：先拍目标").arg(pPos->strName)
                                   : QCoreApplication::translate("AsmStepCore", "位置「%1」的 Mark 上一件对位已经用过（每件要重拍）：先拍对象").arg(pPos->strName);
                }
                return AsmErr::MissingMarks;  // 20261031 ZJH 缺 Mark
            }
            if (it != map.cend()) {           // 20261031 ZJH 有这个点的 Mark 就取数
                pt.bValid = it.value().bValid;  // 20261031 ZJH 有效与否
                pt.img.vPos = align::Vec2{it.value().dX, it.value().dY};  // 20261031 ZJH 像素位置
                pt.img.dAngle = it.value().dAngle;                        // 20261031 ZJH 角度
                pt.axis = it.value().axis;      // 20261031 ZJH 拍照时的轴位
            }
            // 20261010 ZJH 没标定：计算核心报「没有有效标定」；20261011 ZJH Q2a-T4 按这个位置的相机与用途取（位置改名 / 互换名字不丢不串）
            // 20261014 ZJH Q10b-T3 按这个位置的安装方式取标定（对不上 = 没标），换算按它的相机安装
            if (!rt.calib().calibFor(pPos->strCamera, pPos->eRole, &pt.calib, pPos->eMount)) pt.calib.bValid = false;
            pt.eCam = asmCamTypeOf(pPos->eMount);  // 20261031 ZJH 相机安装方式
            (eRole == AsmRole::Target ? in.vecTargets : in.vecObjects).push_back(pt);  // 20261031 ZJH 按用途放进对应一侧
        }
    }
    if (pIn) *pIn = in;    // 20261011 ZJH 写出
    return AsmErr::None;   // 20261011 ZJH 成功
}

// 20261031 ZJH 作废用过的 Mark：对位或复检之后，按设置把对象与「每次拍」的目标记为用过
void asmSpendMarks(AsmRuntime& rt, bool bAligned, bool bRechecked) {
    const AssemblyDef def = rt.def();   // 20261026 ZJH 定义（拷贝）
    QVector<int> vecTargetPoints;       // 20261026 ZJH 这一回要作废的「每次拍」目标点
    if (bRechecked || (bAligned && !def.hasRecheck())) {  // 20261031 ZJH 复检过，或对位过且没有复检段
        for (const AsmPosition& p : def.vecPositions) {   // 20261031 ZJH 收集「每次拍」的目标点
            if (p.eRole == AsmRole::Target && p.bTargetEvery) vecTargetPoints << p.nPoint;  // 20261031 ZJH 用途是目标且每次拍
        }
    }
    const bool bObjects = (bAligned || bRechecked) && def.bObjectOnce;   // 20261026 ZJH 对象：对位之后、复检之后（这一件做完：复检重拍的那一份也作废）
    if (!bObjects && vecTargetPoints.isEmpty()) return;  // 20261026 ZJH 没有要作废的：不碰引擎变量（老方案逐字节不变）
    rt.vars().update([&](AsmVarsData& d) {               // 20261031 ZJH 在引擎变量的锁里改
        if (bObjects) {  // 20261031 ZJH 对象要作废
            for (AsmMark& m : d.mapObjects) m.bSpent = true;   // 20261026 ZJH 全部对象（含目标+对象）
        }
        for (int nPoint : vecTargetPoints) {                   // 20261031 ZJH 逐个目标点
            const auto it = d.mapTargets.find(nPoint);         // 20261031 ZJH 找这个点
            if (it != d.mapTargets.end()) it->bSpent = true;   // 20261031 ZJH 有就记为用过
        }
    });
}

// 20261031 ZJH 用最近一拍的对象 Mark 当基准，交回像素位姿
bool asmReferenceFromLastShot(const AssemblyDef& def, const AsmVarsData& v, const QString& strPosition, align::Pose* pOut, QString* pWhy) {
    const AsmPosition* pPos = def.positionNamed(strPosition);   // 20261026 ZJH 这个位置
    if (!pPos || pPos->eRole != AsmRole::TargetRef) {           // 20261031 ZJH 位置不存在或不是目标加对象
        if (pWhy) *pWhy = QCoreApplication::translate("AsmStepCore", "「%1」不是目标+对象位置").arg(strPosition);  // 20261031 ZJH 点名位置
        return false;  // 20261031 ZJH 不能设
    }
    const auto it = v.mapObjects.constFind(pPos->nPoint);   // 20261026 ZJH 它最近一拍（进对象表）
    if (it == v.mapObjects.cend() || !it.value().bValid) {  // 20261031 ZJH 没拍到或没定位成
        if (pWhy) *pWhy = QCoreApplication::translate("AsmStepCore", "位置「%1」还没拍到定位成功的 Mark：先把件放好、拍一次对象").arg(strPosition);  // 20261031 ZJH 提示先拍一次对象
        return false;  // 20261031 ZJH 不能设
    }
    if (pOut) *pOut = align::Pose{it.value().dX, it.value().dY, it.value().dAngle};   // 20261026 ZJH 像素、度
    return true;       // 20261031 ZJH 设得了
}

// 20261031 ZJH 取这个位置在当前品种下的基准，没设或对不上时返回假
bool asmRefOf(const AsmPosition& pos, const AsmVarsData& v, AsmRefPose* pOut) {
    const auto it = v.mapRefs.constFind(pos.strStation);   // 20261027 ZJH 按位置工位名（改名不变）
    // 20261027 ZJH 没设 / 换了相机 / 换了定位方式（A2-a2b：Mark 位姿与顶点位姿不是一个口径）
    if (it == v.mapRefs.cend() || it.value().strCamera != pos.strCamera || it.value().strLocator != pos.strLocator) return false;
    if (pOut) *pOut = it.value();  // 20261031 ZJH 交回基准
    return true;                   // 20261031 ZJH 有基准
}

// 20261031 ZJH 找第一个还没设基准的目标加对象位置，都设了返回空串
QString asmMissingReference(const AssemblyDef& def, const AsmVarsData& v) {
    for (const AsmPosition& p : def.vecPositions) {  // 20261031 ZJH 按位置表顺序扫
        if (p.eRole == AsmRole::TargetRef && !asmRefOf(p, v, nullptr)) return p.strName;   // 20261026 ZJH 位置表顺序第一个
    }
    return QString();   // 20261026 ZJH 都设了
}

}   // namespace quartz::assembly
