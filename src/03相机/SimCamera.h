#pragma once
#include "ICamera.h"
#include "WorkerHost.h"
#include <QMutex>
#include <QVariantMap>
#include <atomic>
#include <memory>

namespace quartz::vision {

struct SimCameraConfig {
    QString strName = QStringLiteral("Sim1");
    int     nWidth = 640;
    int     nHeight = 480;
    double  dFps = 30.0;
    int     nPoolBlocks = 8;   // 20260903 ZJH 采集队列容量 + 工位队列容量 + 2（spec §4.3）
};

// 20260903 ZJH 内建模拟相机（spec §5.7 的内建例外）：一条 WorkerHost 工作线程按帧率产帧，图案是行渐变加一条移动竖条，
// 帧号写进图里便于肉眼核对顺序。TriggerMode=On 时只在 softTrigger 产帧。帧持住池，相机可以先于帧析构（abi v2）
class SimCamera : public ICamera {
public:
    explicit SimCamera(const SimCameraConfig& cfg);
    ~SimCamera() override;
    QString brand() const override { return QStringLiteral("Sim"); }
    QVector<CameraInfo> enumerate() override;
    bool open(const QString& strSerial, QString* pErr) override;
    void close() override;
    bool setFeature(const QString& strName, const QVariant& v, QString* pErr) override;   // TriggerMode(Off/On) Fps ExposureTime
    bool getFeature(const QString& strName, QVariant* pOut, QString* pErr) override;
    bool startGrab(FrameHandler handler, QString* pErr) override;
    void stopGrab() override;
    bool softTrigger() override;
    foundation::BlockPoolStats poolStats() const { return m_pPool->stats(); }
    std::shared_ptr<foundation::ByteBlockPool> pool() const { return m_pPool; }   // 20260903 ZJH 给 buildFrame 保活用
    quint64 framesProduced() const { return m_nFrameId.load(); }
private:
    class SimWorker;
    friend class SimWorker;
    void produce();   // 20260903 ZJH 只在工作线程调用：取块、填图案、回调；池空只计数不等
    SimCameraConfig                            m_cfg;
    std::shared_ptr<foundation::ByteBlockPool> m_pPool;
    std::unique_ptr<foundation::WorkerHost>    m_pHost;
    FrameHandler                           m_handler;
    // 20260903 ZJH 护 m_handler、m_mapFeatures、m_cfg.dFps 与 m_pHost（其余 m_cfg 字段 open 之后只读）。
    // 20260903 ZJH m_pHost 也进来（终审 I3）：softTrigger 可能在工位线程读它，而 startGrab/stopGrab 在控制线程写它。
    // 铁律：绝不锁着这把锁调 WorkerHost::stop() 或 invoke()——工作线程正在 produce() 里等这把锁，串起来就是死锁
    mutable QMutex                         m_mutex;
    QVariantMap                            m_mapFeatures;
    std::atomic<bool>                      m_bOpen{false};
    std::atomic<bool>                      m_bGrabbing{false};
    std::atomic<bool>                      m_bTriggerMode{false};
    std::atomic<quint64>                   m_nFrameId{0};
};

}
