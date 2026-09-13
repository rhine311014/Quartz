// 20260913 ZJH 裸像素取出与拷出的实现。
#include "HostImage.h"

#include <cstring>

using namespace HalconCpp;

namespace quartz::host {

namespace {

// 20260913 ZJH 取第 nChannel（1 基，与 HALCON 一致）个通道的像素指针。
// 做法照 src/09界面/图像视图/ImagePyramid.cpp 的 channelPointer，那边是权威出处
bool planeOf(const HImage& hoImage, Hlong nChannel, RawImageView::Plane* pOut, Hlong* pW, Hlong* pH,
             QString* pErr) {
    // 20260913 ZJH 先抽单通道：多通道图直接调 GetImagePointer1Rect 语义不明确，
    // 而 AccessChannel 返回的是共享同一块像素的单通道图，没有额外拷贝
    pOut->hoChannel = hoImage.AccessChannel(nChannel);

    Hlong nHorizontalBitPitch = 0;
    Hlong nBitsPerPixel       = 0;
    void* pRaw = pOut->hoChannel.GetImagePointer1Rect(pW, pH, &pOut->nPitch, &nHorizontalBitPitch,
                                                      &nBitsPerPixel);
    if (pRaw == nullptr) {
        if (pErr) *pErr = QStringLiteral("取图像数据指针失败（通道 %1）").arg(static_cast<int>(nChannel));
        return false;
    }
    // 20260913 ZJH 只认 8 位、且水平方向也是一像素 8 位。位图与 16 位图在这里拦住，
    // 不进到下面的 memcpy——否则会按 1 字节步长读 2 字节数据，交出去的是「半张噪声」
    if (nBitsPerPixel != 8 || nHorizontalBitPitch != 8) {
        if (pErr) {
            *pErr = QStringLiteral("只支持 8 位像素，本图每像素 %1 位（水平位距 %2）")
                        .arg(static_cast<int>(nBitsPerPixel))
                        .arg(static_cast<int>(nHorizontalBitPitch));
        }
        return false;
    }
    pOut->pData = static_cast<const unsigned char*>(pRaw);
    return true;
}

}   // namespace

bool describeImage(const HImage& hoImage, RawImageView* pOut, QString* pErr) {
    if (!pOut) return false;
    *pOut = RawImageView();

    try {
        const Hlong nChannels = hoImage.CountChannels();
        // 20260913 ZJH 一通道（灰度）与三通道（彩色）之外一律拒绝。四通道与 16 位图不是「少见」，
        // 是**语义要另定**：谁在乎 alpha、谁在乎高位，得由要它的那一方说清楚再加
        if (nChannels != 1 && nChannels != 3) {
            if (pErr) {
                *pErr = QStringLiteral("只支持 1 或 3 通道，本图 %1 通道").arg(static_cast<int>(nChannels));
            }
            return false;
        }

        for (Hlong i = 1; i <= nChannels; ++i) {
            RawImageView::Plane plane;
            Hlong               nW = 0, nH = 0;
            if (!planeOf(hoImage, i, &plane, &nW, &nH, pErr)) return false;
            if (i == 1) {
                pOut->nWidth  = static_cast<int>(nW);
                pOut->nHeight = static_cast<int>(nH);
            } else if (static_cast<int>(nW) != pOut->nWidth || static_cast<int>(nH) != pOut->nHeight) {
                // 20260913 ZJH 通道尺寸不一致：理论上不该发生，但真发生了就必须停——
                // 往下走会按第一个通道的尺寸去读别的通道，越界读
                if (pErr) *pErr = QStringLiteral("各通道尺寸不一致，无法交错拷出");
                return false;
            }
            pOut->planes.push_back(std::move(plane));
        }

        pOut->nChannels = static_cast<int>(nChannels);
        pOut->nStride   = pOut->nWidth * pOut->nChannels;
        if (pOut->nWidth <= 0 || pOut->nHeight <= 0) {
            if (pErr) *pErr = QStringLiteral("图幅非法：%1×%2").arg(pOut->nWidth).arg(pOut->nHeight);
            return false;
        }
        return true;
    } catch (const HException& e) {
        if (pErr) *pErr = QStringLiteral("HALCON 异常：%1").arg(QString::fromUtf8(e.ErrorMessage().Text()));
        return false;
    }
}

bool copyImage(const RawImageView& view, unsigned char* pBuf, int nCap, QString* pErr) {
    if (!pBuf) {
        if (pErr) *pErr = QStringLiteral("目标缓冲为空");
        return false;
    }
    const int nNeed = view.bytes();
    if (nCap < nNeed) {
        // 20260913 ZJH 不够就**一个字节都不写**。写一半会让上位机把半张图当整张显示，
        // 而它看起来是「相机坏了」，查到这里要很久
        if (pErr) *pErr = QStringLiteral("缓冲不足：需要 %1 字节，给了 %2").arg(nNeed).arg(nCap);
        return false;
    }
    if (view.planes.size() != static_cast<size_t>(view.nChannels)) {
        if (pErr) *pErr = QStringLiteral("视图未初始化");
        return false;
    }

    if (view.nChannels == 1) {
        // 20260913 ZJH 逐行拷：源行首之间隔 nPitch，目标紧凑排列。
        // 一次 memcpy 拷完整幅只在 nPitch == nWidth 时才对，而那是碰运气
        const RawImageView::Plane& p = view.planes[0];
        for (int r = 0; r < view.nHeight; ++r) {
            std::memcpy(pBuf + static_cast<size_t>(r) * view.nStride,
                        p.pData + static_cast<size_t>(r) * p.nPitch,
                        static_cast<size_t>(view.nWidth));
        }
        return true;
    }

    // 20260913 ZJH 平面 → 交错。HALCON 的通道次序是 R、G、B，所以交错出来是 RGB888。
    // 逐像素写而不是三次 memcpy：交错本来就没有连续可拷的段
    for (int r = 0; r < view.nHeight; ++r) {
        unsigned char* pDst = pBuf + static_cast<size_t>(r) * view.nStride;
        const unsigned char* pR = view.planes[0].pData + static_cast<size_t>(r) * view.planes[0].nPitch;
        const unsigned char* pG = view.planes[1].pData + static_cast<size_t>(r) * view.planes[1].nPitch;
        const unsigned char* pB = view.planes[2].pData + static_cast<size_t>(r) * view.planes[2].nPitch;
        for (int c = 0; c < view.nWidth; ++c) {
            pDst[c * 3 + 0] = pR[c];
            pDst[c * 3 + 1] = pG[c];
            pDst[c * 3 + 2] = pB[c];
        }
    }
    return true;
}

}   // namespace quartz::host
