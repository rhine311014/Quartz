// 20261020 ZJH Q15a-T3 假通讯插件（设计 docs/superpowers/specs/2026-10-20-quartz-q15a-comm-plugin-host-design.md §2「测试插件」）：
// 宿主用例（TestCommPluginHost）经真 DLL 走一遍发现 / 起停 / 事件 / 动作 / 查询 / 日志 / 崩溃隔离。纯 C 边界，不链 Qt。
// 每个实例起一条线程：循环 waitEvent，把收到的事件按「类型\tJSON\n」记下；收到 Shutdown 就退出。收到 Error / 配方 / 作业开始时顺手查一次
// 状态与配方表记下（核「事件晚于快照」）。用例经额外导出的几个函数（按实例名）发动作、取事件、查快照、写日志、暂停读、上膛崩溃、看计数——
// 都是宿主表的「任何线程都能调」那一类，直接在用例线程上调。
// 20261020 ZJH Q15g 评审 A-I6：收到 LayoutChanged 也当场查一次（状态 + 结果区清单，按 1.2 及以上编的才查：1.1 的插件不知道 getLayout）。
// 编译开关：QUARTZ_FAKE_COMM_VERSION（ABI 版本变体）、QUARTZ_FAKE_COMM_NAME（插件名）、QUARTZ_FAKE_COMM_CRASH（start 里空指针写）、
// QUARTZ_FAKE_COMM_SHORT（函数表报得比 1.0 还短）、QUARTZ_FAKE_COMM_NONAME（name 返回空串）、
// QUARTZ_FAKE_COMM_UI（20261020 ZJH Q15b：通讯页用例用的参数齐全变体——类别、实数、密码、枚举、后缀、提示；校验按参数出 warning / 单项 error / 压灰）
#include "CommAbi.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <thread>

#ifndef QUARTZ_FAKE_COMM_VERSION
#define QUARTZ_FAKE_COMM_VERSION QUARTZ_COMM_ABI_VERSION   // 20261020 ZJH 缺省：与宿主同版
#endif
#ifndef QUARTZ_FAKE_COMM_NAME
#define QUARTZ_FAKE_COMM_NAME "fake"                         // 20261020 ZJH 缺省插件名
#endif

namespace {

// 20261020 ZJH 上膛崩溃的位置（fakeCommArmCrash；崩一次就退膛）
enum CrashAt { kNone = 0, kCreate = 1, kValidate = 2, kStop = 3, kDestroy = 4, kSpecs = 5, kStartAfterThread = 6, kCaps = 7, kNullCreate = 8 };   // 20261020 ZJH 8：create 不崩、返回空
std::atomic<int> g_nArm{kNone};   // 20261020 ZJH 上膛的位置

// 20261020 ZJH 到了上膛的位置就崩一次
void maybeCrash(int nWhere) {
    int nExpect = nWhere;   // 20261020 ZJH 只有正好上膛在这里才崩
    if (g_nArm.compare_exchange_strong(nExpect, kNone)) *static_cast<volatile int*>(nullptr) = 1;
}

// 20261020 ZJH 一个实例
struct FakeInst {
    const QuartzCommHostApi* pApi = nullptr;   // 20261020 ZJH 宿主表（start 到 stop 之间有效）
    std::string              strName;          // 20261020 ZJH 实例名（从配置 JSON 里抠出来）
    std::string              strConfig;        // 20261020 ZJH start 收到的配置原文（拷下来：宿主那一份只在调用期间有效）
    std::thread              thr;              // 20261020 ZJH 事件线程
    std::atomic<bool>        bStop{false};     // 20261020 ZJH stop 时置真（没收到 Shutdown 也能退）
    std::atomic<bool>        bPaused{false};   // 20261020 ZJH 暂停读事件（核丢弃数）
    bool                     bZombie = false;  // 20261020 ZJH start 里起了线程再崩：宿主拉黑了它，线程还活着
    bool                     bIgnoreShutdown = false;   // 20261020 ZJH 收到 Shutdown 不退、接着 waitEvent(-1)（核宿主关队列）
    unsigned int             nAccess = 0;       // 20261020 ZJH 宿主表里给的访问等级
    std::mutex               mtx;              // 20261020 ZJH 护 strEvents / strSnaps
    std::string              strEvents;        // 20261020 ZJH 收到的事件：「类型\tJSON\n」
    std::string              strSnaps;         // 20261020 ZJH 收到某些事件当场查的快照：「类型\t状态\t配方\n」
    bool                     bSawShutdown = false;   // 20261020 ZJH 收到过 Shutdown
};

std::mutex                         g_mtx;      // 20261020 ZJH 护下面的表与计数
std::map<std::string, FakeInst*>   g_live;     // 20261020 ZJH 实例名 → 运行着的实例（含僵尸）
std::map<std::string, std::string> g_dead;     // 20261020 ZJH 实例名 → 停了的实例收到过的事件（核 Shutdown 是最后一个）
int g_nCreate = 0, g_nStart = 0, g_nStop = 0, g_nDestroy = 0;   // 20261020 ZJH 计数
int g_nStopAfterShutdown = 0;                  // 20261020 ZJH stop 调到时已经收到 Shutdown 的次数（宿主「先放 Shutdown 再 stop」）

// 20261020 ZJH 从配置 JSON 里抠一个字符串字段（用例里的名字都是 ASCII，不处理转义）
std::string fieldOf(const std::string& strJson, const char* szKey) {
    const std::string strPat = std::string("\"") + szKey + "\":\"";   // 20261020 ZJH 紧凑 JSON 的写法
    const size_t nPos = strJson.find(strPat);
    if (nPos == std::string::npos) return std::string();
    const size_t nBeg = nPos + strPat.size();
    const size_t nEnd = strJson.find('"', nBeg);
    return nEnd == std::string::npos ? std::string() : strJson.substr(nBeg, nEnd - nBeg);
}

// 20261020 ZJH 经宿主表查一样东西（循环到放得下为止，同 SDK 写法）
std::string queryOf(const QuartzCommHostApi* a, int nWhat) {
    std::string buf(64, '\0');   // 20261020 ZJH 故意从小缓冲起，走一遍「不够再开」
    for (int i = 0; i < 8; ++i) {
        int nNeed = 0;   // 20261020 ZJH 要多大（0 状态、1 配方、4 结果区清单）
        if (nWhat == 0) nNeed = a->getStatus(a->pCtx, &buf[0], static_cast<int>(buf.size()));
        else if (nWhat == 1) nNeed = a->getRecipes(a->pCtx, &buf[0], static_cast<int>(buf.size()));
        else nNeed = a->getLayout(a->pCtx, &buf[0], static_cast<int>(buf.size()));   // 20261020 ZJH Q15g（ABI 1.2）
        if (nNeed <= static_cast<int>(buf.size())) return std::string(buf.c_str());
        buf.assign(static_cast<size_t>(nNeed), '\0');
    }
    return std::string();
}

// 20261020 ZJH 事件线程：等事件、记下、Shutdown 就退
void loop(FakeInst* p) {
    while (!p->bStop.load()) {
        if (p->bPaused.load()) {   // 20261020 ZJH 暂停：不读（宿主那边队列满了丢最旧）
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            continue;
        }
        int nType = 0;   // 20261020 ZJH 事件类型
        const char* szJson = p->pApi->waitEvent(p->pApi->pCtx, 50, &nType);
        if (!szJson) continue;   // 20261020 ZJH 超时
        const std::string strJson = szJson;   // 20261020 ZJH 拷下来（指针只到下一次 waitEvent）
        std::string strSnap;                  // 20261020 ZJH 当场查的快照
        if (nType == QUARTZ_COMM_EVENT_ERROR || nType == QUARTZ_COMM_EVENT_RECIPE_PREPARED || nType == QUARTZ_COMM_EVENT_RECIPE_UNPREPARED ||
            nType == QUARTZ_COMM_EVENT_JOB_STARTED) {
            strSnap = std::to_string(nType) + "\t" + queryOf(p->pApi, 0) + "\t" + queryOf(p->pApi, 1) + "\n";
        }
#if QUARTZ_FAKE_COMM_VERSION >= ((1u << 16) | 2u)
        // 20261020 ZJH Q15g 评审 A-I6：清单换了——在插件线程上收到事件的这一刻查，核「先换快照再发事件」（第三段是清单）
        if (nType == QUARTZ_COMM_EVENT_LAYOUT_CHANGED) strSnap = std::to_string(nType) + "\t" + queryOf(p->pApi, 0) + "\t" + queryOf(p->pApi, 4) + "\n";
#endif
        {
            std::lock_guard<std::mutex> lk(p->mtx);
            p->strEvents += std::to_string(nType) + "\t" + strJson + "\n";
            p->strSnaps += strSnap;
            if (nType == QUARTZ_COMM_EVENT_SHUTDOWN) p->bSawShutdown = true;
        }
        if (nType == QUARTZ_COMM_EVENT_SHUTDOWN && !p->bIgnoreShutdown) break;   // 20261020 ZJH 宿主要停了
        // 20261020 ZJH 吞掉 Shutdown 的写坏了的插件：接着一直等（宿主关了队列才回得来）
        if (nType == QUARTZ_COMM_EVENT_SHUTDOWN) {
            int nMore = 0;
            while (!p->bStop.load()) p->pApi->waitEvent(p->pApi->pCtx, -1, &nMore);
            break;
        }
    }
}

FakeInst* findLive(const char* szName) {
    auto it = g_live.find(szName ? szName : "");   // 20261020 ZJH 调用方持 g_mtx
    return it == g_live.end() ? nullptr : it->second;
}

const char* fakeName() {
#ifdef QUARTZ_FAKE_COMM_NONAME
    return "";   // 20261020 ZJH 没名字变体：宿主该拒
#else
    return QUARTZ_FAKE_COMM_NAME;
#endif
}
const char* fakeVersion() { return "0.9.1"; }
const char* fakeDescription() { return "test plugin"; }
unsigned int fakeCaps() {
    maybeCrash(kCaps);
    return QUARTZ_COMM_ACCESS_MONITOR | QUARTZ_COMM_ACCESS_CONTROL;
}

// 20261020 ZJH 声明的参数：greeting（文本）、failStart（起不来）、badValidate（校验整体报错）、badField（只报单项错）、
// bigValidate（0 正常、1 校验输出超过宿主的初始缓冲、2 报一个过大的字节数）、port（整数 1–100）
const char* fakeSpecs() {
    maybeCrash(kSpecs);
#ifdef QUARTZ_FAKE_COMM_UI
    // 20261020 ZJH Q15b 界面变体：三个类别 + 一项没类别（归「常规」）；照 MERLIC MQTT 的样子
    return R"([{"key":"host","title":"Hostname","category":"Connection","type":"text","default":"localhost","hint":"broker address"},)"
           R"({"key":"port","title":"Port","category":"Connection","type":"int","default":1883,"min":1,"max":65535},)"
           R"({"key":"auth","title":"Authenticate","category":"Authentication","type":"bool","default":false},)"
           R"({"key":"user","title":"Username","category":"Authentication","type":"text","default":""},)"
           R"({"key":"password","title":"Password","category":"Authentication","type":"password","default":""},)"
           R"({"key":"qos","title":"QoS","category":"QoS","type":"enum","default":1,"items":[{"value":0,"title":"at most once"},{"value":1,"title":"at least once"},{"value":2,"title":"exactly once"}]},)"
           R"({"key":"rate","title":"Rate","type":"real","default":0.5,"min":0,"max":10,"step":0.5,"suffix":"Hz"},)"
           R"({"key":"logDir","title":"Log folder","category":"Connection","type":"text","widget":"directory","default":""}])";   // 20261020 ZJH Q15f 评审 B-I3：选目录的控件提示
#else
    return R"([{"key":"greeting","type":"text","default":"hi"},{"key":"failStart","type":"bool","default":false},{"key":"ignoreShutdown","type":"bool","default":false},)"
           R"({"key":"badValidate","type":"bool","default":false},{"key":"badField","type":"bool","default":false},)"
           R"({"key":"bigValidate","type":"int","default":0,"min":0,"max":2},{"key":"port","type":"int","default":10,"min":1,"max":100}])";
#endif
}

// 20261020 ZJH 校验：按参数报整体 error / 单项 error / 很长的 error / 过大，别的时候一条 info
int fakeValidate(const char* szConfig, char* pOut, int nOutBytes) {
    maybeCrash(kValidate);
    const std::string s = szConfig ? szConfig : "";
#ifdef QUARTZ_FAKE_COMM_UI
    // 20261020 ZJH Q15b 界面变体：不认证 → 用户名 / 密码压灰；认证但用户名空 → 单项 error + 整体 error；端口 < 1024 → 单项 warning + 整体 warning
    {
        const bool bAuth = s.find("\"auth\":true") != std::string::npos;
        const bool bUserEmpty = s.find("\"user\":\"\"") != std::string::npos;
        int nPort = 1883;
        const size_t nPos = s.find("\"port\":");
        if (nPos != std::string::npos) nPort = std::atoi(s.c_str() + nPos + 7);
        std::string strMsgs, strFields;
        if (bAuth && bUserEmpty) {
            strMsgs += R"({"level":"error","text":"username required"})";
            strFields += R"("user":"error")";
        }
        if (nPort < 1024) {
            if (!strMsgs.empty()) strMsgs += ",";
            strMsgs += R"({"level":"warning","text":"privileged port"})";
            if (!strFields.empty()) strFields += ",";
            strFields += R"("port":"warning")";
        }
        static thread_local std::string s_strOut;
        s_strOut = "{\"messages\":[" + strMsgs + "],\"fields\":{" + strFields + "},\"disabled\":" + (bAuth ? "[]" : R"(["user","password"])") + "}";
        return quartzCommPutStr(pOut, nOutBytes, s_strOut.c_str());
    }
#else
    if (s.find("\"bigValidate\":2") != std::string::npos) return 3 << 20;   // 20261020 ZJH 报 3 MB：宿主该当错
    if (s.find("\"bigValidate\":1") != std::string::npos) {
        static const std::string s_strBig = R"({"messages":[{"level":"error","text":"big )" + std::string(10000, 'x') + R"("}]})";   // 20261020 ZJH 超过 8 KB
        return quartzCommPutStr(pOut, nOutBytes, s_strBig.c_str());
    }
    if (s.find("\"badField\":true") != std::string::npos) return quartzCommPutStr(pOut, nOutBytes, R"({"fields":{"port":"error"}})");
    const char* szRes = s.find("\"badValidate\":true") != std::string::npos ? R"({"messages":[{"level":"error","text":"bad config"}],"fields":{"badValidate":"error"}})"
                                                                            : R"({"messages":[{"level":"info","text":"looks fine"}]})";
    return quartzCommPutStr(pOut, nOutBytes, szRes);
#endif
}

void* fakeCreate() {
    maybeCrash(kCreate);
    int nExpect = kNullCreate;   // 20261020 ZJH 上膛「返回空」：退膛、不建
    if (g_nArm.compare_exchange_strong(nExpect, kNone)) return nullptr;
    std::lock_guard<std::mutex> lk(g_mtx);
    ++g_nCreate;
    return new FakeInst;
}

void fakeDestroy(void* h) {
    maybeCrash(kDestroy);
    std::lock_guard<std::mutex> lk(g_mtx);
    ++g_nDestroy;
    delete static_cast<FakeInst*>(h);
}

int fakeStart(void* h, const char* szConfig, const QuartzCommHostApi* pApi, char* pErr, int nErrBytes) {
#ifdef QUARTZ_FAKE_COMM_CRASH
    *static_cast<volatile int*>(nullptr) = 1;   // 20261020 ZJH 崩溃变体：宿主的 SEH 要接住
#endif
    FakeInst* p = static_cast<FakeInst*>(h);
    p->strConfig = szConfig ? szConfig : "";
    // 20261020 ZJH failStart：起不来
    if (p->strConfig.find("\"failStart\":true") != std::string::npos) {
        quartzCommCopyStr(pErr, nErrBytes, "fail requested");
        return 7;
    }
    p->pApi = pApi;
    p->nAccess = pApi->nAccess;   // 20261020 ZJH 记下宿主给的访问等级
    p->bIgnoreShutdown = p->strConfig.find("\"ignoreShutdown\":true") != std::string::npos;
    p->strName = fieldOf(p->strConfig, "name");
    {
        std::lock_guard<std::mutex> lk(g_mtx);
        ++g_nStart;
        g_live[p->strName] = p;
        g_dead.erase(p->strName);
    }
    p->thr = std::thread(loop, p);   // 20261020 ZJH 起事件线程、立即返回
    // 20261020 ZJH 起了线程再崩：线程成了僵尸（宿主拉黑，不再 stop / destroy；线程照样用宿主表）
    if (g_nArm.load() == kStartAfterThread) {
        p->bZombie = true;
        p->thr.detach();
        maybeCrash(kStartAfterThread);
    }
    return 0;
}

void fakeStop(void* h) {
    FakeInst* p = static_cast<FakeInst*>(h);
    // 20261020 ZJH 宿主先放 Shutdown 再调 stop：等事件线程自己收到 Shutdown 退出（最多 2 s），没等到再强停
    for (int i = 0; i < 200 && p->thr.joinable(); ++i) {
        {
            std::lock_guard<std::mutex> lk(p->mtx);
            if (p->bSawShutdown) break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    bool bSaw = false;
    {
        std::lock_guard<std::mutex> lk(p->mtx);
        bSaw = p->bSawShutdown;
    }
    p->bStop = true;
    if (p->thr.joinable()) p->thr.join();
    {
        std::lock_guard<std::mutex> lk(g_mtx);
        ++g_nStop;
        if (bSaw) ++g_nStopAfterShutdown;
        if (findLive(p->strName.c_str()) == p) {
            std::lock_guard<std::mutex> lk2(p->mtx);
            g_dead[p->strName] = p->strEvents;   // 20261020 ZJH 留着给用例核最后一个事件
            g_live.erase(p->strName);
        }
    }
    maybeCrash(kStop);   // 20261020 ZJH stop 里崩（线程已 join、锁已放：不连累后面的用例）
}

const QuartzCommVTable g_vt = {
#ifdef QUARTZ_FAKE_COMM_SHORT
    static_cast<unsigned int>(QUARTZ_COMM_VTABLE_SIZE_V10 - sizeof(void*)),   // 20261020 ZJH 表太短变体：宿主该拒
#else
    sizeof(QuartzCommVTable),
#endif
    fakeName, fakeVersion, fakeDescription, fakeCaps, fakeSpecs, fakeValidate,
    fakeCreate, fakeDestroy, fakeStart,
#ifdef QUARTZ_FAKE_COMM_NOSTOP
    nullptr,   // 20261020 ZJH 缺 stop 变体：宿主该拒并点名
#else
    fakeStop,
#endif
};

}   // namespace

extern "C" {

QUARTZ_COMM_EXPORT unsigned int quartzCommAbiVersion(void) { return QUARTZ_FAKE_COMM_VERSION; }
QUARTZ_COMM_EXPORT const QuartzCommVTable* quartzCommVTable(void) { return &g_vt; }

// 20261020 ZJH 只给用例：按实例名发一个动作（同插件线程调 queueAction）；没有这个实例返回 -1
QUARTZ_COMM_EXPORT int fakeCommQueue(const char* szName, const char* szJson, unsigned int* pId, char* pErr, int nErrBytes) {
    std::lock_guard<std::mutex> lk(g_mtx);
    FakeInst* p = findLive(szName);
    if (!p) return -1;
    return p->pApi->queueAction(p->pApi->pCtx, szJson, pId, pErr, nErrBytes);
}

// 20261020 ZJH 只给用例：按实例名取收到的事件（「类型\tJSON\n」；返回需要的字节数，同查询类）；停了的实例取它停时留下的；都没有返回 -1
QUARTZ_COMM_EXPORT int fakeCommEvents(const char* szName, char* pOut, int nOutBytes) {
    std::lock_guard<std::mutex> lk(g_mtx);
    FakeInst* p = findLive(szName);
    if (!p) {
        auto it = g_dead.find(szName ? szName : "");
        if (it == g_dead.end()) return -1;
        return quartzCommPutStr(pOut, nOutBytes, it->second.c_str());
    }
    std::lock_guard<std::mutex> lk2(p->mtx);
    return quartzCommPutStr(pOut, nOutBytes, p->strEvents.c_str());
}

// 20261020 ZJH 只给用例：按实例名取「收到事件当场查的快照」（「类型\t状态\t配方\n」）；没有这个实例返回 -1
QUARTZ_COMM_EXPORT int fakeCommSnaps(const char* szName, char* pOut, int nOutBytes) {
    std::lock_guard<std::mutex> lk(g_mtx);
    FakeInst* p = findLive(szName);
    if (!p) return -1;
    std::lock_guard<std::mutex> lk2(p->mtx);
    return quartzCommPutStr(pOut, nOutBytes, p->strSnaps.c_str());
}

// 20261020 ZJH 只给用例：按实例名查（0 状态、1 配方、2 按号取结果、3 最近 N 条、4 结果区清单〔Q15g，ABI 1.2〕）；没有这个实例返回 -1
QUARTZ_COMM_EXPORT int fakeCommQuery(const char* szName, int nWhat, unsigned int nArg, char* pOut, int nOutBytes) {
    std::lock_guard<std::mutex> lk(g_mtx);
    FakeInst* p = findLive(szName);
    if (!p) return -1;
    const QuartzCommHostApi* a = p->pApi;
    if (nWhat == 0) return a->getStatus(a->pCtx, pOut, nOutBytes);
    if (nWhat == 1) return a->getRecipes(a->pCtx, pOut, nOutBytes);
    if (nWhat == 2) return a->getResult(a->pCtx, nArg, pOut, nOutBytes);
    if (nWhat == 4) return a->getLayout(a->pCtx, pOut, nOutBytes);   // 20261020 ZJH Q15g-P1
    return a->getResults(a->pCtx, static_cast<int>(nArg), pOut, nOutBytes);
}

// 20261020 ZJH 只给用例：按实例名写一条日志；没有这个实例返回 -1
QUARTZ_COMM_EXPORT int fakeCommLog(const char* szName, int nLevel, const char* szText) {
    std::lock_guard<std::mutex> lk(g_mtx);
    FakeInst* p = findLive(szName);
    if (!p) return -1;
    p->pApi->log(p->pApi->pCtx, nLevel, szText);
    return 0;
}

// 20261020 ZJH 只给用例：按实例名暂停 / 恢复读事件；没有这个实例返回 -1
QUARTZ_COMM_EXPORT int fakeCommPause(const char* szName, int bPause) {
    std::lock_guard<std::mutex> lk(g_mtx);
    FakeInst* p = findLive(szName);
    if (!p) return -1;
    p->bPaused = bPause != 0;
    return 0;
}

// 20261020 ZJH 只给用例：上膛——下一次走到这个位置时崩一次（CrashAt；0 退膛）
QUARTZ_COMM_EXPORT void fakeCommArmCrash(int nWhere) { g_nArm = nWhere; }

// 20261020 ZJH 只给用例：计数（0 create、1 start、2 stop、3 destroy、4 运行着的实例数（不算僵尸）、5 stop 时已收到 Shutdown 的次数）
QUARTZ_COMM_EXPORT int fakeCommStat(int nWhat) {
    std::lock_guard<std::mutex> lk(g_mtx);
    switch (nWhat) {
        case 0: return g_nCreate;
        case 1: return g_nStart;
        case 2: return g_nStop;
        case 3: return g_nDestroy;
        case 4: {
            int n = 0;
            for (const auto& kv : g_live) n += kv.second->bZombie ? 0 : 1;
            return n;
        }
        case 5: return g_nStopAfterShutdown;
        default: return -1;
    }
}

// 20261020 ZJH 只给用例：宿主表里给这个实例的访问等级；没有这个实例返回 -1
QUARTZ_COMM_EXPORT int fakeCommAccess(const char* szName) {
    std::lock_guard<std::mutex> lk(g_mtx);
    FakeInst* p = findLive(szName);
    return p ? static_cast<int>(p->nAccess) : -1;
}

// 20261020 ZJH 只给用例：实例收到的配置原文（start 那一份）
QUARTZ_COMM_EXPORT int fakeCommConfig(const char* szName, char* pOut, int nOutBytes) {
    std::lock_guard<std::mutex> lk(g_mtx);
    FakeInst* p = findLive(szName);
    if (!p) return -1;
    return quartzCommPutStr(pOut, nOutBytes, p->strConfig.c_str());
}

}   // extern "C"
