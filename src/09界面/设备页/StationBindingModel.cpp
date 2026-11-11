#include "StationBindingModel.h"
#include "StationFrameSource.h"

#include <QJsonObject>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

namespace {
// 20260929 ZJH 相机的硬触发线：cameras 段里有就取，没写 / 不在段里 = CameraSpec 的缺省 Line0
QString triggerLineOf(const vision::Solution& sol, const QString& strCamera) {
    return sol.cameras.value(strCamera).toObject().value(QStringLiteral("triggerLine")).toString(QStringLiteral("Line0"));  // 20261031 ZJH 取 cameras 段里这台相机的 triggerLine，缺省 Line0
}
// 20260929 ZJH 行里的第一台相机换进工位原有的相机列表（其余原样保留；空 = 去掉第一台）
QStringList camerasWith(const QStringList& lstOld, const QString& strFirst) {
    QStringList lst = lstOld;  // 20261031 ZJH 从原列表拷一份改
    if (lst.isEmpty()) { if (!strFirst.isEmpty()) lst << strFirst; return lst; }  // 20261031 ZJH 原来没有相机：有新名字就加成第一台
    if (strFirst.isEmpty()) lst.removeFirst(); else lst[0] = strFirst;            // 20261031 ZJH 新名字空：去掉第一台，否则替换第一台
    return lst;                // 20261031 ZJH 换好的相机列表
}
}

// 20261031 ZJH 绑定表触发模式下拉列哪几项（顺序即下拉顺序）
QVector<vision::TriggerMode> bindingModeChoices(vision::TriggerMode current, bool bOfferIo) {
    using M = vision::TriggerMode;  // 20261031 ZJH 简写触发模式枚举
    if (current == M::HwSync) return {M::HwSync};              // 20261014 ZJH Q10a 评审 B-I4：硬触发同步的工位只有它自己（在装配向导里改）
    QVector<M> vec{M::Continuous, M::Software, M::Hardware};   // 20261013 ZJH 总列的三种
    if (current == M::Comm) vec << M::Comm;                    // 20261013 ZJH 通信：还没接上，本来就是它才列
    if (bOfferIo || current == M::Io) vec << M::Io;            // 20261013 ZJH IO 触发：方案里有 IO 设备或本来就是它
    if (current == M::HwSync) vec << M::HwSync;                // 20261013 ZJH 硬触发同步：本来就是它才列（装配向导里改）
    return vec;   // 20261013 ZJH 下拉顺序
}

// 20261031 ZJH 从方案取绑定表的行：每个工位一行
QVector<StationBindingRow> bindingRowsOf(const vision::Solution& solution) {
    QVector<StationBindingRow> rows;  // 20261031 ZJH 结果行
    for (const vision::StationDef& d : solution.stations) {  // 20261031 ZJH 按方案顺序逐个工位
        StationBindingRow row;        // 20261031 ZJH 这个工位的一行
        row.strStation = d.strName;   // 20261031 ZJH 工位名
        row.strCamera = d.lstCameras.isEmpty() ? QString() : d.lstCameras.first();  // 20261031 ZJH 第一台相机，没绑为空
        row.mode = d.trigger;         // 20261031 ZJH 触发模式
        row.strTriggerLine = row.strCamera.isEmpty() ? QStringLiteral("Line0") : triggerLineOf(solution, row.strCamera);  // 20261031 ZJH 有相机就取它的硬触发线，否则缺省 Line0
        row.strActivation = d.strTriggerActivation;  // 20261031 ZJH 硬触发边沿
        row.nDelayUs = d.nTriggerDelayUs;            // 20261031 ZJH 触发延时
        row.nTimeoutMs = d.nTriggerTimeoutMs;        // 20261031 ZJH 等帧超时
        row.bFileSource = vision::frameSourceOf(d).kind != vision::FrameSourceKind::Camera;  // 20261031 ZJH 图像源不是相机就是文件来源
        row.bRemote = d.strExecutor != QStringLiteral("local");                 // 20261031 ZJH 执行方不是本机就是从机工位
        row.strIoDevice = d.strIoDevice;                                        // 20260929 ZJH M9 C6d：IO 触发与结果输出
        row.nIoLine = d.nIoLine;  // 20261031 ZJH IO 触发线
        row.strIoEdge = d.strIoEdge;  // 20261031 ZJH IO 触发沿
        row.strOutputDevice = d.strOutputDevice;  // 20261031 ZJH 结果输出设备
        row.nOkLine = d.nOkLine;                  // 20261031 ZJH OK 脉冲线
        row.nNgLine = d.nNgLine;                  // 20261031 ZJH NG 脉冲线
        row.nPulseMs = d.nOutputPulseMs;          // 20261031 ZJH 结果脉冲宽度
        row.nCaptureSteps = static_cast<int>(d.vecCaptureSteps.size());          // 只读显示
        row.strSyncDevice = d.strSyncDevice;                                     // 20261014 ZJH Q10a 评审 B-M6 同步线（只读显示）
        row.nSyncLine = d.nSyncLine;              // 20261031 ZJH 同步线号
        rows << row;  // 20261031 ZJH 收进结果
    }
    return rows;      // 20261031 ZJH 每个工位一行
}

// 20261031 ZJH 把改过的行写回方案：先在副本上改并预检，过了再逐项调真方案的写回接口
QString applyBindingRows(vision::Solution* pSolution, const QVector<StationBindingRow>& rows, int* pnChanged) {
    if (pnChanged) *pnChanged = 0;  // 20261031 ZJH 先清零改动计数
    if (!pSolution) return QCoreApplication::translate("quartz::ui::StationBindingModel", "方案为空");  // 20261031 ZJH 没有方案：无从写回
    // ① 在副本上直接改字段（不走写回接口：那会在副本上也记一遍审计）、预检；有问题不动真方案
    vision::Solution copy = *pSolution;  // 20261031 ZJH 预检用的副本
    for (const StationBindingRow& row : rows) {                      // 20261031 ZJH 逐行改副本
        if (row.bRemote) continue;                                   // 从机工位：本机不装配，只读
        vision::StationDef* pDef = copy.station(row.strStation);     // 20261031 ZJH 副本里的这个工位
        if (!pDef) return QCoreApplication::translate("quartz::ui::StationBindingModel", "工位不存在：%1").arg(row.strStation);  // 20261031 ZJH 工位已不在：拒绝
        pDef->lstCameras = camerasWith(pDef->lstCameras, row.strCamera);  // 20261031 ZJH 换第一台相机，其余原样
        pDef->trigger = row.mode;  // 20261031 ZJH 触发模式
        pDef->strTriggerActivation = row.strActivation;                   // 20261031 ZJH 硬触发边沿
        pDef->nTriggerDelayUs = row.nDelayUs;  // 20261031 ZJH 触发延时
        pDef->nTriggerTimeoutMs = row.nTimeoutMs;  // 20261031 ZJH 等帧超时
        pDef->strIoDevice = row.strIoDevice;                                    // 20260929 ZJH M9 C6d
        pDef->nIoLine = row.nIoLine;               // 20261031 ZJH IO 触发线
        pDef->strIoEdge = row.strIoEdge;           // 20261031 ZJH IO 触发沿
        pDef->strOutputDevice = row.strOutputDevice;  // 20261031 ZJH 结果输出设备
        pDef->nOkLine = row.nOkLine;                  // 20261031 ZJH OK 脉冲线
        pDef->nNgLine = row.nNgLine;                  // 20261031 ZJH NG 脉冲线
        pDef->nOutputPulseMs = row.nPulseMs;          // 20261031 ZJH 结果脉冲宽度
    }
    // 20260929 ZJH M9 C6d：单字段（线号、沿、脉冲、延时、超时……）交给工位解析器——副本上的每个工位写成 JSON 再读一遍，读不回来就是有字段不合法。
    // 与存盘后重开同一道关；也免得第 ② 步写到一半被某个写回接口拒掉，真方案只改了一半
    for (const vision::StationDef& d : copy.stations) {
        vision::StationDef check;  // 20261031 ZJH 读回用的空工位，只为过一遍解析器
        QString strErr;            // 20261031 ZJH 读不回来时解析器给的原因
        if (!check.fromJson(d.toJson(), &strErr)) return strErr;  // 20261031 ZJH 读不回来：返回读的错误
    }
    const QString strProblem = copy.bindingProblem();             // 20261031 ZJH 副本整份的绑定预检
    if (!strProblem.isEmpty()) return strProblem;                 // 20261031 ZJH 有问题：返回说明，真方案不动
    // ② 预检过了：逐项调真方案的写回接口（各自校验、置脏、记审计；没变的它们自己跳过）
    int nChanged = 0;  // 20261031 ZJH 真的改了几项
    for (const StationBindingRow& row : rows) {                   // 20261031 ZJH 逐行写真方案
        if (row.bRemote) continue;  // 20261031 ZJH 从机工位跳过
        const vision::StationDef* pDef = pSolution->station(row.strStation);  // 20261031 ZJH 真方案里的这个工位
        if (!pDef) return QCoreApplication::translate("quartz::ui::StationBindingModel", "工位不存在：%1").arg(row.strStation);  // 20261031 ZJH 工位已不在：拒绝
        QString strErr;             // 20261031 ZJH 写回失败的原因
        const QStringList lstCams = camerasWith(pDef->lstCameras, row.strCamera);  // 20261031 ZJH 换好第一台之后的相机列表
        if (lstCams != pDef->lstCameras) {  // 20261031 ZJH 相机列表变了才写
            if (!pSolution->setStationCameras(row.strStation, lstCams, &strErr)) return strErr;  // 20261031 ZJH 写回相机列表，失败返回原因
            ++nChanged;                     // 20261031 ZJH 记一项改动
        }
        pDef = pSolution->station(row.strStation);  // 20261031 ZJH 写回接口动过方案，重取工位指针再比，不用写之前取的
        // 20261031 ZJH 触发四项（模式、沿、延时、超时）都没变
        const bool bTrigSame = pDef->trigger == row.mode && pDef->strTriggerActivation == row.strActivation &&
                               pDef->nTriggerDelayUs == row.nDelayUs && pDef->nTriggerTimeoutMs == row.nTimeoutMs;
        if (!bTrigSame) {  // 20261031 ZJH 有一项变了就整组写回
            if (!pSolution->setStationTrigger(row.strStation, row.mode, row.nTimeoutMs, row.strActivation, row.nDelayUs, &strErr)) return strErr;  // 20261031 ZJH 写回触发设置，失败返回原因
            ++nChanged;    // 20261031 ZJH 记一项改动
        }
        // 触发线是相机级属性：只改写进了 cameras 段的相机（没写进去的是缺省模拟相机，用不到触发线）
        if (!row.strCamera.isEmpty() && pSolution->cameras.contains(row.strCamera) && triggerLineOf(*pSolution, row.strCamera) != row.strTriggerLine) {
            if (!pSolution->setCameraTriggerLine(row.strCamera, row.strTriggerLine, &strErr)) return strErr;  // 20261031 ZJH 写回相机的触发线，失败返回原因
            ++nChanged;  // 20261031 ZJH 记一项改动
        }
        // 20260929 ZJH M9 C6d：IO 触发与结果输出（各算一项）
        pDef = pSolution->station(row.strStation);
        if (pDef->strIoDevice != row.strIoDevice || pDef->nIoLine != row.nIoLine || pDef->strIoEdge != row.strIoEdge) {  // 20261031 ZJH IO 触发三项有变才写
            if (!pSolution->setStationIoTrigger(row.strStation, row.strIoDevice, row.nIoLine, row.strIoEdge, &strErr)) return strErr;  // 20261031 ZJH 写回 IO 触发，失败返回原因
            ++nChanged;  // 20261031 ZJH 记一项改动
        }
        pDef = pSolution->station(row.strStation);  // 20261031 ZJH 重取工位对象
        // 20261031 ZJH 结果输出四项有变才写
        if (pDef->strOutputDevice != row.strOutputDevice || pDef->nOkLine != row.nOkLine || pDef->nNgLine != row.nNgLine || pDef->nOutputPulseMs != row.nPulseMs) {
            if (!pSolution->setStationOutputs(row.strStation, row.strOutputDevice, row.nOkLine, row.nNgLine, row.nPulseMs, &strErr)) return strErr;  // 20261031 ZJH 写回结果输出，失败返回原因
            ++nChanged;  // 20261031 ZJH 记一项改动
        }
    }
    if (pnChanged) *pnChanged = nChanged;  // 20261031 ZJH 调用方要计数才写
    return QString();                      // 20261031 ZJH 空串 = 成功
}

// 20261031 ZJH 设备窗口相机列表列哪些名字
QStringList deviceCameraNames(const vision::Solution& solution) {
    QStringList lstNames = solution.cameras.keys();   // cameras 段全部：没工位用的也列（刚加入方案、要先调参数）
    for (const vision::StationDef& d : solution.stations) {  // 20261031 ZJH 再补本机相机来源工位引用着的
        // 从机工位本机不装配、文件来源工位不开相机：它们引用的名字本机建不出相机（同 SolutionAssembler::build）
        if (d.strExecutor != QStringLiteral("local") || vision::frameSourceOf(d).kind != vision::FrameSourceKind::Camera) continue;
        for (const QString& strCam : d.lstCameras) if (!lstNames.contains(strCam)) lstNames << strCam;   // 没写进 cameras 段：装配按缺省模拟相机建
    }
    return lstNames;  // 20261031 ZJH 去重后的相机名
}

// 20261031 ZJH 「绑到哪个工位」的候选：本机工位，按方案顺序
QVector<BindChoice> bindChoicesOf(const vision::Solution& solution) {
    QVector<BindChoice> vec;   // 候选：本机工位，方案里的顺序
    for (const vision::StationDef& d : solution.stations) {       // 20261031 ZJH 逐个工位
        if (d.strExecutor != QStringLiteral("local")) continue;   // 从机工位本机不装配：绑了也不会开相机
        BindChoice choice;     // 20261031 ZJH 一个候选
        choice.strStation = d.strName;  // 20261031 ZJH 工位名
        choice.strCurrentCamera = d.lstCameras.isEmpty() ? QString() : d.lstCameras.first();     // 20261031 ZJH 现在的第一台相机，没绑为空
        choice.bFileSource = vision::frameSourceOf(d).kind != vision::FrameSourceKind::Camera;   // 绑了要一并改来源
        vec << choice;                  // 20261031 ZJH 收进候选
    }
    return vec;  // 20261031 ZJH 候选列表
}

// 20261031 ZJH 把相机绑成工位的第一台：副本预演过关再写真方案，文件来源的一并改成相机取图
QString bindCameraToStation(vision::Solution* pSolution, const QString& strCamera, const QString& strStation, BindUndo* pUndo) {
    if (pUndo) *pUndo = BindUndo();   // 先清空：没改成功时调用方拿到的是「无须退」
    if (!pSolution) return QCoreApplication::translate("quartz::ui::StationBindingModel", "方案为空");  // 20261031 ZJH 没有方案：无从绑
    const vision::StationDef* pDef = pSolution->station(strStation);   // 真方案里的工位
    if (!pDef) return QCoreApplication::translate("quartz::ui::StationBindingModel", "工位不存在：%1").arg(strStation);  // 20261031 ZJH 工位不存在：拒绝
    if (pDef->strExecutor != QStringLiteral("local"))                      // 20261031 ZJH 从机工位：本机不装配，拒绝
        return QCoreApplication::translate("quartz::ui::StationBindingModel", "工位 %1 是从机工位，本机不装配，不能绑本机相机").arg(strStation);
    const QStringList lstNew = camerasWith(pDef->lstCameras, strCamera);   // 换掉第一台，其余原样
    const vision::StationFrameSource srcDef = vision::frameSourceOf(*pDef);   // 20261111 ZJH 工位现在的帧来源（认定来源的图像源节点名也从它取）
    const bool bFile = srcDef.kind != vision::FrameSourceKind::Camera;        // 要不要一并改成相机取图
    const QString strSourceNode = srcDef.strNode;   // 20261111 ZJH 认定来源的图像源节点名（空 = 没有图像源 / 装配工位：退回第一个图像源）
    // ① 副本上预演：换相机、改来源，再过 bindingProblem（与工位页「应用」同一道关）——有问题真方案一点不动。
    // 副本上直接改字段，不走写回接口（那会在副本上也记一遍审计）
    vision::Solution copy = *pSolution;
    vision::StationDef* pCopy = copy.station(strStation);  // 20261031 ZJH 副本里的这个工位
    pCopy->lstCameras = lstNew;  // 20261031 ZJH 副本换相机
    if (bFile) {                 // 20261031 ZJH 文件来源：副本上一并改成相机取图
        for (vision::FlowNode& node : pCopy->flow.nodes) {  // 20261031 ZJH 找认定来源的图像源节点（第一个启用的）
            if (node.strType != QStringLiteral("ImageSource")) continue;           // 20261031 ZJH 不是图像源跳过
            if (!strSourceNode.isEmpty() && node.strName != strSourceNode) continue;   // 20261111 ZJH 不是认定来源的那个跳过
            node.params.set(QStringLiteral("source"), QStringLiteral("camera"));   // 同 Solution::useCameraSource：第一个图像源节点
            break;
        }
    }
    const QString strProblem = copy.bindingProblem();  // 20261031 ZJH 副本整份的绑定预检
    if (!strProblem.isEmpty()) return strProblem;      // 20261031 ZJH 有问题：返回说明，真方案不动
    // ② 预演过了：真方案上逐项写回（各自置脏、记审计）。先改来源再换相机：两步之间若被打断，方案停在「相机来源、还用旧相机」——
    // 仍是一份能装配的方案；反过来则是「文件来源却绑着新相机」，绑了等于没绑
    // 退回信息在改之前拍：绑之前的相机列表、第一个图像源节点原来的来源（只在要改来源时记）
    BindUndo undo;  // 20261031 ZJH 退回信息
    undo.strStation = strStation;  // 20261031 ZJH 绑的是哪个工位
    undo.lstOldCameras = pDef->lstCameras;  // 20261031 ZJH 绑之前的相机列表
    if (bFile) {                   // 20261031 ZJH 要改来源时才记原来源
        for (const vision::FlowNode& node : pDef->flow.nodes) {  // 20261031 ZJH 找认定来源的图像源节点（第一个启用的）
            if (node.strType != QStringLiteral("ImageSource")) continue;                  // 20261031 ZJH 不是图像源跳过
            if (!strSourceNode.isEmpty() && node.strName != strSourceNode) continue;      // 20261111 ZJH 不是认定来源的那个跳过
            undo.strOldSource = node.params.value(QStringLiteral("source")).toString();   // file / folder
            break;
        }
    }
    QString strErr;   // 写回失败的原因（预演过了，正常不会走到）
    if (bFile && !pSolution->useCameraSource(strStation, &strErr)) return strErr;          // 20261031 ZJH 要改来源：先改成相机取图，失败返回原因
    if (!pSolution->setStationCameras(strStation, lstNew, &strErr)) {                      // 20261031 ZJH 再换相机，失败要把来源退回
        if (bFile) pSolution->setFrameSourceKey(strStation, undo.strOldSource, nullptr);   // 换相机没成：把刚改的来源退回去，不留半截
        return strErr;  // 20261031 ZJH 返回换相机失败的原因
    }
    if (pUndo) *pUndo = undo;  // 20261031 ZJH 调用方要退回信息才填
    return QString();   // 成功
}

// 20261031 ZJH 退回绑之前：相机列表与图像源来源各写回原值
QString undoBindCamera(vision::Solution* pSolution, const BindUndo& undo) {
    if (undo.strStation.isEmpty()) return QString();   // 没改过任何东西：无须退
    if (!pSolution) return QCoreApplication::translate("quartz::ui::StationBindingModel", "方案为空");  // 20261031 ZJH 没有方案：无从退
    QString strErr;   // 写回失败的原因
    // 与绑定反着来：先换回相机，再退来源（理由同 bindCameraToStation 的顺序：中途停下也是一份能装配的方案）
    if (!pSolution->setStationCameras(undo.strStation, undo.lstOldCameras, &strErr)) return strErr;
    if (!undo.strOldSource.isEmpty() && !pSolution->setFrameSourceKey(undo.strStation, undo.strOldSource, &strErr)) return strErr;  // 20261031 ZJH 改过来源才退来源，失败返回原因
    return QString();   // 退回成功
}

// 20261031 ZJH 相机为什么没被装配：空串表示有本机相机来源工位在用它
QString cameraIdleReason(const vision::Solution& solution, const QString& strCamera) {
    QStringList lstFileStations;   // 绑着它、但图像源是文件 / 文件夹的本机工位
    bool bRemoteOnly = false;      // 只有从机工位在用
    for (const vision::StationDef& d : solution.stations) {  // 20261031 ZJH 逐个工位看谁绑着这台相机
        if (!d.lstCameras.contains(strCamera)) continue;     // 20261031 ZJH 没绑它的跳过
        if (d.strExecutor != QStringLiteral("local")) { bRemoteOnly = true; continue; }           // 20261031 ZJH 从机工位在用：记下，接着看
        if (vision::frameSourceOf(d).kind == vision::FrameSourceKind::Camera) return QString();   // 有本机相机来源工位在用：装配器会建它
        lstFileStations << d.strName;                        // 20261031 ZJH 本机文件来源工位：记下名字
    }
    if (!lstFileStations.isEmpty()) {                        // 20261031 ZJH 有本机工位绑着但是文件来源
        return QCoreApplication::translate("quartz::ui::StationBindingModel", "绑在 %1，但图像源是文件 / 文件夹，不开相机")      // 20261031 ZJH 说出绑在哪些工位、为什么不开相机
            .arg(lstFileStations.join(QCoreApplication::translate("quartz::ui::StationBindingModel", "、")));
    }
    if (bRemoteOnly) return QCoreApplication::translate("quartz::ui::StationBindingModel", "只有从机工位在用，本机不装配");  // 20261031 ZJH 只有从机工位在用
    return QCoreApplication::translate("quartz::ui::StationBindingModel", "没绑到工位");  // 20261031 ZJH 谁都没绑它
}

}
