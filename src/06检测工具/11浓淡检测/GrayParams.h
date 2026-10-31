#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QVector>
namespace quartz::tools {
// 20260905 ZJH 三形状共用一个结构：按 strShape 只取其中几个字段。
// 分三个结构体要写三套解析与三条变换路径，而形状之间只差两三个字段，不值得
// 20260905 ZJH 但三个形状各自持有自己的中心，**不许共用一对 dRow/dCol**：
// 共用的话 toJson() 只能把当前形状的中心同时写进 roiRect2 与 roiCircle 两处，
// 用户「切到圆调好 → 切回旋转矩形」时，之前调好的矩形中心已经被圆的中心冲掉了。
// 三套字段各存各的，fromSet 无条件读满三组、toJson 各写各的，切形状无损（任务 1 BlobParams.h 定稿版本，逐字照抄）
struct ShapeRoi {
    QString strShape = QStringLiteral("rect1");            // rect1 / rect2 / circle
    double  dR1 = 60, dC1 = 60, dR2 = 140, dC2 = 140;      // rect1：左上、右下
    double  dRow2 = 100, dCol2 = 100;                      // rect2 的中心
    double  dPhi = 0, dLen1 = 40, dLen2 = 40;              // rect2：方向角（弧度）与两个半长
    double  dRowC = 100, dColC = 100, dRadius = 40;        // circle 的中心与半径
};
// 20260905 ZJH 浓淡检测参数（T1 设计 §5.1）：ROI 内灰度统计——均值/标准差/最小/最大/极差全部输出，
// statistic 选中的那一个同时写进 value，判定只认 value 这一个键
class GrayParams {
public:
    static const QVector<abi::ParamSpec>& specs();  // 20261031 ZJH 参数规格表，全进程共用一份
    bool fromSet(const abi::ParamSet& params, QString* pErr);  // 20261031 ZJH 校验并钳位参数集，再写进成员，校验不过返回假
    void toJson(QJsonObject& o) const;              // 20261031 ZJH 全部参数写进配方 JSON（三组 ROI 各写各的）
    void fromJson(const QJsonObject& o);            // 20261031 ZJH 从配方 JSON 恢复，走同一条校验
    QString  imageFrom() const { return m_strImageFrom; }      // 20261031 ZJH 输入图键，形如「节点.image」
    ShapeRoi roi() const { return m_roi; }                     // 20261031 ZJH 统计区域（三种形状各存一份）
    QString  statistic() const { return m_strStatistic; }      // 20261031 ZJH 写进 value 的统计量：mean / deviation / min / max / range
    double   percent() const { return m_dPercent; }                   // 20261031 ZJH 取极值时排除的百分位，只影响 min / max / range
    bool     outputHistogram() const { return m_bOutputHistogram; }   // 20260913 ZJH M6c A-24
    double   valueMin() const { return m_dValueMin; }                 // 20261031 ZJH value 的下限
    double   valueMax() const { return m_dValueMax; }                 // 20261031 ZJH value 的上限
private:
    QString  m_strImageFrom = QStringLiteral("图像源.image");            // 20261031 ZJH 输入图键，缺省接图像源
    ShapeRoi m_roi;  // 20261031 ZJH 统计区域
    QString  m_strStatistic = QStringLiteral("mean");                 // 20261031 ZJH 缺省统计均值
    double   m_dPercent = 0.0;  // 20261031 ZJH 缺省 0，取真正的极值
    // 20260913 ZJH M6c A-24：直方图开关。缺省关——256 个数逐帧进结果表，产线跑起来没人看，
    // 白占带宽；调参时打开看分布。熵只有一个数，恒算，不设开关
    bool     m_bOutputHistogram = false;
    double   m_dValueMin = -1e9, m_dValueMax = 1e9;  // 20261031 ZJH 判定上下限，正负 1e9 表示不限
};
}
