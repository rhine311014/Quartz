#pragma once
// 20261005 ZJH 对位 P1-5a：BV 粗定位的两个图像小件（HALCON），给「BV 粗定位」节点与用例共用：
//   · toProcessImage —— BV 的 GetProcessImage（BaseSearchTool.cpp:167-206）：彩色转 8 位灰度，灰度公式 ⌊(R+2G+B)/4⌋（S-NUM-08）；
//   · applySoftGamma —— 20261006 ZJH P1-5b：BV 取图变换里的软件 Gamma（256 项查表，公式闭源，近似）；
//   · sharpnessOf    —— 清晰度复核用的清晰度量。BV 的 scImageSharpness 是闭源「相关法」（0~1000），这里自写一个单调量
//                       （框内 Sobel 幅值均值），只用于「搜索 / 训练」比值，阈值须按现场图重标（QZ-10、差异登记表 D-065）。
// 只被插件与用例包含；不进任何公共头，HalconCpp.h 不会经它传递给界面层
#include "BvRoughModel.h"
#include <HalconCpp.h>
#include <QCoreApplication>   // 20261005 ZJH 报错文字走 translate
#include <QString>
#include <algorithm>   // 20261006 ZJH std::clamp（Gamma 表项）
#include <cmath>       // 20261006 ZJH std::pow / std::round / std::abs（Gamma 表项）
#include <vector>

namespace quartz::tools::bv {

// 20261005 ZJH 彩色转灰（S-NUM-08、06 §1.5）。规则照 BV：
//   · 单通道图（BV 的 PixelSize()==1）原样返回，**不看通道参数**（BV 只在彩色图上转换）；
//   · 3 / 4 通道的 8 位图：通道 0 → ⌊(R+2G+B)/4⌋，1/2/3 → 取 R/G/B（4 通道取前三个当 R、G、B）；
//   · 其它（2 通道、5+ 通道、非 8 位的彩色图）→ 失败，调用方记该方式的「定位失败」码（−1 / −11 / −21）。
// 公式对 R、B 对称，所以 RGB / BGR 的通道次序不影响灰度（只影响 1/3 通道的单取）。输出整幅 domain
inline bool toProcessImage(const HalconCpp::HImage& hoIn, BvImageChannel channel, HalconCpp::HImage* pOut, QString* pErr) {
    try {  // 20261031 ZJH 读通道数、像素类型与像素指针都可能抛 HALCON 异常
        const Hlong nChannels = hoIn.CountChannels()[0].L();   // 20261005 ZJH 通道数
        // 20261005 ZJH 单通道：原样（含 16 位单通道——BV 只有 8 位图，16 位交给下游判类型）
        if (nChannels == 1) {
            *pOut = hoIn;                                       // 20261005 ZJH 不拷贝像素
            return true;                                        // 20261005 ZJH 成功
        }
        // 20261005 ZJH 只认 3 / 4 通道
        if (nChannels != 3 && nChannels != 4) {
            // 20261031 ZJH 报出实际通道数，返回假后调用方记该方式的定位失败码
            if (pErr) *pErr = QCoreApplication::translate("BvRoughImage", "彩色转灰只收 3 / 4 通道图，这张是 %1 通道").arg(nChannels);
            return false;                                       // 20261005 ZJH 失败
        }
        const QString strType = QString::fromUtf8(hoIn.GetImageType()[0].S().Text());   // 20261005 ZJH 像素类型
        // 20261005 ZJH 彩色图只收 8 位（BV 的 RGB24 / RGB32）
        if (strType != QLatin1String("byte")) {
            // 20261031 ZJH 报出实际像素类型：彩色图只认 8 位
            if (pErr) *pErr = QCoreApplication::translate("BvRoughImage", "彩色转灰只收 8 位彩色图，这张是 %1").arg(strType);
            return false;                                       // 20261005 ZJH 失败
        }
        // 20261005 ZJH 单取一个通道：R=1、G=2、B=3（HALCON 通道号 1 起）
        switch (channel) {
        case BvImageChannel::Red:   *pOut = hoIn.AccessChannel(1); return true;   // 20261005 ZJH R
        case BvImageChannel::Green: *pOut = hoIn.AccessChannel(2); return true;   // 20261005 ZJH G
        case BvImageChannel::Blue:  *pOut = hoIn.AccessChannel(3); return true;   // 20261005 ZJH B
        case BvImageChannel::Gray:  break;                                         // 20261005 ZJH 灰度公式：往下算
        }
        // 20261005 ZJH 取三个通道的像素指针（每个通道一块连续的 W×H 字节）
        HalconCpp::HString hsType;                              // 20261005 ZJH 类型出参（已知 byte）
        Hlong nW = 0, nH = 0;                                   // 20261005 ZJH 宽、高
        const HalconCpp::HImage hoR = hoIn.AccessChannel(1);    // 20261005 ZJH R 通道
        const HalconCpp::HImage hoG = hoIn.AccessChannel(2);    // 20261005 ZJH G 通道
        const HalconCpp::HImage hoB = hoIn.AccessChannel(3);    // 20261005 ZJH B 通道
        const unsigned char* pR = static_cast<const unsigned char*>(hoR.GetImagePointer1(&hsType, &nW, &nH));   // 20261005 ZJH R 像素
        const unsigned char* pG = static_cast<const unsigned char*>(hoG.GetImagePointer1(&hsType, &nW, &nH));   // 20261005 ZJH G 像素
        const unsigned char* pB = static_cast<const unsigned char*>(hoB.GetImagePointer1(&hsType, &nW, &nH));   // 20261005 ZJH B 像素
        const size_t nCount = static_cast<size_t>(nW) * static_cast<size_t>(nH);   // 20261005 ZJH 像素总数
        std::vector<unsigned char> vecGray(nCount);             // 20261005 ZJH 灰度缓冲
        // 20261005 ZJH 逐像素 ⌊(R+2G+B)/4⌋：和最大 1020，int 足够；非负整数除法即向下取整
        for (size_t i = 0; i < nCount; ++i) {
            vecGray[i] = static_cast<unsigned char>(grayOf(pR[i], pG[i], pB[i]));   // 20261005 ZJH 结果 ≤255，收窄安全
        }
        HalconCpp::HImage hoGray;                               // 20261005 ZJH 输出图
        hoGray.GenImage1("byte", nW, nH, vecGray.data());       // 20261005 ZJH GenImage1 拷贝缓冲（vecGray 出作用域无妨）
        *pOut = hoGray;                                         // 20261005 ZJH 交出
        return true;                                            // 20261005 ZJH 成功
    } catch (HalconCpp::HException& e) {                        // 20261031 ZJH 读图属性或生成灰度图抛了异常
        // 20261005 ZJH HALCON 异常不外抛：转成说明，调用方记「定位失败」码
        if (pErr) *pErr = QCoreApplication::translate("BvRoughImage", "彩色转灰失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text()));
        return false;                                           // 20261005 ZJH 失败
    }
}

// 20261006 ZJH P1-5b 软件 Gamma 是否等于「不变换」：γ = 1（容差 1e-9）或 γ ≤ 0（BV 参数 0 的含义未核实，09-Q15，Quartz 按不变换）
inline bool gammaIsIdentity(double dGamma) {
    return dGamma <= 0.0 || std::abs(dGamma - 1.0) < 1e-9;   // 20261006 ZJH 返回是否跳过查表
}

// 20261006 ZJH P1-5b 软件 Gamma（BV vpGammaCorrection：参数 0~10、查 256 项表，公式闭源，09 §J、09-Q15）。
// Quartz 取 out = round(255·(in/255)^γ)（OpenCV 常见口径：γ<1 提亮、γ>1 压暗），差异登记表 P1-5b 记为近似、待现场图对拍。
// 在彩色转灰之前对整幅图做，多通道逐通道同一张表。20261007 ZJH P2-4b 订正：BV 取图变换的顺序按源码是 Gamma（就地改源图）→ Bayer →
// 旋转 → 镜像 → 形态学（vsDisplayModule.cpp:162-264，S-RT-03 订正、R-117），Gamma 在最前；整条管线见 BvImageTransfer.h 的 applyImageTransfer。
// 规则：γ 不变换 → 原样返回（不拷像素）；非 8 位图 → 失败（256 项表只对 8 位有定义），调用方记该方式的「定位失败」码
inline bool applySoftGamma(const HalconCpp::HImage& hoIn, double dGamma, HalconCpp::HImage* pOut, QString* pErr) {
    // 20261006 ZJH 不变换：原样（最常见的情形，零开销）
    if (gammaIsIdentity(dGamma)) {
        *pOut = hoIn;   // 20261006 ZJH 引用计数共享
        return true;    // 20261006 ZJH 成功
    }
    try {               // 20261031 ZJH 读像素类型与查表都可能抛 HALCON 异常
        const QString strType = QString::fromUtf8(hoIn.GetImageType()[0].S().Text());   // 20261006 ZJH 像素类型（多通道各通道同型）
        // 20261006 ZJH 只收 8 位
        if (strType != QLatin1String("byte")) {
            // 20261031 ZJH 报出实际像素类型：256 项表只对 8 位有定义
            if (pErr) *pErr = QCoreApplication::translate("BvRoughImage", "软件 Gamma 只对 8 位图，这张是 %1").arg(strType);
            return false;   // 20261006 ZJH 失败
        }
        HalconCpp::HTuple htLut;   // 20261006 ZJH 256 项查找表
        // 20261006 ZJH 逐个灰度级算表项：in/255 的 γ 次方再乘 255，四舍五入并钳在 [0,255]（γ>0 时 pow 结果本就在 [0,1]，钳位只是防御）
        for (int i = 0; i < 256; ++i) {
            const double dOut = std::round(255.0 * std::pow(static_cast<double>(i) / 255.0, dGamma));   // 20261006 ZJH 表项
            htLut.Append(static_cast<Hlong>(std::clamp(dOut, 0.0, 255.0)));                            // 20261006 ZJH 收窄前已钳位
        }
        *pOut = hoIn.LutTrans(htLut);   // 20261006 ZJH 查表（多通道图逐通道套同一张表）
        return true;                    // 20261006 ZJH 成功
    } catch (HalconCpp::HException& e) {  // 20261031 ZJH 读像素类型或查表抛了异常
        // 20261006 ZJH HALCON 异常不外抛：转成说明
        if (pErr) *pErr = QCoreApplication::translate("BvRoughImage", "软件 Gamma 失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text()));
        return false;   // 20261006 ZJH 失败
    }
}

// 20261005 ZJH 清晰度量：像素化框（与图求交）内 Sobel 幅值（sum_abs、3×3）的均值。框与图不相交 / 算不出返回假。
// 单调性：同一内容越糊越小，正是「搜索 / 训练」比值复核要的那个方向
inline bool sharpnessOf(const HalconCpp::HImage& hoGray, const BvPixelRect& r, double* pOut) {
    try {  // 20261031 ZJH 生成区域、求交与求梯度都可能抛 HALCON 异常
        // 20261005 ZJH 空框：不算
        if (r.width() <= 0 || r.height() <= 0) return false;
        HalconCpp::HRegion hoRect;                                                       // 20261005 ZJH 框区域
        // 20261031 ZJH 按像素化框生成矩形：框的右、下边界不含，换成 HALCON 含边口径各减 1
        hoRect.GenRectangle1(static_cast<double>(r.nTop), static_cast<double>(r.nLeft),
                             static_cast<double>(r.nBottom - 1), static_cast<double>(r.nRight - 1));   // 20261005 ZJH 右下含边
        const HalconCpp::HRegion hoIn = hoRect.Intersection(hoGray.GetDomain());         // 20261005 ZJH 与图求交
        double dRow = 0.0, dCol = 0.0;                                                   // 20261005 ZJH 面积中心（不用）
        // 20261005 ZJH 框整个在图外：算不出
        if (hoIn.AreaCenter(&dRow, &dCol) <= 0) return false;
        const HalconCpp::HImage hoAmp = hoGray.SobelAmp("sum_abs", 3);                   // 20261005 ZJH 梯度幅值图
        double dDev = 0.0;                                                               // 20261005 ZJH 标准差（不用）
        const double dMean = hoIn.Intensity(hoAmp, &dDev);                               // 20261005 ZJH 框内均值
        *pOut = dMean;                                                                   // 20261005 ZJH 交出
        return true;                                                                     // 20261005 ZJH 成功
    } catch (HalconCpp::HException&) {  // 20261031 ZJH 任何 HALCON 异常都按算不出处理
        return false;                                                                    // 20261005 ZJH 算不出（BV：失败不过滤 / 训练记 1）
    }
}

}   // namespace quartz::tools::bv
