// 20261020 ZJH Q15a-T3 通讯插件宿主（见头文件；设计 docs/superpowers/specs/2026-10-20-quartz-q15a-comm-plugin-host-design.md R1–R11）
#include "CommPluginHost.h"
#include "Logger.h"            // 20261020 ZJH 程序日志（模块「通讯插件」）
#include "PluginDllLoader.h"   // 20261020 ZJH 设备插件共用的加载手法（清单运行时目录、SEH、绝不卸载）

#include <QCoreApplication>   // 20261020 ZJH translate
#include <QDateTime>          // 20261020 ZJH 实例日志的时刻
#include <QDir>               // 20261020 ZJH 扫插件目录
#include <QFile>              // 20261020 ZJH 读坏过的配置先备份
#include <QMetaObject>        // 20261020 ZJH 动作排到界面线程
#include <QMutex>             // 20261020 ZJH 共享状态的锁

#include <algorithm>   // 20261020 ZJH std::sort / std::find_if
#include <atomic>      // 20261020 ZJH 动作号、停止标记、在途数
#include <cstring>     // 20261020 ZJH std::memcpy（SEH 里拷插件的函数表 / 字符串）
#include <deque>       // 20261020 ZJH 日志尾巴
#include <excpt.h>     // 20261020 ZJH SEH：EXCEPTION_EXECUTE_HANDLER / GetExceptionCode
#include <malloc.h>    // 20261020 ZJH _resetstkoflw（插件栈溢出被接住之后恢复保护页）
#include <vector>      // 20261020 ZJH 坟场

namespace quartz::app {

namespace {   // 20261020 ZJH 本文件私有

constexpr const char* kLogTag = "通讯插件";                  // 20261020 ZJH 程序日志的模块名（i18n: skip）
constexpr const char* kAbiVersionFnName = "quartzCommAbiVersion";   // 20261020 ZJH 插件导出的两个符号
constexpr const char* kVTableFnName = "quartzCommVTable";
using AbiVersionFn = unsigned int (*)();                    // 20261020 ZJH 版本函数
using VTableFn = const QuartzCommVTable* (*)();             // 20261020 ZJH 函数表函数
constexpr int kErrBytes = 512;                              // 20261020 ZJH 插件写原因的缓冲
constexpr int kValidateBytes = 8192;                        // 20261020 ZJH 校验结果的初始缓冲（不够按返回值重开）
constexpr int kValidateMaxBytes = 1 << 20;                  // 20261020 ZJH 校验结果最多收多大（再大当错：插件多半写坏了）
constexpr size_t kInfoMaxBytes = 4096;                      // 20261020 ZJH 名字 / 版本 / 说明最多读多长
constexpr size_t kSpecsMaxBytes = 1 << 20;                  // 20261020 ZJH 参数声明最多读多长
constexpr unsigned long kStackOverflowCode = 0xC00000FDul;  // 20261020 ZJH EXCEPTION_STACK_OVERFLOW（不为一个常量拖进 windows.h）

// ---------------------------------------------------------------------------
// 20261020 ZJH SEH 跳板：宿主调进插件、读插件内存的每一次都包一层（插件里空指针 / 越界 / 野指针只把这个实例拉黑，不带走主程序）。
// SEH 必须放在没有会析构的 C++ 局部对象的函数里（MSVC C2712），所以参数全是裸指针、结果写出参；返回假 = 插件崩了。
// Q15a 评审 A-M8：栈溢出被接住之后要 _resetstkoflw 恢复保护页（不然同一条线程下一次栈溢出直接终止进程）
// ---------------------------------------------------------------------------
#define QZ_COMM_SEH_FAIL(code)                         \
    if ((code) == kStackOverflowCode) _resetstkoflw(); \
    return false

bool sehVersion(AbiVersionFn fn, unsigned int* pOut) {
    unsigned long nCode = 0;
    __try { *pOut = fn(); return true; } __except (nCode = GetExceptionCode(), EXCEPTION_EXECUTE_HANDLER) {}
    QZ_COMM_SEH_FAIL(nCode);
}
bool sehVTable(VTableFn fn, const QuartzCommVTable** pOut) {
    unsigned long nCode = 0;
    __try { *pOut = fn(); return true; } __except (nCode = GetExceptionCode(), EXCEPTION_EXECUTE_HANDLER) {}
    QZ_COMM_SEH_FAIL(nCode);
}
// 20261020 ZJH 读插件函数表的大小字段（表指针可能是野的）
bool sehReadSize(const QuartzCommVTable* pVt, unsigned int* pOut) {
    unsigned long nCode = 0;
    __try { *pOut = pVt->nStructSize; return true; } __except (nCode = GetExceptionCode(), EXCEPTION_EXECUTE_HANDLER) {}
    QZ_COMM_SEH_FAIL(nCode);
}
// 20261020 ZJH 从插件内存拷一段（函数表副本、字符串）
bool sehCopy(const void* pSrc, void* pDst, size_t nBytes) {
    unsigned long nCode = 0;
    __try { std::memcpy(pDst, pSrc, nBytes); return true; } __except (nCode = GetExceptionCode(), EXCEPTION_EXECUTE_HANDLER) {}
    QZ_COMM_SEH_FAIL(nCode);
}
// 20261020 ZJH 插件字符串的长度（最多 nMax：野指针 / 没有结尾 0 都不越界）
bool sehStrLen(const char* sz, size_t nMax, size_t* pOut) {
    unsigned long nCode = 0;
    __try {
        size_t n = 0;
        while (n < nMax && sz[n]) ++n;
        *pOut = n;
        return true;
    } __except (nCode = GetExceptionCode(), EXCEPTION_EXECUTE_HANDLER) {}
    QZ_COMM_SEH_FAIL(nCode);
}
bool sehStr(const char* (*fn)(void), const char** pOut) {
    unsigned long nCode = 0;
    __try { *pOut = fn ? fn() : nullptr; return true; } __except (nCode = GetExceptionCode(), EXCEPTION_EXECUTE_HANDLER) {}
    QZ_COMM_SEH_FAIL(nCode);
}
bool sehUInt(unsigned int (*fn)(void), unsigned int* pOut) {
    unsigned long nCode = 0;
    __try { *pOut = fn ? fn() : 0u; return true; } __except (nCode = GetExceptionCode(), EXCEPTION_EXECUTE_HANDLER) {}
    QZ_COMM_SEH_FAIL(nCode);
}
bool sehValidate(const QuartzCommVTable* pVt, const char* szCfg, char* pOut, int nOut, int* pRc) {
    unsigned long nCode = 0;
    __try { *pRc = pVt->validate(szCfg, pOut, nOut); return true; } __except (nCode = GetExceptionCode(), EXCEPTION_EXECUTE_HANDLER) {}
    QZ_COMM_SEH_FAIL(nCode);
}
bool sehCreate(const QuartzCommVTable* pVt, void** pOut) {
    unsigned long nCode = 0;
    __try { *pOut = pVt->create(); return true; } __except (nCode = GetExceptionCode(), EXCEPTION_EXECUTE_HANDLER) {}
    QZ_COMM_SEH_FAIL(nCode);
}
bool sehStart(const QuartzCommVTable* pVt, void* h, const char* szCfg, const QuartzCommHostApi* pApi, char* pErr, int nErr, int* pRc) {
    unsigned long nCode = 0;
    __try { *pRc = pVt->start(h, szCfg, pApi, pErr, nErr); return true; } __except (nCode = GetExceptionCode(), EXCEPTION_EXECUTE_HANDLER) {}
    QZ_COMM_SEH_FAIL(nCode);
}
bool sehStop(const QuartzCommVTable* pVt, void* h) {
    unsigned long nCode = 0;
    __try { pVt->stop(h); return true; } __except (nCode = GetExceptionCode(), EXCEPTION_EXECUTE_HANDLER) {}
    QZ_COMM_SEH_FAIL(nCode);
}
bool sehDestroy(const QuartzCommVTable* pVt, void* h) {
    unsigned long nCode = 0;
    __try { pVt->destroy(h); return true; } __except (nCode = GetExceptionCode(), EXCEPTION_EXECUTE_HANDLER) {}
    QZ_COMM_SEH_FAIL(nCode);
}

// 20261020 ZJH 调插件一个返回字符串的函数并把结果拷出来（调、量长度、拷都在 SEH 里）；崩了返回假；空指针 = 空串
bool readPluginStr(const char* (*fn)(void), size_t nMax, QByteArray* pOut) {
    pOut->clear();                       // 20261020 ZJH 先清
    const char* sz = nullptr;            // 20261020 ZJH 插件给的指针
    if (!sehStr(fn, &sz)) return false;  // 20261020 ZJH 调的时候崩了
    if (!sz) return true;                // 20261020 ZJH 没有
    size_t nLen = 0;                     // 20261020 ZJH 长度
    if (!sehStrLen(sz, nMax, &nLen)) return false;   // 20261020 ZJH 野指针
    pOut->resize(static_cast<qsizetype>(nLen));
    return nLen == 0 || sehCopy(sz, pOut->data(), nLen);   // 20261020 ZJH 拷出来（之后只用宿主这一份）
}

// 20261020 ZJH 函数表大小：≥ 1.0 的大小且不超过宿主这一版
bool vtableSizeOk(unsigned int nStructSize) {
    return nStructSize >= static_cast<unsigned int>(QUARTZ_COMM_VTABLE_SIZE_V10) && nStructSize <= static_cast<unsigned int>(sizeof(QuartzCommVTable));
}

// 20261020 ZJH 插件的 C 字符串 → QString（空指针 = 空串）
QString fromC(const char* sz) {
    return sz ? QString::fromUtf8(sz) : QString();   // 20261020 ZJH UTF-8
}

// 20261020 ZJH 插件日志级别 → 程序日志级别
foundation::LogLevel logLevelOf(int nLevel) {
    if (nLevel <= QUARTZ_COMM_LOG_DEBUG) return foundation::LogLevel::Debug;   // 20261020 ZJH 调试
    if (nLevel == QUARTZ_COMM_LOG_INFO) return foundation::LogLevel::Info;     // 20261020 ZJH 信息
    if (nLevel == QUARTZ_COMM_LOG_WARN) return foundation::LogLevel::Warn;     // 20261020 ZJH 警告
    return foundation::LogLevel::Error;                                        // 20261020 ZJH 错误及以上
}

// 20261020 ZJH 实例日志一行里的级别字母（不翻译：D / I / W / E）
QChar levelLetter(int nLevel) {
    if (nLevel <= QUARTZ_COMM_LOG_DEBUG) return QLatin1Char('D');   // 20261020 ZJH 调试
    if (nLevel == QUARTZ_COMM_LOG_INFO) return QLatin1Char('I');    // 20261020 ZJH 信息
    if (nLevel == QUARTZ_COMM_LOG_WARN) return QLatin1Char('W');    // 20261020 ZJH 警告
    return QLatin1Char('E');                                        // 20261020 ZJH 错误
}

// 20261020 ZJH 调插件 validate（有的话）：缓冲不够按返回值重开一次；崩了 *pCrashed 真。
// Q15a 评审 A-M3：结果过大、两次调用不一致都当一条 error（宁可拦下启动，不静默放行）
CommValidation callValidate(const QuartzCommVTable* pVt, const QByteArray& json, bool* pCrashed) {
    CommValidation v;          // 20261020 ZJH 结论
    *pCrashed = false;         // 20261020 ZJH 先当没崩
    if (!pVt->validate) return v;   // 20261020 ZJH 插件不校验：只按声明收拾
    QByteArray buf(kValidateBytes, '\0');   // 20261020 ZJH 初始缓冲
    int nRc = 0;               // 20261020 ZJH 需要的字节数
    // 20261020 ZJH 第一次调
    if (!sehValidate(pVt, json.constData(), buf.data(), static_cast<int>(buf.size()), &nRc)) {
        *pCrashed = true;
        return v;
    }
    // 20261020 ZJH 过大：当错
    if (nRc > kValidateMaxBytes) {
        v.vecMessages.push_back(CommValidateMessage{QStringLiteral("error"), QCoreApplication::translate("CommPluginHost", "插件的校验结果过大（%1 字节）").arg(nRc)});
        return v;
    }
    // 20261020 ZJH 不够：按返回值开够再调一次
    if (nRc > buf.size()) {
        buf = QByteArray(nRc, '\0');
        if (!sehValidate(pVt, json.constData(), buf.data(), static_cast<int>(buf.size()), &nRc)) {
            *pCrashed = true;
            return v;
        }
        // 20261020 ZJH 第二次还说不够：两次不一致，当错
        if (nRc > buf.size()) {
            v.vecMessages.push_back(CommValidateMessage{QStringLiteral("error"), QCoreApplication::translate("CommPluginHost", "插件的校验结果两次不一致")});
            return v;
        }
    }
    if (nRc <= 0) return v;   // 20261020 ZJH 没写：没有消息
    // 20261020 ZJH 读不出：当一条警告（插件写坏了，不拦启动）
    if (!parseCommValidation(QByteArray(buf.constData()), &v)) {
        v = CommValidation{};
        v.vecMessages.push_back(CommValidateMessage{QStringLiteral("warning"), QStringLiteral("插件的校验结果读不出")});   // i18n: skip（日志 / 界面原文）
    }
    return v;   // 20261020 ZJH 交出
}

// 20261020 ZJH 校验结论里第一条 error 的话（整体消息优先，没有就说哪一项）
QString firstError(const CommValidation& v) {
    for (const CommValidateMessage& m : v.vecMessages) {
        if (m.strLevel == QStringLiteral("error")) return m.strText;   // 20261020 ZJH 整体
    }
    for (auto it = v.mapFields.constBegin(); it != v.mapFields.constEnd(); ++it) {
        if (it.value() == QStringLiteral("error")) return QCoreApplication::translate("CommPluginHost", "参数「%1」不合").arg(it.key());   // 20261020 ZJH 单项
    }
    return QString();   // 20261020 ZJH 没有
}

// 20261020 ZJH Q15a 评审 A-I1 / B-I1（取舍 T1-l）：坟场——拉黑实例的上下文放这里、进程退出前永不释放
// （插件线程可能还活着在用宿主表；同「DLL 绝不卸载」一个口径）。表本身也故意泄漏：静态析构期不碰它
std::vector<std::shared_ptr<void>>& graveyard() {
    static auto* s_pGrave = new std::vector<std::shared_ptr<void>>();   // 20261020 ZJH 只进不出
    return *s_pGrave;
}
QMutex& graveyardMutex() {
    static auto* s_pMutex = new QMutex();   // 20261020 ZJH 同上
    return *s_pMutex;
}

}   // namespace

// ===========================================================================
// 跨线程共享的状态
// ===========================================================================
struct CommPluginHost::Shared {
    QMutex                         mutexLive;          // 20261020 ZJH 护 vecLive 与 pReceiver
    QVector<std::shared_ptr<Live>> vecLive;            // 20261020 ZJH 运行着的实例（事件扇出）
    std::atomic<int>               nLive{0};           // 20261020 ZJH 运行着的实例数（收件箱锁外先看：一个都没有就不序列化）
    CommPluginHost*                pReceiver = nullptr;   // 20261020 ZJH 宿主（析构时先置空：之后插件的动作 / 日志不再排过去）
    CommResultStore                store;              // 20261020 ZJH 最近 N 条结果
    QMutex                         mutexSnap;          // 20261020 ZJH 护下面两份快照
    CommStatusSnapshot             snap;               // 20261020 ZJH 状态快照
    QByteArray                     strStatus = commStatusJson(CommStatusSnapshot{});   // 20261020 ZJH 状态 JSON
    QByteArray                     strRecipes = QByteArrayLiteral("[]");              // 20261020 ZJH 配方 JSON
    QByteArray                     strLayout = QByteArrayLiteral("[]");               // 20261020 ZJH Q15g-P1：结果区清单 JSON（getLayout）
    QMutex                         mutexLog;           // 20261020 ZJH 护 mapLog 与 setLogPending
    QHash<int, std::deque<QString>> mapLog;            // 20261020 ZJH 每实例的日志尾巴
    QSet<int>                      setLogPending;      // 20261020 ZJH 已排了 instanceLogChanged、还没发的实例（合并）

    // 20261020 ZJH 给全部运行着的实例放一个事件（任何线程）
    void broadcast(int nType, const QByteArray& json);
    // 20261020 ZJH 记一条实例日志（任何线程；门槛由调用方判）：进尾巴、进程序日志，再排一个信号到界面线程（同一实例排着的就不再排）
    void postLog(int nId, const QString& strName, int nLevel, const QString& strText);
};

// ===========================================================================
// 一个运行着的实例（宿主表的上下文）
// ===========================================================================
struct CommPluginHost::Live {
    std::shared_ptr<Shared> pShared;            // 20261020 ZJH 共享状态
    std::weak_ptr<Live>     wSelf;              // 20261020 ZJH 排动作时延长自己的寿命
    int                     nId = 0;            // 20261020 ZJH 实例编号
    QString                 strName;            // 20261020 ZJH 实例名
    QString                 strCaller;          // 20261020 ZJH 运行时的调用者名：「插件:<实例名>」
    quint32                 nGranted = 0;       // 20261020 ZJH 实际授予的访问等级
    int                     nLogLevel = QUARTZ_COMM_LOG_INFO;   // 20261020 ZJH 实例日志的门槛
    CommEventQueue          queue;              // 20261020 ZJH 事件队列
    QByteArray              strLast;            // 20261020 ZJH waitEvent 返回的那一份（有效到下一次 waitEvent）
    std::atomic<quint32>    nNextAction{1};     // 20261020 ZJH 下一个动作号
    std::atomic<int>        nInFlight{0};       // 20261020 ZJH 排着还没到界面线程的动作数（Q15a 评审 A-M6）
    std::atomic<bool>       bAccepting{true};   // 20261020 ZJH 还收不收动作 / 还发不发 ActionDone（停的那一刻置假）
    QuartzCommHostApi       api{};              // 20261020 ZJH 交给插件的宿主表

    // 20261020 ZJH 宿主表的七个回调（插件线程上调）
    static const char* apiWait(void* pCtx, int nTimeoutMs, int* pType);
    static int  apiQueue(void* pCtx, const char* szJson, unsigned int* pActionId, char* pErr, int nErrBytes);
    static int  apiStatus(void* pCtx, char* pOut, int nOutBytes);
    static int  apiRecipes(void* pCtx, char* pOut, int nOutBytes);
    static int  apiResult(void* pCtx, unsigned int nResultId, char* pOut, int nOutBytes);
    static int  apiResults(void* pCtx, int nMax, char* pOut, int nOutBytes);
    static void apiLog(void* pCtx, int nLevel, const char* szText);
    static int  apiLayout(void* pCtx, char* pOut, int nOutBytes);   // 20261020 ZJH Q15g-P1（通讯 ABI 1.2）：结果区清单
};

// ===========================================================================
// 汇集器的收件箱（工位线程 / 调 abortSingle 的线程上调，在汇集器的锁里：只往下拿仓库 / 快照 / 扇出的锁，绝不回头等汇集器）
// ===========================================================================
struct CommPluginHost::Inbox : vision::LineResultInbox {
    std::shared_ptr<Shared> pShared;   // 20261020 ZJH 共享状态（宿主先没了也还在）
    void deliver(const vision::LineResultRecord& rec) override {
        // 20261020 ZJH Q15a 评审 A-M9：一个运行着的实例都没有（没部署通讯插件的现场）：只记最近结果号，不序列化、不进仓库
        const bool bAny = pShared->nLive.load() > 0;
        {
            QMutexLocker locker(&pShared->mutexSnap);   // 20261020 ZJH 快照里的最近结果号
            pShared->snap.nLastResultId = rec.nResultId;
            if (bAny) pShared->strStatus = commStatusJson(pShared->snap);   // 20261020 ZJH 没人读就不写（起实例时宿主重写一次）
        }
        if (!bAny) return;
        const QByteArray json = commEventResult(rec);   // 20261020 ZJH 一次序列化，仓库与全部实例共用
        pShared->store.add(rec.nResultId, json);        // 20261020 ZJH 进仓库（getResult / getResults）
        pShared->broadcast(QUARTZ_COMM_EVENT_RESULT_READY, json);   // 20261020 ZJH 发给全部运行着的实例
    }
};

void CommPluginHost::Shared::broadcast(int nType, const QByteArray& json) {
    QMutexLocker locker(&mutexLive);   // 20261020 ZJH 与起停互斥
    for (const std::shared_ptr<Live>& p : vecLive) p->queue.push(nType, json);   // 20261020 ZJH 队列自己加锁、满了丢最旧
}

void CommPluginHost::Shared::postLog(int nId, const QString& strName, int nLevel, const QString& strText) {
    // 20261020 ZJH 一行：时刻、级别字母、原文
    const QString strLine = QStringLiteral("%1 %2 %3").arg(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss.zzz")), QString(levelLetter(nLevel)), strText);
    bool bPost = false;   // 20261020 ZJH 要不要排信号
    {
        QMutexLocker locker(&mutexLog);          // 20261020 ZJH 与读尾巴互斥
        std::deque<QString>& dq = mapLog[nId];   // 20261020 ZJH 这个实例的尾巴
        dq.push_back(strLine);
        while (static_cast<int>(dq.size()) > kCommLogTail) dq.pop_front();   // 20261020 ZJH 只留最近 200 条
        // 20261020 ZJH Q15a 评审 A-M6：同一实例已经排着一个信号就不再排（插件刷日志不会把界面线程的投递队列撑爆）
        if (!setLogPending.contains(nId)) {
            setLogPending.insert(nId);
            bPost = true;
        }
    }
    QZ_LOG(logLevelOf(nLevel), kLogTag, QStringLiteral("[%1] %2").arg(strName, strText));   // 20261020 ZJH 进程序日志（i18n: skip）
    if (!bPost) return;
    QMutexLocker locker(&mutexLive);   // 20261020 ZJH 护 pReceiver
    CommPluginHost* pHost = pReceiver; // 20261020 ZJH 排到宿主所在的界面线程上发信号（宿主先没了，Qt 丢掉这个排队调用）
    // 20261020 ZJH 宿主已在析构：不排（排着的标记留着也无所谓：没有人会再发）
    if (!pHost) return;
    Shared* pSelf = this;   // 20261020 ZJH 排过去的调用里清标记（宿主活着 = 共享状态活着）
    QMetaObject::invokeMethod(pHost, [pHost, pSelf, nId] {
        {
            QMutexLocker lk(&pSelf->mutexLog);
            pSelf->setLogPending.remove(nId);   // 20261020 ZJH 之后的日志再排新的
        }
        emit pHost->instanceLogChanged(nId);
    }, Qt::QueuedConnection);
}

const char* CommPluginHost::Live::apiWait(void* pCtx, int nTimeoutMs, int* pType) {
    Live* p = static_cast<Live*>(pCtx);   // 20261020 ZJH 这个实例
    int nType = QUARTZ_COMM_EVENT_NONE;   // 20261020 ZJH 类型
    QByteArray json;                      // 20261020 ZJH 载荷
    // 20261020 ZJH 等到超时（或队列关了、取完了）：没有事件
    if (!p->queue.wait(nTimeoutMs, &nType, &json)) {
        if (pType) *pType = QUARTZ_COMM_EVENT_NONE;
        return nullptr;
    }
    p->strLast = json;                    // 20261020 ZJH 留着到下一次 waitEvent（只有一条线程调）
    if (pType) *pType = nType;            // 20261020 ZJH 类型
    return p->strLast.constData();        // 20261020 ZJH 以 0 结尾的 UTF-8
}

int CommPluginHost::Live::apiQueue(void* pCtx, const char* szJson, unsigned int* pActionId, char* pErr, int nErrBytes) {
    Live* p = static_cast<Live*>(pCtx);   // 20261020 ZJH 这个实例
    // 20261020 ZJH 只有监视权限：拒
    if ((p->nGranted & kCommAccessControl) == 0) {
        quartzCommCopyStr(pErr, nErrBytes, "这个实例只有监视权限，不能发动作");   // i18n: skip（给插件）
        return 1;
    }
    // 20261020 ZJH 实例正在停：拒
    if (!p->bAccepting.load()) {
        quartzCommCopyStr(pErr, nErrBytes, "实例正在停");   // i18n: skip（给插件）
        return 2;
    }
    CommAction act;    // 20261020 ZJH 解析出来的动作
    QString strWhy;    // 20261020 ZJH 拒因
    // 20261020 ZJH 读不出 / 认不出：拒
    if (!parseCommAction(QByteArray(szJson ? szJson : ""), &act, &strWhy)) {
        quartzCommCopyStr(pErr, nErrBytes, strWhy.toUtf8().constData());
        return 3;
    }
    // 20261020 ZJH Q15a 评审 A-M6：在途太多（界面线程没跟上 / 插件死循环发动作）：拒，插件自己慢下来
    if (p->nInFlight.load() >= kCommMaxActionsInFlight) {
        quartzCommCopyStr(pErr, nErrBytes, "在途动作太多");   // i18n: skip（给插件）
        return 5;
    }
    const std::shared_ptr<Live> pSelf = p->wSelf.lock();   // 20261020 ZJH 排过去的调用持有自己（插件合法持有上下文时一定还有强引用）
    QMutexLocker locker(&p->pShared->mutexLive);           // 20261020 ZJH 护 pReceiver
    // 20261020 ZJH 宿主已退出：拒
    if (!p->pShared->pReceiver) {
        quartzCommCopyStr(pErr, nErrBytes, "宿主已退出");   // i18n: skip（给插件）
        return 4;
    }
    const quint32 nId = p->nNextAction.fetch_add(1);   // 20261020 ZJH 分动作号（每实例从 1 起）
    if (pActionId) *pActionId = nId;                   // 20261020 ZJH 交给插件
    ++p->nInFlight;                                    // 20261020 ZJH 在途 +1（到了界面线程 -1）
    CommPluginHost* pHost = p->pShared->pReceiver;     // 20261020 ZJH 界面线程上的宿主
    // 20261020 ZJH 排到界面线程执行（运行时是界面线程上的对象）
    QMetaObject::invokeMethod(pHost, [pHost, pSelf, act, nId] { pHost->runAction(pSelf, act, nId); }, Qt::QueuedConnection);
    return 0;   // 20261020 ZJH 入队了
}

int CommPluginHost::Live::apiStatus(void* pCtx, char* pOut, int nOutBytes) {
    Live* p = static_cast<Live*>(pCtx);               // 20261020 ZJH 这个实例
    QMutexLocker locker(&p->pShared->mutexSnap);      // 20261020 ZJH 与界面线程更新快照互斥
    return quartzCommPutStr(pOut, nOutBytes, p->pShared->strStatus.constData());   // 20261020 ZJH 放得下才写
}

int CommPluginHost::Live::apiRecipes(void* pCtx, char* pOut, int nOutBytes) {
    Live* p = static_cast<Live*>(pCtx);               // 20261020 ZJH 这个实例
    QMutexLocker locker(&p->pShared->mutexSnap);      // 20261020 ZJH 与界面线程更新快照互斥
    return quartzCommPutStr(pOut, nOutBytes, p->pShared->strRecipes.constData());
}

// 20261020 ZJH Q15g-P1：结果区清单（快照：清单换了宿主先换快照再发 LayoutChanged）
int CommPluginHost::Live::apiLayout(void* pCtx, char* pOut, int nOutBytes) {
    Live* p = static_cast<Live*>(pCtx);               // 20261020 ZJH 这个实例
    QMutexLocker locker(&p->pShared->mutexSnap);      // 20261020 ZJH 与清单监听更新快照互斥
    return quartzCommPutStr(pOut, nOutBytes, p->pShared->strLayout.constData());
}

int CommPluginHost::Live::apiResult(void* pCtx, unsigned int nResultId, char* pOut, int nOutBytes) {
    Live* p = static_cast<Live*>(pCtx);                       // 20261020 ZJH 这个实例
    const QByteArray json = p->pShared->store.get(nResultId);  // 20261020 ZJH 仓库自己加锁
    if (json.isEmpty()) return 0;                              // 20261020 ZJH 查不到
    return quartzCommPutStr(pOut, nOutBytes, json.constData());
}

int CommPluginHost::Live::apiResults(void* pCtx, int nMax, char* pOut, int nOutBytes) {
    Live* p = static_cast<Live*>(pCtx);                         // 20261020 ZJH 这个实例
    const QByteArray json = p->pShared->store.latest(nMax);      // 20261020 ZJH 旧的在前
    return quartzCommPutStr(pOut, nOutBytes, json.constData());
}

void CommPluginHost::Live::apiLog(void* pCtx, int nLevel, const char* szText) {
    Live* p = static_cast<Live*>(pCtx);   // 20261020 ZJH 这个实例
    if (nLevel < p->nLogLevel) return;    // 20261020 ZJH 低于门槛：不记
    p->pShared->postLog(p->nId, p->strName, nLevel, fromC(szText));   // 20261020 ZJH 进尾巴与程序日志
}

// ===========================================================================
// 构造 / 析构
// ===========================================================================
CommPluginHost::CommPluginHost(vision::LineRuntime* pRuntime, vision::LineResultHub* pHub, QObject* pParent)
    : QObject(pParent), m_pRuntime(pRuntime), m_pHub(pHub), m_pShared(std::make_shared<Shared>()) {
    m_pShared->pReceiver = this;   // 20261020 ZJH 插件的动作 / 日志排到本对象
    // 20261020 ZJH 结果：挂收件箱（汇集器只弱持有，宿主持有强引用）
    if (m_pHub) {
        m_pInbox = std::make_shared<Inbox>();
        m_pInbox->pShared = m_pShared;
        m_pHub->addInbox(m_pInbox);
        // 20261020 ZJH Q15g-P1（设计 2026-10-20-quartz-q15g-opcua-design R1）：结果区清单——换了先换快照、再发 LayoutChanged。
        // 评审 A：先挂监听再填快照（反过来中间换的那一次会漏）；评审 A-I2 / B-I3：内容没变不发（每次装配都会 setLayout，插件每次重建节点会让订阅失效）
        std::weak_ptr<Shared> wShared = m_pShared;   // 20261020 ZJH 弱引用（宿主先没了也不悬空；析构时也会摘掉）
        vision::LineResultHub* pHubRaw = m_pHub;     // 20261020 ZJH 回调里回头读清单（宿主析构时摘监听，汇集器在回调期间一定活着）
        m_nLayoutToken = m_pHub->addLayoutListener([wShared, pHubRaw] {
            const std::shared_ptr<Shared> p = wShared.lock();   // 20261020 ZJH 宿主还在
            if (!p) return;
            const QByteArray json = commLayoutJson(pHubRaw->layout());   // 20261020 ZJH 锁外算（监听在汇集器锁外调）
            {
                QMutexLocker locker(&p->mutexSnap);
                if (p->strLayout == json) return;   // 20261020 ZJH 没变：不发（同 RecipesChanged 去重）
                p->strLayout = json;   // 20261020 ZJH 先换快照（插件收到事件就查，读到的是新的）
            }
            if (p->nLive.load() > 0) p->broadcast(QUARTZ_COMM_EVENT_LAYOUT_CHANGED, QByteArrayLiteral("{}"));   // 20261020 ZJH 再发事件
        });
        const QByteArray jsonNow = commLayoutJson(m_pHub->layout());   // 20261020 ZJH 挂上之后再填此刻的
        QMutexLocker locker(&m_pShared->mutexSnap);
        m_pShared->strLayout = jsonNow;
    }
    // 20261020 ZJH 运行时：状态 / 错误 → 事件；起点照此刻（不为构造前的变化补事件）
    if (m_pRuntime) {
        connect(m_pRuntime, &vision::LineRuntime::stateChanged, this, &CommPluginHost::onRuntimeChanged);
        connect(m_pRuntime, &vision::LineRuntime::errorRaised, this, &CommPluginHost::onRuntimeError);
        m_eLastState = m_pRuntime->state();                  // 20261020 ZJH 起点状态
        m_nLastStateCode = m_pRuntime->stateCode();          // 20261020 ZJH 起点状态码
        m_nLastRecipeNo = m_pRuntime->preparedRecipeNo();    // 20261020 ZJH 起点配方号
    }
    onRuntimeChanged();   // 20261020 ZJH 先填一次快照（没有运行着的实例，不会发事件）
}

CommPluginHost::~CommPluginHost() {
    if (m_pHub && m_nLayoutToken) m_pHub->removeLayoutListener(m_nLayoutToken);   // 20261020 ZJH Q15g-P1：摘掉清单监听（汇集器可能比宿主活得久）
    stopAll();   // 20261020 ZJH 停全部实例（插件线程都 join 了）
    QMutexLocker locker(&m_pShared->mutexLive);   // 20261020 ZJH 之后再到的日志 / 动作不排过来
    m_pShared->pReceiver = nullptr;
}

int CommPluginHost::graveyardSizeForTest() {
    QMutexLocker locker(&graveyardMutex());          // 20261020 ZJH 与入土互斥
    return static_cast<int>(graveyard().size());     // 20261020 ZJH 几份
}

// ===========================================================================
// 插件
// ===========================================================================
int CommPluginHost::loadAll(const QString& strDir) {
    QDir dir(strDir);   // 20261020 ZJH 插件目录
    // 20261020 ZJH 目录不在：没部署通讯插件是正常场景，只记一条
    if (!dir.exists()) {
        QZ_LOGI(kLogTag, QStringLiteral("插件目录不在：%1").arg(strDir));   // i18n: skip
        return 0;
    }
    QStringList lstFiles = dir.entryList({QStringLiteral("*.dll")}, QDir::Files);   // 20261020 ZJH 全部 DLL
    std::sort(lstFiles.begin(), lstFiles.end());   // 20261020 ZJH 加载顺序可复现：重名谁赢不取决于文件系统
    int nLoaded = 0;   // 20261020 ZJH 本次成功几个
    for (const QString& strFile : lstFiles) {
        const QString strPath = dir.absoluteFilePath(strFile);   // 20261020 ZJH 绝对路径
        if (m_setSeen.contains(strPath)) continue;               // 20261020 ZJH 同一文件绝不加载两次
        m_setSeen.insert(strPath);
        CommPluginRecord rec;   // 20261020 ZJH 这个 DLL 的结论
        rec.strFile = strPath;
        // 20261020 ZJH 记下没加载的原因（日志 + 记录）
        auto skip = [this, &rec, &strFile](const QString& strWhy) {
            rec.strReason = strWhy;
            QZ_LOGW(kLogTag, QStringLiteral("%1 没加载：%2").arg(strFile, strWhy));   // i18n: skip
            m_vecRecords.push_back(rec);
        };
        void* hModule = vision::loadDevicePluginDll(strPath, kLogTag, &rec.strReason);   // 20261020 ZJH 清单运行时目录、SEH
        if (!hModule) {
            skip(rec.strReason);
            continue;
        }
        // 20261020 ZJH 从这里起模块常驻到进程退出：核验不过也不卸载（插件可能已起后台线程）
        const auto pFnVersion = reinterpret_cast<AbiVersionFn>(vision::devicePluginSymbol(hModule, kAbiVersionFnName));
        const auto pFnVTable = reinterpret_cast<VTableFn>(vision::devicePluginSymbol(hModule, kVTableFnName));
        if (!pFnVersion || !pFnVTable) {
            skip(QStringLiteral("缺少导出函数 %1 / %2").arg(QLatin1String(kAbiVersionFnName), QLatin1String(kVTableFnName)));   // i18n: skip
            continue;
        }
        unsigned int nVersion = 0;   // 20261020 ZJH 插件编译时的 ABI 版本
        if (!sehVersion(pFnVersion, &nVersion)) {
            skip(QStringLiteral("取版本号时插件异常"));   // i18n: skip
            continue;
        }
        const unsigned int nMajor = QUARTZ_COMM_ABI_MAJOR(nVersion);   // 20261020 ZJH 插件主版本
        const unsigned int nMinor = QUARTZ_COMM_ABI_MINOR(nVersion);   // 20261020 ZJH 插件次版本
        rec.strAbiVersion = QStringLiteral("%1.%2").arg(nMajor).arg(nMinor);
        // 20261020 ZJH 主版本不等：拒
        if (nMajor != QUARTZ_COMM_ABI_MAJOR(QUARTZ_COMM_ABI_VERSION)) {
            skip(QStringLiteral("插件主版本 %1，宿主主版本 %2").arg(nMajor).arg(QUARTZ_COMM_ABI_MAJOR(QUARTZ_COMM_ABI_VERSION)));   // i18n: skip
            continue;
        }
        // 20261020 ZJH 次版本比宿主新：拒（它可能依赖宿主不认识的尾部字段）
        if (nMinor > QUARTZ_COMM_ABI_MINOR(QUARTZ_COMM_ABI_VERSION)) {
            skip(QStringLiteral("插件次版本 %1 高于宿主 %2").arg(nMinor).arg(QUARTZ_COMM_ABI_MINOR(QUARTZ_COMM_ABI_VERSION)));   // i18n: skip
            continue;
        }
        const QuartzCommVTable* pTheirs = nullptr;   // 20261020 ZJH 插件的函数表（可能是野指针）
        unsigned int nSize = 0;                      // 20261020 ZJH 插件报的表大小
        if (!sehVTable(pFnVTable, &pTheirs) || (pTheirs && !sehReadSize(pTheirs, &nSize))) {
            skip(QStringLiteral("取函数表时插件异常"));   // i18n: skip
            continue;
        }
        // 20261020 ZJH 函数表为空、大小不符：拒
        if (!pTheirs || !vtableSizeOk(nSize)) {
            skip(QStringLiteral("函数表为空或大小不符（%1 字节）").arg(nSize));   // i18n: skip
            continue;
        }
        // 20261020 ZJH Q15a 评审 A-M8：在 SEH 里拷一份宿主自己的副本（插件之后改它、或表在插件的可写段被踩都不影响宿主），之后只用副本；
        // 插件按旧的次版本编译时表短，副本尾部的新函数指针为空（用前判空）
        QuartzCommVTable vt{};
        if (!sehCopy(pTheirs, &vt, nSize)) {
            skip(QStringLiteral("取函数表时插件异常"));   // i18n: skip
            continue;
        }
        vt.nStructSize = nSize;
        // 20261020 ZJH 缺必需的函数：拒（点名）
        QStringList lstMissing;
        if (!vt.name) lstMissing << QStringLiteral("name");
        if (!vt.create) lstMissing << QStringLiteral("create");
        if (!vt.destroy) lstMissing << QStringLiteral("destroy");
        if (!vt.start) lstMissing << QStringLiteral("start");
        if (!vt.stop) lstMissing << QStringLiteral("stop");
        if (!lstMissing.isEmpty()) {
            skip(QStringLiteral("函数表缺 %1").arg(lstMissing.join(QStringLiteral("、"))));   // i18n: skip
            continue;
        }
        QByteArray strName, strVer, strDesc;   // 20261020 ZJH 插件信息（拷出来的）
        unsigned int nCaps = 0;                // 20261020 ZJH 能力
        if (!readPluginStr(vt.name, kInfoMaxBytes, &strName) || !readPluginStr(vt.version, kInfoMaxBytes, &strVer) ||
            !readPluginStr(vt.description, kInfoMaxBytes, &strDesc) || !sehUInt(vt.capabilities, &nCaps)) {
            skip(QStringLiteral("取插件信息时插件异常"));   // i18n: skip
            continue;
        }
        rec.strName = QString::fromUtf8(strName).trimmed();
        rec.strVersion = QString::fromUtf8(strVer);
        rec.strDescription = QString::fromUtf8(strDesc);
        rec.nCapabilities = nCaps & kCommAccessBoth;   // 20261020 ZJH 只认两位
        // 20261020 ZJH 没报名字：拒
        if (rec.strName.isEmpty()) {
            skip(QStringLiteral("插件没报名字"));   // i18n: skip
            continue;
        }
        // 20261020 ZJH 重名：后来的拒，点名谁先登记
        if (m_mapVt.contains(rec.strName)) {
            const auto itOwner = std::find_if(m_vecRecords.cbegin(), m_vecRecords.cend(), [&rec](const CommPluginRecord& r) { return r.bLoaded && r.strName == rec.strName; });
            skip(QStringLiteral("插件名 %1 已由 %2 提供").arg(rec.strName, itOwner != m_vecRecords.cend() ? itOwner->strFile : QStringLiteral("?")));   // i18n: skip
            continue;
        }
        m_dqVtCopies.push_back(vt);                          // 20261020 ZJH 副本（deque：地址稳定）
        m_mapVt.insert(rec.strName, &m_dqVtCopies.back());   // 20261020 ZJH 登记副本
        rec.bLoaded = true;
        ++nLoaded;
        QZ_LOGI(kLogTag, QStringLiteral("%1 已加载：%2 %3（ABI %4）").arg(strFile, rec.strName, rec.strVersion, rec.strAbiVersion));   // i18n: skip
        m_vecRecords.push_back(rec);
    }
    return nLoaded;   // 20261020 ZJH 本次成功几个
}

const QuartzCommVTable* CommPluginHost::vtableOf(const QString& strName) const {
    return m_mapVt.value(strName, nullptr);   // 20261020 ZJH 没有 = 空
}

void CommPluginHost::registerVTableForTest(const QString& strName, const QuartzCommVTable* pVt) {
    m_mapVt.insert(strName, pVt);   // 20261020 ZJH 同名覆盖
}

QVector<CommParamSpec> CommPluginHost::paramSpecsOf(const QString& strPlugin, QStringList* pWarnings, bool* pCrashed) const {
    if (pCrashed) *pCrashed = false;   // 20261020 ZJH 先当没崩
    QVector<CommParamSpec> vec;   // 20261020 ZJH 解析出来的
    const QuartzCommVTable* pVt = vtableOf(strPlugin);   // 20261020 ZJH 函数表
    if (!pVt || !pVt->paramSpecs) return vec;            // 20261020 ZJH 没有插件 / 没有参数
    QByteArray json;                                     // 20261020 ZJH 声明 JSON（拷出来的）
    // 20261020 ZJH 取声明时插件崩了：当没有参数、提醒、告诉调用方（起实例时拉黑：Q15a 评审 B-M3）
    if (!readPluginStr(pVt->paramSpecs, kSpecsMaxBytes, &json)) {
        if (pWarnings) *pWarnings << QStringLiteral("取参数声明时插件异常");   // i18n: skip
        if (pCrashed) *pCrashed = true;
        return vec;
    }
    QString strErr;   // 20261020 ZJH 整份写坏的原因
    if (!parseCommParamSpecs(json, &vec, pWarnings, &strErr) && pWarnings) *pWarnings << strErr;
    return vec;   // 20261020 ZJH 交出
}

// ===========================================================================
// 配置
// ===========================================================================
bool CommPluginHost::loadConfig(const QString& strPath, QString* pErr) {
    CommPluginsConfig cfg;   // 20261020 ZJH 读出来的
    m_strConfigPath = strPath;   // 20261020 ZJH 写回用（读坏了也记下：存盘前先备份它）
    // 20261020 ZJH 读不了：实例表不变；标记读坏过（Q15a 评审 B-M6：之后存盘不直接盖掉现场还能修的文件）
    QString strErr;   // 20261020 ZJH 读坏的原因（也交给调用方）
    if (!loadCommPluginsConfig(strPath, &cfg, &strErr)) {
        m_bConfigBroken = true;
        m_strConfigError = strErr;   // 20261020 ZJH Q15b 评审 B-I4：界面要说
        if (pErr) *pErr = strErr;
        return false;
    }
    m_bConfigBroken = false;     // 20261020 ZJH 读成了
    setConfig(cfg);              // 20261020 ZJH 换上
    return true;                 // 20261020 ZJH 读成了
}

void CommPluginHost::setConfig(const CommPluginsConfig& cfg) {
    for (int i = 0; i < m_vecInst.size(); ++i) stopLocked(m_vecInst[i]);   // 20261020 ZJH 运行着的先停（按下标：Q15a 评审 A-M11）
    m_vecInst.clear();   // 20261020 ZJH 换表（拉黑实例的上下文已经进了坟场，放掉实例本身无妨）
    for (const CommInstanceConfig& c : cfg.vecInstances) {
        Instance inst;   // 20261020 ZJH 一个实例（停着）
        inst.cfg = c;
        m_vecInst.push_back(inst);
    }
    for (const QString& w : cfg.lstWarnings) QZ_LOGW(kLogTag, QStringLiteral("配置：%1").arg(w));   // 20261020 ZJH 修复过的地方进日志（i18n: skip）
    updateRemoteBit();   // 20261020 ZJH 都停了：撤受控位（接管随之结束——界面「导入」要提示）
    notifyChanged();     // 20261020 ZJH 界面刷新
}

bool CommPluginHost::saveConfig(QString* pErr) {
    const QString strPath = m_strConfigPath.isEmpty() ? commPluginsConfigPath() : m_strConfigPath;   // 20261020 ZJH 读的那个，没读过用缺省位置
    // 20261020 ZJH 那个文件读坏过：先备份成 .bad（覆盖上一份 .bad），备份不成不写
    if (m_bConfigBroken && QFile::exists(strPath)) {
        const QString strBad = strPath + QStringLiteral(".bad");   // 20261020 ZJH 备份名
        QFile::remove(strBad);
        if (!QFile::copy(strPath, strBad)) {
            if (pErr) *pErr = QCoreApplication::translate("CommPluginHost", "原配置读坏过，备份成 %1 没成，先不写").arg(strBad);
            return false;
        }
        QZ_LOGW(kLogTag, QStringLiteral("读坏过的配置已备份：%1").arg(strBad));   // i18n: skip
    }
    if (!saveCommPluginsConfig(strPath, config(), pErr)) return false;   // 20261020 ZJH 先写临时文件再换名
    m_bConfigBroken = false;   // 20261020 ZJH 写成了：之后正常覆盖
    return true;
}

CommPluginsConfig CommPluginHost::config() const {
    CommPluginsConfig cfg;   // 20261020 ZJH 此刻的配置
    for (const Instance& inst : m_vecInst) cfg.vecInstances.push_back(inst.cfg);   // 20261020 ZJH 按编号排（表本身有序）
    return cfg;
}

// ===========================================================================
// 实例
// ===========================================================================
CommPluginHost::Instance* CommPluginHost::findInstance(int nId) {
    for (Instance& inst : m_vecInst) {
        if (inst.cfg.nId == nId) return &inst;   // 20261020 ZJH 找到
    }
    return nullptr;   // 20261020 ZJH 没有
}

const CommPluginHost::Instance* CommPluginHost::findInstance(int nId) const {
    for (const Instance& inst : m_vecInst) {
        if (inst.cfg.nId == nId) return &inst;   // 20261020 ZJH 找到
    }
    return nullptr;   // 20261020 ZJH 没有
}

int CommPluginHost::addInstance(const CommInstanceConfig& cfgIn, QString* pErr) {
    CommInstanceConfig c = cfgIn;   // 20261020 ZJH 收拾后的
    c.strPlugin = c.strPlugin.trimmed();
    // 20261020 ZJH 没写插件：拒
    if (c.strPlugin.isEmpty()) {
        if (pErr) *pErr = QCoreApplication::translate("CommPluginHost", "没选插件");
        return 0;
    }
    if (c.nId <= 0) c.nId = commNextInstanceId(config());   // 20261020 ZJH 自动给号（顶到上限时从 1 找空号）
    // 20261020 ZJH 编号已有：拒
    if (findInstance(c.nId)) {
        if (pErr) *pErr = QCoreApplication::translate("CommPluginHost", "编号 %1 已有实例").arg(c.nId);
        return 0;
    }
    // 20261020 ZJH 访问等级要至少一位、级别要认得
    if ((c.nAccess & kCommAccessBoth) == 0 || !commLogLevelFromName(c.strLogLevel, nullptr)) {
        if (pErr) *pErr = QCoreApplication::translate("CommPluginHost", "访问等级或日志级别不对");
        return 0;
    }
    c.nAccess &= kCommAccessBoth;   // 20261020 ZJH 只留认得的位
    c.strName = c.strName.trimmed().left(kCommNameMaxChars);   // 20261020 ZJH 去空白、截断
    if (c.strName.isEmpty()) c.strName = QStringLiteral("%1 %2").arg(c.strPlugin).arg(c.nId);   // 20261020 ZJH 缺省名
    // 20261020 ZJH 重名（不分大小写）：拒——审计里「插件:<实例名>」要认得出是哪一个
    for (const Instance& o : m_vecInst) {
        if (o.cfg.strName.compare(c.strName, Qt::CaseInsensitive) == 0) {
            if (pErr) *pErr = QCoreApplication::translate("CommPluginHost", "实例名「%1」已有").arg(c.strName);
            return 0;
        }
    }
    Instance inst;   // 20261020 ZJH 新实例（停着）
    inst.cfg = c;
    // 20261020 ZJH 按编号插进去（表保持有序）
    const auto it = std::find_if(m_vecInst.begin(), m_vecInst.end(), [&c](const Instance& o) { return o.cfg.nId > c.nId; });
    m_vecInst.insert(it, inst);
    appendLog(c.nId, QUARTZ_COMM_LOG_INFO, QStringLiteral("已添加（插件 %1）").arg(c.strPlugin));   // i18n: skip
    notifyChanged();   // 20261020 ZJH 界面刷新
    return c.nId;      // 20261020 ZJH 编号
}

bool CommPluginHost::updateInstance(const CommInstanceConfig& cfgIn, QString* pErr) {
    Instance* pInst = findInstance(cfgIn.nId);   // 20261020 ZJH 要改的
    // 20261020 ZJH 没有：拒
    if (!pInst) {
        if (pErr) *pErr = QCoreApplication::translate("CommPluginHost", "没有编号 %1 的实例").arg(cfgIn.nId);
        return false;
    }
    // 20261020 ZJH 插件不许改（参数是按插件声明的）
    if (cfgIn.strPlugin.trimmed() != pInst->cfg.strPlugin) {
        if (pErr) *pErr = QCoreApplication::translate("CommPluginHost", "实例的插件不能改：删了重新添加");
        return false;
    }
    // 20261020 ZJH 访问等级 / 级别
    if ((cfgIn.nAccess & kCommAccessBoth) == 0 || !commLogLevelFromName(cfgIn.strLogLevel, nullptr)) {
        if (pErr) *pErr = QCoreApplication::translate("CommPluginHost", "访问等级或日志级别不对");
        return false;
    }
    CommInstanceConfig c = cfgIn;   // 20261020 ZJH 收拾后的
    c.strPlugin = pInst->cfg.strPlugin;
    c.nAccess &= kCommAccessBoth;
    c.strName = c.strName.trimmed().left(kCommNameMaxChars);
    if (c.strName.isEmpty()) c.strName = QStringLiteral("%1 %2").arg(c.strPlugin).arg(c.nId);
    // 20261020 ZJH 与别的实例重名：拒
    for (const Instance& o : m_vecInst) {
        if (o.cfg.nId != c.nId && o.cfg.strName.compare(c.strName, Qt::CaseInsensitive) == 0) {
            if (pErr) *pErr = QCoreApplication::translate("CommPluginHost", "实例名「%1」已有").arg(c.strName);
            return false;
        }
    }
    const bool bWasRunning = pInst->eState == CommInstanceState::Running;   // 20261020 ZJH 改之前在跑
    // 20261020 ZJH Q15a 评审 A-I2：停了马上照原样再起——受控位在这一停一起之间不算（不然唯一的 control 实例一停，受控位清零、
    // 界面的接管随之结束，再起来时产线又受插件控制而界面已经不在接管：外部系统能启停、工程师以为自己握着控制权）
    ++m_nRemoteHold;
    stopLocked(*pInst);          // 20261020 ZJH 先停（参数要重新交给插件）
    pInst->cfg = c;              // 20261020 ZJH 换上
    if (pInst->eState == CommInstanceState::Failed && !pInst->bPoisoned) {   // 20261020 ZJH 改了配置：上一次的出错作废
        pInst->eState = CommInstanceState::Stopped;
        pInst->strError.clear();
    }
    appendLog(c.nId, QUARTZ_COMM_LOG_INFO, QStringLiteral("配置已改"));   // i18n: skip
    bool bOk = true;   // 20261020 ZJH 结论
    if (bWasRunning) bOk = startInstance(c.nId, pErr);   // 20261020 ZJH 原来在跑：照原样再起（起不来的原因交给调用方）
    --m_nRemoteHold;
    updateRemoteBit();   // 20261020 ZJH 最后算一次（再起成了 = 位没动过；没起来 = 这时才撤）
    notifyChanged();     // 20261020 ZJH 界面刷新
    return bOk;
}

bool CommPluginHost::removeInstance(int nId, QString* pErr) {
    const auto it = std::find_if(m_vecInst.begin(), m_vecInst.end(), [nId](const Instance& o) { return o.cfg.nId == nId; });   // 20261020 ZJH 要删的
    // 20261020 ZJH 没有：拒
    if (it == m_vecInst.end()) {
        if (pErr) *pErr = QCoreApplication::translate("CommPluginHost", "没有编号 %1 的实例").arg(nId);
        return false;
    }
    stopLocked(*it);   // 20261020 ZJH 先停（拉黑实例的上下文已在坟场：放掉实例本身无妨）
    const QString strName = it->cfg.strName;   // 20261020 ZJH 留痕用
    // 20261020 ZJH 停的时候没有回调能动实例表（信号都排队了）；保险起见按编号重找一次再删
    const auto it2 = std::find_if(m_vecInst.begin(), m_vecInst.end(), [nId](const Instance& o) { return o.cfg.nId == nId; });
    if (it2 != m_vecInst.end()) m_vecInst.erase(it2);
    {
        QMutexLocker locker(&m_pShared->mutexLog);   // 20261020 ZJH 日志尾巴一起删
        m_pShared->mapLog.remove(nId);
    }
    QZ_LOGI(kLogTag, QStringLiteral("实例「%1」已删除").arg(strName));   // i18n: skip
    updateRemoteBit();   // 20261020 ZJH 受控位跟着
    notifyChanged();     // 20261020 ZJH 界面刷新
    return true;
}

bool CommPluginHost::setInstanceEnabled(int nId, bool bOn) {
    Instance* pInst = findInstance(nId);   // 20261020 ZJH 要改的
    if (!pInst) return false;              // 20261020 ZJH 没有
    if (pInst->cfg.bEnabled == bOn) return true;   // 20261020 ZJH 没变
    pInst->cfg.bEnabled = bOn;             // 20261020 ZJH 只改这一项（运行中的不重起）
    notifyChanged();                       // 20261020 ZJH 界面刷新
    return true;
}

bool CommPluginHost::startInstance(int nId, QString* pErr) {
    Instance* pInst = findInstance(nId);   // 20261020 ZJH 要起的
    // 20261020 ZJH 没有：拒
    if (!pInst) {
        if (pErr) *pErr = QCoreApplication::translate("CommPluginHost", "没有编号 %1 的实例").arg(nId);
        return false;
    }
    Instance& inst = *pInst;
    if (inst.eState == CommInstanceState::Running) return true;   // 20261020 ZJH 已在跑
    // 20261020 ZJH 崩过：这个进程里再不碰它
    if (inst.bPoisoned) {
        if (pErr) *pErr = QCoreApplication::translate("CommPluginHost", "插件出过异常，重启程序之后才能再起");
        return false;
    }
    // 20261020 ZJH 失败一律置出错、记日志、发通知，原因交给调用方
    auto refuse = [this, &inst, pErr](const QString& strWhy, bool bPoison) {
        failInstance(inst, strWhy, bPoison);
        if (pErr) *pErr = strWhy;
        return false;
    };
    const QuartzCommVTable* pVt = vtableOf(inst.cfg.strPlugin);   // 20261020 ZJH 函数表
    if (!pVt) return refuse(QCoreApplication::translate("CommPluginHost", "插件「%1」没加载").arg(inst.cfg.strPlugin), false);
    // 20261020 ZJH 按声明收拾参数（修复过的地方进实例日志）；取声明时崩了：拉黑（不拿全缺省参数硬起：Q15a 评审 B-M3）
    QStringList lstWarn;      // 20261020 ZJH 收拾时的提醒
    bool bSpecsCrashed = false;   // 20261020 ZJH 取声明时崩没崩
    const QVector<CommParamSpec> vecSpecs = paramSpecsOf(inst.cfg.strPlugin, &lstWarn, &bSpecsCrashed);
    if (bSpecsCrashed) return refuse(QCoreApplication::translate("CommPluginHost", "插件异常（paramSpecs）"), true);
    const QJsonObject objParams = tidyCommParams(vecSpecs, inst.cfg.objParams, &lstWarn);
    for (const QString& w : lstWarn) appendLog(inst.cfg.nId, QUARTZ_COMM_LOG_WARN, w);
    unsigned int nCaps = 0;   // 20261020 ZJH 插件能做什么
    if (!sehUInt(pVt->capabilities, &nCaps)) return refuse(QCoreApplication::translate("CommPluginHost", "插件异常（capabilities）"), true);
    const quint32 nGranted = inst.cfg.nAccess & nCaps & kCommAccessBoth;   // 20261020 ZJH 实际授予 = 要的 ∩ 能的
    // 20261020 ZJH 一位都不剩：拒（说清插件能什么、要的是什么）
    if (nGranted == 0) {
        return refuse(QCoreApplication::translate("CommPluginHost", "插件不支持所要的访问等级（插件能做：%1；要：%2）").arg(commAccessName(nCaps), commAccessName(inst.cfg.nAccess)), false);
    }
    const QByteArray strCfg = commStartConfigJson(inst.cfg, nGranted, objParams);   // 20261020 ZJH 交给插件的配置
    // 20261020 ZJH 插件校验：有 error 不起
    bool bCrashed = false;   // 20261020 ZJH 校验时崩没崩
    const CommValidation v = callValidate(pVt, strCfg, &bCrashed);
    if (bCrashed) return refuse(QCoreApplication::translate("CommPluginHost", "插件异常（validate）"), true);
    for (const CommValidateMessage& m : v.vecMessages) {
        appendLog(inst.cfg.nId, m.strLevel == QStringLiteral("error") ? QUARTZ_COMM_LOG_ERROR : (m.strLevel == QStringLiteral("warning") ? QUARTZ_COMM_LOG_WARN : QUARTZ_COMM_LOG_INFO), m.strText);
    }
    if (v.hasError()) return refuse(QCoreApplication::translate("CommPluginHost", "配置没通过插件校验：%1").arg(firstError(v)), false);
    // 20261020 ZJH 新句柄
    void* h = nullptr;
    if (!sehCreate(pVt, &h)) return refuse(QCoreApplication::translate("CommPluginHost", "插件异常（create）"), true);
    if (!h) return refuse(QCoreApplication::translate("CommPluginHost", "插件没建出实例"), false);
    // 20261020 ZJH 宿主表与上下文
    auto pLive = std::make_shared<Live>();
    pLive->pShared = m_pShared;
    pLive->wSelf = pLive;
    pLive->nId = inst.cfg.nId;
    pLive->strName = inst.cfg.strName;
    pLive->strCaller = QStringLiteral("插件:%1").arg(inst.cfg.strName);   // 20261020 ZJH 审计里的执行者（i18n: skip）
    pLive->nGranted = nGranted;
    commLogLevelFromName(inst.cfg.strLogLevel, &pLive->nLogLevel);
    pLive->api.pCtx = pLive.get();
    pLive->api.nAccess = nGranted;
    pLive->api.waitEvent = &Live::apiWait;
    pLive->api.queueAction = &Live::apiQueue;
    pLive->api.getStatus = &Live::apiStatus;
    pLive->api.getRecipes = &Live::apiRecipes;
    pLive->api.getResult = &Live::apiResult;
    pLive->api.getResults = &Live::apiResults;
    pLive->api.log = &Live::apiLog;
    pLive->api.getLayout = &Live::apiLayout;   // 20261020 ZJH Q15g-P1（通讯 ABI 1.2）
    {
        QMutexLocker locker(&m_pShared->mutexLive);   // 20261020 ZJH 先挂上事件扇出（插件线程起来就能等到事件）
        m_pShared->vecLive.push_back(pLive);
        m_pShared->nLive.store(static_cast<int>(m_pShared->vecLive.size()));
    }
    updateSnapshot();   // 20261020 ZJH 没有实例时收件箱不写状态 JSON：起之前按此刻重写一次
    // 20261020 ZJH 摘下事件扇出（起不来时）
    auto unregister = [this, &pLive] {
        QMutexLocker locker(&m_pShared->mutexLive);
        m_pShared->vecLive.removeAll(pLive);
        m_pShared->nLive.store(static_cast<int>(m_pShared->vecLive.size()));
    };
    char szErr[kErrBytes] = {0};   // 20261020 ZJH 插件写的原因
    int nRc = 0;                   // 20261020 ZJH start 的返回
    // 20261020 ZJH 起：崩了句柄拉黑（不 destroy、不 stop：插件状态不明；上下文进坟场——插件线程可能已起来在用）
    if (!sehStart(pVt, h, strCfg.constData(), &pLive->api, szErr, kErrBytes, &nRc)) {
        pLive->bAccepting = false;
        unregister();
        inst.pLive = pLive;   // 20261020 ZJH failInstance 把它埋进坟场
        return refuse(QCoreApplication::translate("CommPluginHost", "插件异常（start）"), true);
    }
    szErr[kErrBytes - 1] = '\0';   // 20261020 ZJH Q15a 评审 A-M4：插件写满了也不越界读
    // 20261020 ZJH 起不来：销毁句柄、置出错
    if (nRc != 0) {
        pLive->bAccepting = false;
        unregister();
        const bool bDestroyed = sehDestroy(pVt, h);   // 20261020 ZJH 没起来的句柄还给插件
        const QString strWhy = QCoreApplication::translate("CommPluginHost", "插件没起来：%1").arg(fromC(szErr));
        if (!bDestroyed) inst.pLive = pLive;          // 20261020 ZJH 销毁时崩了：上下文也进坟场
        return refuse(bDestroyed ? strWhy : strWhy + QCoreApplication::translate("CommPluginHost", "（销毁时插件异常）"), !bDestroyed);
    }
    inst.pVt = pVt;
    inst.hPlugin = h;
    inst.pLive = pLive;
    inst.eState = CommInstanceState::Running;
    inst.strError.clear();
    appendLog(inst.cfg.nId, QUARTZ_COMM_LOG_INFO, QStringLiteral("已启动（%1）").arg(commAccessName(nGranted)));   // i18n: skip
    updateRemoteBit();   // 20261020 ZJH control 实例：受控位
    notifyChanged();     // 20261020 ZJH 界面刷新
    return true;         // 20261020 ZJH 起来了
}

void CommPluginHost::stopInstance(int nId) {
    Instance* pInst = findInstance(nId);   // 20261020 ZJH 要停的
    if (!pInst) return;                    // 20261020 ZJH 没有
    stopLocked(*pInst);                    // 20261020 ZJH 停
    notifyChanged();                       // 20261020 ZJH 界面刷新
}

void CommPluginHost::stopLocked(Instance& inst) {
    if (inst.eState != CommInstanceState::Running || !inst.pLive) return;   // 20261020 ZJH 没在跑
    const std::shared_ptr<Live> pLive = inst.pLive;   // 20261020 ZJH 留一份到停完
    pLive->bAccepting = false;   // 20261020 ZJH 不再收动作、不再发 ActionDone
    {
        QMutexLocker locker(&m_pShared->mutexLive);   // 20261020 ZJH 先摘下事件扇出：Shutdown 是这个实例的最后一个事件
        m_pShared->vecLive.removeAll(pLive);
        m_pShared->nLive.store(static_cast<int>(m_pShared->vecLive.size()));
    }
    pLive->queue.push(QUARTZ_COMM_EVENT_SHUTDOWN, commEventEmpty());   // 20261020 ZJH 告诉插件要停了
    pLive->queue.close();                                              // 20261020 ZJH 取完 Shutdown 再 waitEvent 立即返回（Q15a 评审 A-M7）
    const bool bStopped = sehStop(inst.pVt, inst.hPlugin);              // 20261020 ZJH 插件 join 自己的线程
    const bool bDestroyed = bStopped && sehDestroy(inst.pVt, inst.hPlugin);   // 20261020 ZJH 停成了才销毁
    inst.hPlugin = nullptr;
    if (bStopped && bDestroyed) {
        inst.pLive.reset();                       // 20261020 ZJH 插件线程已停：上下文可以放了
        inst.eState = CommInstanceState::Stopped;
        appendLog(inst.cfg.nId, QUARTZ_COMM_LOG_INFO, QStringLiteral("已停止"));   // i18n: skip
        updateRemoteBit();                        // 20261020 ZJH 受控位跟着
        return;
    }
    // 20261020 ZJH 停 / 销毁时崩了：拉黑（上下文进坟场，插件线程可能还活着）
    failInstance(inst, bStopped ? QCoreApplication::translate("CommPluginHost", "插件异常（destroy）") : QCoreApplication::translate("CommPluginHost", "插件异常（stop）"), true);
}

void CommPluginHost::failInstance(Instance& inst, const QString& strWhy, bool bPoison) {
    inst.eState = CommInstanceState::Failed;   // 20261020 ZJH 出错
    inst.strError = strWhy;
    if (bPoison) {
        inst.bPoisoned = true;   // 20261020 ZJH 这个进程里再不碰这个句柄
        inst.hPlugin = nullptr;
        // 20261020 ZJH Q15a 评审 A-I1 / B-I1：上下文进坟场（之后删实例、换配置、宿主析构都不会释放它）
        if (inst.pLive) {
            QMutexLocker locker(&graveyardMutex());
            graveyard().push_back(std::static_pointer_cast<void>(inst.pLive));
        }
    }
    appendLog(inst.cfg.nId, QUARTZ_COMM_LOG_ERROR, strWhy);   // 20261020 ZJH 实例日志 + 程序日志
    updateRemoteBit();   // 20261020 ZJH 不算运行着了
    notifyChanged();     // 20261020 ZJH 界面刷新
}

void CommPluginHost::startEnabled() {
    // 20261020 ZJH 按编号起全部启用的；起不来的已经进了实例日志与程序日志（按下标、每次重新取：Q15a 评审 A-M11）
    for (int i = 0; i < m_vecInst.size(); ++i) {
        if (m_vecInst[i].cfg.bEnabled) startInstance(m_vecInst[i].cfg.nId, nullptr);
    }
}

void CommPluginHost::stopAll() {
    for (int i = 0; i < m_vecInst.size(); ++i) stopLocked(m_vecInst[i]);   // 20261020 ZJH 逐个停（按下标）
    updateRemoteBit();   // 20261020 ZJH 撤受控位（实例表空时也撤）
    notifyChanged();     // 20261020 ZJH 界面刷新
}

QVector<CommInstanceInfo> CommPluginHost::instances() const {
    QVector<CommInstanceInfo> vec;   // 20261020 ZJH 每个实例此刻的样子
    for (const Instance& inst : m_vecInst) {
        CommInstanceInfo info;
        info.cfg = inst.cfg;
        info.eState = inst.eState;
        info.strError = inst.strError;
        info.bPoisoned = inst.bPoisoned;
        info.bPluginMissing = vtableOf(inst.cfg.strPlugin) == nullptr;
        // 20261020 ZJH 运行着：授予、在排、丢弃
        if (inst.eState == CommInstanceState::Running && inst.pLive) {
            info.nGranted = inst.pLive->nGranted;
            info.nQueued = inst.pLive->queue.size();
            info.nDropped = inst.pLive->queue.droppedTotal();
        }
        vec.push_back(info);
    }
    return vec;
}

QStringList CommPluginHost::instanceLog(int nId) const {
    QMutexLocker locker(&m_pShared->mutexLog);   // 20261020 ZJH 与插件线程写日志互斥
    QStringList lst;                              // 20261020 ZJH 旧的在前
    const auto it = m_pShared->mapLog.constFind(nId);
    if (it == m_pShared->mapLog.cend()) return lst;   // 20261020 ZJH 没有
    for (const QString& s : it.value()) lst << s;
    return lst;
}

CommValidation CommPluginHost::validateInstance(const CommInstanceConfig& cfg, QStringList* pTidyWarnings) const {
    CommValidation v;   // 20261020 ZJH 结论
    const QuartzCommVTable* pVt = vtableOf(cfg.strPlugin);   // 20261020 ZJH 函数表
    // 20261020 ZJH 插件没加载：一条 error
    if (!pVt) {
        v.vecMessages.push_back(CommValidateMessage{QStringLiteral("error"), QCoreApplication::translate("CommPluginHost", "插件「%1」没加载").arg(cfg.strPlugin)});
        return v;
    }
    // 20261020 ZJH 只校验、不起：插件在这里崩了只报一条 error，不拉黑（拉黑只跟着要起的那个实例走；起的时候还会再崩一次）
    bool bSpecsCrashed = false;   // 20261020 ZJH 取声明时崩没崩
    const QJsonObject objParams = tidyCommParams(paramSpecsOf(cfg.strPlugin, pTidyWarnings, &bSpecsCrashed), cfg.objParams, pTidyWarnings);   // 20261020 ZJH 按声明收拾
    unsigned int nCaps = 0;   // 20261020 ZJH 能力
    const bool bCapsOk = sehUInt(pVt->capabilities, &nCaps);
    const quint32 nGranted = cfg.nAccess & nCaps & kCommAccessBoth;   // 20261020 ZJH 实际授予
    bool bCrashed = false;    // 20261020 ZJH 校验时崩没崩
    v = callValidate(pVt, commStartConfigJson(cfg, nGranted, objParams), &bCrashed);
    if (bCrashed || bSpecsCrashed || !bCapsOk) v.vecMessages.push_back(CommValidateMessage{QStringLiteral("error"), QCoreApplication::translate("CommPluginHost", "插件异常（validate）")});
    // 20261020 ZJH 访问等级一位不剩：同起实例时的拒因
    if (bCapsOk && nGranted == 0) {
        v.vecMessages.push_back(CommValidateMessage{QStringLiteral("error"), QCoreApplication::translate("CommPluginHost", "插件不支持所要的访问等级（插件能做：%1；要：%2）").arg(commAccessName(nCaps), commAccessName(cfg.nAccess))});
    }
    return v;
}

// ===========================================================================
// 日志、受控位、快照与事件
// ===========================================================================
void CommPluginHost::appendLog(int nId, int nLevel, const QString& strText) {
    const Instance* pInst = findInstance(nId);   // 20261020 ZJH 实例名与日志级别
    int nThreshold = QUARTZ_COMM_LOG_INFO;       // 20261020 ZJH 门槛（找不到实例按 info）
    if (pInst) commLogLevelFromName(pInst->cfg.strLogLevel, &nThreshold);
    if (nLevel < nThreshold) return;             // 20261020 ZJH 低于实例的日志级别：不记（宿主自己的话同插件一个门槛：Q15a 评审 A-M6）
    m_pShared->postLog(nId, pInst ? pInst->cfg.strName : QString::number(nId), nLevel, strText);   // 20261020 ZJH 同插件日志一条路
}

void CommPluginHost::notifyChanged() {
    if (m_bChangedPending) return;   // 20261020 ZJH 已经排着一个
    m_bChangedPending = true;
    // 20261020 ZJH Q15a 评审 A-M11：排队发（发射时宿主不再持着实例引用、不在遍历实例表：界面的槽里增删实例也安全）
    QMetaObject::invokeMethod(this, [this] {
        m_bChangedPending = false;
        emit instancesChanged();
    }, Qt::QueuedConnection);
}

void CommPluginHost::updateRemoteBit() {
    if (!m_pRuntime || m_nRemoteHold > 0) return;   // 20261020 ZJH 没接运行时（用例）/ 改实例途中
    bool bAny = false;         // 20261020 ZJH 有没有运行着的 control 实例
    for (const Instance& inst : m_vecInst) {
        bAny = bAny || (inst.eState == CommInstanceState::Running && inst.pLive && (inst.pLive->nGranted & kCommAccessControl) != 0);
    }
    // 20261020 ZJH 变了才设（设一次运行时会发一次状态变化）
    if (m_pRuntime->remoteControlledBy(vision::LineSource::Plugin) != bAny) m_pRuntime->setRemoteControlled(vision::LineSource::Plugin, bAny);
}

QByteArray CommPluginHost::recipesJsonNow() const {
    QVector<CommRecipeEntry> vec = m_fnRecipes ? m_fnRecipes() : QVector<CommRecipeEntry>();   // 20261020 ZJH 号与名字
    const int nPrepared = m_pRuntime ? m_pRuntime->preparedRecipeNo() : 0;                     // 20261020 ZJH 准备着的
    for (CommRecipeEntry& e : vec) e.bPrepared = nPrepared != 0 && e.nRecipeNo == nPrepared;    // 20261020 ZJH 由运行时判
    return commRecipesJson(vec);
}

void CommPluginHost::setRecipeSource(std::function<QVector<CommRecipeEntry>()> fn) {
    m_fnRecipes = std::move(fn);   // 20261020 ZJH 记下
    refreshRecipes();              // 20261020 ZJH 当场填一次
}

void CommPluginHost::refreshRecipes() {
    const QByteArray json = recipesJsonNow();     // 20261020 ZJH 锁外算（调组合根的回调）
    {
        QMutexLocker locker(&m_pShared->mutexSnap);   // 20261020 ZJH 与插件读互斥
        m_pShared->strRecipes = json;                 // 20261020 ZJH 配方表变了：换上
    }
    // 20261020 ZJH Q15d（设计 R8）：配方号与名字的集合变了（加 / 删方案、改名）：发 RecipesChanged，MQTT / REST 不用轮询配方表
    QString strKey;   // 20261020 ZJH 「号:名字」连起来
    for (const CommRecipeEntry& e : m_fnRecipes ? m_fnRecipes() : QVector<CommRecipeEntry>()) strKey += QString::number(e.nRecipeNo) + QLatin1Char(':') + e.strName + QLatin1Char('\n');
    if (strKey != m_strRecipeKey) {
        m_strRecipeKey = strKey;
        broadcast(QUARTZ_COMM_EVENT_RECIPES_CHANGED, commEventEmpty());
    }
    // 20261020 ZJH Q15a 评审 B-I2：开机早于接换型管理器、接上时运行时不发状态变化——在这里补：快照的配方号与 Prepared 事件
    updateSnapshot();   // 20261020 ZJH 快照的配方号跟上
    syncRecipe();       // 20261020 ZJH 准备着的配方号变了：发事件
}

void CommPluginHost::broadcast(int nType, const QByteArray& json) {
    m_pShared->broadcast(nType, json);   // 20261020 ZJH 共享状态那一份
}

void CommPluginHost::updateSnapshot() {
    if (!m_pRuntime) return;   // 20261020 ZJH 没接运行时
    // 20261020 ZJH 汇集器的最近结果号在快照锁外取：收件箱是在汇集器的锁里拿快照锁的，反过来拿会死锁（取舍 T1-m）
    const quint32 nHubLast = m_pHub ? m_pHub->lastResultId() : 0;
    QMutexLocker locker(&m_pShared->mutexSnap);
    CommStatusSnapshot& s = m_pShared->snap;
    s.eState = m_pRuntime->state();
    s.nStateCode = m_pRuntime->stateCode();
    s.bBusy = m_pRuntime->busy();
    s.bTakenOver = m_pRuntime->takenOver();
    s.bRemote = m_pRuntime->remoteControlled();
    s.nRecipeNo = m_pRuntime->preparedRecipeNo();
    s.nJobId = m_pRuntime->runningJobId();
    s.nLastResultId = std::max(s.nLastResultId, nHubLast);   // 20261020 ZJH 收件箱也在写：取大的
    m_pShared->strStatus = commStatusJson(s);
}

void CommPluginHost::syncRecipe() {
    const int nRecipe = m_pRuntime ? m_pRuntime->preparedRecipeNo() : 0;   // 20261020 ZJH 此刻准备着的
    if (nRecipe == m_nLastRecipeNo) return;   // 20261020 ZJH 没变
    const int nOld = m_nLastRecipeNo;          // 20261020 ZJH 原来的
    m_nLastRecipeNo = nRecipe;
    // 20261020 ZJH 先刷配方表快照、再发事件（Q15a 评审 A-M2：插件收到事件就查，读到的是新的）
    const QByteArray json = recipesJsonNow();
    {
        QMutexLocker locker(&m_pShared->mutexSnap);
        m_pShared->strRecipes = json;   // 20261020 ZJH 「准备着」换了：先换配方表快照
    }
    if (nOld != 0) broadcast(QUARTZ_COMM_EVENT_RECIPE_UNPREPARED, commEventRecipe(nOld));   // 20261020 ZJH 先卸旧
    if (nRecipe != 0) broadcast(QUARTZ_COMM_EVENT_RECIPE_PREPARED, commEventRecipe(nRecipe));   // 20261020 ZJH 再备新
}

void CommPluginHost::onRuntimeChanged() {
    if (!m_pRuntime) return;   // 20261020 ZJH 没接运行时
    updateSnapshot();          // 20261020 ZJH 先刷快照、再发事件
    syncRecipe();              // 20261020 ZJH 配方号变了：Unprepared / Prepared
    const vision::LineState eState = m_pRuntime->state();      // 20261020 ZJH 此刻状态
    const int nCode = m_pRuntime->stateCode();                  // 20261020 ZJH 状态码（接管时 264）
    const quint32 nJob = m_pRuntime->runningJobId();            // 20261020 ZJH 作业号
    // 20261020 ZJH 报过的作业没了 / 换了：记下刚结束的那一个（Ready 事件带它）
    if (m_nLastJobId != 0 && nJob != m_nLastJobId) {
        m_nEndedJobId = m_nLastJobId;
        m_nLastJobId = 0;
    }
    // 20261020 ZJH 状态或状态码变了：StateChanged（Q15a 评审 B-I3：接管 / 交还只变状态码，也发）；进就绪再发 Ready（带刚结束的作业）
    if (eState != m_eLastState || nCode != m_nLastStateCode) {
        broadcast(QUARTZ_COMM_EVENT_STATE_CHANGED, commEventStateChanged(m_eLastState, eState, nCode, m_pRuntime->busy(), m_pRuntime->takenOver()));
        if (eState != m_eLastState) {
            // 20261020 ZJH 刚结束的作业号只在作业结束、状态还没变时记下，每次状态变化后清：进就绪时它非 0 就一定是从这个作业回来的
            if (eState == vision::LineState::Ready) broadcast(QUARTZ_COMM_EVENT_READY, commEventReady(m_nEndedJobId));
            m_nEndedJobId = 0;   // 20261020 ZJH 只带一次
        }
        m_eLastState = eState;
        m_nLastStateCode = nCode;
    }
    // 20261020 ZJH Q15a 评审 A-M1：作业真的起来了（进了运行中 / 单次运行）才发 JobStarted——单次运行的作业号在起相机之前就分了，起不来会作废
    const bool bRunningState = eState == vision::LineState::Running || eState == vision::LineState::SingleExecution;
    if (nJob != 0 && nJob != m_nLastJobId && bRunningState) {
        const vision::LineJobTag tag = m_pHub ? m_pHub->runningJobTag() : vision::LineJobTag();   // 20261020 ZJH 测量号 / 零件号
        broadcast(QUARTZ_COMM_EVENT_JOB_STARTED, commEventJobStarted(nJob, m_pRuntime->preparedRecipeNo(), eState == vision::LineState::Running, tag.strMeasId, tag.strPartId));
        m_nLastJobId = nJob;
    }
}

void CommPluginHost::onRuntimeError(const QString& strWhy, quint32 nCode, vision::LineSource eSource) {
    updateSnapshot();   // 20261020 ZJH Q15a 评审 A-M2：运行时先发错误、后发状态变化——先按此刻（已是出错）刷快照，插件收到就查读到的是新的
    broadcast(QUARTZ_COMM_EVENT_ERROR, commEventError(nCode, strWhy, commSourceName(eSource)));   // 20261020 ZJH 发给全部运行着的实例
}

void CommPluginHost::runAction(const std::shared_ptr<Live>& pLive, const CommAction& act, quint32 nActionId) {
    --pLive->nInFlight;                       // 20261020 ZJH 到了界面线程：不算在途
    ++m_nActionsArrived;                      // 20261020 ZJH 只给用例：到了界面线程的动作数
    if (!pLive->bAccepting.load()) return;    // 20261020 ZJH 排着的时候实例停了：不做
    // 20261020 ZJH 没接运行时：当场回失败
    if (!m_pRuntime) {
        pLive->queue.push(QUARTZ_COMM_EVENT_ACTION_DONE, commEventActionDone(nActionId, act.userId, act.strAction, false, vision::linecode::kNotExecutable, QStringLiteral("运行时不在"), 0));   // i18n: skip
        return;
    }
    vision::LineArgs args;                     // 20261020 ZJH 命令参数
    args.bRecipeIdInUse = act.bRecipeIdInUse;  // 20261020 ZJH 配方号（准备配方）
    args.nRecipeId = act.nRecipeId;
    args.strMeasId = act.strMeasId;            // 20261020 ZJH 测量号 / 零件号（启动 / 单次运行）
    args.strPartId = act.strPartId;
    if (pLive->nLogLevel <= QUARTZ_COMM_LOG_DEBUG) {   // 20261020 ZJH 宿主的调试行也按实例的日志级别（Q15a 评审 A-M6）
        pLive->pShared->postLog(pLive->nId, pLive->strName, QUARTZ_COMM_LOG_DEBUG, QStringLiteral("动作 #%1 %2").arg(nActionId).arg(act.strAction));   // i18n: skip
    }
    // 20261020 ZJH 交运行时（来源 Plugin、调用者「插件:<实例名>」）；做完（可能当场、可能等优雅停止）把结论交回这个实例。
    // 回调只捕获上下文与运行时的弱引用（不捕获宿主）：运行时退出时补回的回调晚于宿主析构也不悬空
    const std::shared_ptr<Live> pKeep = pLive;   // 20261020 ZJH 回调持有
    const QPointer<vision::LineRuntime> pRt(m_pRuntime);   // 20261020 ZJH 回调里取作业号
    const bool bStarts = act.eCmd == vision::LineCommand::StartSingleJob || act.eCmd == vision::LineCommand::StartContinuous;   // 20261020 ZJH 起作业的动作
    // 20261020 ZJH Q15d 评审 A-I4 / B-I1：起作业时带了配方号就要是此刻准备着的那个（照 MERLIC：不一致报错，不偷偷按当前的跑）；
    // 在执行这一刻核（界面线程、按动作次序），前面排着的「准备配方」已经先做了。
    // Q15e（设计 R10）：卸载配方带了配方号也照这样核（MERLIC 的「卸载指定配方」；Quartz 同时只准备一个，号不对就不是它）
    const bool bChecksRecipe = bStarts || act.eCmd == vision::LineCommand::UnprepareRecipe;   // 20261020 ZJH 要核配方号的动作
    if (bChecksRecipe && act.bRecipeIdInUse && act.nRecipeId != m_pRuntime->preparedRecipeNo()) {
        const QString strWhy = QStringLiteral("配方 %1 没准备（准备着的是 %2）").arg(act.nRecipeId).arg(m_pRuntime->preparedRecipeNo());   // i18n: skip（给插件）
        pLive->queue.push(QUARTZ_COMM_EVENT_ACTION_DONE, commEventActionDone(nActionId, act.userId, act.strAction, false, vision::linecode::kNotExecutable, strWhy, 0));
        return;
    }
    m_pRuntime->submit(act.eCmd, vision::LineCaller{vision::LineSource::Plugin, pLive->strCaller}, args,
                       [pKeep, act, nActionId, pRt, bStarts](const vision::LineResult& r) {
                           // 20261020 ZJH 实例在这期间停了也照推：它的队列已关、插件线程已 join，推进去没人读（Shutdown 仍是插件收到的最后一个事件）
                           // 20261020 ZJH Q15a 评审 B-I4：起作业的动作做成了带上它起的作业号（回调时运行时已分好）
                           const quint32 nJob = (bStarts && r.bOk && pRt) ? pRt->runningJobId() : 0;
                           pKeep->queue.push(QUARTZ_COMM_EVENT_ACTION_DONE, commEventActionDone(nActionId, act.userId, act.strAction, r.bOk, r.nError, r.strWhy, nJob));
                           // 20261020 ZJH 没做成的进实例日志（插件那边看 ActionDone）
                           if (!r.bOk && pKeep->nLogLevel <= QUARTZ_COMM_LOG_WARN) {
                               pKeep->pShared->postLog(pKeep->nId, pKeep->strName, QUARTZ_COMM_LOG_WARN, QStringLiteral("动作 #%1 %2 没做：%3").arg(nActionId).arg(act.strAction, r.strWhy));   // i18n: skip
                           }
                       });
}

}   // namespace quartz::app
