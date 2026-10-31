#pragma once
// 20260913 ZJH HC2-T2：显示出口的工作线程（HC2 设计 §3.3）。
//
// 解决的是一个用实测钉住的问题：把大图缩到能上屏的尺寸，29 MP 要 11.6 ms、150 MP 要 60.5 ms，
// 而这件事现在**发生在界面线程上**（GlImageView 每换一张底图建一次金字塔）。按 10 Hz 刷新算，
// 150 MP 就占掉界面线程 61%，还没算绘制与事件处理。把它挪到这条线程上，界面线程的这部分降到约 0，
// 代价是一个后台核的 61%——16 核机器上这笔账非常划算。
//
// 形状与本仓其它有界段**刻意一致**（每一跳都长一个样，读代码的人不必每处重学）：
//   一条工作线程 + 每工位一槽 + 覆盖即丢 + 统计可查。
// 与 DisplayThrottle 的分工：那个管**多久刷一次**（时间维），本类管**每次刷多大**（体积维）。
// 接线顺序是 SignalBridge → DisplayThrottle → DisplayWorker → 界面：先按时间降频，
// 再对真正要上屏的那一条做降采样——反过来会对着即将被丢弃的记录白做重采样。
#include "LatencyHistogram.h"
#include "RecordView.h"
#include <QMap>
#include <QMutex>
#include <QObject>
#include <QSize>
#include <QString>
#include <memory>

class QThread;   // 20260913 ZJH 前置声明足够：只在 .cpp 里 new（同 LocalFlowRunner.h 的写法）

namespace quartz::ui {

class DisplayWorkerImpl;   // 20260913 ZJH 定义在 .cpp；Q_OBJECT 不能用在嵌套类上（moc 不支持），
                           // 只能是命名空间作用域的顶层类——同 LocalFlowRunner 踩过的那个坑

// 20260913 ZJH 显示出口的统计。丢弃**不是**故障：工位比界面快时丢弃是正常且必要的，
// 这里记下来只是为了让「界面到底落下了多少帧」可查，而不是靠体感
struct DisplayOutletStats {
    quint64 nIn = 0;          // 收到多少条
    quint64 nOut = 0;         // 产出多少条
    quint64 nDropped = 0;     // 被后来者覆盖掉、根本没轮到处理的
    quint64 nPassThrough = 0;  // 没帧可缩（桥丢了像素）或出口关着，原样放行
    quint64 nFailed = 0;      // 降采样失败
    qint64  nP50Us = 0, nP95Us = 0, nP99Us = 0, nMaxUs = 0;   // 降采样耗时
};

// 20261031 ZJH 显示出口：在自己的工作线程上把要上屏的记录缩成显示图，每工位一槽、覆盖即丢
class DisplayWorker : public QObject {
    Q_OBJECT
public:
    explicit DisplayWorker(QObject* pParent = nullptr);  // 20261031 ZJH 构造：不起线程，start 才起
    ~DisplayWorker() override;  // 20261031 ZJH 析构：自动停线程
    DisplayWorker(const DisplayWorker&) = delete;        // 20261031 ZJH 持有线程，禁止拷贝
    DisplayWorker& operator=(const DisplayWorker&) = delete;  // 20261031 ZJH 禁止拷贝赋值

    void start();                    // 20261031 ZJH 起显示线程，已起过就不再起
    void stop();                     // 停线程并 join；析构自动调用
    bool isRunning() const;          // 20261031 ZJH 线程是否在运行

    // 20260913 ZJH 缺省**关**：界面线还没接 pReduced 之前开着就是白花 CPU（HC2 设计 §7）。
    // 关着时 submit 进来的记录原样放行（计 nPassThrough），出口在链路上仍然是通的
    void setEnabled(bool bEnabled);
    bool isEnabled() const;  // 20261031 ZJH 出口开着没有

    // 20260913 ZJH 目标尺寸由界面告知（改一次存一次，工作线程每帧读最新值）。
    // 没设过的工位用缺省 1920×1080——不至于因为界面还没报尺寸就不干活
    void setViewportSize(const QString& strStation, const QSize& size);

    // 20260913 ZJH 产出缩小图之后是否仍然保留源帧。缺省 **false**（放掉）——放掉池块正是这条出口的收益；
    // 需要全分辨率的消费者（放大到 1:1 查细节）自己把它打开，或将来走按需取原图那条路
    void setKeepSourceFrame(bool bKeep);

    DisplayOutletStats stats() const;  // 20261031 ZJH 统计快照（计数与降采样耗时分位数）

public slots:
    // 20260913 ZJH 任意线程可调。每工位一槽：同一工位的新记录**覆盖**还没轮到处理的旧记录并计一次丢弃。
    // 显示只关心最新一帧，给显示排队毫无意义——排出来的都是过时画面
    // 20260929 ZJH 「任意线程」有一个例外：不得与 start()/stop()（含析构）并发——m_pImpl 在锁外读写。今天走不到，原因与改法见 .cpp 的 submit()
    void submit(const quartz::ui::RecordView& view);

signals:
    // 20260913 ZJH 在本对象所在线程（界面线程）发出，消费者直连即可
    void reduced(const quartz::ui::RecordView& view);

private slots:
    // 20260913 ZJH 必须是**槽**（或 Q_INVOKABLE）：工作线程用 `QMetaObject::invokeMethod(owner, "onImplDone", ...)`
    // 按名字投递，普通成员函数在元对象里查不到，投递会**静默失败**——信号一条都不到，而且不报编译错。
    // 这是 HC2-T2 写出来第一次跑就踩的坑（四条用例全在等一个永远不来的信号）
    void onImplDone(const quartz::ui::RecordView& view);

private:
    friend class DisplayWorkerImpl;  // 20261031 ZJH 工作对象要直接读写下面这组成员

    QThread*                           m_pThread = nullptr;  // 20261031 ZJH 显示线程（start 建，stop 删）
    DisplayWorkerImpl*                 m_pImpl = nullptr;   // 归线程所有，finished→deleteLater
    mutable QMutex                     m_mutex;             // 护下面这组（submit/setter 任意线程，工作线程要读）
    QMap<QString, RecordView>          m_mapPending;        // 每工位一槽
    QMap<QString, QSize>               m_mapViewport;       // 20261031 ZJH 工位到目标显示尺寸
    DisplayOutletStats                 m_stats;             // 20261031 ZJH 计数统计
    foundation::LatencyHistogram       m_reduceLatency;     // 20261031 ZJH 降采样耗时直方图
    bool                               m_bEnabled = false;  // 20261031 ZJH 出口开关，缺省关
    bool                               m_bKeepSourceFrame = false;  // 20261031 ZJH 缩完是否保留源帧，缺省放掉
    bool                               m_bRunning = false;          // 20261031 ZJH 线程是否在运行
};

}
