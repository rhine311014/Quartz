// 20261111 ZJH S2：模板页的穴位会话（见 CavitySession.h 头注）。语义逐项照 NodeSetupWindow 的穴位那一块搬：
// runCavityJob → runJob、finishCavityJob → finishTeachLike、applyCavities → writeCavities、refreshCavityPage → view / capable。
#include "CavitySession.h"
#include "TemplatePageController.h"

#include "FieldPicker.h"        // outsideViewFields：本节点在不在别的源的逐个检测区里
#include "InstanceRegions.h"    // cavityModelFingerprint / cavityFingerprintMatches：写回存指纹、过期判定（与体检同一个函数）
#include "LocalRunHint.h"       // firstAbnormalText：本节点没出位置时点名异常节点（与窗口同一句）
#include "Logger.h"             // 打包帧失败的日志
#include "ModelSetup.h"         // hasSpec：规格里有没有 cavities 键
#include "Solution.h"           // 读方案、写参数
#include "TemplateArtifacts.h"  // loadNodeRefImage：参考图
#include "TrialComm.h"          // makeTrialPlan：试跑的通信安排

#include <QPair>
#include <QTimer>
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
}   // namespace

// 20261111 ZJH 构造：只记持有者；执行器第一次派工才建（起一条线程，不用就不起）
CavitySession::CavitySession(TemplatePageController* pCtl) : QObject(nullptr), m_pCtl(pCtl) {}

// 20261111 ZJH 析构：执行器（unique_ptr）随之收尾——它的析构等工作线程退出
CavitySession::~CavitySession() = default;

// ---------------------------------------------------------------- 页面读

// 20261111 ZJH 只三个匹配有：按规格里有没有 cavities 键判（与原窗口同一个判据，新加的匹配自动就认）
bool CavitySession::capable() const {
    const TemplateEntry* pE = m_pCtl ? m_pCtl->current() : nullptr;   // 20261111 ZJH 选中的条目
    if (!pE) return false;   // 20261111 ZJH 没选中：没有穴位区
    const vision::StationDef* pDef = m_pCtl->m_solution.station(pE->strStation);   // 20261111 ZJH 条目所在工位
    const vision::FlowNode* pNode = pDef ? pDef->flow.node(pE->strNode) : nullptr;   // 20261111 ZJH 节点，工位不在时为空
    // 20261111 ZJH 节点在、且规格里有 cavities 键
    return pNode && hasSpec(m_pCtl->m_registry.paramSpecs(pNode->strType), QStringLiteral("cavities"));
}

// 20261111 ZJH 部件要显示的内容：方案里的穴位、容差、指纹对不对得上、有没有参考图、最近一轮核对的话
CavityView CavitySession::view() const {
    CavityView v;   // 20261111 ZJH 要交回的内容
    const TemplateEntry* pE = m_pCtl ? m_pCtl->current() : nullptr;   // 20261111 ZJH 选中的条目
    if (!pE) return v;   // 20261111 ZJH 没选中：空视图
    const vision::StationDef* pDef = m_pCtl->m_solution.station(pE->strStation);   // 20261111 ZJH 工位
    const vision::FlowNode* pNode = pDef ? pDef->flow.node(pE->strNode) : nullptr;   // 20261111 ZJH 节点
    if (!pNode) return v;   // 20261111 ZJH 节点不在：空视图
    v.vecCavities = parseCavityJson(pNode->params.value(QStringLiteral("cavities")).toString());   // 20261111 ZJH 已示教的穴位
    v.dTol = pNode->params.value(QStringLiteral("cavityTol")).toDouble();   // 20261111 ZJH 穴位容差（0 = 自动）
    // 20261111 ZJH 模型改过：与体检同一判据（示教了、存了指纹、指纹与现在的对不上）
    const QString strFp = pNode->params.value(QStringLiteral("cavityFp")).toString();
    v.bStale = !v.vecCavities.isEmpty() && !strFp.isEmpty()
               && !vision::cavityFingerprintMatches(strFp, pNode->strType, pNode->params, &m_pCtl->m_registry);
    v.bHasRefImage = !pNode->params.value(QStringLiteral("refImage")).toString().isEmpty();   // 20261111 ZJH 有参考图才能在参考图上示教
    v.strVerify = m_strVerify;   // 20261111 ZJH 最近一轮的核对结论
    return v;                    // 20261111 ZJH 交回
}

// 20261111 ZJH 有一轮在跑，或下一拍的自动核对排着（期间部件的按钮也灰着，免得点下去撞上）
bool CavitySession::busy() const {
    return m_job != Job::None || m_bVerifyQueued;
}

// 20261111 ZJH 会写方案的一轮在跑（示教 / 补 / 归位）；核对只读不算
bool CavitySession::writeJobBusy() const {
    return m_job == Job::TeachRef || m_job == Job::TeachWork || m_job == Job::Merge || m_job == Job::Relocate;
}

// 20261111 ZJH 核对叠加：只在它属于现在选中的条目时交回（换条目后旧的不画到别的图上）
QVector<abi::OverlayItem> CavitySession::overlays() const {
    const TemplateEntry* pE = m_pCtl ? m_pCtl->current() : nullptr;   // 20261111 ZJH 选中的条目
    if (!pE || pE->key() != m_strOverlayKey) return {};               // 20261111 ZJH 不是这一条的：不给
    return m_vecOverlays;   // 20261111 ZJH 交回
}

// ---------------------------------------------------------------- 页面写（动作入口）

// 20261111 ZJH 示教：参考图上 / 调机图上
void CavitySession::teach(bool bOnReference) { runJob(bOnReference ? Job::TeachRef : Job::TeachWork, false); }
// 20261111 ZJH 补上这次找到的新件
void CavitySession::merge() { runJob(Job::Merge, false); }
// 20261111 ZJH 按新模型重新归位
void CavitySession::relocate() { runJob(Job::Relocate, false); }
// 20261111 ZJH 核对（手点）
void CavitySession::verify() { runJob(Job::Verify, false); }

// 20261111 ZJH 列表在页里改好了：写回（部件忙时按钮本来就灰，这里是正式闸门）
void CavitySession::edit(const QVector<CavityPt>& vec, const QString& strWhat) {
    if (busy()) {   // 20261111 ZJH 一轮在跑：跑的那一轮回来要按派工时的列表写，这时不能改
        say(tr("试跑进行中，等它跑完再点"), true);   // 20261111 ZJH 说正在忙
        emit changed();   // 20261111 ZJH 部件把用户改的格子退回方案里的值
        return;           // 20261111 ZJH 不写
    }
    if (!writeCavities(vec, strWhat)) emit changed();   // 20261111 ZJH 没写成：部件按方案现值重摆（改错的格子退回去）
}

// 20261111 ZJH 容差改了：写 cavityTol，一步撤销；成败都按方案现值重摆（失败时容差框退回原值）
void CavitySession::setTolerance(double dTol) {
    const TemplateEntry* pE = m_pCtl ? m_pCtl->current() : nullptr;   // 20261111 ZJH 选中的条目
    if (!pE) return;   // 20261111 ZJH 没选中
    if (busy()) {      // 20261111 ZJH 一轮在跑
        say(tr("试跑进行中，等它跑完再点"), true);   // 20261111 ZJH 说正在忙
        emit changed();   // 20261111 ZJH 容差框退回原值
        return;           // 20261111 ZJH 不写
    }
    const TemplateEntry e = *pE;   // 20261111 ZJH 框前拷一份（权限框里可能重列清单）
    if (!m_pCtl->permitFor(e)) { emit changed(); return; }   // 20261111 ZJH 没权限：容差框退回原值
    const QByteArray baBefore = m_pCtl->undoBegin();   // 20261111 ZJH 撤销登记第一步：改前快照（不登记时为空）
    QString strErr;        // 20261111 ZJH 写不进的原因
    QStringList lstFixes;  // 20261111 ZJH 钳位修正说明，这里不用
    const bool bOk = m_pCtl->m_solution.setParam(e.strStation, e.strNode, QStringLiteral("cavityTol"), dTol, m_pCtl->m_registry, &strErr, &lstFixes);   // 20261111 ZJH 走正规写参入口
    m_pCtl->undoCommit(tr("改「%1」的穴位容差").arg(m_pCtl->entryTitle(e)), baBefore);   // 20261111 ZJH 撤销登记第二步（方案没变不压）
    if (!bOk) {   // 20261111 ZJH 没写成
        say(tr("容差没写进去：%1").arg(strErr), true);   // 20261111 ZJH 说原因
        emit changed();   // 20261111 ZJH 按方案现值重摆
        return;           // 20261111 ZJH 不往下
    }
    m_strMessage.clear();        // 20261111 ZJH 清掉旧的结果行（同窗口）
    m_bMessageError = false;     // 20261111 ZJH 不是错误
    m_strVerify.clear();         // 20261111 ZJH 旧核对按旧容差算的
    m_vecOverlays.clear();       // 20261111 ZJH 旧叠加的圈半径是旧容差
    emit m_pCtl->paramsWritten(e.strStation, e.strNode);   // 20261111 ZJH 别的参数视图跟上
    m_pCtl->loadSelection();     // 20261111 ZJH 重读选中条目的线上参数
    emit m_pCtl->changed();      // 20261111 ZJH 通知页面刷新
    emit changed();              // 20261111 ZJH 部件重读
    scheduleVerify();            // 20261111 ZJH 改了当场重算：按新容差核对一遍
}

// ---------------------------------------------------------------- 控制器通知

// 20261111 ZJH 控制器读完选中条目：换了条目就清旧的结果行 / 核对 / 叠加（上一个条目的话不带过来），有穴位就自动核对一遍
void CavitySession::onSelectionLoaded() {
    const TemplateEntry* pE = m_pCtl ? m_pCtl->current() : nullptr;   // 20261111 ZJH 选中的条目
    const QString strKey = pE ? pE->key() : QString();                // 20261111 ZJH 它的键
    if (strKey == m_strKey) return;   // 20261111 ZJH 还是这一条（重读线上状态而已）：不动
    m_strKey = strKey;            // 20261111 ZJH 记下新的
    m_strMessage.clear();         // 20261111 ZJH 上一个条目的结果行不带过来
    m_bMessageError = false;      // 20261111 ZJH 不是错误
    m_strVerify.clear();          // 20261111 ZJH 上一个条目的核对不带过来
    m_vecOverlays.clear();        // 20261111 ZJH 上一个条目的叠加不带过来
    m_strOverlayKey.clear();      // 20261111 ZJH 叠加不属于任何条目
    emit changed();               // 20261111 ZJH 部件重读
    scheduleVerify();             // 20261111 ZJH 有穴位：在调机图上核对一遍（图上画出穴位圈）
}

// 20261111 ZJH 换方案：在途结果按旧方案算的，代号加一让它回来被丢；核对 / 提示 / 叠加全清
void CavitySession::onSolutionReset() {
    ++m_nGeneration;              // 20261111 ZJH 在途的一轮回来对不上，整条丢弃
    m_bVerifyQueued = false;      // 20261111 ZJH 排着的自动核对不跑了
    m_strKey.clear();             // 20261111 ZJH 下一次选中当成新条目
    m_strMessage.clear();         // 20261111 ZJH 清结果行
    m_bMessageError = false;      // 20261111 ZJH 不是错误
    m_strVerify.clear();          // 20261111 ZJH 清核对
    m_vecOverlays.clear();        // 20261111 ZJH 清叠加
    m_strOverlayKey.clear();      // 20261111 ZJH 叠加不属于任何条目
    emit changed();               // 20261111 ZJH 部件重读
}

// 20261111 ZJH 撤销 / 重做把方案换回去：在途的一轮按撤之前的参数算的，丢；旧核对作废；按换回去的穴位重新核对
void CavitySession::onUndoRestored() {
    ++m_nGeneration;              // 20261111 ZJH 在途的一轮回来对不上，整条丢弃
    m_strMessage.clear();         // 20261111 ZJH 「示教了 N 个」这类话对不上换回去的穴位了
    m_bMessageError = false;      // 20261111 ZJH 不是错误
    m_strVerify.clear();          // 20261111 ZJH 旧核对作废
    m_vecOverlays.clear();        // 20261111 ZJH 旧叠加作废
    emit changed();               // 20261111 ZJH 部件重读
    scheduleVerify();             // 20261111 ZJH 按换回去的穴位核对一遍
}

// ---------------------------------------------------------------- 派工

// 20261111 ZJH 本地执行器：第一次用才建，回来的结果接到 onRunFinished
LocalFlowRunner* CavitySession::runner() {
    if (!m_pRunner) {   // 20261111 ZJH 还没建
        m_pRunner = std::make_unique<LocalFlowRunner>(m_pCtl->m_registry);   // 20261111 ZJH 建（起工作线程）
        connect(m_pRunner.get(), &LocalFlowRunner::finished, this, &CavitySession::onRunFinished);   // 20261111 ZJH 回来在界面线程
    }
    return m_pRunner.get();   // 20261111 ZJH 交回
}

// 20261111 ZJH 工位的调机图（钉住的那张）打成帧：问组合根的钩子，没接就退回老的「当前帧」钩子
abi::FramePtr CavitySession::pinnedFrame() const {
    const TemplateEntry* pE = m_pCtl ? m_pCtl->current() : nullptr;   // 20261111 ZJH 选中的条目
    if (!pE) return abi::FramePtr();   // 20261111 ZJH 没选中
    abi::FramePtr pSrc;   // 20261111 ZJH 钩子给的帧
    if (m_pCtl->m_hooks.fnSetupImage) pSrc = m_pCtl->m_hooks.fnSetupImage(pE->strStation).pFrame;   // 20261111 ZJH 调机图
    else if (m_pCtl->m_hooks.fnCurrentFrame) pSrc = m_pCtl->m_hooks.fnCurrentFrame(pE->strStation);   // 20261111 ZJH 老钩子：当前帧
    if (!pSrc) return abi::FramePtr();   // 20261111 ZJH 没有图
    return frameOf(pSrc->hoImage);       // 20261111 ZJH 深拷贝成这一轮自己的帧
}

// 20261111 ZJH 派一轮：参考图走临时流程，其余走真流程（跑到本节点为止）。bAuto = 写完自动核对（没图 / 忙都不出声）
void CavitySession::runJob(Job job, bool bAuto) {
    const TemplateEntry* pE = m_pCtl ? m_pCtl->current() : nullptr;   // 20261111 ZJH 选中的条目
    if (job == Job::None || !pE || !capable()) return;   // 20261111 ZJH 没有事、没选中、不是匹配：不派
    const bool bWrites = job != Job::Verify;   // 20261111 ZJH 示教 / 补 / 归位回来要写方案，核对只读
    // 20261111 ZJH 忙态闸门：按钮此刻已置灰，这里是正式闸门（同窗口 runLocal）
    if (m_job != Job::None || (m_pRunner && m_pRunner->busy())) {
        if (!bAuto) say(tr("试跑进行中，等它跑完再点"), true);   // 20261111 ZJH 手点才说
        return;   // 20261111 ZJH 不派
    }
    // 20261111 ZJH 模板在训练 / 回测 / 撤回：它会写同一个节点的参数，示教 / 补 / 归位等它做完（核对只读，不拦）
    if (bWrites && m_pCtl->busy()) {
        say(tr("模板在训练 / 回测 / 撤回：等它做完再示教"), true);   // 20261111 ZJH 说为什么
        return;   // 20261111 ZJH 不派
    }
    const TemplateEntry e = *pE;   // 20261111 ZJH 拷一份（下面会重列 / 说话，条目引用可能失效）
    const vision::StationDef* pDef = m_pCtl->m_solution.station(e.strStation);   // 20261111 ZJH 找工位
    const vision::FlowNode* pNode = pDef ? pDef->flow.node(e.strNode) : nullptr;   // 20261111 ZJH 找节点，工位不在时为空
    if (!pNode) {   // 20261111 ZJH 节点已不在
        say(tr("节点「%1」已不在方案里，重新选一条").arg(e.strNode), true);   // 20261111 ZJH 说节点没了
        return;     // 20261111 ZJH 不派
    }
    // 20261111 ZJH Ruling ⑤b-aj：本节点在别的源的逐个检测区里（每个件各跑一遍）时不示教——逐个跑的个不记输入基准，
    // 找到的位置换不回参考系；区里的穴位语义（件上再分穴）本期也没定义
    if (bWrites) {
        QString strRegion;   // 20261111 ZJH 所在区的源名（空 = 不在区里）
        outsideViewFields(pDef->flow, m_pCtl->m_registry, e.strNode, &strRegion);   // 20261111 ZJH 与输出页同一个判据
        if (!strRegion.isEmpty()) {   // 20261111 ZJH 在逐个检测区里
            say(tr("本节点在「%1」的逐个检测区里（每个件各跑一遍）：穴位只在区外的匹配上示教").arg(strRegion), true);   // 20261111 ZJH 说明为什么不示教
            return;   // 20261111 ZJH 不派
        }
    }
    const QVector<abi::ParamSpec>& vecSpecs = m_pCtl->m_registry.paramSpecs(pNode->strType);   // 20261111 ZJH 这个算子的参数规格
    LocalRunRequest req;   // 20261111 ZJH 本地运行请求
    req.strStation     = e.strStation;           // 20261111 ZJH 跑哪个工位
    req.strCalibration = pDef->strCalibration;   // 20261111 ZJH 与试跑同口径：本工位标定
    req.comm = makeTrialPlan(TrialOrigin::Auto, m_pCtl->m_hooks.fnTrialDryRun, nullptr, nullptr, false, false, QString());   // 20261111 ZJH 通信一律只拦截
    req.nBudgetMs = 0;   // 20261111 ZJH 不设截止：整盘找全部比产线一件慢得多，工位预算会把示教截断
    if (job == Job::TeachRef) {   // 20261111 ZJH 在参考图上示教
        HalconCpp::HImage hoRef;  // 20261111 ZJH 参考图
        QString strErr;           // 20261111 ZJH 读参考图失败的原因
        if (!loadNodeRefImage(m_pCtl->m_solution, e.strStation, e.strNode, &hoRef, &strErr)) {   // 20261111 ZJH 读参考图作为这一轮的帧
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
    } else {   // 20261111 ZJH 在调机图上示教 / 补新穴 / 重新归位 / 核对
        // 20261111 ZJH 真流程跑到本节点：上游定位照跑，本节点看到的输入基准就是这一刻的，回来按它反投影
        req.flow = pDef->flow;   // 20261111 ZJH 方案里这个工位的流程（含现行参数）
        if (bWrites) {   // 20261111 ZJH 示教 / 补 / 归位：本节点这一轮清穴位、放开查找个数
            if (vision::FlowNode* pMine = req.flow.node(e.strNode)) {   // 20261111 ZJH 请求里本节点的拷贝
                prepareTeachParams(&pMine->params, vecSpecs);   // 20261111 ZJH 清穴位、查找个数放开（只改请求里这份拷贝，不动方案）
                pMine->bEnabled = true;                         // 20261111 ZJH 停用的节点也要能示教（引擎跳过停用的）
            }
        }
        req.strStopAfter = e.strNode;   // 20261111 ZJH 跑到本节点为止
        req.pFrame = pinnedFrame();     // 20261111 ZJH 帧用工位的调机图（钉住的那张，等价于原窗口的工作图）
        if (!req.pFrame) {   // 20261111 ZJH 没有调机图
            if (!bAuto) say(tr("没有调机图：先「从文件打开…」选一张图，或让工位出一帧（相机来源先试跑一帧）"), true);   // 20261111 ZJH 手点才说
            return;   // 20261111 ZJH 不派
        }
        req.bPinFrame = true;   // 20261111 ZJH 文件 / 文件夹来源的图像源也吃这张（所见即所跑，不从盘上读别的图）
    }
    if (req.flow.nodes.isEmpty()) {   // 20261111 ZJH 临时流程造不出来（节点不在流程里）
        say(tr("节点「%1」不在这个工位的流程里").arg(e.strNode), true);   // 20261111 ZJH 说原因
        return;   // 20261111 ZJH 不派
    }
    m_job = job;                          // 20261111 ZJH 回来按它处理
    m_strJobKey = e.key();                // 20261111 ZJH 派工时选中的条目（回来对不上就丢）
    m_nJobGeneration = m_nGeneration;     // 20261111 ZJH 派工时的方案代号
    QString strRunning;                   // 20261111 ZJH 跑着时的说明
    switch (job) {   // 20261111 ZJH 按事选说明
    case Job::TeachRef:  strRunning = tr("在参考图上找全部件…"); break;       // 20261111 ZJH 在参考图上示教
    case Job::TeachWork: strRunning = tr("在当前工作图上找全部件…"); break;   // 20261111 ZJH 在调机图上示教
    case Job::Merge:     strRunning = tr("在当前工作图上找新件…"); break;     // 20261111 ZJH 补新穴
    case Job::Relocate:  strRunning = tr("用新模型在当前工作图上找件…"); break;   // 20261111 ZJH 重新归位
    case Job::Verify:    break;           // 20261111 ZJH 核对不覆盖结果行（示教的话要留着）
    case Job::None:      break;           // 20261111 ZJH 不会走到
    }
    if (!strRunning.isEmpty()) say(strRunning, false);   // 20261111 ZJH 部件上与提示行都说正在做什么（say 里会发 changed，部件置灰）
    else emit changed();                                  // 20261111 ZJH 核对：只让部件置灰
    runner()->start(req);   // 20261111 ZJH 交执行器在后台跑，结果回到 onRunFinished
}

// 20261111 ZJH 执行器回来：丢弃陈旧结果；核对出结论与叠加，其余按事写回
void CavitySession::onRunFinished(const LocalRunResult& result) {
    const Job job = std::exchange(m_job, Job::None);   // 20261111 ZJH 取走在途的事（无论结果用不用都先清零，不留给下一轮）
    const TemplateEntry* pE = m_pCtl->current();       // 20261111 ZJH 此刻选中的条目
    // 20261111 ZJH 陈旧结果整条丢弃：派工到回来之间换了方案 / 撤销了 / 选了别的条目，这次结果描述的是另一个目标，用了就是假信息
    const bool bStale = m_nJobGeneration != m_nGeneration || !pE || pE->key() != m_strJobKey;
    if (!bStale) {   // 20261111 ZJH 结果还对得上
        if (job == Job::Verify) finishVerify(result);   // 20261111 ZJH 核对：结论与叠加
        else finishTeachLike(job, result);              // 20261111 ZJH 示教 / 补 / 归位：取位置、写回
    }
    emit changed();       // 20261111 ZJH 忙态解除、部件重读
    emit jobFinished();   // 20261111 ZJH 用例等它
}

// 20261111 ZJH 核对回来：本节点这一轮是穴位模式就更新结论，叠加取本节点的那几项
void CavitySession::finishVerify(const LocalRunResult& result) {
    const TemplateEntry* pE = m_pCtl->current();   // 20261111 ZJH 选中的条目（onRunFinished 已核过没换）
    if (!pE) return;   // 20261111 ZJH 没有（不会走到）
    if (!result.bOk) {   // 20261111 ZJH 没跑成（相机来源没图、上游报错……）
        m_strVerify.clear();     // 20261111 ZJH 旧结论作废
        m_vecOverlays.clear();   // 20261111 ZJH 旧叠加作废
        say(tr("没跑成：%1").arg(result.strError), true);   // 20261111 ZJH 说原因
        return;                  // 20261111 ZJH 不往下
    }
    m_strVerify = cavityVerifyOf(result.scalars, pE->strNode);   // 20261111 ZJH 本节点这一轮是穴位模式就给核对的话，不是给空
    m_vecOverlays.clear();           // 20261111 ZJH 重收叠加
    m_strOverlayKey = pE->key();     // 20261111 ZJH 叠加属于这一条
    if (result.view.pDisplay) {      // 20261111 ZJH 有显示包才有叠加
        for (const abi::OverlayItem& item : result.view.pDisplay->overlays) {   // 20261111 ZJH 逐个图元
            if (item.strNode == pE->strNode) m_vecOverlays.push_back(item);     // 20261111 ZJH 只留本节点的（穴位圈、号码、空穴 / 穴位外标记）
        }
    }
}

// 20261111 ZJH 示教 / 补新穴 / 归位回来：取找到的位置、换回参考系、按事写回
void CavitySession::finishTeachLike(Job job, const LocalRunResult& result) {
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
    const vision::StationDef* pDef = m_pCtl->m_solution.station(pE->strStation);   // 20261111 ZJH 找工位
    const vision::FlowNode* pNode = pDef ? pDef->flow.node(pE->strNode) : nullptr;   // 20261111 ZJH 找节点，工位不在时为空
    if (!pNode) {   // 20261111 ZJH 节点已不在
        say(tr("节点「%1」已不在方案里，重新选一条").arg(strNode), true);   // 20261111 ZJH 说节点没了
        return;     // 20261111 ZJH 不写回
    }
    // 20261111 ZJH 方案里原有的穴位
    const QVector<CavityPt> vecOld = parseCavityJson(pNode->params.value(QStringLiteral("cavities")).toString());
    const double dTol = pNode->params.value(QStringLiteral("cavityTol")).toDouble();   // 20261111 ZJH 穴位容差
    const int nFound = static_cast<int>(vecFound.size());   // 20261111 ZJH 这一轮找到几个件
    switch (job) {   // 20261111 ZJH 按派出去的事处理
    case Job::TeachRef:                     // 20261111 ZJH 在参考图上示教
    case Job::TeachWork: {                  // 20261111 ZJH 在调机图上示教，两者共用一段
        const bool bRef = job == Job::TeachRef;   // 20261111 ZJH 是否在参考图上
        if (!cavityTeachUsable(nFound, bRef)) {   // 20261111 ZJH 0 个 / 参考图上不到 2 个（Ruling ⑤b-o）：不写，说怎么办
            say(cavityTeachText(nFound, bRef), true);   // 20261111 ZJH 说找到的个数不够及怎么办
            return;   // 20261111 ZJH 不写回
        }
        // 20261111 ZJH 按页上选的编号方式排号；行带宽 = 半间距（同一行的件行差远小于它、相邻两行的行差大于它）
        const QVector<CavityPt> vec = numberCavities(vecFound, m_order, m_corner, halfMinSpacing(vecFound));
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
        writeCavities(vec, strWhat);   // 20261111 ZJH 指纹一并换成新模型的（提醒消失）；没动的那几个靠自动核对暴露（空穴 + 穴位外）
        return;   // 20261111 ZJH 处理完毕
    }
    case Job::Verify:   // 20261111 ZJH 核对不走这里
    case Job::None:     // 20261111 ZJH 没有事
        return;         // 20261111 ZJH 不会走到
    }
}

// ---------------------------------------------------------------- 写回

// 20261111 ZJH 写穴位、指纹与查找个数（cavityWritePlan 一次写几个键，记成一步撤销），刷新页面并自动核对
bool CavitySession::writeCavities(const QVector<CavityPt>& vec, const QString& strWhat) {
    const TemplateEntry* pE = m_pCtl ? m_pCtl->current() : nullptr;   // 20261111 ZJH 选中的条目
    if (!pE) return false;   // 20261111 ZJH 没选中：不写
    const TemplateEntry e = *pE;   // 20261111 ZJH 拷一份（权限框里可能重列清单，引用会失效）
    const vision::StationDef* pDef = m_pCtl->m_solution.station(e.strStation);   // 20261111 ZJH 找工位
    const vision::FlowNode* pNode = pDef ? pDef->flow.node(e.strNode) : nullptr;   // 20261111 ZJH 找节点，工位不在时为空
    if (!pNode) {   // 20261111 ZJH 节点已不在
        say(tr("节点「%1」已不在方案里，重新选一条").arg(e.strNode), true);   // 20261111 ZJH 说节点没了
        return false;   // 20261111 ZJH 不写
    }
    if (!m_pCtl->permitFor(e)) return false;   // 20261111 ZJH 没权限（或框关了这条已不在）：不写（权限那边已说话）
    const QString strType = pNode->strType;    // 20261111 ZJH 拷一份：下面 setParam 改的是同一个节点
    // 20261111 ZJH 指纹在写之前算：写的三个键都不进指纹（模型定义的参数才进），算前算后一样
    const QString strFp = vision::cavityModelFingerprint(strType, pNode->params, &m_pCtl->m_registry);
    const auto vecPlan = cavityWritePlan(vec, strFp, m_pCtl->m_registry.paramSpecs(strType));   // 20261111 ZJH 要写的键值（按这个顺序）
    const QByteArray baBefore = m_pCtl->undoBegin();   // 20261111 ZJH 撤销登记第一步：改前快照（不登记时为空）
    bool bOk = true;   // 20261111 ZJH 键都写进去了
    QString strFailKey, strErr;   // 20261111 ZJH 没写进去的键与原因
    for (const QPair<QString, QVariant>& kv : vecPlan) {   // 20261111 ZJH 逐键写
        QStringList lstFixes;   // 20261111 ZJH 钳位修正说明，这里不用
        if (!m_pCtl->m_solution.setParam(e.strStation, e.strNode, kv.first, kv.second, m_pCtl->m_registry, &strErr, &lstFixes)) {   // 20261111 ZJH 走正规写参入口
            bOk = false;           // 20261111 ZJH 这个键没写进去
            strFailKey = kv.first; // 20261111 ZJH 记下是哪个键
            break;                 // 20261111 ZJH 剩下的键不再写
        }
    }
    // 20261111 ZJH 撤销登记第二步：写进去几个就登记几个（一整步；方案没变不压）。写了一半失败也登记，撤销能把已写的键退回去
    m_pCtl->undoCommit(tr("「%1」的穴位：%2").arg(m_pCtl->entryTitle(e), strWhat), baBefore);
    m_strVerify.clear();       // 20261111 ZJH 旧核对不对应新穴位
    m_vecOverlays.clear();     // 20261111 ZJH 旧叠加（圈、号码）不对应新穴位
    emit m_pCtl->paramsWritten(e.strStation, e.strNode);   // 20261111 ZJH 别的参数视图跟上（设定页的查找个数）
    m_pCtl->loadSelection();   // 20261111 ZJH 重读选中条目的线上参数
    if (!bOk) {   // 20261111 ZJH 没写完
        say(tr("没写进去（%1）：%2").arg(strFailKey, strErr), true);   // 20261111 ZJH 页上说哪个键没写进去（已写进去的几个键照实显示）
        emit m_pCtl->changed();   // 20261111 ZJH 通知页面刷新
        return false;             // 20261111 ZJH 写失败
    }
    say(strWhat, false);       // 20261111 ZJH 页上与提示行说做了什么
    emit m_pCtl->changed();    // 20261111 ZJH 通知页面刷新
    scheduleVerify();          // 20261111 ZJH 自动核对（等价于原窗口写回后的自动运行到此）；设置页关了自动运行时点页上的「核对」
    return true;               // 20261111 ZJH 写成了
}

// 20261111 ZJH 说一句：部件上的结果行（出错用不合格色）+ 控制器的提示行（转给宿主底栏，同原窗口的 hint）
void CavitySession::say(const QString& strText, bool bError) {
    m_strMessage = strText;      // 20261111 ZJH 记下这一句
    m_bMessageError = bError;    // 20261111 ZJH 是不是错误
    emit m_pCtl->message(strText, bError ? 3 : 0);   // 20261111 ZJH 提示行（错误级 / 普通级）
    emit changed();              // 20261111 ZJH 部件重读
}

// 20261111 ZJH 下一拍自动核对：有穴位才核对；排着期间 busy() 为真（部件灰着），到点没派成也把排着的标记收掉
void CavitySession::scheduleVerify() {
    if (m_bVerifyQueued || !capable()) return;   // 20261111 ZJH 已排上 / 不是匹配：不排
    const TemplateEntry* pE = m_pCtl->current();   // 20261111 ZJH 选中的条目
    const vision::StationDef* pDef = pE ? m_pCtl->m_solution.station(pE->strStation) : nullptr;   // 20261111 ZJH 工位
    const vision::FlowNode* pNode = pDef ? pDef->flow.node(pE->strNode) : nullptr;   // 20261111 ZJH 节点
    // 20261111 ZJH 没穴位（变长模式）没有可核对的：不排
    if (!pNode || parseCavityJson(pNode->params.value(QStringLiteral("cavities")).toString()).isEmpty()) return;
    m_bVerifyQueued = true;   // 20261111 ZJH 记下排着
    const int nGen = m_nGeneration;   // 20261111 ZJH 排的时候的方案代号
    QTimer::singleShot(0, this, [this, nGen] {   // 20261111 ZJH 回到事件循环再做（不在部件自己的信号里重摆它）
        m_bVerifyQueued = false;   // 20261111 ZJH 先清标记
        if (nGen == m_nGeneration) runJob(Job::Verify, true);   // 20261111 ZJH 方案没换才核对
        if (m_job == Job::None) emit changed();   // 20261111 ZJH 没派成（没图 / 忙 / 换了条目）：部件解除灰态
    });
    emit changed();   // 20261111 ZJH 排着期间部件灰着
}

}   // namespace quartz::ui
