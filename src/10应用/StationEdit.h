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
// 20261104 ZJH P5-5：strImageSource / strImageFile 非相机——建好之后、重装之前名下每个位置工位都读它（加工位框选了图片文件夹 / 单张图片）
bool addAlignStation(vision::Solution* pSol, const QString& strName, const assembly::AssemblyDef& def, const AssemblyAssembler* pAsm,
                     const StationEditHooks& hooks, QString* pErr, const QString& strImageSource = QString(), const QString& strImageFile = QString());

// 20261024 ZJH 左栏「＋ 加工位」交来的一行（检测 / 对位、名字、相机、拍照位置数）：产线闸 → 行检查（同「新建方案」框）→
// 方案里没有的相机名记成模拟相机（拒了退掉，方案一个字节不动）→ 检测 addInspectionStation / 对位 addAlignStation（运动输出模拟）。返回同上
bool addStationRow(vision::Solution* pSol, const ui::NewStationRow& row, const AssemblyAssembler* pAsm, const StationEditHooks& hooks, QString* pErr);

// 20261103 ZJH 用户 11-03「我无法配置单工位 4 相机，你这个只能单工位单相机」：图像源页「＋ 加一台相机 / 移除 / 读哪台 → 新增一台相机」的组合根那一跳。
// 工位相机表是结构（每台都拍、凑组），改了要整份重装，同增删工位的口径：产线闸 → 装配工位动作进行中拒 → 工位要是本机、相机来源、单帧采集的检测工位
// （对位工位的相机在拍照位置表里改、从机的在主机改、读文件的没有相机、多帧采集只拍第一台）→ 方案里没有的相机名记成模拟相机 → 换相机表 →
// 顺带把一个图像源改读某台（strSourceNode 非空；空相机 = 第一台）→ 重装 → 收尾。去掉的相机还有图像源在读（顺带改的那一个除外；
// 同一流程别的配方里的也算）就拒、点名；改完会带进新的相机绑定问题（共用一台相机的工位触发方式不同等，同 bindingProblems）也拒。
// 拒了方案一个字节不动（刚记的模拟相机退掉）。返回真 = 已改（*pErr 非空时是附带的告警：重装没成）
struct StationCameraEdit {
    QString     strStation;        // 20261103 ZJH 工位
    QStringList lstCameras;        // 20261103 ZJH 改后的相机表（第一台是主帧）
    QString     strSourceNode;     // 20261103 ZJH 顺带改读哪台的图像源（空 = 不改）
    QString     strSourceCamera;   // 20261103 ZJH 它改读的相机（空 = 第一台）
    SiblingRecipes sib;            // 20261103 ZJH 评审 Important：同一流程的配方文件（移除相机时查别的配方里有没有图像源在读它；空 = 不查）
};
bool setStationCamerasOnLine(vision::Solution* pSol, const StationCameraEdit& edit, const AssemblyAssembler* pAsm, const StationEditHooks& hooks, QString* pErr);

// 20261103 ZJH U5（11-02 裁定「图像源页签能换相机、改触发，与设备页写同一处、进栈」）：图像源页改工位的触发方式。
// 没变 = 真（不过闸、不重装）→ 产线闸 → 装配动作空闲 → 只改本机检测工位（对位工位、从机工位说去哪改）→ 只改成连续 / 软触发 / 硬触发
//（同设备页总列的三种：改成 IO 要选设备与线号、通信触发还没接上、硬触发同步在装配向导里配，各说去哪 / 为什么；此刻是 IO / 通信的能改走）
// → 绑定预检（共用一台相机的工位触发方式要一致，副本上算）→ Solution::setStationTrigger（超时、边沿、延时照旧，同设备页写的那一处）→ 整份重装 → 收尾
bool setStationTriggerOnLine(vision::Solution* pSol, const QString& strStation, vision::TriggerMode mode, const AssemblyAssembler* pAsm,
                             const StationEditHooks& hooks, QString* pErr);

// 20261104 ZJH P3a（设计 2026-11-03-quartz-field-layout-design §4 P3「等帧超时进右栏」）：图像源工具页右栏改工位的等帧超时（毫秒）。
// 没变 = 真（不过闸、不重装）→ 范围 1–kStationTimeoutMaxMs → 产线闸 → 装配动作空闲 → 只改本机检测工位（对位工位、从机工位说去哪改）
// → Solution::setStationTrigger（触发方式、边沿、延时照旧，同设备页写的那一处）→ 整份重装（运行器构造时抄一份工位定义，不重装不生效）→ 收尾
inline constexpr int kStationTimeoutMaxMs = 600000;   // 20261104 ZJH 等帧超时上限 10 分钟（挡手滑多打几个 0；现场最慢的硬触发也在秒级）
bool setStationTimeoutOnLine(vision::Solution* pSol, const QString& strStation, int nTimeoutMs, const AssemblyAssembler* pAsm,
                             const StationEditHooks& hooks, QString* pErr);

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
