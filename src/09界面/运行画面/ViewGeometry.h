#pragma once
#include "Overlay.h"
#include "ParamSpec.h"
#include <QString>
#include <QVariantMap>
#include <QVector>

namespace quartz::ui {

// 20260904 ZJH HALCON 窗口的可视矩形（set_part 的四个数，图像坐标，含端点）。行在前列在后，与 HALCON 一致；
// 允许越出图像边界——HALCON 会用背景色填，缩小到比图像还大时正是这种情况
// 20260907 ZJH 整数倍吸附改造：四个数现在是实数（set_part 接受 real，HALCON 26.05 参考手册核实），语义按 HALCON
// 的像素模型——像素 k 占据连续坐标 [k-0.5, k+0.5)，所以范围宽 = dCol2 - dCol1 + 1、HALCON 的缩放倍率 = 窗口宽 / 范围宽。
// 本结构不再由调用方直接算，而是由 partOf() 从 ViewState 派生
struct ViewRect {
    double dRow1 = 0.0, dCol1 = 0.0, dRow2 = 0.0, dCol2 = 0.0;
    double height() const { return dRow2 - dRow1; }
    double width() const { return dCol2 - dCol1; }
};

// 20260907 ZJH 视图状态（用户裁定「整数倍吸附」）：不再直接存可视矩形，改存「缩放档位 + 视野中心」两样，可视矩形
// 每次按当前视图尺寸派生。为什么这样拆：原实现把可视矩形当状态，缩放倍率 = 视图尺寸 / 矩形尺寸，是个连续值——
// 640×512 的图放进 1584×1236 的窗口就是 2.414 倍，最近邻显示下每个图像像素变成 2 或 3 个屏幕像素、宽窄不匀，
// 与 HDevelop 在整数档位下"每个像素一个均匀方块"的观感不同（2026-09-07 实测两边都不插值，差别只在倍率）。
// 倍率一旦成为一等状态并被吸附到 …1/3, 1/2, 1, 2, 3… 这些档位，窗口尺寸变化也只改变视野范围、不改变倍率
//   dZoom      屏幕像素 / 图像像素：≥1 时是整数（每个图像像素 dZoom×dZoom 个屏幕像素），<1 时是 1/整数（每 n 个图像像素取 1 个）
//   dCenter*   视野中心的图像坐标（像素中心为整数：整幅 640 宽的图中心是 319.5）
struct ViewState {
    double dZoom = 1.0;
    double dCenterRow = 0.0, dCenterCol = 0.0;
};

// 20260907 ZJH 吸附到档位：≥1 向下取整（2.414→2），<1 取 1/ceil(1/z)（0.603→1/2）；夹在 [1/8, 32]；非正数/NaN 回 1
double snapZoom(double dZoom);
// 20260907 ZJH 滚轮一格走一档：bIn=true 放大（2→3、1/2→1），false 缩小（2→1、1→1/2）；到顶/到底原地不动
double stepZoom(double dZoom, bool bIn);
// 20260907 ZJH 适配：倍率 = snapZoom(min(视图宽/图宽, 视图高/图高))，中心 = 图像中心。任一尺寸 ≤0 返回默认状态
ViewState fitState(int nImgW, int nImgH, int nViewW, int nViewH);
// 20260907 ZJH 以屏幕点 (dX, dY)（物理像素，视图左上角为原点）为锚走一档：光标下的图像点缩放后仍在光标下
// （误差 ≤ 半个屏幕像素，见 partOf 的对齐说明），随后把中心夹进图像
ViewState zoomState(const ViewState& state, bool bIn, double dX, double dY, int nViewW, int nViewH, int nImgW, int nImgH);
// 20260907 ZJH 平移：内容跟着鼠标走——鼠标向右/下拖 (dDeltaX, dDeltaY) 个屏幕像素，视野中心反向挪 delta/zoom 个图像像素；
// 中心夹在图像像素中心范围 [0, W-1]×[0, H-1] 内，保证图像至少一半仍在视野里，一甩不会把图甩丢
ViewState panState(const ViewState& state, double dDeltaX, double dDeltaY, int nImgW, int nImgH);
// 20260907 ZJH 派生 set_part 的四个实数：视野尺寸 = 视图尺寸 / 倍率（图像像素），范围起点对齐到 1/倍率 的整数格
// （像素块边界落在整数屏幕像素上，块大小才均匀），再按 [k-0.5, k+0.5) 模型换成含端点的 row1/col1/row2/col2
ViewRect partOf(const ViewState& state, int nViewW, int nViewH);
// 20260907 ZJH 屏幕坐标（物理像素）→ 图像连续坐标：与 partOf 同一个范围起点，屏幕 (0,0) 落在范围起点，每屏幕像素 1/倍率
void viewToImage(const ViewState& state, int nViewW, int nViewH, double dX, double dY, double* pRow, double* pCol);

// 20260904 ZJH 语义色 → HALCON 颜色名：算子只说「合格/不合格/参考」，配色归界面（设计 §2.3）。
// 20260907 ZJH U1-a Task 4：实现改按 Theme::instance().tokens() 取色（colorOk/colorNg/colorAccent），签名
// 原样保留——返回指针指向函数内部 static 缓冲区，调用方须拿到即用（HalconView::drawOverlays 单条语句内用完），
// 不可缓存到下一次调用之后，实现细节见 ViewGeometry.cpp
const char* overlayColorName(abi::OverlayColor color);

// 20260904 ZJH ROI 形状写在 ParamSpec::lstEnumText[0]（设计 §2.4）；没写按 rect1 兜底
QString roiShapeOf(const abi::ParamSpec& spec);

// 20260904 ZJH ROI JSON ↔ HALCON drawing object 的参数序列
//   rect1  → row1, col1, row2, col2
//   rect2  → row, col, phi, len1, len2
//   circle → row, col, radius
// 缺键返回 false 并把缺的键名写进 pErr（方案手写坏了要看得见，不能静默补 0）
bool roiToDrawingParams(const QString& strShape, const QVariantMap& roi, QVector<double>* pOut, QString* pErr);
// 20260904 ZJH 反向：参数个数不对返回空表，调用方保留原值
QVariantMap drawingParamsToRoi(const QString& strShape, const QVector<double>& params);

}
