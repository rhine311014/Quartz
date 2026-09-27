# -*- coding: utf-8 -*-
# ⑤a P1（多值不再静默取首：体检 KindList 升错误、字段名参数、条件源元素类型、提交闸整份比、拾取器同一判据、
# 运行期读数助手 / 判定 / PLC 写 / 发送结果）的变异清单：
#   python docs/handoff-wip/scripts/mut_run.py muts_c5p1（在仓库根跑）
RC = "src/01视觉内核/NodeRefCheck.cpp"
TH = "src/06检测工具/00公共/ToolHelpers.h"
PX = "src/06检测工具/05像素转物理/PixelToPhysicalTool.cpp"
JT = "src/06检测工具/06判定/JudgeTool.cpp"
PW = "src/06检测工具/08PLC写/PlcWriteTool.cpp"
SR = "src/06检测工具/20发送结果/SendResultParams.cpp"

MUTS = [
    ("P1 数值要求接多值不报", RC,
     [("            } else if (bList) {\n                add(strHolder, strKey, RefIssueCode::KindList, multiValueText(",
       "            } else if (false) {\n                add(strHolder, strKey, RefIssueCode::KindList, multiValueText(")], "sf:*TestNodeRefCheck*"),
    ("P1 模板接多值不报", RC,
     [("            } else if (bList) {\n                add(strHolder, strKey, RefIssueCode::KindList,\n                    QStringLiteral(\"模板里的",
       "            } else if (false) {\n                add(strHolder, strKey, RefIssueCode::KindList,\n                    QStringLiteral(\"模板里的")],
     "sf:*TestNodeRefCheck*"),
    ("P1 条件源结构列表不报", RC,
     [("            } else if (bStructList) {", "            } else if (false) {")], "sf:*TestNodeRefCheck*"),
    ("P1 字段名参数不查", RC,
     [("        checkFieldParams(node, vecSpecs);   // 20260928 ZJH ⑤a：取值字段 / 角度字段\n", "")], "sf:*TestNodeRefCheck*"),
    ("P1 字段名参数不看模式", RC,
     [("            if (!pSpec || !slotActive(*pSpec, vecSpecs, node.params)) continue;   // 这个模式下面板藏着、运行期也不读",
       "            if (!pSpec) continue;")], "sf:*TestNodeRefCheck*"),
    ("P1 字段名参数接文字只提醒", RC,
     [("            } else if (kind != FieldKind::Numeric) {\n                add(node.strName, strKey, RefIssueCode::KindMismatch,",
       "            } else if (false) {\n                add(node.strName, strKey, RefIssueCode::KindMismatch,")], "sf:*TestNodeRefCheck*"),
    ("P1 文字列表配真假不报", RC,
     [("|| (fieldKindOf(*pFd) == FieldKind::List && pFd->nElemType == QMetaType::QString)", "")], "sf:*TestNodeRefCheck*"),
    ("P1 提交闸只填一侧不限键", RC,
     [("            if (i.code == RefIssueCode::OneSided && (i.strNode != strNode || i.strKey != strKey)) continue;", "            (void)0;")],
     "sf:*TestNodeRefCheck*"),
    ("P1 拾取器数值收多值", RC,
     [("    case RefNeed::Numeric:       return !bList && kind == FieldKind::Numeric;", "    case RefNeed::Numeric:       return kind == FieldKind::Numeric || bList;")],
     "sf:*TestFieldPicker*"),
    ("P1 拾取器模板收多值", RC,
     [("    case RefNeed::Scalar:        return !bList && (kind == FieldKind::Numeric || kind == FieldKind::Text);",
       "    case RefNeed::Scalar:        return kind != FieldKind::Image;")], "sf:*TestFieldPicker*"),
    ("P1 拾取器条件源收结构列表", RC,
     [("        if (bList) return fd.nElemType != 0 && fd.nElemType != QMetaType::QVariantMap && fd.nElemType != QMetaType::QVariantList;",
       "        if (bList) return true;")], "sf:*TestFieldPicker*"),
    ("P1 读数助手取第一个", TH,
     [("    if (lst.size() > 1) {\n        if (pErr) *pErr = QStringLiteral(\"上游字段「%1」", "    if (false) {\n        if (pErr) *pErr = QStringLiteral(\"上游字段「%1」")],
     "sf:*TestFixture*"),
    ("P1 像素转物理锚点多值退回中心", PX,
     [("        if (rdRow == UpstreamRead::Multi) {", "        if (false) {")], "sf:*TestPixelToPhysical*"),
    ("P1 判定多值取第一个", JT,
     [("    if (lst.size() > 1) {\n        lstMulti <<", "    if (false) {\n        lstMulti <<")], "sf:*TestJudge*"),
    ("P1 判定多值不报配置错", JT,
     [("    if (!lstMulti.isEmpty()) return abi::ToolStatus::ConfigError;\n", "")], "sf:*TestJudge*"),
    ("P1 判定多值混进缺字段", JT,
     [("        lstMulti << QStringLiteral(\"%1（本件 %2 个）\").arg(strKey).arg(lst.size());",
       "        lstMissing << strKey;")], "sf:*TestJudge*"),
    ("P1 PLC 写多值取第一个", PW,
     [("            if (vals.size() > 1) {", "            if (false) {")], "sf:*TestCommTools*"),
    ("P1 发送结果多值取第一个", SR,
     [("        if (vals.size() > 1) {", "        if (false) {")], "sf:*TestCommTools*"),
]
