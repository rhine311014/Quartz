#pragma once
// ============================================================================
// 20261005 ZJH BetterVision 对位复刻 P1-4（B / C 阶段，计划「P1-4 引擎」第 2 条）：对位引擎——一个 BV 工位（WS<g>）一个实例、一条线程。
//
// 规格：03 章（§0 指令总表、§1 公共机制、§2 逐条指令、§3 跨指令状态、§4 缺陷）、04 章（§1 运行时、§3 取图曝光、§4 搜索调度、
//       §5 缓存、§6 迭代、§7 线程）、02 章 §2.3–§2.9（标定、对位输入、补偿、求解、输出、迭代）、
//       10 章 §1.2 / §3.2–§3.7 / §3.10–§3.14 / §4（S-CAL、S-PIX、S-OFS、S-SOL、S-OUT、S-ITR、S-HSK、S-MV、S-SNP、S-CMD、S-RT）。
//
// 一拍（foundation::WorkerHost + 链式 QTimer::singleShot，不写死循环；BV 主循环 VA.cpp:1100-5745 的顺序）：
//   第一次启动后等 nStartupDelayMs（S-HSK-02：2 s；之后停了再起 = BV 恢复运行，不再等）→ 每拍「心跳（到期写 B+48）→ 轮询指令块（读到触发先写 B+0=0）→ 分派执行体 → 回复」
//   → 没指令 80 ms 后下一拍、执行过指令 5 ms 后下一拍。指令在一拍里同步执行完，其中**所有等待**（拍照延时、取图、MMVA 到位）
//   都切成 ≤50 ms 的片、每片看停止标志并喂看门狗，所以 stop() 最坏只等在途的一笔 PLC 读写（≤1.05 s）+ 状态写一笔。
//
// 已实现的指令：管理族 FRST / FCHK / FSPC / FGSP / FSSV / FGAL / FALL / FGAC / FALC / FGOF / FOFS / FGPO（B 阶段）；
//               拍照族 FTGT / FTGC / FOBJ / FOBC / FCNT / FCNO（含候补、重试、轴位决策、延时、切曝光、失败也覆盖、落盘，B 阶段）；
//               对位族 FACO / FALG / FAAL / FAAC / FXYA 与拍完即对位（C 阶段，AlignEngineAlign.cpp）；
//               标定族 FCLB（nMarkType=1 九点 + 求精）/ FCCI（C 阶段，AlignEngineCalib.cpp）；
//               20261006 ZJH P2-2a：FMCO / FAFO（AlignEngineP2.cpp），对位族接上 3v3–5v5、对角 / 八字 / 目标固定 / 分区域补偿、居中基准、
//               多目标槽与多标定扩展槽，FACO 固定目标验证中不回复（postInternalCommand + setFixTargetCheckActive）；
//               20261006 ZJH P2-2b：FGTW / FGTP 与跨 PC 目标、FGAP / FGTC、FTGG / FOBG、FWLD / FWDR / FGOW、FSPE、FCPI、FPEP / FPCP / FPRN
//               （AlignEngineP2b.cpp），尺寸复核与手动选点（AlignEngineCheck.cpp）；
//               20261006 ZJH P2-3：FVAS / FVPC 与虚拟对象示教（AlignEngineVirtual.cpp），对位计算接上虚拟对象 Mark 与位置虚拟（Case3）。
//   其余指令按「未实现」处理：清触发、不回复、报警 5001 注明未实现（S-HSK-07、QZ-32）。
//
// 已登记的偏离 BV（差异登记表 P1-4B / P1-4C 两节）：测试旗改显式「顶层一律回复」（S-SNP-09）、FTGC / FCNT 集合版入口失败用本指令的回复（X-26）、
//   测试旗门控的不回复改回失败（X-56 / X-57）、顶层指令结束复位自动对位标志与轮次（X-35 / QZ-33）、候补起点 9 切曝光的越界（UB）改用解析后的起点、
//   成对同步候补每个模板号重拍一帧（端口无「同帧重搜」）、停机中不回复；C 阶段的见 AlignEngineAlign.cpp / AlignEngineCalib.cpp 文件头。
// 选项（缺省与 BV 一致）：QZ-23「切曝光后丢一帧」bDropFrameAfterExposureSwitch（X-65 照抄）；D-011 补偿号写 0 的规则 eOffsetIndexRule；
//   X-23 拍完即对位的补偿号 bAlignAfterSearchUseOffsetIndex（QU-05 待定，缺省照 BV）。
//
// 线程契约：
//   · start / stop / 析构只在控制线程（主线程）上调，彼此串行；status() / setStatusListener() 任意线程可调；
//   · 运行状态（结果槽、轴位槽、粘滞号、当前平台位…）只在引擎线程上读写；外面只能看 status() 的快照；
//   · IBvWordIo、IPositionPort、AlignDataStore 由调用方持有，生命周期长于本对象；引擎运行期间 IBvWordIo 只被引擎线程调用。
// ============================================================================
#include "AlignConfig.h"        // AlignWorkstationConfig、AlignSystemConfig
#include "AlignDataStore.h"     // 运行数据的唯一读写方
#include "AlignEngineTypes.h"   // 错误码、选项、状态快照
#include "AlignSpecialOffset.h"  // 20261006 ZJH P2-2a BenchOffsetSource：居中基准偏差取 C 还是 O
#include "BvLink.h"             // 协议语义层
#include "BvParamDecode.h"      // P 参数解码
#include "IManualPickPort.h"    // 20261006 ZJH P2-2b 手动选点端口
#include "IPositionPort.h"      // 位置端口
#include <QHash>                // 品种的未存盘改动
#include <QSet>                 // 切曝光后要丢一帧的位置
#include <QString>              // 名字与报错
#include <QVector>              // 槽与位置列表
#include <array>                // 20261006 ZJH P2-3 位置虚拟实拍的两个位置
#include <atomic>               // 停止标志
#include <cstdint>              // std::int32_t
#include <deque>                // 20261006 ZJH P2-2a 内部指令队列
#include <functional>           // 20261006 ZJH P2-2a persistProductEdit 的改法回调
#include <memory>               // unique_ptr
#include <mutex>                // 状态快照锁
#include <vector>               // 帧序列、位置集合

namespace quartz::foundation {
class WorkerHost;   // 20261005 ZJH 前置声明：头文件不拖进 Qt 的 QThread / QObject
}

namespace quartz::align {

class AlignEngine {
public:
    // 20261005 ZJH ws / sys：结构配置（按值保存）；pIo：PLC 字读写；pPort：位置端口；pStore：本工位运行数据（须已 load 成功）
    AlignEngine(const AlignWorkstationConfig& ws, const AlignSystemConfig& sys, IBvWordIo* pIo, IPositionPort* pPort,
                AlignDataStore* pStore, const AlignEngineOptions& opts = AlignEngineOptions());
    ~AlignEngine();                                       // 20261005 ZJH 还在跑就按「退出」停
    AlignEngine(const AlignEngine&) = delete;             // 20261005 ZJH 不可拷贝：持线程
    AlignEngine& operator=(const AlignEngine&) = delete;  // 20261005 ZJH 不可赋值

    // 20261005 ZJH 启动：校验配置与依赖、品种只补不删（S-CFG-08）、从当前品种的 SearchData 恢复结果槽（S-SNP-10）、起线程。
    // 失败返回假并写 *pErr（已翻译），什么都不起
    bool start(QString* pErr);
    // 20261005 ZJH 停止运行（即急停，S-RT-02 / S-MV-06）：立即打断一切等待，在途指令判失败（停机中不回复）；
    // 线程退出前写一次视觉状态：bExit = 假写「挂起」2，真写「软件退出」3（S-HSK-08，选项开时）
    void stop(bool bExit = false);
    bool isRunning() const { return m_bRunning.load(); }        // 20261005 ZJH 线程在跑
    const QString& name() const { return m_ws.strName; }        // 20261005 ZJH BV 工位名
    const AlignWorkstationConfig& config() const { return m_ws; }   // 20261005 ZJH 结构配置

    AlignEngineStatus status() const;                           // 20261005 ZJH 状态快照（线程安全）
    void setStatusListener(AlignEngineStatusListener fn);       // 20261005 ZJH 状态监听（引擎线程上调，不得阻塞）
    // 20261006 ZJH P1-4D：等引擎线程把手上这条指令做完（含回复），最多 nMaxMs；返回真 = 此刻不在执行指令。
    // 组合根重装工位时用：先关位置端口（在途的拍照立刻回失败）→ 等这条指令把「失败」回给 PLC → 再 stop()。
    // 不等的话 stop() 置的停止标志会让执行体走「停机中不回复」，PLC 收不到任何回复只能干等自己的超时。
    // 控制线程调（每 ≤5 ms 看一次标志，不碰引擎的运行状态）；没在跑直接返回真
    bool waitIdle(int nMaxMs) const;
    // 20261006 ZJH P1-4D：引擎线程此刻是否在执行一条指令（任意线程读）。
    // 20261029 ZJH 全仓审核 A1-3：也含「正在轮询读指令块」那一段（轮询读到触发会当场清 B+0，指令从那一刻起已被收下）
    bool inCommand() const { return m_bInCommand.load(); }
    // 20261006 ZJH 评审 F7：只置停止标志、不等线程（控制线程调）。组合根停多个引擎时先对全部引擎调它、再逐个 stop() 收线程——
    // 各引擎同时开始收尾，总等待 ≈ 最慢的那一个，而不是逐个相加。没在跑是空操作；之后必须再调 stop() 才算停完
    void requestStop(bool bExit = false);
    // 20261006 ZJH 评审 F7：暂停接收新指令（控制线程调，任意时刻）。置位后引擎线程不再轮询指令块（PLC 的触发留在 B+0 上，
    // 等恢复运行后再收——同 BV 挂起先停接收），手上那条照常做完并回复。组合根重装前用：关端口 → 暂停接收 → 共同截止内等在途指令回完 → 停。
    // 下一次 start() 自动放开
    void holdCommands(bool bHold) { m_bHoldCommands.store(bHold); }

    // 20261006 ZJH P2-2a：固定目标验证（BV m_bIsExecuteFixTargetCheck，界面在 P2-5；S-CMD-15）。任意线程调。
    // 置位期间引擎不轮询 PLC、不写心跳（BV 工作线程见到它直接 continue，VA.cpp:1165），只执行 postInternalCommand 投进来的内部指令；
    // 其间**内部** FACO 不查「目标 / 对象已拍好」、不回复（VA.cpp:34384 / 34400、44876 / 44987）。
    // 20261006 ZJH 评审 m5：只管内部指令——旗在 PLC 的 FACO 收下之后才置上时，那条 PLC FACO 照常检查、照常回复（BV 按全局旗判，同样的竞态会让 PLC 干等，【修】）。
    // 20261006 ZJH 评审 M1：不跨启停——stop() 收尾与 start() 都把它复位（界面要接着验证就在启动后重新置位）
    void setFixTargetCheckActive(bool bActive) { m_bFixTargetCheck.store(bActive); }
    bool fixTargetCheckActive() const { return m_bFixTargetCheck.load(); }   // 20261006 ZJH 当前是否在固定目标验证中
    // 20261006 ZJH P2-2a：投递一条内部指令（任意线程调）：引擎线程下一拍、先于 PLC 轮询执行；内部指令一律不回复 PLC（S-SNP-09），
    // 结果看状态快照（指令计数、最近输出、错误码）。没在跑返回假并写 *pErr（已翻译）；排队上限 16 条，满了同样返回假。
    // 20261006 ZJH 评审 m4：白名单只放 FACO（BV 固定目标验证对话框直接调的就是 OnlineAlignExFACO），类别强制按表内指令（Normal）执行；
    // 其余指令拒绝并在 *pErr 点名。20261006 ZJH 评审 M1：队列不跨启停——stop() 收尾与 start() 清空，停之前没取走的内部指令作废
    bool postInternalCommand(const BvCommand& cmd, QString* pErr);
    // 20261006 ZJH P2-3：投递一步虚拟对象示教（BV「计算虚拟对象位置」对话框，08 §4.4.2；界面在 P2-5）。任意线程调：与内部指令同一条队列，
    // 引擎线程下一拍、先于 PLC 轮询执行，一律不回复 PLC；结果看状态快照的 virtualTeach（nSeq 涨 1）。没在跑 / 排队已满返回假并写 *pErr
    // 20261007 ZJH P2-5b 评审 m3：投进去时分配请求号（*pnRequestId 可空；投不进去时不写），做完回显到状态快照 virtualTeach.nLastRequestId
    bool postVirtualTeach(const AlignVirtualTeachRequest& req, QString* pErr, quint64* pnRequestId = nullptr);
    // 20261007 ZJH P2-3 评审 M1（D-149 订正）：请求一次「对位工具重载」——界面（对位品种页）写了品种参数之后调。BV 界面改产品参数一定伴随一次
    // 工具重载（单平台产品设置 StopNow 挂起 → 弹窗 → UpdateCurVisionASMTool → InitAlignTool → SetProductAlignerParam → 恢复，VisionASMDLG:2527-2640；
    // 运行中主界面的「产品设置」按钮禁用，VisionASMDLG:3759），只有 PLC 指令 FVAS / FVPC 改的不重载。任意线程调、不阻塞、多次合并成一次：
    // 只置一个原子旗，引擎线程在下一条指令（含内部指令与示教步）取品种时先按当前品种重新锁存对位工具参数；引擎没在跑时等下次启动（启动必重载）
    void reloadToolParams();

    // 20261006 ZJH P2-2b：手动选点端口（S-HSK-12、04 §4.6、QU-10）。只在引擎没运行时设（控制线程）；nullptr = 没接——
    // 开着手动选点时一律按「没选成」失败（指令照定位失败回复）。端口由调用方持有、生命周期长于本对象
    void setManualPickPort(IManualPickPort* pPort) { m_pManualPick = pPort; }
    IManualPickPort* manualPickPort() const { return m_pManualPick; }   // 20261007 ZJH P2-5b 接的是哪个端口（组合根与用例核对接线）
    const AlignEngineOptions& options() const { return m_opts; }        // 20261007 ZJH P2-5b 引擎选项（组合根按结构配置给的值，用例核对 D-149 修正开关）
    // 20261006 ZJH P2-2b：FCPI 切显示工位事件（S-CMD-17）；任意线程设，引擎线程调（不得阻塞）
    void setDisplaySwitchListener(AlignDisplaySwitchFn fn);
    // 20261006 ZJH P2-2b：FPEP / FPCP 对定位模板的动作事件；任意线程设，引擎线程调（不得阻塞）
    void setProductOpListener(AlignProductOpListener fn);

private:
    class Worker;          // 20261005 ZJH 线程对象（分拍调度）
    friend class Worker;   // 20261005 ZJH 它要调 onThreadStarted / tick / onThreadStopping

    // ---------------------------------------------------------------- 类型
    enum class MarkSide { Target, Object };   // 20261005 ZJH 拍的是哪一侧
    // 20261005 ZJH 候补模板区间的规则（03 §1.5「候补模板规则」表）
    enum class CandidateRule {
        Fixed0,                   // 20261005 ZJH 只用模板 0（单位置 FCNT）
        SystemAndProduct,         // 20261005 ZJH FTGT / FOBJ / FCNO / FCNT 全部与集合版：系统与产品开关都开才走候补，可成对同步
        SystemAndProductNoSync,   // 20261005 ZJH 单位置 FCNO：开关都开时 [0,4]，没有同步分支
        ProductFromStart,         // 20261005 ZJH FTGC / FOBC：只看产品开关，起点按规则 S（P2−1），可成对同步（20261006 ZJH P2-2b：FGTW / FGTP / FGTC 同）
        ProductFromStartNoSync,   // 20261006 ZJH P2-2b FGOW：只看产品开关，开时 [S, 4]、没有同步分支（单位置）
        FixedRange                // 20261006 ZJH P2-2b FGAP：区间由执行体按 P2 定好（SnapSpec::nFixedCand），不看任何开关
    };
    // 20261005 ZJH 「对象拍照平台位置一致」时取哪个缓存轴位槽
    enum class ObjectAxisCache {
        FirstPosition,     // 20261005 ZJH 首个要拍的位置（FOBJ / FOBC / FCNT 单位置与集合版）
        PositionZeroFullN  // 20261005 ZJH 位置 0，且要求缓存满 N 个（FCNT 全部位置版）
    };

    // 20261005 ZJH 一次「拍照 + 定位」的规格（BV 各 OnSerialCamera…/OnSingleCamera… 执行体的公共骨架）
    struct SnapSpec {
        BvCmd eCmd = BvCmd::Unknown;                            // 20261005 ZJH 哪条指令（日志）
        MarkSide eSide = MarkSide::Target;                      // 20261005 ZJH 拍哪一侧
        std::vector<int> vecPos;                                // 20261005 ZJH 要拍的位置
        CandidateRule eRule = CandidateRule::SystemAndProduct;  // 20261005 ZJH 候补规则
        int nStartRaw = 0;                                      // 20261005 ZJH FTGC / FOBC 的起始候补原值 P2−1（切曝光的参数校验用）
        BvCandidateStart start;                                 // 20261005 ZJH 起始候补按规则 S 解码（9 = 用该位置上次成功的模板）
        bool bExposureWithStart = false;                        // 20261005 ZJH 切曝光带起始候补（FTGC / FOBC）；否则候补 0
        bool bRetryDelay2 = false;                              // 20261005 ZJH 重拍前再等延时 2（单位置 FCNT，S-SNP-05）
        ObjectAxisCache eObjectCache = ObjectAxisCache::FirstPosition;   // 20261005 ZJH 对象「位置一致」取哪个缓存
        bool bCheckTargetTool = true;                           // 20261005 ZJH 预检哪一侧的模板（FCNT 查对象、FCNO 查目标）
        // 20261006 ZJH P2-2a：同步写当前扩展号的扩展槽（BV FTGT / FTGC / FOBJ / FOBC 与闭环内部拍对象调 SetTemp*_MultiEx；FCNT / FCNO 不调）
        bool bWriteExSlots = false;
        // ---- 20261006 ZJH P2-2b ----
        bool bReadAxis = true;               // 20261006 ZJH 取轴位并写轴位槽（FGAP / FGTC 不读轴、不写轴位槽，03 §2.11 / §2.30）
        bool bDeferExImages = false;         // 20261006 ZJH 工作槽整侧拷进扩展槽要等整次成功（FGTW / FGTP / FGTC：BV 失败时不调 SetTemp*_MultiEx）
        bool bRetryTargetDelay = false;      // 20261006 ZJH 重拍前再等目标延时（FGTC，S-SNP-05）
        bool bRetryObjectDelay2 = false;     // 20261006 ZJH 重拍前再等对象延时 2（开着延时 2 时，FGAP / FGOW，S-SNP-05）
        int nFixedCand = 0;                  // 20261006 ZJH CandidateRule::FixedRange 的模板号（区间 [n, n]）
        bool bManualPick = true;             // 20261006 ZJH 定位仍失败时按平台选项弹手动选点（03 §1.5 第 8 步；FTGG 类不拍照的没有）
        // ---- 20261006 ZJH P2-2b 评审 ----
        bool bCheckTool = true;              // 20261006 ZJH 预检该侧定位工具（FGTP 不查，VA:35207-35227）
        bool bSwitchExposure = true;         // 20261006 ZJH 按（位置, 候补）切曝光（FGOW 整条没有 CameraExposureSetting）
        bool bExposureRaw = false;           // 20261006 ZJH 切曝光的候补号用 nStartRaw 原值（FGAP：P2−1，<0 参数错整次不切，≥5 表外回相机基准）
    };
    // 20261006 ZJH P2-2a：一次对位计算的输入（BV 对位工具里的目标 / 对象结果与轴位）。按指令从工作槽、扩展槽、多目标槽或居中十字拼出来
    struct AlignInput {
        QVector<AlignSearchSlot> vecTarget;   // 20261006 ZJH 目标（像点、OK、拍照轴位），N 个
        QVector<AlignSearchSlot> vecObject;   // 20261006 ZJH 对象（像点、OK），N 个
        QVector<Axis3> vecObjectAxis;         // 20261006 ZJH 对象「交给对位库」的轴位，N 个
        // 20261006 ZJH P2-2b 跨 PC 模式 1（BV SetIsReadTargetPlatformPos(TRUE)）：目标直接用 PLC 读回的平台坐标，不再按像点换算、不查目标标定与 OK、
        // 不做目标重构，换算前先把读回的点平移回各自拍照轴位的口径（BAT:34494-34516）。只在分离工位（Case2）生效——BV Case1 不看这个旗。
        // 20261006 ZJH 评审 M6（主会话裁定照 BV）：居中基准那一次同样用读回的坐标（BAT:34436-34439 读旗为真时不重算 m_TargetMarkPlatformPos），
        // 只是目标轴位换成十字的 0
        bool bReadTargetPlatform = false;
        QVector<CoordPos> vecTargetPlat;      // 20261006 ZJH 目标平台坐标，N 个（读回的位置 = PLC 值；其余 = 按工作槽现算的）
        QVector<bool> vecTargetPlatOk;        // 20261006 ZJH 上面各点有没有值（现算失败的位置为假，对位时报 −8）
    };
    // 20261005 ZJH 一次「拍照 + 定位」的结局
    struct SnapOutcome {
        bool bPrecheckOk = false;     // 20261005 ZJH 预检通过（品种、位置、映射、相机）
        bool bAxisOk = false;         // 20261005 ZJH 取到了轴位
        Axis3 axis;                   // 20261005 ZJH 用的轴位
        bool bSnapOk = false;         // 20261005 ZJH 每次采图都拿到了帧
        bool bSearched = false;       // 20261005 ZJH 真的搜过（成对同步一个模板都没启用时为假）
        bool bSearchOk = false;       // 20261005 ZJH 全部位置定位成功
        QVector<PosResult> results;   // 20261005 ZJH 最后一次搜索的结果（与 vecPos 同序）
    };
    // 20261005 ZJH 一个品种在内存里、还没存盘的改动（BV FALL / FALC 只改内存的产品参数，FSSV 才落盘）
    struct ProductOverlay {
        bool bPrecision = false;      // 20261005 ZJH 改过精度
        double dX = 0.0;              // 20261005 ZJH 精度 X
        double dY = 0.0;              // 20261005 ZJH 精度 Y
        double dD = 0.0;              // 20261005 ZJH 精度 D
        bool bMaxTimes = false;       // 20261005 ZJH 改过最多对位次数
        int nMaxTimes = 1;            // 20261005 ZJH 最多对位次数
    };
    // 20261006 ZJH P2-3 内部队列的一项：内部指令（FACO，固定目标验证）或一步虚拟对象示教
    struct InternalItem {
        bool bTeach = false;                 // 20261006 ZJH 真 = 虚拟对象示教
        BvCommand cmd;                       // 20261006 ZJH 内部指令（bTeach 假时）
        AlignVirtualTeachRequest teach;      // 20261006 ZJH 示教一步（bTeach 真时）
    };
    // 20261005 ZJH 当前这条指令的执行记录（回复、错误，进状态快照）
    struct CommandCtx {
        BvCommand cmd;                // 20261005 ZJH 指令
        bool bReplied = false;        // 20261005 ZJH 回复过
        bool bReplyOk = false;        // 20261005 ZJH 回复的帧都写成功
        int nResultCode = 0;          // 20261005 ZJH 回复的结果码 R
        qint64 nStartUs = 0;          // 20261005 ZJH 开始时刻（单调时钟）
    };

    // ---------------------------------------------------------------- 线程（AlignEngine.cpp）
    void onThreadStarted(Worker* pWorker);   // 20261005 ZJH 线程起来：记下线程对象、下发当前品种的相机参数
    void onPollingStarted();                 // 20261005 ZJH 启动延时结束：心跳计时起点
    void onThreadStopping();                 // 20261005 ZJH 线程收尾：写一次挂起 / 退出状态
    // 20261006 ZJH 评审 M1：作废上一轮运行的内部指令队列与固定目标验证旗（start() 起线程之前、stop() 收完线程之后调；控制线程）
    void discardInternalState();
    int tick();                              // 20261005 ZJH 一拍；返回下一拍的延时（ms），−1 = 不再调度
    bool stopRequested() const;              // 20261005 ZJH 停止标志
    bool sleepSliced(int nMs);               // 20261005 ZJH 分片睡（≤50 ms 一片），被停止打断返回假
    void feedWatchdog();                     // 20261005 ZJH 喂看门狗（长指令的等待里调）

    // ---------------------------------------------------------------- 指令分派（AlignEngine.cpp）
    void executeCommand(const BvCommand& cmd);       // 20261005 ZJH 一条指令：日志 → 分派 → 收尾复位 → 状态
    void dispatchNormal(const BvCommand& cmd);       // 20261005 ZJH 表内 PLC 指令分派
    void handleSilentClass(const BvCommand& cmd);    // 20261005 ZJH 未知 / 已注释 / 视觉主动 / 握手前：只清触发（已清）、按类报警
    void handleNotImplemented(const BvCommand& cmd);  // 20261005 ZJH 未实现的表内指令：按未知处理并注明

    // ---------------------------------------------------------------- 管理族（AlignEngineManage.cpp）
    // 20261005 ZJH 执行体签名一律 (const BvCommand&)：分派走成员函数指针表，不用写全 70 多个枚举值的 switch
    void cmdFrst(const BvCommand& cmd);      // 20261005 ZJH FRST 复位（只写 [1]，不清缓存）
    void cmdFchk(const BvCommand& cmd);      // 20261005 ZJH FCHK 握手
    void cmdFspc(const BvCommand& cmd);      // 20261005 ZJH FSPC 切品种
    void cmdFgsp(const BvCommand& cmd);      // 20261005 ZJH FGSP 取品种号
    void cmdFssv(const BvCommand& cmd);      // 20261005 ZJH FSSV 存品种
    void cmdFgal(const BvCommand& cmd);      // 20261005 ZJH FGAL 取精度
    void cmdFall(const BvCommand& cmd);      // 20261005 ZJH FALL 设精度（读备用轴位，不落盘）
    void cmdFgac(const BvCommand& cmd);      // 20261005 ZJH FGAC 取最多次数
    void cmdFalc(const BvCommand& cmd);      // 20261005 ZJH FALC 设最多次数（不落盘）
    void cmdFgof(const BvCommand& cmd);      // 20261005 ZJH FGOF 取补偿
    void cmdFofs(const BvCommand& cmd);      // 20261005 ZJH FOFS 设补偿（读备用轴位，落盘）
    void cmdFgpo(const BvCommand& cmd);      // 20261005 ZJH FGPO 取最近一次产品偏差
    bool switchProduct(int nTarget, QString* pErr);           // 20261005 ZJH 切品种：存当前号、清 OK 再从 SearchData 恢复（C-04）
    bool applyProductCameras(int nProduct, QString* pErr);    // 20261005 ZJH 下发品种级相机参数（S-CFG-13；没有就算成功）
    bool persistProduct(int nProduct, const OffsetEntry* pOffset, int nOffsetGroup, QString* pErr);   // 20261005 ZJH 把内存改动（+ 一组补偿）落盘
    int familyProductIndex(int nFamily, int nChild) const;    // 20261005 ZJH 大小品种：大品种 + 小品种 → 全局品种号（没有返回 −1）
    bool familyOf(int nProduct, int* pnFamily, int* pnChild) const;   // 20261005 ZJH 大小品种：全局品种号 → 大品种 + 小品种

    // ---------------------------------------------------------------- 拍照族（AlignEngineSnap.cpp）
    void cmdFtgt(const BvCommand& cmd);      // 20261005 ZJH FTGT 目标拍照
    void cmdFtgc(const BvCommand& cmd);      // 20261005 ZJH FTGC 目标候补拍照
    void cmdFobj(const BvCommand& cmd);      // 20261005 ZJH FOBJ 对象拍照
    void cmdFobc(const BvCommand& cmd);      // 20261005 ZJH FOBC 对象候补拍照
    void cmdFcnt(const BvCommand& cmd);      // 20261005 ZJH FCNT 对象拍照、目标设为图像中心
    void cmdFcno(const BvCommand& cmd);      // 20261005 ZJH FCNO 目标拍照、对象设为图像中心
    // 20261005 ZJH 目标 / 对象拍照的公共流程（FTGT/FTGC 与 FOBJ/FOBC 只差侧别、候补规则与参数槽）
    void snapCommand(const BvCommand& cmd, MarkSide eSide, bool bCandidate);
    SnapOutcome captureAndSearch(const SnapSpec& spec);        // 20261005 ZJH 预检 → 切曝光 → 取轴位 → 写轴位槽 → 延时 → 采图搜索 → 重试 → 写结果槽
    bool precheckSnap(const SnapSpec& spec);                   // 20261005 ZJH 预检（失败已记错误码）
    // 20261005 ZJH 按（位置, 候补）切曝光，返回各位置这一轮的软件 Gamma；切成功的位置记进 *pSwitched（可空，「切后丢一帧」用）
    QHash<int, double> switchExposure(const SnapSpec& spec, QSet<int>* pSwitched);
    // 20261006 ZJH P2-2b：按该侧模板级曝光表切一个位置（BV CameraExposureSetting(位置, 类型, 候补)）并更新跨指令的软件 Gamma；
    // 返回真 = 端口切成功（失败只报警）；*pbGamma（可空）= 这个（位置, 候补）开着 Gamma。切曝光与 FSPE 共用
    bool applyTemplateExposure(MarkSide eSide, int nPos, int nCand, bool* pbGamma);
    bool targetAxis(const SnapSpec& spec, Axis3* pOut);        // 20261005 ZJH 目标侧取轴位（03 §1.5 三档）
    bool objectAxis(const SnapSpec& spec, Axis3* pOut);        // 20261005 ZJH 对象侧取轴位（03 §1.5 六档）
    bool readPlcAxis(Axis3* pOut);                             // 20261005 ZJH 寄存器版 MNPS：读 B+14（不重试）
    int objectDelayMs() const;                                 // 20261005 ZJH 对象拍照延时（延时 1 / 2 规则，S-SNP-03）
    // 20261005 ZJH 一次「采图 + 搜索」：返回假 = 采图失败（错误码已记）；*pbAllOk = 全部定位成功
    bool searchOnce(const SnapSpec& spec, const std::vector<std::pair<int, int>>& vecRanges, const QHash<int, double>& mapGamma,
                    QVector<PosResult>* pResults, bool* pbAllOk);
    // 20261005 ZJH 按候补规则搜一遍（成对同步逐个模板号搜，不同步每位置一个区间）；返回假 = 采图失败
    bool searchWithRule(const SnapSpec& spec, const QHash<int, double>& mapGamma, SnapOutcome* pOut);
    int resolveStart(const SnapSpec& spec, int nPos) const;    // 20261005 ZJH 规则 S：起始候补（9 = 该位置上次成功的模板）
    void applyResults(const SnapSpec& spec, const QVector<PosResult>& vecResults, const std::vector<std::pair<int, int>>& vecRanges);
    void setDefaultTargetSlots();            // 20261005 ZJH 分离时把非目标那一半填 (0,0,0)+OK、轴位清零（SetDefaultTargetSearchMarkPos）
    void setDefaultObjectSlots();            // 20261005 ZJH 分离时把非对象那一半填 (0,0,0)+OK、轴位清零（SetDefaultObjectSearchMarkPos）
    // 20261005 ZJH 当前品种的 SearchData 落盘：只换掉要存的那一侧（BV SaveTargetPosInfo / SaveObjectPosInfo 各存各的），
    // 另一侧保留盘上的；失败只记日志（BV 不检查返回值）
    void persistSearch(bool bTarget, bool bObject);
    bool objectPersistAllowed() const;       // 20261005 ZJH 对象侧落盘规则：非自动对位或自动对位第 1 轮（S-SNP-10）
    void setSideSucceed(MarkSide eSide, bool bOk);   // 20261005 ZJH 置「已拍好」旗
    // 20261005 ZJH 一次 snapAndSearch 失败后按各位置的取图结局归类记错误码（掉线 3002 > 超时 3001 > 没在采集 3000 > 其它 3003；停止 9100）
    void noteSnapFailure(const QVector<PosResult>& vecRes, const QString& strErr);
    // 20261006 ZJH 评审 m7：记下位置 nPos 这一次取到的图像宽高（BV m_vImageSearch：任何采图拿到帧都更新——拍照族、FCLB、FAFO）；
    // 宽高非正或位置越界不记。分离工位的居中十字按它生成
    void noteImageSize(int nPos, int nWidth, int nHeight);

    // ---------------------------------------------------------------- 对位族（AlignEngineAlign.cpp）
    // 20261005 ZJH 闭环对位（FAAL / FAAC / FXYA）的差别（03 §2.17、§2.18、§2.20）
    struct LoopSpec {
        BvCmd eCmd = BvCmd::FAAL;            // 20261005 ZJH 哪条指令（回复码）
        bool bCandidate = false;             // 20261005 ZJH 拍对象走 FOBC 的候补（FAAC / FXYA）；否则走 FOBJ 的规则（FAAL）
        BvCandidateStart start;              // 20261005 ZJH 起始候补（规则 S，FAAC / FXYA 的 P2）
        int nStartRaw = 0;                   // 20261005 ZJH 起始候补原值 P2−1（切曝光的参数校验用）
        bool bAllowSendOffsetToPlc = true;   // 20261005 ZJH 目标补偿有「发 PLC」选项（FXYA 没有：总是叠进运动量）
        bool bRecomputeTargetOk = true;      // 20261005 ZJH 入口按逐位置 OK 重算「目标已拍好」（FAAL 是；FAAC / FXYA 直接用旗）
        // 20261006 ZJH P2-2b 评审 M1：读跨 PC 目标（FAAL / FAAC 是；FXYA 不读、不改读平台坐标旗，入口无条件查「目标已拍好」，VA:58887-60049）
        bool bReadCrossPcTarget = true;
        // 20261006 ZJH P2-2b 评审 m6：跨 PC 读回的位置号越界时记的码（模式 1 / 模式 2）。FAAL 都 4021；FAAC 模式 1 不设码（Ok）、模式 2 记 1004
        AlignErrCode eCrossPcErrPlatform = AlignErrCode::GetTargetMarkPlatformPosIndexErr;
        AlignErrCode eCrossPcErrImage = AlignErrCode::GetTargetMarkPlatformPosIndexErr;
    };
    void cmdFaco(const BvCommand& cmd);      // 20261005 ZJH FACO 只算偏差（S-CMD-01…03）
    void cmdFalg(const BvCommand& cmd);      // 20261005 ZJH FALG 一次对位，回绝对位（S-CMD-04）
    void cmdFaal(const BvCommand& cmd);      // 20261005 ZJH FAAL 视觉自驱闭环（S-CMD-05、S-ITR-01…06）
    void cmdFaac(const BvCommand& cmd);      // 20261005 ZJH FAAC 候补闭环（S-CMD-06）
    void cmdFxya(const BvCommand& cmd);      // 20261005 ZJH FXYA 对象候补闭环（S-CMD-06，XYPD 专属行为归 P6）
    void loopAlignCommand(const BvCommand& cmd, const LoopSpec& spec);   // 20261005 ZJH 闭环对位的公共流程（拍对象 → 算 → 判 → 动）
    // 20261005 ZJH 对位族的公共预检（CheckSysParamIsSafe / CheckObjectSearchToolValid / CheckAllCameraIsGrabing / CheckProductIsSafe），失败已记错误码
    bool alignPrecheck(bool bToolCheckFirst);
    bool objectToolsValid();                 // 20261005 ZJH 对象定位工具有效（对象位置都映射了工位与对象节点）
    bool targetToolsValid();                 // 20261006 ZJH P2-2b 评审 m5 目标定位工具有效（BV CheckTargetSearchToolValid：目标位置都映射了工位与目标节点，失败记 2011）
    // 20261006 ZJH P1-7 按品种切模板（D-102）：原 P1-5b 的 templatesMissing（按导入登记拒拍）撤销——位置工位装了全部品种的模板、
    // 请求带当前品种号，没有模板时由定位节点报未训练（noteUntrained 按 BV 的定位工具无效记码）
    // 20261006 ZJH 拍照族与 FCLB 都不预查（D-103 / R-037 照 BV）：FCLB 照常走第 1 点、拍照，标定节点报未训练时由 calibSnap 记 2015
    // 20261006 ZJH P1-7 结果里定位节点报未训练（posToolUntrained）的位置：记 eCode（2011 / 2010 / 2015）并点名品种、返回真；没有返回假
    bool noteUntrained(const QVector<PosResult>& vecResults, AlignErrCode eCode);
    bool camerasReady();                     // 20261005 ZJH 本工位映射的全部位置工位都能拍（X-16【修】一律检查）
    // 20261005 ZJH 设三个补偿号（粘滞，S-CMD-08 / S-OFS-05）：补偿号与下料补偿号按 eOffsetIndexRule，目标固定补偿号只收 [0,25)
    void applyOffsetIndices(int nOffset, int nBench, int nTarFix, bool bSetBench, bool bSetTarFix);
    // 20261005 ZJH 按逐位置 OK 重算「已拍好」旗（S-RT-07）。20261006 ZJH P2-3 bVirtualSubset：位置虚拟时该侧只看实拍的两个位置
    //（FACO / FALG / FAAL 是，VA:34123-34192、55139-55216、57539-57617；拍完即对位不是，VA:33433-34095 没有虚拟分支）
    void recomputeSucceedFlags(bool bTarget, bool bObject, bool bVirtualSubset = false);
    // 20261005 ZJH 对位计算（BV ExecuteAlign 的 Case1 / Case2，02 §2.5–§2.8）：像素→平台 → 对象重构 → 补偿 → 目标换算 → 目标轴修正 →
    // 目标重构 → 目标补偿 → 求解 → 四个输出量。成功写 m_poseRaw* 与 m_lastOutputs；失败记 7100…7109 并返回假。
    // 20261006 ZJH P2-2a：输入改为显式的 AlignInput（扩展槽 / 多目标 / 居中十字由调用方拼好）；bInnerBench = 居中基准的那一次
    //（补偿走基准补偿表、不做目标补偿与目标固定补偿）。顺序照 BV Case1 / Case2：对象 像素→平台 → 重构 → 补偿 → 八字；
    // 目标 像素→平台 → 轴修正（分离且开目标固定补偿时扣标定轴差）→ 重构 → 目标补偿 → 目标固定补偿（分离、非内部基准）→ 求解
    bool runAlignment(int nAlnIndex, const AlignInput& in, bool bInnerBench = false);
    // 20261006 ZJH P2-2b 评审 M3：读目标平台坐标时把读回的点平移回各自拍照轴位的口径（BAT:34494-34516 对位、25835-25863 FAFO 求取同一段）：
    // 非随平台移动、非 XYPD 时 T += s⊙(A_tar[N−1] − A_tar,i)，否则原样（轴位取对位输入里的目标轴位）
    CoordPos readTargetAddBack(const AlignInput& in, int nPos, const CoordPos& tp) const;
    // ---- 20261006 ZJH P2-2a：扩展槽、多目标槽、居中基准、分区域补偿（AlignEngineP2.cpp）----
    bool extensionEnabled() const { return m_ws.nCalibExtensionNum > 0; }   // 20261006 ZJH 开着多标定扩展
    int clampExIndex(int nEx) const;           // 20261006 ZJH 对位工具 SetAlignExProductIndex：越出 [0, 扩展数] 归 0（T:24896-24906）
    BvAlignFamilyOptions familyOptions() const;   // 20261006 ZJH 对位族复用字段的解码选项（多目标、多扩展、AlignExProduct、上一次多目标号）
    AlignInput workingInput() const;           // 20261006 ZJH 工作槽拼成的输入（m_search + m_vecObjectAxisAlign）
    // 20261006 ZJH 对位前按扩展号装载（SetObject/TargetInfoToAlignTool_MultiEx）：开着扩展取扩展槽 nEx，否则工作槽
    AlignInput loadAlignInput(int nEx) const;
    // 20261006 ZJH 多目标覆盖（开着多目标时）：「目标已拍好」= 第 k 槽 OK；OK 时目标换成第 k 槽，工作槽的目标像点与轴位也被它覆盖（BV 副作用照抄）
    void applyMultiTargetOverride(AlignInput* pIn);
    QVector<AlignSearchSlot> workingTargets() const;   // 20261006 ZJH 工作槽目标（BV 居中计算后「设置实时的目标」用的就是它，m_vpTargetPlatformAxisPos + m_mpTargetMarkImagePos）
    // 20261006 ZJH 分区域补偿（S-OFS-09；VA.cpp:34480-34515）：启用时把补偿号与下料补偿号都设成区号（条件不成立时设成指令自带的号，照 BV 副作用）；
    // 区号查不出（配置非法，D-113）记 5000 返回假
    bool applyRegionOffset(int nCmdOffsetIndex, int nTarFixOffsetIndex);
    // 20261006 ZJH 居中基准对位（S-ITR-07）：目标换成图像中心十字（轴位 0）、按内部基准算一次，取基准偏差（C 或 O）与基准绝对位；失败记码返回假
    bool runBenchCenter(int nAlnIndex, const AlignInput& in, BenchOffsetSource eSource, Pose* pBench, Axis3* pBenchAxis);
    QVector<AlignSearchSlot> crossBenchTargets() const;   // 20261006 ZJH 居中十字（分离：目标位置按最近取图尺寸生成；不分离：对象拍照附带的那份）
    // 20261006 ZJH Bench 区帧（开着居中基准才有，B+72 按 YXD 排）：编不出（D-013）记 4005 返回假
    bool benchFrames(const Pose& poseBench, std::vector<BvFrame>* pvecOut);
    void syncExAxis(const SnapSpec& spec, const Axis3& axis);   // 20261006 ZJH 拍照取到轴位后写扩展槽 / 多目标槽的轴位（SetTemp*_MultiEx、SetTempMutiTargetPlatformPos）
    void syncExImages(MarkSide eSide);                          // 20261006 ZJH 结果写进工作槽后整侧拷进当前扩展槽（SetTemp*MarkSearchResults_MultiEx）
    void ensureP2Slots();                                       // 20261006 ZJH 扩展槽 / 多目标槽 / 十字 / 图像尺寸表按配置补齐形状
    void cmdFmco(const BvCommand& cmd);      // 20261006 ZJH FMCO 一次算 N 组补偿（S-CMD-14）
    void cmdFafo(const BvCommand& cmd);      // 20261006 ZJH FAFO 目标固定补偿（03 §2.42、S-OFS-08）
    // 20261006 ZJH FAFO 计算步：对位输入 → 对象 / 目标平台坐标 → 退回目标标定轴位 → 求取（R-045 不重构不补偿）。
    // 20261006 ZJH P2-2b：in 由调用方给（跨 PC 模式 1 时目标是读回的平台坐标）
    bool computeTargetFixOffsetNow(const AlignInput& in, OffsetEntry* pFix);

    // ---- 20261006 ZJH P2-3：虚拟对象 Mark 与位置虚拟（AlignEngineVirtual.cpp）----
    void cmdFvas(const BvCommand& cmd);      // 20261006 ZJH FVAS 虚拟 Mark 开关（03 §2.26：改品种并立即落盘，回 [58, R]）
    void cmdFvpc(const BvCommand& cmd);      // 20261006 ZJH FVPC 位置虚拟模式与产品尺寸（03 §2.45：模式越出 0..4 归 0、读 B+22 两组 XY 当尺寸）
    // 20261006 ZJH 某侧生效的位置虚拟模式：系统总开关开且当前品种（存档 + 内存改动，现取）该侧开着时给模式 0..3，否则 −1。
    // 拍照位置码 11、FACO / FALG / FAAL 判「已拍好」、闭环拍对象、FAFO 求取、a0、标定后的虚拟拷贝都用它（BV 各处读的就是当前品种参数）。
    // 20261007 ZJH 评审 m5（D-152 订正）：另要求位置数 = 8，否则两侧都按没开（对位分派不经这里，Case3 而 N ≠ 8 照旧回 −10）
    int positionVirtualMode(MarkSide eSide) const;
    // 20261006 ZJH 闭环（FAAL / FAAC）拍对象的位置：分离 ∧ 系统开 ∧ 品种对象虚拟开 → 实拍两位置；否则对象侧（分离前半 / 不分离全部）。
    // X-33【修】：BV 在「系统开、品种对象没开」时 FAAL 拍后半、FAAC 拍 {0,1,2,3}，Quartz 一律前半
    std::vector<int> loopObjectPositions() const;
    // 20261006 ZJH 本条指令品种（m_prodCmd）的虚拟对象偏移表：补零到 N·(1 + 扩展数) 项（BV 加载时按这个长度补零）
    std::vector<Vec2> virtualObjectOffsetTable() const;
    // 20261006 ZJH 对象点换成虚拟对象点（02 §2.5.6 回放，BAT:24480-24632）：品种开着虚拟对象时 *pvecObj 换成回放结果（角度 0、辅助点 0），
    // 没开原样返回真；回放不成（位置数组合不支持、偏移表下标越界）记 −7 返回假（BV 返回 FALSE 不设错误号，Quartz 记码）
    bool applyVirtualObject(std::vector<CoordPos>* pvecObj);
    // 20261006 ZJH 位置虚拟补角点（02 §2.5.5）：pvecSide = 该侧 4 个点（对象 0..3 或目标 4..7）；尺寸 ≤ 0 或模式非法返回假（不改）
    bool completeSideCorners(MarkSide eSide, int nMode, std::vector<CoordPos>* pvecSide) const;
    // 20261006 ZJH 某侧位置虚拟实拍的两个位置（positionVirtualMode ≥ 0 且两个位置都在 [0, N) 才给真）。D-152【修】：BV 的实拍子集写死 0..7，
    // 位置数不足 8 时目标侧 {4..7} 越界（.at() 抛异常）；Quartz 这时按「没开位置虚拟」走常规半区（拍照、已拍好、闭环拍对象），对位分派另回 −10
    bool positionVirtualPair(MarkSide eSide, std::array<int, 2>* pPair) const;
    // 20261006 ZJH 本条指令（m_prodCmd）某侧交给重构 / 补角点的位置虚拟模式：系统总开关 ∧ 品种该侧开 ∧ N = 8 时给模式，否则 −1
    //（BV ExeTarget/ObjectPlatformPosRestruct_4VS4 与 Get*MarkPlatformPosForCheck 的同一条件，BAT:20269、23030、18453、21760）
    int sideVirtualMode(MarkSide eSide) const;
    // 20261006 ZJH a0 在对象轴位表里的下标（BAT:26581-26644 GetAlignPlatformMovementResults）：分离 ∧ 系统开 ∧ 品种对象虚拟开时按模式取
    //（0→0、1→2、2→0、3→1），否则分离取前半最后一个、不分离取最后一个；品种现取（同对位工具里的参数）。越界 −1
    int absoluteBaseIndexNow() const;
    // 20261006 ZJH D-149 锁存对位工具里的两项（虚拟对象使能、产品尺寸）：loadRuntime（启动、切品种）调，取该品种的存档 + 内存改动
    void latchToolParams(int nProduct);
    // 20261007 ZJH 评审 M1：界面请求过重载（reloadToolParams 置的旗）就按当前品种重新锁存一次并清旗；productAvailable 开头调（引擎线程）
    void consumeToolReload();
    // 20261006 ZJH 一步虚拟对象示教（引擎线程，tick 从内部队列取出后调）
    void executeVirtualTeach(const AlignVirtualTeachRequest& req);
    bool teachSnapObject(int nPos, QString* pWhy);    // 20261006 ZJH 拍对象一个位置（BV SingleCameraAlignerObjectSearchExFOBJ：读轴、模板 0、不回复）
    bool teachSnapVirtual(int nPos, QString* pWhy);   // 20261006 ZJH 拍虚拟对象一个位置（BV FVOJ）
    // 20261006 ZJH 两种拍照的公共流程：读 PLC 轴位 → 写轴位槽 → 开着搜索曝光时切曝光并等 200 ms → 采图 → 模板 0 搜 → 写结果槽
    bool teachSnapOne(int nPos, bool bVirtual, QString* pWhy);
    bool teachCompute(int nEx, QString* pWhy);        // 20261006 ZJH 按结果槽求偏移
    bool teachComputeManual(int nEx, const QVector<Vec2>& vecManual, QString* pWhy);   // 20261006 ZJH 手输偏移（只不分离 2 位）
    bool teachSave(int nEx, const QVector<Vec2>& vecOffsets, QString* pWhy);   // 20261006 ZJH 存偏移
    void refreshTeachSlots();                          // 20261006 ZJH 把两张结果槽的 OK 抄进示教状态（publishStatus 前调）

    // ---- 20261006 ZJH P2-2b：跨 PC 目标、FGTW / FGTP、FGAP / FGTC、回读类、FSPE / FCPI、品种管理（AlignEngineP2b.cpp）----
    enum class CrossPcResult { Local, Loaded, Failed };   // 20261006 ZJH 目标来源：本机（模式 0）/ 已从临时区读好 / 失败（错误码已记）
    // 20261006 ZJH 跨 PC 目标（S-CMD-16、03 §1.7「目标来源」）：模式 2 读 T 起 41 个双字（图像坐标 + 轴位）写进工作槽与对位输入；
    // 模式 1 读 33 个双字（平台坐标 + 轴位），对位输入换成「读平台坐标」；位置号不在 [N/2, N) 记码返回 Failed——
    // 码按指令与模式不同（FACO 两种都 5000；FALG 模式 1 记 4021、模式 2 记 5000；FAAL 记 4021），由调用方给。
    // bPlatformModeOnly：只认模式 1（FAFO 计算步，模式 2 在那里按本机处理）
    // 20261006 ZJH P2-2b 评审：码给 AlignErrCode::Ok 表示「BV 不设码」（FAAC 模式 1）。读平台坐标旗是对位工具状态（BV m_bReadTargetPlatformPos）：
    // 这里按模式置（模式 1 真、其余假，读之前就置）；模式 1 读成功后读回的坐标记进对位工具（FXYA 不读也不改，沿用它们，评审 M1）
    CrossPcResult loadCrossPcTarget(AlignInput* pIn, AlignErrCode eErrPlatform, AlignErrCode eErrImage, bool bPlatformModeOnly = false);
    // 20261006 ZJH P2-2b 评审 M1：把对位工具里的读平台坐标旗与上一次读回的目标平台坐标装进对位输入（FXYA 用：BV 不调 SetIsReadTargetPlatformPos）
    void applyStickyTargetPlatform(AlignInput* pIn) const;
    // 20261006 ZJH 目标位置 nPos 按对位输入里的像点与轴位换算成平台坐标（BV GetTargetMarkPlatformPos 的一个位置，槽 c = nPos + N·e）
    bool targetPlatformOf(const AlignInput& in, int nPos, CoordPos* pOut) const;
    // 20261006 ZJH 对象位置 nPos 的平台坐标（BV GetObjectMarkPlatformPos：按工作槽换算全部位置、原地刷新 K-11 旧值表）；这个位置换算不出返回假
    bool objectPlatformOf(int nPos, CoordPos* pOut);
    void cmdFgtw(const BvCommand& cmd);      // 20261006 ZJH FGTW 拍目标、平台坐标 + 轴位写临时区（03 §2.41）
    void cmdFgtp(const BvCommand& cmd);      // 20261006 ZJH FGTP 拍目标、像素坐标 + 轴位写临时区（03 §2.43）
    void crossPcTargetSnap(const BvCommand& cmd, bool bPixel);   // 20261006 ZJH FGTW / FGTP 的公共流程
    void cmdFgap(const BvCommand& cmd);      // 20261006 ZJH FGAP 对象相对图像中心的偏差（03 §2.11、S-SNP-11）
    void cmdFgtc(const BvCommand& cmd);      // 20261006 ZJH FGTC 目标相对图像中心的偏差（03 §2.30、S-SNP-11）
    void imageCenterSnap(const BvCommand& cmd, MarkSide eSide);  // 20261006 ZJH FGAP / FGTC 的公共流程
    void cmdFtgg(const BvCommand& cmd);      // 20261006 ZJH FTGG 回读目标像点（03 §2.10）
    void cmdFobg(const BvCommand& cmd);      // 20261006 ZJH FOBG 回读对象像点（03 §2.14）
    void readBackImage(const BvCommand& cmd, MarkSide eSide);    // 20261006 ZJH FTGG / FOBG 的公共流程
    void cmdFwld(const BvCommand& cmd);      // 20261006 ZJH FWLD 查 Mark 平台坐标（03 §2.24）
    void cmdFwdr(const BvCommand& cmd);      // 20261006 ZJH FWDR 查 Mark 到旋转中心的半径（03 §2.28）
    void platformPosQuery(const BvCommand& cmd, bool bRadius);   // 20261006 ZJH FWLD / FWDR 的公共流程
    void cmdFgow(const BvCommand& cmd);      // 20261006 ZJH FGOW 拍对象取平台坐标（03 §2.29）
    void cmdFspe(const BvCommand& cmd);      // 20261006 ZJH FSPE 预切曝光（03 §2.34）
    void cmdFcpi(const BvCommand& cmd);      // 20261006 ZJH FCPI 切显示工位（03 §2.35、S-CMD-17）
    void cmdFpep(const BvCommand& cmd);      // 20261006 ZJH FPEP 清空品种（03 §2.39）
    void cmdFpcp(const BvCommand& cmd);      // 20261006 ZJH FPCP 复制品种
    void cmdFprn(const BvCommand& cmd);      // 20261006 ZJH FPRN 改品种名（名字从临时区读）
    // 20261006 ZJH 位置 nPos 的图像宽高：优先最近一次取到的帧，没取过问端口；都没有返回假
    bool positionImageSize(int nPos, int* pnWidth, int* pnHeight);
    // 20261006 ZJH 品种管理的号换算（03 §2.39）：大品种 nFa、小品种 nChd（−1 = 整个大品种）→ 涉及的全局品种号；越界记码返回假
    bool resolveProductSet(int nFa, int nChd, std::vector<int>* pvecProducts);
    bool clearProduct(int nProduct, QString* pErr);              // 20261006 ZJH 清空一个品种（参数、标定、SearchData 回缺省，名字 "------"）
    bool copyProduct(int nSrc, int nDst, QString* pErr);         // 20261006 ZJH 复制一个品种（参数含名字、标定、SearchData）
    // 20261006 ZJH 发模板动作事件（没接只记日志）。20261007 ZJH P2 收口 M2：带回执、分片等监听方把定位模板同步到运行实例
    //（上限 nProductOpAckTimeoutMs、看停止标志）；超时 / 同步失败 / 停止返回假并写原因，调用方按品种动作失败回 PLC
    bool emitProductOp(AlignProductOp eOp, int nSrc, int nDst, QString* pErr);

    // ---- 20261006 ZJH P2-2b：尺寸复核与手动选点（AlignEngineCheck.cpp）----
    // 20261006 ZJH 「检查用」平台坐标（BV GetTarget/ObjectMarkPlatformPosForCheck）：该侧每个位置按自己的轴位换算（对象写进 K-11 旧值表），
    // 分离且目标随平台时目标归一到标定轴位，需要重构时重构；返回假 = 有位置换算不出（调用方跳过复核）
    bool platformForCheck(MarkSide eSide, const AlignInput& in, std::vector<Vec2>* pvecPts);
    // 20261006 ZJH 「检查用」目标平台坐标的全部 N 个位置（FGTW 回 PLC 的也是它）：*pvecOk 标出各位置换算成功与否；没有标定返回假
    bool targetPlatformAll(const AlignInput& in, std::vector<CoordPos>* pvecOut, std::vector<bool>* pvecOk);
    int checkInfoIndex(MarkSide eSide) const;                          // 20261006 ZJH 该侧用第几个检查组（按扩展号或 0）
    bool sideMarksReady(MarkSide eSide, const AlignInput& in) const;   // 20261006 ZJH 该侧参与复核的位置是否全部 OK（K-24）
    // 20261006 ZJH 改当前品种第 nIdx 个检查组并落盘（本条指令的品种副本同步改；失败只记日志）
    void saveCheckInfo(int nIdx, const std::function<void(AlignCheckInfo&)>& fnEdit);
    // 20261006 ZJH 尺寸复核：距离（S-IN-04；输入模式录入标准、检查模式超差记 2025 / 2024 返回假）、角度与两位置角度（X-47 修正开关打开才查）。
    // 返回真 = 通过（含点未齐、位置数不支持、换算不出而跳过）
    bool checkSizeDistance(MarkSide eSide, const AlignInput& in);
    bool checkSizeAngle(MarkSide eSide, const AlignInput& in);
    bool checkSizeAngleTwoPos(MarkSide eSide, const AlignInput& in);
    // 20261006 ZJH P2-2b 评审 m10：本工位是拾取 / 点胶工位（平台表原值 PlatformPick / EnableGlue 非 0；导入写在工位 extra 的 bvPlatformTable 里）
    bool platformPickOrGlue() const;
    // 20261006 ZJH 拍照阶段的复核（S-SNP-12、03-AC-19）：按指令规则（FTGT / FTGC / FOBJ / FOBC / FCNO / FCNT / FGTW）做；失败已记码
    bool snapSizeChecks(const SnapSpec& spec);
    // 20261006 ZJH 手动选点（04 §4.6）：对仍失败的位置逐个请界面选点，选成的写进结果槽；全部选成返回真。开着「通知 PLC」时前后写 B+56
    bool manualPickFailed(const SnapSpec& spec, SnapOutcome* pOut);
    // 20261006 ZJH 等一次手动选点（每 ≤20 ms 看停止标志与超时，喂看门狗）；超时 / 停止时撤销请求，*pWhy 写没选成的原因
    ManualPickState waitManualPick(const ManualPickRequest& req, ManualPickResult* pOut, QString* pWhy);
    // 20261006 ZJH 品种落盘的通用版：叠上内存改动（FALL / FALC）再执行 fnEdit（FAFO 写目标固定补偿用）
    bool persistProductEdit(int nProduct, const std::function<void(AlignProduct&)>& fnEdit, QString* pErr);
    bool alignFailed(AlignError eErr, const QString& strDetail);   // 20261005 ZJH 记对位错误号（「Err:%d 」+ 描述），恒返回假
    // 20261005 ZJH 下发 MMVA 并等到位（S-MV-01…06）：每片 ≤50 ms、看停止标志、喂看门狗；失败已记错误码。pPrev 非空时发差值（P1 只有 FCLB 不用）
    bool driveMmva(const Axis3& axisAbs, const Axis3* pPrev = nullptr);
    // 20261005 ZJH 闭环内部拍对象（FOBJ / FOBC 的执行体，内部调用一律不回复，S-SNP-09）：成功写结果槽、按规则落盘、置「对象已拍好」
    bool snapObjectsInternal(const std::vector<int>& vecPos, const LoopSpec& spec);
    void consumeSnapState();                 // 20261005 ZJH FACO / FALG 成功后清非基准一侧的 OK 并落盘（S-CMD-09）
    std::vector<int> objectPositions() const;   // 20261005 ZJH 对象侧位置：分离取前半 [0,N/2)，否则 [0,N)
    std::vector<int> targetPositions() const;   // 20261005 ZJH 目标侧位置：分离取后半 [N/2,N)，否则 [0,N)
    Vec2 targetOffset() const;               // 20261005 ZJH 本条指令用的目标补偿 (dx, dy)（产品「对位目标补偿」关闭时为 0）
    // 20261005 ZJH 拍完即对位（S-REG-07、03 §2.15 末尾 FACOAfterSearch）：成功回轴位（绝对或相对），失败照样带轴（S-HSK-10）
    bool executeAlignAfterSearch(BvCmd eCmd, const BvAlignAfterSearch& aas);

    // ---------------------------------------------------------------- 标定族（AlignEngineCalib.cpp）
    void cmdFclb(const BvCommand& cmd);      // 20261005 ZJH FCLB 标定（nMarkType=1：九点 + 正反旋转 + 回零 12 次 MMVA + 求精，S-CAL-02 / 08 / 10）
    void cmdFcci(const BvCommand& cmd);      // 20261005 ZJH FCCI 复制标定（S-CAL-12）
    // 20261005 ZJH 走位到位后拍一张标定 Mark（位置 nPos、模板区间 [0,0]）：成功写像点与图像尺寸；失败已记错误码（k 只进说明）
    bool calibSnap(int nPos, int k, Vec2* pImg, Vec2* pImageSize);

    // ---------------------------------------------------------------- 回复（AlignEngine.cpp）
    void replyResult(BvCmd eCmd, BvResultKind eKind, const std::vector<BvFrame>& vecPre = {},
                     const std::vector<std::int32_t>& vecExtras = {});                       // 20261005 ZJH 一般回复
    // 20261005 ZJH 带轴回复；20261006 ZJH P2-2a 加 vecPre：Bench 区等先写的数据块（按序给）
    void replyWithAxis(BvCmd eCmd, BvResultKind eKind, const Axis3& axis, const std::vector<BvFrame>& vecPre = {});
    void replyCodeOnly(BvCmd eCmd);                                                          // 20261005 ZJH FRST 只写 [码]
    void replyDesignSilence(BvCmd eCmd, const QString& strWhy);                              // 20261005 ZJH 设计内不回复（X-55 开关打开时回失败）
    bool replyAllowed();                                                                      // 20261005 ZJH 停机中不回复
    void noteReply(const BvIoReport& rep, int nResultCode);                                  // 20261005 ZJH 记回复结果
    std::vector<BvFrame> backupFrame(const Axis3& v);                                        // 20261005 ZJH BK 区 [X,Y,D]（不排 YXD）

    // ---------------------------------------------------------------- 运行数据与状态（AlignEngine.cpp）
    // 20261005 ZJH 从运行数据装当前品种的结果槽（先清再恢复）。20261006 ZJH P2-2b R-066：不碰对位工具状态（最近输出、残留偏差、K-11 旧值表）
    bool loadRuntime(int nProduct, QString* pErr);
    // 20261006 ZJH 评审 F4：BV GetAlignPlatformMovementResults 的现算版——当前对象轴位 a0（最近一次拍对象写进的轴位）+ 对位工具里
    // 残留的平台偏差（上一次求解的原始平台偏差；从没对过为 0），按当前品种的输出反向开关换成绝对位 A。FALG 失败回复带它。
    // 20261006 ZJH P2-2b R-066 订正：原注「切品种后为 0」不成立——BV 对位工具不随切品种 / 挂起恢复重建，残留偏差跨启停、跨 FSPC 保留
    Axis3 currentMovementAxis() const;
    bool productAvailable(AlignProduct* pOut);            // 20261005 ZJH 当前品种（含未存盘改动）；不可用时记错误码（CheckProductIsSafe）
    AlignProduct effectiveProduct(int nProduct, bool* pbOk) const;   // 20261005 ZJH 某品种 = 存档 + 内存改动
    void setError(AlignErrCode eCode, const QVector<int>& vecPos = {}, const QString& strDetail = QString());   // 20261005 ZJH 记内部错误码（S-HSK-11）
    void noteIoError(const BvIoReport& rep);              // 20261005 ZJH 记通信失败
    static AlignErrCode ioErrorCode(BvIoError eError);    // 20261005 ZJH 读失败的分类 → BV 通信错误码（4001 / 4004 / 4005 / 4006）
    void logProcess(const QString& strLine);              // 20261005 ZJH 过程日志（进日志文件 + 最近日志）
    static QString signedText(qint64 n);                  // 20261005 ZJH 译文日志里的带号整数（"+5000" / "-5000" / "+0"，S-LOG-02）
    void publishStatus();                                 // 20261005 ZJH 刷新状态快照并通知监听
    QString positionStation(int nPos) const;              // 20261005 ZJH 位置 → Quartz 工位名（没映射为空）
    QString positionNode(int nPos, MarkSide eSide) const;  // 20261005 ZJH 位置 → 目标 / 对象节点名（没映射为空）
    int positionNum() const { return m_ws.nPositionNum; }  // 20261005 ZJH 位置数 N

    // ---------------------------------------------------------------- 依赖与配置（构造后不变）
    const AlignWorkstationConfig m_ws;     // 20261005 ZJH 结构配置
    const AlignSystemConfig m_sys;         // 20261005 ZJH 系统级配置
    IBvWordIo* m_pIo = nullptr;            // 20261005 ZJH PLC 字读写（借用）
    IPositionPort* m_pPort = nullptr;      // 20261005 ZJH 位置端口（借用）
    AlignDataStore* m_pStore = nullptr;    // 20261005 ZJH 运行数据（借用）
    const AlignEngineOptions m_opts;       // 20261005 ZJH 节拍与超时

    // ---------------------------------------------------------------- 线程
    std::unique_ptr<BvLink> m_pLink;                     // 20261005 ZJH 协议语义层（每次 start 新建，运行期间只在引擎线程上用）
    std::unique_ptr<foundation::WorkerHost> m_pHost;     // 20261005 ZJH 线程宿主（一次性，每次 start 新建）
    Worker* m_pWorker = nullptr;                         // 20261005 ZJH 线程对象（只在引擎线程上用：喂看门狗）
    std::atomic<bool> m_bStop{false};                    // 20261005 ZJH 停止标志：stop() 置，等待每片都看
    std::atomic<bool> m_bExitOnStop{false};              // 20261005 ZJH 这次停止写「软件退出」而不是「挂起」
    std::atomic<bool> m_bRunning{false};                 // 20261005 ZJH 线程在跑
    std::atomic<bool> m_bPoisoned{false};                // 20261005 ZJH 上次停止被强杀：协议层状态不可信，拒绝再启动
    std::atomic<bool> m_bInCommand{false};               // 20261006 ZJH P1-4D：引擎线程正在执行一条指令（waitIdle 看它）；20261029 ZJH A1-3：从轮询之前到 finishCommand
    std::atomic<bool> m_bStartupDelayDone{false};        // 20261006 ZJH P1-4D：启动延时（S-HSK-02）已经等过一次：之后的重启 = BV 的恢复运行，不再等
    std::atomic<bool> m_bHoldCommands{false};            // 20261006 ZJH 评审 F7：暂停接收新指令（holdCommands 置、start 清；tick 看它）
    std::atomic<bool> m_bFixTargetCheck{false};          // 20261006 ZJH P2-2a：固定目标验证中（setFixTargetCheckActive 置；tick 与 FACO 看它）
    mutable std::mutex m_mutexInternal;                  // 20261006 ZJH P2-2a：护内部指令队列（投递在任意线程、取出在引擎线程）
    std::deque<InternalItem> m_queInternal;              // 20261006 ZJH P2-2a：内部指令队列（postInternalCommand 投、tick 取）；20261006 ZJH P2-3 也装虚拟对象示教
    quint64 m_nTeachRequestSeq = 0;                      // 20261007 ZJH P2-5b 评审 m3：示教请求号计数（m_mutexInternal 护；本对象内单调、不随启停清零）
    // 20261007 ZJH 评审 M1：界面请求的对位工具重载还没做（reloadToolParams 任意线程置、consumeToolReload 引擎线程取并清；loadRuntime 锁存前清）。
    // 不进内部队列：一来多次改参合并成一次、不占 16 条的排队上限；二来队列只在每拍开头取，取完到读 PLC 指令之间投进来的重载会被下一条指令越过，
    // 旗在取品种时看，写品种（界面线程）先于置旗，下一条指令一定读到新值
    std::atomic<bool> m_bToolReloadPending{false};

    // ---------------------------------------------------------------- 运行状态（只在引擎线程上读写；线程不在时控制线程可读写）
    int m_nProduct = 0;                      // 20261005 ZJH 当前品种号（品种与标定同号，S-CFG-16）
    AlignSearchData m_search;                // 20261005 ZJH 目标 / 对象结果槽 + 轴位槽（SearchData 口径，落盘即它）
    QVector<Axis3> m_vecObjectAxisAlign;     // 20261005 ZJH 对象「交给对位库」的轴位（每轮都写；SearchData 里的是首轮 / 手动才写的 Temp 槽）
    QVector<bool> m_vecTargetAxisKnown;      // 20261005 ZJH 目标轴位槽有没有值（BV 槽为空 = 「位置一致」取缓存失败）
    QVector<bool> m_vecObjectAxisKnown;      // 20261005 ZJH 对象轴位槽有没有值
    bool m_bTargetSucceed = false;           // 20261005 ZJH 「目标已拍好」（m_bTargetMarkSearchSucceed）
    bool m_bObjectSucceed = false;           // 20261005 ZJH 「对象已拍好」（m_bObjectMarkSearchSucceed）
    int m_nOffsetIndex = 0;                  // 20261005 ZJH 粘滞：补偿号（S-CMD-08；当前品种的，见下面的按品种表）
    int m_nBenchOffsetIndex = 0;             // 20261005 ZJH 粘滞：下料补偿号
    int m_nTarFixOffsetIndex = 0;            // 20261005 ZJH 粘滞：目标固定补偿号
    // 20261006 ZJH 评审 F2：三个粘滞号在 BV 里存在**每个品种**的 CAlignerParam 里（VA.cpp:34262-34287 同时写产品参数与工具），
    // 切品种时 InitAlignTool 把目标品种的参数整份交给对位工具（VA.cpp:30674），工具里的当前号随之换成目标品种自己的（构造初值 0，
    // vsAlignToolParam.cpp:3342 / 3346 / 3407）；不落盘（Job.xml 不存这三个号），重启后各品种都回到 0。
    // 所以这里按品种记：applyOffsetIndices 写当前品种那一格，loadRuntime（启动、切品种）从目标品种那一格取回，没设过取 0
    struct OffsetIndexSet {
        int nOffset = 0;                     // 20261006 ZJH 补偿号
        int nBench = 0;                      // 20261006 ZJH 下料补偿号
        int nTarFix = 0;                     // 20261006 ZJH 目标固定补偿号
    };
    QHash<int, OffsetIndexSet> m_mapOffsetIndex;   // 20261006 ZJH 品种号 → 该品种的三个粘滞号（只在引擎线程上读写；跨启停保留 = BV 挂起 / 恢复）
    // 20261005 ZJH 粘滞：扩展号（20261006 ZJH P2-2a 起按指令设，越出 [0, 扩展数] 归 0）。
    // 20261006 ZJH 评审 M2：只在构造时为 0、只由指令改——跨停止 / 运行、跨切品种保留（BV m_nAlignnExProductIndex 只在对位工具构造 BAT:341
    // 与 SetAlignExProductIndex BAT:24902-24908 赋值，对位工具只在 m_pAlignerTool 为空时新建 VA.cpp:30607、析构才释放 B:853）
    int m_nExProductIndex = 0;
    int m_nMultiTargetIndex = 0;             // 20261005 ZJH 粘滞：多目标号（20261006 ZJH P2-2a 起按指令设，[0,8)）
    // 20261006 ZJH P2-2a：扩展槽（1 + 扩展数 组；没开扩展为空）与多目标槽（8 组；没开多目标为空），落盘进 SearchData（S-SNP-13）
    QVector<AlignSearchExSlots> m_vecEx;              // 20261006 ZJH 扩展槽（对象槽 axisPlatform = 每轮交给对位库的轴位）
    QVector<AlignSearchMultiTarget> m_vecMultiTarget;  // 20261006 ZJH 多目标槽
    QVector<AlignSearchSlot> m_vecCrossBench;         // 20261006 ZJH 居中十字（BV m_mpCrossBenchMarkImagePos：对象拍照附带图像中心，不落盘）
    QVector<Vec2> m_vecLastImageSize;                 // 20261006 ZJH 各位置最近一次取到的图像宽高（0 = 还没取过；分离时十字用，BV m_vImageSearch）
    bool m_bInternalCmd = false;                      // 20261006 ZJH 当前在执行的是内部指令（一律不回复，S-SNP-09）
    bool m_bAutoAlign = false;               // 20261005 ZJH 自动对位中（顶层指令结束复位，QZ-33）
    int m_nAlignTime = 1;                    // 20261005 ZJH 当前对位轮次（1 起；顶层指令结束复位，QZ-33）
    int m_nLastAlignTime = 1;                // 20261005 ZJH 最近一次闭环对位的轮次（只供显示）
    bool m_bHasCurPlatform = false;          // 20261005 ZJH 视觉记录的当前平台位是否有效
    Axis3 m_axisCurPlatform;                 // 20261005 ZJH 视觉记录的当前平台位（MMVA 成功后 = 下发的绝对位，S-MV-07）
    // 20261006 ZJH P2-2b R-066：下面四项与 K-11 旧值表是「对位工具」状态，只在构造时初始化，跨启停、跨切品种保留（BV 对位工具不重建）
    bool m_bHasOutputs = false;              // 20261005 ZJH 有没有算过对位
    AlignOutputs m_lastOutputs;              // 20261005 ZJH 最近一次对位的 P / C / O / A（FGPO、拍完即对位失败时回的 A）
    Pose m_poseRawProduct;                   // 20261005 ZJH 最近一次求解的原始产品偏差（未乘 s，迭代判定与一次对位精度用）
    Pose m_poseRawPlatform;                  // 20261005 ZJH 最近一次求解的原始平台偏差
    // 20261005 ZJH 对象平台坐标（K-11：某位置换算失败时沿用这里的旧值，BV 成员 m_ObjectMarkPlatformPos）。
    // 20261006 ZJH 评审 m6：口径同 BV 成员——对位计算写的是**重构之后**的点（BV 在成员上原地重构，BAT:33295 / 34190），
    // FAFO 计算步也写它（换算成功的位置，不重构；BAT:25473 GetObjectMarkPlatformPos 同样写成员）
    std::vector<CoordPos> m_vecObjectPlatCache;
    // 20261006 ZJH P2-2b 评审 M1：读目标平台坐标旗（BV m_pAlignerTool->m_bReadTargetPlatformPos）与上一次模式 1 读回后对位工具里的目标平台坐标
    //（BV m_TargetMarkPlatformPos）。对位工具状态：只在构造时初始化，跨启停、跨切品种保留（R-067）。FACO / FALG / FAAL / FAAC / 拍完即对位 /
    // FAFO 计算步按跨 PC 模式置（模式 1 真、其余假），FMCO 置假，FXYA 不碰——FXYA 在旗为真时沿用这里的坐标
    bool m_bToolReadTargetPlat = false;
    QVector<CoordPos> m_vecToolTargetPlat;    // 20261006 ZJH 目标平台坐标（N 个；读回的位置 = PLC 值，其余 = 读的那一次现算的）
    QVector<bool> m_vecToolTargetPlatOk;      // 20261006 ZJH 各点有没有值
    quint64 m_nMmvaCount = 0;                // 20261005 ZJH 累计下发的 MMVA 次数（状态快照，用例数动作）
    int m_nLastReportTimes = 0;              // 20261005 ZJH 最近一次对位记下的「次数」（过程信息口径）
    int m_nCheckTargetDistanceIndex = 0;     // 20261005 ZJH 码 19 / 20 时置的目标距离索引（影响分离时的缺省填充）
    QHash<int, ProductOverlay> m_mapOverlay;  // 20261005 ZJH 品种在内存里还没存盘的改动（FALL / FALC）
    CommandCtx m_cmd;                        // 20261005 ZJH 当前指令的执行记录
    AlignProduct m_prodCmd;                  // 20261005 ZJH 本条指令开始时的当前品种（含未存盘改动；productAvailable 写）
    QSet<int> m_setDropFrame;                // 20261005 ZJH 下一次采图要先丢一帧的位置（QZ-23 选项；searchOnce 用掉即清）
    // ---- 20261006 ZJH P2-2b ----
    int m_nCheckObjectDistanceIndex = 0;     // 20261006 ZJH 对象侧码 19 / 20 的局部尺寸复核（FOBJ 置、指令结束清，03 §3.1）
    // 20261006 ZJH 各位置当前的软件 Gamma（BV m_vImageTransfer[pos].SetGammaPara：切曝光与 FSPE 设、跨指令保持）；没有 = 用位置工位自己的
    QHash<int, double> m_mapStickyGamma;
    IManualPickPort* m_pManualPick = nullptr;  // 20261006 ZJH 手动选点端口（借用；只在没运行时改）
    quint64 m_nManualPickSeq = 0;              // 20261006 ZJH 手动选点请求号（引擎线程）
    mutable std::mutex m_mutexEvents;          // 20261006 ZJH 护下面两个监听（设在任意线程、调在引擎线程）
    AlignDisplaySwitchFn m_fnDisplaySwitch;    // 20261006 ZJH FCPI 事件监听
    AlignProductOpListener m_fnProductOp;      // 20261006 ZJH 品种模板动作监听
    // ---- 20261006 ZJH P2-3 ----
    // 20261006 ZJH 虚拟对象结果槽（BV m_mpVirtualMarkImagePos + m_vpVirtualPlatformAxisPos：像点、OK、拍照轴位；N 个，不落盘、只在引擎线程上用）
    QVector<AlignSearchSlot> m_vecVirtualSlots;
    AlignVirtualTeachState m_teach;            // 20261006 ZJH 虚拟对象示教的状态（publishStatus 拷进快照）
    // 20261006 ZJH D-149 对位工具里锁存的两项（BV m_AlignermentParam 的 VirtualObjectMarkEnable / ProductSizeInfo）：loadRuntime 时从品种取，
    // FVAS / FVPC 只落盘不改它们（bApplyVirtualParamsNow 打开时同步改）；productAvailable 用它们盖掉 m_prodCmd 里的同名项。
    // 20261007 ZJH 评审 M1：界面写品种后请求的重载（reloadToolParams）同样重取
    bool m_bToolVirtualObjectEnable = false;
    ProductSizeInfo m_toolProductSize;

    // ---------------------------------------------------------------- 状态快照（任意线程读）
    mutable std::mutex m_mutexStatus;        // 20261005 ZJH 护 m_status 与 m_fnListener
    AlignEngineStatus m_status;              // 20261005 ZJH 快照
    AlignEngineStatusListener m_fnListener;  // 20261005 ZJH 监听
    QStringList m_lstLog;                    // 20261005 ZJH 最近日志（引擎线程写，publishStatus 拷进快照）
    AlignErrCode m_eLastError = AlignErrCode::Ok;   // 20261005 ZJH 最近的错误码（引擎线程写）
    QVector<int> m_vecLastErrorPos;          // 20261005 ZJH 出错位置
    QString m_strLastError;                  // 20261005 ZJH 错误说明
    BvIoError m_eLastIoError = BvIoError::None;   // 20261005 ZJH 最近通信失败分类
    QString m_strLastIoError;                // 20261005 ZJH 最近通信失败原文
    quint64 m_nCommandCount = 0;             // 20261005 ZJH 处理完的指令数
    double m_dLastCmdMs = 0.0;               // 20261005 ZJH 最近一条指令耗时
};

}  // namespace quartz::align
