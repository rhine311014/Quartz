// 20261011 ZJH Q2c-T6：记录库里最近的生产图。筛选口径与只读连接见 RecentImages.h
#include "RecentImages.h"
#include "PersistPolicy.h"   // 20261111 ZJH 评审 G1：isPersistPeerImageName，最近图像不交出同组帧文件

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

// 20261031 ZJH 列出某工位（可选按配方 / 只要 NG）最近的生产图，新到旧，最多 nMax 张，出错原因写进 pErr
QVector<RecentImage> listRecentImages(const QString& strDbPath, const QString& strDataRoot, const QString& strStation, const QString& strRecipe,
                                      int nMax, bool bNgOnly, QString* pErr) {
    QVector<RecentImage> out;  // 20261031 ZJH 结果表，新到旧
    if (nMax <= 0) return out;  // 20261031 ZJH 要的张数不为正：直接给空表
    // 20261031 ZJH 库文件还不存在（关了写库或从没跑过）：说明原因后返回空表
    if (!QFileInfo::exists(strDbPath)) {
        if (pErr) *pErr = QCoreApplication::translate("quartz::app::RecentImages", "还没有记录库（存储设置里关了写库，或还没跑过）：%1").arg(strDbPath);  // 20261031 ZJH 只有调用方给了出口才写原因
        return out;             // 20261031 ZJH 没有库可查，返回空表
    }
    const QString strConn = QStringLiteral("quartz_recent_%1").arg(++s_nRecentSeq);  // 20261031 ZJH 每次调用用一个新连接名，并发调用互不干扰
    {
        // 20261031 ZJH 在独立作用域里建这次专用的 SQLite 连接，用完句柄就析构
        QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), strConn);
        db.setConnectOptions(QStringLiteral("QSQLITE_OPEN_READONLY"));   // 20261011 ZJH 只读：不跟写库线程抢写锁
        db.setDatabaseName(strDbPath);  // 20261031 ZJH 指向记录库文件
        if (!db.open()) {               // 20261031 ZJH 打开失败：把驱动报的原因交给调用方
            if (pErr) *pErr = QCoreApplication::translate("quartz::app::RecentImages", "打不开记录库：%1").arg(db.lastError().text());  // 20261031 ZJH 只有调用方给了出口才写原因
        } else {                        // 20261031 ZJH 打开成功：按条件查 runs 表
            QSqlQuery q(db);            // 20261031 ZJH 查询对象挂在这条只读连接上
            q.setForwardOnly(true);     // 20261031 ZJH 只顺序往前读，省掉结果缓存
            QString strSql = QStringLiteral(  // 20261031 ZJH 基础条件：本工位、未中止、有图且图写成功
                "SELECT ts_ms, ok, origin, image FROM runs WHERE station = ? AND aborted = 0 AND image IS NOT NULL AND image_state = 1");
            if (!strRecipe.isEmpty()) strSql += QStringLiteral(" AND recipe = ?");  // 20261031 ZJH 给了配方名才追加按配方筛
            if (bNgOnly) strSql += QStringLiteral(" AND ok = 0");                   // 20261031 ZJH 只要 NG：追加判定为 NG 的条件
            // 20261011 ZJH 多取几倍：被清盘删了文件的行要跳过，不能让它们占掉名额
            strSql += QStringLiteral(" ORDER BY ts_ms DESC, id DESC LIMIT %1").arg(nMax * 5);
            q.prepare(strSql);  // 20261031 ZJH 用占位符绑定，工位名和配方名不拼进 SQL
            q.addBindValue(strStation);  // 20261031 ZJH 第一个占位符：工位名
            if (!strRecipe.isEmpty()) q.addBindValue(strRecipe);  // 20261031 ZJH 有配方条件时绑第二个占位符
            if (!q.exec()) {             // 20261031 ZJH 执行失败：把错误原因交给调用方
                if (pErr) *pErr = QCoreApplication::translate("quartz::app::RecentImages", "查记录库失败：%1").arg(q.lastError().text());  // 20261031 ZJH 只有调用方给了出口才写原因
            } else {                     // 20261031 ZJH 查到结果：逐行挑出图还在盘上的
                while (q.next() && out.size() < nMax) {         // 20261031 ZJH 结果读完或已凑够 nMax 张就停
                    const QString strRel = q.value(3).toString();  // 20261031 ZJH 第 4 列是存图路径，通常相对数据根
                    const QString strAbs = QDir::isAbsolutePath(strRel) ? strRel : QDir(strDataRoot).filePath(strRel);  // 20261031 ZJH 相对路径拼上数据根得到绝对路径
                    if (!QFileInfo::exists(strAbs)) continue;   // 20261011 ZJH 图被清盘删了：跳过、不占名额
                    // 20261111 ZJH 评审 G1：runs.image 指到同组帧（_C<n>）时（第一路缺席会这样）不交出——回测样本只要每件一张主帧
                    if (vision::isPersistPeerImageName(QFileInfo(strAbs).fileName())) continue;
                    RecentImage r;  // 20261031 ZJH 组一条结果
                    r.strPath = strAbs;  // 20261031 ZJH 图的绝对路径
                    r.nTsMs = q.value(0).toLongLong();          // 20261031 ZJH 第 1 列：那一轮的时刻（毫秒）
                    r.bOk = q.value(1).toInt() != 0;            // 20261031 ZJH 第 2 列：那一轮的判定，非零为 OK
                    r.strOrigin = q.value(2).toString();        // 20261031 ZJH 第 3 列：图的来源
                    out.push_back(r);  // 20261031 ZJH 收进结果表
                }
            }
            db.close();                // 20261031 ZJH 查完关连接
        }
    }   // 20261011 ZJH 句柄先出作用域，再 removeDatabase（否则 Qt 报连接仍在使用）
    QSqlDatabase::removeDatabase(strConn);  // 20261031 ZJH 注销这个一次性连接名
    return out;  // 20261031 ZJH 返回挑出的图（可能少于 nMax 张或为空）
}

}   // namespace quartz::app
