# -*- coding: utf-8 -*-
# ② 复查修复轮 R2 的变异清单：python docs/handoff-wip/scripts/mut_run.py muts_r2（在仓库根跑，先 mkdir .tmp_test）
# 只收有纯逻辑用例的几条（K2 / K3 / K6 / K10 / K13 / K14 / K15）；K1 / K4 / K5 / K8 / K12 / K17 在界面层，没有部件级用例，靠复查兜。
# 云端写的、没跑过：原文已静态核对各恰好出现一次
NRC = "src/01视觉内核/NodeRefCheck.cpp"
T_NRC = "sf:TestNodeRefCheck.cpp"

MUTS = [
    # K2：别的判定的空规则不报 → 「读别的判定的空规则值」用例的 REQUIRE 红
    ("K2 跨节点空规则不报", NRC,
     [("                if (nRef > 0 && judgeRuleEmpty(*pTarget, nRef)) {", "                if (false) {")],
     T_NRC),
    # K3：身份不带出问题的那一项 → 「同一键上再添一个不同的坏项」REQUIRE(vecNew.size() == 1) 红
    ("K3 身份不带项", NRC,
     [("        .arg(issue.strTargetNode, issue.strTargetField, issue.strItem);", "        .arg(issue.strTargetNode, issue.strTargetField, QString());")],
     T_NRC),
    # K6：「名.」照旧当整节点目标 → 图像源停用时多报 TargetDisabled，countOf(... TargetDisabled) == 0 红
    ("K6 名. 仍进目标循环", NRC,
     [("            if (t.strField.isEmpty() && slot.format != NodeRefFormat::BareName && slot.format != NodeRefFormat::NameList) continue;\n", "")],
     T_NRC),
    # K13：单张输入图空着不报 → RequiredEmpty 计数红
    ("K13 空输入图不报", NRC,
     [('            if (strKey == QLatin1String("imageFrom") && bSingleImage) {', "            if (false) {")],
     T_NRC),
    # K14：参与节点空白项不报（两处都关）→ Whitespace 计数红
    ("K14 空白项不报", NRC,
     [("        if (s.trimmed().isEmpty()) return true;", "        if (false) return true;")],
     T_NRC),
    # K15：单张输入图带逗号不报 → BadShape 计数红
    ("K15 逗号放行", NRC,
     [("            if (bSingleImage && strValue.contains(QLatin1Char(','))) {", "            if (false) {")],
     T_NRC),
    # K10：saveSolutionFile 的拒绝文案退回老说法 → CHECK_FALSE(strFileErr.contains("另存为")) 红
    ("K10 文案回退", "src/01视觉内核/RecipeDoc.cpp",
     [("    const auto fnRefuseNewer = [pErr](const QString& strTarget) { return refuseOverwriteNewer(strTarget, pErr); };",
       "    const auto fnRefuseNewer = [pErr](const QString& strTarget) { const bool b = refuseOverwriteNewer(strTarget, pErr); if (b && pErr) *pErr += QStringLiteral(\"；请升级程序，或另存为别的文件\"); return b; };")],
     "sf:TestRecipeManager.cpp"),
]
