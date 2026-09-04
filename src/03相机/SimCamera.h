#pragma once
#include "ICamera.h"
#include "WorkerHost.h"
#include <QMutex>
#include <QSet>
#include <QStringList>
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
    // 20260903 ZJH S1 文件夹回放（设计 §4.1）：非空即回放模式，图幅由第一张图决定（覆盖 nWidth/nHeight）；支持 ${ENV}
    QString strFolder;
    bool    bLoop = true;
    int     nStartIndex = 0;
};

// 20260903 ZJH 内建模拟相机（spec §5.7 的内建例外）：一条 WorkerHost 工作线程按帧率产帧，图案是行渐变加一条移动竖条，
// 帧号写进图里便于肉眼核对顺序。TriggerMode=On 时只在 softTrigger 产帧。帧持住池，相机可以先于帧析构（abi v2）
// 回放模式：open 扫目录一次、自然序，产帧线程逐张 read_image → 灰度 → 拷进池块；放完不循环时只停产帧不停线程（工作线程不能 join 自己），folderDone() 为真
// 20260904 ZJH 已知限制（终审 C2）：**一个相机对象只服务一种图幅**。池只能 init 一次、块大小终身固定，而 open() 每次都按新目录
// 第一张图重定图幅，所以 close() → setFeature("Folder", 更大图幅的目录) → open() 会被 open() 里的池守卫当场拒绝（报两个尺寸）。
// 界面要换到不同图幅的回放目录，正确做法是**重建 SimCamera 对象**（连池一起换），不是 close/open —— Ruling 5 的补充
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
    std::shared_ptr<foundation::ByteBlockPool> pool() const override { return m_pPool; }   // 20260903 ZJH 给 buildFrame 保活用
    quint64 framesProduced() const { return m_nFrameId.load(); }
    int  fileCount() const { return static_cast<int>(m_lstFiles.size()); }   // 20260903 ZJH 回放模式下扫描到的文件数（含尺寸不符的）
    bool folderDone() const { return m_bFolderDone.load(); }                 // 20260903 ZJH 不循环且已放完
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
    QStringList                            m_lstFiles;         // 20260903 ZJH open 时扫一次，自然序；只在控制线程写，产帧线程只读
    std::atomic<int>                       m_nNextIndex{0};    // 下一张的下标
    std::atomic<quint64>                   m_nPartNo{0};
    std::atomic<bool>                      m_bFolderDone{false};
    QSet<int>                              m_setSizeWarned;    // 20260903 ZJH 尺寸不符只警告一次（产帧线程独占）
    bool produceFromFolder(foundation::ByteBlock* pBlock, RawFrame* pRaw);   // 20260903 ZJH 工作线程：读下一张进块；返回 false 表示这轮不出帧（块已归还）
    static QStringList scanFolder(const QString& strFolder, QString* pErr);
};

}
