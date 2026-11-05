#pragma once
#include <QString>
#include <QtGlobal>
#include <memory>
#include <vector>   // 20261026 ZJH P2-c1：同组帧
#include <HalconCpp.h>

namespace quartz::abi {

enum class TriggerSource { Continuous, Hardware, Software, Comm };  // 20261031 ZJH 这一帧是怎么触发的：连续采集、硬触发、软触发、通信触发

// 20260902 ZJH 不可变帧（spec §5.1）：跨线程只传 FramePtr；HImage 引用池块或 HALCON 自有内存，
// HImage 到 QImage 的转换只在适配层且显式拷贝一次
struct Frame {
    quint64            nFrameId = 0;                       // 相机内递增
    // 20260907 ZJH 终审修复波轮 2（D10 关联订正）：原注释「单调时钟微秒（Clock.h 的 nowUs）」只对假相机/
    // SimCamera 成立；插件相机（如海康）这里存的是厂商自己的时间戳，与 nowUs 不同源，纪元不保证一致，
    // 差值可正可负（PluginCamera::onFrame 末尾存 m_nLastFrameUs 那段注释对同一现象的裁定）。下游要拿 nTsUs 跨相机来源做时延/间隔
    // 计算前，必须先确认这一帧到底来自哪种相机，不能假设它总是 nowUs
    // 20260929 ZJH M9 C2（裁定 M9-a）：上面那段说的「插件相机是厂商时间戳」到此为止——插件相机也统一成主机单调时钟（回调到达宿主那一刻），
    // 厂商时间戳改存末尾的 nDeviceTsUs。帧龄（FrameQueue）、端到端时延（SignalBridge）、帧身份键都用这一个字段
    qint64             nTsUs    = 0;                       // 采集时刻微秒，主机单调时钟 nowUs（Clock.h）：插件相机 = 回调到达时刻，假相机 / SimCamera / 文件来源同源
    quint64            nPartNo  = 0;                       // 件号，0 表示未知
    QString            strCamera;                          // 相机名
    TriggerSource      source   = TriggerSource::Continuous;  // 20261031 ZJH 本帧的触发来源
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
    HalconCpp::HImage     hoImage;  // 20261031 ZJH 帧图像本体，可能引用池块里的像素（见上面的顺序约定）
    // 20260929 ZJH M9 C2（裁定 M9-a）：相机自己的时间戳（厂商纪元，海康 = nHostTimeStamp×1000）；0 = 来源没有（假相机 / SimCamera / 文件来源）。
    // 只追加在末尾：旧算子插件按旧布局读前面的字段不受影响。帧龄、过期、时延一律用 nTsUs，不用它
    qint64                nDeviceTsUs = 0;
    // 20260929 ZJH M9 C6c：帧组——多帧采集工位一次触发拍 N 帧，合成一个 N 通道图放在 hoImage（拷过一份，不钉池块）；1 = 普通单帧。
    // 只追加在末尾（同 nDeviceTsUs）：旧算子插件按旧布局读前面的字段不受影响。图像源按它的「帧序号」挑其中一帧
    int                   nGroupFrames = 1;
    // 20261026 ZJH P2-c1（设计 2026-10-26-quartz-p2c-multicam-design 裁定 P2c-1）：多相机检测工位的同组帧——工位每台相机各一帧、凑齐跑一轮，
    // 本帧 = 工位第一台相机的（主帧），其余几台的挂在这里（与工位相机表同序、不含主帧）；单相机工位为空。
    // 只追加在末尾（同 nDeviceTsUs）；尺寸变了按 v4 的规矩升 kAbiVersion 到 5（没重建的旧插件注册前就被拒）。图像源按自己的「相机」参数在本帧与这里挑一帧
    std::vector<std::shared_ptr<const Frame>> vecPeers;
};
using FramePtr = std::shared_ptr<const Frame>;  // 20261031 ZJH 跨线程传帧一律用这个只读共享指针

}
