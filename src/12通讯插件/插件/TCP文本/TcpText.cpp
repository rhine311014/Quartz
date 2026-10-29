// 20261020 ZJH Q15c-P2（设计 docs/superpowers/specs/2026-10-20-quartz-q15c-tcp-text-design.md R4，取舍 C-a、C-c…C-j、C-m…C-q）：出厂通讯插件「TCP 文本」。
// 行协议：对端发命令（START / STOP / PREPARE <号> / STATUS …）→ 插件回 OK / ERR；结果、状态、错误按模板推给全部连接。协议给对接方的说明见 docs/通讯插件-TCP文本.md。
// 服务端（监听、最多 maxClients 个连接）/ 客户端（去连对端、断了按间隔重连）两种。不链 Qt：Winsock 非阻塞套接字 + select（取舍 C-a），
// 一个插件线程轮流：select 等 10 ms 处理网络 → 把事件队列取空（waitEvent 超时 0）（取舍 C-i）。纯逻辑（解析、应答、模板、校验）在 TcpTextProtocol.h。
// 20261020 ZJH Q15c 评审修正：连接开 TCP 保活（对端断电 / 拔线约 15 s 发现）、对端半关时发完应答再关、读与收连接每轮有上限、动作等应答有超时、
// 客户端连接有超时且失败只报一次、满员拒绝先发完那一行再关（超时强关）、函数表入口接住异常（取舍 C-p…C-r）
#include "TcpTextProtocol.h"

#include <winsock2.h>   // 20261020 ZJH 先于 windows.h（全局定义了 WIN32_LEAN_AND_MEAN）
#include <ws2tcpip.h>   // 20261020 ZJH inet_pton / inet_ntop
#include <mstcpip.h>    // 20261020 ZJH SIO_KEEPALIVE_VALS（保活的空闲时间与间隔）
#include <windows.h>    // 20261020 ZJH GetTickCount64

#include <algorithm>   // 20261020 ZJH std::min
#include <atomic>
#include <cstdio>
#include <exception>
#include <map>
#include <new>
#include <string>
#include <thread>
#include <vector>

namespace {   // 20261020 ZJH 本文件私有（只导出 CommAbi.h 的两个符号）

namespace kit = quartz::commkit;
namespace tt = quartz::tcptext;

constexpr const char* kName = "tcptext";   // 20261020 ZJH 插件名
constexpr const char* kVersion = "1.0.0";  // 20261020 ZJH 插件版本
constexpr int kSelectMs = 10;              // 20261020 ZJH 一次 select 最多等多久（取舍 C-i）
constexpr ULONGLONG kRejectGraceMs = 500;  // 20261020 ZJH 满员拒绝：发完那一行后最多等对端关多久，过了强关（评审 A-M1）
constexpr std::size_t kMaxClosing = 64;    // 20261029 ZJH 全仓审核 A4-6：正在关的连接最多留多少个，再多的直接 RST（照 REST 评审 A-I2；连接洪泛时不无限攒）
constexpr ULONGLONG kRejectLogMs = 10000;  // 20261029 ZJH 全仓审核 A4-6：满员拒绝的日志多久汇总一条（照 REST；原来每拒一个记一条，洪泛时每秒上千行）
constexpr ULONGLONG kEvictIdleMs = 5000;   // 20261029 ZJH 全仓审核 A4-6：满员时可踢的空闲连接至少这么久没说话（TCP 文本是长连接：正在对话的不能被一个新来的顶掉）

// 20261020 ZJH 一个连接
struct Conn {
    SOCKET      hSock = INVALID_SOCKET;   // 20261020 ZJH 套接字（非阻塞）
    unsigned    nSerial = 0;              // 20261020 ZJH 连接序号（应答路由用；每次起实例从 1 起）
    std::string strPeer;                  // 20261020 ZJH 对端「地址:端口」（日志用）
    std::string strIn;                    // 20261020 ZJH 收到还没成行的字节
    std::string strOut;                   // 20261020 ZJH 等着发出去的字节
    bool        bDiscard = false;         // 20261020 ZJH 正在丢一行超长的（丢到下一个行结束）
    bool        bPeerClosed = false;      // 20261020 ZJH 对端关了发送方向（半关）：不再读，发完积压、等完它的在途动作再关（评审 A-I1）
    bool        bDead = false;            // 20261020 ZJH 要关了（这一轮末尾立即关）
    ULONGLONG   nLastHeardMs = 0;         // 20261029 ZJH 全仓审核 A4-6：对端最近一次发来字节（或连上）的时刻——满员踢空闲时挑最久没说话的
};

// 20261020 ZJH 一个在途动作：等 ActionDone 再回给发命令的那个连接（取舍 C-c）
struct Pending {
    unsigned    nSerial = 0;        // 20261020 ZJH 发命令的连接
    std::string strVerb;            // 20261020 ZJH 动词（应答里用）
    ULONGLONG   nDeadlineMs = 0;    // 20261020 ZJH 等到什么时候（过了回 ERR … 0 no answer，评审 A-M3）
};

// 20261020 ZJH 一个满员被拒、正在关的连接（发完那一行等对端关；超时强关，评审 A-M1）
struct Closing {
    SOCKET    hSock = INVALID_SOCKET;   // 20261020 ZJH 套接字
    ULONGLONG nDeadlineMs = 0;          // 20261020 ZJH 最晚什么时候强关
};

// 20261020 ZJH 一个实例
struct TcpInst {
    const QuartzCommHostApi* pApi = nullptr;      // 20261020 ZJH 宿主表（start 到 stop 返回之间有效）
    kit::InstanceConfig      cfg;                 // 20261020 ZJH 这一次起的配置
    tt::Settings             set;                 // 20261020 ZJH 设置
    bool                     bControl = false;    // 20261020 ZJH 授予了控制
    bool                     bWsa = false;        // 20261020 ZJH WSAStartup 过（stop 里配对 WSACleanup）
    SOCKET                   hListen = INVALID_SOCKET;       // 20261020 ZJH 监听（服务端）
    SOCKET                   hConnecting = INVALID_SOCKET;   // 20261020 ZJH 正在连（客户端）
    ULONGLONG                nConnectStartMs = 0; // 20261020 ZJH 这一次连接从什么时候开始（超时用）
    ULONGLONG                nNextConnectMs = 0;  // 20261020 ZJH 下一次去连的时刻（客户端）
    bool                     bConnectWarned = false;   // 20261020 ZJH 连不上已经报过（不刷屏，连上过再报）
    std::vector<Conn>        vecConns;            // 20261020 ZJH 连接
    std::vector<Closing>     vecClosing;          // 20261020 ZJH 满员被拒、正在关的
    unsigned                 nRejected = 0;       // 20261029 ZJH 全仓审核 A4-6：满员拒绝了几个还没报（10 s 汇总一条）
    ULONGLONG                nRejectLogMs = 0;    // 20261029 ZJH 全仓审核 A4-6：上一次报满员的时刻（0 = 还没报过：第一次当场报）
    unsigned                 nNextSerial = 1;     // 20261020 ZJH 下一个连接序号
    unsigned long long       nNextCmd = 1;        // 20261020 ZJH 下一个命令序号（userId 用）
    std::map<std::string, Pending> mapPending;    // 20261020 ZJH userId → 在途动作
    std::thread              thr;                 // 20261020 ZJH 插件线程
    std::atomic<bool>        bStop{false};        // 20261020 ZJH 要停
};

// 20261020 ZJH Winsock 错误码 → 文字（英文系统消息太长：只写码；常见的几个补一句）
std::string wsaText(int nErr) {
    std::string s = "WSA " + std::to_string(nErr);   // 20261020 ZJH 码
    if (nErr == WSAECONNREFUSED) s += "（对端没在听）";
    else if (nErr == WSAETIMEDOUT) s += "（超时）";
    else if (nErr == WSAEHOSTUNREACH || nErr == WSAENETUNREACH) s += "（网段不通）";
    else if (nErr == WSAEACCES) s += "（被拒：端口要权限、或被防火墙 / 别的程序独占）";   // 20261020 ZJH 评审 A-M5
    else if (nErr == WSAEADDRINUSE) s += "（端口被占用）";
    return s;
}

// 20261020 ZJH 秒数写成短文字（2、0.5）
std::string secText(double d) {
    char sz[32];
    std::snprintf(sz, sizeof(sz), "%g", d);
    return sz;
}

void logInfo(TcpInst* p, const std::string& s) { kit::hostLog(p->pApi, QUARTZ_COMM_LOG_INFO, s); }
void logWarn(TcpInst* p, const std::string& s) { kit::hostLog(p->pApi, QUARTZ_COMM_LOG_WARN, s); }

// 20261020 ZJH 置非阻塞、关 Nagle（应答是小包，要马上走）、开 TCP 保活（取舍 C-p：对端断电 / 拔线时空闲连接约 15 s 内断开，不留僵尸占名额）
void tune(SOCKET s) {
    u_long nOn = 1;   // 20261020 ZJH 非阻塞
    ioctlsocket(s, FIONBIO, &nOn);
    BOOL bNoDelay = TRUE;   // 20261020 ZJH TCP_NODELAY
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&bNoDelay), static_cast<int>(sizeof(bNoDelay)));
    tcp_keepalive ka = {};   // 20261020 ZJH 开保活、空闲 5 s 起探、每 1 s 一次（Windows 探 10 次不回就断）
    ka.onoff = 1;
    ka.keepalivetime = static_cast<ULONG>(tt::kKeepAliveIdleMs);
    ka.keepaliveinterval = static_cast<ULONG>(tt::kKeepAliveIntervalMs);
    DWORD nRet = 0;   // 20261020 ZJH WSAIoctl 要的输出字节数（这里没有输出）
    WSAIoctl(s, SIO_KEEPALIVE_VALS, &ka, static_cast<DWORD>(sizeof(ka)), nullptr, 0, &nRet, nullptr, nullptr);
}

// 20261020 ZJH 立即关（RST，不留 TIME_WAIT：停实例 / 改参数重起时端口马上能再绑）
void closeAbort(SOCKET s) {
    if (s == INVALID_SOCKET) return;
    linger lg = {1, 0};   // 20261020 ZJH l_onoff = 1、l_linger = 0
    setsockopt(s, SOL_SOCKET, SO_LINGER, reinterpret_cast<const char*>(&lg), static_cast<int>(sizeof(lg)));
    closesocket(s);
}

// 20261020 ZJH 对端地址文字
std::string peerText(const sockaddr_in& a) {
    char sz[INET_ADDRSTRLEN] = {};   // 20261020 ZJH 点分十进制
    inet_ntop(AF_INET, &a.sin_addr, sz, sizeof(sz));
    return std::string(sz) + ':' + std::to_string(ntohs(a.sin_port));
}

// 20261020 ZJH 往一个连接里排一行（加行结束符）；积压超上限就断开它（取舍 C-j）
void queueLine(TcpInst* p, Conn& c, const std::string& strLine) {
    if (c.bDead) return;
    c.strOut += strLine;
    c.strOut += p->set.strTerm;
    if (c.strOut.size() > tt::kMaxOutBytes) {
        logWarn(p, "对端 " + c.strPeer + " 不收数据（积压超过 1 MiB）：断开");
        c.bDead = true;
    }
}

// 20261020 ZJH 推给全部连接（对端已半关的也推：它可能还在读）
void broadcast(TcpInst* p, const std::string& strLine) {
    for (Conn& c : p->vecConns) queueLine(p, c, strLine);
}

// 20261020 ZJH 按序号找连接（没有 / 要关了 = 空）
Conn* connOf(TcpInst* p, unsigned nSerial) {
    for (Conn& c : p->vecConns) {
        if (c.nSerial == nSerial && !c.bDead) return &c;
    }
    return nullptr;
}

// 20261020 ZJH 这个连接还有没有在途动作（半关的要等它们回完再关）
bool hasPending(const TcpInst* p, unsigned nSerial) {
    for (const auto& kv : p->mapPending) {
        if (kv.second.nSerial == nSerial) return true;
    }
    return false;
}

// ===========================================================================
// 命令
// ===========================================================================
// 20261020 ZJH 处理一行命令（应答排进这个连接）
void handleLine(TcpInst* p, Conn& c, const std::string& strLine) {
    const tt::Command cmd = tt::parseCommand(strLine);   // 20261020 ZJH 解析
    if (cmd.strVerb.empty()) return;                      // 20261020 ZJH 空行：不回
    if (!cmd.strError.empty()) { queueLine(p, c, tt::errReply(cmd.strVerb, "0", cmd.strError)); return; }   // 20261020 ZJH 格式错
    // 20261020 ZJH 动作：要控制权限；入队成功等 ActionDone 再回（取舍 C-c），当场被拒当场回
    if (tt::isAction(cmd.eVerb)) {
        if (!p->bControl) { queueLine(p, c, tt::errReply(cmd.strVerb, "1", "monitor only")); return; }
        const std::string strUserId = std::to_string(c.nSerial) + ':' + std::to_string(p->nNextCmd++);   // 20261020 ZJH 连接序号:命令序号
        const std::string strJson = tt::actionJson(cmd, strUserId);
        unsigned int nActionId = 0;   // 20261020 ZJH 动作号（不用：按 userId 对）
        char szErr[512] = {};         // 20261020 ZJH 被拒的原因
        const int rc = p->pApi->queueAction(p->pApi->pCtx, strJson.c_str(), &nActionId, szErr, static_cast<int>(sizeof(szErr)));
        if (rc != 0) { queueLine(p, c, tt::errReply(cmd.strVerb, std::to_string(rc), szErr)); return; }
        p->mapPending[strUserId] = Pending{c.nSerial, cmd.strVerb, GetTickCount64() + tt::kPendingTimeoutMs};
        return;
    }
    // 20261020 ZJH 查询：当场回
    switch (cmd.eVerb) {
        case tt::Verb::Ping: queueLine(p, c, tt::okReply("PING")); break;
        case tt::Verb::Help: queueLine(p, c, tt::helpReply()); break;
        case tt::Verb::Status: {
            kit::JsonValue st;   // 20261020 ZJH 状态快照
            kit::parseJson(kit::hostStatus(p->pApi), &st);
            queueLine(p, c, tt::statusReply(st));
            break;
        }
        case tt::Verb::Recipes: {
            kit::JsonValue arr;   // 20261020 ZJH 配方表
            kit::parseJson(kit::hostRecipes(p->pApi), &arr);
            for (const std::string& s : tt::recipesReply(arr)) queueLine(p, c, s);
            break;
        }
        case tt::Verb::Result: {
            kit::JsonValue rec;   // 20261020 ZJH 那一条结果
            if (!kit::parseJson(kit::hostResult(p->pApi, static_cast<unsigned>(cmd.nNumber)), &rec) || !rec.isObject()) {
                queueLine(p, c, tt::errReply("RESULT", "0", "no result"));
                break;
            }
            // 20261020 ZJH 推送关了（模板空）也能查：按缺省模板
            const std::string& strTpl = p->set.strResultTemplate.empty() ? std::string(tt::kDefaultResultTemplate) : p->set.strResultTemplate;
            queueLine(p, c, tt::resultReply(strTpl, rec));   // 20261020 ZJH OK RESULT <一行>（评审 B-I2）
            break;
        }
        default: queueLine(p, c, tt::errReply(cmd.strVerb, "0", "unknown command")); break;
    }
}

// 20261020 ZJH 收到的字节切成行（CR、LF、CR LF 都算行结束，取舍 C-e）；一行超上限回错误、丢到下一个行结束
void splitLines(TcpInst* p, Conn& c) {
    size_t nStart = 0;   // 20261020 ZJH 这一行的开头
    for (size_t i = 0; i < c.strIn.size(); ++i) {
        const char ch = c.strIn[i];
        if (ch != '\r' && ch != '\n') continue;
        // 20261020 ZJH 行结束到了：丢着的那一行到头；成行的超上限也拒（评审 A-M4 / B-I1：原来只在还没行结束时查，分两次到的长行能放行）
        if (!c.bDiscard) {
            if (i - nStart > tt::kMaxLineBytes) queueLine(p, c, tt::errReply("", "0", "line too long"));
            else handleLine(p, c, c.strIn.substr(nStart, i - nStart));
        }
        c.bDiscard = false;
        nStart = i + 1;
    }
    c.strIn.erase(0, nStart);
    // 20261020 ZJH 没有行结束、却已经超长：回一次错误，之后丢到下一个行结束
    if (c.strIn.size() > tt::kMaxLineBytes) {
        if (!c.bDiscard) queueLine(p, c, tt::errReply("", "0", "line too long"));
        c.bDiscard = true;
        c.strIn.clear();
    }
}

// ===========================================================================
// 事件
// ===========================================================================
// 20261020 ZJH 处理一个事件；返回假 = Shutdown（要退出）
bool handleEvent(TcpInst* p, int nType, const char* szJson) {
    if (nType == QUARTZ_COMM_EVENT_SHUTDOWN) return false;   // 20261020 ZJH 宿主要停了
    kit::JsonValue ev;   // 20261020 ZJH 载荷
    if (!kit::parseJson(szJson, &ev) || !ev.isObject()) return true;
    // 20261020 ZJH 这个事件之前因队列满丢了几个（任何类型都可能带）：告诉对端（评审 B-M14）
    const long long nDropped = ev["dropped"].toInt(0);
    if (nDropped > 0) broadcast(p, tt::droppedLine(nDropped));
    switch (nType) {
        case QUARTZ_COMM_EVENT_RESULT_READY:
            if (!p->set.strResultTemplate.empty()) broadcast(p, tt::expandResult(p->set.strResultTemplate, ev));
            break;
        case QUARTZ_COMM_EVENT_STATE_CHANGED:
            if (!p->set.strStateTemplate.empty()) broadcast(p, tt::expandState(p->set.strStateTemplate, ev));
            break;
        case QUARTZ_COMM_EVENT_ERROR:
            if (p->set.bSendErrors) broadcast(p, tt::faultLine(ev["code"].toInt(0), ev["why"].toStr()));   // 20261020 ZJH FAULT <码> <原因>（评审 B-M9）
            break;
        case QUARTZ_COMM_EVENT_ACTION_DONE: {
            const auto it = p->mapPending.find(ev["userId"].toStr());   // 20261020 ZJH 哪个连接发的
            if (it == p->mapPending.end()) break;                       // 20261020 ZJH 已超时回过 / 不是这一次起的
            Conn* pConn = connOf(p, it->second.nSerial);
            if (pConn) queueLine(p, *pConn, tt::actionDoneReply(it->second.strVerb, ev));   // 20261020 ZJH 连接已断：不回
            p->mapPending.erase(it);
            break;
        }
        default: break;   // 20261020 ZJH 别的事件不管（不认识的类型一律忽略）
    }
    return true;
}

// 20261020 ZJH 等太久的动作（ActionDone 被宿主丢了）：回 ERR … 0 no answer、不再等（评审 A-M3）
void expirePending(TcpInst* p) {
    const ULONGLONG nNow = GetTickCount64();
    for (auto it = p->mapPending.begin(); it != p->mapPending.end();) {
        if (nNow < it->second.nDeadlineMs) { ++it; continue; }
        Conn* pConn = connOf(p, it->second.nSerial);
        if (pConn) queueLine(p, *pConn, tt::errReply(it->second.strVerb, "0", "no answer"));
        logWarn(p, "动作 " + it->second.strVerb + " 等不到结论（事件可能因队列满被丢）：回了 ERR");
        it = p->mapPending.erase(it);
    }
}

// ===========================================================================
// 网络
// ===========================================================================
// 20261020 ZJH 服务端：开监听（start 里调：端口占着就当场起不来、原因上页面，取舍 C-n）
bool openListen(TcpInst* p, std::string* pErr) {
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) { *pErr = "建不了套接字：" + wsaText(WSAGetLastError()); return false; }
    BOOL bExclusive = TRUE;   // 20261020 ZJH 不许别的程序抢同一个端口
    setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&bExclusive), static_cast<int>(sizeof(bExclusive)));
    sockaddr_in a = {};
    a.sin_family = AF_INET;
    a.sin_port = htons(static_cast<u_short>(p->set.nPort));
    if (inet_pton(AF_INET, p->set.strBind.c_str(), &a.sin_addr) != 1) {
        closesocket(s);
        *pErr = "监听地址不对：" + p->set.strBind;
        return false;
    }
    if (bind(s, reinterpret_cast<const sockaddr*>(&a), static_cast<int>(sizeof(a))) != 0 || listen(s, SOMAXCONN) != 0) {
        const int nErr = WSAGetLastError();   // 20261020 ZJH 多半是端口占着（WSAEADDRINUSE = 10048）
        closesocket(s);
        *pErr = "端口 " + p->set.strBind + ':' + std::to_string(p->set.nPort) + " 打不开：" + wsaText(nErr);
        return false;
    }
    u_long nOn = 1;
    ioctlsocket(s, FIONBIO, &nOn);
    p->hListen = s;
    return true;
}

// 20261029 ZJH 全仓审核 A4-6：一个要关的套接字转去等对端关（发 FIN；读掉对端还在发的、超时强关，见 reapClosing）。
// 正在关的已经攒满 kMaxClosing 个（连接洪泛）就直接 RST，不无限攒（照 REST 的 beginClose）
void beginClose(TcpInst* p, SOCKET s) {
    // 20261029 ZJH 正在关的满了：直接 RST（那一行错误可能送不到，洪泛时顾不上）
    if (p->vecClosing.size() >= kMaxClosing) {
        closeAbort(s);
        return;   // 20261029 ZJH 已关
    }
    shutdown(s, SD_SEND);                                                     // 20261020 ZJH 发 FIN：对端读完那一行就看到关了
    p->vecClosing.push_back(Closing{s, GetTickCount64() + kRejectGraceMs});   // 20261020 ZJH 等对端关；超时强关（不留 FIN_WAIT_2 挡重绑，评审 A-M1）
}

// 20261029 ZJH 全仓审核 A4-6：满员时腾一个名额——踢掉最久没说话的空闲连接（照 REST 的 evictIdle）。空闲 = 没有在途动作、
// 没有收了半截的行、没有积压、对端没半关，且至少 kEvictIdleMs 没发来过字节：TCP 文本是长连接，正在对话的（刚发过命令 / PING）
// 不能被一个新来的顶掉。原来没有踢除：几个只连不发的客户端就能长期占满名额，真 PLC 重连只收到 ERR。踢不出来返回假
bool evictIdle(TcpInst* p) {
    const ULONGLONG nNow = GetTickCount64();   // 20261029 ZJH 此刻
    Conn* pOldest = nullptr;                   // 20261029 ZJH 最久没说话的空闲连接
    // 20261029 ZJH 挑一个：够空闲、且比已挑中的更久没说话
    for (Conn& c : p->vecConns) {
        const bool bIdle = !c.bDead && !c.bPeerClosed && c.strIn.empty() && c.strOut.empty() && !hasPending(p, c.nSerial)
                           && nNow > c.nLastHeardMs && nNow - c.nLastHeardMs >= kEvictIdleMs;   // 20261029 ZJH 先判大小再相减：不下溢
        if (bIdle && (!pOldest || c.nLastHeardMs < pOldest->nLastHeardMs)) pOldest = &c;
    }
    if (!pOldest) return false;   // 20261029 ZJH 一个可踢的都没有
    logInfo(p, "连接满了：踢掉最久没说话的空闲连接 " + pOldest->strPeer);
    beginClose(p, pOldest->hSock);     // 20261029 ZJH 发 FIN、交给正在关的表
    pOldest->hSock = INVALID_SOCKET;   // 20261029 ZJH 已交出去：这一轮末尾只摘掉、不再关（closeAbort 见空即返回）
    pOldest->bDead = true;             // 20261029 ZJH 不再算活着的连接、不再读写
    return true;                       // 20261029 ZJH 腾出一个名额
}

// 20261020 ZJH 服务端：收新连接（满了回一行错误、等对端关或超时强关）；一轮最多收 kMaxAcceptsPerRound 个
void acceptAll(TcpInst* p) {
    for (int k = 0; k < tt::kMaxAcceptsPerRound; ++k) {
        sockaddr_in a = {};
        int nLen = static_cast<int>(sizeof(a));
        SOCKET s = accept(p->hListen, reinterpret_cast<sockaddr*>(&a), &nLen);
        if (s == INVALID_SOCKET) return;   // 20261020 ZJH 没有了（WSAEWOULDBLOCK）或出错：下一轮再说
        tune(s);
        int nLive = 0;   // 20261020 ZJH 活着的连接数
        for (const Conn& c : p->vecConns) nLive += c.bDead ? 0 : 1;
        // 20261029 ZJH 全仓审核 A4-6：满了先踢最久没说话的空闲连接；踢不出来才拒
        if (nLive >= p->set.nMaxClients && !evictIdle(p)) {
            const std::string strLine = tt::errReply("", "0", "too many clients") + p->set.strTerm;
            send(s, strLine.data(), static_cast<int>(strLine.size()), 0);   // 20261020 ZJH 尽力发一行（新连接的发送缓冲是空的）
            beginClose(p, s);   // 20261029 ZJH 全仓审核 A4-6：发 FIN 等对端关；正在关的满了直接 RST（原来无上限地攒）
            ++p->nRejected;     // 20261029 ZJH 全仓审核 A4-6：记一笔，flushAndReap 里 10 s 汇总报一条（原来每拒一个记一条 Warn）
            continue;
        }
        Conn c;   // 20261020 ZJH 新连接
        c.hSock = s;
        c.nSerial = p->nNextSerial++;
        c.strPeer = peerText(a);
        c.nLastHeardMs = GetTickCount64();   // 20261029 ZJH 全仓审核 A4-6：连上算说过一次话（刚连上的不会被马上踢）
        logInfo(p, "连上：" + c.strPeer);
        p->vecConns.push_back(std::move(c));
    }
}

// 20261020 ZJH 满员被拒的：对端关了（recv 0 / 出错）或超时就关掉
void reapClosing(TcpInst* p) {
    const ULONGLONG nNow = GetTickCount64();
    for (size_t i = p->vecClosing.size(); i > 0; --i) {
        Closing& x = p->vecClosing[i - 1];
        char buf[4096];   // 20261020 ZJH 对端发来的一律丢掉
        int n = 0;
        // 20261020 ZJH Q15e 评审 A-I3（同款）：一轮最多读 8 次——对端一直灌时原来的「读到没有为止」出不来，插件线程卡住、停实例 join 挂死
        for (int k = 0; k < 8; ++k) {
            n = recv(x.hSock, buf, static_cast<int>(sizeof(buf)), 0);
            if (n <= 0) break;
        }
        const bool bPeerGone = n == 0 || (n < 0 && WSAGetLastError() != WSAEWOULDBLOCK);   // 20261020 ZJH 对端关了 / 断了
        if (!bPeerGone && nNow < x.nDeadlineMs) continue;
        if (bPeerGone) closesocket(x.hSock);   // 20261020 ZJH 对端先关：我方被动关闭，不留 TIME_WAIT
        else closeAbort(x.hSock);              // 20261020 ZJH 对端不关：超时强关
        p->vecClosing.erase(p->vecClosing.begin() + static_cast<std::ptrdiff_t>(i - 1));
    }
}

// 20261020 ZJH 客户端：该连了就发起一次非阻塞连接
void maybeConnect(TcpInst* p) {
    if (p->set.bServer || p->hConnecting != INVALID_SOCKET || !p->vecConns.empty()) return;   // 20261020 ZJH 服务端 / 正在连 / 已连上
    const ULONGLONG nNow = GetTickCount64();
    if (nNow < p->nNextConnectMs) return;   // 20261020 ZJH 还没到重连时刻
    p->nNextConnectMs = nNow + static_cast<ULONGLONG>(p->set.dReconnectSec * 1000.0);
    const std::string strPeer = p->set.strHost + ':' + std::to_string(p->set.nPort);   // 20261020 ZJH 对端
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) return;
    tune(s);
    sockaddr_in a = {};
    a.sin_family = AF_INET;
    a.sin_port = htons(static_cast<u_short>(p->set.nPort));
    const std::string strHost = p->set.strHost == "localhost" ? std::string("127.0.0.1") : p->set.strHost;   // 20261020 ZJH 不解析主机名（取舍 C-m）
    if (inet_pton(AF_INET, strHost.c_str(), &a.sin_addr) != 1) {
        closesocket(s);
        if (!p->bConnectWarned) logWarn(p, "对端地址不对：" + p->set.strHost);
        p->bConnectWarned = true;
        return;
    }
    const int rc = connect(s, reinterpret_cast<const sockaddr*>(&a), static_cast<int>(sizeof(a)));
    const int nErr = rc == 0 ? 0 : WSAGetLastError();   // 20261020 ZJH 当场的结论
    if (rc == 0 || nErr == WSAEWOULDBLOCK) {
        p->hConnecting = s;   // 20261020 ZJH 等可写（连上）或异常（连不上）
        p->nConnectStartMs = nNow;
        return;
    }
    closesocket(s);
    // 20261020 ZJH 当场就失败（网段不可达、权限）：也报一次（评审 A-M5：原来静默重试）
    if (!p->bConnectWarned) logWarn(p, "连不上 " + strPeer + "：" + wsaText(nErr) + "（每 " + secText(p->set.dReconnectSec) + " 秒重试）");
    p->bConnectWarned = true;
}

// 20261020 ZJH 客户端：正在连的有结论了（bOk 假时 nErr 非 0 = 已知原因，0 = 去取 SO_ERROR）
void connectDone(TcpInst* p, bool bOk, int nErrKnown) {
    SOCKET s = p->hConnecting;
    p->hConnecting = INVALID_SOCKET;
    const std::string strPeer = p->set.strHost + ':' + std::to_string(p->set.nPort);   // 20261020 ZJH 对端
    if (!bOk) {
        int nErr = nErrKnown;   // 20261020 ZJH 连不上的原因
        if (nErr == 0) {
            int nLen = static_cast<int>(sizeof(nErr));
            getsockopt(s, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&nErr), &nLen);
        }
        closeAbort(s);
        if (!p->bConnectWarned) logWarn(p, "连不上 " + strPeer + "：" + wsaText(nErr) + "（每 " + secText(p->set.dReconnectSec) + " 秒重试）");
        p->bConnectWarned = true;
        return;
    }
    Conn c;   // 20261020 ZJH 连上了
    c.hSock = s;
    c.nSerial = p->nNextSerial++;
    c.strPeer = strPeer;
    c.nLastHeardMs = GetTickCount64();   // 20261029 ZJH 全仓审核 A4-6：连上算说过一次话（客户端只有这一条，不参与踢除，填上免得留 0）
    p->bConnectWarned = false;
    logInfo(p, "连上：" + strPeer);
    p->vecConns.push_back(std::move(c));
}

// 20261020 ZJH 读一个连接（一轮最多读 kMaxReadsPerRound 次：对端一直灌也出得来，评审 A-M2）
void readConn(TcpInst* p, Conn& c) {
    char buf[4096];   // 20261020 ZJH 一次最多读 4 KiB
    for (int k = 0; k < tt::kMaxReadsPerRound; ++k) {
        const int n = recv(c.hSock, buf, static_cast<int>(sizeof(buf)), 0);
        if (n > 0) {
            c.nLastHeardMs = GetTickCount64();   // 20261029 ZJH 全仓审核 A4-6：对端说话了（满员踢空闲时不挑它）
            c.strIn.append(buf, static_cast<size_t>(n));
            splitLines(p, c);
            if (c.bDead) return;
            continue;
        }
        if (n == 0) {
            // 20261020 ZJH 对端关了发送方向（半关或全关）：没有行结束的最后一行也当一行；之后发完积压、等完它的在途动作再关（评审 A-I1）
            if (!c.bDiscard && !c.strIn.empty()) handleLine(p, c, c.strIn);
            c.strIn.clear();
            c.bPeerClosed = true;
            logInfo(p, "对端关了：" + c.strPeer);
            return;
        }
        if (WSAGetLastError() != WSAEWOULDBLOCK) { logInfo(p, "断开：" + c.strPeer + "（" + wsaText(WSAGetLastError()) + "）"); c.bDead = true; }
        return;
    }
}

// 20261020 ZJH 发一个连接的积压（发多少算多少）
void writeConn(TcpInst* p, Conn& c) {
    while (!c.strOut.empty()) {
        const int n = send(c.hSock, c.strOut.data(), static_cast<int>(std::min<size_t>(c.strOut.size(), 64 * 1024)), 0);
        if (n > 0) { c.strOut.erase(0, static_cast<size_t>(n)); continue; }
        if (WSAGetLastError() != WSAEWOULDBLOCK) { logInfo(p, "断开：" + c.strPeer + "（" + wsaText(WSAGetLastError()) + "）"); c.bDead = true; }
        return;   // 20261020 ZJH 发送缓冲满了：下一轮再发
    }
}

// 20261020 ZJH 一轮网络：select、收连接、读、写
void pollNetwork(TcpInst* p) {
    maybeConnect(p);
    // 20261020 ZJH 客户端连接超时（对端黑洞时系统要等约 21 s，重连间隔就不起作用了，评审 A-M5）
    if (p->hConnecting != INVALID_SOCKET && GetTickCount64() - p->nConnectStartMs > static_cast<ULONGLONG>(tt::kConnectTimeoutMs)) connectDone(p, false, WSAETIMEDOUT);
    fd_set rd, wr, ex;   // 20261020 ZJH 可读 / 可写 / 异常
    FD_ZERO(&rd);
    FD_ZERO(&wr);
    FD_ZERO(&ex);
    int nSockets = 0;    // 20261020 ZJH 放进去了几个
    if (p->hListen != INVALID_SOCKET) { FD_SET(p->hListen, &rd); ++nSockets; }
    if (p->hConnecting != INVALID_SOCKET) { FD_SET(p->hConnecting, &wr); FD_SET(p->hConnecting, &ex); ++nSockets; }
    for (const Conn& c : p->vecConns) {
        if (!c.bPeerClosed) FD_SET(c.hSock, &rd);   // 20261020 ZJH 半关的不再读
        if (!c.strOut.empty()) FD_SET(c.hSock, &wr);
        if (!c.bPeerClosed || !c.strOut.empty()) ++nSockets;
    }
    // 20261020 ZJH 一个套接字都没有（客户端在等重连、半关的都发完了）：Winsock 的 select 不许三个集合全空，自己睡
    if (nSockets == 0) { Sleep(kSelectMs); return; }
    timeval tv = {0, kSelectMs * 1000};
    const int nReady = select(0, &rd, &wr, &ex, &tv);
    if (nReady < 0) { Sleep(kSelectMs); return; }   // 20261020 ZJH 出错：睡一轮，不空转（评审 A-M2）
    if (nReady == 0) return;                         // 20261020 ZJH 超时：这一轮没事
    if (p->hListen != INVALID_SOCKET && FD_ISSET(p->hListen, &rd)) acceptAll(p);
    if (p->hConnecting != INVALID_SOCKET) {
        if (FD_ISSET(p->hConnecting, &ex)) connectDone(p, false, 0);
        else if (FD_ISSET(p->hConnecting, &wr)) connectDone(p, true, 0);
    }
    for (Conn& c : p->vecConns) {
        if (!c.bDead && !c.bPeerClosed && FD_ISSET(c.hSock, &rd)) readConn(p, c);
        if (!c.bDead && FD_ISSET(c.hSock, &wr)) writeConn(p, c);
    }
}

// 20261020 ZJH 把新积压也试着发一次；关掉死的（RST）与半关后发完、动作都回完的（优雅关：对端先关，我方不留 TIME_WAIT）
void flushAndReap(TcpInst* p) {
    for (Conn& c : p->vecConns) {
        if (!c.bDead && !c.strOut.empty()) writeConn(p, c);
    }
    for (size_t i = p->vecConns.size(); i > 0; --i) {
        Conn& c = p->vecConns[i - 1];
        const bool bDrained = c.bPeerClosed && !c.bDead && c.strOut.empty() && !hasPending(p, c.nSerial);   // 20261020 ZJH 半关的：该说的都说完了
        if (!c.bDead && !bDrained) continue;
        if (bDrained) {
            shutdown(c.hSock, SD_SEND);
            closesocket(c.hSock);
        } else {
            closeAbort(c.hSock);
        }
        p->vecConns.erase(p->vecConns.begin() + static_cast<std::ptrdiff_t>(i - 1));
    }
    reapClosing(p);
    // 20261029 ZJH 全仓审核 A4-6：满员拒绝的日志 10 s 汇总一条（照 REST 评审 A-I2）。第一次当场报，之后攒着到点再报
    const ULONGLONG nNow = GetTickCount64();   // 20261029 ZJH 此刻（nRejectLogMs 只会是更早取的，相减不下溢）
    if (p->nRejected > 0 && (p->nRejectLogMs == 0 || nNow - p->nRejectLogMs >= kRejectLogMs)) {
        logWarn(p, "连接满了（" + std::to_string(p->set.nMaxClients) + " 个）：拒了 " + std::to_string(p->nRejected) + " 个新连接");
        p->nRejected = 0;          // 20261029 ZJH 报过的清零
        p->nRejectLogMs = nNow;    // 20261029 ZJH 记下这次报的时刻
    }
}

// 20261020 ZJH 关全部套接字（停实例：一律 RST，端口马上能再绑）
void closeAll(TcpInst* p) {
    for (Conn& c : p->vecConns) closeAbort(c.hSock);
    p->vecConns.clear();
    for (Closing& x : p->vecClosing) closeAbort(x.hSock);
    p->vecClosing.clear();
    if (p->hConnecting != INVALID_SOCKET) closeAbort(p->hConnecting);
    p->hConnecting = INVALID_SOCKET;
    if (p->hListen != INVALID_SOCKET) closesocket(p->hListen);
    p->hListen = INVALID_SOCKET;
    p->mapPending.clear();
}

// 20261020 ZJH 插件线程：网络 → 事件 → 超时的动作 → 发与关，直到 Shutdown 或要停
void runLoop(TcpInst* p) {
    logInfo(p, p->set.bServer ? "监听 " + p->set.strBind + ':' + std::to_string(p->set.nPort) : "去连 " + p->set.strHost + ':' + std::to_string(p->set.nPort));
    bool bRun = true;   // 20261020 ZJH 没收到 Shutdown
    while (bRun && !p->bStop.load()) {
        pollNetwork(p);
        // 20261020 ZJH 把事件队列取空（超时 0：没有就立即回）
        for (;;) {
            int nType = QUARTZ_COMM_EVENT_NONE;   // 20261020 ZJH 类型
            const char* szJson = p->pApi->waitEvent(p->pApi->pCtx, 0, &nType);
            if (!szJson) break;
            if (!handleEvent(p, nType, szJson)) { bRun = false; break; }
        }
        expirePending(p);
        flushAndReap(p);
    }
    closeAll(p);
}

// 20261020 ZJH 线程入口：异常不许跑出线程（跑出去 = 整个程序退出）
void runGuarded(TcpInst* p) {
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
// 函数表（入口一律接住异常：C 边界上不许漏，评审 A-M8）
// ===========================================================================
const char* pluginName() { return kName; }
const char* pluginVersion() { return kVersion; }
const char* pluginDescription() { return "TCP 文本：行协议收命令（START / STOP / PREPARE …）回 OK / ERR，按模板推结果；服务端或客户端"; }
unsigned int pluginCapabilities() { return QUARTZ_COMM_ACCESS_MONITOR | QUARTZ_COMM_ACCESS_CONTROL; }
const char* pluginParamSpecs() { return tt::paramSpecsJson(); }

int pluginValidate(const char* szConfig, char* pOut, int nOutBytes) {
    try {
        kit::InstanceConfig cfg;   // 20261020 ZJH 配置
        std::string strErr;        // 20261020 ZJH 读不出的原因
        if (!kit::parseInstanceConfig(szConfig, &cfg, &strErr)) {
            const std::string s = R"({"messages":[{"level":"error","text":)" + kit::jsonQuote("配置读不出：" + strErr) + "}]}";
            return quartzCommPutStr(pOut, nOutBytes, s.c_str());
        }
        return quartzCommPutStr(pOut, nOutBytes, tt::validateJson(cfg).c_str());
    } catch (...) {
        return quartzCommPutStr(pOut, nOutBytes, R"({"messages":[{"level":"error","text":"校验时插件内部出错"}]})");
    }
}

void* pluginCreate() { return new (std::nothrow) TcpInst(); }
void pluginDestroy(void* h) { delete static_cast<TcpInst*>(h); }

// 20261020 ZJH 起的实际工作（外面一层接异常）
int startImpl(TcpInst* p, const char* szConfig, const QuartzCommHostApi* pApi, char* pErr, int nErrBytes) {
    std::string strErr;   // 20261020 ZJH 起不来的原因
    if (!kit::parseInstanceConfig(szConfig, &p->cfg, &strErr)) {
        quartzCommCopyStr(pErr, nErrBytes, ("配置读不出：" + strErr).c_str());
        return 1;
    }
    p->set = tt::settingsOf(p->cfg);
    p->bControl = (pApi->nAccess & QUARTZ_COMM_ACCESS_CONTROL) != 0;
    p->pApi = pApi;
    p->nNextSerial = 1;
    p->nNextCmd = 1;
    p->nNextConnectMs = 0;
    p->bConnectWarned = false;
    p->bStop = false;
    WSADATA wsa = {};   // 20261020 ZJH Winsock 2.2
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        quartzCommCopyStr(pErr, nErrBytes, "Winsock 起不来");
        p->pApi = nullptr;
        return 2;
    }
    p->bWsa = true;
    // 20261020 ZJH 服务端当场开监听：端口占着当场起不来（原因上页面），不在线程里才发现（取舍 C-n）
    if (p->set.bServer && !openListen(p, &strErr)) {
        quartzCommCopyStr(pErr, nErrBytes, strErr.c_str());
        WSACleanup();
        p->bWsa = false;
        p->pApi = nullptr;
        return 3;
    }
    p->thr = std::thread(runGuarded, p);   // 20261020 ZJH 起不了会抛 std::system_error（外面一层接）
    return 0;   // 20261020 ZJH 起了
}

int pluginStart(void* h, const char* szConfig, const QuartzCommHostApi* pApi, char* pErr, int nErrBytes) {
    auto* p = static_cast<TcpInst*>(h);   // 20261020 ZJH 这个实例
    try {
        return startImpl(p, szConfig, pApi, pErr, nErrBytes);
    } catch (const std::exception& e) {
        quartzCommCopyStr(pErr, nErrBytes, (std::string("起不来：") + e.what()).c_str());
    } catch (...) {
        quartzCommCopyStr(pErr, nErrBytes, "起不来：插件内部出错");
    }
    // 20261020 ZJH 抛了：收拾掉已经开的东西
    closeAll(p);
    if (p->bWsa) WSACleanup();
    p->bWsa = false;
    p->pApi = nullptr;
    return 4;
}

void pluginStop(void* h) {
    auto* p = static_cast<TcpInst*>(h);
    p->bStop = true;
    if (p->thr.joinable()) p->thr.join();   // 20261020 ZJH 最多等一轮（≈ 10 ms）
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
