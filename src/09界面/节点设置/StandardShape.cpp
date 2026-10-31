// 20260919 ZJH 标准形状建模：见 StandardShape.h 头注
#include "StandardShape.h"

#include <QtGlobal>
#include <cmath>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

namespace {
// 20260919 ZJH 底色与图形色。给 30 / 220 而不是 0 / 255：理想的 0 与 255 在后续若接了预处理
// （拉满量程、伽马）会没有可动的余量，而现场从合成模型改成实拍模型时往往顺手留着那一串预处理
constexpr double kBackGray = 30.0;
constexpr double kShapeGray = 220.0;  // 20261031 ZJH 亮的那档灰度：亮图形暗底时画图形，暗图形亮底时作底色
// 图形外扩一圈再当模型框，比例与自动建议那边取同一个数（ModelSuggest.cpp 的 kPadFrac）
constexpr double kPadFrac = 0.05;
// 画布至少要比图形大这么多倍：图形贴着画布边时，外扩的那一圈会被钳掉，模型就少了半圈边界
constexpr double kCanvasFactor = 1.6;
}   // namespace

// 20261031 ZJH 可选形状的内部代号，界面按这个顺序填下拉
QStringList standardShapeKinds() {
    return {QStringLiteral("circle"), QStringLiteral("rect"), QStringLiteral("cross"), QStringLiteral("ring")};  // 20261031 ZJH 圆 / 方 / 十字 / 圆环
}

// 20261031 ZJH 形状代号转界面显示的中文名，认不出的代号按圆处理
QString standardShapeLabel(const QString& strKind) {
    if (strKind == QLatin1String("rect")) return QCoreApplication::translate("quartz::ui::StandardShape", "方");  // 20261031 ZJH 方
    if (strKind == QLatin1String("cross")) return QCoreApplication::translate("quartz::ui::StandardShape", "十字");  // 20261031 ZJH 十字
    if (strKind == QLatin1String("ring")) return QCoreApplication::translate("quartz::ui::StandardShape", "圆环");   // 20261031 ZJH 圆环
    return QCoreApplication::translate("quartz::ui::StandardShape", "圆");  // 20261031 ZJH 其余（含 circle）一律叫「圆」
}

// 20261031 ZJH 合成一张标准形状图：图形摆画布正中，回填合成图与外扩一圈的模型框，失败时写原因
bool renderStandardShape(const StandardShapeSpec& spec, int nWidth, int nHeight,
                         HalconCpp::HImage* pOut, QVariantMap* pRoi, QString* pErr) {
    if (!pOut || !pRoi) {  // 20261031 ZJH 输出指针缺一个就没法回填
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::StandardShape", "内部错误：输出指针为空");  // 20261031 ZJH 有错误输出就写明原因
        return false;      // 20261031 ZJH 内部错误，不合成
    }
    const double dSize = spec.dSize;  // 20261031 ZJH 图形外接尺寸（像素）
    if (dSize < 8.0) {                // 20261031 ZJH 图形太小时金字塔上建不出模型
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::StandardShape", "尺寸太小（%1 px）：小于 8 px 的图形建不出可用的模型").arg(qRound(dSize));  // 20261031 ZJH 说明尺寸太小及下限
        return false;                 // 20261031 ZJH 拒绝合成
    }
    try {  // 20261031 ZJH HALCON 算子出错会抛异常，下面统一接住
        // 20260919 ZJH 画布至少要装得下"图形 + 外扩的一圈 + 一点余量"。用户给的画布不够大就放大它，
        // 不报错——他填的是"我要多大的圆"，画布多大是我们该操心的事
        const Hlong nNeed = static_cast<Hlong>(std::ceil(dSize * kCanvasFactor));
        const Hlong nW = qMax<Hlong>(nNeed, nWidth > 0 ? nWidth : 0);  // 20261031 ZJH 画布宽：取够用的尺寸与用户给的较大者
        const Hlong nH = qMax<Hlong>(nNeed, nHeight > 0 ? nHeight : 0);  // 20261031 ZJH 画布高：同上

        HalconCpp::HImage img;  // 20261031 ZJH 合成用的画布图
        img.GenImageConst("byte", nW, nH);  // 20261031 ZJH 按画布尺寸生成单通道 8 位常量图
        img = img.ScaleImage(0.0, spec.bLightOnDark ? kBackGray : kShapeGray);  // 20261031 ZJH 乘 0 再加底色：整幅铺成底色灰度

        const double dCr = 0.5 * (static_cast<double>(nH) - 1.0);               // 20261031 ZJH 画布中心行坐标
        const double dCc = 0.5 * (static_cast<double>(nW) - 1.0);               // 20261031 ZJH 画布中心列坐标
        const double dHalf = 0.5 * dSize;  // 20261031 ZJH 外接尺寸的一半

        HalconCpp::HRegion reg;            // 20261031 ZJH 图形区域
        if (spec.strKind == QLatin1String("rect")) {  // 20261031 ZJH 方：边长 dSize 的正方形
            reg.GenRectangle1(dCr - dHalf, dCc - dHalf, dCr + dHalf, dCc + dHalf);  // 20261031 ZJH 以中心为准、左上到右下的轴对齐矩形
        } else if (spec.strKind == QLatin1String("cross")) {                        // 20261031 ZJH 十字：横竖两条矩形
            // 20260919 ZJH 十字 = 横竖两条矩形取并集。臂宽按比例给，钳到至少 2 px——
            // 一像素宽的臂在金字塔第二层就没了，建出来的模型只剩一个点
            const double dArm = qMax(2.0, 0.5 * dSize * qBound(0.05, spec.dArmRatio, 0.9));
            HalconCpp::HRegion hbar, vbar;  // 20261031 ZJH 横条与竖条
            hbar.GenRectangle1(dCr - dArm, dCc - dHalf, dCr + dArm, dCc + dHalf);  // 20261031 ZJH 横条：高 2 倍臂半宽、宽为全长
            vbar.GenRectangle1(dCr - dHalf, dCc - dArm, dCr + dHalf, dCc + dArm);  // 20261031 ZJH 竖条：宽 2 倍臂半宽、高为全长
            reg = hbar.Union2(vbar);        // 20261031 ZJH 两条取并集
        } else if (spec.strKind == QLatin1String("ring")) {                        // 20261031 ZJH 圆环：外圆减内圆
            // 20260919 ZJH 圆环 = 外圆减内圆。内径比例钳到 (0.05, 0.95)：比例到 1 就没有环了，
            // 到 0 就退化成实心圆——两头都是"用户其实该选别的形状"
            const double dInner = dHalf * qBound(0.05, spec.dInnerRatio, 0.95);
            HalconCpp::HRegion outer, inner;  // 20261031 ZJH 外圆与内圆
            outer.GenCircle(dCr, dCc, dHalf);  // 20261031 ZJH 外圆，半径为外接尺寸的一半
            inner.GenCircle(dCr, dCc, dInner);  // 20261031 ZJH 内圆，半径按比例算
            reg = outer.Difference(inner);      // 20261031 ZJH 外圆减内圆得到环
        } else {  // 20261031 ZJH 其余（含 circle）一律画圆
            reg.GenCircle(dCr, dCc, dHalf);     // 20261031 ZJH 圆，直径为外接尺寸
        }

        *pOut = img.PaintRegion(reg, spec.bLightOnDark ? kShapeGray : kBackGray, HalconCpp::HTuple("fill"));  // 20261031 ZJH 把图形区域按图形灰度填进画布，作为输出图

        // 模型框 = 图形外接框再外扩一圈，并钳进画布
        const double dPad = kPadFrac * dSize;  // 20261031 ZJH 外扩的那一圈宽度（像素）
        const double dR1 = qBound(0.0, dCr - dHalf - dPad, static_cast<double>(nH - 1));  // 20261031 ZJH 模型框上沿，钳进画布
        const double dR2 = qBound(0.0, dCr + dHalf + dPad, static_cast<double>(nH - 1));  // 20261031 ZJH 模型框下沿，钳进画布
        const double dC1 = qBound(0.0, dCc - dHalf - dPad, static_cast<double>(nW - 1));  // 20261031 ZJH 模型框左沿，钳进画布
        const double dC2 = qBound(0.0, dCc + dHalf + dPad, static_cast<double>(nW - 1));  // 20261031 ZJH 模型框右沿，钳进画布
        // 20261031 ZJH 回填模型框，键名与矩形 ROI 参数一致：左上行列、右下行列
        *pRoi = QVariantMap{{QStringLiteral("r1"), dR1}, {QStringLiteral("c1"), dC1},
                            {QStringLiteral("r2"), dR2}, {QStringLiteral("c2"), dC2}};
        return true;  // 20261031 ZJH 合成成功
    } catch (HalconCpp::HException& e) {  // 20261031 ZJH HALCON 算子失败
        if (pErr) *pErr = QString::fromUtf8(e.ErrorMessage().Text());  // 20261031 ZJH 有错误输出就带上 HALCON 的错误文字
        return false;  // 20261031 ZJH 合成失败
    }
}

}   // namespace quartz::ui
