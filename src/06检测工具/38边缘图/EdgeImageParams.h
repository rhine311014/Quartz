#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QVector>
namespace quartz::tools {

// 20260918 ZJH P3（用户 09-18 对照参考软件 XXVision 的 EdgeExtract）：把一张灰度图变成一张**边缘图**。
//
// 项目此前**没有任何节点产出边缘图**——找圆/找矩形/卡尺内部各自调 edges_sub_pix 拿亚像素轮廓，
// 但那是算子自己吃掉的中间结果，别人看不见也用不上。缺了这一环，几类常见做法就做不出来：
//   · 边缘图接**斑点**：数"有几处边缘聚成一团"，用来查表面划伤、异物。
//   · 边缘图接**形状匹配**：匹配的本来就是梯度，先看一眼边缘图就知道"这个件够不够边缘给它匹"。
//   · 边缘占比直接当**判据**：干净表面的边缘占比是个很小的常数，花了、锈了、印歪了都会把它顶上去。
//     这条最省事——不用画 ROI、不用训模型，一个数判完。
//
// 两种方式：
//   · sobel（幅值图）—— 一次卷积，最快。产出的是**灰度幅值**：边越陡越亮。光照稳定时首选。
//   · canny（细化边缘）—— 先高斯平滑、再非极大值抑制把边压成一像素宽、最后滞后阈值把断头接上。
//     慢几倍，但产出的边是干净的单像素线，接斑点/划痕时省掉一堆后处理。
//
// 边缘阈值只影响**读数与二值输出**，不影响 canny 自己的滞后阈值（那两个另有参数）：
// 前者是"多亮才算一个边缘像素"，后者是"canny 内部怎么连边"，混在一起会越调越乱。
class EdgeImageParams {
public:
    static const QVector<abi::ParamSpec>& specs();  // 20261031 ZJH 参数规格表（静态，全部实例共用一份）
    bool fromSet(const abi::ParamSet& params, QString* pErr);  // 20261031 ZJH 校验值集并写进成员，失败时带回原因
    void toJson(QJsonObject& o) const;              // 20261031 ZJH 全部参数写进 JSON（存盘用）
    void fromJson(const QJsonObject& o);            // 20261031 ZJH 从 JSON 读回参数（缺键用缺省）

    QString imageFrom() const { return m_strImageFrom; }  // 20261031 ZJH 输入图键（节点.字段）
    QString method() const { return m_strMethod; }        // 20261031 ZJH 提取方式：sobel / canny
    QString sobelFilter() const { return m_strSobelFilter; }  // 20261031 ZJH Sobel 合成方式：sum_abs / sum_sqrt
    int     filterSize() const { return m_nFilterSize; }      // 20261031 ZJH Sobel 窗口（3..13，运行时取奇数）
    double  smooth() const { return m_dSmooth; }              // 20261031 ZJH Canny 高斯平滑的 sigma
    double  lowThreshold() const { return m_dLowThreshold; }  // 20261031 ZJH Canny 滞后阈值下限
    double  highThreshold() const { return m_dHighThreshold; }  // 20261031 ZJH Canny 滞后阈值上限
    double  edgeThreshold() const { return m_dEdgeThreshold; }  // 20261031 ZJH 边缘阈值：幅值达到它才算边缘像素
    bool    binaryOut() const { return m_bBinaryOut; }          // 20261031 ZJH 输出二值边缘图（假为输出幅值图）
    double  ratioMin() const { return m_dRatioMin; }            // 20261031 ZJH 判定：边缘占比下限
    double  ratioMax() const { return m_dRatioMax; }            // 20261031 ZJH 判定：边缘占比上限

private:
    QString m_strImageFrom = QStringLiteral("图像源.image");       // 20261031 ZJH 输入图键，缺省接图像源的输出图
    QString m_strMethod = QStringLiteral("sobel");              // 20261031 ZJH 提取方式，缺省 Sobel
    QString m_strSobelFilter = QStringLiteral("sum_abs");       // 20261031 ZJH Sobel 合成方式，缺省绝对值之和
    int     m_nFilterSize = 3;  // 20261031 ZJH Sobel 窗口，缺省 3
    double  m_dSmooth = 1.0;    // 20261031 ZJH Canny 平滑度，缺省 1.0
    double  m_dLowThreshold = 20.0, m_dHighThreshold = 40.0;    // 20261031 ZJH Canny 低阈 20、高阈 40
    double  m_dEdgeThreshold = 30.0;  // 20261031 ZJH 边缘阈值，缺省 30
    bool    m_bBinaryOut = false;     // 20261031 ZJH 缺省输出幅值图
    double  m_dRatioMin = -1.0e9, m_dRatioMax = 1.0e9;          // 20261031 ZJH 边缘占比上下限，缺省 ±1e9 表示不限
};

}   // namespace quartz::tools
