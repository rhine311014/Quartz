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

// 20261031 ZJH 图集里一张图的批跑结果
struct BatchItemResult {
    ImageSetEntry entry;      // 20261031 ZJH 这张图的条目（路径、原判定、件号）
    bool    bRan = false;     // 假 = 读图失败或执行器报错（strError 说明），没有结论
    bool    bOk = false;      // 工位结果（判定口径，同 RecordView::bOk）
    QString strError;         // 20261031 ZJH 没跑成时的原因
    qint64  nUs = 0;          // 这一轮引擎耗时
    std::shared_ptr<const vision::DisplayPack> pDisplay;  // 20261031 ZJH 显示包（检查项与节点简报），不留帧
};

// 20261031 ZJH 一批的汇总计数
struct BatchSummary {
    int nTotal = 0, nRan = 0, nOk = 0, nNg = 0, nFailed = 0;  // 20261031 ZJH 总张数、跑成、OK、NG、没跑成
    int nHinted = 0;      // 有原判定的张数
    int nMismatch = 0;    // 有原判定且与现判定不一致（"误判"）
};
BatchSummary batchSummaryOf(const QVector<BatchItemResult>& vecResults);   // 纯函数

// 20261031 ZJH 图集批跑器：一张接一张交本地执行器跑当前流程，进度与结果经信号回主线程
class BatchRunner : public QObject {
    Q_OBJECT
public:
    explicit BatchRunner(const vision::ToolRegistry& registry, QObject* pParent = nullptr);  // 20261031 ZJH registry 交给自持的本地执行器

    bool busy() const { return m_bBusy; }              // 20261031 ZJH 有一批正在跑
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
    // 20261111 ZJH P4：工位 → 各相机的标定（组合根注入，抄进请求：主相机 + 其余相机 + 相机名 / 数）。给了就在 provider 之后调、盖掉它写的标定字段；不给 = 只有 provider 那一份
    void setCalibrationFiller(std::function<void(const QString& strStation, LocalRunRequest* pReq)> fn) { m_fnCalibrationFill = std::move(fn); }
    // 20261027 ZJH A3（评审 I3 / I6）：每张跑完、结果包还在时回调一次（主线程；runSync 在调用线程），给要用这一轮像素的调用方——
    // 样本库「从生产里挑」在这里当场裁图落盘，本类不留帧（m_vecResults 只有判定与数值，几十张 20 MP 不常驻）。读图失败的那张不回调。
    // 空 = 不回调。下一次 start 前可以换
    using ItemHook = std::function<void(int nIndex, const ImageSetEntry& entry, const LocalRunResult& result)>;
    void setItemHook(ItemHook fn) { m_fnItemHook = std::move(fn); }  // 20261031 ZJH 接每张跑完的回调，空表示不回调
    // 20261027 ZJH A3（评审 I6）：每张只「运行到此」这个节点（它与它的上游）；空 = 整条跑（缺省，图集批跑照旧）
    void setStopAfter(const QString& strNode) { m_strStopAfter = strNode; }
    // 20261027 ZJH A3 评审二：读进来的帧记成哪台相机（多相机工位的图像源按「相机」挑帧，记成「图集」它一张都认不出）；空 = 照旧「图集」
    void setFrameCamera(const QString& strCamera) { m_strFrameCamera = strCamera; }
    // 20260915 ZJH 同步（测试/脚本）：在调用线程上逐张 runSync，界面线程不要调
    QVector<BatchItemResult> runSync(const vision::Flow& flow, const QString& strStation, const QVector<ImageSetEntry>& vecEntries);
    // 20260915 ZJH 文件 → 帧：读不了返回空指针并写 pErr。HImage 自有内存（不钉相机池块）。20261027 ZJH strCamera 空 = 帧来源名记「图集」
    static abi::FramePtr frameFromFile(const ImageSetEntry& entry, QString* pErr, const QString& strCamera = QString());

signals:
    void itemDone(int nIndex, const quartz::ui::BatchItemResult& result);  // 20261031 ZJH 一张跑完（含读图失败），nIndex 是它在本批里的下标
    void progress(int nDone, int nTotal);  // 20261031 ZJH 进度：已完成几张、共几张
    void finished(const QVector<quartz::ui::BatchItemResult>& vecResults, bool bCancelled);  // 20261031 ZJH 整批跑完或被取消，带全部结果

private:
    void runNext();  // 20261031 ZJH 跑下一张，跑完或取消就收尾
    void onRunnerFinished(const quartz::ui::LocalRunResult& result);  // 20261031 ZJH 执行器交回一张的结果（主线程）
    static BatchItemResult fromLocal(const ImageSetEntry& entry, const LocalRunResult& res);  // 20261031 ZJH 执行器结果转成批跑结果

    LocalFlowRunner          m_runner;          // 20261031 ZJH 自持的本地执行器（一次只在途一张）
    TrialDryRunFn            m_fnTrialDryRun;   // 20260927 ZJH ③ P3：见 setTrialDryRunProvider
    std::function<QString(const QString&)> m_fnCalibrationOf;   // 20260927 ZJH ③ P4：见 setCalibrationProvider
    std::function<void(const QString& strStation, LocalRunRequest* pReq)> m_fnCalibrationFill;   // 20261111 ZJH P4：各相机标定的填充器
    ItemHook                 m_fnItemHook;      // 20261027 ZJH A3：见 setItemHook
    QString                  m_strStopAfter;    // 20261027 ZJH A3：见 setStopAfter
    QString                  m_strFrameCamera;  // 20261027 ZJH A3 评审二：见 setFrameCamera
    vision::Flow             m_flow;            // 20261031 ZJH 这一批要跑的流程快照
    QString                  m_strStation;      // 20261031 ZJH 这一批是哪个工位
    QVector<ImageSetEntry>   m_vecEntries;      // 20261031 ZJH 这一批的图
    QVector<BatchItemResult> m_vecResults;      // 20261031 ZJH 已跑完的结果，顺序同图
    int                      m_nIndex = 0;      // 20261031 ZJH 下一张（或正在跑那张）的下标
    bool                     m_bBusy = false;   // 20261031 ZJH 有一批在跑
    bool                     m_bCancel = false;  // 20261031 ZJH 已请求取消，当前这张跑完就停
};

}

Q_DECLARE_METATYPE(quartz::ui::BatchItemResult)  // 20261031 ZJH 让 BatchItemResult 能装进排队信号
