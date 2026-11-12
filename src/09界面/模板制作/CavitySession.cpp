// 20261111 ZJH S2：模板页的穴位会话（见 CavitySession.h 头注）。语义逐项照 NodeSetupWindow 的穴位那一块搬：
// runCavityJob → runJob、finishCavityJob → finishTeachLike、applyCavities → writeCavities、refreshCavityPage → view / capable。
// 20261111 ZJH S2 评审修：核对与大图上的圈不再由本类另跑——写回后控制器按真实参数重评眼前这张图，圈与结论都由评估出。
#include "CavitySession.h"
#include "TemplatePageController.h"

#include "FieldPicker.h"        // outsideViewFields：本节点在不在别的源的逐个检测区里
#include "InstanceRegions.h"    // cavityModelFingerprint / cavityFingerprintMatches：写回存指纹、过期判定（与体检同一个函数）
#include "LocalRunHint.h"       // firstAbnormalText：本节点没出位置时点名异常节点（与窗口同一句）
#include "Logger.h"             // 打包帧失败的日志
#include "ModelSetup.h"         // hasSpec：规格里有没有 cavities 键
#include "Solution.h"           // 读方案
#include "TemplateArtifacts.h"  // loadNodeRefImage：参考图
#include "TrialComm.h"          // makeTrialPlan：试跑的通信安排

#include <QPair>
#include <algorithm>
#include <limits>
#include <utility>

namespace quartz::ui {

namespace {
// 20261111 ZJH 把一张图包成本地执行器的帧（深拷贝：相机帧的像素在池块上，不能跨一轮持有）；没图 / 包失败给空指针
abi::FramePtr frameOf(const HalconCpp::HImage& hoImage) {
    try {  // 20261111 ZJH 判空与深拷贝都可能抛 HALCON 异常，下面接住
        if (!hoImage.IsInitialized()) return abi::FramePtr();   // 20261111 ZJH 没有图就给空帧
        auto pFrame = std::make_shared<abi::Frame>();           // 20261111 ZJH 新建一帧
        pFrame->hoImage = hoImage.CopyImage();                  // 20261111 ZJH 帧里放深拷贝的图
        return pFrame;                                          // 20261111 ZJH 交回包好的帧
    } catch (HalconCpp::HException& e) {   // 20261111 ZJH 包帧失败
        // 20261111 ZJH 记日志
        QZ_LOGW("CavitySession", QStringLiteral("图打包成帧失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text())));
        return abi::FramePtr();            // 20261111 ZJH 交回空帧
    }
}

// 20261111 ZJH 方案里某工位某节点（没有 = 空指针）
const vision::FlowNode* nodeOf(const vision::Solution& sol, const TemplateEntry& e) {
    const vision::StationDef* pDef = sol.station(e.strStation);   // 20261111 ZJH 工位
    return pDef ? pDef->flow.node(e.strNode) : nullptr;           // 20261111 ZJH 节点，工位不在时为空
}
}   // namespace

// 20261111 ZJH 构造：只记持有者；执行器第一次派工才建（起一条线程，不用就不起）
CavitySession::CavitySession(TemplatePageController* pCtl) : QObject(nullptr), m_pCtl(pCtl) {}

// 20261111 ZJH 析构：执行器（unique_ptr）随之收尾——它的析构等工作线程退出
CavitySession::~CavitySession() = default;

// 20261111 ZJH 「工位/节点」：穴位是节点级的（多模板的各份共用一个节点）
QString CavitySession::nodeKeyOf(const TemplateEntry& e) const { return e.strStation + QLatin1Char('/') + e.strNode; }

// ---------------------------------------------------------------- 页面读

// 20261111 ZJH 只三个匹配有：按规格里有没有 cavities 键判（与原窗口同一个判据，新加的匹配自动就认）
bool CavitySession::capable() const {
    const TemplateEntry* pE = m_pCtl ? m_pCtl->current() : nullptr;   // 20261111 ZJH 选中的条目
    if (!pE) return false;   // 20261111 ZJH 没选中：没有穴位区
    const vision::FlowNode* pNode = nodeOf(m_pCtl->solution(), *pE);   // 20261111 ZJH 节点
    return pNode && hasSpec(m_pCtl->registry().paramSpecs(pNode->strType), QStringLiteral("cavities"));   // 20261111 ZJH 节点在、且规格里有 cavities 键
}

// 20261111 ZJH 选中条目的节点示教过穴位（cavities 非空）
bool CavitySession::hasCavities() const {
    const TemplateEntry* pE = m_pCtl ? m_pCtl->current() : nullptr;   // 20261111 ZJH 选中的条目
    const vision::FlowNode* pNode = pE ? nodeOf(m_pCtl->solution(), *pE) : nullptr;   // 20261111 ZJH 节点
    return pNode && !parseCavityJson(pNode->params.value(QStringLiteral("cavities")).toString()).isEmpty();
}

// 20261111 ZJH 部件要显示的内容：方案里的穴位、容差、指纹对不对得上、有没有参考图、核对结论
CavityView CavitySession::view() const {
    CavityView v;   // 20261111 ZJH 要交回的内容
    const TemplateEntry* pE = m_pCtl ? m_pCtl->current() : nullptr;   // 20261111 ZJH 选中的条目
    if (!pE) return v;   // 20261111 ZJH 没选中：空视图
    const vision::FlowNode* pNode = nodeOf(m_pCtl->solution(), *pE);   // 20261111 ZJH 节点
    if (!pNode) return v;   // 20261111 ZJH 节点不在：空视图
    v.vecCavities = parseCavityJson(pNode->params.value(QStringLiteral("cavities")).toString());   // 20261111 ZJH 已示教的穴位
    v.dTol = pNode->params.value(QStringLiteral("cavityTol")).toDouble();   // 20261111 ZJH 穴位容差（0 = 自动）
    // 20261111 ZJH 模型改过：与体检同一判据（示教了、存了指纹、指纹与现在的对不上）
    const QString strFp = pNode->params.value(QStringLiteral("cavityFp")).toString();
    v.bStale = !v.vecCavities.isEmpty() && !strFp.isEmpty()
               && !vision::cavityFingerprintMatches(strFp, pNode->strType, pNode->params, &m_pCtl->registry());
    v.bHasRefImage = !pNode->params.value(QStringLiteral("refImage")).toString().isEmpty();   // 20261111 ZJH 有参考图才能在参考图上示教
    v.strVerify = verifyText();   // 20261111 ZJH 核对结论：评估结果带出的（没结果说为什么）
    return v;                     // 20261111 ZJH 交回
}

// 20261111 ZJH 核对结论：由眼前这份评估结果带出，文案仍出自 cavityVerifyText；没有结果时说为什么，不拿旧结论冒充
QString CavitySession::verifyText() const {
    const TemplateEntry* pE = m_pCtl ? m_pCtl->current() : nullptr;   // 20261111 ZJH 选中的条目
    if (!pE || !hasCavities() || m_bSuspended) return QString();      // 20261111 ZJH 没有穴位：部件自己写「还没示教穴位」
    if (!m_pCtl->evaluatorReady()) return tr("没接上评估：核对不了");   // 20261111 ZJH 没有评估器
    if (!m_pCtl->image().IsInitialized()) return tr("眼前没有图：核对不了——先选一张图");   // 20261111 ZJH 没图
    const EvalOutcome& o = m_pCtl->lastEval();   // 20261111 ZJH 眼前这张图上的最近一次评估
    // 20261111 ZJH 这份结果按现在的穴位评的才算数（写完参数、撤销之后评估还在路上时，旧结果不能冒充新结论）
    const bool bFresh = m_pCtl->lastEvalCavitySig() == m_pCtl->cavitySigOf(*pE) && (o.bRan || !o.strError.isEmpty());
    if (!bFresh) return m_pCtl->evalInFlight() ? tr("核对中…") : tr("还没按现在的穴位核对：点「核对」");
    if (!o.bRan) return tr("核对没跑成：%1").arg(o.strError);   // 20261111 ZJH 评估没跑成
    // 20261111 ZJH cavityVerifyOf 读「节点.字段」键：把评估带出的两项补上节点前缀
    QHash<QString, QVariantList> mapScalars;
    for (auto it = o.mapCavity.cbegin(); it != o.mapCavity.cend(); ++it) mapScalars.insert(pE->strNode + QLatin1Char('.') + it.key(), it.value());
    QString strText = cavityVerifyOf(mapScalars, pE->strNode);   // 20261111 ZJH 本节点这一轮是穴位模式就给核对的话
    if (strText.isEmpty()) strText = tr("这一轮节点没按穴位算——点「核对」再试一次");   // 20261111 ZJH 不是穴位模式（节点停用 / 没跑到）
    // 20261111 ZJH 眼前不是调机图（训练图 / NG 图 / 本地文件）：结论是在那张图上的，写明
    if (m_pCtl->imageSource() != TplImageSource::Current) strText = tr("在「%1」上：%2").arg(m_pCtl->imageLabel(), strText);
    return strText;   // 20261111 ZJH 交回
}

// 20261111 ZJH 生产精简态：进去时在途结果作废（代号加一）、之后不起试跑也不写
void CavitySession::setSuspended(bool bOn) {
    if (bOn == m_bSuspended) return;   // 20261111 ZJH 没变
    m_bSuspended = bOn;                // 20261111 ZJH 记下
    if (bOn) ++m_nGeneration;          // 20261111 ZJH 在途的一轮回来对不上，整条丢弃
    emit changed();                    // 20261111 ZJH 部件重读
}

// ---------------------------------------------------------------- 页面写（动作入口）

// 20261111 ZJH 示教：参考图上 / 眼前的调机图上
void CavitySession::teach(bool bOnReference) { runJob(bOnReference ? Job::TeachRef : Job::TeachWork); }
// 20261111 ZJH 补上这次找到的新件
void CavitySession::merge() { runJob(Job::Merge); }
// 20261111 ZJH 按新模型重新归位
void CavitySession::relocate() { runJob(Job::Relocate); }

// 20261111 ZJH 核对：在眼前这张图上按真实参数重评一次（图上的圈与结论都由这一次评估出）；发不出去就说为什么
void CavitySession::verify() {
    if (m_bSuspended || !capable()) return;   // 20261111 ZJH 生产态 / 不是匹配：不起
    m_pCtl->reevaluate();   // 20261111 ZJH 重评当前图（作业忙就欠着，回来照出）
    if (!m_pCtl->evalInFlight()) say(tr("核对没发出去：模板还没训练、或眼前没有图"), true);   // 20261111 ZJH 没发出去（没训练 / 没图 / 没接评估）
    else emit changed();   // 20261111 ZJH 结论行换成「核对中…」
}

// 20261111 ZJH 列表在页里改好了：写回。被拒（生产态、写类作业在跑、没权限、写失败）都说一句并让部件把格子退回方案里的值
void CavitySession::edit(const QVector<CavityPt>& vec, const QString& strWhat) {
    if (m_bSuspended) { emit editRejected(); return; }   // 20261111 ZJH 生产态不改
    if (busy()) {   // 20261111 ZJH 写类作业在跑：跑的那一轮回来要按派工时的列表写，这时不能改
        say(tr("试跑进行中，等它跑完再点"), true);   // 20261111 ZJH 说正在忙
        emit editRejected();   // 20261111 ZJH 格子退回
        return;                // 20261111 ZJH 不写
    }
    if (!writeCavities(vec, strWhat)) emit editRejected();   // 20261111 ZJH 没写成：格子退回
}

// 20261111 ZJH 容差改了：写 cavityTol（连点箭头 1 s 内合成一步，照 setLive）；写不成都说一句、框退回
void CavitySession::setTolerance(double dTol) {
    const TemplateEntry* pE = m_pCtl ? m_pCtl->current() : nullptr;   // 20261111 ZJH 选中的条目
    if (!pE || m_bSuspended) { emit editRejected(); return; }          // 20261111 ZJH 没选中 / 生产态：框退回
    if (busy()) {   // 20261111 ZJH 写类作业在跑
        say(tr("试跑进行中，等它跑完再点"), true);   // 20261111 ZJH 说正在忙
        emit editRejected();   // 20261111 ZJH 框退回
        return;                // 20261111 ZJH 不写
    }
    const TemplateEntry e = *pE;   // 20261111 ZJH 框前拷一份（权限框里可能重列清单）
    if (!m_pCtl->permitEntry(e)) {   // 20261111 ZJH 没权限（或框关了这条已不在）
        say(tr("没有改参数的权限：容差没有改"), true);   // 20261111 ZJH 说一句
        emit editRejected();   // 20261111 ZJH 框退回
        return;                // 20261111 ZJH 不写
    }
    const TemplateEntry* pNow = m_pCtl->current();   // 20261111 ZJH 权限框期间可能换了条目
    if (!pNow || pNow->key() != e.key() || !nodeOf(m_pCtl->solution(), e)) {   // 20261111 ZJH 条目换了 / 节点没了
        say(tr("节点「%1」已不在方案里，重新选一条").arg(e.strNode), true);   // 20261111 ZJH 说节点没了
        emit editRejected();
        return;
    }
    QString strErr;   // 20261111 ZJH 写不进的原因
    // 20261111 ZJH 同条目同键 1 s 内连点合成一步（合并键同 setLive 的 tpl/<条目键>/<参数键>）
    const bool bOk = m_pCtl->writeNodeParams(e, {{QStringLiteral("cavityTol"), dTol}}, tr("改「%1」的穴位容差").arg(m_pCtl->entryTitleOf(e)),
                                             QStringLiteral("tpl/") + e.key() + QStringLiteral("/cavityTol"), &strErr);
    if (!bOk) {   // 20261111 ZJH 没写成
        say(tr("容差没写进去：%1").arg(strErr), true);   // 20261111 ZJH 说原因
        emit editRejected();   // 20261111 ZJH 框退回
        return;                // 20261111 ZJH 不往下
    }
    m_strMessage.clear();      // 20261111 ZJH 清掉旧的结果行（同窗口）
    m_bMessageError = false;   // 20261111 ZJH 不是错误
    emit changed();            // 20261111 ZJH 部件重读（评估已由 writeNodeParams 重排，结论行会说「核对中…」）
}

// ---------------------------------------------------------------- 控制器通知

// 20261111 ZJH 控制器读完选中条目：换了节点就清旧的结果行（上一个节点的话不带过来）；同节点的不同模板不清
void CavitySession::onSelectionLoaded() {
    const TemplateEntry* pE = m_pCtl ? m_pCtl->current() : nullptr;   // 20261111 ZJH 选中的条目
    const QString strKey = pE ? nodeKeyOf(*pE) : QString();           // 20261111 ZJH 它的节点键
    if (strKey == m_strKey) return;   // 20261111 ZJH 还是这个节点（重读线上状态 / 同节点换了模板）：不动
    m_strKey = strKey;            // 20261111 ZJH 记下新的
    m_strMessage.clear();         // 20261111 ZJH 上一个节点的结果行不带过来
    m_bMessageError = false;      // 20261111 ZJH 不是错误
    emit changed();               // 20261111 ZJH 部件重读
}

// 20261111 ZJH 换方案：在途结果按旧方案算的，代号加一让它回来被丢；提示全清
void CavitySession::onSolutionReset() {
    ++m_nGeneration;              // 20261111 ZJH 在途的一轮回来对不上，整条丢弃
    m_strKey.clear();             // 20261111 ZJH 下一次选中当成新节点
    m_strMessage.clear();         // 20261111 ZJH 清结果行
    m_bMessageError = false;      // 20261111 ZJH 不是错误
    emit changed();               // 20261111 ZJH 部件重读
}

// 20261111 ZJH 撤销 / 重做把方案换回去：在途的一轮按撤之前的参数算的，丢；旧提示清掉。评估随控制器的 afterUndoRestored 重跑，结论与圈跟上
void CavitySession::onUndoRestored() {
    ++m_nGeneration;              // 20261111 ZJH 在途的一轮回来对不上，整条丢弃
    m_strMessage.clear();         // 20261111 ZJH 「示教了 N 个」这类话对不上换回去的穴位了
    m_bMessageError = false;      // 20261111 ZJH 不是错误
    emit changed();               // 20261111 ZJH 部件重读
}

// ---------------------------------------------------------------- 派工

// 20261111 ZJH 本地执行器：第一次用才建，回来的结果接到 onRunFinished
LocalFlowRunner* CavitySession::runner() {
    if (!m_pRunner) {   // 20261111 ZJH 还没建
        m_pRunner = std::make_unique<LocalFlowRunner>(m_pCtl->registry());   // 20261111 ZJH 建（起工作线程）
        connect(m_pRunner.get(), &LocalFlowRunner::finished, this, &CavitySession::onRunFinished);   // 20261111 ZJH 回来在界面线程
    }
    return m_pRunner.get();   // 20261111 ZJH 交回
}

// 20261111 ZJH 派一轮写类作业：参考图走临时流程，其余走真流程（跑到本节点为止），帧取眼前这张图。每条失败路径都说一句
void CavitySession::runJob(Job eJob) {
    const TemplateEntry* pE = m_pCtl ? m_pCtl->current() : nullptr;   // 20261111 ZJH 选中的条目
    if (eJob == Job::None || m_bSuspended || !pE || !capable()) return;   // 20261111 ZJH 没有事、生产态、没选中、不是匹配：不派（生产态不出声）
    if (busy() || (m_pRunner && m_pRunner->busy())) {   // 20261111 ZJH 忙态闸门：按钮此刻已置灰，这里是正式闸门（同窗口 runLocal）
        say(tr("试跑进行中，等它跑完再点"), true);   // 20261111 ZJH 说正在忙
        return;   // 20261111 ZJH 不派
    }
    // 20261111 ZJH 模板在训练 / 回测 / 撤回：它会写同一个节点的参数，示教 / 补 / 归位等它做完
    if (m_pCtl->busy()) {
        say(tr("模板在训练 / 回测 / 撤回：等它做完再示教"), true);   // 20261111 ZJH 说为什么
        return;   // 20261111 ZJH 不派
    }
    const TemplateEntry e = *pE;   // 20261111 ZJH 拷一份（权限框里会重列清单，引用会失效）
    // 20261111 ZJH 派工前先过一次权限（评审重要 8：别等试跑几十秒回来写回时才问、问不过白跑）；回来写回时那一次保留
    if (!m_pCtl->permitEntry(e)) {
        say(tr("没有改参数的权限：穴位没有动"), true);   // 20261111 ZJH 说一句，结果行不停在「正在找…」
        return;   // 20261111 ZJH 不派
    }
    // 20261111 ZJH 权限框是嵌套事件循环：期间条目可能换了、方案可能变了——框后重新取节点，不拿框前的指针
    const TemplateEntry* pNow = m_pCtl->current();   // 20261111 ZJH 此刻选中的条目
    if (!pNow || pNow->key() != e.key()) {   // 20261111 ZJH 条目换了
        say(tr("选中的条目换了：这次没做"), true);   // 20261111 ZJH 说一句
        return;   // 20261111 ZJH 不派
    }
    const vision::StationDef* pDef = m_pCtl->solution().station(e.strStation);   // 20261111 ZJH 找工位
    const vision::FlowNode* pNode = pDef ? pDef->flow.node(e.strNode) : nullptr;   // 20261111 ZJH 找节点，工位不在时为空
    if (!pNode) {   // 20261111 ZJH 节点已不在
        say(tr("节点「%1」已不在方案里，重新选一条").arg(e.strNode), true);   // 20261111 ZJH 说节点没了
        return;     // 20261111 ZJH 不派
    }
    // 20261111 ZJH Ruling ⑤b-aj：本节点在别的源的逐个检测区里（每个件各跑一遍）时不示教——逐个跑的个不记输入基准，
    // 找到的位置换不回参考系；区里的穴位语义（件上再分穴）本期也没定义
    QString strRegion;   // 20261111 ZJH 所在区的源名（空 = 不在区里）
    outsideViewFields(pDef->flow, m_pCtl->registry(), e.strNode, &strRegion);   // 20261111 ZJH 与输出页同一个判据
    if (!strRegion.isEmpty()) {   // 20261111 ZJH 在逐个检测区里
        say(tr("本节点在「%1」的逐个检测区里（每个件各跑一遍）：穴位只在区外的匹配上示教").arg(strRegion), true);   // 20261111 ZJH 说明为什么不示教
        return;   // 20261111 ZJH 不派
    }
    const QVector<abi::ParamSpec>& vecSpecs = m_pCtl->registry().paramSpecs(pNode->strType);   // 20261111 ZJH 这个算子的参数规格
    LocalRunRequest req;   // 20261111 ZJH 本地运行请求
    req.strStation     = e.strStation;           // 20261111 ZJH 跑哪个工位
    applyStationCalibration(&req, *pDef);   // 20261112 ZJH 合并标定 P4：与试跑同口径，本工位各相机的标定（20261111 ZJH 原为只给主标定）
    req.comm = makeTrialPlan(TrialOrigin::Auto, m_pCtl->hooks().fnTrialDryRun, nullptr, nullptr, false, false, QString());   // 20261111 ZJH 通信一律只拦截
    req.nBudgetMs = 0;   // 20261111 ZJH 不设截止：整盘找全部比产线一件慢得多，工位预算会把示教截断
    if (eJob == Job::TeachRef) {   // 20261111 ZJH 在参考图上示教
        HalconCpp::HImage hoRef;   // 20261111 ZJH 参考图
        QString strErr;            // 20261111 ZJH 读参考图失败的原因
        if (!loadNodeRefImage(m_pCtl->solution(), e.strStation, e.strNode, &hoRef, &strErr)) {   // 20261111 ZJH 读参考图作为这一轮的帧
            say(tr("读不出参考图（%1）——改用当前工作图示教").arg(strErr), true);   // 20261111 ZJH 说读不出
            return;   // 20261111 ZJH 不派
        }
        // 20261111 ZJH 临时流程：相机来源（帧 = 参考图）→ 本节点副本。没有上游，找到的位置就是参考图坐标（= 参考系）
        req.flow = cavityTeachFlow(pDef->flow, e.strNode, vecSpecs);
        req.pFrame = frameOf(hoRef);   // 20261111 ZJH 把参考图打成帧
        if (!req.pFrame) {   // 20261111 ZJH 参考图打不成帧
            say(tr("参考图打不成帧——改用当前工作图示教"), true);   // 20261111 ZJH 说打不成帧
            return;   // 20261111 ZJH 不派
        }
    } else {   // 20261111 ZJH 在眼前的调机图上示教 / 补新穴 / 重新归位
        // 20261111 ZJH 帧 = 模板页眼前这张图（评审重要 2：别再另问钩子——那可能是另一张）；眼前不是调机图（训练图 / NG 图 / 本地文件）时拒绝
        if (m_pCtl->imageSource() != TplImageSource::Current) {
            say(tr("示教 / 补新穴 / 归位在眼前的调机图上做：先把「图像来源」切到「当前帧」"), true);   // 20261111 ZJH 说怎么办
            return;   // 20261111 ZJH 不派
        }
        req.pFrame = frameOf(m_pCtl->image());   // 20261111 ZJH 眼前这张图（深拷贝）
        if (!req.pFrame) {   // 20261111 ZJH 没有图
            // 20261112 ZJH 走查修复二项 4a：相机来源、没有调机图、产线也没在跑时「试跑一帧」是不跑的（报「需要一帧」）——原来叫人去点它是死路。改说走得通的两条：「从文件打开…」，或产线出图后点调机图条上的「用最新一帧」
            say(tr("眼前没有图：先「从文件打开…」选一张，或让产线（相机）出图后点调机图条上的「用最新一帧」"), true);   // 20261111 ZJH 说怎么办
            return;   // 20261111 ZJH 不派
        }
        // 20261111 ZJH 真流程跑到本节点：上游定位照跑，本节点看到的输入基准就是这一刻的，回来按它反投影
        req.flow = pDef->flow;   // 20261111 ZJH 方案里这个工位的流程（含现行参数）
        if (vision::FlowNode* pMine = req.flow.node(e.strNode)) {   // 20261111 ZJH 请求里本节点的拷贝
            prepareTeachParams(&pMine->params, vecSpecs);   // 20261111 ZJH 清穴位、查找个数放开（只改请求里这份拷贝，不动方案）
            pMine->bEnabled = true;                         // 20261111 ZJH 停用的节点也要能示教（引擎跳过停用的）
        }
        req.strStopAfter = e.strNode;   // 20261111 ZJH 跑到本节点为止
        req.bPinFrame = true;           // 20261111 ZJH 文件 / 文件夹来源的图像源也吃这张（所见即所跑，不从盘上读别的图）
        // 20261111 ZJH 多图像源：第二个起的文件 / 文件夹来源各吃自己那一路钉的图（同编辑器试跑），不冒用第一路的调机图
        if (m_pCtl->hooks().fnPinFrames) req.mapPinFrames = m_pCtl->hooks().fnPinFrames(e.strStation, req.flow);
    }
    if (req.flow.nodes.isEmpty()) {   // 20261111 ZJH 临时流程造不出来（节点不在流程里）
        say(tr("节点「%1」不在这个工位的流程里").arg(e.strNode), true);   // 20261111 ZJH 说原因
        return;   // 20261111 ZJH 不派
    }
    m_eJob = eJob;                                     // 20261111 ZJH 回来按它处理
    m_strJobKey = nodeKeyOf(e);                        // 20261111 ZJH 派工时的节点（回来对不上就丢）
    m_nJobGeneration = m_nGeneration;                  // 20261111 ZJH 派工时的方案代号
    // 20261111 ZJH 派工时的模型指纹：回来比一下，示教期间模型被改（训练 / 拖框 / 属性面板）位置就是按旧模型找的，不写
    m_strJobFp = vision::cavityModelFingerprint(pNode->strType, pNode->params, &m_pCtl->registry());
    QString strRunning;   // 20261111 ZJH 跑着时的说明
    switch (eJob) {   // 20261111 ZJH 按事选说明
    case Job::TeachRef:  strRunning = tr("在参考图上找全部件…"); break;       // 20261111 ZJH 在参考图上示教
    case Job::TeachWork: strRunning = tr("在当前工作图上找全部件…"); break;   // 20261111 ZJH 在调机图上示教
    case Job::Merge:     strRunning = tr("在当前工作图上找新件…"); break;     // 20261111 ZJH 补新穴
    case Job::Relocate:  strRunning = tr("用新模型在当前工作图上找件…"); break;   // 20261111 ZJH 重新归位
    case Job::None:      break;           // 20261111 ZJH 不会走到
    }
    say(strRunning, false);   // 20261111 ZJH 部件上与提示行都说正在做什么（say 里会发 changed，部件置灰）
    runner()->start(req);     // 20261111 ZJH 交执行器在后台跑，结果回到 onRunFinished
}

// 20261111 ZJH 执行器回来：丢弃陈旧结果；模型被改过的不写；其余按事写回
void CavitySession::onRunFinished(const LocalRunResult& result) {
    const Job eJob = std::exchange(m_eJob, Job::None);   // 20261111 ZJH 取走在途的事（无论结果用不用都先清零，不留给下一轮）
    const TemplateEntry* pE = m_pCtl->current();         // 20261111 ZJH 此刻选中的条目
    // 20261111 ZJH 陈旧结果整条丢弃：派工到回来之间换了方案 / 撤销了 / 进了生产态 / 选了别的节点，这次结果描述的是另一个目标，用了就是假信息
    const bool bStale = m_bSuspended || m_nJobGeneration != m_nGeneration || !pE || nodeKeyOf(*pE) != m_strJobKey;
    if (bStale) {   // 20261111 ZJH 作废
        // 20261111 ZJH 还停在同一个节点上（只是撤销 / 换方案 / 生产态）时结果行不能留着「正在找…」
        if (pE && nodeKeyOf(*pE) == m_strJobKey && !m_bSuspended) { m_strMessage.clear(); m_bMessageError = false; }
    } else {
        const vision::FlowNode* pNode = nodeOf(m_pCtl->solution(), *pE);   // 20261111 ZJH 节点此刻的样子
        const QString strFpNow = pNode ? vision::cavityModelFingerprint(pNode->strType, pNode->params, &m_pCtl->registry()) : QString();
        if (!pNode) {   // 20261111 ZJH 节点没了
            say(tr("节点「%1」已不在方案里，重新选一条").arg(pE->strNode), true);   // 20261111 ZJH 说节点没了
        } else if (strFpNow != m_strJobFp) {   // 20261111 ZJH 示教期间模型改过
            say(tr("示教期间模型改过，位置是按旧模型找的——重新示教"), true);   // 20261111 ZJH 说原因，不写
        } else {
            finishTeachLike(eJob, result);   // 20261111 ZJH 示教 / 补 / 归位：取位置、写回
        }
    }
    emit changed();       // 20261111 ZJH 忙态解除、部件重读
    emit jobFinished();   // 20261111 ZJH 用例等它
}

// 20261111 ZJH 示教 / 补新穴 / 归位回来：取找到的位置、换回参考系、按事写回
void CavitySession::finishTeachLike(Job eJob, const LocalRunResult& result) {
    if (!result.bOk) {   // 20261111 ZJH 没跑成
        say(tr("没跑成：%1").arg(result.strError), true);   // 20261111 ZJH 说原因
        return;          // 20261111 ZJH 不写回
    }
    const TemplateEntry* pE = m_pCtl->current();   // 20261111 ZJH 选中的条目
    if (!pE) return;   // 20261111 ZJH 没有（不会走到）
    const QString strNode = pE->strNode;           // 20261111 ZJH 本节点名
    const QString strRowsKey = strNode + QStringLiteral(".rows");   // 20261111 ZJH 本节点找到位置的行坐标键
    if (!result.scalars.contains(strRowsKey)) {    // 20261111 ZJH 本节点这一轮没出位置
        // 20261111 ZJH 本节点这一轮没出位置（上游出错被截断 / 没跑到 / 自己报错）——不能当「一个都没找到」说；有异常节点就点名
        const QString strWhy = result.view.pDisplay ? firstAbnormalText(result.view.pDisplay->nodes) : QString();
        // 20261111 ZJH 有异常节点就点名，否则只说没出位置
        say(strWhy.isEmpty() ? tr("本节点这一轮没出位置——先「运行到此」看哪里不对")
                             : tr("本节点这一轮没出位置（%1）——先「运行到此」看哪里不对").arg(strWhy), true);
        return;   // 20261111 ZJH 不写回
    }
    // 20261111 ZJH 找到的位置换回参考系：临时流程没有上游，记下的基准就是单位阵；真流程按本节点这一刻看到的输入基准
    const QVector<CavityPt> vecFound = toReference(foundPositions(result.scalars.value(strRowsKey), result.scalars.value(strNode + QStringLiteral(".cols"))),
                                                   result.report.inputBases.value(strNode));
    const vision::FlowNode* pNode = nodeOf(m_pCtl->solution(), *pE);   // 20261111 ZJH 找节点，工位不在时为空
    if (!pNode) {   // 20261111 ZJH 节点已不在
        say(tr("节点「%1」已不在方案里，重新选一条").arg(strNode), true);   // 20261111 ZJH 说节点没了
        return;     // 20261111 ZJH 不写回
    }
    // 20261111 ZJH 方案里原有的穴位
    const QVector<CavityPt> vecOld = parseCavityJson(pNode->params.value(QStringLiteral("cavities")).toString());
    const double dTol = pNode->params.value(QStringLiteral("cavityTol")).toDouble();   // 20261111 ZJH 穴位容差
    const int nFound = static_cast<int>(vecFound.size());   // 20261111 ZJH 这一轮找到几个件
    switch (eJob) {   // 20261111 ZJH 按派出去的事处理
    case Job::TeachRef:                     // 20261111 ZJH 在参考图上示教
    case Job::TeachWork: {                  // 20261111 ZJH 在调机图上示教，两者共用一段
        const bool bRef = eJob == Job::TeachRef;   // 20261111 ZJH 是否在参考图上
        if (!cavityTeachUsable(nFound, bRef)) {   // 20261111 ZJH 0 个 / 参考图上不到 2 个（Ruling ⑤b-o）：不写，说怎么办
            say(cavityTeachText(nFound, bRef), true);   // 20261111 ZJH 说找到的个数不够及怎么办
            return;   // 20261111 ZJH 不写回
        }
        // 20261111 ZJH 按页上选的编号方式排号；行带宽 = 半间距（同一行的件行差远小于它、相邻两行的行差大于它）
        const QVector<CavityPt> vec = numberCavities(vecFound, m_eOrder, m_eCorner, halfMinSpacing(vecFound));
        QString strWhat = cavityTeachText(nFound, bRef);   // 20261111 ZJH 说明示教结果
        if (!vecOld.isEmpty()) strWhat += tr("（替换了原来的 %1 个）").arg(vecOld.size());   // 20261111 ZJH 替换了旧穴位就加一句
        writeCavities(vec, strWhat);   // 20261111 ZJH 写回穴位
        return;   // 20261111 ZJH 处理完毕
    }
    case Job::Merge: {   // 20261111 ZJH 补新穴
        const double dGap = cavityGap(vecOld, vecFound, dTol);   // 20261111 ZJH 与算子归位同口径的「在不在穴上」
        if (dGap <= 0.0) {   // 20261111 ZJH 定不出间距
            say(tr("只有一个穴、这次也只找到一个件，定不出间距——直接重新示教，或先把容差填上"), true);   // 20261111 ZJH 说定不出间距及怎么办
            return;   // 20261111 ZJH 不写回
        }
        QVector<CavityPt> vec = vecOld;   // 20261111 ZJH 从已有的穴位起步
        const int nAdded = mergeNewCavities(&vec, vecFound, dGap);   // 20261111 ZJH 补上不在已有穴上的新件，已有编号不动
        if (nAdded == 0) {   // 20261111 ZJH 一个新件都没有
            say(tr("这次找到的 %1 个件都在已有的穴上，没有新件可补").arg(nFound), false);   // 20261111 ZJH 说没有新件可补
            return;   // 20261111 ZJH 不写回
        }
        // 20261111 ZJH 写回并说补了几个、编号从几到几
        writeCavities(vec, tr("补了 %1 个新穴（%2–%3 号，已有的号不动）").arg(nAdded).arg(vecOld.size() + 1).arg(vec.size()));
        return;   // 20261111 ZJH 处理完毕
    }
    case Job::Relocate: {   // 20261111 ZJH 重新归位
        if (vecFound.isEmpty()) {   // 20261111 ZJH 一个件都没找到
            say(tr("当前工作图上没找到件——换一张整盘的图再归位"), true);   // 20261111 ZJH 说没找到件
            return;   // 20261111 ZJH 不写回
        }
        // 20261111 ZJH 容差同补新穴；只有一个穴又定不出间距时就近认（一个穴、模型改了，就是那一个件）
        const double dGap = cavityGap(vecOld, vecFound, dTol);
        int nMoved = 0;   // 20261111 ZJH 归位成功的穴数
        // 20261111 ZJH 按新位置就近归位，定不出间距时不限距离
        const QVector<CavityPt> vec = relocateCavities(vecOld, vecFound, dGap > 0.0 ? dGap : std::numeric_limits<double>::infinity(), &nMoved);
        if (nMoved == 0) {   // 20261111 ZJH 一个都没对上：模型改动太大，写了也是错的
            say(tr("找到的 %1 个件离哪个穴都超过容差——模型改动太大，重新示教吧").arg(nFound), true);   // 20261111 ZJH 说模型改动太大
            return;   // 20261111 ZJH 不写回
        }
        // 20261111 ZJH 说归位结果
        QString strWhat = tr("按新模型重新归位：%1 个穴里 %2 个找到了对应的件").arg(vecOld.size()).arg(nMoved);
        // 20261111 ZJH 有没对上的穴就提醒核对
        if (nMoved < vecOld.size()) strWhat += tr("，其余 %1 个附近没找到、位置没动——核对一下").arg(vecOld.size() - nMoved);
        writeCavities(vec, strWhat);   // 20261111 ZJH 指纹一并换成新模型的（提醒消失）；没动的那几个靠核对暴露（空穴 + 穴位外）
        return;   // 20261111 ZJH 处理完毕
    }
    case Job::None:   // 20261111 ZJH 没有事
        return;       // 20261111 ZJH 不会走到
    }
}

// ---------------------------------------------------------------- 写回

// 20261111 ZJH 写穴位、指纹与查找个数（cavityWritePlan 一次写几个键，记成一步撤销）。控制器写完会重评眼前这张图：圈与核对结论跟上。每条失败路径都说一句
bool CavitySession::writeCavities(const QVector<CavityPt>& vec, const QString& strWhat) {
    const TemplateEntry* pE = m_pCtl ? m_pCtl->current() : nullptr;   // 20261111 ZJH 选中的条目
    if (!pE || m_bSuspended) { say(tr("没有选中的条目：穴位没有动"), true); return false; }   // 20261111 ZJH 没选中 / 生产态：不写
    const TemplateEntry e = *pE;   // 20261111 ZJH 拷一份（权限框里可能重列清单，引用会失效）
    if (!m_pCtl->permitEntry(e)) {   // 20261111 ZJH 没权限（或框关了这条已不在）：不写
        say(tr("没有改参数的权限：穴位没有动"), true);   // 20261111 ZJH 说一句（评审重要 8：结果行不留旧话）
        return false;
    }
    // 20261111 ZJH 权限框是嵌套事件循环：期间条目可能换了、方案可能被换（节点被删）——框后重新取，不拿框前的指针（评审重要 4）
    const TemplateEntry* pNow = m_pCtl->current();   // 20261111 ZJH 此刻选中的条目
    const vision::FlowNode* pNode = nodeOf(m_pCtl->solution(), e);   // 20261111 ZJH 重新找节点，工位不在时为空
    if (!pNow || pNow->key() != e.key() || !pNode) {   // 20261111 ZJH 条目换了 / 节点已不在
        say(tr("节点「%1」已不在方案里，重新选一条").arg(e.strNode), true);   // 20261111 ZJH 说节点没了
        return false;
    }
    // 20261111 ZJH 指纹在写之前算：写的三个键都不进指纹（模型定义的参数才进），算前算后一样
    const QString strFp = vision::cavityModelFingerprint(pNode->strType, pNode->params, &m_pCtl->registry());
    const auto vecPlan = cavityWritePlan(vec, strFp, m_pCtl->registry().paramSpecs(pNode->strType));   // 20261111 ZJH 要写的键值（按这个顺序）
    QString strErr, strFailKey;   // 20261111 ZJH 没写进去的原因与键
    // 20261111 ZJH 控制器写：一整步撤销、发信号、重评眼前这张图
    if (!m_pCtl->writeNodeParams(e, vecPlan, tr("「%1」的穴位：%2").arg(m_pCtl->entryTitleOf(e), strWhat), QString(), &strErr, &strFailKey)) {
        say(tr("没写进去（%1）：%2").arg(strFailKey, strErr), true);   // 20261111 ZJH 页上说哪个键没写进去（已写进去的几个键照实显示）
        return false;   // 20261111 ZJH 写失败
    }
    say(strWhat, false);   // 20261111 ZJH 页上与提示行说做了什么
    return true;           // 20261111 ZJH 写成了
}

// 20261111 ZJH 说一句：部件上的结果行（出错用不合格色）+ 控制器的提示行（转给宿主底栏，同原窗口的 hint）
void CavitySession::say(const QString& strText, bool bError) {
    m_strMessage = strText;      // 20261111 ZJH 记下这一句
    m_bMessageError = bError;    // 20261111 ZJH 是不是错误
    emit m_pCtl->message(strText, bError ? 3 : 0);   // 20261111 ZJH 提示行（错误级 / 普通级）
    emit changed();              // 20261111 ZJH 部件重读
}

}   // namespace quartz::ui
