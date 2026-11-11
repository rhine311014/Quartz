// 20261024 ZJH P2-a3 调机态左栏增删工位的组合根那一跳（见头文件）
#include "StationEdit.h"

#include "AssemblyAssembler.h"   // createAssembly / removeAssembly：装配工位那一跳
#include "AsmCreate.h"           // 20261104 ZJH P5-5 assembly::setPositionImageSources：新对位工位的位置工位带上图像来源
#include "Audit.h"               // foundation::Audit：清了哪几份配方记一条
#include "Logger.h"              // QZ_LOGI
#include "RecipeDoc.h"           // vision::RecipeDoc：配方文件
#include "Station.h"             // vision::isAssemblyStation / assemblyOwnerOf
#include "StationFrameSource.h"  // 20261103 ZJH vision::frameSourceOf：改相机表只认相机来源的工位
#include "StationRename.h"       // 20261024 ZJH P2-a5：改名的盘上那一层
#include "AtomicFile.h"          // 20261024 ZJH P2-a5：存盘失败时写回流程 / 配方文件
#include <QDir>                  // 20261024 ZJH P2-a5：流程文件路径
#include <QFile>                 // 20261024 ZJH P2-a5：存盘前的内容

#include <QCoreApplication>   // 界面文字翻译
#include <QFileInfo>          // 当前那份不碰
#include <QJsonObject>        // 模拟相机那一条

namespace quartz::app {

namespace {

// 20261024 ZJH 写原因、交回假
bool fail(QString* pErr, const QString& strWhy) {
    if (pErr) *pErr = strWhy;   // 20261024 ZJH 写出原因
    return false;               // 20261024 ZJH 失败
}

// 20261024 ZJH 产线闸：受 PLC 控制且没接管交回假、原因写 *pErr（没给闸 = 放行）。bRename 真 = 改名那条（说法换成「改工位名」）
bool lineGateOk(const StationEditHooks& hooks, QString* pErr, bool bRename = false) {
    if (!hooks.fnLineGate) return true;   // 20261024 ZJH 没给：不拦（用例 / 无头）
    QString strWhy;                       // 20261024 ZJH 不让改的原因
    if (hooks.fnLineGate(&strWhy)) return true;   // 20261024 ZJH 放行
    // 20261024 ZJH 拒：方案不动（改了重装也会被产线运行时记成欠装，方案与运行对不上）
    if (bRename) return fail(pErr, QCoreApplication::translate("StationEdit", "现在不能改工位名：%1（接管产线后再改）").arg(strWhy));
    // 20261031 ZJH 增删那条：说法是「增删工位」
    return fail(pErr, QCoreApplication::translate("StationEdit", "现在不能增删工位：%1（接管产线后再改）").arg(strWhy));
}

// 20261024 ZJH 评审 A-4：任一装配工位动作进行中拒（整份重装会中止在跑的动作、最多卡 3 秒；同 createAssembly 的口径）。pAsm 空 = 没在跑（不查）
bool asmIdle(const AssemblyAssembler* pAsm, QString* pErr, bool bCameras = false) {
    const QString strBusy = pAsm ? pAsm->busyStation() : QString();   // 20261024 ZJH 在忙的装配工位
    if (strBusy.isEmpty()) return true;                                // 20261024 ZJH 没有：放行
    // 20261103 ZJH 改工位相机那条（评审 Minor）：说「改工位的相机」，不借增删工位那一句
    if (bCameras) return fail(pErr, QCoreApplication::translate("StationEdit", "装配工位「%1」动作进行中：跑完再改工位的相机（改了要整份重装，会把在跑的动作中止）").arg(strBusy));
    // 20261031 ZJH 有工位在忙：点名拒
    return fail(pErr, QCoreApplication::translate("StationEdit", "装配工位「%1」动作进行中：跑完再增删工位（增删要整份重装，会把在跑的动作中止）").arg(strBusy));
}

// 20261024 ZJH 全量重装 → 收尾；重装没成的原因并进告警（工位已经在 / 不在方案里，不回滚——同 createAssembly）
void reassembleAndFinish(const StationEditHooks& hooks, QStringList lstWarn, QString* pErr) {
    if (hooks.fnReassemble) {   // 20261024 ZJH 有重装：做
        QString strRe;          // 20261024 ZJH 重装没成的原因
        // 20261031 ZJH 重装失败的原因并进告警，工位改动不回滚
        if (!hooks.fnReassemble(&strRe)) lstWarn << QCoreApplication::translate("StationEdit", "运行没重装成：%1").arg(strRe);
    }
    if (pErr) *pErr = lstWarn.join(QCoreApplication::translate("StationEdit", "；"));   // 20261024 ZJH 告警交出去（空 = 没有）
    if (hooks.fnAfter) hooks.fnAfter();   // 20261024 ZJH 收尾（重铺）
}

}  // namespace

// 20261031 ZJH 加一个检测工位：过闸、进方案、整份重装、收尾
bool addInspectionStation(vision::Solution* pSol, const vision::StationDef& st, const AssemblyAssembler* pAsm, const StationEditHooks& hooks, QString* pErr) {
    if (pErr) pErr->clear();                       // 20261024 ZJH 成功时 *pErr 只装告警
    if (!lineGateOk(hooks, pErr)) return false;    // 20261024 ZJH ① 产线闸：拒、方案不动
    if (!asmIdle(pAsm, pErr)) return false;        // 20261024 ZJH ① 装配工位动作进行中：拒、方案不动
    QString strErr;                                // 20261024 ZJH 方案拒的原因
    if (!pSol->addStation(st, -1, &strErr)) return fail(pErr, strErr);   // 20261024 ZJH ② 方案里加（只拦这次带进来的问题；拒了方案原样）
    QZ_LOGI("StationEdit", QStringLiteral("加检测工位 %1").arg(st.strName.trimmed()));   // i18n: skip（日志）
    reassembleAndFinish(hooks, QStringList(), pErr);   // 20261024 ZJH ③ 重装 → 收尾
    return true;                                       // 20261024 ZJH 已进方案
}

// 20261031 ZJH 加一个对位（装配）工位：过产线闸后交给装配那一跳去建
bool addAlignStation(vision::Solution* pSol, const QString& strName, const assembly::AssemblyDef& def, const AssemblyAssembler* pAsm,
                     const StationEditHooks& hooks, QString* pErr, const QString& strImageSource, const QString& strImageFile) {
    if (pErr) pErr->clear();                       // 20261024 ZJH 成功时 *pErr 只装告警
    if (!lineGateOk(hooks, pErr)) return false;    // 20261024 ZJH ① 产线闸
    AsmTableApplyHooks asmHooks;                   // 20261024 ZJH 装配那一跳的重装 / 收尾就是这里的
    asmHooks.fnReassemble = hooks.fnReassemble;    // 20261031 ZJH 重装用调用方给的
    asmHooks.fnAfter = hooks.fnAfter;              // 20261031 ZJH 收尾用调用方给的
    // 20261104 ZJH P5-5 选了图片文件夹 / 单张图片：建好之后、重装之前名下位置工位都读它（相机 / 没选什么都不做）
    asmHooks.fnBeforeReassemble = [pSol, strName, strImageSource, strImageFile] {
        QString strWhy;                            // 20261104 ZJH 没成的原因（来源已在框里核过，只记日志）
        if (!assembly::setPositionImageSources(pSol, strName.trimmed(), strImageSource, strImageFile, &strWhy)) {
            QZ_LOGW("StationEdit", QStringLiteral("对位工位 %1 的位置工位没带上图像来源：%2").arg(strName, strWhy));
        }
    };
    return createAssembly(pSol, strName, def, pAsm, asmHooks, pErr);   // 20261024 ZJH ② 忙时拒 → 方案里建 → 重装 → 收尾
}

// 20261031 ZJH 按调机态新建工位那一行加工位：先补模拟相机，再按对位或检测分流
bool addStationRow(vision::Solution* pSol, const ui::NewStationRow& row, const AssemblyAssembler* pAsm, const StationEditHooks& hooks, QString* pErr) {
    if (pErr) pErr->clear();                       // 20261024 ZJH 成功时 *pErr 只装告警
    if (!lineGateOk(hooks, pErr)) return false;    // 20261024 ZJH ① 产线闸（先于动相机段）
    if (const QString strWhy = ui::newStationRowProblem(row); !strWhy.isEmpty()) return fail(pErr, strWhy);   // 20261024 ZJH ② 行检查：没相机、方式 / Mark 数不对（20261107 ZJH S1）
    const QStringList lstCams = ui::cleanCameraNames(row.lstCameras);   // 20261024 ZJH 这一行的相机（去空白、去重）
    QStringList lstNewCams;                                              // 20261024 ZJH 这次才记进方案的相机（拒了要退掉）
    for (const QString& strCam : lstCams) {                              // 20261024 ZJH ③ 方案里没有的：记成模拟相机（装配工位要求相机在 cameras 段里）
        if (pSol->cameras.contains(strCam)) continue;                    // 20261024 ZJH 已有：不动
        // 20261031 ZJH 记成模拟相机，品牌填「Sim」
        pSol->cameras.insert(strCam, QJsonObject{{QStringLiteral("brand"), QStringLiteral("Sim")}});
        lstNewCams << strCam;               // 20261031 ZJH 记下，拒了好退
    }
    StationEditHooks hooksNoGate = hooks;   // 20261024 ZJH 闸已经过了：下面不再问一次（中间没有事件循环）
    hooksNoGate.fnLineGate = nullptr;       // 20261031 ZJH 去掉闸
    // 20261104 ZJH P5-5（用户 11-04「创建对位工位只能选你写死的文件」）：加工位框这一行的图像来源——检测写进它的图像源，对位写进名下位置工位
    vision::StationDef stInspect = vision::Solution::makeInspectionStation(row.strName, lstCams);   // 20261104 ZJH 检测行要加的工位（对位行不用）
    ui::applyImageSource(&stInspect, row.strImageSource, row.strImageFile);                         // 20261104 ZJH 相机 / 没选不写
    assembly::AssemblyDef defAlign;   // 20261106 ZJH 对位行的定义（检测行不用）
    if (row.bAlign) {
        defAlign = ui::newAlignDef(row.eAlignMode, row.nMarks, lstCams, row.strTemplate, row.strPlatform);   // 20261024 ZJH 缺省定义 + 这一行的拍照位置表（20261107 ZJH S1 按对位方式 + Mark 数）
        // 20261106 ZJH 现场简化 P5（AlignSim 实测：两个工位的 PLC / 运动基址缺省都是 100，撞了不知道）：命令字与运动输出用一个不跟方案里别的装配工位撞的基址
        QVector<assembly::AssemblyDef> vecOthers;   // 20261106 ZJH 方案里已有的装配工位定义
        for (const vision::StationDef& st : pSol->stations) {
            assembly::AssemblyDef d;
            if (vision::isAssemblyStation(st) && assembly::assemblyDefOf(st, &d, nullptr)) vecOthers << d;
        }
        const int nBase = assembly::asmFreePlcBase(defAlign, vecOthers);   // 20261106 ZJH 第一个空着的
        defAlign.plc.nBase = nBase;
        defAlign.motion.nBase = nBase;   // 20261106 ZJH 两者同址（接同一台 PLC 时共用一份映射）
    }
    const bool bOk = row.bAlign ? addAlignStation(pSol, row.strName, defAlign, pAsm, hooksNoGate, pErr,
                                                  row.strImageSource, row.strImageFile)   // 20261024 ZJH ④ 对位
                                : addInspectionStation(pSol, stInspect, pAsm, hooksNoGate, pErr);   // 20261024 ZJH ④ 检测
    if (!bOk) {   // 20261024 ZJH 拒了：刚记进去的相机退掉（方案一个字节不动）
        for (const QString& strCam : lstNewCams) pSol->cameras.remove(strCam);  // 20261031 ZJH 只退这次新记的
    }
    return bOk;   // 20261024 ZJH 交回
}

// 20261103 ZJH 改一个检测工位的相机表（加 / 移除相机、顺带改一个图像源读哪台）：过闸、查工位、补模拟相机、换表、重装
bool setStationCamerasOnLine(vision::Solution* pSol, const StationCameraEdit& edit, const AssemblyAssembler* pAsm, const StationEditHooks& hooks, QString* pErr) {
    if (pErr) pErr->clear();                       // 20261103 ZJH 成功时 *pErr 只装告警
    QString strGate;                               // 20261103 ZJH 产线闸不放行的原因
    if (hooks.fnLineGate && !hooks.fnLineGate(&strGate)) {   // 20261103 ZJH ① 产线闸（没给 = 不拦）：拒、方案不动（说法是「改工位的相机」，不借增删工位那一句）
        return fail(pErr, QCoreApplication::translate("StationEdit", "现在不能改工位的相机：%1（接管产线后再改）").arg(strGate));
    }
    if (!asmIdle(pAsm, pErr, true)) return false;  // 20261103 ZJH ① 装配工位动作进行中：拒（整份重装会中止它）
    const vision::StationDef* pDef = pSol->station(edit.strStation);   // 20261103 ZJH 要改的工位
    if (!pDef) return fail(pErr, QCoreApplication::translate("StationEdit", "没有工位「%1」").arg(edit.strStation));   // 20261103 ZJH 不在：拒
    // 20261103 ZJH ② 只改本机、相机来源的检测工位：对位工位的相机按拍照位置分（拍照位置表里改），从机的流程由主机推来，读文件的不开相机
    if (vision::isAssemblyStation(*pDef) || !vision::assemblyOwnerOf(*pDef).isEmpty()) {
        return fail(pErr, QCoreApplication::translate("StationEdit", "「%1」是对位工位的一部分：相机在拍照位置表里逐行改").arg(edit.strStation));   // 20261103 ZJH 对位：说去哪改
    }
    if (pDef->strExecutor != QStringLiteral("local")) {   // 20261103 ZJH 从机工位
        return fail(pErr, QCoreApplication::translate("StationEdit", "「%1」在从机上跑：相机在主机的方案里改").arg(edit.strStation));   // 20261103 ZJH 说去哪改
    }
    if (vision::frameSourceOf(*pDef).kind != vision::FrameSourceKind::Camera) {   // 20261103 ZJH 读图片文件 / 文件夹
        return fail(pErr, QCoreApplication::translate("StationEdit", "「%1」的图像源读的是图片文件：先把图像来源改成相机").arg(edit.strStation));   // 20261103 ZJH 说先改来源
    }
    if (!pDef->vecCaptureSteps.isEmpty()) {   // 20261103 ZJH 多帧采集（一台拍 N 步）：只拍第一台，加了也不拍
        return fail(pErr, QCoreApplication::translate("StationEdit", "「%1」是多帧采集工位，只用第一台相机（采集序列在顶栏「设备」里改）").arg(edit.strStation));
    }
    const QStringList lstCams = ui::cleanCameraNames(edit.lstCameras);   // 20261103 ZJH 改后的相机（去空白、去重）
    if (lstCams.isEmpty()) return fail(pErr, QCoreApplication::translate("NewSolution", "工位至少要一台相机"));   // 20261103 ZJH 一台都不剩：拒（同新建工位那一句）
    const vision::FlowNode* pSrcNode = edit.strSourceNode.isEmpty() ? nullptr : pDef->flow.node(edit.strSourceNode);   // 20261103 ZJH 顺带改的图像源
    if (!edit.strSourceNode.isEmpty() && (!pSrcNode || pSrcNode->strType != QStringLiteral("ImageSource"))) {   // 20261103 ZJH 不在 / 不是图像源：拒
        return fail(pErr, QCoreApplication::translate("StationEdit", "「%1」里没有图像源「%2」").arg(edit.strStation, edit.strSourceNode));
    }
    const QString strSrcCam = edit.strSourceCamera.trimmed();   // 20261103 ZJH 它改读的相机（空 = 第一台）
    if (!strSrcCam.isEmpty() && !lstCams.contains(strSrcCam)) {   // 20261103 ZJH 改读的相机不在改后的表里：拒（运行时找不到帧）
        return fail(pErr, QCoreApplication::translate("StationEdit", "相机「%1」不在工位「%2」的相机里").arg(strSrcCam, edit.strStation));
    }
    // 20261103 ZJH ③ 去掉的相机还有图像源在读（顺带改的那一个按改后的算）：拒、点名——不替用户悄悄改读别的。
    // 只看这次被去掉的相机（评审 Minor：读着一个本来就不在表里的名字的图像源不挡别的改动）；读文件的图像源不读相机，不算。
    // 参数空 = 读第一台：改后的第一台总在表里，不用查（主帧那台被移走时，原来读第二台的空参数图像源改读新的第一台——那是移除主帧的本义）
    QStringList lstRemoved;   // 20261103 ZJH 这次被去掉的相机
    for (const QString& strOld : ui::cleanCameraNames(pDef->lstCameras)) {
        if (!lstCams.contains(strOld)) lstRemoved << strOld;   // 20261103 ZJH 改后没有了
    }
    // 20261103 ZJH 这组参数的图像源读不读相机（同 frameSourceOf：只有 file / folder 不读）
    const auto fnReadsCamera = [](const abi::ParamSet& params) {
        const QString strSrc = params.value(QStringLiteral("source")).toString();   // 20261103 ZJH 来源（缺键 = 相机）
        return strSrc != QStringLiteral("file") && strSrc != QStringLiteral("folder");
    };
    for (const vision::FlowNode& n : pDef->flow.nodes) {   // 20261103 ZJH 逐个图像源
        if (n.strType != QStringLiteral("ImageSource") || !fnReadsCamera(n.params)) continue;   // 20261103 ZJH 只看读相机的图像源
        const QString strReads = (n.strName == edit.strSourceNode) ? strSrcCam : n.params.value(QStringLiteral("camera")).toString().trimmed();   // 20261103 ZJH 它改后读哪台
        if (!strReads.isEmpty() && lstRemoved.contains(strReads)) {   // 20261103 ZJH 读的那台要被去掉
            return fail(pErr, QCoreApplication::translate("StationEdit", "图像源「%1」在读相机「%2」：先把它改读别的相机，或者删掉这个图像源，再移除这台相机").arg(n.strName, strReads));
        }
    }
    // 20261103 ZJH 评审 Important：相机表在流程层（各配方共用），图像源读哪台在配方层——同一流程别的配方里读着被去掉那台的图像源，
    // 切过去就找不到帧。逐份读（读不了的跳过，同删工位清参数键的口径），点名配方与图像源
    if (!lstRemoved.isEmpty()) {
        const QFileInfo fiCurrent(edit.sib.strCurrentRecipePath);   // 20261103 ZJH 当前那份（在内存里，上面已查过）
        for (const QString& strPath : edit.sib.lstRecipePaths) {    // 20261103 ZJH 逐份
            if (!edit.sib.strCurrentRecipePath.isEmpty() && QFileInfo(strPath) == fiCurrent) continue;   // 20261103 ZJH 当前那份：跳过
            vision::RecipeDoc doc;   // 20261103 ZJH 这一份
            QString strLoadErr;      // 20261103 ZJH 读不了的原因（不报）
            if (!doc.load(strPath, &strLoadErr) || doc.strFlow != edit.sib.strFlow) continue;   // 20261103 ZJH 读不了 / 别的流程：跳过
            for (const vision::FlowNode& n : pDef->flow.nodes) {   // 20261103 ZJH 这个工位的图像源
                if (n.strType != QStringLiteral("ImageSource")) continue;   // 20261103 ZJH 只看图像源
                const auto it = doc.mapParams.constFind(edit.strStation + QLatin1Char('/') + n.strName);   // 20261103 ZJH 它在那份配方里的参数
                if (it == doc.mapParams.constEnd() || !fnReadsCamera(*it)) continue;   // 20261103 ZJH 那份没写 / 读文件
                const QString strReads = it->value(QStringLiteral("camera")).toString().trimmed();   // 20261103 ZJH 那份里读哪台
                if (!strReads.isEmpty() && lstRemoved.contains(strReads)) {   // 20261103 ZJH 读着被去掉那台：拒、点名
                    return fail(pErr, QCoreApplication::translate("StationEdit", "配方「%1」里的图像源「%2」在读相机「%3」：切到那份配方把它改读别的相机，再移除这台相机")
                                          .arg(QFileInfo(strPath).completeBaseName(), n.strName, strReads));
                }
            }
        }
    }
    // 20261103 ZJH ④ 评审 Critical：绑定预检——在副本上做完这一步（只改副本的字段，不经 setStationCameras：副本上试算不记审计），
    // 只拦新带进来的绑定问题（同一台相机被触发模式 / 边沿 / 延时不同的工位共用、被多帧采集工位占着……）：不拦的话重装失败、产线进出错态
    {
        vision::Solution copy = *pSol;   // 20261103 ZJH 副本
        for (const QString& strCam : lstCams) {   // 20261103 ZJH 没有的记成模拟相机
            if (!copy.cameras.contains(strCam)) copy.cameras.insert(strCam, QJsonObject{{QStringLiteral("brand"), QStringLiteral("Sim")}});
        }
        if (vision::StationDef* pCopyDef = copy.station(edit.strStation)) pCopyDef->lstCameras = lstCams;   // 20261103 ZJH 换表
        const QStringList lstBefore = pSol->bindingProblems();   // 20261103 ZJH 改前就有的
        for (const QString& strProblem : copy.bindingProblems()) {
            if (!lstBefore.contains(strProblem)) return fail(pErr, QCoreApplication::translate("StationEdit", "相机不能这样接：%1").arg(strProblem));   // 20261103 ZJH 新带进来的：拒
        }
    }
    QStringList lstNewCams;   // 20261103 ZJH 这次才记进方案的相机（拒了要退掉）
    for (const QString& strCam : lstCams) {   // 20261103 ZJH ⑤ 方案里没有的：记成模拟相机（同加工位；在顶栏「设备」里接真相机）
        if (pSol->cameras.contains(strCam)) continue;   // 20261103 ZJH 已有：不动
        pSol->cameras.insert(strCam, QJsonObject{{QStringLiteral("brand"), QStringLiteral("Sim")}});   // 20261103 ZJH 品牌 Sim
        lstNewCams << strCam;   // 20261103 ZJH 记下，拒了好退
    }
    QString strErr;   // 20261103 ZJH 方案拒的原因
    if (!pSol->setStationCameras(edit.strStation, lstCams, &strErr)) {   // 20261103 ZJH ⑥ 换相机表（名字空 / 重复拒）
        for (const QString& strCam : lstNewCams) pSol->cameras.remove(strCam);   // 20261103 ZJH 退掉刚记的
        return fail(pErr, strErr);   // 20261103 ZJH 原样交回原因
    }
    if (pSrcNode) {   // 20261103 ZJH ⑦ 顺带改的图像源：直接写节点参数（随下面的整份重装生效；同 makeInspectionStation 写 camera 的口径）
        vision::StationDef* pMut = pSol->station(edit.strStation);   // 20261103 ZJH 可写的那份
        if (vision::FlowNode* pNode = pMut ? pMut->flow.node(edit.strSourceNode) : nullptr) {   // 20261103 ZJH 找到节点
            pNode->params.set(QStringLiteral("camera"), strSrcCam);   // 20261103 ZJH 读这一台（空串 = 第一台，同规格缺省）
            pSol->markDirty();                                        // 20261103 ZJH 评审 Minor：相机表没变时 setStationCameras 不置脏，这里自己置
        }
    }
    QZ_LOGI("StationEdit", QStringLiteral("工位 %1 相机改成 %2").arg(edit.strStation, lstCams.join(QStringLiteral("、"))));   // i18n: skip（日志）
    reassembleAndFinish(hooks, QStringList(), pErr);   // 20261103 ZJH ⑧ 重装 → 收尾
    return true;   // 20261103 ZJH 已改
}

// 20261103 ZJH U5：图像源页改工位的触发方式（见头文件）
bool setStationTriggerOnLine(vision::Solution* pSol, const QString& strStation, vision::TriggerMode mode, const AssemblyAssembler* pAsm,
                             const StationEditHooks& hooks, QString* pErr) {
    if (pErr) pErr->clear();   // 20261103 ZJH 成功时 *pErr 只装告警
    const vision::StationDef* pDef = pSol->station(strStation);   // 20261103 ZJH 要改的工位
    if (!pDef) return fail(pErr, QCoreApplication::translate("StationEdit", "没有工位「%1」").arg(strStation));   // 20261103 ZJH 不在：拒
    if (pDef->trigger == mode) return true;   // 20261103 ZJH 没变：什么都不做（不过闸、不重装；评审 5：头文件说的「没变 = 真」放在最前）
    QString strGate;           // 20261103 ZJH 产线闸不放行的原因
    if (hooks.fnLineGate && !hooks.fnLineGate(&strGate)) {   // 20261103 ZJH ① 产线闸（没给 = 不拦）
        return fail(pErr, QCoreApplication::translate("StationEdit", "现在不能改工位的触发：%1（接管产线后再改）").arg(strGate));
    }
    const QString strBusy = pAsm ? pAsm->busyStation() : QString();   // 20261103 ZJH ① 装配工位动作进行中：拒（整份重装会中止它）
    if (!strBusy.isEmpty()) {   // 20261103 ZJH 有工位在忙：点名拒（说法是「改触发」，不借增删工位那一句）
        return fail(pErr, QCoreApplication::translate("StationEdit", "装配工位「%1」动作进行中：跑完再改触发（改了要整份重装，会把在跑的动作中止）").arg(strBusy));
    }
    // 20261103 ZJH ② 只改本机检测工位：对位工位的相机同步在装配向导里配，从机的流程由主机推来
    if (vision::isAssemblyStation(*pDef) || !vision::assemblyOwnerOf(*pDef).isEmpty()) {
        return fail(pErr, QCoreApplication::translate("StationEdit", "「%1」是对位工位的一部分：触发在装配向导「相机同步」或顶栏「设备」里改").arg(strStation));
    }
    if (pDef->strExecutor != QStringLiteral("local")) {   // 20261103 ZJH 从机工位
        return fail(pErr, QCoreApplication::translate("StationEdit", "「%1」在从机上跑：触发在主机的方案里改").arg(strStation));
    }
    // 20261103 ZJH ③ 这里只改成三种（同设备页 bindingModeChoices 总列的三种）：硬触发同步的工位在装配向导里配、不从这里改走；
    // 改成 IO 要选设备与线号（设备页）、通信触发还没接上（bindingProblems 一定报）——各说去哪 / 为什么。此刻是 IO / 通信的可以改走
    using M = vision::TriggerMode;   // 20261103 ZJH 简写
    if (pDef->trigger == M::HwSync || mode == M::HwSync) {   // 20261103 ZJH 硬触发同步：装配向导
        return fail(pErr, QCoreApplication::translate("StationEdit", "硬触发同步在装配向导「相机同步」里改"));
    }
    if (mode == M::Io) return fail(pErr, QCoreApplication::translate("StationEdit", "IO 触发要选设备与线号：在顶栏「设备」里改"));   // 20261103 ZJH 改成 IO：设备页
    if (mode == M::Comm) return fail(pErr, QCoreApplication::translate("StationEdit", "通信触发还没接上：先用软触发或硬触发"));   // 20261103 ZJH 改成通信：还不能用
    // 20261103 ZJH ④ 绑定预检（同 setStationCamerasOnLine）：在副本上换触发，只拦新带进来的问题——同一台相机被触发方式不同的工位共用时重装会失败
    {
        vision::Solution copy = *pSol;   // 20261103 ZJH 副本（只改字段，不经 setStationTrigger：副本上试算不记审计）
        if (vision::StationDef* pCopyDef = copy.station(strStation)) pCopyDef->trigger = mode;   // 20261103 ZJH 换触发
        const QStringList lstBefore = pSol->bindingProblems();   // 20261103 ZJH 改前就有的
        for (const QString& strProblem : copy.bindingProblems()) {
            if (!lstBefore.contains(strProblem)) return fail(pErr, QCoreApplication::translate("StationEdit", "触发不能这样改：%1").arg(strProblem));   // 20261103 ZJH 新带进来的：拒
        }
    }
    QString strErr;   // 20261103 ZJH 方案拒的原因
    // 20261103 ZJH ⑤ 写方案：超时、边沿、延时照旧（同设备页写的那一处：校验、置脏、审计）
    if (!pSol->setStationTrigger(strStation, mode, pDef->nTriggerTimeoutMs, pDef->strTriggerActivation, pDef->nTriggerDelayUs, &strErr)) return fail(pErr, strErr);
    QZ_LOGI("StationEdit", QStringLiteral("工位 %1 触发改成 %2").arg(strStation, QString::fromLatin1(vision::triggerModeName(mode))));   // i18n: skip（日志）
    reassembleAndFinish(hooks, QStringList(), pErr);   // 20261103 ZJH ⑥ 重装 → 收尾
    return true;   // 20261103 ZJH 已改
}

// 20261104 ZJH P3a：图像源工具页右栏改工位的等帧超时（见头文件）
bool setStationTimeoutOnLine(vision::Solution* pSol, const QString& strStation, int nTimeoutMs, const AssemblyAssembler* pAsm,
                             const StationEditHooks& hooks, QString* pErr) {
    if (pErr) pErr->clear();   // 20261104 ZJH 成功时 *pErr 只装告警
    const vision::StationDef* pDef = pSol->station(strStation);   // 20261104 ZJH 要改的工位
    if (!pDef) return fail(pErr, QCoreApplication::translate("StationEdit", "没有工位「%1」").arg(strStation));   // 20261104 ZJH 不在：拒
    if (pDef->nTriggerTimeoutMs == nTimeoutMs) return true;   // 20261104 ZJH 没变：什么都不做（不过闸、不重装）
    // 20261104 ZJH 范围：下限 1 ms 同方案校验（0 / 负数等于不等帧）；上限挡手滑
    if (nTimeoutMs < 1 || nTimeoutMs > kStationTimeoutMaxMs) {
        return fail(pErr, QCoreApplication::translate("StationEdit", "等帧超时要在 1 – %1 毫秒之间（填的是 %2）").arg(kStationTimeoutMaxMs).arg(nTimeoutMs));
    }
    QString strGate;           // 20261104 ZJH 产线闸不放行的原因
    if (hooks.fnLineGate && !hooks.fnLineGate(&strGate)) {   // 20261104 ZJH ① 产线闸（没给 = 不拦）
        return fail(pErr, QCoreApplication::translate("StationEdit", "现在不能改工位的等帧超时：%1（接管产线后再改）").arg(strGate));
    }
    const QString strBusy = pAsm ? pAsm->busyStation() : QString();   // 20261104 ZJH ① 装配工位动作进行中：拒（整份重装会中止它）
    if (!strBusy.isEmpty()) {   // 20261104 ZJH 有工位在忙：点名拒
        return fail(pErr, QCoreApplication::translate("StationEdit", "装配工位「%1」动作进行中：跑完再改等帧超时（改了要整份重装，会把在跑的动作中止）").arg(strBusy));
    }
    // 20261104 ZJH ② 只改本机检测工位：对位工位的位置工位超时由装配主干定，从机的流程由主机推来
    if (vision::isAssemblyStation(*pDef) || !vision::assemblyOwnerOf(*pDef).isEmpty()) {
        return fail(pErr, QCoreApplication::translate("StationEdit", "「%1」是对位工位的一部分：等帧超时在顶栏「设备」里改").arg(strStation));
    }
    if (pDef->strExecutor != QStringLiteral("local")) {   // 20261104 ZJH 从机工位
        return fail(pErr, QCoreApplication::translate("StationEdit", "「%1」在从机上跑：等帧超时在主机的方案里改").arg(strStation));
    }
    QString strErr;   // 20261104 ZJH 方案拒的原因
    // 20261104 ZJH ③ 写方案：触发方式、边沿、延时照旧（同设备页写的那一处：校验、置脏、审计）
    if (!pSol->setStationTrigger(strStation, pDef->trigger, nTimeoutMs, pDef->strTriggerActivation, pDef->nTriggerDelayUs, &strErr)) return fail(pErr, strErr);
    QZ_LOGI("StationEdit", QStringLiteral("工位 %1 等帧超时改成 %2 ms").arg(strStation).arg(nTimeoutMs));   // i18n: skip（日志）
    reassembleAndFinish(hooks, QStringList(), pErr);   // 20261104 ZJH ④ 重装 → 收尾
    return true;   // 20261104 ZJH 已改
}

// 20261031 ZJH 从产线删一个工位：装配工位连它的位置与记录工位一起删，再清配方键、重装
bool removeStationFromLine(vision::Solution* pSol, const QString& strStation, const AssemblyAssembler* pAsm, const SiblingRecipes& sib,
                           const StationEditHooks& hooks, QString* pErr) {
    if (pErr) pErr->clear();                       // 20261024 ZJH 成功时 *pErr 只装告警
    const QString strTarget = strStation;          // 20261024 ZJH 先拷名字（删掉之后引用的那份可能没了）
    if (!lineGateOk(hooks, pErr)) return false;    // 20261024 ZJH ① 产线闸
    const vision::StationDef* pDef = pSol->station(strTarget);   // 20261024 ZJH 要删的工位
    if (!pDef) return fail(pErr, QCoreApplication::translate("StationEdit", "没有工位「%1」").arg(strTarget));   // 20261024 ZJH 不在：拒
    QStringList lstGone{strTarget};   // 20261024 ZJH 跟着删掉的工位（清配方键用）
    QStringList lstWarn;              // 20261024 ZJH 告警
    if (vision::isAssemblyStation(*pDef)) {   // 20261024 ZJH ② 装配工位：连它的位置 / 记录工位一起删（AsmCreate 的口径）
        for (const vision::StationDef& st : pSol->stations) {   // 20261024 ZJH 先记下归它的（删完就查不到了）
            if (vision::assemblyOwnerOf(st) == strTarget) lstGone << st.strName;  // 20261031 ZJH 归它的位置 / 记录工位
        }
        AsmTableApplyHooks asmHooks;   // 20261024 ZJH 重装与收尾放到清完配方键之后，这里先不给
        QString strAsmWarn;            // 20261024 ZJH 装配那一跳的拒因 / 告警
        if (!removeAssembly(pSol, strTarget, pAsm, asmHooks, &strAsmWarn)) return fail(pErr, strAsmWarn);   // 20261024 ZJH 忙 / 拒：方案原样
        if (!strAsmWarn.isEmpty()) lstWarn << strAsmWarn;  // 20261031 ZJH 装配那一跳的告警并进来
    } else {   // 20261024 ZJH ② 检测工位：removeStation（装配工位拥有的位置工位、被触发工位指着都拒并点名；20261102 ZJH 删 BV：对位配置那条随 align 段删了）
        if (!asmIdle(pAsm, pErr)) return false;   // 20261024 ZJH 评审 A-4：装配工位动作进行中拒（装配工位那条 removeAssembly 自己查）
        QString strErr;   // 20261024 ZJH 方案拒的原因
        // 20261031 ZJH 方案拒了：原样交回原因
        if (!pSol->removeStation(strTarget, nullptr, nullptr, &strErr)) return fail(pErr, strErr);
    }
    QZ_LOGI("StationEdit", QStringLiteral("删工位 %1（共 %2 个）").arg(strTarget).arg(lstGone.size()));   // i18n: skip（日志）
    // 20261024 ZJH ③ 同一流程的其它配方文件里这些工位的参数键清掉（P2a-4）；清不成的进告警，不挡删除（方案已经改了）
    QString strPurgeErr;   // 20261024 ZJH 清不成的那几份
    const QStringList lstChanged = purgeStationKeys(lstGone, sib, &strPurgeErr);                   // 20261031 ZJH 交回改过的文件名
    if (!lstChanged.isEmpty()) {   // 20261024 ZJH 清了：记一条审计（哪几份）
        foundation::Audit::record(QStringLiteral("清掉删除工位的配方参数/%1").arg(strTarget), lstChanged.join(QStringLiteral("、")),   // i18n: skip（审计照旧中文）
                                  QStringLiteral("已删 %1 的参数键").arg(lstGone.join(QStringLiteral("、"))));                   // i18n: skip
    }
    if (!strPurgeErr.isEmpty()) lstWarn << strPurgeErr;  // 20261031 ZJH 清不成的并进告警
    reassembleAndFinish(hooks, lstWarn, pErr);   // 20261024 ZJH ④ 重装 → 收尾
    return true;                                 // 20261024 ZJH 已从方案里删
}

// 20261031 ZJH 产线上给工位改名：副本试改、定盘上计划、执行、存盘，任何一步失败都退回
bool renameStationOnLine(vision::Solution* pSol, const QString& strOld, const QString& strNew, const AssemblyAssembler* pAsm,
                         const StationRenameDisk& disk, const StationEditHooks& hooks, QString* pErr) {
    if (pErr) pErr->clear();                              // 20261024 ZJH 成功时 *pErr 只装告警
    const QString strFrom = strOld;                       // 20261024 ZJH 先拷名字（换方案之后引用的那份可能没了）
    const QString strTo = strNew.trimmed();               // 20261024 ZJH 新名去首尾空白（同 renameStation）
    if (!lineGateOk(hooks, pErr, true)) return false;     // 20261024 ZJH ① 产线闸
    if (!asmIdle(pAsm, pErr)) return false;               // 20261024 ZJH ① 装配工位动作进行中（改名要整份重装）
    // 20261024 ZJH ② 副本上试改名：方案层的规则（名字、装配、从机、悬空目标）都在这一步拒；试的那次不记审计
    vision::Solution solAfter = *pSol;
    {
        foundation::ScopedAuditMute mute;   // 20261024 ZJH 本线程暂停审计（成功了下面统一记）
        QString strErr;                     // 20261031 ZJH 试改名拒的原因
        // 20261031 ZJH 方案层规则不过：拒，方案不动
        if (!solAfter.renameStation(strFrom, strTo, &strErr)) return fail(pErr, strErr);
    }
    if (strTo == strFrom) return true;   // 20261024 ZJH 名字没变：什么都不做
    // 20261024 ZJH ③ 盘上计划：别的方案也有同名工位时资产目录拷而不搬（它们可能共用这个目录）、存图覆盖留旧键
    const bool bOthersUseOld = otherFlowsHaveStation(disk.strFlowDir, disk.sib.strFlow, strFrom);
    RenamePlanInput in;                  // 20261031 ZJH 盘上计划的输入
    in.lstRecipePaths = disk.sib.lstRecipePaths;  // 20261031 ZJH 方案库里的配方文件
    in.strFlow = disk.sib.strFlow;                // 20261031 ZJH 当前流程名
    in.strCurrentRecipePath = disk.sib.strCurrentRecipePath;  // 20261031 ZJH 当前这份配方
    in.strRecipeDir = disk.strRecipeDir;               // 20261031 ZJH 资产前缀相对的 recipes 目录
    in.lstPrefixes = {vision::assetPrefixOf(*pSol)};   // 20261024 ZJH 当前配方的资产前缀
    in.bCopyDirs = bOthersUseOld;                      // 20261031 ZJH 别的流程也有旧名工位时拷而不搬
    vision::StationDef* pRenamed = solAfter.station(strTo);   // 20261024 ZJH 改名后的那个工位（试改名成了，一定在）
    in.strCalibration = pRenamed ? pRenamed->strCalibration : QString();   // 20261024 ZJH 评审 8：它的标定文件
    if (pRenamed) { in.mapCameraCalibrations = pRenamed->mapCameraCalibrations; in.strPrimaryCamera = pRenamed->lstCameras.value(0); }   // 20261111 ZJH P4：其余相机各自的标定文件也跟着判
    RenameDiskPlan plan;  // 20261031 ZJH 盘上计划（定计划时回填）
    StationRenameNames names;  // 20261031 ZJH 新旧名对照（定计划时回填）
    if (!planStationRename(in, solAfter, strFrom, strTo, &plan, &names, pErr)) return false;   // 20261024 ZJH 拒：方案与盘上原样
    if (pRenamed && !plan.strNewCalibration.isEmpty()) pRenamed->strCalibration = plan.strNewCalibration;   // 20261024 ZJH 标定文件跟着改了名
    // 20261111 ZJH P4：其余相机的标定文件跟着改了名
    if (pRenamed) {
        for (auto it = plan.mapNewCameraCalibrations.constBegin(); it != plan.mapNewCameraCalibrations.constEnd(); ++it) {
            pRenamed->mapCameraCalibrations.insert(it.key(), it.value());   // 20261111 ZJH 这台相机换成新路径
        }
    }
    // 20261024 ZJH 改名后的方案里各节点参数的资产路径也换（当前配方存盘时按它写）
    for (vision::StationDef& st : solAfter.stations) {
        // 20261031 ZJH 每个节点参数里的资产路径按新旧名对照换
        for (vision::FlowNode& n : st.flow.nodes) renameAssetPathsIn(n.params, names);
    }
    // 20261024 ZJH ④ 盘上执行：失败整体退回
    std::function<void()> fnUndo;   // 20261024 ZJH 整体退回（存盘失败时用）
    if (!applyStationRenamePlan(plan, pErr, &fnUndo)) return false;  // 20261031 ZJH 盘上执行失败：已由它自己退回，方案没动
    // 20261024 ZJH ⑤ 方案换成改名后的那份、存盘；没存成：盘上退回、方案换回原样。
    // 评审 3：存盘先写流程文件再写配方——配方写失败时流程文件已经是新名了，要连它与当前配方文件一起按存盘前的内容写回
    const vision::Solution before = *pSol;  // 20261031 ZJH 留一份改名前的方案，存盘失败时换回
    *pSol = solAfter;                       // 20261031 ZJH 方案换成改名后的那份
    if (disk.fnSaveCurrent) {       // 20261031 ZJH 有存盘出口才存
        QStringList lstSnapPaths;   // 20261024 ZJH 存盘会写的两份
        // 20261031 ZJH 流程文件路径
        if (!disk.sib.strFlow.isEmpty()) lstSnapPaths << QDir(disk.strFlowDir).filePath(vision::RecipeDoc::flowFileName(disk.sib.strFlow));
        // 20261031 ZJH 当前配方文件路径
        if (!disk.sib.strCurrentRecipePath.isEmpty()) lstSnapPaths << disk.sib.strCurrentRecipePath;
        QVector<QPair<QString, QByteArray>> vecSnap;   // 20261024 ZJH 存盘前的内容（不在 = 空路径不记，退回时删掉新写的）
        QStringList lstAbsent;                         // 20261024 ZJH 存盘前不在的
        // 20261031 ZJH 逐份读出存盘前的内容
        for (const QString& strPath : lstSnapPaths) {
            QFile f(strPath);  // 20261031 ZJH 要快照的文件
            if (f.open(QIODevice::ReadOnly)) vecSnap.push_back({strPath, f.readAll()});  // 20261031 ZJH 读得到就留内容
            else lstAbsent << strPath;  // 20261031 ZJH 读不到当作原来不在
        }
        QString strErr;                 // 20261031 ZJH 存盘失败的原因
        if (!disk.fnSaveCurrent(&strErr)) {               // 20261031 ZJH 存盘没成：写回、退回盘上计划、换回方案
            for (const auto& [strPath, ba] : vecSnap) {   // 20261024 ZJH 写回存盘前的内容
                QString strE;           // 20261031 ZJH 写回失败的原因
                if (!foundation::writeFileAtomic(strPath, ba, /*bKeepBak*/false, &strE)) QZ_LOGW("StationEdit", QStringLiteral("改名退回时 %1 没写回：%2").arg(strPath, strE));   // i18n: skip（日志）
            }
            for (const QString& strPath : lstAbsent) QFile::remove(strPath);   // 20261024 ZJH 原来没有的：删掉
            if (fnUndo) fnUndo();  // 20261031 ZJH 盘上计划整体退回
            *pSol = before;        // 20261031 ZJH 方案换回改名前
            // 20261031 ZJH 告诉调用方改名没存成、两边都已退回
            return fail(pErr, QCoreApplication::translate("StationEdit", "改名没存成（%1）：方案与盘上都已退回").arg(strErr));
        }
    }
    QStringList lstWarn;   // 20261024 ZJH 告警
    // 20261024 ZJH ⑥ 整机存图配置里的覆盖项：复制到新名（别的方案也有同名工位时旧的留着）；没成只进告警（存图回落缺省设置）
    if (disk.fnStorageOverride) {
        QString strErr;    // 20261031 ZJH 搬覆盖项失败的原因
        if (!disk.fnStorageOverride(strFrom, strTo, bOthersUseOld, &strErr)) {  // 20261031 ZJH 没搬成：只进告警
            // 20261031 ZJH 新名下按缺省存图设置，提醒用户
            lstWarn << QCoreApplication::translate("StationEdit", "整机存图配置里这个工位的覆盖项没搬成（%1）：新名下按缺省存图设置").arg(strErr);
        }
    }
    // 20261024 ZJH ⑦ 审计：改名一条（同 Solution::renameStation 的写法）+ 盘上改了哪些一条
    foundation::Audit::record(QStringLiteral("工位改名/%1").arg(strFrom), strFrom, strTo);   // i18n: skip（审计照旧中文）
    if (!plan.lstTouched.isEmpty()) {  // 20261031 ZJH 盘上动过东西才记第二条
        foundation::Audit::record(QStringLiteral("工位改名的盘上迁移/%1").arg(strFrom), QStringLiteral("%1 处").arg(plan.lstTouched.size()),   // i18n: skip
                                  plan.lstTouched.join(QStringLiteral("；")));   // i18n: skip
    }
    QZ_LOGI("StationEdit", QStringLiteral("工位改名 %1 → %2（盘上 %3 处）").arg(strFrom, strTo).arg(plan.lstTouched.size()));   // i18n: skip（日志）
    reassembleAndFinish(hooks, lstWarn, pErr);   // 20261024 ZJH ⑧ 重装 → 收尾
    return true;                                 // 20261024 ZJH 已改名
}

// 20261031 ZJH 清掉同一流程其它配方文件里这些工位的参数键，交回改过的文件名
QStringList purgeStationKeys(const QStringList& lstStations, const SiblingRecipes& sib, QString* pErr) {
    if (pErr) pErr->clear();                                  // 20261024 ZJH 先清
    QStringList lstChanged;                                   // 20261024 ZJH 改过的文件名
    if (sib.lstRecipePaths.isEmpty() || lstStations.isEmpty()) return lstChanged;   // 20261024 ZJH 没给配方 / 没有工位：不清
    QStringList lstBad;                                       // 20261024 ZJH 读 / 写不成的
    const QFileInfo fiCurrent(sib.strCurrentRecipePath);      // 20261024 ZJH 当前那份（不碰；按文件比，分隔符 / 大小写不同也认得）
    for (const QString& strPath : sib.lstRecipePaths) {       // 20261024 ZJH 逐份（方案库给的，按内容认的配方都在里面）
        const QString strFile = QFileInfo(strPath).fileName();                               // 20261024 ZJH 文件名（报给人看）
        if (!sib.strCurrentRecipePath.isEmpty() && QFileInfo(strPath) == fiCurrent) continue;   // 20261024 ZJH 当前那份：跳过
        vision::RecipeDoc doc;   // 20261024 ZJH 这一份
        QString strErr;          // 20261024 ZJH 读 / 写的原因
        if (!doc.load(strPath, &strErr)) {   // 20261024 ZJH 读不了：记下、看下一份
            // 20261031 ZJH 点名读不了的那份与原因
            lstBad << QCoreApplication::translate("StationEdit", "%1（%2）").arg(strFile, strErr);
            continue;
        }
        if (doc.strFlow != sib.strFlow) continue;   // 20261024 ZJH 别的流程：不碰（同名工位是另一条线的）
        bool bChanged = false;                      // 20261024 ZJH 这份删没删
        for (auto it = doc.mapParams.begin(); it != doc.mapParams.end();) {   // 20261024 ZJH 逐个键
            // 20261024 ZJH 「工位/节点」的工位 = 最后一个 / 之前（节点名不含 /；评审 A-2：工位名含 / 时按第一个 / 切会误删别的工位）；整段比：S1 不吃 S10
            const QString strOwner = it.key().left(it.key().lastIndexOf(QLatin1Char('/')));
            if (lstStations.contains(strOwner)) {   // 20261024 ZJH 删掉的工位：去掉
                it = doc.mapParams.erase(it);       // 20261031 ZJH 删掉这个键，迭代器指向下一个
                bChanged = true;                    // 20261031 ZJH 记下这份要重写
            } else {    // 20261031 ZJH 别的工位的键
                ++it;   // 20261024 ZJH 留着
            }
        }
        if (!bChanged) continue;   // 20261024 ZJH 没东西可清：不重写（不动时间戳）
        if (!doc.save(strPath, &strErr)) {   // 20261024 ZJH 写不成：记下
            // 20261031 ZJH 点名写不成的那份与原因
            lstBad << QCoreApplication::translate("StationEdit", "%1（%2）").arg(strFile, strErr);
            continue;
        }
        lstChanged << strFile;   // 20261024 ZJH 改过了
    }
    if (!lstBad.isEmpty() && pErr) {   // 20261024 ZJH 点名清不成的
        // 20261031 ZJH 清不成的配方点名拼成一句
        *pErr = QCoreApplication::translate("StationEdit", "这几份配方里删掉的工位参数没清成（同名再建时会被捡回去）：%1").arg(lstBad.join(QCoreApplication::translate("StationEdit", "；")));
    }
    return lstChanged;   // 20261024 ZJH 交回
}

}  // namespace quartz::app
