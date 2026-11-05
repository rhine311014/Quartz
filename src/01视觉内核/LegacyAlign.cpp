// 20261102 ZJH 第 3 刀 老方案里的 BV 对位配置段（align）装载时拿掉（见头文件）
#include "LegacyAlign.h"
#include "Audit.h"    // 20261102 ZJH 拿掉了就记审计（照旧中文）
#include "Logger.h"   // 20261102 ZJH 拿掉了记一条日志（现场追查）

#include <QCoreApplication>   // translate：告警文字过翻译
#include <QJsonArray>
#include <QJsonValue>

namespace quartz::vision {

// 20261102 ZJH 对位配置段里点名的拍照位置工位（见头文件）
QStringList legacyAlignPositionStations(const QJsonObject& align) {
    QStringList lst;   // 20261102 ZJH 交回（按出现顺序、去重）
    // 20261102 ZJH 逐个 BV 工位（workstations 不是数组时 toArray 得空数组，一个都不读）
    for (const QJsonValue& vWs : align.value(QStringLiteral("workstations")).toArray()) {
        // 20261102 ZJH 它的拍照位置（BV 工位不是对象、没有 positions 时读出空数组）
        for (const QJsonValue& vPos : vWs.toObject().value(QStringLiteral("positions")).toArray()) {
            const QString strStation = vPos.toObject().value(QStringLiteral("station")).toString().trimmed();   // 20261102 ZJH 做这个位置的工位名
            if (strStation.isEmpty() || lst.contains(strStation)) continue;   // 20261102 ZJH 空名不收；几个位置共用一个工位时只收一次
            lst << strStation;   // 20261102 ZJH 收下
        }
    }
    return lst;   // 20261102 ZJH 交回
}

// 20261102 ZJH 整份方案就地拿掉 align 段（见头文件）
bool upgradeLegacyAlignSection(Solution* pSol, QStringList* pWarn) {
    if (!pSol) return false;   // 20261102 ZJH 防御
    const QString strKey = QLatin1String(kLegacyAlignKey);   // 20261102 ZJH 段的键
    if (!pSol->extra.contains(strKey)) return false;          // 20261102 ZJH 没有这个段：不置脏、不告警
    const QJsonObject align = pSol->extra.value(strKey).toObject();   // 20261102 ZJH 段本体（不是对象时得空对象：照样拿掉，只是点不出工位）
    QStringList lstNamed;   // 20261102 ZJH 段里点名、此刻还在方案里的拍照位置工位
    for (const QString& strStation : legacyAlignPositionStations(align)) {   // 20261102 ZJH 逐个点名的工位
        if (pSol->station(strStation)) lstNamed << strStation;               // 20261102 ZJH 还在才点名（早删了的不提，免得让人去找不存在的工位）
    }
    pSol->extra.remove(strKey);   // 20261102 ZJH 拿掉：toJson 不再写出它
    pSol->markDirty();            // 20261102 ZJH 置脏：下次存盘把方案 / 流程文件里的段去掉
    // 20261102 ZJH 调用方不要告警 = 只为比对读盘：不记审计、不写日志（同 upgradeLegacyLocateNodes）——否则存盘之前每比对一次就多记一条
    if (!pWarn) return true;
    const QString strList = lstNamed.join(QStringLiteral("、"));   // 20261102 ZJH 点名（审计、日志照旧中文）  // i18n: skip
    // 20261102 ZJH 审计：改前写段与点名的工位，改后「无」
    const QString strFrom = lstNamed.isEmpty() ? QStringLiteral("align 段") : QStringLiteral("align 段（拍照位置工位 %1）").arg(strList);   // i18n: skip（审计照旧中文）
    foundation::Audit::record(QStringLiteral("BV 对位配置删除"), strFrom, QStringLiteral("无"));   // i18n: skip（审计照旧中文）
    // 20261102 ZJH 日志：点名没人触发的工位（现场追查「这个工位怎么不出结果了」）
    const QString strLog = lstNamed.isEmpty() ? QStringLiteral("BV 对位配置（align 段）去掉了")   // i18n: skip（日志）
                                              : QStringLiteral("BV 对位配置（align 段）去掉了，拍照位置工位 %1 没有谁再触发").arg(strList);   // i18n: skip（日志）
    QZ_LOGW("配方", strLog);
    // 20261102 ZJH 告警只一句：说段去掉了；有还在的拍照位置工位就点名、说怎么处理
    if (lstNamed.isEmpty()) {   // 20261102 ZJH 没有可点名的工位（段里没列、或列的都已经不在了）
        *pWarn << QCoreApplication::translate("LegacyAlign", "BV 对位已删：方案里的对位配置（align 段）去掉了，存盘后文件里就没有了");
    } else {                    // 20261102 ZJH 有：逐个点名
        *pWarn << QCoreApplication::translate("LegacyAlign", "BV 对位已删：方案里的对位配置（align 段）去掉了；它请来拍照的位置工位 %1 现在是普通工位，没有谁再触发它们——用不着就删掉")
                      .arg(lstNamed.join(QCoreApplication::translate("LegacyAlign", "、")));
    }
    return true;   // 20261102 ZJH 拿掉了
}

}  // namespace quartz::vision
