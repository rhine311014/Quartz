// 20261011 ZJH Q2c-T8：模板制作页控制器。一条条目的生命周期见 TemplatePageController.h
#include "TemplatePageController.h"
#include "CavitySession.h"   // 20261111 ZJH S2：模板页的穴位会话（构造里建、reset / 撤销 / 选中时通知它）
#include "TemplateErase.h"   // 20261026 ZJH P2-t5：点选擦边
#include "TemplateExtras.h"   // 20261111 ZJH S3：模板页的「更多」会话（构造里建）
#include "TemplateBundle.h"   // 20261111 ZJH S3 修：BundleContent（装包进草稿）
#include "TemplateOrigin.h"  // 20261106 ZJH 现场简化 P2：定位点放到图形中心
#include "Station.h"         // 20261106 ZJH 现场简化 P2：assemblyOwnerOf（位置工位首训自动居中）
#include "TemplateArtifacts.h"   // 20261026 ZJH P2-t1：训练摘要主干名与读取（stripLastExtension / readModelJsonOf）

#include "ScopedAuditActor.h"   // 20261011 ZJH Q2c 评审 F14：版本与审计记点「训练」的人

#include "Audit.h"            // foundation::Audit
#include "Logger.h"           // 20261112 ZJH S3d：QZ_LOGW（删除时清单属主对不上记一行）
#include "PathExpand.h"       // abi::expandEnv
#include "RecipeDoc.h"        // vision::assetPrefixOf
#include "Solution.h"
#include "TemplateAccess.h"   // 条目读写、评估覆盖、多模板增删
#include "TemplateConvert.h"  // 20261112 ZJH 走查 D：单模板转清单写法时版本清单跟着走（addTemplate）与版本行的时期小标
#include "TemplateEval.h"     // TemplateBacktestJob / EvalTarget / BacktestRequest
#include "TemplateList.h"     // parseTemplates / keyTemplates
#include "ToolRegistry.h"
#include "TreeNoFollow.h"     // 20261031 ZJH 审核 P3e：析构删离线评估临时目录不钻联接点（removeTreeNoFollow，00工程底座）
#include "UndoSession.h"      // 20261025 ZJH P2-b4b：方案会话的撤销栈
#include "BaseTransform.h"    // 20261110 ZJH Mark 工具链走查：abi::homFromTuple / radiusScaleOfBase
#include "NodeRefs.h"         // 20261110 ZJH vision::followsBase
#include "RoiBase.h"          // 20261110 ZJH vision::roiFromBase / roiToBase
#include "AsmTrunk.h"         // 20261105 ZJH P6-2 assembly::asmLocatorOutputs：几何定位读哪几个键（与对位端口同一张表）

#include <QCoreApplication>   // 文字翻译
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <cmath>   // 20261026 ZJH P2-t5：std::lround
#include <QJsonArray>      // 20261102 ZJH 节点附加键 tplAuto 的标志表
#include <QPointer>    // 20261025 ZJH P2-b4b：撤销命令里认本类还在不在
#include <QScopeGuard>  // 20261112 ZJH P1b：train() 提前返回时补压延迟登记的草稿步（qScopeGuard）
#include <algorithm>   // std::max
#include <chrono>      // 20261015 ZJH Q12c-T5 用例：写候选前按片睡
#include <mutex>       // 20261015 ZJH Q12c-T5 写候选的共用状态
#include <stdexcept>   // 20261015 ZJH Q12c-T5 用例：写候选抛异常
#include <thread>      // 20261015 ZJH Q12c-T5 std::this_thread::sleep_for

namespace quartz::ui {

namespace {

const TemplateDraft s_emptyDraft;   // 20261011 ZJH 没有草稿时交回的空草稿

// 20261011 ZJH recipes 下的相对路径 → 绝对路径
QString absUnder(const QString& strRecipesDir, const QString& strRel) {
    const QString s = abi::expandEnv(strRel);  // 20261031 ZJH 先展开路径里的环境变量
    return QDir::isAbsolutePath(s) ? s : QDir(strRecipesDir).filePath(s);  // 20261031 ZJH 已是绝对路径就原样，否则接在 recipes 目录下
}
// 20261011 ZJH 读一张图（失败交回未初始化的图）
HalconCpp::HImage readImageFile(const QString& strAbs) {
    HalconCpp::HImage img;  // 20261031 ZJH 交回的图，缺省未初始化
    if (strAbs.isEmpty() || !QFile::exists(strAbs)) return img;  // 20261031 ZJH 路径空或文件不在：交回未初始化的图
    try {                   // 20261031 ZJH 读图可能抛 HALCON 异常
        img.ReadImage(strAbs.toStdString().c_str());             // 20261031 ZJH 按路径读图
    } catch (HalconCpp::HException&) {  // 20261031 ZJH 读不出
        img = HalconCpp::HImage();   // 20261011 ZJH 读坏了：当没有
    }
    return img;                      // 20261031 ZJH 交回读到的图
}
// 20261011 ZJH 版本表里的时刻
QString fmtTime(qint64 nMs) { return QDateTime::fromMSecsSinceEpoch(nMs).toString(QStringLiteral("MM-dd HH:mm")); }
// 20261011 ZJH Q2c-T10 区域面积（未初始化 / 算不出当 0 = 空区域）——掩模与负区域会话完成时用它判「清空」
Hlong regionAreaOf(const HalconCpp::HRegion& ho) {
    double dR = 0.0, dC = 0.0;  // 20261031 ZJH 面积中心的行列，这里只要面积
    try {                       // 20261031 ZJH 求面积可能抛 HALCON 异常
        return ho.IsInitialized() ? ho.AreaCenter(&dR, &dC) : 0;  // 20261031 ZJH 未初始化当 0，否则交回面积
    } catch (HalconCpp::HException&) {  // 20261031 ZJH 算不出
        return 0;               // 20261031 ZJH 当空区域
    }
}
// 20261104 ZJH P5-6 两个区域一模一样（对称差为空；都没有也算一样）
bool sameRegionAs(const HalconCpp::HRegion& a, bool bHaveA, const HalconCpp::HRegion& b, bool bHaveB) {
    const bool bA = bHaveA && regionAreaOf(a) > 0;   // 20261104 ZJH a 有内容
    const bool bB = bHaveB && regionAreaOf(b) > 0;   // 20261104 ZJH b 有内容
    if (bA != bB) return false;                      // 20261104 ZJH 一个有一个没有
    if (!bA) return true;                            // 20261104 ZJH 都没有
    try {
        return regionAreaOf(a.Union1().SymmDifference(b.Union1())) <= 0;   // 20261104 ZJH 对称差为空
    } catch (HalconCpp::HException&) {               // 20261104 ZJH 算不出：按不一样（宁可多记一步）
        return false;
    }
}
// 20261011 ZJH Q2c-T10 读 recipes 下的区域文件（路径空 / 文件不在 / 读坏都交回假）
bool readRegionRel(const QString& strRecipesDir, const QString& strRel, HalconCpp::HRegion* pOut) {
    if (strRel.isEmpty()) return false;  // 20261031 ZJH 路径空：没有
    const QString strAbs = absUnder(strRecipesDir, strRel);  // 20261031 ZJH 换成绝对路径
    if (!QFile::exists(strAbs)) return false;                // 20261031 ZJH 文件不在：没有
    try {  // 20261031 ZJH 读区域可能抛 HALCON 异常
        HalconCpp::HRegion r;  // 20261031 ZJH 读出的区域
        r.ReadRegion(strAbs.toStdString().c_str());          // 20261031 ZJH 按路径读区域
        if (pOut) *pOut = r;   // 20261031 ZJH 调用方要就交回
        return true;           // 20261031 ZJH 读到了
    } catch (HalconCpp::HException&) {                       // 20261031 ZJH 读坏了
        return false;   // 20261011 ZJH 读坏了：当没有
    }
}
// 20261111 ZJH 评审 S2：节点查找个数 ≠ 1 时评估要收几个实例。nNum > 0 取要的个数；0（= 全部）取该工具「查找个数」规格的上界（形状 / 形变 100、灰度 1000），
// 规格里取不到上界再退 100
int collectCountFor(const vision::ToolRegistry& registry, const QString& strToolType, int nNum) {
    if (nNum > 0) return nNum;   // 20261111 ZJH 要几个收几个
    int nCap = 100;              // 20261111 ZJH 规格取不到上界时的退路
    for (const abi::ParamSpec& s : registry.paramSpecs(strToolType)) {   // 20261111 ZJH 逐条找「查找个数」规格
        if (s.strKey != QLatin1String("numMatches")) continue;           // 20261111 ZJH 不是它
        bool bOk = false;                                                // 20261111 ZJH 上界转数成没成
        const int nMax = s.varMax.toInt(&bOk);                           // 20261111 ZJH 规格上界（无效 = 不限）
        if (bOk && nMax > 0) nCap = nMax;                                // 20261111 ZJH 有上界就取上界
        break;                                                           // 20261111 ZJH 找到了就不再看
    }
    return nCap;   // 20261111 ZJH 「全部」的收集上限
}
// 20261111 ZJH 评审 S5：节点要找多个（nNum ≠ 1）且这次跑成了：把各实例里过门限的收进 vecFound（含最高那个；已按分数从高到低）；其余情况清空。
// 最新那次评估与涂抹预览那次评估共用这一个口径
void fillFoundInstances(EvalOutcome* pOut, int nNum, double dThreshold) {
    pOut->vecFound.clear();                      // 20261111 ZJH 先清（只找 1 个时一直为空）
    if (nNum == 1 || !pOut->bRan) return;        // 20261111 ZJH 只找 1 个 / 没跑成：不收
    for (const EvalOutcome::Instance& in : pOut->vecInstances) {   // 20261111 ZJH 逐个实例（已按分数从高到低）
        if (in.dScore >= dThreshold) pOut->vecFound.push_back(in);   // 20261111 ZJH 过门限的收下
    }
}

}   // namespace

// 20261015 ZJH Q12c-T5 一次写候选：界面线程与 IO 线程共用。规则——谁后到谁删候选文件：
//   IO 线程写完：锁内看见已作废 → 自己删；没作废 → 记下结果、标写完（文件归界面线程管）；
//   界面线程作废（停止 / 换方案 / 析构）：锁内标已作废；看见已写完且写成 → 当场删。两边都在锁里定，一个不留、不删两遍
struct TemplatePageController::CandidateWrite {
    std::mutex mtx;                    // 护下面全部
    bool bDiscarded = false;           // 已作废
    bool bDone = false;                // IO 线程已交结果（写成或没写成）
    bool bOk = false;                  // 写成没有
    CandidateBuild build;              // 写出的候选
    QString strErr;                    // 没写成的原因
    QHash<QString, QString> hashMd5;   // 预算的指纹（相对路径 → MD5）
};

// 20261031 ZJH 构造：绑定方案与注册表、接上服务、起 IO 线程，有评估器工厂就建回测作业并接上它的信号
TemplatePageController::TemplatePageController(vision::Solution& solution, const vision::ToolRegistry& registry, TemplatePageHooks hooks, QObject* pParent)
    : QObject(pParent), m_solution(solution), m_registry(registry), m_hooks(std::move(hooks)), m_io(QStringLiteral("TemplatePage")) {
    if (m_hooks.fnMakeEvaluator) {  // 20261031 ZJH 组合根给了评估器工厂
        std::unique_ptr<ITemplateEvaluator> pEval = m_hooks.fnMakeEvaluator();   // 20261011 ZJH 评估器（作业线程上用）
        if (pEval) m_pJob = std::make_unique<TemplateBacktestJob>(std::move(pEval));  // 20261031 ZJH 建得出评估器才建回测作业
    }
    // 20261026 ZJH P2-t4：改了马上重训的防抖（单发；到点忙着就再等一会）
    m_retrainTimer.setSingleShot(true);
    connect(&m_retrainTimer, &QTimer::timeout, this, &TemplatePageController::onRetrainTimer);  // 20261031 ZJH 防抖到点：看要不要重训
    // 20261104 ZJH P5-6b 评审：上次异常退出（被杀、断电）留下的涂抹预览临时文件——后台清掉 10 分钟前的（本进程刚写的不碰）
    if (!m_hooks.strRecipesDir.isEmpty()) {
        const QString strRecipes = m_hooks.strRecipesDir;
        m_io.post([strRecipes](const std::atomic_bool&) -> BackgroundIo::Done {
            sweepStalePreviewFiles(strRecipes, 10 * 60 * 1000);
            return BackgroundIo::Done();
        });
    }
    // 20261104 ZJH P5-6b 涂抹段：预览防抖、停手正式训（都单发）
    m_previewTimer.setSingleShot(true);
    connect(&m_previewTimer, &QTimer::timeout, this, &TemplatePageController::onPreviewTimer);
    m_commitTimer.setSingleShot(true);
    connect(&m_commitTimer, &QTimer::timeout, this, &TemplatePageController::onCommitTimer);
    if (m_pJob) {  // 20261031 ZJH 有回测作业才接它的信号
        // 20261031 ZJH 回测回来：判、生效或丢弃
        connect(m_pJob.get(), &TemplateBacktestJob::backtestFinished, this, &TemplatePageController::onBacktestFinished);
        // 20261031 ZJH 评估回来：画图或写回撤回
        connect(m_pJob.get(), &TemplateBacktestJob::evalFinished, this, &TemplatePageController::onEvalFinished);
        // 20261031 ZJH 回测进度：记下、转发给页面并刷新状态行
        connect(m_pJob.get(), &TemplateBacktestJob::progress, this, [this](int nDone, int nTotal) {
            m_nProgressDone = nDone;  // 20261031 ZJH 记下已做张数
            m_nProgressTotal = nTotal;  // 20261031 ZJH 记下总张数
            emit progress(nDone, nTotal);  // 20261031 ZJH 转发进度
            emit changed();                // 20261031 ZJH 状态行带进度刷新
        });
    }
    m_pCavity = std::make_unique<CavitySession>(this);   // 20261111 ZJH S2：穴位会话（页面的「穴位」区背后；本控制器持有）
    m_pExtras = std::make_unique<TemplateExtras>(this);  // 20261111 ZJH S3：「更多」会话（模板包 / 标准形状 / 体检 / 自动建议 / 金字塔层；本控制器持有）
}

// 20261031 ZJH 析构：作废在写的候选、停 IO 线程与回测作业，删掉没生效的候选与离线评估的临时模型
TemplatePageController::~TemplatePageController() {
    // 20261015 ZJH Q12c-T5 还在写候选：作废（已写完的当场删，没写完的由 IO 线程写完后自己删），再限时停 IO 线程（之后的收尾一律不跑）
    if (m_pending.bActive && m_pending.pWrite) discardWrite(m_pending.pWrite);
    if (m_pPreviewWrite) discardWrite(m_pPreviewWrite);   // 20261104 ZJH P5-6b 在写的预览候选：同样作废
    m_io.shutdown();  // 20261031 ZJH 限时停 IO 线程，之后的收尾一律不跑
    // 20261011 ZJH 先停作业（析构里等线程收尾），在途候选的文件删掉（没生效的东西不留在盘上）
    if (m_pJob) m_pJob->stop();
    m_pJob.reset();  // 20261031 ZJH 析构作业，等它的线程收尾
    if (m_pending.bActive) discardCandidate(m_pending.build, m_hooks.strRecipesDir);  // 20261031 ZJH 在途训练的候选文件删掉
    // 20261104 ZJH P5-6b 预览的临时候选：画着的、排着的、在评的（作业已停，没人再读它们）一并删；在写的上面停 IO 前作废过了
    discardCandidate(m_previewBuild, m_hooks.strRecipesDir);
    discardCandidate(m_queuedPreviewBuild, m_hooks.strRecipesDir);
    discardCandidate(m_previewEvalBuild, m_hooks.strRecipesDir);
    // 20261031 ZJH 审核 P3e：改用 removeTreeNoFollow——临时目录在系统临时目录下，里面若有联接点，QDir::removeRecursively 会钻进去删到别处
    foundation::removeTreeNoFollow(templateEvalTempDir());   // 20261011 ZJH Q2c 评审 F6：离线评估的临时模型（作业已停）
}

// ---------------------------------------------------------------- 清单与选中

void TemplatePageController::refresh() {
    m_list = templateEntries(m_solution, m_registry);  // 20261102 ZJH 按方案重列模板清单
    if (!m_strStationFilter.isEmpty()) {   // 20261011 ZJH Q3-T6 现场改模板：只留这个工位的条目
        const QString strKeep = m_strStationFilter;                // 20261031 ZJH 要保留的工位名
        // 20261106 ZJH 现场简化 P3（用户 11-06：双位置做完一个又要回去选另一个）：这个工位是装配的位置工位时，同一装配工位的位置一起留——
        // 组键取这个工位条目的分组键；它自己没有条目（给的就是装配工位名）就按组键 = 它本身认
        QString strGroup = strKeep;                                // 20261106 ZJH 要保留的组
        for (const TemplateEntry& e : m_list.vecEntries) {
            if (e.strStation == strKeep) {                         // 20261106 ZJH 这个工位的条目：认它的组
                strGroup = e.strGroupKey;
                break;
            }
        }
        // 20261031 ZJH 删掉别的工位的条目（20261106 ZJH 同组的位置留着）
        m_list.vecEntries.erase(std::remove_if(m_list.vecEntries.begin(), m_list.vecEntries.end(),
                                               [&strKeep, &strGroup](const TemplateEntry& e) { return e.strStation != strKeep && e.strGroupKey != strGroup; }),
                                m_list.vecEntries.end());
    }
    m_mapOnline.clear();  // 20261031 ZJH 各条目线上版本号重算
    for (const TemplateEntry& e : m_list.vecEntries) {      // 20261031 ZJH 逐条读版本库
        if (e.eKind != TrainKind::Template) continue;  // 20261102 ZJH 训练集与交付包没有版本
        const vision::TemplateVersionStore st = store(e);   // 20261026 ZJH P2-f2a：按条目的前缀
        QVector<vision::TemplateVersion> vec;               // 20261031 ZJH 读出的版本表
        QJsonObject last;  // 20261031 ZJH 读出的最近一次回测
        QString strErr;    // 20261031 ZJH 读不出的原因，这里不报
        if (st.load(e.strStation, e.fileKey(), &vec, &last, &strErr, e.key())) {   // 20261029 ZJH 全仓审核 A1-6：带条目键，撞名的清单不当自己的
            // 20261031 ZJH 与当前建模键比出线上版本号
            m_mapOnline.insert(e.key(), vision::onlineVersion(vec, readEntryModel(m_solution, m_registry, e)));
            // 20261011 ZJH Q2c 评审 F23：最近一次回测没过（停止不算）——清单状态字「回测未过」
            if (!last.isEmpty() && !last.value(QStringLiteral("pass")).toBool() && !last.value(QStringLiteral("stopped")).toBool()) {
                m_setBacktestFailed.insert(e.key());  // 20261031 ZJH 记成回测未过
            } else {  // 20261031 ZJH 没回测过、过了或停止
                m_setBacktestFailed.remove(e.key());  // 20261031 ZJH 不算回测未过
            }
        }
    }
    if (!m_strSelected.isEmpty() && !current()) m_strSelected.clear();   // 20261102 ZJH 选中的那条没了（删了模板 / 节点）
    if (!m_strSelected.isEmpty()) loadSelection();                       // 20261031 ZJH 选中的还在：重读它的线上状态
    if (m_pCavity) m_pCavity->onSelectionLoaded();                       // 20261111 ZJH S2：选中的没了 / 换了：穴位会话清旧的核对与提示
    emit changed();  // 20261031 ZJH 通知页面刷新
}

// 20261031 ZJH 换方案：方案代号加一，在途与排着的训练撤回一律作废，草稿与图清空，重列
void TemplatePageController::reset() {
    // 20261011 ZJH Q2c 评审 F1：方案代号加一。换型时界面线程被「停机 → 读 → 装配 → 起线」占着好几秒，作业线程照跑：
    // 回测 / 撤回的结果可能在 reset 之后才派发，那时停止标志也救不了（最后一张跑完才收到停止）。回来时代号对不上 = 上一份方案的结果，作废
    ++m_nGeneration;
    dropGenDefer();   // 20261112 ZJH P1b：换方案——延迟登记的草稿步丢弃（草稿与撤销栈都跟着清，不补压）
    m_bShiftConfirmed = false;   // 20261112 ZJH P1b B3：换方案——上一份方案的平移结论作废
    ++m_nEvalToken;   // 20261011 ZJH 在途的评估（当前图 / 撤回那次）回来一律丢
    bool bTrainEnded = false;   // 20261011 ZJH 这里就把一次训练收了尾（排着的那种）
    if (m_pending.bActive && m_pending.pWrite) {   // 20261015 ZJH Q12c-T5 还在写候选：作废（文件由后到的一方删），这次训练就此收尾
        discardWrite(m_pending.pWrite);            // 20261031 ZJH 作废在写的候选
        m_pending = Pending();                     // 20261031 ZJH 在途训练清掉
        bTrainEnded = true;                        // 20261031 ZJH 记下训练就此收尾
    }
    if (m_pQueuedBacktest) {   // 20261011 ZJH 排着还没开跑的回测：直接作废、删候选
        m_pQueuedBacktest.reset();                 // 20261031 ZJH 丢掉排着的回测
        discardCandidate(m_pending.build, m_hooks.strRecipesDir);  // 20261031 ZJH 删掉它的候选
        m_pending = Pending();                     // 20261031 ZJH 在途训练清掉
        bTrainEnded = true;                        // 20261031 ZJH 记下训练就此收尾
    }
    if (m_pending.bActive && m_pJob) m_pJob->stop();   // 20261011 ZJH 在途回测：让它尽快收手；回来时代号对不上，只删候选
    const bool bRevertEnded = m_revert.bActive;          // 20261011 ZJH 在途 / 排着的撤回：作废（回来的请求号已对不上）
    m_pQueuedRevert.reset();  // 20261031 ZJH 丢掉排着的撤回评估
    m_revert = PendingRevert();                        // 20261031 ZJH 在途撤回清掉
    m_nRevertToken = 0;       // 20261031 ZJH 撤回请求号清掉
    m_bEvalPending = false;   // 20261031 ZJH 欠着的评估不补了
    // 20261104 ZJH P5-6b 涂抹段：换了方案，预览收掉、段作废（不正式训：草稿随下面一起清了）
    m_commitTimer.stop();
    discardPreview();
    m_bMaskSession = false;
    m_strSessionKey.clear();
    m_bSessionUncommitted = false;
    m_bPreviewShown = false;
    m_mapDraft.clear();       // 20261031 ZJH 草稿全清
    m_strSelected.clear();    // 20261031 ZJH 清掉选中
    m_hoImage = HalconCpp::HImage();  // 20261031 ZJH 清掉当前图
    m_strImageLabel.clear();          // 20261031 ZJH 清掉图的说法
    m_strImageFile.clear();           // 20261031 ZJH 清掉图的来源文件
    m_strBrowseFile.clear();          // 20261101 ZJH P1-2：清掉眼前这张来自的文件
    m_strLocalFile.clear();           // 20261101 ZJH P1-2：换了方案，上一份方案选的本地文件不再沿用
    m_hoGenerated = HalconCpp::HImage();   // 20261111 ZJH S3：标准形状合成的那张也不再沿用
    m_strGeneratedLabel.clear();
    m_strGeneratedNote.clear();
    ++m_nImageSerial;                 // 20261111 ZJH S3：图换了（清掉）：体检缓存作废
    m_lastEval = EvalOutcome();       // 20261031 ZJH 清掉评估结果
    if (m_pCavity) m_pCavity->onSolutionReset();   // 20261111 ZJH S2：穴位会话在途的结果作废、核对与提示清空（按旧方案算的）
    refresh();              // 20261031 ZJH 按新方案重列清单
    emit solutionReset();   // 20261011 ZJH 页面收掉图上编辑（掩模会话、手柄）
    emit imageReady();      // 20261011 ZJH 页面清掉旧图（Q2c 评审 B-m10）
    if (bTrainEnded) {      // 20261031 ZJH 这里收了训练的尾
        // 20261031 ZJH 警示级提示：换了方案，训练作废
        emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "换了方案，这次训练作废"), 2);
        emit trainFinished(false);  // 20261031 ZJH 通知页面与宿主：训练结束、没生效
    }
    if (bRevertEnded) {             // 20261031 ZJH 撤回被作废
        // 20261031 ZJH 警示级提示：换了方案，撤回作废
        emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "换了方案，这次撤回作废"), 2);
        emit revertFinished(false);  // 20261031 ZJH 通知页面与宿主：撤回结束、没成
    }
}

// 20261031 ZJH 选中一条：读线上状态，按有没有训练图定缺省图像来源，取图并评估，键不在返回假
bool TemplatePageController::select(const QString& strKey) {
    const TemplateEntry* pFound = nullptr;  // 20261031 ZJH 找到的条目
    for (const TemplateEntry& e : m_list.vecEntries) {  // 20261031 ZJH 在清单里找这个键
        if (e.key() == strKey) pFound = &e;             // 20261031 ZJH 找到就记下
    }
    if (!pFound) return false;  // 20261031 ZJH 键不在清单里
    if (strKey != m_strSelected) m_strLocatorRoi.clear();   // 20261105 ZJH P6-2 换了条目：几何定位改的框回第一个
    if (strKey != m_strSelected) m_lstLocBase.clear();      // 20261110 ZJH Mark 工具链走查：换了条目，上一条的基准不作数（等这一条的评估带回）
    const bool bSwitched = strKey != m_strSelected;         // 20261111 ZJH S3c：这次是不是换了条目
    if (strKey != m_strSelected) {                          // 20261111 ZJH S3：换了条目，上一条合成的标准形状图不属于这一条
        m_hoGenerated = HalconCpp::HImage();
        m_strGeneratedLabel.clear();
        m_strGeneratedNote.clear();
    }
    m_strSelected = strKey;     // 20261031 ZJH 记下选中的键
    if (bSwitched) emit entrySwitched();   // 20261111 ZJH S3c：换了条目：「更多」区装包留下的警告作废
    loadSelection();            // 20261031 ZJH 读它的线上参数、版本与回测
    // 20261011 ZJH 缺省图像来源：有训练图看训练图，没有看当前帧
    const QString strRef = m_onlineModel.value(QStringLiteral("refImage")).toString();
    const bool bHasRef = !strRef.isEmpty() && QFile::exists(absUnder(m_hooks.strRecipesDir, strRef));   // 20261103 ZJH 训练图文件在不在（缺省来源与退回都看它）
    m_eSource = bHasRef ? TplImageSource::Train : TplImageSource::Current;  // 20261031 ZJH 训练图文件在就看训练图，否则看当前帧
    if (m_bCurrentFrameOnly) m_eSource = TplImageSource::Current;   // 20261011 ZJH Q3-T6 现场改模板：一律当前帧
    // 20261103 ZJH U4：工作台上就地做——先看工位钉住的调机图（同卡尺那些工具看的是同一张）；取不到调机图再退回训练图
    if (m_bPreferSetup && !m_bCurrentFrameOnly && m_hooks.fnSetupImage) m_eSource = TplImageSource::Current;
    loadImage();  // 20261031 ZJH 按来源取图并评估
    if (m_bPreferSetup && !m_bCurrentFrameOnly && m_eSource == TplImageSource::Current && !m_hoImage.IsInitialized() && bHasRef) {
        m_eSource = TplImageSource::Train;   // 20261103 ZJH 工位还没有调机图：看训练图（不给一张空图）
        loadImage();                         // 20261103 ZJH 重取并评估
    }
    if (m_pCavity) m_pCavity->onSelectionLoaded();   // 20261111 ZJH S2：换了条目：穴位会话清旧的核对与提示，有穴位就自动核对一遍
    emit changed();  // 20261031 ZJH 通知页面刷新
    // 20261111 ZJH S3 修（评审 S7②，窗口的 checkReferenceImage 诊断）：参考图路径填着而文件不在——看图悄悄退回了当前帧，说一句免得人以为没训练过（放在 changed 之后：页面在 changed 里会清上一条提示）
    if (!strRef.isEmpty() && !bHasRef) {
        emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "参考图文件不在：%1——先看当前帧；重新框一次并训练即可重建").arg(absUnder(m_hooks.strRecipesDir, strRef)), 2);
    }
    return true;     // 20261031 ZJH 选中了
}

// 20261103 ZJH U4：开关「选中时先看调机图」——只记开关，下一次选中时生效（评审 5：当场换图会对上一条白取一轮图、白跑一轮匹配，宿主紧接着就选新的那条）
void TemplatePageController::setPreferSetupImage(bool bOn) {
    m_bPreferSetup = bOn;   // 20261103 ZJH 记下开关
}

// 20261103 ZJH 眼前这张能不能拿来自动重训：训练图（P2-t4 原样），或工位钉住的调机图（U4：模板就在这张固定的图上做；
// 评审 S1 防的是拿一张会变的当前帧 / NG 图换掉训练图，钉住的调机图不会变）
bool TemplatePageController::liveRetrainImageOk() const {
    // 20261112 ZJH S3d（评审建议 1）：草稿按「合成 / 装入的图」做的、眼前已不是那张图：train() 会拒绝，自动重训就别排了（不然每一跳防抖都弹一次拒绝提示）
    const TemplateDraft& dNow = draft();   // 20261112 ZJH 选中条目的草稿
    if (dNow.dirty() && dNow.bFromGenerated && m_eSource != TplImageSource::Generated) return false;
    return m_eSource == TplImageSource::Train || (m_eSource == TplImageSource::Current && m_bCurrentPinned);
}

// 20261031 ZJH 选中的那条，没有给空
const TemplateEntry* TemplatePageController::current() const {
    if (m_strSelected.isEmpty()) return nullptr;  // 20261031 ZJH 没选中
    for (const TemplateEntry& e : m_list.vecEntries) {  // 20261031 ZJH 在清单里找选中键
        if (e.key() == m_strSelected) return &e;        // 20261031 ZJH 找到
    }
    return nullptr;  // 20261031 ZJH 选中键已不在清单里
}

// 20261031 ZJH 按最近一次回测更新选中条目的「回测未过」标记
void TemplatePageController::loadSelectionFailedMark() {
    // 20261011 ZJH Q2c 评审 F23：选中那条的「回测未过」跟着最近一次回测走
    if (m_strSelected.isEmpty()) return;
    if (!m_lastBacktest.isEmpty() && !m_lastBacktest.value(QStringLiteral("pass")).toBool() && !m_lastBacktest.value(QStringLiteral("stopped")).toBool()) {  // 20261031 ZJH 有回测、没过、又不是停止
        m_setBacktestFailed.insert(m_strSelected);  // 20261031 ZJH 记成回测未过
    } else {  // 20261031 ZJH 没回测过、过了或停止
        m_setBacktestFailed.remove(m_strSelected);  // 20261031 ZJH 不算回测未过
    }
}

// 20261031 ZJH 读选中条目的线上建模键、版本表、最近一次回测与线上版本号
void TemplatePageController::loadSelection() {
    const TemplateEntry* pE = current();  // 20261031 ZJH 选中的条目
    m_onlineModel.clear();                // 20261031 ZJH 先清线上建模键
    m_vecVersions.clear();                // 20261031 ZJH 清版本表
    m_lastBacktest = QJsonObject();       // 20261031 ZJH 清最近一次回测
    m_nOnline = 0;                        // 20261031 ZJH 线上版本号归零
    if (!pE) return;                      // 20261031 ZJH 没选中：都空着
    if (pE->eKind == TrainKind::Locator) {   // 20261105 ZJH P6-2 几何定位：没有版本，线上值 = 框与现场键（图上画框、右栏编辑器读它）
        m_onlineModel = readEntryLive(m_solution, m_registry, *pE);
        return;
    }
    if (pE->eKind != TrainKind::Template) return;   // 20261102 ZJH 训练集 / 交付包：没有版本
    m_onlineModel = readEntryModel(m_solution, m_registry, *pE);                      // 20261031 ZJH 读方案此刻的建模键
    QString strErr;                       // 20261031 ZJH 读不出版本库的原因
    // 20261029 ZJH 全仓审核 A1-6：带条目键读——撞名的清单（记的是别的节点）不列出来、不给撤回，红字说原因
    if (!store(*pE).load(pE->strStation, pE->fileKey(), &m_vecVersions, &m_lastBacktest, &strErr, pE->key())) emit message(strErr, 3);
    m_nOnline = vision::onlineVersion(m_vecVersions, m_onlineModel);  // 20261031 ZJH 与建模键比出线上版本号
    m_mapOnline.insert(pE->key(), m_nOnline);  // 20261031 ZJH 清单状态字跟上
    loadSelectionFailedMark();   // 20261011 ZJH Q2c 评审 F23
    // 20261026 ZJH P2-t3 评审 I5：有没有最近的生产图——选条目 / 重列时问一次（告警用；原来每次重建右栏开两次记录库）
    m_nRecentCount = m_hooks.fnRecentImages ? static_cast<int>(m_hooks.fnRecentImages(pE->strStation, 1, false).lstPaths.size()) : 0;
}

// 20261031 ZJH 清单行右侧的状态字：训练中、撤回中、已改未训练、回测未过、未训练、vN 或未登记
QString TemplatePageController::pillOf(const QString& strKey) const {
    // 20261031 ZJH 这条在训练：训练中
    if (m_pending.bActive && m_pending.entry.key() == strKey) return QCoreApplication::translate("quartz::ui::TemplatePageController", "训练中");
    // 20261031 ZJH 这条在撤回：撤回中
    if (m_revert.bActive && m_revert.entry.key() == strKey) return QCoreApplication::translate("quartz::ui::TemplatePageController", "撤回中");
    const TemplateEntry* pE = nullptr;  // 20261031 ZJH 键对应的条目
    for (const TemplateEntry& e : m_list.vecEntries) {  // 20261031 ZJH 在清单里找
        if (e.key() == strKey) pE = &e;                 // 20261031 ZJH 找到就记下
    }
    if (!pE) return QString();  // 20261031 ZJH 不在清单里：不写
    // 20261031 ZJH 训练集类
    if (pE->eKind == TrainKind::Counter) return QCoreApplication::translate("quartz::ui::TemplatePageController", "训练集");
    // 20261031 ZJH 交付包类
    if (pE->eKind == TrainKind::Package) return QCoreApplication::translate("quartz::ui::TemplatePageController", "交付包");
    // 20261105 ZJH P6-2 几何定位
    if (pE->eKind == TrainKind::Locator) return QCoreApplication::translate("quartz::ui::TemplatePageController", "不用训练");
    const auto it = m_mapDraft.constFind(strKey);  // 20261031 ZJH 这条的草稿
    if (it != m_mapDraft.cend() && it->dirty()) {  // 20261031 ZJH 有草稿且有改动
        // 20261011 ZJH Q2c 评审 F23（规格 §7）：草稿还在、上次回测没过——「回测未过」
        if (m_setBacktestFailed.contains(strKey)) return QCoreApplication::translate("quartz::ui::TemplatePageController", "回测未过");
        // 20261031 ZJH 草稿有改动：已改未训练
        return QCoreApplication::translate("quartz::ui::TemplatePageController", "已改未训练");
    }
    // 20261031 ZJH 选中的用已读的线上建模键，别的现读
    const QVariantMap model = strKey == m_strSelected ? m_onlineModel : readEntryModel(m_solution, m_registry, *pE);
    // 20261031 ZJH 没训练过
    if (!isTrained(model)) return QCoreApplication::translate("quartz::ui::TemplatePageController", "未训练");
    const int nOnline = m_mapOnline.value(strKey, 0);  // 20261031 ZJH 这条的线上版本号
    // 20261031 ZJH 有版本号写 vN，否则未登记
    return nOnline > 0 ? QStringLiteral("v%1").arg(nOnline) : QCoreApplication::translate("quartz::ui::TemplatePageController", "未登记");
}

// ---------------------------------------------------------------- 图像

void TemplatePageController::setImageSource(TplImageSource eSource) {
    m_eSource = m_bCurrentFrameOnly ? TplImageSource::Current : eSource;   // 20261011 ZJH Q3-T6 现场改模板：换来源不理（固定当前帧）
    loadImage();  // 20261031 ZJH 按新来源取图并评估
    emit changed();  // 20261031 ZJH 通知页面刷新
}

// 20261101 ZJH P1-2：「从文件打开…」——起始目录 = 图像源的文件夹 / 图片所在目录（相机来源退回上次本地文件的目录），选好按本地文件看
bool TemplatePageController::openImageFile() {
    if (m_bCurrentFrameOnly) {   // 20261101 ZJH 现场改模板：图像固定当前帧（页面上这颗按钮也灰着）
        // 20261101 ZJH 警示级提示：说为什么不行
        emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "现场改模板只用当前帧，不从文件打开"), 2);
        return false;            // 20261101 ZJH 不弹框
    }
    const TemplateEntry* pE = current();   // 20261101 ZJH 选中的条目
    if (!pE) return false;                 // 20261101 ZJH 没选中：没有图可换
    if (!m_hooks.fnPickImageFile) {        // 20261101 ZJH 宿主没接选文件（无头 / 老用例）
        // 20261101 ZJH 错误级提示：如实说做不了
        emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "这里没法选文件（宿主没接选文件框）"), 3);
        return false;                      // 20261101 ZJH 做不了
    }
    const QString strStation = pE->strStation;                  // 20261101 ZJH 先拷下工位名（选文件框开着时可能重列清单，指针会失效）
    const vision::StationDef* pDef = m_solution.station(strStation);   // 20261101 ZJH 条目所在工位
    QString strStart = pDef ? sourceImageDir(*pDef) : QString();       // 20261101 ZJH 图像源的文件夹 / 图片所在目录
    if (strStart.isEmpty() && !m_strLocalFile.isEmpty()) strStart = QFileInfo(m_strLocalFile).absolutePath();   // 20261101 ZJH 相机来源：上次本地文件的目录
    const QString strPick = m_hooks.fnPickImageFile(strStart);  // 20261101 ZJH 弹框（用例注入不弹）
    if (strPick.isEmpty()) return false;                        // 20261101 ZJH 取消：图不变
    if (!current()) return false;                               // 20261101 ZJH 框开着期间选中没了（换方案 / 重列）：不换
    showPickedFile(strStation, QFileInfo(strPick).absoluteFilePath());   // 20261102 ZJH 钉图 P1：接了钩子换工位调机图，否则按本地文件看
    return m_hoImage.IsInitialized();                           // 20261101 ZJH 读到了才算成
}

// 20261102 ZJH 钉图 P1：页上选到 / 翻到的一张盘上的图怎么摆——工位的调机图跟着换（同一张图贯穿），换不了才只在页上看
void TemplatePageController::showPickedFile(const QString& strStation, const QString& strFile) {
    QString strWhy;   // 20261102 ZJH 钩子拒的原因
    // 20261102 ZJH 接了钉图钩子：换工位的调机图（编辑器写进配方、在新图上跑一遍），换成了就按「当前帧」= 调机图重取
    if (m_hooks.fnPinSetupImage && !m_bCurrentFrameOnly) {
        if (m_hooks.fnPinSetupImage(strStation, strFile, &strWhy)) {   // 20261102 ZJH 换成了
            m_eSource = TplImageSource::Current;                       // 20261102 ZJH 看工位的调机图
            loadImage();                                               // 20261102 ZJH 重取并评估
            emit changed();                                            // 20261102 ZJH 通知页面刷新（来源下拉、翻图按钮）
            return;                                                    // 20261102 ZJH 到此为止
        }
        // 20261102 ZJH 被拒：调机图不动，下面退回只在页上看这张；警示级说原因
        emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "调机图没换（%1）：这张只在模板页上看").arg(strWhy), 2);
    }
    m_strLocalFile = strFile;                  // 20261101 ZJH 记下这张（绝对路径）
    m_eSource = TplImageSource::LocalFile;     // 20261101 ZJH 来源换成本地文件
    loadImage();                               // 20261101 ZJH 读图并评估
    emit changed();                            // 20261101 ZJH 通知页面刷新（来源下拉、翻图按钮）
}

// 20261101 ZJH P1-2：能不能翻图——图来自某个文件（本地文件 / 当前帧读的图像源自己的图），且不在现场改模板
bool TemplatePageController::canStepImage() const {
    if (m_bCurrentFrameOnly || m_strBrowseFile.isEmpty()) return false;   // 20261101 ZJH 现场改模板，或眼前不是盘上的某个文件
    return m_eSource == TplImageSource::LocalFile || m_eSource == TplImageSource::Current;   // 20261101 ZJH 训练图 / NG 图不在这里翻
}

// 20261101 ZJH P1-2：同一目录里按图像源工具的排序前后翻、到头循环；翻到的按本地文件看
bool TemplatePageController::stepImage(int nDelta) {
    if (!canStepImage() || nDelta == 0) return false;   // 20261101 ZJH 翻不了或没说往哪翻
    const TemplateEntry* pE = current();                // 20261102 ZJH 选中的条目（钉调机图要工位名）
    if (!pE) return false;                              // 20261102 ZJH 没选中：翻不了
    // 20261102 ZJH 钉图 P1：同目录前后翻、到头循环（与编辑器换图按钮同一处 steppedImageFile）
    const QString strNext = steppedImageFile(m_strBrowseFile, nDelta);
    if (strNext.isEmpty()) return false;                // 20261101 ZJH 目录没了：翻不了
    showPickedFile(pE->strStation, strNext);            // 20261102 ZJH 钉图 P1：接了钩子换工位调机图，否则按本地文件看
    return true;                                        // 20261101 ZJH 翻了
}

// 20261031 ZJH 按图像来源取图：训练图、当前帧或最近一张 NG 图，取到后用线上版本评估
void TemplatePageController::loadImage() {
    ++m_nImageSerial;                 // 20261111 ZJH S3：图换代号加一（体检缓存认它）
    m_hoImage = HalconCpp::HImage();  // 20261031 ZJH 先清当前图
    m_strImageFile.clear();           // 20261031 ZJH 清图的来源文件
    m_strBrowseFile.clear();          // 20261101 ZJH P1-2：清眼前这张来自的文件（翻图跟着换）
    m_strImageLabel.clear();          // 20261031 ZJH 清图的说法
    m_bCurrentPinned = false;         // 20261103 ZJH U4：先当不是调机图，取到了再记
    m_lastEval = EvalOutcome();       // 20261031 ZJH 清评估结果
    m_bShiftConfirmed = false;        // 20261112 ZJH P1b B3：换图——上一张图上确认的平移结论作废
    m_strLastEvalCavSig.clear();      // 20261111 ZJH S2 修：旧结果的穴位签名跟着清
    m_bTestReport = false;            // 20261106 ZJH 现场简化 P4：换图 / 换条目了，「测试」那次的结果不再报（不然报在别的图 / 条目上）
    m_bTestView = false;              // 20261110 ZJH 测试显示也收（回到调框）
    const TemplateEntry* pE = current();  // 20261031 ZJH 选中的条目
    if (!pE) {                        // 20261031 ZJH 没选中
        emit imageReady();            // 20261031 ZJH 通知页面清图
        return;                       // 20261031 ZJH 不取图
    }
    switch (m_eSource) {              // 20261031 ZJH 按来源分别取
    case TplImageSource::Train: {     // 20261031 ZJH 训练图
        const QString strRef = m_onlineModel.value(QStringLiteral("refImage")).toString();  // 20261031 ZJH 线上建模键里的参考图路径
        const QString strAbs = absUnder(m_hooks.strRecipesDir, strRef);                     // 20261031 ZJH 换成绝对路径
        m_hoImage = readImageFile(strAbs);  // 20261031 ZJH 读训练图
        if (m_hoImage.IsInitialized()) {    // 20261031 ZJH 读到了
            m_strImageFile = strAbs;        // 20261031 ZJH 记下来源文件
            // 20261031 ZJH 有线上版本号说训练图 vN，否则只说训练图
            m_strImageLabel = m_nOnline > 0 ? QCoreApplication::translate("quartz::ui::TemplatePageController", "训练图 v%1").arg(m_nOnline) : QCoreApplication::translate("quartz::ui::TemplatePageController", "训练图");
        } else {  // 20261031 ZJH 读不到
            // 20261031 ZJH 说没有训练图
            m_strImageLabel = QCoreApplication::translate("quartz::ui::TemplatePageController", "没有训练图");
        }
        break;
    }
    case TplImageSource::Current: {                    // 20261031 ZJH 当前帧
        // 20261101 ZJH P1-1：问工位的「调机当前图」（编辑器预览帧与运行格子帧取新的，都没有读图像源自己的图）；没接这个钩子退回只问当前帧
        SetupImage si;   // 20261101 ZJH 这一次取到的图与来历
        if (m_hooks.fnSetupImage) si = m_hooks.fnSetupImage(pE->strStation);                    // 20261101 ZJH 组合根那条
        else if (m_hooks.fnCurrentFrame) si.pFrame = m_hooks.fnCurrentFrame(pE->strStation);    // 20261031 ZJH 老钩子：只有帧
        if (si.pFrame && si.pFrame->hoImage.IsInitialized()) {  // 20261031 ZJH 有帧且有图
            m_hoImage = si.pFrame->hoImage.CopyImage();   // 20261011 ZJH 深拷贝：相机帧的像素在池块上，不能跨帧持有
            if (si.eOrigin == SetupImageOrigin::Pinned) {        // 20261102 ZJH 钉图 P1：工位的调机图（编辑器钉的）
                m_bCurrentPinned = si.bStable;                   // 20261103 ZJH U4 评审 2：定下来的调机图才算（自动取的最近一张相机帧可能是 NG 件，不拿它重训）
                m_strBrowseFile = si.strFile;                    // 20261102 ZJH 来自盘上哪张（相机帧没存成文件时为空：不能翻）
                if (!si.bConverted) m_strImageFile = si.strFile;   // 20261102 ZJH 像素与文件一致才当来源文件（训练时 png 直接拷）
                // 20261102 ZJH 说法照编辑器调机图芯片那句；没给就按文件名说
                m_strImageLabel = !si.strLabel.isEmpty() ? si.strLabel
                                                         : QCoreApplication::translate("quartz::ui::TemplatePageController", "调机图 %1").arg(QFileInfo(si.strFile).fileName());
            } else if (si.eOrigin == SetupImageOrigin::SourceFile) {   // 20261101 ZJH 读的是图像源自己的图：图名写进来源说明、能翻
                m_strBrowseFile = si.strFile;                   // 20261101 ZJH 记下是哪张（翻图用）
                if (!si.bConverted) m_strImageFile = si.strFile;   // 20261101 ZJH 像素与文件一致才当来源文件（训练时 png 直接拷）
                // 20261101 ZJH 说是图像源的哪张图
                m_strImageLabel = QCoreApplication::translate("quartz::ui::TemplatePageController", "图像源的图片 %1").arg(QFileInfo(si.strFile).fileName());
            } else {   // 20261101 ZJH 编辑器预览帧 / 运行格子帧
                // 20261031 ZJH 说当前帧
                m_strImageLabel = QCoreApplication::translate("quartz::ui::TemplatePageController", "当前帧");
            }
        } else if (m_bCurrentFrameOnly) {   // 20261101 ZJH 现场改模板（只用当前帧、不能从文件打开）：说等产线拍
            m_strImageLabel = QCoreApplication::translate("quartz::ui::TemplatePageController", "没有图：启动产线拍到一帧再改");
        } else if (!si.strLabel.isEmpty()) {     // 20261102 ZJH 钉图 P1：编辑器说了这个工位为什么没有调机图（芯片上那句）：照说
            m_strImageLabel = si.strLabel;
        } else if (!si.strProblem.isEmpty()) {   // 20261101 ZJH 图像源读盘却读不出：说原因与别的取图办法
            // 20261101 ZJH 带上读不出的原因
            m_strImageLabel = QCoreApplication::translate("quartz::ui::TemplatePageController", "没有图：图像源的图片读不出（%1）；也可以「从文件打开…」").arg(si.strProblem);
        } else {  // 20261031 ZJH 没有帧（相机来源、没试跑也没开线）
            // 20261101 ZJH P1-1：说人话——怎么拿到一张图（原来「没有当前帧（工位没在跑）」）
            // 20261104 ZJH P5-4：对位工位的位置在六步页卡上点「拍」（不用开线）
            // 20261112 ZJH 走查修复二项 4a：相机来源、没有调机图、产线没在跑时「试跑一帧」是不跑的——原来叫人先点它是死路；改成编辑器那句同口径的做法
            m_strImageLabel = QCoreApplication::translate("quartz::ui::TemplatePageController", "没有图：相机来源点调机图条上的「用最新一帧」（产线或相机要在出图），或「从文件打开…」（对位工位在卡上点「拍」）");
        }
        break;
    }
    case TplImageSource::LatestNg: {  // 20261031 ZJH 最近一张 NG 图
        // 20261031 ZJH 向宿主要这个工位最近 1 张 NG 图
        const RecentSamples rs = m_hooks.fnRecentImages ? m_hooks.fnRecentImages(pE->strStation, 1, true) : RecentSamples();
        const QStringList& lst = rs.lstPaths;  // 20261031 ZJH 图路径表
        if (!lst.isEmpty()) m_hoImage = readImageFile(lst.first());  // 20261031 ZJH 有就读第一张
        if (m_hoImage.IsInitialized()) {       // 20261031 ZJH 读到了
            m_strImageFile = lst.first();      // 20261031 ZJH 记下来源文件
            // 20261031 ZJH 说最近一张 NG 图并带文件名
            m_strImageLabel = QCoreApplication::translate("quartz::ui::TemplatePageController", "最近一张 NG 图 %1").arg(QFileInfo(lst.first()).fileName());
        } else if (!rs.strProblem.isEmpty()) {   // 20261011 ZJH Q2c 评审 F13：取不到说为什么
            // 20261031 ZJH 说没有 NG 图并带原因
            m_strImageLabel = QCoreApplication::translate("quartz::ui::TemplatePageController", "没有存下来的 NG 图（%1）").arg(rs.strProblem);
        } else {  // 20261031 ZJH 没取到也没原因
            // 20261031 ZJH 说没有 NG 图
            m_strImageLabel = QCoreApplication::translate("quartz::ui::TemplatePageController", "没有存下来的 NG 图");
        }
        break;
    }
    case TplImageSource::Generated: {   // 20261111 ZJH S3：标准形状合成的图（只在内存里）
        if (m_hoGenerated.IsInitialized()) {   // 20261111 ZJH 有：就是眼前这张（不拷：HALCON 图隐式共享、不被改）
            m_hoImage = m_hoGenerated;
            m_strImageLabel = m_strGeneratedLabel;   // 20261111 ZJH 说是哪个标准形状
        } else {   // 20261111 ZJH 下拉选了「标准形状图」却还没做过
            m_strImageLabel = QCoreApplication::translate("quartz::ui::TemplatePageController", "还没有合成 / 装入的图：点「更多」里的「标准形状…」或「装模板包…」");   // 20261111 ZJH S3c：两种来源都说
        }
        break;
    }
    case TplImageSource::LocalFile: {   // 20261101 ZJH P1-2：本地文件（「从文件打开…」选的 / 翻到的）
        if (m_strLocalFile.isEmpty()) {   // 20261101 ZJH 下拉选了「本地文件」却还没选过
            // 20261101 ZJH 说怎么选
            m_strImageLabel = QCoreApplication::translate("quartz::ui::TemplatePageController", "还没选图：点「从文件打开…」");
            break;
        }
        const vision::StationDef* pSt = m_solution.station(pE->strStation);   // 20261101 ZJH 条目所在工位
        bool bConverted = false;   // 20261101 ZJH 转没转灰度
        QString strErr;            // 20261101 ZJH 读不出的原因
        // 20261101 ZJH 读成一帧，「转灰度」照这个工位的图像源（模板在图像源输出的那张图上建）
        const abi::FramePtr pFrame = frameFromImageFile(m_strLocalFile, pSt ? sourceToGray(*pSt) : true, &bConverted, &strErr);
        if (pFrame) {                                      // 20261101 ZJH 读到了
            m_hoImage = pFrame->hoImage;                   // 20261101 ZJH 自己读的图（不在池块上），不必再拷
            m_strBrowseFile = m_strLocalFile;              // 20261101 ZJH 翻图从它起
            if (!bConverted) m_strImageFile = m_strLocalFile;   // 20261101 ZJH 像素与文件一致才当来源文件
            // 20261101 ZJH 说是哪张本地文件
            m_strImageLabel = QCoreApplication::translate("quartz::ui::TemplatePageController", "本地文件 %1").arg(QFileInfo(m_strLocalFile).fileName());
        } else {                                           // 20261101 ZJH 读不出
            // 20261101 ZJH 带上原因
            m_strImageLabel = QCoreApplication::translate("quartz::ui::TemplatePageController", "读不出这张图：%1").arg(strErr);
        }
        break;
    }
    }
    emit imageReady();  // 20261031 ZJH 通知页面换图
    startEvalCurrent();  // 20261031 ZJH 用线上版本评估这张图
}

// 20261031 ZJH 用线上版本在当前图上评估一遍，作业忙就欠着
void TemplatePageController::startEvalCurrent() {
    const TemplateEntry* pE = current();     // 20261031 ZJH 选中的条目
    if (!m_pJob || !pE || !m_hoImage.IsInitialized()) return;  // 20261031 ZJH 没接作业、没选中或没有图：不评
    if (pE->eKind == TrainKind::Locator) {   // 20261105 ZJH P6-2 几何定位：照节点此刻的参数跑（不覆盖、不压门限），按对位端口的口径判找到
        if (m_pJob->busy()) {        // 20261105 ZJH 作业忙：欠着，回来再评
            m_bEvalPending = true;
            return;
        }
        const vision::StationDef* pSt = m_solution.station(pE->strStation);   // 20261105 ZJH 条目所在工位（位置工位）
        if (!pSt) return;
        assembly::AsmLocatorOutputs lo;   // 20261105 ZJH 这种节点读哪几个键
        if (!assembly::asmLocatorOutputs(pE->strToolType, &lo)) return;   // 20261105 ZJH 认不得（不会：清单只把四种标成几何定位）
        EvalTarget t;
        t.flow = pSt->flow;
        t.strStation = pE->strStation;
        t.strNode = pE->strNode;
        t.setStationCalibration(*pSt);   // 20261111 ZJH P4：各相机的标定
        t.bLocator = true;
        t.strXKey = lo.strX;
        t.strYKey = lo.strY;
        t.strAngleKey = lo.strAngle;
        t.bNegateAngle = lo.bNegateAngle;
        t.strFoundKey = lo.strFound;
        t.strCountKey = lo.strCount;
        t.dThreshold = 0.5;              // 20261105 ZJH 找到记 1 分、没找到 0 分：判定线放中间
        m_pLastEvalTarget.reset();       // 20261105 ZJH 没有全角度再找那一说
        m_nWideToken = 0;
        m_bWideWanted = false;
        m_nEvalNum = 1;                  // 20261111 ZJH 几何定位没有查找个数
        m_pJob->startEval(t, m_hoImage, ++m_nEvalToken);   // 20261105 ZJH 发评估，请求号加一
        return;
    }
    if (pE->eKind != TrainKind::Template) return;  // 20261102 ZJH 只有模板类评
    if (!isTrained(m_onlineModel)) return;   // 20261011 ZJH 没训练：没有可评估的
    if (m_pJob->busy()) {        // 20261031 ZJH 作业忙
        m_bEvalPending = true;   // 20261011 ZJH 作业忙（在回测）：欠着，回来再评
        return;                  // 20261031 ZJH 回来再评
    }
    const vision::StationDef* pSt = m_solution.station(pE->strStation);  // 20261031 ZJH 条目所在工位
    if (!pSt) return;            // 20261031 ZJH 工位没了：不评
    EvalTarget t;                // 20261031 ZJH 评估目标
    t.flow = pSt->flow;          // 20261031 ZJH 工位当前流程
    t.strStation = pE->strStation;  // 20261031 ZJH 工位名
    t.strNode = pE->strNode;        // 20261031 ZJH 节点名
    t.setStationCalibration(*pSt);  // 20261111 ZJH P4：工位所用标定（各相机的）
    const double dT = passThreshold(m_solution, m_registry, *pE);  // 20261031 ZJH 这条的通过门限
    // 20261031 ZJH 用线上建模键与压低的门限覆盖节点参数，好拿到低分
    t.overrides = evalOverrides(m_solution, m_registry, *pE, m_onlineModel, std::max(0.2, dT / 2.0));
    // 20261111 ZJH S2 修（评审重要 1）：节点示教了穴位（固定穴位模式）时评估要跑产线那份参数——查找门限不压低（压低会把产线认不出的弱件算成「有料」，核对就骗人）。
    // 签名随这次评估记下，回来时核对结论按它判新不新鲜
    m_strEvalCavSig = cavitySigOf(*pE);
    if (!m_strEvalCavSig.isEmpty()) t.overrides.remove(QStringLiteral("minScore"));
    const TrainKeys keys = trainKeysOf(pE->strToolType, m_registry.paramSpecs(pE->strToolType));  // 20261031 ZJH 条目的键集
    t.strScoreKey = keys.strScore.isEmpty() ? QStringLiteral("score") : keys.strScore;            // 20261031 ZJH 结果里的分数字段，缺省 score
    t.strScoresKey = keys.strScores;  // 20261031 ZJH 结果表里多实例时的分数字段
    t.dThreshold = dT;                // 20261031 ZJH 判过没过用的门限
    m_pLastEvalTarget = std::make_unique<EvalTarget>(t);   // 20261102 ZJH 第 1 刀 A5：记下这份目标（没找到时全角度再找一次照它改）
    m_nWideToken = 0;                 // 20261102 ZJH 第 1 刀 A5：新的一次评估：之前在跑的全角度作废（回来时请求号对不上也会丢）
    m_bWideWanted = false;            // 20261102 ZJH 第 1 刀 A5：欠着的全角度也作废
    m_nMultiToken = 0;                // 20261106 ZJH 现场简化 P1b：之前在跑的多找一次作废（同全角度）
    m_bMultiWanted = false;           // 20261106 ZJH 现场简化 P1b：欠着的多找一次也作废
    // 20261111 ZJH 用户 11-11「匹配工具只有判定搜索个数没有设置搜索个数」：节点要找多个（个数 ≠ 1；0 = 全部）时把各实例收回来——页面据此数「找到几个」、在图上标每一个
    const int nNumNew = nodeNumMatches(*pE);   // 20261111 ZJH 评审 S1：此刻节点的查找个数
    if (nNumNew != m_nEvalNum) m_lastEval.vecFound.clear();   // 20261111 ZJH 评审 S1：个数变了——旧的「找到」列表是按旧个数收的，不挂到新评估上（免得效果条拼出「找到 3 个（查找个数 1）」）
    m_nEvalNum = nNumNew;               // 20261111 ZJH 记下这次评估发出时节点的查找个数（回来时按它判，期间用户改了也不串）
    if (m_nEvalNum != 1) {              // 20261111 ZJH 要找多个
        t.nCollectInstances = collectCountFor(m_registry, pE->strToolType, m_nEvalNum);   // 20261111 ZJH 评审 S2：0 = 全部取规格上界（灰度匹配 1000），否则取要的个数
    } else if (m_bTestReport) {         // 20261111 ZJH 只找 1 个：照旧
        t.nCollectInstances = 1;        // 20261106 ZJH 现场简化 P4：「测试」要说位置——收最高那一件的行列
    }
    m_pJob->startEval(t, m_hoImage, ++m_nEvalToken);  // 20261031 ZJH 发评估，请求号加一
}

// 20261106 ZJH 现场简化 P4 此刻能不能「测试」（见头文件）
bool TemplatePageController::canTest(QString* pWhy) const {
    auto fail = [pWhy](const QString& s) { if (pWhy) *pWhy = s; return false; };
    const TemplateEntry* pE = current();   // 20261106 ZJH 选中的条目
    if (!pE) return fail(QCoreApplication::translate("quartz::ui::TemplatePageController", "先在左边选一条模板"));
    if (pE->eKind != TrainKind::Template && pE->eKind != TrainKind::Locator) {   // 20261106 ZJH 训练集 / 交付包没有「找一次」
        return fail(QCoreApplication::translate("quartz::ui::TemplatePageController", "这种工具没有「测试」（只有匹配与几何定位）"));
    }
    if (pE->eKind == TrainKind::Template && !isTrained(m_onlineModel)) {   // 20261106 ZJH 没有线上那份
        return fail(QCoreApplication::translate("quartz::ui::TemplatePageController", "这一条还没训练：先训练再测试"));
    }
    if (!m_pJob) return fail(QCoreApplication::translate("quartz::ui::TemplatePageController", "没接上评估"));
    if (busy() || testing()) return fail(QCoreApplication::translate("quartz::ui::TemplatePageController", "正在训练 / 回测 / 测试：完了再点"));
    return true;
}

// 20261106 ZJH 现场简化 P4 「测试」（见头文件）
bool TemplatePageController::testOnce(QString* pWhy) {
    if (!canTest(pWhy)) return false;   // 20261106 ZJH 不能测：原因已写
    const TemplateEntry* pE = current();
    m_strTestKey = pE->key();           // 20261106 ZJH 对着这一条
    if (m_hooks.fnGrabFrame) {          // 20261106 ZJH 接了拍照：现拍一张
        QString strErr;                 // 20261106 ZJH 拍不了的原因
        const QPointer<TemplatePageController> pSelf(this);   // 20261106 ZJH 拍回来时本类可能已不在
        m_bTestGrabbing = true;         // 20261106 ZJH 先记「在拍」（钩子可能当场回）
        const bool bStarted = m_hooks.fnGrabFrame(pE->strStation, [pSelf](const abi::FramePtr& pFrame, const QString& strMsg) {
            if (pSelf) pSelf->finishTestGrab(pFrame, strMsg);
        }, &strErr);
        if (bStarted) {
            emit changed();             // 20261106 ZJH 按钮灰（在拍）
            return true;
        }
        m_bTestGrabbing = false;        // 20261106 ZJH 没拍：用眼前这张
        // 20261106 ZJH 说为什么没拍
        emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "测试：拍不了（%1），用眼前这张图找").arg(strErr), 2);
    }
    if (!m_hoImage.IsInitialized()) {   // 20261106 ZJH 眼前也没有图
        if (pWhy) *pWhy = QCoreApplication::translate("quartz::ui::TemplatePageController", "眼前没有图：先拍一张或「从文件打开…」");
        return false;
    }
    m_bTestReport = true;               // 20261106 ZJH 下一次评估回来说结果
    m_bTestView = true;                 // 20261110 ZJH 图上只画结果
    startEvalCurrent();                 // 20261106 ZJH 用线上那份找一次（作业忙就欠着，回来照说）
    emit changed();
    return true;
}

// 20261106 ZJH 「测试」拍回来了（界面线程）：条目没换就换上这一帧（不钉调机图）、找一次
void TemplatePageController::finishTestGrab(const abi::FramePtr& pFrame, const QString& strMsg) {
    m_bTestGrabbing = false;   // 20261106 ZJH 不在拍了
    const TemplateEntry* pE = current();
    if (!pE || pE->key() != m_strTestKey) {   // 20261106 ZJH 拍的期间换了条目：这张不是它的，不用
        emit changed();
        return;
    }
    if (pFrame && pFrame->hoImage.IsInitialized()) {   // 20261106 ZJH 拍到了：换图
        m_hoImage = pFrame->hoImage.CopyImage();   // 20261106 ZJH 深拷贝（相机帧在池块上）
        ++m_nImageSerial;                          // 20261111 ZJH S3：图换了：体检缓存作废
        m_eSource = TplImageSource::Current;       // 20261106 ZJH 来源下拉写「当前帧」（这就是此刻的一帧）
        m_bCurrentPinned = false;                  // 20261106 ZJH 不是调机图：不拿它当训练图的来历
        m_strImageFile.clear();                    // 20261106 ZJH 不来自文件
        m_strBrowseFile.clear();
        m_lastEval = EvalOutcome();                // 20261106 ZJH 旧结果不留
        m_bShiftConfirmed = false;                 // 20261112 ZJH P1c S3：换了一帧——上一帧上确认过的平移结论作废（新帧的多找没回来之前红框在线上原位）
        // 20261106 ZJH 图的来历：测试拍的、没钉成调机图（宿主给了说法就带上）
        m_strImageLabel = strMsg.isEmpty() ? QCoreApplication::translate("quartz::ui::TemplatePageController", "测试拍的一张（没钉成调机图）")
                                           : QCoreApplication::translate("quartz::ui::TemplatePageController", "测试拍的一张（%1；没钉成调机图）").arg(strMsg);
        emit imageReady();                         // 20261106 ZJH 页面换图
    } else {   // 20261106 ZJH 没拍到：说原因，用眼前这张
        emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "测试：没拍到（%1），用眼前这张图找").arg(strMsg), 2);
        if (!m_hoImage.IsInitialized()) {          // 20261106 ZJH 眼前也没有
            emit changed();
            return;
        }
    }
    m_bTestReport = true;   // 20261106 ZJH 下一次评估回来说结果
    m_bTestView = true;     // 20261110 ZJH 图上只画结果
    startEvalCurrent();     // 20261106 ZJH 找一次
    emit changed();
}

// 20261106 ZJH 「测试」那次评估回来：提示行说找没找到、分数、位置（几何定位说位置）
void TemplatePageController::reportTest(const EvalOutcome& o) {
    m_bTestReport = false;   // 20261106 ZJH 说过了
    if (!o.bRan) {           // 20261106 ZJH 没跑成
        emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "测试：没跑成（%1）").arg(o.strError), 3);
        return;
    }
    if (!o.bFound) {         // 20261106 ZJH 没找到：说最高分与门限
        emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "测试：没找到（最高分 %1，门限 %2）").arg(o.dScore, 0, 'f', 2).arg(o.dThreshold, 0, 'f', 2), 3);
        return;
    }
    QString strPos;          // 20261106 ZJH 位置（像素；拿不到就不说）
    if (!o.vecInstances.isEmpty()) {
        strPos = QCoreApplication::translate("quartz::ui::TemplatePageController", "，位置 (行 %1, 列 %2)").arg(o.vecInstances.first().dRow, 0, 'f', 2).arg(o.vecInstances.first().dCol, 0, 'f', 2);
    } else if (!std::isnan(o.dX) && !std::isnan(o.dY)) {   // 20261106 ZJH 几何定位：x = 列、y = 行
        strPos = QCoreApplication::translate("quartz::ui::TemplatePageController", "，位置 (行 %1, 列 %2)").arg(o.dY, 0, 'f', 2).arg(o.dX, 0, 'f', 2);
    }
    const QString strAngle = std::isnan(o.dAngleDeg) ? QString()
                                                     : QCoreApplication::translate("quartz::ui::TemplatePageController", "，角度 %1°").arg(o.dAngleDeg, 0, 'f', 2);
    if (!o.vecFound.isEmpty()) {   // 20261111 ZJH 节点要找多个：说找到几个（要几个）、最高分；评审 S7：后面接上排第 1 的实例位置与角度（与只找 1 个时同一拼法）
        const QString strWant = m_nEvalNum <= 0 ? QCoreApplication::translate("quartz::ui::TemplatePageController", "全部") : QString::number(m_nEvalNum);   // 20261111 ZJH 查找个数的说法
        emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "测试：找到 %1 个（查找个数 %2），最高分 %3")
                         .arg(o.vecFound.size()).arg(strWant).arg(o.dScore, 0, 'f', 2) + strPos + strAngle, 1);   // 20261111 ZJH 成功级提示
        return;
    }
    emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "测试：找到了，分数 %1%2%3").arg(o.dScore, 0, 'f', 2).arg(strPos, strAngle), 1);
}

// 20261102 ZJH 第 1 刀 A5（docs/界面与原型操作对照-2026-11-02.md）：线上那一次没找到，要不要按全角度再找一次——
// 只为说清「是不是件转出了查找范围」（原型第 365 行：角度不在查找范围要点名）。只对形状匹配（灰度匹配的角度窗是建模键，改了要重建模型）；
// 跑成了、没找到、而且查找范围不满一圈才补（满一圈再找也一样）
bool TemplatePageController::wantsWideRetry(const EvalOutcome& o) const {
    if (!o.bRan || o.bFound || !m_pLastEvalTarget) return false;   // 20261102 ZJH 没跑成 / 找到了 / 没有可照的目标：不补
    const TemplateEntry* pE = current();                           // 20261102 ZJH 选中的条目
    if (!pE || pE->strToolType != QLatin1String("ShapeMatch")) return false;   // 20261102 ZJH 只补形状匹配
    const QVariantMap live = liveParams();                         // 20261102 ZJH 查找期键（角度窗在这里）
    if (!live.contains(QStringLiteral("angleExtent"))) return false;   // 20261102 ZJH 没有角度窗：不补
    return live.value(QStringLiteral("angleExtent")).toDouble() < 360.0 - 1e-6;   // 20261102 ZJH 不满一圈才补
}

// 20261102 ZJH 第 1 刀 A5：按上一次的目标、把起始角 / 角度范围覆盖成 −180° / 360° 再评一次；作业忙（排着的回测 / 撤回刚开跑）就作罢——
// 这一次只是诊断，不该挤掉人点的训练。覆盖只在评估的流程拷贝里，节点参数不动
void TemplatePageController::startWideRetry() {
    m_bWideWanted = false;   // 20261102 ZJH 欠着的这一次现在处理
    if (!m_pJob || m_pJob->busy() || !m_pLastEvalTarget || !m_hoImage.IsInitialized()) {   // 20261102 ZJH 发不了
        m_lastEval.bWidePending = false;   // 20261102 ZJH 不再说「正在再找」
        return;                            // 20261102 ZJH 作罢
    }
    EvalTarget t = *m_pLastEvalTarget;                                // 20261102 ZJH 照上一次的目标
    t.overrides.insert(QStringLiteral("angleStart"), -180.0);         // 20261102 ZJH 起始角放到 −180°
    t.overrides.insert(QStringLiteral("angleExtent"), 360.0);         // 20261102 ZJH 范围放到整圈
    m_nWideToken = ++m_nEvalToken;                                    // 20261102 ZJH 它就是最新的一次（之后有新评估会把它顶掉）
    if (!m_pJob->startEval(t, m_hoImage, m_nWideToken)) {             // 20261102 ZJH 发不出
        m_nWideToken = 0;                    // 20261102 ZJH 没在跑
        m_lastEval.bWidePending = false;     // 20261102 ZJH 不再说「正在再找」
    }
}

// 20261106 ZJH 现场简化 P1b（AlignSim 双目标实测：两个一模一样的方框，整图只报一个、报哪个随机）：线上那一次找到了，
// 要不要多找一次看图上有没有别处也过门限——三种匹配、节点只找 1 个才多找（找好几个的本来就要多个）
bool TemplatePageController::wantsMultiCheck(const EvalOutcome& o) const {
    if (!o.bRan || !o.bFound || !m_pLastEvalTarget) return false;   // 20261106 ZJH 没跑成 / 没找到（那时补全角度）/ 没有可照的目标
    const TemplateEntry* pE = current();                             // 20261106 ZJH 选中的条目
    if (!pE) return false;
    const QString& strType = pE->strToolType;                        // 20261106 ZJH 只看三种匹配
    if (strType != QLatin1String("ShapeMatch") && strType != QLatin1String("NccMatch") && strType != QLatin1String("DeformableMatch")) return false;
    const vision::StationDef* pSt = m_solution.station(pE->strStation);                 // 20261106 ZJH 条目所在工位
    const vision::FlowNode* pNode = pSt ? pSt->flow.node(pE->strNode) : nullptr;        // 20261106 ZJH 节点
    // 20261106 ZJH 节点只找 1 个才多找；20261111 ZJH 改成恰好 1：0 = 全部、≥ 2 的本来就要多个，不是「别处也能匹配」的警告
    return pNode && pNode->params.value(QStringLiteral("numMatches"), 1).toInt() == 1;
}

// 20261106 ZJH 现场简化 P1b：按上一次的目标、查找个数放宽到 4 再评一次并收集实例；作业忙就作罢（只是诊断，不挤人点的训练）。覆盖只在评估的流程拷贝里
void TemplatePageController::startMultiCheck() {
    m_bMultiWanted = false;   // 20261106 ZJH 欠着的这一次现在处理
    if (!m_pJob || m_pJob->busy() || !m_pLastEvalTarget || !m_hoImage.IsInitialized()) {   // 20261106 ZJH 发不了
        const ShiftState sBefore = currentShiftState();   // 20261112 ZJH P1b B3
        m_lastEval.bMultiPending = false;   // 20261106 ZJH 不再说「正在多找」
        m_lastEval.bMultiFailed = true;     // 20261112 ZJH P1b B3：多找发不出——不知道别处有没有同款件，红框不平移
        settleShift(sBefore);               // 20261112 ZJH P1b B3：挪法变了就换代、记成已确认
        return;
    }
    EvalTarget t = *m_pLastEvalTarget;                          // 20261106 ZJH 照上一次的目标（压低的门限只用来拿低分，判过门限仍按 dThreshold）
    t.overrides.insert(QStringLiteral("numMatches"), 4);        // 20261106 ZJH 多找几个
    t.nCollectInstances = 4;                                    // 20261106 ZJH 收回各实例
    m_nMultiToken = ++m_nEvalToken;                             // 20261106 ZJH 它就是最新的一次（之后有新评估会把它顶掉）
    if (!m_pJob->startEval(t, m_hoImage, m_nMultiToken)) {      // 20261106 ZJH 发不出
        m_nMultiToken = 0;
        const ShiftState sBefore = currentShiftState();   // 20261112 ZJH P1b B3
        m_lastEval.bMultiPending = false;
        m_lastEval.bMultiFailed = true;     // 20261112 ZJH P1b B3：同上，按「不知道」处理
        settleShift(sBefore);               // 20261112 ZJH P1b B3：挪法变了就换代、记成已确认
    }
}

// 20261031 ZJH 评估作业回来：撤回那次就写回，最新那次就记下画图，再补排着的作业
void TemplatePageController::onEvalFinished(int nToken, const EvalOutcome& o) {
    if (m_revert.bActive && m_nRevertToken != 0 && nToken == m_nRevertToken) {  // 20261031 ZJH 是撤回那次的评估
        m_nRevertToken = 0;  // 20261031 ZJH 撤回请求号清掉
        finishRevert(o);   // 20261011 ZJH 撤回那次评估回来了：写回
    } else if (m_nPreviewToken != 0 && nToken == m_nPreviewToken) {   // 20261104 ZJH P5-6b 涂抹预览那次回来了
        m_nPreviewToken = 0;                                      // 20261104 ZJH 没在评了
        const CandidateBuild build = m_previewEvalBuild;          // 20261104 ZJH 它的候选
        m_previewEvalBuild = CandidateBuild();
        // 20261104 ZJH 还新鲜：没作废、这期间没再涂、段还开在这一条上、也没有更新的评估
        const bool bFresh = !m_bPreviewEvalStale && nToken == m_nEvalToken && m_nPreviewEvalSerial == m_nMaskSerial && m_bMaskSession && current()
                            && current()->key() == m_strSessionKey;
        if (bFresh) {
            discardCandidate(m_previewBuild, m_hooks.strRecipesDir);   // 20261104 ZJH 上一份预览的临时文件删掉
            m_previewBuild = build;                                    // 20261104 ZJH 画着的换成这份
            m_lastEval = o;                                            // 20261104 ZJH 画到图上（效果条、分数跟着）
            // 20261111 ZJH 评审 S5：预览那次也按节点查找个数收「找到」的实例（发预览评估时 startPreviewEval 已记下 m_nEvalNum 并收了实例），不然涂一笔就把标记冲掉
            fillFoundInstances(&m_lastEval, m_nEvalNum, current() ? passThreshold(m_solution, m_registry, *current()) : 0.0);
            m_bPreviewShown = true;                                    // 20261104 ZJH 记下画的是预览
            emit imageReady();                                         // 20261104 ZJH 通知页面重画
        } else {
            discardCandidate(build, m_hooks.strRecipesDir);            // 20261104 ZJH 过时了：删
        }
    } else if (nToken == m_nEvalToken && m_nWideToken != 0 && nToken == m_nWideToken) {   // 20261102 ZJH 第 1 刀 A5：全角度那一次回来了
        m_nWideToken = 0;                              // 20261102 ZJH 没在跑了
        m_lastEval.bWidePending = false;               // 20261102 ZJH 不再说「正在再找」
        m_lastEval.bWideRan = o.bRan;                  // 20261102 ZJH 跑没跑成
        m_lastEval.bWideFound = o.bRan && o.bFound;    // 20261102 ZJH 找没找到（同一个门限）
        m_lastEval.dWideAngleDeg = o.dAngleDeg;        // 20261102 ZJH 找到的角度（效果条据此判越界）；叠加图仍是线上那一次的
        emit imageReady();  // 20261102 ZJH 通知页面重画（效果条换结论）
    } else if (nToken == m_nEvalToken && m_nMultiToken != 0 && nToken == m_nMultiToken) {   // 20261106 ZJH 现场简化 P1b：多找那一次回来了
        m_nMultiToken = 0;                       // 20261106 ZJH 没在跑了
        const ShiftState sBefore = currentShiftState();   // 20261112 ZJH P1b B3：多找回来之前该显示的挪法（还在等，沿用已确认的）
        m_lastEval.bMultiPending = false;        // 20261106 ZJH 不再说「正在多找」
        m_lastEval.vecOthers.clear();
        // 20261106 ZJH 最高那个是线上那一次报的那一件；其余过门限的（判法同 bFound）记下——叠加图仍是线上那一次的，页面另补标记。
        // 门限取发出去的那份目标（多找那次照它抄的），不靠评估器回填
        const double dPass = m_pLastEvalTarget ? m_pLastEvalTarget->dThreshold : o.dThreshold;
        for (qsizetype i = 1; i < o.vecInstances.size(); ++i) {
            if (o.vecInstances.at(i).dScore >= dPass) m_lastEval.vecOthers.push_back(o.vecInstances.at(i));
        }
        settleShift(sBefore);   // 20261112 ZJH P1b B3：多找回来——别处还有一件过门限 = 框不挪；没有 = 确认可以跟着挪；挪法变了就换代
        emit imageReady();  // 20261106 ZJH 通知页面重画（效果条接提醒、图上补标记）
    } else if (nToken == m_nEvalToken) {  // 20261031 ZJH 是最新那次评估
        // 20261110 ZJH 模型框跟着找到的位置挪：挪法变了就换代（页面按新位置重挂手柄）；只看评估与线上摘要，人拖框不算（20261112 ZJH P1b B3：改由 settleShift 在下面比）
        const ShiftState sBefore = currentShiftState();   // 20261112 ZJH 这次评估回来之前该显示的挪法
        m_lastEval = o;   // 20261011 ZJH 最新那次：画到图上（更早的请求回来就丢）
        // 20261111 ZJH 节点要找多个时，过门限（≥ 发出去那份目标的门限）的实例记成「预期内的多个结果」（含最高那个）——与 vecOthers 的警告语义不同；
        // 过不了门限的不算找到（图上不给它标「找到」）
        if (m_pLastEvalTarget) fillFoundInstances(&m_lastEval, m_nEvalNum, m_pLastEvalTarget->dThreshold);   // 20261111 ZJH 评审 S5：收集口径抽成 fillFoundInstances（与涂抹预览那次共用）
        else m_lastEval.vecFound.clear();   // 20261111 ZJH 没有可照的目标：不收
        m_strLastEvalCavSig = m_strEvalCavSig;   // 20261111 ZJH S2 修：这份结果按哪一版穴位评的（核对结论判新鲜用）
        // 20261110 ZJH Mark 工具链走查：几何定位条目记下这一跑看到的输入基准（没跑成的那次不带基准：留着上一份，拖到一半不退回原样写）
        if (o.bRan && current() && current()->eKind == TrainKind::Locator) {
            // 20261110 ZJH 逐个比（NaN 当相等：上游一直没定到时不反复换代）
            bool bSame = o.lstInputBase.size() == m_lstLocBase.size();
            for (qsizetype i = 0; bSame && i < o.lstInputBase.size(); ++i) {
                const double dA = o.lstInputBase.at(i).toDouble(), dB = m_lstLocBase.at(i).toDouble();   // 20261110 ZJH 新旧各一个数
                bSame = (std::isnan(dA) && std::isnan(dB)) || dA == dB;
            }
            if (!bSame) {   // 20261110 ZJH 换了：页面要按新基准重挂手柄
                m_lstLocBase = o.lstInputBase;
                ++m_nLocBaseSerial;
            }
        }
        if (m_bTestReport) reportTest(m_lastEval);   // 20261106 ZJH 现场简化 P4：「测试」发的那次：提示行说结果（20261111 ZJH 用带「找到的实例」的那份，好说个数）
        m_bPreviewShown = false;   // 20261104 ZJH P5-6b 线上那份的评估：不再是预览
        m_bWideWanted = wantsWideRetry(o);             // 20261102 ZJH 第 1 刀 A5：没找到、范围不满一圈：要补一次全角度
        m_lastEval.bWidePending = m_bWideWanted;       // 20261102 ZJH 效果条先写「正在全角度再找一次」
        m_bMultiWanted = wantsMultiCheck(o);           // 20261106 ZJH 现场简化 P1b：找到了、节点只找 1 个：多找一次
        m_lastEval.bMultiPending = m_bMultiWanted;
        settleShift(sBefore);   // 20261112 ZJH P1b B3：要多找时先沿用已确认的挪法，多找回来再定；不用多找就是这一次的结论
        emit imageReady();  // 20261031 ZJH 通知页面重画
    }
    startQueued();          // 20261031 ZJH 补上排着的作业
    if (m_bWideWanted) startWideRetry();   // 20261102 ZJH 第 1 刀 A5：排着的作业先开（人点的训练优先），作业还空着才补全角度
    if (m_bMultiWanted) startMultiCheck();   // 20261106 ZJH 现场简化 P1b：同上（两者互斥：一个只在没找到时、一个只在找到时）
    emit changed();         // 20261031 ZJH 通知页面刷新
}

// 20261031 ZJH 作业空了：先开排着的回测，再开排着的撤回，最后补欠着的评估
void TemplatePageController::startQueued() {
    if (!m_pJob || m_pJob->busy()) return;     // 20261031 ZJH 没接作业或作业忙：不动
    if (m_pQueuedBacktest) {   // 20261011 ZJH 排着的回测先跑
        const std::unique_ptr<BacktestRequest> pReq = std::move(m_pQueuedBacktest);  // 20261031 ZJH 取出排着的回测请求
        if (!m_pJob->startBacktest(*pReq)) {   // 20261011 ZJH 空着还拒（不该发生）：按没生效收尾
            discardCandidate(m_pending.build, m_hooks.strRecipesDir);                // 20261031 ZJH 删掉候选
            m_pending = Pending();             // 20261031 ZJH 在途训练清掉
            flushGenDefer();                   // 20261112 ZJH P1b：没生效——延迟登记的草稿步补压
            // 20261031 ZJH 错误级提示：回测没能开始
            emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "回测没能开始"), 3);
            emit trainFinished(false);         // 20261031 ZJH 通知页面与宿主：训练结束、没生效
        }
        return;              // 20261031 ZJH 一次只开一件
    }
    if (m_pQueuedRevert) {   // 20261011 ZJH 再是排着的撤回
        const std::unique_ptr<EvalTarget> pT = std::move(m_pQueuedRevert);  // 20261031 ZJH 取出排着的撤回评估
        m_nRevertToken = ++m_nEvalToken;  // 20261031 ZJH 撤回这次评估的请求号
        if (!m_pJob->startEval(*pT, m_hoRevertImage, m_nRevertToken)) {     // 20261031 ZJH 发评估，发不出就作罢
            m_revert = PendingRevert();   // 20261031 ZJH 在途撤回清掉
            m_nRevertToken = 0;           // 20261031 ZJH 撤回请求号清掉
            // 20261031 ZJH 错误级提示：撤回没能开始
            emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "撤回没能开始"), 3);
            emit revertFinished(false);   // 20261031 ZJH 通知页面与宿主：撤回结束、没成
        }
        return;             // 20261031 ZJH 一次只开一件
    }
    if (m_pQueuedPreview) {   // 20261104 ZJH P5-6b 排着的涂抹预览（还新鲜才发）
        const std::unique_ptr<EvalTarget> pT = std::move(m_pQueuedPreview);   // 20261104 ZJH 取出
        const CandidateBuild build = m_queuedPreviewBuild;                    // 20261104 ZJH 它的候选
        m_queuedPreviewBuild = CandidateBuild();
        if (m_nQueuedPreviewSerial == m_nMaskSerial && m_bMaskSession && current() && current()->key() == m_strSessionKey) {
            startPreviewEval(*pT, build, m_nQueuedPreviewSerial);
            return;               // 20261104 ZJH 一次只开一件
        }
        discardCandidate(build, m_hooks.strRecipesDir);   // 20261104 ZJH 过时了：删
    }
    if (m_bEvalPending) {   // 20261011 ZJH 最后补欠着的评估
        m_bEvalPending = false;  // 20261031 ZJH 欠着的清掉
        startEvalCurrent();      // 20261031 ZJH 补评一次
    }
}

// ---------------------------------------------------------------- 草稿

// 20261031 ZJH 模型框画好或改好：记进草稿，登记一步可撤销
void TemplatePageController::onRoiDrawn(const QVariantMap& roi) {
    if (!current()) return;  // 20261031 ZJH 没选中：不记
    if (current()->eKind == TrainKind::Locator) {   // 20261105 ZJH P6-2 几何定位：不进草稿，直接写这个搜索框（改了就生效、进撤销栈、重评）
        const QString strKey = locatorRoi();          // 20261105 ZJH 正在改的那个框
        // 20261105 ZJH P6 评审 2：形状要对得上这个框（圆要 radius、旋转矩形要 phi、轴向矩形要 r1）——对不上不写
        // （右栏刚把 Blob 的 shape 换了、手柄还挂在旧形状上时松手：写进去的是错形状的框）
        const QString strParamShape = specOf(strKey).lstEnumText.value(0);   // 20261110 ZJH 参数的形状
        const QString strShape = strParamShape.isEmpty() ? strParamShape : currentRoiShape();   // 20261105 ZJH 这个框的形状（20261110 ZJH 图上摆的那个：rect1 跟着转过的基准摆成 rect2）
        const bool bShapeOk = strShape == QLatin1String("circle") ? roi.contains(QStringLiteral("radius"))
                              : strShape == QLatin1String("rect2") ? roi.contains(QStringLiteral("phi"))
                              : strShape == QLatin1String("rect1") ? roi.contains(QStringLiteral("r1"))
                                                                   : true;
        if (!bShapeOk) return;
        QVariantMap roiIn = roi;   // 20261110 ZJH 要写的那一份
        // 20261110 ZJH 找线第一次拖框：拖出来的是轴向的框（phi = 0、len1 = 半宽）；找线沿 len1 找边，人框一条竖边时拖的是竖长条——
        // 按长边定线的方向（竖长条 = 竖线），不用再去转框。之后挂了手柄人自己转的不动它
        if (boxMissing() && current()->strToolType == QLatin1String("FitLine") && strShape == QLatin1String("rect2")
            && std::abs(roiIn.value(QStringLiteral("phi")).toDouble()) < 1e-9
            && roiIn.value(QStringLiteral("len2")).toDouble() > roiIn.value(QStringLiteral("len1")).toDouble()) {
            const double dLen1 = roiIn.value(QStringLiteral("len1")).toDouble();   // 原来的半宽
            roiIn.insert(QStringLiteral("len1"), roiIn.value(QStringLiteral("len2")));
            roiIn.insert(QStringLiteral("len2"), dLen1);
            roiIn.insert(QStringLiteral("phi"), 1.5707963267948966);   // 90°：长轴竖着
        }
        // 20261110 ZJH Mark 工具链走查：跟着 Mark 基准走的链上工具——图上画的框换回参考系再写（原样写，工具就在另一处找）
        HalconCpp::HHomMat2D hoBase;   // 20261110 ZJH 这一帧的基准
        const int nBase = locatorBaseState(&hoBase);
        if (nBase < 0) {   // 20261110 ZJH 上游这一帧没定到：换算不了，不写（写进去的是错的坐标）
            emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "「%1」跟着 Mark 的定位走，这张图上 Mark 没找到，框不了：先让 Mark 找到（换一张图或调 Mark）")
                             .arg(current()->strNode), 2);
            emit changed();   // 20261110 ZJH 页面把手柄放回原处
            return;
        }
        if (nBase == 1) {
            bool bBoxed = false;   // 20261110 ZJH rect1 被人转过、按外接框写的（这里不另提示）
            const QVariantMap roiWrite = vision::roiToBase(strParamShape, vision::RoiShown{strShape, roiIn}, hoBase, &bBoxed);
            const QVariantMap roiNow = m_onlineModel.value(strKey).toMap();   // 20261110 ZJH 参数此刻的值
            bool bSame = roiNow.keys() == roiWrite.keys();   // 20261110 ZJH 来回换算只差舍入：不写（不白记一步、不白重评）
            for (auto it = roiWrite.constBegin(); bSame && it != roiWrite.constEnd(); ++it) {
                bSame = std::abs(it.value().toDouble() - roiNow.value(it.key()).toDouble()) <= 1e-6;
            }
            if (!strKey.isEmpty() && !bSame) setLive(strKey, roiWrite);
            return;
        }
        // 20261105 ZJH 没变不写（停住与松手都会报）；20261110 ZJH 从没设过的框：与缺省一样也写（人就是要这个框）
        if (!strKey.isEmpty() && (m_onlineModel.value(strKey).toMap() != roiIn || boxMissing())) setLive(strKey, roiIn);
        return;
    }
    const bool bHad = m_mapDraft.contains(m_strSelected);              // 20261025 ZJH P2-b4b2：改之前有没有草稿（撤销换回它）
    const TemplateDraft before = m_mapDraft.value(m_strSelected);      // 20261025 ZJH 改之前那份草稿（没有 = 空草稿）
    TemplateDraft& d = m_mapDraft[m_strSelected];                      // 20261031 ZJH 这条的草稿，没有就新建
    d.bRoi = true;  // 20261031 ZJH 草稿里改过框
    d.roi = roi;    // 20261031 ZJH 记下新框
    markDraftPicture(d);   // 20261112 ZJH P1c R2：在合成图上拖的框，坐标在那张图里：记成按合成图做的
    // 20261025 ZJH 停住 / 松手都写一次：同一条模板的框 1 s 内连着改合成一步
    recordDraftStep(QCoreApplication::translate("quartz::ui::TemplatePageController", "框模板「%1」").arg(entryTitle(*current())), m_strSelected, bHad, before,
                    QStringLiteral("tpldraft/") + m_strSelected + QStringLiteral("/roi"));
    emit changed();  // 20261031 ZJH 通知页面刷新
}

// 20261031 ZJH 掩模会话完成：空区域表示清空掩模，其余记进草稿
void TemplatePageController::onMaskFinished(const HalconCpp::HRegion& hoMask) {
    if (!current()) return;  // 20261031 ZJH 没选中：不记
    const bool bHad = m_mapDraft.contains(m_strSelected);              // 20261025 ZJH P2-b4b2：改之前有没有草稿
    const TemplateDraft before = m_mapDraft.value(m_strSelected);      // 20261025 ZJH 改之前那份草稿
    TemplateDraft& d = m_mapDraft[m_strSelected];                      // 20261031 ZJH 这条的草稿，没有就新建
    if (regionAreaOf(hoMask) <= 0) {   // 20261011 ZJH 空区域 = 清空掩模
        d.bMask = false;               // 20261031 ZJH 草稿里没有掩模
        d.bMaskCleared = true;         // 20261031 ZJH 标记清空掩模
        d.hoMask = HalconCpp::HRegion();  // 20261031 ZJH 清掉掩模区域
    } else {  // 20261031 ZJH 有区域
        d.bMask = true;                   // 20261031 ZJH 草稿里有掩模
        d.bMaskCleared = false;           // 20261031 ZJH 不是清空
        d.hoMask = hoMask;                // 20261031 ZJH 记下新掩模
    }
    markDraftPicture(d);   // 20261112 ZJH P1c R2：在合成图上涂的掩模，同样记成按合成图做的
    // 20261031 ZJH 登记一步草稿撤销
    recordDraftStep(QCoreApplication::translate("quartz::ui::TemplatePageController", "改模板「%1」的掩模").arg(entryTitle(*current())), m_strSelected, bHad, before);
    emit changed();                       // 20261031 ZJH 通知页面刷新
}

// 20261031 ZJH 负区域会话完成：空区域表示清空负区域，其余记进草稿
void TemplatePageController::onClutterFinished(const HalconCpp::HRegion& hoClutter) {
    if (!current()) return;  // 20261031 ZJH 没选中：不记
    const bool bHad = m_mapDraft.contains(m_strSelected);              // 20261025 ZJH P2-b4b2：改之前有没有草稿
    const TemplateDraft before = m_mapDraft.value(m_strSelected);      // 20261025 ZJH 改之前那份草稿
    TemplateDraft& d = m_mapDraft[m_strSelected];                      // 20261031 ZJH 这条的草稿，没有就新建
    if (regionAreaOf(hoClutter) <= 0) {   // 20261011 ZJH Q2c-T10 空区域 = 清空负区域
        d.bClutter = false;               // 20261031 ZJH 草稿里没有负区域
        d.bClutterCleared = true;         // 20261031 ZJH 标记清空负区域
        d.hoClutter = HalconCpp::HRegion();  // 20261031 ZJH 清掉负区域
    } else {  // 20261031 ZJH 有区域
        d.bClutter = true;                   // 20261031 ZJH 草稿里有负区域
        d.bClutterCleared = false;           // 20261031 ZJH 不是清空
        d.hoClutter = hoClutter;             // 20261031 ZJH 记下新负区域
    }
    markDraftPicture(d);   // 20261112 ZJH P1c R2：同上，负区域
    // 20261031 ZJH 登记一步草稿撤销
    recordDraftStep(QCoreApplication::translate("quartz::ui::TemplatePageController", "改模板「%1」的负区域").arg(entryTitle(*current())), m_strSelected, bHad, before);
    emit changed();  // 20261031 ZJH 通知页面刷新
}

// 20261104 ZJH P5-6 掩模涂抹：两层一起进草稿（见头文件）
void TemplatePageController::setMaskLayers(const HalconCpp::HRegion& hoMask, const HalconCpp::HRegion& hoClutter, const QString& strStep, const QString& strMergeKey) {
    if (!current()) return;                                  // 20261104 ZJH 没选中：不记
    const bool bMaskKey = maskCapable();                     // 20261104 ZJH 这一条有掩模键
    const bool bClutterKey = clutterCapable();               // 20261104 ZJH 这一条有负区域键
    HalconCpp::HRegion hoOldMask, hoOldClutter;              // 20261104 ZJH 此刻该画的两层（草稿的，否则线上的）
    const bool bOldMask = currentMaskRegion(&hoOldMask);
    const bool bOldClutter = currentClutterRegion(&hoOldClutter);
    // 20261104 ZJH 哪一层真变了（没有那个键的层不管）
    const bool bMaskChanged = bMaskKey && !sameRegionAs(hoMask, true, hoOldMask, bOldMask);
    const bool bClutterChanged = bClutterKey && !sameRegionAs(hoClutter, true, hoOldClutter, bOldClutter);
    if (!bMaskChanged && !bClutterChanged) return;           // 20261104 ZJH 都没变（关注涂在空白上、同一张再贴一次）：不记步、不重训
    const bool bHad = m_mapDraft.contains(m_strSelected);    // 20261104 ZJH 改之前有没有草稿（撤销放回）
    const TemplateDraft before = m_mapDraft.value(m_strSelected);   // 20261104 ZJH 改之前那份草稿
    TemplateDraft& d = m_mapDraft[m_strSelected];            // 20261104 ZJH 这条的草稿，没有就新建
    if (bMaskChanged) {                                      // 20261104 ZJH 掩模层
        const bool bHave = regionAreaOf(hoMask) > 0;         // 20261104 ZJH 还有内容
        d.bMask = bHave;                                     // 20261104 ZJH 有 = 草稿里的掩模
        d.bMaskCleared = !bHave;                             // 20261104 ZJH 没了 = 清空（训练时写空）
        d.hoMask = bHave ? hoMask : HalconCpp::HRegion();
    }
    if (bClutterChanged) {                                   // 20261104 ZJH 负区域层
        const bool bHave = regionAreaOf(hoClutter) > 0;
        d.bClutter = bHave;
        d.bClutterCleared = !bHave;
        d.hoClutter = bHave ? hoClutter : HalconCpp::HRegion();
    }
    markDraftPicture(d);   // 20261112 ZJH P1c R2：两层涂抹同样记成按合成图做的
    // 20261104 ZJH 一步撤销（再调最近一笔：同键 1 s 内合成一步）；步名带上模板名（同「改模板「X」的掩模」）
    recordDraftStep(QCoreApplication::translate("quartz::ui::TemplatePageController", "模板「%1」：%2").arg(entryTitle(*current()), strStep), m_strSelected, bHad, before, strMergeKey);
    // 20261104 ZJH 正在训这一条（上一笔触发的重训还没回来）：记下草稿又动过——写入时不清草稿（不然训练期间涂的这几笔被一起清掉）
    if (m_pending.bActive && m_pending.entry.key() == m_strSelected) m_pending.bDraftMoved = true;
    // 20261104 ZJH 改了就生效（用户「改了就生效，不要应用按钮」）：调机态在训练图 / 调机图上马上重训（防抖合并连着的几笔，同建模参数那一路）
    if (m_bLiveRetrain) {
        if (liveRetrainImageOk()) {                          // 20261104 ZJH 眼前是训练图 / 调机图
            // 20261104 ZJH P5-6b 涂抹段里：先预览、停手再正式训（一段只留一版）；不在段里（用例、别的入口）照旧马上重训
            // 20261104 ZJH 评审 2：段开着却在别的条目上（撤销把选中换了过来）：先收那一段、在这一条上重开
            if (m_bMaskSession && m_strSessionKey != m_strSelected) {
                setMaskSession(false);
                setMaskSession(true);
            }
            if (m_bMaskSession && m_strSessionKey == m_strSelected) onMaskDraftChanged();
            else scheduleRetrain();
        } else {                                             // 20261104 ZJH 眼前这张会变：只进草稿（同建模参数，评审 S1）
            m_retrainTimer.stop();
            emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "改动进了草稿：换回「训练图」或工位的调机图才会马上重训（或点「训练」用眼前这张图训）"), 2);
        }
    }
    emit changed();                                          // 20261104 ZJH 通知页面刷新
}

// 20261104 ZJH P5-6 这一条有没有掩模 / 负区域键（多模板那一份两样都有）
bool TemplatePageController::maskCapable() const {
    const TemplateEntry* pE = current();
    return pE && pE->eKind == TrainKind::Template && (pE->nTemplate >= 0 || !currentKeys().strMaskKey.isEmpty());
}
bool TemplatePageController::clutterCapable() const {
    const TemplateEntry* pE = current();
    return pE && pE->eKind == TrainKind::Template && (pE->nTemplate >= 0 || !currentKeys().strClutterKey.isEmpty());
}

// 20261102 ZJH 单击设原点：进草稿（训练生效；U2 删 BV 后没有「参考点直接写进方案」那一路）
void TemplatePageController::onOriginClicked(double dRow, double dCol) {
    const TemplateEntry* pE = current();  // 20261031 ZJH 选中的条目
    if (!pE) return;          // 20261031 ZJH 没选中：不设
    const TrainKeys keys = trainKeysOf(pE->strToolType, m_registry.paramSpecs(pE->strToolType));  // 20261031 ZJH 条目的键集
    if (!keys.bOrigin) return;         // 20261031 ZJH 这类节点没有原点
    const bool bHad = m_mapDraft.contains(m_strSelected);              // 20261025 ZJH P2-b4b2：改之前有没有草稿
    const TemplateDraft before = m_mapDraft.value(m_strSelected);      // 20261025 ZJH 改之前那份草稿
    TemplateDraft& d = m_mapDraft[m_strSelected];                      // 20261031 ZJH 这条的草稿，没有就新建
    d.bOrigin = true;  // 20261031 ZJH 草稿里设了原点
    d.dOriginRow = dRow;  // 20261031 ZJH 原点行
    d.dOriginCol = dCol;  // 20261031 ZJH 原点列
    markDraftPicture(d);  // 20261112 ZJH P1c R2：在合成图上点的原点，同样记成按合成图做的
    // 20261031 ZJH 登记一步草稿撤销
    recordDraftStep(QCoreApplication::translate("quartz::ui::TemplatePageController", "设模板「%1」的定位点").arg(entryTitle(*pE)), m_strSelected, bHad, before);
    emit changed();       // 20261031 ZJH 通知页面刷新
}

// 20261031 ZJH 草稿里改一个建模键，值回到线上那个数就从草稿拿掉
void TemplatePageController::setDraftModelParam(const QString& strKey, const QVariant& value) {
    if (!current()) return;  // 20261031 ZJH 没选中：不改
    const bool bHad = m_mapDraft.contains(m_strSelected);              // 20261025 ZJH P2-b4b2：改之前有没有草稿
    const TemplateDraft before = m_mapDraft.value(m_strSelected);      // 20261025 ZJH 改之前那份草稿
    // 20261026 ZJH P2-t1（裁定 P2t-1）：值回到线上那个数就从草稿里拿掉——取消勾又勾回「自动」不留「已改未训练」，方案逐字节不变
    const QVariant varOnline = m_onlineModel.value(strKey);   // 20261026 ZJH 线上值
    bool bNumA = false, bNumB = false;                         // 20261026 ZJH 两边是不是数
    const double dOnline = varOnline.toDouble(&bNumA);         // 20261031 ZJH 线上值按数读
    const double dNew = value.toDouble(&bNumB);                // 20261031 ZJH 新值按数读
    // 20261031 ZJH 两边都是数按误差比，否则按原值比
    const bool bSameAsOnline = varOnline.isValid() && ((bNumA && bNumB) ? std::abs(dOnline - dNew) < 1e-12 : varOnline == value);
    if (bSameAsOnline) {   // 20261031 ZJH 回到线上值：从草稿拿掉
        m_mapDraft[m_strSelected].modelParams.remove(strKey);
    } else {               // 20261031 ZJH 不同：记进草稿
        TemplateDraft& dModel = m_mapDraft[m_strSelected];   // 20261112 ZJH 这条的草稿
        dModel.modelParams.insert(strKey, value);            // 20261031 ZJH 记进草稿
        markDraftPicture(dModel);                            // 20261112 ZJH P1c R2：在合成图上改的建模键，同样记成按合成图做的
    }
    // 20261025 ZJH 数值框连着拖：同一条模板同一个键 1 s 内合成一步
    recordDraftStep(QCoreApplication::translate("quartz::ui::TemplatePageController", "改模板「%1」草稿里的%2").arg(entryTitle(*current()), specLabel(strKey)), m_strSelected, bHad, before,
                    QStringLiteral("tpldraft/") + m_strSelected + QLatin1Char('/') + strKey);
    // 20261026 ZJH P2-t4（D-p）：调机态改了马上重训（防抖合并连着的几下）；值回到线上（草稿没改动）不训、排着的也撤掉
    if (m_bLiveRetrain) {
        if (!draft().dirty()) {      // 20261031 ZJH 草稿里已没有改动
            m_retrainTimer.stop();   // 20261026 ZJH 值回到线上：排着的撤掉
        } else if (liveRetrainImageOk()) {  // 20261031 ZJH 眼前是训练图（20261103 ZJH U4：或工位钉住的调机图）
            scheduleRetrain();       // 20261026 ZJH 在训练图上：马上重训
        } else {                     // 20261031 ZJH 眼前是会变的当前帧、最近 NG 图或本地文件
            // 20261026 ZJH 评审 S1：眼前这张会变——重训会拿它当训练图换掉线上模型：只进草稿
            m_retrainTimer.stop();
            // 20261031 ZJH 警示级提示：只进草稿，换回训练图才马上重训
            emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "改动进了草稿：换回「训练图」或工位的调机图才会马上重训（或点「训练」用眼前这张图训）"), 2);
        }
    }
    emit changed();  // 20261031 ZJH 通知页面刷新
}

// 20261031 ZJH 开关改了马上重训，页面在调机态开、生产态关
void TemplatePageController::setLiveRetrain(bool bOn) {
    m_bLiveRetrain = bOn;              // 20261031 ZJH 记下开关
    if (!bOn) m_retrainTimer.stop();   // 20261026 ZJH 关掉：排着的不训
    if (!bOn) {                        // 20261104 ZJH P5-6b：预览与停手正式训也停（改动留在草稿）
        m_commitTimer.stop();
        m_bSessionUncommitted = false;
        discardPreview();
        dropPreviewDisplay();          // 20261104 ZJH 评审 3：画面换回线上那份
    }
}

// ---------------------------------------------------------------- 20261104 ZJH P5-6b 涂抹段（一段涂抹只留一版，见头文件 setMaskSession）

// 20261104 ZJH 开 / 关涂抹段。关：预览收掉；段里有还没正式训的笔就马上正式训一次（同停手到点；忙着由防抖再等）
void TemplatePageController::setMaskSession(bool bOn) {
    if (bOn) {
        if (m_bMaskSession && m_strSessionKey == m_strSelected) return;   // 20261104 ZJH 已开在这一条上
        if (m_bMaskSession) setMaskSession(false);                        // 20261104 ZJH 开在别的条目上（宿主没先关）：先收上一段
        m_bMaskSession = true;                                            // 20261104 ZJH 开
        m_strSessionKey = m_strSelected;                                  // 20261104 ZJH 记下在哪一条上
        m_bSessionUncommitted = false;                                    // 20261104 ZJH 还没涂
        return;
    }
    if (!m_bMaskSession) return;                    // 20261104 ZJH 本来就没开
    const bool bCommit = m_bSessionUncommitted;     // 20261104 ZJH 段里有还没正式训的笔
    const QString strKey = m_strSessionKey;         // 20261104 ZJH 段在哪一条上
    m_commitTimer.stop();                           // 20261104 ZJH 停手计时撤掉（下面要训就当场训）
    discardPreview();                               // 20261104 ZJH 预览收掉（画面先留着，训完按线上重评）
    m_bMaskSession = false;                         // 20261104 ZJH 关
    m_strSessionKey.clear();
    m_bSessionUncommitted = false;
    if (bCommit && m_bLiveRetrain && m_strSelected == strKey && current()) {   // 20261104 ZJH 还在这一条上、调机态
        m_strRetrainKey = m_strSelected;            // 20261104 ZJH 训这一条
        onRetrainTimer();                           // 20261104 ZJH 同防抖到点（草稿没变 / 图不能训就作罢；忙着它自己再等）
        // 20261104 ZJH 训不成（眼前的图不能训、草稿又回到线上那样）：画着的预览换回线上那份
        if (!m_pending.bActive && !m_retrainTimer.isActive()) dropPreviewDisplay();
        return;
    }
    // 20261104 ZJH 评审 2：段里有没训的笔、却已经不在那一条上（撤销把选中换走了）：说一句，改动留在那一条的草稿里
    if (bCommit && m_strSelected != strKey && m_mapDraft.value(strKey).dirty()) {
        emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "「%1」涂的还没训练：回到那一条点「训练」").arg(strKey), 2);
    }
    dropPreviewDisplay();                           // 20261104 ZJH 不训：画着的预览换回线上那份
}

// 20261104 ZJH 画面上是预览：换回线上那份（训练过的重评；没训练过的没有可评的，清掉评估）
void TemplatePageController::dropPreviewDisplay() {
    if (!m_bPreviewShown) return;                   // 20261104 ZJH 画的本来就是线上那份
    m_bPreviewShown = false;                        // 20261104 ZJH 不再说是预览
    if (isTrained(m_onlineModel)) {
        startEvalCurrent();                         // 20261104 ZJH 评线上那份（作业忙就欠着）
    } else {
        m_lastEval = EvalOutcome();                 // 20261104 ZJH 没有线上模型：清掉评估
        emit imageReady();                          // 20261104 ZJH 通知页面重画
    }
}

// 20261104 ZJH 用例：预览排着 / 在写 / 排着评 / 在评
bool TemplatePageController::maskPreviewPending() const {
    return m_previewTimer.isActive() || m_pPreviewWrite || m_pQueuedPreview || m_nPreviewToken != 0;
}

// 20261104 ZJH 涂抹段里草稿变了（涂了一笔、撤 / 重做了一笔）：在路上的预览过时；停手一会儿预览，再久一点正式训
void TemplatePageController::onMaskDraftChanged(bool bFromUndo) {
    ++m_nMaskSerial;                             // 20261104 ZJH 草稿换了一份
    m_previewTimer.start(kRetrainDebounceMs);    // 20261104 ZJH 停手 0.6 s 先预览（又回到线上那样时预览那一下改画线上那份）
    m_retrainTimer.stop();                       // 20261104 ZJH 段里不走「马上重训」（收尾那一次会把整份草稿一起训进去）
    m_bSessionUncommitted = draft().dirty();     // 20261104 ZJH 评审 1：草稿回到线上那样就不欠训
    // 20261104 ZJH 评审 1：涂了一笔才重新计停手；撤 / 重做只预览、计时撤掉（不然停手到点正式训会截掉重做，撤掉的训练步也会被训回来），段结束再补训
    if (bFromUndo || !m_bSessionUncommitted) m_commitTimer.stop();
    else m_commitTimer.start(m_nCommitIdleMs);
}

// 20261104 ZJH 预览防抖到点：段还开在这一条上、能训、不忙才写预览候选
void TemplatePageController::onPreviewTimer() {
    if (!m_bMaskSession || m_strSessionKey != m_strSelected || !current() || !m_bLiveRetrain) return;   // 20261104 ZJH 段关了 / 换了条目 / 关了自动
    if (!liveRetrainImageOk() || !m_hoImage.IsInitialized() || !m_pJob) return;   // 20261104 ZJH 眼前这张不能训 / 没图 / 没评估器
    if (busy()) {                                // 20261104 ZJH 正式训练 / 撤回在途：等它（回来按最新草稿再看）
        m_previewTimer.start(kRetrainDebounceMs / 2);
        return;
    }
    if (!draft().dirty()) {                      // 20261104 ZJH 又涂回线上那样：不预览，画线上那份
        discardPreview();
        dropPreviewDisplay();
        return;
    }
    startPreview();                              // 20261104 ZJH 写预览候选
}

// 20261104 ZJH 写预览候选（IO 线程；同 train() 写候选那一段，但标签是预览序号、不登记版本、写完不回测）
void TemplatePageController::startPreview() {
    const TemplateEntry* pE = current();         // 20261104 ZJH 选中的条目
    if (!pE) return;
    if (m_pPreviewWrite) {                       // 20261104 ZJH 上一份还在写：作废（写完由后到的一方删）
        discardWrite(m_pPreviewWrite);
        m_pPreviewWrite.reset();
    }
    const TemplateEntry e = *pE;                                                              // 20261104 ZJH 拷一份进 IO 线程
    const TrainKeys keys = trainKeysOf(e.strToolType, m_registry.paramSpecs(e.strToolType));  // 20261104 ZJH 条目的键集
    const TemplateDraft d = draft();                                                          // 20261104 ZJH 此刻的草稿
    const CandidateImage img{m_hoImage, m_strImageFile, m_strImageLabel};                     // 20261104 ZJH 眼前这张图
    const QVariantMap onlineModel = m_onlineModel;                                            // 20261104 ZJH 线上建模键（候选从它改）
    const QString strRecipes = m_hooks.strRecipesDir;                                         // 20261104 ZJH recipes 目录
    const QString strPrefix = assetPrefixFor(e);                                              // 20261104 ZJH 资产前缀
    // 20261104 ZJH 标签：预览序号 + 毫秒时刻（版本标签只到秒，一秒里预览两次会撞名；「p」开头一眼认得出是临时的）
    const QString strTag = QStringLiteral("p%1-%2").arg(++m_nPreviewSeq).arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd'T'HHmmsszzz")));
    const quint64 nSerial = m_nMaskSerial;       // 20261104 ZJH 按哪一刻的草稿写的（回来对不上就丢）
    const auto pWrite = std::make_shared<CandidateWrite>();   // 20261104 ZJH 这次写（界面线程与 IO 线程共用）
    m_pPreviewWrite = pWrite;
    TemplatePageController* const pSelf = this;  // 20261104 ZJH 只抄进收尾，绝不在 IO 线程上解引用
    m_io.post(
        [pWrite, e, keys, onlineModel, d, img, strRecipes, strPrefix, strTag, nSerial, pSelf](const std::atomic_bool& bCancel) -> BackgroundIo::Done {
            bool bAbandon = false;               // 20261104 ZJH 开写之前就作废了：不写
            {
                const std::lock_guard<std::mutex> guard(pWrite->mtx);
                bAbandon = pWrite->bDiscarded || bCancel.load();
            }
            CandidateBuild build;                // 20261104 ZJH 写出的候选
            QString strErr;                      // 20261104 ZJH 没写成的原因
            bool bOk = false;                    // 20261104 ZJH 写成没有
            if (!bAbandon) bOk = buildCandidate(e, keys, onlineModel, d, img, strRecipes, strPrefix, 0, QDateTime::currentDateTime(), &build, &strErr, strTag);
            bool bSelfDelete = false;            // 20261104 ZJH 写的期间被作废：本线程删
            {
                const std::lock_guard<std::mutex> guard(pWrite->mtx);   // 20261104 ZJH 与作废互斥：谁后到谁删
                if (pWrite->bDiscarded) {
                    bSelfDelete = bOk;
                } else {
                    pWrite->bDone = true;
                    pWrite->bOk = bOk;
                    pWrite->build = build;
                    pWrite->strErr = strErr;
                }
            }
            if (bSelfDelete) discardCandidate(build, strRecipes);   // 20261104 ZJH 锁外删
            return [pSelf, pWrite, nSerial]() { pSelf->onPreviewWritten(pWrite, nSerial); };
        },
        [this, pWrite, nSerial](const QString& strWhy) {   // 20261104 ZJH 写候选抛了异常：按没写成收尾
            {
                const std::lock_guard<std::mutex> guard(pWrite->mtx);
                if (!pWrite->bDiscarded) {
                    pWrite->bDone = true;
                    pWrite->bOk = false;
                    pWrite->strErr = strWhy;
                }
            }
            onPreviewWritten(pWrite, nSerial);
        });
}

// 20261104 ZJH 预览候选写回来（界面线程）：还新鲜就交评估（作业忙就排着），过时就删
void TemplatePageController::onPreviewWritten(const std::shared_ptr<CandidateWrite>& pWrite, quint64 nSerial) {
    if (!pWrite || m_pPreviewWrite != pWrite) return;   // 20261104 ZJH 已作废：文件由作废那一方 / IO 线程删了
    m_pPreviewWrite.reset();                            // 20261104 ZJH 写的那一段结束
    bool bOk = false;                                   // 20261104 ZJH 写成没有
    CandidateBuild build;                               // 20261104 ZJH 写出的候选
    QString strErr;                                     // 20261104 ZJH 没写成的原因
    {
        const std::lock_guard<std::mutex> guard(pWrite->mtx);
        bOk = pWrite->bDone && pWrite->bOk;
        build = pWrite->build;
        strErr = pWrite->strErr;
    }
    if (!bOk) {                                         // 20261104 ZJH 没写成：说一句（草稿照旧，停手照样正式训）
        emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "涂抹预览没做成：%1").arg(strErr), 2);
        return;
    }
    const TemplateEntry* pE = current();                // 20261104 ZJH 选中的条目
    if (nSerial != m_nMaskSerial || !m_bMaskSession || !pE || pE->key() != m_strSessionKey || !m_pJob || !m_hoImage.IsInitialized()) {
        discardCandidate(build, m_hooks.strRecipesDir); // 20261104 ZJH 写的期间又涂了 / 段关了：没用了（新的已由防抖排上）
        return;
    }
    const EvalTarget t = evalTargetFor(*pE, build.model);   // 20261104 ZJH 候选那份在眼前这张图上的评估目标
    if (m_pJob->busy()) {                               // 20261104 ZJH 作业正忙：排着（更早排着的那份顶掉）
        discardCandidate(m_queuedPreviewBuild, m_hooks.strRecipesDir);
        m_pQueuedPreview = std::make_unique<EvalTarget>(t);
        m_queuedPreviewBuild = build;
        m_nQueuedPreviewSerial = nSerial;
        return;
    }
    startPreviewEval(t, build, nSerial);                // 20261104 ZJH 发评估
}

// 20261104 ZJH 发预览评估：它就是最新的一次评估（之前在跑的全角度诊断作废）
void TemplatePageController::startPreviewEval(const EvalTarget& t, const CandidateBuild& build, quint64 nSerial) {
    m_previewEvalBuild = build;                  // 20261104 ZJH 在评的这份
    m_nPreviewEvalSerial = nSerial;              // 20261104 ZJH 按哪一刻的草稿
    m_bPreviewEvalStale = false;                 // 20261104 ZJH 还没作废
    m_nWideToken = 0;                            // 20261104 ZJH 全角度诊断作废（预览不补）
    m_bWideWanted = false;
    m_lastEval.bWidePending = false;             // 20261104 ZJH 评审 4：效果条别一直说「正在全角度再找」
    // 20261111 ZJH 评审 S5：预览评估也是「最新一次」：记下这次发出时节点的查找个数（回来时按它收「找到」；个数变了旧列表不留，同 startEvalCurrent）
    if (const TemplateEntry* pCur = current()) {
        const int nNumNew = nodeNumMatches(*pCur);
        if (nNumNew != m_nEvalNum) m_lastEval.vecFound.clear();
        m_nEvalNum = nNumNew;
    }
    m_nPreviewToken = ++m_nEvalToken;            // 20261104 ZJH 请求号
    if (!m_pJob->startEval(t, m_hoImage, m_nPreviewToken)) {   // 20261104 ZJH 发不出：删掉、不预览
        discardCandidate(build, m_hooks.strRecipesDir);
        m_previewEvalBuild = CandidateBuild();
        m_nPreviewToken = 0;
    }
}

// 20261104 ZJH 预览全收：在写的作废、排着的丢、画着的删；在评的回来再删（评估还在读它的文件）。不动画面（m_bPreviewShown 由线上那份的评估清）
void TemplatePageController::discardPreview() {
    m_previewTimer.stop();                                   // 20261104 ZJH 排着的预览不做了
    if (m_pPreviewWrite) {                                   // 20261104 ZJH 在写的：作废
        discardWrite(m_pPreviewWrite);
        m_pPreviewWrite.reset();
    }
    m_pQueuedPreview.reset();                                // 20261104 ZJH 排着评的：丢
    discardCandidate(m_queuedPreviewBuild, m_hooks.strRecipesDir);
    m_queuedPreviewBuild = CandidateBuild();
    if (m_nPreviewToken != 0) m_bPreviewEvalStale = true;    // 20261104 ZJH 在评的：回来再删
    discardCandidate(m_previewBuild, m_hooks.strRecipesDir); // 20261104 ZJH 画着的那份的临时文件
    m_previewBuild = CandidateBuild();
}

// 20261104 ZJH 停手到点：正式训一次（同防抖到点；忙着再等一会；草稿没变 / 图不能训就作罢，改动留在草稿、段结束再试）
void TemplatePageController::onCommitTimer() {
    if (!m_bMaskSession || m_strSessionKey != m_strSelected || !current() || !m_bSessionUncommitted) return;
    if (busy()) {                                 // 20261104 ZJH 训练 / 撤回在途：等它
        m_commitTimer.start(kRetrainDebounceMs / 2);
        return;
    }
    m_strRetrainKey = m_strSelected;              // 20261104 ZJH 训这一条
    onRetrainTimer();                             // 20261104 ZJH 开训（train() 里收掉预览、清掉段里没训的标记）
}

// 20261104 ZJH 按某份建模键拼眼前这张图的评估目标（同 startEvalCurrent：门限压低拿得到低分）
EvalTarget TemplatePageController::evalTargetFor(const TemplateEntry& e, const QVariantMap& model) const {
    EvalTarget t;                                                  // 20261104 ZJH 评估目标
    const vision::StationDef* pSt = m_solution.station(e.strStation);   // 20261104 ZJH 条目所在工位
    if (pSt) {
        t.flow = pSt->flow;                                        // 20261104 ZJH 工位当前流程
        t.setStationCalibration(*pSt);                             // 20261111 ZJH P4：工位所用标定（各相机的）
    }
    t.strStation = e.strStation;                                   // 20261104 ZJH 工位名
    t.strNode = e.strNode;                                         // 20261104 ZJH 节点名
    const double dT = passThreshold(m_solution, m_registry, e);    // 20261104 ZJH 通过门限
    t.overrides = evalOverrides(m_solution, m_registry, e, model, std::max(0.2, dT / 2.0));   // 20261104 ZJH 这份建模键 + 压低的门限
    const TrainKeys keys = trainKeysOf(e.strToolType, m_registry.paramSpecs(e.strToolType));  // 20261104 ZJH 条目的键集
    t.strScoreKey = keys.strScore.isEmpty() ? QStringLiteral("score") : keys.strScore;        // 20261104 ZJH 分数字段
    t.strScoresKey = keys.strScores;                               // 20261104 ZJH 多实例分数字段
    t.dThreshold = dT;                                             // 20261104 ZJH 判过没过用的门限
    // 20261111 ZJH 评审 S5：节点要找多个（查找个数 ≠ 1）时预览那次评估也收各实例（同 startEvalCurrent；0 = 全部取规格上界），不然涂一笔就把图上「找到」的标记与个数冲掉
    const int nNum = nodeNumMatches(e);
    if (nNum != 1) t.nCollectInstances = collectCountFor(m_registry, e.strToolType, nNum);
    return t;
}

// 20261031 ZJH 开始或重新开始防抖，记下要训的条目
void TemplatePageController::scheduleRetrain() {
    m_strRetrainKey = m_strSelected;              // 20261026 ZJH 训哪条（到点换了条目就作罢）
    m_retrainTimer.start(kRetrainDebounceMs);     // 20261026 ZJH 重新计时（连着改合成一次）
}

// 20261031 ZJH 防抖到点：条目没换、作业空着、草稿有改动且眼前是训练图才训
void TemplatePageController::onRetrainTimer() {
    if (!m_bLiveRetrain || m_strRetrainKey != m_strSelected || !current()) return;   // 20261026 ZJH 关了 / 换了条目：作罢
    if (busy()) {   // 20261026 ZJH 正在评估 / 回测：等一会再看（回来的评估按旧模型，训完会重评）
        m_retrainTimer.start(kRetrainDebounceMs / 2);  // 20261031 ZJH 过半个防抖周期再看
        return;                     // 20261031 ZJH 这次先不训
    }
    if (!draft().dirty()) {         // 20261026 ZJH 值没变（又改回去了）：不训
        dropPreviewDisplay();       // 20261104 ZJH P5-6b 画着的是预览：画回线上那份
        return;
    }
    if (!liveRetrainImageOk()) return;   // 20261026 ZJH 评审 S1：防抖期间换了图——不拿别的图重训（改动留在草稿；20261103 ZJH 调机图照训）
    m_bTrainFromLive = true;    // 20261026 ZJH 评审 I6：这次是自动重训
    train();   // 20261026 ZJH 同「训练」那条路（拒绝时 message 说原因）
    m_bTrainFromLive = false;   // 20261031 ZJH 自动重训标记清掉
}

// 20261031 ZJH 放弃选中条目的草稿，登记一步可撤销
void TemplatePageController::discardDraft() {
    if (!current()) return;   // 20261025 ZJH P2-b4b2：没有选中：没有可放弃的（步名要条目标题）
    const bool bHad = m_mapDraft.contains(m_strSelected);              // 20261025 ZJH P2-b4b2：放弃之前有没有草稿（撤销放回）
    const TemplateDraft before = m_mapDraft.value(m_strSelected);      // 20261025 ZJH 放弃之前那份草稿
    m_mapDraft.remove(m_strSelected);  // 20261031 ZJH 丢掉草稿
    // 20261104 ZJH P5-6b 涂抹段里放弃：预览收掉、停手正式训撤掉，画回线上那份
    if (m_bMaskSession && m_strSessionKey == m_strSelected) {
        m_commitTimer.stop();
        m_bSessionUncommitted = false;
    }
    discardPreview();
    dropPreviewDisplay();   // 20261104 ZJH 评审 3：没训练过的条目也换掉（清掉评估）
    // 20261031 ZJH 登记一步草稿撤销，撤销时放回
    recordDraftStep(QCoreApplication::translate("quartz::ui::TemplatePageController", "放弃模板「%1」的改动").arg(entryTitle(*current())), m_strSelected, bHad, before);
    emit changed();                    // 20261031 ZJH 通知页面刷新
}

namespace {
// 20261025 ZJH P2-b4b2 评审 3：两块区域内容一样吗（读不了按不一样：宁可多压一步，不吞掉改动）
bool sameRegion(const HalconCpp::HRegion& a, const HalconCpp::HRegion& b) {
    try {               // 20261031 ZJH 比较可能抛 HALCON 异常
        return a.TestEqualRegion(b) != 0;   // 20261025 ZJH 逐像素同一块
    } catch (const HalconCpp::HException&) {  // 20261031 ZJH 比不了
        return false;   // 20261025 ZJH 未初始化 / 算子出错：按不一样
    }
}

// 20261025 ZJH P2-b4b2：两份草稿一样吗（没有 = 空草稿；区域按内容比）——一样就不压一步（停在原处又报一次、同一块掩模再「完成」、原点点同一处）
bool sameDraft(bool bHadA, const TemplateDraft& a, bool bHadB, const TemplateDraft& b) {
    if (!bHadA && !bHadB) return true;                      // 20261025 ZJH 两边都没有草稿
    if (bHadA != bHadB) return !a.dirty() && !b.dirty();   // 20261025 ZJH 一边没有：另一边也没改过才算一样
    if (a.bMask != b.bMask || (a.bMask && !sameRegion(a.hoMask, b.hoMask))) return false;                  // 20261025 ZJH 掩模
    if (a.bClutter != b.bClutter || (a.bClutter && !sameRegion(a.hoClutter, b.hoClutter))) return false;   // 20261025 ZJH 负区域
    // 20261031 ZJH 模型框、清空标记、原点与建模键逐项比
    return a.bRoi == b.bRoi && a.roi == b.roi && a.bMaskCleared == b.bMaskCleared && a.bClutterCleared == b.bClutterCleared && a.bOrigin == b.bOrigin
           && a.dOriginRow == b.dOriginRow && a.dOriginCol == b.dOriginCol && a.modelParams == b.modelParams
           && a.bOriginCleared == b.bOriginCleared && a.bFromGenerated == b.bFromGenerated;   // 20261025 ZJH 其余逐项比（20261111 ZJH S3c：撤掉原点与来源标记也比）
}
}   // namespace

// 20261031 ZJH 草稿改了一步：登记成不碰方案的反向命令，草稿没变就不压
void TemplatePageController::recordDraftStep(const QString& strText, const QString& strKey, bool bHadBefore, const TemplateDraft& before, const QString& strMergeKey) {
    if (!m_pUndoSession || (m_fnUndoRecording && !m_fnUndoRecording())) return;   // 20261025 ZJH 没接会话 / 生产态：不登记
    // 20261112 ZJH P1b 现象 B：这条草稿正在「延迟登记」（标准形状 / 装模板包起了草稿、训练还没收尾）：这一步不单独压——训练生效时只压训练那一步，
    // 没生效时 flushGenDefer 补压一条「起草稿之前 → 此刻」。这期间对同一条草稿的后续改动（放框、训练期间又拖）都折进那一条
    if (m_gen.bValid && m_gen.strKey == strKey) return;   // 20261112 ZJH P1b：正在延迟登记的这一条：本步不单独压
    const bool bHadAfter = m_mapDraft.contains(strKey);          // 20261025 ZJH 改之后有没有草稿（重做摆回它）
    const TemplateDraft after = m_mapDraft.value(strKey);        // 20261025 ZJH 改之后那份草稿
    if (sameDraft(bHadBefore, before, bHadAfter, after)) return;   // 20261025 ZJH 没变（停住在原处又报一次）：不压
    const QPointer<TemplatePageController> pSelf(this);   // 20261025 ZJH 控制器先没了：命令里什么都不做
    // 20261025 ZJH 把这一条的草稿摆成某一份（没有 = 删掉），模板页跟上（手柄重挂、掩模 / 原点重画、状态字）；
    // 方案没动，不发 restoredByUndo（那个让运行窗口重算模板状态、读版本）
    // 20261112 ZJH P1c R4：pWhy 非空时，对不上图而没放回的写一句告警（撤销 / 重做命令「做成了、有告警」，底栏照样说一声，不让人对着一步空撤发愣）
    const auto fnPut = [pSelf, strKey](bool bHad, const TemplateDraft& d, QString* pWhy) {
        if (!pSelf) return;                                  // 20261025 ZJH 控制器已析构
        TemplateDraft dPut = d;                           // 20261112 ZJH S3d：摆回去的草稿不脏就不该留「按合成图做的」标记（标记只对有内容的草稿有意义；留着会让之后在训练图上新拖的框也被拒）
        bool bPutHad = bHad;                              // 20261112 ZJH P1b：真要摆回去的有没有（下面对不上的合成图草稿会改成没有）
        if (bPutHad && !dPut.dirty()) dPut.bFromGenerated = false;   // 20261112 ZJH 不脏的草稿不留合成图标记
        // 20261112 ZJH P1b 不变式：带「按合成图做的」标记的脏草稿，框 / 掩模 / 原点都在那张合成 / 装入图的坐标系里——撤销 / 重做放回它时，眼前不是那一张图
        //（来源换成了训练图 / 调机图、或那张图已被后来的合成 / 装入图顶掉）就不放（当作没有这份草稿）：宁可不放，也不放出对不上的草稿
        if (bPutHad && dPut.dirty() && dPut.bFromGenerated) {   // 20261112 ZJH 要放回的是合成图坐标系里的脏草稿：先核对眼前是不是它那张图
            // 20261112 ZJH 眼前是合成 / 装入图、选中的就是这一条、而且就是这份草稿按它做的那一张（换代号对得上）
            const bool bOnItsPicture = pSelf->m_eSource == TplImageSource::Generated && pSelf->m_strSelected == strKey && dPut.nGenSerial == pSelf->m_nGenSerial;
            if (!bOnItsPicture) {   // 20261112 ZJH 对不上：当作没有这份草稿，不放
                bPutHad = false;    // 20261112 ZJH 不放
                // 20261112 ZJH P1c R4：说清楚为什么这一步看起来什么都没变
                if (pWhy) *pWhy = QCoreApplication::translate("quartz::ui::TemplatePageController", "这一步是在合成图上做的，眼前已不是那张图，没有可放回的内容");
            }
        }
        if (bPutHad) pSelf->m_mapDraft[strKey] = dPut;        // 20261025 ZJH 有：摆成这一份（20261112 ZJH 对不上图的合成图草稿除外，见上）
        else pSelf->m_mapDraft.remove(strKey);                // 20261025 ZJH 没有：删掉
        if (pSelf->m_strSelected != strKey) pSelf->select(strKey);   // 20261025 ZJH 撤的是别的条目的草稿：选过去让人看见撤了什么（被过滤掉选不上就照旧）
        // 20261104 ZJH P5-6b 涂抹段里撤 / 重做了一笔：重新预览、停手再正式训（模型跟着草稿走）
        if (pSelf->m_bMaskSession && pSelf->m_strSessionKey == strKey && pSelf->m_strSelected == strKey && pSelf->m_bLiveRetrain && pSelf->liveRetrainImageOk()) {
            pSelf->onMaskDraftChanged(true);   // 20261104 ZJH 评审 1：撤 / 重做只预览，不计停手
        }
        emit pSelf->draftRestoredByUndo();                   // 20261025 ZJH 模板页跟上
        emit pSelf->changed();                               // 20261025 ZJH 清单「已改未训练」、按钮
    };
    // 20261031 ZJH 登记中性命令：撤销摆回改之前、重做摆回改之后，strMergeKey 同键 1 秒内合并
    m_pUndoSession->recordNeutralAction(strText,
                                        [fnPut, bHadBefore, before](QString* pWhy) {   // 20261112 ZJH 撤销：摆回改之前（pWhy：没放回时的告警）
                                            fnPut(bHadBefore, before, pWhy);   // 20261025 ZJH 撤销：摆回改之前
                                            return true;                 // 20261025 ZJH 草稿总摆得上
                                        },
                                        [fnPut, bHadAfter, after](QString* pWhy) {   // 20261112 ZJH 重做：摆回改之后（pWhy：没放回时的告警）
                                            fnPut(bHadAfter, after, pWhy);     // 20261025 ZJH 重做：摆回改之后
                                            return true;                 // 20261025 ZJH 草稿总摆得上
                                        },
                                        strMergeKey);   // 20261025 ZJH 框 / 建模键：同键 1 s 内合一步
}

// 20261112 ZJH P1c R2：草稿在合成图上被改——记成按这张合成图做的（见头文件）
void TemplatePageController::markDraftPicture(TemplateDraft& d) const {
    if (m_eSource != TplImageSource::Generated) return;   // 20261112 ZJH 眼前不是合成 / 装入图：不打（训练图上拖的框照旧不带标记）
    d.bFromGenerated = true;                              // 20261112 ZJH 记成按合成图做的：离开这张图后撤销 / 重做 / 训练都认得出它的坐标系不是眼前的图
    d.nGenSerial = m_nGenSerial;                          // 20261112 ZJH 按的是哪一张（之后又放了新的合成图，这份就对不上了）
}

// 20261112 ZJH P1b 现象 B：起草稿时调——开始延迟登记（见头文件 GenDefer）。上一段没收尾的先补压掉；不登记（没接会话 / 生产态）就不延迟
void TemplatePageController::beginGenDefer(const QString& strKey, bool bHadBefore, const TemplateDraft& before, const QString& strText) {
    flushGenDefer();   // 20261112 ZJH 上一段还没收尾的（正常不会有）：补压它
    if (!m_pUndoSession || (m_fnUndoRecording && !m_fnUndoRecording())) return;   // 20261112 ZJH 不登记：没有栈可压，也就不用延迟
    m_gen.bValid = true;               // 20261112 ZJH 开始延迟
    m_gen.strKey = strKey;             // 20261112 ZJH 哪一条
    m_gen.bHadBefore = bHadBefore;     // 20261112 ZJH 起草稿之前有没有草稿
    m_gen.before = before;             // 20261112 ZJH 起草稿之前那份草稿
    m_gen.strText = strText;           // 20261112 ZJH 补压时的说法
}

// 20261112 ZJH P1b 现象 B：训练没生效——补压一条草稿步（起草稿之前 → 此刻），结束延迟登记
void TemplatePageController::flushGenDefer() {
    if (!m_gen.bValid) return;          // 20261112 ZJH 没有延迟中的
    const GenDefer g = m_gen;           // 20261112 ZJH 拷一份
    m_gen = GenDefer();                 // 20261112 ZJH 先清：recordDraftStep 里不再吞
    recordDraftStep(g.strText, g.strKey, g.bHadBefore, g.before);   // 20261112 ZJH 起草稿之前 → 此刻；两边都不脏时它自己不压
}

// 20261031 ZJH 选中条目的草稿，没有就给一份共用的空草稿
const TemplateDraft& TemplatePageController::draft() const {
    const auto it = m_mapDraft.constFind(m_strSelected);  // 20261031 ZJH 按选中键找草稿
    return it == m_mapDraft.cend() ? s_emptyDraft : *it;  // 20261031 ZJH 找不到给空草稿
}

// 20261110 ZJH 线上那份在这张图上找到的位置相对训练时定位点挪了多少（见头文件 matchShift）
bool TemplatePageController::evalShift(const EvalOutcome& o, double* pRow, double* pCol) const {
    const TemplateEntry* pE = current();   // 选中的条目
    if (!pE || pE->eKind != TrainKind::Template || pE->nTemplate >= 0) return false;   // 只管单模板的模板类
    if (!o.bRan || !o.bFound || !std::isfinite(o.dX) || !std::isfinite(o.dY)) return false;   // 没找到：不知道挪到哪
    // 20261112 ZJH P1b B3：别处有没有同款件要等「多找」那一次才知道——还没回来（bMultiPending）、或发不出（bMultiFailed）都按「不知道」处理，不平移
    if (o.bMultiPending || o.bMultiFailed) return false;   // 20261112 ZJH P1b B3：多找没回来 / 发不出：不平移
    // 20261112 ZJH 用户走查现象 E（最重）：红框「跟着第一个结果走」只在「图上只有这一件、它挪了位置」时才对。下面三种情况第一个结果可能是别的件，
    // 框平移过去后人拖框、或不拖直接点训练，模型就静默换成了另一个件（走查里基准偏 (−63, −66) px、方向翻转）——一律不平移，红框画在线上模型区原位：
    if (m_eSource == TplImageSource::Train) return false;           // ① 眼前就是这份模板的训练图：定位点本来就在训练时的位置，永不平移
    if (!cavitySigOf(*pE).isEmpty()) return false;                   // ② 节点示教过穴位：结果按穴号重排，第一个结果是 1 号穴那件，不一定是训练的那件
    if (o.nCount > 1 || !o.vecOthers.isEmpty()) return false;       // ③ 这次评估找到不止一个实例（含多找那一次发现图上还有别处也过门限）：认不出哪个才是训练的那件
    const QJsonObject jo = currentModelJson();   // 线上训练摘要：训练时定位点在训练图上的位置 = 训练域重心 + 偏移
    if (!jo.contains(QStringLiteral("domainCentroidRow")) || !jo.contains(QStringLiteral("domainCentroidCol"))) return false;   // 没训过 / 老摘要
    const double dRefRow = jo.value(QStringLiteral("domainCentroidRow")).toDouble() + jo.value(QStringLiteral("originRow")).toDouble();
    const double dRefCol = jo.value(QStringLiteral("domainCentroidCol")).toDouble() + jo.value(QStringLiteral("originCol")).toDouble();
    const double dRow = o.dY - dRefRow, dCol = o.dX - dRefCol;   // 挪了多少
    if (!std::isfinite(dRow) || !std::isfinite(dCol) || std::hypot(dRow, dCol) < 0.5) return false;   // 不到半个像素：就是训练图（手柄不抖）
    if (pRow) *pRow = dRow;
    if (pCol) *pCol = dCol;
    return true;
}

bool TemplatePageController::matchShift(double* pRow, double* pCol) const {
    if (draft().bRoi) return false;   // 草稿里拖过框：人在这张图上摆的，就是它
    const ShiftState s = currentShiftState();   // 20261112 ZJH P1b B3：多找没回来时沿用已确认的结论
    if (s.bShift) {                             // 20261112 ZJH 要平移：把挪多少交出去
        if (pRow) *pRow = s.dRow;               // 20261112 ZJH 行
        if (pCol) *pCol = s.dCol;               // 20261112 ZJH 列
    }
    return s.bShift;                            // 20261112 ZJH 要不要平移
}

// 20261112 ZJH P1b B3：此刻该显示的挪法（见头文件）
TemplatePageController::ShiftState TemplatePageController::currentShiftState() const {
    if (m_lastEval.bMultiPending) return m_bShiftConfirmed ? m_confirmedShift : ShiftState();   // 多找还没回来：沿用上一次已确认的（没有就不挪）
    ShiftState s;   // 20261112 ZJH 结论已到手：按这一次的评估算
    s.bShift = evalShift(m_lastEval, &s.dRow, &s.dCol);   // 20261112 ZJH 评估结果 + 线上训练摘要 → 要不要挪、挪多少
    return s;       // 20261112 ZJH 交回
}

// 20261112 ZJH P1b B3：评估结果刚变完——挪法变了就换代（页面按新位置重挂手柄），结论到手（不在等多找）就记成「已确认」
void TemplatePageController::settleShift(const ShiftState& before) {
    const ShiftState after = currentShiftState();   // 20261112 ZJH 变完之后该显示的
    // 20261112 ZJH P1c S4：用户手里有草稿框时画面画的就是草稿框，挪法变不变都不影响它——不换代（换代 = 页面重挂手柄，会把正拖到一半的手柄打断）
    const bool bDraftBoxShown = draft().bRoi;   // 20261112 ZJH 画面上画的是草稿框
    if (!bDraftBoxShown && (before.bShift != after.bShift || (after.bShift && std::hypot(after.dRow - before.dRow, after.dCol - before.dCol) > 0.25))) ++m_nLocBaseSerial;   // 20261112 ZJH 挪法变了：换代，页面重挂手柄
    if (!m_lastEval.bMultiPending) {   // 20261112 ZJH 不在等多找：这就是确认后的结论
        m_confirmedShift = after;      // 20261112 ZJH 记下已确认的挪法
        m_bShiftConfirmed = true;      // 20261112 ZJH 之后改参数重评时沿用它，直到新结论到手
    }
}

// 20261110 ZJH Mark 工具链走查：选中的几何定位条目此刻要不要按基准换算（见头文件）
int TemplatePageController::locatorBaseState(HalconCpp::HHomMat2D* pOut) const {
    const TemplateEntry* pE = current();   // 20261110 ZJH 选中的条目
    if (!pE || pE->eKind != TrainKind::Locator || m_lstLocBase.isEmpty()) return 0;   // 20261110 ZJH 不是几何定位 / 基准还没到：不换
    const vision::StationDef* pSt = m_solution.station(pE->strStation);   // 20261110 ZJH 条目所在工位
    const vision::FlowNode* pNode = pSt ? pSt->flow.node(pE->strNode) : nullptr;   // 20261110 ZJH 这个工具
    // 20261110 ZJH 不跟基准的工具（链头的找圆等）运行时就是这一帧的坐标：不换
    if (!pNode || !vision::followsBase(pNode->strType, pNode->params, &m_registry)) return 0;
    if (!vision::roiBaseShapeKnown(specOf(locatorRoi()).lstEnumText.value(0))) return 0;   // 20261110 ZJH 形状换算不了：原样
    bool bValid = m_lstLocBase.size() == 6;   // 20261110 ZJH 位姿六元组
    for (const QVariant& v : m_lstLocBase) bValid = bValid && std::isfinite(v.toDouble());   // 20261110 ZJH 上游没定到是六个 NaN
    if (!bValid) return -1;
    const HalconCpp::HHomMat2D hoBase = abi::homFromTuple(m_lstLocBase);   // 20261110 ZJH 参考系 → 这一帧
    if (abi::radiusScaleOfBase(hoBase) <= 1e-9) return -1;   // 20261110 ZJH 奇异的基准求不了逆：当没定到
    // 20261110 ZJH 单位阵（上游没有发基准的）：不换——原样读写，一位舍入都不引入（老行为逐位不变）
    const QVariantList lstId = abi::homToTuple(HalconCpp::HHomMat2D());
    bool bIdentity = true;
    for (qsizetype i = 0; i < 6; ++i) bIdentity = bIdentity && std::abs(m_lstLocBase.at(i).toDouble() - lstId.at(i).toDouble()) <= 1e-12;
    if (bIdentity) return 0;
    if (pOut) *pOut = hoBase;
    return 1;
}

// 20261031 ZJH 图上该画的模型框：草稿里的，否则线上的
QVariantMap TemplatePageController::displayRoi() const {
    const TemplateDraft& d = draft();  // 20261031 ZJH 选中条目的草稿
    if (d.bRoi) return d.roi;          // 20261031 ZJH 草稿里改过框：用草稿的
    const TemplateEntry* pE = current();  // 20261031 ZJH 选中的条目
    if (!pE) return QVariantMap();        // 20261031 ZJH 没选中：空框
    if (pE->eKind == TrainKind::Locator) {   // 20261105 ZJH P6-2 几何定位：正在改的那个搜索框
        const QVariantMap roiRef = m_onlineModel.value(locatorRoi()).toMap();   // 20261110 ZJH 参数里那一份（跟基准的工具：参考系坐标）
        HalconCpp::HHomMat2D hoBase;   // 20261110 ZJH 这一帧的基准
        // 20261110 ZJH Mark 工具链走查：跟着 Mark 基准走的链上工具——运行时按基准把框变到图上，图上摆的也得是变过去的那一份
        if (locatorBaseState(&hoBase) == 1) return vision::roiFromBase(specOf(locatorRoi()).lstEnumText.value(0), roiRef, hoBase).roi;
        return roiRef;   // 20261110 ZJH 不换：原样
    }
    if (pE->nTemplate >= 0) return m_onlineModel.value(QStringLiteral("modelRoi")).toMap();  // 20261031 ZJH 多模板：那一份的模型框
    const TrainKeys keys = trainKeysOf(pE->strToolType, m_registry.paramSpecs(pE->strToolType));  // 20261031 ZJH 条目的键集
    QVariantMap roi = m_onlineModel.value(keys.strRoiKey).toMap();                                // 20261102 ZJH 线上的模型框
    // 20261110 ZJH 用户 11-10「模板匹配结果和 ROI 框是错开的」：这张图上找到了——框平移到找到的地方（行键加行、列键加列）
    double dRow = 0.0, dCol = 0.0;
    if (matchShift(&dRow, &dCol)) {
        for (const char* pszKey : {"r1", "r2", "row"}) {
            if (roi.contains(QLatin1String(pszKey))) roi.insert(QLatin1String(pszKey), roi.value(QLatin1String(pszKey)).toDouble() + dRow);
        }
        for (const char* pszKey : {"c1", "c2", "col"}) {
            if (roi.contains(QLatin1String(pszKey))) roi.insert(QLatin1String(pszKey), roi.value(QLatin1String(pszKey)).toDouble() + dCol);
        }
    }
    return roi;
}

// 20261102 ZJH P3-1：还没有能拿去训练的模型框——口径与 train() 那一道「没训练过又没拖模型框」完全一致（两处说的是同一件事）
// 20261110 ZJH 回到调框（见头文件）
void TemplatePageController::endTestView() {
    if (!m_bTestView) return;   // 没在测试显示里
    m_bTestView = false;
    emit changed();             // 页面把手柄挂回去、框画回来
}

bool TemplatePageController::boxMissing() const {
    const TemplateEntry* pE = current();   // 20261102 ZJH 选中的条目
    // 20261110 ZJH 用户 11-10 看真软件（20 MP 图上链上找线的缺省框只有 120×40 像素、横着，对不上竖边）：几何定位的框从没设过
    //（节点参数里没有这个键 = 还是规格缺省）也算没有框——页面直接进拖框态，在要找的地方拖一个
    if (pE && pE->eKind == TrainKind::Locator) {
        const QString strKey = locatorRoi();   // 正在改的那个框
        const vision::StationDef* pSt = m_solution.station(pE->strStation);
        const vision::FlowNode* pNode = pSt ? pSt->flow.node(pE->strNode) : nullptr;
        return !strKey.isEmpty() && pNode && !pNode->params.contains(strKey);
    }
    // 20261102 ZJH 没选中、或不是要模型框的模板类（训练集 / 交付包没有模型框）：谈不上缺框
    if (!pE || pE->eKind != TrainKind::Template) return false;
    if (draft().bRoi) return false;          // 20261102 ZJH 草稿里拖过框：有框（挂手柄微调）
    return !isTrained(m_onlineModel);        // 20261102 ZJH 线上没训练过：线上那个框只是缺省值，算没有；训练过的照旧挂手柄
}

// ---------------------------------------------------------------- 训练 / 回测 / 版本

// 20261011 ZJH 用户可见的忙 = 有在途（或排着的）训练 / 撤回；作业只是在评估当前图不算——训练 / 撤回排在它后面
bool TemplatePageController::busy() const { return m_pending.bActive || m_revert.bActive; }

// 20261111 ZJH S2 修：评估作业在跑（含回测占着作业）或有评估欠着——穴位区的核对结论据此说「核对中…」
bool TemplatePageController::evalInFlight() const { return (m_pJob && m_pJob->busy()) || m_bEvalPending; }

// 20261111 ZJH S2 修：节点此刻的穴位签名（见头文件）。没有穴位（变长模式）或节点不在 = 空
QString TemplatePageController::cavitySigOf(const TemplateEntry& e) const {
    const vision::StationDef* pSt = m_solution.station(e.strStation);                  // 20261111 ZJH 条目所在工位
    const vision::FlowNode* pNode = pSt ? pSt->flow.node(e.strNode) : nullptr;         // 20261111 ZJH 节点
    if (!pNode) return QString();                                                      // 20261111 ZJH 节点不在
    const QString strCav = pNode->params.value(QStringLiteral("cavities")).toString().trimmed();   // 20261111 ZJH 穴位 JSON
    if (strCav.isEmpty()) return QString();                                            // 20261111 ZJH 没示教：没有穴位模式
    // 20261111 ZJH 穴位、容差、查找个数三样都影响结果：拼成一串
    return strCav + QLatin1Char('|') + pNode->params.value(QStringLiteral("cavityTol")).toString() + QLatin1Char('|') + pNode->params.value(QStringLiteral("numMatches")).toString();
}

// 20261111 ZJH S2 修：一次写一个节点的几个键并登记撤销（见头文件）
bool TemplatePageController::writeNodeParams(const TemplateEntry& e, const QVector<QPair<QString, QVariant>>& vecPlan, const QString& strUndoText, const QString& strMergeKey,
                                             QString* pErr, QString* pFailKey) {
    const bool bMerge = !strMergeKey.isEmpty();   // 20261111 ZJH 同键合并（容差）还是一整步
    QByteArray baBefore;   // 20261111 ZJH 一整步：改前快照（不登记时为空）
    bool bRecord = false;  // 20261111 ZJH 合并步：此刻要不要登记（先核栈外写入；认得的方案 = 此刻，登记用「事后登记」好按键合并，同 setLive）
    if (bMerge) bRecord = !undoBegin().isEmpty();
    else baBefore = undoBegin();
    bool bOk = true;       // 20261111 ZJH 键都写进去了
    for (const QPair<QString, QVariant>& kv : vecPlan) {   // 20261111 ZJH 逐键写（按计划顺序）
        QStringList lstFixes;   // 20261111 ZJH 钳位修正说明，这里不用
        QString strErr;         // 20261111 ZJH 这个键写不进的原因
        if (!m_solution.setParam(e.strStation, e.strNode, kv.first, kv.second, m_registry, &strErr, &lstFixes)) {   // 20261111 ZJH 走正规写参入口
            bOk = false;                       // 20261111 ZJH 这个键没写进去
            if (pErr) *pErr = strErr;          // 20261111 ZJH 说原因
            if (pFailKey) *pFailKey = kv.first;   // 20261111 ZJH 说是哪个键
            break;                             // 20261111 ZJH 剩下的键不再写
        }
    }
    // 20261111 ZJH 登记撤销：写进去几个就登记几个（方案没变不压）。写了一半失败也登记，撤销能把已写的键退回去
    if (bMerge) {
        if (bRecord) m_pUndoSession->recordApplied(strUndoText, strMergeKey, false);   // 20261111 ZJH 同键 1 s 内合成一步
    } else {
        undoCommit(strUndoText, baBefore);   // 20261111 ZJH 一整步
    }
    emit paramsWritten(e.strStation, e.strNode);   // 20261111 ZJH 别的参数视图跟上（设定页的查找个数）
    loadSelection();      // 20261111 ZJH 重读选中条目的线上参数
    startEvalCurrent();   // 20261111 ZJH 改了当场重评：大图上的穴位圈与核对结论都由这一次评估出（评估排队 / 去抖用作业自己那套）
    emit changed();       // 20261111 ZJH 通知页面刷新
    return bOk;           // 20261111 ZJH 键是否都写进去了
}

// 20261031 ZJH 训练：核条件、拍快照、置训练中，写候选交给 IO 线程，回来再开回测，拒绝时提示原因
bool TemplatePageController::train() {
    // 20261112 ZJH P1b 现象 B：训练真正开起来之前被拒（任何一个 return false）时，延迟登记的草稿步当场补压——和原来「草稿步留着」一致。
    // 已经有训练在途（m_pending 活着）时进来被拒是别的训练的事，不动那一段
    bool bTrainStarted = false;   // 20261112 ZJH 训练开起来了：延迟登记交给训练的收尾（undoCommitTrain / flushGenDefer）
    const auto genFlushGuard = qScopeGuard([this, &bTrainStarted] {   // 20261112 ZJH 离开 train() 时跑
        if (!bTrainStarted && !m_pending.bActive) flushGenDefer();    // 20261112 ZJH 训练没开起来、也没有别的训练在途：补压草稿步
    });
    const TemplateEntry* pE = current();  // 20261031 ZJH 选中的条目
    if (!pE || pE->eKind != TrainKind::Template) {  // 20261102 ZJH 只有模板类要训练
        // 20261031 ZJH 警示级提示：这一条不用训练
        emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "这一条不用训练"), 2);
        return false;                     // 20261031 ZJH 不训
    }
    if (!m_pJob) {            // 20261031 ZJH 没接评估器
        // 20261031 ZJH 错误级提示：没有评估器做不了回测
        emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "没有接上评估器，做不了回测"), 3);
        return false;         // 20261031 ZJH 不训
    }
    if (busy()) {             // 20261031 ZJH 作业在跑
        // 20261031 ZJH 警示级提示：等作业跑完
        emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "正在回测 / 撤回，等它跑完"), 2);
        return false;              // 20261031 ZJH 不训
    }
    if (!m_bTrainFromLive) {   // 20261111 ZJH S3 修（评审 I9）：用户点的训练（含标准形状 / 装包自动训练）先过工位闸；改了马上重训不过（同改前）
        const QString strMismatch = contextMismatchWhy();
        if (!strMismatch.isEmpty()) {
            emit message(strMismatch, 2);
            return false;
        }
    }
    const TemplateEntry e = *pE;   // 20261011 ZJH Q2c 评审 F11：框前拷一份（框里可能重列清单，pE 会悬空）
    if (!permitFor(e)) return false;              // 20261031 ZJH 没权限或框关了这条已不在：不训
    if (m_strSelected != e.key()) return false;   // 20261011 ZJH 框开着时选中换了：草稿与图都不是这一条了，作罢
    if (!m_hoImage.IsInitialized()) {             // 20261031 ZJH 没有图
        // 20261031 ZJH 警示级提示：先换一张图
        emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "没有图：先换一张训练图 / 当前帧 / 最近一张 NG 图"), 2);
        return false;  // 20261031 ZJH 不训
    }
    TemplateDraft d = draft();  // 20261031 ZJH 点训练这一刻的草稿（20261106 ZJH 位置工位首训可能补上定位点，所以不是 const）
    // 20261111 ZJH S3c（评审 N6）：草稿是按「合成 / 装入的图」做的（框 / 掩模 / 原点在那张图的坐标系里），眼前的图不是它了（换条目再回来图已退回训练图 / 调机图）：
    // 拒绝训练并说原因，不动任何状态——让人重新装一次包（或重做标准形状），或放弃草稿
    if (d.dirty() && d.bFromGenerated && m_eSource != TplImageSource::Generated) {
        emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "这份草稿是按模板包 / 标准形状的那张图做的，眼前这张图不是它：重新装一次模板包（或重做标准形状），或放弃草稿后再训"), 2);
        return false;
    }
    const bool bTrained = isTrained(m_onlineModel);  // 20261031 ZJH 线上有没有模型
    // 20261110 ZJH 用户 11-10「模板匹配结果和 ROI 框是错开的」：眼前这张图上框已经挪到找到的地方——没拖过框就按图上摆的那个训
    //（原来按训练图的老坐标在这张图上训，训的是框下面随便什么东西）。只是平移，不算「换了模型框」：定位点的偏移照旧
    // 20261112 ZJH 现象 E：matchShift 在「眼前是训练图 / 节点示教过穴位 / 评估找到不止一个实例」时交回假——这三种情况下不会采用平移后的框，
    // 只有草稿里真拖过的框（d.bRoi）才当模型区；其余（单实例、非训练图上件挪了位置）仍走这条原有路径
    // 20261112 ZJH P1c R1（评审 R1 / 主会话裁定）：训练与显示同一口径——画面上是什么框就训什么框。「多找还没回来」的情形 matchShift 自己已处理好
    //（没有已确认的结论就不平移；沿用上一次已确认的结论时，画面上画的也是平移后的框），这里不再另加「多找没回来就不采用」的闸：
    // 那会让画面画着平移后的框、训的却是线上原位那块（11-10 老问题：训的是框下面随便什么）
    const bool bShifted = !d.bRoi && matchShift(nullptr, nullptr);
    if (bShifted) {
        d.roi = displayRoi();
        d.bRoi = true;
    }
    if (!bTrained && !d.bRoi) {                      // 20261031 ZJH 没训练过又没拖模型框
        // 20261031 ZJH 警示级提示：先拖出模型框
        emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "这个模板还没训练：先在图上拖出模型框"), 2);
        return false;  // 20261031 ZJH 不训
    }
    int nMax = 0;   // 20261011 ZJH 已有最大版本号
    for (const vision::TemplateVersion& v : m_vecVersions) nMax = std::max(nMax, v.nVersion);  // 20261031 ZJH 找已有的最大版本号
    // 20261011 ZJH 线上那份没登记（第一次经本页生效，或有版本后又被属性面板改过——Q2c 评审 F10）：先把它登记成一版，撤回得了
    const bool bLegacy = bTrained && m_nOnline == 0;
    const int nVersion = bLegacy ? nMax + 2 : nMax + 1;  // 20261031 ZJH 要先登记原有那份时新版本号再往后一个
    const TrainKeys keys = trainKeysOf(e.strToolType, m_registry.paramSpecs(e.strToolType));  // 20261031 ZJH 条目的键集
    // 20261106 ZJH 现场简化 P2（用户 11-06 裁定）：位置工位（对位 / 拾取）的 Mark 第一次训练、人没设过定位点——训练前把定位点放到框里形状的中心。
    // 只做第一次：之后重训定位点跳了会把基准带偏；普通工位不做（后面挂着跟随工具）；算不出（框里没有边）就照旧用框中心
    // 20261106 ZJH 现场走查（AlignSim 标定点重画了模型框：定位点还按旧框的偏移挂在新框上，离 Mark 中心约 120 px）：训过之后这次换了模型框、
    // 没动定位点——也放回新框里形状的中心（偏移是相对框的，旧框的偏移搬到新框上没有意义）；同一个框只换图重训照旧不动
    const bool bFirstTrain = !bTrained;                                                             // 20261106 ZJH 第一次训练
    const bool bReboxed = bTrained && !bShifted && d.bRoi && d.roi != m_onlineModel.value(keys.strRoiKey).toMap();   // 20261106 ZJH 训过、这次换了模型框
    if ((bFirstTrain || bReboxed) && !d.bOrigin && keys.bOrigin && e.nTemplate < 0) {
        const vision::StationDef* pStOwn = m_solution.station(e.strStation);   // 20261106 ZJH 条目所在工位
        if (pStOwn && !vision::assemblyOwnerOf(*pStOwn).isEmpty()) {           // 20261106 ZJH 是装配的位置工位
            HalconCpp::HRegion hoMask;                                         // 20261106 ZJH 掩模（没有就留空）
            currentMaskRegion(&hoMask);
            double dRow = 0.0, dCol = 0.0;                                     // 20261106 ZJH 形状中心
            if (shapeCenterInRoi(m_hoImage, d.bRoi ? d.roi : displayRoi(), hoMask, &dRow, &dCol)) {
                d.bOrigin = true;        // 20261106 ZJH 这一次训练带上定位点
                d.dOriginRow = dRow;
                d.dOriginCol = dCol;
                emit message(bFirstTrain ? QCoreApplication::translate("quartz::ui::TemplatePageController", "第一次训练：定位点自动放到了图形中心（列 %1、行 %2）")
                                               .arg(dCol, 0, 'f', 1).arg(dRow, 0, 'f', 1)
                                         : QCoreApplication::translate("quartz::ui::TemplatePageController", "模型框换了：定位点跟着放回图形中心（列 %1、行 %2）；要放别处，在图上点一下再训练")
                                               .arg(dCol, 0, 'f', 1).arg(dRow, 0, 'f', 1), 1);
            }
        }
    }
    const CandidateImage img{m_hoImage, m_strImageFile, m_strImageLabel};                     // 20261031 ZJH 训练图及其来源文件与说法
    // 20261015 ZJH Q12c-T5 ① 界面线程：拍快照、立刻置「训练中」（busy 为真：第二次训练 / 撤回都拒、清单状态字「训练中」），写候选交给 IO 线程
    const auto pWrite = std::make_shared<CandidateWrite>();   // 20261015 ZJH 这次写候选（界面线程与 IO 线程共用）
    m_pending = Pending();                     // 20261031 ZJH 在途训练从空开始
    m_pending.bActive = true;                  // 20261031 ZJH 置训练中
    bTrainStarted = true;                      // 20261112 ZJH P1b：训练开起来了，延迟登记交给收尾（守卫不再补压）
    m_pending.entry = e;                       // 20261031 ZJH 训练的是哪条
    m_pending.pWrite = pWrite;                 // 20261015 ZJH 在写候选
    m_pending.draft = d;                       // 20261015 ZJH 点训练那一刻的草稿（回测请求的掩模用）
    m_pending.roi = d.bRoi ? d.roi : displayRoi();   // 20261015 ZJH 回测画的模型框：点训练时的（之后选中可能换了，不能回头再取）
    m_pending.bTrained = bTrained;             // 20261031 ZJH 点训练时线上有没有模型
    m_pending.hoTrain = m_hoImage;             // 20261015 ZJH 训练图（回测先跑它）
    m_pending.strTrainFile = m_strImageFile;   // 20261015 ZJH 样本里去掉它
    m_pending.strTrainLabel = m_strImageLabel;  // 20261031 ZJH 训练图的说法，界面那份随语言
    // 20261011 ZJH Q2c 评审 F15：版本说明与审计照旧中文（裁定 P6-g）——训练图的说法另记一份中文（界面那份随语言）
    // 20261101 ZJH P1-1 / P1-2：当前帧读的是图像源自己的图、本地文件，各说是哪张
    m_pending.strTrainNote = m_eSource == TplImageSource::Train      ? (m_nOnline > 0 ? QStringLiteral("训练图 v%1").arg(m_nOnline) : QStringLiteral("训练图"))   // i18n: skip
                             : m_eSource == TplImageSource::Current ? (m_strBrowseFile.isEmpty() ? QStringLiteral("当前帧")                                      // i18n: skip
                                                                                                 : QStringLiteral("图像源的图片 %1").arg(QFileInfo(m_strBrowseFile).fileName()))   // i18n: skip
                             : m_eSource == TplImageSource::LocalFile ? QStringLiteral("本地文件 %1").arg(QFileInfo(m_strBrowseFile).fileName())       // i18n: skip
                             : m_eSource == TplImageSource::Generated ? (m_strGeneratedNote.isEmpty() ? QStringLiteral("合成图") : m_strGeneratedNote)    // i18n: skip（20261111 ZJH S3）
                                                                     : QStringLiteral("最近一张 NG 图 %1").arg(QFileInfo(m_strImageFile).fileName());       // i18n: skip
    m_pending.nVersion = nVersion;  // 20261031 ZJH 生效后的版本号
    m_pending.bLegacy = bLegacy;    // 20261031 ZJH 生效前是否先登记原有那份
    m_pending.onlineModel = m_onlineModel;   // 20261031 ZJH 训练前的线上建模键
    m_pending.nGeneration = m_nGeneration;                            // 20261011 ZJH Q2c 评审 F1
    m_pending.strUser = m_hooks.fnUser ? m_hooks.fnUser() : QString();   // 20261011 ZJH Q2c 评审 F14：此刻点训练的人
    m_pending.bLive = m_bTrainFromLive;      // 20261026 ZJH P2-t4 评审 I6：自动重训（撤销不放回草稿）
    m_pending.bFromGenerated = m_eSource == TplImageSource::Generated;   // 20261111 ZJH S3c：这次训练用的是合成 / 装入的图（生效后来源切回训练图）
    m_pending.bGateWorse = m_bGateWorse;     // 20261026 ZJH P2-t3 评审：门按点训练那一刻的
    if (m_bMaskSession && m_strSessionKey == e.key()) {   // 20261104 ZJH P5-6b 涂抹段里正式训（停手到点 / 段结束 / 人点了「训练」）
        m_commitTimer.stop();                // 20261104 ZJH 不再另训
        m_bSessionUncommitted = false;       // 20261104 ZJH 这一次就是收尾那一版
        discardPreview();                    // 20261104 ZJH 预览收掉（画面先留着预览那张，训完按线上重评）
    }
    m_nProgressDone = 0;                     // 20261031 ZJH 回测进度清零
    m_nProgressTotal = 0;                    // 20261031 ZJH 回测总数清零
    // 20261015 ZJH ② IO 线程：写候选（编 PNG）、预算新文件与原有那份的指纹。活里只用按值抓进去的东西，不解引用宿主（宿主可能先析构）
    const QStringList lstOnlineFiles = modelFiles(e, m_onlineModel);   // 20261015 ZJH 原有那份的文件（登记「原有」、没改的掩模沿用时要指纹）
    const QString strRecipes = m_hooks.strRecipesDir;                   // 20261015 ZJH recipes 目录（候选文件相对它）
    // 20261015 ZJH 资产前缀（候选写在它下面）；20261026 ZJH P2-f2a（裁定 P2f2-3）：方案级工位（标定点）写共享 assets——参数不随配方，文件也不能跟着某个配方的目录走
    const QString strPrefix = assetPrefixFor(e);
    const QDateTime dtNow = QDateTime::currentDateTime();               // 20261015 ZJH 候选标签里的时刻（点训练这一刻）
    const QVariantMap onlineModel = m_onlineModel;                      // 20261015 ZJH 线上建模键（候选从它改）
    const int nDelayMs = m_nTestWriteDelayMs;                           // 20261015 ZJH 用例：写的那一段多睡
    const bool bDelayIgnoresCancel = m_bTestWriteDelayIgnoresCancel;    // 20261015 ZJH 用例：多睡时不看取消（编码停不下来）
    const TestWriteFault eFault = m_eTestWriteFault;                    // 20261015 ZJH 用例：写失败 / 抛异常
    TemplatePageController* const pSelf = this;   // 20261015 ZJH 只抄进收尾，绝不在 IO 线程上解引用（收尾只在本对象还活着时于界面线程跑）
    // 20261031 ZJH 投到 IO 线程：第一个函数写候选，交回的收尾在界面线程开回测，第二个处理异常
    m_io.post(
        [pWrite, e, keys, onlineModel, d, img, strRecipes, strPrefix, nVersion, dtNow, lstOnlineFiles, nDelayMs, bDelayIgnoresCancel, eFault,
         pSelf](const std::atomic_bool& bCancel) -> BackgroundIo::Done {
            bool bAbandon = false;   // 20261015 ZJH 开写之前就作废了（停止 / 换方案 / 析构）：不写（纯省事——写了也会被下面那道检查删掉）
            {
                const std::lock_guard<std::mutex> guard(pWrite->mtx);   // 20261015 ZJH 与作废互斥
                bAbandon = pWrite->bDiscarded || bCancel.load();        // 20261031 ZJH 已作废或宿主在停
            }
            CandidateBuild build;              // 20261015 ZJH 写出的候选
            QString strErr;                    // 20261015 ZJH 没写成的原因
            bool bOk = false;                  // 20261015 ZJH 写成没有
            QHash<QString, QString> hashMd5;   // 20261015 ZJH 预算指纹（候选从不覆盖、原有那份是此刻的内容，登记版本时直接用）
            if (!bAbandon) {   // 20261015 ZJH 开写
                // 20261015 ZJH 用例：编码慢——睡在开写之后（这期间的作废靠写完后那道检查删文件，评审 B-I2）；按片睡，缺省看取消
                for (int nSlept = 0; nSlept < nDelayMs && (bDelayIgnoresCancel || !bCancel.load()); nSlept += 10) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(10));  // 20261031 ZJH 每次睡 10 毫秒
                }
                if (eFault == TestWriteFault::Throw) throw std::runtime_error("candidate write blew up (test)");   // 20261015 ZJH 用例：走出错收尾
                if (eFault == TestWriteFault::Fail) {  // 20261031 ZJH 用例造写失败
                    strErr = QStringLiteral("candidate write failed (test)");   // 20261015 ZJH 用例：当没写成交回
                } else {     // 20261031 ZJH 正常：真写候选
                    bOk = buildCandidate(e, keys, onlineModel, d, img, strRecipes, strPrefix, nVersion, dtNow, &build, &strErr);   // 20261015 ZJH 写新文件（失败时它自己删掉已写的）
                }
                if (bOk) {   // 20261015 ZJH 写成了：预算指纹
                    try {    // 20261031 ZJH 算指纹可能抛异常
                        hashMd5 = vision::templateFileMd5s(build.lstWritten + lstOnlineFiles, strRecipes);  // 20261031 ZJH 新写的候选与原有那份文件一起算指纹
                    } catch (...) {   // 20261015 ZJH Q12c 评审 A-M6 / B-M9：写完之后再抛（几乎只会是内存不够）——先删掉写出的候选，再抛给出错收尾
                        discardCandidate(build, strRecipes);  // 20261031 ZJH 删掉刚写的候选
                        throw;  // 20261031 ZJH 照原样抛给出错收尾
                    }
                }
            }
            bool bSelfDelete = false;   // 20261015 ZJH 写的期间被作废：本线程删
            {
                const std::lock_guard<std::mutex> guard(pWrite->mtx);   // 20261015 ZJH 与作废互斥：谁后到谁删
                if (pWrite->bDiscarded) {  // 20261031 ZJH 写的期间被作废了
                    bSelfDelete = bOk;   // 20261015 ZJH 已作废：写成的由本线程删（没写成的 buildCandidate 已自己删了）
                } else {   // 20261015 ZJH 没作废：结果交给界面线程（文件归它管）
                    pWrite->bDone = true;  // 20261031 ZJH 交了
                    pWrite->bOk = bOk;     // 20261031 ZJH 写成没有
                    pWrite->build = build;  // 20261031 ZJH 写出的候选
                    pWrite->strErr = strErr;  // 20261031 ZJH 没写成的原因
                    pWrite->hashMd5 = hashMd5;                      // 20261031 ZJH 预算的指纹
                }
            }
            if (bSelfDelete) discardCandidate(build, strRecipes);   // 20261015 ZJH 锁外删
            // 20261015 ZJH ③ 界面线程：开始 / 排着回测（或按没生效收尾）
            return [pSelf, pWrite]() { pSelf->onCandidateWritten(pWrite); };
        },
        [this, pWrite](const QString& strWhy) {   // 20261015 ZJH 写候选抛了异常（不该有）：按没写成收尾，不卡在「训练中」
            {
                const std::lock_guard<std::mutex> guard(pWrite->mtx);   // 20261015 ZJH 与作废互斥
                if (!pWrite->bDiscarded) {   // 20261015 ZJH 没作废：交一个「没写成」
                    pWrite->bDone = true;    // 20261031 ZJH 交了
                    pWrite->bOk = false;     // 20261031 ZJH 没写成
                    pWrite->strErr = strWhy;  // 20261031 ZJH 原因取异常的说法
                }
            }
            onCandidateWritten(pWrite);   // 20261015 ZJH 已作废的它自己认得出、直接返回
        });
    emit changed();                       // 20261031 ZJH 通知页面：训练中
    return true;  // 20261031 ZJH 训练已开始
}

// 20261031 ZJH 用例：IO 线程是否已交回写候选的结果
bool TemplatePageController::candidateLandedForTest() const {
    if (!m_pending.pWrite) return false;   // 20261015 ZJH 不在写候选那一段
    const std::lock_guard<std::mutex> guard(m_pending.pWrite->mtx);   // 20261015 ZJH 与 IO 线程交结果互斥
    return m_pending.pWrite->bDone;   // 20261015 ZJH IO 线程交了没有
}

// 20261031 ZJH 作废在写的候选：已写完的当场删，没写完的由 IO 线程写完后删
void TemplatePageController::discardWrite(const std::shared_ptr<CandidateWrite>& pWrite) {
    if (!pWrite) return;   // 20261015 ZJH 没在写
    CandidateBuild build;   // 20261015 ZJH 已写完的候选（要删的）
    bool bDelete = false;   // 20261015 ZJH 由本方删
    {
        const std::lock_guard<std::mutex> guard(pWrite->mtx);  // 20261031 ZJH 与 IO 线程交结果互斥
        if (pWrite->bDiscarded) return;   // 20261015 ZJH 已作废过：不删第二遍
        pWrite->bDiscarded = true;        // 20261015 ZJH 作废：还没写完的，IO 线程写完看见就自己删
        bDelete = pWrite->bDone && pWrite->bOk;   // 20261015 ZJH 已写完且写成：本方删
        if (bDelete) build = pWrite->build;       // 20261031 ZJH 记下要删的候选
    }
    if (bDelete) discardCandidate(build, m_hooks.strRecipesDir);  // 20261031 ZJH 锁外删文件
}

// 20261031 ZJH 写候选回来（界面线程）：没写成按没生效收尾，写成了拼回测请求，作业忙就排着
void TemplatePageController::onCandidateWritten(const std::shared_ptr<CandidateWrite>& pWrite) {
    if (!m_pending.bActive || m_pending.pWrite != pWrite) return;   // 20261015 ZJH 这次已经收过尾（停止 / 换方案）：文件由作废那一方或 IO 线程删了
    bool bOk = false;          // 20261015 ZJH 写成没有
    QString strErr;            // 20261015 ZJH 没写成的原因
    CandidateBuild build;      // 20261015 ZJH 写出的候选
    QHash<QString, QString> hashMd5;   // 20261015 ZJH 预算的指纹
    {
        const std::lock_guard<std::mutex> guard(pWrite->mtx);  // 20261031 ZJH 与作废互斥
        bOk = pWrite->bDone && pWrite->bOk;                    // 20261031 ZJH 交了且写成才算成
        strErr = pWrite->strErr;  // 20261031 ZJH 没写成的原因
        build = pWrite->build;    // 20261031 ZJH 写出的候选
        hashMd5 = pWrite->hashMd5;  // 20261031 ZJH 预算的指纹
    }
    m_pending.pWrite.reset();   // 20261015 ZJH 写候选那一段结束
    // 20261015 ZJH Q12c 评审 B-M25 / A-M7：下面的流程、门限、样本表在回测开始这一刻取（原来在点训练时取，只差写候选的半秒）；
    // 条目、草稿、模型框、训练图、线上建模键、掩模来源一律用点训练那一刻的快照（m_pending）
    if (!bOk) {   // 20261015 ZJH 没写成：原来是 train() 当场返回假并提示；现在训练已经开始了，按「训练结束、没生效」收尾（不记回测、不审计）
        m_pending = Pending();  // 20261031 ZJH 在途训练清掉
        flushGenDefer();        // 20261112 ZJH P1b：没生效——延迟登记的草稿步补压
        dropPreviewDisplay();   // 20261104 ZJH P5-6b 评审 3：画面别停在预览上
        emit message(strErr, 3);  // 20261031 ZJH 错误级提示原因
        emit trainFinished(false);  // 20261031 ZJH 通知页面与宿主：训练结束、没生效
        startQueued();              // 20261031 ZJH 补上排着的作业
        emit changed();             // 20261031 ZJH 通知页面刷新
        return;                     // 20261031 ZJH 不再往下
    }
    // 20261111 ZJH S3 修（评审 B2）：只在这一份从没训练过（点训练时线上没模型：新增的空模板）才连启用一起写；训过的保持现值——用户刚停用的不能被训练 / 改草稿悄悄重新启用
    if (m_pending.entry.nTemplate >= 0 && !m_pending.bTrained) build.model.insert(QStringLiteral("on"), true);
    m_pending.build = build;       // 20261015 ZJH 候选归这次训练（回测完生效 / 丢弃时用）
    m_pending.hashMd5 = hashMd5;   // 20261015 ZJH 预算的指纹（登记版本时用）
    const TemplateEntry e = m_pending.entry;   // 20261015 ZJH 训练的是哪条（选中可能已换，一律按 m_pending）
    const TrainKeys keys = trainKeysOf(e.strToolType, m_registry.paramSpecs(e.strToolType));  // 20261031 ZJH 条目的键集
    const vision::StationDef* pSt = m_solution.station(e.strStation);  // 20261031 ZJH 条目所在工位
    const double dT = passThreshold(m_solution, m_registry, e);        // 20261031 ZJH 这条的通过门限
    const double dFloor = std::max(0.2, dT / 2.0);   // 20261011 ZJH 门限压低，拿得到低分（原因里要说「分数不够」）
    // 20261031 ZJH 按某份建模键拼一个评估目标，线上与候选各一个
    const auto makeTarget = [&](const QVariantMap& model) {
        EvalTarget t;  // 20261031 ZJH 评估目标
        t.flow = pSt ? pSt->flow : vision::Flow();   // 20261031 ZJH 工位当前流程，工位没了用空流程
        t.strStation = e.strStation;                 // 20261031 ZJH 工位名
        t.strNode = e.strNode;                       // 20261031 ZJH 节点名
        if (pSt) t.setStationCalibration(*pSt);                    // 20261111 ZJH P4：工位所用标定（各相机的）
        t.overrides = evalOverrides(m_solution, m_registry, e, model, dFloor);  // 20261031 ZJH 用这份建模键与压低的门限覆盖节点参数
        t.strScoreKey = keys.strScore.isEmpty() ? QStringLiteral("score") : keys.strScore;  // 20261031 ZJH 结果里的分数字段，缺省 score
        t.strScoresKey = keys.strScores;  // 20261031 ZJH 结果表里多实例时的分数字段
        t.dThreshold = dT;                // 20261031 ZJH 判过没过用的门限
        return t;  // 20261031 ZJH 交回评估目标
    };
    BacktestRequest req;                  // 20261031 ZJH 回测请求
    req.bHasOnline = m_pending.bTrained;  // 20261031 ZJH 线上有模型才跑线上那一批
    req.online = makeTarget(m_pending.onlineModel);  // 20261031 ZJH 线上那份的评估目标
    req.candidate = makeTarget(build.model);         // 20261031 ZJH 候选那份的评估目标
    req.hoTrain = m_pending.hoTrain;                 // 20261031 ZJH 训练图，回测先跑它
    req.strTrainLabel = m_pending.strTrainLabel;     // 20261031 ZJH 训练图的说法
    // 20261031 ZJH 取这个工位最近 20 张生产图，不只要 NG 图
    const RecentSamples rs = m_hooks.fnRecentImages ? m_hooks.fnRecentImages(e.strStation, 20, false) : RecentSamples();
    QStringList lstSamples = rs.lstPaths;           // 20261031 ZJH 样本路径表
    lstSamples.removeAll(m_pending.strTrainFile);   // 20261011 ZJH 训练图本身已单独核过
    req.lstSamples = lstSamples;                    // 20261031 ZJH 样本交给回测
    // 20261011 ZJH Q2c 评审 F13：样本的来历写进说明——没取到为什么、有几张不是产线拍的
    if (!rs.strProblem.isEmpty()) {
        req.strSampleNote = QCoreApplication::translate("quartz::ui::TemplatePageController", "样本没取到：%1").arg(rs.strProblem);  // 20261031 ZJH 说明里写没取到的原因
    } else if (rs.nReplay > 0) {  // 20261031 ZJH 有回放或仿真图
        // 20261031 ZJH 全是回放和部分是回放两种说法
        req.strSampleNote = rs.nReplay >= rs.lstPaths.size()
                                ? QCoreApplication::translate("quartz::ui::TemplatePageController", "样本全是回放 / 仿真图，不是产线拍的")
                                : QCoreApplication::translate("quartz::ui::TemplatePageController", "其中 %1 张是回放 / 仿真图").arg(rs.nReplay);
    }
    const TemplateDraft& d = m_pending.draft;   // 20261015 ZJH 点训练那一刻的草稿
    req.roi = m_pending.roi;                     // 20261015 ZJH 点训练那一刻的模型框
    if (d.bMask) {  // 20261031 ZJH 草稿里改过掩模
        req.bHasMask = true;                     // 20261031 ZJH 有掩模
        req.hoMask = d.hoMask;                   // 20261031 ZJH 用草稿那份
    } else if (!d.bMaskCleared && !keys.strMaskKey.isEmpty()) {  // 20261031 ZJH 没清空掩模且有掩模键：用线上那份文件
        // 20261031 ZJH 线上掩模文件：多模板用那一份的键
        const QString strMask = m_pending.onlineModel.value(e.nTemplate >= 0 ? QStringLiteral("maskFile") : keys.strMaskKey).toString();
        if (!strMask.isEmpty() && QFile::exists(absUnder(m_hooks.strRecipesDir, strMask))) {  // 20261031 ZJH 文件在才读
            try {  // 20261031 ZJH 读区域可能抛 HALCON 异常
                // 20261031 ZJH 读线上掩模区域
                req.hoMask.ReadRegion(absUnder(m_hooks.strRecipesDir, strMask).toStdString().c_str());
                req.bHasMask = true;  // 20261031 ZJH 有掩模
            } catch (HalconCpp::HException&) {  // 20261031 ZJH 读不出
                req.bHasMask = false;  // 20261031 ZJH 按没有掩模回测
            }
        }
    }
    req.strWhat = QCoreApplication::translate("quartz::ui::TemplatePageController", "工件");  // 20261102 ZJH 回测说明里找的是什么（U2 删 BV 后不再分「Mark」）
    if (m_pJob->busy()) {     // 20261031 ZJH 作业正忙
        m_pQueuedBacktest = std::make_unique<BacktestRequest>(req);   // 20261011 ZJH 作业正在评估当前图：排着，评估一回来就开跑
    } else if (!m_pJob->startBacktest(req)) {  // 20261031 ZJH 作业空着：开回测，开不成就作罢
        discardCandidate(build, m_hooks.strRecipesDir);               // 20261031 ZJH 删掉候选
        m_pending = Pending();       // 20261031 ZJH 在途训练清掉
        flushGenDefer();             // 20261112 ZJH P1b：没生效——延迟登记的草稿步补压
        // 20261031 ZJH 警示级提示：作业正忙
        emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "回测作业正忙，等它跑完"), 2);
        emit trainFinished(false);   // 20261015 ZJH Q12c-T5 训练已经开始了：按没生效收尾（原来是 train() 当场返回假）
        emit changed();              // 20261031 ZJH 通知页面刷新
        return;                      // 20261031 ZJH 不再往下
    }
    emit changed();                  // 20261031 ZJH 通知页面刷新
}

// 20261031 ZJH 停止：按在写候选、排着的回测、排着或在途的撤回、在跑的作业分别收尾
void TemplatePageController::stop() {
    // 20261015 ZJH Q12c-T5 还在写候选：作废这次写（文件由后到的一方删），按「停止」收尾——与排着的回测被停止同一条路
    if (m_pending.bActive && m_pending.pWrite) {
        discardWrite(m_pending.pWrite);  // 20261031 ZJH 作废在写的候选
        m_pending.pWrite.reset();        // 20261031 ZJH 写候选那一段结束
        BacktestInputs in;               // 20261031 ZJH 构造一份停止的回测结果
        in.bStopped = true;              // 20261031 ZJH 标成停止
        onBacktestFinished(in);          // 20261031 ZJH 按停止收尾
        return;  // 20261031 ZJH 停完
    }
    // 20261011 ZJH Q2c 评审 F3：排着的回测当场作废，按「停止」收尾（删候选、记最近一次回测、审计）。
    // 不能只置作业的停止标志：它开跑时会把标志清掉，停止就被吞了
    if (m_pQueuedBacktest) {
        m_pQueuedBacktest.reset();  // 20261031 ZJH 丢掉排着的回测
        BacktestInputs in;          // 20261031 ZJH 构造一份停止的回测结果
        in.bStopped = true;         // 20261031 ZJH 标成停止
        onBacktestFinished(in);     // 20261031 ZJH 按停止收尾
        return;                     // 20261031 ZJH 停完
    }
    if (m_pQueuedRevert) {   // 20261011 ZJH 排着的撤回：丢掉
        m_pQueuedRevert.reset();    // 20261031 ZJH 丢掉排着的撤回评估
        m_revert = PendingRevert();  // 20261031 ZJH 在途撤回清掉
        m_nRevertToken = 0;          // 20261031 ZJH 撤回请求号清掉
        // 20261031 ZJH 警示级提示：撤回已停止
        emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "撤回已停止"), 2);
        emit revertFinished(false);  // 20261031 ZJH 通知页面与宿主：撤回结束、没成
        emit changed();       // 20261031 ZJH 通知页面刷新
        return;               // 20261031 ZJH 撤回停完
    }
    if (m_revert.bActive) {   // 20261011 ZJH 在途的撤回：单张评估不看停止标志，等它回来作废
        m_revert.bCancelled = true;  // 20261031 ZJH 记成已停，回来的结果作废
        return;                      // 20261031 ZJH 等它回来再收尾
    }
    if (m_pJob) m_pJob->stop();      // 20261031 ZJH 其余：让作业停下（回测按停止收尾）
}

// 20261031 ZJH 回测作业回来：判过没过，过了就登记版本、写参数、清草稿，不过就删候选并记原因
void TemplatePageController::onBacktestFinished(const BacktestInputs& in) {
    if (!m_pending.bActive) return;  // 20261031 ZJH 没有在途训练：不该有，忽略
    const Pending p = m_pending;   // 20261011 ZJH 训练的是哪条（选中可能已换）
    m_pending = Pending();         // 20261031 ZJH 在途训练清掉
    if (p.nGeneration != m_nGeneration) {  // 20261031 ZJH 发起后换过方案
        // 20261011 ZJH Q2c 评审 F1：发起后换了方案——上一份方案的结果，作废：只删候选，不碰新方案的参数与版本库
        discardCandidate(p.build, m_hooks.strRecipesDir);
        dropGenDefer();             // 20261112 ZJH P1b：换了方案——延迟登记的草稿步丢弃（reset 已丢过，这里保险）
        // 20261031 ZJH 警示级提示：换了方案，这次作废
        emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "换了方案，这次训练作废"), 2);
        emit trainFinished(false);  // 20261031 ZJH 通知页面与宿主：训练结束、没生效
        startQueued();              // 20261031 ZJH 补上排着的作业
        emit changed();             // 20261031 ZJH 通知页面刷新
        return;                     // 20261031 ZJH 不再往下
    }
    // 20261104 ZJH P5-6 评审 3：训练在途时这一条的草稿又改过（边训边涂）——这次是按旧草稿训的，作废：删候选、草稿留着、按最新的再训。
    // 不作废的话训练步排在后涂的笔后面、训的却是之前的草稿，连按撤销会看到掩模忽有忽无
    if (p.bDraftMoved) {
        discardCandidate(p.build, m_hooks.strRecipesDir);   // 20261104 ZJH 没生效的候选不留在盘上
        flushGenDefer();   // 20261112 ZJH P1b：没生效——延迟登记的草稿步补压（训练期间又改的也折进这一条）
        emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "训练期间又改了：这次不用，按最新的再训"), 0);
        emit trainFinished(false);   // 20261104 ZJH 通知页面与宿主：训练结束、没生效
        startQueued();               // 20261104 ZJH 补上排着的作业
        // 20261104 ZJH 还在调机、还选着这一条、眼前还是能拿来重训的图：按最新草稿再训（防抖照常合并接着涂的）
        if (m_bMaskSession && m_strSessionKey == p.entry.key()) {
            if (!m_commitTimer.isActive()) m_commitTimer.start(m_nCommitIdleMs);   // 20261104 ZJH P5-6b 涂抹段里：交给停手计时（预览已由那几笔排上）
        } else if (m_bLiveRetrain && current() && current()->key() == p.entry.key() && liveRetrainImageOk() && m_mapDraft.value(p.entry.key()).dirty()) {
            scheduleRetrain();
        } else if (m_mapDraft.value(p.entry.key()).dirty() && (!current() || current()->key() != p.entry.key())) {
            // 20261104 ZJH 评审 2：已经不在那一条上：改动留在它的草稿里，说一句（不静默丢）
            emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "「%1」训练期间又改过、还没训进去：回到那一条点「训练」").arg(p.entry.key()), 2);
        }
        emit changed();              // 20261104 ZJH 通知页面刷新
        return;
    }
    // 20261011 ZJH Q2c 评审 F14：这一段写的参数与审计记在点「训练」的人头上（回测期间可能换了人）
    const ScopedAuditActor actor(p.strUser.isEmpty() ? foundation::Audit::user() : p.strUser);
    const BacktestResult r = judgeBacktest(in);  // 20261031 ZJH 按判据判这次回测
    QJsonObject js = r.toJson();                 // 20261031 ZJH 判出的结果转成 JSON，记进版本与最近一次回测
    js.insert(QStringLiteral("t"), static_cast<double>(QDateTime::currentMSecsSinceEpoch()));  // 20261031 ZJH 记下回测结束时刻
    js.insert(QStringLiteral("image"), p.strTrainLabel);  // 20261031 ZJH 记下训练图来源
    vision::TemplateVersionStore st = store(p.entry);     // 20261031 ZJH 这条条目的版本库
    const QString strTitle = entryTitle(p.entry);         // 20261031 ZJH 审计与提示里的条目名
    QString strErr;  // 20261031 ZJH 写版本库失败的原因
    // 20261031 ZJH 没生效的统一出口：删候选、记最近一次回测与原因、审计、提示、补排着的作业
    const auto fail = [&](const QString& strWhy) {
        flushGenDefer();   // 20261112 ZJH P1b：没生效——延迟登记的草稿步补压（写方案之前失败的出口方案没变；写了一半的出口上面已 undoCommit 过，栈认得）
        discardCandidate(p.build, m_hooks.strRecipesDir);   // 20261011 ZJH 没生效的候选不留在盘上
        QJsonObject jsFail = js;  // 20261031 ZJH 拷一份结果改成没过
        jsFail.insert(QStringLiteral("pass"), false);       // 20261031 ZJH 记成没过
        jsFail.insert(QStringLiteral("reason"), strWhy);    // 20261031 ZJH 记下没生效的原因
        QString strErr2;          // 20261031 ZJH 记最近一次回测失败的原因，这里不再报
        st.setLastBacktest(p.entry.strStation, p.entry.fileKey(), p.entry.key(), jsFail, &strErr2);  // 20261031 ZJH 写进最近一次回测
        // 20261011 ZJH Q2c 评审 F15：审计照旧中文（裁定 P6-g）
        foundation::Audit::record(QStringLiteral("模板 %1").arg(strTitle), QString(), QStringLiteral("重训未生效：%1").arg(strWhy));   // i18n: skip
        if (p.entry.key() == m_strSelected) loadSelection();  // 20261031 ZJH 选中的就是这条：重读它的线上状态
        dropPreviewDisplay();   // 20261104 ZJH P5-6b 评审 3：没生效——画面别停在预览上
        // 20261031 ZJH 警示级提示：停止了说已停止，否则说没生效的原因
        emit message(r.bStopped ? QCoreApplication::translate("quartz::ui::TemplatePageController", "已停止，没有生效") : QCoreApplication::translate("quartz::ui::TemplatePageController", "没有生效：%1").arg(strWhy), 2);
        emit trainFinished(false);  // 20261031 ZJH 通知页面与宿主：训练结束、没生效
        startQueued();   // 20261011 ZJH 回测期间欠着的评估补上
        emit changed();  // 20261031 ZJH 通知页面刷新
    };
    // 20261026 ZJH P2-t3（裁定 P2t-5）：门开着（生产态 / 缺省）严格判；调机态变差也照用（模型本身要成立：训练图上找得到）
    if (p.bGateWorse ? !r.bPass : !r.bApplicable) {
        fail(r.strReason);  // 20261031 ZJH 按判据给的原因收尾
        return;             // 20261031 ZJH 不生效
    }
    // 20261026 ZJH P2-t3：走到这里就是生效了——「pass」记生效（调机态变差也照用时严格判是假的，另有 worse 标红）
    js.insert(QStringLiteral("pass"), true);
    js.insert(QStringLiteral("version"), p.nVersion);   // 20261026 ZJH 评审 I2：红标绑这一版（撤销 / 撤回之后线上不是它就不红）
    const QString strUser = p.strUser;   // 20261011 ZJH Q2c 评审 F14：点「训练」的人
    const qint64 nNow = QDateTime::currentMSecsSinceEpoch();  // 20261031 ZJH 生效时刻，原有那份与新版本共用
    if (p.bLegacy) {   // 20261011 ZJH 原有那份先登记成 v1（参数快照 + 文件指纹，不拷文件），撤回得了「我改之前那样」
        vision::TemplateVersion leg;                 // 20261031 ZJH 原有那份的版本记录
        leg.nTimeMs = nNow;  // 20261031 ZJH 登记时刻
        leg.strUser = strUser;                       // 20261031 ZJH 记在点训练的人头上
        leg.strNote = QStringLiteral("原有（启用版本前）");   // 20261011 ZJH Q2c 评审 F15：版本说明是数据，照旧中文（i18n: skip）
        leg.strKind = QStringLiteral("legacy");      // 20261031 ZJH 种类：原有
        leg.params = p.onlineModel;                  // 20261031 ZJH 参数取训练前的线上建模键
        leg.files = vision::templateFileRefs(modelFiles(p.entry, p.onlineModel), m_hooks.strRecipesDir, &p.hashMd5);   // 20261015 ZJH Q12c-T5 指纹写候选时已算好
        if (!st.append(p.entry.strStation, p.entry.fileKey(), p.entry.key(), &leg, &strErr)) {  // 20261031 ZJH 追加进版本库，失败就按没生效收尾
            fail(strErr);  // 20261031 ZJH 按写版本库的原因收尾
            return;        // 20261031 ZJH 不生效
        }
    }
    const QString strAudit = QStringLiteral("模板 %1 生效 v%2（%3）").arg(strTitle).arg(p.nVersion).arg(r.strSummary);   // 20261011 ZJH Q2c 评审 F15：审计照旧中文（i18n: skip）
    const QByteArray baUndo = undoBegin();   // 20261025 ZJH P2-b4b：做完点——训练结果写进方案之前取改前（期间别处登记的步各是各的）
    // 20261031 ZJH 把候选的建模键写进方案，审计记一条
    if (!writeEntryModel(&m_solution, m_registry, p.entry, p.build.model, strAudit, &strErr)) {
        undoCommit(QCoreApplication::translate("quartz::ui::TemplatePageController", "训练模板「%1」（没写全）").arg(strTitle), baUndo);   // 20261102 ZJH 半截写进去的照样能撤
        fail(strErr);                        // 20261031 ZJH 写不进：按原因收尾
        return;  // 20261031 ZJH 不生效
    }
    // 20261026 ZJH P2-t3（裁定 P2t-3 / P2t-4）：勾了「自动」的查找期键按实拍重算，与训练结果同一步写（撤销一起回去）
    if (p.entry.nTemplate < 0) {
        const TemplateAutoValues av = templateAutoValues(in);  // 20261031 ZJH 按回测的实拍结果算查找期的自动值
        const bool bAutoScore = av.bScore && nodeLiveAuto(p.entry, QLatin1String(kTplAutoScore));  // 20261031 ZJH 最低分数要自动且算得出
        const bool bAutoAngle = av.bAngle && nodeLiveAuto(p.entry, QLatin1String(kTplAutoAngle));  // 20261031 ZJH 角度要自动且算得出
        // 20261031 ZJH 训练那条的键集
        const TrainKeys keysP = trainKeysOf(p.entry.strToolType, m_registry.paramSpecs(p.entry.strToolType));
        QString strErrAuto;   // 20261026 ZJH 写不进去如实报（训练已生效）
        if (bAutoScore && keysP.lstLive.contains(QStringLiteral("minScore"))) {                    // 20261031 ZJH 最低分数：查找期里有这个键才写
            // 20261026 ZJH 评审 I9：写成了才记（不然最近一次回测声称按实拍定了值、产线上其实没变）
            if (writeEntryLive(&m_solution, m_registry, p.entry, QStringLiteral("minScore"), av.dMinScore, &strErrAuto)) {
                js.insert(QStringLiteral("autoScore"), av.dMinScore);  // 20261031 ZJH 记下自动定的最低分数
                js.insert(QStringLiteral("autoScoreBasis"), av.strScoreBasis);  // 20261031 ZJH 记下定值的依据
            } else {  // 20261031 ZJH 没写成
                emit message(strErrAuto, 3);  // 20261031 ZJH 错误级提示原因
            }
        }
        // 20261031 ZJH 角度：查找期里有起始角与范围两个键才写
        if (bAutoAngle && keysP.lstLive.contains(QStringLiteral("angleStart")) && keysP.lstLive.contains(QStringLiteral("angleExtent"))) {
            // 20261031 ZJH 先写起始角
            const bool bStart = writeEntryLive(&m_solution, m_registry, p.entry, QStringLiteral("angleStart"), av.dAngleStart, &strErrAuto);
            // 20261031 ZJH 起始角写成了再写范围
            const bool bExtent = bStart && writeEntryLive(&m_solution, m_registry, p.entry, QStringLiteral("angleExtent"), av.dAngleExtent, &strErrAuto);
            if (bStart && bExtent) {   // 20261026 ZJH 两个都写成才记（评审 I9）；半截的随这一步撤销一起回去
                js.insert(QStringLiteral("autoAngleStart"), av.dAngleStart);  // 20261031 ZJH 记下自动定的起始角
                js.insert(QStringLiteral("autoAngleExtent"), av.dAngleExtent);  // 20261031 ZJH 记下自动定的角度范围
                js.insert(QStringLiteral("autoAngleBasis"), av.strAngleBasis);  // 20261031 ZJH 记下定值的依据
            } else {  // 20261031 ZJH 没写全
                // 20261031 ZJH 错误级提示：角度没写全，可一起撤回
                emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "自动角度范围没写全：%1（Ctrl+Z 一起撤回）").arg(strErrAuto), 3);
            }
        }
    }
    // 20261025 ZJH P2-b4b：登记在喊别处之前（评审 6）；训练用掉的草稿（下面清掉）撤销时放回
    // 20261026 ZJH P2-t4 评审 I6：自动重训用掉的草稿撤销时不放回（不然下一次改别的键会把已撤的改动一起训进去）
    undoCommitTrain(QCoreApplication::translate("quartz::ui::TemplatePageController", "训练模板「%1」（v%2）").arg(strTitle).arg(p.nVersion), baUndo, p.entry.key(),
                    (p.bLive && !(p.draft.bMask || p.draft.bMaskCleared || p.draft.bClutter || p.draft.bClutterCleared)) ? TemplateDraft() : m_mapDraft.value(p.entry.key()),
                    p.draft.bFromGenerated);   // 20261112 ZJH P1b 现象 B / I3：按草稿本身是不是「按合成图做的」判（不按来源——来源是包图但草稿是用户手拖框时撤销照旧放回）
    emit paramsWritten(p.entry.strStation, p.entry.strNode);   // 20261102 ZJH Q2c 评审 F17：别的参数视图跟上
    const QVariantMap after = readEntryModel(m_solution, m_registry, p.entry);   // 20261011 ZJH 写进去之后的有效值（快照以它为准）
    vision::TemplateVersion v;  // 20261031 ZJH 新版本记录
    v.nTimeMs = nNow;           // 20261031 ZJH 生效时刻
    v.strUser = strUser;        // 20261031 ZJH 记在点训练的人头上
    v.strNote = QStringLiteral("调机重训 · 图：%1").arg(p.strTrainNote);   // 20261011 ZJH 与中栏「图：…」同一种说法；Q2c 评审 F15：数据照旧中文（i18n: skip）
    v.strKind = QStringLiteral("train");  // 20261031 ZJH 种类：训练
    v.params = after;                     // 20261031 ZJH 参数快照取写进去之后的有效值
    v.files = vision::templateFileRefs(modelFiles(p.entry, after), m_hooks.strRecipesDir, &p.hashMd5);   // 20261015 ZJH Q12c-T5 指纹写候选时已算好（表里没有的现算）
    v.backtest = js;                      // 20261031 ZJH 带上这次回测结果
    if (!st.append(p.entry.strStation, p.entry.fileKey(), p.entry.key(), &v, &strErr)) emit message(strErr, 3);   // 20261011 ZJH 参数已生效：清单写不了如实报
    // 20261031 ZJH 记成最近一次回测
    st.setLastBacktest(p.entry.strStation, p.entry.fileKey(), p.entry.key(), js, &strErr);
    m_bShiftConfirmed = false;            // 20261112 ZJH P1b B3：线上模型换了，之前确认的平移结论作废
    m_mapDraft.remove(p.entry.key());     // 20261031 ZJH 训练用掉的草稿清掉（20261104 ZJH 训练期间又改过的在上面已作废、不走到这里）
    const QString strKeep = m_strSelected;                        // 20261031 ZJH 记下重列前选中的键
    refresh();        // 20261031 ZJH 按方案重列清单
    // 20261111 ZJH S3c（评审建议 1）：训练用的是合成 / 装入的图且还在这一条上：草稿已消化，来源切回「训练图」（这张图刚被存成新版本的参考图）——
    // 之后改框 / 建模参数才能马上重训（liveRetrainImageOk 只认训练图 / 钉住的调机图）
    if (p.bFromGenerated && !strKeep.isEmpty() && current() && current()->key() == p.entry.key() && m_eSource == TplImageSource::Generated) {
        m_eSource = TplImageSource::Train;
        m_hoGenerated = HalconCpp::HImage();
        m_strGeneratedLabel.clear();
        m_strGeneratedNote.clear();
        loadImage();   // 20261111 ZJH 按训练图取图并用新的线上版本评估
    } else if (!strKeep.isEmpty() && current()) {
        m_bEvalPending = true;   // 20261011 ZJH 图还是那张：用新的线上版本再评一遍
    }
    startQueued();    // 20261031 ZJH 补上排着的作业
    if (r.bWorse) {   // 20261026 ZJH P2-t3：调机态变差也照用——说清楚差在哪、后悔 Ctrl+Z 或撤回
        // 20261031 ZJH 警示级提示：生效了但比调之前差，后悔怎么回去
        emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "已生效 v%1，但比调之前差：%2——不要就 Ctrl+Z 或撤回到上一版").arg(v.nVersion).arg(r.strWorse), 2);
    } else {          // 20261031 ZJH 没变差
        // 20261031 ZJH 成功提示：生效的版本与判据摘要
        emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "已生效 v%1：%2").arg(v.nVersion).arg(r.strSummary), 1);
    }
    emit trainFinished(true);  // 20261031 ZJH 通知页面与宿主：训练结束、已生效
    emit changed();            // 20261031 ZJH 通知页面刷新
}

// 20261031 ZJH 撤回到某一版：核文件与指纹，在作业线程上按那一版跑它的训练图，回来再写回
bool TemplatePageController::revertTo(int nVersion) {
    const TemplateEntry* pE = current();  // 20261031 ZJH 选中的条目
    if (!pE || pE->eKind != TrainKind::Template) return false;  // 20261102 ZJH 只有模板类有版本
    if (!m_pJob) {            // 20261031 ZJH 没接评估器
        // 20261031 ZJH 错误级提示：没有评估器做不了撤回
        emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "没有接上评估器，做不了撤回"), 3);
        return false;         // 20261031 ZJH 不撤
    }
    if (busy()) {             // 20261031 ZJH 作业在跑
        // 20261031 ZJH 警示级提示：等作业跑完
        emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "正在回测 / 撤回，等它跑完"), 2);
        return false;              // 20261031 ZJH 不撤
    }
    const TemplateEntry e = *pE;   // 20261011 ZJH Q2c 评审 F11：框前拷一份
    if (!permitFor(e)) return false;              // 20261031 ZJH 没权限或框关了这条已不在：不撤
    if (m_strSelected != e.key()) return false;   // 20261011 ZJH 框开着时选中换了：版本表不是这一条的了
    pE = current();                // 20261031 ZJH 框关后重新取选中的条目
    if (!pE) return false;         // 20261031 ZJH 没选中了：不撤
    const vision::TemplateVersion* pV = nullptr;  // 20261031 ZJH 要撤回到的那一版
    for (const vision::TemplateVersion& v : m_vecVersions) {  // 20261031 ZJH 在版本表里找版本号
        if (v.nVersion == nVersion) pV = &v;                  // 20261031 ZJH 找到就记下
    }
    if (!pV) return false;  // 20261031 ZJH 没有这一版
    // 20261112 ZJH 走查 D：单模板 / 多模板时期的版本撤回不回去——访问层拒绝（页面上按钮灰掉只是一层，这里是真正的闸）
    const QString strRefuse = versionRevertRefusal(*pV);
    if (!strRefuse.isEmpty()) {
        emit message(strRefuse, 2);   // 20261112 ZJH 警示级提示原因
        return false;                 // 20261112 ZJH 不撤
    }
    QString strWhy;         // 20261031 ZJH 文件核不过的原因
    if (!vision::verifyVersionFiles(*pV, m_hooks.strRecipesDir, &strWhy)) {   // 20261011 ZJH 文件不在 / 被改过：拒绝（撤回去会是「新图配旧参数」）
        emit message(strWhy, 3);  // 20261031 ZJH 错误级提示原因
        return false;             // 20261031 ZJH 不撤
    }
    // 20261031 ZJH 读那一版的训练图
    const HalconCpp::HImage img = readImageFile(absUnder(m_hooks.strRecipesDir, pV->params.value(QStringLiteral("refImage")).toString()));
    if (!img.IsInitialized()) {   // 20261031 ZJH 读不出
        // 20261031 ZJH 错误级提示：那一版的训练图读不出
        emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "v%1 的训练图读不出来").arg(nVersion), 3);
        return false;             // 20261031 ZJH 不撤
    }
    // 20261011 ZJH 先在作业线程上按这一版跑一遍它的训练图：盘上没有它的模型就在离线实例里建好，产线换参时只读盘、不重训
    const vision::StationDef* pSt = m_solution.station(pE->strStation);
    // 20261031 ZJH 条目的键集
    const TrainKeys keys = trainKeysOf(pE->strToolType, m_registry.paramSpecs(pE->strToolType));
    const double dT = passThreshold(m_solution, m_registry, *pE);  // 20261031 ZJH 这条的通过门限
    EvalTarget t;  // 20261031 ZJH 评估目标
    t.flow = pSt ? pSt->flow : vision::Flow();                     // 20261031 ZJH 工位当前流程，工位没了用空流程
    t.strStation = pE->strStation;  // 20261031 ZJH 工位名
    t.strNode = pE->strNode;        // 20261031 ZJH 节点名
    if (pSt) t.setStationCalibration(*pSt);                        // 20261111 ZJH P4：工位所用标定（各相机的）
    t.overrides = evalOverrides(m_solution, m_registry, *pE, withOriginCleared(*pE, pV->params), std::max(0.2, dT / 2.0));   // 20261011 ZJH Q2c 评审 F4
    t.strScoreKey = keys.strScore.isEmpty() ? QStringLiteral("score") : keys.strScore;  // 20261031 ZJH 结果里的分数字段，缺省 score
    t.strScoresKey = keys.strScores;  // 20261031 ZJH 结果表里多实例时的分数字段
    t.dThreshold = dT;                // 20261031 ZJH 通过门限
    m_revert.bActive = true;          // 20261031 ZJH 撤回在途
    m_revert.entry = *pE;             // 20261031 ZJH 记下撤回的是哪条
    m_revert.version = *pV;           // 20261031 ZJH 记下要撤回到的那一版
    m_revert.nGeneration = m_nGeneration;                               // 20261011 ZJH Q2c 评审 F1
    m_revert.strUser = m_hooks.fnUser ? m_hooks.fnUser() : QString();   // 20261011 ZJH Q2c 评审 F14
    if (m_pJob->busy()) {   // 20261011 ZJH 作业正在评估当前图：排着，评估一回来就开跑
        m_pQueuedRevert = std::make_unique<EvalTarget>(t);              // 20261031 ZJH 排着的撤回评估
        m_hoRevertImage = img;  // 20261031 ZJH 排着时用的训练图
        m_nRevertToken = 0;     // 20261031 ZJH 还没发评估：请求号为 0
    } else {                    // 20261031 ZJH 作业空着：当场发
        m_nRevertToken = ++m_nEvalToken;  // 20261031 ZJH 撤回这次评估的请求号
        if (!m_pJob->startEval(t, img, m_nRevertToken)) {  // 20261031 ZJH 发评估，发不出就作罢
            m_revert = PendingRevert();                    // 20261031 ZJH 撤回在途清掉
            m_nRevertToken = 0;           // 20261031 ZJH 请求号清掉
            // 20261031 ZJH 警示级提示：作业正忙
            emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "回测作业正忙，等它跑完"), 2);
            return false;                 // 20261031 ZJH 没撤
        }
    }
    emit changed();                       // 20261031 ZJH 通知页面刷新
    return true;  // 20261031 ZJH 撤回已开始
}

// 20261031 ZJH 撤回那次评估回来：作废的不写，跑成了就一批写回那一版并记审计
void TemplatePageController::finishRevert(const EvalOutcome& o) {
    const PendingRevert pr = m_revert;                        // 20261031 ZJH 拷下在途撤回
    m_revert = PendingRevert();  // 20261031 ZJH 在途撤回清掉
    if (pr.bCancelled || pr.nGeneration != m_nGeneration) {   // 20261011 ZJH Q2c 评审 F3 / F1：点了停止、或发起后换了方案——不写
        // 20261031 ZJH 警示级提示：停止了说已停止，否则说换了方案作废
        emit message(pr.bCancelled ? QCoreApplication::translate("quartz::ui::TemplatePageController", "撤回已停止")
                                   : QCoreApplication::translate("quartz::ui::TemplatePageController", "换了方案，这次撤回作废"),
                     2);
        emit revertFinished(false);  // 20261031 ZJH 通知页面与宿主：撤回结束、没成
        return;                      // 20261031 ZJH 不写
    }
    const ScopedAuditActor actor(pr.strUser.isEmpty() ? foundation::Audit::user() : pr.strUser);   // 20261011 ZJH Q2c 评审 F14
    if (!o.bRan) {                   // 20261031 ZJH 评估没跑成
        // 20261031 ZJH 错误级提示：撤回失败与原因
        emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "撤回失败：%1").arg(o.strError), 3);
        emit revertFinished(false);  // 20261031 ZJH 通知页面与宿主：撤回结束、没成
        return;                      // 20261031 ZJH 不写
    }
    QVariantMap model = withOriginCleared(pr.entry, pr.version.params);   // 20261011 ZJH Q2c 评审 F4：那一版没原点 = 撤掉原点
    // 20261111 ZJH S3 修（评审 B2）：撤回不碰启用状态（撤回那一版的参数快照里本来就没有 on）
    const QString strAudit = QStringLiteral("模板 %1 撤回到 v%2").arg(entryTitle(pr.entry)).arg(pr.version.nVersion);   // 20261011 ZJH Q2c 评审 F15：审计照旧中文（i18n: skip）
    QString strErr;  // 20261031 ZJH 写不进时的原因
    const QByteArray baUndo = undoBegin();   // 20261025 ZJH P2-b4b：做完点——写进方案之前取改前
    // 20261031 ZJH 撤销栈上的说法
    const QString strUndo = QCoreApplication::translate("quartz::ui::TemplatePageController", "模板「%1」撤回到 v%2").arg(entryTitle(pr.entry)).arg(pr.version.nVersion);
    // 20261031 ZJH 把那一版的建模键写回方案，审计记一条
    if (!writeEntryModel(&m_solution, m_registry, pr.entry, model, strAudit, &strErr)) {
        undoCommit(strUndo, baUndo);   // 20261025 ZJH 半截写进去的照样能撤（没变不压）
        // 20261031 ZJH 错误级提示：撤回失败与原因
        emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "撤回失败：%1").arg(strErr), 3);
        emit revertFinished(false);    // 20261031 ZJH 通知页面与宿主：撤回结束、没成
        return;                        // 20261031 ZJH 不再往下
    }
    // 20261026 ZJH P2-t3 评审 I3：勾着自动的查找期键随那一版训练时按实拍定的值一起回去（同一撤销步）；那一版没记的不动
    if (pr.entry.nTemplate < 0) {
        const QJsonObject& bt = pr.version.backtest;   // 20261026 ZJH 那一版的回测（含自动值）
        QString strErrAuto;   // 20261026 ZJH 写不进去如实报
        // 20261031 ZJH 最低分数勾着自动且那一版记了自动值：写回，写不进就报
        if (nodeLiveAuto(pr.entry, QLatin1String(kTplAutoScore)) && bt.contains(QStringLiteral("autoScore"))
            && !writeEntryLive(&m_solution, m_registry, pr.entry, QStringLiteral("minScore"), bt.value(QStringLiteral("autoScore")).toDouble(), &strErrAuto))
            emit message(strErrAuto, 3);
        // 20261031 ZJH 角度勾着自动且那一版记了起始角与范围
        if (nodeLiveAuto(pr.entry, QLatin1String(kTplAutoAngle)) && bt.contains(QStringLiteral("autoAngleStart")) && bt.contains(QStringLiteral("autoAngleExtent"))) {
            // 20261031 ZJH 两个都写回，任一写不进就报
            if (!writeEntryLive(&m_solution, m_registry, pr.entry, QStringLiteral("angleStart"), bt.value(QStringLiteral("autoAngleStart")).toDouble(), &strErrAuto)
                || !writeEntryLive(&m_solution, m_registry, pr.entry, QStringLiteral("angleExtent"), bt.value(QStringLiteral("autoAngleExtent")).toDouble(), &strErrAuto))
                emit message(strErrAuto, 3);
        }
    }
    undoCommit(strUndo, baUndo);  // 20261031 ZJH 登记一步撤销
    emit paramsWritten(pr.entry.strStation, pr.entry.strNode);   // 20261011 ZJH Q2c 评审 F17
    refresh();     // 20261031 ZJH 按方案重列清单
    loadImage();   // 20261011 ZJH 训练图换了：重取、重评
    // 20261031 ZJH 成功提示：撤回到哪一版、下一件起用
    emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "已撤回到 v%1，下一件起使用").arg(pr.version.nVersion), 1);
    emit revertFinished(true);  // 20261031 ZJH 通知页面与宿主：撤回结束、已撤回
    emit changed();             // 20261031 ZJH 通知页面刷新
}

// 20261031 ZJH 右栏版本表的行，新到旧
QVector<TplVersionRow> TemplatePageController::versionRows() const {
    QVector<TplVersionRow> out;  // 20261031 ZJH 交回的行
    for (int i = static_cast<int>(m_vecVersions.size()) - 1; i >= 0; --i) {   // 20261011 ZJH 新到旧
        const vision::TemplateVersion& v = m_vecVersions.at(i);               // 20261031 ZJH 这一版
        TplVersionRow row;       // 20261031 ZJH 这一行
        row.nVersion = v.nVersion;  // 20261031 ZJH 版本号
        row.strTime = fmtTime(v.nTimeMs);  // 20261031 ZJH 生效时刻按月日时分写
        row.strNote = v.strNote;           // 20261031 ZJH 说明
        row.strUser = v.strUser;           // 20261031 ZJH 谁
        row.bOnline = v.nVersion == m_nOnline;  // 20261031 ZJH 是不是线上那一版
        row.strEra = eraLabelOf(v.strEra);                    // 20261112 ZJH 走查 D：时期小标
        row.strNoRevertWhy = versionRevertRefusal(v);         // 20261112 ZJH 走查 D：不能撤回的原因（页面灰按钮 + 悬停）
        out.push_back(row);                     // 20261031 ZJH 收进
    }
    return out;  // 20261031 ZJH 交回版本表
}

// 20261031 ZJH 选中条目的最近一次回测摘要
QJsonObject TemplatePageController::lastBacktest() const { return m_lastBacktest; }

// ---------------------------------------------------------------- 参数

QVariantMap TemplatePageController::liveParams() const {
    const TemplateEntry* pE = current();  // 20261031 ZJH 选中的条目
    return pE ? readEntryLive(m_solution, m_registry, *pE) : QVariantMap();  // 20261031 ZJH 有选中就读它的查找期键，否则空表
}

// 20261105 ZJH P6-2 见头文件。显示条件：spec.strDependKey 有值时，那个键此刻的值在 lstShowWhen 里才露（同属性表的规矩）
QStringList TemplatePageController::locatorRois() const {
    const TemplateEntry* pE = current();   // 20261105 ZJH 选中的条目
    if (!pE || pE->eKind != TrainKind::Locator) return {};
    QStringList lst;   // 20261105 ZJH 露着的框
    for (const QString& strKey : currentKeys().lstRois) {
        const abi::ParamSpec s = specOf(strKey);   // 20261105 ZJH 这个框的规格
        if (!s.strDependKey.isEmpty() && !s.lstShowWhen.isEmpty()) {   // 20261105 ZJH 有显示条件
            const QString strNow = m_onlineModel.value(s.strDependKey).toString();   // 20261105 ZJH 依赖键此刻的值
            const bool bShow = std::any_of(s.lstShowWhen.cbegin(), s.lstShowWhen.cend(), [&strNow](const QVariant& v) { return v.toString() == strNow; });
            if (!bShow) continue;   // 20261105 ZJH 不露（Blob 选了别的形状）
        }
        lst << strKey;
    }
    return lst;
}
QString TemplatePageController::locatorRoi() const {
    const QStringList lst = locatorRois();   // 20261105 ZJH 露着的框
    return lst.contains(m_strLocatorRoi) ? m_strLocatorRoi : lst.value(0);
}
bool TemplatePageController::setLocatorRoi(const QString& strKey) {
    if (!locatorRois().contains(strKey)) return false;   // 20261105 ZJH 不在露着的里
    if (m_strLocatorRoi == strKey) return true;          // 20261105 ZJH 没换
    m_strLocatorRoi = strKey;
    emit changed();   // 20261105 ZJH 页面按新的框重挂手柄
    return true;
}
QStringList TemplatePageController::locatorParamKeys() const {
    const TemplateEntry* pE = current();   // 20261105 ZJH 选中的条目
    if (!pE || pE->eKind != TrainKind::Locator) return {};
    const TrainKeys keys = currentKeys();  // 20261105 ZJH 键集
    QStringList lst;   // 20261105 ZJH 交回的键（规格顺序）
    for (const QString& strKey : keys.lstLive) {
        if (keys.lstRois.contains(strKey)) continue;   // 20261105 ZJH 框在图上改
        const abi::ParamSpec s = specOf(strKey);
        // 20261105 ZJH 有显示条件、且依赖键在手里（依赖专家档的键时读不到：照露）
        if (!s.strDependKey.isEmpty() && !s.lstShowWhen.isEmpty() && m_onlineModel.contains(s.strDependKey)) {
            const QString strNow = m_onlineModel.value(s.strDependKey).toString();   // 20261105 ZJH 依赖键此刻的值
            const bool bShow = std::any_of(s.lstShowWhen.cbegin(), s.lstShowWhen.cend(), [&strNow](const QVariant& v) { return v.toString() == strNow; });
            if (!bShow) continue;
        }
        lst << strKey;
    }
    return lst;
}

// 20261031 ZJH 改一个查找期键：改了就生效，登记撤销，同键连着改合成一步
bool TemplatePageController::setLive(const QString& strKey, const QVariant& value) {
    const TemplateEntry* pE = current();  // 20261031 ZJH 选中的条目
    if (!pE) return false;         // 20261031 ZJH 没选中：不改
    const TemplateEntry e = *pE;   // 20261011 ZJH Q2c 评审 F11：框前拷一份（框里可能重列清单）
    if (!permitFor(e)) return false;               // 20261031 ZJH 没权限或框关了这条已不在：不改
    const bool bRecord = !undoBegin().isEmpty();   // 20261025 ZJH P2-b4b：先核栈外写入（认得的方案 = 此刻：登记用「事后登记」，好按键合并）
    QString strErr;                // 20261031 ZJH 写不进时的原因
    const bool bOk = writeEntryLive(&m_solution, m_registry, e, strKey, value, &strErr);  // 20261031 ZJH 写进方案，查找期键改了就生效
    // 20261025 ZJH 同一条模板同一个键 1 s 内连着改（数值框拖箭头）合成一步；评审 3：不认编辑器的工位；评审 6：写失败也登记（方案没变不压）
    if (bRecord) {
        // 20261031 ZJH 事后登记一步，合并键为条目键加参数键
        m_pUndoSession->recordApplied(QCoreApplication::translate("quartz::ui::TemplatePageController", "改「%1」的%2").arg(entryTitle(e), specLabel(strKey)),
                                      QStringLiteral("tpl/") + e.key() + QLatin1Char('/') + strKey, false);
    }
    if (!bOk) {  // 20261031 ZJH 没写成
        emit message(strErr, 3);                   // 20261031 ZJH 错误级提示原因
        return false;  // 20261031 ZJH 没改成
    }
    emit paramsWritten(e.strStation, e.strNode);   // 20261011 ZJH Q2c 评审 F17
    loadSelection();      // 20261031 ZJH 重读选中条目的线上参数
    startEvalCurrent();   // 20261011 ZJH 门限 / 角度变了：线上结果重评
    emit changed();       // 20261031 ZJH 通知页面刷新
    return true;          // 20261031 ZJH 改成了
}

// 20261106 ZJH 现场简化 P3：选中条目所在装配工位的全部位置（见头文件）
QVector<TemplateEntry> TemplatePageController::groupEntries() const {
    const TemplateEntry* pE = current();   // 20261106 ZJH 选中的条目
    // 20261106 ZJH 组键就是工位自己 = 检测工位（不是装配的位置）：没有位置条
    if (!pE || pE->strGroupKey.isEmpty() || pE->strGroupKey == pE->strStation) return {};
    QVector<TemplateEntry> vec;            // 20261106 ZJH 同组、按清单顺序（= 拍照位置表顺序，卡槽排在后面）
    for (const TemplateEntry& e : m_list.vecEntries) {
        if (e.strGroupKey != pE->strGroupKey) continue;   // 20261106 ZJH 别的组
        const vision::StationDef* pSt = m_solution.station(e.strStation);   // 20261106 ZJH 只要位置工位里的（卡槽在记录工位 / 位置工位里也算：它们也要训）
        if (!pSt) continue;
        vec.push_back(e);
    }
    return vec.size() > 1 ? vec : QVector<TemplateEntry>();   // 20261106 ZJH 只有一个位置：不用条
}

// 20261106 ZJH 现场简化 P3：某一条训没训过（同清单状态的判法：参考图非空或模型文件读得到）
bool TemplatePageController::entryTrained(const TemplateEntry& e) const {
    if (e.eKind != TrainKind::Template) return true;   // 20261106 ZJH 几何定位 / 训练集：不用训，当训过
    return isModelTrained(readEntryModel(m_solution, m_registry, e), m_hooks.strRecipesDir);
}

// 20261106 ZJH 现场简化 P3：同组里选中那条之后第一个没训过的（见头文件）
QString TemplatePageController::nextUntrainedInGroup() const {
    const QVector<TemplateEntry> vec = groupEntries();   // 20261106 ZJH 同组
    const TemplateEntry* pE = current();
    if (vec.isEmpty() || !pE) return QString();
    qsizetype nAt = 0;                                    // 20261106 ZJH 选中那条在组里的位置
    for (qsizetype i = 0; i < vec.size(); ++i) {
        if (vec.at(i).key() == pE->key()) nAt = i;
    }
    for (qsizetype k = 1; k < vec.size(); ++k) {          // 20261106 ZJH 从下一条起绕一圈（不含自己）
        const TemplateEntry& e = vec.at((nAt + k) % vec.size());
        if (!entryTrained(e)) return e.key();
    }
    return QString();   // 20261106 ZJH 都训过
}

// 20261106 ZJH 现场简化 P2：定位点放到图形中心（见头文件）
bool TemplatePageController::centerOrigin() {
    const TemplateEntry* pE = current();   // 20261106 ZJH 选中的条目
    if (!pE || pE->eKind != TrainKind::Template || !currentKeys().bOrigin) return false;   // 20261106 ZJH 这种工具没有定位点
    if (!m_hoImage.IsInitialized()) {      // 20261106 ZJH 没有图
        emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "没有图：先换一张训练图 / 当前帧"), 2);
        return false;
    }
    HalconCpp::HRegion hoMask;             // 20261106 ZJH 掩模（没有就留空）
    currentMaskRegion(&hoMask);
    double dRow = 0.0, dCol = 0.0;         // 20261106 ZJH 形状中心
    if (!shapeCenterInRoi(m_hoImage, displayRoi(), hoMask, &dRow, &dCol)) {
        emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "模型框里没找到形状的边：定位点没动（框要把 Mark 框住）"), 2);
        return false;
    }
    onOriginClicked(dRow, dCol);           // 20261106 ZJH 同在图上点一下：进草稿、登记一步撤销
    emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "定位点放到图形中心了（列 %1、行 %2）：点「训练」生效")
                     .arg(dCol, 0, 'f', 1).arg(dRow, 0, 'f', 1), 1);
    return true;
}

// 20261106 ZJH 现场简化 P2：图上该画的定位点（见头文件）
bool TemplatePageController::currentOriginPoint(double* pRow, double* pCol) const {
    if (!pRow || !pCol) return false;
    const TemplateEntry* pE = current();   // 20261106 ZJH 选中的条目
    if (!pE || pE->eKind != TrainKind::Template || !currentKeys().bOrigin) return false;   // 20261106 ZJH 这种工具没有定位点
    const TemplateDraft& d = draft();      // 20261106 ZJH 草稿里设过：画它
    if (d.bOrigin) {
        *pRow = d.dOriginRow;
        *pCol = d.dOriginCol;
        return true;
    }
    if (pE->nTemplate >= 0) return false;  // 20261106 ZJH 多模板那一份的线上定位点在模板清单里，这里不画
    const QJsonObject o = currentModelJson();   // 20261106 ZJH 线上训练摘要
    if (!o.contains(QStringLiteral("domainCentroidRow")) || !o.contains(QStringLiteral("domainCentroidCol"))) return false;   // 20261106 ZJH 没训过 / 老摘要
    *pRow = o.value(QStringLiteral("domainCentroidRow")).toDouble() + o.value(QStringLiteral("originRow")).toDouble();   // 20261106 ZJH 重心 + 偏移
    *pCol = o.value(QStringLiteral("domainCentroidCol")).toDouble() + o.value(QStringLiteral("originCol")).toDouble();
    double dShiftRow = 0.0, dShiftCol = 0.0;   // 20261110 ZJH 框挪到了找到的地方：定位点一起挪（就是找到的那一点）
    if (matchShift(&dShiftRow, &dShiftCol)) {
        *pRow += dShiftRow;
        *pCol += dShiftCol;
    }
    return std::isfinite(*pRow) && std::isfinite(*pCol);
}

// 20261106 ZJH 现场简化 P1c：选中条目的工具能不能画搜索框（两个键都是查找期键）
bool TemplatePageController::searchBoxCapable() const {
    const TemplateEntry* pE = current();   // 20261106 ZJH 选中的条目
    if (!pE || pE->eKind != TrainKind::Template) return false;   // 20261106 ZJH 只有模板类
    return trainKeysOf(pE->strToolType, m_registry.paramSpecs(pE->strToolType)).bSearchBox;   // 20261106 ZJH 两个键都在
}

// 20261106 ZJH 现场简化 P1c：线上那个搜索框（searchMode 不是 roi = 空）
QVariantMap TemplatePageController::searchBox() const {
    const TemplateEntry* pE = current();   // 20261106 ZJH 选中的条目
    if (!pE) return QVariantMap();
    const vision::StationDef* pSt = m_solution.station(pE->strStation);                   // 20261106 ZJH 条目所在工位
    const vision::FlowNode* pNode = pSt ? pSt->flow.node(pE->strNode) : nullptr;          // 20261106 ZJH 节点
    if (!pNode || pNode->params.value(QStringLiteral("searchMode")).toString() != QLatin1String("roi")) return QVariantMap();   // 20261106 ZJH 整幅图
    return pNode->params.value(QStringLiteral("searchRoi")).toMap();   // 20261106 ZJH 那个框
}

// 20261106 ZJH 现场简化 P1c：写搜索框——两个键一步撤销（同 setLive 的事后登记；合并键用 searchRoi），改了就生效、当场重评
bool TemplatePageController::setSearchBox(const QVariantMap& roi) {
    const TemplateEntry* pE = current();   // 20261106 ZJH 选中的条目
    if (!pE || !searchBoxCapable()) return false;   // 20261106 ZJH 没选中 / 这种工具没有搜索框
    const TemplateEntry e = *pE;                    // 20261106 ZJH 框前拷一份（同 setLive：框里可能重列清单）
    if (!permitFor(e)) return false;                // 20261106 ZJH 没权限：不改
    const bool bClear = roi.isEmpty();              // 20261106 ZJH 空 = 回整幅图
    QVariantMap box;                                // 20261106 ZJH 规整后的框（左上 / 右下）
    if (!bClear) {
        const double dR1 = roi.value(QStringLiteral("r1")).toDouble(), dR2 = roi.value(QStringLiteral("r2")).toDouble();   // 20261106 ZJH 两个行
        const double dC1 = roi.value(QStringLiteral("c1")).toDouble(), dC2 = roi.value(QStringLiteral("c2")).toDouble();   // 20261106 ZJH 两个列
        box = {{QStringLiteral("r1"), std::min(dR1, dR2)}, {QStringLiteral("c1"), std::min(dC1, dC2)},
               {QStringLiteral("r2"), std::max(dR1, dR2)}, {QStringLiteral("c2"), std::max(dC1, dC2)}};
    }
    const bool bRecord = !undoBegin().isEmpty();    // 20261106 ZJH 先核栈外写入（同 setLive）
    QString strErr;                                 // 20261106 ZJH 写不进时的原因
    // 20261106 ZJH 先写框再切方式：回整幅图时框照留（下次再切回来还是那个框）
    bool bOk = bClear || writeEntryLive(&m_solution, m_registry, e, QStringLiteral("searchRoi"), box, &strErr);
    if (bOk) bOk = writeEntryLive(&m_solution, m_registry, e, QStringLiteral("searchMode"), bClear ? QStringLiteral("full") : QStringLiteral("roi"), &strErr);
    if (bRecord) {   // 20261106 ZJH 事后登记一步（写失败也登记：方案没变不压，同 setLive）
        m_pUndoSession->recordApplied(bClear ? QCoreApplication::translate("quartz::ui::TemplatePageController", "清掉「%1」的搜索框").arg(entryTitle(e))
                                             : QCoreApplication::translate("quartz::ui::TemplatePageController", "改「%1」的搜索框").arg(entryTitle(e)),
                                      QStringLiteral("tpl/") + e.key() + QStringLiteral("/searchRoi"), false);
    }
    if (!bOk) {
        emit message(strErr, 3);   // 20261106 ZJH 错误级提示原因
        return false;
    }
    emit paramsWritten(e.strStation, e.strNode);   // 20261106 ZJH 同 setLive
    loadSelection();      // 20261106 ZJH 重读线上参数
    startEvalCurrent();   // 20261106 ZJH 搜索范围变了：当场重评（图上画新框与结果）
    emit changed();       // 20261106 ZJH 通知页面刷新
    return true;
}

// 20261111 ZJH 用户 11-11「匹配工具只有判定搜索个数没有设置搜索个数」：节点此刻的查找个数——三种匹配读节点的 numMatches（0 = 全部），别的条目一律 1
int TemplatePageController::nodeNumMatches(const TemplateEntry& e) const {
    if (e.eKind != TrainKind::Template) return 1;   // 20261111 ZJH 只有模板类有查找个数
    const QString& strType = e.strToolType;         // 20261111 ZJH 只看三种匹配
    if (strType != QLatin1String("ShapeMatch") && strType != QLatin1String("NccMatch") && strType != QLatin1String("DeformableMatch")) return 1;
    const vision::StationDef* pSt = m_solution.station(e.strStation);                  // 20261111 ZJH 条目所在工位
    const vision::FlowNode* pNode = pSt ? pSt->flow.node(e.strNode) : nullptr;         // 20261111 ZJH 节点
    return pNode ? pNode->params.value(QStringLiteral("numMatches"), 1).toInt() : 1;   // 20261111 ZJH 没写按缺省 1（同 wantsMultiCheck 的读法）
}

// 20261111 ZJH 这一帧「找到几个」：查找个数 ≠ 1 时是过门限的实例数（vecFound），= 1 时找到算 1 个
int TemplatePageController::foundCount() const {
    if (!m_lastEval.bRan || !m_lastEval.bFound) return 0;   // 20261111 ZJH 没跑成 / 最高分没过门限：0 个
    if (!m_lastEval.vecFound.isEmpty()) return static_cast<int>(m_lastEval.vecFound.size());   // 20261111 ZJH 找多个：过门限的那几个
    return 1;   // 20261111 ZJH 只找 1 个（或这一轮没收实例）：找到就是 1 个
}

// 20261111 ZJH 要不要在右栏「查找个数」那行下面提示「下游只量排第 1 的」并给「打开逐个检测」：个数 ≠ 1、规格里有逐个检测、节点还没开
bool TemplatePageController::numMatchesHintDue() const {
    const TemplateEntry* pE = current();   // 20261111 ZJH 选中的条目
    if (!pE || pE->eKind != TrainKind::Template) return false;   // 20261111 ZJH 只有模板类
    if (nodeNumMatches(*pE) == 1 || !currentKeys().lstLive.contains(QStringLiteral("numMatches"))) return false;   // 20261111 ZJH 个数 = 1 / 不是能找多个的匹配类：不提示
    const abi::ParamSpec spec = specOf(QStringLiteral("perInstance"));   // 20261111 ZJH 逐个检测的规格（没有 = 空规格）
    if (spec.strKey.isEmpty() || spec.type != abi::ParamType::Bool) return false;   // 20261111 ZJH 这个工具没有逐个检测：不提示
    const vision::StationDef* pSt = m_solution.station(pE->strStation);                  // 20261111 ZJH 条目所在工位
    const vision::FlowNode* pNode = pSt ? pSt->flow.node(pE->strNode) : nullptr;         // 20261111 ZJH 节点
    return pNode && !pNode->params.value(QStringLiteral("perInstance"), false).toBool();   // 20261111 ZJH 还没开才提示
}

// 20261111 ZJH 就地打开 / 关掉节点的「逐个检测」：走与 setLive 同一条链——写方案（记审计）、进撤销栈、paramsWritten、重读、重评、通知页面
bool TemplatePageController::setPerInstance(bool bOn, QString* pErr) {
    const TemplateEntry* pE = current();   // 20261111 ZJH 选中的条目
    if (!pE) {   // 20261111 ZJH 没选中：不改
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TemplatePageController", "先在左边选一条模板");
        return false;
    }
    const TemplateEntry e = *pE;   // 20261111 ZJH 框前拷一份（同 setLive：框里可能重列清单）
    if (!permitFor(e)) return false;   // 20261111 ZJH 没权限或框关了这条已不在：不改（permitFor 自己提示）
    const bool bRecord = !undoBegin().isEmpty();   // 20261111 ZJH 先核栈外写入，取改前快照（同 setLive：事后登记）
    QString strErr;   // 20261111 ZJH 写不进时的原因
    const bool bOk = writeEntryPerInstance(&m_solution, m_registry, e, bOn, &strErr);   // 20261111 ZJH 写进方案（只放行能找多个的匹配类）
    if (bRecord) {   // 20261111 ZJH 事后登记一步（写失败也登记：方案没变不压，同 setLive）
        m_pUndoSession->recordApplied(QCoreApplication::translate("quartz::ui::TemplatePageController", "改「%1」的%2").arg(entryTitle(e), specLabel(QStringLiteral("perInstance"))),
                                      QStringLiteral("tpl/") + e.key() + QStringLiteral("/perInstance"), false);   // 20261111 ZJH 合并键另起，不与查找个数混
    }
    if (!bOk) {   // 20261111 ZJH 没写成
        if (pErr) *pErr = strErr;                  // 20261111 ZJH 交回原因
        emit message(strErr, 3);                   // 20261111 ZJH 错误级提示原因
        return false;
    }
    emit paramsWritten(e.strStation, e.strNode);   // 20261111 ZJH 别的参数视图跟上（同 setLive）
    loadSelection();      // 20261111 ZJH 重读选中条目的线上参数
    startEvalCurrent();   // 20261111 ZJH 重评（开了逐个检测，插件在单个实例上也标 #k）
    emit changed();       // 20261111 ZJH 通知页面刷新（提示行跟着收起）
    return true;          // 20261111 ZJH 改成了
}

// 20261111 ZJH 别处（整页右栏下面的参数面板、编辑器属性表）提交了某节点的参数：选中的正是它就让页面跟上；
// 评审 S3：改的是查找期键（查找个数、最低分数、角度窗等）或搜索框键、或整体刷新（键给空）时，页面结果要重评、跟着新（图上标记、个数、效果条）；
// 训练 / 回测在途（作业忙）时不读盘、不抢作业：只欠着一次评估（m_bEvalPending），作业空了由 startQueued 补，结果是新的。与查找无关的键（建模键等）不重评
void TemplatePageController::onNodeParamsElsewhere(const QString& strStation, const QString& strNode, const QString& strKey) {
    const TemplateEntry* pE = current();   // 20261111 ZJH 选中的条目
    if (!pE || pE->eKind != TrainKind::Template || pE->strStation != strStation || pE->strNode != strNode) return;   // 20261111 ZJH 不是选中的这个节点：不管
    const TrainKeys keys = currentKeys();   // 20261111 ZJH 选中条目的键集（查找期键在 lstLive 里）
    // 20261111 ZJH 要不要重评：整体刷新（键给空）、查找个数、查找期键、搜索框的两个键（searchMode / searchRoi 不在 lstLive 里，单列）
    const bool bRefind = strKey.isEmpty() || strKey == QLatin1String("numMatches") || keys.lstLive.contains(strKey)
                         || (keys.bSearchBox && (strKey == QLatin1String("searchMode") || strKey == QLatin1String("searchRoi")));
    if (bRefind) {
        if (busy()) {                  // 20261111 ZJH 训练 / 回测在途：不抢、不读盘，欠着一次评估，作业空了再补（同 startEvalCurrent 忙时的做法）
            m_bEvalPending = true;     // 20261111 ZJH 欠着
        } else {                       // 20261111 ZJH 作业空着：重读线上参数、重评
            loadSelection();
            startEvalCurrent();
        }
    }
    emit changed();   // 20261111 ZJH 页面跟上（右栏编辑器刷值、提示行显隐）
}

// ---------------------------------------------------------------- 多模板 / 训练集

// 20261031 ZJH 形状匹配加一份停用的空模板，选中新的那份，返回是否选中
bool TemplatePageController::addTemplate() {
    const TemplateEntry* pE = current();  // 20261031 ZJH 选中的条目
    if (!pE || pE->strToolType != QLatin1String("ShapeMatch")) {  // 20261031 ZJH 只有形状匹配能挂多份
        // 20261031 ZJH 警示级提示：只有形状匹配能挂多份
        emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "只有形状匹配能挂多份模板"), 2);
        return false;              // 20261031 ZJH 不加
    }
    if (busy()) return false;      // 20261031 ZJH 作业在跑：不加
    const TemplateEntry e = *pE;   // 20261011 ZJH Q2c 评审 F11：框前拷一份
    if (!permitFor(e)) return false;  // 20261031 ZJH 没权限或框关了这条已不在：不加
    const QString strStation = e.strStation;  // 20261031 ZJH 记下工位名，下面重列后条目引用会失效
    const QString strNode = e.strNode;        // 20261031 ZJH 记下节点名
    QString strErr;                   // 20261031 ZJH 加不进时的原因
    const QByteArray baUndo = undoBegin();   // 20261025 ZJH P2-b4b
    // 20261111 ZJH S3c（评审 N2）：新那一份不能接手别人的版本史——取名跳过「盘上已有版本清单」的名字（按文件键判）
    const auto fnNameTaken = [this, e](const QString& strName) {
        TemplateEntry eTry = e;   // 20261111 ZJH 借选中的条目拼出候选名对应的清单路径
        eTry.nTemplate = 0;
        eTry.strTemplate = strName;
        return QFile::exists(store(eTry).manifestPath(eTry.strStation, eTry.fileKey()));
    };
    // 20261112 ZJH 走查 D：节点此刻是单模板写法（templates 清单为空）吗？是的话加第二份会把它收成清单的第 0 份，条目键从「工位/节点」变成「工位/节点#模板名」，
    // 版本清单文件按条目键定名——原来的版本记录要跟着迁到第 0 份名下，否则原模板显示「未登记 / 还没回测过 / 还没有版本」
    const vision::StationDef* pStBefore = m_solution.station(strStation);   // 20261112 ZJH 加之前的工位
    const vision::FlowNode* pNodeBefore = pStBefore ? pStBefore->flow.node(strNode) : nullptr;   // 20261112 ZJH 加之前的节点
    const QString strTemplatesBefore = pNodeBefore ? pNodeBefore->params.value(keyTemplates()).toString() : QString();   // 20261112 ZJH 加之前的清单原文（回滚用）
    const bool bConvert = e.nTemplate < 0 && parseTemplates(strTemplatesBefore).isEmpty();   // 20261112 ZJH 单模板写法：这次会转成清单
    vision::TemplateVersionStore stConv = store(e);   // 20261112 ZJH 版本库（转换迁移用）
    ConvertAuto convAuto;   // 20261112 ZJH 转换时自动登记一版的原料
    if (bConvert) {   // 20261112 ZJH 迁移前置检查：旧清单读得出才加——读不出就搬不过去，动方案之前拒掉（整步不生效、不用回滚）
        QVector<vision::TemplateVersion> vecOldVersions;   // 20261112 ZJH 旧清单里的版本（这里只为核对读得出）
        QJsonObject jsOldLast;                             // 20261112 ZJH 旧清单里的最近一次回测
        QString strLoadErr;                                // 20261112 ZJH 读不出的原因
        if (!stConv.load(e.strStation, e.fileKey(), &vecOldVersions, &jsOldLast, &strLoadErr, e.key())) {
            // 20261112 ZJH 遗留修 3：分清两种读不出——清单是好的、只是记着别的条目（撞名）：不是坏文件，照旧拒绝、不给收走；
            // 文件本身坏了：给自救——第一次点说明并进待确认，10 秒内对同一条再点一次，把坏清单改名收到一边（.orphan-时刻，不删）、版本记录从头记
            QString strIgnore;   // 20261112 ZJH 不核属主再读一次的原因（不用）
            const bool bCorrupt = !stConv.load(e.strStation, e.fileKey(), &vecOldVersions, &jsOldLast, &strIgnore);   // 20261112 ZJH 不核属主也读不出 = 文件坏了
            constexpr qint64 kRepairWindowMs = 10000;   // 20261112 ZJH 待确认的有效时间
            const bool bArmed = bCorrupt && m_strRepairArmedKey == e.key() && m_repairArmedAt.isValid() && m_repairArmedAt.elapsed() < kRepairWindowMs;   // 20261112 ZJH 这是确认的那一下吗
            if (!bCorrupt) {   // 20261112 ZJH 撞名：照旧拒绝
                emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "加不了：这个模板的版本清单读不出来，转成多模板时搬不过去（%1）").arg(strLoadErr), 3);
                return false;   // 20261112 ZJH 没加成：方案没动
            }
            if (!bArmed) {     // 20261112 ZJH 第一次点：说明原因、进待确认
                m_strRepairArmedKey = e.key();   // 20261112 ZJH 记下是哪一条
                m_repairArmedAt.start();         // 20261112 ZJH 开始计时
                emit message(QCoreApplication::translate("quartz::ui::TemplatePageController",
                                                         "加不了：这个模板的版本清单坏了（%1）。10 秒内再点一次「新增模板」：把坏清单改名收到一边（不删除），版本记录从头记，然后继续").arg(strLoadErr), 3);
                return false;   // 20261112 ZJH 这一下不加：方案没动
            }
            m_strRepairArmedKey.clear();   // 20261112 ZJH 确认用掉了
            QString strArchErr;            // 20261112 ZJH 收不走的原因
            QString strArchivedTo;         // 20261112 ZJH 收到哪了
            if (!stConv.archiveEntry(e.strStation, e.fileKey(), &strArchErr, &strArchivedTo)) {   // 20261112 ZJH 把坏清单改名收走
                emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "加不了：坏的版本清单收不走（%1）").arg(strArchErr), 3);
                return false;   // 20261112 ZJH 没加成：方案没动
            }
            emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "坏的版本清单已收到 %1，版本记录从头记").arg(QFileInfo(strArchivedTo).fileName()), 2);   // 20261112 ZJH 说收到哪了
        } else {
            m_strRepairArmedKey.clear();   // 20261112 ZJH 清单读得出：没有待确认的事
        }
        convAuto.paramsBefore = readEntryModel(m_solution, m_registry, e);   // 20261112 ZJH 转换前单模板的建模键现值（认转换前的线上版本）
        convAuto.strNote = QStringLiteral("转为多模板时自动登记");   // 20261112 ZJH 版本说明是数据，照旧中文（i18n: skip）
        convAuto.strUser = m_hooks.fnUser ? m_hooks.fnUser() : QString();   // 20261112 ZJH 此刻点「新增模板」的人
        convAuto.nTimeMs = QDateTime::currentMSecsSinceEpoch();             // 20261112 ZJH 转换时刻
    }
    // 20261112 ZJH 走查 D 回滚修：转换时**先迁版本清单、后写方案**——迁不动，方案从没被写过（不需要「回滚写」：原来回滚用 setParams 写 templates=""，
    // 节点原本没有 templates 键时键反而有了、删掉的 recipeUnset 标记回不来、多记一条审计、方案仍是脏的，快照与撤销基线对不上，下一次 undoBegin 判成栈外写入、清空整个撤销栈）；
    // 方案写失败再把清单迁回。第 0 份叫什么要先算出来（addTemplateItem 只算不写：bPlanOnly），写的是同一份算好的清单
    const auto pConvTrace = std::make_shared<ConvertTrace>();   // 20261112 ZJH 这次转换的记录（撤销 / 重做的回调持有）
    // 20261112 ZJH 遗留修 1：同一资产目录下别的配方还按原名字看这份版本记录——复制过去、原名字下那份留给它们（方案级条目的参数不随配方，转换对所有配方一起生效，不算）
    const QStringList lstSharing = (bConvert && m_fnSharedHistory && !entryScoped(e)) ? m_fnSharedHistory(strStation, strNode) : QStringList();
    pConvTrace->bKeepOld = !lstSharing.isEmpty();   // 20261112 ZJH 有人共用：留旧清单
    TemplateEntry eSlot0 = e;   // 20261112 ZJH 转换后第 0 份的条目（原来那份收成的）
    QString strSelAfterKey;     // 20261112 ZJH 新增的那一份（添加后选中它）的条目键
    int nNew = -1;              // 20261112 ZJH 新那一份的序号
    const auto fnClear = [this](const TemplateEntry& eAt, QString* pArchived, QString* pWhy) { return clearManifestSlot(eAt, pArchived, pWhy); };   // 20261112 ZJH 目标键位置腾空（非活条目遗留的收成 .orphan）
    if (bConvert) {
        QVector<TemplateItem> vecPlan;   // 20261112 ZJH 算好的新清单（还没写）
        nNew = addTemplateItem(&m_solution, m_registry, strStation, strNode, &strErr, fnNameTaken, &vecPlan, true);   // 20261112 ZJH 只算不写
        if (nNew < 0 || nNew >= vecPlan.size()) {   // 20261112 ZJH 算不出（指定了模型文件、清单坏了……）
            emit message(strErr, 3);
            return false;
        }
        TemplateEntry eNewSlot = e;   // 20261112 ZJH 新增那一份的条目键（工位/节点#名字）
        eNewSlot.nTemplate = nNew;
        eNewSlot.strTemplate = vecPlan.at(nNew).strName;
        strSelAfterKey = eNewSlot.key();
        eSlot0.nTemplate = 0;   // 20261112 ZJH 转换后第 0 份的名字与建模键快照
        eSlot0.strTemplate = vecPlan.at(0).strName;
        eSlot0.bTemplateOn = vecPlan.at(0).bOn;
        convAuto.params = templateItemModel(vecPlan.at(0));   // 20261112 ZJH 自动登记那一版的参数（与写进方案后 readEntryModel 读到的逐键相同）
        convAuto.bRegister = isModelTrained(convAuto.params, m_hooks.strRecipesDir);   // 20261112 ZJH 原模板训练过才登记（没训练过 = 没有东西可登记，不造版本）
        convAuto.files = vision::templateFileRefs(modelFiles(eSlot0, convAuto.params), m_hooks.strRecipesDir);   // 20261112 ZJH 用到的文件与指纹（文件没动，只换了条目键）
        QString strMoveWhy;   // 20261112 ZJH 迁不动的原因
        if (!convertVersionsMove(stConv, e, eSlot0, true, convAuto, pConvTrace.get(), fnClear, &strMoveWhy)) {
            emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "加不了：版本记录搬不过去（%1）。方案没有改动").arg(strMoveWhy), 3);
            return false;   // 20261112 ZJH 没加成：方案没被写过、盘上都回到转换前
        }
        if (!commitTemplateList(&m_solution, m_registry, strStation, strNode, vecPlan, &strErr)) {   // 20261112 ZJH 写方案
            QString strBack;   // 20261112 ZJH 迁回去的原因（只在失败路径，不再往外说）
            convertVersionsMove(stConv, eSlot0, e, false, convAuto, pConvTrace.get(), fnClear, &strBack);   // 20261112 ZJH 写失败：清单迁回原键
            emit message(strErr, 3);
            return false;
        }
        if (!lstSharing.isEmpty())   // 20261112 ZJH 遗留修 1：告诉用户版本记录给谁留了一份
            emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "配方「%1」也用着这个模板的版本记录：已给它留了一份").arg(lstSharing.join(QCoreApplication::translate("quartz::ui::TemplatePageController", "、"))), 1);
        // 20261112 ZJH 注：转换前单模板条目的草稿按旧键记，转换后旧键不再有条目；草稿里是整套建模键，搬到清单里的第 0 份会被拒（那里只认 5 个键），所以不迁，照旧留在旧键下（同转换前的行为）
    } else {   // 20261112 ZJH 本来就是清单写法：不涉及版本清单迁移，照旧一步写进方案
        nNew = addTemplateItem(&m_solution, m_registry, strStation, strNode, &strErr, fnNameTaken);  // 20261031 ZJH 往节点的模板清单里加一份，交回它的序号，失败为负
        if (nNew < 0) {                   // 20261031 ZJH 加失败
            emit message(strErr, 3);      // 20261031 ZJH 错误级提示原因
            return false;                 // 20261031 ZJH 没加成
        }
        const vision::StationDef* pStAfter = m_solution.station(strStation);   // 20261112 ZJH 加之后的工位
        const vision::FlowNode* pNodeAfter = pStAfter ? pStAfter->flow.node(strNode) : nullptr;   // 20261112 ZJH 加之后的节点
        const QVector<TemplateItem> vecAfter = pNodeAfter ? parseTemplates(pNodeAfter->params.value(keyTemplates()).toString()) : QVector<TemplateItem>();   // 20261112 ZJH 加之后的清单
        if (nNew < vecAfter.size()) {   // 20261112 ZJH 新增那一份的条目键（工位/节点#名字）
            TemplateEntry eNewSlot = e;
            eNewSlot.nTemplate = nNew;
            eNewSlot.strTemplate = vecAfter.at(nNew).strName;
            strSelAfterKey = eNewSlot.key();
        }
    }
    // 20261031 ZJH 登记一步撤销
    const QString strUndoText = QCoreApplication::translate("quartz::ui::TemplatePageController", "给「%1」加一份模板").arg(strNode);   // 20261031 ZJH 撤销栈上的说法
    const QByteArray baAfterAdd = m_pUndoSession ? m_pUndoSession->stepSnapshot() : QByteArray();   // 20261112 ZJH 加之后的方案快照
    if (bConvert && m_pUndoSession && !baUndo.isEmpty() && baAfterAdd != baUndo) {
        // 20261112 ZJH 走查 D：转换步骤是一步「反向命令」——撤销：版本清单迁回原键（内容与转换前一致）、再换回方案；重做：方案再换成转换后、清单再迁过去。
        // 顺序同改名的撤销：清单先迁、方案后换（applyStep 换完方案页面就按方案重列重读版本，那时清单必须已在对的键下）；迁不动这一步就失败、不换方案
        UndoSession* pSession = m_pUndoSession;   // 20261112 ZJH 撤销栈
        const QPointer<TemplatePageController> pSelf(this);   // 20261112 ZJH 控制器先没了：回调里只换方案
        const QByteArray baBeforeAdd = baUndo;    // 20261112 ZJH 加之前的方案快照
        const TemplateEntry eOld = e;             // 20261112 ZJH 转换前的单模板条目
        const ConvertAuto autoCopy = convAuto;    // 20261112 ZJH 自动登记的原料（重做时再登记一遍用同一份）
        pSession->recordAction(strUndoText,
                               [pSelf, pSession, baBeforeAdd, baAfterAdd, eOld, eSlot0, autoCopy, pConvTrace](QString* pWhy) {   // 20261112 ZJH 撤销
                                   if (pSelf) {
                                       QString strWhy;   // 20261112 ZJH 迁不动的原因
                                       vision::TemplateVersionStore st = pSelf->store(eOld);   // 20261112 ZJH 版本库
                                       const auto fnClear = [pSelf](const TemplateEntry& eAt, QString* pArchived, QString* pWhy2) { return pSelf->clearManifestSlot(eAt, pArchived, pWhy2); };
                                       if (!convertVersionsMove(st, eSlot0, eOld, false, autoCopy, pConvTrace.get(), fnClear, &strWhy)) { if (pWhy) *pWhy = strWhy; return false; }   // 20261112 ZJH 迁不动：不换方案
                                       if (pSelf->m_strSelected.startsWith(eOld.key() + QLatin1Char('#'))) pSelf->m_strSelected = eOld.key();   // 20261112 ZJH 选中的是转换后的某一份：回到单模板条目
                                   }
                                   pSession->applyStep(baAfterAdd, baBeforeAdd);   // 20261112 ZJH 方案换回加之前
                                   if (pSession->stepFailedSoFar()) {   // 20261112 ZJH 方案没换成：清单迁回转换后
                                       if (pSelf) {
                                           QString strBack;   // 20261112 ZJH 迁回去的原因（只在失败路径，不再往外说）
                                           vision::TemplateVersionStore st = pSelf->store(eOld);
                                           const auto fnClear = [pSelf](const TemplateEntry& eAt, QString* pArchived, QString* pWhy2) { return pSelf->clearManifestSlot(eAt, pArchived, pWhy2); };
                                           convertVersionsMove(st, eOld, eSlot0, true, autoCopy, pConvTrace.get(), fnClear, &strBack);
                                       }
                                       return false;
                                   }
                                   return true;   // 20261112 ZJH 撤销成了
                               },
                               [pSelf, pSession, baBeforeAdd, baAfterAdd, eOld, eSlot0, autoCopy, pConvTrace, strSelAfterKey](QString* pWhy) {   // 20261112 ZJH 重做
                                   if (pSelf) {
                                       QString strWhy;   // 20261112 ZJH 迁不动的原因
                                       vision::TemplateVersionStore st = pSelf->store(eOld);   // 20261112 ZJH 版本库
                                       const auto fnClear = [pSelf](const TemplateEntry& eAt, QString* pArchived, QString* pWhy2) { return pSelf->clearManifestSlot(eAt, pArchived, pWhy2); };
                                       if (!convertVersionsMove(st, eOld, eSlot0, true, autoCopy, pConvTrace.get(), fnClear, &strWhy)) { if (pWhy) *pWhy = strWhy; return false; }   // 20261112 ZJH 迁不动：不换方案
                                       if (pSelf->m_strSelected == eOld.key() && !strSelAfterKey.isEmpty()) pSelf->m_strSelected = strSelAfterKey;   // 20261112 ZJH 选中的是单模板条目：改选新增的那一份（与第一次加完一样）
                                   }
                                   pSession->applyStep(baBeforeAdd, baAfterAdd);   // 20261112 ZJH 方案再换成加之后
                                   if (pSession->stepFailedSoFar()) {   // 20261112 ZJH 方案没换成：清单迁回原键
                                       if (pSelf) {
                                           QString strBack;   // 20261112 ZJH 迁回去的原因
                                           vision::TemplateVersionStore st = pSelf->store(eOld);
                                           const auto fnClear = [pSelf](const TemplateEntry& eAt, QString* pArchived, QString* pWhy2) { return pSelf->clearManifestSlot(eAt, pArchived, pWhy2); };
                                           convertVersionsMove(st, eSlot0, eOld, false, autoCopy, pConvTrace.get(), fnClear, &strBack);
                                       }
                                       return false;
                                   }
                                   return true;   // 20261112 ZJH 重做成了
                               });
    } else {
        undoCommit(strUndoText, baUndo);   // 20261031 ZJH 登记一步撤销（本来就是清单写法 / 不登记撤销时）
    }
    emit paramsWritten(strStation, strNode);   // 20261011 ZJH Q2c 评审 F17
    refresh();  // 20261031 ZJH 按方案重列清单
    for (const TemplateEntry& x : m_list.vecEntries) {  // 20261031 ZJH 找新加的那一份
        if (x.strStation == strStation && x.strNode == strNode && x.nTemplate == nNew) return select(x.key());  // 20261031 ZJH 找到就选中它
    }
    return false;  // 20261031 ZJH 没找到：选不上
}

// 20261031 ZJH 删掉选中的那一份多模板，至少留一份，选中同一节点剩下的第一份
// 20261111 ZJH S3c（评审 N2）：这一份的版本清单随删除收成 .orphan 并登记进撤销（撤销删除时搬回、重做再收走）——不留在原位给同名的新模板接手
// 20261112 ZJH S3d：先收清单、再删方案（收不走就整个不删）；只收「清单里记的条目键就是这一份」的（对不上不收）；撤销一律先腾空原位（评审 R1）、重做收不走整步失败（评审 R3）
bool TemplatePageController::removeTemplate() {
    const TemplateEntry* pE = current();  // 20261031 ZJH 选中的条目
    if (!pE || pE->nTemplate < 0) {       // 20261031 ZJH 没选中或不是多模板里的一份
        // 20261031 ZJH 警示级提示：选中的不是多模板的一份
        emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "选中的不是多模板里的一份"), 2);
        return false;                     // 20261031 ZJH 不删
    }
    if (busy()) return false;      // 20261031 ZJH 作业在跑：不删
    const TemplateEntry e = *pE;   // 20261011 ZJH Q2c 评审 F11：框前拷一份
    if (!permitFor(e)) return false;         // 20261031 ZJH 没权限或框关了这条已不在：不删
    QString strErr;                // 20261031 ZJH 删不了时的原因
    const QByteArray baBefore = undoBegin();   // 20261025 ZJH P2-b4b：改前快照（不登记时为空）
    // 20261112 ZJH S3d：这份清单是不是这一份自己的——清单在、记的条目键就是被删这一份才收；对不上（共用资产目录而清单按配方分开时可能撞上别人的）/ 老格式没记键都不收，记一行日志
    const auto pTrace = std::make_shared<ManifestTrace>();   // 20261111 ZJH 收走的路径记在这里（撤销 / 重做各用一份）
    const QString strManifest = store(e).manifestPath(e.strStation, e.fileKey());   // 20261112 ZJH 这一份的清单位置
    QString strOwner;   // 20261112 ZJH 清单里记的条目键
    const bool bHasManifest = QFile::exists(strManifest);   // 20261112 ZJH 那里有没有清单
    const bool bOwned = bHasManifest && store(e).entryKeyOf(e.strStation, e.fileKey(), &strOwner) && vision::sameEntryKey(strOwner, e.key());   // 20261112 ZJH 是这一份自己的
    if (bHasManifest && !bOwned) {
        QZ_LOGW("TemplatePage", QStringLiteral("删除模板「%1」：版本清单 %2 记的条目键是「%3」，不是这一份，不收走").arg(e.key(), strManifest, strOwner));   // i18n: skip（日志）
    }
    QString strArchErr;   // 20261111 ZJH 收不走的原因
    if (bOwned && !store(e).archiveEntry(e.strStation, e.fileKey(), &strArchErr, &pTrace->strArchivedNew)) {   // 20261112 ZJH 先收：收不走（被占用）就不删，免得清单留给同名的新模板接手
        emit message(strArchErr, 3);
        return false;
    }
    // 20261031 ZJH 从模板清单里删掉这一份，删不了交回原因
    if (!removeTemplateItem(&m_solution, m_registry, e, &strErr)) {
        if (!pTrace->strArchivedNew.isEmpty()) {   // 20261112 ZJH S3d：删不了（比如至少留一份）：刚收走的清单放回原位
            QString strBack;
            store(e).restoreArchived(pTrace->strArchivedNew, e.strStation, e.fileKey(), &strBack);
        }
        emit message(strErr, 2);             // 20261031 ZJH 警示级提示原因
        return false;                        // 20261031 ZJH 没删
    }
    const QByteArray baAfter = m_pUndoSession ? m_pUndoSession->stepSnapshot() : QByteArray();   // 20261111 ZJH S3c：改后快照
    // 20261111 ZJH S3c：登记一步撤销——撤销：先把清单位置腾空（同名新模板留下的非活清单挤走）、再把收走的清单搬回，最后换回方案；重做：先收走清单，再删方案里那一份，并把挤走的放回
    if (m_pUndoSession && !baBefore.isEmpty() && baAfter != baBefore) {
        UndoSession* pSession = m_pUndoSession;   // 20261111 ZJH 撤销栈
        const QPointer<TemplatePageController> pSelf(this);   // 20261111 ZJH 控制器先没了：回调里什么都不做
        pSession->recordAction(QCoreApplication::translate("quartz::ui::TemplatePageController", "删掉模板「%1」").arg(entryTitle(e)),
                               [pSelf, pSession, baBefore, baAfter, e, pTrace](QString* pWhy) {   // 20261111 ZJH 撤销
                                   if (pSelf) {
                                       QString strWhy;   // 20261111 ZJH 腾位 / 搬回的原因
                                       // 20261112 ZJH S3d（评审 R1）：无论删除当时收没收过清单，原位都要先腾空——删没训练过的份、新增同名再训练，原位上是新那份的清单，不腾就让恢复回来的这份读到别人的历史
                                       if (!pSelf->clearManifestSlot(e, &pTrace->strArchivedOld, &strWhy)) { if (pWhy) *pWhy = strWhy; return false; }   // 20261111 ZJH 原位被活条目占着 / 属主不明：这一步撤不了
                                       if (!pTrace->strArchivedNew.isEmpty()) {   // 20261112 ZJH 删除当时收走过清单：搬回原位
                                           if (!pSelf->store(e).restoreArchived(pTrace->strArchivedNew, e.strStation, e.fileKey(), &strWhy)) {
                                               if (pTrace->strArchivedOld.isEmpty() == false) pSelf->store(e).restoreArchived(pTrace->strArchivedOld, e.strStation, e.fileKey(), &strWhy);   // 20261112 ZJH 搬不回：刚挤走的放回原位，整步失败
                                               if (pWhy) *pWhy = strWhy;
                                               return false;
                                           }
                                           pTrace->strArchivedNew.clear();   // 20261111 ZJH 已搬回
                                       }
                                   }
                                   pSession->applyStep(baAfter, baBefore);   // 20261111 ZJH 方案换回删之前（页面重列时版本清单已在原位）
                                   return !pSession->stepFailedSoFar();
                               },
                               [pSelf, pSession, baBefore, baAfter, e, pTrace](QString* pWhy) {   // 20261111 ZJH 重做
                                   if (pSelf) {
                                       QString strWhy;   // 20261112 ZJH 收走 / 放回失败的原因
                                       const QString strManifestNow = pSelf->store(e).manifestPath(e.strStation, e.fileKey());   // 20261112 ZJH 原位
                                       // 20261112 ZJH S3d（评审 R3）：那里有清单就必须收走（收不走 = 被占用）：整步失败，方案不动
                                       QString strArchivedNow;   // 20261112 ZJH 这一次收走的
                                       if (QFile::exists(strManifestNow) && !pSelf->store(e).archiveEntry(e.strStation, e.fileKey(), &strWhy, &strArchivedNow)) {
                                           if (pWhy) *pWhy = strWhy;
                                           return false;
                                       }
                                       if (!pTrace->strArchivedOld.isEmpty()) {   // 20261111 ZJH 撤销时被挤走的清单（新模板的）放回原位
                                           if (!pSelf->store(e).restoreArchived(pTrace->strArchivedOld, e.strStation, e.fileKey(), &strWhy)) {   // 20261112 ZJH 放不回：刚收走的搬回去，整步失败
                                               if (!strArchivedNow.isEmpty()) pSelf->store(e).restoreArchived(strArchivedNow, e.strStation, e.fileKey(), &strWhy);
                                               if (pWhy) *pWhy = strWhy;
                                               return false;
                                           }
                                           pTrace->strArchivedOld.clear();   // 20261112 ZJH 已放回
                                       }
                                       pTrace->strArchivedNew = strArchivedNow;   // 20261112 ZJH 记下这一次收走的（下一次撤销搬回）
                                   }
                                   pSession->applyStep(baBefore, baAfter);   // 20261111 ZJH 方案再删掉那一份
                                   return !pSession->stepFailedSoFar();
                               });
    }
    m_mapDraft.remove(e.key());                    // 20261031 ZJH 这一份的草稿一并丢掉
    emit paramsWritten(e.strStation, e.strNode);   // 20261011 ZJH Q2c 评审 F17
    refresh();  // 20261031 ZJH 按方案重列清单
    for (const TemplateEntry& x : m_list.vecEntries) {   // 20261011 ZJH 选中同一节点剩下的第一份
        if (x.strStation == e.strStation && x.strNode == e.strNode) {  // 20261031 ZJH 同一节点剩下的第一份
            select(x.key());  // 20261031 ZJH 选中它
            break;
        }
    }
    return true;  // 20261031 ZJH 删成了
}

// 20261111 ZJH S3 修（评审 I9）：选中条目与工作台此刻的工位对不上时的说法
QString TemplatePageController::contextMismatchWhy() const {
    const QString strCtx = m_fnContextStation ? m_fnContextStation() : QString();   // 20261111 ZJH 工作台此刻的工位（空 = 不限）
    const TemplateEntry* pE = current();   // 20261111 ZJH 选中的条目
    if (!pE || strCtx.isEmpty() || pE->strStation == strCtx) return QString();   // 20261111 ZJH 没选中 / 不限 / 对得上：不拦
    return QCoreApplication::translate("quartz::ui::TemplatePageController", "模板页对着「%1」，工作台上选的是「%2」：没训练。在工作台上点一下要做的那个工具再训").arg(pE->strStation, strCtx);
}

// 20261111 ZJH S3 修（评审 I3）：停掉改了马上重训的防抖
bool TemplatePageController::suspendRetrain() {
    const bool bWasScheduled = m_retrainTimer.isActive();   // 20261111 ZJH 停之前排着没有
    m_retrainTimer.stop();
    return bWasScheduled;
}

// 20261111 ZJH S3 修：文件框关了（取消 / 失败）：把停掉的防抖补上（条件同到点时的判断，不满足就不补）
void TemplatePageController::resumeRetrain(bool bWasScheduled) {
    if (!bWasScheduled || !m_bLiveRetrain || !current() || current()->key() != m_strRetrainKey) return;   // 20261111 ZJH 本来没排 / 关了 / 换了条目
    if (draft().dirty() && liveRetrainImageOk()) scheduleRetrain();   // 20261111 ZJH 草稿还有改动、眼前是能重训的图：重新排上
}

// 20261112 ZJH S3d（评审建议 2）：起一份新草稿并记成「按合成图做的」（见头文件）
void TemplatePageController::beginGeneratedDraft(const QString& strStep) {
    if (!current()) return;   // 20261112 ZJH 没选中：没有草稿可起
    const QString strKey = m_strSelected;                       // 20261112 ZJH 条目键
    const bool bHad = m_mapDraft.contains(strKey);              // 20261112 ZJH 起之前有没有草稿
    const TemplateDraft before = m_mapDraft.value(strKey);      // 20261112 ZJH 起之前那份草稿（撤销放回）
    beginGenDefer(strKey, bHad, before, strStep);   // 20261112 ZJH P1b 现象 B：延迟登记——这一步与随后的放框都不单独压，训练生效只压训练那一步，没生效补压一条
    TemplateDraft fresh;                // 20261112 ZJH 新草稿：什么都没有
    fresh.bFromGenerated = true;        // 20261112 ZJH 记成按合成图做的
    fresh.nGenSerial = m_nGenSerial;    // 20261112 ZJH P1b：按哪一张合成图做的（useGeneratedImage 刚换上的那张）
    m_mapDraft[strKey] = fresh;         // 20261112 ZJH 旧草稿整个作废
}

// 20261111 ZJH S3 修：把一个模板包的内容放进这一条的草稿并换图（见头文件）
bool TemplatePageController::installBundle(const BundleContent& content, const QString& strLabel, const QString& strNote, QStringList* plstNotApplied) {
    const TemplateEntry* pE = current();   // 20261111 ZJH 选中的条目
    if (!pE || pE->eKind != TrainKind::Template) {   // 20261111 ZJH 只有模板类有训练图与草稿
        emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "这一条不是模板类，不能装模板包"), 2);   // 20261111 ZJH 说原因
        return false;   // 20261111 ZJH 装不进来：到此为止
    }
    if (m_bCurrentFrameOnly) {   // 20261111 ZJH 现场改模板：图固定当前帧
        emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "现场改模板只用当前帧，不装模板包"), 2);   // 20261111 ZJH 说原因
        return false;   // 20261111 ZJH 装不进来：到此为止
    }
    if (busy()) {   // 20261111 ZJH 在途的训练 / 撤回回来会盖掉装进来的草稿
        emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "正在回测 / 撤回，等它跑完"), 2);   // 20261111 ZJH 说原因
        return false;   // 20261111 ZJH 装不进来：到此为止
    }
    if (!content.hoRef.IsInitialized()) {   // 20261111 ZJH S3c（评审建议 7）：没有参考图：不装，说原因（原来悄悄交回假）
        emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "模板包里没有可用的参考图，装不进来"), 2);   // 20261111 ZJH 说原因
        return false;   // 20261111 ZJH 装不进来：到此为止
    }
    const TemplateEntry e = *pE;   // 20261111 ZJH 拷一份（下面不会重列，但习惯一致）
    const TrainKeys keys = trainKeysOf(e.strToolType, m_registry.paramSpecs(e.strToolType));   // 20261111 ZJH 这条的键集
    const bool bMulti = e.nTemplate >= 0;   // 20261111 ZJH 多模板里的一份
    const QString strMaskKey = bMulti ? QStringLiteral("maskFile") : keys.strMaskKey;          // 20261111 ZJH 掩模键（多模板那份固定叫 maskFile）
    const QString strClutterKey = bMulti ? QStringLiteral("clutterFile") : keys.strClutterKey;   // 20261111 ZJH 负区域键
    TemplateDraft draftNew;   // 20261111 ZJH 新草稿：包的内容（旧草稿整个作废）
    draftNew.bFromGenerated = true;   // 20261111 ZJH S3c（评审 N6）：这份草稿是按包里那张图做的
    if (!content.roiModel.isEmpty()) { draftNew.bRoi = true; draftNew.roi = content.roiModel; }   // 20261111 ZJH 模型框
    // 20261111 ZJH 掩模：包里有 → 进草稿；包里没有而线上有 → 记成清空（装完要和包一致，不残留原来的）
    if (!strMaskKey.isEmpty()) {   // 20261111 ZJH 这个工具有掩模键
        if (content.bHasMask) { draftNew.bMask = true; draftNew.hoMask = content.hoMask; }   // 20261111 ZJH 包里有掩模：进草稿
        else if (!m_onlineModel.value(strMaskKey).toString().isEmpty()) draftNew.bMaskCleared = true;
    } else if (content.bHasMask && plstNotApplied) *plstNotApplied << QStringLiteral("maskFile");
    if (!strClutterKey.isEmpty()) {   // 20261111 ZJH 负区域同掩模
        if (content.bHasClutter) { draftNew.bClutter = true; draftNew.hoClutter = content.hoClutter; }   // 20261111 ZJH 包里有负区域：进草稿
        else if (!m_onlineModel.value(strClutterKey).toString().isEmpty()) draftNew.bClutterCleared = true;
    } else if (content.bHasClutter && plstNotApplied) *plstNotApplied << QStringLiteral("clutterFile");
    // 20261111 ZJH S3c（评审 N3 / N4）：包里的定位点偏移（相对训练域重心）换算成参考图坐标进草稿的原点：点 (0,0) 相对重心的偏移 = −重心，由它反推重心（同候选的 originOffset，不另写一套重心算法）
    const double dOffRow = content.mapParams.value(QStringLiteral("originRow")).toDouble();   // 20261111 ZJH 行偏移
    const double dOffCol = content.mapParams.value(QStringLiteral("originCol")).toDouble();   // 20261111 ZJH 列偏移
    bool bOriginFromBundle = false;   // 20261111 ZJH 定位点由包里的偏移换算进了草稿的原点
    if ((dOffRow != 0.0 || dOffCol != 0.0) && keys.bOrigin && !content.roiModel.isEmpty()) {   // 20261111 ZJH 偏移不为 0 才算设过原点
        double dZeroRow = 0.0, dZeroCol = 0.0;   // 20261111 ZJH 点 (0,0) 相对重心的偏移（= 负的重心）
        if (originOffset(content.roiModel, content.bHasMask ? &content.hoMask : nullptr, 0.0, 0.0, &dZeroRow, &dZeroCol)) {   // 20261111 ZJH 反推重心成功才能换算
            draftNew.bOrigin = true;   // 20261111 ZJH 草稿里设了原点
            draftNew.dOriginRow = dOffRow - dZeroRow;   // 20261111 ZJH 行：偏移 + 重心 = 图像坐标
            draftNew.dOriginCol = dOffCol - dZeroCol;   // 20261111 ZJH 列：同上
            bOriginFromBundle = true;   // 20261111 ZJH 记下：原点由包换算而来（建模键里的偏移不再重复收）
        } else if (plstNotApplied) {
            *plstNotApplied << QStringLiteral("originRow") << QStringLiteral("originCol");   // 20261111 ZJH 换算不出（框减掩模什么都不剩）：如实说没装进来
        }
    }
    if (bMulti) {   // 20261111 ZJH 多模板的一份：节点级建模参数不动
        // 20261111 ZJH S3c（评审 N3）：包里没设原点（偏移为 0）或换算不出：显式撤掉这一份原有的原点（不沿用旧参考图坐标上的旧原点）
        if (!bOriginFromBundle) draftNew.bOriginCleared = true;   // 20261111 ZJH 包里没设原点：撤掉这一份原有的原点
        // 20261111 ZJH S3c（评审建议 3）：包里的节点级建模参数这一份用不上——与节点现值不同的如实说（相同的不提，免得每次都一长串）
        const vision::StationDef* pStM = m_solution.station(e.strStation);   // 20261111 ZJH 工位
        const vision::FlowNode* pNodeM = pStM ? pStM->flow.node(e.strNode) : nullptr;   // 20261111 ZJH 节点（取节点级参数现值）
        for (auto it = content.mapParams.constBegin(); it != content.mapParams.constEnd(); ++it) {   // 20261111 ZJH 逐个包里的参数
            if (it.key() == QLatin1String("originRow") || it.key() == QLatin1String("originCol")) continue;   // 20261111 ZJH 原点另算
            const QVariant varNode = (pNodeM && pNodeM->params.contains(it.key())) ? pNodeM->params.value(it.key()) : specOf(it.key()).varDefault;   // 20261111 ZJH 节点现值（没设取规格缺省）
            if (!vision::sameModelParams(QVariantMap{{it.key(), varNode}}, QVariantMap{{it.key(), it.value()}}) && plstNotApplied) *plstNotApplied << it.key();   // 20261111 ZJH 与节点现值不同：这一份用不上，如实说
        }
    } else {   // 20261111 ZJH 单份：其余建模参数进草稿的建模键（这个工具建模键里有的才收）
        for (auto it = content.mapParams.constBegin(); it != content.mapParams.constEnd(); ++it) {   // 20261111 ZJH 逐个包里的参数
            if (bOriginFromBundle && (it.key() == QLatin1String("originRow") || it.key() == QLatin1String("originCol"))) continue;   // 20261111 ZJH 已作为草稿的原点收下
            if (keys.lstModel.contains(it.key())) draftNew.modelParams.insert(it.key(), it.value());   // 20261111 ZJH 工具认的建模键：进草稿
            else if (plstNotApplied) *plstNotApplied << it.key();
        }
    }
    // 20261111 ZJH 草稿换成包的内容，记一步可撤销的草稿步（撤销换回装入前的草稿）
    const QString strKey = e.key();   // 20261111 ZJH 条目键
    const bool bHad = m_mapDraft.contains(strKey);   // 20261111 ZJH 装入前有没有草稿
    const TemplateDraft before = m_mapDraft.value(strKey);   // 20261111 ZJH 装入前那份草稿
    draftNew.nGenSerial = ++m_nGenSerial;   // 20261112 ZJH P1b：这是新放上的一张装入图，草稿记下按哪一张做的
    // 20261112 ZJH P1b 现象 B：延迟登记——装入这一步不单独压，训练生效只压训练那一步，没生效补压一条（撤销换回装入前的草稿）
    beginGenDefer(strKey, bHad, before, QCoreApplication::translate("quartz::ui::TemplatePageController", "装入模板包到「%1」").arg(entryTitle(e)));
    m_mapDraft[strKey] = draftNew;   // 20261111 ZJH 草稿整个换成包的内容
    // 20261111 ZJH 包里的参考图成为眼前的图（同标准形状图：只在内存里，训练时才连同候选一起落盘）
    m_hoGenerated = content.hoRef;   // 20261111 ZJH 包里的参考图成为眼前的图
    m_strGeneratedLabel = strLabel;   // 20261111 ZJH 图的来历（界面那份）
    m_strGeneratedNote = strNote;   // 20261111 ZJH 版本说明里的中文说法
    m_eSource = TplImageSource::Generated;   // 20261111 ZJH 来源：合成 / 装入的图
    loadImage();   // 20261111 ZJH 取图（就是它）并按线上那份评估
    emit changed();   // 20261111 ZJH 通知页面刷新
    return true;   // 20261111 ZJH 装进来了（不起训练，调用方接着训）
}

// 20261111 ZJH S3 修（评审 I6）：一条的键换了，各处按键记的状态跟着迁
void TemplatePageController::migrateEntryKey(const QString& strFrom, const QString& strTo) {
    if (strFrom == strTo) return;   // 20261111 ZJH 没变
    if (m_mapDraft.contains(strFrom)) m_mapDraft.insert(strTo, m_mapDraft.take(strFrom));   // 20261111 ZJH 草稿（不丢未训练的改动）
    if (m_gen.bValid && m_gen.strKey == strFrom) m_gen.strKey = strTo;   // 20261112 ZJH P1b：延迟登记的草稿步跟着改名走
    if (m_setBacktestFailed.remove(strFrom)) m_setBacktestFailed.insert(strTo);              // 20261111 ZJH 「回测未过」标记
    if (m_mapOnline.contains(strFrom)) m_mapOnline.insert(strTo, m_mapOnline.take(strFrom));   // 20261111 ZJH 清单状态字用的线上版本号
    if (m_strRetrainKey == strFrom) m_strRetrainKey = strTo;     // 20261111 ZJH 防抖重训的目标条目
    if (m_strSessionKey == strFrom) m_strSessionKey = strTo;     // 20261111 ZJH 涂抹段所在条目
    if (m_strTestKey == strFrom) m_strTestKey = strTo;           // 20261111 ZJH 「测试」对着的条目
    if (m_strSelected == strFrom) m_strSelected = strTo;         // 20261111 ZJH 选中
}

// 20261111 ZJH S3 修（评审 I7）：改名对应的版本库迁移
bool TemplatePageController::migrateVersions(const TemplateEntry& eFrom, const TemplateEntry& eTo, QString* pErr) {
    // 20261111 ZJH 两个条目在同一个节点上、版本库同一个前缀：用 eFrom 的库（方案级与否只看工位）
    return store(eFrom).renameEntry(eFrom.strStation, eFrom.fileKey(), eTo.fileKey(), eTo.key(), pErr);
}

// 20261111 ZJH S3：把合成的标准形状图换成眼前的图（见头文件）
bool TemplatePageController::useGeneratedImage(const HalconCpp::HImage& hoImage, const QString& strLabel) {
    const TemplateEntry* pE = current();   // 20261111 ZJH 选中的条目
    if (!pE || pE->eKind != TrainKind::Template) {   // 20261111 ZJH 只有模板类有训练图
        emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "这一条不是模板类，不能放标准形状图"), 2);
        return false;
    }
    if (m_bCurrentFrameOnly) {   // 20261111 ZJH 现场改模板：图固定当前帧
        emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "现场改模板只用当前帧，不放标准形状图"), 2);
        return false;
    }
    if (!hoImage.IsInitialized()) return false;   // 20261111 ZJH 没有图
    ++m_nGenSerial;                               // 20261112 ZJH P1b：换了一张新的合成图（旧的合成图草稿从此对不上）
    m_hoGenerated = hoImage;                      // 20261111 ZJH 记下合成图
    m_strGeneratedLabel = strLabel;               // 20261111 ZJH 记下说法
    m_strGeneratedNote = QStringLiteral("标准形状图");   // 20261111 ZJH S3 修：版本说明里的中文说法（数据照旧中文）  // i18n: skip
    m_eSource = TplImageSource::Generated;        // 20261111 ZJH 来源换成标准形状图
    loadImage();                                  // 20261111 ZJH 取图（就是它）并评估
    emit changed();                               // 20261111 ZJH 通知页面刷新（来源下拉、图的来历）
    return true;
}

// 20261111 ZJH S3c（评审 N1 / N2）：这个条目键是不是清单里现在的某个活条目
// 20261112 ZJH S3d（评审建议 4）：比较口径同清单文件名（vision::sameEntryKey：Windows 不分大小写）
bool TemplatePageController::isLiveEntryKey(const QString& strKey) const {
    for (const TemplateEntry& x : m_list.vecEntries) {   // 20261111 ZJH 逐个活条目比键
        if (vision::sameEntryKey(x.key(), strKey)) return true;   // 20261112 ZJH 同一个键（大小写口径同文件名）
    }
    return false;   // 20261111 ZJH 没有哪个活条目用这个键
}

// 20261111 ZJH S3c（评审 N1 / N2）：把 eAt 版本清单位置腾空（见头文件）
// 20261112 ZJH S3d：属主不明（老格式清单没记条目键）也拒绝、不收走。关于「活条目」这道检查：节点名只拦空名 / 重名 / 与群组撞名（FlowCanvasModel::renameNode），
// 不拦「#」，所以单份节点「N#A_B」与节点 N 里的模板「A B」会落在同一个版本文件上——同一节点内的界面流程里碰不到，跨节点的撤销改名能走到这里，只靠这道检查拦住
bool TemplatePageController::clearManifestSlot(const TemplateEntry& eAt, QString* pArchivedTo, QString* pWhy) {
    if (pArchivedTo) pArchivedTo->clear();   // 20261111 ZJH 先当没收
    vision::TemplateVersionStore st = store(eAt);   // 20261111 ZJH 这个条目的版本库
    if (!QFile::exists(st.manifestPath(eAt.strStation, eAt.fileKey()))) return true;   // 20261111 ZJH 那里本来就没有清单：不用腾
    QString strOwner;   // 20261111 ZJH 清单里记的条目键
    if (!st.entryKeyOf(eAt.strStation, eAt.fileKey(), &strOwner)) {   // 20261112 ZJH S3d：清单没记条目键（老格式 / 手写）：属主不明，不能确认它不是活条目的——不动
        if (pWhy) *pWhy = QCoreApplication::translate("quartz::ui::TemplatePageController", "这个名字的版本清单没有记属主（老格式），不能确认它不是别的模板的，不动它");
        return false;
    }
    if (isLiveEntryKey(strOwner)) {   // 20261111 ZJH 属于某个活条目：不许动它的历史
        if (pWhy) *pWhy = QCoreApplication::translate("quartz::ui::TemplatePageController", "这个名字的版本清单属于现有的模板「%1」，不能动它的版本历史").arg(strOwner);
        return false;
    }
    QString strErr;   // 20261111 ZJH 收不走的原因
    if (!st.archiveEntry(eAt.strStation, eAt.fileKey(), &strErr, pArchivedTo)) {   // 20261111 ZJH 非活条目遗留的：收成 .orphan（不删：用户数据）
        if (pWhy) *pWhy = strErr;   // 20261111 ZJH 说收不走的原因
        return false;
    }
    return true;   // 20261111 ZJH 腾空了（收走的路径在 *pArchivedTo）
}

// 20261111 ZJH S3c（评审 N2）：版本清单从 eFrom 搬到 eTo（见头文件）
bool TemplatePageController::swapManifest(const TemplateEntry& eFrom, const TemplateEntry& eTo, QString* pArchivedAtTo, QString* pRestoreAtFrom, QString* pWhy) {
    vision::TemplateVersionStore st = store(eFrom);   // 20261111 ZJH 版本库
    const bool bSameFile = st.sameManifest(eFrom.strStation, eFrom.fileKey(), eTo.fileKey());   // 20261111 ZJH 只差大小写：同一个文件，原地改条目键
    QString strArchived;   // 20261111 ZJH 本次在目标位置挤走的清单
    if (!bSameFile && !clearManifestSlot(eTo, &strArchived, pWhy)) return false;   // 20261111 ZJH 目标被活条目占着 / 属主不明：这一步做不了
    QString strErr;   // 20261111 ZJH 搬不动的原因
    if (!migrateVersions(eFrom, eTo, &strErr)) {   // 20261111 ZJH 搬
        if (!strArchived.isEmpty()) st.restoreArchived(strArchived, eTo.strStation, eTo.fileKey(), &strErr);   // 20261111 ZJH 搬不动：挤走的放回原位
        if (pWhy) *pWhy = strErr;   // 20261111 ZJH 说搬不动的原因
        return false;               // 20261111 ZJH 失败
    }
    if (pArchivedAtTo) *pArchivedAtTo = strArchived;   // 20261111 ZJH 记下挤走的（对头那一步放回它）
    if (!bSameFile && pRestoreAtFrom && !pRestoreAtFrom->isEmpty()) {   // 20261111 ZJH 对头那一步在这里挤走过的清单：放回 eFrom 的位置（搬走之后那里空了）
        if (st.restoreArchived(*pRestoreAtFrom, eFrom.strStation, eFrom.fileKey(), &strErr)) pRestoreAtFrom->clear();   // 20261111 ZJH 放回了：记录清掉
        else if (pWhy) *pWhy = strErr;   // 20261111 ZJH 放不回：版本照搬了，只是那份遗留清单留在 .orphan 里
    }
    return true;   // 20261111 ZJH 搬好了
}

// 20261111 ZJH S3：多模板里选中的这一份改名（见头文件）
// 20261111 ZJH S3c（评审 N1 / N2）：只差大小写的改名原地改清单键（不收走自己）；目标清单属于别的活条目拒绝；非活条目遗留的先收成 .orphan，撤销 / 重做把版本清单两头对调回去
// 20261112 ZJH S3d（评审 R2）：版本清单迁不动（原清单坏了 / 目标写不进）就把方案改名回滚、交回假、不登记撤销，失败原因是最后一条提示
bool TemplatePageController::renameTemplate(const QString& strNewName, QString* pErr) {
    return renameTemplateOf(m_strSelected, strNewName, pErr);   // 20261112 ZJH S3e：改选中的那一份
}

// 20261112 ZJH S3e：按条目键改名（见头文件）；规则与撤销语义同 renameTemplate
bool TemplatePageController::renameTemplateOf(const QString& strKey, const QString& strNewName, QString* pErr) {
    // 20261111 ZJH 统一的失败出口：写原因、发提示、交回假
    const auto fail = [this, pErr](const QString& strWhy, int nLevel) {
        if (pErr) *pErr = strWhy;
        emit message(strWhy, nLevel);
        return false;
    };
    const TemplateEntry* pE = nullptr;   // 20261112 ZJH S3e：要改名的条目（按键找，不看此刻选中的是谁）
    for (const TemplateEntry& x : m_list.vecEntries) {   // 20261112 ZJH 逐个条目比键
        if (x.key() == strKey) pE = &x;
    }
    if (!pE || pE->nTemplate < 0) return fail(QCoreApplication::translate("quartz::ui::TemplatePageController", "选中的不是多模板里的一份"), 2);
    if (busy()) return fail(QCoreApplication::translate("quartz::ui::TemplatePageController", "正在回测 / 撤回，等它跑完"), 2);
    const TemplateEntry e = *pE;   // 20261111 ZJH 拷一份（权限框开着时清单可能重列，指针会悬空）
    const QString strName = strNewName.trimmed();   // 20261111 ZJH 新名字（去首尾空白）
    if (strName == e.strTemplate) return true;      // 20261111 ZJH 没改：什么都不做
    if (!permitFor(e)) return false;                // 20261111 ZJH 没权限 / 这一条没了：已说原因
    TemplateEntry eNew = e;   // 20261111 ZJH 改名后的条目（键与文件键里带名字）
    eNew.strTemplate = strName;
    const bool bSameFile = store(e).sameManifest(e.strStation, e.fileKey(), eNew.fileKey());   // 20261111 ZJH 新旧文件键是同一个清单文件（只差大小写）
    if (!bSameFile && QFile::exists(store(eNew).manifestPath(eNew.strStation, eNew.fileKey()))) {   // 20261111 ZJH 目标位置上有清单：动方案之前先判它是谁的（免得回滚）
        QString strOwner;   // 20261111 ZJH 目标清单里记的条目键
        if (!store(eNew).entryKeyOf(eNew.strStation, eNew.fileKey(), &strOwner)) {   // 20261112 ZJH S3d：没记条目键（老格式）：属主不明，不收走、拒绝
            return fail(QCoreApplication::translate("quartz::ui::TemplatePageController", "这个名字的版本清单没有记属主（老格式），不能确认它不是别的模板的，换一个名字"), 3);
        }
        if (isLiveEntryKey(strOwner)) {   // 20261111 ZJH 属于某个活条目：拒绝
            QString strOwnerName = strOwner;   // 20261111 ZJH 说撞的是哪个模板（有名字说名字）
            for (const TemplateEntry& x : m_list.vecEntries) {   // 20261111 ZJH 找那个活条目
                if (vision::sameEntryKey(x.key(), strOwner)) strOwnerName = x.nTemplate >= 0 ? x.strTemplate : x.strNode;
            }
            return fail(QCoreApplication::translate("quartz::ui::TemplatePageController", "名字与「%1」落在同一个版本文件（版本清单属于它），换一个名字").arg(strOwnerName), 3);
        }
    }
    const QByteArray baBefore = undoBegin();   // 20261111 ZJH 改前快照（不登记时为空）
    QString strErr;                            // 20261111 ZJH 不合规的原因（重名 / 空名 / 保留词 / 文件键碰撞）
    if (!renameTemplateItem(&m_solution, m_registry, e, strName, &strErr)) return fail(strErr, 3);   // 20261111 ZJH 查重等规则在纯逻辑层（同 validateList）
    const QByteArray baAfter = m_pUndoSession ? m_pUndoSession->stepSnapshot() : QByteArray();   // 20261111 ZJH 改后快照
    const auto pTrace = std::make_shared<ManifestTrace>();   // 20261111 ZJH 被挤走的清单（撤销 / 重做对调时用）
    QString strMigErr;   // 20261111 ZJH 版本库迁移失败的原因
    if (!swapManifest(e, eNew, &pTrace->strArchivedNew, nullptr, &strMigErr)) {   // 20261111 ZJH 版本库迁到新名字下（目标上非活条目的遗留先收成 .orphan）
        // 20261112 ZJH S3d（评审 R2）：迁不动：把方案里的改名改回去（swapManifest 已把自己挤走的放回），不登记撤销、不说「已重命名」。
        // 原来这里只发提示、照样落方案登记撤销——之后撤销改名时 P(原名) 被当成遗留收走，历史反而去了 .orphan
        QString strBackErr;   // 20261112 ZJH 改回去失败的原因（几乎不会：旧名字是刚离开的）
        if (!renameTemplateItem(&m_solution, m_registry, eNew, e.strTemplate, &strBackErr)) strMigErr += QStringLiteral(" / ") + strBackErr;
        return fail(QCoreApplication::translate("quartz::ui::TemplatePageController", "改名没成：版本清单迁不过去（%1）").arg(strMigErr), 3);
    }
    migrateEntryKey(e.key(), eNew.key());   // 20261111 ZJH 草稿等按键记的状态跟着迁
    // 20261111 ZJH 一步撤销：方案的改名 + 版本库迁移 + 各处状态迁移一起撤 / 重做。顺序：版本库与键状态**先**迁、方案后换——applyStep 换完方案就通知页面重列重读版本，
    // 那时版本清单必须已在目标名字下；迁不动（目标被活条目占着）这一步就失败、不换方案
    if (m_pUndoSession && !baBefore.isEmpty() && baAfter != baBefore) {
        UndoSession* pSession = m_pUndoSession;   // 20261111 ZJH 撤销栈
        const QPointer<TemplatePageController> pSelf(this);   // 20261111 ZJH 控制器先没了：回调里什么都不做
        pSession->recordAction(QCoreApplication::translate("quartz::ui::TemplatePageController", "给模板「%1」改名为「%2」").arg(entryTitle(e), strName),
                               [pSelf, pSession, baBefore, baAfter, e, eNew, pTrace](QString* pWhy) {   // 20261111 ZJH 撤销（新名 → 旧名）
                                   if (pSelf) {
                                       if (!pSelf->swapManifest(eNew, e, &pTrace->strArchivedOld, &pTrace->strArchivedNew, pWhy)) return false;   // 20261111 ZJH 迁不动：不换方案
                                       pSelf->migrateEntryKey(eNew.key(), e.key());   // 20261111 ZJH 按键记的状态迁回旧键
                                   }
                                   pSession->applyStep(baAfter, baBefore);   // 20261111 ZJH 方案换回改名之前
                                   if (pSession->stepFailedSoFar()) {   // 20261111 ZJH 方案没换成：迁回去
                                       if (pSelf) {
                                           QString strBack;   // 20261111 ZJH 迁回去的原因（只在失败路径，不再往外说）
                                           pSelf->swapManifest(e, eNew, nullptr, nullptr, &strBack);
                                           pSelf->migrateEntryKey(e.key(), eNew.key());
                                       }
                                       return false;   // 20261111 ZJH 这一步失败
                                   }
                                   return true;   // 20261111 ZJH 撤销成了
                               },
                               [pSelf, pSession, baBefore, baAfter, e, eNew, pTrace](QString* pWhy) {   // 20261111 ZJH 重做（旧名 → 新名）
                                   if (pSelf) {
                                       if (!pSelf->swapManifest(e, eNew, &pTrace->strArchivedNew, &pTrace->strArchivedOld, pWhy)) return false;   // 20261111 ZJH 迁不动：不换方案
                                       pSelf->migrateEntryKey(e.key(), eNew.key());   // 20261111 ZJH 按键记的状态迁到新键
                                   }
                                   pSession->applyStep(baBefore, baAfter);   // 20261111 ZJH 方案再换成改名之后
                                   if (pSession->stepFailedSoFar()) {   // 20261111 ZJH 方案没换成：迁回去
                                       if (pSelf) {
                                           QString strBack;   // 20261111 ZJH 迁回去的原因（只在失败路径，不再往外说）
                                           pSelf->swapManifest(eNew, e, nullptr, nullptr, &strBack);
                                           pSelf->migrateEntryKey(eNew.key(), e.key());
                                       }
                                       return false;   // 20261111 ZJH 这一步失败
                                   }
                                   return true;   // 20261111 ZJH 重做成了
                               });
    }
    emit paramsWritten(e.strStation, e.strNode);    // 20261111 ZJH 别的参数视图跟上
    refresh();                                      // 20261111 ZJH 重列清单（版本按新名字读：迁过来的各版仍在，状态字仍是 vN）
    emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "已重命名为「%1」").arg(strName), 1);   // 20261111 ZJH 说一句
    return true;
}

// 20261111 ZJH S3：多模板里选中的这一份启用 / 停用（见头文件）
bool TemplatePageController::setTemplateOn(bool bOn, QString* pErr) {
    const auto fail = [this, pErr](const QString& strWhy, int nLevel) {   // 20261111 ZJH 统一的失败出口
        if (pErr) *pErr = strWhy;
        emit message(strWhy, nLevel);
        return false;
    };
    const TemplateEntry* pE = current();   // 20261111 ZJH 选中的条目
    if (!pE || pE->nTemplate < 0) return fail(QCoreApplication::translate("quartz::ui::TemplatePageController", "选中的不是多模板里的一份"), 2);
    if (busy()) return fail(QCoreApplication::translate("quartz::ui::TemplatePageController", "正在回测 / 撤回，等它跑完"), 2);
    const TemplateEntry e = *pE;   // 20261111 ZJH 拷一份
    if (e.bTemplateOn == bOn) return true;   // 20261111 ZJH 已经是这个状态：什么都不做
    if (!permitFor(e)) return false;         // 20261111 ZJH 没权限 / 这一条没了
    const QByteArray baUndo = undoBegin();   // 20261111 ZJH 改前快照
    QString strErr;                          // 20261111 ZJH 写不进的原因
    // 20261112 ZJH P1b：没训练过的份不能启用是预期内的拒绝（警示级 2，不是出错的红色 3）；其余失败照旧 3 级
    if (!setTemplateEnabled(&m_solution, m_registry, e, bOn, &strErr)) return fail(strErr, strErr == untrainedEnableWhy() ? 2 : 3);   // 20261111 ZJH 只改这一份的开关
    undoCommit(bOn ? QCoreApplication::translate("quartz::ui::TemplatePageController", "启用模板「%1」").arg(entryTitle(e))
                   : QCoreApplication::translate("quartz::ui::TemplatePageController", "停用模板「%1」").arg(entryTitle(e)), baUndo);   // 20261111 ZJH 一步撤销
    emit paramsWritten(e.strStation, e.strNode);   // 20261111 ZJH 别的参数视图跟上
    refresh();                                     // 20261111 ZJH 重列：清单里标「停用」、右栏的启用勾跟上
    int nOn = 0;   // 20261111 ZJH 这个节点还有几份启用着
    for (const TemplateEntry& x : m_list.vecEntries) {
        if (x.strStation == e.strStation && x.strNode == e.strNode && x.nTemplate >= 0 && x.bTemplateOn) ++nOn;
    }
    if (nOn == 0) {   // 20261111 ZJH 一份启用的都不剩：产线上这个节点没有模板可用（同窗口只管写，这里多说一句免得人以为没事）
        emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "模板「%1」已停用——这个节点现在一份启用的模板都没有，产线上它会报没有可用的模板").arg(e.strTemplate), 2);
    } else {
        emit message(bOn ? QCoreApplication::translate("quartz::ui::TemplatePageController", "模板「%1」已启用").arg(e.strTemplate)
                         : QCoreApplication::translate("quartz::ui::TemplatePageController", "模板「%1」已停用").arg(e.strTemplate), 1);
    }
    return true;
}

// 20261031 ZJH 训练集类的计数器加一，插件看到计数变了就做对应的动作
bool TemplatePageController::counterAction(const QString& strCounterKey) {
    const TemplateEntry* pE = current();  // 20261031 ZJH 选中的条目
    if (!pE || pE->eKind != TrainKind::Counter) return false;  // 20261031 ZJH 不是训练集类：不做
    if (m_nSaving > 0) {   // 20261015 ZJH Q12c 评审 A-I1：存图还没落盘——「文件夹训练」要看得到刚存的那张，先别动计数器
        // 20261031 ZJH 警示级提示：存完再点
        emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "正在存图，存完再点"), 2);
        return false;      // 20261031 ZJH 不做
    }
    // 20261031 ZJH 这类节点的键集
    const TrainKeys keys = trainKeysOf(pE->strToolType, m_registry.paramSpecs(pE->strToolType));
    if (!keys.lstCounters.contains(strCounterKey)) return false;  // 20261031 ZJH 不是这个节点的计数器：不做
    const TemplateEntry e = *pE;   // 20261011 ZJH Q2c 评审 F11：框前拷一份
    if (!permitFor(e)) return false;  // 20261031 ZJH 没权限或框关了这条已不在：不做
    const vision::StationDef* pSt = m_solution.station(e.strStation);  // 20261031 ZJH 条目所在工位
    const vision::FlowNode* pNode = pSt ? pSt->flow.node(e.strNode) : nullptr;  // 20261031 ZJH 条目对应的节点
    if (!pNode) return false;                // 20261031 ZJH 节点没了：不做
    QString strErr;  // 20261031 ZJH 写不进时的原因
    const QByteArray baUndo = undoBegin();   // 20261025 ZJH P2-b4b
    // 20261031 ZJH 计数器在当前值上加一，经方案写入
    if (!m_solution.setParam(e.strStation, e.strNode, strCounterKey, pNode->params.value(strCounterKey).toInt() + 1, m_registry, &strErr)) {
        emit message(strErr, 3);             // 20261031 ZJH 错误级提示原因
        return false;                        // 20261031 ZJH 没写成
    }
    // 20261031 ZJH 登记一步撤销，说法里带条目名与计数器名
    undoCommit(QCoreApplication::translate("quartz::ui::TemplatePageController", "「%1」的%2 +1").arg(entryTitle(e), specLabel(strCounterKey)), baUndo);
    emit paramsWritten(e.strStation, e.strNode);   // 20261011 ZJH Q2c 评审 F17
    emit changed();  // 20261031 ZJH 通知页面刷新
    return true;     // 20261031 ZJH 写成了
}

// 20261031 ZJH 训练集类：把当前图存进训练文件夹，写盘在 IO 线程上做
bool TemplatePageController::saveImageToTrainFolder() {
    const TemplateEntry* pE = current();  // 20261031 ZJH 选中的条目
    if (!pE || pE->eKind != TrainKind::Counter) return false;  // 20261031 ZJH 不是训练集类：不存
    if (!m_hoImage.IsInitialized()) {     // 20261031 ZJH 没有图
        // 20261031 ZJH 警示级提示：没有图可存
        emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "没有图可存"), 2);
        return false;              // 20261031 ZJH 不存
    }
    const TemplateEntry e = *pE;   // 20261011 ZJH Q2c 评审 F11：框前拷一份
    if (!permitFor(e)) return false;               // 20261031 ZJH 没权限或框关了这条已不在：不存
    const HalconCpp::HImage hoImage = m_hoImage;   // 20261011 ZJH 框开着时图可能换了：存的是点按钮时那张
    const vision::StationDef* pSt = m_solution.station(e.strStation);  // 20261031 ZJH 条目所在工位
    const vision::FlowNode* pNode = pSt ? pSt->flow.node(e.strNode) : nullptr;  // 20261031 ZJH 条目对应的节点
    // 20261031 ZJH 节点上设的训练文件夹，节点没了为空
    const QString strFolder = pNode ? pNode->params.value(QStringLiteral("trainFolder")).toString() : QString();
    if (strFolder.trimmed().isEmpty()) {  // 20261031 ZJH 没设训练文件夹
        // 20261031 ZJH 警示级提示：先去属性里设训练文件夹
        emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "先在属性里设「训练文件夹」"), 2);
        return false;                     // 20261031 ZJH 不存
    }
    const QString strDir = absUnder(m_hooks.strRecipesDir, strFolder);   // 20261015 ZJH 训练文件夹（绝对路径）
    const QString strName = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss_zzz")) + QStringLiteral(".png");   // 20261015 ZJH 文件名（到毫秒）
    const QString strFile = QDir(strDir).filePath(strName);   // 20261015 ZJH 最终路径
    // 20261015 ZJH Q12c 评审 A-I1：先写进训练文件夹下的 .saving 子目录、写完再改名进训练文件夹——差分比对的「文件夹训练」只列训练文件夹本层的
    // *.png（不进子目录），写了一半的图不会被它读到；同卷改名是原子的。进程退出时被强杀，留下的半截图也在子目录里
    const QString strTmpDir = QDir(strDir).filePath(QStringLiteral(".saving"));   // 20261015 ZJH 子目录
    const QString strTmp = QDir(strTmpDir).filePath(strName);                      // 20261015 ZJH 先写到这里
    // 20261015 ZJH Q12c-T5：建目录、编 PNG（20 MP 约 0.4–0.6 s）、改名、记审计都在 IO 线程上做（审计记在点按钮的人头上；宿主先没了也照记），提示回界面线程
    const QString strWhat = QStringLiteral("训练集 %1").arg(entryTitle(e));   // 20261011 ZJH Q2c 评审 F15：审计照旧中文（i18n: skip）
    const QString strUser = m_hooks.fnUser ? m_hooks.fnUser() : QString();   // 20261015 ZJH 点按钮的人
    const QString strAuditUser = strUser.isEmpty() ? foundation::Audit::user() : strUser;   // 20261015 ZJH 审计记在谁头上（此刻取，写的期间可能换人）
    const int nDelayMs = m_nTestWriteDelayMs;   // 20261015 ZJH 用例：写的那一段多睡（造慢存图）
    ++m_nSaving;   // 20261015 ZJH 在写
    TemplatePageController* const pSelf = this;   // 20261015 ZJH 只抄进收尾（同 train）
    // 20261031 ZJH 投到 IO 线程：第一个函数在后台写图，交回的收尾在界面线程跑，第二个处理异常
    m_io.post(
        [hoImage, strTmpDir, strTmp, strFile, strWhat, strAuditUser, nDelayMs, pSelf](const std::atomic_bool& bCancel) -> BackgroundIo::Done {
            if (bCancel.load()) return BackgroundIo::Done();   // 20261015 ZJH Q12c 评审 B-M8：宿主在停——不写（没写就不记审计，也不留图）
            bool bOk = true;   // 20261015 ZJH 写成没有
            QString strErr;    // 20261015 ZJH 没写成的原因
            QDir().mkpath(strTmpDir);   // 20261015 ZJH 建子目录（连训练文件夹一起）
            try {                       // 20261031 ZJH 写 PNG 可能抛 HALCON 异常
                hoImage.WriteImage("png", 0, strTmp.toStdString().c_str());   // 20261015 ZJH 先写到子目录
            } catch (HalconCpp::HException& ex) {  // 20261031 ZJH 写失败
                bOk = false;            // 20261031 ZJH 记下没写成
                strErr = QString::fromUtf8(ex.ErrorMessage().Text());         // 20261031 ZJH 记下 HALCON 的原因
            }
            for (int nSlept = 0; nSlept < nDelayMs; nSlept += 10) {   // 20261015 ZJH 用例：存图慢——睡在写完、改名之前（这期间训练文件夹里看不到它）
                std::this_thread::sleep_for(std::chrono::milliseconds(10));   // 20261031 ZJH 每次睡 10 毫秒
            }
            if (bOk && !QFile::rename(strTmp, strFile)) {   // 20261015 ZJH 写完改名进训练文件夹（目标已在 = 同一毫秒点了两次：报错）
                bOk = false;                   // 20261031 ZJH 改名失败：记下没写成
                // 20261031 ZJH 原因：存好的图放不进训练文件夹
                strErr = QCoreApplication::translate("quartz::ui::TemplatePageController", "存好的图放不进训练文件夹：%1").arg(strFile);
            }
            if (!bOk) QFile::remove(strTmp);   // 20261015 ZJH 没成：子目录里的半截图删掉
            QDir().rmdir(strTmpDir);           // 20261015 ZJH 子目录空了就删（还有别的在写时删不掉，留着）
            if (bOk) foundation::Audit::recordAs(strAuditUser, strWhat, QString(), strFile);   // 20261015 ZJH 写成就记（在这里记：宿主先没了也不丢）
            // 20261031 ZJH 回界面线程收尾：交回成没成、原因与文件路径
            return [pSelf, bOk, strErr, strFile]() { pSelf->onImageSaved(bOk, strErr, strFile); };
        },
        [this, strFile](const QString& strWhy) { onImageSaved(false, strWhy, strFile); });
    emit changed();  // 20261031 ZJH 通知页面刷新，存图在途时按钮跟着变
    return true;   // 20261015 ZJH 已交给 IO 线程（写成没有由提示说）
}

// 20261031 ZJH 存图回来（界面线程）：计数减一，成没成都说一句
void TemplatePageController::onImageSaved(bool bOk, const QString& strErr, const QString& strFile) {
    if (m_nSaving > 0) --m_nSaving;   // 20261015 ZJH 这一件了结
    if (!bOk) {   // 20261015 ZJH 没写成：如实说（审计没记）
        emit message(strErr, 3);      // 20261031 ZJH 错误级提示原因
        emit changed();               // 20261031 ZJH 通知页面刷新
        return;                       // 20261031 ZJH 不再往下说成功
    }
    // 20261031 ZJH 成功提示：带上文件名
    emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "已存进训练文件夹：%1").arg(QFileInfo(strFile).fileName()), 1);
    emit changed();   // 20261015 ZJH 页面把计数器 / 存图按钮放开
}

// 20261031 ZJH 中栏状态行：按在途作业、条目种类、草稿与线上版本说一句
QString TemplatePageController::statusText() const {
    if (m_pending.bActive) {  // 20261031 ZJH 训练在途
        // 20261031 ZJH 有进度就带上做到第几张，没有就只说训练中
        return m_nProgressTotal > 0
                   ? QCoreApplication::translate("quartz::ui::TemplatePageController", "训练中，训练完自动用最近的生产图回测…… %1 / %2").arg(m_nProgressDone).arg(m_nProgressTotal)
                   : QCoreApplication::translate("quartz::ui::TemplatePageController", "训练中，训练完自动用最近的生产图回测……");
    }
    if (m_revert.bActive) return QCoreApplication::translate("quartz::ui::TemplatePageController", "撤回中……");  // 20261031 ZJH 撤回在途
    const TemplateEntry* pE = current();  // 20261031 ZJH 选中的条目
    if (!pE) return QCoreApplication::translate("quartz::ui::TemplatePageController", "左边选一个模板");             // 20261031 ZJH 没选中：提示去左边选
    // 20261031 ZJH 训练集类的说法
    if (pE->eKind == TrainKind::Counter) return QCoreApplication::translate("quartz::ui::TemplatePageController", "训练集：在下面加图、开始训练、完成训练");
    // 20261031 ZJH 交付包类的说法
    if (pE->eKind == TrainKind::Package) return QCoreApplication::translate("quartz::ui::TemplatePageController", "深度学习交付包：外部训练，在属性里换交付包目录");
    // 20261105 ZJH P6-2 几何定位：不用训练——拖搜索框、改右边参数，改了就生效（找到的画在图上）
    if (pE->eKind == TrainKind::Locator) {
        return locatorRois().size() > 1
                   ? QCoreApplication::translate("quartz::ui::TemplatePageController", "不用训练：在图上拖搜索框（上面切换改哪个框）、改右边参数，改了就生效，找到的画在图上；撤销用 Ctrl+Z")
                   : QCoreApplication::translate("quartz::ui::TemplatePageController", "不用训练：在图上拖搜索框、改右边参数，改了就生效，找到的画在图上；撤销用 Ctrl+Z");
    }
    // 20261031 ZJH 线上那份怎么称呼：有版本号写 vN，训练过没登记，或未训练
    const QString strOnline = m_nOnline > 0 ? QStringLiteral("v%1").arg(m_nOnline) : (isTrained(m_onlineModel) ? QCoreApplication::translate("quartz::ui::TemplatePageController", "未登记的那份") : QCoreApplication::translate("quartz::ui::TemplatePageController", "（未训练）"));
    // 20261011 ZJH Q3-T6：现场改模板（只用当前帧）时按钮叫「用当前帧重训」，状态行跟着说，免得找不到「训练」
    const QString strTrainWord = m_bCurrentFrameOnly ? QCoreApplication::translate("quartz::ui::TemplatePageController", "用当前帧重训")
                                                     : QCoreApplication::translate("quartz::ui::TemplatePageController", "训练");
    // 20261104 ZJH P5-6b 涂抹段里：画的是预览，停手 / 离开掩模工具才正式训、只留一版
    if (m_bMaskSession && m_strSessionKey == m_strSelected && m_bLiveRetrain && m_bSessionUncommitted && draft().dirty()) {   // 20261104 ZJH 评审 3：欠训才这么说
        return QCoreApplication::translate("quartz::ui::TemplatePageController", "涂抹中：每一笔先预览（线上仍用 %1）；停手 %2 秒或离开掩模工具就正式训练，这一段只留一版。")
            .arg(strOnline).arg(m_nCommitIdleMs / 1000);
    }
    if (draft().dirty()) {  // 20261031 ZJH 草稿里有没训练的改动
        // 20261031 ZJH 说改了什么、线上仍用哪版、点哪个按钮生效
        return QCoreApplication::translate("quartz::ui::TemplatePageController", "模型框、掩模、负区域或定位点已改，还没训练；线上仍用 %1。点「%2」后自动回测，通过才生效。")
            .arg(strOnline, strTrainWord);
    }
    if (!isTrained(m_onlineModel)) {  // 20261031 ZJH 线上还没训练
        // 20261031 ZJH 说怎么训练
        return QCoreApplication::translate("quartz::ui::TemplatePageController", "这个模板还没训练：在图上拖出模型框，再点「%1」。").arg(strTrainWord);
    }
    if (!m_lastBacktest.isEmpty() && !m_lastBacktest.value(QStringLiteral("pass")).toBool()) {  // 20261031 ZJH 上次重训没过
        // 20261031 ZJH 说没生效的原因与线上仍用哪版
        return QCoreApplication::translate("quartz::ui::TemplatePageController", "上次重训没有生效：%1。线上仍用 %2。")
            .arg(m_lastBacktest.value(QStringLiteral("reason")).toString(), strOnline);
    }
    // 20261031 ZJH 一切正常：说线上用哪版以及能做什么
    return QCoreApplication::translate("quartz::ui::TemplatePageController", "线上用 %1。在图上拖框改模型区，或换一张图看模板在别的图上框得准不准。").arg(strOnline);
}

// ---------------------------------------------------------------- 内部

void TemplatePageController::setUndoSession(UndoSession* pSession, std::function<bool()> fnRecording) {
    if (pSession != m_pUndoSession) dropGenDefer();   // 20261112 ZJH P1b：换了撤销会话——延迟登记的步属于旧栈，丢弃
    m_pUndoSession = pSession;  // 20261031 ZJH 记下会话
    m_fnUndoRecording = std::move(fnRecording);              // 20261031 ZJH 记下此刻要不要登记的判断
    if (!pSession || m_pHookedSession == pSession) return;   // 20261025 ZJH 闸与还原监听一个会话只挂一次
    m_pHookedSession = pSession;  // 20261031 ZJH 记下挂在了哪个会话上
    const QPointer<TemplatePageController> pSelf(this);      // 20261031 ZJH 弱引用，本控制器先没了闸与监听就什么都不做
    // 20261025 ZJH 评审 7：训练 / 回测 / 撤回在途不让撤（挂在会话上：组合根不用另写、用例测得到）
    pSession->addGuardFn([pSelf, pSession](QString* pWhy) {
        if (!pSelf || pSelf->m_pUndoSession != pSession) return true;  // 20261031 ZJH 本控制器没了或换了会话：不拦
        const QString strWhy = pSelf->undoBlockReason();               // 20261031 ZJH 现问此刻能不能撤
        if (strWhy.isEmpty()) return true;  // 20261031 ZJH 可以：不拦
        if (pWhy) *pWhy = strWhy;           // 20261031 ZJH 交回拦的原因
        return false;   // 20261025 ZJH 拒
    });
    // 20261025 ZJH 评审 1 / 2：快照还原之后页面跟上
    pSession->addRestoreListener([pSelf, pSession] {
        if (pSelf && pSelf->m_pUndoSession == pSession) pSelf->afterUndoRestored();  // 20261031 ZJH 还在且是同一会话就跟上
    });
}

// 20261031 ZJH 此刻不能撤或重做的原因，空表示可以
QString TemplatePageController::undoBlockReason() const {
    // 20261025 ZJH 回来的结果按撤之前的参数算、会落在撤之后的方案上。评审 8：存图不碰方案，不拦
    if (busy()) return QCoreApplication::translate("quartz::ui::TemplatePageController", "模板在训练 / 回测 / 撤回：等它做完再撤销 / 重做");
    // 20261111 ZJH S2：穴位示教 / 补新穴 / 归位在跑——回来的位置按撤之前的参数找的，会写在撤之后的方案上（核对只读，撤销后它的结果按代号作废，不拦）
    if (m_pCavity && m_pCavity->writeJobBusy()) return QCoreApplication::translate("quartz::ui::TemplatePageController", "穴位示教 / 归位在跑：等它做完再撤销 / 重做");
    return QString();   // 20261025 ZJH 可以
}

// 20261031 ZJH 撤或重做把方案换回去之后：作废在途评估、重列、重取图重评，再通知页面
void TemplatePageController::afterUndoRestored() {
    emit undoRestoring();   // 20261112 ZJH 走查修复二项 4c：方案已换回去——页面提示行里「已生效 v3」「模板已启用」这类话不再成立，先清掉（下面重列、重取图时新发的提示照常显示）
    // 20261104 ZJH P5-6b 评审 1：涂抹段里撤 / 重做了方案步（训练、右栏参数……）——在路上的预览按撤之前的方案做的，收掉（下面重取图重评，画线上那份）。
    // 停手计时与欠训标记不动：撤训练步之前排在它后面的笔已先被撤掉（每撤一笔计时就停、标记按草稿重算），撤掉的训练不会被训回来；
    // 撤的是无关的步时段里还欠着的笔照常停手训
    if (m_bMaskSession) {
        discardPreview();
        ++m_nMaskSerial;
        m_bPreviewShown = false;
    }
    ++m_nEvalToken;   // 20261025 ZJH 撤之前开始的评估回来一律丢（那是按撤之前的模型评的）
    // 20261111 ZJH S3：多模板里选中的这一份被撤销改了名（键变了）：重列后按「哪个节点的第几份」找回来，别让选中丢了（右栏变成「左边选一个模板」）
    QString strOldStation, strOldNode;   // 20261111 ZJH 撤之前选中那一份所在的工位 / 节点
    int nOldTemplate = -1;               // 20261111 ZJH 它是第几份（单份 = -1：键不会变，不用找）
    if (const TemplateEntry* pOld = current()) {
        if (pOld->nTemplate >= 0) { strOldStation = pOld->strStation; strOldNode = pOld->strNode; nOldTemplate = pOld->nTemplate; }
    }
    refresh();        // 20261025 ZJH 重列（线上版本按参数比出来；选中的条目没了就清掉）
    if (m_strSelected.isEmpty() && nOldTemplate >= 0) {   // 20261111 ZJH S3：选中被清了：同节点同序号那一份顶上
        for (const TemplateEntry& e : m_list.vecEntries) {
            if (e.strStation == strOldStation && e.strNode == strOldNode && e.nTemplate == nOldTemplate) {
                m_strSelected = e.key();   // 20261111 ZJH S3：选回去
                loadSelection();           // 20261111 ZJH S3：读它的线上状态
                break;
            }
        }
    }
    loadImage();      // 20261025 ZJH 训练图可能换了：重取、按此刻的线上模型重评（没有选中：清图）
    if (m_pCavity) m_pCavity->onUndoRestored();   // 20261111 ZJH S2：穴位按撤 / 重做后的方案重读，旧核对作废、重新核对一遍
    emit restoredByUndo();   // 20261025 ZJH 模板状态重算、页面手柄重挂
    emit changed();          // 20261031 ZJH 通知页面刷新
}

// 20261031 ZJH 撤销登记第一步：取改前快照，不登记时交回空
QByteArray TemplatePageController::undoBegin() {
    if (!m_pUndoSession || (m_fnUndoRecording && !m_fnUndoRecording())) return QByteArray();   // 20261025 ZJH 没接会话 / 生产态：不登记
    m_pUndoSession->checkUntouched();         // 20261025 ZJH 之前的栈外写入：清栈（不吞进这一步）
    return m_pUndoSession->stepSnapshot();    // 20261025 ZJH 改前
}

// 20261031 ZJH 撤销登记第二步：方案确实变了才压一步
void TemplatePageController::undoCommit(const QString& strText, const QByteArray& baBefore) {
    if (baBefore.isEmpty() || !m_pUndoSession) return;   // 20261025 ZJH 不登记
    m_pUndoSession->recordStep(strText, baBefore);        // 20261025 ZJH 方案没变：不压
}

// 20261031 ZJH 训练生效这一步的撤销登记：撤销换回训练前并放回草稿，重做换到训练后并清草稿
void TemplatePageController::undoCommitTrain(const QString& strText, const QByteArray& baBefore, const QString& strKey, const TemplateDraft& draftUsedIn, bool bDraftFromGenerated) {
    if (baBefore.isEmpty() || !m_pUndoSession) {   // 20261025 ZJH 不登记
        flushGenDefer();                           // 20261112 ZJH P1b：不登记训练步的话，延迟的草稿步也照原样处理（recordDraftStep 同条件下不压）
        return;
    }
    UndoSession* pSession = m_pUndoSession;                // 20261031 ZJH 会话指针抄下来给两个回调用
    const QByteArray baAfter = pSession->stepSnapshot();   // 20261025 ZJH 训练之后
    if (baAfter == baBefore) {                              // 20261025 ZJH 方案没变：不压
        // 20261112 ZJH P1c S2：训练「成功」却一个字没改方案（几乎走不到：候选与线上完全相同才会）。这里补压的草稿步记的「之后」是此刻还在的草稿，
        // 而调用方随后会清掉这条草稿（onBacktestFinished 里 m_mapDraft.remove）——之后重做这一步放回的草稿与实际不一致；因几乎走不到、且只多放一份可丢弃的草稿，不另处理
        flushGenDefer();                                    // 20261112 ZJH P1b：训练步没压，延迟的草稿步补压
        return;
    }
    // 20261112 ZJH P1b 现象 B / I3：撤销时要放回的草稿。
    //   · 草稿本身不是「按合成图做的」（手拖框、掩模）：照旧放回训练用掉的那份（不管来源是不是包图——I3）；
    //   · 是「按合成图做的」（标准形状 / 装模板包）：那份的框在合成图坐标系里，放回来训练图上训不了（页面一直写「已改，还没训练」），一律不放回；
    //     放回的是起草稿之前的草稿（延迟登记里记的；没有就删掉），而且起草稿之前那份本身也是合成图草稿（上一次失败留下的）时同样不放回（B2）
    TemplateDraft draftUsed = draftUsedIn;   // 20261112 ZJH 撤销放回的草稿
    bool bUsedHad = true;                    // 20261112 ZJH 撤销时这一条有草稿可放回（假 = 删掉草稿）
    if (bDraftFromGenerated) {   // 20261112 ZJH P1c S5：训练用掉的草稿本身是按合成图做的
        draftUsed = TemplateDraft();   // 20261112 ZJH 缺省：不放回任何草稿（删掉）
        bUsedHad = false;
        if (m_gen.bValid && m_gen.strKey == strKey && m_gen.bHadBefore && !(m_gen.before.bFromGenerated && m_gen.before.dirty())) {
            draftUsed = m_gen.before;   // 20261112 ZJH 起草稿之前那份（用户手拖的框 / 掩模等）：撤销时放回
            bUsedHad = true;
            if (!draftUsed.dirty()) draftUsed.bFromGenerated = false;   // 20261112 ZJH 不脏就不留「按合成图做的」标记（同 recordDraftStep 的 fnPut）
        }
    }
    if (m_gen.bValid && m_gen.strKey == strKey) m_gen = GenDefer();   // 20261112 ZJH P1b：延迟登记被训练这一步消化（起草稿 / 放框没有单独压步，合计只占训练这一步）
    const QPointer<TemplatePageController> pSelf(this);     // 20261031 ZJH 弱引用，控制器先没了也不悬空
    // 20261025 ZJH 撤销：只套这一步的差量（评审 4：不整份对齐——之后认下没登记的写入不被一起撤掉；只差参数热更新，加了键按结构重装），
    // 训练用掉的草稿放回（还能接着改、再训）。草稿先放：套完之后的还原监听重列时状态字就是对的；此刻已经有新草稿就不盖（评审 5）；套不成换回去
    pSession->recordAction(strText,
                           [pSelf, pSession, baBefore, baAfter, strKey, draftUsed, bUsedHad](QString*) {
                               const bool bHad = pSelf && pSelf->m_mapDraft.contains(strKey);  // 20261031 ZJH 撤销前这条有没有草稿
                               const TemplateDraft draftNow = bHad ? pSelf->m_mapDraft.value(strKey) : TemplateDraft();  // 20261031 ZJH 撤销前那份草稿
                               const bool bPut = pSelf && !draftNow.dirty();                   // 20261031 ZJH 此刻没有未训练的改动才放回
                               if (bPut) {                                                      // 20261031 ZJH 先放回训练用掉的草稿
                                   if (bUsedHad) pSelf->m_mapDraft[strKey] = draftUsed;
                                   else pSelf->m_mapDraft.remove(strKey);                      // 20261112 ZJH 现象 B：放回的是「没有草稿」
                               }
                               pSession->applyStep(baAfter, baBefore);  // 20261031 ZJH 只套这一步的差量：从训练后换回训练前
                               if (!pSession->stepFailedSoFar()) return true;                  // 20261031 ZJH 套成了：撤销做成
                               if (bPut) {   // 20261025 ZJH 没做成：草稿换回去
                                   if (bHad) pSelf->m_mapDraft[strKey] = draftNow;             // 20261031 ZJH 原来有草稿：换回原来那份
                                   else pSelf->m_mapDraft.remove(strKey);                      // 20261031 ZJH 原来没有草稿：删掉放回的
                               }
                               return false;  // 20261031 ZJH 撤销没做成
                           },
                           [pSelf, pSession, baBefore, baAfter, strKey](QString*) {
                               const bool bHad = pSelf && pSelf->m_mapDraft.contains(strKey);  // 20261031 ZJH 重做前这条有没有草稿
                               const TemplateDraft draftNow = bHad ? pSelf->m_mapDraft.value(strKey) : TemplateDraft();  // 20261031 ZJH 重做前那份草稿
                               if (pSelf) pSelf->m_mapDraft.remove(strKey);                    // 20261031 ZJH 重做：草稿清掉
                               pSession->applyStep(baBefore, baAfter);           // 20261031 ZJH 套差量：从训练前换到训练后
                               if (!pSession->stepFailedSoFar()) return true;    // 20261031 ZJH 套成了：重做做成
                               if (bHad) pSelf->m_mapDraft[strKey] = draftNow;   // 20261025 ZJH 没做成：草稿换回去
                               return false;  // 20261031 ZJH 重做没做成
                           });
}

// 20261031 ZJH 改参数的权限：没接判断或判断过了就放行，否则提示
bool TemplatePageController::permit() {
    if (!m_hooks.fnPermitEdit || m_hooks.fnPermitEdit()) return true;  // 20261031 ZJH 没接权限判断或有权限：放行
    // 20261031 ZJH 警示级提示：没有改参数的权限
    emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "没有改参数的权限"), 2);
    return false;  // 20261031 ZJH 不放行
}

// 20261031 ZJH 清单里有没有这个节点，按方案现算
bool TemplatePageController::canFocus(const QString& strStation, const QString& strNode) const {
    // 20261011 ZJH Q2c 评审 F21：按方案现算（刚在工作台插的节点也算上），不用页面上次列的那份
    const TemplateEntryList lst = templateEntries(m_solution, m_registry);
    for (const TemplateEntry& e : lst.vecEntries) {  // 20261031 ZJH 逐条找
        if (e.strStation == strStation && e.strNode == strNode) return true;  // 20261031 ZJH 工位与节点都对上
    }
    return false;  // 20261031 ZJH 没有
}

// 20261031 ZJH 现场改模板：清单只列这个工位，空表示全部
void TemplatePageController::setStationFilter(const QString& strStation) {
    if (m_strStationFilter == strStation) return;   // 20261011 ZJH 没变不重列
    m_strStationFilter = strStation;                 // 20261011 ZJH Q3-T6 现场改模板：只列这个工位（空 = 全部）
    refresh();                                       // 20261011 ZJH 重列；选中的被滤掉 → refresh 里清掉
}

// 20261031 ZJH 现场改模板：图像是否只用当前帧
void TemplatePageController::setCurrentFrameOnly(bool bOn) {
    if (m_bCurrentFrameOnly == bOn) return;   // 20261011 ZJH 没变
    m_bCurrentFrameOnly = bOn;                // 20261011 ZJH Q3-T6 现场改模板：图像只用当前帧
    if (bOn && current() && m_eSource != TplImageSource::Current) setImageSource(TplImageSource::Current);   // 20261011 ZJH 选着一条：立刻换成当前帧
}

// 20261102 ZJH 右栏能进草稿的建模键：形状匹配是列出的建模键，灰度匹配是角度窗
QStringList TemplatePageController::draftModelKeys() const {
    // 20261011 ZJH Q2c 评审 F23（规格 §7）：灰度匹配的角度窗是建模输入（NccMatchParams::modelBuildInputsDiffer）——在模板页改进草稿
    const TemplateEntry* pE = current();
    // 20261026 ZJH P2-t1：形状匹配右栏列出的建模键都能改（进草稿、训练生效；D-o「建模期改了进草稿」）
    if (pE && pE->eKind == TrainKind::Template && pE->strToolType == QLatin1String("ShapeMatch")) return modelSummaryKeys();
    // 20261031 ZJH 不是灰度匹配：没有能进草稿的建模键
    if (!pE || pE->eKind != TrainKind::Template || pE->strToolType != QLatin1String("NccMatch")) return QStringList();
    const TrainKeys keys = currentKeys();  // 20261031 ZJH 选中条目的键集
    QStringList lst;                       // 20261031 ZJH 交回的键
    for (const char* sz : {"angleStart", "angleExtent"}) {  // 20261031 ZJH 角度起始与范围两个键
        if (keys.lstModel.contains(QLatin1String(sz))) lst << QLatin1String(sz);  // 20261031 ZJH 规格里真有才列
    }
    return lst;  // 20261031 ZJH 交回灰度匹配的角度窗键
}

// 20261031 ZJH 线上这份模型的资产主干名，没有资产交回空
QString TemplatePageController::currentStem() const {
    // 20261026 ZJH 线上这一份的主干名（多模板时线上建模键就是那一份的参考图 / 模型文件；规则同算子 assetStem）
    const QString strModel = m_onlineModel.value(QStringLiteral("modelFile")).toString();   // 20261026 ZJH 模型文件（相对 recipes）
    const QString strRel = strModel.isEmpty() ? m_onlineModel.value(QStringLiteral("refImage")).toString() : strModel;  // 20261031 ZJH 有模型文件按它，否则按参考图
    return strRel.isEmpty() ? QString() : stripLastExtension(absUnder(m_hooks.strRecipesDir, strRel));   // 20261026 ZJH 没有资产交回空
}

// 20261031 ZJH 线上这份模型的训练摘要，只认形状匹配，按文件戳缓存
QJsonObject TemplatePageController::currentModelJson() const {
    const TemplateEntry* pE = current();  // 20261031 ZJH 选中的条目
    // 20261026 ZJH 评审 M2：只认形状匹配（灰度 / 形变也写 .model.json，是另一种方言，键对不上）
    if (!pE || pE->eKind != TrainKind::Template || pE->strToolType != QLatin1String("ShapeMatch")) return QJsonObject();
    const QString strStem = currentStem();         // 20261031 ZJH 线上这份的资产主干名
    if (strStem.isEmpty()) return QJsonObject();   // 20261026 ZJH 没有资产
    // 20261026 ZJH 评审 M2：按文件戳缓存（一次右栏重建会问好几次；文件没变不重开——算子那边改名替换时句柄开着会失败）
    const QFileInfo fi(strStem + QStringLiteral(".model.json"));
    // 20261031 ZJH 缓存键：主干名、修改时刻、大小
    const QString strKey = strStem + QLatin1Char('|') + QString::number(fi.exists() ? fi.lastModified().toMSecsSinceEpoch() : -1) + QLatin1Char('|')
                           + QString::number(fi.exists() ? fi.size() : -1);
    if (strKey != m_strJsonKey) {  // 20261031 ZJH 主干名或文件戳变了才重读
        m_strJsonKey = strKey;     // 20261031 ZJH 记下新键
        m_jsonCache = fi.exists() ? readModelSummary(strStem) : QJsonObject();  // 20261031 ZJH 文件在才读摘要
    }
    return m_jsonCache;            // 20261031 ZJH 交回缓存的摘要
}

// 20261031 ZJH 效果条：线上版本在这张图上的结果加查找期角度窗与训练摘要
TemplateEffect TemplatePageController::currentEffect() const {
    const TemplateEntry* pE = current();     // 20261031 ZJH 选中的条目
    if (pE && pE->eKind == TrainKind::Locator) {   // 20261105 ZJH P6-2 几何定位：一行结论（找到的位置 / 角度 / 耗时，没找到写原因），不画分数条
        TemplateEffect e;
        const EvalOutcome& o = m_lastEval;
        if (!o.bRan && o.strError.isEmpty()) return e;   // 20261105 ZJH 还没评过：不说
        const QString strMs = QString::number(static_cast<double>(o.nUs) / 1000.0, 'f', 1);   // 20261105 ZJH 耗时（毫秒）
        if (!o.bRan) {
            e.strInfo = QCoreApplication::translate("quartz::ui::TemplatePageController", "没找到：%1").arg(o.strError);
        } else if (o.bFound) {
            e.strInfo = std::isfinite(o.dAngleDeg)
                            ? QCoreApplication::translate("quartz::ui::TemplatePageController", "找到：列 %1、行 %2、角度 %3° · 查找 %4 ms")
                                  .arg(o.dX, 0, 'f', 2).arg(o.dY, 0, 'f', 2).arg(o.dAngleDeg, 0, 'f', 2).arg(strMs)
                            : QCoreApplication::translate("quartz::ui::TemplatePageController", "找到：列 %1、行 %2 · 查找 %3 ms")
                                  .arg(o.dX, 0, 'f', 2).arg(o.dY, 0, 'f', 2).arg(strMs);
        } else {
            e.strInfo = QCoreApplication::translate("quartz::ui::TemplatePageController", "没找到：框里没抓到（调搜索框、阈值 / 边缘方向） · 查找 %1 ms").arg(strMs);
        }
        return e;
    }
    if (!pE || pE->eKind != TrainKind::Template) return TemplateEffect();   // 20261102 ZJH 只有模板类有
    const QVariantMap live = liveParams();   // 20261026 ZJH 查找期键
    // 20261102 ZJH 角度窗：形状匹配 / 形变在查找期（angleStart + angleExtent），灰度匹配在建模键
    double dStart = std::numeric_limits<double>::quiet_NaN(), dExtent = std::numeric_limits<double>::quiet_NaN();   // 20261026 ZJH 缺省没有角度窗
    if (live.contains(QStringLiteral("angleStart"))) {  // 20261031 ZJH 形状匹配或形变：角度窗在查找期键里
        dStart = live.value(QStringLiteral("angleStart")).toDouble();           // 20261031 ZJH 起始角
        dExtent = live.value(QStringLiteral("angleExtent")).toDouble();         // 20261031 ZJH 角度范围
    } else if (m_onlineModel.contains(QStringLiteral("angleStart"))) {  // 20261031 ZJH 查找期没有：灰度匹配的角度窗在建模键里
        dStart = m_onlineModel.value(QStringLiteral("angleStart")).toDouble();  // 20261031 ZJH 起始角取线上建模键
        dExtent = m_onlineModel.value(QStringLiteral("angleExtent")).toDouble();  // 20261031 ZJH 角度范围取线上建模键
    }
    // 20261111 ZJH S3 修（评审 S7③，窗口模板浏览窗信息行）：灰度 / 形变匹配的训练摘要是参考点方言——信息行补「模型区 W×H · 参考点」；形状匹配照旧
    QJsonObject jsModel = currentModelJson();
    if (jsModel.isEmpty() && pE->strToolType != QLatin1String("ShapeMatch")) {
        const QString strStem = currentStem();   // 20261111 ZJH 线上这份的资产主干名
        if (!strStem.isEmpty()) {
            const QFileInfo fiOther(strStem + QStringLiteral(".model.json"));
            const QString strKeyOther = strStem + QLatin1Char('|') + QString::number(fiOther.exists() ? fiOther.lastModified().toMSecsSinceEpoch() : -1) + QLatin1Char('|') + QString::number(fiOther.exists() ? fiOther.size() : -1);
            if (strKeyOther != m_strOtherJsonKey) {   // 20261111 ZJH 文件戳变了才重读（读完立刻关：算子重训要能替换它）
                m_strOtherJsonKey = strKeyOther;
                m_jsonOtherCache = fiOther.exists() ? readModelSummary(strStem) : QJsonObject();
            }
            jsModel = m_jsonOtherCache;
        }
    }
    // 20261031 ZJH 按线上版本在这张图上的结果、通过门限、角度窗与训练摘要拼出效果条
    TemplateEffect e = templateEffectOf(m_lastEval, passThreshold(m_solution, m_registry, *pE), dStart, dExtent, m_nOnline, jsModel);
    // 20261026 ZJH P2-t3：线上这一版是变差也照用换上的（最近一次回测记着）：标红
    if (m_lastBacktest.value(QStringLiteral("pass")).toBool() && m_lastBacktest.value(QStringLiteral("worse")).toBool()
        && m_lastBacktest.value(QStringLiteral("version")).toInt() == m_nOnline)   // 20261026 ZJH 评审 I2：线上就是那一版才红
        markEffectWorse(&e, m_lastBacktest.value(QStringLiteral("worseText")).toString());
    // 20261106 ZJH 现场简化 P1b：多找那一次找到别处也过门限——结论接提醒、标警告色
    QVector<double> vecOtherScores;   // 20261106 ZJH 别处的分数
    for (const EvalOutcome::Instance& in : m_lastEval.vecOthers) vecOtherScores << in.dScore;
    markEffectMulti(&e, vecOtherScores);
    // 20261111 ZJH 用户 11-11：要找多个时结论说「找到 N 个」；评审 S1：「查找个数」取发评估那一刻的 m_nEvalNum（与 vecFound 同一刻），不取此刻节点上的（改了、重评没回来时两边对不上）
    markEffectFound(&e, static_cast<int>(m_lastEval.vecFound.size()), m_nEvalNum);
    return e;  // 20261031 ZJH 交回效果条
}

// 20261031 ZJH 某条目的节点附加键里这个自动标志开着没有
bool TemplatePageController::nodeLiveAuto(const TemplateEntry& e, const QString& strFlag) const {
    const vision::StationDef* pSt = m_solution.station(e.strStation);                  // 20261031 ZJH 条目所在工位
    const vision::FlowNode* pNode = pSt ? pSt->flow.node(e.strNode) : nullptr;         // 20261031 ZJH 条目对应的节点，工位没了为空
    if (!pNode) return false;   // 20261026 ZJH 节点没了
    const QJsonArray arr = pNode->extra.value(QLatin1String(kTplAutoKey)).toArray();   // 20261026 ZJH 节点附加键里的标志
    for (const QJsonValue& v : arr) {               // 20261031 ZJH 逐个比标志
        if (v.toString() == strFlag) return true;   // 20261026 ZJH 开着
    }
    return false;  // 20261031 ZJH 没开
}

// 20261031 ZJH 这条查找期自动标志能不能开：只给单份模板类，且查找期键里有对应的键
bool TemplatePageController::liveAutoCapable(const QString& strFlag) const {
    const TemplateEntry* pE = current();  // 20261031 ZJH 选中的条目
    if (!pE || pE->eKind != TrainKind::Template || pE->nTemplate >= 0) return false;   // 20261026 ZJH 单份模板类（多模板的查找期键是节点级共用的，不按一份定）
    const TrainKeys keys = currentKeys();  // 20261031 ZJH 选中条目的键集
    // 20261031 ZJH 最低分数自动：查找期要有最低分数键
    if (strFlag == QLatin1String(kTplAutoScore)) return keys.lstLive.contains(QStringLiteral("minScore"));
    // 20261031 ZJH 角度自动：查找期要有起始角与角度范围两个键
    if (strFlag == QLatin1String(kTplAutoAngle)) return keys.lstLive.contains(QStringLiteral("angleStart")) && keys.lstLive.contains(QStringLiteral("angleExtent"));
    return false;   // 20261026 ZJH 不认识的标志
}

// 20261031 ZJH 这条自动标志此刻是否开着
bool TemplatePageController::liveAuto(const QString& strFlag) const {
    const TemplateEntry* pE = current();  // 20261031 ZJH 选中的条目
    return pE && liveAutoCapable(strFlag) && nodeLiveAuto(*pE, strFlag);  // 20261031 ZJH 有选中、能开、又开着才算开
}

// 20261031 ZJH 开或关一条查找期自动标志：过权限、改节点附加键、记审计、进撤销栈
bool TemplatePageController::setLiveAuto(const QString& strFlag, bool bOn) {
    const TemplateEntry* pE = current();                  // 20261031 ZJH 选中的条目
    if (!pE || !liveAutoCapable(strFlag)) return false;   // 20261026 ZJH 这条开不了
    if (liveAuto(strFlag) == bOn) return true;             // 20261026 ZJH 没变
    const TemplateEntry e = *pE;   // 20261026 ZJH 框前拷一份（权限框里可能重列清单）
    if (!permitFor(e)) return false;                       // 20261031 ZJH 没权限或框关了这条已不在：不改
    const vision::StationDef* pSt = m_solution.station(e.strStation);  // 20261031 ZJH 条目所在工位
    const vision::FlowNode* pNode = pSt ? pSt->flow.node(e.strNode) : nullptr;  // 20261031 ZJH 条目对应的节点
    if (!pNode) return false;  // 20261031 ZJH 节点没了：不改
    QJsonArray arr;   // 20261026 ZJH 新的标志表（保持别的标志）
    // 20261031 ZJH 抄下其它标志，去掉这一条
    for (const QJsonValue& v : pNode->extra.value(QLatin1String(kTplAutoKey)).toArray()) {
        if (v.toString() != strFlag) arr.append(v);  // 20261031 ZJH 不是这一条的留下
    }
    if (bOn) arr.append(strFlag);            // 20261031 ZJH 要开就加上这一条
    const QByteArray baUndo = undoBegin();   // 20261026 ZJH 进撤销栈（一步）
    QString strErr;  // 20261031 ZJH 写不进时的原因
    // 20261026 ZJH 全关了就把键拿掉（Undefined = 删键）：老方案逐字节不变
    const QJsonValue val = arr.isEmpty() ? QJsonValue(QJsonValue::Undefined) : QJsonValue(arr);
    // 20261031 ZJH 写进节点附加键，写不进就报错
    if (!m_solution.setNodeExtra(e.strStation, e.strNode, QLatin1String(kTplAutoKey), val, &strErr)) {
        emit message(strErr, 3);  // 20261031 ZJH 错误级提示原因
        return false;             // 20261031 ZJH 没写成
    }
    const QString strWhat = strFlag == QLatin1String(kTplAutoScore) ? QStringLiteral("最低分数") : QStringLiteral("角度范围");   // 20261026 ZJH 审计照旧中文（i18n: skip）
    // 20261031 ZJH 审计记哪个条目的哪一项改成自动或手动
    foundation::Audit::record(QStringLiteral("模板 %1").arg(entryTitle(e)), QString(),
                              QStringLiteral("%1 %2").arg(strWhat, bOn ? QStringLiteral("改为自动（按实拍定）") : QStringLiteral("改为手动")));   // i18n: skip
    // 20261031 ZJH 登记一步撤销，说法里带条目名与参数名
    undoCommit(bOn ? QCoreApplication::translate("quartz::ui::TemplatePageController", "模板「%1」的%2改为自动").arg(entryTitle(e), specLabel(strFlag == QLatin1String(kTplAutoScore) ? QStringLiteral("minScore") : QStringLiteral("angleExtent")))
                   : QCoreApplication::translate("quartz::ui::TemplatePageController", "模板「%1」的%2改为手动").arg(entryTitle(e), specLabel(strFlag == QLatin1String(kTplAutoScore) ? QStringLiteral("minScore") : QStringLiteral("angleExtent"))),
               baUndo);
    // 20261031 ZJH 告诉人改成了什么、何时起作用
    emit message(bOn ? QCoreApplication::translate("quartz::ui::TemplatePageController", "改为自动：下次训练按最近的生产图重算") : QCoreApplication::translate("quartz::ui::TemplatePageController", "改为手动：照现在的值"), 1);
    emit changed();  // 20261031 ZJH 通知页面刷新
    return true;     // 20261031 ZJH 写成了
}

// 20261031 ZJH 这一条能不能擦边
bool TemplatePageController::eraseCapable() const {
    const TemplateEntry* pE = current();  // 20261031 ZJH 选中的条目
    // 20261026 ZJH 单份形状匹配（多模板的掩模按份存、按份擦另说）、训练过（有轮廓）
    return pE && pE->eKind == TrainKind::Template && pE->strToolType == QLatin1String("ShapeMatch") && pE->nTemplate < 0 && isTrained(m_onlineModel);
}

// 20261031 ZJH 在训练图上点模型轮廓擦掉一段：并进掩模草稿、锁对比度、钉原点，返回是否擦成
bool TemplatePageController::eraseContourAt(double dRow, double dCol, double dPickRadius) {
    if (!eraseCapable()) {  // 20261031 ZJH 不能擦边：说原因
        // 20261031 ZJH 警示级提示：只能擦训练过的单份形状匹配
        emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "擦边只给训练过的单份形状匹配"), 2);
        return false;       // 20261031 ZJH 不擦
    }
    if (busy()) {           // 20261031 ZJH 作业在跑：不擦
        // 20261031 ZJH 警示级提示：等作业跑完
        emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "正在回测 / 撤回，等它跑完"), 2);
        return false;       // 20261031 ZJH 不擦
    }
    if (m_eSource != TplImageSource::Train) {   // 20261026 ZJH 轮廓在参考图坐标里：别的图上点的位置对不上
        // 20261031 ZJH 警示级提示：换回训练图再点
        emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "擦边要在训练图上点（图像换回「训练图」）"), 2);
        return false;                 // 20261031 ZJH 不擦
    }
    const QVector<QVector<QPointF>> contours = loadReferenceContourPoints(currentStem());   // 20261026 ZJH 线上模型的轮廓（参考位置）
    int nContour = -1, nIndex = -1;   // 20261026 ZJH 点中的条与点
    double dDist = 0.0;               // 20261026 ZJH 离最近的边多远
    // 20261031 ZJH 找离点击位置最近的轮廓点，找不到说明还没有轮廓
    if (!nearestContourPoint(contours, dRow, dCol, &nContour, &nIndex, &dDist)) {
        // 20261031 ZJH 警示级提示：没有轮廓可擦
        emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "这个模板没有轮廓可擦（还没训练出轮廓）"), 2);
        return false;                 // 20261031 ZJH 不擦
    }
    if (dDist > dPickRadius) {        // 20261031 ZJH 离最近的边比点中半径还远
        // 20261031 ZJH 警示级提示：没点中，带上离边多远
        emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "没点中模型的边（离最近的边 %1 px）：点在绿色轮廓上").arg(dDist, 0, 'f', 0), 2);
        return false;      // 20261031 ZJH 不擦
    }
    bool bWhole = false;   // 20261026 ZJH 整条擦了
    // 20261031 ZJH 以点中的点为中心截一段轮廓，太短的整条擦
    const QVector<QPointF> seg = contourSegmentAround(contours.at(nContour), nIndex, kEraseHalfLen, kEraseShortLen, &bWhole);
    HalconCpp::HRegion hoNew;   // 20261026 ZJH 擦完的掩模
    try {   // 20261026 ZJH 评审 I8：HALCON 异常从界面槽里逃出去就是 terminate——这里兜住、说一句
        const HalconCpp::HRegion hoBand = eraseBandOf(seg, kEraseBand);   // 20261026 ZJH 带状区域
        if (!hoBand.IsInitialized()) return false;                        // 20261031 ZJH 带状区域建不出来：不擦
        HalconCpp::HRegion hoMask;   // 20261026 ZJH 现在的掩模（草稿的，否则线上的）
        hoNew = currentMaskRegion(&hoMask) ? hoMask.Union2(hoBand) : hoBand;   // 20261026 ZJH 并进去
    } catch (HalconCpp::HException& ex) {  // 20261031 ZJH HALCON 抛了异常
        // 20261031 ZJH 错误级提示：带上 HALCON 的原因
        emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "擦边失败：%1").arg(QString::fromUtf8(ex.ErrorMessage().Text())), 3);
        return false;  // 20261031 ZJH 不擦
    }
    const bool bHad = m_mapDraft.contains(m_strSelected);              // 20261026 ZJH 改之前有没有草稿
    const TemplateDraft before = m_mapDraft.value(m_strSelected);      // 20261026 ZJH 改之前那份草稿
    TemplateDraft& d = m_mapDraft[m_strSelected];                      // 20261031 ZJH 这条的草稿，没有就新建
    d.bMask = true;  // 20261031 ZJH 草稿里有掩模
    d.bMaskCleared = false;  // 20261031 ZJH 不是清空掩模
    d.hoMask = hoNew;        // 20261031 ZJH 掩模换成擦完的
    markDraftPicture(d);     // 20261112 ZJH P1c R2：同上（擦边只在训练图上做，眼前是合成图时才会打标记）
    // 20261026 ZJH 对比度三个键原是自动的：锁成这次读回的值（擦一段后自动阈值会变，别的边跟着变）
    const QJsonObject json = currentModelJson();
    // 20261031 ZJH 要锁的三个对比度键与训练摘要里对应的读回键
    const std::pair<const char*, const char*> arrLock[] = {{"contrast", "contrastHigh"}, {"contrastLow", "contrastLow"}, {"minContrast", "minContrast"}};
    QStringList lstLocked;   // 20261026 ZJH 锁了哪几个（说一句）
    // 20261026 ZJH 改之前对比度是不是自动（下面循环里它可能先被锁成读回值）
    const bool bContrastAuto = (d.modelParams.contains(QStringLiteral("contrast")) ? d.modelParams.value(QStringLiteral("contrast")) : m_onlineModel.value(QStringLiteral("contrast"))).toDouble() == 0.0;
    for (const auto& [szKey, szJson] : arrLock) {  // 20261031 ZJH 逐个看要不要锁
        const QString strKey = QLatin1String(szKey);  // 20261031 ZJH 参数键
        const QVariant v = d.modelParams.contains(strKey) ? d.modelParams.value(strKey) : m_onlineModel.value(strKey);   // 20261026 ZJH 此刻的值
        if (!m_onlineModel.contains(strKey) || v.toDouble() != 0.0 || !json.contains(QLatin1String(szJson))) continue;   // 20261026 ZJH 不是自动 / 没读回
        // 20261026 ZJH 评审：低阈 0 在对比度手填时是「同高阈」，不是自动——对比度（改之前）也自动才锁
        if (strKey == QLatin1String("contrastLow") && !bContrastAuto) continue;
        const int nVal = static_cast<int>(std::lround(json.value(QLatin1String(szJson)).toDouble()));                    // 20261031 ZJH 读回值取整
        if (nVal <= 0) continue;   // 20261026 ZJH 读回不到 1：锁成 0 等于没锁
        d.modelParams.insert(strKey, nVal);  // 20261031 ZJH 锁成读回值，进草稿
        lstLocked << QStringLiteral("%1 %2").arg(specLabel(strKey)).arg(nVal);  // 20261031 ZJH 记下锁了什么，提示里说
    }
    // 20261026 ZJH 钉住原点：原点 = 训练域重心 + 偏移，掩模变了重心会挪——草稿原点设在原来的参考点（候选按它补偿）
    if (!d.bOrigin && json.contains(QLatin1String("domainCentroidRow"))) {
        d.bOrigin = true;  // 20261031 ZJH 草稿里设原点
        // 20261031 ZJH 原点行取训练域重心行加偏移
        d.dOriginRow = json.value(QLatin1String("domainCentroidRow")).toDouble() + json.value(QLatin1String("originRow")).toDouble();
        // 20261031 ZJH 原点列取训练域重心列加偏移
        d.dOriginCol = json.value(QLatin1String("domainCentroidCol")).toDouble() + json.value(QLatin1String("originCol")).toDouble();
    }
    // 20261031 ZJH 登记一步草稿撤销
    recordDraftStep(QCoreApplication::translate("quartz::ui::TemplatePageController", "擦掉模板「%1」的一段边").arg(entryTitle(*current())), m_strSelected, bHad, before);
    if (m_bLiveRetrain) scheduleRetrain();   // 20261026 ZJH 调机态马上重训
    // 20261031 ZJH 锁了对比度就补一句锁成多少
    const QString strLocked = lstLocked.isEmpty() ? QString()
                                                  : QCoreApplication::translate("quartz::ui::TemplatePageController", "；对比度锁成 %1").arg(lstLocked.join(QCoreApplication::translate("quartz::ui::TemplatePageController", "、")));
    // 20261031 ZJH 告诉人擦了一段还是一整条、多长，再说锁了什么、何时生效
    emit message((bWhole ? QCoreApplication::translate("quartz::ui::TemplatePageController", "擦掉了一整条边（%1 px）").arg(polylineLength(seg), 0, 'f', 0)
                         : QCoreApplication::translate("quartz::ui::TemplatePageController", "擦掉了一段边（%1 px）").arg(polylineLength(seg), 0, 'f', 0))
                     + strLocked
                     + (m_bLiveRetrain ? QCoreApplication::translate("quartz::ui::TemplatePageController", "；马上重训") : QCoreApplication::translate("quartz::ui::TemplatePageController", "；点「训练」生效")),
                 1);
    emit changed();  // 20261031 ZJH 通知页面刷新
    return true;     // 20261031 ZJH 擦成了
}

// 20261031 ZJH 选中条目的告警与建议，只有模板类有
QStringList TemplatePageController::warnings() const {
    const TemplateEntry* pE = current();  // 20261031 ZJH 选中的条目
    if (!pE || pE->eKind != TrainKind::Template) return QStringList();   // 20261026 ZJH 只有模板类
    QVariantMap model = m_onlineModel;   // 20261026 ZJH 线上 + 草稿（草稿里改的按草稿说）
    // 20261031 ZJH 草稿里改过的键盖在线上值上
    for (auto it = draft().modelParams.cbegin(); it != draft().modelParams.cend(); ++it) model.insert(it.key(), it.value());
    return templateWarnings(pE->strToolType, model, liveParams(), currentModelJson(), m_nRecentCount);   // 20261026 ZJH 评审 I5：张数用缓存
}

// 20261031 ZJH 线上模型轮廓摆在参考位置的图元，按节点加摘要文件戳缓存
QVector<abi::OverlayItem> TemplatePageController::referenceContours() const {
    const TemplateEntry* pE = current();  // 20261031 ZJH 选中的条目
    // 20261026 ZJH 只有轮廓方言的单份形状匹配（评审 M3：多模板带十字架原点时参考点不是重心 + 节点级偏移，画了会错位——不画）
    if (!pE || pE->eKind != TrainKind::Template || pE->strToolType != QLatin1String("ShapeMatch") || pE->nTemplate >= 0) return {};
    const QString strStem = currentStem();  // 20261031 ZJH 线上模型的资产主干名
    if (strStem.isEmpty()) return {};       // 20261031 ZJH 没有资产：不画
    currentModelJson();   // 20261026 ZJH 刷一下摘要缓存（m_strJsonKey 带着文件戳）
    // 20261026 ZJH 评审 M3：键含节点（两个节点共用一份模型文件时图元按节点过滤）与摘要文件戳（同一秒内重训也换）
    const QString strKey = pE->strStation + QLatin1Char('/') + pE->strNode + QLatin1Char('|') + m_strJsonKey;
    if (strKey != m_strRefContourKey) {         // 20261031 ZJH 键变了才重读
        m_strRefContourKey = strKey;            // 20261031 ZJH 记下新键
        m_vecRefContours = loadReferenceContours(strStem, abi::OverlayColor::Ng);  // 20261031 ZJH 读轮廓，图元按 NG 语气上色
        constexpr int kMaxRefContours = 2000;   // 20261026 ZJH 评审 M3：纹理模型可达上万条——画不完也看不清，封顶
        if (m_vecRefContours.size() > kMaxRefContours) m_vecRefContours.resize(kMaxRefContours);  // 20261031 ZJH 超过上限就截断
        for (abi::OverlayItem& it : m_vecRefContours) it.strNode = pE->strNode;   // 20261026 ZJH 预览条按节点过滤图元
    }
    return m_vecRefContours;  // 20261031 ZJH 交回缓存的轮廓
}

// 20261031 ZJH 右栏建模参数的行
QVector<TplParamRow> TemplatePageController::modelRows() const {
    const TemplateEntry* pE = current();      // 20261031 ZJH 选中的条目
    if (!pE) return QVector<TplParamRow>();   // 20261026 ZJH 没选中
    // 20261031 ZJH 按工具规格、要列的键、线上值、草稿与训练摘要出行
    return templateParamRows(pE->strToolType, m_registry.paramSpecs(pE->strToolType), modelSummaryKeys(), m_onlineModel, draft().modelParams, currentModelJson());
}

// 20261031 ZJH 场景一句话，只有形状匹配分场景
QString TemplatePageController::sceneText() const {
    const TemplateEntry* pE = current();  // 20261031 ZJH 选中的条目
    if (!pE || pE->strToolType != QLatin1String("ShapeMatch")) return QString();   // 20261026 ZJH 只有形状匹配分场景
    QVariantMap model = m_onlineModel;   // 20261026 ZJH 草稿里改了建模来源按草稿说
    // 20261031 ZJH 草稿里改过的键盖在线上值上
    for (auto it = draft().modelParams.cbegin(); it != draft().modelParams.cend(); ++it) model.insert(it.key(), it.value());
    return templateSceneText(model, currentModelJson());  // 20261031 ZJH 按建模来源与训练摘要说场景
}

// 20261102 ZJH 右栏「建模参数」要列哪些键：只有单份模板类
QStringList TemplatePageController::modelSummaryKeys() const {
    const TemplateEntry* pE = current();  // 20261031 ZJH 选中的条目
    // 20261102 ZJH 没选中、不是模板类、或是多模板的一份：不列
    if (!pE || pE->eKind != TrainKind::Template || pE->nTemplate >= 0) return QStringList();
    const TrainKeys keys = currentKeys();  // 20261031 ZJH 选中条目的键集
    // 20261011 ZJH 文件、框、原点、清单这类别处有专门说法的不列；值是数 / 开关 / 短文字才列（精定位配置那种长 JSON 不往右栏堆）
    const QStringList lstSkip{keys.strRefKey, keys.strModelFileKey, keys.strRoiKey, keys.strMaskKey, keys.strClutterKey,
                              QStringLiteral("originRow"), QStringLiteral("originCol"), keyTemplates()};
    QStringList lst;  // 20261031 ZJH 要列的键
    for (const QString& k : keys.lstModel) {  // 20261031 ZJH 逐个看建模键
        if (k.isEmpty() || lstSkip.contains(k)) continue;  // 20261031 ZJH 空键或要跳过的不列
        const QVariant v = m_onlineModel.value(k);         // 20261031 ZJH 线上值
        // 20261031 ZJH 是数、开关或不超过 24 字的短文字才算标量
        const bool bScalar = v.typeId() == QMetaType::Double || v.typeId() == QMetaType::Int || v.typeId() == QMetaType::LongLong || v.typeId() == QMetaType::Bool
                             || (v.typeId() == QMetaType::QString && v.toString().size() <= 24);
        if (bScalar) lst << k;  // 20261031 ZJH 标量才列
    }
    return lst;                 // 20261031 ZJH 交回要列的键
}

// 20261031 ZJH 过权限，框关了之后再核这一条还在清单里
bool TemplatePageController::permitFor(const TemplateEntry& e) {
    if (!permit()) return false;               // 20261031 ZJH 没权限：作罢
    for (const TemplateEntry& x : m_list.vecEntries) {  // 20261031 ZJH 在当前清单里找这一条
        if (x.key() == e.key()) return true;   // 20261011 ZJH 框关了，这一条还在
    }
    // 20261011 ZJH 框开着时清单变了（换了型 / 删了模板），这一条没了：作罢，不往别处写
    emit message(QCoreApplication::translate("quartz::ui::TemplatePageController", "清单刚变过，这一条已经不在了：重新选一条再做"), 2);
    return false;  // 20261031 ZJH 不在了：不做
}

// 20261031 ZJH 线上有没有模型
bool TemplatePageController::isTrained(const QVariantMap& model) const {
    // 20261011 ZJH Q3-T2：判法提到 TemplateAccess（A 面模板状态共用同一口径）；参考图非空，或模型文件读得到
    return isModelTrained(model, m_hooks.strRecipesDir);
}

// 20261031 ZJH 多模板那一份的快照没有原点键时补一张空表
QVariantMap TemplatePageController::withOriginCleared(const TemplateEntry& e, QVariantMap model) const {
    // 20261011 ZJH Q2c 评审 F4：多模板那一份的版本快照里没有 origin 键 = 那一版没设原点（快照只在设过时写）——写入 / 评估时补空表
    //（写入侧把空表当「撤掉原点」）；不补的话撤回后那一份还留着后来那版的原点，线上也认不出是哪一版
    if (e.nTemplate >= 0 && !model.contains(QStringLiteral("origin"))) model.insert(QStringLiteral("origin"), QVariantMap());
    return model;  // 20261031 ZJH 交回补好的建模键
}

// 20261102 ZJH 审计与提示里的条目名：工位/节点，多模板接模板名
QString TemplatePageController::entryTitle(const TemplateEntry& e) const {
    QString s = e.strStation + QLatin1Char('/') + e.strNode;   // 20261011 ZJH 工位/节点
    if (e.nTemplate >= 0) s += QStringLiteral("·") + e.strTemplate;  // 20261031 ZJH 多模板：接上模板名
    return s;  // 20261031 ZJH 交回条目名
}

QString TemplatePageController::assetPrefix() const { return vision::assetPrefixOf(m_solution); }  // 20261031 ZJH 资产前缀：按当前方案取

// 20261031 ZJH 条目所在工位是不是方案级的
bool TemplatePageController::entryScoped(const TemplateEntry& e) const {
    const vision::StationDef* pSt = m_solution.station(e.strStation);   // 20261026 ZJH 条目所在工位
    return pSt && vision::isSolutionScopedStation(*pSt);               // 20261026 ZJH 方案级
}

// 20261031 ZJH 条目的版本库：recipes 目录加条目的资产前缀
vision::TemplateVersionStore TemplatePageController::store(const TemplateEntry& e) const { return vision::TemplateVersionStore(m_hooks.strRecipesDir, assetPrefixFor(e)); }

// 20261031 ZJH 条目的资产前缀
QString TemplatePageController::assetPrefixFor(const TemplateEntry& e) const {
    return entryScoped(e) ? QStringLiteral("assets") : assetPrefix();   // 20261026 ZJH 方案级：共享（参数不随配方，文件也不能跟着某个配方的目录走）
}

// 20261031 ZJH 建模键里算源文件的那几个，用来算指纹
QStringList TemplatePageController::modelFiles(const TemplateEntry& e, const QVariantMap& model) const {
    QStringList lst;  // 20261031 ZJH 交回的文件表
    for (const char* sz : {"refImage", "maskFile", "clutterFile"}) {   // 20261011 ZJH 源文件
        const QString s = model.value(QLatin1String(sz)).toString();   // 20261031 ZJH 这个键的相对路径
        if (!s.isEmpty()) lst << s;  // 20261031 ZJH 有才收
    }
    // 20261011 ZJH Q2c 评审 F6：模型文件只在形状匹配上算源文件（复用别处训好的模型）；灰度 / 形变匹配的是产线就地重训的产物，
    // 进了指纹会随重训漂移，以后撤回被误判「被改过」
    const QString strModel = model.value(QStringLiteral("modelFile")).toString();
    if (!strModel.isEmpty() && e.strToolType == QLatin1String("ShapeMatch")) lst << strModel;  // 20261031 ZJH 形状匹配才把模型文件算进去
    return lst;  // 20261031 ZJH 交回文件表
}

// ---------------------------------------------------------------- 20261011 ZJH Q2c-T9：页面要的只读口

bool TemplatePageController::selectNode(const QString& strStation, const QString& strNode) {
    refresh();  // 20261031 ZJH 先按方案重列清单
    QVector<const TemplateEntry*> vecHits;   // 20261011 ZJH 这个节点的全部条目
    for (const TemplateEntry& e : m_list.vecEntries) {  // 20261031 ZJH 找这个节点的条目
        if (e.strStation == strStation && e.strNode == strNode) vecHits << &e;  // 20261031 ZJH 工位与节点都对上就收
    }
    if (vecHits.isEmpty()) return false;                // 20261031 ZJH 清单里没有：选不了
    if (vecHits.size() > 1 && vecHits.first()->nTemplate >= 0) {                // 20261031 ZJH 多模板节点
        // 20261011 ZJH 多模板：选平键此刻属于的那一份（工作台上点的「训练」就是对它说的）
        const vision::StationDef* pSt = m_solution.station(strStation);
        const vision::FlowNode* pNode = pSt ? pSt->flow.node(strNode) : nullptr;  // 20261031 ZJH 节点本身
        if (pNode) {  // 20261031 ZJH 节点在
            TemplateItem flat;  // 20261031 ZJH 平键的值，用来认出是哪一份
            flat.strRefImage = pNode->params.value(QStringLiteral("refImage")).toString();  // 20261031 ZJH 平键的参考图
            flat.roiModel = pNode->params.value(QStringLiteral("modelRoi")).toMap();        // 20261031 ZJH 平键的模型框
            flat.strMaskFile = pNode->params.value(QStringLiteral("maskFile")).toString();  // 20261031 ZJH 平键的掩模
            flat.strClutterFile = pNode->params.value(QStringLiteral("clutterFile")).toString();  // 20261031 ZJH 平键的负区域
            // 20261031 ZJH 按模板清单与平键认出平键此刻属于哪一份
            const InlineTemplateTarget t = inlineTemplateTarget(pNode->params.value(keyTemplates()).toString(), flat);
            for (const TemplateEntry* p : vecHits) {  // 20261031 ZJH 找那一份的条目
                if (p->nTemplate == t.nIndex) return select(p->key());  // 20261031 ZJH 找到就选中它
            }
        }
    }
    return select(vecHits.first()->key());   // 20261102 ZJH 单份 / 认不出：第一条
}

// 20261031 ZJH 该画的负区域：草稿里的，否则线上那份文件
bool TemplatePageController::currentClutterRegion(HalconCpp::HRegion* pOut) const {
    const TemplateDraft& d = draft();      // 20261031 ZJH 选中条目的草稿
    if (d.bClutterCleared) return false;   // 20261011 ZJH Q2c-T10 草稿清空了负区域
    if (d.bClutter) {                      // 20261031 ZJH 草稿里有负区域
        if (pOut) *pOut = d.hoClutter;     // 20261031 ZJH 交回草稿那份
        return true;                       // 20261031 ZJH 有
    }
    const TemplateEntry* pE = current();   // 20261031 ZJH 选中的条目
    if (!pE) return false;                 // 20261031 ZJH 没选中：没有
    const QString strKey = pE->nTemplate >= 0 ? QStringLiteral("clutterFile") : currentKeys().strClutterKey;   // 20261011 ZJH 多模板认那一份的键
    if (strKey.isEmpty()) return false;    // 20261031 ZJH 这类节点没有负区域键
    return readRegionRel(m_hooks.strRecipesDir, m_onlineModel.value(strKey).toString(), pOut);   // 20261011 ZJH 线上那份
}

// 20261031 ZJH 该画的掩模：草稿里的，否则线上那份文件
bool TemplatePageController::currentMaskRegion(HalconCpp::HRegion* pOut) const {
    const TemplateDraft& d = draft();   // 20261031 ZJH 选中条目的草稿
    if (d.bMaskCleared) return false;   // 20261011 ZJH 草稿清空了掩模
    if (d.bMask) {                      // 20261031 ZJH 草稿里有掩模
        if (pOut) *pOut = d.hoMask;     // 20261031 ZJH 交回草稿那份
        return true;                    // 20261031 ZJH 有
    }
    const TemplateEntry* pE = current();  // 20261031 ZJH 选中的条目
    if (!pE) return false;                // 20261031 ZJH 没选中：没有
    const TrainKeys keys = currentKeys();  // 20261031 ZJH 选中条目的键集
    const QString strKey = pE->nTemplate >= 0 ? QStringLiteral("maskFile") : keys.strMaskKey;    // 20261031 ZJH 多模板认那一份的键
    if (strKey.isEmpty()) return false;    // 20261031 ZJH 这类节点没有掩模键
    return readRegionRel(m_hooks.strRecipesDir, m_onlineModel.value(strKey).toString(), pOut);   // 20261011 ZJH 线上那份
}

// 20261031 ZJH 模型框形状：按参数规格给 rect1 或 rect2
QString TemplatePageController::currentRoiShape() const {
    const TemplateEntry* pE = current();  // 20261031 ZJH 选中的条目
    if (!pE) return QStringLiteral("rect1");  // 20261031 ZJH 没选中：按轴平行矩形
    const TrainKeys keys = currentKeys();     // 20261031 ZJH 选中条目的键集
    // 20261102 ZJH 取模型框的规格：多模板用那一份的键，其余用键集里的模型框键（20261105 ZJH P6-2 几何定位：正在改的那个框——找圆是圆、找矩形 / 找顶点是旋转矩形）
    const abi::ParamSpec s = specOf(pE->nTemplate >= 0 ? QStringLiteral("modelRoi") : (pE->eKind == TrainKind::Locator ? locatorRoi() : keys.strRoiKey));
    // 20261110 ZJH Mark 工具链走查：跟基准的 rect1 在基准带旋转时摆成 rect2 柄（与运行时折成的转框一致）
    HalconCpp::HHomMat2D hoBase;
    if (pE->eKind == TrainKind::Locator && !s.lstEnumText.isEmpty() && locatorBaseState(&hoBase) == 1) {
        return vision::roiFromBase(s.lstEnumText.first(), m_onlineModel.value(locatorRoi()).toMap(), hoBase).strShape;
    }
    if (!s.lstEnumText.isEmpty()) return s.lstEnumText.first();   // 20261011 ZJH Roi 规格的形状写在 lstEnumText 里（rect1 / rect2）
    return displayRoi().contains(QStringLiteral("phi")) ? QStringLiteral("rect2") : QStringLiteral("rect1");  // 20261031 ZJH 规格没写形状：框里带角度就是旋转矩形
}

// 20261031 ZJH 选中条目的键集，没选中给空
TrainKeys TemplatePageController::currentKeys() const {
    const TemplateEntry* pE = current();  // 20261031 ZJH 选中的条目
    return pE ? trainKeysOf(pE->strToolType, m_registry.paramSpecs(pE->strToolType)) : TrainKeys();  // 20261031 ZJH 按工具类型与规格算键集
}

// 20261031 ZJH 选中条目工具里某个参数的规格，没有给空规格
abi::ParamSpec TemplatePageController::specOf(const QString& strKey) const {
    const TemplateEntry* pE = current();  // 20261031 ZJH 选中的条目
    if (!pE) return abi::ParamSpec();     // 20261031 ZJH 没选中：空规格
    for (const abi::ParamSpec& s : m_registry.paramSpecs(pE->strToolType)) {  // 20261031 ZJH 逐条找
        if (s.strKey == strKey) return s;  // 20261031 ZJH 找到
    }
    return abi::ParamSpec();               // 20261031 ZJH 没有：空规格
}

// 20261031 ZJH 参数的中文名，规格没写名字就用键名
QString TemplatePageController::specLabel(const QString& strKey) const {
    const abi::ParamSpec s = specOf(strKey);  // 20261031 ZJH 取规格
    return s.strLabel.isEmpty() ? strKey : s.strLabel;  // 20261031 ZJH 有名字用名字
}

}   // namespace quartz::ui
