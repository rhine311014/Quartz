// 20261015 ZJH Q13d-T2 产线结果汇集器（设计 docs/superpowers/specs/2026-10-15-quartz-q13d-single-job-results-design.md R1、R6、R7）
#include "LineResults.h"

#include "Solution.h"            // 20261015 ZJH resultLayoutOf：方案
#include "SolutionInterface.h"   // 20261015 ZJH 收齐、核对开放项

#include <QDateTime>
#include <QSet>

#include <algorithm>   // 20261020 ZJH Q15f-P1：std::min / std::max

namespace quartz::vision {   // 20261015 ZJH 视觉内核命名空间

namespace {   // 20261015 ZJH 本文件私用的辅助函数
// 20261020 ZJH Q15f-P1：帧到达 → 跑完的时长超过它就不可信（相机时间戳错乱、时钟跳变；正常一件远不到 1 小时）
constexpr qint64 kMaxSpanUs = 3600LL * 1000 * 1000;
// 20261015 ZJH 一条记录的状态：没帧 = 等帧超时（失败）；中止 = 已中止；其余已完成（判定 OK / NG 都算完成）
LineResultState stateOfRecord(const RunRecord& rec) {
    if (!rec.bHasFrame) return LineResultState::Failed;          // 20261015 ZJH 超时记录
    if (rec.report.bAborted) return LineResultState::Aborted;    // 20261015 ZJH 跑到一半被中止
    return LineResultState::Completed;                           // 20261015 ZJH 跑完了
}
// 20261015 ZJH 两个状态取更差的（失败 > 已中止 > 已完成）
LineResultState worseOf(LineResultState a, LineResultState b) {
    const auto rank = [](LineResultState e) {   // 20261015 ZJH 差的程度
        switch (e) {   // 20261015 ZJH 按状态给名次
            case LineResultState::Failed:     return 3;   // 20261015 ZJH 最差
            case LineResultState::Aborted:    return 2;   // 20261015 ZJH 次之
            case LineResultState::Processing: return 1;   // 20261015 ZJH 不出现，排在完成之上
            case LineResultState::Completed:  return 0;   // 20261015 ZJH 好
            case LineResultState::None:       return 0;   // 20261015 ZJH 不出现
        }
        return 0;   // 20261015 ZJH 兜底
    };
    return rank(b) > rank(a) ? b : a;   // 20261015 ZJH 更差的那个
}
}   // namespace

// 20261015 ZJH 结果状态 → 中文名（日志用）
QString lineResultStateName(LineResultState eState) {
    switch (eState) {   // 20261015 ZJH 按状态取名
        case LineResultState::None:       return QStringLiteral("没有结果");   // i18n: skip（日志）
        case LineResultState::Completed:  return QStringLiteral("已完成");     // i18n: skip（日志）
        case LineResultState::Processing: return QStringLiteral("正在处理");   // i18n: skip（日志）
        case LineResultState::Aborted:    return QStringLiteral("已中止");     // i18n: skip（日志）
        case LineResultState::Failed:     return QStringLiteral("失败");       // i18n: skip（日志）
    }
    return QStringLiteral("没有结果");   // i18n: skip（兜底）
}

// 20261020 ZJH Q15f-P1（取舍 F-a）：一条工位记录的计时
LineTiming timingOfRecord(const RunRecord& rec, qint64 nNowMs) {
    LineTiming t;   // 20261020 ZJH 结果（缺省没有计时）
    if (!rec.bHasFrame) return t;   // 20261020 ZJH 没有帧（等帧超时的记录）：没有计时
    if (rec.report.nTotalUs > kMaxSpanUs) return t;   // 20261020 ZJH 评审 A-M5：流程耗时坏了（超过 1 小时）：不带计时（不让后面的加法溢出）
    const qint64 nProcUs = rec.report.nTotalUs > 0 ? rec.report.nTotalUs : 0;   // 20261020 ZJH 流程总耗时（负的不该有，按 0）
    qint64 nSpanUs = nProcUs;   // 20261020 ZJH 帧到达 → 跑完的跨度（缺省兜底 = 流程耗时：开始 = 结束 − 处理、采集 0）
    // 20261020 ZJH 评审 A-M5：先判再减（帧时刻没有 / 倒退时不相减，坏数据不溢出）；同一主机单调钟（Frame::nTsUs 的注释）
    if (rec.nFrameTsUs > 0 && rec.nDoneTsUs >= rec.nFrameTsUs) {
        const qint64 nDiffUs = rec.nDoneTsUs - rec.nFrameTsUs;   // 20261020 ZJH 两个非负数相减，不溢出
        if (nDiffUs >= nProcUs && nDiffUs <= kMaxSpanUs) nSpanUs = nDiffUs;   // 20261020 ZJH 比流程还短、超过 1 小时：不可信，用兜底
    }
    // 20261020 ZJH 评审 A-M4：锚在工位线程跑完时盖的墙钟（rec.nWallMs）上——发布链（落盘入队、IO 脉冲、界面桥、主从）的耗时不把开始推后；
    // 没盖（旧路径 / 用例）、比交来时还晚、早了一小时以上（墙钟跳变）都用交来那一刻
    const bool bAnchorOk = rec.nWallMs > 0 && rec.nWallMs <= nNowMs && nNowMs - rec.nWallMs <= kMaxSpanUs / 1000;
    const qint64 nAnchorMs = bAnchorOk ? rec.nWallMs : nNowMs;   // 20261020 ZJH 跑完那一刻的墙钟
    t.nEndMs = nNowMs;                                    // 20261020 ZJH 结束 = 交到汇集器那一刻（连续运行里就是出结果的墙钟）
    t.nStartMs = nAnchorMs - (nSpanUs + 500) / 1000;      // 20261020 ZJH 开始 = 跑完那一刻 − 跨度（毫秒四舍五入；nSpanUs ≥ 0）
    t.nProcUs = nProcUs;                                  // 20261020 ZJH 处理耗时
    t.nAcqUs = (nSpanUs - nProcUs) + (nNowMs - nAnchorMs) * 1000;   // 20261020 ZJH 采集耗时 = 排队等处理 + 交来之前的发布链（都不在流程里；≥ 0）
    if (t.nStartMs <= 0) return LineTiming();   // 20261020 ZJH 评审 A-M5：开始不是正数（墙钟坏了）：不带计时（isoOf 会写 null，违反 REST 的模式）
    t.bValid = true;   // 20261020 ZJH 有计时
    return t;          // 20261020 ZJH 交回
}

// 20261020 ZJH Q15f-P1（取舍 F-b）：单次运行并多个工位的计时
LineTiming mergeTimings(const QVector<LineTiming>& vecTimings) {
    LineTiming out;          // 20261020 ZJH 结果（缺省没有）
    int nValid = 0;          // 20261020 ZJH 有效的个数
    qint64 nProcSumUs = 0;   // 20261020 ZJH 处理耗时之和（整数微秒：评审 A-M3 不带浮点尾巴）
    for (const LineTiming& t : vecTimings) {   // 20261020 ZJH 逐个工位
        if (!t.bValid) continue;   // 20261020 ZJH 没有计时的不算
        if (nValid == 0) {   // 20261020 ZJH 第一个有效的：起点
            out = t;   // 20261020 ZJH 先整份拿来（只有它一个时原样交回，不丢亚毫秒的采集耗时）
        } else {   // 20261020 ZJH 之后的：开始取最早、结束取最晚
            out.nStartMs = std::min(out.nStartMs, t.nStartMs);
            out.nEndMs = std::max(out.nEndMs, t.nEndMs);
        }
        nProcSumUs += t.nProcUs;   // 20261020 ZJH 处理耗时累加（每个 ≤ 1 小时，几个相加不溢出）
        ++nValid;                  // 20261020 ZJH 计数
    }
    if (nValid < 2) return out;   // 20261020 ZJH 没有 / 只有一个：原样
    out.nProcUs = nProcSumUs;     // 20261020 ZJH 处理耗时 = 求和（各工位并行时可能大于墙钟跨度）
    out.nAcqUs = std::max<qint64>(0, (out.nEndMs - out.nStartMs) * 1000 - nProcSumUs);   // 20261020 ZJH 采集 = 跨度 − 处理，不为负
    return out;   // 20261020 ZJH 交回
}

// 20261020 ZJH Q15f 评审 B-I1 / B-I2（取舍 F-l）：单次运行的口径
LineTiming singleJobTiming(const LineTiming& merged, qint64 nJobStartMs, qint64 nResultMs) {
    if (!merged.bValid) return merged;   // 20261020 ZJH 没有计时：原样（一个带帧的工位都没到）
    LineTiming out = merged;   // 20261020 ZJH 在合并的基础上延长
    // 20261020 ZJH 结束 = 出结果那一刻：齐了时就是最后一个工位交来的那一刻（不变）；中止 / 超时补的那条延到中止那一刻（等缺席工位的时间算采集）
    if (nResultMs > out.nEndMs) {
        out.nAcqUs += (nResultMs - out.nEndMs) * 1000;   // 20261020 ZJH 延长的部分算采集
        out.nEndMs = nResultMs;                          // 20261020 ZJH 结束 = Timestamp
    }
    // 20261020 ZJH 开始 = 作业开始（MERLIC：单次运行的执行从作业开始算，采集含触发、曝光、传输）；帧比作业还早到（排着的旧帧）就不提前
    if (nJobStartMs > 0 && nJobStartMs < out.nStartMs) {
        out.nAcqUs += (out.nStartMs - nJobStartMs) * 1000;   // 20261020 ZJH 提前的部分算采集
        out.nStartMs = nJobStartMs;                          // 20261020 ZJH 开始 = 作业开始
    }
    return out;   // 20261020 ZJH 交回
}

// 20261015 ZJH 换结果区清单，换完锁外通知监听
void LineResultHub::setLayout(const QVector<ExposeItem>& vecLayout) {
    std::function<void()> fn;   // 20261015 ZJH Q13d-T6：锁外调的监听
    std::vector<std::function<void()>> vecMore;   // 20261020 ZJH Q15g-P1：挂着的其余监听（通讯宿主）
    {
        QMutexLocker locker(&m_mutex);   // 20261015 ZJH 与工位线程的 onRecord 互斥
        m_vecLayout = vecLayout;         // 20261015 ZJH 下一条结果起按它排
        fn = m_fnLayoutListener;         // 20261015 ZJH 拷一份
        for (const auto& pr : m_vecLayoutListeners) vecMore.push_back(pr.second);   // 20261020 ZJH 拷一份（锁外调时别人可能摘）
    }
    if (fn) fn();   // 20261015 ZJH 锁外调（监听里会回头读 layout）
    for (const auto& f : vecMore) {   // 20261020 ZJH Q15g-P1：同上，挨个调
        if (f) f();   // 20261020 ZJH Q15g 评审 A：空的不调（挂的时候没判空）
    }
}

// 20261015 ZJH 设清单换了的监听
void LineResultHub::setLayoutListener(std::function<void()> fn) {
    QMutexLocker locker(&m_mutex);     // 20261015 ZJH 监听归锁
    m_fnLayoutListener = std::move(fn);   // 20261015 ZJH 换上（空 = 摘掉）
}

// 20261020 ZJH Q15g-P1（设计 2026-10-20-quartz-q15g-opcua-design R1）：再挂一个清单监听，返回摘的令牌
int LineResultHub::addLayoutListener(std::function<void()> fn) {
    QMutexLocker locker(&m_mutex);   // 20261020 ZJH 监听归锁
    const int nToken = m_nNextLayoutToken++;   // 20261020 ZJH 新令牌（从 1 起，不复用）
    m_vecLayoutListeners.emplace_back(nToken, std::move(fn));
    return nToken;   // 20261020 ZJH 交回
}

// 20261020 ZJH Q15g 评审 A-I6：挂着几个（setLayoutListener 那个不算；用例核「宿主析构时摘了」）
int LineResultHub::layoutListenerCount() const {
    QMutexLocker locker(&m_mutex);   // 20261020 ZJH 锁内读
    return static_cast<int>(m_vecLayoutListeners.size());
}

// 20261020 ZJH Q15g-P1：按令牌摘掉（不在了不算错）
void LineResultHub::removeLayoutListener(int nToken) {
    QMutexLocker locker(&m_mutex);   // 20261020 ZJH 监听归锁
    for (auto it = m_vecLayoutListeners.begin(); it != m_vecLayoutListeners.end(); ++it) {
        if (it->first == nToken) { m_vecLayoutListeners.erase(it); return; }   // 20261020 ZJH 摘掉就走
    }
}

// 20261015 ZJH 取此刻的结果区清单
QVector<ExposeItem> LineResultHub::layout() const {
    QMutexLocker locker(&m_mutex);   // 20261015 ZJH 锁内拷贝
    return m_vecLayout;              // 20261015 ZJH 交回
}

// 20261015 ZJH 加一个收件人（弱持有、去重）
void LineResultHub::addInbox(const std::shared_ptr<LineResultInbox>& pInbox) {
    if (!pInbox) return;             // 20261015 ZJH 空的不收
    QMutexLocker locker(&m_mutex);   // 20261015 ZJH 收件人表归锁
    for (const std::weak_ptr<LineResultInbox>& w : m_vecInboxes) {   // 20261015 ZJH 同一个只记一次
        if (w.lock() == pInbox) return;   // 20261015 ZJH 已经在了
    }
    m_vecInboxes.push_back(pInbox);   // 20261015 ZJH 弱持有：收件人先没了就自然跳过
}

// 20261015 ZJH 设单次完成回调
void LineResultHub::setSingleDone(SingleDoneFn fn) {
    QMutexLocker locker(&m_mutex);   // 20261015 ZJH 回调归锁（锁外调用前拷一份）
    m_fnSingleDone = std::move(fn);  // 20261015 ZJH 换上
}

// 20261015 ZJH 开单次作业：记下作业号、配方号、参与工位，清掉已到
void LineResultHub::beginSingle(quint32 nJobId, qint32 nRecipeNo, const QStringList& lstParticipants, const LineJobTag& tag) {
    QMutexLocker locker(&m_mutex);        // 20261015 ZJH 与 onRecord 互斥
    m_tag = tag;                          // 20261020 ZJH Q15a：单次作业的标签
    m_nJobStartMs = QDateTime::currentMSecsSinceEpoch();   // 20261020 ZJH Q15a：单次作业开始的墙钟
    m_eKind = JobKind::Single;            // 20261015 ZJH 单次作业
    m_nJobId = nJobId;                    // 20261015 ZJH 作业号
    m_nRecipeNo = nRecipeNo;              // 20261015 ZJH 配方号
    m_lstParticipants = lstParticipants;  // 20261015 ZJH 参与工位
    m_mapArrived.clear();                 // 20261015 ZJH 之前的作废
}

// 20261015 ZJH 开连续作业：记下作业号、配方号、参与工位
void LineResultHub::beginContinuous(quint32 nJobId, qint32 nRecipeNo, const QStringList& lstParticipants, const LineJobTag& tag) {
    QMutexLocker locker(&m_mutex);        // 20261015 ZJH 与 onRecord 互斥
    m_tag = tag;                          // 20261020 ZJH Q15a：连续作业的标签
    m_nJobStartMs = QDateTime::currentMSecsSinceEpoch();   // 20261020 ZJH Q15a：连续作业开始的墙钟
    m_eKind = JobKind::Continuous;        // 20261015 ZJH 连续作业
    m_nJobId = nJobId;                    // 20261015 ZJH 作业号
    m_nRecipeNo = nRecipeNo;              // 20261015 ZJH 配方号
    m_lstParticipants = lstParticipants;  // 20261015 ZJH 参与工位
    m_mapArrived.clear();                 // 20261015 ZJH 单次的残留作废
}

// 20261015 ZJH 结束当前作业（不出结果）
void LineResultHub::endJob() {
    QMutexLocker locker(&m_mutex);   // 20261015 ZJH 与 onRecord 互斥
    m_eKind = JobKind::None;         // 20261015 ZJH 没有作业：之后的记录不出结果
    m_nJobId = 0;                    // 20261015 ZJH 运行中作业号回 0
    m_lstParticipants.clear();       // 20261015 ZJH 清参与工位
    m_mapArrived.clear();            // 20261015 ZJH 没齐的单次作废
}

// 20261015 ZJH 单次没齐时按已到的补一条结果（中止 / 超时用）
bool LineResultHub::abortSingle(LineResultState eState) {
    LineResultRecord rec;   // 20261015 ZJH 补的那一条
    {
        QMutexLocker locker(&m_mutex);   // 20261015 ZJH 与 onRecord 互斥
        if (m_eKind != JobKind::Single) return false;   // 20261015 ZJH 没有在等的单次（已齐、已结束）
        rec = mergeSingleLocked(eState, QDateTime::currentMSecsSinceEpoch());   // 20261015 ZJH 按已到的并（没到的按 eState 算；20261020 ZJH 出结果墙钟在锁里取 = 中止那一刻）
        m_eKind = JobKind::None;           // 20261015 ZJH 这一单出过结果了：之后迟到的记录不再出
        m_mapArrived.clear();              // 20261015 ZJH 清已到
        deliverLocked(rec);                // 20261015 ZJH Q13d 评审 A-I1：分号与投收件箱在同一把锁里（号按序进箱）
    }
    notifySingleDone(rec);   // 20261015 ZJH 锁外调完成回调（接收方投回界面线程）
    return true;             // 20261015 ZJH 补过一条
}

// 20261015 ZJH 工位线程交来一条记录：单次收齐再并，连续直接出一条
void LineResultHub::onRecord(const RunRecord& rec) {
    LineResultRecord out;   // 20261015 ZJH 要交出去的那一条
    bool bSingle = false;   // 20261015 ZJH 是不是单次作业齐了
    {
        QMutexLocker locker(&m_mutex);   // 20261015 ZJH 与开关作业、改清单互斥
        // 20261020 ZJH Q15f-P1：这条记录交到汇集器的墙钟（连续：出结果的墙钟 = 计时的结束，同一个数）。
        // 评审 A-M1：在锁里取——与分结果号同在一把锁里，号序就是时序（多工位不会出现 8 号比 7 号早）
        const qint64 nNowMs = QDateTime::currentMSecsSinceEpoch();
        if (m_eKind == JobKind::None || !m_lstParticipants.contains(rec.strStation)) return;   // 20261015 ZJH 没有作业 / 不是参与工位
        if (m_eKind == JobKind::Single) {   // 20261015 ZJH 单次：每个工位只要第一条，齐了并一条
            if (m_mapArrived.contains(rec.strStation)) return;   // 20261015 ZJH 这个工位已到过（连续来源的第二帧）：不管
            Arrived a;                         // 20261015 ZJH 这个工位交来的
            a.eState = stateOfRecord(rec);     // 20261015 ZJH 状态
            a.bOk = rec.bOk;                   // 20261015 ZJH 判定
            a.vecValues = rec.vecExposed;      // 20261015 ZJH 开放结果值
            a.timing = timingOfRecord(rec, nNowMs);   // 20261020 ZJH Q15f-P1：这个工位这一件的计时（结束 = 它交来的那一刻）
            a.bMissed = rec.bMissed;                  // 20261021 ZJH HC13-P3：漏检（并出来的判定按 NG）
            m_mapArrived.insert(rec.strStation, a);   // 20261015 ZJH 记下
            for (const QString& s : m_lstParticipants) {   // 20261015 ZJH 都到了没有
                if (!m_mapArrived.contains(s)) return;   // 20261015 ZJH 还差：接着等
            }
            out = mergeSingleLocked(LineResultState::Completed, nNowMs);   // 20261015 ZJH 齐了：并（没有缺席的，第一个参数用不上；20261020 ZJH 出结果墙钟 = 最后一个工位交来那一刻）
            m_eKind = JobKind::None;   // 20261015 ZJH 这一单出过结果了
            m_mapArrived.clear();      // 20261015 ZJH 清已到
            bSingle = true;            // 20261015 ZJH 要调完成回调
        } else {   // 20261015 ZJH 连续：这一条就是一条结果
            out.nResultId = ++m_nLastResultId;          // 20261015 ZJH 分结果号
            out.nJobId = m_nJobId;                      // 20261015 ZJH 作业号
            out.nRecipeNo = m_nRecipeNo;                // 20261015 ZJH 配方号
            out.eState = stateOfRecord(rec);            // 20261015 ZJH 状态
            out.nJudge = out.eState == LineResultState::Completed ? (rec.bOk ? linejudge::kOk : linejudge::kNg) : linejudge::kUnknown;   // 20261015 ZJH 跑完了才有判定
            // 20261021 ZJH HC13-P3（评审 B-I2）：漏检记录状态照旧是「失败」（这一件确实没跑），但判定给 NG——PLC 按判定剔件，
            // 给「未知」的话现场 PLC 程序多半当成「没结果」再等，等不到就按它自己的超时处理，宁可剔掉一件好的、不放过一件没检的
            if (rec.bMissed) out.nJudge = linejudge::kNg;
            out.strStation = rec.strStation;            // 20261015 ZJH 出这条的工位
            out.nWallMs = nNowMs;                       // 20261015 ZJH 墙钟（20261020 ZJH Q15f-P1：与计时的结束同一个数）
            out.timing = timingOfRecord(rec, nNowMs);   // 20261020 ZJH Q15f-P1：这一件的计时（没有帧 = 没有）
            out.vecValues = arrangeLocked({{rec.strStation, rec.vecExposed}});   // 20261015 ZJH 按清单排（别的工位的项标志 0）
            out.strMeasId = m_tag.strMeasId;            // 20261020 ZJH Q15a：作业标签随结果
            out.strPartId = m_tag.strPartId;            // 20261020 ZJH 同上
            out.nJobStartMs = m_nJobStartMs;          // 20261020 ZJH 作业开始的墙钟
        }
        // 20261015 ZJH Q13d 评审 A-I1：原来出锁再投——两个工位线程交叉时 6 号先进箱、5 号后进：最近结果号倒退、出队顺序颠倒、
        // 自由运行把更新的那条丢掉。收件箱 deliver 按契约不阻塞（只拿它自己的短锁），锁序只有「汇集器 → 收件箱」一个方向
        deliverLocked(out);   // 20261015 ZJH 持锁投进各收件箱
    }
    if (bSingle) notifySingleDone(out);   // 20261015 ZJH 单次齐了：锁外调完成回调
}

// 20261015 ZJH 最近一条结果的号
quint32 LineResultHub::lastResultId() const {
    QMutexLocker locker(&m_mutex);   // 20261015 ZJH 锁内读
    return m_nLastResultId;          // 20261015 ZJH 交回
}

// 20261015 ZJH 此刻的作业号
quint32 LineResultHub::runningJobId() const {
    QMutexLocker locker(&m_mutex);   // 20261015 ZJH 锁内读
    return m_eKind == JobKind::None ? 0 : m_nJobId;   // 20261015 ZJH 没有作业 = 0（单次出过结果之后也是 0）
}

// 20261020 ZJH Q15a：此刻作业的标签（与作业号同一口径：没有作业 = 空）
LineJobTag LineResultHub::runningJobTag() const {
    QMutexLocker locker(&m_mutex);   // 20261020 ZJH 锁内读
    return m_eKind == JobKind::None ? LineJobTag() : m_tag;   // 20261020 ZJH 没有作业：空
}

// 20261015 ZJH 有没有单次作业在等记录
bool LineResultHub::singlePending() const {
    QMutexLocker locker(&m_mutex);        // 20261015 ZJH 锁内读
    return m_eKind == JobKind::Single;    // 20261015 ZJH 单次在等
}

// 20261015 ZJH 按清单顺序排值（调用方持锁）
QVector<ExposedValue> LineResultHub::arrangeLocked(const QHash<QString, QVector<ExposedValue>>& mapStations) const {
    QVector<ExposedValue> vec;           // 20261015 ZJH 按清单的顺序
    vec.reserve(m_vecLayout.size());     // 20261015 ZJH 先预留
    for (const ExposeItem& it : m_vecLayout) {   // 20261015 ZJH 清单逐项
        ExposedValue v;          // 20261015 ZJH 这一项（缺省标志 0 = 这条结果没算到）
        v.strName = it.strName;  // 20261015 ZJH 名字、节点、引用、类型、位号取清单的（PLC 按类型 + 位号对位）
        v.strNode = it.strNode;  // 20261015 ZJH 节点
        v.strRef = it.strRef;    // 20261015 ZJH 引用
        v.eType = it.eType;      // 20261015 ZJH 类型
        v.nSlot = it.nSlot;      // 20261015 ZJH 位号
        const auto itSt = mapStations.constFind(it.strStation);   // 20261015 ZJH 这一项所在工位交来的值
        if (itSt != mapStations.cend()) {   // 20261015 ZJH 这个工位在这条结果里
            for (const ExposedValue& got : itSt.value()) {   // 20261015 ZJH 按节点 + 引用认（同 Q13c 页面的口径）
                if (got.strNode == it.strNode && got.strRef == it.strRef) {   // 20261015 ZJH 节点与引用都对上：就是这一项
                    v.value = got.value;    // 20261015 ZJH 值
                    v.nFlags = got.nFlags;  // 20261015 ZJH 标志
                    break;                  // 20261015 ZJH 认到就停
                }
            }
        }
        vec.push_back(v);   // 20261015 ZJH 收下
    }
    return vec;   // 20261015 ZJH 交回
}

// 20261015 ZJH 把单次作业各工位交来的并成一条结果（调用方持锁）
LineResultRecord LineResultHub::mergeSingleLocked(LineResultState eMissing, qint64 nNowMs) {
    LineResultRecord rec;                       // 20261015 ZJH 并成的一条
    rec.nResultId = ++m_nLastResultId;          // 20261015 ZJH 分结果号
    rec.nJobId = m_nJobId;                      // 20261015 ZJH 作业号
    rec.nRecipeNo = m_nRecipeNo;                // 20261015 ZJH 配方号
    rec.nWallMs = nNowMs;                       // 20261015 ZJH 墙钟（20261020 ZJH Q15f 评审 A-M1 / A-M2：调用方在锁里取的那一个）
    rec.strMeasId = m_tag.strMeasId;            // 20261020 ZJH Q15a：作业标签随结果
    rec.strPartId = m_tag.strPartId;            // 20261020 ZJH 同上
    rec.nJobStartMs = m_nJobStartMs;          // 20261020 ZJH 作业开始的墙钟
    LineResultState eState = LineResultState::Completed;   // 20261015 ZJH 合起来的状态（取最差）
    bool bAllOk = true;                                    // 20261015 ZJH 各工位判定都 OK
    QHash<QString, QVector<ExposedValue>> mapValues;       // 20261015 ZJH 工位 → 值
    QVector<LineTiming> vecTimings;                        // 20261020 ZJH Q15f-P1：已到工位各自的计时
    bool bAnyMissed = false;                               // 20261021 ZJH HC13-P3：有工位交来的是漏检记录
    for (const QString& s : m_lstParticipants) {   // 20261015 ZJH 按参与工位逐个
        const auto it = m_mapArrived.constFind(s);   // 20261015 ZJH 它交来的
        if (it == m_mapArrived.cend()) {   // 20261015 ZJH 没到：按调用方给的状态算（超时 = 失败、中止 = 已中止）
            eState = worseOf(eState, eMissing);   // 20261015 ZJH 合起来的状态与缺席状态取更差
            bAllOk = false;   // 20261015 ZJH 没到的不算 OK
            continue;         // 20261015 ZJH 没有值可收，看下一个工位
        }
        eState = worseOf(eState, it.value().eState);   // 20261015 ZJH 取更差的
        bAllOk = bAllOk && it.value().bOk;             // 20261015 ZJH 判定与
        bAnyMissed = bAnyMissed || it.value().bMissed;  // 20261021 ZJH HC13-P3：漏检
        mapValues.insert(s, it.value().vecValues);     // 20261015 ZJH 它的值
        vecTimings.push_back(it.value().timing);       // 20261020 ZJH Q15f-P1：它的计时
    }
    // 20261020 ZJH Q15f-P1：开始取最早、结束取最晚、处理求和（没到的工位不算）；评审 B-I1 / B-I2：再按单次运行的口径
    // 把开始提前到作业开始、结束拉到出结果那一刻（取舍 F-l）
    rec.timing = singleJobTiming(mergeTimings(vecTimings), m_nJobStartMs, nNowMs);
    rec.eState = eState;   // 20261015 ZJH 状态
    rec.nJudge = eState == LineResultState::Completed ? (bAllOk ? linejudge::kOk : linejudge::kNg) : linejudge::kUnknown;   // 20261015 ZJH 都跑完了才有判定
    if (bAnyMissed) rec.nJudge = linejudge::kNg;   // 20261021 ZJH HC13-P3（评审 B-I2）：有工位漏检——判定按 NG（同连续那一路）
    rec.vecValues = arrangeLocked(mapValues);   // 20261015 ZJH 按清单排
    m_nLastSingleId = rec.nResultId;   // 20261015 ZJH Q13d 评审 A-M1：记下这一单的号
    m_eLastSingle = rec.eState;        // 20261015 ZJH 与状态
    return rec;   // 20261015 ZJH 交回
}

// 20261015 ZJH 把一条结果投给每个还活着的收件人
void LineResultHub::deliverLocked(const LineResultRecord& rec) {
    // 20261015 ZJH Q13d 评审 A-I1：调用方持着 m_mutex——分号到进箱不被别的工位线程插队
    for (auto it = m_vecInboxes.begin(); it != m_vecInboxes.end();) {   // 20261015 ZJH 逐个升成强引用；没了的顺手清掉
        if (std::shared_ptr<LineResultInbox> p = it->lock()) {   // 20261015 ZJH 还活着
            p->deliver(rec);   // 20261015 ZJH 交（收件人只拿自己的短锁、不回调汇集器）
            ++it;   // 20261015 ZJH 交完看下一个
        } else {   // 20261015 ZJH 弱引用升不起来：收件人已销毁
            it = m_vecInboxes.erase(it);   // 20261015 ZJH 收件人先没了：清掉
        }
    }
}

// 20261015 ZJH 锁外调单次完成回调
void LineResultHub::notifySingleDone(const LineResultRecord& rec) {
    SingleDoneFn fnDone;   // 20261015 ZJH 单次完成回调
    {
        QMutexLocker locker(&m_mutex);   // 20261015 ZJH 回调归锁：拷一份
        fnDone = m_fnSingleDone;   // 20261015 ZJH 锁内拷一份，出锁再调
    }
    if (fnDone) fnDone(rec);   // 20261015 ZJH 锁外调（接收方投回界面线程；回调里可能回头调汇集器）
}

// 20261015 ZJH 最近一单单次结果的号与状态
LineResultState LineResultHub::lastSingle(quint32* pResultId) const {
    QMutexLocker locker(&m_mutex);   // 20261015 ZJH 锁内读
    if (pResultId) *pResultId = m_nLastSingleId;   // 20261015 ZJH 号
    return m_eLastSingle;   // 20261015 ZJH 状态
}

// 20261015 ZJH 算结果区清单：方案里核对没问题的开放结果
QVector<ExposeItem> resultLayoutOf(const Solution& sol, const ToolRegistry& registry, QStringList* pDropped) {
    const QVector<ExposeItem> vecAll = collectExposes(sol);   // 20261015 ZJH 全方案开放项（参数、结果都在：核对撞名要全量）
    QSet<int> setBad;   // 20261015 ZJH 有问题的项的下标
    QHash<int, QString> mapWhy;   // 20261015 ZJH 下标 → 第一条原因
    for (const ExposeProblem& p : checkExposes(sol, vecAll, &registry)) {   // 20261015 ZJH 核对
        setBad.insert(p.nIndex);   // 20261015 ZJH 记下有问题
        if (!mapWhy.contains(p.nIndex)) mapWhy.insert(p.nIndex, p.strWhy);   // 20261015 ZJH 只留第一条原因
    }
    QVector<ExposeItem> vec;   // 20261015 ZJH 结果区清单
    for (int i = 0; i < vecAll.size(); ++i) {   // 20261015 ZJH 逐项
        const ExposeItem& it = vecAll[i];   // 20261015 ZJH 这一项
        if (it.eKind != ExposeKind::Result) continue;   // 20261015 ZJH 只要结果
        if (setBad.contains(i)) {   // 20261015 ZJH 有问题：不进结果区，原因交给调用方报警
            if (pDropped) *pDropped << QStringLiteral("%1：%2").arg(it.strName, mapWhy.value(i));   // i18n: skip（拼名字与已翻译的原因）
            continue;   // 20261015 ZJH 跳过这一项
        }
        vec.push_back(it);   // 20261015 ZJH 收下
    }
    return vec;   // 20261015 ZJH 交回
}

}   // namespace quartz::vision
