#pragma once
// 20260913 ZJH M4-P2 Task9：假 PLC 测试夹具。本机 TCP 服务端，按三种方言应答，并能主动注入故障。
//
// 它**自己维护一片寄存器**，读写都落到那片上，所以「写进去再读回来」是真往返而不是回声——
// 回声式的假设备能让编码与解码一起错却照样对上，那种用例是假绿。
//
// 线程：内部起自己的 QThread 跑事件循环，socket 活在那条线程；对外的方法全部加锁，
// 可以从用例线程随便调。这一点是必须的——被测的 MasterChannel 用的是阻塞 waitForXxx，
// 它不跑完整事件循环，假 PLC 与它同线程的话信号永远派发不到（TestTransport 里踩过）。
//
// 它属于测试夹具，不进生产库：放在 src/tests 下，只被 quartz_tests 编译
//
// 20261005 ZJH BetterVision 对位复刻 P1-2（A 阶段 第 7 条）扩展，**不改原有行为**（原用例一个字不动照样过）：
//   · PcLink 方言按请求后缀应答：带 .H 回 4 位大写十六进制（BV 口径，即「PcLinkBv 方言」），无后缀照旧回 5 位十进制；
//     应答结束符可配（缺省 CR，BV 现场是 CR LF）。不另加 Dialect 枚举值——TestFakePlcLoop 对 Dialect 的 switch 没写 default，
//     加值会触发 C4062，而那个文件按约定不改；按后缀分口径也正是真 KV 的行为；
//   · 串口 62 的开链路：setLinkClosed 后除 CR 外一律回 E1，收到 CR 回 CC 并打开；
//   · 请求原文 / 应答原文按笔记录（golden 比对用）；
//   · 写入钩子 + 延时改寄存器（脚本 PLC：收到 MMVA 触发后改 B+0… 表示到位）；
//   · 应答延时、迟到重复帧、第 N 笔失败（静默 / 断开 / 拒绝）；
//   · 回放模式：给定 [期望请求, 固定应答] 序列，逐笔比对，不符即记录并停止应答；
//   · UDP 形态（listenUdp，服务协议号 36）：每个数据报是一笔请求，应答发回来源地址
#include <QByteArray>
#include <QList>
#include <QMutex>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QtGlobal>
#include <atomic>
#include <functional>
#include <memory>

namespace quartz::test {

class FakePlc {
public:
    enum class Dialect { ModbusTcp, Mc3e, PcLink };

    // 20261005 ZJH 第 N 笔请求的故障形态
    enum class FailKind {
        Silent,   // 收下不回（造超时）
        Drop,     // 不回并断开连接（造对端断开；UDP 形态下等同 Silent）
        Nak       // 回本方言的拒绝应答（PcLink E0、MC 结束码 0xC059、Modbus 异常码 4）
    };

    // 20261005 ZJH 回放的一步：期望收到的请求原文（含结束符，逐字节比）与收到后回的应答原文（空 = 不回）
    struct ReplayStep {
        QByteArray expectRequest;   // 期望请求
        QByteArray response;        // 固定应答
    };

    // 20261005 ZJH 写入钩子：一笔写请求落进寄存器**之后**、回写应答**之前**，在夹具线程里调。
    // 里面可以调 peek / poke / pokeAfter 改寄存器（模拟 PLC 程序）；不能调 stop（会自己等自己）
    using WriteHook = std::function<void(int nAddr, const QVector<quint16>& words)>;

    explicit FakePlc(Dialect dialect, int nRegisters = 1024);
    ~FakePlc();

    FakePlc(const FakePlc&) = delete;
    FakePlc& operator=(const FakePlc&) = delete;

    bool    listen(QString* pErr);   // 20260913 ZJH 端口由 OS 挑，用例不必操心占用
    // 20261005 ZJH UDP 形态：绑本机 OS 挑的端口，每个数据报当一笔请求（与 listen 二选一，只能调一次）
    bool    listenUdp(QString* pErr);
    quint16 port() const;
    void    stop();

    // ---- 故障注入 ----
    void dropNow();                       // 主动断开当前连接（拔网线）
    void setSilent(bool b);               // 收下请求但不应答（PLC 卡死 / 报文丢失）
    void setSplitFrames(bool b);          // 应答拆两半发，中间隔一拍（半包）
    void setCoalesceFrames(bool b);       // 一次 write 里塞两帧（粘包）
    void setExceptionCode(int n);         // 非 0 时一律回异常应答（PLC 报错）
    // 20261005 ZJH BV 复刻扩展
    void setResponseDelayMs(int n);       // 每笔应答推迟 n ms 再发（PLC 扫描慢）；0 = 立即
    void setLateDuplicateMs(int n);       // 应答发出 n ms 后再把同一应答发一遍（迟到重复帧）；0 = 不发
    void failNth(int nRequest, FailKind kind);   // 第 nRequest 笔（从 1 起，按收到的请求计）按 kind 失败；可设多笔
    void setLinkClosed(bool b);           // PcLink：链路未开（PLC 重启后），除 CR 外一律回 E1；收到 CR 回 CC 并打开
    void setPcLinkTerminator(const QByteArray& term);   // PcLink 应答结束符，缺省 "\r"；BV 现场 "\r\n"

    // ---- 脚本 PLC ----
    void setWriteHook(WriteHook fn);      // 见 WriteHook；传空函数取消
    // 20261005 ZJH 延时改寄存器：nDelayMs 后在夹具线程里 poke（PLC 走位耗时）；可在钩子里调。夹具没在跑时立即 poke
    void pokeAfter(int nDelayMs, int nAddr, const QVector<quint16>& words);

    // ---- 回放模式 ----
    void        setReplay(const QList<ReplayStep>& steps);   // 进入回放模式（不碰寄存器），从第 0 步开始
    QStringList replayErrors() const;     // 不符 / 多出的请求，一条一句；空 = 至今全部吻合
    int         replayConsumed() const;   // 已吻合并应答了几步

    // ---- 观测与预置 ----
    int              requestCount() const;
    // 20261005 ZJH 评审 R1/R2：客户端建立过几次连接（TCP 按接受的连接计；UDP 按来源端口变化计——传输重开会换本地端口）。
    // 用来钉「超时不断链」：一次读超时之后连接数不变；心跳重开之后加一
    int              connectionCount() const;
    QVector<quint16> peek(int nAddr, int nCount) const;
    void             poke(int nAddr, const QVector<quint16>& words);
    // 20261005 ZJH 收到的请求原文（按帧，含结束符）与每笔对应的应答原文（不回的记空；迟到重复帧不记）
    QList<QByteArray> requestLog() const;
    QList<QByteArray> responseLog() const;
    void              clearLogs();

    // 20261005 ZJH 把报文变成一行可读文字：全是可打印 ASCII（含 CR / LF）时转义成 \r \n，否则按十六进制逐字节空格分隔。
    // 用例失败信息与回放不符记录共用
    static QString printable(const QByteArray& bytes);

private:
    class Impl;
    std::unique_ptr<Impl> m_pImpl;
};

}   // namespace quartz::test
