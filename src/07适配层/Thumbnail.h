#pragma once
// 20260915 ZJH M3-T4（历史与 NG 墙）：HImage → 小 QImage 的唯一换算口子。abi/Frame.h 的约定是"HImage 到 QImage 的转换
// 只在适配层且显式拷贝一次"，这里就是那一次：先用 HALCON 按长边缩到 nMaxSide（不放大），再把像素拷进 QImage
// （byte 灰度 → Grayscale8；三通道 → RGB888；其它类型先转 byte）。返回的 QImage 自有内存，与池块无关，想留多久留多久
#include <QImage>

namespace HalconCpp { class HImage; }

namespace quartz::ui {

// 20260915 ZJH 未初始化的 HImage 或任何 HALCON 异常 → 返回空 QImage（isNull），不抛
QImage thumbnailOf(const HalconCpp::HImage& hoImage, int nMaxSide);

}
