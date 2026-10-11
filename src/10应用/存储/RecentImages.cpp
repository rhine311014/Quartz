// 20261011 ZJH Q2c-T6：记录库里最近的生产图。筛选口径与只读连接见 RecentImages.h
#include "RecentImages.h"

#include <QCoreApplication>   // 文字翻译
#include <QDir>
#include <QFileInfo>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <atomic>

namespace quartz::app {

namespace {
std::atomic_int s_nRecentSeq{0};   // 20261011 ZJH 连接名序号（每次调用一个新连接名，并发调用互不踩）
}

QVector<RecentImage> listRecentImages(const QString& strDbPath, const QString& strDataRoot, const QString& strStation, const QString& strRecipe,
                                      int nMax, bool bNgOnly, QString* pErr) {
    QVector<RecentImage> out;
    if (nMax <= 0) return out;
    if (!QFileInfo::exists(strDbPath)) {
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::RecentImages", "还没有记录库（存储设置里关了写库，或还没跑过）：%1").arg(strDbPath);
        return out;
    }
    const QString strConn = QStringLiteral("quartz_recent_%1").arg(++s_nRecentSeq);
    {
        QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), strConn);
        db.setConnectOptions(QStringLiteral("QSQLITE_OPEN_READONLY"));   // 20261011 ZJH 只读：不跟写库线程抢写锁
        db.setDatabaseName(strDbPath);
        if (!db.open()) {
            if (pErr) *pErr = QCoreApplication::translate("quartz::app::RecentImages", "打不开记录库：%1").arg(db.lastError().text());
        } else {
            QSqlQuery q(db);
            q.setForwardOnly(true);
            QString strSql = QStringLiteral(
                "SELECT ts_ms, ok, origin, image FROM runs WHERE station = ? AND aborted = 0 AND image IS NOT NULL AND image_state = 1");
            if (!strRecipe.isEmpty()) strSql += QStringLiteral(" AND recipe = ?");
            if (bNgOnly) strSql += QStringLiteral(" AND ok = 0");
            // 20261011 ZJH 多取几倍：被清盘删了文件的行要跳过，不能让它们占掉名额
            strSql += QStringLiteral(" ORDER BY ts_ms DESC, id DESC LIMIT %1").arg(nMax * 5);
            q.prepare(strSql);
            q.addBindValue(strStation);
            if (!strRecipe.isEmpty()) q.addBindValue(strRecipe);
            if (!q.exec()) {
                if (pErr) *pErr = QCoreApplication::translate("quartz::app::RecentImages", "查记录库失败：%1").arg(q.lastError().text());
            } else {
                while (q.next() && out.size() < nMax) {
                    const QString strRel = q.value(3).toString();
                    const QString strAbs = QDir::isAbsolutePath(strRel) ? strRel : QDir(strDataRoot).filePath(strRel);
                    if (!QFileInfo::exists(strAbs)) continue;   // 20261011 ZJH 图被清盘删了：跳过、不占名额
                    RecentImage r;
                    r.strPath = strAbs;
                    r.nTsMs = q.value(0).toLongLong();
                    r.bOk = q.value(1).toInt() != 0;
                    r.strOrigin = q.value(2).toString();
                    out.push_back(r);
                }
            }
            db.close();
        }
    }   // 20261011 ZJH 句柄先出作用域，再 removeDatabase（否则 Qt 报连接仍在使用）
    QSqlDatabase::removeDatabase(strConn);
    return out;
}

}   // namespace quartz::app
