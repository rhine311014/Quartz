#pragma once
// 20260913 ZJH HC3-T2：异步存图（HC3 设计 §3.2）。`AsyncSink<ImageWriteJob>` 的具体化——
// M3-T1 的 `ImageSave` 节点只管往里扔活，工位线程一行磁盘代码都不碰。
//
// 分工：**出口的形状属架构线，装什么东西进去属功能线**。命名模板怎么展开、
// 什么条件下才存（全部/NG/OK/抽样）、叠不叠加图元，都是 `ImageSave` 节点的事；
// 这里只负责「交出去之后不阻塞、满了如实回报、失败可见、停机写完、超配额滚动删」。
// 20260927 ZJH ① P0（结果落库与按条件存图）：存图最终挂在工位发布链上的落盘出口（PersistService），
// 不做 ImageSave 节点（理由见 docs/superpowers/specs/2026-09-27-quartz-result-storage-design.md §10）。「超配额滚动删」移交独立的清盘线程
// DiskJanitor——这里原来的配额只扫一层目录、重启后从 0 计数、删文件不看名字，与按日期分目录存图整个冲突
#include "AsyncSink.h"
#include "Frame.h"
#include <QString>
#include <QtGlobal>
#include <functional>
#include <memory>
#include <HalconCpp.h>

namespace quartz::vision {

// 20260913 ZJH 一张待写的图。
// **pKeepAlive 是必须的**，理由与 `abi::Frame` 里 pKeepAlive 排在 hoImage 之前同源：
// 写盘发生在**另一条线程、另一个时刻**，hoImage 若引用相机池块，池块不能在这期间被回收。
// 这里与显示出口正好相反——显示出口产出小图后**立刻放掉**帧（池块当场归还），
// 存图出口反而必须**持住**帧直到写完。调用方若传的是自己深拷过的图，可以不带。
// 20260927 ZJH 评审（线程线）：**成员顺序有意义**，成员按声明逆序析构——
//   · pToken 排第一 ⇒ 最后死：在途额度要等池块真正还回去之后才放，否则工位能在旧块还没归还时再塞一张进来，
//     同一台相机实际扣住 K+1 块，帧账里「落盘出口在途 K」那一行就不再是实数；
//   · pKeepAlive 排在 hoImage 之前 ⇒ 比图后死：与 abi::Frame 同一条 C1 规矩（池必须比引用它内存的 HImage 后析构）。
//     HC3 原来把 hoImage 排在前面，是反的——平时靠相机还持着池掩盖住，换型时相机先析构就会露出来
struct ImageWriteJob {
    std::shared_ptr<void> pToken;                        // 20260927 ZJH ① P0：在途令牌，见下方说明；**必须排第一**
    abi::FramePtr     pKeepAlive;                        // 见上：引用池块时必须带
    HalconCpp::HImage hoImage;  // 20261031 ZJH 要写的图，可能引用相机池块
    // 20260913 ZJH 完整目标路径，命名模板在调用方展开。
    // 20260927 ZJH ① P0：扩展名以**实际落盘**为准——没带或带的与格式不符时补上格式的标准扩展名
    // （tiff → .tif、jpeg → .jpg，HALCON 自己就是这么落盘的）；带了本格式认可的扩展名（.tif/.tiff、.jpg/.jpeg）则原样用
    QString           strPath;
    QString           strFormat = QStringLiteral("png");  // png / bmp / tiff / tiff lzw（20260927 ① P0 加）/ jpeg
    // 20260927 ZJH ① P0：JPEG 质量 1–100（HALCON 写法是 'jpeg 90'，空格分隔——HC3 头注写的 'jpeg:<n>' 从来不认）。
    // 0 = HALCON 缺省；只对 jpeg 有效
    int               nJpegQuality = 0;
    // 20260927 ZJH ① P0：写完（成功或失败）在**写盘线程**上调一次。strFinalPath 是实际落盘路径，nBytes 是文件大小（失败为 0）。
    // 落盘出口拿它回报库里的图状态、给清盘线程记账；实现方必须线程安全且不阻塞
    std::function<void(bool bOk, const QString& strFinalPath, qint64 nBytes, const QString& strErr)> fnDone;
    // 20260927 ZJH ① P0：在途令牌（成员在结构体最前面）。出口按相机限在途（帧账 §5），令牌**析构**即还额度——写完、写失败、
    // 排空超时放弃、submit 被拒后丢弃，四条路都靠析构兜住，不必在每条路上各记一次「还」。
    // 令牌的删除器会在写盘线程上、甚至在 AsyncSink 的锁外逐条析构时被调：只许做一次原子减，不许拿锁
};

// 20261031 ZJH 异步存图器：工位线程只投递，写盘在后台线程完成
class ImageWriter {
public:
    struct Config {  // 20261031 ZJH 写盘队列的配置
        // 20260913 ZJH 缺省容量按**记录**的量级给的，存图场景应当显式调小：
        // 队列里每条都可能扣着一块相机池块，容量直接等价于「最多扣多少块」（HC3 设计 §7）
        int     nCapacity   = 16;
        int     nDrainMs    = 10000;      // 停机排空上限
    };
    using Stats = foundation::AsyncSink<ImageWriteJob>::Stats;  // 20261031 ZJH 投递、丢弃、写成等计数，沿用异步出口的统计

    explicit ImageWriter(const Config& cfg);                    // 20261031 ZJH 按配置建队列，不起线程
    ~ImageWriter();  // 20261031 ZJH 析构时排空并停线程
    ImageWriter(const ImageWriter&) = delete;                   // 20261031 ZJH 持写盘线程，禁止拷贝
    ImageWriter& operator=(const ImageWriter&) = delete;        // 20261031 ZJH 同上，禁止拷贝赋值

    bool start();  // 20261031 ZJH 起写盘线程，返回是否起成功
    void stop();                                  // 排空后退出；析构自动调用
    bool submit(ImageWriteJob job);                // 任意线程；**绝不阻塞**；false = 没收下
    Stats stats() const;  // 20261031 ZJH 读一份统计快照
    int depth() const;                            // 20260927 ZJH ① P0：队列里还有几条（状态面板用）

    // 20260927 ZJH ① P0：格式名 → HALCON 格式串与标准扩展名（不带点）。纯函数，供出口与用例共用；
    // 不认识的格式返回 false——**绝不默默换成 png**（现场会以为存了 tiff，追溯时才发现是别的）
    static bool formatSpec(const QString& strFormat, int nJpegQuality, QString* pHalconFormat, QString* pExt);
    // 20260927 ZJH ① P0：按格式定实际落盘路径（见 ImageWriteJob::strPath 的规则）
    static QString finalPathFor(const QString& strPath, const QString& strExt);
    // 20260929 ZJH 16 位图：这张图实际能存成的格式。bmp / jpeg 只收 8 位，16 位（uint2）存它们改 png（保留 16 位；用户 09-28 裁定）；
    // 其余原样返回（别的像素类型装不下时由写盘那一步当场说清，不在这里替它悄悄换）。落盘出口要**先**拿它再算路径——
    // 库里记的路径与盘上的文件必须同一个扩展名
    static QString storableFormat(const QString& strFormat, const HalconCpp::HImage& hoImage);

private:
    class Impl;  // 20261031 ZJH 实现细节藏在源文件里
    std::unique_ptr<Impl> m_pImpl;  // 20261031 ZJH 实现对象
};

}
