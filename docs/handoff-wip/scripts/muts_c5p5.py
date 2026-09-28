# -*- coding: utf-8 -*-
# ⑤a P5（三个匹配算子发 bases：逐实例位姿六元组，instance 轴；结果页 / 输出页不列）的变异清单：
#   python docs/handoff-wip/scripts/mut_run.py muts_c5p5（在仓库根跑）
# 不在清单里的一处：形变匹配透视档「逐实例逼近抛异常 → 写六个 NaN」的 catch 分支——要造原点投影 w≈0 的单应才进得去，
# 属防御分支，靠走查（与 rows[i]=NaN 同位、不让一个坏实例把整个节点打成 Failed）
SM = "src/06检测工具/02形状匹配/ShapeMatchTool.cpp"
NC = "src/06检测工具/33灰度匹配/NccMatchTool.cpp"
DM = "src/06检测工具/34形变匹配/DeformableMatchTool.cpp"
BT = "src/01视觉内核/abi/BaseTransform.h"
FP = "src/09界面/编辑器/FieldPicker.cpp"

MUTS = [
    ("P5 形状匹配不写 bases", SM,
     [("        table.setScalar(ctx.strNode, QStringLiteral(\"bases\"), bases);\n", "")], "sf:*TestShapeMatchMulti*"),
    ("P5 形状匹配各实例都用第 1 个的位姿", SM,
     [("        for (const Inst& in : vec) bases << QVariant(abi::homToTuple(in.hoHom.HomMat2dCompose(toModel)));",
       "        for (const Inst& in : vec) bases << QVariant(abi::homToTuple(first.hoHom.HomMat2dCompose(toModel)));")], "sf:*TestShapeMatchMulti*"),
    ("P5 形状匹配漏了参考点平移", SM,
     [("        for (const Inst& in : vec) bases << QVariant(abi::homToTuple(in.hoHom.HomMat2dCompose(toModel)));",
       "        for (const Inst& in : vec) bases << QVariant(abi::homToTuple(in.hoHom));")], "sf:*TestShapeMatchMulti*"),
    ("P5 形状匹配不清空 bases", SM,
     [("\"scaleRows\", \"scaleCols\", \"templateNames\", \"bases\"}) table.setScalar", "\"scaleRows\", \"scaleCols\", \"templateNames\"}) table.setScalar")],
     "sf:*TestShapeMatchMulti*"),
    ("P5 灰度匹配角度写 0", NC,
     [("            hoInst.VectorAngleToRigid(m_dRefRow, m_dRefCol, 0.0, htRow[i].D(), htCol[i].D(), htAngle[i].D());",
       "            hoInst.VectorAngleToRigid(m_dRefRow, m_dRefCol, 0.0, htRow[i].D(), htCol[i].D(), 0.0);")], "sf:*TestNccMatch*"),
    ("P5 灰度匹配角度按度传", NC,
     [("            hoInst.VectorAngleToRigid(m_dRefRow, m_dRefCol, 0.0, htRow[i].D(), htCol[i].D(), htAngle[i].D());",
       "            hoInst.VectorAngleToRigid(m_dRefRow, m_dRefCol, 0.0, htRow[i].D(), htCol[i].D(), htAngle[i].D() * 180.0 / kPi);")], "sf:*TestNccMatch*"),
    ("P5 灰度匹配各实例都用第 1 个的位置", NC,
     [("            hoInst.VectorAngleToRigid(m_dRefRow, m_dRefCol, 0.0, htRow[i].D(), htCol[i].D(), htAngle[i].D());",
       "            hoInst.VectorAngleToRigid(m_dRefRow, m_dRefCol, 0.0, htRow[0].D(), htCol[0].D(), htAngle[i].D());")], "sf:*TestNccMatch*"),
    ("P5 灰度匹配不清空 bases", NC,
     [("{\"rows\", \"cols\", \"angles\", \"scores\", \"bases\"}) table.setScalar", "{\"rows\", \"cols\", \"angles\", \"scores\"}) table.setScalar")],
     "sf:*TestNccMatch*"),
    ("P5 形变匹配局部各实例都用第 1 个", DM,
     [("hoInst.HomMat2dTranslate(htRow[i].D() - m_dRefRow, htCol[i].D() - m_dRefCol)", "hoInst.HomMat2dTranslate(htRow[0].D() - m_dRefRow, htCol[0].D() - m_dRefCol)")],
     "sf:*TestDeformableMatch*"),
    ("P5 形变匹配不清空 bases", DM,
     [("{\"rows\", \"cols\", \"scores\", \"hom\", \"bases\"}) table.setScalar", "{\"rows\", \"cols\", \"scores\", \"hom\"}) table.setScalar")],
     "sf:*TestDeformableMatch*"),
    ("P5 形变匹配透视档不算位姿", DM,
     [("                    bases << QVariant(abi::homToTuple(affInst.HomMat2dCompose(toModelInst)));",
       "                    bases << QVariant(abi::nanHomTuple());")], "sf:*TestDeformableMatch*"),
    ("P5 形变匹配透视档漏了参考点平移", DM,
     [("                    bases << QVariant(abi::homToTuple(affInst.HomMat2dCompose(toModelInst)));",
       "                    bases << QVariant(abi::homToTuple(affInst));")], "sf:*TestDeformableMatch*"),
    ("P5 六元组顺序反了", BT,
     [("    for (Hlong i = 0; i < htMat.Length(); ++i) lst << htMat[i].D();",
       "    for (Hlong i = htMat.Length() - 1; i >= 0; --i) lst << htMat[i].D();")], "sf:*TestShapeMatchMulti*"),
    ("P5 结果页 / 输出页照列位姿", FP,
     [("    return fd.nElemType != QMetaType::QVariantList;   // true = 列出来", "    return true;   // true = 列出来")], "sf:*TestFieldPicker*"),
]
