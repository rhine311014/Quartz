// 20260913 ZJH 裸像素取出与拷出的实现。
#include "HostImage.h"

#include <cstring>

using namespace HalconCpp;  // 20261031 ZJH 引入 HALCON 的 C++ 类（HImage 等），省去命名空间前缀

namespace quartz::host {

namespace {

// 20260913 ZJH 取第 nChannel（1 基，与 HALCON 一致）个通道的像素指针。
// 做法照 src/09界面/图像视图/ImagePyramid.cpp 的 channelPointer，那边是权威出处
bool planeOf(const HImage& hoImage, Hlong nChannel, RawImageView::Plane* pOut, Hlong* pW, Hlong* pH,
             QString* pErr) {
    // 20260913 ZJH 先抽单通道：多通道图直接调 GetImagePointer1Rect 语义不明确，
    // 而 AccessChannel 返回的是共享同一块像素的单通道图，没有额外拷贝
    pOut->hoChannel = hoImage.AccessChannel(nChannel);

    Hlong nHorizontalBitPitch = 0;  // 20261031 ZJH 相邻像素之间隔几位（8 位图应为 8）
    Hlong nBitsPerPixel       = 0;  // 20261031 ZJH 每个像素实际用几位（8 位图应为 8）
    // 20261031 ZJH 取该通道的像素首地址，同时拿到宽、高、行距（字节）、水平位距和每像素位数
    void* pRaw = pOut->hoChannel.GetImagePointer1Rect(pW, pH, &pOut->nPitch, &nHorizontalBitPitch,
                                                      &nBitsPerPixel);
    // 20261031 ZJH 指针为空：这个通道取不到像素
    if (pRaw == nullptr) {
        if (pErr) *pErr = QStringLiteral("取图像数据指针失败（通道 %1）").arg(static_cast<int>(nChannel));  // 20261031 ZJH 把原因（带通道号）交给调用方
        return false;  // 20261031 ZJH 取指针失败，返回假
    }
    // 20260913 ZJH 只认 8 位、且水平方向也是一像素 8 位。位图与 16 位图在这里拦住，
    // 不进到下面的 memcpy——否则会按 1 字节步长读 2 字节数据，交出去的是「半张噪声」
    if (nBitsPerPixel != 8 || nHorizontalBitPitch != 8) {
        // 20261031 ZJH 调用方要错误信息时才写
        if (pErr) {
            // 20261031 ZJH 写出位深不符的原因，带上实测的每像素位数与水平位距
            *pErr = QStringLiteral("只支持 8 位像素，本图每像素 %1 位（水平位距 %2）")
                        .arg(static_cast<int>(nBitsPerPixel))
                        .arg(static_cast<int>(nHorizontalBitPitch));
        }
        return false;  // 20261031 ZJH 位深不符，返回假
    }
    pOut->pData = static_cast<const unsigned char*>(pRaw);  // 20261031 ZJH 记下像素首地址，后面逐行拷贝要用
    return true;       // 20261031 ZJH 取指针成功，返回真
}

}   // namespace

// 20261031 ZJH 描述一幅 HALCON 图：校验通道数与位深，取出各通道的像素指针与行距。成功返回真，失败时原因写进 pErr
bool describeImage(const HImage& hoImage, RawImageView* pOut, QString* pErr) {
    if (!pOut) return false;  // 20261031 ZJH 输出指针为空：无处可写，返回假
    *pOut = RawImageView();   // 20261031 ZJH 先把输出复位成空视图，失败时不留半截数据

    try {                     // 20261031 ZJH HALCON 调用可能抛异常，统一在下面的 catch 里接住
        const Hlong nChannels = hoImage.CountChannels();  // 20261031 ZJH 这幅图的通道数
        // 20260913 ZJH 一通道（灰度）与三通道（彩色）之外一律拒绝。四通道与 16 位图不是「少见」，
        // 是**语义要另定**：谁在乎 alpha、谁在乎高位，得由要它的那一方说清楚再加
        if (nChannels != 1 && nChannels != 3) {
            // 20261031 ZJH 调用方要错误信息时才写
            if (pErr) {
                *pErr = QStringLiteral("只支持 1 或 3 通道，本图 %1 通道").arg(static_cast<int>(nChannels));  // 20261031 ZJH 写出通道数不支持的原因
            }
            return false;  // 20261031 ZJH 通道数不支持，返回假
        }

        // 20261031 ZJH 逐个通道取像素指针（HALCON 的通道号从 1 起）
        for (Hlong i = 1; i <= nChannels; ++i) {
            RawImageView::Plane plane;  // 20261031 ZJH 本通道的平面信息
            Hlong               nW = 0, nH = 0;  // 20261031 ZJH 本通道的宽和高
            if (!planeOf(hoImage, i, &plane, &nW, &nH, pErr)) return false;  // 20261031 ZJH 取本通道指针，失败就整体失败（原因已写进 pErr）
            // 20261031 ZJH 第一个通道：用它的宽高作为整幅图的尺寸
            if (i == 1) {
                pOut->nWidth  = static_cast<int>(nW);                        // 20261031 ZJH 记下图宽
                pOut->nHeight = static_cast<int>(nH);                        // 20261031 ZJH 记下图高
            } else if (static_cast<int>(nW) != pOut->nWidth || static_cast<int>(nH) != pOut->nHeight) {  // 20261031 ZJH 后面的通道：尺寸与第一个不同
                // 20260913 ZJH 通道尺寸不一致：理论上不该发生，但真发生了就必须停——
                // 往下走会按第一个通道的尺寸去读别的通道，越界读
                if (pErr) *pErr = QStringLiteral("各通道尺寸不一致，无法交错拷出");
                return false;  // 20261031 ZJH 各通道尺寸不一致，返回假
            }
            pOut->planes.push_back(std::move(plane));  // 20261031 ZJH 把本通道加入视图（移动，不拷像素）
        }

        pOut->nChannels = static_cast<int>(nChannels);  // 20261031 ZJH 记下通道数
        pOut->nStride   = pOut->nWidth * pOut->nChannels;  // 20261031 ZJH 目标每行字节数 = 图宽乘通道数（紧凑排列，无填充）
        // 20261031 ZJH 图宽或图高不是正数：图幅非法
        if (pOut->nWidth <= 0 || pOut->nHeight <= 0) {
            if (pErr) *pErr = QStringLiteral("图幅非法：%1×%2").arg(pOut->nWidth).arg(pOut->nHeight);  // 20261031 ZJH 写出图幅非法的原因
            return false;  // 20261031 ZJH 返回假
        }
        return true;       // 20261031 ZJH 全部通道描述完，返回真
    } catch (const HException& e) {  // 20261031 ZJH HALCON 抛了异常：转成错误信息返回
        if (pErr) *pErr = QStringLiteral("HALCON 异常：%1").arg(QString::fromUtf8(e.ErrorMessage().Text()));  // 20261031 ZJH 把 HALCON 的异常文本交给调用方
        return false;      // 20261031 ZJH 返回假
    }
}

// 20261031 ZJH 按行把视图里的像素拷进紧凑排列的目标缓冲，三通道时顺带把平面转成交错。缓冲不够一个字节都不写，返回假
bool copyImage(const RawImageView& view, unsigned char* pBuf, int nCap, QString* pErr) {
    // 20261031 ZJH 目标缓冲为空
    if (!pBuf) {
        if (pErr) *pErr = QStringLiteral("目标缓冲为空");  // 20261031 ZJH 把原因交给调用方
        return false;  // 20261031 ZJH 返回假
    }
    const int nNeed = view.bytes();                  // 20261031 ZJH 目标缓冲至少要这么多字节
    // 20261031 ZJH 给的缓冲不够
    if (nCap < nNeed) {
        // 20260913 ZJH 不够就**一个字节都不写**。写一半会让上位机把半张图当整张显示，
        // 而它看起来是「相机坏了」，查到这里要很久
        if (pErr) *pErr = QStringLiteral("缓冲不足：需要 %1 字节，给了 %2").arg(nNeed).arg(nCap);
        return false;  // 20261031 ZJH 缓冲不够，返回假
    }
    // 20261031 ZJH 平面个数与通道数对不上：视图未初始化
    if (view.planes.size() != static_cast<size_t>(view.nChannels)) {
        if (pErr) *pErr = QStringLiteral("视图未初始化");  // 20261031 ZJH 写出原因
        return false;  // 20261031 ZJH 返回假
    }

    // 20261031 ZJH 单通道（灰度）：按行直接拷
    if (view.nChannels == 1) {
        // 20260913 ZJH 逐行拷：源行首之间隔 nPitch，目标紧凑排列。
        // 一次 memcpy 拷完整幅只在 nPitch == nWidth 时才对，而那是碰运气
        const RawImageView::Plane& p = view.planes[0];
        // 20261031 ZJH 逐行拷贝，行数等于图高
        for (int r = 0; r < view.nHeight; ++r) {
            // 20261031 ZJH 每行拷图宽个字节：目标按紧凑行距定位，源按 HALCON 行距定位
            std::memcpy(pBuf + static_cast<size_t>(r) * view.nStride,
                        p.pData + static_cast<size_t>(r) * p.nPitch,
                        static_cast<size_t>(view.nWidth));
        }
        return true;  // 20261031 ZJH 灰度图拷完，返回真
    }

    // 20260913 ZJH 平面 → 交错。HALCON 的通道次序是 R、G、B，所以交错出来是 RGB888。
    // 逐像素写而不是三次 memcpy：交错本来就没有连续可拷的段
    for (int r = 0; r < view.nHeight; ++r) {
        unsigned char* pDst = pBuf + static_cast<size_t>(r) * view.nStride;  // 20261031 ZJH 目标缓冲里本行的起点
        // 20261031 ZJH R 平面本行的起点（源按各自行距定位）
        const unsigned char* pR = view.planes[0].pData + static_cast<size_t>(r) * view.planes[0].nPitch;
        // 20261031 ZJH G 平面本行的起点
        const unsigned char* pG = view.planes[1].pData + static_cast<size_t>(r) * view.planes[1].nPitch;
        // 20261031 ZJH B 平面本行的起点
        const unsigned char* pB = view.planes[2].pData + static_cast<size_t>(r) * view.planes[2].nPitch;
        // 20261031 ZJH 逐像素循环，列数等于图宽
        for (int c = 0; c < view.nWidth; ++c) {
            pDst[c * 3 + 0] = pR[c];  // 20261031 ZJH 目标第 0 字节放 R
            pDst[c * 3 + 1] = pG[c];  // 20261031 ZJH 目标第 1 字节放 G
            pDst[c * 3 + 2] = pB[c];  // 20261031 ZJH 目标第 2 字节放 B
        }
    }
    return true;                      // 20261031 ZJH 三通道拷完，返回真
}

}   // namespace quartz::host
