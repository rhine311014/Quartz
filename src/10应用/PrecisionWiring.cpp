#include "PrecisionWiring.h"

#include "AlignOutput.h"           // align::absoluteTargetAxis（平台增量 → 绝对轴位：轴向、直线驱动 D、XDPY）
#include "AlignPixelToPlatform.h"  // align::imageToPlatform（运行同一换算）
#include "AsmCalibStore.h"         // 装配标定（逐点残差）
#include "AsmMotion.h"             // IAsmMotion
#include "AsmRuntime.h"            // 运行时：位置端口、运动、标定
#include "AsmSlots.h"              // recordStationName（记录工位不单列）
#include "AsmTriggerHub.h"         // 中枢借用
#include "AssemblyAssembler.h"     // 装配组合根
#include "AssemblyDef.h"           // 装配定义
#include "CalibTable.h"            // 检测工位标定
#include "IPositionPort.h"         // 位置端口
#include "RecipeDoc.h"             // assetPrefixOf
#include "Solution.h"              // 方案
#include "SolutionAssembler.h"     // 工位运行器、相机触发、拆工位钩子
#include "Station.h"               // waitsForTrigger
#include "StationFrameSource.h"    // frameSourceOf
#include "StationRunner.h"         // 单次请求
#include "TriggerModeText.h"       // 触发方式的中文

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QHash>
#include <QSet>
#include <QWaitCondition>
#include <cmath>

namespace quartz::app {

namespace {

constexpr int kCaptureTimeoutMs = 3000;   // 等帧上限（同装配标定走位的缺省）
constexpr int kRunGraceMs = 5000;         // 拿到帧之后流程跑完的余量
constexpr int kSliceMs = 50;              // 等待切片（每片看一次「正在拆」）
constexpr int kLockWaitMs = 1000;         // 相机控制锁最多等多久（同对位端口）
constexpr int kMoveTimeoutMs = 10000;     // 走一次平台的上限（同标定走位的缺省）
const QString kHookKey = QStringLiteral("0-precision");   // 拆工位钩子的键：按键排序排在装配组合根「assembly」之前（先停体检、还中枢）

}   // namespace

// 20261012 ZJH 快照：界面线程 prepare() 拍下，作业线程只读
struct PrecisionWiring::Snapshot {
    QHash<QString, vision::StationRunner*> runners;                    // 工位 → 运行器（拆工位前有效；拆工位钩子先停体检）
    QHash<QString, QString> cameras;                                   // 工位 → 触发相机（空 = 文件 / 文件夹来源，用 fireTrigger）
    QHash<QString, QString> calibFiles;                                // 检测工位 → 标定文件（方案里配的路径）
    QHash<QString, assembly::AsmTriggerHub*> hubs;                     // 装配工位 → 中枢
    QHash<QString, std::shared_ptr<assembly::AsmRuntime>> runtimes;    // 装配工位 → 运行时（共享指针：拆了也不悬空）
    QHash<QString, assembly::AssemblyDef> defs;                        // 装配工位 → 正在跑的定义（拷贝）
};

// 20261012 ZJH 一次请求的回传
struct PrecisionWiring::RequestOut {
    HalconCpp::HImage hoImage;   // 回复里的图（拷贝，不占相机池块）
    bool bImage = false;         // 有没有图
    QVariantMap scalars;         // 「节点.字段」→ 第一个值
};

PrecisionWiring::PrecisionWiring(SolutionAssembler& sa, AssemblyAssembler* pAsm, const vision::Solution& sol, QString strRecipesRoot,
                                 QString strReportsDir)
    : m_sa(sa), m_pAsm(pAsm), m_sol(sol), m_strRecipesRoot(std::move(strRecipesRoot)), m_strReportsDir(std::move(strReportsDir)) {
    // 20261012 ZJH 每次重装 / 停机先停体检（作业线程收尾：走位步回起点、还中枢），装配工位才拆
    m_sa.setExtraTeardownHook(kHookKey, [this] { beforeTeardown(); });
}

PrecisionWiring::~PrecisionWiring() {
    m_sa.setExtraTeardownHook(kHookKey, {});   // 摘钩子（装配器活得比本对象久）
}

void PrecisionWiring::beforeTeardown() {
    m_bClosing.store(true);                    // 作业线程上的等待每片都看，看到就收场
    if (m_fnStopAndWait) m_fnStopAndWait();    // 中止体检并等作业线程收尾（走回起点、还中枢）
    QMutexLocker lock(&m_mutexSnap);
    m_pSnap.reset();                           // 拆完运行器与中枢都换了：快照作废
}

void PrecisionWiring::prepare() {
    auto pSnap = std::make_shared<Snapshot>();
    // 20261012 ZJH 运行器与触发相机（查找不加锁，只在控制线程做——这里就是界面线程）
    for (const QString& strName : m_sa.stationNames()) {
        vision::StationRunner* pRunner = m_sa.runner(strName);
        if (!pRunner) continue;
        pSnap->runners.insert(strName, pRunner);
        const vision::StationDef& def = pRunner->def();
        const bool bCamera = vision::frameSourceOf(def).kind == vision::FrameSourceKind::Camera && !def.lstCameras.isEmpty();
        pSnap->cameras.insert(strName, bCamera ? def.lstCameras.first() : QString());   // 装配器给工位接的触发戳的就是第一台相机
    }
    // 20261012 ZJH 标定文件、装配工位的中枢 / 运行时 / 正在跑的定义
    for (const vision::StationDef& st : m_sol.stations) {
        if (!st.strCalibration.isEmpty()) pSnap->calibFiles.insert(st.strName, st.strCalibration);
        assembly::AssemblyDef def;
        if (!assembly::assemblyDefOf(st, &def, nullptr)) continue;   // 不是装配工位
        std::shared_ptr<assembly::AsmRuntime> pRt = m_pAsm ? m_pAsm->runtime(st.strName) : nullptr;
        if (pRt) {
            pSnap->runtimes.insert(st.strName, pRt);
            pSnap->defs.insert(st.strName, pRt->def());   // 用正在跑的那份（方案改了没应用时与界面上的不同）
        } else {
            pSnap->defs.insert(st.strName, def);
        }
        if (m_pAsm) {
            if (assembly::AsmTriggerHub* pHub = m_pAsm->hub(st.strName)) pSnap->hubs.insert(st.strName, pHub);
        }
    }
    {
        QMutexLocker lock(&m_mutexSnap);
        m_pSnap = pSnap;
    }
    m_bClosing.store(false);   // 新快照：可以跑了
}

std::shared_ptr<const PrecisionWiring::Snapshot> PrecisionWiring::snapshot() const {
    QMutexLocker lock(&m_mutexSnap);
    return m_pSnap;   // 返回当前快照（可能为空：还没 prepare / 拆过工位）
}

// ---------------------------------------------------------------- 界面线程：读方案
QVector<ui::PrecisionStationEntry> PrecisionWiring::stations() const {
    // 20261012 ZJH 引擎独占触发的工位不单列：装配的位置工位与记录工位（体检按装配工位的位置测）、对位引擎的位置工位
    QSet<QString> setOwned;
    for (const vision::StationDef& st : m_sol.stations) {
        assembly::AssemblyDef def;
        if (!assembly::assemblyDefOf(st, &def, nullptr)) continue;
        for (const assembly::AsmPosition& pos : def.vecPositions) {
            setOwned.insert(pos.strStation);
            setOwned.insert(assembly::recordStationName(st.strName, pos.strName));
        }
    }
    if (m_fnEngineOwned) {
        for (const QString& s : m_fnEngineOwned()) setOwned.insert(s);
    }
    QVector<ui::PrecisionStationEntry> vec;
    for (const vision::StationDef& st : m_sol.stations) {
        assembly::AssemblyDef def;
        if (assembly::assemblyDefOf(st, &def, nullptr)) {   // 装配工位：每个拍照位置一个对象
            ui::PrecisionStationEntry e;
            e.strName = st.strName;
            e.eKind = vision::precision::PrecisionStationKind::Assembly;
            for (int i = 0; i < def.vecPositions.size(); ++i) {
                const assembly::AsmPosition& pos = def.vecPositions.at(i);
                ui::PrecisionTarget t;
                t.strStation = st.strName;
                t.nPosition = i;
                t.strPosStation = pos.strStation;
                t.strLabel = QStringLiteral("%1（%2）").arg(pos.strName, pos.strStation);   // i18n: skip（名字拼接）
                e.vecTargets << t;
            }
            if (!e.vecTargets.isEmpty()) vec << e;
            continue;
        }
        if (setOwned.contains(st.strName)) continue;   // 引擎独占的
        ui::PrecisionStationEntry e;   // 检测工位：一个对象
        e.strName = st.strName;
        e.eKind = vision::precision::PrecisionStationKind::Inspection;
        ui::PrecisionTarget t;
        t.strStation = st.strName;
        t.strLabel = st.strName;
        e.vecTargets << t;
        // 20261012 ZJH IO 触发的工位：体检的请求会认领下一帧——产线在跑时可能把一件生产帧当诊断吞掉（不发布），要停线做
        if (st.trigger == vision::TriggerMode::Io) {
            e.strNote = QCoreApplication::translate("PrecisionWiring", "IO 触发的工位：体检会认领下一帧，产线在跑时会把一件生产帧当诊断吞掉——先停线再测");
        }
        vec << e;
    }
    return vec;   // 返回工位表
}

vision::precision::PrecisionContext PrecisionWiring::contextOf(const ui::PrecisionTarget& t) const {
    vision::precision::PrecisionContext c;
    const vision::StationDef* pSt = m_sol.station(t.strStation);
    if (!pSt) {
        c.bRequestable = false;
        c.strTriggerWhy = QCoreApplication::translate("PrecisionWiring", "方案里没有工位「%1」").arg(t.strStation);
        return c;   // 返回：没有这个工位
    }
    if (t.isAssembly()) {
        c.eKind = vision::precision::PrecisionStationKind::Assembly;
        assembly::AssemblyDef def;
        assembly::assemblyDefOf(*pSt, &def, nullptr);
        c.bHasMotion = def.motion.eKind != assembly::AsmMotionKind::None;   // 运动输出不是「无」
        std::shared_ptr<assembly::AsmRuntime> pRt = m_pAsm ? m_pAsm->runtime(t.strStation) : nullptr;
        const assembly::AsmPosition* pPos = nullptr;
        for (const assembly::AsmPosition& pos : def.vecPositions) {
            if (pos.strStation == t.strPosStation) pPos = &pos;
        }
        align::CalibInfo calib;   // 这个位置在运行时标定库里有没有有效标定
        c.bHasCalib = pRt && pPos && pRt->calib().calibFor(pPos->strCamera, pPos->eRole, &calib) && calib.bValid;
        c.bRequestable = pRt != nullptr;
        if (!pRt) c.strTriggerWhy = QCoreApplication::translate("PrecisionWiring", "装配工位没在运行（先启动）");
        return c;   // 返回装配工位的情况
    }
    c.eKind = vision::precision::PrecisionStationKind::Inspection;
    c.bHasCalib = !pSt->strCalibration.isEmpty();
    if (c.bHasCalib) {
        vision::CalibTable tab;   // 读标定看是不是板标定（小 JSON，界面线程读无妨）
        c.bPlateCalib = tab.load(pSt->strCalibration, nullptr) && tab.mode() == vision::CalibMode::Plate;
    }
    // 20261012 ZJH 收不收单次请求：同 StationRunner::requestRun 的门（软触发 / IO 触发、不配多帧采集、在跑）
    if (!vision::waitsForTrigger(pSt->trigger)) {
        c.bRequestable = false;
        c.strTriggerWhy = QCoreApplication::translate("PrecisionWiring", "%1的工位不收单次请求（体检要拍新帧的几步测不了）").arg(ui::triggerModeText(pSt->trigger));
    } else if (!pSt->vecCaptureSteps.isEmpty()) {
        c.bRequestable = false;
        c.strTriggerWhy = QCoreApplication::translate("PrecisionWiring", "配了多帧采集的工位不收单次请求");
    } else {
        vision::StationRunner* pRunner = m_sa.runner(t.strStation);
        if (!pRunner || !pRunner->isRunning()) {
            c.bRequestable = false;
            c.strTriggerWhy = QCoreApplication::translate("PrecisionWiring", "工位没在运行（先启动）");
        }
    }
    return c;   // 返回检测工位的情况
}

QStringList PrecisionWiring::residualKeysOf(const QString& strStation) const {
    const vision::StationDef* pSt = m_sol.station(strStation);
    if (!pSt) return {};
    QStringList lst;
    for (const vision::FlowNode& n : pSt->flow.nodes) {   // 流程里出残差的工具（停用的跳过）
        if (!n.bEnabled) continue;
        if (n.strType == QLatin1String("FitLine") || n.strType == QLatin1String("FindCircle")) lst << n.strName + QStringLiteral(".rms");
        else if (n.strType == QLatin1String("CaliperArray")) lst << n.strName + QStringLiteral(".stdDev");
    }
    return lst;   // 返回「节点.字段」
}

QString PrecisionWiring::assetsDirOf(const QString& strStation) const {
    if (m_strRecipesRoot.isEmpty() || strStation.isEmpty()) return QString();
    return QDir(m_strRecipesRoot).filePath(vision::assetPrefixOf(m_sol) + QLatin1Char('/') + strStation);   // 返回 <配方根>/<资产前缀>/<工位>
}

// ---------------------------------------------------------------- 作业线程：动设备
bool PrecisionWiring::request(const QString& strStation, bool bGrabOnly, const QStringList& lstNodes, RequestOut* pOut, QString* pErr) {
    const std::shared_ptr<const Snapshot> pSnap = snapshot();
    if (!pSnap || m_bClosing.load()) {
        *pErr = QCoreApplication::translate("PrecisionWiring", "正在重装或停机，体检停了");
        return false;
    }
    vision::StationRunner* pRunner = pSnap->runners.value(strStation, nullptr);
    if (!pRunner) {
        *pErr = QCoreApplication::translate("PrecisionWiring", "工位「%1」没装起来（方案改过还没应用？）").arg(strStation);
        return false;
    }
    const QString strCam = pSnap->cameras.value(strStation);   // 空 = 文件 / 文件夹来源
    vision::RunRequest req;
    req.nReqId = m_nNextReqId.fetch_add(1);      // 请求号
    req.bFire = false;                           // 只上膛：下面走装配器的相机控制锁戳（与预览、重连互斥）
    // 20261012 ZJH 文件来源的「只取帧」拿不到像素（节拍器的帧是空的）：改诊断运行留帧，带的是图像源读到的那张
    req.bGrabOnly = bGrabOnly && !strCam.isEmpty();
    req.bDiagnostic = !req.bGrabOnly;            // 不发布、不注入通信、不进统计
    req.bKeepFrame = true;                       // 回复里带帧
    req.lstCaptureNodes = lstNodes;              // 回传这些节点的标量
    req.nTimeoutMs = kCaptureTimeoutMs;
    struct Waiter {
        QMutex mutex;
        QWaitCondition cond;
        bool bDone = false;
        vision::RunReply reply;
    };
    auto pWaiter = std::make_shared<Waiter>();   // 共享：被撤之后迟到的回复落在它身上也无害
    vision::RunReplyFn fnReply = [pWaiter](const vision::RunReply& r) {
        QMutexLocker lock(&pWaiter->mutex);
        pWaiter->reply = r;
        pWaiter->bDone = true;
        pWaiter->cond.wakeAll();
    };
    if (!pRunner->requestRun(req, fnReply, pErr)) return false;   // 上膛被拒（没在跑、在等上一帧……）
    // 20261012 ZJH 戳：相机走控制锁（锁忙按片重试），文件来源推节拍器
    if (strCam.isEmpty()) {
        if (!pRunner->fireTrigger()) {
            pRunner->abortRequest(req.nReqId);
            *pErr = QCoreApplication::translate("PrecisionWiring", "工位「%1」的图像来源没有出帧").arg(strStation);
            return false;
        }
    } else {
        QElapsedTimer tLock;
        tLock.start();
        while (true) {
            bool bBusy = false;
            QString strTrig;
            if (m_sa.triggerCamera(strCam, kSliceMs, &strTrig, &bBusy)) break;   // 戳出去了
            if (!bBusy || m_bClosing.load() || tLock.elapsed() >= kLockWaitMs) {
                pRunner->abortRequest(req.nReqId);
                *pErr = QCoreApplication::translate("PrecisionWiring", "没触发相机 %1：%2")
                            .arg(strCam, strTrig.isEmpty() ? QCoreApplication::translate("PrecisionWiring", "控制锁一直被占（正在重连？）") : strTrig);
                return false;
            }
        }
    }
    // 20261012 ZJH 等回复：≤50 ms 一片，看「正在拆」与总截止
    QElapsedTimer tWait;
    tWait.start();
    vision::RunReply reply;
    {
        QMutexLocker lock(&pWaiter->mutex);
        while (!pWaiter->bDone) {
            if (m_bClosing.load() || tWait.elapsed() >= kCaptureTimeoutMs + kRunGraceMs) {
                const bool bClosing = m_bClosing.load();
                lock.unlock();                          // 撤膛前放锁（撤膛可能当场同步回调，回调要拿这把锁）
                pRunner->abortRequest(req.nReqId);
                *pErr = bClosing ? QCoreApplication::translate("PrecisionWiring", "正在重装或停机，体检停了")
                                 : QCoreApplication::translate("PrecisionWiring", "工位「%1」%2 ms 内没回复").arg(strStation).arg(kCaptureTimeoutMs + kRunGraceMs);
                return false;
            }
            pWaiter->cond.wait(&pWaiter->mutex, static_cast<unsigned long>(kSliceMs));
        }
        reply = pWaiter->reply;
    }
    switch (reply.outcome) {
    case vision::RunOutcome::Done: break;
    case vision::RunOutcome::Timeout:
        *pErr = QCoreApplication::translate("PrecisionWiring", "等帧超时：%1").arg(reply.strErr);
        return false;
    case vision::RunOutcome::Aborted:
        *pErr = QCoreApplication::translate("PrecisionWiring", "请求被中止：%1").arg(reply.strErr);
        return false;
    case vision::RunOutcome::Rejected:
        *pErr = reply.strErr;
        return false;
    }
    if (reply.rec.pFrame && reply.rec.pFrame->hoImage.IsInitialized()) {
        pOut->hoImage = reply.rec.pFrame->hoImage.CopyImage();   // 拷出来：不占相机池块
        pOut->bImage = true;
    }
    for (auto it = reply.scalars.cbegin(); it != reply.scalars.cend(); ++it) {
        if (!it.value().isEmpty()) pOut->scalars.insert(it.key(), it.value().first());   // 标量字段取第一个值
    }
    return true;   // 返回拿到回复
}

ui::PrecisionHooks PrecisionWiring::jobHooks() {
    ui::PrecisionHooks h;
    // ---- 界面线程（页面控制器在开跑前算好再交给作业线程）----
    h.fnContext = [this](const ui::PrecisionTarget& t) { return contextOf(t); };
    h.fnResidualKeys = [this](const QString& s) { return residualKeysOf(s); };
    h.fnGoldenDir = [this](const QString& s) { return assetsDirOf(s); };
    // ---- 作业线程 ----
    h.fnGrab = [this](const QString& strStation, HalconCpp::HImage* pImage, QString* pErr) {
        RequestOut out;
        if (!request(strStation, true, {}, &out, pErr)) return false;
        if (!out.bImage) {
            *pErr = QCoreApplication::translate("PrecisionWiring", "工位「%1」的回复里没有图").arg(strStation);
            return false;
        }
        *pImage = out.hoImage;
        return true;
    };
    h.fnDiagRun = [this](const QString& strStation, const QStringList& lstNodes, QVariantMap* pScalars, QString* pErr) {
        RequestOut out;
        if (!request(strStation, false, lstNodes, &out, pErr)) return false;
        *pScalars = out.scalars;
        return true;
    };
    h.fnSnapMark = [this](const ui::PrecisionTarget& t, ui::PrecisionMarkShot* pShot, QString* pErr) {
        const std::shared_ptr<const Snapshot> pSnap = snapshot();
        if (!pSnap || m_bClosing.load()) {
            *pErr = QCoreApplication::translate("PrecisionWiring", "正在重装或停机，体检停了");
            return false;
        }
        const std::shared_ptr<assembly::AsmRuntime> pRt = pSnap->runtimes.value(t.strStation);
        if (!pRt) {
            *pErr = QCoreApplication::translate("PrecisionWiring", "装配工位「%1」没在运行").arg(t.strStation);
            return false;
        }
        const assembly::AssemblyDef def = pSnap->defs.value(t.strStation);
        const assembly::AsmPosition* pPos = nullptr;   // 按位置工位名找（下标可能因方案改过而错位）
        for (const assembly::AsmPosition& pos : def.vecPositions) {
            if (pos.strStation == t.strPosStation) pPos = &pos;
        }
        if (!pPos) {
            *pErr = QCoreApplication::translate("PrecisionWiring", "装配工位「%1」里没有位置工位「%2」").arg(t.strStation, t.strPosStation);
            return false;
        }
        align::IPositionPort* pPort = pRt->positionPort();
        if (!pPort) {
            *pErr = QCoreApplication::translate("PrecisionWiring", "装配工位没有接位置端口");
            return false;
        }
        align::Axis3 axis;   // 拍照时的轴位（像素 → 平台要用；没有运动 = 0）
        if (assembly::IAsmMotion* pMotion = pRt->motion()) {
            if (!pMotion->currentAxis(&axis, pErr)) return false;
        }
        align::PosRequest q;
        q.nPosition = 0;
        q.strStation = pPos->strStation;
        q.strMarkNode = pPos->strMarkNode;
        q.nProduct = def.nProduct;   // 当前品种（同生产拍照）
        q.bDiagnostic = true;        // 诊断拍照：位置工位不发布
        QVector<align::PosResult> vecRes;
        QString strPortErr;
        const bool bSnapped = pPort->snapAndSearch({q}, &vecRes, m_bClosing, kCaptureTimeoutMs, &strPortErr);
        if (!bSnapped || vecRes.isEmpty()) {
            *pErr = QCoreApplication::translate("PrecisionWiring", "拍照没成：%1").arg(strPortErr);
            return false;
        }
        const align::PosResult& r = vecRes.first();
        if (!r.bOk) {
            *pErr = QCoreApplication::translate("PrecisionWiring", "没找到 Mark：%1").arg(r.strErr);
            return false;
        }
        pShot->dPxX = r.dX;
        pShot->dPxY = r.dY;
        // 20261012 ZJH 平台坐标：运行同一换算（AsmPipeline 的 imageToPlatform，传统标定方式）
        align::CalibInfo calib;
        if (pRt->calib().calibFor(pPos->strCamera, pPos->eRole, &calib) && calib.bValid) {
            align::CoordPos img;
            img.vPos = align::Vec2{r.dX, r.dY};
            align::CoordPos pos;
            if (align::imageToPlatform(calib, def.platform, align::CalibMarkPatternMode::Traditional, img, axis, &pos) == align::AlignStatus::Ok) {
                pShot->bPlat = true;
                pShot->dPlatX = pos.vPos.dX;
                pShot->dPlatY = pos.vPos.dY;
            }
        }
        return true;
    };
    h.fnBorrow = [this](const QString& strAsm, QString* pErr) {
        const std::shared_ptr<const Snapshot> pSnap = snapshot();
        assembly::AsmTriggerHub* pHub = pSnap ? pSnap->hubs.value(strAsm, nullptr) : nullptr;
        if (!pHub || m_bClosing.load()) {
            *pErr = QCoreApplication::translate("PrecisionWiring", "装配工位「%1」没在运行").arg(strAsm);
            return false;
        }
        return pHub->borrow(QCoreApplication::translate("PrecisionWiring", "精度体检"), pErr);   // 借出期间 PLC / 手动动作回忙并点名
    };
    h.fnGiveBack = [this](const QString& strAsm) {
        const std::shared_ptr<const Snapshot> pSnap = snapshot();
        if (assembly::AsmTriggerHub* pHub = pSnap ? pSnap->hubs.value(strAsm, nullptr) : nullptr) pHub->giveBack();
    };
    h.fnCurrentAxis = [this](const QString& strAsm, align::Axis3* pAxis, QString* pErr) {
        const std::shared_ptr<const Snapshot> pSnap = snapshot();
        const std::shared_ptr<assembly::AsmRuntime> pRt = pSnap ? pSnap->runtimes.value(strAsm) : nullptr;
        assembly::IAsmMotion* pMotion = pRt ? pRt->motion() : nullptr;
        if (!pMotion) {
            *pErr = QCoreApplication::translate("PrecisionWiring", "装配工位「%1」没有运动输出").arg(strAsm);
            return false;
        }
        return pMotion->currentAxis(pAxis, pErr);
    };
    h.fnMovePlatform = [this](const QString& strAsm, const align::Axis3& axisStart, double dDx, double dDy, double dDDeg, QString* pErr) {
        const std::shared_ptr<const Snapshot> pSnap = snapshot();
        const std::shared_ptr<assembly::AsmRuntime> pRt = pSnap ? pSnap->runtimes.value(strAsm) : nullptr;
        assembly::IAsmMotion* pMotion = pRt ? pRt->motion() : nullptr;
        if (!pMotion) {
            *pErr = QCoreApplication::translate("PrecisionWiring", "装配工位「%1」没有运动输出").arg(strAsm);
            return false;
        }
        const assembly::AssemblyDef def = pSnap->defs.value(strAsm);
        // 20261012 ZJH 平台坐标系里的增量 → 绝对轴位：与闭环对位的输出同一条（轴向、直线驱动 D、XDPY 翻 Y）
        align::Axis3 target;
        const align::AlignStatus st = align::absoluteTargetAxis(align::Pose{dDx, dDy, dDDeg}, axisStart, def.platform, align::OutputReverseFlags{}, &target);
        if (st != align::AlignStatus::Ok) {
            *pErr = QCoreApplication::translate("PrecisionWiring", "换算目标轴位失败（%1）").arg(static_cast<int>(st));
            return false;
        }
        // 20261012 ZJH 回起点（增量全 0）用恒假的停止旗：拆工位时也要走完，平台不能停在半路
        const bool bReturn = dDx == 0.0 && dDy == 0.0 && dDDeg == 0.0;
        bool bTimeout = false;
        QString strMove;
        if (!pMotion->moveAbsolute(target, kMoveTimeoutMs, bReturn ? &m_bNeverStop : &m_bClosing, &bTimeout, &strMove)) {
            *pErr = bTimeout ? QCoreApplication::translate("PrecisionWiring", "走位超时（%1 ms）：%2").arg(kMoveTimeoutMs).arg(strMove) : strMove;
            return false;
        }
        return true;
    };
    h.fnCalibResidual = [this](const ui::PrecisionTarget& t, ui::PrecisionCalibResidual* pOut, QString* pErr) {
        const std::shared_ptr<const Snapshot> pSnap = snapshot();
        if (!pSnap) {
            *pErr = QCoreApplication::translate("PrecisionWiring", "正在重装或停机，体检停了");
            return false;
        }
        if (t.isAssembly()) {   // 装配：运行时标定库里这个位置（相机 / 用途）的逐点残差
            const std::shared_ptr<assembly::AsmRuntime> pRt = pSnap->runtimes.value(t.strStation);
            const assembly::AssemblyDef def = pSnap->defs.value(t.strStation);
            const assembly::AsmPosition* pPos = nullptr;
            for (const assembly::AsmPosition& pos : def.vecPositions) {
                if (pos.strStation == t.strPosStation) pPos = &pos;
            }
            align::CalibInfo calib;
            if (!pRt || !pPos || !pRt->calib().calibFor(pPos->strCamera, pPos->eRole, &calib) || !calib.bValid) {
                *pErr = QCoreApplication::translate("PrecisionWiring", "这个位置还没标定");
                return false;
            }
            assembly::AsmCalibExtra ex;
            pRt->calib().extraFor(pPos->strCamera, pPos->eRole, &ex);
            if (ex.vecResidual.isEmpty() && ex.dMaxResidual <= 0.0) {
                *pErr = QCoreApplication::translate("PrecisionWiring", "这份标定没存残差（旧版标定）：重标一次才有");
                return false;
            }
            double dMax = ex.dMaxResidual;   // 最大残差（mm）；没存最大值时按逐点算
            double dSq = 0.0;
            for (double d : ex.vecResidual) {
                dMax = std::max(dMax, std::fabs(d));
                dSq += d * d;
            }
            pOut->dMaxUm = dMax * 1000.0;
            if (!ex.vecResidual.isEmpty()) pOut->dRmsUm = std::sqrt(dSq / ex.vecResidual.size()) * 1000.0;
            pOut->nPoints = static_cast<int>(ex.vecResidual.size());
            pOut->strSource = QCoreApplication::translate("PrecisionWiring", "九点标定 · %1 · %2")
                                  .arg(assembly::AsmCalibStore::keyOf(pPos->strCamera, pPos->eRole),
                                       ex.nTsMs > 0 ? QDateTime::fromMSecsSinceEpoch(ex.nTsMs).toString(QStringLiteral("yyyy-MM-dd HH:mm"))
                                                    : QCoreApplication::translate("PrecisionWiring", "没记时间"));
            return true;
        }
        const QString strFile = pSnap->calibFiles.value(t.strStation);   // 检测工位：标定文件里的残差
        if (strFile.isEmpty()) {
            *pErr = QCoreApplication::translate("PrecisionWiring", "工位「%1」没有标定").arg(t.strStation);
            return false;
        }
        vision::CalibTable tab;
        if (!tab.load(strFile, pErr)) return false;
        const vision::CalibResidual& r = tab.residual();
        if (!r.valid()) {
            *pErr = QCoreApplication::translate("PrecisionWiring", "这份标定没存残差");
            return false;
        }
        pOut->dMaxUm = r.dMaxMm * 1000.0;
        pOut->dRmsUm = r.dRmsMm * 1000.0;
        pOut->nPoints = r.nCount;
        pOut->strSource = QStringLiteral("%1 · %2").arg(vision::calibModeToString(tab.mode()), QFileInfo(strFile).fileName());   // i18n: skip（拼接）
        return true;
    };
    h.fnPlateCalib = [this](const QString& strStation, vision::CalibPlateData* pPlate, QString* pErr) {
        const std::shared_ptr<const Snapshot> pSnap = snapshot();
        const QString strFile = pSnap ? pSnap->calibFiles.value(strStation) : QString();
        if (strFile.isEmpty()) {
            *pErr = QCoreApplication::translate("PrecisionWiring", "工位「%1」没有标定").arg(strStation);
            return false;
        }
        vision::CalibTable tab;
        if (!tab.load(strFile, pErr)) return false;
        if (tab.mode() != vision::CalibMode::Plate) {
            *pErr = QCoreApplication::translate("PrecisionWiring", "工位「%1」不是标定板标定（%2）").arg(strStation, vision::calibModeToString(tab.mode()));
            return false;
        }
        *pPlate = tab.plate();
        return true;
    };
    return h;   // 返回作业钩子
}

ui::PrecisionPageHooks PrecisionWiring::pageHooks(std::function<QString()> fnOperator, std::function<void(const QString&, const QString&)> fnAudit) {
    ui::PrecisionPageHooks h;
    h.fnStations = [this] { return stations(); };
    h.fnAssetsDir = [this](const QString& s) { return assetsDirOf(s); };
    h.fnReportsDir = [this] { return m_strReportsDir; };
    h.fnOperator = std::move(fnOperator);
    h.fnAudit = std::move(fnAudit);
    h.fnBeforeRun = [this] { prepare(); };   // 开跑前拍快照（界面线程）
    h.job = jobHooks();
    return h;   // 返回页面钩子
}

}   // namespace quartz::app
