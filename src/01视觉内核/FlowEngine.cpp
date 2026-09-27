#include "FlowEngine.h"
#include "CheckItem.h"   // 20260909 ZJH T2 P1 Task 2：kFieldBase 常量（结果表 "base" 字段名，别处不再各自硬编字符串）
#include "Clock.h"
#include "Logger.h"
#include "ITool.h"       // 20260918 ZJH forwardImageOfSkipped 要问算子的 outputFields()
#include "ResultTable.h"
#include <QHash>   // 20260909 ZJH T2 P1 Task 2：mapEffBase 用；虽然 ResultTable.h 间接带得进来，显式声明不依赖它
#include <exception>

namespace quartz::vision {

namespace {

// 20260927 ZJH ④：引擎要认得的算子类型名（01视觉内核不依赖算子插件，与 StationRunner / NodeRefs 同样写字面量）
constexpr const char* kJudgeType = "Judge";   // 判定：停用即写 ok=false（J1）

// 20260918 ZJH 停用节点的图转发（用户 09-18 节点勾选）。规则：这个节点的算子规格里有名为 "image" 的输出字段
// （预处理 / 几何校正 / 表面纹理这一类"图进图出"的节点），就把它**首前驱那条链上最近一张可用的图**原样写进
// 自己的 <节点>.image。为什么按规格判而不是无脑转发：找圆、卡尺这些节点根本不输出图，凭空给它们造一个
// image 键会让下游的 imageFrom 指到一个本不存在的键上，把"配置写错了"这件事从报错变成静默跑通。
// 为什么找"最近一张"而不是只看首前驱：连着勾掉两个预处理节点时，第二个的首前驱也是停用的，它自己转发出来的
// 图已经在表里（本函数按拓扑序执行，前面那个先跑过），所以只查一跳就够——上一跳要么是真图，要么是它转发的图。
// 找不到（前驱没出图、或本节点没有前驱）就什么都不做：下游会照常报"没有输入图：X.image"，那是实话
void forwardImageOfSkipped(FlowInstance& inst, abi::RunContext& rc, const QString& strName, const QString& strFirstPred) {
    if (!rc.pTable || strFirstPred.isEmpty()) return;
    const auto itTool = inst.tools.find(strName);
    if (itTool == inst.tools.end() || !itTool->second) return;
    bool bOutputsImage = false;
    for (const abi::FieldDesc& fd : itTool->second->outputFields()) {
        if (fd.strName == QLatin1String("image")) { bOutputsImage = true; break; }
    }
    if (!bOutputsImage) return;
    // 20260918 ZJH 「单个节点运行」下这张表是**上一轮留下来的**：本节点自己的 image 可能已经在表里（上一轮它跑过），
    // 那一张比"从前驱转发一张"更贴近事实（下游要的就是上一次这个节点的输出），所以已有就不覆盖
    const QString strMyKey = abi::ResultTable::keyOf(strName, QStringLiteral("image"));
    if (rc.pTable->hasImage(strMyKey)) return;
    const QString strSrcKey = abi::ResultTable::keyOf(strFirstPred, QStringLiteral("image"));
    if (!rc.pTable->hasImage(strSrcKey)) return;
    rc.pTable->setImage(strName, QStringLiteral("image"), rc.pTable->image(strSrcKey));
}

}   // namespace

bool FlowEngine::instantiate(const Flow& flow, const ToolRegistry& registry, FlowInstance& out, QString* pErr) {
    if (!Flow::validate(flow, &registry, pErr)) return false;
    FlowInstance inst;
    inst.flow = flow;
    inst.order = Flow::topoOrder(flow, pErr);
    if (inst.order.size() != flow.nodes.size()) return false;
    for (const QString& strName : inst.order) {
        FlowNode* pNode = inst.flow.node(strName);
        std::unique_ptr<abi::ITool> pTool = registry.create(pNode->strType);
        if (!pTool) { if (pErr) *pErr = QStringLiteral("节点 %1：无法创建类型 %2").arg(strName, pNode->strType); return false; }
        // 20260903 ZJH 参数在宿主侧校验修正（§2 原则 4）；修正后的值写回快照，算子拿到的就是它
        abi::ParamSet params = pNode->params;
        QString strParamErr;
        if (!abi::ParamSet::validate(pTool->paramSpecs(), params, &strParamErr)) {
            if (pErr) *pErr = QStringLiteral("节点 %1 参数无效：%2").arg(strName, strParamErr);
            return false;
        }
        if (!pTool->applyParams(params, &strParamErr)) {
            if (pErr) *pErr = QStringLiteral("节点 %1 applyParams 失败：%2").arg(strName, strParamErr);
            return false;
        }
        pNode->params = params;
        inst.preds[strName] = flow.predecessors(strName);
        inst.tools[strName] = std::move(pTool);
    }
    out = std::move(inst);
    return true;
}

RunReport FlowEngine::run(FlowInstance& inst, abi::RunContext& rc, const QString& strStopAfter, const QString& strOnly,
                          const std::function<void(const QString&)>& fnNodeStart) {
    RunReport rep;
    const qint64 nStart = foundation::nowUs();
    bool bAllOk = true;
    // 20260909 ZJH T2 P1 Task 2：节点看到的基准 = 首前驱链上最近一个发过 base 的节点的 base，不再只查直接
    // 前驱这一跳（现场典型链「形状匹配→卡尺→浓淡」，卡尺不发 base，浓淡以前查一跳只能拿到单位矩阵）。
    // mapEffBase 是引擎内部按拓扑序累积的「有效基准」缓存，只用来传递，不写回结果表——谁的 base 谁自己发，
    // 透传节点的 <name>.base 键依旧不存在（下面 TestFlowEngine 的 hasFrameMat 断言钉住这一点）
    QHash<QString, HalconCpp::HHomMat2D> mapEffBase;
    for (int i = 0; i < inst.order.size(); ++i) {
        const QString& strName = inst.order[i];
        NodeReport nr;
        nr.strName = strName;
        // 20260909 ZJH T2 P1 Task 2：首前驱名字提到这里算一次，「停止」「截止」「正常运行」三条分支共用。
        // 这里在 try 外面没有 catch 兜底，改用 find 不用 at()——找不到就当没有前驱（静默），不在没人接得住
        // 异常的地方抛出（下面 try 块里 tools.at() 那条 M5 注释讲的是同一个道理，那处没动，这处是新挪出来的）
        const auto itPreds = inst.preds.find(strName);
        const QString strFirstPred = (itPreds != inst.preds.end() && !itPreds->second.isEmpty()) ? itPreds->second.first() : QString();
        // 20260910 ZJH T2 P1 Task2 修复轮1（评审 Minor2）：截止分支（节点被跳过）与正常运行后都要「没发
        // 就继承首前驱的有效基准」，原来是逐字重复的一行，抽成局部 lambda 避免重复；按引用捕获——
        // strName/strFirstPred 每次循环都是新的一份，mapEffBase 要跨迭代累积，都不能按值捕获
        const auto inheritFromFirstPred = [&mapEffBase, &strFirstPred, &strName] {
            if (!strFirstPred.isEmpty() && mapEffBase.contains(strFirstPred)) mapEffBase.insert(strName, mapEffBase.value(strFirstPred));
        };
        // 20260918 ZJH 用户 09-18 节点勾选：停用的节点整个跳过。排在停止/截止两道闸**之前**——
        // 用户勾掉它就是"这一格不参与"，连"要不要因为超预算而记一条 Timeout"都不该轮到它。
        // 三件事必须做全：① 记一条 Skipped（下游判定要看得见"这个节点这一轮没有结论"，静默消失会让
        // 判定算子的 lstMissing 报一句没头没脑的缺字段）；② bAllOk **不置假**（这是用户的处置，不是故障）；
        // ③ 出图节点要把输入图原样转发成自己的输出图——现场把「预处理」勾掉时，下游的 imageFrom 仍写着
        // 「预处理.image」，不转发的话下游全部报"没有输入图"，等于勾掉一个节点就废掉半条流程
        // 20260918 ZJH 用户 09-18「单个节点运行」：strOnly 命中时，**别的节点**全部按跳过处理。与"停用"走同一条
        // 出口（同样记 Skipped、同样转发图、同样继承基准），差别只在错误文案——用户要能一眼看出"这一轮我只跑了
        // 那一个"，而不是以为这些节点被自己勾掉了。图转发在这里同样重要：只跑「找圆」时，它的 imageFrom 指着
        // 「预处理.image」，而预处理这一轮没跑——上一轮的表里有那张图，转发那一步会原样留着它（hasImage 为真时
        // 不覆盖），所以找圆读到的是上一次预处理的输出，正是"上游用缓存"该有的样子
        const bool bOnlyOther = !strOnly.isEmpty() && strName != strOnly && inst.tools.count(strOnly) > 0;
        const vision::FlowNode* pDefNode = inst.flow.node(strName);
        if (bOnlyOther || (pDefNode && !pDefNode->bEnabled)) {
            nr.status = abi::ToolStatus::Skipped;
            nr.skipReason = bOnlyOther ? SkipReason::OnlyOther : SkipReason::Disabled;   // 20260927 ZJH ④：界面按它措辞，不再猜错误串
            nr.strErr = bOnlyOther ? QStringLiteral("本轮只跑「%1」，未运行").arg(strOnly)
                                   : QStringLiteral("已停用（未运行）");
            // 20260927 ZJH ④ J1（用户 09-27 裁定「手动停用的判定判 NG」）：停用的判定节点**由引擎写 ok=false** 进结果表，
            // 不只在显示包里判——发送结果的 {result}、别的判定扫 .ok 键，都在流程运行中读表（SendResultParams.cpp 的 {result}），
            // 只在显示包判会让屏幕记 NG、上位机收 OK。单跑时跳过的不算（那一轮本就只跑别的节点，表是上一轮的）
            if (!bOnlyOther && rc.pTable) {
                const auto itJudge = inst.tools.find(strName);
                if (itJudge != inst.tools.end() && itJudge->second && itJudge->second->typeName() == QLatin1String(kJudgeType)) {
                    rc.pTable->setScalar(strName, QLatin1String(abi::kFieldOk), {false});
                    nr.strErr = QStringLiteral("判定已停用——停用判定时工位每件判不合格");
                }
            }
            rep.nodes.push_back(nr);
            forwardImageOfSkipped(inst, rc, strName, strFirstPred);
            // 20260925 ZJH A3a（阿丘对照时挖出，界面线改动、引擎线文件——见 HANDOFF 跨线说明）：
            // **单节点运行时，上游的基准用它上一轮发的**。原先两种跳过一律只做 inheritFromFirstPred：
            // 「图像源 → 形状匹配 → 卡尺」单跑卡尺，形状匹配被跳过，卡尺拿到单位矩阵，ROI 回到模板原位去量——
            // 节点设置窗口「改参 0.3 s 后自动单跑」走的正是这条路，调卡尺时看到的结果是在错的位置上量出来的。
            // 「上游用缓存」本就是单节点运行的语义（上面 forwardImageOfSkipped 对图也是这么做的：表里已有就不覆盖）。
            // **只对 bOnlyOther 这么做**：停用的节点这一轮根本不参与，表里残留的 base 可能早就过时了
            //（勾掉之后件换了、位置变了），拿它当下游基准等于在一个没人检查的坐标系里量——宁可继承首前驱
            const QString strBaseKey = abi::ResultTable::keyOf(strName, QLatin1String(abi::kFieldBase));
            if (bOnlyOther && rc.pTable && rc.pTable->hasFrameMat(strBaseKey)) {
                mapEffBase.insert(strName, rc.pTable->frameMat(strBaseKey));
            } else {
                inheritFromFirstPred();   // 基准链不能断在它这里：它没发 base，把首前驱的接力传下去
            }
            if (!strStopAfter.isEmpty() && strName == strStopAfter) break;
            continue;
        }
        if (rc.pStop && rc.pStop->load()) {
            nr.status = abi::ToolStatus::Aborted;
            nr.strErr = QStringLiteral("stop requested");
            rep.nodes.push_back(nr);
            rep.bAborted = true;
            break;
        }
        if (rc.nDeadlineUs > 0 && foundation::nowUs() > rc.nDeadlineUs) {
            nr.status = abi::ToolStatus::Timeout;   // 20260903 ZJH 截止已过：不跑但记下来，后面每个节点都记，判定算子看得见缺了什么
            nr.strErr = QStringLiteral("deadline passed");
            rep.nodes.push_back(nr);
            bAllOk = false;
            // 20260909 ZJH T2 P1 Task 2：这个节点没跑、自己发不了 base，但链不能断在它这里——把首前驱的有效
            // 基准接力传下去，后面的节点（哪怕也被跳过）才能继续往下传，保持链不断
            inheritFromFirstPred();
            // 20260909 ZJH U1-d 终审修复波（I1）：strStopAfter 命中判断必须在这里也做一遍，不能只留在循环体
            // 末尾——那里靠 continue 到不了。原来的写法是预算耗尽时一路 continue 到 order 跑完，「运行到此」
            // 会把截断点之后的每个节点都多记一条 Timeout（本该只记到截断点这一个）。命中就 break：这个节点
            // 已经记过 Timeout 了，语义与「正常跑完 strStopAfter 后收尾」一致——到点即停，只是这次记录的
            // 状态是 Timeout 而不是 Ok；不命中（含 strStopAfter 为空）则照旧 continue，行为不变
            if (!strStopAfter.isEmpty() && strName == strStopAfter) break;
            continue;
        }
        abi::ToolContext ctx(rc);
        ctx.strNode = strName;
        ctx.nNodeIndex = i;
        qint64 nNodeStart = foundation::nowUs();
        try {
            // 20260909 ZJH T2 P1 Task 2：基准坐标系改查 mapEffBase（首前驱的「有效基准」——可能是它自己发的，
            // 也可能是它接力继承来的），不再只看直接前驱这一跳发没发 base；删掉了原来的 keyOf + hasFrameMat
            // 两行「只看一跳」的取法
            ctx.hoBase.HomMat2dIdentity();
            if (!strFirstPred.isEmpty() && mapEffBase.contains(strFirstPred)) ctx.hoBase = mapEffBase.value(strFirstPred);
            // 20260903 ZJH 终审 M5：tools 查表用 at() 而不是 operator[]。非 const 的 operator[] 在键不存在时会
            // **默认插入**：插进一个空 unique_ptr，紧接着 pTool->run(ctx) 就是空指针解引用——发生在工位线程，
            // WorkerHost 的 try 只接异常接不住访问违例，结果是带 dump 的进程崩溃，栈顶在引擎里，看不出根因是
            // 「有人改了 inst.flow 却没重新 instantiate」。at() 抛 std::out_of_range，被下面自己的 catch 转成 Failed
            // 并把节点名与异常文本记进报告，定位立刻清楚（20260909 ZJH：preds 那一处查表挪到 try 外面给三条
            // 分支共用、改用 find 了，这里 tools 的 at() 不变，道理仍然成立）
            abi::ITool* pTool = inst.tools.at(strName).get();
            // 20260927 ZJH ③：真跑这个节点之前告诉调用方（本地试跑据此给通信调用标节点名）。放在 try 里：回调抛了也只算这个节点失败
            if (fnNodeStart) fnNodeStart(strName);
            nNodeStart = foundation::nowUs();   // 20260903 ZJH 查表与取基准坐标系不算进节点耗时：nUs 的口径仍是「算子自己跑了多久」
            nr.status = pTool->run(ctx);
        } catch (const std::exception& e) {   // 20260903 ZJH 算子契约是绝不抛；真抛了也不许穿透工位线程（§2 原则 7）
            nr.status = abi::ToolStatus::Failed;
            ctx.strError = QStringLiteral("exception: %1").arg(QString::fromUtf8(e.what()));
        } catch (...) {
            nr.status = abi::ToolStatus::Failed;
            ctx.strError = QStringLiteral("non-std exception");
        }
        nr.nUs = foundation::nowUs() - nNodeStart;
        nr.strErr = ctx.strError;
        rep.nodes.push_back(nr);
        // 20260909 ZJH T2 P1 Task 2：跑完（无论状态，Failed/Aborted 也一样——S0-b3 约定 base 与 ok 无关）都要
        // 刷新「有效基准」：自己发了 base（结果表里有 <name>.base）就用自己的覆盖继承值；没发就把首前驱的
        // 有效基准接力传下去，下一个节点查 mapEffBase 时才不断链
        const QString strKey = abi::ResultTable::keyOf(strName, QLatin1String(abi::kFieldBase));
        if (rc.pTable && rc.pTable->hasFrameMat(strKey)) mapEffBase.insert(strName, rc.pTable->frameMat(strKey));   // 自己发的优先
        else inheritFromFirstPred();   // 否则继承
        if (nr.status == abi::ToolStatus::Aborted) { rep.bAborted = true; break; }
        if (nr.status != abi::ToolStatus::Ok) {
            bAllOk = false;
            // 20260903 ZJH 节流（S0-b3 遗留 6）：判定类非 Ok 是正常业务结果，NG 批次不能每帧刷一条 Warn 把真告警淹掉。
            // 同节点同状态 5 s 内只记一条，状态变化立即记，期间略过的条数带在文案里
            int nSuppressed = 0;
            if (inst.throttle.shouldLog(strName, static_cast<int>(nr.status), foundation::nowUs(), &nSuppressed)) {
                QZ_LOGW("FlowEngine", QStringLiteral("%1/%2 node %3 %4: %5（期间略过 %6 条）").arg(rc.strStation).arg(rc.nRunSeq).arg(strName, QLatin1String(abi::toolStatusName(nr.status)), nr.strErr).arg(nSuppressed));
            }
        } else {
            int nSuppressed = 0;
            if (inst.throttle.noteOk(strName, &nSuppressed)) QZ_LOGI("FlowEngine", QStringLiteral("%1/%2 node %3 恢复 Ok（期间略过 %4 条）").arg(rc.strStation).arg(rc.nRunSeq).arg(strName).arg(nSuppressed));
        }
        // 20260908 ZJH U1-d「运行到此」：跑完 strStopAfter 这个节点就正常收尾——不是中止（bAborted 不置位），
        // 只是后面的节点不跑也不进报告；名字不在 order 里时本条件永远不成立，等价于跑完整条
        // 20260918 ZJH 「单个节点运行」：跑完那一个也在这里收尾。为什么不像"跳过"那样继续把后面的记成 Skipped——
        // 后面的节点本轮既没跑、也不该显示成"被这次单跑跳过"（用户看的是它们**上一轮**的结论，画布上那份配色
        // 正是靠"不在本次报告里"才留得住，见 FlowCanvas::applyBriefs 对缺席节点的处理）
        if (!strOnly.isEmpty() && strName == strOnly) break;
        if (!strStopAfter.isEmpty() && strName == strStopAfter) break;
    }
    rep.nTotalUs = foundation::nowUs() - nStart;
    rep.bOk = bAllOk && !rep.bAborted;
    return rep;
}

bool FlowEngine::applyParams(FlowInstance& inst, const QString& strNode, const abi::ParamSet& params, QString* pErr, QStringList* pCorrections) {
    const auto it = inst.tools.find(strNode);
    if (it == inst.tools.end()) { if (pErr) *pErr = QStringLiteral("节点不存在：%1").arg(strNode); return false; }
    abi::ParamSet checked = params;
    if (!abi::ParamSet::validate(it->second->paramSpecs(), checked, pErr, pCorrections)) return false;
    if (!it->second->applyParams(checked, pErr)) return false;
    if (FlowNode* pNode = inst.flow.node(strNode)) pNode->params = checked;   // 快照跟着走，save 出去的是生效值
    return true;
}

}
