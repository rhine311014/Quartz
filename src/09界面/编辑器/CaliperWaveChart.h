#pragma once
// ============================================================================
// 20261103 ZJH 用户 11-03「这个曲线图不友好，不像 visionpro，跟你参考的 demo 也不一样」：卡尺波形图，照用户自己的 DEMO
// （C:\Users\XL\Desktop\DEMO 的 ui/CaliperWaveformView，对应 VisionPro 卡尺 LastRun.RegionData）：
//   上：拉直的卡尺区域图（沿量测方向从左到右、+n 侧在上、横竖同比例；太宽只显示中间 ±k px），与下面的曲线逐列对齐，两端外延区遮暗；
//   下：投影（黄）、滤波（绿）、± 门槛（红虚线：自动档 = 信噪比门槛 × 局部噪声、随噪声起伏；阈值档 = 幅值阈值一条直线）、
//       候选峰（三角：实心 = 能选中 / 过阈值、空心 = 不够）、测到的边（青色竖线贯穿区域图与曲线，标「边 t=… 信噪比 …」；不可靠橙色）、
//       锁定的位置（白虚线）、底部图例、悬停竖线 + 读数；
//   单击（单边找位时）：8 px 内吸附到峰，发 positionClicked(t)——宿主据此锁定这条边（同 DEMO lockCaliperToEdge）。
// 数据是卡尺试跑时写进结果表的「wave」一项（QVariantMap，键见 CaliperTool.cpp 的 waveMap），本控件只画不算。
// 配色固定成深底（同大图与 DEMO），不跟主题：曲线颜色在浅底上看不清
// ============================================================================
#include <QImage>
#include <QVariantMap>
#include <QVector>
#include <QWidget>

namespace quartz::ui {

// 20261103 ZJH 卡尺波形图
class CaliperWaveChart : public QWidget {
    Q_OBJECT
public:
    explicit CaliperWaveChart(QWidget* pParent = nullptr);   // 20261103 ZJH 构造：开鼠标跟踪
    // 20261103 ZJH 换一份波形（卡尺结果表的 wave）；strNote = 顶上一行（节点名、逐个检测第几个），空 = 不写
    // 20261104 ZJH P3c：顶上一行改成标题（找边方法 · σ / 信噪比门槛 · 阈值 · 量到的值，宿主按 caliperWaveTitle 拼），正文字号、窄了省略
    void setWave(const QVariantMap& mapWave, const QString& strNote = QString());
    void clear();                                            // 20261103 ZJH 清空（显示提示）
    bool clickable() const { return m_bClickable; }          // 20261103 ZJH 能不能单击锁边（用例读）
    int  peakCount() const { return static_cast<int>(m_vecPeaks.size()); }   // 20261103 ZJH 峰个数（用例读）
    int  sampleCount() const { return static_cast<int>(m_vecProj.size()); }  // 20261103 ZJH 样本个数（用例读）
    double xForPosition(double dT) const;                    // 20261103 ZJH 线上位置 → 控件横坐标（用例点峰用）；没数据 −1
    double gate() const { return m_dGate; }                  // 20261103 ZJH 门槛（自动档信噪比门槛 / 阈值档幅值阈值；用例读）
    QString note() const { return m_strNote; }               // 20261104 ZJH P3c 用例读：顶上一行标题（全文；画的时候窄了省略）
    int selectablePeakCount() const;                         // 20261104 ZJH P3c 用例读：能选的峰（实心三角）几个
    QSize sizeHint() const override { return QSize(420, 220); }          // 20261103 ZJH 建议尺寸
    QSize minimumSizeHint() const override { return QSize(240, 160); }   // 20261103 ZJH 再小画不下区域图与图例

signals:
    void positionClicked(double dT);   // 20261103 ZJH 单击（吸附到峰）：线上位置（量测框起点起算，像素）
    // 20261103 ZJH 阈值档：拖 ± 阈值线松手（正数）——保留老幅值曲线上拖阈值的手感（原型不许比真软件退化）
    void thresholdChanged(double dThreshold);

protected:
    void paintEvent(QPaintEvent* pEvent) override;       // 20261103 ZJH 自绘
    void mouseMoveEvent(QMouseEvent* pEvent) override;   // 20261103 ZJH 悬停读数
    void mousePressEvent(QMouseEvent* pEvent) override;  // 20261103 ZJH 单击锁边
    void leaveEvent(QEvent* pEvent) override;            // 20261103 ZJH 离开去掉悬停竖线

private:
    struct Peak {                // 20261103 ZJH 一个候选峰
        double dT = 0.0;         // 20261103 ZJH 线上位置
        double dResp = 0.0;      // 20261103 ZJH 带符号滤波值
        double dSnr = 0.0;       // 20261103 ZJH 信噪比（阈值档是幅值 / 阈值）
        bool bSel = false;       // 20261103 ZJH 能选中（自动档）/ 过阈值（阈值档）
    };
    double noteHeight() const;      // 20261104 ZJH P3c：顶上标题那一行的高（没有标题 0）
    double sampleSpacing() const;   // 20261103 ZJH 样本间距（像素）：区域图横竖同比例用
    int visibleStripRows() const;   // 20261103 ZJH 区域图显示几行
    QRectF stripRect() const;       // 20261103 ZJH 区域图矩形
    QRectF graphRect() const;       // 20261103 ZJH 曲线区矩形
    int peakNear(double dX) const;  // 20261103 ZJH 横坐标 8 px 内最近的峰，没有 −1
    double positionForX(double dX) const;   // 20261103 ZJH 横坐标 → 线上位置

    bool m_bOk = false;                // 20261103 ZJH 有数据
    bool m_bAuto = false;              // 20261103 ZJH 自动档（门槛是包络、峰带信噪比）；假 = 阈值档
    bool m_bClickable = false;         // 20261103 ZJH 单边找位：能单击锁边
    bool m_bReliable = false;          // 20261103 ZJH 测到的边可靠
    int m_nPad = 0;                    // 20261103 ZJH 两端外延样本数（t = k − nPad）
    double m_dLength = 0.0;            // 20261103 ZJH 量测长度
    double m_dSigma = 1.0;             // 20261103 ZJH 滤波尺度
    double m_dGate = 0.0;              // 20261103 ZJH 门槛（自动档信噪比门槛 / 阈值档幅值阈值）
    double m_dLocked = -1.0;           // 20261103 ZJH 锁定位置（< 0 = 没锁）
    double m_dEdgeSnr = 0.0;           // 20261103 ZJH 测到的（第一条）边的信噪比
    QVector<double> m_vecProj;         // 20261103 ZJH 投影
    QVector<double> m_vecFilt;         // 20261103 ZJH 滤波
    QVector<double> m_vecEnv;          // 20261103 ZJH 门槛包络（正值）
    QVector<Peak> m_vecPeaks;          // 20261103 ZJH 候选峰
    QVector<double> m_vecEdges;        // 20261103 ZJH 测到的边（单边 1 条、边对 2 条一组）
    int m_nStripRows = 0;              // 20261103 ZJH 区域图行数
    QImage m_imgStrip;                 // 20261103 ZJH 区域图（灰度 8 位，第 0 行 = +n 侧）
    QString m_strNote;                 // 20261103 ZJH 顶上一行
    QString m_strHint;                 // 20261103 ZJH 没数据时的提示
    double m_dHoverX = -1.0;           // 20261103 ZJH 悬停横坐标（< 0 = 不在）
    bool m_bDragging = false;          // 20261103 ZJH 阈值档：正在拖阈值线
    double m_dFiltScale = 1.0;         // 20261103 ZJH 上一次画时滤波满刻度（拖阈值线换算用）
    bool nearThresholdLine(double dY) const;   // 20261103 ZJH 阈值档：离 ± 阈值线 ≤ 6 px
    void mouseReleaseEvent(QMouseEvent* pEvent) override;   // 20261103 ZJH 松手发阈值
};

}   // namespace quartz::ui
