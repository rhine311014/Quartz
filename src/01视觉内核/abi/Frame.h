#pragma once
#include <QString>
#include <QtGlobal>
#include <memory>
#include <HalconCpp.h>

namespace quartz::abi {

enum class TriggerSource { Continuous, Hardware, Software, Comm };

// 20260902 ZJH 不可变帧（spec §5.1）：跨线程只传 FramePtr；HImage 引用池块或 HALCON 自有内存，
// HImage 到 QImage 的转换只在适配层且显式拷贝一次
struct Frame {
    quint64            nFrameId = 0;                       // 相机内递增
    qint64             nTsUs    = 0;                       // 采集时刻，单调时钟微秒（Clock.h 的 nowUs）
    quint64            nPartNo  = 0;                       // 件号，0 表示未知
    QString            strCamera;                          // 相机名
    TriggerSource      source   = TriggerSource::Continuous;
    HalconCpp::HImage  hoImage;
    // 20260903 ZJH 持住像素所在的池：帧活着池就不会死（S0-b2 终审建议 4）。类型用 void 是因为 abi 不认识 ByteBlockPool，
    // 也不该认识；谁建帧谁往里放自己的池
    std::shared_ptr<void> pKeepAlive;
};
using FramePtr = std::shared_ptr<const Frame>;

}
