#pragma once
// ============================================================================
// 20261019 ZJH Q14e-T3：数据可视化与图片的控件（设计 docs/superpowers/specs/2026-10-19-quartz-q14e-dataviz-design.md R2 / R3 / R6 / R7，照 MERLIC）：
//   TableWidget        —— 表格：行 × 列的格子，显示运行画面算好的每格内容（uiTableFill），首行表头一套色
//   FunctionPlotWidget —— 函数图：最多 4 条曲线（NaN = 断线）、Y 量程自动 / 固定、上下边界与浅色带、2 条以上画图例（QPainter 自绘，同 SpcChart 惯例）
//   PictureBoxWidget   —— 图片框：一张静态图（方案资产目录里的相对路径），保持比例 / 拉伸 / 原尺寸；找不到画虚线框
//   ViewBackdrop       —— 视图背景层：宿主最底下一层，画视图背景色与背景图（背景图按设计像素贴在偏移处、随宿主与视图的比例缩）
// 运行画面与设计页预览用同一个类（预览交示意数据）
// ============================================================================
#include "DataVizModel.h"   // 20261019 ZJH 表格每格的显示、量程与刻度

#include <QPixmap>
#include <QPoint>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <QVector>
#include <QWidget>

namespace quartz::ui {

// 20261019 ZJH 表格
class TableWidget : public QWidget {
    Q_OBJECT
public:
    explicit TableWidget(QWidget* pParent = nullptr);   // 20261019 ZJH 接主题
    void configure(const QVariantMap& mapProps);   // 20261019 ZJH rows / cols / cells / orientation / header / fontPt / align / decimals / 五种颜色；按格子的固定文字先显示（值来了再盖）
    int rows() const { return m_nRows; }   // 20261019 ZJH 行数
    int cols() const { return m_nCols; }   // 20261019 ZJH 列数
    bool vertical() const { return m_bVertical; }   // 20261019 ZJH 多值往下铺
    int decimals() const { return m_nDecimals; }   // 20261019 ZJH 小数位
    const QVector<UiTableCell>& cells() const { return m_vecCells; }   // 20261019 ZJH 单元格设置
    QStringList exposeNames() const;   // 20261019 ZJH 连到的开放项名（去重，按先后）
    void setShown(const QVector<UiTableShown>& vecShown);   // 20261019 ZJH 交每格此刻显示的（没变不重画）
    UiTableShown shownAt(int nRow, int nCol) const;   // 20261019 ZJH 一格此刻显示的（用例核对；出界返回空）
    QRect cellRect(int nRow, int nCol) const;   // 20261019 ZJH 一格的矩形（格子 = 表宽高均分）

protected:
    void paintEvent(QPaintEvent* pEvent) override;   // 20261019 ZJH 底色、表头、格线、字（按宽省略）
    bool event(QEvent* pEvent) override;   // 20261019 ZJH 悬停：鼠标下那一格的提示

private:
    int     m_nRows = 2;          // 20261019 ZJH 行数
    int     m_nCols = 3;          // 20261019 ZJH 列数
    bool    m_bVertical = false;  // 20261019 ZJH 排列：垂直
    bool    m_bHeader = true;     // 20261019 ZJH 首行是表头
    int     m_nFontPt = 12;       // 20261019 ZJH 字号
    int     m_nAlign = Qt::AlignLeft | Qt::AlignVCenter;   // 20261019 ZJH 对齐
    int     m_nDecimals = 2;      // 20261019 ZJH 小数位
    QString m_strHeaderBg;        // 20261019 ZJH 表头底色（空 = 主题主色）
    QString m_strHeaderColor;     // 20261019 ZJH 表头字色（空 = 主题主色上的字色）
    QString m_strBg;              // 20261019 ZJH 表体底色（空 = 主题面板色）
    QString m_strColor;           // 20261019 ZJH 表体字色（空 = 主题文字色）
    QString m_strGridColor;       // 20261019 ZJH 格线色（空 = 主题边框色）
    QVector<UiTableCell>  m_vecCells;   // 20261019 ZJH 单元格设置
    QVector<UiTableShown> m_vecShown;   // 20261019 ZJH 每格此刻显示的（行优先）
};

// 20261019 ZJH 函数图
class FunctionPlotWidget : public QWidget {
    Q_OBJECT
public:
    static constexpr int kMaxCurves = 4;   // 20261019 ZJH 最多几条曲线
    enum class Source { History, Values };   // 20261019 ZJH 数据来源：最近 N 件 / 本件的多个值
    explicit FunctionPlotWidget(QWidget* pParent = nullptr);   // 20261019 ZJH 接主题
    void configure(const QVariantMap& mapProps);   // 20261019 ZJH curve1–4 / color1–4 / source / count / autoY / yMin / yMax / limits / lower / upper / 标签 / title / xLabel / yLabel / fontPt
    QStringList curveExposes() const { return m_lstExposes; }   // 20261019 ZJH 4 条曲线连的开放项（空 = 不画）
    Source source() const { return m_eSource; }   // 20261019 ZJH 数据来源
    int count() const { return m_nCount; }   // 20261019 ZJH 最近 N 件的 N
    void setSeries(const QVector<QVector<double>>& vecCurves);   // 20261019 ZJH 交 4 条曲线的值（NaN = 断线）；没变不重画
    const QVector<QVector<double>>& series() const { return m_vecCurves; }   // 20261019 ZJH 此刻的值（用例核对）
    UiPlotRange range() const;   // 20261019 ZJH 此刻的 Y 量程（用例核对；画的时候用同一个）
    bool legendShown() const;   // 20261019 ZJH 画不画图例（连了开放项的曲线 2 条以上）
    QString title() const { return m_strTitle; }   // 20261019 ZJH Q14g 评审 B-G1：此刻的标题（用例核译文）
    void setNote(const QString& strNote);   // 20261019 ZJH Q14e 评审 B-D7：悬停（画不了的曲线说原因；空 = 没有）
    const QVector<double>& xTicks() const { return m_vecXTicks; }   // 20261019 ZJH Q14e 变异 W12：最近一次画的横轴刻度（只给用例核：件序 / 下标按整数走）

protected:
    void paintEvent(QPaintEvent* pEvent) override;   // 20261019 ZJH 标题、坐标、网格、边界带、曲线、图例

private:
    QColor curveColor(int i) const;   // 20261019 ZJH 第 i 条曲线的颜色（空 = 按序取主题色）

    QStringList m_lstExposes;           // 20261019 ZJH 曲线连的开放项（4 个）
    QStringList m_lstColors;            // 20261019 ZJH 曲线颜色（4 个，空 = 主题）
    Source  m_eSource = Source::History;   // 20261019 ZJH 数据来源
    int     m_nCount = 100;             // 20261019 ZJH N
    bool    m_bAutoY = true;            // 20261019 ZJH 自动量程
    double  m_dYMin = 0;                // 20261019 ZJH 固定量程下
    double  m_dYMax = 100;              // 20261019 ZJH 固定量程上
    bool    m_bLimits = false;          // 20261019 ZJH 显示上下边界
    double  m_dLower = 0;               // 20261019 ZJH 下边界
    double  m_dUpper = 100;             // 20261019 ZJH 上边界
    QString m_strLowerLabel;            // 20261019 ZJH 下边界标签
    QString m_strUpperLabel;            // 20261019 ZJH 上边界标签
    QString m_strTitle;                 // 20261019 ZJH 标题
    QString m_strXLabel;                // 20261019 ZJH X 轴标签
    QString m_strYLabel;                // 20261019 ZJH Y 轴标签
    int     m_nFontPt = 10;             // 20261019 ZJH 字号
    QVector<QVector<double>> m_vecCurves;   // 20261019 ZJH 曲线的值
    QVector<double> m_vecXTicks;            // 20261019 ZJH Q14e 变异 W12：最近一次画的横轴刻度（只给用例）
};

// 20261019 ZJH 图片框
class PictureBoxWidget : public QWidget {
    Q_OBJECT
public:
    enum class Fit { Keep, Stretch, Original };   // 20261019 ZJH 保持比例 / 拉伸 / 原尺寸
    explicit PictureBoxWidget(QWidget* pParent = nullptr);   // 20261019 ZJH 接主题
    void configure(const QVariantMap& mapProps, const QString& strRecipesRoot);   // 20261019 ZJH image（相对 recipes 根）/ fit；读图（同一个文件不重读）
    bool missing() const { return m_bMissing; }   // 20261019 ZJH 有路径但读不出（用例核对）
    Fit fit() const { return m_eFit; }   // 20261019 ZJH 缩放方式
    QRect imageRect() const;   // 20261019 ZJH 图此刻画在哪（用例核对；没图空）

protected:
    void paintEvent(QPaintEvent* pEvent) override;   // 20261019 ZJH 按缩放方式画图；找不到画虚线框

private:
    QString m_strPath;        // 20261019 ZJH 绝对路径（空 = 没设图）
    QPixmap m_pix;            // 20261019 ZJH 原图
    QPixmap m_pixScaled;      // 20261019 ZJH 按此刻尺寸缩好的（尺寸变了才重缩）
    QSize   m_szScaledFor;    // 20261019 ZJH 缩好的是给哪个尺寸
    Fit     m_eFit = Fit::Keep;   // 20261019 ZJH 缩放方式
    bool    m_bMissing = false;   // 20261019 ZJH 读不出
};

// 20261019 ZJH 视图背景层：宿主最底下一层（不收鼠标），跟着宿主改尺寸
class ViewBackdrop : public QWidget {
    Q_OBJECT
public:
    explicit ViewBackdrop(QWidget* pHost);   // 20261019 ZJH 以宿主为父、铺满宿主、放到最底下
    // 20261019 ZJH 设背景：颜色（空 = 不画：跟主题）、背景图绝对路径（空 = 没有）、偏移（设计像素）、视图工作区尺寸（算比例）
    void setBackground(const QString& strColor, const QString& strImagePath, const QPoint& ptOffset, const QSize& szView);
    QString color() const { return m_strColor; }   // 20261019 ZJH 此刻的背景色（用例核对）
    bool hasImage() const { return !m_pix.isNull(); }   // 20261019 ZJH 有背景图（用例核对）
    QRect imageRect() const;   // 20261019 ZJH 背景图此刻画在哪（用例核对；没图空）

protected:
    void paintEvent(QPaintEvent* pEvent) override;   // 20261019 ZJH 底色 + 背景图
    bool eventFilter(QObject* pWatched, QEvent* pEvent) override;   // 20261019 ZJH 宿主改尺寸：跟着铺满

private:
    QString m_strColor;      // 20261019 ZJH 背景色
    QString m_strImagePath;  // 20261019 ZJH 背景图路径（同一个不重读）
    QPixmap m_pix;           // 20261019 ZJH 背景图
    QPixmap m_pixScaled;     // 20261019 ZJH 评审 A：按此刻尺寸缩好的（尺寸变了才重缩）
    QSize   m_szScaledFor;   // 20261019 ZJH 缩好的是给哪个尺寸
    QPoint  m_ptOffset;      // 20261019 ZJH 偏移（设计像素）
    QSize   m_szView{1200, 800};   // 20261019 ZJH 视图工作区尺寸
};

}  // namespace quartz::ui
