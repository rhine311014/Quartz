#include "JudgeTool.h"
#include "CheckItem.h"
#include "Overlay.h"
#include <QMetaType>
#include <QStringList>
#include <cmath>
#include <limits>
namespace quartz::tools {
namespace {
abi::FieldDesc field(const char* szName, const char* szDisplay, int nType, bool bMulti = false) {
    abi::FieldDesc f; f.strName = QLatin1String(szName); f.strDisplay = QString::fromUtf8(szDisplay); f.nType = nType; f.bMultiRow = bMulti; return f;
}
// 20260903 ZJH 取一个「节点.字段」的数值；缺键或非数值返回 NaN 并把键名记进 lstMissing
// 20260928 ZJH ⑤a：**多值不取第一个**——一图多件时「匹配.scores」有 N 个值，原先静默拿第 1 个（缺省按分数排 = 最好的那个）去比，
// 其余几个从来没判过。现在返回 NaN（规则判不合格）并把「键（本件 N 个）」记进 lstMulti，单独成句、状态报配置错；一个值的列表照常（单值即 N=1）
double scalarOf(const abi::ResultTable& table, const QString& strKey, QStringList& lstMissing, QStringList& lstMulti) {
    if (!table.hasScalar(strKey)) { lstMissing << strKey; return std::numeric_limits<double>::quiet_NaN(); }
    const QVariantList lst = table.scalar(strKey);
    if (lst.size() > 1) {
        lstMulti << QStringLiteral("%1（本件 %2 个）").arg(strKey).arg(lst.size());
        return std::numeric_limits<double>::quiet_NaN();
    }
    bool bOk = false;
    const double d = lst.isEmpty() ? std::numeric_limits<double>::quiet_NaN() : lst.first().toDouble(&bOk);
    if (!bOk) { lstMissing << strKey; return std::numeric_limits<double>::quiet_NaN(); }
    return d;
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
    for (const QString& strNode : lstNodes) {
        if (bExplicitNodes) ++nConfigured;
        // 20260927 ZJH ④：不适用（条件没放行，引擎写了 branch 标记）的节点不参与：不算失败、不进缺字段。
        // **停用的节点不在此列**（Ruling ④-c）：点名的停用节点照旧当不通过——放宽会让「停用被点名的节点」绕开 J1
        if (abi::isBranchSkipped(table, strNode)) continue;
        ++nParticipated;
        const QString strKey = abi::ResultTable::keyOf(strNode, QLatin1String(abi::kFieldOk));
        if (!table.hasScalar(strKey)) { bAll = false; lstMissing << strKey; continue; }   // 点名的节点没跑/没 ok：当不通过
        const QVariantList lst = table.scalar(strKey);
        if (lst.isEmpty() || !lst.first().toBool()) bAll = false;
    }
    // 20260927 ZJH ④：规则的一侧读的节点不适用、或读的是某条没参与的规则的值（ruleNValue 为空列表）→ 这条规则不参与
    const auto fnSideSkipped = [&table](const QString& strRef) {
        const int nDot = strRef.lastIndexOf(QLatin1Char('.'));
        if (nDot <= 0) return false;   // 不是「节点.字段」：交给 scalarOf 照旧报缺字段
        if (abi::isBranchSkipped(table, strRef.left(nDot))) return true;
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
        const double dLeft = scalarOf(table, r.strLeft, lstMissing, lstMulti);
        const double dRight = scalarOf(table, r.strRight, lstMissing, lstMulti);
        double dValue = std::numeric_limits<double>::quiet_NaN();
        if (r.strOp == QStringLiteral("ratio")) { if (dRight != 0.0) dValue = dLeft / dRight; }   // 除零 → NaN → 不通过
        else dValue = dLeft - dRight;
        abi::CheckItem item;
        item.strName = r.strName.isEmpty() ? QStringLiteral("规则%1").arg(i + 1) : r.strName;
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
    if (!lstMissing.isEmpty()) ctx.strError = QStringLiteral("缺字段：%1").arg(lstMissing.join(QLatin1String(", ")));
    // 20260928 ZJH ⑤a：多值另起一句（不混进「缺字段：」——那会说错原因），说清该怎么改
    if (!lstMulti.isEmpty()) {
        const QString strMulti = QStringLiteral("多值字段：%1——规则只比一个数，改读单值字段（只是排第 1 的）").arg(lstMulti.join(QLatin1String(", ")));
        ctx.strError = ctx.strError.isEmpty() ? strMulti : ctx.strError + QStringLiteral("；") + strMulti;
    }
    if (bNothingToJudge) ctx.strError = QStringLiteral("点名的节点这一件都不适用（条件没放行），没有可判的项");
    // 20260928 ZJH ⑤a：读到多值是**配置错**（多值字段接到了只收一个值的规则上）——报 ConfigError，现场一眼看出是配置而不是件的问题。
    // 按本件个数判：同一个错接，一个值的帧能过、多件的帧失败，文案点名本件几个，免得被当成偶发
    if (!lstMulti.isEmpty()) return abi::ToolStatus::ConfigError;
    return abi::ToolStatus::Ok;   // 20260903 ZJH 不通过是业务结果，不是故障；缺字段也只在 strError 说明
}
}
