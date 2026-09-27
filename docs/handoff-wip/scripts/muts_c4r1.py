# -*- coding: utf-8 -*-
# ④ 终审复查 R1（停用门不进落空分组 / 关着的门不算走了的前驱 / 单跑清门的残留 ok / R6 挪到截止之后 /
# 汇合在所有分支之后的输出照跑 / 跳过却判 NG 一律红 / 体检兄弟与总是执行 / 审计写停用）的变异清单：
#   python docs/handoff-wip/scripts/mut_run.py muts_c4r1（在仓库根跑）
FE = "src/01视觉内核/FlowEngine.cpp"
DP = "src/01视觉内核/DisplayPack.h"
FL = "src/09界面/编辑器/FlowListRows.cpp"
LH = "src/07适配层/LocalRunHint.cpp"
RC = "src/01视觉内核/NodeRefCheck.cpp"
FD = "src/01视觉内核/FlowDiff.cpp"

MUTS = [
    ("R1 停用门照进组", FE,
     [("        if (!pGateNode->bEnabled) continue;\n", "")], "sf:*TestCondSkip*"),
    ("R1 首个活前驱不跳关着的门", FE,
     [("            if (!setDead.contains(strPred) && !setClosedGate.contains(strPred)) { strFirstLive = strPred; break; }",
       "            if (!setDead.contains(strPred)) { strFirstLive = strPred; break; }")], "sf:*TestCondSkip*"),
    ("R1 单跑不清门的残留 ok", FE,
     [("        if (bGate && rc.pTable && rc.pTable->hasScalar(strOkKey)) rc.pTable->setScalar(strName, QLatin1String(abi::kFieldOk), {true});",
       "        (void)strOkKey;")], "sf:*TestCondSkip*"),
    ("R1 条件不查截止（等于 R6 排回截止之前）", FE,
     [("        if (rc.nDeadlineUs > 0 && foundation::nowUs() > rc.nDeadlineUs) {",
       "        if (!bGate && rc.nDeadlineUs > 0 && foundation::nowUs() > rc.nDeadlineUs) {")], "sf:*TestCondSkip*"),
    ("R1 输出节点不看支配照旧不适用", FE,
     [("            if (bDead && isOutputType(strType)) {", "            if (false && isOutputType(strType)) {")], "sf:*TestCondSkip*"),
    ("R1 输出节点一律照跑（不看关着的支配门）", FE,
     [("                    if (!setDead.contains(strDom) && !setClosedGate.contains(strDom)) continue;",
       "                    if (true) continue;")], "sf:*TestCondSkip*"),
    ("R1 支配只存空表", FE,
     [("        inst.outputDominators.insert(strName, lstStrict);", "        inst.outputDominators.insert(strName, QStringList());")],
     "sf:*TestCondSkip*"),
    ("R1 跳过判 NG 连「沿用上次」也算", DP,
     [("    return status == abi::ToolStatus::Skipped && !bOk && reason != SkipReason::OnlyOther;",
       "    return status == abi::ToolStatus::Skipped && !bOk;")], "sf:*TestFlowListRows*"),
    ("R1 清单不认跳过判 NG", FL,
     [("    if (row.bHasResult && vision::skippedButNg(row.status, row.bOk, row.skipReason)) return ResultTone::Ng;\n", "")],
     "sf:*TestFlowListRows*"),
    ("R1 试跑提示不认跳过判 NG", LH,
     [("    if (vision::skippedButNg(brief.status, brief.bOk, brief.skipReason)) return true;\n", "")], "sf:*TestLocalRunHint*"),
    ("R1 体检兄弟算上总是执行 / 停用", RC,
     [("            if (!other.bEnabled || !isComparingOp(gateParam(other, QStringLiteral(\"op\")))) continue;\n", "")],
     "sf:*TestNodeRefCheck*"),
    ("R1 体检汇合对总是执行照报", RC,
     [("                        if (pGate->bEnabled && !isComparingOp(gateParam(*pGate, QStringLiteral(\"op\")))) continue;\n", "")],
     "sf:*TestNodeRefCheck*"),
    ("R1 体检汇合对停用的门也不报", RC,
     [("                        if (pGate->bEnabled && !isComparingOp(gateParam(*pGate, QStringLiteral(\"op\")))) continue;",
       "                        if (!isComparingOp(gateParam(*pGate, QStringLiteral(\"op\")))) continue;")], "sf:*TestNodeRefCheck*"),
    ("R1 审计不写停用", FD,
     [("                                    : QStringLiteral(\"新增「%1」（%2，停用）\").arg(n.strName, n.strType));",
       "                                    : QStringLiteral(\"新增「%1」（%2）\").arg(n.strName, n.strType));")], "sf:*TestFlowDiff*"),
]
