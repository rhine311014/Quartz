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
// 20261031 ZJH 本节点自用的输出字段描述构造：没有单位参数，第四个参数是多行标志
abi::FieldDesc field(const char* szName, const char* szDisplay, int nType, bool bMulti = false) {
    // 20261031 ZJH 填名字、显示名、类型与多行标志后交出
    abi::FieldDesc f; f.strName = QLatin1String(szName); f.strDisplay = QString::fromUtf8(szDisplay); f.nType = nType; f.bMultiRow = bMulti; return f;
}
// 20260903 ZJH 取一个「节点.字段」的数值；缺键或非数值返回 NaN 并把键名记进 lstMissing
// 20260928 ZJH ⑤a：**多值不取第一个**——一图多件时「匹配.scores」有 N 个值，原先静默拿第 1 个（缺省按分数排 = 最好的那个）去比，
// 其余几个从来没判过。现在返回 NaN（规则判不合格）并把「键（本件 N 个）」记进 lstMulti，单独成句、状态报配置错；一个值的列表照常（单值即 N=1）
// 20260928 ZJH ⑤b P5a（R9）：「节点.字段」是逐个检测写回的列表时，哪几位这一轮没跑——同节点 oks 与它等长、该位是无效占位
//（空穴 / 只跑第 k 个时的其余个）。不是逐个的列表（匹配自己的 scores 等，没有 oks 或长度对不上）返回空 = 一个都不跳
QVector<bool> unrunMaskOf(const abi::ResultTable& table, const QString& strKey, qsizetype nLen) {
    const qsizetype nDot = strKey.lastIndexOf(QLatin1Char('.'));   // 按最后一个点切节点名（节点名可以带点）
    if (nDot <= 0) return {};  // 20261031 ZJH 没有点或点在开头：不是「节点.字段」，一个都不跳
    // 20261031 ZJH 取同节点的逐个结论列表 oks
    const QVariantList lstOks = table.scalar(abi::ResultTable::keyOf(strKey.left(nDot), QLatin1String(abi::kFieldOks)));
    if (lstOks.size() != nLen) return {};  // 20261031 ZJH 长度对不上：不是逐个写回的列表，一个都不跳
    QVector<bool> vec;                     // 20261031 ZJH 逐位的「没跑」标记
    vec.reserve(nLen);                     // 20261031 ZJH 按列表长度预留
    for (const QVariant& v : lstOks) vec << !v.isValid();  // 20261031 ZJH oks 里无效占位的那一位 = 这一轮没跑
    return vec;  // 20261031 ZJH 交出掩码
}

// 20261031 ZJH 取一个「节点.字段」的单值：缺键或不是数记进缺字段，多值记进多值，这两种都返回 NaN
double scalarOf(const abi::ResultTable& table, const QString& strKey, QStringList& lstMissing, QStringList& lstMulti) {
    // 20261031 ZJH 缺键：记进缺字段，返回 NaN
    if (!table.hasScalar(strKey)) { lstMissing << strKey; return std::numeric_limits<double>::quiet_NaN(); }
    const QVariantList lst = table.scalar(strKey);  // 20261031 ZJH 这个键的值列表
    // 20261031 ZJH 不止一个值：记进多值（点名本件几个），不取第一个
    if (lst.size() > 1) {
        // 20261031 ZJH 多值原因：键名加本件个数
        lstMulti << QCoreApplication::translate("JudgeTool", "%1（本件 %2 个）").arg(strKey).arg(lst.size());
        return std::numeric_limits<double>::quiet_NaN();  // 20261031 ZJH 返回 NaN，规则判不合格
    }
    bool bOk = false;  // 20261031 ZJH 能否转成数
    // 20261031 ZJH 空列表得 NaN，否则取唯一那个值转成数
    const double d = lst.isEmpty() ? std::numeric_limits<double>::quiet_NaN() : lst.first().toDouble(&bOk);
    // 20261031 ZJH 转不成数：记进缺字段，返回 NaN
    if (!bOk) { lstMissing << strKey; return std::numeric_limits<double>::quiet_NaN(); }
    return d;          // 20261031 ZJH 返回读到的数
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
    const double dNaN = std::numeric_limits<double>::quiet_NaN();  // 20261031 ZJH NaN 占位
    QVector<double> vecVal;   // 参与的值
    QVector<int> vecIdx;      // 它们在原列表里的下标（报原因用）
    vecVal.reserve(lst.size());  // 20261031 ZJH 按元素个数预留
    // 20261031 ZJH 逐个元素：跳过没跑的，合成后收集，遇到没量到的立即判不合格
    for (int i = 0; i < lst.size(); ++i) {
        if (i < vecSkip.size() && vecSkip[i]) continue;   // 这一轮没跑的个：不参与
        const QVariant& v = lst.at(i);                    // 20261031 ZJH 第 i 个元素
        bool bOk = false;  // 20261031 ZJH 能否转成数
        const double d = (v.typeId() == QMetaType::QString) ? dNaN : v.toDouble(&bOk);   // 文字不当数（toDouble 会静默得 0）
        // 20261031 ZJH 能转且不是 NaN 才按运算合成，否则记 NaN
        const double dV = (bOk && !std::isnan(d)) ? fnApply(d) : dNaN;
        // 20261031 ZJH 没量到或不是数：点名第几个，整条判不合格
        if (std::isnan(dV)) {
            // 多参数 arg 一次替换（节点名是用户起的，含「%2」时单参数连调会替进名字里去）
            *pWhy = QCoreApplication::translate("JudgeTool", "「%1」%2 个里第 %3 个没量到（或不是数）").arg(strRef, QString::number(lst.size()), QString::number(i + 1));
            return dNaN;  // 20261031 ZJH 返回 NaN，整条规则判不合格
        }
        vecVal.push_back(dV);  // 20261031 ZJH 收下合成后的值
        vecIdx.push_back(i);   // 20261031 ZJH 记下它在原列表里的下标
    }
    if (vecVal.isEmpty()) {   // 一个值都没有（空列表，或全是这一轮没跑的个）
        // 20261031 ZJH 原因点名字段，并提示「一个都没有才合格」该怎么做
        *pWhy = QCoreApplication::translate("JudgeTool", "「%1」这一件一个值都没有（没找到 / 没量到）——「一个都没有才合格」的缺陷请用那个节点自带的判定项").arg(strRef);
        return dNaN;          // 20261031 ZJH 返回 NaN，判不合格
    }
    // 挑出代表这一件的那个元素（下标），三种取法共用下面一段「超限就点名第几个」
    const bool bLoBounded = dMin > -1e9, bHiBounded = dMax < 1e9;
    int nWorst = 0;  // 20261031 ZJH 选中元素在参与值里的下标
    if (strAgg == QLatin1String("min")) {  // 20261031 ZJH 取最小档
        nWorst = static_cast<int>(std::min_element(vecVal.cbegin(), vecVal.cend()) - vecVal.cbegin());   // 取最小
    } else if (strAgg == QLatin1String("max")) {  // 20261031 ZJH 取最大档
        nWorst = static_cast<int>(std::max_element(vecVal.cbegin(), vecVal.cend()) - vecVal.cbegin());   // 取最大
    } else if (!bLoBounded && !bHiBounded) {   // all：最差的那个；两侧都不限时取最大
        nWorst = static_cast<int>(std::max_element(vecVal.cbegin(), vecVal.cend()) - vecVal.cbegin());   // 两侧都不限：取最大
    } else {  // 20261031 ZJH all 档且至少一侧设了限：找超限最多（或离限最近）的那个
        double dWorstViol = -std::numeric_limits<double>::infinity();  // 20261031 ZJH 目前最大的超出量
        // 20261031 ZJH 逐个算超出量，留下最大的那个
        for (int i = 0; i < vecVal.size(); ++i) {
            // 超出量（在限内为负 = 离限多远）：只算有限的一侧
            const double dViol = std::max(bLoBounded ? dMin - vecVal[i] : -std::numeric_limits<double>::infinity(),
                                          bHiBounded ? vecVal[i] - dMax : -std::numeric_limits<double>::infinity());
            if (dViol > dWorstViol) { dWorstViol = dViol; nWorst = i; }  // 20261031 ZJH 更大就换成它
        }
    }
    const double dWorst = vecVal[nWorst];  // 20261031 ZJH 代表这一件的那个值
    // 20261031 ZJH 它不在限内：写原因，点名第几个、超哪一侧
    if (!abi::CheckItem::inRange(dWorst, dMin, dMax)) {
        const QString strN = QString::number(lst.size()), strI = QString::number(vecIdx[nWorst] + 1), strV = QString::number(dWorst, 'g', 6);   // 20260928 ZJH ⑤b P5a：原列表的长度与序号
        // 20261031 ZJH 超上限与低于下限两种文案
        *pWhy = dWorst > dMax ? QCoreApplication::translate("JudgeTool", "「%1」%2 个里第 %3 个 %4，超上限 %5").arg(strRef, strN, strI, strV, QString::number(dMax, 'g', 6))
                              : QCoreApplication::translate("JudgeTool", "「%1」%2 个里第 %3 个 %4，低于下限 %5").arg(strRef, strN, strI, strV, QString::number(dMin, 'g', 6));
    }
    return dWorst;  // 20261031 ZJH 返回代表值（判定由调用方按上下限做）
}
}
// 20261031 ZJH 声明本节点写进结果表的输出字段：判定、4 个规则值、检查项与叠加
QVector<abi::FieldDesc> JudgeTool::outputFields() const {
    QVector<abi::FieldDesc> vec{field(abi::kFieldOk, "通过", QMetaType::Bool)};  // 20261031 ZJH 先放判定 ok
    // 20261031 ZJH 每槽一个规则值字段：rule1Value 到 rule4Value
    for (int i = 1; i <= JudgeParams::kRules; ++i) vec.push_back(field(QStringLiteral("rule%1Value").arg(i).toUtf8().constData(), "规则值", QMetaType::Double));
    vec.push_back(field(abi::kFieldItems, "检查项", QMetaType::QVariantList, true));  // 20261031 ZJH 检查项列表
    vec.push_back(field(abi::kFieldOverlay, "叠加", QMetaType::QVariantList, true));  // 20261031 ZJH 叠加列表
    vec[vec.size() - 2].nElemType = QMetaType::QVariantMap;   // 20260928 ZJH ⑤a（abi v3）：检查项 / 叠加是结构列表
    vec.last().nElemType = QMetaType::QVariantMap;            // 20261031 ZJH 叠加的元素也是结构
    return vec;  // 20261031 ZJH 交出字段表
}
// 20261031 ZJH 跑一帧判定：参与节点的 ok 全真且各规则在限内才通过。不通过是业务结果（状态 Ok），读到多值才报配置错
abi::ToolStatus JudgeTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();  // 20261031 ZJH 本帧的结果表
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});  // 20261031 ZJH 判定先记不通过
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});    // 20261031 ZJH 检查项清空
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});  // 20261031 ZJH 叠加清空
    QStringList lstMissing;  // 20261031 ZJH 缺字段的键名
    QStringList lstMulti;   // 20260928 ZJH ⑤a：规则读到的多值字段（「键（本件 N 个）」）
    QStringList lstAggWhy;  // 20260928 ZJH ⑤a P4：多值取法判不合格的原因（第几个、超哪一侧）
    // 20260903 ZJH 参与节点：显式列表，或结果表里所有带 .ok 的节点（自己除外）——不需要拓扑信息，上游跑过的都在表里
    QStringList lstNodes = m_params.useNodes();
    // 20261031 ZJH 没点名：收结果表里所有带 ok 的节点
    if (lstNodes.isEmpty()) {
        const QString strSuffix = QLatin1Char('.') + QLatin1String(abi::kFieldOk);  // 20261031 ZJH 「.ok」后缀
        // 20261031 ZJH 逐个标量键找以「.ok」结尾的
        for (const QString& strKey : table.scalarKeys()) {
            if (!strKey.endsWith(strSuffix)) continue;  // 20261031 ZJH 不是 ok 键：跳过
            const QString strNode = strKey.left(strKey.size() - strSuffix.size());  // 20261031 ZJH 去掉后缀得节点名
            if (strNode != ctx.strNode) lstNodes << strNode;                        // 20261031 ZJH 自己除外
        }
    }
    bool bAll = true;  // 20261031 ZJH 参与节点的 ok 是否全真
    // 20260927 ZJH ④ 条件跳过（J2：随分支没走的节点不参与）：显式配置了几项、真正参与了几项。
    // 显式配置了却一项都没参与（点名的节点这一件全都不适用）→ 判不合格——没得判就说没得判，不能静默放行
    int nConfigured = 0, nParticipated = 0;
    const bool bExplicitNodes = !m_params.useNodes().isEmpty();  // 20261031 ZJH 显式点名了参与节点
    // 20260928 ZJH ⑤b R6：不参与的原因有两种——条件没放行（branch 标记）、逐个检测的源这一件一个都没有（noinstance 标记，区内「没有可测」）。
    // 「没有可判的项」的文案按它分：后者点名源（Ruling ⑤b-f）
    QStringList lstNoInstSrc;    // 这一件「没有可测」的逐个检测源（去重、按出现顺序）
    bool bBranchSkip = false;    // 有没有按「条件没放行」不参与的
    // 20261031 ZJH 记下一个节点为什么不参与：条件没放行，或逐个检测的源一个都没有
    const auto noteSkip = [&table, &lstNoInstSrc, &bBranchSkip](const QString& strNode) {
        const QString strSrc = abi::noInstanceSourceOf(table, strNode);  // 20261031 ZJH 是「没有可测」标记就取源节点名，否则空
        if (strSrc.isEmpty()) {   // branch 标记
            bBranchSkip = true;   // 20261031 ZJH 有条件没放行的
            return;               // 20261031 ZJH 记完返回
        }
        if (!lstNoInstSrc.contains(strSrc)) lstNoInstSrc << strSrc;  // 20261031 ZJH 记下这个源（去重）
    };
    // 20261031 ZJH 逐个参与节点看它的 ok
    for (const QString& strNode : lstNodes) {
        if (bExplicitNodes) ++nConfigured;  // 20261031 ZJH 显式点名的才计入配置项数
        // 20260927 ZJH ④：不适用（条件没放行，引擎写了 branch 标记）的节点不参与：不算失败、不进缺字段。
        // **停用的节点不在此列**（Ruling ④-c）：点名的停用节点照旧当不通过——放宽会让「停用被点名的节点」绕开 J1
        if (abi::isBranchSkipped(table, strNode)) {
            noteSkip(strNode);  // 20261031 ZJH 记下不参与的原因
            continue;
        }
        ++nParticipated;        // 20261031 ZJH 这个节点适用，记为参与一项
        const QString strKey = abi::ResultTable::keyOf(strNode, QLatin1String(abi::kFieldOk));  // 20261031 ZJH 这个节点的 ok 键
        if (!table.hasScalar(strKey)) { bAll = false; lstMissing << strKey; continue; }   // 点名的节点没跑/没 ok：当不通过
        const QVariantList lst = table.scalar(strKey);  // 20261031 ZJH 它的 ok 值
        if (lst.isEmpty() || !lst.first().toBool()) bAll = false;  // 20261031 ZJH 空或为假：不通过
    }
    // 20260927 ZJH ④：规则的一侧读的节点不适用、或读的是某条没参与的规则的值（ruleNValue 为空列表）→ 这条规则不参与
    const auto fnSideSkipped = [&table, &noteSkip](const QString& strRef) {
        const qsizetype nDot = strRef.lastIndexOf(QLatin1Char('.'));   // 20260929 ZJH 「节点.字段」里最后一个点的位置
        if (nDot <= 0) return false;   // 不是「节点.字段」：交给 scalarOf 照旧报缺字段
        // 20261031 ZJH 读的节点不适用：这条规则不参与
        if (abi::isBranchSkipped(table, strRef.left(nDot))) {
            noteSkip(strRef.left(nDot));   // 20260928 ZJH ⑤b：记下是哪种不参与
            return true;                   // 20261031 ZJH 不参与
        }
        const QString strField = strRef.mid(nDot + 1);  // 20261031 ZJH 字段名
        // 只认判定规则值：别的字段是空列表（一个斑点都没找到）照旧读成 NaN 判不合格——那是真没量到，不能当不参与放过去
        if (strField.startsWith(QLatin1String("rule")) && strField.endsWith(QLatin1String("Value")) && table.hasScalar(strRef)) {
            return table.scalar(strRef).isEmpty();      // 20261031 ZJH 读的那条规则没参与（值为空列表）才算不参与
        }
        return false;  // 20261031 ZJH 其余照常参与
    };
    QVector<abi::CheckItem> vecItems;  // 20261031 ZJH 本节点的检查项（每条参与的规则一项）
    // 20261031 ZJH 逐槽算规则
    for (int i = 0; i < JudgeParams::kRules; ++i) {
        const JudgeRule& r = m_params.rules()[static_cast<size_t>(i)];  // 20261031 ZJH 本槽规则
        const QString strValueKey = QStringLiteral("rule%1Value").arg(i + 1);  // 20261031 ZJH 本槽规则值的字段名
        // 20261031 ZJH 空槽：值写空列表，跳过
        if (r.empty()) { table.setScalar(ctx.strNode, strValueKey, {}); continue; }
        ++nConfigured;  // 20261031 ZJH 非空槽算一项显式配置
        if (fnSideSkipped(r.strLeft) || fnSideSkipped(r.strRight)) {   // 20260927 ZJH ④：不参与——不出检查项，值写空列表（读它的规则随之不参与）
            table.setScalar(ctx.strNode, strValueKey, {});             // 20261031 ZJH 不参与：值写空列表
            continue;
        }
        ++nParticipated;  // 20261031 ZJH 两侧都适用，这条规则参与判定
        // 20260928 ZJH ⑤a（Ruling ⑤-d）：右字段可空——空 = 拿左字段直接比上下限（两种取法都一样）；填了就必须是一个值
        const bool bHasRight = !r.strRight.isEmpty();
        // 20261031 ZJH 填了右字段才读右值（必须是单值），没填记 0 不用
        const double dRight = bHasRight ? scalarOf(table, r.strRight, lstMissing, lstMulti) : 0.0;
        // 20261031 ZJH 合成函数：左值按运算与右值算出规则值
        const std::function<double(double)> fnApply = [&r, bHasRight, dRight](double dLeft) {
            if (!bHasRight) return dLeft;                                                                // 右侧空：左值本身
            if (r.strOp == QStringLiteral("ratio")) return dRight != 0.0 ? dLeft / dRight : std::numeric_limits<double>::quiet_NaN();   // 除零 → NaN → 不通过
            return dLeft - dRight;  // 20261031 ZJH 差值：左减右
        };
        // 20261031 ZJH 检查项显示名，没填就叫「规则 N」
        const QString strItemName = r.strName.isEmpty() ? QStringLiteral("规则%1").arg(i + 1) : r.strName;
        double dValue = std::numeric_limits<double>::quiet_NaN();  // 20261031 ZJH 规则值，算不出时 NaN
        // 20261031 ZJH 只收单值档（老方案缺键也落这档）
        if (r.strAgg.isEmpty() || r.strAgg == QLatin1String("none")) {
            dValue = fnApply(scalarOf(table, r.strLeft, lstMissing, lstMulti));                          // 只收单值（多值报配置错）
        } else if (!table.hasScalar(r.strLeft)) {                  // 20261031 ZJH 多值取法档，左字段缺键
            lstMissing << r.strLeft;                                                                     // 多值取法：左字段缺键照旧是缺字段
        } else {  // 20261031 ZJH 多值取法档：逐个合成再收成一个数
            QString strWhy;  // 20261031 ZJH 判不合格的原因
            const QVariantList lstLeft = table.scalar(r.strLeft);  // 20261031 ZJH 左字段的值列表
            // 20260928 ZJH ⑤b P5a：逐个检测写回的列表跳过这一轮没跑的个（空穴的 NG 只由源那一行报）
            dValue = aggregateRule(lstLeft, unrunMaskOf(table, r.strLeft, lstLeft.size()), r.strAgg, fnApply, r.dMin, r.dMax, r.strLeft, &strWhy);
            // 20261031 ZJH 有原因就带上规则号与显示名记下
            if (!strWhy.isEmpty()) lstAggWhy << QCoreApplication::translate("JudgeTool", "规则%1「%2」：%3").arg(i + 1).arg(strItemName, strWhy);
        }
        abi::CheckItem item;  // 20261031 ZJH 本条规则的检查项
        item.strName = strItemName;  // 20261031 ZJH 显示名
        item.strSource = abi::ResultTable::keyOf(ctx.strNode, strValueKey);  // 20261031 ZJH 来源字段：本节点的规则值
        item.dValue = dValue; item.dMin = r.dMin; item.dMax = r.dMax;        // 20261031 ZJH 值与上下限
        item.bOk = abi::CheckItem::inRange(dValue, r.dMin, r.dMax);          // 20261031 ZJH NaN 判不合格
        bAll = bAll && item.bOk;  // 20261031 ZJH 总判定再与上本条
        vecItems.push_back(item);  // 20261031 ZJH 收进检查项
        table.setScalar(ctx.strNode, strValueKey, {dValue});                 // 20261031 ZJH 规则值写进结果表
    }
    // 20260927 ZJH ④：显式配置了却一项都没参与 → 判不合格（useNodes 为空且没有规则的老写法不在此列，行为不变）
    const bool bNothingToJudge = nConfigured > 0 && nParticipated == 0;
    if (bNothingToJudge) bAll = false;  // 20261031 ZJH 没得判就判不合格
    // 20261031 ZJH 检查项写进结果表
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList(vecItems));
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {bAll});  // 20261031 ZJH 本节点判定
    // 20261031 ZJH 有缺字段就点名，写进错误串
    if (!lstMissing.isEmpty()) ctx.strError = QCoreApplication::translate("JudgeTool", "缺字段：%1").arg(lstMissing.join(QLatin1String(", ")));
    // 20260928 ZJH ⑤a：多值另起一句（不混进「缺字段：」——那会说错原因），说清该怎么改
    if (!lstMulti.isEmpty()) {
        // 20261031 ZJH 多值原因与改法
        const QString strMulti = QCoreApplication::translate("JudgeTool", "多值字段：%1——规则只比一个数，改读单值字段（只是排第 1 的）").arg(lstMulti.join(QLatin1String(", ")));
        // 20261031 ZJH 已有错误串就用分号接在后面
        ctx.strError = ctx.strError.isEmpty() ? strMulti : ctx.strError + QCoreApplication::translate("JudgeTool", "；") + strMulti;
    }
    // 20260928 ZJH ⑤a P4：多值取法判不合格时说清第几个、超哪一侧（检查项只有一个值，看不出是料盘上哪一个）
    if (!lstAggWhy.isEmpty()) {
        // 20261031 ZJH 多条原因用分号拼成一句
        const QString strAgg = lstAggWhy.join(QCoreApplication::translate("JudgeTool", "；"));
        // 20261031 ZJH 已有错误串就用分号接在后面
        ctx.strError = ctx.strError.isEmpty() ? strAgg : ctx.strError + QCoreApplication::translate("JudgeTool", "；") + strAgg;
    }
    // 20261031 ZJH 没得判时说清原因
    if (bNothingToJudge) {
        // 20261031 ZJH 只因逐个检测的源一个都没有（没有条件没放行的）
        if (!lstNoInstSrc.isEmpty() && !bBranchSkip) {
            // 20260928 ZJH ⑤b（Ruling ⑤b-f）：只因逐个检测的源一个都没有而无项可判。源自己已 NG（没找到 = 不通过、没跑成没写 ok）时
            // 不另写原因——一个根因一行红；源放行了空盘（个数下限 0）时点名源，判 NG（要放行得给判定加一条能判的项）
            bool bSourceNg = false;
            // 20261031 ZJH 逐个源看它自己判没判 NG
            for (const QString& strSrc : lstNoInstSrc) {
                // 20261031 ZJH 源的 ok
                const QVariantList lstOk = table.scalar(abi::ResultTable::keyOf(strSrc, QLatin1String(abi::kFieldOk)));
                if (lstOk.isEmpty() || !lstOk.first().toBool()) bSourceNg = true;  // 20261031 ZJH 空或为假：源自己已 NG
            }
            // 20261031 ZJH 源已 NG 不另写原因，否则点名源
            ctx.strError = bSourceNg ? QString()
                                     : QCoreApplication::translate("JudgeTool", "逐个检测的「%1」一个都没找到，没有可判的项").arg(lstNoInstSrc.join(QCoreApplication::translate("JudgeTool", "」「")));
        } else {  // 20261031 ZJH 其余情况，多为有条件没放行
            // 20261031 ZJH 点名的节点这一件都不适用
            ctx.strError = QCoreApplication::translate("JudgeTool", "点名的节点这一件都不适用（条件没放行），没有可判的项");
        }
    }
    // 20260928 ZJH ⑤a：读到多值是**配置错**（多值字段接到了只收一个值的规则上）——报 ConfigError，现场一眼看出是配置而不是件的问题。
    // 按本件个数判：同一个错接，一个值的帧能过、多件的帧失败，文案点名本件几个，免得被当成偶发
    if (!lstMulti.isEmpty()) return abi::ToolStatus::ConfigError;
    return abi::ToolStatus::Ok;   // 20260903 ZJH 不通过是业务结果，不是故障；缺字段也只在 strError 说明
}
}
