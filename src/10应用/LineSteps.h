#pragma once
// 20261015 ZJH Q13a-T2 产线运行时的生命周期步骤（设计 docs/superpowers/specs/2026-10-15-quartz-q13a-line-runtime-design.md §3.1）。
// 原来 main.cpp 里有 assembleOnly / assembleAndStart 两个静态函数，外加顶栏启动、换型启动两份 lambda——启动顺序各写一份，
// 换型那一份漏了装配工位（PLC 命令字轮询、机器人请求监听换型后不起）。现在只有这一份：main 与组合根用例都用 makeLineSteps 造，
// 用例测的就是 main 真用的那一份。
// 顺序与原来逐字一致：装配 = 装配工位主干升级 → 装配工位准备 → 装配器 build → bindSolution → 主从 build → 对位 build（位置工位不许被件号源驱动）
// → 装配工位 build → 主从推送出口 → 记录出口 → 相机链路告警；起 = 空容器拒 → 装配工位重接 → 链路 → 工位与相机 → 装配工位轮询 / 监听 → 对位（可选），
// 任一步失败整条回滚到停着；停 = 对位引擎（急停：停机中不回 PLC）→ 链路 → 装配器（拆工位钩子：装配工位不接新命令 → 中止 → 等收尾）；
// 重装 / 复位前的停 = 链路 → 装配器（对位交给拆工位钩子：在途指令把失败回给 PLC，Q13a 评审 A-I4——原来各条重装路就是这么停的）
#include "LineRuntime.h"   // 20261015 ZJH vision::LineSteps

#include <QJsonObject>
#include <QString>
#include <functional>

namespace quartz::vision {
class Solution;        // 20261031 ZJH 前置声明：方案
struct SimCameraConfig;  // 20261031 ZJH 前置声明：模拟相机模板配置
class LineResultHub;   // 20261015 ZJH Q13d-T4：结果汇集器
class LineVerdictHub;  // 20261026 ZJH P2-e1：单机整线判定
}
namespace quartz::ui {
class SignalBridge;    // 20261031 ZJH 前置声明：信号桥（界面侧）
class AlarmBridge;     // 20261031 ZJH 前置声明：报警桥（界面侧）
class LinkBridge;      // 20261031 ZJH 前置声明：主从链路桥（界面侧）
}

namespace quartz::app {

class SolutionAssembler;  // 20261031 ZJH 前置声明：方案装配器
class LinkAssembler;      // 20261031 ZJH 前置声明：主从装配器
class AlignAssembler;     // 20261031 ZJH 前置声明：对位装配器
class AssemblyAssembler;  // 20261031 ZJH 前置声明：装配工位装配器

// 20261015 ZJH 造步骤要的东西（全是借用：组合根保证都比运行时活得久）
struct LineStepDeps {
    SolutionAssembler*             pSa = nullptr;            // 20261015 ZJH 装配器（必需）
    vision::Solution*              pSol = nullptr;           // 20261015 ZJH 方案（必需；换型后内容会换，按指针现读）
    const vision::SimCameraConfig* pCamTemplate = nullptr;   // 20261015 ZJH 模拟相机模板（必需）
    LinkAssembler*                 pLink = nullptr;          // 20261015 ZJH 主从（可空：用例）
    AlignAssembler*                pAlign = nullptr;         // 20261015 ZJH 对位（可空：用例）
    AssemblyAssembler*             pAsm = nullptr;           // 20261015 ZJH 装配工位（可空：没有装配工位的用例）
    ui::SignalBridge*              pBridge = nullptr;        // 20261015 ZJH 记录出口（可空：用例不接界面）
    ui::AlarmBridge*               pAlarmBridge = nullptr;   // 20261015 ZJH 相机链路告警（可空）
    ui::LinkBridge*                pLinkBridge = nullptr;    // 20261015 ZJH 主从三个推送出口（可空）
    std::function<bool(QString*)>  fnBeforeStart;            // 20261015 ZJH 启动命令之前（编辑器欠的重装）；可空
    std::function<void()>          fnAfterAssemble;          // 20261015 ZJH 装配成功之后（编辑器欠的重装作废）；可空
    // 20261015 ZJH Q13a 评审 B-I5：装配前核方案的 comm 段与产线控制块的通道冲不冲突（同一个串口 / 监听端口）；冲突就不装、点名。可空
    std::function<bool(const QJsonObject& comm, QString* pErr)> fnCommCheck;
    // 20261018 ZJH Q13e-T3（设计 R1）：装配前核方案的 io 段是不是用了 IO 控制线那一台设备（同品牌同设备名）；冲突就不装、点名。可空
    std::function<bool(const QJsonObject& io, QString* pErr)> fnIoCheck;
    // 20261015 ZJH Q13d-T4：结果汇集器（可空：用例不接）——装配时接进记录扇出、设结果区清单；开放标记改了重算清单
    vision::LineResultHub*         pResultHub = nullptr;
    // 20261026 ZJH P2-e1：单机整线判定（可空：用例不接）——装配时接进记录扇出、按方案定参与工位；开线 / 单次运行清零
    vision::LineVerdictHub*        pLineVerdict = nullptr;
    std::function<void(const QString& strWhy)> fnWarn;   // 20261015 ZJH Q13d-T4：报警台账（警告；结果区清单去掉了有问题的项时点名）。可空
};

// 20261015 ZJH Q13a 评审 B-V32：组合根各条重装路用哪种策略——收成一张表（main 照它调，用例照它核），
// 免得改一条路的策略只能靠肉眼读 main
enum class ReassemblePath {
    ApplyTopology,   // 20261015 ZJH 编辑器「改了就生效」：保持原运行态
    Calibration,     // 20261015 ZJH 标定保存后：保持原运行态（原来无条件起线，Q13a-T3 改）
    AsmTable,        // 20261015 ZJH 改拍照位置表 / 卡槽 / 新建删除装配工位：保持原运行态
    DeviceRebuild,   // 20261015 ZJH 设备窗口重建：照它传的（它记得绑定之前在不在跑）
    BvImport,        // 20261015 ZJH BV 导入：照它传的（产线与对位分开说）
    // 20261015 ZJH 从机收主机推来的流程：保持原运行态（Q13a 评审 A-C2 / B-I4）。推送只在从机在跑时到得了（停线时链路已停），
    // 平时等同装完就起；中间被 PLC / 菜单停了就不起（原来一律装完就起，会推翻 PLC 刚下的停止）
    SlavePush,
};
// 20261015 ZJH 策略表：bRunAfter 只对「照传入」的两条路有意义
vision::ReassemblePolicy reassemblePolicyFor(ReassemblePath ePath, bool bRunAfter);
// 20261029 ZJH 审核 A6-1：界面来源的重装（标定保存 / 标定撤销重做、改拍照位置表 / 卡槽、新建 / 删除 / 改装配工位）都经这一个入口。
// 20261029 ZJH 产线正忙（停止在等动作 / 单次运行做完、换型、别的重装）时不拒，记成欠装、忙完补做——原来直接拒、不记欠装，方案已改、工位一直用旧标定 / 旧表；
// 20261029 ZJH 策略按 reassemblePolicyFor(ePath, false)、要起对位。真 = 已装上或已记下；假 = 当场没装成（受 PLC 控制没接管时运行时已记成欠装），*pErr 写原因
// 20261029 ZJH 审核 P3c（P2e 报）：BV 导入、撤销 / 重做的结构还原也经它。bRunAfter 给「照传入」的路（BV 导入：导入前产线在不在跑），bStartAlign 假 = 起线时对位留着停
// 20261029 ZJH （BV 导入的对位不在全量重装里起）；缺省就是原来写死的 (false, 起对位)
bool reassembleFromUi(vision::LineRuntime& rt, ReassemblePath ePath, QString* pErr, bool bRunAfter = false, bool bStartAlign = true);

// 20261015 ZJH 按依赖造一套生命周期步骤（LineRuntime::setSteps 用）
vision::LineSteps makeLineSteps(const LineStepDeps& deps);

// 20261015 ZJH 下面三个是步骤本体（makeLineSteps 的各个 lambda 就是转调它们），单独导出给用例直接测
// 装配、不启动（原 main 的 assembleOnly）
bool lineAssemble(const LineStepDeps& deps, QString* pErr);
// 起（原 main 的顶栏启动 + assembleAndStart 的启动段，两者合一）；bStartAlign 假 = 对位引擎留着停（BV 导入）
bool lineStart(const LineStepDeps& deps, bool bStartAlign, QString* pErr);
// 停（原 main 的顶栏停止 / 换型停机）
void lineStop(const LineStepDeps& deps);
// 重装 / 复位前的停（原 main 各条重装路的 linkAsm.stop + assembler.stopAll）：对位不急停，交给拆工位钩子（Q13a 评审 A-I4）
void lineStopForRebuild(const LineStepDeps& deps);
// 产线有没有工位：本机工位，或主机派给从机的工位（纯主机本机零工位，Q13a 评审 A-I1）
bool lineHasStations(const LineStepDeps& deps);
// 停机：停 + 拆掉对位、主从与装配容器（相机、IO、运动设备、通道关掉），回到「从未装配」
void lineRelease(const LineStepDeps& deps);
// ---- 20261015 ZJH Q13d-T4（设计 docs/superpowers/specs/2026-10-15-quartz-q13d-single-job-results-design.md R2、R7、R10）----
// 出结果的工位：本机工位去掉装配工位、拍照位置工位、记录工位、对位位置工位（各有自己的引擎驱动）；按装配器里的顺序
QStringList lineJobStations(const LineStepDeps& deps);
// 单次运行起：只起装配器（相机、工位线程、方案通道；装配工位轮询、对位、主从都不起），软触发 / 硬触发同步的参与工位各戳一下
// （连续 / 硬触发 / IO 触发的等各自的帧）；戳不出去整条回滚到停着
bool lineSingleStart(const LineStepDeps& deps, const QStringList& lstStations, QString* pErr);
void lineSingleStop(const LineStepDeps& deps);   // 单次运行停：停装配器（拆工位钩子照常）
// 迭代参数 → 工位运行器的会话覆盖：按「参数 × 类型 × 位号」对到本机开放参数，类型对上、值换成参数的类型、超出规格范围就拒（不钳）；
// 整组核过才设（各工位一组，没有的工位清掉）；不过返回假、*pWhy 写第一条原因、全部工位清掉。空组 = 全部清掉
bool lineSetIterParams(const LineStepDeps& deps, const QVector<vision::LineIterParam>& vecIter, QString* pWhy);
// 20261015 ZJH Q13d 评审 A-M4：PLC 写来的单精度 → 参数用的 double：取单精度的最短十进制写法再读成 double（0.1f → 0.1，不是加宽出来的 0.10000000149…）。
// 直接加宽时规格边界正好是 0.3 之类的值，PLC 写 0.3 会被判越界、整组作废
double iterRealValue(float f);
// 重算结果区清单交给汇集器（核对有问题的不进，经 fnWarn 点名）；没接汇集器什么都不做
void lineRefreshResultLayout(const LineStepDeps& deps);
// 20261019 ZJH Q13f 评审 B-I5：【从机侧】主机经链路发来的控制动作 → 本机产线命令（组合根的 setControl 回调用；原来写在 main 里，没有用例）。
// Start = 连续运行、Stop = 优雅停止；SwitchProduct 与别的一律拒（*pWhy 是回给主机的应答，走网络、照旧中文）
bool slaveControlCommand(const QString& strAction, vision::LineCommand* pCmd, QString* pWhy);

}   // namespace quartz::app
