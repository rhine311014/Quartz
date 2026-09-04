#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QVector>
namespace quartz::tools {
// 20260904 ZJH 三形状共用一个结构，但三组中心各存各的、不许共用一对 dRow/dCol。
// 20260904 ZJH 修复轮 1（控制端裁定）：本结构原来让 rect2 与 circle 共用一对 dRow/dCol，
// 理由是「反正每次只用当前形状那组」——但 toJson() 要把三个形状的框都持久化出去（用户切形状再切回来，
// 之前调好的框不能丢），而 dRow/dCol 只有一份，写 roiRect2 和 roiCircle 时都是从同一对字段读出来的，
// 后写的那次必然把先写的那次冲掉。字段不共享之后，fromSet() 才能做到「三组无条件全读」、toJson() 才能
// 三组各写各的，形状之间才真正互不干扰。rect1 用 dR1/dC1/dR2/dC2 表示左上右下，本来就没有这个共享问题
struct ShapeRoi {
    QString strShape = QStringLiteral("rect1");            // rect1 / rect2 / circle
    double  dR1 = 60, dC1 = 60, dR2 = 140, dC2 = 140;      // rect1：左上、右下
    double  dRow2 = 100, dCol2 = 100;                      // rect2 的中心
    double  dPhi = 0, dLen1 = 40, dLen2 = 40;              // rect2：方向角（弧度）与两个半长
    double  dRowC = 100, dColC = 100, dRadius = 40;        // circle 的中心与半径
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
