#include "AsmAutoTune.h"
#include "AsmSlots.h"       // recordStationName：记录工位名
#include "AsmTrunk.h"       // positionStationName：位置工位名（定义里没写时按工位名起）
#include "AssemblyDef.h"    // assemblyDefOf：位置表
#include "BaseTransform.h"  // 20261012 ZJH Q5 评审 A-5：homFromTuple（试跑记下的输入基准 → 矩阵）
#include "NodeRefs.h"       // 20261012 ZJH Q5 评审 A-5：followsBase / baseProducerOf（跟不跟基准、谁发）
#include "Station.h"        // isAssemblyStation
#include "TouchSample.h"    // touchToolOf / touchTune / touchValidate / touchRoiKey / touchRoiFromBase

#include <QCoreApplication>   // 汇总文字的翻译
#include <QHash>
#include <cmath>              // 20261012 ZJH Q5 评审 A-5：std::isfinite（坏位姿是六个 NaN）

namespace quartz::assembly {

// 20261031 ZJH 列出装配工位下可一键调优的检测工具：按位置表顺序，覆盖位置工位与记录工位
QVector<AsmTuneTarget> asmTuneTargets(const vision::Solution& sol, const QString& strAsm) {
    QVector<AsmTuneTarget> vec;                                  // 20261012 ZJH 交回
    const vision::StationDef* pAsm = sol.station(strAsm);        // 20261012 ZJH 装配工位
    AssemblyDef def;                                             // 20261012 ZJH 它的定义（位置表）
    if (!pAsm || !vision::isAssemblyStation(*pAsm) || !assemblyDefOf(*pAsm, &def, nullptr)) return vec;   // 20261012 ZJH 不是装配工位
    QStringList lstSeen;   // 20261012 ZJH 列过的工位（几个位置共用一个位置工位时只列一次）
    for (const AsmPosition& p : def.vecPositions) {              // 20261031 ZJH 逐个拍照位置
        if (p.eRole == AsmRole::Calib) continue;   // 20261012 ZJH Q9b-T2 标定点只在标定走位时拍：最近一帧是走位时的图，不拿它调
        // 20261012 ZJH 这个位置的位置工位（定义里没写名字时按工位名起）与它的记录工位（不一定有）
        const QString strPos = p.strStation.isEmpty() ? positionStationName(strAsm, p.strName) : p.strStation;
        for (const QString& strSt : {strPos, recordStationName(strAsm, p.strName)}) {  // 20261031 ZJH 位置工位与记录工位各看一次
            if (lstSeen.contains(strSt)) continue;   // 20261012 ZJH 列过了
            lstSeen << strSt;                        // 20261031 ZJH 登记已列
            const vision::StationDef* pSt = sol.station(strSt);                        // 20261031 ZJH 按名字找这个工位
            if (!pSt) continue;   // 20261012 ZJH 记录工位没建（这个位置没有只记录的卡槽）
            for (const vision::FlowNode& n : pSt->flow.nodes) {                        // 20261031 ZJH 逐个流程节点
                if (!n.bEnabled) continue;   // 20261012 ZJH 停用的不调
                // 20261012 ZJH 不是卡尺 / 找圆 / 拟合直线；20261021 ZJH Q16b：斑点 / 读码 / OCR 能取样但没有一键调优（取舍 B-c），按特性挑
                if (!vision::touch::touchTraits(vision::touch::touchToolOf(n.strType)).bTunable) continue;
                // 20261031 ZJH 收下这个工具
                vec.push_back(AsmTuneTarget{strSt, n.strName, n.strType});
            }
        }
    }
    return vec;   // 20261012 ZJH 按位置表顺序
}

// 20261031 ZJH 一键调优要试跑的工位表，去重并按出现顺序
QStringList asmTuneStations(const vision::Solution& sol, const QString& strAsm) {
    QStringList lst;   // 20261012 ZJH 涉及的工位（去重、按出现顺序）
    for (const AsmTuneTarget& t : asmTuneTargets(sol, strAsm)) {  // 20261031 ZJH 逐个可调工具
        if (!lst.contains(t.strStation)) lst << t.strStation;   // 20261012 ZJH 第一次出现才记
    }
    return lst;   // 20261012 ZJH 调用方按它逐个试跑
}

// 20261031 ZJH 一键调优：逐个工具在试跑出的图上重新量边，合适就写回参数，汇总每个工具的结果
AsmAutoTuneReport asmAutoTune(vision::Solution* pSol, const vision::ToolRegistry& registry, const QString& strAsm,
                              const std::function<AsmTuneRun(const QString& strStation)>& fnRun) {
    AsmAutoTuneReport r;   // 20261012 ZJH 交回的汇总
    if (!pSol) return r;   // 20261012 ZJH 没有方案：什么都不做
    // 20261031 ZJH 要调的工具表
    const QVector<AsmTuneTarget> vecTargets = asmTuneTargets(*pSol, strAsm);
    QHash<QString, AsmTuneRun> mapRun;    // 20261012 ZJH 工位 → 试跑结果（每个工位只取一次；Q5 评审 A-4 由「最近一帧」改来）
    QStringList lstNoRun;                 // 20261012 ZJH 没跑成的工位（按出现顺序）
    QHash<QString, int> mapNoRunCount;    // 20261012 ZJH 没跑成的工位跳过了几个工具
    for (const AsmTuneTarget& t : vecTargets) {              // 20261031 ZJH 逐个工具
        // 20261031 ZJH 这个工位第一次遇到时试跑一次并记下结果，没给试跑函数按没跑成算
        if (!mapRun.contains(t.strStation)) mapRun.insert(t.strStation, fnRun ? fnRun(t.strStation) : AsmTuneRun());
        const AsmTuneRun run = mapRun.value(t.strStation);   // 20261012 ZJH 拷一份（图与表都是隐式共享，不拷像素；再插入不会让它悬空）
        if (!run.bOk) {   // 20261012 ZJH 这个工位没跑成（没拍过 / 执行器报错）：整个跳过，最后点名
            if (!mapNoRunCount.contains(t.strStation)) lstNoRun << t.strStation;  // 20261031 ZJH 第一次遇到这个没跑成的工位才点名
            mapNoRunCount[t.strStation] += 1;                // 20261031 ZJH 这个工位跳过的工具数加一
            ++r.nSkipped;  // 20261031 ZJH 跳过总数加一
            continue;
        }
        // 20261031 ZJH 汇总里的「工位 · 节点」名字
        const QString strWho = t.strStation + QStringLiteral(" · ") + t.strNode;   // i18n: skip（拼名字）
        const vision::StationDef* pSt = pSol->station(t.strStation);               // 20261031 ZJH 工具所在的工位
        const vision::FlowNode* pNode = pSt ? pSt->flow.node(t.strNode) : nullptr;  // 20261031 ZJH 工具节点，工位不在时为空
        if (!pNode) {   // 20261012 ZJH 兜底：刚列出来就不在了（不会发生）
            ++r.nFailed;  // 20261031 ZJH 失败数加一
            r.lstLines << QCoreApplication::translate("AsmAutoTune", "%1：工具不在了").arg(strWho);  // 20261031 ZJH 记一行原因
            continue;
        }
        QVariantMap mapCur;   // 20261012 ZJH 工具此刻实际用的参数：规格缺省垫底、方案里写了的盖上
        // 20261031 ZJH 先铺参数规格里的缺省值
        for (const abi::ParamSpec& s : registry.paramSpecs(t.strType)) mapCur.insert(s.strKey, s.varDefault);
        const QVariantMap mapSet = pNode->params.toMap();  // 20261031 ZJH 方案里写了的参数
        for (auto it = mapSet.cbegin(); it != mapSet.cend(); ++it) mapCur.insert(it.key(), it.value());  // 20261031 ZJH 方案里的值盖上缺省
        const vision::touch::TouchTool eTool = vision::touch::touchToolOf(t.strType);                    // 20261031 ZJH 这个工具属于哪类取样工具
        // 20261012 ZJH Q5 评审 A-4：它真读的那张图——imageFrom 的第一个键（一串键时取第一个，同编辑器取样的口径）
        const QString strFrom = mapCur.value(QStringLiteral("imageFrom")).toString().section(QLatin1Char(','), 0, 0).trimmed();
        const HalconCpp::HImage hoImage = strFrom.isEmpty() ? HalconCpp::HImage() : run.images.value(strFrom);   // 20261012 ZJH 句柄拷贝（不拷像素）
        if (!hoImage.IsInitialized()) {   // 20261012 ZJH 这一轮没写出它读的那张（上游没跑到 / 键指错了）：不调，说原因
            ++r.nFailed;                  // 20261031 ZJH 失败数加一
            r.lstLines << QCoreApplication::translate("AsmAutoTune", "%1：这一轮没有它读的图「%2」").arg(strWho, strFrom);   // 20261031 ZJH 记一行原因
            continue;
        }
        // 20261012 ZJH Q5 评审 A-5：跟着上游基准走（首前驱链上有启用的定位类节点）的，ROI 在参考系里——换到这一帧再量（只拿来量，不写回）；
        // 这一轮没有它的基准（定位没找到、门关了没跑到它）就跳过并点名：拿参考系的框在这一帧上量，量的是别处
        QVariantMap roiHere;   // 20261012 ZJH 空 = 用方案里的 ROI 原值（不跟基准）
        const QString strProducer = vision::baseProducerOf(pSt->flow, registry, t.strNode);   // 20261012 ZJH 谁发基准（空 = 没人：参考系就是图像坐标）
        // 20261031 ZJH 工具跟着上游基准走，且确有发基准的节点
        if (vision::followsBase(t.strType, pNode->params, &registry) && !strProducer.isEmpty()) {
            const QVariantList lstBase = run.inputBases.value(t.strNode);   // 20261012 ZJH 这一轮它看到的输入基准
            bool bValid = lstBase.size() == 6;                              // 20261012 ZJH 位姿六元组
            for (const QVariant& v : lstBase) bValid = bValid && std::isfinite(v.toDouble());   // 20261012 ZJH 坏位姿是六个 NaN
            if (!bValid) {  // 20261031 ZJH 基准缺失或含非有限数
                ++r.nSkipped;  // 20261031 ZJH 跳过数加一
                // 20261031 ZJH 记一行原因，点名发基准的节点
                r.lstLines << QCoreApplication::translate("AsmAutoTune", "%1：跟着「%2」的基准走，这一轮没有它的基准（定位没找到？放好零件拍一次再调）")
                                  .arg(strWho, strProducer);
                continue;
            }
            // 20261031 ZJH 把参考系里的 ROI 换到这一帧的位置
            roiHere = vision::touch::touchRoiFromBase(eTool, mapCur.value(vision::touch::touchRoiKey(eTool)).toMap(), abi::homFromTuple(lstBase));
        }
        const vision::touch::TouchProposal p = vision::touch::touchTune(hoImage, eTool, roiHere, mapCur);   // 20261012 ZJH ROI 不动
        if (!p.bOk) {   // 20261012 ZJH 框里量不到边 / 边太弱：不改，说原因
            ++r.nFailed;  // 20261031 ZJH 失败数加一
            r.lstLines << QCoreApplication::translate("AsmAutoTune", "%1：没调（%2）").arg(strWho, p.strWhy);    // 20261031 ZJH 记一行原因
            continue;
        }
        if (p.params.isEmpty()) {   // 20261012 ZJH 已是合适的值：不写（不记审计、不热更新）
            ++r.nUnchanged;         // 20261031 ZJH 未改动数加一
            r.lstLines << QCoreApplication::translate("AsmAutoTune", "%1：已是合适的值（%2）").arg(strWho, p.strSummary);  // 20261031 ZJH 记一行，带上量到的结果
            continue;
        }
        QString strWhy;   // 20261012 ZJH 预检 / 写参被拒的原因
        // 20261012 ZJH 先核跨键约束：工位 applyParams 整份拒收时只落一条告警，向导里看不出来
        if (!vision::touch::touchValidate(eTool, QVariantMap(), p.params, mapCur, &strWhy)
            || !pSol->setParams(t.strStation, t.strNode, p.params, registry, &strWhy)) {
            ++r.nFailed;  // 20261031 ZJH 失败数加一
            r.lstLines << QCoreApplication::translate("AsmAutoTune", "%1：没写进（%2）").arg(strWho, strWhy);  // 20261031 ZJH 记一行被拒的原因
            continue;
        }
        ++r.nTuned;          // 20261031 ZJH 写成功，调优数加一
        r.vecWritten << t;   // 20261012 ZJH Q5 评审 B-7：记下写了谁
        r.lstLines << QCoreApplication::translate("AsmAutoTune", "%1：%2").arg(strWho, p.strSummary);   // 20261012 ZJH 「阈值 250 → 40 · …」
    }
    for (const QString& strSt : lstNoRun) {   // 20261012 ZJH 没跑成的工位各一行（排在最后）
        const QString strWhyRun = mapRun.value(strSt).strWhy;   // 20261012 ZJH Q5 评审 A-4：没跑成的原因（调用方给）
        // 20261031 ZJH 记一行：工位名、没跑成的原因与跳过的工具数
        r.lstLines << QCoreApplication::translate("AsmAutoTune", "%1：%2（跳过 %3 个）")
                          .arg(strSt, strWhyRun.isEmpty() ? QCoreApplication::translate("AsmAutoTune", "没有图，先拍一次") : strWhyRun)
                          .arg(mapNoRunCount.value(strSt));
    }
    return r;  // 20261031 ZJH 返回汇总
}

// 20261031 ZJH 把调优报告压成一行摘要文字
QString asmAutoTuneSummary(const AsmAutoTuneReport& r) {
    QStringList lst;   // 20261012 ZJH 逐项（为零的不写，调了几个总写）
    lst << QCoreApplication::translate("AsmAutoTune", "调了 %1 个").arg(r.nTuned);  // 20261031 ZJH 调了几个总写
    if (r.nUnchanged > 0) lst << QCoreApplication::translate("AsmAutoTune", "已合适 %1 个").arg(r.nUnchanged);    // 20261031 ZJH 有已合适的才写
    if (r.nSkipped > 0) lst << QCoreApplication::translate("AsmAutoTune", "跳过 %1 个（原因见下）").arg(r.nSkipped);   // 20261012 ZJH Q5 评审：没图、没跑成、这一轮没有基准都算
    if (r.nFailed > 0) lst << QCoreApplication::translate("AsmAutoTune", "没调成 %1 个").arg(r.nFailed);          // 20261031 ZJH 有没调成的才写
    return lst.join(QCoreApplication::translate("AsmAutoTune", "；"));  // 20261031 ZJH 用中文分号连起来
}

}   // namespace quartz::assembly
