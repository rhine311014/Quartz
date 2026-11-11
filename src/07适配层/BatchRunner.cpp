// 20260915 ZJH M3-T3：图集批跑（见 BatchRunner.h 头注）
#include "BatchRunner.h"
#include "Clock.h"

#include <HalconCpp.h>
#include <QTimer>

namespace quartz::ui {

// 20261031 ZJH 汇总一批结果：没跑成的单独计数，有原判定的再数误判
BatchSummary batchSummaryOf(const QVector<BatchItemResult>& vecResults) {
    BatchSummary s;  // 20261031 ZJH 汇总，从零累加
    s.nTotal = static_cast<int>(vecResults.size());  // 20261031 ZJH 总张数
    // 20261031 ZJH 逐张累加
    for (const BatchItemResult& r : vecResults) {
        if (!r.bRan) { ++s.nFailed; continue; }      // 20261031 ZJH 没跑成：只记失败，不进 OK、NG 与误判统计
        ++s.nRan;  // 20261031 ZJH 跑成的张数
        if (r.bOk) ++s.nOk; else ++s.nNg;            // 20261031 ZJH 按工位结果分 OK、NG
        if (r.entry.nHint >= 0) {                    // 20261031 ZJH 有原判定才比对
            ++s.nHinted;  // 20261031 ZJH 有原判定的张数
            if ((r.entry.nHint == 1) != r.bOk) ++s.nMismatch;  // 20261031 ZJH 原判定与现判定不一致即误判
        }
    }
    return s;  // 20261031 ZJH 交回汇总
}

// 20261031 ZJH 构造：自持一个本地执行器，并注册排队信号要带的结果类型
BatchRunner::BatchRunner(const vision::ToolRegistry& registry, QObject* pParent)
    : QObject(pParent), m_runner(registry) {
    qRegisterMetaType<quartz::ui::BatchItemResult>("quartz::ui::BatchItemResult");  // 20261031 ZJH 单张结果，「itemDone」信号要带
    qRegisterMetaType<QVector<quartz::ui::BatchItemResult>>("QVector<quartz::ui::BatchItemResult>");  // 20261031 ZJH 结果数组，「finished」信号要带
    connect(&m_runner, &LocalFlowRunner::finished, this, &BatchRunner::onRunnerFinished);             // 20261031 ZJH 执行器跑完一张就回调到本对象
}

// 20261031 ZJH 图片文件读成一帧：自有内存、不钉相机池块，读不了交空指针并写原因
abi::FramePtr BatchRunner::frameFromFile(const ImageSetEntry& entry, QString* pErr, const QString& strCamera) {
    try {  // 20261031 ZJH HALCON 读图失败会抛异常
        auto pFrame = std::make_shared<abi::Frame>();                     // 20261031 ZJH 新建一帧（自有内存）
        pFrame->hoImage.ReadImage(entry.strPath.toStdString().c_str());   // 认本地窄字符串路径；读不了抛 HException
        pFrame->nTsUs = foundation::nowUs();  // 20261031 ZJH 时间戳取主机单调时钟
        pFrame->nPartNo = entry.nPartNo;      // 20261031 ZJH 件号沿用图集条目的
        pFrame->strCamera = strCamera.isEmpty() ? QStringLiteral("图集") : strCamera;   // 20260930 ZJH P6f：帧来源名（取帧缓存的键）（i18n: skip）；20261027 ZJH 调用方可指定
        pFrame->source = abi::TriggerSource::Software;  // 20261031 ZJH 来源按软触发记
        return pFrame;                        // 20261031 ZJH 交回读好的帧
    } catch (HalconCpp::HException& e) {      // 20261031 ZJH 读图失败：取 HALCON 的错误文字
        if (pErr) *pErr = tr("读图失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text()));  // 20261031 ZJH 调用方要原因才写
        return {};  // 20261031 ZJH 读不了交空指针
    }
}

// 20261031 ZJH 执行器的结果转成批跑结果：只留判定、耗时与显示包
BatchItemResult BatchRunner::fromLocal(const ImageSetEntry& entry, const LocalRunResult& res) {
    BatchItemResult r;  // 20261031 ZJH 要交回的结果
    r.entry = entry;    // 20261031 ZJH 这张图的条目
    r.bRan = res.bOk;   // 20261031 ZJH 执行器跑通才算跑成
    r.strError = res.strError;  // 20261031 ZJH 执行器的报错
    r.bOk = res.bOk && res.view.bOk;  // 20261031 ZJH 跑通且工位判定合格才算 OK
    r.nUs = res.nTotalUs;             // 20261031 ZJH 这一轮引擎耗时
    r.pDisplay = res.view.pDisplay;   // 20261031 ZJH 显示包只拷指针
    return r;  // 20261031 ZJH 交回转好的结果
}

// 20261031 ZJH 同步批跑（测试与脚本）：在调用线程上逐张跑，界面线程不要调
QVector<BatchItemResult> BatchRunner::runSync(const vision::Flow& flow, const QString& strStation, const QVector<ImageSetEntry>& vecEntries) {
    QVector<BatchItemResult> out;  // 20261031 ZJH 逐张的结果
    // 20261031 ZJH 逐张读图、跑一轮、记结果
    for (const ImageSetEntry& entry : vecEntries) {
        QString strErr;            // 20261031 ZJH 读图失败的原因
        const abi::FramePtr pFrame = frameFromFile(entry, &strErr, m_strFrameCamera);  // 20261031 ZJH 读成一帧，相机名按调用方指定
        // 20261031 ZJH 读不了：记一条带原因的失败，跳到下一张
        if (!pFrame) { BatchItemResult r; r.entry = entry; r.strError = strErr; out.push_back(r); continue; }
        LocalRunRequest req;                 // 20261031 ZJH 这一张的试跑请求
        req.flow = flow; req.strStation = strStation; req.pFrame = pFrame;             // 20261031 ZJH 流程、工位与这一帧
        req.strStopAfter = m_strStopAfter;   // 20261027 ZJH A3：空 = 整条跑
        // 20260927 ZJH ③ P3：通信一律只拦截（来源 Auto、不给真通道），每张新建一份校验件
        req.comm = makeTrialPlan(TrialOrigin::Auto, m_fnTrialDryRun, nullptr, nullptr, false, false, QString());
        if (m_fnCalibrationOf) req.strCalibration = m_fnCalibrationOf(strStation);   // 20260927 ZJH ③ P4：本工位标定
        if (m_fnCalibrationFill) m_fnCalibrationFill(strStation, &req);               // 20261111 ZJH P4：各相机的标定
        const LocalRunResult res = m_runner.runSync(req);  // 20261031 ZJH 同步跑一轮
        if (m_fnItemHook) m_fnItemHook(static_cast<int>(out.size()), entry, res);   // 20261027 ZJH A3：结果包还在时交给调用方
        out.push_back(fromLocal(entry, res));              // 20261031 ZJH 转成批跑结果记下
    }
    return out;  // 20261031 ZJH 交回全部结果
}

// 20261031 ZJH 异步开跑一批：忙则返回假，进度、单张与完成经信号回主线程
bool BatchRunner::start(const vision::Flow& flow, const QString& strStation, const QVector<ImageSetEntry>& vecEntries) {
    if (m_bBusy || m_runner.busy()) return false;  // 20261031 ZJH 自己或执行器忙：不接
    m_flow = flow;  // 20261031 ZJH 存流程快照
    m_strStation = strStation;                     // 20261031 ZJH 记下工位
    m_vecEntries = vecEntries;                     // 20261031 ZJH 记下这一批的图
    m_vecResults.clear();  // 20261031 ZJH 清掉上一批的结果
    m_vecResults.reserve(vecEntries.size());       // 20261031 ZJH 按张数预留
    m_nIndex = 0;          // 20261031 ZJH 从第一张起
    m_bBusy = true;        // 20261031 ZJH 标为忙
    m_bCancel = false;     // 20261031 ZJH 清取消标志
    emit progress(0, static_cast<int>(vecEntries.size()));  // 20261031 ZJH 先报进度 0
    runNext();             // 20261031 ZJH 派出第一张
    return true;           // 20261031 ZJH 已排上
}

// 20261031 ZJH 请求取消：当前这张跑完就停
void BatchRunner::cancel() {
    if (m_bBusy) m_bCancel = true;   // 当前这张跑完在 onRunnerFinished/runNext 里收尾
}

// 20261031 ZJH 跑下一张：取消了或跑完了就发「finished」收尾，读不了的图记失败后往下走
void BatchRunner::runNext() {
    if (!m_bBusy) return;  // 20261031 ZJH 不在跑：什么都不做
    if (m_bCancel || m_nIndex >= m_vecEntries.size()) {  // 20261031 ZJH 被取消或已跑完最后一张：收尾
        m_bBusy = false;   // 20261031 ZJH 标为闲
        emit finished(m_vecResults, m_bCancel);          // 20261031 ZJH 交回全部结果与是否取消
        return;            // 20261031 ZJH 本批结束
    }
    const ImageSetEntry& entry = m_vecEntries[m_nIndex];  // 20261031 ZJH 这一张的条目
    QString strErr;        // 20261031 ZJH 读图失败的原因
    const abi::FramePtr pFrame = frameFromFile(entry, &strErr, m_strFrameCamera);  // 20261031 ZJH 读成一帧，相机名按调用方指定
    if (!pFrame) {         // 20261031 ZJH 读不了这张图
        // 20260915 ZJH 读不了的图记一条失败就往下走。用 singleShot(0) 而不是直接递归：几百张坏图会把栈递归几百层
        BatchItemResult r; r.entry = entry; r.strError = strErr;
        m_vecResults.push_back(r);  // 20261031 ZJH 记一条带原因的失败
        const int nIdx = m_nIndex++;  // 20261031 ZJH 记下这张的下标，再指向下一张
        emit itemDone(nIdx, r);       // 20261031 ZJH 报这一张的结果
        emit progress(static_cast<int>(m_vecResults.size()), static_cast<int>(m_vecEntries.size()));  // 20261031 ZJH 报进度
        QTimer::singleShot(0, this, &BatchRunner::runNext);  // 20261031 ZJH 下一轮事件循环再跑下一张
        return;                       // 20261031 ZJH 这次不派执行器
    }
    LocalRunRequest req;                 // 20261031 ZJH 这一张的试跑请求
    req.flow = m_flow; req.strStation = m_strStation; req.pFrame = pFrame;  // 20261031 ZJH 流程、工位与这一帧
    req.strStopAfter = m_strStopAfter;   // 20261027 ZJH A3：空 = 整条跑
    // 20260927 ZJH ③ P3：通信一律只拦截（来源 Auto、不给真通道），每张新建一份校验件
    req.comm = makeTrialPlan(TrialOrigin::Auto, m_fnTrialDryRun, nullptr, nullptr, false, false, QString());
    if (m_fnCalibrationOf) req.strCalibration = m_fnCalibrationOf(m_strStation);   // 20260927 ZJH ③ P4：本工位标定
    if (m_fnCalibrationFill) m_fnCalibrationFill(m_strStation, &req);               // 20261111 ZJH P4：各相机的标定
    m_runner.start(req);   // 完成 → onRunnerFinished（主线程）
}

// 20261031 ZJH 执行器交回一张的结果（主线程）：记下、报进度，再跑下一张
void BatchRunner::onRunnerFinished(const quartz::ui::LocalRunResult& result) {
    if (!m_bBusy || m_nIndex >= m_vecEntries.size()) return;   // 不是本批的（理论不会：执行器一次只有一个请求）
    if (m_fnItemHook) m_fnItemHook(m_nIndex, m_vecEntries[m_nIndex], result);   // 20261027 ZJH A3：结果包还在时交给调用方（本类不留帧）
    const BatchItemResult r = fromLocal(m_vecEntries[m_nIndex], result);        // 20261031 ZJH 转成批跑结果
    m_vecResults.push_back(r);  // 20261031 ZJH 记进本批结果，顺序同图
    const int nIdx = m_nIndex++;  // 20261031 ZJH 记下这张的下标，再指向下一张
    emit itemDone(nIdx, r);       // 20261031 ZJH 报这一张的结果
    emit progress(static_cast<int>(m_vecResults.size()), static_cast<int>(m_vecEntries.size()));  // 20261031 ZJH 报进度
    runNext();                    // 20261031 ZJH 跑下一张（或收尾）
}

}
