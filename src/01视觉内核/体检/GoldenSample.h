#pragma once
// ============================================================================
// 20261012 ZJH Q6 精度体检第 1 步「对金样」与 A 面金标巡检共用（设计 §0、裁定 Q6-R5）：
// 金样指标（ROI 内灰度均值、梯度峰值、边缘梯度宽度、对比度、削顶 / 压黑占比）、比对（梯度峰值变化、灰度衰减按阈值判，其余只报）、
// 金样存取（目录下 golden.json + golden.png）。纯 HALCON + Qt Core，不碰界面。
// ============================================================================
#include "PrecisionCheck.h"   // 20261012 ZJH PrecisionThresholds

#include <HalconCpp.h>
#include <QDateTime>
#include <QJsonObject>
#include <QString>

namespace quartz::vision::precision {

// 20261012 ZJH 金样指标（与金样比的那几样）
struct GoldenMetrics {
    double dMeanGray = 0.0;       // 20261012 ZJH ROI 内灰度均值（DN）
    double dGradPeak = 0.0;       // 20261012 ZJH 梯度峰值：σ = 1 高斯梯度幅值的 99.9 分位（DN/px）
    double dEdgeWidthPx = 0.0;    // 20261012 ZJH 边缘梯度宽度（10–90%）≈ 0.8 × 对比度 / 梯度峰值（px）
    double dContrast = 0.0;       // 20261012 ZJH 对比度：99 分位 − 1 分位灰度（DN）
    double dClipHighPct = 0.0;    // 20261012 ZJH 削顶占比（%；8 位图 ≥ 250，其余位深不算、记 0）
    double dClipLowPct = 0.0;     // 20261012 ZJH 压黑占比（%；8 位图 ≤ 5）
    int nWidth = 0;               // 20261012 ZJH 图宽（与金样比要同尺寸）
    int nHeight = 0;              // 20261012 ZJH 图高
    QJsonObject toJson() const;   // 20261031 ZJH 指标写成 JSON，存进 golden.json
    static GoldenMetrics fromJson(const QJsonObject& o);  // 20261031 ZJH 从 JSON 读回指标，缺的键保持缺省
};

// 20261012 ZJH 量金样指标的区域（与图像轴平行的矩形，行列；全零 = 整幅）
struct GoldenRoi {
    double dRow1 = 0.0, dCol1 = 0.0, dRow2 = 0.0, dCol2 = 0.0;  // 20261031 ZJH 左上角与右下角的行列（像素）
    bool isEmpty() const { return !(dRow2 > dRow1 && dCol2 > dCol1); }  // 20261031 ZJH 右下没有严格大于左上就算空，空表示量整幅
};

// 20261012 ZJH 量指标（彩图先转亮度；ROI 与图幅求交，交不到返回假）
bool measureGolden(const HalconCpp::HImage& hoImage, const GoldenRoi& roi, GoldenMetrics* pOut, QString* pWhy);

// 20261012 ZJH 与金样比的结论
struct GoldenVerdict {
    bool bPass = false;              // 20261012 ZJH 梯度峰值变化与灰度衰减都在阈值内、图幅一致
    bool bComparable = true;         // 20261012 ZJH 评审 A-M4：图幅一样才能比（不一样 = 没测成，不是超差）
    bool bPeakOk = true;             // 20261012 ZJH 梯度峰值变化在阈值内
    bool bGrayOk = true;             // 20261012 ZJH 灰度衰减在阈值内
    double dPeakChangePct = 0.0;     // 20261012 ZJH 梯度峰值变化：(当前 − 金样) / 金样 × 100（负 = 变弱：散焦、脏污）
    double dGrayDropDn = 0.0;        // 20261012 ZJH 灰度衰减：金样 − 当前（正 = 变暗：光源衰减）
    double dEdgeWidthChangePct = 0.0;   // 20261012 ZJH 边缘梯度宽度变化（%，只报不判）
    QString strDetail;               // 20261012 ZJH 一句话（界面与报告）
};
GoldenVerdict compareGolden(const GoldenMetrics& cur, const GoldenMetrics& gold, const PrecisionThresholds& t);  // 20261031 ZJH 当前指标与金样逐项比，按阈值给结论

// 20261012 ZJH 一份金样（目录下 golden.json + golden.png）
struct GoldenRecord {
    GoldenMetrics metrics;     // 20261012 ZJH 指标
    GoldenRoi roi;             // 20261012 ZJH 量指标的区域
    QDateTime tsWhen;          // 20261012 ZJH 设为金样的时刻
    QString strOperator;       // 20261012 ZJH 谁设的
};
bool hasGolden(const QString& strDir);  // 20261031 ZJH 目录下有没有金样
bool saveGolden(const QString& strDir, const GoldenRecord& rec, const HalconCpp::HImage& hoImage, QString* pErr);  // 20261031 ZJH 把金样指标与原图写进目录，失败时写原因
bool loadGolden(const QString& strDir, GoldenRecord* pRec, QString* pErr);   // 20261012 ZJH 没有金样返回假（*pErr 说还没有）

}   // 20261012 ZJH namespace quartz::vision::precision
