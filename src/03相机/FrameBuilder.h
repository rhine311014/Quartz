#pragma once
#include "ByteBlockPool.h"
#include "Frame.h"
#include "ICamera.h"
#include <QString>
#include <memory>
#include <vector>   // 20260929 ZJH M9 C6c：buildFrameGroup 的参数

namespace quartz::vision {

// 20260903 ZJH HALCON 的 ClearProc 只拿到像素指针，靠登记表反查是哪个池再归还。登记表只持弱引用：
// 池由相机与帧共同持有（Frame::pKeepAlive），谁最后放手谁释放；已死的池在下一次 release 时自动剔除
class BlockPoolRegistry {
public:
    static void add(const std::shared_ptr<foundation::ByteBlockPool>& pPool);
    static bool release(void* pData);   // 找到拥有它的活池并归还；找不到返回 false
    // 20260929 ZJH M9 C3（裁定 M9-c）：一块像素被几个通道共用（RGB 平面 = 3）时先登记引用数——HALCON 每个通道各调一次释放回调，
    // release 数到 0 才真归还；单独留住某个通道（AccessChannel）也就保住了整块。没登记的块一次 release 就归还（原行为）
    static void retain(void* pData, int nRefs);
    static int  liveCount();            // 20260903 ZJH 测试用：剔除已死后还剩几个
};

// 20260903 ZJH RawFrame → Frame：GenImage1Extern 引用池块，不拷贝；帧持住 pPool 保活；失败时自己把块归还并返回空
// 20260914 ZJH HC9：nPartNo 追加在末尾并带缺省，既有调用方一个字不用改。
// **件号戳在帧上而不是逐工位算**：一次相机触发 = 一件，一台相机喂多个工位时那几个工位
// 本来就该是同一件；逐工位各自数的话，某一站丢了一帧就会让它之后的件号全体错位一格——
// 那种错比「少一条记录」难查得多，因为每条记录看着都正常
abi::FramePtr buildFrame(const RawFrame& raw, const std::shared_ptr<foundation::ByteBlockPool>& pPool,
                         const QString& strCamera, abi::TriggerSource source, QString* pErr,
                         quint64 nPartNo = 0);

// 20260929 ZJH M9 C6c（设计 §1「C6 细化」C6c）：多帧采集的 N 帧拼成一个帧组——N 帧必须同尺寸、单通道、同像素类型；合成 N 通道图后**拷一份**
// （组帧不引用任何池块，各帧一放池块就回池——不拷的话组帧会一直钉着 N 块，每个持帧的地方都得按 N 块记账）；
// 身份、时刻、件号、相机、触发来源取第一帧；nGroupFrames = N。拼不成返回空并说明
abi::FramePtr buildFrameGroup(const std::vector<abi::FramePtr>& vecFrames, QString* pErr);

}
