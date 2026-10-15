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

QVector<vision::TriggerMode> bindingModeChoices(vision::TriggerMode current, bool bOfferIo) {
    using M = vision::TriggerMode;
    if (current == M::HwSync) return {M::HwSync};              // 20261014 ZJH Q10a 评审 B-I4：硬触发同步的工位只有它自己（在装配向导里改）
    QVector<M> vec{M::Continuous, M::Software, M::Hardware};   // 20261013 ZJH 总列的三种
    if (current == M::Comm) vec << M::Comm;                    // 20261013 ZJH 通信：还没接上，本来就是它才列
    if (bOfferIo || current == M::Io) vec << M::Io;            // 20261013 ZJH IO 触发：方案里有 IO 设备或本来就是它
    if (current == M::HwSync) vec << M::HwSync;                // 20261013 ZJH 硬触发同步：本来就是它才列（装配向导里改）
    return vec;   // 20261013 ZJH 下拉顺序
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
        row.strSyncDevice = d.strSyncDevice;                                     // 20261014 ZJH Q10a 评审 B-M6 同步线（只读显示）
        row.nSyncLine = d.nSyncLine;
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

QVector<BindChoice> bindChoicesOf(const vision::Solution& solution) {
    QVector<BindChoice> vec;   // 候选：本机工位，方案里的顺序
    for (const vision::StationDef& d : solution.stations) {
        if (d.strExecutor != QStringLiteral("local")) continue;   // 从机工位本机不装配：绑了也不会开相机
        BindChoice choice;
        choice.strStation = d.strName;
        choice.strCurrentCamera = d.lstCameras.isEmpty() ? QString() : d.lstCameras.first();
        choice.bFileSource = vision::frameSourceOf(d).kind != vision::FrameSourceKind::Camera;   // 绑了要一并改来源
        vec << choice;
    }
    return vec;
}

QString bindCameraToStation(vision::Solution* pSolution, const QString& strCamera, const QString& strStation, BindUndo* pUndo) {
    if (pUndo) *pUndo = BindUndo();   // 先清空：没改成功时调用方拿到的是「无须退」
    if (!pSolution) return QCoreApplication::translate("quartz::ui::StationBindingModel", "方案为空");
    const vision::StationDef* pDef = pSolution->station(strStation);   // 真方案里的工位
    if (!pDef) return QCoreApplication::translate("quartz::ui::StationBindingModel", "工位不存在：%1").arg(strStation);
    if (pDef->strExecutor != QStringLiteral("local"))
        return QCoreApplication::translate("quartz::ui::StationBindingModel", "工位 %1 是从机工位，本机不装配，不能绑本机相机").arg(strStation);
    const QStringList lstNew = camerasWith(pDef->lstCameras, strCamera);   // 换掉第一台，其余原样
    const bool bFile = vision::frameSourceOf(*pDef).kind != vision::FrameSourceKind::Camera;   // 要不要一并改成相机取图
    // ① 副本上预演：换相机、改来源，再过 bindingProblem（与工位页「应用」同一道关）——有问题真方案一点不动。
    // 副本上直接改字段，不走写回接口（那会在副本上也记一遍审计）
    vision::Solution copy = *pSolution;
    vision::StationDef* pCopy = copy.station(strStation);
    pCopy->lstCameras = lstNew;
    if (bFile) {
        for (vision::FlowNode& node : pCopy->flow.nodes) {
            if (node.strType != QStringLiteral("ImageSource")) continue;
            node.params.set(QStringLiteral("source"), QStringLiteral("camera"));   // 同 Solution::useCameraSource：第一个图像源节点
            break;
        }
    }
    const QString strProblem = copy.bindingProblem();
    if (!strProblem.isEmpty()) return strProblem;
    // ② 预演过了：真方案上逐项写回（各自置脏、记审计）。先改来源再换相机：两步之间若被打断，方案停在「相机来源、还用旧相机」——
    // 仍是一份能装配的方案；反过来则是「文件来源却绑着新相机」，绑了等于没绑
    // 退回信息在改之前拍：绑之前的相机列表、第一个图像源节点原来的来源（只在要改来源时记）
    BindUndo undo;
    undo.strStation = strStation;
    undo.lstOldCameras = pDef->lstCameras;
    if (bFile) {
        for (const vision::FlowNode& node : pDef->flow.nodes) {
            if (node.strType != QStringLiteral("ImageSource")) continue;
            undo.strOldSource = node.params.value(QStringLiteral("source")).toString();   // file / folder
            break;
        }
    }
    QString strErr;   // 写回失败的原因（预演过了，正常不会走到）
    if (bFile && !pSolution->useCameraSource(strStation, &strErr)) return strErr;
    if (!pSolution->setStationCameras(strStation, lstNew, &strErr)) {
        if (bFile) pSolution->setFrameSourceKey(strStation, undo.strOldSource, nullptr);   // 换相机没成：把刚改的来源退回去，不留半截
        return strErr;
    }
    if (pUndo) *pUndo = undo;
    return QString();   // 成功
}

QString undoBindCamera(vision::Solution* pSolution, const BindUndo& undo) {
    if (undo.strStation.isEmpty()) return QString();   // 没改过任何东西：无须退
    if (!pSolution) return QCoreApplication::translate("quartz::ui::StationBindingModel", "方案为空");
    QString strErr;   // 写回失败的原因
    // 与绑定反着来：先换回相机，再退来源（理由同 bindCameraToStation 的顺序：中途停下也是一份能装配的方案）
    if (!pSolution->setStationCameras(undo.strStation, undo.lstOldCameras, &strErr)) return strErr;
    if (!undo.strOldSource.isEmpty() && !pSolution->setFrameSourceKey(undo.strStation, undo.strOldSource, &strErr)) return strErr;
    return QString();   // 退回成功
}

QString cameraIdleReason(const vision::Solution& solution, const QString& strCamera) {
    QStringList lstFileStations;   // 绑着它、但图像源是文件 / 文件夹的本机工位
    bool bRemoteOnly = false;      // 只有从机工位在用
    for (const vision::StationDef& d : solution.stations) {
        if (!d.lstCameras.contains(strCamera)) continue;
        if (d.strExecutor != QStringLiteral("local")) { bRemoteOnly = true; continue; }
        if (vision::frameSourceOf(d).kind == vision::FrameSourceKind::Camera) return QString();   // 有本机相机来源工位在用：装配器会建它
        lstFileStations << d.strName;
    }
    if (!lstFileStations.isEmpty()) {
        return QCoreApplication::translate("quartz::ui::StationBindingModel", "绑在 %1，但图像源是文件 / 文件夹，不开相机")
            .arg(lstFileStations.join(QCoreApplication::translate("quartz::ui::StationBindingModel", "、")));
    }
    if (bRemoteOnly) return QCoreApplication::translate("quartz::ui::StationBindingModel", "只有从机工位在用，本机不装配");
    return QCoreApplication::translate("quartz::ui::StationBindingModel", "没绑到工位");
}

}
