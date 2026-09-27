# -*- coding: utf-8 -*-
# ⑤a P2 补测：muts_c5p2 里存活的「strOnly 不过滤跟随节点」（补「只查一个节点时别的跟随节点不出」后重跑）
# 与编不过的「文案不分排序」（原变异留下悬空的 else，改成 if (false)）
#   python docs/handoff-wip/scripts/mut_run.py muts_c5p2b（在仓库根跑）
RC = "src/01视觉内核/NodeRefCheck.cpp"

MUTS = [
    ("P2 strOnly 不过滤跟随节点", RC,
     [("            mapFollowers[strSrc] << f.strName;\n            if (!strOnly.isEmpty() && f.strName != strOnly) continue;",
       "            mapFollowers[strSrc] << f.strName;")], "sf:*TestNodeRefCheck*"),
    ("P2 文案不分排序", RC,
     [("        if (strSort == QLatin1String(\"row\")) strWhich = QStringLiteral(\"最上面的那个\");",
       "        if (false) strWhich = QStringLiteral(\"最上面的那个\");")], "sf:*TestNodeRefCheck*"),
]
