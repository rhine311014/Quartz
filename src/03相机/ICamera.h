#pragma once
#include "ByteBlockPool.h"
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVector>
#include <functional>
#include <memory>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::vision {

struct CameraInfo { QString strSerial; QString strModel; QString strBrand; };  // 20261031 ZJH 枚举到的一台相机：序列号、型号、品牌

// 20260929 ZJH M9 C3（裁定 M9-c / M9-d）：宿主侧的像素格式。Unknown = 插件报了宿主不认识的格式（建帧时拒绝）
enum class PixelFormat { Mono8, Mono16, Rgb8Planar, Unknown };

// 20260929 ZJH M9 C3：一个相机参数的描述（设备页按它画输入框：范围、步长、枚举项、能不能写）
struct FeatureInfo {
    QString     strType;            // int / float / enum / bool / string / command
    QString     strValue;           // 当前值（文本）
    bool        bHasRange = false;  // 有没有 min / max
    double      dMin = 0.0;         // 20261031 ZJH 最小值（bHasRange 为真才有意义）
    double      dMax = 0.0;         // 20261031 ZJH 最大值（bHasRange 为真才有意义）
    double      dInc = 0.0;         // 步长；0 = 没给
    QString     strAccess;          // rw / ro / wo / na
    QStringList lstEntries;         // 枚举项
};

// 20260929 ZJH M9 C5：相机的运行计数（与 PluginCameraStats 同一组数；上提成接口后插件相机、通用 GenICam 相机共用）
struct CameraRunCounters {
    quint64 nFrames = 0;        // 交出来的帧数
    quint64 nLostPacket = 0;    // 累计丢包（只有网络相机有）
    quint64 nPoolStarved = 0;   // 取不到池块而丢的帧
    quint64 nSpscDropped = 0;   // 宿主队列满而丢的帧
    qint64  nLastFrameUs = 0;   // 最近一帧的主机时刻；0 = 还没出过帧
};

// 20260903 ZJH SDK 回调线程交出的原始帧（spec §7.1）：像素已拷入池块，HImage 释放时归池
struct RawFrame {
    foundation::ByteBlock* pBlock = nullptr;  // 20261031 ZJH 装像素的池块，处理器拿到后要么交出去要么归还
    int     nWidth = 0, nHeight = 0, nChannels = 1;  // 20261031 ZJH 图宽、图高（像素）与通道数
    quint64 nFrameId = 0;  // 20261031 ZJH 帧号，相机内递增
    qint64  nTsUs = 0;     // 20261031 ZJH 出帧时的主机单调时钟（微秒），帧龄与时延只认它
    quint64 nPartNo = 0;   // 20260903 ZJH S1：文件夹回放时 1 起单调递增（一张图一件），合成图/真相机为 0 = 未知（件号归 S3 通信层）
    // 20260929 ZJH M9 C2（裁定 M9-a）：相机自己的时间戳（插件交来的原值，厂商纪元，海康 = nHostTimeStamp×1000）；
    // 0 = 来源没有。宿主不拿它算帧龄 / 时延——那些只认上面的 nTsUs（主机单调时钟）。
    // （C3 更正：C2 插入时锚点只匹配到 nPartNo 那一行的前半截，把它的行尾注释挪到了本字段后面，这里挪回去）
    qint64  nDeviceTsUs = 0;
    // 20260929 ZJH M9 C3：像素格式与有效位数（1.0 插件、SimCamera 恒为 Mono8 / 8）
    PixelFormat ePixel = PixelFormat::Mono8;
    int         nValidBits = 8;  // 20261031 ZJH 每像素的有效位数（如 16 位格式里只用到 10 位）
};

// 20260903 ZJH 线程契约（终审 I3、建议 8）——所有实现都按这条写，所有调用方都按这条用：
//   · open / close / setFeature / getFeature / startGrab / stopGrab 由调用方串行化：只许一条「控制线程」调，
//     实现方无须处理两条线程同时开关同一台相机；S0-b3 的 StationRunner 把这些留在装配线程里。
//   · softTrigger 可在任意线程调用（工位线程收到 PLC 信号就触发），但只在「正在取流」期间有效，
//     且调用方必须保证它不与 stopGrab / close 交叠——那两个属于控制线程，交叠等于要求相机在拆自己的同时开火。
//     未取流时返回 false，不是错误。
//   · FrameHandler 在相机自己的线程上执行（模拟相机是 WorkerHost 工作线程，真相机是 SDK 回调线程），
//     绝不在控制线程上；处理器里不许做重活也不许碰界面对象，拿到的块要么交出去要么归还。
class ICamera {
public:
    using FrameHandler = std::function<void(const RawFrame&)>;   // 回调线程调用
    virtual ~ICamera() = default;  // 20261031 ZJH 虚析构：经接口指针删除时走到实现类的析构
    virtual QString brand() const = 0;  // 20261031 ZJH 品牌名，由实现类自报
    virtual QVector<CameraInfo> enumerate() = 0;                 // 20261031 ZJH 枚举这一品牌当前能看到的相机
    virtual bool open(const QString& strSerial, QString* pErr) = 0;  // 20261031 ZJH 按序列号打开相机，失败时经 pErr 交原因
    virtual void close() = 0;           // 20261031 ZJH 停止取流并断开连接（控制线程调）
    virtual bool setFeature(const QString& strName, const QVariant& v, QString* pErr) = 0;   // ExposureTime / Gain / TriggerMode / TriggerSource
    virtual bool getFeature(const QString& strName, QVariant* pOut, QString* pErr) = 0;      // 20261031 ZJH 读参数当前值，失败时经 pErr 交原因
    virtual bool startGrab(FrameHandler handler, QString* pErr) = 0;  // 20261031 ZJH 开始取流，每帧在相机自己的线程上交给 handler
    virtual void stopGrab() = 0;  // 20261031 ZJH 停止取流（控制线程调）
    virtual bool softTrigger() = 0;  // 20261031 ZJH 软触发拍一张，未在取流时返回假
    // 20260904 ZJH S2：装配层要把池交给 buildFrame 保活，但它只认识 ICamera（相机可能是模拟的也可能来自插件），
    // 所以取池必须是接口的一部分，不能靠向下转型。**从未成功 open 过的相机返回空指针；close 之后仍非空**——
    // 帧可能还引用着池（Frame::pKeepAlive 保活），close 只是停止取流/断开连接，不代表没有帧还活着。
    // 不要把 pool()!=nullptr 当 is-open 判据（Task 4 评审 M2）：一台已经 close() 过的相机 pool() 仍然非空
    // 是正常状态，不是 bug；是否 open 只能由 open()/close() 的返回值和调用方自己维护的状态决定
    virtual std::shared_ptr<foundation::ByteBlockPool> pool() const = 0;
    // 20260929 ZJH M9 C4（裁定 M9-f）：在线改参成功后，把新值记进相机自己持有的配置副本——断线重连（close → open）照副本重放，
    // 不回退成方案原值。只在控制线程调（与 setFeature 同一条线程契约）；模拟相机没有重放，缺省什么都不做
    virtual void rememberFeature(const QString& strName, const QString& strValue) { (void)strName; (void)strValue; }
    // 20260929 ZJH M9 C3：参数描述（范围、步长、枚举项、读写）。不提供的相机（模拟相机、1.0 插件）返回 false 并说明
    virtual bool featureInfo(const QString& strName, FeatureInfo* pOut, QString* pErr) const {
        (void)strName; (void)pOut;  // 20261031 ZJH 缺省实现用不到这两个参数，压掉未用参数告警
        if (pErr) *pErr = QCoreApplication::translate("ICamera", "这台相机不提供参数描述");  // 20261031 ZJH 调用方要错误文本才写
        return false;               // 20261031 ZJH 缺省：不提供参数描述
    }
    // 20260929 ZJH M9 C5：运行计数（统计面板、掉线判据用）。只读原子量、任意线程可调——原来只有插件相机有
    // （装配层 dynamic_cast 取 PluginCamera::stats），通用 GenICam 相机也有，上提成接口。模拟相机不提供：返回 false，装配层照旧按 Sim 处理
    virtual bool runCounters(CameraRunCounters* pOut) const { (void)pOut; return false; }
    // 20260929 ZJH M9 C5：连着没有（掉线判据用）。插件相机会问到 SDK 句柄——只在监视线程 / 控制线程调，collectStats 不许调
    // （见其实现注释）。模拟相机恒真
    virtual bool isConnected() const { return true; }
};

}
