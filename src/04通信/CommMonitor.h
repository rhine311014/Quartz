#pragma once
// 20260913 ZJH M4-P1 Task3：收发流水（基恩士 CV-X 的「通信 & I/O 监视窗」对应物）。
// 现场排故第一件事就是「到底有没有发出去 / 对方回没回」，没有这份流水只能靠猜。
//
// 每条记录带 nElapsedUs：这是本线（低延迟通讯）后续做延迟基准的原始数据源，
// 也是现场判断「是网络慢还是 PLC 扫描周期慢」的唯一依据。
//
// 线程：record() 在通道线程调，snapshot() 在界面线程调，所以整个类加锁
#include <QByteArray>
#include <QMutex>
#include <QString>
#include <QVector>
#include <QtGlobal>

namespace quartz::comm {

// 20261031 ZJH 一条收发流水：时间戳、通道、方向、原始字节、往返耗时、成败与原因
struct CommExchangeLog {
    qint64     nTsUs = 0;        // 20260913 ZJH 留 0 由 record() 用 nowUs() 补上，调用方一般不填
    QString    strChannel;       // 通道名
    bool       bTx = true;       // true = 我方发出，false = 收到
    QByteArray data;             // 原始字节。界面按十六进制或 ASCII 两种视图显示
    qint64     nElapsedUs = 0;   // 本次往返耗时；收方向才有意义，发方向填 0
    bool       bOk = true;       // 这一次交换成没成
    QString    strErr;           // 没成的原因；成了就空
};

// 20261031 ZJH 收发流水的环形缓冲：容量固定，满了覆盖最旧，另有两个只增不减的计数器
class CommMonitor {
public:
    // 20260913 ZJH 缺省 200 条：够看清最近几秒发生了什么，又不至于让界面刷新时拷贝过大。
    // 每条最坏几百字节，200 条约几十 KB，可以整份拷给界面
    explicit CommMonitor(int nCapacity = 200);

    void record(const CommExchangeLog& entry);  // 20261031 ZJH 记一条流水，时间戳为 0 时自动补上

    // 20260913 ZJH 按时间正序返回整份拷贝。返回拷贝而不是引用：调用方是界面线程，
    // 拿引用就要一直持锁，界面刷新期间通道线程会被卡住
    QVector<CommExchangeLog> snapshot() const;

    // 20260913 ZJH 两个计数器统计的是**全部**记录，不随环覆盖回退。
    // 现场看「今天一共错了多少次」靠它，看不了流水里那 200 条
    quint64 totalCount() const;
    quint64 errorCount() const;  // 20261031 ZJH 失败交换的累计条数

    int  capacity() const { return m_nCapacity; }  // 20261031 ZJH 环的容量（条）
    void clear();                // 20261031 ZJH 清空流水，计数器保留

private:
    mutable QMutex           m_mutex;     // 20261031 ZJH 保护环与计数器，const 方法也要加锁，故用「mutable」
    const int                m_nCapacity;  // 20261031 ZJH 环的容量，构造时定死
    QVector<CommExchangeLog> m_ring;      // 20260913 ZJH 预分配到容量，用 m_nWrite 环回写
    int                      m_nWrite = 0;  // 20261031 ZJH 下一条要写入的下标
    int                      m_nFilled = 0;  // 20261031 ZJH 环里已有的条数，最多到容量
    quint64                  m_nTotal = 0;   // 20261031 ZJH 累计记录条数
    quint64                  m_nError = 0;   // 20261031 ZJH 累计失败条数
};

}   // namespace quartz::comm
