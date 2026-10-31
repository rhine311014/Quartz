// 20261006 ZJH BetterVision 对位复刻 P1-6b：对位引擎状态 → 主线程的桥（设计见头文件）
#include "AlignBridge.h"

#include <QMetaObject>         // invokeMethod：投递到主线程
#include <algorithm>           // std::sort

namespace quartz::ui {

AlignBridge::AlignBridge(QObject* pParent) : QObject(pParent) {}   // 20261006 ZJH 只需父对象；信号只带 QString，不必注册元类型

AlignBridge::~AlignBridge() = default;   // 20261006 ZJH 成员自行析构；还在队列里的 drain 事件随本对象析构被 Qt 清掉

// 20261031 ZJH 判断一条指令会不会改本工位落盘的运行数据（对位窗口要据此刷新）
bool AlignBridge::isDataCommand(const QString& strCmd) {
    // 20261006 ZJH 会写本工位运行数据（AlignDataStore）的五条指令：FOFS 设补偿并落盘、FSPC 存当前品种号、FSSV 把内存改动落盘、
    // FCLB 采纳标定落盘、FCCI 复制标定落盘。FALL / FALC 只改内存里的品种参数（FSSV 才落盘），界面显示的是盘上那份，不算
    // 20261007 ZJH P2-5b：再加 FPEP / FPCP / FPRN（清空 / 复制 / 改名品种都写品种表并落盘）——对位窗口品种页要跟着刷新（改名后列表里的名字）
    return strCmd == QLatin1String("FOFS") || strCmd == QLatin1String("FSPC") || strCmd == QLatin1String("FSSV")
           || strCmd == QLatin1String("FCLB") || strCmd == QLatin1String("FCCI") || strCmd == QLatin1String("FPEP")
           || strCmd == QLatin1String("FPCP") || strCmd == QLatin1String("FPRN");   // 20261006 ZJH 返回是否属于这几条
}

// 20261031 ZJH 引擎状态变了：引擎线程上调，同一工位只留最新一份，一批只投递一次处理
void AlignBridge::postStatus(const align::AlignEngineStatus& status) {
    // 20261006 ZJH 在引擎线程（或调 start / stop 的控制线程）上被调。锁外先做两件不碰共享状态的事：判指令类别、取当前时刻
    const bool bDataCmd = isDataCommand(status.strLastCmd);   // 20261006 ZJH 最近一条指令会不会改运行数据
    const QDateTime dtNow = QDateTime::currentDateTime();     // 20261006 ZJH 「最近一条指令完成时刻」的取值（引擎快照里没有时刻）
    bool bQueue = false;                                      // 20261006 ZJH 这一次要不要投递 drain
    {
        std::lock_guard<std::mutex> lock(m_mutexPending);     // 20261006 ZJH 只护几次哈希表操作，主线程那边也只在锁里换一次表
        quint64& nSeen = m_mapSeenCount[status.strWorkstation];   // 20261006 ZJH 上一次看到的指令计数（第一次见缺省 0）
        // 20261006 ZJH 计数变了且不为 0 = 处理完了新指令。重装换了新引擎时计数从 0 重新数：第一条指令后是 1，与旧引擎记下的数不同，同样算新
        const bool bNewCommand = (status.nCommandCount > 0 && status.nCommandCount != nSeen);
        nSeen = status.nCommandCount;                         // 20261006 ZJH 记下这一次的计数
        Pending& pending = m_mapPending[status.strWorkstation];   // 20261006 ZJH 这个工位的合并项（没有就新建）
        pending.status = status;                              // 20261006 ZJH 只留最新一份（Qt 容器隐式共享，拷贝便宜）
        // 20261006 ZJH 有新指令：两个标志粘住（同一批里后到的状态可能已经是别的指令，不能把「改过数据」覆盖掉）
        if (bNewCommand) {
            pending.bNewCommand = true;                       // 20261006 ZJH 这一批处理完过新指令
            pending.dtCommand = dtNow;                        // 20261006 ZJH 记完成时刻
            // 20261006 ZJH 这条新指令会改运行数据
            if (bDataCmd) {
                pending.bDataChanged = true;                  // 20261006 ZJH 粘住
            }
        }
        // 20261006 ZJH 还没投递过 drain：投一次；投过了（主线程还没执行到）就只并进合并区
        if (!m_bDrainQueued) {
            m_bDrainQueued = true;                            // 20261006 ZJH 标记已投递
            bQueue = true;                                    // 20261006 ZJH 锁外投递
        }
    }
    // 20261006 ZJH 锁外投递（invokeMethod 会分配事件对象，不放在锁里）。this 显式捕获（C++20 起隐式捕获 this 已弃用，/W4 会警告）
    if (bQueue) {
        QMetaObject::invokeMethod(this, [this] { drain(); }, Qt::QueuedConnection);  // 20261031 ZJH 排到主线程上处理这一批
    }
}

// 20261031 ZJH 要求切显示工位：任意线程调，投递到主线程发「displaySwitchRequested」
void AlignBridge::postDisplaySwitch(const QString& strWorkstation, int nIndex) {
    // 20261007 ZJH P2-5b 任意线程：值拷贝进闭包、投递到主线程（本对象所在线程）再发信号；不合并（每条 FCPI 都是一次请求）
    QMetaObject::invokeMethod(this, [this, strWorkstation, nIndex] { emit displaySwitchRequested(strWorkstation, nIndex); }, Qt::QueuedConnection);
}

// 20261031 ZJH 品种操作请求（无回执）：任意线程调，逐条投递到主线程，票号为 0
void AlignBridge::postProductOp(const QString& strWorkstation, int nOp, int nSrc, int nDst) {
    // 20261007 ZJH P2-5b 任意线程：逐条投递（Qt 的投递队列先进先出，清空与复制的先后不乱）；没有回执，票号 0
    QMetaObject::invokeMethod(this, [this, strWorkstation, nOp, nSrc, nDst] { emit productOpRequested(strWorkstation, nOp, nSrc, nDst, 0); },
                              Qt::QueuedConnection);
}

// 20261031 ZJH 品种操作请求（可带回执）：有回执先存进票号表，再逐条投递到主线程
void AlignBridge::postProductOp(const QString& strWorkstation, const align::AlignProductOpEvent& ev) {
    quint64 nTicket = 0;   // 20261007 ZJH P2 收口 M2：回执票号（没有回执为 0）
    // 20261007 ZJH 有回执：存进票号表（锁里），主线程按票号取
    if (ev.pReceipt) {
        std::lock_guard<std::mutex> lock(m_mutexPending);   // 20261007 ZJH 与 takeProductOpReceipt 互斥
        nTicket = ++m_nTicketSeq;                           // 20261007 ZJH 分配票号
        m_mapReceipts.insert(nTicket, ev.pReceipt);         // 20261007 ZJH 存
    }
    const int nOp = static_cast<int>(ev.eOp);   // 20261007 ZJH 信号只带内建类型
    const int nSrc = ev.nSrc;                   // 20261007 ZJH 源
    const int nDst = ev.nDst;                   // 20261007 ZJH 目的
    // 20261007 ZJH 逐条投递（先进先出）
    QMetaObject::invokeMethod(this, [this, strWorkstation, nOp, nSrc, nDst, nTicket] { emit productOpRequested(strWorkstation, nOp, nSrc, nDst, nTicket); },
                              Qt::QueuedConnection);
}

// 20261031 ZJH 主线程按票号取走回执，不认识的票号交回空
std::shared_ptr<align::AlignProductOpReceipt> AlignBridge::takeProductOpReceipt(quint64 nTicket) {
    std::lock_guard<std::mutex> lock(m_mutexPending);   // 20261007 ZJH 与投递互斥
    return m_mapReceipts.take(nTicket);                 // 20261007 ZJH 取走（不认识的交回空）
}

// 20261031 ZJH 主线程处理一批：换出合并区，逐工位并进缓存并发信号
void AlignBridge::drain() {
    QHash<QString, Pending> mapBatch;   // 20261006 ZJH 这一批（锁里整个换出来，锁外慢慢处理）
    {
        std::lock_guard<std::mutex> lock(m_mutexPending);   // 20261006 ZJH 与 postStatus 互斥
        mapBatch.swap(m_mapPending);                         // 20261006 ZJH 换出来：合并区清空
        m_bDrainQueued = false;                              // 20261006 ZJH 之后再到的状态重新投递
    }
    // 20261006 ZJH 逐工位并进缓存。先把要发的信号算好再发：槽里可能调 retain 改缓存表，发信号之后不再碰缓存项的引用
    for (auto it = mapBatch.cbegin(); it != mapBatch.cend(); ++it) {
        const QString& strWs = it.key();     // 20261006 ZJH 工位名
        const Pending& pending = it.value();  // 20261006 ZJH 这个工位这一批攒着的
        AlignBridgeEntry& entry = m_mapLatest[strWs];   // 20261006 ZJH 缓存项（没有就新建）
        // 20261006 ZJH 当前品种号变了也算运行数据变了（品种可能是别处切的；第一次收到不算——之前界面根本没显示过引擎侧的值）
        const bool bProductChanged = (entry.nSeq > 0 && entry.status.nCurrentProduct != pending.status.nCurrentProduct);
        entry.status = pending.status;       // 20261006 ZJH 换上最新快照
        // 20261006 ZJH 这一批处理完过新指令：更新最近指令时刻
        if (pending.bNewCommand) {
            entry.dtLastCommand = pending.dtCommand;                  // 20261031 ZJH 记下这批指令完成的时刻
        }
        ++entry.nSeq;                        // 20261006 ZJH 收到的批数 +1
        const bool bData = pending.bDataChanged || bProductChanged;   // 20261006 ZJH 要不要让窗口刷新运行数据
        emit statusUpdated(strWs);           // 20261006 ZJH 有新状态
        // 20261006 ZJH 运行数据改了
        if (bData) {
            emit runtimeDataChanged(strWs);  // 20261031 ZJH 让开着的对位窗口刷品种页与标定页
        }
    }
}

// 20261031 ZJH 按工位名取缓存项，没有返回空指针
const AlignBridgeEntry* AlignBridge::find(const QString& strWorkstation) const {
    const auto it = m_mapLatest.constFind(strWorkstation);   // 20261006 ZJH 按名找（名字取自结构配置，与引擎快照里的一致，逐字比较）
    return it == m_mapLatest.cend() ? nullptr : &it.value();  // 20261006 ZJH 没有返回空指针，有则返回缓存项地址
}

// 20261031 ZJH 缓存里的全部工位名，按名排序
QStringList AlignBridge::workstations() const {
    QStringList lst = m_mapLatest.keys();   // 20261006 ZJH 全部工位名
    std::sort(lst.begin(), lst.end());      // 20261006 ZJH 排序（哈希表无序，用例与诊断要稳定的顺序）
    return lst;                             // 20261006 ZJH 返回
}

// 20261031 ZJH 只留给定的工位：合并区、指令计数、主线程缓存里不在表里的都清掉
void AlignBridge::retain(const QStringList& lstWorkstations) {
    // 20261006 ZJH 评审 m10：合并区与指令计数里不在表里的工位一并清掉。重装（或导入）停旧引擎时，引擎在控制线程上最后报一次状态——
    // postStatus 是同步并进合并区的，到这里（重装完）早已进来，但 drain 还排在事件队列里；不清的话回到事件循环时 drain 把删掉的工位
    // 又加回主线程缓存（「复活」）。指令计数不清：同名工位以后被加回来，新引擎从 0 数起、数到旧值那一刻会被当成「没有新指令」
    {
        std::lock_guard<std::mutex> lock(m_mutexPending);   // 20261006 ZJH 与引擎线程的 postStatus 互斥
        // 20261031 ZJH 清合并区里不在表里的工位
        for (auto it = m_mapPending.begin(); it != m_mapPending.end();) {
            // 20261006 ZJH 还在表里：留着
            if (lstWorkstations.contains(it.key())) {
                ++it;                      // 20261031 ZJH 看下一项
                continue;
            }
            it = m_mapPending.erase(it);   // 20261006 ZJH 删掉的工位：攒着的这份作废
        }
        // 20261031 ZJH 清指令计数里不在表里的工位
        for (auto it = m_mapSeenCount.begin(); it != m_mapSeenCount.end();) {
            // 20261006 ZJH 还在表里：留着
            if (lstWorkstations.contains(it.key())) {
                ++it;                        // 20261031 ZJH 看下一项
                continue;
            }
            it = m_mapSeenCount.erase(it);   // 20261006 ZJH 删掉的工位：计数清零（以后加回来从头数）
        }
    }
    // 20261006 ZJH 不在表里的工位：缓存项删掉（重装后工位被删 / 改名，旧状态不该再出现）
    for (auto it = m_mapLatest.begin(); it != m_mapLatest.end();) {
        // 20261006 ZJH 还在表里：留着，看下一项
        if (lstWorkstations.contains(it.key())) {
            ++it;                     // 20261031 ZJH 看下一项
            continue;
        }
        it = m_mapLatest.erase(it);   // 20261006 ZJH 删掉，迭代器指向下一项
    }
}

}  // namespace quartz::ui
