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
class Solution;
struct SimCameraConfig;
}
namespace quartz::ui {
class SignalBridge;
class AlarmBridge;
class LinkBridge;
}

namespace quartz::app {

class SolutionAssembler;
class LinkAssembler;
class AlignAssembler;
class AssemblyAssembler;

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

}   // namespace quartz::app
