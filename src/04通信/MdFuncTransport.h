#pragma once
// 20261110 ZJH 三菱 MELSEC 数据链接板卡传输（transport.type = "melsecBoard"）：经 CC-Link IE 控制网 / MELSECNET/H 板卡读写 PLC。
//
// 【做法：桥接传输】板卡驱动给的不是字节流，是 MdFunc32.dll 里的函数（mdOpen / mdReceiveEx / mdSendEx）。本类假扮一台
// 「只会说 MC 3E 二进制」的对端：上层照常用 MitsubishiMc3e 组请求帧，writeAll 把帧交给本传输的工作线程，工作线程把它拆成
// 「指令 + 软元件 + 首编号 + 点数」、换成 MdFunc 调用、再把结果拼回 3E 应答帧，readAvailable 交出去。于是轮询、握手、配方这些上层一行不改。
// 3E 帧本来就是「软元件代码 + 首编号 + 点数」，与 mdReceiveEx 的参数一一对应，翻译无损。
//
// 【两种用法，同一个传输】
// · 瞬时传送：网络号 / 站号指向 PLC（如 1 / 1），地址前缀 D——向 PLC 要它的软元件，一笔约 5–6 ms（11-10 实测）；
// · 循环传送：网络号 0、站号 255（板卡本站），地址前缀 W——读写板卡上的链接寄存器 LW，调用约 0.01 ms，
//   数据由网络周期刷到对方（11-10 实测 13–30 ms 到达）。哪一段归谁写，看 PLC 管理站的「网络范围分配」。
//
// 【为什么要工作线程】mdReceiveEx / mdSendEx 是同步阻塞调用，等多久由板卡驱动决定（11-10 实测访问不存在的站约 5 s），
// 远超通道一笔请求的时限与停机预算。驱动调用放在本传输自己的工作线程里，通道线程只等到时限为止：到点就报读超时、
// 通道照常断链重连；卡住的那一笔还没返回时再 open 会立刻失败（说明原因），等它返回后自动恢复。
// 析构时工作线程若还卡在驱动里就放手（它只碰自己持有的共享状态，返回后自行收尾），不拖住停机。
//
// 【错误怎么交回】
// ① 驱动返回 0x4000 以上的正数（PLC 的结束代码，如 0x4031 软元件越界）：拼一帧结束代码 = 该值的拒绝应答，通道归 PlcNak，不断链；
// ② -2（编号越界）、-3（软元件类型不对）是驱动本地拒掉的参数错：换成 0x4031 / 0x4030 的拒绝应答，归 PlcNak、不断链；
// ③ 其余负数或小于 0x4000 的正数（驱动 / 板卡 / 网络路由这一侧的错，如 -16 网络号站号错、101 网络号不存在）：
//    readAvailable 报失败、链路仍开着，通道归 Timeout 并断链重连，文案带原始返回码；
// ④ 认不出的请求（不是 3E 成批读写字、软元件不在映射表里）：拼一帧结束代码 0xC059（指令不支持）的拒绝应答。
//
// 【句柄的共用与重开】同一进程里同一块板卡的同一通道号只 mdOpen 一次、几条通道共用（驱动的 mdClose 按通道关）。
// 一条通道因 ③ 断链后重连时会真的 mdClose / mdOpen 一遍，但有两个前提：出错之后这块板卡上没有任何一笔调用成功过
// （有成功 = 句柄是好的，毛病在这条通道自己的网络号 / 站号上，重开只会连累别人），并且此刻没有别的调用正在驱动里。
//
// 【位软元件 M】驱动按字访问 M 时首编号必须是 8 的倍数（11-10 实测 M5 / M100 被 -2 拒掉），以太网 MC 3E 没有这条限制。
// 本传输补齐：读——从对齐位置多读一个字再移位；写——中间的整字成批写，头尾共 16 个零散位用 mdDevSetEx / mdDevRstEx 逐位写
// （不做「先读后写」，不会盖掉相邻的位；代价是一笔非对齐的写要多 16 次驱动调用，约 0.1 s）。
//
// 【DLL 的加载】MdFunc32.dll 在运行期只从 System32 加载，装了驱动的机器才有；没有就 open 失败并说明原因，程序照常起来。
// 加载后绝不 FreeLibrary（厂商 DLL 的惯例，卸载后驱动线程访问失效代码页会异步崩，见海康 MVS 的坑）。
// 几条线程同时调同一个句柄：11-10 在 SW1DNC-MNETG-B 1.30G 上 4 线程各 100 次并发读全部成功，所以调用之间不加锁。
//
// 【仍然存在的限制：驱动自己把调用排成一队】11-10 实测：一条通道访问不存在的站卡在驱动里的约 5 s 内，同一块板卡上
// 访问正常站的调用也不返回（那条通道 2 s 时限到点报超时、断链，卡住的那笔返回后自动连回）。本传输能做到的是
// 通道线程与停线不被拖住；同一块板卡上其它站被连带延迟是驱动的行为，这里解决不了——站号配错或某台 PLC 掉线时，
// 同板卡的其它通道会周期性超时。
// 减轻的办法是冷却期：一条通道的调用卡到超时之后，隔一段时间才许再连（10 s 起，连续卡住翻倍到 20 / 40 s，封顶 60 s，
// 有一笔成功即清零）。冷却中 open 立刻失败并说明还要等多久，不碰驱动——掉线的站最多占用板卡约 8% 的时间。
// 只对「卡到超时」生效；立刻返回的错（如 -16）不占驱动，不冷却。被别人连带拖慢的通道也不冷却：
// 判据是卡到超时的那一笔后来被驱动正常做完了（自己站掉线的那一笔最后回的是链路类错）。
// 用例经构造参数注入一张假函数表，不碰真驱动
#include "ITransport.h"
#include <QElapsedTimer>
#include <memory>
#include <thread>

namespace quartz::comm {

// 20261110 ZJH MdFunc32 函数表：只取本传输用得到的六个。签名照 Mdfunc.h（WINAPI = __stdcall，x64 下与缺省调用约定相同）
struct MdFuncApi {
    // 20261110 ZJH 打开板卡通道：nChannel 如 151（CC-Link IE 控制网板卡第 1 块），nMode 固定 -1，*pPath 交回通道句柄；返回 0 = 成功
    short (*mdOpen)(short nChannel, short nMode, long* pPath) = nullptr;
    // 20261110 ZJH 关闭通道句柄；返回 0 = 成功
    short (*mdClose)(long nPath) = nullptr;
    // 20261110 ZJH 成批读：网络号、站号、软元件类型、首编号；*pSize 进去是字节数、回来是实读字节数；返回 0 = 成功
    long (*mdReceiveEx)(long nPath, long nNetNo, long nStNo, long nDevType, long nDevNo, long* pSize, void* pData) = nullptr;
    // 20261110 ZJH 成批写：参数同上，pData 是要写的数据
    long (*mdSendEx)(long nPath, long nNetNo, long nStNo, long nDevType, long nDevNo, long* pSize, void* pData) = nullptr;
    // 20261110 ZJH 位软元件单点置位（写 1）：非对齐写 M 的头尾零散位用
    long (*mdDevSetEx)(long nPath, long nNetNo, long nStNo, long nDevType, long nDevNo) = nullptr;
    // 20261110 ZJH 位软元件单点复位（写 0）
    long (*mdDevRstEx)(long nPath, long nNetNo, long nStNo, long nDevType, long nDevNo) = nullptr;

    // 20261110 ZJH 六个函数都在才算可用
    bool complete() const { return mdOpen && mdClose && mdReceiveEx && mdSendEx && mdDevSetEx && mdDevRstEx; }
};

// 20261110 ZJH 系统里真驱动的函数表：首次调用时从 System32 加载 MdFunc32.dll 并取六个入口，之后一直用同一份。
// 加载失败返回 nullptr，并把原因写进 pErr（可空）
const MdFuncApi* systemMdFuncApi(QString* pErr);

// 20261110 ZJH 板卡通道参数：哪块板卡（通道号）、找哪台站（网络号 + 站号）
struct MdFuncTarget {
    int nChannel = 151;   // 20261110 ZJH 通道号：151–154 = CC-Link IE 控制网板卡第 1–4 块，51–54 = MELSECNET/H 板卡
    int nNetwork = 1;     // 20261110 ZJH 目标站所在的网络号；0 = 本站（板卡自己）
    int nStation = 1;     // 20261110 ZJH 目标站号；255 = 本站
    // 20261110 ZJH 驱动卡住到超时之后的冷却期基数（毫秒）：连续卡住依次 ×1、×2、×4，封顶 ×6；有一笔成功即清零。
    // 生产用缺省 10 s（封顶 60 s）；用例调短。不进方案配置
    int nStallCooldownMs = 10000;
};

// 20261110 ZJH 桥接传输：上层发来 MC 3E 请求帧，本类换成 MdFunc 调用并交回 3E 应答帧
class MdFuncTransport final : public ITransport {
public:
    // 20261110 ZJH pApi 为空 = open 时取系统驱动（systemMdFuncApi）；用例传一张假表
    explicit MdFuncTransport(MdFuncTarget target, const MdFuncApi* pApi = nullptr);
    ~MdFuncTransport() override;  // 20261110 ZJH 交还通道引用、收工作线程（卡在驱动里就放手）

    bool      open(QString* pErr) override;   // 20261110 ZJH 取函数表、挂上共用句柄（必要时真的重开）；上一笔还卡在驱动里时立刻失败
    void      close() override;               // 20261110 ZJH 交还通道引用，最后一个交还且没有调用在途时才 mdClose；可重复调
    bool      isOpen() const override;        // 20261110 ZJH 持有通道引用即为开着（不代表目标站在线）
    LinkState state() const override;         // 20261110 ZJH 只给 Offline / Connected 两档
    // 20261110 ZJH 把请求帧交给工作线程（不等它做完；时限参数用不上）。上一笔还没返回时报失败
    bool      writeAll(const QByteArray& data, int nTimeoutMs, QString* pErr) override;
    // 20261110 ZJH 限时等工作线程的结果：拿到应答帧就追加到 pBuf；到点没返回报读超时；驱动报链路类错时在这里报失败
    bool      readAvailable(QByteArray* pBuf, int nTimeoutMs, QString* pErr) override;
    qint64    discardInput() override;        // 20261110 ZJH 丢掉还没被读走的应答，返回丢的字节数

    const MdFuncTarget& target() const { return m_target; }   // 20261110 ZJH 日志与界面一句话说明用

    // 20261110 ZJH MC 3E 软元件代码 → MdFunc 软元件类型（Mdfunc.h 的 DevD / DevW …）；认不出返回 0
    static long devTypeOfMcCode(quint8 nMcCode);

private:
    struct Shared;   // 20261110 ZJH 本传输与工作线程共同持有的状态（定义在 .cpp）：待办请求、结果、共用句柄

    static void workerLoop(std::shared_ptr<Shared> pShared);   // 20261110 ZJH 工作线程主循环：只碰 pShared，不碰 this（传输可能先析构）

    const MdFuncTarget      m_target;                 // 20261110 ZJH 板卡通道与目标站
    const MdFuncApi*        m_pInjectedApi;           // 20261110 ZJH 构造时注入的函数表（用例），空 = 用系统驱动
    std::shared_ptr<Shared> m_pShared;                // 20261110 ZJH 与工作线程共用的状态；线程被放手后由它自己持有到结束
    std::thread             m_worker;                 // 20261110 ZJH 工作线程：第一次 open 时起，析构时收
    bool                    m_bOpen = false;          // 20261110 ZJH 是否持有通道引用
    bool                    m_bReopenWanted = false;  // 20261110 ZJH 上一次是因链路类错断开的：下次 open 考虑真的重开句柄
    quint64                 m_nOkCountAtError = 0;    // 20261110 ZJH 出错那一刻句柄上累计的成功调用数（之后有增长 = 句柄是好的，不重开）
    int                     m_nStallStreak = 0;       // 20261110 ZJH 连续卡到超时的次数（0 = 不在冷却；有一笔成功即清零）
    QElapsedTimer           m_stallTimer;             // 20261110 ZJH 最近一次卡到超时的时刻（有效 = 冷却计时中）
};

}   // namespace quartz::comm
