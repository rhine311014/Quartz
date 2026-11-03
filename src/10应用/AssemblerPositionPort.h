#pragma once
// ============================================================================
// 20261006 ZJH 位置端口的生产实现——装配工位（与精度体检）经它请「位置工位」拍一帧、跑一遍流程、把定位节点的原值带回来。
// 装配库只认 align::IPositionPort（模块 01），本类在组合根（10应用），同时看得见 SolutionAssembler 与 StationRunner。
// 20261102 ZJH 决定 U2 删 BV：原来也给 BV 对位引擎用（候补模板区间、软件 Gamma、品种模板、辅助点、取图变换图幅、切曝光与基准、待命节点），
// 引擎删除后这些只给它用的请求字段、键名与入口一并删掉，只留装配用得到的部分。
//
// 一次 snapAndSearch（调用方线程上调，阻塞到全部位置有结局）：
//   ① 进门：拿「拆工位门」的读锁（≤50 ms 一片地试，片间看停止标志）。门关着（正在重装 / 产线停着）= 全部 Aborted；
//   ② 按工位归组：同一个工位的几个位置合成一次运行（回传节点取并集、临时参数拼起来；同一节点同一键给了两个值 = 冲突、拒）；
//      每组预检：工位在本机装配里、定位节点在、工位在跑、相机没被预览占着；
//   ③ 上膛：每组一个 StationRunner::requestRun(bFire = false)——清队列、记上膛时刻、存请求，先不戳相机；
//   ④ 触发：按「谁给这个工位出帧」去重——相机来源按工位的第一台相机，同一台相机只戳一次（SolutionAssembler::triggerCameras，控制锁内，
//      共用相机一帧多站）；文件 / 文件夹来源的工位调 fireTrigger（节拍器 tick）。控制锁忙时 ≤50 ms 一片地再试，最多 nLockWaitMs；
//   ⑤ 等回复：每 ≤50 ms 看一次停止标志、拆工位门的「正在关」旗与总截止（等帧上限 + 流程余量）；三者任一成立就把自己还没回的请求
//      abortRequest 掉、按 Aborted / Timeout 收场，不再等（晚到的回复落进共享的等待状态，没人看也不会悬空）；
//   ⑥ 映射：回复里「节点.字段」标量按键名表（x / y / angle / score / err / ok；形状匹配读 col / row、角度取反）填进 PosResult；
//      帧的宽高从回复里留着的帧上读（读完即放，不囤相机池块），记进图幅缓存给 imageSize 用。
// 拆工位门（QReadWriteLock）：请求全程持读锁；SolutionAssembler 的拆工位钩子（stopAll / build 开头）经 AssemblyAssembler 调 close()：
//   先置「正在关」旗、把登记在案的在途请求逐个 abortRequest（在途的读者 ≤50 ms 内看到旗、自行收场退出）→ 拿写锁（等读者都退出）→ 关门、
//   放手装配器指针。门关着时没有任何线程能拿到 StationRunner*，build 之后换掉的整批工位对象不会被碰到。
//   20261006 ZJH 评审 F1：拿写锁也是分片、有总上限（nCloseWaitMs）——读者被强杀时读锁永远不放，死等就会把主线程拖死；超限则端口永久作废。
// 线程：snapAndSearch / imageSize 在装配工位线程（或精度体检的线程）上调（可并发，各自持读锁）；open / close 在控制线程（主线程）上调。
//   回复回调在工位线程（或 abortRequest 的调用线程）上跑，只拷数据、唤醒等待方。
// ============================================================================
#include "IPositionPort.h"   // align::IPositionPort、PosRequest、PosResult
#include "AcqSequenceRunner.h"   // 20261014 ZJH Q10c-T3 采集序列执行器与执行模板
#include <QMap>              // 20261014 ZJH Q10c-T3 序列名 → 执行模板
#include <QHash>             // 在途请求表、图像尺寸缓存
#include <QMutex>            // 护上面几张表
#include <QReadWriteLock>    // 拆工位门
#include <QSize>             // 图像尺寸
#include <QString>           // 名字与报错
#include <QStringList>       // 回传节点
#include <QVector>           // 请求 / 结果列表
#include <atomic>            // 「正在关」旗、计数
#include <memory>            // 共享等待状态

namespace quartz::vision {
class StationRunner;   // 20261006 ZJH 前置声明：头文件不拖进 StationRunner.h（HALCON 头）
}

namespace quartz::app {

class SolutionAssembler;   // 20261006 ZJH 前置声明：只存指针

// 20261006 ZJH 定位节点的输出键（空串 = 不用这一项）。20261102 ZJH 删 BV：只留主点、角度、分数、错误号与判定，
// 辅助点、候补、图幅、品种与临时参数键随 BV 粗定位节点一起删了；形状匹配另按 col / row 读（见 runPass 的映射）
struct AlignPortKeys;
// 20261027 ZJH A2-a2b 这一拍取角度的键：请求给了就用它（找顶点 = dir），没给用端口缺省
QString alignAngleKeyFor(const align::PosRequest& rq, const AlignPortKeys& keys);

// 20261031 ZJH 位置端口读定位节点输出时用的键名表
struct AlignPortKeys {
    QString strX = QStringLiteral("x");                   // 20261006 ZJH 主点 x（列，像素）
    QString strY = QStringLiteral("y");                   // 20261006 ZJH 主点 y（行，像素）
    QString strAngle = QStringLiteral("angle");           // 20261006 ZJH 角度（度，对位库正向 = −φ_HALCON）
    QString strScore = QStringLiteral("score");           // 20261006 ZJH 分数
    QString strErr = QStringLiteral("err");               // 20261006 ZJH 节点的错误号（0 = 成功；非 0 = 没找到，文本「Err:%d」）
    QString strOk = QStringLiteral("ok");                 // 20261006 ZJH 节点自己的判定（有这一项且为假 = 没找到）
};

// 20261006 ZJH 端口选项
struct AlignPortOptions {
    AlignPortKeys keys;           // 20261006 ZJH 输出键
    int nLockWaitMs = 1000;       // 20261006 ZJH 相机控制锁的总等待（分 ≤50 ms 的片；同 SolutionAssembler::kAlignLockWaitMs）
    int nRunGraceMs = 5000;       // 20261006 ZJH 等帧上限之外给「跑一遍流程」留的余量（等帧超时由工位自己回 Timeout，这里只兜底回复丢失）
    // 20261006 ZJH 评审 F1：关门时等读者退出的总上限（分 ≤50 ms 的片）。读者看到「正在关」旗 ≤ 一片就走，等满它只有一种可能——
    // 某个读者卡在相机 SDK 调用里、或已被强杀（读锁永远不放）。超限不再死等：记 Fatal、端口永久作废，主线程不被拖死
    int nCloseWaitMs = 6000;
    // 20261013 ZJH Q10a-T3：逐台串行戳（改并行之前的老路，只给基准程序比对改前改后；缺省假 = 一拍的相机一次并行戳，裁定 Q10a-R1）
    bool bSerialTrigger = false;
};

// 20261031 ZJH 装配的位置端口：让位置工位拍一帧、跑流程、取回定位节点的原值
class AssemblerPositionPort final : public align::IPositionPort {
public:
    explicit AssemblerPositionPort(const AlignPortOptions& opts = AlignPortOptions());  // 20261031 ZJH 构造：记下选项，门关着，open 之后请求才会真的发出去
    ~AssemblerPositionPort() override;  // 20261031 ZJH 析构时自己关门，还有在途请求就中止
    AssemblerPositionPort(const AssemblerPositionPort&) = delete;              // 20261006 ZJH 不可拷贝：持锁与在途请求
    AssemblerPositionPort& operator=(const AssemblerPositionPort&) = delete;   // 20261006 ZJH 不可赋值

    // 20261006 ZJH 换选项（控制线程，门关着时调；门开着时调也安全，只是在途的那一次仍用旧键）
    void setOptions(const AlignPortOptions& opts);
    AlignPortOptions options() const;                  // 20261006 ZJH 当前选项（拷一份）

    // 20261006 ZJH 开门：记下装配器（build / startAll 之后，控制线程）。之后的请求才会真的发到工位上。
    // 20261102 ZJH 开门时清空图幅缓存（重装可能换了相机或改了宽高；原来由 BV 对位接线的 resetBaselines 清，删 BV 后挪到这里）
    void open(SolutionAssembler* pAssembler);
    // 20261006 ZJH 关门（拆工位钩子里调，控制线程）：中止全部在途请求 → 等读者都退出 → 放手装配器。返回时保证没有线程再碰 StationRunner*。
    // 20261006 ZJH 评审 F1：等读者是 ≤50 ms 一片地试写锁、总共 nCloseWaitMs；超限（读者卡死或被强杀）记 Fatal、端口永久作废（poisoned），
    // 照样返回——之后所有入口不再碰锁、一律失败，open() 也拒绝。没有读者时立即返回
    void close();
    bool isOpen() const;                               // 20261006 ZJH 门开着（任意线程，读锁里读）
    bool isPoisoned() const { return m_bPoisoned.load(); }   // 20261006 ZJH 评审 F1：关门等读者超限过，端口已作废（需重启程序）
    // 20261014 ZJH Q10c-T3 装配好的采集序列（序列名 → 执行模板：序列 + 参数集 + 方案参数值；组合根 build 时给，控制线程）。
    // 请求带的序列名不在这里 = 没装配，那一拍拒
    void setAcqSequences(const QMap<QString, AcqRunInput>& mapSeq);
    QStringList acqSequenceNames() const;   // 20261014 ZJH 已装配的序列名（用例与诊断）

    // ---- 诊断计数（任意线程）----
    quint64 requestCount() const { return m_nRequests.load(); }     // 20261006 ZJH 发出过的工位请求数
    quint64 abortedCount() const { return m_nAborted.load(); }      // 20261006 ZJH 因停止 / 拆工位 / 截止被中止的工位请求数

    // ---- align::IPositionPort（装配工位线程 / 精度体检线程）----
    // 20261031 ZJH 一拍：按请求让各位置工位拍照搜索，结果按请求顺序写进 pOut，超时或停止旗立起就收场
    bool snapAndSearch(const QVector<align::PosRequest>& vecReq, QVector<align::PosResult>* pOut, const std::atomic<bool>& bStop,
                       int nTimeoutMs, QString* pErr) override;
    bool imageSize(const QString& strStation, int* pnWidth, int* pnHeight, const std::atomic<bool>& bStop, QString* pErr) override;  // 20261031 ZJH 取位置工位的图幅，没拍过时问相机

private:
    struct Waiter;   // 20261006 ZJH 一次 snapAndSearch 的共享等待状态（回复回调捕获它的 shared_ptr）
    struct Group;    // 20261006 ZJH 一个工位这一次的请求（同工位的几个位置合并）

    // 20261006 ZJH 评审 F1：只立「正在关」旗并中止在途请求，不等读者（close 的前半段）。端口里的等待片间看到旗就收场
    void beginClose();
    // 20261006 ZJH 进门：≤50 ms 一片地试读锁，片间看停止标志与截止；返回真 = 拿到读锁（调用方负责 unlock）。端口作废时直接返回假
    bool enterGate(const std::atomic<bool>& bStop, qint64 nDeadlineUs);
    // 20261006 ZJH 评审 F1：≤50 ms 一片地试写锁，总共 nMaxMs；返回假 = 等满了还有读者（open / close 用）
    bool lockWriteBounded(int nMaxMs);
    // 20261006 ZJH 在读锁里跑一遍 vecReq 的全部位置。返回真 = 每个位置都拿到帧
    bool runPass(const QVector<align::PosRequest>& vecReq, QVector<align::PosResult>* pOut, const std::atomic<bool>& bStop, int nTimeoutMs,
                 QString* pErr);
    // 20261006 ZJH 按「锁忙就再试」读一个相机参数（取图幅用）：≤50 ms 一片、总共 nLockWaitMs、片间看停止标志与「正在关」旗（评审 F1）
    bool readCameraFeature(const QString& strCamera, const QString& strKey, double* pValue, const std::atomic<bool>& bStop, QString* pErr);
    // 20261006 ZJH 位置工位的触发相机（相机来源取第一台相机；文件 / 文件夹来源返回空 = 用 fireTrigger）
    static QString triggerCameraOf(const vision::StationRunner* pRunner);

    mutable QReadWriteLock m_gate;              // 20261006 ZJH 拆工位门：请求持读锁，close 持写锁
    SolutionAssembler* m_pAssembler = nullptr;  // 20261006 ZJH 借用的装配器（写锁里改、读锁里用）
    bool m_bOpen = false;                       // 20261006 ZJH 门开着（写锁里改、读锁里读）
    std::atomic<bool> m_bClosing{false};        // 20261006 ZJH 正在关门：读者每片都看，看到就收场
    std::atomic<bool> m_bPoisoned{false};       // 20261006 ZJH 评审 F1：关门等读者超限（读者卡死 / 被强杀，读锁可能永远不放）：端口永久作废

    mutable QMutex m_mutexOpts;                 // 20261006 ZJH 护 m_opts
    AlignPortOptions m_opts;                    // 20261006 ZJH 选项

    QMutex m_mutexInflight;                     // 20261006 ZJH 护 m_mapInflight
    QHash<quint64, vision::StationRunner*> m_mapInflight;   // 20261006 ZJH 在途请求号 → 工位（close 据此 abortRequest；只在门开着时有效）
    std::atomic<quint64> m_nNextReqId{1};       // 20261006 ZJH 下一个请求号（0 留给「不属于任何请求」）

    QMutex m_mutexSize;                         // 20261006 ZJH 护 m_mapSize
    QHash<QString, QSize> m_mapSize;            // 20261006 ZJH 工位名 → 最近一帧的宽高（imageSize 用；20261102 ZJH 每次 open 清空）

    std::atomic<quint64> m_nRequests{0};        // 20261006 ZJH 诊断：发出过的工位请求数
    std::atomic<quint64> m_nAborted{0};         // 20261006 ZJH 诊断：被中止的工位请求数

    mutable QMutex m_mutexAcq;                  // 20261014 ZJH Q10c-T3 护 m_mapAcq
    QMap<QString, AcqRunInput> m_mapAcq;        // 20261014 ZJH Q10c-T3 序列名 → 执行模板
    AcqSequenceRunner m_acqRunner;              // 20261014 ZJH Q10c-T3 执行器（专用通道线程池；设备访问每拍按此刻的装配器造）
};

}  // namespace quartz::app
