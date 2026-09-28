#pragma once
// 20260915 ZJH M3-T3（模拟运行 O-05）：对图集逐张跑当前方案。每张：读文件 → 包成 abi::Frame（不钉池块，HImage 自有内存）
// → LocalFlowRunner（工作线程）跑一轮 → 记结果 → 下一张。一次只在途一张：本地执行器本来就一次一个请求，也免得
// 一口气把几百张图读进内存。start() 异步（进度/单张/完成三条信号回主线程），runSync() 给测试与脚本。
// 结果只留显示包指针（检查项 + 节点简报），不留帧：对比表要的是判定与数值，不是像素；要看图双击那一行去设置窗口
#include "ImageSet.h"
#include "LocalFlowRunner.h"

#include <QObject>
#include <QString>
#include <QVector>
#include <memory>

namespace quartz::ui {

struct BatchItemResult {
    ImageSetEntry entry;
    bool    bRan = false;     // 假 = 读图失败或执行器报错（strError 说明），没有结论
    bool    bOk = false;      // 工位结果（判定口径，同 RecordView::bOk）
    QString strError;
    qint64  nUs = 0;          // 这一轮引擎耗时
    std::shared_ptr<const vision::DisplayPack> pDisplay;
};

struct BatchSummary {
    int nTotal = 0, nRan = 0, nOk = 0, nNg = 0, nFailed = 0;
    int nHinted = 0;      // 有原判定的张数
    int nMismatch = 0;    // 有原判定且与现判定不一致（"误判"）
};
BatchSummary batchSummaryOf(const QVector<BatchItemResult>& vecResults);   // 纯函数

class BatchRunner : public QObject {
    Q_OBJECT
public:
    explicit BatchRunner(const vision::ToolRegistry& registry, QObject* pParent = nullptr);

    bool busy() const { return m_bBusy; }
    QString station() const { return m_strStation; }   // 20260915 ZJH 最近一批是哪个工位的（finished 之后组合根算统计要用）
    // 20260915 ZJH 异步：忙则忽略并返回假。完成（含取消）发 finished
    bool start(const vision::Flow& flow, const QString& strStation, const QVector<ImageSetEntry>& vecEntries);
    void cancel();   // 当前这张跑完就停，finished 的 bCancelled 为真
    // 20260927 ZJH ③ P3：试跑校验件的取法（组合根注入）。图集批跑**一律只拦截、不真发**：几十张图连跑，每张都往 PLC 写一遍
    // 是事故；每张图新建一份校验件（从站的试跑映像不跨张沿用）。空 = 不注入（通信算子照旧报「未配置通信」）
    void setTrialDryRunProvider(TrialDryRunFn fn) { m_fnTrialDryRun = std::move(fn); }
    // 20260927 ZJH ③ P4：工位 → 标定文件（组合根注入，按当前方案查 StationDef::strCalibration）。批跑只拿到工位名，
    // 不认识方案；不注入时不带标定（像素转物理照旧报「没有标定」）
    void setCalibrationProvider(std::function<QString(const QString& strStation)> fn) { m_fnCalibrationOf = std::move(fn); }
    // 20260915 ZJH 同步（测试/脚本）：在调用线程上逐张 runSync，界面线程不要调
    QVector<BatchItemResult> runSync(const vision::Flow& flow, const QString& strStation, const QVector<ImageSetEntry>& vecEntries);
    // 20260915 ZJH 文件 → 帧：读不了返回空指针并写 pErr。HImage 自有内存（不钉相机池块）
    static abi::FramePtr frameFromFile(const ImageSetEntry& entry, QString* pErr);

signals:
    void itemDone(int nIndex, const quartz::ui::BatchItemResult& result);
    void progress(int nDone, int nTotal);
    void finished(const QVector<quartz::ui::BatchItemResult>& vecResults, bool bCancelled);

private:
    void runNext();
    void onRunnerFinished(const quartz::ui::LocalRunResult& result);
    static BatchItemResult fromLocal(const ImageSetEntry& entry, const LocalRunResult& res);

    LocalFlowRunner          m_runner;
    TrialDryRunFn            m_fnTrialDryRun;   // 20260927 ZJH ③ P3：见 setTrialDryRunProvider
    std::function<QString(const QString&)> m_fnCalibrationOf;   // 20260927 ZJH ③ P4：见 setCalibrationProvider
    vision::Flow             m_flow;
    QString                  m_strStation;
    QVector<ImageSetEntry>   m_vecEntries;
    QVector<BatchItemResult> m_vecResults;
    int                      m_nIndex = 0;
    bool                     m_bBusy = false;
    bool                     m_bCancel = false;
};

}

Q_DECLARE_METATYPE(quartz::ui::BatchItemResult)
