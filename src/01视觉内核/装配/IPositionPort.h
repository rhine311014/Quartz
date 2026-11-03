#pragma once
// ============================================================================
// 20261005 ZJH 装配工位访问「拍照位置」的唯一入口——位置端口。
// 20261102 ZJH 决定 U2 删 BV：原为 BV 对位引擎而设（对位/引擎/IPositionPort.h），引擎删除后搬到装配库、只留装配工步与精度体检用得到的部分
// （拍照定位 snapAndSearch、取图幅 imageSize）；命名空间沿用 quartz::align，各处 align::PosRequest / align::PosResult 的写法不动。
//
// 为什么装配只认接口、不直接拿 StationRunner / SolutionAssembler：
//   · 分层：装配库在模块 01，装配器在组合根（10应用）；StationRunner 对象每次重装都会整批换掉，
//     缓存它的指针就是悬空指针。组合根的 AssemblerPositionPort 用「拆工位门」把这件事挡在接口后面；
//   · 可测：装配用例用场景端口（AsmScenePort，按虚拟平台算 Mark 像点），不起相机、不跑流程。
//
// 一个拍照位置 = 一个 Quartz 位置工位（工位里有一个定位节点 Mark）。
//   · snapAndSearch = 取「请求之后到达的第一帧」、跑一遍位置工位的流程、带回定位节点的原值。一次调用给若干位置同时上膛，
//     共用相机由端口按相机去重、只戳一次。
//   · imageSize = 位置工位的图幅（标定评价算视野用）。
// 线程：接口方法在装配工位线程（或精度体检的线程）上调用；实现自己保证与工位线程 / 主线程之间的同步。
// 阻塞上界：snapAndSearch 最长阻塞 nTimeoutMs + 一次流程运行；期间至少每 50 ms 看一次 bStop，置位即尽快返回假。
// 20261006 ZJH 评审 F1（急停挂死）：imageSize 同样带停止标志——它内部的等待（进拆工位门、等相机控制锁）
// 也必须 ≤50 ms 一片地看 bStop，置位即返回假；否则一次断线重连持锁数秒，调用线程就会等过停机时限。
// ============================================================================
#include <QString>       // 工位名、节点名、错误原文
#include <QStringList>   // 20261011 ZJH Q2a-T9 要核判定的节点
#include <QVariant>      // 临时参数值、额外回传的标量
#include <QVector>       // 请求与结果列表
#include <QtGlobal>      // qint64
#include <atomic>        // 停止标志

namespace quartz::align {

// 20261005 ZJH 一条临时改参：只对这一轮生效（端口原样交给位置工位，跑完恢复；不进方案、不置脏）
struct PosOverride {
    QString strNode;   // 20261005 ZJH 节点名
    QString strKey;    // 20261005 ZJH 参数键
    QVariant value;    // 20261005 ZJH 这一轮用的值
};

// 20261011 ZJH Q2a-T10 顺带上膛的工位（装配的记录工位）：与这个位置的工位用同一台相机、吃同一帧，端口不等它的结果（结果只进记录库与 NG 图）
struct PosSideRun {
    QString strStation;                // 20261011 ZJH 工位名
    QVector<PosOverride> vecOverrides;  // 20261011 ZJH 它这一轮的临时参数（拍照阶段）
};

// 20261005 ZJH 一个位置的一次「拍照 + 定位」请求
struct PosRequest {
    int nPosition = -1;              // 20261005 ZJH 位置序号（0 起；日志与结果对账用）
    QString strStation;              // 20261005 ZJH 做这个位置定位的 Quartz 工位名
    QString strMarkNode;             // 20261005 ZJH 定位节点名
    QVector<PosOverride> vecOverrides;   // 20261005 ZJH 额外的临时参数（端口原样带上）
    // 20261027 ZJH A2-a2b 这一拍从定位节点取角度用的输出键（空 = 端口缺省的 angle）。装配拍照位置的定位方式是找顶点时 = dir（angle 是夹角）
    QString strAngleKey;
    // 20261011 ZJH Q2a-T9 装配的影响回复卡槽：这一拍还要核哪些节点的判定。定位成功之后逐个看——跑了且判 NG（状态既不是 Ok 也不是跳过，
    // 或自己的 ok 为假）就把这个位置按失败报、点名该节点（PosResult::strNgNode）；跳过的（阶段门关着）不算。空 = 只看定位节点
    QStringList lstVerdictNodes;
    // 20261011 ZJH Q2a-T10 顺带上膛的工位：这个位置的工位上膛之后、戳相机之前给它们上膛（同一台相机才上；不同相机的记日志跳过），
    // 不等回复；相机没戳出去 / 这一拍被截断时撤掉它们的膛（免得等帧超时记一条假 NG）
    QVector<PosSideRun> vecSideRuns;
    // 20261012 ZJH Q6 精度体检（裁定 Q6-R1）：诊断拍照——位置工位按诊断运行跑（不发布、不注入通信、不进统计，见 RunRequest::bDiagnostic）。
    // 同组（同一工位）里有一个位置要诊断，整组都按诊断跑；顺带上膛的工位（vecSideRuns）这一拍一律不上（它们照常发布）
    bool bDiagnostic = false;
    // 20261012 ZJH Q6 评审 A-I3：额外回传这些节点的标量（精度体检第 3 步读拟合残差）。端口把它们并进回传节点，结果里带回（PosResult::mapScalars）
    QStringList lstExtraCapture;
    // 20261014 ZJH Q10c-T3（设计 docs/superpowers/specs/2026-10-14-quartz-q10c-acq-sequence-design.md §5、裁定 Q10c-R6 / R9）：这一拍用的采集序列
    //（方案 acquisition 段里的名字；空 = 基本：按相机去重、并行各戳一下）。一次 snapAndSearch 的全部请求必须是同一条（不同 = 端口拒）。
    // 有序列时端口不预先上膛，而是执行序列、每张图戳之前只给取这张图的位置工位上膛
    QString strAcqSequence;
    // 20261014 ZJH Q10c-T3：这个位置取序列里哪张图（装配填位置名；它的相机通道里没有同名的 AcquireImage 就取这条通道的第一张）
    QString strImage;
};

// 20261005 ZJH 一个位置这一轮「取图 + 跑流程」的结局（与「定位成没成」分开：取图失败时根本没有定位结果）
enum class PosSnapStatus {
    Ok,         // 20261005 ZJH 拿到帧、流程跑完（定位成败看 PosResult::bOk）
    Timeout,    // 20261005 ZJH 等帧超时
    Offline,    // 20261005 ZJH 相机掉线（控制锁一直被重连占着）
    NotReady,   // 20261005 ZJH 相机没在取流 / 工位没在跑 / 正被预览占着
    Aborted,    // 20261005 ZJH 被停止标志打断，或工位正被拆（停机、重装）
    Rejected    // 20261005 ZJH 端口拒绝（位置没映射、节点不在、临时参数应用不上……）
};

// 20261005 ZJH 一个位置的结果（与请求同序、一一对应）
struct PosResult {
    int nPosition = -1;                          // 20261005 ZJH 位置序号（回显请求）
    PosSnapStatus eSnap = PosSnapStatus::Rejected;   // 20261005 ZJH 取图与运行结局
    bool bOk = false;                            // 20261005 ZJH 定位成功（eSnap 不是 Ok 时恒假）
    double dX = 0.0;                             // 20261005 ZJH 主点像素 x（列）
    double dY = 0.0;                             // 20261005 ZJH 主点像素 y（行）
    double dAngleDeg = 0.0;                      // 20261005 ZJH 角度（度，对位库正向：屏幕顺时针为正，θ = −φ_HALCON）
    double dScore = 0.0;                         // 20261005 ZJH 分数 0..1
    qint64 nFrameTsUs = 0;                       // 20261005 ZJH 帧采集时刻（主机单调时钟，与 foundation::nowUs 同源）
    // 20261013 ZJH Q10a-T3（设计 docs/superpowers/specs/2026-10-13-quartz-q10a-sync-capture-design.md §3）：这个位置的相机被戳的时刻（同一只钟；
    // 软触发 = 戳之前那一刻、硬触发同步 = 打脉冲之前那一刻；0 = 没戳 / 文件来源）。出帧时延 = nFrameTsUs − nTrigUs
    qint64 nTrigUs = 0;
    QString strErr;                              // 20261005 ZJH 失败原因（已翻译，只供显示与日志）
    QString strNgNode;                           // 20261011 ZJH Q2a-T9 定位成功、但 lstVerdictNodes 里这个节点判了 NG（空 = 没有；此时 bOk 假、strErr 说明）
    QVariantMap mapScalars;                      // 20261012 ZJH Q6 评审 A-I3：lstExtraCapture 里节点的标量（键「节点.字段」，取第一个值；没要就空）
};

// 20261031 ZJH 位置端口接口：装配工步与精度体检经它请位置工位拍照定位、问图幅
class IPositionPort {
public:
    virtual ~IPositionPort() = default;   // 20261005 ZJH 经接口指针销毁实现

    // 20261005 ZJH 给 vecReq 里的位置同时上膛、按相机去重各戳一次、等全部回复，每个位置在 *pOut 里恰好一个结果（同序）。
    // 返回真 ⇔ 每个位置都拿到帧并跑完（定位成败看各自 bOk）；任一位置取图失败返回假，*pOut 仍逐个填好结局，*pErr 说明。
    // bStop 每 ≤50 ms 看一次，置位即打断等待、返回假（各位置 Aborted）。nTimeoutMs = 等帧上限
    virtual bool snapAndSearch(const QVector<PosRequest>& vecReq, QVector<PosResult>* pOut, const std::atomic<bool>& bStop,
                               int nTimeoutMs, QString* pErr) = 0;

    // 20261005 ZJH 位置工位的图像尺寸（最近一帧或相机配置的宽高）。拿不到返回假并写 *pErr。
    // 20261006 ZJH bStop 每 ≤50 ms 看一次，置位即返回假（评审 F1）
    virtual bool imageSize(const QString& strStation, int* pnWidth, int* pnHeight, const std::atomic<bool>& bStop, QString* pErr) = 0;
};

}  // namespace quartz::align
