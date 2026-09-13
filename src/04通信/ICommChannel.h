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
#include "ITransport.h"
#include <QByteArray>
#include <QString>
#include <QVector>

namespace quartz::comm {

class ICommChannel {
public:
    virtual ~ICommChannel() = default;

    virtual QString   name() const = 0;
    virtual LinkState state() const = 0;

    virtual bool readWords(int nAddr, int nCount, QVector<quint16>* pOut, QString* pErr) = 0;
    virtual bool writeWords(int nAddr, const QVector<quint16>& words, QString* pErr) = 0;

    // 20260913 ZJH 字节通道：发送结果算子用。从站通道一律返回 false 并写「从站通道不发字节」——
    // 从站是被动应答的角色，它没有「主动发一条报文」这个语义
    virtual bool sendBytes(const QByteArray& data, QString* pErr) = 0;
};

}   // namespace quartz::comm
