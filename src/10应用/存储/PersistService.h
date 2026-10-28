#pragma once
// 20260927 ZJH ① 结果落库与按条件存图：落盘出口本体（IRunPersist 的实现，设计 docs/superpowers/specs/2026-09-27-quartz-result-storage-design.md + 修订 v2）。
//
// 持有三条线程：写图（ImageWriter）、写库（RecordStore）、清盘（DiskJanitor）。组合根（main / 无头）建、起、停；
// 装配器只拿 IRunPersist 指针。**起停顺序**（评审 v2 R15）：起 = 写库 → 清盘 → 写图；停 = 写图 → 清盘 → 写库——
// 写图与清盘都往写库里报东西（图写失败 / 删了哪些图），生产者先停、消费者后停，最后一批回报才不会被拒。
//
// 工位线程上的 onRecord 只做：取配置快照 → 定来源 → 定这张图的命运（策略 / 闸门 / 取在途令牌）→ **先插行（带最终图状态）**
// → 再交写图（被拒才补一条状态回报）。行先于图入队，写图线程的任何回报在写库队列里都排在该行之后（评审 v2 R11）。
//
// 数据根独占（评审 v2 R22）：start() 对 <数据根>/.quartz_data.lock 取 QLockFile，拿不到就整个不落盘并在状态里说清原因——
// 同机主从、开了两个程序要各配各的根，否则两个清盘各按各的账删对方的图、写库互相 BUSY。
#include "DiskJanitor.h"
#include "IRunPersist.h"
#include "ImageWriter.h"
#include "PersistStatus.h"
#include "RecordStore.h"
#include "StorageConfig.h"
#include <QHash>
#include <QLockFile>
#include <QMutex>
#include <QSet>
#include <QString>
#include <atomic>
#include <memory>

namespace quartz::app {

class PersistService : public IRunPersist {
public:
    // 20260927 ZJH strAppRoot = Paths::root()（评审 v2 R23：数据根从它派生，用例改根即隔离）；
    // bConfigTrusted = 配置文件读得好好的、没有警告（否则清盘只关闸、不删）
    PersistService(const vision::StorageConfig& cfg, bool bConfigTrusted, const QString& strAppRoot);
    ~PersistService() override;
    PersistService(const PersistService&) = delete;
    PersistService& operator=(const PersistService&) = delete;

    // 20260927 ZJH 起：解析并校验数据根、取独占锁、按「写库 → 清盘 → 写图」起三条线程。返回 false 表示本进程不落盘
    // （原因在 status().strInactiveWhy），**不是**程序起不来——检测照常跑
    bool start();
    void stop();   // 写图 → 清盘 → 写库；幂等；析构自动调用
    // 20260927 ZJH 现改现生效（数据根除外，要重启）：存图策略、写库开关与保留天数、清盘策略、总开关
    void applyConfig(const vision::StorageConfig& cfg, bool bConfigTrusted);
    bool configTrusted() const;   // 20261024 ZJH P2-a5：此刻的配置可不可信（工位改名搬存图覆盖项时原样交回 applyConfig）
    vision::StorageConfig config() const;
    vision::PersistStatus status() const;
    // 20260927 ZJH 人工确认日期无误，恢复按天清理（对话框按钮）
    void resumeRetention();
    // 20260927 ZJH ① 评审 v2（R19）：按新配置，下一轮清理预计删什么（一句人话；对话框二次确认用）
    QString previewCleanup(const vision::StorageConfig& cfg) const;
    // 20260927 ZJH 记录库的位置（导出 CSV 用）；没起来时为空
    QString dbPath() const;

    // ---- IRunPersist ----
    void beginAssembly(const QString& strRecipe) override;
    void noteStation(const QString& strStation, bool bFileSource, const QStringList& lstCameras) override;
    void noteCamera(const QString& strCamera, bool bSimulated) override;
    int  inFlightReserve() const override;
    void onRecord(const vision::RunRecord& rec) override;

    // 20260927 ZJH 装配时等写图队列清空的上限（用例调短）
    void setQuiesceTimeoutMs(int nMs) { m_nQuiesceMs = nMs; }

private:
    struct StationInfo {
        bool        bFileSource = false;
        QStringList lstCameras;
    };
    void onRecordImpl(const vision::RunRecord& rec);
    std::shared_ptr<std::atomic<int>> inFlightCell(const QString& strKey);
    std::shared_ptr<void> acquireToken(const QString& strKey, int nLimit);
    static JanitorPolicy janitorPolicyOf(const vision::StorageConfig& cfg, bool bTrusted);

    // 20260927 ZJH 配置快照：onRecord 在工位线程上锁内拷一份 shared_ptr，改配置时整份换
    mutable QMutex                                  m_cfgMutex;
    std::shared_ptr<const vision::StorageConfig>    m_pCfg;
    bool                                            m_bConfigTrusted = true;
    QString                                         m_strAppRoot;
    QString                                         m_strDataRoot;      // start() 时解析定下，之后不变
    // 20260927 ZJH 装配期写、工位线程读（装配时工位全停；仍用锁，护住「装配器没按约定先停工位」的情形）
    mutable QMutex                                  m_asmMutex;
    QString                                         m_strRecipe;
    QHash<QString, StationInfo>                     m_mapStations;
    QSet<QString>                                   m_setSimCameras;
    int                                             m_nAssembledK = 0;  // 装配时预留进池块的 K（有效上限取它与当前配置的小者）
    // 20260927 ZJH 抽样计数：工位 → 计数器（同一工位同时只有一条线程在跑；原子只是为了换型前后两条线程交接时的可见性）
    QHash<QString, std::shared_ptr<std::atomic<quint64>>> m_mapSampleCounters;
    // 20260927 ZJH 在途计数：键（相机名，或 station:<工位名>）→ 计数格。只增不删（评审 v2 R7）：令牌的删除器捕获计数格，
    // 装配时删格子就是野指针
    mutable QMutex                                  m_cellMutex;
    QHash<QString, std::shared_ptr<std::atomic<int>>> m_mapCells;
    std::shared_ptr<std::atomic<int>>               m_pInFlightTotal = std::make_shared<std::atomic<int>>(0);
    int                                             m_nQuiesceMs = 5000;
    // 20260927 ZJH 计数（工位线程与写图线程写，界面线程读）
    std::atomic<quint64>                            m_nImagesQueued{0}, m_nImagesWritten{0}, m_nImagesFailed{0},
                                                    m_nImagesRejected{0}, m_nImagesGated{0}, m_nRowsSubmitted{0}, m_nRowsRejected{0};
    mutable QMutex                                  m_statMutex;
    QString                                         m_strLastImageError;
    QString                                         m_strToday;
    quint64                                         m_nTodayRows = 0, m_nTodayImages = 0;
    // 20260927 ZJH 状态。m_bActive 是原子：start / stop 在控制线程写，onRecord 在工位线程读
    std::atomic<bool>                               m_bActive{false};
    QString                                         m_strInactiveWhy;
    std::unique_ptr<QLockFile>                      m_pLock;
    // 20260927 ZJH 三条线程。**声明顺序 = 析构逆序**：写图最后声明、最先析构（它的回报要进清盘与写库），写库最先声明、最后析构。
    // stop() 也按同一顺序显式停，这里只是兜底
    std::unique_ptr<RecordStore>                    m_pStore;
    std::unique_ptr<DiskJanitor>                    m_pJanitor;
    std::unique_ptr<vision::ImageWriter>            m_pWriter;
};

}
