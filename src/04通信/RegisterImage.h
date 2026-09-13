#pragma once
// 20260913 ZJH M4-P3 Task10：从站的保持寄存器映像。
//
// 两条线程会碰它：
//   算子线程写（经 SlaveChannel::writeWords，在**调用者线程**直接执行，不换线程不进网络）
//   通道线程读（应答 PLC 的 FC03）
// 用读写锁：读多写少，且写是短临界区的 memcpy 语义。
//
// 【越界一律拒绝，绝不夹紧后照写】夹紧会让 PLC 读到一半新一半旧的数——那比直接报错危险得多，
// 因为它看着像一次成功的读取。
//
// v1 只做保持寄存器一种区，线圈与离散量区不做（缺口存档里没有需要它们的条目）
#include <QReadWriteLock>
#include <QString>
#include <QVector>
#include <QtGlobal>

namespace quartz::comm {

class RegisterImage {
public:
    explicit RegisterImage(int nSize);

    int size() const { return static_cast<int>(m_words.size()); }

    bool read(int nAddr, int nCount, QVector<quint16>* pOut, QString* pErr) const;
    // 20260913 ZJH 一次 write 的 N 个字在**一把写锁内**完成：PLC 侧读到的要么全是旧值要么全是新值。
    // 逐字加锁写会让对方读到半新半旧的一组数——对「X 坐标 + Y 坐标」这类成对的量是致命的
    bool write(int nAddr, const QVector<quint16>& words, QString* pErr);

private:
    mutable QReadWriteLock m_lock;
    QVector<quint16>       m_words;
};

}   // namespace quartz::comm
