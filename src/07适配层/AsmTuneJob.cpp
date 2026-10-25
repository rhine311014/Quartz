#include "AsmTuneJob.h"
#include "Solution.h"       // vision::Solution / StationDef
#include "TemplateEval.h"   // prepareEvalFlow：图像源一律改相机来源（喂的就是那一帧）
#include "ToolRegistry.h"

#include <QCoreApplication>
#include <QTimer>

namespace quartz::ui {

AsmTuneJob::AsmTuneJob(vision::Solution& sol, const vision::ToolRegistry& registry, FrameFn fnFrame, QObject* pParent)
    : QObject(pParent), m_sol(sol), m_registry(registry), m_fnFrame(std::move(fnFrame)) {
    m_pRunner = new LocalFlowRunner(registry, this);   // 20261012 ZJH 专用执行器（子对象：随本对象销毁，析构里等工作线程收尾）
    connect(m_pRunner, &LocalFlowRunner::finished, this, &AsmTuneJob::onRunFinished);
}

bool AsmTuneJob::start(const QString& strAsm, DoneFn fnDone, QString* pErr) {
    if (busy()) {   // 20261012 ZJH 上一次还没跑完：不叠着发
        if (pErr) *pErr = QCoreApplication::translate("AsmTuneJob", "上一次一键调优还在跑");
        return false;
    }
    const QStringList lstStations = assembly::asmTuneStations(m_sol, strAsm);   // 20261012 ZJH 要试跑的工位
    if (lstStations.isEmpty()) {   // 20261012 ZJH 名下没有能调的工具（向导里按钮本来就灰着，兜底）
        if (pErr) *pErr = QCoreApplication::translate("AsmTuneJob", "「%1」名下没有能调的卡尺、找圆、拟合直线").arg(strAsm);
        return false;
    }
    m_strAsm = strAsm;
    m_fnDone = std::move(fnDone);
    m_lstStations = lstStations;
    m_nNext = 0;
    m_strRunning.clear();
    m_mapRuns.clear();
    m_vecKeep.clear();
    // 20261012 ZJH 推到下一拍再开跑：全都没图时收尾是同步的，在本函数里就调 fnDone 会让调用方在「发起成功」之前先收到结果
    QTimer::singleShot(0, this, &AsmTuneJob::runNext);
    return true;   // 20261012 ZJH 已排上
}

void AsmTuneJob::runNext() {
    while (m_nNext < m_lstStations.size()) {
        const QString strSt = m_lstStations.at(m_nNext++);   // 20261012 ZJH 这一个工位
        const vision::StationDef* pDef = m_sol.station(strSt);
        assembly::AsmTuneRun run;   // 20261012 ZJH 跑不了时记下的原因
        if (!pDef) {   // 20261012 ZJH 发起之后工位被删了
            run.strWhy = QCoreApplication::translate("AsmTuneJob", "工位不在方案里了");
            m_mapRuns.insert(strSt, run);
            continue;
        }
        const abi::FramePtr pFrame = m_fnFrame ? m_fnFrame(strSt) : abi::FramePtr();   // 20261012 ZJH 最近一帧
        if (!pFrame) {   // 20261012 ZJH 还没拍过
            run.strWhy = QCoreApplication::translate("AsmTuneJob", "没有图，先拍一次");
            m_mapRuns.insert(strSt, run);
            continue;
        }
        LocalRunRequest req;   // 20261012 ZJH 整条跑一轮（各工具都要它的输入图与输入基准）
        req.flow = prepareEvalFlow(pDef->flow, QString(), QVariantMap());   // 20261012 ZJH 图像源一律相机来源，其余一个字不动
        req.strStation = strSt;
        req.pFrame = pFrame;
        req.nBudgetMs = pDef->nBudgetMs;
        req.strCalibration = pDef->strCalibration;   // 20261012 ZJH 与产线同一份标定（像素转物理之类的节点照常跑）
        m_vecKeep << pFrame;   // 20261012 ZJH 帧留到调完
        m_strRunning = strSt;
        m_pRunner->start(req);   // 20261012 ZJH 工作线程跑，完成经 finished 回来
        return;
    }
    finish();   // 20261012 ZJH 都跑完了
}

void AsmTuneJob::onRunFinished(const quartz::ui::LocalRunResult& result) {
    if (m_strRunning.isEmpty()) return;   // 20261012 ZJH 不是本作业在等的（兜底）
    assembly::AsmTuneRun run;
    run.bOk = result.bOk;                              // 20261012 ZJH 跑成没有
    run.strWhy = result.strError;                      // 20261012 ZJH 没跑成的原因（执行器点了节点名）
    run.images = result.images;                        // 20261012 ZJH 各节点写出的图（只拷句柄）
    run.inputBases = result.report.inputBases;         // 20261012 ZJH 各节点看到的输入基准
    if (result.view.pFrame) m_vecKeep << result.view.pFrame;   // 20261012 ZJH 图的寿命跟着帧
    m_mapRuns.insert(m_strRunning, run);
    m_strRunning.clear();
    runNext();   // 20261012 ZJH 下一个工位
}

void AsmTuneJob::finish() {
    const QString strAsm = m_strAsm;                            // 20261012 ZJH 先拷出来：fnDone 里可能再发起一次
    const QHash<QString, assembly::AsmTuneRun> mapRuns = m_mapRuns;
    DoneFn fnDone = std::move(m_fnDone);
    const QByteArray baUndo = m_fnUndoBegin ? m_fnUndoBegin() : QByteArray();   // 20261025 ZJH P2-b5a：写之前的改前（写进方案的那一下才是一步）
    // 20261012 ZJH 发起之后新加进来的工位（列表里没有）按「没跑」跳过
    const assembly::AsmAutoTuneReport r = assembly::asmAutoTune(&m_sol, m_registry, strAsm, [&mapRuns](const QString& strSt) {
        assembly::AsmTuneRun runMissing;
        runMissing.strWhy = QCoreApplication::translate("AsmTuneJob", "发起时还没有这个工位，没试跑");
        return mapRuns.value(strSt, runMissing);
    });
    if (m_fnUndoEnd) m_fnUndoEnd(QCoreApplication::translate("AsmTuneJob", "一键调优「%1」").arg(strAsm), baUndo);   // 20261025 ZJH 一步（一个都没写：不压）
    m_strAsm.clear();   // 20261012 ZJH 闲了（交回之前清：fnDone 里可以接着发起下一次）
    m_fnDone = DoneFn();
    m_lstStations.clear();
    m_mapRuns.clear();
    m_vecKeep.clear();
    if (fnDone) fnDone(r);   // 20261012 ZJH 交回汇总
}

}   // namespace quartz::ui
