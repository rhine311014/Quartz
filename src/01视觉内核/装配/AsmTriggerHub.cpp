// 20261010 ZJH Q1-7 触发中枢（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §5.1、§5.6）
#include "AsmTriggerHub.h"
#include "AsmStageMotion.h"   // 20261012 ZJH Q9a asmStageKindName：回复里点名平台构型
#include "AsmPipeline.h"      // 20261013 ZJH Q9c 评审 A-I2 asmStageOut：远程记抓取位回复带实轴
#include "AsmCalibCore.h"     // 20261106 ZJH 现场简化 P4 asmCalibUntrainedSources：标定来源 Mark 没训的门
#include "AsmStepCore.h"      // 20261026 ZJH P2-g1 asmMissingReference：没设基准的门
#include "AsmTrunk.h"         // 主干节点名
#include "Logger.h"           // 20261011 ZJH Q2a-T6 QZ_LOGW：丢掉对不上号的回复记一笔
#include <QCoreApplication>   // QCoreApplication::translate
#include <QDateTime>          // 20261106 ZJH 现场简化 P4：完成 / 被拒的时刻
#include <QMutexLocker>

namespace quartz::assembly {

namespace {

// 20261010 ZJH 回传节点里某个标量（没有返回无效 QVariant）
QVariant scalarOf(const QHash<QString, QVariantList>& map, const QString& strNode, const char* szKey) {
    const QVariantList lst = map.value(strNode + QLatin1Char('.') + QLatin1String(szKey));   // 20261010 ZJH 「节点.字段」
    return lst.isEmpty() ? QVariant() : lst.first();  // 20261031 ZJH 取第一个值，没有就给无效值
}

// 20261011 ZJH Q4-T4 节点的实轴目标（stageAxisCount + stageAxis1..n）：齐了才算有
bool stageAxesOf(const QHash<QString, QVariantList>& map, const QString& strNode, align::AxisVec* pOut) {
    const QVariant vCount = scalarOf(map, strNode, "stageAxisCount");   // 20261011 ZJH 实轴根数
    if (!vCount.isValid()) return false;  // 20261031 ZJH 没有根数字段：不算有
    const int nCount = vCount.toInt();    // 20261031 ZJH 实轴根数
    if (nCount < 1 || nCount > align::kStageAxisMax) return false;     // 20261011 ZJH 根数不对：不算有
    align::AxisVec v;                     // 20261031 ZJH 收集各根实轴目标
    v.nCount = nCount;                    // 20261031 ZJH 根数
    // 20261031 ZJH 逐根取实轴目标
    for (int i = 0; i < nCount; ++i) {
        const QVariantList lst = map.value(strNode + QStringLiteral(".stageAxis%1").arg(i + 1));   // 20261011 ZJH 「节点.stageAxisN」
        if (lst.isEmpty()) return false;                                // 20261011 ZJH 缺一根都不算
        v.arrV[static_cast<std::size_t>(i)] = lst.first().toDouble();   // 20261031 ZJH 第 i 根的目标
    }
    *pOut = v;  // 20261031 ZJH 齐了才写出
    return true;  // 20261031 ZJH 有实轴目标
}

// 20261010 ZJH 节点的三个数（axisX/Y/D 或 dX/dY/dD）都在才算有
bool tripleOf(const QHash<QString, QVariantList>& map, const QString& strNode, const char* szX, const char* szY, const char* szD,
              double* pX, double* pY, double* pD) {
    const QVariant vX = scalarOf(map, strNode, szX), vY = scalarOf(map, strNode, szY), vD = scalarOf(map, strNode, szD);  // 20261031 ZJH 三个分量各取一次
    if (!vX.isValid() || !vY.isValid() || !vD.isValid()) return false;   // 20261010 ZJH 缺一个都不算
    *pX = vX.toDouble();  // 20261031 ZJH 第一个分量
    *pY = vY.toDouble();  // 20261031 ZJH 第二个分量
    *pD = vD.toDouble();  // 20261031 ZJH 第三个分量（角度）
    return true;          // 20261031 ZJH 三个都在
}

// 20261011 ZJH Q2a-T3 主干全部非门工步（按执行顺序）：回复里要带回它们的标量，判 NG 也按这个顺序找第一个
QStringList resultNodesOf(const AssemblyDef& def) {
    QStringList lst;   // 20261011 ZJH 结果
    for (const AsmTrunkStep& st : trunkSteps(def)) {  // 20261031 ZJH 按执行顺序扫主干工步
        if (!st.bGate) lst << st.strNode;   // 20261011 ZJH 门不出结果
    }
    return lst;  // 20261031 ZJH 交回非门工步名
}

}   // namespace

AsmTriggerHub::AsmTriggerHub(std::shared_ptr<AsmRuntime> pRuntime, IAsmRunPort* pPort) : m_pRuntime(std::move(pRuntime)), m_pPort(pPort) {}  // 20261031 ZJH pPort 借用，由组合根保证寿命

// 20261106 ZJH 现场简化 P4 标定前核 Mark 的判法（见头文件）
void AsmTriggerHub::setMarkTrainedFn(MarkTrainedFn fn) {
    QMutexLocker lock(&m_mutex);        // 20261106 ZJH fire 在轮询线程上拷它
    m_fnMarkTrained = std::move(fn);    // 20261106 ZJH 换上（空 = 不核）
}

// 20261031 ZJH 发一个动作：校验、抢忙、按需换品种、核基准、组请求交给工位，途中来中止时不交或补中止
bool AsmTriggerHub::fire(const AsmRequest& req, quint64* pReqId, AsmErr* pErr, QString* pMsg) {
    // 20261010 ZJH 统一的失败出口
    auto fail = [this, &req, pErr, pMsg](AsmErr e, const QString& strMsg) {
        if (pErr) *pErr = e;  // 20261031 ZJH 写出错误码
        if (pMsg) *pMsg = strMsg;  // 20261031 ZJH 写出原因
        // 20261106 ZJH 现场简化 P4：拒掉的是标定——记成「最近一次标定」（请求号 0、没跑），调机页 ② 的状态行据此说 PLC 发的 6 为什么没走。
        // 走到这里时都不持 m_mutex
        if (req.eAction == AsmAction::Calibrate) {
            AsmCompletion c;                                       // 20261106 ZJH 被拒的这一次
            c.req = req;                                           // 20261106 ZJH 原请求（来源：PLC / 手动）
            c.outcome = vision::RunOutcome::Rejected;              // 20261106 ZJH 没交给工位
            c.eErr = e;                                            // 20261106 ZJH 错误码
            c.strErr = strMsg;                                     // 20261106 ZJH 原因
            c.nTsMs = QDateTime::currentMSecsSinceEpoch();         // 20261106 ZJH 时刻
            QMutexLocker lock(&m_mutex);                           // 20261106 ZJH 与 lastCalib 互斥
            m_lastCalib = c;
        }
        return false;              // 20261031 ZJH 统一返回失败
    };
    // 20261010 ZJH ① 动作只认 1–5（0 / 越界：PLC 写错了或界面传错了，不下发——动作参数是枚举，越界值在工位那边也上不了膛）
    AsmAction eAction = AsmAction::None;   // 20261010 ZJH 校验过的动作
    if (!actionFromInt(static_cast<int>(req.eAction), &eAction)) {  // 20261031 ZJH 动作号认不出来
        return fail(AsmErr::UnknownCommand, QCoreApplication::translate("AsmTriggerHub", "未知动作 %1").arg(static_cast<int>(req.eAction)));  // 20261031 ZJH 回未知命令并点名动作号
    }
    if (!m_pRuntime || !m_pPort) return fail(AsmErr::Config, QCoreApplication::translate("AsmTriggerHub", "触发中枢没有接上装配工位"));               // 20261031 ZJH 没接运行时或运行口
    // 20261011 ZJH Q2e-T2 可选工段：这个工位没生成这个动作要跑的段（没有闭环的「全流程」、没有复检段的「复检」）——当场拒，
    // 不占忙、不下发（下发了也只会在门上空转、回一个莫名其妙的配置错）；手动回原因、PLC 回 4 / 16
    {
        QString strWhy;   // 20261011 ZJH 为什么发不了
        if (!actionAvailable(m_pRuntime->def(), eAction, &strWhy)) return fail(AsmErr::SectionAbsent, strWhy);  // 20261031 ZJH 工位没生成这个动作要跑的段
    }
    // 20261010 ZJH ② 同一时刻只跑一个动作：原子抢占
    bool bExpected = false;
    bool bWon = false;          // 20261029 ZJH 抢到了忙
    quint64 nFireSeq = 0;       // 20261029 ZJH 审核 A3-4：这一次 fire 的序号（「正在交出」认它）
    QString strBorrower;        // 20261012 ZJH Q6：被借走了就点名借用者
    {
        // 20261029 ZJH 审核 A3-4：抢忙与登记「正在交出」在同一把锁里——abort 要么在抢之前（这时还没有可中止的），要么看得见这一次
        QMutexLocker lock(&m_mutex);                                // 20261029 ZJH 与 abort 互斥
        bWon = m_bBusy.compare_exchange_strong(bExpected, true);    // 20261029 ZJH 原子抢占（与 borrow / selectProduct 抢同一个忙）
        if (bWon) {   // 20261029 ZJH 抢到了：登记「正在交出」，上一次留下的待中止作废
            nFireSeq = ++m_nFireSeq;      // 20261029 ZJH 这一次的序号
            m_nFiring = nFireSeq;         // 20261029 ZJH 正在交出的是这一次
            m_bAbortPending = false;      // 20261029 ZJH 旧的待中止不算到这一次头上
        } else {      // 20261029 ZJH 没抢到：顺手取借用者（回忙时点名）
            strBorrower = m_strBorrower;  // 20261029 ZJH 借用者（空 = 有动作在跑）
        }
    }
    // 20261029 ZJH 审核 A3-4：抢到忙之后的失败出口——撤掉「正在交出」（还是这一次时）、放开忙
    auto release = [this, nFireSeq]() {
        {
            QMutexLocker lock(&m_mutex);   // 20261029 ZJH 与 abort 互斥
            if (m_nFiring == nFireSeq) {   // 20261029 ZJH 还是这一次
                m_nFiring = 0;             // 20261029 ZJH 交出结束
                m_bAbortPending = false;   // 20261029 ZJH 没交出去：待中止作废
            }
        }
        m_bBusy.store(false);   // 20261029 ZJH 放开
    };
    if (!bWon) {                // 20261031 ZJH 没抢到忙
        if (!strBorrower.isEmpty()) {  // 20261031 ZJH 被借走了
            return fail(AsmErr::Busy, QCoreApplication::translate("AsmTriggerHub", "装配工位「%1」正被「%2」占用，这期间不接动作").arg(m_pRuntime->station(), strBorrower));  // 20261031 ZJH 回忙并点名借用者
        }
        return fail(AsmErr::Busy, QCoreApplication::translate("AsmTriggerHub", "装配工位「%1」正在执行上一个动作").arg(m_pRuntime->station()));  // 20261031 ZJH 回忙：上一个动作还在跑
    }
    // 20261010 ZJH ③ 品种：要换就先换（换的是引擎变量那一份）。20261102 ZJH 第 3 刀 P3：位置端口随请求下发品种号那一半随删 BV 删了
    // 20261102 ZJH 第 2 刀 P2（U1：品种并进配方；用户 11-02 拍 D3）：不再按品种号换——报文格式不变，品种字段只认「不换」：
    // −1（报文写 0）、0（报文写 1：现在的 PLC 程序常写 1）、或装配定义里记着的那个（老方案当前品种不是第一个时，PLC 一直写它也照常）；
    // 别的回品种号越界（错误码 3）、说清换型走配方号——静默照跑会让 PLC 以为换了、实际没换
    const int nLegacy = m_pRuntime->def().nProduct;   // 20261102 ZJH 装配定义里记着的品种（并进配方之前的当前品种）
    if (req.nProduct > 0 && req.nProduct != nLegacy) {
        release();   // 20261029 ZJH 审核 A3-4：撤「正在交出」、放开忙
        // 20261102 ZJH 点名收到的品种号（1 起）、说出路
        return fail(AsmErr::ProductOutOfRange, QCoreApplication::translate("AsmTriggerHub", "品种号 %1：品种已并进配方，不再按品种号换——换型用配方号（PLC 准备配方）；品种字段写 0 或 1")
                                                   .arg(req.nProduct + 1));
    }
    // 20261026 ZJH P2-g1（裁定 P2g-5）：要算偏差的动作（计算 / 全流程 / 复检）用到的目标+对象位置都要有基准——基准随品种存，放在换品种之后判（20261102 ZJH 第 2 刀起随配方）；
    // 当场拒、不下发（计算处另有兜底）
    if (eAction == AsmAction::Compute || eAction == AsmAction::Full || eAction == AsmAction::Recheck) {
        const QString strNoRef = asmMissingReference(m_pRuntime->def(), m_pRuntime->vars().snapshot());  // 20261031 ZJH 找出还没设基准的位置
        if (!strNoRef.isEmpty()) {  // 20261031 ZJH 有位置没设基准
            release();   // 20261029 ZJH 审核 A3-4：撤「正在交出」、放开忙
            return fail(AsmErr::NoReference, QCoreApplication::translate("AsmTriggerHub", "位置「%1」还没设基准：调机态点阶段板「拍照定位·对象」卡片，在检查器「基准」里设").arg(strNoRef));  // 20261031 ZJH 回没设基准并点名位置
        }
    }
    // 20261106 ZJH 现场简化 P4：标定前核标定来源的 Mark——没训就拍不到、走位白走，当场拒、回 20 并点名（与没设基准同一个位置：抢到忙之后判，忙时先回忙）
    if (eAction == AsmAction::Calibrate) {
        MarkTrainedFn fnTrained;   // 20261106 ZJH 拷一份出锁用（判的时候不持锁）
        {
            QMutexLocker lock(&m_mutex);   // 20261106 ZJH 与 setMarkTrainedFn 互斥
            fnTrained = m_fnMarkTrained;
        }
        if (fnTrained) {   // 20261106 ZJH 接上了才核（无头 / 用例不接 = 不核，同原来）
            const QString strAsm = m_pRuntime->station();   // 20261106 ZJH 装配工位名（位置工位名缺省按它拼）
            QStringList lstUntrained;                        // 20261106 ZJH 没训的位置名（相机按表里第一次出现的顺序）
            // 20261106 ZJH 按标定同一套来源规则逐台问：位置表里写了位置工位用它，没写按装配工位名拼（同调机页 positionStationOf）
            const QVector<AsmPosition> vecSrc = asmCalibUntrainedSources(m_pRuntime->def(), [&fnTrained, &strAsm](const AsmPosition& p) {
                return fnTrained(p.strStation.isEmpty() ? positionStationName(strAsm, p.strName) : p.strStation, p.strMarkNode);
            });
            for (const AsmPosition& p : vecSrc) lstUntrained << p.strName;   // 20261106 ZJH 收位置名
            if (!lstUntrained.isEmpty()) {   // 20261106 ZJH 有没训的
                release();   // 20261106 ZJH 撤「正在交出」、放开忙
                // 20261106 ZJH 点名位置、说出路（模板制作里训；全是 Mark 节点，训完不用重启）
                return fail(AsmErr::TemplateNotTrained,
                            QCoreApplication::translate("AsmTriggerHub", "标定模板没训：%1 的 Mark 还没训练，平台没动——在「模板制作」里训好再让 PLC 发标定")
                                .arg(QCoreApplication::translate("AsmTriggerHub", "「%1」").arg(lstUntrained.join(QCoreApplication::translate("AsmTriggerHub", "」「")))));
            }
        }
    }
    // 20261010 ZJH ④ 组请求：动作与来源走临时参数（跑完运行器按镜像恢复），回传主干各工步的标量
    vision::RunRequest rr;
    rr.nReqId = m_nNextReq.fetch_add(1) + 1;   // 20261010 ZJH 请求号从 1 起
    rr.nPartNo = req.nPartNo;                  // 20261010 ZJH 件号随请求（节拍帧不打号）
    // 20261031 ZJH 临时参数：头节点的动作与来源
    rr.vecOverrides = {vision::RunOverride{trunk::kAction, QStringLiteral("action"), static_cast<int>(eAction)},
                       vision::RunOverride{trunk::kAction, QStringLiteral("source"), static_cast<int>(req.eSource)}};
    rr.lstCaptureNodes = resultNodesOf(m_pRuntime->def());   // 20261011 ZJH Q2a-T3：主干全部非门工步（按执行顺序）
    rr.nTimeoutMs = 2000;   // 20261010 ZJH 等节拍帧（节拍器当场出帧，2 s 只防工位卡死）
    rr.bFire = true;        // 20261010 ZJH 上膛即触发
    bool bAbortedEarly = false;   // 20261029 ZJH 审核 A3-4：交给工位之前已来了中止
    {
        QMutexLocker lock(&m_mutex);   // 20261010 ZJH 记下在跑的请求（回复时配对）
        // 20261029 ZJH 审核 A3-4：抢到忙之后（换品种读写引擎变量文件那一段）来了中止——那一刻 m_nReqRunning 还是 0，abort 原来是空操作、
        // 这一单照常交给工位（拆工位时平台还被带着动一轮）。这里看见待中止就不交
        if (m_bAbortPending) {
            bAbortedEarly = true;      // 20261029 ZJH 不交了
            m_nFiring = 0;             // 20261029 ZJH 这一次交出结束
            m_bAbortPending = false;   // 20261029 ZJH 待中止用掉
        } else {   // 20261029 ZJH 没有待中止：照常记下在跑的请求
            m_reqRunning = req;        // 20261031 ZJH 记下在跑的原请求
            m_reqRunning.eAction = eAction;  // 20261031 ZJH 动作换成校验过的
            m_nReqRunning = rr.nReqId;       // 20261031 ZJH 在跑的请求号
        }
    }
    if (bAbortedEarly) {   // 20261029 ZJH 不交：放开忙、回被中止（PLC 回 4 / 12，IO 回出错 + 完成，机器人回 NG 12）
        m_bBusy.store(false);   // 20261029 ZJH 放开
        return fail(AsmErr::Aborted, QCoreApplication::translate("AsmTriggerHub", "装配工位「%1」的动作还没下发就被中止了（拆工位或停止）").arg(m_pRuntime->station()));  // 20261031 ZJH 回被中止并点名工位
    }
    QString strErr;   // 20261010 ZJH 上膛失败的原因
    // 20261031 ZJH 交给工位：回复经回调送回 onReply
    if (!m_pPort->requestRun(rr, [this](const vision::RunReply& r) { onReply(r); }, &strErr)) {
        {
            QMutexLocker lock(&m_mutex);       // 20261029 ZJH 与 abort 互斥
            m_nReqRunning = 0;                 // 20261010 ZJH 没有在跑的
            if (m_nFiring == nFireSeq) {       // 20261029 ZJH 审核 A3-4：撤「正在交出」（待中止也作废：没交出去，没得中止）
                m_nFiring = 0;                 // 20261029 ZJH 交出结束
                m_bAbortPending = false;       // 20261029 ZJH 待中止作废
            }
        }
        m_bBusy.store(false);   // 20261010 ZJH 放开
        return fail(AsmErr::Config, QCoreApplication::translate("AsmTriggerHub", "装配工位没接这一下：%1").arg(strErr));  // 20261031 ZJH 回配置错并给出工位的原因
    }
    // 20261029 ZJH 审核 A3-4：交给工位的途中来了中止——那一刻工位可能还没登记这个请求号（StationRunner 对不认识的号什么都不做），中止落空。
    // 交完了再看一眼：有待中止就补一次（工位已登记，这一次认得；回复先到了的话是空操作）
    bool bAbortNow = false;   // 20261029 ZJH 要补一次中止
    {
        QMutexLocker lock(&m_mutex);   // 20261029 ZJH 与 abort 互斥
        if (m_nFiring == nFireSeq) {   // 20261029 ZJH 还是这一次（别的 fire 没有接手）
            bAbortNow = m_bAbortPending;   // 20261029 ZJH 交的途中来过中止
            m_nFiring = 0;             // 20261029 ZJH 交出结束
            m_bAbortPending = false;   // 20261029 ZJH 待中止用掉
        }
    }
    if (bAbortNow) m_pPort->abortRequest(rr.nReqId);   // 20261029 ZJH 锁外调：abortRequest 可能当场回复（回复要取 m_mutex）
    if (pReqId) *pReqId = rr.nReqId;   // 20261010 ZJH 交回请求号
    if (pErr) *pErr = AsmErr::None;    // 20261031 ZJH 没有错误
    return true;   // 20261010 ZJH 已下发
}

// 20261031 ZJH 借用中枢：抢到忙并记下借用者，动作在跑或已借出时拒
bool AsmTriggerHub::borrow(const QString& strWho, QString* pWhy) {
    const QString strName = strWho.isEmpty() ? QCoreApplication::translate("AsmTriggerHub", "精度体检") : strWho;   // 20261012 ZJH 借用者（点名用）
    bool bExpected = false;  // 20261031 ZJH 抢忙的期望值：没忙
    if (!m_bBusy.compare_exchange_strong(bExpected, true)) {   // 20261012 ZJH 与 fire 抢同一个忙标志：动作在跑 / 已借出都借不到
        QString strOther;   // 20261012 ZJH 已经借走的人
        {
            QMutexLocker lock(&m_mutex);                       // 20261031 ZJH 锁住读借用者
            strOther = m_strBorrower;  // 20261031 ZJH 已经借走的人
        }
        const QString strStation = m_pRuntime ? m_pRuntime->station() : QString();  // 20261031 ZJH 工位名（点名用）
        if (pWhy) {                    // 20261031 ZJH 调用方要原因才写
            *pWhy = strOther.isEmpty() ? QCoreApplication::translate("AsmTriggerHub", "装配工位「%1」有动作在跑：等它跑完").arg(strStation)  // 20261031 ZJH 有动作在跑或被别人占用
                                       : QCoreApplication::translate("AsmTriggerHub", "装配工位「%1」正被「%2」占用").arg(strStation, strOther);
        }
        return false;          // 20261031 ZJH 借不到
    }
    QMutexLocker lock(&m_mutex);  // 20261031 ZJH 锁住写借用者
    m_strBorrower = strName;   // 20261012 ZJH 记下借用者（fire 回忙时点名）
    return true;               // 20261031 ZJH 借到了
}

// 20261031 ZJH 记抓取位：借中枢、读运动输出此刻的位姿、写进引擎变量，一定还
bool AsmTriggerHub::recordGrip(const QString& strWho, align::Axis3* pAxis, QString* pWhy, AsmErr* pCode) {
    if (!m_pRuntime) {  // 20261031 ZJH 没有运行时
        if (pWhy) *pWhy = QCoreApplication::translate("AsmTriggerHub", "中枢没有运行时");  // 20261031 ZJH 说明原因
        if (pCode) *pCode = AsmErr::Config;       // 20261031 ZJH 原因码：配置错
        return false;   // 20261031 ZJH 记不成
    }
    IAsmMotion* pMotion = m_pRuntime->motion();   // 20261013 ZJH 运动输出
    if (!pMotion) {     // 20261031 ZJH 没有运动输出
        if (pWhy) *pWhy = QCoreApplication::translate("AsmTriggerHub", "装配工位「%1」没有运动输出：读不到当前位姿").arg(m_pRuntime->station());  // 20261031 ZJH 说明原因
        if (pCode) *pCode = AsmErr::Config;       // 20261031 ZJH 原因码：配置错
        return false;              // 20261031 ZJH 记不成
    }
    if (!borrow(strWho, pWhy)) {   // 20261013 ZJH 不与生产抢运动输出（动作在跑 / 已借出时拒，原因中枢给）
        if (pCode) *pCode = AsmErr::Busy;  // 20261031 ZJH 原因码：忙
        return false;                      // 20261031 ZJH 记不成
    }
    // 20261013 ZJH 一定还（读的时候抛了也还；借着不还产线就停死了）
    struct GiveBack {
        AsmTriggerHub* pHub;   // 20261013 ZJH 借的中枢
        QString strWho;        // 20261013 ZJH 借用者
        ~GiveBack() { pHub->giveBack(strWho); }  // 20261031 ZJH 析构时还中枢
    } giveBackGuard{this, strWho};               // 20261031 ZJH 守卫对象：离开作用域自动还
    align::Axis3 axis;   // 20261013 ZJH 读到的位姿
    QString strErr;      // 20261031 ZJH 读轴失败的原因
    if (!pMotion->currentAxis(&axis, &strErr)) {     // 20261031 ZJH 读运动输出此刻的位姿
        if (pWhy) *pWhy = QCoreApplication::translate("AsmTriggerHub", "读当前位姿失败：%1").arg(strErr);  // 20261031 ZJH 说明读轴失败
        if (pCode) *pCode = AsmErr::CaptureFailed;   // 20261013 ZJH 同拍照读轴失败的口径
        return false;  // 20261031 ZJH 记不成
    }
    if (!m_pRuntime->recordGrip(axis, pWhy, pCode)) return false;   // 20261013 ZJH 写进引擎变量（落盘、审计；没拾取段 / 非有限数拒）
    if (pAxis) *pAxis = axis;  // 20261031 ZJH 交回读到的位姿
    return true;               // 20261031 ZJH 记成了
}

// 20261031 ZJH 远程记抓取位：记下来并整理成回复用的完成
AsmCompletion AsmTriggerHub::recordGripRemote(const QString& strWho) {
    AsmCompletion c;              // 20261013 ZJH 回复用的完成（不跑工位：请求号 0、不进追踪）
    align::Axis3 axis;            // 20261013 ZJH 记下的位姿
    QString strWhy;               // 20261013 ZJH 原因
    AsmErr eCode = AsmErr::None;  // 20261013 ZJH 原因码
    if (!recordGrip(strWho, &axis, &strWhy, &eCode)) {  // 20261031 ZJH 没记成
        c.bOk = false;            // 20261031 ZJH 判失败
        c.eErr = eCode == AsmErr::None ? AsmErr::Config : eCode;  // 20261031 ZJH 没给原因码时按配置错
        c.strErr = strWhy;        // 20261031 ZJH 原因
        return c;   // 20261013 ZJH 没记成
    }
    c.bOk = true;   // 20261031 ZJH 记成了
    c.bHasAxis = true;  // 20261031 ZJH 带轴位
    c.axisOut = axis;   // 20261031 ZJH 轴位 = 记下的位姿
    // 20261013 ZJH 实轴（UVW / θXY 逆解；机械手 = 控制器坐标）：与动作 8 的回复同一个口径；转不到时只回虚拟位姿
    AsmStageOut st;
    QString strStageWhy;  // 20261031 ZJH 换算失败的原因（不用）
    if (asmStageOut(m_pRuntime->def().stage, axis, axis, &st, &strStageWhy) == AsmErr::None) {  // 20261031 ZJH 逆解得出实轴才带实轴
        c.bHasStageAxes = true;  // 20261031 ZJH 带实轴
        c.stageAxes = st.target;  // 20261031 ZJH 实轴目标
    }
    return c;   // 20261013 ZJH 记成了
}

// 20261031 ZJH 还中枢：只有借用者本人才放开忙
void AsmTriggerHub::giveBack(const QString& strWho) {
    const QString strName = strWho.isEmpty() ? QCoreApplication::translate("AsmTriggerHub", "精度体检") : strWho;   // 20261012 ZJH 与 borrow 同一个缺省名
    {
        QMutexLocker lock(&m_mutex);           // 20261031 ZJH 锁住核借用者
        if (m_strBorrower.isEmpty()) return;   // 20261012 ZJH 没借出：不放忙（那是别人动作的忙）
        if (m_strBorrower != strName) return;   // 20261012 ZJH 评审 A-M2：不是借用者本人：不放
        m_strBorrower.clear();                  // 20261031 ZJH 清掉借用者
    }
    m_bBusy.store(false);   // 20261012 ZJH 放开
}

// 20261031 ZJH 当前借用者
QString AsmTriggerHub::borrower() const {
    QMutexLocker lock(&m_mutex);  // 20261031 ZJH 锁住读
    return m_strBorrower;         // 20261031 ZJH 空 = 没借出
}

// 20261031 ZJH 有没有动作在跑或被借出
bool AsmTriggerHub::busy() const {
    return m_bBusy.load();   // 20261010 ZJH 忙
}

// 20261031 ZJH 中止在跑的动作，正在交出的那一单记为待中止
void AsmTriggerHub::abort() {
    quint64 nReq = 0;   // 20261010 ZJH 在跑的请求号
    {
        QMutexLocker lock(&m_mutex);   // 20261029 ZJH 与 fire 的登记互斥
        nReq = m_nReqRunning;          // 20261029 ZJH 已交给工位的那一单（0 = 没有）
        // 20261029 ZJH 审核 A3-4：有一单抢到了忙、还没交完工位——记下待中止（交之前看见就不交，交的途中来的交完补一次）。
        // 原来只看 m_nReqRunning：拆工位 quiesce → abort 时正撞上换品种，这里是 0，abort 什么都不做
        if (m_nFiring != 0) m_bAbortPending = true;
    }
    // 20261010 ZJH 锁外调：abortRequest 可能当场在本线程上回复（回复要取 m_mutex），持锁调会自锁
    if (nReq != 0 && m_pPort) m_pPort->abortRequest(nReq);
}

// 20261031 ZJH 登记完成监听者，交回登记号
int AsmTriggerHub::addListener(CompletionFn fn) {
    QMutexLocker lock(&m_mutex);          // 20261010 ZJH 锁
    const int nId = ++m_nNextListener;    // 20261010 ZJH 登记号
    m_mapListeners.insert(nId, std::move(fn));  // 20261031 ZJH 按登记号存下
    return nId;  // 20261031 ZJH 交回登记号
}

// 20261031 ZJH 按登记号注销监听者
void AsmTriggerHub::removeListener(int nId) {
    QMutexLocker lock(&m_mutex);   // 20261010 ZJH 锁
    m_mapListeners.remove(nId);    // 20261031 ZJH 删掉
}

// 20261031 ZJH 最近成功的残差环拷贝
QVector<align::Pose> AsmTriggerHub::residualHistory() const {
    QMutexLocker lock(&m_mutex);   // 20261011 ZJH 锁
    return m_vecResiduals;         // 20261011 ZJH 拷贝（最旧在前）
}

// 20261031 ZJH 最近一次完成的拷贝
AsmCompletion AsmTriggerHub::last() const {
    QMutexLocker lock(&m_mutex);   // 20261010 ZJH 锁
    return m_last;                 // 20261010 ZJH 拷贝
}

// 20261106 ZJH 现场简化 P4 最近一次标定的结局（见头文件）
AsmCompletion AsmTriggerHub::lastCalib() const {
    QMutexLocker lock(&m_mutex);   // 20261106 ZJH 锁
    return m_lastCalib;            // 20261106 ZJH 拷贝
}

// 20261031 ZJH 工位回复的回调（一般在工位线程上，中止时可能就在调中止的线程上）：整理完成、放开忙、通知监听者
void AsmTriggerHub::onReply(const vision::RunReply& reply) {
    AsmCompletion c;   // 20261010 ZJH 这一次的完成
    quint64 nRunning = 0;   // 20261011 ZJH 在跑的请求号
    {
        QMutexLocker lock(&m_mutex);  // 20261031 ZJH 锁住读在跑的请求
        nRunning = m_nReqRunning;     // 20261031 ZJH 在跑的请求号
        c.req = m_reqRunning;   // 20261010 ZJH 原请求
    }
    // 20261011 ZJH Q2a-T6（Q1 M11）：只认在跑的那一单——晚到的上一单（中止之后才回来的）、别的请求号一律丢掉：
    // 不丢的话它会被当成这一单的完成，放开忙、把一个不属于这一单的结果回给 PLC
    if (nRunning == 0 || reply.nReqId != nRunning) {
        QZ_LOGW("Assembly", QStringLiteral("触发中枢丢掉一条对不上号的回复：回复 %1，在跑 %2").arg(reply.nReqId).arg(nRunning));   // i18n: skip（日志）
        return;  // 20261031 ZJH 不是这一单的：丢掉
    }
    c.nReqId = reply.nReqId;  // 20261031 ZJH 请求号
    c.outcome = reply.outcome;  // 20261031 ZJH 运行器的结局
    c.nRunSeq = reply.rec.nRunSeq;  // 20261031 ZJH 轮次号
    // 20261031 ZJH 按运行器的结局整理完成
    switch (reply.outcome) {
    case vision::RunOutcome::Done: {  // 20261031 ZJH 跑完了：看工位判定与各工步结果
        c.bOk = reply.rec.bOk;   // 20261010 ZJH 先按工位的判定
        // 20261010 ZJH 第一个判 NG 的工步（按执行顺序）定错误码与原因
        const QStringList lstOrder = resultNodesOf(m_pRuntime ? m_pRuntime->def() : AssemblyDef());   // 20261011 ZJH Q2a-T3：按执行顺序
        // 20261031 ZJH 按执行顺序找第一个判 NG 的工步
        for (const QString& strNode : lstOrder) {
            const QVariant vOk = scalarOf(reply.scalars, strNode, "ok");   // 20261010 ZJH 这一步的 ok（没跑的没有）
            if (!vOk.isValid() || vOk.toBool()) continue;                   // 20261010 ZJH 没跑或通过
            c.bOk = false;  // 20261031 ZJH 判 NG
            const int nErr = scalarOf(reply.scalars, strNode, "err").toInt();   // 20261010 ZJH 工步自报的错误码
            c.eErr = nErr > 0 ? static_cast<AsmErr>(nErr) : AsmErr::ComputeFailed;  // 20261031 ZJH 自报的错误码，没报按计算失败
            for (const vision::NodeReport& nr : reply.rec.report.nodes) {     // 20261031 ZJH 原因从节点报告里找
                if (nr.strName == strNode) { c.strErr = nr.strErr; break; }   // 20261010 ZJH 原因取节点报告
            }
            if (c.strErr.isEmpty()) c.strErr = strNode + QStringLiteral("：") + errText(c.eErr);   // i18n: skip（节点名与错误名拼接）
            break;
        }
        // 20261010 ZJH 工位判 NG 却没有哪个工步自报 ok = 假：有节点出错（异常、配置错）
        if (!c.bOk && c.eErr == AsmErr::None) {
            c.eErr = AsmErr::Config;  // 20261031 ZJH 按配置错
            for (const vision::NodeReport& nr : reply.rec.report.nodes) {      // 20261031 ZJH 找第一个出错的节点
                if (nr.status != abi::ToolStatus::Ok && nr.status != abi::ToolStatus::Skipped) {  // 20261031 ZJH 状态既不是成功也不是跳过
                    c.strErr = nr.strName + QStringLiteral("：") + nr.strErr;   // i18n: skip（节点名与原因拼接）
                    break;
                }
            }
        }
        // 20261010 ZJH 结果：按动作取对应工步的输出
        double dX = 0.0, dY = 0.0, dD = 0.0;   // 20261010 ZJH 临时
        const AsmAction eAct = c.req.eAction;   // 20261010 ZJH 动作
        if (eAct == AsmAction::Compute) {       // 20261031 ZJH 计算：轴位取运动输出，偏差取判定
            // 20261011 ZJH Q2a-T3：目标轴位 A 取运动输出，产品偏差 P 取判定（与 Q1 回复给 PLC 的口径相同：P 是换算过轴向的输出版）
            if (tripleOf(reply.scalars, trunk::kMotionOut, "axisX", "axisY", "axisD", &dX, &dY, &dD)) { c.bHasAxis = true; c.axisOut = align::Axis3{dX, dY, dD}; }
            c.bHasStageAxes = stageAxesOf(reply.scalars, trunk::kMotionOut, &c.stageAxes);   // 20261011 ZJH Q4-T4 实轴目标
            // 20261031 ZJH 产品偏差取判定工步
            if (tripleOf(reply.scalars, trunk::kJudge, "dX", "dY", "dD", &dX, &dY, &dD)) { c.bHasDev = true; c.poseDev = align::Pose{dX, dY, dD}; }
        }
        // 20261013 ZJH Q9c-T4 拾取：抓取位姿与实轴取拾取求解（同计算的口径：只算不走，PLC / 机械手拿去自己走），偏差 = 料相对示教（裁定 Q9c-R14）
        if (eAct == AsmAction::Pick) {  // 20261031 ZJH 拾取：全取拾取求解
            // 20261031 ZJH 抓取位姿
            if (tripleOf(reply.scalars, trunk::kPickSolve, "axisX", "axisY", "axisD", &dX, &dY, &dD)) { c.bHasAxis = true; c.axisOut = align::Axis3{dX, dY, dD}; }
            c.bHasStageAxes = stageAxesOf(reply.scalars, trunk::kPickSolve, &c.stageAxes);  // 20261031 ZJH 实轴目标
            // 20261031 ZJH 料相对示教的偏差
            if (tripleOf(reply.scalars, trunk::kPickSolve, "devX", "devY", "devD", &dX, &dY, &dD)) { c.bHasDev = true; c.poseDev = align::Pose{dX, dY, dD}; }
        }
        if (eAct == AsmAction::Full) {  // 20261031 ZJH 全流程：轴位取闭环
            // 20261031 ZJH 闭环最后一次的目标轴位
            if (tripleOf(reply.scalars, trunk::kLoop, "axisX", "axisY", "axisD", &dX, &dY, &dD)) { c.bHasAxis = true; c.axisOut = align::Axis3{dX, dY, dD}; }
            c.bHasStageAxes = stageAxesOf(reply.scalars, trunk::kLoop, &c.stageAxes);   // 20261011 ZJH Q4-T4 闭环最后一次的实轴目标
            c.nLoops = scalarOf(reply.scalars, trunk::kLoop, "loops").toInt();          // 20261031 ZJH 下发次数
        }
        if (eAct == AsmAction::Recheck || eAct == AsmAction::Full) {                    // 20261031 ZJH 复检或全流程：取复检的残差
            // 20261031 ZJH 残差
            if (tripleOf(reply.scalars, trunk::kRecheck, "dX", "dY", "dD", &dX, &dY, &dD)) { c.bHasDev = true; c.poseDev = align::Pose{dX, dY, dD}; }
        }
        // 20261010 ZJH 评审 C2：工位判 OK、也没有哪步自报 NG 时，再核「本动作该跑的工步都跑了」。门被改过、头节点被停用时
        // 该跑的工步会被跳过，工位照样判 OK——不核的话 PLC 会拿空结果（全零轴位）去走。主干清单按执行顺序，点名第一个没跑的
        const AssemblyDef def = m_pRuntime ? m_pRuntime->def() : AssemblyDef();   // 20261010 ZJH 主干清单的入参（20261011 ZJH Q2e 评审 S1：提到外面，下面判残差也要看可选工段）
        if (c.bOk) {  // 20261031 ZJH 工位判 OK 才再核
            for (const AsmTrunkStep& st : trunkSteps(def)) {            // 20261031 ZJH 按执行顺序逐个工步
                if (st.bGate || st.nStage == 0) continue;               // 20261010 ZJH 门与头节点不出 ok 判定，不核
                if (!st.vecActions.contains(eAct)) continue;            // 20261010 ZJH 这个动作里本来就不跑
                if (scalarOf(reply.scalars, st.strNode, "ok").isValid()) continue;   // 20261010 ZJH 跑了
                c.bOk = false;                                          // 20261010 ZJH 该跑的没跑：结果不可信
                c.eErr = AsmErr::Config;  // 20261031 ZJH 按配置错
                c.strErr = QCoreApplication::translate("AsmTriggerHub", "本动作该跑的「%1」没跑（门或头节点被改过、停用？）：结果不可信，不回 OK")  // 20261031 ZJH 点名第一个没跑的工步
                               .arg(st.strNode);
                break;   // 20261010 ZJH 点名第一个
            }
        }
        // 20261010 ZJH 计算、全流程必须给出目标轴位；复检、全流程必须给出残差——缺了同样不可信
        // 20261013 ZJH Q9c-T4 拾取同理：必须给出抓取位姿
        const bool bNeedAxis = eAct == AsmAction::Compute || eAct == AsmAction::Full || eAct == AsmAction::Pick;
        const QString strAxisNode = eAct == AsmAction::Compute ? trunk::kMotionOut : eAct == AsmAction::Pick ? trunk::kPickSolve : trunk::kLoop;   // 20261013 ZJH 点名给轴位的那一步
        if (c.bOk && bNeedAxis && !c.bHasAxis) {  // 20261031 ZJH 要轴位却没给
            c.bOk = false;                        // 20261031 ZJH 不回 OK
            c.eErr = AsmErr::Config;              // 20261031 ZJH 按配置错
            c.strErr = QCoreApplication::translate("AsmTriggerHub", "「%1」没给出目标轴位：不回 OK（PLC / 机械手不能拿空轴位去走）").arg(strAxisNode);  // 20261031 ZJH 点名给轴位的那一步
        }
        // 20261011 ZJH Q4-T4 UVW / θXY：PLC 要的是实轴——回复里没有实轴（或根数与平台不符）就不回 OK，绝不拿虚拟位姿当实轴给 PLC 去走
        if (c.bOk && bNeedAxis && def.stage.eKind != align::StageKind::Xyd
            && (!c.bHasStageAxes || c.stageAxes.nCount != align::stageAxisCount(def.stage))) {
            c.bOk = false;  // 20261031 ZJH 不回 OK
            c.eErr = AsmErr::Config;  // 20261031 ZJH 按配置错
            c.strErr = QCoreApplication::translate("AsmTriggerHub", "「%1」没给出实轴目标（运控平台（%2）要 %3 根）：不回 OK（PLC / 机械手不能拿虚拟位姿当实轴去走）")  // 20261031 ZJH 点名构型与要的根数
                           .arg(strAxisNode)
                           .arg(asmStageKindName(def.stage))   // 20261012 ZJH Q9a 构型名统一一处（机械手也点名）；评审 B-M9 句式「运控平台（构型）」
                           .arg(align::stageAxisCount(def.stage));
        }
        // 20261011 ZJH Q2e 评审 S1：全流程要残差只在生成了复检段时——没生成复检段的全流程照样能发（actionAvailable 的承诺），
        // 闭环给了轴位就算数、PLC 结果块的残差字写零；原来一律要残差，「有闭环、没复检」的工位每次全流程都回配置错（平台已经走过）
        const bool bNeedDev = eAct == AsmAction::Recheck || (eAct == AsmAction::Full && def.hasRecheck());   // 20261013 ZJH Q9c-T2 按模板问
        if (c.bOk && bNeedDev && !c.bHasDev) {  // 20261031 ZJH 要残差却没给
            c.bOk = false;                      // 20261031 ZJH 不回 OK
            c.eErr = AsmErr::Config;            // 20261031 ZJH 按配置错
            c.strErr = QCoreApplication::translate("AsmTriggerHub", "「%1」没给出残差：不回 OK").arg(trunk::kRecheck);  // 20261031 ZJH 点名复检工步
        }
        // 20261012 ZJH Q4 评审 B-3：UVW / θXY 的结果块写的是实轴——没有齐全的实轴（转不到判 NG、配置错、根数不符）时连虚拟 A 也不交给轮询器，
        // 结果块写零；否则 NG / 失败的回复会把虚拟 (x, y, D) 当 X1 / X2 / Y 写进 B+20..25（同一组字的含义随 NG 的原因变）
        if (def.stage.eKind != align::StageKind::Xyd && (!c.bHasStageAxes || c.stageAxes.nCount != align::stageAxisCount(def.stage))) {
            c.bHasStageAxes = false;        // 20261031 ZJH 不交实轴
            c.bHasAxis = false;             // 20261031 ZJH 也不交虚拟轴位
        }
        if (c.bOk) c.eErr = AsmErr::None;   // 20261010 ZJH 通过：没有错误码
        break;
    }
    case vision::RunOutcome::Aborted:       // 20261031 ZJH 被中止
        c.bOk = false;               // 20261031 ZJH 判失败
        c.eErr = AsmErr::Aborted;    // 20261010 ZJH 被中止
        c.strErr = reply.strErr;     // 20261031 ZJH 原因照运行器的
        break;
    case vision::RunOutcome::Timeout:  // 20261031 ZJH 等帧超时
    case vision::RunOutcome::Rejected:  // 20261031 ZJH 临时参数上不去被拒
        c.bOk = false;               // 20261031 ZJH 判失败
        c.eErr = AsmErr::Config;     // 20261010 ZJH 节拍帧都没等到 / 临时参数上不去：工位本身的问题
        c.strErr = reply.strErr;     // 20261031 ZJH 原因照运行器的
        break;
    }
    QList<CompletionFn> lstFns;   // 20261010 ZJH 监听者（锁外调）
    {
        QMutexLocker lock(&m_mutex);  // 20261031 ZJH 锁住更新共享状态
        c.nTsMs = QDateTime::currentMSecsSinceEpoch();   // 20261106 ZJH 现场简化 P4：记下完成时刻
        m_last = c;              // 20261010 ZJH 最近一次完成
        if (c.req.eAction == AsmAction::Calibrate) m_lastCalib = c;   // 20261106 ZJH 现场简化 P4：标定的另记一份（后面还有别的动作也看得到）
        // 20261011 ZJH Q3-T1：判定成功、带残差的复检 / 全流程进残差环（A 面看板的贴合残差散点）。判 NG 的残差不可信、计算的偏差是产品偏差，都不进
        if (c.bOk && c.bHasDev && (c.req.eAction == AsmAction::Recheck || c.req.eAction == AsmAction::Full)) {
            m_vecResiduals.push_back(c.poseDev);  // 20261031 ZJH 进残差环
            while (m_vecResiduals.size() > kResidualHistory) m_vecResiduals.removeFirst();   // 20261011 ZJH 丢最旧
        }
        m_nReqRunning = 0;       // 20261010 ZJH 没有在跑的了
        lstFns = m_mapListeners.values();  // 20261031 ZJH 拷一份监听者，锁外调
    }
    m_bBusy.store(false);   // 20261010 ZJH 先放开、再通知（监听者看到完成时，中枢已经能接下一个）
    for (const CompletionFn& fn : lstFns) {  // 20261031 ZJH 逐个通知
        if (fn) fn(c);      // 20261010 ZJH 监听者只拷数据、唤醒自己的线程
    }
}

// 20261031 ZJH 转交运行器的 requestRun
bool AsmRunnerPort::requestRun(const vision::RunRequest& req, vision::RunReplyFn fn, QString* pErr) {
    if (!m_pRunner) {  // 20261031 ZJH 没有运行器
        if (pErr) *pErr = QCoreApplication::translate("AsmTriggerHub", "没有工位运行器");  // 20261031 ZJH 说明原因
        return false;  // 20261031 ZJH 上不了膛
    }
    return m_pRunner->requestRun(req, std::move(fn), pErr);   // 20261010 ZJH 原样转
}

// 20261031 ZJH 转交运行器的中止
void AsmRunnerPort::abortRequest(quint64 nReqId) {
    if (m_pRunner) m_pRunner->abortRequest(nReqId);   // 20261010 ZJH 原样转
}

}   // namespace quartz::assembly
