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

namespace kit = quartz::commkit;  // 20261031 ZJH 插件工具头的命名空间起个短别名
namespace rh = quartz::resthttp;  // 20261031 ZJH HTTP 编解码的命名空间别名
namespace rs = quartz::reststore;                // 20261031 ZJH 内存数据库的命名空间别名
namespace ra = quartz::restapi;                  // 20261031 ZJH 端点与模型的命名空间别名

constexpr const char* kName = "rest";            // 20261020 ZJH 插件名
constexpr const char* kVersion = "1.0.0";        // 20261020 ZJH 插件版本
constexpr int kSelectMs = 10;                    // 20261020 ZJH 一次 select 最多等多久
constexpr int kMaxConns = 32;                    // 20261020 ZJH 同时最多多少个连接（满了先踢空闲的，踢不出来回 503）
constexpr ULONGLONG kRequestTimeoutMs = 10000;   // 20261020 ZJH 评审 A-I2：一个请求从第一个字节起多久收不全回 408（慢速攻击）
constexpr ULONGLONG kSendStallMs = 30000;        // 20261020 ZJH 评审 A-I2：有积压却多久发不出一个字节就断开（只收不读）
constexpr ULONGLONG kCloseGraceMs = 2000;        // 20261020 ZJH 发完最后一个应答后等对端关多久，过了强关
constexpr std::size_t kMaxClosing = 64;          // 20261020 ZJH 评审 A-I2：正在关的连接最多留多少个（再多的直接 RST）
constexpr ULONGLONG kRejectLogMs = 10000;        // 20261020 ZJH 评审 A-I2：满员拒绝的日志多久汇总一条
constexpr std::size_t kMaxInBytes = 1024 * 1024;  // 20261020 ZJH 一个连接收到还没处理的字节上限（挂起时对端还在灌：断开）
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
    bool               bCloseAfterFlush = false;  // 20261020 ZJH 发完就关（Connection: close / 坏请求）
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
    ULONGLONG                nStartWaitMs = 3000;  // 20261020 ZJH 开始作业的 POST 最多等多久的结论（参数 startWaitSec，取舍 E-e）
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

// 20261031 ZJH Winsock 错误码转文字：只写码，常见的几个补一句说明
std::string wsaText(int nErr) {
    std::string s = "WSA " + std::to_string(nErr);   // 20261020 ZJH 码
    if (nErr == WSAEADDRINUSE) s += "（端口被占用）";       // 20261031 ZJH 端口已被占用
    else if (nErr == WSAEACCES) s += "（被拒：端口要权限、或被防火墙 / 别的程序独占）";  // 20261031 ZJH 权限不够或被独占
    else if (nErr == WSAEADDRNOTAVAIL) s += "（这台电脑没有这个地址）";        // 20261031 ZJH 监听地址不属于本机
    return s;  // 20261031 ZJH 返回带说明的错误文字
}
void logInfo(RestInst* p, const std::string& s) { kit::hostLog(p->pApi, QUARTZ_COMM_LOG_INFO, s); }     // 20261031 ZJH 信息级日志，进实例日志
void logWarn(RestInst* p, const std::string& s) { kit::hostLog(p->pApi, QUARTZ_COMM_LOG_WARN, s); }     // 20261031 ZJH 警告级日志，进实例日志
void logDebug(RestInst* p, const std::string& s) { kit::hostLog(p->pApi, QUARTZ_COMM_LOG_DEBUG, s); }   // 20261020 ZJH 宿主按实例日志级别过滤

// 20261020 ZJH 非阻塞、关 Nagle、开 TCP 保活（同 TCP 文本插件）
void tune(SOCKET s) {
    u_long nOn = 1;   // 20261020 ZJH 非阻塞
    ioctlsocket(s, FIONBIO, &nOn);  // 20261031 ZJH 设成非阻塞
    BOOL bNoDelay = TRUE;   // 20261020 ZJH 应答马上走
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&bNoDelay), static_cast<int>(sizeof(bNoDelay)));  // 20261031 ZJH 关掉 Nagle，小包立即发
    tcp_keepalive kaVals = {};   // 20261020 ZJH 空闲 5 s 起探、每 1 s 一次
    kaVals.onoff = 1;            // 20261031 ZJH 打开保活
    kaVals.keepalivetime = 5000;  // 20261031 ZJH 空闲 5000 毫秒开始探测
    kaVals.keepaliveinterval = 1000;  // 20261031 ZJH 每 1000 毫秒探一次
    DWORD nRet = 0;                   // 20261031 ZJH WSAIoctl 要的输出字节数（这里没有输出）
    WSAIoctl(s, SIO_KEEPALIVE_VALS, &kaVals, static_cast<DWORD>(sizeof(kaVals)), nullptr, 0, &nRet, nullptr, nullptr);  // 20261031 ZJH 把保活参数下发给这个套接字
}

// 20261020 ZJH 立即关（RST）
void closeAbort(SOCKET s) {
    if (s == INVALID_SOCKET) return;  // 20261031 ZJH 无效套接字不用关
    linger lingerAbort = {1, 0};   // 20261020 ZJH l_onoff = 1、l_linger = 0
    setsockopt(s, SOL_SOCKET, SO_LINGER, reinterpret_cast<const char*>(&lingerAbort), static_cast<int>(sizeof(lingerAbort)));  // 20261031 ZJH linger 为 0：关闭时直接发 RST
    closesocket(s);                // 20261031 ZJH 关掉套接字
}

// 20261031 ZJH 对端地址写成「地址:端口」（日志用）
std::string peerText(const sockaddr_in& addr) {
    char sz[INET_ADDRSTRLEN] = {};   // 20261020 ZJH 点分十进制
    inet_ntop(AF_INET, &addr.sin_addr, sz, sizeof(sz));  // 20261031 ZJH 地址转成点分十进制文字
    return std::string(sz) + ':' + std::to_string(ntohs(addr.sin_port));  // 20261031 ZJH 返回「地址:端口」
}

// 20261020 ZJH 发完了的连接转去等对端关（发 FIN；正在关的满了就直接 RST，评审 A-I2）
void beginClose(RestInst* p, SOCKET s) {
    if (p->vecClosing.size() >= kMaxClosing) {  // 20261031 ZJH 正在关的已经攒满
        closeAbort(s);  // 20261031 ZJH 直接 RST
        return;         // 20261031 ZJH 已关，不进正在关的表
    }
    shutdown(s, SD_SEND);  // 20261031 ZJH 发 FIN：对端读完就看到关了
    p->vecClosing.push_back(Closing{s, GetTickCount64() + kCloseGraceMs});  // 20261031 ZJH 进正在关的表，超时强关
}

// ===========================================================================
// 20261020 ZJH 请求
// ===========================================================================
// 20261020 ZJH 往一个连接里排一个应答（原样的字节）
void queueRaw(Conn& c, const std::string& strBytes) {
    if (c.bDead) return;  // 20261031 ZJH 已经要关的连接不再排
    if (c.strOut.empty()) c.nLastSendMs = GetTickCount64();   // 20261020 ZJH 开始有积压：发送停滞从这一刻算
    c.strOut += strBytes;  // 20261031 ZJH 接到积压后面
}
// 20261031 ZJH 排一个完整的 HTTP 应答，不留连接时标成发完就关
void queueReply(RestInst* p, Conn& c, int nStatus, const std::string& strContentType, const std::string& strBody, bool bKeepAlive, bool bHead, const std::string& strExtra = std::string()) {
    queueRaw(c, rh::response(nStatus, strContentType, strBody, p->model.session(), bKeepAlive, bHead, strExtra));  // 20261031 ZJH 拼好应答字节排进积压，每个应答都带会话号
    if (!bKeepAlive) c.bCloseAfterFlush = true;  // 20261031 ZJH 不留连接：发完就关
}

// 20261020 ZJH 处理一个连接里收全了的请求（按序；挂起时停下等、后面的排着；要关的不再处理；积压太多先停；一轮最多 kMaxRequestsPerRound 个）
void processRequests(RestInst* p, Conn& c) {
    for (int k = 0; k < kMaxRequestsPerRound && !p->bStop.load(); ++k) {  // 20261031 ZJH 一轮最多处理这么多个，没要停才接着处理
        // 20261031 ZJH 要关、在挂起、没数据、或积压太多时都先停下
        if (c.bDead || c.bCloseAfterFlush || c.nWaitAction != 0 || c.strIn.empty() || c.strOut.size() > kSoftOutBytes) return;
        rh::Request req;       // 20261020 ZJH 一个请求
        std::size_t nUsed = 0;  // 20261020 ZJH 它占的字节
        int nStatus = 0;       // 20261020 ZJH 坏请求该回的状态码
        std::string strWhy;    // 20261020 ZJH 坏在哪
        bool bContinue = false;   // 20261020 ZJH 头收全了、带 Expect: 100-continue、体还没到
        // 20261031 ZJH 从收到的字节开头取一个请求
        const rh::Parse e = rh::takeRequest(c.strIn, &req, &nUsed, &nStatus, &strWhy, &bContinue);
        if (e == rh::Parse::NeedMore) {            // 20261031 ZJH 还没收全
            if (bContinue && !c.bContinueSent) {   // 20261020 ZJH 评审 A-M5 / B-M11：先回一行，客户端再发体
                queueRaw(c, "HTTP/1.1 100 Continue\r\n\r\n");  // 20261031 ZJH 回一行 100 Continue
                c.bContinueSent = true;                        // 20261031 ZJH 记下回过，同一个请求只回一次
            }
            return;                    // 20261031 ZJH 等更多字节
        }
        if (e == rh::Parse::Error) {   // 20261020 ZJH 字节流对不上了：回错误、发完就关
            logDebug(p, c.strPeer + " 坏请求：" + strWhy);  // 20261031 ZJH 调试日志记坏请求的原因
            // 20261031 ZJH 回错误应答，4xx 记 BadRequest、5xx 记 Generic，不留连接
            queueReply(p, c, nStatus, ra::kJson, ra::apiError(nStatus, nStatus < 500 ? "BadRequest" : "Generic", strWhy).strBody, false, false);
            c.strIn.clear();           // 20261031 ZJH 丢掉剩下的字节，已对不上
            c.nRequestStartMs = 0;     // 20261031 ZJH 不再有半截请求
            return;                    // 20261031 ZJH 不再处理这个连接
        }
        c.strIn.erase(0, nUsed);       // 20261031 ZJH 删掉已取出的请求
        c.nRequestStartMs = c.strIn.empty() ? 0 : GetTickCount64();   // 20261020 ZJH 后面还有：下一个请求从现在算
        c.bContinueSent = false;                      // 20261031 ZJH 下一个请求还没回过 100 Continue
        const bool bHead = req.strMethod == "HEAD";   // 20261020 ZJH HEAD 不写体
        ra::Reply r;   // 20261020 ZJH 应答
        try {          // 20261020 ZJH 评审 A-M9：一个请求出异常只回 500 并关这个连接，不让整个服务停掉
            r = p->model.handle(req, p->host, p->bControl, p->set.bServeWebApp);  // 20261031 ZJH 交给端点模型处理
        } catch (const std::exception& ex) {  // 20261031 ZJH 处理时抛了标准异常
            logWarn(p, std::string("处理请求时出错：") + ex.what());                      // 20261031 ZJH 记警告，带异常原因
            // 20261031 ZJH 回 500 并关这个连接
            queueReply(p, c, 500, ra::kJson, ra::apiError(500, "Generic", "internal error").strBody, false, bHead);
            return;                 // 20261031 ZJH 不再处理这个连接后面的请求
        }
        // 20261031 ZJH 调试日志：方法、目标、状态码或「等结论」
        logDebug(p, req.strMethod + ' ' + rh::printableTarget(req.strTarget) + " → " + (r.nWaitAction ? std::string("等结论") : std::to_string(r.nStatus)));
        if (r.nWaitAction != 0) {   // 20261020 ZJH 开始作业：挂起等结论（取舍 E-e）
            c.nWaitAction = r.nWaitAction;  // 20261031 ZJH 记下等的动作号
            c.nWaitDeadlineMs = GetTickCount64() + p->nStartWaitMs;  // 20261031 ZJH 最多等到的时刻
            c.bWaitKeepAlive = req.bKeepAlive;                       // 20261031 ZJH 记下回完留不留连接
            c.bWaitHead = bHead;            // 20261031 ZJH 记下是不是 HEAD
            return;  // 20261031 ZJH 挂起：后面的请求排着
        }
        queueReply(p, c, r.nStatus, r.strContentType, r.strBody, req.bKeepAlive, bHead, r.strExtraHeaders);  // 20261031 ZJH 普通请求：当场回
    }
}

// 20261020 ZJH 挂起的连接：动作有结论了或到点了就回 {action_id, job_id}；收到了还没处理的（被每轮上限 / 背压 / 挂起压着的）接着处理
void resumeWaiting(RestInst* p) {
    const ULONGLONG nNow = GetTickCount64();  // 20261031 ZJH 此刻
    for (Conn& c : p->vecConns) {             // 20261031 ZJH 逐个连接检查
        if (c.bDead) continue;                // 20261031 ZJH 要关的跳过
        if (c.nWaitAction != 0) {             // 20261031 ZJH 在挂起等动作结论
            if (!p->model.actionSettled(c.nWaitAction) && nNow < c.nWaitDeadlineMs) continue;  // 20261031 ZJH 还没结论也没到点：继续等
            const std::string strBody = p->model.recipeActionReply(c.nWaitAction);   // 20261020 ZJH 等不到时 job_id 是 null
            c.nWaitAction = 0;                // 20261031 ZJH 不再挂起
            queueReply(p, c, 200, ra::kJson, strBody, c.bWaitKeepAlive, c.bWaitHead);          // 20261031 ZJH 回 200，带动作号与作业号
            c.nLastActiveMs = nNow;                    // 20261031 ZJH 回过应答，算一次活动
        }
        if (!c.strIn.empty()) processRequests(p, c);   // 20261020 ZJH 评审 A-M1：不能只靠下一次可读——没有新数据来时排着的请求会卡住
    }
}

// ===========================================================================
// 20261020 ZJH 事件
// ===========================================================================
// 20261020 ZJH 处理一个事件；返回假 = Shutdown
bool handleEvent(RestInst* p, int nType, const char* szJson) {
    if (nType == QUARTZ_COMM_EVENT_SHUTDOWN) return false;  // 20261031 ZJH 收到 Shutdown：退出
    kit::JsonValue objEvent;   // 20261020 ZJH 载荷
    if (!kit::parseJson(szJson, &objEvent) || !objEvent.isObject()) return true;  // 20261031 ZJH 读不出或不是对象：跳过
    // 20261031 ZJH 宿主提示丢过事件：记警告，库里会缺
    if (objEvent["dropped"].toInt(0) > 0) logWarn(p, "事件队列满丢了 " + std::to_string(objEvent["dropped"].toInt(0)) + " 个事件：结果 / 作业 / 错误库里会缺");
    try {   // 20261020 ZJH 评审 A-M9：一个事件出异常记日志、接着处理下一个
        p->model.onEvent(nType, objEvent);  // 20261031 ZJH 交给模型按事件类型写进对应的库
    } catch (const std::exception& ex) {    // 20261031 ZJH 处理时抛了标准异常
        logWarn(p, std::string("处理事件时出错：") + ex.what());  // 20261031 ZJH 记警告，带异常原因
    }
    return true;  // 20261031 ZJH 继续运行
}

// ===========================================================================
// 20261020 ZJH 网络
// ===========================================================================
// 20261020 ZJH 开监听（start 里调：端口占着当场起不来、原因上页面）
bool openListen(RestInst* p, std::string* pErr) {
    SOCKET hNew = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);  // 20261031 ZJH 建 TCP 套接字
    if (hNew == INVALID_SOCKET) { *pErr = "建不了套接字：" + wsaText(WSAGetLastError()); return false; }  // 20261031 ZJH 建不了：报原因，起不来
    BOOL bExclusive = TRUE;   // 20261020 ZJH 不许别的程序抢同一个端口
    // 20261031 ZJH 独占端口，防别的程序抢绑
    setsockopt(hNew, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&bExclusive), static_cast<int>(sizeof(bExclusive)));
    sockaddr_in addr = {};    // 20261031 ZJH 监听地址结构
    addr.sin_family = AF_INET;  // 20261031 ZJH IPv4
    addr.sin_port = htons(static_cast<u_short>(p->set.nPort));  // 20261031 ZJH 端口转网络字节序
    if (inet_pton(AF_INET, p->set.strBind.c_str(), &addr.sin_addr) != 1) {  // 20261031 ZJH 监听地址文字转二进制，转不了就起不来
        closesocket(hNew);      // 20261031 ZJH 关掉刚建的套接字
        *pErr = "监听地址不对：" + p->set.strBind;                     // 20261031 ZJH 原因
        return false;           // 20261031 ZJH 起不来
    }
    // 20261031 ZJH 绑定端口并开始监听，任一失败都起不来
    if (bind(hNew, reinterpret_cast<const sockaddr*>(&addr), static_cast<int>(sizeof(addr))) != 0 || listen(hNew, SOMAXCONN) != 0) {
        const int nErr = WSAGetLastError();  // 20261031 ZJH 取错误码
        closesocket(hNew);                   // 20261031 ZJH 关掉刚建的套接字
        *pErr = "端口 " + p->set.strBind + ':' + std::to_string(p->set.nPort) + " 打不开：" + wsaText(nErr);  // 20261031 ZJH 原因带地址、端口与错误码
        return false;                        // 20261031 ZJH 起不来
    }
    u_long nOn = 1;  // 20261031 ZJH 非阻塞开关
    ioctlsocket(hNew, FIONBIO, &nOn);        // 20261031 ZJH 监听套接字设成非阻塞
    p->hListen = hNew;                       // 20261031 ZJH 记下监听套接字
    return true;     // 20261031 ZJH 监听开好了
}

// 20261020 ZJH 满员时腾一个名额：踢掉最久没动的空闲连接（没有半截请求、没有积压、没挂起）；踢不出来返回假（评审 A-I2）
// 20261029 ZJH 审核 P3c（P2c 报）：原来没有最短空闲门槛——满员时新来的一个连接就把最久没动的那个顶掉，哪怕它半秒前刚问过。
// 20261029 ZJH 照 TCP 文本（审核 A4-6）：还得至少 kEvictIdleMs 没有收发才算可踢；一个都不够格就返回假，由调用方按满员回 503（新来的可以重试）
bool evictIdle(RestInst* p) {
    const ULONGLONG nNow = GetTickCount64();   // 20261029 ZJH 此刻（判空闲了多久）
    Conn* pOldest = nullptr;   // 20261020 ZJH 最久没动的空闲连接
    // 20261029 ZJH 挑一个：够空闲、且比已挑中的更久没动
    for (Conn& c : p->vecConns) {
        // 20261031 ZJH 够空闲：没要关、没挂起、没半截请求、没积压，且够久没收发
        const bool bIdle = !c.bDead && !c.bCloseAfterFlush && c.nWaitAction == 0 && c.strIn.empty() && c.strOut.empty()
                           && nNow > c.nLastActiveMs && nNow - c.nLastActiveMs >= kEvictIdleMs;   // 20261029 ZJH 审核 P3c：够久没收发（先判大小再相减：不下溢）
        if (bIdle && (!pOldest || c.nLastActiveMs < pOldest->nLastActiveMs)) pOldest = &c;        // 20261031 ZJH 比已挑中的更久没动就换成它
    }
    if (!pOldest) return false;        // 20261031 ZJH 一个可踢的都没有
    logDebug(p, "连接满了：踢掉最久没动的空闲连接 " + pOldest->strPeer);  // 20261031 ZJH 调试日志记踢了谁
    beginClose(p, pOldest->hSock);     // 20261031 ZJH 发 FIN、交给正在关的表
    pOldest->hSock = INVALID_SOCKET;   // 20261020 ZJH 已交给正在关的表：这一轮末尾只摘掉、不再关
    pOldest->bDead = true;             // 20261031 ZJH 标成要关
    return true;                       // 20261031 ZJH 腾出一个名额
}

// 20261020 ZJH 收新连接（满了先踢空闲的，踢不出来回 503、发完等对端关；拒绝的日志限频）
void acceptAll(RestInst* p) {
    for (int k = 0; k < kMaxAcceptsPerRound; ++k) {  // 20261031 ZJH 一轮最多收这么多个，防一直有新连接卡住线程
        sockaddr_in addr = {};                       // 20261031 ZJH 对端地址
        int nLen = static_cast<int>(sizeof(addr));   // 20261031 ZJH 地址结构长度
        SOCKET hNew = accept(p->hListen, reinterpret_cast<sockaddr*>(&addr), &nLen);  // 20261031 ZJH 收一个新连接（非阻塞）
        if (hNew == INVALID_SOCKET) {             // 20261031 ZJH 没收到
            const int nErr = WSAGetLastError();   // 20261020 ZJH 没有了（WSAEWOULDBLOCK）或出错
            if (nErr != WSAEWOULDBLOCK) {          // 20261020 ZJH 评审 A-M10：资源耗尽（WSAEMFILE / WSAENOBUFS）：歇一会儿，不让监听口把 select 变成空转
                p->nAcceptPauseUntil = GetTickCount64() + kAcceptPauseMs;  // 20261031 ZJH 歇到这个时刻再收
                logDebug(p, "收不了新连接：" + wsaText(nErr));                    // 20261031 ZJH 调试日志记原因
            }
            return;      // 20261031 ZJH 这一轮不再收
        }
        tune(hNew);      // 20261031 ZJH 非阻塞、关 Nagle、开保活
        int nLive = 0;   // 20261020 ZJH 活着的连接数
        for (const Conn& c : p->vecConns) nLive += c.bDead ? 0 : 1;              // 20261031 ZJH 数活着的连接
        if (nLive >= kMaxConns && !evictIdle(p)) {  // 20261031 ZJH 满了且踢不出空闲的：回 503
            // 20261031 ZJH 拼一个 503 应答，不留连接
            const std::string strReply = rh::response(503, ra::kJson, ra::apiError(503, "Generic", "too many connections").strBody, p->model.session(), false);
            send(hNew, strReply.data(), static_cast<int>(strReply.size()), 0);   // 20261020 ZJH 尽力发（新连接的发送缓冲是空的）
            beginClose(p, hNew);                    // 20261031 ZJH 发 FIN 等对端关
            ++p->nRejected;  // 20261031 ZJH 记一笔，flushAndReap 里汇总报
            continue;
        }
        Conn c;   // 20261020 ZJH 新连接
        c.hSock = hNew;  // 20261031 ZJH 新连接的套接字
        c.strPeer = peerText(addr);  // 20261031 ZJH 记下对端地址
        c.nLastActiveMs = GetTickCount64();  // 20261031 ZJH 连上算一次活动
        logDebug(p, "连上：" + c.strPeer);      // 20261031 ZJH 调试日志记连上了
        p->vecConns.push_back(std::move(c));  // 20261031 ZJH 收进连接表
    }
}

// 20261020 ZJH 读一个连接，收全了的请求逐个处理
void readConn(RestInst* p, Conn& c) {
    char szBuf[8192];   // 20261020 ZJH 一次最多读 8 KiB
    for (int k = 0; k < kMaxReadsPerRound; ++k) {  // 20261031 ZJH 一轮最多读这么多次
        const int nGot = recv(c.hSock, szBuf, static_cast<int>(sizeof(szBuf)), 0);  // 20261031 ZJH 读一段
        if (nGot > 0) {  // 20261031 ZJH 读到了数据
            c.nLastActiveMs = GetTickCount64();    // 20261031 ZJH 记下活动时刻
            if (c.bCloseAfterFlush) continue;   // 20261020 ZJH 要关了：后面来的不处理（读掉免得 RST）
            if (c.strIn.empty()) c.nRequestStartMs = c.nLastActiveMs;   // 20261020 ZJH 一个新请求的第一个字节
            c.strIn.append(szBuf, static_cast<std::size_t>(nGot));      // 20261031 ZJH 接到未处理字节后面
            if (c.strIn.size() > kMaxInBytes) {   // 20261020 ZJH 挂起 / 背压时对端还在灌
                logWarn(p, "收到太多没处理的请求（超过 1 MiB）：断开 " + c.strPeer);     // 20261031 ZJH 记警告并断开
                c.bDead = true;                   // 20261031 ZJH 标成要关
                return;  // 20261031 ZJH 不再读
            }
            processRequests(p, c);                // 20261031 ZJH 处理收全了的请求
            if (c.bDead) return;                  // 20261031 ZJH 处理中连接被标成要关：不再读
            continue;
        }
        if (nGot == 0) {   // 20261020 ZJH 对端关了发送方向：收到的处理完、发完就关
            c.bPeerClosed = true;  // 20261031 ZJH 标成对端已关，不再读
            return;                // 20261031 ZJH 结束读
        }
        // 20261031 ZJH 不是没数据而是出错：调试日志记原因并标成要关
        if (WSAGetLastError() != WSAEWOULDBLOCK) { logDebug(p, "断开：" + c.strPeer + "（" + wsaText(WSAGetLastError()) + "）"); c.bDead = true; }
        return;                    // 20261031 ZJH 没数据了，结束读
    }
}

// 20261020 ZJH 发一个连接的积压
void writeConn(RestInst* p, Conn& c) {
    while (!c.strOut.empty()) {  // 20261031 ZJH 有积压就一直发
        // 20261031 ZJH 一次最多发 64 KiB
        const int nSent = send(c.hSock, c.strOut.data(), static_cast<int>(std::min<std::size_t>(c.strOut.size(), 64 * 1024)), 0);
        if (nSent > 0) {         // 20261031 ZJH 发出去了一些
            c.strOut.erase(0, static_cast<std::size_t>(nSent));  // 20261031 ZJH 从积压里删掉已发的
            c.nLastActiveMs = GetTickCount64();                  // 20261031 ZJH 记下活动时刻
            c.nLastSendMs = c.nLastActiveMs;   // 20261020 ZJH 发出去了：发送停滞重新算
            continue;
        }
        // 20261031 ZJH 不是缓冲满而是出错：调试日志记原因并标成要关
        if (WSAGetLastError() != WSAEWOULDBLOCK) { logDebug(p, "断开：" + c.strPeer + "（" + wsaText(WSAGetLastError()) + "）"); c.bDead = true; }
        return;   // 20261020 ZJH 发送缓冲满了：下一轮再发
    }
}

// 20261020 ZJH 一轮网络：select、收连接、读、写
void pollNetwork(RestInst* p) {
    fd_set fdRead, fdWrite;   // 20261020 ZJH 可读 / 可写
    FD_ZERO(&fdRead);         // 20261031 ZJH 清空可读集合
    FD_ZERO(&fdWrite);        // 20261031 ZJH 清空可写集合
    const bool bListen = p->hListen != INVALID_SOCKET && GetTickCount64() >= p->nAcceptPauseUntil;   // 20261020 ZJH 这一轮收不收新连接
    if (bListen) FD_SET(p->hListen, &fdRead);  // 20261031 ZJH 收就把监听放进可读集合
    int nSockets = bListen ? 1 : 0;   // 20261020 ZJH 放进去了几个
    for (const Conn& c : p->vecConns) {                 // 20261031 ZJH 每个连接按需放进集合
        if (c.bDead) continue;        // 20261031 ZJH 要关的不放
        if (!c.bPeerClosed) FD_SET(c.hSock, &fdRead);   // 20261020 ZJH 对端关了的不再读
        if (!c.strOut.empty()) FD_SET(c.hSock, &fdWrite);  // 20261031 ZJH 有积压才等可写
        if (!c.bPeerClosed || !c.strOut.empty()) ++nSockets;  // 20261031 ZJH 读或写有一样要等就算放进去了
    }
    if (nSockets == 0) { Sleep(kSelectMs); return; }   // 20261020 ZJH Winsock 的 select 不许集合全空：自己睡
    timeval tvWait = {0, kSelectMs * 1000};   // 20261020 ZJH 最多等 10 ms（事件队列也要按时取）
    const int nReady = select(0, &fdRead, &fdWrite, nullptr, &tvWait);  // 20261031 ZJH 等任一套接字就绪
    if (nReady < 0) { Sleep(kSelectMs); return; }   // 20261020 ZJH 出错：睡一轮，不空转
    if (nReady == 0) return;                        // 20261031 ZJH 超时：这一轮没事
    if (bListen && FD_ISSET(p->hListen, &fdRead)) acceptAll(p);         // 20261031 ZJH 监听可读：收新连接
    for (Conn& c : p->vecConns) {                   // 20261031 ZJH 逐个连接处理读写
        if (p->bStop.load()) return;                // 20261031 ZJH 要停了：不再处理
        if (!c.bDead && !c.bPeerClosed && FD_ISSET(c.hSock, &fdRead)) readConn(p, c);  // 20261031 ZJH 可读就读
        if (!c.bDead && FD_ISSET(c.hSock, &fdWrite)) writeConn(p, c);                  // 20261031 ZJH 可写就发
    }
}

// 20261020 ZJH 正在关的：对端关了或超时就关掉（读掉对端还在发的；评审 A-I3：一轮最多读 kMaxClosingReads 次，对端一直灌也出得来）
void reapClosing(RestInst* p) {
    const ULONGLONG nNow = GetTickCount64();  // 20261031 ZJH 此刻
    for (std::size_t i = p->vecClosing.size(); i > 0; --i) {  // 20261031 ZJH 倒着走，方便边走边删
        Closing& x = p->vecClosing[i - 1];                    // 20261031 ZJH 这一个正在关的连接
        char szBuf[4096];   // 20261020 ZJH 对端发来的一律丢掉
        int nGot = 0;       // 20261031 ZJH 最后一次 recv 的返回值
        for (int k = 0; k < kMaxClosingReads; ++k) {          // 20261031 ZJH 一轮最多读这么多次
            nGot = recv(x.hSock, szBuf, static_cast<int>(sizeof(szBuf)), 0);                     // 20261031 ZJH 读掉对端发来的
            if (nGot <= 0) break;  // 20261031 ZJH 没数据或出错就停
        }
        const bool bPeerGone = nGot == 0 || (nGot < 0 && WSAGetLastError() != WSAEWOULDBLOCK);   // 20261020 ZJH 对端关了 / 断了
        if (!bPeerGone && nNow < x.nDeadlineMs) continue;  // 20261031 ZJH 对端还没关且没超时：下一轮再看
        if (bPeerGone) closesocket(x.hSock);   // 20261020 ZJH 对端先关：被动关闭
        else closeAbort(x.hSock);              // 20261020 ZJH 对端不关（或一直灌）：超时强关
        p->vecClosing.erase(p->vecClosing.begin() + static_cast<std::ptrdiff_t>(i - 1));  // 20261031 ZJH 从正在关的表里删掉
    }
}

// 20261020 ZJH 把新积压试着发一次；按时限处理（请求收不全 → 408、发不出去 → 断、空闲 → 关）；关掉死的（RST）、发完要关的（转去等对端关）
void flushAndReap(RestInst* p) {
    for (Conn& c : p->vecConns) {  // 20261031 ZJH 先把新积压试着发一次
        if (!c.bDead && !c.strOut.empty()) writeConn(p, c);  // 20261031 ZJH 有积压才发
    }
    // 20261020 ZJH 取时刻放在写之后：写会更新 nLastActiveMs / nLastSendMs，先取再写会让「现在 − 上次」无符号下溢（端到端连跑实发）
    const ULONGLONG nNow = GetTickCount64();
    for (Conn& c : p->vecConns) {  // 20261031 ZJH 逐个连接查时限
        if (c.bDead) continue;     // 20261031 ZJH 要关的跳过
        // 20261020 ZJH 评审 A-I2：一个请求从第一个字节起 10 s 还没收全（慢速攻击 / 断了的客户端）：408 并关
        if (c.nWaitAction == 0 && !c.bCloseAfterFlush && !c.strIn.empty() && c.nRequestStartMs != 0 && nNow > c.nRequestStartMs && nNow - c.nRequestStartMs > kRequestTimeoutMs) {
            logDebug(p, "请求收不全：关 " + c.strPeer);  // 20261031 ZJH 调试日志记一笔
            // 20261031 ZJH 回 408，不留连接
            queueReply(p, c, 408, ra::kJson, ra::apiError(408, "BadRequest", "request not completed in time").strBody, false, false);
            c.strIn.clear();                      // 20261031 ZJH 丢掉收了半截的
            c.nRequestStartMs = 0;                // 20261031 ZJH 不再有半截请求
        }
        // 20261020 ZJH 评审 A-I2：有积压却 30 s 发不出一个字节（对端只收不读）：断开（积压多少不再判死，评审 A-I4）
        if (!c.strOut.empty() && nNow > c.nLastSendMs && nNow - c.nLastSendMs > kSendStallMs) {
            logDebug(p, "对端不收数据：断开 " + c.strPeer);  // 20261031 ZJH 调试日志记一笔
            c.bDead = true;  // 20261031 ZJH 标成要关
        }
    }
    for (std::size_t i = p->vecConns.size(); i > 0; --i) {  // 20261031 ZJH 倒着走，方便边走边删
        Conn& c = p->vecConns[i - 1];                       // 20261031 ZJH 这一个连接
        const bool bIdle = c.nWaitAction == 0 && c.strOut.empty() && c.strIn.empty() && nNow > c.nLastActiveMs && nNow - c.nLastActiveMs > p->nIdleMs;   // 20261020 ZJH 空闲超时（挂起的、收了半截的不算）
        const bool bDone = c.strOut.empty() && c.nWaitAction == 0 && (c.bCloseAfterFlush || c.bPeerClosed);   // 20261020 ZJH 该说的说完了
        if (!c.bDead && !bIdle && !bDone) continue;         // 20261031 ZJH 既不要关、不空闲、也没说完的留着
        if (c.bDead) {             // 20261031 ZJH 要关的：直接 RST
            closeAbort(c.hSock);   // 20261020 ZJH 被踢的已经交给正在关的表（套接字置空）：这里什么都不做
        } else {                      // 20261031 ZJH 空闲或说完的：优雅关
            beginClose(p, c.hSock);   // 20261020 ZJH 发 FIN，等对端关（读掉它还在发的，不 RST 掉应答）
            if (bIdle) logDebug(p, "空闲太久：关 " + c.strPeer);  // 20261031 ZJH 空闲关的记一笔
        }
        p->vecConns.erase(p->vecConns.begin() + static_cast<std::ptrdiff_t>(i - 1));  // 20261031 ZJH 从连接表里删掉
    }
    reapClosing(p);  // 20261031 ZJH 处理正在关的连接
    // 20261020 ZJH 评审 A-I2：满员拒绝的日志 10 s 汇总一条（原来每拒一个记一条，洪水时每秒上千行）
    if (p->nRejected > 0 && (p->nRejectLogMs == 0 || nNow - p->nRejectLogMs >= kRejectLogMs)) {
        // 20261031 ZJH 汇总报一条：上限几个、拒了几个
        logWarn(p, "连接满了（" + std::to_string(kMaxConns) + " 个）：拒了 " + std::to_string(p->nRejected) + " 个新连接");
        p->nRejected = 0;  // 20261031 ZJH 报过的清零
        p->nRejectLogMs = nNow;  // 20261031 ZJH 记下这次报的时刻
    }
}

// 20261020 ZJH 关全部套接字（停实例：一律 RST，端口马上能再绑）
void closeAll(RestInst* p) {
    for (Conn& c : p->vecConns) closeAbort(c.hSock);  // 20261031 ZJH 全部连接 RST
    p->vecConns.clear();  // 20261031 ZJH 清空连接表
    for (Closing& x : p->vecClosing) closeAbort(x.hSock);  // 20261031 ZJH 正在关的也 RST
    p->vecClosing.clear();  // 20261031 ZJH 清空正在关的表
    if (p->hListen != INVALID_SOCKET) closesocket(p->hListen);  // 20261031 ZJH 关掉监听
    p->hListen = INVALID_SOCKET;  // 20261031 ZJH 不再有监听
}

// 20261020 ZJH 插件线程：网络 → 事件 → 挂起的到点回、排着的接着处理 → 发与关，直到 Shutdown 或要停
void runLoop(RestInst* p) {
    // 20261031 ZJH 起来时报一次服务地址
    logInfo(p, "HTTP 服务在 http://" + p->set.strBind + ':' + std::to_string(p->set.nPort) + "/（API 在 /api/v1）");
    bool bRun = true;   // 20261020 ZJH 没收到 Shutdown
    while (bRun && !p->bStop.load()) {  // 20261031 ZJH 没收到 Shutdown 且没要停就一直转
        pollNetwork(p);                 // 20261031 ZJH 一轮网络：select、收连接、读写
        for (;;) {   // 20261020 ZJH 把事件队列取空（超时 0）
            int nType = QUARTZ_COMM_EVENT_NONE;  // 20261031 ZJH 事件类型
            const char* szJson = p->pApi->waitEvent(p->pApi->pCtx, 0, &nType);  // 20261031 ZJH 取一个事件，超时 0 不等
            if (!szJson) break;                  // 20261031 ZJH 队列空了
            if (!handleEvent(p, nType, szJson)) { bRun = false; break; }        // 20261031 ZJH 收到 Shutdown：退出外层循环
        }
        resumeWaiting(p);                        // 20261031 ZJH 挂起的到点回、排着的接着处理
        flushAndReap(p);  // 20261031 ZJH 发积压并关掉该关的连接
    }
    closeAll(p);          // 20261031 ZJH 退出前关掉全部套接字
}

// 20261031 ZJH 线程入口：异常不许跑出线程（跑出去整个程序退出）
void runGuarded(RestInst* p) {
    try {  // 20261031 ZJH 线程函数里的一切异常都在这里接住
        runLoop(p);  // 20261031 ZJH 正常的主循环
    } catch (const std::exception& e) {  // 20261031 ZJH 标准异常：记原因并关套接字
        kit::hostLog(p->pApi, QUARTZ_COMM_LOG_ERROR, std::string("插件线程异常退出：") + e.what());  // 20261031 ZJH 记错误日志，带异常原因
        closeAll(p);  // 20261031 ZJH 关掉全部套接字
    } catch (...) {   // 20261031 ZJH 其它异常
        kit::hostLog(p->pApi, QUARTZ_COMM_LOG_ERROR, "插件线程异常退出");  // 20261031 ZJH 记错误日志
        closeAll(p);  // 20261031 ZJH 关掉全部套接字
    }
}

// ===========================================================================
// 20261020 ZJH 函数表（入口一律接住异常）
// ===========================================================================
const char* pluginName() { return kName; }
const char* pluginVersion() { return kVersion; }  // 20261031 ZJH 函数表入口：返回插件版本
// 20261031 ZJH 一句话说明（通讯页显示）
const char* pluginDescription() { return "REST：内嵌 HTTP 服务，照 MERLIC REST 插件的端点查状态 / 配方 / 作业 / 结果 / 事件 / 错误、发动作；带一个内置网页"; }
unsigned int pluginCapabilities() { return QUARTZ_COMM_ACCESS_MONITOR | QUARTZ_COMM_ACCESS_CONTROL; }  // 20261031 ZJH 能监视也能控制
const char* pluginParamSpecs() { return ra::paramSpecsJson(); }  // 20261031 ZJH 参数声明

// 20261031 ZJH 函数表的 validate：包一层接住异常
int pluginValidate(const char* szConfig, char* pOut, int nOutBytes) {
    try {  // 20261031 ZJH C 边界上不许漏异常
        kit::InstanceConfig cfg;   // 20261020 ZJH 配置
        std::string strErr;        // 20261020 ZJH 读不出的原因
        if (!kit::parseInstanceConfig(szConfig, &cfg, &strErr)) {  // 20261031 ZJH 宿主给的配置读不出（不该有）
            // 20261031 ZJH 拼一条错误消息，带读不出的原因
            const std::string s = R"({"messages":[{"level":"error","text":)" + kit::jsonQuote("配置读不出：" + strErr) + "}]}";
            return quartzCommPutStr(pOut, nOutBytes, s.c_str());   // 20261031 ZJH 按宿主给的缓冲写出，返回需要的字节数
        }
        return quartzCommPutStr(pOut, nOutBytes, ra::validateJson(cfg).c_str());  // 20261031 ZJH 纯逻辑校验
    } catch (...) {  // 20261031 ZJH 兜底
        // 20261031 ZJH 回一条「插件内部出错」的错误消息
        return quartzCommPutStr(pOut, nOutBytes, R"({"messages":[{"level":"error","text":"校验时插件内部出错"}]})");
    }
}

void* pluginCreate() { return new (std::nothrow) RestInst(); }  // 20261031 ZJH 函数表的 create：分配失败返回空
void pluginDestroy(void* h) { delete static_cast<RestInst*>(h); }  // 20261031 ZJH 函数表的 destroy：删掉实例

// 20261031 ZJH 起的实际工作（外面一层接异常）：读配置、建模型、开监听、起线程
int startImpl(RestInst* p, const char* szConfig, const QuartzCommHostApi* pApi, char* pErr, int nErrBytes) {
    if (p->thr.joinable()) p->thr.join();   // 20261020 ZJH 评审 A-M12c：线程自己退了（Shutdown / 异常）、宿主没调 stop 又起：先收掉，免得给 joinable 的 std::thread 赋值直接 terminate
    std::string strErr;   // 20261020 ZJH 起不来的原因
    if (!kit::parseInstanceConfig(szConfig, &p->cfg, &strErr)) {  // 20261031 ZJH 解析宿主给的配置
        quartzCommCopyStr(pErr, nErrBytes, ("配置读不出：" + strErr).c_str());  // 20261031 ZJH 读不出：原因写进错误缓冲
        return 1;         // 20261031 ZJH 起不来
    }
    p->set = ra::settingsOf(p->cfg);  // 20261031 ZJH 从配置取出设置
    p->nIdleMs = static_cast<ULONGLONG>(std::max(0.1, p->set.dIdleTimeoutSec) * 1000.0);  // 20261031 ZJH 空闲超时换成毫秒，至少 0.1 秒
    p->nStartWaitMs = static_cast<ULONGLONG>(std::max(0.0, p->set.dStartWaitSec) * 1000.0);  // 20261031 ZJH 开始作业的等待时限换成毫秒，不小于 0
    p->bControl = (pApi->nAccess & QUARTZ_COMM_ACCESS_CONTROL) != 0;                      // 20261031 ZJH 访问等级里有控制位才允许发动作
    p->pApi = pApi;  // 20261031 ZJH 记下宿主表，线程里要用
    p->bStop = false;  // 20261031 ZJH 清掉上次的停止标志
    p->nAcceptPauseUntil = 0;                     // 20261031 ZJH 收连接不歇
    p->nRejected = 0;  // 20261031 ZJH 拒绝计数清零
    p->nRejectLogMs = 0;  // 20261031 ZJH 拒绝日志从头算
    p->model.reset(p->set, rs::newSessionId());   // 20261020 ZJH 新会话：库清空、号从 1 起
    p->model.seed(kit::hostStatus(pApi));         // 20261020 ZJH 评审 A-M2 / B-M10：按宿主快照对齐状态与在跑的作业
    // 20261020 ZJH 宿主的三个口子（插件线程里调；宿主表在 start 到 stop 之间有效）
    p->host.fnStatus = [p] { return kit::hostStatus(p->pApi); };  // 20261031 ZJH 取宿主状态快照
    p->host.fnRecipes = [p] { return kit::hostRecipes(p->pApi); };  // 20261031 ZJH 取宿主配方表
    // 20261031 ZJH 把动作交给宿主排队，被拒时带回原因
    p->host.fnQueue = [p](const std::string& strJson, std::string* pHostErr) {
        unsigned int nActionId = 0;   // 20261020 ZJH 宿主的动作号（本插件按 userId 对，不用它）
        char szErr[512] = {};         // 20261031 ZJH 被拒的原因
        // 20261031 ZJH 交给宿主排队，返回非 0 表示当场被拒
        const int nRc = p->pApi->queueAction(p->pApi->pCtx, strJson.c_str(), &nActionId, szErr, static_cast<int>(sizeof(szErr)));
        if (nRc != 0) *pHostErr = szErr;  // 20261031 ZJH 被拒就交出原因
        return nRc;                       // 20261031 ZJH 返回宿主的结论
    };
    WSADATA wsaData = {};   // 20261020 ZJH Winsock 2.2
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {  // 20261031 ZJH 初始化 Winsock 2.2
        quartzCommCopyStr(pErr, nErrBytes, "Winsock 起不来");  // 20261031 ZJH 原因写进错误缓冲
        p->pApi = nullptr;  // 20261031 ZJH 起不来：不留宿主表
        return 2;           // 20261031 ZJH 起不来
    }
    p->bWsa = true;                  // 20261031 ZJH 记下要配对 WSACleanup
    if (!openListen(p, &strErr)) {   // 20261020 ZJH 端口占着当场起不来（原因上页面）
        quartzCommCopyStr(pErr, nErrBytes, strErr.c_str());  // 20261031 ZJH 原因写进错误缓冲
        WSACleanup();                // 20261031 ZJH 与 WSAStartup 配对
        p->bWsa = false;             // 20261031 ZJH 已清理
        p->pApi = nullptr;           // 20261031 ZJH 起不来：不留宿主表
        return 3;                    // 20261031 ZJH 起不来
    }
    p->thr = std::thread(runGuarded, p);   // 20261020 ZJH 起不了会抛 std::system_error（外面一层接）
    return 0;                        // 20261031 ZJH 起来了
}

// 20261031 ZJH 函数表的 start：接住异常（C 边界上不许漏）
int pluginStart(void* h, const char* szConfig, const QuartzCommHostApi* pApi, char* pErr, int nErrBytes) {
    auto* p = static_cast<RestInst*>(h);   // 20261020 ZJH 这个实例
    try {  // 20261031 ZJH C 边界上不许漏异常
        return startImpl(p, szConfig, pApi, pErr, nErrBytes);  // 20261031 ZJH 正常路径：0 起来了，非 0 起不来
    } catch (const std::exception& e) {                        // 20261031 ZJH 标准异常：原因写进错误缓冲
        quartzCommCopyStr(pErr, nErrBytes, (std::string("起不来：") + e.what()).c_str());  // 20261031 ZJH 返回给宿主的错误文字带异常原因
    } catch (...) {  // 20261031 ZJH 其它异常
        quartzCommCopyStr(pErr, nErrBytes, "起不来：插件内部出错");  // 20261031 ZJH 返回给宿主一句通用的错误
    }
    closeAll(p);  // 20261031 ZJH 抛了：收拾掉已经开的套接字
    if (p->bWsa) WSACleanup();  // 20261031 ZJH 初始化过就配对清理
    p->bWsa = false;            // 20261031 ZJH 已清理
    p->pApi = nullptr;          // 20261031 ZJH 起不来：不留宿主表
    return 4;                   // 20261031 ZJH 起不来
}

// 20261031 ZJH 函数表的 stop：叫停、等线程退出、收尾
void pluginStop(void* h) {
    auto* p = static_cast<RestInst*>(h);    // 20261031 ZJH 这个实例
    p->bStop = true;                        // 20261031 ZJH 通知线程退出
    if (p->thr.joinable()) p->thr.join();   // 20261020 ZJH 最多等一轮（≈ 10 ms；处理请求 / 读都有每轮上限）
    closeAll(p);                             // 20261020 ZJH 线程已经关过；兜底
    if (p->bWsa) WSACleanup();               // 20261031 ZJH 初始化过就配对清理
    p->bWsa = false;     // 20261031 ZJH 已清理
    p->pApi = nullptr;   // 20261020 ZJH stop 返回之后不许再碰宿主表
}

// 20261031 ZJH 导出给宿主的函数表：头一个字段是表大小，宿主据此判断有哪些字段
const QuartzCommVTable g_vt = {
    // 20261031 ZJH 表大小打头，后面依次是各入口函数
    sizeof(QuartzCommVTable), pluginName, pluginVersion, pluginDescription, pluginCapabilities, pluginParamSpecs, pluginValidate,
    pluginCreate, pluginDestroy, pluginStart, pluginStop,
};

}   // namespace

extern "C" {  // 20261031 ZJH 下面两个是 C 链接的导出符号，宿主按名字找

QUARTZ_COMM_EXPORT unsigned int quartzCommAbiVersion(void) { return QUARTZ_COMM_ABI_VERSION; }  // 20261031 ZJH 返回插件编译时的 ABI 版本，宿主据此判断能不能加载
QUARTZ_COMM_EXPORT const QuartzCommVTable* quartzCommVTable(void) { return &g_vt; }             // 20261031 ZJH 返回本插件的函数表

}   // extern "C"
