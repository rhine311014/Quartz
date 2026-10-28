#pragma once
// 20260913 ZJH H2 P2：一张控制图（I 图或 MR 图）的自绘控件。用 QPainter 而不是第三方图表库——
// 总体计划 M3-T5 的既定口径（「QPainter 自绘，不引第三方图表」），而且控制图要画的东西很少：
// 一条折线、三条水平线、几个标红的点。引一个图表库反而要为它的坐标系与主题适配写更多代码。
#include "SpcMath.h"
#include "SpcStore.h"
#include <QSet>
#include <QVector>
#include <QWidget>

namespace quartz::ui {

class SpcChart : public QWidget {
    Q_OBJECT
public:
    explicit SpcChart(QWidget* pParent = nullptr);

    // 20260913 ZJH bMovingRange 为真时画移动极差图：数据由本控件自己从单值序列算（相邻差的绝对值），
    // 不要求调用方准备两套数据——两张图本来就来自同一条序列，分两套容易对不齐
    void setData(const QVector<SpcPoint>& vecPoints, const SpcLimits& limits, bool bMovingRange);
    void setSpec(double dLsl, double dUsl);                    // 规格限，画成虚线；哨兵 ±1e9 不画
    // 20260913 ZJH 要标红的点，按**在 setData 所给序列里的下标**指定，不用件号——
    // 件号只有文件夹回放才有递增值，真相机恒为 0（见 ICamera.h 里 RawFrame::nPartNo 的注释），拿它当键会让所有点撞成同一个
    void setViolationPoints(const QSet<int>& setIndices);
    QSize sizeHint() const override { return QSize(320, 140); }

protected:
    void paintEvent(QPaintEvent* pEvent) override;

private:
    QVector<SpcPoint> m_vecPoints;
    SpcLimits m_limits;
    bool      m_bMovingRange = false;
    double    m_dLsl = -1e9;
    double    m_dUsl = 1e9;
    QSet<int> m_setViolations;
};

// 20261028 ZJH P3-f（审核 V16）：SPC 限线标签避让——按纵坐标排好序，相邻至少 dGap，收进 [dTop, dBottom]（纯函数，测试直接调）
QVector<double> spreadLabelYs(const QVector<double>& vecSortedY, double dGap, double dTop, double dBottom);

}
