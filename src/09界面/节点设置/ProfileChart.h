#pragma once
// 20260915 ZJH U-06 调参辅助（界面侧，学基恩士「边缘波形」）：卡尺的灰度剖面 + 全部边候选 + 可拖的阈值线。
// 曲线 x 轴是剖面下标，候选按下标给（算法线 09-13 定的口径），两者共用一根 x 轴；候选画成从 0 到幅值的竖线，
// 过阈值的用合格色、没过的用次要色，一眼看出"阈值拖到哪会多出/少掉哪几条边"。阈值线是 ±两条（阈值判的是 |幅值|），
// 拖任一条松手发 thresholdChanged——宿主写回 threshold 参数并自动运行到此，曲线随之重画。
// QPainter 自绘，不引第三方图表（总体计划 M3-T5 的口径）。几何在 ProfileMath（有用例）
#include "ProfileMath.h"

#include <QVector>
#include <QWidget>

namespace quartz::ui {

class ProfileChart : public QWidget {
    Q_OBJECT
public:
    explicit ProfileChart(QWidget* pParent = nullptr);

    // 20260922 ZJH nProfileLen = **每条剖面的长度**，用来把扁平的 vecProfile 切成多条叠画
    // （用户 09-22 选定：拟合直线有 30 个量测区 ⇒ 30 条波形，叠在同一张图上，
    //  一眼看得出哪几个量测点没测到边——那正是调阈值时最想知道的事）。
    // 0 或 ≥ 总长 = 只有一条（卡尺就是这种，调用方不传即可，行为与改动前逐字相同）
    void   setData(const QVector<double>& vecProfile, const QVector<double>& vecEdgePos,
                   const QVector<double>& vecEdgeAmp, int nProfileLen = 0);
    void   setThreshold(double dThreshold);   // 程序设值（从方案读来的），不发信号
    // 20260928 ZJH ⑤b P4（R14）：这条曲线是逐个检测里第几个的（0 起）；-1 = 不是逐个的。顶部那行据此加「幅值曲线 · #k」
    void   setInstance(int nInst, bool bCavity = false);   // 20260928 ZJH ⑤b P5a：bCavity = 固定穴位模式（「3 号穴」）
    double threshold() const { return m_dThreshold; }
    void   clear();
    QSize  sizeHint() const override { return QSize(320, 150); }
    QSize  minimumSizeHint() const override { return QSize(200, 110); }

signals:
    void thresholdChanged(double dThreshold);   // 用户拖阈值线松手

protected:
    void paintEvent(QPaintEvent* pEvent) override;
    void mousePressEvent(QMouseEvent* pEvent) override;
    void mouseMoveEvent(QMouseEvent* pEvent) override;
    void mouseReleaseEvent(QMouseEvent* pEvent) override;

private:
    QRect  plotRect() const;
    bool   nearThresholdLine(int nY) const;   // 离 ±阈值线任一条 ≤ 6 px

    QVector<double> m_vecProfile, m_vecEdgePos, m_vecEdgeAmp;
    int             m_nProfileLen = 0;   // 20260922 ZJH 每条剖面多长；0 = 只有一条
    double          m_dThreshold = 20.0;
    bool            m_bDragging = false;
    int             m_nInst = -1;        // 20260928 ZJH ⑤b P4：逐个检测里第几个的剖面（0 起）；-1 = 不是逐个的
    bool            m_bInstCavity = false;   // 20260928 ZJH ⑤b P5a：固定穴位模式
};

}
