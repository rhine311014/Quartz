// 20261015 ZJH Q13a-T4 产线控制块（设计 docs/superpowers/specs/2026-10-15-quartz-q13a-line-runtime-design.md §4）
#include "LineControlBlock.h"

#include "Logger.h"   // 20261015 ZJH QZ_LOGx

#include <QCoreApplication>
#include <QThread>

#include <algorithm>
#include <deque>

namespace quartz::vision {

// 20261015 ZJH Q13d-T5：结果收件箱（汇集器在工位线程上投、轮询线程取）。出队模式：有界 FIFO，满了丢最旧、丢弃数加 1；
// 自由运行：只留最新一条（中间来得太快的被覆盖，丢弃数不计——照 MERLIC）。最近结果号两种模式都记
class LineControlBlock::ResultQueue : public LineResultInbox {
public:
    ResultQueue(bool bDequeue, int nCapacity) : m_bDequeue(bDequeue), m_nCapacity(std::max(1, nCapacity)) {}   // 20261015 ZJH 容量至少 1
    // 20261015 ZJH 收一条结果（汇集器持着它自己的锁调，这里只拿本箱的短锁、不回调）
    void deliver(const LineResultRecord& rec) override {
        QMutexLocker lock(&m_mutex);     // 20261015 ZJH 与轮询线程互斥
        // 20261015 ZJH Q13d 评审 A-I1 兜底：号比已收过的小 = 投递乱了序（汇集器已改成锁内投，这里再挡一层）——最近结果号不倒退
        const bool bOlder = m_nLastId != 0 && rec.nResultId < m_nLastId;
        if (!bOlder) m_nLastId = rec.nResultId;   // 20261015 ZJH 最近结果号
        if (!m_bDequeue) {               // 20261015 ZJH 自由运行：只留最新
            if (bOlder) return;          // 20261015 ZJH 更旧的不盖掉更新的
            m_optLatest = rec;           // 20261015 ZJH 盖掉还没写的那条，只留最新
            return;                      // 20261015 ZJH 自由运行到此为止
        }
        m_deque.push_back(rec);   // 20261015 ZJH 出队模式：进队
        while (static_cast<int>(m_deque.size()) > m_nCapacity) {   // 20261015 ZJH 满了：丢最旧（也就是下一条该出队的）
            m_deque.pop_front();   // 20261015 ZJH 丢队头（最旧）
            ++m_nDropped;          // 20261015 ZJH 丢弃数加 1（报给 PLC）
        }
    }
    bool popOldest(LineResultRecord* pOut) {   // 20261015 ZJH 出队模式：取最旧的一条（没有返回假）
        QMutexLocker lock(&m_mutex);   // 20261015 ZJH 与工位线程的 deliver 互斥
        if (m_deque.empty()) return false;   // 20261015 ZJH 队空：没得取
        *pOut = std::move(m_deque.front());  // 20261015 ZJH 队头移给调用方
        m_deque.pop_front();                 // 20261015 ZJH 出队
        return true;                         // 20261015 ZJH 取到了
    }
    void pushFront(const LineResultRecord& rec) {   // 20261015 ZJH Q13d 评审 A-I3：出队写不进结果区、放弃时放回队头（下一次出队还是它；满了丢最旧照常计数）
        QMutexLocker lock(&m_mutex);   // 20261015 ZJH 与工位线程的 deliver 互斥
        m_deque.push_front(rec);       // 20261015 ZJH 放回队头
        while (static_cast<int>(m_deque.size()) > m_nCapacity) {   // 20261015 ZJH 放回后超容量：丢最旧（就是它自己——它本来就是最旧的）
            m_deque.pop_front();   // 20261015 ZJH 丢队头
            ++m_nDropped;          // 20261015 ZJH 丢弃数加 1
        }
    }
    bool takeLatest(LineResultRecord* pOut) {   // 20261015 ZJH 自由运行：取最新一条（取走；没有新的返回假）
        QMutexLocker lock(&m_mutex);   // 20261015 ZJH 与工位线程的 deliver 互斥
        if (!m_optLatest) return false;      // 20261015 ZJH 没有新来的
        *pOut = std::move(*m_optLatest);     // 20261015 ZJH 移给调用方
        m_optLatest.reset();                 // 20261015 ZJH 取走后清空（下一条新的才会再有）
        return true;                         // 20261015 ZJH 取到了
    }
    void restoreLatest(const LineResultRecord& rec) {   // 20261015 ZJH 自由运行：没写成的放回去（这期间没来新的才放）
        QMutexLocker lock(&m_mutex);   // 20261015 ZJH 与工位线程的 deliver 互斥
        if (!m_optLatest) m_optLatest = rec;   // 20261015 ZJH 期间来了更新的一条就不放回（它会接着写）
    }
    void snapshot(quint32* pLastId, quint32* pDropped, int* pQueued) const {   // 20261015 ZJH 状态块要的三个数
        QMutexLocker lock(&m_mutex);   // 20261015 ZJH 三个数同一把锁里读，彼此一致
        *pLastId = m_nLastId;          // 20261015 ZJH 最近结果号
        *pDropped = m_nDropped;        // 20261015 ZJH 丢弃数
        *pQueued = static_cast<int>(m_deque.size());   // 20261015 ZJH 队里还有几条
    }

private:
    mutable QMutex m_mutex;                       // 20261015 ZJH 护下面全部
    bool           m_bDequeue;                    // 20261015 ZJH 出队模式
    int            m_nCapacity;                   // 20261015 ZJH 队列容量
    std::deque<LineResultRecord> m_deque;         // 20261015 ZJH 出队模式的队列
    std::optional<LineResultRecord> m_optLatest;  // 20261015 ZJH 自由运行的最新一条（还没写）
    quint32        m_nLastId = 0;                 // 20261015 ZJH 最近结果号
    quint32        m_nDropped = 0;                // 20261015 ZJH 丢弃数
};

namespace {

constexpr std::size_t kMaxErrors = 16;   // 20261015 ZJH 错误队列上限（满了丢最旧）
constexpr int kSleepSliceMs = 10;        // 20261015 ZJH 轮询间隔按片睡（停得及时）

// 20261015 ZJH 32 位整数写进两个字（低字在前，同装配 PLC 通用映射）
void putI32(QVector<quint16>* pWords, int nOff, qint32 nValue) {
    if (!pWords || nOff < 0 || nOff + 1 >= pWords->size()) return;   // 20261015 ZJH 越界什么都不做
    const quint32 nU = static_cast<quint32>(nValue);                  // 20261015 ZJH 按位转无符号
    (*pWords)[nOff] = static_cast<quint16>(nU & 0xFFFFu);             // 20261015 ZJH 低字
    (*pWords)[nOff + 1] = static_cast<quint16>(nU >> 16);             // 20261015 ZJH 高字
}

// 20261015 ZJH 两个字读成 32 位整数（低字在前）；越界返回 0
qint32 getI32(const QVector<quint16>& vecWords, int nOff) {
    if (nOff < 0 || nOff + 1 >= vecWords.size()) return 0;  // 20261031 ZJH 越界：缺字时按 0 处理
    // 20261031 ZJH 低字在前拼回 32 位无符号
    const quint32 nU = static_cast<quint32>(vecWords.at(nOff)) | (static_cast<quint32>(vecWords.at(nOff + 1)) << 16);
    return static_cast<qint32>(nU);   // 20261015 ZJH 按位转回有符号
}

}   // namespace

// 20261031 ZJH 构造：记下读写通道、基址，钳好轮询与心跳周期，建缺省结果收件箱
LineControlBlock::LineControlBlock(align::IBvWordIo* pIo, int nBase, int nPollMs, int nHeartbeatMs, ExecuteFn fnExecute)
    : m_pIo(pIo),
      m_nBase(nBase),
      m_nPollMs(std::clamp(nPollMs, 5, 1000)),            // 20261015 ZJH 轮询周期钳到 [5, 1000] ms
      m_nHeartbeatMs(std::clamp(nHeartbeatMs, 100, 10000)),   // 20261015 ZJH 心跳周期钳到 [100, 10000] ms
      m_fnExecute(std::move(fnExecute)),   // 20261015 ZJH 命令执行器（接管所有权）
      m_pQueue(std::make_shared<ResultQueue>(true, 10)) {}   // 20261015 ZJH Q13d-T5：缺省出队模式、容量 10（setResultOptions 换）

// 20261031 ZJH 析构：先停轮询线程再释放成员
LineControlBlock::~LineControlBlock() {
    stop();   // 20261015 ZJH 线程不能带着悬空的 this 跑
}

// 20261031 ZJH 单笔最多读写的字数，组合根拿它核对通道上限够不够
int LineControlBlock::requestWords() {
    return std::max(lcbmap::kReadWords, lcbmap::kWriteWords);   // 20261015 ZJH 一次读 4 个、一次写 20 个（结果区、迭代参数区按通道上限分笔）
}

// 20261015 ZJH Q13d-T5：换结果区配置，并按新模式 / 容量重建收件箱
void LineControlBlock::setResultOptions(const LineResultOptions& opt) {
    m_opt = opt;   // 20261015 ZJH start 之前设（轮询线程还没起）
    m_pQueue = std::make_shared<ResultQueue>(opt.bDequeue, opt.nCapacity);   // 20261015 ZJH 换一个收件箱（组合根之后再挂到汇集器上）
}

// 20261015 ZJH Q13d-T5：交出收件箱给组合根挂到汇集器
std::shared_ptr<LineResultInbox> LineControlBlock::resultInbox() const {
    return m_pQueue;   // 20261015 ZJH 交出共享指针（汇集器弱持有）
}

// 20261015 ZJH Q13d-T5：按通道单帧上限分笔写一串字（结果区用）
bool LineControlBlock::writeWordsChunked(int nAddr, const QVector<quint16>& vecWords) {
    const int nChunk = m_opt.nMaxWordsPerRequest > 0 ? m_opt.nMaxWordsPerRequest : 120;   // 20261015 ZJH 一笔几个字（没给按 Modbus 的量级）
    for (int nOff = 0; nOff < vecWords.size(); nOff += nChunk) {   // 20261015 ZJH 一笔一笔写
        const QVector<quint16> part = vecWords.mid(nOff, nChunk);   // 20261015 ZJH 这一笔
        align::BvIoError eErr = align::BvIoError::None;   // 20261015 ZJH 通道报的错误种类（这里只要成败）
        QString strMsg;                                   // 20261015 ZJH 通道报的错误文字（记日志用）
        if (!m_pIo->writeWords(nAddr + nOff, part, &eErr, &strMsg)) {   // 20261015 ZJH 失败：记区读写失败、交回假
            noteAreaIo(false, strMsg);   // 20261015 ZJH 记一次区读写失败（限频写日志）
            return false;                // 20261015 ZJH 后面几笔不再写
        }
    }
    noteAreaIo(true);   // 20261015 ZJH 成了：复位日志限频
    return true;   // 20261015 ZJH 全写出去了
}

// 20261015 ZJH Q13d-T5：按通道单帧上限分笔读一串字（迭代参数区用）
bool LineControlBlock::readWordsChunked(int nAddr, int nCount, QVector<quint16>* pOut) {
    const int nChunk = m_opt.nMaxWordsPerRequest > 0 ? m_opt.nMaxWordsPerRequest : 120;   // 20261015 ZJH 一笔几个字
    pOut->clear();   // 20261015 ZJH 从空开始接
    for (int nOff = 0; nOff < nCount; nOff += nChunk) {   // 20261015 ZJH 一笔一笔读
        const int n = std::min(nChunk, nCount - nOff);    // 20261015 ZJH 这一笔几个
        QVector<quint16> part;                            // 20261015 ZJH 这一笔读回的字
        align::BvIoError eErr = align::BvIoError::None;   // 20261015 ZJH 通道报的错误种类（这里只要成败）
        QString strMsg;                                   // 20261015 ZJH 通道报的错误文字（记日志用）
        if (!m_pIo->readWords(nAddr + nOff, n, &part, &eErr, &strMsg) || part.size() < n) {   // 20261015 ZJH 失败或少了
            noteAreaIo(false, strMsg);   // 20261015 ZJH 记一次区读写失败（限频写日志）
            return false;                // 20261015 ZJH 读不齐就整体算失败
        }
        *pOut += part;   // 20261015 ZJH 接上
    }
    noteAreaIo(true);   // 20261015 ZJH 成了：复位日志限频
    return true;   // 20261015 ZJH 读齐了
}

// 20261015 ZJH Q13d 评审 A-I3：记区读写成败；连续失败只记第一条日志
void LineControlBlock::noteAreaIo(bool bOk, const QString& strMsg) {
    if (bOk) {   // 20261015 ZJH 这次成了
        m_bAreaFailLogged = false;   // 20261015 ZJH 成了一次：下一串失败再记
        return;                      // 20261015 ZJH 成功不记日志
    }
    if (m_bAreaFailLogged) return;   // 20261015 ZJH 这一串已经记过：不刷屏（20 ms 一拍就是每秒 50 条）
    m_bAreaFailLogged = true;        // 20261015 ZJH 标记这一串已记
    // 20261015 ZJH 写一条告警：带基址、整块跨度与通道报的原因
    QZ_LOGW("产线控制块", QStringLiteral("结果区 / 迭代参数区读写失败（基址 %1，跨度 %2 个字；区尾可能超出 PLC 的寄存器范围）：%3")
                            .arg(m_nBase).arg(m_opt.layout.span()).arg(strMsg));   // i18n: skip（日志）
}

// 20261015 ZJH Q13d 评审 A-I3：迭代参数区连续读不到多久就放弃
int LineControlBlock::areaGiveUpMs() const {
    return std::max(1000, 3 * m_nPollMs);   // 20261015 ZJH 至少重来两三拍，又不至于让 PLC 等太久
}

// 20261015 ZJH Q13d-T5：把一条结果写进结果区
bool LineControlBlock::writeResultArea(const LineResultRecord& rec) {
    const QVector<quint16> vec = m_opt.layout.encodeResult(rec);   // 20261015 ZJH 编码
    const int nArea = m_nBase + LineControlLayout::kResultArea;    // 20261015 ZJH 结果区起点
    // 20261015 ZJH 先写值段、最后写记录头：PLC 看到结果号变了时值已就位（分笔写时中途读到的也只是旧记录头 + 部分新值）
    if (vec.size() > LineControlLayout::kHeaderWords && !writeWordsChunked(nArea + LineControlLayout::kHeaderWords, vec.mid(LineControlLayout::kHeaderWords))) return false;
    return writeWordsChunked(nArea, vec.mid(0, LineControlLayout::kHeaderWords));   // 20261015 ZJH 记录头
}

// 20261015 ZJH Q13d-T5：命令做完了，进「已完成」等 PLC 清 Req
void LineControlBlock::finishDone(int nReq) {
    m_phase = Phase::Done;   // 20261015 ZJH 已完成
    if (nReq == 0) {         // 20261015 ZJH PLC 早就清了 Req：同一拍收尾
        m_nAck = 0;              // 20261015 ZJH 回显清 0
        m_phase = Phase::Idle;   // 20261015 ZJH 直接回空闲
    }
}

// 20261015 ZJH Q13d-T5：结果出队推进一拍（取最旧的写进结果区，或队空等到超时报警告）
void LineControlBlock::stepDequeue(int nReq) {
    // 20261015 ZJH 等的期间 PLC 改了命令码 = 违反握手，不理（记一次）
    if (nReq != 0 && nReq != m_nAck && !m_bViolationLogged) {
        QZ_LOGW("产线控制块", QStringLiteral("结果出队还在等，PLC 又写了 %1（违反握手）：不理").arg(nReq));   // 20261015 ZJH 记一条违反握手的告警
        m_bViolationLogged = true;   // 20261015 ZJH 这条命令只记一次
    }
    if (!m_optDequeued) {   // 20261015 ZJH 手上没有：从队里取最旧的
        LineResultRecord rec;   // 20261015 ZJH 接出队的那一条
        if (m_pQueue->popOldest(&rec)) m_optDequeued = std::move(rec);   // 20261015 ZJH 取到了就拿在手上（写成之前不丢）
    }
    if (m_optDequeued) {   // 20261015 ZJH 有一条：写进结果区
        if (!writeResultArea(*m_optDequeued)) {   // 20261015 ZJH 写失败：留着，下一拍重写（不丢）
            // 20261015 ZJH Q13d 评审 A-I3：一直写不进时出队超时同样管——到点放回队头（下一次出队还是它）、报 0x2801、命令完成；
            // 原来永远停在出队相，PLC 之后发什么都不理
            if (m_dequeueClock.elapsed() >= m_opt.nDequeueTimeoutMs) {   // 20261015 ZJH 写了一整个出队超时还没写成：放弃这次出队
                m_pQueue->pushFront(*m_optDequeued);   // 20261015 ZJH 放回队头，下次出队还是它
                m_optDequeued.reset();                 // 20261015 ZJH 手上清空
                {   // 20261015 ZJH 错误队列归 m_mutex，锁只罩这一句
                    QMutexLocker lock(&m_mutex);   // 20261015 ZJH 与界面线程读状态互斥
                    pushErrorLocked(linecode::kAreaIoFailed, static_cast<int>(LineCommand::DequeueResult));   // 20261015 ZJH 报 0x2801（区读写失败），原因 = 出队命令
                }
                finishDone(nReq);   // 20261015 ZJH 命令按完成收尾，PLC 可以发下一条
            }
            return;   // 20261015 ZJH 没到超时：保持出队相，下一拍重写
        }
        m_optDequeued.reset();   // 20261015 ZJH 写成了
        finishDone(nReq);        // 20261015 ZJH 命令完成
        return;                  // 20261015 ZJH 这一拍出队做完
    }
    if (m_dequeueClock.elapsed() >= m_opt.nDequeueTimeoutMs) {   // 20261015 ZJH 队空等到超时：回警告，结果区不动
        {   // 20261015 ZJH 错误队列归 m_mutex，锁只罩这一句
            QMutexLocker lock(&m_mutex);   // 20261015 ZJH 与界面线程读状态互斥
            pushErrorLocked(linecode::kNoResult, static_cast<int>(LineCommand::DequeueResult));   // 20261015 ZJH 报 0x4409（没有结果），原因 = 出队命令
        }
        finishDone(nReq);   // 20261015 ZJH 命令按完成收尾
    }
}

// 20261031 ZJH 起轮询线程：已在跑则报错返回假，否则清错误队列、标记已起
bool LineControlBlock::start(QString* pErr) {
    if (m_thread.joinable()) {  // 20261031 ZJH 线程还在：不许重复起
        if (pErr) *pErr = QCoreApplication::translate("LineControlBlock", "产线控制块已经在跑");  // 20261031 ZJH 告诉调用方为什么没起
        return false;          // 20261031 ZJH 没起成
    }
    m_bStop.store(false);      // 20261015 ZJH 复位停止旗
    m_phase = Phase::Init;     // 20261015 ZJH 第一拍先看命令码是不是 0（线程还没起，这里独占）
    m_bLinkWasLost = false;    // 20261031 ZJH 新的一轮：断开标记清掉
    {
        // 20261015 ZJH Q13a 评审 B-I1：错误队列在这里清（照 MERLIC：插件启动时错误码置 1），不在第一拍清——
        // PLC 晚上电时第一拍要等它上线才走，期间报的自发错误（开机装配失败）原来会被第一拍抹掉
        QMutexLocker lock(&m_mutex);
        m_dequeErr.clear();    // 20261031 ZJH 上一轮没确认的错误全清
        m_bStarted = true;     // 20261031 ZJH 已起：错误码从未启动转为无错误
    }
    m_vecLastWritten.clear();  // 20261015 ZJH 第一次写一定写
    // 20261031 ZJH 起轮询线程：每拍走一次状态机，然后按片睡到下一拍
    m_thread = std::thread([this] {
        // 20261015 ZJH 轮询：一拍一状态机，异常不外泄（线程里抛出去是进程崩溃）
        while (!m_bStop.load()) {
            try {  // 20261031 ZJH 一拍里的异常就地吞掉，只记日志
                pollOnce();  // 20261031 ZJH 走一拍命令握手状态机
            } catch (...) {  // 20261031 ZJH 任何异常：记告警，下一拍照常
                QZ_LOGW("产线控制块", QStringLiteral("一拍抛异常（基址 %1）").arg(m_nBase));  // 20261031 ZJH 带上基址，便于区分多个控制块
            }
            // 20261015 ZJH 按片睡：停的时候最多等一片
            for (int nSlept = 0; nSlept < m_nPollMs && !m_bStop.load(); nSlept += kSleepSliceMs) {
                // 20261031 ZJH 睡一片，最后一片按剩余时间睡
                QThread::msleep(static_cast<unsigned long>(std::min(kSleepSliceMs, m_nPollMs - nSlept)));
            }
        }
    });
    return true;  // 20261031 ZJH 起成了
}

// 20261031 ZJH 停轮询线程，并尽力给 PLC 写一次停机状态（幂等）
void LineControlBlock::stop() {
    m_bStop.store(true);                         // 20261015 ZJH 停止旗
    if (m_thread.joinable()) m_thread.join();    // 20261015 ZJH 等线程退出（幂等）
    bool bStarted = false;                       // 20261015 ZJH 起过没有（没起过不写）
    {
        QMutexLocker lock(&m_mutex);             // 20261031 ZJH m_bStarted 归 m_mutex 管
        bStarted = m_bStarted;                   // 20261031 ZJH 拷出来锁外判断
        m_bStarted = false;                      // 20261015 ZJH 第二次 stop 不重写
    }
    m_bInFlight.store(false);                    // 20261031 ZJH 线程已停：不再有在执行的命令
    if (!bStarted || !m_pIo) return;             // 20261031 ZJH 没起过或没接通道：不写停机状态
    // 20261015 ZJH 写一次停机状态（尽力：写不出去只记日志）——PLC 看到状态码 2、心跳 0，知道视觉走了
    LineStatusSnapshot st;
    {
        QMutexLocker lock(&m_mutex);  // 20261031 ZJH 状态快照归 m_mutex 管
        st = m_status;           // 20261015 ZJH 配方号照报
    }
    st.nStateCode = lineStateCode(LineState::Halted, false);   // 20261015 ZJH 2
    st.nBits = 0;                                               // 20261015 ZJH 状态位全灭
    // 20261031 ZJH 拼停机状态块：回显 0、心跳 0
    const QVector<quint16> vec = composeBlock(0, st.nStateCode, st.nBits, 0);
    align::BvIoError eErr = align::BvIoError::None;             // 20261031 ZJH 通道报的错误种类（这里只要成败）
    QString strMsg;  // 20261031 ZJH 通道报的错误文字（记日志用）
    if (!m_pIo->writeWords(m_nBase + lcbmap::kWriteBase, vec, &eErr, &strMsg)) {  // 20261031 ZJH 写不出去：只记日志，不重试
        QZ_LOGW("产线控制块", QStringLiteral("退出时写停机状态失败：%1").arg(strMsg));            // 20261031 ZJH 退出时的失败只留痕
    }
}

// 20261031 ZJH 运行时把最新产线状态交过来，轮询线程下一拍写给 PLC
void LineControlBlock::setStatus(const LineStatusSnapshot& st) {
    QMutexLocker lock(&m_mutex);  // 20261031 ZJH 与轮询线程读状态互斥
    m_status = st;   // 20261015 ZJH 下一拍写（变了才写）
}

// 20261031 ZJH 运行时报一个自发错误（不是某条命令引起的），进错误队列
void LineControlBlock::raiseError(quint32 nCode) {
    QMutexLocker lock(&m_mutex);  // 20261031 ZJH 错误队列归 m_mutex 管
    pushErrorLocked(nCode, 0);   // 20261015 ZJH 自发错误：原因命令码 0（MERLIC NoCommand）
}

// 20261031 ZJH 最近一次读写失败的原因文字，界面提示用
QString LineControlBlock::linkError() const {
    QMutexLocker lock(&m_mutex);  // 20261031 ZJH 与轮询线程写入互斥
    return m_strLinkErr;          // 20261031 ZJH 拷一份交回
}

// 20261031 ZJH 此刻给 PLC 显示的错误码：没起、无错误或最旧未确认的那条
quint32 LineControlBlock::shownErrorCode() const {
    QMutexLocker lock(&m_mutex);  // 20261031 ZJH 错误队列归 m_mutex 管
    if (!m_bStarted) return linecode::kNotStarted;              // 20261015 ZJH 没起：0
    if (m_dequeErr.empty()) return linecode::kNoError;          // 20261015 ZJH 没有错误：1
    return m_dequeErr.front().nCode;                             // 20261015 ZJH 显示最旧那条未确认的
}

// 20261031 ZJH 还没确认的错误条数
int LineControlBlock::pendingErrors() const {
    QMutexLocker lock(&m_mutex);  // 20261031 ZJH 错误队列归 m_mutex 管
    return static_cast<int>(m_dequeErr.size());  // 20261031 ZJH 队列长度即未确认条数
}

// 20261031 ZJH 推一条错误进队（调用方已持 m_mutex），满了丢最旧
void LineControlBlock::pushErrorLocked(quint32 nCode, int nCause) {
    // 20261015 ZJH 照 MERLIC：前一个没确认时新错误排队、不覆盖；满了丢最旧并留痕
    if (m_dequeErr.size() >= kMaxErrors) {
        // 20261031 ZJH 记下被丢掉的那条错误码，便于追查
        QZ_LOGW("产线控制块", QStringLiteral("错误队列满（%1 条没确认）：丢掉最旧的 0x%2").arg(kMaxErrors).arg(m_dequeErr.front().nCode, 0, 16));
        m_dequeErr.pop_front();  // 20261031 ZJH 丢掉最旧的
    }
    m_dequeErr.push_back(ErrItem{nCode, nCause});  // 20261031 ZJH 新错误排在队尾，等 PLC 逐条确认
}

// 20261031 ZJH 记通道通断：通了复位日志限频，断了记原因并只在由通转断时记日志
void LineControlBlock::setLink(bool bOk, const QString& strMsg) {
    const bool bWas = m_bLinkOk.exchange(bOk);   // 20261015 ZJH 上一拍通不通
    if (bOk) {  // 20261031 ZJH 这一次读写成功
        m_nLinkFailLogged = 0;                   // 20261015 ZJH 通了：下次断开再记
        return;  // 20261031 ZJH 成功不记日志
    }
    {
        QMutexLocker lock(&m_mutex);             // 20261031 ZJH 失败原因归 m_mutex 管
        m_strLinkErr = strMsg;                   // 20261015 ZJH 界面 tooltip 用
    }
    // 20261015 ZJH 只在由通转断（或从没通过的第一次）记一条：PLC 掉线时每拍一条会刷屏
    if (bWas || m_nLinkFailLogged == 0) {
        QZ_LOGW("产线控制块", QStringLiteral("读写失败（基址 %1）：%2").arg(m_nBase).arg(strMsg));  // 20261031 ZJH 带基址与通道报的原因
        ++m_nLinkFailLogged;  // 20261031 ZJH 记过一条，持续断开不再刷屏
    }
}

// 20261031 ZJH 拼要写给 PLC 的状态块：回显、状态码、状态位、错误、心跳、版本、配方与结果计数
QVector<quint16> LineControlBlock::composeBlock(int nAck, int nState, quint16 nBits, quint16 nHeartbeat) {
    QVector<quint16> vec(lcbmap::kWriteWords, 0);   // 20261015 ZJH B+10..29（Q13d 起 20 个字）
    ErrItem shown;                                   // 20261015 ZJH 显示的错误
    LineStatusSnapshot st;                           // 20261015 ZJH 配方号
    {
        QMutexLocker lock(&m_mutex);                 // 20261031 ZJH 错误队列与状态快照归 m_mutex 管
        // 20261031 ZJH 显示的错误：队空时按起没起报无错误或未启动，否则报最旧那条
        shown = m_dequeErr.empty() ? ErrItem{m_bStarted ? linecode::kNoError : linecode::kNotStarted, 0} : m_dequeErr.front();
        st = m_status;                      // 20261031 ZJH 拷出配方号等状态
    }
    constexpr int b = lcbmap::kWriteBase;   // 20261015 ZJH 相对状态块起点的偏移
    vec[lcbmap::kAck - b] = static_cast<quint16>(nAck);  // 20261031 ZJH 命令回显
    vec[lcbmap::kState - b] = static_cast<quint16>(nState);  // 20261031 ZJH MERLIC 状态码
    vec[lcbmap::kBits - b] = nBits;                      // 20261031 ZJH 自定义状态位字
    vec[lcbmap::kErrCause - b] = static_cast<quint16>(shown.nCause);  // 20261031 ZJH 错误原因：引起错误的命令码
    putI32(&vec, lcbmap::kErrCode - b, static_cast<qint32>(shown.nCode));  // 20261031 ZJH 错误码（2 个字）
    vec[lcbmap::kHeartbeat - b] = nHeartbeat;            // 20261031 ZJH 心跳计数
    vec[lcbmap::kVersion - b] = lcbmap::kBlockVersion;   // 20261031 ZJH 状态块布局版本，PLC 据此核对
    putI32(&vec, lcbmap::kRecipeNo - b, st.nRecipeNo);   // 20261031 ZJH 当前配方号（2 个字）
    putI32(&vec, lcbmap::kRecipeCount - b, st.nRecipeCount);  // 20261031 ZJH 配方总数（2 个字）
    // 20261015 ZJH Q13d：作业号、最近结果号、丢弃数、队列条数
    quint32 nLastId = 0;     // 20261015 ZJH 收件箱里最近的结果号
    quint32 nDropped = 0;    // 20261015 ZJH 丢弃数
    int nQueued = 0;         // 20261015 ZJH 队列条数
    m_pQueue->snapshot(&nLastId, &nDropped, &nQueued);   // 20261015 ZJH 从收件箱一次取齐三个数
    putI32(&vec, lcbmap::kJobId - b, static_cast<qint32>(st.nRunningJobId));   // 20261015 ZJH 运行中作业号（2 个字）
    // 20261015 ZJH 出队模式：最新出的结果（PLC 据此知道有新结果、该发出队）；自由运行：结果区里那一条（写成了才变——先变的话 PLC 会读到旧值）
    putI32(&vec, lcbmap::kLastResultId - b, static_cast<qint32>(m_opt.bDequeue ? nLastId : m_nLastWrittenId));   // 20261015 ZJH 最近结果号（按模式二选一）
    putI32(&vec, lcbmap::kDropped - b, static_cast<qint32>(nDropped));   // 20261015 ZJH 丢弃数（2 个字）
    vec[lcbmap::kQueued - b] = static_cast<quint16>(std::min(nQueued, 65535));   // 20261015 ZJH 队列条数（1 个字，封顶 65535）
    return vec;   // 20261015 ZJH 交回
}

// 20261031 ZJH 写状态块：心跳到点或强制时必写，否则内容没变就不写
bool LineControlBlock::writeBlock(bool bForce) {
    LineStatusSnapshot st;   // 20261015 ZJH 此刻要报的产线状态
    {
        QMutexLocker lock(&m_mutex);  // 20261031 ZJH 状态快照归 m_mutex 管
        st = m_status;                // 20261031 ZJH 拷出来锁外拼块
    }
    // 20261015 ZJH 心跳到点（或第一次写）：计数加一（1..65535 循环、跳过 0），这一拍必写
    if (!m_hbClock.isValid() || m_hbClock.elapsed() >= m_nHeartbeatMs) {
        if (++m_nHeartbeat == 0) m_nHeartbeat = 1;  // 20261031 ZJH 心跳加一，回绕到 0 时跳成 1
        m_hbClock.restart();                        // 20261031 ZJH 重新计时到下一次心跳
        bForce = true;  // 20261031 ZJH 心跳变了：这一拍必写
    }
    // 20261031 ZJH 按当前回显、状态与心跳拼整块
    const QVector<quint16> vec = composeBlock(m_nAck, st.nStateCode, st.nBits, m_nHeartbeat);
    if (!bForce && vec == m_vecLastWritten) return true;   // 20261015 ZJH 没变：不写（串口、慢 PLC 省一笔）
    align::BvIoError eErr = align::BvIoError::None;        // 20261031 ZJH 通道报的错误种类（这里只要成败）
    QString strMsg;                 // 20261031 ZJH 通道报的错误文字（记日志用）
    // 20261031 ZJH 整块一笔写到状态区
    if (!m_pIo->writeWords(m_nBase + lcbmap::kWriteBase, vec, &eErr, &strMsg)) {
        setLink(false, strMsg);     // 20261031 ZJH 记断开与原因
        m_vecLastWritten.clear();   // 20261015 ZJH 没写出去：下一拍一定重写
        return false;               // 20261031 ZJH 没写出去
    }
    m_vecLastWritten = vec;   // 20261015 ZJH 记下写出去的
    setLink(true);            // 20261031 ZJH 写成了：记通
    return true;              // 20261031 ZJH 写出去了
}

// 20261031 ZJH 轮询一拍：读命令区，按握手相推进状态机，最后按需写状态块
void LineControlBlock::pollOnce() {
    if (!m_pIo) return;   // 20261015 ZJH 没接好：什么都不做
    QVector<quint16> w;                            // 20261015 ZJH B+0..3
    align::BvIoError eErr = align::BvIoError::None;  // 20261031 ZJH 通道报的错误种类（这里只要成败）
    QString strMsg;       // 20261031 ZJH 通道报的错误文字（记日志用）
    // 20261015 ZJH 读不到：这一拍什么都不写（不能凭旧值做判断），下一拍再读
    if (!m_pIo->readWords(m_nBase + lcbmap::kReq, lcbmap::kReadWords, &w, &eErr, &strMsg) || w.size() < lcbmap::kReadWords) {
        setLink(false, strMsg);  // 20261031 ZJH 记断开与原因
        if (m_phase != Phase::Init) m_bLinkWasLost = true;   // 20261015 ZJH 疑点 Q1：起来之后断过（第一拍之前的断开由第一拍自己处理遗留命令）
        return;                  // 20261031 ZJH 这一拍到此为止
    }
    setLink(true);               // 20261031 ZJH 读成了：记通
    const bool bJustRecovered = m_bLinkWasLost;   // 20261015 ZJH 疑点 Q1：这是断开之后第一次读成
    m_bLinkWasLost = false;                       // 20261031 ZJH 恢复标记只用这一拍
    const int nReq = static_cast<int>(w.at(lcbmap::kReq));   // 20261015 ZJH 命令码（16 位无符号读进来；负数会成为 32768 以上，按不认识处理）
    LineArgs args;                                            // 20261015 ZJH 配方号（Q13b 用）
    args.bRecipeIdInUse = w.at(lcbmap::kRecipeInUse) != 0;    // 20261031 ZJH PLC 是否要求按配方号运行
    args.nRecipeId = getI32(w, lcbmap::kRecipeId);            // 20261031 ZJH PLC 给的配方号（2 个字）
    switch (m_phase) {  // 20261031 ZJH 按握手相分别处理
    case Phase::Init: {  // 20261031 ZJH 起控制块后的第一拍
        // 20261015 ZJH 起控制块第一拍：错误码从 0 变 1；Req 非 0 = 起来之前就留在那里的命令——不执行（遗留命令重放是现场最怕的那种，
        // 同装配命令字 Q1 评审 I1），回显并报「遗留命令」，等 PLC 清 0。
        // Q13a 评审 A-C1 / A-I2：写不出去也照常转态、不整拍重来——主站的写失败里有应答超时、校验错，帧可能已被 PLC 收下：
        // 重来的话 PLC 已按回显清了 Req，第二遍读到 0，遗留错误也没了，PLC 以为干净完成。下一拍重写（写失败已清掉「上次写出去的」）
        const bool bStale = nReq != 0;  // 20261031 ZJH 第一拍就有命令：是起来之前留下的
        m_nAck = bStale ? nReq : 0;     // 20261031 ZJH 遗留命令照样回显，否则回显 0
        {
            QMutexLocker lock(&m_mutex);
            m_bStarted = true;   // 20261015 ZJH 用例不经 start 直接走拍时也算起了（队列由 start 清，Q13a 评审 B-I1）
            if (bStale) pushErrorLocked(linecode::kStaleCommand, nReq);   // 20261015 ZJH 第一拍只走一次：只推一遍
        }
        writeBlock(true);   // 20261015 ZJH 成败都往下走（见上）
        // 20261031 ZJH 遗留命令记一条告警，带命令码与基址
        if (bStale) QZ_LOGW("产线控制块", QStringLiteral("起控制块时命令码已是 %1（之前就在）：不执行，回显并报遗留命令（基址 %2）").arg(nReq).arg(m_nBase));
        m_phase = bStale ? Phase::Done : Phase::Idle;  // 20261031 ZJH 遗留命令进已完成等清 0，否则进空闲
        return;            // 20261031 ZJH 第一拍到此为止
    }
    case Phase::Idle: {    // 20261031 ZJH 空闲：等新命令
        if (nReq == 0) {   // 20261015 ZJH 没有命令
            m_iterFailClock.invalidate();   // 20261015 ZJH Q13d 评审 A-I3：PLC 放弃了这条（清了 Req）：读迭代参数区失败的计时作废，下一条从头算
            break;   // 20261015 ZJH 空闲这一拍没事可做
        }
        // 20261015 ZJH Q13a 评审疑点 Q1：断开之后恢复的第一次读就看到非 0 命令——分不清是断开期间新写的、还是 PLC 重启后保持型寄存器里
        // 留着的旧命令；照起控制块第一拍的口径不执行：回显、报遗留命令、等清 0
        if (bJustRecovered) {
            m_nAck = nReq;  // 20261031 ZJH 回显这条命令
            {
                QMutexLocker lock(&m_mutex);  // 20261031 ZJH 错误队列归 m_mutex 管
                pushErrorLocked(linecode::kStaleCommand, nReq);  // 20261031 ZJH 报遗留命令，原因 = 这条命令码
            }
            // 20261015 ZJH Q13a 评审 A-C1：写不出去也不撤这条错误、照常转态——回显可能已经送到，PLC 清了 Req 也得看到这条错误；下一拍重写
            writeBlock(true);
            // 20261031 ZJH 记一条告警，说明为何不执行
            QZ_LOGW("产线控制块", QStringLiteral("读写恢复后命令码已是 %1（断开期间写的或 PLC 重启留下的）：不执行，回显并报遗留命令").arg(nReq));
            m_phase = Phase::Done;  // 20261031 ZJH 进已完成，等 PLC 清 0
            break;
        }
        // 20261015 ZJH Q13d-T5（设计 R10）：启动 / 单次运行先读一次迭代参数区（PLC 先写参数、再下命令）；读不到这一拍作废（不回显），下一拍重来
        LineCommand ePre = LineCommand::None;   // 20261015 ZJH 先认一下是不是 4 / 5
        if (lineCommandFromCode(nReq, &ePre) && (ePre == LineCommand::StartSingleJob || ePre == LineCommand::StartContinuous) && m_opt.layout.iterSpan() > 0) {   // 20261015 ZJH 是启动类命令且配了迭代参数区：先读区
            QVector<quint16> vecIter;   // 20261015 ZJH 迭代参数区的字
            if (!readWordsChunked(m_nBase + m_opt.layout.iterBase(), m_opt.layout.iterSpan(), &vecIter)) {   // 20261015 ZJH 分笔读整个迭代参数区；失败走下面的重来 / 放弃
                // 20261015 ZJH Q13d 评审 A-I3：读不到——这一拍不回显、不执行，但状态块与心跳照写（原来整拍 return，PLC 会判视觉掉线）
                if (!m_iterFailClock.isValid()) m_iterFailClock.start();   // 20261015 ZJH 这一串失败从现在起算
                if (m_iterFailClock.elapsed() < areaGiveUpMs()) break;     // 20261015 ZJH 还没到放弃的时候：下一拍重来
                // 20261015 ZJH 一直读不到：照常回显、命令不执行（不照配方值硬跑——PLC 会以为临时参数生效了），报 0x2801、原因 = 这条命令
                m_iterFailClock.invalidate();   // 20261015 ZJH 放弃了：计时作废，下一条命令从头算
                m_nAck = nReq;                  // 20261015 ZJH 回显这条命令（告诉 PLC 收到了）
                {   // 20261015 ZJH 错误队列归 m_mutex，锁只罩这一句
                    QMutexLocker lock(&m_mutex);   // 20261015 ZJH 与界面线程读状态互斥
                    pushErrorLocked(linecode::kAreaIoFailed, nReq);   // 20261015 ZJH 报 0x2801，原因 = 这条命令
                }
                writeBlock(true);               // 20261015 ZJH 立即写状态块（回显 + 错误码）
                m_bViolationLogged = false;     // 20261015 ZJH 新命令：违反握手的日志限频复位
                m_phase = Phase::Done;          // 20261015 ZJH 进「已完成」，等 PLC 清 Req
                break;                          // 20261015 ZJH 命令不交给执行器
            }
            m_iterFailClock.invalidate();                        // 20261015 ZJH 读成了：这一串失败作废
            args.bIterRead = true;                               // 20261015 ZJH 读了
            args.vecIter = m_opt.layout.decodeIter(vecIter);     // 20261015 ZJH 使用位为 1 的
        }
        // 20261015 ZJH 新命令：先回显（随状态块一起写），照 MERLIC「回显 = 已收到、开始执行」。
        // Q13a 评审 A-C1：回显写失败也照常执行——主站写失败里有应答超时 / 校验错，帧可能已被 PLC 收下（PLC 看到回显、清了 Req，
        // 我们若不执行就成了「没执行却干净完成」：启动没起、停止没停）；真没送到时 PLC 还挂着 Req，下一拍重写回显就是正常握手
        m_nAck = nReq;
        writeBlock(true);                       // 20261031 ZJH 立即写状态块，把回显送出去
        m_bViolationLogged = false;             // 20261031 ZJH 新命令：违反握手的日志限频复位
        LineCommand eCmd = LineCommand::None;   // 20261015 ZJH 认命令码
        if (!lineCommandFromCode(nReq, &eCmd)) {                // 20261031 ZJH 命令码认不得
            QMutexLocker lock(&m_mutex);                        // 20261031 ZJH 错误队列归 m_mutex 管
            pushErrorLocked(linecode::kUnknownCommand, nReq);   // 20261015 ZJH 不认识：报错，等 PLC 清 0
            m_phase = Phase::Done;                  // 20261031 ZJH 进已完成，等 PLC 清 0
            break;
        }
        if (eCmd == LineCommand::DequeueResult) {   // 20261015 ZJH Q13d-T5：结果出队由控制块自己做（同确认错误），不进运行时
            if (!m_opt.bDequeue) {   // 20261015 ZJH 自由运行模式不用出队
                QMutexLocker lock(&m_mutex);   // 20261015 ZJH 错误队列归锁
                pushErrorLocked(linecode::kDequeueInFreeRun, nReq);   // 20261015 ZJH 报 0x2409（自由运行不用出队）
                m_phase = Phase::Done;         // 20261015 ZJH 进「已完成」，等 PLC 清 Req
                break;                         // 20261015 ZJH 结果区不动
            }
            m_phase = Phase::Dequeue;    // 20261015 ZJH 进出队相
            m_dequeueClock.start();      // 20261015 ZJH 开始计时
            m_optDequeued.reset();       // 20261015 ZJH 清手上的
            stepDequeue(nReq);           // 20261015 ZJH 当拍就试一次（队里有就当拍写完）
            break;                       // 20261015 ZJH 出队不交给执行器
        }
        if (eCmd == LineCommand::AcknowledgeError) {  // 20261031 ZJH 确认错误由控制块自己做，不进运行时
            // 20261015 ZJH 确认错误：弹出队头，显示下一条；空了显示 1（照 MERLIC）
            QMutexLocker lock(&m_mutex);
            if (!m_dequeErr.empty()) m_dequeErr.pop_front();  // 20261031 ZJH 有错误就弹出最旧那条
            m_phase = Phase::Done;  // 20261031 ZJH 确认完成，等 PLC 清 0
            break;
        }
        if (!m_fnExecute) {         // 20261031 ZJH 没接执行器
            QMutexLocker lock(&m_mutex);                      // 20261031 ZJH 错误队列归 m_mutex 管
            pushErrorLocked(linecode::kNotSupported, nReq);   // 20261015 ZJH 没接执行器（组合根接线错）
            m_phase = Phase::Done;  // 20261031 ZJH 进已完成，等 PLC 清 0
            break;
        }
        // 20261015 ZJH 交给执行器（组合根投回界面线程给产线运行时）；结果放进交接箱，下一拍取
        const quint64 nId = ++m_nSeq;
        {
            QMutexLocker lockBox(&m_pBox->mutex);  // 20261031 ZJH 交接箱有自己的锁
            m_pBox->nWantId = nId;                 // 20261031 ZJH 只收这一条命令的结果
            m_pBox->bReady = false;                // 20261031 ZJH 清掉上一条的到达标记
        }
        m_bInFlight.store(true);                   // 20261031 ZJH 有命令在执行
        m_phase = Phase::Busy;                     // 20261031 ZJH 进执行中，之后每拍看结果到了没有
        const std::shared_ptr<ResultBox> pBox = m_pBox;   // 20261015 ZJH 回调只认箱子：控制块先没了也不悬空
        // 20261031 ZJH 交给执行器，结果由回调放进交接箱
        m_fnExecute(eCmd, args, [pBox, nId](const LineResult& res) {
            QMutexLocker lockBox(&pBox->mutex);           // 20261031 ZJH 回调可能在别的线程，拿交接箱的锁
            if (pBox->nWantId != nId) return;   // 20261015 ZJH 不是在等的那一条
            pBox->result = res;                 // 20261031 ZJH 放进结果
            pBox->bReady = true;                // 20261031 ZJH 标记到了，轮询线程下一拍取
        });
        break;
    }
    case Phase::Busy: {      // 20261031 ZJH 执行中：看结果到了没有
        LineResult res;      // 20261015 ZJH 结果
        bool bReady = false;  // 20261015 ZJH 到了没有
        {
            QMutexLocker lockBox(&m_pBox->mutex);  // 20261031 ZJH 交接箱有自己的锁
            bReady = m_pBox->bReady;               // 20261031 ZJH 到了没有
            if (bReady) {  // 20261031 ZJH 到了：取走
                res = m_pBox->result;              // 20261031 ZJH 拷出结果
                m_pBox->bReady = false;            // 20261031 ZJH 取走后清标记
            }
        }
        if (!bReady) {  // 20261031 ZJH 还没到
            // 20261015 ZJH 还在执行：PLC 改了另一个命令码是违反握手，不理（记一次）
            if (nReq != 0 && nReq != m_nAck && !m_bViolationLogged) {
                // 20261031 ZJH 记一条违反握手的告警
                QZ_LOGW("产线控制块", QStringLiteral("命令 %1 还在执行，PLC 又写了 %2（违反握手）：不理，等清 0").arg(m_nAck).arg(nReq));
                m_bViolationLogged = true;  // 20261031 ZJH 这条命令只记一次
            }
            break;
        }
        m_bInFlight.store(false);  // 20261031 ZJH 命令执行完了
        // 20261015 ZJH 失败、或成功但带警告码（优雅停止超时）：进错误队列，原因命令码 = 这一条
        if (!res.bOk || res.nError != linecode::kNoError) {
            QMutexLocker lock(&m_mutex);  // 20261031 ZJH 错误队列归 m_mutex 管
            // 20261031 ZJH 有错误码报错误码，否则报不可执行，原因 = 这条命令
            pushErrorLocked(res.nError != linecode::kNoError ? res.nError : linecode::kNotExecutable, m_nAck);
        }
        m_phase = Phase::Done;            // 20261031 ZJH 进已完成，等 PLC 清 0
        // 20261015 ZJH PLC 可能早就清了 Req（命令执行得比它慢）：同一拍收尾
        if (nReq == 0) {
            m_nAck = 0;                   // 20261031 ZJH 回显清 0
            m_phase = Phase::Idle;        // 20261031 ZJH 直接回空闲
        }
        break;
    }
    case Phase::Dequeue:   // 20261015 ZJH 结果出队相：还在等结果或重写结果区
        stepDequeue(nReq);   // 20261015 ZJH Q13d-T5：结果出队接着等 / 重写
        break;               // 20261015 ZJH 出队这一拍做完
    case Phase::Done:        // 20261031 ZJH 已完成：等 PLC 清 Req
        // 20261015 ZJH 已完成：等 PLC 把 Req 清 0 再清回显（命令完成得比 PLC 清 Req 还快时照 MERLIC 等它，期间不重复执行）
        if (nReq == 0) {
            m_nAck = 0;      // 20261031 ZJH 回显清 0
            m_phase = Phase::Idle;  // 20261031 ZJH 回空闲，收下一条命令
        } else if (nReq != m_nAck && !m_bViolationLogged) {  // 20261031 ZJH PLC 写了别的命令码：违反握手，只记一次
            // 20261031 ZJH 记一条违反握手的告警
            QZ_LOGW("产线控制块", QStringLiteral("命令 %1 已完成、等清 0，PLC 又写了 %2（违反握手）：不理").arg(m_nAck).arg(nReq));
            m_bViolationLogged = true;  // 20261031 ZJH 这条命令只记一次
        }
        break;
    }
    // 20261015 ZJH Q13d-T5：自由运行——收件箱有新结果就写进结果区（写成了最近结果号才变；写失败放回去，下一拍再写）
    if (!m_opt.bDequeue) {   // 20261015 ZJH 只有自由运行才每拍主动写结果区
        LineResultRecord rec;   // 20261015 ZJH 接收件箱里最新的一条
        if (m_pQueue->takeLatest(&rec)) {   // 20261015 ZJH 有新结果才写
            if (writeResultArea(rec)) m_nLastWrittenId = rec.nResultId;   // 20261015 ZJH 写成了：状态块里的最近结果号跟着变
            else m_pQueue->restoreLatest(rec);   // 20261015 ZJH 写失败：放回收件箱，下一拍再写
        }
    }
    writeBlock(false);   // 20261015 ZJH 状态块有变化或心跳到点就写
}

}   // namespace quartz::vision
