#include "JudgeTool.h"
#include "CheckItem.h"
#include "Overlay.h"
#include <QMetaType>
#include <QStringList>
#include <algorithm>    // 20260928 ZJH ⑤a P4：取最小 / 取最大
#include <cmath>
#include <functional>   // 20260928 ZJH ⑤a P4：多值取法按「运算」逐个合成
#include <limits>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
namespace quartz::tools {
namespace {
abi::FieldDesc field(const char* szName, const char* szDisplay, int nType, bool bMulti = false) {
    abi::FieldDesc f; f.strName = QLatin1String(szName); f.strDisplay = QString::fromUtf8(szDisplay); f.nType = nType; f.bMultiRow = bMulti; return f;
}
// 20260903 ZJH 取一个「节点.字段」的数值；缺键或非数值返回 NaN 并把键名记进 lstMissing
// 20260928 ZJH ⑤a：**多值不取第一个**——一图多件时「匹配.scores」有 N 个值，原先静默拿第 1 个（缺省按分数排 = 最好的那个）去比，
// 其余几个从来没判过。现在返回 NaN（规则判不合格）并把「键（本件 N 个）」记进 lstMulti，单独成句、状态报配置错；一个值的列表照常（单值即 N=1）
// 20260928 ZJH ⑤b P5a（R9）：「节点.字段」是逐个检测写回的列表时，哪几位这一轮没跑——同节点 oks 与它等长、该位是无效占位
//（空穴 / 只跑第 k 个时的其余个）。不是逐个的列表（匹配自己的 scores 等，没有 oks 或长度对不上）返回空 = 一个都不跳
QVector<bool> unrunMaskOf(const abi::ResultTable& table, const QString& strKey, qsizetype nLen) {
    const qsizetype nDot = strKey.lastIndexOf(QLatin1Char('.'));   // 按最后一个点切节点名（节点名可以带点）
    if (nDot <= 0) return {};
    const QVariantList lstOks = table.scalar(abi::ResultTable::keyOf(strKey.left(nDot), QLatin1String(abi::kFieldOks)));
    if (lstOks.size() != nLen) return {};
    QVector<bool> vec;
    vec.reserve(nLen);
    for (const QVariant& v : lstOks) vec << !v.isValid();
    return vec;
}

double scalarOf(const abi::ResultTable& table, const QString& strKey, QStringList& lstMissing, QStringList& lstMulti) {
    if (!table.hasScalar(strKey)) { lstMissing << strKey; return std::numeric_limits<double>::quiet_NaN(); }
    const QVariantList lst = table.scalar(strKey);
    if (lst.size() > 1) {
        lstMulti << QCoreApplication::translate("JudgeTool", "%1（本件 %2 个）").arg(strKey).arg(lst.size());
        return std::numeric_limits<double>::quiet_NaN();
    }
    bool bOk = false;
    const double d = lst.isEmpty() ? std::numeric_limits<double>::quiet_NaN() : lst.first().toDouble(&bOk);
    if (!bOk) { lstMissing << strKey; return std::numeric_limits<double>::quiet_NaN(); }
    return d;
}
// 20260928 ZJH ⑤a P4：判定规则的「多值取法」——左字段是数值列表（或一个数），逐个按「运算」与右值合成，再按取法收成一个数。
// 口径（设计稿修订 v2 R6，两路评审里更严的一种，与「没被证明合格就不合格」同一立场）：
//   · 一个值都没有（空列表）→ NaN 判不合格——「一个都没有才合格」的缺陷（划痕）请用那个节点自带的判定项；
//   · 任一元素没量到（NaN）或不是数 → NaN 判不合格，点名第几个（与卡尺阵列自带的最小 / 最大跳过 NaN 的口径不同）；
//   · all：值 = **最差的那个元素**——不限的一侧（±1e9 缺省）不参与比较；超限的取超出最多的，都在限内取离限最近的；两侧都不限取最大。
//     这样「检查项通过 = 值在限内」恒成立；
//   · min / max：取最小 / 最大。
// 20260928 ZJH ⑤b P5a（R9）：vecSkip[i] 为真的那一个这一轮没跑（逐个检测的空穴 / 只跑第 k 个时的其余个）——不参与、不算没量到；
//   空穴的 NG 由源那一行报（裁定 1）。原因里的「N 个里第 k 个」照原列表的长度与下标（Ruling ⑤b-ag：对得上序号 / 穴位号）
// *pWhy：判不合格时给人看的原因（空 = 没有要额外说的）
double aggregateRule(const QVariantList& lst, const QVector<bool>& vecSkip, const QString& strAgg, const std::function<double(double)>& fnApply,
                     double dMin, double dMax, const QString& strRef, QString* pWhy) {
    const double dNaN = std::numeric_limits<double>::quiet_NaN();
    QVector<double> vecVal;   // 参与的值
    QVector<int> vecIdx;      // 它们在原列表里的下标（报原因用）
    vecVal.reserve(lst.size());
    for (int i = 0; i < lst.size(); ++i) {
        if (i < vecSkip.size() && vecSkip[i]) continue;   // 这一轮没跑的个：不参与
        const QVariant& v = lst.at(i);
        bool bOk = false;
        const double d = (v.typeId() == QMetaType::QString) ? dNaN : v.toDouble(&bOk);   // 文字不当数（toDouble 会静默得 0）
        const double dV = (bOk && !std::isnan(d)) ? fnApply(d) : dNaN;
        if (std::isnan(dV)) {
            // 多参数 arg 一次替换（节点名是用户起的，含「%2」时单参数连调会替进名字里去）
            *pWhy = QCoreApplication::translate("JudgeTool", "「%1」%2 个里第 %3 个没量到（或不是数）").arg(strRef, QString::number(lst.size()), QString::number(i + 1));
            return dNaN;
        }
        vecVal.push_back(dV);
        vecIdx.push_back(i);
    }
    if (vecVal.isEmpty()) {   // 一个值都没有（空列表，或全是这一轮没跑的个）
        *pWhy = QCoreApplication::translate("JudgeTool", "「%1」这一件一个值都没有（没找到 / 没量到）——「一个都没有才合格」的缺陷请用那个节点自带的判定项").arg(strRef);
        return dNaN;
    }
    // 挑出代表这一件的那个元素（下标），三种取法共用下面一段「超限就点名第几个」
    const bool bLoBounded = dMin > -1e9, bHiBounded = dMax < 1e9;
    int nWorst = 0;
    if (strAgg == QLatin1String("min")) {
        nWorst = static_cast<int>(std::min_element(vecVal.cbegin(), vecVal.cend()) - vecVal.cbegin());   // 取最小
    } else if (strAgg == QLatin1String("max")) {
        nWorst = static_cast<int>(std::max_element(vecVal.cbegin(), vecVal.cend()) - vecVal.cbegin());   // 取最大
    } else if (!bLoBounded && !bHiBounded) {   // all：最差的那个；两侧都不限时取最大
        nWorst = static_cast<int>(std::max_element(vecVal.cbegin(), vecVal.cend()) - vecVal.cbegin());   // 两侧都不限：取最大
    } else {
        double dWorstViol = -std::numeric_limits<double>::infinity();
        for (int i = 0; i < vecVal.size(); ++i) {
            // 超出量（在限内为负 = 离限多远）：只算有限的一侧
            const double dViol = std::max(bLoBounded ? dMin - vecVal[i] : -std::numeric_limits<double>::infinity(),
                                          bHiBounded ? vecVal[i] - dMax : -std::numeric_limits<double>::infinity());
            if (dViol > dWorstViol) { dWorstViol = dViol; nWorst = i; }
        }
    }
    const double dWorst = vecVal[nWorst];
    if (!abi::CheckItem::inRange(dWorst, dMin, dMax)) {
        const QString strN = QString::number(lst.size()), strI = QString::number(vecIdx[nWorst] + 1), strV = QString::number(dWorst, 'g', 6);   // 20260928 ZJH ⑤b P5a：原列表的长度与序号
        *pWhy = dWorst > dMax ? QCoreApplication::translate("JudgeTool", "「%1」%2 个里第 %3 个 %4，超上限 %5").arg(strRef, strN, strI, strV, QString::number(dMax, 'g', 6))
                              : QCoreApplication::translate("JudgeTool", "「%1」%2 个里第 %3 个 %4，低于下限 %5").arg(strRef, strN, strI, strV, QString::number(dMin, 'g', 6));
    }
    return dWorst;
}
}
QVector<abi::FieldDesc> JudgeTool::outputFields() const {
    QVector<abi::FieldDesc> vec{field(abi::kFieldOk, "通过", QMetaType::Bool)};
    for (int i = 1; i <= JudgeParams::kRules; ++i) vec.push_back(field(QStringLiteral("rule%1Value").arg(i).toUtf8().constData(), "规则值", QMetaType::Double));
    vec.push_back(field(abi::kFieldItems, "检查项", QMetaType::QVariantList, true));
    vec.push_back(field(abi::kFieldOverlay, "叠加", QMetaType::QVariantList, true));
    vec[vec.size() - 2].nElemType = QMetaType::QVariantMap;   // 20260928 ZJH ⑤a（abi v3）：检查项 / 叠加是结构列表
    vec.last().nElemType = QMetaType::QVariantMap;
    return vec;
}
abi::ToolStatus JudgeTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});
    QStringList lstMissing;
    QStringList lstMulti;   // 20260928 ZJH ⑤a：规则读到的多值字段（「键（本件 N 个）」）
    QStringList lstAggWhy;  // 20260928 ZJH ⑤a P4：多值取法判不合格的原因（第几个、超哪一侧）
    // 20260903 ZJH 参与节点：显式列表，或结果表里所有带 .ok 的节点（自己除外）——不需要拓扑信息，上游跑过的都在表里
    QStringList lstNodes = m_params.useNodes();
    if (lstNodes.isEmpty()) {
        const QString strSuffix = QLatin1Char('.') + QLatin1String(abi::kFieldOk);
        for (const QString& strKey : table.scalarKeys()) {
            if (!strKey.endsWith(strSuffix)) continue;
            const QString strNode = strKey.left(strKey.size() - strSuffix.size());
            if (strNode != ctx.strNode) lstNodes << strNode;
        }
    }
    bool bAll = true;
    // 20260927 ZJH ④ 条件跳过（J2：随分支没走的节点不参与）：显式配置了几项、真正参与了几项。
    // 显式配置了却一项都没参与（点名的节点这一件全都不适用）→ 判不合格——没得判就说没得判，不能静默放行
    int nConfigured = 0, nParticipated = 0;
    const bool bExplicitNodes = !m_params.useNodes().isEmpty();
    // 20260928 ZJH ⑤b R6：不参与的原因有两种——条件没放行（branch 标记）、逐个检测的源这一件一个都没有（noinstance 标记，区内「没有可测」）。
    // 「没有可判的项」的文案按它分：后者点名源（Ruling ⑤b-f）
    QStringList lstNoInstSrc;    // 这一件「没有可测」的逐个检测源（去重、按出现顺序）
    bool bBranchSkip = false;    // 有没有按「条件没放行」不参与的
    const auto noteSkip = [&table, &lstNoInstSrc, &bBranchSkip](const QString& strNode) {
        const QString strSrc = abi::noInstanceSourceOf(table, strNode);
        if (strSrc.isEmpty()) {   // branch 标记
            bBranchSkip = true;
            return;
        }
        if (!lstNoInstSrc.contains(strSrc)) lstNoInstSrc << strSrc;
    };
    for (const QString& strNode : lstNodes) {
        if (bExplicitNodes) ++nConfigured;
        // 20260927 ZJH ④：不适用（条件没放行，引擎写了 branch 标记）的节点不参与：不算失败、不进缺字段。
        // **停用的节点不在此列**（Ruling ④-c）：点名的停用节点照旧当不通过——放宽会让「停用被点名的节点」绕开 J1
        if (abi::isBranchSkipped(table, strNode)) {
            noteSkip(strNode);
            continue;
        }
        ++nParticipated;
        const QString strKey = abi::ResultTable::keyOf(strNode, QLatin1String(abi::kFieldOk));
        if (!table.hasScalar(strKey)) { bAll = false; lstMissing << strKey; continue; }   // 点名的节点没跑/没 ok：当不通过
        const QVariantList lst = table.scalar(strKey);
        if (lst.isEmpty() || !lst.first().toBool()) bAll = false;
    }
    // 20260927 ZJH ④：规则的一侧读的节点不适用、或读的是某条没参与的规则的值（ruleNValue 为空列表）→ 这条规则不参与
    const auto fnSideSkipped = [&table, &noteSkip](const QString& strRef) {
        const qsizetype nDot = strRef.lastIndexOf(QLatin1Char('.'));   // 20260929 ZJH 「节点.字段」里最后一个点的位置
        if (nDot <= 0) return false;   // 不是「节点.字段」：交给 scalarOf 照旧报缺字段
        if (abi::isBranchSkipped(table, strRef.left(nDot))) {
            noteSkip(strRef.left(nDot));   // 20260928 ZJH ⑤b：记下是哪种不参与
            return true;
        }
        const QString strField = strRef.mid(nDot + 1);
        // 只认判定规则值：别的字段是空列表（一个斑点都没找到）照旧读成 NaN 判不合格——那是真没量到，不能当不参与放过去
        if (strField.startsWith(QLatin1String("rule")) && strField.endsWith(QLatin1String("Value")) && table.hasScalar(strRef)) {
            return table.scalar(strRef).isEmpty();
        }
        return false;
    };
    QVector<abi::CheckItem> vecItems;
    for (int i = 0; i < JudgeParams::kRules; ++i) {
        const JudgeRule& r = m_params.rules()[static_cast<size_t>(i)];
        const QString strValueKey = QStringLiteral("rule%1Value").arg(i + 1);
        if (r.empty()) { table.setScalar(ctx.strNode, strValueKey, {}); continue; }
        ++nConfigured;
        if (fnSideSkipped(r.strLeft) || fnSideSkipped(r.strRight)) {   // 20260927 ZJH ④：不参与——不出检查项，值写空列表（读它的规则随之不参与）
            table.setScalar(ctx.strNode, strValueKey, {});
            continue;
        }
        ++nParticipated;
        // 20260928 ZJH ⑤a（Ruling ⑤-d）：右字段可空——空 = 拿左字段直接比上下限（两种取法都一样）；填了就必须是一个值
        const bool bHasRight = !r.strRight.isEmpty();
        const double dRight = bHasRight ? scalarOf(table, r.strRight, lstMissing, lstMulti) : 0.0;
        const std::function<double(double)> fnApply = [&r, bHasRight, dRight](double dLeft) {
            if (!bHasRight) return dLeft;                                                                // 右侧空：左值本身
            if (r.strOp == QStringLiteral("ratio")) return dRight != 0.0 ? dLeft / dRight : std::numeric_limits<double>::quiet_NaN();   // 除零 → NaN → 不通过
            return dLeft - dRight;
        };
        const QString strItemName = r.strName.isEmpty() ? QStringLiteral("规则%1").arg(i + 1) : r.strName;
        double dValue = std::numeric_limits<double>::quiet_NaN();
        if (r.strAgg.isEmpty() || r.strAgg == QLatin1String("none")) {
            dValue = fnApply(scalarOf(table, r.strLeft, lstMissing, lstMulti));                          // 只收单值（多值报配置错）
        } else if (!table.hasScalar(r.strLeft)) {
            lstMissing << r.strLeft;                                                                     // 多值取法：左字段缺键照旧是缺字段
        } else {
            QString strWhy;
            const QVariantList lstLeft = table.scalar(r.strLeft);
            // 20260928 ZJH ⑤b P5a：逐个检测写回的列表跳过这一轮没跑的个（空穴的 NG 只由源那一行报）
            dValue = aggregateRule(lstLeft, unrunMaskOf(table, r.strLeft, lstLeft.size()), r.strAgg, fnApply, r.dMin, r.dMax, r.strLeft, &strWhy);
            if (!strWhy.isEmpty()) lstAggWhy << QCoreApplication::translate("JudgeTool", "规则%1「%2」：%3").arg(i + 1).arg(strItemName, strWhy);
        }
        abi::CheckItem item;
        item.strName = strItemName;
        item.strSource = abi::ResultTable::keyOf(ctx.strNode, strValueKey);
        item.dValue = dValue; item.dMin = r.dMin; item.dMax = r.dMax;
        item.bOk = abi::CheckItem::inRange(dValue, r.dMin, r.dMax);
        bAll = bAll && item.bOk;
        vecItems.push_back(item);
        table.setScalar(ctx.strNode, strValueKey, {dValue});
    }
    // 20260927 ZJH ④：显式配置了却一项都没参与 → 判不合格（useNodes 为空且没有规则的老写法不在此列，行为不变）
    const bool bNothingToJudge = nConfigured > 0 && nParticipated == 0;
    if (bNothingToJudge) bAll = false;
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList(vecItems));
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bAll});
    if (!lstMissing.isEmpty()) ctx.strError = QCoreApplication::translate("JudgeTool", "缺字段：%1").arg(lstMissing.join(QLatin1String(", ")));
    // 20260928 ZJH ⑤a：多值另起一句（不混进「缺字段：」——那会说错原因），说清该怎么改
    if (!lstMulti.isEmpty()) {
        const QString strMulti = QCoreApplication::translate("JudgeTool", "多值字段：%1——规则只比一个数，改读单值字段（只是排第 1 的）").arg(lstMulti.join(QLatin1String(", ")));
        ctx.strError = ctx.strError.isEmpty() ? strMulti : ctx.strError + QCoreApplication::translate("JudgeTool", "；") + strMulti;
    }
    // 20260928 ZJH ⑤a P4：多值取法判不合格时说清第几个、超哪一侧（检查项只有一个值，看不出是料盘上哪一个）
    if (!lstAggWhy.isEmpty()) {
        const QString strAgg = lstAggWhy.join(QCoreApplication::translate("JudgeTool", "；"));
        ctx.strError = ctx.strError.isEmpty() ? strAgg : ctx.strError + QCoreApplication::translate("JudgeTool", "；") + strAgg;
    }
    if (bNothingToJudge) {
        if (!lstNoInstSrc.isEmpty() && !bBranchSkip) {
            // 20260928 ZJH ⑤b（Ruling ⑤b-f）：只因逐个检测的源一个都没有而无项可判。源自己已 NG（没找到 = 不通过、没跑成没写 ok）时
            // 不另写原因——一个根因一行红；源放行了空盘（个数下限 0）时点名源，判 NG（要放行得给判定加一条能判的项）
            bool bSourceNg = false;
            for (const QString& strSrc : lstNoInstSrc) {
                const QVariantList lstOk = table.scalar(abi::ResultTable::keyOf(strSrc, QLatin1String(abi::kFieldOk)));
                if (lstOk.isEmpty() || !lstOk.first().toBool()) bSourceNg = true;
            }
            ctx.strError = bSourceNg ? QString()
                                     : QCoreApplication::translate("JudgeTool", "逐个检测的「%1」一个都没找到，没有可判的项").arg(lstNoInstSrc.join(QCoreApplication::translate("JudgeTool", "」「")));
        } else {
            ctx.strError = QCoreApplication::translate("JudgeTool", "点名的节点这一件都不适用（条件没放行），没有可判的项");
        }
    }
    // 20260928 ZJH ⑤a：读到多值是**配置错**（多值字段接到了只收一个值的规则上）——报 ConfigError，现场一眼看出是配置而不是件的问题。
    // 按本件个数判：同一个错接，一个值的帧能过、多件的帧失败，文案点名本件几个，免得被当成偶发
    if (!lstMulti.isEmpty()) return abi::ToolStatus::ConfigError;
    return abi::ToolStatus::Ok;   // 20260903 ZJH 不通过是业务结果，不是故障；缺字段也只在 strError 说明
}
}
