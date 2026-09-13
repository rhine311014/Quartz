#pragma once
// 20260913 ZJH HC3-T2：异步存图（HC3 设计 §3.2）。`AsyncSink<ImageWriteJob>` 的具体化——
// M3-T1 的 `ImageSave` 节点只管往里扔活，工位线程一行磁盘代码都不碰。
//
// 分工：**出口的形状属架构线，装什么东西进去属功能线**。命名模板怎么展开、
// 什么条件下才存（全部/NG/OK/抽样）、叠不叠加图元，都是 `ImageSave` 节点的事；
// 这里只负责「交出去之后不阻塞、满了如实回报、失败可见、停机写完、超配额滚动删」。
#include "AsyncSink.h"
#include "Frame.h"
#include <QString>
#include <QtGlobal>
#include <memory>
#include <HalconCpp.h>

namespace quartz::vision {

// 20260913 ZJH 一张待写的图。
// **pKeepAlive 是必须的**，理由与 `abi::Frame` 里 pKeepAlive 排在 hoImage 之前同源：
// 写盘发生在**另一条线程、另一个时刻**，hoImage 若引用相机池块，池块不能在这期间被回收。
// 这里与显示出口正好相反——显示出口产出小图后**立刻放掉**帧（池块当场归还），
// 存图出口反而必须**持住**帧直到写完。调用方若传的是自己深拷过的图，可以不带。
struct ImageWriteJob {
    HalconCpp::HImage hoImage;
    abi::FramePtr     pKeepAlive;                        // 见上：引用池块时必须带
    QString           strPath;                           // 完整目标路径，命名模板在调用方展开
    QString           strFormat = QStringLiteral("png"); // png / bmp / tiff / jpeg（质量走 jpeg:<n>）
};

class ImageWriter {
public:
    struct Config {
        // 20260913 ZJH 缺省容量按**记录**的量级给的，存图场景应当显式调小：
        // 队列里每条都可能扣着一块相机池块，容量直接等价于「最多扣多少块」（HC3 设计 §7）
        int     nCapacity   = 16;
        int     nDrainMs    = 10000;      // 停机排空上限
        QString strQuotaDir;              // 非空即开启配额滚动删除，作用于这个目录
        qint64  nQuotaBytes = 0;          // 目录字节上限；配合 strQuotaDir 使用
    };
    using Stats = foundation::AsyncSink<ImageWriteJob>::Stats;

    explicit ImageWriter(const Config& cfg);
    ~ImageWriter();
    ImageWriter(const ImageWriter&) = delete;
    ImageWriter& operator=(const ImageWriter&) = delete;

    bool start();
    void stop();                                  // 排空后退出；析构自动调用
    bool submit(ImageWriteJob job);                // 任意线程；**绝不阻塞**；false = 没收下
    Stats stats() const;
    // 20260913 ZJH 配额删掉过多少个文件。不在 AsyncSink::Stats 里是因为那是通用件的账，
    // 「删了几个文件」只有存图才有
    quint64 quotaDeleted() const;

private:
    class Impl;
    std::unique_ptr<Impl> m_pImpl;
};

}
