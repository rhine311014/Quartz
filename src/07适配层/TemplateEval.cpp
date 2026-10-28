// 20261011 ZJH Q2c-T7：模板制作页的离线评估与回测作业。为什么另起专用执行器、回测按什么顺序跑见 TemplateEval.h
#include "TemplateEval.h"

#include "CrashGuard.h"      // 20261011 ZJH Q2c 评审 F5：作业线程装崩溃守卫
#include "ExceptionText.h"   // 20261011 ZJH Q2c 评审 F5：describeCurrentException

#include <cmath>   // std::isnan

#include "Clock.h"          // foundation::nowUs
#include "HalconEngine.h"   // vision::HalconEngine::setThreadNum（本线程的 HALCON 线程预算）
#include "Logger.h"         // QZ_LOGW

#include <QCoreApplication>   // 文字翻译
#include <QMetaObject>
#include <QPointer>
#include <QThread>
#include <algorithm>   // std::max

namespace quartz::ui {

vision::Flow prepareEvalFlow(const vision::Flow& flow, const QString& strNode, const QVariantMap& overrides) {
    vision::Flow f = flow;   // 20261011 ZJH 拷贝上改，方案那份一个字不动
    for (vision::FlowNode& n : f.nodes) {
        // 20261011 ZJH 图像源一律相机来源：文件 / 文件夹来源不读传进来的帧（ImageSourceTool），喂的样本图会被它换成盘上别的图
        if (n.strType == QLatin1String("ImageSource")) n.params.set(QStringLiteral("source"), QStringLiteral("camera"));
        if (n.strName != strNode) continue;
        n.bEnabled = true;   // 20261011 ZJH 目标节点停用了也要跑（不跑就没有分数）
        for (auto it = overrides.cbegin(); it != overrides.cend(); ++it) n.params.set(it.key(), it.value());   // 20261011 ZJH 换上要试的参数
    }
    return f;
}

LocalTemplateEvaluator::LocalTemplateEvaluator(const vision::ToolRegistry& registry) : m_runner(registry) {}

EvalOutcome LocalTemplateEvaluator::evaluate(const EvalTarget& target, const HalconCpp::HImage& hoImage) {
    // 20261011 ZJH 这条线程第一次跑：设 HALCON 线程预算（tsp_thread_num 是线程专属的；不设会与产线工位抢全部核）
    thread_local bool tl_bBudget = false;
    if (!tl_bBudget) {
        QString strErr;
        if (!vision::HalconEngine::setThreadNum(LocalFlowRunner::kHalconThreadBudget, &strErr)) {
            QZ_LOGW("TemplateEval", QStringLiteral("回测线程设 HALCON 线程预算失败：%1").arg(strErr));
        }
        tl_bBudget = true;
    }
    auto pFrame = std::make_shared<abi::Frame>();   // 20261011 ZJH 这一张当一帧
    pFrame->hoImage = hoImage;
    pFrame->nTsUs = foundation::nowUs();
    pFrame->strCamera = QStringLiteral("模板制作");   // 20261011 ZJH 帧来源名（i18n: skip）
    pFrame->source = abi::TriggerSource::Software;
    LocalRunRequest req;
    req.flow = prepareEvalFlow(target.flow, target.strNode, target.overrides);
    req.strStation = target.strStation;
    req.strStopAfter = target.strNode;   // 20261011 ZJH 跑到目标节点为止
    req.pFrame = pFrame;
    req.strCalibration = target.strCalibration;
    const LocalRunResult res = m_runner.runSync(req);
    EvalOutcome o;
    o.view = res.view;
    if (!res.bOk) {   // 20261011 ZJH 流程没走完（实例化失败、训练失败……）
        o.strError = res.strError.isEmpty() ? QCoreApplication::translate("quartz::ui::TemplateEval", "没跑成") : res.strError;
        return o;
    }
    for (const vision::NodeReport& nr : res.report.nodes) {
        if (nr.strName != target.strNode) continue;
        // 20261011 ZJH 目标节点自己报错（未训练、读不到参考图……）：没跑成；Ok / NotFound 都算跑成（找没找到看分数）
        if (nr.status != abi::ToolStatus::Ok && nr.status != abi::ToolStatus::NotFound) {
            o.strError = nr.strErr.isEmpty() ? QString::fromLatin1(abi::toolStatusName(nr.status)) : nr.strErr;
            return o;
        }
    }
    o.bRan = true;
    for (const vision::NodeReport& nr : res.report.nodes) {
        if (nr.strName == target.strNode) o.nUs = nr.nUs;   // 20261026 ZJH P2-t2：目标节点的耗时（效果条的「查找 x ms」）
    }
    {   // 20261026 ZJH P2-t2：角度（度）与个数——效果条的针与结论；字段同形状匹配 / 灰度 / 形变（没有就留缺省）
        const QVariantList lstAngle = res.scalars.value(target.strNode + QStringLiteral(".angle"));
        if (!lstAngle.isEmpty()) o.dAngleDeg = lstAngle.first().toDouble();
        const QVariantList lstCount = res.scalars.value(target.strNode + QStringLiteral(".count"));
        if (!lstCount.isEmpty()) o.nCount = lstCount.first().toInt();
    }
    double dScore = 0.0;   // 20261011 ZJH 多实例取最高；单实例取 score
    bool bHave = false;
    if (!target.strScoresKey.isEmpty()) {
        const QVariantList lst = res.scalars.value(target.strNode + QLatin1Char('.') + target.strScoresKey);
        for (const QVariant& v : lst) {
            dScore = bHave ? std::max(dScore, v.toDouble()) : v.toDouble();
            bHave = true;
        }
    }
    if (!bHave) {
        const QVariantList lst = res.scalars.value(target.strNode + QLatin1Char('.') + target.strScoreKey);
        if (!lst.isEmpty()) dScore = lst.first().toDouble();
    }
    o.dScore = dScore;
    o.dThreshold = target.dThreshold;   // 20261026 ZJH P2-t2 评审 I4：效果条的判定线与这里同一个数
    o.bFound = dScore >= target.dThreshold;
    return o;
}

// 20261011 ZJH 作业线程上的干活对象：评估器只在这条线程上用
class TemplateBacktestWorker : public QObject {
    Q_OBJECT
public:
    TemplateBacktestWorker(std::unique_ptr<ITemplateEvaluator> pEval, std::shared_ptr<std::atomic_bool> pStop)
        : m_pEval(std::move(pEval)), m_pStop(std::move(pStop)) {}
    std::unique_ptr<ITemplateEvaluator> m_pEval;   // 评估器
    std::shared_ptr<std::atomic_bool>   m_pStop;   // 停止标志
};

namespace {
// 20261011 ZJH Q2c 评审 F5：评估器里的任何异常都接住、当这一张没跑成。插件训练（实例化 / applyParams）可能抛——候选参数与新图
// 正是最容易让它抛的输入；不接的话异常穿出作业线程的事件循环，MSVC 下 std::terminate 带走整个进程（产线也在这个进程里），
// 就算没走到那一步，结果也永远不发、页面卡在「训练中」。同 LocalFlowRunnerWorker::runAndReport 的兜底
// 20261011 ZJH Q2c 评审 F12：分数是 NaN（BV 找不到时就是 NaN）按 0 分、不过线——不然说明里写「最高只有 nan」
EvalOutcome safeEvaluate(ITemplateEvaluator* pEval, const EvalTarget& target, const HalconCpp::HImage& hoImage) {
    EvalOutcome o;
    try {
        o = pEval->evaluate(target, hoImage);
    } catch (...) {
        o = EvalOutcome();   // 20261011 ZJH 半截结果不要
        o.strError = QCoreApplication::translate("quartz::ui::TemplateEval", "评估出错：%1").arg(vision::describeCurrentException());
    }
    if (std::isnan(o.dScore)) {
        o.dScore = 0.0;
        o.bFound = false;
    }
    return o;
}
// 20261011 ZJH 读一张样本图；失败交回假并写原因
bool readSample(const QString& strPath, HalconCpp::HImage* pOut, QString* pErr) {
    try {
        pOut->ReadImage(strPath.toStdString().c_str());
        return true;
    } catch (HalconCpp::HException& e) {
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::TemplateEval", "读图失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text()));
        return false;
    }
}
}   // namespace

TemplateBacktestJob::TemplateBacktestJob(std::unique_ptr<ITemplateEvaluator> pEvaluator, QObject* pParent)
    : QObject(pParent), m_pStop(std::make_shared<std::atomic_bool>(false)) {
    qRegisterMetaType<quartz::ui::BacktestInputs>("quartz::ui::BacktestInputs");
    qRegisterMetaType<quartz::ui::EvalOutcome>("quartz::ui::EvalOutcome");
    m_pThread = new QThread();   // 20261011 ZJH 不挂父对象：析构里先 wait 再删
    m_pThread->setObjectName(QStringLiteral("TemplateBacktest"));
    m_pWorker = new TemplateBacktestWorker(std::move(pEvaluator), m_pStop);
    m_pWorker->moveToThread(m_pThread);
    // 20261011 ZJH Q2c 评审 F5：这条线程跑真算子（离线训练），同 LocalFlowRunner 装崩溃守卫（MSVC 的 set_terminate 按线程生效）：
    // 出事时有 dump 与遗言。线程一起来（started，直连）就在它自己身上装
    connect(m_pThread, &QThread::started, m_pWorker, [] { foundation::CrashGuard::installForCurrentThread(); }, Qt::DirectConnection);
    m_pThread->start();
}

TemplateBacktestJob::~TemplateBacktestJob() {
    m_pStop->store(true);   // 20261011 ZJH 让在跑的回测在下一张之前收手
    m_pThread->quit();
    m_pThread->wait();      // 20261011 ZJH 等线程收尾（在跑的那一张跑完）
    delete m_pWorker;       // 20261011 ZJH 线程已停：在本线程删干活对象安全
    delete m_pThread;
}

void TemplateBacktestJob::stop() { m_pStop->store(true); }

bool TemplateBacktestJob::startEval(const EvalTarget& target, const HalconCpp::HImage& hoImage, int nToken) {
    if (m_bBusy.exchange(true)) return false;   // 20261011 ZJH 忙：拒
    m_pStop->store(false);
    TemplateBacktestWorker* pWorker = m_pWorker;
    QPointer<TemplateBacktestJob> pJob(this);
    QMetaObject::invokeMethod(
        m_pWorker,
        [pWorker, pJob, target, hoImage, nToken]() {
            const EvalOutcome o = safeEvaluate(pWorker->m_pEval.get(), target, hoImage);   // 20261011 ZJH 作业线程上跑（异常兜底，Q2c 评审 F5）
            // 20261011 ZJH 结果投回作业对象所在线程（界面线程），在那里清忙、发信号
            QMetaObject::invokeMethod(
                pJob.data(),
                [pJob, nToken, o]() {
                    if (!pJob) return;
                    pJob->m_bBusy.store(false);
                    emit pJob->evalFinished(nToken, o);
                },
                Qt::QueuedConnection);
        },
        Qt::QueuedConnection);
    return true;
}

bool TemplateBacktestJob::startBacktest(const BacktestRequest& req) {
    if (m_bBusy.exchange(true)) return false;
    m_pStop->store(false);
    TemplateBacktestWorker* pWorker = m_pWorker;
    QPointer<TemplateBacktestJob> pJob(this);
    QMetaObject::invokeMethod(
        m_pWorker,
        [pWorker, pJob, req]() {
            const std::shared_ptr<std::atomic_bool> pStop = pWorker->m_pStop;
            const auto postProgress = [pJob](int nDone, int nTotal) {
                QMetaObject::invokeMethod(
                    pJob.data(), [pJob, nDone, nTotal]() { if (pJob) emit pJob->progress(nDone, nTotal); }, Qt::QueuedConnection);
            };
            const auto finish = [pJob](const BacktestInputs& in) {
                QMetaObject::invokeMethod(
                    pJob.data(),
                    [pJob, in]() {
                        if (!pJob) return;
                        pJob->m_bBusy.store(false);
                        emit pJob->backtestFinished(in);
                    },
                    Qt::QueuedConnection);
            };
            BacktestInputs in;
            in.bHasOnline = req.bHasOnline;
            in.dThreshold = req.candidate.dThreshold;
            in.strTrainLabel = req.strTrainLabel;
            in.roi = req.roi;
            in.bHasMask = req.bHasMask;
            in.hoMask = req.hoMask;
            in.strWhat = req.strWhat;
            in.strSampleNote = req.strSampleNote;   // 20261011 ZJH Q2c 评审 F13
            const int nN = static_cast<int>(req.lstSamples.size());
            const int nTotal = 1 + (req.bHasOnline ? nN : 0) + nN;   // 20261011 ZJH 训练图一次 + 线上一批 + 候选一批
            int nDone = 0;
            // 20261011 ZJH ① 候选跑训练图（候选在这一步训出模型、落在候选主干下）
            in.train = safeEvaluate(pWorker->m_pEval.get(), req.candidate, req.hoTrain);   // 20261011 ZJH Q2c 评审 F5
            postProgress(++nDone, nTotal);
            if (pStop->load()) {
                in.bStopped = true;
                finish(in);
                return;
            }
            if (!in.train.bRan || !in.train.bFound) {   // 20261011 ZJH 训练图都不过：样本不用跑
                finish(in);
                return;
            }
            in.samples.resize(nN);
            for (int i = 0; i < nN; ++i) in.samples[i].strPath = req.lstSamples.at(i);
            // 20261011 ZJH ② 线上版本一批、③ 候选一批（同一批里不来回切参数；图按需读、用完即放，不一次占几张 20 MP 的内存）
            for (int nPass = req.bHasOnline ? 0 : 1; nPass < 2; ++nPass) {
                const EvalTarget& t = nPass == 0 ? req.online : req.candidate;
                for (int i = 0; i < nN; ++i) {
                    if (pStop->load()) {
                        in.bStopped = true;
                        finish(in);
                        return;
                    }
                    BacktestSample& s = in.samples[i];
                    HalconCpp::HImage img;
                    QString strErr;
                    if (!readSample(s.strPath, &img, &strErr)) {
                        s.strError = strErr;   // 20261011 ZJH 读不了：两边都记没跑成（判据里跳过）
                    } else {
                        const EvalOutcome o = safeEvaluate(pWorker->m_pEval.get(), t, img);   // 20261011 ZJH Q2c 评审 F5
                        if (nPass == 0) {
                            s.bOldRan = o.bRan;
                            s.bOldFound = o.bFound;
                            s.dOld = o.dScore;
                        } else {
                            s.bNewRan = o.bRan;
                            s.bNewFound = o.bFound;
                            s.dNew = o.dScore;
                            s.dNewAngleDeg = o.dAngleDeg;   // 20261026 ZJH P2-t3：实拍定角度范围用
                        }
                        if (!o.bRan && s.strError.isEmpty()) s.strError = o.strError;
                    }
                    postProgress(++nDone, nTotal);
                }
            }
            finish(in);
        },
        Qt::QueuedConnection);
    return true;
}

}   // namespace quartz::ui

#include "TemplateEval.moc"
