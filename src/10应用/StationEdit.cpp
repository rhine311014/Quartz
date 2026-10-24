// 20261024 ZJH P2-a3 调机态左栏增删工位的组合根那一跳（见头文件）
#include "StationEdit.h"

#include "AssemblyAssembler.h"   // createAssembly / removeAssembly：装配工位那一跳
#include "Audit.h"               // foundation::Audit：清了哪几份配方记一条
#include "Logger.h"              // QZ_LOGI
#include "RecipeDoc.h"           // vision::RecipeDoc：配方文件
#include "Station.h"             // vision::isAssemblyStation / assemblyOwnerOf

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

// 20261024 ZJH 产线闸：受 PLC 控制且没接管交回假、原因写 *pErr（没给闸 = 放行）
bool lineGateOk(const StationEditHooks& hooks, QString* pErr) {
    if (!hooks.fnLineGate) return true;   // 20261024 ZJH 没给：不拦（用例 / 无头）
    QString strWhy;                       // 20261024 ZJH 不让改的原因
    if (hooks.fnLineGate(&strWhy)) return true;   // 20261024 ZJH 放行
    // 20261024 ZJH 拒：方案不动（改了重装也会被产线运行时记成欠装，方案与运行对不上）
    return fail(pErr, QCoreApplication::translate("StationEdit", "现在不能增删工位：%1（接管产线后再改）").arg(strWhy));
}

// 20261024 ZJH 评审 A-4：任一装配工位动作进行中拒（整份重装会中止在跑的动作、最多卡 3 秒；同 createAssembly 的口径）。pAsm 空 = 没在跑（不查）
bool asmIdle(const AssemblyAssembler* pAsm, QString* pErr) {
    const QString strBusy = pAsm ? pAsm->busyStation() : QString();   // 20261024 ZJH 在忙的装配工位
    if (strBusy.isEmpty()) return true;                                // 20261024 ZJH 没有：放行
    return fail(pErr, QCoreApplication::translate("StationEdit", "装配工位「%1」动作进行中：跑完再增删工位（增删要整份重装，会把在跑的动作中止）").arg(strBusy));
}

// 20261024 ZJH 全量重装 → 收尾；重装没成的原因并进告警（工位已经在 / 不在方案里，不回滚——同 createAssembly）
void reassembleAndFinish(const StationEditHooks& hooks, QStringList lstWarn, QString* pErr) {
    if (hooks.fnReassemble) {   // 20261024 ZJH 有重装：做
        QString strRe;          // 20261024 ZJH 重装没成的原因
        if (!hooks.fnReassemble(&strRe)) lstWarn << QCoreApplication::translate("StationEdit", "运行没重装成：%1").arg(strRe);
    }
    if (pErr) *pErr = lstWarn.join(QCoreApplication::translate("StationEdit", "；"));   // 20261024 ZJH 告警交出去（空 = 没有）
    if (hooks.fnAfter) hooks.fnAfter();   // 20261024 ZJH 收尾（重铺）
}

}  // namespace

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

bool addAlignStation(vision::Solution* pSol, const QString& strName, const assembly::AssemblyDef& def, const AssemblyAssembler* pAsm,
                     const StationEditHooks& hooks, QString* pErr) {
    if (pErr) pErr->clear();                       // 20261024 ZJH 成功时 *pErr 只装告警
    if (!lineGateOk(hooks, pErr)) return false;    // 20261024 ZJH ① 产线闸
    AsmTableApplyHooks asmHooks;                   // 20261024 ZJH 装配那一跳的重装 / 收尾就是这里的
    asmHooks.fnReassemble = hooks.fnReassemble;
    asmHooks.fnAfter = hooks.fnAfter;
    return createAssembly(pSol, strName, def, pAsm, asmHooks, pErr);   // 20261024 ZJH ② 忙时拒 → 方案里建 → 重装 → 收尾
}

bool addStationRow(vision::Solution* pSol, const ui::NewStationRow& row, const AssemblyAssembler* pAsm, const StationEditHooks& hooks, QString* pErr) {
    if (pErr) pErr->clear();                       // 20261024 ZJH 成功时 *pErr 只装告警
    if (!lineGateOk(hooks, pErr)) return false;    // 20261024 ZJH ① 产线闸（先于动相机段）
    if (const QString strWhy = ui::newStationRowProblem(row); !strWhy.isEmpty()) return fail(pErr, strWhy);   // 20261024 ZJH ② 行检查：没相机、位置数不对
    const QStringList lstCams = ui::cleanCameraNames(row.lstCameras);   // 20261024 ZJH 这一行的相机（去空白、去重）
    QStringList lstNewCams;                                              // 20261024 ZJH 这次才记进方案的相机（拒了要退掉）
    for (const QString& strCam : lstCams) {                              // 20261024 ZJH ③ 方案里没有的：记成模拟相机（装配工位要求相机在 cameras 段里）
        if (pSol->cameras.contains(strCam)) continue;                    // 20261024 ZJH 已有：不动
        pSol->cameras.insert(strCam, QJsonObject{{QStringLiteral("brand"), QStringLiteral("Sim")}});
        lstNewCams << strCam;
    }
    StationEditHooks hooksNoGate = hooks;   // 20261024 ZJH 闸已经过了：下面不再问一次（中间没有事件循环）
    hooksNoGate.fnLineGate = nullptr;
    const bool bOk = row.bAlign ? addAlignStation(pSol, row.strName, ui::newAlignDef(row.nPositions, lstCams), pAsm, hooksNoGate, pErr)   // 20261024 ZJH ④ 对位
                                : addInspectionStation(pSol, vision::Solution::makeInspectionStation(row.strName, lstCams), pAsm, hooksNoGate, pErr);   // 20261024 ZJH ④ 检测
    if (!bOk) {   // 20261024 ZJH 拒了：刚记进去的相机退掉（方案一个字节不动）
        for (const QString& strCam : lstNewCams) pSol->cameras.remove(strCam);
    }
    return bOk;   // 20261024 ZJH 交回
}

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
            if (vision::assemblyOwnerOf(st) == strTarget) lstGone << st.strName;
        }
        AsmTableApplyHooks asmHooks;   // 20261024 ZJH 重装与收尾放到清完配方键之后，这里先不给
        QString strAsmWarn;            // 20261024 ZJH 装配那一跳的拒因 / 告警
        if (!removeAssembly(pSol, strTarget, pAsm, asmHooks, &strAsmWarn)) return fail(pErr, strAsmWarn);   // 20261024 ZJH 忙 / 拒：方案原样
        if (!strAsmWarn.isEmpty()) lstWarn << strAsmWarn;
    } else {   // 20261024 ZJH ② 检测工位：removeStation（装配工位拥有的位置工位、被触发工位指着、对位配置用着都拒并点名）
        if (!asmIdle(pAsm, pErr)) return false;   // 20261024 ZJH 评审 A-4：装配工位动作进行中拒（装配工位那条 removeAssembly 自己查）
        QString strErr;   // 20261024 ZJH 方案拒的原因
        if (!pSol->removeStation(strTarget, nullptr, nullptr, &strErr)) return fail(pErr, strErr);
    }
    QZ_LOGI("StationEdit", QStringLiteral("删工位 %1（共 %2 个）").arg(strTarget).arg(lstGone.size()));   // i18n: skip（日志）
    // 20261024 ZJH ③ 同一流程的其它配方文件里这些工位的参数键清掉（P2a-4）；清不成的进告警，不挡删除（方案已经改了）
    QString strPurgeErr;   // 20261024 ZJH 清不成的那几份
    const QStringList lstChanged = purgeStationKeys(lstGone, sib, &strPurgeErr);
    if (!lstChanged.isEmpty()) {   // 20261024 ZJH 清了：记一条审计（哪几份）
        foundation::Audit::record(QStringLiteral("清掉删除工位的配方参数/%1").arg(strTarget), lstChanged.join(QStringLiteral("、")),   // i18n: skip（审计照旧中文）
                                  QStringLiteral("已删 %1 的参数键").arg(lstGone.join(QStringLiteral("、"))));                   // i18n: skip
    }
    if (!strPurgeErr.isEmpty()) lstWarn << strPurgeErr;
    reassembleAndFinish(hooks, lstWarn, pErr);   // 20261024 ZJH ④ 重装 → 收尾
    return true;                                 // 20261024 ZJH 已从方案里删
}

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
            lstBad << QCoreApplication::translate("StationEdit", "%1（%2）").arg(strFile, strErr);
            continue;
        }
        if (doc.strFlow != sib.strFlow) continue;   // 20261024 ZJH 别的流程：不碰（同名工位是另一条线的）
        bool bChanged = false;                      // 20261024 ZJH 这份删没删
        for (auto it = doc.mapParams.begin(); it != doc.mapParams.end();) {   // 20261024 ZJH 逐个键
            // 20261024 ZJH 「工位/节点」的工位 = 最后一个 / 之前（节点名不含 /；评审 A-2：工位名含 / 时按第一个 / 切会误删别的工位）；整段比：S1 不吃 S10
            const QString strOwner = it.key().left(it.key().lastIndexOf(QLatin1Char('/')));
            if (lstStations.contains(strOwner)) {   // 20261024 ZJH 删掉的工位：去掉
                it = doc.mapParams.erase(it);
                bChanged = true;
            } else {
                ++it;   // 20261024 ZJH 留着
            }
        }
        if (!bChanged) continue;   // 20261024 ZJH 没东西可清：不重写（不动时间戳）
        if (!doc.save(strPath, &strErr)) {   // 20261024 ZJH 写不成：记下
            lstBad << QCoreApplication::translate("StationEdit", "%1（%2）").arg(strFile, strErr);
            continue;
        }
        lstChanged << strFile;   // 20261024 ZJH 改过了
    }
    if (!lstBad.isEmpty() && pErr) {   // 20261024 ZJH 点名清不成的
        *pErr = QCoreApplication::translate("StationEdit", "这几份配方里删掉的工位参数没清成（同名再建时会被捡回去）：%1").arg(lstBad.join(QCoreApplication::translate("StationEdit", "；")));
    }
    return lstChanged;   // 20261024 ZJH 交回
}

}  // namespace quartz::app
