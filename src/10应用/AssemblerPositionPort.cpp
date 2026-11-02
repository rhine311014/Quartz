// 20261006 ZJH BetterVision 对位复刻 P1-4（D 阶段）：位置端口的生产实现（接口说明见 AssemblerPositionPort.h 文件头）。
#include "AssemblerPositionPort.h"
#include "LegacyLocate.h"   // 20261102 ZJH 第 3 刀 P1 vision::kShapeMatchType：形状匹配 Mark 的读法
#include "BvImageTransferModel.h"   // 20261007 ZJH P2 收口 M4：bv::transferFromParams / transferredSize（与插件同一个图幅判定）
#include "AlignEngineTypes.h"      // 20261006 ZJH P2-2a 评审 m3 align::alignAuxMaskText：报错点名要哪些辅助点
#include "BvLink.h"                // align::kBvMaxWaitSliceMs：任何一次阻塞等待的分片上限
#include "AcqSequence.h"           // 20261014 ZJH Q10c-T3 序列的通道与动作
#include "CheckItem.h"             // 20261011 ZJH Q2a-T9 abi::kFieldOk：核卡槽的判定
#include "Clock.h"                 // foundation::nowUs：单调时钟
#include "LatencyProbe.h"          // 20261014 ZJH Q12a-T1：端口侧的三个打点（回复、凑齐、映射完）
#include "Logger.h"                // QZ_LOG*
#include "ResultTable.h"           // abi::ResultTable::keyOf：「节点.字段」键
#include "SolutionAssembler.h"     // 装配器：工位、相机触发、临时改参
#include "StationFrameSource.h"    // frameSourceOf：工位的图从哪来
#include "StationRunner.h"         // requestRun / fireTrigger / abortRequest
#include <QCoreApplication>        // QCoreApplication::translate：报错在产生处翻译
#include <QElapsedTimer>           // 控制锁分片重试的计时
#include <QJsonDocument>           // 20261006 ZJH P1-7 hasProductTemplate 读定位节点的品种模板
#include <QJsonObject>             // 20261006 ZJH 同上
#include <QSet>                    // 请求号集合
#include <QThread>                 // 20261014 ZJH Q10a 评审 A-I3 / A-S1：等同步线上的帧到齐、等线复位
#include <QWaitCondition>          // 等回复
#include <algorithm>               // std::max / std::min / std::clamp
#include <cmath>                   // std::isfinite / std::lround
#include <optional>                // 截断原因
#include <tuple>                   // 20261006 ZJH std::tuple_size_v：辅助点个数
#include <utility>                 // 20261007 ZJH P2-4b std::swap：没拍过时 90° / 270° 宽高互换

namespace quartz::app {

// 20261031 ZJH 这一拍取角度用的输出键：请求给了就用请求的，没给用端口缺省
QString alignAngleKeyFor(const align::PosRequest& rq, const AlignPortKeys& keys) {
    return rq.strAngleKey.isEmpty() ? keys.strAngle : rq.strAngleKey;   // 20261027 ZJH A2-a2b 请求给了用请求的（找顶点 = dir）
}

namespace {

constexpr int kSliceMs = align::kBvMaxWaitSliceMs;   // 20261006 ZJH 分片上限 50 ms（S-RT-02：每片之间看停止标志）
constexpr const char* kLogTag = "AlignPort";          // 20261006 ZJH 日志模块名
constexpr int kPortAuxCount = static_cast<int>(std::tuple_size_v<decltype(align::PosResult::arrAux)>);   // 20261006 ZJH 辅助点个数（BV 4 个）

// 20261006 ZJH 相机参数键与基准表键的拼法：「相机名/参数键」（两个名字里都不会有斜杠以外的歧义：相机名是方案里的键）
QString baselineKey(const QString& strCamera, const QString& strKey) {
    return strCamera + QLatin1Char('/') + strKey;   // 20261006 ZJH 返回组合键
}

// 20261006 ZJH 写错误（可空出参）
void setErr(QString* pErr, const QString& strMsg) {
    // 20261006 ZJH 调用方要原因才写
    if (pErr != nullptr) {
        *pErr = strMsg;  // 20261031 ZJH 交出原因
    }
}

// 20261006 ZJH P1-5b 节点类型声明了这个参数键没有（规格表从装配器的注册表取，注册表自带锁；读锁里调，装配器在）
bool nodeDeclaresParam(const SolutionAssembler* pAsm, const QString& strNodeType, const QString& strKey) {
    // 20261006 ZJH 没有装配器：当作不认（防御，门开着时不会出现）
    if (pAsm == nullptr) {
        return false;  // 20261031 ZJH 不认
    }
    // 20261006 ZJH 逐个规格找键
    for (const abi::ParamSpec& spec : pAsm->registry().paramSpecs(strNodeType)) {
        if (spec.strKey == strKey) {  // 20261031 ZJH 键名对上
            return true;   // 20261006 ZJH 声明了
        }
    }
    return false;   // 20261006 ZJH 没声明
}

}  // namespace

// ============================================================================
// 20261006 ZJH 输出键：辅助点 k 的键（评审 F1）
// ============================================================================

QString AlignPortKeys::auxX(int k) const {
    // 20261006 ZJH 按下标取（enum 没有，四个固定字段）；越界 = 不用
    switch (k) {
        case 0: return strAux0X;   // 20261006 ZJH 辅助点 0
        case 1: return strAux1X;   // 20261006 ZJH 辅助点 1
        case 2: return strAux2X;   // 20261006 ZJH 辅助点 2
        case 3: return strAux3X;   // 20261006 ZJH 辅助点 3
        default: return QString();  // 20261006 ZJH 越界（int 的 switch，不是 enum class）
    }
}

// 20261031 ZJH 辅助点 k 的 y 键，越界给空串
QString AlignPortKeys::auxY(int k) const {
    // 20261006 ZJH 同上
    switch (k) {
        case 0: return strAux0Y;   // 20261006 ZJH 辅助点 0
        case 1: return strAux1Y;   // 20261006 ZJH 辅助点 1
        case 2: return strAux2Y;   // 20261006 ZJH 辅助点 2
        case 3: return strAux3Y;   // 20261006 ZJH 辅助点 3
        default: return QString();  // 20261006 ZJH 越界
    }
}

// 20261031 ZJH 辅助点 k 的角度键，越界给空串
QString AlignPortKeys::auxAngle(int k) const {
    // 20261006 ZJH 同上
    switch (k) {
        case 0: return strAux0Angle;   // 20261006 ZJH 辅助点 0
        case 1: return strAux1Angle;   // 20261006 ZJH 辅助点 1
        case 2: return strAux2Angle;   // 20261006 ZJH 辅助点 2
        case 3: return strAux3Angle;   // 20261006 ZJH 辅助点 3
        default: return QString();     // 20261006 ZJH 越界
    }
}

// ============================================================================
// 20261006 ZJH 共享等待状态与工位组
// ============================================================================

// 20261006 ZJH 一次 snapAndSearch 的等待状态。回复回调捕获它的 shared_ptr：调用返回之后才到的回复（被中止的那一轮跑完）照样落进来，不会悬空
struct AssemblerPositionPort::Waiter {
    // 20261006 ZJH 一份回复里端口要的东西（在回调里拷出来，回调返回后 RunReply 就析构了）
    struct Reply {
        vision::RunOutcome outcome = vision::RunOutcome::Rejected;   // 20261006 ZJH 结局
        QString strErr;                                               // 20261006 ZJH 非 Done 时的原因
        QHash<QString, QVariantList> scalars;                         // 20261006 ZJH 回传节点的标量（「节点.字段」）
        QHash<QString, abi::ToolStatus> mapStatus;                    // 20261006 ZJH 回传节点这一轮的状态（报告里没有 = 没跑到）
        QHash<QString, QString> mapNodeErr;                           // 20261006 ZJH 回传节点的错误原文
        qint64 nFrameTsUs = 0;                                        // 20261006 ZJH 帧采集时刻
        int nWidth = 0;                                               // 20261006 ZJH 帧宽（读不到为 0）
        int nHeight = 0;                                              // 20261006 ZJH 帧高
    };
    QMutex mutex;                    // 20261006 ZJH 护 replies
    QWaitCondition cond;             // 20261006 ZJH 回复到了就唤醒
    QHash<quint64, Reply> replies;   // 20261006 ZJH 请求号 → 回复
};

// 20261006 ZJH 一个工位这一次的请求
struct AssemblerPositionPort::Group {
    QString strStation;                                      // 20261006 ZJH 工位名
    vision::StationRunner* pRunner = nullptr;                // 20261006 ZJH 工位（只在读锁里用）
    QVector<int> vecIdx;                                     // 20261006 ZJH 属于这一组的请求下标
    vision::RunRequest req;                                  // 20261006 ZJH 发给工位的请求
    QString strCamera;                                       // 20261006 ZJH 触发相机（空 = 文件来源，用 fireTrigger）
    bool bArmed = false;                                     // 20261006 ZJH 已上膛（之后恰好有一次回复）
    bool bFailed = false;                                    // 20261006 ZJH 预检 / 上膛 / 触发失败
    align::PosSnapStatus eFail = align::PosSnapStatus::Rejected;   // 20261006 ZJH 失败结局
    QString strFailErr;                                      // 20261006 ZJH 失败原因
    QVector<QPair<vision::StationRunner*, quint64>> vecSide;  // 20261011 ZJH Q2a-T10 顺带上膛了的工位与请求号（相机没戳出去 / 被截断时撤膛）
    qint64 nTrigUs = 0;                                      // 20261013 ZJH Q10a-T3 这一组的相机被戳的时刻（0 = 没戳）
};

// ============================================================================
// 20261006 ZJH 构造 / 选项 / 门
// ============================================================================

AssemblerPositionPort::AssemblerPositionPort(const AlignPortOptions& opts) : m_opts(opts) {}

// 20261031 ZJH 析构：关门，中止还在途的请求
AssemblerPositionPort::~AssemblerPositionPort() {
    close();   // 20261006 ZJH 析构前关门：还有在途请求就中止（正常情况下拥有者已先停了引擎，这里什么都不剩）
}

// 20261014 ZJH Q10c-T3 装配好的采集序列（控制线程）
void AssemblerPositionPort::setAcqSequences(const QMap<QString, AcqRunInput>& mapSeq) {
    QMutexLocker lock(&m_mutexAcq);   // 20261014 ZJH 与引擎线程取模板互斥
    m_mapAcq = mapSeq;                // 20261031 ZJH 换上新的序列表
}

// 20261014 ZJH Q10c-T3 已装配的序列名
QStringList AssemblerPositionPort::acqSequenceNames() const {
    QMutexLocker lock(&m_mutexAcq);  // 20261031 ZJH 与 setAcqSequences 互斥
    return m_mapAcq.keys();          // 20261031 ZJH 交回序列名
}

// 20261031 ZJH 换端口选项
void AssemblerPositionPort::setOptions(const AlignPortOptions& opts) {
    QMutexLocker lock(&m_mutexOpts);   // 20261006 ZJH 与引擎线程读选项互斥
    m_opts = opts;                     // 20261006 ZJH 换上
}

// 20261031 ZJH 取一份当前选项
AlignPortOptions AssemblerPositionPort::options() const {
    QMutexLocker lock(&m_mutexOpts);   // 20261006 ZJH 拷一份出去（键是 QString，拷贝便宜）
    return m_opts;                     // 20261006 ZJH 返回副本
}

// 20261031 ZJH 换位置工位到定位节点的登记表
void AssemblerPositionPort::setStationMarkNodes(const QHash<QString, QStringList>& mapMarkNodes) {
    QMutexLocker lock(&m_mutexOpts);   // 20261006 ZJH 与引擎线程读登记表互斥
    m_mapMarkNodes = mapMarkNodes;     // 20261006 ZJH 换上
}

// 20261031 ZJH 取一份当前登记表
QHash<QString, QStringList> AssemblerPositionPort::stationMarkNodes() const {
    QMutexLocker lock(&m_mutexOpts);   // 20261006 ZJH 拷一份出去
    return m_mapMarkNodes;             // 20261006 ZJH 返回副本
}

// 20261031 ZJH 分片限时拿门的写锁，拿不到返回假
bool AssemblerPositionPort::lockWriteBounded(int nMaxMs) {
    QElapsedTimer t;   // 20261006 ZJH 总等待计时
    t.start();         // 20261031 ZJH 开始计时
    // 20261006 ZJH ≤50 ms 一片地试写锁（读者看到「正在关」旗 ≤ 一片就走；一直拿不到 = 读者卡死或被强杀）
    while (!m_gate.tryLockForWrite(kSliceMs)) {
        // 20261006 ZJH 等满了：如实返回假，由调用方作废端口
        if (t.elapsed() >= std::max(kSliceMs, nMaxMs)) {
            return false;  // 20261031 ZJH 拿不到写锁
        }
    }
    return true;   // 20261006 ZJH 拿到写锁（调用方负责 unlock）
}

// 20261031 ZJH 开门：记下装配器，之后引擎的请求才会真的发到工位上
void AssemblerPositionPort::open(SolutionAssembler* pAssembler) {
    // 20261006 ZJH 评审 F1：端口作废过（上次关门有读者没退出，读锁可能永远不放）：不再开门，之后的请求一律失败（需重启程序）
    if (m_bPoisoned.load()) {
        // 20261031 ZJH 留痕：作废的端口不开门
        QZ_LOGE(kLogTag, QStringLiteral("位置端口已作废（上次关门时有读者没退出），不再开门，需重启程序"));
        return;  // 20261031 ZJH 不开门
    }
    // 20261006 ZJH 写锁：正常此刻没有读者（门关着、引擎没起）；分片有上限，拿不到就作废端口，不把主线程拖死
    if (!lockWriteBounded(options().nCloseWaitMs)) {
        m_bPoisoned.store(true);   // 20261006 ZJH 作废
        // 20261031 ZJH 留痕：拿不到写锁，端口作废
        QZ_LOGF(kLogTag, QStringLiteral("位置端口开门时 %1 ms 内拿不到写锁（有读者卡死或被强制终止），端口作废，需重启程序").arg(options().nCloseWaitMs));
        return;                     // 20261031 ZJH 不开门
    }
    m_pAssembler = pAssembler;      // 20261006 ZJH 记下装配器
    m_bOpen = (pAssembler != nullptr);   // 20261006 ZJH 有装配器才算开门
    m_gate.unlock();                // 20261006 ZJH 放锁
    m_bClosing.store(false);        // 20261006 ZJH 不在关门
}

// 20261031 ZJH 只立正在关旗并中止在途请求，不等读者
void AssemblerPositionPort::beginClose() {
    m_bClosing.store(true);   // 20261006 ZJH ① 先立旗：在途的读者 ≤50 ms 内看到就把自己的请求中止、收场退出；新来的读者进门后看到也立刻收场
    QHash<quint64, vision::StationRunner*> mapInflight;   // 20261006 ZJH 此刻登记在案的在途请求
    {
        QMutexLocker lock(&m_mutexInflight);   // 20261006 ZJH 拷一份，锁外 abort（abortRequest 可能同步调回复回调）
        mapInflight = m_mapInflight;           // 20261006 ZJH 拷
    }
    // 20261006 ZJH ② 逐个中止：此刻门还开着、装配器还没开始拆（钩子在拆工位之前调），这些 StationRunner* 都还活着。
    // 等帧中的当场回 Aborted；正在跑流程的置本轮中止标志，算子协作退出后由工位线程回
    for (auto it = mapInflight.cbegin(); it != mapInflight.cend(); ++it) {
        it.value()->abortRequest(it.key());   // 20261006 ZJH 中止这一个
        m_nAborted.fetch_add(1);              // 20261006 ZJH 诊断计数
    }
    // 20261006 ZJH 确实中止了请求：记一笔（现场查「对位指令为什么回了失败」时能对上重装 / 停止的时刻）
    if (!mapInflight.isEmpty()) {
        // 20261031 ZJH 留痕：中止了几个在途请求
        QZ_LOGI(kLogTag, QStringLiteral("关门前中止了 %1 个在途的位置请求").arg(mapInflight.size()));
    }
}

// 20261031 ZJH 关门：立旗、中止在途请求、限时等读者退出，超限作废端口
void AssemblerPositionPort::close() {
    // 20261006 ZJH 评审 F1：作废过的端口不再碰锁（被强杀的读者可能永远持着读锁）——门早已按关处理
    if (m_bPoisoned.load()) {
        return;     // 20261031 ZJH 门早已按关处理
    }
    beginClose();   // 20261006 ZJH ①② 立旗、中止在途请求
    // 20261006 ZJH ③ 等读者都退出（它们看到旗之后 ≤一片就走）。分片、有总上限：超限 = 读者卡在相机 SDK 调用里或已被强杀，
    // 死等就是主线程永久挂死（评审 F1）——记 Fatal、端口永久作废、照样返回。装配器指针不在锁外改（可能还有读者在用），
    // 作废之后所有入口先看作废旗、一律不碰它
    if (!lockWriteBounded(options().nCloseWaitMs)) {
        m_bPoisoned.store(true);   // 20261006 ZJH 作废
        // 20261031 ZJH 留痕：等读者超限，端口作废
        QZ_LOGF(kLogTag, QStringLiteral("位置端口关门时 %1 ms 内仍有读者没退出（卡在相机调用里或对位引擎线程被强制终止），端口作废，需重启程序")
                             .arg(options().nCloseWaitMs));
        return;                  // 20261031 ZJH 照样返回
    }
    m_bOpen = false;             // 20261006 ZJH 关门
    m_pAssembler = nullptr;      // 20261006 ZJH 放手装配器：之后谁也拿不到 StationRunner*
    m_gate.unlock();             // 20261006 ZJH 放锁
    // 20261006 ZJH 旗保持竖着：门已关，open() 之前进门的读者照样立即收场（open 会把它放下）
}

// 20261031 ZJH 门是否开着：读锁里读，作废或正在关都算关着
bool AssemblerPositionPort::isOpen() const {
    // 20261006 ZJH 评审 F1：作废过：按关着报，不碰锁
    if (m_bPoisoned.load()) {
        return false;                 // 20261031 ZJH 按关着报
    }
    m_gate.lockForRead();             // 20261006 ZJH 读锁（关门的写锁持有期很短）
    const bool bOpen = m_bOpen;       // 20261006 ZJH 读
    m_gate.unlock();                  // 20261006 ZJH 放锁
    return bOpen && !m_bClosing.load();   // 20261006 ZJH 开着且不在关
}

// 20261031 ZJH 重装之后清掉记下的曝光增益基准与图像尺寸缓存
void AssemblerPositionPort::resetBaselines() {
    {
        QMutexLocker lock(&m_mutexBaseline);   // 20261006 ZJH 护基准表
        m_mapBaseline.clear();                 // 20261006 ZJH 相机整批重建、回到方案值：记下的基准作废
    }
    // 20261006 ZJH 评审 F8：图像尺寸缓存一并作废——重装可能改了相机的 Width / Height（结构参数，必须重建相机），
    // 不清的话分离工位的 FCNT 在目标侧重拍之前会拿旧尺寸把目标十字设在旧的图像中心
    QMutexLocker lock(&m_mutexSize);   // 20261006 ZJH 护尺寸缓存
    m_mapSize.clear();                 // 20261006 ZJH 清空：下一帧或相机配置重新给
}

// 20261031 ZJH 设备窗口在线改了相机参数：已记过基准的就跟着换
void AssemblerPositionPort::noteBaselineFeature(const QString& strCamera, const QString& strKey, double dValue) {
    QMutexLocker lock(&m_mutexBaseline);                 // 20261006 ZJH 护基准表
    const QString strMapKey = baselineKey(strCamera, strKey);   // 20261006 ZJH 表键
    // 20261006 ZJH 只更新已经记过的：没记过说明端口从没临时改过这台相机，相机上的就是工程师刚改的值，不用记
    if (m_mapBaseline.contains(strMapKey)) {
        m_mapBaseline.insert(strMapKey, dValue);         // 20261006 ZJH 「回到基准」就回到工程师改的值
    }
}

// ============================================================================
// 20261006 ZJH 进门
// ============================================================================

bool AssemblerPositionPort::enterGate(const std::atomic<bool>& bStop, qint64 nDeadlineUs) {
    // 20261006 ZJH 评审 F1：端口作废过：不进门（作废之后装配器指针可能已经悬空，谁也不许碰）
    if (m_bPoisoned.load()) {
        return false;  // 20261031 ZJH 不进门
    }
    // 20261006 ZJH 关门的一方在等写锁时，新的读锁会被挡住（Qt 写者优先）：按片试，片间看停止标志与截止
    while (!m_gate.tryLockForRead(kSliceMs)) {
        // 20261006 ZJH 停止运行：不再等
        if (bStop.load()) {
            return false;  // 20261031 ZJH 不进门
        }
        // 20261006 ZJH 到截止还没进门（重装拖得太久）：放弃
        if (foundation::nowUs() > nDeadlineUs) {
            return false;  // 20261031 ZJH 不进门
        }
    }
    // 20261006 ZJH 拿锁期间端口被作废（关门方等满了、放弃写锁之后我们才进来）：退出，不碰装配器
    if (m_bPoisoned.load()) {
        m_gate.unlock();   // 20261006 ZJH 放掉刚拿到的读锁
        return false;      // 20261031 ZJH 进门失败
    }
    return true;   // 20261006 ZJH 进门了（调用方负责 unlock）
}

// ============================================================================
// 20261006 ZJH IPositionPort
// ============================================================================

bool AssemblerPositionPort::isReady(const QString& strStation, const std::atomic<bool>& bStop, QString* pErr) {
    const qint64 nDeadlineUs = foundation::nowUs() + static_cast<qint64>(kSliceMs) * 4 * 1000;   // 20261006 ZJH 最多等 200 ms 进门
    // 20261006 ZJH 进不了门：正在重装、停止运行或端口作废（评审 F1：片间看引擎的停止标志）
    if (!enterGate(bStop, nDeadlineUs)) {
        // 20261031 ZJH 交出原因：正在重装
        setErr(pErr, QCoreApplication::translate("quartz::app::AssemblerPositionPort", "位置工位正在重装，暂时不能拍照"));
        return false;      // 20261031 ZJH 不能拍
    }
    bool bReady = false;   // 20261006 ZJH 结论
    QString strWhy;        // 20261006 ZJH 不能拍的原因
    // 20261006 ZJH 门关着 / 正在关：产线停着或正在重装
    if (!m_bOpen || m_pAssembler == nullptr || m_bClosing.load()) {
        // 20261031 ZJH 原因：门关着
        strWhy = QCoreApplication::translate("quartz::app::AssemblerPositionPort", "产线没在运行或位置工位正在重装");
    } else {  // 20261031 ZJH 门开着：查工位
        vision::StationRunner* pRunner = m_pAssembler->runner(strStation);   // 20261006 ZJH 找工位（读锁保证 build 不会同时在清容器）
        // 20261006 ZJH 工位不在本机装配里（被改名、删掉、派给了从机）
        if (pRunner == nullptr) {
            // 20261031 ZJH 原因：工位不在本机装配里
            strWhy = QCoreApplication::translate("quartz::app::AssemblerPositionPort", "位置工位「%1」不在本机装配里").arg(strStation);
        } else if (!pRunner->isRunning()) {  // 20261031 ZJH 工位没在运行
            strWhy = QCoreApplication::translate("quartz::app::AssemblerPositionPort", "位置工位「%1」没在运行").arg(strStation);   // 20261006 ZJH 工位停着
        } else if (!vision::waitsForTrigger(pRunner->def().trigger)) {  // 20261031 ZJH 工位不等触发
            // 20261006 ZJH 连续 / 硬触发工位：「请求之后的第一帧」无从谈起（QZ-24：对位工位一律配软触发）
            strWhy = QCoreApplication::translate("quartz::app::AssemblerPositionPort", "位置工位「%1」是 %2 触发，对位只支持软触发 / IO 触发").arg(strStation, QLatin1String(vision::triggerModeName(pRunner->def().trigger)));
        } else if (vision::stationTriggerCameras(pRunner->def()).size() > 1) {  // 20261031 ZJH 多相机工位
            // 20261026 ZJH P2-c1 评审 I1：多相机工位（一次触发凑齐几台的帧才跑）——对位位置一次只拍一台相机，按第一台戳它永远凑不齐
            strWhy = QCoreApplication::translate("quartz::app::AssemblerPositionPort", "位置工位「%1」配了 %2 台相机：对位位置一次只拍一台相机（在设备窗口的工位表里去掉多余的）")
                         .arg(strStation).arg(vision::stationTriggerCameras(pRunner->def()).size());
        } else {  // 20261031 ZJH 都合格
            bReady = true;                                       // 20261006 ZJH 先按能拍算
            const QString strCam = triggerCameraOf(pRunner);     // 20261006 ZJH 触发相机
            bool bPreview = false;                               // 20261006 ZJH 在不在预览
            // 20261006 ZJH 相机被设备窗口预览占着：检测取流已摘下，请求只会白白超时（锁忙问不到就先当能拍，触发时再说）
            if (!strCam.isEmpty() && m_pAssembler->isPreviewingTimed(strCam, kSliceMs, &bPreview) && bPreview) {
                bReady = false;  // 20261031 ZJH 在预览就不能拍
                // 20261031 ZJH 原因：点名工位与在预览的相机
                strWhy = QCoreApplication::translate("quartz::app::AssemblerPositionPort", "位置工位「%1」的相机 %2 正在预览").arg(strStation, strCam);
            }
        }
    }
    m_gate.unlock();   // 20261006 ZJH 出门
    // 20261006 ZJH 不能拍：写原因
    if (!bReady) {
        setErr(pErr, strWhy);  // 20261031 ZJH 交出原因
    }
    return bReady;   // 20261006 ZJH 返回结论
}

// 20261031 ZJH 一拍：按请求让各位置工位拍照、跑流程并取回定位节点原值，要丢帧的先跑一遍丢帧遍
bool AssemblerPositionPort::snapAndSearch(const QVector<align::PosRequest>& vecReq, QVector<align::PosResult>* pOut, const std::atomic<bool>& bStop,
                                          int nTimeoutMs, QString* pErr) {
    // 20261006 ZJH 结果与请求同序、一一对应：先全部填成「端口拒绝」，下面逐个改
    pOut->clear();
    pOut->resize(vecReq.size());                      // 20261031 ZJH 结果与请求一样多
    for (qsizetype i = 0; i < vecReq.size(); ++i) {   // 20261031 ZJH 逐个请求位置
        (*pOut)[i].nPosition = vecReq[i].nPosition;   // 20261006 ZJH 回显位置号
    }
    // 20261006 ZJH 没有要拍的：成功（什么都不做）
    if (vecReq.isEmpty()) {
        return true;  // 20261031 ZJH 没有要拍的也算成功
    }
    const int nWaitMs = std::max(1, nTimeoutMs);   // 20261006 ZJH 等帧上限（≤0 当 1 ms，不拿 0 当「用工位缺省」：引擎给的就是 BV 口径）
    const qint64 nGateDeadlineUs = foundation::nowUs() + static_cast<qint64>(nWaitMs) * 1000;   // 20261006 ZJH 进门最多等到等帧上限
    // 20261006 ZJH 全部记成同一结局的小工具
    const auto fnAll = [pOut](align::PosSnapStatus e, const QString& s) {
        for (align::PosResult& r : *pOut) {  // 20261031 ZJH 逐个结果
            r.eSnap = e;     // 20261006 ZJH 结局
            r.bOk = false;   // 20261006 ZJH 没定位
            r.strErr = s;    // 20261006 ZJH 原因
        }
    };
    // 20261006 ZJH ① 进门
    if (!enterGate(bStop, nGateDeadlineUs)) {
        const QString strWhy = bStop.load() ? QCoreApplication::translate("quartz::app::AssemblerPositionPort", "停止运行，取图中止") : QCoreApplication::translate("quartz::app::AssemblerPositionPort", "位置工位正在重装，取图中止");   // 20261006 ZJH 为什么没进去
        fnAll(align::PosSnapStatus::Aborted, strWhy);  // 20261031 ZJH 全部按中止记
        setErr(pErr, strWhy);  // 20261031 ZJH 交出原因
        return false;          // 20261031 ZJH 进门失败
    }
    bool bAllOk = false;   // 20261006 ZJH 全部位置拿到帧
    // 20261006 ZJH 门关着 / 正在关：不发请求
    if (!m_bOpen || m_pAssembler == nullptr || m_bClosing.load()) {
        // 20261031 ZJH 原因：门关着
        const QString strWhy = QCoreApplication::translate("quartz::app::AssemblerPositionPort", "产线没在运行或位置工位正在重装，取图中止");
        fnAll(align::PosSnapStatus::Aborted, strWhy);  // 20261031 ZJH 全部按中止记
        setErr(pErr, strWhy);   // 20261031 ZJH 交出原因
    } else {                    // 20261031 ZJH 门开着：发请求
        QVector<int> vecDrop;   // 20261006 ZJH 要先丢一帧的位置（QZ-23：刚切过曝光）
        QVector<int> vecAll;    // 20261006 ZJH 全部位置
        for (int i = 0; i < static_cast<int>(vecReq.size()); ++i) {  // 20261031 ZJH 逐个请求位置
            vecAll << i;                                        // 20261006 ZJH 正式一遍拍全部
            // 20261006 ZJH 引擎要求先丢一帧
            if (vecReq[i].bDropFirstFrame) {
                vecDrop << i;  // 20261031 ZJH 记进丢帧遍
            }
        }
        bool bDropOk = true;   // 20261006 ZJH 丢帧遍拿到帧了
        // 20261006 ZJH 丢帧遍：跑一轮、结果不要（BV 切曝光不冻结相机，切后首帧可能仍是旧曝光，X-65）；取图失败照实报
        if (!vecDrop.isEmpty()) {
            bDropOk = runPass(vecReq, vecDrop, false, pOut, bStop, nWaitMs, pErr);  // 20261031 ZJH 丢帧遍：结果不要
        }
        // 20261006 ZJH ② 正式一遍
        if (bDropOk) {
            bAllOk = runPass(vecReq, vecAll, true, pOut, bStop, nWaitMs, pErr);  // 20261031 ZJH 正式一遍：结果要
        } else {  // 20261031 ZJH 丢帧遍没拿到帧
            // 20261006 ZJH 丢帧遍就没拿到帧：正式一遍不拍了。丢帧遍之外的位置还停在初值，改记「中止」并说明，免得看着像被端口拒绝
            for (int i : vecAll) {
                if (!vecDrop.contains(i)) {  // 20261031 ZJH 丢帧遍之外的位置
                    (*pOut)[i].eSnap = align::PosSnapStatus::Aborted;                      // 20261006 ZJH 没拍
                    (*pOut)[i].strErr = QCoreApplication::translate("quartz::app::AssemblerPositionPort", "同一次采图里先丢帧的位置没拿到帧，这一位置没有拍");   // 20261006 ZJH 原因
                }
            }
        }
    }
    m_gate.unlock();   // 20261006 ZJH 出门：此后关门的一方才能拿到写锁
    return bAllOk;     // 20261006 ZJH 真 ⇔ 每个位置都拿到帧并跑完
}

// 20261031 ZJH 跑一遍：归组预检、上膛、按相机戳、等回复、映射结果，全部位置拿到帧返回真
bool AssemblerPositionPort::runPass(const QVector<align::PosRequest>& vecReq, const QVector<int>& vecIdx, bool bKeepResult,
                                    QVector<align::PosResult>* pOut, const std::atomic<bool>& bStop, int nTimeoutMs, QString* pErr) {
    const AlignPortOptions opts = options();   // 20261006 ZJH 这一遍用的选项（拷一份）
    SolutionAssembler* pAsm = m_pAssembler;    // 20261006 ZJH 读锁里有效
    // 20261006 ZJH 一个位置失败的小工具
    const auto fnFail = [pOut](int i, align::PosSnapStatus e, const QString& s) {
        align::PosResult& r = (*pOut)[i];   // 20261006 ZJH 结果
        r.eSnap = e;                         // 20261006 ZJH 结局
        r.bOk = false;                       // 20261006 ZJH 没定位
        r.strErr = s;                        // 20261006 ZJH 原因
    };
    // ------------------------------------------------------------------ ② 归组与预检
    QVector<Group> vecGroups;        // 20261006 ZJH 工位组
    QHash<QString, int> mapGroupOf;  // 20261006 ZJH 工位名 → 组下标
    QVector<int> vecFailedIdx;       // 20261006 ZJH 预检就失败的位置
    // 20261031 ZJH 逐个位置预检并归进它工位的组
    for (int i : vecIdx) {
        const align::PosRequest& rq = vecReq[i];   // 20261006 ZJH 这个位置的请求
        // 20261006 ZJH 位置没映射工位
        if (rq.strStation.isEmpty()) {
            // 20261031 ZJH 拒并点名位置
            fnFail(i, align::PosSnapStatus::Rejected, QCoreApplication::translate("quartz::app::AssemblerPositionPort", "位置 %1 没有映射位置工位").arg(rq.nPosition));
            vecFailedIdx << i;  // 20261031 ZJH 这个位置不发请求
            continue;
        }
        vision::StationRunner* pRunner = pAsm->runner(rq.strStation);   // 20261006 ZJH 工位（读锁保证不在被拆）
        // 20261006 ZJH 工位不在本机装配里
        if (pRunner == nullptr) {
            // 20261031 ZJH 拒并点名位置与工位
            fnFail(i, align::PosSnapStatus::Rejected, QCoreApplication::translate("quartz::app::AssemblerPositionPort", "位置 %1 的工位「%2」不在本机装配里").arg(rq.nPosition).arg(rq.strStation));
            vecFailedIdx << i;  // 20261031 ZJH 这个位置不发请求
            continue;
        }
        const vision::FlowNode* pNode = rq.strMarkNode.isEmpty() ? nullptr : pRunner->def().flow.node(rq.strMarkNode);   // 20261006 ZJH 定位节点
        // 20261006 ZJH 定位节点不在（改名 / 删了）
        if (pNode == nullptr) {
            // 20261031 ZJH 拒并点名位置、工位与节点
            fnFail(i, align::PosSnapStatus::Rejected, QCoreApplication::translate("quartz::app::AssemblerPositionPort", "位置 %1 的工位「%2」里没有定位节点「%3」").arg(rq.nPosition).arg(rq.strStation, rq.strMarkNode));
            vecFailedIdx << i;  // 20261031 ZJH 这个位置不发请求
            continue;
        }
        // 20261011 ZJH Q2a-T9 要核判定的节点（装配的影响回复卡槽）不在：拒（不静默放过——那会让 NG 的工件照样往下装）
        QString strMissingVerdict;   // 20261011 ZJH 第一个不在的
        for (const QString& strV : rq.lstVerdictNodes) {  // 20261031 ZJH 逐个要核判定的节点
            if (pRunner->def().flow.node(strV) == nullptr) {  // 20261031 ZJH 节点不在流程里
                strMissingVerdict = strV;                     // 20261031 ZJH 记下第一个不在的
                break;
            }
        }
        if (!strMissingVerdict.isEmpty()) {  // 20261031 ZJH 有卡槽节点不在
            // 20261031 ZJH 拒并点名位置、工位与卡槽节点
            fnFail(i, align::PosSnapStatus::Rejected, QCoreApplication::translate("quartz::app::AssemblerPositionPort", "位置 %1 的工位「%2」里没有卡槽节点「%3」")
                                                          .arg(rq.nPosition).arg(rq.strStation, strMissingVerdict));
            vecFailedIdx << i;               // 20261031 ZJH 这个位置不发请求
            continue;
        }
        // 20261006 ZJH 工位没在跑（BV 3000 相机未在采集）
        if (!pRunner->isRunning()) {
            // 20261031 ZJH 拒：工位没在运行
            fnFail(i, align::PosSnapStatus::NotReady, QCoreApplication::translate("quartz::app::AssemblerPositionPort", "位置 %1 的工位「%2」没在运行").arg(rq.nPosition).arg(rq.strStation));
            vecFailedIdx << i;               // 20261031 ZJH 这个位置不发请求
            continue;
        }
        QVector<align::PosOverride> vecOv;   // 20261006 ZJH 这个位置要下发的临时参数
        QString strOvErr;                    // 20261006 ZJH 下发不了的原因
        // 20261006 ZJH 候补区间 / Gamma 需要下发而节点不支持：拒（不静默忽略——那会让搜索结果悄悄变成「只用模板 0」）
        if (!buildOverrides(rq, pNode->strType, &vecOv, &strOvErr)) {
            fnFail(i, align::PosSnapStatus::Rejected, strOvErr);  // 20261031 ZJH 拒：原因已写
            vecFailedIdx << i;  // 20261031 ZJH 这个位置不发请求
            continue;
        }
        QString strAuxErr;   // 20261006 ZJH 辅助点输出不全的原因
        // 20261006 ZJH 评审 F1：这一拍要辅助点（2v2 方式 7/8 的重构）而定位节点类型不出：拒（不拿 (0,0) 去重构、静默算错）
        // 20261006 ZJH P2-2a 评审 m3：按这个位置的掩码核（只核要的那几个）
        if (rq.nAuxMask != 0 && !auxOutputsDeclared(pNode->strType, rq.nAuxMask, opts.keys, &strAuxErr)) {
            // 20261031 ZJH 拒并点名位置与节点
            fnFail(i, align::PosSnapStatus::Rejected,
                   QCoreApplication::translate("quartz::app::AssemblerPositionPort", "位置 %1 的定位节点「%2」：%3").arg(rq.nPosition).arg(rq.strMarkNode, strAuxErr));
            vecFailedIdx << i;   // 20261006 ZJH 这个位置不发请求
            continue;
        }
        // 20261026 ZJH P2-c1 评审 I1：多相机工位不做对位位置（同就绪检查：一次只拍一台，按第一台戳凑不齐、必超时）——拒、说清
        if (vision::stationTriggerCameras(pRunner->def()).size() > 1) {
            // 20261031 ZJH 拒：多相机工位不能做对位位置
            fnFail(i, align::PosSnapStatus::Rejected,
                   QCoreApplication::translate("quartz::app::AssemblerPositionPort", "位置工位「%1」配了 %2 台相机：对位位置一次只拍一台相机（在设备窗口的工位表里去掉多余的）")
                       .arg(rq.strStation).arg(vision::stationTriggerCameras(pRunner->def()).size()));
            vecFailedIdx << i;   // 20261026 ZJH 这个位置不发请求
            continue;
        }
        int g = mapGroupOf.value(rq.strStation, -1);   // 20261006 ZJH 这个工位的组
        // 20261006 ZJH 第一次见这个工位：开一组
        if (g < 0) {
            Group grp;                                         // 20261006 ZJH 新组
            grp.strStation = rq.strStation;                    // 20261006 ZJH 工位名
            grp.pRunner = pRunner;                             // 20261006 ZJH 工位
            grp.strCamera = triggerCameraOf(pRunner);          // 20261006 ZJH 触发相机
            vecGroups.push_back(grp);                          // 20261006 ZJH 收进
            g = static_cast<int>(vecGroups.size()) - 1;        // 20261006 ZJH 组下标
            mapGroupOf.insert(rq.strStation, g);               // 20261006 ZJH 登记
        }
        Group& grp = vecGroups[g];   // 20261006 ZJH 这一组
        bool bConflict = false;      // 20261006 ZJH 与同组已有的临时参数冲突
        // 20261006 ZJH 同组的另一个位置给同一节点同一键下发了不同的值：一次运行满足不了两个要求
        for (const align::PosOverride& ov : vecOv) {
            for (const vision::RunOverride& ex : grp.req.vecOverrides) {  // 20261031 ZJH 组里已有的每条临时参数
                if (ex.strNode == ov.strNode && ex.strKey == ov.strKey && ex.value != ov.value) {  // 20261031 ZJH 同节点同键而值不同
                    bConflict = true;  // 20261031 ZJH 冲突
                }
            }
        }
        // 20261006 ZJH 冲突：这个位置拒，组里其它位置照常
        if (bConflict) {
            // 20261031 ZJH 拒这个位置并点名
            fnFail(i, align::PosSnapStatus::Rejected, QCoreApplication::translate("quartz::app::AssemblerPositionPort", "位置 %1 与同工位的另一个位置要求的临时参数冲突").arg(rq.nPosition));
            vecFailedIdx << i;  // 20261031 ZJH 这个位置不发请求
            continue;
        }
        // 20261006 ZJH 并进组的请求：临时参数去重追加
        for (const align::PosOverride& ov : vecOv) {
            bool bDup = false;   // 20261006 ZJH 已有同一条
            for (const vision::RunOverride& ex : grp.req.vecOverrides) {  // 20261031 ZJH 组里已有的每条
                if (ex.strNode == ov.strNode && ex.strKey == ov.strKey) {  // 20261031 ZJH 同节点同键
                    bDup = true;  // 20261031 ZJH 已有
                }
            }
            // 20261006 ZJH 没有才加
            if (!bDup) {
                grp.req.vecOverrides.push_back(vision::RunOverride{ov.strNode, ov.strKey, ov.value});  // 20261031 ZJH 追加这条临时参数
            }
        }
        // 20261006 ZJH 回传节点取并集
        if (!grp.req.lstCaptureNodes.contains(rq.strMarkNode)) {
            grp.req.lstCaptureNodes << rq.strMarkNode;  // 20261031 ZJH 回传它的定位节点
        }
        // 20261011 ZJH Q2a-T9 要核判定的节点也回传（它们的状态与 ok）
        for (const QString& strV : rq.lstVerdictNodes) {
            if (!grp.req.lstCaptureNodes.contains(strV)) grp.req.lstCaptureNodes << strV;  // 20261031 ZJH 没有才加进回传
        }
        // 20261012 ZJH Q6 评审 A-I3：额外要回传的节点（精度体检读拟合残差）
        for (const QString& strX : rq.lstExtraCapture) {
            if (!grp.req.lstCaptureNodes.contains(strX)) grp.req.lstCaptureNodes << strX;  // 20261031 ZJH 没有才加进回传
        }
        grp.req.bDiagnostic = grp.req.bDiagnostic || rq.bDiagnostic;   // 20261012 ZJH Q6：组里有一个位置要诊断，整组按诊断跑
        grp.vecIdx << i;   // 20261006 ZJH 这个位置归这一组
    }
    // 20261006 ZJH P1-5b 待命：组里登记过、这一拍没请求的定位节点下发候补起点 = 待命（节点类型声明了这个键才发；BV 只跑请求的那一侧工具）
    {
        QHash<QString, QStringList> mapMark;   // 20261006 ZJH 登记表（拷一份，锁外用）
        {
            QMutexLocker lock(&m_mutexOpts);   // 20261006 ZJH 与 setStationMarkNodes 互斥
            mapMark = m_mapMarkNodes;          // 20261006 ZJH 拷
        }
        // 20261031 ZJH 逐组给登记过而这一拍没请求的定位节点发待命
        for (Group& grp : vecGroups) {
            const QStringList lstMarks = mapMark.value(grp.strStation);   // 20261006 ZJH 这个工位登记的定位节点
            for (const QString& strMark : lstMarks) {                     // 20261031 ZJH 逐个登记的定位节点
                // 20261006 ZJH 这一拍请求了它：不待命
                if (grp.req.lstCaptureNodes.contains(strMark)) {
                    continue;
                }
                const vision::FlowNode* pMarkNode = grp.pRunner->def().flow.node(strMark);   // 20261006 ZJH 节点（改名 / 删了就没有）
                // 20261006 ZJH 节点不在、或类型不认候补起点键：不发（StationRunner 上膛时会拒认不出的键，整组就拍不成了）
                if (pMarkNode == nullptr || opts.keys.strParamCandStart.isEmpty()
                    || !nodeDeclaresParam(pAsm, pMarkNode->strType, opts.keys.strParamCandStart)) {
                    continue;
                }
                grp.req.vecOverrides.push_back(vision::RunOverride{strMark, opts.keys.strParamCandStart, kAlignPortCandIdle});   // 20261006 ZJH 待命
            }
        }
    }
    // 20261006 ZJH 预览占着相机的组：检测取流已摘下，戳了也收不到（锁忙问不到先不判，触发那一步还会拦）
    for (Group& grp : vecGroups) {
        bool bPreview = false;   // 20261006 ZJH 在不在预览
        // 20261031 ZJH 在预览的相机：检测取流已摘下，这一组按没在采集失败
        if (!grp.strCamera.isEmpty() && pAsm->isPreviewingTimed(grp.strCamera, kSliceMs, &bPreview) && bPreview) {
            grp.bFailed = true;                                   // 20261006 ZJH 这一组失败
            grp.eFail = align::PosSnapStatus::NotReady;           // 20261006 ZJH BV 3000
            // 20261031 ZJH 原因：点名在预览的相机
            grp.strFailErr = QCoreApplication::translate("quartz::app::AssemblerPositionPort", "相机 %1 正在预览（检测取流已摘下）").arg(grp.strCamera);
        }
    }
    // ------------------------------------------------------------------ ②b 硬触发同步：上膛之前等线上的相机把上一个脉冲的帧交完
    // 20261014 ZJH Q10a 评审 A-I3：一根同步线上每个脉冲都让线上全部相机曝光（包括上一拍没上膛的位置）；慢的那台的旧帧要是在这一拍上膛之后才到，
    // 会被当成这一拍的帧收下（陈帧只按上膛时刻判）——中间动过平台就是动之前的图。这里等到这一拍要用的每台相机的最近一帧晚于上一个脉冲
    //（旧帧到了，上膛清队列时一并清掉），最多等到上一个脉冲之后 nTimeoutMs（丢了那一帧的相机不让它把这一拍卡死）；停止 / 关门不等
    {
        QMap<QPair<QString, int>, QStringList> mapSettle;   // 20261014 ZJH （同步设备, 线号）→ 这一拍要用的相机
        // 20261031 ZJH 收集硬触发同步的组：按（设备, 线号）归拢要用的相机
        for (const Group& grp : vecGroups) {
            if (grp.bFailed || grp.strCamera.isEmpty()) continue;   // 20261014 ZJH 预检没过 / 文件来源
            const vision::StationDef& sd = grp.pRunner->def();      // 20261031 ZJH 工位定义
            if (sd.trigger != vision::TriggerMode::HwSync) continue;  // 20261031 ZJH 不是硬触发同步的跳过
            QStringList& lst = mapSettle[qMakePair(sd.strSyncDevice, sd.nSyncLine)];  // 20261031 ZJH 这根线要用的相机
            if (!lst.contains(grp.strCamera)) lst << grp.strCamera;                   // 20261031 ZJH 去重收下
        }
        // 20261031 ZJH 逐根同步线等线上相机交完上一个脉冲的帧
        for (auto it = mapSettle.cbegin(); it != mapSettle.cend(); ++it) {
            const qint64 nLastPulseUs = pAsm->syncLineLastPulseUs(it.key().first, it.key().second);   // 20261014 ZJH 这根线上一个脉冲
            if (nLastPulseUs <= 0) continue;   // 20261014 ZJH 没打过：没有在途的帧
            const qint64 nDeadlineUs = nLastPulseUs + static_cast<qint64>(nTimeoutMs) * 1000;   // 20261014 ZJH 最多等到这一刻
            while (!bStop.load() && !m_bClosing.load() && foundation::nowUs() < nDeadlineUs) {  // 20261031 ZJH 没停、没关门、没到截止就接着等
                bool bAllIn = true;   // 20261014 ZJH 这一拍要用的相机都交了上一个脉冲的帧
                for (const QString& strCam : it.value()) {          // 20261031 ZJH 逐台要用的相机
                    vision::ICamera* pCam = pAsm->camera(strCam);   // 20261014 ZJH 读锁里有效
                    vision::CameraRunCounters rc;                   // 20261031 ZJH 相机的运行计数
                    // 20261031 ZJH 读得到计数且最近一帧早于上一个脉冲
                    if (pCam && pCam->runCounters(&rc) && rc.nLastFrameUs < nLastPulseUs) {
                        bAllIn = false;   // 20261014 ZJH 这台的最近一帧还早于上一个脉冲：那一帧还在路上
                        break;
                    }
                }
                if (bAllIn) break;    // 20261031 ZJH 都交了就不等
                QThread::msleep(1);   // 20261014 ZJH 一毫秒再看
            }
        }
    }
    // ------------------------------------------------------------------ ②c 采集序列（20261014 ZJH Q10c-T3，设计 §5、裁定 Q10c-R6 / R7 / R9）
    // 请求带了序列名：一拍的请求必须同一条（不同 = 这一拍全拒）；序列要已装配（组合根核过可用）；只用于软触发的相机工位（硬触发同步 / 文件来源的组拒）。
    // 每组按它第一个位置的图像名找这台相机通道里同名的 AcquireImage，没有同名的取这条通道的第一张；序列里没有这台相机的通道 = 基本拍一张（图像名空）
    const QString strSeq = vecIdx.isEmpty() ? QString() : vecReq[vecIdx.first()].strAcqSequence;   // 20261014 ZJH 这一拍的序列名（空 = 基本）
    bool bSeqMixed = false;                    // 20261014 ZJH 请求之间序列名不一致
    for (int i : vecIdx) {                     // 20261031 ZJH 逐个请求位置
        if (vecReq[i].strAcqSequence != strSeq) bSeqMixed = true;  // 20261031 ZJH 序列名不一致
    }
    const bool bSeq = !strSeq.isEmpty() || bSeqMixed;   // 20261014 ZJH 走序列路径（含「序列有误、整拍拒」）
    AcqRunInput seqIn;                         // 20261014 ZJH 这一拍的执行输入（模板拷一份再填）
    QHash<int, QString> mapGroupImage;         // 20261014 ZJH 组下标 → 它取的图（空 = 基本一张）
    QStringList lstBasicCams;                  // 20261014 ZJH 序列里没有通道、这一拍要拍的相机
    if (bSeq) {  // 20261031 ZJH 走序列路径
        QString strSeqErr;                     // 20261014 ZJH 整拍拒的原因
        if (bSeqMixed) {                       // 20261031 ZJH 请求之间序列名不一致
            // 20261031 ZJH 整拍拒的原因
            strSeqErr = QCoreApplication::translate("quartz::app::AssemblerPositionPort", "一拍里的位置用了不同的采集序列，不拍");
        } else {  // 20261031 ZJH 序列名一致
            QMutexLocker lock(&m_mutexAcq);    // 20261014 ZJH 取模板
            if (m_mapAcq.contains(strSeq)) seqIn = m_mapAcq.value(strSeq);  // 20261031 ZJH 已装配就拷一份模板
            // 20261031 ZJH 没装配：整拍拒的原因
            else strSeqErr = QCoreApplication::translate("quartz::app::AssemblerPositionPort", "采集序列「%1」没有装配（不在方案里或不可用）").arg(strSeq);
        }
        QHash<QString, QStringList> mapLaneImages;   // 20261014 ZJH 相机 → 它通道里的图像名（按序）
        // 20261031 ZJH 收集每台相机通道里的采图图像名
        for (const vision::AcqLane& lane : seqIn.seq.vecLanes) {
            if (lane.eDevice != vision::AcqDeviceType::ImageSource) continue;   // 20261014 ZJH IO 通道不出图
            QStringList& lst = mapLaneImages[lane.strDevice];                   // 20261031 ZJH 这台相机的图像名表
            for (const vision::AcqAction& a : lane.vecActions) {                // 20261031 ZJH 逐个动作
                if (a.eType == vision::AcqActionType::AcquireImage) lst << a.strImage;  // 20261031 ZJH 只收采图动作的图名
            }
        }
        // 20261031 ZJH 逐组定下它取哪张图，不合格的拒
        for (int g = 0; g < static_cast<int>(vecGroups.size()); ++g) {
            Group& grp = vecGroups[g];         // 20261014 ZJH 这一组
            if (grp.bFailed) continue;         // 20261014 ZJH 预检没过
            QString strWhy = strSeqErr;        // 20261014 ZJH 这一组拒的原因
            // 20261031 ZJH 序列只用于软触发、从相机取图的工位
            if (strWhy.isEmpty() && (grp.strCamera.isEmpty() || grp.pRunner->def().trigger == vision::TriggerMode::HwSync)) {
                // 20261031 ZJH 原因：点名工位
                strWhy = QCoreApplication::translate("quartz::app::AssemblerPositionPort", "采集序列只用于软触发、从相机取图的工位（「%1」不是）").arg(grp.strStation);
            }
            if (strWhy.isEmpty() && !mapLaneImages.contains(grp.strCamera)) {   // 20261014 ZJH 序列里没有这台相机：基本拍一张
                mapGroupImage.insert(g, QString());  // 20261031 ZJH 记成基本一张
                if (!lstBasicCams.contains(grp.strCamera)) lstBasicCams << grp.strCamera;  // 20261031 ZJH 去重收进基本相机
                continue;
            }
            const QStringList lstImgs = mapLaneImages.value(grp.strCamera);   // 20261014 ZJH 这台相机的图
            if (strWhy.isEmpty() && lstImgs.isEmpty()) {                      // 20261031 ZJH 这台相机的通道一张图都不采
                // 20261031 ZJH 原因：点名序列与相机
                strWhy = QCoreApplication::translate("quartz::app::AssemblerPositionPort", "采集序列「%1」里相机 %2 的通道一张图都不采").arg(strSeq, grp.strCamera);
            }
            if (!strWhy.isEmpty()) {           // 20261014 ZJH 拒：这一组不上膛
                grp.bFailed = true;            // 20261031 ZJH 这一组失败
                grp.eFail = align::PosSnapStatus::Rejected;  // 20261031 ZJH 按端口拒绝报
                grp.strFailErr = strWhy;                     // 20261031 ZJH 原因
                continue;
            }
            const QString strWant = vecReq[grp.vecIdx.first()].strImage;   // 20261014 ZJH 想要的图（位置名）
            mapGroupImage.insert(g, lstImgs.contains(strWant) ? strWant : lstImgs.first());   // 20261014 ZJH 对不上取第一张（不拒）
        }
    }
    // ------------------------------------------------------------------ ③ 上膛
    auto pWaiter = std::make_shared<Waiter>();   // 20261006 ZJH 这一遍的等待状态
    QSet<quint64> setArmed;                      // 20261006 ZJH 已上膛的请求号
    QMutex mutexArm;                             // 20261014 ZJH Q10c-T3 序列的上膛回调在通道线程上（几台相机同时）：护 setArmed
    // 20261014 ZJH Q10c-T3 一组上膛（原 ③ 的循环体：基本路径逐组调，序列路径在每张图戳之前调）
    const auto fnArmGroup = [&](Group& grp) {
        const quint64 nId = m_nNextReqId.fetch_add(1);   // 20261006 ZJH 请求号（全端口唯一）
        grp.req.nReqId = nId;                            // 20261006 ZJH 号
        grp.req.bFire = false;                           // 20261006 ZJH 只上膛：下面按相机统一戳（共用相机一帧多站）
        grp.req.bKeepFrame = true;                       // 20261006 ZJH 回复里留帧：回调里读一下宽高就放（不囤池块）
        grp.req.nTimeoutMs = nTimeoutMs;                 // 20261006 ZJH 等帧上限（S-RT-04）
        const QStringList lstCapture = grp.req.lstCaptureNodes;   // 20261006 ZJH 回调里要的节点
        // 20261006 ZJH 回复回调：在工位线程（或 abortRequest 的调用线程）上跑——只拷数据、唤醒，不阻塞、不调 stop、不写 PLC
        vision::RunReplyFn fnReply = [pWaiter, lstCapture](const vision::RunReply& r) {
            Waiter::Reply d;                    // 20261006 ZJH 拷出来的一份
            d.outcome = r.outcome;              // 20261006 ZJH 结局
            d.strErr = r.strErr;                // 20261006 ZJH 原因
            d.scalars = r.scalars;              // 20261006 ZJH 标量（工位已按回传节点过滤）
            d.nFrameTsUs = r.rec.nFrameTsUs;    // 20261006 ZJH 帧时刻
            // 20261006 ZJH 回传节点这一轮的状态（报告里没有 = 没跑到：被中止、或上游失败跳过）
            for (const vision::NodeReport& nr : r.rec.report.nodes) {
                if (lstCapture.contains(nr.strName)) {           // 20261031 ZJH 是要回传的节点
                    d.mapStatus.insert(nr.strName, nr.status);   // 20261006 ZJH 状态
                    d.mapNodeErr.insert(nr.strName, nr.strErr);  // 20261006 ZJH 原文
                }
            }
            // 20261006 ZJH 帧还留着（bKeepFrame）：读宽高。HALCON 调用一律兜住，读不到就是 0
            if (r.rec.pFrame) {
                try {               // 20261031 ZJH HALCON 异常就当读不到
                    Hlong nW = 0;   // 20261006 ZJH 宽
                    Hlong nH = 0;   // 20261006 ZJH 高
                    r.rec.pFrame->hoImage.GetImageSize(&nW, &nH);  // 20261031 ZJH 读帧的宽高
                    d.nWidth = static_cast<int>(nW);    // 20261006 ZJH 收窄（图像尺寸远小于 2^31）
                    d.nHeight = static_cast<int>(nH);   // 20261031 ZJH 收窄
                } catch (const HalconCpp::HException&) {           // 20261031 ZJH 读不出宽高
                    d.nWidth = 0;    // 20261006 ZJH 帧里没有像素（未初始化的图）：宽高未知
                    d.nHeight = 0;   // 20261031 ZJH 高也未知
                }
            }
            // 20261014 ZJH Q12a-T1 延迟探针（设计 §1）：落表、叫醒端口之前（交接 3 的起点；没帧的回复——超时 / 中止——不记）
            if (r.rec.pFrame) foundation::LatencyProbe::mark(r.rec.pFrame->strCamera, foundation::LatencyProbe::Stage::Replied);
            QMutexLocker lock(&pWaiter->mutex);       // 20261006 ZJH 落进等待状态
            pWaiter->replies.insert(r.nReqId, d);     // 20261006 ZJH 按请求号存
            pWaiter->cond.wakeAll();                  // 20261006 ZJH 唤醒等待方
        };
        {
            QMutexLocker lock(&m_mutexInflight);       // 20261006 ZJH 先登记再上膛：close 中止得到它
            m_mapInflight.insert(nId, grp.pRunner);    // 20261031 ZJH 登记在途请求
        }
        QString strArmErr;   // 20261006 ZJH 上膛失败的原因
        // 20261006 ZJH 上膛：清队列、记上膛时刻、存请求（不戳相机）
        if (!grp.pRunner->requestRun(grp.req, fnReply, &strArmErr)) {
            {
                QMutexLocker lock(&m_mutexInflight);   // 20261006 ZJH 没上膛：注销
                m_mapInflight.remove(nId);             // 20261031 ZJH 从在途表里去掉
            }
            grp.bFailed = true;   // 20261006 ZJH 这一组失败
            // 20261006 ZJH 工位停了 = 没在采集（3000）；其余（正在等别人触发的帧、参数不合规格）= 采集失败（3003）
            grp.eFail = grp.pRunner->isRunning() ? align::PosSnapStatus::Rejected : align::PosSnapStatus::NotReady;
            grp.strFailErr = strArmErr;  // 20261031 ZJH 上膛失败的原因
            return;                      // 20261031 ZJH 这一组不上膛
        }
        grp.bArmed = true;            // 20261006 ZJH 已上膛：之后恰好一次回复
        {
            QMutexLocker lock(&mutexArm);   // 20261014 ZJH Q10c-T3 几条通道同时上膛
            setArmed.insert(nId);         // 20261006 ZJH 等它
        }
        m_nRequests.fetch_add(1);     // 20261006 ZJH 诊断计数
    };
    // 20261014 ZJH Q10c-T3 基本路径：全部组先上膛（下面按相机统一戳）；序列路径不预先上膛（裁定 Q10c-R9）
    for (Group& grp : vecGroups) {
        if (grp.bFailed || bSeq) continue;   // 20261006 ZJH 预检失败的组不上膛
        fnArmGroup(grp);                     // 20261031 ZJH 上膛
    }
    // ------------------------------------------------------------------ ③b 顺带上膛（20261011 ZJH Q2a-T10 装配的记录工位）
    // 主工位上了膛的组才上（主工位没上膛 = 这台相机这一拍不戳）；只上同一台相机的（不同相机戳不到它，等帧超时会记一条假 NG）；
    // 不等回复、不进在途表（拆工位时工位自己的 stop 会把等帧中的请求回成中止）。回复回调只记没跑成的日志，不捕获端口的任何状态
    const auto fnArmSides = [&](Group& grp) {   // 20261014 ZJH Q10c-T3 抽成函数（序列路径在每张图上膛时一起上）
        if (!grp.bArmed) return;   // 20261011 ZJH 主工位没上膛
        if (grp.req.bDiagnostic) return;   // 20261012 ZJH Q6：诊断拍照不带顺带上膛的记录工位（它们这一拍会照常发布）
        QSet<QString> setDone;       // 20261011 ZJH 同组几个位置给了同一个工位：只上一次
        // 20261031 ZJH 逐个位置收它要顺带上膛的工位
        for (int i : grp.vecIdx) {
            for (const align::PosSideRun& side : vecReq[i].vecSideRuns) {       // 20261031 ZJH 逐个顺带的工位
                if (setDone.contains(side.strStation)) continue;   // 20261011 ZJH 已上过
                setDone.insert(side.strStation);                   // 20261031 ZJH 记下
                vision::StationRunner* pSide = pAsm->runner(side.strStation);   // 20261011 ZJH 顺带的工位（读锁保证不在被拆）
                // 20261011 ZJH 不在 / 没在跑：这一拍不记录（记日志，不影响主请求）
                if (pSide == nullptr || !pSide->isRunning()) {
                    QZ_LOGW(kLogTag, QStringLiteral("顺带上膛的工位「%1」不在或没在运行，这一拍不记录").arg(side.strStation));   // i18n: skip（日志）
                    continue;
                }
                // 20261011 ZJH 不是同一台相机：戳这台相机它收不到帧
                // 20261026 ZJH P2-c1 评审 I1：多相机的记录工位也不顺带（戳这一台它凑不齐，到截止记一条假 NG）
                if (grp.strCamera.isEmpty() || triggerCameraOf(pSide) != grp.strCamera || vision::stationTriggerCameras(pSide->def()).size() > 1) {
                    QZ_LOGW(kLogTag, QStringLiteral("顺带上膛的工位「%1」与「%2」不是同一台相机，不上膛").arg(side.strStation, grp.strStation));   // i18n: skip（日志）
                    continue;
                }
                vision::RunRequest rr;                           // 20261011 ZJH 它的请求
                rr.nReqId = m_nNextReqId.fetch_add(1);           // 20261011 ZJH 请求号（全端口唯一）
                rr.bFire = false;                                // 20261011 ZJH 只上膛：下面按相机统一戳
                rr.bKeepFrame = false;                           // 20261011 ZJH 回复里不留帧（发布的记录照样带帧，存图不受影响）
                rr.nTimeoutMs = nTimeoutMs;                      // 20261011 ZJH 等帧上限同主请求
                // 20261031 ZJH 顺带工位自己的临时参数照搬
                for (const align::PosOverride& ov : side.vecOverrides) rr.vecOverrides.push_back(vision::RunOverride{ov.strNode, ov.strKey, ov.value});
                const QString strSideName = side.strStation;     // 20261011 ZJH 回调里只用这个（按值捕获）
                // 20261031 ZJH 回复回调：只记没跑成的日志
                vision::RunReplyFn fnSide = [strSideName](const vision::RunReply& r) {
                    // 20261011 ZJH 没跑成（临时参数应用不上 / 等帧超时）记日志；跑完的结果走发布（入库、NG 图），这里不管
                    if (r.outcome == vision::RunOutcome::Rejected || r.outcome == vision::RunOutcome::Timeout) {
                        QZ_LOGW(kLogTag, QStringLiteral("顺带上膛的工位「%1」这一拍没跑成：%2").arg(strSideName, r.strErr));   // i18n: skip（日志）
                    }
                };
                QString strArmErr;   // 20261011 ZJH 上膛失败的原因
                if (!pSide->requestRun(rr, fnSide, &strArmErr)) {  // 20261031 ZJH 上膛失败
                    QZ_LOGW(kLogTag, QStringLiteral("顺带上膛的工位「%1」上膛失败：%2").arg(side.strStation, strArmErr));   // i18n: skip（日志）
                    continue;
                }
                grp.vecSide.push_back(qMakePair(pSide, rr.nReqId));   // 20261011 ZJH 记下（相机没戳出去 / 被截断时撤膛）
            }
        }
    };
    for (Group& grp : vecGroups) fnArmSides(grp);   // 20261014 ZJH 基本路径：主工位上了膛的组顺带上
    QSet<quint64> setCut;   // 20261006 ZJH 被本端口中止的请求号（结局按中止原因报，不按工位回的 Aborted）
    // ------------------------------------------------------------------ ④ 触发：按相机去重
    QHash<QString, QVector<int>> mapCamGroups;   // 20261006 ZJH 相机 → 组
    QMap<QPair<QString, int>, QVector<int>> mapSyncGroups;   // 20261013 ZJH Q10a-T4 （同步设备, 输出线）→ 组
    QMap<QPair<QString, int>, int> mapSyncPulseMs;            // 20261013 ZJH Q10a-T4 这根线的脉宽
    QVector<int> vecClockGroups;                 // 20261006 ZJH 文件来源的组
    // 20261031 ZJH 逐组按出帧方归类：文件来源、硬触发同步线、相机
    for (int g = 0; g < static_cast<int>(vecGroups.size()); ++g) {
        const Group& grp = vecGroups[g];   // 20261006 ZJH 这一组
        // 20261006 ZJH 没上膛的不戳
        if (!grp.bArmed) {
            continue;
        }
        // 20261006 ZJH 按出帧方归类
        if (grp.strCamera.isEmpty()) {
            vecClockGroups << g;  // 20261031 ZJH 文件来源走节拍器
        } else if (grp.pRunner->def().trigger == vision::TriggerMode::HwSync) {  // 20261031 ZJH 硬触发同步
            // 20261013 ZJH Q10a-T4 硬触发同步：按「设备 + 输出线」归（同一根线打一个脉冲，线上的相机同一刻曝光）；脉宽取这根线上最宽的
            const vision::StationDef& sd = grp.pRunner->def();
            const QPair<QString, int> key = qMakePair(sd.strSyncDevice, sd.nSyncLine);  // 20261031 ZJH 设备与线号
            mapSyncGroups[key] << g;  // 20261031 ZJH 归到这根线
            mapSyncPulseMs[key] = std::max(mapSyncPulseMs.value(key, 1), sd.nSyncPulseMs);  // 20261031 ZJH 脉宽取线上最宽的
        } else {                      // 20261031 ZJH 普通软触发相机
            mapCamGroups[grp.strCamera] << g;  // 20261031 ZJH 按相机归
        }
    }
    // 20261006 ZJH 一组触发失败：把它上的膛撤掉（同步回 Aborted），结局改记触发失败
    const auto fnTriggerFail = [&](int g, align::PosSnapStatus e, const QString& s) {
        Group& grp = vecGroups[g];                   // 20261006 ZJH 这一组
        grp.pRunner->abortRequest(grp.req.nReqId);   // 20261006 ZJH 撤膛（等帧中：当场回 Aborted）
        for (const auto& side : grp.vecSide) side.first->abortRequest(side.second);   // 20261011 ZJH Q2a-T10 顺带的也撤（帧不会来，免得超时记假 NG）
        grp.vecSide.clear();  // 20261031 ZJH 顺带的已撤
        setCut.insert(grp.req.nReqId);               // 20261006 ZJH 结局不看它回的
        grp.bFailed = true;                          // 20261006 ZJH 失败
        grp.eFail = e;                               // 20261006 ZJH 结局
        grp.strFailErr = s;                          // 20261006 ZJH 原因
    };
    // 20261013 ZJH Q10a-T3（裁定 Q10a-R1）：一拍的相机一次并行戳——控制锁拿一次、各台同时戳（triggerCameras）；锁忙照旧 ≤50 ms 一片整批再试，
    // 超过锁等待按掉线报、停止 / 关门按中止报（原逐台语义不变，只是整批）。bSerialTrigger（基准程序比对用）走下面的老路
    if (!opts.bSerialTrigger && !mapCamGroups.isEmpty()) {
        const QStringList lstCams = mapCamGroups.keys();   // 20261013 ZJH 这一拍的相机（已按相机去重）
        QElapsedTimer tLock;                               // 20261013 ZJH 控制锁等了多久
        tLock.start();  // 20261031 ZJH 开始计锁等待
        // 20261031 ZJH 按片整批戳，直到戳出、停止或锁等待超限
        while (true) {
            QVector<SolutionAssembler::CameraFireResult> vecFire;   // 20261013 ZJH 逐台结果
            bool bBusy = false;                                     // 20261013 ZJH 锁忙
            // 20261031 ZJH 锁里一次并行戳这一拍的相机
            if (pAsm->triggerCameras(lstCams, kSliceMs, &vecFire, &bBusy)) {
                for (const SolutionAssembler::CameraFireResult& f : vecFire) {  // 20261031 ZJH 逐台相机的结果
                    for (int g : mapCamGroups.value(f.strCamera)) {    // 20261031 ZJH 用这台相机的组
                        if (f.bOk) vecGroups[g].nTrigUs = f.nTrigUs;   // 20261013 ZJH 被戳的时刻（出帧时延的起点）；20261014 ZJH 评审 B-I5：只记戳出去的
                        // 20261006 ZJH 没戳出去（预览、没在取流、相机拒绝）：试也白试，按没在采集报（BV 3000）
                        if (!f.bOk) fnTriggerFail(g, align::PosSnapStatus::NotReady, f.strErr);
                    }
                }
                break;
            }
            const QString strCams = lstCams.join(QCoreApplication::translate("quartz::app::AssemblerPositionPort", "、"));   // 20261013 ZJH 点名这一拍的相机（分隔符可译）
            // 20261006 ZJH 停止运行 / 正在关门：不再等锁
            if (bStop.load() || m_bClosing.load()) {
                // 20261031 ZJH 原因：点名相机
                const QString strErr = QCoreApplication::translate("quartz::app::AssemblerPositionPort", "停止运行或正在重装，没有触发相机 %1").arg(strCams);
                for (const QVector<int>& vecG : mapCamGroups) {  // 20261031 ZJH 逐个相机的组
                    for (int g : vecG) fnTriggerFail(g, align::PosSnapStatus::Aborted, strErr);  // 20261031 ZJH 撤膛按中止
                }
                break;
            }
            // 20261006 ZJH 锁一直被占（断线重连持锁可达数秒）：按掉线报（BV 3002）
            if (tLock.elapsed() >= std::max(kSliceMs, opts.nLockWaitMs)) {
                // 20261031 ZJH 原因：点名相机与锁等待上限
                const QString strErr = QCoreApplication::translate("quartz::app::AssemblerPositionPort", "相机 %1 的控制锁 %2 ms 内拿不到（正在重连）").arg(strCams).arg(opts.nLockWaitMs);
                for (const QVector<int>& vecG : mapCamGroups) {  // 20261031 ZJH 逐个相机的组
                    for (int g : vecG) fnTriggerFail(g, align::PosSnapStatus::Offline, strErr);  // 20261031 ZJH 撤膛按掉线
                }
                break;
            }
        }
    }
    // 20261006 ZJH 每台相机戳一次（S-RT-09：共用相机同一帧分发给各工位）。20261013 ZJH Q10a-T3：只剩 bSerialTrigger 走这里
    for (auto it = mapCamGroups.cbegin(); opts.bSerialTrigger && it != mapCamGroups.cend(); ++it) {
        const QString& strCam = it.key();   // 20261006 ZJH 相机
        QElapsedTimer tLock;                // 20261006 ZJH 控制锁等了多久
        tLock.start();                      // 20261031 ZJH 开始计锁等待
        bool bFired = false;                                       // 20261006 ZJH 戳出去了
        align::PosSnapStatus eFail = align::PosSnapStatus::NotReady;   // 20261006 ZJH 戳不出去时的结局
        QString strTrigErr;                                        // 20261006 ZJH 原因
        // 20261006 ZJH 控制锁 ≤50 ms 一片地试（S-RT-02），锁忙之外的失败不重试
        while (true) {
            bool bBusy = false;   // 20261006 ZJH 这次失败是不是锁忙
            const qint64 nTrigUs = foundation::nowUs();   // 20261013 ZJH Q10a-T3 戳之前那一刻（串行老路也记，基准程序比对偏差）
            // 20261031 ZJH 锁里戳这台相机，锁忙时 bBusy 置真
            if (pAsm->triggerCamera(strCam, kSliceMs, &strTrigErr, &bBusy)) {
                bFired = true;   // 20261006 ZJH 戳出去了
                for (int g : it.value()) vecGroups[g].nTrigUs = nTrigUs;  // 20261031 ZJH 这台相机的组都记被戳时刻
                break;
            }
            // 20261006 ZJH 不是锁忙（预览、没在取流、相机拒绝）：试也白试，按没在采集报（BV 3000）
            if (!bBusy) {
                eFail = align::PosSnapStatus::NotReady;  // 20261031 ZJH 按没在采集报
                break;
            }
            // 20261006 ZJH 停止运行 / 正在关门：不再等锁
            if (bStop.load() || m_bClosing.load()) {
                eFail = align::PosSnapStatus::Aborted;  // 20261031 ZJH 按中止报
                // 20261031 ZJH 原因：点名相机
                strTrigErr = QCoreApplication::translate("quartz::app::AssemblerPositionPort", "停止运行或正在重装，没有触发相机 %1").arg(strCam);
                break;
            }
            // 20261006 ZJH 锁一直被占（断线重连持锁可达数秒）：按掉线报（BV 3002）
            if (tLock.elapsed() >= std::max(kSliceMs, opts.nLockWaitMs)) {
                eFail = align::PosSnapStatus::Offline;  // 20261031 ZJH 按掉线报
                // 20261031 ZJH 原因：点名相机与锁等待上限
                strTrigErr = QCoreApplication::translate("quartz::app::AssemblerPositionPort", "相机 %1 的控制锁 %2 ms 内拿不到（正在重连）").arg(strCam).arg(opts.nLockWaitMs);
                break;
            }
        }
        // 20261006 ZJH 没戳出去：这台相机的组全部撤膛
        if (!bFired) {
            for (int g : it.value()) {  // 20261031 ZJH 这台相机的每个组
                fnTriggerFail(g, eFail, strTrigErr);  // 20261031 ZJH 撤膛并按失败原因报
            }
        }
    }
    // 20261013 ZJH Q10a-T4（裁定 Q10a-R2 / R3）：硬触发同步——全部上膛之后，每根同步线打一个脉冲；被戳时刻 = 打脉冲之前那一刻。
    // 失败（设备没开、线号越界、替身拒绝）：这根线上的组全部撤膛、按没在采集报，点名设备与线号
    // 20261014 ZJH Q10a 评审 A-I2：走 fireSyncLine——控制锁里逐台预检（预览中 / 不在的相机当场按没在采集报，不再等满超时）、锁里打；
    // 锁忙照软触发 ≤50 ms 一片再试、超过锁等待按掉线报。评审 A-S1：线上一个脉冲还没回到低电平就先等它复位（再置位没有上升沿），等的时候看停止
    for (auto it = mapSyncGroups.cbegin(); it != mapSyncGroups.cend(); ++it) {
        const QString strDev = it.key().first;   // 20261014 ZJH 同步设备
        const int nLine = it.key().second;       // 20261014 ZJH 输出线
        QHash<QString, QVector<int>> mapLineCams;   // 20261014 ZJH 这根线这一拍要用的相机 → 组
        for (int g : it.value()) mapLineCams[vecGroups[g].strCamera] << g;  // 20261031 ZJH 按相机归拢这根线上的组
        const QStringList lstLineCams = mapLineCams.keys();                 // 20261031 ZJH 这根线要用的相机
        QElapsedTimer tLock;   // 20261014 ZJH 控制锁等了多久
        tLock.start();         // 20261031 ZJH 开始计锁等待
        // 20261031 ZJH 按片尝试打同步脉冲，直到打出、停止或锁等待超限
        while (true) {
            if (bStop.load() || m_bClosing.load()) {   // 20261013 ZJH 停止 / 关门：不再打
                // 20261031 ZJH 原因：点名设备与输出线
                const QString strErr = QCoreApplication::translate("quartz::app::AssemblerPositionPort", "停止运行或正在重装，没有打同步脉冲（IO 设备 %1 输出 %2）").arg(strDev).arg(nLine);
                for (int g : it.value()) fnTriggerFail(g, align::PosSnapStatus::Aborted, strErr);  // 20261031 ZJH 这根线上的组全部撤膛
                break;
            }
            QVector<SolutionAssembler::CameraFireResult> vecFire;   // 20261014 ZJH 逐台结果
            qint64 nWaitUs = 0;   // 20261014 ZJH 线还要多久才复位
            bool bBusy = false;   // 20261014 ZJH 锁忙
            // 20261031 ZJH 锁里逐台预检并打脉冲，线没复位时交回还要等多久
            if (pAsm->fireSyncLine(strDev, nLine, mapSyncPulseMs.value(it.key(), 5), lstLineCams, kSliceMs, &vecFire, &nWaitUs, &bBusy)) {
                if (nWaitUs > 0) {  // 20261031 ZJH 线还没复位
                    // 20261014 ZJH 线没复位：睡到差 16 ms 再让出 CPU 空转等（Windows 小睡按系统时钟一跳，直接睡会多睡十几毫秒），一片不超过 50 ms
                    const qint64 nUntilUs = foundation::nowUs() + std::min<qint64>(nWaitUs, static_cast<qint64>(kSliceMs) * 1000);
                    while (foundation::nowUs() < nUntilUs && !bStop.load() && !m_bClosing.load()) {  // 20261031 ZJH 没到时限、没停、没关门就接着等
                        if (nUntilUs - foundation::nowUs() > 16000) QThread::msleep(1);              // 20261031 ZJH 离复位还远就睡一毫秒
                        else QThread::yieldCurrentThread();  // 20261031 ZJH 快到了就只让出 CPU
                    }
                    continue;   // 20261014 ZJH 再来（锁等待不算这段）
                }
                for (const SolutionAssembler::CameraFireResult& f : vecFire) {  // 20261031 ZJH 逐台相机的结果
                    for (int g : mapLineCams.value(f.strCamera)) {              // 20261031 ZJH 用这台相机的组
                        if (f.bOk) {  // 20261031 ZJH 这台打出去了
                            vecGroups[g].nTrigUs = f.nTrigUs;   // 20261014 ZJH 打之前那一刻
                        } else {      // 20261031 ZJH 这台没打出去
                            // 20261031 ZJH 原因：点名设备、输出线与这台的错误
                            const QString strErr = QCoreApplication::translate("quartz::app::AssemblerPositionPort", "硬触发同步：IO 设备 %1 的输出 %2 没打出脉冲（%3）").arg(strDev).arg(nLine).arg(f.strErr);
                            fnTriggerFail(g, align::PosSnapStatus::NotReady, strErr);   // 20261014 ZJH 预检没过 / 没打出去：点名设备、线号与原因
                        }
                    }
                }
                break;
            }
            // 20261014 ZJH 锁一直被占（断线重连持锁可达数秒）：按掉线报（BV 3002）
            if (tLock.elapsed() >= std::max(kSliceMs, opts.nLockWaitMs)) {
                // 20261031 ZJH 原因：锁等待超限，点名设备与输出线
                const QString strErr = QCoreApplication::translate("quartz::app::AssemblerPositionPort", "硬触发同步：相机的控制锁 %1 ms 内拿不到（正在重连），没有打同步脉冲（IO 设备 %2 输出 %3）")
                                           .arg(opts.nLockWaitMs).arg(strDev).arg(nLine);
                for (int g : it.value()) fnTriggerFail(g, align::PosSnapStatus::Offline, strErr);  // 20261031 ZJH 这根线上的组全部撤膛按掉线
                break;
            }
        }
    }
    // 20261006 ZJH 文件 / 文件夹来源：节拍器出一帧（FrameClock::tick 在调用线程上同步推帧）
    for (int g : vecClockGroups) {
        const qint64 nTickUs = foundation::nowUs();   // 20261014 ZJH Q10a 评审 A-M1：出帧之前那一刻（文件来源也有出帧时延，不再记成「没拿到帧」）
        // 20261006 ZJH 节拍器拒绝（没在跑）
        if (vecGroups[g].pRunner->fireTrigger()) {
            vecGroups[g].nTrigUs = nTickUs;           // 20261031 ZJH 记下出帧之前那一刻
        } else {  // 20261031 ZJH 节拍器拒绝
            // 20261031 ZJH 原因：图像来源没有出帧
            fnTriggerFail(g, align::PosSnapStatus::NotReady, QCoreApplication::translate("quartz::app::AssemblerPositionPort", "工位「%1」的图像来源没有出帧").arg(vecGroups[g].strStation));
        }
    }
    // ------------------------------------------------------------------ ④b 采集序列（20261014 ZJH Q10c-T3）：执行序列，每张图戳之前给取这张图的组上膛
    // 序列路径下前面一组都没上膛，④ 什么都没戳。执行完按图把被戳时刻记进组；这张图没出帧 / 没戳出去 / 序列没走到 = 这些组失败
    if (bSeq && !mapGroupImage.isEmpty()) {
        seqIn.lstBasicCameras = lstBasicCams;            // 20261014 ZJH 基本相机
        seqIn.nImageTimeoutMs = nTimeoutMs;              // 20261014 ZJH 单张等帧上限 = 这一拍的等帧上限
        int nImages = static_cast<int>(lstBasicCams.size());   // 20261014 ZJH 一共几张
        int nDelayMs = 0;                                // 20261014 ZJH 延时之和
        // 20261031 ZJH 统计序列里的采图张数与延时之和
        for (const vision::AcqLane& lane : seqIn.seq.vecLanes) {
            for (const vision::AcqAction& a : lane.vecActions) {  // 20261031 ZJH 逐个动作
                if (a.eType == vision::AcqActionType::AcquireImage) ++nImages;  // 20261031 ZJH 采图动作计一张
                if (a.eType == vision::AcqActionType::Delay) nDelayMs += a.nDelayMs;  // 20261031 ZJH 延时动作累加
            }
        }
        // 20261014 ZJH 整次截止：延时之和 + 每张一个等帧上限 + 一个控制锁等待（通道并行时这是宽的上界）
        seqIn.nTotalTimeoutMs = nDelayMs + nTimeoutMs * std::max(1, nImages) + std::max(kSliceMs, opts.nLockWaitMs);
        seqIn.fnHalt = [this] { return m_bClosing.load(); };   // 20261014 ZJH 正在关门 = 收场
        // 20261014 ZJH 每张图戳之前：给取这张图（这台相机、这个图像名）的组上膛 + 顺带上膛；上膛失败的组各自记失败，相机照戳（同相机别的组还要这一帧）
        // 20261014 ZJH 评审 A-I1：撤膛（fnTriggerFail）会改端口共享的 setCut，通道线程上调它要进锁（几台相机的通道同时跑）
        const auto fnFailLocked = [&](int g, align::PosSnapStatus e, const QString& s) {
            QMutexLocker lock(&mutexArm);   // 20261014 ZJH 与上膛记账同一把锁（fnTriggerFail 自己不拿它）
            fnTriggerFail(g, e, s);   // 20261014 ZJH 撤膛、记失败
        };
        // 20261014 ZJH 评审 A-I1：同一台相机拍下一张之前，等前一张上膛的组（含顺带上膛的记录工位）都认领到帧——帧进了工位队列不等于被认领，
        // 工位线程一落后（应用待改参数、还在发布上一轮），前一张会被队列过期或挤掉、它认领到后一张图且照常报成功。最多等一个等帧上限、片间看停止与关门；
        // 等不到就撤它的膛并点名（不让它拿到下一张图）
        const auto fnSettlePrevious = [&](const QString& strCam, const QString& strImage) {
            const qint64 nUntilUs = foundation::nowUs() + static_cast<qint64>(nTimeoutMs) * 1000;   // 20261014 ZJH 最多等到这一刻
            for (auto it = mapGroupImage.cbegin(); it != mapGroupImage.cend(); ++it) {   // 20261014 ZJH 逐个组（组下标 → 图像名）
                Group& grp = vecGroups[it.key()];   // 20261014 ZJH 这台相机前面几张图的组（上膛了、没失败）
                if (grp.strCamera != strCam || it.value() == strImage || !grp.bArmed || grp.bFailed) continue;   // 20261014 ZJH 别的相机 / 就是这张 / 没上膛 / 已失败：不用等
                const auto fnPending = [&grp]() {   // 20261014 ZJH 它或它顺带上膛的工位还在等帧
                    if (grp.pRunner->requestAwaitingFrame(grp.req.nReqId)) return true;   // 20261014 ZJH 位置工位还在等帧
                    for (const auto& side : grp.vecSide) {   // 20261014 ZJH 顺带上膛的记录工位
                        if (side.first->requestAwaitingFrame(side.second)) return true;   // 20261014 ZJH 还在等帧
                    }
                    return false;   // 20261014 ZJH 都认领了
                };
                int nSpin = 0;   // 20261014 ZJH 先让出 CPU 转几百次（认领通常在帧到之后几十微秒内），再一毫秒一看
                while (fnPending() && foundation::nowUs() < nUntilUs && !bStop.load() && !m_bClosing.load()) {   // 20261014 ZJH 没认领、没到时限、没停、没关门：接着等
                    if (++nSpin < 500) QThread::yieldCurrentThread();   // 20261014 ZJH 前几百次让出 CPU
                    else QThread::msleep(1);   // 20261014 ZJH 之后一毫秒一看
                }
                if (fnPending()) {   // 20261014 ZJH 还没认领：撤膛并点名（停止 / 关门按中止报）
                    const bool bCut = bStop.load() || m_bClosing.load();   // 20261014 ZJH 停止 / 关门
                    fnFailLocked(it.key(), bCut ? align::PosSnapStatus::Aborted : align::PosSnapStatus::Timeout,   // 20261014 ZJH 撤膛：停止 / 关门按中止，否则按超时
                                 QCoreApplication::translate("quartz::app::AssemblerPositionPort", "工位「%1」没来得及取走它那一张（%2），撤掉不让它拿到下一张图")   // 20261014 ZJH 点名工位与图
                                     .arg(grp.strStation, it.value().isEmpty() ? QCoreApplication::translate("quartz::app::AssemblerPositionPort", "基本一张") : it.value()));   // 20261014 ZJH 空图名 = 基本那一张
                }
            }
        };
        // 20261031 ZJH 每张图戳之前：先等前一张认领完，再给取这张图的组上膛
        seqIn.fnBeforeAcquire = [&](const QString& strCam, const QString& strImage, QString*) {
            fnSettlePrevious(strCam, strImage);   // 20261014 ZJH 评审 A-I1：前一张先认领完
            for (auto it = mapGroupImage.cbegin(); it != mapGroupImage.cend(); ++it) {  // 20261031 ZJH 逐个组（组下标到图像名）
                Group& grp = vecGroups[it.key()];   // 20261014 ZJH 组（每台相机的组只在它那条通道的线程上碰）
                if (grp.strCamera != strCam || it.value() != strImage || grp.bFailed || grp.bArmed) continue;  // 20261031 ZJH 不是这台相机这张图、已失败或已上膛：跳过
                fnArmGroup(grp);                    // 20261031 ZJH 给这一组上膛
                fnArmSides(grp);                    // 20261031 ZJH 顺带上膛的记录工位
            }
            return true;  // 20261031 ZJH 照常戳相机
        };
        AssemblerAcqDevices dev(pAsm, opts.nLockWaitMs);   // 20261014 ZJH 此刻的装配器（读锁里有效）
        const AcqRunResult seqRes = m_acqRunner.run(&dev, seqIn, bStop);   // 20261014 ZJH 执行（阻塞到全部通道收尾含回滚）
        if (!seqRes.lstRollbackErrs.isEmpty()) {           // 20261031 ZJH 回滚没回全
            // 20261014 ZJH 评审 B-m3：回滚没回全记错误（相机可能停在序列的参数上）；执行器留着下一次开跑前补写（设备还停在序列的值才补）
            QZ_LOGE(kLogTag, QStringLiteral("采集序列「%1」回滚没回全（下一次开跑前补写）：%2").arg(strSeq, seqRes.lstRollbackErrs.join(QStringLiteral("；"))));   // i18n: skip（日志）
        }
        QHash<QPair<QString, QString>, AcqImageResult> mapImg;   // 20261014 ZJH（相机, 图像名）→ 这张图的结果
        for (const AcqImageResult& img : seqRes.vecImages) {     // 20261031 ZJH 逐张图记结果
            const QPair<QString, QString> key = qMakePair(img.strCamera, img.strImage);  // 20261031 ZJH 键：相机与图像名
            if (!mapImg.contains(key)) mapImg.insert(key, img);  // 20261031 ZJH 同一张图只记第一次
        }
        // 20261031 ZJH 按图把结果落到各组
        for (auto it = mapGroupImage.cbegin(); it != mapGroupImage.cend(); ++it) {
            Group& grp = vecGroups[it.key()];   // 20261014 ZJH 这一组
            if (grp.bFailed) continue;          // 20261014 ZJH 上膛失败的已记
            if (!grp.bArmed) {                  // 20261014 ZJH 序列没走到这张图（别的通道失败 / 被停 / 截止）
                grp.bFailed = true;             // 20261031 ZJH 记失败
                // 20261031 ZJH 停止或关门按中止，否则按端口拒绝
                grp.eFail = (bStop.load() || m_bClosing.load()) ? align::PosSnapStatus::Aborted : align::PosSnapStatus::Rejected;
                // 20261031 ZJH 原因：点名序列、图与整次的原因
                grp.strFailErr = QCoreApplication::translate("quartz::app::AssemblerPositionPort", "采集序列「%1」没拍到这一张（%2）：%3")
                                     .arg(strSeq, it.value().isEmpty() ? QCoreApplication::translate("quartz::app::AssemblerPositionPort", "基本一张") : it.value(), seqRes.strErr);
                continue;
            }
            const AcqImageResult img = mapImg.value(qMakePair(grp.strCamera, it.value()));   // 20261014 ZJH 这张图
            if (img.nTrigUs > 0) grp.nTrigUs = img.nTrigUs;   // 20261014 ZJH 被戳时刻取它那张图的（裁定 Q10c-R12）
            if (!img.bOk && img.bReleased) {    // 20261014 ZJH 评审 A-M3：别的通道失败 / 被停 / 截止连带的——报整次的原因，停止 / 关门按中止
                fnTriggerFail(it.key(), (bStop.load() || m_bClosing.load()) ? align::PosSnapStatus::Aborted : align::PosSnapStatus::Rejected, seqRes.strErr);   // 20261014 ZJH 报整次的原因（真正失败的那条通道）
            } else if (!img.bOk) {              // 20261014 ZJH 这张自己没成：戳了没出帧 = 超时；没戳出去 = 没在采集
                // 20261031 ZJH 戳了没出帧按超时，没戳出去按没在采集
                fnTriggerFail(it.key(), img.nTrigUs > 0 ? align::PosSnapStatus::Timeout : align::PosSnapStatus::NotReady,
                              img.strErr.isEmpty() ? seqRes.strErr : img.strErr);
            }
        }
    }
    // ------------------------------------------------------------------ ⑤ 等回复
    QSet<quint64> setWait;   // 20261006 ZJH 要等的请求号（上膛了且没被撤）
    for (const Group& grp : vecGroups) {  // 20261031 ZJH 逐个组
        if (grp.bArmed && !grp.bFailed) {  // 20261031 ZJH 上膛了且没被撤
            setWait.insert(grp.req.nReqId);  // 20261031 ZJH 要等它的回复
        }
    }
    const qint64 nDeadlineUs = foundation::nowUs() + static_cast<qint64>(nTimeoutMs + std::max(0, opts.nRunGraceMs)) * 1000;   // 20261006 ZJH 总截止
    std::optional<align::PosSnapStatus> optCut;   // 20261006 ZJH 被截断的原因（空 = 全部等到了）
    QString strCut;                               // 20261006 ZJH 截断说明
    // 20261031 ZJH 等全部回复，直到齐了、停止、关门或总截止
    while (!setWait.isEmpty()) {
        bool bAll = true;   // 20261006 ZJH 都回了
        {
            QMutexLocker lock(&pWaiter->mutex);   // 20261006 ZJH 看回复表
            // 20261006 ZJH 有没回的
            for (quint64 nId : setWait) {
                if (!pWaiter->replies.contains(nId)) {  // 20261031 ZJH 这一个还没回
                    bAll = false;                       // 20261031 ZJH 没齐
                }
            }
            // 20261006 ZJH 没齐：睡一片（回复一到就被唤醒）
            if (!bAll) {
                pWaiter->cond.wait(&pWaiter->mutex, static_cast<unsigned long>(kSliceMs));  // 20261031 ZJH 等一片，回复一到就被唤醒
                bAll = true;   // 20261006 ZJH 醒来再数一遍
                for (quint64 nId : setWait) {  // 20261031 ZJH 逐个要等的请求号
                    if (!pWaiter->replies.contains(nId)) {  // 20261031 ZJH 这一个还没回
                        bAll = false;                       // 20261031 ZJH 没齐
                    }
                }
            }
        }
        // 20261006 ZJH 齐了
        if (bAll) {
            foundation::LatencyProbe::markShot(foundation::LatencyProbe::Stage::PortAllIn);   // 20261014 ZJH Q12a-T1：端口看到全部回复（交接 3 的终点）
            break;
        }
        // 20261006 ZJH 停止运行（S-RT-02 / S-MV-06）：不等了
        if (bStop.load()) {
            optCut = align::PosSnapStatus::Aborted;  // 20261031 ZJH 截断原因：中止
            strCut = QCoreApplication::translate("quartz::app::AssemblerPositionPort", "停止运行，取图中止");  // 20261031 ZJH 说明：停止运行
            break;
        }
        // 20261006 ZJH 正在拆工位：不等了（关门的一方在等本线程出门）
        if (m_bClosing.load()) {
            optCut = align::PosSnapStatus::Aborted;  // 20261031 ZJH 截断原因：中止
            strCut = QCoreApplication::translate("quartz::app::AssemblerPositionPort", "位置工位正在重装，取图中止");  // 20261031 ZJH 说明：正在重装
            break;
        }
        // 20261006 ZJH 过了总截止还没回（工位回复丢了，或流程跑得比余量还久）
        if (foundation::nowUs() > nDeadlineUs) {
            optCut = align::PosSnapStatus::Timeout;  // 20261031 ZJH 截断原因：超时
            // 20261031 ZJH 说明：等了多久仍没有回复
            strCut = QCoreApplication::translate("quartz::app::AssemblerPositionPort", "等 %1 ms 仍没有回复").arg(nTimeoutMs + std::max(0, opts.nRunGraceMs));
            break;
        }
    }
    // 20261006 ZJH 被截断：没回的逐个中止（等帧中的当场回 Aborted；跑流程的置中止标志，晚到的回复落进等待状态没人看）
    if (optCut.has_value()) {
        for (const Group& grp : vecGroups) {      // 20261031 ZJH 逐个组
            const quint64 nId = grp.req.nReqId;   // 20261006 ZJH 请求号
            bool bReplied = true;                 // 20261006 ZJH 回过没有
            {
                QMutexLocker lock(&pWaiter->mutex);  // 20261031 ZJH 看回复表要加锁
                bReplied = pWaiter->replies.contains(nId);  // 20261031 ZJH 这个请求回过没有
            }
            // 20261006 ZJH 还在等的才中止
            if (setWait.contains(nId) && !bReplied) {
                grp.pRunner->abortRequest(nId);   // 20261006 ZJH 中止（读锁里，工位对象活着）
                setCut.insert(nId);               // 20261006 ZJH 结局按截断原因报
                m_nAborted.fetch_add(1);          // 20261006 ZJH 诊断计数
                // 20261011 ZJH Q2a-T10 主工位没回 = 帧可能没到：顺带的也撤（等帧中的当场回中止、不发布；已在跑的被中止，记录里标中止）
                for (const auto& side : grp.vecSide) side.first->abortRequest(side.second);
            }
        }
    }
    {
        QMutexLocker lock(&m_mutexInflight);   // 20261006 ZJH 注销这一遍的全部请求号（之后 close 不会再碰它们）
        for (const Group& grp : vecGroups) {   // 20261031 ZJH 逐个组
            if (grp.req.nReqId != 0) {         // 20261031 ZJH 发出过请求
                m_mapInflight.remove(grp.req.nReqId);  // 20261031 ZJH 从在途表里去掉
            }
        }
    }
    QHash<quint64, Waiter::Reply> mapReplies;   // 20261006 ZJH 此刻的回复表（拷出来锁外用）
    {
        QMutexLocker lock(&pWaiter->mutex);     // 20261031 ZJH 拷回复表要加锁
        mapReplies = pWaiter->replies;          // 20261031 ZJH 拷出来锁外用
    }
    // ------------------------------------------------------------------ ⑥ 映射结果
    bool bAllFrames = vecFailedIdx.isEmpty();   // 20261006 ZJH 每个位置都拿到帧（预检失败的已经不算）
    const QHash<QString, QStringList> mapMarkNodes = stationMarkNodes();   // 20261007 ZJH P2-4b 评审 M1：工位登记的定位节点（拷一份锁外用；节点没报图幅时看旋转）
    // 20261031 ZJH 逐个组把回复映射成各位置的结果
    for (const Group& grp : vecGroups) {
        const quint64 nId = grp.req.nReqId;   // 20261006 ZJH 请求号
        for (int i : grp.vecIdx) {                     // 20261031 ZJH 这一组覆盖的每个请求位置
            align::PosResult& res = (*pOut)[i];        // 20261006 ZJH 结果
            const align::PosRequest& rq = vecReq[i];   // 20261006 ZJH 请求
            res.nTrigUs = grp.nTrigUs;                 // 20261014 ZJH Q10a 评审 B-I5：失败也带被戳时刻（戳了没出帧的位置看得见；没戳 = 0）
            // 20261006 ZJH 预检 / 上膛 / 触发失败
            if (grp.bFailed) {
                fnFail(i, grp.eFail, grp.strFailErr);  // 20261031 ZJH 按记下的失败原因报
                bAllFrames = false;                    // 20261031 ZJH 这一遍有位置没拿到帧
                continue;
            }
            // 20261006 ZJH 被本端口截断（停止 / 关门 / 总截止）
            if (setCut.contains(nId) || !mapReplies.contains(nId)) {
                fnFail(i, optCut.value_or(align::PosSnapStatus::Aborted), strCut);  // 20261031 ZJH 按截断原因报，没截断按中止
                bAllFrames = false;  // 20261031 ZJH 这一遍有位置没拿到帧
                continue;
            }
            const Waiter::Reply& rep = mapReplies.value(nId);   // 20261006 ZJH 工位的回复
            // 20261006 ZJH 按工位的结局分（enum class 全覆盖、不写 default）
            switch (rep.outcome) {
                case vision::RunOutcome::Done:                  // 20261031 ZJH 跑完了
                    break;   // 20261006 ZJH 跑完了：下面映射标量
                case vision::RunOutcome::Timeout:               // 20261031 ZJH 等帧超时
                    fnFail(i, align::PosSnapStatus::Timeout, rep.strErr);   // 20261006 ZJH 等帧超时（BV 3001）
                    bAllFrames = false;  // 20261031 ZJH 这一遍有位置没拿到帧
                    continue;
                case vision::RunOutcome::Aborted:  // 20261031 ZJH 工位停了或被取消
                    fnFail(i, align::PosSnapStatus::Aborted, rep.strErr);   // 20261006 ZJH 工位停了 / 被取消
                    bAllFrames = false;            // 20261031 ZJH 这一遍有位置没拿到帧
                    continue;
                case vision::RunOutcome::Rejected:  // 20261031 ZJH 临时参数应用不上
                    fnFail(i, align::PosSnapStatus::Rejected, rep.strErr);  // 20261006 ZJH 临时参数应用不上
                    bAllFrames = false;             // 20261031 ZJH 这一遍有位置没拿到帧
                    continue;
            }
            res = align::PosResult();                  // 20261006 ZJH 从干净的结果起
            res.nPosition = rq.nPosition;              // 20261006 ZJH 回显位置号
            res.eSnap = align::PosSnapStatus::Ok;      // 20261006 ZJH 拿到帧、跑完了
            res.nFrameTsUs = rep.nFrameTsUs;           // 20261006 ZJH 帧时刻
            res.nTrigUs = grp.nTrigUs;                 // 20261013 ZJH Q10a-T3 被戳的时刻（出帧时延 = 帧时刻 − 它）
            res.nImageWidth = rep.nWidth;              // 20261006 ZJH 图像宽
            res.nImageHeight = rep.nHeight;            // 20261006 ZJH 图像高
            // 20261012 ZJH Q6 评审 A-I3：额外回传节点的标量原样带回（定位成没成都带：拟合工具不一定跟着 Mark）
            for (const QString& strX : rq.lstExtraCapture) {
                const QString strPrefix = strX + QLatin1Char('.');   // 20261012 ZJH 「节点.」开头的键
                for (auto itS = rep.scalars.cbegin(); itS != rep.scalars.cend(); ++itS) {  // 20261031 ZJH 逐个回传的标量
                    // 20261031 ZJH 以「节点.」开头且有值就带回第一个值
                    if (itS.key().startsWith(strPrefix) && !itS.value().isEmpty()) res.mapScalars.insert(itS.key(), itS.value().first());
                }
            }
            // 20261007 ZJH P2-4b 定位节点报了变换后的图幅（BV 粗定位节点做完位置的取图变换后的宽高）：用它——BV 交给对位库的是变换后的图幅
            //（B:35186-35192），90° / 270° 与相机原图宽高互换；没报（别的节点类型、或这一拍没取到图）按帧的宽高
            {
                // 20261031 ZJH 节点报的宽（键名关掉时为空）
                const QVariantList lstW = opts.keys.strImageWidth.isEmpty() ? QVariantList()
                                                                            : rep.scalars.value(abi::ResultTable::keyOf(rq.strMarkNode, opts.keys.strImageWidth));   // 20261007 ZJH 节点报的宽
                // 20261031 ZJH 节点报的高（键名关掉时为空）
                const QVariantList lstH = opts.keys.strImageHeight.isEmpty() ? QVariantList()
                                                                             : rep.scalars.value(abi::ResultTable::keyOf(rq.strMarkNode, opts.keys.strImageHeight));   // 20261007 ZJH 节点报的高
                const int nNodeW = lstW.isEmpty() ? 0 : lstW.first().toInt();   // 20261007 ZJH 没报 = 0
                const int nNodeH = lstH.isEmpty() ? 0 : lstH.first().toInt();   // 20261007 ZJH 没报 = 0
                // 20261007 ZJH 两个都报了才用
                if (nNodeW > 0 && nNodeH > 0) {
                    res.nImageWidth = nNodeW;                                    // 20261007 ZJH 变换后的宽
                    res.nImageHeight = nNodeH;                                   // 20261007 ZJH 变换后的高
                } else if (res.nImageWidth > 0 && res.nImageHeight > 0) {        // 20261031 ZJH 节点没报但帧有宽高
                    // 20261007 ZJH P2-4b 评审 M1：节点没报（键名关掉、别的节点类型、节点读不出图幅）——帧的宽高是相机原图的，按定位节点的旋转参数
                    // 互换后再用、再记缓存（与 imageSize() 没拍过时同一规则：先看这一拍请求的节点，再看工位登记的定位节点）。
                    // 修前直接拿原图宽高：90° / 270° 的位置把未互换的图幅交给引擎（FCNT 十字、FTGG / FOBG 越界检查、手动选点都跟着错）
                    QStringList lstMarks{rq.strMarkNode};                        // 20261007 ZJH 先看请求的节点
                    lstMarks += mapMarkNodes.value(grp.strStation);              // 20261007 ZJH 再看工位登记的
                    if (quarterTurned(grp.pRunner->def(), lstMarks, opts.keys.strParamRotation)) {  // 20261031 ZJH 定位节点转了 90° 或 270°
                        std::swap(res.nImageWidth, res.nImageHeight);           // 20261007 ZJH 宽高互换
                    }
                }
            }
            // 20261006 ZJH 宽高读到了：记进缓存（imageSize 用）。20261007 ZJH P2-4b 记的是上面定下的（节点报的变换后图幅优先）
            if (res.nImageWidth > 0 && res.nImageHeight > 0) {
                QMutexLocker lock(&m_mutexSize);  // 20261031 ZJH 改缓存要加锁
                m_mapSize.insert(grp.strStation, QSize(res.nImageWidth, res.nImageHeight));  // 20261031 ZJH 记下这个工位的图幅
            }
            // 20261006 ZJH 丢帧遍只要「拿到帧」这一件事
            if (!bKeepResult) {
                continue;
            }
            const QString& strNode = rq.strMarkNode;   // 20261006 ZJH 定位节点
            // 20261006 ZJH 取一个数值输出：键名空 / 缺 / 不是有限数都算没有
            const auto fnNum = [&rep, &strNode](const QString& strField, double* pValue) {
                if (strField.isEmpty()) {              // 20261031 ZJH 键名空
                    return false;   // 20261006 ZJH 不用这一项
                }
                const QVariantList lst = rep.scalars.value(abi::ResultTable::keyOf(strNode, strField));   // 20261006 ZJH 「节点.字段」
                if (lst.isEmpty()) {  // 20261031 ZJH 没有这个输出
                    return false;   // 20261006 ZJH 节点没写
                }
                bool bNum = false;                                 // 20261006 ZJH 能不能转成数
                const double dValue = lst.first().toDouble(&bNum);  // 20261006 ZJH 取第一个元素（单值输出）
                if (!bNum || !std::isfinite(dValue)) {             // 20261031 ZJH 不是数或不是有限数
                    return false;   // 20261006 ZJH 不是有限数
                }
                *pValue = dValue;   // 20261006 ZJH 写出
                return true;        // 20261006 ZJH 有
            };
            const bool bRan = rep.mapStatus.contains(strNode);                       // 20261006 ZJH 定位节点这一轮跑了
            const abi::ToolStatus eStatus = rep.mapStatus.value(strNode, abi::ToolStatus::Skipped);   // 20261006 ZJH 它的状态
            double dX = 0.0;   // 20261006 ZJH 主点 x
            double dY = 0.0;   // 20261006 ZJH 主点 y
            // 20261102 ZJH 第 3 刀 P1（U2 删 BV）：Mark 换成形状匹配——它出 row / col（没有 x / y）、角度按 HALCON 逆时针为正；
            // 换成端口的口径：x = 列、y = 行、角度取反成对位库正向（θ = −φ，同原来 BV 粗定位交出来的）。别的节点类型照键名表读
            const vision::FlowNode* pMarkDef = grp.pRunner->def().flow.node(strNode);   // 20261102 ZJH 这个定位节点的定义
            const bool bShape = pMarkDef != nullptr && pMarkDef->strType == QLatin1String(vision::kShapeMatchType);   // 20261102 ZJH 是形状匹配
            const bool bHasX = fnNum(bShape ? QStringLiteral("col") : opts.keys.strX, &dX);   // 20261006 ZJH 有 x（20261102 ZJH 形状匹配读列）
            const bool bHasY = fnNum(bShape ? QStringLiteral("row") : opts.keys.strY, &dY);   // 20261006 ZJH 有 y（20261102 ZJH 形状匹配读行）
            double dErrNo = 0.0;                             // 20261006 ZJH BV 错误号
            const bool bHasErr = fnNum(opts.keys.strErr, &dErrNo);   // 20261006 ZJH 有错误号输出
            double dNodeOk = 1.0;                            // 20261006 ZJH 节点自己的判定
            const bool bHasOk = fnNum(opts.keys.strOk, &dNodeOk);    // 20261006 ZJH 有判定输出
            // 20261006 ZJH 定位成功 = 节点跑了且状态 Ok、给了主点、错误号为 0（没有这一项不看）、自己判定为真（没有这一项不看）
            res.bOk = bRan && eStatus == abi::ToolStatus::Ok && bHasX && bHasY && (!bHasErr || dErrNo == 0.0) && (!bHasOk || dNodeOk != 0.0);
            // 20261006 ZJH 辅助点 0..3（失败时也带：BV 带回末模板的辅助点，S-SNP-06）。评审 F1：原来只映射 aux0，aux1..3 恒 (0,0)，
            // 2v2 方式 7/8 的重构因此算错或静默退化——四个都按键名取，x / y 都给了才算有这个点；角度没给按 0
            for (int k = 0; k < static_cast<int>(res.arrAux.size()); ++k) {
                double dAx = 0.0;   // 20261006 ZJH 辅助点 x
                double dAy = 0.0;   // 20261006 ZJH 辅助点 y
                // 20261006 ZJH x / y 都有才写（只有一半按没有：不拿半个点去重构）
                if (fnNum(opts.keys.auxX(k), &dAx) && fnNum(opts.keys.auxY(k), &dAy)) {
                    double dAa = 0.0;                                   // 20261006 ZJH 辅助点角度
                    if (!fnNum(opts.keys.auxAngle(k), &dAa)) dAa = 0.0;  // 20261006 ZJH 没给按 0
                    res.arrAux[static_cast<std::size_t>(k)] = align::PosAux{dAx, dAy, dAa};   // 20261006 ZJH 写这个辅助点
                }
            }
            double dCand = 0.0;   // 20261006 ZJH 成功的模板号
            // 20261031 ZJH 成功的模板号：节点给了就钳进槽数范围，没给按区间起点
            res.nCandidate = fnNum(opts.keys.strCandidate, &dCand) ? std::clamp(static_cast<int>(std::lround(dCand)), 0, align::kPosCandidateSlots - 1)
                                                                   : rq.nCandStart;   // 20261006 ZJH 节点没给：按区间起点（失败时引擎本来也改记起点）
            // 20261006 ZJH P1-7 节点的 BV 错误号原样带回（未训练 −2 / −12 / −22 = 这个品种在这个位置没有可用模板，引擎按定位工具无效记码）。
            // 先在 double 上判范围再转整数（MSVC llround 超范围返回 0 的坑）
            res.nToolErr = (bHasErr && std::fabs(dErrNo) < 1e6) ? static_cast<int>(std::lround(dErrNo)) : 0;
            // 20261007 ZJH P2-4a 运行期兜底：定位成功、请求要辅助点，节点又报了这一拍实际写了哪些（auxMask）而要的没写——
            // 这个位置按「端口拒绝」报（与发请求前「节点类型不声明」同口径，引擎记 3003），不拿没写的 (0,0) 去重构
            double dAuxMask = 0.0;   // 20261007 ZJH 节点报的辅助点掩码
            if (res.bOk && rq.nAuxMask != 0 && fnNum(opts.keys.strAuxMask, &dAuxMask) && std::fabs(dAuxMask) < 1e6) {   // 20261007 ZJH 成功、要辅助点、节点报了掩码
                const int nHave = static_cast<int>(std::lround(dAuxMask));   // 20261007 ZJH 实际写了的（先在 double 上判范围再转整数）
                // 20261007 ZJH 要的没写全：拒
                if ((rq.nAuxMask & ~nHave) != 0) {
                    res.bOk = false;                                // 20261007 ZJH 不算定位成功
                    res.eSnap = align::PosSnapStatus::Rejected;     // 20261007 ZJH 端口拒绝
                    res.strErr = QCoreApplication::translate("quartz::app::AssemblerPositionPort",   // 20261007 ZJH 原因（点名位置、节点、只出与要的）
                                                             "位置 %1 的定位节点「%2」这一拍只出了辅助点 %3，对位方式要 %4（品种模板的工具类型 / 输出模式出不了）")
                                     .arg(rq.nPosition).arg(strNode)
                                     .arg(nHave == 0 ? QCoreApplication::translate("quartz::app::AssemblerPositionPort", "（无）") : align::alignAuxMaskText(nHave))
                                     .arg(align::alignAuxMaskText(rq.nAuxMask));
                    bAllFrames = false;                             // 20261007 ZJH 这一遍按失败收场（引擎按端口拒绝归类）
                    continue;                                       // 20261007 ZJH 不再写主点
                }
            }
            // 20261006 ZJH 成功：主点、角度、分数
            if (res.bOk) {
                res.dX = dX;   // 20261006 ZJH 主点 x
                res.dY = dY;   // 20261006 ZJH 主点 y
                double dValue = 0.0;   // 20261006 ZJH 临时
                res.dAngleDeg = fnNum(alignAngleKeyFor(rq, opts.keys), &dValue) ? dValue : 0.0;   // 20261006 ZJH 角度（没给按 0；20261027 ZJH A2-a2b 键按请求）
                if (bShape && rq.strAngleKey.isEmpty()) res.dAngleDeg = -res.dAngleDeg;   // 20261102 ZJH 形状匹配的角度（HALCON 逆时针为正）取反成对位库正向
                res.dScore = fnNum(opts.keys.strScore, &dValue) ? dValue : 0.0;      // 20261006 ZJH 分数（没给按 0）
                // 20261011 ZJH Q2a-T9 定位成了：再核要核判定的节点（装配的影响回复卡槽）。跑了且判 NG（状态不是 Ok，或自己的 ok 为假）→
                // 这个位置按失败报、点名第一个；跳过的（阶段门关着）与没跑到的（不在报告里）不算。主点照留（定位本身是成的）
                for (const QString& strV : rq.lstVerdictNodes) {
                    if (!rep.mapStatus.contains(strV)) continue;                      // 20261011 ZJH 没跑到
                    const abi::ToolStatus eV = rep.mapStatus.value(strV);             // 20261011 ZJH 它的状态
                    if (eV == abi::ToolStatus::Skipped) continue;                     // 20261011 ZJH 门关着：跳过的不算
                    const QVariantList lstOk = rep.scalars.value(abi::ResultTable::keyOf(strV, QLatin1String(abi::kFieldOk)));   // 20261011 ZJH 自己的判定
                    const bool bVerdictOk = eV == abi::ToolStatus::Ok && (lstOk.isEmpty() || lstOk.first().toBool());          // 20261011 ZJH 没写 ok 按过
                    if (bVerdictOk) continue;  // 20261031 ZJH 判过了就看下一个
                    res.bOk = false;                                                   // 20261011 ZJH 这个位置失败
                    res.strNgNode = strV;                                              // 20261011 ZJH 点名
                    const QString strNodeErr = rep.mapNodeErr.value(strV);             // 20261011 ZJH 节点自己写的原因
                    // 20261031 ZJH 原因：点名卡槽，节点写了原因就接在后面
                    res.strErr = QCoreApplication::translate("quartz::app::AssemblerPositionPort", "卡槽「%1」判 NG").arg(strV)
                                 + (strNodeErr.isEmpty() ? QString() : QCoreApplication::translate("quartz::app::AssemblerPositionPort", "：") + strNodeErr);
                    break;                                                             // 20261011 ZJH 第一个就够
                }
            } else if (bHasErr && dErrNo != 0.0) {  // 20261031 ZJH 没找到而节点报了 BV 错误号
                res.strErr = QStringLiteral("Err:%1").arg(static_cast<int>(std::lround(dErrNo)));   // 20261006 ZJH BV 原样的错误文本（S-TL：「Err:%d」）  // i18n: skip
            } else if (!bRan) {  // 20261031 ZJH 节点这一轮没跑
                res.strErr = QCoreApplication::translate("quartz::app::AssemblerPositionPort", "定位节点「%1」这一轮没有运行（被中止或上游失败）").arg(strNode);   // 20261006 ZJH 节点没跑到
            } else if (!rep.mapNodeErr.value(strNode).isEmpty()) {  // 20261031 ZJH 节点自己写了原因
                res.strErr = rep.mapNodeErr.value(strNode);   // 20261006 ZJH 节点自己写的原因
            } else {  // 20261031 ZJH 别的情况
                res.strErr = QCoreApplication::translate("quartz::app::AssemblerPositionPort", "定位节点「%1」没有找到 Mark").arg(strNode);   // 20261006 ZJH 兜底说明
            }
        }
    }
    // 20261006 ZJH 有位置没拿到帧：拼一句说明（点名第一个）
    if (!bAllFrames && pErr != nullptr) {
        for (int i : vecIdx) {                        // 20261031 ZJH 逐个这一遍请求的位置，找第一个没拿到帧的
            const align::PosResult& r = (*pOut)[i];   // 20261006 ZJH 结果
            if (r.eSnap != align::PosSnapStatus::Ok) {  // 20261031 ZJH 这个位置没拿到帧
                // 20261031 ZJH 点名位置与原因
                *pErr = QCoreApplication::translate("quartz::app::AssemblerPositionPort", "位置 %1：%2").arg(r.nPosition).arg(r.strErr);
                break;
            }
        }
    }
    foundation::LatencyProbe::markShot(foundation::LatencyProbe::Stage::PortMapped);   // 20261014 ZJH Q12a-T1 延迟探针：映射完结果、返回之前
    return bAllFrames;   // 20261006 ZJH 真 ⇔ 这一遍每个位置都拿到帧
}

// 20261031 ZJH 问定位节点的品种模板里有没有这个品种，不知道时不拦
bool AssemblerPositionPort::hasProductTemplate(const QString& strStation, const QString& strMarkNode, int nProduct, const std::atomic<bool>& bStop,
                                               QString* pErr) {
    // 20261006 ZJH 不指定品种：不问（节点用顶层模板）
    if (nProduct < 0) {
        return true;  // 20261031 ZJH 不问
    }
    const AlignPortOptions opts = options();   // 20261006 ZJH 键名
    // 20261006 ZJH 键名关掉了：不知道，不拦
    if (opts.keys.strParamProducts.isEmpty()) {
        return true;  // 20261031 ZJH 不拦
    }
    const qint64 nDeadlineUs = foundation::nowUs() + static_cast<qint64>(kSliceMs) * 4 * 1000;   // 20261006 ZJH 最多等 200 ms 进门（同 isReady）
    // 20261006 ZJH 进不了门（正在重装、停止运行、端口作废）：不知道，不拦——真拍照时端口会按门关着报
    if (!enterGate(bStop, nDeadlineUs)) {
        return true;     // 20261031 ZJH 不拦
    }
    bool bHave = true;   // 20261006 ZJH 结论（缺省：有 / 不知道）
    QString strWhy;      // 20261006 ZJH 没有的原因
    // 20261006 ZJH 门开着才看工位定义
    if (m_bOpen && m_pAssembler != nullptr && !m_bClosing.load()) {
        vision::StationRunner* pRunner = m_pAssembler->runner(strStation);   // 20261006 ZJH 工位（读锁里有效）
        const vision::FlowNode* pNode = (pRunner != nullptr && !strMarkNode.isEmpty()) ? pRunner->def().flow.node(strMarkNode) : nullptr;   // 20261006 ZJH 定位节点
        // 20261006 ZJH 节点在、类型声明了品种模板参数：看它的值（隐藏参数，只有导入会改，改了就重装——工位定义里的就是生效值）
        if (pNode != nullptr && nodeDeclaresParam(m_pAssembler, pNode->strType, opts.keys.strParamProducts)) {
            const QString strText = pNode->params.value(opts.keys.strParamProducts).toString().trimmed();   // 20261006 ZJH 品种模板原文
            // 20261006 ZJH 空 = 不分品种：各品种都用顶层模板
            if (!strText.isEmpty()) {
                const QJsonDocument doc = QJsonDocument::fromJson(strText.toUtf8());   // 20261006 ZJH 解析（不缓存；当前引擎无调用方，FCLB 照 BV 不预查）
                // 20261006 ZJH 是对象且没有这个品种的键：确定没有（写坏了的文本节点自己会拒收，这里不判）
                if (doc.isObject() && !doc.object().contains(QString::number(nProduct))) {
                    bHave = false;  // 20261031 ZJH 没有这个品种
                    // 20261031 ZJH 原因：点名节点与品种（从 1 起）
                    strWhy = QCoreApplication::translate("quartz::app::AssemblerPositionPort", "定位节点「%1」的品种模板里没有品种 %2").arg(strMarkNode).arg(nProduct + 1);
                }
            }
        }
    }
    m_gate.unlock();   // 20261006 ZJH 出门
    // 20261006 ZJH 没有：写原因
    if (!bHave) {
        setErr(pErr, strWhy);  // 20261031 ZJH 交出原因
    }
    return bHave;      // 20261006 ZJH 返回结论
}

// 20261031 ZJH 按请求拼出这一拍要下发给定位节点的临时参数，节点不支持就拒
bool AssemblerPositionPort::buildOverrides(const align::PosRequest& req, const QString& strNodeType, QVector<align::PosOverride>* pOut,
                                           QString* pErr) const {
    const AlignPortOptions opts = options();   // 20261006 ZJH 键名
    QSet<QString> setKeys;                     // 20261006 ZJH 定位节点类型声明过的参数键
    // 20261006 ZJH 规格表从装配器的注册表取（注册表自带锁）；读锁里调，装配器在
    if (m_pAssembler != nullptr) {
        for (const abi::ParamSpec& spec : m_pAssembler->registry().paramSpecs(strNodeType)) {  // 20261031 ZJH 收集节点类型声明的参数键
            setKeys.insert(spec.strKey);  // 20261031 ZJH 记下键名
        }
    }
    // 20261006 ZJH 引擎原样带来的额外临时参数：先收（节点、键由 StationRunner 上膛时核）
    for (const align::PosOverride& ov : req.vecOverrides) {
        pOut->push_back(ov);  // 20261031 ZJH 照搬
    }
    const bool bNeedCandidate = (req.nCandStart != 0 || req.nCandEnd != 0);   // 20261006 ZJH 区间不是 [0,0]：要走候补
    // 20261031 ZJH 节点类型声明了候补起点与终点两个键
    const bool bHasCandKeys = !opts.keys.strParamCandStart.isEmpty() && !opts.keys.strParamCandEnd.isEmpty()
                              && setKeys.contains(opts.keys.strParamCandStart) && setKeys.contains(opts.keys.strParamCandEnd);   // 20261006 ZJH 节点支持候补区间
    // 20261006 ZJH 节点支持：区间一律下发（[0,0] 也发，节点自己的参数不能左右这一拍用哪些模板）
    if (bHasCandKeys) {
        pOut->push_back(align::PosOverride{req.strMarkNode, opts.keys.strParamCandStart, req.nCandStart});   // 20261006 ZJH 起点
        pOut->push_back(align::PosOverride{req.strMarkNode, opts.keys.strParamCandEnd, req.nCandEnd});       // 20261006 ZJH 终点
        // 20261006 ZJH 启用位图（节点声明了才发）：位 j = 模板 j 启用，模板 0 恒参与
        if (!opts.keys.strParamCandMask.isEmpty() && setKeys.contains(opts.keys.strParamCandMask)) {
            int nMask = 1;   // 20261006 ZJH 位 0 恒置
            for (int j = 1; j < align::kPosCandidateSlots; ++j) {  // 20261031 ZJH 模板 1 起逐个看启用
                if (req.arrCandEnabled[static_cast<std::size_t>(j)]) {  // 20261031 ZJH 模板 j 启用
                    nMask |= (1 << j);   // 20261006 ZJH 模板 j 启用
                }
            }
            pOut->push_back(align::PosOverride{req.strMarkNode, opts.keys.strParamCandMask, nMask});  // 20261031 ZJH 下发启用位图
        }
    } else if (bNeedCandidate) {  // 20261031 ZJH 节点不支持候补却要走候补
        // 20261006 ZJH 要走候补而节点不支持：拒（静默只用模板 0 会让「候补救回来的件」变成失败，现场查不出原因）
        setErr(pErr, QCoreApplication::translate("quartz::app::AssemblerPositionPort", "定位节点「%1」不支持候补模板（没有参数 %2 / %3），这一拍要搜模板 %4..%5")
                         .arg(req.strMarkNode, opts.keys.strParamCandStart, opts.keys.strParamCandEnd).arg(req.nCandStart).arg(req.nCandEnd));
        return false;  // 20261031 ZJH 拒
    }
    // 20261006 ZJH P1-7 当前品种号（D-102）：节点类型声明了 product 才下发（一律发，含 −1 = 不指定：这一拍用哪套模板只由引擎定，
    // 不受节点自己存着的值左右）；没声明 = 这个节点不分品种（别的算子、手工搭的位置工位），各品种共用它的模板，不拒
    if (!opts.keys.strParamProduct.isEmpty() && setKeys.contains(opts.keys.strParamProduct)) {
        pOut->push_back(align::PosOverride{req.strMarkNode, opts.keys.strParamProduct, req.nProduct});   // 20261006 ZJH 品种
    }
    // 20261006 ZJH 软件 Gamma（S-RT-05：Gamma 只改软件变换）
    if (req.optGamma.has_value()) {
        // 20261006 ZJH 节点不支持：拒（不静默忽略）
        if (opts.keys.strParamGamma.isEmpty() || !setKeys.contains(opts.keys.strParamGamma)) {
            // 20261031 ZJH 交出原因：节点不支持软件 Gamma
            setErr(pErr, QCoreApplication::translate("quartz::app::AssemblerPositionPort", "定位节点「%1」不支持软件 Gamma（没有参数 %2）").arg(req.strMarkNode, opts.keys.strParamGamma));
            return false;  // 20261031 ZJH 拒
        }
        pOut->push_back(align::PosOverride{req.strMarkNode, opts.keys.strParamGamma, req.optGamma.value()});  // 20261031 ZJH 下发软件 Gamma
    }
    return true;   // 20261006 ZJH 全部能下发
}

// 20261031 ZJH 核节点类型是否声明了掩码要的每个辅助点的 x 与 y 输出
bool AssemblerPositionPort::auxOutputsDeclared(const QString& strNodeType, int nAuxMask, const AlignPortKeys& keys, QString* pErr) const {
    QSet<QString> setFields;   // 20261006 ZJH 定位节点类型声明的输出字段名
    // 20261006 ZJH 输出声明从装配器的注册表取（按类型缓存、自带锁）；读锁里调，装配器在
    if (m_pAssembler != nullptr) {
        for (const abi::FieldDesc& fd : m_pAssembler->registry().outputFields(strNodeType)) {  // 20261031 ZJH 逐个输出字段
            setFields.insert(fd.strName);   // 20261006 ZJH 收下字段名
        }
    }
    // 20261006 ZJH 逐个要求的辅助点核 x / y 两个键：键名空（选项里关掉了）或类型没声明都算不出（20261006 ZJH P2-2a 评审 m3：按掩码只核要的几个）
    for (int k = 0; k < kPortAuxCount; ++k) {
        // 20261006 ZJH 这个辅助点不要：跳过
        if ((nAuxMask & (1 << k)) == 0) {
            continue;
        }
        for (const QString& strKey : {keys.auxX(k), keys.auxY(k)}) {  // 20261031 ZJH 这个辅助点的 x 键与 y 键
            // 20261006 ZJH 缺这个键：点名
            if (strKey.isEmpty() || !setFields.contains(strKey)) {
                // 20261031 ZJH 原因：点名辅助点、节点类型与缺的键
                setErr(pErr, QCoreApplication::translate("quartz::app::AssemblerPositionPort",
                                                         "对位方式要辅助点 %1（辅助点重构 / 辅助边 / 权重圆心），节点类型 %2 不输出「%3」")
                                 .arg(align::alignAuxMaskText(nAuxMask), strNodeType, strKey.isEmpty() ? QStringLiteral("-") : strKey));
                return false;   // 20261006 ZJH 不全
            }
        }
    }
    return true;   // 20261006 ZJH 都声明了
}

// 20261031 ZJH 切位置工位相机的曝光与增益，进门后在相机控制锁里写，不进重连副本
bool AssemblerPositionPort::setExposure(const align::PosExposure& exp, const std::atomic<bool>& bStop, QString* pErr) {
    const int nLockWaitMs = options().nLockWaitMs;   // 20261006 ZJH 总等待
    const qint64 nDeadlineUs = foundation::nowUs() + static_cast<qint64>(std::max(kSliceMs, nLockWaitMs)) * 1000;   // 20261006 ZJH 进门截止
    // 20261006 ZJH 进不了门：正在重装、停止运行或端口作废（引擎只报警、不中止指令，04 §3.5；评审 F1：片间看引擎的停止标志）
    if (!enterGate(bStop, nDeadlineUs)) {
        // 20261031 ZJH 交出原因：正在重装
        setErr(pErr, QCoreApplication::translate("quartz::app::AssemblerPositionPort", "位置工位正在重装，没有切曝光"));
        return false;  // 20261031 ZJH 没切
    }
    bool bOk = true;   // 20261006 ZJH 结论
    QString strWhy;    // 20261006 ZJH 失败原因
    // 20261006 ZJH 门关着：不切
    if (!m_bOpen || m_pAssembler == nullptr || m_bClosing.load()) {
        bOk = false;   // 20261031 ZJH 门关着算失败
        // 20261031 ZJH 原因：门关着
        strWhy = QCoreApplication::translate("quartz::app::AssemblerPositionPort", "产线没在运行或位置工位正在重装，没有切曝光");
    } else {           // 20261031 ZJH 门开着
        vision::StationRunner* pRunner = m_pAssembler->runner(exp.strStation);   // 20261006 ZJH 位置工位
        // 20261006 ZJH 工位不在
        if (pRunner == nullptr) {
            bOk = false;  // 20261031 ZJH 工位不在算失败
            // 20261031 ZJH 原因：点名位置与工位
            strWhy = QCoreApplication::translate("quartz::app::AssemblerPositionPort", "位置 %1 的工位「%2」不在本机装配里").arg(exp.nPosition).arg(exp.strStation);
        } else {          // 20261031 ZJH 工位在
            const QString strCam = triggerCameraOf(pRunner);   // 20261006 ZJH 出帧的相机
            // 20261006 ZJH 文件 / 文件夹来源：没有相机可切，算成功（离线回放不受曝光影响）
            if (!strCam.isEmpty()) {
                QString strErrExp;   // 20261006 ZJH 曝光失败原因
                QString strErrGain;  // 20261006 ZJH 增益失败原因
                // 20261006 ZJH 曝光：BV 毫秒 → GenICam 微秒（等控制锁的片间看停止标志，评审 F1）
                const bool bExp = switchFeature(strCam, QStringLiteral("ExposureTime"), exp.bShutter, exp.dShutterMs * 1000.0, exp.bBaseline, bStop, &strErrExp);
                // 20261006 ZJH 增益：原值；曝光那一步已被停止打断就不再切增益（又是一份等锁）
                const bool bGain = bStop.load() ? false
                                                 : switchFeature(strCam, QStringLiteral("Gain"), exp.bGain, exp.dGain, exp.bBaseline, bStop, &strErrGain);
                // 20261006 ZJH 停止打断：说明原因（增益那一步没做）
                if (bStop.load() && strErrGain.isEmpty()) {
                    // 20261031 ZJH 停止打断的说明
                    strErrGain = QCoreApplication::translate("quartz::app::AssemblerPositionPort", "停止运行，没有切增益");
                }
                bOk = bExp && bGain;   // 20261006 ZJH 两个都成才算成
                // 20261006 ZJH 拼原因
                if (!bExp) {
                    strWhy = strErrExp;  // 20261031 ZJH 曝光失败的原因
                } else if (!bGain) {     // 20261031 ZJH 曝光成了、增益失败
                    strWhy = strErrGain;  // 20261031 ZJH 增益失败的原因
                }
            }
        }
    }
    m_gate.unlock();   // 20261006 ZJH 出门
    // 20261006 ZJH 失败：写原因（引擎记 3010、只报警）
    if (!bOk) {
        setErr(pErr, strWhy);  // 20261031 ZJH 交出原因
    }
    return bOk;   // 20261006 ZJH 返回结论
}

// 20261031 ZJH 切一项相机参数：回到基准、换基准或临时改，临时改前先记下基准
bool AssemblerPositionPort::switchFeature(const QString& strCamera, const QString& strKey, bool bUse, double dValue, bool bBaseline,
                                          const std::atomic<bool>& bStop, QString* pErr) {
    const QString strMapKey = baselineKey(strCamera, strKey);   // 20261006 ZJH 基准表键
    bool bHasBaseline = false;   // 20261006 ZJH 记过基准没有
    double dBaseline = 0.0;      // 20261006 ZJH 记下的基准
    {
        QMutexLocker lock(&m_mutexBaseline);   // 20261006 ZJH 读基准表
        bHasBaseline = m_mapBaseline.contains(strMapKey);  // 20261031 ZJH 有没有这台相机这一项的基准
        dBaseline = m_mapBaseline.value(strMapKey, 0.0);   // 20261031 ZJH 基准值（没有为 0）
    }
    // 20261006 ZJH 回到基准
    if (!bUse) {
        // 20261006 ZJH 从没临时改过：相机上就是基准，不用写（BV 开关关时回退相机参数，04 §3.5）
        if (!bHasBaseline) {
            return true;  // 20261031 ZJH 不用写
        }
        return writeCameraFeature(strCamera, strKey, dBaseline, bStop, pErr);   // 20261006 ZJH 写回基准
    }
    // 20261006 ZJH 品种级相机参数（S-CFG-13）：它就是新基准
    if (bBaseline) {
        // 20261006 ZJH 先写相机，成功才换基准（写不进去不能让基准与相机不一致）
        if (!writeCameraFeature(strCamera, strKey, dValue, bStop, pErr)) {
            return false;  // 20261031 ZJH 写不进去：基准不换
        }
        QMutexLocker lock(&m_mutexBaseline);       // 20261031 ZJH 改基准表要加锁
        m_mapBaseline.insert(strMapKey, dValue);   // 20261006 ZJH 换基准
        return true;  // 20261031 ZJH 新基准已写进相机
    }
    // 20261006 ZJH 第一次临时改：先读下相机此刻的值作基准（读不到就不改，免得之后回不去）
    if (!bHasBaseline) {
        double dNow = 0.0;   // 20261006 ZJH 相机此刻的值
        if (!readCameraFeature(strCamera, strKey, &dNow, bStop, pErr)) {  // 20261031 ZJH 读不到当前值
            return false;    // 20261031 ZJH 不改，免得回不去
        }
        QMutexLocker lock(&m_mutexBaseline);  // 20261031 ZJH 改基准表要加锁
        // 20261006 ZJH 并发的另一个引擎可能刚记过：先到者为准
        if (!m_mapBaseline.contains(strMapKey)) {
            m_mapBaseline.insert(strMapKey, dNow);                       // 20261031 ZJH 记下第一次的基准
        }
    }
    return writeCameraFeature(strCamera, strKey, dValue, bStop, pErr);   // 20261006 ZJH 写这一拍的值（不进重连回放副本）
}

// 20261031 ZJH 写一项相机参数（临时、不进重连副本），锁忙按片重试直到上限或停止
bool AssemblerPositionPort::writeCameraFeature(const QString& strCamera, const QString& strKey, double dValue, const std::atomic<bool>& bStop,
                                               QString* pErr) {
    const int nLockWaitMs = std::max(kSliceMs, options().nLockWaitMs);   // 20261006 ZJH 总等待
    const QString strValue = QString::number(dValue, 'g', 15);          // 20261006 ZJH 文本（15 位有效数字，与插件相机的转法一致）
    QElapsedTimer t;   // 20261006 ZJH 等锁计时
    t.start();         // 20261031 ZJH 开始计时
    // 20261006 ZJH 锁忙就按片再试（S-RT-02），别的失败直接报
    while (true) {
        bool bBusy = false;   // 20261006 ZJH 这次是不是锁忙
        // 20261031 ZJH 按片尝试写，锁忙时 bBusy 置真
        if (m_pAssembler->setCameraFeatureTransient(strCamera, strKey, strValue, pErr, kSliceMs, &bBusy)) {
            return true;   // 20261006 ZJH 写进去了
        }
        // 20261006 ZJH 不是锁忙 / 停止运行 / 正在关门 / 等够了：失败（原因已由装配器写）。评审 F1：原来片间只看「正在关」旗，
        // 急停时组合根先停引擎、后关端口，这里会把每个参数的锁等满 ~1 s，几个位置累加就越过强杀时限
        if (!bBusy || bStop.load() || m_bClosing.load() || t.elapsed() >= nLockWaitMs) {
            return false;  // 20261031 ZJH 失败（原因已由装配器写）
        }
    }
}

// 20261031 ZJH 读一项相机参数为数值，锁忙按片重试直到上限或停止
bool AssemblerPositionPort::readCameraFeature(const QString& strCamera, const QString& strKey, double* pValue, const std::atomic<bool>& bStop,
                                              QString* pErr) {
    const int nLockWaitMs = std::max(kSliceMs, options().nLockWaitMs);   // 20261006 ZJH 总等待
    QElapsedTimer t;   // 20261006 ZJH 等锁计时
    t.start();         // 20261031 ZJH 开始计时
    // 20261006 ZJH 锁忙就按片再试
    while (true) {
        bool bBusy = false;   // 20261006 ZJH 这次是不是锁忙
        QVariant v;           // 20261006 ZJH 读到的值
        // 20261031 ZJH 按片尝试读，锁忙时 bBusy 置真
        if (m_pAssembler->cameraFeatureTimed(strCamera, strKey, &v, pErr, kSliceMs, &bBusy)) {
            bool bNum = false;                       // 20261006 ZJH 能不能转成数
            const double d = v.toDouble(&bNum);      // 20261006 ZJH 转
            // 20261006 ZJH 相机给的不是数
            if (!bNum || !std::isfinite(d)) {
                // 20261031 ZJH 原因：点名相机与参数
                setErr(pErr, QCoreApplication::translate("quartz::app::AssemblerPositionPort", "相机 %1 的 %2 读回来不是数值").arg(strCamera, strKey));
                return false;  // 20261031 ZJH 读到的不是数
            }
            *pValue = d;   // 20261006 ZJH 写出
            return true;   // 20261006 ZJH 读到了
        }
        // 20261006 ZJH 不是锁忙 / 停止运行 / 正在关门 / 等够了：失败（评审 F1：片间看停止标志）
        if (!bBusy || bStop.load() || m_bClosing.load() || t.elapsed() >= nLockWaitMs) {
            return false;  // 20261031 ZJH 失败
        }
    }
}

// 20261031 ZJH 位置工位定位图的宽高：拍过用缓存，没拍过问相机并按旋转互换
bool AssemblerPositionPort::imageSize(const QString& strStation, int* pnWidth, int* pnHeight, const std::atomic<bool>& bStop, QString* pErr) {
    {
        QMutexLocker lock(&m_mutexSize);   // 20261006 ZJH 先看最近一帧的宽高
        const auto it = m_mapSize.constFind(strStation);  // 20261031 ZJH 按工位找缓存
        // 20261006 ZJH 拍过：直接给
        if (it != m_mapSize.constEnd()) {
            *pnWidth = it.value().width();                // 20261031 ZJH 缓存的宽
            *pnHeight = it.value().height();              // 20261031 ZJH 缓存的高
            return true;  // 20261031 ZJH 拿到了
        }
    }
    // 20261006 ZJH 还没拍过：问相机的 Width / Height（带时限，进门同 isReady；评审 F1：片间看引擎的停止标志）
    const qint64 nDeadlineUs = foundation::nowUs() + static_cast<qint64>(kSliceMs) * 4 * 1000;   // 20261006 ZJH 进门最多 200 ms
    if (!enterGate(bStop, nDeadlineUs)) {  // 20261031 ZJH 进不了门
        // 20261031 ZJH 原因：正在重装
        setErr(pErr, QCoreApplication::translate("quartz::app::AssemblerPositionPort", "位置工位正在重装，拿不到图像尺寸"));
        return false;   // 20261031 ZJH 拿不到
    }
    bool bOk = false;   // 20261006 ZJH 结论
    QString strWhy = QCoreApplication::translate("quartz::app::AssemblerPositionPort", "位置工位「%1」还没拍过图，相机也报不出图像尺寸").arg(strStation);   // 20261006 ZJH 缺省原因
    // 20261006 ZJH 门开着才问
    if (m_bOpen && m_pAssembler != nullptr && !m_bClosing.load()) {
        vision::StationRunner* pRunner = m_pAssembler->runner(strStation);   // 20261006 ZJH 工位
        const QString strCam = pRunner ? triggerCameraOf(pRunner) : QString();   // 20261006 ZJH 相机
        double dW = 0.0;   // 20261006 ZJH 宽
        double dH = 0.0;   // 20261006 ZJH 高
        // 20261006 ZJH 相机报得出宽高
        if (!strCam.isEmpty() && readCameraFeature(strCam, QStringLiteral("Width"), &dW, bStop, nullptr) && readCameraFeature(strCam, QStringLiteral("Height"), &dH, bStop, nullptr)
            && dW > 0.0 && dH > 0.0) {
            *pnWidth = static_cast<int>(std::lround(dW));    // 20261006 ZJH 宽
            *pnHeight = static_cast<int>(std::lround(dH));   // 20261006 ZJH 高
            // 20261007 ZJH P2-4b 相机报的是原图宽高；登记的定位节点转了 90° / 270° 时定位图宽高互换（BV 交给对位库的是变换后的图幅）
            QStringList lstMarks;                                       // 20261007 ZJH 这个工位登记的定位节点
            {
                QMutexLocker lockMarks(&m_mutexOpts);                   // 20261007 ZJH 登记表与选项同一把锁
                lstMarks = m_mapMarkNodes.value(strStation);            // 20261031 ZJH 取这个工位登记的定位节点
            }
            if (quarterTurned(pRunner->def(), lstMarks, options().keys.strParamRotation)) {  // 20261031 ZJH 定位节点转了 90° 或 270°
                std::swap(*pnWidth, *pnHeight);                         // 20261007 ZJH 互换
            }
            bOk = true;  // 20261031 ZJH 拿到了
        }
    }
    m_gate.unlock();   // 20261006 ZJH 出门
    // 20261006 ZJH 拿不到：写原因
    if (!bOk) {
        setErr(pErr, strWhy);  // 20261031 ZJH 交出原因
    }
    return bOk;   // 20261006 ZJH 返回结论
}

// 20261031 ZJH 工位里第一个在流程里的已登记定位节点是否转了 90° 或 270°
bool AssemblerPositionPort::quarterTurned(const vision::StationDef& def, const QStringList& lstMarkNodes, const QString& strRotationKey) {
    // 20261007 ZJH 键名关掉：不看
    if (strRotationKey.isEmpty()) {
        return false;  // 20261031 ZJH 不看
    }
    // 20261007 ZJH 按登记顺序找第一个在流程里的定位节点（一个位置工位里的定位节点由导入写成同一组变换，取哪个都一样）
    for (const QString& strNode : lstMarkNodes) {
        const vision::FlowNode* pNode = def.flow.node(strNode);   // 20261007 ZJH 节点
        // 20261007 ZJH 不在：看下一个
        if (pNode == nullptr) {
            continue;
        }
        // 20261007 ZJH P2 收口 M4：与插件同一个解析判图幅（bv::transferFromParams + bv::transferredSize），不再自己比 "90" / "270"——
        // 取值表、缺键缺省、以后加的几何步骤都跟插件走同一份。端口的旋转键名可配：键名不是 "rotation" 时把它的值挪到 "rotation" 上再解析
        QVariantMap mapParams = pNode->params.toMap();                           // 20261007 ZJH 节点参数（没写的键 = 缺省）
        const QString strStdKey = QStringLiteral("rotation");                    // 20261007 ZJH 插件的旋转键名
        if (strRotationKey != strStdKey) {  // 20261031 ZJH 端口配的键名不是标准名
            mapParams.remove(strStdKey);                                         // 20261007 ZJH 只认端口配的那个键
            if (mapParams.contains(strRotationKey)) mapParams.insert(strStdKey, mapParams.value(strRotationKey));   // 20261007 ZJH 挪过去
        }
        const QSize szOut = tools::bv::transferredSize(tools::bv::transferFromParams(mapParams), 1, 2);   // 20261007 ZJH 1×2 的图变换后的图幅
        return szOut.width() != 1;                                               // 20261007 ZJH 宽高互换（90° / 270°）
    }
    return false;   // 20261007 ZJH 一个都不在：不换
}

// 20261031 ZJH 位置工位出帧的那台相机，非相机来源返回空
QString AssemblerPositionPort::triggerCameraOf(const vision::StationRunner* pRunner) {
    const vision::StationDef& def = pRunner->def();   // 20261006 ZJH 工位定义（构造后只读）
    // 20261006 ZJH 文件 / 文件夹来源，或没列相机：没有相机可戳（用 fireTrigger 推节拍器）
    if (vision::frameSourceOf(def).kind != vision::FrameSourceKind::Camera || def.lstCameras.isEmpty()) {
        return QString();            // 20261031 ZJH 没有相机可戳
    }
    return def.lstCameras.first();   // 20261006 ZJH 单相机工位：装配器给工位接的触发函数戳的就是它（20261026 ZJH 多相机工位位置端口一律拒，见调用处）
}

}  // namespace quartz::app
