#pragma once
// ============================================================================
// 20261104 ZJH P5-6（用户 11-04「掩膜功能不好用，搜索 visionpro 的掩膜功能和操作进行修改」）：模板掩模的涂抹账目——照 VisionPro 的
// Image Mask Editor（Cognex 文档 vpro_980 Image Mask Editor / CogPMAlignPattern.TrainImageMask）：
//   一张图上每个像素只有一种颜色——关注（透明）/ 不关注（半透明红，= 掩模 maskFile：训练时去掉）/ 不关注但计分（半透明黄，= 负区域 clutterFile：
//   不进模板，但这里出现边就扣分）。画笔、矩形、椭圆、多边形按当前颜色涂上去；「全部设为当前颜色」= VisionPro 的 Erase All；
//   选区复制 / 剪切 / 粘贴 = VisionPro 的 Selection 工具（剪切 = 选区涂成关注）。
// 本类只管两层区域的换算（纯 HALCON 区域运算，不碰 Qt 部件 / 方案 / 文件）：涂一笔后两层互斥、都裁到图内（原来画笔贴边会超出图，
// 训练报「掩模超出参考图」）。存盘格式不变：两层照旧是 maskFile / clutterFile 两个 .hobj 区域
// ============================================================================
#include <HalconCpp.h>
#include <QString>

namespace quartz::ui {

// 20261104 ZJH 涂抹颜色（同 VisionPro 调色板三色）
enum class MaskColor {
    DontCare,   // 不关注：半透明红，掩模层（训练时去掉）
    Score,      // 不关注但计分：半透明黄，负区域层（不进模板，出现边就扣分）
    Care        // 关注：透明（两层都擦掉）
};

// 20261104 ZJH 两层：掩模（不关注）与负区域（不关注但计分）；未初始化或面积 0 = 这一层没有
struct MaskLayers {
    HalconCpp::HRegion hoMask;      // 不关注（掩模）
    HalconCpp::HRegion hoClutter;   // 不关注但计分（负区域）
};

// 20261104 ZJH 选区里取出来的一块（相对选区左上角，已平移到原点）
struct MaskClip {
    HalconCpp::HRegion hoMask;      // 块里的不关注
    HalconCpp::HRegion hoClutter;   // 块里的不关注但计分
    double dHeight = 0.0;           // 块高（像素）
    double dWidth = 0.0;            // 块宽（像素）
    bool bValid = false;            // 取到了没有（选区在图外 / 太小 = 假）
};

// 20261104 ZJH 区域面积（未初始化 / 运算失败按 0）
double maskRegionArea(const HalconCpp::HRegion& hoRegion) noexcept;
// 20261104 ZJH P5-6 评审 2：两份两层一模一样（每层对称差为空；没初始化 = 空）；算不出按不一样
bool sameMaskLayers(const MaskLayers& a, const MaskLayers& b) noexcept;

// 20261104 ZJH 涂一笔：hoShape 按 eColor 涂进两层，结果裁到 [0, nImgH) × [0, nImgW)。不关注 = 掩模 ∪ 形状、负区域 − 形状；
// 不关注但计分反过来；关注 = 两层都减去形状。失败（区域运算抛异常）交回假、*pErr 写原因、*pOut 不动
bool paintStroke(const MaskLayers& in, const HalconCpp::HRegion& hoShape, MaskColor eColor, int nImgW, int nImgH, MaskLayers* pOut, QString* pErr) noexcept;

// 20261104 ZJH 全部设为当前颜色（VisionPro 的 Erase All）：整张图涂成 eColor（关注 = 两层都清空）
bool paintAll(const MaskLayers& in, MaskColor eColor, int nImgW, int nImgH, MaskLayers* pOut, QString* pErr) noexcept;

// 20261104 ZJH 复制选区 [r1, r2] × [c1, c2]（含端点，裁到图内）：两层各取选区里的部分、平移到块的原点
bool copyMaskRect(const MaskLayers& in, double dR1, double dC1, double dR2, double dC2, int nImgW, int nImgH, MaskClip* pOut, QString* pErr) noexcept;

// 20261104 ZJH 粘贴：块的左上角放到 (dRow, dCol)，块覆盖的像素按块里的颜色重涂（块里没涂的 = 关注），结果裁到图内
bool pasteMaskClip(const MaskLayers& in, const MaskClip& clip, double dRow, double dCol, int nImgW, int nImgH, MaskLayers* pOut, QString* pErr) noexcept;

}  // namespace quartz::ui
