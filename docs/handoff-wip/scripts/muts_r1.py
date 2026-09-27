# -*- coding: utf-8 -*-
# ② 复查修复轮 R1 的变异清单：python docs/handoff-wip/scripts/mut_run.py muts_r1（在仓库根跑，先 mkdir .tmp_test）
# 每条 = (名, 文件, [(原文, 替换)], 用例过滤)；期望每条都有用例变红（"test cases" 那行 failed > 0）。
# 云端写的、没跑过：原文按工作树逐字抄，mut_run 会在原文不恰好出现一次时 assert 提醒。
NRC = "src/01视觉内核/NodeRefCheck.cpp"
NRS = "src/01视觉内核/NodeRefs.cpp"
FCM = "src/09界面/编辑器/FlowCanvasModel.cpp"
T_NRC = "sf:TestNodeRefCheck.cpp"

MUTS = [
    # C1：像素转物理 nodeB 又变回必填 → 「两点模式 nodeB 可空」那条用例红
    ("C1 nodeB 必填", NRC,
     [('        QStringLiteral("PixelToPhysical/nodeA"),\n        QStringLiteral("ImageMath/imageFromB")',
       '        QStringLiteral("PixelToPhysical/nodeA"), QStringLiteral("PixelToPhysical/nodeB"),\n        QStringLiteral("ImageMath/imageFromB")')],
     T_NRC),
    # C2/C8：before 里的提示也当底 → 提示升成错误不再算新引入 → 「新引入的错误」用例 REQUIRE(vecNew.size() == 1) 红
    ("C2 提示当底", NRC,
     [("        if (issue.level == RefIssueLevel::Error) setBeforeErr.insert(refIssueIdentity(issue));",
       "        setBeforeErr.insert(refIssueIdentity(issue));")],
     T_NRC),
    # C2/C8：after 里的提示也算新引入 → newRefErrors({}, vecBefore).isEmpty() 红
    ("C2 提示也拦", NRC,
     [("        if (issue.level != RefIssueLevel::Error) continue;                    // 提示不拦\n", "")],
     T_NRC),
    # C3/C10：dirty() 不摘显式缺省引用键 → 改名再改回后 CHECK_FALSE(m.dirty()) 红
    ("C3 dirty 不摘", FCM,
     [("    return dropDefaultRefKeys(m_flow.toJson(), m_pRegistry) != dropDefaultRefKeys(m_baseline, m_pRegistry);",
       "    return m_flow.toJson() != m_baseline;")],
     "sf:TestFlowCanvasModel.cpp"),
    # C3/C10：structureDirty() 不摘 → CHECK_FALSE(m.structureDirty()) 红
    ("C3 structureDirty 不摘", FCM,
     [("    return stripPos(dropDefaultRefKeys(m_flow.toJson(), m_pRegistry)) != stripPos(dropDefaultRefKeys(m_baseline, m_pRegistry));",
       "    return stripPos(m_flow.toJson()) != stripPos(m_baseline);")],
     "sf:TestFlowCanvasModel.cpp"),
    # C5：读空规则的值不报 → EmptyRuleRef 的 REQUIRE 红
    ("C5 不报 EmptyRuleRef", NRC,
     [("                        if (judgeRuleEmpty(node, nRef)) {", "                        if (false) {")],   # R2 起自引用分支改调 judgeRuleEmpty
     T_NRC),
    # C6：「名.」又当整节点引用 → BadShape 的 REQUIRE 红
    ("C6 末尾带点放行", NRC,
     [("    return nDot > 0 && nDot < strTrim.size() - 1;", "    return nDot > 0;")],
     T_NRC),
    # C7：正则回到 [^{}]+ → 空占位符不再匹配 → countOf(... TemplatePlaceholder) == 2 红
    ("C7 正则不收空占位", NRS,
     [('    static const QRegularExpression s_re(QStringLiteral("\\\\{([^{}]*)\\\\}"));',
       '    static const QRegularExpression s_re(QStringLiteral("\\\\{([^{}]+)\\\\}"));')],
     T_NRC),
    # C7：占位符不去空白 → 「{ }」按「 」报成「既不是内建占位符…」，文案 CHECK 红（find 取的是先出现的「{ }」）
    ("C7 占位符不 trim", NRS,
     [("        while (itMatch.hasNext()) lst << itMatch.next().captured(1).trimmed();",
       "        while (itMatch.hasNext()) lst << itMatch.next().captured(1);")],
     T_NRC),
    # C15：Solution::save 不守 → CHECK_FALSE(sol.save(...)) 红
    ("C15 Solution::save 不守", "src/01视觉内核/Solution.cpp",
     [("    if (refuseOverwriteNewer(strPath, pErr)) return false;   // 20260927 ZJH ② 复查 C15：盘上是更新版本存的，不盖（所有写方案 / 流程的出口一次守住）\n", "")],
     "sf:TestRecipeManager.cpp"),
    # C15：RecipeDoc::save 不守 → CHECK_FALSE(doc.save(...)) 红
    ("C15 RecipeDoc::save 不守", "src/01视觉内核/RecipeDoc.cpp",
     [("    if (refuseOverwriteNewer(strPath, pErr)) return false;   // 20260927 ZJH ② 复查 C15：同 Solution::save\n", "")],
     "sf:TestRecipeManager.cpp"),
]
