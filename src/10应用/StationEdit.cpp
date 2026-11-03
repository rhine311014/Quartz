// 20261024 ZJH P2-a3 调机态左栏增删工位的组合根那一跳（见头文件）
#include "StationEdit.h"

#include "AssemblyAssembler.h"   // createAssembly / removeAssembly：装配工位那一跳
#include "Audit.h"               // foundation::Audit：清了哪几份配方记一条
#include "Logger.h"              // QZ_LOGI
#include "RecipeDoc.h"           // vision::RecipeDoc：配方文件
#include "Station.h"             // vision::isAssemblyStation / assemblyOwnerOf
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
bool asmIdle(const AssemblyAssembler* pAsm, QString* pErr) {
    const QString strBusy = pAsm ? pAsm->busyStation() : QString();   // 20261024 ZJH 在忙的装配工位
    if (strBusy.isEmpty()) return true;                                // 20261024 ZJH 没有：放行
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
                     const StationEditHooks& hooks, QString* pErr) {
    if (pErr) pErr->clear();                       // 20261024 ZJH 成功时 *pErr 只装告警
    if (!lineGateOk(hooks, pErr)) return false;    // 20261024 ZJH ① 产线闸
    AsmTableApplyHooks asmHooks;                   // 20261024 ZJH 装配那一跳的重装 / 收尾就是这里的
    asmHooks.fnReassemble = hooks.fnReassemble;    // 20261031 ZJH 重装用调用方给的
    asmHooks.fnAfter = hooks.fnAfter;              // 20261031 ZJH 收尾用调用方给的
    return createAssembly(pSol, strName, def, pAsm, asmHooks, pErr);   // 20261024 ZJH ② 忙时拒 → 方案里建 → 重装 → 收尾
}

// 20261031 ZJH 按调机态新建工位那一行加工位：先补模拟相机，再按对位或检测分流
bool addStationRow(vision::Solution* pSol, const ui::NewStationRow& row, const AssemblyAssembler* pAsm, const StationEditHooks& hooks, QString* pErr) {
    if (pErr) pErr->clear();                       // 20261024 ZJH 成功时 *pErr 只装告警
    if (!lineGateOk(hooks, pErr)) return false;    // 20261024 ZJH ① 产线闸（先于动相机段）
    if (const QString strWhy = ui::newStationRowProblem(row); !strWhy.isEmpty()) return fail(pErr, strWhy);   // 20261024 ZJH ② 行检查：没相机、位置数不对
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
    const bool bOk = row.bAlign ? addAlignStation(pSol, row.strName, ui::newAlignDef(row.nPositions, lstCams), pAsm, hooksNoGate, pErr)   // 20261024 ZJH ④ 对位
                                : addInspectionStation(pSol, vision::Solution::makeInspectionStation(row.strName, lstCams), pAsm, hooksNoGate, pErr);   // 20261024 ZJH ④ 检测
    if (!bOk) {   // 20261024 ZJH 拒了：刚记进去的相机退掉（方案一个字节不动）
        for (const QString& strCam : lstNewCams) pSol->cameras.remove(strCam);  // 20261031 ZJH 只退这次新记的
    }
    return bOk;   // 20261024 ZJH 交回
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
    RenameDiskPlan plan;  // 20261031 ZJH 盘上计划（定计划时回填）
    StationRenameNames names;  // 20261031 ZJH 新旧名对照（定计划时回填）
    if (!planStationRename(in, solAfter, strFrom, strTo, &plan, &names, pErr)) return false;   // 20261024 ZJH 拒：方案与盘上原样
    if (pRenamed && !plan.strNewCalibration.isEmpty()) pRenamed->strCalibration = plan.strNewCalibration;   // 20261024 ZJH 标定文件跟着改了名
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
