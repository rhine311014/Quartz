#include "StationBindingModel.h"
#include "StationFrameSource.h"

#include <QJsonObject>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

namespace {
// 20260929 ZJH 相机的硬触发线：cameras 段里有就取，没写 / 不在段里 = CameraSpec 的缺省 Line0
QString triggerLineOf(const vision::Solution& sol, const QString& strCamera) {
    return sol.cameras.value(strCamera).toObject().value(QStringLiteral("triggerLine")).toString(QStringLiteral("Line0"));
}
// 20260929 ZJH 行里的第一台相机换进工位原有的相机列表（其余原样保留；空 = 去掉第一台）
QStringList camerasWith(const QStringList& lstOld, const QString& strFirst) {
    QStringList lst = lstOld;
    if (lst.isEmpty()) { if (!strFirst.isEmpty()) lst << strFirst; return lst; }
    if (strFirst.isEmpty()) lst.removeFirst(); else lst[0] = strFirst;
    return lst;
}
}

QVector<StationBindingRow> bindingRowsOf(const vision::Solution& solution) {
    QVector<StationBindingRow> rows;
    for (const vision::StationDef& d : solution.stations) {
        StationBindingRow row;
        row.strStation = d.strName;
        row.strCamera = d.lstCameras.isEmpty() ? QString() : d.lstCameras.first();
        row.mode = d.trigger;
        row.strTriggerLine = row.strCamera.isEmpty() ? QStringLiteral("Line0") : triggerLineOf(solution, row.strCamera);
        row.strActivation = d.strTriggerActivation;
        row.nDelayUs = d.nTriggerDelayUs;
        row.nTimeoutMs = d.nTriggerTimeoutMs;
        row.bFileSource = vision::frameSourceOf(d).kind != vision::FrameSourceKind::Camera;
        row.bRemote = d.strExecutor != QStringLiteral("local");
        row.strIoDevice = d.strIoDevice;                                        // 20260929 ZJH M9 C6d：IO 触发与结果输出
        row.nIoLine = d.nIoLine;
        row.strIoEdge = d.strIoEdge;
        row.strOutputDevice = d.strOutputDevice;
        row.nOkLine = d.nOkLine;
        row.nNgLine = d.nNgLine;
        row.nPulseMs = d.nOutputPulseMs;
        row.nCaptureSteps = static_cast<int>(d.vecCaptureSteps.size());          // 只读显示
        rows << row;
    }
    return rows;
}

QString applyBindingRows(vision::Solution* pSolution, const QVector<StationBindingRow>& rows, int* pnChanged) {
    if (pnChanged) *pnChanged = 0;
    if (!pSolution) return QCoreApplication::translate("quartz::ui::StationBindingModel", "方案为空");
    // ① 在副本上直接改字段（不走写回接口：那会在副本上也记一遍审计）、预检；有问题不动真方案
    vision::Solution copy = *pSolution;
    for (const StationBindingRow& row : rows) {
        if (row.bRemote) continue;                                   // 从机工位：本机不装配，只读
        vision::StationDef* pDef = copy.station(row.strStation);
        if (!pDef) return QCoreApplication::translate("quartz::ui::StationBindingModel", "工位不存在：%1").arg(row.strStation);
        pDef->lstCameras = camerasWith(pDef->lstCameras, row.strCamera);
        pDef->trigger = row.mode;
        pDef->strTriggerActivation = row.strActivation;
        pDef->nTriggerDelayUs = row.nDelayUs;
        pDef->nTriggerTimeoutMs = row.nTimeoutMs;
        pDef->strIoDevice = row.strIoDevice;                                    // 20260929 ZJH M9 C6d
        pDef->nIoLine = row.nIoLine;
        pDef->strIoEdge = row.strIoEdge;
        pDef->strOutputDevice = row.strOutputDevice;
        pDef->nOkLine = row.nOkLine;
        pDef->nNgLine = row.nNgLine;
        pDef->nOutputPulseMs = row.nPulseMs;
    }
    // 20260929 ZJH M9 C6d：单字段（线号、沿、脉冲、延时、超时……）交给工位解析器——副本上的每个工位写成 JSON 再读一遍，读不回来就是有字段不合法。
    // 与存盘后重开同一道关；也免得第 ② 步写到一半被某个写回接口拒掉，真方案只改了一半
    for (const vision::StationDef& d : copy.stations) {
        vision::StationDef check;
        QString strErr;
        if (!check.fromJson(d.toJson(), &strErr)) return strErr;
    }
    const QString strProblem = copy.bindingProblem();
    if (!strProblem.isEmpty()) return strProblem;
    // ② 预检过了：逐项调真方案的写回接口（各自校验、置脏、记审计；没变的它们自己跳过）
    int nChanged = 0;
    for (const StationBindingRow& row : rows) {
        if (row.bRemote) continue;
        const vision::StationDef* pDef = pSolution->station(row.strStation);
        if (!pDef) return QCoreApplication::translate("quartz::ui::StationBindingModel", "工位不存在：%1").arg(row.strStation);
        QString strErr;
        const QStringList lstCams = camerasWith(pDef->lstCameras, row.strCamera);
        if (lstCams != pDef->lstCameras) {
            if (!pSolution->setStationCameras(row.strStation, lstCams, &strErr)) return strErr;
            ++nChanged;
        }
        pDef = pSolution->station(row.strStation);
        const bool bTrigSame = pDef->trigger == row.mode && pDef->strTriggerActivation == row.strActivation &&
                               pDef->nTriggerDelayUs == row.nDelayUs && pDef->nTriggerTimeoutMs == row.nTimeoutMs;
        if (!bTrigSame) {
            if (!pSolution->setStationTrigger(row.strStation, row.mode, row.nTimeoutMs, row.strActivation, row.nDelayUs, &strErr)) return strErr;
            ++nChanged;
        }
        // 触发线是相机级属性：只改写进了 cameras 段的相机（没写进去的是缺省模拟相机，用不到触发线）
        if (!row.strCamera.isEmpty() && pSolution->cameras.contains(row.strCamera) && triggerLineOf(*pSolution, row.strCamera) != row.strTriggerLine) {
            if (!pSolution->setCameraTriggerLine(row.strCamera, row.strTriggerLine, &strErr)) return strErr;
            ++nChanged;
        }
        // 20260929 ZJH M9 C6d：IO 触发与结果输出（各算一项）
        pDef = pSolution->station(row.strStation);
        if (pDef->strIoDevice != row.strIoDevice || pDef->nIoLine != row.nIoLine || pDef->strIoEdge != row.strIoEdge) {
            if (!pSolution->setStationIoTrigger(row.strStation, row.strIoDevice, row.nIoLine, row.strIoEdge, &strErr)) return strErr;
            ++nChanged;
        }
        pDef = pSolution->station(row.strStation);
        if (pDef->strOutputDevice != row.strOutputDevice || pDef->nOkLine != row.nOkLine || pDef->nNgLine != row.nNgLine || pDef->nOutputPulseMs != row.nPulseMs) {
            if (!pSolution->setStationOutputs(row.strStation, row.strOutputDevice, row.nOkLine, row.nNgLine, row.nPulseMs, &strErr)) return strErr;
            ++nChanged;
        }
    }
    if (pnChanged) *pnChanged = nChanged;
    return QString();
}

QStringList deviceCameraNames(const vision::Solution& solution) {
    QStringList lstNames = solution.cameras.keys();   // cameras 段全部：没工位用的也列（刚加入方案、要先调参数）
    for (const vision::StationDef& d : solution.stations) {
        // 从机工位本机不装配、文件来源工位不开相机：它们引用的名字本机建不出相机（同 SolutionAssembler::build）
        if (d.strExecutor != QStringLiteral("local") || vision::frameSourceOf(d).kind != vision::FrameSourceKind::Camera) continue;
        for (const QString& strCam : d.lstCameras) if (!lstNames.contains(strCam)) lstNames << strCam;   // 没写进 cameras 段：装配按缺省模拟相机建
    }
    return lstNames;
}

}
