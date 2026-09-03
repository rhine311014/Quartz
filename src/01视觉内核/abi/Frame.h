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
    // 20260903 ZJH 持住像素所在的池：帧活着池就不会死（S0-b2 终审建议 4）。类型用 void 是因为 abi 不认识 ByteBlockPool，
    // 也不该认识；谁建帧谁往里放自己的池
    // 20260903 ZJH 顺序有意义：池必须比引用它内存的 HImage 后析构，别调换（终审 C1）。成员按声明逆序析构，
    // pKeepAlive 若排在 hoImage 后面，~Frame() 就会先放池——本帧持最后一个引用时 ~ByteBlockPool() 把整个 arena
    // 连同这帧的像素 delete[] 掉——再析构 hoImage，让 HALCON 拿着已经悬空的 pData 调 clearProc；
    // BlockPoolRegistry::release 拿这个已释放地址去和各池的范围比，若另一个活池的 arena 恰好被分配到这段地址上，
    // owns() 会误判为真，把一块别的帧正在用的块标记空闲 → 二次借出 → 两帧共用一段像素
    // 20260903 ZJH 算子契约：把 frame()->hoImage 拷出去且寿命超过 FramePtr 的用法（做帧差、留上一帧调试图），
    // 必须同时持住 pKeepAlive，或者先 hoImage.CopyImage() 深拷贝——HImage 自己是 HALCON 引用计数的，能活得比
    // Frame 久，而池只被 Frame 持有，Frame 一死池就没人管了
    std::shared_ptr<void> pKeepAlive;
    HalconCpp::HImage     hoImage;
};
using FramePtr = std::shared_ptr<const Frame>;

}
