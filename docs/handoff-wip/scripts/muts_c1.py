# -*- coding: utf-8 -*-
# ④ P1（条件节点 + 引擎门控 + 判定 / 通信节点的不适用处理）的变异清单：
#   python docs/handoff-wip/scripts/mut_run.py muts_c1（在仓库根跑）
FE = "src/01视觉内核/FlowEngine.cpp"
DP = "src/01视觉内核/DisplayPack.cpp"
JT = "src/06检测工具/06判定/JudgeTool.cpp"
PW = "src/06检测工具/08PLC写/PlcWriteTool.cpp"
SR = "src/06检测工具/20发送结果/SendResultParams.cpp"
CT = "src/06检测工具/43条件/ConditionTool.cpp"
NE = "src/09界面/运行画面/NodeErrors.h"
LR = "src/07适配层/LocalFlowRunner.cpp"
CS = "sf:*TestCondSkip*"

MUTS = [
    # ---- 引擎 ----
    ("C1 不放行不关门", FE,
     [("                if (!bOpen) {\n                    setClosedGate.insert(strName);", "                if (false) {\n                    setClosedGate.insert(strName);")], CS),
    ("C1 只看首前驱（非 OR 汇合）", FE,
     [("            for (const QString& strPred : lstPreds) {\n                if (setDead.contains(strPred) || setClosedGate.contains(strPred)) continue;",
       "            for (const QString& strPred : lstPreds.mid(0, 1)) {\n                if (setDead.contains(strPred) || setClosedGate.contains(strPred)) continue;")], CS),
    ("C1 停用门透明", FE,
     [("                if (bGate) {\n                    setClosedGate.insert(strName);\n                    mapGateCause.insert(strName, QStringLiteral(\"不适用：条件「%1」已停用\").arg(strName));",
       "                if (bGate) {\n                    mapGateCause.insert(strName, QStringLiteral(\"不适用：条件「%1」已停用\").arg(strName));")], CS),
    ("C1 源失败照跑条件", FE,
     [("                if (itSrc != mapStatus.cend() && itSrc.value() != abi::ToolStatus::Ok) {", "                if (false) {")], CS),
    ("C1 不写 branch 标记", FE,
     [("            nr.strErr = strDeadCause;\n            if (rc.pTable) rc.pTable->setScalar(strName, QLatin1String(abi::kFieldSkipped), {QStringLiteral(\"branch\")});",
       "            nr.strErr = strDeadCause;")], CS),
    ("C1 汇合不查", FE,
     [("        if (!readsBranchSafely(strType)) {", "        if (false) {")], CS),
    ("C1 引用不随改参重算", FE,
     [("        inst.refs.insert(strNode, referencedNodes(pNode->strType, checked, it->second->paramSpecs()));", "        (void)0;")], CS),
    ("C1 基准取首前驱", FE,
     [("            if (!setDead.contains(strPred)) { strFirstLive = strPred; break; }", "            if (!setDead.contains(strPred)) { break; }")], CS),
    ("C1 J3 不补", FE,
     [("        if (nIndex == nLastJudge && nJudgeCounted >= 1", "        if (false && nIndex == nLastJudge && nJudgeCounted >= 1")], CS),
    ("C1 J3 有 NG 也补", FE,
     [("nJudgeLive == 0 && !strLastDeadJudge.isEmpty() && !anyNgSoFar(bAllOk, *rc.pTable)) {", "nJudgeLive == 0 && !strLastDeadJudge.isEmpty()) {")], CS),
    ("C1 落空不补", FE,
     [("            if (g.strLastMember == strNodeName && g.nEvaluated >= 1", "            if (false && g.strLastMember == strNodeName && g.nEvaluated >= 1")], CS),
    ("C1 落空不看放过", FE,
     [("                && !g.bAllAllowNone && !g.strLastEvaluated.isEmpty()", "                && !g.strLastEvaluated.isEmpty()")], CS),
    ("C1 落空有放行也补", FE,
     [("g.nEvaluated >= 1 && g.nOpen == 0 && g.nError == 0", "g.nEvaluated >= 1 && g.nError == 0")], CS),
    ("C1 单跑不播种", FE,
     [("    if (bOnlyMode && rc.pTable) {\n        for (const QString& strNodeName : inst.order) {", "    if (false) {\n        for (const QString& strNodeName : inst.order) {")], CS),
    # ---- 显示包 / 失败表 ----
    ("C1 显示包不带门", DP,
     [("            brief.nGate = (!lstBranch.isEmpty() && lstBranch.first().toBool()) ? 1 : 2;", "            (void)lstBranch;")], CS),
    ("C1 落空行写失败", NE,
     [("        vecErrors.push_back({nb.strNode, nb.strError, nb.nGate != 0 && nb.status == abi::ToolStatus::Ok});",
       "        vecErrors.push_back({nb.strNode, nb.strError, false});")], "sf:*TestNodeRunState*"),
    # ---- 判定 ----
    ("C1 判定点名不适用照判", JT,
     [("        if (abi::isBranchSkipped(table, strNode)) continue;\n        ++nParticipated;", "        ++nParticipated;")], "sf:*TestJudge*"),
    ("C1 判定全不参与也放行", JT,
     [("    if (bNothingToJudge) bAll = false;", "    (void)bNothingToJudge;")], "sf:*TestJudge*"),
    ("C1 规则读不适用照判", JT,
     [("        if (abi::isBranchSkipped(table, strRef.left(nDot))) return true;", "        (void)0;")], "sf:*TestJudge*"),
    ("C1 空列表都当不参与", JT,
     [("        if (strField.startsWith(QLatin1String(\"rule\")) && strField.endsWith(QLatin1String(\"Value\")) && table.hasScalar(strRef)) {",
       "        if (table.hasScalar(strRef)) {")], "sf:*TestJudge*"),
    # ---- 通信节点 ----
    ("C1 PLC 写不认标记", PW,
     [("        if (bBranchSkipped) {\n            dValue = 0.0;", "        if (false) {\n            dValue = 0.0;")], "sf:*TestCommTools*"),
    ("C1 发送不认标记", SR,
     [("            if (nDot > 0 && abi::isBranchSkipped(ctx.table(), strName.left(nDot))) continue;   // 替成空串", "            (void)nDot;")],
     "sf:*TestCommTools*"),
    # ---- 条件算子 ----
    ("C1 条件空文本放行", CT,
     [("    if (strText.isEmpty()) return abi::ToolStatus::Ok;", "    (void)0;")], "sf:*TestCondition*"),
    ("C1 条件不先写保守值", CT,
     [("    // 20260927 ZJH 先写保守值：不放行、没读到——下面任何一条提前返回都不会留下「放行」（单跑沿用上一轮的表时尤其要紧）\n    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldBranch), {false});",
       "    // 20260927 ZJH 先写保守值：不放行、没读到——下面任何一条提前返回都不会留下「放行」（单跑沿用上一轮的表时尤其要紧）")],
     "sf:*TestCondition*"),
    ("C1 条件比较值空不报", CT,
     [("    if ((op == ConditionOp::Equals || op == ConditionOp::NotEquals) && m_params.value().isEmpty()) {", "    if (false) {")], "sf:*TestCondition*"),
    ("C1 真假按非空即真", CT,
     [("    return false;   // 读不出真假", "    *pb = v.toBool(); return true;")], "sf:*TestCondition*"),
    # ---- 试跑 ----
    ("C1 试跑不适用前驱不就绪", LR,
     [("            if (abi::isBranchSkipped(m_tablePrev, strPred)) continue;", "            (void)0;")], "sf:*TestLocalFlowRunner*"),
    ("C1 试跑目标不适用不许单跑", LR,
     [("    const bool bOnlyTargetKnown = m_setRanPrev.contains(req.strOnly) || abi::isBranchSkipped(m_tablePrev, req.strOnly);",
       "    const bool bOnlyTargetKnown = m_setRanPrev.contains(req.strOnly);")], "sf:*TestLocalFlowRunner*"),
]
