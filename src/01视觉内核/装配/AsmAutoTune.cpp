#include "AsmAutoTune.h"
#include "AsmSlots.h"       // recordStationName：记录工位名
#include "AsmTrunk.h"       // positionStationName：位置工位名（定义里没写时按工位名起）
#include "AssemblyDef.h"    // assemblyDefOf：位置表
#include "Station.h"        // isAssemblyStation
#include "TouchSample.h"    // touchToolOf / touchTune / touchValidate

#include <QCoreApplication>   // 汇总文字的翻译
#include <QHash>

namespace quartz::assembly {

QVector<AsmTuneTarget> asmTuneTargets(const vision::Solution& sol, const QString& strAsm) {
    QVector<AsmTuneTarget> vec;                                  // 20261012 ZJH 交回
    const vision::StationDef* pAsm = sol.station(strAsm);        // 20261012 ZJH 装配工位
    AssemblyDef def;                                             // 20261012 ZJH 它的定义（位置表）
    if (!pAsm || !vision::isAssemblyStation(*pAsm) || !assemblyDefOf(*pAsm, &def, nullptr)) return vec;   // 20261012 ZJH 不是装配工位
    QStringList lstSeen;   // 20261012 ZJH 列过的工位（几个位置共用一个位置工位时只列一次）
    for (const AsmPosition& p : def.vecPositions) {
        // 20261012 ZJH 这个位置的位置工位（定义里没写名字时按工位名起）与它的记录工位（不一定有）
        const QString strPos = p.strStation.isEmpty() ? positionStationName(strAsm, p.strName) : p.strStation;
        for (const QString& strSt : {strPos, recordStationName(strAsm, p.strName)}) {
            if (lstSeen.contains(strSt)) continue;   // 20261012 ZJH 列过了
            lstSeen << strSt;
            const vision::StationDef* pSt = sol.station(strSt);
            if (!pSt) continue;   // 20261012 ZJH 记录工位没建（这个位置没有只记录的卡槽）
            for (const vision::FlowNode& n : pSt->flow.nodes) {
                if (!n.bEnabled) continue;   // 20261012 ZJH 停用的不调
                if (vision::touch::touchToolOf(n.strType) == vision::touch::TouchTool::None) continue;   // 20261012 ZJH 不是卡尺 / 找圆 / 拟合直线
                vec.push_back(AsmTuneTarget{strSt, n.strName, n.strType});
            }
        }
    }
    return vec;   // 20261012 ZJH 按位置表顺序
}

AsmAutoTuneReport asmAutoTune(vision::Solution* pSol, const vision::ToolRegistry& registry, const QString& strAsm,
                              const std::function<HalconCpp::HImage(const QString& strStation)>& fnImage) {
    AsmAutoTuneReport r;   // 20261012 ZJH 交回的汇总
    if (!pSol) return r;   // 20261012 ZJH 没有方案：什么都不做
    const QVector<AsmTuneTarget> vecTargets = asmTuneTargets(*pSol, strAsm);
    QHash<QString, HalconCpp::HImage> mapImage;   // 20261012 ZJH 工位 → 最近一帧（每个工位只取一次）
    QStringList lstNoImage;                       // 20261012 ZJH 没图的工位（按出现顺序）
    QHash<QString, int> mapNoImageCount;          // 20261012 ZJH 没图的工位跳过了几个工具
    for (const AsmTuneTarget& t : vecTargets) {
        if (!mapImage.contains(t.strStation)) mapImage.insert(t.strStation, fnImage ? fnImage(t.strStation) : HalconCpp::HImage());
        const HalconCpp::HImage hoImage = mapImage.value(t.strStation);   // 20261012 ZJH 句柄拷贝（不拷像素）
        if (!hoImage.IsInitialized()) {   // 20261012 ZJH 这个工位还没拍过：整个跳过，最后点名
            if (!mapNoImageCount.contains(t.strStation)) lstNoImage << t.strStation;
            mapNoImageCount[t.strStation] += 1;
            ++r.nSkipped;
            continue;
        }
        const QString strWho = t.strStation + QStringLiteral(" · ") + t.strNode;   // i18n: skip（拼名字）
        const vision::StationDef* pSt = pSol->station(t.strStation);
        const vision::FlowNode* pNode = pSt ? pSt->flow.node(t.strNode) : nullptr;
        if (!pNode) {   // 20261012 ZJH 兜底：刚列出来就不在了（不会发生）
            ++r.nFailed;
            r.lstLines << QCoreApplication::translate("AsmAutoTune", "%1：工具不在了").arg(strWho);
            continue;
        }
        QVariantMap mapCur;   // 20261012 ZJH 工具此刻实际用的参数：规格缺省垫底、方案里写了的盖上
        for (const abi::ParamSpec& s : registry.paramSpecs(t.strType)) mapCur.insert(s.strKey, s.varDefault);
        const QVariantMap mapSet = pNode->params.toMap();
        for (auto it = mapSet.cbegin(); it != mapSet.cend(); ++it) mapCur.insert(it.key(), it.value());
        const vision::touch::TouchTool eTool = vision::touch::touchToolOf(t.strType);
        const vision::touch::TouchProposal p = vision::touch::touchTune(hoImage, eTool, QVariantMap(), mapCur);   // 20261012 ZJH ROI 不动
        if (!p.bOk) {   // 20261012 ZJH 框里量不到边 / 边太弱：不改，说原因
            ++r.nFailed;
            r.lstLines << QCoreApplication::translate("AsmAutoTune", "%1：没调（%2）").arg(strWho, p.strWhy);
            continue;
        }
        if (p.params.isEmpty()) {   // 20261012 ZJH 已是合适的值：不写（不记审计、不热更新）
            ++r.nUnchanged;
            r.lstLines << QCoreApplication::translate("AsmAutoTune", "%1：已是合适的值（%2）").arg(strWho, p.strSummary);
            continue;
        }
        QString strWhy;   // 20261012 ZJH 预检 / 写参被拒的原因
        // 20261012 ZJH 先核跨键约束：工位 applyParams 整份拒收时只落一条告警，向导里看不出来
        if (!vision::touch::touchValidate(eTool, QVariantMap(), p.params, mapCur, &strWhy)
            || !pSol->setParams(t.strStation, t.strNode, p.params, registry, &strWhy)) {
            ++r.nFailed;
            r.lstLines << QCoreApplication::translate("AsmAutoTune", "%1：没写进（%2）").arg(strWho, strWhy);
            continue;
        }
        ++r.nTuned;
        r.lstLines << QCoreApplication::translate("AsmAutoTune", "%1：%2").arg(strWho, p.strSummary);   // 20261012 ZJH 「阈值 250 → 40 · …」
    }
    for (const QString& strSt : lstNoImage) {   // 20261012 ZJH 没图的工位各一行（排在最后）
        r.lstLines << QCoreApplication::translate("AsmAutoTune", "%1：没有图，先拍一次（跳过 %2 个）").arg(strSt).arg(mapNoImageCount.value(strSt));
    }
    return r;
}

QString asmAutoTuneSummary(const AsmAutoTuneReport& r) {
    QStringList lst;   // 20261012 ZJH 逐项（为零的不写，调了几个总写）
    lst << QCoreApplication::translate("AsmAutoTune", "调了 %1 个").arg(r.nTuned);
    if (r.nUnchanged > 0) lst << QCoreApplication::translate("AsmAutoTune", "已合适 %1 个").arg(r.nUnchanged);
    if (r.nSkipped > 0) lst << QCoreApplication::translate("AsmAutoTune", "没图跳过 %1 个（先拍一次）").arg(r.nSkipped);
    if (r.nFailed > 0) lst << QCoreApplication::translate("AsmAutoTune", "没调成 %1 个").arg(r.nFailed);
    return lst.join(QCoreApplication::translate("AsmAutoTune", "；"));
}

}   // namespace quartz::assembly
