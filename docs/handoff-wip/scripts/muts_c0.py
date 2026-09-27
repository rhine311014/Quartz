# -*- coding: utf-8 -*-
# ④ P0（内核口径：跳过原因 / J1 停用判定写 ok=false / 未判行 / 指纹纳入停用 / 审计逐项差异 / 试跑缓存同步停用）的变异清单：
#   python docs/handoff-wip/scripts/mut_run.py muts_c0（在仓库根跑）
FE = "src/01视觉内核/FlowEngine.cpp"
DP = "src/01视觉内核/DisplayPack.cpp"
FD = "src/01视觉内核/FlowDiff.cpp"
LC = "src/05主从/LinkConfig.cpp"
LR = "src/07适配层/LocalFlowRunner.cpp"
NE = "src/09界面/运行画面/NodeErrors.h"
CR = "src/09界面/运行画面/CheckItemRows.cpp"
RB = "src/09界面/运行画面/RailBar.cpp"

MUTS = [
    # J1 不写 ok=false → 引擎用例①、显示包 NG 都红
    ("C0 停用判定不写 ok", FE,
     [("                    rc.pTable->setScalar(strName, QLatin1String(abi::kFieldOk), {false});\n", "")],
     "sf:*TestFlowEngine*"),
    # 单跑时跳过的判定也写 ok=false → 引擎用例③（会改掉上一轮的结论）
    ("C0 单跑也写 ok", FE,
     [("            if (!bOnlyOther && rc.pTable) {", "            if (rc.pTable) {")],
     "sf:*TestFlowEngine*"),
    # 跳过原因不分单跑与停用 → 引擎用例③的 OnlyOther
    ("C0 跳过原因不分", FE,
     [("            nr.skipReason = bOnlyOther ? SkipReason::OnlyOther : SkipReason::Disabled;", "            nr.skipReason = SkipReason::Disabled;")],
     "sf:*TestFlowEngine*"),
    # 简报漏传跳过原因（评审点名的聚合初始化坑）→ 显示包用例
    ("C0 简报不带原因", DP,
     [("        brief.skipReason = nr.skipReason;\n", "")],
     "sf:*TestDisplayPack*"),
    # 指纹不含停用 → ⑬ 停用即变
    ("C0 指纹不含停用", LC,
     [("        if (!n.value(QStringLiteral(\"enabled\")).toBool(true)) keep.insert(QStringLiteral(\"enabled\"), false);",
       "        (void)0;")],
     "sf:*TestLinkConfig*"),
    # 指纹对启用的也写 enabled → ⑬ 金值（全启用逐位不变）
    ("C0 指纹总写 enabled", LC,
     [("        if (!n.value(QStringLiteral(\"enabled\")).toBool(true)) keep.insert(QStringLiteral(\"enabled\"), false);",
       "        keep.insert(QStringLiteral(\"enabled\"), n.value(QStringLiteral(\"enabled\")).toBool(true));")],
     "sf:*TestLinkConfig*"),
    # 跳过且不合格的不出行 → 失败表 ④
    ("C0 未判行不出", NE,
     [("            if (nb.bOk) continue;\n", "            continue;\n")],
     "sf:*TestNodeRunState*"),
    # 未判行写成「失败」→ 失败表 ④ 的判定列
    ("C0 未判写失败", CR,
     [("        if (err.bNotJudged) row.strVerdict = QStringLiteral(\"未判\");", "        (void)err.bNotJudged;")],
     "sf:*TestNodeRunState*"),
    # 窄栏退回猜错误串前缀 → 停用判定写成「未运行」
    ("C0 窄栏猜前缀", RB,
     [("        const bool bDisabled = node.skipReason == vision::SkipReason::Disabled;",
       "        const bool bDisabled = node.strError.startsWith(QStringLiteral(\"已停用\"));")],
     "sf:*TestNodeRunState*"),
    # 试跑缓存命中不同步停用（先红后绿的那条缺陷）→ 试跑用例
    ("C0 缓存不同步停用", LR,
     [("            if (vision::FlowNode* pInstNode = m_pInst->flow.node(n.strName)) pInstNode->bEnabled = n.bEnabled;",
       "            (void)n.bEnabled;")],
     "sf:*TestLocalFlowRunner*"),
    # 审计不记停用 / 启用 → 差异用例
    ("C0 审计不看停用", FD,
     [("        if (pOld->bEnabled != n.bEnabled) {", "        if (false && pOld->bEnabled != n.bEnabled) {")],
     "sf:*TestFlowDiff*"),
    # 审计按字面比（缺省值写成显式键刷出假条目）→ 差异用例「无变化」
    ("C0 审计按字面比", FD,
     [("    for (const abi::ParamSpec& s : vecSpecs) {\n        if (s.strKey == strKey) return s.varDefault;   // 规格缺省\n    }",
       "    (void)vecSpecs;")],
     "sf:*TestFlowDiff*"),
    # 条目不截断 → 差异用例「等 5 项」
    ("C0 审计不截断", FD,
     [("constexpr int kMaxItems = 20;", "constexpr int kMaxItems = 1000;")],
     "sf:*TestFlowDiff*"),
    # 连线顺序调整不记 → 差异用例
    ("C0 连线顺序不记", FD,
     [("                lstItems << QStringLiteral(\"连线顺序调整\");", "                (void)0;")],
     "sf:*TestFlowDiff*"),
    # 改参不带值 → 差异用例（「（空）→卡尺」）
    ("C0 改参不带值", FD,
     [("        lstChanged << QStringLiteral(\"%1 %2→%3\").arg(k, shownText(vOld), shownText(vNew));", "        lstChanged << k;")],
     "sf:*TestFlowDiff*"),
]
