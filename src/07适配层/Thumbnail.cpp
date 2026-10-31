// 20260915 ZJH M3-T4：HImage → 小 QImage（见 Thumbnail.h 头注）
#include "Thumbnail.h"

#include <HalconCpp.h>
#include <algorithm>
#include <cstring>

namespace quartz::ui {

// 20261031 ZJH 把 HImage 换成长边不超过 nMaxSide 的小 QImage，像素拷一份，出错返回空图
QImage thumbnailOf(const HalconCpp::HImage& hoImage, int nMaxSide) {
    try {  // 20261031 ZJH 任何 HALCON 异常都接住，返回空图
        if (!hoImage.IsInitialized() || nMaxSide < 1) return QImage();  // 20261031 ZJH 图没初始化或边长非法：返回空图
        Hlong nW = 0, nH = 0;  // 20261031 ZJH 原图宽高
        hoImage.GetImageSize(&nW, &nH);  // 20261031 ZJH 取原图尺寸
        if (nW < 1 || nH < 1) return QImage();  // 20261031 ZJH 空图：返回空图
        // 20260915 ZJH 只缩不放：长边超过 nMaxSide 才缩，小图原样拷（放大一张 64×48 的图没有意义）
        const double dScale = std::min(1.0, static_cast<double>(nMaxSide) / static_cast<double>(std::max(nW, nH)));
        // 20261031 ZJH 长边超了才按比例缩，否则沿用原图
        HalconCpp::HImage hoSmall = dScale < 1.0 ? hoImage.ZoomImageFactor(dScale, dScale, "constant") : hoImage;
        // 20260915 ZJH 非 byte 类型（uint2/real…）先转 byte：QImage 没有 16 位灰度的通用格式，缩略图也不需要
        HalconCpp::HString strType = hoSmall.GetImageType();
        if (strType != "byte") hoSmall = hoSmall.ConvertImageType("byte");  // 20261031 ZJH 不是 byte 才转，转完放回 hoSmall
        const Hlong nChannels = hoSmall.CountChannels()[0].L();             // 20261031 ZJH 通道数，决定按彩色还是灰度拷
        Hlong nSW = 0, nSH = 0;  // 20261031 ZJH 缩后的宽高，取像素指针时填
        if (nChannels >= 3) {    // 20261031 ZJH 三通道及以上：按 RGB 彩色拷
            void *pR = nullptr, *pG = nullptr, *pB = nullptr;               // 20261031 ZJH 三个通道各自的像素指针
            HalconCpp::HString strT;  // 20261031 ZJH 像素类型（此处已是 byte，不再看）
            hoSmall.GetImagePointer3(&pR, &pG, &pB, &strT, &nSW, &nSH);     // 20261031 ZJH 取三通道的像素指针与宽高
            QImage img(static_cast<int>(nSW), static_cast<int>(nSH), QImage::Format_RGB888);  // 20261031 ZJH 目标 QImage，每像素 3 字节
            const auto* r = static_cast<const unsigned char*>(pR);          // 20261031 ZJH 红通道按字节读
            const auto* g = static_cast<const unsigned char*>(pG);          // 20261031 ZJH 绿通道按字节读
            const auto* b = static_cast<const unsigned char*>(pB);          // 20261031 ZJH 蓝通道按字节读
            for (Hlong y = 0; y < nSH; ++y) {  // 20261031 ZJH 逐行拷
                unsigned char* pLine = img.scanLine(static_cast<int>(y));   // 20261031 ZJH QImage 这一行的起点（行尾有对齐填充）
                for (Hlong x = 0; x < nSW; ++x) {  // 20261031 ZJH 逐像素交织成 RGB
                    const Hlong i = y * nSW + x;   // 20261031 ZJH 源像素下标（HALCON 行连续无填充）
                    // 20261031 ZJH 三个平面上同一像素依次写进 R、G、B 三个字节
                    pLine[x * 3] = r[i]; pLine[x * 3 + 1] = g[i]; pLine[x * 3 + 2] = b[i];
                }
            }
            return img;  // 20261031 ZJH 返回彩色缩略图（自有内存）
        }
        HalconCpp::HString strT;  // 20261031 ZJH 像素类型（此处已是 byte，不再看）
        const void* pData = hoSmall.GetImagePointer1(&strT, &nSW, &nSH);  // 20261031 ZJH 取第一通道的像素指针与宽高
        QImage img(static_cast<int>(nSW), static_cast<int>(nSH), QImage::Format_Grayscale8);  // 20261031 ZJH 目标 QImage，8 位灰度
        const auto* pSrc = static_cast<const unsigned char*>(pData);      // 20261031 ZJH 源像素按字节读
        for (Hlong y = 0; y < nSH; ++y) std::memcpy(img.scanLine(static_cast<int>(y)), pSrc + y * nSW, static_cast<size_t>(nSW));   // HALCON 行连续无填充，QImage 行有 4 字节对齐，逐行拷
        return img;  // 20261031 ZJH 返回灰度缩略图（自有内存）
    } catch (HalconCpp::HException&) {  // 20261031 ZJH HALCON 出错
        return QImage();  // 20261031 ZJH 不抛，返回空图
    }
}

}
