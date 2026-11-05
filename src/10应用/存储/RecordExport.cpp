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

std::atomic<quint64> s_nExportSeq{0};  // 20261031 ZJH 导出连接名的进程内序号，保证每次导出的连接名不重复

// 20260927 ZJH 图的去向：库里是数，表里写人话
QString imageStateText(int n) {
    // 20261031 ZJH 库里的数值按图状态枚举解读
    switch (static_cast<ImageState>(n)) {
    case ImageState::None:     return QString();              // 20261031 ZJH 没存图：这一格留空
    case ImageState::Queued:   return QStringLiteral("已存");   // 20260930 ZJH P6f：导出 CSV（裁定 P6-g）（i18n: skip）
    case ImageState::Rejected: return QStringLiteral("被拒");   // 20260930 ZJH P6f：导出 CSV（裁定 P6-g）（i18n: skip）
    case ImageState::Failed:   return QStringLiteral("写失败");   // 20260930 ZJH P6f：导出 CSV（裁定 P6-g）（i18n: skip）
    case ImageState::Purged:   return QStringLiteral("已清理");   // 20260930 ZJH P6f：导出 CSV（裁定 P6-g）（i18n: skip）
    case ImageState::Gated:    return QStringLiteral("停存");   // 20260930 ZJH P6f：导出 CSV（裁定 P6-g）（i18n: skip）
    }
    return QString::number(n);  // 20261031 ZJH 不认识的数值（新版写的）原样写数
}

// 20260927 ZJH 判定：超时（没帧）/ 中止 / OK / NG
QString verdictText(bool bOk, bool bAborted, bool bHasFrame) {
    if (!bHasFrame) return QStringLiteral("超时");   // 20260930 ZJH P6f：导出 CSV（裁定 P6-g）（i18n: skip）
    if (bAborted) return QStringLiteral("中止");   // 20260930 ZJH P6f：导出 CSV（裁定 P6-g）（i18n: skip）
    return bOk ? QStringLiteral("OK") : QStringLiteral("NG");  // 20261031 ZJH 有帧、没中止时按整体判定写 OK 或 NG
}

// 20260927 ZJH 检查项 JSON 摊成一格：「直径=12.5 mm [12~13] OK; 宽度=— NG」——一行一件，人眼看得懂，也能再切
QString itemsText(const QString& strJson) {
    if (strJson.isEmpty()) return QString();  // 20261031 ZJH 没有检查项：这一格留空
    QStringList lst;  // 20261031 ZJH 每个检查项摊成的一段文字
    const QJsonArray arr = QJsonDocument::fromJson(strJson.toUtf8()).array();  // 20261031 ZJH 解析 items 列的 JSON 数组
    // 20261031 ZJH 逐个检查项拼一段文字
    for (const QJsonValue& v : arr) {
        const QJsonObject o = v.toObject();  // 20261031 ZJH 本检查项的 JSON 对象
        QString s;  // 20261031 ZJH 本检查项拼出的文字
        // 20260928 ZJH ⑤b R1 / R13：逐个检测的项带序号前缀——变长写「#3 」、穴位写「3 号穴 」（与界面、图上标签同一记法）；不是逐个的项照旧
        if (o.contains(QStringLiteral("k"))) {
            const int nK = o.value(QStringLiteral("k")).toInt();  // 20261031 ZJH k 是 1 起的第几个
            s = abi::instanceTagText(nK - 1, o.value(QStringLiteral("cv")).toInt() != 0, true) + QLatin1Char(' ');   // 20260928 ZJH ⑤b P5a：写法只在一处定义（k 是 1 起）；20260930 ZJH P6h：导出留中文（P6-g）
        }
        s += o.value(QStringLiteral("i")).toString() + QLatin1Char('=');  // 20261031 ZJH 检查项名加等号
        // 20261031 ZJH 测量值，量不到（null）写破折号
        s += o.value(QStringLiteral("v")).isDouble() ? QString::number(o.value(QStringLiteral("v")).toDouble(), 'g', 10) : QStringLiteral("—");
        // 20261031 ZJH 有单位就跟在值后面
        if (o.contains(QStringLiteral("u"))) s += QLatin1Char(' ') + o.value(QStringLiteral("u")).toString();
        // 20261031 ZJH 有上限或下限时写成方括号里的范围，缺的一端留空
        if (o.contains(QStringLiteral("lo")) || o.contains(QStringLiteral("hi"))) {
            // 20261031 ZJH 拼出「下限到上限」的范围文字
            s += QStringLiteral(" [%1~%2]")
                     .arg(o.contains(QStringLiteral("lo")) ? QString::number(o.value(QStringLiteral("lo")).toDouble(), 'g', 10) : QString(),
                          o.contains(QStringLiteral("hi")) ? QString::number(o.value(QStringLiteral("hi")).toDouble(), 'g', 10) : QString());
        }
        // 20260929 ZJH P5d（裁定 P5-n）：提示项（合格且 w）写「提示」；NG 压过提示（ok 为 0 时不看 w）
        const bool bItemOk = o.value(QStringLiteral("ok")).toInt() != 0;
        s += !bItemOk ? QStringLiteral(" NG") : (o.value(QStringLiteral("w")).toInt() != 0 ? QStringLiteral(" 提示") : QStringLiteral(" OK"));   // 20260930 ZJH P6f：导出 CSV（裁定 P6-g）（i18n: skip）
        // 20260928 ZJH ⑤b：引擎给没跑成的那一个补的占位项带原因（「#3 宽度=— NG · 超时（工位截止时间已过）」）——光一个「—」看不出是没量还是量不到
        if (o.contains(QStringLiteral("nt"))) s += QStringLiteral(" · ") + o.value(QStringLiteral("nt")).toString();
        lst << s;  // 20261031 ZJH 收进本格
    }
    return lst.join(QStringLiteral("; "));  // 20261031 ZJH 多项之间用分号加空格隔开
}

// 20260928 ZJH ④ 不适用的节点摊成一格：「乙:不适用：条件「反面门」没放行（读到「正面」）; 丙:…」——哪一项这一件没检、为什么。
// ⑤b 起还有「没有可测」的（「卡尺:没有可测：「形状匹配」一个都没找到」），原因串自带开头词，照样摊
QString skipsText(const QString& strJson) {
    if (strJson.isEmpty()) return QString();  // 20261031 ZJH 没有跳过的节点：这一格留空
    QStringList lst;  // 20261031 ZJH 每个跳过节点摊成的一段文字
    const QJsonArray arr = QJsonDocument::fromJson(strJson.toUtf8()).array();  // 20261031 ZJH 解析 skips 列的 JSON 数组
    // 20261031 ZJH 逐个跳过节点拼一段文字
    for (const QJsonValue& v : arr) {
        const QJsonObject o = v.toObject();  // 20261031 ZJH 本节点的 JSON 对象
        QString s = o.value(QStringLiteral("n")).toString();                   // 20261031 ZJH 先写节点名
        // 20261031 ZJH 有原因就用冒号接上
        if (o.contains(QStringLiteral("e"))) s += QLatin1Char(':') + o.value(QStringLiteral("e")).toString();
        lst << s;  // 20261031 ZJH 收进本格
    }
    return lst.join(QStringLiteral("; "));  // 20261031 ZJH 多个节点之间用分号加空格隔开
}

// 20261031 ZJH 没通过的节点摊成一格：节点名（状态）加冒号原因
QString failsText(const QString& strJson) {
    if (strJson.isEmpty()) return QString();  // 20261031 ZJH 全通过：这一格留空
    QStringList lst;  // 20261031 ZJH 每个没通过节点摊成的一段文字
    const QJsonArray arr = QJsonDocument::fromJson(strJson.toUtf8()).array();  // 20261031 ZJH 解析 fails 列的 JSON 数组
    // 20261031 ZJH 逐个没通过节点拼一段文字
    for (const QJsonValue& v : arr) {
        const QJsonObject o = v.toObject();  // 20261031 ZJH 本节点的 JSON 对象
        // 20261031 ZJH 节点名后面括号里写状态名
        QString s = o.value(QStringLiteral("n")).toString() + QLatin1Char('(') + o.value(QStringLiteral("st")).toString() + QLatin1Char(')');
        // 20261031 ZJH 有原因就用冒号接上
        if (o.contains(QStringLiteral("e"))) s += QLatin1Char(':') + o.value(QStringLiteral("e")).toString();
        lst << s;  // 20261031 ZJH 收进本格
    }
    return lst.join(QStringLiteral("; "));  // 20261031 ZJH 多个节点之间用分号加空格隔开
}

}

// 20261031 ZJH 把一格文字转成合法的 CSV 字段：该加引号的加，像公式的前面加单引号
QString csvField(const QString& s) {
    // 20261021 ZJH HC13-P5（设计 R5-1）：防公式注入——以 = + - @ 制表符 回车开头、又不是普通数字的格，Excel / WPS 打开会当公式执行
    //（节点名 / 检查项名 / 配方名都是现场可改的文字，「=HYPERLINK(…)」这类能被带进导出文件）。前面加一个 ' 并加引号：表格软件按文字显示。
    // 负数测量值（-0.05、-1e-3）照常是数字，不加
    static const QRegularExpression s_reNumber(QStringLiteral(R"re(^[+-]?(\d+\.?\d*|\.\d+)([eE][+-]?\d+)?$)re"));   // 20261021 ZJH 普通数字
    bool bFormula = false;   // 20261021 ZJH 像不像公式
    // 20261031 ZJH 非空才看首字符
    if (!s.isEmpty()) {
        const QChar c0 = s.front();   // 20261021 ZJH 首字符
        // 20261031 ZJH 首字符是公式起始符或制表、回车
        const bool bLead = c0 == QLatin1Char('=') || c0 == QLatin1Char('+') || c0 == QLatin1Char('-') || c0 == QLatin1Char('@')
                           || c0 == QLatin1Char('\t') || c0 == QLatin1Char('\r');
        bFormula = bLead && !s_reNumber.match(s).hasMatch();  // 20261031 ZJH 首字符可疑且不是普通数字，才算公式
    }
    // 20261031 ZJH 公式、含逗号、引号、换行或首尾空白的格都要加引号
    const bool bQuote = bFormula || s.contains(QLatin1Char(',')) || s.contains(QLatin1Char('"')) || s.contains(QLatin1Char('\n'))
                        || s.contains(QLatin1Char('\r')) || (!s.isEmpty() && (s.front().isSpace() || s.back().isSpace()));
    if (!bQuote) return s;                        // 20261031 ZJH 不需要引号：原样返回
    QString t = s;  // 20261031 ZJH 要改写的副本
    t.replace(QLatin1Char('"'), QStringLiteral("\"\""));  // 20261031 ZJH 格里的双引号按 CSV 规则双写
    if (bFormula) t.prepend(QLatin1Char('\''));   // 20261021 ZJH 公式：前面加 '
    return QLatin1Char('"') + t + QLatin1Char('"');       // 20261031 ZJH 两头加双引号
}

// 20261031 ZJH 把记录库里日期范围内（可按工位筛）的运行记录导成 CSV，返回是否成功，pRows 带回行数
bool exportRecordsCsv(const QString& strDbPath, const QDate& dFrom, const QDate& dTo, const QString& strStation,
                      const QString& strFile, QString* pErr, int* pRows) {
    if (pRows) *pRows = 0;  // 20261031 ZJH 先把行数清零，失败时调用方看到 0
    const auto fail = [pErr](const QString& s) { if (pErr) *pErr = s; return false; };  // 20261031 ZJH 失败收尾：写错误原因并返回假
    // 20261031 ZJH 库文件还不存在
    if (!QFileInfo::exists(strDbPath)) return fail(QCoreApplication::translate("quartz::app::RecordExport", "还没有记录库：%1").arg(strDbPath));
    // 20261031 ZJH 起止日期无效或起晚于止
    if (!dFrom.isValid() || !dTo.isValid() || dFrom > dTo) return fail(QCoreApplication::translate("quartz::app::RecordExport", "日期范围不对"));
    const QString strConn = QStringLiteral("quartz_export_%1").arg(++s_nExportSeq);     // 20261031 ZJH 本次导出独有的连接名
    bool bOk = false;  // 20261031 ZJH 导出是否成功
    {
        QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), strConn);  // 20261031 ZJH 用独立连接名加一条 SQLite 连接，不碰写库线程的连接
        // 20260927 ZJH 只读打开：导出绝不该改库（也就不会跟写库线程抢写锁）
        db.setConnectOptions(QStringLiteral("QSQLITE_OPEN_READONLY"));
        db.setDatabaseName(strDbPath);  // 20261031 ZJH 库文件路径
        // 20261031 ZJH 只读打开失败
        if (!db.open()) {
            const QString strErr = db.lastError().text();  // 20261031 ZJH 先取出失败原因
            db = QSqlDatabase();        // 20261031 ZJH 先放掉句柄，移除连接时才不报仍在使用
            QSqlDatabase::removeDatabase(strConn);         // 20261031 ZJH 移除这条连接名
            // 20261031 ZJH 打不开库，导出失败
            return fail(QCoreApplication::translate("quartz::app::RecordExport", "打不开记录库：%1").arg(strErr));
        }
        {
            // 20260928 ZJH ④：「不适用的节点」列是后补的可空列（RecordStore 开库时幂等补，不升 schema）。只读连接不补，
            // 没补过的老库（本版写库线程还没开过它）照样能导：缺列时选 NULL，CSV 形状不变（新列一律追加在末尾）
            bool bHasSkips = false;
            {
                QSqlQuery qTableInfo(db);   // 20260928 ZJH 不能叫 qInfo：那是 Qt 的日志宏
                // 20261031 ZJH 读 runs 表的列清单
                if (qTableInfo.exec(QStringLiteral("PRAGMA table_info(runs)"))) {
                    // 20261031 ZJH 逐列看有没有 skips 列
                    while (qTableInfo.next()) {
                        // 20261031 ZJH 第 2 列是列名
                        if (qTableInfo.value(1).toString() == QLatin1String("skips")) bHasSkips = true;
                    }
                }
            }
            QSqlQuery q(db);          // 20261031 ZJH 导出用的查询
            q.setForwardOnly(true);   // 20260927 ZJH 几十万行也不整批缓存
            // 20261031 ZJH 选出要导出的列，按日期范围筛，缺 skips 列时选 NULL 顶位
            QString strSql = QStringLiteral(
                "SELECT ts_ms, station, recipe, part_no, run_seq, ok, aborted, has_frame, total_us, origin, image, image_state, items, fails, %1 "
                "FROM runs WHERE day >= ? AND day <= ?").arg(bHasSkips ? QStringLiteral("skips") : QStringLiteral("NULL"));
            if (!strStation.isEmpty()) strSql += QStringLiteral(" AND station = ?");  // 20261031 ZJH 指定了工位就再按工位筛
            strSql += QStringLiteral(" ORDER BY ts_ms, id");  // 20261031 ZJH 按时间先后排，同一毫秒按插入顺序
            q.prepare(strSql);  // 20261031 ZJH 预编译查询
            q.addBindValue(dFrom.toString(QStringLiteral("yyyy-MM-dd")));             // 20261031 ZJH 起始日期（含）
            q.addBindValue(dTo.toString(QStringLiteral("yyyy-MM-dd")));               // 20261031 ZJH 截止日期（含）
            if (!strStation.isEmpty()) q.addBindValue(strStation);                    // 20261031 ZJH 指定了工位才绑工位参数
            // 20261031 ZJH 执行查询
            if (!q.exec()) {
                // 20261031 ZJH 查询失败，报出原因
                if (pErr) *pErr = QCoreApplication::translate("quartz::app::RecordExport", "查询失败：%1").arg(q.lastError().text());
            } else {  // 20261031 ZJH 查询成功：开始写文件
                QSaveFile f(strFile);  // 20261031 ZJH 先写临时文件，提交时才替换目标，写一半不留残文件
                // 20261031 ZJH 打不开目标文件
                if (!f.open(QIODevice::WriteOnly)) {
                    // 20261031 ZJH 报出写不了的原因
                    if (pErr) *pErr = QCoreApplication::translate("quartz::app::RecordExport", "写不了 %1：%2").arg(strFile, f.errorString());
                } else {                       // 20261031 ZJH 文件打开成功：写表头与各行
                    f.write("\xEF\xBB\xBF");   // 20260927 ZJH UTF-8 BOM：Excel 认了才不把中文当 GBK 读乱
                    const QStringList lstHead = {QStringLiteral("时间"), QStringLiteral("工位"), QStringLiteral("方案"), QStringLiteral("件号"),   // 20260930 ZJH P6f：导出 CSV（裁定 P6-g）（i18n: skip）
                                                 QStringLiteral("序号"), QStringLiteral("判定"), QStringLiteral("耗时ms"), QStringLiteral("来源"),   // 20260930 ZJH P6f：导出 CSV（裁定 P6-g）（i18n: skip）
                                                 QStringLiteral("图"), QStringLiteral("图的去向"), QStringLiteral("检查项"), QStringLiteral("没通过的节点"),   // 20260930 ZJH P6f：导出 CSV（裁定 P6-g）（i18n: skip）
                                                 QStringLiteral("跳过的节点")};   // 20260928 ZJH ④：追加在末尾（老报表的列位置不动）   // 20260930 ZJH P6f：导出 CSV（裁定 P6-g）（i18n: skip）
                    // 20260928 ZJH ⑤b R6：列名「不适用的节点」改「跳过的节点」——这一列从此还装「没有可测」，老名字会把没找到说成条件没放行
                    f.write((lstHead.join(QLatin1Char(',')) + QStringLiteral("\r\n")).toUtf8());
                    int nRows = 0;  // 20261031 ZJH 已写出的数据行数
                    // 20261031 ZJH 逐行读查询结果，拼成一行 CSV
                    while (q.next()) {
                        QStringList lst;  // 20261031 ZJH 本行各格
                        // 20261031 ZJH 时间：毫秒时间戳转本地时间文字
                        lst << QDateTime::fromMSecsSinceEpoch(q.value(0).toLongLong()).toString(QStringLiteral("yyyy-MM-dd HH:mm:ss.zzz"));
                        lst << q.value(1).toString() << q.value(2).toString();  // 20261031 ZJH 工位与方案
                        lst << (q.value(3).toLongLong() == 0 ? QString() : q.value(3).toString());  // 20261031 ZJH 件号，0 表示没有件号，留空
                        lst << q.value(4).toString();  // 20261031 ZJH 运行序号
                        // 20261031 ZJH 判定：超时、中止、OK 或 NG
                        lst << verdictText(q.value(5).toInt() != 0, q.value(6).toInt() != 0, q.value(7).toInt() != 0);
                        lst << QString::number(q.value(8).toLongLong() / 1000.0, 'f', 1);           // 20261031 ZJH 耗时：微秒转毫秒，保留一位小数
                        // 20261031 ZJH 来源、图路径、图的去向
                        lst << q.value(9).toString() << q.value(10).toString() << imageStateText(q.value(11).toInt());
                        // 20261031 ZJH 检查项与没通过的节点
                        lst << itemsText(q.value(12).toString()) << failsText(q.value(13).toString());
                        lst << skipsText(q.value(14).toString());   // 20260928 ZJH ④：跳过的节点（不适用 / 没有可测）及原因（缺列 / 没有时为空）
                        for (QString& s : lst) s = csvField(s);     // 20261031 ZJH 每格转成合法 CSV 字段
                        f.write((lst.join(QLatin1Char(',')) + QStringLiteral("\r\n")).toUtf8());  // 20261031 ZJH 一行用逗号连接，回车换行结尾
                        ++nRows;  // 20261031 ZJH 数据行数加一
                    }
                    // 20261031 ZJH 提交临时文件，替换目标文件
                    if (!f.commit()) {
                        // 20261031 ZJH 提交失败，报出原因
                        if (pErr) *pErr = QCoreApplication::translate("quartz::app::RecordExport", "写 %1 失败：%2").arg(strFile, f.errorString());
                    } else {  // 20261031 ZJH 提交成功
                        if (pRows) *pRows = nRows;  // 20261031 ZJH 带回导出的行数
                        bOk = true;                 // 20261031 ZJH 导出成功
                    }
                }
            }
        }
        db.close();  // 20261031 ZJH 关闭只读连接
    }
    QSqlDatabase::removeDatabase(strConn);  // 20261031 ZJH 句柄已出作用域，移除连接名
    return bOk;      // 20261031 ZJH 返回导出是否成功
}

}
