#pragma once
// ============================================================================
// 20261005 ZJH BetterVision 对位复刻 P1-4（B 阶段 第 1 条）：对位引擎访问「拍照位置」的唯一入口——位置端口。
//
// 为什么引擎只认接口、不直接拿 StationRunner / SolutionAssembler：
//   · 分层：引擎在 quartz_align（模块 01），装配器在组合根（10应用）；StationRunner 对象每次重装都会整批换掉，
//     引擎缓存它的指针就是悬空指针。组合根的 AssemblerPositionPort 用「拆工位门」把这件事挡在接口后面；
//   · 可测：引擎单测用 FakePositionPort（按脚本或按虚拟平台算 Mark 像点），不起相机、不跑流程。
//
// 一个 BV 位置 = 一个 Quartz 工位（P1-5：每个拍照位置一个工位，工位里有一个 BV 粗定位节点）。
// 语义对照 BV（04 §3.4–§4.4）：
//   · snapAndSearch = SnapSearchImage（取「请求之后到达的第一帧」，S-RT-03）+ SearchMark（候补区间闭合、模板 0 恒参与、
//     未启用的候补跳过、首个成功即停，S-TL-13 / 04-C1）。一次调用给若干位置同时上膛，共用相机由端口按相机去重、只戳一次（S-RT-09）。
//   · setExposure = BV 五个 SwitchTo*SearchShutter（不冻结相机直接改参，04 §3.5）；按（位置, 候补）选值是引擎的事。
//   · 软件 Gamma 不是相机参数（04 §3.3）：引擎把这一轮该用的 Gamma 放进 PosRequest，端口按位置工位的节点参数临时下发（P1-5）。
//   · 20261006 ZJH P1-7 品种：引擎把当前品种号放进 PosRequest，端口临时下发给定位节点（参数 product），节点用该品种自己的模板（D-102）。
// 线程：接口方法只在**对位引擎线程**上调用；实现自己保证与工位线程 / 主线程之间的同步。
// 阻塞上界：snapAndSearch 最长阻塞 nTimeoutMs + 一次流程运行；期间至少每 50 ms 看一次 bStop，置位即尽快返回假（S-RT-02）。
// 20261006 ZJH 评审 F1（急停挂死）：isReady / setExposure / imageSize 同样带停止标志——它们内部的等待（进拆工位门、等相机控制锁）
// 也必须 ≤50 ms 一片地看 bStop，置位即返回假；否则一次断线重连持锁数秒，就能让引擎线程等过 WorkerHost 的强杀时限。
// ============================================================================
#include <QString>    // 工位名、节点名、错误原文
#include <QStringList>   // 20261011 ZJH Q2a-T9 要核判定的节点
#include <QVariant>   // 临时参数值
#include <QVector>    // 请求与结果列表
#include <QtGlobal>   // qint64
#include <array>      // 候补启用表、辅助点
#include <atomic>     // 停止标志
#include <optional>   // 可选的软件 Gamma

namespace quartz::align {

// 20261005 ZJH 每个位置的候补模板数（BV OBJECTCANDIDATENUM = TARGETCANDIDATENUM = 5：M0 基准 + M1..M4 候补）
inline constexpr int kPosCandidateSlots = 5;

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
    int nPosition = -1;              // 20261005 ZJH BV 位置号 k（0 起；日志与结果对账用）
    QString strStation;              // 20261005 ZJH 做这个位置定位的 Quartz 工位名
    QString strMarkNode;             // 20261005 ZJH 定位节点名（目标 / 对象 / 标定 Mark 由引擎按指令选好）
    int nCandStart = 0;              // 20261005 ZJH 候补区间起点（闭区间，0..4）
    int nCandEnd = 0;                // 20261005 ZJH 候补区间终点（闭区间，0..4）
    std::array<bool, kPosCandidateSlots> arrCandEnabled{true, false, false, false, false};   // 20261005 ZJH 候补 j 是否启用；模板 0 恒参与（下标 0 端口一律当真）
    std::optional<double> optGamma;  // 20261005 ZJH 这一轮的软件 Gamma（按位置 × 候补切换得来）；空 = 用位置工位自己的设置
    bool bDropFirstFrame = false;    // 20261005 ZJH 刚切过曝光：先丢掉一帧再取（QZ-23 / X-65 的选项；缺省假 = 同 BV 取请求之后的第一帧）
    QVector<PosOverride> vecOverrides;   // 20261005 ZJH 额外的临时参数（端口原样带上）
    // 20261006 ZJH 评审 F1：这一拍要带回哪些辅助点；端口发现定位节点根本不出这些辅助点时按「端口拒绝」报（不拿 (0,0) 冒充辅助点去重构、静默算错）。
    // 20261006 ZJH P2-2a 评审 m3：由「个数 n（aux0..aux(n−1)）」改成**这个位置**的掩码，第 k 位 = 要 aux k（kAlignAuxMask0/1/2，
    // 引擎按 alignAuxMaskAt 逐位置给）——4v4 方式 8 只在圆位置要 aux2、其余位置什么都不要；0 = 不要辅助点
    int nAuxMask = 0;
    // 20261027 ZJH A2-a2b 这一拍从定位节点取角度用的输出键（空 = 端口缺省的 angle）。装配拍照位置的定位方式是找顶点时 = dir（angle 是夹角）
    QString strAngleKey;
    // 20261006 ZJH P1-7 按品种切模板（用户 10-06 裁定，D-102）：当前品种下标（0 起）。端口作为临时参数 product 下发给定位节点（与候补区间同法，
    // 只生效这一轮），节点用该品种的模板集（BV 每个品种 Jobs/NNN/*Models 各有自己的模板，FSPC 切品种即换模板）。−1 = 不指定（节点用顶层模板）
    int nProduct = -1;
    // 20261011 ZJH Q2a-T9 装配的影响回复卡槽：这一拍还要核哪些节点的判定。定位成功之后逐个看——跑了且判 NG（状态既不是 Ok 也不是跳过，
    // 或自己的 ok 为假）就把这个位置按失败报、点名该节点（PosResult::strNgNode）；跳过的（阶段门关着）不算。空 = 只看定位节点（BV 对位一律空）
    QStringList lstVerdictNodes;
    // 20261011 ZJH Q2a-T10 顺带上膛的工位：这个位置的工位上膛之后、戳相机之前给它们上膛（同一台相机才上；不同相机的记日志跳过），
    // 不等回复；相机没戳出去 / 这一拍被截断时撤掉它们的膛（免得等帧超时记一条假 NG）。BV 对位一律空
    QVector<PosSideRun> vecSideRuns;
    // 20261012 ZJH Q6 精度体检（裁定 Q6-R1）：诊断拍照——位置工位按诊断运行跑（不发布、不注入通信、不进统计，见 RunRequest::bDiagnostic）。
    // 同组（同一工位）里有一个位置要诊断，整组都按诊断跑；顺带上膛的工位（vecSideRuns）这一拍一律不上（它们照常发布）
    bool bDiagnostic = false;
    // 20261012 ZJH Q6 评审 A-I3：额外回传这些节点的标量（精度体检第 3 步读拟合残差）。端口把它们并进回传节点，结果里带回（PosResult::mapScalars）
    QStringList lstExtraCapture;
    // 20261014 ZJH Q10c-T3（设计 docs/superpowers/specs/2026-10-14-quartz-q10c-acq-sequence-design.md §5、裁定 Q10c-R6 / R9）：这一拍用的采集序列
    //（方案 acquisition 段里的名字；空 = 基本：按相机去重、并行各戳一下）。一次 snapAndSearch 的全部请求必须是同一条（不同 = 端口拒）。
    // 有序列时端口不预先上膛，而是执行序列、每张图戳之前只给取这张图的位置工位上膛。BV 对位一律空
    QString strAcqSequence;
    // 20261014 ZJH Q10c-T3：这个位置取序列里哪张图（装配填位置名；它的相机通道里没有同名的 AcquireImage 就取这条通道的第一张）
    QString strImage;
};

// 20261006 ZJH P1-7 BV 101 的「训练未成功」错误号（−2 几何 / −12 区域 / −22 固定点，06 §1.13）：定位节点报它 = 这个品种在这个位置
// 没有可用的模板（没有、或训不成）。引擎据此按 BV 的「定位工具无效」（2011 / 2010 / 2015）报，而不是「定位失败」2032
inline bool posToolUntrained(int nToolErr) {
    return nToolErr == -2 || nToolErr == -12 || nToolErr == -22;   // 20261006 ZJH 三种方式的未训练码
}

// 20261005 ZJH 一个位置这一轮「取图 + 跑流程」的结局（与「定位成没成」分开：取图失败时根本没有定位结果）
enum class PosSnapStatus {
    Ok,         // 20261005 ZJH 拿到帧、流程跑完（定位成败看 PosResult::bOk）
    Timeout,    // 20261005 ZJH 等帧超时（BV 3001 eCameraGrabTimeOut）
    Offline,    // 20261005 ZJH 相机掉线（BV 3002 eCameraOffline）
    NotReady,   // 20261005 ZJH 相机没在取流 / 工位没在跑 / 正被预览占着（BV 3000 eCameraNotGrab）
    Aborted,    // 20261005 ZJH 被停止标志打断，或工位正被拆（停机、重装）
    Rejected    // 20261005 ZJH 端口拒绝（位置没映射、节点不在、临时参数应用不上……；BV 3003 eCameraGrabFailed）
};

// 20261005 ZJH 一个辅助点（BV CCoordPos 的 m_vdAuxiliaryPosX/Y/Angle 之一）
struct PosAux {
    double dX = 0.0;      // 20261005 ZJH 像素 x（列）
    double dY = 0.0;      // 20261005 ZJH 像素 y（行）
    double dAngle = 0.0;  // 20261005 ZJH 角度（度，BV 正向）
};

// 20261005 ZJH 一个位置的结果（与请求同序、一一对应）
struct PosResult {
    int nPosition = -1;                          // 20261005 ZJH 位置号（回显请求）
    PosSnapStatus eSnap = PosSnapStatus::Rejected;   // 20261005 ZJH 取图与运行结局
    bool bOk = false;                            // 20261005 ZJH 定位成功（eSnap 不是 Ok 时恒假）
    double dX = 0.0;                             // 20261005 ZJH 主点像素 x（列；BV 结果语义：训练参考点在搜索图中的位置，S-TL-07）
    double dY = 0.0;                             // 20261005 ZJH 主点像素 y（行）
    double dAngleDeg = 0.0;                      // 20261005 ZJH 角度（度，屏幕顺时针为正，θ_BV = −φ_HALCON）
    double dScore = 0.0;                         // 20261005 ZJH 分数 0..1
    std::array<PosAux, 4> arrAux{};              // 20261005 ZJH 辅助点 0..3（失败时也带末模板的辅助点，S-SNP-06）
    int nCandidate = 0;                          // 20261005 ZJH 成功的模板号（失败时引擎改记区间起点）
    int nImageWidth = 0;                         // 20261005 ZJH 图像宽（像素；FCNT / FCNO 的图像中心十字要用）
    int nImageHeight = 0;                        // 20261005 ZJH 图像高
    qint64 nFrameTsUs = 0;                       // 20261005 ZJH 帧采集时刻（主机单调时钟，与 foundation::nowUs 同源）
    // 20261013 ZJH Q10a-T3（设计 docs/superpowers/specs/2026-10-13-quartz-q10a-sync-capture-design.md §3）：这个位置的相机被戳的时刻（同一只钟；
    // 软触发 = 戳之前那一刻、硬触发同步 = 打脉冲之前那一刻；0 = 没戳 / 文件来源）。出帧时延 = nFrameTsUs − nTrigUs
    qint64 nTrigUs = 0;
    QString strErr;                              // 20261005 ZJH 失败原因（已翻译，只供显示与日志）
    int nToolErr = 0;                            // 20261006 ZJH P1-7 定位节点的 BV 错误号（0 = 没有；未训练码见 posToolUntrained）
    QString strNgNode;                           // 20261011 ZJH Q2a-T9 定位成功、但 lstVerdictNodes 里这个节点判了 NG（空 = 没有；此时 bOk 假、strErr 说明）
    QVariantMap mapScalars;                      // 20261012 ZJH Q6 评审 A-I3：lstExtraCapture 里节点的标量（键「节点.字段」，取第一个值；没要就空）
};

// 20261005 ZJH 一次切曝光 / 增益（BV SwitchTo*SearchShutter 或品种级相机参数 SetProductCameraShutter）
struct PosExposure {
    int nPosition = -1;          // 20261005 ZJH 位置号（日志用）
    QString strStation;          // 20261005 ZJH 位置工位名（端口按它找相机）
    bool bShutter = false;       // 20261005 ZJH 真 = 用 dShutterMs；假 = 回到相机自己的基准曝光
    double dShutterMs = 0.0;     // 20261005 ZJH 曝光（毫秒，BV 口径；端口按相机单位换算）
    bool bGain = false;          // 20261005 ZJH 真 = 用 dGain；假 = 回到相机自己的基准增益
    double dGain = 0.0;          // 20261005 ZJH 增益
    bool bBaseline = false;      // 20261005 ZJH 真 = 这是品种级相机参数（S-CFG-13）：端口把它记为该相机的新基准，之后「回到基准」就回到它
};

class IPositionPort {
public:
    virtual ~IPositionPort() = default;   // 20261005 ZJH 经接口指针销毁实现

    // 20261005 ZJH 位置工位能不能拍（BV CheckAllCameraIsGrabing：相机在取流；Quartz 另要求工位在跑、没被预览占着）。
    // 不能拍返回假并写 *pErr（已翻译）。20261006 ZJH bStop 每 ≤50 ms 看一次，置位即返回假（评审 F1）
    virtual bool isReady(const QString& strStation, const std::atomic<bool>& bStop, QString* pErr) = 0;

    // 20261005 ZJH 给 vecReq 里的位置同时上膛、按相机去重各戳一次、等全部回复，每个位置在 *pOut 里恰好一个结果（同序）。
    // 返回真 ⇔ 每个位置都拿到帧并跑完（定位成败看各自 bOk）；任一位置取图失败返回假，*pOut 仍逐个填好结局，*pErr 说明。
    // bStop 每 ≤50 ms 看一次，置位即打断等待、返回假（各位置 Aborted）。nTimeoutMs = 等帧上限（S-RT-04）
    virtual bool snapAndSearch(const QVector<PosRequest>& vecReq, QVector<PosResult>* pOut, const std::atomic<bool>& bStop,
                               int nTimeoutMs, QString* pErr) = 0;

    // 20261005 ZJH 切曝光与增益（不冻结相机、只写相机、不进重连回放副本）。失败返回假并写 *pErr；引擎只报警、不中止指令（S-RT-05）。
    // 20261006 ZJH bStop 每 ≤50 ms 看一次（等相机控制锁的重试片之间），置位即返回假（评审 F1）
    virtual bool setExposure(const PosExposure& exp, const std::atomic<bool>& bStop, QString* pErr) = 0;

    // 20261005 ZJH 位置工位的图像尺寸（最近一帧或相机配置的宽高）。FCNT 分离时目标侧没拍照，十字要用目标相机的图像中心。
    // 20261006 ZJH bStop 同上（评审 F1）
    virtual bool imageSize(const QString& strStation, int* pnWidth, int* pnHeight, const std::atomic<bool>& bStop, QString* pErr) = 0;

    // 20261006 ZJH P1-7 定位节点有没有品种 nProduct 的模板（只看配置：不拍、不训练）。返回假 = 确定没有（*pErr 说明）；
    // 节点不分品种、读不到配置、门关着一律返回真（不知道就不拦，真拍照时节点会报未训练）。bStop 同 isReady（评审 F1）
    // 20261006 ZJH 当前无调用方：FCLB 照 BV 不预查（D-103 / R-037，主会话 10-06 裁定）。BV 的 Check*SearchToolValid 只看模板库整体加载结果，
    // 单个位置缺模板照样拍照 / 走位、到搜索才失败；所以拍照族与 FCLB 都不问这个接口，照常拍 / 走第 1 点，由节点报未训练（noteUntrained 记码）。
    // 接口与端口实现保留，供以后需要「只看配置、不拍不训」判断品种模板有无的地方使用（例如界面提示）
    virtual bool hasProductTemplate(const QString& strStation, const QString& strMarkNode, int nProduct, const std::atomic<bool>& bStop,
                                    QString* pErr) = 0;
};

}  // namespace quartz::align
