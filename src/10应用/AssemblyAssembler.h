#pragma once
// 20261010 ZJH Q1-11 装配工位的组合根接线（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §2、§7）。
// 每个装配工位：校验定义与主干 → 建运行时（引擎变量、标定）→ 接位置端口、运动输出（仿真平台 + 虚拟场景 / PLC 寄存器）、触发中枢、PLC 命令字轮询
// → 运行器挂两个追踪钩子 → 运行时进目录（内置工步按工位名取）。
// 顺序（与 AlignAssembler 同法）：prepare（SolutionAssembler::build 之前：虚拟场景画参考图与首帧、补真标定）→ SolutionAssembler::build →
// build（取运行器与通信通道）→ SolutionAssembler::startAll → start（起 PLC 轮询）。拆工位之前（装配器的钩子）先停轮询、中止在跑的动作、等它收尾
#include "AlignAssembler.h"         // BvChannelWordIo（通信通道 → 字读写）
#include "AsmPlcPoller.h"
#include "AsmRuntime.h"
#include "AsmSceneRenderer.h"
#include "AsmSimStage.h"
#include "AsmTriggerHub.h"
#include "AssemblerPositionPort.h"
#include "Solution.h"
#include <QHash>
#include <QString>
#include <QStringList>
#include <memory>
#include <vector>

namespace quartz::app {

class SolutionAssembler;

class AssemblyAssembler {
public:
    explicit AssemblyAssembler(std::shared_ptr<assembly::AsmRuntimeDirectory> pDir);
    ~AssemblyAssembler();
    AssemblyAssembler(const AssemblyAssembler&) = delete;
    AssemblyAssembler& operator=(const AssemblyAssembler&) = delete;

    // 20261010 ZJH 配方根（引擎变量、标定、虚拟场景的相对路径都相对它）；缺省 Paths::recipes()
    void setDataRoot(const QString& strRecipesDir);
    // 20261010 ZJH SolutionAssembler::build 之前：虚拟场景画参考图与首帧（模拟相机打开时要扫到 frame.png、粗定位实例化时要读参考图），按场景补真标定
    bool prepare(const vision::Solution& sol, QString* pErr);
    // 20261010 ZJH SolutionAssembler::build 之后：每个装配工位建运行时与接线；任一工位不合格整体失败并点名
    bool build(const vision::Solution& sol, SolutionAssembler& sa, QString* pErr);
    // 20261010 ZJH SolutionAssembler::startAll 之后：起 PLC 命令字轮询
    bool start(QString* pErr);
    // 20261010 ZJH 停 PLC 轮询（运行时保留）
    void stop();
    // 20261010 ZJH 拆工位之前：停轮询、中止在跑的动作并等收尾、运行时出目录、关端口
    void beforeTeardown();

    bool isActive() const { return !m_vecSlots.empty(); }
    QStringList stations() const;                                             // 装配工位名
    QStringList positionStations() const;                                     // 全部装配工位用到的位置工位
    assembly::AsmTriggerHub* hub(const QString& strStation) const;            // 触发中枢（没有 = 空）
    std::shared_ptr<assembly::AsmRuntime> runtime(const QString& strStation) const;
    std::shared_ptr<assembly::AsmSimStage> simStage(const QString& strStation) const;   // 仿真平台（不是仿真 = 空）
    std::shared_ptr<assembly::AsmSceneRenderer> scene(const QString& strStation) const;  // 虚拟场景（没有 = 空）
    QStringList warnings() const { return m_lstWarn; }

private:
    // 20261010 ZJH 一个装配工位的全部接线
    struct Slot {
        QString                                     strStation;   // 工位名
        assembly::AssemblyDef                       def;          // 定义
        std::shared_ptr<assembly::AsmRuntime>       pRt;          // 运行时
        std::unique_ptr<assembly::AsmRunnerPort>    pRunPort;     // 运行口（借用运行器）
        std::unique_ptr<assembly::AsmTriggerHub>    pHub;         // 触发中枢
        std::shared_ptr<assembly::AsmSimStage>      pSim;         // 仿真平台
        std::shared_ptr<assembly::AsmSceneRenderer> pScene;       // 虚拟场景
        std::unique_ptr<BvChannelWordIo>            pMotionIo;    // PLC 运动输出的字读写
        std::unique_ptr<BvChannelWordIo>            pPlcIo;       // PLC 命令字的字读写
        std::unique_ptr<assembly::AsmPlcPoller>     pPoller;      // PLC 命令字轮询
    };
    Slot* slotOf(const QString& strStation) const;
    QString dataDirOf(const QString& strStation) const;   // recipes/assembly/<工位>

    std::shared_ptr<assembly::AsmRuntimeDirectory>  m_pDir;       // 运行时目录（与工具注册共用一份）
    QString                                         m_strRoot;    // 配方根
    AssemblerPositionPort                           m_port;       // 位置端口（全部装配工位共用）
    std::vector<std::unique_ptr<Slot>>              m_vecSlots;   // 在用的接线
    std::vector<std::unique_ptr<Slot>>              m_vecRetired; // 拆下来的接线：留到下一次 build（上一代运行器拆掉之后）才放，防在跑的工步拿着悬空指针
    QHash<QString, std::shared_ptr<assembly::AsmSceneRenderer>> m_mapScenes;   // prepare 建的虚拟场景（build 接给仿真平台）
    SolutionAssembler*                              m_pSa = nullptr;   // 挂了钩子的装配器
    QStringList                                     m_lstWarn;    // 告警（读坏的引擎变量 / 标定等）
};

}   // namespace quartz::app
