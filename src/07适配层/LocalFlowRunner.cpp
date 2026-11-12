// 20260908 ZJH U1-d Task 2：LocalFlowRunner 实现——工作线程本地跑草稿流程、按拓扑键缓存实例、源图回填
#include "LocalFlowRunner.h"
#include "Clock.h"
#include "DisplayPack.h"
#include "ITool.h"
#include "CalibSet.h"     // 20261111 ZJH P4：按相机取标定 + 节点 → 来源相机
#include "CalibTable.h"   // 20260927 ZJH ③ P4：试跑注入本工位标定
#include "CrashGuard.h"   // 20260929 ZJH 规范审查 P0-8：试跑线程装崩溃守卫
#include "ExceptionText.h"  // 20260929 ZJH 规范审查 P0-6：试跑兜底取异常文本（认得 HALCON）
#include "HalconEngine.h"  // 20260928 ZJH HALCON 优化段 3：工作线程起跑时设 HALCON 线程预算
#include "Logger.h"       // 20260927 ZJH ③ P4：标定装不上时留一条警告
#include "PathExpand.h"   // 20260927 ZJH ③ P4：缓存键按解析后的路径算（与 CalibTable::load 同一规则）
#include "StationFrameSource.h"   // 20261111 ZJH enabledImageSourcesOf：吃主钉帧的「第一个图像源」与编辑器、运行画面同一份判定
#include <QDateTime>      // 20260927 ZJH ③ P4：缓存键带文件修改时间
#include <QFileInfo>
#include "ResultTable.h"
#include "RunContext.h"
#include <QMetaObject>
#include <QSet>   // 20260918 ZJH m_setRanPrev
#include <QThread>
#include <memory>

namespace quartz::ui {

namespace {
// 20260929 ZJH ③ 修复（P4-3）：输入帧的身份——单跑复用上一轮的表要同一帧。结果里带回的帧是请求帧的拷贝（元数据原样），
// 编辑器下一轮拿它当输入（预览冻在它上面）照样认得；没有帧与全零元数据同身份（文件来源不给帧、结果里给的是空白帧）。
// 工作图帧（调机图 / 钉图）用帧号记「第几张工作图」，换了工作图帧号就变（20261111 ZJH S5：原来这里写的 NodeSetupWindow::m_nWorkGen 已随窗口删除）。
// 多参数 arg 一次替换：相机名里就算带「%2」也不会被下一个 arg 吃掉
QString frameIdentity(const abi::Frame* pFrame) {
    if (!pFrame) return QStringLiteral("|0|0|0");   // 与全零元数据那一串相同
    // 20261031 ZJH 相机名、帧号、时间戳、件号用竖线连成一串
    return QStringLiteral("%1|%2|%3|%4").arg(pFrame->strCamera, QString::number(pFrame->nFrameId), QString::number(pFrame->nTsUs),
                                             QString::number(pFrame->nPartNo));
}

// 20261102 ZJH 钉图 P1：多个文件来源图像源各钉各的时，给各自那张帧打的相机名（挂进主帧的同组帧里，图像源按「相机」参数挑中它）。
// 带 '@' 与 '/'：现场相机名不会这么起，撞不上真相机；做成函数不做全局字符串（工作线程收尾时不碰静态析构）
QString pinCameraTag(const QString& strNode) {
    return QStringLiteral("@pin/") + strNode;   // 20261102 ZJH 按节点名，各不相同
}

// 20261102 ZJH 钉图 P1：这一轮真要跑的流程与帧。请求带 bPinFrame 且主帧有像素时，只在拷贝里把文件 / 文件夹来源的图像源改成相机来源
// （相机名空 = 主帧；表里另有自己那张的挂成打了标签的同组帧、相机名指过去；帧序号归 0），不碰方案，交回真。
// 不钉图时交回假、*pFlow / *pFrame 不动（调用方照旧用请求里的那两样，不白拷一份流程）
bool pinFlowAndFrame(const LocalRunRequest& req, vision::Flow* pFlow, abi::FramePtr* pFrame) {
    // 20261111 ZJH 多图像源调机图第 2 件：主钉帧（第一路的调机图）有没有像素——没有也不影响别的路：各路各自钉、互不依赖
    const bool bMainOk = req.pFrame && req.pFrame->hoImage.IsInitialized();
    // 20261111 ZJH 各路自己钉的那几张里有没有带像素的
    bool bAnyOwn = false;
    for (auto it = req.mapPinFrames.cbegin(); it != req.mapPinFrames.cend(); ++it) {
        if (it.value() && it.value()->hoImage.IsInitialized()) { bAnyOwn = true; break; }   // 20261111 ZJH 找到一张就够了
    }
    // 20261102 ZJH 没要钉、或主钉帧没像素（试跑的占位帧）且也没有哪一路自己钉了图：照旧，文件来源自己读盘
    if (!req.bPinFrame || (!bMainOk && !bAnyOwn)) return false;
    *pFlow = req.flow;     // 20261102 ZJH 在拷贝上改
    *pFrame = req.pFrame;  // 20261102 ZJH 缺省：主帧原样（20261111 ZJH 没有主钉帧时下面换成只挂各路自己那几张的空壳帧）
    std::vector<std::shared_ptr<const abi::Frame>> vecTagged;   // 20261102 ZJH 各钉各的那几张（打好标签）
    // 20261111 ZJH 多相机：流程里第一个「启用的」图像源吃主钉帧（与编辑器、运行画面认第一路同一份判定）；之后的没钉到自己的图就不许再吃它（见下）
    const QString strFirstSource = vision::enabledImageSourcesOf(*pFlow).value(0);
    // 20261102 ZJH 逐个图像源节点改来源
    for (vision::FlowNode& n : pFlow->nodes) {
        if (n.strType != QLatin1String("ImageSource")) continue;                       // 20261102 ZJH 只改图像源
        const bool bIsFirst = n.strName == strFirstSource;                             // 20261111 ZJH 这个是不是第一个（启用的）图像源
        const QString strSrc = n.params.value(QStringLiteral("source")).toString();    // 20261102 ZJH 它的来源键
        // 20261111 ZJH 相机路各自的调机图：相机来源的图像源在钉图表里有自己那张（带像素、不是主帧）时，同读盘路一样吃自己的（下面打标签挂成同组帧、相机名指过去）；
        // 表里没有就照旧吃主帧 / 在主帧同组里按它的 camera 参数挑
        const bool bDiskSource = strSrc == QLatin1String("file") || strSrc == QLatin1String("folder");   // 20261111 ZJH 读盘来源
        if (!bDiskSource) {                                                            // 20261111 ZJH 相机来源
            const abi::FramePtr pCamOwn = req.mapPinFrames.value(n.strName);           // 20261111 ZJH 这个相机路自己钉的那张（没有 = 空）
            if (!pCamOwn || !pCamOwn->hoImage.IsInitialized() || pCamOwn == req.pFrame || bIsFirst) continue;   // 20261111 ZJH 没有自己的 / 没像素 / 就是主帧 / 第一路：照旧吃主帧，不改
        }
        // 20261110 ZJH 多相机：第二个起的文件 / 文件夹来源、表里没有它自己那张（路径无效或文件夹里没图，编辑器钉不到）：
        // 保持文件来源、自己读盘——读不到就由图像源报「路径不存在 / 没有图片」，不再静默吃第一路的主钉帧冒充自己的图
        // 20261111 ZJH 没有主钉帧时第一个也不例外：没钉到自己的图就保持文件来源、自己读盘报错（不吃一个不存在的主帧）
        if ((!bIsFirst || !bMainOk) && !req.mapPinFrames.value(n.strName)) continue;
        n.params.set(QStringLiteral("source"), QStringLiteral("camera"));   // 20261102 ZJH 改成吃帧（不读盘、文件夹不前进）
        n.params.set(QStringLiteral("frameIndex"), 0);                      // 20261102 ZJH 单帧：帧序号归 0（文件来源下这个键藏着，值可能是别的）
        const abi::FramePtr pOwn = req.mapPinFrames.value(n.strName);      // 20261102 ZJH 这个节点自己钉的那张（没有 = 空）
        // 20261102 ZJH 有自己那张、有像素、又不是主帧：打标签挂成同组帧，相机名指向它
        if (pOwn && pOwn->hoImage.IsInitialized() && pOwn != req.pFrame) {
            const QString strTag = pinCameraTag(n.strName);       // 20261102 ZJH 这一张的标签（按节点名，各不相同）
            auto pTagged = std::make_shared<abi::Frame>(*pOwn);    // 20261102 ZJH 拷一份帧（句柄引用计数，不拷像素；带着保活）
            pTagged->strCamera = strTag;                           // 20261102 ZJH 打标签
            pTagged->vecPeers.clear();                             // 20261102 ZJH 同组帧不嵌套
            vecTagged.push_back(pTagged);                          // 20261102 ZJH 收下
            n.params.set(QStringLiteral("camera"), strTag);        // 20261102 ZJH 图像源读这一张
        } else {                                                   // 20261102 ZJH 不在表里：吃主帧
            n.params.set(QStringLiteral("camera"), QString());     // 20261102 ZJH 空 = 主帧（abi::frameOfCamera 的约定）
        }
    }
    if (vecTagged.empty()) return bMainOk;                         // 20261102 ZJH 都吃主帧：帧原样（多数情形，帧身份也原样）；20261111 ZJH 没有主钉帧又没有挂上的：等于没钉
    // 20261111 ZJH 主钉帧来源不明（没有相机名、没有同组帧：盘上读出的老资产）时，相机来源的图像源按「来源不明的单帧」吃它（frameOfCamera 对单帧放行）；
    // 可下面一挂上各路自己那几张，主帧就有了同组帧、不再是单帧——还指着相机名的那几个会静默变成「没有相机 X 的图」。这里把它们的相机名清成空（= 主帧），保持原来吃主帧的行为
    if (req.pFrame && req.pFrame->strCamera.isEmpty() && req.pFrame->vecPeers.empty()) {
        const QString strTagPrefix = pinCameraTag(QString());      // 20261111 ZJH 打了标签的（吃自己那张的）相机名前缀
        for (vision::FlowNode& n : pFlow->nodes) {                 // 20261111 ZJH 逐个节点
            if (n.strType != QLatin1String("ImageSource")) continue;   // 20261111 ZJH 只看图像源
            // 20261112 ZJH 评审 B3：只清第一路（它吃主帧）。其余相机来源保持 camera 不动：没钉到自己的图就报「没有相机 X 的图」，
            // 不许被清成吃主帧——三相机工位第一路读 CamB、主帧是无名老资产时，第 3 路（CamC）原来也被清成空、静默拿到 CamB 的像素
            if (n.strName != strFirstSource) continue;
            const QString strKind = n.params.value(QStringLiteral("source")).toString();   // 20261111 ZJH 来源键（上面改过的已是 camera）
            if (strKind == QLatin1String("file") || strKind == QLatin1String("folder")) continue;   // 20261111 ZJH 仍读盘的（没钉到自己的图）：自己读盘，不碰
            const QString strCam = n.params.value(QStringLiteral("camera")).toString();    // 20261111 ZJH 它读哪台相机
            if (strCam.isEmpty() || strCam.startsWith(strTagPrefix)) continue;             // 20261111 ZJH 本来就吃主帧 / 吃自己那张：不动
            n.params.set(QStringLiteral("camera"), QString());                              // 20261111 ZJH 清成空 = 主帧（abi::frameOfCamera 的约定）
        }
    }
    // 20261111 ZJH 主帧拷一份（元数据与保活原样）；没有主钉帧时是一个空壳帧（没像素），只用来挂各路自己那几张
    auto pMain = req.pFrame ? std::make_shared<abi::Frame>(*req.pFrame) : std::make_shared<abi::Frame>();
    for (const auto& pTagged : vecTagged) pMain->vecPeers.push_back(pTagged);   // 20261102 ZJH 挂上各钉各的那几张
    *pFrame = pMain;                                               // 20261102 ZJH 引擎吃这一份
    return true;                                                   // 20261102 ZJH 钉了
}
}   // namespace

// 20260908 ZJH 工作对象：moveToThread 到 LocalFlowRunner::m_pThread，FlowInstance 缓存（拓扑键/运行序号一起）
// 只在工作线程碰。必须是命名空间作用域的顶层类，不能嵌套进 LocalFlowRunner——moc 不支持 Q_OBJECT 用在嵌套类上
// （报错 "Meta object features not supported for nested classes"，见 LocalFlowRunner.h 里前置声明处的注释）。
// 定义与实现全放本 .cpp，文件末尾 #include "LocalFlowRunner.moc" 供 AUTOMOC 处理（同 src/tests/TestWorkerHost.cpp::
// ProbeWorker 的写法）；对外只在头文件里留一个前置声明，LocalFlowRunner 的公开接口不泄露这个实现细节
class LocalFlowRunnerWorker : public QObject {
    Q_OBJECT
public:
    // 20261031 ZJH 构造：只记住算子注册表，实例等第一次跑时再建
    explicit LocalFlowRunnerWorker(const vision::ToolRegistry& registry) : m_registry(registry) {}
    LocalRunResult runImpl(const LocalRunRequest& req);   // 20260908 ZJH 真正干活：runSync 与 start() 的异步路径共用同一份实现
    // 20260909 ZJH 修复轮1 M4：跑 + 上报都收在这个成员函数里自己做——runImpl 算完（含异常兜底，见 .cpp 实现）
    // 直接在这里 emit done(...)，不再由类外的 lambda 替 Worker 发它自己的信号。Q_INVOKABLE：允许经
    // QMetaObject::invokeMethod 的字符串重载按名字调用（备用途径）；start() 目前仍走仿函数重载直接调用本方法，
    // 不必为跨线程调用给 LocalRunRequest 注册元类型
    Q_INVOKABLE void runAndReport(const LocalRunRequest& req);
    int calibCacheEntries() const { return static_cast<int>(m_mapTableCache.size()); }   // 20261111 ZJH P4 评审 I3：诊断口
    // 20260909 ZJH 修复轮1 I3：析构前调用，给正在跑的这一轮 FlowEngine::run 一个提前收尾的机会——
    // FlowEngine::run 只在节点之间查 rc.pStop（见 runImpl 里 rc.pStop = &m_bStop），不能打断正在执行中的单个节点，
    // 但能让"这个节点跑完之后"的剩余节点不再继续跑，把析构 wait() 的等待上限从"整条流程剩余部分"缩到"当前这一个节点"
    void requestStop() { m_bStop.store(true); }
signals:
    void done(const quartz::ui::LocalRunResult& result);  // 20261031 ZJH 一轮跑完（含失败），带这一轮的结果
private:
    const vision::ToolRegistry&           m_registry;     // 20261031 ZJH 算子注册表（建实例用）
    std::unique_ptr<vision::FlowInstance> m_pInst;        // 20260908 ZJH 当前缓存的实例；拓扑变了整份换掉，不修修补补
    QString                               m_strInstKey;   // 20260908 ZJH m_pInst 对应的拓扑键（topologyKey 的结果），判断要不要重建
    // 20260918 ZJH 用户 09-18「单个节点运行」：上一轮的结果表整份留着，单跑时当上游的输入。
    // 为什么连 HImage 一起留：单跑「找圆」要读「预处理.image」，那张图只存在于上一轮的表里；
    // HImage 是引用计数句柄，留着它等于让那块像素多活一轮——本地试跑是给人调参用的，一张图的驻留代价可接受
    // （产线那条路是 StationRunner，每轮新建一张表，不受这里影响）。
    // m_strTableKey 记的是这张表属于哪个拓扑：拓扑一变，表里那些键描述的就是另一份流程，必须整份丢掉
    // 20260929 ZJH ③ 修复（P4-3）：还记哪个工位、哪份标定、哪张输入帧（见 runImpl 的 strTableKey）
    abi::ResultTable                      m_tablePrev;
    QString                               m_strTableKey;  // 20261031 ZJH 上一轮那张表属于哪个拓扑、工位、标定与输入帧
    // 20261101 ZJH P1-1 后续：上一轮交回的显示帧盖了新的采集时刻（读盘来源），身份与那一轮的输入帧不同了——编辑器下一轮拿它当输入时
    // 仍要认作同一帧（单跑复用上一轮的表，frameIdentity 头注的契约）。m_strStampedIdentity = 交回那份的身份，m_strStampedFrom = 它代表的输入身份；没盖过为空
    QString                               m_strStampedIdentity;
    QString                               m_strStampedFrom;  // 20261101 ZJH 见上
    QSet<QString>                         m_setRanPrev;   // 上一轮真正跑过（非 Skipped）的节点名：单跑要靠它判断上游有没有结果
    quint64                               m_nRunSeq = 0;  // 20260908 ZJH 本执行器累计运行序号，单调递增，不跨 LocalFlowRunner 实例共享
    // 20260927 ZJH ③ P4：试跑注入本工位标定。按「解析后的绝对路径 + 修改时间 + 大小」缓存——重新标定后产线重装就拿到新的，
    // 试跑也必须跟上（只按路径缓存会一直用旧的）；装不上也按同一个键记下，同一个坏文件只警告一次（改参 0.3 秒自动重跑、
    // 批跑每张图都会来问）。只在工作线程上碰
    // 20261111 ZJH P4：每个标定文件一份缓存（键 = 解析后的绝对路径 + 修改时间 + 大小），装不上的也按同一个键记成空，同一个坏文件只警告一次；多相机工位每台相机一个文件
    // 20261111 ZJH P4 评审 I3：缓存**按文件路径只留最新一份**（文件变了换掉旧的，旧表连同它的几何校正映射随之释放），每一轮只留本轮用到的文件
    //（换工位 / 清掉标定 / 撤掉相机后旧的就丢）——缓存大小以「这一轮请求的标定文件数」为上限，不再随反复重标无限增长
    struct CalibCacheEntry {
        QString                                    strStamp;   // 20261111 ZJH 修改时间 + 大小（文件变了就变）
        std::shared_ptr<const vision::CalibTable>  pTable;     // 20261111 ZJH 装上了才非空
        QString                                    strErr;     // 20261111 ZJH 装不上的原因
    };
    QHash<QString, CalibCacheEntry> m_mapTableCache;   // 20261111 ZJH 键 = 解析后的绝对路径
    // 20261111 ZJH P4：按请求装这一轮的标定集（各相机的表来自缓存）；pKey 写这一轮全部标定文件的键拼接（拼进单跑复用的 strTableKey，没标定为空）
    vision::CalibSet calibSetFor(const LocalRunRequest& req, QString* pKey);
    // 20261111 ZJH 取（必要时装）一个标定文件；没有 / 装不上返回空（pErr 写装不上的原因）；pUsed 记下本轮用到的路径键
    std::shared_ptr<const vision::CalibTable> tableFor(const QString& strPath, QString* pKey, QString* pErr, QSet<QString>* pUsed);
    std::atomic_bool                      m_bStop{false};  // 20260909 ZJH 修复轮1 I3：喂给 RunContext::pStop；一旦置位（只会被 requestStop() 置位一次，析构专用，不重置）就再也不会跑第二个节点
};

// 20261111 ZJH P4：取一个标定文件：文件没变就用缓存，变了重新装（换掉旧的），装不上交回空
std::shared_ptr<const vision::CalibTable> LocalFlowRunnerWorker::tableFor(const QString& strPath, QString* pKey, QString* pErr, QSet<QString>* pUsed) {
    if (strPath.isEmpty()) return nullptr;   // 没标定：与产线一样不注入，像素转物理报「没有标定」
    const QFileInfo fi(abi::resolveRecipePath(strPath));   // 20261111 ZJH 相对路径按 recipes/ 解析，与 CalibTable::load 同一条规则
    const QString strAbs = fi.absoluteFilePath();           // 20261111 ZJH 缓存键：绝对路径
    // 20261031 ZJH 戳：修改时间 + 大小，文件不存在的记 -1
    const QString strStamp = QStringLiteral("%1|%2").arg(fi.exists() ? fi.lastModified().toMSecsSinceEpoch() : -1).arg(fi.exists() ? fi.size() : -1);
    if (pKey) *pKey += strAbs + QLatin1Char('|') + strStamp + QLatin1Char(';');   // 20261111 ZJH 拼进这一轮的标定键（单跑复用判据）
    if (pUsed) pUsed->insert(strAbs);   // 20261111 ZJH 本轮用到了它
    const auto it = m_mapTableCache.constFind(strAbs);   // 20261111 ZJH 缓存里有这个路径
    if (it != m_mapTableCache.constEnd() && it->strStamp == strStamp) {   // 文件没变：用缓存（装不上的也不重试，不重复警告）
        if (pErr) *pErr = it->strErr;
        return it->pTable;
    }
    auto pCalib = std::make_shared<vision::CalibTable>();  // 20261031 ZJH 新的标定表
    QString strErr;          // 20261031 ZJH 装不上的原因
    CalibCacheEntry entry;   // 20261111 ZJH 新的缓存项
    entry.strStamp = strStamp;
    if (pCalib->load(strPath, &strErr)) {           // 20261031 ZJH 装上了
        entry.pTable = pCalib;                      // 20261111 ZJH 收下
    } else {                // 20261031 ZJH 装不上：不注入（绝不给一个 1 mm/px 的假标定），节点照产线口径报「没有标定」
        entry.strErr = strErr;
        // 20261031 ZJH 记警告：哪个标定文件装不上、原因是什么
        QZ_LOGW("LocalFlowRunner", QStringLiteral("试跑装不上工位标定 %1，像素转物理将报没有标定：%2").arg(strPath, strErr));
    }
    m_mapTableCache.insert(strAbs, entry);   // 20261111 ZJH 同一路径只留最新一份（换掉旧的）；装不上也记（空）
    if (pErr) *pErr = entry.strErr;
    return entry.pTable;
}

// 20261111 ZJH P4：按请求装这一轮的标定集：主相机 = strCalibration，其余 = mapCameraCalibrations；节点 → 来源相机的解析与产线同一份（CalibSet）
vision::CalibSet LocalFlowRunnerWorker::calibSetFor(const LocalRunRequest& req, QString* pKey) {
    QMap<QString, std::shared_ptr<const vision::CalibTable>> mapTables;   // 20261111 ZJH 相机键 → 表
    QMap<QString, QString> mapErrors;   // 20261111 ZJH 相机键 → 装不上的原因
    QSet<QString> setUsed;              // 20261111 ZJH 本轮用到的路径键
    QString strErr;                     // 20261111 ZJH 一个文件装不上的原因
    if (auto pMain = tableFor(req.strCalibration, pKey, &strErr, &setUsed)) mapTables.insert(QString(), pMain);   // 20261111 ZJH 主相机那一份
    else if (!strErr.isEmpty()) mapErrors.insert(QString(), strErr);
    for (auto it = req.mapCameraCalibrations.constBegin(); it != req.mapCameraCalibrations.constEnd(); ++it) {   // 20261111 ZJH 其余相机（QMap 按键序，键拼接稳定）
        strErr.clear();
        if (auto pTab = tableFor(it.value(), pKey, &strErr, &setUsed)) mapTables.insert(it.key(), pTab);
        else if (!strErr.isEmpty()) mapErrors.insert(it.key(), strErr);
    }
    // 20261111 ZJH 评审 I3：只留本轮用到的文件——换了工位 / 清掉标定 / 撤掉相机后旧的释放（连同几何校正映射）
    for (auto itC = m_mapTableCache.begin(); itC != m_mapTableCache.end();) {
        if (setUsed.contains(itC.key())) ++itC; else itC = m_mapTableCache.erase(itC);
    }
    vision::CalibSet set;   // 20261111 ZJH 标定集
    set.assemble(req.flow, req.strPrimaryCamera, req.nCameras, mapTables, vision::paramSpecsOf(m_registry), mapErrors);   // 20261111 ZJH 算每个节点的来源
    return set;
}

// 20261111 ZJH P4：抄工位的全部相机标定到试跑请求
void applyStationCalibration(LocalRunRequest* pReq, const vision::StationDef& def) {
    pReq->strCalibration = def.strCalibration;                        // 20261111 ZJH 主相机那一份
    pReq->mapCameraCalibrations = def.mapCameraCalibrations;          // 20261111 ZJH 其余相机各自的
    pReq->strPrimaryCamera = def.lstCameras.value(0);                 // 20261111 ZJH 主相机名
    pReq->nCameras = static_cast<int>(def.lstCameras.size());         // 20261111 ZJH 相机总数（< 2 = 单相机，行为同 P4 之前）
}

// 20261031 ZJH 拓扑键：节点名加类型排序后，接上按原始顺序的边，分号连接
QString LocalFlowRunner::topologyKey(const vision::Flow& flow) {
    // 20260908 ZJH 只认拓扑：节点名+类型、连线的 from/to，不含参数与画布坐标——改参数不该让缓存的
    // FlowInstance 作废（applyParams 热更新更便宜，尤其形状匹配训练很贵），改连线/增删节点必须重建
    QStringList lstParts;
    // 20261031 ZJH 每个节点记成「名字:类型」
    for (const vision::FlowNode& n : flow.nodes) lstParts << (n.strName + QLatin1Char(':') + n.strType);
    lstParts.sort();   // 节点按名字排序：字典序即整串 "name:type" 的排序结果一致（name 是前缀）——节点顺序本身不影响运行语义
    QStringList lstEdges;  // 20261031 ZJH 边的部分，按原始顺序
    // 20260909 ZJH 修复轮1 I1：边**不排序**，按 flow.edges 原始数组顺序拼——Flow::predecessors() 按
    // "edges 里出现的顺序"返回前驱（Flow.h 类注释原话），FlowEngine::run 在算基准坐标系时用 lstPreds.first()
    // 取第一个前驱（FlowEngine.cpp 里查 preds.at(strName) 那段）。若两条边的端点集合相同、只是数组顺序不同，
    // predecessors() 算出来的 first() 就可能不同——这时哪怕节点/连线的"集合"没变，也必须重建 FlowInstance
    // 才能让新的前驱顺序生效；原来对边排序会把这种顺序差异抹平，导致该重建时被误判成"拓扑没变，只 applyParams"，
    // 缓存的 preds 停留在旧顺序上，运行期悄悄用错基准坐标系（见 TestLocalFlowRunner.cpp 的边序回归用例）
    // 20261011 ZJH Q2d：默认支带上标记——条件支改挂默认支是拓扑变化，缓存的实例（前驱的默认支表、支配点）必须重建
    for (const vision::FlowEdge& e : flow.edges) lstEdges << (e.strFrom + QStringLiteral(">") + e.strTo + (e.isElse() ? QStringLiteral("#else") : QString()));
    lstParts += lstEdges;                     // 20261031 ZJH 节点在前、边在后
    return lstParts.join(QLatin1Char(';'));   // 稳定序（节点名字典序 + 边原始序）+ 固定分隔符：同一拓扑任何时候都算出同一个键
}

// 20261031 ZJH 找第一个需要相机帧却没帧的图像源节点，交回它的名字，没有交回空串
QString LocalFlowRunner::cameraSourceNodeWithoutFrame(const vision::Flow& flow, bool bHasFrame) {
    // 20261031 ZJH 逐个节点看
    for (const vision::FlowNode& n : flow.nodes) {
        if (n.strType != QStringLiteral("ImageSource")) continue;  // 20261031 ZJH 只看图像源节点
        const QString strSource = n.params.value(QStringLiteral("source")).toString();  // 20261031 ZJH 它的来源参数原值
        // 20260908 ZJH 与 ImageSourceParams.cpp::sourceFromKey 同一口径：空串（老方案缺键）或显式 "camera" 都是
        // 相机来源；这里只看 flow 节点的原始参数快照（还没经过 ParamSet::validate 的枚举钳制），在 instantiate
        // 之前就能判断，早失败、错误信息直给节点名
        if ((strSource.isEmpty() || strSource == QStringLiteral("camera")) && !bHasFrame) return n.strName;
    }
    return QString();   // 20260908 ZJH 没有这样的节点：不需要帧也能跑（纯文件/文件夹来源，或相机来源已经给了帧）
}

// 20261031 ZJH 这次请求可以真发的节点：只运行就是它自己，运行到此是它和上游，整条不限
QSet<QString> LocalFlowRunner::liveScope(const vision::Flow& flow, const QString& strStopAfter, const QString& strOnly) {
    if (!strOnly.isEmpty()) return QSet<QString>{strOnly};   // 只运行本节点：只它自己
    if (strStopAfter.isEmpty()) return QSet<QString>();       // 整条：不限
    QSet<QString> set = flow.ancestorsOf(strStopAfter);        // 运行到此：上游（按连线）……
    set.insert(strStopAfter);                                  // ……加它自己；拓扑序顺带跑到的并行支路不在里面
    return set;  // 20261031 ZJH 交回运行到此的范围
}

// 20261031 ZJH 构造：注册结果类型，建工作对象与工作线程，接好完成信号，起线程
LocalFlowRunner::LocalFlowRunner(const vision::ToolRegistry& registry, QObject* pParent)
    : QObject(pParent) {
    // 20260908 ZJH finished 信号跨线程排队要传 LocalRunResult：Qt 的队列连接靠 QMetaType 拷贝/析构排队里的参数，
    // 不注册的话运行期只会打一条 "Cannot queue arguments" 警告然后把这次调用悄悄丢掉——构造期注册一次，全程有效
    qRegisterMetaType<quartz::ui::LocalRunResult>();
    m_pWorker = new LocalFlowRunnerWorker(registry);   // 20260908 ZJH 无父对象：moveToThread 要求对象转移前没有父
    m_pThread = new QThread();  // 20261031 ZJH 工作线程（无父对象，析构里手动删）
    m_pWorker->moveToThread(m_pThread);                // 20261031 ZJH 工作对象移到工作线程上
    // 20260929 ZJH 规范审查 P0-8：MSVC 的 set_terminate 按线程生效——这条试跑线程跑的是真算子，原来没装崩溃守卫，
    // 出事时既没 dump 也没遗言。与 WorkerHost.cpp 同一写法：线程一起来（started，直连）就在它自己身上装
    connect(m_pThread, &QThread::started, m_pWorker, [] { foundation::CrashGuard::installForCurrentThread(); }, Qt::DirectConnection);
    // 20260909 ZJH 修复轮1 M1（订正表述）：08 条目那句"工作线程算完先落 m_bBusy=false"容易让人读成"是在工作线程
    // 里置的位"——不是。下面这个 lambda 经 Qt::QueuedConnection 投递、在 **this 所在线程**（创建 LocalFlowRunner
    // 的那个线程，通常是主/界面线程）执行，m_bBusy.store(false) 这行实际跑在那个线程上；工作线程那边
    // （LocalFlowRunnerWorker::runAndReport）只管把结果算完、emit done(res)，从不碰 m_bBusy。次序仍然保证：
    // 本 lambda 里先清 m_bBusy 再 emit finished，所以 finished 的槽函数内调 busy() 看到的必是 false（下面
    // start() 用例：QCoreApplication::processEvents 排到这个 lambda 时就是这个次序）。别把 m_bBusy.store(false)
    // 搬进 Worker 那一侧——那样会让 busy() 在结果还没真正送达这个线程之前就先变假
    connect(m_pWorker, &LocalFlowRunnerWorker::done, this, [this](const LocalRunResult& res) {
        m_bBusy.store(false);  // 20261031 ZJH 先清忙标志，槽里看 busy 才是假
        emit finished(res);    // 20261031 ZJH 再把结果交给调用方
    }, Qt::QueuedConnection);  // 20261031 ZJH 排队：在本对象所在线程上执行
    // 20260928 ZJH HALCON 优化段 3（docs/跨线协调-HALCON线程预算.md 缺口①、方案 B；「超大图像形状匹配提速」一文避坑建议 4「多相机并行注意线程隔离」）：
    // 试跑、运行到此、批量跑图（BatchRunner 也走本执行器的 start()）都在这条工作线程上跑**真算子**，此前没设线程预算、吃全局 16——
    // 产线在跑时工程师点一次批量跑图，两边各自以为独占全部核。tsp_thread_num 是**线程专属**的，且 HALCON 会为本线程**独占预留**这么多个
    // aop 线程（set_system 文档；各线程预留之和超过 thread_num 时 HALCON 自动把后者调大），所以起跑时设一次就管住它此后的全部算子。
    // 取 2：同文档 §4 在 20 MP 真图上实测——查找 2 线程 6.4 ms 对 16 线程 7.0 ms、高斯 7.2 ms 对 5.3 ms，试跑最多慢约 30%，换产线的核不被抢。
    // runSync() 在调用方线程上跑，不受这条约束（测试 / 脚本自己决定）。Qt::DirectConnection：started 由新线程发出，槽就在新线程里执行
    connect(m_pThread, &QThread::started, m_pWorker, [] {
        QString strErr;   // HALCON 报错文本（设不上时写进日志）
        if (!vision::HalconEngine::setThreadNum(kHalconThreadBudget, &strErr))  // 20261031 ZJH 设本线程的 HALCON 线程预算，失败记警告
            QZ_LOGW("LocalFlowRunner", QStringLiteral("工作线程设 HALCON 线程预算 %1 失败：%2").arg(kHalconThreadBudget).arg(strErr));
    }, Qt::DirectConnection);  // 20261031 ZJH 直连：槽在新线程里执行
    m_pThread->start();  // 20261031 ZJH 起工作线程
}

// 20260928 ZJH HALCON 优化段 3：到工作线程上读 tsp_thread_num。BlockingQueuedConnection 让调用方等工作线程答完；
// lambda 按引用写回局部变量是安全的——阻塞调用保证 lambda 执行完之前本函数不会返回
int LocalFlowRunner::workerHalconThreads() const {
    int nThreads = 0;   // 读不到时的返回值（合法值不会是 0）
    // 20261031 ZJH 投递到工作线程上读，阻塞到它答完
    QMetaObject::invokeMethod(m_pWorker, [&nThreads] {
        try {           // 20261031 ZJH 读不到会抛异常
            // 20261031 ZJH 读本线程生效的 tsp_thread_num
            nThreads = static_cast<int>(HalconCpp::HSystem::GetSystem("tsp_thread_num")[0].L());
        } catch (HalconCpp::HException&) {  // 20261031 ZJH 读不到
            nThreads = 0;  // 20261031 ZJH 读不到记 0
        }
    }, Qt::BlockingQueuedConnection);  // 20261031 ZJH 阻塞投递：调用方等工作线程答完
    return nThreads;   // 工作线程上生效的 HALCON 自动并行线程数
}

// 20261031 ZJH 析构：先请求停，再退出事件循环并等线程收尾，最后删工作对象与线程
LocalFlowRunner::~LocalFlowRunner() {
    // 20260909 ZJH 修复轮1 I3：先请求停，再 quit()+wait()——FlowEngine::run 只在节点之间查停止标志，
    // 不能打断正在执行中的单个节点，所以 wait() 仍会等"当前这一个节点"跑完，但不会再无限期等它之后剩下
    // 的整条流程（形状匹配训练/大图算子可能是这条流程里最慢的一步，若排在后面，requestStop() 能让它被跳过）
    m_pWorker->requestStop();
    // 20260908 ZJH 再 quit 工作线程的事件循环、wait 它真正退出，确认线程不再跑了才能安全删工作对象——
    // 反过来（先删对象）会让还没处理完的排队调用访问已经释放的内存
    m_pThread->quit();
    m_pThread->wait();  // 20261031 ZJH 等线程真正退出
    delete m_pWorker;   // 20261031 ZJH 线程已停，安全删工作对象
    delete m_pThread;   // 20261031 ZJH 删线程对象
}

// 20261031 ZJH 有请求在跑（主线程与工作线程都可能读）
bool LocalFlowRunner::busy() const { return m_bBusy.load(); }

// 20261031 ZJH 异步跑一轮（界面线程用）：忙则忽略，完成后发「finished」
void LocalFlowRunner::start(const LocalRunRequest& req) {
    // 20260908 ZJH 忙则忽略：compare_exchange 原子地把 false 换成 true，只有第一个赶上的调用者能真正派工作线程去跑，
    // 后面在它跑完之前再调 start() 的，直接原样返回（不排队、不报错，界面按钮忙态期间本来就该禁用）
    bool bExpected = false;
    if (!m_bBusy.compare_exchange_strong(bExpected, true)) return;  // 20261031 ZJH 原子地占住忙标志，占不到就忽略
    LocalFlowRunnerWorker* pWorker = m_pWorker;                     // 20261031 ZJH 拷出工作对象指针给闭包
    // 20260908 ZJH invokeMethod 的仿函数重载按值把 req 整体搬进工作线程执行：这条路径不走 QMetaType 参数封送
    // （只有当参数要跨线程当"信号参数"传递时才需要 Q_DECLARE_METATYPE/qRegisterMetaType），LocalRunRequest 不必注册元类型
    // 20260909 ZJH 修复轮1 M4：这里只负责把"跑一次"的调用投进工作线程的事件队列，真正干活 + 上报（含异常兜底，
    // 见 runAndReport 实现）全部收在 Worker 自己身上——不再像之前那样在这个类外的 lambda 里单独调 runImpl
    // 后越权替 Worker "代 emit" 它自己的信号，Worker 该管的信号只由它自己的成员函数发
    QMetaObject::invokeMethod(pWorker, [pWorker, req]() { pWorker->runAndReport(req); }, Qt::QueuedConnection);
}

// 20261031 ZJH 同步跑一轮（测试、脚本用）：占不到忙标志就交回忙的错误，界面线程不要调
int LocalFlowRunner::calibCacheEntries() const { return m_pWorker ? m_pWorker->calibCacheEntries() : 0; }   // 20261111 ZJH P4 评审 I3：诊断口

LocalRunResult LocalFlowRunner::runSync(const LocalRunRequest& req) {
    // 20260909 ZJH 修复轮1 M2：改用 compare_exchange_strong 原子地占住 m_bBusy，不是"先 load 判断、再跑"的
    // 写法——旧写法在 busy() 检查与 runImpl() 真正开始之间有一条 TOCTOU 窗口，另一线程恰好在这中间调 start()
    // 就会跟这次同步调用一起踩 LocalFlowRunnerWorker 的无锁缓存（m_pInst/m_strInstKey/m_nRunSeq）。占住之后
    // 同步跑的这段时间内 busy() 也是 true——不仅挡 start()，也挡"嵌套事件循环里又调一次 runSync"（比如调用方
    // 在某个进度对话框里转 QCoreApplication::processEvents 等这次 runSync 出结果，这时候界面上别的槽函数手滑
    // 又调了一次 start()/runSync）。RAII 收尾：BusyGuard 的析构函数把 m_bBusy 放回 false，不管 runImpl 是正常
    // return 还是从某个中途分支提前 return（甚至抛异常——runSync 不吞异常，见类注释新补的 I2 硬性约定：只有
    // 明确不介意阻塞调用线程的场景才该走这条路，异常直接抛给这样的调用方处理），都不会漏掉复位，不会把执行器
    // 锁成永久忙
    bool bExpected = false;
    if (!m_bBusy.compare_exchange_strong(bExpected, true)) {  // 20261031 ZJH 原子地占住忙标志
        LocalRunResult res;  // 20261031 ZJH 交回的失败结果
        // 20261031 ZJH 说明执行器忙
        res.strError = tr("本地执行器忙：上一次请求还没跑完，不能在此期间调用 runSync");
        return res;          // 20261031 ZJH 没跑
    }
    // 20261031 ZJH 离开作用域时把忙标志放回假（正常返回、提前返回或抛异常都放）
    struct BusyGuard {
        std::atomic_bool& flag;  // 20261031 ZJH 要复位的忙标志
        explicit BusyGuard(std::atomic_bool& f) : flag(f) {}  // 20261031 ZJH 构造：记下标志
        ~BusyGuard() { flag.store(false); }                   // 20261031 ZJH 析构：放回假
    } guard(m_bBusy);            // 20261031 ZJH 守卫对象，绑定本执行器的忙标志
    // 20260908 ZJH 直接同步转调工作对象的实现（占住 m_bBusy 之后，这段时间跟 start() 派出去的异步请求互斥）
    return m_pWorker->runImpl(req);
}

// 20261031 ZJH 真正干活：帧规则、实例缓存、单跑判定、跑引擎、打包显示、源图回填、收图
LocalRunResult LocalFlowRunnerWorker::runImpl(const LocalRunRequest& req) {
    LocalRunResult res;  // 20261031 ZJH 要交回的结果
    // 20261102 ZJH 钉图 P1：钉图时下面一律跑改过来源的那份拷贝、喂（可能挂了各钉各的同组帧的）那一帧；不钉图时就是请求里的原样
    vision::Flow  flowPinned;    // 20261102 ZJH 钉图时的流程拷贝
    abi::FramePtr pFramePinned;  // 20261102 ZJH 钉图时引擎吃的帧
    const bool bPinned = pinFlowAndFrame(req, &flowPinned, &pFramePinned);   // 20261102 ZJH 这一轮钉没钉
    const vision::Flow& flowRun = bPinned ? flowPinned : req.flow;           // 20261102 ZJH 真要跑的流程
    const abi::FramePtr& pRunFrame = bPinned ? pFramePinned : req.pFrame;    // 20261102 ZJH 真要喂的帧
    // 20260908 ZJH 帧规则最先查：相机来源没帧是「参数/环境没配对」，不该走到 instantiate/run 才暴露
    // 20261111 ZJH 多图像源调机图第 2 件：钉了图但没有主钉帧（第一路钉不到图，只有别的路各自钉了）时，引擎吃的是只挂着各路自己那几张的空壳帧——
    // 「相机来源要不要有帧」仍按请求里的主帧判（还是原来那份流程：钉住的那几路已改成相机来源，它们的帧在同组帧里，不算缺帧）
    const bool bShellOnly = bPinned && !(req.pFrame && req.pFrame->hoImage.IsInitialized());
    const QString strNeedFrame = bShellOnly ? LocalFlowRunner::cameraSourceNodeWithoutFrame(req.flow, req.pFrame != nullptr)
                                            : LocalFlowRunner::cameraSourceNodeWithoutFrame(flowRun, pRunFrame != nullptr);
    if (!strNeedFrame.isEmpty()) {  // 20261031 ZJH 有相机来源节点却没帧
        // 20261031 ZJH 报哪个节点需要一帧、该怎么办
        res.strError = tr("节点「%1」是相机来源，需要一帧：先让产线跑起来，或把图像来源改成单张图片/图片文件夹").arg(strNeedFrame);
        return res;   // 20260908 ZJH bOk 保持默认 false：这不是一次跑失败的结果，是压根没跑
    }
    // 20260908 ZJH 实例缓存：拓扑键没变就复用旧实例只 applyParams（便宜）；变了整份重建（instantiate 可能很贵，
    // 比如形状匹配要重新训练模板）
    const QString strKey = LocalFlowRunner::topologyKey(flowRun);   // 20261102 ZJH 钉图只改参数，拓扑键与不钉时相同
    QString strErr;  // 20261031 ZJH 建实例或应用参数失败的原因
    // 20261031 ZJH 没有缓存实例或拓扑变了：整份重建
    if (!m_pInst || strKey != m_strInstKey) {
        auto pInst = std::make_unique<vision::FlowInstance>();  // 20261031 ZJH 新实例
        // 20261031 ZJH 按草稿流程建实例，失败就交回原因
        if (!vision::FlowEngine::instantiate(flowRun, m_registry, *pInst, &strErr)) {
            res.strError = strErr;  // 20261031 ZJH 交回实例化失败的原因
            m_pInst.reset();       // 20260908 ZJH 实例化失败：缓存清空而不是留半成品，下一轮强制重建，不会拿着坏实例硬跑
            m_strInstKey.clear();  // 20261031 ZJH 拓扑键也清掉
            return res;            // 20261031 ZJH 没跑
        }
        m_pInst = std::move(pInst);  // 20261031 ZJH 换上新实例
        m_strInstKey = strKey;       // 20261031 ZJH 记下它的拓扑键
    } else {  // 20261031 ZJH 拓扑没变：只热更新参数
        // 20260908 ZJH 拓扑不变：把 flow 里每个节点当前的参数值集热更新进已有实例（属性面板可能在两次试跑之间
        // 改过参数；即使没改，applyParams 重放一遍也是幂等的，代价可忽略）
        for (const vision::FlowNode& n : flowRun.nodes) {   // 20261102 ZJH 钉图时图像源换成吃帧的参数（来源变了它自己作废读盘缓存）
            // 20261031 ZJH 热更新这个节点的参数，失败交回原因
            if (!vision::FlowEngine::applyParams(*m_pInst, n.strName, n.params, &strErr)) {
                res.strError = tr("节点 %1 参数应用失败：%2").arg(n.strName, strErr);  // 20261031 ZJH 点名哪个节点、什么原因
                return res;  // 20261031 ZJH 没跑
            }
            // 20260927 ZJH ④ P0（先红后绿）：停用状态也要跟上。拓扑键不含它（勾一下就重建实例太贵，形状匹配要重训），
            // 而引擎读的是实例快照里的 bEnabled——原先缓存命中时它停在建实例那一刻，画布上勾掉节点再试跑照跑不误
            if (vision::FlowNode* pInstNode = m_pInst->flow.node(n.strName)) pInstNode->bEnabled = n.bEnabled;
        }
    }
    // 20260918 ZJH 用户 09-18「单个节点运行」：决定这一轮到底怎么跑。三个条件缺一不可，否则退回整条/运行到此——
    //   ① 请求里点名了一个节点；② 上一轮那张表属于**同一个拓扑**（键相同）；③ 这个节点的全部前驱上一轮真跑过。
    // ③ 尤其要紧：只跑「找圆」而上游「预处理」从没跑过，表里就没有它的 image，找圆会报"没有输入图"——
    // 那不是用户的错，是我们不该在这种时候答应单跑。退化时不报错、不提示，只是老老实实跑一遍"运行到此"，
    // 结果里的 strRanOnly 为空，调用方据此措辞
    // 20260929 ZJH ③ 修复（P4-3）：标定提前取——单跑能不能复用上一轮的表也看它
    QString strCalibKeys;   // 20261111 ZJH P4：这一轮全部标定文件的键拼接（没标定为空）
    const vision::CalibSet calibSet = calibSetFor(req, &strCalibKeys);   // 20261111 ZJH P4：各相机的标定 + 节点 → 来源相机（试跑与产线同口径）
    const abi::ICalibView* pCalib = calibSet.primary();
    // 20260929 ZJH ③ 修复（P4-3）：上一轮那张表属于谁。原来只认拓扑——执行器建一次用到底，换到同拓扑的另一个工位（跨工位复制粘贴）、
    // 重新标定、换了工作图之后单跑，读的还是上一轮那张表（别的工位 / 旧标定 / 旧图的上游结果）。现在还要同一工位、
    // 同一份标定（解析后的路径 + 修改时间 + 大小；没标定为空）、同一张输入帧（frameIdentity），任一不同就退回运行到此
    QString strFrameId = frameIdentity(req.pFrame.get());   // 20261101 ZJH 这一轮输入帧的身份
    // 20261101 ZJH P1-1 后续：拿回来的是上一轮盖过时刻的显示帧：认作那一轮的输入帧（只差这里盖的时刻）
    if (!m_strStampedIdentity.isEmpty() && strFrameId == m_strStampedIdentity) strFrameId = m_strStampedFrom;
    const QString strTableKey = QStringList{strKey, req.strStation, strCalibKeys,
                                            strFrameId}.join(QChar(0x1F));
    QString strOnly;  // 20261031 ZJH 这一轮真要单跑的节点，空表示不单跑
    // 20260927 ZJH ④：目标上一轮是「不适用」（条件没放行，表里有 branch 标记）也允许单跑——引擎照上一轮的结论直接记「不适用、换一张图再调」，
    // 不必为了告诉用户「这张图不走这一支」每次改参都整条重跑
    const bool bOnlyTargetKnown = m_setRanPrev.contains(req.strOnly) || abi::isBranchSkipped(m_tablePrev, req.strOnly);
    if (!req.strOnly.isEmpty() && m_strTableKey == strTableKey && bOnlyTargetKnown) {   // 20260929 ZJH ③ 修复（P4-3）：不只比拓扑
        bool bPredsReady = true;  // 20261031 ZJH 前驱是否都有上一轮的结果
        // 20261031 ZJH 逐个前驱核对
        for (const QString& strPred : req.flow.predecessors(req.strOnly)) {
            if (m_setRanPrev.contains(strPred)) continue;  // 20261031 ZJH 上一轮真跑过：就绪
            // 20260927 ZJH ④：**不适用的前驱也算就绪**（同停用）：上一轮它没走，表里有它的 branch 标记，引擎单跑时照标记处理
            if (abi::isBranchSkipped(m_tablePrev, strPred)) continue;
            // 20260918 ZJH **停用的前驱也算"有结果"**：它上一轮就是被跳过的（所以不在 m_setRanPrev 里），
            // 但那一轮引擎已经把它上游的图转发进了 <它>.image，留在缓存表里——单跑时照样读得到。
            // 不加这一条的话"勾掉预处理 → 调下游的参数"这条最常见的路径每次都退化成整条重跑，勾选框与单跑
            // 两个功能凑在一起反而更慢了
            const vision::FlowNode* pPredNode = req.flow.node(strPred);
            if (pPredNode && !pPredNode->bEnabled) continue;  // 20261031 ZJH 停用的前驱：就绪
            bPredsReady = false;  // 20261031 ZJH 这个前驱上一轮没有结果
            break;
        }
        if (bPredsReady) strOnly = req.strOnly;  // 20261031 ZJH 前驱都就绪才答应单跑
    }
    // 20260918 ZJH 单跑时从上一轮那张表接着用（上游的图与标量都在里面）；否则从空表开始，与既有行为逐位一致
    abi::ResultTable table = strOnly.isEmpty() ? abi::ResultTable() : m_tablePrev;
    abi::RunContext  rc;  // 20261031 ZJH 这一轮的运行上下文
    // 20260908 ZJH 文件/文件夹来源不看帧——rc.frame 只当这一轮的节拍（ImageSourceTool::run 里 source!=camera 时
    // 根本不读 pFrame->hoImage）；没有外部帧时给个空白 Frame 占位，避免下游任何访问 rc.frame 的代码碰空指针
    rc.frame = pRunFrame ? pRunFrame : std::make_shared<abi::Frame>();   // 20261102 ZJH 钉图 P1：钉图时是（可能挂了各钉各的同组帧的）钉住那一帧
    // 20260929 ZJH ③ 修复（SEND-PARTNO）：这一轮可能真发时，引擎看到的帧件号清零——试跑用的是预览帧，件号是别人的（文件回放工位
    // 带着最后一个回放计数），发送结果的 {partNo} 展开后真发出去就是一个冒名的产线件号。只换引擎用的那份（拷贝带着 pKeepAlive），
    // 结果里的显示帧与单跑表身份仍按请求帧；只拦截时照旧（给人看这一帧产线会发什么）
    if (req.comm.pLive && rc.frame->nPartNo != 0) {
        auto pNoPart = std::make_shared<abi::Frame>(*rc.frame);  // 20261031 ZJH 拷一份帧（带着保活）
        pNoPart->nPartNo = 0;  // 20261031 ZJH 件号清零，免得真发出去冒名
        rc.frame = pNoPart;    // 20261031 ZJH 引擎用清了件号的这份
    }
    rc.pTable = &table;        // 20261031 ZJH 结果表
    // 20260909 ZJH 修复轮1 I3：喂给 FlowEngine::run 的停止标志指向本 Worker 的 m_bStop——正常同步/异步跑到底
    // 它一直是 false（只有 LocalFlowRunner 析构时的 requestStop() 会把它置位），不影响这里的常规执行路径；
    // 只在"Worker 即将被析构"这一种场景下起作用，见 requestStop() 声明处注释
    rc.pStop = &m_bStop;
    rc.strStation = req.strStation;  // 20261031 ZJH 工位名
    rc.nRunSeq = ++m_nRunSeq;   // 20260908 ZJH 本执行器实例内单调递增，不跨 LocalFlowRunner 实例共享
    // 20261031 ZJH 设了时间预算就算出截止时刻，否则不设截止
    rc.nDeadlineUs = req.nBudgetMs > 0 ? foundation::nowUs() + req.nBudgetMs * 1000 : 0;
    // 20260927 ZJH ③：试跑通信替身。请求带了校验件才注入（没带 = 单测 / 旧路径，rc.pComm 照旧留空）；
    // 每轮在栈上新建一个，记录只属于这一轮。引擎的节点开始回调给它标节点名（算子调通信时不报自己是谁）
    // 20260929 ZJH ③ 修复（TRIAL-LIVE-01 / 02）：真发范围按**请求**定（上面的退化规则可能把只运行改成运行到此 / 整条）——
    // 请求方自己给了就用它的；只在真发时才有意义（拦截模式下范围不起作用）
    TrialCommPlan plan = req.comm;
    // 20261031 ZJH 要真发且请求方没给范围：按请求算真发范围
    if (plan.pLive && plan.setLiveNodes.isEmpty()) plan.setLiveNodes = LocalFlowRunner::liveScope(req.flow, req.strStopAfter, req.strOnly);
    TrialCommAccess commAccess(plan, req.strStation);  // 20261031 ZJH 这一轮的通信替身（栈上，只属于这一轮）
    if (req.comm.pDryRun) rc.pComm = &commAccess;      // 20261031 ZJH 带了校验件才注入
    rc.pCalibs = &calibSet;   // 20261111 ZJH P4：按节点问「本节点那台相机的标定」
    rc.pCalib = pCalib;   // 20260927 ZJH ③ P4：本工位标定（与产线同一个文件）；没有 / 装不上时为空。20260929 ZJH ③ 修复（P4-3）：上面提前取好
    // 20260928 ZJH ⑤b P4（R14）：只跑第几个原样交给引擎——引擎只在单跑且目标在区里时认它（退化成运行到此时 strOnly 为空，自然不看）；
    // 每一个跑完从隔离表收区内节点的图（逐个的图不写回主表）
    vision::InstanceRunOpts instOpts;
    instOpts.nOnly = req.nOnlyInstance;  // 20261031 ZJH 只跑第几个，-1 表示全部
    instOpts.bRecordInputBases = true;   // 20260928 ZJH ⑤b P6：穴位示教要各节点看到的输入基准（report.inputBases）
    // 20261031 ZJH 逐个检测区里每一个跑完时收它的图
    instOpts.fnInstanceDone = [this, &res](int nInst, const abi::ResultTable& ti, const QStringList& lstRan) {
        if (nInst < 0) return;           // 20261031 ZJH 下标无效不收
        if (res.instImages.size() <= nInst) res.instImages.resize(nInst + 1);  // 20261031 ZJH 按下标扩容
        QHash<QString, HalconCpp::HImage>& mapMine = res.instImages[nInst];    // 20261031 ZJH 这一个的图表
        // 20261031 ZJH 逐个这一个里跑过的节点
        for (const QString& strNode : lstRan) {
            const auto itTool = m_pInst->tools.find(strNode);                  // 20261031 ZJH 找它的算子实例
            if (itTool == m_pInst->tools.end() || !itTool->second) continue;   // 20261031 ZJH 找不到或空位：跳过
            // 20261031 ZJH 它声明的每个输出字段
            for (const abi::FieldDesc& fd : itTool->second->outputFields()) {
                const QString strKey = abi::ResultTable::keyOf(strNode, fd.strName);  // 20261031 ZJH 结果表里的键（节点.字段）
                if (ti.hasImage(strKey)) mapMine.insert(strKey, ti.image(strKey));   // 只拷句柄
            }
        }
    };
    // 20261031 ZJH 跑引擎：带运行到此、单跑目标、节点开始回调（给通信替身标节点名）与逐个选项
    res.report = vision::FlowEngine::run(*m_pInst, rc, req.strStopAfter, strOnly,
                                         [&commAccess](const QString& strNode) { commAccess.setNode(strNode); }, instOpts);
    res.outputs = commAccess.outputs();   // 20260927 ZJH ③：通信记录带回界面（拦下 / 真发 / 没读）
    res.strRanOnly = strOnly;   // 20260918 ZJH 真正发生的事（可能被上面的退化规则驳回），不是请求里写的那个
    // 20260908 ZJH 判定节点名字表：只有本地才知道哪些节点是 Judge（typeName() 要碰工具实例），buildDisplayPack
    // 本身不认识 FlowInstance，收好名字表传给它就行（Task 1 定的口径，见 DisplayPack.h/.cpp 注释）
    QStringList lstJudge;
    // 20261031 ZJH 收所有判定节点的名字
    for (const auto& kv : m_pInst->tools) {
        // 20261031 ZJH 类型是 Judge 的记下
        if (kv.second && kv.second->typeName() == QStringLiteral("Judge")) lstJudge << kv.first;
    }
    // 20261031 ZJH 把报告与结果表打成显示包
    auto pPack = std::make_shared<vision::DisplayPack>(vision::buildDisplayPack(res.report, table, lstJudge));

    // 20260908 ZJH 源图回填：找流程里第一个 ImageSource 节点，把它写进结果表 <节点>.image 的图取出来当这次的显示帧——
    // 文件/文件夹来源时，算子看到的图（读盘那张）与用户在界面上看到的必须是同一张，不能还留着上一轮/旧的相机帧。
    // pFrameLocal 是可写句柄（要给 hoImage 赋值），最终交给 res.view.pFrame（类型 abi::FramePtr = shared_ptr<const Frame>）
    // 时走 non-const→const 的隐式转换；反过来把 const 的 req.pFrame 硬塞回可写变量不合法（shared_ptr<const T> 不能
    // 隐式转 shared_ptr<T>）——brief 原伪代码 `pFrameOut = req.pFrame` 那句编不过，这里改成分支赋值到 const 的
    // pFrameOut，两条分支都只做「加 const」方向的转换
    // 20260909 ZJH 修复轮1 C1（Critical）：pFrameLocal 有外部帧时**拷贝构造**自 *req.pFrame，而不是默认构造一个
    // 空 Frame——默认构造给的 pKeepAlive 是空的。相机来源下 ImageSourceTool::run() 把 pFrame->hoImage 原样写进
    // 结果表（img = pFrame->hoImage;），像素仍然引用着相机那次分配的池块；下面 bImg 分支只是把这同一个 HImage
    // 句柄从结果表里取出来塞回 pFrameLocal->hoImage，句柄本身没变，但如果 pFrameLocal 是默认构造的、不持有
    // pKeepAlive，这块像素内存的存活期就只剩 req.pFrame（调用方持的那份）——一旦调用方后续释放它、池块被回收，
    // res.view.pFrame->hoImage 引用的内存就已经悬空（Frame::pKeepAlive 注释里的契约：拷出 hoImage 且寿命可能超过原
    // FramePtr，必须同时持住 pKeepAlive，或者深拷贝）。拷贝构造把 pKeepAlive 一起带过来（shared_ptr 拷贝，
    // 引用计数 +1，池块因此多活一份引用），连带 nFrameId/nTsUs/nPartNo/strCamera/source 这些元数据也原样继承
    // （文件/文件夹来源下这些字段本就该是"空白"或"这一路都没意义"，不影响正确性；下面循环只会覆盖 hoImage 一个字段）
    auto pFrameLocal = req.pFrame ? std::make_shared<abi::Frame>(*req.pFrame) : std::make_shared<abi::Frame>();
    bool bImg = false;  // 20261031 ZJH 回填到图没有
    m_strStampedIdentity.clear();   // 20261101 ZJH P1-1 后续：这一轮还没盖时刻（流程里没有图像源时就一直不盖）
    m_strStampedFrom.clear();       // 20261101 ZJH 同上
    // 20261031 ZJH 找第一个图像源节点
    // 20261102 ZJH 钉图 P1：按真跑的那份流程看来源——钉图时文件来源已改成吃帧，不算「现从盘上读」，不盖时刻（帧身份不变，单跑认得）
    for (const vision::FlowNode& n : flowRun.nodes) {
        if (n.strType != QStringLiteral("ImageSource")) continue;  // 20261031 ZJH 不是图像源：跳过
        const QString strImgKey = abi::ResultTable::keyOf(n.strName, QStringLiteral("image"));  // 20261031 ZJH 它的输出图键
        // 20261031 ZJH 表里有图就回填进显示帧
        if (table.hasImage(strImgKey)) { pFrameLocal->hoImage = table.image(strImgKey); bImg = true; }
        // 20261101 ZJH P1-1 后续（主控 11-01）：这张图是这一轮现从盘上读的（文件 / 文件夹来源），或这一帧是这里现做的（没有外部帧）——
        // 采集时刻盖成此刻（主机单调时钟 nowUs，同 Frame.h 里 nTsUs 的口径：文件来源与相机同源）。原来没帧时是 0、带着旧预览帧时继承旧时刻，
        // 「调机当前图」按 nTsUs 比新旧会输给一张更旧的运行格子帧。相机来源带帧：像素就是那一帧的，时刻照它不动
        const QString strSourceKind = n.params.value(QStringLiteral("source")).toString();   // 20261101 ZJH 图像源的来源键
        const bool bFromDisk = strSourceKind == QStringLiteral("file") || strSourceKind == QStringLiteral("folder");   // 20261101 ZJH 读盘来源
        if (bImg && (bFromDisk || !req.pFrame)) pFrameLocal->nTsUs = foundation::nowUs();   // 20261101 ZJH 盖上这一刻
        // 20261101 ZJH 盖过就记下「交回那份的身份 → 这一轮的输入身份」（下一轮拿它当输入照样认得）；没盖时交回的是原样拷贝，不记
        m_strStampedIdentity = (bImg && (bFromDisk || !req.pFrame)) ? frameIdentity(pFrameLocal.get()) : QString();
        m_strStampedFrom = m_strStampedIdentity.isEmpty() ? QString() : strFrameId;   // 20261101 ZJH 它代表的输入身份（已按上一轮的别名换过）
        const QString strSrcKey = abi::ResultTable::keyOf(n.strName, QStringLiteral("sourceFile"));  // 20261031 ZJH 它读的文件名键
        // 20261031 ZJH 有就记下这一轮读的文件
        if (table.hasScalar(strSrcKey) && !table.scalar(strSrcKey).isEmpty()) res.strSourceFile = table.scalar(strSrcKey).first().toString();
        break;   // 20260908 ZJH 只认第一个 ImageSource 节点：多头节点的流程不在 S1 范围内
    }
    // 20261102 ZJH 钉图 P1：钉图时图像源按相机来源跑、表里的 sourceFile 是空串——来源文件照编辑器按调机图给的填（「当前图加为」记来源）
    if (bPinned) res.strSourceFile = req.strPinSourceFile;
    abi::FramePtr pFrameOut;                        // 20261031 ZJH 最终交给界面的显示帧
    if (bImg) pFrameOut = pFrameLocal;              // 回填成功：界面看到的就是算子看到的那张文件图
    else if (req.pFrame) pFrameOut = req.pFrame;    // 没回填到（没有 ImageSource 节点，或它这轮没写出 image）但有外部帧：退回原始帧
    else pFrameOut = pFrameLocal;                   // 两者都没有：给个空白 Frame 占位，不让 view.pFrame 是空指针

    for (const QString& strScalarKey : table.scalarKeys()) res.scalars.insert(strScalarKey, table.scalar(strScalarKey));   // 20260915 ZJH U-06
    // 20260925 ZJH B5：收图（契约见 LocalRunResult::images 的注释）。遍历实例里的全部算子——含停用的：引擎给停用的
    // 出图节点转发了上游那张（FlowEngine.cpp::forwardImageOfSkipped），下游读的正是它，看得见才对得上
    {
        QHash<QString, abi::ToolStatus> mapStatus;   // 节点名 → 这一轮的状态（报告里没有的不收，见下）
        // 20261031 ZJH 把报告里每个节点的状态记下
        for (const vision::NodeReport& nrImg : res.report.nodes) mapStatus.insert(nrImg.strName, nrImg.status);
        // 20261031 ZJH 逐个算子实例收图
        for (const auto& kv : m_pInst->tools) {
            if (!kv.second) continue;   // 实例化失败的空位（理论上 instantiate 失败早已整条返回，防一手）
            // 20260925 ZJH P3 复查 R10：**报告里没有的节点不收**。单跑时表是上一轮留下的，单跑节点下游那些这一轮根本没跑
            // （引擎跑完单跑节点就停，不进报告），表里是按旧上游算出来的图；原先缺席按 Skipped 算、照收。
            // 整条跑与运行到此从空表开始，缺席节点本来就没图，这条对它们没有影响
            const auto itSt = mapStatus.constFind(kv.first);
            if (itSt == mapStatus.constEnd()) continue;  // 20261031 ZJH 报告里没有：不收
            const abi::ToolStatus st = itSt.value();     // 20261031 ZJH 这一轮的状态
            // 只收「跑成了」（Ok / NotFound = 跑完判 NG）与「没跑」（Skipped：上游缓存、停用转发）的；失败的一律不收
            const bool bUsable = st == abi::ToolStatus::Ok || st == abi::ToolStatus::NotFound || st == abi::ToolStatus::Skipped;
            if (!bUsable) continue;                      // 20261031 ZJH 失败的不收
            // 20261031 ZJH 它声明的每个输出字段
            for (const abi::FieldDesc& fd : kv.second->outputFields()) {
                const QString strImgKeyOut = abi::ResultTable::keyOf(kv.first, fd.strName);                     // 20261031 ZJH 结果表里的键
                if (table.hasImage(strImgKeyOut)) res.images.insert(strImgKeyOut, table.image(strImgKeyOut));   // 只拷句柄
            }
        }
    }
    // 20260918 ZJH 「单个节点运行」：把这一轮的表与"真跑过的节点"留给下一轮当上游缓存。
    // 单跑那一轮也要留——连着单跑两次同一个节点，第二次读的仍是同一批上游结果（表是整份传下去的）。
    // 跑过的名字只收非 Skipped 的：被跳过的节点没有新结果，但上一轮的记录要留着（单跑 A 之后再单跑 B，
    // B 的前驱 A 上一轮是跑过的——所以这里对 Skipped 的节点保留它在 m_setRanPrev 里的既有资格，只增不减）
    m_tablePrev = table;
    m_strTableKey = strTableKey;   // 20260929 ZJH ③ 修复（P4-3）：拓扑 + 工位 + 标定 + 输入帧
    if (strOnly.isEmpty()) m_setRanPrev.clear();   // 整条/运行到此：这一轮的报告就是全部事实，旧记录作废
    // 20261031 ZJH 收这一轮真跑过的节点名
    for (const vision::NodeReport& nrPrev : res.report.nodes) {
        if (nrPrev.status != abi::ToolStatus::Skipped) m_setRanPrev.insert(nrPrev.strName);  // 20261031 ZJH 不是跳过的才收
    }

    res.view.strStation = req.strStation;  // 20261031 ZJH 工位名
    res.view.nRunSeq    = rc.nRunSeq;      // 20261031 ZJH 本执行器的运行序号
    res.view.bHasFrame  = true;            // 20261031 ZJH 试跑总有帧（至少是占位帧）
    res.view.pFrame      = pFrameOut;      // 20261031 ZJH 回填后的显示帧
    res.view.pDisplay    = pPack;          // 20261031 ZJH 显示包
    res.view.bOk         = pPack->bOk;     // 20261031 ZJH 工位判定口径的合格
    res.view.bEngineOk   = res.report.bOk;  // 20261031 ZJH 引擎全部节点 Ok
    res.view.bAborted    = res.report.bAborted;  // 20261031 ZJH 是否被停止
    res.view.nTotalUs    = res.report.nTotalUs;  // 20261031 ZJH 引擎耗时
    res.nTotalUs          = res.report.nTotalUs;  // 20261031 ZJH 结果里也带一份耗时
    res.bOk = true;   // 20260908 ZJH 跑到这里就是「流程走完了」，不代表判定合格——合格与否看 res.view.bOk（§2 原则 3）
    return res;       // 20261031 ZJH 交回结果
}

// 20261031 ZJH 异步路径的一轮：跑完连同异常兜底一起发「done」
void LocalFlowRunnerWorker::runAndReport(const LocalRunRequest& req) {
    // 20260909 ZJH 修复轮1 M3+M4：异步路径的异常兜底，且只在这里（Worker 自己的成员函数）emit 自己的信号。
    // runImpl 内部——含它调用的 FlowEngine::instantiate/applyParams——没有全程 try/catch 保护：FlowEngine::run
    // 自己包了"逐节点跑算子"那一段（FlowEngine.cpp 的 try/catch，把算子抛出的异常转成 Failed 状态），但
    // instantiate()/applyParams() 本身不含 try/catch，插件的 applyParams（比如形状匹配训练路径）万一抛出
    // 未捕获的异常（HALCON HException 或别的），会从这个跑在 Qt 事件循环里的槽穿出去——Qt 官方文档对"异常穿过
    // 事件循环"的态度是未定义行为，MSVC 上实测多半直接 std::terminate 把整个进程带走。runSync() 是调用方自己
    // 在自己的调用栈上同步调，异常能正常传给调用方处理（见 I2 硬性约定），不需要在这里兜底；但 start() 派出去
    // 的这条异步路径没有"调用方的栈"可以传，必须在这里截住，转成 LocalRunResult::strError 发出去，绝不能让
    // 一次算子/插件的异常带崩整个界面进程
    LocalRunResult res;
    try {  // 20261031 ZJH 插件抛出的异常在这里截住
        res = runImpl(req);  // 20261031 ZJH 跑一轮
    } catch (...) {          // 20261031 ZJH 任何异常
        // 20260929 ZJH 规范审查 P0-6：原来分 std::exception / 其余两支，HALCON 异常只剩「未知异常类型」。统一取文本
        res.strError = tr("本地试跑异常：%1").arg(vision::describeCurrentException());
    }
    emit done(res);  // 20261031 ZJH 交回结果（经排队连接到主线程）
}

}

#include "LocalFlowRunner.moc"
