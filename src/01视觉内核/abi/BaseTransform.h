#pragma once
#include <HalconCpp.h>

namespace quartz::abi {

// 20260909 ZJH T2 P1：基准系点变换助手。下游算子的 ROI 定义在参考图坐标，运行时经形状匹配发出的基准系 hoBase
// 变到当前图。HALCON 对同一个 hom_mat_2d 有两套坐标口径：
//   · affine_trans_point_2d：直接套矩阵，坐标原点在左上像素的**中心**；
//   · affine_trans_pixel：先把坐标从「原点在左上像素中心」挪到「原点在左上像素左上角」（各 +0.5），套完矩阵再挪回来。
// 变换图元的算子（affine_trans_contour_xld / _region / _image）走的是后一套，形状匹配的 hom_mat_2d 也是给后一套用的
// （HALCON 文档：该矩阵用于把模型轮廓变换到找到的位置）——ShapeMatchTool.cpp:683 的实例叠加正是
// m_contours.AffineTransContourXld(hoHom)，与下游收到的 base 同源。旧代码八处用的是前一套：纯平移时两者恒等
// （线性部分是单位阵，±0.5 来回抵消）所以一直没暴露，但基准系一带旋转就分家，180° 时 ROI 中心与叠加轮廓差整 1 px。
// 这里只提供像素口径这一套，八个下游算子统一走这里，不再各自去调 HHomMat2D——口径是全局约定，不该由每个算子自选。
// 判定依据见 src/tests/TestBaseTransform.cpp 的两条独立判据（轮廓落点、通用模型 hom_mat_2d 变换原点）
struct BasePoint {
    double dRow = 0.0;   // 变换后的当前图行坐标
    double dCol = 0.0;   // 变换后的当前图列坐标
};

// 20260909 ZJH 参考图点 (dRow, dCol) → 当前图坐标（像素口径）
// HALCON 偏差（HHomMat2D.h:229 确认）：double 重载是 void AffineTransPixel(Row, Col, *RowTrans, *ColTrans)，
// **两个出参指针、无返回值**——与同文件 AffineTransPoint2d(Px,Py,*Qy)「返回第一坐标、指针出第二坐标」的形态不同，
// 不要照着旧代码的写法套（那样会编译失败，或更糟：误把返回值当行坐标）
inline BasePoint transformBasePoint(const HalconCpp::HHomMat2D& hoBase, double dRow, double dCol) {
    BasePoint out;
    hoBase.AffineTransPixel(dRow, dCol, &out.dRow, &out.dCol);
    return out;
}

// 20260909 ZJH 基准系的旋转分量（弧度）：ROI 的方向角要加上它
// HALCON 偏差（HHomMat2D.h:182 确认）：HomMat2dToAffinePar 只有 5 个出参指针（Sy/Phi/Theta/Tx/Ty），
// 第一个输出 Sx 由返回值给出，不是 6 出参形式；本函数只要 Phi，Sx 拿到即弃，标 [[maybe_unused]] 避免 /W4 C4189。
// 旋转角对两套口径是同一个值（±0.5 的平移只动平移分量，不动线性部分），所以这里与旧的 rotationOf 行为完全一致，
// 抽上来只是为了让八个算子别再各抄一份
inline double rotationOfBase(const HalconCpp::HHomMat2D& hoBase) {
    double dSy = 1.0, dPhi = 0.0, dTheta = 0.0, dTx = 0.0, dTy = 0.0;
    [[maybe_unused]] const double dSx = hoBase.HomMat2dToAffinePar(&dSy, &dPhi, &dTheta, &dTx, &dTy);
    return dPhi;
}

}   // namespace quartz::abi
