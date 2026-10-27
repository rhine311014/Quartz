// 20260915 ZJH M3-T3：图集批跑（见 BatchRunner.h 头注）
#include "BatchRunner.h"
#include "Clock.h"

#include <HalconCpp.h>
#include <QTimer>

namespace quartz::ui {

BatchSummary batchSummaryOf(const QVector<BatchItemResult>& vecResults) {
    BatchSummary s;
    s.nTotal = static_cast<int>(vecResults.size());
    for (const BatchItemResult& r : vecResults) {
        if (!r.bRan) { ++s.nFailed; continue; }
        ++s.nRan;
        if (r.bOk) ++s.nOk; else ++s.nNg;
        if (r.entry.nHint >= 0) {
            ++s.nHinted;
            if ((r.entry.nHint == 1) != r.bOk) ++s.nMismatch;
        }
    }
    return s;
}

BatchRunner::BatchRunner(const vision::ToolRegistry& registry, QObject* pParent)
    : QObject(pParent), m_runner(registry) {
    qRegisterMetaType<quartz::ui::BatchItemResult>("quartz::ui::BatchItemResult");
    qRegisterMetaType<QVector<quartz::ui::BatchItemResult>>("QVector<quartz::ui::BatchItemResult>");
    connect(&m_runner, &LocalFlowRunner::finished, this, &BatchRunner::onRunnerFinished);
}

abi::FramePtr BatchRunner::frameFromFile(const ImageSetEntry& entry, QString* pErr, const QString& strCamera) {
    try {
        auto pFrame = std::make_shared<abi::Frame>();
        pFrame->hoImage.ReadImage(entry.strPath.toStdString().c_str());   // 认本地窄字符串路径；读不了抛 HException
        pFrame->nTsUs = foundation::nowUs();
        pFrame->nPartNo = entry.nPartNo;
        pFrame->strCamera = strCamera.isEmpty() ? QStringLiteral("图集") : strCamera;   // 20260930 ZJH P6f：帧来源名（取帧缓存的键）（i18n: skip）；20261027 ZJH 调用方可指定
        pFrame->source = abi::TriggerSource::Software;
        return pFrame;
    } catch (HalconCpp::HException& e) {
        if (pErr) *pErr = tr("读图失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text()));
        return {};
    }
}

BatchItemResult BatchRunner::fromLocal(const ImageSetEntry& entry, const LocalRunResult& res) {
    BatchItemResult r;
    r.entry = entry;
    r.bRan = res.bOk;
    r.strError = res.strError;
    r.bOk = res.bOk && res.view.bOk;
    r.nUs = res.nTotalUs;
    r.pDisplay = res.view.pDisplay;
    return r;
}

QVector<BatchItemResult> BatchRunner::runSync(const vision::Flow& flow, const QString& strStation, const QVector<ImageSetEntry>& vecEntries) {
    QVector<BatchItemResult> out;
    for (const ImageSetEntry& entry : vecEntries) {
        QString strErr;
        const abi::FramePtr pFrame = frameFromFile(entry, &strErr, m_strFrameCamera);
        if (!pFrame) { BatchItemResult r; r.entry = entry; r.strError = strErr; out.push_back(r); continue; }
        LocalRunRequest req;
        req.flow = flow; req.strStation = strStation; req.pFrame = pFrame;
        req.strStopAfter = m_strStopAfter;   // 20261027 ZJH A3：空 = 整条跑
        // 20260927 ZJH ③ P3：通信一律只拦截（来源 Auto、不给真通道），每张新建一份校验件
        req.comm = makeTrialPlan(TrialOrigin::Auto, m_fnTrialDryRun, nullptr, nullptr, false, false, QString());
        if (m_fnCalibrationOf) req.strCalibration = m_fnCalibrationOf(strStation);   // 20260927 ZJH ③ P4：本工位标定
        const LocalRunResult res = m_runner.runSync(req);
        if (m_fnItemHook) m_fnItemHook(static_cast<int>(out.size()), entry, res);   // 20261027 ZJH A3：结果包还在时交给调用方
        out.push_back(fromLocal(entry, res));
    }
    return out;
}

bool BatchRunner::start(const vision::Flow& flow, const QString& strStation, const QVector<ImageSetEntry>& vecEntries) {
    if (m_bBusy || m_runner.busy()) return false;
    m_flow = flow;
    m_strStation = strStation;
    m_vecEntries = vecEntries;
    m_vecResults.clear();
    m_vecResults.reserve(vecEntries.size());
    m_nIndex = 0;
    m_bBusy = true;
    m_bCancel = false;
    emit progress(0, static_cast<int>(vecEntries.size()));
    runNext();
    return true;
}

void BatchRunner::cancel() {
    if (m_bBusy) m_bCancel = true;   // 当前这张跑完在 onRunnerFinished/runNext 里收尾
}

void BatchRunner::runNext() {
    if (!m_bBusy) return;
    if (m_bCancel || m_nIndex >= m_vecEntries.size()) {
        m_bBusy = false;
        emit finished(m_vecResults, m_bCancel);
        return;
    }
    const ImageSetEntry& entry = m_vecEntries[m_nIndex];
    QString strErr;
    const abi::FramePtr pFrame = frameFromFile(entry, &strErr, m_strFrameCamera);
    if (!pFrame) {
        // 20260915 ZJH 读不了的图记一条失败就往下走。用 singleShot(0) 而不是直接递归：几百张坏图会把栈递归几百层
        BatchItemResult r; r.entry = entry; r.strError = strErr;
        m_vecResults.push_back(r);
        const int nIdx = m_nIndex++;
        emit itemDone(nIdx, r);
        emit progress(static_cast<int>(m_vecResults.size()), static_cast<int>(m_vecEntries.size()));
        QTimer::singleShot(0, this, &BatchRunner::runNext);
        return;
    }
    LocalRunRequest req;
    req.flow = m_flow; req.strStation = m_strStation; req.pFrame = pFrame;
    req.strStopAfter = m_strStopAfter;   // 20261027 ZJH A3：空 = 整条跑
    // 20260927 ZJH ③ P3：通信一律只拦截（来源 Auto、不给真通道），每张新建一份校验件
    req.comm = makeTrialPlan(TrialOrigin::Auto, m_fnTrialDryRun, nullptr, nullptr, false, false, QString());
    if (m_fnCalibrationOf) req.strCalibration = m_fnCalibrationOf(m_strStation);   // 20260927 ZJH ③ P4：本工位标定
    m_runner.start(req);   // 完成 → onRunnerFinished（主线程）
}

void BatchRunner::onRunnerFinished(const quartz::ui::LocalRunResult& result) {
    if (!m_bBusy || m_nIndex >= m_vecEntries.size()) return;   // 不是本批的（理论不会：执行器一次只有一个请求）
    if (m_fnItemHook) m_fnItemHook(m_nIndex, m_vecEntries[m_nIndex], result);   // 20261027 ZJH A3：结果包还在时交给调用方（本类不留帧）
    const BatchItemResult r = fromLocal(m_vecEntries[m_nIndex], result);
    m_vecResults.push_back(r);
    const int nIdx = m_nIndex++;
    emit itemDone(nIdx, r);
    emit progress(static_cast<int>(m_vecResults.size()), static_cast<int>(m_vecEntries.size()));
    runNext();
}

}
