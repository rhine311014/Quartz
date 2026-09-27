# -*- coding: utf-8 -*-
# ③ P4（试跑注入本工位标定）的变异清单：python docs/handoff-wip/scripts/mut_run.py muts_p4（在仓库根跑，先 mkdir .tmp_test）
LFR = "src/07适配层/LocalFlowRunner.cpp"

MUTS = [
    # 不注入标定 → 像素转物理拿不到 mm/px，执行器用例红
    ("P4 不注入", LFR,
     [("    rc.pCalib = calibFor(req.strCalibration);", "    rc.pCalib = nullptr;")],
     "sf:*TestLocalFlowRunner*"),
    # 缓存只按路径（不看修改时间与大小）→ 重新标定后仍用旧的 0.05，「拿到新值」红
    ("P4 只按路径缓存", LFR,
     [("                               .arg(fi.exists() ? fi.lastModified().toMSecsSinceEpoch() : -1)\n                               .arg(fi.exists() ? fi.size() : -1);",
       "                               .arg(0)\n                               .arg(0);")],
     "sf:*TestLocalFlowRunner*"),
    # 装不上时给一个 1 mm/px 的假标定 → 「文件缺失照产线报没有标定」红
    ("P4 装不上给假标定", LFR,
     [("        m_pCalib.reset();   // 装不上：不注入", "        m_pCalib = std::make_unique<vision::CalibTable>(); m_pCalib->setScale(1.0, nullptr);   // 装不上：不注入")],
     "sf:*TestLocalFlowRunner*"),
    # 批跑不问组合根要标定 → 批跑用例红
    ("P4 批跑不带标定", "src/07适配层/BatchRunner.cpp",
     [("        if (m_fnCalibrationOf) req.strCalibration = m_fnCalibrationOf(strStation);   // 20260927 ZJH ③ P4：本工位标定\n", "")],
     "sf:*TestBatchRunner*"),
]
