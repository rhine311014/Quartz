#pragma once
// ============================================================================
// 20261005 ZJH BetterVision 对位复刻 P1-2（B 阶段 第 4 条）：BV 寄存器协议的语义层（握手、回复写序、MMVA、心跳）。
//
// 只管协议、不执行指令：对外给出「收到的指令（码、参数、自带轴位）」与「回复 / MMVA / 心跳」的 API，P1-4 的对位引擎调用它。
// 规格：05 §3–§7、§11；03 §0.1、§1.2–§1.4、§1.8；10 章 S-HSK-01…11、S-MV-01…07、S-REG-01…04、10、11。
// 源：vsXYDVisionAlign.cpp（下称 VA.cpp）1100-1420 / 5546-5745（主循环）、6805-6926（轮询读块）、39959-40185（MMVA）；
//     CommProtocolXYDFast.cpp（下称 XYD.cpp）各 PackRePlc* 打包函数、19689-19817（到位判定）、16196-16617（MMVA 帧）。
//
// 用法（引擎每一拍；BV 主循环的顺序是「心跳 → 轮询 → 执行指令 → 休眠」）：
//   0) 拍头：heartbeat（到期才写 B+48，并让字读写接口重开「超时后一直没恢复」的链路，即 BV 的 ReOpenComm）；
//   1) pollCommand：读 B+0 起整块；读到触发**下一帧一定是写 B+0=0**（S-HSK-01），清零失败本轮作废、下一轮还会读到同一触发。
//      只有这一种读在被 PLC 拒绝（串口 62 的 E1）时允许通道补发开链路（S-FRM-02，评审 R3）；
//   2) 按 BvCommand::eClass 分派：Normal 交执行体；其余只清触发、不回复（是否报警见 bvCommandClassAlarms；
//      X-55 修正开关打开时改为 replySilentAsFailure 回失败）；
//   3) 需要当前轴位：合帧用指令自带轴位，分体 readCurrentAxis（寄存器版 MNPS，读 B+14，不重试）；
//   4) 需要动轴：startMmva 下发（分体三帧 / 合帧一帧），再反复 waitMmva（每次分片 ≤ 50 ms，检查停止标志）；
//   5) 回复：replyResult / replyResultWithAxis / replyCodeOnly / replyFalpResultNumber / replyRawResult——
//      数据块（Bench → MOVE_POS / BK / T）→ 结果块 → 触发，任一帧失败后续一律不发、不重试（S-HSK-03）；
//      视觉**从不**向 B+50 写 0（S-HSK-05，本类没有这样的帧）；
//   6) 指令处理完（回复了、或按类不回复）调 finishCommand，再按 bvPollDelayMs 休眠（无触发 80 ms、指令后 5 ms）。
//      **指令进行中（pollCommand 交出指令到 finishCommand，含 MMVA 等待）heartbeat / writeSuspended 一律不写、返回 InCommand**
//      （评审 R8：BV 的心跳只在主循环头部，VA.cpp:1207-1245，指令执行与 MMVA 循环 40062-40151 里一帧 B+48 都不写）；
//      忘了调 finishCommand 时，下一次 pollCommand 开头也会结束上一条指令（最多耽误一次心跳）。
//
// 阻塞上界（评审 R3 改准；I/O 一笔 = 通道请求时限 + 250 ms，BV 口径 800 ms → 1050 ms）：
//   · pollCommand ≤ 2 笔（读 + 清零写）；readCurrentAxis 等读 ≤ 1 笔；回复 ≤ 帧数笔；heartbeat ≤ 1 笔（重开只投递不等）；
//   · waitMmva 单次 ≤ 分片（≤ 50 ms）+ 2 笔（最后一次读 + 判定结束后的清零写）；停止标志只在两次读之间查，
//     停止响应 ≤ 2 笔（BV 同样只在循环头查 m_bStopNow，读完判到位照样清 B+0，这里不多查一次以免改变 PLC 可见的清零）。
//   P1-4 引擎宿主的停止时限要 ≥ 最长回复的笔数 ×（请求时限 + 250）+ 分片；BV 口径（800 ms）下 MMVA 一拍最坏约 2.15 s，
//   在 WorkerHost::stop 缺省 3 s 以内；BV 通道的 requestTimeoutMs 配到 1250 以上就会越线，导入时不要放大。
//
// 已登记的【修】（差异登记表）：
//   · 整数化越界 / 非有限值、单字模式 16 位字段超出 int16（QZ-22）：BV 是未定义行为照样发，本类**一帧都不写**、返回 Encode；
//   · 单字模式 FGTC 用双字码比对（X-39）：见 BvCommandTable.h，缺省修正、留兼容开关。
// 【兼】且留了修正开关：
//   · 合帧 FOBJ 拍完即对位块长少 1、X 落在 B+62（X-28，bFixFobjAfterSearchBlock 缺省关 = 照抄）；
//   · 串口 62 的 E1 开链路只在轮询读指令块时做（S-FRM-02，评审 R3；bOpenLinkOnAnyRead 缺省关 = 照抄，打开后 MMVA 等到位读、
//     读轴位、读绝对区收到 E1 也补发 CR）；
//   · 设计内的不回复（未知 / 已注释 / 换算失败 / 握手前的指令、FCHK 的 P1≠10）照抄不回（X-55、§4.1 第 5 条；
//     bReplyFailInsteadOfSilence 缺省关 = 照抄，打开后经 replySilentAsFailure / handleFchk 回 [原码, 失败] 再补触发）。
//
// 线程：**不是线程安全的**。一个 BvLink 只在一条线程（该 BV 工位的引擎线程）上用；IBvWordIo 由同一线程调用。
// ============================================================================
#include "AlignTypes.h"       // Axis3、PlatformType、AlignStatus
#include "BvCommandTable.h"   // BvCmd、指令表
#include "BvNumeric.h"        // BvUnitExp、整数化、32 位拆拼
#include "BvRegisterMap.h"    // 寄存器地图
#include "IBvWordIo.h"        // 字读写接口与失败分类
#include <QString>            // 失败原文
#include <QVector>            // 字数组
#include <array>              // std::array：P1..P5、XYD 三值
#include <atomic>             // std::atomic<bool>：停止标志
#include <chrono>             // steady_clock：MMVA 计时
#include <cstdint>            // std::int32_t / std::int64_t
#include <vector>             // std::vector：帧序列

namespace quartz::align {

// ---------------------------------------------------------------------------
// 20261005 ZJH 节拍常量（05 §1.4；改了就和 BV 时序对不上）
// ---------------------------------------------------------------------------
inline constexpr int kBvStartupDelayMs = 2000;      // 20261005 ZJH 工作线程启动后先等 2 s 再轮询（VA.cpp:1147）
inline constexpr int kBvPollIdleMs = 80;            // 20261005 ZJH 没读到指令（无触发 / 读失败 / 清零失败）后休眠（PLC_QUERY_PERIOD_TIME）
inline constexpr int kBvAfterCommandMs = 5;         // 20261005 ZJH 每条指令处理完后休眠（VA.cpp:5687-5688）
inline constexpr int kBvHeartbeatPeriodMs = 1500;   // 20261005 ZJH 心跳周期（HEART_BEAT_CYCLE_TIME；严格大于才算到期）
inline constexpr int kBvCommWaitMs = 30000;         // 20261005 ZJH MMVA 等到位上限（COMM_WAIT_TIME，常量，CommTimeOut 配置项无人读）
inline constexpr int kBvMmvaPollMs = 1;             // 20261005 ZJH MMVA 到位轮询间隔（Sleep(1)）
inline constexpr int kBvMaxWaitSliceMs = 50;        // 20261005 ZJH 本类任何一次阻塞等待的分片上限（之间检查停止标志）
inline constexpr int kBvFchkHandshakeP1 = 10;       // 20261005 ZJH FCHK 握手要求的 P1

// 20261005 ZJH 视觉状态寄存器 B+48 的取值（CPP.h:632-639；4 = 关机在源码里从未写入，本类也不写）
enum class BvVisionStatus : int {
    Online = 1,      // 20261005 ZJH 在线（心跳写）
    Suspended = 2,   // 20261005 ZJH 挂起（只写一次）
    SoftExit = 3     // 20261005 ZJH 软件退出
};

// 20261005 ZJH 一个 BV 工位通信口的协议形态（P1-3 从 BV 配置导入）
struct BvLinkOptions {
    int nBaseAddr = 0;                                 // 20261005 ZJH 基址 B（RegAddress）
    BvRegMode eMode = BvRegMode::DoubleWord;           // 20261005 ZJH 字宽：RegiterType=1 双字 / 0 单字
    bool bCombined = false;                            // 20261005 ZJH 合帧：ReadWriteAxisPosWithCmd
    bool bYxd = false;                                 // 20261005 ZJH 槽位顺序 CmdParamOrderType=1（YXD）
    BvUnitExp exp;                                     // 20261005 ZJH 生效倍率指数（由 bvEffectiveUnitExp 算好再填）
    BvAbsoluteAreas areas;                             // 20261005 ZJH 绝对区（T 等）
    PlatformType ePlatform = PlatformType::XYD;        // 20261005 ZJH 平台类型（P1 只做 XYD；其它类型的块尾轴位按换算失败处理）
    int nRePlcSymbol = 2;                              // 20261005 ZJH FACO 一次对位精度未达的回码（RePlcSymbol，缺省 2）
    int nRePlcSymbolFtoc = 0;                          // 20261005 ZJH FTOC 成功回码（RePlcSymbolFTOC，缺省 0）
    bool bVisionOnlineStatus = false;                  // 20261005 ZJH 平台选项 VisionOnLineStatus：写 B+48
    bool bUseSpecialComm = false;                      // 20261005 ZJH 通信参数 UseSpecialComm：FCHK 特殊握手
    int nMaxWriteRegAddrNum = 200;                     // 20261005 ZJH 单包最多写几个寄存器（MaxWriteRegAddrNum，长块分包用）
    int nMmvaTimeoutMs = kBvCommWaitMs;                // 20261005 ZJH MMVA 等到位上限（生产固定 30 s；用例调短）
    int nMmvaPollIntervalMs = kBvMmvaPollMs;           // 20261005 ZJH MMVA 轮询间隔（生产固定 1 ms）
    int nHeartbeatPeriodMs = kBvHeartbeatPeriodMs;     // 20261005 ZJH 心跳周期（生产固定 1500 ms）
    bool bFixFobjAfterSearchBlock = false;             // 20261005 ZJH X-28 修正开关：合帧 FOBJ 拍完即对位写满整块（缺省关 = 照抄少 1）
    bool bCompatSingleFgtcDwordCode = false;           // 20261005 ZJH X-39 兼容开关：单字模式 FGTC 照 BV 收 63（缺省关 = 收 69）
    bool bOpenLinkOnAnyRead = false;                   // 20261005 ZJH 评审 R3 修正开关：E1 开链路扩到所有读（缺省关 = 照 BV 只在轮询读指令块时）
    bool bReplyFailInsteadOfSilence = false;           // 20261005 ZJH X-55 修正开关：设计内的不回复改为回失败（缺省关 = 照 BV 不回）
};

// 20261005 ZJH 一次轮询的结果
enum class BvPollStatus {
    NoTrigger,     // 20261005 ZJH 读到了，v0 == 0：未触发
    ReadFailed,    // 20261005 ZJH 读失败（含串口 62 的 E1 开链路那一轮）：按未触发处理
    BadReply,      // 20261005 ZJH 读到的字数不等于读块长度：按未触发处理（S-REG-04）
    ClearFailed,   // 20261005 ZJH 读到触发但写 B+0=0 失败：本轮作废，不执行（S-HSK-01）
    Command        // 20261005 ZJH 读到触发且已清零：*pOut 有效
};

// 20261005 ZJH 本拍结束后休眠多久（S-HSK-02）：没执行指令 80 ms，执行过指令 5 ms
int bvPollDelayMs(BvPollStatus eStatus);

// 20261005 ZJH 收到的指令属于哪一类（决定处置；触发都已清掉）
enum class BvCommandClass {
    Normal,              // 20261005 ZJH 表内的 PLC 指令：交执行体（引擎尚未实现的按未知处理并注明「未实现」，QZ-32）
    Commented,           // 20261005 ZJH 解析分支已注释的码（FAHL / FABO / FOLC / FAAO / FOBS / FBIS）：不回复、报警 5001
    VisionSide,          // 20261005 ZJH 2/3/4/66（单字 9/10/11/75）：不回复、不报警
    Unknown,             // 20261005 ZJH 表外的值（如 230）：不回复、报警 5001
    AxisConvertFailed,   // 20261005 ZJH 合帧块尾轴位换算失败（非 XYD 平台）：按未知处理（S-REG-11）
    HandshakeRejected,   // 20261005 ZJH 特殊握手未成功前收到的其它指令：丢弃、不回复、报警「握手失败」（S-HSK-09）
    HandshakeIgnored     // 20261005 ZJH 特殊握手未成功前收到 P1≠10 的 FCHK：丢弃、不回复、不报警
};

// 20261005 ZJH 该类是否要报本地警（报警 5001 或「握手失败」）；不报警的类只清触发
bool bvCommandClassAlarms(BvCommandClass eClass);
// 20261005 ZJH 类名（日志用，英文标识符，不翻译）
const char* bvCommandClassName(BvCommandClass eClass);

// 20261005 ZJH 一条收到的指令（触发已清零）
struct BvCommand {
    BvCmd eCmd = BvCmd::Unknown;                        // 20261005 ZJH 指令（表外为 Unknown）
    BvCommandClass eClass = BvCommandClass::Unknown;    // 20261005 ZJH 处置类别
    int nTrigger = 0;                                   // 20261005 ZJH v0：触发值（非 0；日志里出现过 14）
    int nCode = 0;                                      // 20261005 ZJH v1：PLC 发来的原始指令码
    std::array<int, 5> anP{};                           // 20261005 ZJH P1..P5 原值（单字模式没有 P5，恒 0）
    int nParamCount = 5;                                // 20261005 ZJH 本模式下有几个 P（双字 5、单字 4）
    bool bHasAxis = false;                              // 20261005 ZJH 指令自带轴位（合帧且该指令带轴；BV m_bCmdParamAxisPosEanble）
    Axis3 axis;                                         // 20261005 ZJH 自带轴位（已按 YXD 槽位与倍率换成 mm / 度）
    std::array<std::int32_t, 3> anAxisRaw{};            // 20261005 ZJH 块尾三值原文（换算前、交换前）
    std::vector<std::int32_t> vecBlock;                 // 20261005 ZJH 整个读块（按值，便于日志与用例核对）
};

// 20261005 ZJH 一次读或一组写的结果
struct BvIoReport {
    bool bOk = true;                      // 20261005 ZJH 全部成功
    int nFramesDone = 0;                  // 20261005 ZJH 已成功写出的帧数（读：0 / 1）
    int nFailedFrame = -1;                // 20261005 ZJH 第几帧失败（从 0 起）；−1 = 没失败，或者在写之前就编帧失败
    BvIoError eError = BvIoError::None;   // 20261005 ZJH 失败分类（编帧失败为 Encode）
    QString strMsg;                       // 20261005 ZJH 字读写接口给的原文（已翻译，只供显示）
};

// 20261005 ZJH 一帧写：绝对字地址 + 字序列（一次 writeWords）
struct BvFrame {
    int nAddr = 0;               // 20261005 ZJH 起始字地址
    QVector<quint16> vecWords;   // 20261005 ZJH 要写的字
};

// 20261005 ZJH 回复的结果类别 → 结果码 R（S-HSK-06、05 §7.3）。内部错误码（2032、7002…）**不**写进 R（S-HSK-11）
enum class BvResultKind {
    Ok,               // 20261005 ZJH 成功：双字 0 / 单字 1
    Fail,             // 20261005 ZJH 失败：双字 −1 / 单字 2
    PrecisionRetry,   // 20261005 ZJH FACO 一次对位精度未达（FACOOver）：双字 RePlcSymbol（缺省 2）/ 单字 3
    FtocOk,           // 20261005 ZJH FTOC 成功：双字 RePlcSymbolFTOC（缺省 0）/ 单字 1
    FalpLastOne,      // 20261005 ZJH FALP **结果号版**结果号 1（末颗）：双字 1 / 单字 3（XYD.cpp:40083-40125）
    FalpEmptyTray,    // 20261005 ZJH FALP **结果号版**其它结果号（含 2 = 空盘）：与失败同码 −1 / 2（X-30，照抄）
    FalpResult2       // 20261005 ZJH FALP **单结果版** bResult == 2（XYD.cpp:38154-38234）：分体双字 2 / 单字 3；
                      //              合帧分支只看真假，写成功码 0 / 1。BV 没有调用者传 2（03 §5 裁定 6），为完整照表保留
};
// 20261005 ZJH 评审 R4：FalpLastOne / FalpEmptyTray 只属于 FALP「结果号」回复（PackRePlcAlignResultNumberInfoFALP），
// 那个打包函数**没有合帧分支**——任何模式都写 B+52 [码, R] 再补触发（03 §1.2.4「总是」一栏），replyResult 遇到这两类一律按此写

// 20261005 ZJH MMVA 子握手的状态
enum class BvMmvaState {
    Idle,          // 20261005 ZJH 还没下发
    Waiting,       // 20261005 ZJH 已下发，等 PLC 到位
    Arrived,       // 20261005 ZJH 到位成功（v1 = MMVA 码且 v2 = 成功码），且已清 B+0
    Rejected,      // 20261005 ZJH 判失败（v1 ≠ MMVA 码，或 v2 ≠ 成功码），且已清 B+0；PLC 期间新发的指令随之丢失（X-61 照抄）
    TimedOut,      // 20261005 ZJH 超过上限仍未结束：**不清** B+0（X-60 照抄）
    Stopped,       // 20261005 ZJH 停止标志打断：不清 B+0（S-MV-06）
    ClearFailed,   // 20261005 ZJH 判定结束后清 B+0 失败：按失败
    SendFailed,    // 20261005 ZJH 下发的某一帧写失败：后续帧不发，按失败
    LinkDown       // 20261005 ZJH 等待中读块**发不出去**（链路不通）：立即失败、不清 B+0（VA.cpp:40085-40091 SendCommInfo 失败即 return）；
                   //              读超时 / 应答不对则照样继续等（ReceiveCommRepeat 失败只算这一轮没读到）。
                   //              前提（评审 R1）：BV 通道要开「超时不断链」（04 MasterChannelOptions::bKeepLinkOnTimeout），
                   //              否则一次读超时会让通道当场断链，下一笔读必然 LinkDown
};
// 20261005 ZJH 状态名（日志用）
const char* bvMmvaStateName(BvMmvaState eState);

// 20261005 ZJH 一次 MMVA 子握手的上下文（由 startMmva 建立、waitMmva 推进；引擎每拍调一次 waitMmva）
struct BvMmvaWait {
    BvMmvaState eState = BvMmvaState::Idle;            // 20261005 ZJH 当前状态
    Axis3 axisAbsTarget;                               // 20261005 ZJH 本次的绝对目标（S-MV-07：到位后视觉记录的当前平台位就是它）
    Axis3 axisPayload;                                 // 20261005 ZJH 实际写出的载荷（传了前一位置时是差值）
    std::array<std::int32_t, 3> anPayload{};           // 20261005 ZJH 载荷整数（已按 YXD 排槽）
    std::chrono::steady_clock::time_point tStart{};    // 20261005 ZJH 开始等待的时刻（下发完成后）
    int nPolls = 0;                                    // 20261005 ZJH 已读了几次指令块
    std::vector<std::int32_t> vecLastBlock;            // 20261005 ZJH 最后一次读到的块（日志用）
    BvIoReport report;                                 // 20261005 ZJH 下发 / 清零失败时的详情
};

// 20261005 ZJH 视觉状态写的结果
enum class BvStatusWrite {
    Disabled,         // 20261005 ZJH 在线状态选项关：不写
    NotDue,           // 20261005 ZJH 心跳没到期：不写
    AlreadyWritten,   // 20261005 ZJH 挂起状态已写过一次：不再写
    Written,          // 20261005 ZJH 已写
    Failed,           // 20261005 ZJH 写失败
    InCommand         // 20261005 ZJH 评审 R8：指令进行中（含 MMVA 等待）：不写、不重新计时，指令结束后的下一拍再来
};

class BvLink {
public:
    // 20261005 ZJH pIo 由调用方持有、生命周期长于本对象；opts 按值保存
    BvLink(IBvWordIo* pIo, const BvLinkOptions& opts);

    const BvLinkOptions& options() const { return m_opts; }   // 20261005 ZJH 协议形态
    const BvRegisterMap& map() const { return m_map; }        // 20261005 ZJH 寄存器地图

    // ---- 码 ----
    int echoCode(BvCmd eCmd) const;              // 20261005 ZJH 回显码（按模式取双字 / 单字码；没有返回 −1）
    int resultCode(BvResultKind eKind) const;    // 20261005 ZJH 结果码 R（S-HSK-06）

    // ---- 轮询（S-HSK-01、S-REG-04、S-REG-11、S-HSK-07、S-HSK-09）----
    // 20261005 ZJH 开头先结束上一条指令（同 finishCommand）；返回 Command 时进入「指令进行中」，直到 finishCommand
    BvPollStatus pollCommand(BvCommand* pOut, BvIoReport* pReport = nullptr);
    bool specialHandshakeDone() const { return m_bSpecialDone; }   // 20261005 ZJH FCHK 握手是否已成功
    // 20261005 ZJH 评审 R8：本条指令处理完（回复了或按类不回复）。之后 heartbeat / writeSuspended 才会写 B+48
    void finishCommand() { m_bCommandActive = false; }
    bool commandActive() const { return m_bCommandActive; }        // 20261005 ZJH 是否有指令在进行中（含 MMVA 等待）

    // ---- 读 ----
    // 20261005 ZJH 寄存器版 MNPS：读当前轴位 B+14（单字 B+6）3 个双字，按 YXD 设置决定槽位，除以 10^e；不重试
    bool readCurrentAxis(Axis3* pOut, BvIoReport* pReport = nullptr);
    // 20261005 ZJH 寄存器版 MPSB：读备用轴位 B+22（单字 B+14），**不做 YXD 交换**（K-19）
    bool readBackupAxis(Axis3* pOut, BvIoReport* pReport = nullptr);
    // 20261005 ZJH 读绝对地址 nAddr 起 nCount 个双字（T 区、跨工位区等，不加 B）
    bool readAbsoluteDwords(int nAddr, int nCount, std::vector<std::int32_t>* pOut, BvIoReport* pReport = nullptr);
    // 20261006 ZJH P2-2b 读绝对地址 nAddr 起 nCount 个**单字**（不加 B）：FPRN 从临时区读新品种名——BV 无论单字 / 双字协议都按单字读
    //（PackPlcReadNewName「无论单字协议或双字协议…均按照单字协议读取」，XYD.cpp:45584-45626）
    bool readAbsoluteWords(int nAddr, int nCount, QVector<quint16>* pOut, BvIoReport* pReport = nullptr);
    // 20261006 ZJH P2-3 读「两相机轴」块（BV PackPlcGetCamPlatformAbsInfo / AnalyzeAswPlcGetCamPlatformAbsPos，XYD.cpp:20857-20963；05 §7.5）：
    // 双字从 B+22 读 6 个双字，第 1 组 = (v0, v1)、第 2 组 = (v3, v4)；单字从 B+14 读 4 个双字，第 2 组 = (v2, v3)。X 除 10^e_X、Y 除 10^e_Y，
    // 不做 YXD 交换。FVPC 拿它读产品尺寸（第 1 组 = 对象 L1 / W1、第 2 组 = 目标 L2 / W2），不重试
    bool readCamAxisPair(std::array<Vec2, 2>* pOut, BvIoReport* pReport = nullptr);

    // ---- 编帧（供引擎组数据块；都不发）----
    // 20261005 ZJH XYD 量 → 3 个 int32：X 用 e_X、Y 用 e_Y、D 用 e_D（指数跟物理轴走）；bApplyYxd 且配置为 YXD 时排成 [Y,X,D]
    bool packXyd(const Axis3& v, bool bApplyYxd, std::array<std::int32_t, 3>* pOut, AlignStatus* pStatus = nullptr) const;
    // 20261005 ZJH 从基址相对寄存器 eStart 起写一串 32 位值（每值 2 个字，低字在前；单字模式的轴位区同样 32 位）
    bool frameDwords(BvReg eStart, const std::vector<std::int32_t>& vecValues, BvFrame* pOut) const;
    // 20261005 ZJH MOVE_POS 区 B+64（单字 B+26）写 XYD 量；FACO 偏移、FALG 绝对位、拍完即对位轴位按 YXD 排（缺省），FTGG 类不排
    bool frameMovePos(const Axis3& v, bool bApplyYxd, BvFrame* pOut) const;
    // 20261005 ZJH 备份区 B+72（单字 B+34）写 XYD 量：居中基准与目标补偿绝对位按 YXD 排；FGAL / FGOF / FGPO 不排（源码核实）
    bool frameBackup(const Axis3& v, bool bApplyYxd, BvFrame* pOut) const;
    // 20261005 ZJH 绝对地址区（T、跨工位区…）写一串双字（不加 B）
    bool frameAbsoluteDwords(int nAddr, const std::vector<std::int32_t>& vecValues, BvFrame* pOut) const;
    // 20261005 ZJH 长块分包（05 §10.2）：每包 max = MaxWriteRegAddrNum / 2 个双字，第 i 包地址 = 起址 + 2·max·i
    std::vector<BvFrame> splitAbsoluteDwords(int nAddr, const std::vector<std::int32_t>& vecValues) const;

    // ---- 写 ----
    // 20261005 ZJH 按序写一组帧：每帧等写应答成功才发下一帧，任一帧失败后续一律不发、不重试（S-HSK-03、X-63 照抄）
    BvIoReport writeFrames(const std::vector<BvFrame>& vecFrames);

    // ---- 回复（S-HSK-03…06）----
    // 20261005 ZJH FRST / FCHK：B+52（单字 B+21）只写 1 个值 [码]，然后**总是**写触发（没有 R）
    BvIoReport replyCodeOnly(BvCmd eCmd);
    // 20261005 ZJH 一般回复 ⟨R⟩ / ⟨R⟩s：先写 vecPreData（Bench → 数据块，调用方按序给），再写结果块：
    //   结果包有合帧分支且合帧 → B+50 一帧 [1, 码, R]（不再单独写触发，vecExtras 不写）；
    //   否则 → B+52 写 [码, R, vecExtras…]（FGSP 的产品号与辅助号、FGAC 的次数、FCHB 的 0），然后写触发 B+50=1。
    //   单字模式的 FACO 精度未达（FACOOver）照 BV：无论分体合帧都在 B+20 写 [1, 码, 3]，分体时再补写一次触发（X-27，照抄）。
    //   FALP（评审 R4）：FalpLastOne / FalpEmptyTray 属于结果号版、没有合帧分支（同 replyFalpResultNumber）；
    //   FalpResult2 走单结果版，合帧分支里写成功码（BV 合帧只看 bResult 真假）
    BvIoReport replyResult(BvCmd eCmd, BvResultKind eKind, const std::vector<BvFrame>& vecPreData = {},
                           const std::vector<std::int32_t>& vecExtras = {});
    // 20261005 ZJH 评审 R4：FALP「结果号」回复（PackRePlcAlignResultNumberInfoFALP，XYD.cpp:40070-40130）：**没有合帧分支**，
    //   任何模式都是 B+52 [码, R] 再补触发；R：结果号 1 → 双字 1 / 单字 3，其它（含 2 = 空盘）→ 双字 −1 / 单字 2（X-30 照抄）
    BvIoReport replyFalpResultNumber(int nResultNumber, const std::vector<BvFrame>& vecPreData = {});
    // 20261005 ZJH 评审 R6：按 PLC 发来的**原始码**回结果（X-55「改为回复失败」开关用：未知 / 已注释 / 握手前的指令没有表项）。
    //   没有合帧分支：任何模式都写 B+52 [原码, R, vecExtras…] 再补触发；单字模式原码超出 int16 编不出（Encode）
    BvIoReport replyRawResult(int nRawCode, BvResultKind eKind, const std::vector<BvFrame>& vecPreData = {},
                              const std::vector<std::int32_t>& vecExtras = {});
    // 20261005 ZJH 评审 R6 / X-55：设计内不回复的那几类（Unknown / Commented / AxisConvertFailed / HandshakeRejected /
    //   HandshakeIgnored）在 bReplyFailInsteadOfSilence 打开时回 [原码, 失败] + 触发，*pbReplied = true；
    //   开关关（缺省，照 BV）或别的类（Normal 由执行体回；VisionSide 2/3/4/66 从来不回）→ 什么都不写，*pbReplied = false
    BvIoReport replySilentAsFailure(const BvCommand& cmd, bool* pbReplied);
    // 20261005 ZJH 带轴回复（FACO 偏移、FALG 绝对位、FTGT/FTGC/FOBJ/FOBC 拍完即对位；失败时照样带轴，S-HSK-10）：
    //   合帧 → 先写 vecPreData，再在 B+50 一帧写满读块长度 [1, 码, R, 0…, a1, a2, a3]（P2…P5 写 0；FOBJ 少 1 见 X-28）；
    //   分体 → vecPreData → MOVE_POS 写轴（按 YXD 排）→ B+52 [码, R] → B+50=1
    BvIoReport replyResultWithAxis(BvCmd eCmd, BvResultKind eKind, const Axis3& axis,
                                   const std::vector<BvFrame>& vecPreData = {});
    // 20261006 ZJH P2-2b 手动选点通知 PLC（S-HSK-12、05 §7.7）：弹框前写 B+56 = 1、结束写 0（单字 B+23），整数值、一帧、不补触发
    //（PackPlcWriteSetManualSearch，XYD.cpp:13568-13610：双字写回复 P2 位 1 个双字，单字写 1 个字）
    BvIoReport writeManualSearchFlag(bool bShow);
    // 20261005 ZJH FCHK 的执行（S-HSK-09）：P1 == 10 → 握手成功、回 [码] + 触发，*pbReplied = true；
    //   P1 ≠ 10 → 照 BV 什么也不回（VA.cpp:4586）；X-55 修正开关打开时回 [码, 失败] + 触发（评审 R6）
    BvIoReport handleFchk(const BvCommand& cmd, bool* pbReplied);

    // ---- MMVA（S-MV-01…07）----
    // 20261005 ZJH 载荷口径（XYD.cpp:16424-16433）：给了前一位置 pPrev 就发「当前 − 前一」（相对量），否则发绝对目标
    static Axis3 mmvaPayload(const Axis3& axisAbs, const Axis3* pPrev);
    // 20261005 ZJH 下发：分体三帧（B+64 轴位 → B+52 码 → B+50=1），合帧一帧（B+50 起 [1, 3, 0×5, X, Y, D]）。
    // 成功返回 true 并把 *pWait 置为 Waiting、开始计时；任一帧失败返回 false、*pWait 为 SendFailed
    bool startMmva(const Axis3& axisAbs, const Axis3* pPrev, BvMmvaWait* pWait);
    // 20261005 ZJH 推进一次：读一次指令块并判定（v0==0 继续；v1≠MMVA 码判失败；v2==成功码判到位；其它判失败），
    // 判完先看是否超时（BV 的顺序：超时即返回、不清 B+0），没超时且已结束才清 B+0。
    // 读超时 / 被拒 / 字数不对只算这一轮没读到；读块发不出去（LinkDown）立即 LinkDown 失败、不清 B+0
    BvMmvaState stepMmva(BvMmvaWait* pWait);
    // 20261005 ZJH 等一个分片：每轮先查停止标志（置位即 Stopped、不清 B+0），再 stepMmva，未结束就休眠轮询间隔；
    // 分片（nSliceMs，钳到 1..50 ms）用完就返回 Waiting，引擎下一拍再调——30 s 的等待绝不阻塞在一次投递里。
    // 注意（评审 R3 改准）：分片只管「两次读之间的等待」，单次调用最坏 = 分片 + 2 笔 I/O（读 + 结束时的清零写），见文件头
    BvMmvaState waitMmva(BvMmvaWait* pWait, const std::atomic<bool>* pStop, int nSliceMs = kBvMaxWaitSliceMs);

    // ---- 视觉状态 B+48（S-HSK-08）----
    void resetHeartbeatClock(std::int64_t nNowMs);                       // 20261005 ZJH 心跳计时起点（工作线程启动延时之后）
    bool heartbeatDue(std::int64_t nNowMs) const;                        // 20261005 ZJH 距上次 > 周期（严格大于）
    // 20261005 ZJH 到期：先让字读写接口重开「超时后一直没恢复」的链路（BV ReOpenComm），选项开时再写 1（每次都写 1，不翻转）。
    // 指令进行中返回 InCommand、什么都不做也不重新计时（评审 R8）
    BvStatusWrite heartbeat(std::int64_t nNowMs, BvIoReport* pReport = nullptr);
    BvStatusWrite writeSuspended(BvIoReport* pReport = nullptr);         // 20261005 ZJH 挂起：只写一次 2（指令进行中返回 InCommand）
    void markRunning() { m_bSuspendWritten = false; }                     // 20261005 ZJH 回到运行：下次挂起再写一次 2
    BvStatusWrite writeExit(BvIoReport* pReport = nullptr);              // 20261005 ZJH 退出：写 3

private:
    // 20261005 ZJH 一串「整数值」（触发、码、R、P、计数）→ 字：双字每值 2 个字；单字每值 1 个字（超出 int16 判失败，QZ-22）
    bool appendScalars(const std::vector<int>& vecValues, QVector<quint16>* pWords) const;
    // 20261005 ZJH 从基址相对寄存器 eStart 起写一串整数值
    bool frameScalars(BvReg eStart, const std::vector<int>& vecValues, BvFrame* pOut) const;
    // 20261005 ZJH 视觉触发帧 B+50（单字 B+20）= 1
    bool frameTrigger(BvFrame* pOut) const;
    // 20261005 ZJH 清 PLC 触发帧 B+0 = 0（双字 1 个双字，单字 1 个字）
    bool frameClearPlcTrigger(BvFrame* pOut) const;
    // 20261005 ZJH 合帧整块：B+50 起 nValues 个值 [1, 码, R, 0…, a1, a2, a3]（轴位在块尾；单字模式轴位各占 2 个字）
    bool frameCombinedBlock(int nCode, int nResult, const std::array<std::int32_t, 3>& anAxis, int nValues, BvFrame* pOut) const;
    // 20261005 ZJH 读块的字 → 值：双字两两拼成 int32（低字在前），单字按 int16 符号扩展
    std::vector<std::int32_t> blockValues(const QVector<quint16>& vecWords) const;
    // 20261005 ZJH 3 个原始轴值 → Axis3（bApplyYxd：X 取 v[1]、Y 取 v[0]；指数跟物理轴，读入 n/10^e 不取整）
    Axis3 unpackXyd(const std::array<std::int32_t, 3>& anRaw, bool bApplyYxd) const;
    // 20261005 ZJH 读一次：失败写报告。bOpenLinkOnReject：被 PLC 拒绝时允许通道补发开链路（只有轮询读指令块为真，评审 R3）
    bool readOnce(int nAddr, int nCount, QVector<quint16>* pWords, BvIoReport* pReport, bool bOpenLinkOnReject);
    // 20261005 ZJH 非轮询读要不要允许开链路：照 BV 不允许；修正开关 bOpenLinkOnAnyRead 打开才允许
    bool otherReadsOpenLink() const { return m_opts.bOpenLinkOnAnyRead; }
    // 20261005 ZJH 无合帧分支的结果块：[vecPreData…] → B+52 [码, R, vecExtras…] → 触发（replyResult 的分体路径、结果号版、原码版共用）
    BvIoReport replySplit(int nCode, int nResult, const std::vector<BvFrame>& vecPreData, const std::vector<std::int32_t>& vecExtras);
    // 20261005 ZJH 写一个视觉状态值
    BvStatusWrite writeStatus(BvVisionStatus eStatus, BvIoReport* pReport);

    IBvWordIo* m_pIo = nullptr;          // 20261005 ZJH 字读写接口（借用）
    BvLinkOptions m_opts;                // 20261005 ZJH 协议形态
    BvRegisterMap m_map;                 // 20261005 ZJH 寄存器地图
    bool m_bSpecialDone = false;         // 20261005 ZJH FCHK 握手已成功（BV 线程局部旗 bSpecialCommSuccess，置上就不再复位）
    std::int64_t m_nLastBeatMs = 0;      // 20261005 ZJH 上次心跳到期的时刻（毫秒）
    bool m_bSuspendWritten = false;      // 20261005 ZJH 本次挂起已写过 2（BV bWrtWorkStatus）
    bool m_bCommandActive = false;       // 20261005 ZJH 评审 R8：有指令在进行中（pollCommand 交出指令 → finishCommand / 下一次 pollCommand）
};

}  // namespace quartz::align
