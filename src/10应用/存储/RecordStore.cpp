#include "RecordStore.h"
#include "Logger.h"
#include "PersistPolicy.h"   // 20260927 ZJH dayString：库里 day 列与图目录同一口径
#include "ToolStatus.h"
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>
#include <atomic>
#include <cmath>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::app {

namespace {

// 20260927 ZJH 连接名用进程内原子序号（评审 v2 R24）：用对象地址的话，一个 RecordStore 析构后另一个恰好分在同一地址上，
// 若前一个的退出钩子没走完 removeDatabase，后一个就会从别的线程「接管」那条连接
std::atomic<quint64> s_nConnSeq{0};

// 20260927 ZJH 可空文本：空串绑成 SQL 的 NULL（Qt 6 的 QVariant(QString()) 不是「空变体」，要显式带类型构造）
QVariant nullableText(const QString& s) {
    return s.isEmpty() ? QVariant(QMetaType::fromType<QString>()) : QVariant(s);
}

// 20260927 ZJH 数值进 JSON：NaN / 无穷写 null（卡尺量不到边时 value 是 NaN——那本身就是一条要留下的证据）
QJsonValue numOrNull(double d) {
    return std::isfinite(d) ? QJsonValue(d) : QJsonValue();
}

// 20260927 ZJH 检查项 → 行内 JSON。键用短名省空间（每行约 1 KB 的大头就在这里）；不限的上下限（±1e9 哨兵）与空单位不写
QString itemsJson(const QVector<abi::CheckItem>& items) {
    if (items.isEmpty()) return QString();
    QJsonArray arr;
    for (const abi::CheckItem& it : items) {
        QJsonObject o;
        o.insert(QStringLiteral("n"), it.strNode);
        o.insert(QStringLiteral("i"), it.strName);
        if (!it.strSource.isEmpty()) o.insert(QStringLiteral("s"), it.strSource);
        o.insert(QStringLiteral("v"), numOrNull(it.dValue));
        if (!abi::CheckItem::unlimited(it.dMin)) o.insert(QStringLiteral("lo"), numOrNull(it.dMin));
        if (!abi::CheckItem::unlimited(it.dMax)) o.insert(QStringLiteral("hi"), numOrNull(it.dMax));
        if (!it.strUnit.isEmpty()) o.insert(QStringLiteral("u"), it.strUnit);
        o.insert(QStringLiteral("ok"), it.bOk ? 1 : 0);
        // 20260928 ZJH ⑤b R13 逐个检测：只在有值时写（不是逐个的项与今天逐字相同，加法式改动不升 schema，同 ④ 加 skips 列的立场）。
        // k = 第几个（1 起，与界面、导出同一记法）；cv = 序号是穴位号；nt = 这一个为什么没量（引擎补的占位项）；
        // r / c = 这一个的位置（事后对得回是料盘上哪一件）。位置只为认件、不是测量值，保留一位小数省地方（N 个 × 每项两个数）
        if (it.nInstance >= 0) o.insert(QStringLiteral("k"), it.nInstance + 1);
        if (it.bCavity) o.insert(QStringLiteral("cv"), 1);
        if (!it.strNote.isEmpty()) o.insert(QStringLiteral("nt"), it.strNote);
        if (std::isfinite(it.dInstRow)) o.insert(QStringLiteral("r"), std::round(it.dInstRow * 10.0) / 10.0);
        if (std::isfinite(it.dInstCol)) o.insert(QStringLiteral("c"), std::round(it.dInstCol * 10.0) / 10.0);
        // 20260929 ZJH P5d（表达式判定 裁定 P5-n）：提示项加 w=1——原始标志照存（ok 仍是 1），怎么显示由读的一方按「ok 且 w」定；只在提示时写
        if (it.bWarn) o.insert(QStringLiteral("w"), 1);
        arr.append(o);
    }
    return QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact));
}

// 20260927 ZJH 没通过的节点 → 行内 JSON（NG 的根因：哪个节点、什么状态、算子写的原因）。全通过写 NULL
QString failsJson(const QVector<vision::NodeBrief>& nodes) {
    QJsonArray arr;
    for (const vision::NodeBrief& n : nodes) {
        if (n.bOk) continue;
        QJsonObject o;
        o.insert(QStringLiteral("n"), n.strNode);
        o.insert(QStringLiteral("st"), QString::fromLatin1(abi::toolStatusName(n.status)));
        if (!n.strError.isEmpty()) o.insert(QStringLiteral("e"), n.strError);
        o.insert(QStringLiteral("us"), n.nUs);
        arr.append(o);
    }
    if (arr.isEmpty()) return QString();
    return QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact));
}

// 20260928 ZJH ④ 条件跳过（用户 09-27「跳过状态必须纳入审计」）：这一件**不适用**（条件没放行）的节点 → 行内 JSON
// [{"n":节点,"e":原因（哪个条件、读到什么）}]，逐件留痕「第 N 件的某项检查没做、为什么」。没有写 NULL。
// 只记不适用（Ruling ④-h）：停用是配置状态，审计里有「停用 / 启用」那一条，逐行重复只占地方
// 20260928 ZJH ⑤b R6：「没有可测」（逐个检测的源这一件一个都没有）也随件变，一并记；判据与无头统计共用 skipIsPerPart。
// 原因串自带开头词（「不适用：…」/「没有可测：…」），两种不另加键区分
QString skipsJson(const QVector<vision::NodeBrief>& nodes) {
    QJsonArray arr;
    for (const vision::NodeBrief& n : nodes) {
        if (n.status != abi::ToolStatus::Skipped || !vision::skipIsPerPart(n.skipReason)) continue;
        QJsonObject o;
        o.insert(QStringLiteral("n"), n.strNode);
        if (!n.strError.isEmpty()) o.insert(QStringLiteral("e"), n.strError);
        arr.append(o);
    }
    if (arr.isEmpty()) return QString();
    return QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact));
}

}

RecordOp RecordOp::insert(RunRow row) {
    RecordOp op;
    op.kind = Kind::Insert;
    op.row = std::move(row);
    return op;
}

RecordOp RecordOp::imageState(const QString& strImage, ImageState state) {
    RecordOp op;
    op.kind = Kind::ImageState;
    op.strImage = strImage;
    op.state = state;
    return op;
}

RecordOp RecordOp::purge(QStringList lstImages) {
    RecordOp op;
    op.kind = Kind::Purge;
    op.lstImages = std::move(lstImages);
    return op;
}

class RecordStore::Impl {
public:
    // 20260927 ZJH 写库线程独占的连接：句柄与预编译语句都在这里，关连接时整个析构掉，然后才 removeDatabase
    struct Conn {
        QSqlDatabase               db;
        std::unique_ptr<QSqlQuery> qInsert;
        std::unique_ptr<QSqlQuery> qImageState;
    };

    explicit Impl(const Config& cfg)
        : m_cfg(cfg)
        , m_strConn(QStringLiteral("quartz_records_%1").arg(++s_nConnSeq))
        , m_nRecordDays(cfg.nRecordDays)
        , m_sink(makeSinkConfig(cfg), [this](const RecordOp& op, QString* pErr) { return writeOne(op, pErr); }) {
        foundation::AsyncSink<RecordOp>::Hooks hooks;
        hooks.fnThreadStart = [this] { onThreadStart(); };
        hooks.fnIdle = [this](bool bDraining) { onIdle(bDraining); };
        hooks.fnThreadExit = [this](bool bOverdue) { onThreadExit(bOverdue); };
        m_sink.setHooks(hooks);
    }

    // 20260927 ZJH 先停线程（它的钩子要用下面这些成员），再让成员析构
    ~Impl() { m_sink.stop(); }

    static foundation::AsyncSink<RecordOp>::Config makeSinkConfig(const Config& cfg) {
        foundation::AsyncSink<RecordOp>::Config out;
        out.nCapacity = cfg.nCapacity;
        out.nReserve = cfg.nReserve;
        out.nDrainMs = cfg.nDrainMs;
        out.overflow = foundation::SinkOverflow::RejectNewest;   // 20260927 ZJH 行是证据：满了拒最新，不丢最旧（HC3 §2）
        out.strName = QStringLiteral("RecordStore");
        return out;
    }

    // ---- 以下全部只在写库线程上跑 ----

    void onThreadStart() {
        QString strErr;
        if (!open(&strErr)) noteError(strErr);
    }

    void onIdle(bool bDraining) {
        commit();
        // 20260927 ZJH 停机排空时不修剪（评审 v2 R24）：修剪是可推迟的活，排空只该把证据写完
        if (!bDraining) pruneSlice();
    }

    void onThreadExit(bool bOverdue) {
        // 20260927 ZJH 排空超时也照样尝试提交已执行的那一批（尽力而为）：放弃的是还没写的，已经写进事务的没有理由丢
        if (bOverdue) QZ_LOGW("RecordStore", QStringLiteral("停机排空超时，提交已执行的 %1 行后关库").arg(m_nBatchRows));
        commit();
        close();
    }

    bool ensureOpen(QString* pErr) {
        if (m_pConn) return true;
        const qint64 nNow = QDateTime::currentMSecsSinceEpoch();
        if (m_nLastOpenAttemptMs != 0 && nNow - m_nLastOpenAttemptMs < m_cfg.nReopenMs) {
            // 20260927 ZJH 节流：盘不在时每条记录都去开一次库，会把写库线程拖成「每条几百毫秒」
            *pErr = QCoreApplication::translate("quartz::app::RecordStore", "库没打开（%1 ms 内不重试）：%2").arg(m_cfg.nReopenMs).arg(lastError());
            return false;
        }
        if (!open(pErr)) {
            noteError(*pErr);
            return false;
        }
        return true;
    }

    bool open(QString* pErr) {
        m_nLastOpenAttemptMs = QDateTime::currentMSecsSinceEpoch();
        const QFileInfo fi(m_cfg.strDbPath);
        if (m_cfg.strDbPath.isEmpty() || !QDir().mkpath(fi.absolutePath())) {
            *pErr = QCoreApplication::translate("quartz::app::RecordStore", "建不出库目录：%1").arg(fi.absolutePath());
            bumpOpenFailures();
            return false;
        }
        auto pConn = std::make_unique<Conn>();
        pConn->db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_strConn);
        m_bAdded = true;
        const auto giveUp = [this, &pConn, pErr](const QString& str) {
            *pErr = str;
            pConn.reset();                            // 20260927 ZJH 先毁句柄，再移除连接——顺序反了 Qt 报 still in use
            QSqlDatabase::removeDatabase(m_strConn);
            m_bAdded = false;
            bumpOpenFailures();
            return false;
        };
        if (!pConn->db.isValid()) {
            // 20260927 ZJH 部署漏了驱动插件的表现就是这一句（编译期看不出来，与 CLAUDE.md #8/#9 同一类坑）
            return giveUp(QCoreApplication::translate("quartz::app::RecordStore", "QSQLITE 驱动没加载（程序目录下缺 sqldrivers/qsqlite.dll？已加载的驱动：%1）")
                              .arg(QSqlDatabase::drivers().join(QStringLiteral(", "))));
        }
        pConn->db.setDatabaseName(fi.absoluteFilePath());
        if (!pConn->db.open()) return giveUp(QCoreApplication::translate("quartz::app::RecordStore", "打不开库 %1：%2").arg(fi.absoluteFilePath(), pConn->db.lastError().text()));

        QString strStep;
        {
            QSqlQuery q(pConn->db);
            const auto run = [&q, &strStep](const QString& strSql) {
                if (q.exec(strSql)) return true;
                strStep = QCoreApplication::translate("quartz::app::RecordStore", "%1：%2").arg(strSql, q.lastError().text());
                return false;
            };
            // 20260927 ZJH 评审 v2（R24）：auto_vacuum **必须是第一句**——空库上先设 WAL 会把 auto_vacuum=0 写进第 1 页并锁死，
            // 之后再设静默不生效（SQLite 吞掉错误码）。设完读回：新库应为 2（INCREMENTAL）；老库是 0 就只记一句，不影响写
            if (!run(QStringLiteral("PRAGMA auto_vacuum=INCREMENTAL"))) return giveUp(QCoreApplication::translate("quartz::app::RecordStore", "初始化库失败：%1").arg(strStep));
            if (q.exec(QStringLiteral("PRAGMA auto_vacuum")) && q.next() && q.value(0).toInt() != 2) {
                QZ_LOGW("RecordStore", QStringLiteral("库 %1 不是增量回收模式（auto_vacuum=%2），修剪后文件不会缩小")
                                           .arg(fi.absoluteFilePath()).arg(q.value(0).toInt()));
            }
            // 20260927 ZJH WAL：读（导出 / 查询）不挡写。synchronous=FULL（评审 v2 R24）：攒批提交下每批一次 fsync，
            // 换来断电也不丢已提交的——NORMAL 在断电时会丢最近一次检查点之后的提交
            if (!q.exec(QStringLiteral("PRAGMA journal_mode=WAL")) || !q.next()
                || q.value(0).toString().compare(QStringLiteral("wal"), Qt::CaseInsensitive) != 0) {
                return giveUp(QCoreApplication::translate("quartz::app::RecordStore", "库 %1 进不了 WAL 模式（网络盘？只读？）").arg(fi.absoluteFilePath()));
            }
            if (!run(QStringLiteral("PRAGMA synchronous=FULL"))) return giveUp(QCoreApplication::translate("quartz::app::RecordStore", "初始化库失败：%1").arg(strStep));
            // 20260927 ZJH 先看版本、再建表：新版写的库本版不认识后加的列与约束，宁可不写，也不往里写半对的行——
            // 连 CREATE TABLE IF NOT EXISTS 都不该在它上面跑
            if (!run(QStringLiteral("CREATE TABLE IF NOT EXISTS meta(key TEXT PRIMARY KEY, value TEXT)")))
                return giveUp(QCoreApplication::translate("quartz::app::RecordStore", "建表失败：%1").arg(strStep));
            if (q.exec(QStringLiteral("SELECT value FROM meta WHERE key = 'schema'")) && q.next() && q.value(0).toInt() > kSchemaVersion) {
                return giveUp(QCoreApplication::translate("quartz::app::RecordStore", "库 %1 是新版本写的（schema %2 > %3），本版本不写")
                                  .arg(fi.absoluteFilePath()).arg(q.value(0).toInt()).arg(kSchemaVersion));
            }
            const QStringList lstSchema = {
                QStringLiteral("CREATE TABLE IF NOT EXISTS runs("
                               "id INTEGER PRIMARY KEY, ts_ms INTEGER NOT NULL, day TEXT NOT NULL, station TEXT NOT NULL, recipe TEXT, "
                               "run_seq INTEGER, frame_id INTEGER, part_no INTEGER, ok INTEGER NOT NULL, aborted INTEGER NOT NULL, "
                               "has_frame INTEGER NOT NULL, origin TEXT, trig TEXT, total_us INTEGER, image TEXT, "
                               "image_state INTEGER NOT NULL DEFAULT 0, items TEXT, fails TEXT)"),
                QStringLiteral("CREATE INDEX IF NOT EXISTS runs_day ON runs(day)"),
                QStringLiteral("CREATE INDEX IF NOT EXISTS runs_station_ts ON runs(station, ts_ms)"),
                QStringLiteral("CREATE INDEX IF NOT EXISTS runs_part ON runs(part_no)"),
                // 20260927 ZJH 部分索引只收有图的行：`image = ?` 蕴含 `image IS NOT NULL`，SQLite 能用上它（无图的行写 NULL 不写空串）
                QStringLiteral("CREATE INDEX IF NOT EXISTS runs_image ON runs(image) WHERE image IS NOT NULL"),
                QStringLiteral("INSERT OR IGNORE INTO meta(key, value) VALUES('schema', '%1')").arg(kSchemaVersion),
            };
            for (const QString& strSql : lstSchema) {
                if (!run(strSql)) return giveUp(QCoreApplication::translate("quartz::app::RecordStore", "建表失败：%1").arg(strStep));
            }
            // 20260928 ZJH ④：幂等补可空列 skips（不适用的节点）。按 PRAGMA table_info 判列，**不升 schema 版本**（Ruling ④-h）——
            // 升了的话现场回滚旧版，旧版看到 schema 比自己新就一行都不写；而加一个可空列对旧版无害：它的 INSERT 按列名写、不碰这一列。
            // 新库与老库走同一条路（建表语句不带这一列，一律靠这里补），不会一边有一边没有
            bool bHasSkips = false;
            if (!run(QStringLiteral("PRAGMA table_info(runs)"))) return giveUp(QCoreApplication::translate("quartz::app::RecordStore", "读表结构失败：%1").arg(strStep));
            while (q.next()) {
                if (q.value(1).toString() == QLatin1String("skips")) bHasSkips = true;   // 第 2 列是列名
            }
            if (!bHasSkips && !run(QStringLiteral("ALTER TABLE runs ADD COLUMN skips TEXT"))) {
                return giveUp(QCoreApplication::translate("quartz::app::RecordStore", "补列失败：%1").arg(strStep));
            }
        }
        pConn->qInsert = std::make_unique<QSqlQuery>(pConn->db);
        pConn->qImageState = std::make_unique<QSqlQuery>(pConn->db);
        const bool bPrepared =
            pConn->qInsert->prepare(QStringLiteral(
                "INSERT INTO runs(ts_ms, day, station, recipe, run_seq, frame_id, part_no, ok, aborted, has_frame, origin, trig, "
                "total_us, image, image_state, items, fails, skips) VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)"))
            // 20260927 ZJH 回报只改「已交写」的行：写失败 / 被拒 / 清理都从 1 出发；已经是别的状态的不动（同一张图不会有两个结局）
            && pConn->qImageState->prepare(QStringLiteral("UPDATE runs SET image_state = ? WHERE image = ? AND image_state = 1"));
        if (!bPrepared) {
            const QString strErr = pConn->qInsert->lastError().text() + QLatin1Char(' ') + pConn->qImageState->lastError().text();
            pConn->qInsert.reset();
            pConn->qImageState.reset();
            return giveUp(QCoreApplication::translate("quartz::app::RecordStore", "预编译语句失败：%1").arg(strErr));
        }
        m_pConn = std::move(pConn);
        m_bPrunePending = true;   // 20260927 ZJH 刚打开：先修剪一轮（上次关机前可能跨过了几天）
        {
            QMutexLocker locker(&m_statsMutex);
            m_bOpen = true;
        }
        QZ_LOGI("RecordStore", QStringLiteral("记录库已打开：%1").arg(fi.absoluteFilePath()));
        return true;
    }

    void close() {
        if (m_pConn) {
            m_pConn->qInsert.reset();
            m_pConn->qImageState.reset();
            m_pConn->db.close();
            m_pConn.reset();
        }
        if (m_bAdded) {
            QSqlDatabase::removeDatabase(m_strConn);   // 20260927 ZJH 句柄与语句都已销毁，这里不会报 still in use
            m_bAdded = false;
        }
        QMutexLocker locker(&m_statsMutex);
        m_bOpen = false;
    }

    bool writeOne(const RecordOp& op, QString* pErr) {
        if (!ensureOpen(pErr)) return false;
        if (!m_bInTx) {
            if (!m_pConn->db.transaction()) {
                *pErr = QCoreApplication::translate("quartz::app::RecordStore", "开事务失败：%1").arg(m_pConn->db.lastError().text());
                noteError(*pErr);
                return false;
            }
            m_bInTx = true;
            m_nBatchRows = 0;
            m_txTimer.start();
        }
        bool bOk = false;
        switch (op.kind) {
        case RecordOp::Kind::Insert:     bOk = execInsert(op.row, pErr); break;
        case RecordOp::Kind::ImageState: bOk = execImageState(op.strImage, op.state, pErr); break;
        case RecordOp::Kind::Purge:      bOk = execPurge(op.lstImages, pErr); break;
        }
        if (!bOk) {
            // 20260927 ZJH 语句失败多半是 IO 级错误（盘满 / 盘掉），SQLite 可能已自动回滚整个事务——保守起见整批回滚并如实计数
            rollbackBatch(*pErr);
            return false;
        }
        ++m_nBatchRows;
        // 20260927 ZJH 清盘回报一条可能是几千句 UPDATE，写完就提交，别让事务无限长
        if (op.kind == RecordOp::Kind::Purge || m_nBatchRows >= m_cfg.nBatchMax || m_txTimer.elapsed() >= m_cfg.nBatchMs) commit();
        return true;
    }

    bool execInsert(const RunRow& r, QString* pErr) {
        const QString strDay = vision::dayString(r.nTsMs);
        if (strDay != m_strLastDay) {
            // 20260927 ZJH 跨日：挂一次修剪（在空闲时分片做）
            if (!m_strLastDay.isEmpty()) m_bPrunePending = true;
            m_strLastDay = strDay;
        }
        QSqlQuery& q = *m_pConn->qInsert;
        q.bindValue(0, r.nTsMs);
        q.bindValue(1, strDay);
        q.bindValue(2, r.strStation);
        q.bindValue(3, nullableText(r.strRecipe));
        q.bindValue(4, static_cast<qint64>(r.nRunSeq));
        q.bindValue(5, static_cast<qint64>(r.nFrameId));
        q.bindValue(6, static_cast<qint64>(r.nPartNo));
        q.bindValue(7, r.bOk ? 1 : 0);
        q.bindValue(8, r.bAborted ? 1 : 0);
        q.bindValue(9, r.bHasFrame ? 1 : 0);
        q.bindValue(10, nullableText(r.strOrigin));
        q.bindValue(11, nullableText(r.strTrigger));
        q.bindValue(12, r.nTotalUs);
        q.bindValue(13, nullableText(r.strImage));
        q.bindValue(14, static_cast<int>(r.imageState));
        q.bindValue(15, nullableText(itemsJson(r.items)));
        q.bindValue(16, nullableText(failsJson(r.nodes)));
        q.bindValue(17, nullableText(skipsJson(r.nodes)));   // 20260928 ZJH ④：不适用的节点（逐件留痕）；⑤b 起连「没有可测」一并记
        if (!q.exec()) {
            *pErr = QCoreApplication::translate("quartz::app::RecordStore", "插行失败（%1 / 序号 %2）：%3").arg(r.strStation).arg(r.nRunSeq).arg(q.lastError().text());
            return false;
        }
        return true;
    }

    bool execImageState(const QString& strImage, ImageState state, QString* pErr) {
        QSqlQuery& q = *m_pConn->qImageState;
        q.bindValue(0, static_cast<int>(state));
        q.bindValue(1, strImage);
        if (!q.exec()) {
            *pErr = QCoreApplication::translate("quartz::app::RecordStore", "更新图状态失败（%1）：%2").arg(strImage, q.lastError().text());
            return false;
        }
        return true;
    }

    bool execPurge(const QStringList& lstImages, QString* pErr) {
        for (const QString& strImage : lstImages) {
            if (!execImageState(strImage, ImageState::Purged, pErr)) return false;
        }
        return true;
    }

    void commit() {
        if (!m_bInTx || !m_pConn) return;
        if (!m_pConn->db.commit()) {
            const QString strErr = m_pConn->db.lastError().text();
            m_pConn->db.rollback();
            noteLost(m_nBatchRows, QCoreApplication::translate("quartz::app::RecordStore", "提交失败：%1").arg(strErr));
        }
        m_bInTx = false;
        m_nBatchRows = 0;
    }

    void rollbackBatch(const QString& strWhy) {
        if (m_bInTx && m_pConn) m_pConn->db.rollback();
        // 20260927 ZJH 这一批里之前已执行的行随回滚一起没了——算「提交丢失」，与写函数自己的失败（当前这条）分开计
        noteLost(m_nBatchRows, strWhy);
        m_bInTx = false;
        m_nBatchRows = 0;
    }

    // 20260927 ZJH 按保留天数分片删（只在空闲、且不在排空时）。DELETE … LIMIT 在自带 SQLite 里没编进去，
    // 用 rowid IN (子查询 LIMIT) 的写法（评审 v2 R24）；一片删满说明还有，留着下次空闲接着删
    void pruneSlice() {
        if (!m_bPrunePending || !m_pConn || m_bInTx) return;
        const int nDays = m_nRecordDays.load();
        if (nDays <= 0) { m_bPrunePending = false; return; }
        const QDate dToday = m_cfg.fnToday ? m_cfg.fnToday() : QDate::currentDate();
        if (!dToday.isValid()) return;   // 20260927 ZJH 清盘线程识破了时钟前跳：暂停修剪，挂着等恢复
        // 20260927 ZJH 「留 N 天」= 今天与之前的 N-1 天（与清盘的口径一致）：早于 today-(N-1) 的删
        const QString strCutoff = dToday.addDays(-(nDays - 1)).toString(QStringLiteral("yyyy-MM-dd"));
        QSqlQuery q(m_pConn->db);
        q.prepare(QStringLiteral("DELETE FROM runs WHERE rowid IN (SELECT rowid FROM runs WHERE day < ? LIMIT ?)"));
        q.bindValue(0, strCutoff);
        q.bindValue(1, m_cfg.nPruneChunk);
        if (!q.exec()) {
            noteError(QCoreApplication::translate("quartz::app::RecordStore", "修剪过期行失败：%1").arg(q.lastError().text()));
            m_bPrunePending = false;   // 20260927 ZJH 别每次空闲都撞同一个错；下次跨日或重开库再试
            return;
        }
        const int nDeleted = q.numRowsAffected();
        if (nDeleted > 0) {
            QMutexLocker locker(&m_statsMutex);
            m_nPruned += static_cast<quint64>(nDeleted);
        }
        if (nDeleted < m_cfg.nPruneChunk) {
            m_bPrunePending = false;
            // 20260927 ZJH 删完了：把空出来的页还给文件系统（增量回收模式下才有效；老库是 0 模式时这句什么也不做）
            QSqlQuery qv(m_pConn->db);
            qv.exec(QStringLiteral("PRAGMA incremental_vacuum"));
            if (nDeleted > 0 || m_nPrunedThisRound > 0) {
                QZ_LOGI("RecordStore", QStringLiteral("按保留 %1 天修剪到 %2 之前，本轮删 %3 行").arg(nDays).arg(strCutoff)
                                           .arg(m_nPrunedThisRound + nDeleted));
            }
            m_nPrunedThisRound = 0;
        } else {
            m_nPrunedThisRound += nDeleted;
        }
    }

    void noteError(const QString& strErr) {
        QZ_LOGW("RecordStore", QStringLiteral("记录库出错：%1").arg(strErr));   // 20260930 ZJH P6f：日志句子留中文，报错原因随界面语言（裁定 P6-j）
        QMutexLocker locker(&m_statsMutex);
        m_strLastError = strErr;
    }

    void noteLost(int nRows, const QString& strWhy) {
        if (nRows > 0) QZ_LOGE("RecordStore", QStringLiteral("%1 行没落库（%2）").arg(nRows).arg(strWhy));
        QMutexLocker locker(&m_statsMutex);
        m_nCommitLost += static_cast<quint64>(nRows > 0 ? nRows : 0);
        m_strLastError = strWhy;
    }

    void bumpOpenFailures() {
        QMutexLocker locker(&m_statsMutex);
        ++m_nOpenFailures;
    }

    QString lastError() const {
        QMutexLocker locker(&m_statsMutex);
        return m_strLastError;
    }

    Stats stats() const {
        Stats st;
        st.sink = m_sink.stats();
        {
            QMutexLocker locker(&m_statsMutex);
            st.nCommitLost = m_nCommitLost;
            st.nOpenFailures = m_nOpenFailures;
            st.nPruned = m_nPruned;
            st.bOpen = m_bOpen;
            st.strLastError = m_strLastError;
        }
        // 20260927 ZJH 库大小 = 主文件 + WAL（WAL 在检查点之前可能比主文件还大，只看主文件会低估）
        st.nDbBytes = QFileInfo(m_cfg.strDbPath).size() + QFileInfo(m_cfg.strDbPath + QStringLiteral("-wal")).size();
        return st;
    }

    Config                  m_cfg;
    QString                 m_strConn;
    std::atomic<int>        m_nRecordDays;
    // 20260927 ZJH 只在写库线程上碰
    std::unique_ptr<Conn>   m_pConn;
    bool                    m_bAdded = false;
    bool                    m_bInTx = false;
    int                     m_nBatchRows = 0;
    QElapsedTimer           m_txTimer;
    QString                 m_strLastDay;
    bool                    m_bPrunePending = false;
    int                     m_nPrunedThisRound = 0;
    qint64                  m_nLastOpenAttemptMs = 0;
    // 20260927 ZJH 统计：写库线程写、界面线程读
    mutable QMutex          m_statsMutex;
    quint64                 m_nCommitLost = 0;
    quint64                 m_nOpenFailures = 0;
    quint64                 m_nPruned = 0;
    bool                    m_bOpen = false;
    QString                 m_strLastError;
    // 20260927 ZJH **排在最后**：成员按声明逆序析构，它最先死——它的析构会 join 写库线程，而线程上的钩子要用上面所有成员
    foundation::AsyncSink<RecordOp> m_sink;
};

RecordStore::RecordStore(const Config& cfg) : m_pImpl(std::make_unique<Impl>(cfg)) {}
RecordStore::~RecordStore() = default;

bool RecordStore::start() { return m_pImpl->m_sink.start(); }
void RecordStore::stop() { m_pImpl->m_sink.stop(); }

bool RecordStore::submit(RecordOp op) {
    // 20260927 ZJH 评审 v2（R12）：回报走预留格——插行被拒只是这一行没落库，回报被拒则让库里一张图的结局永远写错
    if (op.kind == RecordOp::Kind::Insert) return m_pImpl->m_sink.submit(std::move(op));
    return m_pImpl->m_sink.submitReserved(std::move(op));
}

RecordStore::Stats RecordStore::stats() const { return m_pImpl->stats(); }

void RecordStore::setRecordDays(int nDays) { m_pImpl->m_nRecordDays.store(nDays < 0 ? 0 : nDays); }

}
