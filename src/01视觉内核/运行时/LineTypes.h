#pragma once
// 20261015 ZJH Q13a-T1 产线运行时的公共类型（设计 docs/superpowers/specs/2026-10-15-quartz-q13a-line-runtime-design.md §2、§3.2、§4.4）。
// 状态、命令码、状态码、错误码的结构照 MERLIC 26.03（手册《MERLIC 状态机》《插件与 PLC 之间的通讯》《用于与 PLC 通讯的字段》《错误处理》，本机安装包核过）：
// PLC 侧拿 MERLIC 的功能块改改就能用；Quartz 自己的取舍（不照搬的地方）写在设计 §2 与参考文档 docs/reference/line-control-block.md。
// 01 层（界面层可直接认），只依赖 Qt Core
#include "ExposeTypes.h"   // 20261015 ZJH Q13d：迭代参数的类型（ExposeType，只依赖 Qt 基础类型的轻头文件）

#include <QString>
#include <QVariant>   // 20261015 ZJH Q13d：迭代参数的值
#include <QVector>    // 20261015 ZJH Q13d：一组迭代参数
#include <QtGlobal>

namespace quartz::vision {

// 20261015 ZJH 产线状态（设计 §2）。枚举值只在进程内用（不持久化）；对 PLC 的编码见 lineStateCode
enum class LineState : int {
    Preoperational,    // 20261015 ZJH 启动中：开机还没装配完、复位途中（过渡态）
    Initialized,       // 20261015 ZJH 未装配：装配了但没有可运行的工位（空方案）；Q13b 起「卸载配方」之后
    Ready,             // 20261015 ZJH 就绪：装配好、停着
    SingleExecution,   // 20261015 ZJH 单次运行（Q13c）
    Running,           // 20261015 ZJH 运行中：连续运行（MERLIC ContinuousExecution）
    Error,             // 20261015 ZJH 出错：上一个生命周期动作失败，等复位
    Halted,            // 20261015 ZJH 停机：停了且资源已释放（工位拆掉、相机与通道关掉），等复位
};

// 20261015 ZJH 命令（设计 §3.2）。取值 = MERLIC MELSEC 插件的 gMV_ReqCommandCode，PLC 原样写这个数
enum class LineCommand : int {
    None = 0,                  // 20261015 ZJH 没有命令（握手的空闲值）
    SelectModeAutomatic = 1,   // 20261015 ZJH 选自动模式（Quartz 只有自动一种：成功、不动）
    PrepareRecipe = 2,         // 20261015 ZJH 准备配方（Q13b）
    UnprepareRecipe = 3,       // 20261015 ZJH 卸载配方（Q13b）
    StartSingleJob = 4,        // 20261015 ZJH 单次运行（Q13c）
    StartContinuous = 5,       // 20261015 ZJH 连续运行（启动）
    Halt = 6,                  // 20261015 ZJH 停机（停 + 释放资源）
    Reset = 7,                 // 20261015 ZJH 复位（停 → 重新装配 → 就绪）
    Stop = 8,                  // 20261015 ZJH 停止（优雅：等在跑的动作做完）
    Abort = 9,                 // 20261015 ZJH 中止（立即停）
    DequeueResult = 10,        // 20261015 ZJH 结果出队（Q13c）
    AcknowledgeError = 11,     // 20261015 ZJH 确认错误（控制块自己处理，不进运行时）
};

// 20261015 ZJH 命令从哪来（审计记在谁头上、写入权限怎么判，设计 §3.5、§5）
enum class LineSource : int {
    Ui,           // 20261015 ZJH 本机界面（顶栏、菜单、绑定控件）
    Plc,          // 20261015 ZJH 产线控制块（PLC 字块）
    Io,           // 20261015 ZJH 数字 IO 控制线（Q13c）
    Boot,         // 20261015 ZJH 开机
    Recipe,       // 20261015 ZJH 换型（RecipeManager 回调）
    Reassemble,   // 20261015 ZJH 重装（应用拓扑、标定、设备窗口、BV 导入、改表）
    Link,         // 20261015 ZJH 主从（从机收推送；20261018 ZJH Q13f：主机经链路发来的启动 / 停止也是这个来源）
    Plugin,       // 20261020 ZJH Q15a（设计 2026-10-20-quartz-q15a-comm-plugin-host-design R5 / R6）：通讯插件实例（调用者名 = 「插件:<实例名>」）
};

// 20261015 ZJH 调用者：来源 + 用户名（界面来的是当前登录用户；空 = 按来源取缺省执行者，见 lineActorOf）
struct LineCaller {
    LineSource eSource = LineSource::Ui;   // 20261015 ZJH 来源
    QString    strUser;                    // 20261015 ZJH 用户名（审计用；空 = 缺省）
};

// 20261015 ZJH Q13d：一个迭代参数（设计 2026-10-15-quartz-q13d-single-job-results-design R10）——PLC 在迭代参数区按「类型 + 位号 + 使用位」写的一项，
// 控制块解码出来（只收使用位为 1 的）；运行时按「参数 × 类型 × 位号」对到开放参数，作为工位的会话覆盖生效（不写方案）
struct LineIterParam {
    ExposeType eType = ExposeType::Real;   // 20261015 ZJH 类型（迭代参数区按类型分段）
    int        nSlot = 0;                  // 20261015 ZJH 类型内位号
    QVariant   value;                      // 20261015 ZJH 值：bool / qint32 / float / QString
};

// 20261015 ZJH 命令的附带参数（PrepareRecipe 的配方号，Q13b 用；Q13d：启动 / 单次运行的迭代参数）
struct LineArgs {
    bool   bRecipeIdInUse = false;   // 20261015 ZJH 配方号字段有没有用（MERLIC gMV_CommandRecipeIdInUse）
    qint32 nRecipeId = 0;            // 20261015 ZJH 配方号（MERLIC gMV_CommandRecipeId）
    // 20261015 ZJH Q13d：控制块执行 4 / 5 之前读了迭代参数区（没配迭代参数区 = 假）；假时运行时不动会话覆盖的来源（照配方值）
    bool   bIterRead = false;
    QVector<LineIterParam> vecIter;  // 20261015 ZJH Q13d：使用位为 1 的迭代参数（空 = 照配方值）
    // 20261020 ZJH Q15a（R7，照 MERLIC MEAS_ID / PART_ID）：启动 / 单次运行带的测量号与零件号，原样随这个作业的结果回去（空 = 不带）
    QString strMeasId;
    QString strPartId;
};

// 20261015 ZJH 命令的结果。nError 取 linecode 里的码；成功时为 linecode::kNoError
struct LineResult {
    bool    bOk = true;     // 20261015 ZJH 成没成
    quint32 nError = 1;     // 20261015 ZJH 错误码（成功 = 1，同 MERLIC「1 = 没有错误」）
    QString strWhy;         // 20261015 ZJH 原因（界面语言，界面与日志用）
};

// 20261015 ZJH 错误码（设计 §4.4）。结构照 MERLIC 0xSCNN：S 严重程度（1 关键 / 2 错误 / 4 警告）、C 组件（1 产线 / 2 方案·配方 / 4 控制服务 / 8 通道）、NN 性质（Quartz 自定）
namespace linecode {
inline constexpr quint32 kNotStarted = 0;            // 20261015 ZJH 控制块还没起（MERLIC：0 = 插件没起）
inline constexpr quint32 kNoError = 1;               // 20261015 ZJH 没有错误
inline constexpr quint32 kUnknownCommand = 0x2401;   // 20261015 ZJH 命令码不认识
inline constexpr quint32 kNotExecutable = 0x2402;    // 20261015 ZJH 当前状态不能执行这条命令（MERLIC BadNotExecutable）
inline constexpr quint32 kFrontendAccess = 0x2403;   // 20261015 ZJH 界面已接管，PLC 命令不执行
inline constexpr quint32 kBusy = 0x2404;             // 20261015 ZJH 忙：另一个生命周期动作在进行
inline constexpr quint32 kNotSupported = 0x2405;     // 20261015 ZJH 本版不支持（Q13b 起：4 / 10）
inline constexpr quint32 kStaleCommand = 0x2406;     // 20261015 ZJH 遗留命令（控制块起来之前就在），没执行
inline constexpr quint32 kRemoteControlled = 0x2407;  // 20261015 ZJH 产线受 PLC 控制，本机界面没接管（只给界面看，不上 PLC）
inline constexpr quint32 kNoSingleStations = 0x2408;  // 20261015 ZJH Q13d：没有能单次运行的工位（只有装配 / 对位驱动的工位）
inline constexpr quint32 kDequeueInFreeRun = 0x2409;  // 20261015 ZJH Q13d：自由运行模式不用结果出队
inline constexpr quint32 kNoResult = 0x4409;         // 20261015 ZJH Q13d 警告：结果出队等到超时还没有结果（结果区不动）
inline constexpr quint32 kAreaIoFailed = 0x2801;      // 20261015 ZJH Q13d 评审 A-I3：结果区 / 迭代参数区持续读写不成（区尾多半超出 PLC 的寄存器范围），命令没执行 / 结果没写出
inline constexpr quint32 kIterParamsRejected = 0x4210;   // 20261015 ZJH Q13d 警告：迭代参数不对（对不上开放参数 / 类型不对 / 超范围），整组不用、照配方值跑
inline constexpr quint32 kStartFailed = 0x2110;      // 20261015 ZJH 启动失败
inline constexpr quint32 kAssembleFailed = 0x2111;   // 20261015 ZJH 装配失败（开机 / 复位 / 重装）
inline constexpr quint32 kStopTimeout = 0x4112;      // 20261015 ZJH 警告：优雅停止等不到在跑的动作，已按中止收尾（线已停）
inline constexpr quint32 kNotRestored = 0x2120;      // 20261015 ZJH 换型后没能恢复运行
// 20261015 ZJH Q13b：C = 2 方案·配方
inline constexpr quint32 kRecipeUnknown = 0x2201;    // 20261015 ZJH 配方号不在方案库里（或没给配方号：B+1 = 0）
inline constexpr quint32 kRecipeLoadFailed = 0x2202;  // 20261015 ZJH 配方读不进 / 合成不了 / 预检不过（线没停，原配方照旧）
inline constexpr quint32 kRecipeSaveFailed = 0x2203;  // 20261015 ZJH 当前配方有未存改动，存盘失败（没换）
inline constexpr quint32 kRecipeOnSlave = 0x2205;    // 20261015 ZJH 从机不收准备 / 卸载配方（配方由主机下发）
}   // namespace linecode

// 20261015 ZJH 状态位字（设计 §4.2 B+12）：PLC 不用解 MERLIC 的位编码就能判运行 / 出错 / 接管
namespace linebits {
inline constexpr quint16 kReady = 1u << 0;         // 20261015 ZJH 就绪、可以启动（就绪且不忙、没被界面接管）
inline constexpr quint16 kRunning = 1u << 1;       // 20261015 ZJH 运行中（连续或单次）
inline constexpr quint16 kError = 1u << 2;         // 20261015 ZJH 出错
inline constexpr quint16 kTakenOver = 1u << 3;     // 20261015 ZJH 界面已接管
inline constexpr quint16 kBusy = 1u << 4;          // 20261015 ZJH 生命周期动作进行中
inline constexpr quint16 kHalted = 1u << 5;        // 20261015 ZJH 停机
inline constexpr quint16 kInitialized = 1u << 6;   // 20261015 ZJH 未装配
inline constexpr quint16 kPreop = 1u << 7;         // 20261015 ZJH 启动中
}   // namespace linebits

// 20261015 ZJH 对 PLC 的状态码（MERLIC gMV_CurrentState 的按位编码，设计 §2）：接管时报 264（OperationalFrontendAccessMode）
int lineStateCode(LineState eState, bool bTakenOver);
// 20261015 ZJH 状态位字（设计 §4.2）
quint16 lineStatusBits(LineState eState, bool bBusy, bool bTakenOver);
// 20261015 ZJH 状态的中文原文（审计与日志用，不翻译）
QString lineStateName(LineState eState);
// 20261018 ZJH Q13f-T4：状态位字 → 一个词（界面与日志；按出错 > 已接管 > 停机 > 未装配 > 启动中 > 忙 > 运行中 > 就绪 的次序取第一个），过翻译。
// 主机看从机心跳里的状态位时用（从机的状态码 / 状态位只是一组数，主机没有对方的运行时）
QString lineBitsWord(quint16 nBits);
// 20261015 ZJH 状态的界面文字（翻译）
QString lineStateText(LineState eState);
// 20261015 ZJH 命令码 → 命令；认不出（不在 0..11）返回 false
bool lineCommandFromCode(int nCode, LineCommand* pOut);
// 20261015 ZJH 命令的中文原文（审计与日志用，不翻译）
QString lineCommandName(LineCommand eCmd);
// 20261015 ZJH 来源的缺省执行者（审计记在谁头上；界面来的用当前登录用户）：PLC → 「PLC」、IO → 「IO」、开机 / 重装 / 换型 → 「系统」、主从 → 「主机」
// （Q13a 评审 B-M1：主从推送是主机下发的，记「主机」比「系统」好查）
QString lineActorOf(const LineCaller& caller);

}   // namespace quartz::vision
