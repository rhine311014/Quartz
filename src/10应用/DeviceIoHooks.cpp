#include "DeviceIoHooks.h"
#include "Audit.h"               // 手动写入记审计（旧 → 新）
#include "IoDevice.h"
#include "SolutionAssembler.h"
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::app {

namespace {
// 20260929 ZJH 装配层里按名字现取设备；没有就说清原因（方案改了还没重建、或设备打不开）
vision::IoDevice* deviceOf(SolutionAssembler* pAssembler, const QString& strDev, QString* pErr) {
    vision::IoDevice* pDev = pAssembler ? pAssembler->ioDevice(strDev) : nullptr;
    if (!pDev && pErr) *pErr = QCoreApplication::translate("quartz::app::DeviceIoHooks", "装配层里没有这台设备（方案改了还没重建，或设备打不开）");
    return pDev;
}
}

void installIoHooks(ui::DeviceHooks* pHooks, SolutionAssembler* pAssembler) {
    if (!pHooks) return;
    // 20260929 ZJH 读设备此刻的样子：品牌、连没连着、各路输入 / 输出、各路光源亮度（读不出的那一路按「关 / 0」显示）
    pHooks->fnIoSnapshot = [pAssembler](const QString& strDev, ui::IoSnapshot* pOut, QString* pErr) {
        vision::IoDevice* pDev = deviceOf(pAssembler, strDev, pErr);
        if (!pDev || !pOut) return false;
        pOut->strBrand = pDev->brand();
        pOut->bConnected = pDev->isConnected();
        pOut->vecInputs.resize(pDev->inputCount());
        for (int i = 0; i < pOut->vecInputs.size(); ++i) { bool bOn = false; pDev->readInput(i, &bOn, nullptr); pOut->vecInputs[i] = bOn; }
        pOut->vecOutputs.resize(pDev->outputCount());
        for (int i = 0; i < pOut->vecOutputs.size(); ++i) { bool bOn = false; pDev->readOutput(i, &bOn, nullptr); pOut->vecOutputs[i] = bOn; }
        pOut->vecLights.resize(pDev->lightCount());
        for (int c = 0; c < pOut->vecLights.size(); ++c) { int nLevel = 0; pDev->getLight(c, &nLevel, nullptr); pOut->vecLights[c] = nLevel; }
        return true;
    };
    // 20260929 ZJH 手动写一路输出：写进了才记审计（旧 → 新）；线号越界等由设备拒并说明
    pHooks->fnIoWrite = [pAssembler](const QString& strDev, int nLine, bool bOn, QString* pErr) {
        vision::IoDevice* pDev = deviceOf(pAssembler, strDev, pErr);
        if (!pDev) return false;
        bool bOld = false;
        pDev->readOutput(nLine, &bOld, nullptr);
        if (!pDev->writeOutput(nLine, bOn, pErr)) return false;
        foundation::Audit::record(QStringLiteral("IO 手动输出 %1 线 %2").arg(strDev).arg(nLine), bOld ? QStringLiteral("开") : QStringLiteral("关"),
                                  bOn ? QStringLiteral("开") : QStringLiteral("关"));
        return true;
    };
    // 20260929 ZJH 手动设一路光源：同上
    pHooks->fnIoLight = [pAssembler](const QString& strDev, int nChannel, int nLevel, QString* pErr) {
        vision::IoDevice* pDev = deviceOf(pAssembler, strDev, pErr);
        if (!pDev) return false;
        int nOld = 0;
        pDev->getLight(nChannel, &nOld, nullptr);
        if (!pDev->setLight(nChannel, nLevel, pErr)) return false;
        foundation::Audit::record(QStringLiteral("IO 手动光源 %1 通道 %2").arg(strDev).arg(nChannel), QString::number(nOld), QString::number(nLevel));
        return true;
    };
}

}
