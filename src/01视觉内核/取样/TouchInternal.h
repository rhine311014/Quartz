#pragma once
// ============================================================================
// 20261021 ZJH Q16b 取样模块的内部件（设计 docs/superpowers/specs/2026-10-21-quartz-q16b-easytouch-design.md §1）。
// 只给 取样/ 下的三个 .cpp 用：TouchSample.cpp（Q5 三类与对外分派）、TouchObjects.cpp（斑点、三个匹配）、
// TouchReaders.cpp（一维码、二维码、OCR）。对外接口仍只有 TouchSample.h。
// 线程：同 TouchSample.h——无状态纯函数，HALCON 对象都是本次调用的局部量。
// ============================================================================
#include "TouchSample.h"   // TouchTool / TouchOptions / TouchProposal

#include <HalconCpp.h>
#include <QString>
#include <QVariantMap>
#include <QVector>

namespace quartz::vision::touch::detail {

// 20261021 ZJH 写失败原因的统一出口（eTool 记哪类，strWhy 说人话）
TouchProposal failedProposal(TouchTool eTool, const QString& strWhy);

// 20261021 ZJH Q16b 评审 B-13：读一个有限的数（读不出 / 非有限返回 dDefault；两个 .cpp 共用）
double numberOr(const QVariantMap& map, const QString& strKey, double dDefault);

// 20261021 ZJH 光标为中心、半宽 dHalf 的窗口（夹到图内）。img = reduce_domain 后的图——坐标仍是原图坐标，不用换算
struct DomainWindow {
    HalconCpp::HImage img;   // 定义域缩到窗口的图
    Hlong nR0 = 0;           // 窗口上边（含）
    Hlong nC0 = 0;           // 左边（含）
    Hlong nR1 = 0;           // 下边（含）
    Hlong nC1 = 0;           // 右边（含）
    Hlong nImgW = 0;         // 原图宽
    Hlong nImgH = 0;         // 原图高
};
// 20261021 ZJH 开窗。光标在图外或窗口小于 5 × 5 时返回假
bool domainWindow(const HalconCpp::HImage& img, double dRow, double dCol, double dHalf, DomainWindow* pOut);

// 20261021 ZJH 光标下的件（斑点 / 匹配共用，设计 §1.2「取件」）：窗内大津阈值 t 分两类（暗 = [0, t]、亮 = [t + 1, 255]），
// 取光标那一类里光标所在的连通域；它挨着窗边（光标停在背景上）时改取拾取半径内另一类最近的那个连通域
struct PickedObject {
    HalconCpp::HRegion hoRegion;    // 件（原图坐标）
    double dThreshold = 0.0;        // 大津阈值 t
    bool   bLight = false;          // 件属亮类（[t + 1, 255]）
    double dArea = 0.0;             // 面积（px²）
    double dRow1 = 0.0;             // 外接框上
    double dCol1 = 0.0;             // 外接框左
    double dRow2 = 0.0;             // 外接框下
    double dCol2 = 0.0;             // 外接框右
    double dMeanIn = 0.0;           // 件内灰度均值
    double dMeanRing = 0.0;         // 件外一圈灰度均值（动态阈值偏移用）
};
// 20261021 ZJH img8 = 8 位单通道图；dHalf = 窗口半宽；dPick = 拾取半径。返回假时 pWhy 写原因。
// Q16b 评审 A-1：件挨着窗边时把窗口放大四倍再取一次（件的图像像素尺寸不随缩放变，窗口受缩放上限所限，大件要靠这一次）
bool objectAt(const HalconCpp::HImage& img8, double dRow, double dCol, double dHalf, double dPick, PickedObject* pOut, QString* pWhy);

// 20261021 ZJH 区域轮廓转预览折线（每条轮廓一条；点数超过 nMaxPts 时等距抽稀；图像坐标 x = 列、y = 行）。
// Q16b 评审 A-10：区域可以不连通（读码的符号区域），逐条取，不对多条轮廓调单条的取点
QVector<abi::OverlayItem> regionOutlines(const HalconCpp::HRegion& hoRegion, int nMaxPts = 2000);
// 20261021 ZJH rect1 的预览框（四角闭合折线）
abi::OverlayItem rect1Outline(double dR1, double dC1, double dR2, double dC2);
// 20261021 ZJH rect1 参数值（r1 / c1 / r2 / c2）
QVariantMap rect1Map(double dR1, double dC1, double dR2, double dC2);
// 20261021 ZJH 外接框四周各扩 dMargin，夹到图内（0 … W−1 / H−1）
void expandRect1(double* pR1, double* pC1, double* pR2, double* pC2, double dMargin, Hlong nImgW, Hlong nImgH);
// 20261021 ZJH rect1 有效：四个值有限、r1 < r2、c1 < c2
bool rect1Valid(const QVariantMap& roi);

// ---- 斑点、三个匹配（TouchObjects.cpp）----
TouchProposal proposeBlob(const HalconCpp::HImage& img, double dRow, double dCol, const TouchOptions& opt);
TouchProposal proposeMatch(const HalconCpp::HImage& img, TouchTool eTool, double dRow, double dCol, const TouchOptions& opt);  // 20261031 ZJH 点一下给匹配工具出建议，eTool 区分三种匹配
// 20261021 ZJH 斑点放宽（Ctrl 单击，Q16-R2）：新建议叠在当前参数上取并集；明暗相反时返回失败（取舍 B-i）
TouchProposal widenBlob(const TouchProposal& p, const QVariantMap& curParams);
// 20261021 ZJH 斑点 / 匹配的预检（merged = 当前参数叠上建议；roi 空 = 核 merged 里的 ROI）
bool validateObjects(TouchTool eTool, const QVariantMap& roi, const QVariantMap& merged, QString* pWhy);

// ---- 一维码、二维码、OCR（TouchReaders.cpp）----
TouchProposal proposeBarCode(const HalconCpp::HImage& img, double dRow, double dCol, const TouchOptions& opt);
TouchProposal proposeDataCode(const HalconCpp::HImage& img, double dRow, double dCol, const TouchOptions& opt);  // 20261031 ZJH 点一下给二维码工具出建议
TouchProposal proposeOcr(const HalconCpp::HImage& img, double dRow, double dCol, const TouchOptions& opt);       // 20261031 ZJH 点一下给 OCR 工具出建议
bool validateReaders(TouchTool eTool, const QVariantMap& roi, const QVariantMap& merged, QString* pWhy);         // 20261031 ZJH 读码与 OCR 的预检，不过时写原因

// ---- 教颜色（TouchColor.cpp，20261021 ZJH Q16c-P2）----
// 20261021 ZJH img = 工具读的彩图（三通道，不取第一通道）；按 opt.mapCur 的 teachName 写 classes（同名替换）
TouchProposal proposeColor(const HalconCpp::HImage& img, double dRow, double dCol, const TouchOptions& opt);
TouchProposal widenColor(const TouchProposal& p, const QVariantMap& curParams);   // 20261021 ZJH Ctrl：并进同名类
bool validateColor(const QVariantMap& merged, QString* pWhy);                     // 20261021 ZJH classes 的 JSON 要认得

// 20261021 ZJH rect1 跟随基准的换算（读码 / OCR，取舍 B-g）：工具按 placeRect1Roi 把参考系的轴对齐框摆成旋转框；
// ToBase：这一帧的轴对齐框 → 参考系里能盖住它的轴对齐框（旋转系里的外接，再除以缩放）；FromBase：参考系 → 这一帧摆正后的外接框
QVariantMap rect1ToBase(const QVariantMap& roiImg, const HalconCpp::HHomMat2D& hoBase);
QVariantMap rect1FromBase(const QVariantMap& roiRef, const HalconCpp::HHomMat2D& hoBase);  // 20261031 ZJH 参考系的框换回这一帧摆正后的外接框

}   // namespace quartz::vision::touch::detail
