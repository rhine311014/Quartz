#pragma once
// ============================================================================
// 20261024 ZJH P2-a3 调机态左栏「＋ 加工位 / 删除工位」的组合根那一跳（设计 docs/superpowers/specs/2026-10-23-quartz-p2a-from-zero-design.md §1 a3、§2 P2a-4）。
// 同 createAssembly 的口径：产线闸（受 PLC 控制且没接管拒，方案不动——同 LineRuntime::reassemble 的口径，只是提前到改方案之前）
// → 方案里改（Solution::addStation / removeStation，装配工位走 createAssembly / removeAssembly）→ 删的时候清同一流程其它配方文件里这些工位的参数键
// → 全量重装（没成工位照样留在 / 不在方案里，告警交出去）→ 收尾回调（运行画面重铺）。main 与用例共用一份。
// ============================================================================
#include "AssemblyDef.h"   // assembly::AssemblyDef（加对位工位）
#include "NewSolution.h"   // ui::NewStationRow：左栏「＋ 加工位」框交来的一行（与「新建方案」框同一个样子）
#include "Solution.h"      // vision::Solution / StationDef

#include <QString>
#include <QStringList>

#include <functional>

namespace quartz::app {

class AssemblyAssembler;

// 20261024 ZJH 组合根给的三样
struct StationEditHooks {
    std::function<bool(QString* pWhy)> fnLineGate;     // 产线闸：受 PLC 控制且没接管交回假（原因写 *pWhy）；空 = 不拦
    std::function<bool(QString* pErr)> fnReassemble;   // 全量重装（停 → 装配 → 原来在跑的再起）
    std::function<void()>              fnAfter;        // 重装之后（运行画面重铺、选到该选的工位）
};

// 20261024 ZJH 删工位时要清的「同一流程的其它配方文件」
// 20261024 ZJH 评审 A-1：文件表由组合根从方案库（RecipeManager::recipes()，按内容认配方、不只认 .recipe.json 后缀）挑同一流程的给进来，不自己扫目录
struct SiblingRecipes {
    QStringList lstRecipePaths;     // 候选配方文件（空 = 不清）；读进来再核一遍 flow，别的流程的跳过
    QString strFlow;                // 当前流程名（只清挂在这条流程上的配方）
    QString strCurrentRecipePath;   // 当前这份配方的文件（不碰：它在内存里，下次存盘按新工位表写，extractRecipe 只写还在的节点）
};

// 20261024 ZJH 加检测工位（st 一般是 Solution::makeInspectionStation 的样子）：产线闸 → 装配工位动作进行中拒（整份重装会中止它；pAsm 空 = 不查）
// → addStation（只拦这次带进来的问题）→ 重装 → 收尾。返回真 = 已进方案（*pErr 非空时是附带的告警：重装没成）；假 = 没加、方案原样
bool addInspectionStation(vision::Solution* pSol, const vision::StationDef& st, const AssemblyAssembler* pAsm, const StationEditHooks& hooks, QString* pErr);

// 20261024 ZJH 加对位工位：产线闸 → createAssembly（装配工位 + 位置工位 + 主干 + 卡槽、重装、收尾）。返回同上
bool addAlignStation(vision::Solution* pSol, const QString& strName, const assembly::AssemblyDef& def, const AssemblyAssembler* pAsm,
                     const StationEditHooks& hooks, QString* pErr);

// 20261024 ZJH 左栏「＋ 加工位」交来的一行（检测 / 对位、名字、相机、拍照位置数）：产线闸 → 行检查（同「新建方案」框）→
// 方案里没有的相机名记成模拟相机（拒了退掉，方案一个字节不动）→ 检测 addInspectionStation / 对位 addAlignStation（运动输出模拟）。返回同上
bool addStationRow(vision::Solution* pSol, const ui::NewStationRow& row, const AssemblyAssembler* pAsm, const StationEditHooks& hooks, QString* pErr);

// 20261024 ZJH 删工位：产线闸 → 检测工位走 removeStation、装配工位走 removeAssembly（连它的位置 / 记录工位）→ 清同一流程其它配方文件里
// 被删的这些工位的参数键（P2a-4：同名再建时不让旧键被新节点捡回去；记一条审计）→ 重装 → 收尾。返回同上（清不成的那几份写进告警）
bool removeStationFromLine(vision::Solution* pSol, const QString& strStation, const AssemblyAssembler* pAsm, const SiblingRecipes& sib,
                           const StationEditHooks& hooks, QString* pErr);

// 20261024 ZJH P2-a5 工位改名要的盘上位置与两只钩子（设计 §2 P2a-13）
struct StationRenameDisk {
    SiblingRecipes sib;           // 配方文件（方案库里的全部：同一流程的改写，别的流程的只用来认受保护的资产目录）；当前那份的参数随存盘写、布局文件照改
    QString strRecipeDir;         // <recipes>：资产前缀相对它
    QString strFlowDir;           // <recipes>/flows：别的方案有没有同名工位（有 = 资产目录拷而不搬、存图覆盖留旧键）
    std::function<bool(QString* pErr)> fnSaveCurrent;   // 存当前方案（流程 + 当前配方）；空 = 不存（用例）
    // 整机存图配置：把 strOld 的覆盖项复制到 strNew（bKeepOld 假时删掉旧的）并让存储服务用上；空 = 不管
    std::function<bool(const QString& strOld, const QString& strNew, bool bKeepOld, QString* pErr)> fnStorageOverride;
};

// 20261024 ZJH P2-a5 工位改名：产线闸 → 装配工位动作进行中拒 → 在副本上试改名（方案的规则，见 Solution::renameStation）→
// 定盘上计划（同流程其它配方、布局、资产与版本库目录；读不了、目标已在都拒，盘上不动）→ 执行（失败整体退回）→
// 方案换成改名后的那份（各节点参数里的资产路径一起换）→ 存盘（没存成：盘上整体退回、方案换回原样）→ 存图覆盖（没成进告警）→ 审计 → 重装 → 收尾。
// 名字没变什么都不做、交回真。返回真 = 已改名（*pErr 非空时是附带的告警）；假 = 没改、方案与盘上原样
bool renameStationOnLine(vision::Solution* pSol, const QString& strOld, const QString& strNew, const AssemblyAssembler* pAsm,
                         const StationRenameDisk& disk, const StationEditHooks& hooks, QString* pErr);

// 20261024 ZJH 纯盘上：sib.lstRecipePaths 里挂在同一流程（sib.strFlow）上的配方文件，键「<工位>/<节点>」里工位是这几个的全部删掉，交回改过的文件名；
// 工位按「最后一个 / 之前」认（节点名不含 /：评审 A-2，工位名含 / 时也不误删别的工位）；读 / 写不成的那几份写进 *pErr（其它照清）。当前那份不碰
QStringList purgeStationKeys(const QStringList& lstStations, const SiblingRecipes& sib, QString* pErr);

}  // namespace quartz::app
