#pragma once
// ============================================================================
// 20261005 ZJH BetterVision 对位复刻 P1-4（B / C 阶段）：对位引擎的公共类型——内部错误码、引擎选项、对外状态快照。
//
// 内部错误码（S-HSK-11、04-G1）：BV 的 ErrType 原值（VisionAlignErrCode.h），**只进状态栏、报警与日志，绝不写 PLC 结果寄存器**；
// PLC 看到的结果码只由各指令的回复决定（BvResultKind → R）。取值照抄 BV，现场对照 BV 的报警记录就能逐条认出来。
// Quartz 补的码（BV 码表里没有的情形）取 9100 起，避开 BV 的 0…9001。
// ============================================================================
#include "AlignOffset.h"    // MinusOneOffsetIndexRule：补偿号写 0 的规则（引擎选项）
#include "AlignTypes.h"     // Axis3、Pose、AlignOutputs、AlignError
#include "BvLink.h"         // kBvCommWaitMs：MMVA 等到位上限的缺省
#include "IBvWordIo.h"      // BvIoError
#include <QString>          // 文本
#include <QStringList>      // 最近日志
#include <QVector>          // 槽摘要、位置列表
#include <QtGlobal>         // qint64 / quint64
#include <array>            // P1..P5
#include <functional>       // 状态监听回调
#include <memory>           // 20261007 ZJH P2 收口 M2：品种动作回执（shared_ptr）
#include <mutex>            // 20261007 ZJH 回执的锁

namespace quartz::align {

// 20261005 ZJH 内部错误码（BV ErrType 原值；enum class 的 switch 不写 default，漏项由 /w44062 报）
enum class AlignErrCode : int {
    Ok = 0,                              // 20261005 ZJH eOK
    PlatformPosNumError = 1004,          // 20261006 ZJH P2-2b 评审 m6 ePlatformPosNumError：平台位置数错误（BV FAAC 跨 PC 模式 2 位置号越界借用这个码）
    ProductIndexOutOfRange = 2000,       // 20261005 ZJH eProductIndexIsOutRange：品种号越界
    ProductDataNull = 2001,              // 20261005 ZJH eProductDataIsNull：品种为空
    CalibDataNull = 2003,                // 20261005 ZJH eCalibDataIsNull：产品标定信息为空（FCLB / FCCI）
    CalibParamNull = 2004,               // 20261005 ZJH eCalibParamIsNull：标定参数获取失败
    CalibIndexErr = 2005,                // 20261005 ZJH eCalibIndexIsErr：标定槽号越界
    ProductDataErr = 2006,               // 20261005 ZJH eProductDataErr：品种数据异常（Quartz：品种带 P1 不支持的功能）
    SaveProductDataFail = 2007,          // 20261005 ZJH eSaveProductDataFail：品种保存失败
    AlignOffsetIndexErr = 2008,          // 20261005 ZJH eAlignOffsetIndexIsErr：补偿号越界
    ProductSizeNull = 2009,              // 20261006 ZJH P2-3 eProductsizeIsNull：产品尺寸为空（FVPC 读尺寸）
    ObjectSearchToolInvalid = 2010,      // 20261005 ZJH eObjectSearchToolInvalid：对象模板无效（Quartz：位置没映射对象节点）
    TargetSearchToolInvalid = 2011,      // 20261005 ZJH eTargetSearchToolInvalid：目标模板无效
    CalibSearchToolInvalid = 2015,       // 20261005 ZJH eCalibObjectSearchToolInvalid：标定模板无效（Quartz：位置没映射标定节点）
    ProductIndexFaOutOfRange = 2016,     // 20261006 ZJH P2-2b eProductIndexFaIsOutRange：大品种号越界（FPEP / FPCP / FPRN）
    ProductIndexChdOutOfRange = 2017,    // 20261006 ZJH eProductIndexChdIsOutRange：小品种号越界
    ProductIndexAllOutOfRange = 2018,    // 20261006 ZJH eProductIndexAllOutRange：全局品种号越界
    ProductNewFailed = 2019,             // 20261006 ZJH eProductNewIsFailed：新建品种失败（FPCP 整族复制补小品种）
    ProductEmptyFailed = 2020,           // 20261006 ZJH eProductEmptyIsFailed：大品种清空失败
    ProductChdEmptyFailed = 2021,        // 20261006 ZJH eProductChdEmptyIsFailed：小品种清空失败（BV FPCP 小品种复制失败也借这个码）
    ProductCopyFailed = 2022,            // 20261006 ZJH eProductCopyIsFailed：品种复制失败
    ProductNameLengthOutOfRange = 2023,  // 20261006 ZJH eProductIndexNameLengthIsOutRange：品种名长度越界（FPRN 的 P3）
    ObjectProductSizeWarn = 2024,        // 20261006 ZJH eObjectProductSizeWarn：对象尺寸复核超差（S-IN-04）
    TargetProductSizeWarn = 2025,        // 20261006 ZJH eTargetProductSizeWarn：目标尺寸复核超差
    ObjectProductAngleWarn = 2026,       // 20261006 ZJH eObjectProductAngleWarn：对象角度复核超差（X-47 修正开关打开时才可能）
    TargetProductAngleWarn = 2027,       // 20261006 ZJH eTargetProductAngleWarn：目标角度复核超差
    ObjectImageSizeWarn = 2028,          // 20261006 ZJH eObjectImageSizeWarn：对象相对图像中心的偏差超出图像（FGAP）
    TargetImageSizeWarn = 2029,          // 20261006 ZJH eTargetImageSizeWarn：像点超出图像（FTGG / FOBG）
    ImageCenterSizeWarn = 2030,          // 20261006 ZJH eImageCenterSizeWarn：目标相对图像中心的偏差超出图像（FGTC）
    SearchToolSearchFailed = 2032,       // 20261005 ZJH eSearchToolSearchFailed：定位失败（附位置）
    CalibSearchErr = 2033,               // 20261005 ZJH eCalibSearchErr：标定走位后定位失败
    SetVirtualAlnFail = 2036,            // 20261006 ZJH P2-3 eSetVirtualAlnFail：设置虚拟 Mark 失败（虚拟对象示教：没开虚拟对象、D 轴不一致、偏移求不出）
    CameraNotGrab = 3000,                // 20261005 ZJH eCameraNotGrab：相机未在采集
    CameraGrabTimeOut = 3001,            // 20261005 ZJH eCameraGrabTimeOut：采集超时（附未到图位置）
    CameraOffline = 3002,                // 20261005 ZJH eCameraOffline：相机掉线
    CameraGrabFailed = 3003,             // 20261005 ZJH eCameraGrabFailed：采集失败
    CameraExposureSetParamErr = 3010,    // 20261005 ZJH eCameraExposureSetParamErr：曝光设置失败（只报警不中止）
    CommGetAxisPosIsNull = 4000,         // 20261005 ZJH eCommGetAxisPosIsNull：取轴位失败（缓存为空）
    CommSendDataErr = 4001,              // 20261005 ZJH eCommSendDataErr：通信发送失败（链路不通）
    CommRecvDataTimeOut = 4004,          // 20261005 ZJH eCommRecvDataTimeOut：通信接收超时
    CommProRegPackErr = 4005,            // 20261005 ZJH eCommProRegPackReadErr：寄存器打包失败（整数化越界等）
    CommProRegAnalysizeReadDataErr = 4006,      // 20261005 ZJH 解析读取数据失败（PLC 拒绝 / 应答不对）
    CommProRegAnalysizeWriteResultErr = 4008,   // 20261005 ZJH 解析写入结果失败（回复写不出去）
    GetTargetMarkPlatformPosIndexErr = 4021,    // 20261006 ZJH P2-2b eGetTargetMarkPlatformPosIndexErr：跨 PC 读回的目标位置号不在 [N/2, N)
    CmdParamIsError = 5000,              // 20261005 ZJH eCmdParamIsError：指令参数不正确
    CmdCommCommandUnknow = 5001,         // 20261005 ZJH eCmdCommCommandUnknow：指令不存在 / 未实现 / 握手失败
    CalibWholeDmcodeFailed = 6000,       // 20261006 ZJH eCalibWholeDmcodeFailed：未开启全局靶标（二维码）标定（FAFO 目标步，关联标定归 P6）
    CalibExecuteFailed = 6004,           // 20261005 ZJH eCalibExecuteFailed：标定计算失败
    CalibTargetMarkEnable = 6008,        // 20261006 ZJH eCalibTargetMarkEnable：关联模板未开启（FAFO 对象步，关联标定归 P6）
    CalibPlatformRefineMovePosErr = 6005,   // 20261005 ZJH eCalibPlatformRefineMovePosErr：求精走位个数不是 3
    GetCalibPlatformAxisMovePosFailed = 6011,   // 20261005 ZJH eGetCalibPlatformAxisMovePosFailed：标定走位生成失败 / 个数不对
    ExecuteCalibrateForObjectBenchFailed = 6012,   // 20261005 ZJH eExecuteCalibrateForObjectBenchFailed：对象基准位计算失败
    CalibCopyPosDataErr = 6013,          // 20261005 ZJH eCalibCopyPosDataErr：标定自动拷贝失败
    TargetSearchErr = 7000,              // 20261005 ZJH eTargetSearchErr：目标未定位成功
    ObjectSearchErr = 7001,              // 20261005 ZJH eObjectSearchErr：对象未定位成功
    PlatformMoveOverFlow = 7002,         // 20261005 ZJH ePlatformMoveOverFlow：偏差超限（不发 MMVA，S-MV-05 / S-OUT-05）
    // 20261005 ZJH 对位计算失败的细分（S-PIX-10：对位库错误码 −1…−10 ↔ 7100…7109，文本「Err:%d 」+ 描述）
    AlignCalibEmpty = 7100,              // 20261005 ZJH eCalibEmpty：标定结果为空（−1）
    AlignCalibInvalid = 7101,            // 20261005 ZJH eCalibErro：标定信息无效（−2）
    AlignObjectImageNotOk = 7102,        // 20261005 ZJH eObjectImageSearchErr：对象图像定位未全 OK（−3）
    AlignTargetImageNotOk = 7103,        // 20261005 ZJH eTargetImageSearchErr：目标图像定位未全 OK（−4）
    AlignObjectPlatformFailed = 7104,    // 20261005 ZJH eObjectPlatformCalculationFailed：对象平台坐标计算失败（−5）
    AlignObjectRestructFailed = 7105,    // 20261005 ZJH eObjectPlatformReconstructionFailed：对象重构点失败（−6）
    AlignObjectOffsetFailed = 7106,      // 20261005 ZJH eObjectCompensationFailed：对象补偿失败（−7）
    AlignTargetPlatformFailed = 7107,    // 20261005 ZJH eTargetPlatformCalculationFailed：目标平台坐标计算失败（−8）
    AlignTargetRestructFailed = 7108,    // 20261005 ZJH eTargetPlatformReconstructionFailed：目标重构点失败（−9）
    AlignDeviationFailed = 7109,         // 20261005 ZJH eDeviationCalculationFailed：平台偏差计算失败（−10）
    AlignPrecisionIsNegative = 8002,     // 20261005 ZJH eAlignPrecisionIsNegative：精度有非正值
    SetAlignerMaxTimeFail = 8003,        // 20261005 ZJH eSetAlignerMaxTimeFail：最多次数越界
    BeyondAlignOffSetRange = 8005,       // 20261005 ZJH eBeyondAlignOffSetRange：补偿超上限
    SetAlignOffSetFail = 8006,           // 20261005 ZJH eSetAlignOffSetFail：设置补偿 / 精度失败（读备用轴位失败也借用这一句）
    TargetFixOffsetError = 8014,         // 20261006 ZJH eTargetFixOffsetError：目标（固定）补偿功能未开启（FAFO 计算步）
    GetIsMarkPlatformPosError = 8015,    // 20261006 ZJH P2-2b eGetIsMarkPlatformPosError：Mark 平台坐标无效（FGTW / FGOW / FWLD / FWDR 换算失败）
    MulAlignNumOver = 8016,              // 20261005 ZJH eMulAlignNumOver：限定次数内未达对位精度（闭环对位）
    EngineStopped = 9100,                // 20261005 ZJH Quartz 补：停止运行打断了这条指令（S-RT-02 / S-MV-06）
    AlignNotImplemented = 9101,          // 20261005 ZJH Quartz 补：P1 不做的分支（FCLB 的 nMarkType 0 / 5 等，归 P6）
    ManualPickFailed = 9102              // 20261006 ZJH P2-2b Quartz 补：手动选点没选成（取消 / 超时 / 界面没接上；BV 没有超时，QU-10）
};

// 20261005 ZJH 对位库错误号（AlignError −1…−10）→ 内部错误码 7100…7109；None 与非法值给 AlignDeviationFailed（调用方只在失败时调）
AlignErrCode alignErrCodeOf(AlignError eErr);

// 20261005 ZJH 错误码的说明（已翻译，状态栏用）
QString alignErrCodeText(AlignErrCode eCode);

// 20261006 ZJH P2-2a 评审 m3：辅助点要求改成**按位置的掩码**（原 alignAuxPointsNeeded 按品种给一个个数，每个位置两侧都要 aux0..aux(n−1)，过严）。
// 第 k 位 = 要 aux k（x / y 两个输出）；拍照请求（PosRequest::nAuxMask）、装配期节点输出核对、导入告警三处共用这一组函数
inline constexpr int kAlignAuxMask0 = 0x1;   // 20261006 ZJH aux0（重构的公共边 / 横边；2v2 方式 3–6 辅助边的起点）
inline constexpr int kAlignAuxMask1 = 0x2;   // 20261006 ZJH aux1（重构的侧边 / 竖边；2v2 方式 3–6 辅助边的终点）
inline constexpr int kAlignAuxMask2 = 0x4;   // 20261006 ZJH aux2（4v4 方式 8–11 权重解的圆心）
// 20261006 ZJH 位置 nPos（0..N−1）上的定位节点要带回哪些辅助点（每侧下标 k = nPos mod 每侧点数，对象与目标同口径）：
//   2v2：方式 3 在 k=1、方式 4 在 k=0、方式 5/6 在两侧下标都要 aux0|aux1（位姿直接读辅助边，主会话裁定纳入口径）；方式 7/8 重构两点都要 aux0|aux1；
//   4v4：方式 1/3/9/11 重构四点都要 aux0|aux1；方式 8–11 只在圆位置（nCirclePos 越出 0..3 按 0）要 aux2；
//   5v5（只分离 N=10，方式 2/4）：圆位置以外的四点要 aux0|aux1（圆位置不在 0..4 时 BV 不重构，都不要）；其余 0
int alignAuxMaskAt(const AlignLayout& layout, const AlignSolveParam& solve, int nPos);
// 20261006 ZJH 全部位置的掩码按位或（导入告警「要 aux1 以上」用）
int alignAuxMaskAll(const AlignLayout& layout, const AlignSolveParam& solve);
// 20261006 ZJH 掩码的文字（报错点名用，英文标识符不翻译）：从 aux0 起连续两个以上写 "aux0..auxN"，否则逐个列出（"aux2" / "aux0, aux2"）；0 为空
QString alignAuxMaskText(int nMask);

// 20261005 ZJH 引擎选项（缺省 = BV 口径；用例可以把节拍调短，生产不改）
struct AlignEngineOptions {
    int nStartupDelayMs = 2000;          // 20261005 ZJH 线程启动后先等多久再轮询（S-HSK-02：BV Sleep(2000)；20261006 ZJH 只在引擎对象第一次启动时等）
    int nPollIdleMs = 80;                // 20261005 ZJH 没读到指令时的轮询间隔（PLC_QUERY_PERIOD_TIME）
    int nAfterCommandMs = 5;             // 20261005 ZJH 每条指令处理完的间隔（VA.cpp:5687-5688）
    int nSnapTimeoutMs = 1000;           // 20261005 ZJH 取图上限 T（S-RT-04：软触发、无 Gamma 时 1000 ms）
    int nSnapTimeoutGammaMs = 5000;      // 20261005 ZJH 有位置开了软件 Gamma 时的取图上限（T1 = 5000 ms）
    int nStopTimeoutMs = 5000;           // 20261005 ZJH 停止时等线程退出的上限（在途 I/O 一笔 ≤ 1.05 s + 状态写一笔，留足余量）
    int nWatchdogPeriodMs = 3000;        // 20261005 ZJH 看门狗心跳周期（等待里每片都喂；0 = 不登记）
    int nRecentLogLines = 60;            // 20261005 ZJH 状态快照里保留的最近过程日志行数
    // 20261005 ZJH QZ-23：切曝光后的第一次采图先丢一帧（BV 五个 SwitchTo*SearchShutter 不冻结相机，切换后首帧可能仍是旧曝光，X-65）。
    // 缺省假 = 同 BV（不丢帧，靠搜索延时）；只对这次真的切成功的位置、只在这条指令的第一次采图上生效
    bool bDropFrameAfterExposureSwitch = false;
    // ---- C 阶段：对位与标定 ----
    int nMmvaTimeoutMs = kBvCommWaitMs;  // 20261005 ZJH MMVA 等到位上限（COMM_WAIT_TIME 30 s 常量，S-MV-03；用例调短，生产不改）
    int nCalibMoveSettleMs = 100;        // 20261005 ZJH 标定走位到位后先等多久再加标定搜索延时（BV Sleep(100)，S-CAL-02）
    int nCalibRefineSettleMs = 500;      // 20261005 ZJH 求精走位到位后先等多久（BV Sleep(500)，S-CAL-08）
    // 20261005 ZJH 补偿号写 0（解码成 −1）时的规则（D-011）：缺省 BvSizeTCompare = 与 BV 一致（拒收、沿用上一次的号）；
    // AcceptAsZeroGroup = 规格文字口径（该组为零补偿）。结构配置里还没有这一项，先作为引擎选项由组合根给
    MinusOneOffsetIndexRule eOffsetIndexRule = MinusOneOffsetIndexRule::BvSizeTCompare;
    // 20261005 ZJH X-23 / QU-05【开关·待定】：拍完即对位的补偿号。缺省假 = 照 BV 的实参错位——补偿号与下料补偿号都传 −1
    //（按上面的规则：缺省拒收、沿用上一次对位指令留下的粘滞号；AcceptAsZeroGroup 时为零补偿）；
    // 真 = 按意图用 P4 / P5 解出的补偿号（v−1 或 v−101）
    bool bAlignAfterSearchUseOffsetIndex = false;
    // ---- 20261006 ZJH P2-2b ----
    int nFcpiSettleMs = 500;             // 20261006 ZJH FCPI 投递「切显示工位」后等多久再回复（BV Sleep(500)，S-CMD-17；用例调短）
    // 20261006 ZJH FCPI 工位号的上限（BV GetPlatformNum：系统里的对位工位数）。组合根按 align 段的工位数给；
    // QZ-20：参数 0..4 兼容，向上扩展到实际工位数（BV 只认 0..4）
    int nSystemPlatformNum = 1;
    // ---- 20261006 ZJH P2-3 ----
    // 20261006 ZJH D-149【兼·修正开关】FVAS 改的「虚拟对象使能」与 FVPC 读入的「产品尺寸」何时进对位计算。BV 两者都只写品种数据并落盘，
    // 不写对位工具里的那份参数（SetCurProductVirtualAln B:40445-40470；FVPC 只把位置虚拟模式同时写进工具，尺寸不写，VA:30117-30184），
    // 对位工具要到下一次重载（切到别的品种 / 程序启动）才换成新值。缺省假 = 照 BV：引擎在启动与切品种时锁存这两项，之后的 FVAS / FVPC
    // 只落盘、对位仍用锁存值；真 = 修正：改了即在下一条指令生效。
    // 20261007 ZJH P2-3 评审 M1：界面（对位品种页）改品种参数同 BV 的产品设置窗——请求一次重载（AlignEngine::reloadToolParams），下一条指令就换
    bool bApplyVirtualParamsNow = false;
    // ---- 20261007 ZJH P2 收口 M2 ----
    // 20261007 ZJH FPEP / FPCP 回复 PLC 之前等「定位模板已同步到运行实例」回执的上限（BV 在指令里同步删 / 拷模板目录，Quartz 由监听方在
    // 方案写线程上改节点参数、热更新到位置工位）。超时按失败回、记品种动作的失败码；0 = 不等（只看监听方当场给的结论）
    int nProductOpAckTimeoutMs = 5000;
};

// 20261006 ZJH P2-2b FCPI 切显示工位的事件（S-CMD-17、08-UI-14）：nIndex = PLC 的 P1 原值（0 = 全部工位，k = 第 k 个工位）。
// 在**引擎线程**上调，不得阻塞（界面实现应投递到主线程，P2-5 接）；「同值不重复切换」由接收方判（BV 主窗口只在索引与上次不同时切，
// VisionASMDLG.cpp:4064-4075）——引擎每条 FCPI 都发
using AlignDisplaySwitchFn = std::function<void(int nIndex)>;

// 20261006 ZJH P2-2b FPEP / FPCP 对模板的动作（BV ProductEmpty 清品种目录里的模板、ProductCopy 逐个复制各类模板库）。
// 模板在 Quartz 里属位置工位的节点参数（P1-7 按品种切模板），引擎够不着方案，只发事件；组合根 / 界面接（P2-5），没接时只记日志。
// 20261007 ZJH P2 收口 M2：事件带回执，引擎等「已应用到运行实例」再回复 PLC（上限 nProductOpAckTimeoutMs）；没接监听仍只记日志（D-142 订正）
enum class AlignProductOp {
    Cleared,   // 20261006 ZJH 品种 nDst 被清空：它的定位模板（目标 / 对象 / 标定）应一并清掉
    Copied     // 20261006 ZJH 品种 nSrc 复制到 nDst：nSrc 的定位模板应复制给 nDst
};
// 20261007 ZJH P2 收口 M2：品种动作的回执（D-142 订正、D-213）。引擎发事件时附一份，监听方（界面主线程 / 无头的引擎线程）把定位模板改完后
// complete；引擎在回复 PLC 之前分片轮询 poll（照手动选点「发起 → 轮询」：看停止标志、有上限）。fnApplied 是「改动已应用到运行实例」的探针——
// 写进方案只是第一步，位置工位要在下一拍之前把参数应用到节点，回执才算数（探针在引擎线程上调：1 应用了、0 还没、−1 失败并写原因）
class AlignProductOpReceipt {
public:
    enum class State { Pending, Applied, Failed };   // 20261007 ZJH 还在等 / 已应用 / 失败
    // 20261007 ZJH 监听方：同步做完了。bOk 假 = 没同步成（strWhy 说原因）；fnApplied 空 = 不必再等运行实例
    void complete(bool bOk, const QString& strWhy, std::function<int(QString*)> fnApplied = {}) {
        std::lock_guard<std::mutex> lock(m_mutex);   // 20261007 ZJH 与 poll 互斥
        m_bDone = true;                              // 20261007 ZJH 有结论了
        m_bOk = bOk;                                 // 20261007 ZJH 成败
        m_strWhy = strWhy;                           // 20261007 ZJH 原因
        m_fnApplied = std::move(fnApplied);          // 20261007 ZJH 应用探针
    }
    // 20261007 ZJH 引擎线程：查状态（不阻塞）。失败时 *pWhy 写原因
    State poll(QString* pWhy) {
        std::function<int(QString*)> fn;             // 20261007 ZJH 探针副本（锁外调）
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            if (!m_bDone) return State::Pending;     // 20261007 ZJH 监听方还没处理
            if (!m_bOk) {                            // 20261007 ZJH 同步失败
                if (pWhy != nullptr) *pWhy = m_strWhy;
                return State::Failed;
            }
            fn = m_fnApplied;                        // 20261007 ZJH 拷探针
        }
        if (!fn) return State::Applied;              // 20261007 ZJH 不必再等运行实例
        QString strWhy;                              // 20261007 ZJH 探针给的原因
        const int n = fn(&strWhy);                   // 20261007 ZJH 问一次
        if (n > 0) return State::Applied;            // 20261007 ZJH 应用了
        if (n == 0) return State::Pending;           // 20261007 ZJH 还在队里
        if (pWhy != nullptr) *pWhy = strWhy;         // 20261007 ZJH 应用失败
        return State::Failed;
    }

private:
    std::mutex m_mutex;                          // 20261007 ZJH 护下面四项
    bool m_bDone = false;                        // 20261007 ZJH 监听方给过结论
    bool m_bOk = false;                          // 20261007 ZJH 结论
    QString m_strWhy;                            // 20261007 ZJH 失败原因
    std::function<int(QString*)> m_fnApplied;    // 20261007 ZJH 应用探针
};

struct AlignProductOpEvent {
    AlignProductOp eOp = AlignProductOp::Cleared;   // 20261006 ZJH 动作
    int nSrc = -1;                                  // 20261006 ZJH 源品种（0 起；清空时为 −1）
    int nDst = -1;                                  // 20261006 ZJH 目的品种（0 起）
    std::shared_ptr<AlignProductOpReceipt> pReceipt;   // 20261007 ZJH P2 收口 M2：回执（引擎发事件时恒给；监听方处理完 complete）
};
// 20261006 ZJH 品种动作的监听：在引擎线程上调，不得阻塞（20261007 ZJH P2 收口 M2：处理完在回执上 complete，引擎回复 PLC 之前等它）
using AlignProductOpListener = std::function<void(const AlignProductOpEvent&)>;

// 20261006 ZJH P2-3 虚拟对象示教的一步（BV「计算虚拟对象位置」对话框 CDlgCalcuVirtualObject 的按钮，08 §4.4.2；界面在 P2-5）。
// 界面经 AlignEngine::postVirtualTeach 投进引擎线程执行，一律不回复 PLC；结果看状态快照的 virtualTeach
enum class AlignVirtualTeachOp {
    SnapObject,      // 20261006 ZJH 拍对象位置 nPos（BV SingleCameraAlignerObjectSearchExFOBJ：同 FOBJ 单位置，写对象结果槽与轴位槽、按规则落盘）
    SnapVirtual,     // 20261006 ZJH 拍虚拟对象位置 nPos（BV FVOJ：读 PLC 当前轴位、虚拟对象模板只用模板 0，写虚拟对象结果槽，不落盘）
    Compute,         // 20261006 ZJH 按两张结果槽求偏移（BV CalculateObjectToVirtualMarkOffset，扩展号 nEx）
    ComputeManual,   // 20261006 ZJH 手输偏移（BV CalculateObjectToVirtualMarkOffset_NoVirtualSearch，只不分离 N=2；vecManual N 个）
    Save             // 20261006 ZJH 存偏移（BV SetAndSaveVirtualMarkOffset：vecOffsets N 个写进第 k + N·nEx 项并落盘；品种没开虚拟对象时什么都不改）
};
struct AlignVirtualTeachRequest {
    AlignVirtualTeachOp eOp = AlignVirtualTeachOp::SnapObject;   // 20261006 ZJH 哪一步
    int nPos = 0;                 // 20261006 ZJH 拍照的位置（0 起；SnapObject / SnapVirtual）
    int nEx = 0;                  // 20261006 ZJH 扩展号（Compute / ComputeManual / Save；越出 [0, 扩展数] 按 0）
    QVector<Vec2> vecManual;      // 20261006 ZJH 手输偏移（ComputeManual，Mark 坐标系 mm，N 个）
    QVector<Vec2> vecOffsets;     // 20261006 ZJH 要存的偏移（Save，N 个）
    // 20261007 ZJH P2-5b 评审 m3：请求号（postVirtualTeach 投递时分配、调用方填的值被覆盖；本引擎对象内单调递增、从 1 起）。
    // 引擎做完这一步把它回显到 AlignVirtualTeachState::nLastRequestId——界面按号对，超时后迟到的完成不会被下一步认领
    quint64 nRequestId = 0;
};
// 20261006 ZJH P2-3 虚拟对象示教的状态（状态快照里带着；只在引擎线程上改）
struct AlignVirtualTeachState {
    quint64 nSeq = 0;             // 20261006 ZJH 处理完的示教步数（投一步、等它涨）
    bool bLastOk = false;         // 20261006 ZJH 最近一步成没成
    QString strLastError;         // 20261006 ZJH 最近一步失败的原因（已翻译）
    QVector<bool> vecObjectOk;    // 20261006 ZJH 各位置对象结果槽有没有有效结果（N 个）
    QVector<bool> vecVirtualOk;   // 20261006 ZJH 各位置虚拟对象结果槽有没有有效结果（N 个）
    QVector<Vec2> vecOffsets;     // 20261006 ZJH 最近一次 Compute / ComputeManual 算出的偏移（N 个；分离时后半为 0）
    quint64 nLastRequestId = 0;   // 20261007 ZJH P2-5b 评审 m3：最近处理完的那一步的请求号（0 = 还没处理过；界面按它认自己那一步）
};

// 20261005 ZJH 一个结果槽的摘要（界面与用例看）
struct AlignSlotBrief {
    bool bValid = false;      // 20261005 ZJH 有没有有效结果
    double dX = 0.0;          // 20261005 ZJH 主点 x（像素）
    double dY = 0.0;          // 20261005 ZJH 主点 y（像素）
    double dAngle = 0.0;      // 20261005 ZJH 角度（度）
    int nCandidate = 0;       // 20261005 ZJH 成功的模板号（失败时 = 区间起点）
    Axis3 axis;               // 20261005 ZJH 轴位槽（拍照时的平台轴位）
};

// 20261005 ZJH 引擎对外的状态快照（线程安全：status() 拷一份给调用方）
struct AlignEngineStatus {
    QString strWorkstation;                 // 20261005 ZJH BV 工位名
    bool bRunning = false;                  // 20261005 ZJH 引擎线程在跑
    bool bHandshakeDone = false;            // 20261005 ZJH FCHK 特殊握手已成功
    int nCurrentProduct = 0;                // 20261005 ZJH 当前品种号（0 起）
    quint64 nCommandCount = 0;              // 20261005 ZJH 处理完的指令条数（含不回复的）
    // ---- 最近一条指令 ----
    QString strLastCmd;                     // 20261005 ZJH 指令名（"FTGT"；表外为 "UNKNOWN"）
    int nLastCode = 0;                      // 20261005 ZJH PLC 发来的原始码
    std::array<int, 5> anLastP{};           // 20261005 ZJH P1..P5 原值
    bool bLastReplied = false;              // 20261005 ZJH 回复了没有（设计内不回复 / 停机中为假）
    bool bLastReplyOk = false;              // 20261005 ZJH 回复的帧都写成功了
    int nLastResultCode = 0;                // 20261005 ZJH 回复的结果码 R（没回复时无意义）
    double dLastCmdMs = 0.0;                // 20261005 ZJH 指令耗时（ms）
    AlignErrCode eLastError = AlignErrCode::Ok;   // 20261005 ZJH 最近的内部错误码（S-HSK-11：只在这里，不进 PLC）
    QVector<int> vecLastErrorPositions;     // 20261005 ZJH 出错的位置
    QString strLastError;                   // 20261005 ZJH 错误说明（已翻译，附细节）
    // ---- 拍照与对位状态 ----
    bool bTargetSucceed = false;            // 20261005 ZJH 「目标已拍好」（BV m_bTargetMarkSearchSucceed）
    bool bObjectSucceed = false;            // 20261005 ZJH 「对象已拍好」
    QVector<AlignSlotBrief> vecTarget;      // 20261005 ZJH 目标结果槽（N 个）
    QVector<AlignSlotBrief> vecObject;      // 20261005 ZJH 对象结果槽（N 个）
    bool bHasCurrentPlatform = false;       // 20261005 ZJH 视觉记录的当前平台位是否有效（闭环对位里 MMVA 到位后才有）
    Axis3 axisCurrentPlatform;              // 20261005 ZJH 视觉记录的当前平台位（S-MV-07）
    int nAlignTime = 1;                     // 20261005 ZJH 最近一次闭环对位的轮次
    int nLastReportTimes = 0;               // 20261005 ZJH 最近一次对位记下的「次数」（过程信息口径：闭环结束时 = i，其余 = i+1；FACO / FALG 记 1）
    quint64 nMmvaCount = 0;                 // 20261005 ZJH 累计下发的 MMVA 次数（闭环对位与标定走位）
    int nOffsetIndex = 0;                   // 20261005 ZJH 粘滞：补偿号
    int nBenchOffsetIndex = 0;              // 20261005 ZJH 粘滞：下料补偿号
    int nTarFixOffsetIndex = 0;             // 20261005 ZJH 粘滞：目标固定补偿号
    int nExProductIndex = 0;                // 20261005 ZJH 粘滞：扩展号
    int nMultiTargetIndex = 0;              // 20261005 ZJH 粘滞：多目标号
    bool bHasOutputs = false;               // 20261005 ZJH 有没有算过对位
    AlignOutputs lastOutputs;               // 20261005 ZJH 最近一次对位的 P / C / O / A
    AlignVirtualTeachState virtualTeach;    // 20261006 ZJH P2-3 虚拟对象示教的状态
    // ---- 通信 ----
    BvIoError eLastIoError = BvIoError::None;   // 20261005 ZJH 最近一次读写失败的分类
    QString strLastIoError;                 // 20261005 ZJH 最近一次读写失败的原文
    QStringList lstRecentLog;               // 20261005 ZJH 最近的过程日志（+指令 / −指令 / 收 / 报警）
};

// 20261005 ZJH 状态监听：每条指令处理完、通信状态变化时在**引擎线程**上调；start() 起线程之前与 stop() 停完线程之后
// 各在调 start / stop 的线程上调一次。不得阻塞、不得调引擎的 start / stop（引擎线程上调 stop 会自己 join 自己）
using AlignEngineStatusListener = std::function<void(const AlignEngineStatus&)>;

}  // namespace quartz::align
