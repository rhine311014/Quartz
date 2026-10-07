// 20261006 ZJH BetterVision 对位复刻 P1-4（D 阶段）：对位的接线（说明见 AlignAssembler.h 文件头）。
#include "AlignAssembler.h"
#include "AlignEngineTypes.h"   // 20261006 ZJH P2-2a align::alignAuxMaskAt / alignAuxMaskText：品种的对位方式在每个位置要哪些辅助点（评审 m3 按位置）
#include "BvConfigImporter.h"   // align::BvConfigImporter::recoverInterruptedCommit：上次导入中断的整批回滚
#include "BvRoughModel.h"       // 20261007 ZJH P2-4a tools::bv::auxCapabilityOfNodeParams：BV 粗定位节点按品种实际能出的辅助点（末尾带进 BvFineModel.h）
#include "BvImageTransferModel.h"   // 20261007 ZJH P2 收口 M4 tools::bv::transferFromParams / transferToParams：位置级取图变换一致性
#include "Clock.h"              // 20261006 ZJH foundation::nowUs：重装前共同截止（评审 F7）
#include "StationFrameSource.h" // 20261006 ZJH vision::frameSourceOf：工位的图是不是相机来的（评审 F5 共用相机检查）
#include <QThread>              // 20261006 ZJH QThread::msleep：共同截止内轮询（评审 F7）
#include "CommPool.h"           // comm::CommPool：通道池
#include "ICommChannel.h"       // comm::ICommChannel：通道
#include "Logger.h"             // QZ_LOG*
#include "Paths.h"              // foundation::Paths::recipes：运行数据缺省根
#include "Solution.h"           // vision::Solution：方案
#include "SolutionAssembler.h"  // 装配器：工位、通道池、钩子
#include "StationRunner.h"      // StationRunner::def：位置工位的触发方式
#include <QCoreApplication>     // QCoreApplication::translate：报错在产生处翻译
#include <QJsonDocument>        // 复用判据的规范化文本
#include <QJsonObject>          // 工位 extra.engineOptions
#include <algorithm>            // std::find_if、std::max
#include <utility>              // 20261007 ZJH P2-4a 评审 M1 std::pair：定位节点带上它是哪一侧

namespace quartz::app {

namespace {

constexpr const char* kLogTag = "AlignAssembler";   // 20261006 ZJH 日志模块名
constexpr const char* kBvRoughType = "BvRoughLocate";   // 20261007 ZJH P2-4a BV 粗定位节点类型名（辅助点按品种模板核）

// 20261006 ZJH 写错误并返回假
bool fail(QString* pErr, const QString& strMsg) {
    // 20261006 ZJH 调用方要原因才写
    if (pErr != nullptr) {
        *pErr = strMsg;
    }
    return false;   // 20261006 ZJH 恒假
}

}  // namespace

// ============================================================================
// 20261006 ZJH BvChannelWordIo
// ============================================================================

align::BvIoError BvChannelWordIo::toBvError(comm::CommErrorKind eKind) {
    switch (eKind) {                                                         // 20261006 ZJH 枚举全覆盖、不写 default（漏值 /w44062 报）
        case comm::CommErrorKind::None:     return align::BvIoError::None;      // 20261006 ZJH 成功
        case comm::CommErrorKind::LinkDown: return align::BvIoError::LinkDown;  // 20261006 ZJH 链路不通
        case comm::CommErrorKind::Timeout:  return align::BvIoError::Timeout;   // 20261006 ZJH 应答超时
        case comm::CommErrorKind::PlcNak:   return align::BvIoError::PlcNak;    // 20261006 ZJH PLC 拒绝
        case comm::CommErrorKind::Encode:   return align::BvIoError::Encode;    // 20261006 ZJH 编码失败
        case comm::CommErrorKind::Decode:   return align::BvIoError::Decode;    // 20261006 ZJH 解码失败
    }
    return align::BvIoError::LinkDown;   // 20261006 ZJH 兜底（上面已全覆盖）
}

int BvChannelWordIo::maxWords() const {
    comm::ICommChannel* pChannel = m_pChannel.load();          // 20261006 ZJH 当前通道
    return pChannel != nullptr ? pChannel->maxWordsPerRequest() : 0;   // 20261006 ZJH 没绑为 0
}

comm::ICommChannel* BvChannelWordIo::precheck(int nCount, align::BvIoError* pError, QString* pMsg) const {
    comm::ICommChannel* pChannel = m_pChannel.load();   // 20261006 ZJH 当前通道
    // 20261006 ZJH 没绑通道（装配失败、或方案里删了这条通道）：按链路不通
    if (pChannel == nullptr) {
        if (pError != nullptr) *pError = align::BvIoError::LinkDown;   // 20261006 ZJH 分类
        if (pMsg != nullptr) *pMsg = QCoreApplication::translate("quartz::app::AlignAssembler", "PLC 通道「%1」没有装配").arg(m_strChannel);   // 20261006 ZJH 原文
        return nullptr;
    }
    const int nMax = pChannel->maxWordsPerRequest();   // 20261006 ZJH 通道单帧上限（主站 = 协议上限，从站 = 映像字数）
    // 20261006 ZJH 字数不在 [1, 上限]：通道不自动拆包，发了也是编码失败——这里不发，原因说清楚（BvLink 按 MaxWriteRegAddrNum 自己分包，
    // AlignAssembler 已把它钳到通道上限以内，走到这里说明配置被绕过了）
    if (nCount <= 0 || (nMax > 0 && nCount > nMax)) {
        if (pError != nullptr) *pError = align::BvIoError::Encode;   // 20261006 ZJH 分类
        if (pMsg != nullptr) *pMsg = QCoreApplication::translate("quartz::app::AlignAssembler", "PLC 通道「%1」一次最多 %2 个字，这一笔要 %3 个").arg(m_strChannel).arg(nMax).arg(nCount);
        return nullptr;
    }
    return pChannel;   // 20261006 ZJH 可以发
}

bool BvChannelWordIo::readWords(int nAddr, int nCount, QVector<quint16>* pOut, align::BvIoError* pError, QString* pMsg) {
    comm::ICommChannel* pChannel = precheck(nCount, pError, pMsg);   // 20261006 ZJH 检查
    // 20261006 ZJH 不能发
    if (pChannel == nullptr) {
        return false;
    }
    comm::CommErrorKind eKind = comm::CommErrorKind::None;   // 20261006 ZJH 失败分类
    QString strErr;                                          // 20261006 ZJH 失败原文
    // 20261006 ZJH 普通读（MMVA 等到位、读轴位、读绝对区）：被 PLC 拒绝时**不**补发开链路（评审 R3，BV 只在轮询读指令块时补）
    const bool bOk = pChannel->readWordsNoLinkOpen(nAddr, nCount, pOut, &strErr, &eKind);
    if (pError != nullptr) *pError = bOk ? align::BvIoError::None : toBvError(eKind);   // 20261006 ZJH 分类（成功一律 None）
    if (!bOk && pMsg != nullptr) *pMsg = strErr;                                         // 20261006 ZJH 失败才写原文
    return bOk;   // 20261006 ZJH 结论
}

bool BvChannelWordIo::readWordsOpenLinkOnReject(int nAddr, int nCount, QVector<quint16>* pOut, align::BvIoError* pError, QString* pMsg) {
    comm::ICommChannel* pChannel = precheck(nCount, pError, pMsg);   // 20261006 ZJH 检查
    // 20261006 ZJH 不能发
    if (pChannel == nullptr) {
        return false;
    }
    comm::CommErrorKind eKind = comm::CommErrorKind::None;   // 20261006 ZJH 失败分类
    QString strErr;                                          // 20261006 ZJH 失败原文
    // 20261006 ZJH 轮询读指令块：通道的普通读会在协议要求时（串口 62 收到 E1）补发开链路（S-FRM-02）
    const bool bOk = pChannel->readWords(nAddr, nCount, pOut, &strErr, &eKind);
    if (pError != nullptr) *pError = bOk ? align::BvIoError::None : toBvError(eKind);   // 20261006 ZJH 分类
    if (!bOk && pMsg != nullptr) *pMsg = strErr;                                         // 20261006 ZJH 原文
    return bOk;   // 20261006 ZJH 结论
}

bool BvChannelWordIo::writeWords(int nAddr, const QVector<quint16>& vecWords, align::BvIoError* pError, QString* pMsg) {
    comm::ICommChannel* pChannel = precheck(static_cast<int>(vecWords.size()), pError, pMsg);   // 20261006 ZJH 检查（字数）
    // 20261006 ZJH 不能发
    if (pChannel == nullptr) {
        return false;
    }
    comm::CommErrorKind eKind = comm::CommErrorKind::None;   // 20261006 ZJH 失败分类
    QString strErr;                                          // 20261006 ZJH 失败原文
    const bool bOk = pChannel->writeWords(nAddr, vecWords, &strErr, &eKind);   // 20261006 ZJH 一笔写（等写应答，绝不重发，C-03）
    if (pError != nullptr) *pError = bOk ? align::BvIoError::None : toBvError(eKind);   // 20261006 ZJH 分类
    if (!bOk && pMsg != nullptr) *pMsg = strErr;                                         // 20261006 ZJH 原文
    return bOk;   // 20261006 ZJH 结论
}

void BvChannelWordIo::reopenIfFaulted() {
    comm::ICommChannel* pChannel = m_pChannel.load();   // 20261006 ZJH 当前通道
    // 20261006 ZJH 绑着才转（BV 心跳里的 ReOpenComm：只投递、不等）
    if (pChannel != nullptr) {
        pChannel->reopenIfFaulted();
    }
}

// ============================================================================
// 20261006 ZJH AlignAssembler
// ============================================================================

AlignAssembler::AlignAssembler() = default;

AlignAssembler::~AlignAssembler() {
    clearAll();     // 20261006 ZJH 停并拆掉全部引擎（按「软件退出」停：析构只发生在退出路径）
    m_port.close(); // 20261006 ZJH 关端口（此时已无引擎在用）
    detachHook();   // 20261006 ZJH 装配器还活着（声明顺序保证）：摘掉钩子，它析构时调 stopAll 不会回调到已死的本对象
}

void AlignAssembler::setStatusListener(align::AlignEngineStatusListener fn) {
    m_fnListener = std::move(fn);   // 20261006 ZJH 记下：之后新建的引擎也挂
    // 20261006 ZJH 现有的引擎逐个挂上
    for (const auto& pSlot : m_vecSlots) {
        pSlot->pEngine->setStatusListener(m_fnListener);
    }
}

void AlignAssembler::setManualPickPortProvider(ManualPickPortFn fn) {
    m_fnPickPort = std::move(fn);   // 20261007 ZJH P2-5b 记下：每次 build 给全部引擎重设
    // 20261007 ZJH 现有的引擎：停着的才换（端口只能在引擎没运行时设，AlignEngine::setManualPickPort 的约定）
    for (const auto& pSlot : m_vecSlots) {
        if (!pSlot->pEngine->isRunning()) wireEngine(*pSlot);
    }
}

void AlignAssembler::setDisplaySwitchListener(DisplaySwitchFn fn) {
    m_fnDisplaySwitch = std::move(fn);   // 20261007 ZJH P2-5b 记下：之后新建的引擎也挂
    // 20261007 ZJH 现有的引擎逐个挂上（监听本身任意线程可设）
    for (const auto& pSlot : m_vecSlots) {
        const QString strWs = pSlot->strName;   // 20261007 ZJH 闭包按值捕获工位名
        const DisplaySwitchFn fnCopy = m_fnDisplaySwitch;   // 20261007 ZJH 拷一份（引擎线程上调，不碰本对象）
        pSlot->pEngine->setDisplaySwitchListener(fnCopy ? align::AlignDisplaySwitchFn([fnCopy, strWs](int n) { fnCopy(strWs, n); }) : align::AlignDisplaySwitchFn());
    }
}

void AlignAssembler::setProductOpListener(ProductOpFn fn) {
    m_fnProductOp = std::move(fn);   // 20261007 ZJH P2-5b 记下：之后新建的引擎也挂
    // 20261007 ZJH 现有的引擎逐个挂上
    for (const auto& pSlot : m_vecSlots) {
        const QString strWs = pSlot->strName;   // 20261007 ZJH 闭包按值捕获工位名
        const ProductOpFn fnCopy = m_fnProductOp;   // 20261007 ZJH 拷一份
        pSlot->pEngine->setProductOpListener(fnCopy ? align::AlignProductOpListener([fnCopy, strWs](const align::AlignProductOpEvent& ev) { fnCopy(strWs, ev); })
                                                    : align::AlignProductOpListener());
    }
}

void AlignAssembler::wireEngine(Slot& slot) const {
    // 20261007 ZJH 状态监听（P1-6b）
    if (m_fnListener) slot.pEngine->setStatusListener(m_fnListener);
    const QString strWs = slot.strName;   // 20261007 ZJH 工位名（闭包按值捕获：引擎线程上调，不碰本对象）
    // 20261007 ZJH P2-5b FCPI：带上工位名转给组合根
    if (m_fnDisplaySwitch) {
        const DisplaySwitchFn fnCopy = m_fnDisplaySwitch;   // 20261007 ZJH 拷一份
        slot.pEngine->setDisplaySwitchListener([fnCopy, strWs](int n) { fnCopy(strWs, n); });
    }
    // 20261007 ZJH P2-5b 品种动作：同上
    if (m_fnProductOp) {
        const ProductOpFn fnCopy = m_fnProductOp;   // 20261007 ZJH 拷一份
        slot.pEngine->setProductOpListener([fnCopy, strWs](const align::AlignProductOpEvent& ev) { fnCopy(strWs, ev); });
    }
    // 20261007 ZJH P2-5b 手动选点端口（引擎停着时才设：build 收尾时全部停着）
    if (!slot.pEngine->isRunning()) slot.pEngine->setManualPickPort(m_fnPickPort ? m_fnPickPort(strWs) : nullptr);
}

void AlignAssembler::detachHook() {
    // 20261006 ZJH 挂过才摘
    if (m_pAssembler != nullptr) {
        m_pAssembler->setBeforeTeardownHook({});   // 20261006 ZJH 挂空函数
        m_pAssembler = nullptr;                    // 20261006 ZJH 不再借用
    }
}

void AlignAssembler::stopEngines(bool bExit) {
    // 20261006 ZJH 评审 F7：先对全部在跑的引擎置停止标志——它们同时开始收尾（端口里的等待片间看到就收场）
    for (const auto& pSlot : m_vecSlots) {
        pSlot->pEngine->requestStop(bExit);   // 20261006 ZJH 没在跑是空操作
    }
    // 20261006 ZJH 再逐个收线程：此时各引擎都已在收尾，逐个 join 的总耗时 ≈ 最慢的一个
    for (const auto& pSlot : m_vecSlots) {
        pSlot->pEngine->stop(bExit);          // 20261006 ZJH 没在跑是空操作
    }
}

void AlignAssembler::clearAll() {
    // 20261006 ZJH 先全部停（析构时引擎自己也会停，这里显式停让停机日志按工位顺序出；评审 F7：同时收尾）
    stopEngines(true);
    m_vecSlots.clear();       // 20261006 ZJH 拆：引擎 → 运行数据 → 适配器（Slot 成员逆序）
    m_setStations.clear();    // 20261006 ZJH 没有位置工位了
    m_port.setStationMarkNodes({});   // 20261006 ZJH P1-5b 没有登记的定位节点了（端口不再给谁发待命）
    m_cfg = align::AlignConfig();   // 20261006 ZJH 回到「没有对位」
    m_mapRejected.clear();          // 20261007 ZJH P2 收口 M3：没有被拒的 BV 工位了
    m_mapWsWarnings.clear();        // 20261007 ZJH 逐工位告警清空
}

QString AlignAssembler::rejectionOf(const QString& strWorkstation) const {
    // 20261007 ZJH P2 收口 M3：按名找（不分大小写，同 engine）
    for (auto it = m_mapRejected.cbegin(); it != m_mapRejected.cend(); ++it) {
        if (it.key().compare(strWorkstation, Qt::CaseInsensitive) == 0) return it.value();   // 20261007 ZJH 被拒的原因
    }
    return QString();   // 20261007 ZJH 没被拒
}

QStringList AlignAssembler::warningsOf(const QString& strWorkstation) const {
    // 20261007 ZJH P2 收口 M3：按名找（不分大小写）
    for (auto it = m_mapWsWarnings.cbegin(); it != m_mapWsWarnings.cend(); ++it) {
        if (it.key().compare(strWorkstation, Qt::CaseInsensitive) == 0) return it.value();   // 20261007 ZJH 这个工位的告警
    }
    return QStringList();   // 20261007 ZJH 没有
}

void AlignAssembler::discard() {
    clearAll();      // 20261006 ZJH 停并拆掉全部引擎（这一次装配作废）
    m_port.close();  // 20261006 ZJH 关门：没有引擎了，端口也不该开着
}

bool AlignAssembler::isRunning() const {
    // 20261006 ZJH 任一引擎在跑即真
    for (const auto& pSlot : m_vecSlots) {
        if (pSlot->pEngine->isRunning()) {
            return true;
        }
    }
    return false;   // 20261006 ZJH 一个都没跑
}

QStringList AlignAssembler::workstationNames() const {
    QStringList lst;   // 20261006 ZJH 名字表
    for (const auto& pSlot : m_vecSlots) {
        lst << pSlot->strName;   // 20261006 ZJH 按装配顺序
    }
    return lst;   // 20261006 ZJH 返回
}

align::AlignEngine* AlignAssembler::engine(const QString& strWorkstation) {
    // 20261006 ZJH 按名找（工位名也是目录名，不分大小写，与 AlignConfig::workstation 同口径）
    for (const auto& pSlot : m_vecSlots) {
        if (pSlot->strName.compare(strWorkstation, Qt::CaseInsensitive) == 0) {
            return pSlot->pEngine.get();
        }
    }
    return nullptr;   // 20261006 ZJH 没有
}

align::AlignDataStore* AlignAssembler::store(const QString& strWorkstation) {
    // 20261006 ZJH 同上
    for (const auto& pSlot : m_vecSlots) {
        if (pSlot->strName.compare(strWorkstation, Qt::CaseInsensitive) == 0) {
            return pSlot->pStore.get();
        }
    }
    return nullptr;   // 20261006 ZJH 没有
}

void AlignAssembler::noteCameraFeature(const QString& strCamera, const QString& strKey, const QString& strValue) {
    // 20261006 ZJH 只有曝光与增益是端口会临时切的两项
    if (strKey != QStringLiteral("ExposureTime") && strKey != QStringLiteral("Gain")) {
        return;
    }
    bool bNum = false;                          // 20261006 ZJH 能不能转成数
    const double d = strValue.toDouble(&bNum);  // 20261006 ZJH 转
    // 20261006 ZJH 是数才更新基准
    if (bNum) {
        m_port.noteBaselineFeature(strCamera, strKey, d);
    }
}

bool AlignAssembler::engineOptionsFor(const align::AlignWorkstationConfig& ws, align::AlignEngineOptions* pOut, QString* pErr) const {
    *pOut = m_engineOpts;   // 20261006 ZJH 从组合根的缺省起
    // 20261007 ZJH P2-5b D-149 修正开关：对位配置项（工位平台选项 applyVirtualParamsNow，缺省假 = 照 BV）→ 引擎选项。
    // 结构配置变了引擎就重建（复用判据含整份工位配置），开关改了下一次装配生效
    pOut->bApplyVirtualParamsNow = ws.options.bApplyVirtualParamsNow;
    // 20261006 ZJH 工位 extra 里的 engineOptions：结构配置还没有这几项的正式字段（P1-6 界面落地前的过渡），未知键原样往返，不影响老程序
    const QJsonValue v = ws.extra.value(QStringLiteral("engineOptions"));
    // 20261006 ZJH 没有：全用缺省（与 BV 一致）
    if (v.isUndefined() || v.isNull()) {
        return true;
    }
    // 20261006 ZJH 不是对象：配错了，点名
    if (!v.isObject()) {
        return fail(pErr, QCoreApplication::translate("quartz::app::AlignAssembler", "对位工位 %1 的 engineOptions 不是对象").arg(ws.strName));
    }
    const QJsonObject o = v.toObject();   // 20261006 ZJH 选项对象
    // 20261006 ZJH D-011：补偿号写 0 的规则
    if (o.contains(QStringLiteral("offsetIndexRule"))) {
        const QString strRule = o.value(QStringLiteral("offsetIndexRule")).toString();   // 20261006 ZJH 规则名
        if (strRule == QStringLiteral("bvSizeTCompare")) {
            pOut->eOffsetIndexRule = align::MinusOneOffsetIndexRule::BvSizeTCompare;      // 20261006 ZJH 照 BV（缺省）
        } else if (strRule == QStringLiteral("acceptAsZeroGroup")) {
            pOut->eOffsetIndexRule = align::MinusOneOffsetIndexRule::AcceptAsZeroGroup;   // 20261006 ZJH 规格文字口径
        } else {
            return fail(pErr, QCoreApplication::translate("quartz::app::AlignAssembler", "对位工位 %1 的 engineOptions.offsetIndexRule 只能是 bvSizeTCompare 或 acceptAsZeroGroup，现在是「%2」")
                                  .arg(ws.strName, strRule));
        }
    }
    // 20261006 ZJH 两个布尔开关：键在就必须是布尔
    const auto fnBool = [&](const char* szKey, bool* pTarget) {
        const QString strKey = QString::fromLatin1(szKey);   // 20261006 ZJH 键
        // 20261006 ZJH 没有这一项：不动
        if (!o.contains(strKey)) {
            return true;
        }
        // 20261006 ZJH 类型不对：点名
        if (!o.value(strKey).isBool()) {
            return fail(pErr, QCoreApplication::translate("quartz::app::AlignAssembler", "对位工位 %1 的 engineOptions.%2 必须是 true / false").arg(ws.strName, strKey));
        }
        *pTarget = o.value(strKey).toBool();   // 20261006 ZJH 取值
        return true;
    };
    // 20261006 ZJH X-23 / QU-05：拍完即对位的补偿号
    if (!fnBool("alignAfterSearchUseOffsetIndex", &pOut->bAlignAfterSearchUseOffsetIndex)) {
        return false;
    }
    // 20261006 ZJH QZ-23：切曝光后丢一帧
    if (!fnBool("dropFrameAfterExposureSwitch", &pOut->bDropFrameAfterExposureSwitch)) {
        return false;
    }
    return true;   // 20261006 ZJH 都对
}

QString AlignAssembler::slotKey(const align::AlignSystemConfig& sys, const align::AlignWorkstationConfig& ws, const align::AlignEngineOptions& opts) const {
    align::AlignConfig one;            // 20261006 ZJH 只装这一个工位的 align 段
    one.system = sys;                  // 20261006 ZJH 系统级（倍率、品种数都影响引擎）
    one.vecWorkstations = {ws};        // 20261006 ZJH 这个工位（已钳过单帧上限）
    QJsonObject o = one.toJson();      // 20261006 ZJH 规范化（键名固定、各层 extra 原样）
    QJsonObject oOpts;                 // 20261006 ZJH 引擎选项逐项
    oOpts.insert(QStringLiteral("startupDelayMs"), opts.nStartupDelayMs);
    oOpts.insert(QStringLiteral("pollIdleMs"), opts.nPollIdleMs);
    oOpts.insert(QStringLiteral("afterCommandMs"), opts.nAfterCommandMs);
    oOpts.insert(QStringLiteral("snapTimeoutMs"), opts.nSnapTimeoutMs);
    oOpts.insert(QStringLiteral("snapTimeoutGammaMs"), opts.nSnapTimeoutGammaMs);
    oOpts.insert(QStringLiteral("stopTimeoutMs"), opts.nStopTimeoutMs);
    oOpts.insert(QStringLiteral("watchdogPeriodMs"), opts.nWatchdogPeriodMs);
    oOpts.insert(QStringLiteral("recentLogLines"), opts.nRecentLogLines);
    oOpts.insert(QStringLiteral("dropFrame"), opts.bDropFrameAfterExposureSwitch);
    oOpts.insert(QStringLiteral("mmvaTimeoutMs"), opts.nMmvaTimeoutMs);
    oOpts.insert(QStringLiteral("calibMoveSettleMs"), opts.nCalibMoveSettleMs);
    oOpts.insert(QStringLiteral("calibRefineSettleMs"), opts.nCalibRefineSettleMs);
    oOpts.insert(QStringLiteral("offsetIndexRule"), static_cast<int>(opts.eOffsetIndexRule));
    oOpts.insert(QStringLiteral("aasOffsetIndex"), opts.bAlignAfterSearchUseOffsetIndex);
    oOpts.insert(QStringLiteral("fcpiSettleMs"), opts.nFcpiSettleMs);              // 20261006 ZJH P2-2b FCPI 等待
    oOpts.insert(QStringLiteral("systemPlatformNum"), opts.nSystemPlatformNum);    // 20261006 ZJH P2-2b 工位数变了不复用（FCPI 上限）
    o.insert(QStringLiteral("_engineOptions"), oOpts);   // 20261006 ZJH 并进判据
    o.insert(QStringLiteral("_dataRoot"), m_strDataRoot.isEmpty() ? foundation::Paths::recipes() : m_strDataRoot);   // 20261006 ZJH 数据根变了也不复用
    return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));   // 20261006 ZJH 规范化文本
}

bool AlignAssembler::build(const vision::Solution& solution, SolutionAssembler& assembler, QString* pErr) {
    // 20261006 ZJH ⓪ 钩子：第一次（或换了装配器）把拆工位钩子挂上
    if (m_pAssembler != &assembler) {
        detachHook();                                                        // 20261006 ZJH 旧装配器上的摘掉
        m_pAssembler = &assembler;                                           // 20261006 ZJH 记下
        assembler.setBeforeTeardownHook([this] { beforeTeardown(); });      // 20261006 ZJH 挂上（本对象先于装配器析构，析构时摘）
    }
    // 20261006 ZJH ① 兜底：组合根每条重装路径都先 stopAll（钩子已停过引擎、关过端口）；这里再做一次，build 被单独调时也安全
    stopEngines(false);         // 20261006 ZJH 没在跑是空操作
    m_port.close();             // 20261006 ZJH 关端口（之前开着的话：没有在途请求，立即返回）
    // 20261006 ZJH 评审 F1：端口作废过（上次关门时有读者卡死 / 被强杀）：引擎再也拿不到位置工位，装了也拍不了——当场说清楚
    if (m_port.isPoisoned()) {
        clearAll();
        return fail(pErr, QCoreApplication::translate("quartz::app::AlignAssembler", "对位位置端口已作废（上次停机时有对位线程卡死或被强制终止），需重启程序"));
    }
    m_lstWarnings.clear();      // 20261006 ZJH 本次装配的告警重新收
    m_mapRejected.clear();      // 20261007 ZJH P2 收口 M3：被拒的 BV 工位重新判
    m_mapWsWarnings.clear();    // 20261007 ZJH 逐工位告警重新收
    // 20261006 ZJH ② 解析 align 段：空段 = 没有对位（合法）
    align::AlignConfig cfg;     // 20261006 ZJH 结构配置
    QString strErr;             // 20261006 ZJH 原因
    if (!align::AlignConfig::fromJson(solution.align, &cfg, &strErr)) {
        clearAll();   // 20261006 ZJH 配置读不进来：不留旧引擎（它们配的是上一份方案）
        return fail(pErr, QCoreApplication::translate("quartz::app::AlignAssembler", "方案 align 段：%1").arg(strErr));
    }
    // 20261006 ZJH 没有对位工位：拆掉旧的，成功
    if (cfg.vecWorkstations.isEmpty()) {
        clearAll();
        m_nBuiltGeneration = assembler.buildGeneration();   // 20261006 ZJH 按这一代装配过（没有引擎，start 本来就什么都不做）
        return true;
    }
    // 20261006 ZJH ③ 引用检查：位置引用的工位 / 节点在方案里、通道在通道池里（S-CFG：装配期点名）
    QHash<QString, QSet<QString>> mapStationNodes;   // 20261006 ZJH 工位名 → 节点名集合
    for (const vision::StationDef& st : solution.stations) {
        QSet<QString>& setNodes = mapStationNodes[st.strName];   // 20261006 ZJH 这个工位的节点
        for (const vision::FlowNode& node : st.flow.nodes) {
            setNodes.insert(node.strName);
        }
    }
    const QStringList lstChannels = assembler.commPool().channelNames();   // 20261006 ZJH 通道池里的通道
    const QSet<QString> setChannels(lstChannels.cbegin(), lstChannels.cend());
    if (!cfg.checkReferences(mapStationNodes, setChannels, &strErr)) {
        clearAll();
        return fail(pErr, strErr);   // 20261006 ZJH 原因已翻译、已点名
    }
    // 20261006 ZJH 位置工位必须是本机装出来的、等外部触发的单帧工位（按请求运行的闸门；装配期就说清楚，不留到第一条指令）
    QSet<QString> setStations;   // 20261006 ZJH 被用作位置的工位
    for (const align::AlignWorkstationConfig& ws : cfg.vecWorkstations) {
        for (const align::AlignPositionConfig& pos : ws.vecPositions) {
            // 20261006 ZJH 没映射工位的位置：引擎拍它时自己报（位置可以少于 N）
            if (pos.strStation.isEmpty()) {
                continue;
            }
            vision::StationRunner* pRunner = assembler.runner(pos.strStation);   // 20261006 ZJH 本机运行实例（控制线程，装配器刚 build 完）
            // 20261006 ZJH 不是本机工位（executor 派给了从机，或工位装配失败）
            if (pRunner == nullptr) {
                clearAll();
                return fail(pErr, QCoreApplication::translate("quartz::app::AlignAssembler", "对位工位 %1 位置 %2 的工位「%3」不是本机工位，对位只能用本机工位拍照")
                                      .arg(ws.strName).arg(pos.nIndex).arg(pos.strStation));
            }
            const vision::StationDef& def = pRunner->def();   // 20261006 ZJH 工位定义
            // 20261006 ZJH 只收软触发：连续 / 硬触发拿不到「请求之后的第一帧」（QZ-24）；IO 触发的工位会被 IO 沿另外触发，
            // 与引擎的请求抢同一帧（引擎上膛之后到的第一帧不论谁触发都归它）——P1 计划「对位工位一律 Software 触发」
            if (def.trigger != vision::TriggerMode::Software) {
                clearAll();
                return fail(pErr, QCoreApplication::translate("quartz::app::AlignAssembler", "对位工位 %1 位置 %2 的工位「%3」是 %4 触发，对位位置工位必须是 Software 触发（由对位引擎独占触发）")
                                      .arg(ws.strName).arg(pos.nIndex).arg(pos.strStation, QLatin1String(vision::triggerModeName(def.trigger))));
            }
            // 20261006 ZJH 多帧采集：一次触发拍一组，按请求运行不支持
            if (!def.vecCaptureSteps.isEmpty()) {
                clearAll();
                return fail(pErr, QCoreApplication::translate("quartz::app::AlignAssembler", "对位工位 %1 位置 %2 的工位「%3」配了多帧采集，不能用作对位位置").arg(ws.strName).arg(pos.nIndex).arg(pos.strStation));
            }
            setStations.insert(pos.strStation);   // 20261006 ZJH 记下
        }
    }
    // 20261006 ZJH 评审 F5（R-019 补）：位置工位的相机只许喂给位置工位
    if (!checkSharedCameras(setStations, assembler, &strErr)) {
        clearAll();
        return fail(pErr, strErr);   // 20261006 ZJH 原因已翻译、已点名
    }
    // 20261006 ZJH 寄存器区重叠只告警（QZ-14）
    for (const QString& strWarn : cfg.overlapWarnings()) {
        m_lstWarnings << strWarn;
        QZ_LOGW(kLogTag, strWarn);
    }
    // 20261006 ZJH ④ 上次 BV 导入中途中断：整批回滚到导入前（AlignDataStore::load 看到对换日志会拒绝加载）
    const QString strRoot = m_strDataRoot.isEmpty() ? foundation::Paths::recipes() : m_strDataRoot;   // 20261006 ZJH 运行数据根
    QStringList lstRecover;   // 20261006 ZJH 回滚了什么
    if (!align::BvConfigImporter::recoverInterruptedCommit(strRoot, &lstRecover, &strErr)) {
        clearAll();
        return fail(pErr, QCoreApplication::translate("quartz::app::AlignAssembler", "上次 BV 导入中断后的恢复失败：%1").arg(strErr));
    }
    for (const QString& strLine : lstRecover) {
        m_lstWarnings << strLine;          // 20261006 ZJH 进告警
        QZ_LOGW(kLogTag, strLine);         // 20261006 ZJH 进日志
    }
    // 20261006 ZJH ⑤ 逐工位：算出这一次的形态与复用判据
    struct Plan {
        align::AlignWorkstationConfig ws;      // 20261006 ZJH 生效配置（单帧上限已钳）
        align::AlignEngineOptions opts;        // 20261006 ZJH 引擎选项
        comm::ICommChannel* pChannel = nullptr;   // 20261006 ZJH 这一次装配的通道
        QString strKey;                        // 20261006 ZJH 复用判据
    };
    std::vector<Plan> vecPlan;   // 20261006 ZJH 每个工位一份
    for (const align::AlignWorkstationConfig& ws : cfg.vecWorkstations) {
        Plan plan;                                                           // 20261006 ZJH 这一份
        plan.ws = ws;                                                        // 20261006 ZJH 拷
        plan.pChannel = assembler.commPool().channel(ws.comm.strChannel);    // 20261006 ZJH 通道（引用检查已保证在）
        // 20261006 ZJH 防御：通道池里查不到（不该发生）
        if (plan.pChannel == nullptr) {
            clearAll();
            return fail(pErr, QCoreApplication::translate("quartz::app::AlignAssembler", "对位工位 %1 的 PLC 通道「%2」没有装配出来").arg(ws.strName, ws.comm.strChannel));
        }
        const int nMax = plan.pChannel->maxWordsPerRequest();   // 20261006 ZJH 通道单帧上限
        const int nNeedRead = align::bvReadBlockWords(ws.comm.eRegMode, ws.comm.bCombined);   // 20261006 ZJH 轮询 / MMVA 等到位一次要读的字数
        // 20261006 ZJH 通道一帧读不下整个指令块：BvLink 读不分包（BV 也是整块一笔读），装上去每一拍都是编码失败——装配期就拒
        if (nMax > 0 && nMax < nNeedRead) {
            clearAll();
            return fail(pErr, QCoreApplication::translate("quartz::app::AlignAssembler", "对位工位 %1 的 PLC 通道「%2」一次最多 %3 个字，读一次 BV 指令块要 %4 个字")
                                  .arg(ws.strName, ws.comm.strChannel).arg(nMax).arg(nNeedRead));
        }
        // 20261006 ZJH 单包写上限钳到通道上限以内：通道不自动拆包，超了每个长块都会编码失败（BV MaxWriteRegAddrNum 缺省 200）
        if (nMax > 0 && plan.ws.comm.nMaxWriteRegs > nMax) {
            QZ_LOGI(kLogTag, QStringLiteral("对位工位 %1：单包写上限 %2 超过通道「%3」的 %4，按 %4 分包")
                                 .arg(ws.strName).arg(plan.ws.comm.nMaxWriteRegs).arg(ws.comm.strChannel).arg(nMax));
            plan.ws.comm.nMaxWriteRegs = nMax;
        }
        // 20261006 ZJH 引擎选项（缺省 + 工位覆盖）
        if (!engineOptionsFor(ws, &plan.opts, &strErr)) {
            clearAll();
            return fail(pErr, strErr);
        }
        // 20261006 ZJH P2-2b FCPI 工位号上限 = 系统里的对位工位数（BV GetPlatformNum；QZ-20 向上扩展到实际工位数）
        plan.opts.nSystemPlatformNum = static_cast<int>(cfg.vecWorkstations.size());
        plan.strKey = slotKey(cfg.system, plan.ws, plan.opts);   // 20261006 ZJH 复用判据
        vecPlan.push_back(plan);                                  // 20261006 ZJH 收进
    }
    // 20261006 ZJH ⑥ 先拆掉不复用的旧工位（同一个数据目录只该有一个读写方：新实例加载之前旧的要先没）
    std::vector<std::unique_ptr<Slot>> vecOld = std::move(m_vecSlots);   // 20261006 ZJH 旧的一套
    m_vecSlots.clear();
    std::vector<std::unique_ptr<Slot>> vecKeep(vecPlan.size());         // 20261006 ZJH 与 vecPlan 同序：复用的旧槽
    for (std::size_t i = 0; i < vecPlan.size(); ++i) {
        // 20261006 ZJH 名字与判据都一样的旧槽：复用
        const auto it = std::find_if(vecOld.begin(), vecOld.end(), [&](const std::unique_ptr<Slot>& p) {
            return p && p->strName == vecPlan[i].ws.strName && p->strKey == vecPlan[i].strKey;
        });
        if (it != vecOld.end()) {
            vecKeep[i] = std::move(*it);   // 20261006 ZJH 拿走（原位置留空指针）
        }
    }
    vecOld.clear();   // 20261006 ZJH 没复用的全部析构（引擎已停）
    // 20261006 ZJH ⑦ 建 / 接
    std::vector<std::unique_ptr<Slot>> vecNew;   // 20261006 ZJH 这一次的一套
    for (std::size_t i = 0; i < vecPlan.size(); ++i) {
        const Plan& plan = vecPlan[i];   // 20261006 ZJH 这一份
        // 20261006 ZJH 复用：只把适配器绑到新通道上（引擎、协议层、运行数据原样留着）
        if (vecKeep[i]) {
            vecKeep[i]->pIo->bind(plan.pChannel);
            QZ_LOGI(kLogTag, QStringLiteral("对位工位 %1 结构配置没变，沿用原引擎").arg(plan.ws.strName));
            vecNew.push_back(std::move(vecKeep[i]));
            continue;
        }
        auto pSlot = std::make_unique<Slot>();   // 20261006 ZJH 新槽
        pSlot->strName = plan.ws.strName;        // 20261006 ZJH 名字
        pSlot->strKey = plan.strKey;             // 20261006 ZJH 判据
        pSlot->pIo = std::make_unique<BvChannelWordIo>(plan.ws.comm.strChannel);   // 20261006 ZJH 适配器
        pSlot->pIo->bind(plan.pChannel);                                            // 20261006 ZJH 绑通道
        // 20261006 ZJH 运行数据：<根>/align/<工位>/，读坏就失败（S-CFG-17：不静默重建）
        pSlot->pStore = std::make_unique<align::AlignDataStore>(align::AlignDataStore::dirFor(strRoot, plan.ws.strName), plan.ws.storeShape());
        QStringList lstLoadWarn;   // 20261006 ZJH SearchData 坏了之类的告警
        if (!pSlot->pStore->load(&strErr, &lstLoadWarn)) {
            vecNew.clear();   // 20261006 ZJH 回滚这一次已建的
            clearAll();
            return fail(pErr, QCoreApplication::translate("quartz::app::AlignAssembler", "对位工位 %1 的运行数据读不进来：%2").arg(plan.ws.strName, strErr));
        }
        for (const QString& strLine : lstLoadWarn) {
            m_lstWarnings << strLine;     // 20261006 ZJH 进告警
            QZ_LOGW(kLogTag, strLine);    // 20261006 ZJH 进日志
        }
        // 20261006 ZJH 引擎：借用适配器、端口、运行数据（三者都比它活得久：Slot 成员逆序析构、端口声明在槽表之前）
        pSlot->pEngine = std::make_unique<align::AlignEngine>(plan.ws, cfg.system, pSlot->pIo.get(), &m_port, pSlot->pStore.get(), plan.opts);
        // 20261006 ZJH 挂了监听就给新引擎也挂上（20261007 ZJH P2-5b：连同 FCPI / 品种动作监听与手动选点端口，见 wireEngine；复用的槽在生效时一并重挂）
        wireEngine(*pSlot);
        QZ_LOGI(kLogTag, QStringLiteral("对位工位 %1 装配：通道 %2，位置 %3，数据 %4").arg(plan.ws.strName, plan.ws.comm.strChannel)
                             .arg(plan.ws.nPositionNum).arg(pSlot->pStore->rootDir()));
        vecNew.push_back(std::move(pSlot));   // 20261006 ZJH 收进
    }
    // 20261006 ZJH ⑧ 按运行数据里的品种再核两件事（复用的槽也核：品种可能在两次装配之间被导入 / 改过）。
    // 20261007 ZJH P2 收口 M3（D-058 订正）：这一步的拒绝**只拒该 BV 工位**、不连坐别的工位——被拒的工位不建引擎、点名进告警（对位面板
    // 那一行「没有装配：原因」、导入报告），别的工位照常装配；BV 粗定位节点的辅助点不足只告警（运行期 auxMask / 3003 兜底，R-111）。
    // M4：同一位置工位里各定位节点的取图变换不一致同样按该工位的配置错误拒
    const std::size_t nPlanned = vecNew.size();   // 20261007 ZJH 计划装配的工位数
    for (std::size_t i = 0; i < nPlanned; ++i) {
        const Plan& plan = vecPlan[i];             // 20261006 ZJH 与 vecNew 同序
        const align::AlignDataStore& store = *vecNew[i]->pStore;   // 20261006 ZJH 这个工位的运行数据（已加载）
        QStringList lstWsWarn;                     // 20261007 ZJH 这个工位的告警（BV 粗定位节点辅助点不足）
        QString strWsErr;                          // 20261007 ZJH 这个工位被拒的原因
        // 20261006 ZJH 评审 F1：要辅助点的品种，定位节点必须出（BV 粗定位节点不足只告警）；20261007 ZJH M4 再核取图变换一致
        const bool bOk = checkAuxOutputs(plan.ws, store, assembler, &strWsErr, &lstWsWarn) && checkTransferConsistency(plan.ws, assembler, &strWsErr);
        // 20261007 ZJH 告警逐条进总表、日志与这个工位的名下
        for (const QString& strWarn : lstWsWarn) {
            m_lstWarnings << strWarn;                          // 20261007 ZJH 总表
            m_mapWsWarnings[plan.ws.strName] << strWarn;       // 20261007 ZJH 该工位
            QZ_LOGW(kLogTag, strWarn);                         // 20261007 ZJH 日志
        }
        // 20261007 ZJH 通过：保留
        if (bOk) {
            continue;
        }
        // 20261007 ZJH 不通过：只拒这个工位——停（复用来的槽此刻本就停着）并拆掉，原因点名进告警与日志
        const QString strReject = QCoreApplication::translate("quartz::app::AlignAssembler", "对位工位 %1 没有装配（配置错误，别的工位照常）：%2").arg(plan.ws.strName, strWsErr);
        m_mapRejected.insert(plan.ws.strName, strWsErr);       // 20261007 ZJH 记原因（对位面板那一行用）
        m_lstWarnings << strReject;                            // 20261007 ZJH 总表
        QZ_LOGE(kLogTag, strReject);                           // 20261007 ZJH ERROR：这个工位收不到指令
        vecNew[i]->pEngine->stop(false);                       // 20261007 ZJH 没在跑是空操作
        vecNew[i].reset();                                     // 20261007 ZJH 拆：引擎 → 运行数据 → 适配器
    }
    // 20261007 ZJH 收掉被拒工位留下的空位（按装配顺序）
    vecNew.erase(std::remove(vecNew.begin(), vecNew.end(), nullptr), vecNew.end());
    m_vecSlots = std::move(vecNew);   // 20261006 ZJH 生效
    // 20261007 ZJH P2-5b 沿用的引擎也按当前的监听与端口重挂一次（端口来源可能在两次装配之间换过；此刻引擎全停着）
    for (const auto& pSlot : m_vecSlots) wireEngine(*pSlot);
    m_setStations = setStations;      // 20261006 ZJH 位置工位
    // 20261006 ZJH P1-5b 位置工位 → 配置里登记的全部定位节点（目标 / 对象 / 标定）：端口据此给这一拍没请求的节点发待命。
    // 20261007 ZJH P2 收口 M1：虚拟对象 Mark 节点一并登记——它只在虚拟对象示教时被请求，产线每一拍不待命就整图搜一遍
    //（顶层模板、品种号 −1 → 产线线程懒训练，失败还让工位 NG 计数上涨）；示教拍它时照常请求（请求了就不待命）
    QHash<QString, QStringList> mapMarkNodes;   // 20261006 ZJH 工位名 → 节点名
    for (const align::AlignWorkstationConfig& ws : cfg.vecWorkstations) {
        for (const align::AlignPositionConfig& pos : ws.vecPositions) {
            // 20261006 ZJH 没映射工位的位置：没有可待命的节点
            if (pos.strStation.isEmpty()) {
                continue;
            }
            QStringList& lst = mapMarkNodes[pos.strStation];   // 20261006 ZJH 这个工位的登记（几个 BV 工位共用一个工位时合并）
            // 20261006 ZJH 四类 Mark 的节点逐个登记（空名 = 这个位置不做这一类定位；去重）。20261007 ZJH P2 收口 M1 加虚拟对象
            for (const QString& strNode : {pos.target.strNode, pos.object.strNode, pos.calib.strNode, pos.virtualObject.strNode}) {
                if (!strNode.isEmpty() && !lst.contains(strNode)) {
                    lst << strNode;
                }
            }
        }
    }
    m_port.setStationMarkNodes(mapMarkNodes);   // 20261006 ZJH 交给端口
    m_cfg = cfg;                      // 20261006 ZJH 配置
    m_nBuiltGeneration = assembler.buildGeneration();   // 20261006 ZJH 评审 F2：按这一代装配器装好了（start 前核对）
    m_port.resetBaselines();          // 20261006 ZJH 相机整批重建过：记下的曝光 / 增益基准与图像尺寸缓存作废
    m_port.open(&assembler);          // 20261006 ZJH 开门（工位已装好；引擎还没起，起了才会来请求）
    return true;                      // 20261006 ZJH 装好了
}

bool AlignAssembler::checkSharedCameras(const QSet<QString>& setStations, SolutionAssembler& assembler, QString* pErr) const {
    const QStringList lstAll = assembler.stationNames();   // 20261006 ZJH 本机装出来的全部工位
    // 20261006 ZJH 逐个位置工位、逐台相机：消费这台相机的其它工位必须也是位置工位
    for (const QString& strPos : setStations) {
        const vision::StationRunner* pPos = assembler.runner(strPos);   // 20261006 ZJH 位置工位（上面已核过在本机）
        // 20261006 ZJH 防御：不在 / 不是相机来源（文件回放没有共用相机这回事）
        if (pPos == nullptr || vision::frameSourceOf(pPos->def()).kind != vision::FrameSourceKind::Camera) {
            continue;
        }
        for (const QString& strCam : pPos->def().lstCameras) {
            // 20261006 ZJH 本机每个别的工位：吃这台相机的帧（扇出按工位的相机表建）就必须也是位置工位
            for (const QString& strOther : lstAll) {
                // 20261006 ZJH 自己、或另一个位置工位（共用相机一帧多站，S-RT-09）：允许
                if (strOther == strPos || setStations.contains(strOther)) {
                    continue;
                }
                const vision::StationRunner* pOther = assembler.runner(strOther);   // 20261006 ZJH 别的工位
                // 20261006 ZJH 不是相机来源或不吃这台相机：没关系
                if (pOther == nullptr || vision::frameSourceOf(pOther->def()).kind != vision::FrameSourceKind::Camera
                    || !pOther->def().lstCameras.contains(strCam)) {
                    continue;
                }
                // 20261006 ZJH 共用：它会被无头循环 / 件号源另外软触发（不经控制锁），帧还会被引擎的请求当成定位图收下
                return fail(pErr, QCoreApplication::translate("quartz::app::AlignAssembler",
                                                              "对位位置工位「%1」的相机 %2 同时喂给非位置工位「%3」：它的触发会与对位引擎抢同一台相机、"
                                                              "触发出的帧会被当成定位图——对位位置工位的相机只能给对位位置工位用")
                                      .arg(strPos, strCam, strOther));
            }
        }
    }
    return true;   // 20261006 ZJH 没有共用给别人的
}

bool AlignAssembler::checkAuxOutputs(const align::AlignWorkstationConfig& ws, const align::AlignDataStore& store, SolutionAssembler& assembler,
                                     QString* pErr, QStringList* pWarnings) const {
    const std::shared_ptr<const align::AlignProductTable> pTable = store.products();   // 20261006 ZJH 品种表快照
    // 20261006 ZJH 没有品种表：没东西可核
    if (!pTable) {
        return true;
    }
    const align::AlignLayout layout = ws.layout();   // 20261006 ZJH 对位形态（几 v 几）
    const AlignPortKeys keys = m_port.options().keys;   // 20261006 ZJH 端口的输出键名
    const int nN = ws.nPositionNum;                     // 20261006 ZJH 位置数
    // 20261006 ZJH 逐位置核该侧的定位节点：分离时对象在前半、目标在后半；不分离两侧都在每个位置。
    // 20261006 ZJH P2-2a 评审 m3：要哪些辅助点按**位置**算（alignAuxMaskAt，与引擎拍照请求的 nAuxMask 同一函数）——各品种在这个位置的掩码按位或
    //（定位节点按位置共用）；2v2 方式 3–6 的辅助边也在口径里（主会话裁定：节点不出 aux1 时同 D-058 点名拒绝）
    for (const align::AlignPositionConfig& pos : ws.vecPositions) {
        // 20261006 ZJH 没映射工位：拍它时引擎自己报
        if (pos.strStation.isEmpty()) {
            continue;
        }
        QStringList lstNeedy;   // 20261006 ZJH 在这个位置要辅助点的品种（1 起，点名用）
        int nMask = 0;          // 20261006 ZJH 这个位置要的辅助点（各品种按位或）
        QVector<int> vecProductMask(pTable->vecProducts.size(), 0);   // 20261007 ZJH P2-4a 各品种在这个位置要的（BV 粗定位节点按品种核）
        for (int p = 0; p < pTable->vecProducts.size(); ++p) {
            const int nProductMask = align::alignAuxMaskAt(layout, pTable->vecProducts[p].solve, pos.nIndex);   // 20261006 ZJH 该品种在这个位置要的
            vecProductMask[p] = nProductMask;   // 20261007 ZJH 记下
            // 20261006 ZJH 要：记品种、并进掩码
            if (nProductMask != 0) {
                lstNeedy << QString::number(p + 1);
                nMask |= nProductMask;
            }
        }
        // 20261006 ZJH 没有品种在这个位置要辅助点：不核
        if (nMask == 0) {
            continue;
        }
        const vision::StationRunner* pRunner = assembler.runner(pos.strStation);   // 20261006 ZJH 位置工位（上面已核过在本机）
        if (pRunner == nullptr) {
            continue;   // 20261006 ZJH 防御
        }
        const bool bObjectSide = !ws.bTargetObjectSeparate || pos.nIndex < nN / 2;    // 20261006 ZJH 这个位置拍对象
        const bool bTargetSide = !ws.bTargetObjectSeparate || pos.nIndex >= nN / 2;   // 20261006 ZJH 这个位置拍目标
        // 20261007 ZJH P2-4a 评审 M1：要核的定位节点带上它是哪一侧（候补开关与有效位按侧取）
        QVector<std::pair<QString, bool>> vecNodes;   // 20261007 ZJH （节点名, 是对象侧）
        if (bObjectSide && !pos.object.strNode.isEmpty()) vecNodes.push_back({pos.object.strNode, true});    // 20261006 ZJH 对象节点
        if (bTargetSide && !pos.target.strNode.isEmpty()) vecNodes.push_back({pos.target.strNode, false});   // 20261006 ZJH 目标节点
        for (const auto& [strNode, bObjectNode] : vecNodes) {
            const vision::FlowNode* pNode = pRunner->def().flow.node(strNode);   // 20261006 ZJH 节点（引用检查已保证在）
            if (pNode == nullptr) {
                continue;   // 20261006 ZJH 防御
            }
            const bool bBvRough = pNode->strType == QLatin1String(kBvRoughType);   // 20261007 ZJH P2-4a BV 粗定位节点
            QSet<QString> setFields;   // 20261006 ZJH 节点类型声明的输出字段
            for (const abi::FieldDesc& fd : assembler.registry().outputFields(pNode->strType)) {
                setFields.insert(fd.strName);
            }
            // 20261006 ZJH 要的每个 aux k 的 x / y 键都要声明（20261006 ZJH P2-2a 评审 m3：按这个位置的掩码）。
            // 20261007 ZJH P2-4a 评审 m4：BV 粗定位节点同样先核键名——端口键名配错（不对上节点的输出名）装配期点名，不拖到运行期
            for (int k = 0; k < align::kAuxPointCount; ++k) {
                // 20261006 ZJH 这个辅助点在这个位置用不到：不要求
                if ((nMask & (1 << k)) == 0) {
                    continue;
                }
                for (const QString& strKey : {keys.auxX(k), keys.auxY(k)}) {
                    // 20261006 ZJH 缺这个键：点名失败
                    if (strKey.isEmpty() || !setFields.contains(strKey)) {
                        return fail(pErr, QCoreApplication::translate("quartz::app::AlignAssembler",
                                                                      "对位工位 %1 的品种 %2 的对位方式在位置 %3 要辅助点 %4（辅助点重构 / 辅助边 / 权重圆心），"
                                                                      "但位置 %3 的定位节点「%5」（%6）不输出「%7」")
                                              .arg(ws.strName, lstNeedy.join(QStringLiteral(", ")))
                                              .arg(pos.nIndex + 1)
                                              .arg(align::alignAuxMaskText(nMask))
                                              .arg(strNode, pNode->strType, strKey.isEmpty() ? QStringLiteral("-") : strKey));
                    }
                }
            }
            // 20261007 ZJH 不是 BV 粗定位节点：声明了就算出得了（D-058 口径），核完
            if (!bBvRough) {
                continue;
            }
            // 20261007 ZJH P2-4a 评审 m4：BV 粗定位节点的运行期兜底靠 auxMask 键（R-111）——键名留空 = 不用这一项；不空却对不上节点输出名，
            // 兜底会静默失效，同样装配期点名
            if (!keys.strAuxMask.isEmpty() && !setFields.contains(keys.strAuxMask)) {
                return fail(pErr, QCoreApplication::translate("quartz::app::AlignAssembler",
                                                              "对位工位 %1 的品种 %2 的对位方式在位置 %3 要辅助点 %4，位置端口的辅助点掩码键「%5」"
                                                              "不是定位节点「%6」（%7）的输出（运行期按掩码拦截会失效；不用就把键留空）")
                                      .arg(ws.strName, lstNeedy.join(QStringLiteral(", ")))
                                      .arg(pos.nIndex + 1)
                                      .arg(align::alignAuxMaskText(nMask), keys.strAuxMask, strNode, pNode->strType));
            }
            // 20261007 ZJH P2-4a BV 粗定位节点：输出声明是静态的（aux0..aux3 恒声明），能不能真给出由每个品种的模板定——
            // 101 只有 aux0（D-058 保留）、102 / 103 aux0..aux1、104 / 105 按输出模式、302 几何版另有 aux2。按品种逐个核，
            // 品种模板里没有这个品种 = 不知道（拍照时节点报未训练，BV 同样无效），不拦。
            // 20261007 ZJH 评审 M1（R-110 订正）：只算引擎可能试到的模板——模板 0（导入补的占位除外）+ 该侧品种开了候补且有效的候补
            const QVariantMap mParams = pNode->params.toMap();   // 20261007 ZJH 节点参数（顶层 / 候补 / 品种模板）
            for (int p = 0; p < vecProductMask.size(); ++p) {   // 20261007 ZJH 逐个品种
                // 20261007 ZJH 这个品种在这个位置不要辅助点：不核
                if (vecProductMask[p] == 0) {
                    continue;   // 20261007 ZJH 不核
                }
                const align::AlignProduct& prod = pTable->vecProducts[p];                                       // 20261007 ZJH 这个品种
                const int nCandMask = align::alignCandidateTryMask(bObjectNode ? prod.object : prod.target);   // 20261007 ZJH 评审 M1：该侧引擎可能试到的候补
                int nCap = 0;        // 20261007 ZJH 这个品种的模板能出的辅助点
                QString strDesc;     // 20261007 ZJH 各模板的工具类型（点名用）
                // 20261007 ZJH 品种模板里没有这个品种 / 一个能成功的模板都没有：不知道，不拦（运行期 auxMask 兜底）
                if (!tools::bv::auxCapabilityOfNodeParams(mParams, p, nCandMask, &nCap, &strDesc)) {
                    continue;   // 20261007 ZJH 不拦
                }
                const int nMiss = vecProductMask[p] & ~nCap;   // 20261007 ZJH 要而出不了的
                // 20261007 ZJH 有缺：P2 收口 M3（D-058 订正）——装配照常、告警点名如实后果（运行期端口按 auxMask 拒、该位置拍照回失败 3003，R-111）。
                // 修前点名拒装且清掉全部工位：改一个品种模板的工具类型（品种页 / 「BV 模板」条）下一次装配就整条对位起不来
                if (nMiss != 0 && pWarnings != nullptr) {
                    QStringList lstKeys;   // 20261007 ZJH 缺的键（端口键名）
                    // 20261007 ZJH 逐个辅助点：缺的那几个点名端口键
                    for (int k = 0; k < align::kAuxPointCount; ++k) {
                        if ((nMiss & (1 << k)) != 0) lstKeys << keys.auxX(k) << keys.auxY(k);   // 20261007 ZJH 这个辅助点的 x / y 键
                    }
                    *pWarnings << QCoreApplication::translate("quartz::app::AlignAssembler",   // 20261007 ZJH 品种从 1 起点名
                                                              "对位工位 %1 的品种 %2 的对位方式在位置 %3 要辅助点 %4（辅助点重构 / 辅助边 / 权重圆心），"
                                                              "但位置 %3 的定位节点「%5」（BV 粗定位：%6）只出 %7，缺 %8——该位置拍照会回失败 3003（采集失败，端口按辅助点掩码拦下）")
                                      .arg(ws.strName).arg(p + 1).arg(pos.nIndex + 1)
                                      .arg(align::alignAuxMaskText(vecProductMask[p]), strNode, strDesc,
                                           nCap == 0 ? QCoreApplication::translate("quartz::app::AlignAssembler", "无辅助点") : align::alignAuxMaskText(nCap),
                                           lstKeys.join(QStringLiteral(" / ")));
                }
            }
        }
    }
    return true;   // 20261006 ZJH 都输出
}

bool AlignAssembler::checkTransferConsistency(const align::AlignWorkstationConfig& ws, SolutionAssembler& assembler, QString* pErr) const {
    const QVariantMap mapKeys = tools::bv::transferToParams(tools::bv::BvImageTransfer());   // 20261007 ZJH 取图变换的八个键（值不用）
    // 20261007 ZJH 逐位置：这个位置映射的四类 Mark 节点里的 BV 粗定位节点，取图变换（规范化后）必须一样
    for (const align::AlignPositionConfig& pos : ws.vecPositions) {
        if (pos.strStation.isEmpty()) continue;                                    // 20261007 ZJH 没映射工位：拍它时引擎自己报
        const vision::StationRunner* pRunner = assembler.runner(pos.strStation);   // 20261007 ZJH 位置工位（上面已核过在本机）
        if (pRunner == nullptr) continue;                                          // 20261007 ZJH 防御
        QString strFirstNode;      // 20261007 ZJH 第一个参与比较的节点
        QVariantMap mapFirst;      // 20261007 ZJH 它的变换（规范化）
        QStringList lstSeen;       // 20261007 ZJH 比过的节点（去重）
        for (const QString& strNode : {pos.target.strNode, pos.object.strNode, pos.calib.strNode, pos.virtualObject.strNode}) {
            if (strNode.isEmpty() || lstSeen.contains(strNode)) continue;          // 20261007 ZJH 不做这一类 / 比过了
            lstSeen << strNode;                                                    // 20261007 ZJH 记下
            const vision::FlowNode* pNode = pRunner->def().flow.node(strNode);     // 20261007 ZJH 节点（引用检查已保证在）
            if (pNode == nullptr || pNode->strType != QLatin1String(kBvRoughType)) continue;   // 20261007 ZJH 别的节点类型没有位置级变换
            // 20261007 ZJH 规范化：缺键按缺省、认不出的取值按表首项（与插件同一个解析）
            const QVariantMap mapNow = tools::bv::transferToParams(tools::bv::transferFromParams(pNode->params.toMap()));
            if (strFirstNode.isEmpty()) {                                          // 20261007 ZJH 第一个：当基准
                strFirstNode = strNode;                                            // 20261007 ZJH 记名字
                mapFirst = mapNow;                                                 // 20261007 ZJH 记变换
                continue;                                                          // 20261007 ZJH 看下一个
            }
            QStringList lstDiff;   // 20261007 ZJH 不一样的键：「键：基准节点=值，本节点=值」
            for (auto it = mapKeys.cbegin(); it != mapKeys.cend(); ++it) {
                const QString strA = mapFirst.value(it.key()).toString();          // 20261007 ZJH 基准节点的值
                const QString strB = mapNow.value(it.key()).toString();            // 20261007 ZJH 本节点的值
                if (strA != strB) lstDiff << QStringLiteral("%1：%2=%3，%4=%5").arg(it.key(), strFirstNode, strA, strNode, strB);   // i18n: skip（键名 / 节点名 / 取值拼接）
            }
            // 20261007 ZJH 不一致：点名位置、工位、节点与键
            if (!lstDiff.isEmpty()) {
                return fail(pErr, QCoreApplication::translate("quartz::app::AlignAssembler",
                                                              "位置 %1 的工位「%2」里各定位节点的取图变换不一致（%3）——取图变换是位置级的，"
                                                              "同一位置的目标 / 对象 / 标定 / 虚拟对象节点要一样（编辑区改一个会同步其余）")
                                      .arg(pos.nIndex + 1).arg(pos.strStation, lstDiff.join(QStringLiteral("；"))));   // 20261007 ZJH 全角分号是分隔符（i18n: skip）
            }
        }
    }
    return true;   // 20261007 ZJH 都一致
}

bool AlignAssembler::start(QString* pErr) {
    // 20261006 ZJH 没有对位：成功（什么都不做）
    if (m_vecSlots.empty()) {
        return true;
    }
    // 20261006 ZJH 评审 F2：装配器换过一代、对位接线没跟着重建（重装时装配器 build 成功、后面的步骤失败）——手里的通道指针已随旧通道池析构，
    // 引擎一起来第一拍就会碰它。拒绝启动并说清楚（重新应用方案即可）
    if (m_pAssembler == nullptr || m_pAssembler->buildGeneration() != m_nBuiltGeneration) {
        return fail(pErr, QCoreApplication::translate("quartz::app::AlignAssembler", "对位没有按当前装配重建（上一次重装在对位接线之前失败），请修正方案后重新应用"));
    }
    // 20261006 ZJH 评审 F1：端口作废过（上次停机有读者卡死 / 被强杀）：起了也拍不了，需重启程序
    if (m_port.isPoisoned()) {
        return fail(pErr, QCoreApplication::translate("quartz::app::AlignAssembler", "对位位置端口已作废（上次停机时有对位线程卡死或被强制终止），需重启程序"));
    }
    // 20261006 ZJH 评审 F2：PLC 适配器重新绑到这一代通道池里的通道上（拆工位钩子解绑过；代次一致 = 这些通道对象活着）
    for (const auto& pSlot : m_vecSlots) {
        const align::AlignWorkstationConfig* pWs = m_cfg.workstation(pSlot->strName);   // 20261006 ZJH 这个工位的结构配置
        comm::ICommChannel* pChannel = pWs ? m_pAssembler->commPool().channel(pWs->comm.strChannel) : nullptr;   // 20261006 ZJH 这一代的通道
        // 20261006 ZJH 通道不在（不该发生：build 时核过）：不起
        if (pChannel == nullptr) {
            return fail(pErr, QCoreApplication::translate("quartz::app::AlignAssembler", "对位工位 %1 的 PLC 通道不在当前装配里").arg(pSlot->strName));
        }
        pSlot->pIo->bind(pChannel);   // 20261006 ZJH 绑上（引擎停着，只有控制线程碰它）
    }
    m_port.open(m_pAssembler);   // 20261006 ZJH 开门：产线停过（stopAll 的钩子关过门）再启动、不重装时靠这一句
    // 20261006 ZJH 逐个起
    for (std::size_t i = 0; i < m_vecSlots.size(); ++i) {
        align::AlignEngine* pEngine = m_vecSlots[i]->pEngine.get();   // 20261006 ZJH 这一个
        // 20261006 ZJH 已在跑（重复调 start）：跳过
        if (pEngine->isRunning()) {
            continue;
        }
        QString strErr;   // 20261006 ZJH 原因
        // 20261006 ZJH 起不来：已起的停掉，整体失败（BV 初始化失败 = 这个工位不能对位；产线不能带着「以为在对位」跑）
        if (!pEngine->start(&strErr)) {
            stopEngines(false);   // 20261006 ZJH 已起的一起停（没起的是空操作）
            return fail(pErr, QCoreApplication::translate("quartz::app::AlignAssembler", "对位工位 %1 启动失败：%2").arg(m_vecSlots[i]->strName, strErr));
        }
    }
    return true;   // 20261006 ZJH 全部起来了
}

void AlignAssembler::stop(bool bExit) {
    // 20261006 ZJH 评审 F1 / F7：① 全部引擎置停止标志（停机中不回复 PLC：BV 挂起先停接收，在途指令的回复本来就写不出去）
    for (const auto& pSlot : m_vecSlots) {
        pSlot->pEngine->requestStop(bExit);   // 20261006 ZJH 没在跑是空操作
    }
    // 20261006 ZJH ② 端口立「正在关」旗、中止在途请求：端口里的等锁 / 等门 / 等回复片间看到就收场，引擎线程很快退出
    m_port.beginClose();
    // 20261006 ZJH ③ 逐个收线程（都已在收尾，总耗时 ≈ 最慢的一个）
    stopEngines(bExit);
    // 20261006 ZJH ④ 收门：此时已没有读者，立即拿到写锁；start() 会重新开门
    m_port.close();
}

void AlignAssembler::beforeTeardown() {
    // 20261006 ZJH ① 评审 F7：先暂停全部引擎接收新指令——等其中一个回完的时候，别的不再接新活（FCLB 不经相机预检就先发 MMVA，端口关门拦不住）
    for (const auto& pSlot : m_vecSlots) {
        pSlot->pEngine->holdCommands(true);   // 20261006 ZJH 下一次 start() 自动放开
    }
    // 20261006 ZJH ② 关端口：在途的拍照立刻回失败（Aborted），等帧中的请求当场撤掉；之后谁也拿不到即将被拆的 StationRunner*
    m_port.close();
    // 20261006 ZJH ③ 在跑的引擎：在**一个共同截止**内等它们把手上这条指令的「失败」回给 PLC（PLC 不必干等自己的超时）。
    // 原来逐个 waitIdle(2 s)，K 个引擎都在闭环里时主线程要卡 K×2 s；共同截止让总阻塞上限是 nTeardownSettleMs，与引擎个数无关
    const qint64 nDeadlineUs = foundation::nowUs() + static_cast<qint64>(m_nTeardownSettleMs) * 1000;   // 20261006 ZJH 共同截止
    while (true) {
        QStringList lstBusy;   // 20261006 ZJH 还在执行指令的工位
        for (const auto& pSlot : m_vecSlots) {
            // 20261006 ZJH 在跑且手上有指令
            if (pSlot->pEngine->isRunning() && pSlot->pEngine->inCommand()) {
                lstBusy << pSlot->strName;
            }
        }
        // 20261006 ZJH 都闲了：不等
        if (lstBusy.isEmpty()) {
            break;
        }
        // 20261006 ZJH 到截止还有没做完的：记一笔（这些指令按「停机中不回复」收场）
        if (foundation::nowUs() >= nDeadlineUs) {
            QZ_LOGW(kLogTag, QStringLiteral("对位工位 %1 重装前 %2 ms 内没做完手上的指令，按停机处理（不回复）").arg(lstBusy.join(QStringLiteral(", "))).arg(m_nTeardownSettleMs));
            break;
        }
        QThread::msleep(5);   // 20261006 ZJH 睡一小片（只读原子量，不碰引擎运行状态）
    }
    // 20261006 ZJH ④ 停：全部同时收尾（写一次「挂起」：通道此刻还在跑，钩子在 stopAll 最前面）
    stopEngines(false);
    // 20261006 ZJH ⑤ 评审 F2：PLC 适配器从即将被析构的通道上解绑——build 路径接着就会清掉整个通道池，之后谁误用也只是「链路不通」而不是悬空指针；
    // start() 按当前一代的通道池重新绑
    for (const auto& pSlot : m_vecSlots) {
        pSlot->pIo->bind(nullptr);
    }
}

}  // namespace quartz::app
