#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QVector>
namespace quartz::tools {

// 20260913 ZJH M6a 几何校正（缺口存档 A-02）。产出一张**重新摆过的图**放进结果表，下游把 imageFrom
// 指到这里就用上了。与预处理的分工很清楚：预处理改的是**灰度**，本节点改的是**几何**。
//
// 三种模式，各自解决一类现场问题：
//   · align（摆正）—— 用上游基准的**逆**把零件搬回参考位姿。之后下游 ROI 直接画在参考坐标里、
//     **不需要再接基准**；读码与 OCR 尤其受益，它们对倾斜远比对平移敏感。
//     代价是整幅重采样一次，且图像边角会转出画面（输出图幅保持不变，见 RectifyTool.cpp 的说明）。
//   · polar（圆环展开）—— 把一段圆环拉成矩形：角度成为横轴、半径成为纵轴。轴承、瓶盖、晶圆边缘
//     这类圆形件，展开之后「沿圆周找缺陷/量壁厚」就退化成普通的沿直线量，卡尺/斑点/拟合直线全都能用。
//   · crop（裁剪缩放）—— 从大画幅里切出感兴趣的一块，可再缩放到指定尺寸。1.5 亿像素的相机上，
//     后面每一个算子都在整幅图上跑是纯浪费；切出来之后下游的耗时按面积比例下降。
//
// 计划里还列了 projective（透视校正）。v1 不做，理由是它需要四组点对应或一份标定结果：
// 前者要八个参数或四个上游节点（参数面板会难用到没人会填），后者属于标定线的份额（M5）。
// 等标定落地后由那条线提供 `ICalibView`，本节点再加一个「按标定校正」的模式才是对的分工。
//
// 三种模式的几何参数都可以**跟随基准**：中心/ROI 经 abi::BaseTransform 变换（与八个带 ROI 的算子
// 同一套像素口径），于是圆环中心会跟着零件走，裁剪框也会跟着走。
class RectifyParams {
public:
    static const QVector<abi::ParamSpec>& specs();
    bool fromSet(const abi::ParamSet& params, QString* pErr);
    void toJson(QJsonObject& o) const;
    void fromJson(const QJsonObject& o);

    QString imageFrom() const { return m_strImageFrom; }
    QString mode() const { return m_strMode; }
    QString interpolation() const { return m_strInterpolation; }
    // polar
    double  centerRow() const { return m_dCenterRow; }
    double  centerCol() const { return m_dCenterCol; }
    double  radiusStart() const { return m_dRadiusStart; }
    double  radiusEnd() const { return m_dRadiusEnd; }
    double  angleStartDeg() const { return m_dAngleStartDeg; }
    double  angleEndDeg() const { return m_dAngleEndDeg; }
    int     outWidth() const { return m_nOutWidth; }
    int     outHeight() const { return m_nOutHeight; }
    // crop
    double  cropR1() const { return m_dCropR1; }
    double  cropC1() const { return m_dCropC1; }
    double  cropR2() const { return m_dCropR2; }
    double  cropC2() const { return m_dCropC2; }
    // 20260913 ZJH 裁剪后是否再缩放到 outWidth×outHeight；0 = 不缩放，保持裁出来的原尺寸
    int     cropOutWidth() const { return m_nCropOutWidth; }
    int     cropOutHeight() const { return m_nCropOutHeight; }

private:
    QString m_strImageFrom = QStringLiteral("图像源.image");
    QString m_strMode = QStringLiteral("align");
    QString m_strInterpolation = QStringLiteral("bilinear");
    double  m_dCenterRow = 256.0, m_dCenterCol = 256.0;
    double  m_dRadiusStart = 40.0, m_dRadiusEnd = 100.0;
    double  m_dAngleStartDeg = 0.0, m_dAngleEndDeg = 360.0;
    int     m_nOutWidth = 720, m_nOutHeight = 120;
    double  m_dCropR1 = 0.0, m_dCropC1 = 0.0, m_dCropR2 = 200.0, m_dCropC2 = 200.0;
    int     m_nCropOutWidth = 0, m_nCropOutHeight = 0;
};

}   // namespace quartz::tools
