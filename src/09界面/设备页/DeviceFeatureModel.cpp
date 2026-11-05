#include "DeviceFeatureModel.h"

#include <QStringList>
#include <cmath>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

// 20261031 ZJH 设备页参数表要列的参数清单，键是相机插件认的语义名，值是界面中文名
QVector<DeviceFeatureItem> deviceFeatureCatalog() {
    // 20260929 ZJH M9 C4b：先成像（现场最常调）、再结构（改了要重建相机）、最后传输；触发参数归「工位」页，不列
    return {
        {QStringLiteral("ExposureTime"), QCoreApplication::translate("quartz::ui::DeviceFeatureModel", "曝光时间（µs）")},  // 20261031 ZJH 成像参数，现场最常调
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
    bool bA = false, bB = false;  // 20261031 ZJH 两个值能否读成数
    const double dA = a.toDouble(&bA);  // 20261031 ZJH a 按数读
    const double dB = b.toDouble(&bB);  // 20261031 ZJH b 按数读
    if (bA && bB) return std::fabs(dA - dB) <= 1e-9 * std::max(1.0, std::max(std::fabs(dA), std::fabs(dB)));  // 20261031 ZJH 都是数：按相对误差比，容忍浮点写法差异
    return a == b;                      // 20261031 ZJH 不全是数：按文本逐字比
}
}

// 20261031 ZJH 逐行看用户有没有填新值，把真改了的按即时 / 结构分进两组
FeatureEdits splitEdits(const QVector<DeviceFeatureRow>& rows, const QMap<QString, QString>& mapEdited) {
    FeatureEdits ed;  // 20261031 ZJH 分好组的结果
    for (const DeviceFeatureRow& row : rows) {  // 20261031 ZJH 按参数表顺序逐行看，保持界面顺序
        const auto it = mapEdited.constFind(row.strKey);                       // 20261031 ZJH 找这一行有没有新值
        if (it == mapEdited.constEnd()) continue;                              // 这一行没填新值
        const bool bSamePlan = sameValue(it.value(), row.strPlanValue);                    // 20261031 ZJH 新值与方案值是否相同
        const bool bSameCam = !row.bHasInfo || sameValue(it.value(), row.info.strValue);   // 相机没给描述：只跟方案比
        if (bSamePlan && bSameCam) continue;                                   // 与方案、相机都一样：等于没改
        (row.bStructural ? ed.vecStructural : ed.vecLive) << qMakePair(row.strKey, it.value());  // 20261031 ZJH 结构参数进重建组，其余进即时组
    }
    return ed;  // 20261031 ZJH 返回分好的两组
}

// 20261031 ZJH 按相机给的描述把 pValue 吸附成合法值，pNote 说明改了什么或为什么拒绝
bool snapToInfo(const vision::FeatureInfo& info, QString* pValue, QString* pNote) {
    if (!pValue) return false;  // 20261031 ZJH 没有输出位置，无从吸附
    const QString strIn = pValue->trimmed();  // 20261031 ZJH 去掉首尾空白再判
    if (info.strType == QStringLiteral("int") || info.strType == QStringLiteral("float")) {  // 20261031 ZJH 整数与浮点按数处理
        bool bOk = false;                     // 20261031 ZJH 能否读成数
        double d = strIn.toDouble(&bOk);      // 20261031 ZJH 输入读成的数，后面就地钳位取整
        if (!bOk) { if (pNote) *pNote = QCoreApplication::translate("quartz::ui::DeviceFeatureModel", "「%1」不是数").arg(strIn); return false; }  // 20261031 ZJH 读不成数：说明原因并判非法
        const double dIn = d;                 // 20261031 ZJH 留下原值，后面判是否被挪动
        if (info.bHasRange) d = std::min(std::max(d, info.dMin), info.dMax);   // 钳进范围
        QString strOut;                       // 20261031 ZJH 吸附后的文本
        if (info.strType == QStringLiteral("int")) {  // 20261031 ZJH 整数：要按步长取整
            if (info.dInc > 0.0) {                                             // 按步长取整（以下限为起点），取整后超上限就退一步
                const double dBase = info.bHasRange ? info.dMin : 0.0;         // 20261031 ZJH 步长起点：有范围用下限，否则从 0 起
                d = dBase + std::round((d - dBase) / info.dInc) * info.dInc;   // 20261031 ZJH 就近取到步长格点
                if (info.bHasRange && d > info.dMax) d -= info.dInc;           // 20261031 ZJH 取整后越过上限就退回一格
            } else {  // 20261031 ZJH 相机没给步长：直接四舍五入成整数
                d = std::round(d);  // 20261031 ZJH 无步长时就近取整
            }
            strOut = QString::number(static_cast<qlonglong>(std::llround(d)));  // 20261031 ZJH 整数按无小数的写法输出
        } else {                    // 20261031 ZJH 浮点：只钳范围不取整
            strOut = QString::number(d, 'g', 12);  // 20261031 ZJH 浮点保留 12 位有效数字
        }
        const bool bMoved = std::fabs(d - dIn) > 1e-12 * std::max(1.0, std::fabs(dIn));   // 数值真被挪动了（只是写法不同不算）
        if (bMoved && pNote) *pNote = QCoreApplication::translate("quartz::ui::DeviceFeatureModel", "按相机允许的范围 / 步长改成 %1").arg(strOut);  // 20261031 ZJH 值被挪了才写说明
        *pValue = strOut;  // 20261031 ZJH 写回吸附后的值
        return true;       // 20261031 ZJH 合法
    }
    if (info.strType == QStringLiteral("enum")) {  // 20261031 ZJH 枚举：必须是相机列出的一项
        if (!info.lstEntries.isEmpty() && !info.lstEntries.contains(strIn)) {  // 20261031 ZJH 枚举表非空且不含输入：非法
            if (pNote) *pNote = QCoreApplication::translate("quartz::ui::DeviceFeatureModel", "只能选：%1").arg(info.lstEntries.join(QStringLiteral(" / ")));  // 20261031 ZJH 说明可选的几项
            return false;  // 20261031 ZJH 不在枚举里：非法
        }
        *pValue = strIn;   // 20261031 ZJH 是枚举项：原样写回去掉空白后的值
        return true;       // 20261031 ZJH 合法
    }
    if (info.strType == QStringLiteral("bool")) {  // 20261031 ZJH 布尔：规范成 true / false
        const QString s = strIn.toLower();         // 20261031 ZJH 统一小写再比
        if (s == QStringLiteral("true") || s == QStringLiteral("1") || s == QStringLiteral("on")) { *pValue = QStringLiteral("true"); return true; }  // 20261031 ZJH 真值的几种写法规范成 true
        if (s == QStringLiteral("false") || s == QStringLiteral("0") || s == QStringLiteral("off")) { *pValue = QStringLiteral("false"); return true; }  // 20261031 ZJH 假值的几种写法规范成 false
        if (pNote) *pNote = QCoreApplication::translate("quartz::ui::DeviceFeatureModel", "只能是 true / false");  // 20261031 ZJH 都不是：说明只能填 true / false
        return false;  // 20261031 ZJH 布尔读不出：非法
    }
    *pValue = strIn;   // 文本等其余类型原样
    return true;       // 20261031 ZJH 其余类型都算合法
}

// 20261031 ZJH 一格新值该怎么生效：先吸附，再比方案与相机当前值，最后按参数种类分流
FeatureEditPlan planFeatureEdit(const DeviceFeatureRow& row, const QString& strEdited) {
    FeatureEditPlan plan;  // 20261031 ZJH 结论，缺省是不写
    plan.strValue = strEdited.trimmed();  // 20261031 ZJH 先拿去掉空白的输入，后面可能被吸附改写
    // ① 相机给了描述：先按描述吸附（与原「应用」同一个 snapToInfo）；吸附不了就是非法，不写
    if (row.bHasInfo && !snapToInfo(row.info, &plan.strValue, &plan.strNote)) {
        plan.kind = FeatureEditKind::Invalid;  // 20261031 ZJH 吸附不了：标成非法
        return plan;  // 20261031 ZJH 返回非法结论，strNote 里有原因
    }
    // ② 与方案值、相机当前值都一样：没变（同 splitEdits；相机没给描述时只跟方案比）
    const bool bSamePlan = sameValue(plan.strValue, row.strPlanValue);
    const bool bSameCam = !row.bHasInfo || sameValue(plan.strValue, row.info.strValue);  // 20261031 ZJH 与相机当前值是否相同，相机没给描述就算相同
    if (bSamePlan && bSameCam) {  // 20261031 ZJH 两边都一样：等于没改
        plan.kind = FeatureEditKind::NoChange;  // 20261031 ZJH 标成不写
        return plan;              // 20261031 ZJH 返回不写的结论
    }
    // ③ 结构参数一律走重装（相机没开也一样：装上就按新值开）；即时参数相机开着就在线直写，没开只写方案
    if (row.bStructural) plan.kind = FeatureEditKind::Structural;
    else plan.kind = row.bHasInfo ? FeatureEditKind::Live : FeatureEditKind::PlanOnly;  // 20261031 ZJH 即时参数：相机给了描述就在线写，否则只写方案
    return plan;  // 20261031 ZJH 返回生效方式与要写的值
}

}
