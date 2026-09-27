# -*- coding: utf-8 -*-
# ④ 终审复查 R1 补测：muts_c4r1 里存活的「停用门照进组」（补了「停用门的放过不算数」一例之后重跑）
#   python docs/handoff-wip/scripts/mut_run.py muts_c4r1b（在仓库根跑）
FE = "src/01视觉内核/FlowEngine.cpp"

MUTS = [
    ("R1 停用门照进组", FE,
     [("        if (!pGateNode->bEnabled) continue;\n", "")], "sf:*TestCondSkip*"),
]
