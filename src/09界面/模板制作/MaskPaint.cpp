// 20261104 ZJH P5-6 模板掩模的涂抹账目（见头文件）
#include "MaskPaint.h"

#include <QCoreApplication>
#include <algorithm>

namespace quartz::ui {

namespace {

// 20261104 ZJH 空区域（默认构造的 HRegion 是未初始化句柄，拿去做运算会抛：要显式 GenEmptyRegion）
HalconCpp::HRegion emptyRegion() {
    HalconCpp::HRegion ho;   // 20261104 ZJH 先建句柄
    ho.GenEmptyRegion();     // 20261104 ZJH 置成空区域
    return ho;               // 20261104 ZJH 交回
}

// 20261104 ZJH 规整一层：没初始化 = 空；盘上读回的可能是几块区域的数组，并成一块（后面的 Union2 / Difference 按单块算）
HalconCpp::HRegion normalized(const HalconCpp::HRegion& ho) {
    if (!ho.IsInitialized()) return emptyRegion();   // 20261104 ZJH 没有这一层
    return ho.Union1();                              // 20261104 ZJH 并成一块
}

// 20261104 ZJH 整张图那一块（含端点：行 0..H-1、列 0..W-1）
HalconCpp::HRegion imageRect(int nImgW, int nImgH) {
    HalconCpp::HRegion ho;                                           // 20261104 ZJH 图的范围
    ho.GenRectangle1(0.0, 0.0, static_cast<double>(nImgH - 1), static_cast<double>(nImgW - 1));
    return ho;                                                       // 20261104 ZJH 交回
}

// 20261104 ZJH 写失败原因（调用方可以不要）
bool fail(QString* pErr, const QString& strWhy) {
    if (pErr) *pErr = strWhy;   // 20261104 ZJH 交回原因
    return false;               // 20261104 ZJH 一律假
}

}  // namespace

// 20261104 ZJH 区域面积（见头文件）
double maskRegionArea(const HalconCpp::HRegion& hoRegion) noexcept {
    try {
        if (!hoRegion.IsInitialized()) return 0.0;   // 20261104 ZJH 没有
        HalconCpp::HTuple htRow, htCol;              // 20261104 ZJH 重心（不用）
        const HalconCpp::HTuple htArea = hoRegion.AreaCenter(&htRow, &htCol);   // 20261104 ZJH 区域数组时每块一个面积
        double dSum = 0.0;                           // 20261104 ZJH 各块面积之和
        for (Hlong i = 0; i < htArea.Length(); ++i) dSum += htArea[i].D();
        return dSum;                                 // 20261104 ZJH 交回
    } catch (HalconCpp::HException&) {              // 20261104 ZJH 读不出：按 0
        return 0.0;
    }
}

// 20261104 ZJH 两份两层一模一样（见头文件）
bool sameMaskLayers(const MaskLayers& a, const MaskLayers& b) noexcept {
    try {
        // 20261104 ZJH 每层：规整后对称差为空
        const auto same = [](const HalconCpp::HRegion& x, const HalconCpp::HRegion& y) { return maskRegionArea(normalized(x).SymmDifference(normalized(y))) <= 0.0; };
        return same(a.hoMask, b.hoMask) && same(a.hoClutter, b.hoClutter);
    } catch (HalconCpp::HException&) {   // 20261104 ZJH 算不出：按不一样（宁可丢手柄，不按旧的重涂）
        return false;
    }
}

// 20261104 ZJH 涂一笔（见头文件）
bool paintStroke(const MaskLayers& in, const HalconCpp::HRegion& hoShape, MaskColor eColor, int nImgW, int nImgH, MaskLayers* pOut, QString* pErr) noexcept {
    if (nImgW <= 0 || nImgH <= 0) return fail(pErr, QCoreApplication::translate("MaskPaint", "没有图：涂不了"));   // 20261104 ZJH 图幅未知
    try {
        if (!hoShape.IsInitialized()) return fail(pErr, QCoreApplication::translate("MaskPaint", "这一笔没有形状"));   // 20261104 ZJH 防御
        const HalconCpp::HRegion hoImg = imageRect(nImgW, nImgH);        // 20261104 ZJH 图的范围
        const HalconCpp::HRegion hoS = normalized(hoShape).Intersection(hoImg);   // 20261104 ZJH 这一笔先裁到图内（贴边的笔不出界）
        HalconCpp::HRegion hoMask = normalized(in.hoMask);               // 20261104 ZJH 原来的不关注
        HalconCpp::HRegion hoClutter = normalized(in.hoClutter);         // 20261104 ZJH 原来的不关注但计分
        switch (eColor) {                                                // 20261104 ZJH 按颜色涂（同一像素只属于一层）
        case MaskColor::DontCare:                                        // 20261104 ZJH 不关注：进掩模、出负区域
            hoMask = hoMask.Union2(hoS);
            hoClutter = hoClutter.Difference(hoS);
            break;
        case MaskColor::Score:                                           // 20261104 ZJH 不关注但计分：进负区域、出掩模
            hoClutter = hoClutter.Union2(hoS);
            hoMask = hoMask.Difference(hoS);
            break;
        case MaskColor::Care:                                            // 20261104 ZJH 关注：两层都擦掉
            hoMask = hoMask.Difference(hoS);
            hoClutter = hoClutter.Difference(hoS);
            break;
        }
        if (pOut) {                                                      // 20261104 ZJH 两层都再裁一次（原来盘上那份可能出界：涂一笔顺手收回图内）
            pOut->hoMask = hoMask.Intersection(hoImg);
            pOut->hoClutter = hoClutter.Intersection(hoImg);
        }
        return true;                                                     // 20261104 ZJH 涂成了
    } catch (HalconCpp::HException& e) {                                 // 20261104 ZJH 区域运算失败（授权到期之类）：原样不动
        return fail(pErr, QString::fromUtf8(e.ErrorMessage().Text()));
    }
}

// 20261104 ZJH 全部设为当前颜色（见头文件）
bool paintAll(const MaskLayers& in, MaskColor eColor, int nImgW, int nImgH, MaskLayers* pOut, QString* pErr) noexcept {
    if (nImgW <= 0 || nImgH <= 0) return fail(pErr, QCoreApplication::translate("MaskPaint", "没有图：涂不了"));   // 20261104 ZJH 图幅未知
    try {
        return paintStroke(in, imageRect(nImgW, nImgH), eColor, nImgW, nImgH, pOut, pErr);   // 20261104 ZJH 整张图当一笔
    } catch (HalconCpp::HException& e) {                                 // 20261104 ZJH 建不出整图矩形
        return fail(pErr, QString::fromUtf8(e.ErrorMessage().Text()));
    }
}

// 20261104 ZJH 复制选区（见头文件）
bool copyMaskRect(const MaskLayers& in, double dR1, double dC1, double dR2, double dC2, int nImgW, int nImgH, MaskClip* pOut, QString* pErr) noexcept {
    if (nImgW <= 0 || nImgH <= 0) return fail(pErr, QCoreApplication::translate("MaskPaint", "没有图：复制不了"));   // 20261104 ZJH 图幅未知
    // 20261104 ZJH 选区按左上 / 右下排好、裁到图内（含端点）
    const double dTop = std::clamp(std::min(dR1, dR2), 0.0, static_cast<double>(nImgH - 1));
    const double dBottom = std::clamp(std::max(dR1, dR2), 0.0, static_cast<double>(nImgH - 1));
    const double dLeft = std::clamp(std::min(dC1, dC2), 0.0, static_cast<double>(nImgW - 1));
    const double dRight = std::clamp(std::max(dC1, dC2), 0.0, static_cast<double>(nImgW - 1));
    if (dBottom - dTop < 1.0 || dRight - dLeft < 1.0) return fail(pErr, QCoreApplication::translate("MaskPaint", "选区太小：先在图上拖出一块"));   // 20261104 ZJH 太小
    try {
        HalconCpp::HRegion hoSel;                                        // 20261104 ZJH 选区
        hoSel.GenRectangle1(dTop, dLeft, dBottom, dRight);
        MaskClip clip;                                                   // 20261104 ZJH 取出来的一块
        // 20261104 ZJH 两层各取选区里的部分，平移到块的原点（粘贴时按落点再平移回去）
        clip.hoMask = normalized(in.hoMask).Intersection(hoSel).MoveRegion(static_cast<Hlong>(-std::lround(dTop)), static_cast<Hlong>(-std::lround(dLeft)));
        clip.hoClutter = normalized(in.hoClutter).Intersection(hoSel).MoveRegion(static_cast<Hlong>(-std::lround(dTop)), static_cast<Hlong>(-std::lround(dLeft)));
        clip.dHeight = std::lround(dBottom) - std::lround(dTop) + 1.0;   // 20261104 ZJH 块高（含端点）
        clip.dWidth = std::lround(dRight) - std::lround(dLeft) + 1.0;    // 20261104 ZJH 块宽
        clip.bValid = true;                                              // 20261104 ZJH 取到了
        if (pOut) *pOut = clip;                                          // 20261104 ZJH 交回
        return true;
    } catch (HalconCpp::HException& e) {                                 // 20261104 ZJH 区域运算失败
        return fail(pErr, QString::fromUtf8(e.ErrorMessage().Text()));
    }
}

// 20261104 ZJH 粘贴（见头文件）
bool pasteMaskClip(const MaskLayers& in, const MaskClip& clip, double dRow, double dCol, int nImgW, int nImgH, MaskLayers* pOut, QString* pErr) noexcept {
    if (!clip.bValid) return fail(pErr, QCoreApplication::translate("MaskPaint", "还没复制：先用「选区」框一块再点「复制」"));   // 20261104 ZJH 没有块
    if (nImgW <= 0 || nImgH <= 0) return fail(pErr, QCoreApplication::translate("MaskPaint", "没有图：粘贴不了"));   // 20261104 ZJH 图幅未知
    try {
        const Hlong nDr = static_cast<Hlong>(std::lround(dRow));         // 20261104 ZJH 落点（左上角，整像素）
        const Hlong nDc = static_cast<Hlong>(std::lround(dCol));
        HalconCpp::HRegion hoBlock;                                      // 20261104 ZJH 块盖住的那一片（先按关注擦干净）
        hoBlock.GenRectangle1(static_cast<double>(nDr), static_cast<double>(nDc), static_cast<double>(nDr) + clip.dHeight - 1.0, static_cast<double>(nDc) + clip.dWidth - 1.0);
        MaskLayers cleared;                                              // 20261104 ZJH 擦干净之后
        if (!paintStroke(in, hoBlock, MaskColor::Care, nImgW, nImgH, &cleared, pErr)) return false;   // 20261104 ZJH 原因已写
        MaskLayers withMask;                                             // 20261104 ZJH 涂上块里的不关注
        if (!paintStroke(cleared, normalized(clip.hoMask).MoveRegion(nDr, nDc), MaskColor::DontCare, nImgW, nImgH, &withMask, pErr)) return false;
        // 20261104 ZJH 再涂块里的不关注但计分（两份在块里本来互斥，先后无所谓）
        return paintStroke(withMask, normalized(clip.hoClutter).MoveRegion(nDr, nDc), MaskColor::Score, nImgW, nImgH, pOut, pErr);
    } catch (HalconCpp::HException& e) {                                 // 20261104 ZJH 区域运算失败
        return fail(pErr, QString::fromUtf8(e.ErrorMessage().Text()));
    }
}

}  // namespace quartz::ui
