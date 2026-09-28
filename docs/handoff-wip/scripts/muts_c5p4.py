# -*- coding: utf-8 -*-
# ⑤a P4（判定「多值取法」：参数键、聚合口径、右侧可空、体检与拾取器联动、选择窗提示）的变异清单：
#   python docs/handoff-wip/scripts/mut_run.py muts_c5p4（在仓库根跑）
JT = "src/06检测工具/06判定/JudgeTool.cpp"
JP = "src/06检测工具/06判定/JudgeParams.cpp"
RC = "src/01视觉内核/NodeRefCheck.cpp"
FP = "src/09界面/编辑器/FieldPicker.cpp"

MUTS = [
    ("P4 空列表放行（全部在限内对空集为真）", JT,
     [("    if (lst.isEmpty()) {\n        *pWhy = QStringLiteral(\"「%1」这一件一个值都没有", "    if (false) {\n        *pWhy = QStringLiteral(\"「%1」这一件一个值都没有")],
     "sf:*TestJudge*"),
    ("P4 跳过没量到的元素", JT,
     [("        if (std::isnan(dV)) {\n            // 多参数 arg", "        if (false) {\n            // 多参数 arg")], "sf:*TestJudge*"),
    ("P4 全部在限内取第一个而不是最差", JT,
     [("            if (dViol > dWorstViol) { dWorstViol = dViol; nWorst = i; }", "            (void)dViol;")], "sf:*TestJudge*"),
    ("P4 两侧不限不取最大", JT,
     [("        nWorst = static_cast<int>(std::max_element(vecVal.cbegin(), vecVal.cend()) - vecVal.cbegin());   // 两侧都不限：取最大",
       "        nWorst = 0;   // 两侧都不限：取最大")], "sf:*TestJudge*"),
    ("P4 取最小当取最大", JT,
     [("        nWorst = static_cast<int>(std::min_element(vecVal.cbegin(), vecVal.cend()) - vecVal.cbegin());   // 取最小",
       "        nWorst = static_cast<int>(std::max_element(vecVal.cbegin(), vecVal.cend()) - vecVal.cbegin());   // 取最小")], "sf:*TestJudge*"),
    ("P4 不点名第几个", JT,
     [("            if (!strWhy.isEmpty()) lstAggWhy << ", "            if (false) lstAggWhy << ")], "sf:*TestJudge*"),
    ("P4 右侧空当缺字段", JT,
     [("        const bool bHasRight = !r.strRight.isEmpty();", "        const bool bHasRight = true;")], "sf:*TestJudge*"),
    ("P4 右侧单值不参与运算", JT,
     [("            if (!bHasRight) return dLeft;                                                                // 右侧空：左值本身",
       "            return dLeft;                                                                // 右侧空：左值本身")], "sf:*TestJudge*"),
    ("P4 取法一律当只收单值", JT,
     [("        if (r.strAgg.isEmpty() || r.strAgg == QLatin1String(\"none\")) {", "        if (true) {")], "sf:*TestJudge*"),
    ("P4 取法不存盘", JP,
     [("        o.insert(key(i, \"Agg\"), r.strAgg);", "        (void)0;")], "sf:*TestJudge*"),
    ("P4 体检不看取法", RC,
     [("            if (!strAgg.isEmpty() && strAgg != QLatin1String(\"none\")) return RefNeed::NumericOrList;", "            (void)strAgg;")],
     "sf:*TestNodeRefCheck*"),
    ("P4 右侧空照报只填一侧", RC,
     [("                if (bLeft && !effectiveRefValue(node.strType, node.params, strOther, &registry).trimmed().isEmpty()) {",
       "                if (!effectiveRefValue(node.strType, node.params, QStringLiteral(\"rule%1%2\").arg(nRule).arg(bLeft ? QStringLiteral(\"Right\") : QStringLiteral(\"Left\")), &registry).trimmed().isEmpty()) {")],
     "sf:*TestNodeRefCheck*"),
    ("P4 取法收结构列表不报", RC,
     [("            } else if (bList && !isNumericList(fd)) {", "            } else if (false) {")], "sf:*TestNodeRefCheck*"),
    ("P4 拾取器取法列载荷数组", RC,
     [("    case RefNeed::NumericOrList: return (!bList && kind == FieldKind::Numeric) || (isNumericList(fd) && !fd.strAxis.isEmpty());",
       "    case RefNeed::NumericOrList: return (!bList && kind == FieldKind::Numeric) || isNumericList(fd);")], "sf:*TestFieldPicker*"),
    ("P4 选择窗提示不数多值", FP,
     [("        if (c.nType != QMetaType::QVariantList) continue;\n        if (strExample.isEmpty())", "        if (true) continue;\n        if (strExample.isEmpty())")],
     "sf:*TestFieldPicker*"),
]
