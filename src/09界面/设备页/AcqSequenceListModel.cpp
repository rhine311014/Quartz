#include "AcqSequenceListModel.h"
#include "AcqSequence.h"   // 20261014 ZJH 序列读入、问题、图像名
#include "Audit.h"         // 20261014 ZJH 导入记审计
#include "AssemblyDef.h"   // 20261014 ZJH 评审 B-I3：哪些装配工位引用这条序列

#include <QCoreApplication>   // 20261014 ZJH 界面文字的翻译
#include <QFileInfo>   // 20261014 ZJH 从路径取文件名
#include <QJsonDocument>   // 20261014 ZJH 解析导入的文件
#include <QJsonObject>   // 20261014 ZJH 序列与采集段
#include <QJsonParseError>   // 20261014 ZJH 坏 JSON 点名到第几个字符

namespace quartz::ui {   // 20261014 ZJH 界面层（纯逻辑，不碰控件）

// 20261014 ZJH 列表行（见头文件）
QVector<AcqSequenceRow> acqSequenceRows(const vision::Solution& sol, const QMap<QString, int>& mapIoLights) {
    QVector<AcqSequenceRow> vec;                                    // 20261014 ZJH 行
    for (const QString& strName : vision::acqSequenceNames(sol)) {  // 20261014 ZJH 按名字升序
        AcqSequenceRow row;                                         // 20261014 ZJH 一行
        row.strName = strName;   // 20261014 ZJH 序列名
        vision::AcqSequence seq;                                    // 20261014 ZJH 读出的序列
        QString strErr;                                             // 20261014 ZJH 读不进的原因
        if (vision::acqSequenceOf(sol, strName, &seq, &strErr)) {   // 20261014 ZJH 读得进：数通道、列图像名、校验
            row.nLanes = static_cast<int>(seq.vecLanes.size());   // 20261014 ZJH 通道数
            row.lstImages = vision::acqImageNames(seq);   // 20261014 ZJH 图像名（按通道、动作先后）
            vision::AcqCheckContext ctx = vision::acqCheckContextOf(sol);   // 20261014 ZJH 方案上下文
            ctx.mapIoLights = mapIoLights;                              // 20261014 ZJH 评审 B-I4：装配好的光源路数
            row.lstProblems = vision::acqSequenceProblems(seq, ctx);   // 20261014 ZJH 全部问题（空 = 可用）
        } else {                                                    // 20261014 ZJH 读不进：算一条问题
            row.lstProblems << strErr;   // 20261014 ZJH 读不进的原因（已点名 JSON 路径）
        }
        vec << row;   // 20261014 ZJH 收下
    }
    return vec;                                                     // 20261014 ZJH 交回
}

// 20261014 ZJH 从文件路径取序列名（见头文件）
QString acqSequenceNameOfFile(const QString& strPath) {
    const QFileInfo fi(strPath);                                    // 20261014 ZJH 文件名
    QString strName = fi.fileName();                                // 20261014 ZJH 含扩展名
    if (strName.endsWith(QStringLiteral(".seq"), Qt::CaseInsensitive)) strName.chop(4);   // 20261014 ZJH 去 .seq
    else if (strName.endsWith(QStringLiteral(".json"), Qt::CaseInsensitive)) strName.chop(5);   // 20261014 ZJH 评审 B-m7：去 .json
    return strName.trimmed();                                       // 20261014 ZJH 交回
}

// 20261014 ZJH 引用这条序列的装配工位（见头文件）：只看现有的拍照阶段
QStringList acqSequenceUsers(const vision::Solution& sol, const QString& strName) {
    QStringList lst;                                                // 20261014 ZJH 引用它的装配工位
    for (const vision::StationDef& st : sol.stations) {             // 20261014 ZJH 逐个工位
        assembly::AssemblyDef d;                                    // 20261014 ZJH 装配定义（不是装配工位读不出，跳过）
        if (assembly::assemblyDefOf(st, &d, nullptr) && d.liveAcqSequences().values().contains(strName)) lst << st.strName;   // 20261014 ZJH 是装配工位、且现有阶段用着它：收下名字
    }
    return lst;                                                     // 20261014 ZJH 交回
}

namespace {   // 20261014 ZJH 本文件私有：读导入文件、审计摘要

// 20261014 ZJH 评审 B-I3a：读一份导入文件——名字非空、是 JSON 对象、结构读得进；导入与「导入后的问题」共用（报错同一句）
bool parseImport(const QString& strName, const QByteArray& baJson, QJsonObject* pObj, vision::AcqSequence* pSeq, QString* pErr) {
    if (strName.trimmed().isEmpty()) {                              // 20261014 ZJH 名字空
        if (pErr) *pErr = QCoreApplication::translate("AcqSequenceListModel", "序列名为空");   // 20261014 ZJH 说清楚
        return false;                                               // 20261014 ZJH 读不进
    }
    QJsonParseError pe;                                             // 20261014 ZJH JSON 解析结果
    const QJsonDocument doc = QJsonDocument::fromJson(baJson, &pe);  // 20261014 ZJH 解析文件内容
    if (pe.error != QJsonParseError::NoError || !doc.isObject()) {  // 20261014 ZJH 不是 JSON 对象（MERLIC 手册样例三少逗号就是这种）
        if (pErr) *pErr = QCoreApplication::translate("AcqSequenceListModel", "「%1」不是合法的 JSON 对象：%2（第 %3 个字符附近）").arg(strName, pe.errorString()).arg(pe.offset);   // 20261014 ZJH 点名序列名、解析器原因与位置
        return false;                                               // 20261014 ZJH 读不进
    }
    if (!vision::acqSequenceFromJson(strName, doc.object(), pSeq, pErr)) return false;   // 20261014 ZJH 结构读不进（认不得的键 / 动作、主版本不是 2 …）：原因已点名 JSON 路径
    *pObj = doc.object();                                           // 20261014 ZJH 原样内容（存进方案用）
    return true;                                                    // 20261014 ZJH 读得进
}

// 20261014 ZJH 评审 B-m10：一条序列的摘要（审计用，照旧中文）：「N 条通道，图 a、b」；读不进写「读不进」
QString seqSummary(const QJsonObject& o) {
    vision::AcqSequence seq;                                        // 20261014 ZJH 读
    if (!vision::acqSequenceFromJson(QString(), o, &seq, nullptr)) return QStringLiteral("读不进");   // i18n: skip（审计照旧中文）
    return QStringLiteral("%1 条通道，图 %2").arg(seq.vecLanes.size()).arg(vision::acqImageNames(seq).join(QStringLiteral("、")));   // i18n: skip（审计照旧中文）
}

}   // namespace

// 20261014 ZJH 导入一份序列文件（见头文件）
AcqImportResult importAcqSequence(vision::Solution* pSol, const QString& strName, const QByteArray& baJson, bool bOverwrite, QString* pErr,
                                  const QString& strSource) {   // 20261014 ZJH strSource：来源文件（只进审计）
    if (!pSol) { if (pErr) *pErr = QCoreApplication::translate("AcqSequenceListModel", "没有方案"); return AcqImportResult::Bad; }   // 20261014 ZJH 防空
    QJsonObject objNew;                                             // 20261014 ZJH 文件的原样内容
    vision::AcqSequence seq;                                        // 20261014 ZJH 结构要读得进
    if (!parseImport(strName, baJson, &objNew, &seq, pErr)) return AcqImportResult::Bad;   // 20261014 ZJH 读不进：不导（原因已写）
    QJsonObject acq = pSol->acquisition;                            // 20261014 ZJH 采集段
    QJsonObject seqs = acq.value(QStringLiteral("sequences")).toObject();   // 20261014 ZJH 全部序列（没有 = 空对象）
    const bool bHad = seqs.contains(strName);                       // 20261014 ZJH 已有同名
    if (bHad && !bOverwrite) return AcqImportResult::Exists;        // 20261014 ZJH 没让覆盖：不动
    if (bHad && seqs.value(strName).toObject() == objNew) return AcqImportResult::Unchanged;   // 20261014 ZJH 一模一样：不置脏（评审 B-I3c：单独报，调用方不重装）
    const QString strBefore = bHad ? seqSummary(seqs.value(strName).toObject()) : QStringLiteral("（无）");   // 20261014 ZJH 评审 B-m10 改前摘要   // i18n: skip（审计）
    seqs.insert(strName, objNew);                             // 20261014 ZJH 原样存（$schema 等一并留着）
    acq.insert(QStringLiteral("sequences"), seqs);   // 20261014 ZJH 放回采集段
    pSol->acquisition = acq;   // 20261014 ZJH 写进方案
    pSol->markDirty();                                              // 20261014 ZJH 随方案存盘
    // 20261014 ZJH 评审 B-m10：改前 / 改后写摘要，改后带来源文件（事后查得到是哪份文件把序列改成这样的）
    const QString strAfter = strSource.isEmpty() ? seqSummary(objNew)
                                                 : QStringLiteral("导入 %1：%2").arg(strSource, seqSummary(objNew));   // i18n: skip（审计）
    foundation::Audit::record(QStringLiteral("采集序列 %1").arg(strName), strBefore, strAfter);   // i18n: skip（审计）
    return AcqImportResult::Ok;                                     // 20261014 ZJH 写进去了
}

// 20261014 ZJH 这份文件导入后会有的问题（见头文件）：不动方案、不记审计
bool acqImportProblems(const vision::Solution& sol, const QString& strName, const QByteArray& baJson, const QMap<QString, int>& mapIoLights,
                       QStringList* pProblems, QString* pErr) {   // 20261014 ZJH pProblems：问题（空 = 可用）；pErr：读不进的原因
    QJsonObject obj;                                                // 20261014 ZJH 文件的原样内容（这里只要读得进）
    vision::AcqSequence seq;                                        // 20261014 ZJH 读出的序列
    if (!parseImport(strName, baJson, &obj, &seq, pErr)) return false;   // 20261014 ZJH 读不进（原因已写）
    vision::AcqCheckContext ctx = vision::acqCheckContextOf(sol);   // 20261014 ZJH 方案上下文（相机、参数集、IO 设备：与导入哪份序列无关）
    ctx.mapIoLights = mapIoLights;                                  // 20261014 ZJH 装配好的光源路数（给了才核上限）
    if (pProblems) *pProblems = vision::acqSequenceProblems(seq, ctx);   // 20261014 ZJH 全部问题（空 = 可用）
    return true;                                                    // 20261014 ZJH 读得进
}

}   // namespace quartz::ui
