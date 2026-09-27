# -*- coding: utf-8 -*-
# ⑤a P3（三个匹配算子自己的「分数」项看全部实例、逐实例着色与序号）的变异清单：
#   python docs/handoff-wip/scripts/mut_run.py muts_c5p3（在仓库根跑）
SM = "src/06检测工具/02形状匹配/ShapeMatchTool.cpp"
NC = "src/06检测工具/33灰度匹配/NccMatchTool.cpp"
DM = "src/06检测工具/34形变匹配/DeformableMatchTool.cpp"

MUTS = [
    ("P3 形状匹配只判第 1 个", SM,
     [("        for (const Inst& in : vec) dMinScore = std::min(dMinScore, in.dScore);\n", "")], "sf:*TestShapeMatchMulti*"),
    ("P3 形状匹配来源键不随配置", SM,
     [("        itScore.strSource = abi::ResultTable::keyOf(ctx.strNode, bMultiCfg ? QStringLiteral(\"scores\") : QStringLiteral(\"score\"));",
       "        itScore.strSource = abi::ResultTable::keyOf(ctx.strNode, QStringLiteral(\"score\"));")], "sf:*TestShapeMatchMulti*"),
    ("P3 形状匹配轮廓按节点结论着色", SM,
     [("            const bool bInstOk = bMultiCfg ? abi::CheckItem::inRange(vec[i].dScore, m_params.scoreMin(), 1e9) : bOk;",
       "            const bool bInstOk = bOk;")], "sf:*TestShapeMatchMulti*"),
    ("P3 形状匹配不标序号", SM,
     [("            if (vec.size() > 1) {\n                abi::OverlayItem tag;", "            if (false) {\n                abi::OverlayItem tag;")],
     "sf:*TestShapeMatchMulti*"),
    ("P3 形状匹配只找一个也取最低（多配置判据失效）", SM,
     [("        const bool bMultiCfg = m_params.numMatches() != 1;", "        const bool bMultiCfg = true;")], "sf:*TestShapeMatchMulti*"),
    ("P3 灰度匹配只判第 1 个", NC,
     [("        for (Hlong i = 0; i < nCount; ++i) dMinScore = std::min(dMinScore, htScore[i].D());\n", "")], "sf:*TestNccMatch*"),
    ("P3 灰度匹配不标序号", NC,
     [("        if (nCount > 1) {\n            for (Hlong i = 0; i < nCount; ++i) {", "        if (false) {\n            for (Hlong i = 0; i < nCount; ++i) {")],
     "sf:*TestNccMatch*"),
    ("P3 形变匹配只判第 1 个", DM,
     [("        for (Hlong i = 0; i < nCount; ++i) dMinScore = std::min(dMinScore, htScore[i].D());\n", "")], "sf:*TestDeformableMatch*"),
    ("P3 形变匹配不标序号", DM,
     [("        if (nCount > 1) {\n            for (Hlong i = 0; i < nCount && i < rows.size(); ++i) {",
       "        if (false) {\n            for (Hlong i = 0; i < nCount && i < rows.size(); ++i) {")], "sf:*TestDeformableMatch*"),
]
