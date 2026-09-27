# -*- coding: utf-8 -*-
# ① P2（写库）+ P3（清盘）+ AsyncSink 预留格的变异清单：python docs/handoff-wip/scripts/mut_run.py muts_s2（在仓库根跑）
AS = "src/00工程底座/AsyncSink.h"
RS = "src/10应用/存储/RecordStore.cpp"
DJ = "src/10应用/存储/DiskJanitor.cpp"

MUTS = [
    # 预留格不生效 → 落盘出口⑩（回报被拒）
    ("S2 预留格失效", AS,
     [("    bool submitReserved(T item) { return submitImpl(std::move(item), m_cfg.nCapacity + (m_cfg.nReserve > 0 ? m_cfg.nReserve : 0)); }",
       "    bool submitReserved(T item) { return submitImpl(std::move(item), m_cfg.nCapacity); }")],
     "sf:*TestAsyncSink*"),
    # 空闲不提交 → 写库①②（不 stop 读不到）
    ("S2 空闲不提交", RS,
     [("    void onIdle(bool bDraining) {\n        commit();", "    void onIdle(bool bDraining) {")],
     "sf:*TestRecordStore*"),
    # 回报不看「已交写」→ 写库③（失败的被清理覆盖、被拒的被改成失败）
    ("S2 回报不看原状态", RS,
     [("\"UPDATE runs SET image_state = ? WHERE image = ? AND image_state = 1\"", "\"UPDATE runs SET image_state = ? WHERE image = ?\"")],
     "sf:*TestRecordStore*"),
    # 修剪不看暂停 → 写库④（日期无效时也删了）
    ("S2 暂停也修剪", RS,
     [("        const QDate dToday = m_cfg.fnToday ? m_cfg.fnToday() : QDate::currentDate();\n        if (!dToday.isValid()) return;   // 20260927 ZJH 清盘线程识破了时钟前跳：暂停修剪，挂着等恢复",
       "        const QDate dToday0 = m_cfg.fnToday ? m_cfg.fnToday() : QDate::currentDate();\n        const QDate dToday = dToday0.isValid() ? dToday0 : QDate(2026, 10, 10);")],
     "sf:*TestRecordStore*"),
    # 「留 N 天」差一天 → 写库④
    ("S2 修剪差一天", RS,
     [("        const QString strCutoff = dToday.addDays(-(nDays - 1)).toString(QStringLiteral(\"yyyy-MM-dd\"));",
       "        const QString strCutoff = dToday.addDays(-nDays).toString(QStringLiteral(\"yyyy-MM-dd\"));")],
     "sf:*TestRecordStore*"),
    # 无图写空串 → 写库①（image IS NULL 数不对）
    ("S2 无图写空串", RS,
     [("        q.bindValue(13, nullableText(r.strImage));", "        q.bindValue(13, r.strImage.isNull() ? QString(QLatin1String(\"\")) : r.strImage);")],
     "sf:*TestRecordStore*"),
    # auto_vacuum 放到 WAL 之后 → 写库⑥（新库不是增量回收）
    ("S2 回收模式设晚了", RS,
     [("            if (!run(QStringLiteral(\"PRAGMA auto_vacuum=INCREMENTAL\"))) return giveUp(QStringLiteral(\"初始化库失败：%1\").arg(strStep));\n", ""),
      ("            if (!run(QStringLiteral(\"PRAGMA synchronous=FULL\"))) return giveUp(QStringLiteral(\"初始化库失败：%1\").arg(strStep));\n",
       "            if (!run(QStringLiteral(\"PRAGMA synchronous=FULL\"))) return giveUp(QStringLiteral(\"初始化库失败：%1\").arg(strStep));\n            run(QStringLiteral(\"PRAGMA auto_vacuum=INCREMENTAL\"));\n")],
     "sf:*TestRecordStore*"),
    # 新版本库也写 → 写库⑤
    ("S2 新版本也写", RS,
     [("q.next() && q.value(0).toInt() > kSchemaVersion) {\n                return giveUp", "q.next() && q.value(0).toInt() > 1000) {\n                return giveUp")],
     "sf:*TestRecordStore*"),
    # 保留天数差一天（留 N+1 天）→ 清盘①
    ("S3 保留差一天", DJ,
     [("            if (nKeep > 0 && nAge >= nKeep) return make(", "            if (nKeep > 0 && nAge > nKeep) return make(")],
     "sf:*TestDiskJanitor*"),
    # 剩余不足也删 NG → 清盘③
    ("S3 剩余不足删 NG", DJ,
     [("    if (bOverCap && dToday.isValid()) {\n        for (const JanitorBucket& b : v) {\n            if (b.strTree != strProd || b.bOk || b.strDay >= strToday) continue;",
       "    if (dToday.isValid()) {\n        for (const JanitorBucket& b : v) {\n            if (b.strTree != strProd || b.bOk || b.strDay >= strToday) continue;")],
     "sf:*TestDiskJanitor*"),
    # 不守 NG 最少保留天数 → 清盘②
    ("S3 NG 保底失效", DJ,
     [("            if (d.isValid() && d.daysTo(dToday) >= policy.nNgKeepMinDays) return make(", "            if (d.isValid()) return make(")],
     "sf:*TestDiskJanitor*"),
    # 回放不先删 → 清盘②顺序
    ("S3 回放不优先", DJ,
     [("        if (bRa != bRb) return bRa;", "        if (bRa != bRb) return bRb;")],
     "sf:*TestDiskJanitor*"),
    # 配置有误照删 → 清盘①
    ("S3 坏配置照删", DJ,
     [("    if (policy.bTrusted && !policy.bRetentionPaused && dToday.isValid()) {", "    if (!policy.bRetentionPaused && dToday.isValid()) {")],
     "sf:*TestDiskJanitor*"),
    # 闸门没有回差 → 清盘④
    ("S3 闸门无回差", DJ,
     [("    } else if ((nMax <= 0 || nUsedBytes <= nMax / 20 * 19) && bFreeBackOk) {\n        g.bOkOpen = true;",
       "    } else if ((nMax <= 0 || nUsedBytes <= nMax) && bFreeBackOk) {\n        g.bOkOpen = true;")],
     "sf:*TestDiskJanitor*"),
    # 钻进联接点 → 清盘⑤（账把联接点里的文件也算进去）
    ("S3 钻联接点", DJ,
     [("            for (const QFileInfo& fiSt : QDir(fiDay.absoluteFilePath()).entryInfoList(dirFilter)) {\n                if (isLinkLike(fiSt)) continue;",
       "            for (const QFileInfo& fiSt : QDir(fiDay.absoluteFilePath()).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {")],
     "sf:*TestDiskJanitor*"),
    # 别人的文件也删 → 清盘⑤（index.json 没了）
    ("S3 删别人的文件", DJ,
     [("        if (isLinkLike(fi) || !vision::isPersistImageName(fi.fileName())) continue;   // 20260927 ZJH 别人的文件一个不碰",
       "        if (isLinkLike(fi)) continue;")],
     "sf:*TestDiskJanitor*"),
    # 新文件也删 → 清盘⑥
    ("S3 新文件也删", DJ,
     [("        if (nNow - fi.lastModified().toMSecsSinceEpoch() < m_cfg.nProtectRecentMs) {", "        if (false) {")],
     "sf:*TestDiskJanitor*"),
    # 启动时不查隔太久 → 清盘⑦
    ("S3 不查启动间隔", DJ,
     [("            if (dLast.isValid() && dToday.isValid() && dLast.daysTo(dToday) > kStartupGapDays && !m_policy.bRetentionPaused) {",
       "            if (false) {")],
     "sf:*TestDiskJanitor*"),
    # 运行中不查漂移 → 清盘⑦
    ("S3 不查漂移", DJ,
     [("            if (nDrift > kRuntimeDriftMs) {", "            if (false && nDrift > kRuntimeDriftMs) {")],
     "sf:*TestDiskJanitor*"),
    # 回报漏了（不调 fnPurged）→ 清盘⑤
    ("S3 不回报删了什么", DJ,
     [("        if (m_cfg.fnPurged) m_cfg.fnPurged(lstDeleted);", "")],
     "sf:*TestDiskJanitor*"),
]
