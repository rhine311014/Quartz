// 20261106 ZJH 现场简化 P2：定位点放到图形中心（见头文件）
#include "TemplateOrigin.h"
#include "RegionClip.h"   // 20261106 ZJH 本线程区域裁剪范围撑到图幅（图多半在别的线程建，见 HalconEngine.h）

#include <algorithm>
#include <cmath>

namespace quartz::ui {

namespace {
constexpr double s_dCannyAlpha = 1.0;      // 20261106 ZJH 边缘平滑（canny 的 alpha）
constexpr double s_dEdgeLow = 20.0;        // 20261106 ZJH 滞后阈值低（8 位灰度）
constexpr double s_dEdgeHigh = 40.0;       // 20261106 ZJH 滞后阈值高
constexpr double s_dMinContourLen = 15.0;  // 20261106 ZJH 短于它的边缘当噪点（像素）
}   // namespace

// 20261106 ZJH 框里的形状中心（见头文件）
bool shapeCenterInRoi(const HalconCpp::HImage& hoImage, const QVariantMap& roi, const HalconCpp::HRegion& hoMask, double* pRow, double* pCol) {
    if (!pRow || !pCol || !hoImage.IsInitialized()) return false;   // 20261106 ZJH 没地方写 / 没有图
    try {   // 20261106 ZJH HALCON 算子出错按算不出
        ensureRegionClipFits(hoImage);   // 20261106 ZJH 生成框之前：本线程裁剪范围撑到图幅（不然框会被裁成 128×128）
        const auto v = [&roi](const char* pszKey) { return roi.value(QString::fromLatin1(pszKey)).toDouble(); };   // 20261106 ZJH 取框的一个数
        HalconCpp::HRegion hoRoi;   // 20261106 ZJH 模型框区域
        if (roi.contains(QStringLiteral("r1"))) {   // 20261106 ZJH 轴对齐矩形（角点可能反着）
            hoRoi.GenRectangle1(std::min(v("r1"), v("r2")), std::min(v("c1"), v("c2")), std::max(v("r1"), v("r2")), std::max(v("c1"), v("c2")));
        } else if (roi.contains(QStringLiteral("len1"))) {   // 20261106 ZJH 旋转矩形
            hoRoi.GenRectangle2(v("row"), v("col"), v("phi"), v("len1"), v("len2"));
        } else if (roi.contains(QStringLiteral("radius"))) {   // 20261106 ZJH 圆
            hoRoi.GenCircle(v("row"), v("col"), v("radius"));
        } else {
            return false;   // 20261106 ZJH 认不出的框
        }
        if (hoMask.IsInitialized() && hoMask.CountObj() > 0) hoRoi = hoRoi.Difference(hoMask.Union1());   // 20261106 ZJH 扣掉掩模（不关注的不算形状）
        double dAr = 0.0, dAc = 0.0;   // 20261106 ZJH 面积重心（不用）
        if (hoRoi.AreaCenter(&dAr, &dAc) <= 0) return false;   // 20261106 ZJH 扣完什么都不剩
        HalconCpp::HImage hoGray = hoImage;   // 20261106 ZJH 彩色图先转灰度（同形状匹配训练端）
        if (hoGray.CountChannels()[0].L() > 1) hoGray = hoGray.Rgb1ToGray();
        // 20261106 ZJH 框里提亚像素边缘，去掉短的噪点
        // 20261106 ZJH 阈值显式包成 HTuple：(double, double) 会落到 Low / High 为 Hlong 的重载上（C4244）
        HalconCpp::HXLDCont hoEdges =
            hoGray.ReduceDomain(hoRoi).EdgesSubPix(HalconCpp::HTuple("canny"), HalconCpp::HTuple(s_dCannyAlpha), HalconCpp::HTuple(s_dEdgeLow),
                                                   HalconCpp::HTuple(s_dEdgeHigh));
        if (hoEdges.CountObj() < 1) return false;   // 20261106 ZJH 框里没有边缘
        // 20261106 ZJH 参数显式包成 HTuple：浮点字面量会落到 Hlong 重载上（C4244 截断）
        hoEdges = hoEdges.SelectContoursXld("contour_length", HalconCpp::HTuple(s_dMinContourLen), HalconCpp::HTuple(1.0e12), HalconCpp::HTuple(-0.5),
                                            HalconCpp::HTuple(0.5));
        if (hoEdges.CountObj() < 1) return false;   // 20261106 ZJH 只有噪点
        HalconCpp::HTuple htR1, htC1, htR2, htC2;   // 20261106 ZJH 每条边缘的外接框
        hoEdges.SmallestRectangle1Xld(&htR1, &htC1, &htR2, &htC2);
        // 20261106 ZJH 全部边缘合起来的外接框中心
        *pRow = 0.5 * (htR1.TupleMin()[0].D() + htR2.TupleMax()[0].D());
        *pCol = 0.5 * (htC1.TupleMin()[0].D() + htC2.TupleMax()[0].D());
        return std::isfinite(*pRow) && std::isfinite(*pCol);   // 20261106 ZJH 交回算没算出
    } catch (HalconCpp::HException&) {
        return false;   // 20261106 ZJH 算子报错：按算不出
    }
}

}   // namespace quartz::ui
