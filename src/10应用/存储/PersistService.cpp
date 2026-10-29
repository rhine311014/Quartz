#include "PersistService.h"
#include <QCoreApplication>   // 20260930 ZJH P6f：界面文字的翻译
#include "Logger.h"
#include "PersistPolicy.h"
#include "ResponsiveWait.h"   // 20261029 ZJH 审核 A6-4：装配前等写图队列清空的纯等待离开界面线程
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QThread>
#include <algorithm>

namespace quartz::app {

// 20260930 ZJH P6f：底栏「存图」格那一句按界面语言——vision::imageSaveModeLabel 给的是中文原文（它还进存储设置的审计摘要与日志，留中文）。
// 这里只给 lupdate 登记这五句，状态快照里按原文取译文
[[maybe_unused]] static const char* const kImageModeLabels[] = {
    QT_TRANSLATE_NOOP("quartz::app::PersistService", "不存图"), QT_TRANSLATE_NOOP("quartz::app::PersistService", "全部存"),
    QT_TRANSLATE_NOOP("quartz::app::PersistService", "只存 NG"), QT_TRANSLATE_NOOP("quartz::app::PersistService", "只存 OK"),
    QT_TRANSLATE_NOOP("quartz::app::PersistService", "抽样")};

namespace {

constexpr qint64 kGiB = 1024LL * 1024 * 1024;

// 20260927 ZJH 触发来源 → 库里 trig 列的写法
QString triggerName(abi::TriggerSource s) {
    switch (s) {
    case abi::TriggerSource::Continuous: return QStringLiteral("continuous");
    case abi::TriggerSource::Hardware:   return QStringLiteral("hardware");
    case abi::TriggerSource::Software:   return QStringLiteral("software");
    case abi::TriggerSource::Comm:       return QStringLiteral("comm");
    }
    return QString();
}

}

PersistService::PersistService(const vision::StorageConfig& cfg, bool bConfigTrusted, const QString& strAppRoot)
    : m_pCfg(std::make_shared<const vision::StorageConfig>(cfg)), m_bConfigTrusted(bConfigTrusted), m_strAppRoot(strAppRoot) {}

PersistService::~PersistService() { stop(); }

JanitorPolicy PersistService::janitorPolicyOf(const vision::StorageConfig& cfg, bool bTrusted) {
    JanitorPolicy p;
    p.nMaxBytes = cfg.disk.dMaxGB > 0 ? static_cast<qint64>(cfg.disk.dMaxGB * static_cast<double>(kGiB)) : 0;
    p.nMinFreeBytes = cfg.disk.dMinFreeGB > 0 ? static_cast<qint64>(cfg.disk.dMinFreeGB * static_cast<double>(kGiB)) : 0;
    p.nOkDays = cfg.disk.nOkDays;
    p.nNgDays = cfg.disk.nNgDays;
    p.nNgKeepMinDays = cfg.disk.nNgKeepMinDays;
    p.bRoll = cfg.disk.whenFull == vision::DiskFullAction::Roll;
    p.bTrusted = bTrusted;
    return p;
}

bool PersistService::start() {
    if (m_bActive) return true;
    vision::StorageConfig cfg;
    bool bTrusted = true;
    {
        QMutexLocker locker(&m_cfgMutex);
        cfg = *m_pCfg;
        bTrusted = m_bConfigTrusted;
    }
    // 20260927 ZJH 数据根：只在启动时定一次（评审 v2 R23：从 Paths::root() 派生——用例改根即隔离，绝不往 build/Debug 下写）
    m_strDataRoot = cfg.resolvedDataRoot(m_strAppRoot);
    QString strErr;
    if (!vision::StorageConfig::validateDataRoot(m_strDataRoot, &strErr)) {
        m_strInactiveWhy = strErr;
        QZ_LOGE("Persist", QStringLiteral("不落盘：%1").arg(strErr));
        return false;
    }
    if (!QDir().mkpath(m_strDataRoot)) {
        m_strInactiveWhy = QCoreApplication::translate("quartz::app::PersistService", "数据根目录建不出来：%1").arg(m_strDataRoot);
        QZ_LOGE("Persist", QStringLiteral("不落盘：%1").arg(m_strInactiveWhy));
        return false;
    }
    // 20260927 ZJH 独占（评审 v2 R22）。陈旧锁时间设 0：本进程要一直持着锁跑几个月，按文件年龄判陈旧的话，
    // 另一个进程 30 s 后就会把它当成崩溃留下的锁删掉；设 0 之后只在持锁进程已经不在时才算陈旧
    m_pLock = std::make_unique<QLockFile>(m_strDataRoot + QStringLiteral("/.quartz_data.lock"));
    m_pLock->setStaleLockTime(0);
    if (!m_pLock->tryLock(0)) {
        qint64 nPid = 0;
        QString strHost, strApp;
        m_pLock->getLockInfo(&nPid, &strHost, &strApp);
        m_strInactiveWhy = QCoreApplication::translate("quartz::app::PersistService", "数据根目录 %1 已被另一个进程占用（%2，PID %3）——同一台机上开了两个程序时要各配各的数据根")
                               .arg(m_strDataRoot, strApp).arg(nPid);
        QZ_LOGE("Persist", QStringLiteral("不落盘：%1").arg(m_strInactiveWhy));
        m_pLock.reset();
        return false;
    }
    // 20260927 ZJH 起：写库 → 清盘 → 写图（回报的消费者先起）。写库与清盘互相要对方：写库的修剪要问清盘核过的「今天」
    // （时钟前跳暂停时一起停），清盘删了图要告诉写库。写库先建，用一个原子格子晚一步拿到清盘的指针——拿到之前
    // 修剪看到无效日期、只是晚一轮，不会错删
    auto pJanHolder = std::make_shared<std::atomic<DiskJanitor*>>(nullptr);
    RecordStore::Config rc;
    rc.strDbPath = m_strDataRoot + QStringLiteral("/db/records.sqlite");
    rc.nRecordDays = cfg.nRecordDays;
    rc.fnToday = [pJanHolder] {
        DiskJanitor* p = pJanHolder->load();
        return p ? p->retentionToday() : QDate();
    };
    m_pStore = std::make_unique<RecordStore>(rc);
    m_pStore->start();
    RecordStore* pStore = m_pStore.get();
    DiskJanitor::Config jc;
    jc.strDataRoot = m_strDataRoot;
    // 20260927 ZJH 清盘删了哪些图 → 写库把那些行标成「已清理」（清盘线程上调；走写库的预留格）。
    // 裸指针安全：成员声明顺序保证写库比清盘后析构，stop() 也是先停清盘、后停写库
    jc.fnPurged = [pStore](const QStringList& lst) { pStore->submit(RecordOp::purge(lst)); };
    m_pJanitor = std::make_unique<DiskJanitor>(jc);
    pJanHolder->store(m_pJanitor.get());
    m_pJanitor->setPolicy(janitorPolicyOf(cfg, bTrusted));
    m_pJanitor->start();
    vision::ImageWriter::Config wc;
    wc.nCapacity = 64;   // 20260927 ZJH 固定一个宽裕的上限：真正限流的是每相机的在途令牌（评审 v2 R7/线程 8）
    m_pWriter = std::make_unique<vision::ImageWriter>(wc);
    m_pWriter->start();
    m_bActive = true;
    m_strInactiveWhy.clear();
    QZ_LOGI("Persist", QStringLiteral("落盘出口已起：数据根 %1；%2").arg(m_strDataRoot, cfg.summary()));
    return true;
}

void PersistService::stop() {
    // 20260927 ZJH 停：写图 → 清盘 → 写库（生产者先停、消费者后停，最后一批回报才不会被拒，评审 v2 R15）
    if (m_pWriter) m_pWriter->stop();
    if (m_pJanitor) m_pJanitor->stop();
    if (m_pStore) m_pStore->stop();
    m_bActive = false;
    if (m_pLock) {
        m_pLock->unlock();
        m_pLock.reset();
    }
}

bool PersistService::configTrusted() const {
    QMutexLocker locker(&m_cfgMutex);   // 20261024 ZJH 与 applyConfig 同一把锁
    return m_bConfigTrusted;
}

void PersistService::applyConfig(const vision::StorageConfig& cfg, bool bConfigTrusted) {
    {
        QMutexLocker locker(&m_cfgMutex);
        m_pCfg = std::make_shared<const vision::StorageConfig>(cfg);
        m_bConfigTrusted = bConfigTrusted;
    }
    if (m_pJanitor) m_pJanitor->setPolicy(janitorPolicyOf(cfg, bConfigTrusted));
    if (m_pStore) m_pStore->setRecordDays(cfg.nRecordDays);
    QZ_LOGI("Persist", QStringLiteral("落盘设置已更新：%1").arg(cfg.summary()));
}

vision::StorageConfig PersistService::config() const {
    QMutexLocker locker(&m_cfgMutex);
    return *m_pCfg;
}

void PersistService::resumeRetention() {
    if (m_pJanitor) m_pJanitor->resumeRetention();
}

QString PersistService::previewCleanup(const vision::StorageConfig& cfg) const {
    if (!m_pJanitor) return QCoreApplication::translate("quartz::app::PersistService", "出口没有起来，估不了");
    bool bTrusted = true;
    {
        QMutexLocker locker(&m_cfgMutex);
        bTrusted = m_bConfigTrusted;
    }
    const CleanupPreview pv = m_pJanitor->previewCleanup(janitorPolicyOf(cfg, bTrusted));
    if (pv.nFiles == 0) return QCoreApplication::translate("quartz::app::PersistService", "按现在的占用，不会多删");
    const QString strDays = pv.lstDays.size() <= 3 ? pv.lstDays.join(QCoreApplication::translate("quartz::app::PersistService", "、"))
                                                    : QCoreApplication::translate("quartz::app::PersistService", "%1 至 %2 共 %3 天").arg(pv.lstDays.first(), pv.lstDays.last()).arg(pv.lstDays.size());
    return QCoreApplication::translate("quartz::app::PersistService", "删 %1 张图（约 %2 MB），其中 NG %3 张；涉及 %4")
        .arg(pv.nFiles).arg(pv.nBytes / 1048576).arg(pv.nNgFiles).arg(strDays);
}

QString PersistService::dbPath() const {
    return m_strDataRoot.isEmpty() ? QString() : m_strDataRoot + QStringLiteral("/db/records.sqlite");
}

void PersistService::beginAssembly(const QString& strRecipe) {
    // 20260927 ZJH 等写图队列清空（评审 v2 R9）：工位已停，不会再有新图；在途令牌全还回来 = 队列里没有旧相机的帧了
    // 20261029 ZJH 审核 A6-4（HC13 设计 R2-4「停线 / 装配里的纯等待离开界面线程」）：这段只读一个原子量的纯等待包进 ResponsiveWait——
    // 20261029 ZJH 界面模式下放临时线程、界面线程局部循环里照常重画与走定时器（原来在界面线程上 msleep 轮询最长 m_nQuiesceMs = 5 s，窗口「未响应」）；
    // 20261029 ZJH 无头、用例、工作线程上就地等，与原来逐字相同。改登记表的那几行（下面）留在调用线程
    const std::shared_ptr<std::atomic<int>> pInFlight = m_pInFlightTotal;   // 20261029 ZJH 在途总数（按值带进临时线程，不碰 this 的别的成员）
    const int nQuiesceMs = m_nQuiesceMs;                                    // 20261029 ZJH 最长等多久
    foundation::ResponsiveWait::run([pInFlight, nQuiesceMs] {
        QElapsedTimer t;   // 20260927 ZJH 计时
        t.start();
        while (pInFlight->load() > 0 && t.elapsed() < nQuiesceMs) QThread::msleep(10);   // 20260927 ZJH 每 10 ms 看一次在途还剩多少
    });
    if (m_pInFlightTotal->load() > 0) {
        QZ_LOGW("Persist", QStringLiteral("装配前等写图队列清空超时（%1 ms，还有 %2 张在写）：旧相机的池会晚一点放掉")
                               .arg(m_nQuiesceMs).arg(m_pInFlightTotal->load()));
    }
    int nK = 0;
    {
        QMutexLocker locker(&m_cfgMutex);
        nK = m_pCfg->nInFlightPerCamera;
    }
    QMutexLocker locker(&m_asmMutex);
    m_strRecipe = strRecipe;
    m_mapStations.clear();
    m_setSimCameras.clear();
    m_nAssembledK = nK;
}

void PersistService::noteStation(const QString& strStation, bool bFileSource, const QStringList& lstCameras) {
    QMutexLocker locker(&m_asmMutex);
    m_mapStations.insert(strStation, StationInfo{bFileSource, lstCameras});
    if (!m_mapSampleCounters.contains(strStation)) m_mapSampleCounters.insert(strStation, std::make_shared<std::atomic<quint64>>(0));
}

void PersistService::noteCamera(const QString& strCamera, bool bSimulated) {
    QMutexLocker locker(&m_asmMutex);
    if (bSimulated) m_setSimCameras.insert(strCamera);
}

int PersistService::inFlightReserve() const {
    QMutexLocker locker(&m_cfgMutex);
    return m_pCfg->nInFlightPerCamera;
}

std::shared_ptr<std::atomic<int>> PersistService::inFlightCell(const QString& strKey) {
    QMutexLocker locker(&m_cellMutex);
    auto it = m_mapCells.find(strKey);
    if (it != m_mapCells.end()) return it.value();
    auto pCell = std::make_shared<std::atomic<int>>(0);
    m_mapCells.insert(strKey, pCell);
    return pCell;
}

std::shared_ptr<void> PersistService::acquireToken(const QString& strKey, int nLimit) {
    if (nLimit <= 0) return nullptr;
    std::shared_ptr<std::atomic<int>> pCell = inFlightCell(strKey);
    // 20260927 ZJH 比较交换：取号与判断上限一步完成（评审线程 10：先 ++ 再构造令牌之间若抛异常，这一格就永远漏了）
    int n = pCell->load();
    do {
        if (n >= nLimit) return nullptr;
    } while (!pCell->compare_exchange_weak(n, n + 1));
    std::shared_ptr<std::atomic<int>> pTotal = m_pInFlightTotal;
    ++*pTotal;
    // 20260927 ZJH 删除器只做两次原子减、不拿锁：它会在写图线程上、甚至在 AsyncSink 的锁外逐条析构时被调。
    // 存的指针**必须非空**：shared_ptr 的布尔判断看的是存的指针、不是有没有控制块——(nullptr, 删除器) 构出来的令牌判空为真，
    // 调用方 if (!pToken) 会当成「没取到」（踩过：所有图都记成被拒、令牌当场析构）。存计数格的地址，删除器里不用它
    return std::shared_ptr<void>(pCell.get(), [pCell, pTotal](void*) {
        --*pCell;
        --*pTotal;
    });
}

void PersistService::onRecord(const vision::RunRecord& rec) {
    // 20260927 ZJH 工位线程上**绝不抛**：HException 不是 std::exception，只能 catch(...)（评审线程 10）
    try {
        onRecordImpl(rec);
    } catch (const std::exception& e) {
        QZ_LOGE("Persist", QStringLiteral("落盘出口处理 %1 的记录时抛异常：%2").arg(rec.strStation, QString::fromUtf8(e.what())));
    } catch (...) {
        QZ_LOGE("Persist", QStringLiteral("落盘出口处理 %1 的记录时抛异常").arg(rec.strStation));
    }
}

void PersistService::onRecordImpl(const vision::RunRecord& rec) {
    if (!m_bActive) return;
    std::shared_ptr<const vision::StorageConfig> pCfg;
    {
        QMutexLocker locker(&m_cfgMutex);
        pCfg = m_pCfg;
    }
    const vision::StorageConfig& cfg = *pCfg;
    if (!cfg.bEnabled) return;

    // ---- 来源：相机 / 模拟 / 文件（评审 v2 R1）----
    StationInfo si;
    QString strRecipe;
    int nAssembledK = 0;
    bool bCamSim = false;
    std::shared_ptr<std::atomic<quint64>> pCounter;
    {
        QMutexLocker locker(&m_asmMutex);
        si = m_mapStations.value(rec.strStation);
        strRecipe = m_strRecipe;
        nAssembledK = m_nAssembledK;
        if (rec.pFrame) {
            bCamSim = m_setSimCameras.contains(rec.pFrame->strCamera);
        } else {
            // 20260927 ZJH 超时记录没有帧：按工位消费的相机定——全是模拟才算模拟
            bCamSim = !si.lstCameras.isEmpty();
            for (const QString& strCam : si.lstCameras) {
                if (!m_setSimCameras.contains(strCam)) bCamSim = false;
            }
        }
        pCounter = m_mapSampleCounters.value(rec.strStation);
    }
    const QString strOrigin = si.bFileSource ? QStringLiteral("file") : (bCamSim ? QStringLiteral("sim") : QStringLiteral("camera"));
    const bool bReplay = strOrigin != QStringLiteral("camera");
    if (bReplay && !cfg.bIncludeSimulated) return;
    const qint64 nWallMs = rec.nWallMs != 0 ? rec.nWallMs : QDateTime::currentMSecsSinceEpoch();

    // ---- 定这张图的命运（评审 v2 R11：先定、再插行、再交写）----
    // 20260927 ZJH 抽样计数器是原子，decideImage 要普通指针：读出来算、再写回（同一工位同时只有一条线程在跑，读改写不会交错）
    quint64 nCount = pCounter ? pCounter->load() : 0;
    // 20261010 ZJH Q1 装配工位：节拍帧有帧没像素（hoImage 没初始化）——按「没有图」定命运，不拿空图去写盘（写不了还会算一张失败的图）
    const bool bHasPixels = rec.bHasFrame && rec.pFrame != nullptr && rec.pFrame->hoImage.IsInitialized();
    const vision::ImageDecision d = vision::decideImage(cfg.policyFor(rec.strStation), rec.bOk, bHasPixels, rec.report.bAborted, &nCount);
    if (pCounter) pCounter->store(nCount);
    ImageState state = ImageState::None;
    QString strRel;
    vision::ImageWriteJob job;
    if (d.bSave) {
        // 20260929 ZJH 16 位图：先按这一帧的图定实际能存的格式（bmp / jpeg 装不下 16 位时改 png），再算路径——
        // 库里记的路径与盘上的文件必须是同一个扩展名（d.bSave 为真时帧一定在，见 decideImage 的入参）
        const QString strFormat = vision::ImageWriter::storableFormat(d.strFormat, rec.pFrame->hoImage);
        QString strHalcon, strExt;
        vision::ImageWriter::formatSpec(strFormat, d.nJpegQuality, &strHalcon, &strExt);
        strRel = vision::imageRelPath(QLatin1String(bReplay ? vision::kImageTreeReplay : vision::kImageTreeProd), nWallMs, rec.strStation,
                                      rec.bOk, rec.nPartNo, rec.nRunSeq, strExt);
        const bool bGateOpen = rec.bOk ? m_pJanitor->okOpen() : m_pJanitor->ngOpen();
        if (!bGateOpen) {
            state = ImageState::Gated;
            ++m_nImagesGated;
        } else {
            // 20260927 ZJH 在途上限：装配时预留进池块的 K 与当前配置取小者；OK 最多占 K-1 格，给 NG 留一格（评审 v2 R6）
            const int nK = std::min(nAssembledK, cfg.nInFlightPerCamera);
            const int nLimit = rec.bOk && nK >= 2 ? nK - 1 : nK;
            const QString strKey = si.bFileSource ? QStringLiteral("station:") + rec.strStation : rec.pFrame->strCamera;
            std::shared_ptr<void> pToken = acquireToken(strKey, nLimit);
            if (!pToken) {
                state = ImageState::Rejected;
                ++m_nImagesRejected;
            } else {
                state = ImageState::Queued;
                job.pToken = std::move(pToken);
                job.pKeepAlive = rec.pFrame;
                job.hoImage = rec.pFrame->hoImage;
                job.strPath = m_strDataRoot + QLatin1Char('/') + strRel;
                job.strFormat = strFormat;   // 20260929 ZJH 16 位图：与算路径用的是同一个
                job.nJpegQuality = d.nJpegQuality;
                RecordStore* pStore = cfg.bRecords ? m_pStore.get() : nullptr;
                DiskJanitor* pJan = m_pJanitor.get();
                const QString strRelCopy = strRel;
                job.fnDone = [this, pStore, pJan, strRelCopy](bool bOk, const QString&, qint64 nBytes, const QString& strErr) {
                    // 20260927 ZJH 写图线程上：写成 → 清盘记账；失败 → 库里改成「写失败」并记下原因
                    if (bOk) {
                        ++m_nImagesWritten;
                        pJan->noteWritten(strRelCopy, nBytes);
                    } else {
                        ++m_nImagesFailed;
                        {
                            QMutexLocker locker(&m_statMutex);
                            m_strLastImageError = strErr;
                        }
                        if (pStore) pStore->submit(RecordOp::imageState(strRelCopy, ImageState::Failed));
                    }
                };
            }
        }
    }

    // ---- 插行（带最终图状态）----
    if (cfg.bRecords && m_pStore) {
        RunRow row;
        row.nTsMs = nWallMs;
        row.strStation = rec.strStation;
        row.strRecipe = strRecipe;
        row.nRunSeq = rec.nRunSeq;
        row.nFrameId = rec.nFrameId;
        row.nPartNo = rec.nPartNo;
        row.bOk = rec.bOk;
        row.bAborted = rec.report.bAborted;
        row.bHasFrame = rec.bHasFrame;
        row.strOrigin = strOrigin;
        row.strTrigger = triggerName(rec.source);
        row.nTotalUs = rec.report.nTotalUs;
        row.strImage = state == ImageState::None ? QString() : strRel;
        row.imageState = state;
        if (rec.pDisplay) {
            row.items = rec.pDisplay->items;   // 20260927 ZJH 隐式共享的 O(1) 拷贝；DisplayPack 建好后只读，跨线程只读安全
            row.nodes = rec.pDisplay->nodes;
        }
        // 20261021 ZJH HC13-P3（设计 R3-2）：漏检记录（硬触发丢帧）没有显示包——在「没通过的节点」一栏写明原因，
        // 库里 / 导出的 CSV 里看得出这一行 NG 不是检出来的，而是没检（与软触发超时那种无帧行区分开）
        if (rec.bMissed) {
            vision::NodeBrief nb;                                           // 20261021 ZJH 一条说明
            nb.strNode = QStringLiteral("漏检");                            // 20261021 ZJH i18n: skip（落库数据，按原文存）
            nb.status = abi::ToolStatus::Failed;                            // 20261021 ZJH 不通过
            nb.bOk = false;
            nb.strError = rec.nMissedKind == 2 ? QStringLiteral("触发来时上一件还没检完，这一下被拒，这一件没拍，已按 NG 出")   // 20261021 ZJH i18n: skip（落库数据；评审 B-I4：IO 触发被拒）
                                               : QStringLiteral("帧在队列里被丢弃（队列满或过期），这一件没检，已按 NG 出");   // 20261021 ZJH i18n: skip（落库数据）
            row.nodes = {nb};
        }
        ++m_nRowsSubmitted;
        if (!m_pStore->submit(RecordOp::insert(std::move(row)))) ++m_nRowsRejected;
    }

    // ---- 交写图（行已入队；被拒才补一条状态回报）----
    if (state == ImageState::Queued) {
        if (m_pWriter->submit(std::move(job))) {
            ++m_nImagesQueued;
        } else {
            ++m_nImagesRejected;
            if (cfg.bRecords && m_pStore) m_pStore->submit(RecordOp::imageState(strRel, ImageState::Rejected));
        }
    }

    // ---- 今日计数（状态面板）----
    const QString strDay = vision::dayString(nWallMs);
    QMutexLocker locker(&m_statMutex);
    if (strDay != m_strToday) {
        m_strToday = strDay;
        m_nTodayRows = 0;
        m_nTodayImages = 0;
    }
    if (cfg.bRecords) ++m_nTodayRows;
    if (state == ImageState::Queued) ++m_nTodayImages;
}

vision::PersistStatus PersistService::status() const {
    vision::PersistStatus st;
    vision::StorageConfig cfg;
    {
        QMutexLocker locker(&m_cfgMutex);
        cfg = *m_pCfg;
        st.bConfigTrusted = m_bConfigTrusted;
    }
    st.bActive = m_bActive;
    st.strInactiveWhy = m_strInactiveWhy;
    st.bEnabled = cfg.bEnabled;
    st.strDataRoot = m_strDataRoot;
    st.bRootChangePending = !m_strDataRoot.isEmpty() && cfg.resolvedDataRoot(m_strAppRoot) != m_strDataRoot;
    st.strImageMode = QCoreApplication::translate("quartz::app::PersistService",
                                                  vision::imageSaveModeLabel(cfg.images.mode).toUtf8().constData());   // 20260930 ZJH P6f：上屏用译文
    st.bRecords = cfg.bRecords;
    st.nImagesQueued = m_nImagesQueued.load();
    st.nImagesWritten = m_nImagesWritten.load();
    st.nImagesFailed = m_nImagesFailed.load();
    st.nImagesRejected = m_nImagesRejected.load();
    st.nImagesGated = m_nImagesGated.load();
    st.nRowsSubmitted = m_nRowsSubmitted.load();
    st.nRowsRejected = m_nRowsRejected.load();
    st.nMaxBytes = cfg.disk.dMaxGB > 0 ? static_cast<qint64>(cfg.disk.dMaxGB * static_cast<double>(kGiB)) : 0;
    if (m_pWriter) st.nImageQueueDepth = m_pWriter->depth();
    if (m_pStore) {
        const RecordStore::Stats rs = m_pStore->stats();
        st.bDbOpen = rs.bOpen;
        st.nRowsRejected += rs.sink.nRejected;
        st.nRowsFailed = rs.sink.nFailed;
        st.nRowsCommitLost = rs.nCommitLost;
        st.nDbBytes = rs.nDbBytes;
        st.strDbError = rs.strLastError;
    }
    if (m_pJanitor) {
        const DiskJanitor::Status js = m_pJanitor->status();
        st.nUsedBytes = js.nUsedBytes;
        st.nReplayBytes = js.nReplayBytes;
        st.nFreeBytes = js.nFreeBytes;
        st.bOkGateOpen = js.gates.bOkOpen;
        st.bNgGateOpen = js.gates.bNgOpen;
        st.strGateWhy = js.gates.strWhy;
        st.bRetentionPaused = js.bRetentionPaused;
        st.strRetentionPauseWhy = js.strPauseWhy;
        st.nDeletedFiles = js.nDeletedFiles;
        st.nNgDeletedForCapacity = js.nNgDeletedForCapacity;
        st.nStuckFiles = js.nStuckFiles;
        st.strLastCleanup = js.strLastAction;
    }
    QMutexLocker locker(&m_statMutex);
    st.strLastImageError = m_strLastImageError;
    st.strToday = m_strToday;
    st.nTodayRows = m_nTodayRows;
    st.nTodayImages = m_nTodayImages;
    return st;
}

}
