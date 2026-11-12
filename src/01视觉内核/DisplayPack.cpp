// 20260908 ZJH U1-d：buildDisplayPack 实现——原地从 StationRunner::runOne 搬来（逻辑与三道闸门一字不差），
// 供 StationRunner 与后续「编辑器本地试跑」（LocalFlowRunner）共用同一套打包与合格判定口径
#include "DisplayPack.h"
// 20260908 ZJH U1-d Task2 Ruling1：DisplayPack.h 已把这里的直接 include 换成前置声明 struct RunReport，
// 本 .cpp 要访问 rep.nodes/rep.bAborted 等字段（NodeReport 同理），必须自己补全 FlowEngine.h 的完整定义
#include "FlowEngine.h"
#include "StationFrameSource.h"   // 20261111 ZJH routeFrameTag（多路显示帧的标签）

namespace quartz::vision {

// 20260908 ZJH 按拓扑序（rep.nodes 的顺序，即 RunReport::nodes）收各节点的 ok/items/overlay，节点状态与耗时来自报告。
// 节点没写 ok（S0 的算子）就按「状态 Ok 即通过」。判定节点由调用方以名字表 lstJudgeNodes 给出——本函数只认名字，
// 不碰工具实例（typeName()），因而不依赖 FlowInstance，编辑器/节点设置窗口的本地试跑不必先拼出一份 FlowInstance
DisplayPack buildDisplayPack(const RunReport& rep, const abi::ResultTable& table, const QStringList& lstJudgeNodes) {
    DisplayPack pack;                 // 20260908 ZJH 局部值对象；原 StationRunner::runOne 里是 shared_ptr<DisplayPack>（pPack），调用方按需自己包一层
    bool bAll = true;                 // 20260908 ZJH 故障维度累计：任一节点不合格就永久置假
    bool bHasJudge = false, bJudgeOk = false;   // 20260908 ZJH 判据维度：是否存在判定节点、该判定节点自己的 ok
    for (const NodeReport& nr : rep.nodes) {    // 20261031 ZJH 按拓扑序逐个节点收集
        const QString strOkKey = abi::ResultTable::keyOf(nr.strName, QLatin1String(abi::kFieldOk));  // 20261031 ZJH 本节点在结果表里的「ok」键
        // 20260918 ZJH 用户 09-18 节点勾选：**停用的节点算通过**。它是用户主动勾掉的处置，不是故障——
        // 当成 NG 会让"勾掉一个暂时不用的检查项"直接把整条流程判废，那就没人敢用这个勾选框了。
        // 与 Timeout/Failed 的分别正在这里：那两个是"本该跑却没跑成"，这个是"本就不该跑"。
        // 它也不写 ok 键（算子没跑过），所以下面那句 hasScalar 分支天然不会把它改掉
        // 20260927 ZJH ④ J1 例外：**停用的判定**由引擎写了 ok=false（FlowEngine.cpp 跳过出口），下面那句照常把它读成不合格——
        // 口径只在引擎一处定，这里不另加判定特例（加了反而会与发送结果 {result} 读表的口径分叉）
        bool bNodeOk = nr.status == abi::ToolStatus::Ok || nr.status == abi::ToolStatus::Skipped;
        // 20261031 ZJH 算子写了 ok 键就再与它取与：键值为空或为假都算不合格
        if (table.hasScalar(strOkKey)) { const QVariantList lst = table.scalar(strOkKey); bNodeOk = bNodeOk && !lst.isEmpty() && lst.first().toBool(); }
        // 20260904 ZJH 终审 I3：bNodeOk 提到 push 之前算，随 NodeBrief 一起存给界面（RailBar 要靠它区分「NG」与「合格」）
        // 20260914 ZJH M0-T2（U-07）：把 nr.strErr 一起带上。这一跳从前是断的——错误原因一路捕获到
        // NodeReport 就停在内核里，界面只看得到一个红点、看不到「为什么」，现场只能去翻日志文件
        // 20260927 ZJH ④：改成按字段名赋值。原来的位置初始化 {名, 状态, 耗时, ok, 错误} 在尾部加了 skipReason 之后照样编得过，
        // 只是它会静默停在 None——评审点名的坑，用例 TestDisplayPack「跳过原因原样送进简报」钉住
        NodeBrief brief;
        brief.strNode = nr.strName;  // 20261031 ZJH 节点名
        brief.status = nr.status;    // 20261031 ZJH 运行状态
        brief.nUs = nr.nUs;          // 20261031 ZJH 耗时（微秒）
        brief.bOk = bNodeOk;         // 20261031 ZJH 本节点自己的判定
        brief.strError = nr.strErr;  // 20261031 ZJH 失败原因原样带给界面
        brief.skipReason = nr.skipReason;   // 20261031 ZJH 跳过的种类原样带给界面
        brief.nInstances = nr.nInstances;   // 20260928 ZJH ⑤b P3a
        brief.bCavity = nr.bCavity;         // 20260928 ZJH ⑤b P5a：穴位模式（「k 号穴」）
        // 20260928 ZJH ⑤b P3a：第一个不合格的个（oks 里第一个有值且为假的）；空穴占位是无效值，不算（空穴的 NG 由源节点报，R9）
        const QVariantList lstOks = table.scalar(abi::ResultTable::keyOf(nr.strName, QLatin1String(abi::kFieldOks)));
        for (int k = 0; k < lstOks.size(); ++k) {  // 20261031 ZJH 逐个找第一个不合格的
            if (lstOks.at(k).isValid() && !lstOks.at(k).toBool()) { brief.nFirstNg = k; break; }  // 20261031 ZJH 有值且为假才算不合格，找到就记下并停
        }
        // 20260927 ZJH ④：条件节点（表里有 <节点>.branch，保留字段名，只有条件输出它）带上放行结论与读到的值
        const QString strBranchKey = abi::ResultTable::keyOf(nr.strName, QLatin1String(abi::kFieldBranch));
        if (nr.status != abi::ToolStatus::Skipped && table.hasScalar(strBranchKey)) {  // 20261031 ZJH 条件节点且这一轮真跑了：带上放行结论
            const QVariantList lstBranch = table.scalar(strBranchKey);                 // 20261031 ZJH 条件节点写下的放行结果
            brief.nGate = (!lstBranch.isEmpty() && lstBranch.first().toBool()) ? 1 : 2;  // 20261031 ZJH 读到真为放行（1），否则不放行（2）
            const QVariantList lstText = table.scalar(abi::ResultTable::keyOf(nr.strName, QStringLiteral("sourceText")));  // 20261031 ZJH 条件读到的原始值文字
            brief.strGateValue = lstText.isEmpty() ? QString() : lstText.first().toString();  // 20261031 ZJH 没读到就留空
        }
        pack.nodes.push_back(brief);  // 20261031 ZJH 简报存进显示包
        // 20261031 ZJH 收本节点的检查项，每项标上所属节点名后存进显示包
        for (abi::CheckItem it : abi::checkItemsFromList(table.scalar(abi::ResultTable::keyOf(nr.strName, QLatin1String(abi::kFieldItems))))) { it.strNode = nr.strName; pack.items.push_back(it); }
        // 20261031 ZJH 收本节点的叠加图元，每项标上所属节点名后存进显示包
        for (abi::OverlayItem ov : abi::overlaysFromList(table.scalar(abi::ResultTable::keyOf(nr.strName, QLatin1String(abi::kFieldOverlay))))) { ov.strNode = nr.strName; pack.overlays.push_back(ov); }
        // 20260908 ZJH 判定节点识别原来靠 m_pFlow->tools.find(...)->typeName()=="Judge"（需要工具实例）；
        // 抽成公开函数后调用方只给名字表，这里改成按名字查表，语义不变（调用方负责按 typeName()=="Judge" 收集名字）
        if (lstJudgeNodes.contains(nr.strName)) { bHasJudge = true; bJudgeOk = bNodeOk; }
        bAll = bAll && bNodeOk;  // 20261031 ZJH 故障维度累计：任一节点不合格就整轮不合格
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


// 20261031 ZJH 挑出给界面显示的帧：图像源是文件来源时换成算子实际读到的图，否则用相机帧（帧里没像素时交空）
abi::FramePtr displayFrameFor(const abi::ResultTable& table, const QStringList& lstImageSourceNodes, const abi::FramePtr& pCamera, const QStringList& lstRoutes, const QStringList& lstDiskPeers) {
    // 20261111 ZJH 混合工位（相机来源 + 启用着的读盘图像源，lstDiskPeers = diskRoutesOfCameraStation）：主帧仍是相机帧——像素与相机同组帧都保留，
    // 读盘路这一轮有图的各出一个外壳（只拷句柄、不拷像素）追加进同组帧。绝不走下面「换像素」的老分支（否则读盘图会顶掉主相机格的实时画面）
    if (!lstDiskPeers.isEmpty() && pCamera) {
        if (!pCamera->hoImage.IsInitialized()) return abi::FramePtr();   // 20261111 ZJH 主相机帧没像素：交空（理由同文件末尾，别把未初始化的图交给界面）
        auto pMainShell = std::make_shared<abi::Frame>(*pCamera);   // 20261111 ZJH 主帧外壳：拷贝构造继承元数据 / pKeepAlive / 相机同组帧 / 像素句柄（不拷像素）
        for (const QString& strNode : lstDiskPeers) {   // 20261111 ZJH 按流程顺序逐条读盘路
            const QString strFileKey = abi::ResultTable::keyOf(strNode, QStringLiteral("sourceFile"));   // 20261111 ZJH 这一路记录来源文件的键
            if (!table.hasScalar(strFileKey)) continue;   // 20261111 ZJH 这一轮没有这一路的输出（读图失败 / 没跑）：不挂
            const QVariantList lstFile = table.scalar(strFileKey);   // 20261111 ZJH 来源文件路径
            if (lstFile.isEmpty() || lstFile.first().toString().isEmpty()) continue;   // 20261111 ZJH 来源文件为空：不是读盘输出，不挂
            const QString strImgKey = abi::ResultTable::keyOf(strNode, QStringLiteral("image"));   // 20261111 ZJH 这一路交出的图的键
            if (!table.hasImage(strImgKey)) continue;   // 20261111 ZJH 表里没有这张图：不挂
            auto pShell = std::make_shared<abi::Frame>(*pCamera);   // 20261111 ZJH 读盘路外壳：继承元数据（只拷句柄）
            pShell->hoImage = table.image(strImgKey);               // 20261111 ZJH 只换像素（HALCON 句柄引用计数，不拷像素）
            // 20261112 ZJH 评审 B6：读盘图的像素归 HALCON 自己管（hoImage 自带引用计数、不引用相机池块），外壳不该继承相机帧的 pKeepAlive——
            // 存图时读盘路的令牌键是「工位|路标签」、不受相机在途令牌约束，盘慢、读盘图大时继承了会多钉相机池块、可能掉帧
            pShell->pKeepAlive.reset();                             // 20261112 ZJH 外壳不钉相机池
            pShell->strCamera = routeFrameTag(strNode);             // 20261111 ZJH 这一帧是哪一路的（与相机名不会撞）
            pShell->vecPeers.clear();                               // 20261111 ZJH 外壳不套娃（不带相机同组帧）
            pMainShell->vecPeers.push_back(std::move(pShell));      // 20261111 ZJH 挂进主帧的同组帧（排在相机同组帧之后）
        }
        return pMainShell;   // 20261111 ZJH 交回：像素仍是相机的
    }
    // 20261111 ZJH 多图像源（文件 / 文件夹）工位：每一路的图各出一个帧外壳，主帧是流程顺序里第一路有图的，其余挂进它的 vecPeers。
    // lstRoutes 空或只有一路 = 老行为（下面原代码一字不变）
    if (lstRoutes.size() >= 2) {
        std::shared_ptr<abi::Frame> pMain;   // 20261111 ZJH 主帧外壳（第一路有图的那个）
        for (const QString& strNode : lstRoutes) {   // 20261111 ZJH 按流程顺序逐路看
            const QString strFileKey = abi::ResultTable::keyOf(strNode, QStringLiteral("sourceFile"));   // 20261111 ZJH 这一路记录来源文件的键
            if (!table.hasScalar(strFileKey)) continue;   // 20261111 ZJH 这一轮没有这一路的输出（读图失败 / 没跑）：跳过
            const QVariantList lstFile = table.scalar(strFileKey);   // 20261111 ZJH 来源文件路径
            if (lstFile.isEmpty() || lstFile.first().toString().isEmpty()) continue;   // 20261111 ZJH 来源文件为空：不是文件来源的输出，跳过
            const QString strImgKey = abi::ResultTable::keyOf(strNode, QStringLiteral("image"));   // 20261111 ZJH 这一路交出的图的键
            if (!table.hasImage(strImgKey)) continue;   // 20261111 ZJH 表里没有这张图：跳过
            // 20261111 ZJH 帧外壳：拷贝构造继承元数据与 pKeepAlive（只拷句柄、不拷像素），像素换成这一路读到的图；标签打成这一路的，不带同组帧
            auto pShown = pCamera ? std::make_shared<abi::Frame>(*pCamera) : std::make_shared<abi::Frame>();
            pShown->hoImage = table.image(strImgKey);   // 20261111 ZJH 只换像素（HALCON 句柄引用计数，不拷像素）
            pShown->strCamera = routeFrameTag(strNode);   // 20261111 ZJH 这一帧是哪一路的
            pShown->vecPeers.clear();                     // 20261111 ZJH 外壳之间不套娃
            if (!pMain) pMain = pShown;                        // 20261111 ZJH 第一路有图的当主帧
            else pMain->vecPeers.push_back(std::move(pShown));   // 20261111 ZJH 其余有图的挂进主帧的同组帧
        }
        return pMain;   // 20261111 ZJH 一路都没图时为空指针（同老路径「这一轮没有图可显示」的约定）
    }
    for (const QString& strNode : lstImageSourceNodes) {  // 20261031 ZJH 逐个看图像源节点，用第一个交出文件图的
        const QString strFileKey = abi::ResultTable::keyOf(strNode, QStringLiteral("sourceFile"));  // 20261031 ZJH 该节点记录来源文件路径的键
        if (!table.hasScalar(strFileKey)) continue;                        // 20261031 ZJH 没有这个键：不是图像源输出，看下一个
        const QVariantList lst = table.scalar(strFileKey);                 // 20261031 ZJH 来源文件路径
        if (lst.isEmpty() || lst.first().toString().isEmpty()) continue;   // 相机来源：sourceFile 为空串
        const QString strImgKey = abi::ResultTable::keyOf(strNode, QStringLiteral("image"));  // 20261031 ZJH 该节点交出的图像键
        if (!table.hasImage(strImgKey)) continue;  // 20261031 ZJH 表里没有这张图：看下一个
        // 20260909 ZJH 拷贝构造继承 nFrameId/nTsUs/nPartNo/strCamera/source/pKeepAlive（同 LocalFlowRunner 的源图回填做法，
        // Frame.h 契约：跨 FramePtr 生命周期持图必须带 pKeepAlive），只把像素换成算子实际读到的文件图
        auto pShown = pCamera ? std::make_shared<abi::Frame>(*pCamera) : std::make_shared<abi::Frame>();
        pShown->hoImage = table.image(strImgKey);  // 20261031 ZJH 只把像素换成算子读到的文件图
        return pShown;  // 20261031 ZJH 返回换过像素的帧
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
    return pCamera;  // 20261031 ZJH 相机帧原样返回（可能为空）
}
}
