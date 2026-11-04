// 20261104 ZJH P3c 卡尺工具页上的标题行与读数说明（见头文件）
#include "CaliperWaveText.h"

#include <QCoreApplication>   // 20261104 ZJH 纯函数没有 tr：一律 translate
#include <QStringList>

namespace quartz::ui {

namespace {
// 20261104 ZJH 参数里的一个数写成短文字（6 位有效数字：1 → 「1」、1.5 → 「1.5」、25.34 → 「25.34」）
QString numText(const abi::ParamSet& params, const char* szKey) {
    return QString::number(params.value(QLatin1String(szKey)).toDouble(), 'g', 6);   // 20261104 ZJH 没写按 0（调用方已补齐规格缺省）
}
}  // namespace

// 20261104 ZJH ① 标题行：各段用「 · 」接起来
QString caliperWaveTitle(const CaliperTitleIn& in) {
    QStringList lst;   // 20261104 ZJH 各段
    // 20261104 ZJH 工具名（逐个检测带「#第几个」，同原来顶上那一行）
    lst << (in.nInst >= 0 ? QStringLiteral("%1 · #%2").arg(in.strNode).arg(in.nInst + 1) : in.strNode);   // i18n: skip（名字与序号）
    const bool bAuto = in.params.value(QStringLiteral("method")).toString() == QLatin1String("auto");   // 20261104 ZJH 自动档
    if (bAuto) {   // 20261104 ZJH 自动档：尺度自己挑，只有信噪比门槛可调
        lst << QCoreApplication::translate("quartz::ui::CaliperWaveText", "自动找边");
        lst << QCoreApplication::translate("quartz::ui::CaliperWaveText", "信噪比门槛 %1").arg(numText(in.params, "minSnr"));
    } else {       // 20261104 ZJH 阈值档：平滑 σ 与边幅值阈值
        lst << QCoreApplication::translate("quartz::ui::CaliperWaveText", "阈值找边");
        lst << QCoreApplication::translate("quartz::ui::CaliperWaveText", "平滑 σ=%1").arg(numText(in.params, "sigma"));
        lst << QCoreApplication::translate("quartz::ui::CaliperWaveText", "阈值 %1").arg(numText(in.params, "threshold"));
    }
    // 20261104 ZJH 量到的值：单边找位量的是边位置、边对量宽量的是宽度（同检查项的名字）
    const bool bPos = in.params.value(QStringLiteral("mode")).toString() == QLatin1String("pos");   // 20261104 ZJH 单边找位
    const QString strWhat = bPos ? QCoreApplication::translate("quartz::ui::CaliperWaveText", "边位置")
                                 : QCoreApplication::translate("quartz::ui::CaliperWaveText", "宽度");
    const QString strValue = in.strValue.trimmed();   // 20261104 ZJH 量到的值
    if (!strValue.isEmpty() && strValue != QStringLiteral("—")) {   // i18n: skip（占位横线）——量到了
        QString strShown = strWhat + QLatin1Char(' ') + strValue;                       // 20261104 ZJH 「边位置 -10.5」
        if (!in.strUnit.trimmed().isEmpty()) strShown += QLatin1Char(' ') + in.strUnit.trimmed();   // 20261104 ZJH 带单位「 px」
        lst << strShown;   // 20261104 ZJH 收下
    } else {               // 20261104 ZJH 没量到：原因第一行（卡尺的错误串自己就以「量不到边…」开头）；没写原因只说没量到
        const QString strFirst = in.strWhy.section(QLatin1Char('\n'), 0, 0).trimmed();   // 20261104 ZJH 第一行
        lst << (strFirst.isEmpty() ? QCoreApplication::translate("quartz::ui::CaliperWaveText", "没量到") : strFirst);
    }
    return lst.join(QStringLiteral(" · "));   // i18n: skip（分隔符）
}

// 20261104 ZJH 能选的峰的个数
int caliperSelectableEdges(const QVariantMap& mapWave) {
    if (!mapWave.contains(QStringLiteral("peaks"))) return -1;   // 20261104 ZJH 没有波形（空 / 只有一句提示）
    int nSel = 0;   // 20261104 ZJH 个数
    for (const QVariant& v : mapWave.value(QStringLiteral("peaks")).toList()) {   // 20261104 ZJH 逐个峰
        if (v.toMap().value(QStringLiteral("sel")).toBool()) ++nSel;              // 20261104 ZJH 能选的才数
    }
    return nSel;   // 20261104 ZJH 交回
}

// 20261104 ZJH ② 图下读数末尾的两项说明
QVector<WsReadoutNote> caliperReadoutNotes(int nSelectable, const QString& strFollowBase) {
    WsReadoutNote edges;   // 20261104 ZJH 可选的边几条
    edges.strId = QStringLiteral("edges");                                                        // i18n: skip（标识）
    edges.strValue = nSelectable < 0 ? QStringLiteral("—") : QString::number(nSelectable);        // i18n: skip（占位横线 / 个数）——没有波形写「—」
    edges.strCaption = QCoreApplication::translate("quartz::ui::CaliperWaveText", "可选的边");
    edges.strTip = QCoreApplication::translate("quartz::ui::CaliperWaveText", "波形上能选的峰（实心三角）有几个；单边找位时单击一个 = 改测那一条并锁定");
    WsReadoutNote follow;  // 20261104 ZJH 位置跟着谁走
    follow.strId = QStringLiteral("follow");                                                      // i18n: skip（标识）
    follow.strCaption = QCoreApplication::translate("quartz::ui::CaliperWaveText", "位置");
    if (strFollowBase.isEmpty()) {   // 20261104 ZJH 上游没有发基准的：框固定在图上
        follow.strValue = QCoreApplication::translate("quartz::ui::CaliperWaveText", "不跟随");
        follow.strTip = QCoreApplication::translate("quartz::ui::CaliperWaveText", "框固定在图上：上游没有发基准的定位工具（轮廓匹配等）");
    } else {                         // 20261104 ZJH 同标题条「跟随：X」的口径
        follow.strValue = QCoreApplication::translate("quartz::ui::CaliperWaveText", "跟随：%1").arg(strFollowBase);
        follow.strTip = QCoreApplication::translate("quartz::ui::CaliperWaveText", "这个工具的框跟着「%1」找到的位置走").arg(strFollowBase);
    }
    return {edges, follow};   // 20261104 ZJH 先边数、后跟随（同原型）
}

}  // namespace quartz::ui
