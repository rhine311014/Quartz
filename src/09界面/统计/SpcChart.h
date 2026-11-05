#pragma once
// 20260913 ZJH H2 P2：一张控制图（I 图或 MR 图）的自绘控件。用 QPainter 而不是第三方图表库——
// 总体计划 M3-T5 的既定口径（「QPainter 自绘，不引第三方图表」），而且控制图要画的东西很少：
// 一条折线、三条水平线、几个标红的点。引一个图表库反而要为它的坐标系与主题适配写更多代码。
#include "SpcMath.h"
#include "SpcStore.h"
#include <QRectF>   // 20261028 ZJH P3-z：版面与标签矩形
#include <QSet>
#include <QVector>
#include <QWidget>

namespace quartz::ui {

// 20261031 ZJH SPC 控制图控件：画 I 图或 MR 图的折线、限线与判异点
class SpcChart : public QWidget {
    Q_OBJECT
public:
    explicit SpcChart(QWidget* pParent = nullptr);  // 20261031 ZJH 构造时订阅主题变化

    // 20260913 ZJH bMovingRange 为真时画移动极差图：数据由本控件自己从单值序列算（相邻差的绝对值），
    // 不要求调用方准备两套数据——两张图本来就来自同一条序列，分两套容易对不齐
    void setData(const QVector<SpcPoint>& vecPoints, const SpcLimits& limits, bool bMovingRange);
    void setSpec(double dLsl, double dUsl);                    // 规格限，画成虚线；哨兵 ±1e9 不画
    // 20260913 ZJH 要标红的点，按**在 setData 所给序列里的下标**指定，不用件号——
    // 件号只有文件夹回放才有递增值，真相机恒为 0（见 ICamera.h 里 RawFrame::nPartNo 的注释），拿它当键会让所有点撞成同一个
    void setViolationPoints(const QSet<int>& setIndices);
    QSize sizeHint() const override { return QSize(320, 140); }  // 20261031 ZJH 缺省尺寸，宽 320 高 140
    // 20261028 ZJH P3-z（设计 §6「UCL / CL / LCL 标签挪到右端并避让」）：上一次画出来的限线标签各占的矩形（控件坐标，按纵坐标从上到下），
    // 没画过 / 没有限线时为空。只读，给用例核标签真的画在右端
    const QVector<QRectF>& labelRects() const { return m_vecLabelRects; }

protected:
    void paintEvent(QPaintEvent* pEvent) override;  // 20261031 ZJH 画折线、限线、规格线与标红的判异点

private:
    QVector<SpcPoint> m_vecPoints;                  // 20261031 ZJH 单值序列，MR 图也由它现算
    SpcLimits m_limits;  // 20261031 ZJH 基线限线，bValid 为假时不画限线
    bool      m_bMovingRange = false;               // 20261031 ZJH 为真画 MR 图，否则画 I 图
    double    m_dLsl = -1e9;                        // 20261031 ZJH 规格下限，-1e9 表示不限
    double    m_dUsl = 1e9;            // 20261031 ZJH 规格上限，1e9 表示不限
    QSet<int> m_setViolations;         // 20261031 ZJH 要标红的点在序列里的下标
    QVector<QRectF> m_vecLabelRects;   // 20261028 ZJH P3-z：上一次画的限线标签矩形（paintEvent 里记下）
};

// 20261028 ZJH P3-z：控制图的版面（纯函数，测试直接调）——绘图区与右端标签列。标签列在绘图区右边、隔一道空，左边只留一点边
struct SpcChartLayout {
    QRectF rectPlot;       // 20261028 ZJH 折线与限线画在这里
    QRectF rectLabelCol;   // 20261028 ZJH 限线标签（UCL / X̄ / LCL / USL / LSL）摆在这一列里，左对齐
};
SpcChartLayout spcChartLayout(const QRectF& rectWidget);   // 20261028 ZJH 按控件矩形算版面（纯函数，用例直接调）

// 20261028 ZJH P3-f（审核 V16）：SPC 限线标签避让——按纵坐标排好序，相邻至少 dGap，收进 [dTop, dBottom]（纯函数，测试直接调）
QVector<double> spreadLabelYs(const QVector<double>& vecSortedY, double dGap, double dTop, double dBottom);

}
