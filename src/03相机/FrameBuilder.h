#pragma once
#include "ByteBlockPool.h"
#include "Frame.h"
#include "ICamera.h"
#include <QString>
#include <memory>

namespace quartz::vision {

// 20260903 ZJH HALCON 的 ClearProc 只拿到像素指针，靠登记表反查是哪个池再归还。登记表只持弱引用：
// 池由相机与帧共同持有（Frame::pKeepAlive），谁最后放手谁释放；已死的池在下一次 release 时自动剔除
class BlockPoolRegistry {
public:
    static void add(const std::shared_ptr<foundation::ByteBlockPool>& pPool);
    static bool release(void* pData);   // 找到拥有它的活池并归还；找不到返回 false
    static int  liveCount();            // 20260903 ZJH 测试用：剔除已死后还剩几个
};

// 20260903 ZJH RawFrame → Frame：GenImage1Extern 引用池块，不拷贝；帧持住 pPool 保活；失败时自己把块归还并返回空
abi::FramePtr buildFrame(const RawFrame& raw, const std::shared_ptr<foundation::ByteBlockPool>& pPool,
                         const QString& strCamera, abi::TriggerSource source, QString* pErr);

}
