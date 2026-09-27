# -*- coding: utf-8 -*-
# ① P1（StorageConfig + PersistPolicy 纯逻辑）的变异清单：python docs/handoff-wip/scripts/mut_run.py muts_s1（在仓库根跑）
PP = "src/01视觉内核/PersistPolicy.cpp"
SC = "src/01视觉内核/StorageConfig.cpp"

MUTS = [
    # 中止照样存图 → 策略①（中止哪种模式都不存）红
    ("S1 中止照存", PP,
     [("    if (bAborted) return d;     // 20260927 ZJH 评审 v2（R2）：中止只写库，不推抽样计数", "    (void)bAborted;")],
     "sf:*TestPersistPolicy*"),
    # 抽样时 NG 不再全存 → 策略②红
    ("S1 抽样丢 NG", PP,
     [("        if (!bOk && policy.bSampleKeepNg) {", "        if (false && !bOk && policy.bSampleKeepNg) {")],
     "sf:*TestPersistPolicy*"),
    # 抽样从第 N 件起存（不是第 1 件）→ 策略②红
    ("S1 抽样错位", PP,
     [("            d.bSave = (nIdx % nN) == 0;", "            d.bSave = (nIdx % nN) == nN - 1;")],
     "sf:*TestPersistPolicy*"),
    # 尾部点不去掉 → 策略③红
    ("S1 尾点不去", PP,
     [("    while (!s.isEmpty() && (s.endsWith(QLatin1Char('.')) || s.endsWith(QLatin1Char(' ')))) s.chop(1);", "")],
     "sf:*TestPersistPolicy*"),
    # 件号 0 也写 _P0 → 策略④红
    ("S1 件号零照写", PP,
     [("    if (nPartNo != 0) s += QStringLiteral(\"_P\") + QString::number(nPartNo);", "    s += QStringLiteral(\"_P\") + QString::number(nPartNo);")],
     "sf:*TestPersistPolicy*"),
    # 判定前缀不分大小写 → 策略⑤（ng_ 不该认）红
    ("S1 前缀不分大小写", PP,
     [("    static const QRegularExpression s_re(QStringLiteral(\"^(OK|NG)_", "    static const QRegularExpression s_re(QStringLiteral(\"^(?i:OK|NG)_")],
     "sf:*TestPersistPolicy*"),
    # 覆盖里不是数的数值键被写成缺省值 → 配置③红
    ("S1 坏数值冒充覆盖", SC,
     [("            const bool bUsable = bNumeric ? k.value().isDouble() : lstKeyWarn.isEmpty();", "            const bool bUsable = bNumeric ? true : lstKeyWarn.isEmpty();")],
     "sf:*TestStorageConfig*"),
    # 不认识的顶层键不保留 → 配置④红
    ("S1 丢未知键", SC,
     [("        if (!knownTopKeys().contains(it.key())) c.extra.insert(it.key(), it.value());", "        (void)it;")],
     "sf:*TestStorageConfig*"),
    # 网络路径放行 → 配置⑤红
    ("S1 放行网络路径", SC,
     [("    if (strResolved.startsWith(QStringLiteral(\"//\")) || ", "    if (false && strResolved.startsWith(QStringLiteral(\"//\")) || ")],
     "sf:*TestStorageConfig*"),
    # 格式名不校验 → 配置②（gif 应退回缺省）红
    ("S1 格式不校验", SC,
     [("    if (!ImageWriter::formatSpec(s, 0, &strHalcon, &strExt) || s.isEmpty()) {", "    if (s.isEmpty()) {")],
     "sf:*TestStorageConfig*"),
    # 坏文件当好文件 → 配置①红
    ("S1 坏文件不报", SC,
     [("        if (pErr) *pErr = QStringLiteral(\"%1 不是合法的 JSON 对象：%2（偏移 %3）\").arg(strPath, je.errorString()).arg(je.offset);\n        return false;",
       "        if (pErr) *pErr = QStringLiteral(\"%1 不是合法的 JSON 对象：%2（偏移 %3）\").arg(strPath, je.errorString()).arg(je.offset);\n        return true;")],
     "sf:*TestStorageConfig*"),
]
