#pragma once
#include "Frame.h"
#include "ICamera.h"
#include <QString>

namespace quartz::vision {

// 20260903 ZJH HALCON 的 ClearProc 只拿到像素指针，靠登记表反查是哪个池再归还。池必须比它产出的所有帧活得久：
// 池先析构则块内存已释放，之后再有帧释放只是找不到池（安全），但仍持有帧的人读到的是野内存
class BlockPoolRegistry {
public:
    static void add(foundation::ByteBlockPool* pPool);
    static void remove(foundation::ByteBlockPool* pPool);
    static bool release(void* pData);   // 找到拥有它的池并归还；找不到返回 false
};

// 20260903 ZJH RawFrame → Frame：GenImage1Extern 引用池块，不拷贝；失败时自己把块归还并返回空
abi::FramePtr buildFrame(const RawFrame& raw, const QString& strCamera, abi::TriggerSource source, QString* pErr);

}
