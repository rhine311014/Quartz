#include "AsmTuneJob.h"
#include "Solution.h"       // vision::Solution / StationDef
#include "TemplateEval.h"   // prepareEvalFlow：图像源一律改相机来源（喂的就是那一帧）
#include "ToolRegistry.h"

#include <QCoreApplication>
#include <QTimer>

namespace quartz::ui {

// 20261031 ZJH 构造（界面线程）：记下方案、注册表与取帧函数，建专用执行器并接它的完成信号
AsmTuneJob::AsmTuneJob(vision::Solution& sol, const vision::ToolRegistry& registry, FrameFn fnFrame, QObject* pParent)
    : QObject(pParent), m_sol(sol), m_registry(registry), m_fnFrame(std::move(fnFrame)) {
    m_pRunner = new LocalFlowRunner(registry, this);   // 20261012 ZJH 专用执行器（子对象：随本对象销毁，析构里等工作线程收尾）
    connect(m_pRunner, &LocalFlowRunner::finished, this, &AsmTuneJob::onRunFinished);  // 20261031 ZJH 执行器跑完一个工位就回到本对象
}

// 20261031 ZJH 发起一次一键调优：忙或名下没有能调的工具交回假，否则排到下一拍开跑
bool AsmTuneJob::start(const QString& strAsm, DoneFn fnDone, QString* pErr) {
    if (busy()) {   // 20261012 ZJH 上一次还没跑完：不叠着发
        if (pErr) *pErr = QCoreApplication::translate("AsmTuneJob", "上一次一键调优还在跑");  // 20261031 ZJH 调用方要原因才写
        return false;              // 20261031 ZJH 不发起
    }
    const QStringList lstStations = assembly::asmTuneStations(m_sol, strAsm);   // 20261012 ZJH 要试跑的工位
    if (lstStations.isEmpty()) {   // 20261012 ZJH 名下没有能调的工具（向导里按钮本来就灰着，兜底）
        // 20261031 ZJH 调用方要原因才写，点名装配工位
        if (pErr) *pErr = QCoreApplication::translate("AsmTuneJob", "「%1」名下没有能调的卡尺、找圆、拟合直线").arg(strAsm);
        return false;              // 20261031 ZJH 不发起
    }
    m_strAsm = strAsm;             // 20261031 ZJH 记下正在调的装配工位（非空即忙）
    m_fnDone = std::move(fnDone);  // 20261031 ZJH 跑完交给谁
    m_lstStations = lstStations;   // 20261031 ZJH 要试跑的工位
    m_nNext = 0;                   // 20261031 ZJH 从第一个工位起
    m_strRunning.clear();          // 20261031 ZJH 还没有在执行器上跑的
    m_mapRuns.clear();             // 20261031 ZJH 清掉上一次的试跑结果
    m_vecKeep.clear();             // 20261031 ZJH 放掉上一次留着的帧
    // 20261012 ZJH 推到下一拍再开跑：全都没图时收尾是同步的，在本函数里就调 fnDone 会让调用方在「发起成功」之前先收到结果
    QTimer::singleShot(0, this, &AsmTuneJob::runNext);
    return true;   // 20261012 ZJH 已排上
}

// 20261031 ZJH 跑下一个工位：工位没了或没图的当场记原因跳过，派出一个就返回，全跑完就收尾
void AsmTuneJob::runNext() {
    // 20261031 ZJH 按顺序找下一个能跑的工位
    while (m_nNext < m_lstStations.size()) {
        const QString strSt = m_lstStations.at(m_nNext++);   // 20261012 ZJH 这一个工位
        const vision::StationDef* pDef = m_sol.station(strSt);  // 20261031 ZJH 方案里这个工位的定义
        assembly::AsmTuneRun run;   // 20261012 ZJH 跑不了时记下的原因
        if (!pDef) {   // 20261012 ZJH 发起之后工位被删了
            run.strWhy = QCoreApplication::translate("AsmTuneJob", "工位不在方案里了");  // 20261031 ZJH 记原因
            m_mapRuns.insert(strSt, run);  // 20261031 ZJH 记下这个工位跑不了
            continue;
        }
        const abi::FramePtr pFrame = m_fnFrame ? m_fnFrame(strSt) : abi::FramePtr();   // 20261012 ZJH 最近一帧
        if (!pFrame) {   // 20261012 ZJH 还没拍过
            run.strWhy = QCoreApplication::translate("AsmTuneJob", "没有图，先拍一次");        // 20261031 ZJH 记原因
            m_mapRuns.insert(strSt, run);  // 20261031 ZJH 记下这个工位跑不了
            continue;
        }
        LocalRunRequest req;   // 20261012 ZJH 整条跑一轮（各工具都要它的输入图与输入基准）
        req.flow = prepareEvalFlow(pDef->flow, QString(), QVariantMap());   // 20261012 ZJH 图像源一律相机来源，其余一个字不动
        req.strStation = strSt;                      // 20261031 ZJH 工位名
        req.pFrame = pFrame;   // 20261031 ZJH 喂的就是这一帧
        req.nBudgetMs = pDef->nBudgetMs;             // 20261031 ZJH 与产线同一份时间预算
        applyStationCalibration(&req, *pDef);   // 20261111 ZJH P4：各相机的标定（20261012 ZJH 与产线同一份标定（像素转物理之类的节点照常跑）
        m_vecKeep << pFrame;   // 20261012 ZJH 帧留到调完
        m_strRunning = strSt;    // 20261031 ZJH 记下正在等的工位
        m_pRunner->start(req);   // 20261012 ZJH 工作线程跑，完成经 finished 回来
        return;                  // 20261031 ZJH 等执行器交回
    }
    finish();   // 20261012 ZJH 都跑完了
}

// 20261031 ZJH 执行器交回一个工位的结果：记下跑成没有、图与输入基准，再跑下一个
void AsmTuneJob::onRunFinished(const quartz::ui::LocalRunResult& result) {
    if (m_strRunning.isEmpty()) return;   // 20261012 ZJH 不是本作业在等的（兜底）
    assembly::AsmTuneRun run;             // 20261031 ZJH 这个工位的试跑结果
    run.bOk = result.bOk;                              // 20261012 ZJH 跑成没有
    run.strWhy = result.strError;                      // 20261012 ZJH 没跑成的原因（执行器点了节点名）
    run.images = result.images;                        // 20261012 ZJH 各节点写出的图（只拷句柄）
    run.inputBases = result.report.inputBases;         // 20261012 ZJH 各节点看到的输入基准
    if (result.view.pFrame) m_vecKeep << result.view.pFrame;   // 20261012 ZJH 图的寿命跟着帧
    m_mapRuns.insert(m_strRunning, run);                       // 20261031 ZJH 记到这个工位名下
    m_strRunning.clear();  // 20261031 ZJH 不再等
    runNext();   // 20261012 ZJH 下一个工位
}

// 20261031 ZJH 按收齐的结果调参并写方案，包成一步撤销，清空状态后交回汇总
void AsmTuneJob::finish() {
    const QString strAsm = m_strAsm;                            // 20261012 ZJH 先拷出来：fnDone 里可能再发起一次
    const QHash<QString, assembly::AsmTuneRun> mapRuns = m_mapRuns;             // 20261031 ZJH 拷一份试跑结果，供下面调参时按工位名查
    DoneFn fnDone = std::move(m_fnDone);                        // 20261031 ZJH 取出回调（之后成员清空）
    const QByteArray baUndo = m_fnUndoBegin ? m_fnUndoBegin() : QByteArray();   // 20261025 ZJH P2-b5a：写之前的改前（写进方案的那一下才是一步）
    // 20261012 ZJH 发起之后新加进来的工位（列表里没有）按「没跑」跳过
    const assembly::AsmAutoTuneReport r = assembly::asmAutoTune(&m_sol, m_registry, strAsm, [&mapRuns](const QString& strSt) {
        assembly::AsmTuneRun runMissing;  // 20261031 ZJH 没试跑的工位
        runMissing.strWhy = QCoreApplication::translate("AsmTuneJob", "发起时还没有这个工位，没试跑");                       // 20261031 ZJH 原因：发起之后才加进来
        return mapRuns.value(strSt, runMissing);  // 20261031 ZJH 有试跑结果用它，没有用这条
    });
    if (m_fnUndoEnd) m_fnUndoEnd(QCoreApplication::translate("AsmTuneJob", "一键调优「%1」").arg(strAsm), baUndo);   // 20261025 ZJH 一步（一个都没写：不压）
    m_strAsm.clear();   // 20261012 ZJH 闲了（交回之前清：fnDone 里可以接着发起下一次）
    m_fnDone = DoneFn();  // 20261031 ZJH 清掉回调
    m_lstStations.clear();   // 20261031 ZJH 清工位列表
    m_mapRuns.clear();       // 20261031 ZJH 清试跑结果
    m_vecKeep.clear();       // 20261031 ZJH 放掉留着的帧
    if (fnDone) fnDone(r);   // 20261012 ZJH 交回汇总
}

}   // namespace quartz::ui
