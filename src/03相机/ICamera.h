#pragma once
#include "ByteBlockPool.h"
#include <QString>
#include <QVariant>
#include <QVector>
#include <functional>

namespace quartz::vision {

struct CameraInfo { QString strSerial; QString strModel; QString strBrand; };

// 20260903 ZJH SDK 回调线程交出的原始帧（spec §7.1）：像素已拷入池块，HImage 释放时归池
struct RawFrame {
    foundation::ByteBlock* pBlock = nullptr;
    int     nWidth = 0, nHeight = 0, nChannels = 1;
    quint64 nFrameId = 0;
    qint64  nTsUs = 0;
};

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
};

}
