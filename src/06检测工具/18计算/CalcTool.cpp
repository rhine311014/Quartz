#include "CalcTool.h"
#include "CheckItem.h"
#include "ToolHelpers.h"   // field / listField
#include <QMetaType>
#include <limits>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
namespace quartz::tools {

// 20261031 ZJH 声明本节点的输出字段：ok、按规则序的 values、value1 到 value8 固定槽、检查项
QVector<abi::FieldDesc> CalcTool::outputFields() const {
    QVector<abi::FieldDesc> vec{field(abi::kFieldOk, "通过", QMetaType::Bool)};  // 20261031 ZJH 先放整体判定 ok
    // 20260929 ZJH values：按规则序，不适用 / 算不出的记 NaN（轴 rule）；items 会跳过不适用的规则，长度不同，不共轴
    vec.push_back(listField("values", "规则值", QMetaType::Double, "", "rule"));
    // 20261031 ZJH 逐个声明固定槽 value1 到 value8
    for (int i = 1; i <= CalcParams::kValueSlots; ++i) {
        const QByteArray baName = QStringLiteral("value%1").arg(i).toUtf8();                  // 20261031 ZJH 字段名 valueN（转成 UTF-8 给 field 用）
        const QByteArray baDisplay = QStringLiteral("第 %1 条规则的值").arg(i).toUtf8();            // 20261031 ZJH 显示名「第 N 条规则的值」
        vec.push_back(field(baName.constData(), baDisplay.constData(), QMetaType::Double));   // 固定槽（裁定 P5-f）
    }
    vec.push_back(listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap));                // 20261031 ZJH 最后放检查项列表
    return vec;  // 20261031 ZJH 交回字段声明
}

// 20261031 ZJH 跑一帧：逐条规则求值、判上下限，汇总成检查项与整体判定
abi::ToolStatus CalcTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();  // 20261031 ZJH 本帧的结果表
    const QString& strNode = ctx.strNode;   // 20261031 ZJH 本节点名
    // 20260929 ZJH 先写保守值：不通过、没有检查项、没有值——下面任何一条提前返回都不会留下上一轮的「通过」（单跑沿用上一轮的表时尤其要紧）
    table.setScalar(strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(strNode, QLatin1String(abi::kFieldItems), {});  // 20261031 ZJH 检查项清空
    table.setScalar(strNode, QStringLiteral("values"), {});         // 20261031 ZJH 按规则序的值清空
    // 20261031 ZJH 八个固定槽清空
    for (int i = 1; i <= CalcParams::kValueSlots; ++i) table.setScalar(strNode, QStringLiteral("value%1").arg(i), {});
    if (!m_params.rulesError().isEmpty()) {   // 整段规则写坏了（不是 JSON 数组）：配置错
        ctx.strError = m_params.rulesError();                       // 20261031 ZJH 原因照写
        return abi::ToolStatus::ConfigError;                        // 20261031 ZJH 按配置错返回
    }
    const QVector<CalcRule>& rules = m_params.rules();              // 20261031 ZJH 解析出的规则
    if (rules.isEmpty()) {   // 没配规则：没什么可判
        table.setScalar(strNode, QLatin1String(abi::kFieldOk), {true});  // 20261031 ZJH 没规则判通过
        return abi::ToolStatus::Ok;  // 20261031 ZJH 正常返回
    }
    // 20260929 ZJH 引用怎么取：分支没走到的节点这一件不适用；结果表里没有就是缺（求值时报「结果表里没有」）
    const expr::Resolver fnResolve = [&table](const expr::Reference& ref, QVariantList* pValues, QString*) {
        if (abi::isBranchSkipped(table, ref.strNode)) return expr::Lookup::Skipped;  // 20261031 ZJH 引用的节点这一件被分支跳过：不适用
        if (!table.hasScalar(ref.strKey)) return expr::Lookup::Missing;              // 20261031 ZJH 结果表里没有这个键：缺值
        *pValues = table.scalar(ref.strKey);  // 20261031 ZJH 交出结果表里的那一串值
        return expr::Lookup::Found;           // 20261031 ZJH 取到了
    };
    const double dNaN = std::numeric_limits<double>::quiet_NaN();  // 20261031 ZJH 不适用、算不出时的读数
    QVector<abi::CheckItem> vecItems;   // 每条参与的规则一个检查项
    QVariantList lstValues;             // 按规则序的值
    QStringList lstWhy;                 // 各条的原因（进 ctx.strError）
    bool bAllOk = true;                 // NG 级规则全合格
    bool bConfig = false;               // 有规则写错 / 类型不对
    int nParticipated = 0;              // 真正参与判的条数（不适用的不算）
    // 20261031 ZJH 逐条规则求值
    for (int i = 0; i < rules.size(); ++i) {
        const CalcRule& r = rules[i];   // 20261031 ZJH 第 i 条规则
        // 20261031 ZJH 检查项名：规则名为空时用「规则N」
        const QString strItemName = r.strName.isEmpty() ? QStringLiteral("规则%1").arg(i + 1) : r.strName;
        double dValue = dNaN;       // 20261031 ZJH 这条的读数，先置 NaN
        bool bOk = false;           // 20261031 ZJH 这条合格没有
        bool bRuleConfig = false;   // 20260929 ZJH P5d：这一条写错了 / 类型不对（要改规则，不是这一件的数据）——不分级别（裁定 P5-m）
        QString strWhy;   // 20261031 ZJH 这条的原因（不合格、写错）
        if (!r.pProg) {   // 这条写错了（应用参数时记下的原因）
            strWhy = r.strError;    // 20261031 ZJH 用解析时记下的原因
            bRuleConfig = true;     // 20261031 ZJH 写错的规则算配置错
        } else {                    // 20261031 ZJH 规则能跑：求值
            expr::Value v;          // 20261031 ZJH 求值结果
            expr::Error e;          // 20261031 ZJH 求值出错的位置与原因
            // 20261031 ZJH 按结果表取引用求值
            const expr::EvalStatus st = r.pProg->evaluate(fnResolve, &v, &e);
            if (st == expr::EvalStatus::Skipped) {   // 不适用：不出检查项、不判 NG，值槽留空
                lstValues << dNaN;                   // 20261031 ZJH 值槽记 NaN
                continue;
            }
            // 20261031 ZJH 求值出错：记下原因
            if (st == expr::EvalStatus::Error) {
                // 20261031 ZJH 原因前面带规则名
                strWhy = QCoreApplication::translate("CalcTool", "「%1」：%2").arg(strItemName, e.toString());
                if (e.bConfig) bRuleConfig = true;   // 类型不对、多值进标量……要改规则；除以 0、缺值是这一件的数据
            } else if (v.kind == expr::ValueKind::Number) {  // 20261031 ZJH 结果是数：按上下限判
                dValue = v.dNum;                     // 20261031 ZJH 读数就是算出的数
                bOk = abi::CheckItem::inRange(dValue, r.dMin, r.dMax);  // 20261031 ZJH 落在上下限内才合格
            } else if (v.kind == expr::ValueKind::Bool) {               // 20261031 ZJH 结果是真假：真 = 合格
                dValue = v.bVal ? 1.0 : 0.0;   // 真 = 合格（上下限不看）
                bOk = v.bVal;                  // 20261031 ZJH 真即合格
            } else {  // 20261031 ZJH 其余种类（文字等）：判不了，算配置错
                // 20261031 ZJH 原因：结果要是数或真假
                strWhy = QCoreApplication::translate("CalcTool", "「%1」的结果要是数或真假（算出来的是文字）").arg(strItemName);
                bRuleConfig = true;         // 20261031 ZJH 算配置错
            }
        }
        bConfig = bConfig || bRuleConfig;   // 20260929 ZJH P5d：有一条写错就报配置错（同 P5b）
        ++nParticipated;                    // 20261031 ZJH 参与判的条数加一
        abi::CheckItem item;                // 20261031 ZJH 这条的检查项
        item.strName = strItemName;         // 20261031 ZJH 检查项名
        // 20261031 ZJH 来源字段：前八条指向固定槽，之后指向 values
        item.strSource = abi::ResultTable::keyOf(strNode, i < CalcParams::kValueSlots ? QStringLiteral("value%1").arg(i + 1) : QStringLiteral("values"));
        item.dValue = dValue;               // 20261031 ZJH 读数
        item.dMin = r.dMin;                 // 20261031 ZJH 下限
        item.dMax = r.dMax;                 // 20261031 ZJH 上限
        item.strUnit = r.strUnit;           // 20261031 ZJH 单位（显示用）
        const bool bWarnOnly = r.bWarn && !bRuleConfig;   // 20260929 ZJH P5d：提示级只管越限与这一件的数据问题；写错的规则不分级别（裁定 P5-m）
        // 20261031 ZJH 提示级：越限只提示，不进整体判定
        if (bWarnOnly) {
            // 20260929 ZJH Warn 级：越限 / 算不出只提示、不进 ok，工位结论不变（裁定 P5-g）。P5d：检查项仍合格（老的读者一律当合格）、标上提示（裁定 P5-l）；
            // 越限一目了然（值与范围都在）不另写说明，算不出的说明写原因
            item.bOk = true;
            item.bWarn = !bOk;  // 20261031 ZJH 不合格就标上提示
            item.strNote = strWhy;  // 20261031 ZJH 算不出的原因挂在这一项上
        } else {                    // 20261031 ZJH NG 级：照实判
            item.bOk = bOk;         // 20261031 ZJH 合格与否照实写
            bAllOk = bAllOk && bOk;  // 20261031 ZJH 进整体判定
            if (!strWhy.isEmpty()) item.strNote = strWhy;  // 20261031 ZJH 有原因就挂在这一项上
        }
        // 20260929 ZJH P5d：节点原因只收「为什么不合格 / 哪条写错了」——提示的原因挂在它自己的检查项上（裁定 P5-m），不然运行画面会多出一行「说明」
        if (!strWhy.isEmpty() && !bWarnOnly) lstWhy << strWhy;
        vecItems.push_back(item);  // 20261031 ZJH 检查项入表
        lstValues << dValue;       // 20261031 ZJH 读数按规则序收进 values
        // 20261031 ZJH 前八条另写进固定槽
        if (i < CalcParams::kValueSlots) table.setScalar(strNode, QStringLiteral("value%1").arg(i + 1), {dValue});
    }
    // 20260929 ZJH 配了规则却一条都没参与（引用的节点这一件都不适用）→ 判不合格：没得判就说没得判（同判定节点的 J2）
    if (nParticipated == 0) {
        bAllOk = false;  // 20261031 ZJH 判不合格
        // 20261031 ZJH 原因：没有可判的项
        lstWhy << QCoreApplication::translate("CalcTool", "规则引用的节点这一件都不适用（条件没放行），没有可判的项");
    }
    table.setScalar(strNode, QStringLiteral("values"), lstValues);  // 20261031 ZJH 写回按规则序的值
    table.setScalar(strNode, QLatin1String(abi::kFieldItems), abi::checkItemsToList(vecItems));  // 20261031 ZJH 写回检查项
    table.setScalar(strNode, QLatin1String(abi::kFieldOk), {bAllOk});      // 20261031 ZJH 写回整体判定
    // 20261031 ZJH 有原因就连成一句写进节点说明
    if (!lstWhy.isEmpty()) ctx.strError = lstWhy.join(QCoreApplication::translate("CalcTool", "；"));
    return bConfig ? abi::ToolStatus::ConfigError : abi::ToolStatus::Ok;   // 不通过是业务结果，不是故障；写错的规则才是配置错
}

}
