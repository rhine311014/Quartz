#pragma once
// 20260929 ZJH M9 C5（裁定 M9-e，设计 docs/superpowers/specs/2026-09-29-quartz-m9-camera-device-design.md §1「C5 细化」）：
// 通用 GenICam 相机——走 HALCON 采集接口（缺省 GenICamTL；用例用文件接口 File 跑全链）。与 SimCamera 同层的内置相机，不做成插件：
// 相机插件约定不链 HALCON，而 HALCON 取来的图本来就归 HALCON 所有、要拷进池块。
//
// 线程：open / close / setFeature / getFeature / startGrab / stopGrab 同 ICamera 顶部约定只在控制线程串行调；取图在本类自己的一条线程上，
// 回调也在那条线程上。HALCON 文档：set_framegrabber_param 会改句柄状态、跨线程要调用方自己同步，只有 do_abort_grab 可从别的线程调——
// 所以取图、改参、读参共用一把句柄锁；非文件接口改参 / 软触发前先 do_abort_grab 打断挂着的取图（不然改参要等到取图超时）。
// 文件接口没有任何触发参数：TriggerMode / TriggerSource / TriggerActivation / TriggerDelay 由本类记下、软触发一次放一帧（模拟）
#include "CameraSpec.h"
#include "ICamera.h"

#include <QMutex>
#include <QSet>
#include <QString>
#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <thread>

namespace HalconCpp { class HFramegrabber; class HImage; }  // 20261031 ZJH 前置声明：头文件不必包含 HALCON 头

namespace quartz::vision {

// 20261031 ZJH 通用 GenICam 相机：走 HALCON 采集接口取图，拷进池块后交给处理器
class HalconAcqCamera : public ICamera {
public:
    explicit HalconAcqCamera(const CameraSpec& spec);  // 20261031 ZJH 构造：存配置副本，此时不开句柄
    ~HalconAcqCamera() override;   // 先停取图线程再关句柄

    QString brand() const override { return QStringLiteral("GenICam"); }                    // 20261031 ZJH 品牌恒为 GenICam
    QVector<CameraInfo> enumerate() override;                                               // info_framegrabber(接口, 'device')；接口没装返回空
    bool open(const QString& strSerial, QString* pErr) override;                            // strSerial 作 Device（方案没写 device 时）
    void close() override;  // 20261031 ZJH 停取图线程、关句柄（池保留）
    bool setFeature(const QString& strName, const QVariant& v, QString* pErr) override;     // 透传 set_framegrabber_param；文件接口的触发键与帧率本类模拟
    bool getFeature(const QString& strName, QVariant* pOut, QString* pErr) override;        // 透传；"Model" = 型号（文件接口 = 接口名）
    bool startGrab(FrameHandler handler, QString* pErr) override;  // 20261031 ZJH 起取图线程，每帧在该线程上交给 handler
    void stopGrab() override;  // 20261031 ZJH 停取图线程（先打断挂着的取图）
    bool softTrigger() override;                                                            // 文件接口：放一帧；其余：执行命令节点 TriggerSoftware
    std::shared_ptr<foundation::ByteBlockPool> pool() const override { return m_pPool; }   // 20261031 ZJH 块池，第一次成功打开后才有
    void rememberFeature(const QString& strName, const QString& strValue) override;        // 在线改参后记进副本，重开照副本重放
    bool featureInfo(const QString& strName, FeatureInfo* pOut, QString* pErr) const override;   // <名>_range / <名>_values / <名>_access
    bool runCounters(CameraRunCounters* pOut) const override;                               // 原子量，任意线程可读
    bool isConnected() const override;                                                      // 打开着且取图没报「设备丢失」

    // 20260929 ZJH 接口在不在：%HALCONROOT%\bin\x64-win64\hAcq<接口>.dll 或 xl 版。不在就不碰 HALCON——
    // HALCON 文档说缺依赖时系统会弹错误框，那会把无人值守的产线卡在一个模态框上
    static bool interfaceInstalled(const QString& strInterface, QString* pWhere = nullptr);
    quint64 framesRejected() const { return m_nRejected.load(std::memory_order_relaxed); }   // 尺寸超块 / 类型不支持而丢掉的帧
    bool    isFileInterface() const;                                                           // 接口名是 File（忽略大小写）

private:
    class CtlLock;                                         // 控制线程拿句柄锁（举手 → 非文件接口先打断挂着的取图 → 上锁），见 .cpp
    bool openHandle(QString* pErr);                        // 开句柄（不建池、不重放）
    void closeHandle();                                    // 关句柄（不动池）
    void replayFeatures();                                 // 按 orderedFeatures 下发；失败只记告警（同插件相机），触发四键跳过（归装配层）
    bool probeGeometry(qint64* pBytes, QString* pErr);     // 定一帧要多少字节（接口报得出就用，文件接口探一帧后关了重开）
    void grabLoop();                                       // 取图线程
    bool deliver(const HalconCpp::HImage& hoImage);        // 拷进池块交给处理器；丢帧返回 false
    void reject(const QString& strKey, const QString& strText);   // 丢一帧：计数，同一原因只警告一次
    void abortPendingGrab() const;                         // 非文件接口：do_abort_grab（文档特许跨线程调）
    int  setEmulated(const QString& strName, const QVariant& v, QString* pErr);   // 文件接口模拟的键：1 = 记下了，-1 = 值不对，0 = 不是模拟键
    bool getEmulated(const QString& strName, QVariant* pOut) const;               // 文件接口模拟的键：读出来；不是模拟键返回 false
    void resetEmulated();                                  // 文件接口模拟状态回到缺省（重开时，随后由副本重放写回）
    bool waitForTurn();                                    // 文件接口：连续模式按帧率等、触发模式等软触发；返回 false = 该退出了

    CameraSpec                                  m_spec;             // 配置副本（在线改参后 rememberFeature 更新，重开照它重放）
    QString                                     m_strOpenArg;       // open() 收到的序列号（方案没写 device 时当设备名用）
    std::unique_ptr<HalconCpp::HFramegrabber>   m_pFg;              // 采集句柄；只在控制线程建 / 毁，取图线程持锁使用
    mutable QMutex                              m_fgMutex;          // 句柄锁：取图、改参、读参共用（HALCON：跨线程改句柄状态要调用方同步）
    mutable std::atomic<int>                    m_nCtlWaiting{0};   // 控制线程在等句柄锁的个数：取图线程看到就先让（QMutex 不公平）
    int                                         m_nValidBits16 = 16;   // 16 位帧的有效位（接口的 bits_per_channel，报不出按 16）
    qint64                                      m_nNextDueUs = 0;   // 文件接口连续模式的下一帧时刻（取图线程独占）
    std::shared_ptr<foundation::ByteBlockPool>  m_pPool;            // 第一次成功打开时建，close 不清（帧可能还持着池）
    FrameHandler                                m_handler;          // startGrab 时设、取图线程只读
    std::thread                                 m_thread;           // 取图线程
    std::atomic<bool>                           m_bStop{false};     // 20261031 ZJH 请取图线程退出
    std::atomic<bool>                           m_bOpen{false};     // 20261031 ZJH 是否已打开
    std::atomic<bool>                           m_bGrabbing{false};  // 20261031 ZJH 是否正在取流
    std::atomic<bool>                           m_bDeviceLost{false};  // 20261031 ZJH 取图报过设备丢失（重开时清掉）
    // 文件接口的模拟触发与节拍（m_waitMutex 护 m_nPendingTriggers；其余原子量）
    std::mutex                                  m_waitMutex;
    std::condition_variable                     m_cvWake;              // 20261031 ZJH 叫醒在等节拍或等软触发的取图线程
    int                                         m_nPendingTriggers = 0;  // 20261031 ZJH 还没用掉的软触发次数
    std::atomic<bool>                           m_bTriggerMode{false};   // 20261031 ZJH 模拟的触发模式：真 = 等软触发
    std::atomic<double>                         m_dFps{10.0};            // 20261031 ZJH 模拟的帧率，定连续模式的节拍
    QString                                     m_strTriggerSource = QStringLiteral("Software");  // 20261031 ZJH 模拟的触发源，只记下供回读
    QString                                     m_strTriggerActivation = QStringLiteral("RisingEdge");  // 20261031 ZJH 模拟的触发边沿，只记下供回读
    QString                                     m_strTriggerDelay = QStringLiteral("0");                // 20261031 ZJH 模拟的触发延时，只记下供回读
    // 运行计数
    std::atomic<quint64>                        m_nFrameId{0};
    std::atomic<quint64>                        m_nFrames{0};  // 20261031 ZJH 交出的帧数
    std::atomic<quint64>                        m_nPoolStarved{0};  // 20261031 ZJH 取不到池块而丢的帧数
    std::atomic<quint64>                        m_nRejected{0};     // 20261031 ZJH 经 reject 记下的次数：尺寸超块、类型不支持，也含取图出错与设备丢失
    std::atomic<qint64>                         m_nLastFrameUs{0};  // 20261031 ZJH 最近一帧的主机时刻，0 = 还没出过帧
    QSet<QString>                               m_setWarned;        // 同一种丢帧原因只警告一次（取图线程独占）
};

}
