# -*- coding: utf-8 -*-
# ① P0（AsyncSink 钩子 + ImageWriter 修缺陷）的变异清单：python docs/handoff-wip/scripts/mut_run.py muts_s0（在仓库根跑，先 mkdir .tmp_test）
AS = "src/00工程底座/AsyncSink.h"
IWH = "src/01视觉内核/ImageWriter.h"
IWC = "src/01视觉内核/ImageWriter.cpp"

MUTS = [
    # 排空不叫空闲 → 用例⑥等不到空闲钩子（「停线几小时也不丢最后一批」那条保证）
    ("S0 排空不叫空闲", AS,
     [("                if (m_deque.empty() && bWroteSinceIdle && m_hooks.fnIdle) {", "                if (false && m_deque.empty() && bWroteSinceIdle && m_hooks.fnIdle) {")],
     "sf:*TestAsyncSink*"),
    # 退出前不补空闲 → 用例⑨「退出前那次空闲知道在排空」拿不到
    ("S0 退出不补提交", AS,
     [("        if (bWroteSinceIdle) callHook(m_hooks.fnIdle, \"idle\", bDrainingSeen);", "        (void)bWroteSinceIdle;")],
     "sf:*TestAsyncSink*"),
    # 放弃的不回报 → 用例⑨回报条数对不上
    ("S0 放弃不回报", AS,
     [("                    for (T& one : dqAbandoned) callHook(m_hooks.fnAbandon, \"abandon\", one);", "")],
     "sf:*TestAsyncSink*"),
    # 退出钩子不知道超时 → 用例⑨ nExitOverdue 应为 1
    ("S0 超时标记丢了", AS,
     [("        callHook(m_hooks.fnThreadExit, \"threadExit\", bOverdue);", "        callHook(m_hooks.fnThreadExit, \"threadExit\", false);")],
     "sf:*TestAsyncSink*"),
    # 线程起来后仍收钩子 → 用例⑧（晚设的钩子不该生效）
    ("S0 晚设钩子也收", AS,
     [("    void setHooks(Hooks hooks) { if (!m_thread.joinable()) m_hooks = std::move(hooks); }", "    void setHooks(Hooks hooks) { m_hooks = std::move(hooks); }")],
     "sf:*TestAsyncSink*"),
    # tiff 扩展名退回 HC3 的 'tiff'（HALCON 实际落 .tif）→ 用例⑤ c.tif 不存在
    ("S0 tiff 扩展名退回", IWC,
     [("        *pHalconFormat = QStringLiteral(\"tiff\");\n        *pExt = QStringLiteral(\"tif\");", "        *pHalconFormat = QStringLiteral(\"tiff\");\n        *pExt = QStringLiteral(\"tiff\");")],
     "sf:*TestImageWriter*"),
    # JPEG 质量不传 → 用例⑥ 格式串与文件大小对照
    ("S0 质量不传", IWC,
     [("        *pHalconFormat = (nJpegQuality >= 1 && nJpegQuality <= 100) ? QStringLiteral(\"jpeg %1\").arg(nJpegQuality) : QStringLiteral(\"jpeg\");",
       "        *pHalconFormat = QStringLiteral(\"jpeg\");")],
     "sf:*TestImageWriter*"),
    # 认可的扩展名也补一个 → 用例⑤ f.tiff 变成 f.tiff.tif
    ("S0 扩展名总是补", IWC,
     [("    if (acceptedExts(strExt).contains(strSuffix)) return strPath;", "    (void)strSuffix;")],
     "sf:*TestImageWriter*"),
    # 失败不回报 → 用例⑦ nDoneFail 等不到
    ("S0 失败不回报", IWC,
     [("        if (job.fnDone) {\n            // 20260927 ZJH 回报方抛异常", "        if (job.fnDone && bOk) {\n            // 20260927 ZJH 回报方抛异常")],
     "sf:*TestImageWriter*"),
    # 不装放弃钩子 → 用例⑧ 放弃的没回报
    ("S0 写图放弃不回报", IWC,
     [("        m_sink.setHooks(hooks);", "        (void)hooks;")],
     "sf:*TestImageWriter*"),
    # 成员顺序改回「额度先还」→ 用例⑨ 还额度时帧还在
    ("S0 额度先于帧还", IWH,
     [("    std::shared_ptr<void> pToken;                        // 20260927 ZJH ① P0：在途令牌，见下方说明；**必须排第一**\n", ""),
      ("    // 20260927 ZJH ① P0：在途令牌（成员在结构体最前面）。", "    std::shared_ptr<void> pToken;\n    // 20260927 ZJH ① P0：在途令牌（成员在结构体最前面）。")],
     "sf:*TestImageWriter*"),
]
