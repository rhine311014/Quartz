#pragma once
// ============================================================================
// 20261006 ZJH BetterVision 对位复刻 P1-4（D 阶段，计划「P1-4 组合根」）：位置端口的生产实现——对位引擎经它请「位置工位」拍一帧、跑一遍流程、
// 把定位节点的原值带回来。引擎只认 align::IPositionPort（模块 01），本类在组合根（10应用）里，同时看得见 SolutionAssembler 与 StationRunner。
//
// 一次 snapAndSearch（引擎线程上调，阻塞到全部位置有结局）：
//   ① 进门：拿「拆工位门」的读锁（≤50 ms 一片地试，片间看停止标志）。门关着（正在重装 / 产线停着）= 全部 Aborted；
//   ② 按工位归组：同一个工位的几个位置合成一次运行（回传节点取并集、临时参数拼起来；同一节点同一键给了两个值 = 冲突、拒）；
//      每组预检：工位在本机装配里、定位节点在、工位在跑、相机没被预览占着；
//      20261006 ZJH P1-5b：组里没被请求、但对位配置登记过的定位节点下发「待命」（候补起点 = kAlignPortCandIdle），这一拍不搜；
//   ③ 上膛：每组一个 StationRunner::requestRun(bFire = false)——清队列、记上膛时刻、存请求，先不戳相机；
//   ④ 触发：按「谁给这个工位出帧」去重——相机来源按工位的第一台相机，同一台相机只戳一次（SolutionAssembler::triggerCamera，控制锁内，
//      共用相机一帧多站，S-RT-09）；文件 / 文件夹来源的工位调 fireTrigger（节拍器 tick）。控制锁忙时 ≤50 ms 一片地再试，最多 nLockWaitMs；
//   ⑤ 等回复：每 ≤50 ms 看一次停止标志、拆工位门的「正在关」旗与总截止（等帧上限 + 流程余量）；三者任一成立就把自己还没回的请求
//      abortRequest 掉、按 Aborted / Timeout 收场，不再等（晚到的回复落进共享的等待状态，没人看也不会悬空）；
//   ⑥ 映射：回复里「节点.字段」标量按可配置的输出键名（缺省对应 P1-5 节点 x / y / angle / score / aux0x / aux0y / candidate / err，
//      另认 aux1x..aux3y 与 aux0angle..aux3angle）填进 PosResult；图像尺寸从回复里留着的帧上读（读完即放，不囤相机池块）。
//      20261006 ZJH 评审 F1：请求要求辅助点（nAuxMask；20261006 ZJH P2-2a 评审 m3 由个数改为按位置的掩码）而定位节点类型没声明这些输出时，这个位置按「端口拒绝」报、不发请求。
//      20261006 ZJH P1-7：请求的当前品种号随临时参数 product 下发（节点类型声明了才发）；节点的 BV 错误号带回 PosResult::nToolErr（引擎据此认未训练）。
//      20261007 ZJH P2-4a：定位成功、节点又报了 auxMask 而请求要的辅助点它这一拍没写：这个位置按「端口拒绝」报（运行期兜底，装配期已按品种核过）。
// 拆工位门（QReadWriteLock）：请求全程持读锁；SolutionAssembler 的拆工位钩子（stopAll / build 开头）经 AlignAssembler 调 close()：
//   先置「正在关」旗、把登记在案的在途请求逐个 abortRequest（在途的读者 ≤50 ms 内看到旗、自行收场退出）→ 拿写锁（等读者都退出）→ 关门、
//   放手装配器指针。门关着时没有任何线程能拿到 StationRunner*，build 之后换掉的整批工位对象不会被引擎碰到。
//   20261006 ZJH 评审 F1：拿写锁也是分片、有总上限（nCloseWaitMs）——读者被强杀时读锁永远不放，死等就会把主线程拖死；超限则端口永久作废。
// 切曝光（setExposure）：只写相机、不进重连回放副本（setCameraFeatureTransient），曝光毫秒 × 1000 写 ExposureTime（GenICam 微秒）；
//   第一次改某台相机时先读下它当时的值作「基准」，「回到基准」就写回它；品种级参数（bBaseline）把基准换成新值。
// 线程：snapAndSearch / setExposure / isReady / imageSize 在对位引擎线程上调（多个引擎可并发，各自持读锁）；open / close / resetBaselines /
//   noteBaselineFeature 在控制线程（主线程）上调。回复回调在工位线程（或 abortRequest 的调用线程）上跑，只拷数据、唤醒等待方。
// ============================================================================
#include "IPositionPort.h"   // align::IPositionPort、PosRequest、PosResult
#include "AcqSequenceRunner.h"   // 20261014 ZJH Q10c-T3 采集序列执行器与执行模板
#include <QMap>              // 20261014 ZJH Q10c-T3 序列名 → 执行模板
#include <QHash>             // 在途请求表、基准表、图像尺寸缓存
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
struct StationDef;     // 20261007 ZJH P2-4b 前置声明：quarterTurned 只读它的流程（定义在 Station.h）
}

namespace quartz::app {

class SolutionAssembler;   // 20261006 ZJH 前置声明：只存指针

// 20261006 ZJH P1-5b 候补区间起点参数的「待命」值：同一位置工位里没被这一拍请求的定位节点收到它就不搜、判通过。
// 与 BV 粗定位节点的 bv::kBvCandIdle 同值——插件不能含组合根的头、组合根也不含插件私有头，值在两处写死，用例 TestAlignImport 钉住
inline constexpr int kAlignPortCandIdle = -2;

// 20261006 ZJH 定位节点的输出键与临时参数键（空串 = 不用这一项）。缺省值对应 P1-5 的 BV 粗定位节点
// （20261006 ZJH P1-5b 核对：节点输出 x / y / angle / score / aux0x / aux0y / aux0angle / candidate / err / ok，
//  声明参数 candStart / candEnd / candMask / gamma，与下面的缺省逐字相同；节点不出 aux1..aux3，2v2 方式 7/8 由装配期点名拒绝；
//  20261006 ZJH P1-7 再加 product / products，同样逐字相同；
//  20261007 ZJH P2-4a 节点改为声明 aux0..aux3 与 auxMask——102 / 103 / 104 / 105 / 302 的模板真给辅助点，101 仍只有 aux0，
//  装配期按品种模板的能力核、运行期按 auxMask 核）
struct AlignPortKeys;
// 20261027 ZJH A2-a2b 这一拍取角度的键：请求给了就用它（找顶点 = dir），没给用端口缺省
QString alignAngleKeyFor(const align::PosRequest& rq, const AlignPortKeys& keys);

// 20261031 ZJH 位置端口读定位节点输出与下发临时参数时用的键名表
struct AlignPortKeys {
    QString strX = QStringLiteral("x");                   // 20261006 ZJH 主点 x（列，像素）
    QString strY = QStringLiteral("y");                   // 20261006 ZJH 主点 y（行，像素）
    QString strAngle = QStringLiteral("angle");           // 20261006 ZJH 角度（度，BV 正向 = −φ_HALCON）
    QString strScore = QStringLiteral("score");           // 20261006 ZJH 分数
    QString strAux0X = QStringLiteral("aux0x");           // 20261006 ZJH 第二参考点 x
    QString strAux0Y = QStringLiteral("aux0y");           // 20261006 ZJH 第二参考点 y
    // 20261006 ZJH 评审 F1：辅助点 1..3 与四个辅助点的角度（BV CCoordPos 有 4 个辅助点）。2v2 方式 7/8 的重构要 aux0 与 aux1（R-002），
    // 只映射 aux0 时 aux1 恒为 (0,0)，侧边线变成从原点连到主点，交点算错。P1-5 的 BV 粗定位节点只出 aux0；用到方式 7/8 的品种要换出得了
    // aux1 的定位节点，或者在装配期被点名拒绝（AlignAssembler::build），运行期端口也按 PosRequest::nAuxMask 再拦一次
    // 20261007 ZJH P2-4a：BV 粗定位节点的 102 / 103 / 104 / 105 / 302 模板出得了 aux1..aux3（见 strAuxMask）
    QString strAux1X = QStringLiteral("aux1x");           // 20261006 ZJH 辅助点 1 x
    QString strAux1Y = QStringLiteral("aux1y");           // 20261006 ZJH 辅助点 1 y
    QString strAux2X = QStringLiteral("aux2x");           // 20261006 ZJH 辅助点 2 x
    QString strAux2Y = QStringLiteral("aux2y");           // 20261006 ZJH 辅助点 2 y
    QString strAux3X = QStringLiteral("aux3x");           // 20261006 ZJH 辅助点 3 x
    QString strAux3Y = QStringLiteral("aux3y");           // 20261006 ZJH 辅助点 3 y
    QString strAux0Angle = QStringLiteral("aux0angle");   // 20261006 ZJH 辅助点 0 角度（度；没有这一项按 0）
    QString strAux1Angle = QStringLiteral("aux1angle");   // 20261006 ZJH 辅助点 1 角度
    QString strAux2Angle = QStringLiteral("aux2angle");   // 20261006 ZJH 辅助点 2 角度
    QString strAux3Angle = QStringLiteral("aux3angle");   // 20261006 ZJH 辅助点 3 角度
    // 20261007 ZJH P2-4a 节点这一拍实际写了哪些辅助点（位 k = aux k；BV 粗定位节点按工具类型 / 输出模式给）。请求要辅助点（nAuxMask）而
    // 这一位没置：端口按「端口拒绝」报（同装配期 / 发请求前的口径，不拿没写的 (0,0) 去重构）；节点没有这一项 = 不看
    QString strAuxMask = QStringLiteral("auxMask");
    QString strCandidate = QStringLiteral("candidate");   // 20261006 ZJH 成功的模板号
    // 20261007 ZJH P2-4b 定位图的图幅（BV 粗定位节点做完位置的取图变换后的宽高；90° / 270° 与相机原图宽高互换）。节点给了（>0）就用它当
    // PosResult 的图像尺寸并记进缓存（BV 把变换后的图幅交给对位库，B:35186-35192），没给按帧的宽高（原图，变换恒等时两者相同；
    // 20261007 ZJH 评审 M1：定位节点的旋转参数是 90 / 270 时互换后再用，同 imageSize() 没拍过时的规则）
    QString strImageWidth = QStringLiteral("imageWidth");
    QString strImageHeight = QStringLiteral("imageHeight");  // 20261031 ZJH 定位图的高（像素），配合上一行的宽
    QString strErr = QStringLiteral("err");               // 20261006 ZJH BV 错误号（0 = 成功；非 0 = 没找到，文本「Err:%d」）
    QString strOk = QStringLiteral("ok");                 // 20261006 ZJH 节点自己的判定（有这一项且为假 = 没找到）
    // ---- 临时参数（PosRequest → 定位节点参数，只对这一轮生效；节点类型没声明这个键就不下发）----
    QString strParamCandStart = QStringLiteral("candStart");   // 20261006 ZJH 候补区间起点
    QString strParamCandEnd = QStringLiteral("candEnd");       // 20261006 ZJH 候补区间终点
    QString strParamCandMask = QStringLiteral("candMask");     // 20261006 ZJH 候补启用位图（位 j = 模板 j；位 0 恒置）
    QString strParamGamma = QStringLiteral("gamma");           // 20261006 ZJH 软件 Gamma
    // 20261006 ZJH P1-7 按品种切模板（D-102）：当前品种号（节点类型声明了才下发；没声明 = 节点不分品种，各品种共用它的模板，不拒）
    QString strParamProduct = QStringLiteral("product");
    // 20261006 ZJH P1-7 定位节点的品种模板参数（JSON 对象，键 = 品种下标）：hasProductTemplate 只看它有没有这个品种的键
    QString strParamProducts = QStringLiteral("products");
    // 20261007 ZJH P2-4b 定位节点的旋转参数（"0" / "90" / "180" / "270"）：工位还没拍过、图像尺寸只能问相机（原图宽高）时，
    // 以及拍了而节点没报图幅（评审 M1）时，登记的定位节点转了 90° / 270° 就把宽高互换（quarterTurned）；空串 = 不看。
    // 取值与 BV 粗定位节点的取值表（bv::rotationParamValues）一致，用例钉住
    QString strParamRotation = QStringLiteral("rotation");

    // 20261006 ZJH 辅助点 k（0..3）的 x / y / 角度键（越界给空串 = 不用）
    QString auxX(int k) const;
    QString auxY(int k) const;  // 20261031 ZJH 辅助点 k 的 y 键，越界给空串
    QString auxAngle(int k) const;  // 20261031 ZJH 辅助点 k 的角度键，越界给空串
};

// 20261006 ZJH 端口选项
struct AlignPortOptions {
    AlignPortKeys keys;           // 20261006 ZJH 输出键与临时参数键
    int nLockWaitMs = 1000;       // 20261006 ZJH 相机控制锁的总等待（分 ≤50 ms 的片；同 SolutionAssembler::kAlignLockWaitMs）
    int nRunGraceMs = 5000;       // 20261006 ZJH 等帧上限之外给「跑一遍流程」留的余量（等帧超时由工位自己回 Timeout，这里只兜底回复丢失）
    // 20261006 ZJH 评审 F1：关门时等读者退出的总上限（分 ≤50 ms 的片）。读者看到「正在关」旗 ≤ 一片就走，等满它只有一种可能——
    // 某个读者卡在相机 SDK 调用里、或已被强杀（读锁永远不放）。超限不再死等：记 Fatal、端口永久作废，主线程不被拖死
    int nCloseWaitMs = 6000;
    // 20261013 ZJH Q10a-T3：逐台串行戳（改并行之前的老路，只给基准程序比对改前改后；缺省假 = 一拍的相机一次并行戳，裁定 Q10a-R1）
    bool bSerialTrigger = false;
};

// 20261031 ZJH 对位引擎的位置端口：让位置工位拍一帧、跑流程、取回定位节点的原值
class AssemblerPositionPort final : public align::IPositionPort {
public:
    explicit AssemblerPositionPort(const AlignPortOptions& opts = AlignPortOptions());  // 20261031 ZJH 构造：记下选项，门关着，open 之后请求才会真的发出去
    ~AssemblerPositionPort() override;  // 20261031 ZJH 析构时自己关门，还有在途请求就中止
    AssemblerPositionPort(const AssemblerPositionPort&) = delete;              // 20261006 ZJH 不可拷贝：持锁与在途请求
    AssemblerPositionPort& operator=(const AssemblerPositionPort&) = delete;   // 20261006 ZJH 不可赋值

    // 20261006 ZJH 换选项（控制线程，门关着时调；门开着时调也安全，只是在途的那一次仍用旧键）
    void setOptions(const AlignPortOptions& opts);
    AlignPortOptions options() const;                  // 20261006 ZJH 当前选项（拷一份）
    // 20261006 ZJH P1-5b 位置工位名 → 对位配置里登记的全部定位节点名（目标 / 对象 / 标定 Mark；AlignAssembler::build 给）。
    // 一拍只请求其中一部分时，其余节点（类型声明了候补起点键的）随这一拍下发「待命」（kAlignPortCandIdle），不搜、不把工位记录记成 NG——
    // BV 的搜索线程也只跑请求的那一侧工具（04 §4.2）。没登记的节点（用户在位置工位里另加的）不动
    void setStationMarkNodes(const QHash<QString, QStringList>& mapMarkNodes);
    QHash<QString, QStringList> stationMarkNodes() const;   // 20261006 ZJH 当前登记（拷一份；用例与诊断）

    // 20261006 ZJH 开门：记下装配器（build / startAll 之后，控制线程）。之后引擎的请求才会真的发到工位上
    void open(SolutionAssembler* pAssembler);
    // 20261006 ZJH 关门（拆工位钩子里调，控制线程）：中止全部在途请求 → 等读者都退出 → 放手装配器。返回时保证没有线程再碰 StationRunner*。
    // 20261006 ZJH 评审 F1：等读者是 ≤50 ms 一片地试写锁、总共 nCloseWaitMs；超限（读者卡死或被强杀）记 Fatal、端口永久作废（poisoned），
    // 照样返回——之后所有入口不再碰锁、一律失败，open() 也拒绝。没有读者时立即返回
    void close();
    // 20261006 ZJH 评审 F1：只立「正在关」旗并中止在途请求，不等读者（控制线程）。组合根停引擎前先调它：端口里的等待片间看到旗就收场，
    // 引擎线程随之很快退出；之后再 close() 收门
    void beginClose();
    bool isOpen() const;                               // 20261006 ZJH 门开着（任意线程，读锁里读）
    bool isPoisoned() const { return m_bPoisoned.load(); }   // 20261006 ZJH 评审 F1：关门等读者超限过，端口已作废（需重启程序）
    // 20261007 ZJH P2-4b 工位定义 def 里、lstMarkNodes 中第一个在流程里的定位节点的旋转参数（键 strRotationKey）是不是 90° / 270°
    //（是 = 定位图与相机原图宽高互换）。键名空、节点都不在、参数没写（缺省 0°）都返回假。纯函数，任意线程
    static bool quarterTurned(const vision::StationDef& def, const QStringList& lstMarkNodes, const QString& strRotationKey);
    // 20261006 ZJH 重装之后清掉记下的曝光 / 增益基准与图像尺寸缓存（相机对象整批重建，回到方案值；控制线程）
    void resetBaselines();
    // 20261014 ZJH Q10c-T3 装配好的采集序列（序列名 → 执行模板：序列 + 参数集 + 方案参数值；组合根 build 时给，控制线程）。
    // 请求带的序列名不在这里 = 没装配，那一拍拒
    void setAcqSequences(const QMap<QString, AcqRunInput>& mapSeq);
    QStringList acqSequenceNames() const;   // 20261014 ZJH 已装配的序列名（用例与诊断）
    // 20261006 ZJH 设备窗口在线改了某台相机的曝光 / 增益（进了重连回放副本）：记下的基准跟着换，免得下一次「回到基准」把工程师改的值盖回去
    void noteBaselineFeature(const QString& strCamera, const QString& strKey, double dValue);

    // ---- 诊断计数（任意线程）----
    quint64 requestCount() const { return m_nRequests.load(); }     // 20261006 ZJH 发出过的工位请求数
    quint64 abortedCount() const { return m_nAborted.load(); }      // 20261006 ZJH 因停止 / 拆工位 / 截止被中止的工位请求数

    // ---- align::IPositionPort（对位引擎线程）----
    bool isReady(const QString& strStation, const std::atomic<bool>& bStop, QString* pErr) override;
    // 20261031 ZJH 一拍：按请求让各位置工位拍照搜索，结果按请求顺序写进 pOut，超时或停止旗立起就收场
    bool snapAndSearch(const QVector<align::PosRequest>& vecReq, QVector<align::PosResult>* pOut, const std::atomic<bool>& bStop,
                       int nTimeoutMs, QString* pErr) override;
    bool setExposure(const align::PosExposure& exp, const std::atomic<bool>& bStop, QString* pErr) override;  // 20261031 ZJH 切曝光与增益：只写相机，不进重连回放副本
    bool imageSize(const QString& strStation, int* pnWidth, int* pnHeight, const std::atomic<bool>& bStop, QString* pErr) override;  // 20261031 ZJH 取位置工位定位图的宽高，没拍过时问相机并按旋转互换
    // 20261006 ZJH P1-7 定位节点的品种模板（工位定义里的参数 products）非空且没有这个品种的键 → 假；其余（不分品种、节点不在、门关着）→ 真
    bool hasProductTemplate(const QString& strStation, const QString& strMarkNode, int nProduct, const std::atomic<bool>& bStop, QString* pErr) override;

private:
    struct Waiter;   // 20261006 ZJH 一次 snapAndSearch 的共享等待状态（回复回调捕获它的 shared_ptr）
    struct Group;    // 20261006 ZJH 一个工位这一次的请求（同工位的几个位置合并）

    // 20261006 ZJH 进门：≤50 ms 一片地试读锁，片间看停止标志与截止；返回真 = 拿到读锁（调用方负责 unlock）。端口作废时直接返回假
    bool enterGate(const std::atomic<bool>& bStop, qint64 nDeadlineUs);
    // 20261006 ZJH 评审 F1：≤50 ms 一片地试写锁，总共 nMaxMs；返回假 = 等满了还有读者（open / close 用）
    bool lockWriteBounded(int nMaxMs);
    // 20261006 ZJH 在读锁里跑一遍：vecIdx 是这一遍要拍的请求下标；bKeepResult 为假 = 丢帧遍（结果只看取图结局）。返回真 = 每个位置都拿到帧
    bool runPass(const QVector<align::PosRequest>& vecReq, const QVector<int>& vecIdx, bool bKeepResult, QVector<align::PosResult>* pOut,
                 const std::atomic<bool>& bStop, int nTimeoutMs, QString* pErr);
    // 20261006 ZJH 一个请求要下发的临时参数（定位节点声明了哪个键才下发哪个）；需要而节点不支持时返回假并写原因
    bool buildOverrides(const align::PosRequest& req, const QString& strNodeType, QVector<align::PosOverride>* pOut, QString* pErr) const;
    // 20261006 ZJH 按「锁忙就再试」写一个相机参数：≤50 ms 一片、总共 nLockWaitMs、片间看停止标志与「正在关」旗（评审 F1）
    bool writeCameraFeature(const QString& strCamera, const QString& strKey, double dValue, const std::atomic<bool>& bStop, QString* pErr);
    // 20261006 ZJH 同上，读一个相机参数（记基准用）
    bool readCameraFeature(const QString& strCamera, const QString& strKey, double* pValue, const std::atomic<bool>& bStop, QString* pErr);
    // 20261006 ZJH 一台相机的一个参数切到 dValue（bBaseline = 品种级：同时换基准）或回到基准（bUse 为假）
    bool switchFeature(const QString& strCamera, const QString& strKey, bool bUse, double dValue, bool bBaseline, const std::atomic<bool>& bStop,
                       QString* pErr);
    // 20261006 ZJH 评审 F1：定位节点类型声明了这几个辅助点输出没有（要的每个 aux k 的 x / y 键都要声明）；不全时写原因（点名缺哪个键）。
    // 20261006 ZJH P2-2a 评审 m3：nAuxMask 第 k 位 = 要 aux k（PosRequest::nAuxMask）
    bool auxOutputsDeclared(const QString& strNodeType, int nAuxMask, const AlignPortKeys& keys, QString* pErr) const;
    // 20261006 ZJH 位置工位的触发相机（相机来源取第一台相机；文件 / 文件夹来源返回空 = 用 fireTrigger）
    static QString triggerCameraOf(const vision::StationRunner* pRunner);

    mutable QReadWriteLock m_gate;              // 20261006 ZJH 拆工位门：请求持读锁，close 持写锁
    SolutionAssembler* m_pAssembler = nullptr;  // 20261006 ZJH 借用的装配器（写锁里改、读锁里用）
    bool m_bOpen = false;                       // 20261006 ZJH 门开着（写锁里改、读锁里读）
    std::atomic<bool> m_bClosing{false};        // 20261006 ZJH 正在关门：读者每片都看，看到就收场
    std::atomic<bool> m_bPoisoned{false};       // 20261006 ZJH 评审 F1：关门等读者超限（读者卡死 / 被强杀，读锁可能永远不放）：端口永久作废

    mutable QMutex m_mutexOpts;                 // 20261006 ZJH 护 m_opts 与 m_mapMarkNodes
    AlignPortOptions m_opts;                    // 20261006 ZJH 选项
    QHash<QString, QStringList> m_mapMarkNodes;  // 20261006 ZJH P1-5b 位置工位 → 登记的定位节点（不在这一拍请求里的发「待命」）

    QMutex m_mutexInflight;                     // 20261006 ZJH 护 m_mapInflight
    QHash<quint64, vision::StationRunner*> m_mapInflight;   // 20261006 ZJH 在途请求号 → 工位（close 据此 abortRequest；只在门开着时有效）
    std::atomic<quint64> m_nNextReqId{1};       // 20261006 ZJH 下一个请求号（0 留给「不属于任何请求」）

    QMutex m_mutexBaseline;                     // 20261006 ZJH 护 m_mapBaseline
    QHash<QString, double> m_mapBaseline;       // 20261006 ZJH 「相机名/参数键」→ 第一次临时改之前的值（回到基准时写回）

    QMutex m_mutexSize;                         // 20261006 ZJH 护 m_mapSize
    QHash<QString, QSize> m_mapSize;            // 20261006 ZJH 工位名 → 最近一帧的宽高（imageSize 用）

    std::atomic<quint64> m_nRequests{0};        // 20261006 ZJH 诊断：发出过的工位请求数
    std::atomic<quint64> m_nAborted{0};         // 20261006 ZJH 诊断：被中止的工位请求数

    mutable QMutex m_mutexAcq;                  // 20261014 ZJH Q10c-T3 护 m_mapAcq
    QMap<QString, AcqRunInput> m_mapAcq;        // 20261014 ZJH Q10c-T3 序列名 → 执行模板
    AcqSequenceRunner m_acqRunner;              // 20261014 ZJH Q10c-T3 执行器（专用通道线程池；设备访问每拍按此刻的装配器造）
};

}  // namespace quartz::app
