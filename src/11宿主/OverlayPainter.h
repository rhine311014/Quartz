#pragma once
// 20260913 ZJH 把叠加图元烧进一张图。**本文件不 include HALCON**——
// 它只吃「一块紧凑排列的像素 + 一串图元」，所以能直接编进测试目标里跑纯逻辑，
// 不需要 DLL、不需要 Qt 应用实例（画文字才需要，见下）。
//
// 与 HostImage 的分工：HostImage 负责从 HALCON 把像素弄成紧凑排列（处理行间距与平面交错），
// 本文件负责在那块像素上画。两件事分开，画的这一半才测得动。
#include "Overlay.h"
#include <QImage>
#include <QVector>

namespace quartz::host {

// 20260913 ZJH 底图描述：紧凑排列的像素块。1 通道按灰度铺开成三通道，3 通道按 RGB 直接用
struct BaseImage {
    const unsigned char* pData    = nullptr;  // 20261031 ZJH 像素块首地址（只读，为空表示没有底图）
    int                  nWidth   = 0;        // 20261031 ZJH 图宽（像素）
    int                  nHeight  = 0;    // 20261031 ZJH 图高（像素）
    int                  nChannels = 0;   // 1 或 3
    int                  nStride  = 0;    // 每行字节数
};

// 20260913 ZJH 产出 **Format_RGB888**。这里刻意用自然的 RGB 而不是给 GDI+ 准备的 BGR：
// 画图这一层用自然色序才好读、好测（QImage::pixel 按格式解释）；
// 「喂给 GDI+ 要 BGR」是**边界上的事**，由 qz_image_copy 拷出时一次换掉，
// 不让色序问题渗进绘制逻辑里。
//
// 语义色映射与界面一致（取值抄自 src/09界面/主题/Theme.cpp 的浅色令牌）。
// **这份取值是重复的**：Theme 在 quartz_ui 里，而本 DLL 不能依赖界面层。
// 改主题色时两处要一起改——这一条已记进验收记录的遗留项
QImage bakeOverlay(const BaseImage& base, const QVector<abi::OverlayItem>& overlays);

}   // namespace quartz::host
