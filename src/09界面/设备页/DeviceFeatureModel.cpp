#include "DeviceFeatureModel.h"

#include <QStringList>
#include <cmath>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

QVector<DeviceFeatureItem> deviceFeatureCatalog() {
    // 20260929 ZJH M9 C4b：先成像（现场最常调）、再结构（改了要重建相机）、最后传输；触发参数归「工位」页，不列
    return {
        {QStringLiteral("ExposureTime"), QCoreApplication::translate("quartz::ui::DeviceFeatureModel", "曝光时间（µs）")},
        {QStringLiteral("Gain"), QCoreApplication::translate("quartz::ui::DeviceFeatureModel", "增益")},
        {QStringLiteral("AcquisitionFrameRate"), QCoreApplication::translate("quartz::ui::DeviceFeatureModel", "采集帧率")},
        {QStringLiteral("PixelFormat"), QCoreApplication::translate("quartz::ui::DeviceFeatureModel", "像素格式")},
        {QStringLiteral("Width"), QCoreApplication::translate("quartz::ui::DeviceFeatureModel", "宽")},
        {QStringLiteral("Height"), QCoreApplication::translate("quartz::ui::DeviceFeatureModel", "高")},
        {QStringLiteral("OffsetX"), QCoreApplication::translate("quartz::ui::DeviceFeatureModel", "水平偏移")},
        {QStringLiteral("OffsetY"), QCoreApplication::translate("quartz::ui::DeviceFeatureModel", "垂直偏移")},
        {QStringLiteral("PacketSize"), QCoreApplication::translate("quartz::ui::DeviceFeatureModel", "网络包大小")},
    };
}

namespace {
// 20260929 ZJH 两个文本值算不算同一个值：都能读成数就按数比（"8000" 与 "8000.0"），否则按文本比
bool sameValue(const QString& a, const QString& b) {
    bool bA = false, bB = false;
    const double dA = a.toDouble(&bA);
    const double dB = b.toDouble(&bB);
    if (bA && bB) return std::fabs(dA - dB) <= 1e-9 * std::max(1.0, std::max(std::fabs(dA), std::fabs(dB)));
    return a == b;
}
}

FeatureEdits splitEdits(const QVector<DeviceFeatureRow>& rows, const QMap<QString, QString>& mapEdited) {
    FeatureEdits ed;
    for (const DeviceFeatureRow& row : rows) {
        const auto it = mapEdited.constFind(row.strKey);
        if (it == mapEdited.constEnd()) continue;                              // 这一行没填新值
        const bool bSamePlan = sameValue(it.value(), row.strPlanValue);
        const bool bSameCam = !row.bHasInfo || sameValue(it.value(), row.info.strValue);   // 相机没给描述：只跟方案比
        if (bSamePlan && bSameCam) continue;                                   // 与方案、相机都一样：等于没改
        (row.bStructural ? ed.vecStructural : ed.vecLive) << qMakePair(row.strKey, it.value());
    }
    return ed;
}

bool snapToInfo(const vision::FeatureInfo& info, QString* pValue, QString* pNote) {
    if (!pValue) return false;
    const QString strIn = pValue->trimmed();
    if (info.strType == QStringLiteral("int") || info.strType == QStringLiteral("float")) {
        bool bOk = false;
        double d = strIn.toDouble(&bOk);
        if (!bOk) { if (pNote) *pNote = QCoreApplication::translate("quartz::ui::DeviceFeatureModel", "「%1」不是数").arg(strIn); return false; }
        const double dIn = d;
        if (info.bHasRange) d = std::min(std::max(d, info.dMin), info.dMax);   // 钳进范围
        QString strOut;
        if (info.strType == QStringLiteral("int")) {
            if (info.dInc > 0.0) {                                             // 按步长取整（以下限为起点），取整后超上限就退一步
                const double dBase = info.bHasRange ? info.dMin : 0.0;
                d = dBase + std::round((d - dBase) / info.dInc) * info.dInc;
                if (info.bHasRange && d > info.dMax) d -= info.dInc;
            } else {
                d = std::round(d);
            }
            strOut = QString::number(static_cast<qlonglong>(std::llround(d)));
        } else {
            strOut = QString::number(d, 'g', 12);
        }
        const bool bMoved = std::fabs(d - dIn) > 1e-12 * std::max(1.0, std::fabs(dIn));   // 数值真被挪动了（只是写法不同不算）
        if (bMoved && pNote) *pNote = QCoreApplication::translate("quartz::ui::DeviceFeatureModel", "按相机允许的范围 / 步长改成 %1").arg(strOut);
        *pValue = strOut;
        return true;
    }
    if (info.strType == QStringLiteral("enum")) {
        if (!info.lstEntries.isEmpty() && !info.lstEntries.contains(strIn)) {
            if (pNote) *pNote = QCoreApplication::translate("quartz::ui::DeviceFeatureModel", "只能选：%1").arg(info.lstEntries.join(QStringLiteral(" / ")));
            return false;
        }
        *pValue = strIn;
        return true;
    }
    if (info.strType == QStringLiteral("bool")) {
        const QString s = strIn.toLower();
        if (s == QStringLiteral("true") || s == QStringLiteral("1") || s == QStringLiteral("on")) { *pValue = QStringLiteral("true"); return true; }
        if (s == QStringLiteral("false") || s == QStringLiteral("0") || s == QStringLiteral("off")) { *pValue = QStringLiteral("false"); return true; }
        if (pNote) *pNote = QCoreApplication::translate("quartz::ui::DeviceFeatureModel", "只能是 true / false");
        return false;
    }
    *pValue = strIn;   // 文本等其余类型原样
    return true;
}

FeatureEditPlan planFeatureEdit(const DeviceFeatureRow& row, const QString& strEdited) {
    FeatureEditPlan plan;
    plan.strValue = strEdited.trimmed();
    // ① 相机给了描述：先按描述吸附（与原「应用」同一个 snapToInfo）；吸附不了就是非法，不写
    if (row.bHasInfo && !snapToInfo(row.info, &plan.strValue, &plan.strNote)) {
        plan.kind = FeatureEditKind::Invalid;
        return plan;
    }
    // ② 与方案值、相机当前值都一样：没变（同 splitEdits；相机没给描述时只跟方案比）
    const bool bSamePlan = sameValue(plan.strValue, row.strPlanValue);
    const bool bSameCam = !row.bHasInfo || sameValue(plan.strValue, row.info.strValue);
    if (bSamePlan && bSameCam) {
        plan.kind = FeatureEditKind::NoChange;
        return plan;
    }
    // ③ 结构参数一律走重装（相机没开也一样：装上就按新值开）；即时参数相机开着就在线直写，没开只写方案
    if (row.bStructural) plan.kind = FeatureEditKind::Structural;
    else plan.kind = row.bHasInfo ? FeatureEditKind::Live : FeatureEditKind::PlanOnly;
    return plan;
}

}
