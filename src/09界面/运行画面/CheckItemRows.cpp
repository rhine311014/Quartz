#include "CheckItemRows.h"
#include "I18n.h"   // 20260930 ZJH P6g：trTool（插件给的检查项名 / 单位 / 说明按界面语言上屏）
#include <QHash>        // 20260928 ZJH ⑤b P3b：分组键
#include <QStringList>  // 20260928 ZJH ⑤b P3b：摘要分段
#include <algorithm>    // 20260928 ZJH ⑤b P3b：std::min / std::max
#include <cmath>
#include <limits>       // 20260928 ZJH ⑤b P3b：缺值的「最差」是无穷大
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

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
    return strCore + QStringLiteral(" ") + trTool(strUnit);   // 20260930 ZJH P6g：单位上屏译
}

namespace {

// 20260929 ZJH P5d（表达式判定 裁定 P5-l / P5-o）：提示 = 合格且标了提示（NG 压过提示）；值是 NaN 的提示项（算不出）也是提示
bool itemWarns(const abi::CheckItem& ci) { return ci.bOk && ci.bWarn; }

// 20260928 ZJH ⑤b P3b：原 checkItemRows 的单项格式化原样抽出（逐个展开的行与不是逐个的行共用），序号由调用方给
CheckItemRow plainRow(const abi::CheckItem& ci, int i, int nIndex) {
    CheckItemRow row;
    row.nItemIndex = i;   // 20260915 ZJH M8-T2：原始下标，与显示序号无关
    row.strIndex = QString::number(nIndex);   // 20260906 ZJH 序号由调用方连续编排，保证从 "1" 开始连续
    row.strName = trTool(ci.strName);          // 20260906 ZJH 名称透传；20260930 ZJH P6g：上屏按界面语言（行里不再拿它当键）
    const bool bMissing = std::isnan(ci.dValue);  // 20260906 ZJH 量不到/拟合失败等场景算子把 dValue 写成 NaN 表示缺值
    if (bMissing) {
        // 20260906 ZJH 缺值：数值列显示破折号，不接单位（没有数值可言，接了单位反而误导）
        row.strValue = QStringLiteral("—");
        row.state = CheckRowState::Missing;
    } else {
        row.strValue = QString::number(ci.dValue, 'g', 6);
        if (!ci.strUnit.isEmpty()) row.strValue += QStringLiteral(" ") + trTool(ci.strUnit);   // 单位非空才接空格+单位（20260930 ZJH P6g：上屏译）
        row.state = ci.bOk ? CheckRowState::Ok : CheckRowState::Ng;   // 非缺值时行状态照抄算子给的判定
    }
    row.strRange = formatRange(ci.dMin, ci.dMax, ci.strUnit);
    // 20260906 ZJH 判定文本：缺值一律 NG（哪怕算子误把 bOk 置 true，也不能显示 OK——NaN 永远不算合格）
    row.strVerdict = (ci.bOk && !bMissing) ? QStringLiteral("OK") : QStringLiteral("NG");
    // 20260929 ZJH P5d：提示项琥珀一态、判定写「提示」——算不出的（NaN）也是提示：它不改结论，写 NG 是说假话
    if (itemWarns(ci)) {
        row.state = CheckRowState::Warn;
        row.strVerdict = QCoreApplication::translate("quartz::ui::CheckItemRows", "提示");
    }
    return row;
}

// 20260928 ZJH ⑤b P3b：合格 = 值不是 NaN 且判合格（与上面「缺值一律 NG」同一口径）
// 20260929 ZJH P5d：这里的「合格」是干净的合格——提示项另算（itemWarns），不折进「合格」那一行、不进实测范围
bool itemPasses(const abi::CheckItem& ci) { return ci.bOk && !ci.bWarn && !std::isnan(ci.dValue); }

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
    if (!strUnit.isEmpty()) str += QStringLiteral(" ") + trTool(strUnit);   // 20260930 ZJH P6g
    return str;
}

// 20260928 ZJH ⑤b P3b：合格项的实测范围「11.9 ~ 12.4 mm」；最小最大一样时只写一个数
QString rangeText(double dLo, double dHi, const QString& strUnit) {
    QString str = dLo == dHi ? QString::number(dLo, 'g', 6) : QStringLiteral("%1 ~ %2").arg(QString::number(dLo, 'g', 6), QString::number(dHi, 'g', 6));
    if (!strUnit.isEmpty()) str += QStringLiteral(" ") + trTool(strUnit);   // 20260930 ZJH P6g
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
        int nClean = 0;            // 20260929 ZJH P5d：干净合格的个数（实测范围只算它们）
        for (int i : g.vecIndex) {
            const abi::CheckItem& ci = vecItems[i];
            if (itemWarns(ci)) {   // 20260929 ZJH P5d（裁定 P5-l / P5-o）：提示算合格（结论不变），另记个数；不进实测范围、不当最差
                ++g.nOk;
                ++g.nWarn;
                continue;
            }
            if (itemPasses(ci)) {
                g.dLo = nClean == 0 ? ci.dValue : std::min(g.dLo, ci.dValue);
                g.dHi = nClean == 0 ? ci.dValue : std::max(g.dHi, ci.dValue);
                ++nClean;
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
    return abi::instanceTagText(ci.nInstance, ci.bCavity);                             // 20260928 ZJH ⑤b P5a：写法只在一处定义（变长「#k」、穴位「k 号穴」）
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
            row.strName = instanceTag(ci) + QStringLiteral(" ") + trTool(ci.strName);   // 20260930 ZJH P6g
            row.strTip = trTool(ci.strNote);
            rows.push_back(row);
        }
        // 20260928 ZJH ⑤b P3b：合格的折成一行，值写实测范围；双击改限指向第一个合格的（限值各个共用）
        // 20260929 ZJH P5d：折的只是干净合格的（提示项在上面已逐个展开）
        const int nClean = g.nOk - g.nWarn;
        if (nClean > 0) {
            int nFirstOk = -1;
            for (int i : g.vecIndex) {
                if (itemPasses(vecItems[i])) { nFirstOk = i; break; }
            }
            const abi::CheckItem& ci = vecItems[nFirstOk];
            CheckItemRow row;
            row.nItemIndex = nFirstOk;
            row.strIndex = QString::number(nIndex++);
            row.strName = nClean == g.vecIndex.size() ? QCoreApplication::translate("quartz::ui::CheckItemRows", "%1（%2 个全部合格）").arg(trTool(g.strName)).arg(nClean)
                                                      : QCoreApplication::translate("quartz::ui::CheckItemRows", "%1（其余 %2 个合格）").arg(trTool(g.strName)).arg(nClean);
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
        const QString strHead = QCoreApplication::translate("quartz::ui::CheckItemRows", "%1（%2 个）").arg(trTool(g.strName)).arg(g.vecIndex.size());
        if (g.nWorst < 0) {   // 都合格：实测范围
            // 20260929 ZJH P5d：有提示时带「N 个提示」；全是提示就没有合格范围可写
            if (g.nWarn == 0) lstParts << QStringLiteral("%1%2 OK").arg(strHead, rangeText(g.dLo, g.dHi, first.strUnit));
            else if (g.nOk > g.nWarn) lstParts << QCoreApplication::translate("quartz::ui::CheckItemRows", "%1%2 OK，%3 个提示").arg(strHead, rangeText(g.dLo, g.dHi, first.strUnit)).arg(g.nWarn);
            else lstParts << QCoreApplication::translate("quartz::ui::CheckItemRows", "%1%2 个提示").arg(strHead).arg(g.nWarn);
            continue;
        }
        const abi::CheckItem& worst = vecItems[g.nWorst];   // 有不合格：点名最差的那一个
        lstParts << QCoreApplication::translate("quartz::ui::CheckItemRows", "%1最差 %2 %3 NG").arg(strHead, instanceTag(worst), valueText(worst.dValue, worst.strUnit));
    }
    return lstParts.join(QStringLiteral(" · "));
}

// 20260929 ZJH 一个根因一行红（⑤b 验收改进项，用户 09-29 确认，两处取舍按建议：合格节点只带提示时出中性「说明」行；
// 真失败把它没量出来的缺值项收进「失败」那一行）。每个带原因 R 的节点各算各的，只动这个节点自己的行：
//   · 跑成了（状态 Ok / NotFound）——R 是在解释检查项（未找到、量不到边对、缺字段、提示），不另起红底「失败」行。
//     这个节点不是逐个的缺值项分三种：
//       C 说明为空——R 就是它缺值的原因（卡尺量不到边对、判定缺字段）；
//       F 说明出现在 R 里——与 R 同一个根因的连带项（匹配未找到时的「分数」）；
//       B 说明另是一句——它自己的根因，留着、说明挂提示。
//     代表行：有 C 取第一条 C，行上带 R，其余 C 与全部 F 收进来；
//             否则有不合格的实测项（A）取第一条 A，R 只挂提示（R 可能是与这一行无关的提示，比如容差被钳住），收进来的 F 的说明带在行上；
//             否则有 F 取第一条 F，行上带它的说明；
//             否则（只有逐个的不合格行 / B）R 挂到第一条不合格行的提示上。
//     这个节点一条不合格行都没有：节点判不合格 → 一行「NG」（判定「没有可判的项」）；节点合格 → 中性「说明」行（提示）。
//   · 真失败（其余状态）——一行「失败」照旧，它没量出来的缺值项（C、F）收进这一行（悬停列出来）。
//   · 「未判」行（跳过但判 NG、条件落空）照旧。
// 逐个检测的行（⑤b：不合格的逐个展开、合格的折一行）一律不收——那是「哪一个」的信息，不是同一根因的重复。
// 为什么不在算子那头删掉「分数」：查找个数下限 0 时空盘会从 NG 变成放行，与裁定 ⑤b-f 冲突；只改显示，记录库 / 判定 / SPC 一概不动
QVector<CheckItemRow> checkTableRows(const QVector<abi::CheckItem>& vecItems, const QVector<NodeError>& vecErrors, const QString& strNodeFilter) {
    QVector<CheckItemRow> rows = checkItemRows(vecItems, strNodeFilter);   // 检查项行（⑤b 的逐个折叠已在里面）
    QVector<bool> vecDrop(rows.size(), false);                            // 收进别的行、不再单独出的行
    QVector<CheckItemRow> vecTail;                                         // 接在检查项之后的节点行（失败 / NG / 说明 / 未判）
    // 行对应的检查项：按行记得的原始下标回查（节点原因行是 -1，不会混进来）
    const auto itemOf = [&](int r) -> const abi::CheckItem* {
        const int i = rows[r].nItemIndex;
        return (i >= 0 && i < vecItems.size()) ? &vecItems[i] : nullptr;
    };
    // 往一行的悬停提示后面续一句
    const auto appendTip = [](CheckItemRow& row, const QString& str) {
        if (str.isEmpty()) return;
        row.strTip = row.strTip.isEmpty() ? str : row.strTip + QCoreApplication::translate("quartz::ui::CheckItemRows", "；") + str;
    };
    // 不是逐个的项自带说明（「空：5 号」「拟合点不足」）也挂到提示上——逐个的行在 checkItemRows 里已经挂过
    for (int r = 0; r < rows.size(); ++r) {
        const abi::CheckItem* pItem = itemOf(r);
        if (pItem && pItem->nInstance < 0 && rows[r].strTip.isEmpty()) rows[r].strTip = trTool(pItem->strNote);
    }
    for (const NodeError& err : vecErrors) {
        if (err.strError.isEmpty()) continue;                                     // 没有原因：不占行
        if (!strNodeFilter.isEmpty() && err.strNode != strNodeFilter) continue;   // 过滤口径同 checkItemRows
        if (err.bNotJudged) {                                                     // 「未判」照旧
            vecTail += nodeErrorRows({err}, QString(), 1);
            continue;
        }
        // 这个节点的不合格行按种类分（种类见函数头）
        QVector<int> vecA, vecC, vecF, vecOther;   // Other = 逐个的不合格行与 B
        for (int r = 0; r < rows.size(); ++r) {
            const abi::CheckItem* pItem = itemOf(r);
            // 20260929 ZJH P5d（裁定 P5-o）：提示行不是不合格行——不当代表行、不收、不挂节点原因
            if (!pItem || pItem->strNode != err.strNode || rows[r].state == CheckRowState::Ok || rows[r].state == CheckRowState::Warn) continue;
            if (pItem->nInstance >= 0) vecOther << r;                                  // 逐个的：照 ⑤b 原样
            else if (rows[r].state == CheckRowState::Ng) vecA << r;                    // 量出来了、超差
            else if (pItem->strNote.isEmpty()) vecC << r;                              // 缺值、没有自己的说明
            else if (err.strError.contains(pItem->strNote)) vecF << r;                 // 缺值、说明就是 R 里的一句
            else vecOther << r;                                                        // B：缺值、自己的根因
        }
        const bool bRan = err.status == abi::ToolStatus::Ok || err.status == abi::ToolStatus::NotFound;
        if (!bRan) {   // 真失败：一行「失败」，缺值项（C、F）收进来
            CheckItemRow row = nodeErrorRows({err}, QString(), 1).first();
            QStringList lstIn;   // 收进来的项名
            for (int r : vecC + vecF) {
                lstIn << rows[r].strName;
                vecDrop[r] = true;
            }
            if (!lstIn.isEmpty()) row.strTip = QCoreApplication::translate("quartz::ui::CheckItemRows", "没量出来：%1").arg(lstIn.join(QCoreApplication::translate("quartz::ui::CheckItemRows", "、")));
            vecTail << row;
            continue;
        }
        // 跑成了：挑代表行
        int nRep = -1;           // 代表行
        QString strInline;       // 带在代表行名字后面的一句
        QVector<int> vecIn;      // 收进代表行的
        if (!vecC.isEmpty()) {
            nRep = vecC.first();
            strInline = err.strError;
            vecIn = vecC.mid(1) + vecF;
        } else if (!vecA.isEmpty()) {
            nRep = vecA.first();
            vecIn = vecF;
            QStringList lstNotes;   // 收进来的 F 的说明（去重）：它就是这一行的根因（未找到）
            for (int r : vecF) {
                const QString strNote = trTool(itemOf(r)->strNote);   // 20260930 ZJH P6g：上屏译（去重按译文，同一句译文相同）
                if (!lstNotes.contains(strNote)) lstNotes << strNote;
            }
            strInline = lstNotes.join(QCoreApplication::translate("quartz::ui::CheckItemRows", "；"));
        } else if (!vecF.isEmpty()) {
            nRep = vecF.first();
            strInline = trTool(itemOf(nRep)->strNote);   // 20260930 ZJH P6g
            vecIn = vecF.mid(1);
        }
        if (nRep >= 0) {
            CheckItemRow& rep = rows[nRep];
            if (!strInline.isEmpty()) rep.strName += QStringLiteral(" · ") + strInline;
            appendTip(rep, err.strError);   // 完整原因
            QStringList lstIn;              // 收进来的项名
            for (int r : vecIn) {
                lstIn << rows[r].strName;
                vecDrop[r] = true;
            }
            if (!lstIn.isEmpty()) appendTip(rep, QCoreApplication::translate("quartz::ui::CheckItemRows", "同一原因收进本行：%1").arg(lstIn.join(QCoreApplication::translate("quartz::ui::CheckItemRows", "、"))));
            continue;
        }
        if (!vecOther.isEmpty()) {   // 只有逐个的 / B：原因挂到第一条不合格行的提示上，不另起行
            appendTip(rows[vecOther.first()], err.strError);
            continue;
        }
        // 这个节点一条不合格行都没有：按节点结论分「NG」与中性「说明」
        CheckItemRow row = nodeErrorRows({err}, QString(), 1).first();
        row.strVerdict = err.bNodeOk ? QCoreApplication::translate("quartz::ui::CheckItemRows", "说明") : QStringLiteral("NG");
        row.state = err.bNodeOk ? CheckRowState::Ok : CheckRowState::Ng;
        vecTail << row;
    }
    QVector<CheckItemRow> out;   // 收掉的行不再单独出
    for (int r = 0; r < rows.size(); ++r) {
        if (!vecDrop[r]) out << rows[r];
    }
    out += vecTail;
    for (int i = 0; i < out.size(); ++i) out[i].strIndex = QString::number(i + 1);   // 序号统一重排：收掉的行不留号
    return out;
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
        row.strName = err.strNode + QCoreApplication::translate("quartz::ui::CheckItemRows", "：") + err.strError;
        row.strValue = QStringLiteral("—");             // 没量出来，实测列无值可填
        row.strRange = QStringLiteral("—");             // 失败没有"合格范围"可言，与缺值行同样的破折号
        row.strVerdict = QCoreApplication::translate("quartz::ui::CheckItemRows", "失败");         // 与 NG 分开：NG 是量出来超差，失败是根本没量出来
        if (err.bNotJudged) row.strVerdict = QCoreApplication::translate("quartz::ui::CheckItemRows", "未判");   // 20260927 ZJH ④：判定停用 / 没有判定参与——没判，不是失败
        row.bNotJudged = err.bNotJudged;   // 20261028 ZJH P3 终审：记下「未判」（检查项表的胶囊样式按它认）
        row.state = CheckRowState::Ng;                  // 底色走 NG 那一档，现场一眼看到是红的
        rows.push_back(row);
    }
    return rows;
}

}
