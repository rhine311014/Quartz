#include "Logger.h"
#include "CrashGuard.h"
#include "Paths.h"
#include <QDateTime>
#include <QDir>
#include <QFileInfo>             // 20261021 ZJH HC13-P5：已有 base.log 是哪一天的
#include <QRegularExpression>    // 20261021 ZJH HC13-P5：认归档文件名
#include <QThread>
#include <QVector>
#include <algorithm>
#include <chrono>

namespace quartz::foundation {

// 20261031 ZJH 级别的定宽名字，写进每行日志的级别列
const char* logLevelName(LogLevel level) {
    static const char* const s_arrNames[] = { "TRACE", "DEBUG", "INFO ", "WARN ", "ERROR", "FATAL" };  // 20261031 ZJH 按级别数值排的六个名字，各 5 个字符
    const int n = static_cast<int>(level);  // 20261031 ZJH 级别的数值，用作下标
    return (n >= 0 && n < 6) ? s_arrNames[n] : "?????";  // 20261031 ZJH 越界的值返回问号
}

// 20261031 ZJH 把一条日志排成一行文本：时间、级别、模块、线程、正文
QString formatLogLine(const LogEntry& e) {
    // 20260902 ZJH 固定列宽：时间 23 字符、级别 5 字符，肉眼扫日志时列是对齐的
    return QDateTime::fromMSecsSinceEpoch(e.nTsMs).toString(QStringLiteral("yyyy-MM-dd HH:mm:ss.zzz"))
         + QStringLiteral(" [") + QLatin1String(logLevelName(e.level)) + QStringLiteral("] [")
         + e.strModule + QStringLiteral("] [") + e.strThread + QStringLiteral("] ") + e.strText;
}

// ---------- RingSink ----------
RingSink::RingSink(int nCapacity) : m_nCapacity(nCapacity < 1 ? 1 : nCapacity) {}

// 20261031 ZJH 追加一行，超出容量就丢最老的
void RingSink::write(const LogEntry&, const QString& strLine) {
    QMutexLocker locker(&m_mutex);  // 20261031 ZJH 与快照互斥
    m_deque.push_back(strLine);     // 20261031 ZJH 追加到队尾
    while (static_cast<int>(m_deque.size()) > m_nCapacity) m_deque.pop_front();  // 20261031 ZJH 超出容量就从队头丢最老的
}

// 20261031 ZJH 全部保留行的拷贝
QStringList RingSink::snapshot() const {
    QMutexLocker locker(&m_mutex);  // 20261031 ZJH 持锁拷
    QStringList lst;                // 20261031 ZJH 快照结果
    lst.reserve(static_cast<qsizetype>(m_deque.size()));  // 20261031 ZJH 一次留够容量
    for (const QString& s : m_deque) lst.append(s);       // 20261031 ZJH 逐行拷出
    return lst;                     // 20261031 ZJH 返回快照
}

// 20261031 ZJH 限时拿锁做快照，崩溃现场用，拿不到返回假
bool RingSink::trySnapshot(QStringList& out, int nTimeoutMs) const {
    // 20260902 ZJH 崩溃线程可能正是在 write() 里持锁时崩的，普通 lock 会自锁；限时拿不到就放弃这段信息
    if (!m_mutex.tryLock(nTimeoutMs)) return false;
    out.clear();  // 20261031 ZJH 清掉调用方的旧内容
    out.reserve(static_cast<qsizetype>(m_deque.size()));  // 20261031 ZJH 一次留够容量
    for (const QString& s : m_deque) out.append(s);       // 20261031 ZJH 逐行拷出
    m_mutex.unlock();  // 20261031 ZJH 手动拿的锁手动放
    return true;       // 20261031 ZJH 拿到了
}

// ---------- RotatingFileSink ----------
RotatingFileSink::RotatingFileSink(const QString& strDir, const QString& strBaseName, qint64 nMaxBytes, int nMaxFiles, int nRetainDays, int nMaxArchives)
    : m_strDir(strDir), m_strBaseName(strBaseName)
    , m_nMaxBytes(nMaxBytes < 1 ? 1 : nMaxBytes)
    , m_nMaxFiles(nMaxFiles < 2 ? 2 : nMaxFiles)   // 20260902 ZJH 至少当前 + 一个归档，否则「滚动」没意义
    , m_nRetainDays(nRetainDays < 0 ? 0 : nRetainDays)
    , m_nMaxArchives(nMaxArchives < 1 ? 1 : nMaxArchives) {
    openCurrent();  // 20261031 ZJH 构造时就打开当前文件（追加）
    // 20261021 ZJH HC13-P5：起来先按今天删一遍过期归档（停机好几天再开的现场，不等到下一次跨天）
    if (m_nRetainDays > 0) pruneArchives(QDate::currentDate());
}

// 20261031 ZJH 按这一行的时刻判跨天：跨到后一天先归档，时钟往回拨不滚
void RotatingFileSink::noteDayOf(qint64 nTsMs) {
    // 20261021 ZJH 最常见的路径：还在当前这一天里（两次整数比较，不必每行把时刻转成本地日期）
    if (m_dateCurrent.isValid() && nTsMs >= m_nDayStartMs && nTsMs < m_nDayEndMs) return;
    const QDate dateLine = QDateTime::fromMSecsSinceEpoch(nTsMs).date();   // 20261021 ZJH 这一行的本地日期
    // 20261031 ZJH 这一行的日期比当前文件那一天还早（时钟往回拨了）
    if (m_dateCurrent.isValid() && dateLine < m_dateCurrent) {
        // 20261021 ZJH 评审 A-N6：往回跳了不止一天——多半是前面跳到了未来又被校正回来：认这一天（不滚，免得停在未来的日期上、之后再也不按天滚）
        if (dateLine.daysTo(m_dateCurrent) > 1) {
            m_dateCurrent = dateLine;  // 20261031 ZJH 认这一天为当前文件的日期
            m_nDayStartMs = QDateTime(dateLine, QTime(0, 0)).toMSecsSinceEpoch();  // 20261031 ZJH 这一天本地零点
            m_nDayEndMs = QDateTime(dateLine.addDays(1), QTime(0, 0)).toMSecsSinceEpoch();  // 20261031 ZJH 次日零点
            return;                    // 20261031 ZJH 不滚，直接返回
        }
        // 20261021 ZJH 往回拨一点（对时）：不滚，把判断边界放宽到这一刻（之后同样的时刻不必每行重算）
        m_nDayStartMs = std::min(m_nDayStartMs, nTsMs);
        return;  // 20261031 ZJH 不滚
    }
    if (m_dateCurrent.isValid() && dateLine > m_dateCurrent) rollDay();   // 20261021 ZJH 跨到了后一天：先把当前这一天的文件归档
    m_dateCurrent = dateLine;                                                // 20261021 ZJH 当前文件从此算这一天的
    m_nDayStartMs = QDateTime(dateLine, QTime(0, 0)).toMSecsSinceEpoch();            // 20261021 ZJH 这一天本地零点
    m_nDayEndMs = QDateTime(dateLine.addDays(1), QTime(0, 0)).toMSecsSinceEpoch();   // 20261021 ZJH 次日零点
}

// 20261031 ZJH 按天归档：当前这一天的文件整批改成带日期的名字，再开新的当前文件
void RotatingFileSink::rollDay() {
    m_file.close();   // 20261021 ZJH 先关（Windows 上开着的文件改不了名）
    const QString strDayTag = m_dateCurrent.toString(QStringLiteral("yyyy-MM-dd"));   // 20261021 ZJH 归档名里的日期（当前文件那一天）
    QString strPrefix = m_strDir + QStringLiteral("/") + m_strBaseName + QStringLiteral(".") + strDayTag;   // 20261021 ZJH 归档名前缀
    // 20261021 ZJH 归档名撞了（同一天已经归档过：进程停在跨天之前、又在当天重开过）——从「-2」起加序号（最多试到 kMaxSameDayTags）
    for (int k = 2; QFile::exists(strPrefix + QStringLiteral(".log")) && k < kMaxSameDayTags; ++k) {
        // 20261031 ZJH 加上序号再试
        strPrefix = m_strDir + QStringLiteral("/") + m_strBaseName + QStringLiteral(".") + strDayTag + QStringLiteral("-") + QString::number(k);
    }
    // 20261021 ZJH 当天按大小滚出来的 base.i.log 一起归档（base.<日期>.i.log：号越大越旧，同原来的口径）
    for (int i = m_nMaxFiles - 1; i >= 1; --i) {
        // 20261021 ZJH 改名失败（被占用）就留着：下一轮大小滚动照常盖它
        if (QFile::exists(pathOf(i))) (void)QFile::rename(pathOf(i), strPrefix + QStringLiteral(".") + QString::number(i) + QStringLiteral(".log"));
    }
    // 20261021 ZJH 当前文件改名失败（别的进程占着）：只报一次，接着往原文件里追加（不截断：那会丢当天的日志），明天再试
    if (QFile::exists(pathOf(0)) && !QFile::rename(pathOf(0), strPrefix + QStringLiteral(".log"))) {
        qWarning("RotatingFileSink: daily archive failed, keep appending %s", qUtf8Printable(pathOf(0)));   // 20261021 ZJH 写线程上不能用 QZ_LOG（自激）
    }
    pruneArchives(QDate::currentDate());   // 20261021 ZJH 顺手删过期的
    (void)openCurrent();                   // 20261021 ZJH 新的 base.log
}

// 20261031 ZJH 删过期归档：超过保留天数的先删，再按总数上限从最旧删起
void RotatingFileSink::pruneArchives(const QDate& dateToday) {
    // 20261021 ZJH 认得的归档：<base>.<yyyy-MM-dd>[-k][.i].log（大小滚动的 base.i.log 不在这里管：它们归 rotate 管）
    const QRegularExpression reArchive(QStringLiteral("^%1\\.(\\d{4}-\\d{2}-\\d{2})(?:-(\\d+))?(?:\\.(\\d+))?\\.log$").arg(QRegularExpression::escape(m_strBaseName)));
    // 20261021 ZJH 一份归档
    struct Archive {
        QDate   dateDay;      // 20261021 ZJH 归档的日期
        int     nTag = 1;     // 20261021 ZJH 同一天第几次归档（没有 -k 的是第 1 次）
        int     nIndex = 0;   // 20261021 ZJH 当天大小滚动的号（0 = 那一次归档时的当前文件：同一次里最新）
        QString strName;      // 20261021 ZJH 文件名
    };
    QVector<Archive> vecArchives;   // 20261021 ZJH 扫到的归档
    QDate dateNewest;               // 20261021 ZJH 最新一份归档的日期
    const QDir dir(m_strDir);       // 20261031 ZJH 日志目录
    // 20261031 ZJH 扫目录里基名开头、以 log 结尾的文件，按名字排序
    for (const QString& strName : dir.entryList({m_strBaseName + QStringLiteral(".*.log")}, QDir::Files, QDir::Name)) {
        const QRegularExpressionMatch match = reArchive.match(strName);   // 20261021 ZJH 按归档名的样子认
        if (!match.hasMatch()) continue;   // 20261021 ZJH 不是归档（base.log、base.3.log）
        Archive one;   // 20261021 ZJH 这一份
        one.dateDay = QDate::fromString(match.captured(1), QStringLiteral("yyyy-MM-dd"));  // 20261031 ZJH 取文件名里的日期
        if (!one.dateDay.isValid()) continue;   // 20261021 ZJH 日期写坏的：不碰
        one.nTag = match.captured(2).isEmpty() ? 1 : match.captured(2).toInt();      // 20261021 ZJH 第几次归档
        one.nIndex = match.captured(3).isEmpty() ? 0 : match.captured(3).toInt();    // 20261021 ZJH 当天大小滚动的号
        one.strName = strName;                  // 20261031 ZJH 记下文件名，删的时候用
        if (!dateNewest.isValid() || one.dateDay > dateNewest) dateNewest = one.dateDay;   // 20261021 ZJH 记最新的日期
        vecArchives.push_back(one);             // 20261031 ZJH 收进扫到的归档
    }
    // 20261021 ZJH 评审 A-N6：按天删——但今天比最新一份归档还晚出保留天数以上（时钟往前跳了、或停机很久）就这一次先不按天删：
    // 不然一次跳到一个多月后，全部归档一口气删光；等跨天生成了新归档，下一次再按天删
    const bool bDayPruneOk = dateNewest.isValid() && dateNewest.daysTo(dateToday) <= m_nRetainDays;
    QVector<Archive> vecKept;   // 20261021 ZJH 按天删之后留下的
    // 20261031 ZJH 按天删，留下的进 vecKept
    for (const Archive& one : vecArchives) {
        // 20261021 ZJH 超过保留天数的删掉
        if (bDayPruneOk && one.dateDay.daysTo(dateToday) > m_nRetainDays) { (void)QFile::remove(dir.filePath(one.strName)); continue; }
        vecKept.push_back(one);  // 20261031 ZJH 没过期：留下
    }
    // 20261021 ZJH 总数上限：从最旧删起——日期早的先；同一天里第几次归档早的先；同一次里号大的先（号越大越旧），号 0（当时的当前文件）最后
    std::stable_sort(vecKept.begin(), vecKept.end(), [](const Archive& a, const Archive& b) {
        if (a.dateDay != b.dateDay) return a.dateDay < b.dateDay;   // 20261021 ZJH 日期
        if (a.nTag != b.nTag) return a.nTag < b.nTag;               // 20261021 ZJH 第几次归档
        const int nOrderA = a.nIndex == 0 ? -1 : a.nIndex;          // 20261021 ZJH 号 0 当最新
        const int nOrderB = b.nIndex == 0 ? -1 : b.nIndex;          // 20261031 ZJH 号 0 当最新（与上一行同口径）
        return nOrderA > nOrderB;                                   // 20261021 ZJH 号大的旧
    });
    for (qsizetype i = 0; vecKept.size() - i > m_nMaxArchives; ++i) (void)QFile::remove(dir.filePath(vecKept[i].strName));   // 20261021 ZJH 超出的部分
}

// 20261031 ZJH 析构：冲刷并关文件
RotatingFileSink::~RotatingFileSink() {
    if (m_file.isOpen()) { m_file.flush(); m_file.close(); }  // 20261031 ZJH 开着才冲刷、关闭
}

// 20261031 ZJH 第 nIndex 号文件的路径：0 是 base.log，i 是 base.i.log
QString RotatingFileSink::pathOf(int nIndex) const {
    // 20261031 ZJH 号 0 是当前文件，其余带号
    return nIndex == 0 ? m_strDir + QStringLiteral("/") + m_strBaseName + QStringLiteral(".log")
                       : m_strDir + QStringLiteral("/") + m_strBaseName + QStringLiteral(".") + QString::number(nIndex) + QStringLiteral(".log");
}

// 20261031 ZJH 打开当前文件（追加），失败计一次，返回是否打开成功
bool RotatingFileSink::openCurrent() {
    QDir().mkpath(m_strDir);  // 20261031 ZJH 目录没了就先建
    m_file.setFileName(pathOf(0));  // 20261031 ZJH 当前文件 base.log
    // 20261021 ZJH HC13-P5：第一次打开时认一下已有的 base.log 是哪一天的（按它的修改时刻）——昨天停机、今天开机的现场，第一行就把它归档
    if (m_nRetainDays > 0 && !m_dateCurrent.isValid()) {
        const QFileInfo fi(pathOf(0));                  // 20261031 ZJH 已有 base.log 的文件信息
        // 20261031 ZJH 文件在且不空：按修改时刻认它是哪一天的
        if (fi.exists() && fi.size() > 0) {
            m_dateCurrent = fi.lastModified().date();   // 20261021 ZJH 文件里最后一行的那一天
            m_nDayStartMs = QDateTime(m_dateCurrent, QTime(0, 0)).toMSecsSinceEpoch();  // 20261031 ZJH 那一天本地零点
            m_nDayEndMs = QDateTime(m_dateCurrent.addDays(1), QTime(0, 0)).toMSecsSinceEpoch();  // 20261031 ZJH 次日零点
        }
    }
    // 20260902 ZJH Text 模式：Windows 下 \n 落盘成 \r\n，记事本直接能看
    const bool bOk = m_file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text);
    // 20260902 ZJH 打不开只能丢行，但不能连丢了多少都不知道：计数给上层查（磁盘满、目录被删都长这样）
    if (!bOk) m_nOpenFailures.fetch_add(1, std::memory_order_relaxed);
    return bOk;  // 20261031 ZJH 打开成功没有
}

// 20261031 ZJH 写一行：先判跨天，再写，写满就按大小滚
void RotatingFileSink::write(const LogEntry& e, const QString& strLine) {
    if (m_nRetainDays > 0) noteDayOf(e.nTsMs);          // 20261021 ZJH HC13-P5：跨天先归档昨天的
    if (!m_file.isOpen() && !openCurrent()) return;    // 20260902 ZJH 打不开就丢这一行：日志不能反过来拖垮主流程
    m_file.write(strLine.toUtf8());                    // 20261031 ZJH 按 UTF-8 写正文
    m_file.write("\n", 1);  // 20261031 ZJH 补一个换行（Text 模式落盘成回车换行）
    if (m_file.size() < m_nMaxBytes) return;           // 20260902 ZJH 没写满，最常见的路径，先走掉
    // 20260902 ZJH 滚动坏掉时退避：每 100 次超限写才重试一次。上限因此松成「maxBytes + 100 行」，仍然是有界的，
    // 比每行都做一次完整滚动（写线程被 I/O 打死）好得多
    if (m_bRotateBroken && ++m_nWritesSinceBroken < 100) return;
    rotate();  // 20261031 ZJH 写满了：按大小滚
}

void RotatingFileSink::flush() { if (m_file.isOpen()) m_file.flush(); }  // 20261031 ZJH 开着才冲刷

QString RotatingFileSink::currentPath() const { return pathOf(0); }      // 20261031 ZJH 当前文件路径

// 20261031 ZJH 按大小滚：最老的删掉、其余后移一号、当前文件变成 1 号，再开新文件
void RotatingFileSink::rotate() {
    // 20260902 ZJH 最老的删掉，其余整体后移一号，当前文件变成 .1，再开一个新的当前文件
    m_file.close();
    (void)QFile::remove(pathOf(m_nMaxFiles - 1));   // 20260902 ZJH 删不掉最多多留一个归档，不影响下面那步，不值得为它退化
    // 20261031 ZJH 从倒数第二号往前，逐个后移一号
    for (int i = m_nMaxFiles - 2; i >= 1; --i) {
        // 20260902 ZJH 中间号搬不动同样不致命（那一号会被下一轮覆盖或留成重号旧档），继续往下走
        if (QFile::exists(pathOf(i))) (void)QFile::rename(pathOf(i), pathOf(i + 1));
    }
    // 20260902 ZJH 这一步才是「日志占盘有上限」的命门（终审 I6）：Windows 上别的进程（编辑器、杀毒、日志查看器）
    // 占着 .1 时 rename 会失败，当前文件还是那个已经超限的文件，再 Append 重开就等于每写一行都要滚一次——
    // 磁盘无上限增长，写线程被 I/O 打死。失败就退化成截断当前文件：宁可丢掉这一段旧日志，也要保住上限
    if (!QFile::rename(pathOf(0), pathOf(1))) {
        // 20260902 ZJH 只报一次：这里跑在写线程上，绝不能用 QZ_LOG（会再进日志队列自激），只能走 Qt 自己的告警通道
        if (!m_bRotateBroken) qWarning("RotatingFileSink: rotate failed, truncating %s", qUtf8Printable(pathOf(0)));
        m_bRotateBroken = true;  // 20261031 ZJH 标记滚动坏了，开始退避
        m_nWritesSinceBroken = 0;  // 20261031 ZJH 退避计数从头算
        m_file.setFileName(pathOf(0));  // 20261031 ZJH 仍用 base.log
        // 20260902 ZJH Truncate 而不是 Append：Append 会接着写那个已经超限的文件，上限就彻底没了
        if (!m_file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) m_nOpenFailures.fetch_add(1, std::memory_order_relaxed);
        return;                // 20261031 ZJH 截断后接着写
    }
    m_bRotateBroken = false;   // 20260902 ZJH 这轮滚成了：占着文件的进程已经放手，退避解除
    m_nWritesSinceBroken = 0;  // 20261031 ZJH 退避计数清零
    (void)openCurrent();       // 20261031 ZJH 开新的当前文件
}

// ---------- AuditFileSink ----------
AuditFileSink::AuditFileSink(const QString& strDir) {
    QDir().mkpath(strDir);  // 20261031 ZJH 目录没了就先建
    m_file.setFileName(strDir + QStringLiteral("/audit.log"));  // 20261031 ZJH 审计文件固定叫 audit.log
    // 20260902 ZJH 审计文件打不开就无法落审计条目，但不能因日志问题导致业务崩溃，故忽略打开失败
    // 20260929 ZJH ③ 修复（TRIAL-PA-2）：照旧不拦业务，但记下「不健康」——原来 (void) 掉之后每条审计静默丢弃，没有任何地方看得出来
    (void)reopen();
}

// 20261031 ZJH 以追加方式打开审计文件，结果记进健康标志
bool AuditFileSink::reopen() {
    const bool bOk = m_file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text);  // 20261031 ZJH 追加写、Text 模式
    m_bHealthy.store(bOk, std::memory_order_relaxed);  // 20261031 ZJH 记下健康与否
    return bOk;  // 20261031 ZJH 打开成功没有
}

// 20261031 ZJH 析构：冲刷并关文件
AuditFileSink::~AuditFileSink() {
    if (m_file.isOpen()) { m_file.flush(); m_file.close(); }  // 20261031 ZJH 开着才冲刷、关闭
}

// 20261031 ZJH 只写审计条目，写完立刻冲到系统
void AuditFileSink::write(const LogEntry& e, const QString& strLine) {
    if (!e.bAudit) return;  // 20261031 ZJH 普通日志不进审计文件
    // 20260929 ZJH ③ 修复（TRIAL-PA-2）：没开着就当场重开（照 RotatingFileSink：目录被删 / 文件被占过后恢复了就自己接上）；
    // 还是打不开就丢这一条并计数（写线程里绝不能记日志：会自激）
    if (!m_file.isOpen() && !reopen()) {
        m_nLost.fetch_add(1, std::memory_order_relaxed);  // 20261031 ZJH 丢一条，计数
        return;  // 20261031 ZJH 这一条丢了
    }
    m_file.write(strLine.toUtf8());                       // 20261031 ZJH 按 UTF-8 写正文
    m_file.write("\n", 1);  // 20261031 ZJH 补一个换行
    // 20260929 ZJH ③ 修复（TRIAL-PA-2）：每条都冲到系统——审计条目少而要紧（进程崩了，缓冲里的审计就没了）；
    // 冲不下去（磁盘满、句柄失效）算这一条丢了、标不健康，关掉让下一条重开
    if (!m_file.flush()) {
        m_nLost.fetch_add(1, std::memory_order_relaxed);  // 20261031 ZJH 这一条算丢了
        m_bHealthy.store(false, std::memory_order_relaxed);  // 20261031 ZJH 标不健康
        m_file.close();  // 20261031 ZJH 关掉，下一条重开
    }
}

// 20261031 ZJH 冲刷：文件没开着就借机重开，冲不下去标不健康
void AuditFileSink::flush() {
    // 20260929 ZJH ③ 修复（TRIAL-PA-2）：没开着就借这次冲刷重开一次（Logger::flush 在写线程上调到这里）——原因排除之后不必等下一条审计
    // 才恢复；试跑真发打开前就靠这一下现核审计落得了盘
    if (!m_file.isOpen()) {
        (void)reopen();  // 20261031 ZJH 重开，结果记进健康标志
        return;          // 20261031 ZJH 刚打开，没有可冲的
    }
    // 20261031 ZJH 冲不下去（磁盘满、句柄失效）
    if (!m_file.flush()) {
        m_bHealthy.store(false, std::memory_order_relaxed);  // 20261031 ZJH 标不健康
        m_file.close();  // 20261031 ZJH 关掉，下次重开
    }
}

// ---------- Logger ----------
Logger& Logger::instance() {
    // 20260902 ZJH 故意泄漏、永不析构（终审 I4）：函数内静态的析构顺序由「谁先第一次调用」决定，
    // 看门狗巡检线程里的 QZ_LOGW 完全可能是 Logger 的第一次构造，于是 Logger 反而先于 Watchdog 析构；
    // 崩溃处理器又最可能在静态析构期触发，那时再读日志环形缓冲就是读已析构对象。
    // 不析构就没有这些顺序问题，代价是进程退出时不还这块内存（OS 会收）；要落盘请显式调 shutdownFoundation()
    static Logger* s_pLogger = new Logger;
    return *s_pLogger;  // 20261031 ZJH 返回那份永不析构的实例
}

// 20261031 ZJH 建日志队列：8192 条，满了丢最旧，不按帧龄清
Logger::Logger()
    : m_pQueue(std::make_shared<BoundedQueue<LogEntry>>(8192, DropPolicy::DropOldest, 0, BoundedQueue<LogEntry>::AgeFn{})) {}

Logger::~Logger() { stop(); }  // 20261031 ZJH 析构先停（单例故意泄漏，实际不会走到）

// 20261031 ZJH 当前线程名：优先用线程对象名，没起名的用十六进制 id
QString Logger::currentThreadName() {
    QThread* pThread = QThread::currentThread();  // 20261031 ZJH 当前线程对象
    const QString strName = pThread ? pThread->objectName() : QString();  // 20261031 ZJH 线程对象名
    if (!strName.isEmpty()) return strName;       // 20261031 ZJH 起了名就用名字
    // 20260902 ZJH 没起名的线程用十六进制 id：至少能把同一线程的日志串起来
    return QStringLiteral("0x") + QString::number(reinterpret_cast<quintptr>(QThread::currentThreadId()), 16);
}

// 20261031 ZJH 持锁取一份队列的引用，调用方在锁外用
std::shared_ptr<BoundedQueue<LogEntry>> Logger::queue() const {
    QMutexLocker locker(&m_mutex);  // 20261031 ZJH 与换队列互斥
    return m_pQueue;                // 20261031 ZJH 返回共享引用，换队列后旧队列活到用完
}

// 20261031 ZJH 起写线程：建三个 sink、重开队列，已在跑返回假并写 pErr
bool Logger::start(const LoggerConfig& cfg, QString* pErr) {
    QMutexLocker life(&m_lifeMutex);   // 20260902 ZJH 并发 start 时无锁的「先查再改」两边都能过检查，第二次给还在跑的 std::thread 赋值会直接 terminate
    // 20261031 ZJH 已在跑：不重复起
    if (m_bRunning.load()) {
        if (pErr) *pErr = QStringLiteral("Logger already running");  // 20261031 ZJH 写原因
        return false;                  // 20261031 ZJH 拒绝重复启动
    }
    const QString strDir = cfg.strDir.isEmpty() ? Paths::logs() : cfg.strDir;  // 20261031 ZJH 目录没配就用 Paths 的日志目录
    if (!Paths::ensureDir(strDir, pErr)) return false;  // 20261031 ZJH 目录建不了就失败
    {
        QMutexLocker locker(&m_mutex);                  // 20261031 ZJH 换 sink 指针要持锁
        m_pRing      = std::make_shared<RingSink>(cfg.nRingCapacity);  // 20261031 ZJH 界面环形缓冲
        m_pFileSink  = std::make_shared<RotatingFileSink>(strDir, cfg.strBaseName, cfg.nMaxFileBytes, cfg.nMaxFiles, cfg.nRetainDays, cfg.nMaxArchives);   // 20261021 ZJH HC13-P5：再按天滚
        m_pAuditSink = std::make_shared<AuditFileSink>(strDir);        // 20261031 ZJH 审计文件
    }
    m_nMinLevel.store(static_cast<int>(cfg.minLevel));                 // 20261031 ZJH 起始级别阈值
    m_bStopRequested.store(false);            // 20261031 ZJH 清掉上次的退出请求
    queue()->restart();                       // 20260902 ZJH 上次 stop 把队列关了，重开
    m_bRunning.store(true);                   // 20261031 ZJH 标记在跑
    m_thread = std::thread([this] { writerLoop(); });  // 20261031 ZJH 起写线程
    return true;  // 20261031 ZJH 起好了
}

// 20261031 ZJH 停写线程：排空队列、冲刷全部 sink、释放文件 sink
void Logger::stop() {
    QMutexLocker life(&m_lifeMutex);   // 20260902 ZJH 并发 stop 会对同一个 std::thread 各 join 一次，那是未定义行为；持这把锁 join 期间写线程只要 m_mutex，不会来等它
    if (!m_bRunning.load()) return;    // 20261031 ZJH 没在跑：什么都不做
    m_bStopRequested.store(true);             // 20261031 ZJH 要求写线程退出
    queue()->stop();                          // 20260902 ZJH 关闭：写线程取完剩余后 pop 返回 false 退出；此后 log 的 push 返回 false
    if (m_thread.joinable()) m_thread.join();  // 20261031 ZJH 等写线程写完剩余条目退出
    QMutexLocker locker(&m_mutex);             // 20261031 ZJH 持锁冲刷与释放 sink
    if (m_pFileSink)  m_pFileSink->flush();    // 20261031 ZJH 冲刷滚动文件
    if (m_pAuditSink) m_pAuditSink->flush();   // 20261031 ZJH 冲刷审计文件
    for (auto& p : m_vecSinks) p->flush();     // 20261031 ZJH 冲刷用户加的 sink
    m_pFileSink.reset();                       // 20261031 ZJH 释放滚动文件，关掉文件句柄
    m_pAuditSink.reset();                      // 20260902 ZJH m_pRing 保留：崩溃守卫要在停机后还能拿到最后几行
    m_bRunning.store(false);                   // 20261031 ZJH 标记已停
}

bool Logger::isRunning() const { return m_bRunning.load(); }  // 20261031 ZJH 写线程在不在跑

// 20261031 ZJH 记一条日志：低于阈值直接丢，否则推进队列
void Logger::log(LogLevel level, const QString& strModule, const QString& strText) {
    if (static_cast<int>(level) < m_nMinLevel.load(std::memory_order_relaxed)) return;  // 20261031 ZJH 低于阈值：不记
    LogEntry e;  // 20261031 ZJH 新条目
    e.nTsMs = QDateTime::currentMSecsSinceEpoch();  // 20261031 ZJH 墙钟毫秒时刻
    e.level = level;  // 20261031 ZJH 级别
    e.strModule = strModule;                        // 20261031 ZJH 模块名
    e.strThread = currentThreadName();              // 20261031 ZJH 写这一条的线程名
    e.strText = strText;  // 20261031 ZJH 正文
    if (!queue()->push(std::move(e))) m_nDropped.fetch_add(1, std::memory_order_relaxed);   // 20260902 ZJH 关闭态才会 false
}

// 20261031 ZJH 记一条审计：谁、做了什么、从什么改成什么，不受阈值过滤
void Logger::audit(const QString& strUser, const QString& strWhat, const QString& strFrom, const QString& strTo) {
    LogEntry e;  // 20261031 ZJH 新条目
    e.nTsMs = QDateTime::currentMSecsSinceEpoch();  // 20261031 ZJH 墙钟毫秒时刻
    e.level = LogLevel::Info;                       // 20261031 ZJH 审计按 Info 级写
    e.strModule = QStringLiteral("audit");          // 20261031 ZJH 模块名固定为 audit
    e.strThread = currentThreadName();              // 20261031 ZJH 写这一条的线程名
    // 20261031 ZJH 正文：用户 | 做了什么 | 原值 -> 新值
    e.strText = strUser + QStringLiteral(" | ") + strWhat + QStringLiteral(" | ") + strFrom + QStringLiteral(" -> ") + strTo;
    e.bAudit = true;  // 20261031 ZJH 标成审计条目，审计文件只收这种
    // 20261031 ZJH 推不进队列（关闭态）就计一次丢弃
    if (!queue()->push(std::move(e))) m_nDropped.fetch_add(1, std::memory_order_relaxed);
}

void Logger::setMinLevel(LogLevel level) { m_nMinLevel.store(static_cast<int>(level)); }  // 20261031 ZJH 改级别阈值

// 20261031 ZJH 审计落得了盘吗：在跑，且审计文件最近一次打开或冲刷成功
bool Logger::auditHealthy() const {
    if (!m_bRunning.load()) return false;   // 没在跑：审计进不了盘
    QMutexLocker locker(&m_mutex);          // 20261031 ZJH 与换 sink 互斥
    return m_pAuditSink && m_pAuditSink->healthy();  // 20261031 ZJH 有审计 sink 且它健康
}

// 20261031 ZJH 丢掉的审计条数
quint64 Logger::auditLostCount() const {
    QMutexLocker locker(&m_mutex);  // 20261031 ZJH 与换 sink 互斥
    return m_pAuditSink ? m_pAuditSink->lostCount() : 0;  // 20261031 ZJH 没有审计 sink 时记 0
}
LogLevel Logger::minLevel() const { return static_cast<LogLevel>(m_nMinLevel.load()); }  // 20261031 ZJH 当前级别阈值

// 20261031 ZJH 等队列排空并冲刷全部 sink：推一个屏障条目，等写线程处理到它
bool Logger::flush(int nTimeoutMs) {
    if (!m_bRunning.load()) return true;  // 20261031 ZJH 没在跑：没有要冲的
    const std::shared_ptr<BoundedQueue<LogEntry>> pQueue = queue();  // 20261031 ZJH 当前队列
    LogEntry marker;                      // 20261031 ZJH 屏障条目
    marker.pFlushMarker = std::make_shared<std::promise<void>>();    // 20261031 ZJH 写线程处理到它时兑现这个承诺
    std::future<void> fut = marker.pFlushMarker->get_future();       // 20261031 ZJH 调用方在这上面等
    if (!pQueue->push(std::move(marker))) return false;              // 20261031 ZJH 推不进队列（关闭态）：失败
    // 20261031 ZJH 限时等屏障兑现，超时返回假
    if (fut.wait_for(std::chrono::milliseconds(nTimeoutMs)) != std::future_status::ready) return false;
    // 20260902 ZJH 屏障条目本身可能被 DropOldest 挤掉：promise 被销毁时 future 也会「就绪」，但 get() 抛 broken_promise，那不算 flush 成功
    try { fut.get(); return true; }
    catch (const std::future_error&) { return false; }  // 20261031 ZJH 屏障被挤掉：不算成功
}

// 20261031 ZJH 写线程：逐条取出写进各 sink，遇到屏障就冲刷全部 sink
void Logger::writerLoop() {
    // 20260902 ZJH MSVC 的 set_terminate 是每线程的：写线程自己装一次，它上面逃出去的异常才有 dump 与遗言（终审 C1）
    CrashGuard::installForCurrentThread();
    const std::shared_ptr<BoundedQueue<LogEntry>> pQueue = queue();   // 20260902 ZJH 运行期间队列不会被换（setQueueCapacity/resetForTests 都要求未运行），取一次就够
    // 20260902 ZJH sink 指针只在线程不跑时被替换（start/stop/addSink 都要求未运行），这里不必加锁
    while (true) {
        LogEntry e;  // 20261031 ZJH 这一轮取到的条目
        // 20261031 ZJH 200 ms 内没取到（超时或队列已关闭）
        if (!pQueue->pop(e, 200)) {
            if (m_bStopRequested.load()) break;   // 20260902 ZJH 关闭且已取空
            continue;
        }
        // 20261031 ZJH 屏障条目：冲刷全部 sink 后放行等待方
        if (e.pFlushMarker) {
            // 20260902 ZJH sink 的 flush 抛异常也必须把屏障放行：否则调用方要死等到 flush 超时，还会以为是队列没排空
            try {
                if (m_pFileSink)  m_pFileSink->flush();  // 20261031 ZJH 冲刷滚动文件
                if (m_pAuditSink) m_pAuditSink->flush();  // 20261031 ZJH 冲刷审计文件
                for (auto& p : m_vecSinks) p->flush();    // 20261031 ZJH 冲刷用户加的 sink
            } catch (const std::exception&) { m_nSinkErrors.fetch_add(1, std::memory_order_relaxed); }  // 20261031 ZJH 标准异常：只计数，不记日志（会自激）
              catch (...)                   { m_nSinkErrors.fetch_add(1, std::memory_order_relaxed); }  // 20261031 ZJH 其余异常：同样只计数
            e.pFlushMarker->set_value();                  // 20261031 ZJH 放行等待屏障的调用方
            continue;
        }
        const QString strLine = formatLogLine(e);         // 20261031 ZJH 排成一行文本，各 sink 共用
        // 20260902 ZJH 顶层兜底（设计文档 §2 原则 7）：某个 sink（用户自己加的、或磁盘满时的文件 sink）抛异常
        // 不能把整条写线程带走，只计数并接着写下一条。这里绝不能记日志：日志会再进队列，写线程等于给自己造活，出错时自激
        try {
            if (m_pRing)      m_pRing->write(e, strLine);  // 20261031 ZJH 界面环形缓冲
            if (m_pFileSink)  m_pFileSink->write(e, strLine);  // 20261031 ZJH 滚动文件
            if (m_pAuditSink) m_pAuditSink->write(e, strLine);  // 20261031 ZJH 审计文件（只收审计条目）
            for (auto& p : m_vecSinks) p->write(e, strLine);    // 20261031 ZJH 用户加的 sink
        } catch (const std::exception&) { m_nSinkErrors.fetch_add(1, std::memory_order_relaxed); }  // 20261031 ZJH 标准异常：只计数，接着写下一条
          catch (...)                   { m_nSinkErrors.fetch_add(1, std::memory_order_relaxed); }  // 20261031 ZJH 其余异常：同样只计数
    }
}

// 20261031 ZJH 环形缓冲的快照，没有环形缓冲时为空
QStringList Logger::ringSnapshot() const {
    std::shared_ptr<RingSink> pRing;  // 20261031 ZJH 锁内取出的环形缓冲引用
    { QMutexLocker locker(&m_mutex); pRing = m_pRing; }  // 20261031 ZJH 持锁取引用，锁外做快照
    return pRing ? pRing->snapshot() : QStringList();    // 20261031 ZJH 没有环形缓冲时返回空列表
}

// 20261031 ZJH 限时做环形缓冲快照，崩溃现场用
bool Logger::tryRingSnapshot(QStringList& out, int nTimeoutMs) const {
    std::shared_ptr<RingSink> pRing;                  // 20261031 ZJH 取出的环形缓冲引用
    if (!m_mutex.tryLock(nTimeoutMs)) return false;   // 20260902 ZJH 同理，Logger 自己的锁也只限时尝试
    pRing = m_pRing;  // 20261031 ZJH 取引用
    m_mutex.unlock();  // 20261031 ZJH 手动拿的锁手动放
    if (!pRing) { out.clear(); return true; }         // 20261031 ZJH 没有环形缓冲：空快照也算成功
    return pRing->trySnapshot(out, nTimeoutMs);       // 20261031 ZJH 环形缓冲自己的锁也只限时尝试
}

// 20261031 ZJH 丢掉的总条数：队列满挤掉的，加上关闭态被拒与换队列并进来的
quint64 Logger::droppedCount() const {
    return queue()->stats().nDropped + m_nDropped.load(std::memory_order_relaxed);  // 20261031 ZJH 两部分相加
}

quint64 Logger::sinkErrorCount() const { return m_nSinkErrors.load(std::memory_order_relaxed); }  // 20261031 ZJH sink 抛异常的累计次数

// 20261031 ZJH 加一个用户 sink，只能在未运行时调
void Logger::addSink(std::shared_ptr<ILogSink> pSink) {
    if (m_bRunning.load() || !pSink) return;  // 20261031 ZJH 在跑或空指针：不收
    QMutexLocker locker(&m_mutex);            // 20261031 ZJH 改 sink 表要持锁
    m_vecSinks.push_back(std::move(pSink));   // 20261031 ZJH 加进用户 sink 表
}

// 20261031 ZJH 换一条新容量的队列，只能在未运行时调
void Logger::setQueueCapacity(int nCapacity) {
    if (m_bRunning.load()) return;  // 20261031 ZJH 在跑：不换
    QMutexLocker locker(&m_mutex);  // 20261031 ZJH 换队列要持锁
    // 20260902 ZJH 旧队列里没写出去的条目与它已经丢掉的都并入总丢弃数，换队列不能让账断掉
    m_nDropped.fetch_add(static_cast<quint64>(m_pQueue->size()) + m_pQueue->stats().nDropped, std::memory_order_relaxed);
    // 20261031 ZJH 建新队列：容量至少 1，满了丢最旧
    m_pQueue = std::make_shared<BoundedQueue<LogEntry>>(nCapacity < 1 ? 1 : nCapacity, DropPolicy::DropOldest, 0, BoundedQueue<LogEntry>::AgeFn{});
}

// 20261031 ZJH 测试用：停写线程、清空用户 sink 与环形缓冲、丢弃计数清零、阈值恢复 Info、重建队列（sink 异常计数不清）
void Logger::resetForTests() {
    stop();                            // 20260902 ZJH 先 stop（它自己拿 m_lifeMutex）再拿 m_mutex，两把锁始终前后串行、绝不嵌套
    QMutexLocker locker(&m_mutex);     // 20261031 ZJH 持锁清理
    m_vecSinks.clear();                // 20261031 ZJH 清空用户 sink
    m_pRing.reset();                   // 20261031 ZJH 释放环形缓冲
    m_nDropped.store(0);               // 20261031 ZJH 丢弃计数清零
    m_nMinLevel.store(static_cast<int>(LogLevel::Info));  // 20261031 ZJH 阈值恢复 Info
    // 20261031 ZJH 重建缺省队列：8192 条，满了丢最旧
    m_pQueue = std::make_shared<BoundedQueue<LogEntry>>(8192, DropPolicy::DropOldest, 0, BoundedQueue<LogEntry>::AgeFn{});
}

}
