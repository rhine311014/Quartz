#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QVector>
namespace quartz::tools {
// 20260913 ZJH 三形状共用一个结构，三套字段各存各的（BlobParams.h 定稿版本，逐字照抄）：
// 共用一对中心的话，用户「切到圆调好 → 切回旋转矩形」时先前调好的矩形中心会被静默冲掉
struct ShapeRoi {
    QString strShape = QStringLiteral("rect1");            // rect1 / rect2 / circle
    double  dR1 = 60, dC1 = 60, dR2 = 140, dC2 = 140;      // rect1：左上、右下
    double  dRow2 = 100, dCol2 = 100;                      // rect2 的中心
    double  dPhi = 0, dLen1 = 40, dLen2 = 40;              // rect2：方向角（弧度）与两个半长
    double  dRowC = 100, dColC = 100, dRadius = 40;        // circle 的中心与半径
};
// 20260913 ZJH 成像质量闸门（A-46）。四个读数各对应一种成因，**不许合成一个「质量分」**：
// 削顶 = 曝光/增益过头，压黑 = 打光不足，清晰度 = 离焦，对比度 = 光路脏或件本身反差不够。
// 合成一个分数就分不清该调焦还是该调光，而现场拿到一个分数只会去改它够得着的那个旋钮。
class ImageQualityParams {
public:
    static const QVector<abi::ParamSpec>& specs();  // 20261031 ZJH 参数规格表（静态，进程内只建一次）
    bool fromSet(const abi::ParamSet& params, QString* pErr);  // 20261031 ZJH 校验并写进成员，被拒时成员一个不动
    void toJson(QJsonObject& o) const;              // 20261031 ZJH 把当前参数写进配方 JSON
    void fromJson(const QJsonObject& o);            // 20261031 ZJH 从配方 JSON 读回，走同一套校验
    QString  imageFrom() const { return m_strImageFrom; }      // 20261031 ZJH 输入图键（节点.字段）
    ShapeRoi roi() const { return m_roi; }                     // 20261031 ZJH 统计区域（参考图坐标，三种形状）
    int      highLevel() const { return m_nHighLevel; }        // 20261031 ZJH 削顶电平：灰度不低于它算削顶
    int      lowLevel() const { return m_nLowLevel; }          // 20261031 ZJH 压黑电平：灰度不高于它算压黑
    QString  sharpMetric() const { return m_strSharpMetric; }  // 20261031 ZJH 清晰度算法：梯度能量或灰度方差
    double   contrastPercent() const { return m_dContrastPercent; }  // 20261031 ZJH 对比度两端各去掉的百分位
    double   clipHighMax() const { return m_dClipHighMax; }          // 20261031 ZJH 削顶占比上限（判定，%）
    double   clipLowMax() const { return m_dClipLowMax; }            // 20261031 ZJH 压黑占比上限（判定，%）
    double   sharpnessMin() const { return m_dSharpnessMin; }        // 20261031 ZJH 清晰度下限（判定）
    double   contrastMin() const { return m_dContrastMin; }          // 20261031 ZJH 对比度下限（判定）
private:
    QString  m_strImageFrom = QStringLiteral("图像源.image");           // 20261031 ZJH 输入图键，缺省接图像源
    ShapeRoi m_roi;  // 20261031 ZJH 统计区域，缺省矩形
    // 20260913 ZJH 缺省 250 **不是 255**：很多相机的天花板低于 255（本项目手上的红外同轴光那批是 252），
    // 按 255 判会一路得到「零削顶」的假结论，闸门形同虚设。用例里有一条专门照这个
    int      m_nHighLevel = 250;
    int      m_nLowLevel = 5;  // 20261031 ZJH 压黑电平缺省 5
    QString  m_strSharpMetric = QStringLiteral("tenengrad");  // 20261031 ZJH 清晰度缺省用梯度能量
    double   m_dContrastPercent = 5.0;                        // 20261031 ZJH 对比度缺省两端各去掉 5%
    double   m_dClipHighMax = 1e9, m_dClipLowMax = 1e9;       // 20261031 ZJH 两个占比上限缺省不限
    double   m_dSharpnessMin = -1e9, m_dContrastMin = -1e9;   // 20261031 ZJH 两个下限缺省不限
};
}   // namespace quartz::tools
