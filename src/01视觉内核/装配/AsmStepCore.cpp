// 20261010 ZJH Q1-9 工步共用的拍照与按引擎变量计算（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §5.2、裁定 Q1-d）
#include "AsmStepCore.h"
#include "IPositionPort.h"    // align::IPositionPort / PosRequest / PosResult
#include "Logger.h"           // QZ_LOGW：落盘失败只记日志
#include <QCoreApplication>   // QCoreApplication::translate
#include <QDateTime>          // 拍照时刻
#include <algorithm>          // std::stable_sort

namespace quartz::assembly {

bool captureRole(AsmRuntime& rt, AsmRole eRole, int nTimeoutMs, const std::atomic_bool& bStop, AsmCaptureResult* pOut) {
    AsmCaptureResult r;                   // 20261010 ZJH 结果
    const AssemblyDef def = rt.def();     // 20261010 ZJH 定义（拷贝：拍的过程中界面改表也不影响这一轮）
    // 20261010 ZJH 这个用途的位置，按点号升序（与计算的点序一致）
    QVector<AsmPosition> vecPos;
    for (const AsmPosition& p : def.vecPositions) {
        if (p.eRole == eRole) vecPos.push_back(p);
    }
    std::stable_sort(vecPos.begin(), vecPos.end(), [](const AsmPosition& a, const AsmPosition& b) { return a.nPoint < b.nPoint; });
    // 20261010 ZJH 统一的失败出口
    auto finish = [&](AsmErr eErr, const QString& strErr) {
        r.eErr = eErr;
        r.strErr = strErr;
        if (pOut) *pOut = r;
        return false;
    };
    if (vecPos.isEmpty()) {
        return finish(AsmErr::Config, QCoreApplication::translate("AsmStepCore", "拍照位置表里没有%1位置").arg(roleText(eRole)));
    }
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
    QVector<align::PosRequest> vecReq;
    for (int i = 0; i < vecPos.size(); ++i) {
        align::PosRequest q;
        q.nPosition = i;                                  // 20261010 ZJH 请求里的序号（结果同序）
        q.strStation = vecPos.at(i).strStation;           // 20261010 ZJH 位置工位
        q.strMarkNode = vecPos.at(i).strMarkNode;         // 20261010 ZJH 定位节点
        q.nProduct = -1;                                  // 20261010 ZJH 不按品种切模板（位置工位的品种模板在 Q2）
        vecReq.push_back(q);
    }
    QVector<align::PosResult> vecRes;   // 20261010 ZJH 结果（同序）
    QString strPortErr;                 // 20261010 ZJH 端口的原因
    const bool bAllSnapped = pPort->snapAndSearch(vecReq, &vecRes, bStop, nTimeoutMs, &strPortErr);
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
        r.vecMarks.push_back(m);
        r.vecPoints.push_back(vecPos.at(i).nPoint);
        r.lstPositions << vecPos.at(i).strName;
        if (!m.bValid) r.lstFailed << vecPos.at(i).strName;
    }
    // 20261010 ZJH 进引擎变量：失败的点记为无效（旧的有效值留着会被下一次计算误用）；当前轴位也记下
    rt.vars().update([&](AsmVarsData& d) {
        QMap<int, AsmMark>& map = (eRole == AsmRole::Target) ? d.mapTargets : d.mapObjects;
        for (int i = 0; i < r.vecMarks.size(); ++i) map.insert(r.vecPoints.at(i), r.vecMarks.at(i));
        d.axisCurrent = axis;
    });
    QString strSaveErr;   // 20261010 ZJH 落盘失败原因（不影响这一轮：数据在内存里，下一次落盘再试）
    if (!rt.vars().save(&strSaveErr)) QZ_LOGW("Assembly", QStringLiteral("%1 引擎变量落盘失败：%2").arg(rt.station(), strSaveErr));   // i18n: skip（日志）
    r.bAllOk = bAllSnapped && r.lstFailed.isEmpty();
    if (!r.bAllOk) {
        // 20261010 ZJH 被停止打断记中止；否则是拍照失败（点名没成的位置，端口的原因附后）
        const bool bAborted = bStop.load();
        QString strWhy = QCoreApplication::translate("AsmStepCore", "%1没有定位成功").arg(r.lstFailed.join(QStringLiteral("、")));
        if (!strPortErr.isEmpty()) strWhy += QStringLiteral("（") + strPortErr + QStringLiteral("）");   // i18n: skip（拼接端口原文）
        return finish(bAborted ? AsmErr::Aborted : AsmErr::CaptureFailed, strWhy);
    }
    if (pOut) *pOut = r;   // 20261010 ZJH 全成
    return true;
}

AsmErr computeFromVars(AsmRuntime& rt, AsmComputeOut* pOut, QString* pDetail) {
    const AssemblyDef def = rt.def();                 // 20261010 ZJH 定义
    const AsmVarsData v = rt.vars().snapshot();       // 20261010 ZJH 引擎变量（目标与对象 Mark、补偿偏置）
    AsmComputeIn in;                                  // 20261010 ZJH 计算输入
    in.plat = def.platform;
    in.offset = v.offset;
    in.limit = def.limits;
    // 20261010 ZJH 按点号升序拼两侧（一点一对，缺的位置 / 没拍过的点交给计算核心点名）
    for (int nPoint : def.points()) {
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
            if (it != map.cend()) {
                pt.bValid = it.value().bValid;
                pt.img.vPos = align::Vec2{it.value().dX, it.value().dY};
                pt.img.dAngle = it.value().dAngle;
                pt.axis = it.value().axis;
            }
            if (!rt.calib().calib(pPos->strName, &pt.calib)) pt.calib.bValid = false;   // 20261010 ZJH 没标定：计算核心报「没有有效标定」
            (eRole == AsmRole::Target ? in.vecTargets : in.vecObjects).push_back(pt);
        }
    }
    AsmComputeOut out;   // 20261010 ZJH 结果
    const AsmErr e = computeAssembly(in, &out, pDetail);
    if (e != AsmErr::None) return e;
    // 20261010 ZJH 算成了：输出写回引擎变量（界面看最近一次输出；PLC 计算回复也取它）
    rt.vars().update([&out](AsmVarsData& d) {
        d.bHasOutput = true;
        d.axisOutput = out.out.axisAbsolute;
        d.poseProduct = out.out.poseProduct;
    });
    QString strSaveErr;   // 20261010 ZJH 落盘失败只记日志
    if (!rt.vars().save(&strSaveErr)) QZ_LOGW("Assembly", QStringLiteral("%1 引擎变量落盘失败：%2").arg(rt.station(), strSaveErr));   // i18n: skip（日志）
    if (pOut) *pOut = out;
    return AsmErr::None;
}

}   // namespace quartz::assembly
