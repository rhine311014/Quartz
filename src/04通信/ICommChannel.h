#pragma once
// 20260913 ZJH M4 通信通道的共同面。主站与从站两种形态共用它，算子只认通道名、不认形态。
//
// 两种形态的延迟特性差一个数量级以上，用的时候要清楚：
//   MasterChannel（主站）：Quartz 主动连 PLC，一次读写 = 一次网络往返，毫秒级。
//   SlaveChannel（从站）：Quartz 监听端口维护寄存器映像，算子读写只是加锁碰一段内存，
//                        不进网络、不换线程，亚微秒级。PLC 在自己的扫描周期里来取。
// 高速产线上「视觉算完立刻要给运动轴」的场合应当用从站形态。
//
// 线程：三个方法都可能在**任意线程**被调用（工位线程、界面线程、本地试跑线程），
// 实现必须自己保证线程安全
#include "CommErrorKind.h"   // 20261005 ZJH BV 复刻 P1-2：读写失败的分类（可选出参）
#include "ITransport.h"
#include <QByteArray>
#include <QString>
#include <QVector>

namespace quartz::comm {

// 20261031 ZJH 通信通道共同面：按整数地址读写字、发字节，主站与从站各自实现
class ICommChannel {
public:
    virtual ~ICommChannel() = default;  // 20261031 ZJH 虚析构：通道池经基类指针持有并销毁通道

    virtual QString   name() const = 0;  // 20261031 ZJH 通道名，算子按它找通道
    virtual LinkState state() const = 0;  // 20261031 ZJH 链路当前状态

    // 20261005 ZJH BV 复刻 P1-2：读写多一个**可选**出参 pKind——失败时写失败分类、成功时写 None，传空不写。
    // 带缺省实参，原有四参数的调用点（通道池、算子经 abi 的那一层）一行不用改；覆盖方必须写同样的缺省值
    virtual bool readWords(int nAddr, int nCount, QVector<quint16>* pOut, QString* pErr,
                           CommErrorKind* pKind = nullptr) = 0;
    // 20261031 ZJH 从 nAddr 起连续写 words：失败返回假并写 pErr，pKind 非空时回失败分类
    virtual bool writeWords(int nAddr, const QVector<quint16>& words, QString* pErr,
                            CommErrorKind* pKind = nullptr) = 0;
    // 20261102 ZJH 决定 U2 删 BV：原来的 reopenIfFaulted（BV 心跳里的 ReOpenComm）随「超时不断链」口径删了——主站超时当场就断链重连

    // 20261005 ZJH BV 复刻 P1-2：一次读 / 写最多几个字。通道**不自动拆包**（超了就编码失败），
    // BV 语义层按它（与 BV 的 MaxWriteRegAddrNum）自己分包，所以必须能问到。主站 = 协议上限，从站 = 映像字数
    virtual int maxWordsPerRequest() const = 0;

    // 20260913 ZJH 字节通道：发送结果算子用。从站通道一律返回 false 并写「从站通道不发字节」——
    // 从站是被动应答的角色，它没有「主动发一条报文」这个语义
    virtual bool sendBytes(const QByteArray& data, QString* pErr) = 0;
};

}   // namespace quartz::comm
