#pragma once
// 20261010 ZJH Q1 装配工位定义（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §3.1）。
// 装配工位就是一个普通工位：定义存在 StationDef::extra["assembly"]，StationDef 已把未知键原样往返，不改它的序列化。
// 读入（fromJson）只管类型与写法认不认得；规则（拍照位置表 1–16、点号配对、随动 Q10……）归 validate，错误文字点名到位置或点号
// 20261014 ZJH Q10b 更正：随动已解封——一台相机一种安装、随动要 D 直驱、随 XY 只用于 XYθ 且要有对象位置
#include "AsmCyclicMap.h"   // 20261014 ZJH Q11a 周期交换的设置（motion.cyclic）
#include "AsmTypes.h"
#include "AlignOutput.h"  // align::AxisMoveLimit（超限上下限）
#include "AlignStage.h"   // 20261011 ZJH Q4 align::StageParam（运控平台构型：XYθ / UVW / θXY）
#include "AlignTypes.h"   // align::PlatformParam、Axis3（对位数学库的类型，装配直接复用）
#include "AsmRobotProtocol.h"   // 20261012 ZJH Q9a AsmRobotMotionDef：机械手文本协议（运动输出段）
#include <QJsonObject>
#include <QMap>          // 20261014 ZJH Q10c-T3 mapAcqSequences
#include <QString>
#include <QStringList>
#include <QVector>

namespace quartz::vision {
struct StationDef;
class Solution;   // 20261010 ZJH 评审 I2：setAssemblyProduct 写回方案
}

namespace quartz::assembly {

// 20261010 ZJH 拍照位置表的一行（CONTEXT.md「拍照位置」）
struct AsmPosition {
    QString  strName;                                // 位置名（表里唯一，如「位置1」）
    QString  strCamera;                              // 相机名（方案 cameras 段的键；一台相机可以管几个位置）
    AsmRole  eRole = AsmRole::Target;                // 用途：目标 / 对象
    int      nPoint = 1;                             // 点号 1–8：同点号的目标与对象配成一对
    AsmMount eMount = AsmMount::Fixed;               // 安装方式（20261014 ZJH Q10b-T3 固定 / 随动 / 眼在手上；一台相机只能一种）
    QString  strStation;                             // 这个位置的位置工位名（替它取图定位）
    QString  strMarkNode = QStringLiteral("Mark");   // 位置工位里定位 Mark 的节点名（端口读它的 x / y / angle）
    // 20261012 ZJH Q9b-T2 标定基准位（虚拟 XYθ 位姿，平台坐标）：这个位置被选作某台相机的标定来源时，标定走位先走到这里再走 12 步；
    // 没设 = 与别的没设的相机共用「走位前的当前位姿」那一组（设计 §1.2）
    bool         bCalibBase = false;
    align::Axis3 axisCalibBase;
    // 20261026 ZJH P2-g2（设计 docs/superpowers/specs/2026-10-26-quartz-p2g-target-ref-design.md 裁定 P2g-7）：目标从哪来（只给目标行）——假 = 拍一次留着（缺省，不写）；
    // 真 = 每次拍（JSON targetFrom: "every"）：这一件做完（有复检段 = 复检之后，没有 = 对位之后）目标作废，下一件要重拍
    bool         bTargetEvery = false;
    // 20261026 ZJH P2-g3（裁定 P2g-8）：看哪个 Mark（方案级：进位置表与审计，不随配方）。空 = 按相机（界面显示「按相机」）；
    // 生产格子标题有它就写它。JSON 键 lookAt，空不写
    QString      strLookAt;
    // 20261027 ZJH A2-a2b（设计 docs/superpowers/specs/2026-10-27-quartz-a2-ai-corner-design.md 裁定 A2-2 / A2-3）：定位方式——空 = Mark 模板（缺省；20261102 ZJH 第 3 刀起是形状匹配，原 BV 粗定位）；corner = 找顶点（两边求交，
    // 角点 + 边 1 朝向当点特征）。方案级（位置工位的定位节点是流程结构）。JSON 键 locator，只在找顶点时写
    QString      strLocator;
};
// 20261027 ZJH A2-a2b 定位方式的写法
inline constexpr const char* kAsmLocatorCorner = "corner";
// 20261105 ZJH P6-1（用户 11-04「模板 Mark 只能用轮廓定位，不能自己选择其他定位工具」→ 选了四种都加）：定位方式扩成七种——
// 空 = 形状匹配（轮廓，缺省）、ncc = 灰度匹配、deform = 形变匹配（三种都在模板页训练）；circle = 找圆（圆心）、rect = 找矩形（中心 + 角度）、
// corner = 找顶点、blob = Blob 质心（四种不用训练，模板页「定位工具」就地调搜索区与参数）
inline constexpr const char* kAsmLocatorNcc = "ncc";
inline constexpr const char* kAsmLocatorDeform = "deform";
inline constexpr const char* kAsmLocatorCircle = "circle";
inline constexpr const char* kAsmLocatorRect = "rect";
inline constexpr const char* kAsmLocatorBlob = "blob";
// 20261105 ZJH P6-1 认得的定位方式（空 = 形状匹配；JSON 里的 mark 读成空）
bool asmLocatorKnown(const QString& strLocator);
// 20261105 ZJH P6-1 要训练模板的定位方式（形状 / 灰度 / 形变匹配）
bool asmLocatorTrained(const QString& strLocator);
// 20261105 ZJH P6-1 标定点能用的定位方式：只匹配类——标定走位时件在图里挪几毫米，找圆 / 找矩形 / 找顶点 / Blob 的搜索区不跟着走（没有上游基准），必丢
bool asmLocatorCalibOk(const QString& strLocator);

// 20261010 ZJH 仿真平台的设置（运动方式为 sim 时用）
struct AsmSimDef {
    double       dGain = 1.0;   // 走到率：1 = 一步到位，0.9 = 每次只走九成（模拟欠冲）
    int          nDelayMs = 0;  // 每次运动的耗时（毫秒，模拟机构动作）
    align::Axis3 axisStart;     // 起始轴位（演示的起始偏差由它给）
    QJsonObject  scene;         // 虚拟场景（AsmSceneRenderer 读；空 = 不画）
};

// 20261012 ZJH Q9a 评审 A-M8：运动输出走机械手时，等到位的总时限至少比等应答的时限多这么多（ms；应答之后机械手还要走）
inline constexpr int kAsmRobotMinMoveMs = 500;

// 20261010 ZJH 运动输出适配器的设置（设计 §5.7）
struct AsmMotionDef {
    AsmMotionKind eKind = AsmMotionKind::None;   // 种类
    QString       strChannel;                    // PLC 通道名（种类为 plc 时必填）；20261012 ZJH Q9a 种类为 robot 时是文本通道名；20261014 ZJH Q11a 种类为 cyclic 时是字读写通道名
    int           nBase = 100;                   // PLC 通用映射基址 B
    int           nTimeoutMs = 10000;            // 等到位的超时（20261014 ZJH 评审 B-m1：只有精度体检的下发用它；闭环与标定走位用节点参数 moveTimeoutMs，读位姿不用时限）
    int           nPollMs = 10;                  // 20261014 ZJH Q11a-T2 等到位的轮询周期（ms，1–1000；PLC 运动、周期交换与运动插件用；JSON 只在不是 10 时写）
    AsmSimDef     sim;                           // 仿真平台设置
    AsmRobotMotionDef robot;                     // 20261012 ZJH Q9a 机械手文本协议（种类为 robot 时用；只在那时写进 JSON）
    AsmCyclicDef  cyclic;                        // 20261014 ZJH Q11a 周期交换（种类为 cyclic 时用；只在那时写进 JSON）
    QString       strDevice;                     // 20261014 ZJH Q11b 运动设备名（方案 motion.devices 的键；种类为 plugin 时用，只在那时写进 JSON）
    QVector<int>  vecAxisMap;                    // 20261014 ZJH Q11b 第 k 根实轴用设备的哪根轴（空 = 0..n−1；种类为 plugin 时用、非空才写）
};

// 20261011 ZJH Q2a-T9 卡槽的挂法（设计 docs/superpowers/specs/2026-10-11-quartz-q2a-align-node-library-design.md §6）
enum class AsmSlotMode : int {
    Affect = 0,   // 20261011 ZJH 影响回复：挂进位置工位，判 NG 时这个位置拍照定位失败、动作回 NG 并点名卡槽
    Record = 1,   // 20261011 ZJH 只记录：挂进这个位置的记录工位，结果只进记录库与 NG 图，不改动作的回复
};

// 20261011 ZJH Q2a-T9 阶段卡槽：来料预检（阶段 1）/ 贴后质检（阶段 4）挂的一个检测工具（CONTEXT.md「卡槽」）。
// 卡槽节点的参数存在挂载处（位置工位或记录工位）的流程里，这里只记挂在哪、怎么挂
struct AsmSlot {
    QString     strName;                         // 卡槽名 = 挂载处流程里的节点名（装配工位内唯一）
    int         nStage = 1;                      // 阶段：1 来料预检（拍目标 / 拍对象时跑）/ 4 贴后质检（复检时跑）
    QString     strPosition;                     // 挂在哪个拍照位置（位置表里的位置名）
    QString     strToolType;                     // 工具类型（工具目录里的类型名，如 DataCode / Blob）
    AsmSlotMode eMode = AsmSlotMode::Record;     // 挂法（缺省只记录：不改生产回复的那一边）
};

// 20261011 ZJH Q2a-T9 位置工位 / 记录工位里的固定节点名（卡槽名不能与它们重名；改名 = 改方案格式）
namespace slotnode {
inline const QString kImage = QStringLiteral("图像源");               // i18n: skip（节点名是数据）
inline const QString kShotPhase = QStringLiteral("拍照阶段");          // i18n: skip
inline const QString kGateIncoming = QStringLiteral("门·来料预检");    // i18n: skip
inline const QString kGateRecheck = QStringLiteral("门·贴后质检");     // i18n: skip
}   // namespace slotnode

// 20261013 ZJH Q10a-T4 相机同步（设计 docs/superpowers/specs/2026-10-13-quartz-q10a-sync-capture-design.md §2、裁定 Q10a-R8）：一个装配工位一种——
// 关（缺省）= 软触发并行（一拍的相机在一次控制锁里同时戳）；开 = IO 硬触发同步（位置工位与记录工位一律 HwSync，带同一组同步线）。JSON 键 sync，只在开着时写
struct AsmSyncDef {
    bool    bIo = false;          // 硬触发同步
    QString strDevice;            // 方案 io.devices 里的设备名
    int     nLine = 0;            // 输出线号（0 起）
    int     nPulseMs = 5;         // 脉宽（1–1000 ms）
    bool operator==(const AsmSyncDef&) const = default;   // 20261013 ZJH 逐字段（设置相同的比较）
};

// 20261018 ZJH Q13e-T4 数字 I/O 触发的一条动作线（设计 docs/superpowers/specs/2026-10-18-quartz-q13e-io-control-design.md R8）
struct AsmIoAction {
    int  nAction = static_cast<int>(AsmAction::Full);   // 20261018 ZJH 动作码（同 PLC 命令字 1–8；记抓取位不收）
    int  nLine = 0;                                     // 20261018 ZJH 输入线号（0 起；为 1 = 要这个动作）
    bool operator==(const AsmIoAction&) const = default;   // 20261018 ZJH 逐字段（向导「没变不重装」）
};

// 20261018 ZJH Q13e-T4 数字 I/O 触发（设计 R8–R10）：照 PLC 命令字的四相握手，动作输入线按电平读（不抢装配器的沿槽）；
// 握手输出线 -1 = 不接（忙与完成至少接一根）。设备是方案 io.devices 里的名字。JSON 键 io，只在开着时写（老方案存一次不多一个键）
struct AsmIoDef {
    bool                 bEnabled = false;   // 20261018 ZJH 开关
    QString              strDevice;          // 20261018 ZJH 方案 io.devices 里的设备名
    int                  nPollMs = 10;       // 20261018 ZJH 轮询周期（1–1000 ms）
    QVector<AsmIoAction> vecActions;         // 20261018 ZJH 动作 → 输入线
    int                  nBusy = -1;         // 20261018 ZJH 忙（受理到完成）
    int                  nDone = -1;         // 20261018 ZJH 完成（写好结果之后置 1，动作输入全部回 0 才清）
    int                  nOk = -1;           // 20261018 ZJH OK（保持到下一单开始）
    int                  nNg = -1;           // 20261018 ZJH NG：工艺上不合格（超限、没收敛、复检超差、卡槽判 NG）
    int                  nError = -1;        // 20261018 ZJH 出错：别的失败（中枢拒、拆工位、视觉没做成）
    bool operator==(const AsmIoDef&) const = default;   // 20261018 ZJH 逐字段（向导「没变不重装」）
};

// 20261010 ZJH PLC 命令字触发的设置（设计 §5.5）
struct AsmPlcDef {
    bool    bEnabled = false;   // 开关
    QString strChannel;         // 通道名
    int     nBase = 100;        // 基址 B
    int     nPollMs = 20;       // 轮询周期
    // 20261106 ZJH 现场简化 P4：整数倍率 ×10^n 的 n（1–4，缺省 3 = ×1000）——命令字回复（目标轴位 / 偏差）与 PLC 运动（目标 / 当前轴位）的 32 位整数都按它换算。
    // JSON 键 intExp，只在不是 3 时写（老方案存一次逐字节不变）
    int     nIntExp = 3;
};

// 20261011 ZJH Q2e 可选工段（D10，CONTEXT.md「可选工段」）：主干里可以不生成的段；不生成，它对应的动作就不能发
struct AsmSections {
    bool bLoop = true;      // 闭环段（门·闭环 + 闭环对位）：不生成 = 「全流程」不可用（PLC 用「计算」自己走位）
    bool bRecheck = true;   // 复检段（门·复检 + 复检）：不生成 = 「复检」不可用
    // 20261013 ZJH Q9c-T2 拾取段（门·拾取 + 拍照定位·料 + 拾取求解）：叠加在引导对位 / 贴装上，只拾取模板恒在（不看它）。
    // 缺省不生成；JSON 只在开着时写 pick（老方案存一次不多一个键）
    bool bPick = false;
};

// 20261013 ZJH Q9c-T2 工艺模板（设计 docs/superpowers/specs/2026-10-13-quartz-q9c-pick-place-design.md §1、裁定 Q9c-R1）：核心三选一——
// 引导对位（平台带着对象对到目标，可闭环；Q1 起的 guidePlace）/ 贴装（机械手或吸嘴拿着零件放到目标上，开环一次放，不生成闭环段）/
// 只拾取（只有拾取段与标定段）。写法是方案格式，改名 = 改格式
inline const QString kAsmTemplateGuide = QStringLiteral("guidePlace");   // i18n: skip（方案里的写法）
inline const QString kAsmTemplatePlace = QStringLiteral("place");        // i18n: skip
inline const QString kAsmTemplatePick = QStringLiteral("pick");          // i18n: skip

// 20261012 ZJH Q8 机台示意的设置（设计 docs/superpowers/specs/2026-10-12-quartz-q8-machine-schematic-design.md §0.3）：
// 工件外形（DXF）的摆放、机械手工作范围（占位，Q9 接管）。JSON 键 machine，只写不是缺省的那一段（没设过的老方案存一次不多一个键）。
// 越界不钳位（裁定 Q8-R7：这是用户填的几何，钳了画出来就是错的）：setAssemblyMachine 拒收，示意遇到坏的说明而不画；
// 不进 AssemblyDef::validate（只管显示，写错了不能让装配工位装不上）
struct AsmMachineDef {
    QString strDxfFile;            // 20261012 ZJH 工件外形文件：工位数据目录里的文件名（空 = 没导入；20261012 ZJH Q8 评审 A-I2：导入后按内容命名 workpiece-<SHA-1 前 12 位>.dxf）
    QString strDxfSource;          // 20261012 ZJH 导入时的原文件名（只显示）
    bool    bDxfFollow = true;     // 20261012 ZJH 摆放跟随目标 Mark 质心（假 = 用 dDxfX / dDxfY）
    double  dDxfX = 0.0;           // 20261012 ZJH DXF 原点放在机台系的 x（mm；跟随时不用）
    double  dDxfY = 0.0;           // 20261012 ZJH DXF 原点放在机台系的 y（mm；跟随时不用）
    double  dDxfDeg = 0.0;         // 20261012 ZJH 绕 DXF 原点转（度，顺时针为正）
    bool    bRobot = false;        // 20261012 ZJH 画机械手工作范围
    double  dRobotX = 0.0;         // 20261012 ZJH 机械手基座 x（机台系 mm）
    double  dRobotY = 0.0;         // 20261012 ZJH 机械手基座 y（机台系 mm）
    double  dRobotRMin = 0.0;      // 20261012 ZJH 工作范围内半径（mm；Q8 评审 B-I3：是半径不是直径，样本上的 Φ 要除以 2）
    double  dRobotRMax = 500.0;    // 20261012 ZJH 工作范围外半径（mm）

    bool operator==(const AsmMachineDef&) const = default;   // 20261012 ZJH 逐字段相等（没变不置脏）
    // 20261012 ZJH 全是缺省（JSON 不写 machine 键）
    bool isDefault() const;
    // 20261012 ZJH 校验：数都是有限数、0 ≤ 内半径 < 外半径 ≤ 5000 mm、摆放与基座 |x|、|y| ≤ 100000 mm、|θ| ≤ 360°、文件名是裸文件名。
    // 不过返回 false 并点名
    bool validate(QString* pErr) const;
};

// 20261010 ZJH 装配工位定义
struct AssemblyDef {
    int                    nVersion = 1;                               // 格式版本
    QString                strTemplate = kAsmTemplateGuide;            // 工艺模板（20261013 ZJH Q9c-T2 三种：guidePlace / place / pick）
    // 20261102 ZJH 第 2 刀 P2（U1：品种并进配方）：品种表与当前品种只读不改——原样往返（老方案逐字不变）、迁移引擎变量时认「当前品种」那份、
    // 触发中枢拿 PLC 命令里的品种号与它比（不一致拒）；界面不再露、运行中不再切。
    // 20261102 ZJH 第 3 刀 P3（删 BV）：位置端口不再随拍照请求下发品种号（原给 BV 粗定位节点按品种取模板，随 BV 删了）
    QStringList            lstProducts{QStringLiteral("品种1")};        // 品种表   // i18n: skip（缺省品种名是数据）
    int                    nProduct = 0;                               // 当前品种下标
    QVector<AsmPosition>   vecPositions;                               // 拍照位置表
    align::PlatformParam   platform;                                   // 逻辑平台（恒为 XYD：求解、补偿、标定都在虚拟 XYD 空间里做）
    // 20261011 ZJH Q4 物理平台（运控平台构型，设计 docs/superpowers/specs/2026-10-11-quartz-q4-platform-kin-design.md §2.1）：
    // XYθ 时实轴 = 虚拟轴（逻辑轴向在 platform.sign）；UVW / θXY 时逻辑轴向固定 +1、直接驱动，物理方向在 stage 里，运动输出那一层换算
    align::StageParam      stage;
    align::AxisMoveLimit   limits;                                     // 超限（mm / 度）
    AsmMotionDef           motion;                                     // 运动输出
    AsmPlcDef              plc;                                        // PLC 命令字触发
    AsmRobotReqDef         robotReq;                                   // 20261012 ZJH Q9a-T4 机器人请求（只在开着时写 robotReq 键）
    AsmIoDef               io;                                         // 20261018 ZJH Q13e-T4 数字 I/O 触发（只在开着时写 io 键）
    AsmSyncDef             sync;                                       // 20261013 ZJH Q10a-T4 相机同步（只在硬触发同步时写 sync 键）
    // 20261014 ZJH Q10c-T3 按拍照阶段选采集序列（设计 docs/superpowers/specs/2026-10-14-quartz-q10c-acq-sequence-design.md §5、裁定 Q10c-R6 / R7）：
    // 拍照阶段（AsmShot 的整数值）→ 方案 acquisition 段里的序列名；没设 = 基本（并行软触发，每台相机一帧）。JSON 键 acqSequences
    //（{"target": 名, "object": …, "recheck": …, "calib": …, "pick": …}），只写设了的、全没设不写。序列在不在方案、可不可用由装配时核
    QMap<int, QString>     mapAcqSequences;
    QVector<AsmSlot>       vecSlots;                                   // 20261011 ZJH Q2a-T9 阶段卡槽（空 = 没挂；没有时不写 slots 键）
    AsmSections            sections;                                   // 20261011 ZJH Q2e 可选工段（缺省两段都生成；JSON 只在关掉时写 sections 键）
    AsmMachineDef          machine;                                    // 20261012 ZJH Q8 机台示意的设置（缺省不写 machine 键）
    // 20261026 ZJH P2-g2（裁定 P2g-6 / Q4）：对象每次对位后作废（BV 缺省）——对位下发（计算的运动输出、闭环下发过）之后对象 Mark 打「用过」，
    // 再计算要先重拍对象。新建工位写真（JSON objectOnce: true）；老方案没有这个键 = 照旧复用（不改现场 PLC 分开发「拍对象 / 计算 / 计算」的行为）
    bool                   bObjectOnce = false;
    // 20261026 ZJH P2-f2b（设计 docs/superpowers/specs/2026-10-26-quartz-p2f2-calib-first-design.md 裁定 P2f2-7）：标定方式——template（模板，缺省）；
    // 二维码（自动）/ 全局二维码 / 棋盘格（手动）要 P6。JSON 键 calibMethod 只在不是模板时写（老方案存一次逐字节不变）；进标定指纹，换方式即作废
    QString                strCalibMethod = QStringLiteral("template");
    QString                strMachineErr;                              // 20261012 ZJH Q8 评审 A-I3：machine 段读坏的原因（不写盘；空 = 读得好）
    QJsonObject            extra;                                      // 顶层不认识的键（原样往返）

    // 20261010 ZJH 读：缺键取缺省；类型不对、写法认不出时返回 false 并点名键
    static bool fromJson(const QJsonObject& o, AssemblyDef* pOut, QString* pErr);
    // 20261010 ZJH 写：从 extra 起，认识的键覆盖
    QJsonObject toJson() const;
    // 20261010 ZJH 规则校验（设计 §3.1）：违反时返回 false，错误文字点名到位置名或点号
    bool validate(QString* pErr) const;
    // 20261010 ZJH 用到的点号（升序、去重）
    QVector<int> points() const;
    // 20261010 ZJH 按用途与点号取位置（没有返回 nullptr）。20261026 ZJH P2-g1：按对象找时这个点是「目标+对象」自己成的点就交它（它就是这个点的对象）
    const AsmPosition* position(AsmRole eRole, int nPoint) const;
    // 20261010 ZJH 当前品种名（下标越界时返回空串）
    QString productName() const;
    // 20261014 ZJH Q10c-T3 这个拍照阶段用的采集序列名（空 = 基本）
    QString acqSequenceOf(AsmShot eShot) const { return mapAcqSequences.value(static_cast<int>(eShot)); }
    // 20261014 ZJH Q10c 评审 B-I2 / A-M6：这个定义有没有这个拍照阶段（核心段 → 拍目标 / 拍对象；复检段 → 复检；拾取段 → 拾取；标定走位恒有）
    bool hasShot(AsmShot eShot) const;
    // 20261014 ZJH Q10c 评审 B-I2 / A-M6：现有拍照阶段里设了的序列（拍照阶段 → 序列名）。关掉的工段留下的那一项不算——校验、装配期核、
    // 向导汇总都只看它（留在定义里是记忆：工段再打开时还在），不让看不见的引用挡路
    QMap<int, QString> liveAcqSequences() const;
    // 20261011 ZJH Q2a-T9 按位置名取位置（没有返回 nullptr）
    const AsmPosition* positionNamed(const QString& strName) const;
    // 20261013 ZJH Q9c-T2 各段生成没有（主干生成、动作能不能发、校验都从这四个问，裁定 Q9c-R1）
    bool hasCore() const;      // 拍目标 / 拍对象 / 计算段：只拾取模板没有
    bool hasLoop() const;      // 闭环段：只有引导对位、且没关
    bool hasRecheck() const;   // 复检段：有核心段、且没关
    bool hasPick() const;      // 拾取段：只拾取模板恒在；引导对位 / 贴装按 sections.bPick
};

// 20261010 ZJH 从工位取装配定义：工位不是装配工位或段读不进来时返回 false
bool assemblyDefOf(const vision::StationDef& def, AssemblyDef* pOut, QString* pErr);
// 20261010 ZJH 把装配定义写进工位的 extra（工位因此成为装配工位）
void storeAssemblyDef(vision::StationDef* pDef, const AssemblyDef& def);
// 20261102 ZJH 第 2 刀 P2（U1）：setAssemblyProduct（运行时换了品种写回方案）去掉了——不再切品种
// 20261012 ZJH Q8 把机台设置写回方案（置脏，随方案存盘）。没给方案、工位不在、不是装配工位、读不出、设置校验不过都返回 false 且方案不动；
// 没变返回 true、不置脏
bool setAssemblyMachine(vision::Solution* pSol, const QString& strStation, const AsmMachineDef& machine, QString* pErr);
// 20261012 ZJH Q9a 评审 A-I4：对外（机器人请求的回复）说偏差 / 残差用的轴向——机械手平台是控制器轴向（与回复里的 x / y / rz 同一个坐标系），
// 别的平台 (+1, +1, +1)（照平台坐标，同 PLC 结果块）
align::AxisSign asmControllerSign(const AssemblyDef& def);
// 20261014 ZJH Q11a 评审 A-M6 / B-m4：字读写通道上的映射区不能叠——各装配工位（工位名, 定义；工位名空 = 定义自检，用处不带工位名）的
// 周期交换输出块 / 输入块与同一条通道上别的映射区（别的工位的块、任何工位的 PLC 通用映射 48 / 54 个字）两两比，重叠了返回 false，
// 点名通道、两个用处与地址。PLC 通用映射之间不比：同一工位的运动输出与 PLC 命令字本就共用一份映射（同一基址）；跨工位同址是 Q11a 之前就有的口子（另议）
bool asmCheckWordRangeClaims(const QVector<QPair<QString, AssemblyDef>>& vecDefs, QString* pErr);
// 20261106 ZJH 现场简化 P5（用户 11-06「PLC 基址可以改，和别的工位撞了当场提示。新建工位自动挑一个没被占用的基址」）：
// self 的 PLC 通用映射（开着的命令字触发、走 PLC 的运动输出）与 vecOthers（别的装配工位：工位名, 定义）里同一条通道上地址交叠的，逐条交回一句；
// 不叠交回空。只提示、不拒：跨工位同址是 Q11a 之前就有的口子（见上），老方案照样装得上
QStringList asmPlcMapClashes(const AssemblyDef& self, const QVector<QPair<QString, AssemblyDef>>& vecOthers);
// 20261106 ZJH 现场简化 P5：给新建工位挑基址——从 100 起每次加 100，挑第一个与 vecOthers 的命令字 / 运动输出区间都不交叠的
//（不论开没开、不论通道：新工位还没选通道，日后接到同一台 PLC 上也不撞；区间长度按各自平台的轴数）。挑不到交回 100
int asmFreePlcBase(const AssemblyDef& self, const QVector<AssemblyDef>& vecOthers);
// 20261014 ZJH Q11b（设计 docs/superpowers/specs/2026-10-14-quartz-q11b-motion-plugins-design.md §4）：运动插件实际用的轴映射——
// 定义里给了就用它，空 = 0..n−1（n = 平台实轴根数）
QVector<int> asmPluginAxisMap(const AssemblyDef& def);
// 20261014 ZJH Q11b（裁定 Q11b-R6）：同一台运动设备的同一根轴只给一个装配工位——各装配工位（工位名, 定义）里走运动插件的，
// 按「设备 + 轴」两两不同；不同的轴可以分给不同的工位（一台多轴控制器带两个平台）。重复了返回 false 并点名设备、轴与两个工位
bool asmCheckMotionAxisClaims(const QVector<QPair<QString, AssemblyDef>>& vecDefs, QString* pErr);
// 20261014 ZJH Q10b-T3（设计 docs/superpowers/specs/2026-10-14-quartz-q10b-follow-mount-design.md §1、裁定 Q10b-R2）：安装方式 → 换算用的相机安装——
// 固定 → SepFix、随动（只随 XY）→ ShareXY、眼在手上 → ShareXYD
align::CamPlatformType asmCamTypeOf(AsmMount eMount);
// 20261014 ZJH Q10b-T3 这个拍照位置换算用的平台：工位平台，相机安装换成这个位置的
align::PlatformParam asmPlatformFor(const AssemblyDef& def, const AsmPosition& pos);
// 20261014 ZJH Q10b-T3 这台相机的安装方式（validate 保证一台相机只有一种）：位置表里它的第一个位置的；表里没有这台相机 = 固定
AsmMount asmCameraMount(const AssemblyDef& def, const QString& strCamera);

}   // namespace quartz::assembly
