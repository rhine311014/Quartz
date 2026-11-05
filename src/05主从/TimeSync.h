#pragma once
// 20260913 ZJH HC6-T7：时钟偏移估计（架构文档 §8.4 的四时间戳往返法）。主机侧。
//
//   t1 主发 → t2 从收 → t3 从回 → t4 主收
//   偏移 = ((t2−t1) + (t3−t4)) / 2      往返 = (t4−t1) − (t3−t2)
//
// **为什么需要它**：从机上报的每条记录都带着**从机自己的**时间戳。两台机的单调时钟各自
// 从开机起算，差多少完全是随机的。不折算的话，主机把三个工位的结果按时间排序会排出
// 一个与现实无关的顺序——而那正是追溯时唯一能依靠的东西。
//
// ======================= 三条决定 =======================
// **① 只报偏移，绝不动本机时钟。** 消费者自己加。本进程里所有耗时测量（节拍、P99、
// 看门狗、队列年龄）都建立在单调时钟上，把它拨一下等于让那些数全部失真一次。
//
// **② 取往返**最小**的那个样本，不取平均。** 网络排队只会让往返**变长**，所以往返最小的
// 那一次受排队噪声最少、偏移也最准。取平均的话，一次 GC 停顿或一次网络抖动就能把估计
// 整体带偏，而且**再也回不来**——平均把坏样本永久地掺了进去。这也是 NTP 的做法。
//
// **③ 非对称延迟测不出来，这是方法本身的局限，不是缺陷。** 去程 10 ms 回程 0 ms 会让
// 偏移估计偏 5 ms，而四个时间戳里没有任何信息能把它分辨出来。用例专门钉住这个已知误差
// （见 TestTimeSync ③），免得后来者把它当成 bug 去「修」。要做得更准只能换物理层手段
// （硬触发同步线、PTP 硬件时间戳），那是另一个数量级的工程。
// =======================================================
#include "LinkMessage.h"
#include "LinkSession.h"
#include <QHash>
#include <QList>
#include <QtGlobal>

namespace quartz::link {

// 20261031 ZJH 主机侧的对时器：定期发 TimeSync，按回来的四个时间戳估从机时钟偏移
class TimeSync {
public:
    // 20261031 ZJH 对时参数，缺省值来自架构文档
    struct Config {
        int    nIntervalMs    = 10'000;    // 多久问一次，**架构文档 §8.4 的缺省**（每 10 秒一次）
        int    nWindow        = 8;         // 保留最近几个样本，从中取往返最小的
        // 20260913 ZJH 往返超过它的样本直接丢：那一次明显排过队，偏移里混着的噪声
        // 比它能提供的信息多。500 ms 对一条局域网链路已经是离谱值
        qint64 nMaxRttUs      = 500'000;
        int    nMaxOutstanding = 16;       // 在途请求上界，与本项目每一跳一样必须有界
    };

    // 20261031 ZJH 一次往返算出的一个样本
    struct Sample {
        qint64 nOffsetUs = 0;   // 从机时钟 − 主机时钟
        qint64 nRttUs    = 0;   // 20261031 ZJH 这一次的往返时长，越小越可信
        qint64 nAtUs     = 0;   // 主机收到应答的时刻
    };

    // 20261031 ZJH 对时的累计计数，排查用
    struct Stats {
        quint64 nSent      = 0;   // 20261031 ZJH 发出的对时请求数
        quint64 nMatched   = 0;   // 20261031 ZJH 对上号并算出样本的应答数
        quint64 nUnmatched = 0;   // 对不上号的应答（超时被淘汰、重复、或伪造）
        quint64 nRejected  = 0;   // 往返超上限而丢掉的
    };

    // 20260914 ZJH HC7：吃 ILinkSender 而不是 LinkSession，理由同 RemoteExecutor/SlaveAgent——
    // 对时的 tick 跑在链路线程上，但接口一致才能让用例直接传 LinkSession
    TimeSync(const Config& cfg, ILinkSender& sender);

    // 20260913 ZJH 推进：到点就问一次。与本目录其它类一样不自己起线程
    void tick(qint64 nNowUs);

    // 20260913 ZJH 会话收到 TimeSyncAck 时交给它。nNowUs 就是 t4。
    // 返回这一帧是不是被消化了
    bool dispatch(const LinkFrame& frame, qint64 nNowUs);

    bool   hasEstimate() const { return !m_lstSamples.isEmpty(); }  // 20261031 ZJH 至少有一个样本才算有估计
    qint64 offsetUs() const;              // 从机时钟 − 主机时钟；没有样本时 0
    qint64 rttUs() const;                 // 当前采用的那个样本的往返
    // 20260913 ZJH 把从机给的时间戳折算成主机时间。没有估计时**原样返回**——
    // 返回 0 或报错都会让调用方写出更难查的代码，而「还没对上时」用原值至少是单调的
    qint64 toMasterUs(qint64 nSlaveUs) const { return nSlaveUs - offsetUs(); }
    Stats  stats() const { return m_stats; }  // 20261031 ZJH 返回计数的拷贝

private:
    // 20260913 ZJH 取往返最小的那个样本。理由见文件头 ②
    const Sample* best() const;

    Config          m_cfg;              // 20261031 ZJH 构造时给的参数
    ILinkSender*    m_pSender;          // 20261031 ZJH 发送对时请求的通道，借用不持有
    QList<qint64>   m_lstOutstanding;   // 已发出、还没回来的 t1
    QList<Sample>   m_lstSamples;       // 最近 nWindow 个
    qint64          m_nNextSendUs = 0;  // 20261031 ZJH 下一次该发请求的时刻
    bool            m_bSentOnce = false;  // 20261031 ZJH 是否已发过第一次，第一次不等周期
    Stats           m_stats;              // 20261031 ZJH 累计计数
};

}
