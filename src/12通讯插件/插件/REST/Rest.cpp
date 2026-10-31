// 20261020 ZJH Q15e-P3（设计 docs/superpowers/specs/2026-10-20-quartz-q15e-rest-design.md R1 / R2 / R5 / R9，取舍 E-a…E-n）：出厂通讯插件「REST」。
// 内嵌一个最小 HTTP/1.1 服务端（Winsock 非阻塞 + select，不链 Qt；拆包在 RestHttp.h、库与端点在 RestStore.h / RestApi.h），路径与 JSON 照 MERLIC REST 插件的 OpenAPI。
// 一个插件线程：select 10 ms 收连接与读写 → 每个连接按序处理收全了的请求（管线化；开始作业的请求挂起等结论，后面的排着）→ 取空事件队列进库 → 挂起的到点回 → 发与关。
// 网络框架同 TCP 文本插件的服务端（TCP 保活、满员拒绝、入口接异常、停实例 RST 让端口马上能再绑）。
// 20261020 ZJH Q15e 评审修正（取舍 E-i…E-n）：请求收不全 10 s 回 408、发不出去 30 s 断开（慢连接占名额）；满员先踢最久没动的空闲连接、拒绝的日志 10 s 汇总一条；
// 正在关的连接每轮最多读 32 KiB、最多留 64 个；应答积压超 1 MiB 先不处理后面的请求（背压，不再直接断开）；每个连接每轮最多处理 32 个请求；
// 逐个请求 / 事件接异常；accept 资源耗尽时歇 100 ms；起实例按宿主快照对齐模型；Expect: 100-continue 先回一行
// 20261029 ZJH 审核 P3c：满员时只踢至少 5 s 没有收发的空闲连接（同 TCP 文本 A4-6）——正在轮询的客户端不被一个新来的顶掉，没有可踢的照旧回 503
#include "RestApi.h"

#include <winsock2.h>   // 20261020 ZJH 先于 windows.h（全局定义了 WIN32_LEAN_AND_MEAN）
#include <ws2tcpip.h>   // 20261020 ZJH inet_pton / inet_ntop
#include <mstcpip.h>    // 20261020 ZJH SIO_KEEPALIVE_VALS
#include <windows.h>    // 20261020 ZJH GetTickCount64

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <exception>
#include <new>
#include <string>
#include <thread>
#include <vector>

namespace {   // 20261020 ZJH 本文件私有（只导出 CommAbi.h 的两个符号）

namespace kit = quartz::commkit;
namespace rh = quartz::resthttp;
namespace rs = quartz::reststore;
namespace ra = quartz::restapi;

constexpr const char* kName = "rest";            // 20261020 ZJH 插件名
constexpr const char* kVersion = "1.0.0";        // 20261020 ZJH 插件版本
constexpr int kSelectMs = 10;                    // 20261020 ZJH 一次 select 最多等多久
constexpr int kMaxConns = 32;                    // 20261020 ZJH 同时最多多少个连接（满了先踢空闲的，踢不出来回 503）
constexpr ULONGLONG kRequestTimeoutMs = 10000;   // 20261020 ZJH 评审 A-I2：一个请求从第一个字节起多久收不全回 408（慢速攻击）
constexpr ULONGLONG kSendStallMs = 30000;        // 20261020 ZJH 评审 A-I2：有积压却多久发不出一个字节就断开（只收不读）
constexpr ULONGLONG kCloseGraceMs = 2000;        // 20261020 ZJH 发完最后一个应答后等对端关多久，过了强关
constexpr std::size_t kMaxClosing = 64;          // 20261020 ZJH 评审 A-I2：正在关的连接最多留多少个（再多的直接 RST）
constexpr ULONGLONG kRejectLogMs = 10000;        // 20261020 ZJH 评审 A-I2：满员拒绝的日志多久汇总一条
constexpr std::size_t kMaxInBytes = 1024 * 1024; // 20261020 ZJH 一个连接收到还没处理的字节上限（挂起时对端还在灌：断开）
constexpr std::size_t kSoftOutBytes = 1024 * 1024;   // 20261020 ZJH 评审 A-I4：应答积压超过这个先不处理后面的请求（背压；断开只交给发送停滞时限）
constexpr int kMaxRequestsPerRound = 32;         // 20261020 ZJH 评审 A-M1：一个连接一轮最多处理多少个请求（剩下的下一轮接着）
constexpr int kMaxReadsPerRound = 16;            // 20261020 ZJH 一个连接一轮最多读几次（对端一直灌也出得来）
constexpr int kMaxClosingReads = 8;              // 20261020 ZJH 评审 A-I3：正在关的连接一轮最多读几次（4 KiB 一次）
constexpr int kMaxAcceptsPerRound = 16;          // 20261020 ZJH 一轮最多收几个新连接
constexpr ULONGLONG kAcceptPauseMs = 100;        // 20261020 ZJH 评审 A-M10：accept 资源耗尽时歇多久不收
// 20261029 ZJH 审核 P3c：满员时可踢的空闲连接至少这么久没有收发——同 TCP 文本（审核 A4-6）的口径；内置网页每 0.5–3 s 轮询一次、
// 20261029 ZJH MERLIC 式的客户端按秒轮询事件，5 s 内有过往来的算正在用（踢了它，那个客户端这一问就断在半路）
constexpr ULONGLONG kEvictIdleMs = 5000;         // 20261029 ZJH 审核 P3c：满员时可踢的空闲连接最少空闲多久（毫秒）

// 20261020 ZJH 一个连接
struct Conn {
    SOCKET             hSock = INVALID_SOCKET;   // 20261020 ZJH 套接字（非阻塞）
    std::string        strPeer;                  // 20261020 ZJH 对端「地址:端口」（日志用）
    std::string        strIn;                    // 20261020 ZJH 收到还没处理的字节
    std::string        strOut;                   // 20261020 ZJH 等着发出去的字节
    ULONGLONG          nLastActiveMs = 0;        // 20261020 ZJH 最近一次收发（空闲超时用）
    ULONGLONG          nRequestStartMs = 0;      // 20261020 ZJH 正在收的这个请求的第一个字节什么时候到的（0 = 没有半截请求）
    ULONGLONG          nLastSendMs = 0;          // 20261020 ZJH 积压最近一次发出去字节（或开始有积压）的时刻
    unsigned long long nWaitAction = 0;          // 20261020 ZJH 挂起：在等这个动作的结论（0 = 没挂起）
    ULONGLONG          nWaitDeadlineMs = 0;      // 20261020 ZJH 挂起最多等到什么时候
    bool               bWaitKeepAlive = true;    // 20261020 ZJH 挂起的那个请求要不要留连接
    bool               bWaitHead = false;        // 20261020 ZJH 挂起的那个请求是不是 HEAD
    bool               bContinueSent = false;    // 20261020 ZJH 正在收的这个请求已经回过 100 Continue
    bool               bCloseAfterFlush = false; // 20261020 ZJH 发完就关（Connection: close / 坏请求）
    bool               bPeerClosed = false;      // 20261020 ZJH 对端关了发送方向：不再读，处理完收到的、发完就关
    bool               bDead = false;            // 20261020 ZJH 要关了（这一轮末尾 RST）
};

// 20261020 ZJH 一个发完了、正在等对端关的连接（读掉对端还在发的，超时强关；不直接 closesocket：接收缓冲里有没读的会 RST 掉还在路上的应答）
struct Closing {
    SOCKET    hSock = INVALID_SOCKET;   // 20261020 ZJH 套接字
    ULONGLONG nDeadlineMs = 0;          // 20261020 ZJH 最晚什么时候强关
};

// 20261020 ZJH 一个实例
struct RestInst {
    const QuartzCommHostApi* pApi = nullptr;      // 20261020 ZJH 宿主表（start 到 stop 返回之间有效）
    kit::InstanceConfig      cfg;                 // 20261020 ZJH 这一次起的配置
    ra::Settings             set;                 // 20261020 ZJH 设置
    ULONGLONG                nIdleMs = 60000;     // 20261020 ZJH 连接空闲多久关（参数 idleTimeoutSec）
    ULONGLONG                nStartWaitMs = 3000; // 20261020 ZJH 开始作业的 POST 最多等多久的结论（参数 startWaitSec，取舍 E-e）
    bool                     bControl = false;    // 20261020 ZJH 授予了控制（没有：动作回 403）
    bool                     bWsa = false;        // 20261020 ZJH WSAStartup 过
    SOCKET                   hListen = INVALID_SOCKET;   // 20261020 ZJH 监听
    ULONGLONG                nAcceptPauseUntil = 0;      // 20261020 ZJH accept 资源耗尽：这之前不收新连接
    unsigned                 nRejected = 0;              // 20261020 ZJH 满员拒绝了几个还没报
    ULONGLONG                nRejectLogMs = 0;           // 20261020 ZJH 上一次报满员的时刻
    std::vector<Conn>        vecConns;            // 20261020 ZJH 连接
    std::vector<Closing>     vecClosing;          // 20261020 ZJH 正在关的
    ra::Model                model;               // 20261020 ZJH 五个库与端点
    ra::HostPort             host;                // 20261020 ZJH 宿主的三个口子
    std::thread              thr;                 // 20261020 ZJH 插件线程
    std::atomic<bool>        bStop{false};        // 20261020 ZJH 要停
};

std::string wsaText(int nErr) {
    std::string s = "WSA " + std::to_string(nErr);   // 20261020 ZJH 码
    if (nErr == WSAEADDRINUSE) s += "（端口被占用）";
    else if (nErr == WSAEACCES) s += "（被拒：端口要权限、或被防火墙 / 别的程序独占）";
    else if (nErr == WSAEADDRNOTAVAIL) s += "（这台电脑没有这个地址）";
    return s;
}
void logInfo(RestInst* p, const std::string& s) { kit::hostLog(p->pApi, QUARTZ_COMM_LOG_INFO, s); }
void logWarn(RestInst* p, const std::string& s) { kit::hostLog(p->pApi, QUARTZ_COMM_LOG_WARN, s); }
void logDebug(RestInst* p, const std::string& s) { kit::hostLog(p->pApi, QUARTZ_COMM_LOG_DEBUG, s); }   // 20261020 ZJH 宿主按实例日志级别过滤

// 20261020 ZJH 非阻塞、关 Nagle、开 TCP 保活（同 TCP 文本插件）
void tune(SOCKET s) {
    u_long nOn = 1;   // 20261020 ZJH 非阻塞
    ioctlsocket(s, FIONBIO, &nOn);
    BOOL bNoDelay = TRUE;   // 20261020 ZJH 应答马上走
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&bNoDelay), static_cast<int>(sizeof(bNoDelay)));
    tcp_keepalive kaVals = {};   // 20261020 ZJH 空闲 5 s 起探、每 1 s 一次
    kaVals.onoff = 1;
    kaVals.keepalivetime = 5000;
    kaVals.keepaliveinterval = 1000;
    DWORD nRet = 0;
    WSAIoctl(s, SIO_KEEPALIVE_VALS, &kaVals, static_cast<DWORD>(sizeof(kaVals)), nullptr, 0, &nRet, nullptr, nullptr);
}

// 20261020 ZJH 立即关（RST）
void closeAbort(SOCKET s) {
    if (s == INVALID_SOCKET) return;
    linger lingerAbort = {1, 0};   // 20261020 ZJH l_onoff = 1、l_linger = 0
    setsockopt(s, SOL_SOCKET, SO_LINGER, reinterpret_cast<const char*>(&lingerAbort), static_cast<int>(sizeof(lingerAbort)));
    closesocket(s);
}

std::string peerText(const sockaddr_in& addr) {
    char sz[INET_ADDRSTRLEN] = {};   // 20261020 ZJH 点分十进制
    inet_ntop(AF_INET, &addr.sin_addr, sz, sizeof(sz));
    return std::string(sz) + ':' + std::to_string(ntohs(addr.sin_port));
}

// 20261020 ZJH 发完了的连接转去等对端关（发 FIN；正在关的满了就直接 RST，评审 A-I2）
void beginClose(RestInst* p, SOCKET s) {
    if (p->vecClosing.size() >= kMaxClosing) {
        closeAbort(s);
        return;
    }
    shutdown(s, SD_SEND);
    p->vecClosing.push_back(Closing{s, GetTickCount64() + kCloseGraceMs});
}

// ===========================================================================
// 20261020 ZJH 请求
// ===========================================================================
// 20261020 ZJH 往一个连接里排一个应答（原样的字节）
void queueRaw(Conn& c, const std::string& strBytes) {
    if (c.bDead) return;
    if (c.strOut.empty()) c.nLastSendMs = GetTickCount64();   // 20261020 ZJH 开始有积压：发送停滞从这一刻算
    c.strOut += strBytes;
}
void queueReply(RestInst* p, Conn& c, int nStatus, const std::string& strContentType, const std::string& strBody, bool bKeepAlive, bool bHead, const std::string& strExtra = std::string()) {
    queueRaw(c, rh::response(nStatus, strContentType, strBody, p->model.session(), bKeepAlive, bHead, strExtra));
    if (!bKeepAlive) c.bCloseAfterFlush = true;
}

// 20261020 ZJH 处理一个连接里收全了的请求（按序；挂起时停下等、后面的排着；要关的不再处理；积压太多先停；一轮最多 kMaxRequestsPerRound 个）
void processRequests(RestInst* p, Conn& c) {
    for (int k = 0; k < kMaxRequestsPerRound && !p->bStop.load(); ++k) {
        if (c.bDead || c.bCloseAfterFlush || c.nWaitAction != 0 || c.strIn.empty() || c.strOut.size() > kSoftOutBytes) return;
        rh::Request req;       // 20261020 ZJH 一个请求
        std::size_t nUsed = 0; // 20261020 ZJH 它占的字节
        int nStatus = 0;       // 20261020 ZJH 坏请求该回的状态码
        std::string strWhy;    // 20261020 ZJH 坏在哪
        bool bContinue = false;   // 20261020 ZJH 头收全了、带 Expect: 100-continue、体还没到
        const rh::Parse e = rh::takeRequest(c.strIn, &req, &nUsed, &nStatus, &strWhy, &bContinue);
        if (e == rh::Parse::NeedMore) {
            if (bContinue && !c.bContinueSent) {   // 20261020 ZJH 评审 A-M5 / B-M11：先回一行，客户端再发体
                queueRaw(c, "HTTP/1.1 100 Continue\r\n\r\n");
                c.bContinueSent = true;
            }
            return;
        }
        if (e == rh::Parse::Error) {   // 20261020 ZJH 字节流对不上了：回错误、发完就关
            logDebug(p, c.strPeer + " 坏请求：" + strWhy);
            queueReply(p, c, nStatus, ra::kJson, ra::apiError(nStatus, nStatus < 500 ? "BadRequest" : "Generic", strWhy).strBody, false, false);
            c.strIn.clear();
            c.nRequestStartMs = 0;
            return;
        }
        c.strIn.erase(0, nUsed);
        c.nRequestStartMs = c.strIn.empty() ? 0 : GetTickCount64();   // 20261020 ZJH 后面还有：下一个请求从现在算
        c.bContinueSent = false;
        const bool bHead = req.strMethod == "HEAD";   // 20261020 ZJH HEAD 不写体
        ra::Reply r;   // 20261020 ZJH 应答
        try {          // 20261020 ZJH 评审 A-M9：一个请求出异常只回 500 并关这个连接，不让整个服务停掉
            r = p->model.handle(req, p->host, p->bControl, p->set.bServeWebApp);
        } catch (const std::exception& ex) {
            logWarn(p, std::string("处理请求时出错：") + ex.what());
            queueReply(p, c, 500, ra::kJson, ra::apiError(500, "Generic", "internal error").strBody, false, bHead);
            return;
        }
        logDebug(p, req.strMethod + ' ' + rh::printableTarget(req.strTarget) + " → " + (r.nWaitAction ? std::string("等结论") : std::to_string(r.nStatus)));
        if (r.nWaitAction != 0) {   // 20261020 ZJH 开始作业：挂起等结论（取舍 E-e）
            c.nWaitAction = r.nWaitAction;
            c.nWaitDeadlineMs = GetTickCount64() + p->nStartWaitMs;
            c.bWaitKeepAlive = req.bKeepAlive;
            c.bWaitHead = bHead;
            return;
        }
        queueReply(p, c, r.nStatus, r.strContentType, r.strBody, req.bKeepAlive, bHead, r.strExtraHeaders);
    }
}

// 20261020 ZJH 挂起的连接：动作有结论了或到点了就回 {action_id, job_id}；收到了还没处理的（被每轮上限 / 背压 / 挂起压着的）接着处理
void resumeWaiting(RestInst* p) {
    const ULONGLONG nNow = GetTickCount64();
    for (Conn& c : p->vecConns) {
        if (c.bDead) continue;
        if (c.nWaitAction != 0) {
            if (!p->model.actionSettled(c.nWaitAction) && nNow < c.nWaitDeadlineMs) continue;
            const std::string strBody = p->model.recipeActionReply(c.nWaitAction);   // 20261020 ZJH 等不到时 job_id 是 null
            c.nWaitAction = 0;
            queueReply(p, c, 200, ra::kJson, strBody, c.bWaitKeepAlive, c.bWaitHead);
            c.nLastActiveMs = nNow;
        }
        if (!c.strIn.empty()) processRequests(p, c);   // 20261020 ZJH 评审 A-M1：不能只靠下一次可读——没有新数据来时排着的请求会卡住
    }
}

// ===========================================================================
// 20261020 ZJH 事件
// ===========================================================================
// 20261020 ZJH 处理一个事件；返回假 = Shutdown
bool handleEvent(RestInst* p, int nType, const char* szJson) {
    if (nType == QUARTZ_COMM_EVENT_SHUTDOWN) return false;
    kit::JsonValue objEvent;   // 20261020 ZJH 载荷
    if (!kit::parseJson(szJson, &objEvent) || !objEvent.isObject()) return true;
    if (objEvent["dropped"].toInt(0) > 0) logWarn(p, "事件队列满丢了 " + std::to_string(objEvent["dropped"].toInt(0)) + " 个事件：结果 / 作业 / 错误库里会缺");
    try {   // 20261020 ZJH 评审 A-M9：一个事件出异常记日志、接着处理下一个
        p->model.onEvent(nType, objEvent);
    } catch (const std::exception& ex) {
        logWarn(p, std::string("处理事件时出错：") + ex.what());
    }
    return true;
}

// ===========================================================================
// 20261020 ZJH 网络
// ===========================================================================
// 20261020 ZJH 开监听（start 里调：端口占着当场起不来、原因上页面）
bool openListen(RestInst* p, std::string* pErr) {
    SOCKET hNew = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (hNew == INVALID_SOCKET) { *pErr = "建不了套接字：" + wsaText(WSAGetLastError()); return false; }
    BOOL bExclusive = TRUE;   // 20261020 ZJH 不许别的程序抢同一个端口
    setsockopt(hNew, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&bExclusive), static_cast<int>(sizeof(bExclusive)));
    sockaddr_in addr = {};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<u_short>(p->set.nPort));
    if (inet_pton(AF_INET, p->set.strBind.c_str(), &addr.sin_addr) != 1) {
        closesocket(hNew);
        *pErr = "监听地址不对：" + p->set.strBind;
        return false;
    }
    if (bind(hNew, reinterpret_cast<const sockaddr*>(&addr), static_cast<int>(sizeof(addr))) != 0 || listen(hNew, SOMAXCONN) != 0) {
        const int nErr = WSAGetLastError();
        closesocket(hNew);
        *pErr = "端口 " + p->set.strBind + ':' + std::to_string(p->set.nPort) + " 打不开：" + wsaText(nErr);
        return false;
    }
    u_long nOn = 1;
    ioctlsocket(hNew, FIONBIO, &nOn);
    p->hListen = hNew;
    return true;
}

// 20261020 ZJH 满员时腾一个名额：踢掉最久没动的空闲连接（没有半截请求、没有积压、没挂起）；踢不出来返回假（评审 A-I2）
// 20261029 ZJH 审核 P3c（P2c 报）：原来没有最短空闲门槛——满员时新来的一个连接就把最久没动的那个顶掉，哪怕它半秒前刚问过。
// 20261029 ZJH 照 TCP 文本（审核 A4-6）：还得至少 kEvictIdleMs 没有收发才算可踢；一个都不够格就返回假，由调用方按满员回 503（新来的可以重试）
bool evictIdle(RestInst* p) {
    const ULONGLONG nNow = GetTickCount64();   // 20261029 ZJH 此刻（判空闲了多久）
    Conn* pOldest = nullptr;   // 20261020 ZJH 最久没动的空闲连接
    // 20261029 ZJH 挑一个：够空闲、且比已挑中的更久没动
    for (Conn& c : p->vecConns) {
        const bool bIdle = !c.bDead && !c.bCloseAfterFlush && c.nWaitAction == 0 && c.strIn.empty() && c.strOut.empty()
                           && nNow > c.nLastActiveMs && nNow - c.nLastActiveMs >= kEvictIdleMs;   // 20261029 ZJH 审核 P3c：够久没收发（先判大小再相减：不下溢）
        if (bIdle && (!pOldest || c.nLastActiveMs < pOldest->nLastActiveMs)) pOldest = &c;
    }
    if (!pOldest) return false;
    logDebug(p, "连接满了：踢掉最久没动的空闲连接 " + pOldest->strPeer);
    beginClose(p, pOldest->hSock);
    pOldest->hSock = INVALID_SOCKET;   // 20261020 ZJH 已交给正在关的表：这一轮末尾只摘掉、不再关
    pOldest->bDead = true;
    return true;
}

// 20261020 ZJH 收新连接（满了先踢空闲的，踢不出来回 503、发完等对端关；拒绝的日志限频）
void acceptAll(RestInst* p) {
    for (int k = 0; k < kMaxAcceptsPerRound; ++k) {
        sockaddr_in addr = {};
        int nLen = static_cast<int>(sizeof(addr));
        SOCKET hNew = accept(p->hListen, reinterpret_cast<sockaddr*>(&addr), &nLen);
        if (hNew == INVALID_SOCKET) {
            const int nErr = WSAGetLastError();   // 20261020 ZJH 没有了（WSAEWOULDBLOCK）或出错
            if (nErr != WSAEWOULDBLOCK) {          // 20261020 ZJH 评审 A-M10：资源耗尽（WSAEMFILE / WSAENOBUFS）：歇一会儿，不让监听口把 select 变成空转
                p->nAcceptPauseUntil = GetTickCount64() + kAcceptPauseMs;
                logDebug(p, "收不了新连接：" + wsaText(nErr));
            }
            return;
        }
        tune(hNew);
        int nLive = 0;   // 20261020 ZJH 活着的连接数
        for (const Conn& c : p->vecConns) nLive += c.bDead ? 0 : 1;
        if (nLive >= kMaxConns && !evictIdle(p)) {
            const std::string strReply = rh::response(503, ra::kJson, ra::apiError(503, "Generic", "too many connections").strBody, p->model.session(), false);
            send(hNew, strReply.data(), static_cast<int>(strReply.size()), 0);   // 20261020 ZJH 尽力发（新连接的发送缓冲是空的）
            beginClose(p, hNew);
            ++p->nRejected;
            continue;
        }
        Conn c;   // 20261020 ZJH 新连接
        c.hSock = hNew;
        c.strPeer = peerText(addr);
        c.nLastActiveMs = GetTickCount64();
        logDebug(p, "连上：" + c.strPeer);
        p->vecConns.push_back(std::move(c));
    }
}

// 20261020 ZJH 读一个连接，收全了的请求逐个处理
void readConn(RestInst* p, Conn& c) {
    char szBuf[8192];   // 20261020 ZJH 一次最多读 8 KiB
    for (int k = 0; k < kMaxReadsPerRound; ++k) {
        const int nGot = recv(c.hSock, szBuf, static_cast<int>(sizeof(szBuf)), 0);
        if (nGot > 0) {
            c.nLastActiveMs = GetTickCount64();
            if (c.bCloseAfterFlush) continue;   // 20261020 ZJH 要关了：后面来的不处理（读掉免得 RST）
            if (c.strIn.empty()) c.nRequestStartMs = c.nLastActiveMs;   // 20261020 ZJH 一个新请求的第一个字节
            c.strIn.append(szBuf, static_cast<std::size_t>(nGot));
            if (c.strIn.size() > kMaxInBytes) {   // 20261020 ZJH 挂起 / 背压时对端还在灌
                logWarn(p, "收到太多没处理的请求（超过 1 MiB）：断开 " + c.strPeer);
                c.bDead = true;
                return;
            }
            processRequests(p, c);
            if (c.bDead) return;
            continue;
        }
        if (nGot == 0) {   // 20261020 ZJH 对端关了发送方向：收到的处理完、发完就关
            c.bPeerClosed = true;
            return;
        }
        if (WSAGetLastError() != WSAEWOULDBLOCK) { logDebug(p, "断开：" + c.strPeer + "（" + wsaText(WSAGetLastError()) + "）"); c.bDead = true; }
        return;
    }
}

// 20261020 ZJH 发一个连接的积压
void writeConn(RestInst* p, Conn& c) {
    while (!c.strOut.empty()) {
        const int nSent = send(c.hSock, c.strOut.data(), static_cast<int>(std::min<std::size_t>(c.strOut.size(), 64 * 1024)), 0);
        if (nSent > 0) {
            c.strOut.erase(0, static_cast<std::size_t>(nSent));
            c.nLastActiveMs = GetTickCount64();
            c.nLastSendMs = c.nLastActiveMs;   // 20261020 ZJH 发出去了：发送停滞重新算
            continue;
        }
        if (WSAGetLastError() != WSAEWOULDBLOCK) { logDebug(p, "断开：" + c.strPeer + "（" + wsaText(WSAGetLastError()) + "）"); c.bDead = true; }
        return;   // 20261020 ZJH 发送缓冲满了：下一轮再发
    }
}

// 20261020 ZJH 一轮网络：select、收连接、读、写
void pollNetwork(RestInst* p) {
    fd_set fdRead, fdWrite;   // 20261020 ZJH 可读 / 可写
    FD_ZERO(&fdRead);
    FD_ZERO(&fdWrite);
    const bool bListen = p->hListen != INVALID_SOCKET && GetTickCount64() >= p->nAcceptPauseUntil;   // 20261020 ZJH 这一轮收不收新连接
    if (bListen) FD_SET(p->hListen, &fdRead);
    int nSockets = bListen ? 1 : 0;   // 20261020 ZJH 放进去了几个
    for (const Conn& c : p->vecConns) {
        if (c.bDead) continue;
        if (!c.bPeerClosed) FD_SET(c.hSock, &fdRead);   // 20261020 ZJH 对端关了的不再读
        if (!c.strOut.empty()) FD_SET(c.hSock, &fdWrite);
        if (!c.bPeerClosed || !c.strOut.empty()) ++nSockets;
    }
    if (nSockets == 0) { Sleep(kSelectMs); return; }   // 20261020 ZJH Winsock 的 select 不许集合全空：自己睡
    timeval tvWait = {0, kSelectMs * 1000};   // 20261020 ZJH 最多等 10 ms（事件队列也要按时取）
    const int nReady = select(0, &fdRead, &fdWrite, nullptr, &tvWait);
    if (nReady < 0) { Sleep(kSelectMs); return; }   // 20261020 ZJH 出错：睡一轮，不空转
    if (nReady == 0) return;
    if (bListen && FD_ISSET(p->hListen, &fdRead)) acceptAll(p);
    for (Conn& c : p->vecConns) {
        if (p->bStop.load()) return;
        if (!c.bDead && !c.bPeerClosed && FD_ISSET(c.hSock, &fdRead)) readConn(p, c);
        if (!c.bDead && FD_ISSET(c.hSock, &fdWrite)) writeConn(p, c);
    }
}

// 20261020 ZJH 正在关的：对端关了或超时就关掉（读掉对端还在发的；评审 A-I3：一轮最多读 kMaxClosingReads 次，对端一直灌也出得来）
void reapClosing(RestInst* p) {
    const ULONGLONG nNow = GetTickCount64();
    for (std::size_t i = p->vecClosing.size(); i > 0; --i) {
        Closing& x = p->vecClosing[i - 1];
        char szBuf[4096];   // 20261020 ZJH 对端发来的一律丢掉
        int nGot = 0;
        for (int k = 0; k < kMaxClosingReads; ++k) {
            nGot = recv(x.hSock, szBuf, static_cast<int>(sizeof(szBuf)), 0);
            if (nGot <= 0) break;
        }
        const bool bPeerGone = nGot == 0 || (nGot < 0 && WSAGetLastError() != WSAEWOULDBLOCK);   // 20261020 ZJH 对端关了 / 断了
        if (!bPeerGone && nNow < x.nDeadlineMs) continue;
        if (bPeerGone) closesocket(x.hSock);   // 20261020 ZJH 对端先关：被动关闭
        else closeAbort(x.hSock);              // 20261020 ZJH 对端不关（或一直灌）：超时强关
        p->vecClosing.erase(p->vecClosing.begin() + static_cast<std::ptrdiff_t>(i - 1));
    }
}

// 20261020 ZJH 把新积压试着发一次；按时限处理（请求收不全 → 408、发不出去 → 断、空闲 → 关）；关掉死的（RST）、发完要关的（转去等对端关）
void flushAndReap(RestInst* p) {
    for (Conn& c : p->vecConns) {
        if (!c.bDead && !c.strOut.empty()) writeConn(p, c);
    }
    // 20261020 ZJH 取时刻放在写之后：写会更新 nLastActiveMs / nLastSendMs，先取再写会让「现在 − 上次」无符号下溢（端到端连跑实发）
    const ULONGLONG nNow = GetTickCount64();
    for (Conn& c : p->vecConns) {
        if (c.bDead) continue;
        // 20261020 ZJH 评审 A-I2：一个请求从第一个字节起 10 s 还没收全（慢速攻击 / 断了的客户端）：408 并关
        if (c.nWaitAction == 0 && !c.bCloseAfterFlush && !c.strIn.empty() && c.nRequestStartMs != 0 && nNow > c.nRequestStartMs && nNow - c.nRequestStartMs > kRequestTimeoutMs) {
            logDebug(p, "请求收不全：关 " + c.strPeer);
            queueReply(p, c, 408, ra::kJson, ra::apiError(408, "BadRequest", "request not completed in time").strBody, false, false);
            c.strIn.clear();
            c.nRequestStartMs = 0;
        }
        // 20261020 ZJH 评审 A-I2：有积压却 30 s 发不出一个字节（对端只收不读）：断开（积压多少不再判死，评审 A-I4）
        if (!c.strOut.empty() && nNow > c.nLastSendMs && nNow - c.nLastSendMs > kSendStallMs) {
            logDebug(p, "对端不收数据：断开 " + c.strPeer);
            c.bDead = true;
        }
    }
    for (std::size_t i = p->vecConns.size(); i > 0; --i) {
        Conn& c = p->vecConns[i - 1];
        const bool bIdle = c.nWaitAction == 0 && c.strOut.empty() && c.strIn.empty() && nNow > c.nLastActiveMs && nNow - c.nLastActiveMs > p->nIdleMs;   // 20261020 ZJH 空闲超时（挂起的、收了半截的不算）
        const bool bDone = c.strOut.empty() && c.nWaitAction == 0 && (c.bCloseAfterFlush || c.bPeerClosed);   // 20261020 ZJH 该说的说完了
        if (!c.bDead && !bIdle && !bDone) continue;
        if (c.bDead) {
            closeAbort(c.hSock);   // 20261020 ZJH 被踢的已经交给正在关的表（套接字置空）：这里什么都不做
        } else {
            beginClose(p, c.hSock);   // 20261020 ZJH 发 FIN，等对端关（读掉它还在发的，不 RST 掉应答）
            if (bIdle) logDebug(p, "空闲太久：关 " + c.strPeer);
        }
        p->vecConns.erase(p->vecConns.begin() + static_cast<std::ptrdiff_t>(i - 1));
    }
    reapClosing(p);
    // 20261020 ZJH 评审 A-I2：满员拒绝的日志 10 s 汇总一条（原来每拒一个记一条，洪水时每秒上千行）
    if (p->nRejected > 0 && (p->nRejectLogMs == 0 || nNow - p->nRejectLogMs >= kRejectLogMs)) {
        logWarn(p, "连接满了（" + std::to_string(kMaxConns) + " 个）：拒了 " + std::to_string(p->nRejected) + " 个新连接");
        p->nRejected = 0;
        p->nRejectLogMs = nNow;
    }
}

// 20261020 ZJH 关全部套接字（停实例：一律 RST，端口马上能再绑）
void closeAll(RestInst* p) {
    for (Conn& c : p->vecConns) closeAbort(c.hSock);
    p->vecConns.clear();
    for (Closing& x : p->vecClosing) closeAbort(x.hSock);
    p->vecClosing.clear();
    if (p->hListen != INVALID_SOCKET) closesocket(p->hListen);
    p->hListen = INVALID_SOCKET;
}

// 20261020 ZJH 插件线程：网络 → 事件 → 挂起的到点回、排着的接着处理 → 发与关，直到 Shutdown 或要停
void runLoop(RestInst* p) {
    logInfo(p, "HTTP 服务在 http://" + p->set.strBind + ':' + std::to_string(p->set.nPort) + "/（API 在 /api/v1）");
    bool bRun = true;   // 20261020 ZJH 没收到 Shutdown
    while (bRun && !p->bStop.load()) {
        pollNetwork(p);
        for (;;) {   // 20261020 ZJH 把事件队列取空（超时 0）
            int nType = QUARTZ_COMM_EVENT_NONE;
            const char* szJson = p->pApi->waitEvent(p->pApi->pCtx, 0, &nType);
            if (!szJson) break;
            if (!handleEvent(p, nType, szJson)) { bRun = false; break; }
        }
        resumeWaiting(p);
        flushAndReap(p);
    }
    closeAll(p);
}

void runGuarded(RestInst* p) {
    try {
        runLoop(p);
    } catch (const std::exception& e) {
        kit::hostLog(p->pApi, QUARTZ_COMM_LOG_ERROR, std::string("插件线程异常退出：") + e.what());
        closeAll(p);
    } catch (...) {
        kit::hostLog(p->pApi, QUARTZ_COMM_LOG_ERROR, "插件线程异常退出");
        closeAll(p);
    }
}

// ===========================================================================
// 20261020 ZJH 函数表（入口一律接住异常）
// ===========================================================================
const char* pluginName() { return kName; }
const char* pluginVersion() { return kVersion; }
const char* pluginDescription() { return "REST：内嵌 HTTP 服务，照 MERLIC REST 插件的端点查状态 / 配方 / 作业 / 结果 / 事件 / 错误、发动作；带一个内置网页"; }
unsigned int pluginCapabilities() { return QUARTZ_COMM_ACCESS_MONITOR | QUARTZ_COMM_ACCESS_CONTROL; }
const char* pluginParamSpecs() { return ra::paramSpecsJson(); }

int pluginValidate(const char* szConfig, char* pOut, int nOutBytes) {
    try {
        kit::InstanceConfig cfg;   // 20261020 ZJH 配置
        std::string strErr;        // 20261020 ZJH 读不出的原因
        if (!kit::parseInstanceConfig(szConfig, &cfg, &strErr)) {
            const std::string s = R"({"messages":[{"level":"error","text":)" + kit::jsonQuote("配置读不出：" + strErr) + "}]}";
            return quartzCommPutStr(pOut, nOutBytes, s.c_str());
        }
        return quartzCommPutStr(pOut, nOutBytes, ra::validateJson(cfg).c_str());
    } catch (...) {
        return quartzCommPutStr(pOut, nOutBytes, R"({"messages":[{"level":"error","text":"校验时插件内部出错"}]})");
    }
}

void* pluginCreate() { return new (std::nothrow) RestInst(); }
void pluginDestroy(void* h) { delete static_cast<RestInst*>(h); }

int startImpl(RestInst* p, const char* szConfig, const QuartzCommHostApi* pApi, char* pErr, int nErrBytes) {
    if (p->thr.joinable()) p->thr.join();   // 20261020 ZJH 评审 A-M12c：线程自己退了（Shutdown / 异常）、宿主没调 stop 又起：先收掉，免得给 joinable 的 std::thread 赋值直接 terminate
    std::string strErr;   // 20261020 ZJH 起不来的原因
    if (!kit::parseInstanceConfig(szConfig, &p->cfg, &strErr)) {
        quartzCommCopyStr(pErr, nErrBytes, ("配置读不出：" + strErr).c_str());
        return 1;
    }
    p->set = ra::settingsOf(p->cfg);
    p->nIdleMs = static_cast<ULONGLONG>(std::max(0.1, p->set.dIdleTimeoutSec) * 1000.0);
    p->nStartWaitMs = static_cast<ULONGLONG>(std::max(0.0, p->set.dStartWaitSec) * 1000.0);
    p->bControl = (pApi->nAccess & QUARTZ_COMM_ACCESS_CONTROL) != 0;
    p->pApi = pApi;
    p->bStop = false;
    p->nAcceptPauseUntil = 0;
    p->nRejected = 0;
    p->nRejectLogMs = 0;
    p->model.reset(p->set, rs::newSessionId());   // 20261020 ZJH 新会话：库清空、号从 1 起
    p->model.seed(kit::hostStatus(pApi));         // 20261020 ZJH 评审 A-M2 / B-M10：按宿主快照对齐状态与在跑的作业
    // 20261020 ZJH 宿主的三个口子（插件线程里调；宿主表在 start 到 stop 之间有效）
    p->host.fnStatus = [p] { return kit::hostStatus(p->pApi); };
    p->host.fnRecipes = [p] { return kit::hostRecipes(p->pApi); };
    p->host.fnQueue = [p](const std::string& strJson, std::string* pHostErr) {
        unsigned int nActionId = 0;   // 20261020 ZJH 宿主的动作号（本插件按 userId 对，不用它）
        char szErr[512] = {};
        const int nRc = p->pApi->queueAction(p->pApi->pCtx, strJson.c_str(), &nActionId, szErr, static_cast<int>(sizeof(szErr)));
        if (nRc != 0) *pHostErr = szErr;
        return nRc;
    };
    WSADATA wsaData = {};   // 20261020 ZJH Winsock 2.2
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
        quartzCommCopyStr(pErr, nErrBytes, "Winsock 起不来");
        p->pApi = nullptr;
        return 2;
    }
    p->bWsa = true;
    if (!openListen(p, &strErr)) {   // 20261020 ZJH 端口占着当场起不来（原因上页面）
        quartzCommCopyStr(pErr, nErrBytes, strErr.c_str());
        WSACleanup();
        p->bWsa = false;
        p->pApi = nullptr;
        return 3;
    }
    p->thr = std::thread(runGuarded, p);   // 20261020 ZJH 起不了会抛 std::system_error（外面一层接）
    return 0;
}

int pluginStart(void* h, const char* szConfig, const QuartzCommHostApi* pApi, char* pErr, int nErrBytes) {
    auto* p = static_cast<RestInst*>(h);   // 20261020 ZJH 这个实例
    try {
        return startImpl(p, szConfig, pApi, pErr, nErrBytes);
    } catch (const std::exception& e) {
        quartzCommCopyStr(pErr, nErrBytes, (std::string("起不来：") + e.what()).c_str());
    } catch (...) {
        quartzCommCopyStr(pErr, nErrBytes, "起不来：插件内部出错");
    }
    closeAll(p);
    if (p->bWsa) WSACleanup();
    p->bWsa = false;
    p->pApi = nullptr;
    return 4;
}

void pluginStop(void* h) {
    auto* p = static_cast<RestInst*>(h);
    p->bStop = true;
    if (p->thr.joinable()) p->thr.join();   // 20261020 ZJH 最多等一轮（≈ 10 ms；处理请求 / 读都有每轮上限）
    closeAll(p);                             // 20261020 ZJH 线程已经关过；兜底
    if (p->bWsa) WSACleanup();
    p->bWsa = false;
    p->pApi = nullptr;   // 20261020 ZJH stop 返回之后不许再碰宿主表
}

const QuartzCommVTable g_vt = {
    sizeof(QuartzCommVTable), pluginName, pluginVersion, pluginDescription, pluginCapabilities, pluginParamSpecs, pluginValidate,
    pluginCreate, pluginDestroy, pluginStart, pluginStop,
};

}   // namespace

extern "C" {

QUARTZ_COMM_EXPORT unsigned int quartzCommAbiVersion(void) { return QUARTZ_COMM_ABI_VERSION; }
QUARTZ_COMM_EXPORT const QuartzCommVTable* quartzCommVTable(void) { return &g_vt; }

}   // extern "C"
