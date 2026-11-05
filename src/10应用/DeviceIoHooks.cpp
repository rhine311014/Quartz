#include "DeviceIoHooks.h"
#include "AsmCreate.h"           // 20261029 ZJH 审核 A6-6：asmIoOutputClaimants（这根输出线被谁占着，同装配期占用口径）
#include "AssemblyDef.h"         // 20261029 ZJH 审核 A6-6：assemblyDefOf（方案里的装配工位定义）
#include "Audit.h"               // 手动写入记审计（旧 → 新）
#include "IoDevice.h"
#include "Solution.h"            // 20261029 ZJH 审核 A6-6：当前方案（工位的结果线、塔灯、装配工位）
#include "SolutionAssembler.h"
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::app {

namespace {
// 20260929 ZJH 装配层里按名字现取设备；没有就说清原因（方案改了还没重建、或设备打不开）
vision::IoDevice* deviceOf(SolutionAssembler* pAssembler, const QString& strDev, QString* pErr) {
    vision::IoDevice* pDev = pAssembler ? pAssembler->ioDevice(strDev) : nullptr;  // 20261031 ZJH 没有装配器就当找不到
    if (!pDev && pErr) *pErr = QCoreApplication::translate("quartz::app::DeviceIoHooks", "装配层里没有这台设备（方案改了还没重建，或设备打不开）");  // 20261031 ZJH 找不到且调用方要原因才写
    return pDev;  // 20261031 ZJH 找到的设备，或空
}

// 20261029 ZJH 审核 A6-6：方案里 IO 设备 strDev 的输出线 nLine 被谁占着（口径同装配期 asmCheckIoLineClaims：工位 OK / NG 线、塔灯、
// 20261029 ZJH 装配工位的数字 I/O 握手线与相机同步线）。装配工位按方案里的定义认（assemblyDefOf 读得出来的就是）；空 = 没人占
QStringList outputClaimants(const vision::Solution& sol, const QString& strDev, int nLine) {
    QVector<QPair<QString, assembly::AssemblyDef>> vecDefs;   // 20261029 ZJH 方案里的装配工位（工位名, 定义）
    for (const vision::StationDef& st : sol.stations) {       // 20261029 ZJH 逐个工位
        assembly::AssemblyDef def;                           // 20261029 ZJH 这个工位的装配定义
        if (assembly::assemblyDefOf(st, &def, nullptr)) vecDefs.append(qMakePair(st.strName, def));   // 20261029 ZJH 是装配工位才收
    }
    return assembly::asmIoOutputClaimants(sol, vecDefs, strDev, nLine);   // 20261029 ZJH 交回占用方
}
}

// 20261031 ZJH 给设备窗口的 IO 钩子接上实现：快照、手动写输出、手动设光源
void installIoHooks(ui::DeviceHooks* pHooks, SolutionAssembler* pAssembler, const vision::Solution* pSol) {
    if (!pHooks) return;  // 20261031 ZJH 没钩子表可填，什么都不做
    // 20260929 ZJH 读设备此刻的样子：品牌、连没连着、各路输入 / 输出、各路光源亮度（读不出的那一路按「关 / 0」显示）
    pHooks->fnIoSnapshot = [pAssembler](const QString& strDev, ui::IoSnapshot* pOut, QString* pErr) {
        vision::IoDevice* pDev = deviceOf(pAssembler, strDev, pErr);  // 20261031 ZJH 按名字现取设备
        if (!pDev || !pOut) return false;  // 20261031 ZJH 设备不在或没给输出位置就失败
        pOut->strBrand = pDev->brand();    // 20261031 ZJH 品牌，界面显示用
        pOut->bConnected = pDev->isConnected();                       // 20261031 ZJH 此刻连没连着
        pOut->vecInputs.resize(pDev->inputCount());                   // 20261031 ZJH 输入路数按设备现报的定
        for (int i = 0; i < pOut->vecInputs.size(); ++i) { bool bOn = false; pDev->readInput(i, &bOn, nullptr); pOut->vecInputs[i] = bOn; }  // 20261031 ZJH 逐路读输入，读不出按关显示
        pOut->vecOutputs.resize(pDev->outputCount());                 // 20261031 ZJH 输出路数按设备现报的定
        for (int i = 0; i < pOut->vecOutputs.size(); ++i) { bool bOn = false; pDev->readOutput(i, &bOn, nullptr); pOut->vecOutputs[i] = bOn; }  // 20261031 ZJH 逐路读输出当前状态
        pOut->vecLights.resize(pDev->lightCount());                   // 20261031 ZJH 光源通道数按设备现报的定
        for (int c = 0; c < pOut->vecLights.size(); ++c) { int nLevel = 0; pDev->getLight(c, &nLevel, nullptr); pOut->vecLights[c] = nLevel; }  // 20261031 ZJH 逐通道读亮度，读不出按 0 显示
        return true;  // 20261031 ZJH 快照已填好
    };
    // 20260929 ZJH 手动写一路输出：写进了才记审计（旧 → 新）；线号越界等由设备拒并说明
    pHooks->fnIoWrite = [pAssembler, pSol](const QString& strDev, int nLine, bool bOn, QString* pErr) {
        vision::IoDevice* pDev = deviceOf(pAssembler, strDev, pErr);  // 20261031 ZJH 按名字现取设备
        if (!pDev) return false;  // 20261031 ZJH 设备不在，原因已写进 pErr
        // 20261029 ZJH 审核 A6-6：产线在跑（装配器起着；调机态不停线）时，被占用的输出线不许手动写——会给 PLC 一个假结果 / 假应答、或多打一次硬触发同步脉冲。
        // 20261029 ZJH 拒并点名「这是谁的哪根线」；产线停着照常写（调试接线）。没给方案（老用例）不核
        if (pSol && pAssembler->started()) {
            const QStringList lstOwners = outputClaimants(*pSol, strDev, nLine);   // 20261029 ZJH 这根线的占用方
            if (!lstOwners.isEmpty()) {   // 20261029 ZJH 被占着：拒
                if (pErr) {               // 20261031 ZJH 调用方要原因才写
                    *pErr = QCoreApplication::translate("quartz::app::DeviceIoHooks", "产线在跑：输出 %1 是%2，手动写会给对方一个假信号——停线后再写")
                                .arg(QString::number(nLine), lstOwners.join(QCoreApplication::translate("quartz::app::DeviceIoHooks", "、")));
                }
                return false;   // 20261029 ZJH 没写
            }
        }
        bool bOld = false;      // 20261031 ZJH 写之前的输出状态，记审计用
        pDev->readOutput(nLine, &bOld, nullptr);  // 20261031 ZJH 先读旧值，读失败就按关记
        if (!pDev->writeOutput(nLine, bOn, pErr)) return false;  // 20261031 ZJH 设备拒写时原因已在 pErr，不记审计
        // 20261031 ZJH 写成了才记审计：设备、线号、旧值到新值
        foundation::Audit::record(QStringLiteral("IO 手动输出 %1 线 %2").arg(strDev).arg(nLine), bOld ? QStringLiteral("开") : QStringLiteral("关"),
                                  bOn ? QStringLiteral("开") : QStringLiteral("关"));
        return true;  // 20261031 ZJH 写成了
    };
    // 20260929 ZJH 手动设一路光源：同上
    pHooks->fnIoLight = [pAssembler](const QString& strDev, int nChannel, int nLevel, QString* pErr) {
        vision::IoDevice* pDev = deviceOf(pAssembler, strDev, pErr);  // 20261031 ZJH 按名字现取设备
        if (!pDev) return false;  // 20261031 ZJH 设备不在，原因已写进 pErr
        int nOld = 0;             // 20261031 ZJH 设之前的亮度，记审计用
        pDev->getLight(nChannel, &nOld, nullptr);                     // 20261031 ZJH 先读旧亮度，读失败按 0 记
        if (!pDev->setLight(nChannel, nLevel, pErr)) return false;    // 20261031 ZJH 设备拒设时原因已在 pErr，不记审计
        foundation::Audit::record(QStringLiteral("IO 手动光源 %1 通道 %2").arg(strDev).arg(nChannel), QString::number(nOld), QString::number(nLevel));  // 20261031 ZJH 设成了记审计：旧亮度到新亮度
        return true;  // 20261031 ZJH 设成了
    };
}

}
