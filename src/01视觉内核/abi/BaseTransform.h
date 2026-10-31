#pragma once
#include <HalconCpp.h>
#include <QVariantList>   // 20260928 ZJH ⑤a P5：位姿六元组
#include <cmath>
#include <limits>   // 20260928 ZJH ⑤a P5：nanHomTuple   // 20260912 ZJH A1-T4：长度缩放助手用 std::hypot / std::sqrt / std::fabs

namespace quartz::abi {

// 20260909 ZJH T2 P1：基准系点变换助手。下游算子的 ROI 定义在参考图坐标，运行时经形状匹配发出的基准系 hoBase
// 变到当前图。HALCON 对同一个 hom_mat_2d 有两套坐标口径：
//   · affine_trans_point_2d：直接套矩阵，坐标原点在左上像素的**中心**；
//   · affine_trans_pixel：先把坐标从「原点在左上像素中心」挪到「原点在左上像素左上角」（各 +0.5），套完矩阵再挪回来。
// 变换图元的算子（affine_trans_contour_xld / _region / _image）走的是后一套，形状匹配的 hom_mat_2d 也是给后一套用的
// （HALCON 文档：该矩阵用于把模型轮廓变换到找到的位置）——形状匹配算子把模型轮廓叠到实例位置的那处
// AffineTransContourXld，用的正是同一个 hom_mat_2d，与下游收到的 base 同源。旧代码八处用的是前一套：纯平移时两者恒等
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
    BasePoint out;  // 20261031 ZJH 变换后的点
    hoBase.AffineTransPixel(dRow, dCol, &out.dRow, &out.dCol);  // 20261031 ZJH 按像素口径套矩阵，两个出参分别接行、列
    return out;     // 20261031 ZJH 返回当前图上的坐标
}

// 20261029 ZJH 全仓审核 P3a：匹配位姿 → 模型原点（参考点）在当前图上的**实际像素位置**。
// HALCON 匹配（形状 / 灰度 / 透视形变 / 粗定位）报的 (row, col) 是「位姿矩阵把模型原点 (0,0) 按 point_2d 搬过去」的口径——
// 它是给建矩阵用的（base 直接拿它建、不 +0.5 才对，P2d1 已核），不是那个像素此刻在图上的位置；后者要按像素口径过同一个矩阵，
// 两者差 (A − I)·(0.5, 0.5)（A = 矩阵线性部分：转角 + 尺度）：10° 内每轴不到 0.09 px，90° 约 1 px，180° 约 1.41 px
// （判据 src/tests/TestMatchPointPixel.cpp，超采样渲染给口径无关的真值）。匹配节点发布的 row/col（点）一律经它换算，base 仍用原值建。
// hoPose：模型相对坐标（原点 = 模型参考点）→ 当前图 的位姿矩阵（形状匹配的 hom_mat_2d，或下面重载按位姿拼出来的）
inline BasePoint poseOriginPixel(const HalconCpp::HHomMat2D& hoPose) {
    return transformBasePoint(hoPose, 0.0, 0.0);   // 20261029 ZJH 模型原点那个像素按像素口径的落点
}
// 20261029 ZJH 同上，位姿给成 (row, col, φ 弧度[, 等比尺度])：拼 vector_angle_to_rigid(0, 0, 0, row, col, φ)，带尺度时再绕 (row, col) 缩放
// （灰度匹配、粗定位用；与 find_scaled_shape_model 的位姿定义同序：先转后缩、缩放中心在报的位置）
inline BasePoint poseOriginPixel(double dRow, double dCol, double dPhiRad, double dScale = 1.0) {
    HalconCpp::HHomMat2D hoPose;                                                         // 20261029 ZJH 位姿矩阵
    hoPose.VectorAngleToRigid(0.0, 0.0, 0.0, dRow, dCol, dPhiRad);                       // 20261029 ZJH 模型原点 → 报的位置、转 φ
    if (dScale != 1.0) hoPose = hoPose.HomMat2dScale(dScale, dScale, dRow, dCol);        // 20261029 ZJH 带尺度：绕报的位置等比缩放
    return poseOriginPixel(hoPose);                                                      // 20261029 ZJH 换算成实际像素位置
}

// 20260909 ZJH 基准系的旋转分量（弧度）：ROI 的方向角要加上它
// HALCON 偏差（HHomMat2D.h:182 确认）：HomMat2dToAffinePar 只有 5 个出参指针（Sy/Phi/Theta/Tx/Ty），
// 第一个输出 Sx 由返回值给出，不是 6 出参形式；本函数只要 Phi，Sx 拿到即弃，标 [[maybe_unused]] 避免 /W4 C4189。
// 旋转角对两套口径是同一个值（±0.5 的平移只动平移分量，不动线性部分），所以这里与旧的 rotationOf 行为完全一致，
// 抽上来只是为了让八个算子别再各抄一份
inline double rotationOfBase(const HalconCpp::HHomMat2D& hoBase) {
    double dSy = 1.0, dPhi = 0.0, dTheta = 0.0, dTx = 0.0, dTy = 0.0;  // 20261031 ZJH 仿射分解的各出参，先给缺省值
    [[maybe_unused]] const double dSx = hoBase.HomMat2dToAffinePar(&dSy, &dPhi, &dTheta, &dTx, &dTy);  // 20261031 ZJH 只要旋转角，第一个返回值丢掉
    return dPhi;  // 20261031 ZJH 返回基准系的旋转角（弧度）
}

// 20260912 ZJH A1-T4 基准系的**长度**缩放。此前下游算子只把 ROI 中心过了基准系、方向角加了基准系旋转，
// 半长/半径原样不动——基准系一旦带尺度（形状匹配 scaleMode=iso/aniso 时 hom_mat_2d 里就有），
// 现场表现是「零件大了一圈，框还是原来那么大」：量测框罩不住变大的特征、斑点 ROI 切掉零件边缘。
// 中心之所以一直是对的，是因为 transformBasePoint 套的是整个矩阵（含尺度）；漏掉的只有尺寸这一半。
//
// 取值方式：**用变换后的方向向量长度**，不去拆 HomMat2dToAffinePar 的 Sx/Sy。理由是后者给的是矩阵
// 分解出来的主轴尺度，与「ROI 自己那两个方向」不是一回事——ROI 带方向角 phi 时，长轴未必对齐主轴，
// 带 Theta（斜切）时更对不上。而 |M·u| 就是「参考系里长度为 1 的 u 方向，变换后有多长」，正是要的东西。
// 像素口径的映射是 p' = M(p + 0.5) − 0.5，两点相减时常量项精确抵消、差值恰好是 M·u，
// 所以直接用 transformBasePoint 的差分取模即可，精确，不必另外取矩阵元素
struct BaseLengthScale {
    double dAlongLen1 = 1.0;   // 沿 ROI 长轴（phi 方向）的长度缩放倍数
    double dAlongLen2 = 1.0;   // 沿 ROI 短轴（垂直于 phi）的长度缩放倍数
};

// 20260912 ZJH dPhi 是 ROI 在**参考图坐标**里的方向角（roi.dPhi 本身），不是已经加过基准系旋转的那个。
// 两个单位方向与各算子 rectOverlay 的几何同一套：len1 沿 phi 即 (Δrow, Δcol) = (−sinφ, cosφ)，
// len2 垂直即 (cosφ, sinφ)。轴对齐矩形（rect1）按 phi=0 调用即可
inline BaseLengthScale lengthScaleOfBase(const HalconCpp::HHomMat2D& hoBase, double dPhi) {
    const double dCos = std::cos(dPhi), dSin = std::sin(dPhi);  // 20261031 ZJH ROI 方向角的余弦、正弦
    const BasePoint ptO = transformBasePoint(hoBase, 0.0, 0.0);  // 20261031 ZJH 原点的像，作差分的起点
    const BasePoint ptU1 = transformBasePoint(hoBase, -dSin, dCos);  // 20261031 ZJH 长轴方向单位向量的像
    const BasePoint ptU2 = transformBasePoint(hoBase, dCos, dSin);   // 20261031 ZJH 短轴方向单位向量的像
    BaseLengthScale out;  // 20261031 ZJH 两个方向的缩放倍数
    out.dAlongLen1 = std::hypot(ptU1.dRow - ptO.dRow, ptU1.dCol - ptO.dCol);  // 20261031 ZJH 长轴方向：差分向量的模
    out.dAlongLen2 = std::hypot(ptU2.dRow - ptO.dRow, ptU2.dCol - ptO.dCol);  // 20261031 ZJH 短轴方向：差分向量的模
    return out;           // 20261031 ZJH 返回两个方向的缩放倍数
}

// 20260912 ZJH 圆形 ROI 的半径缩放。各向同性时它精确等于那个尺度；各向异性时圆的像是**椭圆**，
// 「半径」根本没有唯一的像，这里取 sqrt(|det M|)（面积守恒的那个等效半径）——比随便挑 Sx 或 Sy
// 更不偏袒某个方向，也不会在 sx≠sy 时把 ROI 拉到某一侧去。各向异性缩放下圆 ROI 本就是近似，
// 要精确得把 ParamSpec 的 ROI 形状扩到 ellipse（总体计划 M1-T6），不在本切片范围
inline double radiusScaleOfBase(const HalconCpp::HHomMat2D& hoBase) {
    const BasePoint ptO = transformBasePoint(hoBase, 0.0, 0.0);  // 20261031 ZJH 原点的像
    const BasePoint ptE1 = transformBasePoint(hoBase, 1.0, 0.0);  // 20261031 ZJH 行方向单位向量的像
    const BasePoint ptE2 = transformBasePoint(hoBase, 0.0, 1.0);  // 20261031 ZJH 列方向单位向量的像
    const double dA = ptE1.dRow - ptO.dRow, dB = ptE1.dCol - ptO.dCol;  // 20261031 ZJH 第一列：行方向单位向量变换后的分量
    const double dC = ptE2.dRow - ptO.dRow, dD = ptE2.dCol - ptO.dCol;  // 20261031 ZJH 第二列：列方向单位向量变换后的分量
    return std::sqrt(std::fabs(dA * dD - dB * dC));                     // 20261031 ZJH 等效半径倍数 = 行列式绝对值开方（面积守恒）
}

// 20260928 ZJH ⑤a P5：位姿（HHomMat2D）与六元组互转——三个匹配算子的 bases（逐实例位姿列表，instance 轴）用它存进结果表。
// 表示：ConvertToTuple() 的 6 个数（HALCON 行主序，行坐标在前），与 CalibTable 从元组构造 HHomMat2D 的先例同口径。
// **表示未定**：将来逐实例展开（5b）定下「按实例隔离结果表」时可以改——本期 bases 没有消费方。header-only，不动 ABI
inline QVariantList homToTuple(const HalconCpp::HHomMat2D& hoMat) {
    const HalconCpp::HTuple htMat = hoMat.ConvertToTuple();  // 20261031 ZJH 取矩阵的 6 个数（行主序）
    QVariantList lst;  // 20261031 ZJH 输出列表
    for (Hlong i = 0; i < htMat.Length(); ++i) lst << htMat[i].D();  // 20261031 ZJH 逐个转成浮点压入
    return lst;        // 20261031 ZJH 返回六元组
}
// 20261031 ZJH 六元组还原成位姿矩阵，与上面互逆
inline HalconCpp::HHomMat2D homFromTuple(const QVariantList& lst) {
    HalconCpp::HTuple htMat;  // 20261031 ZJH 拼回的 HALCON 元组
    for (const QVariant& v : lst) htMat.Append(v.toDouble());  // 20261031 ZJH 逐个追加
    return HalconCpp::HHomMat2D(htMat);                        // 20261031 ZJH 用元组构造矩阵
}
// 坏位姿（透视档原点投影 w≈0、逼近抛异常）占位：六个 NaN，与 rows[i]=NaN 同位
inline QVariantList nanHomTuple() {
    const double dNaN = std::numeric_limits<double>::quiet_NaN();  // 20261031 ZJH 非数占位值
    return {dNaN, dNaN, dNaN, dNaN, dNaN, dNaN};                   // 20261031 ZJH 六个都是 NaN
}

}   // namespace quartz::abi
