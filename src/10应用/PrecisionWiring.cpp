#include "PrecisionWiring.h"

#include "AlignOutput.h"           // 20261012 ZJH align::absoluteTargetAxis（平台增量 → 绝对轴位：轴向、直线驱动 D、XDPY）
#include "AlignPixelToPlatform.h"  // 20261012 ZJH align::imageToPlatform（运行同一换算）
#include "AlignStage.h"            // 20261012 ZJH align::stageInverse（物理平台转不转得到：走位预检）
#include "AsmCalibCore.h"          // 20261012 ZJH Q9b-T5 asmCalibRoleOf：标定点按相机的生产用途取标定
#include "AsmCalibStore.h"         // 20261012 ZJH 装配标定（逐点残差）
#include "AsmMotion.h"             // 20261012 ZJH IAsmMotion
#include "AsmRuntime.h"            // 20261012 ZJH 运行时：位置端口、运动、标定
#include "AsmSlots.h"              // 20261012 ZJH recordStationName（记录工位不单列）、slotsAt（位置上有没有影响回复卡槽）
#include "AsmTrunk.h"              // 20261012 ZJH Q9b-T5 trunk::kCalibWalk：标定走位步长（第 6 步步长的退路）
#include "AsmStageMotion.h"        // 20261012 ZJH asmStageInverseError（转不到的一句话，同运动输出）
#include "AsmTriggerHub.h"         // 20261012 ZJH 中枢借用
#include "AssemblyAssembler.h"     // 20261012 ZJH 装配组合根
#include "AssemblyDef.h"           // 20261012 ZJH 装配定义
#include "CalibTable.h"            // 20261012 ZJH 检测工位标定
#include "IPositionPort.h"         // 20261012 ZJH 位置端口
#include "RecipeDoc.h"             // 20261012 ZJH assetPrefixOf
#include "Solution.h"              // 20261012 ZJH 方案
#include "SolutionAssembler.h"     // 20261012 ZJH 工位运行器、相机触发、拆工位钩子
#include "Station.h"               // 20261012 ZJH waitsForTrigger
#include "StationFrameSource.h"    // 20261012 ZJH frameSourceOf
#include "StationRunner.h"         // 20261012 ZJH 单次请求
#include "TriggerModeText.h"       // 20261012 ZJH 触发方式的中文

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

constexpr int kCaptureTimeoutMs = 3000;   // 20261012 ZJH 等帧上限（同装配标定走位的缺省）
constexpr int kRunGraceMs = 5000;         // 20261012 ZJH 拿到帧之后流程跑完的余量
constexpr int kSliceMs = 50;              // 20261012 ZJH 等待切片（每片看一次「正在拆」）
constexpr int kLockWaitMs = 1000;         // 20261012 ZJH 相机控制锁最多等多久（同对位端口）
constexpr int kMoveTimeoutMs = 10000;     // 20261012 ZJH 走一次平台的上限：装配定义没给（≤ 0）时的缺省（20261012 ZJH 评审 B-M5：先用定义里的 motion.nTimeoutMs）
const QString kHookKey = QStringLiteral("0-precision");   // 20261012 ZJH 拆工位钩子的键：按键排序排在装配组合根「assembly」之前（先停体检、还中枢）

}   // 20261012 ZJH namespace

// 20261012 ZJH 快照：界面线程 prepare() 拍下，作业线程只读
struct PrecisionWiring::Snapshot {
    QHash<QString, vision::StationRunner*> hashRunners;                    // 20261012 ZJH 工位 → 运行器（拆工位前有效；拆工位钩子先停体检）
    QHash<QString, QStringList> hashCameras;                               // 20261012 ZJH 工位 → 触发相机（空 = 文件 / 文件夹来源，用 fireTrigger；20261026 ZJH P2-c1：多相机工位是整张表）
    QHash<QString, QString> hashCalibFiles;                                // 20261012 ZJH 检测工位 → 标定文件（方案里配的路径）
    QHash<QString, assembly::AsmTriggerHub*> hashHubs;                     // 20261012 ZJH 装配工位 → 中枢
    QHash<QString, std::shared_ptr<assembly::AsmRuntime>> hashRuntimes;    // 20261012 ZJH 装配工位 → 运行时（共享指针：拆了也不悬空）
    QHash<QString, assembly::AssemblyDef> hashDefs;                        // 20261012 ZJH 装配工位 → 正在跑的定义（拷贝）
};

// 20261012 ZJH 一次请求的回传
struct PrecisionWiring::RequestOut {
    HalconCpp::HImage hoImage;   // 20261012 ZJH 回复里的图（拷贝，不占相机池块）
    bool bImage = false;         // 20261012 ZJH 有没有图
    QVariantMap mapScalars;         // 20261012 ZJH 「节点.字段」→ 第一个值
};

// 20261031 ZJH 构造：记下装配器、装配组合根、方案与两个目录，并在装配器上挂拆工位钩子
PrecisionWiring::PrecisionWiring(SolutionAssembler& sa, AssemblyAssembler* pAsm, const vision::Solution& sol, QString strRecipesRoot,
                                 QString strReportsDir)
    : m_sa(sa), m_pAsm(pAsm), m_sol(sol), m_strRecipesRoot(std::move(strRecipesRoot)), m_strReportsDir(std::move(strReportsDir)) {
    // 20261012 ZJH 每次重装 / 停机先停体检（作业线程收尾：走位步回起点、还中枢），装配工位才拆
    m_sa.setExtraTeardownHook(kHookKey, [this] { beforeTeardown(); });
}

// 20261031 ZJH 析构：摘掉拆工位钩子
PrecisionWiring::~PrecisionWiring() {
    m_sa.setExtraTeardownHook(kHookKey, {});   // 20261012 ZJH 摘钩子（装配器活得比本对象久）
}

// 20261031 ZJH 拆工位钩子：先停体检、等作业线程收尾，再作废快照
void PrecisionWiring::beforeTeardown() {
    m_bClosing.store(true);                    // 20261012 ZJH 作业线程上的等待每片都看，看到就收场
    if (m_fnStopAndWait) m_fnStopAndWait();    // 20261012 ZJH 中止体检并等作业线程收尾（走回起点、还中枢）
    QMutexLocker lock(&m_mutexSnap);           // 20261031 ZJH 护快照指针
    m_pSnap.reset();                           // 20261012 ZJH 拆完运行器与中枢都换了：快照作废
}

// 20261031 ZJH 界面线程：开跑前拍快照，作业线程之后只读它
void PrecisionWiring::prepare() {
    auto pSnap = std::make_shared<Snapshot>();  // 20261031 ZJH 新快照
    // 20261012 ZJH 运行器与触发相机（查找不加锁，只在控制线程做——这里就是界面线程）
    for (const QString& strName : m_sa.stationNames()) {
        vision::StationRunner* pRunner = m_sa.runner(strName);  // 20261031 ZJH 这个工位的运行器
        if (!pRunner) continue;  // 20261031 ZJH 没装起来：跳过
        pSnap->hashRunners.insert(strName, pRunner);            // 20261031 ZJH 记下运行器
        const vision::StationDef& def = pRunner->def();         // 20261031 ZJH 运行器里正在跑的工位定义
        // 20261026 ZJH P2-c1 评审 I1：与装配器给工位接的触发同一张表（多相机工位要一起戳，原来只戳第一台、组凑不齐必超时）
        pSnap->hashCameras.insert(strName, vision::stationTriggerCameras(def));
    }
    // 20261012 ZJH 标定文件、装配工位的中枢 / 运行时 / 正在跑的定义
    for (const vision::StationDef& st : m_sol.stations) {
        if (!st.strCalibration.isEmpty()) pSnap->hashCalibFiles.insert(st.strName, st.strCalibration);  // 20261031 ZJH 检测工位有标定文件就记下
        assembly::AssemblyDef def;  // 20261031 ZJH 装配定义（读不出来就不是装配工位）
        if (!assembly::assemblyDefOf(st, &def, nullptr)) continue;   // 20261012 ZJH 不是装配工位
        std::shared_ptr<assembly::AsmRuntime> pRt = m_pAsm ? m_pAsm->runtime(st.strName) : nullptr;     // 20261031 ZJH 正在跑的运行时（没有装配组合根或没在跑为空）
        if (pRt) {                  // 20261031 ZJH 在跑
            pSnap->hashRuntimes.insert(st.strName, pRt);      // 20261031 ZJH 记下运行时
            pSnap->hashDefs.insert(st.strName, pRt->def());   // 20261012 ZJH 用正在跑的那份（方案改了没应用时与界面上的不同）
        } else {                    // 20261031 ZJH 没在跑：用方案里的定义
            pSnap->hashDefs.insert(st.strName, def);          // 20261031 ZJH 记下方案里的定义
        }
        if (m_pAsm) {  // 20261031 ZJH 有装配组合根才有中枢
            if (assembly::AsmTriggerHub* pHub = m_pAsm->hub(st.strName)) pSnap->hashHubs.insert(st.strName, pHub);  // 20261031 ZJH 有中枢就记下
        }
    }
    {
        QMutexLocker lock(&m_mutexSnap);  // 20261031 ZJH 换快照要持锁
        m_pSnap = pSnap;                  // 20261031 ZJH 换上新快照
    }
    m_bClosing.store(false);   // 20261012 ZJH 新快照：可以跑了
}

// 20261031 ZJH 作业线程取当前快照（持锁拷一份共享指针）
std::shared_ptr<const PrecisionWiring::Snapshot> PrecisionWiring::snapshot() const {
    QMutexLocker lock(&m_mutexSnap);  // 20261031 ZJH 护快照指针
    return m_pSnap;   // 20261012 ZJH 返回当前快照（可能为空：还没 prepare / 拆过工位）
}

// ---------------------------------------------------------------- 界面线程：读方案
QVector<ui::PrecisionStationEntry> PrecisionWiring::stations() const {
    // 20261012 ZJH 引擎独占触发的工位不单列：装配的位置工位与记录工位（体检按装配工位的位置测）（20261102 ZJH 删 BV：对位引擎的位置工位随之删除）
    QSet<QString> setOwned;
    QStringList lstAsmPrefixes;   // 20261012 ZJH 评审 B-M1：装配段读不出来的装配工位——名下的位置 / 记录工位按「装配工位名·」认
    // 20261031 ZJH 先收集装配工位名下的位置工位与记录工位
    for (const vision::StationDef& st : m_sol.stations) {
        if (!vision::isAssemblyStation(st)) continue;             // 20261031 ZJH 不是装配工位：跳过
        assembly::AssemblyDef def;  // 20261031 ZJH 装配定义
        if (!assembly::assemblyDefOf(st, &def, nullptr)) {        // 20261031 ZJH 装配段读不出来：按名字前缀认它名下的
            lstAsmPrefixes << st.strName + QStringLiteral("·");   // i18n: skip（工位名分隔符，同 positionStationName）
            continue;
        }
        for (const assembly::AsmPosition& pos : def.vecPositions) {  // 20261031 ZJH 逐个拍照位置
            setOwned.insert(pos.strStation);  // 20261031 ZJH 位置工位不单列
            setOwned.insert(assembly::recordStationName(st.strName, pos.strName));  // 20261031 ZJH 记录工位不单列
        }
    }
    QVector<ui::PrecisionStationEntry> vec;    // 20261031 ZJH 要交回的工位表
    // 20261031 ZJH 逐个工位生成体检对象
    for (const vision::StationDef& st : m_sol.stations) {
        assembly::AssemblyDef def;             // 20261031 ZJH 装配定义
        if (vision::isAssemblyStation(st)) {   // 20261012 ZJH 装配工位：每个拍照位置一个对象（20261012 ZJH 评审 B-M1：装配段坏了的不当检测工位列）
            if (!assembly::assemblyDefOf(st, &def, nullptr)) continue;  // 20261031 ZJH 装配段坏了：不列
            ui::PrecisionStationEntry e;       // 20261031 ZJH 装配工位这一项
            e.strName = st.strName;            // 20261031 ZJH 装配工位名
            e.eKind = vision::precision::PrecisionStationKind::Assembly;  // 20261031 ZJH 种类：装配
            // 20261031 ZJH 每个拍照位置一个体检对象
            for (int i = 0; i < def.vecPositions.size(); ++i) {
                const assembly::AsmPosition& pos = def.vecPositions.at(i);  // 20261031 ZJH 这个位置
                ui::PrecisionTarget t;  // 20261031 ZJH 这个位置的体检对象
                t.strStation = st.strName;  // 20261031 ZJH 所属装配工位
                t.nPosition = i;            // 20261031 ZJH 位置序号
                t.strPosStation = pos.strStation;  // 20261031 ZJH 位置工位名
                t.strLabel = QStringLiteral("%1（%2）").arg(pos.strName, pos.strStation);   // i18n: skip（名字拼接）
                e.vecTargets << t;                 // 20261031 ZJH 加进这一项
            }
            if (!e.vecTargets.isEmpty()) vec << e;     // 20261031 ZJH 至少有一个位置才列
            continue;
        }
        if (setOwned.contains(st.strName)) continue;   // 20261012 ZJH 引擎独占的
        bool bUnderBrokenAsm = false;   // 20261012 ZJH 装配段读不出来的装配工位名下的
        for (const QString& strPrefix : lstAsmPrefixes) {  // 20261031 ZJH 逐个坏装配工位的名字前缀
            if (st.strName.startsWith(strPrefix)) bUnderBrokenAsm = true;  // 20261031 ZJH 名字以它开头就是它名下的
        }
        if (bUnderBrokenAsm) continue;                     // 20261031 ZJH 坏装配工位名下的：不列
        ui::PrecisionStationEntry e;   // 20261012 ZJH 检测工位：一个对象
        e.strName = st.strName;        // 20261031 ZJH 工位名
        e.eKind = vision::precision::PrecisionStationKind::Inspection;  // 20261031 ZJH 种类：检测
        ui::PrecisionTarget t;         // 20261031 ZJH 检测工位的唯一一个体检对象
        t.strStation = st.strName;     // 20261031 ZJH 所属工位
        t.strLabel = st.strName;       // 20261031 ZJH 显示名就是工位名
        e.vecTargets << t;             // 20261031 ZJH 加进这一项
        // 20261012 ZJH IO 触发的工位：体检的请求会认领下一帧——产线在跑时可能把一件生产帧当诊断吞掉（不发布），要停线做
        QStringList lstNote;           // 20261031 ZJH 给操作者的提醒，最后拼成一句
        if (st.trigger == vision::TriggerMode::Io) {  // 20261031 ZJH IO 触发
            // 20261031 ZJH 提醒先停线再测
            lstNote << QCoreApplication::translate("PrecisionWiring", "IO 触发的工位：体检会认领下一帧，产线在跑时会把一件生产帧当诊断吞掉——先停线再测");
        } else if (st.trigger == vision::TriggerMode::Software) {  // 20261031 ZJH 软触发
            // 20261012 ZJH 评审 B-M11：软触发的工位也一样——产线（PLC / 通信 / 上游工位）在发触发时，体检上膛期间生产触发会被拒、丢一件
            lstNote << QCoreApplication::translate("PrecisionWiring", "软触发的工位：产线（PLC / 通信 / 上游工位）在发触发时，体检占着这个工位的那一下生产触发会被拒、丢一件——先停线再测");
        } else if (st.trigger == vision::TriggerMode::HwSync) {  // 20261031 ZJH 硬触发同步
            // 20261014 ZJH Q10a 评审 A-M11：硬触发同步——体检每拍都在同步线上打脉冲，线上全部相机都出帧；同线正在等帧的生产工位会收下这一帧
            lstNote << QCoreApplication::translate("PrecisionWiring", "硬触发同步的工位：体检每拍都在同步线上打脉冲，线上全部相机都会出帧——同线正在等帧的生产工位会把它当成自己的帧，先停线再测");
        }
        // 20261012 ZJH 评审 B-M11：共用相机的别的工位在等帧时，也会收下体检戳出来的那一帧
        if (!st.lstCameras.isEmpty()) {
            QStringList lstShare;   // 20261012 ZJH 共用第一台相机的别的工位
            // 20261031 ZJH 找也接着这台相机的别的工位
            for (const vision::StationDef& other : m_sol.stations) {
                // 20261031 ZJH 不是自己且相机表里有这台
                if (other.strName != st.strName && other.lstCameras.contains(st.lstCameras.first())) lstShare << other.strName;
            }
            if (!lstShare.isEmpty()) {  // 20261031 ZJH 有共用的
                // 20261031 ZJH 点名相机与共用它的工位
                lstNote << QCoreApplication::translate("PrecisionWiring", "相机「%1」还接着别的工位（%2）：它们在等帧时也会收下体检戳出来的那一帧")
                               .arg(st.lstCameras.first(), lstShare.join(QCoreApplication::translate("PrecisionWiring", "、")));
            }
        }
        // 20261031 ZJH 提醒拼成一句
        e.strNote = lstNote.join(QCoreApplication::translate("PrecisionWiring", "；"));
        vec << e;  // 20261031 ZJH 加进工位表
    }
    return vec;   // 20261012 ZJH 返回工位表
}

// 20261031 ZJH 界面线程：一个体检对象的情况（种类、有没有运动与标定、收不收单次请求）
vision::precision::PrecisionContext PrecisionWiring::contextOf(const ui::PrecisionTarget& t) const {
    vision::precision::PrecisionContext c;  // 20261031 ZJH 要交回的情况
    const vision::StationDef* pSt = m_sol.station(t.strStation);  // 20261031 ZJH 方案里的这个工位
    if (!pSt) {     // 20261031 ZJH 方案里没有
        c.bRequestable = false;             // 20261031 ZJH 不收请求
        // 20261031 ZJH 点名工位
        c.strTriggerWhy = QCoreApplication::translate("PrecisionWiring", "方案里没有工位「%1」").arg(t.strStation);
        return c;   // 20261012 ZJH 返回：没有这个工位
    }
    if (t.isAssembly()) {  // 20261031 ZJH 装配位置
        c.eKind = vision::precision::PrecisionStationKind::Assembly;        // 20261031 ZJH 种类：装配
        assembly::AssemblyDef def;  // 20261031 ZJH 装配定义
        assembly::assemblyDefOf(*pSt, &def, nullptr);                       // 20261031 ZJH 读装配定义（读不出来时是缺省的空定义）
        c.bHasMotion = def.motion.eKind != assembly::AsmMotionKind::None;   // 20261012 ZJH 运动输出不是「无」
        std::shared_ptr<assembly::AsmRuntime> pRt = m_pAsm ? m_pAsm->runtime(t.strStation) : nullptr;  // 20261031 ZJH 正在跑的运行时
        const assembly::AsmPosition* pPos = nullptr;                        // 20261031 ZJH 这个位置（按位置工位名找）
        // 20261031 ZJH 逐个位置找名字对上的
        for (const assembly::AsmPosition& pos : def.vecPositions) {
            if (pos.strStation == t.strPosStation) pPos = &pos;             // 20261031 ZJH 名字对上就是它
        }
        align::CalibInfo calib;   // 20261012 ZJH 这个位置在运行时标定库里有没有有效标定
        // 20261014 ZJH Q10b-T6 按这个位置的安装方式取（对不上 = 没有）
        c.bHasCalib = pRt && pPos && pRt->calib().calibFor(pPos->strCamera, assembly::asmCalibRoleOf(def, *pPos), &calib, pPos->eMount) && calib.bValid;
        // 20261012 ZJH 评审 B-S1：走位三步测的是「平台走、Mark 跟着走」——只有对象位置、相机固定时 Mark 才随平台动
        //（目标 Mark 不随平台；相机随动时对象相对相机不动）
        // 20261012 ZJH Q9b-T5 标定点也跟着平台走（平台 / 机械手带进视野的 Mark）：只拍目标的相机靠它测走位几步
        // 20261026 ZJH P2-g1 目标+对象拍的也是随平台走的对象 Mark
        c.bMarkMoves = pPos && (assembly::asmObjectSide(pPos->eRole) || pPos->eRole == assembly::AsmRole::Calib) && pPos->eMount == assembly::AsmMount::Fixed;
        // 20261012 ZJH 评审 A-M7：第 6 步读标定存下的逐点残差；旧版装配标定没存（同 fnCalibResidual 的判据）
        if (c.bHasCalib) {
            assembly::AsmCalibExtra ex;  // 20261031 ZJH 标定附带的残差
            pRt->calib().extraFor(pPos->strCamera, assembly::asmCalibRoleOf(def, *pPos), &ex);  // 20261031 ZJH 按相机与用途取附带信息
            c.bCalibResidual = !ex.vecResidual.isEmpty() || ex.dMaxResidual > 0.0;              // 20261031 ZJH 有逐点残差或最大值就算存了残差
        }
        c.bRequestable = pRt != nullptr;  // 20261031 ZJH 运行时在才收请求
        if (!pRt) c.strTriggerWhy = QCoreApplication::translate("PrecisionWiring", "装配工位没在运行（先启动）");  // 20261031 ZJH 没在运行：说明原因
        return c;   // 20261012 ZJH 返回装配工位的情况
    }
    c.eKind = vision::precision::PrecisionStationKind::Inspection;  // 20261031 ZJH 种类：检测
    c.bHasCalib = !pSt->strCalibration.isEmpty();                   // 20261031 ZJH 配了标定文件就算有标定
    if (c.bHasCalib) {            // 20261031 ZJH 有标定才读文件
        vision::CalibTable tab;   // 20261012 ZJH 读标定看是不是板标定（小 JSON，界面线程读无妨）
        const bool bLoaded = tab.load(pSt->strCalibration, nullptr);  // 20261031 ZJH 读标定文件（读不出来不报错）
        // 20261111 ZJH 两层共存：「是标定板方式」改成「有没有内参层」——有内参层（不论还有没有映射层）精度体检就能用它
        c.bPlateCalib = bLoaded && tab.hasIntrinsics();  // 20261031 ZJH 读到了且有内参层
        // 20261012 ZJH 评审 A-M7：编码棋盘格标的板，单图重投影找不到 HALCON 板（标定里记的是一句描述，不是板描述文件）
        if (c.bPlateCalib) c.bPlateHalcon = !ui::guessPlateDescr(tab.plate()).isEmpty();
        // 20261012 ZJH 评审 A-M7：比例标定没有残差；读不出来的留给第 6 步自己报读失败（不冒充「没存残差」）
        // 20261111 ZJH 两层共存：体检第 5 步看的是内参层的重投影残差——有内参层取它的（旧口径 residual() 在两层都有时是映射层的，比例没有残差会被误判成「没存残差」）
        c.bCalibResidual = !bLoaded || precisionResidualOf(tab, nullptr).valid();   // 20261111 ZJH 评审 I2：与作业线程取数同一个口径
    }
    // 20261012 ZJH 收不收单次请求：同 StationRunner::requestRun 的门（软触发 / IO 触发、不配多帧采集、在跑）
    if (!vision::waitsForTrigger(pSt->trigger)) {
        c.bRequestable = false;  // 20261031 ZJH 不收请求
        // 20261031 ZJH 点名触发方式
        c.strTriggerWhy = QCoreApplication::translate("PrecisionWiring", "%1的工位不收单次请求（体检要拍新帧的几步测不了）").arg(ui::triggerModeText(pSt->trigger));
    } else if (!pSt->vecCaptureSteps.isEmpty()) {  // 20261031 ZJH 配了多帧采集
        c.bRequestable = false;  // 20261031 ZJH 不收请求
        c.strTriggerWhy = QCoreApplication::translate("PrecisionWiring", "配了多帧采集的工位不收单次请求");  // 20261031 ZJH 说明原因
    } else {                     // 20261031 ZJH 前两条都过：再看在不在跑
        vision::StationRunner* pRunner = m_sa.runner(t.strStation);  // 20261031 ZJH 这个工位的运行器
        if (!pRunner || !pRunner->isRunning()) {                     // 20261031 ZJH 没装起来或没在跑
            c.bRequestable = false;  // 20261031 ZJH 不收请求
            c.strTriggerWhy = QCoreApplication::translate("PrecisionWiring", "工位没在运行（先启动）");  // 20261031 ZJH 说明原因
        }
    }
    return c;   // 20261012 ZJH 返回检测工位的情况
}

// 20261031 ZJH 界面线程：一个工位里出残差的「节点.字段」清单
QStringList PrecisionWiring::residualKeysOf(const QString& strStation) const {
    const vision::StationDef* pSt = m_sol.station(strStation);  // 20261031 ZJH 方案里的这个工位
    if (!pSt) return {};  // 20261031 ZJH 没有这个工位：空清单
    QStringList lst;      // 20261031 ZJH 要交回的清单
    for (const vision::FlowNode& n : pSt->flow.nodes) {   // 20261012 ZJH 流程里出残差的工具（停用的跳过）
        if (!n.bEnabled) continue;                        // 20261031 ZJH 停用的节点：跳过
        // 20261012 ZJH 评审 A-I2：只读拟合直线 / 找圆的 rms——卡尺阵列的 stdDev 是沿路径读数的离散（零件几何、边与路径的夹角都算进去），
        // 不是边点的抖动，拿它和 0.1 px 比会把正常零件判超差
        if (n.strType == QLatin1String("FitLine") || n.strType == QLatin1String("FindCircle")) lst << n.strName + QStringLiteral(".rms");
    }
    return lst;   // 20261012 ZJH 返回「节点.字段」
}

// 20261031 ZJH 界面线程：工位的资产目录（金样也放这里）
QString PrecisionWiring::assetsDirOf(const QString& strStation) const {
    if (m_strRecipesRoot.isEmpty() || strStation.isEmpty()) return QString();  // 20261031 ZJH 没给配方根或没给工位名：空
    return QDir(m_strRecipesRoot).filePath(vision::assetPrefixOf(m_sol) + QLatin1Char('/') + strStation);   // 20261012 ZJH 返回 <配方根>/<资产前缀>/<工位>
}

// ---------------------------------------------------------------- 作业线程：动设备
bool PrecisionWiring::request(const QString& strStation, bool bGrabOnly, const QStringList& lstNodes, RequestOut* pOut, QString* pErr) {
    const std::shared_ptr<const Snapshot> pSnap = snapshot();  // 20261031 ZJH 作业线程只读快照
    if (!pSnap || m_bClosing.load()) {  // 20261031 ZJH 快照作废或正在拆工位
        *pErr = QCoreApplication::translate("PrecisionWiring", "正在重装或停机，体检停了");  // 20261031 ZJH 告诉作业体检停了
        return false;                   // 20261031 ZJH 交回失败
    }
    vision::StationRunner* pRunner = pSnap->hashRunners.value(strStation, nullptr);  // 20261031 ZJH 这个工位的运行器
    if (!pRunner) {                     // 20261031 ZJH 没装起来
        // 20261031 ZJH 点名工位，提示方案可能还没应用
        *pErr = QCoreApplication::translate("PrecisionWiring", "工位「%1」没装起来（方案改过还没应用？）").arg(strStation);
        return false;                   // 20261031 ZJH 交回失败
    }
    const QStringList lstCams = pSnap->hashCameras.value(strStation);   // 20261026 ZJH 要戳的相机（空 = 文件 / 文件夹来源）
    const QString strCam = lstCams.value(0);                            // 20261012 ZJH 空 = 文件 / 文件夹来源（多相机时是主帧那台，报文点名用）
    vision::RunRequest req;                      // 20261031 ZJH 发给运行器的单次请求
    req.nReqId = m_nNextReqId.fetch_add(1);      // 20261012 ZJH 请求号
    req.bFire = false;                           // 20261012 ZJH 只上膛：下面走装配器的相机控制锁戳（与预览、重连互斥）
    // 20261012 ZJH 文件来源的「只取帧」拿不到像素（节拍器的帧是空的）：改诊断运行留帧，带的是图像源读到的那张
    req.bGrabOnly = bGrabOnly && !strCam.isEmpty();
    req.bDiagnostic = !req.bGrabOnly;            // 20261012 ZJH 不发布、不注入通信、不进统计
    req.bKeepFrame = bGrabOnly;                  // 20261012 ZJH 评审 B-M4：要图才留帧（文件来源的取帧走诊断运行、靠它带图）；诊断运行只要标量，不占相机池块
    req.lstCaptureNodes = lstNodes;              // 20261012 ZJH 回传这些节点的标量
    req.nTimeoutMs = kCaptureTimeoutMs;          // 20261031 ZJH 等帧上限
    // 20261031 ZJH 等回复用的小信箱：锁、条件变量、完成标志与回复
    struct Waiter {
        QMutex mutex;  // 20261031 ZJH 护下面几项
        QWaitCondition cond;                     // 20261031 ZJH 回复到了时唤醒等的人
        bool bDone = false;                      // 20261031 ZJH 回复到了没有
        vision::RunReply reply;                  // 20261031 ZJH 回复内容
    };
    auto pWaiter = std::make_shared<Waiter>();   // 20261012 ZJH 共享：被撤之后迟到的回复落在它身上也无害
    // 20261031 ZJH 回复回调：可能在工位线程上调，存下回复并唤醒
    vision::RunReplyFn fnReply = [pWaiter](const vision::RunReply& r) {
        QMutexLocker lock(&pWaiter->mutex);      // 20261031 ZJH 持锁写
        pWaiter->reply = r;                      // 20261031 ZJH 存下回复
        pWaiter->bDone = true;                   // 20261031 ZJH 标记完成
        pWaiter->cond.wakeAll();                 // 20261031 ZJH 唤醒作业线程
    };
    if (!pRunner->requestRun(req, fnReply, pErr)) return false;   // 20261012 ZJH 上膛被拒（没在跑、在等上一帧……）
    // 20261012 ZJH 戳：相机走控制锁（锁忙按片重试），文件来源推节拍器
    if (strCam.isEmpty()) {
        // 20261031 ZJH 文件来源：推节拍器出一帧，推不动就撤膛
        if (!pRunner->fireTrigger()) {
            pRunner->abortRequest(req.nReqId);  // 20261031 ZJH 撤掉刚上膛的请求
            // 20261031 ZJH 点名工位
            *pErr = QCoreApplication::translate("PrecisionWiring", "工位「%1」的图像来源没有出帧").arg(strStation);
            return false;                       // 20261031 ZJH 交回失败
        }
    } else {  // 20261031 ZJH 相机来源：走装配器的相机控制锁戳
        QElapsedTimer tLock;                    // 20261031 ZJH 控制锁的等待计时
        tLock.start();  // 20261031 ZJH 开始计时
        // 20261031 ZJH 锁忙就按片重试，直到戳出去、不忙仍失败、正在拆或超时
        while (true) {
            bool bBusy = false;         // 20261031 ZJH 控制锁是不是被占
            QString strTrig;            // 20261031 ZJH 戳不出去的原因
            if (lstCams.size() > 1) {   // 20261026 ZJH P2-c1：多相机工位一起戳（并行软触发，控制锁一次）
                QVector<SolutionAssembler::CameraFireResult> vecRes;   // 20261026 ZJH 逐台结果
                if (m_sa.triggerCameras(lstCams, kSliceMs, &vecRes, &bBusy)) {   // 20261026 ZJH 锁拿到了
                    QStringList lstBad;   // 20261026 ZJH 没戳出去的（原因）
                    // 20261031 ZJH 收集没戳出去的那几台的原因
                    for (const auto& r : vecRes) {
                        if (!r.bOk) lstBad << r.strErr;           // 20261031 ZJH 这台没戳出去
                    }
                    if (lstBad.isEmpty()) break;   // 20261026 ZJH 全戳出去了
                    strTrig = lstBad.join(QStringLiteral("；"));   // 20261026 ZJH 有一台没戳出去：这一组凑不齐，当场撤（下面）   // i18n: skip（分隔符）
                    bBusy = false;                 // 20261031 ZJH 锁拿到了只是有台没戳成：不当忙，下面撤膛
                }
            } else if (m_sa.triggerCamera(strCam, kSliceMs, &strTrig, &bBusy)) {  // 20261031 ZJH 单相机：戳出去就停
                break;   // 20261012 ZJH 戳出去了
            }
            // 20261031 ZJH 不是锁忙、正在拆或等锁超时：撤膛报失败
            if (!bBusy || m_bClosing.load() || tLock.elapsed() >= kLockWaitMs) {
                pRunner->abortRequest(req.nReqId);  // 20261031 ZJH 撤掉刚上膛的请求
                // 20261031 ZJH 点名相机与原因，没原因时说控制锁一直被占
                *pErr = QCoreApplication::translate("PrecisionWiring", "没触发相机 %1：%2")
                            .arg(strCam, strTrig.isEmpty() ? QCoreApplication::translate("PrecisionWiring", "控制锁一直被占（正在重连？）") : strTrig);
                return false;                       // 20261031 ZJH 交回失败
            }
        }
    }
    // 20261012 ZJH 等回复：≤50 ms 一片，看「正在拆」与总截止
    QElapsedTimer tWait;
    tWait.start();  // 20261031 ZJH 开始计时
    vision::RunReply reply;  // 20261031 ZJH 拿到的回复
    {
        QMutexLocker lock(&pWaiter->mutex);  // 20261031 ZJH 持锁等
        // 20261031 ZJH 没等到回复就一片一片地等
        while (!pWaiter->bDone) {
            // 20261031 ZJH 正在拆或过了总截止
            if (m_bClosing.load() || tWait.elapsed() >= kCaptureTimeoutMs + kRunGraceMs) {
                const bool bClosing = m_bClosing.load();  // 20261031 ZJH 先记下是不是正在拆（放锁后可能变）
                lock.unlock();                          // 20261012 ZJH 撤膛前放锁（撤膛可能当场同步回调，回调要拿这把锁）
                pRunner->abortRequest(req.nReqId);      // 20261031 ZJH 撤掉这次请求
                // 20261031 ZJH 正在拆和等超时分别说
                *pErr = bClosing ? QCoreApplication::translate("PrecisionWiring", "正在重装或停机，体检停了")
                                 : QCoreApplication::translate("PrecisionWiring", "工位「%1」%2 ms 内没回复").arg(strStation).arg(kCaptureTimeoutMs + kRunGraceMs);
                return false;  // 20261031 ZJH 交回失败
            }
            pWaiter->cond.wait(&pWaiter->mutex, static_cast<unsigned long>(kSliceMs));  // 20261031 ZJH 最多等一片，醒来再看
        }
        reply = pWaiter->reply;  // 20261031 ZJH 拷出回复
    }
    // 20261031 ZJH 按回复的结局分支
    switch (reply.outcome) {
    case vision::RunOutcome::Done: break;  // 20261031 ZJH 跑完了：往下取图与标量
    case vision::RunOutcome::Timeout:      // 20261031 ZJH 等帧超时
        *pErr = QCoreApplication::translate("PrecisionWiring", "等帧超时：%1").arg(reply.strErr);  // 20261031 ZJH 带上运行器的原因
        return false;                      // 20261031 ZJH 交回失败
    case vision::RunOutcome::Aborted:      // 20261031 ZJH 被中止
        *pErr = QCoreApplication::translate("PrecisionWiring", "请求被中止：%1").arg(reply.strErr);  // 20261031 ZJH 带上运行器的原因
        return false;                      // 20261031 ZJH 交回失败
    case vision::RunOutcome::Rejected:     // 20261031 ZJH 被拒
        *pErr = reply.strErr;              // 20261031 ZJH 照搬运行器的原因
        return false;                      // 20261031 ZJH 交回失败
    }
    if (reply.rec.pFrame && reply.rec.pFrame->hoImage.IsInitialized()) {  // 20261031 ZJH 回复带着有效的图
        pOut->hoImage = reply.rec.pFrame->hoImage.CopyImage();   // 20261012 ZJH 拷出来：不占相机池块
        pOut->bImage = true;  // 20261031 ZJH 有图
    }
    // 20261031 ZJH 逐个标量字段取第一个值
    for (auto it = reply.scalars.cbegin(); it != reply.scalars.cend(); ++it) {
        if (!it.value().isEmpty()) pOut->mapScalars.insert(it.key(), it.value().first());   // 20261012 ZJH 标量字段取第一个值
    }
    return true;   // 20261012 ZJH 返回拿到回复
}

// 20261031 ZJH 作业钩子：取帧、诊断运行、拍 Mark、借还中枢、读轴位、走平台、标定残差与板标定，全在作业线程上调
ui::PrecisionHooks PrecisionWiring::jobHooks() {
    ui::PrecisionHooks h;  // 20261031 ZJH 要交回的作业钩子
    // 20261012 ZJH 评审 B-M13：这里只给动设备的（作业线程上调）；读方案的三个（工位情况、残差键、金样目录）只在界面线程调，
    // 由 pageHooks() 交给页面控制器，控制器开跑前算好、换成查表再填进作业钩子
    // 20261031 ZJH 只取帧：发一次只取图的请求，回复里要有图
    h.fnGrab = [this](const QString& strStation, HalconCpp::HImage* pImage, QString* pErr) {
        RequestOut out;  // 20261031 ZJH 这次请求的回传
        if (!request(strStation, true, {}, &out, pErr)) return false;  // 20261031 ZJH 请求没成：原因已写进 *pErr
        if (!out.bImage) {  // 20261031 ZJH 回复里没图
            *pErr = QCoreApplication::translate("PrecisionWiring", "工位「%1」的回复里没有图").arg(strStation);  // 20261031 ZJH 点名工位
            return false;   // 20261031 ZJH 交回失败
        }
        *pImage = out.hoImage;  // 20261031 ZJH 交出图像
        return true;            // 20261031 ZJH 取到了
    };
    // 20261031 ZJH 诊断运行：跑指定节点并回传它们的标量
    h.fnDiagRun = [this](const QString& strStation, const QStringList& lstNodes, QVariantMap* pScalars, QString* pErr) {
        RequestOut out;         // 20261031 ZJH 这次请求的回传
        if (!request(strStation, false, lstNodes, &out, pErr)) return false;  // 20261031 ZJH 请求没成：原因已写进 *pErr
        *pScalars = out.mapScalars;  // 20261031 ZJH 交出标量
        return true;                 // 20261031 ZJH 跑完了
    };
    // 20261031 ZJH 拍 Mark：经位置端口诊断拍一次，交回像素坐标，有标定时再换成平台坐标
    h.fnSnapMark = [this](const ui::PrecisionTarget& t, ui::PrecisionMarkShot* pShot, QString* pErr) {
        const std::shared_ptr<const Snapshot> pSnap = snapshot();  // 20261031 ZJH 作业线程只读快照
        if (!pSnap || m_bClosing.load()) {  // 20261031 ZJH 快照作废或正在拆工位
            *pErr = QCoreApplication::translate("PrecisionWiring", "正在重装或停机，体检停了");  // 20261031 ZJH 告诉作业体检停了
            return false;                   // 20261031 ZJH 交回失败
        }
        const std::shared_ptr<assembly::AsmRuntime> pRt = pSnap->hashRuntimes.value(t.strStation);  // 20261031 ZJH 这个装配工位的运行时
        if (!pRt) {  // 20261031 ZJH 没在运行
            *pErr = QCoreApplication::translate("PrecisionWiring", "装配工位「%1」没在运行").arg(t.strStation);  // 20261031 ZJH 点名装配工位
            return false;  // 20261031 ZJH 交回失败
        }
        const assembly::AssemblyDef def = pSnap->hashDefs.value(t.strStation);  // 20261031 ZJH 快照里的装配定义
        const assembly::AsmPosition* pPos = nullptr;   // 20261012 ZJH 按位置工位名找（下标可能因方案改过而错位）
        // 20261031 ZJH 逐个位置找名字对上的
        for (const assembly::AsmPosition& pos : def.vecPositions) {
            if (pos.strStation == t.strPosStation) pPos = &pos;                 // 20261031 ZJH 名字对上就是它
        }
        if (!pPos) {  // 20261031 ZJH 找不到这个位置工位
            // 20261031 ZJH 点名装配工位与位置工位
            *pErr = QCoreApplication::translate("PrecisionWiring", "装配工位「%1」里没有位置工位「%2」").arg(t.strStation, t.strPosStation);
            return false;  // 20261031 ZJH 交回失败
        }
        align::IPositionPort* pPort = pRt->positionPort();  // 20261031 ZJH 运行时的位置端口
        if (!pPort) {      // 20261031 ZJH 没接位置端口
            *pErr = QCoreApplication::translate("PrecisionWiring", "装配工位没有接位置端口");  // 20261031 ZJH 说明原因
            return false;  // 20261031 ZJH 交回失败
        }
        // 20261012 ZJH 拍照时的轴位（像素 → 平台要用；没有运动 = 0）。只在有标定时读；读失败不让这一拍失败（第 2 步只要像素），
        // 记下原因、平台坐标不给（要平台坐标的走位步据此报出原因）
        align::CalibInfo calib;
        const bool bCalib = pRt->calib().calibFor(pPos->strCamera, assembly::asmCalibRoleOf(def, *pPos), &calib, pPos->eMount) && calib.bValid;   // 20261014 ZJH Q10b-T6 带安装方式
        align::Axis3 axis;    // 20261031 ZJH 拍照时的轴位，没有运动时保持 0
        QString strAxisWhy;   // 20261012 ZJH 读轴位失败的原因（空 = 读到了 / 不用读）
        if (bCalib) {         // 20261031 ZJH 有标定才读轴位
            if (assembly::IAsmMotion* pMotion = pRt->motion()) {  // 20261031 ZJH 有运动输出才读
                QString strAxisErr;  // 20261031 ZJH 读轴位失败的原因
                if (!pMotion->currentAxis(&axis, &strAxisErr)) {  // 20261031 ZJH 读轴位失败：只记原因，不让这一拍失败
                    // 20261031 ZJH 平台坐标那一栏据此说明原因
                    strAxisWhy = QCoreApplication::translate("PrecisionWiring", "读当前轴位失败：%1").arg(strAxisErr);
                }
            }
        }
        align::PosRequest q;  // 20261031 ZJH 发给位置端口的一次拍照请求
        q.nPosition = 0;      // 20261031 ZJH 只拍一个位置，序号 0
        q.strStation = pPos->strStation;  // 20261031 ZJH 位置工位名
        q.strMarkNode = pPos->strMarkNode;  // 20261031 ZJH 定位节点名
        q.bDiagnostic = true;        // 20261012 ZJH 诊断拍照：位置工位不发布
        // 20261012 ZJH 位置上挂了影响回复卡槽：按标定走位的阶段拍——卡槽一个都不跑（体检走位时工件不在正常位置，卡槽判什么都是噪声，
        // 还拖慢第 2 步的几十次重复）。没有卡槽的位置工位里没有拍照阶段节点，不能下发
        if (!assembly::slotsAt(def, pPos->strName, assembly::AsmSlotMode::Affect).isEmpty()) {
            // 20261031 ZJH 下发拍照阶段为标定走位，卡槽不跑
            q.vecOverrides.push_back(align::PosOverride{assembly::slotnode::kShotPhase, QStringLiteral("phase"), static_cast<int>(assembly::AsmShot::Calib)});
        }
        // 20261014 ZJH Q10c 评审 B-I1：采集序列与拍照阶段同一口径——这一拍按标定走位拍，就用标定走位那条序列（背光、改曝光才看得见 Mark 时，
        // 不带它体检拍的是另一种成像）；图像名 = 位置名（同生产拍照）
        q.strAcqSequence = def.liveAcqSequences().value(static_cast<int>(assembly::AsmShot::Calib));
        q.strImage = pPos->strName;   // 20261014 ZJH 图像名 = 位置名（序列里取同名那张）
        QVector<align::PosResult> vecRes;  // 20261031 ZJH 端口回的结果
        QString strPortErr;                // 20261031 ZJH 端口报的原因
        // 20261031 ZJH 拍照并搜索 Mark，拆工位旗置位时端口自行收场
        const bool bSnapped = pPort->snapAndSearch({q}, &vecRes, m_bClosing, kCaptureTimeoutMs, &strPortErr);
        if (!bSnapped || vecRes.isEmpty()) {  // 20261031 ZJH 拍照没成或没回结果
            *pErr = QCoreApplication::translate("PrecisionWiring", "拍照没成：%1").arg(strPortErr);  // 20261031 ZJH 带上端口的原因
            return false;                     // 20261031 ZJH 交回失败
        }
        const align::PosResult& r = vecRes.first();  // 20261031 ZJH 只发了一个请求，取第一条
        if (!r.bOk) {  // 20261031 ZJH Mark 没找到
            *pErr = QCoreApplication::translate("PrecisionWiring", "没找到 Mark：%1").arg(r.strErr);  // 20261031 ZJH 带上定位的原因
            return false;  // 20261031 ZJH 交回失败
        }
        pShot->dPxX = r.dX;  // 20261031 ZJH 像素 X
        pShot->dPxY = r.dY;  // 20261031 ZJH 像素 Y
        // 20261012 ZJH 平台坐标：运行同一换算（AsmPipeline 的 imageToPlatform，传统标定方式）
        if (!bCalib) {       // 20261031 ZJH 没标定：平台坐标不给
            // 20261031 ZJH 说明先做九点标定
            pShot->strPlatWhy = QCoreApplication::translate("PrecisionWiring", "这个位置没有标定（先做九点标定）");
        } else if (!strAxisWhy.isEmpty()) {  // 20261031 ZJH 读轴位失败：平台坐标不给
            pShot->strPlatWhy = strAxisWhy;  // 20261031 ZJH 照搬读轴位的原因
        } else {  // 20261031 ZJH 有标定且读到轴位：换成平台坐标
            align::CoordPos img;             // 20261031 ZJH 图像坐标
            img.vPos = align::Vec2{r.dX, r.dY};  // 20261031 ZJH Mark 的像素位置
            align::CoordPos pos;                 // 20261031 ZJH 换出来的平台坐标
            // 20261014 ZJH Q10b-T6 按这个位置的相机安装换（随动 / 眼在手上）
            // 20261031 ZJH 按这个位置的标定与平台把像素换成平台坐标
            const align::AlignStatus eConv = align::imageToPlatform(calib, assembly::asmPlatformFor(def, *pPos), align::CalibMarkPatternMode::Traditional, img, axis, &pos);
            if (eConv == align::AlignStatus::Ok) {  // 20261031 ZJH 换成了
                pShot->bPlat = true;                // 20261031 ZJH 平台坐标有效
                pShot->dPlatX = pos.vPos.dX;        // 20261031 ZJH 平台 X
                pShot->dPlatY = pos.vPos.dY;        // 20261031 ZJH 平台 Y
            } else {  // 20261031 ZJH 换算失败
                // 20261031 ZJH 带上状态码说明原因
                pShot->strPlatWhy = QCoreApplication::translate("PrecisionWiring", "像素换平台坐标失败（%1）").arg(static_cast<int>(eConv));
            }
        }
        return true;  // 20261031 ZJH 这一拍成了（平台坐标有没有看 bPlat）
    };
    // 20261012 ZJH 评审 A-I3 / B-I4：第 3 步对装配位置经位置端口诊断拍——带当前品种（定位节点用对的模板）、位置上有影响回复卡槽时
    // 照生产下发拍照阶段，卡槽里的拟合工具才过阶段门：来料预检（阶段 1）的按角色拍（目标位置拍目标、对象位置拍对象），
    // 贴后质检（阶段 4）的按复检拍；两种都有就拍两次、合起来。额外回传残差节点的标量
    h.fnSnapDiagRun = [this](const ui::PrecisionTarget& t, const QStringList& lstNodes, QVariantMap* pScalars, QString* pErr) {
        const std::shared_ptr<const Snapshot> pSnap = snapshot();  // 20261031 ZJH 作业线程只读快照
        if (!pSnap || m_bClosing.load()) {  // 20261031 ZJH 快照作废或正在拆工位
            *pErr = QCoreApplication::translate("PrecisionWiring", "正在重装或停机，体检停了");  // 20261031 ZJH 告诉作业体检停了
            return false;                   // 20261031 ZJH 交回失败
        }
        const std::shared_ptr<assembly::AsmRuntime> pRt = pSnap->hashRuntimes.value(t.strStation);  // 20261031 ZJH 这个装配工位的运行时
        if (!pRt) {  // 20261031 ZJH 没在运行
            *pErr = QCoreApplication::translate("PrecisionWiring", "装配工位「%1」没在运行").arg(t.strStation);  // 20261031 ZJH 点名装配工位
            return false;  // 20261031 ZJH 交回失败
        }
        const assembly::AssemblyDef def = pSnap->hashDefs.value(t.strStation);  // 20261031 ZJH 快照里的装配定义
        const assembly::AsmPosition* pPos = nullptr;   // 20261012 ZJH 按位置工位名找
        // 20261031 ZJH 逐个位置找名字对上的
        for (const assembly::AsmPosition& pos : def.vecPositions) {
            if (pos.strStation == t.strPosStation) pPos = &pos;                 // 20261031 ZJH 名字对上就是它
        }
        if (!pPos) {  // 20261031 ZJH 找不到这个位置工位
            // 20261031 ZJH 点名装配工位与位置工位
            *pErr = QCoreApplication::translate("PrecisionWiring", "装配工位「%1」里没有位置工位「%2」").arg(t.strStation, t.strPosStation);
            return false;  // 20261031 ZJH 交回失败
        }
        align::IPositionPort* pPort = pRt->positionPort();  // 20261031 ZJH 运行时的位置端口
        if (!pPort) {      // 20261031 ZJH 没接位置端口
            *pErr = QCoreApplication::translate("PrecisionWiring", "装配工位没有接位置端口");  // 20261031 ZJH 说明原因
            return false;  // 20261031 ZJH 交回失败
        }
        const QVector<assembly::AsmSlot> vecAffect = assembly::slotsAt(def, pPos->strName, assembly::AsmSlotMode::Affect);   // 20261012 ZJH 位置上的影响回复卡槽
        QStringList lstRole;      // 20261012 ZJH 按角色那一拍回传的（来料预检卡槽里的、不在卡槽里的）
        QStringList lstRecheck;   // 20261012 ZJH 按复检那一拍回传的（贴后质检卡槽里的）
        // 20261031 ZJH 把要回传的节点按贴后质检卡槽与否分到两拍
        for (const QString& strNode : lstNodes) {
            bool bRecheck = false;   // 20261012 ZJH 这个节点是不是贴后质检卡槽
            // 20261031 ZJH 在影响回复卡槽里找这个节点
            for (const assembly::AsmSlot& s : vecAffect) {
                if (s.strName == strNode && s.nStage == 4) bRecheck = true;  // 20261031 ZJH 阶段 4 就是贴后质检
            }
            if (bRecheck) lstRecheck << strNode;  // 20261031 ZJH 贴后质检：复检那一拍
            else lstRole << strNode;              // 20261031 ZJH 其余：按角色那一拍
        }
        pScalars->clear();                        // 20261031 ZJH 先清空，两拍的结果合进来
        // 20261012 ZJH 一拍：返回假 = 拍照没成，或 Mark 没找到且一个数都没回（*pErr 说明）
        const auto fnShot = [&](const QStringList& lstCapture, assembly::AsmShot eShot) -> bool {
            align::PosRequest q;                  // 20261031 ZJH 这一拍的请求
            q.nPosition = 0;                      // 20261031 ZJH 只拍一个位置，序号 0
            q.strStation = pPos->strStation;      // 20261031 ZJH 位置工位名
            q.strMarkNode = pPos->strMarkNode;    // 20261031 ZJH 定位节点名
            q.bDiagnostic = true;             // 20261012 ZJH 诊断：位置工位不发布
            q.lstExtraCapture = lstCapture;   // 20261012 ZJH 额外回传残差节点
            if (!vecAffect.isEmpty()) {       // 20261012 ZJH 有卡槽才有拍照阶段节点（同 capturePositions 的条件）
                // 20261031 ZJH 下发拍照阶段
                q.vecOverrides.push_back(align::PosOverride{assembly::slotnode::kShotPhase, QStringLiteral("phase"), static_cast<int>(eShot)});
            }
            // 20261014 ZJH Q10c 评审 B-I1：这一拍按哪个阶段拍就用那个阶段的采集序列（同生产拍照；没设 = 基本）
            q.strAcqSequence = def.liveAcqSequences().value(static_cast<int>(eShot));
            q.strImage = pPos->strName;   // 20261014 ZJH 图像名 = 位置名（序列里取同名那张）
            QVector<align::PosResult> vecRes;  // 20261031 ZJH 端口回的结果
            QString strPortErr;                // 20261031 ZJH 端口报的原因
            // 20261031 ZJH 拍照并搜索，没成或没回结果
            if (!pPort->snapAndSearch({q}, &vecRes, m_bClosing, kCaptureTimeoutMs, &strPortErr) || vecRes.isEmpty()) {
                // 20261031 ZJH 带上端口的原因
                *pErr = QCoreApplication::translate("PrecisionWiring", "拍照没成：%1").arg(strPortErr);
                return false;   // 20261012 ZJH 返回：拍照没成
            }
            const align::PosResult& r = vecRes.first();  // 20261031 ZJH 只发了一个请求，取第一条
            if (r.mapScalars.isEmpty() && !r.bOk) {   // 20261012 ZJH 一个数都没回、Mark 也没找到：说 Mark
                // 20261031 ZJH 带上定位的原因
                *pErr = QCoreApplication::translate("PrecisionWiring", "没找到 Mark：%1").arg(r.strErr);
                return false;   // 20261012 ZJH 返回：Mark 没找到
            }
            // 20261031 ZJH 回传的标量合进总表
            for (auto it = r.mapScalars.cbegin(); it != r.mapScalars.cend(); ++it) pScalars->insert(it.key(), it.value());
            return true;   // 20261012 ZJH 返回：这一拍回来了
        };
        // 20261012 ZJH Q9b-T5：标定点不许挂卡槽（定义校验拒），没有拍照阶段节点、阶段不下发
        // 20261013 ZJH Q9c-T6 裁定 Q9c-R17：料位置按「拾取」拍（生产里料只在拾取段拍；原来按【二值】当成拍对象，开的门对、阶段说法错）
        const assembly::AsmShot eRoleShot = pPos->eRole == assembly::AsmRole::Target ? assembly::AsmShot::Target
                                            : pPos->eRole == assembly::AsmRole::Part ? assembly::AsmShot::Pick
                                                                                     : assembly::AsmShot::Object;
        // 20261031 ZJH 按角色那一拍：有要回传的才拍
        if (!lstRole.isEmpty() && !fnShot(lstRole, eRoleShot)) return false;
        // 20261031 ZJH 复检那一拍：有要回传的才拍
        if (!lstRecheck.isEmpty() && !fnShot(lstRecheck, assembly::AsmShot::Recheck)) return false;
        return true;   // 20261012 ZJH 返回：拍完了（各节点出没出数由第 3 步逐个看）
    };
    // 20261031 ZJH 借中枢：体检期间独占装配工位的触发
    h.fnBorrow = [this](const QString& strAsm, QString* pErr) {
        const std::shared_ptr<const Snapshot> pSnap = snapshot();  // 20261031 ZJH 作业线程只读快照
        assembly::AsmTriggerHub* pHub = pSnap ? pSnap->hashHubs.value(strAsm, nullptr) : nullptr;  // 20261031 ZJH 这个装配工位的触发中枢
        if (!pHub || m_bClosing.load()) {  // 20261031 ZJH 没中枢或正在拆工位
            *pErr = QCoreApplication::translate("PrecisionWiring", "装配工位「%1」没在运行").arg(strAsm);    // 20261031 ZJH 点名装配工位
            return false;                  // 20261031 ZJH 交回失败
        }
        return pHub->borrow(QCoreApplication::translate("PrecisionWiring", "精度体检"), pErr);   // 20261012 ZJH 借出期间 PLC / 手动动作回忙并点名
    };
    // 20261031 ZJH 还中枢：借的人名与借时相同
    h.fnGiveBack = [this](const QString& strAsm) {
        const std::shared_ptr<const Snapshot> pSnap = snapshot();                     // 20261031 ZJH 作业线程只读快照
        // 20261031 ZJH 有中枢才还
        if (assembly::AsmTriggerHub* pHub = pSnap ? pSnap->hashHubs.value(strAsm, nullptr) : nullptr) {
            pHub->giveBack(QCoreApplication::translate("PrecisionWiring", "精度体检"));   // 20261012 ZJH 认人还（与借时同名）
        }
    };
    // 20261031 ZJH 读装配工位当前轴位
    h.fnCurrentAxis = [this](const QString& strAsm, align::Axis3* pAxis, QString* pErr) {
        const std::shared_ptr<const Snapshot> pSnap = snapshot();  // 20261031 ZJH 作业线程只读快照
        const std::shared_ptr<assembly::AsmRuntime> pRt = pSnap ? pSnap->hashRuntimes.value(strAsm) : nullptr;  // 20261031 ZJH 这个装配工位的运行时
        assembly::IAsmMotion* pMotion = pRt ? pRt->motion() : nullptr;  // 20261031 ZJH 运行时的运动输出
        if (!pMotion) {  // 20261031 ZJH 没有运动输出
            *pErr = QCoreApplication::translate("PrecisionWiring", "装配工位「%1」没有运动输出").arg(strAsm);               // 20261031 ZJH 点名装配工位
            return false;  // 20261031 ZJH 交回失败
        }
        return pMotion->currentAxis(pAxis, pErr);  // 20261031 ZJH 交回读轴位的结论
    };
    // 20261012 ZJH 评审 B-S2 / A-M13：这一下能不能走，不动平台——
    //   · 单次移动防撞限位：同生产下发前的 isAxisMoveOverRun(C, def.limits)，C 是显示口径的平台增量（×轴向、XDPY 翻 Y），
    //     按起始轴位算（这一下离起点多远）。生产缺省 ±5 mm / ±5°；体检第 7 步的 XY 跟随量约 |P0|·θ 是隐含的，操作者看不到；
    //   · 物理平台（UVW / θXY）：逆解转得到才走（同运动输出 AsmStageMotion 的判据）
    const auto fnCheck = [this](const QString& strAsm, const align::Axis3& axisStart, double dDx, double dDy, double dDDeg, QString* pErr) -> bool {
        const std::shared_ptr<const Snapshot> pSnap = snapshot();  // 20261031 ZJH 作业线程只读快照
        if (!pSnap || !pSnap->hashDefs.contains(strAsm)) {         // 20261031 ZJH 快照作废或没有这个装配工位的定义
            *pErr = QCoreApplication::translate("PrecisionWiring", "装配工位「%1」没在运行").arg(strAsm);  // 20261031 ZJH 点名装配工位
            return false;   // 20261012 ZJH 返回：没有定义可核
        }
        const assembly::AssemblyDef def = pSnap->hashDefs.value(strAsm);  // 20261031 ZJH 快照里的装配定义
        const align::Pose poseC = align::platformOffsetDisplay(align::Pose{dDx, dDy, dDDeg}, def.platform, align::Vec2{0.0, 0.0});   // 20261012 ZJH 显示口径的增量
        if (align::isAxisMoveOverRun(poseC, def.limits)) {                // 20261031 ZJH 超出单次移动限位
            const auto fnN = [](double d) { return QString::number(d, 'f', 3); };  // 20261031 ZJH 数字统一 3 位小数
            // 20261031 ZJH 点名要走的量与限位范围
            *pErr = QCoreApplication::translate("PrecisionWiring", "要走 X %1 mm、Y %2 mm、转 %3°，超出这个装配工位的单次移动限位（X %4～%5 mm、Y %6～%7 mm、转 %8～%9°）")
                        .arg(fnN(poseC.dX), fnN(poseC.dY), fnN(poseC.dDeg), fnN(def.limits.dMinX), fnN(def.limits.dMaxX), fnN(def.limits.dMinY),
                             fnN(def.limits.dMaxY), fnN(def.limits.dMinD), fnN(def.limits.dMaxD));
            return false;   // 20261012 ZJH 返回：超限
        }
        align::Axis3 target;   // 20261012 ZJH 目标轴位（与走位同一条换算）
        const align::AlignStatus st = align::absoluteTargetAxis(align::Pose{dDx, dDy, dDDeg}, axisStart, def.platform, align::OutputReverseFlags{}, &target);  // 20261031 ZJH 起始轴位加平台增量换成绝对目标轴位
        if (st != align::AlignStatus::Ok) {  // 20261031 ZJH 换算失败
            *pErr = QCoreApplication::translate("PrecisionWiring", "换算目标轴位失败（%1）").arg(static_cast<int>(st));  // 20261031 ZJH 带上状态码
            return false;   // 20261012 ZJH 返回：换算不出
        }
        if (def.stage.eKind != align::StageKind::Xyd) {   // 20261012 ZJH 物理平台：逆解转得到才走
            const align::Pose pose{target.dX, target.dY, target.dD};  // 20261031 ZJH 目标轴位当位姿
            align::AxisVec axes;  // 20261031 ZJH 逆解出的各轴
            const align::AlignStatus eInv = align::stageInverse(def.stage, pose, &axes);  // 20261031 ZJH 物理平台逆解
            if (eInv != align::AlignStatus::Ok) {                     // 20261031 ZJH 逆解不出
                *pErr = assembly::asmStageInverseError(def.stage, pose, eInv);            // 20261031 ZJH 说明哪一轴转不到
                return false;   // 20261012 ZJH 返回：转不到
            }
        }
        return true;   // 20261012 ZJH 返回：能走
    };
    h.fnCheckMove = fnCheck;  // 20261031 ZJH 交给作业做走位前预检
    // 20261031 ZJH 走平台：按起始轴位加增量走到绝对位置，等到位
    h.fnMovePlatform = [this, fnCheck](const QString& strAsm, const align::Axis3& axisStart, double dDx, double dDy, double dDDeg, QString* pErr) {
        const std::shared_ptr<const Snapshot> pSnap = snapshot();  // 20261031 ZJH 作业线程只读快照
        const std::shared_ptr<assembly::AsmRuntime> pRt = pSnap ? pSnap->hashRuntimes.value(strAsm) : nullptr;  // 20261031 ZJH 这个装配工位的运行时
        assembly::IAsmMotion* pMotion = pRt ? pRt->motion() : nullptr;  // 20261031 ZJH 运行时的运动输出
        if (!pMotion) {  // 20261031 ZJH 没有运动输出
            *pErr = QCoreApplication::translate("PrecisionWiring", "装配工位「%1」没有运动输出").arg(strAsm);               // 20261031 ZJH 点名装配工位
            return false;  // 20261031 ZJH 交回失败
        }
        const assembly::AssemblyDef def = pSnap->hashDefs.value(strAsm);  // 20261031 ZJH 快照里的装配定义
        // 20261012 ZJH 平台坐标系里的增量 → 绝对轴位：与闭环对位的输出同一条（轴向、直线驱动 D、XDPY 翻 Y）
        align::Axis3 target;  // 20261031 ZJH 绝对目标轴位
        // 20261031 ZJH 增量换成绝对目标轴位
        const align::AlignStatus st = align::absoluteTargetAxis(align::Pose{dDx, dDy, dDDeg}, axisStart, def.platform, align::OutputReverseFlags{}, &target);
        if (st != align::AlignStatus::Ok) {  // 20261031 ZJH 换算失败
            *pErr = QCoreApplication::translate("PrecisionWiring", "换算目标轴位失败（%1）").arg(static_cast<int>(st));  // 20261031 ZJH 带上状态码
            return false;                    // 20261031 ZJH 交回失败
        }
        // 20261012 ZJH 回起点（增量全 0）用恒假的停止旗：拆工位时也要走完，平台不能停在半路
        const bool bReturn = dDx == 0.0 && dDy == 0.0 && dDDeg == 0.0;
        // 20261012 ZJH 评审 B-S2：除回起点外先核限位与平台转得到（作业已预检；这里兜底，走位钩子自己也不放超限的那一下）
        if (!bReturn && !fnCheck(strAsm, axisStart, dDx, dDy, dDDeg, pErr)) return false;
        // 20261012 ZJH 评审 B-M5：等到位的上限用装配定义里的（同生产运动输出）；没给按缺省
        const int nTimeoutMs = def.motion.nTimeoutMs > 0 ? def.motion.nTimeoutMs : kMoveTimeoutMs;
        bool bTimeout = false;  // 20261031 ZJH 是不是等到位超时
        QString strMove;        // 20261031 ZJH 运动输出报的原因
        // 20261031 ZJH 走到目标并等到位，回起点时用恒假的停止旗
        if (!pMotion->moveAbsolute(target, nTimeoutMs, bReturn ? &m_bNeverStop : &m_bClosing, &bTimeout, &strMove)) {
            // 20261031 ZJH 超时注明等了多久，否则照搬运动输出的原因
            *pErr = bTimeout ? QCoreApplication::translate("PrecisionWiring", "走位超时（%1 ms）：%2").arg(nTimeoutMs).arg(strMove) : strMove;
            return false;       // 20261031 ZJH 交回失败
        }
        return true;            // 20261031 ZJH 走到了
    };
    // 20261031 ZJH 标定残差：装配位置读运行时标定库，检测工位读标定文件
    h.fnCalibResidual = [this](const ui::PrecisionTarget& t, ui::PrecisionCalibResidual* pOut, QString* pErr) {
        const std::shared_ptr<const Snapshot> pSnap = snapshot();  // 20261031 ZJH 作业线程只读快照
        if (!pSnap) {  // 20261031 ZJH 快照作废
            *pErr = QCoreApplication::translate("PrecisionWiring", "正在重装或停机，体检停了");  // 20261031 ZJH 告诉作业体检停了
            return false;       // 20261031 ZJH 交回失败
        }
        if (t.isAssembly()) {   // 20261012 ZJH 装配：运行时标定库里这个位置（相机 / 用途）的逐点残差
            const std::shared_ptr<assembly::AsmRuntime> pRt = pSnap->hashRuntimes.value(t.strStation);  // 20261031 ZJH 这个装配工位的运行时
            const assembly::AssemblyDef def = pSnap->hashDefs.value(t.strStation);                      // 20261031 ZJH 快照里的装配定义
            const assembly::AsmPosition* pPos = nullptr;  // 20261031 ZJH 要找的位置
            // 20261031 ZJH 逐个位置找名字对上的
            for (const assembly::AsmPosition& pos : def.vecPositions) {
                if (pos.strStation == t.strPosStation) pPos = &pos;  // 20261031 ZJH 名字对上就是它
            }
            align::CalibInfo calib;  // 20261031 ZJH 这个位置的标定
            if (!pRt || !pPos || !pRt->calib().calibFor(pPos->strCamera, assembly::asmCalibRoleOf(def, *pPos), &calib, pPos->eMount) || !calib.bValid) {   // 20261014 ZJH Q10b-T6 带安装方式
                *pErr = QCoreApplication::translate("PrecisionWiring", "这个位置还没标定");  // 20261031 ZJH 没标定或标定无效
                return false;        // 20261031 ZJH 交回失败
            }
            assembly::AsmCalibExtra ex;  // 20261031 ZJH 标定附带的残差与图幅
            pRt->calib().extraFor(pPos->strCamera, assembly::asmCalibRoleOf(def, *pPos), &ex);  // 20261031 ZJH 按相机与用途取附带信息
            if (ex.vecResidual.isEmpty() && ex.dMaxResidual <= 0.0) {  // 20261031 ZJH 既没逐点残差也没最大值
                // 20261031 ZJH 旧版标定：说明重标才有
                *pErr = QCoreApplication::translate("PrecisionWiring", "这份标定没存残差（旧版标定）：重标一次才有");
                return false;                // 20261031 ZJH 交回失败
            }
            double dMax = ex.dMaxResidual;   // 20261012 ZJH 最大残差（mm）；没存最大值时按逐点算
            double dSq = 0.0;                // 20261031 ZJH 残差平方和（求均方根用）
            // 20261031 ZJH 逐点累计最大值与平方和
            for (double d : ex.vecResidual) {
                dMax = std::max(dMax, std::fabs(d));  // 20261031 ZJH 取绝对值最大
                dSq += d * d;                // 20261031 ZJH 累加平方
            }
            pOut->dMaxUm = dMax * 1000.0;    // 20261031 ZJH mm 换成 um
            if (!ex.vecResidual.isEmpty()) pOut->dRmsUm = std::sqrt(dSq / ex.vecResidual.size()) * 1000.0;  // 20261031 ZJH 有逐点值才算均方根
            pOut->nPoints = static_cast<int>(ex.vecResidual.size());  // 20261031 ZJH 参与的点数
            // 20261031 ZJH 来源说明：标定键与标定时刻
            pOut->strSource = QCoreApplication::translate("PrecisionWiring", "九点标定 · %1 · %2")
                                  .arg(assembly::AsmCalibStore::keyOf(pPos->strCamera, assembly::asmCalibRoleOf(def, *pPos)),
                                       ex.nTsMs > 0 ? QDateTime::fromMSecsSinceEpoch(ex.nTsMs).toString(QStringLiteral("yyyy-MM-dd HH:mm"))
                                                    : QCoreApplication::translate("PrecisionWiring", "没记时间"));
            return true;  // 20261031 ZJH 读到了
        }
        const QString strFile = pSnap->hashCalibFiles.value(t.strStation);   // 20261012 ZJH 检测工位：标定文件里的残差
        if (strFile.isEmpty()) {  // 20261031 ZJH 检测工位没标定
            *pErr = QCoreApplication::translate("PrecisionWiring", "工位「%1」没有标定").arg(t.strStation);  // 20261031 ZJH 点名工位
            return false;         // 20261031 ZJH 交回失败
        }
        vision::CalibTable tab;   // 20261031 ZJH 标定表
        if (!tab.load(strFile, pErr)) return false;  // 20261031 ZJH 读不了：原因已写进 *pErr
        QString strResSource;   // 20261111 ZJH 评审 I2：残差来自哪一层
        const vision::CalibResidual& r = precisionResidualOf(tab, &strResSource);  // 20261031 ZJH 文件里存的残差（20261111 ZJH 有内参层取内参层的）
        if (!r.valid()) {         // 20261031 ZJH 没存残差
            *pErr = QCoreApplication::translate("PrecisionWiring", "这份标定没存残差");  // 20261031 ZJH 说明原因
            return false;         // 20261031 ZJH 交回失败
        }
        pOut->dMaxUm = r.dMaxMm * 1000.0;  // 20261031 ZJH mm 换成 um
        pOut->dRmsUm = r.dRmsMm * 1000.0;  // 20261031 ZJH mm 换成 um
        pOut->nPoints = r.nCount;          // 20261031 ZJH 参与的点数
        pOut->strSource = QStringLiteral("%1 · %2").arg(strResSource, QFileInfo(strFile).fileName());   // i18n: skip（拼接）
        return true;                       // 20261031 ZJH 读到了
    };
    // 20261012 ZJH Q9b-T5 第 6 步自动步长：这个位置的视野 = 标定附带的图幅 × 分辨率（标定 H 左上 2×2 行列式绝对值开方，mm / px）
    h.fnFieldOfView = [this](const ui::PrecisionTarget& t, ui::PrecisionFov* pOut, QString* pErr) {
        const std::shared_ptr<const Snapshot> pSnap = snapshot();  // 20261031 ZJH 作业线程只读快照
        if (!pSnap || !t.isAssembly()) {  // 20261031 ZJH 快照作废或不是装配位置
            *pErr = QCoreApplication::translate("PrecisionWiring", "只有装配位置有标定附带的图幅");  // 20261031 ZJH 说明原因
            return false;                 // 20261031 ZJH 交回失败
        }
        const std::shared_ptr<assembly::AsmRuntime> pRt = pSnap->hashRuntimes.value(t.strStation);  // 20261031 ZJH 这个装配工位的运行时
        const assembly::AssemblyDef def = pSnap->hashDefs.value(t.strStation);                      // 20261031 ZJH 快照里的装配定义
        const assembly::AsmPosition* pPos = nullptr;   // 20261012 ZJH 按位置工位名找
        // 20261031 ZJH 逐个位置找名字对上的
        for (const assembly::AsmPosition& pos : def.vecPositions) {
            if (pos.strStation == t.strPosStation) pPos = &pos;  // 20261031 ZJH 名字对上就是它
        }
        if (!pRt || !pPos) {  // 20261031 ZJH 没在运行或找不到位置
            *pErr = QCoreApplication::translate("PrecisionWiring", "装配工位「%1」没在运行").arg(t.strStation);  // 20261031 ZJH 点名装配工位
            return false;     // 20261031 ZJH 交回失败
        }
        const assembly::AsmRole eRole = assembly::asmCalibRoleOf(def, *pPos);   // 20261012 ZJH 标定点按相机的生产用途
        align::CalibInfo info;  // 20261031 ZJH 这个位置的标定
        assembly::AsmCalibExtra ex;  // 20261031 ZJH 标定附带的图幅
        if (!pRt->calib().calibFor(pPos->strCamera, eRole, &info, pPos->eMount) || !info.bValid) {   // 20261014 ZJH Q10b-T6 带安装方式
            *pErr = QCoreApplication::translate("PrecisionWiring", "这个位置还没标定");                      // 20261031 ZJH 没标定
            return false;            // 20261031 ZJH 交回失败
        }
        pRt->calib().extraFor(pPos->strCamera, eRole, &ex);  // 20261031 ZJH 取标定附带的图幅
        if (ex.nImageW <= 0 || ex.nImageH <= 0) {            // 20261031 ZJH 没记图幅
            *pErr = QCoreApplication::translate("PrecisionWiring", "这份标定没记图幅（重标一次才有）");                     // 20261031 ZJH 说明重标才有
            return false;  // 20261031 ZJH 交回失败
        }
        const double dDet = std::fabs(info.h.arrH[0] * info.h.arrH[4] - info.h.arrH[1] * info.h.arrH[3]);   // 20261012 ZJH 每像素的面积（mm²）
        if (!(dDet > 0.0) || !std::isfinite(dDet)) {  // 20261031 ZJH 行列式非正或不是有限数
            *pErr = QCoreApplication::translate("PrecisionWiring", "这份标定的 H 退化");  // 20261031 ZJH 说明 H 退化
            return false;  // 20261031 ZJH 交回失败
        }
        pOut->nImageW = ex.nImageW;  // 20261031 ZJH 图幅宽（像素）
        pOut->nImageH = ex.nImageH;  // 20261031 ZJH 图幅高（像素）
        pOut->dMmPerPx = std::sqrt(dDet);  // 20261031 ZJH 每像素边长（mm）
        return true;                       // 20261031 ZJH 算出来了
    };
    // 20261012 ZJH Q9b-T5 视野取不到时的退路：「标定走位」节点的 X / Y 步长（运行时的参数镜像）
    h.fnCalibStep = [this](const QString& strAsm, double* pdX, double* pdY) {
        const std::shared_ptr<const Snapshot> pSnap = snapshot();                // 20261031 ZJH 作业线程只读快照
        const std::shared_ptr<assembly::AsmRuntime> pRt = pSnap ? pSnap->hashRuntimes.value(strAsm) : nullptr;  // 20261031 ZJH 这个装配工位的运行时
        if (!pRt) return false;  // 20261031 ZJH 没在运行：没有退路
        const abi::ParamSet ps = pRt->nodeParams(assembly::trunk::kCalibWalk);   // 20261012 ZJH 参数镜像
        *pdX = ps.value(QStringLiteral("stepX"), 0.2).toDouble();                // 20261031 ZJH X 步长（mm），缺省 0.2
        *pdY = ps.value(QStringLiteral("stepY"), 0.2).toDouble();                // 20261031 ZJH Y 步长（mm），缺省 0.2
        return *pdX > 0.0 && *pdY > 0.0;  // 20261031 ZJH 两个步长都为正才算取到
    };
    // 20261031 ZJH 板标定数据：只认标定板方式的标定文件
    h.fnPlateCalib = [this](const QString& strStation, vision::CalibPlateData* pPlate, QString* pErr) {
        const std::shared_ptr<const Snapshot> pSnap = snapshot();  // 20261031 ZJH 作业线程只读快照
        const QString strFile = pSnap ? pSnap->hashCalibFiles.value(strStation) : QString();  // 20261031 ZJH 这个工位的标定文件
        if (strFile.isEmpty()) {  // 20261031 ZJH 没标定
            *pErr = QCoreApplication::translate("PrecisionWiring", "工位「%1」没有标定").arg(strStation);  // 20261031 ZJH 点名工位
            return false;         // 20261031 ZJH 交回失败
        }
        vision::CalibTable tab;   // 20261031 ZJH 标定表
        if (!tab.load(strFile, pErr)) return false;  // 20261031 ZJH 读不了：原因已写进 *pErr
        if (!tab.hasIntrinsics()) {  // 20261111 ZJH 没有内参层（两层共存后：只要有内参层，不论还有没有映射层都用它）
            // 20261031 ZJH 点名工位与实际的标定方式
            *pErr = QCoreApplication::translate("PrecisionWiring", "工位「%1」不是标定板标定（%2）").arg(strStation, vision::calibModeToString(tab.mode()));
            return false;  // 20261031 ZJH 交回失败
        }
        *pPlate = tab.plate();  // 20261031 ZJH 交出板标定数据
        return true;            // 20261031 ZJH 取到了
    };
    return h;   // 20261012 ZJH 返回作业钩子
}

// 20261111 ZJH 评审 I2：体检第 6 步要的残差取哪一层
const vision::CalibResidual& precisionResidualOf(const vision::CalibTable& tab, QString* pSource) {
    if (tab.hasIntrinsics()) {   // 20261111 ZJH 有内参层：取内参层的重投影残差（映射层比例没有残差、九点的残差说的是另一回事）
        if (pSource) *pSource = vision::calibModeToString(vision::CalibMode::Plate);
        return tab.intrinsicsResidual();
    }
    if (pSource) *pSource = vision::calibModeToString(tab.mode());   // 20261111 ZJH 只有映射层：主层的
    return tab.residual();
}

// 20261031 ZJH 页面钩子：读方案的钩子在界面线程，作业钩子一起交给页面控制器
ui::PrecisionPageHooks PrecisionWiring::pageHooks(std::function<QString()> fnOperator,
                                                 std::function<void(const QString&, const QString&, const QString&)> fnAudit) {
    ui::PrecisionPageHooks h;  // 20261031 ZJH 要交回的页面钩子
    h.fnStations = [this] { return stations(); };  // 20261031 ZJH 工位清单
    h.fnAssetsDir = [this](const QString& s) { return assetsDirOf(s); };  // 20261031 ZJH 资产目录
    h.fnReportsDir = [this] { return m_strReportsDir; };                  // 20261031 ZJH 报告缺省目录
    h.fnOperator = std::move(fnOperator);    // 20261031 ZJH 操作人（组合根给）
    h.fnAudit = std::move(fnAudit);          // 20261031 ZJH 审计（组合根给）
    h.fnBeforeRun = [this] { prepare(); };   // 20261012 ZJH 开跑前拍快照（界面线程）
    // 20261012 ZJH 评审 B-M13：读方案的三个只在界面线程调（控制器开跑前算好、换成查表交给作业）
    h.fnContext = [this](const ui::PrecisionTarget& t) { return contextOf(t); };
    h.fnResidualKeys = [this](const QString& s) { return residualKeysOf(s); };  // 20261031 ZJH 残差键
    h.fnGoldenDir = [this](const QString& s) { return assetsDirOf(s); };        // 20261031 ZJH 金样目录就是资产目录
    h.job = jobHooks();  // 20261031 ZJH 作业钩子
    return h;   // 20261012 ZJH 返回页面钩子
}

}   // 20261012 ZJH namespace quartz::app
