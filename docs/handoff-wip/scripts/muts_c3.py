# -*- coding: utf-8 -*-
# ④ P3（逐件留痕：记录库 skips 列 / 导出列；无头 skipped 计数）的变异清单：
#   python docs/handoff-wip/scripts/mut_run.py muts_c3（在仓库根跑）
RS = "src/10应用/存储/RecordStore.cpp"
RE = "src/10应用/存储/RecordExport.cpp"
HR = "src/10应用/HeadlessRunner.cpp"

MUTS = [
    ("C3 停用也记留痕", RS,
     [("        if (n.status != abi::ToolStatus::Skipped || n.skipReason != vision::SkipReason::Branch) continue;",
       "        if (n.status != abi::ToolStatus::Skipped) continue;")], "sf:*TestRecordStore*"),
    ("C3 不写留痕", RS,
     [("        q.bindValue(17, nullableText(skipsJson(r.nodes)));", "        q.bindValue(17, QVariant());")], "sf:*TestRecordStore*"),
    ("C3 不补列", RS,
     [("            if (!bHasSkips && !run(QStringLiteral(\"ALTER TABLE runs ADD COLUMN skips TEXT\"))) {",
       "            if (false && !run(QStringLiteral(\"ALTER TABLE runs ADD COLUMN skips TEXT\"))) {")], "sf:*TestRecordStore*"),
    ("C3 每次都补列", RS,
     [("            if (!bHasSkips && !run(QStringLiteral(\"ALTER TABLE runs ADD COLUMN skips TEXT\"))) {",
       "            if (!run(QStringLiteral(\"ALTER TABLE runs ADD COLUMN skips TEXT\"))) {")], "sf:*TestRecordStore*"),
    ("C3 导出缺列照选", RE,
     [("\"FROM runs WHERE day >= ? AND day <= ?\").arg(bHasSkips ? QStringLiteral(\"skips\") : QStringLiteral(\"NULL\"));",
       "\"FROM runs WHERE day >= ? AND day <= ?\").arg(QStringLiteral(\"skips\"));")], "sf:*TestRecordExport*"),
    ("C3 导出不加表头", RE,
     [("                                                 QStringLiteral(\"不适用的节点\")};", "                                                };")],
     "sf:*TestRecordExport*"),
    ("C3 无头停用也数", HR,
     [("                if (nr.skipReason == SkipReason::Branch) ++mapNodeSkipped[rec.strStation][nr.strName];",
       "                ++mapNodeSkipped[rec.strStation][nr.strName];")], "sf:*TestHeadless*"),
    ("C3 无头不数不适用", HR,
     [("                if (nr.skipReason == SkipReason::Branch) ++mapNodeSkipped[rec.strStation][nr.strName];", "                (void)0;")],
     "sf:*TestHeadless*"),
    ("C3 无头不打 skipped", HR,
     [("                    << \" skipped=\" << tally.mapNodeSkipped[strStation][strNode] << \"\\n\";", "                    << \"\\n\";")],
     "sf:*TestHeadless*"),
]
