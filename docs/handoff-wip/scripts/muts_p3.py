# -*- coding: utf-8 -*-
# ③ P3（界面与接线）的变异清单：python docs/handoff-wip/scripts/mut_run.py muts_p3（在仓库根跑，先 mkdir .tmp_test）
# 只收有用例的纯逻辑 / 适配层几条；编辑器开关的开 / 关 / 复位要真点击（口令框、确认框），夹具驱动不了，靠复查兜
TC = "src/07适配层/TrialComm.cpp"

MUTS = [
    # 组通信安排时不看模式判定（开关开着就给真通道）→ Auto / 产线在跑 / 从机那几条红
    ("P3 安排不看判定", TC,
     [("    if (plan.pDryRun && decideTrialComm(origin, pLive != nullptr, bProductionRunning, bSlaveProcess) == TrialCommMode::Live) {",
       "    if (plan.pDryRun && pLive) {")],
     "sf:*TestTrialComm*"),
    # 校验件只造一次、跨请求共享（从站映像跨张沿用）→ 「每次新建一份」红
    ("P3 校验件复用", TC,
     [("    plan.pDryRun = fnDryRun();    // 每次请求新建一份（从站的试跑映像会被写，不跨请求共享）",
       "    static std::shared_ptr<ICommDryRun> s_p; if (!s_p) s_p = fnDryRun(); plan.pDryRun = s_p;")],
     "sf:*TestTrialComm*"),
    # 提示尾句不带通信小结 → TestLocalRunHint 红
    ("P3 提示不带小结", "src/07适配层/LocalRunHint.cpp",
     [("    const QString strTail = strComm.isEmpty() ? QString() : QStringLiteral(\"；%1\").arg(strComm);",
       "    const QString strTail;")],
     "sf:*TestLocalRunHint*"),
    # 清单底部不带通信小结 → TestRunSummary 红
    ("P3 底部不带小结", "src/09界面/编辑器/RunSummary.cpp",
     [("    const QString strCommTail = strComm.isEmpty() ? QString() : QStringLiteral(\" · %1\").arg(strComm);",
       "    const QString strCommTail;")],
     "sf:*TestRunSummary*"),
    # reconfirm 已有能力就不问（退化成 require）→ 「已经有能力也问了」红
    ("P3 复核不问", "src/08权限/PermGuard.cpp",
     [("bool PermGuard::reconfirm(Capability cap) {\n", "bool PermGuard::reconfirm(Capability cap) {\n    if (can(cap)) return true;\n")],
     "sf:*TestPermissions*"),
    # 批跑不注入校验件 → 批跑「每张判 OK」红
    ("P3 批跑不注入", "src/07适配层/BatchRunner.cpp",
     [("        req.comm = makeTrialPlan(TrialOrigin::Auto, m_fnTrialDryRun, nullptr, nullptr, false, false, QString());\n        out.push_back",
       "        out.push_back")],
     "sf:*TestBatchRunner*"),
]
