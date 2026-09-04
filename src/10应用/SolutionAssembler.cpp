#include "SolutionAssembler.h"
#include "CameraSpec.h"     // 20260904 ZJH Task 6：build() 用它把相机段解析成强类型规格再按品牌分发
#include "FrameBuilder.h"
#include "Logger.h"
#include "PathExpand.h"
#include "PluginCamera.h"   // 20260904 ZJH Task 6：非 Sim 相机走这个类
#include <QDir>
#include <QJsonObject>
#include <QThread>
#include <algorithm>        // 20260905 ZJH 终审修复波（I4）：原来的 std::max（插件路径池块数取较大者）已删，
                            // 现存唯一用途是 startAll() 里 std::min<qsizetype>（Sim 相机只发触发序列第一条）

namespace quartz::app {

using namespace quartz::vision;

namespace {
// 20260903 ZJH Ruling 13：build() 里除了「已在跑」那条早退，往下任何一条 return false 都必须让三个容器回到清空
// 状态再走——某工位有多台相机、前面几台 open() 成功、后面一台失败时，这一站的局部 pRunner（还没 push 进
// m_vecRunners）在失败分支返回时被析构，但它的裸指针可能已经塞进了前面成功那台相机的 m_mapFanout 条目，
// 不清空就是悬空指针。用一个通用的作用域退出守卫代替在每条 return false 前手写三行 clear()：构造时记下要做的
// 收尾动作，析构时如果没被 dismiss() 就执行；唯一的成功路径（return true 之前）显式 dismiss()，其余分支
// （含以后新增的失败分支）离开作用域时自动收尾，不用每处都记得改。模板而非 std::function：闭包类型在编译期
// 确定，没有类型擦除开销，也不需要额外 #include <functional>
template <typename Fn>
class ScopeGuard {
public:
    explicit ScopeGuard(Fn fn) : m_fn(std::move(fn)) {}
    ~ScopeGuard() { if (m_bArmed) m_fn(); }
    ScopeGuard(const ScopeGuard&) = delete;
    ScopeGuard& operator=(const ScopeGuard&) = delete;
    void dismiss() { m_bArmed = false; }
private:
    Fn   m_fn;
    bool m_bArmed = true;
};
template <typename Fn> ScopeGuard<Fn> makeScopeGuard(Fn fn) { return ScopeGuard<Fn>(std::move(fn)); }
}
// 20260903 ZJH Ruling 15 的触发模式 → 帧触发来源映射原来在这里本地一份；终审 M1 之后 StationRunner 的超时记录
// 也要同一份映射，两处各写一个 switch 迟早改歪一边，故上移到 Station.h/.cpp 的 triggerSourceOf()，理由写在那边

SolutionAssembler::SolutionAssembler(ToolRegistry& registry, const CameraPluginHost* pCamHost)
    : m_registry(registry), m_pCamHost(pCamHost) {}
SolutionAssembler::~SolutionAssembler() { stopAll(); }

int SolutionAssembler::halconThreadsPerStation(int nStations) {
    const int nCores = QThread::idealThreadCount() > 0 ? QThread::idealThreadCount() : 1;
    const int nPer = nStations > 0 ? nCores / nStations : nCores;
    return nPer < 1 ? 1 : nPer;
}

QVector<QPair<QString, QString>> SolutionAssembler::triggerFeatureSequence(vision::TriggerMode mode, const QString& strTriggerLine) {
    using P = QPair<QString, QString>;
    switch (mode) {
    case vision::TriggerMode::Continuous:
        return {P{QStringLiteral("TriggerMode"), QStringLiteral("Off")}};
    case vision::TriggerMode::Hardware:
        // 20260904 ZJH 顺序有意义，别调换：TriggerActivation 在 TriggerMode=Off 时不可访问（真机实测 0x80000106）
        return {P{QStringLiteral("TriggerMode"), QStringLiteral("On")},
                P{QStringLiteral("TriggerSource"), strTriggerLine},
                P{QStringLiteral("TriggerActivation"), QStringLiteral("RisingEdge")}};
    case vision::TriggerMode::Software:
    case vision::TriggerMode::Comm:
        // 20260904 ZJH 通信触发在相机侧与软触发完全一样，差别只在谁来按那一下（S3 的通信层）
        return {P{QStringLiteral("TriggerMode"), QStringLiteral("On")},
                P{QStringLiteral("TriggerSource"), QStringLiteral("Software")}};
    }
    return {};
}

void SolutionAssembler::resetContainers() {
    // 20260903 ZJH build() 开局清空与失败回滚共用这一份：三个容器永远同生共死，不能只清一部分
    m_mapCameras.clear();
    m_vecRunners.clear();
    m_mapFanout.clear();
}

bool SolutionAssembler::build(const Solution& solution, const SimCameraConfig& camTemplate, QString* pErr) {
    if (m_bStarted) { if (pErr) *pErr = QStringLiteral("already started"); return false; }
    resetContainers();
    // 20260903 ZJH Ruling 13：从这里开始任何一条失败 return 都要让三个容器回到空状态，见上面 ScopeGuard 的注释；
    // 只有函数末尾成功路径会 dismiss()
    auto guard = makeScopeGuard([this] { resetContainers(); });
    int nLocal = 0;
    for (const StationDef& def : solution.stations) if (def.strExecutor == QStringLiteral("local")) ++nLocal;
    const int nThreads = halconThreadsPerStation(nLocal);
    for (const StationDef& def : solution.stations) {
        if (def.strExecutor != QStringLiteral("local")) {
            QZ_LOGW("Assembler", QStringLiteral("station %1 executor %2 not supported yet, skipped").arg(def.strName, def.strExecutor));
            continue;
        }
        if (def.trigger == TriggerMode::Comm) {
            if (pErr) *pErr = QStringLiteral("工位 %1：Comm 触发要 S3 的通信层").arg(def.strName);
            return false;
        }
        auto pRunner = std::make_unique<StationRunner>(def, m_registry, nThreads);
        for (const QString& strCam : def.lstCameras) {
            // 20260904 ZJH Task 6：相机段先解析成强类型 CameraSpec——不管这台相机是不是第一次被引用都重新解析
            // 一遍；fromJson 是纯函数（同一个 strCam 对应同一段 camJson，方案对象在 build() 期间不会被别的线程改），
            // 第二次起重复解析只是重复计算不是重复副作用，换来的是 strTriggerLine 在每个引用它的工位这里都能
            // 就地拿到，不用另外为「相机名 → 触发线」开一张表。解析失败（如 poolBlocks 越界）直接让 build() 失败，
            // 原样带出 CameraSpec::fromJson 给的原因，只加一层「哪台相机」的前缀（与本函数其余错误文案的风格一致）
            const QJsonObject camJson = solution.cameras.value(strCam).toObject();
            CameraSpec spec;
            QString strSpecErr;
            if (!CameraSpec::fromJson(strCam, camJson, &spec, &strSpecErr)) {
                if (pErr) *pErr = QStringLiteral("相机 %1 解析失败：%2").arg(strCam, strSpecErr);
                return false;
            }
            if (!m_mapCameras.count(strCam)) {
                // 20260904 ZJH 终审 I4：池块数回到 spec §5.1 的形状「队列容量 × 2 + 4 + 消费该相机的工位数」。
                // 原实现是「模板给的块数 + 2 × 方案里**全部**工位数」，两处都不对：
                // ① 基数不该是模板的固定值，队列容量才是决定在途帧数的那个量（队列满 + 正在跑 + 采集侧刚借出）；
                // ② 加数按方案总工位数是白给——不把这台相机写进 cameras 的工位一块也不会持。改成数「真的消费这台相机」的工位，
                //    每个这样的工位在最坏路径上多持 1 帧（节流器留的那条最新记录；桥的在途事件已被 SignalBridge 的
                //    在途上限兜住，不再是无界持帧方，所以这里 ×1 就够，见 SignalBridge::kMaxInFlight）。
                // 队列容量取所有消费工位里最大的那个——同一台相机喂多个工位时，最深的那条队列决定在途上限。
                // 20260904 ZJH Task 6：两条分支（Sim/插件）共用这一段计数，各自怎么用这两个数见下方两个分支
                int nConsumers = 0, nQueueCap = 0;
                for (const StationDef& consumer : solution.stations) {
                    if (!consumer.lstCameras.contains(strCam)) continue;
                    ++nConsumers;
                    if (consumer.nQueueCapacity > nQueueCap) nQueueCap = consumer.nQueueCapacity;
                }
                if (spec.isSim()) {
                    // 20260903 ZJH S1：方案 cameras 段覆盖模板；回放目录不存在就退回合成图并记警告，程序照常起（设计 §7.1）
                    // 20260904 ZJH Task 6：S1 行为一字不改——这里刻意不用上面刚解析出来的 spec 同名字段（folder/loop/
                    // fps/width/height/startIndex）：CameraSpec::fromJson 对这几个键的缺省值来自结构体自身的硬编码
                    // 默认值，不认识 camTemplate；方案没写某键时，本分支要保留的是「用 camTemplate 的值」而不是
                    // 「换成 CameraSpec 的默认值」——两者眼下可能凑巧相等，但那是巧合不是约定，不能依赖
                    SimCameraConfig cfg = camTemplate;
                    cfg.strName = strCam;
                    if (camJson.contains(QStringLiteral("folder"))) cfg.strFolder = camJson.value(QStringLiteral("folder")).toString();
                    if (camJson.contains(QStringLiteral("loop"))) cfg.bLoop = camJson.value(QStringLiteral("loop")).toBool(true);
                    if (camJson.contains(QStringLiteral("fps"))) cfg.dFps = camJson.value(QStringLiteral("fps")).toDouble(cfg.dFps);
                    if (camJson.contains(QStringLiteral("width"))) cfg.nWidth = camJson.value(QStringLiteral("width")).toInt(cfg.nWidth);
                    if (camJson.contains(QStringLiteral("height"))) cfg.nHeight = camJson.value(QStringLiteral("height")).toInt(cfg.nHeight);
                    if (camJson.contains(QStringLiteral("startIndex"))) cfg.nStartIndex = camJson.value(QStringLiteral("startIndex")).toInt(0);
                    const bool bExplicitPoolBlocks = camJson.contains(QStringLiteral("poolBlocks"));   // 20260904 ZJH 方案显式给了就以它为基数，见下
                    if (bExplicitPoolBlocks) cfg.nPoolBlocks = camJson.value(QStringLiteral("poolBlocks")).toInt(cfg.nPoolBlocks);
                    if (!cfg.strFolder.isEmpty() && !QDir(abi::expandEnv(cfg.strFolder)).exists()) {
                        QZ_LOGW("Assembler", QStringLiteral("相机 %1 的回放目录不存在（%2），退回合成图").arg(strCam, cfg.strFolder));
                        cfg.strFolder.clear();
                    }
                    // 20260904 ZJH 方案里显式写了 poolBlocks 就以它为基数：现场按实机调大过的值不该被公式悄悄覆盖掉
                    cfg.nPoolBlocks = (bExplicitPoolBlocks ? cfg.nPoolBlocks : nQueueCap * 2 + 4) + nConsumers;
                    auto pCam = std::make_unique<SimCamera>(cfg);
                    QString strErr;
                    if (!pCam->open(strCam, &strErr)) { if (pErr) *pErr = QStringLiteral("相机 %1 打不开：%2").arg(strCam, strErr); return false; }
                    m_mapCameras[strCam] = std::move(pCam);
                } else {
                    // 20260904 ZJH Task 6 插件路径（S2）：按 spec.strBrand 问宿主要函数表，找不到就直接失败——
                    // 报文点名品牌与已加载品牌清单，现场一眼看出是没部署这个品牌的插件还是方案里牌子名打错字
                    if (!m_pCamHost) {
                        // 20260905 ZJH 终审修复波（M5/⑲）：原报文「未加载相机插件宿主」不点名是哪台相机、
                        // 哪个品牌撞上的——多相机方案里现场看到这句话得自己去反查是哪一行 cameras 配置引发的。
                        // 补齐两处点名，与下面「找不到品牌」分支的报文风格一致
                        if (pErr) *pErr = QStringLiteral("相机 %1（品牌 %2）需要相机插件，但未加载相机插件宿主").arg(strCam, spec.strBrand);
                        return false;
                    }
                    const QuartzCameraVTable* pVt = m_pCamHost->vtableOf(spec.strBrand);
                    if (!pVt) {
                        if (pErr) *pErr = QStringLiteral("找不到品牌 %1 的相机插件，已加载的品牌：%2")
                                              .arg(spec.strBrand, m_pCamHost->brands().join(QStringLiteral(", ")));
                        return false;
                    }
                    // 20260905 ZJH 终审修复波（I4）：改成与上面 Sim 分支同一条规则——(bExplicit ? spec.nPoolBlocks
                    // : 派生值) + nConsumers，去掉原来的 std::max。旧写法「取较大者」在用户显式调小 poolBlocks
                    // （比如现场刻意压内存）时会被派生值悄悄顶回去，与 Sim 分支「方案显式给了就以它为基数」这条
                    // 早就定下的原则矛盾——两条分支该是同一条规则，不该因为走的是插件相机就换一套语义。
                    // CameraSpec::fromJson 不区分「用户没写 poolBlocks」与「用户写了但恰好等于缺省值 8」，
                    // 所以这里另外问一次 camJson 本身有没有这个键（camJson 是上面已经解析出 spec 的同一段 JSON）
                    const bool bExplicitPoolBlocks = camJson.contains(QStringLiteral("poolBlocks"));
                    const int nDerivedPoolBlocks = nQueueCap * 2 + 4;
                    const int nFinalPoolBlocks = (bExplicitPoolBlocks ? spec.nPoolBlocks : nDerivedPoolBlocks) + nConsumers;
                    if (bExplicitPoolBlocks && nFinalPoolBlocks != spec.nPoolBlocks) {
                        // 20260905 ZJH 终审修复波（㉑）：最终值与用户显式值不同时打一行 Info——差值只可能来自
                        // +nConsumers，现场看统计面板里的池总数对不上方案文件写的数字时，日志能直接说明差值
                        // 是怎么来的，不用去翻公式
                        QZ_LOGI("Assembler", QStringLiteral("相机 %1 poolBlocks %2 → %3（+%4 个消费工位）")
                                                  .arg(strCam).arg(spec.nPoolBlocks).arg(nFinalPoolBlocks).arg(nConsumers));
                    }
                    spec.nPoolBlocks = nFinalPoolBlocks;
                    auto pCam = std::make_unique<PluginCamera>(pVt, spec);
                    QString strErr;
                    if (!pCam->open(spec.strSerial, &strErr)) { if (pErr) *pErr = QStringLiteral("相机 %1 打不开：%2").arg(strCam, strErr); return false; }
                    m_mapCameras[strCam] = std::move(pCam);
                }
            }
            // 20260903 ZJH Ruling 15：这一站的触发源标签在这里算好存进扇出条目，startAll() 的逐帧回调直接读，不用每帧现算
            // 20260904 ZJH Task 6：一并存 spec.strTriggerLine，理由见 FanoutTarget 定义处注释
            m_mapFanout[strCam].push_back({pRunner.get(), triggerSourceOf(def.trigger), spec.strTriggerLine});
            if (def.trigger == TriggerMode::Software) {
                // 20260903 ZJH 软触发工位：工位的触发函数直接戳相机；一个工位多台相机时戳第一台（v1）
                // 20260904 ZJH Task 6：这里不再自己 setFeature("TriggerMode","On")——统一挪到 startAll() 里
                // 按 triggerFeatureSequence 下发（排在相机段 features 之后、startGrab 之前，能覆盖用户在
                // features 里手写的 TriggerMode），build() 这一步只管把工位的触发函数接上相机的 softTrigger，
                // 两件事分开各管各的，不重复下发一次
                if (strCam == def.lstCameras.first()) {
                    ICamera* pCam = m_mapCameras[strCam].get();
                    pRunner->setTriggerFn([pCam] { return pCam->softTrigger(); });
                }
            }
        }
        m_vecRunners.push_back(std::move(pRunner));
    }
    // 20260903 ZJH 终审 I6：同一台相机被多个工位共用时，触发模式必须一致。TriggerMode 是相机自己仅有一份的属性，
    // 一个 Software 工位把它切成 On，共用同一台相机的 Continuous 工位就永远等不到帧——`startAll()` 照样返回 true，
    // 进程照样在跑，那个工位的计数永远是 0，一条错误都不打。「工位安静地不工作」在现场最难查，排查方向还会被
    // 指向相机或算子。装配器是唯一看得见全局扇出关系的地方，检测成本只是一个循环，那就在装配期直接拒绝。
    // 放在这里（guard.dismiss() 之前）：拒绝时守卫照常把三个容器清空回「从未 build 过」
    for (const auto& [strCam, vecTargets] : m_mapFanout) {
        for (size_t i = 1; i < vecTargets.size(); ++i) {
            if (vecTargets[i].source == vecTargets.front().source) continue;
            // 20260903 ZJH 报文用 triggerModeName 而不是把枚举转成整数：现场看到的要是「Continuous 与 Software」，
            // 不是「0 与 2」。工位名从扇出条目里的运行实例反查，两边都点名，用户一眼知道改哪两处
            const StationDef& defFirst = vecTargets.front().pRunner->def();
            const StationDef& defOther = vecTargets[i].pRunner->def();
            if (pErr) *pErr = QStringLiteral("相机 %1 被触发模式不同的工位共用（工位 %2 是 %3，工位 %4 是 %5），v1 不支持")
                                  .arg(strCam, defFirst.strName, QLatin1String(triggerModeName(defFirst.trigger)),
                                       defOther.strName, QLatin1String(triggerModeName(defOther.trigger)));
            return false;
        }
    }
    guard.dismiss();   // 20260903 ZJH 走到这里说明全部工位都装配成功，容器保留，不回滚
    return true;
}

void SolutionAssembler::bindSolution(Solution& solution) {
    // 20260903 ZJH 终审 I4：§5.6 热更新链的中间一跳——方案侧校验通过后，把值转给对应工位的运行实例，下一轮生效。
    // 回调在调用线程（界面/控制线程）同步执行，StationRunner::setParam 自己再校验一次并入队，工作线程两轮之间应用。
    // 回调裸捕获 this：本装配器必须比 solution 活得久（谁调 bindSolution 谁保证声明顺序）
    solution.setParamChanged([this](const QString& strStation, const QString& strNode,
                                    const QString& strKey, const QVariant& value) {
        StationRunner* pRunner = runner(strStation);
        if (!pRunner) return;   // 20260903 ZJH 工位没装配（slave:* 执行器 / 本机不跑它）：方案里改了，本机没有运行实例可通知，不是错误
        QString strErr;
        if (!pRunner->setParam(strNode, strKey, value, &strErr))
            QZ_LOGW("Assembler", QStringLiteral("%1/%2/%3 热更新失败：%4").arg(strStation, strNode, strKey, strErr));
    });
}

bool SolutionAssembler::startAll(QString* pErr) {
    if (m_bStarted) return true;
    for (auto& pRunner : m_vecRunners) {
        if (!pRunner->start(pErr)) { stopAll(); return false; }
    }
    for (auto& [strCam, pCam] : m_mapCameras) {
        ICamera* pCamRaw = pCam.get();
        const QString strName = strCam;
        std::vector<FanoutTarget> vecTargets = m_mapFanout[strCam];
        // 20260903 ZJH Ruling 15：一台相机的一帧只建一个 Frame 对象、扇出给所有目标共用同一个 FramePtr——池块的归还
        // 回调（FrameBuilder.cpp 的 clearProc）挂在 HImage 身上，同一块内存建两个 HImage 就是两次归还、双重释放。
        // 所以触发源标签只能整帧共用一个值，取第一个目标工位算好的那个；触发模式不一致的共用相机已经在 build() 里
        // 被拒绝（终审 I6），走到这里的目标标签必然全都一样，取哪个都相同
        const abi::TriggerSource source = vecTargets.empty() ? abi::TriggerSource::Continuous : vecTargets.front().source;

        // 20260904 ZJH Task 6：在 startGrab 之前、按这台相机对应工位的触发模式下发 triggerFeatureSequence——
        // 必须排在 startGrab 之前（相机此时还没真正开始取流，改触发相关特征是安全的），也必须排在相机段自己的
        // features 之后（features 在 open() 里已经下发过，见 PluginCamera::open() 步骤③注释），因为这一组要能
        // 覆盖用户在 features 里手写的 TriggerMode——顺序反了，方案作者想在 features 里关掉触发反而会被这里
        // 悄悄覆盖回去，因果颠倒的坑很难现场查出来。触发模式与触发线同 source 一样取第一个目标工位算好的那份
        // （vecTargets 为空是防御性分支，理论到不了——建过的相机在 build() 里必然至少有一条扇出，见 m_mapFanout 的写入处）
        const TriggerMode mode = vecTargets.empty() ? TriggerMode::Continuous : vecTargets.front().pRunner->def().trigger;
        const QString strTriggerLine = vecTargets.empty() ? QString() : vecTargets.front().strTriggerLine;
        const QVector<QPair<QString, QString>> vecTrigSeq = triggerFeatureSequence(mode, strTriggerLine);
        // 20260904 ZJH SimCamera::setFeature 不认识 TriggerSource/TriggerActivation（该函数里未知特征名直接
        // 返回 false，只认 TriggerMode/Fps/Folder/Loop/StartIndex/ExposureTime/Gain），全量下发会在第二条就把
        // startAll() 拖垮——Continuous 模式的序列本来就只有一条不受影响，但 Software 模式的模拟相机场景会
        // 因为这一条新增下发直接启动失败，S1 回放不能因为这个跟真机对齐的动作而起不来。模拟相机唯一需要生效
        // 的只是「触发模式开关」本身（决定定时器要不要自己产帧），所以 isSim 分支只发序列的第一条；插件相机
        // （真机／假插件）四条特征都认，全量下发
        const bool bIsSim = pCamRaw->brand() == QStringLiteral("Sim");
        const qsizetype nSendCount = bIsSim ? std::min<qsizetype>(1, vecTrigSeq.size()) : vecTrigSeq.size();
        for (qsizetype i = 0; i < nSendCount; ++i) {
            QString strTrigErr;
            if (!pCamRaw->setFeature(vecTrigSeq[i].first, vecTrigSeq[i].second, &strTrigErr)) {
                if (pErr) *pErr = QStringLiteral("相机 %1 下发触发特征 %2 失败：%3").arg(strName, vecTrigSeq[i].first, strTrigErr);
                stopAll();
                return false;
            }
        }

        if (!pCamRaw->startGrab([pCamRaw, strName, vecTargets, source](const RawFrame& raw) {
                QString strBuildErr;
                abi::FramePtr p = buildFrame(raw, pCamRaw->pool(), strName, source, &strBuildErr);
                if (!p) return;
                for (const FanoutTarget& target : vecTargets) target.pRunner->queue().push(p);   // 20260903 ZJH 同一帧扇出；满了各自丢最旧
            }, pErr)) {
            stopAll();
            return false;
        }
    }
    m_bStarted = true;
    return true;
}

void SolutionAssembler::stopAll() {
    for (auto& [strCam, pCam] : m_mapCameras) pCam->stopGrab();   // 20260903 ZJH 先停源：工位停了以后没人再往队列推
    for (auto& pRunner : m_vecRunners) pRunner->stop();
    m_bStarted = false;
}

void SolutionAssembler::setPublisher(RecordPublisher fn) {
    for (auto& pRunner : m_vecRunners) pRunner->setPublisher(fn);
}

QStringList SolutionAssembler::stationNames() const {
    QStringList lst;
    for (const auto& pRunner : m_vecRunners) lst << pRunner->def().strName;
    return lst;
}

StationRunner* SolutionAssembler::runner(const QString& strStation) {
    for (auto& pRunner : m_vecRunners) if (pRunner->def().strName == strStation) return pRunner.get();
    return nullptr;
}

ICamera* SolutionAssembler::camera(const QString& strCamera) {
    const auto it = m_mapCameras.find(strCamera);
    return it == m_mapCameras.end() ? nullptr : it->second.get();
}

}
