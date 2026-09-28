# -*- coding: utf-8 -*-
# ⑤a P4 补测：muts_c5p4 里存活的「两侧不限不取最大」（用例里最大值恰好排第一个，补成最大值不在第一个后重跑）
#   python docs/handoff-wip/scripts/mut_run.py muts_c5p4b（在仓库根跑）
JT = "src/06检测工具/06判定/JudgeTool.cpp"

MUTS = [
    ("P4 两侧不限不取最大", JT,
     [("        nWorst = static_cast<int>(std::max_element(vecVal.cbegin(), vecVal.cend()) - vecVal.cbegin());   // 两侧都不限：取最大",
       "        nWorst = 0;   // 两侧都不限：取最大")], "sf:*TestJudge*"),
]
