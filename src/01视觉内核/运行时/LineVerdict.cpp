// 20261026 ZJH P2-e1 单机整线判定（见头文件）
#include "LineVerdict.h"

#include "Logger.h"     // 20261026 ZJH 评审 I4：晚到 / 重复的头一条记一笔
#include "Solution.h"   // 20261026 ZJH 方案（参与工位、等帧超时）
#include "Station.h"    // 20261026 ZJH assemblyOwnerOf：装配生成的零件工位

#include <algorithm>

namespace quartz::vision {

// 20261031 ZJH 开新的一段：换参与工位与时限，清空在等的、已判的与累计，锁外通知界面
void LineVerdictHub::reset(const QStringList& lstStations, qint64 nTimeoutUs) {
    ResetFn fn;              // 20261026 ZJH 换段回调（锁内拷）
    quint64 nGeneration = 0;  // 20261026 ZJH 交出去的段号
    {
        QMutexLocker lock(&m_mutex);     // 20261026 ZJH 与工位线程的交记录互斥
        m_lstStations = lstStations;     // 20261026 ZJH 新的参与工位
        m_nTimeoutUs = nTimeoutUs;       // 20261026 ZJH 时限
        m_nGeneration += 1;              // 20261026 ZJH 新的一段
        m_mapCount.clear();              // 20261026 ZJH 计数从头算
        m_bByCount = false;              // 20261026 ZJH 新的一段先按件号（等第一条不带号的再改）
        m_deqPending.clear();            // 20261026 ZJH 在等的作废（开线 / 重装：上一段的件不和这一段的混）
        m_mapClosed.clear();             // 20261026 ZJH 已判的也忘掉
        m_deqClosed.clear();             // 20261026 ZJH 已判的先后一并清
        m_nPass = 0;                     // 20261026 ZJH 累计清零
        m_nTotal = 0;                    // 20261026 ZJH 同上
        m_nLate = 0;                     // 20261026 ZJH 晚到计数清零
        m_nDuplicate = 0;                // 20261026 ZJH 重复计数清零
        fn = m_fnReset;                  // 20261026 ZJH 回调拷出来
        nGeneration = m_nGeneration;     // 20261026 ZJH 段号拷出来
    }
    if (fn) fn(lstStations, nGeneration);   // 20261026 ZJH 锁外交（界面据此重摆整线条、丢上一段的结论）
}

// 20261031 ZJH 停线时调：丢掉在等的半截件，不再判它们
void LineVerdictHub::stopped() {
    QMutexLocker lock(&m_mutex);   // 20261026 ZJH 与工位线程互斥
    m_deqPending.clear();          // 20261026 ZJH 半截的件不判（停线后定时器照推，不清的话 5 s 后成片「缺 X」）
}

// 20261031 ZJH 当前参与整线判定的工位名单
QStringList LineVerdictHub::stations() const {
    QMutexLocker lock(&m_mutex);   // 20261026 ZJH 读也加锁（reset 可能在别的线程）
    return m_lstStations;          // 20261026 ZJH 拷一份
}

// 20261031 ZJH 是否在判：参与工位不少于两个才判
bool LineVerdictHub::active() const {
    QMutexLocker lock(&m_mutex);          // 20261026 ZJH 同上
    return m_lstStations.size() >= 2;     // 20261026 ZJH 两个及以上才判
}

// 20261031 ZJH 当前段号，开线或重装一次加一
quint64 LineVerdictHub::generation() const {
    QMutexLocker lock(&m_mutex);   // 20261026 ZJH 同上
    return m_nGeneration;          // 20261026 ZJH 第几段
}

// 20261031 ZJH 设收件回调：每判完一件交一次结论与累计
void LineVerdictHub::setVerdictFn(VerdictFn fn) {
    QMutexLocker lock(&m_mutex);   // 20261026 ZJH 交记录可能正在拷它
    m_fnVerdict = std::move(fn);   // 20261026 ZJH 换上
}

// 20261031 ZJH 设换段回调：reset 后交新名单与段号
void LineVerdictHub::setResetFn(ResetFn fn) {
    QMutexLocker lock(&m_mutex);   // 20261026 ZJH 同上
    m_fnReset = std::move(fn);     // 20261026 ZJH 换上
}

// 20261031 ZJH 本段整线判 OK 的件数
quint64 LineVerdictHub::passCount() const {
    QMutexLocker lock(&m_mutex);   // 20261026 ZJH 读也加锁
    return m_nPass;                // 20261026 ZJH 整线通过
}

// 20261031 ZJH 本段整线判过的件数
quint64 LineVerdictHub::totalCount() const {
    QMutexLocker lock(&m_mutex);   // 20261026 ZJH 读也加锁
    return m_nTotal;               // 20261026 ZJH 整线判过
}

// 20261031 ZJH 此刻还在等其它工位的件数
int LineVerdictHub::pendingCount() const {
    QMutexLocker lock(&m_mutex);                      // 20261026 ZJH 读也加锁
    return static_cast<int>(m_deqPending.size());     // 20261026 ZJH 在等的件数
}

// 20261031 ZJH 本段晚到被丢掉的记录条数
quint64 LineVerdictHub::lateCount() const {
    QMutexLocker lock(&m_mutex);   // 20261026 ZJH 读也加锁
    return m_nLate;                // 20261026 ZJH 晚到丢掉的
}

// 20261031 ZJH 本段同一件同一工位重复交、被丢掉的记录条数
quint64 LineVerdictHub::duplicateCount() const {
    QMutexLocker lock(&m_mutex);   // 20261026 ZJH 读也加锁
    return m_nDuplicate;           // 20261026 ZJH 同件重复丢掉的
}

// 20261031 ZJH 判一件：点名缺的与 NG 的工位、累计计数、记进已判表（调用方已持锁）
LineVerdict LineVerdictHub::finishLocked(const Pending& p) {
    LineVerdict v;                 // 20261026 ZJH 这一件的结论
    v.strKey = p.strKey;           // 20261026 ZJH 键
    v.nPartNo = p.nPartNo;         // 20261026 ZJH 件号（按件号时）
    v.nCount = p.nCount;           // 20261026 ZJH 第几件（按计数时）
    v.bByCount = p.bByCount;       // 20261026 ZJH 按什么对的
    v.nGeneration = m_nGeneration;  // 20261026 ZJH 这一段
    for (const QString& strSt : m_lstStations) {   // 20261026 ZJH 按参与工位的顺序点名
        const auto it = p.mapOk.constFind(strSt);          // 20261026 ZJH 这个工位交了没有
        if (it == p.mapOk.cend()) v.lstMissing << strSt;   // 20261026 ZJH 没来
        else if (!it.value()) v.lstNotOk << strSt;         // 20261026 ZJH 来了、NG
    }
    v.bOk = v.lstMissing.isEmpty() && v.lstNotOk.isEmpty();   // 20261026 ZJH 全来、全 OK
    ++m_nTotal;                    // 20261026 ZJH 累计
    if (v.bOk) ++m_nPass;          // 20261026 ZJH OK 的另记
    m_nCloseSerial += 1;           // 20261026 ZJH 这一次判键的流水号
    QSet<QString> setFrom;         // 20261026 ZJH 交过这一件的工位
    // 20261031 ZJH 收集交过这一件的工位名，晚到判别要用
    for (auto it = p.mapOk.cbegin(); it != p.mapOk.cend(); ++it) setFrom.insert(it.key());
    m_mapClosed.insert(p.strKey, std::make_pair(setFrom, m_nCloseSerial));   // 20261026 ZJH 记下判过（晚到的丢、号复用的另开）
    m_deqClosed.push_back(std::make_pair(p.strKey, m_nCloseSerial));         // 20261026 ZJH 先后
    while (static_cast<int>(m_deqClosed.size()) > kMaxClosed) {   // 20261026 ZJH 只留最近的
        const auto itOld = m_mapClosed.constFind(m_deqClosed.front().first);   // 20261026 ZJH 最早那个键
        // 20261026 ZJH 同一个键后来复用又判过（流水号不一样）：那是新的一次，不删
        if (itOld != m_mapClosed.cend() && itOld.value().second == m_deqClosed.front().second) m_mapClosed.erase(itOld);
        m_deqClosed.pop_front();   // 20261026 ZJH 出队
    }
    return v;   // 20261026 ZJH 交回
}

// 20261031 ZJH 改按计数对件：把按件号在等的件按各工位的序号重新并成计数件（调用方已持锁）
void LineVerdictHub::switchToCountLocked(QVector<LineVerdict>* pOut) {
    m_bByCount = true;              // 20261026 ZJH 粘住到 reset
    std::deque<Pending> deqOld;     // 20261026 ZJH 按件号在等的
    deqOld.swap(m_deqPending);      // 20261026 ZJH 整个挪出来（下面按计数键重建）
    // 20261026 ZJH 逐件、逐个已来的工位：按那条的序号并进计数键的件（同序号的几个工位合成一件）
    for (const Pending& p : deqOld) {
        for (auto itIdx = p.mapIdx.cbegin(); itIdx != p.mapIdx.cend(); ++itIdx) {  // 20261031 ZJH 逐个已来的工位，按它那条的序号归件
            const QString strKey = QStringLiteral("C%1").arg(itIdx.value());   // 20261026 ZJH 计数键
            auto it = std::find_if(m_deqPending.begin(), m_deqPending.end(), [&strKey](const Pending& q) { return q.strKey == strKey; });   // 20261026 ZJH 已经并出来的那件
            if (it == m_deqPending.end()) {   // 20261026 ZJH 头一个：开一件（时刻沿用原来那件的）
                Pending q;                    // 20261026 ZJH 新的计数件
                q.strKey = strKey;            // 20261026 ZJH 键
                q.nCount = itIdx.value();     // 20261026 ZJH 第几件
                q.bByCount = true;            // 20261026 ZJH 按计数
                q.nFirstUs = p.nFirstUs;      // 20261026 ZJH 时刻沿用
                m_deqPending.push_back(q);    // 20261026 ZJH 放进去
                it = m_deqPending.end() - 1;  // 20261026 ZJH 指着它
            } else if (p.nFirstUs < it->nFirstUs) {   // 20261031 ZJH 已有这件：时刻取两条里更早的那个
                it->nFirstUs = p.nFirstUs;   // 20261026 ZJH 合并：等的时间从更早的那条算
            }
            if (!it->mapOk.contains(itIdx.key())) {   // 20261026 ZJH 这个工位还没在这一件里
                it->mapOk.insert(itIdx.key(), p.mapOk.value(itIdx.key()));   // 20261026 ZJH 那条的判定
                it->mapIdx.insert(itIdx.key(), itIdx.value());               // 20261026 ZJH 那条的序号
            }
        }
    }
    // 20261026 ZJH 最早的在前（tick 从前往后看到点）；一样早的按序号（QHash 的遍历次序不定，排定了才可复现）
    std::sort(m_deqPending.begin(), m_deqPending.end(), [](const Pending& a, const Pending& b) {
        return a.nFirstUs != b.nFirstUs ? a.nFirstUs < b.nFirstUs : a.nCount < b.nCount;   // 20261026 ZJH 先时刻、后序号
    });
    // 20261026 ZJH 换完键就齐了的：判
    for (auto it = m_deqPending.begin(); it != m_deqPending.end();) {
        if (it->mapOk.size() == m_lstStations.size()) {   // 20261026 ZJH 全齐
            pOut->push_back(finishLocked(*it));           // 20261026 ZJH 判掉
            it = m_deqPending.erase(it);                  // 20261026 ZJH 摘掉
        } else {
            ++it;   // 20261026 ZJH 还缺：接着等
        }
    }
}

// 20261031 ZJH 工位线程交来一条运行记录：归到对应的件，齐了就判，判完锁外交出
void LineVerdictHub::onRecord(const RunRecord& rec, qint64 nNowUs) {
    QVector<LineVerdict> vecOut;   // 20261026 ZJH 这一下判完的件（锁外交出去）
    VerdictFn fn;                  // 20261026 ZJH 收件回调（锁内拷）
    quint64 nPass = 0;             // 20261026 ZJH 交出去时的累计
    quint64 nTotal = 0;            // 20261026 ZJH 同上
    QString strLog;                // 20261026 ZJH 评审 I4：要记的一笔（锁外写日志）
    {
        QMutexLocker lock(&m_mutex);   // 20261026 ZJH 护全部状态
        if (m_lstStations.size() < 2 || !m_lstStations.contains(rec.strStation)) return;   // 20261026 ZJH 不判 / 不是参与工位
        const quint64 nIdx = ++m_mapCount[rec.strStation];   // 20261026 ZJH 这是这个工位自开线以来第几条（带不带件号都数）
        if (!m_bByCount && rec.nPartNo == 0) switchToCountLocked(&vecOut);   // 20261026 ZJH 头一条不带件号的：这一段改按计数
        Pending key;   // 20261026 ZJH 这条记录属于哪一件
        if (!m_bByCount) {   // 20261026 ZJH 按件号
            key.nPartNo = rec.nPartNo;                                // 20261026 ZJH 件号
            key.strKey = QStringLiteral("P%1").arg(rec.nPartNo);     // 20261026 ZJH 键
        } else {             // 20261026 ZJH 按这个工位第几条
            key.bByCount = true;                                      // 20261026 ZJH 按计数
            key.nCount = nIdx;                                        // 20261026 ZJH 第几件
            key.strKey = QStringLiteral("C%1").arg(key.nCount);      // 20261026 ZJH 键
        }
        bool bTake = true;   // 20261026 ZJH 这一条收不收
        const auto itClosed = m_mapClosed.find(key.strKey);   // 20261026 ZJH 这一件判过没有
        if (itClosed != m_mapClosed.end()) {                  // 20261031 ZJH 判过：区分号复用与晚到
            if (itClosed.value().first.contains(rec.strStation)) {  // 20261031 ZJH 这个工位交过它：号复用
                m_mapClosed.erase(itClosed);   // 20261026 ZJH 交过它的工位又来同一个号：号复用（托盘位循环）——当新的一件（淘汰队里那条按流水号认不出它，留着无妨）
            } else {             // 20261031 ZJH 没交过它：晚到
                bTake = false;   // 20261026 ZJH 没交过它的工位晚到（它超时判过 NG）：丢掉，不再判一次
                // 20261031 ZJH 只在本段头一条晚到时记日志，之后只计数
                if (++m_nLate == 1) strLog = QStringLiteral("整线判定：%1 的记录晚到（%2 已经判过），丢掉；本段之后再晚到的只计数").arg(rec.strStation, key.strKey);
            }
        }
        if (bTake) {  // 20261031 ZJH 收下这一条：归件、记判定、齐了判
            auto it = std::find_if(m_deqPending.begin(), m_deqPending.end(), [&key](const Pending& p) { return p.strKey == key.strKey; });   // 20261026 ZJH 在等的那一件
            if (it == m_deqPending.end()) {   // 20261026 ZJH 头一个来：开一件
                if (static_cast<int>(m_deqPending.size()) >= kMaxPending) {   // 20261026 ZJH 攒太多：最早那件当场判（缺的点名）
                    vecOut << finishLocked(m_deqPending.front());   // 20261026 ZJH 判掉
                    m_deqPending.pop_front();                       // 20261026 ZJH 摘掉
                }
                key.nFirstUs = nNowUs;            // 20261026 ZJH 等的时间从这一刻算
                m_deqPending.push_back(key);      // 20261026 ZJH 放进去
                it = m_deqPending.end() - 1;      // 20261026 ZJH 指着它
            }
            if (!it->mapOk.contains(rec.strStation)) {   // 20261026 ZJH 同一件同一工位来两条：认第一条
                it->mapOk.insert(rec.strStation, rec.bOk);   // 20261026 ZJH 这个工位的判定
                it->mapIdx.insert(rec.strStation, nIdx);     // 20261026 ZJH 记下序号（改按计数时换键）
            } else if (++m_nDuplicate == 1) {                // 20261031 ZJH 同件同工位重复：只在本段头一条时记日志
                strLog = QStringLiteral("整线判定：%1 对 %2 交了第二条记录，认第一条；本段之后的重复只计数").arg(rec.strStation, key.strKey);
            }
            if (it->mapOk.size() == m_lstStations.size()) {   // 20261026 ZJH 全齐了：判
                vecOut << finishLocked(*it);   // 20261026 ZJH 判掉
                m_deqPending.erase(it);        // 20261026 ZJH 摘掉
            }
        }
        fn = m_fnVerdict;   // 20261026 ZJH 回调拷出来
        nPass = m_nPass;    // 20261026 ZJH 这一下判完之后的累计
        nTotal = m_nTotal;  // 20261026 ZJH 同上
    }
    if (!strLog.isEmpty()) QZ_LOGW("LineVerdict", strLog);   // 20261026 ZJH 锁外记（每段头一条）
    if (fn) for (const LineVerdict& v : vecOut) fn(v, nPass, nTotal);   // 20261026 ZJH 锁外交（累计按这一下判完之后的）
}

// 20261031 ZJH 定时调：在等超过时限的件当场判 NG，缺的工位点名
void LineVerdictHub::tick(qint64 nNowUs) {
    QVector<LineVerdict> vecOut;   // 20261026 ZJH 到时限判掉的
    VerdictFn fn;                  // 20261026 ZJH 收件回调（锁内拷）
    quint64 nPass = 0;             // 20261026 ZJH 交出去时的累计
    quint64 nTotal = 0;            // 20261026 ZJH 同上
    {
        QMutexLocker lock(&m_mutex);   // 20261026 ZJH 护全部状态
        // 20261026 ZJH 从最早的看：超过时限的判 NG（缺的点名）；一遇到还没到时限的就停（后面的更晚）
        while (!m_deqPending.empty() && nNowUs - m_deqPending.front().nFirstUs > m_nTimeoutUs) {
            vecOut << finishLocked(m_deqPending.front());   // 20261026 ZJH 判掉
            m_deqPending.pop_front();                       // 20261026 ZJH 摘掉
        }
        if (vecOut.isEmpty()) return;   // 20261026 ZJH 没有到点的
        fn = m_fnVerdict;   // 20261026 ZJH 回调拷出来
        nPass = m_nPass;    // 20261026 ZJH 累计
        nTotal = m_nTotal;  // 20261026 ZJH 同上
    }
    if (fn) for (const LineVerdict& v : vecOut) fn(v, nPass, nTotal);   // 20261026 ZJH 锁外交
}

// 20261031 ZJH 从方案里挑出参与整线判定的工位：本机执行、非装配生成、非连续采集
QStringList lineVerdictStations(const Solution& sol) {
    QStringList lst;   // 20261026 ZJH 参与工位
    for (const StationDef& st : sol.stations) {                    // 20261031 ZJH 按方案里工位的顺序逐个看
        if (st.strExecutor != QStringLiteral("local")) continue;   // 20261026 ZJH 从机执行的：不在本机
        if (!assemblyOwnerOf(st).isEmpty()) continue;            // 20261026 ZJH 装配生成的位置 / 记录工位：装配的零件，不单算
        if (st.trigger == TriggerMode::Continuous) continue;      // 20261026 ZJH 连续采集：一条是一帧不是一件（30 帧 / 秒会把别的工位的件冲成 NG）
        lst << st.strName;                                         // 20261026 ZJH 检测工位、装配工位
    }
    return lst;   // 20261026 ZJH 方案顺序
}

// 20261031 ZJH 算整线判定的等件时限（微秒）：方案写了就用，否则按参与工位最长等帧超时推
qint64 lineVerdictTimeoutUs(const Solution& sol, const QStringList& lstStations) {
    const qint64 nOverrideMs = sol.extra.value(QLatin1String(kLineVerdictTimeoutKey)).toInteger(0);   // 20261026 ZJH 评审 I5：方案写死的时限
    if (nOverrideMs > 0) return nOverrideMs * 1000;   // 20261026 ZJH 写了就用它（毫秒 → 微秒）
    qint64 nMaxMs = 0;   // 20261026 ZJH 参与工位里最长的等帧超时
    for (const QString& strSt : lstStations) {        // 20261031 ZJH 逐个参与工位取等帧超时
        if (const StationDef* p = sol.station(strSt)) nMaxMs = std::max<qint64>(nMaxMs, p->nTriggerTimeoutMs);   // 20261026 ZJH 取最长
    }
    return std::max<qint64>(kLineVerdictMinTimeoutMs, nMaxMs * kLineVerdictTimeoutFactor) * 1000;   // 20261026 ZJH max(5 s, 2 × 最长超时)，毫秒 → 微秒
}

}   // namespace quartz::vision
