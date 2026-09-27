# -*- coding: utf-8 -*-
# ③ P1（试跑通信替身）的变异清单：python docs/handoff-wip/scripts/mut_run.py muts_p1（在仓库根跑，先 mkdir .tmp_test）
TC = "src/07适配层/TrialComm.cpp"
T_TC = "sf:*TestTrialComm*"

MUTS = [
    # 读给占位值（设计 v1 的「模拟读全 0」）→ 「试跑不读 PLC」用例红
    ("P1 读给占位值", TC,
     [("    out.bOk = false;\n    out.strError = strNote.isEmpty()", "    out.bOk = true; if (pOut) pOut->fill(0, nCount);\n    out.strError = strNote.isEmpty()")],
     T_TC),
    # 撤销令牌不看 → 撤销后仍真写，lstCalls / 审计计数红
    ("P1 不看撤销令牌", TC,
     [("    if (m_plan.pGate && m_plan.pGate->bRevoked.load()) {", "    if (false) {")],
     T_TC),
    # 真发不记审计 → 审计条数红
    ("P1 真发不审计", TC,
     [("            auditLive(out);   // 当场记审计（字已经写出去了，不等结果回界面）\n", "")],
     T_TC),
    # 空写也记一条 → 「空写 / 空发不记」用例红
    ("P1 空写也记", TC,
     [("    if (words.isEmpty()) return true;   // 产线：写零个字直接成功、不发任何东西（主站 / 从站同）——不记\n", "")],
     T_TC),
    # 真发不先查通道（写错的通道名交给真通道 / 走拦截）→ 「通道名写错不碰真通道」红
    ("P1 真发不先查通道", TC,
     [("    if (!m_plan.pDryRun->hasChannel(strChannel, &strErr)) {   // 通道名写错：照产线原文（列出全部通道）\n", "    if (false) {\n")],
     T_TC),
    # 模式判定不看来源 → 真值表红（Auto 也能真发）
    ("P1 不看来源", TC,
     [("    if (origin != TrialOrigin::User) return TrialCommMode::Intercept;", "    (void)origin;")],
     T_TC),
    # 记的是载荷不是上线字节 → 「记的是套壳后的上线字节」红
    ("P1 记载荷不记上线字节", TC,
     [("    out.bytes = wire;\n", "")],
     T_TC),
    # 引擎不回调节点开始 → 节点归属为空，引擎用例与执行器用例红
    ("P1 引擎不回调", "src/01视觉内核/FlowEngine.cpp",
     [("            if (fnNodeStart) fnNodeStart(strName);\n", "")],
     "sf:*TestFlowEngine*"),
    # 执行器不注入 → 发送结果仍报「未配置通信」，执行器用例红
    ("P1 执行器不注入", "src/07适配层/LocalFlowRunner.cpp",
     [("    if (req.comm.pDryRun) rc.pComm = &commAccess;\n", "")],
     "sf:*TestLocalFlowRunner*"),
]
