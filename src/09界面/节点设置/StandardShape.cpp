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
constexpr double kShapeGray = 220.0;
// 图形外扩一圈再当模型框，比例与自动建议那边取同一个数（ModelSuggest.cpp 的 kPadFrac）
constexpr double kPadFrac = 0.05;
// 画布至少要比图形大这么多倍：图形贴着画布边时，外扩的那一圈会被钳掉，模型就少了半圈边界
constexpr double kCanvasFactor = 1.6;
}   // namespace

QStringList standardShapeKinds() {
    return {QStringLiteral("circle"), QStringLiteral("rect"), QStringLiteral("cross"), QStringLiteral("ring")};
}

QString standardShapeLabel(const QString& strKind) {
    if (strKind == QLatin1String("rect")) return QCoreApplication::translate("quartz::ui::StandardShape", "方");
    if (strKind == QLatin1String("cross")) return QCoreApplication::translate("quartz::ui::StandardShape", "十字");
    if (strKind == QLatin1String("ring")) return QCoreApplication::translate("quartz::ui::StandardShape", "圆环");
    return QCoreApplication::translate("quartz::ui::StandardShape", "圆");
}

bool renderStandardShape(const StandardShapeSpec& spec, int nWidth, int nHeight,
                         HalconCpp::HImage* pOut, QVariantMap* pRoi, QString* pErr) {
    if (!pOut || !pRoi) {
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::StandardShape", "内部错误：输出指针为空");
        return false;
    }
    const double dSize = spec.dSize;
    if (dSize < 8.0) {
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::StandardShape", "尺寸太小（%1 px）：小于 8 px 的图形建不出可用的模型").arg(qRound(dSize));
        return false;
    }
    try {
        // 20260919 ZJH 画布至少要装得下"图形 + 外扩的一圈 + 一点余量"。用户给的画布不够大就放大它，
        // 不报错——他填的是"我要多大的圆"，画布多大是我们该操心的事
        const Hlong nNeed = static_cast<Hlong>(std::ceil(dSize * kCanvasFactor));
        const Hlong nW = qMax<Hlong>(nNeed, nWidth > 0 ? nWidth : 0);
        const Hlong nH = qMax<Hlong>(nNeed, nHeight > 0 ? nHeight : 0);

        HalconCpp::HImage img;
        img.GenImageConst("byte", nW, nH);
        img = img.ScaleImage(0.0, spec.bLightOnDark ? kBackGray : kShapeGray);

        const double dCr = 0.5 * (static_cast<double>(nH) - 1.0);
        const double dCc = 0.5 * (static_cast<double>(nW) - 1.0);
        const double dHalf = 0.5 * dSize;

        HalconCpp::HRegion reg;
        if (spec.strKind == QLatin1String("rect")) {
            reg.GenRectangle1(dCr - dHalf, dCc - dHalf, dCr + dHalf, dCc + dHalf);
        } else if (spec.strKind == QLatin1String("cross")) {
            // 20260919 ZJH 十字 = 横竖两条矩形取并集。臂宽按比例给，钳到至少 2 px——
            // 一像素宽的臂在金字塔第二层就没了，建出来的模型只剩一个点
            const double dArm = qMax(2.0, 0.5 * dSize * qBound(0.05, spec.dArmRatio, 0.9));
            HalconCpp::HRegion hbar, vbar;
            hbar.GenRectangle1(dCr - dArm, dCc - dHalf, dCr + dArm, dCc + dHalf);
            vbar.GenRectangle1(dCr - dHalf, dCc - dArm, dCr + dHalf, dCc + dArm);
            reg = hbar.Union2(vbar);
        } else if (spec.strKind == QLatin1String("ring")) {
            // 20260919 ZJH 圆环 = 外圆减内圆。内径比例钳到 (0.05, 0.95)：比例到 1 就没有环了，
            // 到 0 就退化成实心圆——两头都是"用户其实该选别的形状"
            const double dInner = dHalf * qBound(0.05, spec.dInnerRatio, 0.95);
            HalconCpp::HRegion outer, inner;
            outer.GenCircle(dCr, dCc, dHalf);
            inner.GenCircle(dCr, dCc, dInner);
            reg = outer.Difference(inner);
        } else {
            reg.GenCircle(dCr, dCc, dHalf);
        }

        *pOut = img.PaintRegion(reg, spec.bLightOnDark ? kShapeGray : kBackGray, HalconCpp::HTuple("fill"));

        // 模型框 = 图形外接框再外扩一圈，并钳进画布
        const double dPad = kPadFrac * dSize;
        const double dR1 = qBound(0.0, dCr - dHalf - dPad, static_cast<double>(nH - 1));
        const double dR2 = qBound(0.0, dCr + dHalf + dPad, static_cast<double>(nH - 1));
        const double dC1 = qBound(0.0, dCc - dHalf - dPad, static_cast<double>(nW - 1));
        const double dC2 = qBound(0.0, dCc + dHalf + dPad, static_cast<double>(nW - 1));
        *pRoi = QVariantMap{{QStringLiteral("r1"), dR1}, {QStringLiteral("c1"), dC1},
                            {QStringLiteral("r2"), dR2}, {QStringLiteral("c2"), dC2}};
        return true;
    } catch (HalconCpp::HException& e) {
        if (pErr) *pErr = QString::fromUtf8(e.ErrorMessage().Text());
        return false;
    }
}

}   // namespace quartz::ui
