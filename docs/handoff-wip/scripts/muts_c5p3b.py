# -*- coding: utf-8 -*-
# ⑤a P3 补测：muts_c5p3 里存活的「灰度 / 形变匹配只判第 1 个」（两件一模一样时最低分 = 第 1 个；补「抹掉一角让分数拉开」后重跑）
#   python docs/handoff-wip/scripts/mut_run.py muts_c5p3b（在仓库根跑）
NC = "src/06检测工具/33灰度匹配/NccMatchTool.cpp"
DM = "src/06检测工具/34形变匹配/DeformableMatchTool.cpp"

MUTS = [
    ("P3 灰度匹配只判第 1 个", NC,
     [("        for (Hlong i = 0; i < nCount; ++i) dMinScore = std::min(dMinScore, htScore[i].D());\n", "")], "sf:*TestNccMatch*"),
    ("P3 形变匹配只判第 1 个", DM,
     [("        for (Hlong i = 0; i < nCount; ++i) dMinScore = std::min(dMinScore, htScore[i].D());\n", "")], "sf:*TestDeformableMatch*"),
]
