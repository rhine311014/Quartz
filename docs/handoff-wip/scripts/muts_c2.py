# -*- coding: utf-8 -*-
# ④ P2（界面措辞 / 条件结论显示 / 换位拒绝 / 字段选择器 / 编辑期体检六类）的变异清单：
#   python docs/handoff-wip/scripts/mut_run.py muts_c2（在仓库根跑）
# 画布卡片配色、未走连线、停用判定提示三处没有离屏用例可钉（要 QApplication），P4 截图核
FL = "src/09界面/编辑器/FlowListRows.cpp"
RB = "src/09界面/运行画面/RailBar.cpp"
FR = "src/09界面/编辑器/FlowReorder.cpp"
FP = "src/09界面/编辑器/FieldPicker.cpp"
NC = "src/01视觉内核/NodeRefCheck.cpp"
CK = "sf:*TestNodeRefCheck*"

MUTS = [
    ("C2 不适用写成沿用上次", FL,
     [("        case vision::SkipReason::Branch:    return QStringLiteral(\"不适用\");", "        case vision::SkipReason::Branch:    return QStringLiteral(\"沿用上次\");")],
     "sf:*TestFlowListRows*"),
    ("C2 条件显示 OK", FL,
     [("    if (row.nGate != 0 && row.status == abi::ToolStatus::Ok) return gateStatusText(row.nGate, row.bOk, row.strGateValue);", "")],
     "sf:*TestFlowListRows*"),
    ("C2 条件放行色绿", FL,
     [("    if (row.nGate != 0 && row.status == abi::ToolStatus::Ok) return row.bOk ? ResultTone::Dim : ResultTone::Ng;", "")],
     "sf:*TestFlowListRows*"),
    ("C2 窄栏条件写耗时", RB,
     [("    if (node.nGate != 0 && node.status == abi::ToolStatus::Ok) {\n        return", "    if (false) {\n        return")],
     "sf:*TestNodeRunState*"),
    ("C2 窄栏不适用写未运行", RB,
     [("        const QString strWord = node.skipReason == vision::SkipReason::None", "        const QString strWord = true")],
     "sf:*TestNodeRunState*"),
    ("C2 换位不拦条件", FR,
     [("        if (pX && pX->strType == QLatin1String(\"Condition\")) {", "        if (false) {")],
     "sf:*TestFlowReorder*"),
    ("C2 字段选择器不滤图", FP,
     [("            if (bNoImages) {", "            if (false) {")],
     "sf:*TestFieldPicker*"),
    ("C2 体检不报还没设", NC,
     [("                add(n.strName, QStringLiteral(\"op\"), RefIssueCode::GateUnset, QStringLiteral(\"还没设条件：现在每件都放行\"), QString(), QString(),\n                    RefIssueLevel::Warning);\n",
       "")], CK),
    ("C2 体检不报比较值空", NC,
     [("gateParam(n, QStringLiteral(\"value\")).trimmed().isEmpty()) {", "gateParam(n, QStringLiteral(\"value\")).trimmed().isEmpty() && false) {")], CK),
    ("C2 体检不报文字判真假", NC,
     [("                if (pFd && fieldKindOf(*pFd) == FieldKind::Text) {", "                if (false) {")], CK),
    ("C2 体检不报汇合", NC,
     [("                        add(n.strName, slot.strKey, RefIssueCode::JoinReadsBranch,", "                        if (false) add(n.strName, slot.strKey, RefIssueCode::JoinReadsBranch,")], CK),
    ("C2 体检汇合不跳过条件自己", NC,
     [("                        if (strGate == t.strNode || setDomN.contains(strGate)) continue;", "                        if (setDomN.contains(strGate)) continue;")], CK),
    ("C2 体检同一支也报汇合", NC,
     [("                        if (strGate == t.strNode || setDomN.contains(strGate)) continue;", "                        if (strGate == t.strNode) continue;")], CK),
    ("C2 孤门不看兄弟", NC,
     [("            if (gateParam(other, QStringLiteral(\"source\")).trimmed() == strSource) return false;", "            (void)other;")], CK),
    ("C2 通信被孤门管不提醒", NC,
     [("            add(n.strName, QString(), RefIssueCode::GateStarvesOutput,\n                QStringLiteral(\"条件「%1」不放行的件本节点不跑", "            if (false) add(n.strName, QString(), RefIssueCode::GateStarvesOutput,\n                QStringLiteral(\"条件「%1」不放行的件本节点不跑")], CK),
    ("C2 判定全被孤门管不提醒", NC,
     [("        if (bAllStarved) {", "        if (false) {")], CK),
    ("C2 判定停用不提醒", NC,
     [("                add(n.strName, QString(), RefIssueCode::JudgeDisabled,", "                if (false) add(n.strName, QString(), RefIssueCode::JudgeDisabled,")], CK),
]
