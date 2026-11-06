#pragma once
// 20261106 ZJH 现场简化 P2（AlignSim 单目标实测 11-05）：模板的定位点（找到 Mark 时报的那个点）缺省 = 模型框的中心，
// 框画偏多少、报的位置就偏多少——目标 / 对象两个框各偏各的，差值直接变成对位偏差（实测 0.7 mm）。
// 这里按框里的形状算中心：在训练图的模型框里（扣掉掩模）提边缘，取全部边缘外接框的中心——与框画得正不正无关。
// 用在两处：模板页「放到图形中心」、位置工位（对位 / 拾取）的 Mark 第一次训练前自动放
#include <HalconCpp.h>
#include <QVariantMap>

namespace quartz::ui {

// 20261106 ZJH roi：模型框（rect1 = r1/c1/r2/c2、rect2 = row/col/phi/len1/len2、circle = row/col/radius，与节点 ROI 参数同构）；
// hoMask：掩模（未初始化或空 = 没有）。框里提到边缘交回真并写中心（像素：行、列）；图 / 框不对、扣完掩模什么都不剩、框里没有边缘交回假
bool shapeCenterInRoi(const HalconCpp::HImage& hoImage, const QVariantMap& roi, const HalconCpp::HRegion& hoMask, double* pRow, double* pCol);

}   // namespace quartz::ui
