#include "CalcTool.h"
#include "CheckItem.h"
#include "ToolHelpers.h"   // field / listField
#include <QMetaType>
#include <limits>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
namespace quartz::tools {

QVector<abi::FieldDesc> CalcTool::outputFields() const {
    QVector<abi::FieldDesc> vec{field(abi::kFieldOk, "通过", QMetaType::Bool)};
    // 20260929 ZJH values：按规则序，不适用 / 算不出的记 NaN（轴 rule）；items 会跳过不适用的规则，长度不同，不共轴
    vec.push_back(listField("values", "规则值", QMetaType::Double, "", "rule"));
    for (int i = 1; i <= CalcParams::kValueSlots; ++i) {
        const QByteArray baName = QStringLiteral("value%1").arg(i).toUtf8();
        const QByteArray baDisplay = QStringLiteral("第 %1 条规则的值").arg(i).toUtf8();
        vec.push_back(field(baName.constData(), baDisplay.constData(), QMetaType::Double));   // 固定槽（裁定 P5-f）
    }
    vec.push_back(listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap));
    return vec;
}

abi::ToolStatus CalcTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();
    const QString& strNode = ctx.strNode;
    // 20260929 ZJH 先写保守值：不通过、没有检查项、没有值——下面任何一条提前返回都不会留下上一轮的「通过」（单跑沿用上一轮的表时尤其要紧）
    table.setScalar(strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(strNode, QLatin1String(abi::kFieldItems), {});
    table.setScalar(strNode, QStringLiteral("values"), {});
    for (int i = 1; i <= CalcParams::kValueSlots; ++i) table.setScalar(strNode, QStringLiteral("value%1").arg(i), {});
    if (!m_params.rulesError().isEmpty()) {   // 整段规则写坏了（不是 JSON 数组）：配置错
        ctx.strError = m_params.rulesError();
        return abi::ToolStatus::ConfigError;
    }
    const QVector<CalcRule>& rules = m_params.rules();
    if (rules.isEmpty()) {   // 没配规则：没什么可判
        table.setScalar(strNode, QLatin1String(abi::kFieldOk), {true});
        return abi::ToolStatus::Ok;
    }
    // 20260929 ZJH 引用怎么取：分支没走到的节点这一件不适用；结果表里没有就是缺（求值时报「结果表里没有」）
    const expr::Resolver fnResolve = [&table](const expr::Reference& ref, QVariantList* pValues, QString*) {
        if (abi::isBranchSkipped(table, ref.strNode)) return expr::Lookup::Skipped;
        if (!table.hasScalar(ref.strKey)) return expr::Lookup::Missing;
        *pValues = table.scalar(ref.strKey);
        return expr::Lookup::Found;
    };
    const double dNaN = std::numeric_limits<double>::quiet_NaN();
    QVector<abi::CheckItem> vecItems;   // 每条参与的规则一个检查项
    QVariantList lstValues;             // 按规则序的值
    QStringList lstWhy;                 // 各条的原因（进 ctx.strError）
    bool bAllOk = true;                 // NG 级规则全合格
    bool bConfig = false;               // 有规则写错 / 类型不对
    int nParticipated = 0;              // 真正参与判的条数（不适用的不算）
    for (int i = 0; i < rules.size(); ++i) {
        const CalcRule& r = rules[i];
        const QString strItemName = r.strName.isEmpty() ? QStringLiteral("规则%1").arg(i + 1) : r.strName;
        double dValue = dNaN;
        bool bOk = false;
        bool bRuleConfig = false;   // 20260929 ZJH P5d：这一条写错了 / 类型不对（要改规则，不是这一件的数据）——不分级别（裁定 P5-m）
        QString strWhy;
        if (!r.pProg) {   // 这条写错了（应用参数时记下的原因）
            strWhy = r.strError;
            bRuleConfig = true;
        } else {
            expr::Value v;
            expr::Error e;
            const expr::EvalStatus st = r.pProg->evaluate(fnResolve, &v, &e);
            if (st == expr::EvalStatus::Skipped) {   // 不适用：不出检查项、不判 NG，值槽留空
                lstValues << dNaN;
                continue;
            }
            if (st == expr::EvalStatus::Error) {
                strWhy = QCoreApplication::translate("CalcTool", "「%1」：%2").arg(strItemName, e.toString());
                if (e.bConfig) bRuleConfig = true;   // 类型不对、多值进标量……要改规则；除以 0、缺值是这一件的数据
            } else if (v.kind == expr::ValueKind::Number) {
                dValue = v.dNum;
                bOk = abi::CheckItem::inRange(dValue, r.dMin, r.dMax);
            } else if (v.kind == expr::ValueKind::Bool) {
                dValue = v.bVal ? 1.0 : 0.0;   // 真 = 合格（上下限不看）
                bOk = v.bVal;
            } else {
                strWhy = QCoreApplication::translate("CalcTool", "「%1」的结果要是数或真假（算出来的是文字）").arg(strItemName);
                bRuleConfig = true;
            }
        }
        bConfig = bConfig || bRuleConfig;   // 20260929 ZJH P5d：有一条写错就报配置错（同 P5b）
        ++nParticipated;
        abi::CheckItem item;
        item.strName = strItemName;
        item.strSource = abi::ResultTable::keyOf(strNode, i < CalcParams::kValueSlots ? QStringLiteral("value%1").arg(i + 1) : QStringLiteral("values"));
        item.dValue = dValue;
        item.dMin = r.dMin;
        item.dMax = r.dMax;
        item.strUnit = r.strUnit;
        const bool bWarnOnly = r.bWarn && !bRuleConfig;   // 20260929 ZJH P5d：提示级只管越限与这一件的数据问题；写错的规则不分级别（裁定 P5-m）
        if (bWarnOnly) {
            // 20260929 ZJH Warn 级：越限 / 算不出只提示、不进 ok，工位结论不变（裁定 P5-g）。P5d：检查项仍合格（老的读者一律当合格）、标上提示（裁定 P5-l）；
            // 越限一目了然（值与范围都在）不另写说明，算不出的说明写原因
            item.bOk = true;
            item.bWarn = !bOk;
            item.strNote = strWhy;
        } else {
            item.bOk = bOk;
            bAllOk = bAllOk && bOk;
            if (!strWhy.isEmpty()) item.strNote = strWhy;
        }
        // 20260929 ZJH P5d：节点原因只收「为什么不合格 / 哪条写错了」——提示的原因挂在它自己的检查项上（裁定 P5-m），不然运行画面会多出一行「说明」
        if (!strWhy.isEmpty() && !bWarnOnly) lstWhy << strWhy;
        vecItems.push_back(item);
        lstValues << dValue;
        if (i < CalcParams::kValueSlots) table.setScalar(strNode, QStringLiteral("value%1").arg(i + 1), {dValue});
    }
    // 20260929 ZJH 配了规则却一条都没参与（引用的节点这一件都不适用）→ 判不合格：没得判就说没得判（同判定节点的 J2）
    if (nParticipated == 0) {
        bAllOk = false;
        lstWhy << QCoreApplication::translate("CalcTool", "规则引用的节点这一件都不适用（条件没放行），没有可判的项");
    }
    table.setScalar(strNode, QStringLiteral("values"), lstValues);
    table.setScalar(strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList(vecItems));
    table.setScalar(strNode, QLatin1String(abi::kFieldOk), {bAllOk});
    if (!lstWhy.isEmpty()) ctx.strError = lstWhy.join(QCoreApplication::translate("CalcTool", "；"));
    return bConfig ? abi::ToolStatus::ConfigError : abi::ToolStatus::Ok;   // 不通过是业务结果，不是故障；写错的规则才是配置错
}

}
