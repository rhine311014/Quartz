#include "AcqSequenceListModel.h"
#include "AcqSequence.h"   // 20261014 ZJH 序列读入、问题、图像名
#include "Audit.h"         // 20261014 ZJH 导入记审计

#include <QCoreApplication>   // 20261014 ZJH 界面文字的翻译
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>

namespace quartz::ui {

QVector<AcqSequenceRow> acqSequenceRows(const vision::Solution& sol) {
    QVector<AcqSequenceRow> vec;                                    // 20261014 ZJH 行
    for (const QString& strName : vision::acqSequenceNames(sol)) {  // 20261014 ZJH 按名字升序
        AcqSequenceRow row;                                         // 20261014 ZJH 一行
        row.strName = strName;
        vision::AcqSequence seq;                                    // 20261014 ZJH 读出的序列
        QString strErr;                                             // 20261014 ZJH 读不进的原因
        if (vision::acqSequenceOf(sol, strName, &seq, &strErr)) {   // 20261014 ZJH 读得进：数通道、列图像名、校验
            row.nLanes = static_cast<int>(seq.vecLanes.size());
            row.lstImages = vision::acqImageNames(seq);
            row.lstProblems = vision::acqSequenceProblems(seq, vision::acqCheckContextOf(sol));
        } else {                                                    // 20261014 ZJH 读不进：算一条问题
            row.lstProblems << strErr;
        }
        vec << row;
    }
    return vec;                                                     // 20261014 ZJH 交回
}

QString acqSequenceNameOfFile(const QString& strPath) {
    const QFileInfo fi(strPath);                                    // 20261014 ZJH 文件名
    QString strName = fi.fileName();                                // 20261014 ZJH 含扩展名
    if (strName.endsWith(QStringLiteral(".seq"), Qt::CaseInsensitive)) strName.chop(4);   // 20261014 ZJH 去 .seq
    return strName.trimmed();                                       // 20261014 ZJH 交回
}

AcqImportResult importAcqSequence(vision::Solution* pSol, const QString& strName, const QByteArray& baJson, bool bOverwrite, QString* pErr) {
    if (!pSol) { if (pErr) *pErr = QCoreApplication::translate("AcqSequenceListModel", "没有方案"); return AcqImportResult::Bad; }   // 20261014 ZJH 防空
    if (strName.trimmed().isEmpty()) {                              // 20261014 ZJH 名字空
        if (pErr) *pErr = QCoreApplication::translate("AcqSequenceListModel", "序列名为空");
        return AcqImportResult::Bad;
    }
    QJsonParseError pe;                                             // 20261014 ZJH JSON 解析结果
    const QJsonDocument doc = QJsonDocument::fromJson(baJson, &pe);
    if (pe.error != QJsonParseError::NoError || !doc.isObject()) {  // 20261014 ZJH 不是 JSON 对象（MERLIC 手册样例三少逗号就是这种）
        if (pErr) *pErr = QCoreApplication::translate("AcqSequenceListModel", "「%1」不是合法的 JSON 对象：%2（第 %3 个字符附近）").arg(strName, pe.errorString()).arg(pe.offset);
        return AcqImportResult::Bad;
    }
    vision::AcqSequence seq;                                        // 20261014 ZJH 结构要读得进
    QString strErr;
    if (!vision::acqSequenceFromJson(strName, doc.object(), &seq, &strErr)) {
        if (pErr) *pErr = strErr;
        return AcqImportResult::Bad;
    }
    QJsonObject acq = pSol->acquisition;                            // 20261014 ZJH 采集段
    QJsonObject seqs = acq.value(QStringLiteral("sequences")).toObject();
    const bool bHad = seqs.contains(strName);                       // 20261014 ZJH 已有同名
    if (bHad && !bOverwrite) return AcqImportResult::Exists;        // 20261014 ZJH 没让覆盖：不动
    if (bHad && seqs.value(strName).toObject() == doc.object()) return AcqImportResult::Ok;   // 20261014 ZJH 一模一样：不置脏
    seqs.insert(strName, doc.object());                             // 20261014 ZJH 原样存（$schema 等一并留着）
    acq.insert(QStringLiteral("sequences"), seqs);
    pSol->acquisition = acq;
    pSol->markDirty();                                              // 20261014 ZJH 随方案存盘
    foundation::Audit::record(QStringLiteral("采集序列 %1").arg(strName),   // i18n: skip（审计）
                              bHad ? QStringLiteral("（旧）") : QStringLiteral("（无）"),   // i18n: skip（审计）
                              QStringLiteral("导入"));                        // i18n: skip（审计）
    return AcqImportResult::Ok;                                     // 20261014 ZJH 写进去了
}

}   // namespace quartz::ui
