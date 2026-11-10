#pragma once
// ============================================================================
// 20261109 ZJH CPK 统计 P3（设计 docs/superpowers/specs/2026-11-09-quartz-cpk-design.md §5「独立统计页」「P3 定」）：统计页右下的直方图。
//   · 分箱（纯函数 cpkHistogramOf）：箱数按 Sturges 取 k = ⌈log₂ n⌉ + 1（n = 1 时 1 箱）——样本量从几十到 20 万都给出十来到二十个箱，
//     不像 √n 在 20 万件时给 447 个细箱、每箱只有几件看不出形状；箱从最小值起等宽铺到最大值（最大值落进最后一箱），全同值时一箱；
//   · 拟合正态曲线：均值 = 这段的均值、σ = 整体 σ（样本标准差，n−1——同 Pp / Ppk 的口径），按「期望件数」画：
//     高度 = n · 箱宽 · φ((x − μ)/σ)/σ（与柱子同一个纵轴）；n < 2 或 σ = 0 不画；
//   · 竖线：USL / LSL（规格，虚线、NG 字色；不限的一侧不画）、均值 X̄（实线、强调色）。横轴范围是数据与规格线的并集再留 5%，规格线总在图里。
// QPainter 自绘（同 SpcChart 的口径：不引图表库），颜色全取主题令牌；用例 TestCpk.cpp（纯函数）与界面场景 cpkp3（图上画的是不是这一份）
// ============================================================================
#include "CpkConfig.h"   // 20261109 ZJH 规格（vision::CpkSpec）

#include <QVector>
#include <QWidget>

namespace quartz::ui {

// 20261109 ZJH 一份直方图的数（画什么由它定；界面场景读回来对纯函数）
struct CpkHistogram {
    int n = 0;                 // 20261109 ZJH 参与的值个数（有限值；NaN / 无穷不算）
    int nBins = 0;             // 20261109 ZJH 箱数（Sturges；n = 0 时 0）
    double dLo = 0.0;          // 20261109 ZJH 第一箱的左沿（= 最小值；全同值时 = 值 − 箱宽 / 2）
    double dWidth = 0.0;       // 20261109 ZJH 箱宽（=（最大 − 最小）/ 箱数；全同值时取一个看得见的宽度）
    QVector<int> vecCounts;    // 20261109 ZJH 各箱的件数（与箱平行，合计 = n）
    double dMean = 0.0;        // 20261109 ZJH 均值（正态曲线的中心、X̄ 竖线）
    double dSigma = 0.0;       // 20261109 ZJH 整体 σ（样本标准差 n−1；正态曲线的宽）
    bool bCurve = false;       // 20261109 ZJH 画不画正态曲线（n ≥ 2 且 σ > 0）
    double binLeft(int i) const { return dLo + dWidth * i; }   // 20261109 ZJH 第 i 箱的左沿
};

int cpkSturgesBins(int n);   // 20261109 ZJH Sturges 箱数：n ≤ 0 → 0，n = 1 → 1，其余 ⌈log₂ n⌉ + 1
CpkHistogram cpkHistogramOf(const QVector<double>& vecValues);   // 20261109 ZJH 一段值 → 直方图（非有限值跳过）
double cpkNormalCountAt(const CpkHistogram& h, double dX);       // 20261109 ZJH 拟合正态曲线在 x 处的高度（期望件数；不画曲线时 0）

// 20261109 ZJH 直方图控件（统计页右下左边那一块）
class CpkHistogramView : public QWidget {
    Q_OBJECT
public:
    explicit CpkHistogramView(QWidget* pParent = nullptr);   // 20261109 ZJH 定最小尺寸、订阅主题
    void setData(const CpkHistogram& h, const vision::CpkSpec& spec);   // 20261109 ZJH 换数据并重画
    const CpkHistogram& histogram() const { return m_hist; }            // 20261109 ZJH 此刻画的那一份（用例对纯函数）
    const vision::CpkSpec& spec() const { return m_spec; }              // 20261109 ZJH 此刻画的规格线（用例看规格线对不对）
    QSize sizeHint() const override { return QSize(320, 180); }        // 20261109 ZJH 缺省尺寸

protected:
    void paintEvent(QPaintEvent* pEvent) override;   // 20261109 ZJH 画柱子、正态曲线、规格线与均值线

private:
    CpkHistogram m_hist;      // 20261109 ZJH 此刻的直方图
    vision::CpkSpec m_spec;   // 20261109 ZJH 此刻的规格（不限的一侧不画线）
};

}   // namespace quartz::ui
