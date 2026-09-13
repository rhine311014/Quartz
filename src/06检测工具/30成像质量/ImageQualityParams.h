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
// 20260913 ZJH 成像质量闸门（A-25）。四个读数各对应一种成因，**不许合成一个「质量分」**：
// 削顶 = 曝光/增益过头，压黑 = 打光不足，清晰度 = 离焦，对比度 = 光路脏或件本身反差不够。
// 合成一个分数就分不清该调焦还是该调光，而现场拿到一个分数只会去改它够得着的那个旋钮。
class ImageQualityParams {
public:
    static const QVector<abi::ParamSpec>& specs();
    bool fromSet(const abi::ParamSet& params, QString* pErr);
    void toJson(QJsonObject& o) const;
    void fromJson(const QJsonObject& o);
    QString  imageFrom() const { return m_strImageFrom; }
    ShapeRoi roi() const { return m_roi; }
    int      highLevel() const { return m_nHighLevel; }
    int      lowLevel() const { return m_nLowLevel; }
    QString  sharpMetric() const { return m_strSharpMetric; }
    double   contrastPercent() const { return m_dContrastPercent; }
    double   clipHighMax() const { return m_dClipHighMax; }
    double   clipLowMax() const { return m_dClipLowMax; }
    double   sharpnessMin() const { return m_dSharpnessMin; }
    double   contrastMin() const { return m_dContrastMin; }
private:
    QString  m_strImageFrom = QStringLiteral("图像源.image");
    ShapeRoi m_roi;
    // 20260913 ZJH 缺省 250 **不是 255**：很多相机的天花板低于 255（本项目手上的红外同轴光那批是 252），
    // 按 255 判会一路得到「零削顶」的假结论，闸门形同虚设。用例里有一条专门照这个
    int      m_nHighLevel = 250;
    int      m_nLowLevel = 5;
    QString  m_strSharpMetric = QStringLiteral("tenengrad");
    double   m_dContrastPercent = 5.0;
    double   m_dClipHighMax = 1e9, m_dClipLowMax = 1e9;
    double   m_dSharpnessMin = -1e9, m_dContrastMin = -1e9;
};
}   // namespace quartz::tools
