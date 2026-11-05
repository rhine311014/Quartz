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

namespace kit = quartz::commkit;           // 20261031 ZJH 插件工具头的命名空间起个短别名
namespace tt = quartz::tcptext;            // 20261031 ZJH 协议纯逻辑的命名空间起个短别名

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
    ULONGLONG                nConnectStartMs = 0;  // 20261020 ZJH 这一次连接从什么时候开始（超时用）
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
    if (nErr == WSAECONNREFUSED) s += "（对端没在听）";     // 20261031 ZJH 对端拒绝连接
    else if (nErr == WSAETIMEDOUT) s += "（超时）";      // 20261031 ZJH 连接超时
    else if (nErr == WSAEHOSTUNREACH || nErr == WSAENETUNREACH) s += "（网段不通）";  // 20261031 ZJH 主机或网段不可达
    else if (nErr == WSAEACCES) s += "（被拒：端口要权限、或被防火墙 / 别的程序独占）";   // 20261020 ZJH 评审 A-M5
    else if (nErr == WSAEADDRINUSE) s += "（端口被占用）";                 // 20261031 ZJH 端口已被占用
    return s;  // 20261031 ZJH 返回带说明的错误文字
}

// 20261020 ZJH 秒数写成短文字（2、0.5）
std::string secText(double d) {
    char sz[32];  // 20261031 ZJH 格式化缓冲
    std::snprintf(sz, sizeof(sz), "%g", d);  // 20261031 ZJH 用 %g 去掉多余的零
    return sz;    // 20261031 ZJH 返回短文字
}

void logInfo(TcpInst* p, const std::string& s) { kit::hostLog(p->pApi, QUARTZ_COMM_LOG_INFO, s); }  // 20261031 ZJH 信息级日志，进实例日志
void logWarn(TcpInst* p, const std::string& s) { kit::hostLog(p->pApi, QUARTZ_COMM_LOG_WARN, s); }  // 20261031 ZJH 警告级日志，进实例日志

// 20261020 ZJH 置非阻塞、关 Nagle（应答是小包，要马上走）、开 TCP 保活（取舍 C-p：对端断电 / 拔线时空闲连接约 15 s 内断开，不留僵尸占名额）
void tune(SOCKET s) {
    u_long nOn = 1;   // 20261020 ZJH 非阻塞
    ioctlsocket(s, FIONBIO, &nOn);  // 20261031 ZJH 设成非阻塞
    BOOL bNoDelay = TRUE;   // 20261020 ZJH TCP_NODELAY
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&bNoDelay), static_cast<int>(sizeof(bNoDelay)));  // 20261031 ZJH 关掉 Nagle，小包立即发
    tcp_keepalive ka = {};   // 20261020 ZJH 开保活、空闲 5 s 起探、每 1 s 一次（Windows 探 10 次不回就断）
    ka.onoff = 1;            // 20261031 ZJH 打开保活
    ka.keepalivetime = static_cast<ULONG>(tt::kKeepAliveIdleMs);  // 20261031 ZJH 空闲多久开始探测（毫秒）
    ka.keepaliveinterval = static_cast<ULONG>(tt::kKeepAliveIntervalMs);  // 20261031 ZJH 探测间隔（毫秒）
    DWORD nRet = 0;   // 20261020 ZJH WSAIoctl 要的输出字节数（这里没有输出）
    WSAIoctl(s, SIO_KEEPALIVE_VALS, &ka, static_cast<DWORD>(sizeof(ka)), nullptr, 0, &nRet, nullptr, nullptr);  // 20261031 ZJH 把保活参数下发给这个套接字
}

// 20261020 ZJH 立即关（RST，不留 TIME_WAIT：停实例 / 改参数重起时端口马上能再绑）
void closeAbort(SOCKET s) {
    if (s == INVALID_SOCKET) return;  // 20261031 ZJH 无效套接字不用关
    linger lg = {1, 0};   // 20261020 ZJH l_onoff = 1、l_linger = 0
    setsockopt(s, SOL_SOCKET, SO_LINGER, reinterpret_cast<const char*>(&lg), static_cast<int>(sizeof(lg)));  // 20261031 ZJH linger 为 0：关闭时直接发 RST
    closesocket(s);       // 20261031 ZJH 关掉套接字
}

// 20261020 ZJH 对端地址文字
std::string peerText(const sockaddr_in& a) {
    char sz[INET_ADDRSTRLEN] = {};   // 20261020 ZJH 点分十进制
    inet_ntop(AF_INET, &a.sin_addr, sz, sizeof(sz));  // 20261031 ZJH 地址转成点分十进制文字
    return std::string(sz) + ':' + std::to_string(ntohs(a.sin_port));  // 20261031 ZJH 返回「地址:端口」
}

// 20261020 ZJH 往一个连接里排一行（加行结束符）；积压超上限就断开它（取舍 C-j）
void queueLine(TcpInst* p, Conn& c, const std::string& strLine) {
    if (c.bDead) return;  // 20261031 ZJH 已经要关的连接不再排
    c.strOut += strLine;  // 20261031 ZJH 排进发送积压
    c.strOut += p->set.strTerm;  // 20261031 ZJH 加上设置里的行结束符
    if (c.strOut.size() > tt::kMaxOutBytes) {  // 20261031 ZJH 积压超上限：对端不收数据
        logWarn(p, "对端 " + c.strPeer + " 不收数据（积压超过 1 MiB）：断开");  // 20261031 ZJH 记一条警告
        c.bDead = true;                        // 20261031 ZJH 标记要关，这一轮末尾关掉
    }
}

// 20261020 ZJH 推给全部连接（对端已半关的也推：它可能还在读）
void broadcast(TcpInst* p, const std::string& strLine) {
    for (Conn& c : p->vecConns) queueLine(p, c, strLine);  // 20261031 ZJH 每个连接都排一行
}

// 20261020 ZJH 按序号找连接（没有 / 要关了 = 空）
Conn* connOf(TcpInst* p, unsigned nSerial) {
    for (Conn& c : p->vecConns) {  // 20261031 ZJH 逐个连接比对序号
        if (c.nSerial == nSerial && !c.bDead) return &c;  // 20261031 ZJH 序号相同且没要关才算
    }
    return nullptr;                // 20261031 ZJH 没找到
}

// 20261020 ZJH 这个连接还有没有在途动作（半关的要等它们回完再关）
bool hasPending(const TcpInst* p, unsigned nSerial) {
    for (const auto& kv : p->mapPending) {  // 20261031 ZJH 逐个在途动作比对连接序号
        if (kv.second.nSerial == nSerial) return true;  // 20261031 ZJH 有一个就算有
    }
    return false;  // 20261031 ZJH 没有在途动作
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
        if (!p->bControl) { queueLine(p, c, tt::errReply(cmd.strVerb, "1", "monitor only")); return; }   // 20261031 ZJH 只有监视权限：动作一律拒
        const std::string strUserId = std::to_string(c.nSerial) + ':' + std::to_string(p->nNextCmd++);   // 20261020 ZJH 连接序号:命令序号
        const std::string strJson = tt::actionJson(cmd, strUserId);  // 20261031 ZJH 拼出动作 JSON
        unsigned int nActionId = 0;   // 20261020 ZJH 动作号（不用：按 userId 对）
        char szErr[512] = {};         // 20261020 ZJH 被拒的原因
        // 20261031 ZJH 交给宿主排队，返回非 0 表示当场被拒
        const int rc = p->pApi->queueAction(p->pApi->pCtx, strJson.c_str(), &nActionId, szErr, static_cast<int>(sizeof(szErr)));
        if (rc != 0) { queueLine(p, c, tt::errReply(cmd.strVerb, std::to_string(rc), szErr)); return; }  // 20261031 ZJH 当场被拒：回 ERR 带码与原因
        p->mapPending[strUserId] = Pending{c.nSerial, cmd.strVerb, GetTickCount64() + tt::kPendingTimeoutMs};  // 20261031 ZJH 入队成功：记下在途，等 ActionDone 或超时再回
        return;  // 20261031 ZJH 这时先不回
    }
    // 20261020 ZJH 查询：当场回
    switch (cmd.eVerb) {  // 20261031 ZJH 按动词分别处理查询
        case tt::Verb::Ping: queueLine(p, c, tt::okReply("PING")); break;  // 20261031 ZJH PING：回 OK PING
        case tt::Verb::Help: queueLine(p, c, tt::helpReply()); break;      // 20261031 ZJH HELP：回命令列表
        case tt::Verb::Status: {  // 20261031 ZJH STATUS：取宿主的状态快照
            kit::JsonValue st;   // 20261020 ZJH 状态快照
            kit::parseJson(kit::hostStatus(p->pApi), &st);                 // 20261031 ZJH 取宿主状态并解析
            queueLine(p, c, tt::statusReply(st));  // 20261031 ZJH 回一行 OK STATUS，取不到状态时回 ERR
            break;
        }
        case tt::Verb::Recipes: {                  // 20261031 ZJH RECIPES：取宿主的配方表
            kit::JsonValue arr;   // 20261020 ZJH 配方表
            kit::parseJson(kit::hostRecipes(p->pApi), &arr);  // 20261031 ZJH 取配方表并解析
            for (const std::string& s : tt::recipesReply(arr)) queueLine(p, c, s);  // 20261031 ZJH 回一行总数加每个配方一行
            break;
        }
        case tt::Verb::Result: {  // 20261031 ZJH RESULT：按号取一条结果
            kit::JsonValue rec;   // 20261020 ZJH 那一条结果
            // 20261031 ZJH 取不到或不是对象：回 ERR
            if (!kit::parseJson(kit::hostResult(p->pApi, static_cast<unsigned>(cmd.nNumber)), &rec) || !rec.isObject()) {
                queueLine(p, c, tt::errReply("RESULT", "0", "no result"));  // 20261031 ZJH 没有这条结果
                break;            // 20261031 ZJH 结束这个分支
            }
            // 20261020 ZJH 推送关了（模板空）也能查：按缺省模板
            const std::string& strTpl = p->set.strResultTemplate.empty() ? std::string(tt::kDefaultResultTemplate) : p->set.strResultTemplate;
            queueLine(p, c, tt::resultReply(strTpl, rec));   // 20261020 ZJH OK RESULT <一行>（评审 B-I2）
            break;  // 20261031 ZJH 结束这个分支
        }
        default: queueLine(p, c, tt::errReply(cmd.strVerb, "0", "unknown command")); break;  // 20261031 ZJH 其余动词：不认得
    }
}

// 20261020 ZJH 收到的字节切成行（CR、LF、CR LF 都算行结束，取舍 C-e）；一行超上限回错误、丢到下一个行结束
void splitLines(TcpInst* p, Conn& c) {
    size_t nStart = 0;   // 20261020 ZJH 这一行的开头
    for (size_t i = 0; i < c.strIn.size(); ++i) {  // 20261031 ZJH 逐个字节找行结束符
        const char ch = c.strIn[i];                // 20261031 ZJH 当前字节
        if (ch != '\r' && ch != '\n') continue;    // 20261031 ZJH 不是行结束就看下一个
        // 20261020 ZJH 行结束到了：丢着的那一行到头；成行的超上限也拒（评审 A-M4 / B-I1：原来只在还没行结束时查，分两次到的长行能放行）
        if (!c.bDiscard) {  // 20261031 ZJH 不是在丢超长行
            if (i - nStart > tt::kMaxLineBytes) queueLine(p, c, tt::errReply("", "0", "line too long"));  // 20261031 ZJH 这一行超长：回错误
            else handleLine(p, c, c.strIn.substr(nStart, i - nStart));  // 20261031 ZJH 正常长度：当一行命令处理
        }
        c.bDiscard = false;  // 20261031 ZJH 丢超长行到此为止
        nStart = i + 1;      // 20261031 ZJH 下一行从行结束之后开始
    }
    c.strIn.erase(0, nStart);  // 20261031 ZJH 删掉已处理的行，剩下的是半行
    // 20261020 ZJH 没有行结束、却已经超长：回一次错误，之后丢到下一个行结束
    if (c.strIn.size() > tt::kMaxLineBytes) {
        if (!c.bDiscard) queueLine(p, c, tt::errReply("", "0", "line too long"));  // 20261031 ZJH 第一次超长才回错误
        c.bDiscard = true;  // 20261031 ZJH 之后一直丢到下一个行结束
        c.strIn.clear();    // 20261031 ZJH 丢掉已收的这半行
    }
}

// ===========================================================================
// 事件
// ===========================================================================
// 20261020 ZJH 处理一个事件；返回假 = Shutdown（要退出）
bool handleEvent(TcpInst* p, int nType, const char* szJson) {
    if (nType == QUARTZ_COMM_EVENT_SHUTDOWN) return false;   // 20261020 ZJH 宿主要停了
    kit::JsonValue ev;   // 20261020 ZJH 载荷
    if (!kit::parseJson(szJson, &ev) || !ev.isObject()) return true;  // 20261031 ZJH 读不出或不是对象：跳过这个事件
    // 20261020 ZJH 这个事件之前因队列满丢了几个（任何类型都可能带）：告诉对端（评审 B-M14）
    const long long nDropped = ev["dropped"].toInt(0);
    if (nDropped > 0) broadcast(p, tt::droppedLine(nDropped));        // 20261031 ZJH 有丢失就推一行 DROPPED
    switch (nType) {  // 20261031 ZJH 按事件类型分别推
        case QUARTZ_COMM_EVENT_RESULT_READY:  // 20261031 ZJH 一条结果
            if (!p->set.strResultTemplate.empty()) broadcast(p, tt::expandResult(p->set.strResultTemplate, ev));  // 20261031 ZJH 结果行模板不空才推
            break;
        case QUARTZ_COMM_EVENT_STATE_CHANGED:  // 20261031 ZJH 状态变化
            if (!p->set.strStateTemplate.empty()) broadcast(p, tt::expandState(p->set.strStateTemplate, ev));     // 20261031 ZJH 状态行模板不空才推
            break;
        case QUARTZ_COMM_EVENT_ERROR:          // 20261031 ZJH 产线出错
            if (p->set.bSendErrors) broadcast(p, tt::faultLine(ev["code"].toInt(0), ev["why"].toStr()));   // 20261020 ZJH FAULT <码> <原因>（评审 B-M9）
            break;
        case QUARTZ_COMM_EVENT_ACTION_DONE: {  // 20261031 ZJH 动作做完：回给发命令的连接
            const auto it = p->mapPending.find(ev["userId"].toStr());   // 20261020 ZJH 哪个连接发的
            if (it == p->mapPending.end()) break;                       // 20261020 ZJH 已超时回过 / 不是这一次起的
            Conn* pConn = connOf(p, it->second.nSerial);                // 20261031 ZJH 找发命令的那个连接
            if (pConn) queueLine(p, *pConn, tt::actionDoneReply(it->second.strVerb, ev));   // 20261020 ZJH 连接已断：不回
            p->mapPending.erase(it);  // 20261031 ZJH 不再等这个动作
            break;
        }
        default: break;   // 20261020 ZJH 别的事件不管（不认识的类型一律忽略）
    }
    return true;          // 20261031 ZJH 继续运行
}

// 20261020 ZJH 等太久的动作（ActionDone 被宿主丢了）：回 ERR … 0 no answer、不再等（评审 A-M3）
void expirePending(TcpInst* p) {
    const ULONGLONG nNow = GetTickCount64();  // 20261031 ZJH 此刻
    for (auto it = p->mapPending.begin(); it != p->mapPending.end();) {  // 20261031 ZJH 逐个检查在途动作，边走边删
        if (nNow < it->second.nDeadlineMs) { ++it; continue; }           // 20261031 ZJH 还没到期：看下一个
        Conn* pConn = connOf(p, it->second.nSerial);                     // 20261031 ZJH 到期了：找发命令的连接
        if (pConn) queueLine(p, *pConn, tt::errReply(it->second.strVerb, "0", "no answer"));  // 20261031 ZJH 连接还在就回 ERR no answer
        logWarn(p, "动作 " + it->second.strVerb + " 等不到结论（事件可能因队列满被丢）：回了 ERR");                 // 20261031 ZJH 记警告：动作没等到结论
        it = p->mapPending.erase(it);  // 20261031 ZJH 删掉这一项，迭代器指向下一个
    }
}

// ===========================================================================
// 网络
// ===========================================================================
// 20261020 ZJH 服务端：开监听（start 里调：端口占着就当场起不来、原因上页面，取舍 C-n）
bool openListen(TcpInst* p, std::string* pErr) {
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);  // 20261031 ZJH 建 TCP 套接字
    if (s == INVALID_SOCKET) { *pErr = "建不了套接字：" + wsaText(WSAGetLastError()); return false; }  // 20261031 ZJH 建不了：报原因，起不来
    BOOL bExclusive = TRUE;   // 20261020 ZJH 不许别的程序抢同一个端口
    setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&bExclusive), static_cast<int>(sizeof(bExclusive)));  // 20261031 ZJH 独占端口，防别的程序抢绑
    sockaddr_in a = {};       // 20261031 ZJH 监听地址结构
    a.sin_family = AF_INET;   // 20261031 ZJH IPv4
    a.sin_port = htons(static_cast<u_short>(p->set.nPort));  // 20261031 ZJH 端口转网络字节序
    if (inet_pton(AF_INET, p->set.strBind.c_str(), &a.sin_addr) != 1) {  // 20261031 ZJH 监听地址文字转二进制，转不了就起不来
        closesocket(s);       // 20261031 ZJH 关掉刚建的套接字
        *pErr = "监听地址不对：" + p->set.strBind;                  // 20261031 ZJH 原因
        return false;         // 20261031 ZJH 起不来
    }
    if (bind(s, reinterpret_cast<const sockaddr*>(&a), static_cast<int>(sizeof(a))) != 0 || listen(s, SOMAXCONN) != 0) {  // 20261031 ZJH 绑定端口并开始监听，任一失败都起不来
        const int nErr = WSAGetLastError();   // 20261020 ZJH 多半是端口占着（WSAEADDRINUSE = 10048）
        closesocket(s);                       // 20261031 ZJH 关掉刚建的套接字
        *pErr = "端口 " + p->set.strBind + ':' + std::to_string(p->set.nPort) + " 打不开：" + wsaText(nErr);                    // 20261031 ZJH 原因带地址、端口与错误码
        return false;  // 20261031 ZJH 起不来
    }
    u_long nOn = 1;    // 20261031 ZJH 非阻塞开关
    ioctlsocket(s, FIONBIO, &nOn);  // 20261031 ZJH 监听套接字设成非阻塞
    p->hListen = s;                 // 20261031 ZJH 记下监听套接字
    return true;                    // 20261031 ZJH 监听开好了
}

// 20261029 ZJH 全仓审核 A4-6：一个要关的套接字转去等对端关（发 FIN；读掉对端还在发的、超时强关，见 reapClosing）。
// 正在关的已经攒满 kMaxClosing 个（连接洪泛）就直接 RST，不无限攒（照 REST 的 beginClose）
void beginClose(TcpInst* p, SOCKET s) {
    // 20261029 ZJH 正在关的满了：直接 RST（那一行错误可能送不到，洪泛时顾不上）
    if (p->vecClosing.size() >= kMaxClosing) {
        closeAbort(s);  // 20261031 ZJH 直接 RST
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
        // 20261031 ZJH 够空闲：没要关、没半关、没半行、没积压、没在途动作，且够久没说话
        const bool bIdle = !c.bDead && !c.bPeerClosed && c.strIn.empty() && c.strOut.empty() && !hasPending(p, c.nSerial)
                           && nNow > c.nLastHeardMs && nNow - c.nLastHeardMs >= kEvictIdleMs;   // 20261029 ZJH 先判大小再相减：不下溢
        if (bIdle && (!pOldest || c.nLastHeardMs < pOldest->nLastHeardMs)) pOldest = &c;        // 20261031 ZJH 比已挑中的更久没说话就换成它
    }
    if (!pOldest) return false;   // 20261029 ZJH 一个可踢的都没有
    logInfo(p, "连接满了：踢掉最久没说话的空闲连接 " + pOldest->strPeer);  // 20261031 ZJH 记一笔踢了谁
    beginClose(p, pOldest->hSock);     // 20261029 ZJH 发 FIN、交给正在关的表
    pOldest->hSock = INVALID_SOCKET;   // 20261029 ZJH 已交出去：这一轮末尾只摘掉、不再关（closeAbort 见空即返回）
    pOldest->bDead = true;             // 20261029 ZJH 不再算活着的连接、不再读写
    return true;                       // 20261029 ZJH 腾出一个名额
}

// 20261020 ZJH 服务端：收新连接（满了回一行错误、等对端关或超时强关）；一轮最多收 kMaxAcceptsPerRound 个
void acceptAll(TcpInst* p) {
    for (int k = 0; k < tt::kMaxAcceptsPerRound; ++k) {  // 20261031 ZJH 一轮最多收这么多个，防一直有新连接卡住线程
        sockaddr_in a = {};                // 20261031 ZJH 对端地址
        int nLen = static_cast<int>(sizeof(a));          // 20261031 ZJH 地址结构长度
        SOCKET s = accept(p->hListen, reinterpret_cast<sockaddr*>(&a), &nLen);  // 20261031 ZJH 收一个新连接（非阻塞）
        if (s == INVALID_SOCKET) return;   // 20261020 ZJH 没有了（WSAEWOULDBLOCK）或出错：下一轮再说
        tune(s);         // 20261031 ZJH 非阻塞、关 Nagle、开保活
        int nLive = 0;   // 20261020 ZJH 活着的连接数
        for (const Conn& c : p->vecConns) nLive += c.bDead ? 0 : 1;  // 20261031 ZJH 数活着的连接
        // 20261029 ZJH 全仓审核 A4-6：满了先踢最久没说话的空闲连接；踢不出来才拒
        if (nLive >= p->set.nMaxClients && !evictIdle(p)) {
            const std::string strLine = tt::errReply("", "0", "too many clients") + p->set.strTerm;  // 20261031 ZJH 一行 ERR，带行结束符
            send(s, strLine.data(), static_cast<int>(strLine.size()), 0);   // 20261020 ZJH 尽力发一行（新连接的发送缓冲是空的）
            beginClose(p, s);   // 20261029 ZJH 全仓审核 A4-6：发 FIN 等对端关；正在关的满了直接 RST（原来无上限地攒）
            ++p->nRejected;     // 20261029 ZJH 全仓审核 A4-6：记一笔，flushAndReap 里 10 s 汇总报一条（原来每拒一个记一条 Warn）
            continue;           // 20261031 ZJH 看下一个新连接
        }
        Conn c;   // 20261020 ZJH 新连接
        c.hSock = s;            // 20261031 ZJH 新连接的套接字
        c.nSerial = p->nNextSerial++;        // 20261031 ZJH 分配连接序号
        c.strPeer = peerText(a);             // 20261031 ZJH 记下对端地址
        c.nLastHeardMs = GetTickCount64();   // 20261029 ZJH 全仓审核 A4-6：连上算说过一次话（刚连上的不会被马上踢）
        logInfo(p, "连上：" + c.strPeer);       // 20261031 ZJH 记一笔连上了
        p->vecConns.push_back(std::move(c));  // 20261031 ZJH 收进连接表
    }
}

// 20261020 ZJH 满员被拒的：对端关了（recv 0 / 出错）或超时就关掉
void reapClosing(TcpInst* p) {
    const ULONGLONG nNow = GetTickCount64();  // 20261031 ZJH 此刻
    for (size_t i = p->vecClosing.size(); i > 0; --i) {  // 20261031 ZJH 倒着走，方便边走边删
        Closing& x = p->vecClosing[i - 1];               // 20261031 ZJH 这一个正在关的连接
        char buf[4096];   // 20261020 ZJH 对端发来的一律丢掉
        int n = 0;        // 20261031 ZJH 最后一次 recv 的返回值
        // 20261020 ZJH Q15e 评审 A-I3（同款）：一轮最多读 8 次——对端一直灌时原来的「读到没有为止」出不来，插件线程卡住、停实例 join 挂死
        for (int k = 0; k < 8; ++k) {
            n = recv(x.hSock, buf, static_cast<int>(sizeof(buf)), 0);                      // 20261031 ZJH 读掉对端发来的
            if (n <= 0) break;  // 20261031 ZJH 没数据或出错就停
        }
        const bool bPeerGone = n == 0 || (n < 0 && WSAGetLastError() != WSAEWOULDBLOCK);   // 20261020 ZJH 对端关了 / 断了
        if (!bPeerGone && nNow < x.nDeadlineMs) continue;  // 20261031 ZJH 对端还没关且没超时：下一轮再看
        if (bPeerGone) closesocket(x.hSock);   // 20261020 ZJH 对端先关：我方被动关闭，不留 TIME_WAIT
        else closeAbort(x.hSock);              // 20261020 ZJH 对端不关：超时强关
        p->vecClosing.erase(p->vecClosing.begin() + static_cast<std::ptrdiff_t>(i - 1));  // 20261031 ZJH 从正在关的表里删掉
    }
}

// 20261020 ZJH 客户端：该连了就发起一次非阻塞连接
void maybeConnect(TcpInst* p) {
    if (p->set.bServer || p->hConnecting != INVALID_SOCKET || !p->vecConns.empty()) return;   // 20261020 ZJH 服务端 / 正在连 / 已连上
    const ULONGLONG nNow = GetTickCount64();  // 20261031 ZJH 此刻
    if (nNow < p->nNextConnectMs) return;   // 20261020 ZJH 还没到重连时刻
    p->nNextConnectMs = nNow + static_cast<ULONGLONG>(p->set.dReconnectSec * 1000.0);  // 20261031 ZJH 记下下一次重连的时刻
    const std::string strPeer = p->set.strHost + ':' + std::to_string(p->set.nPort);   // 20261020 ZJH 对端
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);  // 20261031 ZJH 建 TCP 套接字
    if (s == INVALID_SOCKET) return;                       // 20261031 ZJH 建不了：下一轮再试
    tune(s);  // 20261031 ZJH 非阻塞、关 Nagle、开保活
    sockaddr_in a = {};  // 20261031 ZJH 对端地址结构
    a.sin_family = AF_INET;  // 20261031 ZJH IPv4
    a.sin_port = htons(static_cast<u_short>(p->set.nPort));  // 20261031 ZJH 端口转网络字节序
    const std::string strHost = p->set.strHost == "localhost" ? std::string("127.0.0.1") : p->set.strHost;   // 20261020 ZJH 不解析主机名（取舍 C-m）
    if (inet_pton(AF_INET, strHost.c_str(), &a.sin_addr) != 1) {  // 20261031 ZJH 对端地址文字转二进制，转不了就不连
        closesocket(s);  // 20261031 ZJH 关掉刚建的套接字
        if (!p->bConnectWarned) logWarn(p, "对端地址不对：" + p->set.strHost);  // 20261031 ZJH 只报一次
        p->bConnectWarned = true;  // 20261031 ZJH 记下报过
        return;                    // 20261031 ZJH 等下一次重连
    }
    const int rc = connect(s, reinterpret_cast<const sockaddr*>(&a), static_cast<int>(sizeof(a)));  // 20261031 ZJH 发起非阻塞连接
    const int nErr = rc == 0 ? 0 : WSAGetLastError();   // 20261020 ZJH 当场的结论
    if (rc == 0 || nErr == WSAEWOULDBLOCK) {            // 20261031 ZJH 当场连上或正在连
        p->hConnecting = s;   // 20261020 ZJH 等可写（连上）或异常（连不上）
        p->nConnectStartMs = nNow;                      // 20261031 ZJH 记下开始连接的时刻，超时用
        return;               // 20261031 ZJH 等 select 报结论
    }
    closesocket(s);           // 20261031 ZJH 当场失败：关掉
    // 20261020 ZJH 当场就失败（网段不可达、权限）：也报一次（评审 A-M5：原来静默重试）
    if (!p->bConnectWarned) logWarn(p, "连不上 " + strPeer + "：" + wsaText(nErr) + "（每 " + secText(p->set.dReconnectSec) + " 秒重试）");
    p->bConnectWarned = true;  // 20261031 ZJH 记下报过
}

// 20261020 ZJH 客户端：正在连的有结论了（bOk 假时 nErr 非 0 = 已知原因，0 = 去取 SO_ERROR）
void connectDone(TcpInst* p, bool bOk, int nErrKnown) {
    SOCKET s = p->hConnecting;  // 20261031 ZJH 正在连的套接字
    p->hConnecting = INVALID_SOCKET;  // 20261031 ZJH 不再算正在连
    const std::string strPeer = p->set.strHost + ':' + std::to_string(p->set.nPort);   // 20261020 ZJH 对端
    if (!bOk) {                 // 20261031 ZJH 连不上
        int nErr = nErrKnown;   // 20261020 ZJH 连不上的原因
        if (nErr == 0) {        // 20261031 ZJH 原因不知道：去套接字上取
            int nLen = static_cast<int>(sizeof(nErr));  // 20261031 ZJH 输出缓冲长度
            getsockopt(s, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&nErr), &nLen);  // 20261031 ZJH 取这次连接的错误码
        }
        closeAbort(s);  // 20261031 ZJH 关掉失败的套接字
        // 20261031 ZJH 只报一次
        if (!p->bConnectWarned) logWarn(p, "连不上 " + strPeer + "：" + wsaText(nErr) + "（每 " + secText(p->set.dReconnectSec) + " 秒重试）");
        p->bConnectWarned = true;  // 20261031 ZJH 记下报过
        return;                    // 20261031 ZJH 等下一次重连
    }
    Conn c;   // 20261020 ZJH 连上了
    c.hSock = s;                   // 20261031 ZJH 连上的套接字
    c.nSerial = p->nNextSerial++;  // 20261031 ZJH 分配连接序号
    c.strPeer = strPeer;                 // 20261031 ZJH 记下对端地址
    c.nLastHeardMs = GetTickCount64();   // 20261029 ZJH 全仓审核 A4-6：连上算说过一次话（客户端只有这一条，不参与踢除，填上免得留 0）
    p->bConnectWarned = false;           // 20261031 ZJH 连上了：下次连不上要重新报
    logInfo(p, "连上：" + strPeer);         // 20261031 ZJH 记一笔连上了
    p->vecConns.push_back(std::move(c));  // 20261031 ZJH 收进连接表
}

// 20261020 ZJH 读一个连接（一轮最多读 kMaxReadsPerRound 次：对端一直灌也出得来，评审 A-M2）
void readConn(TcpInst* p, Conn& c) {
    char buf[4096];   // 20261020 ZJH 一次最多读 4 KiB
    for (int k = 0; k < tt::kMaxReadsPerRound; ++k) {  // 20261031 ZJH 一轮最多读这么多次
        const int n = recv(c.hSock, buf, static_cast<int>(sizeof(buf)), 0);  // 20261031 ZJH 读一段
        if (n > 0) {  // 20261031 ZJH 读到了数据
            c.nLastHeardMs = GetTickCount64();   // 20261029 ZJH 全仓审核 A4-6：对端说话了（满员踢空闲时不挑它）
            c.strIn.append(buf, static_cast<size_t>(n));                     // 20261031 ZJH 接到半行后面
            splitLines(p, c);                    // 20261031 ZJH 切出完整的行逐行处理
            if (c.bDead) return;                 // 20261031 ZJH 处理中连接被标成要关：不再读
            continue;  // 20261031 ZJH 接着读
        }
        if (n == 0) {  // 20261031 ZJH recv 返回 0：对端关了发送方向
            // 20261020 ZJH 对端关了发送方向（半关或全关）：没有行结束的最后一行也当一行；之后发完积压、等完它的在途动作再关（评审 A-I1）
            if (!c.bDiscard && !c.strIn.empty()) handleLine(p, c, c.strIn);  // 20261031 ZJH 没在丢超长行且有残留：当最后一行处理
            c.strIn.clear();  // 20261031 ZJH 丢掉残留
            c.bPeerClosed = true;  // 20261031 ZJH 标成半关，不再读
            logInfo(p, "对端关了：" + c.strPeer);  // 20261031 ZJH 记一笔对端关了
            return;                // 20261031 ZJH 结束读
        }
        // 20261031 ZJH 不是没数据而是出错：记一笔并标成要关
        if (WSAGetLastError() != WSAEWOULDBLOCK) { logInfo(p, "断开：" + c.strPeer + "（" + wsaText(WSAGetLastError()) + "）"); c.bDead = true; }
        return;                    // 20261031 ZJH 没数据了，结束读
    }
}

// 20261020 ZJH 发一个连接的积压（发多少算多少）
void writeConn(TcpInst* p, Conn& c) {
    while (!c.strOut.empty()) {  // 20261031 ZJH 有积压就一直发
        const int n = send(c.hSock, c.strOut.data(), static_cast<int>(std::min<size_t>(c.strOut.size(), 64 * 1024)), 0);  // 20261031 ZJH 一次最多发 64 KiB
        if (n > 0) { c.strOut.erase(0, static_cast<size_t>(n)); continue; }  // 20261031 ZJH 发出去的从积压里删掉
        // 20261031 ZJH 不是缓冲满而是出错：记一笔并标成要关
        if (WSAGetLastError() != WSAEWOULDBLOCK) { logInfo(p, "断开：" + c.strPeer + "（" + wsaText(WSAGetLastError()) + "）"); c.bDead = true; }
        return;   // 20261020 ZJH 发送缓冲满了：下一轮再发
    }
}

// 20261020 ZJH 一轮网络：select、收连接、读、写
void pollNetwork(TcpInst* p) {
    maybeConnect(p);     // 20261031 ZJH 客户端到点就发起连接
    // 20261020 ZJH 客户端连接超时（对端黑洞时系统要等约 21 s，重连间隔就不起作用了，评审 A-M5）
    // 20261031 ZJH 正在连且超时：按超时失败处理
    if (p->hConnecting != INVALID_SOCKET && GetTickCount64() - p->nConnectStartMs > static_cast<ULONGLONG>(tt::kConnectTimeoutMs)) connectDone(p, false, WSAETIMEDOUT);
    fd_set rd, wr, ex;   // 20261020 ZJH 可读 / 可写 / 异常
    FD_ZERO(&rd);        // 20261031 ZJH 清空可读集合
    FD_ZERO(&wr);        // 20261031 ZJH 清空可写集合
    FD_ZERO(&ex);        // 20261031 ZJH 清空异常集合
    int nSockets = 0;    // 20261020 ZJH 放进去了几个
    if (p->hListen != INVALID_SOCKET) { FD_SET(p->hListen, &rd); ++nSockets; }  // 20261031 ZJH 有监听就等它可读（有新连接）
    if (p->hConnecting != INVALID_SOCKET) { FD_SET(p->hConnecting, &wr); FD_SET(p->hConnecting, &ex); ++nSockets; }  // 20261031 ZJH 正在连就等可写（连上）或异常（失败）
    for (const Conn& c : p->vecConns) {             // 20261031 ZJH 每个连接按需放进集合
        if (!c.bPeerClosed) FD_SET(c.hSock, &rd);   // 20261020 ZJH 半关的不再读
        if (!c.strOut.empty()) FD_SET(c.hSock, &wr);  // 20261031 ZJH 有积压才等可写
        if (!c.bPeerClosed || !c.strOut.empty()) ++nSockets;  // 20261031 ZJH 读或写有一样要等就算放进去了
    }
    // 20261020 ZJH 一个套接字都没有（客户端在等重连、半关的都发完了）：Winsock 的 select 不许三个集合全空，自己睡
    if (nSockets == 0) { Sleep(kSelectMs); return; }
    timeval tv = {0, kSelectMs * 1000};             // 20261031 ZJH select 最多等 kSelectMs 毫秒
    const int nReady = select(0, &rd, &wr, &ex, &tv);  // 20261031 ZJH 等任一套接字就绪
    if (nReady < 0) { Sleep(kSelectMs); return; }   // 20261020 ZJH 出错：睡一轮，不空转（评审 A-M2）
    if (nReady == 0) return;                         // 20261020 ZJH 超时：这一轮没事
    if (p->hListen != INVALID_SOCKET && FD_ISSET(p->hListen, &rd)) acceptAll(p);  // 20261031 ZJH 监听可读：收新连接
    if (p->hConnecting != INVALID_SOCKET) {          // 20261031 ZJH 正在连：看结论
        if (FD_ISSET(p->hConnecting, &ex)) connectDone(p, false, 0);              // 20261031 ZJH 异常：连不上
        else if (FD_ISSET(p->hConnecting, &wr)) connectDone(p, true, 0);          // 20261031 ZJH 可写：连上了
    }
    for (Conn& c : p->vecConns) {  // 20261031 ZJH 逐个连接处理读写
        if (!c.bDead && !c.bPeerClosed && FD_ISSET(c.hSock, &rd)) readConn(p, c);  // 20261031 ZJH 可读就读
        if (!c.bDead && FD_ISSET(c.hSock, &wr)) writeConn(p, c);                   // 20261031 ZJH 可写就发
    }
}

// 20261020 ZJH 把新积压也试着发一次；关掉死的（RST）与半关后发完、动作都回完的（优雅关：对端先关，我方不留 TIME_WAIT）
void flushAndReap(TcpInst* p) {
    for (Conn& c : p->vecConns) {  // 20261031 ZJH 先把新积压试着发一次
        if (!c.bDead && !c.strOut.empty()) writeConn(p, c);  // 20261031 ZJH 有积压才发
    }
    for (size_t i = p->vecConns.size(); i > 0; --i) {        // 20261031 ZJH 倒着走，方便边走边删
        Conn& c = p->vecConns[i - 1];                        // 20261031 ZJH 这一个连接
        const bool bDrained = c.bPeerClosed && !c.bDead && c.strOut.empty() && !hasPending(p, c.nSerial);   // 20261020 ZJH 半关的：该说的都说完了
        if (!c.bDead && !bDrained) continue;                 // 20261031 ZJH 既没要关也没发完的留着
        if (bDrained) {  // 20261031 ZJH 半关且发完：优雅关
            shutdown(c.hSock, SD_SEND);                      // 20261031 ZJH 发 FIN
            closesocket(c.hSock);  // 20261031 ZJH 关掉
        } else {                   // 20261031 ZJH 要关的：直接 RST
            closeAbort(c.hSock);   // 20261031 ZJH 立即关
        }
        p->vecConns.erase(p->vecConns.begin() + static_cast<std::ptrdiff_t>(i - 1));  // 20261031 ZJH 从连接表里删掉
    }
    reapClosing(p);  // 20261031 ZJH 处理满员被拒、正在关的
    // 20261029 ZJH 全仓审核 A4-6：满员拒绝的日志 10 s 汇总一条（照 REST 评审 A-I2）。第一次当场报，之后攒着到点再报
    const ULONGLONG nNow = GetTickCount64();   // 20261029 ZJH 此刻（nRejectLogMs 只会是更早取的，相减不下溢）
    if (p->nRejected > 0 && (p->nRejectLogMs == 0 || nNow - p->nRejectLogMs >= kRejectLogMs)) {  // 20261031 ZJH 有没报的拒绝，且第一次或已隔够 10 s 才报
        // 20261031 ZJH 汇总报一条
        logWarn(p, "连接满了（" + std::to_string(p->set.nMaxClients) + " 个）：拒了 " + std::to_string(p->nRejected) + " 个新连接");
        p->nRejected = 0;          // 20261029 ZJH 报过的清零
        p->nRejectLogMs = nNow;    // 20261029 ZJH 记下这次报的时刻
    }
}

// 20261020 ZJH 关全部套接字（停实例：一律 RST，端口马上能再绑）
void closeAll(TcpInst* p) {
    for (Conn& c : p->vecConns) closeAbort(c.hSock);  // 20261031 ZJH 全部连接 RST
    p->vecConns.clear();  // 20261031 ZJH 清空连接表
    for (Closing& x : p->vecClosing) closeAbort(x.hSock);  // 20261031 ZJH 正在关的也 RST
    p->vecClosing.clear();  // 20261031 ZJH 清空正在关的表
    if (p->hConnecting != INVALID_SOCKET) closeAbort(p->hConnecting);  // 20261031 ZJH 正在连的也 RST
    p->hConnecting = INVALID_SOCKET;                       // 20261031 ZJH 不再算正在连
    if (p->hListen != INVALID_SOCKET) closesocket(p->hListen);         // 20261031 ZJH 关掉监听
    p->hListen = INVALID_SOCKET;  // 20261031 ZJH 不再有监听
    p->mapPending.clear();        // 20261031 ZJH 在途动作都不再等
}

// 20261020 ZJH 插件线程：网络 → 事件 → 超时的动作 → 发与关，直到 Shutdown 或要停
void runLoop(TcpInst* p) {
    // 20261031 ZJH 起来时报一次：服务端报监听地址，客户端报对端地址
    logInfo(p, p->set.bServer ? "监听 " + p->set.strBind + ':' + std::to_string(p->set.nPort) : "去连 " + p->set.strHost + ':' + std::to_string(p->set.nPort));
    bool bRun = true;   // 20261020 ZJH 没收到 Shutdown
    while (bRun && !p->bStop.load()) {  // 20261031 ZJH 没收到 Shutdown 且没要停就一直转
        pollNetwork(p);                 // 20261031 ZJH 一轮网络：select、收连接、读写
        // 20261020 ZJH 把事件队列取空（超时 0：没有就立即回）
        for (;;) {                      // 20261031 ZJH 一直取到队列空
            int nType = QUARTZ_COMM_EVENT_NONE;   // 20261020 ZJH 类型
            const char* szJson = p->pApi->waitEvent(p->pApi->pCtx, 0, &nType);  // 20261031 ZJH 取一个事件，超时 0 不等
            if (!szJson) break;                   // 20261031 ZJH 队列空了
            if (!handleEvent(p, nType, szJson)) { bRun = false; break; }        // 20261031 ZJH 收到 Shutdown：退出外层循环
        }
        expirePending(p);  // 20261031 ZJH 到期的动作回 ERR
        flushAndReap(p);   // 20261031 ZJH 发积压并关掉该关的连接
    }
    closeAll(p);           // 20261031 ZJH 退出前关掉全部套接字
}

// 20261020 ZJH 线程入口：异常不许跑出线程（跑出去 = 整个程序退出）
void runGuarded(TcpInst* p) {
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
// 函数表（入口一律接住异常：C 边界上不许漏，评审 A-M8）
// ===========================================================================
const char* pluginName() { return kName; }
const char* pluginVersion() { return kVersion; }  // 20261031 ZJH 函数表入口：返回插件版本
const char* pluginDescription() { return "TCP 文本：行协议收命令（START / STOP / PREPARE …）回 OK / ERR，按模板推结果；服务端或客户端"; }  // 20261031 ZJH 一句话说明（通讯页显示）
unsigned int pluginCapabilities() { return QUARTZ_COMM_ACCESS_MONITOR | QUARTZ_COMM_ACCESS_CONTROL; }           // 20261031 ZJH 能监视也能控制
const char* pluginParamSpecs() { return tt::paramSpecsJson(); }  // 20261031 ZJH 参数声明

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
        return quartzCommPutStr(pOut, nOutBytes, tt::validateJson(cfg).c_str());  // 20261031 ZJH 纯逻辑校验
    } catch (...) {  // 20261031 ZJH 兜底
        // 20261031 ZJH 回一条「插件内部出错」的错误消息
        return quartzCommPutStr(pOut, nOutBytes, R"({"messages":[{"level":"error","text":"校验时插件内部出错"}]})");
    }
}

void* pluginCreate() { return new (std::nothrow) TcpInst(); }  // 20261031 ZJH 函数表的 create：分配失败返回空
void pluginDestroy(void* h) { delete static_cast<TcpInst*>(h); }  // 20261031 ZJH 函数表的 destroy：删掉实例

// 20261020 ZJH 起的实际工作（外面一层接异常）
int startImpl(TcpInst* p, const char* szConfig, const QuartzCommHostApi* pApi, char* pErr, int nErrBytes) {
    std::string strErr;   // 20261020 ZJH 起不来的原因
    if (!kit::parseInstanceConfig(szConfig, &p->cfg, &strErr)) {  // 20261031 ZJH 解析宿主给的配置
        quartzCommCopyStr(pErr, nErrBytes, ("配置读不出：" + strErr).c_str());  // 20261031 ZJH 读不出：原因写进错误缓冲
        return 1;         // 20261031 ZJH 起不来
    }
    p->set = tt::settingsOf(p->cfg);  // 20261031 ZJH 从配置取出设置
    p->bControl = (pApi->nAccess & QUARTZ_COMM_ACCESS_CONTROL) != 0;  // 20261031 ZJH 访问等级里有控制位才允许发动作
    p->pApi = pApi;                   // 20261031 ZJH 记下宿主表，线程里要用
    p->nNextSerial = 1;               // 20261031 ZJH 连接序号从 1 起
    p->nNextCmd = 1;                  // 20261031 ZJH 命令序号从 1 起
    p->nNextConnectMs = 0;            // 20261031 ZJH 客户端马上去连
    p->bConnectWarned = false;        // 20261031 ZJH 连不上要重新报
    p->bStop = false;   // 20261031 ZJH 清掉上次的停止标志
    WSADATA wsa = {};   // 20261020 ZJH Winsock 2.2
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {  // 20261031 ZJH 初始化 Winsock 2.2
        quartzCommCopyStr(pErr, nErrBytes, "Winsock 起不来");  // 20261031 ZJH 原因写进错误缓冲
        p->pApi = nullptr;                        // 20261031 ZJH 起不来：不留宿主表
        return 2;  // 20261031 ZJH 起不来
    }
    p->bWsa = true;  // 20261031 ZJH 记下要配对 WSACleanup
    // 20261020 ZJH 服务端当场开监听：端口占着当场起不来（原因上页面），不在线程里才发现（取舍 C-n）
    if (p->set.bServer && !openListen(p, &strErr)) {
        quartzCommCopyStr(pErr, nErrBytes, strErr.c_str());  // 20261031 ZJH 原因写进错误缓冲
        WSACleanup();  // 20261031 ZJH 与 WSAStartup 配对
        p->bWsa = false;  // 20261031 ZJH 已清理
        p->pApi = nullptr;                 // 20261031 ZJH 起不来：不留宿主表
        return 3;         // 20261031 ZJH 起不来
    }
    p->thr = std::thread(runGuarded, p);   // 20261020 ZJH 起不了会抛 std::system_error（外面一层接）
    return 0;   // 20261020 ZJH 起了
}

// 20261031 ZJH 函数表的 start：接住异常（C 边界上不许漏）
int pluginStart(void* h, const char* szConfig, const QuartzCommHostApi* pApi, char* pErr, int nErrBytes) {
    auto* p = static_cast<TcpInst*>(h);   // 20261020 ZJH 这个实例
    try {  // 20261031 ZJH C 边界上不许漏异常
        return startImpl(p, szConfig, pApi, pErr, nErrBytes);  // 20261031 ZJH 正常路径：0 起来了，非 0 起不来
    } catch (const std::exception& e) {                        // 20261031 ZJH 标准异常：原因写进错误缓冲
        quartzCommCopyStr(pErr, nErrBytes, (std::string("起不来：") + e.what()).c_str());  // 20261031 ZJH 返回给宿主的错误文字带异常原因
    } catch (...) {  // 20261031 ZJH 其它异常
        quartzCommCopyStr(pErr, nErrBytes, "起不来：插件内部出错");  // 20261031 ZJH 返回给宿主一句通用的错误
    }
    // 20261020 ZJH 抛了：收拾掉已经开的东西
    closeAll(p);
    if (p->bWsa) WSACleanup();  // 20261031 ZJH 初始化过就配对清理
    p->bWsa = false;            // 20261031 ZJH 已清理
    p->pApi = nullptr;          // 20261031 ZJH 起不来：不留宿主表
    return 4;                   // 20261031 ZJH 起不来
}

// 20261031 ZJH 函数表的 stop：叫停、等线程退出、收尾
void pluginStop(void* h) {
    auto* p = static_cast<TcpInst*>(h);     // 20261031 ZJH 这个实例
    p->bStop = true;                        // 20261031 ZJH 通知线程退出
    if (p->thr.joinable()) p->thr.join();   // 20261020 ZJH 最多等一轮（≈ 10 ms）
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
