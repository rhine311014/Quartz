// 20260908 ZJH U1-d：buildDisplayPack 实现——原地从 StationRunner::runOne 搬来（逻辑与三道闸门一字不差），
// 供 StationRunner 与后续「编辑器本地试跑」（LocalFlowRunner）共用同一套打包与合格判定口径
#include "DisplayPack.h"
// 20260908 ZJH U1-d Task2 Ruling1：DisplayPack.h 已把这里的直接 include 换成前置声明 struct RunReport，
// 本 .cpp 要访问 rep.nodes/rep.bAborted 等字段（NodeReport 同理），必须自己补全 FlowEngine.h 的完整定义
#include "FlowEngine.h"

namespace quartz::vision {

// 20260908 ZJH 按拓扑序（rep.nodes 的顺序，即 RunReport::nodes）收各节点的 ok/items/overlay，节点状态与耗时来自报告。
// 节点没写 ok（S0 的算子）就按「状态 Ok 即通过」。判定节点由调用方以名字表 lstJudgeNodes 给出——本函数只认名字，
// 不碰工具实例（typeName()），因而不依赖 FlowInstance，编辑器/节点设置窗口的本地试跑不必先拼出一份 FlowInstance
DisplayPack buildDisplayPack(const RunReport& rep, const abi::ResultTable& table, const QStringList& lstJudgeNodes) {
    DisplayPack pack;                 // 20260908 ZJH 局部值对象；原 StationRunner::runOne 里是 shared_ptr<DisplayPack>（pPack），调用方按需自己包一层
    bool bAll = true;                 // 20260908 ZJH 故障维度累计：任一节点不合格就永久置假
    bool bHasJudge = false, bJudgeOk = false;   // 20260908 ZJH 判据维度：是否存在判定节点、该判定节点自己的 ok
    for (const NodeReport& nr : rep.nodes) {
        const QString strOkKey = abi::ResultTable::keyOf(nr.strName, QLatin1String(abi::kFieldOk));
        // 20260918 ZJH 用户 09-18 节点勾选：**停用的节点算通过**。它是用户主动勾掉的处置，不是故障——
        // 当成 NG 会让"勾掉一个暂时不用的检查项"直接把整条流程判废，那就没人敢用这个勾选框了。
        // 与 Timeout/Failed 的分别正在这里：那两个是"本该跑却没跑成"，这个是"本就不该跑"。
        // 它也不写 ok 键（算子没跑过），所以下面那句 hasScalar 分支天然不会把它改掉
        // 20260927 ZJH ④ J1 例外：**停用的判定**由引擎写了 ok=false（FlowEngine.cpp 跳过出口），下面那句照常把它读成不合格——
        // 口径只在引擎一处定，这里不另加判定特例（加了反而会与发送结果 {result} 读表的口径分叉）
        bool bNodeOk = nr.status == abi::ToolStatus::Ok || nr.status == abi::ToolStatus::Skipped;
        if (table.hasScalar(strOkKey)) { const QVariantList lst = table.scalar(strOkKey); bNodeOk = bNodeOk && !lst.isEmpty() && lst.first().toBool(); }
        // 20260904 ZJH 终审 I3：bNodeOk 提到 push 之前算，随 NodeBrief 一起存给界面（RailBar 要靠它区分「NG」与「合格」）
        // 20260914 ZJH M0-T2（U-07）：把 nr.strErr 一起带上。这一跳从前是断的——错误原因一路捕获到
        // NodeReport 就停在内核里，界面只看得到一个红点、看不到「为什么」，现场只能去翻日志文件
        // 20260927 ZJH ④：改成按字段名赋值。原来的位置初始化 {名, 状态, 耗时, ok, 错误} 在尾部加了 skipReason 之后照样编得过，
        // 只是它会静默停在 None——评审点名的坑，用例 TestDisplayPack「跳过原因原样送进简报」钉住
        NodeBrief brief;
        brief.strNode = nr.strName;
        brief.status = nr.status;
        brief.nUs = nr.nUs;
        brief.bOk = bNodeOk;
        brief.strError = nr.strErr;
        brief.skipReason = nr.skipReason;
        brief.nInstances = nr.nInstances;   // 20260928 ZJH ⑤b P3a
        brief.bCavity = nr.bCavity;         // 20260928 ZJH ⑤b P5a：穴位模式（「k 号穴」）
        // 20260928 ZJH ⑤b P3a：第一个不合格的个（oks 里第一个有值且为假的）；空穴占位是无效值，不算（空穴的 NG 由源节点报，R9）
        const QVariantList lstOks = table.scalar(abi::ResultTable::keyOf(nr.strName, QLatin1String(abi::kFieldOks)));
        for (int k = 0; k < lstOks.size(); ++k) {
            if (lstOks.at(k).isValid() && !lstOks.at(k).toBool()) { brief.nFirstNg = k; break; }
        }
        // 20260927 ZJH ④：条件节点（表里有 <节点>.branch，保留字段名，只有条件输出它）带上放行结论与读到的值
        const QString strBranchKey = abi::ResultTable::keyOf(nr.strName, QLatin1String(abi::kFieldBranch));
        if (nr.status != abi::ToolStatus::Skipped && table.hasScalar(strBranchKey)) {
            const QVariantList lstBranch = table.scalar(strBranchKey);
            brief.nGate = (!lstBranch.isEmpty() && lstBranch.first().toBool()) ? 1 : 2;
            const QVariantList lstText = table.scalar(abi::ResultTable::keyOf(nr.strName, QStringLiteral("sourceText")));
            brief.strGateValue = lstText.isEmpty() ? QString() : lstText.first().toString();
        }
        pack.nodes.push_back(brief);
        for (abi::CheckItem it : abi::checkItemsFromList(table.scalar(abi::ResultTable::keyOf(nr.strName, QLatin1String(abi::kFieldItems))))) { it.strNode = nr.strName; pack.items.push_back(it); }
        for (abi::OverlayItem ov : abi::overlaysFromList(table.scalar(abi::ResultTable::keyOf(nr.strName, QLatin1String(abi::kFieldOverlay))))) { ov.strNode = nr.strName; pack.overlays.push_back(ov); }
        // 20260908 ZJH 判定节点识别原来靠 m_pFlow->tools.find(...)->typeName()=="Judge"（需要工具实例）；
        // 抽成公开函数后调用方只给名字表，这里改成按名字查表，语义不变（调用方负责按 typeName()=="Judge" 收集名字）
        if (lstJudgeNodes.contains(nr.strName)) { bHasJudge = true; bJudgeOk = bNodeOk; }
        bAll = bAll && bNodeOk;
    }
    // 20260904 ZJH 终审 I1：三道闸门缺一不可，尤其 bAll 不能像原来那样在有判定节点时被整个丢掉。
    // ① !bAborted：本轮被停止，结论无效；
    // ② bAll：**故障维度**——任何节点 status 非 Ok（引擎超时未跑、算子抛异常被转 Failed）都不许判合格。
    //    判定算子扫的是结果表里的 `节点.ok` 键，而「还没跑到算子第一条语句就挂了」的节点根本没写过这个键，
    //    判定看不见它；判定又只在自己那一刻扫表，排在它后面的节点即使写了 ok=false 它也扫不到。
    //    只看判定 = 一个真故障可以被报成「合格」，踩的正是本项目的红线（spec §2 原则 3）；
    // ③ 判定节点的 ok：**判据维度**，跨节点的业务判据只有这一份（S1 决策 2）。
    // 两个维度正交，AND 起来只会更严，不会互相顶掉。多判定节点也不必单独处理：每个 Judge 都会写自己的
    // `节点.ok`，②的 bAll 已经把它们全部 AND 进来了，bJudgeOk 只是「最后一个」也不会漏判
    pack.bOk = !rep.bAborted && bAll && (bHasJudge ? bJudgeOk : true);
    return pack;   // 20260908 ZJH 值返回：调用方（StationRunner）需要 shared_ptr 时自己 std::make_shared<DisplayPack>(buildDisplayPack(...))
}


abi::FramePtr displayFrameFor(const abi::ResultTable& table, const QStringList& lstImageSourceNodes, const abi::FramePtr& pCamera) {
    for (const QString& strNode : lstImageSourceNodes) {
        const QString strFileKey = abi::ResultTable::keyOf(strNode, QStringLiteral("sourceFile"));
        if (!table.hasScalar(strFileKey)) continue;
        const QVariantList lst = table.scalar(strFileKey);
        if (lst.isEmpty() || lst.first().toString().isEmpty()) continue;   // 相机来源：sourceFile 为空串
        const QString strImgKey = abi::ResultTable::keyOf(strNode, QStringLiteral("image"));
        if (!table.hasImage(strImgKey)) continue;
        // 20260909 ZJH 拷贝构造继承 nFrameId/nTsUs/nPartNo/strCamera/source/pKeepAlive（同 LocalFlowRunner 的源图回填做法，
        // Frame.h 契约：跨 FramePtr 生命周期持图必须带 pKeepAlive），只把像素换成算子实际读到的文件图
        auto pShown = pCamera ? std::make_shared<abi::Frame>(*pCamera) : std::make_shared<abi::Frame>();
        pShown->hoImage = table.image(strImgKey);
        return pShown;
    }
    // 20260909 ZJH U1-e A 修复轮 1（I1）：走到这里说明**没有**任何图像源节点交出可用的图（相机来源正常路径，
    // 或者文件/文件夹来源读图失败——路径写错、文件被删、格式不认）。前者 pCamera 是相机帧，像素齐全，原样返回；
    // 后者 pCamera 是 FrameClock 的节拍帧，hoImage 从来没被初始化过（设计 §3.3：节拍帧只带元数据不占池块）。
    // 把一个未初始化的 HImage 交给界面的后果不是"这一帧没图"，而是 HalconView 每帧抛两次 HALCON 异常
    // （读图幅那次 + DispObj 那次），第二次抛在 try 块中间，紧跟其后的 FlushBuffer() 被整段跳过——屏幕就冻在
    // **上一张好图**上，操作员看着一张早就过期的画面以为还在实时刷新，比黑屏危险得多，日志还被 Warn 刷屏。
    // 交空指针才是如实的表达："这一轮没有图可显示"。已核实全部消费方都容忍空 pFrame：HalconView::showRecord
    // 用 `if (view.pFrame)` 守住、redraw() 有 `!m_bStatic && !m_pFrame` 的清屏分支，StationTile/DisplayThrottle/
    // SignalBridge 传的都是 shared_ptr 本身不解引用，RunRecord::pFrame 本来就允许为空（超时记录一直是空的）
    if (pCamera && !pCamera->hoImage.IsInitialized()) return abi::FramePtr();
    return pCamera;
}
}
