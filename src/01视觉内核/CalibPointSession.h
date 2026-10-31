#pragma once
#include "CalibTable.h"
#include <QPointF>
#include <QString>
#include <QStringList>
#include <QVector>

namespace quartz::vision {

// ============================================================================
// 20260913 ZJH M5-T2 Q3 采点会话（设计规格
// docs/superpowers/specs/2026-09-13-quartz-m5-t2-calib-quality-design.md）。
//
// 九点（N 点）标定在现场是这样做的：平台或机械手走到 N 个**已知机械坐标**的位置，每到一处，
// 相机量一次标记点的像素坐标，机械坐标由人手输或从运动控制器读回来。N 组配完解一个仿射/投影。
//
// **本类存在的理由只有一条：指得出是哪一个点采错了。**
//
// 现场最常犯的错是坐标输错一位（把 100.0 敲成 10.0），或者平台还没走到位就按了采集。
// 这种点会把整个最小二乘拟合**拖歪**——于是每个点的残差都变大，光看总 RMS 只知道「不行」，
// 不知道该重采哪一个。操作员面对九个点无从下手，通常的做法是全部重来一遍。
//
// 解决办法是**留一法**：逐个把点拿掉重解一次，看总残差改善多少。真正的坏点被拿掉时改善是
// 断崖式的（实测 4.7e11 倍），好点被拿掉时几乎没有变化。
//
// **一句老实话**（实测得到，写在这里免得后人高估它）：单个粗大错误时，「取残差最大的那个点」
// 与留一法给的是**同一个答案**——两种坏法（机械坐标输错一位、远处杠杆点采偏）都试过，坏点自己的
// 残差都是全场最大。留一法多给的是另外两样，而它们才是保留它的理由：
//   · 一个**可执行的量**——「排除它总残差能好 N 倍」。最大残差只说「这个点看着最差」，
//     不回答「值不值得为它重跑一趟」；现场要的是后者。
//   · 一次**确认**——排除后残差确实回到噪声级，说明它是凶手而不是被拟合牵连的受害者。
//
// 另外两件在采点**过程中**就要说的事（等走完九个点再说就晚了，人已经走完一圈了）：
//   · 几何退化——点全在一条线上，仿射在数学上就解不出来；
//   · 覆盖太小——点挤在画面中央一小块，拟合在那一块内很准，一外插就废。
//
// 界面（标定向导）归 UI 会话，本类只出模型与诊断；机械坐标通道归驱动通讯会话，
// 本类只在点上留一个「这个坐标是哪来的」的标记。
// ============================================================================

// 20260913 ZJH 一个坐标的来源。记下来是为了排障：残差大的那个点到底是人手输错了，
// 还是通信读回来的机械坐标本身不对，处置完全不同
enum class CalibCoordSource { Manual, Upstream, Comm };

QString calibCoordSourceName(CalibCoordSource src);  // 20261031 ZJH 坐标来源的中文名，界面显示用

// 20261031 ZJH 采点会话里的一个点：像素坐标、机械坐标、来源、是否启用，及回填的诊断
struct CalibSessionPoint {
    double           dRow = 0.0, dCol = 0.0;      // 像素坐标
    double           dXMm = 0.0, dYMm = 0.0;      // 机械/世界坐标（mm）
    CalibCoordSource pixelSource = CalibCoordSource::Manual;  // 20261031 ZJH 像素坐标的来源
    CalibCoordSource worldSource = CalibCoordSource::Manual;  // 20261031 ZJH 机械坐标的来源
    // 20260913 ZJH 「先留着看看」：现场怀疑某个点不对时，第一反应是把它排除掉再看看残差，
    // 而不是直接删——万一排除后更差，还要能加回来。所以是 enabled 而不是 remove
    bool             bEnabled = true;
    QString          strNote;    // 20261031 ZJH 备注

    // ---- 以下由 status() 回填，调用方不要自己写 ----
    double dResidualMm = 0.0;    // 本点在当前拟合下的残差
    bool   bOutlier = false;     // 留一法判定的离群点
};

// 20260913 ZJH 会话的当前诊断。bSolvable 是给界面一个「现在能不能保存」的红绿灯，
// 其余几个数是给操作员看「下一步该干什么」的
struct CalibSessionStatus {
    bool        bSolvable = false;    // 20261031 ZJH 当前能不能解出标定
    int         nEnabled = 0;         // 20261031 ZJH 启用的点数
    int         nNeeded = 0;          // 还差几个点才解得动（已够时为 0）
    double      dRmsMm = 0.0;         // 20261031 ZJH 启用点残差的均方根（mm）
    double      dMaxMm = 0.0;         // 20261031 ZJH 启用点残差的最大值（mm）
    int         nWorstIndex = -1;     // 残差最大的那个点（在 points() 里的下标）

    // 20260913 ZJH 留一法的结论。nOutlierIndex >= 0 表示「把这个点重采一下，总残差能好 dOutlierGain 倍」。
    // **只报一个**：一次让操作员重采一个点，重采完再看——同时点出三个点只会让人不知道先动哪个
    int         nOutlierIndex = -1;
    double      dOutlierGain = 1.0;   // 20261031 ZJH 排除离群点后总残差变好的倍数

    bool        bDegenerate = false;  // 共线或聚成一团，数学上解不出
    double      dHullRatio = 0.0;     // 点的凸包占图面积的比例（没给图幅时恒 0）
    QString     strHint;              // 一句人话，界面直接显示
    QStringList lstAdvice;            // 可执行的下一步，可能为空
};

// 20261031 ZJH 九点（N 点）标定的采点会话：管点的增删改与启用，并给出残差、离群点、退化与覆盖诊断
class CalibPointSession {
public:
    // 20260913 ZJH 图幅只用来算覆盖度。不给（0）时跳过覆盖度那一项诊断，不影响其余功能——
    // 有些场合（机械手带着标记走，相机看到的只是一小片）本来就没有「整幅图」这个概念
    void setImageSize(int nWidth, int nHeight);
    int  imageWidth() const { return m_nImageWidth; }  // 20261031 ZJH 图幅宽（像素），0 表示没给
    int  imageHeight() const { return m_nImageHeight; }  // 20261031 ZJH 图幅高（像素），0 表示没给

    // 20260913 ZJH 投影要 4 点、仿射要 3 点。切换会让诊断整体重算
    void setProjective(bool bProjective);
    bool projective() const { return m_bProjective; }                 // 20261031 ZJH 当前是否按投影变换解

    // ---- 增删改。任何一个都会把诊断置脏，下次 status() 重算 ----
    int  addPoint(const CalibSessionPoint& pt);                       // 返回下标；非有限数的点直接拒收返回 -1
    bool updatePoint(int nIndex, const CalibSessionPoint& pt, QString* pErr);  // 20261031 ZJH 改第 nIndex 个点，下标越界或数不合法时返回假
    bool removePoint(int nIndex, QString* pErr);                      // 20261031 ZJH 删第 nIndex 个点
    bool setEnabled(int nIndex, bool bEnabled, QString* pErr);        // 20261031 ZJH 启用或排除第 nIndex 个点
    void clear();  // 20261031 ZJH 清空全部点

    const QVector<CalibSessionPoint>& points() const;                 // 残差与离群标记已回填
    int  count() const { return static_cast<int>(m_vecPoints.size()); }   // 20260929 ZJH 点数（百级以内，int 足够）

    // 20260913 ZJH 诊断。惰性重算：改点只置脏，真正算是在这里——现场一次可能连改好几个点，
    // 每改一次就跑一遍留一法（N 次求解）没有必要
    const CalibSessionStatus& status() const;

    // 20260913 ZJH 把当前**启用**的点解成一份标定。与直接调 CalibTable::setNPoint 等价——
    // 本类不另搞一套求解，只是替界面管住「哪些点参与、哪些点被排除」
    bool buildCalibration(CalibTable* pOut, QString* pErr) const;

private:
    void refresh() const;                                             // 重算诊断，填残差与离群标记
    QVector<CalibPointPair> enabledPairs(int nSkipIndex = -1) const;  // nSkipIndex：留一法用

    QVector<CalibSessionPoint>  m_vecPoints;  // 20261031 ZJH 全部点，含已排除的
    bool                        m_bProjective = false;                // 20261031 ZJH 真为投影变换，假为仿射
    int                         m_nImageWidth = 0;                    // 20261031 ZJH 图幅宽，算覆盖度用
    int                         m_nImageHeight = 0;                   // 20261031 ZJH 图幅高，算覆盖度用
    // 20260913 ZJH 惰性重算的两个可变量。status() 与 points() 是 const 的（界面会在 const 引用上调），
    // 所以这两个得是 mutable
    mutable bool                m_bDirty = true;
    mutable CalibSessionStatus  m_status;  // 20261031 ZJH 缓存的诊断结果
};

}   // namespace quartz::vision
