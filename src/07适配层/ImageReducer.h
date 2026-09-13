#pragma once
// 20260913 ZJH HC2-T1：显示出口的降采样内核（HC2 设计 §3.2）。
// 只有 QtCore + HALCON，没有 QWidget、没有 GL、没有事件循环——所以只有 QCoreApplication 的
// 单元用例进程能直接跑它，也因此它能被放到任意工作线程上（DisplayWorker 就是这么用的）。
//
// 它与界面线的 `src/09界面/图像视图/ImagePyramid` **不是同一件事**，职责刻意切开：
//   ImagePyramid —— 服务**交互式缩放**：多级常驻缓存、按瓦片抠像素喂 glTexImage2D，随视口反复取用；
//   ImageReducer —— 只做**一次性降到视口尺寸**：无缓存、无瓦片、算完就走，产出一张独立的小图。
// 两者接口不同、生命周期不同，不要合并。
#include <QString>
#include <QtGlobal>
#include <HalconCpp.h>

namespace quartz::ui {

// 20260913 ZJH 一张给界面用的缩小图。**像素是 HALCON 自有内存，绝不引用相机池块**——
// 这是整条显示出口存在的理由：产出它之后，源帧（`abi::Frame`，可能引用池块）就能立刻归还，
// 显示方不再长期扣着采集侧的内存。TestImageReducer ③ 用「源图析构后本图仍可读」钉住这条
struct DisplayImage {
    HalconCpp::HImage hoImage;      // 已缩到显示尺寸的图
    int    nSrcWidth  = 0;          // 源图幅（界面把屏幕坐标换算回原图坐标要用）
    int    nSrcHeight = 0;
    double dScale     = 1.0;        // 缩放比 = 本图宽 / 源宽，恒 ≤ 1
    int    nLevel     = 0;          // 逐级减半的级数，0 = 没缩
    qint64 nReduceUs  = 0;          // 这一次降采样的耗时，进统计用
};

class ImageReducer {
public:
    // 20260913 ZJH 该降到第几级（逐级减半）。口径是「**取不欠采样的最后一级**」——
    // 选过头（层尺寸已小于真正上屏的尺寸）等于让界面再把图放大回去，量测界面上
    // 一行一像素宽的缺陷会被整行抹掉；选不足则白扛一张大图。
    //
    // 关键：判据是**适口后真正上屏的尺寸**，不是调用方给的目标框。二者在长宽比不匹配时
    // 差得很远：8192×128 的线扫图放进 1920×1080 的框，适口比是 min(1920/8192, 1080/128)
    // = 0.234（**宽度**是约束轴），上屏只有 1920×30；若按「目标框两轴都要 ≥」判，
    // 高度 128 一开始就小于 1080，会得出「一级都不能降」——白扛 8192 宽的图。
    // 所以先算适口比 dFit = min(nDstW/nSrcW, nDstH/nSrcH)，上屏尺寸 = 源 × dFit，
    // 再取「下一级仍不小于上屏尺寸」的最后一级。dFit ≥ 1（目标比源大）时返回 0：**绝不放大**。
    // 非法入参（任一尺寸 ≤ 0）返回 0，不抛
    static int levelFor(int nSrcW, int nSrcH, int nDstW, int nDstH);

    // 20260913 ZJH 逐级减半到 levelFor 定的那一级，写进 pOut。
    // **为什么逐级减半而不是一次缩到位**：HC2 设计 §2 的实测——同为 weighted，
    // 29 MP 逐级两次是 11.6 ms，而一次大倍率直缩要 14.7 ms（大倍率下核很大）。
    // 插值用 "weighted"，抛异常时回落 "constant"（与界面线 GlImageView 的 D-4 同一取舍，不另立一套）。
    // 失败返回 false 并写 pErr（空图、尺寸非正、pOut 为空、HALCON 异常），绝不半途写坏 pOut
    static bool reduceTo(const HalconCpp::HImage& hoSrc, int nDstW, int nDstH,
                         DisplayImage* pOut, QString* pErr = nullptr);
};

}
