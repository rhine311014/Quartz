#pragma once
// ============================================================================
// 20261012 ZJH Q9a-T3 假机械手控制器：本机 TCP 服务端，一行一问一答（照 FakePlc 的做法）。
// 收到的每一行（去掉 \r\n）交给 fnRespond，回一串（第一行通常是应答，后面的按各自延迟发——到位行、请求行）；
// 也能主动推一行（机器人请求 REQ…）、断开连接、装哑（收下不回）。收到的行都记下来（核「不重发」）。
// 线程：内部起自己的 QThread 跑事件循环，socket 活在那条线程；对外的方法全部加锁 / 投递，可以从用例线程随便调
//（被测的文本通道在自己的工作线程上读写，与夹具不同线程）。属于测试夹具，只被 quartz_tests 编译
// ============================================================================
#include "AsmMemoryLineIo.h"   // AsmScriptLine：一行 + 延迟

#include <QByteArray>
#include <QList>
#include <QString>
#include <QVector>
#include <functional>
#include <memory>

namespace quartz::test {

class FakeRobot {
public:
    FakeRobot();
    ~FakeRobot();
    FakeRobot(const FakeRobot&) = delete;
    FakeRobot& operator=(const FakeRobot&) = delete;

    bool    listen(QString* pErr);   // 20261012 ZJH 端口由 OS 挑
    quint16 port() const;
    void    stop();

    // 20261012 ZJH 收到一行 → 回一串（从收到那一刻算延迟）；在夹具线程上调，里面别调 stop
    void setResponder(std::function<QVector<AsmScriptLine>(const QByteArray& line)> fn);
    // 20261012 ZJH 收尾闸门：回完立即的行（应答）之后在夹具线程上做的慢活（重画场景）；带延迟的行（到位行）从它做完起算
    void setAfterReply(std::function<void(const QByteArray& line)> fn);
    void push(int nDelayMs, const QByteArray& line);   // 20261012 ZJH 主动推一行（对当前连接；加 \r\n）
    void pushRaw(int nDelayMs, const QByteArray& bytes);   // 20261012 ZJH 原样推字节（不加结束符：拼半行、换结束符）
    void dropNow();                                     // 20261012 ZJH 断开当前连接（拔网线）
    void pushAndClose(const QByteArray& line);          // 20261012 ZJH Q9a 评审 A-T1：发一行（加 \r\n）后马上优雅关连接
    void setSilent(bool b);                             // 20261012 ZJH 收下不回
    QList<QByteArray> received() const;                 // 20261012 ZJH 收到的每一行
    QByteArray rawReceived() const;                     // 20261012 ZJH 收到的原始字节（核结束符）
    int  countReceived(const QByteArray& prefix) const;  // 20261012 ZJH 收到几行以 prefix 开头的
    bool connected() const;                             // 20261012 ZJH 有客户端连着
    int  connections() const;                           // 20261012 ZJH 一共连进来过几次

private:
    class Impl;
    std::unique_ptr<Impl> m_pImpl;
};

}   // namespace quartz::test
