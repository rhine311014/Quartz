#pragma once
// 20261015 ZJH Q13a-T4 产线控制块（设计 docs/superpowers/specs/2026-10-15-quartz-q13a-line-runtime-design.md §4；参考文档 docs/reference/line-control-block.md）。
// PLC 经一段字块远程控制整条产线：命令码、握手、状态码、错误码与原因、心跳都照 MERLIC 26.03 的 MELSEC 插件字段（《插件与 PLC 之间的通讯》
// 《用于与 PLC 通讯的字段》《错误处理》按页核过），地址按 Quartz 的「基址 + 偏移」排。
// 自己一条线程按周期读 B+0..3；Req 由 0 变非 0 → 回显（Ack = Req，随状态块一起写）→ 交给执行器（组合根投回界面线程给产线运行时）→
// 完成后失败的进错误队列 → 等 PLC 把 Req 清 0 → Ack 清 0。状态块（B+10..21）有变化或心跳到点才写。
// 状态机只由「读」推动：写失败从不改判（主站写超时不等于没送到，Q13a 评审 A-C1）——只把「上次写出去的」清掉，下一拍必定重写。
// 只认 align::IBvWordIo（01 不含 04）；接通信通道的适配器与机器级配置在组合根（LineControlService）
#include "IBvWordIo.h"   // 20261015 ZJH 字读写接口
#include "LineTypes.h"   // 20261015 ZJH 命令、结果、错误码

#include <QElapsedTimer>
#include <QMutex>
#include <QString>
#include <QVector>

#include <atomic>
#include <deque>
#include <functional>
#include <memory>
#include <thread>

namespace quartz::vision {

// 20261015 ZJH 地址表（相对基址 B 的字偏移；32 位值低字在前，同装配 PLC 通用映射）
namespace lcbmap {
inline constexpr int kReq = 0;             // 20261015 ZJH PLC 写：命令码（MERLIC gMV_ReqCommandCode）
inline constexpr int kRecipeInUse = 1;     // 20261015 ZJH PLC 写：配方号有效（gMV_CommandRecipeIdInUse，Q13b）
inline constexpr int kRecipeId = 2;        // 20261015 ZJH PLC 写：配方号（gMV_CommandRecipeId，2 个字，Q13b）
inline constexpr int kReadWords = 4;       // 20261015 ZJH 每拍读 B+0..3
inline constexpr int kAck = 10;            // 20261015 ZJH 视觉写：回显（gMV_AckCommandCode）
inline constexpr int kState = 11;          // 20261015 ZJH 视觉写：状态码（gMV_CurrentState 的按位编码）
inline constexpr int kBits = 12;           // 20261015 ZJH 视觉写：状态位字（Quartz 多给的）
inline constexpr int kErrCause = 13;       // 20261015 ZJH 视觉写：引起错误的命令码（gMV_ErrorCause，自发 = 0）
inline constexpr int kErrCode = 14;        // 20261015 ZJH 视觉写：错误码（gMV_ErrorCode，2 个字）
inline constexpr int kHeartbeat = 16;      // 20261015 ZJH 视觉写：心跳（gMV_Heartbeat，1..65535 循环，0 = 没连）
inline constexpr int kVersion = 17;        // 20261015 ZJH 视觉写：地址表版本
inline constexpr int kRecipeNo = 18;       // 20261015 ZJH 视觉写：当前配方号（2 个字）
inline constexpr int kRecipeCount = 20;    // 20261015 ZJH 视觉写：方案库里的配方数（2 个字，Q13b 填）
inline constexpr int kWriteBase = 10;      // 20261015 ZJH 状态块从这里写
inline constexpr int kWriteWords = 12;     // 20261015 ZJH 状态块字数（B+10..21）
inline constexpr int kSpan = 30;           // 20261015 ZJH 整个块占的字数（B+22..29 保留给 Q13c）
inline constexpr quint16 kBlockVersion = 1;   // 20261015 ZJH 本段的地址表版本
}   // namespace lcbmap

// 20261015 ZJH 控制块要报给 PLC 的产线状态（界面线程推进来）
struct LineStatusSnapshot {
    int     nStateCode = 1;     // 20261015 ZJH MERLIC 状态码（缺省 = 启动中）
    quint16 nBits = linebits::kPreop;   // 20261015 ZJH 状态位
    qint32  nRecipeNo = 0;      // 20261015 ZJH 当前配方号（0 = 不在方案库里 / 不知道）
    qint32  nRecipeCount = 0;   // 20261015 ZJH 配方数（Q13b）
};

class LineControlBlock {
public:
    using DoneFn = std::function<void(const LineResult& res)>;   // 20261015 ZJH 命令完成（任意线程调）
    // 20261015 ZJH 执行器：把命令交给产线运行时（组合根投回界面线程），完成时调 fnDone。本类不认识运行时
    using ExecuteFn = std::function<void(LineCommand eCmd, const LineArgs& args, DoneFn fnDone)>;

    // 20261015 ZJH pIo 借用（组合根保证比控制块活得久）；nPollMs 钳到 [5, 1000]，nHeartbeatMs 钳到 [100, 10000]
    LineControlBlock(align::IBvWordIo* pIo, int nBase, int nPollMs, int nHeartbeatMs, ExecuteFn fnExecute);
    ~LineControlBlock();   // 20261015 ZJH 停（同 stop）
    LineControlBlock(const LineControlBlock&) = delete;
    LineControlBlock& operator=(const LineControlBlock&) = delete;

    // 20261015 ZJH 单笔最多读写的字数（状态块一次写 12 个字）——组合根拿它核通道上限
    static int requestWords();

    bool start(QString* pErr);    // 20261015 ZJH 起轮询线程（已起返回假）；状态机回到「起控制块第一拍」
    // 20261015 ZJH 停并等线程退出（幂等），然后写一次停机状态：状态码 2、状态位 0、回显 0、心跳 0（MERLIC：心跳 0 = 没连）
    void stop();
    void pollOnce();              // 20261015 ZJH 走一拍（轮询线程调；用例可在 start 之前同步调）

    void setStatus(const LineStatusSnapshot& st);    // 20261015 ZJH 任意线程：要报的产线状态
    // 20261015 ZJH 任意线程：报一个自发错误（不是本控制块下的命令引起的：开机装配失败、重装 / 换型后装配失败或没恢复运行、主从推送后重装失败……），
    // 原因命令码 0。PLC 自己下的命令（含复位）失败随命令结果报、带原因命令码，不走这里；界面下的命令失败不报（Q13a 评审 B-I8）
    void raiseError(quint32 nCode);

    bool    commandInFlight() const { return m_bInFlight.load(); }   // 20261015 ZJH 命令交出去了、还没回（用例与诊断看；组合根按出错来源过滤，不靠它）
    bool    linkOk() const { return m_bLinkOk.load(); }              // 20261015 ZJH 最近一拍读写成没成
    QString linkError() const;                                       // 20261015 ZJH 最近一次读写失败的原文（界面 tooltip）
    quint32 shownErrorCode() const;                                  // 20261015 ZJH 此刻显示给 PLC 的错误码
    int     pendingErrors() const;                                   // 20261015 ZJH 队列里还没确认的错误条数
    // 20261015 ZJH 只给用例：把心跳计数拨到指定值（核 65535 → 1 的回绕；只在没起线程时调）
    void    setHeartbeatForTest(quint16 nValue) { m_nHeartbeat = nValue; }
    quint16 heartbeatForTest() const { return m_nHeartbeat; }        // 20261015 ZJH 只给用例：此刻的心跳计数

private:
    enum class Phase { Init, Idle, Busy, Done };   // 20261015 ZJH 起控制块第一拍 / 空闲 / 命令在执行 / 已完成、等 PLC 清 Req
    struct ErrItem {
        quint32 nCode = 0;   // 20261015 ZJH 错误码
        int     nCause = 0;  // 20261015 ZJH 引起它的命令码（自发 = 0）
    };
    // 20261015 ZJH 执行器回调与轮询线程之间的交接箱（共享所有权：控制块先没了，晚到的回调也只写进箱子，不碰控制块）
    struct ResultBox {
        QMutex     mutex;           // 20261015 ZJH 锁
        quint64    nWantId = 0;     // 20261015 ZJH 在等哪一条（序号）
        bool       bReady = false;  // 20261015 ZJH 结果到了
        LineResult result;          // 20261015 ZJH 结果
    };

    bool writeBlock(bool bForce);                    // 20261015 ZJH 状态块有变化 / 心跳到点 / 强制 时写；写失败返回假
    QVector<quint16> composeBlock(int nAck, int nState, quint16 nBits, quint16 nHeartbeat);   // 20261015 ZJH 拼 12 个字
    void pushErrorLocked(quint32 nCode, int nCause);   // 20261015 ZJH 进错误队列（上限 16，满了丢最旧）
    void setLink(bool bOk, const QString& strMsg = QString());   // 20261015 ZJH 记通断（失败限频写日志）

    align::IBvWordIo*  m_pIo;                 // 20261015 ZJH 字读写（借用）
    int                m_nBase;               // 20261015 ZJH 基址
    int                m_nPollMs;             // 20261015 ZJH 轮询周期
    int                m_nHeartbeatMs;        // 20261015 ZJH 心跳周期
    ExecuteFn          m_fnExecute;           // 20261015 ZJH 执行器
    // ---- 轮询线程独占（线程停了以后 stop 独占）----
    Phase              m_phase = Phase::Init; // 20261015 ZJH 状态机
    int                m_nAck = 0;            // 20261015 ZJH 要写的回显
    quint16            m_nHeartbeat = 0;      // 20261015 ZJH 心跳计数（0 = 还没写过）
    QElapsedTimer      m_hbClock;             // 20261015 ZJH 心跳计时
    QVector<quint16>   m_vecLastWritten;      // 20261015 ZJH 上一次写出去的状态块（没变不重写）
    quint64            m_nSeq = 0;            // 20261015 ZJH 命令序号
    bool               m_bViolationLogged = false;   // 20261015 ZJH 违反握手只记一次日志
    // 20261015 ZJH Q13a 评审疑点 Q1：读写断过（PLC 掉电重启、网线拔插）——恢复后的第一次成功读，空闲时读到的非 0 命令按遗留命令处理、不执行
    //（保持型寄存器里留着的 5 / 6 / 7 重连后不能被当成新命令）
    bool               m_bLinkWasLost = false;
    std::shared_ptr<ResultBox> m_pBox = std::make_shared<ResultBox>();   // 20261015 ZJH 结果交接箱
    // ---- 跨线程（m_mutex 保护）----
    mutable QMutex       m_mutex;             // 20261015 ZJH 保护下面三样
    LineStatusSnapshot   m_status;            // 20261015 ZJH 要报的产线状态
    std::deque<ErrItem>  m_dequeErr;          // 20261015 ZJH 没确认的错误（显示队头）
    bool                 m_bStarted = false;  // 20261015 ZJH 起过（错误码从 0 变 1）
    QString              m_strLinkErr;        // 20261015 ZJH 最近一次读写失败原文
    std::atomic<bool>    m_bInFlight{false};  // 20261015 ZJH 命令在执行
    std::atomic<bool>    m_bLinkOk{false};    // 20261015 ZJH 最近一拍读写成没成
    int                  m_nLinkFailLogged = 0;   // 20261015 ZJH 连续失败已记的条数（限频）
    std::thread          m_thread;            // 20261015 ZJH 轮询线程
    std::atomic<bool>    m_bStop{false};      // 20261015 ZJH 停止旗
};

}   // namespace quartz::vision
