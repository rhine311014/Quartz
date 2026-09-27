# -*- coding: utf-8 -*-
# ⑤a P0（列表字段自描述 abi v3：listField / 40 个算子声明 / PLC 读 value / 类型文字与预览）的变异清单：
#   python docs/handoff-wip/scripts/mut_run.py muts_c5p0（在仓库根跑）
TH = "src/06检测工具/00公共/ToolHelpers.h"
SM = "src/06检测工具/02形状匹配/ShapeMatchTool.cpp"
DM = "src/06检测工具/34形变匹配/DeformableMatchTool.cpp"
TP = "src/06检测工具/00模板/TemplateTool.cpp"
PR = "src/06检测工具/07PLC读/PlcReadTool.cpp"
FP = "src/09界面/编辑器/FieldPicker.cpp"
RC = "src/01视觉内核/NodeRefCheck.cpp"

MUTS = [
    ("P0 listField 不写元素类型", TH,
     [("    f.nElemType = nElemType;\n", "")], "sf:*TestFieldDecl*"),
    ("P0 listField 不写轴", TH,
     [("    f.strAxis = QLatin1String(szAxis);\n", "")], "sf:*TestFieldDecl*"),
    ("P0 形状匹配 scores 漏轴", SM,
     [("listField(\"scores\", \"分数（全部）\", QMetaType::Double, \"\", \"instance\")",
       "listField(\"scores\", \"分数（全部）\", QMetaType::Double, \"\", \"\")")], "sf:*TestShapeMatchMulti*"),
    ("P0 形状匹配 templateNames 元素类型标错", SM,
     [("listField(\"templateNames\", \"模板名（全部）\", QMetaType::QString, \"\", \"instance\")",
       "listField(\"templateNames\", \"模板名（全部）\", QMetaType::Double, \"\", \"instance\")")], "sf:*TestShapeMatchMulti*"),
    ("P0 形变 hom 标成实例轴", DM,
     [("listField(\"hom\", \"单应矩阵\", QMetaType::Double, \"\", \"\")",
       "listField(\"hom\", \"单应矩阵\", QMetaType::Double, \"\", \"instance\")")], "sf:*TestFieldDecl*"),
    ("P0 模板算子检查项漏元素类型", TP,
     [("    items.nElemType = QMetaType::QVariantMap;", "    (void)0;")], "sf:*TestFieldDecl*"),
    ("P0 PLC 读 values 退回 Double", PR,
     [("    f.nType = QMetaType::QVariantList;\n    f.bMultiRow = true;", "    f.nType = QMetaType::Double;\n    f.bMultiRow = true;")],
     "sf:*TestFieldDecl*"),
    ("P0 PLC 读不写 value", PR,
     [("    if (!values.isEmpty()) ctx.table().setScalar(ctx.strNode, QStringLiteral(\"value\"), {values.first()});", "    (void)0;")],
     "sf:*TestCommTools*"),
    ("P0 PLC 读每轮不清", PR,
     [("    ctx.table().setScalar(ctx.strNode, QStringLiteral(\"value\"), {});\n", "")], "sf:*TestCommTools*"),
    ("P0 类型文字不分元素", FP,
     [("    return QStringLiteral(\"多值·%1\").arg(fieldTypeText(fd.nElemType));", "    return QStringLiteral(\"多值\");")],
     "sf:*TestFieldPicker*"),
    ("P0 类型文字检查项不认", FP,
     [("    if (fd.strName == QLatin1String(abi::kFieldItems)) return QStringLiteral(\"检查项\");\n", "")], "sf:*TestFieldPicker*"),
    ("P0 预览不认结构元素", FP,
     [("    if (nFirstType == QMetaType::QVariantMap || nFirstType == QMetaType::QVariantList) return QStringLiteral(\"（共 %1 个）\").arg(lst.size());\n", "")],
     "sf:*TestFieldPicker*"),
    ("P0 结果行不列全", FP,
     [("        if (r.bHasValue && it->size() > 1) r.strValueTip = scalarListing(*it);", "        (void)0;")], "sf:*TestFieldPicker*"),
    ("P0 结果行不写同轴", FP,
     [("                if (other.strName != fd.strName && other.strAxis == fd.strAxis) lstPeers",
       "                if (false) lstPeers")], "sf:*TestFieldPicker*"),
    ("P0 数值列表不看元素类型", RC,
     [("    return fd.nElemType != 0 && fieldKindOf(elem) == FieldKind::Numeric;", "    return true;")], "sf:*TestFieldDecl*"),
]
