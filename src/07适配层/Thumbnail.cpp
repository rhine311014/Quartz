// 20260915 ZJH M3-T4：HImage → 小 QImage（见 Thumbnail.h 头注）
#include "Thumbnail.h"

#include <HalconCpp.h>
#include <algorithm>
#include <cstring>

namespace quartz::ui {

QImage thumbnailOf(const HalconCpp::HImage& hoImage, int nMaxSide) {
    try {
        if (!hoImage.IsInitialized() || nMaxSide < 1) return QImage();
        Hlong nW = 0, nH = 0;
        hoImage.GetImageSize(&nW, &nH);
        if (nW < 1 || nH < 1) return QImage();
        // 20260915 ZJH 只缩不放：长边超过 nMaxSide 才缩，小图原样拷（放大一张 64×48 的图没有意义）
        const double dScale = std::min(1.0, static_cast<double>(nMaxSide) / static_cast<double>(std::max(nW, nH)));
        HalconCpp::HImage hoSmall = dScale < 1.0 ? hoImage.ZoomImageFactor(dScale, dScale, "constant") : hoImage;
        // 20260915 ZJH 非 byte 类型（uint2/real…）先转 byte：QImage 没有 16 位灰度的通用格式，缩略图也不需要
        HalconCpp::HString strType = hoSmall.GetImageType();
        if (strType != "byte") hoSmall = hoSmall.ConvertImageType("byte");
        const Hlong nChannels = hoSmall.CountChannels()[0].L();
        Hlong nSW = 0, nSH = 0;
        if (nChannels >= 3) {
            void *pR = nullptr, *pG = nullptr, *pB = nullptr;
            HalconCpp::HString strT;
            hoSmall.GetImagePointer3(&pR, &pG, &pB, &strT, &nSW, &nSH);
            QImage img(static_cast<int>(nSW), static_cast<int>(nSH), QImage::Format_RGB888);
            const auto* r = static_cast<const unsigned char*>(pR);
            const auto* g = static_cast<const unsigned char*>(pG);
            const auto* b = static_cast<const unsigned char*>(pB);
            for (Hlong y = 0; y < nSH; ++y) {
                unsigned char* pLine = img.scanLine(static_cast<int>(y));
                for (Hlong x = 0; x < nSW; ++x) {
                    const Hlong i = y * nSW + x;
                    pLine[x * 3] = r[i]; pLine[x * 3 + 1] = g[i]; pLine[x * 3 + 2] = b[i];
                }
            }
            return img;
        }
        HalconCpp::HString strT;
        const void* pData = hoSmall.GetImagePointer1(&strT, &nSW, &nSH);
        QImage img(static_cast<int>(nSW), static_cast<int>(nSH), QImage::Format_Grayscale8);
        const auto* pSrc = static_cast<const unsigned char*>(pData);
        for (Hlong y = 0; y < nSH; ++y) std::memcpy(img.scanLine(static_cast<int>(y)), pSrc + y * nSW, static_cast<size_t>(nSW));   // HALCON 行连续无填充，QImage 行有 4 字节对齐，逐行拷
        return img;
    } catch (HalconCpp::HException&) {
        return QImage();
    }
}

}
