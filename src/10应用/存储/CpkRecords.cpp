// 20261109 ZJH CPK 统计 P1：从记录库读一个工位的逐件检查项值（见头文件）
#include "CpkRecords.h"

#include <QCoreApplication>   // 20261109 ZJH 出错原因的翻译
#include <QFileInfo>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <algorithm>

namespace quartz::app {

namespace {
std::atomic_int s_nCpkSeq{0};   // 20261109 ZJH 连接名序号（每次调用一个新连接名：页签后台线程与导出、挑图并发互不踩）
}

// 20261109 ZJH 读一个工位的逐件值
ui::CpkFetchResult fetchCpkRecords(const QString& strDbPath, const ui::CpkFetchRequest& req, const std::atomic_bool& bCancel) {
    ui::CpkFetchResult res;   // 20261109 ZJH 结果（缺省没读成）
    if (strDbPath.isEmpty()) {   // 20261109 ZJH 没有库路径：落盘出口没起来（数据根定不下来）
        res.strError = QCoreApplication::translate("quartz::app::CpkRecords", "记录库没开（落盘出口没起来）");   // 20261109 ZJH 原因
        return res;   // 20261109 ZJH 没读成
    }
    // 20261109 ZJH 库文件还不存在（还没跑过一件、或关了写库）：没有历史可读——算读成、一件没有（页签不报错，来一件加一件照常）
    if (!QFileInfo::exists(strDbPath)) {
        res.bOk = true;   // 20261109 ZJH 读成（空）
        return res;       // 20261109 ZJH 交回空结果
    }
    const int nMax = std::max(1, req.nMaxRows);                                 // 20261109 ZJH 上限至少 1
    const int nWant = req.nLastN > 0 ? std::min(req.nLastN, nMax) : nMax;       // 20261109 ZJH 这次要几件（最近 N 件也受上限管）
    const bool bCapByMax = req.nLastN <= 0 || req.nLastN > nMax;                // 20261109 ZJH 截断是不是上限造成的（要标出来）
    const QString strConn = QStringLiteral("quartz_cpk_%1").arg(++s_nCpkSeq);   // 20261109 ZJH 本次的连接名
    {
        QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), strConn);   // 20261109 ZJH 本次专用的连接（建在调用线程上）
        db.setConnectOptions(QStringLiteral("QSQLITE_OPEN_READONLY"));   // 20261109 ZJH 只读：不跟写库线程抢写锁
        db.setDatabaseName(strDbPath);                                   // 20261109 ZJH 库文件
        if (!db.open()) {                                                // 20261109 ZJH 打不开
            res.strError = QCoreApplication::translate("quartz::app::CpkRecords", "打不开记录库：%1").arg(db.lastError().text());   // 20261109 ZJH 原因
        } else {                                                         // 20261109 ZJH 开了：按条件查
            // 20261109 ZJH P2：vals 列（schema 2）在不在——写库线程开库时才补列，页签回填可能抢在它前面读到还没升的老库：没有就当这一列全空，不报错
            bool bHasVals = false;    // 20261109 ZJH 有没有 vals 列
            {
                QSqlQuery qCols(db);  // 20261109 ZJH 读表结构
                if (qCols.exec(QStringLiteral("PRAGMA table_info(runs)"))) {   // 20261109 ZJH 读得到才看
                    while (qCols.next()) {   // 20261109 ZJH 逐列
                        if (qCols.value(1).toString() == QLatin1String("vals")) bHasVals = true;   // 20261109 ZJH 第 2 列是列名
                    }
                }
            }
            QSqlQuery q(db);          // 20261109 ZJH 查询挂在这条只读连接上
            q.setForwardOnly(true);   // 20261109 ZJH 只往前读，不整批缓存（今天可能有十几万件）
            // 20261109 ZJH 这个工位、没中止、有帧（同运行时来一件加一件的口径）；走 runs_station_ts 索引。
            // 20261109 ZJH P2：多取 run_seq（与 ts_ms 一起认件：页签回填与来件交界去重）与 vals（工具字段 / 对位结果）
            // 20261109 ZJH P3：再多取 part_no、ok、recipe（统计页的配方下拉按读回来的件收；P4 明细导出要件号、配方、OK）——都是建表时就有的列
            QString strSql = QStringLiteral("SELECT ts_ms, run_seq, items, %1, part_no, ok, recipe FROM runs WHERE station = ? AND aborted = 0 AND has_frame = 1")
                                 .arg(bHasVals ? QStringLiteral("vals") : QStringLiteral("NULL"));   // 20261109 ZJH 老库没有这一列：读 NULL
            if (req.nFromMs > 0) strSql += QStringLiteral(" AND ts_ms >= ?");   // 20261109 ZJH 起（含）
            if (req.nToMs > 0) strSql += QStringLiteral(" AND ts_ms <= ?");     // 20261109 ZJH 止（含）
            if (!req.strRecipe.isEmpty()) strSql += QStringLiteral(" AND recipe = ?");   // 20261109 ZJH P2：只要这个配方的件（recipe 列 = 配方名）
            // 20261109 ZJH 新到旧取：最近 N 件 / 截断时留最近的。多取一件看有没有超（超了 = 截断）
            strSql += QStringLiteral(" ORDER BY ts_ms DESC, id DESC LIMIT %1").arg(nWant + 1);
            q.prepare(strSql);                                   // 20261109 ZJH 占位符绑定：工位名不拼进 SQL
            q.addBindValue(req.strStation);                      // 20261109 ZJH 工位
            if (req.nFromMs > 0) q.addBindValue(req.nFromMs);    // 20261109 ZJH 起
            if (req.nToMs > 0) q.addBindValue(req.nToMs);        // 20261109 ZJH 止
            if (!req.strRecipe.isEmpty()) q.addBindValue(req.strRecipe);   // 20261109 ZJH P2：配方名（占位符绑定，不拼进 SQL）
            if (!q.exec()) {                                     // 20261109 ZJH 查询失败（老库没有这些列不会发生：都是建表时就有的）
                res.strError = QCoreApplication::translate("quartz::app::CpkRecords", "查记录库失败：%1").arg(q.lastError().text());   // 20261109 ZJH 原因
            } else {                                             // 20261109 ZJH 逐行收
                bool bCancelled = false;                         // 20261109 ZJH 途中被取消
                while (q.next()) {                               // 20261109 ZJH 新到旧
                    if (bCancel.load()) { bCancelled = true; break; }   // 20261109 ZJH 取消：尽快交回
                    if (res.vecParts.size() >= nWant) {          // 20261109 ZJH 多出来的那一件：超了
                        res.bTruncated = bCapByMax;              // 20261109 ZJH 上限造成的才算截断（最近 N 件本来就只要 N 件）
                        break;                                   // 20261109 ZJH 不再读
                    }
                    ui::CpkPart part;                            // 20261109 ZJH 这一件
                    part.nTsMs = q.value(0).toLongLong();        // 20261109 ZJH 时刻
                    part.nRunSeq = static_cast<quint64>(q.value(1).toLongLong());   // 20261109 ZJH P2：运行序号（老行可能是 NULL：读成 0）
                    // 20261109 ZJH P2：三类一起抽——检查项从 items、工具字段与对位结果从 vals；顺带记见过的检查项
                    part.vecValues = ui::cpkValuesOfRow(q.value(2).toString(), q.value(3).toString(), req.vecItems, &res.vecSeen);
                    part.nPartNo = static_cast<quint64>(q.value(4).toLongLong());   // 20261109 ZJH P3：件号（老行 NULL 读成 0）
                    part.bOk = q.value(5).toInt() != 0;                             // 20261109 ZJH P3：这一件的判定
                    part.strRecipe = q.value(6).toString();                          // 20261109 ZJH P3：装配时的配方名（NULL 读成空）
                    res.vecParts.push_back(part);                // 20261109 ZJH 收下
                }
                if (bCancelled) {                                // 20261109 ZJH 取消了：结果作废
                    res.vecParts.clear();                        // 20261109 ZJH 不交半截
                    res.strError = QCoreApplication::translate("quartz::app::CpkRecords", "读记录库被取消");   // 20261109 ZJH 原因
                } else {                                         // 20261109 ZJH 读完了
                    std::reverse(res.vecParts.begin(), res.vecParts.end());   // 20261109 ZJH 换成时间升序（移动极差按先后算）
                    res.bOk = true;                              // 20261109 ZJH 读成
                }
            }
            db.close();   // 20261109 ZJH 查完关连接
        }
    }   // 20261109 ZJH 句柄先出作用域，再 removeDatabase（否则 Qt 报连接仍在使用）
    QSqlDatabase::removeDatabase(strConn);   // 20261109 ZJH 注销这个一次性连接名
    return res;   // 20261109 ZJH 交回
}

}   // namespace quartz::app
