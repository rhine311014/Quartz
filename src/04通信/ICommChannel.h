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

    // 20261005 ZJH BV 复刻 S-FRM-02（评审 R3）：读，但被 PLC 拒绝时**不**补发开链路。
    // readWords 在协议要求时（串口 62 收到 E1）会补发一条开链路报文；BV 只在「轮询读指令块」时这样做（VA.cpp:6856-6883），
    // MMVA 等到位读、读轴位收到 E1 只算这一笔失败。缺省实现等同 readWords（没有开链路这回事的通道，如从站）；覆盖方写同样的缺省值
    virtual bool readWordsNoLinkOpen(int nAddr, int nCount, QVector<quint16>* pOut, QString* pErr,
                                     CommErrorKind* pKind = nullptr) {
        return readWords(nAddr, nCount, pOut, pErr, pKind);   // 20261005 ZJH 缺省：与普通读相同
    }

    // 20261005 ZJH BV 复刻 S-FRM-05（评审 R1/R2）：BV 心跳里的 ReOpenComm——上一笔超时之后一直没恢复，就把链路关掉重开
    // （BVA.cpp:30864-30866：状态 ∉ {成功, 停止} 才 OpenComm）。只投递、不等结果。
    // 缺省什么都不做：从站没有链路可重开；超时当场就断链重连的主站（缺省口径）也用不着
    virtual void reopenIfFaulted() {}

    // 20261005 ZJH BV 复刻 P1-2：一次读 / 写最多几个字。通道**不自动拆包**（超了就编码失败），
    // BV 语义层按它（与 BV 的 MaxWriteRegAddrNum）自己分包，所以必须能问到。主站 = 协议上限，从站 = 映像字数
    virtual int maxWordsPerRequest() const = 0;

    // 20260913 ZJH 字节通道：发送结果算子用。从站通道一律返回 false 并写「从站通道不发字节」——
    // 从站是被动应答的角色，它没有「主动发一条报文」这个语义
    virtual bool sendBytes(const QByteArray& data, QString* pErr) = 0;
};

}   // namespace quartz::comm
