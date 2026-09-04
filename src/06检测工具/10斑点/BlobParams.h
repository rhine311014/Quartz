#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QVector>
namespace quartz::tools {
// 20260904 ZJH 三形状共用一个结构：按 strShape 只取其中几个字段。分三个结构体要写三套解析与三条变换路径，
// 而形状之间只差两三个字段，不值得
struct ShapeRoi {
    QString strShape = QStringLiteral("rect1");
    double  dR1 = 60, dC1 = 60, dR2 = 140, dC2 = 140;
    double  dRow = 100, dCol = 100;
    double  dPhi = 0, dLen1 = 40, dLen2 = 40;
    double  dRadius = 40;
};
// 20260904 ZJH 斑点参数（T1 设计 §5.1）：阈值分割 + 连通域 + 面积筛选。
// 20260904 ZJH 裁定（任务下发方）：brief 原有 polarity（斑点极性）参数与「run() 不为它写分支」矛盾——
// 显式灰度区间 [grayMin, grayMax] 已经严格强于「极性 + 单阈值」，留一个不参与逻辑的参数只会让现场
// 误以为改极性会变结果。故完全删除 polarity：不进 specs()，不留成员，fromSet/toJson 都不读写它
class BlobParams {
public:
    static const QVector<abi::ParamSpec>& specs();
    bool fromSet(const abi::ParamSet& params, QString* pErr);
    void toJson(QJsonObject& o) const;
    void fromJson(const QJsonObject& o);
    QString  imageFrom() const { return m_strImageFrom; }
    ShapeRoi roi() const { return m_roi; }
    double   grayMin() const { return m_dGrayMin; }
    double   grayMax() const { return m_dGrayMax; }
    double   areaMin() const { return m_dAreaMin; }
    double   areaMax() const { return m_dAreaMax; }
    int      maxOverlay() const { return m_nMaxOverlay; }
    double   countMin() const { return m_dCountMin; }
    double   countMax() const { return m_dCountMax; }
    double   areaSumMin() const { return m_dAreaSumMin; }
    double   areaSumMax() const { return m_dAreaSumMax; }
private:
    QString  m_strImageFrom = QStringLiteral("图像源.image");
    ShapeRoi m_roi;
    double   m_dGrayMin = 0.0, m_dGrayMax = 128.0;
    double   m_dAreaMin = 20.0, m_dAreaMax = 1e9;
    int      m_nMaxOverlay = 50;
    double   m_dCountMin = -1e9, m_dCountMax = 1e9;
    double   m_dAreaSumMin = -1e9, m_dAreaSumMax = 1e9;
};
}
