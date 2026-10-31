#pragma once
// ============================================================================
// 20261012 ZJH Q8 机台示意视图的纯函数（设计 docs/superpowers/specs/2026-10-12-quartz-q8-machine-schematic-design.md §0.6；
// 纯函数，不碰 QWidget；见 TestAsmMachineRows.cpp）：视口变换（适配 / 缩放 / 平移 / 机台 ↔ 屏幕）、图例、摘要、悬停文字、刻度尺。
// 机台系 X 右、Y 下，与屏幕同向：视口只有等比缩放与平移，不翻转。
// ============================================================================
#include "AsmMachine.h"   // assembly::AsmMachineScene：示意

#include <QPointF>
#include <QRectF>
#include <QString>
#include <QVector>

namespace quartz::ui {

// 20261012 ZJH 视口：屏幕 = 机台 × dScale + (dOffX, dOffY)
struct AsmMachineViewport {
    double dScale = 1.0;   // 20261012 ZJH 每毫米多少像素
    double dOffX = 0.0;    // 20261012 ZJH 机台原点在屏幕上的 x（像素）
    double dOffY = 0.0;    // 20261012 ZJH 机台原点在屏幕上的 y（像素）
};

inline constexpr double kAsmMachineMinSpanMm = 20.0;     // 20261012 ZJH 适配时的最小跨度（只有原点 / 一个点时不至于放到无穷大）
inline constexpr double kAsmMachineMarginFrac = 0.08;    // 20261012 ZJH 适配留边（每边占画区的比例）
inline constexpr double kAsmMachineDefaultHalfMm = 50.0;  // 20261012 ZJH 示意什么都没有时看原点 ±50 mm
inline constexpr double kAsmMachineZoomOutMax = 20.0;    // 20261012 ZJH 最多缩到适配的 1/20
inline constexpr double kAsmMachineZoomInMax = 200.0;    // 20261012 ZJH 最多放到适配的 200 倍
inline constexpr int kAsmMachineSpinDecimals = 3;        // 20261012 ZJH Q8 评审 B：机台页数值框的小数位（mm / 度）；预填值按它取整

// 20261012 ZJH 适配：把机台系的框 [vMin, vMax] 等比放进屏幕上的画区 rcArea（每边留 8%、居中；视图把图例那一条让出来时画区不从 0 起）；
// 框比最小跨度小时以框心扩到最小跨度。画区退化（宽或高 ≤ 0）时按 1 × 1 算，不出非有限数
AsmMachineViewport asmMachineFit(const align::Vec2& vMin, const align::Vec2& vMax, const QRectF& rcArea);
// 20261012 ZJH 示意的适配：有包围盒用包围盒，没有看原点 ±50 mm
AsmMachineViewport asmMachineFitScene(const assembly::AsmMachineScene& scene, const QRectF& rcArea);
// 20261012 ZJH 以屏幕点 ptAnchor 为不动点缩放 dFactor 倍；缩放后的 dScale 夹在 [dMinScale, dMaxScale]（夹住时锚点仍不动）
AsmMachineViewport asmMachineZoom(const AsmMachineViewport& vp, const QPointF& ptAnchor, double dFactor, double dMinScale, double dMaxScale);
// 20261012 ZJH 平移（屏幕像素）
AsmMachineViewport asmMachinePan(const AsmMachineViewport& vp, const QPointF& ptDelta);
// 20261012 ZJH 机台 → 屏幕
QPointF asmMachineToScreen(const AsmMachineViewport& vp, const align::Vec2& v);
// 20261012 ZJH 屏幕 → 机台
align::Vec2 asmMachineFromScreen(const AsmMachineViewport& vp, const QPointF& pt);

// 20261012 ZJH 图例的一类（视图按类定画法）
enum class AsmMachineItem : int {
    Fov = 0,          // 20261012 ZJH 相机视野（对象 / 共用那份标定）
    FovTarget = 1,    // 20261012 ZJH 相机视野（目标另标的那份，虚线）
    TargetMark = 2,   // 20261012 ZJH 目标 Mark（环）
    ObjectMark = 3,   // 20261012 ZJH 对象 Mark（实心点）
    Baseline = 4,     // 20261012 ZJH 基线
    RotCenter = 5,    // 20261012 ZJH 旋转中心（零位；最近拍照时的虚线）
    StageAxis = 6,    // 20261012 ZJH 运控平台的轴
    Robot = 7,        // 20261012 ZJH 机械手工作范围
    Outline = 8,      // 20261012 ZJH 工件外形
};

// 20261012 ZJH 图例一行
struct AsmMachineLegendRow {
    AsmMachineItem eItem = AsmMachineItem::Fov;   // 20261012 ZJH 哪一类
    QString        strText;                       // 20261012 ZJH 文字
};
// 20261012 ZJH 图例：只列示意里有的类（旋转中心总有）
QVector<AsmMachineLegendRow> asmMachineLegend(const assembly::AsmMachineScene& scene);
// 20261012 ZJH 摘要：「视野 2 · Mark 4 · 基线 2」，有工件外形 / 机械手范围再接上
QString asmMachineSummary(const assembly::AsmMachineScene& scene);
// 20261012 ZJH 悬停：「X 12.345  Y −3.210 mm」（机台系，3 位小数）
QString asmMachineHoverText(const align::Vec2& v);
// 20261012 ZJH 刻度尺：按每毫米像素数挑一个好读的长度（1 / 2 / 5 × 10ⁿ mm），屏幕上最接近 dTargetPx 像素；输入不合法返回 0
double asmMachineScaleBarMm(double dScale, double dTargetPx);
// 20261012 ZJH 刻度尺的字：一律 mm（「10 mm」「0.5 mm」「2000 mm」）
QString asmMachineScaleBarText(double dMm);
// 20261012 ZJH Q8 评审 B 次要 9：取消「跟随」时 X / Y 预填的值 = 此刻的锚点（目标 Mark 质心；没有目标 Mark 时是原点），
// 按数值框的小数位取整（看到的 = 存的）。外形不跳到上次手填的位置
align::Vec2 asmMachineUnfollowAnchor(const assembly::AsmMachineScene& scene);

}  // namespace quartz::ui
