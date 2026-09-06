#pragma once
#include "Overlay.h"
#include "ParamSpec.h"
#include <QString>
#include <QVariantMap>
#include <QVector>

namespace quartz::ui {

// 20260904 ZJH HALCON 窗口的可视矩形（set_part 的四个数，图像坐标，含端点）。行在前列在后，与 HALCON 一致；
// 允许越出图像边界——HALCON 会用背景色填，缩小到比图像还大时正是这种情况
struct ViewRect {
    double dRow1 = 0.0, dCol1 = 0.0, dRow2 = 0.0, dCol2 = 0.0;
    double height() const { return dRow2 - dRow1; }
    double width() const { return dCol2 - dCol1; }
};

// 20260904 ZJH 适配：整幅图完整落进视图且居中，长边贴边、短边留白（保持像素不变形）
ViewRect fitRect(int nImgW, int nImgH, int nViewW, int nViewH);

// 20260904 ZJH 以图像点 (dAnchorRow, dAnchorCol) 为锚缩放：dFactor < 1 放大（可视矩形变小）。
// 锚点在缩放前后位于矩形内同一相对位置，也就是「鼠标指着的像素不动」。夹在 [1 像素, 8 倍图幅] 之间
ViewRect zoomRect(const ViewRect& part, double dFactor, double dAnchorRow, double dAnchorCol, int nImgW, int nImgH);

// 20260904 ZJH 平移：尺寸不变整体挪；限制到「图像至少一半还在视野里」，免得一甩就丢了图找不回来
ViewRect panRect(const ViewRect& part, double dDeltaRow, double dDeltaCol, int nImgW, int nImgH);

// 20260904 ZJH 控件像素坐标 → 图像坐标：按可视矩形在两个方向各自线性映射（视图被拉伸时两向比例不同）
void widgetToImage(const ViewRect& part, int nViewW, int nViewH, int nX, int nY, double* pRow, double* pCol);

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
