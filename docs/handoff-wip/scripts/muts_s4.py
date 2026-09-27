# -*- coding: utf-8 -*-
# ① P4（落盘出口 + 装配器接缝）与 P5（底栏存图格 / 导出 / 更激进判定）的变异清单：
#   python docs/handoff-wip/scripts/mut_run.py muts_s4（在仓库根跑）
PS = "src/10应用/存储/PersistService.cpp"
SA = "src/10应用/SolutionAssembler.cpp"
PF = "src/09界面/运行画面/PersistFooter.cpp"
RE = "src/10应用/存储/RecordExport.cpp"
SC = "src/01视觉内核/StorageConfig.cpp"

MUTS = [
    # 令牌存空指针（踩过的那个坑）→ 所有图都记成被拒，出口①红
    ("S4 令牌空指针", PS,
     [("    return std::shared_ptr<void>(pCell.get(), [pCell, pTotal](void*) {", "    return std::shared_ptr<void>(nullptr, [pCell, pTotal](void*) {")],
     "sf:*TestPersistService*"),
    # OK 不给 NG 让格 → 出口④（第二张 OK 不该收）
    ("S4 OK 不让格", PS,
     [("            const int nLimit = rec.bOk && nK >= 2 ? nK - 1 : nK;", "            const int nLimit = nK;")],
     "sf:*TestPersistService*"),
    # 关了「模拟也落盘」照样写 → 出口②③
    ("S4 模拟照写", PS,
     [("    if (bReplay && !cfg.bIncludeSimulated) return;", "    (void)bReplay;")],
     "sf:*TestPersistService*"),
    # 回放不进 images_replay → 出口②③
    ("S4 回放进生产树", PS,
     [("QLatin1String(bReplay ? vision::kImageTreeReplay : vision::kImageTreeProd)", "QLatin1String(vision::kImageTreeProd)")],
     "sf:*TestPersistService*"),
    # 不看闸门 → 出口⑥（停存）
    ("S4 不看闸门", PS,
     [("        const bool bGateOpen = rec.bOk ? m_pJanitor->okOpen() : m_pJanitor->ngOpen();", "        const bool bGateOpen = true;")],
     "sf:*TestPersistService*"),
    # 不抢独占锁 → 出口⑦（第二个出口起来了）
    ("S4 不抢锁", PS,
     [("    if (!m_pLock->tryLock(0)) {", "    if (false && !m_pLock->tryLock(0)) {")],
     "sf:*TestPersistService*"),
    # 装配器不兜出口的异常 → 装配器用例（出口抛异常后界面回调断了）
    ("S4 不兜出口异常", SA,
     [("            try { pPersist->onRecord(rec); }\n            catch (...) { QZ_LOGE(\"Assembler\", QStringLiteral(\"落盘出口处理 %1 的记录时抛异常\").arg(rec.strStation)); }",
       "            pPersist->onRecord(rec);")],
     "sf:*TestSolutionAssembler*"),
    # 界面回调先于出口 → 装配器用例（顺序）
    ("S4 先交界面", SA,
     [("            try { pPersist->onRecord(rec); }\n            catch (...) { QZ_LOGE(\"Assembler\", QStringLiteral(\"落盘出口处理 %1 的记录时抛异常\").arg(rec.strStation)); }\n            if (fn) fn(rec);",
       "            if (fn) fn(rec);\n            try { pPersist->onRecord(rec); }\n            catch (...) { QZ_LOGE(\"Assembler\", QStringLiteral(\"落盘出口处理 %1 的记录时抛异常\").arg(rec.strStation)); }")],
     "sf:*TestSolutionAssembler*"),
    # 池块不加在途 K → 装配器用例
    ("S4 池块不加 K", SA,
     [("    return nBase + nExtraStations * (nQueueCap + 4) + 4 + (nPersistInFlight > 0 ? nPersistInFlight : 0);",
       "    return nBase + nExtraStations * (nQueueCap + 4) + 4;")],
     "sf:*TestSolutionAssembler*"),
    # 装配前不等写图队列 → 装配器用例（调用序列）
    ("S4 装配不先告知", SA,
     [("    if (m_pPersist) m_pPersist->beginAssembly(solution.strName);", "")],
     "sf:*TestSolutionAssembler*"),
    # 底栏：NG 停存不报红（排在 OK 停存之后）→ 存图格①
    ("S5 NG 停存不优先", PF,
     [("    } else if (!st.bNgGateOpen) {", "    } else if (false && !st.bNgGateOpen) {")],
     "sf:*TestPersistFooter*"),
    # 报警不限频 → 存图格③
    ("S5 报警不限频", PF,
     [("bool dueAgain(qint64 nLastMs, qint64 nNowMs) { return nLastMs < 0 || nNowMs - nLastMs >= kRepeatMs; }",
       "bool dueAgain(qint64 nLastMs, qint64 nNowMs) { (void)nLastMs; (void)nNowMs; return true; }")],
     "sf:*TestPersistFooter*"),
    # 导出不加 BOM → 导出①
    ("S5 导出无 BOM", RE,
     [("                    f.write(\"\\xEF\\xBB\\xBF\");", "")],
     "sf:*TestRecordExport*"),
    # 逗号不加引号 → 导出②
    ("S5 逗号不转义", RE,
     [("    const bool bQuote = s.contains(QLatin1Char(',')) || ", "    const bool bQuote = ")],
     "sf:*TestRecordExport*"),
    # 调大最低剩余不算更激进 → 配置⑦
    ("S5 最低剩余方向反", SC,
     [("    if (to.disk.dMinFreeGB > from.disk.dMinFreeGB)", "    if (to.disk.dMinFreeGB < from.disk.dMinFreeGB)")],
     "sf:*TestStorageConfig*"),
]
