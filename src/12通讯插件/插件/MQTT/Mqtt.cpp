// 20261020 ZJH Q15d-P2（设计 docs/superpowers/specs/2026-10-20-quartz-q15d-mqtt-design.md R1 / R3–R7，取舍 D-a、D-c…D-w）：出厂通讯插件「MQTT」。
// 自写 MQTT 3.1.1 客户端（Winsock 非阻塞 + select，不链 Qt；编解码在 MqttCodec.h、主题与载荷在 MqttProtocol.h），照 MERLIC MQTT 插件的主题表：
// 订阅 {prefix}/action 收动作；发 retained 状态（state / mode / status/runningJobId / preparedRecipeIds / recipes / recipes/{id}/isPrepared）、结果（recipes/{id}/result 与 content/{i}/value）、错误（error 与 brief / code / message）。
// 一个插件线程：连接管理 → select 10 ms 收发 → 取空事件队列 → 动作超时 → 保活 → 把要发的排上线；网络框架同 TCP 文本插件（TCP 保活、入口接异常）。
// 20261020 ZJH Q15d 评审修正：保活按「发了 PINGREQ 等回应」判（原来按收发空闲判，连续运行时自己断线）、动作主题上的 retained 与空载荷不执行、
// 断线时只留 retained 状态（事件类的不补发）、排队里 retained 只留最新值、删掉的配方清掉 isPrepared、动作 30 s 没结论发错误、丢事件后重读状态、
// 停实例先发完 DISCONNECT 再优雅关、QoS 0 积压有软上限、连不上的原因变了再报、连上就被断开时退避并提示客户端 ID 可能重复（取舍 D-o…D-w）
#include "MqttCodec.h"
#include "MqttProtocol.h"

#include <winsock2.h>   // 20261020 ZJH 先于 windows.h（全局定义了 WIN32_LEAN_AND_MEAN）
#include <ws2tcpip.h>   // 20261020 ZJH inet_pton
#include <mstcpip.h>    // 20261020 ZJH SIO_KEEPALIVE_VALS
#include <windows.h>    // 20261020 ZJH GetTickCount64、GetComputerNameA

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <deque>
#include <exception>
#include <map>
#include <new>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace {   // 20261020 ZJH 本文件私有（只导出 CommAbi.h 的两个符号）

namespace kit = quartz::commkit;  // 20261031 ZJH 插件工具头的短别名
namespace mq = quartz::mqtt;      // 20261031 ZJH MQTT 编解码的短别名
namespace mp = quartz::mqttplugin;             // 20261031 ZJH MQTT 插件纯逻辑的短别名

constexpr const char* kName = "mqtt";          // 20261020 ZJH 插件名
constexpr const char* kVersion = "1.0.0";      // 20261020 ZJH 插件版本
constexpr int kSelectMs = 10;                  // 20261020 ZJH 一次 select 最多等多久
constexpr int kConnectTimeoutMs = 3000;        // 20261020 ZJH TCP 连接最多等多久（同 TCP 文本插件）
constexpr ULONGLONG kConnackTimeoutMs = 10000;  // 20261020 ZJH 发了 CONNECT 等 CONNACK 最多多久
constexpr std::size_t kMaxInFlight = 64;       // 20261020 ZJH QoS 1 / 2 在途窗口（取舍 D-j）
constexpr std::size_t kMaxQueued = 1024;       // 20261020 ZJH 窗口满时排着的 QoS ≥ 1 消息上限（取舍 D-j / D-p）
constexpr std::size_t kMaxOutBytes = 4 * 1024 * 1024;     // 20261020 ZJH 套接字发送积压硬上限（broker 不收：断开重连）
constexpr std::size_t kQos0SoftLimit = 1024 * 1024;       // 20261020 ZJH 积压超过这个就丢 QoS 0 的消息（不等到硬上限断线，评审 A-M8）
constexpr std::uint32_t kMaxInboundBody = 1024 * 1024;    // 20261020 ZJH 收的包体上限（防 broker 推超大包撑内存）
constexpr ULONGLONG kPendingTimeoutMs = 30000;  // 20261020 ZJH 动作等 ActionDone 最多多久（宿主队列满会丢事件，评审 A-M3）
constexpr ULONGLONG kFlapWindowMs = 3000;       // 20261020 ZJH 连上不到这么久就被断开算「闪断」（客户端 ID 撞了的典型样子，评审 A-I3）；连上超过它再断开，闪断计数清零
constexpr ULONGLONG kFlapBaseMs = 1000;         // 20261020 ZJH 闪断退避的起点（重连间隔更长就按重连间隔）
constexpr ULONGLONG kMaxBackoffMs = 30000;      // 20261020 ZJH 闪断退避的上限

// 20261020 ZJH 一条要发的消息
struct Outgoing {
    std::string strTopic;          // 20261020 ZJH 主题
    std::string strPayload;        // 20261020 ZJH 载荷
    int         nQos = 0;          // 20261020 ZJH QoS
    bool        bRetain = false;   // 20261020 ZJH retained
};

// 20261020 ZJH 一条在途的 QoS 1 / 2 消息
struct InFlight {
    std::uint16_t nId = 0;    // 20261020 ZJH 包号
    Outgoing      msg;        // 20261020 ZJH 消息
    int           nStage = 1;  // 20261020 ZJH 1 = 等 PUBACK（QoS 1）/ PUBREC（QoS 2），2 = 等 PUBCOMP（QoS 2）
};

// 20261020 ZJH 一个在等结论的动作
struct PendingAction {
    std::string strActionType;     // 20261020 ZJH MERLIC 的动作名（错误的 cause）
    ULONGLONG   nDeadlineMs = 0;   // 20261020 ZJH 等到什么时候
};

// 20261020 ZJH 连接状态
enum class Link { Idle, Connecting, WaitConnack, Up };

// 20261020 ZJH 一个实例
struct MqttInst {
    const QuartzCommHostApi* pApi = nullptr;      // 20261020 ZJH 宿主表（start 到 stop 返回之间有效）
    kit::InstanceConfig      cfg;                 // 20261020 ZJH 这一次起的配置
    mp::Settings             set;                 // 20261020 ZJH 设置
    bool                     bPublish = false;    // 20261020 ZJH 授予了监视：发状态 / 结果 / 错误（只有控制时什么都不发，取舍 D-u）
    bool                     bControl = false;    // 20261020 ZJH 授予了控制：订阅动作主题
    bool                     bWsa = false;        // 20261020 ZJH WSAStartup 过
    SOCKET                   hSock = INVALID_SOCKET;   // 20261020 ZJH 到 broker 的连接
    Link                     eLink = Link::Idle;  // 20261020 ZJH 连接状态
    ULONGLONG                nPhaseStartMs = 0;   // 20261020 ZJH 这一阶段（连接 / 等 CONNACK / 连上）从什么时候开始
    ULONGLONG                nNextConnectMs = 0;  // 20261020 ZJH 下一次去连的时刻
    ULONGLONG                nLastTxMs = 0;       // 20261020 ZJH 最近一次发出包
    ULONGLONG                nLastRxMs = 0;       // 20261020 ZJH 最近一次收到包
    bool                     bAwaitPing = false;  // 20261020 ZJH 发了 PINGREQ、还没收到任何回应（评审 A-C1）
    ULONGLONG                nPingSentMs = 0;     // 20261020 ZJH 那个 PINGREQ 什么时候发的
    std::string              strLastProblem;      // 20261020 ZJH 上一次报的连不上的原因（原因变了再报，评审 A-M9）
    int                      nFlaps = 0;          // 20261020 ZJH 连着几次「连上就被断开」
    bool                     bFlapWarned = false;  // 20261020 ZJH 闪断已经提示过
    bool                     bQos0Dropping = false;   // 20261020 ZJH 正在因积压丢 QoS 0（一段只报一次）
    std::string              strIn;               // 20261020 ZJH 收到还没成包的字节
    std::string              strOut;              // 20261020 ZJH 等着发出去的字节
    std::uint16_t            nNextPacketId = 1;   // 20261020 ZJH 下一个包号（1–65535 轮转）
    std::vector<InFlight>    vecInFlight;         // 20261020 ZJH 在途
    std::deque<Outgoing>     deqQueue;            // 20261020 ZJH 窗口满时排着的 QoS ≥ 1 消息
    std::set<std::uint16_t>  setInQos2;           // 20261020 ZJH 收到的 QoS 2 动作、等 PUBREL 的包号（去重）
    std::map<std::string, Outgoing> mapRetainWant;    // 20261020 ZJH retained 主题 → 此刻该是的消息
    std::map<std::string, std::string> mapRetainSent;  // 20261020 ZJH retained 主题 → 这一次连接里发过的载荷（值没变不重发；重连清空 = 全部重发）
    std::set<std::string>    setRecipeIds;        // 20261020 ZJH 上一次发过 isPrepared 的配方号（删掉的要清，评审 A-M2 / B-I3）
    std::map<std::string, PendingAction> mapPending;  // 20261020 ZJH userId → 在等结论的动作
    mp::OfflineResults       offline;             // 20261021 ZJH HC13-P5：断线期间攒的结果（连上后补发）
    bool                     bOfflineWarned = false;   // 20261021 ZJH 这一段断线已经提示过「先攒着」
    unsigned long long       nNextCmd = 1;        // 20261020 ZJH 下一个动作序号（userId 用）
    std::thread              thr;                 // 20261020 ZJH 插件线程
    std::atomic<bool>        bStop{false};        // 20261020 ZJH 要停
};

std::string wsaText(int nErr) { return "WSA " + std::to_string(nErr); }  // 20261031 ZJH Winsock 错误码写成「WSA 号」
// 20261031 ZJH 秒数写成简短文字（日志用）
std::string secText(double d) {
    char sz[32];  // 20261031 ZJH 格式化缓冲
    std::snprintf(sz, sizeof(sz), "%g", d);  // 20261031 ZJH 用最短的写法，如 2 或 0.5
    return sz;    // 20261031 ZJH 返回秒数文字
}
// 20261031 ZJH 写一条信息级实例日志
void logInfo(MqttInst* p, const std::string& s) { kit::hostLog(p->pApi, QUARTZ_COMM_LOG_INFO, s); }
// 20261031 ZJH 写一条警告级实例日志
void logWarn(MqttInst* p, const std::string& s) { kit::hostLog(p->pApi, QUARTZ_COMM_LOG_WARN, s); }
void logDebug(MqttInst* p, const std::string& s) { kit::hostLog(p->pApi, QUARTZ_COMM_LOG_DEBUG, s); }   // 20261020 ZJH 宿主按实例日志级别过滤

// 20261020 ZJH 本机计算机名（缺省客户端 ID 用，取舍 D-q）
std::string machineName() {
    char sz[MAX_COMPUTERNAME_LENGTH + 1] = {};  // 20261031 ZJH 计算机名缓冲（含结尾 0）
    DWORD n = static_cast<DWORD>(sizeof(sz));   // 20261031 ZJH 入参：缓冲大小，出参：名字长度
    if (!GetComputerNameA(sz, &n)) return std::string();  // 20261031 ZJH 取不到：返回空串，客户端 ID 就不带机器名
    std::string s(sz, n);                       // 20261031 ZJH 按实际长度构造
    for (char& c : s) {   // 20261020 ZJH 只留字母数字与 - _（broker 对客户端 ID 的字符有的挑）
        // 20261031 ZJH 字母、数字、减号、下划线才合规
        const bool bOk = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '-' || c == '_';
        if (!bOk) c = '_';                      // 20261031 ZJH 其余字符换成下划线
    }
    return s;  // 20261031 ZJH 返回整理过的计算机名
}

// 20261020 ZJH 非阻塞、关 Nagle、开 TCP 保活（同 TCP 文本插件）
void tune(SOCKET s) {
    u_long nOn = 1;  // 20261031 ZJH 非阻塞开关
    ioctlsocket(s, FIONBIO, &nOn);  // 20261031 ZJH 套接字设为非阻塞，配合 select
    BOOL bNoDelay = TRUE;           // 20261031 ZJH 关 Nagle 的开关
    // 20261031 ZJH 关 Nagle：小包立刻发，动作应答不攒
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&bNoDelay), static_cast<int>(sizeof(bNoDelay)));
    tcp_keepalive kaVals = {};      // 20261031 ZJH TCP 保活参数
    kaVals.onoff = 1;               // 20261031 ZJH 开启保活
    kaVals.keepalivetime = 5000;    // 20261031 ZJH 空闲 5 秒开始探测
    kaVals.keepaliveinterval = 1000;  // 20261031 ZJH 探测间隔 1 秒
    DWORD nRet = 0;                   // 20261031 ZJH 出参字节数（不用）
    // 20261031 ZJH 设置 TCP 保活，对端掉电也能较快发现
    WSAIoctl(s, SIO_KEEPALIVE_VALS, &kaVals, static_cast<DWORD>(sizeof(kaVals)), nullptr, 0, &nRet, nullptr, nullptr);
}

// 20261020 ZJH 立即关（RST）
void closeAbort(SOCKET s) {
    if (s == INVALID_SOCKET) return;  // 20261031 ZJH 无效套接字：不用关
    linger lingerAbort = {1, 0};      // 20261031 ZJH 开 linger、超时 0：关时直接发 RST
    // 20261031 ZJH 设 linger 让 closesocket 立即丢弃积压
    setsockopt(s, SOL_SOCKET, SO_LINGER, reinterpret_cast<const char*>(&lingerAbort), static_cast<int>(sizeof(lingerAbort)));
    closesocket(s);                   // 20261031 ZJH 关闭套接字
}

// ===========================================================================
// 20261020 ZJH 发
// ===========================================================================
// 20261020 ZJH 一个包排上线
void wire(MqttInst* p, const std::string& strPacket) {
    p->strOut += strPacket;  // 20261031 ZJH 追加到发送积压
    p->nLastTxMs = GetTickCount64();  // 20261031 ZJH 记最近一次发出包的时刻（保活用）
}

// 20261020 ZJH 下一个包号（跳过 0、跳过还在途的）
std::uint16_t nextId(MqttInst* p) {
    for (int k = 0; k < 65536; ++k) {  // 20261031 ZJH 最多绕一圈包号空间
        const std::uint16_t n = p->nNextPacketId;  // 20261031 ZJH 候选包号
        p->nNextPacketId = static_cast<std::uint16_t>(n == 65535 ? 1 : n + 1);  // 20261031 ZJH 推进到下一个号，65535 后回到 1
        bool bBusy = false;   // 20261020 ZJH 这个号还在途
        for (const InFlight& f : p->vecInFlight) bBusy = bBusy || f.nId == n;   // 20261031 ZJH 在在途表里找这个号
        if (!bBusy) return n;  // 20261031 ZJH 没在途：用它
    }
    return 1;   // 20261020 ZJH 到不了（在途上限 64）
}

// 20261020 ZJH 排一条 QoS ≥ 1 的消息（窗口满时用）：retained 的同主题只留最新值；满了先丢最旧的非 retained（取舍 D-p，评审 A-I1 / B-I2）
void enqueue(MqttInst* p, Outgoing msg) {
    if (msg.bRetain) {   // 20261020 ZJH 同主题旧值作废（状态只要最新的）
        p->deqQueue.erase(std::remove_if(p->deqQueue.begin(), p->deqQueue.end(), [&msg](const Outgoing& m) { return m.bRetain && m.strTopic == msg.strTopic; }),  // 20261031 ZJH 删掉队列里同主题的旧 retained
                          p->deqQueue.end());
    }
    if (p->deqQueue.size() >= kMaxQueued) {                      // 20261031 ZJH 排队已满
        auto it = std::find_if(p->deqQueue.begin(), p->deqQueue.end(), [](const Outgoing& m) { return !m.bRetain; });   // 20261020 ZJH 最旧的非 retained
        if (it == p->deqQueue.end()) it = p->deqQueue.begin();   // 20261020 ZJH 全是 retained（不该有：主题数有限）
        // 20261031 ZJH 告警并说出丢掉的是哪个主题
        logWarn(p, "待发消息排满了（" + std::to_string(kMaxQueued) + " 条）：丢掉最旧的一条（" + it->strTopic + "）");
        if (it->bRetain) p->mapRetainSent.erase(it->strTopic);   // 20261020 ZJH 丢的是状态：记成没发过，下次照发
        p->deqQueue.erase(it);  // 20261031 ZJH 丢掉这一条
    }
    p->deqQueue.push_back(std::move(msg));                       // 20261031 ZJH 新消息排到队尾
}

// 20261020 ZJH 发一条消息。没连上：只有 retained 留着（连上整批发），事件类的直接丢（照 MERLIC：结果 / 错误只给当时的订阅者；取舍 D-o）；
// 连上了：QoS 0 直接上线（积压过了软上限就丢），QoS ≥ 1 窗口有空就上线、没空排队
void publish(MqttInst* p, Outgoing msg) {
    if (!p->bPublish) return;   // 20261020 ZJH 只有控制权限：什么都不发（取舍 D-u）
    if (p->eLink != Link::Up) return;   // 20261020 ZJH retained 的在 mapRetainWant 里，连上整批发
    msg.strPayload = mp::formatJson(msg.strPayload, p->set);  // 20261031 ZJH 按设置决定紧凑还是缩进
    logDebug(p, "发布 " + msg.strTopic + "（" + std::to_string(msg.strPayload.size()) + " 字节，QoS " + std::to_string(msg.nQos) + (msg.bRetain ? "，retained）" : "）"));   // 20261020 ZJH 评审 B-M5
    if (msg.nQos == 0) {                // 20261031 ZJH QoS 0：不需应答
        // 20261021 ZJH HC13-P5（评审 A-I5 c）：积压过了软上限时，结果整条进补发缓冲（开了补发时），不丢——等积压降下去由 pumpOffline 按序发
        if (p->strOut.size() > kQos0SoftLimit && mp::isResultTopic(msg.strTopic) && p->offline.push(msg.strTopic, msg.strPayload)) return;
        if (p->strOut.size() > kQos0SoftLimit) {   // 20261020 ZJH broker 收得慢：丢 QoS 0，不等硬上限断线（评审 A-M8）
            // 20261031 ZJH 只在刚开始丢时报一次
            if (!p->bQos0Dropping) logWarn(p, "broker 收得慢（积压超过 1 MiB）：QoS 0 的消息先丢掉");
            p->bQos0Dropping = true;               // 20261031 ZJH 记下正在丢
            if (msg.bRetain) p->mapRetainSent.erase(msg.strTopic);   // 20261020 ZJH 丢的是状态：下次照发
            return;  // 20261031 ZJH 这条丢掉
        }
        p->bQos0Dropping = false;  // 20261031 ZJH 积压降下来了：解除丢弃状态
        wire(p, mq::encodePublish(msg.strTopic, msg.strPayload, 0, msg.bRetain, false, 0));  // 20261031 ZJH 直接编码排上线
        return;                    // 20261031 ZJH QoS 0 发完
    }
    if (p->vecInFlight.size() < kMaxInFlight && p->deqQueue.empty()) {   // 20261020 ZJH 窗口有空、前面没排着的（保次序）
        InFlight f;                // 20261031 ZJH 新的在途记录
        f.msg = std::move(msg);    // 20261031 ZJH 消息挪进在途
        f.nId = nextId(p);         // 20261031 ZJH 分配包号
        // 20261031 ZJH 编码 PUBLISH 排上线
        wire(p, mq::encodePublish(f.msg.strTopic, f.msg.strPayload, f.msg.nQos, f.msg.bRetain, false, f.nId));
        p->vecInFlight.push_back(std::move(f));  // 20261031 ZJH 记入在途，等应答
        return;                    // 20261031 ZJH 上线完毕
    }
    enqueue(p, std::move(msg));    // 20261031 ZJH 窗口满或前面有排队：排队
}

// 20261020 ZJH 窗口腾出空来：把排着的按次序送上线
void pumpQueue(MqttInst* p) {
    if (p->eLink != Link::Up) return;  // 20261031 ZJH 没连上：不送
    while (!p->deqQueue.empty() && p->vecInFlight.size() < kMaxInFlight) {  // 20261031 ZJH 有排队且窗口有空就继续送
        InFlight f;   // 20261020 ZJH 新的在途
        f.msg = std::move(p->deqQueue.front());  // 20261031 ZJH 取最早排着的消息
        p->deqQueue.pop_front();                 // 20261031 ZJH 移出队列
        f.nId = nextId(p);                       // 20261031 ZJH 分配包号
        f.nStage = 1;  // 20261031 ZJH 从第一阶段起等应答
        // 20261031 ZJH 编码 PUBLISH 排上线
        wire(p, mq::encodePublish(f.msg.strTopic, f.msg.strPayload, f.msg.nQos, f.msg.bRetain, false, f.nId));
        p->vecInFlight.push_back(std::move(f));  // 20261031 ZJH 记入在途
    }
}

// 20261020 ZJH retained 主题：记下「此刻该是什么」，与这一次连接里发过的不同才发（取舍 D-c）
void setRetained(MqttInst* p, const std::string& strSub, const std::string& strPayload, int nQos) {
    Outgoing m;   // 20261020 ZJH 消息
    m.strTopic = mp::topicOf(p->set, strSub);  // 20261031 ZJH 拼出完整主题
    m.strPayload = strPayload;                 // 20261031 ZJH 载荷
    m.nQos = nQos;                      // 20261031 ZJH QoS
    m.bRetain = true;                   // 20261031 ZJH 状态类一律 retained
    p->mapRetainWant[m.strTopic] = m;   // 20261031 ZJH 记下该是什么，断线重连时整批发
    if (p->eLink != Link::Up) return;   // 20261020 ZJH 没连上：连上时整批发
    const auto it = p->mapRetainSent.find(m.strTopic);                      // 20261031 ZJH 查这一次连接里发过的值
    if (it != p->mapRetainSent.end() && it->second == strPayload) return;   // 20261020 ZJH 值没变
    p->mapRetainSent[m.strTopic] = strPayload;  // 20261031 ZJH 记下这次发的值
    publish(p, m);  // 20261031 ZJH 发出去
}

// 20261020 ZJH 清一个 retained 主题：「该是」零字节（MQTT 的规矩：零字节的 retained = broker 删掉这个主题留着的消息；评审 A-M2 / B-I3）。
// 照常记在 mapRetainWant 里：断线时删的连上照样清，配方又加回来时 setRetained 直接盖掉（取舍 D-r）
void clearRetained(MqttInst* p, const std::string& strSub, int nQos) { setRetained(p, strSub, std::string(), nQos); }

// ===========================================================================
// 20261020 ZJH 状态、配方、结果、错误
// ===========================================================================
// 20261020 ZJH 按宿主此刻的状态刷几个状态主题
void refreshStatus(MqttInst* p) {
    kit::JsonValue objStatus;   // 20261020 ZJH 状态快照
    // 20261031 ZJH 取宿主状态快照，取不到或不是对象就不刷
    if (!kit::parseJson(kit::hostStatus(p->pApi), &objStatus) || !objStatus.isObject()) return;
    const mp::StatusTopics topics = mp::statusTopics(objStatus);  // 20261031 ZJH 算出几个状态主题的载荷
    setRetained(p, "state", topics.strState, p->set.nQosStatus);  // 20261031 ZJH 当前状态
    setRetained(p, "mode", topics.strMode, p->set.nQosStatus);    // 20261031 ZJH 当前模式
    setRetained(p, "status/runningJobId", topics.strRunningJobId, p->set.nQosStatus);  // 20261031 ZJH 正在跑的作业号
    setRetained(p, "preparedRecipeIds", topics.strPreparedIds, p->set.nQosStatus);     // 20261031 ZJH 准备着的配方号
}

// 20261020 ZJH 按宿主此刻的配方表刷配方主题（「发布配方数据」开时）；删掉的配方清掉它的 isPrepared
void refreshRecipes(MqttInst* p) {
    if (!p->set.bPublishRecipes) return;                     // 20261031 ZJH 没开发布配方：不刷
    kit::JsonValue arrRecipes;   // 20261020 ZJH 配方表
    // 20261031 ZJH 取宿主配方表，取不到或不是数组就不刷
    if (!kit::parseJson(kit::hostRecipes(p->pApi), &arrRecipes) || !arrRecipes.isArray()) return;
    std::vector<std::pair<std::string, bool>> vecPrepared;   // 20261020 ZJH (配方号, 准备着没有)
    // 20261031 ZJH 发配方列表，同时得出每个配方准备没准备
    setRetained(p, "recipes", mp::recipesPayload(arrRecipes, &vecPrepared), p->set.nQosRecipes);
    std::set<std::string> setNow;   // 20261020 ZJH 此刻有的配方号
    for (const auto& pr : vecPrepared) {                     // 20261031 ZJH 逐个配方
        setNow.insert(pr.first);    // 20261031 ZJH 记下此刻存在
        // 20261031 ZJH 每个配方的 isPrepared 主题
        setRetained(p, "recipes/" + pr.first + "/isPrepared", pr.second ? "true" : "false", p->set.nQosRecipes);
    }
    for (const std::string& strGone : p->setRecipeIds) {  // 20261031 ZJH 上一次发过的配方号
        // 20261031 ZJH 此刻已经没有的：清掉它的 isPrepared
        if (setNow.count(strGone) == 0) clearRetained(p, "recipes/" + strGone + "/isPrepared", p->set.nQosRecipes);
    }
    p->setRecipeIds = std::move(setNow);                  // 20261031 ZJH 换成此刻的配方号集合
}

// 20261020 ZJH 发一条错误（「发布错误」开时）：error 与 brief / code / message 子主题，不 retained
void publishError(MqttInst* p, long long nCode, const std::string& strCause, const std::string& strWhy) {
    if (!p->set.bPublishErrors) return;  // 20261031 ZJH 没开发布错误：不发
    const std::string strBody = mp::errorPayload(nCode, strCause, strWhy);   // 20261020 ZJH error.json
    kit::JsonValue objError;             // 20261031 ZJH 错误对象（拆子主题用）
    kit::parseJson(strBody, &objError);  // 20261031 ZJH 解析刚拼出的错误载荷
    const int nQos = p->set.nQosErrors;  // 20261031 ZJH 错误的 QoS
    publish(p, Outgoing{mp::topicOf(p->set, "error"), strBody, nQos, false});  // 20261031 ZJH 整条错误
    // 20261031 ZJH 一句话原因子主题
    publish(p, Outgoing{mp::topicOf(p->set, "error/brief"), kit::jsonQuote(objError["brief"].toStr()), nQos, false});
    // 20261031 ZJH 错误码子主题
    publish(p, Outgoing{mp::topicOf(p->set, "error/code"), std::to_string(objError["code"].toInt(0)), nQos, false});
    // 20261031 ZJH 完整原因子主题
    publish(p, Outgoing{mp::topicOf(p->set, "error/message"), kit::jsonQuote(strWhy), nQos, false});
}

// 20261020 ZJH 发一条结果（「发布结果」开时）：result 与每个值的 content/{i}/value，不 retained
void publishResult(MqttInst* p, const kit::JsonValue& rec) {
    if (!p->set.bPublishResults) return;  // 20261031 ZJH 没开发布结果：不发
    const mp::ResultTopics topics = mp::resultTopics(rec);               // 20261031 ZJH 算出结果整条与每个值的主题和载荷
    const std::string strBase = "recipes/" + topics.strRecipeId + "/";   // 20261020 ZJH 相对前缀
    // 20261021 ZJH HC13-P5（设计 R5-3）：没连上时结果整条先攒着（有上限、满了丢最旧），连上后按先后补发；当前值主题不攒（补了只是闪一遍旧值）
    if (p->bPublish && p->eLink != Link::Up) {  // 20261031 ZJH 授予了监视但没连上
        // 20261031 ZJH 攒进补发缓冲，第一次攒时提示一次
        if (p->offline.push(mp::topicOf(p->set, strBase + "result"), topics.strResult) && !p->bOfflineWarned) {
            // 20261031 ZJH 说明上限与补发安排
            logWarn(p, "和 broker 没连上：结果先攒着（最多 " + std::to_string(p->offline.nCap) + " 条），连上后补发");
            p->bOfflineWarned = true;   // 20261021 ZJH 这一段断线只说一次
        }
        return;  // 20261031 ZJH 没连上：当前值主题不攒也不发
    }
    // 20261021 ZJH 评审 A-I5 a / B-I8：连上了但积压还没补完——新结果排到积压尾（直接发就插到了旧积压前面，乱序）；当前值主题照常（它本来就只要最新）
    if (p->bPublish && !p->offline.deq.empty()) {  // 20261031 ZJH 连着但补发缓冲还有积压
        p->offline.push(mp::topicOf(p->set, strBase + "result"), topics.strResult);  // 20261031 ZJH 新结果排到积压尾，由补发按序发
        // 20261031 ZJH 每个值的当前值主题照常发
        for (const auto& prValue : topics.vecValues) publish(p, Outgoing{mp::topicOf(p->set, strBase + prValue.first), prValue.second, p->set.nQosResults, false});
        return;  // 20261031 ZJH 结果整条已排进积压
    }
    // 20261031 ZJH 正常情况：发结果整条
    publish(p, Outgoing{mp::topicOf(p->set, strBase + "result"), topics.strResult, p->set.nQosResults, false});
    // 20261031 ZJH 再发每个值的当前值主题
    for (const auto& prValue : topics.vecValues) publish(p, Outgoing{mp::topicOf(p->set, strBase + prValue.first), prValue.second, p->set.nQosResults, false});
}

// ===========================================================================
// 20261020 ZJH 收
// ===========================================================================
// 20261020 ZJH 收到一条动作（{prefix}/action 的 PUBLISH）
void handleAction(MqttInst* p, const mq::PublishInfo& pub) {
    // 20261020 ZJH retained 的动作不执行：那是 broker 留着的旧消息，每次重新订阅都会再来一遍（评审 A-I2：几小时后自己开跑 / 复位；取舍 D-s）。
    // 标准 [MQTT-3.3.1-8/9]：实时转发的消息 RETAIN 位一律是 0，所以按位丢不会误伤
    if (pub.bRetain) {
        // 20261031 ZJH 告警并说明怎么在 broker 上清掉
        logWarn(p, "动作主题上有一条 retained 消息：不执行（请在 broker 上清掉它：往 " + mp::topicOf(p->set, "action") + " 发一条零字节的 retained）");
        return;  // 20261031 ZJH 不执行
    }
    if (pub.strPayload.empty()) return;   // 20261020 ZJH 零字节（别人在清 retained）：不是动作
    const std::string strUserId = "mqtt:" + std::to_string(p->nNextCmd++);   // 20261020 ZJH ActionDone 对回来用
    const mp::ActionParse parse = mp::parseAction(pub.strPayload, strUserId);           // 20261031 ZJH MERLIC 动作 JSON 译成宿主动作 JSON
    if (!parse.bOk) {                     // 20261031 ZJH 插件这一层就拒了
        publishError(p, mp::kErrActionRejected, parse.strActionType, parse.strError);   // 20261020 ZJH 插件没执行（评审 A-M6：不再发 0）
        logWarn(p, "动作没执行：" + parse.strError);  // 20261031 ZJH 本地日志也记一笔原因
        return;                   // 20261031 ZJH 不交宿主
    }
    unsigned int nActionId = 0;   // 20261020 ZJH 动作号（按 userId 对）
    char szErr[512] = {};         // 20261031 ZJH 宿主拒绝时的原因
    // 20261031 ZJH 把动作交给宿主排队
    const int nRc = p->pApi->queueAction(p->pApi->pCtx, parse.strHostJson.c_str(), &nActionId, szErr, static_cast<int>(sizeof(szErr)));
    if (nRc != 0) {               // 20261031 ZJH 宿主当场拒
        publishError(p, mp::kErrHostRefusedBase + nRc, parse.strActionType, szErr);   // 20261020 ZJH 宿主当场拒：0x2D10 + 返回码 1–5（评审 A-M6）
        return;                   // 20261031 ZJH 不记在等
    }
    // 20261031 ZJH 记下在等结论，超时就发错误
    p->mapPending[strUserId] = PendingAction{parse.strActionType, GetTickCount64() + kPendingTimeoutMs};
}

// 20261020 ZJH 动作等太久（ActionDone 被宿主丢了）：发错误、不再等（评审 A-M3）
void expirePending(MqttInst* p) {
    const ULONGLONG nNow = GetTickCount64();  // 20261031 ZJH 此刻
    for (auto it = p->mapPending.begin(); it != p->mapPending.end();) {  // 20261031 ZJH 逐个看在等的动作，边看边删
        if (nNow < it->second.nDeadlineMs) { ++it; continue; }           // 20261031 ZJH 还没到期：看下一个
        // 20261031 ZJH 到期：发「等不到结论」的错误
        publishError(p, mp::kErrNoAnswer, it->second.strActionType, "动作等不到结论（事件可能因队列满被丢）");
        // 20261031 ZJH 写一条警告
        logWarn(p, "动作 " + it->second.strActionType + " 等不到结论：发了错误");
        it = p->mapPending.erase(it);  // 20261031 ZJH 删掉并取下一个
    }
}

// 20261020 ZJH 报连不上 / 断开的原因：原因变了才报（评审 A-M9：原来第一次之后全吞，先是网络不通、后来变成认证失败也看不到）
void reportProblem(MqttInst* p, const std::string& strWhy) {
    if (strWhy == p->strLastProblem) return;  // 20261031 ZJH 原因没变：不再报
    p->strLastProblem = strWhy;               // 20261031 ZJH 记下这次的原因
    // 20261031 ZJH 报原因并说明多久重试
    logWarn(p, "连不上 broker " + p->set.strHost + ':' + std::to_string(p->set.nPort) + "：" + strWhy + "（每 " + secText(p->set.dReconnectSec) + " 秒重试）");
}

// 20261020 ZJH 断开：关套接字；事件类的在途与排队消息丢掉（取舍 D-o：clean session，结果 / 错误只给当时的订阅者），retained 连上时按此刻的值整批发
void dropLink(MqttInst* p, const std::string& strWhy) {
    const ULONGLONG nNow = GetTickCount64();  // 20261031 ZJH 此刻
    if (p->hSock != INVALID_SOCKET) closeAbort(p->hSock);  // 20261031 ZJH 有套接字就立即关（RST）
    p->hSock = INVALID_SOCKET;                // 20261031 ZJH 标为无套接字
    if (p->eLink == Link::Up) {               // 20261031 ZJH 之前是连上的：报断开
        logWarn(p, "和 broker 断开：" + strWhy);  // 20261031 ZJH 告警断开原因
        // 20261020 ZJH 连上没多久就被断开：多半是客户端 ID 与别的客户端重复（broker 踢旧连接）——连着几次就退避、提示一次（评审 A-I3）
        if (nNow - p->nPhaseStartMs < kFlapWindowMs) {  // 20261031 ZJH 连上不到闪断窗口就断了
            ++p->nFlaps;                      // 20261031 ZJH 闪断计数加一
            if (p->nFlaps >= 3 && !p->bFlapWarned) {    // 20261031 ZJH 连着 3 次起提示一次
                // 20261031 ZJH 提示客户端 ID 可能重复
                logWarn(p, "连上就被断开、已经 " + std::to_string(p->nFlaps) + " 次：可能有别的客户端用了同一个客户端 ID（" + p->set.strClientId + "）");
                p->bFlapWarned = true;                  // 20261031 ZJH 记下已提示
            }
        } else {                     // 20261031 ZJH 连上够久才断：不算闪断
            p->nFlaps = 0;           // 20261031 ZJH 闪断计数清零
        }
        p->strLastProblem.clear();   // 20261020 ZJH 连上过：下一次连不上照报
    } else {  // 20261031 ZJH 之前还没连上：按连不上报
        reportProblem(p, strWhy);    // 20261031 ZJH 原因变了才报
    }
    // 20261020 ZJH 下一次去连：平时按重连间隔；连着闪断 3 次起从 1 s（或重连间隔）开始翻倍退避、到 30 s 为止（重连间隔本来就更长的不缩短）
    const ULONGLONG nReconnectMs = static_cast<ULONGLONG>(p->set.dReconnectSec * 1000.0);   // 20261020 ZJH 设置的重连间隔
    ULONGLONG nWait = nReconnectMs;   // 20261020 ZJH 这一次等多久
    if (p->nFlaps >= 3) {             // 20261031 ZJH 连着闪断 3 次起退避
        nWait = std::max(nReconnectMs, kFlapBaseMs);  // 20261031 ZJH 起点：重连间隔与 1 秒取大
        for (int k = 3; k < p->nFlaps && nWait < kMaxBackoffMs; ++k) nWait *= 2;  // 20261031 ZJH 每多一次闪断翻一倍，到上限为止
        nWait = std::max(nReconnectMs, std::min(nWait, kMaxBackoffMs));           // 20261031 ZJH 钳到上限，但不短于重连间隔
    }
    p->nNextConnectMs = nNow + nWait;  // 20261031 ZJH 下一次去连的时刻
    p->eLink = Link::Idle;             // 20261031 ZJH 回到空闲，等下次连接
    p->bAwaitPing = false;             // 20261031 ZJH 不再等 PINGREQ 回应
    p->strIn.clear();                  // 20261031 ZJH 丢掉半个包
    p->strOut.clear();                 // 20261031 ZJH 丢掉发送积压
    // 20261021 ZJH HC13-P5（设计 R5-3）：在途 / 排队里没确认送达的**结果整条**挪进补发缓冲（连上后重发：QoS ≥ 1 的可能重复一次，按结果号去重），
    // 其余（错误、当前值）照旧不补。按原先后：在途的比排队的早
    std::size_t nLost = 0;   // 20261021 ZJH 不补发的条数
    // 20261021 ZJH 评审 A-I5 b：这批比补发缓冲里剩下的都早（补发进行到一半又断线时缓冲里还有更晚的）——按原先后插到最前：逆序 pushFront。
    // 先在途（更早）、后排队；排队的先从尾往前插，再插在途的
    for (auto it = p->deqQueue.rbegin(); it != p->deqQueue.rend(); ++it) {
        if (!it->bRetain && !(mp::isResultTopic(it->strTopic) && p->offline.pushFront(it->strTopic, it->strPayload))) ++nLost;  // 20261031 ZJH 非 retained 的：结果整条挪进补发缓冲，其余与挪不进的计为不补发
    }
    for (auto it = p->vecInFlight.rbegin(); it != p->vecInFlight.rend(); ++it) {  // 20261031 ZJH 再从尾往前处理在途的
        // 20261031 ZJH 非 retained 的：结果整条挪进补发缓冲，其余与挪不进的计为不补发
        if (!it->msg.bRetain && !(mp::isResultTopic(it->msg.strTopic) && p->offline.pushFront(it->msg.strTopic, it->msg.strPayload))) ++nLost;
    }
    // 20261031 ZJH 有丢失的就告警
    if (nLost > 0) logWarn(p, "断线时还有 " + std::to_string(nLost) + " 条结果 / 错误没确认送达：不补发");
    // 20261031 ZJH 有待补发的就提示
    if (!p->offline.deq.empty()) logWarn(p, "断线：" + std::to_string(p->offline.deq.size()) + " 条结果没确认送达，连上后补发");
    p->vecInFlight.clear();   // 20261020 ZJH 在途的结果 / 错误不补发（取舍 D-o）。20261021 ZJH HC13-P5：结果整条已挪进补发缓冲
    p->deqQueue.clear();     // 20261020 ZJH retained 的不必留：连上按 mapRetainWant 整批发
    p->setInQos2.clear();    // 20261031 ZJH 收到的 QoS 2 去重表作废（新连接重新计）
    p->mapRetainSent.clear();  // 20261031 ZJH 清空已发记录：连上后 retained 全部重发
}

// 20261020 ZJH 连上了（CONNACK 0）：订阅动作、整批发 retained
void onConnected(MqttInst* p) {
    p->eLink = Link::Up;  // 20261031 ZJH 标为已连上
    p->nPhaseStartMs = GetTickCount64();  // 20261031 ZJH 记连上的时刻（闪断判断用）
    p->strLastProblem.clear();            // 20261031 ZJH 连上了：之后连不上照报
    if (p->nFlaps == 0) p->bFlapWarned = false;  // 20261031 ZJH 不在闪断中：下次闪断可再提示
    // 20261031 ZJH 记连上 broker 的日志
    logInfo(p, "连上 broker " + p->set.strHost + ':' + std::to_string(p->set.nPort) + "（客户端 ID " + p->set.strClientId + "）");
    if (p->bControl) wire(p, mq::encodeSubscribe(nextId(p), mp::topicOf(p->set, "action"), 1));   // 20261020 ZJH 动作按 QoS 1 订阅（取舍 D-i）
    for (const auto& kv : p->mapRetainWant) {    // 20261031 ZJH 逐个 retained 主题
        p->mapRetainSent[kv.first] = kv.second.strPayload;  // 20261031 ZJH 记为本次连接已发
        publish(p, kv.second);                   // 20261031 ZJH 发出去
    }
    // 20261021 ZJH HC13-P5：断线期间攒的结果从下一拍起分批补发（pumpOffline：积压小了才发，不一下子顶到 QoS 0 的软上限被丢）
    if (!p->offline.deq.empty()) logInfo(p, "补发断线期间的结果 " + std::to_string(p->offline.deq.size()) + " 条");
    if (p->offline.nDropped > 0) {  // 20261031 ZJH 断线期间有丢掉的结果
        // 20261031 ZJH 告警丢了几条
        logWarn(p, "断线期间结果超过补发上限：最旧的 " + std::to_string(p->offline.nDropped) + " 条没能留住");
        p->offline.nDropped = 0;    // 20261031 ZJH 计数清零
    }
    p->bOfflineWarned = false;   // 20261021 ZJH 下一段断线再提示
}

// 20261021 ZJH HC13-P5：补发断线期间攒的结果——连着、套接字积压不到 QoS 0 软上限的一半、QoS ≥ 1 窗口前面没排队时才发一批（每拍最多 50 条）
void pumpOffline(MqttInst* p) {
    if (p->eLink != Link::Up || p->offline.deq.empty()) return;       // 20261031 ZJH 没连上或没有待补发：不做
    for (int k = 0; k < 50 && !p->offline.deq.empty(); ++k) {         // 20261031 ZJH 每拍最多补 50 条
        if (p->strOut.size() > kQos0SoftLimit / 2) return;            // 20261021 ZJH broker 收得慢：下一拍再发
        if (p->set.nQosResults > 0 && !p->deqQueue.empty()) return;   // 20261021 ZJH QoS ≥ 1：窗口满着、前面还排着，先等它们（保次序）
        auto pr = p->offline.popFront();   // 20261021 ZJH 最早的一条（字节数一并扣）
        // 20261031 ZJH 按结果的 QoS 发出去
        publish(p, Outgoing{std::move(pr.first), std::move(pr.second), p->set.nQosResults, false});
    }
}

// 20261020 ZJH 处理一个收到的包；返回假 = 协议错（要断开）
bool handlePacket(MqttInst* p, const mq::Packet& pk) {
    p->bAwaitPing = false;   // 20261020 ZJH 收到任何包都说明 broker 活着（评审 A-C1）
    switch (pk.eType) {      // 20261031 ZJH 按包类型分派
        case mq::PacketType::Connack: {  // 20261031 ZJH CONNACK：连接应答
            bool bSession = false;       // 20261031 ZJH session present（不用）
            std::uint8_t nRc = 0;        // 20261031 ZJH 返回码
            // 20261031 ZJH 不在等 CONNACK 或包坏：协议错
            if (p->eLink != Link::WaitConnack || !mq::parseConnack(pk, &bSession, &nRc)) return false;
            if (nRc != 0) {              // 20261031 ZJH 返回码非 0：broker 拒绝
                // 20261031 ZJH 断开并报拒绝原因
                dropLink(p, std::string("broker 拒绝：") + mq::connackText(nRc) + "（" + std::to_string(nRc) + "）");
                return true;             // 20261031 ZJH 不算协议错
            }
            onConnected(p);              // 20261031 ZJH 连上了：订阅、发 retained
            return true;                 // 20261031 ZJH 处理完
        }
        case mq::PacketType::Suback: {   // 20261031 ZJH SUBACK：订阅应答
            std::uint16_t nId = 0;       // 20261031 ZJH 包号
            std::vector<std::uint8_t> vecCodes;  // 20261031 ZJH 每个主题的返回码
            if (!mq::parseSuback(pk, &nId, &vecCodes)) return false;  // 20261031 ZJH 包坏：协议错
            // 20261031 ZJH 订阅被拒：收不到动作，告警
            if (!vecCodes.empty() && vecCodes[0] == 0x80u) logWarn(p, "broker 拒绝订阅 " + mp::topicOf(p->set, "action") + "：收不到动作");
            return true;             // 20261031 ZJH 处理完
        }
        case mq::PacketType::Publish: {  // 20261031 ZJH PUBLISH：broker 转来的动作
            mq::PublishInfo pubIn;   // 20261020 ZJH 收到的消息
            if (!mq::parsePublish(pk, &pubIn)) return false;  // 20261031 ZJH 包坏：协议错
            bool bExecute = true;   // 20261020 ZJH 要不要执行（QoS 2 重发的不再执行）
            // 20261031 ZJH QoS 1：回 PUBACK
            if (pubIn.nQos == 1) wire(p, mq::encodeAck(mq::PacketType::Puback, pubIn.nPacketId));
            if (pubIn.nQos == 2) {  // 20261031 ZJH QoS 2：回 PUBREC，等 PUBREL
                bExecute = p->setInQos2.insert(pubIn.nPacketId).second;   // 20261020 ZJH 已在等 PUBREL 的：重发，不再执行
                wire(p, mq::encodeAck(mq::PacketType::Pubrec, pubIn.nPacketId));  // 20261031 ZJH 回 PUBREC
            }
            // 20261031 ZJH 是动作主题且有控制权限才执行
            if (bExecute && p->bControl && pubIn.strTopic == mp::topicOf(p->set, "action")) handleAction(p, pubIn);
            return true;  // 20261031 ZJH 处理完
        }
        case mq::PacketType::Pubrel: {  // 20261031 ZJH PUBREL：QoS 2 收方第二步
            std::uint16_t nId = 0;      // 20261031 ZJH 包号
            if (!mq::parseAckId(pk, &nId)) return false;  // 20261031 ZJH 包坏：协议错
            p->setInQos2.erase(nId);                      // 20261031 ZJH 这个包号的 QoS 2 流程结束，去重表删掉
            wire(p, mq::encodeAck(mq::PacketType::Pubcomp, nId));  // 20261031 ZJH 回 PUBCOMP
            return true;  // 20261031 ZJH 处理完
        }
        case mq::PacketType::Puback:  // 20261031 ZJH PUBACK：QoS 1 发完
        case mq::PacketType::Pubrec:  // 20261031 ZJH PUBREC：QoS 2 第一步应答
        case mq::PacketType::Pubcomp: {  // 20261031 ZJH PUBCOMP：QoS 2 完成
            std::uint16_t nId = 0;       // 20261031 ZJH 包号
            if (!mq::parseAckId(pk, &nId)) return false;  // 20261031 ZJH 包坏：协议错
            // 20261031 ZJH 在在途表里找这个包号
            for (auto itFlight = p->vecInFlight.begin(); itFlight != p->vecInFlight.end(); ++itFlight) {
                if (itFlight->nId != nId) continue;       // 20261031 ZJH 不是这一条：看下一条
                if (pk.eType == mq::PacketType::Pubrec && itFlight->msg.nQos == 2) {   // 20261020 ZJH QoS 2 第一步：回 PUBREL、等 PUBCOMP
                    itFlight->nStage = 2;                 // 20261031 ZJH 进第二阶段：等 PUBCOMP
                    wire(p, mq::encodeAck(mq::PacketType::Pubrel, nId));               // 20261031 ZJH 回 PUBREL
                } else {  // 20261031 ZJH PUBACK 或 PUBCOMP
                    p->vecInFlight.erase(itFlight);   // 20261020 ZJH 做完了
                }
                break;
            }
            return true;         // 20261031 ZJH 找不到的包号也不当错
        }
        case mq::PacketType::Pingresp: return true;  // 20261031 ZJH PINGRESP：已在开头记过活着
        default: return false;   // 20261020 ZJH 客户端不该收到的包
    }
}

// ===========================================================================
// 20261020 ZJH 连接
// ===========================================================================
// 20261020 ZJH 该连了就发起一次非阻塞连接
void maybeConnect(MqttInst* p) {
    if (p->eLink != Link::Idle) return;  // 20261031 ZJH 不在空闲：已在连或已连上
    const ULONGLONG nNow = GetTickCount64();  // 20261031 ZJH 此刻
    if (nNow < p->nNextConnectMs) return;     // 20261031 ZJH 还没到下次去连的时刻
    p->nNextConnectMs = nNow + static_cast<ULONGLONG>(p->set.dReconnectSec * 1000.0);   // 20261020 ZJH 这一次失败了的下一次（dropLink 会按闪断退避改它）
    SOCKET hNew = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);  // 20261031 ZJH 新建 TCP 套接字
    if (hNew == INVALID_SOCKET) return;                       // 20261031 ZJH 建不了：下次再试
    tune(hNew);  // 20261031 ZJH 非阻塞、关 Nagle、开保活
    sockaddr_in addr = {};  // 20261031 ZJH broker 地址
    addr.sin_family = AF_INET;  // 20261031 ZJH IPv4
    addr.sin_port = htons(static_cast<u_short>(p->set.nPort));  // 20261031 ZJH 端口，网络字节序
    const std::string strHost = p->set.strHost == "localhost" ? std::string("127.0.0.1") : p->set.strHost;   // 20261020 ZJH 不解析主机名
    if (inet_pton(AF_INET, strHost.c_str(), &addr.sin_addr) != 1) {  // 20261031 ZJH 地址转换失败
        closesocket(hNew);  // 20261031 ZJH 关掉刚建的套接字
        reportProblem(p, "broker 地址不对：" + p->set.strHost);           // 20261031 ZJH 报地址不对
        return;             // 20261031 ZJH 不去连
    }
    // 20261031 ZJH 发起非阻塞连接
    const int nRc = connect(hNew, reinterpret_cast<const sockaddr*>(&addr), static_cast<int>(sizeof(addr)));
    if (nRc != 0 && WSAGetLastError() != WSAEWOULDBLOCK) {  // 20261031 ZJH 立即失败（不是「正在连」）
        const int nErr = WSAGetLastError();                 // 20261031 ZJH 记下错误码
        closesocket(hNew);             // 20261031 ZJH 关掉套接字
        p->eLink = Link::Connecting;   // 20261020 ZJH 让 dropLink 按「连不上」报
        dropLink(p, wsaText(nErr));    // 20261031 ZJH 断开并报错误码
        return;                        // 20261031 ZJH 这一次不连了
    }
    p->hSock = hNew;                   // 20261031 ZJH 保存套接字
    p->eLink = Link::Connecting;       // 20261031 ZJH 进「连接中」，等 select 报可写
    p->nPhaseStartMs = nNow;           // 20261031 ZJH 记开始连的时刻（超时用）
}

// 20261020 ZJH TCP 连上了：发 CONNECT，等 CONNACK
void sendConnect(MqttInst* p) {
    mq::ConnectOptions opt;   // 20261020 ZJH CONNECT 的选项
    opt.strClientId = p->set.strClientId;  // 20261031 ZJH 客户端 ID
    opt.nKeepAliveSec = static_cast<std::uint16_t>(p->set.nKeepAliveSec);  // 20261031 ZJH 保活秒数
    opt.bCleanSession = true;              // 20261031 ZJH 每次清会话，订阅重做
    opt.bHasUser = p->set.bAuth;           // 20261031 ZJH 带不带用户名
    opt.strUser = p->set.strUser;          // 20261031 ZJH 用户名
    opt.bHasPassword = p->set.bAuth && !p->set.strPassword.empty();  // 20261031 ZJH 认证开且密码非空才带密码
    opt.strPassword = p->set.strPassword;  // 20261031 ZJH 密码
    p->strIn.clear();                      // 20261031 ZJH 清掉残留的收字节
    p->strOut.clear();                     // 20261031 ZJH 清掉残留的发字节
    wire(p, mq::encodeConnect(opt));       // 20261031 ZJH CONNECT 排上线
    p->eLink = Link::WaitConnack;          // 20261031 ZJH 进「等 CONNACK」
    p->nPhaseStartMs = GetTickCount64();   // 20261031 ZJH 记开始等的时刻（超时用）
    p->nLastRxMs = p->nPhaseStartMs;       // 20261031 ZJH 收的时刻从此起算
}

// 20261020 ZJH 读：收到的字节拆成包逐个处理；协议错 / 对端关 / 出错 → 断开
void readLink(MqttInst* p) {
    char szBuf[8192];   // 20261020 ZJH 一次最多读 8 KiB
    for (int k = 0; k < 16; ++k) {   // 20261020 ZJH 一轮最多读 16 次（对端一直灌也出得来）
        const int nGot = recv(p->hSock, szBuf, static_cast<int>(sizeof(szBuf)), 0);  // 20261031 ZJH 读一次
        if (nGot > 0) {              // 20261031 ZJH 读到数据
            p->strIn.append(szBuf, static_cast<std::size_t>(nGot));                  // 20261031 ZJH 追加到收缓冲
            p->nLastRxMs = GetTickCount64();  // 20261031 ZJH 记最近收包时刻
            for (;;) {             // 20261031 ZJH 循环拆出完整包
                mq::Packet pkIn;   // 20261020 ZJH 一个包
                std::size_t nUsed = 0;        // 20261031 ZJH 这个包占的字节数
                // 20261031 ZJH 从收缓冲开头拆一个包，包体有上限
                const mq::Decode eDec = mq::takePacket(p->strIn, &pkIn, &nUsed, kMaxInboundBody);
                if (eDec == mq::Decode::NeedMore) break;  // 20261031 ZJH 不够一个包：等更多字节
                if (eDec == mq::Decode::Bad) { dropLink(p, "收到坏包"); return; }  // 20261031 ZJH 坏包：断开
                p->strIn.erase(0, nUsed);             // 20261031 ZJH 删掉已拆出的字节
                // 20261031 ZJH 处理这个包，协议错就断开
                if (!handlePacket(p, pkIn)) { dropLink(p, "协议错（包类型 " + std::to_string(static_cast<int>(pkIn.eType)) + "）"); return; }
                if (p->eLink == Link::Idle) return;   // 20261020 ZJH 处理时断开了（CONNACK 拒绝）
            }
            continue;  // 20261031 ZJH 再读一次
        }
        if (nGot == 0) { dropLink(p, "broker 关了连接"); return; }  // 20261031 ZJH 对端关了：断开
        if (WSAGetLastError() != WSAEWOULDBLOCK) dropLink(p, wsaText(WSAGetLastError()));  // 20261031 ZJH 不是「暂时没数据」：断开
        return;  // 20261031 ZJH 这一轮读完
    }
}

// 20261020 ZJH 写积压（发多少算多少）
void writeLink(MqttInst* p) {
    while (!p->strOut.empty() && p->hSock != INVALID_SOCKET) {  // 20261031 ZJH 有积压且套接字还在
        // 20261031 ZJH 一次最多发 64 KiB
        const int nSent = send(p->hSock, p->strOut.data(), static_cast<int>(std::min<std::size_t>(p->strOut.size(), 64 * 1024)), 0);
        if (nSent > 0) { p->strOut.erase(0, static_cast<std::size_t>(nSent)); continue; }  // 20261031 ZJH 发出一部分：删掉，接着发
        if (WSAGetLastError() != WSAEWOULDBLOCK) dropLink(p, wsaText(WSAGetLastError()));  // 20261031 ZJH 不是「缓冲满」：断开
        return;  // 20261031 ZJH 缓冲满或已断开：下一轮再发
    }
}

// 20261020 ZJH 一轮网络
void pollNetwork(MqttInst* p) {
    maybeConnect(p);   // 20261020 ZJH 到点了就发起连接
    const ULONGLONG nNow = GetTickCount64();   // 20261020 ZJH 此刻
    // 20261020 ZJH 两段超时：TCP 连不上、连上了 broker 不回 CONNACK
    if (p->eLink == Link::Connecting && nNow - p->nPhaseStartMs > static_cast<ULONGLONG>(kConnectTimeoutMs)) dropLink(p, wsaText(WSAETIMEDOUT));
    // 20261031 ZJH 等 CONNACK 超时：断开
    if (p->eLink == Link::WaitConnack && nNow - p->nPhaseStartMs > kConnackTimeoutMs) dropLink(p, "等不到 CONNACK");
    if (p->hSock == INVALID_SOCKET) { Sleep(kSelectMs); return; }   // 20261020 ZJH 没有套接字（在等重连）：睡一轮，事件照样按 10 ms 取
    fd_set fdRead, fdWrite, fdExcept;   // 20261020 ZJH 可读 / 可写 / 异常三个集合
    FD_ZERO(&fdRead);                   // 20261031 ZJH 清空可读集合
    FD_ZERO(&fdWrite);                  // 20261031 ZJH 清空可写集合
    FD_ZERO(&fdExcept);                 // 20261031 ZJH 清空异常集合
    // 20261020 ZJH 连接中：等可写（连上了）或异常（连不上）；连上后：一直等可读，有积压才等可写（不然 select 立刻返回空转）
    if (p->eLink == Link::Connecting) { FD_SET(p->hSock, &fdWrite); FD_SET(p->hSock, &fdExcept); }
    else {  // 20261031 ZJH 已连上或等 CONNACK
        FD_SET(p->hSock, &fdRead);            // 20261031 ZJH 一直等可读
        if (!p->strOut.empty()) FD_SET(p->hSock, &fdWrite);                // 20261031 ZJH 有积压才等可写
    }
    timeval tvWait = {0, kSelectMs * 1000};   // 20261020 ZJH 最多等 10 ms（事件队列也要按时取）
    const int nReady = select(0, &fdRead, &fdWrite, &fdExcept, &tvWait);   // 20261020 ZJH 就绪的套接字数（Windows 忽略第一个参数）
    if (nReady < 0) { Sleep(kSelectMs); return; }   // 20261020 ZJH select 出错（不该有）：睡一轮免得空转
    if (nReady == 0) return;   // 20261020 ZJH 超时：这一轮没事
    if (p->eLink == Link::Connecting) {        // 20261031 ZJH 正在连接
        if (FD_ISSET(p->hSock, &fdExcept)) {   // 20261020 ZJH 连不上：取具体错误码报
            int nErr = 0;   // 20261020 ZJH 错误码
            int nLen = static_cast<int>(sizeof(nErr));   // 20261020 ZJH 出参长度
            // 20261031 ZJH 取连接失败的具体错误码
            getsockopt(p->hSock, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&nErr), &nLen);
            dropLink(p, wsaText(nErr));                  // 20261031 ZJH 断开并报错误码
        } else if (FD_ISSET(p->hSock, &fdWrite)) {   // 20261020 ZJH TCP 连上了：发 CONNECT
            sendConnect(p);  // 20261031 ZJH 发 CONNECT，进入等 CONNACK
        }
        return;   // 20261020 ZJH 连接中的一轮到此为止
    }
    if (FD_ISSET(p->hSock, &fdRead)) readLink(p);   // 20261020 ZJH 有数据（或对端关了）
    if (p->hSock != INVALID_SOCKET && FD_ISSET(p->hSock, &fdWrite)) writeLink(p);   // 20261020 ZJH 读的时候可能断开了，再判一次套接字
}

// 20261020 ZJH 保活（评审 A-C1，取舍 D-t，原 D-n 作废）：发送或接收空闲到保活秒数就发一个 PINGREQ（连续发 QoS 0 结果时 broker 什么都不回，光看发送空闲永远不 ping）；
// 发了 PINGREQ 之后保活秒数内没收到任何包才算断线
void keepAlive(MqttInst* p) {
    if (p->eLink != Link::Up || p->set.nKeepAliveSec <= 0) return;  // 20261031 ZJH 没连上或不保活：不做
    const ULONGLONG nNow = GetTickCount64();                        // 20261031 ZJH 此刻
    const ULONGLONG nKeep = static_cast<ULONGLONG>(p->set.nKeepAliveSec) * 1000u;  // 20261031 ZJH 保活周期（毫秒）
    if (p->bAwaitPing) {  // 20261031 ZJH 已发了 PINGREQ 在等回应
        // 20261031 ZJH 保活秒数内没收到任何包：断开
        if (nNow - p->nPingSentMs > nKeep) dropLink(p, "保活超时（broker 没有回应 PINGREQ）");
        return;           // 20261031 ZJH 还在等：不再发
    }
    if (nNow - p->nLastTxMs >= nKeep || nNow - p->nLastRxMs >= nKeep) {  // 20261031 ZJH 发或收空闲到保活秒数
        wire(p, mq::encodePingreq());  // 20261031 ZJH 发 PINGREQ
        p->bAwaitPing = true;          // 20261031 ZJH 记下在等回应
        p->nPingSentMs = nNow;         // 20261031 ZJH 记发出的时刻
    }
}

// ===========================================================================
// 20261020 ZJH 事件
// ===========================================================================
// 20261020 ZJH 处理一个事件；返回假 = Shutdown
bool handleEvent(MqttInst* p, int nType, const char* szJson) {
    if (nType == QUARTZ_COMM_EVENT_SHUTDOWN) return false;  // 20261031 ZJH Shutdown：收尾退出
    kit::JsonValue objEvent;   // 20261020 ZJH 载荷
    if (!kit::parseJson(szJson, &objEvent) || !objEvent.isObject()) return true;  // 20261031 ZJH 解析不了或不是对象：忽略这个事件
    // 20261020 ZJH 丢过事件：状态与配方表可能停在旧值——重读一遍（评审 A-M4）
    if (objEvent["dropped"].toInt(0) > 0) {
        // 20261031 ZJH 告警丢了多少事件，然后重读
        logWarn(p, "事件队列满丢了 " + std::to_string(objEvent["dropped"].toInt(0)) + " 个事件（可能有结果没发出去）：重读状态与配方表");
        refreshStatus(p);  // 20261031 ZJH 重读状态
        refreshRecipes(p);  // 20261031 ZJH 重读配方
    }
    switch (nType) {        // 20261031 ZJH 按事件类型处理
        case QUARTZ_COMM_EVENT_STATE_CHANGED:  // 20261031 ZJH 状态变了
        case QUARTZ_COMM_EVENT_READY:          // 20261031 ZJH 进就绪
        case QUARTZ_COMM_EVENT_JOB_STARTED:    // 20261031 ZJH 作业开始
            refreshStatus(p);                  // 20261031 ZJH 这三种都刷状态主题
            break;
        case QUARTZ_COMM_EVENT_RECIPE_PREPARED:  // 20261031 ZJH 配方准备
        case QUARTZ_COMM_EVENT_RECIPE_UNPREPARED:  // 20261031 ZJH 配方撤销
        case QUARTZ_COMM_EVENT_RECIPES_CHANGED:    // 20261031 ZJH 配方表变了
            refreshStatus(p);                      // 20261031 ZJH 刷状态（准备着的配方号）
            refreshRecipes(p);                     // 20261031 ZJH 刷配方主题
            break;
        case QUARTZ_COMM_EVENT_RESULT_READY:       // 20261031 ZJH 结果出来了
            publishResult(p, objEvent);            // 20261031 ZJH 发结果
            break;
        case QUARTZ_COMM_EVENT_ERROR:              // 20261031 ZJH 产线出错
            publishError(p, objEvent["code"].toInt(0), std::string(), objEvent["why"].toStr());   // 20261020 ZJH 产线出错：cause = null
            break;
        case QUARTZ_COMM_EVENT_ACTION_DONE: {       // 20261031 ZJH 自己发的动作有结论了
            // 20261031 ZJH 按 userId 找在等的动作
            const auto it = p->mapPending.find(objEvent["userId"].toStr());
            if (it == p->mapPending.end()) break;   // 20261020 ZJH 已超时报过 / 不是这一次起的
            if (!objEvent["ok"].toBool()) publishError(p, objEvent["code"].toInt(0), it->second.strActionType, objEvent["why"].toStr());   // 20261020 ZJH 动作失败：cause = 动作名
            p->mapPending.erase(it);                // 20261031 ZJH 有结论了：不再等
            refreshStatus(p);                       // 20261031 ZJH 动作可能改了状态：刷一遍
            break;
        }
        default: break;   // 20261020 ZJH 不认识的类型一律忽略
    }
    return true;          // 20261031 ZJH 继续事件循环
}

// 20261020 ZJH 关连接（停实例）：连着就发 DISCONNECT 并尽力把积压发完（最多约 200 ms），再优雅关（评审 A-M5：原来发完立刻 RST，DISCONNECT 可能被丢）
void closeAll(MqttInst* p) {
    // 20261021 ZJH HC13-P5（评审 A-N11）：停实例时还攒着没补发的结果——丢掉，但要说一句（原来静默）
    if (!p->offline.deq.empty()) logWarn(p, "停止时还有 " + std::to_string(p->offline.deq.size()) + " 条断线期间的结果没补发出去：丢弃");
    if (p->hSock != INVALID_SOCKET && p->eLink == Link::Up) {  // 20261031 ZJH 连着：先发 DISCONNECT 再优雅关
        wire(p, mq::encodeDisconnect());                       // 20261031 ZJH DISCONNECT 排上线
        for (int k = 0; k < 20 && !p->strOut.empty() && p->hSock != INVALID_SOCKET; ++k) {  // 20261031 ZJH 最多试 20 次，缓冲满时每次等 10 毫秒
            // 20261031 ZJH 一次最多发 64 KiB
            const int nSent = send(p->hSock, p->strOut.data(), static_cast<int>(std::min<std::size_t>(p->strOut.size(), 64 * 1024)), 0);
            // 20261031 ZJH 发出一部分：删掉，接着发
            if (nSent > 0) { p->strOut.erase(0, static_cast<std::size_t>(nSent)); continue; }
            if (WSAGetLastError() != WSAEWOULDBLOCK) break;  // 20261031 ZJH 不是「缓冲满」：放弃
            Sleep(kSelectMs);    // 20261031 ZJH 缓冲满：稍等再发
        }
        shutdown(p->hSock, SD_SEND);  // 20261031 ZJH 半关：告诉 broker 不再发了
        closesocket(p->hSock);   // 20261020 ZJH 优雅关（不 RST）
    } else {                     // 20261031 ZJH 没连上：直接 RST
        closeAbort(p->hSock);    // 20261031 ZJH 立即关
    }
    p->hSock = INVALID_SOCKET;   // 20261031 ZJH 标为无套接字
    p->eLink = Link::Idle;       // 20261031 ZJH 回到空闲
    p->strOut.clear();           // 20261031 ZJH 丢掉残余积压
}

// 20261031 ZJH 插件线程主循环：网络、事件、超时、保活、补发，直到停
void runLoop(MqttInst* p) {
    // 20261031 ZJH 记一条去连的日志
    logInfo(p, "去连 broker " + p->set.strHost + ':' + std::to_string(p->set.nPort) + "，主题前缀 " + p->set.strPrefix);
    refreshStatus(p);    // 20261020 ZJH 起来先对齐状态（ABI：新起的实例不补发当前状态）
    refreshRecipes(p);   // 20261031 ZJH 起来先对齐配方
    bool bRun = true;    // 20261031 ZJH 收到 Shutdown 时置假
    while (bRun && !p->bStop.load()) {  // 20261031 ZJH 没收到 Shutdown 且没被要求停就一直转
        pollNetwork(p);                 // 20261031 ZJH 一轮网络（最多等 10 毫秒）
        for (;;) {                      // 20261031 ZJH 取空事件队列
            int nType = QUARTZ_COMM_EVENT_NONE;  // 20261031 ZJH 事件类型
            const char* szJson = p->pApi->waitEvent(p->pApi->pCtx, 0, &nType);  // 20261031 ZJH 不等待取一个事件
            if (!szJson) break;                  // 20261031 ZJH 没有事件了
            // 20261031 ZJH Shutdown：退出主循环
            if (!handleEvent(p, nType, szJson)) { bRun = false; break; }
        }
        expirePending(p);                        // 20261031 ZJH 动作超时
        keepAlive(p);     // 20261031 ZJH 保活
        pumpQueue(p);     // 20261031 ZJH 窗口有空就送排着的
        pumpOffline(p);   // 20261021 ZJH HC13-P5：补发断线期间攒的结果（排在窗口里排队的之后）
        // 20261031 ZJH 积压超硬上限：broker 不收，断开重连
        if (p->strOut.size() > kMaxOutBytes) dropLink(p, "broker 不收数据（积压超过 4 MiB）");
        // 20261031 ZJH 不在连接中就把积压发一发
        if (p->hSock != INVALID_SOCKET && p->eLink != Link::Connecting) writeLink(p);
    }
    closeAll(p);  // 20261031 ZJH 退出前关连接
}

// 20261031 ZJH 包一层异常：插件线程的异常不能逃出去让进程崩
void runGuarded(MqttInst* p) {
    try {  // 20261031 ZJH 接住主循环的异常
        runLoop(p);  // 20261031 ZJH 跑主循环
    } catch (const std::exception& e) {  // 20261031 ZJH 标准异常
        // 20261031 ZJH 记错误日志带原因
        kit::hostLog(p->pApi, QUARTZ_COMM_LOG_ERROR, std::string("插件线程异常退出：") + e.what());
        closeAll(p);  // 20261031 ZJH 关连接
    } catch (...) {   // 20261031 ZJH 别的异常
        kit::hostLog(p->pApi, QUARTZ_COMM_LOG_ERROR, "插件线程异常退出");  // 20261031 ZJH 记错误日志
        closeAll(p);  // 20261031 ZJH 关连接
    }
}

// ===========================================================================
// 20261020 ZJH 函数表（入口一律接住异常）
// ===========================================================================
const char* pluginName() { return kName; }  // 20261031 ZJH 插件名
const char* pluginVersion() { return kVersion; }  // 20261031 ZJH 插件版本
// 20261031 ZJH 一句话说明
const char* pluginDescription() { return "MQTT：连 broker，订阅动作主题收命令，发布状态 / 配方 / 结果 / 错误（照 MERLIC MQTT 插件的主题与 JSON）"; }
// 20261031 ZJH 能做什么：监视与控制都能
unsigned int pluginCapabilities() { return QUARTZ_COMM_ACCESS_MONITOR | QUARTZ_COMM_ACCESS_CONTROL; }
const char* pluginParamSpecs() { return mp::paramSpecsJson(); }  // 20261031 ZJH 参数声明

// 20261031 ZJH 校验一份配置，结果按查询类约定写进 pOut
int pluginValidate(const char* szConfig, char* pOut, int nOutBytes) {
    try {  // 20261031 ZJH 接住异常，不让它跨出 DLL
        kit::InstanceConfig cfg;  // 20261031 ZJH 解析出的实例配置
        std::string strErr;       // 20261031 ZJH 解析失败的原因
        if (!kit::parseInstanceConfig(szConfig, &cfg, &strErr)) {  // 20261031 ZJH 配置本身读不出
            // 20261031 ZJH 拼一条 error 消息
            const std::string s = R"({"messages":[{"level":"error","text":)" + kit::jsonQuote("配置读不出：" + strErr) + "}]}";
            return quartzCommPutStr(pOut, nOutBytes, s.c_str());   // 20261031 ZJH 写回，返回需要的字节数
        }
        return quartzCommPutStr(pOut, nOutBytes, mp::validateJson(cfg).c_str());  // 20261031 ZJH 按参数校验
    } catch (...) {  // 20261031 ZJH 内部异常
        // 20261031 ZJH 写一条 error 消息
        return quartzCommPutStr(pOut, nOutBytes, R"({"messages":[{"level":"error","text":"校验时插件内部出错"}]})");
    }
}

void* pluginCreate() { return new (std::nothrow) MqttInst(); }  // 20261031 ZJH 新实例，内存不够返回空
void pluginDestroy(void* h) { delete static_cast<MqttInst*>(h); }  // 20261031 ZJH 删实例（宿主保证已停）

// 20261031 ZJH 起实例：读配置、复位状态、起 Winsock 与插件线程
int startImpl(MqttInst* p, const char* szConfig, const QuartzCommHostApi* pApi, char* pErr, int nErrBytes) {
    std::string strErr;  // 20261031 ZJH 配置读不出的原因
    if (!kit::parseInstanceConfig(szConfig, &p->cfg, &strErr)) {  // 20261031 ZJH 读实例配置
        quartzCommCopyStr(pErr, nErrBytes, ("配置读不出：" + strErr).c_str());  // 20261031 ZJH 写回原因
        return 1;        // 20261031 ZJH 起不来：配置读不出
    }
    p->set = mp::settingsOf(p->cfg, machineName());                       // 20261031 ZJH 读设置，缺省客户端 ID 带计算机名
    p->offline.clear();                                                          // 20261021 ZJH HC13-P5：补发缓冲从空起
    p->offline.nCap = static_cast<std::size_t>(p->set.nOfflineResults);          // 20261021 ZJH 上限按设置
    p->bOfflineWarned = false;  // 20261031 ZJH 新的断线段：可再提示
    p->bPublish = (pApi->nAccess & QUARTZ_COMM_ACCESS_MONITOR) != 0;             // 20261031 ZJH 授予了监视：发状态、结果、错误
    p->bControl = (pApi->nAccess & QUARTZ_COMM_ACCESS_CONTROL) != 0;             // 20261031 ZJH 授予了控制：订阅动作主题
    p->pApi = pApi;             // 20261031 ZJH 宿主表，有效到 stop 返回
    p->eLink = Link::Idle;      // 20261031 ZJH 从空闲起
    p->nNextConnectMs = 0;      // 20261031 ZJH 立即去连
    p->strLastProblem.clear();  // 20261031 ZJH 清掉上次报过的原因
    p->nFlaps = 0;              // 20261031 ZJH 闪断计数清零
    p->bFlapWarned = false;     // 20261031 ZJH 闪断提示复位
    p->bQos0Dropping = false;   // 20261031 ZJH QoS 0 丢弃状态复位
    p->bAwaitPing = false;      // 20261031 ZJH 不在等 PINGREQ 回应
    p->nNextPacketId = 1;       // 20261031 ZJH 包号从 1 起
    p->nNextCmd = 1;            // 20261031 ZJH 动作序号从 1 起
    p->vecInFlight.clear();     // 20261031 ZJH 清在途
    p->deqQueue.clear();        // 20261031 ZJH 清排队
    p->setInQos2.clear();       // 20261031 ZJH 清 QoS 2 去重表
    p->mapRetainWant.clear();   // 20261031 ZJH 清 retained 目标值
    p->mapRetainSent.clear();   // 20261031 ZJH 清 retained 已发值
    p->setRecipeIds.clear();    // 20261031 ZJH 清配方号集合
    p->mapPending.clear();      // 20261031 ZJH 清在等的动作
    p->bStop = false;           // 20261031 ZJH 清停止标志
    WSADATA wsaData = {};       // 20261031 ZJH Winsock 启动信息
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {  // 20261031 ZJH 起 Winsock 2.2
        quartzCommCopyStr(pErr, nErrBytes, "Winsock 起不来");  // 20261031 ZJH 写回原因
        p->pApi = nullptr;      // 20261031 ZJH 不留宿主表
        return 2;               // 20261031 ZJH 起不来：Winsock
    }
    p->bWsa = true;                        // 20261031 ZJH 记下要配对 WSACleanup
    p->thr = std::thread(runGuarded, p);   // 20261020 ZJH 起不了会抛 std::system_error（外面一层接）
    return 0;  // 20261031 ZJH 起成了
}

// 20261031 ZJH 起实例的入口：接住异常并回滚
int pluginStart(void* h, const char* szConfig, const QuartzCommHostApi* pApi, char* pErr, int nErrBytes) {
    auto* p = static_cast<MqttInst*>(h);  // 20261031 ZJH 实例
    try {  // 20261031 ZJH 接住异常，不让它跨出 DLL
        return startImpl(p, szConfig, pApi, pErr, nErrBytes);  // 20261031 ZJH 真正的起实例
    } catch (const std::exception& e) {                        // 20261031 ZJH 标准异常
        // 20261031 ZJH 写回原因
        quartzCommCopyStr(pErr, nErrBytes, (std::string("起不来：") + e.what()).c_str());
    } catch (...) {  // 20261031 ZJH 别的异常
        quartzCommCopyStr(pErr, nErrBytes, "起不来：插件内部出错");  // 20261031 ZJH 写回原因
    }
    closeAll(p);  // 20261031 ZJH 回滚：关连接
    if (p->bWsa) WSACleanup();  // 20261031 ZJH 起过 Winsock 就收尾
    p->bWsa = false;            // 20261031 ZJH 记为已收尾
    p->pApi = nullptr;          // 20261031 ZJH 不留宿主表
    return 4;                   // 20261031 ZJH 起不来：内部异常
}

// 20261031 ZJH 停实例：置停止标志，等插件线程退出，再收尾
void pluginStop(void* h) {
    auto* p = static_cast<MqttInst*>(h);    // 20261031 ZJH 实例
    p->bStop = true;                        // 20261031 ZJH 让主循环退出
    if (p->thr.joinable()) p->thr.join();   // 20261020 ZJH 最多等一轮 + 关连接的 200 ms
    closeAll(p);  // 20261031 ZJH 线程没起来时也把连接关干净
    if (p->bWsa) WSACleanup();              // 20261031 ZJH 起过 Winsock 就收尾
    p->bWsa = false;                        // 20261031 ZJH 记为已收尾
    p->pApi = nullptr;                      // 20261031 ZJH 之后不再碰宿主表
}

// 20261031 ZJH 函数表，次序与 CommAbi.h 的字段一致
const QuartzCommVTable g_vt = {
    // 20261031 ZJH 大小、名字、版本、说明、能力、参数声明、校验
    sizeof(QuartzCommVTable), pluginName, pluginVersion, pluginDescription, pluginCapabilities, pluginParamSpecs, pluginValidate,
    pluginCreate, pluginDestroy, pluginStart, pluginStop,
};

}   // namespace

extern "C" {  // 20261031 ZJH 导出符号按 C 链接

// 20261031 ZJH 导出：插件编译时的 ABI 版本
QUARTZ_COMM_EXPORT unsigned int quartzCommAbiVersion(void) { return QUARTZ_COMM_ABI_VERSION; }
// 20261031 ZJH 导出：函数表
QUARTZ_COMM_EXPORT const QuartzCommVTable* quartzCommVTable(void) { return &g_vt; }

}   // extern "C"
