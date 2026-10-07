#pragma once
// ============================================================================
// 20261005 ZJH BetterVision 对位复刻 P1-3（A 阶段）：品种表——recipes/align/<BV工位>/products.json 的数据模型。
//
// 对应 BV 的 Jobs\Jobs.xml（品种总表：当前号、大小品种）+ 每个 Jobs\NNN\Job.xml（CAlignerParam）+ Jobs\NNN\Camera.xml（品种级曝光增益）。
// 规格 07 §6；P1 用到的字段逐个成了有类型的成员（补偿 25 组 + 基础 + 下料 + 目标补偿 / 目标固定补偿、精度与次数、求解方式与参数、
// 候补开关、延时、曝光 / 增益、检查模式、模板级曝光…）；**P2 才用的字段（自选点、八字、焊接、折弯、实时补偿、分区补偿、
// 虚拟对象、多标记点…）原样留在各层的 extra 里往返**，免得后续期次再导一次（10 章 §1.3）。
// 20261006 ZJH P2-2a：自选点、对角补偿尺寸与模式、八字、分区域补偿改成有类型成员（引擎接线要用）；焊接、折弯、实时补偿、虚拟对象、
// 多标记点仍原样留在 extra（各自期次接手）。
// 20261006 ZJH P2-3：虚拟对象（VObjectEnable / VObjectOffset）与位置虚拟（ProductPositionVirtualInfo）改成有类型成员。
//
// 为什么不放进方案（Solution）：PLC 指令（FOFS 写补偿、FSPC 切品种）在引擎线程上改这些数，要「改了即落盘、重启可恢复」（S-RT-11）；
// 方案无锁、只在关窗 / 换型 / 编辑器保存时落盘，为一次补偿去整份存方案还会把工程师别的未存改动一起写盘。读写与线程契约见 AlignDataStore。
//
// 品种下标从 0 起（BV CurIndex 同口径），文件主名 NNN = 下标 + 1（alignProductFileStem）。品种与标定同号（S-CFG-16）。
// 单位一律按存储值：mm / 度 / ms。数值全精度保存（S-CFG-04：导入时按 BV 的 6 位小数原样进来，之后不再截断）。
// ============================================================================
#include "AlignSpecialOffset.h"   // 20261006 ZJH P2-2a：EightShapeParam（八字）、AlignOffsetByArea（分区域补偿）
#include "AlignTypes.h"   // AlignPrecision、AlignSolveParam、OffsetEntry、OffsetDirectionFlags、OutputReverseFlags、Vec2、ProductSizeInfo
#include <QJsonObject>    // extra 与 JSON 读写
#include <QString>        // 名字、补偿备注、报错
#include <QStringList>    // 小品种名
#include <QVector>        // 品种、检查组、模板曝光、相机列表
#include <array>          // 定长表：补偿 25 组、候补 5 个
#include <optional>       // 品种级相机参数的可选键

namespace quartz::align {

// ---------------------------------------------------------------------------
// 20261005 ZJH 常量（k 前缀）
// ---------------------------------------------------------------------------
inline constexpr int kAlignCheckValueCount = 6;        // 20261005 ZJH 检查模式的标准 / 实测尺寸个数（TargetDis0..5）
inline constexpr int kAlignTemplateSlotCount = 5;      // 20261005 ZJH 每个位置的模板槽（M0 基准 + M1..M4 候补）
inline constexpr int kAlignMaxProducts = 9999;         // 20261005 ZJH 每工位品种数上限（防御：配错成百万级时不去建百万个文件）
inline constexpr int kAlignMaxAlignTimes = 50;         // 20261005 ZJH 最多对位次数上限（AP:1645 界面钳到 [1,50]；引擎另处理 M=0）

// 20261005 ZJH 新品种与补偿备注的缺省名（BV 写的就是 6 个减号）
QString alignDefaultProductName();

// ---------------------------------------------------------------------------
// 20261005 ZJH 检查模式（Job.xml AlignCheckInfo/CheckInfo_<e>，每个扩展序号一组）
// ---------------------------------------------------------------------------
struct AlignCheckInfo {
    bool bCheckDistanceValid = false;   // 20261005 ZJH CheckTargetAndObjectDis：搜索距离是否有效
    int nCheckMode = 0;                 // 20261005 ZJH CheckMode：0 输入模式（每次对位把实测写成标准）/ 1 检查模式
    bool bCheckTargetDis = false;       // 20261005 ZJH CheckTargetDis：目标两 Mark 距离差检查
    double dTargetDisThreshold = 0.01;  // 20261005 ZJH TargetDisThreshold（mm）
    std::array<double, kAlignCheckValueCount> arrTargetDis{0.01, 0.01, 0.01, 0.01, 0.01, 0.01};      // 20261005 ZJH TargetDis0..5 标准尺寸
    std::array<double, kAlignCheckValueCount> arrNewTargetDis{0.01, 0.01, 0.01, 0.01, 0.01, 0.01};   // 20261005 ZJH NewTargetDis0..5 最近实测（新建品种样例为 0.01）
    bool bCheckObjectDis = false;       // 20261005 ZJH CheckObjectDis：对象侧
    double dObjectDisThreshold = 0.01;  // 20261005 ZJH ObjectDisThreshold
    std::array<double, kAlignCheckValueCount> arrObjectDis{0.01, 0.01, 0.01, 0.01, 0.01, 0.01};      // 20261005 ZJH ObjectDis0..5
    std::array<double, kAlignCheckValueCount> arrNewObjectDis{0.01, 0.01, 0.01, 0.01, 0.01, 0.01};   // 20261005 ZJH NewObjectDis0..5
    bool bCheckTargetAngle = false;     // 20261005 ZJH CheckTargetAngle：目标角度差检查（度）
    double dTargetAngleThreshold = 0.01;   // 20261005 ZJH TargetAngleThreshold
    std::array<double, kAlignCheckValueCount> arrTargetAngle{0.01, 0.01, 0.01, 0.01, 0.01, 0.01};    // 20261005 ZJH TargetAngle0..5
    bool bCheckObjectAngle = false;     // 20261005 ZJH CheckObjectAngle：对象侧
    double dObjectAngleThreshold = 0.01;   // 20261005 ZJH ObjectAngleThreshold
    std::array<double, kAlignCheckValueCount> arrObjectAngle{0.01, 0.01, 0.01, 0.01, 0.01, 0.01};    // 20261005 ZJH ObjectAngle0..5
    QJsonObject extra;                  // 20261005 ZJH 未知键
};

// ---------------------------------------------------------------------------
// 20261005 ZJH 模板级相机参数（Job.xml All{Target,Object}SearchShutter/PatIndex<k>_CandIndex<j>；只在 EnableSearchShutter=1 时用）
// ---------------------------------------------------------------------------
struct AlignSearchShutter {
    bool bShutterEnable = false;   // 20261005 ZJH bShutterEnable
    bool bGainEnable = false;      // 20261005 ZJH bGainEnable
    bool bGammaEnable = false;     // 20261005 ZJH bGammaEnable
    double dShutterMs = 0.001;     // 20261005 ZJH dShutter（ms，缺省 0.001）
    double dGain = 0.0;            // 20261005 ZJH dGain
    double dGamma = 1.0;           // 20261005 ZJH dGamma（缺省 1）
    QJsonObject extra;             // 20261005 ZJH 未知键
};

// 20261005 ZJH 一侧（目标或对象）的模板设置：位置个数、候补开关与有效位、模板级曝光
struct AlignTemplateSet {
    int nPatNum = 2;                                              // 20261005 ZJH TargetPatNum / ObjectPatNum（缺省 = 位置数）
    bool bCandidateEnable = false;                                // 20261005 ZJH TargetCandidateEnable：候补搜索开关
    bool bCandidateSync = false;                                  // 20261005 ZJH TargetCandidateSync：成对搜索（所有位置同用候补号 j）
    std::array<bool, kAlignTemplateSlotCount> arrCandidateValid{};   // 20261005 ZJH TargetCandidateOffset0..4.Enable：候补 j 是否有效
    QVector<std::array<AlignSearchShutter, kAlignTemplateSlotCount>> vecShutters;   // 20261005 ZJH 每个位置 k 的 5 个模板槽曝光
    QJsonObject extra;                                            // 20261005 ZJH 未知键（多标记点模式等 P2 键）
};

// 20261007 ZJH P2-4a 评审 M1：这一侧引擎可能试到的候补（位 j = 候补 j，j = 1..4；位 0 不用——模板 0 恒参与）。
// 口径同引擎拍照（AlignEngine::searchWithRule / searchOnce）：品种候补开关关着时每个位置只用模板 0（区间 [0,0]）；
// 开着时只试候补有效位为真的候补（无效的线程层跳过，04 §4.3）。系统开关只对部分指令起作用（FTGC / FGOW / FGAP 只看品种开关），
// 这里取「任一指令可能试到」的并集，所以只看品种开关
inline int alignCandidateTryMask(const AlignTemplateSet& ts) {
    // 20261007 ZJH 品种没开候补：一个候补都试不到
    if (!ts.bCandidateEnable) {
        return 0;   // 20261007 ZJH 只有模板 0
    }
    int nMask = 0;   // 20261007 ZJH 候补掩码
    // 20261007 ZJH 逐个候补看有效位（j = 1..4）
    for (int j = 1; j < kAlignTemplateSlotCount; ++j) {
        // 20261007 ZJH 有效：可能试到
        if (ts.arrCandidateValid[static_cast<std::size_t>(j)]) {
            nMask |= (1 << j);   // 20261007 ZJH 置位
        }
    }
    return nMask;   // 20261007 ZJH 交回
}

// ---------------------------------------------------------------------------
// 20261005 ZJH 品种级相机参数（Jobs\NNN\Camera.xml 的 CamParam<i>；S-CFG-13）。
// 曝光、增益是 BV 的必需键；其余可选——文件里没有就不改相机的那一项，所以用 optional 表达「没写」
// ---------------------------------------------------------------------------
struct AlignProductCamera {
    int nCamIndex = 0;                          // 20261005 ZJH 相机号 i
    double dShutterMs = 0.0;                    // 20261005 ZJH Shutter（ms）
    double dGain = 0.0;                         // 20261005 ZJH Gain
    std::optional<bool> optGammaEnable;         // 20261005 ZJH GammaEnable（可选）
    std::optional<double> optGamma;             // 20261005 ZJH Gamma（可选）
    std::optional<double> optCalibTargetShutterMs;   // 20261005 ZJH CalibTargetShutter（可选，关联曝光）
    std::optional<int> optTriggerMode;          // 20261005 ZJH PTTriggerMode（可选，−1 不触发）
    std::optional<int> optTriggerActivation;    // 20261005 ZJH PTTriggerActivation（可选）
    std::optional<int> optTriggerSource;        // 20261005 ZJH PTTriggerSource（可选）
    std::optional<int> optTriggerDelayUs;       // 20261005 ZJH ulTriggerDelay（可选，μs）
    QJsonObject extra;                          // 20261005 ZJH 未知键（DeviceID、共享相机等工位级键原样带着）
};

// ---------------------------------------------------------------------------
// 20261005 ZJH 一个品种（Job.xml 的 CAlignerParam 的 P1 子集 + Camera.xml）
// ---------------------------------------------------------------------------
struct AlignProduct {
    QString strName = alignDefaultProductName();   // 20261005 ZJH 品种名（缺省 "------"）
    // --- A 精度与时序 ---
    AlignPrecision precision;           // 20261005 ZJH AlignPrecision{X,Y,D}、AlignMaxTime、AlignerPrecisionType
    int nTargetSearchDelayMs = 0;       // 20261005 ZJH SearchDelayTime：目标拍照前延时
    int nObjectSearchDelayMs = 0;       // 20261005 ZJH ObjectSearchDelayTime：对象拍照前延时
    int nObjectSearchDelay2Ms = 0;      // 20261005 ZJH ObjectSearchDelayTime2：对象第二次延时
    bool bObjectSearchDelay2Enable = false;   // 20261005 ZJH EnableObjectSearchDelayTime2
    // --- B 补偿 ---
    OffsetDirectionFlags offsetFlags;   // 20261005 ZJH ProductOffsetInfo 的 X/Y/D Direction 与 XSetting（对调 X/Y）
    OffsetCoordType eOffsetCoord = OffsetCoordType::MarkCoord;   // 20261005 ZJH AlignOffsetCoordType（缺省 0 Mark 坐标系）
    OffsetEntry baseOffset;             // 20261005 ZJH AlignBaseOffset（界面「补偿值 0」）
    std::array<OffsetEntry, kOffsetGroupCount> arrOffset{};             // 20261005 ZJH AlignOffset0..24（界面「补偿值 1..25」）
    std::array<QString, kOffsetGroupCount> arrOffsetTip;                // 20261005 ZJH AlignOffset<n>.Tip 备注（缺省 "------"，构造时填）
    bool bTargetOffsetEnable = false;   // 20261005 ZJH EnableAlnTargetOffset：使用目标补偿多次对位
    bool bTargetOffsetToPlc = false;    // 20261005 ZJH EnableAlnSendTargetOffsetToPLC：目标补偿后的绝对位作备用轴位发 PLC
    Vec2 vTargetOffset;                 // 20261005 ZJH AlnTargetOffsetX / Y（mm）
    std::array<OffsetEntry, kBenchOffsetGroupCount> arrBenchOffset{};   // 20261005 ZJH AlignBenchOffset0..24（下料补偿，固定 mm/°）
    bool bTargetFixOffsetEnable = false;   // 20261005 ZJH EnableAlnTargetFixOffset：目标固定补偿（分离相机，P2 求取）
    int nTargetFixOffsetType = 0;       // 20261005 ZJH TargetFixOffsetType：0 按产品 / 1 按二维码
    std::array<OffsetEntry, kOffsetGroupCount> arrTargetFixOffset{};    // 20261005 ZJH AlnTargetFixOffset0..24
    OutputReverseFlags outputReverse;   // 20261005 ZJH AlnOffsetReverseX / Y / D：发 PLC 的运动量按轴取反
    // --- D 求解 ---
    // 20261006 ZJH P2-2a：solve.posSet = AlignPosSet（自选点，4v4 方式 12 / 5v5 方式 5）；solve 的两个 K-12 修正开关是 Quartz 自己的键（BV 没有）
    AlignSolveParam solve;              // 20261005 ZJH Aligner2Vs2Type..5Vs5Type、AlignerWeight、AlignerCirclePos、AlignerMoveType、AlignAngleVecticalMode
    // --- E 补偿与工艺参数（P2-2a 起有类型；P1 时原样留在 extra 的 bvAlignParam 里）---
    int nPositionMode = 0;              // 20261006 ZJH PositionModeInfo：对角补偿（坐标系类型 3/4）的对角线模式 0 / 1
    ProductSizeInfo size;               // 20261006 ZJH ProductSizeInfo{ObjectL1, ObjectW1, TargetL2, TargetW2, OffsetXYEnable, OffsetF1, OffsetF2}（对角补偿）
    EightShapeParam eightShape;         // 20261006 ZJH EnableEightShapeAlign / EightShapeAlignMode / EightShapeAngle（八字补偿，S-OFS-07）
    AlignOffsetByArea regionOffset;     // 20261006 ZJH AlignOffsetByArea（分区域补偿，S-OFS-09）
    // --- G 虚拟（P2-3 起有类型；之前原样留在 extra 的 bvAlignParam 里）---
    bool bVirtualObjectEnable = false;  // 20261006 ZJH VObjectEnable：对象平台坐标改用虚拟对象 Mark（02 §2.5.6；FVAS 改它）
    // 20261006 ZJH VObjectOffset/Offset<k>{X,Y,D}：虚拟对象偏移（Mark 坐标系下，mm；D 恒 0、只为往返）。下标 = 位置 + N·扩展号；
    // 表短于 N·(1+扩展数) 时缺的项按 0（BV 加载时按 N·(1+扩展数) 补零，07 §6）
    QVector<OffsetEntry> vecVirtualObjectOffset;
    PositionVirtualInfo positionVirtual;   // 20261006 ZJH ProductPositionVirtualInfo（位置虚拟，02 §2.5.5；FVPC 改它）
    // --- C 检查模式（每个扩展序号一组，至少一组）---
    QVector<AlignCheckInfo> vecChecks{AlignCheckInfo()};   // 20261005 ZJH CheckInfo_0..Max
    // --- F 模板 ---
    AlignTemplateSet target;            // 20261005 ZJH 目标侧模板设置
    AlignTemplateSet object;            // 20261005 ZJH 对象侧模板设置
    // --- 品种级相机参数 ---
    QVector<AlignProductCamera> vecCameras;   // 20261005 ZJH Camera.xml 里的每台相机；空 = 没有这个文件（切品种时不改相机，S-CFG-13）
    QJsonObject extra;                  // 20261005 ZJH 未知键（P2+ 的 Job.xml 字段原样保留）

    AlignProduct();   // 20261005 ZJH 构造：补偿备注填 "------"
    // 20261005 ZJH 按位置数建一个新品种（BV InitTotalProductDataInfo 的缺省：模板位置数 = 位置数，模板级曝光按位置数建满）
    static AlignProduct makeDefault(int nPositionNum);
};

// 20261005 ZJH 大品种（EnableProductFaChd 时，Jobs.xml FaJobList/FaJob<i>）
struct AlignProductFamily {
    QString strName;              // 20261005 ZJH FaJobName
    int nLastChild = 0;           // 20261005 ZJH LastChdIndex：上次用的小品种（在本大品种内的序号，0 起）
    QVector<int> vecChildren;     // 20261005 ZJH ChdJob<j>：小品种的全局品种下标
    QStringList lstChildNames;    // 20261005 ZJH ChdJobName<j>：小品种名（与 vecChildren 等长）
    QJsonObject extra;            // 20261005 ZJH 未知键
};

// ---------------------------------------------------------------------------
// 20261005 ZJH 品种表（products.json 整个文件）
// ---------------------------------------------------------------------------
struct AlignProductTable {
    int nCurrentIndex = 0;                  // 20261005 ZJH 当前品种（0 起；FSPC / 界面切换改它，标定同号）
    QVector<AlignProduct> vecProducts;      // 20261005 ZJH 品种（下标 = 品种号）
    QVector<AlignProductFamily> vecFamilies;   // 20261005 ZJH 大品种（单层模式为空）
    QJsonObject extra;                      // 20261005 ZJH 顶层未知键

    // 20261005 ZJH 解析整个文件（含文件头 version / kind）。任何类型 / 范围 / 形状不对都返回假并点名，*pOut 只在成功时改写
    static bool fromJson(const QJsonObject& o, AlignProductTable* pOut, QString* pErr);
    // 20261005 ZJH 写出整个文件（含文件头）
    QJsonObject toJson() const;
    // 20261005 ZJH 品种数补齐（S-CFG-08：只补不删）。新品种按位置数建缺省
    void ensureCount(int nCount, int nPositionNum);
    // 20261005 ZJH 按下标取品种；越界返回空指针
    const AlignProduct* product(int nIndex) const;
};

// ---------------------------------------------------------------------------
// 20261006 ZJH P1-7 旧数据迁移：P1-5b 的「这个品种的定位模板没装进位置工位」登记（D-084 / D-098，用户 10-06 裁定按品种切模板后撤销）
// ---------------------------------------------------------------------------
// P1-5b 的 BV 导入把模板与来源品种不同的品种登记在品种 extra 的 kAlignLegacyTplNotLoadedKey 下、把新品种该带的登记写在品种表顶层 extra 的
// kAlignLegacyTplNotLoadedDefaultKey 下，引擎据此拒拍。P1-7 起位置工位装全部品种的模板、按当前品种选用（D-102），这两个键不再有意义：
// 读品种表时一律丢掉（之后存盘自然不再写），谁也不再读它们。只留键名给读入时清理与用例
inline constexpr const char* kAlignLegacyTplNotLoadedKey = "bvTemplatesNotLoaded";                 // 20261006 ZJH 旧：品种 extra 的登记
inline constexpr const char* kAlignLegacyTplNotLoadedDefaultKey = "bvTemplatesNotLoadedDefault";   // 20261006 ZJH 旧：品种表顶层的新品种登记

}  // namespace quartz::align
