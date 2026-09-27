# -*- coding: utf-8 -*-
# ② 复查修复轮 R3 的变异清单：python docs/handoff-wip/scripts/mut_run.py muts_r3（在仓库根跑，先 mkdir .tmp_test）
# R3 是本机通读 R2 时发现的两处：B（应用前比对只换两个名字）有纯逻辑用例；A（节点设置窗口换人作废）在界面层，靠复查兜
NRC = "src/01视觉内核/NodeRefCheck.cpp"
T_NRC = "sf:*TestNodeRefCheck*"

MUTS = [
    # B：方案流程不改写引用 → 「卡尺.」≠「左卡尺.」，老问题被当成新引入，isEmpty() 红
    ("R3-B 不改写引用", NRC,
     [("            rewriteNodeRefs(node.strType, node.params, mapLiveToCur, &registry);\n", "")],
     T_NRC),
    # B：节点名不换 → 持有者「卡尺」≠「左卡尺」，它身上的老问题被当成新引入，isEmpty() 红
    ("R3-B 不换节点名", NRC,
     [("            node.strName = mapLiveToCur.value(node.strName, node.strName);   // 节点名换成草稿名（没改过名的原样）\n", "")],
     T_NRC),
]
