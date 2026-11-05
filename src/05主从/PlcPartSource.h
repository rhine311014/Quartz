#pragma once
// 20260914 ZJH HC8-T1：**线级件号源**——从 PLC 的件号寄存器读出「现在是第几件」（架构文档 §8.6：
// 「每个触发周期一个件号，来源是 PLC 件号寄存器或主机计数器」，用户 2026-09-14 裁定走**寄存器**）。
//
// ======================= 与 `04通信/CommTrigger` 的分界 =======================
// 两者都在 §8.6 里，但不是一回事，别合并：
//   * `CommTrigger`（通讯线 M4-T4，尚未落地）：**报文**转软触发，**逐工位**——
//     `TriggerMode::Comm` 的工位各自匹配一条 ASCII 报文（`T,1234\r`）并从里面抠件号。
//   * 本类：读一个**寄存器**，出**线级**件号——一个件号驱动全线（本机工位与从机工位一起），
//     结果再按这个件号汇总成全线判定。它不解析任何报文，只调 `ICommAccess::readWords`。
// 依赖上也分得开：本类只认 `abi::ICommAccess`（在 abi 里），**不依赖 `04通信`**，
// 于是 `05主从/README.md` 第 ① 条约束仍然成立。
// ============================================================================
//
// **本类不自己起线程**（与本目录其余各类同款）：`tick(nNowUs)` 由拥有者按节拍调。
// 但拥有者必须给它**一条自己的线程**——`readWords` 走主站通道时是一次网络往返，
// PLC 掉线时最长要等满请求时限（通信层上界 2000 ms）。放在界面线程上调，
// PLC 一拔网线整个界面就冻住。`LinkAssembler` 为此单开一条线程。
#include "ICommAccess.h"
#include "LogThrottle.h"
#include <QMutex>
#include <QString>
#include <QtGlobal>
#include <functional>

namespace quartz::link {

// 20261031 ZJH 线级件号源：轮询 PLC 件号寄存器，件号变了就出一件
class PlcPartSource {
public:
    // 20261031 ZJH 件号源参数，由方案的 partSource 段换算而来
    struct Config {
        QString strChannel;          // 通道名，与方案 comm 段里的一致
        int     nAddress = 0;        // 件号寄存器地址
        // 20260914 ZJH 1 = 16 位（0..65535），2 = 32 位。一条 10 fps 的线跑一天是 86 万件，
        // 16 位一天回绕十几次——回绕本身不是问题（见下面「倒退」的处置），但 32 位省心得多
        int     nWords = 1;
        bool    bHighWordFirst = true;   // 32 位时的字序。PLC 各家不同，所以可配而不是猜
        int     nPollMs = 20;            // 架构文档 §7：边沿轮询缺省 20 ms
        // 20260914 ZJH 这个值表示「当前没有件」，读到它不触发。多数线体在两件之间会把
        // 寄存器清零，不把 0 排除的话每两件之间都会多触发一次
        quint64 nIdleValue = 0;
    };

    // 20261031 ZJH 件号源的累计计数，界面要显示漏件数
    struct Stats {
        quint64 nPolls        = 0;   // 20261031 ZJH 已轮询的次数
        quint64 nReadFailures = 0;   // 读不到（PLC 掉线 / 超时）。连着涨就是链路问题
        quint64 nParts        = 0;   // 真正出去的件数
        quint64 nDuplicates   = 0;   // 读到与上一件相同的值：正常，边沿检测靠它挡住
        // 20260914 ZJH 件号跳变超过 1 ⇒ 中间那些件**本线一次都没检**。
        // 架构文档 §7 对 CommTrigger 的要求是「漏触发计数必须在屏上可见」，这里同理：
        // 漏了而没人知道，等于给一批没检过的件盖了合格章
        quint64 nMissed       = 0;
        // 20260914 ZJH 件号变小：PLC 复位、换班清零、或者 16 位回绕。**照常当新件触发**——
        // 复位是合法操作，把它当错误丢掉会让复位之后整条线不再出件
        quint64 nRewinds      = 0;
        quint64 nLastPartNo   = 0;  // 20261031 ZJH 最近出去的那一件的件号
        qint64  nLastPartUs   = 0;  // 20261031 ZJH 最近出件的时刻，主机时钟微秒
    };

    // 20260914 ZJH 出一件。nAtUs 是**读到它的时刻**（主机时钟），随触发一起发给从机，
    // 从机按时钟偏移折算——这是 TimeSync 那一套的消费点
    using PartFn = std::function<void(quint64 nPartNo, qint64 nAtUs)>;

    // 20261031 ZJH cfg 是件号源参数，comm 是读 PLC 的通讯访问接口（借用不持有）
    PlcPartSource(const Config& cfg, abi::ICommAccess& comm);

    void setPartSink(PartFn fn) { m_sink = std::move(fn); }  // 20261031 ZJH 接收出件的回调，tick 线程上被调
    // 20260914 ZJH 推进一拍。没到轮询周期就直接返回，所以拥有者可以比 nPollMs 调得更勤
    void tick(qint64 nNowUs);

    // 20260914 ZJH HC10：**带锁**。tick() 在件号源自己那条线程上写这些数，而界面线程要读它们
    // 上屏（架构文档 §7：「漏触发计数必须在屏上可见」）——不加锁就是一次跨线程读撕裂的结构体，
    // Release 版上表现为屏幕上偶尔闪一个不可能的数字，而那种缺陷没人会去怀疑是统计本身
    Stats stats() const { QMutexLocker locker(&m_statsMutex); return m_stats; }
    const Config& config() const { return m_cfg; }  // 20261031 ZJH 返回构造时给的参数

private:
    // 20261031 ZJH 读一次件号寄存器并按字数和字序拼成件号，读失败写 pErr
    bool readPartNo(quint64* pOut, QString* pErr);

    mutable QMutex         m_statsMutex;   // 只护 m_stats：tick 线程写、界面线程读
    Config                 m_cfg;          // 20261031 ZJH 构造时给的参数
    abi::ICommAccess*      m_pComm;        // 20261031 ZJH 读寄存器用的通讯接口，借用
    PartFn                 m_sink;         // 20261031 ZJH 出件回调
    Stats                  m_stats;        // 20261031 ZJH 累计计数，受 m_statsMutex 保护
    qint64                 m_nNextPollUs = 0;           // 20261031 ZJH 下一次该轮询的时刻
    // 20261031 ZJH 下面这个标志为假时不做重复、倒退、跳号判断，第一次读到的非空闲值直接当新件出
    bool                   m_bHasLast = false;          // 20261031 ZJH 是否已读到过一个有效值（假时不比较上一次的值）
    quint64                m_nLast = 0;                 // 20261031 ZJH 上一次读到的件号值，用于边沿检测
    vision::LogThrottle    m_readThrottle{5'000'000};   // 读失败刷屏没意义，5 s 一条
};

}
