#include "RecordExport.h"
#include "RecordStore.h"
#include "CheckItem.h"   // 20260928 ZJH ⑤b P5a：instanceTagText
#include <QDateTime>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>   // 20261021 ZJH HC13-P5：判普通数字（防公式注入）
#include <QSaveFile>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QStringList>
#include <atomic>
#include <cmath>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::app {

namespace {

std::atomic<quint64> s_nExportSeq{0};

// 20260927 ZJH 图的去向：库里是数，表里写人话
QString imageStateText(int n) {
    switch (static_cast<ImageState>(n)) {
    case ImageState::None:     return QString();
    case ImageState::Queued:   return QStringLiteral("已存");   // 20260930 ZJH P6f：导出 CSV（裁定 P6-g）（i18n: skip）
    case ImageState::Rejected: return QStringLiteral("被拒");   // 20260930 ZJH P6f：导出 CSV（裁定 P6-g）（i18n: skip）
    case ImageState::Failed:   return QStringLiteral("写失败");   // 20260930 ZJH P6f：导出 CSV（裁定 P6-g）（i18n: skip）
    case ImageState::Purged:   return QStringLiteral("已清理");   // 20260930 ZJH P6f：导出 CSV（裁定 P6-g）（i18n: skip）
    case ImageState::Gated:    return QStringLiteral("停存");   // 20260930 ZJH P6f：导出 CSV（裁定 P6-g）（i18n: skip）
    }
    return QString::number(n);
}

// 20260927 ZJH 判定：超时（没帧）/ 中止 / OK / NG
QString verdictText(bool bOk, bool bAborted, bool bHasFrame) {
    if (!bHasFrame) return QStringLiteral("超时");   // 20260930 ZJH P6f：导出 CSV（裁定 P6-g）（i18n: skip）
    if (bAborted) return QStringLiteral("中止");   // 20260930 ZJH P6f：导出 CSV（裁定 P6-g）（i18n: skip）
    return bOk ? QStringLiteral("OK") : QStringLiteral("NG");
}

// 20260927 ZJH 检查项 JSON 摊成一格：「直径=12.5 mm [12~13] OK; 宽度=— NG」——一行一件，人眼看得懂，也能再切
QString itemsText(const QString& strJson) {
    if (strJson.isEmpty()) return QString();
    QStringList lst;
    const QJsonArray arr = QJsonDocument::fromJson(strJson.toUtf8()).array();
    for (const QJsonValue& v : arr) {
        const QJsonObject o = v.toObject();
        QString s;
        // 20260928 ZJH ⑤b R1 / R13：逐个检测的项带序号前缀——变长写「#3 」、穴位写「3 号穴 」（与界面、图上标签同一记法）；不是逐个的项照旧
        if (o.contains(QStringLiteral("k"))) {
            const int nK = o.value(QStringLiteral("k")).toInt();
            s = abi::instanceTagText(nK - 1, o.value(QStringLiteral("cv")).toInt() != 0, true) + QLatin1Char(' ');   // 20260928 ZJH ⑤b P5a：写法只在一处定义（k 是 1 起）；20260930 ZJH P6h：导出留中文（P6-g）
        }
        s += o.value(QStringLiteral("i")).toString() + QLatin1Char('=');
        s += o.value(QStringLiteral("v")).isDouble() ? QString::number(o.value(QStringLiteral("v")).toDouble(), 'g', 10) : QStringLiteral("—");
        if (o.contains(QStringLiteral("u"))) s += QLatin1Char(' ') + o.value(QStringLiteral("u")).toString();
        if (o.contains(QStringLiteral("lo")) || o.contains(QStringLiteral("hi"))) {
            s += QStringLiteral(" [%1~%2]")
                     .arg(o.contains(QStringLiteral("lo")) ? QString::number(o.value(QStringLiteral("lo")).toDouble(), 'g', 10) : QString(),
                          o.contains(QStringLiteral("hi")) ? QString::number(o.value(QStringLiteral("hi")).toDouble(), 'g', 10) : QString());
        }
        // 20260929 ZJH P5d（裁定 P5-n）：提示项（合格且 w）写「提示」；NG 压过提示（ok 为 0 时不看 w）
        const bool bItemOk = o.value(QStringLiteral("ok")).toInt() != 0;
        s += !bItemOk ? QStringLiteral(" NG") : (o.value(QStringLiteral("w")).toInt() != 0 ? QStringLiteral(" 提示") : QStringLiteral(" OK"));   // 20260930 ZJH P6f：导出 CSV（裁定 P6-g）（i18n: skip）
        // 20260928 ZJH ⑤b：引擎给没跑成的那一个补的占位项带原因（「#3 宽度=— NG · 超时（工位截止时间已过）」）——光一个「—」看不出是没量还是量不到
        if (o.contains(QStringLiteral("nt"))) s += QStringLiteral(" · ") + o.value(QStringLiteral("nt")).toString();
        lst << s;
    }
    return lst.join(QStringLiteral("; "));
}

// 20260928 ZJH ④ 不适用的节点摊成一格：「乙:不适用：条件「反面门」没放行（读到「正面」）; 丙:…」——哪一项这一件没检、为什么。
// ⑤b 起还有「没有可测」的（「卡尺:没有可测：「形状匹配」一个都没找到」），原因串自带开头词，照样摊
QString skipsText(const QString& strJson) {
    if (strJson.isEmpty()) return QString();
    QStringList lst;
    const QJsonArray arr = QJsonDocument::fromJson(strJson.toUtf8()).array();
    for (const QJsonValue& v : arr) {
        const QJsonObject o = v.toObject();
        QString s = o.value(QStringLiteral("n")).toString();
        if (o.contains(QStringLiteral("e"))) s += QLatin1Char(':') + o.value(QStringLiteral("e")).toString();
        lst << s;
    }
    return lst.join(QStringLiteral("; "));
}

QString failsText(const QString& strJson) {
    if (strJson.isEmpty()) return QString();
    QStringList lst;
    const QJsonArray arr = QJsonDocument::fromJson(strJson.toUtf8()).array();
    for (const QJsonValue& v : arr) {
        const QJsonObject o = v.toObject();
        QString s = o.value(QStringLiteral("n")).toString() + QLatin1Char('(') + o.value(QStringLiteral("st")).toString() + QLatin1Char(')');
        if (o.contains(QStringLiteral("e"))) s += QLatin1Char(':') + o.value(QStringLiteral("e")).toString();
        lst << s;
    }
    return lst.join(QStringLiteral("; "));
}

}

QString csvField(const QString& s) {
    // 20261021 ZJH HC13-P5（设计 R5-1）：防公式注入——以 = + - @ 制表符 回车开头、又不是普通数字的格，Excel / WPS 打开会当公式执行
    //（节点名 / 检查项名 / 配方名都是现场可改的文字，「=HYPERLINK(…)」这类能被带进导出文件）。前面加一个 ' 并加引号：表格软件按文字显示。
    // 负数测量值（-0.05、-1e-3）照常是数字，不加
    static const QRegularExpression s_reNumber(QStringLiteral(R"re(^[+-]?(\d+\.?\d*|\.\d+)([eE][+-]?\d+)?$)re"));   // 20261021 ZJH 普通数字
    bool bFormula = false;   // 20261021 ZJH 像不像公式
    if (!s.isEmpty()) {
        const QChar c0 = s.front();   // 20261021 ZJH 首字符
        const bool bLead = c0 == QLatin1Char('=') || c0 == QLatin1Char('+') || c0 == QLatin1Char('-') || c0 == QLatin1Char('@')
                           || c0 == QLatin1Char('\t') || c0 == QLatin1Char('\r');
        bFormula = bLead && !s_reNumber.match(s).hasMatch();
    }
    const bool bQuote = bFormula || s.contains(QLatin1Char(',')) || s.contains(QLatin1Char('"')) || s.contains(QLatin1Char('\n'))
                        || s.contains(QLatin1Char('\r')) || (!s.isEmpty() && (s.front().isSpace() || s.back().isSpace()));
    if (!bQuote) return s;
    QString t = s;
    t.replace(QLatin1Char('"'), QStringLiteral("\"\""));
    if (bFormula) t.prepend(QLatin1Char('\''));   // 20261021 ZJH 公式：前面加 '
    return QLatin1Char('"') + t + QLatin1Char('"');
}

bool exportRecordsCsv(const QString& strDbPath, const QDate& dFrom, const QDate& dTo, const QString& strStation,
                      const QString& strFile, QString* pErr, int* pRows) {
    if (pRows) *pRows = 0;
    const auto fail = [pErr](const QString& s) { if (pErr) *pErr = s; return false; };
    if (!QFileInfo::exists(strDbPath)) return fail(QCoreApplication::translate("quartz::app::RecordExport", "还没有记录库：%1").arg(strDbPath));
    if (!dFrom.isValid() || !dTo.isValid() || dFrom > dTo) return fail(QCoreApplication::translate("quartz::app::RecordExport", "日期范围不对"));
    const QString strConn = QStringLiteral("quartz_export_%1").arg(++s_nExportSeq);
    bool bOk = false;
    {
        QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), strConn);
        // 20260927 ZJH 只读打开：导出绝不该改库（也就不会跟写库线程抢写锁）
        db.setConnectOptions(QStringLiteral("QSQLITE_OPEN_READONLY"));
        db.setDatabaseName(strDbPath);
        if (!db.open()) {
            const QString strErr = db.lastError().text();
            db = QSqlDatabase();
            QSqlDatabase::removeDatabase(strConn);
            return fail(QCoreApplication::translate("quartz::app::RecordExport", "打不开记录库：%1").arg(strErr));
        }
        {
            // 20260928 ZJH ④：「不适用的节点」列是后补的可空列（RecordStore 开库时幂等补，不升 schema）。只读连接不补，
            // 没补过的老库（本版写库线程还没开过它）照样能导：缺列时选 NULL，CSV 形状不变（新列一律追加在末尾）
            bool bHasSkips = false;
            {
                QSqlQuery qTableInfo(db);   // 20260928 ZJH 不能叫 qInfo：那是 Qt 的日志宏
                if (qTableInfo.exec(QStringLiteral("PRAGMA table_info(runs)"))) {
                    while (qTableInfo.next()) {
                        if (qTableInfo.value(1).toString() == QLatin1String("skips")) bHasSkips = true;
                    }
                }
            }
            QSqlQuery q(db);
            q.setForwardOnly(true);   // 20260927 ZJH 几十万行也不整批缓存
            QString strSql = QStringLiteral(
                "SELECT ts_ms, station, recipe, part_no, run_seq, ok, aborted, has_frame, total_us, origin, image, image_state, items, fails, %1 "
                "FROM runs WHERE day >= ? AND day <= ?").arg(bHasSkips ? QStringLiteral("skips") : QStringLiteral("NULL"));
            if (!strStation.isEmpty()) strSql += QStringLiteral(" AND station = ?");
            strSql += QStringLiteral(" ORDER BY ts_ms, id");
            q.prepare(strSql);
            q.addBindValue(dFrom.toString(QStringLiteral("yyyy-MM-dd")));
            q.addBindValue(dTo.toString(QStringLiteral("yyyy-MM-dd")));
            if (!strStation.isEmpty()) q.addBindValue(strStation);
            if (!q.exec()) {
                if (pErr) *pErr = QCoreApplication::translate("quartz::app::RecordExport", "查询失败：%1").arg(q.lastError().text());
            } else {
                QSaveFile f(strFile);
                if (!f.open(QIODevice::WriteOnly)) {
                    if (pErr) *pErr = QCoreApplication::translate("quartz::app::RecordExport", "写不了 %1：%2").arg(strFile, f.errorString());
                } else {
                    f.write("\xEF\xBB\xBF");   // 20260927 ZJH UTF-8 BOM：Excel 认了才不把中文当 GBK 读乱
                    const QStringList lstHead = {QStringLiteral("时间"), QStringLiteral("工位"), QStringLiteral("方案"), QStringLiteral("件号"),   // 20260930 ZJH P6f：导出 CSV（裁定 P6-g）（i18n: skip）
                                                 QStringLiteral("序号"), QStringLiteral("判定"), QStringLiteral("耗时ms"), QStringLiteral("来源"),   // 20260930 ZJH P6f：导出 CSV（裁定 P6-g）（i18n: skip）
                                                 QStringLiteral("图"), QStringLiteral("图的去向"), QStringLiteral("检查项"), QStringLiteral("没通过的节点"),   // 20260930 ZJH P6f：导出 CSV（裁定 P6-g）（i18n: skip）
                                                 QStringLiteral("跳过的节点")};   // 20260928 ZJH ④：追加在末尾（老报表的列位置不动）   // 20260930 ZJH P6f：导出 CSV（裁定 P6-g）（i18n: skip）
                    // 20260928 ZJH ⑤b R6：列名「不适用的节点」改「跳过的节点」——这一列从此还装「没有可测」，老名字会把没找到说成条件没放行
                    f.write((lstHead.join(QLatin1Char(',')) + QStringLiteral("\r\n")).toUtf8());
                    int nRows = 0;
                    while (q.next()) {
                        QStringList lst;
                        lst << QDateTime::fromMSecsSinceEpoch(q.value(0).toLongLong()).toString(QStringLiteral("yyyy-MM-dd HH:mm:ss.zzz"));
                        lst << q.value(1).toString() << q.value(2).toString();
                        lst << (q.value(3).toLongLong() == 0 ? QString() : q.value(3).toString());
                        lst << q.value(4).toString();
                        lst << verdictText(q.value(5).toInt() != 0, q.value(6).toInt() != 0, q.value(7).toInt() != 0);
                        lst << QString::number(q.value(8).toLongLong() / 1000.0, 'f', 1);
                        lst << q.value(9).toString() << q.value(10).toString() << imageStateText(q.value(11).toInt());
                        lst << itemsText(q.value(12).toString()) << failsText(q.value(13).toString());
                        lst << skipsText(q.value(14).toString());   // 20260928 ZJH ④：跳过的节点（不适用 / 没有可测）及原因（缺列 / 没有时为空）
                        for (QString& s : lst) s = csvField(s);
                        f.write((lst.join(QLatin1Char(',')) + QStringLiteral("\r\n")).toUtf8());
                        ++nRows;
                    }
                    if (!f.commit()) {
                        if (pErr) *pErr = QCoreApplication::translate("quartz::app::RecordExport", "写 %1 失败：%2").arg(strFile, f.errorString());
                    } else {
                        if (pRows) *pRows = nRows;
                        bOk = true;
                    }
                }
            }
        }
        db.close();
    }
    QSqlDatabase::removeDatabase(strConn);
    return bOk;
}

}
