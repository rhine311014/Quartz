# -*- coding: utf-8 -*-
# ① P3 清盘：muts_s2 里活下来的两条，补了用例之后重跑（python docs/handoff-wip/scripts/mut_run.py muts_s2b）
DJ = "src/10应用/存储/DiskJanitor.cpp"

MUTS = [
    ("S3 回放不优先", DJ,
     [("        if (bRa != bRb) return bRa;", "        if (bRa != bRb) return bRb;")],
     "sf:*TestDiskJanitor*"),
    ("S3 新文件也删", DJ,
     [("        if (nNow - fi.lastModified().toMSecsSinceEpoch() < m_cfg.nProtectRecentMs) {", "        if (false) {")],
     "sf:*TestDiskJanitor*"),
]
