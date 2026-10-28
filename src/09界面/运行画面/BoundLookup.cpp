// 20260915 ZJH M8-T3 第三刀：见 BoundLookup.h 头注
#include "BoundLookup.h"
#include "I18n.h"   // 20260930 ZJH P6g：trTool（插件给的检查项名 / 单位按界面语言上屏）
#include "CheckItemRows.h"   // 20260928 ZJH ⑤b P3c：groupCheckItems / instanceTag——「最差」与检查项表同一种挑法

#include <algorithm>   // 20260928 ZJH ⑤b P3c：std::min / std::max
#include <cmath>
#include <limits>      // 20260928 ZJH ⑤b P3c：离限值的距离从无穷大比起
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

const abi::CheckItem* findCheckItem(const QVector<abi::CheckItem>& vec, const QString& strSource) {
    if (strSource.isEmpty()) return nullptr;
    for (const abi::CheckItem& ci : vec) if (ci.strSource == strSource) return &ci;
    for (const abi::CheckItem& ci : vec) if (ci.strName == strSource) return &ci;   // 显示名兜底
    return nullptr;
}

BoundGroup findBoundGroup(const QVector<abi::CheckItem>& vec, const QString& strSource) {
    BoundGroup g;
    const abi::CheckItem* pFirst = findCheckItem(vec, strSource);   // 定位口径与原来一样
    if (!pFirst) return g;
    g.bPerInstance = pFirst->nInstance >= 0;
    if (!g.bPerInstance) {
        g.vecItems << *pFirst;   // 不是逐个的：只有它自己
    } else {
        for (const abi::CheckItem& ci : vec) {   // 同节点、同来源、同名的逐个项（按显示名兜底时也不会把别的节点的同名项并进来）
            if (ci.nInstance >= 0 && ci.strNode == pFirst->strNode && ci.strSource == pFirst->strSource && ci.strName == pFirst->strName) g.vecItems << ci;
        }
    }
    // 显示哪一个：有不合格取最差的（与检查项表同一种挑法）；都合格取离限值最近的（离越近越要人看）
    const QVector<CheckItemGroup> vecGroups = groupCheckItems(g.vecItems, QString());
    g.nOk = vecGroups.isEmpty() ? 0 : vecGroups.first().nOk;
    g.nWarn = vecGroups.isEmpty() ? 0 : vecGroups.first().nWarn;   // 20260929 ZJH P5d：其中提示的个数
    if (!vecGroups.isEmpty() && vecGroups.first().nWorst >= 0) {
        g.nShow = vecGroups.first().nWorst;
        return g;
    }
    g.nShow = 0;
    double dBestMargin = std::numeric_limits<double>::infinity();   // 目前离限值最近的距离
    for (int i = 0; i < g.vecItems.size(); ++i) {
        const abi::CheckItem& ci = g.vecItems.at(i);
        double dMargin = std::numeric_limits<double>::infinity();   // 两侧都不限 = 无穷远
        if (!abi::CheckItem::unlimited(ci.dMin)) dMargin = std::min(dMargin, ci.dValue - ci.dMin);
        if (!abi::CheckItem::unlimited(ci.dMax)) dMargin = std::min(dMargin, ci.dMax - ci.dValue);
        if (dMargin < dBestMargin) {   // 严格小于：一样近取先出现的
            dBestMargin = dMargin;
            g.nShow = i;
        }
    }
    return g;
}

BoundLight boundLight(const BoundGroup& g, bool bNodeOk, int nNodeInstances) {
    if (g.vecItems.isEmpty()) return BoundLight::None;   // 这一轮没有这一项
    if (!g.bPerInstance) return itemLight(g.vecItems.first());   // 不是逐个的：看那一条（20260929 ZJH P5d：合格且标了提示是琥珀）
    const bool bAllOk = g.nOk == g.vecItems.size();                                    // 全组合格
    const bool bComplete = nNodeInstances < 0 || g.vecItems.size() >= nNodeInstances;   // 项数齐全
    if (!(bAllOk && bNodeOk && bComplete)) return BoundLight::Ng;
    return g.nWarn > 0 ? BoundLight::Warn : BoundLight::Ok;   // 20260929 ZJH P5d：全组合格且有提示 → 琥珀
}

// 20260929 ZJH P5d（表达式判定 裁定 P5-l / P5-o）：单项的灯——NG 压过提示；合格且标了提示是琥珀
BoundLight itemLight(const abi::CheckItem& ci) {
    if (!ci.bOk) return BoundLight::Ng;
    return ci.bWarn ? BoundLight::Warn : BoundLight::Ok;
}

QString boundCountText(const BoundGroup& g, int nNodeInstances) {
    if (!g.bPerInstance || g.vecItems.isEmpty()) return QString();
    const qsizetype nTotal = std::max<qsizetype>(g.vecItems.size(), nNodeInstances);   // 少出了项也算进分母
    return QCoreApplication::translate("quartz::ui::BoundLookup", "%1/%2 个").arg(g.nOk).arg(nTotal);
}

QString boundWorstSuffix(const BoundGroup& g) {
    if (!g.bPerInstance || g.vecItems.size() < 2 || g.nShow < 0) return QString();
    return QCoreApplication::translate("quartz::ui::BoundLookup", " · 最差 %1").arg(instanceTag(g.vecItems.at(g.nShow)));
}

QString formatBoundValue(const abi::CheckItem& ci) {
    if (std::isnan(ci.dValue)) return QStringLiteral("—");
    QString str = QString::number(ci.dValue, 'g', 6);
    if (!ci.strUnit.isEmpty()) str += QStringLiteral(" ") + trTool(ci.strUnit);   // 20260930 ZJH P6g：单位上屏译
    return str;
}

QString actionKey(BoundAction a) {
    switch (a) {
    case BoundAction::ToggleRun: return QStringLiteral("toggleRun");
    case BoundAction::NextFrame: return QStringLiteral("nextFrame");
    case BoundAction::AckAlarms: return QStringLiteral("ackAlarms");
    case BoundAction::GoldenPatrol: return QStringLiteral("goldenPatrol");   // 20261019 ZJH Q14b
    }
    return QString();
}

bool actionFromKey(const QString& strKey, BoundAction* pOut) {
    for (BoundAction a : allActions()) {
        if (actionKey(a) == strKey) { if (pOut) *pOut = a; return true; }
    }
    return false;
}

QString actionTitle(BoundAction a) {
    switch (a) {
    case BoundAction::ToggleRun: return QCoreApplication::translate("quartz::ui::BoundLookup", "启动 / 停止");
    case BoundAction::NextFrame: return QCoreApplication::translate("quartz::ui::BoundLookup", "下一帧");
    case BoundAction::AckAlarms: return QCoreApplication::translate("quartz::ui::BoundLookup", "确认全部报警");
    case BoundAction::GoldenPatrol: return QCoreApplication::translate("quartz::ui::BoundLookup", "金标巡检");   // 20261019 ZJH Q14b
    }
    return QString();
}

QVector<BoundAction> allActions() {
    return {BoundAction::ToggleRun, BoundAction::NextFrame, BoundAction::AckAlarms, BoundAction::GoldenPatrol};   // 20261019 ZJH Q14b：加金标巡检（属性面板的动作下拉按这个顺序列）
}

}
