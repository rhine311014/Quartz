// 20260915 ZJH M8-T3 第三刀：见 BoundLookup.h 头注
#include "BoundLookup.h"
#include "I18n.h"   // 20260930 ZJH P6g：trTool（插件给的检查项名 / 单位按界面语言上屏）
#include "CheckItemRows.h"   // 20260928 ZJH ⑤b P3c：groupCheckItems / instanceTag——「最差」与检查项表同一种挑法

#include <algorithm>   // 20260928 ZJH ⑤b P3c：std::min / std::max
#include <cmath>
#include <limits>      // 20260928 ZJH ⑤b P3c：离限值的距离从无穷大比起
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

// 20261031 ZJH 按来源键找检查项，找不到再按显示名找，都没有返回空
const abi::CheckItem* findCheckItem(const QVector<abi::CheckItem>& vec, const QString& strSource) {
    if (strSource.isEmpty()) return nullptr;  // 20261031 ZJH 没绑来源：无从找
    for (const abi::CheckItem& ci : vec) if (ci.strSource == strSource) return &ci;  // 20261031 ZJH 先按来源键精确找
    for (const abi::CheckItem& ci : vec) if (ci.strName == strSource) return &ci;   // 显示名兜底
    return nullptr;  // 20261031 ZJH 两种都没找到
}

// 20261031 ZJH 按来源键定位第一条，再收齐同组逐个项，挑出数值面板该显示的一个
BoundGroup findBoundGroup(const QVector<abi::CheckItem>& vec, const QString& strSource) {
    BoundGroup g;  // 20261031 ZJH 结果，缺省空组
    const abi::CheckItem* pFirst = findCheckItem(vec, strSource);   // 定位口径与原来一样
    if (!pFirst) return g;       // 20261031 ZJH 一条都没找到：空组
    g.bPerInstance = pFirst->nInstance >= 0;                        // 20261031 ZJH 第一条带序号就是逐个检测的
    if (!g.bPerInstance) {       // 20261031 ZJH 不是逐个的
        g.vecItems << *pFirst;   // 不是逐个的：只有它自己
    } else {                     // 20261031 ZJH 逐个的：收齐同组各个
        for (const abi::CheckItem& ci : vec) {   // 同节点、同来源、同名的逐个项（按显示名兜底时也不会把别的节点的同名项并进来）
            if (ci.nInstance >= 0 && ci.strNode == pFirst->strNode && ci.strSource == pFirst->strSource && ci.strName == pFirst->strName) g.vecItems << ci;  // 20261031 ZJH 同节点、同来源、同名且带序号才并进来
        }
    }
    // 显示哪一个：有不合格取最差的（与检查项表同一种挑法）；都合格取离限值最近的（离越近越要人看）
    const QVector<CheckItemGroup> vecGroups = groupCheckItems(g.vecItems, QString());
    g.nOk = vecGroups.isEmpty() ? 0 : vecGroups.first().nOk;       // 20261031 ZJH 组里合格的个数
    g.nWarn = vecGroups.isEmpty() ? 0 : vecGroups.first().nWarn;   // 20260929 ZJH P5d：其中提示的个数
    if (!vecGroups.isEmpty() && vecGroups.first().nWorst >= 0) {   // 20261031 ZJH 有不合格或缺值：显示最差的那一个
        g.nShow = vecGroups.first().nWorst;                        // 20261031 ZJH 最差项在组内的下标
        return g;  // 20261031 ZJH 交回
    }
    g.nShow = 0;   // 20261031 ZJH 都合格：先假定第一个，下面找离限值最近的
    double dBestMargin = std::numeric_limits<double>::infinity();   // 目前离限值最近的距离
    for (int i = 0; i < g.vecItems.size(); ++i) {                   // 20261031 ZJH 逐个比离限值的距离
        const abi::CheckItem& ci = g.vecItems.at(i);                // 20261031 ZJH 组里第 i 个
        double dMargin = std::numeric_limits<double>::infinity();   // 两侧都不限 = 无穷远
        if (!abi::CheckItem::unlimited(ci.dMin)) dMargin = std::min(dMargin, ci.dValue - ci.dMin);  // 20261031 ZJH 有下限：算到下限的距离
        if (!abi::CheckItem::unlimited(ci.dMax)) dMargin = std::min(dMargin, ci.dMax - ci.dValue);  // 20261031 ZJH 有上限：算到上限的距离，取两侧较小者
        if (dMargin < dBestMargin) {   // 严格小于：一样近取先出现的
            dBestMargin = dMargin;     // 20261031 ZJH 记下更近的距离
            g.nShow = i;               // 20261031 ZJH 改显示这一个
        }
    }
    return g;  // 20261031 ZJH 交回组与显示下标
}

// 20261031 ZJH 指示灯颜色：空组灭，单项看自身，逐个的要全合格、节点没出错且项数齐全
BoundLight boundLight(const BoundGroup& g, bool bNodeOk, int nNodeInstances) {
    if (g.vecItems.isEmpty()) return BoundLight::None;   // 这一轮没有这一项
    if (!g.bPerInstance) return itemLight(g.vecItems.first());   // 不是逐个的：看那一条（20260929 ZJH P5d：合格且标了提示是琥珀）
    const bool bAllOk = g.nOk == g.vecItems.size();                                    // 全组合格
    const bool bComplete = nNodeInstances < 0 || g.vecItems.size() >= nNodeInstances;   // 项数齐全
    if (!(bAllOk && bNodeOk && bComplete)) return BoundLight::Ng;                       // 20261031 ZJH 三条有一条不满足：红灯
    return g.nWarn > 0 ? BoundLight::Warn : BoundLight::Ok;   // 20260929 ZJH P5d：全组合格且有提示 → 琥珀
}

// 20260929 ZJH P5d（表达式判定 裁定 P5-l / P5-o）：单项的灯——NG 压过提示；合格且标了提示是琥珀
BoundLight itemLight(const abi::CheckItem& ci) {
    if (!ci.bOk) return BoundLight::Ng;  // 20261031 ZJH 不合格：红，压过提示
    return ci.bWarn ? BoundLight::Warn : BoundLight::Ok;  // 20261031 ZJH 合格时标了提示是琥珀，否则绿
}

// 20261031 ZJH 灯下小字「合格数/总数 个」，只在逐个检测时有
QString boundCountText(const BoundGroup& g, int nNodeInstances) {
    if (!g.bPerInstance || g.vecItems.isEmpty()) return QString();                     // 20261031 ZJH 不是逐个的或没有项：不显示
    const qsizetype nTotal = std::max<qsizetype>(g.vecItems.size(), nNodeInstances);   // 少出了项也算进分母
    return QCoreApplication::translate("quartz::ui::BoundLookup", "%1/%2 个").arg(g.nOk).arg(nTotal);  // 20261031 ZJH 「合格数/总数 个」
}

// 20261031 ZJH 数值面板标题的「 · 最差 #k」后缀
QString boundWorstSuffix(const BoundGroup& g) {
    if (!g.bPerInstance || g.vecItems.size() < 2 || g.nShow < 0) return QString();  // 20261031 ZJH 只在逐个且多于一个、并且挑出了显示项时才有
    return QCoreApplication::translate("quartz::ui::BoundLookup", " · 最差 %1").arg(instanceTag(g.vecItems.at(g.nShow)));  // 20261031 ZJH 带上显示那一项的序号写法
}

// 20261031 ZJH 数值显示文字：NaN 为破折号，有单位时带一个空格加单位
QString formatBoundValue(const abi::CheckItem& ci) {
    if (std::isnan(ci.dValue)) return QStringLiteral("—");                        // 20261031 ZJH 量不到：破折号
    QString str = QString::number(ci.dValue, 'g', 6);  // 20261031 ZJH 6 位有效数字
    if (!ci.strUnit.isEmpty()) str += QStringLiteral(" ") + trTool(ci.strUnit);   // 20260930 ZJH P6g：单位上屏译
    return str;  // 20261031 ZJH 交回显示文字
}

// 20261031 ZJH 动作枚举到布局里存的键
QString actionKey(BoundAction a) {
    switch (a) {  // 20261031 ZJH 按动作分派
    case BoundAction::ToggleRun: return QStringLiteral("toggleRun");         // 20261031 ZJH 启停
    case BoundAction::NextFrame: return QStringLiteral("nextFrame");         // 20261031 ZJH 下一帧
    case BoundAction::AckAlarms: return QStringLiteral("ackAlarms");         // 20261031 ZJH 确认全部报警
    case BoundAction::GoldenPatrol: return QStringLiteral("goldenPatrol");   // 20261019 ZJH Q14b
    }
    return QString();  // 20261031 ZJH 枚举值不在表里：空串
}

// 20261031 ZJH 布局里存的键解回动作枚举，认不出返回假
bool actionFromKey(const QString& strKey, BoundAction* pOut) {
    for (BoundAction a : allActions()) {  // 20261031 ZJH 逐个动作比键
        if (actionKey(a) == strKey) { if (pOut) *pOut = a; return true; }  // 20261031 ZJH 键对上：写出枚举值并返回真
    }
    return false;  // 20261031 ZJH 没有一个对上
}

// 20261031 ZJH 动作的缺省按钮文字
QString actionTitle(BoundAction a) {
    switch (a) {  // 20261031 ZJH 按动作分派
    case BoundAction::ToggleRun: return QCoreApplication::translate("quartz::ui::BoundLookup", "启动 / 停止");   // 20261031 ZJH 启停
    case BoundAction::NextFrame: return QCoreApplication::translate("quartz::ui::BoundLookup", "下一帧");       // 20261031 ZJH 下一帧
    case BoundAction::AckAlarms: return QCoreApplication::translate("quartz::ui::BoundLookup", "确认全部报警");    // 20261031 ZJH 确认全部报警
    case BoundAction::GoldenPatrol: return QCoreApplication::translate("quartz::ui::BoundLookup", "金标巡检");   // 20261019 ZJH Q14b
    }
    return QString();  // 20261031 ZJH 枚举值不在表里：空串
}

// 20261031 ZJH 全部可绑动作，顺序就是属性面板下拉的顺序
QVector<BoundAction> allActions() {
    return {BoundAction::ToggleRun, BoundAction::NextFrame, BoundAction::AckAlarms, BoundAction::GoldenPatrol};   // 20261019 ZJH Q14b：加金标巡检（属性面板的动作下拉按这个顺序列）
}

}
