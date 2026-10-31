#include "FastBmpRead.h"
#include <QByteArray>
#include <QFile>
#include <cstdlib>
#include <cstring>

namespace quartz::tools {
namespace {

// 20260919 ZJH gen_image1_extern 的 ClearProc。HALCON 文档（gen_image1_extern「ClearProc」一节）
// 规定：签名必须是 void(void*)，按 __cdecl 调用，删图时触发。实测 200 次建图回调 200 次。
// extern "C" 是为了拿到不被修饰的函数指针；这里只做一件事——把 fastReadGrayBmp 里 malloc 的像素缓冲还回去
extern "C" void quartzFreeBmpPixels(void* pPixels) {
    std::free(pPixels);  // 20261031 ZJH 还回 malloc 的像素缓冲
}

// 20260919 ZJH BMP 头里的小端整数。不用 memcpy 到 int 再转——那要假定本机也是小端；
// 逐字节拼是唯一与字节序无关的写法，代价可以忽略（一个文件只读四五个这种字段）
quint32 leU32(const uchar* p) {
    // 20261031 ZJH 四个字节由低到高拼成 32 位
    return static_cast<quint32>(p[0]) | (static_cast<quint32>(p[1]) << 8) |
           (static_cast<quint32>(p[2]) << 16) | (static_cast<quint32>(p[3]) << 24);
}
// 20261031 ZJH 小端 16 位整数，同样逐字节拼，与本机字节序无关
quint16 leU16(const uchar* p) {
    return static_cast<quint16>(static_cast<quint16>(p[0]) | (static_cast<quint16>(p[1]) << 8));  // 20261031 ZJH 低字节在前拼成 16 位
}

// 20260919 ZJH 这条快路径是否开着。环境变量只读一次：现场要关它是为了应急，
// 不必支持"跑着跑着改主意"，而每帧读一次环境变量反倒是笔无谓开销
bool fastPathEnabled() {
    static const bool s_bOn = (qgetenv("QUARTZ_FAST_BMP").trimmed() != QByteArray("0"));  // 20261031 ZJH 只有显式设成 0 才关，首次调用时读一次
    return s_bOn;  // 20261031 ZJH 开关状态
}

// 20260919 ZJH 判断 8 位 BMP 的调色板是不是"灰度阶梯"（第 i 项 = (i,i,i)）。
// 这一条**必须**查：8 位 BMP 完全可以是伪彩色（调色板任意），那时它根本不是灰度图，
// read_image 会给出三通道图；照灰度读出来的会是一张索引值当灰度的假图——跑得通、看着像、值全错。
// 调色板项是 BGRA 四字节（BITMAPINFOHEADER 之后紧跟）
bool paletteIsGrayRamp(const uchar* pPal, quint32 nEntries) {
    if (nEntries != 256) return false;   // 少于 256 项的（biClrUsed 裁剪过的）不冒险，交回 read_image
    for (quint32 i = 0; i < 256; ++i) {  // 20261031 ZJH 逐项核 256 项调色板
        const uchar b = pPal[i * 4 + 0], g = pPal[i * 4 + 1], r = pPal[i * 4 + 2];  // 20261031 ZJH 第 i 项的 B、G、R（第 4 字节保留不看）
        if (b != i || g != i || r != i) return false;  // 20261031 ZJH 不是 (i, i, i)：伪彩色，不是灰度阶梯
    }
    return true;  // 20261031 ZJH 是灰度阶梯
}

}   // namespace

// 20261031 ZJH 快速读 8 位灰度 BMP：任何一条校验不过就返回假，交回 read_image
bool fastReadGrayBmp(const QString& strPath, HalconCpp::HImage* pOut) {
    if (!pOut || !fastPathEnabled()) return false;    // 20261031 ZJH 没给输出，或快路径被环境变量关了

    QFile f(strPath);  // 20261031 ZJH 整个文件一次读进内存
    if (!f.open(QIODevice::ReadOnly)) return false;   // 打不开：交回 read_image，由它报统一的错误文本
    const QByteArray baFile = f.readAll();            // 20261031 ZJH 一次读完，后面只在内存里解析
    f.close();         // 20261031 ZJH 读完即关，不占文件句柄

    // ---- 以下每一条校验失败都 return false（回退），绝不"尽力而为地读" ----
    const qint64 nSize = baFile.size();
    // BITMAPFILEHEADER 14 + BITMAPINFOHEADER 40 = 54，再加 256 项调色板 1024
    if (nSize < 54 + 1024) return false;
    const uchar* p = reinterpret_cast<const uchar*>(baFile.constData());  // 20261031 ZJH 按字节访问文件内容
    if (p[0] != 'B' || p[1] != 'M') return false;             // 不是 BMP

    const quint32 nOffBits = leU32(p + 0x0A);                  // 像素数据起点
    const quint32 nInfoSize = leU32(p + 0x0E);                 // BITMAPINFOHEADER 大小
    // 只认 40 字节的经典 BITMAPINFOHEADER：V4/V5 头（108/124）带色彩管理字段，语义更复杂，交回 read_image
    if (nInfoSize != 40) return false;

    const qint32 nWidth = static_cast<qint32>(leU32(p + 0x12));       // 20261031 ZJH 图宽（偏移 0x12）
    const qint32 nHeightRaw = static_cast<qint32>(leU32(p + 0x16));   // 正 = 自底向上，负 = 自顶向下
    const quint16 nPlanes = leU16(p + 0x1A);  // 20261031 ZJH 色彩平面数，必须是 1
    const quint16 nBits = leU16(p + 0x1C);    // 20261031 ZJH 每像素位数
    const quint32 nCompression = leU32(p + 0x1E);                     // 20261031 ZJH 压缩方式
    const quint32 nClrUsed = leU32(p + 0x2E);  // 20261031 ZJH 调色板实际项数，0 表示按位数满额

    if (nPlanes != 1) return false;            // 20261031 ZJH 平面数不是 1：头部对不上，回退
    if (nBits != 8) return false;              // 只做 8 位灰度；24 位彩色交回 read_image（它给三通道图）
    if (nCompression != 0) return false;       // 0 = BI_RGB 不压缩；RLE8 等一律回退
    if (nWidth <= 0 || nHeightRaw == 0) return false;  // 20261031 ZJH 宽不是正数，或高为 0：回退
    // 上限只为挡住畸形头导致的天文数字尺寸（随后的乘法会溢出）；20 MP 的图远在界内
    if (nWidth > 200000 || nHeightRaw > 200000 || nHeightRaw < -200000) return false;

    const quint32 nRows = static_cast<quint32>(nHeightRaw > 0 ? nHeightRaw : -nHeightRaw);  // 20261031 ZJH 行数取高的绝对值
    // 20260919 ZJH BMP 每行按 4 字节对齐（宽 5472 正好整除，但别人的图未必）
    const quint64 nStride = (static_cast<quint64>(nWidth) + 3u) & ~static_cast<quint64>(3u);
    const quint64 nNeed = static_cast<quint64>(nOffBits) + nStride * nRows;                 // 20261031 ZJH 像素区结束处的偏移，用 64 位防溢出
    // 越界闸：文件被截断 / 头里的偏移胡说时，下面的 memcpy 会读到文件之外
    if (nNeed > static_cast<quint64>(nSize)) return false;
    // 调色板位置：文件头 14 + info 头 40；biClrUsed 为 0 时按 8 位的满额 256 项算
    const quint32 nPalEntries = (nClrUsed == 0) ? 256u : nClrUsed;
    const quint64 nPalEnd = 14ull + 40ull + static_cast<quint64>(nPalEntries) * 4ull;  // 20261031 ZJH 调色板结束处的偏移
    if (nPalEnd > static_cast<quint64>(nSize) || nPalEnd > nOffBits) return false;     // 20261031 ZJH 调色板超出文件，或与像素区重叠：回退
    if (!paletteIsGrayRamp(p + 54, nPalEntries)) return false;   // 伪彩色调色板：不是灰度图，回退

    // ---- 校验全过，开始搬像素 ----
    const size_t nPixBytes = static_cast<size_t>(nWidth) * static_cast<size_t>(nRows);
    // 20260919 ZJH 每帧新分配、不复用：这张图交出去之后，下游节点/显示线程/存图都可能还握着它，
    // 复用缓冲会让上一帧的图在别人手里被悄悄改写。分配 20 MB 约 0.5 ms，相对省下的 12 ms 可以忽略
    uchar* pPixels = static_cast<uchar*>(std::malloc(nPixBytes));
    if (!pPixels) return false;  // 20261031 ZJH 分配失败：回退

    const uchar* pSrc = p + nOffBits;  // 20261031 ZJH 文件里像素区的起点
    if (nHeightRaw > 0) {              // 20261031 ZJH 高为正：自底向上存
        // 自底向上（BMP 的常态）：逐行反着拷。行内仍是顺序拷，cache 友好；实测 20 MP 1.4 ms
        for (quint32 r = 0; r < nRows; ++r) {
            // 20261031 ZJH 目标第 r 行取文件里倒数第 r+1 行，只拷有效宽度
            std::memcpy(pPixels + static_cast<size_t>(r) * nWidth,
                        pSrc + static_cast<size_t>(nRows - 1 - r) * nStride,
                        static_cast<size_t>(nWidth));
        }
    } else if (nStride == static_cast<quint64>(nWidth)) {  // 20261031 ZJH 高为负，且每行没有填充
        // 自顶向下且没有行填充：一次拷完
        std::memcpy(pPixels, pSrc, nPixBytes);
    } else {  // 20261031 ZJH 高为负，且有行填充
        // 自顶向下但有行填充：逐行去掉填充
        for (quint32 r = 0; r < nRows; ++r) {
            // 20261031 ZJH 第 r 行按步长定位，只拷有效宽度
            std::memcpy(pPixels + static_cast<size_t>(r) * nWidth,
                        pSrc + static_cast<size_t>(r) * nStride,
                        static_cast<size_t>(nWidth));
        }
    }

    try {  // 20261031 ZJH 建图失败会抛 HALCON 异常
        // 零拷贝交给 HALCON，像素缓冲的释放权随之转移（ClearProc）
        pOut->GenImage1Extern("byte", static_cast<Hlong>(nWidth), static_cast<Hlong>(nRows),
                              static_cast<void*>(pPixels), reinterpret_cast<void*>(&quartzFreeBmpPixels));
    } catch (HalconCpp::HException&) {  // 20261031 ZJH 建图抛了异常
        // 建图失败时 HALCON 不会接管缓冲，这里自己还回去，然后回退
        std::free(pPixels);
        return false;  // 20261031 ZJH 回退到 read_image
    }
    return true;       // 20261031 ZJH 读好了，像素已归 HALCON 管
}

}
