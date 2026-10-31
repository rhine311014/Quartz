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

// 20261031 ZJH 模拟相机的配置：名字、图幅、帧率、池块数，以及回放目录
struct SimCameraConfig {
    QString strName = QStringLiteral("Sim1");  // 20261031 ZJH 相机名，open 时序列号要与它相同
    int     nWidth = 640;                      // 20261031 ZJH 合成图宽（回放模式由第一张图覆盖）
    int     nHeight = 480;                     // 20261031 ZJH 合成图高（回放模式由第一张图覆盖）
    double  dFps = 30.0;       // 20261031 ZJH 产帧帧率
    int     nPoolBlocks = 8;   // 20260903 ZJH 采集队列容量 + 工位队列容量 + 2（spec §4.3）
    // 20260903 ZJH S1 文件夹回放（设计 §4.1）：非空即回放模式，图幅由第一张图决定（覆盖 nWidth/nHeight）；支持 ${ENV}
    QString strFolder;
    bool    bLoop = true;      // 20261031 ZJH 放完是否从头循环
    int     nStartIndex = 0;   // 20261031 ZJH 回放起始文件下标
};

// 20260903 ZJH 内建模拟相机（spec §5.7 的内建例外）：一条 WorkerHost 工作线程按帧率产帧，图案是行渐变加一条移动竖条，
// 帧号写进图里便于肉眼核对顺序。TriggerMode=On 时只在 softTrigger 产帧。帧持住池，相机可以先于帧析构（abi v2）
// 回放模式：open 扫目录一次、自然序，产帧线程逐张 read_image → 灰度 → 拷进池块；放完不循环时只停产帧不停线程（工作线程不能 join 自己），folderDone() 为真
// 20260904 ZJH 已知限制（终审 C2）：**一个相机对象只服务一种图幅**。池只能 init 一次、块大小终身固定，而 open() 每次都按新目录
// 第一张图重定图幅，所以 close() → setFeature("Folder", 更大图幅的目录) → open() 会被 open() 里的池守卫当场拒绝（报两个尺寸）。
// 界面要换到不同图幅的回放目录，正确做法是**重建 SimCamera 对象**（连池一起换），不是 close/open —— Ruling 5 的补充
class SimCamera : public ICamera {
public:
    explicit SimCamera(const SimCameraConfig& cfg);  // 20261031 ZJH 构造：存配置、建空池并登记（open 时才按图幅分配）
    ~SimCamera() override;  // 20261031 ZJH 析构：先停取流
    QString brand() const override { return QStringLiteral("Sim"); }  // 20261031 ZJH 品牌恒为 Sim
    QVector<CameraInfo> enumerate() override;        // 20261031 ZJH 只有自己这一台
    bool open(const QString& strSerial, QString* pErr) override;      // 20261031 ZJH 序列号须等于相机名，回放模式先扫目录定图幅
    void close() override;  // 20261031 ZJH 停取流并标记关闭（池保留）
    bool setFeature(const QString& strName, const QVariant& v, QString* pErr) override;   // TriggerMode(Off/On) Fps ExposureTime
    bool getFeature(const QString& strName, QVariant* pOut, QString* pErr) override;      // 20261031 ZJH 读回参数（含回放相关的几个键）
    bool startGrab(FrameHandler handler, QString* pErr) override;  // 20261031 ZJH 起产帧线程，按帧率定时产帧
    void stopGrab() override;  // 20261031 ZJH 停产帧线程
    bool softTrigger() override;  // 20261031 ZJH 往产帧线程投一次产帧，未取流返回假
    foundation::BlockPoolStats poolStats() const { return m_pPool->stats(); }              // 20261031 ZJH 池的统计（用例与装配层收相机统计时用）
    std::shared_ptr<foundation::ByteBlockPool> pool() const override { return m_pPool; }   // 20260903 ZJH 给 buildFrame 保活用
    quint64 framesProduced() const { return m_nFrameId.load(); }             // 20261031 ZJH 已产出的帧数
    int  fileCount() const { return static_cast<int>(m_lstFiles.size()); }   // 20260903 ZJH 回放模式下扫描到的文件数（含尺寸不符的）
    bool folderDone() const { return m_bFolderDone.load(); }                 // 20260903 ZJH 不循环且已放完
private:
    class SimWorker;  // 20261031 ZJH 产帧线程上的工作对象
    friend class SimWorker;  // 20261031 ZJH 它要读触发模式、调私有的 produce
    void produce();   // 20260903 ZJH 只在工作线程调用：取块、填图案、回调；池空只计数不等
    SimCameraConfig                            m_cfg;  // 20261031 ZJH 配置副本（回放模式下图幅会被改写）
    std::shared_ptr<foundation::ByteBlockPool> m_pPool;  // 20261031 ZJH 块池：构造时建，open 时分配
    std::unique_ptr<foundation::WorkerHost>    m_pHost;  // 20261031 ZJH 产帧线程的宿主，startGrab 建、stopGrab 放
    FrameHandler                           m_handler;    // 20261031 ZJH 帧处理器，startGrab 时设
    // 20260903 ZJH 护 m_handler、m_mapFeatures、m_cfg.dFps 与 m_pHost（其余 m_cfg 字段 open 之后只读）。
    // 20260903 ZJH m_pHost 也进来（终审 I3）：softTrigger 可能在工位线程读它，而 startGrab/stopGrab 在控制线程写它。
    // 铁律：绝不锁着这把锁调 WorkerHost::stop() 或 invoke()——工作线程正在 produce() 里等这把锁，串起来就是死锁
    mutable QMutex                         m_mutex;
    QVariantMap                            m_mapFeatures;  // 20261031 ZJH 记下的曝光、增益
    std::atomic<bool>                      m_bOpen{false};  // 20261031 ZJH 是否已打开
    std::atomic<bool>                      m_bGrabbing{false};  // 20261031 ZJH 是否正在取流
    std::atomic<bool>                      m_bTriggerMode{false};  // 20261031 ZJH 触发模式：真 = 只在软触发时产帧
    std::atomic<quint64>                   m_nFrameId{0};      // 20261031 ZJH 已产出的帧数，也是上一帧的帧号
    QStringList                            m_lstFiles;         // 20260903 ZJH open 时扫一次，自然序；只在控制线程写，产帧线程只读
    std::atomic<int>                       m_nNextIndex{0};    // 下一张的下标
    std::atomic<quint64>                   m_nPartNo{0};       // 20261031 ZJH 回放件号计数，1 起
    std::atomic<bool>                      m_bFolderDone{false};             // 20261031 ZJH 不循环且已放完
    QSet<int>                              m_setSizeWarned;    // 20260903 ZJH 尺寸不符只警告一次（产帧线程独占）
    bool produceFromFolder(foundation::ByteBlock* pBlock, RawFrame* pRaw);   // 20260903 ZJH 工作线程：读下一张进块；返回 false 表示这轮不出帧（块已归还）
    static QStringList scanFolder(const QString& strFolder, QString* pErr);  // 20261031 ZJH 扫回放目录：图片文件按自然序排好，失败返回空表
};

}
