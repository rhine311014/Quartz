#pragma once
// 20260913 ZJH HC2-T2：显示出口的数据契约，单独一个头文件。
// 为什么不放在 ImageReducer.h 里：`RecordView`（纯 DTO）要带这个字段，而 DTO 不该反过来依赖
// 产生它的那个内核；两边各自包含这个小头，依赖方向就是单向的。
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

}
