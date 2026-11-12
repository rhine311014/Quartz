// 20261112 ZJH 走查 D：单模板 ↔ 清单写法转换时版本记录的迁移。口径见 TemplateConvert.h
#include "TemplateConvert.h"

#include <QCoreApplication>   // 界面文字翻译
#include <algorithm>          // std::max

namespace quartz::ui {

// 20261112 ZJH 单模板时期的标记值
QString eraSingleTag() { return QStringLiteral("single"); }
// 20261112 ZJH 多模板时期的标记值
QString eraMultiTag() { return QStringLiteral("multi"); }
// 20261112 ZJH 转换自动登记那一版的种类
QString convertKindTag() { return QStringLiteral("convert"); }

// 20261112 ZJH 时期的界面用语
QString eraLabelOf(const QString& strEra) {
    if (strEra == eraSingleTag()) return QCoreApplication::translate("quartz::ui::TemplateConvert", "单模板时期");   // 20261112 ZJH 转成多模板之前的版本
    if (strEra == eraMultiTag()) return QCoreApplication::translate("quartz::ui::TemplateConvert", "多模板时期");    // 20261112 ZJH 转成多模板之后做的版本（转换又被撤销了）
    return QString();   // 20261112 ZJH 同一时期：不标
}

// 20261112 ZJH 单模板 → 清单：改版本表（见头文件）
bool applyConvertForward(QVector<vision::TemplateVersion>* pVersions, QJsonObject* pLastBacktest, const ConvertAuto& autoReg, ConvertTrace* pTrace) {
    if (!pVersions || !pLastBacktest || !pTrace) return false;   // 20261112 ZJH 没给输出：做不了
    // 20261112 ZJH 转换前线上是哪一版：标记之前先算（比的是转换前的建模键现值）；没训练过的原模板没有「线上版本」
    const int nOldOnline = autoReg.bRegister ? vision::onlineVersion(*pVersions, autoReg.paramsBefore) : 0;
    int nMax = 0;   // 20261112 ZJH 已有最大版本号（登记的新版本号 = 它 + 1）
    for (vision::TemplateVersion& v : *pVersions) {   // 20261112 ZJH 逐个版本
        nMax = std::max(nMax, v.nVersion);   // 20261112 ZJH 记最大号
        if (v.strEra == eraMultiTag()) v.strEra.clear();                // 20261112 ZJH 多模板时期的老版本（撤销转换时留下的）：现在又是多模板写法，标记清掉
        else if (v.strEra.isEmpty()) v.strEra = eraSingleTag();         // 20261112 ZJH 转换前的版本：单模板时期（不给撤回）
    }
    // 20261112 ZJH 重做时沿用上一次登记的号（撤销把它去掉了、号空着）——转换之后做的版本（v5…）排在它后面，版本表来回撤 / 重做逐字不变；号被占了就取最大号 + 1
    int nWantedNo = pTrace->nAutoVersion;   // 20261112 ZJH 上一次登记的号（第一次转换 = 0）
    for (const vision::TemplateVersion& v : *pVersions) { if (v.nVersion == nWantedNo) nWantedNo = 0; }   // 20261112 ZJH 号已被占：不沿用
    pTrace->nOldOnline = nOldOnline;   // 20261112 ZJH 记下转换前线上版本号（撤销时改回回测绑的版本号）
    pTrace->nAutoVersion = 0;          // 20261112 ZJH 先当没登记
    if (!autoReg.bRegister) return true;   // 20261112 ZJH 原模板没训练过：只迁老版本，不造新的
    vision::TemplateVersion vNew;      // 20261112 ZJH 自动登记的一版：第 0 份此刻的样子
    vNew.nVersion = nWantedNo > 0 ? nWantedNo : nMax + 1;   // 20261112 ZJH 号 = 沿用的号，没有就最大号 + 1
    vNew.nTimeMs = autoReg.nTimeMs;    // 20261112 ZJH 转换时刻
    vNew.strUser = autoReg.strUser;    // 20261112 ZJH 谁转的
    vNew.strNote = autoReg.strNote;    // 20261112 ZJH 「转为多模板时自动登记」
    vNew.strKind = convertKindTag();   // 20261112 ZJH 种类：转换
    vNew.params = autoReg.params;      // 20261112 ZJH 转换后第 0 份的建模键快照（与线上方案逐键相同，onlineVersion 认得出）
    vNew.files = autoReg.files;        // 20261112 ZJH 用到的文件（路径与指纹原样：文件没动，只是换了条目键）
    // 20261112 ZJH 最近一次回测绑着转换前线上那一版（红标 / 「已生效但比调之前差」只在线上就是它时才说）：模型没变，回测一并改绑到登记的这一版，
    // 登记的那一版也带上这次回测——转换之后「回测状态」不变成「还没回测过」
    if (nOldOnline > 0 && !pLastBacktest->isEmpty() && pLastBacktest->value(QStringLiteral("version")).toInt() == nOldOnline) {
        pLastBacktest->insert(QStringLiteral("version"), vNew.nVersion);   // 20261112 ZJH 改绑
        vNew.backtest = *pLastBacktest;                                    // 20261112 ZJH 这一版的回测 = 这次回测（已改绑）
    }
    qsizetype nAt = pVersions->size();   // 20261112 ZJH 插在哪：保持版本表按号从小到大（沿用旧号时它排在转换之后做的版本前面）
    for (qsizetype i = 0; i < pVersions->size(); ++i) { if (pVersions->at(i).nVersion > vNew.nVersion) { nAt = i; break; } }
    pVersions->insert(nAt, vNew);      // 20261112 ZJH 收进版本表
    pTrace->nAutoVersion = vNew.nVersion;   // 20261112 ZJH 记下登记的版本号（撤销时凭它去掉）
    return true;
}

// 20261112 ZJH 撤销转换：改版本表（见头文件）
bool applyConvertBack(QVector<vision::TemplateVersion>* pVersions, QJsonObject* pLastBacktest, const ConvertTrace& trace) {
    if (!pVersions || !pLastBacktest) return false;   // 20261112 ZJH 没给输出：做不了
    if (trace.nAutoVersion > 0) {   // 20261112 ZJH 转换时登记过一版：去掉它（凭号和种类，不误伤别的版本）
        for (qsizetype i = 0; i < pVersions->size(); ++i) {
            if (pVersions->at(i).nVersion == trace.nAutoVersion && pVersions->at(i).strKind == convertKindTag()) { pVersions->removeAt(i); break; }
        }
    }
    for (vision::TemplateVersion& v : *pVersions) {   // 20261112 ZJH 逐个版本改时期标记
        if (v.strEra == eraSingleTag()) v.strEra.clear();           // 20261112 ZJH 单模板时期的版本：节点又是单模板了，标记清掉（可以撤回了）
        else if (v.strEra.isEmpty()) v.strEra = eraMultiTag();      // 20261112 ZJH 转换之后做的版本（没有标记）：现在节点是单模板，它们是多模板时期的
    }
    // 20261112 ZJH 最近一次回测绑着登记的那一版：改绑回转换前线上那一版（转换前没有线上版本就去掉绑定）
    if (trace.nAutoVersion > 0 && !pLastBacktest->isEmpty() && pLastBacktest->value(QStringLiteral("version")).toInt() == trace.nAutoVersion) {
        if (trace.nOldOnline > 0) pLastBacktest->insert(QStringLiteral("version"), trace.nOldOnline);
        else pLastBacktest->remove(QStringLiteral("version"));
    }
    return true;
}

// 20261112 ZJH 迁移一次（见头文件）
bool convertVersionsMove(vision::TemplateVersionStore& store, const TemplateEntry& eFrom, const TemplateEntry& eTo, bool bForward, const ConvertAuto& autoReg,
                         ConvertTrace* pTrace, const SlotClearFn& fnClear, QString* pWhy) {
    if (!pTrace) return false;   // 20261112 ZJH 没给记录：做不了
    QString strArchivedAtTo;     // 20261112 ZJH 本次在目标位置挤走的遗留清单
    const bool bSharedBack = pTrace->bKeepOld && !bForward;   // 20261112 ZJH 遗留修 1：共用清单的撤销——原键下留着的那份就是自己转换前的，直接覆盖，不当遗留清单收走
    if (fnClear && !bSharedBack && !fnClear(eTo, &strArchivedAtTo, pWhy)) return false;   // 20261112 ZJH 目标位置被活条目占着 / 属主不明：这一步做不了
    ConvertTrace tmp = *pTrace;  // 20261112 ZJH 在副本上记：失败时原记录不动
    QString strErr;              // 20261112 ZJH 迁不动的原因
    const bool bOk = store.moveEntryEdited(
        eFrom.strStation, eFrom.fileKey(), eTo.fileKey(), eTo.key(), bForward && autoReg.bRegister,
        [&](QVector<vision::TemplateVersion>* pVec, QJsonObject* pLast, QString*) {   // 20261112 ZJH 搬之前改版本表
            return bForward ? applyConvertForward(pVec, pLast, autoReg, &tmp) : applyConvertBack(pVec, pLast, tmp);
        },
        &strErr, pTrace->bKeepOld && bForward, bSharedBack);   // 20261112 ZJH 遗留修 1：共用时转换留旧清单、撤销覆盖原键
    if (!bOk) {   // 20261112 ZJH 没迁成：挤走的遗留清单放回原位，整步不生效
        if (!strArchivedAtTo.isEmpty()) {
            QString strBack;   // 20261112 ZJH 放不回的原因（只在失败路径，不再往外说）
            store.restoreArchived(strArchivedAtTo, eTo.strStation, eTo.fileKey(), &strBack);
        }
        if (pWhy) *pWhy = strErr;   // 20261112 ZJH 说迁不动的原因
        return false;
    }
    // 20261112 ZJH 对头那一步在 eFrom 位置挤走过的遗留清单：搬走之后那里空了，放回去（放不回也不算失败：版本照搬了，遗留清单留在 .orphan 里）
    QString& strWaiting = bForward ? tmp.strArchivedAtOld : tmp.strArchivedAtNew;   // 20261112 ZJH 对头那步挤走的
    if (!strWaiting.isEmpty()) {
        QString strBack;   // 20261112 ZJH 放不回的原因
        if (store.restoreArchived(strWaiting, eFrom.strStation, eFrom.fileKey(), &strBack)) strWaiting.clear();   // 20261112 ZJH 放回了：记录清掉
    }
    (bForward ? tmp.strArchivedAtNew : tmp.strArchivedAtOld) = strArchivedAtTo;   // 20261112 ZJH 记下本次挤走的（对头那一步放回它）
    *pTrace = tmp;   // 20261112 ZJH 成功：记录生效
    return true;
}

}   // namespace quartz::ui
