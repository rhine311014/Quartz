#pragma once
// 20261027 ZJH A3（设计 docs/superpowers/specs/2026-10-27-quartz-a3-sample-library-design.md 裁定 A3-3）：DL 工具「送进模型的那张图」的裁剪数学。
// header-only、全部 inline，只依赖 HALCON（放在 abi：插件与适配层都许包含，同 BaseTransform.h）：DlPackage.cpp 的 wholeImage / cropRect1（推理）与界面侧样本库取图（07适配层/SampleCrop）共用这一份，
// 样本与推理逐像素同口径。会抛 HException（调用方在 try 里）；文字与错误码留给调用方
#include <HalconCpp.h>

#include <algorithm>
#include <cmath>

namespace quartz::tools::dl::cropmath {

// 20261027 ZJH 取整后的检测框（含两端，与 gen_rectangle1 同口径）
struct Rect1Px {
    Hlong nR1 = 0, nC1 = 0, nR2 = 0, nC2 = 0;   // 左上、右下（行、列）
    Hlong width() const { return nC2 - nC1 + 1; }    // 含两端
    Hlong height() const { return nR2 - nR1 + 1; }   // 含两端
};

// 20261027 ZJH 框是界面上画的，亚像素没有意义：先取整（两端颠倒照认）；整数框 + 单位基准 = 逐像素拷贝（不插值、不糊）
inline Rect1Px roundRect1(double dR1, double dC1, double dR2, double dC2) {
    Rect1Px r;  // 20261031 ZJH 取整后的框
    r.nR1 = std::llround(std::min(dR1, dR2));   // 上
    r.nR2 = std::llround(std::max(dR1, dR2));   // 下
    r.nC1 = std::llround(std::min(dC1, dC2));   // 左
    r.nC2 = std::llround(std::max(dC1, dC2));   // 右
    return r;                                   // 取整后的框
}

// 20261027 ZJH 按基准摆正裁：当前图 → 裁剪图 = 基准的逆（回到标准件坐标）再把框的左上角挪到原点（hom_mat2d 的 x 是行）。
// 一次 affine_trans_image_size，框伸出图外的部分在定义域外、值是 0；模型要整张图，定义域补满。
// htBase - 基准（标准件 → 当前图，像素口径，hom_mat2d 六元组）；pBack 非空时交回裁剪图 → 当前图的矩阵（结果区域回原图用）
inline HalconCpp::HObject cropRect1Image(const HalconCpp::HObject& hoSrc, const HalconCpp::HTuple& htBase, const Rect1Px& r, HalconCpp::HTuple* pBack) {
    using namespace HalconCpp;  // 20261031 ZJH 下面全是 HALCON 算子，省掉命名空间前缀
    HTuple hvInv, hvFwd;   // 基准的逆、当前图 → 裁剪图
    HomMat2dInvert(htBase, &hvInv);            // 20261031 ZJH 求基准的逆：当前图回到标准件坐标
    HomMat2dTranslate(hvInv, HTuple(-r.nR1), HTuple(-r.nC1), &hvFwd);  // 20261031 ZJH 再把框的左上角平移到原点
    if (pBack) HomMat2dInvert(hvFwd, pBack);   // 裁剪图 → 当前图
    HObject hoWarped, hoFull;                  // 20261031 ZJH 变换后的图、定义域补满后的图
    AffineTransImageSize(hoSrc, &hoWarped, hvFwd, "bilinear", HTuple(r.width()), HTuple(r.height()));  // 20261031 ZJH 按框的宽高出一张图，双线性插值
    FullDomain(hoWarped, &hoFull);             // 20261031 ZJH 定义域补满，框外部分值是 0
    return hoFull;   // 框那么大的一张图（定义域补满）
}

// 20261027 ZJH 整图送进模型：不裁不转，只把定义域补满（不拷像素——上游缩过定义域时模型照样要整张图）
inline HalconCpp::HObject wholeImageFull(const HalconCpp::HObject& hoSrc) {
    HalconCpp::HObject hoFull;  // 20261031 ZJH 定义域补满后的图
    HalconCpp::FullDomain(hoSrc, &hoFull);  // 20261031 ZJH 只改定义域，不拷像素
    return hoFull;   // 同一块像素、定义域补满
}

}   // namespace quartz::tools::dl::cropmath
