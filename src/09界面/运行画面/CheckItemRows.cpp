#include "CheckItemRows.h"
#include <QHash>        // 20260928 ZJH ⑤b P3b：分组键
#include <QStringList>  // 20260928 ZJH ⑤b P3b：摘要分段
#include <algorithm>    // 20260928 ZJH ⑤b P3b：std::min / std::max
#include <cmath>
#include <limits>       // 20260928 ZJH ⑤b P3b：缺值的「最差」是无穷大

namespace quartz::ui {

// 20260906 ZJH 数值统一按 'g' 格式、6 位有效数字：跟 checkItemRows 的取值口径一致，同一个数在「值」列和
// 「范围」列里显示成同一种写法（如 402.1 而不是一边 402.100000 一边 402.1）
QString formatRange(double dMin, double dMax, const QString& strUnit) {
    const bool bMinUnlimited = abi::CheckItem::unlimited(dMin);   // 下限是否为哨兵（<=-1e9），是则视为「不限下限」
    const bool bMaxUnlimited = abi::CheckItem::unlimited(dMax);   // 上限是否为哨兵（>=1e9），是则视为「不限上限」
    QString strCore;
    if (bMinUnlimited && bMaxUnlimited) {
        // 20260906 ZJH 两边都不限：没有任何数值可显示，直接是破折号，不追加单位（单位是挂在数值后面的，没有数值就没处挂）
        return QStringLiteral("—");
    } else if (bMinUnlimited) {
        // 20260906 ZJH 只有上限：显示「≤ max」
        strCore = QStringLiteral("≤ %1").arg(QString::number(dMax, 'g', 6));
    } else if (bMaxUnlimited) {
        // 20260906 ZJH 只有下限：显示「≥ min」
        strCore = QStringLiteral("≥ %1").arg(QString::number(dMin, 'g', 6));
    } else {
        // 20260906 ZJH 两边都有限值：显示「min ~ max」
        strCore = QStringLiteral("%1 ~ %2").arg(QString::number(dMin, 'g', 6), QString::number(dMax, 'g', 6));
    }
    // 20260906 ZJH 只有落到这三个「有数值」的分支才追加单位；单位为空则不追加多余空格
    if (strUnit.isEmpty()) return strCore;
    return strCore + QStringLiteral(" ") + strUnit;
}

namespace {

// 20260928 ZJH ⑤b P3b：原 checkItemRows 的单项格式化原样抽出（逐个展开的行与不是逐个的行共用），序号由调用方给
CheckItemRow plainRow(const abi::CheckItem& ci, int i, int nIndex) {
    CheckItemRow row;
    row.nItemIndex = i;   // 20260915 ZJH M8-T2：原始下标，与显示序号无关
    row.strIndex = QString::number(nIndex);   // 20260906 ZJH 序号由调用方连续编排，保证从 "1" 开始连续
    row.strName = ci.strName;                  // 20260906 ZJH 名称原样透传，不做加工
    const bool bMissing = std::isnan(ci.dValue);  // 20260906 ZJH 量不到/拟合失败等场景算子把 dValue 写成 NaN 表示缺值
    if (bMissing) {
        // 20260906 ZJH 缺值：数值列显示破折号，不接单位（没有数值可言，接了单位反而误导）
        row.strValue = QStringLiteral("—");
        row.state = CheckRowState::Missing;
    } else {
        row.strValue = QString::number(ci.dValue, 'g', 6);
        if (!ci.strUnit.isEmpty()) row.strValue += QStringLiteral(" ") + ci.strUnit;   // 单位非空才接空格+单位
        row.state = ci.bOk ? CheckRowState::Ok : CheckRowState::Ng;   // 非缺值时行状态照抄算子给的判定
    }
    row.strRange = formatRange(ci.dMin, ci.dMax, ci.strUnit);
    // 20260906 ZJH 判定文本：缺值一律 NG（哪怕算子误把 bOk 置 true，也不能显示 OK——NaN 永远不算合格）
    row.strVerdict = (ci.bOk && !bMissing) ? QStringLiteral("OK") : QStringLiteral("NG");
    return row;
}

// 20260928 ZJH ⑤b P3b：合格 = 值不是 NaN 且判合格（与上面「缺值一律 NG」同一口径）
bool itemPasses(const abi::CheckItem& ci) { return ci.bOk && !std::isnan(ci.dValue); }

// 20260928 ZJH ⑤b P3b：不合格的程度（挑最差用，大 = 更差）：缺值最差；其次超出限值多少（不限的一侧不算）；在限内却被判不合格的记 0
double badness(const abi::CheckItem& ci) {
    if (std::isnan(ci.dValue)) return std::numeric_limits<double>::infinity();
    double dOver = 0.0;
    if (!abi::CheckItem::unlimited(ci.dMin)) dOver = std::max(dOver, ci.dMin - ci.dValue);   // 低于下限多少
    if (!abi::CheckItem::unlimited(ci.dMax)) dOver = std::max(dOver, ci.dValue - ci.dMax);   // 超上限多少
    return dOver;
}

// 20260928 ZJH ⑤b P3b：实测值带单位（缺值写破折号）
QString valueText(double dValue, const QString& strUnit) {
    if (std::isnan(dValue)) return QStringLiteral("—");
    QString str = QString::number(dValue, 'g', 6);
    if (!strUnit.isEmpty()) str += QStringLiteral(" ") + strUnit;
    return str;
}

// 20260928 ZJH ⑤b P3b：合格项的实测范围「11.9 ~ 12.4 mm」；最小最大一样时只写一个数
QString rangeText(double dLo, double dHi, const QString& strUnit) {
    QString str = dLo == dHi ? QString::number(dLo, 'g', 6) : QStringLiteral("%1 ~ %2").arg(QString::number(dLo, 'g', 6), QString::number(dHi, 'g', 6));
    if (!strUnit.isEmpty()) str += QStringLiteral(" ") + strUnit;
    return str;
}

}   // namespace

QVector<CheckItemGroup> groupCheckItems(const QVector<abi::CheckItem>& vecItems, const QString& strNodeFilter) {
    QVector<CheckItemGroup> vecGroups;   // 按首次出现的顺序
    QHash<QString, int> mapKey;          // 逐个的组键「节点\n来源\n名称」→ 组在 vecGroups 里的下标
    for (int i = 0; i < vecItems.size(); ++i) {
        const abi::CheckItem& ci = vecItems[i];
        if (!strNodeFilter.isEmpty() && ci.strNode != strNodeFilter) continue;   // 节点过滤：与 checkItemRows 同口径
        const bool bInst = ci.nInstance >= 0;   // 逐个的才并组；不是逐个的同名项（两条规则起了同一个名）各自一组
        const QString strKey = ci.strNode + QLatin1Char('\n') + ci.strSource + QLatin1Char('\n') + ci.strName;
        int nGroup = bInst ? mapKey.value(strKey, -1) : -1;
        if (nGroup < 0) {
            CheckItemGroup g;
            g.strNode = ci.strNode;
            g.strSource = ci.strSource;
            g.strName = ci.strName;
            g.bPerInstance = bInst;
            vecGroups.push_back(g);
            nGroup = static_cast<int>(vecGroups.size()) - 1;
            if (bInst) mapKey.insert(strKey, nGroup);
        }
        vecGroups[nGroup].vecIndex << i;
    }
    // 合格数、合格项的最小最大、最差那一项
    for (CheckItemGroup& g : vecGroups) {
        double dWorstBad = -1.0;   // 目前最差的程度（不合格的至少是 0）
        for (int i : g.vecIndex) {
            const abi::CheckItem& ci = vecItems[i];
            if (itemPasses(ci)) {
                g.dLo = g.nOk == 0 ? ci.dValue : std::min(g.dLo, ci.dValue);
                g.dHi = g.nOk == 0 ? ci.dValue : std::max(g.dHi, ci.dValue);
                ++g.nOk;
                continue;
            }
            const double dBad = badness(ci);
            if (dBad > dWorstBad) {   // 严格大于：一样差取先出现的
                dWorstBad = dBad;
                g.nWorst = i;
            }
        }
    }
    return vecGroups;
}

QString instanceTag(const abi::CheckItem& ci) {
    if (ci.nInstance < 0) return QString();                                           // 不是逐个的
    if (ci.bCavity) return QStringLiteral("%1 号穴").arg(ci.nInstance + 1);          // 固定穴位：穴位号
    return QStringLiteral("#%1").arg(ci.nInstance + 1);                                // 变长：第几个（1 起）
}

QVector<CheckItemRow> checkItemRows(const QVector<abi::CheckItem>& vecItems, const QString& strNodeFilter) {
    QVector<CheckItemRow> rows;         // 20260906 ZJH 过滤+格式化后的结果行，序号在这里重新连续编号
    int nIndex = 1;                     // 20260906 ZJH 显示序号从 1 起，按「输出到 rows 里的顺序」编号，不是原始下标
    for (const CheckItemGroup& g : groupCheckItems(vecItems, strNodeFilter)) {
        if (!g.bPerInstance) {   // 不是逐个的：一项一行，与今天逐字相同
            rows.push_back(plainRow(vecItems[g.vecIndex.first()], g.vecIndex.first(), nIndex++));
            continue;
        }
        // 20260928 ZJH ⑤b P3b：不合格 / 缺值的逐个展开，名字前加序号；引擎补的 NaN 项把原因挂到提示上
        for (int i : g.vecIndex) {
            const abi::CheckItem& ci = vecItems[i];
            if (itemPasses(ci)) continue;
            CheckItemRow row = plainRow(ci, i, nIndex++);
            row.strName = instanceTag(ci) + QStringLiteral(" ") + ci.strName;
            row.strTip = ci.strNote;
            rows.push_back(row);
        }
        // 20260928 ZJH ⑤b P3b：合格的折成一行，值写实测范围；双击改限指向第一个合格的（限值各个共用）
        if (g.nOk > 0) {
            int nFirstOk = -1;
            for (int i : g.vecIndex) {
                if (itemPasses(vecItems[i])) { nFirstOk = i; break; }
            }
            const abi::CheckItem& ci = vecItems[nFirstOk];
            CheckItemRow row;
            row.nItemIndex = nFirstOk;
            row.strIndex = QString::number(nIndex++);
            row.strName = g.nOk == g.vecIndex.size() ? QStringLiteral("%1（%2 个全部合格）").arg(g.strName).arg(g.nOk)
                                                     : QStringLiteral("%1（其余 %2 个合格）").arg(g.strName).arg(g.nOk);
            row.strValue = rangeText(g.dLo, g.dHi, ci.strUnit);
            row.strRange = formatRange(ci.dMin, ci.dMax, ci.strUnit);
            row.strVerdict = QStringLiteral("OK");
            row.state = CheckRowState::Ok;
            rows.push_back(row);
        }
    }
    return rows;   // 20260906 ZJH 过滤后剩几条就是几条，序号已在循环里连续重排
}

ItemSpread itemSpread(const QVector<abi::CheckItem>& vecItems, const abi::CheckItem& ci) {
    ItemSpread s;
    QVector<double> vecVals;   // 组里各个的值
    if (ci.nInstance < 0) {
        vecVals << ci.dValue;   // 不是逐个的：只有它自己
    } else {
        for (const abi::CheckItem& other : vecItems) {   // 同节点、同来源、同名的逐个项
            if (other.nInstance >= 0 && other.strNode == ci.strNode && other.strSource == ci.strSource && other.strName == ci.strName) vecVals << other.dValue;
        }
        if (vecVals.isEmpty()) vecVals << ci.dValue;   // 表已换帧、找不到它的组：至少算它自己
    }
    s.n = static_cast<int>(vecVals.size());
    QVector<double> vecValid;   // 20260928 ZJH ⑤b P3d：有值的（求中位数用）
    for (double d : vecVals) {
        if (std::isnan(d)) continue;   // 缺值不进范围
        s.dLo = s.nValid == 0 ? d : std::min(s.dLo, d);
        s.dHi = s.nValid == 0 ? d : std::max(s.dHi, d);
        ++s.nValid;
        vecValid << d;
    }
    if (!vecValid.isEmpty()) {   // 中位数：排序后取中间；偶数个取中间两个的平均
        std::sort(vecValid.begin(), vecValid.end());
        const qsizetype nMid = vecValid.size() / 2;
        s.dMedian = (vecValid.size() % 2 == 1) ? vecValid.at(nMid) : (vecValid.at(nMid - 1) + vecValid.at(nMid)) / 2.0;
    }
    return s;
}

QString checkItemSummary(const QVector<abi::CheckItem>& vecItems, const QString& strNodeFilter) {
    QStringList lstParts;
    for (const CheckItemGroup& g : groupCheckItems(vecItems, strNodeFilter)) {
        const abi::CheckItem& first = vecItems[g.vecIndex.first()];
        if (!g.bPerInstance) {   // 不是逐个的：「名 值 判定」（原预览条的写法）
            const CheckItemRow row = plainRow(first, g.vecIndex.first(), 0);
            lstParts << QStringLiteral("%1 %2 %3").arg(row.strName, row.strValue, row.strVerdict);
            continue;
        }
        const QString strHead = QStringLiteral("%1（%2 个）").arg(g.strName).arg(g.vecIndex.size());
        if (g.nWorst < 0) {   // 都合格：实测范围
            lstParts << QStringLiteral("%1%2 OK").arg(strHead, rangeText(g.dLo, g.dHi, first.strUnit));
            continue;
        }
        const abi::CheckItem& worst = vecItems[g.nWorst];   // 有不合格：点名最差的那一个
        lstParts << QStringLiteral("%1最差 %2 %3 NG").arg(strHead, instanceTag(worst), valueText(worst.dValue, worst.strUnit));
    }
    return lstParts.join(QStringLiteral(" · "));
}

QVector<CheckItemRow> nodeErrorRows(const QVector<NodeError>& vecErrors, const QString& strNodeFilter, int nFirstIndex) {
    QVector<CheckItemRow> rows;
    int nIndex = nFirstIndex;
    for (const NodeError& err : vecErrors) {
        // 20260914 ZJH 原因为空 = 这个节点这一轮没出事，不占行（正常跑完的节点摆一行会把表撑满）
        if (err.strError.isEmpty()) continue;
        // 20260914 ZJH 过滤口径与 checkItemRows 一致：空串 = 全部，否则只留这个节点
        if (!strNodeFilter.isEmpty() && err.strNode != strNodeFilter) continue;
        CheckItemRow row;
        row.strIndex = QString::number(nIndex++);
        // 20260914 ZJH 节点名与原因合并进第 1 列：那是表里唯一 Stretch 的一列，放不下会自己省略号收尾。
        // 摆进 ResizeToContents 的列会把列宽撑到上千像素，把「判定」挤出可视区（横向滚动条是永久关的）
        row.strName = err.strNode + QStringLiteral("：") + err.strError;
        row.strValue = QStringLiteral("—");             // 没量出来，实测列无值可填
        row.strRange = QStringLiteral("—");             // 失败没有"合格范围"可言，与缺值行同样的破折号
        row.strVerdict = QStringLiteral("失败");         // 与 NG 分开：NG 是量出来超差，失败是根本没量出来
        if (err.bNotJudged) row.strVerdict = QStringLiteral("未判");   // 20260927 ZJH ④：判定停用 / 没有判定参与——没判，不是失败
        row.state = CheckRowState::Ng;                  // 底色走 NG 那一档，现场一眼看到是红的
        rows.push_back(row);
    }
    return rows;
}

}
