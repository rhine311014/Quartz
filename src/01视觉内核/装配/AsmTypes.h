#pragma once
// 20261010 ZJH Q1 装配工艺引擎底座：公共枚举与文字（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §3、§5）。
// 整数值写进 PLC 寄存器与方案文件，只能在末尾追加、不能改已有的值
#include <QString>

namespace quartz::assembly {

// 20261010 ZJH 动作：装配工位一次触发要做的事（CONTEXT.md「动作」）；整数值 = PLC 通用映射的命令字
enum class AsmAction : int {
    None = 0,      // 20261010 ZJH 无（头节点的缺省值：普通软触发跑一轮什么都不做）
    Target = 1,    // 20261010 ZJH 拍目标
    Object = 2,    // 20261010 ZJH 拍对象
    Compute = 3,   // 20261010 ZJH 计算
    Recheck = 4,   // 20261010 ZJH 复检
    Full = 5,      // 20261010 ZJH 全流程：拍目标 → 闭环对位 → 复检
    Calibrate = 6,  // 20261011 ZJH Q2a-T5 标定：平台走位 → 九点求解 → 存标定（设计 §4、§7）
    // 20261013 ZJH Q9c-T3 拾取段两个动作（设计 docs/superpowers/specs/2026-10-13-quartz-q9c-pick-place-design.md §4、裁定 Q9c-R6）
    PickTeach = 7,  // 20261013 ZJH 拾取示教：拍料 → 料坐标系 + 抓取位 → 写进当前朝向那一槽
    Pick = 8,      // 20261013 ZJH 拾取：拍料 → 选槽 → 求抓取位姿（只算不走，同「计算」）
};
// 20261013 ZJH Q9c-T3 可下发动作的上限（actionFromInt、头节点参数枚举、主干清单的动作循环共用一处，裁定 Q9c-R20）
inline constexpr int kAsmMaxAction = static_cast<int>(AsmAction::Pick);
// 20261013 ZJH Q9c 评审 A-I2：PLC 命令字 / 机器人请求的「记抓取位」——不是主干动作（中枢借 → 读运动输出 → 写引擎变量 → 还），
// 紧接在动作号之后（命令字只能在末尾追加）；动作枚举不收它
inline constexpr int kAsmCmdRecordGrip = kAsmMaxAction + 1;

// 20261010 ZJH 触发来源（工步追踪里记一笔，界面按它显示）
enum class AsmSource : int {
    Unknown = 0,   // 20261010 ZJH 不明（头节点存着的缺省值：经软触发 / IO 沿直接跑的一轮）
    Manual = 1,    // 20261010 ZJH 手动（界面按钮）
    Plc = 2,       // 20261010 ZJH PLC 命令字
    Io = 3,        // 20261010 ZJH IO 输入沿
    Robot = 4,     // 20261010 ZJH 机器人请求（Q9 才接，Q1 只留入口）
};

// 20261010 ZJH 拍照位置的用途
enum class AsmRole : int {
    Target = 0,   // 20261010 ZJH 目标：装配要对准的基准
    Object = 1,   // 20261010 ZJH 对象：要被搬去对准目标的工件
    // 20261012 ZJH Q9b-T2 标定点：平台 / 机械手带进这台相机视野的 Mark，只在标定走位时拍；不配对（点号 0）、生产各段不拍；
    // 标定结果按这台相机的生产用途存（asmCalibRoleOf），不单独存一份
    Calib = 2,
    // 20261013 ZJH Q9c-T2 料：料盘 / 供料器里待抓零件上的 Mark，固定在世界里（不随平台），只在拾取段拍；点号 = 料 Mark 的序号 1–2，
    // 与目标 / 对象的点号互不相干、不配对（裁定 Q9c-R2 / R13）；标定按目标侧存（世界里固定，换算式与目标同一个，Q9c-R19）
    Part = 3,
    // 20261026 ZJH P2-g1 目标+对象（设计 docs/superpowers/specs/2026-10-26-quartz-p2g-target-ref-design.md 裁定 P2g-1 / P2g-2）：固定上料相机一次拍——
    // 一个位置自己成一个点（点号 1–8），拍到的是对象，目标是事先设定的图像位置（基准，按「工位 × 品种」存在引擎变量 refs）；只许固定安装
    TargetRef = 4,
};
// 20261026 ZJH P2-g1：这个用途按「对象」拍、按对象那份标定（对象 / 目标+对象）
inline constexpr bool asmObjectSide(AsmRole e) { return e == AsmRole::Object || e == AsmRole::TargetRef; }

// 20261010 ZJH 相机安装方式（Q1 只支持固定；随动的换算在 Q10）
// 20261014 ZJH Q10b-T3（设计 docs/superpowers/specs/2026-10-14-quartz-q10b-follow-mount-design.md §1、裁定 Q10b-R1）：随动分两种——
// 只随 XY 平移（Follow：相机装在 XY 运动部件上、不随转角）与眼在手上（FollowRot：相机装在转台 / 机械手法兰上，随 XY 也随转角）；末尾追加，数值不变
enum class AsmMount : int {
    Fixed = 0,       // 20261010 ZJH 固定在机架上
    Follow = 1,      // 20261010 ZJH 跟着运动轴或机械手走（20261014 ZJH Q10b-T3 只随 XY 平移、不随转角）
    FollowRot = 2,   // 20261014 ZJH Q10b-T3 眼在手上：随 XY 平移也随转角（换算多乘相机转角）
};

// 20261010 ZJH 运动输出适配器的种类
enum class AsmMotionKind : int {
    None = 0,   // 20261010 ZJH 没有：当前轴位恒 0，闭环对位报配置错
    Sim = 1,    // 20261010 ZJH 仿真平台（内存里的 XYD 轴位）
    Plc = 2,    // 20261010 ZJH PLC 寄存器（通用映射 B+40..47）
    Robot = 3,  // 20261012 ZJH Q9a 机械手控制器（通用 TCP 文本协议，motion.robot 段；只配机械手平台）
    Cyclic = 4,  // 20261014 ZJH Q11a 周期交换（现场总线 / 网关式寄存器映射，motion.cyclic 段；任何平台，物理平台包换算）
    Plugin = 5,  // 20261014 ZJH Q11b 运动插件（厂商运动控制器经 C 边界插件；motion.device + motion.axisMap；任何平台，物理平台包换算）
};

// 20261010 ZJH 装配错误码（设计 §5.6）；整数值 = PLC 通用映射 B+11 的错误码
enum class AsmErr : int {
    None = 0,                // 20261010 ZJH 没有错误
    Busy = 1,                // 20261010 ZJH 忙（上一个动作还没完）
    UnknownCommand = 2,      // 20261010 ZJH 未知命令
    ProductOutOfRange = 3,   // 20261010 ZJH 品种号越界
    CaptureFailed = 4,       // 20261010 ZJH 拍照失败
    NoCalib = 5,             // 20261010 ZJH 没有标定
    MissingMarks = 6,        // 20261010 ZJH 缺目标 / 对象
    ComputeFailed = 7,       // 20261010 ZJH 计算失败
    OverRun = 8,             // 20261010 ZJH 超限（判 NG）
    MotionTimeout = 9,       // 20261010 ZJH 运动超时
    NotConverged = 10,       // 20261010 ZJH 闭环未收敛（判 NG）
    RecheckOutOfTol = 11,    // 20261010 ZJH 复检超差（判 NG）
    Aborted = 12,            // 20261010 ZJH 被中止
    Config = 13,             // 20261010 ZJH 配置错（运行时缺失、参数不合法等）
    CalibFailed = 14,        // 20261011 ZJH Q2a-T5 标定失败（九点求不出、求精失败、H 退化）
    SlotNg = 15,             // 20261011 ZJH Q2a-T9 卡槽判 NG（影响回复的卡槽在拍照时判 NG：是工件不合格，不是拍照失败——PLC 据此分流剔料与重拍）
    SectionAbsent = 16,      // 20261011 ZJH Q2e 工位没生成这一段（可选工段：闭环 / 复检），这个动作发不了
    PickNotTaught = 17,      // 20261013 ZJH Q9c-T1 拾取没示教（这一槽还没示教，或示教被清掉）——PLC 据此提示操作员去示教，与配置错分开
    GripNotRecorded = 18,    // 20261013 ZJH Q9c 评审 A-I2 没记抓取位（示教的抓取位来源是「记下的」却没记）——PLC 据此先发 9 记抓取位，与配置错分开
    NoReference = 19,        // 20261026 ZJH P2-g1 没设基准（「目标+对象」位置在这个品种下还没设基准）——PLC 据此提示去设基准，与配置错分开
    TemplateNotTrained = 20, // 20261106 ZJH 现场简化 P4 标定模板没训（标定来源位置的 Mark 还没训练）——PLC 发标定当场拒、不走位；与拍照失败分开，PLC 据此提示去做模板
};

// 20261011 ZJH Q2a-T9 拍照阶段（设计 docs/superpowers/specs/2026-10-11-quartz-q2a-align-node-library-design.md §6）：
// 端口每次拍照临时下发给位置工位 / 记录工位里「拍照阶段」节点的 phase，阶段门据此放行卡槽；整数值进方案，只能在末尾追加
enum class AsmShot : int {
    Target = 0,    // 20261011 ZJH 拍目标
    Object = 1,    // 20261011 ZJH 拍对象（含闭环里每轮的重拍）
    Recheck = 2,   // 20261011 ZJH 复检
    Calib = 3,     // 20261011 ZJH 标定走位（卡槽一个都不跑：标定不是生产，走位时工件不在正常位置）
    Pick = 4,      // 20261013 ZJH Q9c-T3 拾取（拍料）：算来料，开来料预检门（裁定 Q9c-R12）
};
// 20261013 ZJH Q9c-T3 拍照阶段的上限（卡槽阶段节点的参数枚举用它）
inline constexpr int kAsmMaxShot = static_cast<int>(AsmShot::Pick);

// 20261010 ZJH 拍照位置表的上限：16 个位置、8 个点（每点一对目标 / 对象）
inline constexpr int kAsmMaxPositions = 16;
inline constexpr int kAsmMaxPoints = 8;  // 20261031 ZJH 点数上限 8（每点一对目标与对象）
// 20261013 ZJH Q9c-T2 料的 Mark 至多 2 个（一个带角度，或两个连线定朝向）
inline constexpr int kAsmMaxPartMarks = 2;

// 20261010 ZJH 界面文字（已过翻译）
QString actionText(AsmAction eAction);
QString sourceText(AsmSource eSource);  // 20261031 ZJH 触发来源的显示文字
QString errText(AsmErr eErr);           // 20261031 ZJH 错误码的显示文字
QString roleText(AsmRole eRole);   // 20261031 ZJH 位置用途的显示文字
QString shotText(AsmShot eShot);   // 20261011 ZJH Q2a-T9 拍照阶段
// 20261014 ZJH Q10c-T3 拍照阶段在方案里的写法（target / object / recheck / calib / pick；装配定义 acqSequences 的键）与反查（认不得返回 -1）
QString asmShotKey(AsmShot eShot);
int asmShotOfKey(const QString& strKey);  // 20261031 ZJH 方案写法反查拍照阶段，认不得返回 -1
QString mountText(AsmMount eMount);   // 20261014 ZJH Q10b-T3 安装方式（固定 / 随动 / 眼在手上）
QString mountTip(AsmMount eMount);    // 20261014 ZJH Q10b-T6 安装方式的悬停说明（装在哪、标定看什么 Mark）

// 20261010 ZJH 整数 → 动作：只认 1–kAsmMaxAction（0 与越界返回 false、不写输出；20261011 ZJH Q2a-T5 加 6 标定；20261013 ZJH Q9c-T3 加 7 / 8）
bool actionFromInt(int nValue, AsmAction* pOut);
// 20261018 ZJH Q13e-T4 判 NG 的错误码（工艺上不合格：超限、没收敛、复检超差、卡槽判 NG）——PLC 命令字回 3、数字 I/O 写 NG 线共用一处；其余失败是出错
bool asmIsNgError(AsmErr eErr);
// 20261010 ZJH 整数 → 来源：0–4（越界返回 false）
bool sourceFromInt(int nValue, AsmSource* pOut);
// 20261014 ZJH Q10b-T3 安装方式的 JSON 写法（装配定义与标定记录共用）：fixed / follow / followRot
QString asmMountKey(AsmMount eMount);
// 20261014 ZJH Q10b-T3 写法 → 安装方式（认不得返回 false、不写输出）
bool asmMountFromKey(const QString& strKey, AsmMount* pOut);

}   // namespace quartz::assembly
