# -*- coding: utf-8 -*-
# ⑤a P2（基准只量第一个：跟随表带条件、实例源判据、位置修正穿透、两头提醒、拾取器标注）的变异清单：
#   python docs/handoff-wip/scripts/mut_run.py muts_c5p2（在仓库根跑）
NR = "src/01视觉内核/NodeRefs.cpp"
RC = "src/01视觉内核/NodeRefCheck.cpp"
FP = "src/09界面/编辑器/FieldPicker.cpp"

MUTS = [
    ("P2 跟随不看条件", NR,
     [("        if (spec.strDependKey.isEmpty()) return true;   // 无条件跟随", "        if (true) return true;   // 无条件跟随")],
     "sf:*TestNodeRefCheck*"),
    ("P2 漏登记卡尺", NR,
     [("        {QStringLiteral(\"Caliper\"), QString(), {}},\n", "")], "sf:*TestFieldDecl*"),
    ("P2 多实例判据只认大于 1", NR,
     [("    return nMax != 1;         // 灰度 / 形变的 0 = 找全部", "    return nMax > 1;         // 灰度 / 形变的 0 = 找全部")],
     "sf:*TestNodeRefCheck*"),
    ("P2 往上找不穿过不发基准的节点", RC,
     [("            const QStringList lstPreds = flow.predecessors(strCur);\n            strCur = lstPreds.isEmpty() ? QString() : lstPreds.first();\n        }\n        return QString();\n    }",
       "            return QString();\n        }\n        return QString();\n    }")], "sf:*TestNodeRefCheck*"),
    ("P2 位置修正不穿透", RC,
     [("                if (p->strType == QLatin1String(\"Fixture\")) {", "                if (false) {")], "sf:*TestNodeRefCheck*"),
    ("P2 停用的源照算", RC,
     [("            if (p->bEnabled && registry.has(p->strType) && declaresBase(p->strType)) {",
       "            if (registry.has(p->strType) && declaresBase(p->strType)) {")], "sf:*TestNodeRefCheck*"),
    ("P2 源那头不挂", RC,
     [("            if (!strOnly.isEmpty() && it.key() != strOnly) continue;\n            QStringList lstNames;",
       "            if (true) continue;\n            QStringList lstNames;")], "sf:*TestNodeRefCheck*"),
    ("P2 strOnly 不过滤跟随节点", RC,
     [("            mapFollowers[strSrc] << f.strName;\n            if (!strOnly.isEmpty() && f.strName != strOnly) continue;",
       "            mapFollowers[strSrc] << f.strName;")], "sf:*TestNodeRefCheck*"),
    ("P2 文案不分排序", RC,
     [("        if (strSort == QLatin1String(\"row\")) strWhich = QStringLiteral(\"最上面的那个\");", "        (void)0;")],
     "sf:*TestNodeRefCheck*"),
    ("P2 文案不写找全部", RC,
     [("        const QString strHow = nMax == 0 ? QStringLiteral(\"找全部\") : QStringLiteral(\"最多找 %1 个\").arg(nMax);",
       "        const QString strHow = QStringLiteral(\"最多找 %1 个\").arg(nMax);")], "sf:*TestNodeRefCheck*"),
    ("P2 拾取器不标排第 1", FP,
     [("    return (fd.strDisplay.isEmpty() ? fd.strName : fd.strDisplay) + QStringLiteral(\"（只是排第 1 的）\");",
       "    return fd.strDisplay;")], "sf:*TestFieldPicker*"),
    ("P2 拾取器连个数也标", FP,
     [("    if (fd.strName == QLatin1String(\"count\") || fd.strName == QLatin1String(\"found\") || fd.strName == QLatin1String(abi::kFieldOk)) return fd.strDisplay;\n", "")],
     "sf:*TestFieldPicker*"),
]
