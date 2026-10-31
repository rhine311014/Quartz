#pragma once
// 20260914 ZJH HC9-T1：硬触发从机的件号发号器（架构文档 §8.6「硬触发从机用触发计数对齐件号」）。
//
// **为什么需要它**：硬触发的工位是相机自己被 Line0 打出来的，主机根本没发过触发，
// 于是那些帧上的 `nPartNo` 恒为 0——而件号汇总对 0 的约定是「未知」，那些结果整条被扔掉。
// 从机因此要自己给帧编号，而编号必须与主机那边的 PLC 件号**同一套**，否则汇总时对不上。
//
// 对齐靠一条 `PartBase` 消息：主机说「你下一次触发是第 N 件」，从机从 N 开始往下数。
// 数的是**相机触发次数**，不是工位跑了多少轮——一次触发就是一件，一台相机喂三个工位时
// 那三个工位本来就该拿到同一个件号。
//
// **没对齐过就发 0**（= 未知），不瞎猜一个起点：猜出来的号与主机对不上，而汇总会把
// 「对不上的号」当成另一件，结果是全线判定全是「缺席」——那比干脆说「未知」难查得多。
//
// 线程：`next()` 在相机回调线程上调，`setBase()` 在链路线程上调，所以带锁。
// 锁的粒度是一次整数自增，代价可以忽略（相机回调本来就在做一次内存拷贝与 HALCON 建图）。
#include <QMutex>
#include <QtGlobal>

namespace quartz::link {

// 20261031 ZJH 硬触发从机自己给相机触发编件号，起点由主机的 PartBase 消息对齐
class PartSequencer {
public:
    // 20260914 ZJH 「下一次触发是第 nNextPartNo 件」。主机在链路上线时与显式复位时各发一次。
    // 传 0 = 撤销对齐，之后 next() 恒返回 0
    void setBase(quint64 nNextPartNo) {
        QMutexLocker locker(&m_mutex);  // 20261031 ZJH 与相机回调线程上的 next 互斥
        m_bHasBase = nNextPartNo != 0;  // 20261031 ZJH 给了非 0 的起点才算对齐过，0 表示撤销对齐
        m_nNext = nNextPartNo;          // 20261031 ZJH 下一次触发要发出的件号
        m_nIssued = 0;                  // 20261031 ZJH 重新对齐后已发计数从头算
    }

    // 20260914 ZJH 取下一个件号。没对齐过返回 0（Frame.h 对 0 的约定是「未知」）
    quint64 next() {
        QMutexLocker locker(&m_mutex);  // 20261031 ZJH 与链路线程上的 setBase 互斥
        if (!m_bHasBase) return 0;      // 20261031 ZJH 没对齐过一律发 0，表示件号未知
        ++m_nIssued;                    // 20261031 ZJH 已发件号计数加一
        return m_nNext++;               // 20261031 ZJH 返回本次件号，并把下一个号往后推一
    }

    bool    hasBase() const { QMutexLocker locker(&m_mutex); return m_bHasBase; }  // 20261031 ZJH 是否已被主机对齐过起点
    // 20260914 ZJH 已经发出去的最后一个号；一个都没发过时是 0
    quint64 lastIssued() const { QMutexLocker locker(&m_mutex); return m_nIssued == 0 ? 0 : m_nNext - 1; }
    quint64 issuedCount() const { QMutexLocker locker(&m_mutex); return m_nIssued; }  // 20261031 ZJH 自上次对齐以来已发出的件号个数

private:
    mutable QMutex m_mutex;  // 20261031 ZJH 保护下面三个字段，const 查询里也要加锁所以是 mutable
    bool           m_bHasBase = false;  // 20261031 ZJH 是否收到过非 0 的起点
    quint64        m_nNext = 0;         // 20261031 ZJH 下一次触发要发的件号
    quint64        m_nIssued = 0;       // 20261031 ZJH 本次对齐以来已发出的件号个数
};

}
