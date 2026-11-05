#pragma once
// 20260913 ZJH 从 HALCON 图取裸像素，交给 C ABI 那一侧。
//
// 【两处非做不可的换算，弄错了在小图上都看不出来】
//   ① **行间距**：HALCON 的行不保证紧密相连，行首之间隔的是 VerticalPitch 而不是宽度。
//      按宽度当步长走，小图常常凑巧对上，大图就整幅斜着花掉。
//   ② **平面转交错**：HALCON 的彩色图是三个**平面**（RGB 各一整幅），
//      而上位机（GDI+ / OpenCV / WinForms）要的是逐像素交错。直接把第一个平面拷出去
//      得到的是一整幅红色分量的灰度图——看着像图，其实全错。
//
// 取指针用 GetImagePointer1Rect 而不是 GetImagePointer1：只有 Rect 版显式给出
// VerticalPitch 与 BitsPerPixel，不必假设「行紧密相连、每像素一字节」。
// 界面线的 src/09界面/图像视图/ImagePyramid.cpp 对同一件事有更详细的说明，那边是权威出处。
#include <HalconCpp.h>
#include <QString>
#include <vector>

namespace quartz::host {

// 20261031 ZJH 裸像素视图：描述一幅 8 位图的宽、高、通道数，以及每个通道的像素指针与行距
struct RawImageView {
    // 20261031 ZJH 一个通道（平面）：持有保命的单通道图，外加像素首地址与行距
    struct Plane {
        // 20260913 ZJH hoChannel 必须跟着指针一起留在作用域里：AccessChannel 返回的是与母图
        // **共享像素**的单通道图，「指针的来源对象已经析构」在 HALCON 的引用计数下是纸面上的运气
        HalconCpp::HImage    hoChannel;
        const unsigned char* pData  = nullptr;  // 20261031 ZJH 该通道像素的首地址（只读，数据来自上面的 hoChannel）
        Hlong                nPitch = 0;   // 相邻两行行首之间的字节距
    };
    std::vector<Plane> planes;             // 20261031 ZJH 各通道平面：灰度图 1 个，彩色图依次是 R、G、B
    int nWidth    = 0;                     // 20261031 ZJH 图宽（像素）
    int nHeight   = 0;                     // 20261031 ZJH 图高（像素）
    int nChannels = 0;   // 20261031 ZJH 通道数，只会是 1 或 3
    int nStride   = 0;   // 目标缓冲的每行字节数 = nWidth × nChannels（紧凑排列，无填充）
    int bytes() const { return nStride * nHeight; }  // 20261031 ZJH 紧凑排列时的总字节数 = 每行字节数乘图高
};

// 20260913 ZJH 返回的视图只在它自己活着期间有效（planes 里存着保命的 HImage）。
// 只接 8 位、1 或 3 通道；其余（16 位、位图、4 通道）明确报错，不猜
bool describeImage(const HalconCpp::HImage& hoImage, RawImageView* pOut, QString* pErr);

// 20260913 ZJH 按行拷出：源有行间距填充，目标是紧凑排列；三通道时顺带做平面→交错
bool copyImage(const RawImageView& view, unsigned char* pBuf, int nCap, QString* pErr);

}   // namespace quartz::host
