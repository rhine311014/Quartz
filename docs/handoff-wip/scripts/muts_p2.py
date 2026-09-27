# -*- coding: utf-8 -*-
# ③ P2（试跑校验件 + 试跑自有池 + 装配器启动前钩子）的变异清单：
# python docs/handoff-wip/scripts/mut_run.py muts_p2（在仓库根跑，先 mkdir .tmp_test）
DRY = "src/04通信/CommDryRun.cpp"
ADP = "src/10应用/TrialCommAdapter.cpp"
T_DRY = "sf:*TestCommDryRun*"

MUTS = [
    # 主站不按协议编一次报文 → 「字数超协议上限」与真通道对照红
    ("P2 主站不编码", DRY,
     [("    if (p->pProtocol->encodeWriteWords(strAddr, words).isEmpty()) {", "    if (false) {")],
     T_DRY),
    # 从站不走真通道的越界检查 → 从站越界对照红
    ("P2 从站不查越界", DRY,
     [("    if (p->pSlave) return p->pSlave->writeWords(nAddress, words, pErr);", "    if (p->pSlave) return true;")],
     T_DRY),
    # 发字节不套壳 → 与真服务端收到的字节对照红
    ("P2 不套壳", DRY,
     [("    if (pWire) *pWire = p->pProtocol->wrapPayload(data);", "    if (pWire) *pWire = data;")],
     T_DRY),
    # 从站也算能真发 → 真发资格用例红
    ("P2 从站能真发", DRY,
     [("    if (p->cfg.bSlave) {\n        if (pWhyNot) *pWhyNot = QStringLiteral(\"从站通道", "    if (false) {\n        if (pWhyNot) *pWhyNot = QStringLiteral(\"从站通道")],
     T_DRY),
    # comm 段有误不报 → makeCommDryRun 坏配置用例红
    ("P2 配置错不报", DRY,
     [("    if (!m_strConfigErr.isEmpty()) {   // comm 段本身有误", "    if (false) {   // comm 段本身有误")],
     T_DRY),
    # 试跑池把从站 / 监听型主站也建进去 → channelNames 只有 m1 的用例红（或监听失败）
    ("P2 池里放从站", ADP,
     [("        if (c.bSlave || c.strTransport == QLatin1String(\"tcpServer\")) continue;", "        if (false) continue;")],
     T_DRY),
    # 状态不点名没连上的 → 「未连：m9」用例红
    ("P2 状态不点名", ADP,
     [("    if (!lstDown.isEmpty()) str += QStringLiteral(\"（未连：%1）\")", "    if (false) str += QStringLiteral(\"（未连：%1）\")")],
     T_DRY),
    # 空表文案退化（两边共用，对照测不出；靠「没有定义任何通道」断言）
    ("P2 空表文案", "src/04通信/CommPool.cpp",
     [("    if (lstChannelNames.isEmpty()) return QStringLiteral(\"通道 %1 不存在：本方案的 comm 段没有定义任何通道\").arg(strName);\n", "")],
     T_DRY),
    # 装配器不调启动前钩子 → 钩子用例红
    ("P2 不调钩子", "src/10应用/SolutionAssembler.cpp",
     [("    if (m_fnBeforeStart) m_fnBeforeStart();\n", "")],
     "sf:*TestCommInjection*"),
]
