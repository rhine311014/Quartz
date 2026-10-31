// 20261015 ZJH Q12c-T3 模板状态服务（见头文件）
#include "TemplateStatusService.h"

#include <QTimer>      // 20261015 ZJH 下一拍合并请求、读得慢的提醒

#include <chrono>      // 用例造慢盘：按片睡
#include <stdexcept>   // 用例造读失败：std::runtime_error
#include <thread>      // std::this_thread::sleep_for
#include <utility>     // std::move

namespace quartz::ui {

namespace {

constexpr int kDelaySliceMs = 10;   // 20261015 ZJH 用例造慢盘时一片睡多久（停的时候至多拖这么久）

}   // namespace

// 20261031 ZJH 构造：记下快照来源、建清单缓存、起读盘线程，再建下一拍与读得慢两个定时器
TemplateStatusService::TemplateStatusService(SnapshotFn fnSnapshot, QObject* pParent)
    : QObject(pParent),
      m_fnSnapshot(std::move(fnSnapshot)),                       // 20261015 ZJH 快照来源
      m_pCache(std::make_shared<TemplateManifestCache>()),       // 20261015 ZJH 清单缓存（读盘线程独用）
      m_io(QStringLiteral("TemplateStatus")) {                   // 20261015 ZJH 起读盘线程
    m_pKick = new QTimer(this);              // 20261015 ZJH 下一拍：同一拍里的请求并成一次
    m_pKick->setSingleShot(true);            // 20261031 ZJH 单发：一拍只发一次
    m_pKick->setInterval(0);                 // 20261031 ZJH 0 毫秒：等当前这次事件处理完就到点
    connect(m_pKick, &QTimer::timeout, this, &TemplateStatusService::kick);  // 20261031 ZJH 到点把这一拍攒下的请求发出去
    m_pSlow = new QTimer(this);              // 20261015 ZJH 读得慢的提醒：一次读发出去就起
    m_pSlow->setSingleShot(true);            // 20261031 ZJH 单发：每次读只提醒一次
    // 20261031 ZJH 到点时若还在读，就记成读得慢并叫面板写明
    connect(m_pSlow, &QTimer::timeout, this, [this] {
        if (!m_bInFlight) return;            // 20261015 ZJH 回来了：不叫
        m_bSlow = true;                      // 20261015 ZJH 先置位（面板在信号里就要读 isReadSlow）
        emit readSlow();                     // 20261015 ZJH 还在读：叫面板写明
    });
}

// 20261031 ZJH 析构：先停读盘线程再销毁其它成员
TemplateStatusService::~TemplateStatusService() {
    m_io.shutdown();   // 20261015 ZJH 先停读盘线程：之后的收尾一律不跑（收尾里抓着 this），网络盘卡住限时放手
}

// 20261031 ZJH 换快照来源，相当于换了方案
void TemplateStatusService::setSnapshotFn(SnapshotFn fn) {
    m_fnSnapshot = std::move(fn);   // 20261015 ZJH 换来源
    invalidate();                   // 20261015 ZJH 等于换了方案：在读的那次作废、补读
}

// 20261031 ZJH 是否完全空闲，用例等它
bool TemplateStatusService::idle() const {
    // 20261015 ZJH 没有等发的（下一拍）、没有在读、没欠、读盘线程上没有没跑的收尾
    return !m_bWanted && !m_pKick->isActive() && !m_bInFlight && !m_bOwe && m_io.idle();
}

// 20261031 ZJH 要一份新的状态行：同一拍里的请求并成一次，下一拍才发
void TemplateStatusService::request() {
    if (!m_fnSnapshot) return;   // 20261015 ZJH 没接上：没东西可读
    m_bWanted = true;            // 20261015 ZJH 这一拍有人要
    if (!m_pKick->isActive()) m_pKick->start();   // 20261015 ZJH 下一拍再发（同一拍里再来的并进这一次）
}

// 20261031 ZJH 作废在读的那次结果并补读，方案或品种换了时调
void TemplateStatusService::invalidate() {
    m_nValidFrom = m_nGen + 1;   // 20261015 ZJH 已经发出去的读统统作废（到了也丢）
    request();                   // 20261015 ZJH 补读一次（下一拍：空着就发，在读就记欠一次）
}

// 20261031 ZJH 下一拍到了：在读就记欠一次，空着就发
void TemplateStatusService::kick() {
    if (!m_bWanted) return;   // 20261015 ZJH 没人要（不该有）
    m_bWanted = false;        // 20261015 ZJH 这一拍的请求兑现了
    if (m_bInFlight) {        // 20261015 ZJH 在读：只记欠一次（读完补读一次最新的，请求再多也只补一次）
        m_bOwe = true;        // 20261031 ZJH 记欠一次，读完补读
        return;               // 20261031 ZJH 这一拍不再发
    }
    dispatch();   // 20261015 ZJH 空着：发
}

// 20261031 ZJH 拍快照并把读盘活交给后台线程，读完在界面线程收结果
void TemplateStatusService::dispatch() {
    if (!m_fnSnapshot) {   // 20261015 ZJH Q12c 评审 B-M10：欠着一次时来源被换成空——不发、欠的也清掉
        m_bOwe = false;    // 20261031 ZJH 欠的也清掉
        return;            // 20261031 ZJH 不发
    }
    TemplateStatusSnapshot snap = m_fnSnapshot();   // 20261015 ZJH 界面线程拍快照（只读方案，不碰盘）
    const quint64 nGen = ++m_nGen;                  // 20261015 ZJH 这次读的代号
    m_bInFlight = true;                             // 20261015 ZJH 在读
    m_bOwe = false;                                 // 20261015 ZJH 欠的那次就是这一次
    m_bSlow = false;                                // 20261015 ZJH 新的一次：还不算慢
    m_tRead.start();                                // 20261015 ZJH 读多久从这一刻算
    m_pSlow->start(m_nSlowReadMs);                  // 20261015 ZJH 读得慢的提醒
    const std::shared_ptr<TemplateManifestCache> pCache = m_pCache;   // 20261015 ZJH 缓存按 shared_ptr 交给线程（放手之后照样活着）
    const int nDelayMs = m_nTestDelayMs;            // 20261015 ZJH 用例造慢盘
    const bool bThrow = m_bTestThrow;               // 20261015 ZJH 用例造读失败
    TemplateStatusService* const pSelf = this;      // 20261015 ZJH 只抄进收尾、绝不在后台线程上解引用（收尾只在本对象还活着时于界面线程跑）
    // 20261031 ZJH 投到读盘线程：第一个函数在后台读，交回的收尾在界面线程跑，第二个处理异常
    m_io.post(
        [pCache, snap = std::move(snap), nGen, nDelayMs, bThrow, pSelf](const std::atomic_bool& bCancel) -> BackgroundIo::Done {
            // 20261015 ZJH ↓ 读盘线程上：只碰快照与缓存
            for (int nSlept = 0; nSlept < nDelayMs && !bCancel.load(); nSlept += kDelaySliceMs) {   // 20261015 ZJH 用例造慢盘（按片睡，停的时候不拖）
                std::this_thread::sleep_for(std::chrono::milliseconds(kDelaySliceMs));              // 20261031 ZJH 睡一片，期间看停止标志
            }
            if (bCancel.load()) return BackgroundIo::Done();   // 20261015 ZJH 宿主在停：不读、不收尾
            if (bThrow) throw std::runtime_error("template status read failed (test)");   // 20261015 ZJH 用例：读失败走出错收尾
            QVector<TemplateStatusRow> vecRows = templateStatusRead(snap, pCache.get(), &bCancel);   // 20261015 ZJH 读版本库（带缓存）
            if (bCancel.load()) return BackgroundIo::Done();   // 20261015 ZJH 读到一半收了手：行不完整，不交
            // 20261015 ZJH ↓ 界面线程上：交结果
            return [pSelf, nGen, vecRows = std::move(vecRows)]() { pSelf->onRead(nGen, true, vecRows); };
        },
        [this, nGen](const QString&) { onRead(nGen, false, QVector<TemplateStatusRow>()); });   // 20261015 ZJH 读盘抛了异常（不该有）：清掉在读，不卡死
}

// 20261031 ZJH 界面线程收一次读的结果：没作废就记下并发通知，欠着就补读
void TemplateStatusService::onRead(quint64 nGen, bool bOk, const QVector<TemplateStatusRow>& vecRows) {
    m_bInFlight = false;   // 20261015 ZJH 这次读了结
    m_bSlow = false;       // 20261015 ZJH 回来了：不慢了
    m_pSlow->stop();       // 20261015 ZJH 不再提醒读得慢
    const bool bTake = bOk && nGen >= m_nValidFrom;   // 20261015 ZJH 读成了、又没被作废：交
    if (bTake) {               // 20261031 ZJH 交这份结果
        m_vecRows = vecRows;   // 20261015 ZJH 记下最近一次结果
        m_bHasRows = true;     // 20261015 ZJH 交过了
        ++m_nCompleted;        // 20261015 ZJH 用例数
    } else {                   // 20261031 ZJH 不交：作废或读失败
        ++m_nDropped;          // 20261015 ZJH 作废的（旧方案的快照）或读失败的：丢
    }
    if (m_bOwe) dispatch();         // 20261015 ZJH 欠着：先补读（后台早点开工），再通知面板
    if (bTake) emit rowsReady();    // 20261015 ZJH 两块面板各自取 rows() 重建 / 重涂
}

}   // namespace quartz::ui
