#pragma once
// ============================================================================
// 20261005 ZJH BetterVision 对位复刻 P1-3（A 阶段）：对位**结构配置**——方案（Solution）顶层段 `align` 的解释。
//
// 分工（与 05主从/LinkConfig 同一规矩）：Solution 只把 `align` 段原样存取（空段不写出，老方案存一次逐字不变）；
// 解释它是本类的事，fromJson 在**装配期**就点名报出具体原因（带完整路径，如 align.workstations[1](WS1).comm.regAddress），
// 不静默回落成缺省值——对位工位的基址、轴方向配错了，PLC 那边看到的是错位的数，比不跑更危险。
//
// 放什么（规格 07 章五层模型里的「结构」部分；运行数据——品种表、标定、SearchData——不在这里，见 AlignDataStore）：
//   · 系统级（Config.xml 子集）：通信倍率 CommXYUnitExp / CommDUnitExp、品种数、CheckModeOnly；
//   · 每个 BV 工位（WS<g>）：平台本体（PlatInfo：类型、轴方向 s、D 驱动与臂长、相机安装）、中间平台（PlatXYDInfo）、
//     位置数 N 与目标对象分离、目标是否随平台；每个位置 ↔ Quartz 工位名 ↔ 目标 / 对象 / 标定 Mark 节点名 ↔ 候补模板数；
//     PLC 通道名与寄存器形态（基址 B、临时区 T、单 / 双字、分体 / 合帧、YXD、RePlcSymbol、视觉在线状态、FCHK 特殊握手、
//     整数化指数与 UsePlatformComm、各兼容 / 修正开关）；P1 用到的平台选项（防撞限位、拍完即对位、候补、重拍、基准保留…）。
//   · 通信的**传输与帧**不在这里：通道由方案 comm 段（04通信/CommConfig）定义，本段只按名字引用（同一台 PLC 不配两份）。
//     01 不含 04 的头（分层规则），所以本段用自己的字段描述协议形态，装配层再拿 linkOptions() 交给协议层 BvLink。
//
// 段的形状（键名一律 ASCII camelCase；几何量写成定长数组；每一层都有 extra 收未知键、原样往返）：
// "align": {
//   "version": 1,
//   "system": { "commXYUnitExp": 3, "commDUnitExp": 3, "commDelayMs": 0, "maxFaJobNums": 10, "maxChildJobNums": 5, "checkModeOnly": true },
//   "workstations": [ {
//     "name": "WS0", "bvIndex": 0, "displayName": "预对位",
//     "platform":    { "type": 0, "dirX": 1, "dirY": -1, "dirD": 1, "dDrive": 0, "dLine": 0, "rLength": 100, "camPlatformType": 0 },
//     "midPlatform": { "type": 0, "dirX": 1, "dirY": -1, "dirD": -1, "dDrive": 0, "dLine": 0, "rLength": 100 },
//     "posNum": 2, "camNum": 1, "targetObjectSeparate": false, "targetMoveType": 0, "shareCamSystem": true,
//     "productFaChd": false, "calibExtensionNum": 0,
//     "positions": [ { "index": 0, "station": "WS0-位置1", "camIndex": 0, "enabled": true,
//                      "target": { "node": "目标Mark", "candidates": 0 }, "object": { "node": "对象Mark", "candidates": 0 },
//                      "calib": { "node": "标定Mark", "candidates": 0 } } ],
//     "comm": { "channel": "bv_plc", "protocol": 65, "regType": 1, "combined": false, "orderYxd": false,
//               "regAddress": 100, "tempRegAddress": 200, "usePlatformComm": false, "unitExpX": 4, "unitExpY": 4, "unitExpD": 5,
//               "rePlcSymbol": 2, "rePlcSymbolFtoc": 0, "visionOnlineStatus": false, "useSpecialComm": false, … },
//     "options": { "axisMoveMaxX": 500, "axisMoveMinX": -500, …, "alignAfterSearch": true, "benchTarget": true, …,
//                  "rePickOffsetMaxX": 10, "calibCheckRangeX": 2, "objectSearchExProduct": true, … }
//   } ]
// }
// 缺键一律取 **BV 结构缺省**（07 章各表的「缺省」列；S-CFG-10 / S-CFG-12）。
// ============================================================================
#include "AlignDataFile.h"   // AlignStoreShape（运行数据文件的形状）
#include "AlignOutput.h"     // AxisMoveLimit、MoveLimitJudgeMode（防撞限位）
#include "AlignSolve.h"      // AlignLayout（位置数 N 与分离）、alignPairCount
#include "AlignTypes.h"      // PlatformParam、CalibMoveOption、TargetMoveType、TargetAutoCalibAlignMode、OffsetEntry
#include "BvLink.h"          // BvLinkOptions：装配层交给协议层的形态
#include "BvNumeric.h"       // BvSystemUnitExp、BvUnitExp
#include "BvRegisterMap.h"   // BvRegMode、BvAbsoluteAreas、kBvMinStationWords
#include <QHash>             // 工位 → 节点名集合（引用检查）
#include <QJsonObject>       // 段本体与 extra
#include <QSet>              // 节点名集合、通道名集合
#include <QString>           // 名字与报错
#include <QStringList>       // 告警与不支持原因列表
#include <QVector>           // 工位与位置列表

namespace quartz::align {

// ---------------------------------------------------------------------------
// 20261005 ZJH 常量（k 前缀）
// ---------------------------------------------------------------------------
inline constexpr int kAlignConfigVersion = 1;          // 20261005 ZJH align 段格式版本：只在旧程序会误读 / 误丢字段时手动 +1
inline constexpr int kAlignMaxCandidates = 4;          // 20261005 ZJH 候补模板最多 4 个（M1..M4；M0 是基准模板，不算候补）
inline constexpr int kAlignMaxPositionNum = 16;        // 20261005 ZJH 位置数上限（分离时 4..16，CTD:612-670）
inline constexpr int kAlignMaxCameraNum = 10;          // 20261005 ZJH 相机数上限（平台表 CamNum 1..10）
inline constexpr int kAlignMaxWorkstations = 6;        // 20261005 ZJH 每个系统最多 6 个平台（CTD:1604；P1 只做单系统）
inline constexpr int kAlignMaxCalibExtension = 3;      // 20261005 ZJH 多标定扩展数上限（启用时 1..3）
inline constexpr int kAlignMaxSearchTimes = 10;        // 20261005 ZJH 定位失败重拍次数上限（C-07：[1,10]）
inline constexpr int kAlignMaxUnitExp = 9;             // 20261005 ZJH 整数化指数绝对值上限（10^9 已超出 int32 的有效位，再大必是配错）

// ---------------------------------------------------------------------------
// 20261005 ZJH 系统级（Config.xml 里对位用到的子集）
// ---------------------------------------------------------------------------
struct AlignSystemConfig {
    BvSystemUnitExp unitExp;     // 20261005 ZJH CommXYUnitExp / CommDUnitExp（结构缺省 4 / 5；现场 3 / 3）
    int nCommDelayMs = 0;        // 20261005 ZJH CommDelay：发送延时（ms）
    int nMaxFaJobNums = 10;      // 20261005 ZJH nMaxFAJobNums：每工位大品种数（单层模式下就是品种数）
    int nMaxChildJobNums = 5;    // 20261005 ZJH MaxChildJobNums：每个大品种的小品种数（只在大小品种模式生效）
    bool bCheckModeOnly = false;  // 20261005 ZJH CheckModeOnly：导入时 BV 文件里有这个键即视为真（C-10，S-CFG-07）
    // 20261007 ZJH P2-5b Change2um（SystemOptionConfig 第 21 项，结构缺省 0）：品种界面的精度、基础补偿、补偿 1..25 的 X / Y 以 μm 显示（2 位小数），
    // θ 仍为度 4 位小数；存储始终是 mm（07 §8.4、R-39、UI-17）。只影响界面显示与输入换算，引擎不读
    bool bChange2um = false;
    QJsonObject extra;           // 20261005 ZJH 未知键（如导入时原样带过来的 P2 系统选项）
};

// ---------------------------------------------------------------------------
// 20261005 ZJH 位置 ↔ Quartz 工位 / 节点映射
// ---------------------------------------------------------------------------

// 20261005 ZJH 一类 Mark（目标 / 对象 / 标定）在这个位置上由哪个 Quartz 节点做定位
struct AlignMarkRef {
    QString strNode;          // 20261005 ZJH Quartz 节点名（空 = 这个位置不做这一类定位）
    int nCandidateCount = 0;  // 20261005 ZJH 候补模板数（M1..M4，0..4；基准 M0 总有）
    QJsonObject extra;        // 20261005 ZJH 未知键
};

// 20261005 ZJH 一个拍照位置（BV 位置号 k，0 起；分离时对象占 [0, N/2)、目标占 [N/2, N)）
struct AlignPositionConfig {
    int nIndex = 0;           // 20261005 ZJH 位置号 k
    QString strStation;       // 20261005 ZJH 做这个位置定位的 Quartz 工位名（P1-5：每个拍照位置一个工位）
    int nCamIndex = 0;        // 20261005 ZJH PosInfo<k>.CamIndex：位置 → 相机号
    bool bEnabled = true;     // 20261005 ZJH PosInfo<k>.PosEnable
    AlignMarkRef target;      // 20261005 ZJH 目标 Mark（TargetModels/Pos<k>_M<j>）
    AlignMarkRef object;      // 20261005 ZJH 对象 Mark（ObjectModels/Pos<k>_M<j>）
    AlignMarkRef calib;       // 20261005 ZJH 标定 Mark（JobCalibs/NNN/CalibModels/Pos<k>_M0）
    AlignMarkRef virtualObject;   // 20261006 ZJH P2-3 虚拟对象 Mark（Jobs/NNN/VirtualObjectModels/Pos<k>_M0，只有模板 0；虚拟对象示教拍它）
    QJsonObject extra;        // 20261005 ZJH 未知键
};

// ---------------------------------------------------------------------------
// 20261005 ZJH PLC 通道引用与协议形态（CommParamInfo0 + CommOptionInfo + 平台选项里的通信项）
// ---------------------------------------------------------------------------
struct AlignCommConfig {
    QString strChannel;                         // 20261005 ZJH 方案 comm 段里的通道名（传输与帧在那里定义）
    int nProtocol = 65;                         // 20261005 ZJH BV ProtocolType（记录来源）。BV 结构缺省 0 是文本协议（P7），
                                                //              Quartz 新建工位取 65（基恩士上位链路，P1 首期协议）
    BvRegMode eRegMode = BvRegMode::DoubleWord;  // 20261005 ZJH RegiterType：1 双字（缺省）/ 0 单字（20261006 ZJH P2-2c 起执行）
    bool bCombined = false;                     // 20261005 ZJH 平台选项 ReadWriteAxisPosWithCmd：合帧
    bool bOrderYxd = false;                     // 20261005 ZJH CmdParamOrderType=1：参数槽 YXD 顺序
    int nRegAddress = 0;                        // 20261005 ZJH 基址 B（SocketCommInfo / SerialCommInfo 的 RegAddress）
    BvAbsoluteAreas areas;                      // 20261005 ZJH 绝对区：临时区 T、二维码、跨工位、在线补偿、相机轴、CIM（都不加 B）
    int nQrDataAddrNum = 0;                     // 20261005 ZJH QrDataRegAddrNum：二维码区字数
    bool bHighLowerChange = false;              // 20261005 ZJH HightLowerChange：二维码字符串的高低字节交换（只影响二维码区）
    bool bEnableRwObj = false;                  // 20261005 ZJH EnableRWObj：跨工位传对象平台信息
    int nRwObjMode = 0;                         // 20261005 ZJH RWObjMode：0 写 / 1 读
    bool bEnableReadCamAxis = false;            // 20261005 ZJH EnableReadCamAxis
    bool bUsePlatformComm = false;              // 20261005 ZJH CommOptionInfo.UsePlatformComm：真 = 用工位自己的倍率
    BvUnitExp unitExp;                          // 20261005 ZJH CommOptionInfo 的 CommX/Y/DUnitExp（4/4/5；只在 UsePlatformComm=1 时生效）
    bool bUseSpecialComm = false;               // 20261005 ZJH UseSpecialComm：FCHK 特殊握手
    bool bVisionOnlineStatus = false;           // 20261005 ZJH 平台选项 VisionOnLineStatus：写视觉在线状态 B+48
    int nRePlcSymbol = 2;                       // 20261005 ZJH 平台选项 RePlcSymbol（{2,3}，缺键给 2，S-CFG-12）
    int nRePlcSymbolFtoc = 0;                   // 20261005 ZJH 平台选项 RePlcSymbolFTOC（{0,1}，缺键给 0）
    int nMaxReadRegs = 200;                     // 20261005 ZJH MaxReadRegAddrNum：单次读上限
    int nMaxWriteRegs = 200;                    // 20261005 ZJH MaxWriteRegAddrNum：单次写上限（长块分包）
    bool bFixFobjAfterSearchBlock = false;      // 20261005 ZJH X-28 修正开关（缺省关 = 照抄 BV）
    bool bCompatSingleFgtcDwordCode = false;    // 20261005 ZJH X-39 兼容开关（缺省关 = 单字 FGTC 收 69）
    bool bOpenLinkOnAnyRead = false;            // 20261005 ZJH E1 开链路扩到所有读（缺省关 = 照 BV 只在轮询读指令块时）
    bool bReplyFailInsteadOfSilence = false;    // 20261005 ZJH X-55 修正开关：设计内的不回复改为回失败（缺省关）
    // 20261006 ZJH P2-2a：CommParamInfo.ExProtocolType（扩展通信协议类型，缺省 0 = eExProDefault）。寄存器协议下 FTGC 只在它为 1
    //（eExProReserved1）且多标定扩展开时才把 nP4 当扩展号（VA.cpp:2262），否则扩展号 = −1，开着 TargetSearchExProduct 时 FTGC 回失败（照抄）
    int nExProtocolType = 0;
    QJsonObject extra;                          // 20261005 ZJH 未知键（如 CIM 使能、文本协议参数）
};

// ---------------------------------------------------------------------------
// 20261005 ZJH P1 用到的平台选项（PlatformOptionInfo 子集；缺省 = 结构缺省 DEF:1228-1382，S-CFG-12）
// ---------------------------------------------------------------------------
struct AlignPlatformOptions {
    OffsetEntry offsetMax{1.0, 1.0, 0.5};       // 20261005 ZJH OffsetMaxX / Y / D：品种补偿上限（界面输入与 FOFS 运行时判定都用，|v| > 上限即拒）。
                                                //              X 非负；Y / D 允许负数（BV 界面只限 X，负数让 FOFS 恒失败，照收）
    AxisMoveLimit moveLimit;                    // 20261005 ZJH AxisMoveMax* / *LowerLimit（±5）+ MoveLimitJudgeMode（S-OUT-05）
    bool bAlignOneTime = false;                 // 20261005 ZJH AlignOneTime：一次对位（S-ITR-04）
    bool bAlignAfterSearch = false;             // 20261005 ZJH EnableAlignAfterSearch：拍完即对位
    bool bOneAlignPrecision = false;            // 20261005 ZJH OneAlignPrecision：FACO 一次对位精度判定
    bool bAutoCopyCalibData = false;            // 20261005 ZJH AutoCopyCalibData：标定结果自动复制
    CalibMoveOption calibMove;                  // 20261005 ZJH CalibSendRelativePos + CalibrateChangeX/Y/DDirection
    TargetAutoCalibAlignMode eTargetAutoCalib = TargetAutoCalibAlignMode::Default;  // 20261005 ZJH TargetAutoCalibAlignMode
    bool bAskStagePosEachMove = true;           // 20261005 ZJH AskStagePosEachMove：每次移动前先读轴位（缺省 1）
    bool bTargetPosSame = false;                // 20261005 ZJH TargetPosSame：目标拍照平台位置一致
    bool bObjectPosSame = false;                // 20261005 ZJH ObjectPosSame：对象拍照平台位置一致
    bool bSearchShutter = false;                // 20261005 ZJH EnableSearchShutter：按模板切换曝光（S-CFG-13）
    bool bSearchRetry = false;                  // 20261005 ZJH EnableSearchTimes：定位失败重拍
    int nSearchTimes = 1;                       // 20261005 ZJH SearchTimes：重拍次数（[1,10]）
    bool bSaveAlignPos = true;                  // 20261005 ZJH SaveAlignPos：落盘 SearchData（缺省 1）
    bool bSearchCandidate = false;              // 20261005 ZJH EnableSearchCindidate（原拼写）：启用候补定位
    bool bExeObjectCheckWhenAlign = false;      // 20261005 ZJH ExeObjectCheckModeWhenAlign：检查模式只在对位过程执行
    bool bExeTargetCheckWhenAlign = false;      // 20261005 ZJH ExeTargetCheckModeWhenAlign
    bool bBenchTarget = true;                   // 20261005 ZJH BenchTarget：对位完成后保留目标拍照结果（C-05，缺省 1）
    bool bBenchObject = false;                  // 20261005 ZJH BenchObject：对位完成后保留对象拍照结果（缺省 0）
    // 20261005 ZJH 以下几项 P1 不执行（P2 / P3 才用），但 07-R-20 / S-CFG-12 列了结构缺省：做成有类型字段，缺键取结构缺省
    Vec2 vRePickOffsetMax{10.0, 10.0};          // 20261005 ZJH RePickOffsetMaxX / Y：重复拾取判定偏差（px，P3 拾取；DEF 结构缺省 10）
    OffsetEntry calibCheckRange{2.0, 2.0, 2.0};  // 20261005 ZJH CalibrateCheckAxisMoveRangeX / Y / D：移动轴验证标定的范围（mm / mm / 度，P2；缺省 2.0）
    bool bObjectSearchExProduct = true;         // 20261005 ZJH ObjectSearchExProduct：对象拍照指令的产品序号当扩展序号（P2，缺省 1）
    bool bTargetSearchExProduct = true;         // 20261005 ZJH TargetSearchExProduct：目标拍照指令同上（P2，缺省 1）
    bool bAlignExProduct = true;                // 20261005 ZJH AlignExProduct：对位指令同上（P2，缺省 1）
    // 20261006 ZJH P2-2a 接线的两个平台选项（结构缺省都是 0）
    bool bEnableMultiTarget = false;            // 20261006 ZJH EnableMutiTarget（原拼写）：多目标对位，目标结果另存 8 个槽（S-SNP-13）
    bool bEnableAlignBenchCenter = false;       // 20261006 ZJH EnableAlignBenchCenter：居中基准对位，基准偏差随成功回复写 Bench 区 B+72（S-ITR-07）
    // 20261006 ZJH P2-2b 接线的平台选项（结构缺省都是 0，DEF:1228-1382）
    // 20261006 ZJH TargetInfoCommunicationModeInDifferentPC（BV m_nTarInfoCommModeInDiffPC，S-CMD-16）：对象与目标不在同一台工控机时目标信息的交换方式——
    // 0 不交换（目标在本机拍）/ 1 经 PLC 临时区交换目标平台坐标 + 轴位（FGTW 写、FACO 等读 33 个双字）/ 2 交换目标图像坐标 + 轴位（FGTP 写、读 41 个双字）
    int nTarInfoCommModeInDiffPc = 0;
    bool bManualAfTarSearchFail = false;        // 20261006 ZJH ManualAfTarSearchFail：目标定位失败（重拍之后）弹手动选点（04 §4.6）
    bool bManualAfObjSearchFail = false;        // 20261006 ZJH ManualAfObjSearchFail：对象定位失败弹手动选点
    bool bSetVisionManualSearchToPlc = false;   // 20261006 ZJH SetVisionManualSearchToPLC：弹手动选点框前写 B+56 = 1（单字 B+23），结束写 0（S-HSK-12）
    // 20261006 ZJH Quartz 自己的项（BV 没有，QU-10）：手动选点等界面的上限（ms）。BV 的手动选点是同步 SendMessage、没有超时，界面不点就把工作线程
    // 永远挂住、PLC 收不到任何回复；Quartz 到点按「没选」失败（指令回失败）。缺省 60 s：操作员看清画面、找准 Mark、点下去通常十几秒，
    // 留出 3–4 倍余量；又远短于 PLC 侧常见的 2–5 分钟节拍报警，PLC 先收到失败回复再决定是否停机
    int nManualPickTimeoutMs = 60000;
    // 20261006 ZJH Quartz 自己的项：尺寸复核的角度检查（X-47【兼】的修正开关）。BV 四个角度检查函数首行就 return TRUE（C:4634 等），角度从不检查；
    // 缺省假 = 照 BV 不查，打开后按「相邻边夹角差」与品种的角度标准、阈值判（S-IN-04「角度检查缺省禁用」）
    bool bSizeCheckAngleEnable = false;
    // 20261006 ZJH P2-3 EnableTargetAndObjectPositionVirtualMode（结构缺省 0）：系统级「目标与对象位置虚拟模式」总开关。开着时品种的位置虚拟才生效
    //（分离 8 位置走 Case3）；不分离工位开着它 BV 每次对位都失败（02 §2.5.1 分派没有对应情形），FVPC 也据它决定改模式还是只读尺寸
    bool bPositionVirtualMode = false;
    // 20261007 ZJH P2-5b Quartz 自己的项（D-149 修正开关，BV 没有）：FVAS 改的虚拟对象使能与 FVPC 读入的产品尺寸立刻进对位计算。
    // 缺省假 = 照 BV（启动 / 切品种 / 界面改品种参数时才锁存，FVAS / FVPC 只落盘）；组合根装配时转成 AlignEngineOptions::bApplyVirtualParamsNow
    bool bApplyVirtualParamsNow = false;
    QJsonObject extra;                          // 20261005 ZJH 未知键（P2+ 平台选项原样保留）
};

// ---------------------------------------------------------------------------
// 20261005 ZJH 一个 BV 工位（WS<g>）
// ---------------------------------------------------------------------------
struct AlignWorkstationConfig {
    QString strName;                     // 20261005 ZJH 工位标识（如 "WS0"），也是运行数据目录名 recipes/align/<name>/
    int nBvIndex = 0;                    // 20261005 ZJH BV 全局平台序号 g（WS<g>；缺键取数组下标）
    QString strDisplayName;              // 20261005 ZJH 显示名（Config.xml PlatformCustomName<g+1>，如「预对位」）
    PlatformParam platform;              // 20261005 ZJH 平台本体 PlatInfo（轴方向用于对位工具翻号）+ 平台表 CamPlatformType
    QJsonObject platformExtra;           // 20261005 ZJH platform 子对象的未知键（PlatformParam 是数学库类型，自己不带 extra）
    PlatformParam midPlatform;           // 20261005 ZJH 中间平台 PlatXYDInfo（通信层换算用；与 platform 的 D 方向可以相反，QF-03）
    QJsonObject midPlatformExtra;        // 20261005 ZJH midPlatform 子对象的未知键（UVW 连接点坐标等 P6 键原样保留）
    int nPositionNum = 2;                // 20261005 ZJH PosNum：拍照位置数（分离时为两侧之和）
    int nCameraNum = 1;                  // 20261005 ZJH CamNum
    bool bTargetObjectSeparate = false;  // 20261005 ZJH TargetObjectCamSeparate：目标 / 对象相机分离
    TargetMoveType eTargetMove = TargetMoveType::NoMove;  // 20261005 ZJH AlignerTargetMoveType（结构缺省 0 不随平台）
    bool bShareCamSystem = false;        // 20261005 ZJH ShareCamSystem：共享相机系统
    bool bProductFaChd = false;          // 20261005 ZJH EnableProductFaChd：大小品种
    int nCalibExtensionNum = 0;          // 20261005 ZJH 多标定扩展数：0 = 不启用（EnableMultiCalibExtension=0），否则 1..3
    QVector<AlignPositionConfig> vecPositions;  // 20261005 ZJH 位置映射（可少于 N：没映射的位置不能拍）
    AlignCommConfig comm;                // 20261005 ZJH PLC 通道与协议形态
    AlignPlatformOptions options;        // 20261005 ZJH 平台选项
    QJsonObject extra;                   // 20261005 ZJH 未知键（平台表里 P2+ 的键原样保留）

    // 20261005 ZJH 对位布局（N、分离），交给数学库
    AlignLayout layout() const { return AlignLayout{nPositionNum, bTargetObjectSeparate}; }
    // 20261005 ZJH 运行数据文件形状
    AlignStoreShape storeShape() const { return AlignStoreShape{nPositionNum, nCalibExtensionNum}; }
    // 20261005 ZJH 按位置号找映射；没有返回空指针
    const AlignPositionConfig* position(int nIndex) const;
    // 20261005 ZJH 交给协议层 BvLink 的形态：生效倍率按 S-REG-09 算（UsePlatformComm=0 取系统值，=1 取工位值）
    BvLinkOptions linkOptions(const AlignSystemConfig& sys) const;
    // 20261005 ZJH 品种数（S-CFG-08）：nMaxFAJobNums ×（大小品种 ? MaxChildJobNums : 1），两项都至少按 1 计
    int productCount(const AlignSystemConfig& sys) const;
    // 20261005 ZJH P1 不支持的功能（导入与装配时报「不支持」，不静默忽略：10 章 §1.3、S-CFG-09）；全部支持返回空表。
    // 20261006 ZJH P2-2a 起放开多标定扩展与 3v3 / 4v4 / 5v5；剩下非 XYD 平台 / 中间平台、相机随轴（P6）、没有对应 NvsN 的位置数、P1 之外的协议号
    QStringList unsupportedReasons() const;
};

// ---------------------------------------------------------------------------
// 20261005 ZJH 整个 align 段
// ---------------------------------------------------------------------------
struct AlignConfig {
    int nVersion = kAlignConfigVersion;          // 20261005 ZJH 读进来时段的格式版本（写出一律写本程序的）
    AlignSystemConfig system;                    // 20261005 ZJH 系统级
    QVector<AlignWorkstationConfig> vecWorkstations;  // 20261005 ZJH BV 工位列表
    QJsonObject extra;                           // 20261005 ZJH 段顶层的未知键

    // 20261005 ZJH 解析。空对象 = 没有对位（合法，既有方案一个字不改）；任何类型 / 范围 / 组合约束不对都返回假并点名，
    // *pOut 只在成功时整体改写
    static bool fromJson(const QJsonObject& o, AlignConfig* pOut, QString* pErr);
    // 20261005 ZJH 写出（先铺各层 extra 再写已知键）。没有工位、系统级全是缺省、也没有未知键时返回空对象——
    // 与 fromJson(空对象) 对称，调用方据此让方案不写这个段（老方案存一次逐字不变）
    QJsonObject toJson() const;
    // 20261005 ZJH 按名找工位（名字比较不分大小写：它也是 Windows 目录名）；没有返回空指针
    const AlignWorkstationConfig* workstation(const QString& strName) const;

    // 20261005 ZJH 装配期引用检查：位置引用的 Quartz 工位与节点必须存在、PLC 通道必须在方案 comm 段里。
    // mapStationNodes：方案里 工位名 → 该工位的节点名集合；setChannels：comm 段里的通道名。不通过返回假并点名到工位 / 位置 / 类别
    bool checkReferences(const QHash<QString, QSet<QString>>& mapStationNodes, const QSet<QString>& setChannels, QString* pErr) const;
    // 20261005 ZJH 寄存器区重叠告警（QZ-14：只告警、不阻止）。只比同一台 PLC 上的工位：基址块 [B, B+88) 两两相交、
    // 或某工位的临时区 T 落进另一工位的基址块（07-Q-03 的样例情形）、或两工位共用临时区。
    // 「同一台 PLC」缺省按通道名认；lstEndpointKeys 与工位一一对应时改按它认（物理端点，如导入器的传输 + 帧签名，空 = 没有 PLC）——
    // 每个工位各开一条通道连同一台 PLC 时（与 BV 的连接形态一致）通道名都不同，只比通道名会把重叠漏掉
    QStringList overlapWarnings(const QStringList& lstEndpointKeys = QStringList()) const;
};

}  // namespace quartz::align
