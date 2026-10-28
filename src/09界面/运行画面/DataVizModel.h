#pragma once
// ============================================================================
// 20261019 ZJH Q14e-T1：数据可视化控件的纯逻辑（设计 docs/superpowers/specs/2026-10-19-quartz-q14e-dataviz-design.md R2 / R3 / R5 / R6，照 MERLIC）：
//   ExposeTrendStore —— 函数图「最近 N 件」的趋势缓存：按「工位 + 节点 + 引用」认项，只记登记了的项，全速逐件记（不漏件）
//   uiTableCells*    —— 表格单元格属性（[{r, c, text, expose}]）与结构体互转
//   uiTableFill      —— 表格每格此刻显示什么：固定文字、开放项的值、多值从起始格往后铺、格子不够截掉
//   uiPlotRange / uiNiceTicks —— 函数图的 Y 量程（自动 / 固定）与刻度
//   uiImportImage    —— 把用户选的图拷进方案资产目录（按内容命名）、交回相对 recipes 根的路径
// 都不碰部件：QCoreApplication 用例直接核（TestDataVizModel）
// ============================================================================
#include "ExposeTypes.h"   // 20261019 ZJH 开放结果这一轮的值（ExposedValue）

#include <QHash>
#include <QPair>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVector>

namespace quartz::ui {

// ---------------------------------------------------------------- 趋势缓存（R5）

// 20261019 ZJH 一项要记的开放结果（函数图的一条曲线连到的那一项）
struct TrendReg {
    QString strStation;   // 20261019 ZJH 工位
    QString strNode;      // 20261019 ZJH 节点
    QString strRef;       // 20261019 ZJH 输出字段名
    int     nCapacity = 100;   // 20261019 ZJH 要留多少件（连它的函数图里最大的 N）
};

// 20261019 ZJH 一件的一个点
struct TrendPoint {
    quint64 nPartNo = 0;   // 20261019 ZJH 件号
    double  dValue = 0;    // 20261019 ZJH 值（无效时不看）
    bool    bValid = false;   // 20261019 ZJH 这一件有没有有效值（没有 = 画断线）
};

class ExposeTrendStore {
public:
    static constexpr int kMaxCapacity = 2000;   // 20261019 ZJH 每项最多留的件数（函数图 N 的上限）
    // 20261019 ZJH 换登记（摆面板时）：不再登记的项连数据一起丢；容量变小的从最旧的截；同一项登记多次取最大容量
    void setRegistrations(const QVector<TrendReg>& vecRegs);
    // 20261019 ZJH 记一件（全速：每件都来）：这个工位登记了的每一项各记一个点（这一件里没有这一项 / 无效 / 不是数值 = 无效点）
    // 20261019 ZJH 返回真 = 记了（这个工位有登记的项；评审 A：没登记的工位不叫重画）
    bool record(const QString& strStation, quint64 nPartNo, const QVector<vision::ExposedValue>& vecExposed);
    // 20261019 ZJH 一项的序列（旧在前、新在后）；没登记返回空
    QVector<TrendPoint> series(const QString& strStation, const QString& strNode, const QString& strRef) const;
    // 20261019 ZJH 清数据（登记留着）：换型、方案重铺
    void clear();
    // 20261019 ZJH 登记了几项（用例核）
    int registeredCount() const { return static_cast<int>(m_hashSeries.size()); }

private:
    struct Series {
        int nCapacity = 100;              // 20261019 ZJH 容量
        QVector<TrendPoint> vecPoints;    // 20261019 ZJH 点（旧在前；超容量从前面丢）
    };
    static QString keyOf(const QString& strStation, const QString& strNode, const QString& strRef);   // 20261019 ZJH 「工位 \x1f 节点 \x1f 引用」
    QHash<QString, Series> m_hashSeries;   // 20261019 ZJH 键 → 序列
    QHash<QString, QStringList> m_hashByStation;   // 20261019 ZJH 工位 → 这个工位登记了的键（record 只看这个工位的）
};

// 20261019 ZJH Q14e 评审 A-I6：多值整串能不能显示——本轮算了、节点没失败、有多值（首值转不了也算：转不了的那个单独显示「—」 / 断线）
bool exposedValuesUsable(const vision::ExposedValue& v);

// ---------------------------------------------------------------- 表格（R2）

// 20261019 ZJH 一个单元格的设置（只存非空格）
struct UiTableCell {
    int     nRow = 0;        // 20261019 ZJH 行（0 起）
    int     nCol = 0;        // 20261019 ZJH 列（0 起）
    QString strText;         // 20261019 ZJH 固定文字（用户写的；Q14g：译文在控件属性的 i18n 里，运行画面套过再交进来）
    QString strExpose;       // 20261019 ZJH 开放项名（空 = 不连）
    bool operator==(const UiTableCell&) const = default;   // 20261019 ZJH 逐项比
};

// 20261019 ZJH 属性 → 单元格清单（认不出的项跳过；行列不在 [0, 行数 / 列数) 的、重复的（留后一个）、文字与开放项都空的丢掉；按先行后列排）
QVector<UiTableCell> uiTableCellsFromProp(const QVariant& v, int nRows, int nCols);
// 20261019 ZJH 单元格清单 → 属性（每项 {r, c, text, expose}；空字段不写）
QVariantList uiTableCellsToProp(const QVector<UiTableCell>& vecCells);

// 20261019 ZJH 连了开放项的格子此刻的值（运行画面按开放项算好交进来）
struct UiTableCellValue {
    QStringList lstTexts;   // 20261019 ZJH 显示的字（已按小数位格式化；多值一串）；空 = 没有有效值
    QString     strTip;     // 20261019 ZJH 悬停（来源 / 为什么没有值）
};

// 20261019 ZJH 一格此刻显示的
struct UiTableShown {
    QString strText;   // 20261019 ZJH 字
    QString strTip;    // 20261019 ZJH 悬停
    bool    bValue = false;   // 20261019 ZJH 是开放项的值（不是固定文字）
    bool operator==(const UiTableShown&) const = default;   // 20261019 ZJH 逐项比（没变不重画）
};

// 20261019 ZJH 表格每格显示什么（按行优先，nRows × nCols 个）：先放固定文字；连了开放项的格子放值（没有有效值放「—」）；
// 多值从起始格按方向（水平 = 同一行往右，垂直 = 同一列往下）往后铺，铺到边或撞上另一个连了开放项的格子为止，截掉的个数写进起始格的悬停
QVector<UiTableShown> uiTableFill(int nRows, int nCols, bool bVertical, const QVector<UiTableCell>& vecCells, const QHash<QPair<int, int>, UiTableCellValue>& hashValues);

// ---------------------------------------------------------------- 函数图（R3）

// 20261019 ZJH Y 量程
struct UiPlotRange {
    double dMin = 0;   // 20261019 ZJH 下
    double dMax = 1;   // 20261019 ZJH 上
};
// 20261019 ZJH 算 Y 量程：自动 = 可见的有限值（与显示着的上下边界）的最小最大各留 5%（全是同一个值时上下各 1；没有值 0–1）；
// 固定 = yMin / yMax（反了对调、相等时上面加 1）
UiPlotRange uiPlotRange(const QVector<QVector<double>>& vecCurves, bool bAuto, double dFixMin, double dFixMax, bool bLimits, double dLower, double dUpper);
// 20261019 ZJH 刻度：1 / 2 / 5 × 10^k 的步长，落在 [dMin, dMax] 里的刻度值，最多 nMaxTicks 个（至少 2 个：两端）
// 20261019 ZJH 评审 A：dMinStep > 0 时步长不小于它（函数图横轴是件序 / 下标：不画 0.5、1.5）
QVector<double> uiNiceTicks(double dMin, double dMax, int nMaxTicks, double dMinStep = 0.0);

// ---------------------------------------------------------------- 图片（R6）

// 20261019 ZJH 把图拷进方案资产目录：<recipes 根>/<资产前缀>/ui/<内容 SHA-1 前 12 位>.<扩展名小写>（同一张图只拷一份），交回「<资产前缀>/ui/<名>」（相对 recipes 根、正斜杠）；
// 只认 png / bmp / jpg / jpeg、要读得出来；失败返回空并说原因
QString uiImportImage(const QString& strSrcPath, const QString& strAssetPrefix, const QString& strRecipesRoot, QString* pWhy = nullptr);
// 20261019 ZJH 属性里的图片路径 → 绝对路径（相对的拼 recipes 根；空 → 空）
QString uiImagePath(const QString& strRel, const QString& strRecipesRoot);

}  // namespace quartz::ui
