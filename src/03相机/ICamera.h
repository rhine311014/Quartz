#pragma once
#include "ByteBlockPool.h"
#include <QString>
#include <QVariant>
#include <QVector>
#include <functional>
#include <memory>

namespace quartz::vision {

struct CameraInfo { QString strSerial; QString strModel; QString strBrand; };

// 20260903 ZJH SDK 回调线程交出的原始帧（spec §7.1）：像素已拷入池块，HImage 释放时归池
struct RawFrame {
    foundation::ByteBlock* pBlock = nullptr;
    int     nWidth = 0, nHeight = 0, nChannels = 1;
    quint64 nFrameId = 0;
    qint64  nTsUs = 0;
    quint64 nPartNo = 0;
    // 20260929 ZJH M9 C2（裁定 M9-a）：相机自己的时间戳（插件交来的原值，厂商纪元，海康 = nHostTimeStamp×1000）；
    // 0 = 来源没有。宿主不拿它算帧龄 / 时延——那些只认上面的 nTsUs（主机单调时钟）
    qint64  nDeviceTsUs = 0;   // 20260903 ZJH S1：文件夹回放时 1 起单调递增（一张图一件），合成图/真相机为 0 = 未知（件号归 S3 通信层）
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
    virtual ~ICamera() = default;
    virtual QString brand() const = 0;
    virtual QVector<CameraInfo> enumerate() = 0;
    virtual bool open(const QString& strSerial, QString* pErr) = 0;
    virtual void close() = 0;
    virtual bool setFeature(const QString& strName, const QVariant& v, QString* pErr) = 0;   // ExposureTime / Gain / TriggerMode / TriggerSource
    virtual bool getFeature(const QString& strName, QVariant* pOut, QString* pErr) = 0;
    virtual bool startGrab(FrameHandler handler, QString* pErr) = 0;
    virtual void stopGrab() = 0;
    virtual bool softTrigger() = 0;
    // 20260904 ZJH S2：装配层要把池交给 buildFrame 保活，但它只认识 ICamera（相机可能是模拟的也可能来自插件），
    // 所以取池必须是接口的一部分，不能靠向下转型。**从未成功 open 过的相机返回空指针；close 之后仍非空**——
    // 帧可能还引用着池（Frame::pKeepAlive 保活），close 只是停止取流/断开连接，不代表没有帧还活着。
    // 不要把 pool()!=nullptr 当 is-open 判据（Task 4 评审 M2）：一台已经 close() 过的相机 pool() 仍然非空
    // 是正常状态，不是 bug；是否 open 只能由 open()/close() 的返回值和调用方自己维护的状态决定
    virtual std::shared_ptr<foundation::ByteBlockPool> pool() const = 0;
};

}
