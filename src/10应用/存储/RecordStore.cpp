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
    return s.isEmpty() ? QVariant(QMetaType::fromType<QString>()) : QVariant(s);  // 20261031 ZJH 空串返回带 QString 类型的空变体，绑定后即 NULL
}

// 20260927 ZJH 数值进 JSON：NaN / 无穷写 null（卡尺量不到边时 value 是 NaN——那本身就是一条要留下的证据）
QJsonValue numOrNull(double d) {
    return std::isfinite(d) ? QJsonValue(d) : QJsonValue();  // 20261031 ZJH 有限值照写，NaN 或无穷写成 JSON 的 null
}

// 20260927 ZJH 检查项 → 行内 JSON。键用短名省空间（每行约 1 KB 的大头就在这里）；不限的上下限（±1e9 哨兵）与空单位不写
QString itemsJson(const QVector<abi::CheckItem>& items) {
    if (items.isEmpty()) return QString();  // 20261031 ZJH 没有检查项：返回空串，列里写 NULL
    QJsonArray arr;  // 20261031 ZJH 收集每个检查项的 JSON 对象
    // 20261031 ZJH 逐个检查项序列化成一个对象
    for (const abi::CheckItem& it : items) {
        QJsonObject o;                      // 20261031 ZJH 本检查项的 JSON 对象
        o.insert(QStringLiteral("n"), it.strNode);  // 20261031 ZJH n：所属节点名
        o.insert(QStringLiteral("i"), it.strName);  // 20261031 ZJH i：检查项名
        if (!it.strSource.isEmpty()) o.insert(QStringLiteral("s"), it.strSource);  // 20261031 ZJH s：数据来源，有才写
        o.insert(QStringLiteral("v"), numOrNull(it.dValue));                       // 20261031 ZJH v：测量值，量不到时写 null
        if (!abi::CheckItem::unlimited(it.dMin)) o.insert(QStringLiteral("lo"), numOrNull(it.dMin));  // 20261031 ZJH lo：下限，不限时不写
        if (!abi::CheckItem::unlimited(it.dMax)) o.insert(QStringLiteral("hi"), numOrNull(it.dMax));  // 20261031 ZJH hi：上限，不限时不写
        if (!it.strUnit.isEmpty()) o.insert(QStringLiteral("u"), it.strUnit);      // 20261031 ZJH u：单位，有才写
        o.insert(QStringLiteral("ok"), it.bOk ? 1 : 0);  // 20261031 ZJH ok：本项是否通过（1 / 0）
        // 20260928 ZJH ⑤b R13 逐个检测：只在有值时写（不是逐个的项与今天逐字相同，加法式改动不升 schema，同 ④ 加 skips 列的立场）。
        // k = 第几个（1 起，与界面、导出同一记法）；cv = 序号是穴位号；nt = 这一个为什么没量（引擎补的占位项）；
        // r / c = 这一个的位置（事后对得回是料盘上哪一件）。位置只为认件、不是测量值，保留一位小数省地方（N 个 × 每项两个数）
        if (it.nInstance >= 0) o.insert(QStringLiteral("k"), it.nInstance + 1);
        if (it.bCavity) o.insert(QStringLiteral("cv"), 1);  // 20261031 ZJH cv：序号表示穴位号
        if (!it.strNote.isEmpty()) o.insert(QStringLiteral("nt"), it.strNote);  // 20261031 ZJH nt：这一个没量的原因
        // 20261031 ZJH r：这一个的行坐标，保留一位小数
        if (std::isfinite(it.dInstRow)) o.insert(QStringLiteral("r"), std::round(it.dInstRow * 10.0) / 10.0);
        // 20261031 ZJH c：这一个的列坐标，保留一位小数
        if (std::isfinite(it.dInstCol)) o.insert(QStringLiteral("c"), std::round(it.dInstCol * 10.0) / 10.0);
        // 20260929 ZJH P5d（表达式判定 裁定 P5-n）：提示项加 w=1——原始标志照存（ok 仍是 1），怎么显示由读的一方按「ok 且 w」定；只在提示时写
        if (it.bWarn) o.insert(QStringLiteral("w"), 1);
        arr.append(o);  // 20261031 ZJH 收进数组
    }
    return QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact));  // 20261031 ZJH 紧凑格式输出，省库空间
}

// 20260927 ZJH 没通过的节点 → 行内 JSON（NG 的根因：哪个节点、什么状态、算子写的原因）。全通过写 NULL
QString failsJson(const QVector<vision::NodeBrief>& nodes) {
    QJsonArray arr;  // 20261031 ZJH 收集没通过的节点
    // 20261031 ZJH 只挑没通过的节点
    for (const vision::NodeBrief& n : nodes) {
        if (n.bOk) continue;  // 20261031 ZJH 通过的节点不记
        QJsonObject o;        // 20261031 ZJH 本节点的 JSON 对象
        o.insert(QStringLiteral("n"), n.strNode);  // 20261031 ZJH n：节点名
        o.insert(QStringLiteral("st"), QString::fromLatin1(abi::toolStatusName(n.status)));  // 20261031 ZJH st：节点状态名
        if (!n.strError.isEmpty()) o.insert(QStringLiteral("e"), n.strError);                // 20261031 ZJH e：算子写的出错原因，有才写
        o.insert(QStringLiteral("us"), n.nUs);     // 20261031 ZJH us：节点耗时（微秒）
        arr.append(o);  // 20261031 ZJH 收进数组
    }
    if (arr.isEmpty()) return QString();           // 20261031 ZJH 全通过：返回空串，列里写 NULL
    return QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact));  // 20261031 ZJH 紧凑格式输出
}

// 20261109 ZJH CPK 统计 P2：随件落盘的数 → 行内 JSON 对象 {键: 值}（QJsonObject 键序固定，字节可复现）；NaN / 无穷写 null。没有写 NULL
QString valsJson(const QMap<QString, double>& mapVals) {
    if (mapVals.isEmpty()) return QString();   // 20261109 ZJH 没有：返回空串，列里写 NULL（检测工位没选工具字段时每行都是这样）
    QJsonObject o;                             // 20261109 ZJH 结果对象
    for (auto it = mapVals.cbegin(); it != mapVals.cend(); ++it) o.insert(it.key(), numOrNull(it.value()));   // 20261109 ZJH 逐个键：有限值照写，NaN 写 null
    return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));   // 20261109 ZJH 紧凑格式输出
}

// 20260928 ZJH ④ 条件跳过（用户 09-27「跳过状态必须纳入审计」）：这一件**不适用**（条件没放行）的节点 → 行内 JSON
// [{"n":节点,"e":原因（哪个条件、读到什么）}]，逐件留痕「第 N 件的某项检查没做、为什么」。没有写 NULL。
// 只记不适用（Ruling ④-h）：停用是配置状态，审计里有「停用 / 启用」那一条，逐行重复只占地方
// 20260928 ZJH ⑤b R6：「没有可测」（逐个检测的源这一件一个都没有）也随件变，一并记；判据与无头统计共用 skipIsPerPart。
// 原因串自带开头词（「不适用：…」/「没有可测：…」），两种不另加键区分
QString skipsJson(const QVector<vision::NodeBrief>& nodes) {
    QJsonArray arr;  // 20261031 ZJH 收集随件变化的跳过节点
    // 20261031 ZJH 逐个节点挑出本件跳过的
    for (const vision::NodeBrief& n : nodes) {
        if (n.status != abi::ToolStatus::Skipped || !vision::skipIsPerPart(n.skipReason)) continue;  // 20261031 ZJH 只要「跳过」且原因随件变的，停用等配置性跳过不记
        QJsonObject o;  // 20261031 ZJH 本节点的 JSON 对象
        o.insert(QStringLiteral("n"), n.strNode);  // 20261031 ZJH n：节点名
        if (!n.strError.isEmpty()) o.insert(QStringLiteral("e"), n.strError);                        // 20261031 ZJH e：跳过原因（带开头词），有才写
        arr.append(o);  // 20261031 ZJH 收进数组
    }
    if (arr.isEmpty()) return QString();  // 20261031 ZJH 没有这类节点：返回空串，列里写 NULL
    return QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact));  // 20261031 ZJH 紧凑格式输出
}

}

// 20261031 ZJH 造一条插行操作，行数据移进来
RecordOp RecordOp::insert(RunRow row) {
    RecordOp op;  // 20261031 ZJH 新的操作条目
    op.kind = Kind::Insert;  // 20261031 ZJH 标成插行
    op.row = std::move(row);  // 20261031 ZJH 行数据移入，省一次拷贝
    return op;                // 20261031 ZJH 交回调用方去 submit
}

// 20261031 ZJH 造一条图状态回报：哪张图、变成什么状态
RecordOp RecordOp::imageState(const QString& strImage, ImageState state) {
    RecordOp op;  // 20261031 ZJH 新的操作条目
    op.kind = Kind::ImageState;  // 20261031 ZJH 标成图状态回报
    op.strImage = strImage;      // 20261031 ZJH 图的相对路径，UPDATE 按它找行
    op.state = state;            // 20261031 ZJH 新状态
    return op;                   // 20261031 ZJH 交回调用方去 submit
}

// 20261031 ZJH 造一条清盘回报：这批图已被实际删掉
RecordOp RecordOp::purge(QStringList lstImages) {
    RecordOp op;  // 20261031 ZJH 新的操作条目
    op.kind = Kind::Purge;  // 20261031 ZJH 标成清盘回报
    op.lstImages = std::move(lstImages);  // 20261031 ZJH 实际删掉的图路径移入
    return op;              // 20261031 ZJH 交回调用方去 submit
}

// 20261031 ZJH 落库的实现：连接、事务攒批、修剪都在写库线程上
class RecordStore::Impl {
public:
    // 20260927 ZJH 写库线程独占的连接：句柄与预编译语句都在这里，关连接时整个析构掉，然后才 removeDatabase
    struct Conn {
        QSqlDatabase               db;  // 20261031 ZJH 本线程的 SQLite 连接句柄
        std::unique_ptr<QSqlQuery> qInsert;  // 20261031 ZJH 预编译的插行语句
        std::unique_ptr<QSqlQuery> qImageState;  // 20261031 ZJH 预编译的图状态更新语句
    };

    // 20261031 ZJH 构造：生成唯一连接名，建写库队列，每条操作交给 writeOne
    explicit Impl(const Config& cfg)
        : m_cfg(cfg)
        , m_strConn(QStringLiteral("quartz_records_%1").arg(++s_nConnSeq))
        , m_nRecordDays(cfg.nRecordDays)
        , m_sink(makeSinkConfig(cfg), [this](const RecordOp& op, QString* pErr) { return writeOne(op, pErr); }) {
        foundation::AsyncSink<RecordOp>::Hooks hooks;  // 20261031 ZJH 写库线程的起止与空闲钩子
        hooks.fnThreadStart = [this] { onThreadStart(); };  // 20261031 ZJH 线程起来时开库
        hooks.fnIdle = [this](bool bDraining) { onIdle(bDraining); };  // 20261031 ZJH 队列空了时提交，并顺手修剪
        hooks.fnThreadExit = [this](bool bOverdue) { onThreadExit(bOverdue); };  // 20261031 ZJH 线程退出前提交并关库
        m_sink.setHooks(hooks);  // 20261031 ZJH 把钩子装到写库队列上
    }

    // 20260927 ZJH 先停线程（它的钩子要用下面这些成员），再让成员析构
    ~Impl() { m_sink.stop(); }

    // 20261031 ZJH 把落库配置翻成写库队列的配置
    static foundation::AsyncSink<RecordOp>::Config makeSinkConfig(const Config& cfg) {
        foundation::AsyncSink<RecordOp>::Config out;  // 20261031 ZJH 写库队列的配置
        out.nCapacity = cfg.nCapacity;                // 20261031 ZJH 普通格容量（插行用）
        out.nReserve = cfg.nReserve;                  // 20261031 ZJH 预留格容量（回报用）
        out.nDrainMs = cfg.nDrainMs;                  // 20261031 ZJH 停机排空的最长等待
        out.overflow = foundation::SinkOverflow::RejectNewest;   // 20260927 ZJH 行是证据：满了拒最新，不丢最旧（HC3 §2）
        out.strName = QStringLiteral("RecordStore");             // 20261031 ZJH 队列名，写日志时标明是哪条队列
        return out;  // 20261031 ZJH 返回给队列构造用
    }

    // ---- 以下全部只在写库线程上跑 ----

    void onThreadStart() {
        QString strErr;  // 20261031 ZJH 开库失败的原因
        if (!open(&strErr)) noteError(strErr);  // 20261031 ZJH 开不了先记错，之后写入时由 ensureOpen 节流重试
    }

    // 20261031 ZJH 空闲钩子：队列一空就提交，不在排空时再修剪一片
    void onIdle(bool bDraining) {
        commit();  // 20261031 ZJH 先把攒着的事务提交掉，进程崩了也不丢
        // 20260927 ZJH 停机排空时不修剪（评审 v2 R24）：修剪是可推迟的活，排空只该把证据写完
        if (!bDraining) pruneSlice();
    }

    // 20261031 ZJH 退出钩子：提交已执行的一批后关库
    void onThreadExit(bool bOverdue) {
        // 20260927 ZJH 排空超时也照样尝试提交已执行的那一批（尽力而为）：放弃的是还没写的，已经写进事务的没有理由丢
        if (bOverdue) QZ_LOGW("RecordStore", QStringLiteral("停机排空超时，提交已执行的 %1 行后关库").arg(m_nBatchRows));
        commit();  // 20261031 ZJH 提交已写进事务的行
        close();   // 20261031 ZJH 销毁语句与连接并移除连接名
    }

    // 20261031 ZJH 写之前确保库开着，打不开时按 nReopenMs 节流重试
    bool ensureOpen(QString* pErr) {
        if (m_pConn) return true;  // 20261031 ZJH 已经开着，直接可写
        const qint64 nNow = QDateTime::currentMSecsSinceEpoch();  // 20261031 ZJH 当前时刻，用来判节流
        // 20261031 ZJH 上次尝试离现在不到重试间隔
        if (m_nLastOpenAttemptMs != 0 && nNow - m_nLastOpenAttemptMs < m_cfg.nReopenMs) {
            // 20260927 ZJH 节流：盘不在时每条记录都去开一次库，会把写库线程拖成「每条几百毫秒」
            *pErr = QCoreApplication::translate("quartz::app::RecordStore", "库没打开（%1 ms 内不重试）：%2").arg(m_cfg.nReopenMs).arg(lastError());
            return false;  // 20261031 ZJH 节流期内不再试开，本条写不成
        }
        // 20261031 ZJH 过了节流期，再试一次开库
        if (!open(pErr)) {
            noteError(*pErr);  // 20261031 ZJH 记下失败原因
            return false;      // 20261031 ZJH 还是打不开，本条写不成
        }
        return true;           // 20261031 ZJH 库已开好
    }

    // 20261031 ZJH 开库：建目录、加连接、设 PRAGMA、核版本、建表补列、预编译语句
    bool open(QString* pErr) {
        m_nLastOpenAttemptMs = QDateTime::currentMSecsSinceEpoch();  // 20261031 ZJH 记下这次尝试的时刻，供节流判断
        const QFileInfo fi(m_cfg.strDbPath);  // 20261031 ZJH 库文件路径信息
        // 20261031 ZJH 没配路径或建不出库所在目录
        if (m_cfg.strDbPath.isEmpty() || !QDir().mkpath(fi.absolutePath())) {
            // 20261031 ZJH 报出建不出的目录
            *pErr = QCoreApplication::translate("quartz::app::RecordStore", "建不出库目录：%1").arg(fi.absolutePath());
            bumpOpenFailures();               // 20261031 ZJH 计一次开库失败
            return false;                     // 20261031 ZJH 开库失败
        }
        auto pConn = std::make_unique<Conn>();  // 20261031 ZJH 新连接先放在局部，全部成功才交给成员
        pConn->db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_strConn);  // 20261031 ZJH 按唯一连接名加一条 SQLite 连接
        m_bAdded = true;                        // 20261031 ZJH 记下已加过连接名，关库时要移除
        // 20261031 ZJH 失败收尾：记原因、销毁句柄、移除连接、计失败次数
        const auto giveUp = [this, &pConn, pErr](const QString& str) {
            *pErr = str;                        // 20261031 ZJH 失败原因交回调用方
            pConn.reset();                            // 20260927 ZJH 先毁句柄，再移除连接——顺序反了 Qt 报 still in use
            QSqlDatabase::removeDatabase(m_strConn);  // 20261031 ZJH 移除这条连接名
            m_bAdded = false;                   // 20261031 ZJH 连接名已移除
            bumpOpenFailures();                 // 20261031 ZJH 计一次开库失败
            return false;                       // 20261031 ZJH 开库失败
        };
        // 20261031 ZJH 驱动没加载时连接无效
        if (!pConn->db.isValid()) {
            // 20260927 ZJH 部署漏了驱动插件的表现就是这一句（编译期看不出来，与 CLAUDE.md #8/#9 同一类坑）
            return giveUp(QCoreApplication::translate("quartz::app::RecordStore", "QSQLITE 驱动没加载（程序目录下缺 sqldrivers/qsqlite.dll？已加载的驱动：%1）")
                              .arg(QSqlDatabase::drivers().join(QStringLiteral(", "))));
        }
        pConn->db.setDatabaseName(fi.absoluteFilePath());  // 20261031 ZJH 库文件用绝对路径
        // 20261031 ZJH 打不开库文件就放弃
        if (!pConn->db.open()) return giveUp(QCoreApplication::translate("quartz::app::RecordStore", "打不开库 %1：%2").arg(fi.absoluteFilePath(), pConn->db.lastError().text()));

        QString strStep;  // 20261031 ZJH 出错那一步的语句与原因
        {
            QSqlQuery q(pConn->db);  // 20261031 ZJH 建库用的临时查询，出了这个块就销毁
            // 20261031 ZJH 执行一句 SQL，失败时把语句与原因记进 strStep
            const auto run = [&q, &strStep](const QString& strSql) {
                if (q.exec(strSql)) return true;  // 20261031 ZJH 执行成功
                // 20261031 ZJH 记下失败的语句与原因
                strStep = QCoreApplication::translate("quartz::app::RecordStore", "%1：%2").arg(strSql, q.lastError().text());
                return false;                     // 20261031 ZJH 执行失败
            };
            // 20260927 ZJH 评审 v2（R24）：auto_vacuum **必须是第一句**——空库上先设 WAL 会把 auto_vacuum=0 写进第 1 页并锁死，
            // 之后再设静默不生效（SQLite 吞掉错误码）。设完读回：新库应为 2（INCREMENTAL）；老库是 0 就只记一句，不影响写
            if (!run(QStringLiteral("PRAGMA auto_vacuum=INCREMENTAL"))) return giveUp(QCoreApplication::translate("quartz::app::RecordStore", "初始化库失败：%1").arg(strStep));
            // 20261031 ZJH 读回回收模式，不是增量（2）就记一句警告
            if (q.exec(QStringLiteral("PRAGMA auto_vacuum")) && q.next() && q.value(0).toInt() != 2) {
                QZ_LOGW("RecordStore", QStringLiteral("库 %1 不是增量回收模式（auto_vacuum=%2），修剪后文件不会缩小")  // 20261031 ZJH 只警告，不影响写库
                                           .arg(fi.absoluteFilePath()).arg(q.value(0).toInt()));
            }
            // 20260927 ZJH WAL：读（导出 / 查询）不挡写。synchronous=FULL（评审 v2 R24）：攒批提交下每批一次 fsync，
            // 换来断电也不丢已提交的——NORMAL 在断电时会丢最近一次检查点之后的提交
            if (!q.exec(QStringLiteral("PRAGMA journal_mode=WAL")) || !q.next()
                || q.value(0).toString().compare(QStringLiteral("wal"), Qt::CaseInsensitive) != 0) {
                // 20261031 ZJH 进不了 WAL 就放弃开库
                return giveUp(QCoreApplication::translate("quartz::app::RecordStore", "库 %1 进不了 WAL 模式（网络盘？只读？）").arg(fi.absoluteFilePath()));
            }
            // 20261031 ZJH 设断电不丢已提交的同步级别
            if (!run(QStringLiteral("PRAGMA synchronous=FULL"))) return giveUp(QCoreApplication::translate("quartz::app::RecordStore", "初始化库失败：%1").arg(strStep));
            // 20260927 ZJH 先看版本、再建表：新版写的库本版不认识后加的列与约束，宁可不写，也不往里写半对的行——
            // 连 CREATE TABLE IF NOT EXISTS 都不该在它上面跑
            if (!run(QStringLiteral("CREATE TABLE IF NOT EXISTS meta(key TEXT PRIMARY KEY, value TEXT)")))
                return giveUp(QCoreApplication::translate("quartz::app::RecordStore", "建表失败：%1").arg(strStep));
            // 20261031 ZJH 库里记的版本比本程序新
            if (q.exec(QStringLiteral("SELECT value FROM meta WHERE key = 'schema'")) && q.next() && q.value(0).toInt() > kSchemaVersion) {
                // 20261031 ZJH 新版本写的库，本版本一行都不写
                return giveUp(QCoreApplication::translate("quartz::app::RecordStore", "库 %1 是新版本写的（schema %2 > %3），本版本不写")
                                  .arg(fi.absoluteFilePath()).arg(q.value(0).toInt()).arg(kSchemaVersion));
            }
            // 20261031 ZJH 建表与索引语句，依次执行
            const QStringList lstSchema = {
                QStringLiteral("CREATE TABLE IF NOT EXISTS runs("  // 20261031 ZJH 运行记录主表，每次运行一行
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
            // 20261031 ZJH 逐句建表建索引
            for (const QString& strSql : lstSchema) {
                // 20261031 ZJH 任一句失败就放弃开库
                if (!run(strSql)) return giveUp(QCoreApplication::translate("quartz::app::RecordStore", "建表失败：%1").arg(strStep));
            }
            // 20260928 ZJH ④：幂等补可空列 skips（不适用的节点）。按 PRAGMA table_info 判列，**不升 schema 版本**（Ruling ④-h）——
            // 升了的话现场回滚旧版，旧版看到 schema 比自己新就一行都不写；而加一个可空列对旧版无害：它的 INSERT 按列名写、不碰这一列。
            // 新库与老库走同一条路（建表语句不带这一列，一律靠这里补），不会一边有一边没有
            bool bHasSkips = false;
            bool bHasVals = false;   // 20261109 ZJH CPK 统计 P2：vals 列（随件落盘的数）在不在
            // 20261031 ZJH 读 runs 表的列清单
            if (!run(QStringLiteral("PRAGMA table_info(runs)"))) return giveUp(QCoreApplication::translate("quartz::app::RecordStore", "读表结构失败：%1").arg(strStep));
            // 20261031 ZJH 逐列看有没有 skips 列
            while (q.next()) {
                if (q.value(1).toString() == QLatin1String("skips")) bHasSkips = true;   // 第 2 列是列名
                if (q.value(1).toString() == QLatin1String("vals")) bHasVals = true;     // 20261109 ZJH P2：vals 列
            }
            // 20261031 ZJH 老库缺 skips 列就补上
            if (!bHasSkips && !run(QStringLiteral("ALTER TABLE runs ADD COLUMN skips TEXT"))) {
                // 20261031 ZJH 补列失败就放弃开库
                return giveUp(QCoreApplication::translate("quartz::app::RecordStore", "补列失败：%1").arg(strStep));
            }
            // 20261109 ZJH CPK 统计 P2：schema 2 的 vals 列——同 skips 一律靠这里补（新库建表语句不带它，新老库走同一条路）；老行新列为空。
            // 再开一次看到列已在、不再 ALTER（重复列会让库再也打不开）
            if (!bHasVals && !run(QStringLiteral("ALTER TABLE runs ADD COLUMN vals TEXT"))) {
                return giveUp(QCoreApplication::translate("quartz::app::RecordStore", "补列失败：%1").arg(strStep));   // 20261109 ZJH 补列失败就放弃开库
            }
            // 20261109 ZJH 版本号改写成本版（老库是 1：补完列才升，列补不上就停在上面、版本不动）。上面已核过「不比本版新」，这里只会往上改
            if (!run(QStringLiteral("UPDATE meta SET value = '%1' WHERE key = 'schema' AND CAST(value AS INTEGER) < %1").arg(kSchemaVersion))) {
                return giveUp(QCoreApplication::translate("quartz::app::RecordStore", "建表失败：%1").arg(strStep));   // 20261109 ZJH 改不了版本号：放弃开库
            }
        }
        pConn->qInsert = std::make_unique<QSqlQuery>(pConn->db);  // 20261031 ZJH 插行语句对象，绑定在本连接上
        pConn->qImageState = std::make_unique<QSqlQuery>(pConn->db);  // 20261031 ZJH 图状态更新语句对象，绑定在本连接上
        const bool bPrepared =  // 20261031 ZJH 两句都预编译成功才算好
            pConn->qInsert->prepare(QStringLiteral(
                "INSERT INTO runs(ts_ms, day, station, recipe, run_seq, frame_id, part_no, ok, aborted, has_frame, origin, trig, "
                "total_us, image, image_state, items, fails, skips, vals) VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)"))   // 20261109 ZJH P2：加 vals
            // 20260927 ZJH 回报只改「已交写」的行：写失败 / 被拒 / 清理都从 1 出发；已经是别的状态的不动（同一张图不会有两个结局）
            && pConn->qImageState->prepare(QStringLiteral("UPDATE runs SET image_state = ? WHERE image = ? AND image_state = 1"));
        // 20261031 ZJH 有一句预编译失败
        if (!bPrepared) {
            // 20261031 ZJH 两句的错误信息拼在一起
            const QString strErr = pConn->qInsert->lastError().text() + QLatin1Char(' ') + pConn->qImageState->lastError().text();
            pConn->qInsert.reset();  // 20261031 ZJH 先销毁语句，再移除连接
            pConn->qImageState.reset();  // 20261031 ZJH 同上，先毁语句
            // 20261031 ZJH 预编译失败就放弃开库
            return giveUp(QCoreApplication::translate("quartz::app::RecordStore", "预编译语句失败：%1").arg(strErr));
        }
        m_pConn = std::move(pConn);      // 20261031 ZJH 全部成功，连接交给成员
        m_bPrunePending = true;   // 20260927 ZJH 刚打开：先修剪一轮（上次关机前可能跨过了几天）
        {
            QMutexLocker locker(&m_statsMutex);  // 20261031 ZJH 统计锁，界面线程会读开库状态
            m_bOpen = true;                      // 20261031 ZJH 标记库已打开
        }
        QZ_LOGI("RecordStore", QStringLiteral("记录库已打开：%1").arg(fi.absoluteFilePath()));  // 20261031 ZJH 开库成功记一条日志
        return true;  // 20261031 ZJH 开库成功
    }

    // 20261031 ZJH 关库：先毁语句与句柄，再移除连接名
    void close() {
        // 20261031 ZJH 有连接才需要关
        if (m_pConn) {
            m_pConn->qInsert.reset();  // 20261031 ZJH 先销毁插行语句
            m_pConn->qImageState.reset();  // 20261031 ZJH 再销毁图状态语句
            m_pConn->db.close();           // 20261031 ZJH 关闭数据库
            m_pConn.reset();               // 20261031 ZJH 销毁连接结构
        }
        // 20261031 ZJH 连接名加过才需要移除
        if (m_bAdded) {
            QSqlDatabase::removeDatabase(m_strConn);   // 20260927 ZJH 句柄与语句都已销毁，这里不会报 still in use
            m_bAdded = false;  // 20261031 ZJH 连接名已移除
        }
        QMutexLocker locker(&m_statsMutex);            // 20261031 ZJH 统计锁，界面线程会读开库状态
        m_bOpen = false;       // 20261031 ZJH 标记库已关闭
    }

    // 20261031 ZJH 写一条操作：确保开库、按需开事务、按种类执行，攒够就提交
    bool writeOne(const RecordOp& op, QString* pErr) {
        if (!ensureOpen(pErr)) return false;  // 20261031 ZJH 库打不开：本条写不成
        // 20261031 ZJH 当前没有开着的事务
        if (!m_bInTx) {
            // 20261031 ZJH 开新事务失败
            if (!m_pConn->db.transaction()) {
                // 20261031 ZJH 报出开事务失败的原因
                *pErr = QCoreApplication::translate("quartz::app::RecordStore", "开事务失败：%1").arg(m_pConn->db.lastError().text());
                noteError(*pErr);  // 20261031 ZJH 记下错误
                return false;      // 20261031 ZJH 本条写不成
            }
            m_bInTx = true;        // 20261031 ZJH 事务已开
            m_nBatchRows = 0;      // 20261031 ZJH 新的一批从 0 行算
            m_txTimer.start();     // 20261031 ZJH 开始给本批事务计时
        }
        bool bOk = false;          // 20261031 ZJH 本条是否执行成功
        // 20261031 ZJH 按操作种类分派
        switch (op.kind) {
        case RecordOp::Kind::Insert:     bOk = execInsert(op.row, pErr); break;  // 20261031 ZJH 插一行运行记录
        case RecordOp::Kind::ImageState: bOk = execImageState(op.strImage, op.state, pErr); break;  // 20261031 ZJH 更新一张图的状态
        case RecordOp::Kind::Purge:      bOk = execPurge(op.lstImages, pErr); break;                // 20261031 ZJH 把一批被清盘的图标成已清理
        }
        // 20261031 ZJH 执行失败
        if (!bOk) {
            // 20260927 ZJH 语句失败多半是 IO 级错误（盘满 / 盘掉），SQLite 可能已自动回滚整个事务——保守起见整批回滚并如实计数
            rollbackBatch(*pErr);
            return false;  // 20261031 ZJH 本条写不成
        }
        ++m_nBatchRows;    // 20261031 ZJH 本批已执行行数加一
        // 20260927 ZJH 清盘回报一条可能是几千句 UPDATE，写完就提交，别让事务无限长
        if (op.kind == RecordOp::Kind::Purge || m_nBatchRows >= m_cfg.nBatchMax || m_txTimer.elapsed() >= m_cfg.nBatchMs) commit();
        return true;       // 20261031 ZJH 本条已执行（提交成败另计）
    }

    // 20261031 ZJH 插一行运行记录，并按日期判跨日挂修剪
    bool execInsert(const RunRow& r, QString* pErr) {
        const QString strDay = vision::dayString(r.nTsMs);  // 20261031 ZJH 按本地日期算 day 列（与图目录同口径）
        // 20261031 ZJH 和上一行不是同一天
        if (strDay != m_strLastDay) {
            // 20260927 ZJH 跨日：挂一次修剪（在空闲时分片做）
            if (!m_strLastDay.isEmpty()) m_bPrunePending = true;
            m_strLastDay = strDay;  // 20261031 ZJH 记下当前日期
        }
        QSqlQuery& q = *m_pConn->qInsert;  // 20261031 ZJH 复用预编译的插行语句
        q.bindValue(0, r.nTsMs);           // 20261031 ZJH ts_ms：墙钟毫秒
        q.bindValue(1, strDay);            // 20261031 ZJH day：本地日期串
        q.bindValue(2, r.strStation);      // 20261031 ZJH station：工位名
        q.bindValue(3, nullableText(r.strRecipe));  // 20261031 ZJH recipe：配方名，空写 NULL
        q.bindValue(4, static_cast<qint64>(r.nRunSeq));  // 20261031 ZJH run_seq：运行序号
        q.bindValue(5, static_cast<qint64>(r.nFrameId));  // 20261031 ZJH frame_id：帧号
        q.bindValue(6, static_cast<qint64>(r.nPartNo));   // 20261031 ZJH part_no：件号
        q.bindValue(7, r.bOk ? 1 : 0);                    // 20261031 ZJH ok：整体判定
        q.bindValue(8, r.bAborted ? 1 : 0);               // 20261031 ZJH aborted：是否中止
        q.bindValue(9, r.bHasFrame ? 1 : 0);              // 20261031 ZJH has_frame：有没有帧
        q.bindValue(10, nullableText(r.strOrigin));       // 20261031 ZJH origin：图像来源
        q.bindValue(11, nullableText(r.strTrigger));      // 20261031 ZJH trig：触发方式
        q.bindValue(12, r.nTotalUs);                      // 20261031 ZJH total_us：总耗时
        q.bindValue(13, nullableText(r.strImage));        // 20261031 ZJH image：图相对路径，没存写 NULL
        q.bindValue(14, static_cast<int>(r.imageState));  // 20261031 ZJH image_state：图状态的数值
        q.bindValue(15, nullableText(itemsJson(r.items)));   // 20261031 ZJH items：检查项 JSON
        q.bindValue(16, nullableText(failsJson(r.nodes)));   // 20261031 ZJH fails：没通过节点 JSON
        q.bindValue(17, nullableText(skipsJson(r.nodes)));   // 20260928 ZJH ④：不适用的节点（逐件留痕）；⑤b 起连「没有可测」一并记
        q.bindValue(18, nullableText(valsJson(r.mapVals)));  // 20261109 ZJH CPK 统计 P2：随件落盘的数（对位结果键 + 选中的工具字段）
        // 20261031 ZJH 执行插行
        if (!q.exec()) {
            // 20261031 ZJH 报出哪个工位、第几次运行插行失败
            *pErr = QCoreApplication::translate("quartz::app::RecordStore", "插行失败（%1 / 序号 %2）：%3").arg(r.strStation).arg(r.nRunSeq).arg(q.lastError().text());
            return false;  // 20261031 ZJH 插行失败
        }
        return true;       // 20261031 ZJH 插行成功
    }

    // 20261031 ZJH 回报一张图的状态：只改仍是「已交写」的那一行
    bool execImageState(const QString& strImage, ImageState state, QString* pErr) {
        QSqlQuery& q = *m_pConn->qImageState;  // 20261031 ZJH 复用预编译的图状态语句
        q.bindValue(0, static_cast<int>(state));  // 20261031 ZJH 新状态的数值
        q.bindValue(1, strImage);                 // 20261031 ZJH 按图的相对路径找行
        // 20261031 ZJH 执行更新
        if (!q.exec()) {
            // 20261031 ZJH 报出哪张图更新失败
            *pErr = QCoreApplication::translate("quartz::app::RecordStore", "更新图状态失败（%1）：%2").arg(strImage, q.lastError().text());
            return false;  // 20261031 ZJH 更新失败
        }
        return true;       // 20261031 ZJH 更新成功（没匹配到行也算成功）
    }

    // 20261031 ZJH 清盘回报：把这批图逐张标成已清理
    bool execPurge(const QStringList& lstImages, QString* pErr) {
        // 20261031 ZJH 逐张图更新
        for (const QString& strImage : lstImages) {
            if (!execImageState(strImage, ImageState::Purged, pErr)) return false;  // 20261031 ZJH 任一张失败整条失败，交给上层回滚
        }
        return true;  // 20261031 ZJH 全部更新完
    }

    // 20261031 ZJH 提交当前事务，提交失败就回滚并计丢失
    void commit() {
        if (!m_bInTx || !m_pConn) return;  // 20261031 ZJH 没有开着的事务或没有连接，无事可做
        // 20261031 ZJH 提交失败
        if (!m_pConn->db.commit()) {
            const QString strErr = m_pConn->db.lastError().text();  // 20261031 ZJH 先取出失败原因，回滚后就没了
            m_pConn->db.rollback();        // 20261031 ZJH 回滚这一批
            // 20261031 ZJH 本批行都没落库，计丢失
            noteLost(m_nBatchRows, QCoreApplication::translate("quartz::app::RecordStore", "提交失败：%1").arg(strErr));
        }
        m_bInTx = false;                   // 20261031 ZJH 事务结束
        m_nBatchRows = 0;                  // 20261031 ZJH 新的一批从 0 行算
    }

    // 20261031 ZJH 整批回滚，本批已执行的行计入丢失
    void rollbackBatch(const QString& strWhy) {
        if (m_bInTx && m_pConn) m_pConn->db.rollback();  // 20261031 ZJH 有事务且有连接才回滚
        // 20260927 ZJH 这一批里之前已执行的行随回滚一起没了——算「提交丢失」，与写函数自己的失败（当前这条）分开计
        noteLost(m_nBatchRows, strWhy);
        m_bInTx = false;  // 20261031 ZJH 事务结束
        m_nBatchRows = 0;  // 20261031 ZJH 新的一批从 0 行算
    }

    // 20260927 ZJH 按保留天数分片删（只在空闲、且不在排空时）。DELETE … LIMIT 在自带 SQLite 里没编进去，
    // 用 rowid IN (子查询 LIMIT) 的写法（评审 v2 R24）；一片删满说明还有，留着下次空闲接着删
    void pruneSlice() {
        if (!m_bPrunePending || !m_pConn || m_bInTx) return;  // 20261031 ZJH 没挂修剪、没连接或事务开着时都不修剪
        const int nDays = m_nRecordDays.load();               // 20261031 ZJH 当前保留天数（界面线程可改）
        if (nDays <= 0) { m_bPrunePending = false; return; }  // 20261031 ZJH 0 天表示不删，撤掉修剪标志
        const QDate dToday = m_cfg.fnToday ? m_cfg.fnToday() : QDate::currentDate();  // 20261031 ZJH 取「今天」，有注入就用注入的
        if (!dToday.isValid()) return;   // 20260927 ZJH 清盘线程识破了时钟前跳：暂停修剪，挂着等恢复
        // 20260927 ZJH 「留 N 天」= 今天与之前的 N-1 天（与清盘的口径一致）：早于 today-(N-1) 的删
        const QString strCutoff = dToday.addDays(-(nDays - 1)).toString(QStringLiteral("yyyy-MM-dd"));
        QSqlQuery q(m_pConn->db);        // 20261031 ZJH 修剪用的临时查询
        // 20261031 ZJH 每次只删一片过期行
        q.prepare(QStringLiteral("DELETE FROM runs WHERE rowid IN (SELECT rowid FROM runs WHERE day < ? LIMIT ?)"));
        q.bindValue(0, strCutoff);       // 20261031 ZJH 截止日期，早于它的删
        q.bindValue(1, m_cfg.nPruneChunk);  // 20261031 ZJH 一片最多删几行
        // 20261031 ZJH 执行删除
        if (!q.exec()) {
            // 20261031 ZJH 记下失败原因
            noteError(QCoreApplication::translate("quartz::app::RecordStore", "修剪过期行失败：%1").arg(q.lastError().text()));
            m_bPrunePending = false;   // 20260927 ZJH 别每次空闲都撞同一个错；下次跨日或重开库再试
            return;                    // 20261031 ZJH 这次不删了
        }
        const int nDeleted = q.numRowsAffected();  // 20261031 ZJH 这一片实际删了几行
        // 20261031 ZJH 删了才更新统计
        if (nDeleted > 0) {
            QMutexLocker locker(&m_statsMutex);    // 20261031 ZJH 统计锁，界面线程会读
            m_nPruned += static_cast<quint64>(nDeleted);  // 20261031 ZJH 累加已修剪行数
        }
        // 20261031 ZJH 没删满一片：说明过期行删完了
        if (nDeleted < m_cfg.nPruneChunk) {
            m_bPrunePending = false;                      // 20261031 ZJH 撤掉修剪标志
            // 20260927 ZJH 删完了：把空出来的页还给文件系统（增量回收模式下才有效；老库是 0 模式时这句什么也不做）
            QSqlQuery qv(m_pConn->db);
            qv.exec(QStringLiteral("PRAGMA incremental_vacuum"));  // 20261031 ZJH 回收空页，只有增量回收模式的库文件才会缩小
            // 20261031 ZJH 这一轮确实删过行才记日志
            if (nDeleted > 0 || m_nPrunedThisRound > 0) {
                // 20261031 ZJH 日志记下保留天数、截止日期与本轮共删几行
                QZ_LOGI("RecordStore", QStringLiteral("按保留 %1 天修剪到 %2 之前，本轮删 %3 行").arg(nDays).arg(strCutoff)
                                           .arg(m_nPrunedThisRound + nDeleted));
            }
            m_nPrunedThisRound = 0;  // 20261031 ZJH 本轮计数清零
        } else {                     // 20261031 ZJH 删满了一片：说明还有过期行
            m_nPrunedThisRound += nDeleted;  // 20261031 ZJH 删满了：累加本轮计数，下次空闲接着删
        }
    }

    // 20261031 ZJH 记下一次错误：写日志并存为最近错误
    void noteError(const QString& strErr) {
        QZ_LOGW("RecordStore", QStringLiteral("记录库出错：%1").arg(strErr));   // 20260930 ZJH P6f：日志句子留中文，报错原因随界面语言（裁定 P6-j）
        QMutexLocker locker(&m_statsMutex);  // 20261031 ZJH 统计锁，界面线程会读
        m_strLastError = strErr;             // 20261031 ZJH 存为最近一次错误
    }

    // 20261031 ZJH 记一批行没落库：写错误日志并累加丢失数
    void noteLost(int nRows, const QString& strWhy) {
        if (nRows > 0) QZ_LOGE("RecordStore", QStringLiteral("%1 行没落库（%2）").arg(nRows).arg(strWhy));  // 20261031 ZJH 确有行丢失才写错误日志
        QMutexLocker locker(&m_statsMutex);  // 20261031 ZJH 统计锁，界面线程会读
        m_nCommitLost += static_cast<quint64>(nRows > 0 ? nRows : 0);  // 20261031 ZJH 累加丢失行数，负数按 0 算
        m_strLastError = strWhy;             // 20261031 ZJH 存为最近一次错误
    }

    // 20261031 ZJH 开库失败计数加一
    void bumpOpenFailures() {
        QMutexLocker locker(&m_statsMutex);  // 20261031 ZJH 统计锁，界面线程会读
        ++m_nOpenFailures;                   // 20261031 ZJH 累计开库失败次数
    }

    // 20261031 ZJH 取最近一次错误原因（加锁读）
    QString lastError() const {
        QMutexLocker locker(&m_statsMutex);  // 20261031 ZJH 统计锁
        return m_strLastError;               // 20261031 ZJH 返回最近一次错误
    }

    // 20261031 ZJH 拼一份统计快照：队列统计、落库计数、库文件大小
    Stats stats() const {
        Stats st;  // 20261031 ZJH 统计快照
        st.sink = m_sink.stats();  // 20261031 ZJH 写库队列自己的统计
        {
            QMutexLocker locker(&m_statsMutex);  // 20261031 ZJH 统计锁，一次拷完各计数
            st.nCommitLost = m_nCommitLost;      // 20261031 ZJH 提交丢失的行数
            st.nOpenFailures = m_nOpenFailures;  // 20261031 ZJH 开库失败次数
            st.nPruned = m_nPruned;              // 20261031 ZJH 已修剪行数
            st.bOpen = m_bOpen;                  // 20261031 ZJH 库是否开着
            st.strLastError = m_strLastError;    // 20261031 ZJH 最近一次错误
        }
        // 20260927 ZJH 库大小 = 主文件 + WAL（WAL 在检查点之前可能比主文件还大，只看主文件会低估）
        st.nDbBytes = QFileInfo(m_cfg.strDbPath).size() + QFileInfo(m_cfg.strDbPath + QStringLiteral("-wal")).size();
        return st;  // 20261031 ZJH 交回统计快照
    }

    Config                  m_cfg;  // 20261031 ZJH 落库配置的副本
    QString                 m_strConn;  // 20261031 ZJH 本对象独有的 SQLite 连接名
    std::atomic<int>        m_nRecordDays;  // 20261031 ZJH 保留天数，任意线程可改、写库线程读，故用原子量
    // 20260927 ZJH 只在写库线程上碰
    std::unique_ptr<Conn>   m_pConn;
    bool                    m_bAdded = false;  // 20261031 ZJH 连接名是否已加过（关库时要移除）
    bool                    m_bInTx = false;   // 20261031 ZJH 当前是否有开着的事务
    int                     m_nBatchRows = 0;  // 20261031 ZJH 本批事务已执行的行数
    QElapsedTimer           m_txTimer;         // 20261031 ZJH 本批事务开了多久
    QString                 m_strLastDay;      // 20261031 ZJH 上一行的日期，用来判跨日
    bool                    m_bPrunePending = false;  // 20261031 ZJH 是否挂着一轮修剪
    int                     m_nPrunedThisRound = 0;   // 20261031 ZJH 本轮修剪已删的行数（跨多片累计）
    qint64                  m_nLastOpenAttemptMs = 0;  // 20261031 ZJH 上次尝试开库的时刻，0 = 还没试过
    // 20260927 ZJH 统计：写库线程写、界面线程读
    mutable QMutex          m_statsMutex;
    quint64                 m_nCommitLost = 0;         // 20261031 ZJH 提交丢失的行数
    quint64                 m_nOpenFailures = 0;       // 20261031 ZJH 开库失败次数
    quint64                 m_nPruned = 0;             // 20261031 ZJH 已修剪行数
    bool                    m_bOpen = false;           // 20261031 ZJH 库是否开着
    QString                 m_strLastError;            // 20261031 ZJH 最近一次错误原因
    // 20260927 ZJH **排在最后**：成员按声明逆序析构，它最先死——它的析构会 join 写库线程，而线程上的钩子要用上面所有成员
    foundation::AsyncSink<RecordOp> m_sink;
};

RecordStore::RecordStore(const Config& cfg) : m_pImpl(std::make_unique<Impl>(cfg)) {}  // 20261031 ZJH 建实现对象，此时还不开库
RecordStore::~RecordStore() = default;  // 20261031 ZJH 析构实现对象，它会先停写库线程

bool RecordStore::start() { return m_pImpl->m_sink.start(); }  // 20261031 ZJH 起写库线程，返回是否启动成功
void RecordStore::stop() { m_pImpl->m_sink.stop(); }           // 20261031 ZJH 停写库线程：排空、提交、关库

// 20261031 ZJH 交一条操作给写库线程，任意线程可调，绝不阻塞
bool RecordStore::submit(RecordOp op) {
    // 20260927 ZJH 评审 v2（R12）：回报走预留格——插行被拒只是这一行没落库，回报被拒则让库里一张图的结局永远写错
    if (op.kind == RecordOp::Kind::Insert) return m_pImpl->m_sink.submit(std::move(op));
    return m_pImpl->m_sink.submitReserved(std::move(op));  // 20261031 ZJH 回报走预留格，返回是否收下
}

RecordStore::Stats RecordStore::stats() const { return m_pImpl->stats(); }  // 20261031 ZJH 转给实现取统计快照

void RecordStore::setRecordDays(int nDays) { m_pImpl->m_nRecordDays.store(nDays < 0 ? 0 : nDays); }  // 20261031 ZJH 改保留天数，负数按 0（不删）处理

}
